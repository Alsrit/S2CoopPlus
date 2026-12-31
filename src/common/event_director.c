#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "event_director.h"
#include "s2cp_json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

/* ---------------- Active Event Registry Storage ---------------- */

typedef struct s2cp_event_slot {
    bool              present;
    s2cp_event_info_t info;
    char              code_name_buf[64];
    char              depot_action_id_buf[40];
    char              title_en_buf[96];
    char              desc_en_buf[256];
    char              title_ru_buf[128];
    char              desc_ru_buf[320];
} s2cp_event_slot_t;

typedef struct s2cp_event_registry {
    bool              initialized;
    bool              is_external;
    uint32_t          depot_creator_id;
    uint32_t          depot_id;
    size_t            active_count;
    uint16_t          max_id;
    s2cp_event_slot_t slots[S2CP_EVENT_CAPACITY];
} s2cp_event_registry_t;

static s2cp_event_registry_t g_registry;

static void bind_slot_pointers(s2cp_event_slot_t *slot) {
    slot->info.code_name       = slot->code_name_buf;
    slot->info.depot_action_id = slot->depot_action_id_buf;
    slot->info.title_en        = slot->title_en_buf;
    slot->info.desc_en         = slot->desc_en_buf;
    slot->info.title_ru        = slot->title_ru_buf;
    slot->info.desc_ru         = slot->desc_ru_buf;
}

static void populate_slot_strings(s2cp_event_slot_t *slot,
                                  uint32_t creator_id,
                                  uint32_t depot_id,
                                  const char *code_name,
                                  uint32_t sub_id,
                                  const char *title_en,
                                  const char *desc_en,
                                  const char *title_ru,
                                  const char *desc_ru) {
    snprintf(slot->code_name_buf, sizeof(slot->code_name_buf), "%s", code_name ? code_name : "");
    snprintf(slot->depot_action_id_buf, sizeof(slot->depot_action_id_buf), "%u_%u_%u",
             (unsigned)creator_id, (unsigned)depot_id, (unsigned)sub_id);
    snprintf(slot->title_en_buf, sizeof(slot->title_en_buf), "%s", title_en ? title_en : "");
    snprintf(slot->desc_en_buf, sizeof(slot->desc_en_buf), "%s", desc_en ? desc_en : "");
    snprintf(slot->title_ru_buf, sizeof(slot->title_ru_buf), "%s", title_ru ? title_ru : "");
    snprintf(slot->desc_ru_buf, sizeof(slot->desc_ru_buf), "%s", desc_ru ? desc_ru : "");
    bind_slot_pointers(slot);
}

static void init_builtin_registry(s2cp_event_registry_t *reg) {
    memset(reg, 0, sizeof(*reg));
    reg->initialized      = true;
    reg->is_external      = false;
    reg->depot_creator_id = 777001u;
    reg->depot_id         = 1001u;

    /* Slot 0: EVT_NONE */
    {
        s2cp_event_slot_t *s = &reg->slots[EVT_NONE];
        s->present = true;
        s->info.id = EVT_NONE;
        populate_slot_strings(s, 777001u, 1001u, "EVT_NONE", 0u,
                              "None", "No event active.",
                              "Нет события", "Активных событий нет.");
    }

    struct builtin_def {
        s2cp_event_id_t      id;
        const char          *code_name;
        uint32_t             sub_id;
        s2cp_exec_scope_t    scope;
        s2cp_target_policy_t target_policy;
        bool                 chaos_second_target;
        bool                 crisis_priority;
        float                base_cd;
        uint8_t              prio;
        const char          *title_en;
        const char          *desc_en;
        const char          *title_ru;
        const char          *desc_ru;
    };

    static const struct builtin_def kBuiltins[12] = {
        {
            EVT_CHAMBER_OVERPRESSURE, "EVT_CHAMBER_OVERPRESSURE", 101u,
            S2CP_EXEC_LOCAL_ALL_PEERS, S2CP_TARGET_ALL_PLAYERS, false, false,
            42.0f, 5u,
            "CHAMBER OVERPRESSURE",
            "Fire rate surges. Heat, recoil, and jam risk rise.",
            "ИЗБЫТОЧНОЕ ДАВЛЕНИЕ",
            "Темп стрельбы выше. Оружие быстрее греется, сильнее бьёт и чаще клинит."
        },
        {
            EVT_HUNTER_SQUAD, "EVT_HUNTER_SQUAD", 102u,
            S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP, true, false,
            75.0f, 5u,
            "HUNTER SQUAD",
            "Legion kill-team deployed to your sector.",
            "ОТРЯД ЗАЧИСТКИ",
            "В сектор высажен карательный отряд Легиона."
        },
        {
            EVT_ORBITAL_LOCK, "EVT_ORBITAL_LOCK", 103u,
            S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP, true, false,
            75.0f, 5u,
            "ORBITAL LOCK",
            "Orbital beam locked onto your coordinates. Keep moving.",
            "ОРБИТАЛЬНЫЙ ЗАХВАТ",
            "Орбитальный удар наведён на ваш квадрат. Смените позицию."
        },
        {
            EVT_THERMAL_RUPTURE, "EVT_THERMAL_RUPTURE", 104u,
            S2CP_EXEC_LOCAL_ALL_PEERS, S2CP_TARGET_OVERHEAT_PLAYER, false, false,
            28.0f, 6u,
            "THERMAL RUPTURE",
            "Overheated weapon vents into armor and shield.",
            "ТЕРМИЧЕСКИЙ ПРОБОЙ",
            "Перегрев оружия пробивает броню и срывает щит."
        },
        {
            EVT_SHIELD_INTERFERENCE, "EVT_SHIELD_INTERFERENCE", 105u,
            S2CP_EXEC_LOCAL_ALL_PEERS, S2CP_TARGET_ALL_PLAYERS, false, false,
            45.0f, 5u,
            "SHIELD INTERFERENCE",
            "Close allies weaken shields and armor while boosting damage.",
            "ПОМЕХИ ЩИТАМ",
            "Рядом с напарником слабеют щит и броня, но растёт урон."
        },
        {
            EVT_CHASSIS_BREACH, "EVT_CHASSIS_BREACH", 106u,
            S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP, false, true,
            55.0f, 7u,
            "CHASSIS BREACH",
            "Low integrity detected. Hunters inbound, shield regen cut.",
            "ПРОБОЙ КОРПУСА",
            "Корпус повреждён. Охотники на подходе, регенерация щита снижена."
        },
        {
            EVT_RIGGED_DROP, "EVT_RIGGED_DROP", 107u,
            S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP, false, false,
            40.0f, 6u,
            "RIGGED DROP",
            "Booby-trapped crate strips shield and arms mines. Credits looted.",
            "ЗАМИНИРОВАННЫЙ СБРОС",
            "Контейнер заминирован: щит сорван, периметр в минах. Кредиты изъяты."
        },
        {
            EVT_GRID_BLACKOUT, "EVT_GRID_BLACKOUT", 108u,
            S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP, false, false,
            80.0f, 5u,
            "GRID BLACKOUT",
            "EMP surge drains shields, stalls modules, and draws a patrol.",
            "СБОЙ ЭНЕРГОСЕТИ",
            "ЭМИ-импульс снимает щит, замедляет модули и наводит патруль."
        },
        {
            EVT_ACIDIC_FALLOUT, "EVT_ACIDIC_FALLOUT", 109u,
            S2CP_EXEC_LOCAL_ALL_PEERS, S2CP_TARGET_ALL_PLAYERS, false, false,
            50.0f, 5u,
            "ACIDIC FALLOUT",
            "Corrosive mist strips armor and slows movement.",
            "КОРРОЗИЙНЫЙ ВЫБРОС",
            "Едкий туман разъедает броню и снижает скорость."
        },
        {
            EVT_SNIPER_OVERWATCH, "EVT_SNIPER_OVERWATCH", 110u,
            S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP, true, false,
            75.0f, 5u,
            "SNIPER OVERWATCH",
            "Legion marksmen deployed. Hold cover.",
            "СНАЙПЕРСКАЯ ЗАСАДА",
            "В секторе снайперы Легиона. Держите укрытие."
        },
        {
            EVT_MAGAZINE_LOCK, "EVT_MAGAZINE_LOCK", 111u,
            S2CP_EXEC_LOCAL_ALL_PEERS, S2CP_TARGET_ALL_PLAYERS, false, false,
            48.0f, 5u,
            "MAGAZINE LOCK",
            "Jam risk spikes and reload slows for 15s.",
            "СБОЙ ПОДАЧИ",
            "Оружие чаще клинит, перезарядка замедлена на 15 с."
        },
        {
            EVT_SHOCK_ASSAULT, "EVT_SHOCK_ASSAULT", 112u,
            S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP, true, false,
            75.0f, 5u,
            "SHOCK ASSAULT",
            "Heavy shock team teleporting in. Bounty in Credits.",
            "ШТУРМОВОЙ ДЕСАНТ",
            "Высаживается тяжёлая группа прорыва. Награда: кредиты."
        }
    };

    for (size_t i = 0u; i < 12u; ++i) {
        const struct builtin_def *d = &kBuiltins[i];
        s2cp_event_slot_t *s = &reg->slots[d->id];
        s->present = true;
        s->info.id                        = d->id;
        s->info.depot_action_subid        = d->sub_id;
        s->info.client_local_action_subid = 0u;
        s->info.client_local_on_host      = true;
        s->info.exec_scope                = d->scope;
        s->info.target_policy             = d->target_policy;
        s->info.local_target_policy       = S2CP_TARGET_ALL_PLAYERS;
        s->info.chaos_second_target       = d->chaos_second_target;
        s->info.crisis_priority           = d->crisis_priority;
        s->info.base_cooldown_sec         = d->base_cd;
        s->info.priority                  = d->prio;
        populate_slot_strings(s, 777001u, 1001u, d->code_name, d->sub_id,
                              d->title_en, d->desc_en, d->title_ru, d->desc_ru);

        s2cp_event_trigger_spec_t *tr = &s->info.trigger;
        switch (d->id) {
            case EVT_CHAMBER_OVERPRESSURE:
                tr->min_kills_10s = 5u;
                break;
            case EVT_HUNTER_SQUAD:
                tr->timer_init_min   = 40u;
                tr->timer_init_max   = 40u;
                tr->timer_repeat_min = 75u;
                tr->timer_repeat_max = 105u;
                tr->any_of_count = 2u;
                tr->any_of[0].min_terror = 1u;
                tr->any_of[1].min_scaled_time_sec = 65.0f;
                break;
            case EVT_ORBITAL_LOCK:
                tr->timer_init_min   = 45u;
                tr->timer_init_max   = 70u;
                tr->timer_repeat_min = 75u;
                tr->timer_repeat_max = 110u;
                break;
            case EVT_THERMAL_RUPTURE:
                tr->require_overheat = true;
                break;
            case EVT_SHIELD_INTERFERENCE:
                tr->min_players       = 2u;
                tr->min_coop_prox_sec = 5.0f;
                break;
            case EVT_CHASSIS_BREACH:
                tr->require_crisis   = true;
                tr->require_hp_below = 0.25f;
                break;
            case EVT_RIGGED_DROP:
                tr->kill_milestone_step = 25u;
                tr->or_boss_killed      = true;
                break;
            case EVT_GRID_BLACKOUT:
                tr->timer_init_min   = 55u;
                tr->timer_init_max   = 85u;
                tr->timer_repeat_min = 80u;
                tr->timer_repeat_max = 115u;
                break;
            case EVT_ACIDIC_FALLOUT:
                tr->any_of_count = 2u;
                tr->any_of[0].min_kills_10s = 3u;
                tr->any_of[0].min_time_sec  = 20.0f;
                tr->any_of[1].min_kills_total = 8u;
                tr->any_of[1].min_time_sec    = 30.0f;
                break;
            case EVT_SNIPER_OVERWATCH:
                tr->timer_init_min   = 30u;
                tr->timer_init_max   = 55u;
                tr->timer_repeat_min = 80u;
                tr->timer_repeat_max = 115u;
                break;
            case EVT_MAGAZINE_LOCK:
                tr->any_of_count = 2u;
                tr->any_of[0].min_kills_10s       = 4u;
                tr->any_of[1].min_kills_total     = 12u;
                tr->any_of[1].min_scaled_time_sec = 25.0f;
                break;
            case EVT_SHOCK_ASSAULT:
                tr->timer_init_min   = 35u;
                tr->timer_init_max   = 60u;
                tr->timer_repeat_min = 80u;
                tr->timer_repeat_max = 115u;
                tr->any_of_count = 2u;
                tr->any_of[0].min_kills_total = 10u;
                tr->any_of[1].min_terror      = 1u;
                break;
            default:
                break;
        }
    }

    reg->active_count = 12u;
    reg->max_id       = 12u;
}

