#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <orbis/libkernel.h>
#include <Detour.h>

#include "ps4_bridge.h"
#include "ps4_native_map.h"
#include "ps4_win_compat.h"
#include "main.h"

uint64_t g_ps4_game_base = 0;
uint64_t g_ps4_game_size = 0;

// MenyooSP DllMain entrypoint (implemented in source/ps4_overrides/main.cpp)
extern BOOL APIENTRY_MenyooSP_Init(HMODULE hModule);
extern void APIENTRY_MenyooSP_Shutdown(HMODULE hModule);

namespace {

// Verified PS4 GTA V CUSA00411 Update 1.57 offsets relative to eboot base
constexpr uint64_t OFF_IS_DLC_PRESENT     = 0x9D2B80ULL;
constexpr uint64_t OFF_GET_FRAME_COUNT    = 0x9F6430ULL;
constexpr uint64_t OFF_WORLD_PTR_PTR      = 0x3278708ULL;
constexpr uint64_t OFF_ENTITY_ADDRESS     = 0x1EE5180ULL;
constexpr uint64_t OFF_ADD_ENTITY_TO_POOL = 0xB41D30ULL;
constexpr uint64_t OFF_ENTITY_POOL        = 0x3EB2BE0ULL;
constexpr uint64_t OFF_PED_POOL           = 0x32786F0ULL;
constexpr uint64_t OFF_VEHICLE_POOL       = 0x36488B0ULL;
constexpr uint64_t OFF_SCRIPT_GLOBALS     = 0x3E0CFB8ULL;
constexpr uint64_t OFF_TLS_PICKUP_SLOT    = 0x311A700ULL;

constexpr uint64_t HASH_SYSTEM_WAIT       = 0x4EDE34FBADD967A6ULL;
constexpr uint64_t HASH_MATH_LOG10        = 0xE816E655DE37FE20ULL;

struct vec3_pad {
    float x, _padX, y, _padY, z, _padZ;
};

struct vec4_raw {
    float x, y, z, w;
};

struct NativeArg_s {
    uint64_t* returnValue;
    uint32_t  argCount;
    uint8_t   padding1[4];
    uint64_t* argValues;
    uint32_t  vectorCount;
    uint8_t   padding2[4];
    vec3_pad* argVectors[4];
    vec4_raw  tempVectors[4];
};

static Detour g_dlc_detour;
static bool   g_detour_active = false;
static bool   g_menyoosp_started = false;
static uint32_t g_last_frame = 0;

// Native invocation state (single-threaded on hooked game frame)
static uint64_t    g_cur_native_hash = 0;
static uint64_t    g_native_args[32];
static uint64_t    g_native_ret[4];
static NativeArg_s g_native_ctx;
static const char  g_empty_str[] = "";

// Cooperative fibers for ScriptHookV scriptRegister + WAIT()
constexpr size_t FIBER_STACK_SIZE = 1024 * 1024; // 1 MB per script fiber
constexpr size_t MAX_FIBERS = 4;

struct Ps4ScriptFiber {
    bool     used = false;
    bool     finished = false;
    void     (*entry)() = nullptr;
    uint8_t* stack_mem = nullptr;
    uint64_t fiber_rsp = 0;
    uint64_t wake_ms = 0;
};

static Ps4ScriptFiber  g_fibers[MAX_FIBERS];
static Ps4ScriptFiber* g_active_fiber = nullptr;
static uint64_t        g_main_rsp = 0;

extern "C" __attribute__((naked)) void ps4_swap_context(uint64_t* from_rsp, uint64_t to_rsp) {
    __asm__ volatile(
        "pushq %rbp\n\t"
        "pushq %rbx\n\t"
        "pushq %r12\n\t"
        "pushq %r13\n\t"
        "pushq %r14\n\t"
        "pushq %r15\n\t"
        "movq %rsp, (%rdi)\n\t"
        "movq %rsi, %rsp\n\t"
        "popq %r15\n\t"
        "popq %r14\n\t"
        "popq %r13\n\t"
        "popq %r12\n\t"
        "popq %rbx\n\t"
        "popq %rbp\n\t"
        "retq\n\t"
    );
}

static void ps4_fiber_trampoline() {
    if (g_active_fiber && g_active_fiber->entry) {
        g_active_fiber->entry();
    }
    if (g_active_fiber) {
        g_active_fiber->finished = true;
    }
    for (;;) {
        ps4_swap_context(&g_active_fiber->fiber_rsp, g_main_rsp);
    }
}

static void init_fiber_stack(Ps4ScriptFiber& f) {
    void* mem = nullptr;
    if (sceKernelMmap(nullptr, FIBER_STACK_SIZE, 0x03 /*RW*/, 0x1000 | 0x0002 /*MAP_ANON|MAP_PRIVATE*/, -1, 0, &mem) != 0 || !mem) {
        return;
    }
    f.stack_mem = reinterpret_cast<uint8_t*>(mem);
    uint64_t top = (reinterpret_cast<uint64_t>(f.stack_mem) + FIBER_STACK_SIZE) & ~0xFULL;
    // Align so upon ret into trampoline, rsp % 16 == 8
    uint64_t* sp = reinterpret_cast<uint64_t*>(top);
    *--sp = 0ULL; // dummy return addr above trampoline
    *--sp = reinterpret_cast<uint64_t>(&ps4_fiber_trampoline);
    // 6 callee-saved regs popped by ps4_swap_context: r15, r14, r13, r12, rbx, rbp
    *--sp = 0ULL; // rbp
    *--sp = 0ULL; // rbx
    *--sp = 0ULL; // r12
    *--sp = 0ULL; // r13
    *--sp = 0ULL; // r14
    *--sp = 0ULL; // r15
    f.fiber_rsp = reinterpret_cast<uint64_t>(sp);
}

static void free_all_fibers() {
    for (size_t i = 0; i < MAX_FIBERS; ++i) {
        if (g_fibers[i].stack_mem) {
            sceKernelMunmap(g_fibers[i].stack_mem, FIBER_STACK_SIZE);
        }
        g_fibers[i] = Ps4ScriptFiber{};
    }
    g_active_fiber = nullptr;
}

static inline uint32_t get_game_frame_count() {
    uint64_t ret[4] = {0};
    NativeArg_s ctx{};
    ctx.returnValue = ret;
    ctx.argCount = 0;
    ctx.argValues = nullptr;
    ctx.vectorCount = 0;
    typedef void (*NativeFn)(NativeArg_s*);
    NativeFn fn = reinterpret_cast<NativeFn>(g_ps4_game_base + OFF_GET_FRAME_COUNT);
    fn(&ctx);
    return static_cast<uint32_t>(ret[0]);
}

static inline bool is_world_ready() {
    if (!g_ps4_game_base) return false;
    uintptr_t worldPtrAddr = *reinterpret_cast<const uintptr_t*>(g_ps4_game_base + OFF_WORLD_PTR_PTR);
    if (!worldPtrAddr) return false;
    uintptr_t localPed = *reinterpret_cast<const uintptr_t*>(worldPtrAddr + 8);
    return localPed != 0;
}

static volatile bool g_in_hook = false;
static uint32_t g_trace_frames = 0;

static uint64_t dlc_present_hook(NativeArg_s* arg) {
    typedef uint64_t (*DlcFn)(NativeArg_s*);
    uint64_t res = Detour_Stub(&g_dlc_detour, DlcFn, arg);

    if (g_in_hook) {
        return res;
    }
    g_in_hook = true;

    uint32_t curFrame = get_game_frame_count();
    if (curFrame == g_last_frame) {
        g_in_hook = false;
        return res;
    }
    g_last_frame = curFrame;

    if (!is_world_ready()) {
        g_in_hook = false;
        return res;
    }

    if (!g_menyoosp_started) {
        g_menyoosp_started = true;
        ps4_boot_log("7. first world tick -> APIENTRY_MenyooSP_Init");
        APIENTRY_MenyooSP_Init(reinterpret_cast<HMODULE>(g_ps4_game_base));
        ps4_boot_log("8. APIENTRY_MenyooSP_Init returned");
#ifdef MENYOOSP_DEBUG_LOG
        ps4_notify("MenyooSP [4/4] World Init OK!");
#endif
    }

#ifdef MENYOOSP_DEBUG_LOG
    bool trace = (g_trace_frames < 10);
    if (trace) {
        char buf[64];
        snprintf(buf, sizeof(buf), "9. tick frame=%u", g_trace_frames);
        ps4_boot_log(buf);
    }
#endif

    uint64_t nowMs = ps4_get_tick_count64();
    for (size_t i = 0; i < MAX_FIBERS; ++i) {
        Ps4ScriptFiber& f = g_fibers[i];
        if (f.used && !f.finished && f.fiber_rsp && nowMs >= f.wake_ms) {
#ifdef MENYOOSP_DEBUG_LOG
            if (trace) {
                char buf[64];
                snprintf(buf, sizeof(buf), "  enter fiber %zu rsp=%p", i, (void*)f.fiber_rsp);
                ps4_boot_log(buf);
            }
#endif
            g_active_fiber = &f;
            ps4_swap_context(&g_main_rsp, f.fiber_rsp);
            g_active_fiber = nullptr;
#ifdef MENYOOSP_DEBUG_LOG
            if (trace) {
                char buf[64];
                snprintf(buf, sizeof(buf), "  exit fiber %zu", i);
                ps4_boot_log(buf);
            }
#endif
        }
    }
#ifdef MENYOOSP_DEBUG_LOG
    if (trace) {
        ++g_trace_frames;
    }
#endif
    g_in_hook = false;
    return res;
}

} // namespace

