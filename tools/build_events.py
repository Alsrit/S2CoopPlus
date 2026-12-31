#!/usr/bin/env python3
"""Generator & validator for S2CoopPlus events (30 events) and their Depot 777001_1001 assets.

Single source of truth for:
- depot/777001_1001/S2CoopPlus_events.json (all 30 events: 12 baseline + 9 v1.1 + 9 v1.2)
- Updated co-op-safe split for baseline 106/108 + client-local actions 134/135
- Event Actions 113..130, client-local Actions 131..133, 136..139
- HeadhuntWaveEvents 421..430, 461..464
- Helper/reward/OnDeath/Despawn Actions 431..447
- LocalizationTerms 601..648, 715..754
"""

import json
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEPOT_ROOT = REPO_ROOT / "depot" / "777001_1001"
CONF_DIR = DEPOT_ROOT / "Configurations"
ACTION_DIR = CONF_DIR / "Action"
WAVE_DIR = CONF_DIR / "HeadhuntWaveEvent"
LOC_DIR = CONF_DIR / "LocalizationTerm"
EVENTS_JSON_PATH = DEPOT_ROOT / "S2CoopPlus_events.json"

CREATOR_ID = 777001
DEPOT_ID = 1001


def depot_ref(sub_id: int, creator: int = 0, depot: int = 0) -> dict:
    return {
        "$type": "FlowFire.Framework.AssetManagement.DepotResourceID, Framework",
        "_depotID": {
            "$type": "FlowFire.Framework.AssetManagement.DepotID, Framework",
            "CreatorID": creator,
            "ID": depot,
        },
        "_idInDepot": sub_id,
    }


def mod_ref(sub_id: int) -> dict:
    return depot_ref(sub_id, CREATOR_ID, DEPOT_ID)


def zero_pair() -> dict:
    return {
        "$type": "FlowFire.Framework.Helper.ModValuePair, Framework",
        "Flat": 0.0,
        "Mod": 0.0,
    }


def target_self(target_type: int = 0, use_range: bool = False, within_range: float = 0.0) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.TargetTypeWithRange, Framework",
        "TargetType": target_type,
        "UseRange": use_range,
        "WithinRange": within_range,
        "UseDirection": False,
        "Angle": 0.0,
        "Direction": 0,
        "ContainsCategoryValue": [],
        "FilterForActionOnEntity": False,
        "ActionOnEntity": None,
    }


def const_bool(val: bool = True) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ConstantBoolOperand, Framework",
        "IsConstantOperand": True,
        "Value": val,
    }


def const_float(val: float) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ConstantFloatOperand, Framework",
        "IsConstantOperand": True,
        "Value": float(val),
    }


def cond_eq(lh: dict, rh: dict) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.Condition, Framework",
        "LHOperand": lh,
        "RHOperand": rh,
        "Operator": {"$type": "FlowFire.Framework.Gameplay.Actions.EqualsOperator, Framework"},
        "Negated": False,
    }


def cond_gt(lh: dict, rh: dict) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.Condition, Framework",
        "LHOperand": lh,
        "RHOperand": rh,
        "Operator": {"$type": "FlowFire.Framework.Gameplay.Actions.BiggerThanOperator, Framework"},
        "Negated": False,
    }


def cond_always() -> dict:
    return cond_eq(const_bool(True), const_bool(True))


def make_path(
    path_type: int,
    results: list,
    lh_cond: dict = None,
    ignore_charges: bool = True,
    explanation: str = "",
) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActionPath, Framework",
        "LHCondition": lh_cond if lh_cond is not None else cond_always(),
        "FirstOperator": None,
        "CenterCondition": None,
        "SecondOperator": None,
        "RHCondition": None,
        "Results": results,
        "Type": path_type,
        "InputButtonState": 1,
        "IgnoreCharges": ignore_charges,
        "IgnoreCooldown": True,
        "IgnoreMulticastChance": True,
        "RandomResult": False,
        "ChannelingDuration": 0.0,
        "EditorPathExplanation": explanation,
        "TooltipSectionHeadline": None,
        "TooltipSectionDescription": None,
        "PassiveApplied": False,
        "PassiveConditionWasActiveBefore": False,
    }


def res_play_sound(clip_id: int, volume: float = 1.0) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActionResults.PlaySound, Framework",
        "AudioClip": [depot_ref(clip_id)],
        "Volume": volume,
        "MaxVoices": 3,
        "MinimumDistance": 10.0,
        "PitchMin": 1.0,
        "PitchMax": 1.0,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_show_particles(vfx_id: int, duration: float = 2.0) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActionResults.ShowParticles, Framework",
        "ParticleSystem": depot_ref(vfx_id),
        "RootTransformName": "",
        "Duration": duration,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_spawn_headhunt(wave_sub_id: int) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActionResults.SpawnHeadhuntEvent, Framework",
        "HeadhuntEvent": mod_ref(wave_sub_id),
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_spawn_entity(
    entity_0_0_id: int,
    amount: int = 1,
    min_dist: float = 10.0,
    max_dist: float = 18.0,
    actions_on_entities: list = None,
    team_affiliation: int = 2,
) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.SpawnGameEntity, Framework",
        "Entity": depot_ref(entity_0_0_id),
        "TeamAffiliation": team_affiliation,
        "AdditionalRankupChanceInPercent": 0.0,
        "FilterCategories": [],
        "ActionsToSpawnOnEntities": actions_on_entities or [],
        "Amount": amount,
        "SpawnPosition": 5,
        "MinDistance": float(min_dist),
        "MaxDistance": float(max_dist),
        "SnapToNavMesh": True,
        "SkipNavMeshValidation": False,
        "Fallback": 1,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_delete_self() -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.DeleteSelfAction, Framework",
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_despawn_entity() -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.DespawnGameEntity, Framework",
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_modify_stat(stats: list, duration: float, remove_on_delete: bool = True) -> dict:
    items = []
    for stat_id, flat, mod in stats:
        items.append({
            "$type": "FlowFire.Framework.Gameplay.Actions.StatModifyInstance, Framework",
            "Stat": depot_ref(stat_id),
            "Value": {
                "$type": "FlowFire.Framework.Helper.ModValuePair, Framework",
                "Flat": float(flat),
                "Mod": float(mod),
            },
        })
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyStat, Framework",
        "StatsToModify": items,
        "ScalingCoefficient": 0.0,
        "ShowInTooltip": True,
        "Duration": float(duration),
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": remove_on_delete,
    }


def res_modify_shield(amount: float) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyCurrentShield, Framework",
        "Amount": float(amount),
        "ShowInTooltip": True,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_modify_ammo_mag(amount: int) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyAmmoMagazine, Framework",
        "Amount": int(amount),
        "AmountIsPercentageOfMagazineSize": False,
        "OnlyOnActiveWeapon": True,
        "TakeItFromTheBackpack": False,
        "ScalingCoefficient": 0.0,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_disable_shooting(duration: float) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.DisableShooting, Framework",
        "Duration": float(duration),
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_screen_effect(effect_type: int, duration: float = 1.5, peak: float = 0.35) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActivateScreenEffect, Framework",
        "Type": int(effect_type),
        "Curve": {
            "$type": "FlowFire.Framework.AssetManagement.IngameEditor.Database.SerializableAnimationCurve, Framework",
            "length": 3,
            "keys": [
                {
                    "$type": "FlowFire.Framework.AssetManagement.IngameEditor.Database.SerializableKeyframe, Framework",
                    "time": 0.0,
                    "value": float(peak),
                    "inTangent": 0.5,
                    "outTangent": 0.0,
                },
                {
                    "$type": "FlowFire.Framework.AssetManagement.IngameEditor.Database.SerializableKeyframe, Framework",
                    "time": float(duration * 0.7),
                    "value": float(peak),
                    "inTangent": 0.0,
                    "outTangent": 0.0,
                },
                {
                    "$type": "FlowFire.Framework.AssetManagement.IngameEditor.Database.SerializableKeyframe, Framework",
                    "time": float(duration),
                    "value": 0.0,
                    "inTangent": 0.0,
                    "outTangent": 0.0,
                },
            ],
        },
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_modify_credits(amount: float, use_gain_stat: bool = True) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyCurrency, Framework",
        "CurrencyConfig": depot_ref(1010736343),
        "Amount": float(amount),
        "UseCurrencyGainStat": use_gain_stat,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def res_spawn_action(action_sub_id: int, target_type: int = 17) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.SpawnAction, Framework",
        "Actions": [mod_ref(action_sub_id)],
        "FilterCategories": [],
        "InheritPower": False,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self(target_type=target_type)],
        "RemoveResultOnActionDeletion": False,
    }


def res_spawn_explosion_enemy_death(ammo_0_0_id: int, mult: float = 0.8) -> dict:
    # Verified per #14 & 0_0_1155261727: TeamAffiliation=1 (OwnTeam of dying enemy),
    # SpawnPosition=7, SnapToNavMesh=false
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.SpawnExplosion, Framework",
        "Ammo": depot_ref(ammo_0_0_id),
        "DamageAndRadiusMultiplier": float(mult),
        "TeamAffiliation": 1,
        "SpawnPosition": 7,
        "MinDistance": 0.0,
        "MaxDistance": 0.0,
        "SnapToNavMesh": False,
        "SkipNavMeshValidation": False,
        "Fallback": 0,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target_self()],
        "RemoveResultOnActionDeletion": False,
    }


def make_action(
    sub_id: int,
    debug_name: str,
    name_loc_id: int,
    desc_loc_id: int,
    paths: list,
    is_debuff: bool = True,
    use_lifetime: bool = True,
    lifetime: float = 6.0,
    charges_consumed: int = 0,
    icon_id: int = 1715793369,
    remove_on_death: bool = True,
    compendium_category_ids: list = None,
    unique_pipeline: bool = True,
) -> dict:
    categories = [depot_ref(1911625277)] if is_debuff else []
    for cid in (compendium_category_ids or []):
        categories.append(mod_ref(cid))
    return {
        "$type": "FlowFire.Framework.AssetManagement.ActionConfiguration, Framework",
        "DebugName": debug_name,
        "ResourceID": mod_ref(sub_id),
        "ConfigState": 1,
        "Paths": paths,
        "ActionType": 4,
        "Rarity": 2,
        "IsDebuff": is_debuff,
        "CooldownDuration": 0.0,
        "MaxCharges": 1,
        "Charges": 1,
        "ChargesConsumedAmount": charges_consumed,
        "ChargesRechargeTime": 0.0,
        "ChargesRechargeTimeReduction": 0.0,
        "ChargesGrantedPerRecharge": 1,
        "ChargesFreeCostChance": 0.0,
        "RechargeChargesWhileInCooldown": False,
        "DestroyOnNoCharges": False,
        "UseActionLifetime": use_lifetime,
        "ActionLifetime": float(lifetime),
        "UseStacks": False,
        "StartingStacks": 0,
        "MaxStacks": 0,
        "CanBeUsedWhileStunned": True,
        "Icon": depot_ref(icon_id),
        "IconBackground": depot_ref(1034529390) if is_debuff else None,
        "ActionTechnology": None,
        "NoteDescription": None,
        "TypeDescription": depot_ref(1761897983) if is_debuff else None,
        "FeedbackAction": None,
        "IgnoreActionActivationUIEffects": False,
        "IgnoreAnyPathActivationUIEffects": False,
        "HideInActionBar": True,
        "ShowPopupOnGranted": False,
        "UniquePipeline": unique_pipeline,
        "ShowTooltipOnGranted": False,
        "HideInMainMenu": True,
        "RemoveResultsOnEntityDeath": remove_on_death,
        "Placeable": False,
        "PlaceablePrefabIndicator": None,
        "IconUpgrade": None,
        "Synergies": [],
        "CustomResultDescription": None,
        "AffectedActionsCategoriesText": None,
        "AffectedActionsCategories": [],
        "ActionStatScaling": [],
        "HideBonusValues": False,
        "MinicriticalChance": 0.0,
        "CriticalChance": 0.0,
        "DoubleOcurranceChance": 0.0,
        "TripleOcurranceChance": 0.0,
        "QuadrupleOcurranceChance": 0.0,
        "MulticastChance": 0.0,
        "NoCooldownChance": 0.0,
        "CooldownReduction": 0.0,
        "ActionResultDurationMultiplier": zero_pair(),
        "BuffEffectPower": zero_pair(),
        "DebuffEffectPower": zero_pair(),
        "BuffAmplification": zero_pair(),
        "BuffDuration": zero_pair(),
        "DebuffResistance": zero_pair(),
        "DebuffDuration": zero_pair(),
        "AdditionalBuyingCostInShop": [],
        "Name": mod_ref(name_loc_id),
        "Description": mod_ref(desc_loc_id),
        "SecondayDescription": None,
        "Thumbnail": None,
        "Categories": categories,
    }


