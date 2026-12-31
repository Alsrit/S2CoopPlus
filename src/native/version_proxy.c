#define WIN32_LEAN_AND_MEAN
#define VER_H
#include <windows.h>
#include <stdint.h>

/*
 * S2CoopPlus version.dll proxy
 *
 * Forwards all 16 standard version.dll exports (matching Windows & Wine
 * x86_64-windows/version.dll) to %SystemRoot%\System32\version.dll via
 * thread-safe InitOnceExecuteOnce lazy initialization, and loads S2CoopPlus.dll
 * from the game directory on a loader-lock-safe worker thread.
 */

typedef BOOL   (WINAPI *pfn_GetFileVersionInfoA)(LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL   (WINAPI *pfn_GetFileVersionInfoW)(LPCWSTR, DWORD, DWORD, LPVOID);
typedef BOOL   (WINAPI *pfn_GetFileVersionInfoExA)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL   (WINAPI *pfn_GetFileVersionInfoExW)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
typedef DWORD  (WINAPI *pfn_GetFileVersionInfoSizeA)(LPCSTR, LPDWORD);
typedef DWORD  (WINAPI *pfn_GetFileVersionInfoSizeW)(LPCWSTR, LPDWORD);
typedef DWORD  (WINAPI *pfn_GetFileVersionInfoSizeExA)(DWORD, LPCSTR, LPDWORD);
typedef DWORD  (WINAPI *pfn_GetFileVersionInfoSizeExW)(DWORD, LPCWSTR, LPDWORD);
typedef DWORD  (WINAPI *pfn_VerFindFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
typedef DWORD  (WINAPI *pfn_VerFindFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
typedef DWORD  (WINAPI *pfn_VerInstallFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
typedef DWORD  (WINAPI *pfn_VerInstallFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
typedef DWORD  (WINAPI *pfn_VerLanguageNameA)(DWORD, LPSTR, DWORD);
typedef DWORD  (WINAPI *pfn_VerLanguageNameW)(DWORD, LPWSTR, DWORD);
typedef BOOL   (WINAPI *pfn_VerQueryValueA)(LPCVOID, LPCSTR, LPVOID *, PUINT);
typedef BOOL   (WINAPI *pfn_VerQueryValueW)(LPCVOID, LPCWSTR, LPVOID *, PUINT);

static INIT_ONCE g_init_once = INIT_ONCE_STATIC_INIT;
static HMODULE   g_real_version = NULL;

static pfn_GetFileVersionInfoA       fp_GetFileVersionInfoA       = NULL;
static pfn_GetFileVersionInfoW       fp_GetFileVersionInfoW       = NULL;
static pfn_GetFileVersionInfoExA     fp_GetFileVersionInfoExA     = NULL;
static pfn_GetFileVersionInfoExW     fp_GetFileVersionInfoExW     = NULL;
static pfn_GetFileVersionInfoSizeA   fp_GetFileVersionInfoSizeA   = NULL;
static pfn_GetFileVersionInfoSizeW   fp_GetFileVersionInfoSizeW   = NULL;
static pfn_GetFileVersionInfoSizeExA fp_GetFileVersionInfoSizeExA = NULL;
static pfn_GetFileVersionInfoSizeExW fp_GetFileVersionInfoSizeExW = NULL;
static pfn_VerFindFileA              fp_VerFindFileA              = NULL;
static pfn_VerFindFileW              fp_VerFindFileW              = NULL;
static pfn_VerInstallFileA           fp_VerInstallFileA           = NULL;
static pfn_VerInstallFileW           fp_VerInstallFileW           = NULL;
static pfn_VerLanguageNameA          fp_VerLanguageNameA          = NULL;
static pfn_VerLanguageNameW          fp_VerLanguageNameW          = NULL;
static pfn_VerQueryValueA            fp_VerQueryValueA            = NULL;
static pfn_VerQueryValueW            fp_VerQueryValueW            = NULL;

static WCHAR g_mod_path[MAX_PATH * 2];

static FARPROC resolve_export(HMODULE mod, HMODULE fallback, const char *name) {
    FARPROC p = mod ? GetProcAddress(mod, name) : NULL;
    if (!p && fallback) {
        p = GetProcAddress(fallback, name);
    }
    return p;
}

static BOOL CALLBACK init_real_version_once(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;

    WCHAR sys_dir[MAX_PATH];
    UINT n = GetSystemDirectoryW(sys_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 16) {
        return FALSE;
    }

    WCHAR dll_path[MAX_PATH];
    UINT i = 0;
    for (; i < n; ++i) {
        dll_path[i] = sys_dir[i];
    }
    if (i > 0 && dll_path[i - 1] != L'\\') {
        dll_path[i++] = L'\\';
    }
    const WCHAR suffix[] = L"version.dll";
    for (UINT j = 0; j < sizeof(suffix) / sizeof(suffix[0]); ++j) {
        dll_path[i++] = suffix[j];
    }

    HMODULE real_mod = LoadLibraryW(dll_path);
    if (!real_mod) {
        return FALSE;
    }

    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");

    fp_GetFileVersionInfoA       = (pfn_GetFileVersionInfoA)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoA");
    fp_GetFileVersionInfoW       = (pfn_GetFileVersionInfoW)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoW");
    fp_GetFileVersionInfoExA     = (pfn_GetFileVersionInfoExA)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoExA");
    fp_GetFileVersionInfoExW     = (pfn_GetFileVersionInfoExW)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoExW");
    fp_GetFileVersionInfoSizeA   = (pfn_GetFileVersionInfoSizeA)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoSizeA");
    fp_GetFileVersionInfoSizeW   = (pfn_GetFileVersionInfoSizeW)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoSizeW");
    fp_GetFileVersionInfoSizeExA = (pfn_GetFileVersionInfoSizeExA)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoSizeExA");
    fp_GetFileVersionInfoSizeExW = (pfn_GetFileVersionInfoSizeExW)(void *)resolve_export(real_mod, NULL, "GetFileVersionInfoSizeExW");
    fp_VerFindFileA              = (pfn_VerFindFileA)(void *)resolve_export(real_mod, NULL, "VerFindFileA");
    fp_VerFindFileW              = (pfn_VerFindFileW)(void *)resolve_export(real_mod, NULL, "VerFindFileW");
    fp_VerInstallFileA           = (pfn_VerInstallFileA)(void *)resolve_export(real_mod, NULL, "VerInstallFileA");
    fp_VerInstallFileW           = (pfn_VerInstallFileW)(void *)resolve_export(real_mod, NULL, "VerInstallFileW");
    fp_VerLanguageNameA          = (pfn_VerLanguageNameA)(void *)resolve_export(real_mod, k32,  "VerLanguageNameA");
    fp_VerLanguageNameW          = (pfn_VerLanguageNameW)(void *)resolve_export(real_mod, k32,  "VerLanguageNameW");
    fp_VerQueryValueA            = (pfn_VerQueryValueA)(void *)resolve_export(real_mod, NULL, "VerQueryValueA");
    fp_VerQueryValueW            = (pfn_VerQueryValueW)(void *)resolve_export(real_mod, NULL, "VerQueryValueW");

    InterlockedExchangePointer((PVOID volatile *)&g_real_version, real_mod);
    return TRUE;
}

static void ensure_real_version_loaded(void) {
    InitOnceExecuteOnce(&g_init_once, init_real_version_once, NULL, NULL);
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoA(
    LPCSTR lptstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoA) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return fp_GetFileVersionInfoA(lptstrFilename, dwHandle, dwLen, lpData);
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoW(
    LPCWSTR lptstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoW) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return fp_GetFileVersionInfoW(lptstrFilename, dwHandle, dwLen, lpData);
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoExA(
    DWORD dwFlags, LPCSTR lpwstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoExA) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return fp_GetFileVersionInfoExA(dwFlags, lpwstrFilename, dwHandle, dwLen, lpData);
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoExW(
    DWORD dwFlags, LPCWSTR lpwstrFilename, DWORD dwHandle, DWORD dwLen, LPVOID lpData) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoExW) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return fp_GetFileVersionInfoExW(dwFlags, lpwstrFilename, dwHandle, dwLen, lpData);
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeA(
    LPCSTR lptstrFilename, LPDWORD lpdwHandle) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoSizeA) {
        if (lpdwHandle) *lpdwHandle = 0;
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_GetFileVersionInfoSizeA(lptstrFilename, lpdwHandle);
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeW(
    LPCWSTR lptstrFilename, LPDWORD lpdwHandle) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoSizeW) {
        if (lpdwHandle) *lpdwHandle = 0;
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_GetFileVersionInfoSizeW(lptstrFilename, lpdwHandle);
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeExA(
    DWORD dwFlags, LPCSTR lpwstrFilename, LPDWORD lpdwHandle) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoSizeExA) {
        if (lpdwHandle) *lpdwHandle = 0;
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_GetFileVersionInfoSizeExA(dwFlags, lpwstrFilename, lpdwHandle);
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeExW(
    DWORD dwFlags, LPCWSTR lpwstrFilename, LPDWORD lpdwHandle) {
    ensure_real_version_loaded();
    if (!fp_GetFileVersionInfoSizeExW) {
        if (lpdwHandle) *lpdwHandle = 0;
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_GetFileVersionInfoSizeExW(dwFlags, lpwstrFilename, lpdwHandle);
}

__declspec(dllexport) DWORD WINAPI VerFindFileA(
    DWORD uFlags, LPCSTR szFileName, LPCSTR szWinDir, LPCSTR szAppDir,
    LPSTR szCurDir, PUINT puCurDirLen, LPSTR szDestDir, PUINT puDestDirLen) {
    ensure_real_version_loaded();
    if (!fp_VerFindFileA) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_VerFindFileA(uFlags, szFileName, szWinDir, szAppDir,
                           szCurDir, puCurDirLen, szDestDir, puDestDirLen);
}

__declspec(dllexport) DWORD WINAPI VerFindFileW(
    DWORD uFlags, LPCWSTR szFileName, LPCWSTR szWinDir, LPCWSTR szAppDir,
    LPWSTR szCurDir, PUINT puCurDirLen, LPWSTR szDestDir, PUINT puDestDirLen) {
    ensure_real_version_loaded();
    if (!fp_VerFindFileW) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_VerFindFileW(uFlags, szFileName, szWinDir, szAppDir,
                           szCurDir, puCurDirLen, szDestDir, puDestDirLen);
}

__declspec(dllexport) DWORD WINAPI VerInstallFileA(
    DWORD uFlags, LPCSTR szSrcFileName, LPCSTR szDestFileName,
    LPCSTR szSrcDir, LPCSTR szDestDir, LPCSTR szCurDir,
    LPSTR szTmpFile, PUINT puTmpFileLen) {
    ensure_real_version_loaded();
    if (!fp_VerInstallFileA) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_VerInstallFileA(uFlags, szSrcFileName, szDestFileName,
                              szSrcDir, szDestDir, szCurDir, szTmpFile, puTmpFileLen);
}

__declspec(dllexport) DWORD WINAPI VerInstallFileW(
    DWORD uFlags, LPCWSTR szSrcFileName, LPCWSTR szDestFileName,
    LPCWSTR szSrcDir, LPCWSTR szDestDir, LPCWSTR szCurDir,
    LPWSTR szTmpFile, PUINT puTmpFileLen) {
    ensure_real_version_loaded();
    if (!fp_VerInstallFileW) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_VerInstallFileW(uFlags, szSrcFileName, szDestFileName,
                              szSrcDir, szDestDir, szCurDir, szTmpFile, puTmpFileLen);
}

__declspec(dllexport) DWORD WINAPI VerLanguageNameA(
    DWORD wLang, LPSTR szLang, DWORD cchLang) {
    ensure_real_version_loaded();
    if (!fp_VerLanguageNameA) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_VerLanguageNameA(wLang, szLang, cchLang);
}

__declspec(dllexport) DWORD WINAPI VerLanguageNameW(
    DWORD wLang, LPWSTR szLang, DWORD cchLang) {
    ensure_real_version_loaded();
    if (!fp_VerLanguageNameW) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return 0;
    }
    return fp_VerLanguageNameW(wLang, szLang, cchLang);
}

__declspec(dllexport) BOOL WINAPI VerQueryValueA(
    LPCVOID pBlock, LPCSTR lpSubBlock, LPVOID *lplpBuffer, PUINT puLen) {
    ensure_real_version_loaded();
    if (!fp_VerQueryValueA) {
        if (puLen) *puLen = 0;
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return fp_VerQueryValueA(pBlock, lpSubBlock, lplpBuffer, puLen);
}

__declspec(dllexport) BOOL WINAPI VerQueryValueW(
    LPCVOID pBlock, LPCWSTR lpSubBlock, LPVOID *lplpBuffer, PUINT puLen) {
    ensure_real_version_loaded();
    if (!fp_VerQueryValueW) {
        if (puLen) *puLen = 0;
        SetLastError(ERROR_PROC_NOT_FOUND);
        return FALSE;
    }
    return fp_VerQueryValueW(pBlock, lpSubBlock, lplpBuffer, puLen);
}

static BOOL ascii_wcsieq(const WCHAR *a, const WCHAR *b) {
    while (*a && *b) {
        WCHAR ca = *a;
        WCHAR cb = *b;
        if (ca >= L'A' && ca <= L'Z') ca = (WCHAR)(ca + (L'a' - L'A'));
        if (cb >= L'A' && cb <= L'Z') cb = (WCHAR)(cb + (L'a' - L'A'));
        if (ca != cb) return FALSE;
        ++a;
        ++b;
    }
    return (*a == L'\0' && *b == L'\0') ? TRUE : FALSE;
}

static BOOL is_allowed_host_process(void) {
    WCHAR env_buf[8];
    DWORD en = GetEnvironmentVariableW(L"S2CP_ALLOW_ANY_HOST", env_buf, 8);
    if (en > 0 && env_buf[0] == L'1') {
        return TRUE;
    }

    WCHAR exe_path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(NULL, exe_path, (DWORD)(sizeof(exe_path) / sizeof(exe_path[0])));
    if (n == 0 || n >= (DWORD)(sizeof(exe_path) / sizeof(exe_path[0]))) {
        return FALSE;
    }

    const WCHAR *base = exe_path;
    for (DWORD i = 0; i < n; ++i) {
        if (exe_path[i] == L'\\' || exe_path[i] == L'/') {
            base = &exe_path[i + 1];
        }
    }

    return ascii_wcsieq(base, L"Synthetik2.exe") || ascii_wcsieq(base, L"wine_probe.exe");
}

static DWORD WINAPI mod_loader_thread(LPVOID param) {
    (void)param;
    if (g_mod_path[0] != L'\0') {
        (void)LoadLibraryW(g_mod_path);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);

        /* Forward all 16 exports for crashpad_handler.exe / UnityCrashHandler64.exe,
         * but only inject S2CoopPlus.dll into Synthetik2.exe (or test probes). */
        if (!is_allowed_host_process()) {
            return TRUE;
        }

        DWORD len = GetModuleFileNameW(hinst, g_mod_path, (DWORD)(sizeof(g_mod_path) / sizeof(g_mod_path[0]) - 32));
        if (len > 0 && len < (DWORD)(sizeof(g_mod_path) / sizeof(g_mod_path[0]) - 32)) {
            DWORD last_sep = len;
            for (DWORD i = len; i > 0; --i) {
                if (g_mod_path[i - 1] == L'\\' || g_mod_path[i - 1] == L'/') {
                    last_sep = i;
                    break;
                }
            }
            const WCHAR mod_name[] = L"S2CoopPlus.dll";
            DWORD k = 0;
            for (; k < (DWORD)(sizeof(mod_name) / sizeof(mod_name[0])); ++k) {
                g_mod_path[last_sep + k] = mod_name[k];
            }
        } else {
            const WCHAR fallback[] = L"S2CoopPlus.dll";
            for (DWORD k = 0; k < (DWORD)(sizeof(fallback) / sizeof(fallback[0])); ++k) {
                g_mod_path[k] = fallback[k];
            }
        }

        HANDLE th = CreateThread(NULL, 0, mod_loader_thread, NULL, 0, NULL);
        if (th) {
            CloseHandle(th);
        }
    }
    return TRUE;
}
