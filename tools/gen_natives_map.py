#!/usr/bin/env python3
"""Generates source/ps4_native_map.cpp & include/ps4_native_map.h mapping all
64-bit native hashes in MenyooSP/Solution/source/Natives/natives.h to PS4 1.57
text offsets (including recovered const char* handlers missing from natives_157.hpp).
"""
import os
import re

BASE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NATH = os.environ.get("MENYOOSP_NATIVES_H", os.path.join(BASE_DIR, "menyoosp_src/Natives/natives.h"))
NAT157 = os.environ.get("NATIVES_157_HPP", os.path.join(BASE_DIR, "include/natives_157.hpp"))
OUT_CPP = os.path.join(BASE_DIR, "source/ps4_native_map.cpp")
OUT_H = os.path.join(BASE_DIR, "include/ps4_native_map.h")

# Recovered PS4 1.57 handlers from /tmp/eboot_157.elf disassembly of const char* gaps
EXTRA_PS4_157_OFFSETS = {
    "APP_GET_STRING": 0x97AA80,
    "GET_PLAYER_RADIO_STATION_NAME": 0x984420,
    "GET_RADIO_STATION_NAME": 0x984450,
    "DATADICT_GET_STRING": 0x99E870,
    "DATAARRAY_GET_STRING": 0x99EDF0,
    "GET_ENTITY_SCRIPT": 0x9B3920,
    "GET_SCALEFORM_MOVIE_METHOD_RETURN_VALUE_STRING": 0x9D1920,
    "GET_CHARACTER_FROM_AUDIO_CONVERSATION_FILENAME": 0x9E09E0,
    "GET_CHARACTER_FROM_AUDIO_CONVERSATION_FILENAME_WITH_BYTE_LIMIT": 0x9E0A10,
    "GET_CHARACTER_FROM_AUDIO_CONVERSATION_FILENAME_BYTES": 0x9E0A40,
    "GET_FILENAME_FOR_AUDIO_CONVERSATION": 0x9E0A80,
    "GET_FIRST_N_CHARACTERS_OF_LITERAL_STRING": 0x9E0E60,
    "GET_STREET_NAME_FROM_HASH_KEY": 0x9E0F80,
    "GET_CONTENT_TO_LOAD": 0x9F58E0,
    "GET_ONSCREEN_KEYBOARD_RESULT": 0x9FA990,
    "PROCESS_CASH_GIFT": 0xA20E20,
    "NETWORK_GET_STRING_WALLET_BALANCE": 0xA270B0,
    "NETWORK_GET_STRING_BANK_BALANCE": 0xA270F0,
    "NETWORK_GET_STRING_BANK_WALLET_BALANCE": 0xA27130,
    "NETWORK_GET_PRESENCE_INVITE_INVITER": 0xA4D040,
    "NETWORK_GET_PRESENCE_INVITE_CONTENT_ID": 0xA4D120,
    "NETWORK_GET_GAMERTAG_FROM_HANDLE": 0xA4FED0,
    "NETWORK_MEMBER_ID_FROM_GAMER_HANDLE": 0xA502A0,
    "NETWORK_PLAYER_GET_NAME": 0xA50430,
    "NETWORK_PLAYER_GET_USERID": 0xA504B0,
    "GET_TIME_AS_STRING": 0xA54270,
    "GET_CLOUD_TIME_AS_STRING": 0xA54380,
    "GET_COMMERCE_ITEM_ID": 0xA56E50,
    "GET_COMMERCE_ITEM_NAME": 0xA56EC0,
    "GET_COMMERCE_PRODUCT_PRICE": 0xA56F30,
    "GET_COMMERCE_ITEM_CAT": 0xA57010,
    "GET_COMMERCE_ITEM_TEXTURENAME": 0xA57120,
    "UGC_GET_CREATE_CONTENT_ID": 0xA576A0,
    "UGC_GET_CONTENT_USER_ID": 0xA581C0,
    "UGC_GET_CONTENT_USER_NAME": 0xA582B0,
    "UGC_GET_CONTENT_PATH": 0xA58430,
    "TEXTURE_DOWNLOAD_GET_NAME": 0xA591F0,
    "GET_CONTROL_INSTRUCTIONAL_BUTTONS_STRING": 0xA6AD80,
    "GET_CONTROL_GROUP_INSTRUCTIONAL_BUTTONS_STRING": 0xA6AE30,
    "GET_PEDHEADSHOT_TXD_STRING": 0xA9D5F0,
    "GET_PLAYER_NAME": 0xAA95B0,
    "GET_NAME_OF_SCRIPT_WITH_THIS_ID": 0xAB12D0,
    "GET_THIS_SCRIPT_NAME": 0xAB13E0,
    "SC_INBOX_MESSAGE_GET_RAW_TYPE_AT_INDEX": 0xAB5A30,
    "SC_GET_NEW_ROCKSTAR_MSG": 0xAB5E80,
    "SC_ACCOUNT_INFO_GET_NICKNAME": 0xAB6EB0,
    "STAT_GET_STRING": 0xACF880,
    "STAT_GET_USER_ID": 0xACF9C0,
    "STAT_GET_LICENSE_PLATE": 0xACF9F0,
    "GET_CLIP_SET_FOR_SCRIPTED_GUN_TASK": 0xAF3B30,
    "GET_TASK_MOVE_NETWORK_STATE": 0xAF7C30,
    "_0x85FC953F6C6CBDE1": 0xB1D3B0,
    "GET_VEHICLE_NUMBER_PLATE_TEXT": 0xB1F280,
    "GET_DISPLAY_NAME_FROM_VEHICLE_MODEL": 0xB239B0,
    "GET_MAKE_NAME_FROM_VEHICLE_MODEL": 0xB23A30,
    "GET_VEHICLE_MOD_COLOR_1_NAME": 0xB26D80,
    "GET_VEHICLE_MOD_COLOR_2_NAME": 0xB26E10,
    "GET_MOD_TEXT_LABEL": 0xB27490,
    "GET_MOD_SLOT_NAME": 0xB27540,
    "GET_LIVERY_NAME": 0xB275E0,
    "GET_NAME_OF_ZONE": 0xB3C620,
}

