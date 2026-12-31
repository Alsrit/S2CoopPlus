#!/usr/bin/env python3
"""Schema, cross-reference, spec-driven, and DepotSelection validation for S2CoopPlus v1.2 (777001_1001)."""

import glob
import json
import os
import re
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEPOT_ROOT = REPO_ROOT / "depot" / "777001_1001"
DEPOT_DIR = DEPOT_ROOT / "Configurations"
EVENTS_SPEC_PATH = DEPOT_ROOT / "S2CoopPlus_events.json"
MODIFIERS_SPEC_PATH = DEPOT_ROOT / "modifiers_spec.json"

GAME_DIR = Path(
    os.environ.get(
        "SYNTHETIK2_GAME_DIR",
        "/home/vaniab/Games/SteamLibrary/steamapps/common/SYNTHETIK 2",
    )
)
SCHEMA_DIR = GAME_DIR / "Synthetik2_Data" / "ConfigSchemasAndExamples" / "Schema"
OFFICIAL_0_0_DIR = (
    GAME_DIR
    / "Synthetik2_Data"
    / "Content"
    / "Official Depots"
    / "0_0"
    / "Configurations"
)
APPDATA_DIR = Path(
    os.environ.get(
        "SYNTHETIK2_APPDATA_DIR",
        "/home/vaniab/Games/SteamLibrary/steamapps/compatdata/1471410/pfx/drive_c/users/steamuser/AppData/LocalLow/FlowFire/Synthetik2",
    )
)

BANNED_0_0_IDS = {
    1137296146: "Scrap currency (0_0_1137296146)",
    1900740015: "Data currency (0_0_1900740015)",
    500727718: "ExcludedFromGame unit (0_0_500727718)",
    720809256: "ExcludedFromGame config (0_0_720809256)",
    2124044515: "Unused 0_0 stat (0_0_2124044515)",
    1361505035: "Broken Player Down Attack Wave (0_0_1361505035)",
    1390471232: "Broken Assassin Wave (0_0_1390471232)",
    394419098: "Zero-dropping Taser Rotor Drone (0_0_394419098)",
    802395881: "Zero-dropping Ball Defender (0_0_802395881)",
}

BANNED_RESULT_TYPES = (
    "ToggleHeadhuntModePlayers",
    "OpenAllLevelDoors",
)

VALID_EXEC_SCOPES = {"LOCAL_ALL_PEERS", "HOST_ONLY_WORLD_SPAWN"}
SPRITE_RESOURCE_TYPES = {
    55, 57, 61, 66, 67, 68, 69, 70, 71, 72, 73,
    74, 75, 76, 79, 80, 81, 82, 83, 84, 85,
}
VALID_TARGET_POLICIES = {
    "ALL_PLAYERS",
    "LIVING_PLAYERS",
    "PRIMARY_LOWEST_HP",
    "OVERHEAT_PLAYER",
    "HOST_RANDOM_LIVING",
}
VALID_LOCAL_TARGET_POLICIES = {"ALL_PLAYERS", "LIVING_PLAYERS", "TARGET_ENTITY"}


def resolve_ref(root_schema: dict, ref: str) -> dict:
    if ref in root_schema.get("definitions", {}):
        return root_schema["definitions"][ref]

    def walk(node):
        if isinstance(node, dict):
            if node.get("$id") == ref and len(node) > 1:
                return node
            for v in node.values():
                hit = walk(v)
                if hit is not None:
                    return hit
        elif isinstance(node, list):
            for item in node:
                hit = walk(item)
                if hit is not None:
                    return hit
        return None

    found = walk(root_schema)
    if found is None:
        raise KeyError(f"Unresolved schema $ref: {ref}")
    return found


def check_type(value, expected) -> bool:
    if isinstance(expected, list):
        return any(check_type(value, t) for t in expected)
    if expected == "null":
        return value is None
    if expected == "boolean":
        return isinstance(value, bool)
    if expected == "integer":
        return isinstance(value, int) and not isinstance(value, bool)
    if expected == "number":
        return isinstance(value, (int, float)) and not isinstance(value, bool)
    if expected == "string":
        return isinstance(value, str)
    if expected == "array":
        return isinstance(value, list)
    if expected == "object":
        return isinstance(value, dict)
    return True


def validate_against_schema(value, schema: dict, root_schema: dict, path: str = "$") -> list:
    errors = []
    if "$ref" in schema:
        schema = resolve_ref(root_schema, schema["$ref"])

    if "type" in schema:
        if not check_type(value, schema["type"]):
            errors.append(f"{path}: expected type {schema['type']}, got {type(value).__name__}")
            return errors

    if value is None:
        return errors

    if "enum" in schema and value not in schema["enum"]:
        errors.append(f"{path}: value {value!r} not in enum {schema['enum']}")

    if isinstance(value, dict):
        props = schema.get("properties", {})
        for req in schema.get("required", []):
            if req not in value:
                errors.append(f"{path}: missing required property {req!r}")
        if schema.get("additionalProperties") is False:
            for k in value:
                if k == "$type":
                    continue
                if k not in props:
                    errors.append(f"{path}: unexpected additionalProperty {k!r}")
        for k, v in value.items():
            if k in props:
                errors.extend(validate_against_schema(v, props[k], root_schema, f"{path}.{k}"))

    elif isinstance(value, list) and "items" in schema:
        for idx, item in enumerate(value):
            errors.extend(validate_against_schema(item, schema["items"], root_schema, f"{path}[{idx}]"))

    return errors


def collect_depot_refs(obj, path: str = "$") -> list:
    refs = []
    if isinstance(obj, dict):
        if "_idInDepot" in obj and isinstance(obj.get("_idInDepot"), int):
            dep = obj.get("_depotID") or {}
            refs.append((path, dep.get("CreatorID", 0), dep.get("ID", 0), obj["_idInDepot"]))
        for k, v in obj.items():
            refs.extend(collect_depot_refs(v, f"{path}.{k}"))
    elif isinstance(obj, list):
        for i, v in enumerate(obj):
            refs.extend(collect_depot_refs(v, f"{path}[{i}]"))
    return refs


def collect_all_types(obj) -> list:
    types = []
    if isinstance(obj, dict):
        t = obj.get("$type")
        if isinstance(t, str):
            types.append(t)
        for v in obj.values():
            types.extend(collect_all_types(v))
    elif isinstance(obj, list):
        for v in obj:
            types.extend(collect_all_types(v))
    return types


def get_stat_mod_pairs(action_data: dict) -> dict:
    pairs = {}
    for path in action_data.get("Paths") or []:
        for res in path.get("Results") or []:
            if isinstance(res, dict) and "ModifyStat" in res.get("$type", ""):
                for sm in res.get("StatsToModify") or []:
                    sid = (sm.get("Stat") or {}).get("_idInDepot")
                    if isinstance(sid, int):
                        pairs[sid] = sm.get("Value") or {}
    return pairs