static void ensure_registry_initialized(void) {
    if (!g_registry.initialized) {
        init_builtin_registry(&g_registry);
    }
}

void s2cp_event_registry_reset_builtin(void) {
    init_builtin_registry(&g_registry);
}

size_t s2cp_event_registry_count(void) {
    ensure_registry_initialized();
    return g_registry.active_count;
}

uint16_t s2cp_event_registry_max_id(void) {
    ensure_registry_initialized();
    return g_registry.max_id;
}

bool s2cp_event_registry_is_external(void) {
    ensure_registry_initialized();
    return g_registry.is_external;
}

/* ---------------- JSON Registry Loader ---------------- */

static bool parse_exec_scope(const char *s, s2cp_exec_scope_t *out) {
    if (!s || !out) return false;
    if (strcmp(s, "LOCAL_ALL_PEERS") == 0) {
        *out = S2CP_EXEC_LOCAL_ALL_PEERS;
        return true;
    }
    if (strcmp(s, "HOST_ONLY_WORLD_SPAWN") == 0) {
        *out = S2CP_EXEC_HOST_ONLY_WORLD_SPAWN;
        return true;
    }
    return false;
}

static bool parse_target_policy(const char *s, s2cp_target_policy_t *out) {
    if (!s || !out) return false;
    if (strcmp(s, "PRIMARY_LOWEST_HP") == 0) {
        *out = S2CP_TARGET_PRIMARY_LOWEST_HP;
        return true;
    }
    if (strcmp(s, "ALL_PLAYERS") == 0) {
        *out = S2CP_TARGET_ALL_PLAYERS;
        return true;
    }
    if (strcmp(s, "LIVING_PLAYERS") == 0) {
        *out = S2CP_TARGET_LIVING_PLAYERS;
        return true;
    }
    if (strcmp(s, "OVERHEAT_PLAYER") == 0 || strcmp(s, "OVERHEAT_OR_PRIMARY") == 0) {
        *out = S2CP_TARGET_OVERHEAT_PLAYER;
        return true;
    }
    if (strcmp(s, "HOST_RANDOM_LIVING") == 0) {
        *out = S2CP_TARGET_HOST_RANDOM_LIVING;
        return true;
    }
    if (strcmp(s, "TARGET_ONLY") == 0 || strcmp(s, "TARGET_ENTITY") == 0) {
        *out = S2CP_TARGET_ENTITY_ONLY;
        return true;
    }
    return false;
}

static int obj_get_alias(const char *js,
                         const s2cp_json_tok_t *toks,
                         int count,
                         int obj_idx,
                         const char *k1,
                         const char *k2) {
    int idx = s2cp_json_obj_get(js, toks, count, obj_idx, k1);
    if (idx < 0 && k2) {
        idx = s2cp_json_obj_get(js, toks, count, obj_idx, k2);
    }
    return idx;
}

static bool parse_trigger_clause(const char *js,
                                 const s2cp_json_tok_t *toks,
                                 int count,
                                 int obj_idx,
                                 s2cp_trigger_clause_t *out) {
    if (obj_idx < 0 || toks[obj_idx].type != S2CP_JSON_OBJECT) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    int idx;
    if ((idx = obj_get_alias(js, toks, count, obj_idx, "min_time_sec", "min_level_time")) >= 0) {
        if (!s2cp_json_get_f32(js, &toks[idx], &out->min_time_sec)) return false;
    }
    if ((idx = obj_get_alias(js, toks, count, obj_idx, "min_scaled_time_sec", "min_scaled_time")) >= 0) {
        if (!s2cp_json_get_f32(js, &toks[idx], &out->min_scaled_time_sec)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "min_terror")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &out->min_terror)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "min_kills_total")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &out->min_kills_total)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "min_kills_10s")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &out->min_kills_10s)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "or_boss_killed")) >= 0) {
        if (!s2cp_json_get_bool(js, &toks[idx], &out->or_boss_killed)) return false;
    }
    return true;
}

