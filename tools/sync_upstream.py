#!/usr/bin/env python3
"""Synchronizes MenyooSP/Solution/source into plugin_src/menyoosp_ps4/menyoosp_src
and applies clean POSIX/LP64/Orbis source normalizations without modifying upstream.
"""
import os
import re
import shutil

DST_BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_ROOT = os.environ.get("MENYOOSP_UPSTREAM_SRC", os.path.join(DST_BASE, "../MenyooSP/Solution/source"))
EXT_JSON = os.environ.get("MENYOOSP_UPSTREAM_JSON", os.path.join(DST_BASE, "../MenyooSP/Solution/external/json"))
PUGI_HPP = os.environ.get("PUGI_HPP", os.path.join(DST_BASE, "external/pugixml/src/pugixml.hpp"))
PUGI_CFG = os.environ.get("PUGI_CFG", os.path.join(DST_BASE, "external/pugixml/src/pugiconfig.hpp"))
PUGI_CPP = os.environ.get("PUGI_CPP", os.path.join(DST_BASE, "external/pugixml/src/pugixml.cpp"))

DST_SRC = os.path.join(DST_BASE, "menyoosp_src")
DST_EXT = os.path.join(DST_BASE, "external")

OVERRIDDEN_CPPS = {
    "main.cpp",
    "Memory/GTAmemory.cpp",
    "Util/ExePath.cpp",
    "Util/FileLogger.cpp",
    "Util/keyboard.cpp",
    "Scripting/DxHookIMG.cpp",
    "Misc/JumpAroundMode.cpp",
}

