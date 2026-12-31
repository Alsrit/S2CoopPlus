#include "il2cpp_api.h"
#include "hook_x64.h"

#include <stdio.h>
#include <string.h>

static HMODULE        g_self_module = NULL;
static HANDLE         g_init_thread = NULL;
static volatile LONG  g_shutting_down = 0;
static volatile LONG  g_mod_active    = 0;

static bool ascii_wcsieq(const WCHAR *a, const WCHAR *b) {
    while (*a && *b) {
        WCHAR ca = *a;
        WCHAR cb = *b;
        if (ca >= L'A' && ca <= L'Z') ca = (WCHAR)(ca + (L'a' - L'A'));
        if (cb >= L'A' && cb <= L'Z') cb = (WCHAR)(cb + (L'a' - L'A'));
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return (*a == L'\0' && *b == L'\0');
}

static bool s2cp_is_allowed_host_process(void) {
    WCHAR env_buf[8];
    DWORD en = GetEnvironmentVariableW(L"S2CP_ALLOW_ANY_HOST", env_buf, 8);
    if (en > 0 && env_buf[0] == L'1') {
        return true;
    }

    WCHAR exe_path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(NULL, exe_path, (DWORD)(sizeof(exe_path) / sizeof(exe_path[0])));
    if (n == 0 || n >= (DWORD)(sizeof(exe_path) / sizeof(exe_path[0]))) {
        return false;
    }

    const WCHAR *base = exe_path;
    for (DWORD i = 0; i < n; ++i) {
        if (exe_path[i] == L'\\' || exe_path[i] == L'/') {
            base = &exe_path[i + 1];
        }
    }

    return ascii_wcsieq(base, L"Synthetik2.exe") || ascii_wcsieq(base, L"wine_probe.exe");
}

static void wide_to_utf8(const WCHAR *w, char *out, size_t cap) {
    if (!w || !out || cap == 0u) return;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
    }
}

static void load_ini_config(void) {
    s2cp_config_set_defaults(&g_cfg);

    WCHAR ini_w[MAX_PATH * 2];
    size_t len = wcslen(g_mod_dir);
    if (len + 32u < sizeof(ini_w) / sizeof(ini_w[0])) {
        wcscpy(ini_w, g_mod_dir);
        if (len > 0u && ini_w[len - 1u] != L'\\' && ini_w[len - 1u] != L'/') {
            ini_w[len++] = L'\\';
            ini_w[len]   = L'\0';
        }
        wcscat(ini_w, L"S2CoopPlus.ini");
        char ini_utf8[MAX_PATH * 4];
        wide_to_utf8(ini_w, ini_utf8, sizeof(ini_utf8));
        if (s2cp_config_load_file(&g_cfg, ini_utf8)) {
            s2cp_log(1, "Loaded config from %s", ini_utf8);
        } else {
            s2cp_log(1, "Config %s not found; using safe defaults", ini_utf8);
        }
    }
}

static DWORD WINAPI s2cp_init_worker(LPVOID param) {
    (void)param;

    if (!s2cp_is_allowed_host_process()) {
        return 0;
    }

    s2cp_log_init(g_mod_dir);
    load_ini_config();

    g_local_platform = s2cp_detect_local_platform();
    s2cp_log(1, "S2CoopPlus v1.0 initializing (platform=%s, build=%u)",
             s2cp_platform_name(g_local_platform), (unsigned)g_game_build);

    s2cp_hooks_init();
    s2cp_veh_install();
    s2cp_il2cpp_install_loader_hooks();

    s2cp_log(1, "Waiting for GameAssembly.dll and il2cpp_init completion...");
    if (!s2cp_il2cpp_wait_init(30000u, &g_shutting_down)) {
        s2cp_log(0, "ERR: Timed out waiting for il2cpp_init (GameAssembly=%p)",
                 (void *)GetModuleHandleW(L"GameAssembly.dll"));
        s2cp_il2cpp_remove_loader_hooks();
        return 1;
    }

    s2cp_il2cpp_remove_loader_hooks();

    if (!s2cp_il2cpp_init()) {
        s2cp_log(0, "ERR: Failed to resolve IL2CPP C API exports from GameAssembly.dll");
        return 1;
    }

    s2cp_log(1, "GameAssembly.dll base=0x%llX; waiting for IL2CPP assemblies...",
             (unsigned long long)g_il2cpp.base_addr);

    if (!s2cp_il2cpp_wait_assemblies(30000u)) {
        s2cp_log(0, "ERR: Timed out waiting for Framework.dll / Synthetik2.dll / FFGClientSDK.dll");
        return 1;
    }

    /* Attach worker thread to IL2CPP VM so metadata queries / method lookups are safe. */
    s2cp_il2cpp_ensure_thread_attached();

    bool net_ok = s2cp_net_hooks_install();
    bool gp_ok  = s2cp_gameplay_hooks_install();

    s2cp_il2cpp_detach_current_thread();

    s2cp_log(1, "S2CoopPlus READY (net_hooks=%s, gameplay_hooks=%s, enable_netcode=%d, enable_events=%d, zero_ai=1)",
             net_ok ? "OK" : "PARTIAL",
             gp_ok ? "OK" : "PARTIAL",
             g_cfg.enable_netcode_fixes ? 1 : 0,
             g_cfg.enable_event_director ? 1 : 0);

    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self_module = hinst;
        DisableThreadLibraryCalls(hinst);

        if (!s2cp_is_allowed_host_process()) {
            return TRUE;
        }
        InterlockedExchange(&g_mod_active, 1);

        DWORD len = GetModuleFileNameW(hinst, g_mod_dir,
                                       (DWORD)(sizeof(g_mod_dir) / sizeof(g_mod_dir[0]) - 32));
        if (len > 0 && len < (DWORD)(sizeof(g_mod_dir) / sizeof(g_mod_dir[0]))) {
            DWORD sep = 0;
            for (DWORD i = len; i > 0; --i) {
                if (g_mod_dir[i - 1] == L'\\' || g_mod_dir[i - 1] == L'/') {
                    sep = i;
                    break;
                }
            }
            g_mod_dir[sep] = L'\0';
        } else {
            wcscpy(g_mod_dir, L".\\");
        }

        g_init_thread = CreateThread(NULL, 0, s2cp_init_worker, NULL, 0, NULL);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (InterlockedCompareExchange(&g_mod_active, 0, 0) == 0) {
            return TRUE;
        }
        InterlockedExchange(&g_shutting_down, 1);
        if (g_init_thread) {
            WaitForSingleObject(g_init_thread, 250);
            CloseHandle(g_init_thread);
            g_init_thread = NULL;
        }
        if (reserved == NULL) {
            s2cp_il2cpp_remove_loader_hooks();
            s2cp_hook_remove_all();
            s2cp_gameplay_hooks_shutdown();
            s2cp_net_hooks_shutdown();
            s2cp_veh_uninstall();
            s2cp_hooks_shutdown();
            s2cp_log_close();
        }
    }
    return TRUE;
}
