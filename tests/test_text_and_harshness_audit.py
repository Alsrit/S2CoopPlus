#!/usr/bin/env python3
"""Text authenticity, harshness, and 4-way + Steam SHA-256 parity audit for S2CoopPlus v1.2."""

import hashlib
import json
import os
import re
import tarfile
import unittest
import zipfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEPOT_ROOT = REPO_ROOT / "depot" / "777001_1001"
CONF_DIR = DEPOT_ROOT / "Configurations"
LOC_DIR = CONF_DIR / "LocalizationTerm"
ACTION_DIR = CONF_DIR / "Action"
EVENTS_SPEC_PATH = DEPOT_ROOT / "S2CoopPlus_events.json"
MODIFIERS_SPEC_PATH = DEPOT_ROOT / "modifiers_spec.json"
EVENT_DIRECTOR_C = REPO_ROOT / "src" / "common" / "event_director.c"
WIN64_ZIP = REPO_ROOT / "dist" / "S2CoopPlus-Win64.zip"
LINUX_TAR = REPO_ROOT / "dist" / "S2CoopPlus-Linux.tar.gz"
BUILD_WIN64_DIR = REPO_ROOT / "build" / "win64"

GAME_DIR = Path(
    os.environ.get(
        "SYNTHETIK2_GAME_DIR",
        "/home/vaniab/Games/SteamLibrary/steamapps/common/SYNTHETIK 2",
    )
)
APPDATA_DIR = Path(
    os.environ.get(
        "SYNTHETIK2_APPDATA_DIR",
        "/home/vaniab/Games/SteamLibrary/steamapps/compatdata/1471410/pfx/drive_c/users/steamuser/AppData/LocalLow/FlowFire/Synthetik2",
    )
)

SHIPPED_DOCS_AND_CONFIG = [
    REPO_ROOT / "assets" / "S2CoopPlus.ini",
    REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt",
    REPO_ROOT / "docs" / "NETCODE_FIX_EXPLANATION.md",
    REPO_ROOT / "README.md",
]

PUBLIC_DOCS = [
    REPO_ROOT / "README.md",
    REPO_ROOT / "docs" / "NETCODE_FIX_EXPLANATION.md",
    REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt",
]

# Stale pre-overhaul event names and banned jargon across ALL player text and shipped docs/config.
STALE_AND_JARGON_PATTERNS = [
    ("stale event identifier", re.compile(
        r"\b(?:EVT_)?(?:AMMO_SURGE|BOUNTY_SQUAD|ORBITAL_BARRAGE|VOLATILE_RELOAD|"
        r"COOP_TETHER_OVERDRIVE|LAST_STAND_ADRENALINE|SUPPLY_PINATA|EMP_BLACKOUT)\b",
        re.IGNORECASE,
    )),
    ("stale event EN title", re.compile(
        r"\b(?:Ammo Surge|Bounty Squad|Orbital Barrage|Volatile Reload|"
        r"Co-op Tether Overdrive|Last Stand Adrenaline|Supply Pinata|EMP Blackout)\b",
        re.IGNORECASE,
    )),
    ("stale event RU title", re.compile(
        r"(?:ИМПУЛЬС БОЕЗАПАСА|ОТРЯД ЗА ГОЛОВАМИ|ОРБИТАЛЬНЫЙ ЗАЛП|ВЗРЫВНАЯ ПЕРЕЗАРЯДКА|"
        r"СИНХРО-ФОРСАЖ ОТРЯДА|АДРЕНАЛИН ПОСЛЕДНЕГО ШАНСА|ТРОФЕЙНЫЙ СБРОС|ЭМИ-БЛЭКАУТ)",
        re.IGNORECASE,
    )),
    ("stale/scrap/unauthentic term", re.compile(
        r"(?:пиньят|pinata|овердрайв|экстренн\w*\s+хил|экстренн\w*\s+лечени|"
        r"металлолом|экономик\w*\s+лома|scrap\s+economy|\bscrap\b|\bsalvage\b|"
        r"\bлом(?:а|у|ом|е|ов)?\b|процедурн|procedural|(?<![а-яёa-z0-9_])оз(?![а-яёa-z0-9_]))",
        re.IGNORECASE,
    )),
    ("awkward calque or typo", re.compile(
        r"(?:времени\s+восстановления\s+действий|к\s+шансу\s+находок|"
        r"на\s+15%\s+и\s+двигаются|Больше\s+урона\s+для\s+всех|"
        r"Берегитесь\s+прицела|тормозит\s+модули|задержке\s+щита|в\s+обе\s+стороны|"
        r"\+20%\s+к\s+перезарядке\s+модулей|\+30%\s+к\s+перезарядке(?:\s*[.,]|\s*$)|"
        r"задержке\s+восстановления\s+щита|\bподборк[а-яё]*\b|\bвыравнивал[а-яё]*\b|"
        r"Усиленные\s+щиты\s+у\s+отряда\s+и\s+врагов\.\s*Выше\s+урон\s+по\s+щитам\.|"
        r"\+20%\s+к\s+бронебойности|\+20%\s+Armor\s+Penetration)",
        re.IGNORECASE,
    )),
]

# Additional meta/AI/style bans strictly enforced on player-visible depot & HUD strings.
PLAYER_VISIBLE_EXTRA_BANS = [
    ("AI/LLM meta phrasing", re.compile(
        r"(?:\bии\b|без\s+ии|не-ии|\bai\b|\bllm\b|non[- ]ai|zero[- ]ai)",
        re.IGNORECASE,
    )),
    ("meta/technical/mod phrasing", re.compile(
        r"(?:детерминирован|deterministic|\bмод(?:а|ы|ов|е|у|ом)?\b|\bmod\b|modded|"
        r"кооп-связка|arena twist|non-stop)",
        re.IGNORECASE,
    )),
    ("forbidden punctuation (em-dash, exclamation, or semicolon)", re.compile(r"[—!;]")),
]

# Non-public phrasing forbidden in README / docs / INSTALL_WINDOWS.txt.
NON_PUBLIC_DOC_RE = re.compile(
    r"(?:для\s+друзей|реальной\s+установк\w*|на\s+этом\s+ПК)",
    re.IGNORECASE,
)

# Stat IDs where a positive value is an explicit debuff/penalty on the player.
PENALTY_STAT_IDS = {
    293297814,   # Damage Taken
    53888177,    # Jamming Chance
    1791078258,  # Recoil
    1979355776,  # Shield Regeneration Delay
    938648861,   # Ammo Cost Per Shot
    1203162236,  # Body Recoil Multiplier
    2096360318,  # Deviation
    1519688528,  # Heat
    514679531,   # Burst-fire Delay
}

