#!/usr/bin/env python3
"""Generator for S2CoopPlus DifficultyModifierConfig assets from depot/777001_1001/modifiers_spec.json."""

import json
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEPOT_ROOT = REPO_ROOT / "depot" / "777001_1001"
SPEC_PATH = DEPOT_ROOT / "modifiers_spec.json"
CONF_DIR = DEPOT_ROOT / "Configurations"
MOD_DIR = CONF_DIR / "DifficultyModifierConfig"
ACTION_DIR = CONF_DIR / "Action"
LOC_DIR = CONF_DIR / "LocalizationTerm"
CAT_DIR = CONF_DIR / "CategoryConfig"
COMPENDIUM_DIR = CONF_DIR / "Compendium"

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


def target(target_type: int = 0, use_range: bool = False, within_range: float = 0.0) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.TargetTypeWithRange, Framework",
        "TargetType": target_type,
        "UseRange": use_range,
        "WithinRange": float(within_range),
        "UseDirection": False,
        "Angle": 0.0,
        "Direction": 0,
        "ContainsCategoryValue": [],
        "FilterForActionOnEntity": False,
        "ActionOnEntity": None,
    }


def op(name: str, **extra) -> dict:
    d = {
        "$type": f"FlowFire.Framework.Gameplay.Actions.{name}, Framework",
        "IsConstantOperand": False,
    }
    d.update(extra)
    return d


def const_bool(val: bool = True) -> dict:
    return op("ConstantBoolOperand", IsConstantOperand=True, Value=val)


def const_float(val: float) -> dict:
    return op("ConstantFloatOperand", IsConstantOperand=True, Value=float(val))


def const_int(val: int) -> dict:
    return op("ConstantIntOperand", IsConstantOperand=True, Value=int(val))


def cond(lh: dict, operator_name: str, rh: dict, negated: bool = False) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.Condition, Framework",
        "LHOperand": lh,
        "RHOperand": rh,
        "Operator": {"$type": f"FlowFire.Framework.Gameplay.Actions.{operator_name}, Framework"},
        "Negated": negated,
    }


def cond_always() -> dict:
    return cond(const_bool(True), "EqualsOperator", const_bool(True))


def make_path(
    path_type: int,
    results: list,
    lh_cond: dict = None,
    center_cond: dict = None,
    rh_cond: dict = None,
    first_op: str = None,
    second_op: str = None,
    explanation: str = "",
) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActionPath, Framework",
        "LHCondition": lh_cond if lh_cond is not None else cond_always(),
        "FirstOperator": (
            {"$type": f"FlowFire.Framework.Gameplay.Actions.{first_op}, Framework"}
            if first_op
            else None
        ),
        "CenterCondition": center_cond,
        "SecondOperator": (
            {"$type": f"FlowFire.Framework.Gameplay.Actions.{second_op}, Framework"}
            if second_op
            else None
        ),
        "RHCondition": rh_cond,
        "Results": results,
        "Type": path_type,
        "InputButtonState": 1,
        "IgnoreCharges": True,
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


def res_modify_stat(stats: list, duration: float = 0.0, remove_on_delete: bool = True) -> dict:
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
        "Targets": [target()],
        "RemoveResultOnActionDeletion": remove_on_delete,
    }


def res_modify_shield_pct(fraction: float) -> dict:
    # Verified against 0_0_742302358: ModifyingType=1 uses fraction of max shield (-0.25 = -25%)
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyCurrentShield, Framework",
        "Amount": float(fraction),
        "ScalingCoefficient": 0.0,
        "ModifyingType": 1,
        "ShowInTooltip": True,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_heal_pct(pct: float) -> dict:
    # Verified against 0_0_1849203679 (100.0) and 0_0_584225830 (3.0): percentage 0..100
    return {
        "$type": "Framework.Gameplay.Actions.ActionResults.HealEntity, Framework",
        "HealInfo": {
            "$type": "Framework.Gameplay.Attack.Heal, Framework",
            "MaxHealthPercentageHealAmount": float(pct),
            "EstimatedByteSize": 13,
        },
        "NumberOfRays": 12,
        "Range": 0.0,
        "ShowInTooltip": True,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_disable_shooting(duration: float) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.DisableShooting, Framework",
        "Duration": float(duration),
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_reduce_heat(amount: float) -> dict:
    # Positive amount vents heat; negative amount adds heat
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ReduceWeaponHeat, Framework",
        "amount": float(amount),
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_deal_damage_self(base_dmg: float, max_hp_pct: float = 6.0) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.DealDamage, Framework",
        "DamageInfo": {
            "$type": "FlowFire.Framework.Gameplay.Attack.AttackDamage, Framework",
            "BaseDamage": float(base_dmg),
            "DamageMultiplierAtDistances": [],
            "CurrentHPPercentageBonusDamage": 0.0,
            "CurrentHPPercentageMaximumBonusDamage": 0.0,
            "MaxHPPercentageBonusDamage": float(max_hp_pct),
            "MaxHPPercentageMaximumBonusDamage": 400.0,
            "ArmorPenetration": 30.0,
            "BackstabHitDamageMultiplier": 1.0,
            "IgnoreFriendlyFireModifiers": True,
        },
        "NumberOfRays": 1,
        "Range": 0.0,
        "ShowInTooltip": True,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_aoe_damage_at_self(radius: float, dmg: float) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.AOEDamageAtSelf, Framework",
        "Radius": float(radius),
        "DamageAmount": float(dmg),
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_push_back_enemies(radius: float, strength: int) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.PushBackInArea, Framework",
        "Strenght": int(strength),
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target(target_type=7, use_range=True, within_range=radius)],
        "RemoveResultOnActionDeletion": False,
    }


