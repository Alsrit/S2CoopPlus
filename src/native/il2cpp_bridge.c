#include "il2cpp_api.h"
#include "hook_x64.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

s2cp_il2cpp_api_t g_il2cpp;
s2cp_config_t     g_cfg;
uint8_t           g_local_platform = S2CP_PLATFORM_UNKNOWN;
uint32_t          g_mod_hash       = 0x53324350u; /* "S2CP" */
uint32_t          g_depot_hash     = 0x77701001u; /* Depot 777001_1001 */
uint32_t          g_game_build     = 23399302u;
WCHAR             g_mod_dir[MAX_PATH * 2];

static CRITICAL_SECTION g_log_cs;
static bool             g_log_cs_init       = false;
static FILE            *g_log_file          = NULL;
static uint64_t         g_log_last_flush_ms = 0ULL;
static bool             g_log_rotated_prev  = false;

static PVOID            g_veh_handle  = NULL;
static DWORD            g_veh_tls     = TLS_OUT_OF_INDEXES;
static volatile LONG    g_veh_fault_count   = 0;
static volatile LONG    g_managed_exc_count = 0;

void s2cp_log_init(const WCHAR *dir_path) {
    if (!g_log_cs_init) {
        InitializeCriticalSection(&g_log_cs);
        g_log_cs_init = true;
    }
    EnterCriticalSection(&g_log_cs);
    if (!g_log_file && dir_path) {
        WCHAR base_dir[MAX_PATH * 2];
        WCHAR log_path[MAX_PATH * 2];
        WCHAR prev_path[MAX_PATH * 2];
        size_t len = wcslen(dir_path);
        const size_t cap = sizeof(log_path) / sizeof(log_path[0]);
        /* Reserve room for optional separator + "S2CoopPlus-prev.log" (19 chars) + NUL */
        if (len + 32u < cap) {
            wcscpy(base_dir, dir_path);
            if (len > 0u && base_dir[len - 1u] != L'\\' && base_dir[len - 1u] != L'/') {
                base_dir[len++] = L'\\';
                base_dir[len]   = L'\0';
            }
            wcscpy(log_path, base_dir);
            wcscat(log_path, L"S2CoopPlus.log");
            wcscpy(prev_path, base_dir);
            wcscat(prev_path, L"S2CoopPlus-prev.log");

            /* Preserve non-empty previous session log (matching Unity's Player.log -> Player-prev.log) */
            g_log_rotated_prev = false;
            WIN32_FILE_ATTRIBUTE_DATA fad;
            if (GetFileAttributesExW(log_path, GetFileExInfoStandard, &fad) &&
                (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0u &&
                (fad.nFileSizeHigh > 0u || fad.nFileSizeLow > 0u)) {
                if (MoveFileExW(log_path, prev_path,
                                MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) ||
                    CopyFileW(log_path, prev_path, FALSE)) {
                    g_log_rotated_prev = true;
                }
            }

            g_log_file = _wfopen(log_path, L"w");
            if (g_log_file) {
                setvbuf(g_log_file, NULL, _IOFBF, 4096u);
                g_log_last_flush_ms = s2cp_now_ms();
            }
        }
    }
    LeaveCriticalSection(&g_log_cs);
}

void s2cp_log_flush(void) {
    if (!g_log_cs_init) {
        return;
    }
    /* TryEnterCriticalSection avoids loader-lock deadlock on DLL_PROCESS_DETACH */
    if (!TryEnterCriticalSection(&g_log_cs)) {
        return;
    }
    if (g_log_file) {
        fflush(g_log_file);
        g_log_last_flush_ms = s2cp_now_ms();
    }
    LeaveCriticalSection(&g_log_cs);
}

bool s2cp_log_rotated_previous(void) {
    return g_log_rotated_prev;
}

void s2cp_log_close(void) {
    if (!g_log_cs_init) {
        return;
    }
    EnterCriticalSection(&g_log_cs);
    if (g_log_file) {
        fflush(g_log_file);
        fclose(g_log_file);
        g_log_file = NULL;
    }
    LeaveCriticalSection(&g_log_cs);
    DeleteCriticalSection(&g_log_cs);
    g_log_cs_init = false;
}

void s2cp_log(int level, const char *fmt, ...) {
    if (level > g_cfg.log_level || !fmt) {
        return;
    }
    if (!g_log_cs_init) {
        return;
    }
    SYSTEMTIME st;
    GetLocalTime(&st);

    const char *tag = "INFO";
    if (level <= 0) tag = "ERR ";
    else if (level == 2) tag = "VERB";
    else if (level >= 3) tag = "DBG ";

    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    EnterCriticalSection(&g_log_cs);
    if (g_log_file) {
        fprintf(g_log_file, "[%02u:%02u:%02u.%03u][%s][tid=%lu] %s\n",
                (unsigned)st.wHour, (unsigned)st.wMinute,
                (unsigned)st.wSecond, (unsigned)st.wMilliseconds,
                tag, (unsigned long)GetCurrentThreadId(), msg);
        /* Always flush ERR/INFO lines immediately (startup, disconnect/reconnect/resync,
         * event triggers, VEH faults); throttle flushes for high-frequency VERB/DBG lines. */
        if (level <= 1) {
            fflush(g_log_file);
            g_log_last_flush_ms = s2cp_now_ms();
        } else {
            uint64_t now_ms = s2cp_now_ms();
            if (now_ms - g_log_last_flush_ms >= 1000ULL) {
                fflush(g_log_file);
                g_log_last_flush_ms = now_ms;
            }
        }
    }
    LeaveCriticalSection(&g_log_cs);
}

uint64_t s2cp_now_ms(void) {
    return (uint64_t)GetTickCount64();
}

uint8_t s2cp_detect_local_platform(void) {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll && GetProcAddress(ntdll, "wine_get_version") != NULL) {
        return (uint8_t)S2CP_PLATFORM_LINUX_PROTON;
    }
    return (uint8_t)S2CP_PLATFORM_WINDOWS;
}

