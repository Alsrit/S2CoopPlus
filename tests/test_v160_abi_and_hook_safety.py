#!/usr/bin/env python3
"""Static v1.6.0 steam_api64.dll export parity, 64-bit GCHandle ABI, and hook safety audit."""

import os
import re
import struct
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SRC_NATIVE = REPO_ROOT / "src" / "native"
IL2CPP_API_H = SRC_NATIVE / "il2cpp_api.h"
CONFIG_UI_C = SRC_NATIVE / "config_ui.c"
NET_HOOKS_C = SRC_NATIVE / "net_hooks.c"
GAMEPLAY_HOOKS_C = SRC_NATIVE / "gameplay_hooks.c"

DEFAULT_GAME_DIR = Path("/home/vaniab/Games/SteamLibrary/steamapps/common/SYNTHETIK 2")
STEAM_API_REL = Path("Synthetik2_Data") / "Plugins" / "x86_64" / "steam_api64.dll"


def strip_c_comments(src: str) -> str:
    pattern = re.compile(
        r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')|(/\*[\s\S]*?\*/|//[^\n]*)',
        re.MULTILINE,
    )
    return pattern.sub(lambda m: m.group(1) if m.group(1) is not None else " ", src)


def extract_c_function_body(code: str, sig_pattern: str, filename: str) -> str:
    m = re.search(sig_pattern, code)
    if not m:
        raise AssertionError(f"Could not locate function matching /{sig_pattern}/ in {filename}")
    start = m.end() - 1
    depth = 0
    i = start
    n = len(code)
    in_str = None
    while i < n:
        ch = code[i]
        if in_str is not None:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == in_str:
                in_str = None
        else:
            if ch in ('"', "'"):
                in_str = ch
            elif ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    return code[start + 1 : i]
        i += 1
    raise AssertionError(f"Unterminated function body for /{sig_pattern}/ in {filename}")


def locate_steam_api64_dll() -> Path | None:
    """Locate steam_api64.dll honoring SYNTHETIK2_GAME_DIR, S2_GAME_DIR, default path, and Steam VDF."""
    candidates: list[Path] = []
    for env_key in ("SYNTHETIK2_GAME_DIR", "S2_GAME_DIR"):
        val = os.environ.get(env_key, "").strip()
        if val:
            candidates.append(Path(val))

    candidates.append(DEFAULT_GAME_DIR)

    vdf_candidates = [
        Path.home() / ".local" / "share" / "Steam" / "steamapps" / "libraryfolders.vdf",
        Path.home() / ".steam" / "steam" / "steamapps" / "libraryfolders.vdf",
        Path.home() / ".steam" / "root" / "steamapps" / "libraryfolders.vdf",
    ]
    for vdf_path in vdf_candidates:
        if not vdf_path.is_file():
            continue
        try:
            vdf_text = vdf_path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        for m in re.finditer(r'"path"\s+"([^"]+)"', vdf_text):
            lib_path = Path(m.group(1).replace("\\\\", "/"))
            candidates.append(lib_path / "steamapps" / "common" / "SYNTHETIK 2")

    seen: set[Path] = set()
    for game_dir in candidates:
        resolved = game_dir.resolve() if game_dir.exists() else game_dir
        if resolved in seen:
            continue
        seen.add(resolved)
        dll_path = game_dir / STEAM_API_REL
        if dll_path.is_file():
            return dll_path

    return None


def parse_pe64_exports(pe_path: Path) -> set[str]:
    """Parse the Export Directory of a PE32+ (AMD64) DLL using stdlib only."""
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
    if num_rva_sizes < 1:
        raise ValueError(f"{pe_path}: NumberOfRvaAndSizes={num_rva_sizes} < 1")

    export_rva, export_size = struct.unpack_from("<II", data, opt_off + 112)
    if export_rva == 0 or export_size == 0:
        raise ValueError(f"{pe_path}: empty Export Directory")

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

    exp_off = rva_to_off(export_rva)
    if exp_off + 40 > len(data):
        raise ValueError(f"{pe_path}: truncated IMAGE_EXPORT_DIRECTORY")

    _, _, _, _, _, _, _, num_names, _, names_rva, _ = struct.unpack_from("<IIHHIIIIIII", data, exp_off)
    if num_names == 0 or names_rva == 0:
        return set()

    names_off = rva_to_off(names_rva)
    exports: set[str] = set()
    for i in range(num_names):
        name_rva = struct.unpack_from("<I", data, names_off + i * 4)[0]
        str_off = rva_to_off(name_rva)
        end = data.index(b"\x00", str_off)
        exports.add(data[str_off:end].decode("ascii", errors="strict"))
    return exports