def res_weapon_ammo_speed(value: float) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActionResults.ModifyWeaponAmmoSpeedModifier, Framework",
        "Value": float(value),
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": True,
    }


def res_spawn_explosion_enemy_death(ammo_0_0_id: int, mult: float = 0.65) -> dict:
    # Verified per #14 & 0_0_1155261727: TeamAffiliation=1 (OwnTeam), SpawnPosition=7, SnapToNavMesh=false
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
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_modify_credits(amount: float, use_gain_stat: bool = False) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyCurrency, Framework",
        "CurrencyConfig": depot_ref(1010736343),
        "Amount": float(amount),
        "UseCurrencyGainStat": use_gain_stat,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_modify_plating(amount: int) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyCurrentPlating, Framework",
        "Amount": int(amount),
        "ShowInTooltip": True,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def op_class_ability_used() -> dict:
    return op(
        "OnClassAbilityUsed",
        FilterCategories=[
            depot_ref(1657723290),
            depot_ref(1960969756),
            depot_ref(144390705),
            depot_ref(1853708729),
        ],
    )


def res_modify_stacks(amount: float) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyStacks, Framework",
        "Amount": float(amount),
        "ApplyOnSelf": True,
        "ActionTypeFilter": [],
        "ExtraSpecificActions": [],
        "TechnologyTypes": [],
        "FilterCategories": [],
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_reset_stacks() -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ResetStacks, Framework",
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_chamber_ammo_from_backpack(amount: int) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ModifyAmmoMagazine, Framework",
        "Amount": int(amount),
        "AmountIsPercentageOfMagazineSize": False,
        "OnlyOnActiveWeapon": True,
        "TakeItFromTheBackpack": True,
        "ScalingCoefficient": 0.0,
        "Duration": 0.0,
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_play_sound(clip_id: int, volume: float = 0.9) -> dict:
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
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_show_particles(vfx_id: int, duration: float = 1.5) -> dict:
    return {
        "$type": "FlowFire.Framework.Gameplay.Actions.ActionResults.ShowParticles, Framework",
        "ParticleSystem": depot_ref(vfx_id),
        "RootTransformName": "",
        "Duration": float(duration),
        "Weight": 1,
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def res_screen_effect(effect_type: int, duration: float = 1.2, peak: float = 0.35) -> dict:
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
        "Targets": [target()],
        "RemoveResultOnActionDeletion": False,
    }