// ScriptHookV SDK API implementation for PS4

int createTexture(const char*) {
    return 0; // DxTexture::Exists() checks id != 0 and gracefully falls back to RAGE DRAW_SPRITE
}

void drawTexture(int, int, int, int, float, float, float, float, float, float, float, float, float, float, float, float) {
}

void presentCallbackRegister(PresentCallback) {}
void presentCallbackUnregister(PresentCallback) {}

static KeyboardHandler g_kb_handlers[8] = {nullptr};

void keyboardHandlerRegister(KeyboardHandler handler) {
    for (auto& h : g_kb_handlers) {
        if (!h) { h = handler; return; }
    }
}

void keyboardHandlerUnregister(KeyboardHandler handler) {
    for (auto& h : g_kb_handlers) {
        if (h == handler) { h = nullptr; }
    }
}

void scriptWait(DWORD time) {
    if (g_active_fiber) {
        g_active_fiber->wake_ms = (time == 0) ? 0 : (ps4_get_tick_count64() + time);
        ps4_swap_context(&g_active_fiber->fiber_rsp, g_main_rsp);
    } else {
        sceKernelUsleep(static_cast<uint32_t>(time) * 1000U);
    }
}

void scriptRegister(HMODULE, void(*LP_SCRIPT_MAIN)()) {
    if (!LP_SCRIPT_MAIN) return;
    for (size_t i = 0; i < MAX_FIBERS; ++i) {
        if (!g_fibers[i].used) {
            g_fibers[i].used = true;
            g_fibers[i].finished = false;
            g_fibers[i].entry = LP_SCRIPT_MAIN;
            g_fibers[i].wake_ms = 0;
            init_fiber_stack(g_fibers[i]);
            return;
        }
    }
}

