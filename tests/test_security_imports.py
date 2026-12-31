#!/usr/bin/env python3
"""Pure-stdlib PE64 import table security audit for S2CoopPlus Win64 DLLs.

Verifies that build/win64/version.dll and build/win64/S2CoopPlus.dll:
  1. Are valid PE32+ (AMD64) binaries with parseable Import Directories.
  2. Import ONLY from kernel32.dll and standard Windows UCRT api-ms-win-crt-*.dll.
  3. Have zero forbidden system/network/shell/crypto/registry DLL imports
     (including delay-load imports).
  4. Import zero process-creation or cross-process memory injection APIs from kernel32.dll.
"""

import struct
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
WIN64_DIR = REPO_ROOT / "build" / "win64"

TARGET_DLLS = (
    ("version.dll", ("GetProcAddress", "LoadLibraryW")),
    ("S2CoopPlus.dll", ("AddVectoredExceptionHandler", "VirtualProtect")),
)

FORBIDDEN_DLLS = {
    "ws2_32.dll",
    "wsock32.dll",
    "winhttp.dll",
    "wininet.dll",
    "advapi32.dll",
    "shell32.dll",
    "crypt32.dll",
    "urlmon.dll",
    "dnsapi.dll",
    "iphlpapi.dll",
    "secur32.dll",
    "user32.dll",
    "ole32.dll",
    "oleaut32.dll",
    "ntdll.dll",
    "bcrypt.dll",
    "ncrypt.dll",
    "shlwapi.dll",
    "psapi.dll",
    "dbghelp.dll",
    "netapi32.dll",
    "rpcrt4.dll",
    "winmm.dll",
    "gdi32.dll",
}

FORBIDDEN_KERNEL32_FUNCS = {
    "createprocessa",
    "createprocessw",
    "createprocessasusera",
    "createprocessasuserw",
    "createprocessinternala",
    "createprocessinternalw",
    "winexec",
    "loadmodule",
    "openprocess",
    "writeprocessmemory",
    "readprocessmemory",
    "createremotethread",
    "createremotethreadex",
    "virtualallocex",
    "virtualprotectex",
    "queueuserapc",
    "setthreadcontext",
}


def is_allowed_dll(dll_name: str) -> bool:
    low = dll_name.lower()
    if low == "kernel32.dll":
        return True
    if low.startswith("api-ms-win-crt-") and low.endswith(".dll"):
        return True
    return False


def parse_pe64_imports(pe_path: Path) -> tuple[dict[str, list[str]], list[str]]:
    """Parse standard and delay-load import tables of a PE32+ (AMD64) binary using stdlib only."""
    data = pe_path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ValueError(f"{pe_path}: missing MZ DOS header")

    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off + 24 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        raise ValueError(f"{pe_path}: missing PE signature at 0x{pe_off:x}")

    machine, num_sections, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
    if machine != 0x8664:
        raise ValueError(f"{pe_path}: expected AMD64 machine 0x8664, got 0x{machine:04x}")

    opt_off = pe_off + 24
    if opt_off + opt_size > len(data) or opt_size < 128:
        raise ValueError(f"{pe_path}: truncated PE32+ optional header")

    magic = struct.unpack_from("<H", data, opt_off)[0]
    if magic != 0x20B:
        raise ValueError(f"{pe_path}: expected PE32+ magic 0x20B, got 0x{magic:04x}")

    num_rva_sizes = struct.unpack_from("<I", data, opt_off + 108)[0]
    if num_rva_sizes < 2:
        raise ValueError(f"{pe_path}: NumberOfRvaAndSizes={num_rva_sizes} < 2")

    data_dir_off = opt_off + 112
    import_rva, _ = struct.unpack_from("<II", data, data_dir_off + 1 * 8)
    delay_rva = 0
    if num_rva_sizes > 13 and data_dir_off + 14 * 8 <= opt_off + opt_size:
        delay_rva, _ = struct.unpack_from("<II", data, data_dir_off + 13 * 8)

    sec_off = opt_off + opt_size
    if sec_off + num_sections * 40 > len(data):
        raise ValueError(f"{pe_path}: truncated section table")

    sections = []
    for i in range(num_sections):
        s_off = sec_off + i * 40
        vsize, vaddr, rsize, roff = struct.unpack_from("<IIII", data, s_off + 8)
        span = max(vsize, rsize)
        sections.append((vaddr, span, roff, rsize))

    def rva_to_off(rva: int) -> int:
        for vaddr, span, roff, rsize in sections:
            if vaddr <= rva < vaddr + span:
                delta = rva - vaddr
                if delta >= rsize:
                    raise ValueError(f"{pe_path}: RVA 0x{rva:x} lies beyond raw section data")
                off = roff + delta
                if off >= len(data):
                    raise ValueError(f"{pe_path}: mapped file offset 0x{off:x} out of range")
                return off
        raise ValueError(f"{pe_path}: unmapped RVA 0x{rva:x}")

    def read_cstr(rva: int) -> str:
        off = rva_to_off(rva)
        end = data.index(b"\x00", off)
        return data[off:end].decode("ascii", errors="strict")

    imports: dict[str, list[str]] = {}
    if import_rva != 0:
        cur = rva_to_off(import_rva)
        while cur + 20 <= len(data):
            orig_first, _, _, name_rva, first_thunk = struct.unpack_from("<IIIII", data, cur)
            if orig_first == 0 and name_rva == 0 and first_thunk == 0:
                break
            dll_name = read_cstr(name_rva)
            thunk_rva = orig_first if orig_first != 0 else first_thunk
            funcs: list[str] = []
            if thunk_rva != 0:
                t_off = rva_to_off(thunk_rva)
                while t_off + 8 <= len(data):
                    entry = struct.unpack_from("<Q", data, t_off)[0]
                    if entry == 0:
                        break
                    if entry & (1 << 63):
                        funcs.append(f"ordinal:{entry & 0xFFFF}")
                    else:
                        hint_name_rva = entry & 0x7FFFFFFF
                        funcs.append(read_cstr(hint_name_rva + 2))
                    t_off += 8
            imports.setdefault(dll_name, []).extend(funcs)
            cur += 20

    delay_dlls: list[str] = []
    if delay_rva != 0:
        cur = rva_to_off(delay_rva)
        while cur + 32 <= len(data):
            attrs, dll_name_rva, _, _, _, _, _, _ = struct.unpack_from("<IIIIIIII", data, cur)
            if attrs == 0 and dll_name_rva == 0:
                break
            if dll_name_rva != 0:
                delay_dlls.append(read_cstr(dll_name_rva))
            cur += 32

    return imports, delay_dlls