def build_paths_for_kind(kind: str) -> tuple:
    """Returns (paths, use_stacks, max_stacks, remove_on_death)."""
    if kind == "hair_trigger_bolt_players":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(53888177, 0.0, 0.45), (1804897078, 0.0, -0.25)])],
                    explanation="Jamming Chance +45%, Eject Speed -25%",
                ),
                make_path(
                    3,
                    [
                        res_disable_shooting(2.0),
                        res_modify_shield_pct(-0.35),
                        res_play_sound(1127676099),
                        res_show_particles(1425385620, 1.5),
                    ],
                    lh_cond=cond(op("ActiveReloadFailedOperand"), "EqualsOperator", const_bool(True)),
                    explanation="Failed active reload locks firing for 2s and drains 35% shield",
                ),
                make_path(
                    3,
                    [
                        res_modify_stat([(234734667, 0.0, 0.15), (957670142, 8.0, 0.0)], duration=6.0),
                        res_reduce_heat(0.30),
                    ],
                    lh_cond=cond(op("ActiveReloadSuccessOperand"), "EqualsOperator", const_bool(True)),
                    explanation="Perfect active reload grants 6s +15% weapon damage, +8 flat crit chance, and vents 30% heat",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "redline_cooling_players":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(1519688528, 0.0, 0.45), (2136401399, 0.0, -0.30)])],
                    explanation="Heat +45%, Cooling -30%",
                ),
                make_path(
                    4,
                    [res_modify_stat([(234734667, 0.0, 0.15), (1634668876, 0.0, 0.12)])],
                    lh_cond=cond(op("CurrentHeatOperand"), "BiggerThanOperator", const_float(0.6)),
                    explanation="High weapon heat (>60%) grants +15% weapon damage and +12% fire rate",
                ),
                make_path(
                    3,
                    [
                        res_deal_damage_self(40.0, 9.0),
                        res_aoe_damage_at_self(6.0, 160.0),
                        res_push_back_enemies(6.0, 14),
                        res_show_particles(1977097410, 1.5),
                        res_screen_effect(27, duration=1.2, peak=0.4),
                    ],
                    lh_cond=cond(op("WeaponOverheatedOperand"), "EqualsOperator", const_bool(True)),
                    explanation="Overheat deals 40 + 9% max HP self-damage and releases a 6m 160-damage blast and pushback",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "ricochet_kickback_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (1203162236, 3.0, 0.0),    # BodyRecoilMultiplier Flat +3.0 on base 1.0
                            (1791078258, 0.0, 0.40),   # Recoil +40%
                            (1536749105, 60.0, 0.0),   # DeflectionRicochetChance Flat +60.0
                            (1573549127, 0.0, 0.10),   # Movement Accuracy +10%
                            (559326214, 10.0, 0.0),    # Armor Penetration Flat +10
                        ])
                    ],
                    explanation="Body Recoil +3.0 flat, Recoil +40%, Deflection Ricochet +60%, Moving Accuracy +10%, Armor Pen +10 flat",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "ricochet_kickback_hostiles":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (1536749105, 60.0, 0.0),
                            (234734667, 0.0, 0.25),
                            (153599829, 0.0, 0.20),
                        ]),
                        res_weapon_ammo_speed(0.25),
                    ],
                    explanation="Hostiles gain +60 flat deflection ricochet, +25% projectile speed, +25% weapon damage, and +20% max health",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "dead_stop_players":
        return (
            [
                make_path(
                    4,
                    [
                        res_modify_stat([(293297814, 0.0, 0.45), (1979355776, 0.0, 0.65)]),
                        res_show_particles(430804955, 1.0),
                    ],
                    lh_cond=cond(op("StandingStillTime", ResetOnTrigger=False), "BiggerThanOperator", const_float(2.0)),
                    explanation="Standing still >2.0s raises damage taken +45% and shield regen delay +65%",
                ),
                make_path(
                    3,
                    [
                        res_modify_shield_pct(-0.12),
                        res_play_sound(1405065411, 0.7),
                    ],
                    lh_cond=cond(op("StandingStillTime", ResetOnTrigger=False), "BiggerThanOperator", const_float(2.0)),
                    first_op="AndOperator",
                    center_cond=cond(op("TimerOperand"), "BiggerThanOperator", const_float(2.0)),
                    explanation="Standing still >2.0s drains 12% shield every 2.0s",
                ),
                make_path(
                    4,
                    [
                        res_modify_stat([
                            (1367031376, 0.0, 0.08),   # Movement Speed +8%
                            (721939199, 8.0, 0.0),     # Dodge Chance Flat +8
                            (1573549127, 0.0, 0.15),   # Movement Accuracy +15%
                        ])
                    ],
                    lh_cond=cond(op("StandingStillTime", ResetOnTrigger=False), "SmallerThanOperator", const_float(0.25)),
                    explanation="Staying mobile (<0.25s still) grants +8% speed, +8 flat dodge, and +15% moving accuracy",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "dead_stop_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([
                        (1546986520, 0.0, 0.35),
                        (1367031376, 0.0, 0.25),
                        (234734667, 0.0, 0.25),
                        (153599829, 0.0, 0.25),
                    ])],
                    explanation="Hostiles gain +35% detection range, +25% speed, +25% weapon damage, and +25% max health",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "volatile_reactors_players":
        return (
            [
                make_path(
                    3,
                    [
                        res_modify_shield_pct(0.05),
                        res_reduce_heat(0.25),
                    ],
                    lh_cond=cond(op("OnWeakpointKilledOther", HitTarget=2), "EqualsOperator", const_bool(True)),
                    explanation="Weakpoint kills restore 5% shield and vent 25% weapon heat",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "volatile_reactors_hostiles":
        return (
            [
                make_path(
                    3,
                    [
                        res_spawn_explosion_enemy_death(1257155239, 0.65),
                        res_play_sound(1405065411, 0.8),
                    ],
                    lh_cond=cond(op("OnDeath"), "EqualsOperator", const_bool(True)),
                    first_op="AndOperator",
                    center_cond=cond(op("RandomPercentage", Chance=60.0, LuckScale=0.0), "EqualsOperator", const_bool(True)),
                    explanation="60% chance for enemy to detonate on death (TeamAffiliation 1, SpawnPosition 7, SnapToNavMesh false)",
                ),
                make_path(
                    3,
                    [
                        res_modify_stat([(1634668876, 0.0, 0.35), (1367031376, 0.0, 0.25)], duration=5.0),
                        res_show_particles(1662713762, 1.5),
                    ],
                    lh_cond=cond(op("EntityDiedNear", TargetRelationship=1, MaxDistance=8.0), "EqualsOperator", const_bool(True)),
                    explanation="Nearby hostiles enrage for 5s (+35% fire rate, +25% speed) when an ally unit dies within 8m",
                ),
                make_path(
                    5,
                    [res_modify_stat([(153599829, 0.0, 0.25), (234734667, 0.0, 0.20)])],
                    explanation="Hostiles deploy with +25% max health and +20% weapon damage",
                ),
            ],
            False,
            0,
            False,
        )

    if kind == "squad_tether_players":
        tether_buff = res_modify_stat([
            (528272674, 0.0, 0.10),   # Reload Speed +10%
            (1086898307, 0.0, 0.10),  # Shield Regen +10%
            (234734667, 0.0, 0.08),   # Weapon Damage +8%
        ])
        tether_debuff = res_modify_stat([
            (293297814, 0.0, 0.35),   # Damage Taken +35%
            (1086898307, 0.0, -0.35), # Shield Regen -35%
        ])
        return (
            [
                make_path(
                    4,
                    [tether_buff],
                    lh_cond=cond(op("PlayerEntityAmountOperand"), "BiggerOrEqualsThanOperator", const_int(2)),
                    first_op="AndOperator",
                    center_cond=cond(
                        op("EntitiesWithinRangeAmountOperand", Radius=14.0, FilterByTeam=True, TeamRelation=0),
                        "BiggerThanOperator",
                        const_int(1),
                    ),
                    explanation="Co-op within 14m of an ally: +10% reload, +10% shield regen, and +8% weapon damage",
                ),
                make_path(
                    4,
                    [tether_debuff, res_show_particles(2045145083, 1.0)],
                    lh_cond=cond(op("PlayerEntityAmountOperand"), "BiggerOrEqualsThanOperator", const_int(2)),
                    first_op="AndOperator",
                    center_cond=cond(
                        op("EntitiesWithinRangeAmountOperand", Radius=14.0, FilterByTeam=True, TeamRelation=0),
                        "SmallerOrEqualsThanOperator",
                        const_int(1),
                    ),
                    explanation="Co-op separated >14m from allies: +35% damage taken and -35% shield regen",
                ),
                make_path(
                    4,
                    [tether_buff],
                    lh_cond=cond(op("PlayerEntityAmountOperand"), "SmallerThanOperator", const_int(2)),
                    first_op="AndOperator",
                    center_cond=cond(op("CombatStateOperand", IsInCombat=True), "EqualsOperator", const_bool(True)),
                    second_op="AndOperator",
                    rh_cond=cond(
                        op("EntityWithinRangeOperand", Radius=10.0, Mode=2, TeamRelation=1),
                        "EqualsOperator",
                        const_bool(True),
                    ),
                    explanation="Solo in combat within 10m of enemies: +10% reload, +10% shield regen, and +8% weapon damage",
                ),
                make_path(
                    4,
                    [tether_debuff],
                    lh_cond=cond(op("PlayerEntityAmountOperand"), "SmallerThanOperator", const_int(2)),
                    first_op="AndOperator",
                    center_cond=cond(op("CombatStateOperand", IsInCombat=True), "EqualsOperator", const_bool(True)),
                    second_op="AndOperator",
                    rh_cond=cond(
                        op("EntityWithinRangeOperand", Radius=10.0, Mode=2, TeamRelation=1),
                        "EqualsOperator",
                        const_bool(False),
                    ),
                    explanation="Solo in combat >10m from enemies: +35% damage taken and -35% shield regen",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "squad_tether_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(153599829, 0.0, 0.35), (234734667, 0.0, 0.25)])],
                    explanation="Hostiles gain +35% max health and +25% weapon damage",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "blood_tax_players":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(1484611222, 0.0, -0.35), (528266393, 0.0, -0.35)])],
                    explanation="Base Currency Gain -35% and Healing Gain -35%",
                ),
                make_path(
                    3,
                    [res_modify_credits(8.0, use_gain_stat=False)],
                    lh_cond=cond(op("OnWeakpointKilledOther", HitTarget=2), "EqualsOperator", const_bool(True)),
                    explanation="Weakpoint kills grant flat +8 Credits (UseCurrencyGainStat: false)",
                ),
                make_path(
                    3,
                    [
                        res_modify_credits(-45.0, use_gain_stat=False),
                        res_play_sound(34635018, 0.8),
                    ],
                    lh_cond=cond(op("GetHitOperand", HitTarget=2), "EqualsOperator", const_bool(True)),
                    first_op="AndOperator",
                    center_cond=cond(op("CurrentShieldOperand"), "SmallerOrEqualsThanOperator", const_float(0.0)),
                    explanation="Health hit with 0 shield deducts 45 Credits",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "blood_tax_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(234734667, 0.0, 0.30), (79595502, 30.0, 0.0), (153599829, 0.0, 0.25)])],
                    explanation="Hostiles gain +30% weapon damage, +30 flat armor, and +25% max health",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "siphon_protocol_players":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(528266393, 0.0, -0.65), (1086898307, 0.0, -0.60)])],
                    explanation="Healing Gain -65%, Shield Regen -60%",
                ),
                make_path(
                    3,
                    [
                        res_modify_shield_pct(-0.10),
                        res_screen_effect(29, duration=0.8, peak=0.25),
                    ],
                    lh_cond=cond(op("CombatStateOperand", IsInCombat=True), "EqualsOperator", const_bool(True)),
                    first_op="AndOperator",
                    center_cond=cond(op("TimerOperand"), "BiggerThanOperator", const_float(4.0)),
                    explanation="In combat, steadily drains 10% shield every 4s",
                ),
                make_path(
                    3,
                    [
                        res_heal_pct(3.5),
                        res_modify_shield_pct(0.08),
                        res_modify_stacks(1.0),
                    ],
                    lh_cond=cond(op("OnKilledOther", HitTarget=2), "EqualsOperator", const_bool(True)),
                    explanation="Kills heal 3.5% max HP, restore 8% shield, and add +1 stack (max 5)",
                ),
                make_path(
                    4,
                    [res_modify_stat([(1367031376, 0.0, 0.06), (957670142, 5.0, 0.0)])],
                    lh_cond=cond(op("CurrentStacks"), "BiggerOrEqualsThanOperator", const_int(2)),
                    explanation="2+ stacks: +6% movement speed and +5 flat crit chance",
                ),
                make_path(
                    4,
                    [res_modify_stat([(1367031376, 0.0, 0.06), (957670142, 5.0, 0.0)])],
                    lh_cond=cond(op("CurrentStacks"), "BiggerOrEqualsThanOperator", const_int(4)),
                    explanation="4+ stacks: additional +6% movement speed and +5 flat crit chance",
                ),
                make_path(
                    3,
                    [res_reset_stacks()],
                    lh_cond=cond(op("CombatEnded"), "EqualsOperator", const_bool(True)),
                    explanation="Reset stacks when combat ends",
                ),
            ],
            True,
            5,
            True,
        )

    if kind == "siphon_protocol_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([
                        (606539294, 0.0, 0.65),
                        (1183071701, 0.0, 0.35),
                        (153599829, 0.0, 0.25),
                        (234734667, 0.0, 0.20),
                    ])],
                    explanation="Hostiles gain +65% Shield Steal, +35% Damage Against Health, +25% max health, and +20% weapon damage",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "live_ordnance_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (2103077045, 0.0, -1.0),   # Friendly Explosion Damage Resistance -100% (base 0.25 -> 0)
                            (164151104, 0.0, -0.60),   # Explosion Damage Resistance -60%
                            (1612383481, 0.0, 0.12),   # Weakpoint Damage +12%
                            (559326214, 10.0, 0.0),    # Armor Penetration Flat +10
                            (1367031376, 0.0, 0.08),   # Movement Speed +8%
                        ])
                    ],
                    explanation="-100% friendly blast resist, -60% blast resist, +12% weakpoint damage, +10 flat armor pen, +8% speed",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "live_ordnance_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(234734667, 0.0, 0.35), (153599829, 0.0, 0.25), (164151104, 0.0, -0.20)])],
                    explanation="Hostiles gain +35% weapon damage and +25% max health, but -20% explosion resistance",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "tactical_scarcity_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (1182949949, 0.0, -0.35),  # Magazine Size -35%
                            (1918259688, 0.0, -0.40),  # Spare Ammunition -40%
                            (829629665, 0.0, -0.35),   # Ammo Gained -35%
                            (234734667, 0.0, 0.12),    # Weapon Damage +12%
                            (553742972, 0.0, 0.15),    # Critical Damage +15%
                        ])
                    ],
                    explanation="-35% magazine size, -40% reserve ammo, -35% ammo gained, +12% weapon damage, +15% crit damage",
                ),
                make_path(
                    3,
                    [res_chamber_ammo_from_backpack(1)],
                    lh_cond=cond(op("OnWeakpointKilledOther", HitTarget=2), "EqualsOperator", const_bool(True)),
                    explanation="Weakpoint kills chamber 1 round directly from reserve backpack",
                ),
                make_path(
                    3,
                    [
                        res_reduce_heat(-0.40),
                        res_modify_stat([(53888177, 0.0, 0.75), (1519688528, 0.0, 0.50)], duration=8.0),
                        res_play_sound(1127676099),
                        res_show_particles(1425385620, 1.5),
                    ],
                    lh_cond=cond(op("EjectStartedOperand"), "EqualsOperator", const_bool(True)),
                    first_op="AndOperator",
                    center_cond=cond(op("CurrentAmmoAmountInMagazine"), "BiggerThanOperator", const_int(0)),
                    explanation="Early eject with rounds remaining adds 40% heat and 8s +75% jamming / +50% heat",
                ),
            ],
            False,
            0,
            True,
        )

    # --- v1.2 Modifiers (261..268 -> Actions 518..533) ---
    if kind == "plating_protocol_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (822887716, 0.0, -0.45),   # Max Shield -45%
                            (1086898307, 0.0, -0.40),  # Shield Regen -40%
                            (315522689, 1.0, 0.0),     # Max Plating Flat +1
                            (79595502, 10.0, 0.0),     # Armor Flat +10
                        ])
                    ],
                    explanation="Max Shield -45%, Shield Regen -40%, Max Plating Flat +1, Armor Flat +10",
                ),
                make_path(
                    3,
                    [res_modify_plating(1)],
                    lh_cond=cond(op("OnKilledOther", HitTarget=2), "EqualsOperator", const_bool(True)),
                    explanation="Kills restore 1 plating via ModifyCurrentPlating",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "plating_protocol_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(79595502, 35.0, 0.0), (1775744413, 0.0, 0.35), (153599829, 0.0, 0.25)])],
                    explanation="Hostiles gain Armor Flat +35, +35% Damage Against Shield, and +25% max health",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "glass_capacitor_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (153599829, 0.0, -0.30),   # Max Health -30%
                            (1979355776, 0.0, 0.45),   # Shield Regen Delay +45%
                            (845119667, 0.0, 0.15),    # Ability Effect Power +15%
                            (253863283, 0.0, 0.12),    # Item Effect Power +12%
                            (1282290419, 0.0, 0.10),   # Action Cooldown Reduction +10%
                        ])
                    ],
                    explanation="Max Health -30%, Shield Regen Delay +45%, Ability Power +15%, Item Power +12%, Cooldown Reduction +10%",
                ),
                make_path(
                    3,
                    [
                        res_reduce_heat(0.15),
                        res_modify_shield_pct(0.04),
                    ],
                    lh_cond=cond(op_class_ability_used(), "EqualsOperator", const_bool(True)),
                    explanation="Using class ability vents 0.15 heat and restores 4% shield",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "glass_capacitor_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(1634668876, 0.0, 0.35), (234734667, 0.0, 0.30), (153599829, 0.0, 0.20)])],
                    explanation="Hostiles gain +35% Fire Rate, +30% Weapon Damage, and +20% max health",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "flank_doctrine_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (153599829, 0.0, -0.25),   # Max Health -25%
                            (293297814, 0.0, 0.30),    # Damage Taken +30%
                            (1622060982, 0.0, 0.20),   # Backstab Damage +20%
                            (1612383481, 0.0, 0.12),   # Weakpoint Damage +12%
                            (1367031376, 0.0, 0.08),   # Movement Speed +8%
                        ])
                    ],
                    explanation="Max Health -25%, Damage Taken +30%, Backstab +20%, Weakpoint +12%, Speed +8%",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "flank_doctrine_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([
                        (1367031376, 0.0, 0.30),
                        (1546986520, 0.0, 0.30),
                        (234734667, 0.0, 0.25),
                        (153599829, 0.0, 0.20),
                    ])],
                    explanation="Hostiles gain +30% Movement Speed, +30% Detection Range, +25% Weapon Damage, and +20% max health",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "kinetic_surge_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (1791078258, 0.0, 0.45),   # Recoil +45%
                            (2096360318, 0.0, 0.35),   # Deviation +35%
                            (394021260, 12.0, 0.0),    # ExtraShotChance Flat +12
                            (1253815232, 8.0, 0.0),    # NoAmmoCostChance Flat +8
                            (566107992, 0.0, 0.12),    # Damage Against Armor +12%
                        ])
                    ],
                    explanation="Recoil +45%, Deviation +35%, ExtraShot Flat +12, NoAmmoCost Flat +8, Damage vs Armor +12%",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "kinetic_surge_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(153599829, 0.0, 0.35), (1634668876, 0.0, 0.30), (234734667, 0.0, 0.20)])],
                    explanation="Hostiles gain +35% Max Health, +30% Fire Rate, and +20% Weapon Damage",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "berserk_calibration_players":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(528266393, 0.0, -0.45), (822887716, 0.0, -0.35)])],
                    explanation="Healing Gain -45%, Max Shield -35%",
                ),
                make_path(
                    4,
                    [
                        res_modify_stat([
                            (234734667, 0.0, 0.15),    # Weapon Damage +15%
                            (1634668876, 0.0, 0.12),   # Fire Rate +12%
                            (721939199, 8.0, 0.0),     # Dodge Chance Flat +8
                        ])
                    ],
                    lh_cond=cond(op("CurrentHealthPercentageOperand"), "SmallerThanOperator", const_float(50.0)),
                    explanation="Below 50% HP: Weapon Damage +15%, Fire Rate +12%, Dodge Chance Flat +8",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "berserk_calibration_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(234734667, 0.0, 0.35), (1183071701, 0.0, 0.35), (153599829, 0.0, 0.25)])],
                    explanation="Hostiles gain +35% Weapon Damage, +35% Damage Against Health, and +25% max health",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "heavy_trigger_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (804729314, 0.0, -0.45),   # Firing Slowdown Deduction -45%
                            (528272674, 0.0, -0.25),   # Reload Speed -25%
                            (514679531, 0.0, 0.30),    # Burst-fire Delay +30%
                            (234734667, 0.0, 0.15),    # Weapon Damage +15%
                            (553742972, 0.0, 0.15),    # Critical Damage +15%
                            (1656111998, 0.0, 0.12),   # Damage Against Elite +12%
                        ])
                    ],
                    explanation="Firing Slowdown Deduction -45%, Reload -25%, Burst Delay +30%, Weapon/Crit +15%, Elite +12%",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "heavy_trigger_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(153599829, 0.0, 0.35), (79595502, 30.0, 0.0), (234734667, 0.0, 0.20)])],
                    explanation="Hostiles gain +35% Max Health, Armor Flat +30, and +20% Weapon Damage",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "bounty_protocol_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (822887716, 0.0, -0.30),   # Max Shield -30%
                            (1791078258, 0.0, 0.35),   # Recoil +35%
                            (721592125, 0.0, 0.12),    # Damage Against Boss +12%
                            (1656111998, 0.0, 0.12),   # Damage Against Elite +12%
                            (1194891647, 0.0, 0.15),   # Pickup Find Chance +15%
                        ])
                    ],
                    explanation="Max Shield -30%, Recoil +35%, Boss/Elite Damage +12%, Pickup Find Chance +15%",
                ),
                make_path(
                    3,
                    [res_modify_credits(12.0, use_gain_stat=False)],
                    lh_cond=cond(op("Operands.OnMultiKilled"), "EqualsOperator", const_bool(True)),
                    explanation="Multikills award +12 flat Credits (UseCurrencyGainStat: false)",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "bounty_protocol_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(153599829, 0.0, 0.40), (234734667, 0.0, 0.30), (1634668876, 0.0, 0.15)])],
                    explanation="Hostiles gain +40% Max Health, +30% Weapon Damage, and +15% Fire Rate",
                )
            ],
            False,
            0,
            True,
        )

    if kind == "shield_overload_players":
        return (
            [
                make_path(
                    5,
                    [
                        res_modify_stat([
                            (822887716, 0.0, 0.15),    # Max Shield +15%
                            (1086898307, 0.0, 0.10),   # Shield Regen +10%
                            (1979355776, 0.0, 0.55),   # Shield Regen Delay +55%
                        ])
                    ],
                    explanation="Max Shield +15%, Shield Regen +10%, Shield Regen Delay +55%",
                ),
                make_path(
                    4,
                    [res_modify_stat([(293297814, 0.0, 0.50), (1367031376, 0.0, -0.25)])],
                    lh_cond=cond(op("CurrentShieldOperand"), "SmallerOrEqualsThanOperator", const_float(0.0)),
                    explanation="At zero shield: Damage Taken +50% and Movement Speed -25%",
                ),
            ],
            False,
            0,
            True,
        )

    if kind == "shield_overload_hostiles":
        return (
            [
                make_path(
                    5,
                    [res_modify_stat([(822887716, 0.0, 0.45), (1775744413, 0.0, 0.40), (153599829, 0.0, 0.25)])],
                    explanation="Hostiles gain +45% Max Shield, +40% Damage Against Shield, and +25% max health",
                )
            ],
            False,
            0,
            True,
        )

    raise ValueError(f"Unknown modifier action kind: {kind}")