void scriptRegisterAdditionalThread(HMODULE mod, void(*LP_SCRIPT_MAIN)()) {
    scriptRegister(mod, LP_SCRIPT_MAIN);
}

void scriptUnregister(HMODULE) {
    free_all_fibers();
}

void scriptUnregister(void(*LP_SCRIPT_MAIN)()) {
    for (size_t i = 0; i < MAX_FIBERS; ++i) {
        if (g_fibers[i].used && g_fibers[i].entry == LP_SCRIPT_MAIN) {
            if (g_fibers[i].stack_mem) {
                sceKernelMunmap(g_fibers[i].stack_mem, FIBER_STACK_SIZE);
            }
            g_fibers[i] = Ps4ScriptFiber{};
        }
    }
}

void nativeInit(UINT64 hash) {
    g_cur_native_hash = hash;
    memset(g_native_ret, 0, sizeof(g_native_ret));
    g_native_ctx.returnValue = g_native_ret;
    g_native_ctx.argCount = 0;
    g_native_ctx.argValues = g_native_args;
    g_native_ctx.vectorCount = 0;
}

void nativePush64(UINT64 val) {
    if (g_native_ctx.argCount < 32) {
        g_native_args[g_native_ctx.argCount++] = val;
    }
}

PUINT64 nativeCall() {
    if (g_cur_native_hash == HASH_SYSTEM_WAIT) {
        DWORD ms = g_native_ctx.argCount > 0 ? static_cast<DWORD>(g_native_args[0]) : 0;
        scriptWait(ms);
        return reinterpret_cast<PUINT64>(g_native_ret);
    }

    if (g_cur_native_hash == HASH_MATH_LOG10) {
        float v = 0.0f;
        if (g_native_ctx.argCount > 0) {
            uint32_t raw = static_cast<uint32_t>(g_native_args[0]);
            memcpy(&v, &raw, sizeof(v));
        }
        float out = (v > 0.0f) ? log10f(v) : 0.0f;
        uint32_t rawOut = 0;
        memcpy(&rawOut, &out, sizeof(rawOut));
        g_native_ret[0] = rawOut;
        return reinterpret_cast<PUINT64>(g_native_ret);
    }

    uint32_t flags = 0;
    uint64_t off = ps4_resolve_native(g_cur_native_hash, &flags);
#ifdef MENYOOSP_DEBUG_LOG
    static uint32_t s_native_trace = 0;
    bool log_this = (s_native_trace < 40);
    if (log_this) {
        char buf[96];
        snprintf(buf, sizeof(buf), "  N[%u] hash=0x%llx off=0x%llx argc=%u",
                 s_native_trace,
                 (unsigned long long)g_cur_native_hash,
                 (unsigned long long)off,
                 g_native_ctx.argCount);
        ps4_boot_log(buf);
        ++s_native_trace;
    }
#endif
    if (!off || !g_ps4_game_base) {
        if (flags & 1U) {
            g_native_ret[0] = reinterpret_cast<uint64_t>(g_empty_str);
        }
        return reinterpret_cast<PUINT64>(g_native_ret);
    }

    typedef void (*NativeHandlerFn)(NativeArg_s*);
    NativeHandlerFn handler = reinterpret_cast<NativeHandlerFn>(g_ps4_game_base + off);
    handler(&g_native_ctx);
#ifdef MENYOOSP_DEBUG_LOG
    if (log_this) {
        ps4_boot_log("  N_ok");
    }
#endif

    for (uint32_t i = 0; i < g_native_ctx.vectorCount && i < 4; ++i) {
        if (g_native_ctx.argVectors[i]) {
            g_native_ctx.argVectors[i]->x = g_native_ctx.tempVectors[i].x;
            g_native_ctx.argVectors[i]->y = g_native_ctx.tempVectors[i].y;
            g_native_ctx.argVectors[i]->z = g_native_ctx.tempVectors[i].z;
        }
    }

    if ((flags & 1U) && g_native_ret[0] == 0) {
        g_native_ret[0] = reinterpret_cast<uint64_t>(g_empty_str);
    }

    return reinterpret_cast<PUINT64>(g_native_ret);
}