/* ---------------- VEH Guard ---------------- */

static bool is_guardable_fault(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_IN_PAGE_ERROR:
        case EXCEPTION_DATATYPE_MISALIGNMENT:
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
            return true;
        default:
            return false;
    }
}

static LONG CALLBACK s2cp_veh_handler(PEXCEPTION_POINTERS ep) {
    if (!ep || !ep->ExceptionRecord || !ep->ContextRecord || g_veh_tls == TLS_OUT_OF_INDEXES) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (!is_guardable_fault(code)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    s2cp_veh_guard_t *g = (s2cp_veh_guard_t *)TlsGetValue(g_veh_tls);
    if (!g || !g->active) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    g->active      = false;
    g->caught_code = code;
    g->caught_addr = (uintptr_t)ep->ExceptionRecord->ExceptionAddress;
    InterlockedIncrement(&g_veh_fault_count);

    const _JUMP_BUFFER *jb = (const _JUMP_BUFFER *)(const void *)g->jmp;
    CONTEXT *ctx = ep->ContextRecord;
    ctx->Rbx = jb->Rbx;
    ctx->Rsp = jb->Rsp;
    ctx->Rbp = jb->Rbp;
    ctx->Rsi = jb->Rsi;
    ctx->Rdi = jb->Rdi;
    ctx->R12 = jb->R12;
    ctx->R13 = jb->R13;
    ctx->R14 = jb->R14;
    ctx->R15 = jb->R15;
    ctx->Rip = jb->Rip;
    ctx->Rax = 1ULL; /* Make _setjmp return non-zero */
    ctx->MxCsr = jb->MxCsr;
    memcpy(&ctx->Xmm6,  &jb->Xmm6,  sizeof(M128A));
    memcpy(&ctx->Xmm7,  &jb->Xmm7,  sizeof(M128A));
    memcpy(&ctx->Xmm8,  &jb->Xmm8,  sizeof(M128A));
    memcpy(&ctx->Xmm9,  &jb->Xmm9,  sizeof(M128A));
    memcpy(&ctx->Xmm10, &jb->Xmm10, sizeof(M128A));
    memcpy(&ctx->Xmm11, &jb->Xmm11, sizeof(M128A));
    memcpy(&ctx->Xmm12, &jb->Xmm12, sizeof(M128A));
    memcpy(&ctx->Xmm13, &jb->Xmm13, sizeof(M128A));
    memcpy(&ctx->Xmm14, &jb->Xmm14, sizeof(M128A));
    memcpy(&ctx->Xmm15, &jb->Xmm15, sizeof(M128A));

    return EXCEPTION_CONTINUE_EXECUTION;
}

void s2cp_veh_install(void) {
    if (g_veh_tls == TLS_OUT_OF_INDEXES) {
        g_veh_tls = TlsAlloc();
    }
    if (!g_veh_handle && g_veh_tls != TLS_OUT_OF_INDEXES) {
        g_veh_handle = AddVectoredExceptionHandler(1, s2cp_veh_handler);
    }
}

void s2cp_veh_uninstall(void) {
    if (g_veh_handle) {
        RemoveVectoredExceptionHandler(g_veh_handle);
        g_veh_handle = NULL;
    }
    if (g_veh_tls != TLS_OUT_OF_INDEXES) {
        TlsFree(g_veh_tls);
        g_veh_tls = TLS_OUT_OF_INDEXES;
    }
}

void s2cp_veh_push(s2cp_veh_guard_t *g) {
    if (!g || g_veh_tls == TLS_OUT_OF_INDEXES) {
        return;
    }
    g->active      = false;
    g->caught_code = 0;
    g->caught_addr = 0;
    g->prev        = (s2cp_veh_guard_t *)TlsGetValue(g_veh_tls);
    TlsSetValue(g_veh_tls, g);
}

void s2cp_veh_pop(s2cp_veh_guard_t *g) {
    if (!g || g_veh_tls == TLS_OUT_OF_INDEXES) {
        return;
    }
    g->active = false;
    TlsSetValue(g_veh_tls, g->prev);
}

uint32_t s2cp_veh_get_fault_count(void) {
    return (uint32_t)InterlockedCompareExchange(&g_veh_fault_count, 0, 0);
}

uint32_t s2cp_il2cpp_get_managed_exc_count(void) {
    return (uint32_t)InterlockedCompareExchange(&g_managed_exc_count, 0, 0);
}

/* ---------------- Race-Free Loader & il2cpp_init Gate ---------------- */

typedef HMODULE (WINAPI *pfn_LoadLibraryExW_t)(LPCWSTR, HANDLE, DWORD);
typedef HMODULE (WINAPI *pfn_LoadLibraryW_t)(LPCWSTR);
typedef int32_t (*pfn_il2cpp_init_t)(const char *);
typedef int32_t (*pfn_il2cpp_init_utf16_t)(const WCHAR *);

static s2cp_hook_t            g_hk_load_lib_ex_w;
static s2cp_hook_t            g_hk_load_lib_w;
static s2cp_hook_t            g_hk_il2cpp_init;
static s2cp_hook_t            g_hk_il2cpp_init_utf16;

static pfn_LoadLibraryExW_t   orig_load_lib_ex_w     = NULL;
static pfn_LoadLibraryW_t     orig_load_lib_w        = NULL;
static pfn_il2cpp_init_t      orig_il2cpp_init       = NULL;
static pfn_il2cpp_init_utf16_t orig_il2cpp_init_utf16 = NULL;

static HANDLE                 g_il2cpp_init_event    = NULL;
static volatile LONG          g_ga_init_hooks_done   = 0;
static volatile LONG          g_il2cpp_init_done     = 0;
static bool                   g_ga_was_preloaded     = false;

static int32_t hk_il2cpp_init(const char *domain_name) {
    int32_t ret = 0;
    if (orig_il2cpp_init) {
        ret = orig_il2cpp_init(domain_name);
    }
    InterlockedExchange(&g_il2cpp_init_done, 1);
    if (g_il2cpp_init_event) {
        SetEvent(g_il2cpp_init_event);
    }
    s2cp_log(1, "il2cpp_init completed (ret=%d)", (int)ret);
    return ret;
}

static int32_t hk_il2cpp_init_utf16(const WCHAR *domain_name) {
    int32_t ret = 0;
    if (orig_il2cpp_init_utf16) {
        ret = orig_il2cpp_init_utf16(domain_name);
    }
    InterlockedExchange(&g_il2cpp_init_done, 1);
    if (g_il2cpp_init_event) {
        SetEvent(g_il2cpp_init_event);
    }
    s2cp_log(1, "il2cpp_init_utf16 completed (ret=%d)", (int)ret);
    return ret;
}

static void try_install_ga_init_hooks(HMODULE ga) {
    if (!ga) return;
    if (InterlockedCompareExchange(&g_ga_init_hooks_done, 1, 0) != 0) {
        return;
    }

    void *p_init  = (void *)GetProcAddress(ga, "il2cpp_init");
    void *p_initw = (void *)GetProcAddress(ga, "il2cpp_init_utf16");

    bool ok1 = false;
    bool ok2 = false;
    if (p_init) {
        ok1 = s2cp_hook_install(&g_hk_il2cpp_init, "il2cpp_init",
                                p_init, hk_il2cpp_init,
                                (void **)&orig_il2cpp_init, true);
    }
    if (p_initw) {
        ok2 = s2cp_hook_install(&g_hk_il2cpp_init_utf16, "il2cpp_init_utf16",
                                p_initw, hk_il2cpp_init_utf16,
                                (void **)&orig_il2cpp_init_utf16, true);
    }

    s2cp_log(1, "GameAssembly.dll detected at 0x%llX (il2cpp_init=%d, il2cpp_init_utf16=%d)",
             (unsigned long long)(uintptr_t)ga, ok1 ? 1 : 0, ok2 ? 1 : 0);
}

static HMODULE WINAPI hk_load_library_ex_w(LPCWSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
    HMODULE hmod = orig_load_lib_ex_w ? orig_load_lib_ex_w(lpLibFileName, hFile, dwFlags) : NULL;
    if (hmod && InterlockedCompareExchange(&g_ga_init_hooks_done, 0, 0) == 0) {
        HMODULE ga = GetModuleHandleW(L"GameAssembly.dll");
        if (ga) {
            try_install_ga_init_hooks(ga);
        }
    }
    return hmod;
}

static HMODULE WINAPI hk_load_library_w(LPCWSTR lpLibFileName) {
    HMODULE hmod = orig_load_lib_w ? orig_load_lib_w(lpLibFileName) : NULL;
    if (hmod && InterlockedCompareExchange(&g_ga_init_hooks_done, 0, 0) == 0) {
        HMODULE ga = GetModuleHandleW(L"GameAssembly.dll");
        if (ga) {
            try_install_ga_init_hooks(ga);
        }
    }
    return hmod;
}

void s2cp_il2cpp_install_loader_hooks(void) {
    if (!g_il2cpp_init_event) {
        g_il2cpp_init_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    }

    HMODULE ga = GetModuleHandleW(L"GameAssembly.dll");
    if (ga) {
        g_ga_was_preloaded = true;
        try_install_ga_init_hooks(ga);
        return;
    }

    HMODULE kb  = GetModuleHandleW(L"kernelbase.dll");
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    void *p_exw = kb  ? (void *)GetProcAddress(kb, "LoadLibraryExW")
                      : (k32 ? (void *)GetProcAddress(k32, "LoadLibraryExW") : NULL);

    if (p_exw) {
        bool ok = s2cp_hook_install(&g_hk_load_lib_ex_w, "LoadLibraryExW",
                                    p_exw, hk_load_library_ex_w,
                                    (void **)&orig_load_lib_ex_w, true);
        s2cp_log(1, "Loader gate hooked %s!LoadLibraryExW -> %s",
                 kb ? "kernelbase" : "kernel32", ok ? "OK" : "FAIL");
    }
    if (!kb && k32) {
        void *p_w = (void *)GetProcAddress(k32, "LoadLibraryW");
        if (p_w) {
            (void)s2cp_hook_install(&g_hk_load_lib_w, "LoadLibraryW",
                                    p_w, hk_load_library_w,
                                    (void **)&orig_load_lib_w, true);
        }
    }

    /* Re-check in case GameAssembly.dll loaded concurrently before hook finished */
    ga = GetModuleHandleW(L"GameAssembly.dll");
    if (ga) {
        g_ga_was_preloaded = true;
        try_install_ga_init_hooks(ga);
    }
}

void s2cp_il2cpp_remove_loader_hooks(void) {
    if (g_hk_load_lib_ex_w.installed) {
        s2cp_hook_remove(&g_hk_load_lib_ex_w);
    }
    if (g_hk_load_lib_w.installed) {
        s2cp_hook_remove(&g_hk_load_lib_w);
    }
    if (g_il2cpp_init_event) {
        CloseHandle(g_il2cpp_init_event);
        g_il2cpp_init_event = NULL;
    }
}

bool s2cp_il2cpp_wait_init(uint32_t timeout_ms, volatile LONG *shutting_down) {
    uint64_t start = s2cp_now_ms();
    bool probed_preloaded = false;

    while (s2cp_now_ms() - start < (uint64_t)timeout_ms) {
        if (shutting_down && InterlockedCompareExchange(shutting_down, 0, 0) != 0) {
            return false;
        }
        if (InterlockedCompareExchange(&g_il2cpp_init_done, 0, 0) != 0) {
            return true;
        }

        if (g_il2cpp_init_event) {
            (void)WaitForSingleObject(g_il2cpp_init_event, 50);
        } else {
            Sleep(25);
        }

        /* Fallback only if GameAssembly.dll was already loaded before S2CoopPlus attached
         * and il2cpp_init had already finished prior to our hook. */
        if (g_ga_was_preloaded && !probed_preloaded && (s2cp_now_ms() - start) >= 3000ULL) {
            probed_preloaded = true;
            if (s2cp_il2cpp_init() && g_il2cpp.domain_get) {
                Il2CppDomain *dom = NULL;
                s2cp_veh_guard_t guard;
                if (S2CP_VEH_TRY(&guard)) {
                    dom = g_il2cpp.domain_get();
                    S2CP_VEH_END(&guard);
                } else {
                    S2CP_VEH_END(&guard);
                    dom = NULL;
                }
                if (dom != NULL) {
                    s2cp_log(1, "Preloaded GameAssembly.dll already initialized (domain=0x%llX)",
                             (unsigned long long)(uintptr_t)dom);
                    InterlockedExchange(&g_il2cpp_init_done, 1);
                    return true;
                }
            }
        }
    }
    return InterlockedCompareExchange(&g_il2cpp_init_done, 0, 0) != 0;
}

/* ---------------- IL2CPP Resolution ---------------- */

#define RESOLVE_IL2CPP(field, sym) \
    do { \
        g_il2cpp.field = (void *)GetProcAddress(ga, sym); \
    } while (0)

bool s2cp_il2cpp_init(void) {
    HMODULE ga = GetModuleHandleW(L"GameAssembly.dll");
    if (!ga) {
        return false;
    }
    memset(&g_il2cpp, 0, sizeof(g_il2cpp));
    g_il2cpp.game_assembly = ga;
    g_il2cpp.base_addr     = (uintptr_t)ga;

    RESOLVE_IL2CPP(domain_get,                   "il2cpp_domain_get");
    RESOLVE_IL2CPP(domain_get_assemblies,        "il2cpp_domain_get_assemblies");
    RESOLVE_IL2CPP(assembly_get_image,           "il2cpp_assembly_get_image");
    RESOLVE_IL2CPP(image_get_name,               "il2cpp_image_get_name");
    RESOLVE_IL2CPP(class_from_name,              "il2cpp_class_from_name");
    RESOLVE_IL2CPP(class_get_method_from_name,   "il2cpp_class_get_method_from_name");
    RESOLVE_IL2CPP(class_get_methods,            "il2cpp_class_get_methods");
    RESOLVE_IL2CPP(class_get_field_from_name,    "il2cpp_class_get_field_from_name");
    RESOLVE_IL2CPP(class_get_fields,             "il2cpp_class_get_fields");
    RESOLVE_IL2CPP(class_get_name,               "il2cpp_class_get_name");
    RESOLVE_IL2CPP(class_get_namespace,          "il2cpp_class_get_namespace");
    RESOLVE_IL2CPP(class_get_parent,             "il2cpp_class_get_parent");
    RESOLVE_IL2CPP(class_is_valuetype,           "il2cpp_class_is_valuetype");
    RESOLVE_IL2CPP(class_instance_size,          "il2cpp_class_instance_size");
    RESOLVE_IL2CPP(method_get_name,              "il2cpp_method_get_name");
    RESOLVE_IL2CPP(method_get_param_count,       "il2cpp_method_get_param_count");
    RESOLVE_IL2CPP(method_get_param,             "il2cpp_method_get_param");
    RESOLVE_IL2CPP(type_get_name,                "il2cpp_type_get_name");
    RESOLVE_IL2CPP(free,                         "il2cpp_free");
    RESOLVE_IL2CPP(field_get_offset,             "il2cpp_field_get_offset");
    RESOLVE_IL2CPP(field_get_value,              "il2cpp_field_get_value");
    RESOLVE_IL2CPP(field_set_value,              "il2cpp_field_set_value");
    RESOLVE_IL2CPP(field_static_get_value,       "il2cpp_field_static_get_value");
    RESOLVE_IL2CPP(field_static_set_value,       "il2cpp_field_static_set_value");
    RESOLVE_IL2CPP(object_new,                   "il2cpp_object_new");
    RESOLVE_IL2CPP(object_get_class,             "il2cpp_object_get_class");
    RESOLVE_IL2CPP(object_header_size_fn,        "il2cpp_object_header_size");
    RESOLVE_IL2CPP(object_unbox,                 "il2cpp_object_unbox");
    RESOLVE_IL2CPP(value_box,                    "il2cpp_value_box");
    RESOLVE_IL2CPP(array_new,                    "il2cpp_array_new");
    RESOLVE_IL2CPP(array_length,                 "il2cpp_array_length");
    RESOLVE_IL2CPP(array_get_byte_length,        "il2cpp_array_get_byte_length");
    RESOLVE_IL2CPP(array_object_header_size_fn,  "il2cpp_array_object_header_size");
    RESOLVE_IL2CPP(offset_of_array_length_fn,    "il2cpp_offset_of_array_length_in_array_object_header");
    RESOLVE_IL2CPP(string_new,                   "il2cpp_string_new");
    RESOLVE_IL2CPP(string_chars,                 "il2cpp_string_chars");
    RESOLVE_IL2CPP(string_length,                "il2cpp_string_length");
    RESOLVE_IL2CPP(runtime_invoke,               "il2cpp_runtime_invoke");
    RESOLVE_IL2CPP(runtime_object_init,          "il2cpp_runtime_object_init");
    RESOLVE_IL2CPP(format_exception,             "il2cpp_format_exception");
    RESOLVE_IL2CPP(thread_current,               "il2cpp_thread_current");
    RESOLVE_IL2CPP(thread_attach,                "il2cpp_thread_attach");
    RESOLVE_IL2CPP(thread_detach,                "il2cpp_thread_detach");
    RESOLVE_IL2CPP(is_vm_thread,                 "il2cpp_is_vm_thread");
    RESOLVE_IL2CPP(gchandle_new,                 "il2cpp_gchandle_new");
    RESOLVE_IL2CPP(gchandle_get_target,          "il2cpp_gchandle_get_target");
    RESOLVE_IL2CPP(gchandle_free,                "il2cpp_gchandle_free");

    if (!g_il2cpp.domain_get || !g_il2cpp.domain_get_assemblies ||
        !g_il2cpp.assembly_get_image || !g_il2cpp.image_get_name ||
        !g_il2cpp.class_from_name || !g_il2cpp.class_get_method_from_name ||
        !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_get_offset ||
        !g_il2cpp.runtime_invoke) {
        return false;
    }

    g_il2cpp.object_header_size  = g_il2cpp.object_header_size_fn ? g_il2cpp.object_header_size_fn() : 16u;
    g_il2cpp.array_header_size   = g_il2cpp.array_object_header_size_fn ? g_il2cpp.array_object_header_size_fn() : 32u;
    g_il2cpp.array_length_offset = g_il2cpp.offset_of_array_length_fn ? g_il2cpp.offset_of_array_length_fn() : 24u;
    g_il2cpp.ready = true;
    return true;
}

static bool image_name_matches(const char *actual, const char *target) {
    if (!actual || !target) return false;
    if (_stricmp(actual, target) == 0) return true;
    /* Strip path prefix if any */
    const char *slash = strrchr(actual, '/');
    const char *bslash = strrchr(actual, '\\');
    const char *base = actual;
    if (slash && slash + 1 > base) base = slash + 1;
    if (bslash && bslash + 1 > base) base = bslash + 1;
    if (_stricmp(base, target) == 0) return true;
    /* Allow matching without .dll */
    size_t blen = strlen(base);
    size_t tlen = strlen(target);
    if (blen > 4u && _stricmp(base + blen - 4u, ".dll") == 0 &&
        blen - 4u == tlen && _strnicmp(base, target, tlen) == 0) {
        return true;
    }
    return false;
}

const Il2CppImage *s2cp_il2cpp_find_image(const char *name) {
    if (!g_il2cpp.ready || !name) return NULL;
    Il2CppDomain *dom = g_il2cpp.domain_get();
    if (!dom) return NULL;

    size_t count = 0u;
    const Il2CppAssembly **asms = g_il2cpp.domain_get_assemblies(dom, &count);
    if (!asms || count == 0u) return NULL;

    for (size_t i = 0u; i < count; ++i) {
        if (!asms[i]) continue;
        const Il2CppImage *img = g_il2cpp.assembly_get_image(asms[i]);
        if (!img) continue;
        const char *iname = g_il2cpp.image_get_name(img);
        if (image_name_matches(iname, name)) {
            return img;
        }
    }
    return NULL;
}

bool s2cp_il2cpp_wait_assemblies(uint32_t timeout_ms) {
    if (InterlockedCompareExchange(&g_il2cpp_init_done, 0, 0) == 0) {
        s2cp_log(0, "ERR: s2cp_il2cpp_wait_assemblies called before il2cpp_init completed");
        return false;
    }

    uint64_t start = s2cp_now_ms();
    while (s2cp_now_ms() - start < (uint64_t)timeout_ms) {
        Il2CppDomain *dom = NULL;
        bool found_all = false;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            dom = g_il2cpp.domain_get ? g_il2cpp.domain_get() : NULL;
            if (dom != NULL) {
                s2cp_il2cpp_ensure_thread_attached();
                if (s2cp_il2cpp_find_image("Framework.dll") &&
                    s2cp_il2cpp_find_image("Synthetik2.dll") &&
                    s2cp_il2cpp_find_image("FFGClientSDK.dll")) {
                    found_all = true;
                }
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "VEH caught fault 0x%08lX while waiting for IL2CPP assemblies",
                     (unsigned long)guard.caught_code);
        }
        if (found_all) {
            return true;
        }
        Sleep(25);
    }
    return false;
}