static bool parse_trigger_spec(const char *js,
                               const s2cp_json_tok_t *toks,
                               int count,
                               int obj_idx,
                               s2cp_event_trigger_spec_t *tr) {
    if (obj_idx < 0 || toks[obj_idx].type != S2CP_JSON_OBJECT) {
        return false;
    }
    memset(tr, 0, sizeof(*tr));
    int idx;
    uint32_t tmp_u32 = 0u;

    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "min_players")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tmp_u32) || tmp_u32 > 16u) return false;
        tr->min_players = (uint16_t)tmp_u32;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "require_no_downed")) >= 0) {
        if (!s2cp_json_get_bool(js, &toks[idx], &tr->require_no_downed)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "require_overheat")) >= 0) {
        if (!s2cp_json_get_bool(js, &toks[idx], &tr->require_overheat)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "require_crisis")) >= 0) {
        if (!s2cp_json_get_bool(js, &toks[idx], &tr->require_crisis)) return false;
        if (tr->require_crisis && tr->require_hp_below <= 0.0f) {
            tr->require_hp_below = 0.25f;
        }
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "require_downed_or_hp_below")) >= 0) {
        float hp = 0.0f;
        if (!s2cp_json_get_f32(js, &toks[idx], &hp) || hp < 0.0f) return false;
        if (hp > 0.0f) {
            tr->require_crisis   = true;
            tr->require_hp_below = hp;
        }
    }
    if ((idx = obj_get_alias(js, toks, count, obj_idx, "min_coop_prox_sec", "coop_prox_sec")) >= 0) {
        if (!s2cp_json_get_f32(js, &toks[idx], &tr->min_coop_prox_sec) || tr->min_coop_prox_sec < 0.0f) {
            return false;
        }
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "kill_milestone_step")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->kill_milestone_step)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "or_boss_killed")) >= 0) {
        if (!s2cp_json_get_bool(js, &toks[idx], &tr->or_boss_killed)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "timer_init_min")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->timer_init_min)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "timer_init_max")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->timer_init_max)) return false;
    }
    if ((idx = obj_get_alias(js, toks, count, obj_idx, "timer_repeat_min", "timer_cd_min")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->timer_repeat_min)) return false;
    }
    if ((idx = obj_get_alias(js, toks, count, obj_idx, "timer_repeat_max", "timer_cd_max")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->timer_repeat_max)) return false;
    }
    if (tr->timer_init_min > tr->timer_init_max && tr->timer_init_max > 0u) {
        return false;
    }
    if (tr->timer_repeat_min > tr->timer_repeat_max && tr->timer_repeat_max > 0u) {
        return false;
    }
    if ((idx = obj_get_alias(js, toks, count, obj_idx, "min_time_sec", "min_level_time")) >= 0) {
        if (!s2cp_json_get_f32(js, &toks[idx], &tr->min_time_sec) || tr->min_time_sec < 0.0f) return false;
    }
    if ((idx = obj_get_alias(js, toks, count, obj_idx, "min_scaled_time_sec", "min_scaled_time")) >= 0) {
        if (!s2cp_json_get_f32(js, &toks[idx], &tr->min_scaled_time_sec) || tr->min_scaled_time_sec < 0.0f) {
            return false;
        }
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "min_terror")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->min_terror)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "min_kills_total")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->min_kills_total)) return false;
    }
    if ((idx = s2cp_json_obj_get(js, toks, count, obj_idx, "min_kills_10s")) >= 0) {
        if (!s2cp_json_get_u32(js, &toks[idx], &tr->min_kills_10s)) return false;
    }

    int any_idx = s2cp_json_obj_get(js, toks, count, obj_idx, "any_of");
    if (any_idx >= 0) {
        if (toks[any_idx].type != S2CP_JSON_ARRAY) {
            return false;
        }
        int arr_end = toks[any_idx].end;
        int cur = any_idx + 1;
        while (cur < count && toks[cur].start < arr_end) {
            if (tr->any_of_count >= S2CP_EVENT_MAX_ANY_OF) {
                return false;
            }
            if (!parse_trigger_clause(js, toks, count, cur, &tr->any_of[tr->any_of_count])) {
                return false;
            }
            tr->any_of_count++;
            cur = s2cp_json_skip(toks, count, cur);
        }
    }
    return true;
}

bool s2cp_event_registry_load_json(const char *json_buf, size_t len) {
    ensure_registry_initialized();
    if (!json_buf || len == 0u) {
        return false;
    }

    int needed = s2cp_json_parse(json_buf, len, NULL, 0u);
    if (needed <= 0 || needed > 32768) {
        return false;
    }

    s2cp_json_tok_t *toks = (s2cp_json_tok_t *)calloc((size_t)needed, sizeof(s2cp_json_tok_t));
    if (!toks) {
        return false;
    }

    int count = s2cp_json_parse(json_buf, len, toks, (size_t)needed);
    if (count <= 0 || toks[0].type != S2CP_JSON_OBJECT) {
        free(toks);
        return false;
    }

    s2cp_event_registry_t *next_reg = (s2cp_event_registry_t *)calloc(1u, sizeof(s2cp_event_registry_t));
    if (!next_reg) {
        free(toks);
        return false;
    }

    next_reg->initialized      = true;
    next_reg->is_external      = true;
    next_reg->depot_creator_id = 777001u;
    next_reg->depot_id         = 1001u;

    /* Slot 0: EVT_NONE */
    next_reg->slots[EVT_NONE].present = true;
    next_reg->slots[EVT_NONE].info.id = EVT_NONE;
    populate_slot_strings(&next_reg->slots[EVT_NONE], 777001u, 1001u, "EVT_NONE", 0u,
                          "None", "No event active.",
                          "Нет события", "Активных событий нет.");

    bool ok = true;
    int idx;

    if ((idx = s2cp_json_obj_get(json_buf, toks, count, 0, "schema_version")) >= 0) {
        uint32_t ver = 0u;
        if (!s2cp_json_get_u32(json_buf, &toks[idx], &ver) || ver != 1u) {
            ok = false;
        }
    }
    if (ok && (idx = s2cp_json_obj_get(json_buf, toks, count, 0, "depot_creator_id")) >= 0) {
        if (!s2cp_json_get_u32(json_buf, &toks[idx], &next_reg->depot_creator_id)) {
            ok = false;
        }
    }
    if (ok && (idx = s2cp_json_obj_get(json_buf, toks, count, 0, "depot_id")) >= 0) {
        if (!s2cp_json_get_u32(json_buf, &toks[idx], &next_reg->depot_id)) {
            ok = false;
        }
    }

    int events_idx = ok ? s2cp_json_obj_get(json_buf, toks, count, 0, "events") : -1;
    if (events_idx < 0 || toks[events_idx].type != S2CP_JSON_ARRAY) {
        ok = false;
    }

    if (ok) {
        int arr_end = toks[events_idx].end;
        int cur = events_idx + 1;
        while (cur < count && toks[cur].start < arr_end) {
            if (toks[cur].type != S2CP_JSON_OBJECT) {
                ok = false;
                break;
            }

            uint32_t id_u32 = 0u;
            uint32_t sub_id = 0u;
            uint32_t client_sub_id = 0u;
            uint32_t prio_u32 = 5u;
            float    base_cd = 0.0f;
            bool     client_on_host = true;
            bool     chaos_2nd = false;
            bool     crisis_prio = false;

            char code_name[64];
            char title_en[96];
            char desc_en[256];
            char title_ru[128];
            char desc_ru[320];
            char scope_str[48];
            char target_str[48];
            char local_target_str[48];

            int f_id    = s2cp_json_obj_get(json_buf, toks, count, cur, "id");
            int f_code  = s2cp_json_obj_get(json_buf, toks, count, cur, "code_name");
            int f_sub   = s2cp_json_obj_get(json_buf, toks, count, cur, "depot_action_subid");
            int f_csub  = s2cp_json_obj_get(json_buf, toks, count, cur, "client_local_action_subid");
            int f_coh   = s2cp_json_obj_get(json_buf, toks, count, cur, "client_local_on_host");
            int f_scope = s2cp_json_obj_get(json_buf, toks, count, cur, "exec_scope");
            int f_tpol  = s2cp_json_obj_get(json_buf, toks, count, cur, "target_policy");
            int f_ltpol = obj_get_alias(json_buf, toks, count, cur,
                                        "client_local_target_policy", "local_target_policy");
            int f_c2    = s2cp_json_obj_get(json_buf, toks, count, cur, "chaos_second_target");
            int f_cp    = s2cp_json_obj_get(json_buf, toks, count, cur, "crisis_priority");
            int f_cd    = s2cp_json_obj_get(json_buf, toks, count, cur, "base_cooldown_sec");
            int f_prio  = s2cp_json_obj_get(json_buf, toks, count, cur, "priority");
            int f_ten   = s2cp_json_obj_get(json_buf, toks, count, cur, "title_en");
            int f_den   = s2cp_json_obj_get(json_buf, toks, count, cur, "desc_en");
            int f_tru   = s2cp_json_obj_get(json_buf, toks, count, cur, "title_ru");
            int f_dru   = s2cp_json_obj_get(json_buf, toks, count, cur, "desc_ru");
            int f_trig  = s2cp_json_obj_get(json_buf, toks, count, cur, "trigger");

            if (f_id < 0 || !s2cp_json_get_u32(json_buf, &toks[f_id], &id_u32) ||
                id_u32 < 1u || id_u32 >= S2CP_EVENT_CAPACITY) {
                ok = false;
                break;
            }
            if (next_reg->slots[id_u32].present) {
                /* Duplicate event ID */
                ok = false;
                break;
            }
            if (f_code < 0 || !s2cp_json_unescape(json_buf, &toks[f_code], code_name, sizeof(code_name)) ||
                code_name[0] == '\0') {
                ok = false;
                break;
            }
            if (f_sub < 0 || !s2cp_json_get_u32(json_buf, &toks[f_sub], &sub_id) || sub_id == 0u) {
                ok = false;
                break;
            }
            if (f_csub >= 0 && !s2cp_json_get_u32(json_buf, &toks[f_csub], &client_sub_id)) {
                ok = false;
                break;
            }
            if (f_coh >= 0 && !s2cp_json_get_bool(json_buf, &toks[f_coh], &client_on_host)) {
                ok = false;
                break;
            }
            if (f_c2 >= 0 && !s2cp_json_get_bool(json_buf, &toks[f_c2], &chaos_2nd)) {
                ok = false;
                break;
            }
            if (f_cp >= 0 && !s2cp_json_get_bool(json_buf, &toks[f_cp], &crisis_prio)) {
                ok = false;
                break;
            }
            if (f_cd < 0 || !s2cp_json_get_f32(json_buf, &toks[f_cd], &base_cd) || base_cd <= 0.0f) {
                ok = false;
                break;
            }
            if (f_prio >= 0) {
                if (!s2cp_json_get_u32(json_buf, &toks[f_prio], &prio_u32) || prio_u32 == 0u || prio_u32 > 255u) {
                    ok = false;
                    break;
                }
            }
            if (f_ten < 0 || !s2cp_json_unescape(json_buf, &toks[f_ten], title_en, sizeof(title_en)) || title_en[0] == '\0' ||
                f_den < 0 || !s2cp_json_unescape(json_buf, &toks[f_den], desc_en, sizeof(desc_en)) || desc_en[0] == '\0' ||
                f_tru < 0 || !s2cp_json_unescape(json_buf, &toks[f_tru], title_ru, sizeof(title_ru)) || title_ru[0] == '\0' ||
                f_dru < 0 || !s2cp_json_unescape(json_buf, &toks[f_dru], desc_ru, sizeof(desc_ru)) || desc_ru[0] == '\0') {
                ok = false;
                break;
            }

            s2cp_exec_scope_t exec_scope = S2CP_EXEC_LOCAL_ALL_PEERS;
            if (f_scope >= 0) {
                if (!s2cp_json_unescape(json_buf, &toks[f_scope], scope_str, sizeof(scope_str)) ||
                    !parse_exec_scope(scope_str, &exec_scope)) {
                    ok = false;
                    break;
                }
            }

            s2cp_target_policy_t target_policy = S2CP_TARGET_PRIMARY_LOWEST_HP;
            if (f_tpol >= 0) {
                if (!s2cp_json_unescape(json_buf, &toks[f_tpol], target_str, sizeof(target_str)) ||
                    !parse_target_policy(target_str, &target_policy)) {
                    ok = false;
                    break;
                }
            }

            s2cp_target_policy_t local_target_policy = S2CP_TARGET_ALL_PLAYERS;
            if (f_ltpol >= 0) {
                if (!s2cp_json_unescape(json_buf, &toks[f_ltpol], local_target_str, sizeof(local_target_str)) ||
                    !parse_target_policy(local_target_str, &local_target_policy)) {
                    ok = false;
                    break;
                }
            }

            s2cp_event_slot_t *slot = &next_reg->slots[id_u32];
            if (f_trig < 0 || !parse_trigger_spec(json_buf, toks, count, f_trig, &slot->info.trigger)) {
                ok = false;
                break;
            }

            slot->present                        = true;
            slot->info.id                        = (s2cp_event_id_t)id_u32;
            slot->info.depot_action_subid        = sub_id;
            slot->info.client_local_action_subid = client_sub_id;
            slot->info.client_local_on_host      = client_on_host;
            slot->info.exec_scope                = exec_scope;
            slot->info.target_policy             = target_policy;
            slot->info.local_target_policy       = local_target_policy;
            slot->info.chaos_second_target       = chaos_2nd;
            slot->info.crisis_priority           = crisis_prio || (id_u32 == (uint32_t)EVT_CHASSIS_BREACH);
            slot->info.base_cooldown_sec         = base_cd;
            slot->info.priority                  = (uint8_t)prio_u32;
            populate_slot_strings(slot, next_reg->depot_creator_id, next_reg->depot_id,
                                  code_name, sub_id, title_en, desc_en, title_ru, desc_ru);

            next_reg->active_count++;
            if ((uint16_t)id_u32 > next_reg->max_id) {
                next_reg->max_id = (uint16_t)id_u32;
            }

            cur = s2cp_json_skip(toks, count, cur);
        }
    }

    if (ok && next_reg->active_count > 0u) {
        g_registry = *next_reg;
        for (size_t i = 0u; i < S2CP_EVENT_CAPACITY; ++i) {
            if (g_registry.slots[i].present) {
                bind_slot_pointers(&g_registry.slots[i]);
            }
        }
    } else {
        ok = false;
    }

    free(next_reg);
    free(toks);
    return ok;
}