def make_modifier_action(act_spec: dict) -> dict:
    paths, use_stacks, max_stacks, remove_on_death = build_paths_for_kind(act_spec["kind"])
    return {
        "$type": "FlowFire.Framework.AssetManagement.ActionConfiguration, Framework",
        "DebugName": act_spec["debug_name"],
        "ResourceID": mod_ref(act_spec["id"]),
        "ConfigState": 1,
        "Paths": paths,
        "ActionType": 11,
        "Rarity": 2,
        "IsDebuff": False,
        "CooldownDuration": 0.0,
        "MaxCharges": 1,
        "Charges": 1,
        "ChargesConsumedAmount": 0,
        "ChargesRechargeTime": 0.0,
        "ChargesRechargeTimeReduction": 0.0,
        "ChargesGrantedPerRecharge": 1,
        "ChargesFreeCostChance": 0.0,
        "RechargeChargesWhileInCooldown": False,
        "DestroyOnNoCharges": False,
        "UseActionLifetime": False,
        "ActionLifetime": 0.0,
        "UseStacks": use_stacks,
        "StartingStacks": 0,
        "MaxStacks": max_stacks,
        "CanBeUsedWhileStunned": True,
        "Icon": depot_ref(act_spec["icon_0_0_id"]),
        "IconBackground": depot_ref(1034529390),
        "ActionTechnology": None,
        "NoteDescription": None,
        "TypeDescription": depot_ref(637486302),
        "FeedbackAction": None,
        "IgnoreActionActivationUIEffects": False,
        "IgnoreAnyPathActivationUIEffects": False,
        "HideInActionBar": True,
        "ShowPopupOnGranted": False,
        "UniquePipeline": True,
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
        "Name": mod_ref(act_spec["name_loc_id"]),
        "Description": mod_ref(act_spec["desc_loc_id"]),
        "SecondayDescription": None,
        "Thumbnail": None,
        "Categories": [depot_ref(957898706)],
    }


