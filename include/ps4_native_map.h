#pragma once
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