class TestDepotValidation(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        assert EVENTS_SPEC_PATH.is_file(), f"Missing {EVENTS_SPEC_PATH}"
        assert MODIFIERS_SPEC_PATH.is_file(), f"Missing {MODIFIERS_SPEC_PATH}"
        cls.events_spec = json.loads(EVENTS_SPEC_PATH.read_text(encoding="utf-8"))
        cls.modifiers_spec = json.loads(MODIFIERS_SPEC_PATH.read_text(encoding="utf-8"))

        cls.schemas = {}
        schema_names = (
            "DifficultyModifierConfig.json",
            "ActionConfiguration.json",
            "LocalizationTermConfiguration.json",
            "HeadhuntWaveEventConfiguration.json",
            "CompendiumConfiguration.json",
            "CategoryConfig.json",
        )
        cls.has_game_schemas = SCHEMA_DIR.is_dir() and all((SCHEMA_DIR / n).is_file() for n in schema_names)
        if cls.has_game_schemas:
            for name in schema_names:
                p = SCHEMA_DIR / name
                cls.schemas[name] = json.loads(p.read_text(encoding="utf-8"))

        cls.official_ids = set()
        cls.official_config_states = {}
        cls.official_entities = {}
        cls.official_assets = {}
        cls.has_official_0_0 = OFFICIAL_0_0_DIR.is_dir()
        if cls.has_official_0_0:
            for p in glob.glob(str(OFFICIAL_0_0_DIR / "**" / "*.json"), recursive=True):
                data = json.loads(Path(p).read_text(encoding="utf-8"))
                rid = (data.get("ResourceID") or {}).get("_idInDepot")
                if isinstance(rid, int):
                    cls.official_ids.add(rid)
                    cls.official_config_states[rid] = data.get("ConfigState")
                    if Path(p).parent.name == "GameEntity":
                        cls.official_entities[rid] = data
                    elif Path(p).parent.name == "Asset":
                        cls.official_assets[rid] = data
            assert len(cls.official_ids) > 1000, "Failed to index Official Depots 0_0 configurations"

        cls.custom_configs = {}
        cls.custom_by_id = {}
        cls.actions_by_id = {}
        cls.modifiers_by_id = {}
        cls.waves_by_id = {}
        cls.locs_by_id = {}
        cls.compendiums_by_id = {}
        cls.categories_by_id = {}
        for p in sorted(DEPOT_DIR.glob("*/*.json")):
            data = json.loads(p.read_text(encoding="utf-8"))
            cls.custom_configs[p] = data
            rid = (data.get("ResourceID") or {}).get("_idInDepot")
            if isinstance(rid, int):
                cls.custom_by_id[rid] = (p, data)
                folder = p.parent.name
                if folder == "Action":
                    cls.actions_by_id[rid] = data
                elif folder == "DifficultyModifierConfig":
                    cls.modifiers_by_id[rid] = data
                elif folder == "HeadhuntWaveEvent":
                    cls.waves_by_id[rid] = data
                elif folder == "LocalizationTerm":
                    cls.locs_by_id[rid] = data
                elif folder == "Compendium":
                    cls.compendiums_by_id[rid] = data
                elif folder == "CategoryConfig":
                    cls.categories_by_id[rid] = data

    def test_manifest_valid(self):
        manifest_path = DEPOT_DIR / "777001_1001.json"
        self.assertTrue(manifest_path.is_file(), f"Missing manifest {manifest_path}")
        m = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(m.get("$type"), "FlowFire.Framework.AssetManagement.Depot, Framework")
        self.assertEqual(m.get("Name"), "S2CoopPlus")
        self.assertEqual(m.get("DepotType"), 3)
        self.assertEqual(
            m.get("DepotID"),
            {
                "$type": "FlowFire.Framework.AssetManagement.DepotID, Framework",
                "CreatorID": 777001,
                "ID": 1001,
            },
        )
        gv = m.get("GameVersion", {})
        self.assertEqual(gv.get("Minor"), 21)
        self.assertEqual(gv.get("Build"), 499)
        deps = m.get("Dependencies", [])
        self.assertTrue(
            any(d.get("CreatorID") == 0 and d.get("ID") == 0 for d in deps),
            "Manifest must declare dependency on 0_0",
        )
        desc = m.get("Description", "")
        self.assertIsInstance(desc, str)
        self.assertTrue(desc.strip(), "Manifest Description must be non-empty")
        banned_manifest_re = re.compile(
            r"(?:\bии\b|без\s+ии|\bai\b|\bllm\b|non[- ]ai|zero[- ]ai|"
            r"процедурн|procedural|детерминирован|deterministic|"
            r"\bmod\b|modded|\bмод(?:а|ы|ов|е|у|ом)?\b|—|!)",
            re.IGNORECASE,
        )
        m_hit = banned_manifest_re.search(desc)
        self.assertIsNone(
            m_hit,
            f"Manifest Description contains banned meta/AI term: {m_hit.group(0)!r}" if m_hit else "",
        )

    def test_depot_selection_compatibility(self):
        real_sel_path = APPDATA_DIR / "DepotSelection.json"
        if not real_sel_path.is_file():
            self.skipTest(f"Local DepotSelection.json not found at {real_sel_path}")
        real_sel = json.loads(real_sel_path.read_text(encoding="utf-8"))
        self.assertEqual(
            real_sel.get("$type"),
            "FlowFire.Framework.AssetManagement.Depots.DepotSelectorModel, Framework",
        )
        self.assertIsInstance(real_sel.get("SelectedDepots"), list)

        entry = {
            "$type": "FlowFire.Framework.AssetManagement.Depots.DepotSelection, Framework",
            "ID": {
                "$type": "FlowFire.Framework.AssetManagement.DepotID, Framework",
                "CreatorID": 777001,
                "ID": 1001,
            },
            "DepotName": "S2CoopPlus",
            "Selected": True,
            "Valid": True,
            "LoadedLocationType": 20,
        }
        self.assertEqual(entry["ID"]["CreatorID"], 777001)
        self.assertEqual(entry["ID"]["ID"], 1001)
        self.assertEqual(entry["LoadedLocationType"], 20)

    def test_specs_single_source_of_truth(self):
        # 1. S2CoopPlus_events.json (30 events)
        self.assertEqual(self.events_spec.get("schema_version"), 1)
        self.assertEqual(self.events_spec.get("depot_creator_id"), 777001)
        self.assertEqual(self.events_spec.get("depot_id"), 1001)
        events = self.events_spec.get("events")
        self.assertIsInstance(events, list)
        self.assertEqual(len(events), 30, f"Expected 30 events in S2CoopPlus_events.json, got {len(events)}")

        seen_eids = set()
        seen_codes = set()
        seen_action_subids = set()
        events_by_id = {}
        for ev in events:
            eid = ev["id"]
            self.assertNotIn(eid, seen_eids, f"Duplicate event id {eid}")
            seen_eids.add(eid)
            events_by_id[eid] = ev
            code = ev["code_name"]
            self.assertNotIn(code, seen_codes, f"Duplicate code_name {code}")
            seen_codes.add(code)
            self.assertIn(ev["exec_scope"], VALID_EXEC_SCOPES, f"{code}: invalid exec_scope")
            self.assertIn(ev["target_policy"], VALID_TARGET_POLICIES, f"{code}: invalid target_policy")
            self.assertIn(
                ev["local_target_policy"],
                VALID_LOCAL_TARGET_POLICIES,
                f"{code}: invalid local_target_policy",
            )
            self.assertGreater(float(ev["base_cooldown_sec"]), 0.0, f"{code}: base_cooldown_sec must be > 0")

            aid = ev["depot_action_subid"]
            self.assertNotIn(aid, seen_action_subids, f"Duplicate depot_action_subid {aid}")
            seen_action_subids.add(aid)
            self.assertIn(aid, self.actions_by_id, f"{code}: missing Action 777001_1001_{aid}")

            clid = int(ev.get("client_local_action_subid", 0))
            if clid > 0:
                self.assertIn(clid, self.actions_by_id, f"{code}: missing client_local Action 777001_1001_{clid}")
                # Client-local actions must NEVER spawn waves or entities (prevents co-op double spawns)
                for t in collect_all_types(self.actions_by_id[clid]):
                    self.assertNotIn("SpawnHeadhuntEvent", t, f"client_local Action {clid} must not SpawnHeadhuntEvent")
                    self.assertNotIn("SpawnGameEntity", t, f"client_local Action {clid} must not SpawnGameEntity")

            self.assertIn(ev["loc_title_subid"], self.locs_by_id, f"{code}: missing title loc {ev['loc_title_subid']}")
            self.assertIn(ev["loc_desc_subid"], self.locs_by_id, f"{code}: missing desc loc {ev['loc_desc_subid']}")

        self.assertEqual(seen_eids, set(range(1, 31)), "Event IDs must cover 1..30 contiguously")

        # Verify existing v1.1 21 events remain intact
        v11_events_expected = {
            1: ("EVT_CHAMBER_OVERPRESSURE", 101, 0, "LOCAL_ALL_PEERS", "ALL_PLAYERS", "ALL_PLAYERS", False, False, 42.0, 5, 321, 322),
            2: ("EVT_HUNTER_SQUAD", 102, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", True, False, 75.0, 5, 323, 324),
            3: ("EVT_ORBITAL_LOCK", 103, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", True, False, 75.0, 5, 325, 326),
            4: ("EVT_THERMAL_RUPTURE", 104, 0, "LOCAL_ALL_PEERS", "OVERHEAT_PLAYER", "TARGET_ENTITY", False, False, 28.0, 6, 327, 328),
            5: ("EVT_SHIELD_INTERFERENCE", 105, 0, "LOCAL_ALL_PEERS", "ALL_PLAYERS", "ALL_PLAYERS", False, False, 45.0, 5, 329, 330),
            6: ("EVT_CHASSIS_BREACH", 106, 134, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "LIVING_PLAYERS", False, True, 55.0, 7, 331, 332),
            7: ("EVT_RIGGED_DROP", 107, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "TARGET_ENTITY", False, False, 40.0, 6, 333, 334),
            8: ("EVT_GRID_BLACKOUT", 108, 135, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", False, False, 80.0, 5, 335, 336),
            9: ("EVT_ACIDIC_FALLOUT", 109, 0, "LOCAL_ALL_PEERS", "ALL_PLAYERS", "ALL_PLAYERS", False, False, 50.0, 5, 337, 338),
            10: ("EVT_SNIPER_OVERWATCH", 110, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", True, False, 75.0, 5, 339, 340),
            11: ("EVT_MAGAZINE_LOCK", 111, 0, "LOCAL_ALL_PEERS", "ALL_PLAYERS", "ALL_PLAYERS", False, False, 48.0, 5, 365, 366),
            12: ("EVT_SHOCK_ASSAULT", 112, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", True, False, 75.0, 5, 367, 368),
            13: ("EVT_PRIORITY_TARGET", 113, 131, "HOST_ONLY_WORLD_SPAWN", "HOST_RANDOM_LIVING", "TARGET_ENTITY", False, False, 75.0, 6, 601, 602),
            14: ("EVT_SUPPRESSION_PYLONS", 114, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", False, False, 75.0, 5, 603, 604),
            15: ("EVT_EXECUTION_WARRANT", 115, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", False, False, 100.0, 6, 605, 606),
            16: ("EVT_DOUBLE_FEED_SURGE", 116, 0, "LOCAL_ALL_PEERS", "ALL_PLAYERS", "ALL_PLAYERS", False, False, 55.0, 5, 607, 608),
            17: ("EVT_MORTAR_BARRAGE", 117, 132, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", False, False, 75.0, 5, 609, 610),
            18: ("EVT_CHRONO_RIFT", 118, 133, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", False, False, 85.0, 5, 611, 612),
            19: ("EVT_TOXIC_CONTAINMENT", 119, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", False, False, 85.0, 5, 613, 614),
            20: ("EVT_FIREBOX_AIRDROP", 120, 0, "HOST_ONLY_WORLD_SPAWN", "PRIMARY_LOWEST_HP", "ALL_PLAYERS", False, False, 80.0, 5, 615, 616),
            21: ("EVT_OPTICS_JAMMING", 121, 0, "LOCAL_ALL_PEERS", "ALL_PLAYERS", "ALL_PLAYERS", False, False, 60.0, 5, 617, 618),
        }
        for eid, exp in v11_events_expected.items():
            ev = events_by_id[eid]
            self.assertEqual(
                (
                    ev["code_name"],
                    ev["depot_action_subid"],
                    int(ev.get("client_local_action_subid", 0)),
                    ev["exec_scope"],
                    ev["target_policy"],
                    ev["local_target_policy"],
                    bool(ev.get("chaos_second_target")),
                    bool(ev.get("crisis_priority")),
                    float(ev["base_cooldown_sec"]),
                    int(ev["priority"]),
                    ev["loc_title_subid"],
                    ev["loc_desc_subid"],
                ),
                exp,
                f"v1.1 event {eid} parameters changed unexpectedly",
            )

        # 2. modifiers_spec.json (26 modifiers)
        self.assertEqual(self.modifiers_spec.get("schema_version"), 1)
        self.assertEqual(self.modifiers_spec.get("depot_creator_id"), 777001)
        self.assertEqual(self.modifiers_spec.get("depot_id"), 1001)
        mods = self.modifiers_spec.get("modifiers")
        self.assertIsInstance(mods, list)
        self.assertEqual(len(mods), 26, f"Expected 26 modifiers in modifiers_spec.json, got {len(mods)}")

        seen_mids = set()
        seen_slugs = set()
        mods_by_id = {}
        for mod in mods:
            mid = mod["id"]
            self.assertNotIn(mid, seen_mids, f"Duplicate modifier id {mid}")
            seen_mids.add(mid)
            mods_by_id[mid] = mod
            self.assertNotIn(mod["slug"], seen_slugs, f"Duplicate modifier slug {mod['slug']}")
            seen_slugs.add(mod["slug"])
            self.assertIn(mid, self.modifiers_by_id, f"Missing DifficultyModifierConfig 777001_1001_{mid}")
            for loc_key in ("name_loc_id", "desc_loc_id", "secdesc_loc_id"):
                self.assertIn(mod[loc_key], self.locs_by_id, f"Modifier {mid} missing {loc_key}={mod[loc_key]}")
            for aid in mod.get("player_action_ids", []) + mod.get("hostile_action_ids", []):
                self.assertIn(aid, self.actions_by_id, f"Modifier {mid} missing Action {aid}")

        expected_mids = set(range(201, 207)) | set(range(251, 271))
        self.assertEqual(seen_mids, expected_mids, f"Modifier IDs must match {sorted(expected_mids)}")

        # Verify existing v1.1 16 modifiers remain intact
        v11_mods_expected = {
            201: ("overclocked_arsenal", 0.25, [211], [212]),
            202: ("hyper_lethal_ballistics", 0.35, [213], [214]),
            203: ("chaos_protocol", 0.40, [215], [216]),
            204: ("credits_economy", 0.15, [217], [218]),
            205: ("coop_buddy_shield", 0.20, [219], [220]),
            206: ("armored_vanguard", 0.30, [221], [222]),
            251: ("hair_trigger_bolt", 0.30, [501], []),
            252: ("redline_cooling", 0.30, [502], []),
            253: ("ricochet_kickback", 0.25, [503], [504]),
            254: ("dead_stop", 0.35, [505], [506]),
            255: ("volatile_reactors", 0.35, [507], [508]),
            256: ("squad_tether", 0.30, [509], [510]),
            257: ("blood_tax", 0.35, [511], [512]),
            258: ("siphon_protocol", 0.40, [513], [514]),
            259: ("live_ordnance", 0.35, [515], [516]),
            260: ("tactical_scarcity", 0.35, [517], []),
        }
        for mid, (slug, mult, p_ids, h_ids) in v11_mods_expected.items():
            m = mods_by_id[mid]
            self.assertEqual(m["slug"], slug, f"v1.1 modifier {mid} slug changed")
            self.assertAlmostEqual(float(m["multiplier"]), mult, places=6, msg=f"v1.1 modifier {mid} multiplier changed")
            self.assertEqual(m["player_action_ids"], p_ids, f"v1.1 modifier {mid} player_action_ids changed")
            self.assertEqual(m["hostile_action_ids"], h_ids, f"v1.1 modifier {mid} hostile_action_ids changed")

    def test_schemas_and_unique_ids(self):
        seen_ids = {}
        folder_schema = {
            "DifficultyModifierConfig": "DifficultyModifierConfig.json",
            "Action": "ActionConfiguration.json",
            "LocalizationTerm": "LocalizationTermConfiguration.json",
            "HeadhuntWaveEvent": "HeadhuntWaveEventConfiguration.json",
            "Compendium": "CompendiumConfiguration.json",
            "CategoryConfig": "CategoryConfig.json",
        }
        all_config_files = sorted(DEPOT_DIR.glob("*/*.json"))
        self.assertEqual(len(all_config_files), len(self.custom_configs))
        for path, data in self.custom_configs.items():
            folder = path.parent.name
            self.assertIn(folder, folder_schema, f"Unexpected config folder: {folder}")
            if self.has_game_schemas:
                schema = self.schemas[folder_schema[folder]]
                errors = validate_against_schema(data, schema, schema)
                self.assertEqual(errors, [], f"Schema errors in {path.name}: {errors}")

            rid = data["ResourceID"]
            self.assertEqual(rid["_depotID"]["CreatorID"], 777001)
            self.assertEqual(rid["_depotID"]["ID"], 1001)
            id_in_depot = rid["_idInDepot"]
            self.assertNotIn(
                id_in_depot,
                seen_ids,
                f"Duplicate _idInDepot {id_in_depot} in {path} and {seen_ids.get(id_in_depot)}",
            )
            seen_ids[id_in_depot] = path
            self.assertEqual(data["ConfigState"], 1, f"{path.name} ConfigState must be 1")

            for t in collect_all_types(data):
                for banned_t in BANNED_RESULT_TYPES:
                    self.assertNotIn(banned_t, t, f"{path.name} uses forbidden result type {banned_t}")
        self.assertEqual(len(seen_ids), len(all_config_files), "Every config file must have a unique _idInDepot")

    def test_cross_references_resolve_and_no_excluded_0_0(self):
        custom_ids = {
            data["ResourceID"]["_idInDepot"]: path
            for path, data in self.custom_configs.items()
        }
        for path, data in self.custom_configs.items():
            for ref_path, cid, did, iid in collect_depot_refs(data):
                if cid == 777001 and did == 1001:
                    self.assertIn(
                        iid,
                        custom_ids,
                        f"{path.name} {ref_path}: dangling 777001_1001 ref {iid}",
                    )
                elif cid == 0 and did == 0:
                    self.assertNotIn(
                        iid,
                        BANNED_0_0_IDS,
                        f"{path.name} {ref_path}: forbidden {BANNED_0_0_IDS.get(iid)}",
                    )
                    if self.has_official_0_0:
                        self.assertIn(
                            iid,
                            self.official_ids,
                            f"{path.name} {ref_path}: dangling 0_0 ref {iid}",
                        )
                        self.assertNotEqual(
                            self.official_config_states.get(iid),
                            4,
                            f"{path.name} {ref_path}: references ExcludedFromGame (ConfigState==4) 0_0_{iid}",
                        )
                else:
                    self.fail(f"{path.name} {ref_path}: unexpected depot ({cid}_{did})")

    def test_headhunt_wave_events_all(self):
        required_keys = []
        if self.has_game_schemas:
            hw_schema = self.schemas["HeadhuntWaveEventConfiguration.json"]
            required_keys = hw_schema["required"]
            self.assertEqual(len(required_keys), 49, "Expected 49 required keys in HeadhuntWaveEventConfiguration")

        self.assertEqual(len(self.waves_by_id), 30, f"Expected 30 HeadhuntWaveEvents, got {len(self.waves_by_id)}")
        expected_wave_ids = set(range(401, 406)) | set(range(421, 431)) | set(range(461, 468)) | set(range(471, 479))
        self.assertEqual(
            set(self.waves_by_id.keys()),
            expected_wave_ids,
            f"HeadhuntWaveEvent IDs must match {sorted(expected_wave_ids)}",
        )

        wave_slots = ("FirstWave", "SecondWave", "ThirdWave", "FourthWave", "FifthWave")

        for hid, data in sorted(self.waves_by_id.items()):
            for k in required_keys:
                self.assertIn(k, data, f"HeadhuntWaveEvent {hid}.json missing required key {k!r}")

            self.assertEqual(data["ConfigState"], 1, f"{hid}.json ConfigState must be 1")
            prev = data.get("PreviewEntityConfiguration") or {}
            self.assertEqual(prev.get("_depotID", {}).get("CreatorID"), 0)
            self.assertEqual(prev.get("_depotID", {}).get("ID"), 0)
            self.assertEqual(
                prev.get("_idInDepot"),
                2111434976,
                f"{hid}.json must use PreviewEntityConfiguration 0_0_2111434976",
            )
            self.assertGreaterEqual(
                float(data["EntitySpawningPreviewDuration"]),
                2.0,
                f"{hid}.json EntitySpawningPreviewDuration must be >= 2.0",
            )
            self.assertGreater(float(data["StartDelay"]), 0.0, f"{hid}.json StartDelay must be > 0")
            self.assertGreaterEqual(
                float(data["SpawnPositionMaxSnapDistance"]),
                20.0,
                f"{hid}.json SpawnPositionMaxSnapDistance must be >= 20.0",
            )
            name_ref = data.get("Name") or {}
            self.assertIn(name_ref.get("_idInDepot"), self.locs_by_id, f"{hid}.json missing Name loc ref")

            any_wave_populated = False
            for slot in wave_slots:
                entities = data[f"Entities{slot}"]
                ranks = data[f"EntityRanks{slot}"]
                if entities:
                    any_wave_populated = True
                    self.assertIsInstance(ranks, list, f"{hid}.json EntityRanks{slot} must be a list")
                    self.assertEqual(
                        ranks,
                        [0, 1, 1],
                        f"{hid}.json EntityRanks{slot} must be exact 3-int [0, 1, 1], got {ranks!r}",
                    )
                    self.assertTrue(
                        all(type(x) is int for x in ranks),
                        f"{hid}.json EntityRanks{slot} must contain ints only",
                    )
                    for eref in entities:
                        edep = eref.get("_depotID") or {}
                        self.assertEqual((edep.get("CreatorID"), edep.get("ID")), (0, 0))
                        eid = eref.get("_idInDepot")
                        if self.has_official_0_0:
                            self.assertIn(eid, self.official_entities, f"{hid}.json unknown 0_0 GameEntity {eid}")
                            ent_cfg = self.official_entities[eid]
                            self.assertNotEqual(
                                ent_cfg.get("ConfigState"),
                                4,
                                f"{hid}.json spawns excluded (ConfigState==4) unit 0_0_{eid}",
                            )
                            drop_id = (ent_cfg.get("EntityDroppings") or {}).get("_idInDepot")
                            self.assertEqual(
                                drop_id,
                                1647650045,
                                f"{hid}.json unit 0_0_{eid} has EntityDroppings {drop_id}, expected 1647650045",
                            )
                            base_costs = ent_cfg.get("BaseCosts")
                            self.assertIsNotNone(base_costs, f"{hid}.json unit 0_0_{eid} missing BaseCosts")
                            self.assertGreaterEqual(
                                float(base_costs),
                                175.0,
                                f"{hid}.json unit 0_0_{eid} BaseCosts {base_costs} < 175",
                            )
                else:
                    self.assertIsNone(
                        ranks,
                        f"{hid}.json unused EntityRanks{slot} must be explicitly null, got {ranks!r}",
                    )

            self.assertTrue(any_wave_populated, f"{hid}.json must populate at least FirstWave")

        # Verify expected wave-clear Credits rewards and Wave 1 OnDeath explosion
        expected_after_w1 = {
            404: 411,
            421: 435,
            424: 434,
            425: 435,
            426: 433,
            427: 434,
            428: 441,
            429: 441,
            430: 442,
            461: 443,
            462: 446,
            464: 447,
            465: 899,
            466: 900,
            467: 901,
        }
        for hid, reward_aid in expected_after_w1.items():
            after_w1 = self.waves_by_id[hid].get("ActionsToSpawnOnPlayersAfterFirstWave") or []
            self.assertTrue(
                any(
                    isinstance(a, dict)
                    and (a.get("_depotID") or {}).get("CreatorID") == 777001
                    and (a.get("_depotID") or {}).get("ID") == 1001
                    and a.get("_idInDepot") == reward_aid
                    for a in after_w1
                ),
                f"{hid}.json must award 777001_1001_{reward_aid} in ActionsToSpawnOnPlayersAfterFirstWave",
            )

        # 463 (Signal Disruptor): awards Credits via construct OnDeath wrapper 445 -> 444
        w463 = self.waves_by_id[463]
        self.assertFalse(
            w463.get("ActionsToSpawnOnPlayersAfterFirstWave") or [],
            "463.json awards bounty via construct OnDeath 445->444 rather than AfterFirstWave",
        )
        construct_refs_129 = {
            (a.get("_depotID", {}).get("CreatorID"), a.get("_depotID", {}).get("ID"), a.get("_idInDepot"))
            for p in (self.actions_by_id[129].get("Paths") or [])
            for res in (p.get("Results") or [])
            if isinstance(res, dict) and "SpawnGameEntity" in res.get("$type", "")
            for a in (res.get("ActionsToSpawnOnEntities") or [])
            if isinstance(a, dict)
        }
        self.assertIn((777001, 1001, 445), construct_refs_129, "Action 129 must attach construct OnDeath 445")
        act445 = self.actions_by_id[445]
        self.assertTrue(
            any("OnDeath" in t for t in collect_all_types(act445)),
            "Action 445 must trigger on OnDeath",
        )
        spawn_444_ok = False
        for p in (act445.get("Paths") or []):
            for res in (p.get("Results") or []):
                if isinstance(res, dict) and "SpawnAction" in res.get("$type", ""):
                    target_types = [t.get("TargetType") for t in (res.get("Targets") or []) if isinstance(t, dict)]
                    action_ids = [a.get("_idInDepot") for a in (res.get("Actions") or []) if isinstance(a, dict)]
                    if 444 in action_ids and 17 in target_types:
                        spawn_444_ok = True
        self.assertTrue(spawn_444_ok, "Action 445 must SpawnAction(444) on TargetType 17 on construct death")

        # 423 (Execution Warrant): two-stage wave, W1 enemies get OnDeath blast 439, reward 436 strictly after W2
        w423 = self.waves_by_id[423]
        self.assertTrue(w423.get("EntitiesSecondWave"), "423.json must have SecondWave")
        self.assertTrue(
            any(isinstance(a, dict) and a.get("_idInDepot") == 439 for a in (w423.get("ActionsToSpawnOnEntitiesInFirstWave") or [])),
            "423.json must attach OnDeath blast 439 to FirstWave entities",
        )
        self.assertFalse(
            w423.get("ActionsToSpawnOnPlayersAfterFirstWave") or [],
            "423.json must not award bounty after FirstWave",
        )
        self.assertTrue(
            any(isinstance(a, dict) and a.get("_idInDepot") == 436 for a in (w423.get("ActionsToSpawnOnPlayersAfterSecondWave") or [])),
            "423.json must award bounty 436 in ActionsToSpawnOnPlayersAfterSecondWave",
        )

    def test_spawn_game_entity_navmesh_team_affiliation_and_v11_invariants(self):
        # 1. All event actions from S2CoopPlus_events.json
        spawn_wave_events = {}
        one_shot_delayed_actions = {114, 117, 118, 119, 120, 123, 124, 127, 128, 129, 130}

        for ev in self.events_spec["events"]:
            aid = ev["depot_action_subid"]
            act = self.actions_by_id[aid]
            has_spawn_in_main = False

            for path in act.get("Paths") or []:
                for res in path.get("Results") or []:
                    if not isinstance(res, dict):
                        continue
                    rtype = res.get("$type", "")

                    if "SpawnHeadhuntEvent" in rtype:
                        has_spawn_in_main = True
                        for _, cid, did, iid in collect_depot_refs(res):
                            if cid == 777001 and did == 1001 and iid in self.waves_by_id:
                                spawn_wave_events[aid] = iid
                            if cid == 0 and did == 0 and iid in (1361505035, 1390471232):
                                self.fail(f"Action {aid} references broken 0_0_{iid}")

                    if "SpawnGameEntity" in rtype:
                        has_spawn_in_main = True
                        ent = res.get("Entity") or {}
                        eid = ent.get("_idInDepot")
                        if eid in self.official_entities:
                            ent_cfg = self.official_entities[eid]
                            if (ent_cfg.get("EntityDroppings") or {}).get("_idInDepot") == 1647650045:
                                self.fail(f"Action {aid} spawns combat unit 0_0_{eid} via raw SpawnGameEntity")

                        self.assertEqual(
                            res.get("TeamAffiliation"),
                            2,
                            f"Action {aid} SpawnGameEntity 0_0_{eid} must use TeamAffiliation == 2",
                        )
                        self.assertIs(type(res.get("SpawnPosition")), int)
                        self.assertEqual(res.get("SpawnPosition"), 5, f"Action {aid} 0_0_{eid} SpawnPosition == 5")
                        self.assertIs(type(res.get("Fallback")), int)
                        self.assertEqual(res.get("Fallback"), 1, f"Action {aid} 0_0_{eid} Fallback == 1")
                        if eid == 1128644252:
                            self.assertIs(res.get("SkipNavMeshValidation"), True)
                        else:
                            self.assertIs(res.get("SnapToNavMesh"), True, f"Action {aid} 0_0_{eid} SnapToNavMesh == True")
                            self.assertIs(res.get("SkipNavMeshValidation"), False, f"Action {aid} 0_0_{eid} SkipNavMeshValidation == False")

            if has_spawn_in_main:
                self.assertEqual(
                    ev["exec_scope"],
                    "HOST_ONLY_WORLD_SPAWN",
                    f"Event {ev['code_name']} ({aid}) spawns entities/waves and MUST use HOST_ONLY_WORLD_SPAWN",
                )

            if aid in one_shot_delayed_actions:
                self.assertEqual(act.get("Charges"), 1, f"Action {aid} must have Charges == 1")
                self.assertEqual(act.get("MaxCharges"), 1, f"Action {aid} must have MaxCharges == 1")
                self.assertEqual(act.get("ChargesConsumedAmount"), 1, f"Action {aid} must have ChargesConsumedAmount == 1")
                delayed_paths = [
                    p for p in (act.get("Paths") or [])
                    if any("SpawnGameEntity" in r.get("$type", "") for r in (p.get("Results") or []) if isinstance(r, dict))
                ]
                self.assertEqual(len(delayed_paths), 1, f"Action {aid} must have exactly 1 delayed SpawnGameEntity path")
                dp = delayed_paths[0]
                self.assertIs(dp.get("IgnoreCharges"), False, f"Action {aid} delayed path must have IgnoreCharges == False")
                self.assertTrue(
                    any("DeleteSelfAction" in r.get("$type", "") for r in (dp.get("Results") or []) if isinstance(r, dict)),
                    f"Action {aid} delayed path must include DeleteSelfAction",
                )

        # Every Sector Event HeadhuntWaveEvent must be used by at least one event action;
        # Mimic ambush waves 465..467 are dispatched by Mimic Actions 896..898;
        # Rival Squad single-role waves 471..478 are dispatched by Trigger Actions 1011..1018.
        mimic_wave_ids = {465, 466, 467}
        rival_wave_ids = set(range(471, 479))
        self.assertEqual(
            set(spawn_wave_events.values()),
            set(self.waves_by_id.keys()) - mimic_wave_ids - rival_wave_ids,
        )
        for trig_aid, expected_wid in (
            (896, 465), (897, 466), (898, 467),
            (1011, 471), (1012, 472), (1013, 473), (1014, 474),
            (1015, 475), (1016, 476), (1017, 477), (1018, 478),
        ):
            self.assertIn(trig_aid, self.actions_by_id, f"Missing wave trigger Action {trig_aid}")
            trig_act = self.actions_by_id[trig_aid]
            spawned_waves = [
                iid
                for p in (trig_act.get("Paths") or [])
                for res in (p.get("Results") or [])
                if isinstance(res, dict) and "SpawnHeadhuntEvent" in res.get("$type", "")
                for _, cid, did, iid in collect_depot_refs(res)
                if cid == 777001 and did == 1001
            ]
            self.assertEqual(
                spawned_waves,
                [expected_wid],
                f"Trigger Action {trig_aid} must spawn HeadhuntWaveEvent {expected_wid}",
            )

        # 2. OnDeath enemy explosions (439 & 508) MUST use TeamAffiliation == 1, SpawnPosition == 7, SnapToNavMesh == False
        for aid in (439, 508):
            act = self.actions_by_id[aid]
            explosions = [
                res
                for p in (act.get("Paths") or [])
                for res in (p.get("Results") or [])
                if isinstance(res, dict) and "SpawnExplosion" in res.get("$type", "")
            ]
            self.assertTrue(explosions, f"Action {aid} must contain SpawnExplosion")
            for ex in explosions:
                self.assertEqual(ex.get("TeamAffiliation"), 1, f"Action {aid} OnDeath SpawnExplosion must use TeamAffiliation == 1")
                self.assertEqual(ex.get("SpawnPosition"), 7, f"Action {aid} OnDeath SpawnExplosion must use SpawnPosition == 7")
                self.assertIs(ex.get("SnapToNavMesh"), False, f"Action {aid} OnDeath SpawnExplosion must use SnapToNavMesh == False")

        # 3. Specific scale & engine-safety invariants from final review
        # 116 (Double-Feed Surge): ExtraShotChance Flat == 65.0, BodyRecoilMultiplier Flat == 2.5
        s116 = get_stat_mod_pairs(self.actions_by_id[116])
        self.assertAlmostEqual(float(s116[394021260]["Flat"]), 65.0, places=6)
        self.assertAlmostEqual(float(s116[394021260]["Mod"]), 0.0, places=6)
        self.assertAlmostEqual(float(s116[1203162236]["Flat"]), 2.5, places=6)
        self.assertAlmostEqual(float(s116[1203162236]["Mod"]), 0.0, places=6)

        # 133 (Chrono Rift local): Charges Cooldown Reduction (488744870) Flat == 25.0
        s133 = get_stat_mod_pairs(self.actions_by_id[133])
        self.assertAlmostEqual(float(s133[488744870]["Flat"]), 25.0, places=6)
        self.assertAlmostEqual(float(s133[488744870]["Mod"]), 0.0, places=6)

        # 118 (Chrono Rift): Time Rift (0_0_443332668) attaches 0_0_1343013526 + 777001_1001_440 (12s DespawnGameEntity)
        rift_spawn = [
            res
            for p in (self.actions_by_id[118].get("Paths") or [])
            for res in (p.get("Results") or [])
            if isinstance(res, dict) and "SpawnGameEntity" in res.get("$type", "")
            and (res.get("Entity") or {}).get("_idInDepot") == 443332668
        ]
        self.assertEqual(len(rift_spawn), 1, "Action 118 must spawn Time Rift 0_0_443332668")
        attached = {(a["_depotID"]["CreatorID"], a["_depotID"]["ID"], a["_idInDepot"]) for a in rift_spawn[0].get("ActionsToSpawnOnEntities") or []}
        self.assertIn((0, 0, 1343013526), attached, "Time Rift must attach 0_0_1343013526")
        self.assertIn((777001, 1001, 440), attached, "Time Rift must attach 777001_1001_440 auto-despawn")
        self.assertTrue(
            any("DespawnGameEntity" in t for t in collect_all_types(self.actions_by_id[440])),
            "Action 440 must execute DespawnGameEntity",
        )

        # 131 (Priority Target local): uses verified 0_0_1282290419
        s131 = get_stat_mod_pairs(self.actions_by_id[131])
        self.assertIn(1282290419, s131, "Action 131 must use verified stat 0_0_1282290419")

        # 503 (Ricochet Kickback): BodyRecoilMultiplier Flat == 3.0
        s503 = get_stat_mod_pairs(self.actions_by_id[503])
        self.assertAlmostEqual(float(s503[1203162236]["Flat"]), 3.0, places=6)
        self.assertAlmostEqual(float(s503[1203162236]["Mod"]), 0.0, places=6)

        # 508 (Volatile Reactors): RandomPercentage == ConstantBoolOperand(true) with Chance=60.0, LuckScale=0.0
        p0_508 = self.actions_by_id[508]["Paths"][0]
        cc = p0_508.get("CenterCondition") or {}
        lh = cc.get("LHOperand") or {}
        rh = cc.get("RHOperand") or {}
        self.assertIn("RandomPercentage", lh.get("$type", ""))
        self.assertAlmostEqual(float(lh.get("Chance", 0.0)), 60.0, places=6)
        self.assertAlmostEqual(float(lh.get("LuckScale", -1.0)), 0.0, places=6)
        self.assertIn("ConstantBoolOperand", rh.get("$type", ""))
        self.assertIs(rh.get("Value"), True)

        # 511 (Blood Tax): flat +8 Credits & -45 Credits strictly with UseCurrencyGainStat == False
        curr_511 = [
            res
            for p in (self.actions_by_id[511].get("Paths") or [])
            for res in (p.get("Results") or [])
            if isinstance(res, dict) and "ModifyCurrency" in res.get("$type", "")
        ]
        self.assertEqual(len(curr_511), 2, "Action 511 must have +8 and -45 ModifyCurrency results")
        amounts_511 = sorted(float(c["Amount"]) for c in curr_511)
        self.assertEqual(amounts_511, [-45.0, 8.0])
        for c in curr_511:
            self.assertEqual((c.get("CurrencyConfig") or {}).get("_idInDepot"), 1010736343)
            self.assertIs(c.get("UseCurrencyGainStat"), False, "Blood Tax ModifyCurrency must set UseCurrencyGainStat=false")

    def test_difficulty_modifiers_requirements(self):
        spec_by_id = {m["id"]: m for m in self.modifiers_spec["modifiers"]}
        self.assertEqual(
            set(self.modifiers_by_id.keys()),
            set(spec_by_id.keys()),
            "DifficultyModifierConfig files on disk must match modifiers_spec.json 1-to-1",
        )

        mod_icon_ids = []
        for mid, spec in sorted(spec_by_id.items()):
            m = self.modifiers_by_id[mid]
            mult = float(spec["multiplier"])
            self.assertEqual(m["ConfigState"], 1)
            self.assertIs(m["UseDropMechanic"], False)
            self.assertAlmostEqual(m["AddedDifficultyMultiplier"], mult, places=6)
            self.assertAlmostEqual(m["AddedExperienceGainMultiplier"], mult, places=6)
            self.assertAlmostEqual(m["AddedOutgameCurrencyGainMultiplier"], mult, places=6)
            self.assertEqual(m["Name"]["_idInDepot"], spec["name_loc_id"])
            self.assertEqual(m["Description"]["_idInDepot"], spec["desc_loc_id"])
            self.assertIsNotNone(m["SecondayDescription"], f"Modifier {mid} missing SecondayDescription")
            self.assertEqual(m["SecondayDescription"]["_idInDepot"], spec["secdesc_loc_id"])

            mod_icon = m.get("Icon") or {}
            self.assertEqual((mod_icon.get("_depotID") or {}).get("CreatorID"), 0)
            self.assertEqual((mod_icon.get("_depotID") or {}).get("ID"), 0)
            mod_icon_id = mod_icon.get("_idInDepot")
            self.assertEqual(
                mod_icon_id,
                spec["icon_0_0_id"],
                f"Modifier {mid} DifficultyModifierConfig Icon {mod_icon_id} != modifiers_spec icon_0_0_id {spec['icon_0_0_id']}",
            )
            self.assertNotIn(mod_icon_id, BANNED_0_0_IDS)
            if self.has_official_0_0:
                self.assertIn(
                    mod_icon_id,
                    self.official_assets,
                    f"Modifier {mid} Icon 0_0_{mod_icon_id} must resolve to an official 0_0 AssetConfiguration",
                )
                mod_asset = self.official_assets[mod_icon_id]
                self.assertEqual(
                    mod_asset.get("Type"),
                    43,
                    f"Modifier {mid} Icon 0_0_{mod_icon_id} must have Type == 43",
                )
                self.assertEqual(
                    mod_asset.get("SourceType"),
                    2,
                    f"Modifier {mid} Icon 0_0_{mod_icon_id} must have SourceType == 2",
                )
            mod_icon_ids.append(mod_icon_id)

            player_ids = [a["_idInDepot"] for a in (m.get("ActionsOnlyPlayers") or [])]
            hostile_ids = [a["_idInDepot"] for a in (m.get("ActionsPlayerHostileTeams") or [])]
            self.assertEqual(player_ids, spec["player_action_ids"], f"Modifier {mid} player_action_ids mismatch")
            self.assertEqual(hostile_ids, spec["hostile_action_ids"], f"Modifier {mid} hostile_action_ids mismatch")

            name_term = self.locs_by_id[spec["name_loc_id"]]
            self.assertEqual(name_term["LanguagesValues"][0], spec["title_en"])
            self.assertEqual(name_term["LanguagesValues"][3], spec["title_ru"])

            sec_term = self.locs_by_id[spec["secdesc_loc_id"]]
            sec_en = sec_term["LanguagesValues"][0]
            sec_ru = sec_term["LanguagesValues"][3]
            self.assertIsInstance(sec_en, str)
            self.assertIsInstance(sec_ru, str)
            self.assertTrue(sec_en.strip(), f"Modifier {mid} missing EN SecondayDescription")
            self.assertTrue(sec_ru.strip(), f"Modifier {mid} missing RU SecondayDescription")
            self.assertLessEqual(
                len(sec_en),
                70,
                f"Modifier {mid} EN SecondayDescription exceeds 70 chars ({len(sec_en)}): {sec_en!r}",
            )
            self.assertLessEqual(
                len(sec_ru),
                80,
                f"Modifier {mid} RU SecondayDescription exceeds 80 chars ({len(sec_ru)}): {sec_ru!r}",
            )
            for lang, txt in (("EN", sec_en), ("RU", sec_ru)):
                sentences = [
                    s for s in re.split(r"(?<!\bмакс)\.(?:\s+|$)", txt.strip()) if s.strip()
                ]
                self.assertLessEqual(
                    len(sentences),
                    3,
                    f"Modifier {mid} {lang} SecondayDescription exceeds 3 sentences: {txt!r}",
                )

        self.assertEqual(len(mod_icon_ids), 26)
        self.assertEqual(
            len(set(mod_icon_ids)),
            26,
            f"All 26 difficulty modifiers must have unique icons, got {len(set(mod_icon_ids))}/26 unique",
        )

        # Validate Quiet Sector (269): +0%, icon 0_0_1426312791, empty actions, locs 817..819
        m269 = self.modifiers_by_id[269]
        spec269 = spec_by_id[269]
        self.assertEqual(spec269["slug"], "quiet_sector")
        self.assertEqual(spec269["title_en"], "Quiet Sector")
        self.assertAlmostEqual(float(spec269["multiplier"]), 0.0, places=6)
        self.assertEqual((m269["Icon"].get("_depotID") or {}).get("CreatorID"), 0)
        self.assertEqual((m269["Icon"].get("_depotID") or {}).get("ID"), 0)
        self.assertEqual(m269["Icon"].get("_idInDepot"), 1426312791)
        self.assertEqual(m269.get("ActionsOnlyPlayers"), [])
        self.assertEqual(m269.get("ActionsPlayerFriendlyTeams"), [])
        self.assertEqual(m269.get("ActionsPlayerHostileTeams"), [])
        self.assertEqual(m269.get("ActionsAllTeams"), [])
        self.assertEqual(m269["Name"]["_idInDepot"], 817)
        self.assertEqual(m269["Description"]["_idInDepot"], 818)
        self.assertEqual(m269["SecondayDescription"]["_idInDepot"], 819)

    def test_compendium_and_categories(self):
        # 1. CategoryConfig 841 (Sector Events) & 842 (Sector Modifiers)
        self.assertEqual(set(self.categories_by_id.keys()), {841, 842})
        for cat_id, loc_id in ((841, 823), (842, 824)):
            cat = self.categories_by_id[cat_id]
            self.assertEqual(cat.get("ConfigState"), 1)
            self.assertIsNone(cat.get("Parent"), f"CategoryConfig {cat_id} Parent must be None")
            self.assertEqual(cat.get("Values"), [], f"CategoryConfig {cat_id} Values must be []")
            name_ref = cat.get("Name") or {}
            self.assertEqual((name_ref.get("_depotID") or {}).get("CreatorID"), 777001)
            self.assertEqual((name_ref.get("_depotID") or {}).get("ID"), 1001)
            self.assertEqual(name_ref.get("_idInDepot"), loc_id)
            self.assertIn(loc_id, self.locs_by_id)

        # 2. Compendium 861 (Sector Events) & 862 (Sector Modifiers)
        self.assertEqual(set(self.compendiums_by_id.keys()), {861, 862})
        comp_icon_ids = []
        for comp_id, cat_id, name_loc, desc_loc in (
            (861, 841, 821, 825),
            (862, 842, 822, 826),
        ):
            comp = self.compendiums_by_id[comp_id]
            self.assertEqual(comp.get("ConfigState"), 1)
            self.assertIs(comp.get("UseTokens"), False, f"Compendium {comp_id} UseTokens must be False")
            self.assertEqual(comp.get("Token"), [], f"Compendium {comp_id} Token must be []")
            icon = comp.get("Icon") or {}
            self.assertEqual((icon.get("_depotID") or {}).get("CreatorID"), 0)
            self.assertEqual((icon.get("_depotID") or {}).get("ID"), 0)
            icon_id = icon.get("_idInDepot")
            self.assertNotIn(icon_id, BANNED_0_0_IDS)
            if self.has_official_0_0:
                self.assertIn(icon_id, self.official_ids, f"Compendium {comp_id} Icon must be valid 0_0 asset")
                self.assertIn(
                    icon_id,
                    self.official_assets,
                    f"Compendium {comp_id} Icon 0_0_{icon_id} must resolve to an official 0_0 AssetConfiguration",
                )
                asset_type = self.official_assets[icon_id].get("Type")
                self.assertNotEqual(
                    asset_type,
                    43,
                    f"Compendium {comp_id} Icon 0_0_{icon_id} uses Type 43 which is rejected by AssetManager.SpriteResourceTypes",
                )
                self.assertIn(
                    asset_type,
                    SPRITE_RESOURCE_TYPES,
                    f"Compendium {comp_id} Icon 0_0_{icon_id} has Type={asset_type!r}, expected one of {sorted(SPRITE_RESOURCE_TYPES)}",
                )
                self.assertEqual(
                    asset_type,
                    85,
                    f"Compendium {comp_id} Icon 0_0_{icon_id} must use Type == 85",
                )
            comp_icon_ids.append(icon_id)
            self.assertEqual((comp.get("Name") or {}).get("_idInDepot"), name_loc)
            self.assertEqual((comp.get("Description") or {}).get("_idInDepot"), desc_loc)
            self.assertIn(name_loc, self.locs_by_id)
            self.assertIn(desc_loc, self.locs_by_id)
            fc = comp.get("FilterCategories") or []
            self.assertEqual(len(fc), 1, f"Compendium {comp_id} must filter on 1 CategoryConfig")
            self.assertEqual((fc[0].get("_depotID") or {}).get("CreatorID"), 777001)
            self.assertEqual((fc[0].get("_depotID") or {}).get("ID"), 1001)
            self.assertEqual(fc[0].get("_idInDepot"), cat_id)
        self.assertEqual(len(set(comp_icon_ids)), 2, "Compendium tabs 861 and 862 must have distinct icons")

        def cat_ids(action_cfg: dict) -> list:
            out = []
            for c in action_cfg.get("Categories") or []:
                dep = c.get("_depotID") or {}
                if dep.get("CreatorID") == 777001 and dep.get("ID") == 1001:
                    out.append(c.get("_idInDepot"))
            return out

        # 3. All 30 event Actions (101..130) tagged with 841, unique Type 43 icons matching S2CoopPlus_events.json;
        #    local/helper actions (131..139, 431..447) NOT tagged with 841
        events_by_subid = {ev["depot_action_subid"]: ev for ev in self.events_spec["events"]}
        event_icon_ids = []
        for eid_act in range(101, 131):
            self.assertIn(eid_act, self.actions_by_id, f"Missing event Action {eid_act}")
            act = self.actions_by_id[eid_act]
            self.assertIn(841, cat_ids(act), f"Event Action {eid_act} missing Category 841")
            ev_paths = act.get("Paths")
            self.assertIsInstance(ev_paths, list, f"Event Action {eid_act} Paths must be a list")
            self.assertGreaterEqual(
                len(ev_paths),
                1,
                f"Event Action {eid_act} must have non-empty Paths for CreateTooltipInfo",
            )
            ev_spec = events_by_subid[eid_act]
            self.assertIn("icon_0_0_id", ev_spec, f"S2CoopPlus_events.json event {eid_act} missing icon_0_0_id")
            ev_icon = act.get("Icon") or {}
            self.assertEqual((ev_icon.get("_depotID") or {}).get("CreatorID"), 0)
            self.assertEqual((ev_icon.get("_depotID") or {}).get("ID"), 0)
            ev_icon_id = ev_icon.get("_idInDepot")
            self.assertEqual(
                ev_icon_id,
                ev_spec["icon_0_0_id"],
                f"Event Action {eid_act} Icon {ev_icon_id} != S2CoopPlus_events.json icon_0_0_id {ev_spec['icon_0_0_id']}",
            )
            self.assertNotIn(ev_icon_id, BANNED_0_0_IDS)
            if self.has_official_0_0:
                self.assertIn(
                    ev_icon_id,
                    self.official_assets,
                    f"Event Action {eid_act} Icon 0_0_{ev_icon_id} must resolve to an official 0_0 AssetConfiguration",
                )
                ev_asset = self.official_assets[ev_icon_id]
                self.assertEqual(ev_asset.get("Type"), 43, f"Event Action {eid_act} Icon 0_0_{ev_icon_id} must have Type == 43")
                self.assertEqual(ev_asset.get("SourceType"), 2, f"Event Action {eid_act} Icon 0_0_{ev_icon_id} must have SourceType == 2")
            event_icon_ids.append(ev_icon_id)
        self.assertEqual(
            len(set(event_icon_ids)),
            30,
            f"All 30 Sector Events (101..130) must have unique icons, got {len(set(event_icon_ids))}/30 unique",
        )
        for helper_act in list(range(131, 140)) + list(range(431, 448)) + list(range(896, 912)):
            if helper_act in self.actions_by_id:
                self.assertNotIn(
                    841,
                    cat_ids(self.actions_by_id[helper_act]),
                    f"Non-event Action {helper_act} must NOT be tagged with Category 841",
                )
                if helper_act >= 896:
                    self.assertNotIn(
                        842,
                        cat_ids(self.actions_by_id[helper_act]),
                        f"Chest/Mimic Action {helper_act} must NOT be tagged with Category 842",
                    )
                    self.assertEqual(
                        self.actions_by_id[helper_act].get("Categories"),
                        [],
                        f"Chest/Mimic Action {helper_act} must have Categories: []",
                    )

        # 4. All 26 modifier demo Actions (871..895 + 940 for 270) match modifiers 201..206, 251..270 in order
        ordered_mods = sorted(self.modifiers_spec["modifiers"], key=lambda m: m["id"])
        self.assertEqual(len(ordered_mods), 26)
        demo_icon_ids = []
        for idx, mod in enumerate(ordered_mods):
            demo_aid = 940 if mod["id"] == 270 else (871 + idx)
            self.assertIn(demo_aid, self.actions_by_id, f"Missing modifier demo Action {demo_aid}")
            act = self.actions_by_id[demo_aid]
            self.assertIn(842, cat_ids(act), f"Demo Action {demo_aid} missing Category 842")
            self.assertIs(act.get("HideInMainMenu"), True, f"Demo Action {demo_aid} HideInMainMenu must be True")
            self.assertEqual(act.get("ActionType"), 11, f"Demo Action {demo_aid} ActionType must be 11")
            demo_paths = act.get("Paths")
            self.assertIsInstance(demo_paths, list, f"Demo Action {demo_aid} Paths must be a list")
            self.assertGreaterEqual(
                len(demo_paths),
                1,
                f"Demo Action {demo_aid} must have >= 1 passive ActionPath so CreateTooltipInfo initializes",
            )
            for p_idx, path_obj in enumerate(demo_paths):
                self.assertIsInstance(path_obj, dict, f"Demo Action {demo_aid} Paths[{p_idx}] must be an object")
                self.assertEqual(
                    path_obj.get("Results"),
                    [],
                    f"Demo Action {demo_aid} Paths[{p_idx}].Results must be [] (zero gameplay side effects)",
                )
            icon = act.get("Icon") or {}
            self.assertEqual((icon.get("_depotID") or {}).get("CreatorID"), 0)
            self.assertEqual((icon.get("_depotID") or {}).get("ID"), 0)
            demo_icon_id = icon.get("_idInDepot")
            self.assertEqual(demo_icon_id, mod["icon_0_0_id"], f"Demo Action {demo_aid} Icon mismatch")
            if self.has_official_0_0:
                self.assertIn(demo_icon_id, self.official_assets, f"Demo Action {demo_aid} Icon missing in 0_0 Asset")
                demo_asset = self.official_assets[demo_icon_id]
                self.assertEqual(demo_asset.get("Type"), 43, f"Demo Action {demo_aid} Icon must have Type == 43")
                self.assertEqual(demo_asset.get("SourceType"), 2, f"Demo Action {demo_aid} Icon must have SourceType == 2")
            demo_icon_ids.append(demo_icon_id)
            self.assertEqual((act.get("Name") or {}).get("_idInDepot"), mod["name_loc_id"])
            self.assertEqual((act.get("Description") or {}).get("_idInDepot"), mod["desc_loc_id"])
            self.assertEqual((act.get("SecondayDescription") or {}).get("_idInDepot"), mod["secdesc_loc_id"])
        self.assertEqual(
            len(set(demo_icon_ids)),
            26,
            f"All 26 modifier demo Actions (871..895, 940) must have unique icons, got {len(set(demo_icon_ids))}/26 unique",
        )

    def test_credits_economy_and_bounty_rewards(self):
        # 217 (Credits Economy [Squad])
        s217 = get_stat_mod_pairs(self.actions_by_id[217])
        self.assertAlmostEqual(float(s217[1484611222]["Mod"]), 0.35, places=6)
        self.assertAlmostEqual(float(s217[1194891647]["Mod"]), 0.25, places=6)
        self.assertAlmostEqual(float(s217[153599829]["Mod"]), -0.10, places=6)

        # 221 (Armored Vanguard [Players]): Armor Penetration (559326214) uses Flat == 20.0
        s221 = get_stat_mod_pairs(self.actions_by_id[221])
        self.assertAlmostEqual(float(s221[559326214]["Flat"]), 20.0, places=6)
        self.assertAlmostEqual(float(s221[559326214]["Mod"]), 0.0, places=6)
        for lid in (317, 362):
            lv = self.locs_by_id[lid]["LanguagesValues"]
            en, ru = lv[0] or "", lv[3] or ""
            self.assertIn("+20 Armor Penetration", en)
            self.assertNotIn("+20% Armor Penetration", en)
            self.assertIn("+20 к бронебойности", ru)
            self.assertNotIn("+20% к бронебойности", ru)

        # All Credits reward actions (107, 411, 431..436, 441..444, 446, 447, 899..901) must award Credits 0_0_1010736343
        for aid, min_amt in (
            (107, 150.0),
            (411, 125.0),
            (431, 75.0),
            (432, 100.0),
            (433, 150.0),
            (434, 175.0),
            (435, 200.0),
            (436, 250.0),
            (441, 175.0),
            (442, 150.0),
            (443, 200.0),
            (444, 100.0),
            (446, 225.0),
            (447, 200.0),
            (899, 200.0),
            (900, 225.0),
            (901, 250.0),
            (951, 250.0),
        ):
            act = self.actions_by_id[aid]
            curr_results = [
                res
                for p in (act.get("Paths") or [])
                for res in (p.get("Results") or [])
                if isinstance(res, dict) and "ModifyCurrency" in res.get("$type", "")
            ]
            self.assertTrue(curr_results, f"Action {aid} must contain ModifyCurrency for Credits")
            for cr in curr_results:
                cid = (cr.get("CurrencyConfig") or {}).get("_idInDepot")
                self.assertEqual(cid, 1010736343, f"Action {aid} must award Credits 0_0_1010736343")
                self.assertIs(cr.get("UseCurrencyGainStat"), True, f"Action {aid} UseCurrencyGainStat must be True")
                self.assertGreaterEqual(float(cr.get("Amount", 0.0)), min_amt)

        # Buff/Stat chest actions 902..911 must grant pure ModifyStat upgrades with zero currency/Data/Scrap
        for buff_aid in range(902, 912):
            self.assertIn(buff_aid, self.actions_by_id, f"Missing Buff/Stat Action {buff_aid}")
            bact = self.actions_by_id[buff_aid]
            self.assertIs(bact.get("UniquePipeline"), False, f"Buff Action {buff_aid} UniquePipeline must be False to allow stacking")
            self.assertIs(bact.get("UseActionLifetime"), False, f"Buff Action {buff_aid} UseActionLifetime must be False")
            stats_map = get_stat_mod_pairs(bact)
            self.assertTrue(stats_map, f"Buff Action {buff_aid} must modify at least one stat")
            if self.has_official_0_0:
                for sid in stats_map:
                    self.assertIn(sid, self.official_ids, f"Buff Action {buff_aid} stat 0_0_{sid} missing in 0_0")
            for p in (bact.get("Paths") or []):
                for res in (p.get("Results") or []):
                    if isinstance(res, dict):
                        self.assertNotIn("ModifyCurrency", res.get("$type", ""), f"Buff Action {buff_aid} must not modify currency")

        # 530 (Bounty Protocol [Squad]): flat +12 Credits (UseCurrencyGainStat == False) via Operands.OnMultiKilled
        act530 = self.actions_by_id[530]
        multi_kill_curr_found = False
        for p in (act530.get("Paths") or []):
            lh_op = (p.get("LHCondition") or {}).get("LHOperand") or {}
            if lh_op.get("$type") == "FlowFire.Framework.Gameplay.Actions.Operands.OnMultiKilled, Framework":
                for res in (p.get("Results") or []):
                    if isinstance(res, dict) and "ModifyCurrency" in res.get("$type", ""):
                        self.assertEqual((res.get("CurrencyConfig") or {}).get("_idInDepot"), 1010736343)
                        self.assertAlmostEqual(float(res.get("Amount", 0.0)), 12.0, places=6)
                        self.assertIs(res.get("UseCurrencyGainStat"), False)
                        multi_kill_curr_found = True
        self.assertTrue(
            multi_kill_curr_found,
            "Action 530 must award flat 12 Credits (UseCurrencyGainStat=False) via Operands.OnMultiKilled",
        )

        # 518 (Plating Protocol [Squad]): ModifyCurrentPlating with integer Amount == 1
        act518 = self.actions_by_id[518]
        plating_results = [
            res
            for p in (act518.get("Paths") or [])
            for res in (p.get("Results") or [])
            if isinstance(res, dict) and res.get("$type") == "FlowFire.Framework.Gameplay.Actions.ModifyCurrentPlating, Framework"
        ]
        self.assertTrue(plating_results, "Action 518 must use ModifyCurrentPlating, Framework")
        for pr in plating_results:
            self.assertIs(type(pr.get("Amount")), int, "ModifyCurrentPlating Amount must be integer")
            self.assertEqual(pr.get("Amount"), 1)

    def test_localization_en_and_ru_complete(self):
        self.assertGreaterEqual(len(self.locs_by_id), 270, "Expected at least 270 LocalizationTerm files")
        for lid, d in sorted(self.locs_by_id.items()):
            lv = d["LanguagesValues"]
            self.assertEqual(len(lv), 40, f"loc_{lid} LanguagesValues must have length 40")
            self.assertIsInstance(lv[0], str)
            self.assertTrue(lv[0].strip(), f"loc_{lid} missing EN translation [0]")
            self.assertIsInstance(lv[3], str)
            self.assertTrue(lv[3].strip(), f"loc_{lid} missing RU translation [3]")


if __name__ == "__main__":
    unittest.main(verbosity=2)