PUINT64 getGlobalPtr(int globalId) {
    if (!g_ps4_game_base || globalId < 0) return nullptr;
    uint32_t idx = static_cast<uint32_t>(globalId);
    uint32_t block = idx >> 18;
    uint32_t offset = idx & 0x3FFFFU;
    if (block >= 64) return nullptr;
    uintptr_t* globalsTable = reinterpret_cast<uintptr_t*>(g_ps4_game_base + OFF_SCRIPT_GLOBALS);
    uintptr_t blockPtr = globalsTable[block];
    if (!blockPtr) return nullptr;
    return reinterpret_cast<PUINT64>(blockPtr + static_cast<size_t>(offset) * sizeof(uint64_t));
}

static int add_entity_handle(uintptr_t entPtr) {
    if (!entPtr || !g_ps4_game_base) return 0;
    typedef int (*AddFn)(uintptr_t);
    return reinterpret_cast<AddFn>(g_ps4_game_base + OFF_ADD_ENTITY_TO_POOL)(entPtr);
}

static inline bool is_valid_user_ptr(uintptr_t p) {
    return p >= 0x10000ULL && p < 0x0000800000000000ULL && (p & 0x7ULL) == 0;
}

int worldGetAllVehicles(int* arr, int arrSize) {
    if (!arr || arrSize <= 0 || !g_ps4_game_base) return 0;
    uintptr_t p1 = *reinterpret_cast<const uintptr_t*>(g_ps4_game_base + OFF_VEHICLE_POOL);
    if (!is_valid_user_ptr(p1)) return 0;
    uintptr_t vp = *reinterpret_cast<const uintptr_t*>(p1);
    if (!is_valid_user_ptr(vp)) return 0;
    uintptr_t poolAddress = *reinterpret_cast<const uintptr_t*>(vp + 0x00);
    uint32_t size = *reinterpret_cast<const uint32_t*>(vp + 0x08);
    uint64_t stride = *reinterpret_cast<const uint64_t*>(vp + 0x18);
    const uint32_t* bitArray = *reinterpret_cast<const uint32_t* const*>(vp + 0x30);
    if (!poolAddress || !bitArray || !stride || size > 65536U) return 0;

    int count = 0;
    for (uint32_t i = 0; i < size && count < arrSize; ++i) {
        uint32_t word = bitArray[i >> 5];
        if ((word >> (i & 0x1F)) & 1U) {
            uintptr_t slot = poolAddress + static_cast<uintptr_t>(i) * stride;
            uintptr_t ent = (stride == sizeof(uintptr_t)) ? *reinterpret_cast<const uintptr_t*>(slot) : slot;
            if (is_valid_user_ptr(ent)) {
                int h = add_entity_handle(ent);
                if (h) arr[count++] = h;
            }
        }
    }
    return count;
}