def make_headhunt_wave(
    sub_id: int,
    debug_name: str,
    name_loc_id: int,
    min_dist: float,
    max_dist: float,
    first_wave_entities: list,
    actions_on_first_wave_entities: list = None,
    actions_after_first_wave: list = None,
    wait_first: bool = True,
    second_wave_entities: list = None,
    delay_second: float = 0.0,
    actions_after_second_wave: list = None,
    wait_second: bool = False,
    preview_dur: float = 2.5,
    start_delay: float = 1.5,
) -> dict:
    has_w2 = bool(second_wave_entities)
    return {
        "$type": "FlowFire.Framework.AssetManagement.Depots.ConfigurationTypes.GameplayEvents.HeadhuntWaveEventConfiguration, Framework",
        "DebugName": debug_name,
        "ResourceID": mod_ref(sub_id),
        "ConfigState": 1,
        "SpawnDistanceMin": float(min_dist),
        "SpawnDistanceMax": float(max_dist),
        "SpawnPositionMaxSnapDistance": 25.0,
        "SpawnAmountScalingPerAdditionalPlayer": 0.5,
        "PreviewEntityConfiguration": depot_ref(2111434976),
        "EntitySpawningPreviewDuration": float(preview_dur),
        "StartDelay": float(start_delay),
        "EntitiesFirstWave": [depot_ref(eid) for eid in first_wave_entities],
        "ActionsToSpawnOnEntitiesInFirstWave": [mod_ref(aid) for aid in (actions_on_first_wave_entities or [])],
        "EntityRanksFirstWave": [0, 1, 1],
        "ActionsToSpawnOnPlayersAfterFirstWave": [mod_ref(aid) for aid in (actions_after_first_wave or [])],
        "WaitUntilFirstWaveDied": wait_first,
        "SkipWaitingWhenFirstWaveDied": True,
        "DelaySecondWave": float(delay_second),
        "EntitiesSecondWave": [depot_ref(eid) for eid in (second_wave_entities or [])],
        "ActionsToSpawnOnEntitiesInSecondWave": [],
        "EntityRanksSecondWave": [0, 1, 1] if has_w2 else None,
        "ActionsToSpawnOnPlayersAfterSecondWave": [mod_ref(aid) for aid in (actions_after_second_wave or [])],
        "WaitUntilSecondWaveDied": wait_second,
        "SkipWaitingWhenSecondWaveDied": True,
        "DelayThirdWave": 0.0,
        "EntitiesThirdWave": [],
        "ActionsToSpawnOnEntitiesInThirdWave": [],
        "EntityRanksThirdWave": None,
        "ActionsToSpawnOnPlayersAfterThirdWave": [],
        "WaitUntilThirdWaveDied": False,
        "SkipWaitingWhenThirdWaveDied": True,
        "DelayFourthWave": 0.0,
        "EntitiesFourthWave": [],
        "ActionsToSpawnOnEntitiesInFourthWave": [],
        "EntityRanksFourthWave": None,
        "ActionsToSpawnOnPlayersAfterFourthWave": [],
        "WaitUntilFourthWaveDied": False,
        "SkipWaitingWhenFourthWaveDied": True,
        "DelayFifthWave": 0.0,
        "EntitiesFifthWave": [],
        "ActionsToSpawnOnEntitiesInFifthWave": [],
        "EntityRanksFifthWave": None,
        "WaitUntilFifthWaveDied": False,
        "SkipWaitingWhenFifthWaveDied": True,
        "ActionsToSpawnOnPlayersAfterFifthWave": [],
        "Name": mod_ref(name_loc_id),
        "Description": None,
        "SecondayDescription": None,
        "Thumbnail": None,
        "Categories": [],
    }


def make_loc(sub_id: int, debug_name: str, context: str, en: str, ru: str) -> dict:
    vals = [None] * 40
    vals[0] = en
    vals[3] = ru
    return {
        "$type": "FlowFire.Framework.AssetManagement.Depots.ConfigurationTypes.Localization.LocalizationTermConfiguration, Framework",
        "DebugName": debug_name,
        "ResourceID": mod_ref(sub_id),
        "ConfigState": 1,
        "EditorDisplayName": debug_name,
        "LocalizationUsage": 1,
        "TermContextDescription": context,
        "LanguagesValues": vals,
        "Name": None,
        "Description": None,
        "SecondayDescription": None,
        "Thumbnail": None,
        "Categories": [],
    }