static FILE *open_file_utf8_rb(const char *path) {
    if (!path || path[0] == '\0') return NULL;
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (wlen <= 0 || wlen > 4096) return NULL;
    WCHAR *wpath = (WCHAR *)malloc((size_t)wlen * sizeof(WCHAR));
    if (!wpath) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, wlen);
    FILE *fp = _wfopen(wpath, L"rb");
    free(wpath);
    return fp;
#else
    return fopen(path, "rb");
#endif
}

bool s2cp_event_registry_load_file(const char *file_path) {
    ensure_registry_initialized();
    FILE *fp = open_file_utf8_rb(file_path);
    if (!fp) {
        return false;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long fsz = ftell(fp);
    if (fsz <= 0 || fsz > 4 * 1024 * 1024) {
        fclose(fp);
        return false;
    }
    rewind(fp);
    char *buf = (char *)malloc((size_t)fsz + 1u);
    if (!buf) {
        fclose(fp);
        return false;
    }
    size_t nread = fread(buf, 1u, (size_t)fsz, fp);
    fclose(fp);
    buf[nread] = '\0';

    bool ok = s2cp_event_registry_load_json(buf, nread);
    free(buf);
    return ok;
}

/* ---------------- Cross-Platform Deterministic Depot Tree Hash ---------------- */

typedef struct s2cp_path_list {
    char **items;
    size_t count;
    size_t cap;
} s2cp_path_list_t;

static bool path_list_push(s2cp_path_list_t *list, const char *rel_path) {
    if (list->count == list->cap) {
        size_t new_cap = (list->cap == 0u) ? 64u : (list->cap * 2u);
        char **ni = (char **)realloc(list->items, new_cap * sizeof(char *));
        if (!ni) return false;
        list->items = ni;
        list->cap   = new_cap;
    }
    size_t n = strlen(rel_path);
    char *copy = (char *)malloc(n + 1u);
    if (!copy) return false;
    memcpy(copy, rel_path, n + 1u);
    list->items[list->count++] = copy;
    return true;
}

static void path_list_free(s2cp_path_list_t *list) {
    for (size_t i = 0u; i < list->count; ++i) {
        free(list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0u;
    list->cap   = 0u;
}

static int cmp_rel_paths(const void *a, const void *b) {
    const unsigned char *sa = *(const unsigned char *const *)a;
    const unsigned char *sb = *(const unsigned char *const *)b;
    while (*sa && *sa == *sb) {
        ++sa;
        ++sb;
    }
    return (int)*sa - (int)*sb;
}

static bool collect_depot_files_rec(const char *root_dir,
                                    const char *rel_prefix,
                                    s2cp_path_list_t *out,
                                    int depth) {
    if (depth > 16) return true;

    char full_dir[2048];
    if (rel_prefix && rel_prefix[0] != '\0') {
        snprintf(full_dir, sizeof(full_dir), "%s/%s", root_dir, rel_prefix);
    } else {
        snprintf(full_dir, sizeof(full_dir), "%s", root_dir);
    }

#ifdef _WIN32
    char pattern[2064];
    snprintf(pattern, sizeof(pattern), "%s/*", full_dir);
    int wlen = MultiByteToWideChar(CP_UTF8, 0, pattern, -1, NULL, 0);
    if (wlen <= 0 || wlen > 4096) return false;
    WCHAR *wpat = (WCHAR *)malloc((size_t)wlen * sizeof(WCHAR));
    if (!wpat) return false;
    MultiByteToWideChar(CP_UTF8, 0, pattern, -1, wpat, wlen);

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wpat, &fd);
    free(wpat);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool ok = true;
    do {
        if (fd.cFileName[0] == L'.') {
            continue; /* skips ".", "..", and dotfiles */
        }
        char name_utf8[512];
        int n = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1,
                                    name_utf8, (int)sizeof(name_utf8), NULL, NULL);
        if (n <= 0) continue;

        char next_rel[1024];
        if (rel_prefix && rel_prefix[0] != '\0') {
            snprintf(next_rel, sizeof(next_rel), "%s/%s", rel_prefix, name_utf8);
        } else {
            snprintf(next_rel, sizeof(next_rel), "%s", name_utf8);
        }

        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
            if (!collect_depot_files_rec(root_dir, next_rel, out, depth + 1)) {
                ok = false;
                break;
            }
        } else {
            if (!path_list_push(out, next_rel)) {
                ok = false;
                break;
            }
        }
    } while (FindNextFileW(h, &fd));

    FindClose(h);
    return ok;
#else
    DIR *dp = opendir(full_dir);
    if (!dp) {
        return false;
    }
    bool ok = true;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') {
            continue;
        }
        char next_rel[1024];
        if (rel_prefix && rel_prefix[0] != '\0') {
            snprintf(next_rel, sizeof(next_rel), "%s/%s", rel_prefix, de->d_name);
        } else {
            snprintf(next_rel, sizeof(next_rel), "%s", de->d_name);
        }

        char entry_full[2048];
        snprintf(entry_full, sizeof(entry_full), "%s/%s", root_dir, next_rel);
        struct stat st;
        if (stat(entry_full, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (!collect_depot_files_rec(root_dir, next_rel, out, depth + 1)) {
                ok = false;
                break;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (!path_list_push(out, next_rel)) {
                ok = false;
                break;
            }
        }
    }
    closedir(dp);
    return ok;
#endif
}

