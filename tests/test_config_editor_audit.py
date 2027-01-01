#!/usr/bin/env python3
"""Schema parity, RU/EN localization, Windows script encoding/CRLF, and doc integrity audit."""

import re
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
INI_PATH = REPO_ROOT / "assets" / "S2CoopPlus.ini"
CONFIG_H_PATH = REPO_ROOT / "src" / "common" / "config.h"
SCHEMA_H_PATH = REPO_ROOT / "src" / "common" / "config_schema.h"
SCHEMA_C_PATH = REPO_ROOT / "src" / "common" / "config_schema.c"
EVENT_DIRECTOR_C_PATH = REPO_ROOT / "src" / "common" / "event_director.c"
CONFIG_UI_C_PATH = REPO_ROOT / "src" / "native" / "config_ui.c"
NET_HOOKS_C_PATH = REPO_ROOT / "src" / "native" / "net_hooks.c"
GAMEPLAY_HOOKS_C_PATH = REPO_ROOT / "src" / "native" / "gameplay_hooks.c"
IL2CPP_BRIDGE_C_PATH = REPO_ROOT / "src" / "native" / "il2cpp_bridge.c"
README_EN_PATH = REPO_ROOT / "README.md"
README_RU_PATH = REPO_ROOT / "README.ru.md"
INSTALL_WIN_TXT_PATH = REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt"

SKIP_DIRS = {".git", "build", "dist", "__pycache__"}

CYRILLIC_RE = re.compile(r"[А-Яа-яЁё]")

BANNED_AND_STALE_PATTERNS = [
    ("stale event identifier", re.compile(
        r"\b(?:EVT_)?(?:AMMO_SURGE|BOUNTY_SQUAD|ORBITAL_BARRAGE|VOLATILE_RELOAD|"
        r"COOP_TETHER_OVERDRIVE|LAST_STAND_ADRENALINE|SUPPLY_PINATA|EMP_BLACKOUT)\b",
        re.IGNORECASE,
    )),
    ("stale/scrap/unauthentic term", re.compile(
        r"(?:пиньят|pinata|овердрайв|экстренн\w*\s+хил|экстренн\w*\s+лечени|"
        r"металлолом|экономик\w*\s+лома|scrap\s+economy|\bscrap\b|\bsalvage\b|"
        r"\bлом(?:а|у|ом|е|ов)?\b|процедурн|procedural|(?<![а-яёa-z0-9_])оз(?![а-яёa-z0-9_]))",
        re.IGNORECASE,
    )),
    ("AI/meta phrasing", re.compile(
        r"(?:\bии\b|без\s+ии|не-ии|\bllm\b|non[- ]ai|zero[- ]ai)",
        re.IGNORECASE,
    )),
    ("non-public phrasing", re.compile(
        r"(?:для\s+друзей|реальной\s+установк\w*|на\s+этом\s+ПК)",
        re.IGNORECASE,
    )),
]


def parse_ini_keys(ini_path: Path) -> tuple:
    text = ini_path.read_text(encoding="utf-8-sig")
    current_section = None
    keys = []
    key_to_section = {}
    duplicates = []

    for raw_line in text.splitlines():
        line = raw_line
        for comment_char in (";", "#"):
            idx = line.find(comment_char)
            if idx != -1:
                line = line[:idx]
        line = line.strip()
        if not line:
            continue
        if line.startswith("[") and line.endswith("]"):
            current_section = line[1:-1].strip()
            continue
        if "=" not in line:
            continue
        key, _val = line.split("=", 1)
        key = key.strip()
        if key in key_to_section:
            duplicates.append(key)
        keys.append(key)
        key_to_section[key] = current_section

    return keys, key_to_section, duplicates


def parse_c_struct_fields(config_h_path: Path) -> list:
    text = config_h_path.read_text(encoding="utf-8")
    m = re.search(r"typedef\s+struct\s+s2cp_config\s*\{(.*?)\}\s*s2cp_config_t\s*;", text, re.DOTALL)
    if not m:
        raise AssertionError("Could not locate struct s2cp_config in src/common/config.h")
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.DOTALL)
    fields = []
    for line in body.splitlines():
        line = line.strip()
        if not line or not line.endswith(";"):
            continue
        fm = re.match(r"[A-Za-z_][A-Za-z0-9_]*\s+([A-Za-z_][A-Za-z0-9_]*)\s*;", line)
        if fm:
            fields.append(fm.group(1))
    return fields