# Complete 30-event registry (12 baseline + 9 v1.1 + 9 v1.2)
EVENTS_REGISTRY = {
    "schema_version": 1,
    "depot_creator_id": CREATOR_ID,
    "depot_id": DEPOT_ID,
    "events": [
        # --- 12 Baseline Events (1..12) ---
        {
            "id": 1,
            "code_name": "EVT_CHAMBER_OVERPRESSURE",
            "depot_action_subid": 101,
            "icon_0_0_id": 1889056255,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 321,
            "loc_desc_subid": 322,
            "title_en": "CHAMBER OVERPRESSURE",
            "desc_en": "Fire rate surges. Heat, recoil, and jam risk rise.",
            "title_ru": "ИЗБЫТОЧНОЕ ДАВЛЕНИЕ",
            "desc_ru": "Темп стрельбы выше. Оружие быстрее греется, сильнее бьёт и чаще клинит.",
            "base_cooldown_sec": 42.0,
            "priority": 5,
            "trigger": {
                "min_kills_10s": 5,
            },
        },
        {
            "id": 2,
            "code_name": "EVT_HUNTER_SQUAD",
            "depot_action_subid": 102,
            "icon_0_0_id": 1819671176,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": True,
            "crisis_priority": False,
            "loc_title_subid": 323,
            "loc_desc_subid": 324,
            "title_en": "HUNTER SQUAD",
            "desc_en": "Legion kill-team deployed to your sector.",
            "title_ru": "ОТРЯД ЗАЧИСТКИ",
            "desc_ru": "В сектор высажен карательный отряд Легиона.",
            "base_cooldown_sec": 75.0,
            "priority": 5,
            "trigger": {
                "timer_init_min": 40,
                "timer_init_max": 40,
                "timer_cd_min": 75,
                "timer_cd_max": 105,
                "any_of": [
                    {"min_terror": 1},
                    {"min_scaled_time": 65.0},
                ],
            },
        },
        {
            "id": 3,
            "code_name": "EVT_ORBITAL_LOCK",
            "depot_action_subid": 103,
            "icon_0_0_id": 1931284260,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": True,
            "crisis_priority": False,
            "loc_title_subid": 325,
            "loc_desc_subid": 326,
            "title_en": "ORBITAL LOCK",
            "desc_en": "Orbital beam locked onto your coordinates. Keep moving.",
            "title_ru": "ОРБИТАЛЬНЫЙ ЗАХВАТ",
            "desc_ru": "Орбитальный удар наведён на ваш квадрат. Смените позицию.",
            "base_cooldown_sec": 75.0,
            "priority": 5,
            "trigger": {
                "timer_init_min": 45,
                "timer_init_max": 70,
                "timer_cd_min": 75,
                "timer_cd_max": 110,
            },
        },
        {
            "id": 4,
            "code_name": "EVT_THERMAL_RUPTURE",
            "depot_action_subid": 104,
            "icon_0_0_id": 1291934022,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "OVERHEAT_PLAYER",
            "local_target_policy": "TARGET_ENTITY",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 327,
            "loc_desc_subid": 328,
            "title_en": "THERMAL RUPTURE",
            "desc_en": "Overheated weapon vents into armor and shield.",
            "title_ru": "ТЕРМИЧЕСКИЙ ПРОБОЙ",
            "desc_ru": "Перегрев оружия пробивает броню и срывает щит.",
            "base_cooldown_sec": 28.0,
            "priority": 6,
            "trigger": {
                "require_overheat": True,
            },
        },
        {
            "id": 5,
            "code_name": "EVT_SHIELD_INTERFERENCE",
            "depot_action_subid": 105,
            "icon_0_0_id": 1265989659,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 329,
            "loc_desc_subid": 330,
            "title_en": "SHIELD INTERFERENCE",
            "desc_en": "Close allies weaken shields and armor while boosting damage.",
            "title_ru": "ПОМЕХИ ЩИТАМ",
            "desc_ru": "Рядом с напарником слабеют щит и броня, но растёт урон.",
            "base_cooldown_sec": 45.0,
            "priority": 5,
            "trigger": {
                "min_players": 2,
                "coop_prox_sec": 5.0,
            },
        },
        {
            "id": 6,
            "code_name": "EVT_CHASSIS_BREACH",
            "depot_action_subid": 106,
            "icon_0_0_id": 718474524,
            "client_local_action_subid": 134,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "LIVING_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": True,
            "loc_title_subid": 331,
            "loc_desc_subid": 332,
            "title_en": "CHASSIS BREACH",
            "desc_en": "Low integrity detected. Hunters inbound, shield regen cut.",
            "title_ru": "ПРОБОЙ КОРПУСА",
            "desc_ru": "Корпус повреждён. Охотники на подходе, регенерация щита снижена.",
            "base_cooldown_sec": 55.0,
            "priority": 7,
            "trigger": {
                "require_crisis": True,
            },
        },
        {
            "id": 7,
            "code_name": "EVT_RIGGED_DROP",
            "depot_action_subid": 107,
            "icon_0_0_id": 173965660,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "TARGET_ENTITY",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 333,
            "loc_desc_subid": 334,
            "title_en": "RIGGED DROP",
            "desc_en": "Booby-trapped crate strips shield and arms mines. Credits looted.",
            "title_ru": "ЗАМИНИРОВАННЫЙ СБРОС",
            "desc_ru": "Контейнер заминирован: щит сорван, периметр в минах. Кредиты изъяты.",
            "base_cooldown_sec": 40.0,
            "priority": 6,
            "trigger": {
                "kill_milestone_step": 25,
                "or_boss_killed": True,
            },
        },
        {
            "id": 8,
            "code_name": "EVT_GRID_BLACKOUT",
            "depot_action_subid": 108,
            "icon_0_0_id": 1985299700,
            "client_local_action_subid": 135,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 335,
            "loc_desc_subid": 336,
            "title_en": "GRID BLACKOUT",
            "desc_en": "EMP surge drains shields, stalls modules, and draws a patrol.",
            "title_ru": "СБОЙ ЭНЕРГОСЕТИ",
            "desc_ru": "ЭМИ-импульс снимает щит, замедляет модули и наводит патруль.",
            "base_cooldown_sec": 80.0,
            "priority": 5,
            "trigger": {
                "timer_init_min": 55,
                "timer_init_max": 85,
                "timer_cd_min": 80,
                "timer_cd_max": 115,
            },
        },
        {
            "id": 9,
            "code_name": "EVT_ACIDIC_FALLOUT",
            "depot_action_subid": 109,
            "icon_0_0_id": 1035313327,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 337,
            "loc_desc_subid": 338,
            "title_en": "ACIDIC FALLOUT",
            "desc_en": "Corrosive mist strips armor and slows movement.",
            "title_ru": "КОРРОЗИЙНЫЙ ВЫБРОС",
            "desc_ru": "Едкий туман разъедает броню и снижает скорость.",
            "base_cooldown_sec": 50.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_kills_10s": 3, "min_level_time": 20.0},
                    {"min_kills_total": 8, "min_level_time": 30.0},
                ],
            },
        },
        {
            "id": 10,
            "code_name": "EVT_SNIPER_OVERWATCH",
            "depot_action_subid": 110,
            "icon_0_0_id": 1862217066,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": True,
            "crisis_priority": False,
            "loc_title_subid": 339,
            "loc_desc_subid": 340,
            "title_en": "SNIPER OVERWATCH",
            "desc_en": "Legion marksmen deployed. Hold cover.",
            "title_ru": "СНАЙПЕРСКАЯ ЗАСАДА",
            "desc_ru": "В секторе снайперы Легиона. Держите укрытие.",
            "base_cooldown_sec": 75.0,
            "priority": 5,
            "trigger": {
                "timer_init_min": 30,
                "timer_init_max": 55,
                "timer_cd_min": 80,
                "timer_cd_max": 115,
            },
        },
        {
            "id": 11,
            "code_name": "EVT_MAGAZINE_LOCK",
            "depot_action_subid": 111,
            "icon_0_0_id": 1570312248,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 365,
            "loc_desc_subid": 366,
            "title_en": "MAGAZINE LOCK",
            "desc_en": "Jam risk spikes and reload slows for 15s.",
            "title_ru": "СБОЙ ПОДАЧИ",
            "desc_ru": "Оружие чаще клинит, перезарядка замедлена на 15 с.",
            "base_cooldown_sec": 48.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_kills_10s": 4},
                    {"min_kills_total": 12, "min_scaled_time": 25.0},
                ],
            },
        },
        {
            "id": 12,
            "code_name": "EVT_SHOCK_ASSAULT",
            "depot_action_subid": 112,
            "icon_0_0_id": 229263114,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": True,
            "crisis_priority": False,
            "loc_title_subid": 367,
            "loc_desc_subid": 368,
            "title_en": "SHOCK ASSAULT",
            "desc_en": "Heavy shock team teleporting in. Bounty in Credits.",
            "title_ru": "ШТУРМОВОЙ ДЕСАНТ",
            "desc_ru": "Высаживается тяжёлая группа прорыва. Награда: кредиты.",
            "base_cooldown_sec": 75.0,
            "priority": 5,
            "trigger": {
                "timer_init_min": 35,
                "timer_init_max": 60,
                "timer_cd_min": 80,
                "timer_cd_max": 115,
                "any_of": [
                    {"min_kills_total": 10},
                    {"min_terror": 1},
                ],
            },
        },
        # --- 9 New Harsh Events (13..21) ---
        {
            "id": 13,
            "code_name": "EVT_PRIORITY_TARGET",
            "depot_action_subid": 113,
            "icon_0_0_id": 145030544,
            "client_local_action_subid": 131,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "HOST_RANDOM_LIVING",
            "local_target_policy": "TARGET_ENTITY",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 601,
            "loc_desc_subid": 602,
            "title_en": "PRIORITY TARGET",
            "desc_en": "One ally is marked and hunted. Keep them alive for a Credits payout.",
            "title_ru": "ПРИОРИТЕТНАЯ ЦЕЛЬ",
            "desc_ru": "Напарник под прицелом, за ним идёт засада. Защитите его за награду.",
            "base_cooldown_sec": 75.0,
            "priority": 6,
            "trigger": {
                "min_players": 2,
                "require_no_downed": True,
                "min_scaled_time": 50.0,
            },
        },
        {
            "id": 14,
            "code_name": "EVT_SUPPRESSION_PYLONS",
            "depot_action_subid": 114,
            "icon_0_0_id": 1509923517,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 603,
            "loc_desc_subid": 604,
            "title_en": "SUPPRESSION PYLONS",
            "desc_en": "EMP pylon and orbital tower guarded nearby. Wreck both for Credits.",
            "title_ru": "ПИЛОНЫ ПОДАВЛЕНИЯ",
            "desc_ru": "Развёрнуты ЭМИ-пилон и орбитальная вышка под охраной. Снесите за награду.",
            "base_cooldown_sec": 75.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_terror": 1},
                    {"min_scaled_time": 75.0},
                ],
            },
        },
        {
            "id": 15,
            "code_name": "EVT_EXECUTION_WARRANT",
            "depot_action_subid": 115,
            "icon_0_0_id": 785443300,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 605,
            "loc_desc_subid": 606,
            "title_en": "EXECUTION WARRANT",
            "desc_en": "Two kill-waves inbound. Fallen units explode. Clear both for a bounty.",
            "title_ru": "ОРДЕР НА ЛИКВИДАЦИЮ",
            "desc_ru": "Идут две волны карателей, павшие взрываются. Премия за полную зачистку.",
            "base_cooldown_sec": 100.0,
            "priority": 6,
            "trigger": {
                "min_scaled_time": 70.0,
                "any_of": [
                    {"min_kills_total": 20},
                    {"min_terror": 2},
                ],
            },
        },
        {
            "id": 16,
            "code_name": "EVT_DOUBLE_FEED_SURGE",
            "depot_action_subid": 116,
            "icon_0_0_id": 1699826483,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 607,
            "loc_desc_subid": 608,
            "title_en": "DOUBLE-FEED SURGE",
            "desc_en": "Twin shots burn double ammo with heavy recoil and spread.",
            "title_ru": "ДВОЙНОЙ ЗАЛП",
            "desc_ru": "Дуплеты тратят вдвое больше патронов. Отдача и разброс выше.",
            "base_cooldown_sec": 55.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_kills_10s": 4},
                    {"min_scaled_time": 35.0},
                ],
            },
        },
        {
            "id": 17,
            "code_name": "EVT_MORTAR_BARRAGE",
            "depot_action_subid": 117,
            "icon_0_0_id": 2097874443,
            "client_local_action_subid": 132,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 609,
            "loc_desc_subid": 610,
            "title_en": "MORTAR BARRAGE",
            "desc_en": "Mortar battery deployed and blast armor cut. Knock it out for Credits.",
            "title_ru": "МИНОМЁТНЫЙ НАЛЁТ",
            "desc_ru": "Развёрнута батарея миномётов, уязвимость к взрывам. Премия за подрыв.",
            "base_cooldown_sec": 75.0,
            "priority": 5,
            "trigger": {
                "min_scaled_time": 45.0,
            },
        },
        {
            "id": 18,
            "code_name": "EVT_CHRONO_RIFT",
            "depot_action_subid": 118,
            "icon_0_0_id": 20120556,
            "client_local_action_subid": 133,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 611,
            "loc_desc_subid": 612,
            "title_en": "CHRONO RIFT",
            "desc_en": "Temporal rift cuts range and speed. Wipe the Chrono squad for Credits.",
            "title_ru": "ХРОНО-РАЗЛОМ",
            "desc_ru": "Разлом режет дальность огня и скорость. Кредиты за разгром отряда Хроно.",
            "base_cooldown_sec": 85.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_terror": 1},
                    {"min_scaled_time": 60.0},
                ],
            },
        },
        {
            "id": 19,
            "code_name": "EVT_TOXIC_CONTAINMENT",
            "depot_action_subid": 119,
            "icon_0_0_id": 1162006000,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 613,
            "loc_desc_subid": 614,
            "title_en": "TOXIC CONTAINMENT",
            "desc_en": "Gas emitter, mines, and spider pack active. Neutralize for Credits.",
            "title_ru": "ХИМИЧЕСКАЯ ЗАВЕСА",
            "desc_ru": "В секторе химустановка, мины и пауки. За зачистку положены кредиты.",
            "base_cooldown_sec": 85.0,
            "priority": 5,
            "trigger": {
                "min_scaled_time": 55.0,
                "min_kills_total": 15,
            },
        },
        {
            "id": 20,
            "code_name": "EVT_FIREBOX_AIRDROP",
            "depot_action_subid": 120,
            "icon_0_0_id": 713932005,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 615,
            "loc_desc_subid": 616,
            "title_en": "FIREBOX AIRDROP",
            "desc_en": "Enemy turrets and plasma mines dropped nearby. Clear them for Credits.",
            "title_ru": "ОГНЕВОЙ ПЕРИМЕТР",
            "desc_ru": "Сброшены турели и плазменные мины. Премия в кредитах за ликвидацию.",
            "base_cooldown_sec": 80.0,
            "priority": 5,
            "trigger": {
                "min_scaled_time": 50.0,
                "min_kills_total": 12,
            },
        },
        {
            "id": 21,
            "code_name": "EVT_OPTICS_JAMMING",
            "depot_action_subid": 121,
            "icon_0_0_id": 991851514,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 617,
            "loc_desc_subid": 618,
            "title_en": "OPTICS JAMMING",
            "desc_en": "Optics scrambled. Moving accuracy drops and weapon swaps stall fire.",
            "title_ru": "ПОМЕХИ ОПТИКЕ",
            "desc_ru": "Оптика сбоит. В движении падает точность, смена оружия сбивает огонь.",
            "base_cooldown_sec": 60.0,
            "priority": 5,
            "trigger": {
                "min_kills_total": 10,
                "min_scaled_time": 30.0,
            },
        },
        # --- 9 New v1.2 Sector Events (22..30) ---
        {
            "id": 22,
            "code_name": "EVT_RIOT_PHALANX",
            "depot_action_subid": 122,
            "icon_0_0_id": 740011288,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": True,
            "crisis_priority": False,
            "loc_title_subid": 715,
            "loc_desc_subid": 716,
            "title_en": "RIOT PHALANX",
            "desc_en": "Shielded riot unit with shock escorts inbound. Bounty on clear.",
            "title_ru": "ЩИТОВОЙ ЗАСЛОН",
            "desc_ru": "Выдвинулся щитовик с шоковым прикрытием. Премия за уничтожение.",
            "base_cooldown_sec": 80.0,
            "priority": 5,
            "trigger": {
                "timer_init_min": 45,
                "timer_init_max": 75,
                "timer_cd_min": 80,
                "timer_cd_max": 115,
                "any_of": [
                    {"min_terror": 1},
                    {"min_scaled_time": 70.0},
                ],
            },
        },
        {
            "id": 23,
            "code_name": "EVT_ION_LANCE_SWEEP",
            "depot_action_subid": 123,
            "icon_0_0_id": 1985682317,
            "client_local_action_subid": 136,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 717,
            "loc_desc_subid": 718,
            "title_en": "ION LANCE SWEEP",
            "desc_en": "Ion squad and orbital laser strike inbound. Take them out for Credits.",
            "title_ru": "ИОННЫЙ УДАР",
            "desc_ru": "Ионный отряд и лазерный налёт на подходе. Кредиты за зачистку квадрата.",
            "base_cooldown_sec": 85.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_terror": 1, "min_scaled_time": 50.0},
                    {"min_scaled_time": 80.0},
                ],
            },
        },
        {
            "id": 24,
            "code_name": "EVT_ARC_STORM_FRONT",
            "depot_action_subid": 124,
            "icon_0_0_id": 288160468,
            "client_local_action_subid": 137,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 719,
            "loc_desc_subid": 720,
            "title_en": "ARC STORM FRONT",
            "desc_en": "Shock squad and lightning strikes slow movement. Clear for a payout.",
            "title_ru": "ДУГОВОЙ ШТОРМ",
            "desc_ru": "Шоковый отряд и молнии сковывают движение. За ликвидацию назначена премия.",
            "base_cooldown_sec": 80.0,
            "priority": 5,
            "trigger": {
                "timer_init_min": 50,
                "timer_init_max": 80,
                "timer_cd_min": 80,
                "timer_cd_max": 115,
            },
        },
        {
            "id": 25,
            "code_name": "EVT_RECOIL_FEEDBACK",
            "depot_action_subid": 125,
            "icon_0_0_id": 1542466378,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 721,
            "loc_desc_subid": 722,
            "title_en": "RECOIL FEEDBACK",
            "desc_en": "Stabilizers fail for 25s. Heavy kickback and slow aim recovery.",
            "title_ru": "СБОЙ СТАБИЛИЗАТОРА",
            "desc_ru": "Компенсатор отдачи сбоит 25 с. Выстрелы уводят ствол, прицел плывёт.",
            "base_cooldown_sec": 55.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_kills_10s": 4},
                    {"min_kills_total": 14, "min_scaled_time": 35.0},
                ],
            },
        },
        {
            "id": 26,
            "code_name": "EVT_THERMAL_THROTTLE",
            "depot_action_subid": 126,
            "icon_0_0_id": 1424082880,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "LOCAL_ALL_PEERS",
            "target_policy": "ALL_PLAYERS",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 723,
            "loc_desc_subid": 724,
            "title_en": "THERMAL THROTTLE",
            "desc_en": "Cooling chokes for 25s. Heat spikes and bursts stall.",
            "title_ru": "ПЕРЕГРЕВ ОХЛАЖДЕНИЯ",
            "desc_ru": "Охлаждение сбоит 25 с. Ствол быстро греется, очереди вязнут.",
            "base_cooldown_sec": 52.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_kills_10s": 3, "min_scaled_time": 25.0},
                    {"min_kills_total": 16, "min_scaled_time": 40.0},
                ],
            },
        },
        {
            "id": 27,
            "code_name": "EVT_SIEGE_SPIDER_NEST",
            "depot_action_subid": 127,
            "icon_0_0_id": 1148977167,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 725,
            "loc_desc_subid": 726,
            "title_en": "SIEGE SPIDER NEST",
            "desc_en": "Armored spider pack and laser mines deployed. Clear for Credits.",
            "title_ru": "ОСАДНЫЙ РОЙ ПАУКОВ",
            "desc_ru": "Выпущены осадные пауки и лазерные мины. Ликвидация принесёт кредиты.",
            "base_cooldown_sec": 85.0,
            "priority": 5,
            "trigger": {
                "min_scaled_time": 65.0,
                "min_kills_total": 18,
            },
        },
        {
            "id": 28,
            "code_name": "EVT_BREACHER_SPEARHEAD",
            "depot_action_subid": 128,
            "icon_0_0_id": 498897811,
            "client_local_action_subid": 0,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": True,
            "crisis_priority": False,
            "loc_title_subid": 727,
            "loc_desc_subid": 728,
            "title_en": "BREACHER SPEARHEAD",
            "desc_en": "Juggernaut spearhead and trophy defense deployed. Bounty on clear.",
            "title_ru": "ТАРАННЫЙ ПРОРЫВ",
            "desc_ru": "Джаггернаут и система ПВО уже в секторе. За прорывную группу: премия.",
            "base_cooldown_sec": 95.0,
            "priority": 6,
            "trigger": {
                "min_scaled_time": 85.0,
                "any_of": [
                    {"min_kills_total": 24},
                    {"min_terror": 2},
                ],
            },
        },
        {
            "id": 29,
            "code_name": "EVT_SIGNAL_DISRUPTOR",
            "depot_action_subid": 129,
            "icon_0_0_id": 85304937,
            "client_local_action_subid": 138,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "PRIMARY_LOWEST_HP",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 729,
            "loc_desc_subid": 730,
            "title_en": "SIGNAL DISRUPTOR",
            "desc_en": "Relay station and patrol jam modules and armor. Wreck relay for Credits.",
            "title_ru": "ПОДАВИТЕЛЬ СИГНАЛА",
            "desc_ru": "Станция помех и патруль глушат модули и броню. Кредиты за подрыв реле.",
            "base_cooldown_sec": 80.0,
            "priority": 5,
            "trigger": {
                "any_of": [
                    {"min_terror": 1},
                    {"min_scaled_time": 60.0},
                ],
            },
        },
        {
            "id": 30,
            "code_name": "EVT_CROSSFIRE_PROTOCOL",
            "depot_action_subid": 130,
            "icon_0_0_id": 471747790,
            "client_local_action_subid": 139,
            "client_local_on_host": True,
            "exec_scope": "HOST_ONLY_WORLD_SPAWN",
            "target_policy": "HOST_RANDOM_LIVING",
            "local_target_policy": "ALL_PLAYERS",
            "chaos_second_target": False,
            "crisis_priority": False,
            "loc_title_subid": 731,
            "loc_desc_subid": 732,
            "title_en": "CROSSFIRE PROTOCOL",
            "desc_en": "Chrono strike team and repeater disrupt aim and reload. Clear for Credits.",
            "title_ru": "ПЕРЕКРЁСТНЫЙ ОГОНЬ",
            "desc_ru": "Отряд Хроно и ретранслятор сбивают прицел. Награда в кредитах за зачистку.",
            "base_cooldown_sec": 85.0,
            "priority": 6,
            "trigger": {
                "min_players": 2,
                "require_no_downed": True,
                "min_scaled_time": 60.0,
            },
        },
    ],
}