static bool hash_file_crlf_normalized(const char *path, uint32_t *io_hash) {
    FILE *fp = open_file_utf8_rb(path);
    if (!fp) return false;

    uint8_t raw[4096];
    uint8_t norm[4096];
    bool pending_cr = false;
    uint32_t h = *io_hash;

    for (;;) {
        size_t n = fread(raw, 1u, sizeof(raw), fp);
        if (n == 0u) {
            break;
        }
        size_t out_n = 0u;
        for (size_t i = 0u; i < n; ++i) {
            uint8_t b = raw[i];
            if (pending_cr) {
                if (b == (uint8_t)'\n') {
                    norm[out_n++] = (uint8_t)'\n';
                    pending_cr = false;
                } else if (b == (uint8_t)'\r') {
                    norm[out_n++] = (uint8_t)'\r';
                    /* keep pending_cr = true */
                } else {
                    norm[out_n++] = (uint8_t)'\r';
                    if (out_n == sizeof(norm)) {
                        h = s2cp_fnv1a_32_update(h, norm, out_n);
                        out_n = 0u;
                    }
                    norm[out_n++] = b;
                    pending_cr = false;
                }
            } else if (b == (uint8_t)'\r') {
                pending_cr = true;
            } else {
                norm[out_n++] = b;
            }

            if (out_n == sizeof(norm)) {
                h = s2cp_fnv1a_32_update(h, norm, out_n);
                out_n = 0u;
            }
        }
        if (out_n > 0u) {
            h = s2cp_fnv1a_32_update(h, norm, out_n);
        }
    }

    if (pending_cr) {
        uint8_t cr = (uint8_t)'\r';
        h = s2cp_fnv1a_32_update(h, &cr, 1u);
    }

    bool had_err = ferror(fp) != 0;
    fclose(fp);
    if (had_err) return false;
    *io_hash = h;
    return true;
}

bool s2cp_compute_depot_tree_hash(const char *depot_dir,
                                  uint32_t *out_hash,
                                  size_t *out_file_count) {
    if (!depot_dir || depot_dir[0] == '\0' || !out_hash) {
        return false;
    }

    s2cp_path_list_t files;
    memset(&files, 0, sizeof(files));

    if (!collect_depot_files_rec(depot_dir, "", &files, 0) || files.count == 0u) {
        path_list_free(&files);
        return false;
    }

    qsort(files.items, files.count, sizeof(char *), cmp_rel_paths);

    uint32_t h = s2cp_fnv1a_32_init();
    static const uint8_t kPathSep = (uint8_t)'\n';
    static const uint8_t kFileSep = 0u;

    for (size_t i = 0u; i < files.count; ++i) {
        const char *rel = files.items[i];
        h = s2cp_fnv1a_32_update(h, rel, strlen(rel));
        h = s2cp_fnv1a_32_update(h, &kPathSep, 1u);

        char full_path[2048];
        snprintf(full_path, sizeof(full_path), "%s/%s", depot_dir, rel);
        if (!hash_file_crlf_normalized(full_path, &h)) {
            path_list_free(&files);
            return false;
        }
        h = s2cp_fnv1a_32_update(h, &kFileSep, 1u);
    }

    if (out_file_count) {
        *out_file_count = files.count;
    }
    *out_hash = (h != 0u) ? h : 0x77701001u;
    path_list_free(&files);
    return true;
}

/* ---------------- SplitMix64 & Director Helpers ---------------- */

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

static float s2cp_user_cadence_scale(const s2cp_game_snapshot_t *snap) {
    float scale = 1.0f;
    if (snap && isfinite(snap->event_cadence_scale) && snap->event_cadence_scale > 0.0f) {
        scale = snap->event_cadence_scale;
    }
    if (scale < 0.25f) {
        scale = 0.25f;
    } else if (scale > 4.0f) {
        scale = 4.0f;
    }
    return scale;
}

static float s2cp_effective_cadence_scale(const s2cp_game_snapshot_t *snap) {
    float scale = s2cp_user_cadence_scale(snap);
    if (snap && snap->chaos_protocol_active && scale < 2.0f) {
        scale = 2.0f;
    }
    if (scale < 0.25f) {
        scale = 0.25f;
    } else if (scale > 4.0f) {
        scale = 4.0f;
    }
    return scale;
}

