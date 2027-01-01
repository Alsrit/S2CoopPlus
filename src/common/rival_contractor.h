#ifndef S2CP_RIVAL_CONTRACTOR_H
#define S2CP_RIVAL_CONTRACTOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Judge Contractor (v1.6.0, Modifier 777001_1001_270):
 * Pure deterministic C17 contract planner (0% AI/LLM, 0% network I/O).
 * Scales squad composition, weapon tiers, combat modules, and Credits bounty
 * strictly by floor tier (1, 2, 3+) and party size (1..4). */

#define S2CP_RIVAL_ROLE_COUNT        8u
#define S2CP_RIVAL_ROLE_JUDGE        3u  /* 0_0_1727018992 Unit - SAT [HH] Judge */
#define S2CP_RIVAL_MAX_SQUAD         4u
#define S2CP_RIVAL_PERK_COUNT        10u
#define S2CP_RIVAL_PERK_NONE         0xFFu
#define S2CP_RIVAL_WEAPON_COUNT      10u /* 0..2 light, 3..5 medium, 6..9 heavy */
#define S2CP_RIVAL_WEAPON_LIGHT_LO   0u
#define S2CP_RIVAL_WEAPON_LIGHT_HI   2u
#define S2CP_RIVAL_WEAPON_MED_LO     3u
#define S2CP_RIVAL_WEAPON_MED_HI     5u
#define S2CP_RIVAL_WEAPON_HEAVY_LO   6u
#define S2CP_RIVAL_WEAPON_HEAVY_HI   9u

typedef struct s2cp_rival_contract_plan {
    uint8_t  floor_tier;                     /* 1, 2, or 3 (for Floor 3+) */
    uint8_t  squad_size;                     /* 1..4 */
    uint8_t  module_count;                   /* 1 (Floor 1), 1..2 (Floor 2), 2 (Floor 3+) */
    uint8_t  heavy_weapon_count;             /* 0 (Floor 1..2), <= 1 (Floor 3+) */
    uint16_t bounty_credits;                 /* Credits per living player (0 Scrap) */
    uint32_t bounty_action_id;               /* Depot 777001_1001 Action 1081..1092 */
    float    hp_bonus_mod;                   /* Modest honest HP scaling (0 plating/shield-regen) */
    uint8_t  roles[S2CP_RIVAL_MAX_SQUAD];    /* 0..7 (distinct; slot 0 == JUDGE on Floor 3+) */
    uint8_t  perks_a[S2CP_RIVAL_MAX_SQUAD];  /* 0..9 */
    uint8_t  perks_b[S2CP_RIVAL_MAX_SQUAD];  /* 0..9 or S2CP_RIVAL_PERK_NONE */
    uint8_t  weapons[S2CP_RIVAL_MAX_SQUAD];  /* 0..9 */
} s2cp_rival_contract_plan_t;

/* Map raw floor index (1, 2, 3...) to tier 1, 2, or 3. */
uint8_t s2cp_rival_floor_to_tier(uint32_t floor_index);

/* Returns true iff weapon index is in Tier 1 (light), Tier 2 (medium), or Tier 3 (heavy). */
bool s2cp_rival_weapon_is_light(uint8_t weapon_idx);
bool s2cp_rival_weapon_is_medium(uint8_t weapon_idx);
bool s2cp_rival_weapon_is_heavy(uint8_t weapon_idx);

/* Map weapon index 0..9 to Depot 777001_1001 AddWeapon Action sub-ID (1051..1060). */
uint32_t s2cp_rival_weapon_action_id(uint8_t weapon_idx);

/* Map (floor_tier 1..3, squad_size 1..4) to Credits bounty amount and Action sub-ID (1081..1092). */
uint16_t s2cp_rival_bounty_credits(uint8_t floor_tier, uint8_t squad_size);
uint32_t s2cp_rival_bounty_action_id(uint8_t floor_tier, uint8_t squad_size);

/* Deterministically roll a full Judge Contract for a floor.
 * Advances *rng_state using SplitMix64. */
void s2cp_rival_roll_contract(uint64_t *rng_state,
                              uint32_t floor_index,
                              uint32_t player_count,
                              s2cp_rival_contract_plan_t *out_plan);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_RIVAL_CONTRACTOR_H */