def find_calls_outside_veh_try(code: str, call_regex: re.Pattern[str]) -> list[tuple[int, str]]:
    """Return (line_no, match_text) for calls NOT lexically inside an `if (S2CP_VEH_TRY(...)) { ... }` block."""
    # Tokenize braces and `S2CP_VEH_TRY` guard openings while respecting string/char literals.
    veh_try_re = re.compile(r"\bif\s*\(\s*S2CP_VEH_TRY\s*\([^)]*\)\s*\)\s*\{")
    veh_open_braces: set[int] = set()
    for m in veh_try_re.finditer(code):
        veh_open_braces.add(m.end() - 1)

    brace_stack: list[bool] = []
    in_veh_depth = 0
    in_str: str | None = None
    i = 0
    n = len(code)
    veh_ranges: list[tuple[int, int]] = []
    active_start: int | None = None

    while i < n:
        ch = code[i]
        if in_str is not None:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == in_str:
                in_str = None
        else:
            if ch in ('"', "'"):
                in_str = ch
            elif ch == "{":
                is_veh = i in veh_open_braces
                brace_stack.append(is_veh)
                if is_veh:
                    if in_veh_depth == 0:
                        active_start = i
                    in_veh_depth += 1
            elif ch == "}":
                if brace_stack:
                    was_veh = brace_stack.pop()
                    if was_veh:
                        in_veh_depth -= 1
                        if in_veh_depth == 0 and active_start is not None:
                            veh_ranges.append((active_start, i))
                            active_start = None
        i += 1

    def inside_veh(pos: int) -> bool:
        return any(s <= pos <= e for s, e in veh_ranges)

    outside: list[tuple[int, str]] = []
    for m in call_regex.finditer(code):
        if not inside_veh(m.start()):
            line_no = code.count("\n", 0, m.start()) + 1
            outside.append((line_no, m.group(0)))
    return outside