Il2CppClass *s2cp_il2cpp_find_class(const char *img_name, const char *ns, const char *name) {
    const Il2CppImage *img = s2cp_il2cpp_find_image(img_name);
    if (!img || !name) return NULL;
    return g_il2cpp.class_from_name(img, ns ? ns : "", name);
}

const MethodInfo *s2cp_il2cpp_find_method(Il2CppClass *klass, const char *name, int param_count) {
    if (!g_il2cpp.ready || !klass || !name) return NULL;
    return g_il2cpp.class_get_method_from_name(klass, name, param_count);
}

const MethodInfo *s2cp_il2cpp_find_method_by_param_type(Il2CppClass *klass,
                                                        const char *name,
                                                        int param_count,
                                                        uint32_t param_index,
                                                        const char *type_substr) {
    if (!g_il2cpp.ready || !klass || !name) return NULL;
    if (!g_il2cpp.class_get_methods || !g_il2cpp.method_get_name ||
        !g_il2cpp.method_get_param_count || !g_il2cpp.method_get_param ||
        !g_il2cpp.type_get_name || !type_substr) {
        return s2cp_il2cpp_find_method(klass, name, param_count);
    }

    void *iter = NULL;
    const MethodInfo *m = NULL;
    while ((m = g_il2cpp.class_get_methods(klass, &iter)) != NULL) {
        const char *mname = g_il2cpp.method_get_name(m);
        if (!mname || strcmp(mname, name) != 0) continue;
        uint32_t pc = g_il2cpp.method_get_param_count(m);
        if (param_count >= 0 && pc != (uint32_t)param_count) continue;
        if (param_index >= pc) continue;
        const Il2CppType *pt = g_il2cpp.method_get_param(m, param_index);
        if (!pt) continue;
        char *tname = g_il2cpp.type_get_name(pt);
        bool match = (tname && strstr(tname, type_substr) != NULL);
        if (tname && g_il2cpp.free) {
            g_il2cpp.free(tname);
        }
        if (match) {
            return m;
        }
    }
    return NULL;
}

