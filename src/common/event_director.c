#include "event_director.h"

#include <math.h>
#include <string.h>

static const s2cp_event_info_t g_event_table[EVT_MAX_COUNT] = {
    {
        EVT_NONE,
        "EVT_NONE",
        "777001_1001_0",
        "None",
        "No event active.",
        "Нет события",
        "Активных событий нет.",
        0.0f,
        0u
    },
    {
        EVT_CHAMBER_OVERPRESSURE,
        "EVT_CHAMBER_OVERPRESSURE",
        "777001_1001_101",
        "CHAMBER OVERPRESSURE",
        "Fire-rate spikes. Heat, recoil, and jam risk increased.",
        "ИЗБЫТОЧНОЕ ДАВЛЕНИЕ",
        "Скорострельность выше. Растут нагрев, отдача и риск заклинивания.",
        42.0f,
        5u
    },
    {
        EVT_HUNTER_SQUAD,
        "EVT_HUNTER_SQUAD",
        "777001_1001_102",
        "HUNTER SQUAD",
        "Legion kill-team deployed to your sector.",
        "ОТРЯД ЗАЧИСТКИ",
        "Карательный отряд Легиона высажен в секторе.",
        75.0f,
        5u
    },
    {
        EVT_ORBITAL_LOCK,
        "EVT_ORBITAL_LOCK",
        "777001_1001_103",
        "ORBITAL LOCK",
        "Hostile orbital beam tracking your position.",
        "ОРБИТАЛЬНЫЙ ЗАХВАТ",
        "Вражеский орбитальный луч наведён на вашу позицию.",
        75.0f,
        5u
    },
    {
        EVT_THERMAL_RUPTURE,
        "EVT_THERMAL_RUPTURE",
        "777001_1001_104",
        "THERMAL RUPTURE",
        "Overheated weapon vents into armor and shield.",
        "ТЕРМИЧЕСКИЙ ПРОБОЙ",
        "Перегрев оружия бьёт по броне и сбрасывает щит.",
        28.0f,
        6u
    },
    {
        EVT_SHIELD_INTERFERENCE,
        "EVT_SHIELD_INTERFERENCE",
        "777001_1001_105",
        "SHIELD INTERFERENCE",
        "Close allies disrupt shields and armor while boosting weapon damage.",
        "ПОМЕХИ ЩИТАМ",
        "При сближении отряда щит и броня слабеют, но урон оружия растёт.",
        45.0f,
        5u
    },
    {
        EVT_CHASSIS_BREACH,
        "EVT_CHASSIS_BREACH",
        "777001_1001_106",
        "CHASSIS BREACH",
        "Low integrity detected. Hunters inbound, shield regen disrupted.",
        "ПРОБОЙ КОРПУСА",
        "Критическое повреждение. Высланы охотники, восстановление щита снижено.",
        55.0f,
        7u
    },
    {
        EVT_RIGGED_DROP,
        "EVT_RIGGED_DROP",
        "777001_1001_107",
        "RIGGED DROP",
        "Sabotaged cache drains shield and arms mines. Credits recovered.",
        "ЗАМИНИРОВАННЫЙ СБРОС",
        "Груз с ловушкой: щит снят, вокруг мины. Получены кредиты.",
        40.0f,
        6u
    },
    {
        EVT_GRID_BLACKOUT,
        "EVT_GRID_BLACKOUT",
        "777001_1001_108",
        "GRID BLACKOUT",
        "EMP surge drains shields, stalls modules, and deploys a patrol.",
        "СБОЙ ЭНЕРГОСЕТИ",
        "ЭМИ-импульс снимает щит, замедляет модули и вызывает патруль.",
        80.0f,
        5u
    },
    {
        EVT_ACIDIC_FALLOUT,
        "EVT_ACIDIC_FALLOUT",
        "777001_1001_109",
        "ACIDIC FALLOUT",
        "Corrosive mist strips armor and slows movement.",
        "КОРРОЗИЙНЫЙ ВЫБРОС",
        "Кислотный туман разъедает броню и замедляет передвижение.",
        50.0f,
        5u
    },
    {
        EVT_SNIPER_OVERWATCH,
        "EVT_SNIPER_OVERWATCH",
        "777001_1001_110",
        "SNIPER OVERWATCH",
        "Legion marksmen deployed. Stay in cover.",
        "СНАЙПЕРСКАЯ ЗАСАДА",
        "В секторе снайперы Легиона. Держитесь в укрытии.",
        75.0f,
        5u
    },
    {
        EVT_MAGAZINE_LOCK,
        "EVT_MAGAZINE_LOCK",
        "777001_1001_111",
        "MAGAZINE LOCK",
        "Weapon jam risk surges and reload slows for 8s.",
        "СБОЙ ПОДАЧИ",
        "Резко растёт риск заклинивания, перезарядка замедлена на 8 с.",
        48.0f,
        5u
    },
    {
        EVT_SHOCK_ASSAULT,
        "EVT_SHOCK_ASSAULT",
        "777001_1001_112",
        "SHOCK ASSAULT",
        "Heavy shock unit teleporting in. Eliminate for Credits.",
        "ШТУРМОВОЙ ДЕСАНТ",
        "Тяжёлая группа прорыва на подходе. Уничтожьте ради кредитов.",
        75.0f,
        5u
    }
};