def unescape_c_string(s: str) -> str:
    return (
        s.replace('\\"', '"')
        .replace("\\n", "\n")
        .replace("\\t", "\t")
        .replace("\\\\", "\\")
    )


def strip_c_comments(src: str) -> str:
    pattern = re.compile(
        r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')|(/\*[\s\S]*?\*/|//[^\n]*)',
        re.MULTILINE,
    )
    return pattern.sub(lambda m: m.group(1) if m.group(1) is not None else " ", src)


def extract_c_function_body(code: str, sig_pattern: str) -> str:
    m = re.search(sig_pattern, code)
    if not m:
        raise AssertionError(f"Could not locate function matching /{sig_pattern}/ in config_ui.c")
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
    raise AssertionError(f"Unterminated function body for /{sig_pattern}/ in config_ui.c")


def parse_kparam_descs(schema_c_path: Path) -> list:
    text = schema_c_path.read_text(encoding="utf-8")
    m = re.search(
        r"static\s+const\s+s2cp_cfg_param_desc_t\s+kParamDescs\[[^\]]+\]\s*=\s*\{(.*?)\n\};",
        text,
        re.DOTALL,
    )
    if not m:
        raise AssertionError("Could not locate kParamDescs in src/common/config_schema.c")
    body = m.group(1)

    entries = []
    for block in re.findall(r"\{([^{}]+)\}", body):
        strings = [unescape_c_string(s) for s in re.findall(r'"((?:[^"\\]|\\.)*)"', block)]
        if len(strings) != 6:
            raise AssertionError(f"Expected 6 string literals in kParamDescs entry, got {len(strings)}: {block!r}")
        ini_key, section, label_en, label_ru, desc_en, desc_ru = strings

        cat_m = re.search(r"\b(S2CP_CFG_CAT_[A-Z0-9_]+)\b", block)
        off_m = re.search(r"offsetof\s*\(\s*s2cp_config_t\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)", block)
        if not cat_m or not off_m:
            raise AssertionError(f"Missing category or offsetof in kParamDescs entry {ini_key!r}")

        entries.append({
            "ini_key": ini_key,
            "section": section,
            "category": cat_m.group(1),
            "field": off_m.group(1),
            "label_en": label_en,
            "label_ru": label_ru,
            "desc_en": desc_en,
            "desc_ru": desc_ru,
        })
    return entries