def fix_includes_and_types(rel_path, text):
    def repl_inc(m):
        return m.group(1) + m.group(2).replace("\\", "/") + m.group(3)
    text = re.sub(r'^([ \t]*#include[ \t]*[<"])([^>"]+)([>"])', repl_inc, text, flags=re.M)

    text = re.sub(r'^([ \t]*#pragma[ \t]+comment\s*\()', r'// \1', text, flags=re.M)

    text = re.sub(r'\btypedef\s+unsigned\s+long\s+long\s+size_t\s*;', '#include <stddef.h>', text)
    text = re.sub(r'\btypedef\s+unsigned\s+long\s+DWORD\b', 'typedef uint32_t DWORD', text)
    text = re.sub(r'\btypedef\s+unsigned\s+long\s+Hash\b', 'typedef uint32_t Hash', text)
    text = re.sub(r'\btypedef\s+unsigned\s+long\s+DWORD\s*,\s*Hash\s*;', 'typedef uint32_t DWORD, Hash;', text)

    if rel_path == "Natives/types.h":
        text = text.replace("typedef DWORD Void;", "typedef uint32_t Void;")
        text = text.replace("typedef DWORD Any;", "typedef uint32_t Any;")
        text = text.replace("typedef DWORD uint;", "typedef uint32_t uint;")
        text = "#pragma once\n#include <stdint.h>\n" + text.replace("#pragma once", "", 1)

    if rel_path == "main.h":
        text = "#include <stdint.h>\n" + text
        text = text.replace("typedef unsigned __int8 BYTE;", "typedef uint8_t BYTE;")
        text = text.replace("typedef unsigned long DWORD;", "typedef uint32_t DWORD;")
        text = text.replace("typedef int BOOL;", "typedef int32_t BOOL;")

    if rel_path == "Memory/GTAmemory.h":
        # Match PS4 1.57 Blipx layout (+0x5E infoIDType) & BlipList count (1700)
        text = text.replace(
            "\t__int16 iRotation; //0x0054 Heading\n\tBYTE bInfoIDType; //0x0056 GET_BLIP_INFO_ID_TYPE\n\tBYTE bZIndex; //0x0057 \n\tBYTE bDisplay; //0x0058  Also Visibility 0010\n\tBYTE bAlpha; //0x0059",
            "\t__int16 iRotation; //0x0054 Heading\n\tchar _0x0056[8];\n\tBYTE bInfoIDType; //0x005E GET_BLIP_INFO_ID_TYPE\n\tBYTE bZIndex;\n\tBYTE bDisplay;\n\tBYTE bAlpha;"
        )
        text = text.replace("Blipx* m_Blips[1500];", "Blipx* m_Blips[1700];")

    text = re.sub(r'\bclass\s+([A-Za-z0-9_]+)\s+abstract\b', r'class \1', text)

    text = re.sub(r'\b([0-9]+)(?:i8|i16|i32|I8|I16|I32)\b', r'\1', text)
    text = re.sub(r'\b([0-9]+)(?:ui8|ui16|ui32|Ui8|Ui16|Ui32|UI8|UI16|UI32)\b', r'\1U', text)
    text = re.sub(r'\b([0-9]+)(?:i64|I64)\b', r'\1LL', text)
    text = re.sub(r'\b([0-9]+)(?:ui64|Ui64|UI64)\b', r'\1ULL', text)

    text = text.replace('+ "\\\\" +', '+ "/" +')
    text = text.replace('+ "\\\\"', '+ "/"')
    text = text.replace('"\\\\menyooStuff\\\\"', '"/menyooStuff/"')
    text = re.sub(r'(\+\s*)"\\\\"(\s*\+)', r'\1"/"\2', text)
    text = re.sub(r'(\+\s*)"\\\\"', r'\1"/"', text)
    text = text.replace('"\\\\"', '"/"')
    text = text.replace("rfind(\"\\\\\")", "rfind('/')")
    text = text.replace('rfind("\\\\")', "rfind('/')")
    text = text.replace(".rfind('\\\\')", ".rfind('/')")
    text = text.replace('"Clock\\\\"', '"Clock/"')
    text = text.replace('"Vehicle Previews\\\\"', '"Vehicle Previews/"')

    if rel_path == "Scripting/ModelNames.cpp":
        text = text.replace('(const wchar_t*)(GetPathffW(Pathff::Main, true) + (L"PedList.xml")).c_str()',
                            '(GetPathffA(Pathff::Main, true) + "PedList.xml").c_str()')
        text = text.replace('(const wchar_t*)(GetPathffW(Pathff::Main, true) + (L"VehicleList.xml")).c_str()',
                            '(GetPathffA(Pathff::Main, true) + "VehicleList.xml").c_str()')
        text = text.replace('std::ifstream fin((GetPathffW(Pathff::Main, true) + (L"PropList.txt")).c_str());',
                            'std::ifstream fin((GetPathffA(Pathff::Main, true) + "PropList.txt").c_str());')

    if rel_path == "Submenus/AnimalRiding.cpp":
        text = text.replace('(const wchar_t*)(GetPathffW(Pathff::Main, true) + (L"AnimalRidingData.xml")).c_str()',
                            '(GetPathffA(Pathff::Main, true) + "AnimalRidingData.xml").c_str()')

    if rel_path == "Menu/MenuConfig.cpp":
        text = re.sub(r'SetFileAttributesW\([^;]+;', '// SetFileAttributesW skipped on POSIX/Orbis', text)

    if rel_path == "Scripting/GTAvehicle.cpp":
        text = text.replace(
            'static tCVehicle__GetDoorByID CVehicle__GetDoorByID = (tCVehicle__GetDoorByID)(MemryScan::PatternScanner::FindPattern("EB 03 49 8B C0 0F BF 40 0C") - 0x25);\n'
            '\t\t// C1 E8 14 A8 01 0F 85 ? ? ? ? 33 DB - 0x1A\n'
            '\t\ttypedef void(__thiscall * tCVehicleDoor__Fix)(CVehicleDoor* This, CVehicle* veh);\n'
            '\t\tstatic tCVehicleDoor__Fix CVehicleDoor__Fix = (tCVehicleDoor__Fix)(MemryScan::PatternScanner::FindPattern("C1 E8 14 A8 01 0F 85 ? ? ? ? 33 DB") - 0x1A);\n\n'
            '\t\tCVehicle* veh = (CVehicle*)this->MemoryAddress();\n'
            '\t\tCVehicleDoor* vehDoor = CVehicle__GetDoorByID(veh, doorId);\n'
            '\t\tCVehicleDoor__Fix(vehDoor, veh);',
            'static auto p1 = MemryScan::PatternScanner::FindPattern("EB 03 49 8B C0 0F BF 40 0C");\n'
            '\t\tstatic auto p2 = MemryScan::PatternScanner::FindPattern("C1 E8 14 A8 01 0F 85 ? ? ? ? 33 DB");\n'
            '\t\tif (!p1 || !p2) { SET_VEHICLE_FIXED(this->mHandle); return; }\n'
            '\t\tstatic tCVehicle__GetDoorByID CVehicle__GetDoorByID = (tCVehicle__GetDoorByID)(p1 - 0x25);\n'
            '\t\ttypedef void(__thiscall * tCVehicleDoor__Fix)(CVehicleDoor* This, CVehicle* veh);\n'
            '\t\tstatic tCVehicleDoor__Fix CVehicleDoor__Fix = (tCVehicleDoor__Fix)(p2 - 0x1A);\n\n'
            '\t\tCVehicle* veh = (CVehicle*)this->MemoryAddress();\n'
            '\t\tif (veh) { CVehicleDoor* vehDoor = CVehicle__GetDoorByID(veh, doorId); if (vehDoor) CVehicleDoor__Fix(vehDoor, veh); }'
        )

    if rel_path == "Scripting/Model.cpp":
        # Use PS4 1.57 GetModelInfo directly for Model::MemoryAddress
        text = '#include "ps4_bridge.h"\n' + text
        text = text.replace(
            '\tUINT64 Model::MemoryAddress() const\n\t{\n\t\tstatic UINT64 _gtaModelMemoryAddressAddr = MemryScan::PatternScanner::FindPattern("\\x80\\xF9\\x05\\x75\\x08\\x48\\x05\\x00\\x00\\x00\\x00", "xxxxxxx????");\n\t\tif (_gtaModelMemoryAddressAddr)\n\t\t{\n\t\t\tstatic UINT64(*_gtaModelGetInfo)(int, __int64) = (UINT64(*)(int, __int64))(*(int*)(_gtaModelMemoryAddressAddr - 0x12) + _gtaModelMemoryAddressAddr - 0x12 + 0x4);\n\n\t\t\tint data = 0xFFFF;\n\t\t\treturn _gtaModelGetInfo(this->hash, (__int64)&data);\n\t\t}\n\t\treturn NULL;\n\t}',
            '\tUINT64 Model::MemoryAddress() const\n\t{\n\t\tif (!::g_ps4_game_base) return 0;\n\t\ttypedef UINT64 (*GetModelInfoFn)(uint32_t, int*);\n\t\tauto fn = reinterpret_cast<GetModelInfoFn>(::g_ps4_game_base + 0x1E29980ULL);\n\t\tint data = 0xFFFF;\n\t\treturn fn(this->hash, &data);\n\t}'
        )

    if rel_path in ("Submenus/Spooner/EntityManagement.h", "Submenus/Spooner/EntityManagement.cpp"):
        text = text.replace("inline void DeleteAllPropsInDb()", "void DeleteAllPropsInDb()")
        text = text.replace("inline void DeleteAllPedsInDb()", "void DeleteAllPedsInDb()")
        text = text.replace("inline void DeleteAllVehiclesInDb()", "void DeleteAllVehiclesInDb()")

    if rel_path in ("Submenus/Spooner/MarkerManagement.h", "Submenus/Spooner/MarkerManagement.cpp"):
        text = text.replace("inline std::vector<SpoonerMarker>::iterator RemoveMarker(", "std::vector<SpoonerMarker>::iterator RemoveMarker(")

    if rel_path in ("Scripting/Game.h", "Scripting/Game.cpp"):
        text = text.replace("inline bool DoesGXTEntryExist(", "bool DoesGXTEntryExist(")

    if rel_path == "Scripting/Checkpoint.cpp":
        text = text.replace(
            '\tif (memoryAddress)\n\t{\n\t\treturn GTAmemory::ReadVector3(memoryAddress);\n\t}\n\treturn Vector3();',
            '\tif (memoryAddress)\n\t{\n\t\treturn GTAmemory::ReadVector3(memoryAddress);\n\t}\n\treturn Vector3();'
        )
        text = text.replace(
            '\tif (memoryAddress)\n\t{\n\t\tGTAmemory::ReadVector3(memoryAddress);\n\t}\n\telse return Vector3();',
            '\tif (memoryAddress)\n\t{\n\t\treturn GTAmemory::ReadVector3(memoryAddress);\n\t}\n\treturn Vector3();'
        )
        text = text.replace(
            '\tif (memoryAddress)\n\t{\n\t\tGTAmemory::ReadVector3(memoryAddress + 16);\n\t}\n\telse return Vector3();',
            '\tif (memoryAddress)\n\t{\n\t\treturn GTAmemory::ReadVector3(memoryAddress + 16);\n\t}\n\treturn Vector3();'
        )

    text = text.replace(
        "DIR* dir_point = opendir(_dir.c_str());\n\t\t\tdirent* entry = readdir(dir_point);",
        "DIR* dir_point = opendir(_dir.c_str());\n\t\t\tdirent* entry = dir_point ? readdir(dir_point) : nullptr;"
    )
    text = text.replace(
        "DIR* dir_point = opendir(_dir.c_str());\n\t\tdirent* entry = readdir(dir_point);",
        "DIR* dir_point = opendir(_dir.c_str());\n\t\tdirent* entry = dir_point ? readdir(dir_point) : nullptr;"
    )
    text = text.replace(
        "DIR* dir_point = opendir(_dir.c_str());\n\t\t\t\tdirent* entry = readdir(dir_point);",
        "DIR* dir_point = opendir(_dir.c_str());\n\t\t\t\tdirent* entry = dir_point ? readdir(dir_point) : nullptr;"
    )

    if rel_path.endswith(".h") and "typedef uint32_t" in text and "<stdint.h>" not in text and "<cstdint>" not in text:
        text = text.replace("#pragma once", "#pragma once\n#include <stdint.h>", 1)

    return text

