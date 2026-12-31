#!/usr/bin/env python3
"""Wine x64 integration test for version.dll proxy (all 16 exports) and S2CoopPlus.dll auto-load."""

import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
WIN64_DIR = REPO_ROOT / "build" / "win64"

PROBE_C = r"""
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef BOOL  (WINAPI *pfn_GetFileVersionInfoA)(LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL  (WINAPI *pfn_GetFileVersionInfoW)(LPCWSTR, DWORD, DWORD, LPVOID);
typedef BOOL  (WINAPI *pfn_GetFileVersionInfoExA)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL  (WINAPI *pfn_GetFileVersionInfoExW)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
typedef DWORD (WINAPI *pfn_GetFileVersionInfoSizeA)(LPCSTR, LPDWORD);
typedef DWORD (WINAPI *pfn_GetFileVersionInfoSizeW)(LPCWSTR, LPDWORD);
typedef DWORD (WINAPI *pfn_GetFileVersionInfoSizeExA)(DWORD, LPCSTR, LPDWORD);
typedef DWORD (WINAPI *pfn_GetFileVersionInfoSizeExW)(DWORD, LPCWSTR, LPDWORD);
typedef DWORD (WINAPI *pfn_VerFindFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
typedef DWORD (WINAPI *pfn_VerFindFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
typedef DWORD (WINAPI *pfn_VerInstallFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
typedef DWORD (WINAPI *pfn_VerInstallFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
typedef DWORD (WINAPI *pfn_VerLanguageNameA)(DWORD, LPSTR, DWORD);
typedef DWORD (WINAPI *pfn_VerLanguageNameW)(DWORD, LPWSTR, DWORD);
typedef BOOL  (WINAPI *pfn_VerQueryValueA)(LPCVOID, LPCSTR, LPVOID *, PUINT);
typedef BOOL  (WINAPI *pfn_VerQueryValueW)(LPCVOID, LPCWSTR, LPVOID *, PUINT);

static const char *kExports[16] = {
    "GetFileVersionInfoA",
    "GetFileVersionInfoW",
    "GetFileVersionInfoExA",
    "GetFileVersionInfoExW",
    "GetFileVersionInfoSizeA",
    "GetFileVersionInfoSizeW",
    "GetFileVersionInfoSizeExA",
    "GetFileVersionInfoSizeExW",
    "VerFindFileA",
    "VerFindFileW",
    "VerInstallFileA",
    "VerInstallFileW",
    "VerLanguageNameA",
    "VerLanguageNameW",
    "VerQueryValueA",
    "VerQueryValueW",
};

int main(void) {
    WCHAR exe_dir[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        fprintf(stderr, "FAIL: GetModuleFileNameW failed\n");
        return 10;
    }
    for (DWORD i = n; i > 0; --i) {
        if (exe_dir[i - 1] == L'\\' || exe_dir[i - 1] == L'/') {
            exe_dir[i] = L'\0';
            break;
        }
    }
    SetCurrentDirectoryW(exe_dir);

    HMODULE ver = LoadLibraryW(L"version.dll");
    if (!ver) {
        fprintf(stderr, "FAIL: LoadLibraryW(version.dll) err=%lu\n", (unsigned long)GetLastError());
        return 11;
    }

    FARPROC procs[16];
    for (int i = 0; i < 16; ++i) {
        procs[i] = GetProcAddress(ver, kExports[i]);
        if (!procs[i]) {
            fprintf(stderr, "FAIL: missing export %s\n", kExports[i]);
            return 12;
        }
    }
    printf("OK: all 16 version.dll exports resolved\n");

    pfn_GetFileVersionInfoA       fn_InfoA       = (pfn_GetFileVersionInfoA)(void *)procs[0];
    pfn_GetFileVersionInfoW       fn_InfoW       = (pfn_GetFileVersionInfoW)(void *)procs[1];
    pfn_GetFileVersionInfoExA     fn_InfoExA     = (pfn_GetFileVersionInfoExA)(void *)procs[2];
    pfn_GetFileVersionInfoExW     fn_InfoExW     = (pfn_GetFileVersionInfoExW)(void *)procs[3];
    pfn_GetFileVersionInfoSizeA   fn_SizeA       = (pfn_GetFileVersionInfoSizeA)(void *)procs[4];
    pfn_GetFileVersionInfoSizeW   fn_SizeW       = (pfn_GetFileVersionInfoSizeW)(void *)procs[5];
    pfn_GetFileVersionInfoSizeExA fn_SizeExA     = (pfn_GetFileVersionInfoSizeExA)(void *)procs[6];
    pfn_GetFileVersionInfoSizeExW fn_SizeExW     = (pfn_GetFileVersionInfoSizeExW)(void *)procs[7];
    pfn_VerFindFileA              fn_FindA       = (pfn_VerFindFileA)(void *)procs[8];
    pfn_VerFindFileW              fn_FindW       = (pfn_VerFindFileW)(void *)procs[9];
    pfn_VerInstallFileA           fn_InstallA    = (pfn_VerInstallFileA)(void *)procs[10];
    pfn_VerInstallFileW           fn_InstallW    = (pfn_VerInstallFileW)(void *)procs[11];
    pfn_VerLanguageNameA          fn_LangA       = (pfn_VerLanguageNameA)(void *)procs[12];
    pfn_VerLanguageNameW          fn_LangW       = (pfn_VerLanguageNameW)(void *)procs[13];
    pfn_VerQueryValueA            fn_QueryA      = (pfn_VerQueryValueA)(void *)procs[14];
    pfn_VerQueryValueW            fn_QueryW      = (pfn_VerQueryValueW)(void *)procs[15];

    /* 1. Forward A/W version info calls on system kernel32.dll */
    const char *sys_a = "C:\\windows\\system32\\kernel32.dll";
    const WCHAR *sys_w = L"C:\\windows\\system32\\kernel32.dll";

    DWORD h1 = 0, h2 = 0, h3 = 0, h4 = 0;
    DWORD sz_a   = fn_SizeA(sys_a, &h1);
    DWORD sz_w   = fn_SizeW(sys_w, &h2);
    DWORD sz_exa = fn_SizeExA(0, sys_a, &h3);
    DWORD sz_exw = fn_SizeExW(0, sys_w, &h4);
    if (sz_a == 0 || sz_w == 0 || sz_exa == 0 || sz_exw == 0) {
        fprintf(stderr, "FAIL: GetFileVersionInfoSize* returned 0 (a=%lu w=%lu exa=%lu exw=%lu)\n",
                (unsigned long)sz_a, (unsigned long)sz_w, (unsigned long)sz_exa, (unsigned long)sz_exw);
        return 13;
    }

    BYTE buf_a[16384], buf_w[16384], buf_exa[16384], buf_exw[16384];
    if (sz_a > sizeof(buf_a) || sz_w > sizeof(buf_w) || sz_exa > sizeof(buf_exa) || sz_exw > sizeof(buf_exw)) {
        fprintf(stderr, "FAIL: version block too large\n");
        return 14;
    }

    if (!fn_InfoA(sys_a, h1, sz_a, buf_a) ||
        !fn_InfoW(sys_w, h2, sz_w, buf_w) ||
        !fn_InfoExA(0, sys_a, h3, sz_exa, buf_exa) ||
        !fn_InfoExW(0, sys_w, h4, sz_exw, buf_exw)) {
        fprintf(stderr, "FAIL: GetFileVersionInfo* failed\n");
        return 15;
    }

    LPVOID qptr_a = NULL, qptr_w = NULL;
    UINT qlen_a = 0, qlen_w = 0;
    if (!fn_QueryA(buf_a, "\\", &qptr_a, &qlen_a) || !qptr_a || qlen_a < sizeof(VS_FIXEDFILEINFO)) {
        fprintf(stderr, "FAIL: VerQueryValueA failed\n");
        return 16;
    }
    if (!fn_QueryW(buf_w, L"\\", &qptr_w, &qlen_w) || !qptr_w || qlen_w < sizeof(VS_FIXEDFILEINFO)) {
        fprintf(stderr, "FAIL: VerQueryValueW failed\n");
        return 17;
    }
    VS_FIXEDFILEINFO *ffi = (VS_FIXEDFILEINFO *)qptr_w;
    if (ffi->dwSignature != 0xFEEF04BDu) {
        fprintf(stderr, "FAIL: unexpected VS_FIXEDFILEINFO signature 0x%08lX\n",
                (unsigned long)ffi->dwSignature);
        return 18;
    }
    printf("OK: GetFileVersionInfo(Ex)A/W and VerQueryValueA/W forwarded cleanly\n");

    /* 2. Forward VerLanguageNameA/W */
    char lang_a[128] = {0};
    WCHAR lang_w[128] = {0};
    DWORD la = fn_LangA(0x0409, lang_a, (DWORD)sizeof(lang_a));
    DWORD lw = fn_LangW(0x0409, lang_w, (DWORD)(sizeof(lang_w) / sizeof(lang_w[0])));
    if (la == 0 || lw == 0 || lang_a[0] == '\0' || lang_w[0] == L'\0') {
        fprintf(stderr, "FAIL: VerLanguageNameA/W failed (la=%lu lw=%lu)\n",
                (unsigned long)la, (unsigned long)lw);
        return 19;
    }
    printf("OK: VerLanguageNameA/W forwarded cleanly (%s)\n", lang_a);

    /* 3. Forward VerFindFileA/W and VerInstallFileA/W (non-crashing forwarding probe) */
    char cur_a[MAX_PATH] = {0}, dst_a[MAX_PATH] = {0}, tmp_a[MAX_PATH] = {0};
    WCHAR cur_w[MAX_PATH] = {0}, dst_w[MAX_PATH] = {0}, tmp_w[MAX_PATH] = {0};
    UINT c_a = MAX_PATH, d_a = MAX_PATH, c_w = MAX_PATH, d_w = MAX_PATH;
    UINT t_a = MAX_PATH, t_w = MAX_PATH;
    (void)fn_FindA(0, "kernel32.dll", NULL, NULL, cur_a, &c_a, dst_a, &d_a);
    (void)fn_FindW(0, L"kernel32.dll", NULL, NULL, cur_w, &c_w, dst_w, &d_w);
    DWORD ins_a = fn_InstallA(0, "__missing_src__.dll", "__missing_dst__.dll",
                              ".", ".", ".", tmp_a, &t_a);
    DWORD ins_w = fn_InstallW(0, L"__missing_src__.dll", L"__missing_dst__.dll",
                              L".", L".", L".", tmp_w, &t_w);
    (void)ins_a;
    (void)ins_w;
    printf("OK: VerFindFileA/W and VerInstallFileA/W forwarded without crash\n");

    /* 4. Wait for version.dll loader thread to load S2CoopPlus.dll and write S2CoopPlus.log */
    HMODULE s2cp = NULL;
    for (int i = 0; i < 100; ++i) {
        s2cp = GetModuleHandleW(L"S2CoopPlus.dll");
        if (s2cp) {
            DWORD attr = GetFileAttributesW(L"S2CoopPlus.log");
            if (attr != INVALID_FILE_ATTRIBUTES) {
                FILE *f = fopen("S2CoopPlus.log", "rb");
                if (f) {
                    char buf[2048];
                    size_t rd = fread(buf, 1, sizeof(buf) - 1, f);
                    fclose(f);
                    buf[rd] = '\0';
                    if (strstr(buf, "S2CoopPlus v1.3 initializing") != NULL &&
                        strstr(buf, "events=30") != NULL) {
                        break;
                    }
                }
            }
        }
        Sleep(50);
    }
    if (!s2cp) {
        fprintf(stderr, "FAIL: S2CoopPlus.dll was not auto-loaded by version.dll\n");
        return 20;
    }
    printf("OK: S2CoopPlus.dll auto-loaded via version.dll\n");

    return 0;
}
"""