class TestConfigEditorAudit(unittest.TestCase):
    def test_1_to_1_schema_parity(self):
        schema_h_text = SCHEMA_H_PATH.read_text(encoding="utf-8")
        self.assertRegex(
            schema_h_text,
            r"#define\s+S2CP_CFG_PARAM_COUNT\s+32u\b",
            "S2CP_CFG_PARAM_COUNT must be 32u",
        )

        ini_keys, ini_sections, ini_dups = parse_ini_keys(INI_PATH)
        self.assertEqual(ini_dups, [], f"Duplicate keys in {INI_PATH.name}: {ini_dups}")
        self.assertEqual(len(ini_keys), 32, f"Expected 32 keys in {INI_PATH.name}, got {len(ini_keys)}")

        entries = parse_kparam_descs(SCHEMA_C_PATH)
        self.assertEqual(len(entries), 32, f"Expected 32 entries in kParamDescs, got {len(entries)}")

        schema_keys = [e["ini_key"] for e in entries]
        self.assertEqual(len(set(schema_keys)), 32, "Duplicate ini_key in kParamDescs")
        self.assertEqual(
            set(ini_keys),
            set(schema_keys),
            f"Key mismatch between S2CoopPlus.ini and kParamDescs: "
            f"missing_in_schema={sorted(set(ini_keys) - set(schema_keys))}, "
            f"extra_in_schema={sorted(set(schema_keys) - set(ini_keys))}",
        )

        cat_counts = {}
        schema_fields = []
        for e in entries:
            key = e["ini_key"]
            self.assertEqual(
                ini_sections.get(key),
                e["section"],
                f"Section mismatch for {key}: INI={ini_sections.get(key)!r} vs schema={e['section']!r}",
            )
            cat_counts[e["category"]] = cat_counts.get(e["category"], 0) + 1
            schema_fields.append(e["field"])

        self.assertEqual(cat_counts.get("S2CP_CFG_CAT_NETCODE"), 17, "Expected 17 Netcode parameters")
        self.assertEqual(cat_counts.get("S2CP_CFG_CAT_GAMEPLAY"), 14, "Expected 14 Gameplay parameters")
        self.assertEqual(cat_counts.get("S2CP_CFG_CAT_DIAGNOSTICS"), 1, "Expected 1 Diagnostics parameter")

        struct_fields = parse_c_struct_fields(CONFIG_H_PATH)
        self.assertEqual(len(struct_fields), 32, f"Expected 32 fields in s2cp_config_t, got {len(struct_fields)}")
        self.assertEqual(
            set(struct_fields),
            set(schema_fields),
            f"s2cp_config_t fields mismatch kParamDescs offsetof fields: "
            f"{sorted(set(struct_fields) ^ set(schema_fields))}",
        )

    def test_ru_en_localization_coverage_and_purity(self):
        schema_text = SCHEMA_C_PATH.read_text(encoding="utf-8")
        entries = parse_kparam_descs(SCHEMA_C_PATH)
        self.assertEqual(len(entries), 32)

        errors = []

        def check_pair(label: str, en: str, ru: str):
            if not en.strip():
                errors.append(f"{label}[EN] is empty")
            if not ru.strip():
                errors.append(f"{label}[RU] is empty")
            if CYRILLIC_RE.search(en):
                errors.append(f"{label}[EN] contains Cyrillic: {en!r}")
            if not CYRILLIC_RE.search(ru):
                errors.append(f"{label}[RU] missing Cyrillic: {ru!r}")
            for pname, pat in BANNED_AND_STALE_PATTERNS:
                for lang, val in (("EN", en), ("RU", ru)):
                    m = pat.search(val)
                    if m:
                        errors.append(f"{label}[{lang}] banned/stale match ({pname}): {m.group(0)!r} in {val!r}")

        for e in entries:
            key = e["ini_key"]
            check_pair(f"{key}.label", e["label_en"], e["label_ru"])
            check_pair(f"{key}.desc", e["desc_en"], e["desc_ru"])

        # Category names in s2cp_config_category_name()
        cat_fn_m = re.search(
            r"s2cp_config_category_name\s*\([^)]*\)\s*\{(.*?)\n\}",
            schema_text,
            re.DOTALL,
        )
        self.assertIsNotNone(cat_fn_m, "Could not locate s2cp_config_category_name in config_schema.c")
        cat_pairs = re.findall(r'return\s+ru\s*\?\s*"([^"]+)"\s*:\s*"([^"]+)"\s*;', cat_fn_m.group(1))
        self.assertEqual(len(cat_pairs), 3, f"Expected 3 localized categories, found {len(cat_pairs)}")
        for idx, (ru, en) in enumerate(cat_pairs):
            check_pair(f"category[{idx}]", en, ru)

        # Enum/bool display labels in s2cp_config_format_param_display()
        disp_fn_m = re.search(
            r"s2cp_config_format_param_display\s*\([^)]*\)\s*\{(.*?)\n\}",
            schema_text,
            re.DOTALL,
        )
        self.assertIsNotNone(disp_fn_m, "Could not locate s2cp_config_format_param_display in config_schema.c")
        disp_body = disp_fn_m.group(1)
        disp_pairs = re.findall(r'ru\s*\?\s*"([^"]+)"\s*:\s*"([^"]+)"', disp_body)
        nested_pairs = re.findall(
            r'ru\s*\?\s*\([^?]+\?\s*"([^"]+)"\s*:\s*"([^"]+)"\s*\)\s*:\s*\([^?]+\?\s*"([^"]+)"\s*:\s*"([^"]+)"\s*\)',
            disp_body,
        )
        for ru1, ru2, en1, en2 in nested_pairs:
            disp_pairs.append((ru1, en1))
            disp_pairs.append((ru2, en2))
        self.assertEqual(len(disp_pairs), 8, f"Expected 8 localized display strings (bool/banner/LogLevel), found {len(disp_pairs)}")
        for idx, (ru, en) in enumerate(disp_pairs):
            check_pair(f"display[{idx}]", en, ru)

        self.assertEqual(errors, [], "Localization coverage/purity violations:\n" + "\n".join(errors))

    def test_windows_scripts_strictly_7bit_ascii_and_bat_crlf(self):
        ps1_files = []
        bat_files = []

        for path in sorted(REPO_ROOT.rglob("*")):
            if not path.is_file():
                continue
            if any(part in SKIP_DIRS for part in path.parts):
                continue
            suf = path.suffix.lower()
            if suf == ".ps1":
                ps1_files.append(path)
            elif suf == ".bat":
                bat_files.append(path)

        self.assertGreater(len(ps1_files), 0, "Expected at least one .ps1 script in repo")
        self.assertGreater(len(bat_files), 0, "Expected at least one .bat script in repo")

        violations = []
        for path in ps1_files + bat_files:
            rel = path.relative_to(REPO_ROOT)
            raw = path.read_bytes()
            for offset, byte in enumerate(raw):
                if byte >= 0x80:
                    violations.append(f"{rel}: non-ASCII byte 0x{byte:02X} at offset {offset}")
                    break

        for path in bat_files:
            rel = path.relative_to(REPO_ROOT)
            raw = path.read_bytes()
            for idx, b in enumerate(raw):
                if b == ord("\n") and (idx == 0 or raw[idx - 1] != ord("\r")):
                    violations.append(f"{rel}: bare LF (missing CR) at byte offset {idx}")
                    break
                if b == ord("\r") and (idx + 1 >= len(raw) or raw[idx + 1] != ord("\n")):
                    violations.append(f"{rel}: bare CR (missing LF) at byte offset {idx}")
                    break

        self.assertEqual(violations, [], "Windows script encoding/CRLF violations:\n" + "\n".join(violations))

    def test_documentation_integrity_and_f8_editor(self):
        readme_en = README_EN_PATH.read_text(encoding="utf-8")
        readme_ru = README_RU_PATH.read_text(encoding="utf-8")
        install_txt = INSTALL_WIN_TXT_PATH.read_text(encoding="utf-8")

        # Developers sections preserved intact
        self.assertRegex(readme_en, r"(?m)^## Developers\s*$")
        self.assertIn("[@Alsrit]", readme_en)
        self.assertIn("Antigravity", readme_en)

        self.assertRegex(readme_ru, r"(?m)^## Разработчики\s*$")
        self.assertIn("[@Alsrit]", readme_ru)
        self.assertIn("Antigravity", readme_ru)

        # [F8] in-game configuration editor documented across README.md, README.ru.md, INSTALL_WINDOWS.txt
        f8_re = re.compile(r"\bF8\b")
        for label, content in (
            ("README.md", readme_en),
            ("README.ru.md", readme_ru),
            ("packaging/windows/INSTALL_WINDOWS.txt", install_txt),
        ):
            self.assertRegex(
                content,
                f8_re,
                f"{label} must document the [F8] in-game configuration editor",
            )

    def test_config_ui_input_cursor_and_s2_theme_invariants(self):
        self.assertTrue(CONFIG_UI_C_PATH.is_file(), f"Missing {CONFIG_UI_C_PATH}")
        raw_src = CONFIG_UI_C_PATH.read_text(encoding="utf-8")
        code = strip_c_comments(raw_src)

        forbidden_tokens = (
            "get_mousePosition",
            "get_mouseScrollDelta",
            "GetMouseButtonDown",
            "GetMouseButton",
            "InputLegacyModule",
            "DeactivateInput",
            "set_timeScale",
        )
        for tok in forbidden_tokens:
            self.assertNotIn(tok, code, f"config_ui.c must not use forbidden token {tok!r}")

        legacy_cyan_patterns = (
            r"0\.140?f\s*,\s*0\.480?f\s*,\s*0\.560?f",
            r"0\.220?f\s*,\s*0\.660?f\s*,\s*0\.720?f",
            r"0\.450?f\s*,\s*0\.860?f\s*,\s*0\.920?f",
        )
        for pat in legacy_cyan_patterns:
            self.assertNotRegex(code, re.compile(pat), f"config_ui.c still contains legacy cyan/blue literal /{pat}/")

        required_tokens = (
            # New UnityEngine.InputSystem mouse & pointer APIs
            "Unity.InputSystem.dll",
            "UnityEngine.InputSystem",
            '"Mouse"',
            '"Pointer"',
            "InputControlExtensions",
            "ReadValueAsObject",
            "get_leftButton",
            "get_scroll",
            "get_position",
            "get_press",
            "get_wasPressedThisFrame",
            "get_isPressed",
            # Cursor unlock/restore & non-pausing input isolation
            '"Cursor"',
            "get_visible",
            "set_visible",
            "get_lockState",
            "set_lockState",
            "get_IsAnyMenuActive",
            "set_sendNavigationEvents",
            "CloseFromInput",
            "PauseMenu.CloseFromInput",
            "IngameMenuControllerBase.CloseFromInput",
            "BasePlayerController",
            "RegisterChatSource",
            "UnregisterChatSource",
            "ResetInput",
            "gchandle_new",
            "gchandle_get_target",
            "gchandle_free",
            # Synthetik 2 theme & Cyrillic font integration
            "InterfaceThemeManager",
            "InterfaceManager",
            "get_Instance",
            "get_currentTheme",
            "GetColorForPaletteStyle",
            "NEW_2_NormalText - PCTL",
            "HasCharacter",
        )
        for tok in required_tokens:
            self.assertIn(tok, code, f"config_ui.c missing required invariant token {tok!r}")

        install_body = extract_c_function_body(
            code, r"\bbool\s+s2cp_config_ui_install\s*\(\s*void\s*\)\s*\{"
        )
        self.assertNotIn(
            "resolve_native_theme_and_assets(",
            install_body,
            "s2cp_config_ui_install() must not call resolve_native_theme_and_assets() on background init thread",
        )

        mm_body = extract_c_function_body(
            code, r"\bstatic\s+bool\s+is_main_menu_or_lobby\s*\(\s*void\s*\)\s*\{"
        )
        self.assertIn(
            "is_managed_obj_alive(camp)",
            mm_body,
            "is_main_menu_or_lobby() must check Campaign via is_managed_obj_alive(camp)",
        )
        self.assertNotIn(
            "is_unity_alive(camp)",
            mm_body,
            "is_main_menu_or_lobby() must not call is_unity_alive(camp) on System.Object Campaign",
        )

    def test_session_sync_readonly_and_run_lock_structural_invariants(self):
        # 1. config_ui.c session-mode, editability, preservation, live-transition, and pure-Cyrillic labels
        ui_code = strip_c_comments(CONFIG_UI_C_PATH.read_text(encoding="utf-8"))
        for tok in (
            "s2cp_net_get_session_mode",
            "s2cp_config_is_param_editable",
            "s2cp_config_save_local_preserving_host",
            "s2cp_net_broadcast_host_config",
            "s2cp_net_get_local_config",
            "s2cp_net_set_local_config",
            "s2cp_net_get_remote_host_config",
            "s2cp_config_editable_equals",
            "cancel_text_edit",
            "dragging_slider_row",
        ):
            self.assertIn(tok, ui_code, f"config_ui.c missing required v1.6.0 contract token {tok!r}")

        # Verify pure Cyrillic read-only / run-lock labels (no Latin chars inside RU strings)
        ru_lock_labels = (
            "[НАСТРОЙКИ ХОСТА: ЧТЕНИЕ]",
            "[ОЖИДАНИЕ ХОСТА]",
            "[БЛОКИРОВКА В ЗАБЕГЕ]",
            "[СИНХР. ХОСТА]",
            "Заблокировано: настройка управляется хостом (только чтение).",
            "Заблокировано: игровые правила нельзя менять во время активного забега.",
        )
        for lbl in ru_lock_labels:
            self.assertIn(f'"{lbl}"', ui_code, f"config_ui.c missing pure Cyrillic lock label {lbl!r}")
            self.assertIsNone(re.search(r"[A-Za-z]", lbl), f"RU lock label contains Latin: {lbl!r}")
        # Also verify [HOST]/[LOCKED] & escaped Cyrillic [ХОСТ]/[БЛОК] pairs exist
        self.assertIn('"[HOST]"', ui_code)
        self.assertIn('"[LOCKED]"', ui_code)
        self.assertIn('"[\\xD0\\xA5\\xD0\\x9E\\xD0\\xA1\\xD0\\xA2]"', ui_code)
        self.assertIn('"[\\xD0\\x91\\xD0\\x9B\\xD0\\x9E\\xD0\\x9A]"', ui_code)

        # Verify sync_session_and_remote_config cancels active edit & slider drag on mode lock
        sync_body = extract_c_function_body(
            ui_code, r"\bstatic\s+void\s+sync_session_and_remote_config\s*\(\s*bool\s+on_open\s*\)\s*\{"
        )
        self.assertIn("s2cp_config_is_param_editable", sync_body)
        self.assertIn("cancel_text_edit()", sync_body)
        self.assertIn("dragging_slider_row = -1", sync_body)

        # 2. net_hooks.c Steamworks dynamic resolution, S2SteamManager guard, config isolation, lobby-leave guard
        net_code = strip_c_comments(NET_HOOKS_C_PATH.read_text(encoding="utf-8"))
        for tok in (
            'GetModuleHandleW(L"steam_api64.dll")',
            "GetProcAddress(hsteam,",
            "S2SteamManager",
            "currentSteamLobby",
            "g_local_cfg",
            "g_remote_host_cfg",
            "s2cp_net_get_session_mode",
            "s2cp_net_get_local_config",
            "s2cp_net_set_local_config",
            "s2cp_net_broadcast_host_config",
            "s2cp_net_get_remote_host_config",
            "s2cp_net_clear_remote_host_config",
            '"OpenSinglePlayerLobby", 2',
            '"get_IsSingleplayer"',
            'g_cls_s2_steam_mgr, "Update", 0',
            '"S2SteamManager.Update"',
        ):
            self.assertIn(tok, net_code, f"net_hooks.c missing required token {tok!r}")

        self.assertNotIn('"OpenSinglePlayerLobby", 0', net_code,
                         'net_hooks.c must not resolve OpenSinglePlayerLobby with 0 args')
        self.assertNotIn('"get_IsSinglePlayer"', net_code,
                         'net_hooks.c must not use uppercase-P "get_IsSinglePlayer"')

        steam_lobby_fn = extract_c_function_body(
            net_code, r"\bstatic\s+uint64_t\s+get_current_steam_lobby_id\s*\(\s*void\s*\)\s*\{"
        )
        self.assertRegex(
            steam_lobby_fn,
            r"object_get_class\s*\(\s*plat_mgr\s*\)\s*!=\s*g_cls_s2_steam_mgr",
            "get_current_steam_lobby_id() must strictly guard plat_mgr class == g_cls_s2_steam_mgr before reading currentSteamLobby",
        )

        clear_fn = extract_c_function_body(
            net_code, r"\bstatic\s+void\s+clear_remote_host_config_if_safe_outside_run\s*\([^)]*\)\s*\{"
        )
        self.assertIn("s2cp_gameplay_is_in_active_run()", clear_fn)
        self.assertIn("S2CP_RECON_IDLE", clear_fn)

        removed_fn = extract_c_function_body(
            net_code, r"\bstatic\s+void\s+hk_lobby_removed\s*\([^)]*\)\s*\{"
        )
        self.assertIn(
            "clear_remote_host_config_if_safe_outside_run(",
            removed_fn,
            "hk_lobby_removed must guard remote config cleanup behind clear_remote_host_config_if_safe_outside_run()",
        )

        # 3. gameplay_hooks.c s2cp_gameplay_is_in_active_run checks Campaign / IsMainMenuCampaign / IsEnded
        gp_code = strip_c_comments(GAMEPLAY_HOOKS_C_PATH.read_text(encoding="utf-8"))
        in_run_fn = extract_c_function_body(
            gp_code, r"\bbool\s+s2cp_gameplay_is_in_active_run\s*\(\s*void\s*\)\s*\{"
        )
        for tok in ("g_mi_fw_get_campaign", "g_mi_camp_is_mainmenu", "g_mi_camp_is_ended"):
            self.assertIn(tok, in_run_fn, f"s2cp_gameplay_is_in_active_run() missing {tok!r}")

        # 4. S2CoopPlus.ini MUST NOT be hashed into g_mod_hash or g_depot_hash
        bridge_code = strip_c_comments(IL2CPP_BRIDGE_C_PATH.read_text(encoding="utf-8"))
        self.assertRegex(bridge_code, r"uint32_t\s+g_mod_hash\s*=\s*0x53324350u")
        self.assertNotIn("S2CoopPlus.ini", bridge_code)

        ed_code = strip_c_comments(EVENT_DIRECTOR_C_PATH.read_text(encoding="utf-8"))
        depot_hash_fn = extract_c_function_body(
            ed_code, r"\bbool\s+s2cp_compute_depot_tree_hash\s*\([^)]*\)\s*\{"
        )
        self.assertNotIn("S2CoopPlus.ini", depot_hash_fn)
        self.assertNotIn("S2CoopPlus.ini", ed_code)


if __name__ == "__main__":
    unittest.main(verbosity=2)