def write_if_changed(path, text):
    if os.path.exists(path):
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            if f.read() == text:
                return
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)

def main():
    os.makedirs(DST_SRC, exist_ok=True)

    copied = 0
    for root, dirs, files in os.walk(SRC_ROOT):
        dirs[:] = [d for d in dirs if d != "_Build"]
        for fname in files:
            if not (fname.endswith(".cpp") or fname.endswith(".h") or fname.endswith(".hpp") or fname.endswith(".c")):
                continue
            src_file = os.path.join(root, fname)
            rel_path = os.path.relpath(src_file, SRC_ROOT).replace("\\", "/")
            if rel_path in OVERRIDDEN_CPPS:
                continue
            dst_file = os.path.join(DST_SRC, rel_path)
            os.makedirs(os.path.dirname(dst_file), exist_ok=True)
            with open(src_file, "r", encoding="utf-8", errors="replace") as f:
                content = f.read()
            patched = fix_includes_and_types(rel_path, content)
            write_if_changed(dst_file, patched)
            copied += 1

    dst_json = os.path.join(DST_EXT, "json")
    if os.path.exists(dst_json):
        shutil.rmtree(dst_json)
    shutil.copytree(EXT_JSON, dst_json)

    dst_pugi_src = os.path.join(DST_EXT, "pugixml", "src")
    os.makedirs(dst_pugi_src, exist_ok=True)
    shutil.copy2(PUGI_HPP, os.path.join(dst_pugi_src, "pugixml.hpp"))
    shutil.copy2(PUGI_CPP, os.path.join(dst_pugi_src, "pugixml.cpp"))
    with open(PUGI_CFG, "r", encoding="utf-8") as f:
        cfg_lines = f.readlines()
    with open(os.path.join(dst_pugi_src, "pugiconfig.hpp"), "w", encoding="utf-8") as f:
        for line in cfg_lines:
            if line.strip() in ("#define PUGIXML_NO_EXCEPTIONS", "#define PUGIXML_NO_STL"):
                continue
            f.write(line)

    dst_dirent = os.path.join(DST_EXT, "dirent", "include")
    os.makedirs(dst_dirent, exist_ok=True)
    with open(os.path.join(dst_dirent, "dirent.h"), "w", encoding="utf-8") as f:
        f.write("#pragma once\n#include_next <dirent.h>\n")

    print(f"Synced {copied} normalized source/header files to {DST_BASE}")

if __name__ == "__main__":
    main()
