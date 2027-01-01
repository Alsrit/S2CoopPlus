#include "rival_contractor.h"

#include <string.h>

static uint64_t rival_splitmix64(uint64_t *state) {
    uint64_t s = (state && *state != 0ULL) ? *state : 0x524956414C313630ULL;
    s += 0x9E3779B97F4A7C15ULL;
    if (state) {
        *state = s;
    }
    uint64_t z = s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/* Weapon index -> Depot 777001_1001 AddWeapon Action sub-ID:
 *   Light  (Floor 1):  0=1051 Shotgun, 1=1058 Laser Handgun, 2=1059 Tactical SMG
 *   Medium (Floor 2):  3=1053 Chrono DMR, 4=1057 Wheels LMG, 5=1060 Assault Carbine
 *   Heavy  (Floor 3+): 6=1052 Sniper PSR, 7=1054 Ares GL, 8=1055 Shock GL, 9=1056 Missile Launcher
 */
static const uint32_t k_rival_weapon_actions[S2CP_RIVAL_WEAPON_COUNT] = {
    1051u, /* 0: Light  - Shotgun */
    1058u, /* 1: Light  - Laser Handgun */
    1059u, /* 2: Light  - Tactical SMG */
    1053u, /* 3: Medium - Chrono Marksman DMR */
    1057u, /* 4: Medium - Wheels LMG */
    1060u, /* 5: Medium - Assault Carbine */
    1052u, /* 6: Heavy  - Sniper PSR */
    1054u, /* 7: Heavy  - Ares Grenade Launcher */
    1055u, /* 8: Heavy  - Heavy Shock Grenade Launcher */
    1056u  /* 9: Heavy  - Monowheel Missile Launcher */
};

static const uint16_t k_bounty_table[3][4] = {
    { 150u, 200u, 250u, 300u }, /* Floor 1 (1..4 players) */
    { 250u, 325u, 400u, 475u }, /* Floor 2 (1..4 players) */
    { 400u, 500u, 600u, 700u }  /* Floor 3+ (1..4 players) */
};

uint8_t s2cp_rival_floor_to_tier(uint32_t floor_index) {
    if (floor_index <= 1u) {
        return 1u;
    }
    if (floor_index == 2u) {
        return 2u;
    }
    return 3u;
}

bool s2cp_rival_weapon_is_light(uint8_t weapon_idx) {
    return weapon_idx <= S2CP_RIVAL_WEAPON_LIGHT_HI;
}

bool s2cp_rival_weapon_is_medium(uint8_t weapon_idx) {
    return weapon_idx >= S2CP_RIVAL_WEAPON_MED_LO && weapon_idx <= S2CP_RIVAL_WEAPON_MED_HI;
}

bool s2cp_rival_weapon_is_heavy(uint8_t weapon_idx) {
    return weapon_idx >= S2CP_RIVAL_WEAPON_HEAVY_LO && weapon_idx <= S2CP_RIVAL_WEAPON_HEAVY_HI;
}

uint32_t s2cp_rival_weapon_action_id(uint8_t weapon_idx) {
    if (weapon_idx >= S2CP_RIVAL_WEAPON_COUNT) {
        return k_rival_weapon_actions[0];
    }
    return k_rival_weapon_actions[weapon_idx];
}

uint16_t s2cp_rival_bounty_credits(uint8_t floor_tier, uint8_t squad_size) {
    uint32_t ti = (floor_tier <= 1u) ? 0u : ((floor_tier == 2u) ? 1u : 2u);
    uint32_t si = (squad_size <= 1u) ? 0u : ((squad_size >= 4u) ? 3u : (uint32_t)(squad_size - 1u));
    return k_bounty_table[ti][si];
}

uint32_t s2cp_rival_bounty_action_id(uint8_t floor_tier, uint8_t squad_size) {
    uint32_t ti = (floor_tier <= 1u) ? 0u : ((floor_tier == 2u) ? 1u : 2u);
    uint32_t si = (squad_size <= 1u) ? 0u : ((squad_size >= 4u) ? 3u : (uint32_t)(squad_size - 1u));
    return 1081u + ti * 4u + si;
}

void s2cp_rival_roll_contract(uint64_t *rng_state,
                              uint32_t floor_index,
                              uint32_t player_count,
                              s2cp_rival_contract_plan_t *out_plan) {
    if (!out_plan) {
        return;
    }
    memset(out_plan, 0, sizeof(*out_plan));

    uint8_t tier = s2cp_rival_floor_to_tier(floor_index);
    uint8_t squad_size = (player_count < 1u) ? 1u
                       : ((player_count > S2CP_RIVAL_MAX_SQUAD) ? S2CP_RIVAL_MAX_SQUAD
                                                                : (uint8_t)player_count);

    out_plan->floor_tier       = tier;
    out_plan->squad_size       = squad_size;
    out_plan->bounty_credits   = s2cp_rival_bounty_credits(tier, squad_size);
    out_plan->bounty_action_id = s2cp_rival_bounty_action_id(tier, squad_size);
    out_plan->hp_bonus_mod     = (tier == 1u) ? 0.15f : ((tier == 2u) ? 0.25f : 0.40f);

    for (uint32_t i = 0u; i < S2CP_RIVAL_MAX_SQUAD; ++i) {
        out_plan->perks_b[i] = S2CP_RIVAL_PERK_NONE;
    }

    /* 1. Roles:
     *    - Floor 3+: slot 0 is ALWAYS Judge Commander (role 3 -> 0_0_1727018992);
     *      remaining slots are distinct roles shuffled from {0,1,2,4,5,6,7}.
     *    - Floor 1..2: distinct roles shuffled from {0,1,2,4,5,6,7} (Judge Commander reserved for Floor 3+). */
    uint8_t non_judge[S2CP_RIVAL_ROLE_COUNT - 1u] = { 0u, 1u, 2u, 4u, 5u, 6u, 7u };
    for (uint32_t i = 0u; i < (S2CP_RIVAL_ROLE_COUNT - 1u); ++i) {
        uint32_t rem = (S2CP_RIVAL_ROLE_COUNT - 1u) - i;
        uint32_t j = i + (uint32_t)(rival_splitmix64(rng_state) % (uint64_t)rem);
        uint8_t tmp = non_judge[i];
        non_judge[i] = non_judge[j];
        non_judge[j] = tmp;
    }

    if (tier >= 3u) {
        out_plan->roles[0] = S2CP_RIVAL_ROLE_JUDGE;
        for (uint32_t i = 1u; i < squad_size; ++i) {
            out_plan->roles[i] = non_judge[i - 1u];
        }
    } else {
        for (uint32_t i = 0u; i < squad_size; ++i) {
            out_plan->roles[i] = non_judge[i];
        }
    }

    /* 2. Module count per fighter:
     *    - Floor 1: strictly 1 module
     *    - Floor 2: 1 or 2 modules (deterministic 50/50 roll per contract)
     *    - Floor 3+: strictly 2 distinct modules */
    uint8_t mod_cnt = 1u;
    if (tier == 2u) {
        mod_cnt = (uint8_t)(1u + (uint8_t)(rival_splitmix64(rng_state) & 1ULL));
    } else if (tier >= 3u) {
        mod_cnt = 2u;
    }
    out_plan->module_count = mod_cnt;

    for (uint32_t i = 0u; i < squad_size; ++i) {
        uint8_t pa = (uint8_t)(rival_splitmix64(rng_state) % S2CP_RIVAL_PERK_COUNT);
        out_plan->perks_a[i] = pa;
        if (mod_cnt >= 2u) {
            uint8_t pb = (uint8_t)(rival_splitmix64(rng_state) % (S2CP_RIVAL_PERK_COUNT - 1u));
            if (pb >= pa) {
                ++pb;
            }
            out_plan->perks_b[i] = pb;
        } else {
            out_plan->perks_b[i] = S2CP_RIVAL_PERK_NONE;
        }
    }

    /* 3. Weapons:
     *    - Floor 1: Light only (0..2)
     *    - Floor 2: Medium only (3..5)
     *    - Floor 3+: Exactly 1 heavy weapon (6..9) assigned to one fighter (strict cap <= 1 heavy
     *      across the entire squad); all remaining fighters draw from Medium (3..5). */
    const uint32_t light_n = (S2CP_RIVAL_WEAPON_LIGHT_HI - S2CP_RIVAL_WEAPON_LIGHT_LO) + 1u;
    const uint32_t med_n   = (S2CP_RIVAL_WEAPON_MED_HI   - S2CP_RIVAL_WEAPON_MED_LO)   + 1u;
    const uint32_t heavy_n = (S2CP_RIVAL_WEAPON_HEAVY_HI - S2CP_RIVAL_WEAPON_HEAVY_LO) + 1u;

    if (tier == 1u) {
        out_plan->heavy_weapon_count = 0u;
        for (uint32_t i = 0u; i < squad_size; ++i) {
            out_plan->weapons[i] = (uint8_t)(S2CP_RIVAL_WEAPON_LIGHT_LO +
                                             (rival_splitmix64(rng_state) % light_n));
        }
    } else if (tier == 2u) {
        out_plan->heavy_weapon_count = 0u;
        for (uint32_t i = 0u; i < squad_size; ++i) {
            out_plan->weapons[i] = (uint8_t)(S2CP_RIVAL_WEAPON_MED_LO +
                                             (rival_splitmix64(rng_state) % med_n));
        }
    } else {
        uint32_t heavy_slot = (uint32_t)(rival_splitmix64(rng_state) % squad_size);
        out_plan->heavy_weapon_count = 1u;
        for (uint32_t i = 0u; i < squad_size; ++i) {
            if (i == heavy_slot) {
                out_plan->weapons[i] = (uint8_t)(S2CP_RIVAL_WEAPON_HEAVY_LO +
                                                 (rival_splitmix64(rng_state) % heavy_n));
            } else {
                out_plan->weapons[i] = (uint8_t)(S2CP_RIVAL_WEAPON_MED_LO +
                                                 (rival_splitmix64(rng_state) % med_n));
            }
        }
    }
}