# Leftover/broken/scrap/excluded/zero-drop Depot 0_0 asset IDs banned from all mod configs.
FORBIDDEN_0_0_ASSET_IDS = {
    1379996335: "leftover healing VFX (0_0_1379996335)",
    1468714716: "positive status TypeDescription (0_0_1468714716)",
    408631279: "snd_feedback_Use_ammoRegeneration (0_0_408631279)",
    1137296146: "forbidden Scrap currency (0_0_1137296146)",
    1900740015: "forbidden Data currency (0_0_1900740015)",
    500727718: "ExcludedFromGame unit (0_0_500727718)",
    720809256: "ExcludedFromGame config (0_0_720809256)",
    2124044515: "unused 0_0 stat (0_0_2124044515)",
    1361505035: "broken Player Down Attack Wave (0_0_1361505035)",
    1390471232: "broken Assassin Wave (0_0_1390471232)",
    394419098: "zero-dropping Taser Rotor Drone (0_0_394419098)",
    802395881: "zero-dropping Ball Defender (0_0_802395881)",
}


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def collect_0_0_asset_ids(obj) -> list:
    ids = []
    if isinstance(obj, dict):
        if "_idInDepot" in obj and isinstance(obj.get("_idInDepot"), int):
            dep = obj.get("_depotID") or {}
            if dep.get("CreatorID", 0) == 0 and dep.get("ID", 0) == 0:
                ids.append(obj["_idInDepot"])
        for v in obj.values():
            ids.extend(collect_0_0_asset_ids(v))
    elif isinstance(obj, list):
        for v in obj:
            ids.extend(collect_0_0_asset_ids(v))
    return ids


def split_sentences(text: str) -> list:
    return [p for p in re.split(r"(?<!\bмакс)\.(?:\s+|$)", text.strip()) if p.strip()]


def count_sentences(text: str) -> int:
    return len(split_sentences(text))


def extract_c_builtin_events() -> dict:
    """Parse kBuiltins[12] from src/common/event_director.c."""
    src = EVENT_DIRECTOR_C.read_text(encoding="utf-8")
    m = re.search(
        r"static\s+const\s+struct\s+builtin_def\s+kBuiltins\[12\]\s*=\s*\{(.*?)\n\s*\};",
        src,
        re.DOTALL,
    )
    if not m:
        raise AssertionError("Could not locate kBuiltins[12] in src/common/event_director.c")
    body = m.group(1)

    entries = {}
    for block in re.findall(r"\{([^{}]+)\}", body):
        strings = re.findall(r'"((?:[^"\\]|\\.)*)"', block)
        if len(strings) < 5:
            continue
        code_name, title_en, desc_en, title_ru, desc_ru = strings[:5]
        sub_m = re.search(r",\s*(\d+)u\s*,", block)
        if not sub_m:
            continue
        sub_id = int(sub_m.group(1))
        evt_id = sub_id - 100
        entries[evt_id] = {
            "code_name": code_name,
            "depot_action_subid": sub_id,
            "title_en": title_en,
            "desc_en": desc_en,
            "title_ru": title_ru,
            "desc_ru": desc_ru,
        }
    return entries


def collect_action_results(action_data: dict) -> list:
    results = []
    for path in action_data.get("Paths") or []:
        for res in path.get("Results") or []:
            if isinstance(res, dict):
                results.append(res)
    return results