void *s2cp_il2cpp_get_method_ptr(const MethodInfo *m) {
    if (!m || !s2cp_is_readable_ptr(m, sizeof(void *))) {
        return NULL;
    }
    /* Verified in GameAssembly.dll (Build 23399302): MethodInfo->methodPointer is at offset 0. */
    void *ptr = *(void *const *)m;
    if (!s2cp_is_readable_ptr(ptr, 16u)) {
        return NULL;
    }
    return ptr;
}

int32_t s2cp_il2cpp_get_field_offset(Il2CppClass *klass, const char *field_name) {
    if (!g_il2cpp.ready || !klass || !field_name) return -1;
    FieldInfo *f = g_il2cpp.class_get_field_from_name(klass, field_name);
    if (!f) {
        /* Walk parent classes if inherited */
        Il2CppClass *p = g_il2cpp.class_get_parent ? g_il2cpp.class_get_parent(klass) : NULL;
        while (p && !f) {
            f = g_il2cpp.class_get_field_from_name(p, field_name);
            p = g_il2cpp.class_get_parent(p);
        }
    }
    if (!f) return -1;
    return (int32_t)g_il2cpp.field_get_offset(f);
}

uint64_t s2cp_il2cpp_rva(const void *ptr) {
    if (!ptr || g_il2cpp.base_addr == 0u) return 0ULL;
    uintptr_t addr = (uintptr_t)ptr;
    if (addr < g_il2cpp.base_addr) return 0ULL;
    return (uint64_t)(addr - g_il2cpp.base_addr);
}

