#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

extern uint64_t g_ps4_game_base;
extern uint64_t g_ps4_game_size;

// Lifecycle called from ps4_entry.c
void ps4_menyoosp_init(uint64_t base_addr, uint64_t code_size);
void ps4_menyoosp_shutdown(void);

// Run C++ static constructors/destructors for PRX cleanly
void ps4_run_init_array(void);
void ps4_run_fini_array(void);

// Boot diagnostics
void ps4_boot_log(const char *msg);
void ps4_notify(const char *msg);

#ifdef __cplusplus
}
#endif