class TestTextAndHarshnessAudit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = json.loads((CONF_DIR / "777001_1001.json").read_text(encoding="utf-8"))
        cls.events_spec = json.loads(EVENTS_SPEC_PATH.read_text(encoding="utf-8"))
        cls.modifiers_spec = json.loads(MODIFIERS_SPEC_PATH.read_text(encoding="utf-8"))
        cls.events = cls.events_spec["events"]
        cls.modifiers = cls.modifiers_spec["modifiers"]

        cls.locs = {}
        for p in sorted(LOC_DIR.glob("777001_1001_*.json")):
            data = json.loads(p.read_text(encoding="utf-8"))
            lid = data["ResourceID"]["_idInDepot"]
            cls.locs[lid] = data

        cls.title_loc_ids = set()
        cls.desc_loc_ids = set()
        for folder in (
            "DifficultyModifierConfig",
            "Action",
            "HeadhuntWaveEvent",
            "Compendium",
            "CategoryConfig",
        ):
            for p in sorted((CONF_DIR / folder).glob("*.json")):
                data = json.loads(p.read_text(encoding="utf-8"))
                n = data.get("Name")
                if isinstance(n, dict) and (n.get("_depotID") or {}).get("CreatorID") == 777001:
                    cls.title_loc_ids.add(n["_idInDepot"])
                for dkey in ("Description", "SecondayDescription"):
                    d = data.get(dkey)
                    if isinstance(d, dict) and (d.get("_depotID") or {}).get("CreatorID") == 777001:
                        cls.desc_loc_ids.add(d["_idInDepot"])

        for ev in cls.events:
            cls.title_loc_ids.add(ev["loc_title_subid"])
            cls.desc_loc_ids.add(ev["loc_desc_subid"])

        # HUD banners for Mimic Ambush & Buff Cache
        cls.title_loc_ids.update({830, 832})
        cls.desc_loc_ids.update({831, 833})

        cls.c_builtins = extract_c_builtin_events()
        assert len(cls.c_builtins) == 12, f"Expected 12 kBuiltins entries in event_director.c, got {len(cls.c_builtins)}"

    def _scan_text(self, label: str, text: str, include_player_extra: bool) -> list:
        hits = []
        for pname, pat in STALE_AND_JARGON_PATTERNS:
            for m in pat.finditer(text):
                hits.append(f"{label}: {pname}: {m.group(0)!r} in {text!r}")
        if include_player_extra:
            for pname, pat in PLAYER_VISIBLE_EXTRA_BANS:
                for m in pat.finditer(text):
                    hits.append(f"{label}: {pname}: {m.group(0)!r} in {text!r}")
        return hits

    def test_banned_terms_and_style_scan(self):
        violations = []

        # 1. Depot manifest Description
        manifest_desc = self.manifest.get("Description", "")
        violations.extend(self._scan_text("manifest.Description", manifest_desc, True))

        # 2. All depot LocalizationTerms EN + RU
        for lid, data in sorted(self.locs.items()):
            lv = data["LanguagesValues"]
            violations.extend(self._scan_text(f"loc_{lid}[EN]", lv[0] or "", True))
            violations.extend(self._scan_text(f"loc_{lid}[RU]", lv[3] or "", True))

        # 3. All 30 events in S2CoopPlus_events.json (and verify 25 modifiers loaded)
        self.assertEqual(len(self.events), 30, f"Expected 30 events, got {len(self.events)}")
        self.assertEqual(len(self.modifiers), 26, f"Expected 26 modifiers, got {len(self.modifiers)}")
        chest_loc_ids = list(range(827, 840)) + list(range(912, 938))
        for lid in list((817, 818, 819, 821, 822, 823, 824, 825, 826)) + chest_loc_ids:
            self.assertIn(lid, self.locs, f"Missing expected LocalizationTerm {lid}")
        for ev in self.events:
            for field in ("title_en", "desc_en", "title_ru", "desc_ru"):
                violations.extend(self._scan_text(f"events[{ev['id']}].{field}", ev[field], True))

        # 4. Built-in 12 fallback entries in event_director.c
        for eid, e in sorted(self.c_builtins.items()):
            for field in ("title_en", "desc_en", "title_ru", "desc_ru"):
                violations.extend(self._scan_text(f"kBuiltins[{eid}].{field}", e[field], True))

        # 5. Shipped docs & config
        for doc_path in SHIPPED_DOCS_AND_CONFIG:
            self.assertTrue(doc_path.is_file(), f"Missing shipped doc/config: {doc_path}")
            content = doc_path.read_text(encoding="utf-8")
            rel = doc_path.relative_to(REPO_ROOT)
            for idx, line in enumerate(content.splitlines(), start=1):
                violations.extend(self._scan_text(f"{rel}:{idx}", line, False))
                if "1137296146" in line:
                    violations.append(f"{rel}:{idx}: forbidden Scrap ID 1137296146")
                if "1900740015" in line:
                    violations.append(f"{rel}:{idx}: forbidden Data ID 1900740015")

        # Neutral public tone check on README / docs / INSTALL_WINDOWS.txt
        for doc_path in PUBLIC_DOCS:
            content = doc_path.read_text(encoding="utf-8")
            rel = doc_path.relative_to(REPO_ROOT)
            for idx, line in enumerate(content.splitlines(), start=1):
                m = NON_PUBLIC_DOC_RE.search(line)
                if m:
                    violations.append(f"{rel}:{idx}: non-public phrasing {m.group(0)!r}")

        ini_txt = (REPO_ROOT / "assets" / "S2CoopPlus.ini").read_text(encoding="utf-8")
        self.assertNotRegex(ini_txt, re.compile(r"zero\s+AI|\bLLM\b", re.IGNORECASE))
        inst_txt = (REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt").read_text(encoding="utf-8")
        self.assertNotRegex(inst_txt, re.compile(r"детерминирован|без\s+ИИ", re.IGNORECASE))

        self.assertEqual(violations, [], "Text/style audit violations:\n" + "\n".join(violations))

    def test_ru_en_copy_quality_grammar_and_purity(self):
        errors = []
        dup_word_re = re.compile(r"\b([A-Za-zА-Яа-яЁё]{2,})\s+\1\b", re.IGNORECASE)
        space_punct_re = re.compile(r"\s+[.,:;]")

        for lid, data in sorted(self.locs.items()):
            lv = data["LanguagesValues"]
            en = lv[0] or ""
            ru = lv[3] or ""

            for lang, txt in (("EN", en), ("RU", ru)):
                if txt != txt.strip() or "  " in txt:
                    errors.append(f"loc_{lid}[{lang}] extra whitespace: {txt!r}")
                if space_punct_re.search(txt):
                    errors.append(f"loc_{lid}[{lang}] space before punctuation: {txt!r}")
                if dup_word_re.search(txt):
                    errors.append(f"loc_{lid}[{lang}] repeated consecutive word: {txt!r}")

            if re.search(r"[А-Яа-яЁё]", en):
                errors.append(f"loc_{lid}[EN] contains Cyrillic characters: {en!r}")
            if re.search(r"[A-Za-z]", ru):
                errors.append(f"loc_{lid}[RU] contains untranslated Latin characters: {ru!r}")

            if lid in self.title_loc_ids:
                if en.endswith("."):
                    errors.append(f"loc_{lid}[EN] title should not end with period: {en!r}")
                if ru.endswith("."):
                    errors.append(f"loc_{lid}[RU] title should not end with period: {ru!r}")
            elif lid in self.desc_loc_ids:
                if not en.endswith("."):
                    errors.append(f"loc_{lid}[EN] description must end with period: {en!r}")
                if not ru.endswith("."):
                    errors.append(f"loc_{lid}[RU] description must end with period: {ru!r}")
                for sent in split_sentences(ru):
                    s = sent.strip()
                    if s and not re.match(r"^(?:[А-ЯЁ+\-\[]|\d)", s):
                        errors.append(f"loc_{lid}[RU] sentence starts awkwardly: {s!r}")

        for ev in self.events:
            if re.search(r"[А-Яа-яЁё]", ev["title_en"]) or re.search(r"[А-Яа-яЁё]", ev["desc_en"]):
                errors.append(f"events[{ev['id']}] EN string contains Cyrillic")
            if re.search(r"[A-Za-z]", ev["title_ru"]) or re.search(r"[A-Za-z]", ev["desc_ru"]):
                errors.append(f"events[{ev['id']}] RU string contains untranslated Latin")

        loc_315_ru = (self.locs[315]["LanguagesValues"][3] or "").strip()
        if loc_315_ru != "Усиленные щиты у отряда и врагов. У врагов выше урон по щитам.":
            errors.append(f"loc_315[RU] unexpected wording: {loc_315_ru!r}")

        for lid in (317, 362):
            en = (self.locs[lid]["LanguagesValues"][0] or "").strip()
            ru = (self.locs[lid]["LanguagesValues"][3] or "").strip()
            if "+20 Armor Penetration" not in en:
                errors.append(f"loc_{lid}[EN] must use flat '+20 Armor Penetration': {en!r}")
            if "+20 к бронебойности" not in ru:
                errors.append(f"loc_{lid}[RU] must use flat '+20 к бронебойности': {ru!r}")

        self.assertEqual(errors, [], "RU/EN copy quality violations:\n" + "\n".join(errors))

    def test_no_badge_duplication_in_modifiers(self):
        pct_re = re.compile(r"(?<!\d)\+?(?:15|20|25|30|35|40)%")
        diff_xp_re = re.compile(r"(?:difficulty|experience|\bxp\b|сложност|опыт)", re.IGNORECASE)
        curr_re = re.compile(r"(?:currency|валют|credit|кредит)", re.IGNORECASE)

        violations = []
        for mod in self.modifiers:
            mid = mod["id"]
            secdesc_lid = mod["secdesc_loc_id"]
            for lid in (mod["name_loc_id"], mod["desc_loc_id"], secdesc_lid):
                lv = self.locs[lid]["LanguagesValues"]
                for lang, txt in (("EN", lv[0] or ""), ("RU", lv[3] or "")):
                    for sent in split_sentences(txt):
                        has_badge_pct = bool(pct_re.search(sent))
                        has_diff_xp = bool(diff_xp_re.search(sent))
                        has_curr = bool(curr_re.search(sent))

                        if has_badge_pct and has_diff_xp:
                            violations.append(
                                f"mod_{mid} loc_{lid}[{lang}] pairs badge % with Difficulty/XP: {sent!r}"
                            )
                        if has_diff_xp and has_curr:
                            violations.append(
                                f"mod_{mid} loc_{lid}[{lang}] combines Difficulty/XP with Currency: {sent!r}"
                            )
                        if lid == secdesc_lid and has_badge_pct and has_curr:
                            violations.append(
                                f"mod_{mid} loc_{lid}[{lang}] SecondayDescription repeats % + Currency: {sent!r}"
                            )
                        if mid == 204 and re.search(r"\+?15%", sent) and has_curr:
                            violations.append(
                                f"mod_{mid} loc_{lid}[{lang}] repeats +15% badge with Currency: {sent!r}"
                            )
                        if mid == 257 and has_curr:
                            if re.search(r"\+35%", sent) or (
                                has_badge_pct and not re.search(r"(?<!\d)-35%", sent)
                            ):
                                violations.append(
                                    f"mod_{mid} loc_{lid}[{lang}] pairs positive/badge % with Currency: {sent!r}"
                                )
                        if mid not in (204, 257) and has_badge_pct and has_curr:
                            violations.append(
                                f"mod_{mid} loc_{lid}[{lang}] pairs badge % with Currency: {sent!r}"
                            )

        self.assertEqual(violations, [], "Badge duplication violations:\n" + "\n".join(violations))

    def test_modifier_exact_percentages_and_action_sync(self):
        """Every custom modifier (201..206, 251..270) and Action loc term (341..364, 681..714, 785..816) states exact numbers."""
        self.assertEqual(len(self.modifiers), 26)

        # Action loc IDs mapped by modifier ID (covering 201..206 and 251..268; 269/270 have no Action JSONs)
        mod_action_locs = {
            201: ([342], [344]),
            202: ([346], [348]),
            203: ([350], [352]),
            204: ([354], [356]),
            205: ([358], [360]),
            206: ([362], [364]),
        }
        for mod in self.modifiers:
            mid = mod["id"]
            if mid >= 251:
                p_locs = [a["desc_loc_id"] for a in mod.get("player_actions", [])]
                h_locs = [a["desc_loc_id"] for a in mod.get("hostile_actions", [])]
                mod_action_locs[mid] = (p_locs, h_locs)

        expected_tokens = {
            201: {
                "desc": ["12%", "15%", "35%", "30%", "20%"],
                "player": ["12%", "15%", "35%"],
                "hostile": ["30%", "20%", "15%"],
            },
            202: {
                "desc": ["15%", "35%", "45%", "25%"],
                "player": ["15%", "35%"],
                "hostile": ["45%", "25%"],
            },
            203: {
                "desc": ["100%", "8%", "10%", "15%", "35%", "30%"],
                "player": ["8%", "10%", "15%"],
                "hostile": ["35%", "30%"],
            },
            204: {
                "desc": ["35%", "25%", "10%", "15%"],
                "player": ["35%", "25%", "10%", "15%"],
                "hostile": ["35%", "25%"],
            },
            205: {
                "desc": ["12%", "10%", "20%", "40%", "35%"],
                "player": ["12%", "10%", "20%"],
                "hostile": ["40%", "35%", "20%"],
            },
            206: {
                "desc": ["45%", "40%", "5%", "+20", "10%"],
                "player": ["+20", "10%"],
                "hostile": ["45%", "40%", "5%"],
            },
            251: {
                "desc": ["+45%", "-25%", "2", "35%", "+15%", "+8%", "30%", "6"],
                "player": ["+45%", "-25%", "2", "35%", "+15%", "+8%", "30%", "6"],
            },
            252: {
                "desc": ["+45%", "-30%", "60%", "+15%", "+12%", "9%", "6", "160"],
                "player": ["+45%", "-30%", "60%", "+15%", "+12%", "9%", "6", "160"],
            },
            253: {
                "desc": ["+300%", "+40%", "+60%", "+10%", "+10", "+25%", "+20%"],
                "player": ["+300%", "+40%", "+60%", "+10%", "+10"],
                "hostile": ["+60%", "+25%", "+20%"],
            },
            254: {
                "desc": ["+45%", "+65%", "-12%", "+8%", "+15%", "+35%", "+25%"],
                "player": ["+45%", "+65%", "12%", "+8%", "+15%"],
                "hostile": ["+35%", "+25%"],
            },
            255: {
                "desc": ["+25%", "+20%", "60%", "+35%", "5%", "25%"],
                "player": ["5%", "25%"],
                "hostile": ["+25%", "+20%", "60%", "+35%"],
            },
            256: {
                "desc": ["14", "10", "+10%", "+8%", "+35%", "-35%", "+25%"],
                "player": ["14", "10", "+10%", "+8%", "+35%", "-35%"],
                "hostile": ["+35%", "+25%"],
            },
            257: {
                "desc": ["-35%", "+8", "45", "+30%", "+30", "+25%"],
                "player": ["-35%", "+8", "45"],
                "hostile": ["+30%", "+30", "+25%"],
            },
            258: {
                "desc": ["-65%", "-60%", "10%", "3.5%", "+8%", "+12%", "+10%", "+65%", "+35%", "+25%", "+20%"],
                "player": ["-65%", "-60%", "10%", "3.5%", "8%", "+6%", "+5%", "+12%", "+10%"],
                "hostile": ["+65%", "+35%", "+25%", "+20%"],
            },
            259: {
                "desc": ["100%", "-60%", "+12%", "+10", "+8%", "+35%", "+25%", "-20%"],
                "player": ["-100%", "-60%", "+12%", "+10", "+8%"],
                "hostile": ["+35%", "+25%", "-20%"],
            },
            260: {
                "desc": ["-35%", "-40%", "+12%", "+15%", "+40%", "+75%", "+50%"],
                "player": ["-35%", "-40%", "+12%", "+15%", "40%", "+75%", "+50%"],
            },
            261: {
                "desc": ["-45%", "-40%", "+1", "+10", "+35", "+35%", "+25%"],
                "player": ["-45%", "-40%", "+1", "+10"],
                "hostile": ["+35", "+35%", "+25%"],
            },
            262: {
                "desc": ["-30%", "+45%", "+15%", "+12%", "+10%", "+4%", "+35%", "+20%"],
                "player": ["-30%", "+45%", "+15%", "+12%", "+10%", "15%", "4%"],
                "hostile": ["+35%", "+30%", "+20%"],
            },
            263: {
                "desc": ["-25%", "+30%", "+20%", "+12%", "+8%", "+25%"],
                "player": ["-25%", "+30%", "+20%", "+12%", "+8%"],
                "hostile": ["+30%", "+25%", "+20%"],
            },
            264: {
                "desc": ["+45%", "+35%", "+12%", "+8%", "+30%", "+20%"],
                "player": ["+45%", "+35%", "+12%", "+8%"],
                "hostile": ["+35%", "+30%", "+20%"],
            },
            265: {
                "desc": ["-45%", "-35%", "50%", "+15%", "+12%", "+8%", "+25%"],
                "player": ["-45%", "-35%", "50%", "+15%", "+12%", "+8%"],
                "hostile": ["+35%", "+25%"],
            },
            266: {
                "desc": ["-45%", "-25%", "+30%", "+15%", "+12%", "+35%", "+20%"],
                "player": ["-45%", "-25%", "+30%", "+15%", "+12%"],
                "hostile": ["+35%", "+30", "+20%"],
            },
            267: {
                "desc": ["-30%", "+35%", "+12%", "+15%", "+40%"],
                "player": ["-30%", "+35%", "+12%", "+15%"],
                "hostile": ["+40%", "+30%", "+15%"],
            },
            268: {
                "desc": ["+15%", "+10%", "+55%", "+50%", "-25%", "+45%", "+40%", "+25%"],
                "player": ["+15%", "+10%", "+55%", "+50%", "-25%"],
                "hostile": ["+45%", "+40%", "+25%"],
            },
            269: {
                "desc": ["100%", "+0%"],
                "secdesc": ["100%", "+0%"],
            },
            270: {
                "desc": ["1-4", "+15%/+25%/+40%", "1-2", "150-700"],
                "secdesc": ["1-4", "+15%/+25%/+40%", "150-700"],
            },
        }

        errors = []
        num_pct_re = re.compile(r"\d+(?:\.\d+)?%")

        for mod in self.modifiers:
            mid = mod["id"]
            spec = expected_tokens.get(mid)
            if spec is None:
                errors.append(f"mod_{mid}: missing expected_tokens spec in audit")
                continue

            # Check modifier Description (EN & RU)
            dlid = mod["desc_loc_id"]
            d_lv = self.locs[dlid]["LanguagesValues"]
            for lang, txt in (("EN", d_lv[0] or ""), ("RU", d_lv[3] or "")):
                if not num_pct_re.search(txt):
                    errors.append(f"mod_{mid} loc_{dlid}[{lang}] lacks percentage stats: {txt!r}")
                for tok in spec["desc"]:
                    if tok not in txt:
                        errors.append(f"mod_{mid} loc_{dlid}[{lang}] missing exact value {tok!r}: {txt!r}")

            # Check SecondayDescription tokens where specified (269, 270)
            if "secdesc" in spec:
                slid = mod["secdesc_loc_id"]
                s_lv = self.locs[slid]["LanguagesValues"]
                for lang, txt in (("EN", s_lv[0] or ""), ("RU", s_lv[3] or "")):
                    for tok in spec["secdesc"]:
                        if tok not in txt:
                            errors.append(f"mod_{mid} loc_{slid}[{lang}] missing exact value {tok!r}: {txt!r}")

            # Check [Squad] and [Hostiles] Action localization terms
            p_locs, h_locs = mod_action_locs[mid]
            for lid in p_locs:
                a_lv = self.locs[lid]["LanguagesValues"]
                for lang, txt in (("EN", a_lv[0] or ""), ("RU", a_lv[3] or "")):
                    if not num_pct_re.search(txt):
                        errors.append(f"mod_{mid} squad action loc_{lid}[{lang}] lacks percentage stats: {txt!r}")
                    for tok in spec.get("player", []):
                        if tok not in txt:
                            errors.append(f"mod_{mid} squad action loc_{lid}[{lang}] missing {tok!r}: {txt!r}")
            for lid in h_locs:
                a_lv = self.locs[lid]["LanguagesValues"]
                for lang, txt in (("EN", a_lv[0] or ""), ("RU", a_lv[3] or "")):
                    if not num_pct_re.search(txt):
                        errors.append(f"mod_{mid} hostile action loc_{lid}[{lang}] lacks percentage stats: {txt!r}")
                    for tok in spec.get("hostile", []):
                        if tok not in txt:
                            errors.append(f"mod_{mid} hostile action loc_{lid}[{lang}] missing {tok!r}: {txt!r}")

        # Semantic check for Mod 266 (Heavy Trigger): -45% is Firing Slowdown Reduction, NOT fire rate
        false_fire_rate_re = re.compile(
            r"(?:fire\s*rate|firing\s*(?:speed|rate)|скорострельност|темп\s*(?:огня|стрельбы))",
            re.IGNORECASE,
        )
        for lid in (777, 778, 806):
            lv = self.locs[lid]["LanguagesValues"]
            en, ru = (lv[0] or ""), (lv[3] or "")
            if false_fire_rate_re.search(en):
                errors.append(f"mod_266 loc_{lid}[EN] falsely mentions fire rate: {en!r}")
            if false_fire_rate_re.search(ru):
                errors.append(f"mod_266 loc_{lid}[RU] falsely mentions fire rate: {ru!r}")
            if not re.search(r"(?:slowdown|move\s+while\s+firing)", en, re.IGNORECASE):
                errors.append(f"mod_266 loc_{lid}[EN] should explain firing slowdown/movement: {en!r}")
            if not re.search(r"(?:замедлен|движен\w*\s+при\s+стрельбе)", ru, re.IGNORECASE):
                errors.append(f"mod_266 loc_{lid}[RU] should explain firing slowdown/movement: {ru!r}")

        # Gate-2 RU terminology precision checks:
        # - loc_679/680 (Tactical Scarcity): "крит-урон" (not "к криту" or "крит.")
        # - loc_665 (Volatile Reactors) & loc_765 (Glass Capacitor): "темпу" (not "к огню")
        for lid in (679, 680):
            ru = self.locs[lid]["LanguagesValues"][3] or ""
            if "крит-урон" not in ru:
                errors.append(f"loc_{lid}[RU] must use 'крит-урон': {ru!r}")
            if "к криту" in ru or "крит." in ru:
                errors.append(f"loc_{lid}[RU] must not use 'к криту' or 'крит.': {ru!r}")
        for lid in (665, 765):
            ru = self.locs[lid]["LanguagesValues"][3] or ""
            if "темпу" not in ru:
                errors.append(f"loc_{lid}[RU] must use 'темпу': {ru!r}")
            if "к огню" in ru:
                errors.append(f"loc_{lid}[RU] must not use 'к огню': {ru!r}")

        self.assertEqual(errors, [], "Modifier percentage / Action sync violations:\n" + "\n".join(errors))

    def test_conciseness_bounds_and_sync(self):
        errors = []
        self.assertEqual(len(self.modifiers), 26, f"Expected 26 modifiers, got {len(self.modifiers)}")
        self.assertEqual(len(self.events), 30, f"Expected 30 events, got {len(self.events)}")

        # 1. All 25 modifiers from modifiers_spec.json
        for mod in self.modifiers:
            mid = mod["id"]
            s_lv = self.locs[mod["secdesc_loc_id"]]["LanguagesValues"]
            s_en, s_ru = (s_lv[0] or "").strip(), (s_lv[3] or "").strip()
            if not (1 <= len(s_en) <= 70):
                errors.append(f"mod_{mid} SecondayDescription[EN] len {len(s_en)} > 70: {s_en!r}")
            if not (1 <= len(s_ru) <= 80):
                errors.append(f"mod_{mid} SecondayDescription[RU] len {len(s_ru)} > 80: {s_ru!r}")
            for lang, txt in (("EN", s_en), ("RU", s_ru)):
                sc = count_sentences(txt)
                if sc > 3:
                    errors.append(f"mod_{mid} SecondayDescription[{lang}] has {sc} sentences (>3): {txt!r}")

            d_lv = self.locs[mod["desc_loc_id"]]["LanguagesValues"]
            for lang, txt in (("EN", (d_lv[0] or "").strip()), ("RU", (d_lv[3] or "").strip())):
                if not (1 <= len(txt) <= 200):
                    errors.append(f"mod_{mid} Description[{lang}] len {len(txt)} > 200: {txt!r}")
                sc = count_sentences(txt)
                if sc > 3:
                    errors.append(f"mod_{mid} Description[{lang}] has {sc} sentences (>3): {txt!r}")

        # 2. All 30 events from S2CoopPlus_events.json synced with LocalizationTerms (+ 1..12 with kBuiltins)
        for ev in self.events:
            eid = ev["id"]
            for field in ("title_en", "title_ru"):
                val = ev[field]
                if not (1 <= len(val) <= 36):
                    errors.append(f"events[{eid}].{field} len {len(val)} > 36: {val!r}")
            for field in ("desc_en", "desc_ru"):
                val = ev[field]
                if not (1 <= len(val) <= 95):
                    errors.append(f"events[{eid}].{field} len {len(val)} > 95: {val!r}")

            tlid, dlid = ev["loc_title_subid"], ev["loc_desc_subid"]
            t_lv = self.locs[tlid]["LanguagesValues"]
            d_lv = self.locs[dlid]["LanguagesValues"]
            if len((t_lv[0] or "").strip()) > 36 or len((t_lv[3] or "").strip()) > 36:
                errors.append(f"loc_{tlid} event title exceeds 36 chars")
            if len((d_lv[0] or "").strip()) > 95 or len((d_lv[3] or "").strip()) > 95:
                errors.append(f"loc_{dlid} event desc exceeds 95 chars")
            if (t_lv[0] or "").strip().lower() != ev["title_en"].strip().lower():
                errors.append(f"loc_{tlid}[EN] {t_lv[0]!r} != events.json title_en {ev['title_en']!r}")
            if (t_lv[3] or "").strip().lower() != ev["title_ru"].strip().lower():
                errors.append(f"loc_{tlid}[RU] {t_lv[3]!r} != events.json title_ru {ev['title_ru']!r}")
            if (d_lv[0] or "").strip() != ev["desc_en"].strip():
                errors.append(f"loc_{dlid}[EN] {d_lv[0]!r} != events.json desc_en {ev['desc_en']!r}")
            if (d_lv[3] or "").strip() != ev["desc_ru"].strip():
                errors.append(f"loc_{dlid}[RU] {d_lv[3]!r} != events.json desc_ru {ev['desc_ru']!r}")

            if eid in self.c_builtins:
                cb = self.c_builtins[eid]
                for field in ("code_name", "title_en", "desc_en", "title_ru", "desc_ru"):
                    if cb[field] != ev[field]:
                        errors.append(f"kBuiltins[{eid}].{field} {cb[field]!r} != events.json {ev[field]!r}")

        # 3. Chest/Mimic LocalizationTerms (827..839, 912..937) & Actions (896..911)
        for lid in list(range(827, 840)) + list(range(912, 938)):
            lv = self.locs[lid]["LanguagesValues"]
            en, ru = (lv[0] or "").strip(), (lv[3] or "").strip()
            if lid in self.title_loc_ids:
                if not (1 <= len(en) <= 36):
                    errors.append(f"loc_{lid}[EN] chest/mimic title len {len(en)} > 36: {en!r}")
                if not (1 <= len(ru) <= 36):
                    errors.append(f"loc_{lid}[RU] chest/mimic title len {len(ru)} > 36: {ru!r}")
            else:
                if not (1 <= len(en) <= 95):
                    errors.append(f"loc_{lid}[EN] chest/mimic desc len {len(en)} > 95: {en!r}")
                if not (1 <= len(ru) <= 95):
                    errors.append(f"loc_{lid}[RU] chest/mimic desc len {len(ru)} > 95: {ru!r}")

        for aid in range(896, 912):
            p = ACTION_DIR / f"777001_1001_{aid}.json"
            if not p.is_file():
                errors.append(f"Missing chest/mimic action {p.name}")
                continue
            act_data = json.loads(p.read_text(encoding="utf-8"))
            for ref_id in collect_0_0_asset_ids(act_data):
                if ref_id in FORBIDDEN_0_0_ASSET_IDS:
                    errors.append(f"{p.name}: forbidden {FORBIDDEN_0_0_ASSET_IDS[ref_id]}")
            n_id = (act_data.get("Name") or {}).get("_idInDepot")
            d_id = (act_data.get("Description") or {}).get("_idInDepot")
            if n_id not in self.locs or d_id not in self.locs:
                errors.append(f"{p.name}: missing Name ({n_id}) or Description ({d_id}) loc")

        self.assertEqual(errors, [], "Conciseness/sync violations:\n" + "\n".join(errors))

    def test_action_harshness_all_30_events(self):
        self.assertEqual(len(self.events), 30, f"Expected 30 events, got {len(self.events)}")
        errors = []
        hw_dir = CONF_DIR / "HeadhuntWaveEvent"

        # Scan all depot JSONs for forbidden 0_0 asset IDs and unsafe SkipNavMeshValidation
        for json_path in sorted(CONF_DIR.rglob("*.json")):
            data = json.loads(json_path.read_text(encoding="utf-8"))
            rel = json_path.relative_to(CONF_DIR)
            for ref_id in collect_0_0_asset_ids(data):
                if ref_id in FORBIDDEN_0_0_ASSET_IDS:
                    errors.append(f"{rel}: forbidden {FORBIDDEN_0_0_ASSET_IDS[ref_id]}")

            if json_path.parent.name == "Action":
                for res in collect_action_results(data):
                    if "SpawnGameEntity" in res.get("$type", ""):
                        eid = (res.get("Entity") or {}).get("_idInDepot")
                        if res.get("SkipNavMeshValidation") is True and eid != 1128644252:
                            errors.append(
                                f"{rel}: forbidden SkipNavMeshValidation=true on SpawnGameEntity 0_0_{eid}"
                            )

        for ev in self.events:
            aid = ev["depot_action_subid"]
            clid = int(ev.get("client_local_action_subid", 0))
            action_ids = [aid] + ([clid] if clid > 0 else [])

            has_currency_gain = False
            has_shield_drain = False
            has_hostile_spawn = False
            has_self_damage = False
            has_heat_spike = False
            has_stat_debuff = False
            has_disable_shooting = False

            for cur_aid in action_ids:
                p = ACTION_DIR / f"777001_1001_{cur_aid}.json"
                self.assertTrue(p.is_file(), f"Missing event action {p}")
                data = json.loads(p.read_text(encoding="utf-8"))
                results = collect_action_results(data)

                for res in results:
                    rtype = res.get("$type", "")

                    if "ModifyCurrentHealth" in rtype and float(res.get("Amount", 0.0)) > 0.0:
                        errors.append(f"{p.name}: forbidden positive ModifyCurrentHealth ({res.get('Amount')})")

                    if "ModifyCurrentShield" in rtype:
                        amt = float(res.get("Amount", 0.0))
                        if amt > 0.0:
                            errors.append(f"{p.name}: forbidden positive ModifyCurrentShield ({amt})")
                        elif amt < 0.0:
                            has_shield_drain = True

                    if "ModifyAmmoMagazine" in rtype and float(res.get("Amount", 0.0)) > 0.0:
                        errors.append(f"{p.name}: forbidden positive ModifyAmmoMagazine ({res.get('Amount')})")

                    if "ReduceWeaponHeat" in rtype:
                        amt = float(res.get("amount", res.get("Amount", 0.0)))
                        if amt > 0.0:
                            errors.append(f"{p.name}: forbidden cooling ReduceWeaponHeat amount > 0 ({amt})")
                        elif amt < 0.0:
                            has_heat_spike = True

                    if "ToggleHeadhuntModePlayers" in rtype or "OpenAllLevelDoors" in rtype:
                        errors.append(f"{p.name}: forbidden {rtype}")

                    if "DisableShooting" in rtype:
                        has_disable_shooting = True

                    if "ModifyCurrency" in rtype and float(res.get("Amount", 0.0)) > 0.0:
                        has_currency_gain = True
                        cid = (res.get("CurrencyConfig") or {}).get("_idInDepot")
                        if cid != 1010736343:
                            errors.append(f"{p.name}: ModifyCurrency must use Credits 0_0_1010736343, got 0_0_{cid}")

                    if "SpawnHeadhuntEvent" in rtype:
                        has_hostile_spawn = True
                        for sub_v in res.values():
                            if isinstance(sub_v, dict) and "_idInDepot" in sub_v:
                                dep = sub_v.get("_depotID") or {}
                                if dep.get("CreatorID") == 777001 and dep.get("ID") == 1001:
                                    hid = sub_v["_idInDepot"]
                                    if not (hw_dir / f"777001_1001_{hid}.json").is_file():
                                        errors.append(f"{p.name}: missing HeadhuntWaveEvent 777001_1001_{hid}")

                    if "SpawnGameEntity" in rtype and int(res.get("TeamAffiliation", 0)) == 2:
                        has_hostile_spawn = True

                    if "DealDamage" in rtype:
                        targets = res.get("Targets") or []
                        if any(int(t.get("TargetType", -1)) == 0 for t in targets if isinstance(t, dict)):
                            has_self_damage = True

                    if "ModifyStat" in rtype:
                        targets = res.get("Targets") or []
                        targets_self = any(
                            int(t.get("TargetType", -1)) == 0 for t in targets if isinstance(t, dict)
                        )
                        if targets_self:
                            for sm in res.get("StatsToModify") or []:
                                stat_id = (sm.get("Stat") or {}).get("_idInDepot")
                                val = sm.get("Value") or {}
                                flat = float(val.get("Flat", 0.0))
                                mod = float(val.get("Mod", 0.0))
                                if flat < 0.0 or mod < 0.0:
                                    has_stat_debuff = True
                                elif stat_id in PENALTY_STAT_IDS and (flat > 0.0 or mod > 0.0):
                                    has_stat_debuff = True

            if aid != 107 and has_currency_gain:
                errors.append(
                    f"Event {ev['code_name']} ({aid}): Credits bounty must be earned via wave/construct reward action, not directly on trigger"
                )

            if has_currency_gain and not (has_shield_drain and has_hostile_spawn):
                errors.append(
                    f"Event {ev['code_name']} ({aid}): direct ModifyCurrency > 0 requires BOTH shield drain and hostile spawn"
                )

            if not (
                has_hostile_spawn
                or has_self_damage
                or has_shield_drain
                or has_heat_spike
                or has_stat_debuff
                or has_disable_shooting
            ):
                errors.append(f"Event {ev['code_name']} ({aid}): lacks verifiable harsh hazard/debuff/hostile spawn")

        self.assertEqual(errors, [], "Event harshness violations:\n" + "\n".join(errors))

    def _scan_depot_json_text(self, label: str, txt: str) -> list:
        hits = []
        obj = json.loads(txt)
        if "LanguagesValues" in obj:
            lv = obj["LanguagesValues"]
            hits.extend(self._scan_text(f"{label}[EN]", lv[0] or "", True))
            hits.extend(self._scan_text(f"{label}[RU]", lv[3] or "", True))
        elif "events" in obj and isinstance(obj["events"], list):
            for ev in obj["events"]:
                for f in ("title_en", "desc_en", "title_ru", "desc_ru"):
                    if isinstance(ev.get(f), str):
                        hits.extend(self._scan_text(f"{label}:e{ev.get('id')}.{f}", ev[f], True))
        elif "Description" in obj and isinstance(obj["Description"], str):
            hits.extend(self._scan_text(label, obj["Description"], True))
        return hits

    def test_four_way_sha256_parity_and_cleanliness(self):
        """Strict SHA-256 parity across build/win64 + depot, Win64 zip, Linux tar.gz, and local Steam install."""
        self.assertTrue(WIN64_ZIP.is_file(), f"Missing {WIN64_ZIP} (run scripts/build.sh first)")
        self.assertTrue(LINUX_TAR.is_file(), f"Missing {LINUX_TAR} (run scripts/build.sh first)")

        repo_depot_files = {}
        for p in sorted(DEPOT_ROOT.rglob("*")):
            if p.is_file():
                rel = p.relative_to(DEPOT_ROOT).as_posix()
                repo_depot_files[f"Depots/777001_1001/{rel}"] = p

        self.assertIn("Depots/777001_1001/S2CoopPlus_events.json", repo_depot_files)
        self.assertIn("Depots/777001_1001/modifiers_spec.json", repo_depot_files)

        # 1. Win64 zip SHA-256 parity + text scan
        win_expected = {
            "game/version.dll": BUILD_WIN64_DIR / "version.dll",
            "game/S2CoopPlus.dll": BUILD_WIN64_DIR / "S2CoopPlus.dll",
            "game/S2CoopPlus.ini": REPO_ROOT / "assets" / "S2CoopPlus.ini",
            "install_windows.ps1": REPO_ROOT / "packaging" / "windows" / "install_windows.ps1",
            "install_windows.bat": REPO_ROOT / "packaging" / "windows" / "install_windows.bat",
            "uninstall_windows.ps1": REPO_ROOT / "packaging" / "windows" / "uninstall_windows.ps1",
            "uninstall_windows.bat": REPO_ROOT / "packaging" / "windows" / "uninstall_windows.bat",
            "collect_logs_windows.ps1": REPO_ROOT / "packaging" / "windows" / "collect_logs_windows.ps1",
            "collect_logs_windows.bat": REPO_ROOT / "packaging" / "windows" / "collect_logs_windows.bat",
            "INSTALL_WINDOWS.txt": REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt",
            "docs/NETCODE_FIX_EXPLANATION.md": REPO_ROOT / "docs" / "NETCODE_FIX_EXPLANATION.md",
            **repo_depot_files,
        }

        stale_violations = []
        with zipfile.ZipFile(WIN64_ZIP, "r") as zf:
            names = set(zf.namelist())
            for zip_rel, disk_path in win_expected.items():
                self.assertTrue(disk_path.is_file(), f"Missing source/build file {disk_path}")
                self.assertIn(zip_rel, names, f"Missing {zip_rel} in {WIN64_ZIP.name}")
                self.assertEqual(
                    sha256_bytes(zf.read(zip_rel)),
                    sha256_bytes(disk_path.read_bytes()),
                    f"SHA-256 mismatch for {zip_rel} inside {WIN64_ZIP.name}",
                )

            zip_depot_entries = {n for n in names if n.startswith("Depots/777001_1001/") and not n.endswith("/")}
            extra_zip = sorted(zip_depot_entries - set(repo_depot_files.keys()))
            self.assertEqual(extra_zip, [], f"Stale extra depot files in {WIN64_ZIP.name}: {extra_zip}")

            for zname in sorted(names):
                if zname.endswith("/"):
                    continue
                if zname.endswith((".txt", ".md", ".ini", ".json")):
                    txt = zf.read(zname).decode("utf-8", errors="replace")
                    if zname.startswith("Depots/777001_1001/") and zname.endswith(".json"):
                        stale_violations.extend(self._scan_depot_json_text(f"zip:{zname}", txt))
                    else:
                        stale_violations.extend(self._scan_text(f"zip:{zname}", txt, False))

        # 2. Linux tar.gz SHA-256 parity + text scan
        lin_expected = {
            "game/version.dll": BUILD_WIN64_DIR / "version.dll",
            "game/S2CoopPlus.dll": BUILD_WIN64_DIR / "S2CoopPlus.dll",
            "game/S2CoopPlus.ini": REPO_ROOT / "assets" / "S2CoopPlus.ini",
            "install_linux.sh": REPO_ROOT / "scripts" / "install_linux.sh",
            "uninstall_linux.sh": REPO_ROOT / "scripts" / "uninstall_linux.sh",
            "collect_logs_linux.sh": REPO_ROOT / "scripts" / "collect_logs_linux.sh",
            "docs/NETCODE_FIX_EXPLANATION.md": REPO_ROOT / "docs" / "NETCODE_FIX_EXPLANATION.md",
            **repo_depot_files,
        }

        with tarfile.open(LINUX_TAR, "r:gz") as tf:
            members = {}
            for m in tf.getmembers():
                if not m.isfile():
                    continue
                norm = m.name[2:] if m.name.startswith("./") else m.name
                members[norm] = m

            for tar_rel, disk_path in lin_expected.items():
                self.assertTrue(disk_path.is_file(), f"Missing source/build file {disk_path}")
                self.assertIn(tar_rel, members, f"Missing {tar_rel} in {LINUX_TAR.name}")
                extracted = tf.extractfile(members[tar_rel])
                self.assertIsNotNone(extracted)
                self.assertEqual(
                    sha256_bytes(extracted.read()),
                    sha256_bytes(disk_path.read_bytes()),
                    f"SHA-256 mismatch for {tar_rel} inside {LINUX_TAR.name}",
                )
                if tar_rel in ("install_linux.sh", "uninstall_linux.sh", "collect_logs_linux.sh"):
                    self.assertTrue(
                        (members[tar_rel].mode & 0o111) != 0,
                        f"{tar_rel} must be executable inside {LINUX_TAR.name}",
                    )

            tar_depot_entries = {n for n in members if n.startswith("Depots/777001_1001/")}
            extra_tar = sorted(tar_depot_entries - set(repo_depot_files.keys()))
            self.assertEqual(extra_tar, [], f"Stale extra depot files in {LINUX_TAR.name}: {extra_tar}")

            for tname, m in sorted(members.items()):
                if tname.endswith((".txt", ".md", ".ini", ".json")):
                    txt = tf.extractfile(m).read().decode("utf-8", errors="replace")
                    if tname.startswith("Depots/777001_1001/") and tname.endswith(".json"):
                        stale_violations.extend(self._scan_depot_json_text(f"tar:{tname}", txt))
                    else:
                        stale_violations.extend(self._scan_text(f"tar:{tname}", txt, False))

        self.assertEqual(
            stale_violations,
            [],
            "Stale text inside distribution archives:\n" + "\n".join(stale_violations),
        )

        # 3. Local Steam installation SHA-256 parity (when S2CoopPlus is installed locally)
        installed_depot_dir = APPDATA_DIR / "Depots" / "777001_1001"
        if (GAME_DIR / "S2CoopPlus.dll").is_file() or installed_depot_dir.is_dir():
            for fname, src_path in (
                ("version.dll", BUILD_WIN64_DIR / "version.dll"),
                ("S2CoopPlus.dll", BUILD_WIN64_DIR / "S2CoopPlus.dll"),
                ("S2CoopPlus.ini", REPO_ROOT / "assets" / "S2CoopPlus.ini"),
            ):
                dst = GAME_DIR / fname
                self.assertTrue(dst.is_file(), f"Missing installed game file: {dst}")
                self.assertEqual(
                    sha256_bytes(dst.read_bytes()),
                    sha256_bytes(src_path.read_bytes()),
                    f"SHA-256 mismatch between build/repo and installed {dst} (run scripts/install_linux.sh)",
                )

            installed_depot_files = {}
            for p in sorted(installed_depot_dir.rglob("*")):
                if p.is_file():
                    rel = p.relative_to(installed_depot_dir).as_posix()
                    installed_depot_files[f"Depots/777001_1001/{rel}"] = p

            self.assertEqual(
                sorted(installed_depot_files.keys()),
                sorted(repo_depot_files.keys()),
                "Installed Steam Depots/777001_1001 file list differs from repo depot/777001_1001",
            )
            for rel, src_path in repo_depot_files.items():
                dst_path = installed_depot_files[rel]
                self.assertEqual(
                    sha256_bytes(dst_path.read_bytes()),
                    sha256_bytes(src_path.read_bytes()),
                    f"SHA-256 mismatch for installed {rel}",
                )


if __name__ == "__main__":
    unittest.main(verbosity=2)