void s2cp_il2cpp_ensure_thread_attached(void) {
    if (!g_il2cpp.ready || !g_il2cpp.domain_get || !g_il2cpp.thread_attach) {
        return;
    }
    if (InterlockedCompareExchange(&g_il2cpp_init_done, 0, 0) == 0) {
        return;
    }
    Il2CppThread *cur = g_il2cpp.thread_current ? g_il2cpp.thread_current() : NULL;
    if (!cur || (g_il2cpp.is_vm_thread && !g_il2cpp.is_vm_thread(cur))) {
        Il2CppDomain *dom = g_il2cpp.domain_get();
        if (dom) {
            (void)g_il2cpp.thread_attach(dom);
        }
    }
}

void s2cp_il2cpp_detach_current_thread(void) {
    if (!g_il2cpp.ready || !g_il2cpp.thread_current || !g_il2cpp.thread_detach) {
        return;
    }
    Il2CppThread *cur = g_il2cpp.thread_current();
    if (cur) {
        g_il2cpp.thread_detach(cur);
    }
}

uint8_t *s2cp_il2cpp_get_array_data(Il2CppArray *arr, uint32_t *out_len) {
    if (out_len) *out_len = 0u;
    if (!arr || !s2cp_is_readable_ptr(arr, g_il2cpp.array_header_size)) {
        return NULL;
    }
    uint32_t len = 0u;
    if (g_il2cpp.array_length) {
        len = g_il2cpp.array_length(arr);
    } else {
        len = *(const uint32_t *)((const uint8_t *)arr + g_il2cpp.array_length_offset);
    }
    if (out_len) *out_len = len;
    return (uint8_t *)arr + g_il2cpp.array_header_size;
}

Il2CppObject *s2cp_il2cpp_invoke_safe(const MethodInfo *method,
                                      void *obj,
                                      void **params,
                                      bool *out_ok) {
    if (out_ok) *out_ok = false;
    if (!g_il2cpp.ready || !method || !g_il2cpp.runtime_invoke) {
        return NULL;
    }
    s2cp_il2cpp_ensure_thread_attached();

    Il2CppObject *ret = NULL;
    Il2CppException *exc = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        ret = g_il2cpp.runtime_invoke(method, obj, params, &exc);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        InterlockedIncrement(&g_managed_exc_count);
        s2cp_log(0, "VEH caught hardware fault 0x%08lX at 0x%llX during il2cpp_runtime_invoke",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        return NULL;
    }

    if (exc) {
        InterlockedIncrement(&g_managed_exc_count);
        char buf[512];
        buf[0] = '\0';
        if (g_il2cpp.format_exception) {
            g_il2cpp.format_exception(exc, buf, sizeof(buf));
        }
        s2cp_log(1, "Managed exception in il2cpp_runtime_invoke: %s", buf[0] ? buf : "(unknown)");
        return NULL;
    }

    if (out_ok) *out_ok = true;
    return ret;
}