def make_modifier_config(spec: dict) -> dict:
    mult = float(spec["multiplier"])
    return {
        "$type": "FlowFire.Framework.AssetManagement.DifficultyModifierConfig, Framework",
        "DebugName": f"S2CP Mutator - {spec['title_en']}",
        "ResourceID": mod_ref(spec["id"]),
        "ConfigState": 1,
        "Icon": depot_ref(spec["icon_0_0_id"]),
        "UseDropMechanic": False,
        "AddedExperienceGainMultiplier": mult,
        "AddedOutgameCurrencyGainMultiplier": mult,
        "AddedDifficultyMultiplier": mult,
        "ActionsOnlyPlayers": [mod_ref(aid) for aid in spec.get("player_action_ids", [])],
        "ActionsPlayerFriendlyTeams": [],
        "ActionsPlayerHostileTeams": [mod_ref(aid) for aid in spec.get("hostile_action_ids", [])],
        "ActionsAllTeams": [],
        "Name": mod_ref(spec["name_loc_id"]),
        "Description": mod_ref(spec["desc_loc_id"]),
        "SecondayDescription": mod_ref(spec["secdesc_loc_id"]),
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


def make_category_config(sub_id: int, debug_name: str, name_loc_id: int) -> dict:
    return {
        "$type": "FlowFire.Framework.AssetManagement.CategoryConfig, Framework",
        "DebugName": debug_name,
        "ResourceID": mod_ref(sub_id),
        "ConfigState": 1,
        "Parent": None,
        "Values": [],
        "Name": mod_ref(name_loc_id),
        "Description": None,
        "SecondayDescription": None,
        "Thumbnail": None,
        "Categories": [],
    }


def make_compendium_config(
    sub_id: int,
    debug_name: str,
    icon_0_0_id: int,
    filter_cat_subids: list,
    name_loc_id: int,
    desc_loc_id: int,
) -> dict:
    return {
        "$type": "FlowFire.Framework.AssetManagement.Depots.ConfigurationTypes.CompendiumConfiguration, Framework",
        "DebugName": debug_name,
        "ResourceID": mod_ref(sub_id),
        "ConfigState": 1,
        "Icon": depot_ref(icon_0_0_id),
        "UseTokens": False,
        "Token": [],
        "FilterCategories": [mod_ref(cid) for cid in filter_cat_subids],
        "SubFilterCategories": [],
        "ExcludeFilterCategories": [],
        "Name": mod_ref(name_loc_id),
        "Description": mod_ref(desc_loc_id),
        "SecondayDescription": None,
        "Thumbnail": None,
        "Categories": [],
    }


def make_compendium_modifier_action(sub_id: int, mod: dict) -> dict:
    return {
        "$type": "FlowFire.Framework.AssetManagement.ActionConfiguration, Framework",
        "DebugName": f"S2CP Compendium Mod - {mod['title_en']}",
        "ResourceID": mod_ref(sub_id),
        "ConfigState": 1,
        "Paths": [
            make_path(
                1,
                [],
                lh_cond=cond(const_bool(False), "EqualsOperator", const_bool(True)),
            )
        ],
        "ActionType": 11,
        "Rarity": 2,
        "IsDebuff": False,
        "CooldownDuration": 0.0,
        "MaxCharges": 1,
        "Charges": 1,
        "ChargesConsumedAmount": 0,
        "ChargesRechargeTime": 0.0,
        "ChargesRechargeTimeReduction": 0.0,
        "ChargesGrantedPerRecharge": 1,
        "ChargesFreeCostChance": 0.0,
        "RechargeChargesWhileInCooldown": False,
        "DestroyOnNoCharges": False,
        "UseActionLifetime": False,
        "ActionLifetime": 0.0,
        "UseStacks": False,
        "StartingStacks": 0,
        "MaxStacks": 0,
        "CanBeUsedWhileStunned": True,
        "Icon": depot_ref(mod["icon_0_0_id"]),
        "IconBackground": depot_ref(1034529390),
        "ActionTechnology": None,
        "NoteDescription": None,
        "TypeDescription": depot_ref(637486302),
        "FeedbackAction": None,
        "IgnoreActionActivationUIEffects": False,
        "IgnoreAnyPathActivationUIEffects": False,
        "HideInActionBar": True,
        "ShowPopupOnGranted": False,
        "UniquePipeline": True,
        "ShowTooltipOnGranted": False,
        "HideInMainMenu": True,
        "RemoveResultsOnEntityDeath": True,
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
        "Name": mod_ref(mod["name_loc_id"]),
        "Description": mod_ref(mod["desc_loc_id"]),
        "SecondayDescription": mod_ref(mod["secdesc_loc_id"]),
        "Thumbnail": None,
        "Categories": [mod_ref(842)],
    }


def write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def generate_compendium_assets(spec: dict) -> tuple:
    compendium_locs = [
        (821, "S2CP Compendium - Sector Events Name", "Compendium tab title", "Sector Events", "События сектора"),
        (822, "S2CP Compendium - Sector Modifiers Name", "Compendium tab title", "Sector Modifiers", "Модификаторы сектора"),
        (823, "S2CP Category - Sector Events Name", "Category title", "Sector Events", "События сектора"),
        (824, "S2CP Category - Sector Modifiers Name", "Category title", "Sector Modifiers", "Модификаторы сектора"),
        (
            825,
            "S2CP Compendium - Sector Events Desc",
            "Compendium tab description",
            "Dynamic sector threats and encounters triggered during a run.",
            "Динамические угрозы и столкновения сектора во время забега.",
        ),
        (
            826,
            "S2CP Compendium - Sector Modifiers Desc",
            "Compendium tab description",
            "Optional lobby rules that alter combat risk, pacing, and rewards.",
            "Дополнительные правила лобби, меняющие риск, темп боя и награды.",
        ),
    ]
    for lid, dname, ctx, en, ru in compendium_locs:
        write_json(LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{lid}.json", make_loc(lid, dname, ctx, en, ru))

    categories = [
        (841, "S2CP Category - Sector Events", 823),
        (842, "S2CP Category - Sector Modifiers", 824),
    ]
    for cid, dname, nloc in categories:
        write_json(CAT_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{cid}.json", make_category_config(cid, dname, nloc))

    compendiums = [
        (861, "S2CP Compendium - Sector Events", 68107479, [841], 821, 825),
        (862, "S2CP Compendium - Sector Modifiers", 514639071, [842], 822, 826),
    ]
    for comp_id, dname, icon_id, fcats, nloc, dloc in compendiums:
        write_json(
            COMPENDIUM_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{comp_id}.json",
            make_compendium_config(comp_id, dname, icon_id, fcats, nloc, dloc),
        )

    mods = spec["modifiers"]
    expected_ids = list(range(201, 207)) + list(range(251, 271))
    actual_ids = [m["id"] for m in mods]
    if actual_ids != expected_ids:
        raise ValueError(f"Expected modifier IDs {expected_ids}, got {actual_ids}")

    demo_count = 0
    for idx_offset, mod in enumerate(mods):
        demo_id = 940 if mod["id"] == 270 else (871 + idx_offset)
        write_json(ACTION_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{demo_id}.json", make_compendium_modifier_action(demo_id, mod))
        demo_count += 1

    return len(categories), len(compendiums), len(compendium_locs), demo_count


def generate() -> None:
    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    mod_count = 0
    act_count = 0
    loc_count = 0

    for m in spec["modifiers"]:
        if not m.get("generated", False):
            mod_path = MOD_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{m['id']}.json"
            if mod_path.is_file():
                mod_data = json.loads(mod_path.read_text(encoding="utf-8"))
                if (mod_data.get("Icon") or {}).get("_idInDepot") != m["icon_0_0_id"]:
                    mod_data["Icon"] = depot_ref(m["icon_0_0_id"])
                    write_json(mod_path, mod_data)
            continue

        # DifficultyModifierConfig
        write_json(MOD_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{m['id']}.json", make_modifier_config(m))
        mod_count += 1

        # Modifier LocalizationTerms (Name, Desc, SecDesc)
        write_json(
            LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{m['name_loc_id']}.json",
            make_loc(m["name_loc_id"], f"S2CP Mod - {m['title_en']} Name", "Modifier title", m["title_en"], m["title_ru"]),
        )
        write_json(
            LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{m['desc_loc_id']}.json",
            make_loc(m["desc_loc_id"], f"S2CP Mod - {m['title_en']} Desc", "Modifier description", m["desc_en"], m["desc_ru"]),
        )
        write_json(
            LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{m['secdesc_loc_id']}.json",
            make_loc(m["secdesc_loc_id"], f"S2CP Mod - {m['title_en']} SecDesc", "Modifier summary", m["secdesc_en"], m["secdesc_ru"]),
        )
        loc_count += 3

        # Player & Hostile Actions + their LocalizationTerms
        for act in m.get("player_actions", []) + m.get("hostile_actions", []):
            write_json(ACTION_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{act['id']}.json", make_modifier_action(act))
            act_count += 1
            write_json(
                LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{act['name_loc_id']}.json",
                make_loc(act["name_loc_id"], f"{act['debug_name']} Name", "Modifier action title", act["name_en"], act["name_ru"]),
            )
            write_json(
                LOC_DIR / f"{CREATOR_ID}_{DEPOT_ID}_{act['desc_loc_id']}.json",
                make_loc(act["desc_loc_id"], f"{act['debug_name']} Desc", "Modifier action description", act["desc_en"], act["desc_ru"]),
            )
            loc_count += 2

    cat_count, comp_count, comp_loc_count, demo_act_count = generate_compendium_assets(spec)

    print(
        f"Generated {mod_count} DifficultyModifierConfigs, {act_count} modifier Actions, "
        f"{demo_act_count} Compendium demo Actions, {cat_count} CategoryConfigs, "
        f"{comp_count} Compendiums, and {loc_count + comp_loc_count} LocalizationTerms from {SPEC_PATH.name}."
    )


if __name__ == "__main__":
    generate()