class TestV160AbiAndHookSafety(unittest.TestCase):
    def test_steam_api64_exports_parity(self):
        steam_dll = locate_steam_api64_dll()
        if steam_dll is None:
            self.skipTest("SYNTHETIK 2 game directory / steam_api64.dll not found on this host")

        exports = parse_pe64_exports(steam_dll)
        self.assertGreater(len(exports), 100, f"Unexpectedly small export table in {steam_dll}")
        self.assertTrue(
            any(sym in exports for sym in ("SteamAPI_Init", "SteamAPI_InitFlat", "SteamAPI_GetHSteamUser")),
            f"Sanity check failed on {steam_dll} exports",
        )

        net_code = strip_c_comments(NET_HOOKS_C.read_text(encoding="utf-8"))
        all_steam_syms = re.findall(
            r'GetProcAddress\s*\([^,]+,\s*"(SteamAPI_[^"]+)"\s*\)',
            net_code,
        )
        self.assertGreaterEqual(
            len(all_steam_syms),
            10,
            f"Expected >=10 SteamAPI_* GetProcAddress calls in net_hooks.c, found {len(all_steam_syms)}",
        )

        missing_syms = sorted({sym for sym in all_steam_syms if sym not in exports})
        self.assertEqual(
            missing_syms,
            [],
            f"Missing SteamAPI_* exports in {steam_dll}: {missing_syms}",
        )

    def test_il2cpp_api_gchandle_64bit_abi(self):
        code = strip_c_comments(IL2CPP_API_H.read_text(encoding="utf-8"))

        if "s2cp_gchandle_t" in code:
            self.assertRegex(
                code,
                r"typedef\s+uintptr_t\s+s2cp_gchandle_t\s*;",
                "il2cpp_api.h must define typedef uintptr_t s2cp_gchandle_t;",
            )

        self.assertRegex(
            code,
            r"\b(?:s2cp_gchandle_t|uintptr_t)\s*\(\s*\*\s*gchandle_new\s*\)\s*\(\s*Il2CppObject\s*\*\s*obj\s*,\s*bool\s+pinned\s*\)",
            "gchandle_new in il2cpp_api.h must return s2cp_gchandle_t or uintptr_t (not uint32_t)",
        )
        self.assertRegex(
            code,
            r"\bIl2CppObject\s*\*\s*\(\s*\*\s*gchandle_get_target\s*\)\s*\(\s*(?:s2cp_gchandle_t|uintptr_t)\b",
            "gchandle_get_target in il2cpp_api.h must take s2cp_gchandle_t or uintptr_t (not uint32_t)",
        )
        self.assertRegex(
            code,
            r"\bvoid\s*\(\s*\*\s*gchandle_free\s*\)\s*\(\s*(?:s2cp_gchandle_t|uintptr_t)\b",
            "gchandle_free in il2cpp_api.h must take s2cp_gchandle_t or uintptr_t (not uint32_t)",
        )
        self.assertNotRegex(
            code,
            r"\buint32_t[^\n;]*\bgchandle_(?:new|get_target|free)\b|\bgchandle_(?:get_target|free)[^\n;]*\buint32_t\b",
            "il2cpp_api.h must not use uint32_t for any gchandle_* declaration",
        )

    def test_config_ui_gchandle_types_and_veh_wrappers(self):
        code = strip_c_comments(CONFIG_UI_C.read_text(encoding="utf-8"))

        # 1. Zero uint32_t GCHandle fields or variables
        bad_u32_decls: list[str] = []
        for m in re.finditer(r"\buint32_t\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[[^\]]*\])?\s*(?:=\s*([^;]+))?;", code):
            ident = m.group(1)
            init_expr = m.group(2) or ""
            is_gc_name = (
                ident == "h"
                or "gc" in ident.lower()
                or "handle" in ident.lower()
            )
            is_gc_init = bool(
                re.search(r"gchandle_|_gc\b|_handle\b|chat_handles|gc_handles", init_expr)
            )
            if is_gc_name or is_gc_init:
                bad_u32_decls.append(f"{ident} (= {init_expr.strip()})" if init_expr else ident)

        self.assertEqual(
            bad_u32_decls,
            [],
            f"config_ui.c still declares uint32_t GCHandle field(s)/var(s): {bad_u32_decls}",
        )

        # 2. Zero raw g_il2cpp.gchandle_* calls outside S2CP_VEH_TRY-guarded wrappers
        call_re = re.compile(r"\bg_il2cpp\.gchandle_(?:new|get_target|free)\s*\(")
        all_calls = call_re.findall(code)
        self.assertGreaterEqual(
            len(all_calls),
            3,
            "Expected g_il2cpp.gchandle_{new,get_target,free} calls inside VEH-guarded wrappers in config_ui.c",
        )
        outside = find_calls_outside_veh_try(code, call_re)
        self.assertEqual(
            outside,
            [],
            f"Raw g_il2cpp.gchandle_* call(s) outside S2CP_VEH_TRY guard in config_ui.c: {outside}",
        )

    def test_config_ui_shutdown_removes_hooks_before_handle_cleanup(self):
        code = strip_c_comments(CONFIG_UI_C.read_text(encoding="utf-8"))
        shutdown_body = extract_c_function_body(
            code, r"\bvoid\s+s2cp_config_ui_shutdown\s*\(\s*void\s*\)\s*\{", "config_ui.c"
        )

        hook_rem_positions = [m.start() for m in re.finditer(r"\bs2cp_hook_remove\s*\(", shutdown_body)]
        self.assertGreaterEqual(
            len(hook_rem_positions),
            1,
            "s2cp_config_ui_shutdown() must remove hooks via s2cp_hook_remove()",
        )

        cleanup_positions = [
            m.start()
            for m in re.finditer(
                r"\b(?:safe_gchandle_free|gchandle_free|release_all_gc|unregister_all_chat_sources)\s*\(|\b(?:cyrillic_font_gc|theme_spr_bg_gc|theme_spr_int_gc|theme_font_gc)\s*=\s*0",
                shutdown_body,
            )
        ]
        self.assertGreaterEqual(
            len(cleanup_positions),
            1,
            "s2cp_config_ui_shutdown() must perform GCHandle/chat-source cleanup",
        )

        self.assertLess(
            max(hook_rem_positions),
            min(cleanup_positions),
            "s2cp_config_ui_shutdown() must remove ALL hooks before any GCHandle/handle cleanup",
        )

    def test_net_hooks_steam_safety_invariants(self):
        code = strip_c_comments(NET_HOOKS_C.read_text(encoding="utf-8"))

        # 1. plat_mgr class == g_cls_s2_steam_mgr before reading currentSteamLobby
        lobby_id_body = extract_c_function_body(
            code, r"\bstatic\s+uint64_t\s+get_current_steam_lobby_id\s*\(\s*void\s*\)\s*\{", "net_hooks.c"
        )
        cls_check = re.search(
            r"object_get_class\s*\(\s*plat_mgr\s*\)\s*(?:!=|==)\s*g_cls_s2_steam_mgr",
            lobby_id_body,
        )
        self.assertIsNotNone(
            cls_check,
            "get_current_steam_lobby_id() must check plat_mgr class == g_cls_s2_steam_mgr",
        )
        lobby_field = re.search(r"currentSteamLobby|g_off_steam_mgr_lobby", lobby_id_body)
        self.assertIsNotNone(lobby_field, "get_current_steam_lobby_id() must read currentSteamLobby / g_off_steam_mgr_lobby")
        self.assertLess(
            cls_check.start(),
            lobby_field.start(),
            "get_current_steam_lobby_id() must verify plat_mgr class == g_cls_s2_steam_mgr BEFORE reading currentSteamLobby",
        )

        # 2. poll_steam_lobby_config_if_client: mm_get_data & SteamNetworkingMessage_t pointer checks, snm_recv clamp, VEH log
        poll_body = extract_c_function_body(
            code,
            r"\bstatic\s+void\s+poll_steam_lobby_config_if_client\s*\([^)]*\)\s*\{",
            "net_hooks.c",
        )
        self.assertIsNotNone(
            re.search(r"mm_get_data\s*\([^)]*\)[\s\S]{0,200}s2cp_is_readable_ptr\s*\(", poll_body),
            "poll_steam_lobby_config_if_client() must validate mm_get_data() return pointer with s2cp_is_readable_ptr()",
        )
        self.assertIsNotNone(
            re.search(r"s2cp_is_readable_ptr\s*\(\s*msg\b", poll_body),
            "poll_steam_lobby_config_if_client() must validate SteamNetworkingMessage_t *msg with s2cp_is_readable_ptr()",
        )
        self.assertIsNotNone(
            re.search(r"s2cp_is_readable_ptr\s*\(\s*pdata\b", poll_body),
            "poll_steam_lobby_config_if_client() must validate SteamNetworkingMessage_t payload pdata with s2cp_is_readable_ptr()",
        )

        # snm_recv return count clamped before iterating msgs[i]
        self.assertIsNotNone(
            re.search(
                r"snm_recv\s*\([^;]+\)\s*;[\s\S]{0,250}(?:if\s*\(\s*n\s*(?:>|>=|<|<=)\s*|\bi\s*<\s*n\s*&&\s*i\s*<|n\s*=\s*\(\s*n\s*>)",
                poll_body,
            ),
            "poll_steam_lobby_config_if_client() must clamp snm_recv() return count before indexing msgs[]",
        )

        # 3. VEH catches in SteamAPI helpers must log via s2cp_log
        for fn_sig in (
            r"\bstatic\s+uint64_t\s+get_local_steam_id64\s*\([^)]*\)\s*\{",
            r"\bstatic\s+void\s+push_host_config_to_steam_lobby\s*\([^)]*\)\s*\{",
            r"\bstatic\s+void\s+poll_steam_lobby_config_if_client\s*\([^)]*\)\s*\{",
            r"\bstatic\s+void\s+apply_steam_send_buffer_size_4mb\s*\([^)]*\)\s*\{",
        ):
            fn_body = extract_c_function_body(code, fn_sig, "net_hooks.c")
            veh_elses = re.findall(
                r"S2CP_VEH_TRY\s*\([^)]*\)[\s\S]*?\}\s*else\s*\{([\s\S]*?)\}",
                fn_body,
            )
            self.assertGreaterEqual(
                len(veh_elses),
                1,
                f"Expected S2CP_VEH_TRY ... else block in {fn_sig}",
            )
            for else_blk in veh_elses:
                self.assertIn(
                    "s2cp_log(",
                    else_blk,
                    f"VEH catch else-block in {fn_sig} must log via s2cp_log()",
                )

    def test_selftest_entrypoints_present(self):
        api_h = strip_c_comments(IL2CPP_API_H.read_text(encoding="utf-8"))
        net_c = strip_c_comments(NET_HOOKS_C.read_text(encoding="utf-8"))
        gp_c = strip_c_comments(GAMEPLAY_HOOKS_C.read_text(encoding="utf-8"))
        ui_c = strip_c_comments(CONFIG_UI_C.read_text(encoding="utf-8"))

        self.assertIsNotNone(
            re.search(r"\bs2cp_net_run_selftest\s*\(", api_h),
            "il2cpp_api.h missing s2cp_net_run_selftest declaration",
        )
        self.assertIsNotNone(
            re.search(r"\bs2cp_gameplay_run_selftest\s*\(", api_h),
            "il2cpp_api.h missing s2cp_gameplay_run_selftest declaration",
        )

        self.assertIsNotNone(
            re.search(r"\bbool\s+s2cp_net_run_selftest\s*\(", net_c),
            "net_hooks.c missing bool s2cp_net_run_selftest() definition",
        )
        self.assertIsNotNone(
            re.search(r"\bbool\s+s2cp_gameplay_run_selftest\s*\(", gp_c),
            "gameplay_hooks.c missing bool s2cp_gameplay_run_selftest() definition",
        )

        for tok in (
            "S2CP_SELFTEST",
            "s2cp_net_run_selftest",
            "s2cp_gameplay_run_selftest",
            "S2CP_SELFTEST PASS",
            "S2CP_SELFTEST FAIL",
        ):
            self.assertIn(tok, ui_c, f"config_ui.c missing selftest token {tok!r}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