uint64_t s2cp_splitmix64_next(uint64_t *state) {
    if (!state) {
        return 0ULL;
    }
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

uint32_t s2cp_splitmix64_range_u32(uint64_t *state, uint32_t min_inc, uint32_t max_inc) {
    if (min_inc >= max_inc) {
        return min_inc;
    }
    uint64_t span = (uint64_t)(max_inc - min_inc) + 1ULL;
    uint64_t r = s2cp_splitmix64_next(state);
    return min_inc + (uint32_t)(r % span);
}

static float s2cp_effective_cadence_scale(const s2cp_game_snapshot_t *snap) {
    float scale = 1.0f;
    if (snap) {
        if (isfinite(snap->event_cadence_scale) && snap->event_cadence_scale > 0.0f) {
            scale = snap->event_cadence_scale;
        }
        if (snap->chaos_protocol_active && scale < 2.0f) {
            scale = 2.0f;
        }
    }
    if (scale < 0.25f) {
        scale = 0.25f;
    } else if (scale > 4.0f) {
        scale = 4.0f;
    }
    return scale;
}

static float s2cp_compute_global_cooldown(float scale, bool chaos_protocol_active) {
    if (!chaos_protocol_active && scale <= 1.0f) {
        return 14.0f;
    }
    float gcd = 14.0f / scale;
    if (gcd < 10.0f) {
        gcd = 10.0f;
    } else if (gcd > 20.0f) {
        gcd = 20.0f;
    }
    return gcd;
}

static void s2cp_compute_wire_subroll(s2cp_event_id_t event_id,
                                      uint64_t sub_seed,
                                      uint16_t intensity_bps,
                                      uint32_t *out_sub_roll_u32,
                                      uint32_t *out_param) {
    uint64_t local_rng = sub_seed ^ ((uint64_t)(uint32_t)event_id * 0xD6E8FEB86659FD93ULL);
    uint32_t roll = (uint32_t)(s2cp_splitmix64_next(&local_rng) & 0xFFFFFFFFu);
    uint32_t param = 0u;
    uint32_t scale_pct = (intensity_bps > 0u) ? ((uint32_t)intensity_bps / 100u) : 100u;

    /* Wire severity/index token derived identically on host and remote clients. */
    switch (event_id) {
        case EVT_CHAMBER_OVERPRESSURE:
            param = (20u + (roll % 16u)) * scale_pct / 100u;
            break;
        case EVT_HUNTER_SQUAD:
            param = (1u + (roll % 3u)) * ((scale_pct >= 150u) ? 2u : 1u);
            break;
        case EVT_ORBITAL_LOCK:
            param = 2u + (roll % 3u) + ((scale_pct >= 150u) ? 1u : 0u);
            break;
        case EVT_THERMAL_RUPTURE:
            param = (35u + (roll % 16u)) * scale_pct / 100u;
            break;
        case EVT_SHIELD_INTERFERENCE:
            param = 8u + (roll % 4u);
            break;
        case EVT_CHASSIS_BREACH:
            param = (25u + (roll % 16u)) * scale_pct / 100u;
            break;
        case EVT_RIGGED_DROP:
            param = 2u + (roll % 3u);
            break;
        case EVT_GRID_BLACKOUT:
            param = (50u + (roll % 26u)) * scale_pct / 100u;
            break;
        case EVT_ACIDIC_FALLOUT:
            param = (15u + (roll % 11u)) * scale_pct / 100u;
            break;
        case EVT_SNIPER_OVERWATCH:
            param = 2u + (roll % 2u) + ((scale_pct >= 150u) ? 1u : 0u);
            break;
        case EVT_MAGAZINE_LOCK:
            param = (60u + (roll % 26u)) * scale_pct / 100u;
            break;
        case EVT_SHOCK_ASSAULT:
            param = 125u * ((scale_pct >= 150u) ? 2u : 1u);
            break;
        default:
            param = 0u;
            break;
    }

    if (out_sub_roll_u32) {
        *out_sub_roll_u32 = roll;
    }
    if (out_param) {
        *out_param = param;
    }
}

const s2cp_event_info_t *s2cp_event_get_info(s2cp_event_id_t id) {
    if (id < EVT_NONE || id >= EVT_MAX_COUNT) {
        return NULL;
    }
    return &g_event_table[id];
}

void s2cp_event_director_init(s2cp_event_director_t *dir,
                              uint32_t level_seed,
                              bool enabled) {
    if (!dir) {
        return;
    }
    memset(dir, 0, sizeof(*dir));
    dir->level_seed     = level_seed;
    dir->rng_state      = ((uint64_t)level_seed << 32) ^ 0x5332435045565431ULL;
    if (dir->rng_state == 0ULL) {
        dir->rng_state = 0x5332435045565431ULL;
    }
    /* Warm up SplitMix64 state. */
    (void)s2cp_splitmix64_next(&dir->rng_state);

    dir->enabled        = enabled;
    dir->next_event_seq = 1u;
    dir->last_event_id  = EVT_NONE;
    dir->prev_event_id  = EVT_NONE;

    dir->next_hunter_time_sec   = 40.0f;
    dir->next_orbital_time_sec  = (float)s2cp_splitmix64_range_u32(&dir->rng_state, 45u, 70u);
    dir->next_blackout_time_sec = (float)s2cp_splitmix64_range_u32(&dir->rng_state, 55u, 85u);
    dir->next_sniper_time_sec   = (float)s2cp_splitmix64_range_u32(&dir->rng_state, 30u, 55u);
    dir->next_shock_time_sec    = (float)s2cp_splitmix64_range_u32(&dir->rng_state, 35u, 60u);
}

bool s2cp_event_director_step(s2cp_event_director_t *dir,
                              float dt_sec,
                              const s2cp_game_snapshot_t *snap,
                              s2cp_triggered_event_t *out_evt) {
    if (!dir || !snap || !dir->enabled) {
        return false;
    }
    if (!isfinite(dt_sec) || dt_sec < 0.0f) {
        dt_sec = 0.0f;
    }

    float scale = s2cp_effective_cadence_scale(snap);
    float scaled_dt = dt_sec * scale;

    dir->level_time_sec += dt_sec;

    /* Global anti-overlap cooldown ticks down by unscaled wall-clock dt_sec. */
    if (dir->global_cooldown_remaining > 0.0f) {
        dir->global_cooldown_remaining -= dt_sec;
        if (dir->global_cooldown_remaining < 0.0f) {
            dir->global_cooldown_remaining = 0.0f;
        }
    }
    /* Per-event cooldowns tick down faster when Chaos Protocol / cadence scale > 1.0. */
    for (int i = 1; i < EVT_MAX_COUNT; ++i) {
        if (dir->cooldown_remaining[i] > 0.0f) {
            dir->cooldown_remaining[i] -= scaled_dt;
            if (dir->cooldown_remaining[i] < 0.0f) {
                dir->cooldown_remaining[i] = 0.0f;
            }
        }
    }

    /* Accumulate co-op close proximity timer (scales with Chaos Protocol / cadence scale). */
    if (snap->player_count >= 2u &&
        isfinite(snap->coop_min_ally_distance_m) &&
        snap->coop_min_ally_distance_m <= 8.0f) {
        dir->coop_proximity_accum_sec += scaled_dt;
    } else {
        dir->coop_proximity_accum_sec = 0.0f;
    }

    if (dir->global_cooldown_remaining > 0.0f) {
        return false;
    }

    /* Evaluate local eligibility for all 12 sector events. */
    float scaled_time = dir->level_time_sec * scale;
    bool eligible[EVT_MAX_COUNT];
    memset(eligible, 0, sizeof(eligible));

    if (dir->cooldown_remaining[EVT_CHAMBER_OVERPRESSURE] <= 0.0f &&
        snap->kills_in_last_10s >= 5u) {
        eligible[EVT_CHAMBER_OVERPRESSURE] = true;
    }

    if (dir->cooldown_remaining[EVT_HUNTER_SQUAD] <= 0.0f &&
        (snap->terror_level >= 1u || scaled_time >= 65.0f) &&
        scaled_time >= dir->next_hunter_time_sec) {
        eligible[EVT_HUNTER_SQUAD] = true;
    }

    if (dir->cooldown_remaining[EVT_ORBITAL_LOCK] <= 0.0f &&
        scaled_time >= dir->next_orbital_time_sec) {
        eligible[EVT_ORBITAL_LOCK] = true;
    }

    if (dir->cooldown_remaining[EVT_THERMAL_RUPTURE] <= 0.0f &&
        snap->any_player_overheating) {
        eligible[EVT_THERMAL_RUPTURE] = true;
    }

    if (dir->cooldown_remaining[EVT_SHIELD_INTERFERENCE] <= 0.0f &&
        snap->player_count >= 2u &&
        dir->coop_proximity_accum_sec >= 5.0f) {
        eligible[EVT_SHIELD_INTERFERENCE] = true;
    }

    if (dir->cooldown_remaining[EVT_CHASSIS_BREACH] <= 0.0f &&
        (snap->any_player_downed ||
         (isfinite(snap->min_player_health_pct) && snap->min_player_health_pct < 0.25f))) {
        eligible[EVT_CHASSIS_BREACH] = true;
    }

    uint32_t kill_milestone = snap->kill_count_total / 25u;
    if (dir->cooldown_remaining[EVT_RIGGED_DROP] <= 0.0f &&
        (snap->boss_just_killed || kill_milestone > dir->last_drop_kill_milestone)) {
        eligible[EVT_RIGGED_DROP] = true;
    }

    if (dir->cooldown_remaining[EVT_GRID_BLACKOUT] <= 0.0f &&
        scaled_time >= dir->next_blackout_time_sec) {
        eligible[EVT_GRID_BLACKOUT] = true;
    }

    if (dir->cooldown_remaining[EVT_ACIDIC_FALLOUT] <= 0.0f &&
        ((snap->kills_in_last_10s >= 3u && dir->level_time_sec >= 20.0f) ||
         (snap->kill_count_total >= 8u && dir->level_time_sec >= 30.0f))) {
        eligible[EVT_ACIDIC_FALLOUT] = true;
    }

    if (dir->cooldown_remaining[EVT_SNIPER_OVERWATCH] <= 0.0f &&
        scaled_time >= dir->next_sniper_time_sec) {
        eligible[EVT_SNIPER_OVERWATCH] = true;
    }

    if (dir->cooldown_remaining[EVT_MAGAZINE_LOCK] <= 0.0f &&
        (snap->kills_in_last_10s >= 4u ||
         (snap->kill_count_total >= 12u && scaled_time >= 25.0f))) {
        eligible[EVT_MAGAZINE_LOCK] = true;
    }

    if (dir->cooldown_remaining[EVT_SHOCK_ASSAULT] <= 0.0f &&
        (snap->kill_count_total >= 10u || snap->terror_level >= 1u) &&
        scaled_time >= dir->next_shock_time_sec) {
        eligible[EVT_SHOCK_ASSAULT] = true;
    }

    /* Rule A: strict no back-to-back repeat of last_event_id. */
    if (dir->last_event_id > EVT_NONE && dir->last_event_id < EVT_MAX_COUNT) {
        eligible[dir->last_event_id] = false;
    }

    bool any_eligible = false;
    for (int i = 1; i < EVT_MAX_COUNT; ++i) {
        if (eligible[i]) {
            any_eligible = true;
            break;
        }
    }
    if (!any_eligible) {
        return false;
    }

    /* Rule B1: recent-2 ping-pong block (exclude prev_event_id if any other event is eligible). */
    if (dir->prev_event_id > EVT_NONE && dir->prev_event_id < EVT_MAX_COUNT &&
        eligible[dir->prev_event_id]) {
        bool has_other = false;
        for (int i = 1; i < EVT_MAX_COUNT; ++i) {
            if (eligible[i] && i != (int)dir->prev_event_id) {
                has_other = true;
                break;
            }
        }
        if (has_other) {
            eligible[dir->prev_event_id] = false;
        }
    }

    /* Rule B2: <= 30% max share cap when total_triggers >= 4. */
    bool all_exceed_30 = false;
    if (dir->total_triggers >= 4u) {
        bool has_under_cap = false;
        for (int i = 1; i < EVT_MAX_COUNT; ++i) {
            if (!eligible[i]) {
                continue;
            }
            uint64_t lhs = (uint64_t)(dir->trigger_counts[i] + 1u) * 100ULL;
            uint64_t rhs = (uint64_t)(dir->total_triggers + 1u) * 30ULL;
            if (lhs <= rhs) {
                has_under_cap = true;
                break;
            }
        }
        if (has_under_cap) {
            for (int i = 1; i < EVT_MAX_COUNT; ++i) {
                if (!eligible[i]) {
                    continue;
                }
                uint64_t lhs = (uint64_t)(dir->trigger_counts[i] + 1u) * 100ULL;
                uint64_t rhs = (uint64_t)(dir->total_triggers + 1u) * 30ULL;
                if (lhs > rhs) {
                    eligible[i] = false;
                }
            }
        } else {
            all_exceed_30 = true;
        }
    }

    /* Rule C: least-triggered selection + priority + SplitMix64 tie-break. */
    uint32_t min_count = UINT32_MAX;
    for (int i = 1; i < EVT_MAX_COUNT; ++i) {
        if (eligible[i] && dir->trigger_counts[i] < min_count) {
            min_count = dir->trigger_counts[i];
        }
    }
    if (min_count == UINT32_MAX) {
        return false;
    }

    uint8_t best_prio = 0u;
    s2cp_event_id_t candidates[EVT_MAX_COUNT];
    size_t cand_count = 0u;

    for (int i = 1; i < EVT_MAX_COUNT; ++i) {
        if (!eligible[i]) {
            continue;
        }
        bool in_tier = (dir->trigger_counts[i] == min_count);
        if (!in_tier && i == EVT_CHASSIS_BREACH && !all_exceed_30) {
            bool share_ok = (dir->total_triggers < 4u) ||
                ((uint64_t)(dir->trigger_counts[i] + 1u) * 100ULL <=
                 (uint64_t)(dir->total_triggers + 1u) * 30ULL);
            if (share_ok && dir->trigger_counts[i] <= min_count + 1u) {
                in_tier = true;
            }
        }
        if (!in_tier) {
            continue;
        }
        uint8_t prio = g_event_table[i].priority;
        if (prio > best_prio) {
            best_prio = prio;
            cand_count = 0u;
            candidates[cand_count++] = (s2cp_event_id_t)i;
        } else if (prio == best_prio) {
            candidates[cand_count++] = (s2cp_event_id_t)i;
        }
    }

    if (cand_count == 0u) {
        return false;
    }

    s2cp_event_id_t chosen = candidates[0];
    if (cand_count > 1u) {
        uint32_t pick = s2cp_splitmix64_range_u32(&dir->rng_state, 0u, (uint32_t)(cand_count - 1u));
        chosen = candidates[pick];
    }

    /* Update event-specific timers/milestones and unscaled global anti-overlap cooldown. */
    dir->cooldown_remaining[chosen] = g_event_table[chosen].base_cooldown_sec;
    dir->global_cooldown_remaining  =
        s2cp_compute_global_cooldown(scale, snap->chaos_protocol_active);

    if (chosen == EVT_HUNTER_SQUAD) {
        dir->next_hunter_time_sec =
            scaled_time +
            (float)s2cp_splitmix64_range_u32(&dir->rng_state, 75u, 105u);
    } else if (chosen == EVT_ORBITAL_LOCK) {
        dir->next_orbital_time_sec =
            scaled_time +
            (float)s2cp_splitmix64_range_u32(&dir->rng_state, 75u, 110u);
    } else if (chosen == EVT_GRID_BLACKOUT) {
        dir->next_blackout_time_sec =
            scaled_time +
            (float)s2cp_splitmix64_range_u32(&dir->rng_state, 80u, 115u);
    } else if (chosen == EVT_SNIPER_OVERWATCH) {
        dir->next_sniper_time_sec =
            scaled_time +
            (float)s2cp_splitmix64_range_u32(&dir->rng_state, 80u, 115u);
    } else if (chosen == EVT_SHOCK_ASSAULT) {
        dir->next_shock_time_sec =
            scaled_time +
            (float)s2cp_splitmix64_range_u32(&dir->rng_state, 80u, 115u);
    } else if (chosen == EVT_SHIELD_INTERFERENCE) {
        dir->coop_proximity_accum_sec = 0.0f;
    } else if (chosen == EVT_RIGGED_DROP) {
        if (kill_milestone > dir->last_drop_kill_milestone) {
            dir->last_drop_kill_milestone = kill_milestone;
        }
    }

    dir->prev_event_id = dir->last_event_id;
    dir->last_event_id = chosen;
    dir->trigger_counts[chosen]++;
    dir->total_triggers++;

    uint64_t sub_seed = s2cp_splitmix64_next(&dir->rng_state);
    uint16_t intensity_bps = (uint16_t)lroundf(scale * 10000.0f);
    if (intensity_bps < 2500u) {
        intensity_bps = 2500u;
    }

    uint32_t sub_roll = 0u;
    uint32_t param = 0u;
    s2cp_compute_wire_subroll(chosen, sub_seed, intensity_bps, &sub_roll, &param);

    uint32_t target_id = snap->primary_target_entity_id;
    if (chosen == EVT_THERMAL_RUPTURE && snap->overheat_target_entity_id != 0u) {
        target_id = snap->overheat_target_entity_id;
    }

    if (out_evt) {
        out_evt->event_id         = chosen;
        out_evt->event_seq        = dir->next_event_seq;
        out_evt->tick             = snap->tick;
        out_evt->sub_seed         = sub_seed;
        out_evt->sub_roll_u32     = sub_roll;
        out_evt->param            = param;
        out_evt->target_entity_id = target_id;
        out_evt->intensity_bps    = intensity_bps;
        out_evt->info             = &g_event_table[chosen];
    }

    dir->next_event_seq++;
    return true;
}

void s2cp_event_to_wire(const s2cp_triggered_event_t *evt,
                        s2cp_event_trigger_t *out_wire) {
    if (!evt || !out_wire) {
        return;
    }
    out_wire->event_seq        = evt->event_seq;
    out_wire->event_id         = (uint16_t)evt->event_id;
    out_wire->intensity_bps    = evt->intensity_bps;
    out_wire->tick             = evt->tick;
    out_wire->target_entity_id = evt->target_entity_id;
    out_wire->param            = evt->param;
    out_wire->rng_seed         = evt->sub_seed;
}

bool s2cp_event_director_apply_remote(s2cp_event_director_t *dir,
                                      const s2cp_event_trigger_t *wire_evt,
                                      s2cp_triggered_event_t *out_evt) {
    if (!dir || !wire_evt || !dir->enabled) {
        return false;
    }
    if (wire_evt->event_id < (uint16_t)EVT_CHAMBER_OVERPRESSURE ||
        wire_evt->event_id >= (uint16_t)EVT_MAX_COUNT) {
        return false;
    }

    s2cp_event_id_t id = (s2cp_event_id_t)wire_evt->event_id;
    if (wire_evt->event_seq >= dir->next_event_seq) {
        dir->next_event_seq = wire_evt->event_seq + 1u;
    }
    dir->cooldown_remaining[id] = g_event_table[id].base_cooldown_sec;
    float remote_scale = (wire_evt->intensity_bps > 0u)
                             ? ((float)wire_evt->intensity_bps / 10000.0f)
                             : 1.0f;
    if (remote_scale < 0.25f) {
        remote_scale = 0.25f;
    } else if (remote_scale > 4.0f) {
        remote_scale = 4.0f;
    }
    dir->global_cooldown_remaining =
        s2cp_compute_global_cooldown(remote_scale, remote_scale > 1.0f);
    dir->prev_event_id = dir->last_event_id;
    dir->last_event_id = id;
    dir->trigger_counts[id]++;
    dir->total_triggers++;

    uint32_t sub_roll = 0u;
    uint32_t param = 0u;
    s2cp_compute_wire_subroll(
        id, wire_evt->rng_seed, wire_evt->intensity_bps, &sub_roll, &param);

    if (out_evt) {
        out_evt->event_id         = id;
        out_evt->event_seq        = wire_evt->event_seq;
        out_evt->tick             = wire_evt->tick;
        out_evt->sub_seed         = wire_evt->rng_seed;
        out_evt->sub_roll_u32     = sub_roll;
        out_evt->param            = param;
        out_evt->target_entity_id = wire_evt->target_entity_id;
        out_evt->intensity_bps    = wire_evt->intensity_bps;
        out_evt->info             = &g_event_table[id];
    }
    return true;
}