int worldGetAllPeds(int* arr, int arrSize) {
    if (!arr || arrSize <= 0 || !g_ps4_game_base) return 0;
    uintptr_t pp = *reinterpret_cast<const uintptr_t*>(g_ps4_game_base + OFF_PED_POOL);
    if (!is_valid_user_ptr(pp)) return 0;
    uintptr_t start = *reinterpret_cast<const uintptr_t*>(pp + 0x00);
    const uint8_t* byteArr = *reinterpret_cast<const uint8_t* const*>(pp + 0x08);
    int size = *reinterpret_cast<const int*>(pp + 0x10);
    int itemSize = *reinterpret_cast<const int*>(pp + 0x14);
    if (!start || !byteArr || size <= 0 || size > 65536 || itemSize <= 0) return 0;

    int count = 0;
    for (int i = 0; i < size && count < arrSize; ++i) {
        if ((byteArr[i] & 0x80) == 0) {
            uintptr_t ent = start + static_cast<uintptr_t>(i) * itemSize;
            if (is_valid_user_ptr(ent)) {
                int h = add_entity_handle(ent);
                if (h) arr[count++] = h;
            }
        }
    }
    return count;
}

int worldGetAllObjects(int* arr, int arrSize) {
    if (!arr || arrSize <= 0 || !g_ps4_game_base) return 0;
    uintptr_t ep = *reinterpret_cast<const uintptr_t*>(g_ps4_game_base + OFF_ENTITY_POOL);
    if (!is_valid_user_ptr(ep)) return 0;
    uintptr_t start = *reinterpret_cast<const uintptr_t*>(ep + 0x00);
    const uint8_t* byteArr = *reinterpret_cast<const uint8_t* const*>(ep + 0x08);
    int size = *reinterpret_cast<const int*>(ep + 0x10);
    int itemSize = *reinterpret_cast<const int*>(ep + 0x14);
    if (!start || !byteArr || size <= 0 || size > 65536 || itemSize <= 0) return 0;

    int count = 0;
    for (int i = 0; i < size && count < arrSize; ++i) {
        uint8_t flag = byteArr[i];
        if ((flag & 0x80) == 0 && (flag & 0x7F) != 0) {
            uintptr_t ent = *reinterpret_cast<const uintptr_t*>(start + static_cast<uintptr_t>(i) * itemSize + 8);
            if (is_valid_user_ptr(ent) && *reinterpret_cast<const uint8_t*>(ent + 0x28) == 5) {
                arr[count++] = (i << 8) | flag;
            }
        }
    }
    return count;
}

int worldGetAllPickups(int* arr, int arrSize) {
    (void)arr;
    (void)arrSize;
    return 0;
}

BYTE* getScriptHandleBaseAddress(int handle) {
    if (!g_ps4_game_base) return nullptr;
    typedef uintptr_t (*GetAddrFn)(int);
    return reinterpret_cast<BYTE*>(reinterpret_cast<GetAddrFn>(g_ps4_game_base + OFF_ENTITY_ADDRESS)(handle));
}

eGameVersion getGameVersion() {
    return VER_1_0_2802_0;
}

extern "C" void ps4_menyoosp_init(uint64_t base_addr, uint64_t code_size) {
    g_ps4_game_base = base_addr;
    g_ps4_game_size = code_size;
    if (!g_ps4_game_base || g_detour_active) return;

    Detour_Construct(&g_dlc_detour, DetourMode_x64);
    Detour_DetourFunction(&g_dlc_detour, g_ps4_game_base + OFF_IS_DLC_PRESENT, reinterpret_cast<void*>(&dlc_present_hook));
    g_detour_active = true;
}

extern "C" void ps4_menyoosp_shutdown(void) {
    if (g_detour_active) {
        Detour_RestoreFunction(&g_dlc_detour);
        Detour_Destroy(&g_dlc_detour);
        g_detour_active = false;
    }
    if (g_menyoosp_started) {
        APIENTRY_MenyooSP_Shutdown(reinterpret_cast<HMODULE>(g_ps4_game_base));
        g_menyoosp_started = false;
    }
    free_all_fibers();
}