class TestWineLoad(unittest.TestCase):
    def test_version_proxy_exports_and_s2coopplus_load_under_wine(self):
        for name in ("version.dll", "S2CoopPlus.dll", "S2CoopPlus.ini"):
            self.assertTrue((WIN64_DIR / name).is_file(), f"Missing build artifact: {WIN64_DIR / name}")

        with tempfile.TemporaryDirectory(prefix="s2cp_wine_test_") as tmp:
            tmp_path = Path(tmp)
            stage_dir = tmp_path / "game"
            prefix_dir = tmp_path / "pfx"
            stage_dir.mkdir(parents=True, exist_ok=True)
            prefix_dir.mkdir(parents=True, exist_ok=True)

            shutil.copy2(WIN64_DIR / "version.dll", stage_dir / "version.dll")
            shutil.copy2(WIN64_DIR / "S2CoopPlus.dll", stage_dir / "S2CoopPlus.dll")
            shutil.copy2(WIN64_DIR / "S2CoopPlus.ini", stage_dir / "S2CoopPlus.ini")
            shutil.copytree(REPO_ROOT / "depot" / "777001_1001", stage_dir / "Depots" / "777001_1001")

            probe_c = tmp_path / "wine_probe.c"
            probe_exe = stage_dir / "wine_probe.exe"
            probe_c.write_text(PROBE_C, encoding="utf-8")

            compile_cmd = [
                "uv", "run", "--offline", "--with", "ziglang",
                "python", "-m", "ziglang", "cc",
                "-target", "x86_64-windows-gnu", "-std=c17", "-O2",
                str(probe_c), "-o", str(probe_exe),
            ]
            comp = subprocess.run(compile_cmd, capture_output=True, text=True, check=False)
            self.assertEqual(
                comp.returncode, 0,
                f"Failed to compile wine_probe.exe:\nSTDOUT:\n{comp.stdout}\nSTDERR:\n{comp.stderr}",
            )

            env = os.environ.copy()
            env["WINEPREFIX"] = str(prefix_dir)
            env["WINEARCH"] = "win64"
            env["WINEDEBUG"] = "-all"
            env["WINEDLLOVERRIDES"] = "version=n,b"
            env.pop("DISPLAY", None)

            try:
                proc = subprocess.run(
                    ["wine", str(probe_exe)],
                    cwd=str(stage_dir),
                    env=env,
                    capture_output=True,
                    text=True,
                    timeout=90,
                    check=False,
                )
            finally:
                subprocess.run(["wineserver", "-k"], env=env, capture_output=True, timeout=10, check=False)

            self.assertEqual(
                proc.returncode, 0,
                f"wine_probe.exe failed (rc={proc.returncode}):\nSTDOUT:\n{proc.stdout}\nSTDERR:\n{proc.stderr}",
            )
            self.assertIn("OK: all 16 version.dll exports resolved", proc.stdout)
            self.assertIn("OK: S2CoopPlus.dll auto-loaded via version.dll", proc.stdout)

            log_path = stage_dir / "S2CoopPlus.log"
            self.assertTrue(log_path.is_file(), "S2CoopPlus.log was not created")
            log_text = log_path.read_text(encoding="utf-8", errors="replace")
            self.assertIn("S2CoopPlus v1.3 initializing", log_text)
            self.assertIn("events=30", log_text)
            self.assertIn("Loaded 30 data-driven events", log_text)
            self.assertIn("Loaded config from", log_text)
            self.assertNotIn("VEH CAUGHT", log_text)
            self.assertNotIn("FATAL", log_text)


if __name__ == "__main__":
    unittest.main(verbosity=2)
