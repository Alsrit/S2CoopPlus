#!/usr/bin/env python3
"""Text authenticity, harshness, and Win64 distribution parity audit for S2CoopPlus."""

import json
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
EVENT_DIRECTOR_C = REPO_ROOT / "src" / "common" / "event_director.c"
WIN64_ZIP = REPO_ROOT / "dist" / "S2CoopPlus-Win64.zip"
LINUX_TAR = REPO_ROOT / "dist" / "S2CoopPlus-Linux.tar.gz"
BUILD_WIN64_DIR = REPO_ROOT / "build" / "win64"

SHIPPED_DOCS_AND_CONFIG = [
    REPO_ROOT / "assets" / "S2CoopPlus.ini",
    REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt",
    REPO_ROOT / "docs" / "NETCODE_FIX_EXPLANATION.md",
    REPO_ROOT / "README.md",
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
    ("forbidden punctuation (em-dash or exclamation)", re.compile(r"[—!]")),
]

MODIFIER_SECDESC_IDS = [303, 306, 309, 312, 315, 318]
MODIFIER_DESC_IDS = [302, 305, 308, 311, 314, 317]
MODIFIER_LOC_IDS = list(range(301, 319))
EVENT_LOC_MAP = {
    1: (321, 322),
    2: (323, 324),
    3: (325, 326),
    4: (327, 328),
    5: (329, 330),
    6: (331, 332),
    7: (333, 334),
    8: (335, 336),
    9: (337, 338),
    10: (339, 340),
    11: (365, 366),
    12: (367, 368),
}
EVENT_LOC_IDS = [lid for pair in EVENT_LOC_MAP.values() for lid in pair]
PASSIVE_LOC_IDS = list(range(341, 365))
REWARD_LOC_IDS = [369, 370]
ALL_EXPECTED_LOC_IDS = MODIFIER_LOC_IDS + EVENT_LOC_IDS + PASSIVE_LOC_IDS + REWARD_LOC_IDS

TITLE_LOC_IDS = (
    [301, 304, 307, 310, 313, 316]
    + [pair[0] for pair in EVENT_LOC_MAP.values()]
    + list(range(341, 365, 2))
    + [369]
)
DESC_LOC_IDS = [lid for lid in ALL_EXPECTED_LOC_IDS if lid not in TITLE_LOC_IDS]

# Stat IDs where a positive value is an explicit debuff/penalty on the player.
PENALTY_STAT_IDS = {
    293297814,   # Damage Taken
    53888177,    # Jamming Chance
    1791078258,  # Recoil
    1979355776,  # Shield Regeneration Delay
}

# Leftover/broken/scrap/excluded/zero-drop Depot 0_0 asset IDs banned from all mod configs.
FORBIDDEN_0_0_ASSET_IDS = {
    1379996335: "leftover healing VFX (0_0_1379996335)",
    1468714716: "positive status TypeDescription (0_0_1468714716)",
    408631279: "snd_feedback_Use_ammoRegeneration (0_0_408631279)",
    1137296146: "forbidden Scrap currency (0_0_1137296146)",
    500727718: "ExcludedFromGame unit (0_0_500727718)",
    1361505035: "broken Player Down Attack Wave (0_0_1361505035)",
    1390471232: "broken Assassin Wave (0_0_1390471232)",
    394419098: "zero-dropping Taser Rotor Drone (0_0_394419098)",
    802395881: "zero-dropping Ball Defender (0_0_802395881)",
}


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
    # Ignore abbreviation dot in "макс." when splitting sentence boundaries.
    return [p for p in re.split(r"(?<!\bмакс)\.(?:\s+|$)", text.strip()) if p.strip()]


def count_sentences(text: str) -> int:
    return len(split_sentences(text))


