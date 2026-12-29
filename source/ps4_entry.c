#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>
#include <GoldHEN.h>

#include "ps4_bridge.h"

#define attr_public __attribute__((visibility("default")))
#define attr_module_hidden __attribute__((weak)) __attribute__((visibility("hidden")))

attr_public const char *g_pluginName = "menyoosp_ps4";
attr_public const char *g_pluginDesc = "MenyooSP full port for PS4 GTA V CUSA00411 (v1.57)";
attr_public const char *g_pluginAuth = "MAFINS / PS4 Port @adri22235";
attr_public uint32_t g_pluginVersion = 0x01050000;

static volatile bool g_stopping = false;
static struct proc_info g_procInfo;

void ps4_notify(const char *msg) {
    OrbisNotificationRequest req;
    memset(&req, 0, sizeof(req));
    req.type = NotificationRequest;
    req.useIconImageUri = 1;
    req.targetId = -1;
    snprintf(req.iconUri, sizeof(req.iconUri), "cxml://psnotification/tex_icon_system");
    snprintf(req.message, sizeof(req.message), "%s", msg);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

#ifdef MENYOOSP_DEBUG_LOG
static int g_boot_log_fd = -1;

void ps4_boot_log(const char *line) {
    char buf[256];
    int len = snprintf(buf, sizeof(buf), "%s\n", line);
    if (len <= 0) return;
    if (g_boot_log_fd < 0) {
        g_boot_log_fd = sceKernelOpen("/data/menyoosp_boot.log", O_WRONLY | O_CREAT | O_APPEND, 0777);
    }
    if (g_boot_log_fd >= 0) {
        sceKernelWrite(g_boot_log_fd, buf, (size_t)len);
    }
}
#else
void ps4_boot_log(const char *line) {
    (void)line;
}
#endif

static void *menyoosp_boot_thread(void *arg) {
    (void)arg;
    ps4_boot_log("2. boot_thread start");
#ifdef MENYOOSP_DEBUG_LOG
    ps4_notify("MenyooSP [1/4] thread start");
#endif
    // Wait briefly so game ELF & modules finish initial map before hook attach
    sceKernelSleep(6);
    if (g_stopping) {
        ps4_boot_log("2b. stopping before init_array");
        return NULL;
    }

#ifdef MENYOOSP_DEBUG_LOG
    ps4_notify("MenyooSP [2/4] init_array...");
#endif
    ps4_boot_log("3. running ps4_run_init_array");
    ps4_run_init_array();
#ifdef MENYOOSP_DEBUG_LOG
    ps4_notify("MenyooSP [3/4] detour...");
#endif
    ps4_boot_log("4. running ps4_menyoosp_init");
    ps4_menyoosp_init(g_procInfo.base_address, 0x3F80000ULL);
    ps4_boot_log("5. sending notify_msg");
    ps4_notify("MenyooSP PS4 (1.57) loaded!\nOpen: R1 + Left (D-Pad)");
    ps4_boot_log("6. boot_thread done");
    return NULL;
}

int32_t attr_public plugin_load(int32_t argc, const char *argv[]) {
    (void)argc;
    (void)argv;
#ifdef MENYOOSP_DEBUG_LOG
    {
        if (g_boot_log_fd >= 0) {
            sceKernelClose(g_boot_log_fd);
            g_boot_log_fd = -1;
        }
        int fd = sceKernelOpen("/data/menyoosp_boot.log", O_WRONLY | O_CREAT | O_TRUNC, 0777);
        if (fd >= 0) {
            const char *hdr = "1. plugin_load enter\n";
            sceKernelWrite(fd, hdr, strlen(hdr));
            g_boot_log_fd = fd;
        }
    }
#endif
    if (sys_sdk_proc_info(&g_procInfo) != 0) {
        ps4_boot_log("1e. sys_sdk_proc_info failed");
        ps4_notify("MenyooSP ERR: proc_info");
        return -1;
    }
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "1b. pid=%d base=0x%llx title=%s",
                 g_procInfo.pid,
                 (unsigned long long)g_procInfo.base_address,
                 g_procInfo.titleid);
        ps4_boot_log(buf);
    }

    g_stopping = false;
    OrbisPthread tid = 0;
    int rc = scePthreadCreate(&tid, NULL, menyoosp_boot_thread, NULL, "menyoosp_boot");
    if (rc != 0) {
        char buf[64];
        snprintf(buf, sizeof(buf), "1f. scePthreadCreate failed rc=0x%x", rc);
        ps4_boot_log(buf);
        return -1;
    }
    ps4_boot_log("1c. plugin_load returning 0");
    return 0;
}

int32_t attr_public plugin_unload(int32_t argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    g_stopping = true;
    ps4_menyoosp_shutdown();
    ps4_run_fini_array();
    return 0;
}

int32_t attr_module_hidden module_start(int64_t argc, const void *args) {
    (void)argc;
    (void)args;
    return 0;
}

int32_t attr_module_hidden module_stop(int64_t argc, const void *args) {
    (void)argc;
    (void)args;
    return 0;
}