def main():
    with open(NAT157, "r", encoding="utf-8") as f:
        n157_txt = f.read()

    off_by_name = dict(EXTRA_PS4_157_OFFSETS)
    for m in re.finditer(r"static\s+constexpr\s+uint64_t\s+OFF_([A-Za-z0-9_]+)\s*=\s*(0x[0-9a-fA-F]+)ULL;", n157_txt):
        name = m.group(1)
        val = int(m.group(2), 16)
        if val == 0xDEADBEEF:
            val = 0
        off_by_name[name] = val

    with open(NATH, "r", encoding="utf-8") as f:
        lines = f.readlines()

    entries = {}
    unresolved = []
    stubbed = []

    fn_re = re.compile(r"static\s+\S+(?:\s+\S+)*?\s+([A-Za-z0-9_]+)\s*\(.*?invoke<([^>]+)>\(\s*(0x[0-9a-fA-F]+)")
    for line in lines:
        m = fn_re.search(line)
        if not m:
            continue
        name = m.group(1)
        ret_type = m.group(2).strip()
        h = int(m.group(3), 16)
        is_str = 1 if ("char*" in ret_type or "char *" in ret_type or "PCHAR" in ret_type) else 0
        if name in off_by_name:
            off = off_by_name[name]
            entries[h] = (off, is_str)
            if off == 0:
                stubbed.append(name)
        else:
            alt = name[1:] if name.startswith("_") else "_" + name
            if alt in off_by_name:
                off = off_by_name[alt]
                entries[h] = (off, is_str)
                if off == 0:
                    stubbed.append(name)
            else:
                entries[h] = (0, is_str)
                unresolved.append(name)

    sorted_items = sorted(entries.items(), key=lambda kv: kv[0])
    os.makedirs(os.path.dirname(OUT_H), exist_ok=True)
    os.makedirs(os.path.dirname(OUT_CPP), exist_ok=True)

    with open(OUT_H, "w", encoding="utf-8") as f:
        f.write("""#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct Ps4NativeEntry {
    uint64_t hash;
    uint32_t offset;
    uint32_t flags; // bit 0: returns const char*
};

// Returns text offset relative to eboot base (0 if stubbed / unavailable on PS4 1.57).
// If out_flags != nullptr, stores flags (bit 0 = string return).
uint64_t ps4_resolve_native(uint64_t hash, uint32_t* out_flags);

#ifdef __cplusplus
}
#endif
""")

    with open(OUT_CPP, "w", encoding="utf-8") as f:
        f.write('#include "ps4_native_map.h"\n\n')
        f.write(f"// Auto-generated from MenyooSP natives.h & PS4 1.57 offsets: {len(sorted_items)} hashes\n")
        f.write(f"// Valid PS4 1.57 offsets: {sum(1 for _, (o, _) in sorted_items if o != 0)}, Safe stubs: {len(stubbed) + len(unresolved)}\n")
        f.write("static const Ps4NativeEntry g_native_table[] = {\n")
        for h, (off, is_str) in sorted_items:
            f.write(f"    {{ 0x{h:016X}ULL, 0x{off:08X}U, {is_str}U }},\n")
        f.write("};\n\n")
        f.write("static constexpr size_t g_native_count = sizeof(g_native_table) / sizeof(g_native_table[0]);\n\n")
        f.write("""extern "C" uint64_t ps4_resolve_native(uint64_t hash, uint32_t* out_flags) {
    size_t lo = 0;
    size_t hi = g_native_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uint64_t mid_hash = g_native_table[mid].hash;
        if (mid_hash == hash) {
            if (out_flags) {
                *out_flags = g_native_table[mid].flags;
            }
            return (uint64_t)g_native_table[mid].offset;
        }
        if (mid_hash < hash) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (out_flags) {
        *out_flags = 0;
    }
    return 0;
}
""")

    print(f"Generated {OUT_CPP}: {len(sorted_items)} hashes ({sum(1 for _, (o, _) in sorted_items if o != 0)} valid, {len(stubbed)} DEADBEEF->0, {len(unresolved)} safe-stubbed: {unresolved})")

if __name__ == "__main__":
    main()