static float s2cp_compute_global_cooldown(const s2cp_event_director_t *dir,
                                          float user_scale,
                                          bool chaos_protocol_active) {
    float normal_iv = 120.0f;
    float chaos_iv  = 60.0f;
    if (dir) {
        if (isfinite(dir->event_interval_sec) && dir->event_interval_sec >= 10.0f) {
            normal_iv = dir->event_interval_sec;
            if (normal_iv > 600.0f) normal_iv = 600.0f;
        }
        if (isfinite(dir->chaos_event_interval_sec) && dir->chaos_event_interval_sec >= 5.0f) {
            chaos_iv = dir->chaos_event_interval_sec;
            if (chaos_iv > 600.0f) chaos_iv = 600.0f;
        }
    }
    float base = chaos_protocol_active ? chaos_iv : normal_iv;
    float s = (isfinite(user_scale) && user_scale > 0.0f) ? user_scale : 1.0f;
    if (s < 0.25f) {
        s = 0.25f;
    } else if (s > 4.0f) {
        s = 4.0f;
    }
    float gcd = base / s;
    if (gcd < 5.0f) {
        gcd = 5.0f;
    } else if (gcd > 600.0f) {
        gcd = 600.0f;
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
            if ((uint32_t)event_id > 0u && (uint32_t)event_id < S2CP_EVENT_CAPACITY) {
                param = (25u + (roll % 26u)) * scale_pct / 100u;
            } else {
                param = 0u;
            }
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
    ensure_registry_initialized();
    uint32_t idx = (uint32_t)id;
    if (idx >= S2CP_EVENT_CAPACITY || !g_registry.slots[idx].present) {
        return NULL;
    }
    return &g_registry.slots[idx].info;
}

#define S2CP_FLOOR_ENTRY_REPEAT_COOLDOWN_SEC 90.0f

static void roll_initial_level_timers(s2cp_event_director_t *dir) {
    for (uint32_t id = 1u; id < S2CP_EVENT_CAPACITY; ++id) {
        dir->next_timer_sec[id] = 0.0f;
        if (!g_registry.slots[id].present) {
            continue;
        }
        const s2cp_event_trigger_spec_t *tr = &g_registry.slots[id].info.trigger;
        if (tr->timer_init_max > 0u) {
            uint32_t t = s2cp_splitmix64_range_u32(
                &dir->rng_state, tr->timer_init_min, tr->timer_init_max);
            dir->next_timer_sec[id] = (float)t;
        }
    }
}

static void record_recent_event(s2cp_event_director_t *dir, s2cp_event_id_t id) {
    if (!dir || (uint32_t)id == 0u || (uint32_t)id >= S2CP_EVENT_CAPACITY) {
        return;
    }
    for (size_t k = S2CP_RECENT_HISTORY_LEN - 1u; k > 0u; --k) {
        dir->recent_history[k] = dir->recent_history[k - 1u];
    }
    dir->recent_history[0] = id;
    if (dir->recent_history_count < (uint8_t)S2CP_RECENT_HISTORY_LEN) {
        dir->recent_history_count++;
    }
    dir->prev_event_id = dir->last_event_id;
    dir->last_event_id = id;
}

static bool is_in_recent_window(const s2cp_event_director_t *dir,
                                uint32_t event_id,
                                uint8_t window_len) {
    uint8_t limit = dir->recent_history_count;
    if (limit > (uint8_t)S2CP_RECENT_HISTORY_LEN) {
        limit = (uint8_t)S2CP_RECENT_HISTORY_LEN;
    }
    if (window_len < limit) {
        limit = window_len;
    }
    for (uint8_t k = 0u; k < limit; ++k) {
        if ((uint32_t)dir->recent_history[k] == event_id) {
            return true;
        }
    }
    return false;
}

void s2cp_event_director_init(s2cp_event_director_t *dir,
                              uint32_t level_seed,
                              bool enabled) {
    if (!dir) {
        return;
    }
    ensure_registry_initialized();

    memset(dir, 0, sizeof(*dir));
    dir->level_seed = level_seed;
    dir->rng_state  = ((uint64_t)level_seed << 32) ^ 0x5332435045565431ULL;
    if (dir->rng_state == 0ULL) {
        dir->rng_state = 0x5332435045565431ULL;
    }
    /* Warm up SplitMix64 state. */
    (void)s2cp_splitmix64_next(&dir->rng_state);

    dir->enabled                  = enabled;
    dir->next_event_seq           = 1u;
    dir->last_event_id            = EVT_NONE;
    dir->prev_event_id            = EVT_NONE;
    dir->recent_history_count     = 0u;
    dir->event_interval_sec       = 120.0f;
    dir->chaos_event_interval_sec = 60.0f;
    dir->entry_delay_sec          = 0.0f;

    roll_initial_level_timers(dir);
}

void s2cp_event_director_reset_level(s2cp_event_director_t *dir,
                                     uint32_t level_seed,
                                     bool enabled,
                                     bool preserve_run_counts) {
    if (!dir) {
        return;
    }
    ensure_registry_initialized();

    float saved_normal_iv = (isfinite(dir->event_interval_sec) && dir->event_interval_sec >= 10.0f)
                                ? dir->event_interval_sec : 120.0f;
    float saved_chaos_iv  = (isfinite(dir->chaos_event_interval_sec) && dir->chaos_event_interval_sec >= 5.0f)
                                ? dir->chaos_event_interval_sec : 60.0f;
    float saved_entry_delay = (isfinite(dir->entry_delay_sec) && dir->entry_delay_sec >= 0.0f)
                                  ? dir->entry_delay_sec : 0.0f;
    if (saved_entry_delay > 120.0f) {
        saved_entry_delay = 120.0f;
    }

    s2cp_event_id_t saved_recent[S2CP_RECENT_HISTORY_LEN];
    memcpy(saved_recent, dir->recent_history, sizeof(saved_recent));
    uint8_t saved_recent_count = dir->recent_history_count;
    if (saved_recent_count > (uint8_t)S2CP_RECENT_HISTORY_LEN) {
        saved_recent_count = (uint8_t)S2CP_RECENT_HISTORY_LEN;
    }
    s2cp_event_id_t saved_last = dir->last_event_id;
    s2cp_event_id_t saved_prev = dir->prev_event_id;

    uint32_t saved_counts[S2CP_EVENT_CAPACITY];
    uint32_t saved_total = 0u;
    if (preserve_run_counts) {
        memcpy(saved_counts, dir->trigger_counts, sizeof(saved_counts));
        saved_total = dir->total_triggers;
    }

    s2cp_event_director_init(dir, level_seed, enabled);
    s2cp_event_director_set_intervals(dir, saved_normal_iv, saved_chaos_iv);
    s2cp_event_director_set_entry_delay(dir, saved_entry_delay);

    if (saved_recent_count > 0u) {
        uint8_t clean_n = 0u;
        for (uint8_t k = 0u; k < saved_recent_count; ++k) {
            uint32_t eid = (uint32_t)saved_recent[k];
            if (eid > 0u && eid < S2CP_EVENT_CAPACITY) {
                dir->recent_history[clean_n++] = (s2cp_event_id_t)eid;
            }
        }
        dir->recent_history_count = clean_n;
        dir->last_event_id = (clean_n >= 1u) ? dir->recent_history[0] : EVT_NONE;
        dir->prev_event_id = (clean_n >= 2u) ? dir->recent_history[1] : EVT_NONE;
    } else if ((uint32_t)saved_last > 0u && (uint32_t)saved_last < S2CP_EVENT_CAPACITY) {
        if ((uint32_t)saved_prev > 0u && (uint32_t)saved_prev < S2CP_EVENT_CAPACITY) {
            record_recent_event(dir, saved_prev);
        }
        record_recent_event(dir, saved_last);
    }

    if (preserve_run_counts) {
        memcpy(dir->trigger_counts, saved_counts, sizeof(dir->trigger_counts));
        dir->total_triggers = saved_total;
    }

    /* Apply floor-entry grace cooldown to recently triggered events (and, within a run,
     * any event already ahead of the universal pool's minimum trigger count) so early-reactive
     * triggers (e.g. t=5s co-op proximity, first overheat, early 4-kill burst) do not
     * preempt unseen/timed events at the start of consecutive floors or runs. */
    for (uint8_t k = 0u; k < dir->recent_history_count; ++k) {
        uint32_t eid = (uint32_t)dir->recent_history[k];
        if (eid == 0u || eid >= S2CP_EVENT_CAPACITY || !g_registry.slots[eid].present) {
            continue;
        }
        float grace_cd = g_registry.slots[eid].info.base_cooldown_sec;
        if (grace_cd < S2CP_FLOOR_ENTRY_REPEAT_COOLDOWN_SEC) {
            grace_cd = S2CP_FLOOR_ENTRY_REPEAT_COOLDOWN_SEC;
        }
        if (dir->cooldown_remaining[eid] < grace_cd) {
            dir->cooldown_remaining[eid] = grace_cd;
        }
    }

    if (preserve_run_counts) {
        uint32_t min_univ_count = UINT32_MAX;
        for (uint32_t eid = 1u; eid < S2CP_EVENT_CAPACITY; ++eid) {
            if (!g_registry.slots[eid].present) {
                continue;
            }
            const s2cp_event_trigger_spec_t *tr = &g_registry.slots[eid].info.trigger;
            if (tr->min_players > 1u || tr->require_overheat || tr->require_crisis ||
                tr->kill_milestone_step > 0u || tr->or_boss_killed) {
                continue;
            }
            if (dir->trigger_counts[eid] < min_univ_count) {
                min_univ_count = dir->trigger_counts[eid];
            }
        }
        if (min_univ_count != UINT32_MAX) {
            for (uint32_t eid = 1u; eid < S2CP_EVENT_CAPACITY; ++eid) {
                if (!g_registry.slots[eid].present || dir->trigger_counts[eid] <= min_univ_count) {
                    continue;
                }
                float grace_cd = g_registry.slots[eid].info.base_cooldown_sec;
                if (grace_cd < S2CP_FLOOR_ENTRY_REPEAT_COOLDOWN_SEC) {
                    grace_cd = S2CP_FLOOR_ENTRY_REPEAT_COOLDOWN_SEC;
                }
                if (dir->cooldown_remaining[eid] < grace_cd) {
                    dir->cooldown_remaining[eid] = grace_cd;
                }
            }
        }
    }
}

void s2cp_event_director_mix_entropy(s2cp_event_director_t *dir, uint64_t salt) {
    if (!dir) {
        return;
    }
    ensure_registry_initialized();
    uint64_t mixed = dir->rng_state ^
                     (salt * 0x9E3779B97F4A7C15ULL) ^
                     0xBF58476D1CE4E5B9ULL;
    if (mixed == 0ULL) {
        mixed = 0x5332435045565431ULL;
    }
    dir->rng_state = mixed;
    (void)s2cp_splitmix64_next(&dir->rng_state);
    roll_initial_level_timers(dir);
}

void s2cp_event_director_set_intervals(s2cp_event_director_t *dir,
                                       float event_interval_sec,
                                       float chaos_event_interval_sec) {
    if (!dir) {
        return;
    }
    if (!isfinite(event_interval_sec)) {
        event_interval_sec = 120.0f;
    } else if (event_interval_sec < 10.0f) {
        event_interval_sec = 10.0f;
    } else if (event_interval_sec > 600.0f) {
        event_interval_sec = 600.0f;
    }

    if (!isfinite(chaos_event_interval_sec)) {
        chaos_event_interval_sec = 60.0f;
    } else if (chaos_event_interval_sec < 5.0f) {
        chaos_event_interval_sec = 5.0f;
    } else if (chaos_event_interval_sec > 600.0f) {
        chaos_event_interval_sec = 600.0f;
    }

    dir->event_interval_sec       = event_interval_sec;
    dir->chaos_event_interval_sec = chaos_event_interval_sec;
}

void s2cp_event_director_set_entry_delay(s2cp_event_director_t *dir,
                                         float delay_sec) {
    if (!dir) {
        return;
    }
    if (!isfinite(delay_sec)) {
        delay_sec = 0.0f;
    } else if (delay_sec < 0.0f) {
        delay_sec = 0.0f;
    } else if (delay_sec > 120.0f) {
        delay_sec = 120.0f;
    }
    dir->entry_delay_sec = delay_sec;
}

void s2cp_event_director_set_floor_cleared(s2cp_event_director_t *dir, bool cleared) {
    if (!dir) {
        return;
    }
    dir->floor_cleared = cleared;
}

static bool eval_trigger_clause(const s2cp_event_director_t *dir,
                                const s2cp_game_snapshot_t *snap,
                                const s2cp_trigger_clause_t *c,
                                float scaled_time) {
    if (c->or_boss_killed && !snap->boss_just_killed) {
        return false;
    }
    if (c->min_time_sec > 0.0f && dir->level_time_sec < c->min_time_sec) {
        return false;
    }
    if (c->min_scaled_time_sec > 0.0f && scaled_time < c->min_scaled_time_sec) {
        return false;
    }
    if (c->min_terror > 0u && snap->terror_level < c->min_terror) {
        return false;
    }
    if (c->min_kills_total > 0u && snap->kill_count_total < c->min_kills_total) {
        return false;
    }
    if (c->min_kills_10s > 0u && snap->kills_in_last_10s < c->min_kills_10s) {
        return false;
    }
    return true;
}

static bool eval_event_eligible(const s2cp_event_director_t *dir,
                                const s2cp_game_snapshot_t *snap,
                                const s2cp_event_info_t *info,
                                float scaled_time) {
    uint32_t id = (uint32_t)info->id;
    const s2cp_event_trigger_spec_t *tr = &info->trigger;

    if (dir->cooldown_remaining[id] > 0.0f) {
        return false;
    }
    if (tr->min_players > 0u && snap->player_count < tr->min_players) {
        return false;
    }
    if (tr->require_no_downed && snap->any_player_downed) {
        return false;
    }
    if (tr->require_overheat && !snap->any_player_overheating) {
        return false;
    }
    if (tr->require_crisis) {
        float hp_thr = (tr->require_hp_below > 0.0f) ? tr->require_hp_below : 0.25f;
        bool crisis = snap->any_player_downed ||
                      (isfinite(snap->min_player_health_pct) &&
                       snap->min_player_health_pct < hp_thr);
        if (!crisis) {
            return false;
        }
    }
    if (tr->min_coop_prox_sec > 0.0f &&
        dir->coop_proximity_accum_sec < tr->min_coop_prox_sec) {
        return false;
    }
    if (tr->kill_milestone_step > 0u) {
        uint32_t milestone = snap->kill_count_total / tr->kill_milestone_step;
        bool ok = (milestone > dir->last_kill_milestone[id]) ||
                  (tr->or_boss_killed && snap->boss_just_killed);
        if (!ok) {
            return false;
        }
    } else if (tr->or_boss_killed && !snap->boss_just_killed) {
        return false;
    }
    if (tr->timer_init_max > 0u && scaled_time < dir->next_timer_sec[id]) {
        return false;
    }
    if (tr->min_time_sec > 0.0f && dir->level_time_sec < tr->min_time_sec) {
        return false;
    }
    if (tr->min_scaled_time_sec > 0.0f && scaled_time < tr->min_scaled_time_sec) {
        return false;
    }
    if (tr->min_terror > 0u && snap->terror_level < tr->min_terror) {
        return false;
    }
    if (tr->min_kills_total > 0u && snap->kill_count_total < tr->min_kills_total) {
        return false;
    }
    if (tr->min_kills_10s > 0u && snap->kills_in_last_10s < tr->min_kills_10s) {
        return false;
    }

    if (tr->any_of_count > 0u) {
        bool any_ok = false;
        for (uint8_t k = 0u; k < tr->any_of_count; ++k) {
            if (eval_trigger_clause(dir, snap, &tr->any_of[k], scaled_time)) {
                any_ok = true;
                break;
            }
        }
        if (!any_ok) {
            return false;
        }
    }
    return true;
}

static uint32_t resolve_host_target_entity(s2cp_event_director_t *dir,
                                           const s2cp_game_snapshot_t *snap,
                                           const s2cp_event_info_t *info) {
    uint32_t target_id = snap->primary_target_entity_id;

    if (info->target_policy == S2CP_TARGET_OVERHEAT_PLAYER) {
        if (snap->overheat_target_entity_id != 0u) {
            target_id = snap->overheat_target_entity_id;
        }
        return target_id;
    }

    if (info->target_policy == S2CP_TARGET_HOST_RANDOM_LIVING) {
        uint32_t sorted[S2CP_MAX_LIVING_PLAYERS];
        size_t n = 0u;
        size_t raw_n = snap->living_player_count;
        if (raw_n > S2CP_MAX_LIVING_PLAYERS) {
            raw_n = S2CP_MAX_LIVING_PLAYERS;
        }

        /* Insertion sort ascending by entity_id (deduplicating non-zero IDs). */
        for (size_t i = 0u; i < raw_n; ++i) {
            uint32_t eid = snap->living_player_entity_ids[i];
            if (eid == 0u) continue;
            bool dup = false;
            for (size_t k = 0u; k < n; ++k) {
                if (sorted[k] == eid) {
                    dup = true;
                    break;
                }
            }
            if (dup) continue;
            size_t j = n;
            while (j > 0u && sorted[j - 1u] > eid) {
                sorted[j] = sorted[j - 1u];
                --j;
            }
            sorted[j] = eid;
            ++n;
        }

        if (n > 0u) {
            uint32_t pick = s2cp_splitmix64_range_u32(
                &dir->rng_state, 0u, (uint32_t)(n - 1u));
            return sorted[pick];
        }
    }

    return target_id;
}

bool s2cp_event_director_step(s2cp_event_director_t *dir,
                              float dt_sec,
                              const s2cp_game_snapshot_t *snap,
                              s2cp_triggered_event_t *out_evt) {
    if (!dir || !snap || !dir->enabled) {
        return false;
    }
    if (snap->floor_cleared) {
        dir->floor_cleared = true;
    }
    if (dir->floor_cleared || snap->suspend_triggers) {
        return false;
    }
    ensure_registry_initialized();

    if (!isfinite(dt_sec) || dt_sec < 0.0f) {
        dt_sec = 0.0f;
    }

    float scale     = s2cp_effective_cadence_scale(snap);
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
    for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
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

    float effective_entry_delay = (dir->entry_delay_sec <= 0.0f)
        ? 0.0f
        : (snap->chaos_protocol_active
               ? fmaxf(fminf(dir->entry_delay_sec, 10.0f), dir->entry_delay_sec * 0.6f)
               : dir->entry_delay_sec);
    if (effective_entry_delay > 0.0f && dir->level_time_sec < effective_entry_delay) {
        return false;
    }

    /* Evaluate local eligibility across the entire dynamic event registry (up to 63 events). */
    float scaled_time = dir->level_time_sec * scale;
    bool eligible[S2CP_EVENT_CAPACITY];
    memset(eligible, 0, sizeof(eligible));

    for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
        if (!g_registry.slots[i].present) {
            continue;
        }
        if (eval_event_eligible(dir, snap, &g_registry.slots[i].info, scaled_time)) {
            eligible[i] = true;
        }
    }

    /* Rule A: strict no back-to-back repeat of last_event_id. */
    if ((uint32_t)dir->last_event_id > 0u &&
        (uint32_t)dir->last_event_id < S2CP_EVENT_CAPACITY) {
        eligible[(uint32_t)dir->last_event_id] = false;
    }

    bool any_eligible = false;
    for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
        if (eligible[i]) {
            any_eligible = true;
            break;
        }
    }
    if (!any_eligible) {
        return false;
    }

    /* Rule B1: rolling recent-event exclusion window (up to S2CP_RECENT_HISTORY_LEN = 8).
     * Pick the widest window W in [min(recent_history_count, 8) .. 2] that still leaves at
     * least one eligible event outside recent_history[0 .. W-1], then exclude all events in
     * that window. Prevents repeats across large pools and cleanly degrades for small pools. */
    uint8_t max_win = dir->recent_history_count;
    if (max_win > (uint8_t)S2CP_RECENT_HISTORY_LEN) {
        max_win = (uint8_t)S2CP_RECENT_HISTORY_LEN;
    }
    uint8_t applied_win = 0u;
    for (uint8_t w = max_win; w >= 2u; --w) {
        bool has_outside = false;
        for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
            if (eligible[i] && !is_in_recent_window(dir, i, w)) {
                has_outside = true;
                break;
            }
        }
        if (has_outside) {
            applied_win = w;
            break;
        }
    }
    if (applied_win >= 2u) {
        for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
            if (eligible[i] && is_in_recent_window(dir, i, applied_win)) {
                eligible[i] = false;
            }
        }
    }

    /* Rule B2: <= 30% max share cap when total_triggers >= 4. */
    if (dir->total_triggers >= 4u) {
        bool has_under_cap = false;
        for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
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
            for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
                if (!eligible[i]) {
                    continue;
                }
                uint64_t lhs = (uint64_t)(dir->trigger_counts[i] + 1u) * 100ULL;
                uint64_t rhs = (uint64_t)(dir->total_triggers + 1u) * 30ULL;
                if (lhs > rhs) {
                    eligible[i] = false;
                }
            }
        }
    }

    /* Rule C: strict least-triggered tier FIRST, then priority + SplitMix64 uniform tie-break.
     * Unseen / least-triggered events always beat already-triggered events (including crisis/high
     * priority events) so the entire eligible pool rotates before any event repeats. */
    uint32_t min_count = UINT32_MAX;
    for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
        if (eligible[i] && dir->trigger_counts[i] < min_count) {
            min_count = dir->trigger_counts[i];
        }
    }
    if (min_count == UINT32_MAX) {
        return false;
    }

    uint8_t best_prio = 0u;
    s2cp_event_id_t candidates[S2CP_EVENT_CAPACITY];
    size_t cand_count = 0u;

    for (uint32_t i = 1u; i < S2CP_EVENT_CAPACITY; ++i) {
        if (!eligible[i] || dir->trigger_counts[i] != min_count) {
            continue;
        }
        const s2cp_event_info_t *info = &g_registry.slots[i].info;
        uint8_t prio = info->priority;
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
        uint32_t pick = s2cp_splitmix64_range_u32(
            &dir->rng_state, 0u, (uint32_t)(cand_count - 1u));
        chosen = candidates[pick];
    }

    const s2cp_event_info_t *chosen_info = &g_registry.slots[(uint32_t)chosen].info;

    /* Update event-specific timers/milestones and unscaled global anti-overlap cooldown. */
    dir->cooldown_remaining[(uint32_t)chosen] = chosen_info->base_cooldown_sec;
    dir->global_cooldown_remaining =
        s2cp_compute_global_cooldown(dir, s2cp_user_cadence_scale(snap), snap->chaos_protocol_active);

    if (chosen_info->trigger.timer_repeat_max > 0u) {
        dir->next_timer_sec[(uint32_t)chosen] =
            scaled_time +
            (float)s2cp_splitmix64_range_u32(&dir->rng_state,
                                             chosen_info->trigger.timer_repeat_min,
                                             chosen_info->trigger.timer_repeat_max);
    }
    if (chosen_info->trigger.min_coop_prox_sec > 0.0f) {
        dir->coop_proximity_accum_sec = 0.0f;
    }
    if (chosen_info->trigger.kill_milestone_step > 0u) {
        uint32_t km = snap->kill_count_total / chosen_info->trigger.kill_milestone_step;
        if (km > dir->last_kill_milestone[(uint32_t)chosen]) {
            dir->last_kill_milestone[(uint32_t)chosen] = km;
        }
    }

    record_recent_event(dir, chosen);
    dir->trigger_counts[(uint32_t)chosen]++;
    dir->total_triggers++;

    uint64_t sub_seed = s2cp_splitmix64_next(&dir->rng_state);
    uint16_t intensity_bps = (uint16_t)lroundf(scale * 10000.0f);
    if (intensity_bps < 2500u) {
        intensity_bps = 2500u;
    }

    uint32_t sub_roll = 0u;
    uint32_t param = 0u;
    s2cp_compute_wire_subroll(chosen, sub_seed, intensity_bps, &sub_roll, &param);

    uint32_t target_id = resolve_host_target_entity(dir, snap, chosen_info);

    if (out_evt) {
        out_evt->event_id         = chosen;
        out_evt->event_seq        = dir->next_event_seq;
        out_evt->tick             = snap->tick;
        out_evt->sub_seed         = sub_seed;
        out_evt->sub_roll_u32     = sub_roll;
        out_evt->param            = param;
        out_evt->target_entity_id = target_id;
        out_evt->intensity_bps    = intensity_bps;
        out_evt->info             = chosen_info;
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
    ensure_registry_initialized();

    if (wire_evt->event_id == 0u || wire_evt->event_id >= S2CP_EVENT_CAPACITY) {
        return false;
    }
    const s2cp_event_info_t *info = s2cp_event_get_info((s2cp_event_id_t)wire_evt->event_id);
    if (!info) {
        return false;
    }

    s2cp_event_id_t id = (s2cp_event_id_t)wire_evt->event_id;
    if (wire_evt->event_seq >= dir->next_event_seq) {
        dir->next_event_seq = wire_evt->event_seq + 1u;
    }
    dir->cooldown_remaining[(uint32_t)id] = info->base_cooldown_sec;
    float remote_scale = (wire_evt->intensity_bps > 0u)
                             ? ((float)wire_evt->intensity_bps / 10000.0f)
                             : 1.0f;
    if (!isfinite(remote_scale) || remote_scale <= 0.0f) {
        remote_scale = 1.0f;
    } else if (remote_scale < 0.25f) {
        remote_scale = 0.25f;
    } else if (remote_scale > 4.0f) {
        remote_scale = 4.0f;
    }
    bool remote_chaos = (remote_scale >= 1.99f);
    float remote_user_scale = remote_chaos ? (remote_scale * 0.5f) : remote_scale;
    dir->global_cooldown_remaining =
        s2cp_compute_global_cooldown(dir, remote_user_scale, remote_chaos);
    record_recent_event(dir, id);
    dir->trigger_counts[(uint32_t)id]++;
    dir->total_triggers++;

    uint32_t sub_roll = 0u;
    uint32_t param = 0u;
    s2cp_compute_wire_subroll(
        id, wire_evt->rng_seed, wire_evt->intensity_bps, &sub_roll, &param);

    /* Client strictly trusts host-chosen wire_evt->target_entity_id (never re-rolls locally). */
    if (out_evt) {
        out_evt->event_id         = id;
        out_evt->event_seq        = wire_evt->event_seq;
        out_evt->tick             = wire_evt->tick;
        out_evt->sub_seed         = wire_evt->rng_seed;
        out_evt->sub_roll_u32     = sub_roll;
        out_evt->param            = param;
        out_evt->target_entity_id = wire_evt->target_entity_id;
        out_evt->intensity_bps    = wire_evt->intensity_bps;
        out_evt->info             = info;
    }
    return true;
}