def ensure_category_tag(action_data: dict, cat_sub_id: int) -> bool:
    cats = action_data.setdefault("Categories", [])
    for c in cats:
        if not isinstance(c, dict):
            continue
        dep = c.get("_depotID") or {}
        if (
            dep.get("CreatorID") == CREATOR_ID
            and dep.get("ID") == DEPOT_ID
            and c.get("_idInDepot") == cat_sub_id
        ):
            return False
    cats.append(mod_ref(cat_sub_id))
    return True


def write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def build_all() -> None:
    # 1. Write S2CoopPlus_events.json
    write_json(EVENTS_JSON_PATH, EVENTS_REGISTRY)

    # 2. Build/update LocalizationTerms for all 30 events + helpers + mimic/buff chests
    locs = {}
    for ev in EVENTS_REGISTRY["events"]:
        tid, did = ev["loc_title_subid"], ev["loc_desc_subid"]
        if ev["id"] >= 13:
            locs[tid] = make_loc(tid, f"S2CP Event - {ev['title_en']} Title", "Event title", ev["title_en"], ev["title_ru"])
            locs[did] = make_loc(did, f"S2CP Event - {ev['title_en']} Desc", "Event description", ev["desc_en"], ev["desc_ru"])
        else:
            for lid, txt_en, txt_ru, fallback_ctx in (
                (tid, ev["title_en"], ev["title_ru"], "Event title"),
                (did, ev["desc_en"], ev["desc_ru"], "Event description"),
            ):
                lp = LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{lid}.json"
                if lp.is_file():
                    loc_data = json.loads(lp.read_text(encoding="utf-8"))
                    loc_data["LanguagesValues"][0] = txt_en
                    loc_data["LanguagesValues"][3] = txt_ru
                    locs[lid] = loc_data
                else:
                    locs[lid] = make_loc(lid, f"S2CP Event - {ev['title_en']} {fallback_ctx}", fallback_ctx, txt_en, txt_ru)

    extra_locs = [
        # Client-local actions 131..135
        (619, "S2CP Local - Priority Target Mark Name", "Event debuff title", "Priority Target Mark", "Метка приоритетной цели"),
        (620, "S2CP Local - Priority Target Mark Desc", "Event debuff description", "Marked target takes higher damage with slower movement and module recharge.", "Помеченный боец получает больше урона, замедлен, модули заряжаются медленнее."),
        (621, "S2CP Local - Mortar Barrage Exposure Name", "Event debuff title", "Artillery Exposure", "Уязвимость к взрывам"),
        (622, "S2CP Local - Mortar Barrage Exposure Desc", "Event debuff description", "Blast resistance is reduced while the mortar battery is active.", "Защита от взрывов снижена во время миномётного налёта."),
        (623, "S2CP Local - Chrono Rift Field Name", "Event debuff title", "Chrono Distortion", "Хроно-искажение"),
        (624, "S2CP Local - Chrono Rift Field Desc", "Event debuff description", "Weapon range and movement speed drop while charge cooldown speeds up.", "Дальность стрельбы и скорость снижены, но заряды восстанавливаются быстрее."),
        (625, "S2CP Local - Chassis Breach Debuff Name", "Event debuff title", "Hull Integrity Loss", "Нарушение герметичности"),
        (626, "S2CP Local - Chassis Breach Debuff Desc", "Event debuff description", "Shield regeneration and armor are weakened during the breach.", "Восстановление щита и броня ослаблены при пробое корпуса."),
        (627, "S2CP Local - Grid Blackout EMP Name", "Event debuff title", "Grid EMP Surge", "ЭМИ-разряд сети"),
        (628, "S2CP Local - Grid Blackout EMP Desc", "Event debuff description", "EMP burst drains shields, slows modules, and increases weapon jams.", "ЭМИ-импульс снимает щит, замедляет модули и повышает риск клина."),
        # Helper / reward / OnDeath / Despawn actions 431..440
        (629, "S2CP Reward - Mortar Bounty Name", "Reward title", "Mortar Bounty", "Награда за миномёт"),
        (630, "S2CP Reward - Mortar Bounty Desc", "Reward description", "Credits awarded for destroying the shock mortar.", "Кредиты за уничтожение шокового миномёта."),
        (631, "S2CP Reward - Construct Bounty Name", "Reward title", "Target Bounty", "Награда за цель"),
        (632, "S2CP Reward - Construct Bounty Desc", "Reward description", "Credits awarded for destroying the hostile construct.", "Кредиты за уничтожение вражеской установки."),
        (633, "S2CP Reward - Containment Clear Name", "Reward title", "Containment Cleared", "Угроза устранена"),
        (634, "S2CP Reward - Containment Clear Desc", "Reward description", "Credits awarded for clearing the spider pack.", "Кредиты за уничтожение стаи пауков."),
        (635, "S2CP Reward - Battery Clear Name", "Reward title", "Perimeter Cleared", "Периметр зачищен"),
        (636, "S2CP Reward - Battery Clear Desc", "Reward description", "Credits awarded for eliminating the ambush wave.", "Кредиты за уничтожение засады."),
        (637, "S2CP Reward - Squad Clear Name", "Reward title", "Squad Eliminated", "Отряд уничтожен"),
        (638, "S2CP Reward - Squad Clear Desc", "Reward description", "Credits awarded for neutralizing the strike team.", "Кредиты за уничтожение ударной группы."),
        (639, "S2CP Reward - Warrant Clear Name", "Reward title", "Warrant Fulfilled", "Ордер закрыт"),
        (640, "S2CP Reward - Warrant Clear Desc", "Reward description", "Credits awarded for clearing both execution waves.", "Кредиты за уничтожение обеих волн карателей."),
        (641, "S2CP Hook - Construct Bounty OnDeath Name", "Helper title", "Construct Bounty Link", "Связь награды установки"),
        (642, "S2CP Hook - Construct Bounty OnDeath Desc", "Helper description", "Grants Credits to the squad when this construct is destroyed.", "Начисляет кредиты отряду при уничтожении установки."),
        (643, "S2CP Hook - Mortar Bounty OnDeath Name", "Helper title", "Mortar Bounty Link", "Связь награды миномёта"),
        (644, "S2CP Hook - Mortar Bounty OnDeath Desc", "Helper description", "Grants Credits to the squad when this mortar is destroyed.", "Начисляет кредиты отряду при уничтожении миномёта."),
        (645, "S2CP Hook - Execution Death Blast Name", "Helper title", "Volatile Core", "Детонация ядра"),
        (646, "S2CP Hook - Execution Death Blast Desc", "Helper description", "Unit detonates on destruction with a shock cluster blast.", "Юнит детонирует шоковым зарядом при уничтожении."),
        (647, "S2CP Hook - Chrono Rift Despawn Name", "Helper title", "Rift Collapse", "Схлопывание разлома"),
        (648, "S2CP Hook - Chrono Rift Despawn Desc", "Helper description", "Closes the temporal rift after 22 seconds.", "Закрывает временной разлом через 22 секунды."),
        # v1.2 Client-local actions 136..139 (733..740)
        (733, "S2CP Local - Ion Lance Disruption Name", "Event debuff title", "Ion Shield Suppression", "Подавление щита"),
        (734, "S2CP Local - Ion Lance Disruption Desc", "Event debuff description", "Shield regeneration rate drops and restart delay rises during the ion sweep.", "Регенерация щита снижена, а пауза до её начала увеличена под ионным лучом."),
        (735, "S2CP Local - Arc Storm Overload Name", "Event debuff title", "Arc Storm Surge", "Дуговой разряд"),
        (736, "S2CP Local - Arc Storm Overload Desc", "Event debuff description", "Electrical surge slows movement and module cooldown recovery.", "Электрический шторм замедляет движение и откат способностей."),
        (737, "S2CP Local - Signal Jamming Name", "Event debuff title", "Signal Jamming", "Глушение сигнала"),
        (738, "S2CP Local - Signal Jamming Desc", "Event debuff description", "Disruptor signal weakens ability power, item power, and increases damage taken.", "Сигнал подавителя ослабляет умения, предметы и повышает получаемый урон."),
        (739, "S2CP Local - Chrono Crossfire Name", "Event debuff title", "Chrono Interference", "Хроно-помехи"),
        (740, "S2CP Local - Chrono Crossfire Desc", "Event debuff description", "Temporal crossfire slows reloads, widens spread, and raises damage taken.", "Хроно-помехи замедляют перезарядку, расширяют разброс и повышают урон по вам."),
        # v1.2 Helper / reward / OnDeath actions 441..447 (741..754)
        (741, "S2CP Reward - Strike Bounty Name", "Reward title", "Strike Bounty", "Награда за отряд"),
        (742, "S2CP Reward - Strike Bounty Desc", "Reward description", "Credits awarded for clearing the hostile strike team.", "Кредиты за уничтожение ударного отряда."),
        (743, "S2CP Reward - Storm Bounty Name", "Reward title", "Storm Bounty", "Награда за зачистку"),
        (744, "S2CP Reward - Storm Bounty Desc", "Reward description", "Credits awarded for eliminating the shock unit pack.", "Кредиты за уничтожение шоковой группы."),
        (745, "S2CP Reward - Nest Bounty Name", "Reward title", "Nest Cleared", "Рой уничтожен"),
        (746, "S2CP Reward - Nest Bounty Desc", "Reward description", "Credits awarded for eliminating the siege spider pack.", "Кредиты за уничтожение стаи осадных пауков."),
        (747, "S2CP Reward - Station Bounty Name", "Reward title", "Station Bounty", "Награда за установку"),
        (748, "S2CP Reward - Station Bounty Desc", "Reward description", "Credits awarded for destroying the hostile support station.", "Кредиты за уничтожение вражеской установки."),
        (749, "S2CP Hook - Station Bounty OnDeath Name", "Helper title", "Station Bounty Link", "Связь награды установки"),
        (750, "S2CP Hook - Station Bounty OnDeath Desc", "Helper description", "Grants Credits to the squad when this support station is destroyed.", "Начисляет кредиты отряду при уничтожении вражеской установки."),
        (751, "S2CP Reward - Spearhead Bounty Name", "Reward title", "Spearhead Broken", "Прорыв остановлен"),
        (752, "S2CP Reward - Spearhead Bounty Desc", "Reward description", "Credits awarded for neutralizing the armored spearhead.", "Кредиты за уничтожение бронированной группы прорыва."),
        (753, "S2CP Reward - Crossfire Bounty Name", "Reward title", "Crossfire Cleared", "Засада устранена"),
        (754, "S2CP Reward - Crossfire Bounty Desc", "Reward description", "Credits awarded for eliminating the Chrono strike squad.", "Кредиты за уничтожение ударной группы Хроно."),
        # Mimic Waves 465..467, HUD banners, & Mimic/Buff Chest Actions 896..911 (827..840, 912..937)
        (827, "S2CP Wave - Mimic Cyber Commando Ambush Name", "Mimic wave title", "Cyber Commando Ambush", "Засада кибер-коммандос"),
        (828, "S2CP Wave - Mimic Sniper Commando Squad Name", "Mimic wave title", "Sniper Commando Squad", "Отряд снайперов-коммандос"),
        (829, "S2CP Wave - Mimic Breacher Vanguard Name", "Mimic wave title", "Breacher Vanguard", "Авангард штурмовиков"),
        (830, "S2CP Banner - Mimic Ambush Title", "HUD banner title", "MIMIC AMBUSH", "ЗАСАДА МИМИКА"),
        (831, "S2CP Banner - Mimic Ambush Desc", "HUD banner description", "Rigged chest. Hostile commando unit inbound.", "Ложный тайник. Вражеский отряд высажен рядом."),
        (832, "S2CP Banner - Buff Cache Title", "HUD banner title", "BUFF CACHE", "ТАЙНИК УСИЛЕНИЯ"),
        (833, "S2CP Banner - Buff Cache Desc", "HUD banner description", "Combat module synced. Extra stat upgrade granted.", "Боевой модуль активирован. Получено усиление характеристик."),
        (834, "S2CP Mimic - Cyber Commando Ambush Name", "Mimic action title", "Mimic Ambush", "Ловушка мимика"),
        (835, "S2CP Mimic - Cyber Commando Ambush Desc", "Mimic action description", "Commando ambush squad deployed from rigged chest.", "Ложный тайник вызвал засаду коммандос."),
        (836, "S2CP Mimic - Sniper Commando Squad Name", "Mimic action title", "Mimic Ambush", "Ловушка мимика"),
        (837, "S2CP Mimic - Sniper Commando Squad Desc", "Mimic action description", "Sniper commando squad deployed from rigged chest.", "Ложный тайник вызвал отряд снайперов-коммандос."),
        (838, "S2CP Mimic - Breacher Vanguard Name", "Mimic action title", "Mimic Ambush", "Ловушка мимика"),
        (839, "S2CP Mimic - Breacher Vanguard Desc", "Mimic action description", "Breacher vanguard deployed from rigged chest.", "Ложный тайник вызвал авангард штурмовиков."),
        (912, "S2CP Reward - Mimic Commando Bounty Name", "Reward title", "Ambush Bounty", "Награда за засаду"),
        (913, "S2CP Reward - Mimic Commando Bounty Desc", "Reward description", "Credits awarded for clearing the mimic ambush.", "Кредиты за ликвидацию засады из мимика."),
        (914, "S2CP Reward - Mimic Sniper Bounty Name", "Reward title", "Ambush Bounty", "Награда за засаду"),
        (915, "S2CP Reward - Mimic Sniper Bounty Desc", "Reward description", "Credits awarded for clearing the sniper ambush.", "Кредиты за ликвидацию снайперской засады."),
        (916, "S2CP Reward - Mimic Breacher Bounty Name", "Reward title", "Ambush Bounty", "Награда за засаду"),
        (917, "S2CP Reward - Mimic Breacher Bounty Desc", "Reward description", "Credits awarded for clearing the breacher ambush.", "Кредиты за ликвидацию авангарда штурмовиков."),
        (918, "S2CP ChestBuff - Max HP Name", "Buff cache action title", "+12% Max Health", "+12% к макс. здоровью"),
        (919, "S2CP ChestBuff - Max HP Desc", "Buff cache action description", "Permanent +12% maximum health upgrade.", "Постоянное усиление: +12% к максимальному здоровью."),
        (920, "S2CP ChestBuff - Shield Capacity Name", "Buff cache action title", "+15% Shield Capacity", "+15% к ёмкости щита"),
        (921, "S2CP ChestBuff - Shield Capacity Desc", "Buff cache action description", "Permanent +15% maximum shield upgrade.", "Постоянное усиление: +15% к максимальной ёмкости щита."),
        (922, "S2CP ChestBuff - Armor Penetration Name", "Buff cache action title", "+15 Armor Penetration", "+15 к бронебойности"),
        (923, "S2CP ChestBuff - Armor Penetration Desc", "Buff cache action description", "Permanent +15 flat armor penetration upgrade.", "Постоянное усиление: +15 к бронебойности."),
        (924, "S2CP ChestBuff - Move Speed Name", "Buff cache action title", "+10% Move Speed", "+10% к скорости движения"),
        (925, "S2CP ChestBuff - Move Speed Desc", "Buff cache action description", "Permanent +10% movement speed upgrade.", "Постоянное усиление: +10% к скорости передвижения."),
        (926, "S2CP ChestBuff - Fire Rate Name", "Buff cache action title", "+12% Fire Rate", "+12% к скорострельности"),
        (927, "S2CP ChestBuff - Fire Rate Desc", "Buff cache action description", "Permanent +12% weapon fire rate upgrade.", "Постоянное усиление: +12% к скорострельности."),
        (928, "S2CP ChestBuff - Reload Speed Name", "Buff cache action title", "+15% Reload Speed", "+15% к скорости перезарядки"),
        (929, "S2CP ChestBuff - Reload Speed Desc", "Buff cache action description", "Permanent +15% weapon reload speed upgrade.", "Постоянное усиление: +15% к скорости перезарядки."),
        (930, "S2CP ChestBuff - Crit Chance Name", "Buff cache action title", "+12% Crit Chance", "+12% к шансу крита"),
        (931, "S2CP ChestBuff - Crit Chance Desc", "Buff cache action description", "Permanent +12% critical hit chance upgrade.", "Постоянное усиление: +12% к шансу критического удара."),
        (932, "S2CP ChestBuff - All Damage Name", "Buff cache action title", "+15% All Damage", "+15% ко всему урону"),
        (933, "S2CP ChestBuff - All Damage Desc", "Buff cache action description", "Permanent +15% all damage upgrade.", "Постоянное усиление: +15% ко всему наносимому урону."),
        (934, "S2CP ChestBuff - Module Cooldowns Name", "Buff cache action title", "+20% Module Cooldowns", "+20% к откату модулей"),
        (935, "S2CP ChestBuff - Module Cooldowns Desc", "Buff cache action description", "Permanent +20% module cooldown recovery upgrade.", "Постоянное усиление: +20% к скорости восстановления модулей."),
        (936, "S2CP ChestBuff - Damage Absorption Name", "Buff cache action title", "+15% Damage Absorption", "+15% к поглощению урона"),
        (937, "S2CP ChestBuff - Damage Absorption Desc", "Buff cache action description", "Permanent +15% damage absorption and +15 armor.", "Постоянное усиление: +15% к поглощению урона и +15 брони."),
    ]
    for lid, dname, ctx, en, ru in extra_locs:
        locs[lid] = make_loc(lid, dname, ctx, en, ru)

    for lid, data in locs.items():
        write_json(LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{lid}.json", data)

    # 3. Build Helper / Reward / OnDeath / Despawn Actions (431..440)
    def make_reward_action(sub_id: int, dbg: str, name_id: int, desc_id: int, credits: float) -> dict:
        return make_action(
            sub_id=sub_id,
            debug_name=dbg,
            name_loc_id=name_id,
            desc_loc_id=desc_id,
            paths=[
                make_path(
                    5,
                    [
                        res_modify_credits(credits, True),
                        res_play_sound(1080260931),
                        res_show_particles(916545125, 1.0),
                    ],
                    explanation=f"Grants {int(credits)} Credits",
                )
            ],
            is_debuff=False,
            use_lifetime=True,
            lifetime=1.0,
            icon_id=1016777469,
            remove_on_death=False,
        )

    helper_actions = {
        431: make_reward_action(431, "S2CP Reward - Shock Mortar Bounty", 629, 630, 75.0),
        432: make_reward_action(432, "S2CP Reward - Construct Bounty", 631, 632, 100.0),
        433: make_reward_action(433, "S2CP Reward - Toxic Containment Bounty", 633, 634, 150.0),
        434: make_reward_action(434, "S2CP Reward - Perimeter Clear Bounty", 635, 636, 175.0),
        435: make_reward_action(435, "S2CP Reward - Strike Squad Bounty", 637, 638, 200.0),
        436: make_reward_action(436, "S2CP Reward - Execution Warrant Bounty", 639, 640, 250.0),
        437: make_action(
            sub_id=437,
            debug_name="S2CP OnDeath - Grant Construct Bounty",
            name_loc_id=641,
            desc_loc_id=642,
            paths=[
                make_path(
                    3,
                    [res_spawn_action(432, target_type=17)],
                    lh_cond=cond_eq({"$type": "FlowFire.Framework.Gameplay.Actions.OnDeath, Framework", "IsConstantOperand": False}, const_bool(True)),
                    explanation="On construct death, award +100 Credits to all players (TargetType 17)",
                )
            ],
            is_debuff=False,
            use_lifetime=False,
            lifetime=0.0,
            icon_id=1016777469,
            remove_on_death=False,
        ),
        438: make_action(
            sub_id=438,
            debug_name="S2CP OnDeath - Grant Mortar Bounty",
            name_loc_id=643,
            desc_loc_id=644,
            paths=[
                make_path(
                    3,
                    [res_spawn_action(431, target_type=17)],
                    lh_cond=cond_eq({"$type": "FlowFire.Framework.Gameplay.Actions.OnDeath, Framework", "IsConstantOperand": False}, const_bool(True)),
                    explanation="On shock mortar death, award +75 Credits to all players (TargetType 17)",
                )
            ],
            is_debuff=False,
            use_lifetime=False,
            lifetime=0.0,
            icon_id=1016777469,
            remove_on_death=False,
        ),
        439: make_action(
            sub_id=439,
            debug_name="S2CP OnDeath - Execution Warrant Blast",
            name_loc_id=645,
            desc_loc_id=646,
            paths=[
                make_path(
                    3,
                    [
                        res_spawn_explosion_enemy_death(1617440501, 0.75),
                        res_play_sound(1405065411),
                    ],
                    lh_cond=cond_eq({"$type": "FlowFire.Framework.Gameplay.Actions.OnDeath, Framework", "IsConstantOperand": False}, const_bool(True)),
                    explanation="Wave 1 enemy detonates on death (TeamAffiliation 1, SpawnPosition 7, SnapToNavMesh false)",
                )
            ],
            is_debuff=False,
            use_lifetime=False,
            lifetime=0.0,
            icon_id=1818575501,
            remove_on_death=False,
        ),
        440: make_action(
            sub_id=440,
            debug_name="S2CP Despawn - Time Rift [22s]",
            name_loc_id=647,
            desc_loc_id=648,
            paths=[
                make_path(
                    3,
                    [res_despawn_entity()],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(22.0)),
                    explanation="Despawn Time Rift entity after 22 seconds",
                )
            ],
            is_debuff=False,
            use_lifetime=False,
            lifetime=0.0,
            icon_id=1715793369,
            remove_on_death=False,
        ),
        # v1.2 reward and OnDeath actions 441..447
        441: make_reward_action(441, "S2CP Reward - Strike Bounty", 741, 742, 175.0),
        442: make_reward_action(442, "S2CP Reward - Storm Bounty", 743, 744, 150.0),
        443: make_reward_action(443, "S2CP Reward - Nest Bounty", 745, 746, 200.0),
        444: make_reward_action(444, "S2CP Reward - Station Bounty", 747, 748, 100.0),
        445: make_action(
            sub_id=445,
            debug_name="S2CP OnDeath - Grant Station Bounty",
            name_loc_id=749,
            desc_loc_id=750,
            paths=[
                make_path(
                    3,
                    [res_spawn_action(444, target_type=17)],
                    lh_cond=cond_eq({"$type": "FlowFire.Framework.Gameplay.Actions.OnDeath, Framework", "IsConstantOperand": False}, const_bool(True)),
                    explanation="On construct death, award +100 Credits to all players (TargetType 17)",
                )
            ],
            is_debuff=False,
            use_lifetime=False,
            lifetime=0.0,
            icon_id=1016777469,
            remove_on_death=False,
        ),
        446: make_reward_action(446, "S2CP Reward - Spearhead Bounty", 751, 752, 225.0),
        447: make_reward_action(447, "S2CP Reward - Crossfire Bounty", 753, 754, 200.0),
        # Mimic ambush wave bounty rewards 899..901
        899: make_reward_action(899, "S2CP Reward - Mimic Commando Bounty", 912, 913, 200.0),
        900: make_reward_action(900, "S2CP Reward - Mimic Sniper Bounty", 914, 915, 225.0),
        901: make_reward_action(901, "S2CP Reward - Mimic Breacher Bounty", 916, 917, 250.0),
    }

    # Mimic ambush spawn actions 896..898 and Buff/Stat chest actions 902..911 (Categories: [])
    def make_mimic_action(sub_id: int, dbg: str, name_id: int, desc_id: int, wave_id: int, icon_id: int) -> dict:
        return make_action(
            sub_id=sub_id,
            debug_name=dbg,
            name_loc_id=name_id,
            desc_loc_id=desc_id,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(wave_id),
                        res_show_particles(430804955, 2.0),
                        res_play_sound(425872381),
                    ],
                    explanation=f"Host-only Mimic ambush wave {wave_id}",
                )
            ],
            is_debuff=False,
            use_lifetime=True,
            lifetime=3.0,
            icon_id=icon_id,
            remove_on_death=False,
        )

    def make_buff_action(sub_id: int, dbg: str, name_id: int, desc_id: int, stats: list, icon_id: int) -> dict:
        return make_action(
            sub_id=sub_id,
            debug_name=dbg,
            name_loc_id=name_id,
            desc_loc_id=desc_id,
            paths=[
                make_path(
                    0,
                    [
                        res_play_sound(558507557, 0.9),
                        res_show_particles(916545125, 1.0),
                    ],
                    explanation="Buff cache activation feedback",
                ),
                make_path(
                    5,
                    [res_modify_stat(stats, duration=0.0, remove_on_delete=True)],
                    explanation=f"Permanent stat grant: {dbg}",
                ),
            ],
            is_debuff=False,
            use_lifetime=False,
            lifetime=0.0,
            icon_id=icon_id,
            remove_on_death=True,
            unique_pipeline=False,
        )

    chest_actions = {
        896: make_mimic_action(896, "S2CP Mimic - Cyber Commando Ambush", 834, 835, 465, 1819671176),
        897: make_mimic_action(897, "S2CP Mimic - Sniper Commando Squad", 836, 837, 466, 1862217066),
        898: make_mimic_action(898, "S2CP Mimic - Breacher Vanguard", 838, 839, 467, 498897811),
        902: make_buff_action(902, "S2CP ChestBuff - +12% Max HP", 918, 919, [(153599829, 0.0, 0.12)], 741420919),
        903: make_buff_action(903, "S2CP ChestBuff - +15% Shield Capacity", 920, 921, [(822887716, 0.0, 0.15)], 712275467),
        904: make_buff_action(904, "S2CP ChestBuff - +15 Armor Penetration", 922, 923, [(559326214, 15.0, 0.0)], 718474524),
        905: make_buff_action(905, "S2CP ChestBuff - +10% Move Speed", 924, 925, [(1367031376, 0.0, 0.10)], 679031890),
        906: make_buff_action(906, "S2CP ChestBuff - +12% Fire Rate", 926, 927, [(1634668876, 0.0, 0.12)], 1889056255),
        907: make_buff_action(907, "S2CP ChestBuff - +15% Reload Speed", 928, 929, [(528272674, 0.0, 0.15)], 1570312248),
        908: make_buff_action(908, "S2CP ChestBuff - +12% Crit Chance", 930, 931, [(957670142, 12.0, 0.0)], 1570424197),
        909: make_buff_action(909, "S2CP ChestBuff - +15% All Damage", 932, 933, [(1089130890, 0.0, 0.15)], 326672692),
        910: make_buff_action(910, "S2CP ChestBuff - +20% Module Cooldowns", 934, 935, [(1282290419, 0.0, 0.20), (488744870, 20.0, 0.0)], 1759355038),
        911: make_buff_action(911, "S2CP ChestBuff - +15% Damage Absorption", 936, 937, [(293297814, 0.0, -0.15), (79595502, 15.0, 0.0)], 1112701471),
    }

    for aid, data in chest_actions.items():
        write_json(ACTION_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{aid}.json", data)

    for aid, data in helper_actions.items():
        write_json(ACTION_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{aid}.json", data)

    # 4. Build 7 new HeadhuntWaveEvents (421..427)
    waves = {
        421: make_headhunt_wave(
            sub_id=421,
            debug_name="S2CP Wave - Priority Target",
            name_loc_id=601,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[662923303, 1098691542, 1539105705],
            actions_after_first_wave=[435],
            wait_first=True,
        ),
        422: make_headhunt_wave(
            sub_id=422,
            debug_name="S2CP Wave - Suppression Pylons Guard",
            name_loc_id=603,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[2019797124, 1754688546],
            wait_first=True,
        ),
        423: make_headhunt_wave(
            sub_id=423,
            debug_name="S2CP Wave - Execution Warrant",
            name_loc_id=605,
            min_dist=12.0,
            max_dist=22.0,
            first_wave_entities=[422051095, 171826849],
            actions_on_first_wave_entities=[439],
            wait_first=True,
            second_wave_entities=[1727018992, 2119017948],
            delay_second=2.0,
            actions_after_second_wave=[436],
            wait_second=True,
        ),
        424: make_headhunt_wave(
            sub_id=424,
            debug_name="S2CP Wave - Mortar Barrage",
            name_loc_id=609,
            min_dist=14.0,
            max_dist=24.0,
            first_wave_entities=[40382026, 1225764421],
            actions_after_first_wave=[434],
            wait_first=True,
        ),
        425: make_headhunt_wave(
            sub_id=425,
            debug_name="S2CP Wave - Chrono Rift",
            name_loc_id=611,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[615325402, 533475135, 533475135],
            actions_after_first_wave=[435],
            wait_first=True,
        ),
        426: make_headhunt_wave(
            sub_id=426,
            debug_name="S2CP Wave - Toxic Containment",
            name_loc_id=613,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[1982617199, 2100561703, 2034492603],
            actions_after_first_wave=[433],
            wait_first=True,
        ),
        427: make_headhunt_wave(
            sub_id=427,
            debug_name="S2CP Wave - Firebox Airdrop",
            name_loc_id=615,
            min_dist=8.0,
            max_dist=16.0,
            first_wave_entities=[1565835568, 463270571, 266653535],
            actions_after_first_wave=[434],
            wait_first=True,
        ),
        # v1.2 HeadhuntWaveEvents 428..430, 461..464
        428: make_headhunt_wave(
            sub_id=428,
            debug_name="S2CP Wave - Riot Phalanx",
            name_loc_id=715,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[1245761687, 1389420467, 612560377],
            actions_after_first_wave=[441],
            wait_first=True,
        ),
        429: make_headhunt_wave(
            sub_id=429,
            debug_name="S2CP Wave - Ion Lance Sweep",
            name_loc_id=717,
            min_dist=14.0,
            max_dist=22.0,
            first_wave_entities=[811418796, 968049297],
            actions_after_first_wave=[441],
            wait_first=True,
        ),
        430: make_headhunt_wave(
            sub_id=430,
            debug_name="S2CP Wave - Arc Storm Front",
            name_loc_id=719,
            min_dist=11.0,
            max_dist=19.0,
            first_wave_entities=[1327548601, 1389420467, 1539105705],
            actions_after_first_wave=[442],
            wait_first=True,
        ),
        461: make_headhunt_wave(
            sub_id=461,
            debug_name="S2CP Wave - Siege Spider Nest",
            name_loc_id=725,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[1268594936, 1821420270, 1075753098],
            actions_after_first_wave=[443],
            wait_first=True,
        ),
        462: make_headhunt_wave(
            sub_id=462,
            debug_name="S2CP Wave - Breacher Spearhead",
            name_loc_id=727,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[879342922, 1415220437],
            actions_after_first_wave=[446],
            wait_first=True,
        ),
        463: make_headhunt_wave(
            sub_id=463,
            debug_name="S2CP Wave - Signal Disruptor",
            name_loc_id=729,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[1956638200, 968049297, 2019797124],
            wait_first=True,
        ),
        464: make_headhunt_wave(
            sub_id=464,
            debug_name="S2CP Wave - Crossfire Protocol",
            name_loc_id=731,
            min_dist=12.0,
            max_dist=20.0,
            first_wave_entities=[416843523, 1888721237],
            actions_after_first_wave=[447],
            wait_first=True,
        ),
        # Mimic ambush HeadhuntWaveEvents 465..467
        465: make_headhunt_wave(
            sub_id=465,
            debug_name="S2CP Wave - Mimic Cyber Commando Ambush",
            name_loc_id=827,
            min_dist=6.0,
            max_dist=12.0,
            first_wave_entities=[2086793250, 662923303],
            actions_after_first_wave=[899],
            wait_first=True,
            preview_dur=2.0,
            start_delay=0.5,
        ),
        466: make_headhunt_wave(
            sub_id=466,
            debug_name="S2CP Wave - Mimic Sniper Commando Squad",
            name_loc_id=828,
            min_dist=8.0,
            max_dist=15.0,
            first_wave_entities=[945238403, 478491386],
            actions_after_first_wave=[900],
            wait_first=True,
            preview_dur=2.0,
            start_delay=0.5,
        ),
        467: make_headhunt_wave(
            sub_id=467,
            debug_name="S2CP Wave - Mimic Breacher Vanguard",
            name_loc_id=829,
            min_dist=7.0,
            max_dist=13.0,
            first_wave_entities=[879342922, 1415220437],
            actions_after_first_wave=[901],
            wait_first=True,
            preview_dur=2.0,
            start_delay=0.5,
        ),
    }

    for wid, data in waves.items():
        write_json(WAVE_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{wid}.json", data)

    # 5. Update baseline 106 & 108 to pure host-side wave spawns + build 134 & 135 client-local debuffs
    # (Eliminates co-op double wave spawn while keeping every player debuffed identically!)
    event_actions = {
        106: make_action(
            sub_id=106,
            debug_name="S2CP Event - Chassis Breach",
            name_loc_id=331,
            desc_loc_id=332,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(402),
                        res_play_sound(539791941),
                    ],
                    explanation="Host-only hunter wave dispatch on Chassis Breach",
                )
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=3.0,
            icon_id=718474524,
            compendium_category_ids=[841],
        ),
        108: make_action(
            sub_id=108,
            debug_name="S2CP Event - Grid Blackout",
            name_loc_id=335,
            desc_loc_id=336,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(405),
                        res_play_sound(539791941),
                    ],
                    explanation="Host-only shock patrol dispatch on Grid Blackout",
                )
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=3.0,
            icon_id=1985299700,
            compendium_category_ids=[841],
        ),
        134: make_action(
            sub_id=134,
            debug_name="S2CP Local - Chassis Breach Debuff",
            name_loc_id=625,
            desc_loc_id=626,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(1294360150, 2.0),
                        res_play_sound(539791941),
                    ],
                    explanation="Chassis Breach VFX and alert",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (1086898307, 0.0, -0.4),
                                (1979355776, 0.0, 0.35),
                                (79595502, 0.0, -0.1),
                            ],
                            duration=22.0,
                        )
                    ],
                    explanation="22s shield regen impairment and armor breach",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=22.0,
            icon_id=718474524,
        ),
        135: make_action(
            sub_id=135,
            debug_name="S2CP Local - Grid Blackout EMP",
            name_loc_id=627,
            desc_loc_id=628,
            paths=[
                make_path(
                    0,
                    [
                        res_modify_shield(-300.0),
                        res_show_particles(1049535011, 1.5),
                        res_play_sound(539791941),
                    ],
                    explanation="EMP surge strips shields",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (1979355776, 0.0, 0.6),
                                (1282290419, 0.0, -0.3),
                                (53888177, 0.0, 0.5),
                                (1367031376, 0.0, -0.15),
                            ],
                            duration=15.0,
                        )
                    ],
                    explanation="15s module cooldown, shield delay, jam risk, and slow",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=15.0,
            icon_id=1985299700,
        ),
        # --- 9 New Event World/Main Actions (113..121) + 3 Client-Local Actions (131..133) ---
        # 13. PRIORITY TARGET (113 host wave + 131 targeted local mark debuff)
        113: make_action(
            sub_id=113,
            debug_name="S2CP Event - Priority Target",
            name_loc_id=601,
            desc_loc_id=602,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(421),
                        res_play_sound(1188862283),
                    ],
                    explanation="Host spawns Assassin + Chrono Trooper + K9 ambush on marked player",
                )
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=3.0,
            icon_id=145030544,
            compendium_category_ids=[841],
        ),
        131: make_action(
            sub_id=131,
            debug_name="S2CP Local - Priority Target Mark",
            name_loc_id=619,
            desc_loc_id=620,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(306115468, 2.5),
                        res_play_sound(1188862283),
                    ],
                    explanation="Priority target mark VFX and sound",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (293297814, 0.0, 0.25),   # Damage Taken +25%
                                (1367031376, 0.0, -0.15), # Movement Speed -15%
                                (1282290419, 0.0, -0.30), # Verified module recharge stat from 108.json
                            ],
                            duration=25.0,
                        )
                    ],
                    explanation="25s priority mark debuff on chosen living player",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=145030544,
        ),
        # 14. SUPPRESSION PYLONS (114)
        114: make_action(
            sub_id=114,
            debug_name="S2CP Event - Suppression Pylons",
            name_loc_id=603,
            desc_loc_id=604,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(422),
                        res_show_particles(2045145083, 2.5),
                        res_play_sound(1538734200),
                    ],
                    ignore_charges=True,
                    explanation="Telegraph alert and spawn guard Enforcers",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(354360564, amount=1, min_dist=10.0, max_dist=20.0, actions_on_entities=[mod_ref(437)], team_affiliation=2),
                        res_spawn_entity(32444161, amount=1, min_dist=10.0, max_dist=20.0, actions_on_entities=[mod_ref(437)], team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed EMP Emitter + Orbital Strike Tower spawn with +100 Credits OnDeath bounty",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=1509923517,
            compendium_category_ids=[841],
        ),
        # 15. EXECUTION WARRANT (115)
        115: make_action(
            sub_id=115,
            debug_name="S2CP Event - Execution Warrant",
            name_loc_id=605,
            desc_loc_id=606,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(423),
                        res_show_particles(430804955, 2.5),
                        res_play_sound(425872381),
                    ],
                    explanation="Two-stage execution squad with OnDeath shock blast on Wave 1",
                )
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=4.0,
            icon_id=785443300,
            compendium_category_ids=[841],
        ),
        # 16. DOUBLE-FEED SURGE (116 - LOCAL_ALL_PEERS)
        116: make_action(
            sub_id=116,
            debug_name="S2CP Event - Double-Feed Surge",
            name_loc_id=607,
            desc_loc_id=608,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(1425385620, 2.0),
                        res_play_sound(1127676099),
                    ],
                    explanation="Double-feed surge VFX and sound",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (394021260, 65.0, 0.0),   # ExtraShotChance Flat 65.0 (verified scale!)
                                (938648861, 1.0, 0.0),    # Ammo Cost Per Shot Flat +1.0
                                (1203162236, 2.5, 0.0),   # Body Recoil Multiplier Flat +2.5 (base 1.0!)
                                (2096360318, 0.0, 0.35),  # Deviation Mod +0.35
                            ],
                            duration=20.0,
                        )
                    ],
                    explanation="20s double-shot surge with double ammo cost and heavy kickback",
                ),
                make_path(
                    3,
                    [res_modify_ammo_mag(-4)],
                    lh_cond=cond_eq({"$type": "FlowFire.Framework.Gameplay.Actions.WeaponSwitchedOperand, Framework", "IsConstantOperand": False}, const_bool(True)),
                    explanation="Switching weapons during double-feed loses 4 magazine rounds",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=20.0,
            icon_id=1699826483,
            compendium_category_ids=[841],
        ),
        # 17. MORTAR BARRAGE (117 host wave+mortar + 132 local blast vulnerability)
        117: make_action(
            sub_id=117,
            debug_name="S2CP Event - Mortar Barrage",
            name_loc_id=609,
            desc_loc_id=610,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(424),
                        res_show_particles(2048893446, 2.5),
                        res_play_sound(28109692),
                    ],
                    ignore_charges=True,
                    explanation="Deploy mobile mortar wave and scan telegraph",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(97241049, amount=1, min_dist=12.0, max_dist=20.0, actions_on_entities=[mod_ref(438)], team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed Shock Mortar construct with +75 Credits OnDeath bounty",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=2097874443,
            compendium_category_ids=[841],
        ),
        132: make_action(
            sub_id=132,
            debug_name="S2CP Local - Mortar Barrage Exposure",
            name_loc_id=621,
            desc_loc_id=622,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(2048893446, 2.0),
                        res_play_sound(28109692),
                    ],
                    explanation="Mortar barrage warning VFX and audio",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [(164151104, 0.0, -0.35)],  # Explosion Damage Resistance -35%
                            duration=25.0,
                        )
                    ],
                    explanation="25s reduced blast resistance across all players",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=2097874443,
        ),
        # 18. CHRONO RIFT (118 host wave+Time Rift w/ 22s Despawn + 133 local range/speed debuff)
        118: make_action(
            sub_id=118,
            debug_name="S2CP Event - Chrono Rift",
            name_loc_id=611,
            desc_loc_id=612,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(425),
                        res_show_particles(542634529, 2.5),
                        res_play_sound(1538734200),
                    ],
                    ignore_charges=True,
                    explanation="Telegraph chrono anomaly and deploy Chrono squad",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(
                            443332668,
                            amount=1,
                            min_dist=10.0,
                            max_dist=18.0,
                            actions_on_entities=[depot_ref(1343013526), mod_ref(440)],
                            team_affiliation=2,
                        ),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed Time Rift with Temporal Rift Applier and 22s DespawnGameEntity",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=20120556,
            compendium_category_ids=[841],
        ),
        133: make_action(
            sub_id=133,
            debug_name="S2CP Local - Chrono Rift Field",
            name_loc_id=623,
            desc_loc_id=624,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(542634529, 2.0),
                        res_play_sound(1538734200),
                    ],
                    explanation="Chrono rift distortion VFX and audio",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (539226239, 0.0, -0.25),   # Projectile Range -25%
                                (1367031376, 0.0, -0.15),  # Movement Speed -15%
                                (488744870, 25.0, 0.0),    # Charges Cooldown Reduction Flat +25.0 (verified scale!)
                            ],
                            duration=25.0,
                        )
                    ],
                    explanation="25s range and speed cut with flat +25 charges cooldown reduction",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=20120556,
        ),
        # 19. TOXIC CONTAINMENT (119)
        119: make_action(
            sub_id=119,
            debug_name="S2CP Event - Toxic Containment",
            name_loc_id=613,
            desc_loc_id=614,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(426),
                        res_show_particles(410067637, 2.5),
                        res_play_sound(1405065411),
                    ],
                    ignore_charges=True,
                    explanation="Telegraph chemical containment and deploy spider pack",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(2136457492, amount=1, min_dist=10.0, max_dist=18.0, actions_on_entities=[mod_ref(437)], team_affiliation=2),
                        res_spawn_entity(1237424988, amount=2, min_dist=8.0, max_dist=14.0, team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed Chemical Emitter (+100 Credits OnDeath) + 2 Fusion Mines",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=1162006000,
            compendium_category_ids=[841],
        ),
        # 20. FIREBOX AIRDROP (120)
        120: make_action(
            sub_id=120,
            debug_name="S2CP Event - Firebox Airdrop",
            name_loc_id=615,
            desc_loc_id=616,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(427),
                        res_show_particles(1994188747, 2.0),
                        res_play_sound(511768832),
                    ],
                    ignore_charges=True,
                    explanation="Close-range turret ambush wave (8-16m)",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(413774711, amount=2, min_dist=6.0, max_dist=12.0, team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed 2x Mine Plasma Cage on NavMesh",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=713932005,
            compendium_category_ids=[841],
        ),
        # 21. OPTICS JAMMING (121 - LOCAL_ALL_PEERS)
        121: make_action(
            sub_id=121,
            debug_name="S2CP Event - Optics Jamming",
            name_loc_id=617,
            desc_loc_id=618,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(1425385620, 2.0),
                        res_screen_effect(29, duration=1.5, peak=0.35),
                        res_play_sound(1127676099),
                    ],
                    explanation="Optics jamming VFX, screen glitch, and audio",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (1573549127, 0.0, -0.50),  # Movement Accuracy -50%
                                (2096360318, 0.0, 0.35),   # Deviation +35%
                                (1228813405, 0.0, -0.40),  # Recoil Reset -40%
                            ],
                            duration=20.0,
                        )
                    ],
                    explanation="20s optics disruption reducing moving accuracy and recoil recovery",
                ),
                make_path(
                    3,
                    [res_disable_shooting(0.6)],
                    lh_cond=cond_eq({"$type": "FlowFire.Framework.Gameplay.Actions.WeaponSwitchedOperand, Framework", "IsConstantOperand": False}, const_bool(True)),
                    explanation="Weapon swap causes 0.6s calibration firing stall",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=20.0,
            icon_id=991851514,
            compendium_category_ids=[841],
        ),
        # --- 9 New v1.2 Event Actions (122..130) + 4 Client-Local Actions (136..139) ---
        # 22. RIOT PHALANX (122)
        122: make_action(
            sub_id=122,
            debug_name="S2CP Event - Riot Phalanx",
            name_loc_id=715,
            desc_loc_id=716,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(428),
                        res_show_particles(1994188747, 2.0),
                        res_play_sound(511768832),
                    ],
                    explanation="Host spawns Riotshield + Shock Crowd Controller + Emergency Protector squad",
                )
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=3.0,
            icon_id=740011288,
            compendium_category_ids=[841],
        ),
        # 23. ION LANCE SWEEP (123 + local 136)
        123: make_action(
            sub_id=123,
            debug_name="S2CP Event - Ion Lance Sweep",
            name_loc_id=717,
            desc_loc_id=718,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(429),
                        res_show_particles(306115468, 2.5),
                        res_play_sound(1538734200),
                    ],
                    ignore_charges=True,
                    explanation="Deploy Ion Obliterator + Sniper wave and telegraph laser strike",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(1296067265, amount=1, min_dist=8.0, max_dist=15.0, team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed Orbital Beam Laser Precision on NavMesh",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=1985682317,
            compendium_category_ids=[841],
        ),
        136: make_action(
            sub_id=136,
            debug_name="S2CP Local - Ion Lance Disruption",
            name_loc_id=733,
            desc_loc_id=734,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(306115468, 2.0),
                        res_play_sound(1538734200),
                    ],
                    explanation="Ion sweep warning VFX and audio",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (1086898307, 0.0, -0.25),  # Shield Regen -25%
                                (1979355776, 0.0, 0.25),   # Shield Regen Delay +25%
                            ],
                            duration=25.0,
                        )
                    ],
                    explanation="25s shield regen impairment",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=1985682317,
        ),
        # 24. ARC STORM FRONT (124 + local 137)
        124: make_action(
            sub_id=124,
            debug_name="S2CP Event - Arc Storm Front",
            name_loc_id=719,
            desc_loc_id=720,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(430),
                        res_show_particles(2045145083, 2.5),
                        res_play_sound(539791941),
                    ],
                    ignore_charges=True,
                    explanation="Deploy Taser + Shock Crowd Controller + K9 wave and telegraph lightning",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(1650164385, amount=2, min_dist=7.0, max_dist=14.0, team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed 2x Unstable Lightning Strike on NavMesh",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=288160468,
            compendium_category_ids=[841],
        ),
        137: make_action(
            sub_id=137,
            debug_name="S2CP Local - Arc Storm Overload",
            name_loc_id=735,
            desc_loc_id=736,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(2045145083, 2.0),
                        res_play_sound(539791941),
                    ],
                    explanation="Arc storm warning VFX and audio",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (1367031376, 0.0, -0.15),  # Movement Speed -15%
                                (1282290419, 0.0, -0.25),  # Action Cooldown Reduction -25%
                            ],
                            duration=20.0,
                        )
                    ],
                    explanation="20s movement speed and module cooldown slowdown",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=20.0,
            icon_id=288160468,
        ),
        # 25. RECOIL FEEDBACK (125 - LOCAL_ALL_PEERS)
        125: make_action(
            sub_id=125,
            debug_name="S2CP Event - Recoil Feedback",
            name_loc_id=721,
            desc_loc_id=722,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(1425385620, 2.0),
                        res_play_sound(1127676099),
                    ],
                    explanation="Recoil feedback VFX and sound",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (1791078258, 0.0, 0.35),   # Recoil +35%
                                (1203162236, 2.0, 0.0),    # Body Recoil Multiplier Flat +2.0
                                (804729314, 0.0, -0.35),   # Firing Slowdown Deduction -35%
                                (1228813405, 0.0, -0.35),  # Recoil Reset -35%
                            ],
                            duration=25.0,
                        )
                    ],
                    explanation="25s heavy recoil and destabilization",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=1542466378,
            compendium_category_ids=[841],
        ),
        # 26. THERMAL THROTTLE (126 - LOCAL_ALL_PEERS)
        126: make_action(
            sub_id=126,
            debug_name="S2CP Event - Thermal Throttle",
            name_loc_id=723,
            desc_loc_id=724,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(1977097410, 2.0),
                        res_play_sound(1405065411),
                    ],
                    explanation="Thermal throttle VFX and warning sound",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (1519688528, 0.0, 0.35),   # Heat +35%
                                (2136401399, 0.0, -0.35),  # Cooling -35%
                                (514679531, 0.0, 0.25),    # Burst-fire Delay +25%
                                (1804897078, 0.0, -0.20),  # Eject Speed -20%
                            ],
                            duration=25.0,
                        )
                    ],
                    explanation="25s cooling disruption and heat surge",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=1424082880,
            compendium_category_ids=[841],
        ),
        # 27. SIEGE SPIDER NEST (127)
        127: make_action(
            sub_id=127,
            debug_name="S2CP Event - Siege Spider Nest",
            name_loc_id=725,
            desc_loc_id=726,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(461),
                        res_show_particles(430804955, 2.5),
                        res_play_sound(511768832),
                    ],
                    ignore_charges=True,
                    explanation="Deploy armored siege spider pack and telegraph",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(1816455414, amount=2, min_dist=8.0, max_dist=15.0, team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed 2x Mine Laser Impaler on NavMesh",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=1148977167,
            compendium_category_ids=[841],
        ),
        # 28. BREACHER SPEARHEAD (128)
        128: make_action(
            sub_id=128,
            debug_name="S2CP Event - Breacher Spearhead",
            name_loc_id=727,
            desc_loc_id=728,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(462),
                        res_show_particles(430804955, 2.5),
                        res_play_sound(425872381),
                    ],
                    ignore_charges=True,
                    explanation="Deploy Juggernaut + Rare Breacher wave and telegraph",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(1372271239, amount=1, min_dist=10.0, max_dist=18.0, actions_on_entities=[mod_ref(445)], team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed Shock Trophy System with +100 Credits OnDeath bounty",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=498897811,
            compendium_category_ids=[841],
        ),
        # 29. SIGNAL DISRUPTOR (129 + local 138)
        129: make_action(
            sub_id=129,
            debug_name="S2CP Event - Signal Disruptor",
            name_loc_id=729,
            desc_loc_id=730,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(463),
                        res_show_particles(2045145083, 2.5),
                        res_play_sound(1538734200),
                    ],
                    ignore_charges=True,
                    explanation="Deploy Alarm Wheel + Sniper + Enforcer patrol and telegraph",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(1446279289, amount=1, min_dist=10.0, max_dist=18.0, actions_on_entities=[mod_ref(445)], team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed Propaganda Station with +100 Credits OnDeath bounty",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=85304937,
            compendium_category_ids=[841],
        ),
        138: make_action(
            sub_id=138,
            debug_name="S2CP Local - Signal Jamming",
            name_loc_id=737,
            desc_loc_id=738,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(2045145083, 2.0),
                        res_play_sound(1538734200),
                    ],
                    explanation="Signal jamming VFX and audio",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (845119667, 0.0, -0.25),  # Ability Effect Power -25%
                                (253863283, 0.0, -0.25),  # Item Effect Power -25%
                                (293297814, 0.0, 0.25),   # Damage Taken +25%
                            ],
                            duration=25.0,
                        )
                    ],
                    explanation="25s ability/item power drop and armor vulnerability",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=85304937,
        ),
        # 30. CROSSFIRE PROTOCOL (130 + local 139)
        130: make_action(
            sub_id=130,
            debug_name="S2CP Event - Crossfire Protocol",
            name_loc_id=731,
            desc_loc_id=732,
            paths=[
                make_path(
                    0,
                    [
                        res_spawn_headhunt(464),
                        res_show_particles(542634529, 2.5),
                        res_play_sound(1188862283),
                    ],
                    ignore_charges=True,
                    explanation="Co-op Chrono Hyper Trooper + Chrono Enforcer wave and telegraph",
                ),
                make_path(
                    3,
                    [
                        res_spawn_entity(938747270, amount=1, min_dist=10.0, max_dist=18.0, actions_on_entities=[mod_ref(445)], team_affiliation=2),
                        res_delete_self(),
                    ],
                    lh_cond=cond_gt({"$type": "FlowFire.Framework.Gameplay.Actions.TimerOperand, Framework", "IsConstantOperand": False}, const_float(2.5)),
                    ignore_charges=False,
                    explanation="One-shot 2.5s delayed Short Wave Repeater with +100 Credits OnDeath bounty",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=6.0,
            charges_consumed=1,
            icon_id=471747790,
            compendium_category_ids=[841],
        ),
        139: make_action(
            sub_id=139,
            debug_name="S2CP Local - Chrono Crossfire",
            name_loc_id=739,
            desc_loc_id=740,
            paths=[
                make_path(
                    0,
                    [
                        res_show_particles(542634529, 2.0),
                        res_play_sound(1188862283),
                    ],
                    explanation="Chrono crossfire VFX and audio",
                ),
                make_path(
                    5,
                    [
                        res_modify_stat(
                            [
                                (528272674, 0.0, -0.25),   # Reload Speed -25%
                                (2096360318, 0.0, 0.25),   # Deviation +25%
                                (293297814, 0.0, 0.15),    # Damage Taken +15%
                            ],
                            duration=25.0,
                        )
                    ],
                    explanation="25s reload slowdown, spread penalty, and increased damage taken",
                ),
            ],
            is_debuff=True,
            use_lifetime=True,
            lifetime=25.0,
            icon_id=471747790,
        ),
    }

    for aid, data in event_actions.items():
        write_json(ACTION_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{aid}.json", data)

    # 6. Idempotently tag static baseline event Actions (101..105, 107, 109..112) with Sector Events category (841) and unique Icon
    icon_by_subid = {ev["depot_action_subid"]: ev["icon_0_0_id"] for ev in EVENTS_REGISTRY["events"]}
    baseline_event_ids = (101, 102, 103, 104, 105, 107, 109, 110, 111, 112)
    patched_baseline = 0
    for aid in baseline_event_ids:
        ap = ACTION_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{aid}.json"
        data = json.loads(ap.read_text(encoding="utf-8"))
        changed = ensure_category_tag(data, 841)
        target_icon = icon_by_subid[aid]
        if (data.get("Icon") or {}).get("_idInDepot") != target_icon:
            data["Icon"] = depot_ref(target_icon)
            changed = True
        if changed:
            write_json(ap, data)
            patched_baseline += 1

    print(
        f"Generated {EVENTS_JSON_PATH.name} ({len(EVENTS_REGISTRY['events'])} events), "
        f"{len(event_actions)} event/local actions, {len(helper_actions)} helper actions, "
        f"{len(chest_actions)} chest/mimic actions, {len(waves)} headhunt waves, "
        f"{len(locs)} localization terms (tagged {patched_baseline} static baseline event actions)."
    )


if __name__ == "__main__":
    build_all()