def extract_c_event_table() -> dict:
    """Parse g_event_table[EVT_MAX_COUNT] from src/common/event_director.c."""
    src = EVENT_DIRECTOR_C.read_text(encoding="utf-8")
    m = re.search(
        r"static\s+const\s+s2cp_event_info_t\s+g_event_table\[EVT_MAX_COUNT\]\s*=\s*\{(.*?)\n\};",
        src,
        re.DOTALL,
    )
    if not m:
        raise AssertionError("Could not locate g_event_table in src/common/event_director.c")
    body = m.group(1)

    entries = {}
    # Match each brace-delimited struct entry inside g_event_table.
    for block in re.findall(r"\{([^{}]+)\}", body):
        strings = re.findall(r'"((?:[^"\\]|\\.)*)"', block)
        if len(strings) < 6:
            continue
        code_name, depot_action_id, title_en, desc_en, title_ru, desc_ru = strings[:6]
        id_m = re.match(r"^777001_1001_(\d+)$", depot_action_id)
        if not id_m:
            continue
        sub_id = int(id_m.group(1))
        evt_id = 0 if sub_id == 0 else sub_id - 100
        entries[evt_id] = {
            "code_name": code_name,
            "depot_action_id": depot_action_id,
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
        cls.locs = {}
        for lid in ALL_EXPECTED_LOC_IDS:
            p = LOC_DIR / f"777001_1001_{lid}.json"
            assert p.is_file(), f"Missing LocalizationTerm file: {p}"
            cls.locs[lid] = json.loads(p.read_text(encoding="utf-8"))
        cls.c_events = extract_c_event_table()
        assert len(cls.c_events) == 13, f"Expected 13 g_event_table entries (0..12), got {len(cls.c_events)}"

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

        # 2. All depot LocalizationTerms (301..370) EN + RU
        for lid in ALL_EXPECTED_LOC_IDS:
            lv = self.locs[lid]["LanguagesValues"]
            en = lv[0] or ""
            ru = lv[3] or ""
            violations.extend(self._scan_text(f"loc_{lid}[EN]", en, True))
            violations.extend(self._scan_text(f"loc_{lid}[RU]", ru, True))

        # 3. C event_director.c g_event_table strings (0..12)
        for evt_id in range(0, 13):
            e = self.c_events[evt_id]
            for field in ("title_en", "desc_en", "title_ru", "desc_ru"):
                violations.extend(self._scan_text(f"g_event_table[{evt_id}].{field}", e[field], True))

        # 4. Shipped docs & config (also ensure zero Scrap currency ID 0_0_1137296146)
        for doc_path in SHIPPED_DOCS_AND_CONFIG:
            self.assertTrue(doc_path.is_file(), f"Missing shipped doc/config: {doc_path}")
            content = doc_path.read_text(encoding="utf-8")
            rel = doc_path.relative_to(REPO_ROOT)
            for idx, line in enumerate(content.splitlines(), start=1):
                violations.extend(self._scan_text(f"{rel}:{idx}", line, False))
                if "1137296146" in line:
                    violations.append(f"{rel}:{idx}: forbidden Scrap ID 1137296146")

        # Specific cleanliness check for S2CoopPlus.ini and INSTALL_WINDOWS.txt (SPEC §3.2)
        ini_txt = (REPO_ROOT / "assets" / "S2CoopPlus.ini").read_text(encoding="utf-8")
        self.assertNotRegex(ini_txt, re.compile(r"zero\s+AI|\bLLM\b", re.IGNORECASE))
        inst_txt = (REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt").read_text(encoding="utf-8")
        self.assertNotRegex(inst_txt, re.compile(r"детерминирован|без\s+ИИ", re.IGNORECASE))

        self.assertEqual(violations, [], "Text/style audit violations:\n" + "\n".join(violations))

    def test_ru_en_copy_quality_grammar_and_purity(self):
        errors = []
        dup_word_re = re.compile(r"\b([A-Za-zА-Яа-яЁё]{2,})\s+\1\b", re.IGNORECASE)
        space_punct_re = re.compile(r"\s+[.,:;]")

        for lid in ALL_EXPECTED_LOC_IDS:
            lv = self.locs[lid]["LanguagesValues"]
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

            if lid in TITLE_LOC_IDS:
                if en.endswith("."):
                    errors.append(f"loc_{lid}[EN] title should not end with period: {en!r}")
                if ru.endswith("."):
                    errors.append(f"loc_{lid}[RU] title should not end with period: {ru!r}")
            else:
                if not en.endswith("."):
                    errors.append(f"loc_{lid}[EN] description must end with period: {en!r}")
                if not ru.endswith("."):
                    errors.append(f"loc_{lid}[RU] description must end with period: {ru!r}")
                for sent in split_sentences(ru):
                    s = sent.strip()
                    if s and not re.match(r"^(?:[А-ЯЁ+\-\[]|\d)", s):
                        errors.append(f"loc_{lid}[RU] sentence starts awkwardly: {s!r}")

        for evt_id in range(1, 13):
            e = self.c_events[evt_id]
            if re.search(r"[А-Яа-яЁё]", e["title_en"]) or re.search(r"[А-Яа-яЁё]", e["desc_en"]):
                errors.append(f"g_event_table[{evt_id}] EN string contains Cyrillic")
            if re.search(r"[A-Za-z]", e["title_ru"]) or re.search(r"[A-Za-z]", e["desc_ru"]):
                errors.append(f"g_event_table[{evt_id}] RU string contains untranslated Latin")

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
        for lid in MODIFIER_LOC_IDS:
            lv = self.locs[lid]["LanguagesValues"]
            for lang, txt in (("EN", lv[0] or ""), ("RU", lv[3] or "")):
                for sent in split_sentences(txt):
                    has_badge_pct = bool(pct_re.search(sent))
                    has_diff_xp = bool(diff_xp_re.search(sent))
                    has_curr = bool(curr_re.search(sent))

                    if has_badge_pct and has_diff_xp:
                        violations.append(
                            f"loc_{lid}[{lang}] pairs badge % with Difficulty/XP in sentence: {sent!r}"
                        )
                    if has_diff_xp and has_curr:
                        violations.append(
                            f"loc_{lid}[{lang}] combines Difficulty/XP with Currency in sentence: {sent!r}"
                        )
                    if lid in MODIFIER_SECDESC_IDS and has_badge_pct and has_curr:
                        violations.append(
                            f"loc_{lid}[{lang}] SecondayDescription repeats % + Currency: {sent!r}"
                        )
                    if lid in (310, 311, 312) and re.search(r"\+?15%", sent) and has_curr:
                        violations.append(
                            f"loc_{lid}[{lang}] repeats +15% badge with Currency in sentence: {sent!r}"
                        )
                    if lid not in (310, 311, 312) and has_badge_pct and has_curr:
                        violations.append(
                            f"loc_{lid}[{lang}] pairs badge % with Currency in sentence: {sent!r}"
                        )

        self.assertEqual(violations, [], "Badge duplication violations:\n" + "\n".join(violations))

    def test_conciseness_bounds_and_sync(self):
        errors = []

        # Modifier SecondayDescription (<= 70 EN, <= 80 RU, <= 3 sentences)
        for lid in MODIFIER_SECDESC_IDS:
            lv = self.locs[lid]["LanguagesValues"]
            en, ru = (lv[0] or "").strip(), (lv[3] or "").strip()
            if not (1 <= len(en) <= 70):
                errors.append(f"loc_{lid}[EN] SecondayDescription len {len(en)} > 70: {en!r}")
            if not (1 <= len(ru) <= 80):
                errors.append(f"loc_{lid}[RU] SecondayDescription len {len(ru)} > 80: {ru!r}")
            for lang, txt in (("EN", en), ("RU", ru)):
                sc = count_sentences(txt)
                if sc > 3:
                    errors.append(f"loc_{lid}[{lang}] SecondayDescription has {sc} sentences (>3): {txt!r}")

        # Modifier Description (<= 200 chars, <= 3 sentences)
        for lid in MODIFIER_DESC_IDS:
            lv = self.locs[lid]["LanguagesValues"]
            for lang, txt in (("EN", (lv[0] or "").strip()), ("RU", (lv[3] or "").strip())):
                if not (1 <= len(txt) <= 200):
                    errors.append(f"loc_{lid}[{lang}] Description len {len(txt)} > 200: {txt!r}")
                sc = count_sentences(txt)
                if sc > 3:
                    errors.append(f"loc_{lid}[{lang}] Description has {sc} sentences (>3): {txt!r}")

        # Event HUD strings in C table and matching LocalizationTerms via explicit EVENT_LOC_MAP
        for evt_id in range(1, 13):
            e = self.c_events[evt_id]
            for field in ("title_en", "title_ru"):
                val = e[field]
                if not (1 <= len(val) <= 36):
                    errors.append(f"g_event_table[{evt_id}].{field} len {len(val)} > 36: {val!r}")
            for field in ("desc_en", "desc_ru"):
                val = e[field]
                if not (1 <= len(val) <= 95):
                    errors.append(f"g_event_table[{evt_id}].{field} len {len(val)} > 95: {val!r}")

            title_lid, desc_lid = EVENT_LOC_MAP[evt_id]
            t_lv = self.locs[title_lid]["LanguagesValues"]
            d_lv = self.locs[desc_lid]["LanguagesValues"]
            if len((t_lv[0] or "").strip()) > 36 or len((t_lv[3] or "").strip()) > 36:
                errors.append(f"loc_{title_lid} event title exceeds 36 chars")
            if len((d_lv[0] or "").strip()) > 95 or len((d_lv[3] or "").strip()) > 95:
                errors.append(f"loc_{desc_lid} event desc exceeds 95 chars")
            if (t_lv[0] or "").strip().lower() != e["title_en"].strip().lower():
                errors.append(f"loc_{title_lid}[EN] {t_lv[0]!r} != C title_en {e['title_en']!r}")
            if (t_lv[3] or "").strip().lower() != e["title_ru"].strip().lower():
                errors.append(f"loc_{title_lid}[RU] {t_lv[3]!r} != C title_ru {e['title_ru']!r}")
            if (d_lv[0] or "").strip() != e["desc_en"].strip():
                errors.append(f"loc_{desc_lid}[EN] {d_lv[0]!r} != C desc_en {e['desc_en']!r}")
            if (d_lv[3] or "").strip() != e["desc_ru"].strip():
                errors.append(f"loc_{desc_lid}[RU] {d_lv[3]!r} != C desc_ru {e['desc_ru']!r}")

        # Action 411 reward LocalizationTerms (369/370)
        for lang, txt in (("EN", (self.locs[369]["LanguagesValues"][0] or "").strip()),
                          ("RU", (self.locs[369]["LanguagesValues"][3] or "").strip())):
            if not (1 <= len(txt) <= 48):
                errors.append(f"loc_369[{lang}] title len {len(txt)} out of [1..48]: {txt!r}")
        for lang, txt in (("EN", (self.locs[370]["LanguagesValues"][0] or "").strip()),
                          ("RU", (self.locs[370]["LanguagesValues"][3] or "").strip())):
            if not (1 <= len(txt) <= 95):
                errors.append(f"loc_370[{lang}] desc len {len(txt)} out of [1..95]: {txt!r}")

        self.assertEqual(errors, [], "Conciseness/sync violations:\n" + "\n".join(errors))

    def test_action_harshness_101_to_112(self):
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

        for aid in range(101, 113):
            p = ACTION_DIR / f"777001_1001_{aid}.json"
            self.assertTrue(p.is_file(), f"Missing event action {p}")
            data = json.loads(p.read_text(encoding="utf-8"))
            results = collect_action_results(data)

            has_currency_gain = False
            has_shield_drain = False
            has_hostile_spawn = False
            has_self_damage = False
            has_heat_spike = False
            has_stat_debuff = False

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

                if "ToggleHeadhuntModePlayers" in rtype:
                    errors.append(f"{p.name}: forbidden ToggleHeadhuntModePlayers")

                if "ModifyCurrency" in rtype and float(res.get("Amount", 0.0)) > 0.0:
                    has_currency_gain = True
                    cid = (res.get("CurrencyConfig") or {}).get("_idInDepot")
                    if cid != 1010736343:
                        errors.append(f"{p.name}: ModifyCurrency must use Credits 0_0_1010736343, got 0_0_{cid}")

                if "SpawnHeadhuntEvent" in rtype:
                    has_hostile_spawn = True
                    # Verify custom HeadhuntWaveEvent target exists on disk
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

            if aid == 112 and has_currency_gain:
                errors.append(
                    f"{p.name}: EVT_SHOCK_ASSAULT must grant Credits via wave-clear action 411 on 404.json, not directly in 112.json"
                )

            if has_currency_gain and not (has_shield_drain and has_hostile_spawn):
                errors.append(
                    f"{p.name}: ModifyCurrency > 0 requires BOTH ModifyCurrentShield < 0 "
                    f"and hostile spawn (shield_drain={has_shield_drain}, hostile_spawn={has_hostile_spawn})"
                )

            if not (
                has_hostile_spawn
                or has_self_damage
                or has_shield_drain
                or has_heat_spike
                or has_stat_debuff
            ):
                errors.append(f"{p.name}: event lacks any verifiable harsh hazard/debuff/hostile spawn")

        # Validate 411.json as wave-clear Credits reward referenced by 404.json
        act_411 = ACTION_DIR / "777001_1001_411.json"
        self.assertTrue(act_411.is_file(), f"Missing wave-clear reward action {act_411}")
        d411 = json.loads(act_411.read_text(encoding="utf-8"))
        r411 = collect_action_results(d411)
        curr_411 = [r for r in r411 if "ModifyCurrency" in r.get("$type", "")]
        if not curr_411:
            errors.append("777001_1001_411.json: missing ModifyCurrency result")
        else:
            for cr in curr_411:
                cid = (cr.get("CurrencyConfig") or {}).get("_idInDepot")
                if cid != 1010736343 or float(cr.get("Amount", 0.0)) <= 0.0 or cr.get("UseCurrencyGainStat") is not True:
                    errors.append("777001_1001_411.json: must grant positive Credits (0_0_1010736343) with UseCurrencyGainStat=true")

        hw_404 = hw_dir / "777001_1001_404.json"
        self.assertTrue(hw_404.is_file(), f"Missing {hw_404}")
        d404 = json.loads(hw_404.read_text(encoding="utf-8"))
        after_w1 = d404.get("ActionsToSpawnOnPlayersAfterFirstWave") or []
        if not any(isinstance(a, dict) and a.get("_idInDepot") == 411 for a in after_w1):
            errors.append("777001_1001_404.json: must reference 777001_1001_411 in ActionsToSpawnOnPlayersAfterFirstWave")

        self.assertEqual(errors, [], "Event harshness violations:\n" + "\n".join(errors))

    def test_win64_zip_parity_and_cleanliness(self):
        self.assertTrue(
            WIN64_ZIP.is_file(),
            f"Missing {WIN64_ZIP} (run scripts/build.sh before scripts/run_tests.sh)",
        )
        expected_files = {
            "game/version.dll": BUILD_WIN64_DIR / "version.dll",
            "game/S2CoopPlus.dll": BUILD_WIN64_DIR / "S2CoopPlus.dll",
            "game/S2CoopPlus.ini": REPO_ROOT / "assets" / "S2CoopPlus.ini",
            "install_windows.ps1": REPO_ROOT / "packaging" / "windows" / "install_windows.ps1",
            "uninstall_windows.ps1": REPO_ROOT / "packaging" / "windows" / "uninstall_windows.ps1",
            "INSTALL_WINDOWS.txt": REPO_ROOT / "packaging" / "windows" / "INSTALL_WINDOWS.txt",
            "docs/NETCODE_FIX_EXPLANATION.md": REPO_ROOT / "docs" / "NETCODE_FIX_EXPLANATION.md",
        }
        repo_depot_files = {}
        for p in sorted(DEPOT_ROOT.rglob("*")):
            if p.is_file():
                rel = p.relative_to(DEPOT_ROOT).as_posix()
                repo_depot_files[f"Depots/777001_1001/{rel}"] = p

        stale_violations = []
        with zipfile.ZipFile(WIN64_ZIP, "r") as zf:
            names = set(zf.namelist())

            for zip_rel, disk_path in {**expected_files, **repo_depot_files}.items():
                self.assertTrue(disk_path.is_file(), f"Missing repo/build artifact {disk_path}")
                self.assertIn(zip_rel, names, f"Missing {zip_rel} in {WIN64_ZIP.name}")
                self.assertEqual(
                    zf.read(zip_rel),
                    disk_path.read_bytes(),
                    f"Byte mismatch for {zip_rel} inside {WIN64_ZIP.name}",
                )

            zip_depot_entries = {n for n in names if n.startswith("Depots/777001_1001/") and not n.endswith("/")}
            extra_depot = sorted(zip_depot_entries - set(repo_depot_files.keys()))
            self.assertEqual(extra_depot, [], f"Stale extra depot files in zip: {extra_depot}")

            # Scan text entries inside zip for zero stale pre-overhaul strings.
            for zname in sorted(names):
                if zname.endswith("/"):
                    continue
                if zname.endswith((".txt", ".md", ".ini", ".json")):
                    txt = zf.read(zname).decode("utf-8", errors="replace")
                    is_depot_json = zname.startswith("Depots/777001_1001/") and zname.endswith(".json")
                    if is_depot_json:
                        obj = json.loads(txt)
                        if "LanguagesValues" in obj:
                            lv = obj["LanguagesValues"]
                            stale_violations.extend(self._scan_text(f"zip:{zname}[EN]", lv[0] or "", True))
                            stale_violations.extend(self._scan_text(f"zip:{zname}[RU]", lv[3] or "", True))
                        elif "Description" in obj and isinstance(obj["Description"], str):
                            stale_violations.extend(self._scan_text(f"zip:{zname}", obj["Description"], True))
                    else:
                        stale_violations.extend(self._scan_text(f"zip:{zname}", txt, False))

        self.assertEqual(
            stale_violations,
            [],
            "Stale text inside Win64 zip:\n" + "\n".join(stale_violations),
        )

    def test_linux_tar_gz_parity_and_cleanliness(self):
        self.assertTrue(
            LINUX_TAR.is_file(),
            f"Missing {LINUX_TAR} (run scripts/build.sh before scripts/run_tests.sh)",
        )
        expected_files = {
            "game/version.dll": BUILD_WIN64_DIR / "version.dll",
            "game/S2CoopPlus.dll": BUILD_WIN64_DIR / "S2CoopPlus.dll",
            "game/S2CoopPlus.ini": REPO_ROOT / "assets" / "S2CoopPlus.ini",
            "install_linux.sh": REPO_ROOT / "scripts" / "install_linux.sh",
            "uninstall_linux.sh": REPO_ROOT / "scripts" / "uninstall_linux.sh",
            "docs/NETCODE_FIX_EXPLANATION.md": REPO_ROOT / "docs" / "NETCODE_FIX_EXPLANATION.md",
        }
        repo_depot_files = {}
        for p in sorted(DEPOT_ROOT.rglob("*")):
            if p.is_file():
                rel = p.relative_to(DEPOT_ROOT).as_posix()
                repo_depot_files[f"Depots/777001_1001/{rel}"] = p

        stale_violations = []
        with tarfile.open(LINUX_TAR, "r:gz") as tf:
            members = {}
            for m in tf.getmembers():
                if not m.isfile():
                    continue
                norm = m.name[2:] if m.name.startswith("./") else m.name
                members[norm] = m

            for tar_rel, disk_path in {**expected_files, **repo_depot_files}.items():
                self.assertTrue(disk_path.is_file(), f"Missing repo/build artifact {disk_path}")
                self.assertIn(tar_rel, members, f"Missing {tar_rel} in {LINUX_TAR.name}")
                extracted = tf.extractfile(members[tar_rel])
                self.assertIsNotNone(extracted)
                self.assertEqual(
                    extracted.read(),
                    disk_path.read_bytes(),
                    f"Byte mismatch for {tar_rel} inside {LINUX_TAR.name}",
                )
                if tar_rel in ("install_linux.sh", "uninstall_linux.sh"):
                    self.assertTrue(
                        (members[tar_rel].mode & 0o111) != 0,
                        f"{tar_rel} must be executable inside {LINUX_TAR.name}",
                    )

            tar_depot_entries = {n for n in members if n.startswith("Depots/777001_1001/")}
            extra_depot = sorted(tar_depot_entries - set(repo_depot_files.keys()))
            self.assertEqual(extra_depot, [], f"Stale extra depot files in tar.gz: {extra_depot}")

            for tname, m in sorted(members.items()):
                if tname.endswith((".txt", ".md", ".ini", ".json")):
                    txt = tf.extractfile(m).read().decode("utf-8", errors="replace")
                    if tname.startswith("Depots/777001_1001/") and tname.endswith(".json"):
                        obj = json.loads(txt)
                        if "LanguagesValues" in obj:
                            lv = obj["LanguagesValues"]
                            stale_violations.extend(self._scan_text(f"tar:{tname}[EN]", lv[0] or "", True))
                            stale_violations.extend(self._scan_text(f"tar:{tname}[RU]", lv[3] or "", True))
                        elif "Description" in obj and isinstance(obj["Description"], str):
                            stale_violations.extend(self._scan_text(f"tar:{tname}", obj["Description"], True))
                    else:
                        stale_violations.extend(self._scan_text(f"tar:{tname}", txt, False))

        self.assertEqual(
            stale_violations,
            [],
            "Stale text inside Linux tar.gz:\n" + "\n".join(stale_violations),
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