bool s2cp_event_plan_execution(const s2cp_triggered_event_t *evt,
                               bool is_multiplayer,
                               bool is_host,
                               s2cp_event_exec_plan_t *out_plan) {
    if (!evt || !out_plan) {
        return false;
    }
    memset(out_plan, 0, sizeof(*out_plan));

    const s2cp_event_info_t *info = evt->info ? evt->info : s2cp_event_get_info(evt->event_id);
    if (!info || info->id == EVT_NONE) {
        return false;
    }

    bool is_remote_client = (is_multiplayer && !is_host);
    out_plan->show_hud_banner = true;

    if (info->exec_scope == S2CP_EXEC_HOST_ONLY_WORLD_SPAWN) {
        if (!is_remote_client) {
            out_plan->primary_action_subid      = info->depot_action_subid;
            out_plan->primary_target_policy     = info->target_policy;
            out_plan->apply_chaos_second_target =
                (info->chaos_second_target && evt->intensity_bps >= 15000u);
        } else {
            /* Remote client never executes world spawn action -> 0 duplicate spawns. */
            out_plan->primary_action_subid      = 0u;
            out_plan->primary_target_policy     = info->target_policy;
            out_plan->apply_chaos_second_target = false;
        }
    } else {
        out_plan->primary_action_subid      = info->depot_action_subid;
        out_plan->primary_target_policy     = info->target_policy;
        out_plan->apply_chaos_second_target = false;
    }

    if (info->client_local_action_subid != 0u &&
        (is_remote_client || info->client_local_on_host)) {
        out_plan->local_action_subid  = info->client_local_action_subid;
        out_plan->local_target_policy = info->local_target_policy;
    }

    return true;
}