class TestSecurityImports(unittest.TestCase):
    def test_win64_dll_imports_strict_allowlist(self):
        for dll_filename, expected_symbols in TARGET_DLLS:
            pe_path = WIN64_DIR / dll_filename
            self.assertTrue(
                pe_path.is_file(),
                f"Missing built Win64 binary {pe_path} (run bash scripts/build.sh first)",
            )

            imports, delay_dlls = parse_pe64_imports(pe_path)
            self.assertTrue(imports, f"{dll_filename}: parsed empty import table")

            imports_lower = {k.lower(): (k, v) for k, v in imports.items()}
            self.assertIn(
                "kernel32.dll",
                imports_lower,
                f"{dll_filename}: expected kernel32.dll in parsed import table (parser sanity check)",
            )

            _, k32_funcs = imports_lower["kernel32.dll"]
            self.assertGreater(
                len(k32_funcs),
                10,
                f"{dll_filename}: expected >10 kernel32.dll imports, got {len(k32_funcs)}",
            )

            total_funcs = sum(len(v) for v in imports.values())
            self.assertGreater(
                total_funcs,
                10,
                f"{dll_filename}: expected >10 total imports, got {total_funcs}",
            )

            for sym in expected_symbols:
                self.assertIn(
                    sym,
                    k32_funcs,
                    f"{dll_filename}: expected known kernel32 symbol {sym!r} in parsed imports",
                )

            disallowed_dlls = []
            for dll_name in sorted(imports.keys()):
                low = dll_name.lower()
                if low in FORBIDDEN_DLLS or not is_allowed_dll(dll_name):
                    disallowed_dlls.append(dll_name)
            self.assertEqual(
                disallowed_dlls,
                [],
                f"{dll_filename}: disallowed imported DLL(s): {disallowed_dlls}",
            )

            disallowed_delay = [d for d in delay_dlls if d.lower() in FORBIDDEN_DLLS or not is_allowed_dll(d)]
            self.assertEqual(
                disallowed_delay,
                [],
                f"{dll_filename}: disallowed delay-load DLL(s): {disallowed_delay}",
            )

            forbidden_funcs = [
                fn for fn in k32_funcs if fn.lower() in FORBIDDEN_KERNEL32_FUNCS
            ]
            self.assertEqual(
                forbidden_funcs,
                [],
                f"{dll_filename}: forbidden kernel32 function(s) imported: {forbidden_funcs}",
            )


if __name__ == "__main__":
    unittest.main(verbosity=2)
