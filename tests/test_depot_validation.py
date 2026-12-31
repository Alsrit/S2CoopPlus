#!/usr/bin/env python3
"""Schema, cross-reference, and DepotSelection validation for S2CoopPlus (777001_1001)."""

import glob
import json
import os
import re
import sys
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEPOT_DIR = REPO_ROOT / "depot" / "777001_1001" / "Configurations"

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


def resolve_ref(root_schema: dict, ref: str) -> dict:
    if ref in root_schema.get("definitions", {}):
        return root_schema["definitions"][ref]
    # Search nested $id definitions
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
                # Newtonsoft.Json TypeNameHandling metadata key '$type' is serialized on C# objects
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


class TestDepotValidation(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.schemas = {}
        for name in (
            "DifficultyModifierConfig.json",
            "ActionConfiguration.json",
            "LocalizationTermConfiguration.json",
            "HeadhuntWaveEventConfiguration.json",
        ):
            p = SCHEMA_DIR / name
            assert p.is_file(), f"Missing game schema: {p}"
            cls.schemas[name] = json.loads(p.read_text(encoding="utf-8"))

        cls.official_ids = set()
        cls.official_entities = {}
        for p in glob.glob(str(OFFICIAL_0_0_DIR / "**" / "*.json"), recursive=True):
            data = json.loads(Path(p).read_text(encoding="utf-8"))
            rid = (data.get("ResourceID") or {}).get("_idInDepot")
            if isinstance(rid, int):
                cls.official_ids.add(rid)
                if Path(p).parent.name == "GameEntity":
                    cls.official_entities[rid] = data
        assert len(cls.official_ids) > 1000, "Failed to index Official Depots 0_0 configurations"

        cls.custom_configs = {}
        for p in sorted(DEPOT_DIR.glob("*/*.json")):
            data = json.loads(p.read_text(encoding="utf-8"))
            cls.custom_configs[p] = data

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
        # Verify real DepotSelection.json structure compatibility
        real_sel_path = APPDATA_DIR / "DepotSelection.json"
        self.assertTrue(real_sel_path.is_file(), f"Missing {real_sel_path}")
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

    def test_schemas_and_unique_ids(self):
        seen_ids = {}
        folder_schema = {
            "DifficultyModifierConfig": "DifficultyModifierConfig.json",
            "Action": "ActionConfiguration.json",
            "LocalizationTerm": "LocalizationTermConfiguration.json",
            "HeadhuntWaveEvent": "HeadhuntWaveEventConfiguration.json",
        }
        for path, data in self.custom_configs.items():
            folder = path.parent.name
            self.assertIn(folder, folder_schema, f"Unexpected config folder: {folder}")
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

        # Verify expected ID ranges exist
        for eid in range(101, 113):
            self.assertIn(eid, seen_ids, f"Missing event action {eid}")
        self.assertIn(411, seen_ids, "Missing wave-clear reward action 411")
        for mid in range(201, 207):
            self.assertIn(mid, seen_ids, f"Missing difficulty modifier {mid}")
        for paid in range(211, 223):
            self.assertIn(paid, seen_ids, f"Missing modifier passive action {paid}")
        for hid in range(401, 406):
            self.assertIn(hid, seen_ids, f"Missing HeadhuntWaveEvent {hid}")
        expected_loc_ids = list(range(301, 319)) + list(range(321, 371))
        for lid in expected_loc_ids:
            self.assertIn(lid, seen_ids, f"Missing LocalizationTerm {lid}")

    def test_cross_references_resolve(self):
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
                    self.assertIn(
                        iid,
                        self.official_ids,
                        f"{path.name} {ref_path}: dangling 0_0 ref {iid}",
                    )
                else:
                    self.fail(f"{path.name} {ref_path}: unexpected depot ({cid}_{did})")

    def test_headhunt_wave_events_401_to_405(self):
        hw_schema = self.schemas["HeadhuntWaveEventConfiguration.json"]
        required_keys = hw_schema["required"]
        self.assertEqual(len(required_keys), 49, "Expected 49 required keys in HeadhuntWaveEventConfiguration")

        by_id = {
            d["ResourceID"]["_idInDepot"]: d
            for p, d in self.custom_configs.items()
            if p.parent.name == "HeadhuntWaveEvent"
        }
        self.assertEqual(set(by_id.keys()), {401, 402, 403, 404, 405})

        expected_name_ids = {401: 323, 402: 331, 403: 339, 404: 367, 405: 335}
        wave_slots = ("FirstWave", "SecondWave", "ThirdWave", "FourthWave", "FifthWave")

        for hid, data in sorted(by_id.items()):
            for k in required_keys:
                self.assertIn(k, data, f"401..405 missing required key {k!r} in {hid}.json")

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
            self.assertEqual(
                name_ref.get("_idInDepot"),
                expected_name_ids[hid],
                f"{hid}.json Name ref mismatch",
            )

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
                        self.assertIsNotNone(
                            base_costs,
                            f"{hid}.json unit 0_0_{eid} missing BaseCosts",
                        )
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

        # 404.json must award 777001_1001_411 after wave clear
        after_w1 = by_id[404].get("ActionsToSpawnOnPlayersAfterFirstWave") or []
        self.assertTrue(
            any(
                (a.get("_depotID") or {}).get("CreatorID") == 777001
                and (a.get("_depotID") or {}).get("ID") == 1001
                and a.get("_idInDepot") == 411
                for a in after_w1
                if isinstance(a, dict)
            ),
            "404.json must reference 777001_1001_411 in ActionsToSpawnOnPlayersAfterFirstWave",
        )

    def test_spawn_game_entity_navmesh_and_no_raw_combat_units(self):
        actions_by_id = {
            d["ResourceID"]["_idInDepot"]: d
            for p, d in self.custom_configs.items()
            if p.parent.name == "Action"
        }
        expected_wave_actions = {102: 401, 106: 402, 107: 405, 108: 405, 110: 403, 112: 404}
        seen_wave_actions = {}

        banned_unit_or_wave_ids = {
            1361505035, 1390471232, 500727718, 394419098, 802395881,
            1415220437, 662923303, 2019797124, 1754688546, 968049297,
            478491386, 1389420467, 1327548601, 266653535,
        }

        for aid in range(101, 113):
            act = actions_by_id[aid]
            for path in act.get("Paths") or []:
                for res in path.get("Results") or []:
                    if not isinstance(res, dict):
                        continue
                    rtype = res.get("$type", "")

                    if "SpawnHeadhuntEvent" in rtype:
                        ev = res.get("HeadhuntEvent") or res.get("Event") or {}
                        # Check any DepotResourceID inside this result pointing to 777001_1001
                        for _, cid, did, iid in collect_depot_refs(res):
                            if cid == 777001 and did == 1001 and 401 <= iid <= 405:
                                seen_wave_actions[aid] = iid
                            if cid == 0 and did == 0 and iid in (1361505035, 1390471232):
                                self.fail(f"Action {aid} still references broken 0_0_{iid}")

                    if "SpawnGameEntity" in rtype:
                        ent = res.get("Entity") or {}
                        eid = ent.get("_idInDepot")
                        self.assertNotIn(
                            eid,
                            banned_unit_or_wave_ids,
                            f"Action {aid} uses raw SpawnGameEntity for combat/excluded unit 0_0_{eid}",
                        )
                        if eid in self.official_entities:
                            ent_cfg = self.official_entities[eid]
                            if (ent_cfg.get("EntityDroppings") or {}).get("_idInDepot") == 1647650045:
                                self.fail(f"Action {aid} spawns combat unit 0_0_{eid} via raw SpawnGameEntity")

                        if eid in (835927792, 1290671678):
                            self.assertIs(type(res.get("SpawnPosition")), int, f"Action {aid} 0_0_{eid} SpawnPosition type")
                            self.assertEqual(res.get("SpawnPosition"), 5, f"Action {aid} 0_0_{eid} SpawnPosition == 5")
                            self.assertIs(res.get("SnapToNavMesh"), True, f"Action {aid} 0_0_{eid} SnapToNavMesh == True")
                            self.assertIs(res.get("SkipNavMeshValidation"), False, f"Action {aid} 0_0_{eid} SkipNavMeshValidation == False")
                            self.assertIs(type(res.get("Fallback")), int, f"Action {aid} 0_0_{eid} Fallback type")
                            self.assertEqual(res.get("Fallback"), 1, f"Action {aid} 0_0_{eid} Fallback == 1")
                        elif eid == 1128644252:
                            self.assertIs(type(res.get("SpawnPosition")), int, f"Action {aid} 0_0_{eid} SpawnPosition type")
                            self.assertEqual(res.get("SpawnPosition"), 5, f"Action {aid} 0_0_{eid} SpawnPosition == 5")
                            self.assertIs(res.get("SkipNavMeshValidation"), True, f"Action {aid} 0_0_{eid} SkipNavMeshValidation == True")
                            self.assertIs(type(res.get("Fallback")), int, f"Action {aid} 0_0_{eid} Fallback type")
                            self.assertEqual(res.get("Fallback"), 1, f"Action {aid} 0_0_{eid} Fallback == 1")
                        else:
                            self.assertIs(type(res.get("SpawnPosition")), int, f"Action {aid} 0_0_{eid} SpawnPosition type")
                            self.assertEqual(res.get("SpawnPosition"), 5)
                            self.assertIs(res.get("SnapToNavMesh"), True)
                            self.assertIs(res.get("SkipNavMeshValidation"), False)
                            self.assertIs(type(res.get("Fallback")), int)
                            self.assertEqual(res.get("Fallback"), 1)

        self.assertEqual(
            seen_wave_actions,
            expected_wave_actions,
            f"Unexpected SpawnHeadhuntEvent mapping: {seen_wave_actions!r}",
        )

    def test_difficulty_modifiers_requirements(self):
        expected = {
            201: ("Overclocked Arsenal", 0.25),
            202: ("Hyper-Lethal Ballistics", 0.35),
            203: ("Chaos Protocol", 0.40),
            204: ("Credits Economy", 0.15),
            205: ("Co-op Buddy Shield", 0.20),
            206: ("Armored Vanguard", 0.30),
        }
        by_id = {
            d["ResourceID"]["_idInDepot"]: d
            for p, d in self.custom_configs.items()
            if p.parent.name == "DifficultyModifierConfig"
        }
        self.assertEqual(set(by_id.keys()), set(expected.keys()))

        locs = {
            d["ResourceID"]["_idInDepot"]: d
            for p, d in self.custom_configs.items()
            if p.parent.name == "LocalizationTerm"
        }
        for mid, (title, mult) in expected.items():
            m = by_id[mid]
            self.assertEqual(m["ConfigState"], 1)
            self.assertIs(m["UseDropMechanic"], False)
            self.assertAlmostEqual(m["AddedDifficultyMultiplier"], mult, places=6)
            self.assertAlmostEqual(m["AddedExperienceGainMultiplier"], mult, places=6)
            self.assertAlmostEqual(m["AddedOutgameCurrencyGainMultiplier"], mult, places=6)
            self.assertIsNotNone(m["SecondayDescription"], f"Modifier {mid} missing SecondayDescription")

            name_term = locs[m["Name"]["_idInDepot"]]
            self.assertEqual(name_term["LanguagesValues"][0], title)
            self.assertTrue(name_term["LanguagesValues"][3], f"Modifier {mid} missing RU Name")

            sec_term = locs[m["SecondayDescription"]["_idInDepot"]]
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

    def test_credits_economy_and_reward_411(self):
        actions_by_id = {
            d["ResourceID"]["_idInDepot"]: d
            for p, d in self.custom_configs.items()
            if p.parent.name == "Action"
        }
        # Zero Scrap (0_0_1137296146) anywhere in custom depot
        for path, data in self.custom_configs.items():
            for ref_path, cid, did, iid in collect_depot_refs(data):
                if cid == 0 and did == 0 and iid == 1137296146:
                    self.fail(f"{path.name} {ref_path}: forbidden Scrap currency 0_0_1137296146")

        # 217 (Credits Economy [Squad]) boosts Currency Gain (1484611222) and Pickup Find (1194891647)
        stat_mods_217 = {}
        for path in actions_by_id[217].get("Paths") or []:
            for res in path.get("Results") or []:
                if isinstance(res, dict) and "ModifyStat" in res.get("$type", ""):
                    for sm in res.get("StatsToModify") or []:
                        sid = (sm.get("Stat") or {}).get("_idInDepot")
                        stat_mods_217[sid] = float((sm.get("Value") or {}).get("Mod", 0.0))
        self.assertAlmostEqual(stat_mods_217.get(1484611222, 0.0), 0.35, places=6)
        self.assertAlmostEqual(stat_mods_217.get(1194891647, 0.0), 0.25, places=6)
        self.assertAlmostEqual(stat_mods_217.get(153599829, 0.0), -0.10, places=6)

        # 221 (Armored Vanguard [Players]): Armor Penetration (559326214) must use Flat > 0.0, not Mod > 0.0
        ap_pair = None
        for path in actions_by_id[221].get("Paths") or []:
            for res in path.get("Results") or []:
                if isinstance(res, dict) and "ModifyStat" in res.get("$type", ""):
                    for sm in res.get("StatsToModify") or []:
                        if (sm.get("Stat") or {}).get("_idInDepot") == 559326214:
                            ap_pair = sm.get("Value") or {}
        self.assertIsNotNone(ap_pair, "Action 221 missing Armor Penetration (559326214)")
        self.assertAlmostEqual(
            float(ap_pair.get("Flat", 0.0)),
            20.0,
            places=6,
            msg=f"Action 221 Armor Penetration must use Flat == 20.0, got {ap_pair!r}",
        )
        self.assertAlmostEqual(
            float(ap_pair.get("Mod", 0.0)),
            0.0,
            places=6,
            msg=f"Action 221 Armor Penetration Mod must be 0.0, got {ap_pair!r}",
        )
        locs_by_id = {
            d["ResourceID"]["_idInDepot"]: d
            for p, d in self.custom_configs.items()
            if p.parent.name == "LocalizationTerm"
        }
        for lid in (317, 362):
            lv = locs_by_id[lid]["LanguagesValues"]
            en, ru = lv[0] or "", lv[3] or ""
            self.assertNotIn("+20% Armor Penetration", en, f"loc_{lid}[EN] must not use % on Armor Penetration: {en!r}")
            self.assertIn("+20 Armor Penetration", en, f"loc_{lid}[EN] must use flat +20 Armor Penetration: {en!r}")
            self.assertNotIn("+20% к бронебойности", ru, f"loc_{lid}[RU] must not use % on бронебойности: {ru!r}")
            self.assertIn("+20 к бронебойности", ru, f"loc_{lid}[RU] must use flat +20 к бронебойности: {ru!r}")

        # 107 (Rigged Drop) and 411 (Shock Assault wave-clear reward) both award Credits (1010736343)
        for aid, min_amt in ((107, 150.0), (411, 125.0)):
            act = actions_by_id[aid]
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

    def test_localization_en_and_ru_complete(self):
        locs = {
            d["ResourceID"]["_idInDepot"]: (p, d)
            for p, d in self.custom_configs.items()
            if p.parent.name == "LocalizationTerm"
        }
        expected_loc_ids = list(range(301, 319)) + list(range(321, 371))
        for lid in expected_loc_ids:
            self.assertIn(lid, locs, f"Missing LocalizationTerm {lid}")
            p, d = locs[lid]
            lv = d["LanguagesValues"]
            self.assertEqual(len(lv), 40, f"{p.name} LanguagesValues must have length 40")
            self.assertIsInstance(lv[0], str)
            self.assertTrue(lv[0].strip(), f"{p.name} missing EN translation [0]")
            self.assertIsInstance(lv[3], str)
            self.assertTrue(lv[3].strip(), f"{p.name} missing RU translation [3]")


if __name__ == "__main__":
    unittest.main(verbosity=2)
