#include "il2cpp_api.h"
#include "hook_x64.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------- Deterministic Gameplay & Event Director State ---------------- */

static CRITICAL_SECTION      g_gp_cs;
static bool                  g_gp_cs_init = false;
static s2cp_event_director_t g_director;

static Il2CppObject * volatile g_entity_mgr      = NULL;
static Il2CppObject * volatile g_sys_msg_mgr     = NULL;
static Il2CppObject * volatile g_terror_mgr      = NULL;
static Il2CppObject * volatile g_active_gamemode = NULL;

static uint32_t g_level_seed           = 1u;
static uint32_t g_sim_tick             = 0u;
static uint16_t g_last_player_count    = 1u;
static uint32_t g_kill_count_total     = 0u;
static uint64_t g_kill_timestamps[64];
static size_t   g_kill_ts_head         = 0u;
static size_t   g_kill_ts_count        = 0u;
static bool     g_boss_just_killed     = false;
static bool     g_player_overheating   = false;
static float    g_overheat_latch_sec   = 0.0f;
static uint32_t g_overheat_entity_id   = 0u;
static uint32_t g_last_event_seq       = 0u;
static uint64_t g_last_checksum_ms     = 0ULL;
static uint64_t g_active_mod_mask         = 0ULL;
static uint64_t g_last_logged_mod_mask    = 0ULL;
static uint64_t g_active_mod_mask_hi      = 0ULL;
static uint64_t g_last_logged_mod_mask_hi = 0ULL;

/* Floor-cleared detection state (reset on RandomizationManager.SetSeedForLevel) */
static bool     g_floor_cleared             = false;
static bool     g_floor_cleared_logged      = false;
static bool     g_saw_hostile_enemy         = false;
static float    g_zero_hostiles_accum_sec   = 0.0f;
static float    g_recent_spawn_grace_sec    = 0.0f;
static bool     g_multistage_wave_active    = false;
static bool     g_teleporter_triggered      = false;
static float    g_hostile_scan_accum_sec    = 0.0f;
static int32_t  g_last_living_hostiles      = -1;

/* Bitmask helper for Depot 777001_1001 DifficultyModifierConfig sub-IDs 201..264 (lo) & 265..328 (hi) */
#define S2CP_MOD_SUBID_BASE          201
#define S2CP_MOD_SUBID_MAX           264
#define S2CP_MOD_BIT(sub_id)         (1ULL << (uint32_t)((sub_id) - S2CP_MOD_SUBID_BASE))
#define S2CP_MOD_BIT_CHAOS_PROTOCOL  S2CP_MOD_BIT(203)
#define S2CP_MOD_HI_SUBID_BASE       265
#define S2CP_MOD_HI_SUBID_MAX        328
#define S2CP_MOD_HI_BIT(sub_id)      (1ULL << (uint32_t)((sub_id) - S2CP_MOD_HI_SUBID_BASE))

/* Pending remote event queue (for client receiving host S2CP_MSG_EVENT_TRIGGER on network thread) */
#define S2CP_PENDING_REMOTE_CAP 16u
static s2cp_event_trigger_t g_pending_remote[S2CP_PENDING_REMOTE_CAP];
static size_t               g_pending_remote_count = 0u;

/* Pending HUD banner queue for SystemMessageManager.GetNextMessage */
#define S2CP_BANNER_QUEUE_CAP 8u
typedef struct s2cp_hud_banner {
    char title[128];
    char desc[256];
    bool is_ru;
} s2cp_hud_banner_t;

static s2cp_hud_banner_t g_banner_queue[S2CP_BANNER_QUEUE_CAP];
static size_t            g_banner_head  = 0u;
static size_t            g_banner_count = 0u;

/* Active HUD banner override state (intercepts LocalizeStringEvent.UpdateString) */
static bool              g_active_banner_active    = false;
static uint64_t          g_active_banner_until_ms  = 0ULL;
static Il2CppObject     *g_active_banner_hl        = NULL;
static Il2CppObject     *g_active_banner_ds        = NULL;
static bool              g_banner_handlers_cleared = false;
static bool              g_locale_logged           = false;
static s2cp_hud_banner_t g_active_banner;

/* Cached IL2CPP classes, methods, and field offsets */
static Il2CppClass *g_cls_action_mgr      = NULL;
static Il2CppClass *g_cls_depot_res_id    = NULL;
static Il2CppClass *g_cls_depot_id        = NULL;
static Il2CppClass *g_cls_entity_mgr      = NULL;
static Il2CppClass *g_cls_game_entity     = NULL;
static Il2CppClass *g_cls_entity_stats    = NULL;
static Il2CppClass *g_cls_weapon_inv      = NULL;
static Il2CppClass *g_cls_sys_msg_mgr     = NULL;
static Il2CppClass *g_cls_loca_str_evt    = NULL;
static Il2CppClass *g_cls_loca_settings   = NULL;
static Il2CppClass *g_cls_locale          = NULL;
static Il2CppClass *g_cls_terror_mgr      = NULL;
static Il2CppClass *g_cls_gamemode        = NULL;
static Il2CppClass *g_cls_campaign        = NULL;
static Il2CppClass *g_cls_diff_mod_cfg    = NULL;
static Il2CppClass *g_cls_s2_team_mgr     = NULL;

static const MethodInfo *g_mi_act_inst         = NULL;
static const MethodInfo *g_mi_act_add          = NULL;
static const MethodInfo *g_mi_depot_ctor3      = NULL;
static const MethodInfo *g_mi_get_local_player = NULL;
static const MethodInfo *g_mi_get_players      = NULL;
static const MethodInfo *g_mi_get_entities     = NULL;
static const MethodInfo *g_mi_get_bosses       = NULL;
static const MethodInfo *g_mi_get_entity_by_id = NULL;
static const MethodInfo *g_mi_ent_is_trap      = NULL;
static const MethodInfo *g_mi_stats_get_pct    = NULL;
static const MethodInfo *g_mi_terror_get_lvl   = NULL;
static const MethodInfo *g_mi_gm_get_state     = NULL;
static const MethodInfo *g_mi_gm_get_team_mgr  = NULL;
static const MethodInfo *g_mi_tm_get_ml_team   = NULL;
static const MethodInfo *g_mi_camp_is_ended    = NULL;
static const MethodInfo *g_mi_camp_is_mainmenu = NULL;
static const MethodInfo *g_mi_camp_is_tutorial = NULL;
static const MethodInfo *g_mi_sysmsg_add       = NULL;
static const MethodInfo *g_mi_loca_update_str  = NULL;
static const MethodInfo *g_mi_loca_clear_chg   = NULL;
static const MethodInfo *g_mi_loca_reg_chg     = NULL;
static const MethodInfo *g_mi_get_sel_locale   = NULL;
static const MethodInfo *g_mi_get_locale_name  = NULL;
static const MethodInfo *g_mi_app_sys_lang     = NULL;
static const MethodInfo *g_mi_app_persist_path = NULL;

static int32_t g_off_ent_id             = -1;
static int32_t g_off_ent_stats          = -1;
static int32_t g_off_ent_is_player      = -1;
static int32_t g_off_ent_is_boss        = -1;
static int32_t g_off_ent_is_active      = -1;
static int32_t g_off_ent_is_shop        = -1;
static int32_t g_off_ent_is_chest       = -1;
static int32_t g_off_ent_is_pickup      = -1;
static int32_t g_off_ent_controller     = -1;
static int32_t g_off_ent_team           = -1;
static int32_t g_off_ent_marked_destroy = -1;
static int32_t g_off_ent_pos            = -1;
static int32_t g_off_stats_perm_invuln  = -1;
static int32_t g_off_winv_owner         = -1;
static int32_t g_off_list_items         = -1;
static int32_t g_off_list_size          = -1;
static int32_t g_off_gm_campaign        = -1;
static int32_t g_off_camp_diff_mods     = -1;
static int32_t g_off_diffcfg_resid      = -1;
static int32_t g_off_dresid_depotid     = -1;
static int32_t g_off_dresid_idindepot   = -1;
static int32_t g_off_depotid_creator    = -1;
static int32_t g_off_depotid_id         = -1;
static int32_t g_off_sysmsg_headline    = -1;
static int32_t g_off_sysmsg_desc        = -1;

/* Hooks */
typedef void (*fn_set_seed_t)(Il2CppObject *self, int32_t seed, const MethodInfo *mi);
typedef void (*fn_sim_update_t)(Il2CppObject *self, float dt, const MethodInfo *mi);
typedef void (*fn_on_entity_died_t)(Il2CppObject *self, Il2CppObject *entity, const MethodInfo *mi);
typedef void (*fn_teleporter_triggered_t)(Il2CppObject *self, Il2CppObject *entity, const MethodInfo *mi);
typedef void (*fn_overheat_t)(Il2CppObject *self, Il2CppObject *ranged_ctrl, const MethodInfo *mi);
typedef void (*fn_void0_t)(Il2CppObject *self, const MethodInfo *mi);
typedef uint8_t (*fn_bool0_t)(Il2CppObject *self, const MethodInfo *mi);
typedef void (*fn_loca_update_str_t)(Il2CppObject *self, Il2CppString *value, const MethodInfo *mi);
typedef void (*fn_terror_init_t)(Il2CppObject *self, float amount_needed, float mult_inc, const MethodInfo *mi);
typedef void (*fn_terror_prog_t)(Il2CppObject *self, float progress, uint8_t network_trigger, const MethodInfo *mi);

static s2cp_hook_t g_hk_set_seed;
static s2cp_hook_t g_hk_sim_update;
static s2cp_hook_t g_hk_gm_update;
static s2cp_hook_t g_hk_roguelite_died;
static s2cp_hook_t g_hk_teleporter_triggered;
static s2cp_hook_t g_hk_overheat;
static s2cp_hook_t g_hk_entmgr_start;
static s2cp_hook_t g_hk_entmgr_destroy;
static s2cp_hook_t g_hk_sysmsg_start;
static s2cp_hook_t g_hk_sysmsg_next;
static s2cp_hook_t g_hk_loca_update_str;
static s2cp_hook_t g_hk_terror_init;
static s2cp_hook_t g_hk_terror_prog;

static fn_set_seed_t             orig_set_seed             = NULL;
static fn_sim_update_t           orig_sim_update           = NULL;
static fn_sim_update_t           orig_gm_update            = NULL;
static fn_on_entity_died_t       orig_roguelite_died       = NULL;
static fn_teleporter_triggered_t orig_teleporter_triggered = NULL;
static fn_overheat_t             orig_overheat             = NULL;
static fn_void0_t           orig_entmgr_start    = NULL;
static fn_void0_t           orig_entmgr_destroy  = NULL;
static fn_void0_t           orig_sysmsg_start    = NULL;
static fn_bool0_t           orig_sysmsg_next     = NULL;
static fn_loca_update_str_t orig_loca_update_str = NULL;
static fn_terror_init_t     orig_terror_init     = NULL;
static fn_terror_prog_t     orig_terror_prog     = NULL;

/* ---------------- Safe Field Readers ---------------- */

static bool read_bool_at(Il2CppObject *obj, int32_t off) {
    if (!obj || off < 0) return false;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, 1u)) return false;
    return (*p != 0u);
}

static int32_t read_i32_at(Il2CppObject *obj, int32_t off) {
    if (!obj || off < 0) return 0;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(int32_t))) return 0;
    return *(const int32_t *)p;
}

static Il2CppObject *read_ptr_at(Il2CppObject *obj, int32_t off) {
    if (!obj || off < 0) return NULL;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(void *))) return NULL;
    return *(Il2CppObject *const *)p;
}

typedef struct s2cp_vec3 {
    float x, y, z;
} s2cp_vec3_t;

static bool read_vec3_at(Il2CppObject *obj, int32_t off, s2cp_vec3_t *out) {
    if (!obj || off < 0 || !out) return false;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(s2cp_vec3_t))) return false;
    *out = *(const s2cp_vec3_t *)p;
    return isfinite(out->x) && isfinite(out->y) && isfinite(out->z);
}

static void ensure_list_offsets(Il2CppObject *list) {
    if (!list || (g_off_list_items >= 0 && g_off_list_size >= 0)) return;
    Il2CppClass *lcls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(list) : NULL;
    if (lcls) {
        g_off_list_items = s2cp_il2cpp_get_field_offset(lcls, "_items");
        g_off_list_size  = s2cp_il2cpp_get_field_offset(lcls, "_size");
    }
}

static bool il2cpp_string_is_russian_locale(Il2CppString *s) {
    if (!s || !g_il2cpp.string_chars || !g_il2cpp.string_length) return false;
    int32_t len = g_il2cpp.string_length(s);
    const uint16_t *ch = g_il2cpp.string_chars(s);
    if (!ch || len <= 0 || len > 128) return false;
    char ascii[129];
    for (int32_t i = 0; i < len; ++i) {
        uint16_t c = ch[i];
        if (c >= 'A' && c <= 'Z') c = (uint16_t)(c + ('a' - 'A'));
        ascii[i] = (c < 128u) ? (char)c : '?';
    }
    ascii[len] = '\0';
    return (strstr(ascii, "russian") != NULL ||
            strcmp(ascii, "ru") == 0 ||
            strncmp(ascii, "ru-", 3) == 0 ||
            strncmp(ascii, "ru_", 3) == 0 ||
            strstr(ascii, "(ru)") != NULL ||
            strstr(ascii, "(ru-") != NULL);
}

static bool use_russian_ui(void) {
    if (g_mi_get_sel_locale && g_mi_get_locale_name) {
        bool ok = false;
        Il2CppObject *loc = s2cp_il2cpp_invoke_safe(g_mi_get_sel_locale, NULL, NULL, &ok);
        if (ok && loc && s2cp_is_readable_ptr(loc, 16u)) {
            Il2CppString *lname = (Il2CppString *)s2cp_il2cpp_invoke_safe(
                g_mi_get_locale_name, loc, NULL, &ok);
            if (ok && lname) {
                bool ru = il2cpp_string_is_russian_locale(lname);
                if (!g_locale_logged) {
                    char loc_utf8[128];
                    loc_utf8[0] = '\0';
                    if (g_il2cpp.string_chars && g_il2cpp.string_length) {
                        int32_t llen = g_il2cpp.string_length(lname);
                        const uint16_t *lch = g_il2cpp.string_chars(lname);
                        if (lch && llen > 0) {
                            int n = WideCharToMultiByte(CP_UTF8, 0, (LPCWCH)lch, llen,
                                                        loc_utf8, (int)sizeof(loc_utf8) - 1,
                                                        NULL, NULL);
                            if (n > 0) {
                                loc_utf8[n] = '\0';
                            }
                        }
                    }
                    if (loc_utf8[0] == '\0') {
                        snprintf(loc_utf8, sizeof(loc_utf8), "%s", ru ? "ru" : "en");
                    }
                    g_locale_logged = true;
                    s2cp_log(1, "Detected UI locale: \"%s\" (ru=%d)", loc_utf8, ru ? 1 : 0);
                }
                return ru;
            }
        }
    }
    if (g_mi_app_sys_lang) {
        bool ok = false;
        Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_app_sys_lang, NULL, NULL, &ok);
        if (ok && res && g_il2cpp.object_unbox) {
            int32_t lang = *(int32_t *)g_il2cpp.object_unbox(res);
            /* UnityEngine.SystemLanguage.Russian == 30 */
            return (lang == 30);
        }
    }
    return ((GetUserDefaultUILanguage() & 0x3FFu) == 0x19u);
}

/* ---------------- Player Enumeration, Active Modifiers, & Snapshot ---------------- */

static size_t collect_players(Il2CppObject *players_out[8]) {
    size_t n = 0u;
    Il2CppObject *em = g_entity_mgr;
    if (!em || !s2cp_is_readable_ptr(em, 32u)) return 0u;

    if (g_mi_get_players) {
        bool ok = false;
        Il2CppObject *list = s2cp_il2cpp_invoke_safe(g_mi_get_players, em, NULL, &ok);
        if (ok && list && s2cp_is_readable_ptr(list, 32u)) {
            ensure_list_offsets(list);
            if (g_off_list_items >= 0 && g_off_list_size >= 0) {
                int32_t cnt = read_i32_at(list, g_off_list_size);
                Il2CppArray *arr = (Il2CppArray *)read_ptr_at(list, g_off_list_items);
                if (arr && cnt > 0) {
                    uint32_t cap = 0u;
                    Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
                    if (elems) {
                        uint32_t limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
                        for (uint32_t i = 0u; i < limit && n < 8u; ++i) {
                            if (elems[i] && s2cp_is_readable_ptr(elems[i], 32u)) {
                                players_out[n++] = elems[i];
                            }
                        }
                    }
                }
            }
        }
    }

    if (n == 0u && g_mi_get_local_player) {
        bool ok = false;
        Il2CppObject *lp = s2cp_il2cpp_invoke_safe(g_mi_get_local_player, em, NULL, &ok);
        if (ok && lp && s2cp_is_readable_ptr(lp, 32u)) {
            players_out[n++] = lp;
        }
    }
    return n;
}

static bool read_depot_resource_subid(Il2CppObject *res_id_obj,
                                      int64_t want_creator,
                                      int32_t want_depot,
                                      int32_t *out_subid) {
    if (!res_id_obj || !out_subid || !s2cp_is_readable_ptr(res_id_obj, 24u)) return false;
    if (g_off_dresid_depotid < 0 || g_off_dresid_idindepot < 0 ||
        g_off_depotid_creator < 0 || g_off_depotid_id < 0) {
        return false;
    }

    const uint8_t *depot_ptr = (const uint8_t *)res_id_obj + g_off_dresid_depotid;
    int32_t cr_rel = g_off_depotid_creator - (int32_t)g_il2cpp.object_header_size;
    int32_t id_rel = g_off_depotid_id      - (int32_t)g_il2cpp.object_header_size;
    if (cr_rel < 0 || id_rel < 0) return false;

    if (!s2cp_is_readable_ptr(depot_ptr + cr_rel, sizeof(int64_t)) ||
        !s2cp_is_readable_ptr(depot_ptr + id_rel, sizeof(int32_t))) {
        return false;
    }
    int64_t creator  = *(const int64_t *)(depot_ptr + cr_rel);
    int32_t depot_id = *(const int32_t *)(depot_ptr + id_rel);
    if (creator != want_creator || depot_id != want_depot) {
        return false;
    }
    *out_subid = read_i32_at(res_id_obj, g_off_dresid_idindepot);
    return true;
}

static uint64_t refresh_active_mod_mask(void) {
    uint64_t mask    = 0ULL;
    uint64_t mask_hi = 0ULL;
    Il2CppObject *gm = g_active_gamemode;
    if (!gm || !s2cp_is_readable_ptr(gm, 64u) ||
        g_off_gm_campaign < 0 || g_off_camp_diff_mods < 0) {
        g_active_mod_mask    = 0ULL;
        g_active_mod_mask_hi = 0ULL;
        return 0ULL;
    }
    Il2CppObject *camp = read_ptr_at(gm, g_off_gm_campaign);
    if (!camp || !s2cp_is_readable_ptr(camp, 32u)) {
        g_active_mod_mask    = 0ULL;
        g_active_mod_mask_hi = 0ULL;
        return 0ULL;
    }

    Il2CppObject *mods = read_ptr_at(camp, g_off_camp_diff_mods);
    if (!mods || !s2cp_is_readable_ptr(mods, 32u)) {
        g_active_mod_mask    = 0ULL;
        g_active_mod_mask_hi = 0ULL;
        return 0ULL;
    }

    Il2CppObject **elems = NULL;
    uint32_t limit = 0u;
    Il2CppClass *mcls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(mods) : NULL;
    const char *mcname = (mcls && g_il2cpp.class_get_name) ? g_il2cpp.class_get_name(mcls) : NULL;
    if (mcname && strstr(mcname, "[]") != NULL) {
        elems = (Il2CppObject **)s2cp_il2cpp_get_array_data((Il2CppArray *)mods, &limit);
    } else {
        ensure_list_offsets(mods);
        if (g_off_list_items < 0 || g_off_list_size < 0) {
            g_active_mod_mask    = 0ULL;
            g_active_mod_mask_hi = 0ULL;
            return 0ULL;
        }
        int32_t cnt = read_i32_at(mods, g_off_list_size);
        Il2CppArray *arr = (Il2CppArray *)read_ptr_at(mods, g_off_list_items);
        if (!arr || cnt <= 0) {
            g_active_mod_mask    = 0ULL;
            g_active_mod_mask_hi = 0ULL;
            return 0ULL;
        }
        uint32_t cap = 0u;
        elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
        limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
    }
    if (!elems || limit == 0u) {
        g_active_mod_mask    = 0ULL;
        g_active_mod_mask_hi = 0ULL;
        return 0ULL;
    }

    for (uint32_t i = 0u; i < limit; ++i) {
        Il2CppObject *item = elems[i];
        if (!item || !s2cp_is_readable_ptr(item, 24u)) continue;

        Il2CppClass *icls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(item) : NULL;
        Il2CppObject *res_id_obj = item;
        if (icls != g_cls_depot_res_id) {
            if (g_off_diffcfg_resid >= 0) {
                res_id_obj = read_ptr_at(item, g_off_diffcfg_resid);
            } else {
                res_id_obj = NULL;
            }
        }
        int32_t sub_id = 0;
        if (read_depot_resource_subid(res_id_obj, 777001LL, 1001, &sub_id)) {
            if (sub_id >= S2CP_MOD_SUBID_BASE && sub_id <= S2CP_MOD_SUBID_MAX) {
                mask |= S2CP_MOD_BIT(sub_id);
            } else if (sub_id >= S2CP_MOD_HI_SUBID_BASE && sub_id <= S2CP_MOD_HI_SUBID_MAX) {
                mask_hi |= S2CP_MOD_HI_BIT(sub_id);
            }
        }
    }

    g_active_mod_mask    = mask;
    g_active_mod_mask_hi = mask_hi;
    if (mask != g_last_logged_mod_mask || mask_hi != g_last_logged_mod_mask_hi) {
        g_last_logged_mod_mask    = mask;
        g_last_logged_mod_mask_hi = mask_hi;
        s2cp_log(1, "Active Depot 777001_1001 modifier mask updated: lo=0x%016llX hi=0x%016llX (chaos=%d)",
                 (unsigned long long)mask,
                 (unsigned long long)mask_hi,
                 (mask & S2CP_MOD_BIT_CHAOS_PROTOCOL) ? 1 : 0);
    }
    return mask;
}

static bool is_chaos_protocol_active(void) {
    return (refresh_active_mod_mask() & S2CP_MOD_BIT_CHAOS_PROTOCOL) != 0ULL;
}

uint64_t s2cp_gameplay_get_active_mod_mask(void) {
    return g_active_mod_mask;
}

static float get_stats_health_pct(Il2CppObject *stats) {
    if (!stats || !s2cp_is_readable_ptr(stats, 32u)) return 1.0f;
    if (g_mi_stats_get_pct && g_il2cpp.object_unbox) {
        bool ok = false;
        Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_stats_get_pct, stats, NULL, &ok);
        if (ok && res) {
            float pct = *(float *)g_il2cpp.object_unbox(res);
            if (isfinite(pct)) return pct;
        }
    }
    return 1.0f;
}

static uint32_t count_recent_kills_10s(uint64_t now_ms) {
    uint32_t c = 0u;
    for (size_t i = 0u; i < g_kill_ts_count; ++i) {
        if (now_ms >= g_kill_timestamps[i] && (now_ms - g_kill_timestamps[i]) <= 10000ULL) {
            ++c;
        }
    }
    return c;
}

static bool invoke_bool0(const MethodInfo *mi, Il2CppObject *obj, bool default_val) {
    if (!mi || !obj || !s2cp_is_readable_ptr(obj, 16u) || !g_il2cpp.object_unbox) {
        return default_val;
    }
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (ok && res && s2cp_is_readable_ptr(res, g_il2cpp.object_header_size + 1u)) {
        return (*(const uint8_t *)g_il2cpp.object_unbox(res)) != 0u;
    }
    return default_val;
}

static int32_t invoke_i32_0(const MethodInfo *mi, Il2CppObject *obj, int32_t default_val) {
    if (!mi || !obj || !s2cp_is_readable_ptr(obj, 16u) || !g_il2cpp.object_unbox) {
        return default_val;
    }
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (ok && res && s2cp_is_readable_ptr(res, g_il2cpp.object_header_size + sizeof(int32_t))) {
        return *(const int32_t *)g_il2cpp.object_unbox(res);
    }
    return default_val;
}

static bool is_class_or_subclass(Il2CppClass *cls, Il2CppClass *base) {
    if (!cls || !base) return false;
    if (cls == base) return true;
    if (!g_il2cpp.class_get_parent) return false;
    for (int depth = 0; depth < 16 && cls; ++depth) {
        if (cls == base) return true;
        cls = g_il2cpp.class_get_parent(cls);
    }
    return false;
}

static bool is_entity_living_hostile(Il2CppObject *ent,
                                     Il2CppObject *ml_team,
                                     Il2CppObject *player_team,
                                     bool from_boss_list,
                                     bool *out_is_boss) {
    if (!ent || !s2cp_is_readable_ptr(ent, 64u)) return false;
    if (!read_bool_at(ent, g_off_ent_is_active)) return false;
    if (read_bool_at(ent, g_off_ent_marked_destroy)) return false;
    if (read_bool_at(ent, g_off_ent_is_player)) return false;
    if (g_off_ent_is_shop >= 0 && read_bool_at(ent, g_off_ent_is_shop)) return false;
    if (g_off_ent_is_chest >= 0 && read_bool_at(ent, g_off_ent_is_chest)) return false;
    if (g_off_ent_is_pickup >= 0 && read_bool_at(ent, g_off_ent_is_pickup)) return false;
    if (g_mi_ent_is_trap && invoke_bool0(g_mi_ent_is_trap, ent, false)) return false;

    bool is_boss = from_boss_list ||
                   (g_off_ent_is_boss >= 0 && read_bool_at(ent, g_off_ent_is_boss));
    if (out_is_boss) {
        *out_is_boss = is_boss;
    }

    Il2CppObject *stats = read_ptr_at(ent, g_off_ent_stats);
    if (!stats || !s2cp_is_readable_ptr(stats, 32u)) return false;

    if (is_boss) {
        /* Invulnerable boss phases still count as active living hostiles. */
        return (get_stats_health_pct(stats) > 0.01f);
    }

    Il2CppObject *ctrl = read_ptr_at(ent, g_off_ent_controller);
    if (!ctrl || !s2cp_is_readable_ptr(ctrl, 16u)) return false;

    Il2CppObject *team = read_ptr_at(ent, g_off_ent_team);
    if (!team || !s2cp_is_readable_ptr(team, 16u)) return false;
    if (ml_team) {
        if (team != ml_team) return false;
    } else if (player_team) {
        if (team == player_team) return false;
    } else {
        return false;
    }

    if (g_off_stats_perm_invuln >= 0 && read_bool_at(stats, g_off_stats_perm_invuln)) {
        return false;
    }
    return (get_stats_health_pct(stats) > 0.01f);
}

static int32_t count_living_hostile_enemies(Il2CppObject *players[8], size_t pcount) {
    Il2CppObject *em = g_entity_mgr;
    if (!em || !s2cp_is_readable_ptr(em, 32u) ||
        !g_mi_get_entities || !g_mi_stats_get_pct ||
        g_off_ent_stats < 0 || g_off_ent_is_active < 0 ||
        g_off_ent_is_player < 0 || g_off_ent_marked_destroy < 0 ||
        g_off_ent_controller < 0 || g_off_ent_team < 0) {
        return -1;
    }

    Il2CppObject *ml_team = NULL;
    Il2CppObject *gm = g_active_gamemode;
    if (gm && s2cp_is_readable_ptr(gm, 64u) && g_mi_gm_get_team_mgr && g_mi_tm_get_ml_team) {
        bool tm_ok = false;
        Il2CppObject *tm = s2cp_il2cpp_invoke_safe(g_mi_gm_get_team_mgr, gm, NULL, &tm_ok);
        if (tm_ok && tm && s2cp_is_readable_ptr(tm, 24u)) {
            Il2CppClass *tm_cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(tm) : NULL;
            if (!g_cls_s2_team_mgr || !tm_cls || is_class_or_subclass(tm_cls, g_cls_s2_team_mgr)) {
                bool ml_ok = false;
                Il2CppObject *t = s2cp_il2cpp_invoke_safe(g_mi_tm_get_ml_team, tm, NULL, &ml_ok);
                if (ml_ok && t && s2cp_is_readable_ptr(t, 16u)) {
                    ml_team = t;
                }
            }
        }
    }

    Il2CppObject *player_team = (pcount > 0u) ? read_ptr_at(players[0], g_off_ent_team) : NULL;
    if (player_team && !s2cp_is_readable_ptr(player_team, 16u)) {
        player_team = NULL;
    }
    if (!ml_team && !player_team) {
        return -1;
    }

    bool ok = false;
    Il2CppObject *ent_list = s2cp_il2cpp_invoke_safe(g_mi_get_entities, em, NULL, &ok);
    if (!ok || !ent_list || !s2cp_is_readable_ptr(ent_list, 32u)) {
        return -1;
    }
    ensure_list_offsets(ent_list);
    if (g_off_list_items < 0 || g_off_list_size < 0) {
        return -1;
    }

    int32_t count = 0;
    Il2CppObject *counted_bosses[64];
    size_t counted_boss_n = 0u;

    int32_t cnt = read_i32_at(ent_list, g_off_list_size);
    Il2CppArray *arr = (Il2CppArray *)read_ptr_at(ent_list, g_off_list_items);
    if (arr && cnt > 0) {
        uint32_t cap = 0u;
        Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
        if (elems) {
            uint32_t limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
            for (uint32_t i = 0u; i < limit; ++i) {
                bool is_boss = false;
                if (is_entity_living_hostile(elems[i], ml_team, player_team, false, &is_boss)) {
                    ++count;
                    if (is_boss && counted_boss_n < 64u) {
                        counted_bosses[counted_boss_n++] = elems[i];
                    }
                }
            }
        }
    }

    if (g_mi_get_bosses) {
        bool bok = false;
        Il2CppObject *boss_list = s2cp_il2cpp_invoke_safe(g_mi_get_bosses, em, NULL, &bok);
        if (bok && boss_list && s2cp_is_readable_ptr(boss_list, 32u)) {
            int32_t bcnt = read_i32_at(boss_list, g_off_list_size);
            Il2CppArray *barr = (Il2CppArray *)read_ptr_at(boss_list, g_off_list_items);
            if (barr && bcnt > 0) {
                uint32_t bcap = 0u;
                Il2CppObject **belems = (Il2CppObject **)s2cp_il2cpp_get_array_data(barr, &bcap);
                if (belems) {
                    uint32_t blimit = ((uint32_t)bcnt < bcap) ? (uint32_t)bcnt : bcap;
                    for (uint32_t i = 0u; i < blimit; ++i) {
                        Il2CppObject *b = belems[i];
                        bool already_counted = false;
                        for (size_t k = 0u; k < counted_boss_n; ++k) {
                            if (counted_bosses[k] == b) {
                                already_counted = true;
                                break;
                            }
                        }
                        if (!already_counted &&
                            is_entity_living_hostile(b, ml_team, player_team, true, NULL)) {
                            ++count;
                            if (counted_boss_n < 64u) {
                                counted_bosses[counted_boss_n++] = b;
                            }
                        }
                    }
                }
            }
        }
    }

    return count;
}

static void build_snapshot(s2cp_game_snapshot_t *snap, float dt_sec, uint64_t now_ms) {
    memset(snap, 0, sizeof(*snap));
    snap->tick                     = g_sim_tick;
    snap->kill_count_total         = g_kill_count_total;
    snap->kills_in_last_10s        = count_recent_kills_10s(now_ms);
    snap->boss_just_killed         = g_boss_just_killed;
    snap->chaos_protocol_active    = is_chaos_protocol_active();
    snap->min_player_health_pct    = 1.0f;
    snap->coop_min_ally_distance_m = 999.0f;
    snap->event_cadence_scale      = g_cfg.chaos_scale;

    if (g_overheat_latch_sec > 0.0f || g_player_overheating) {
        snap->any_player_overheating    = true;
        snap->overheat_target_entity_id = g_overheat_entity_id;
        if (g_director.global_cooldown_remaining <= 0.0f) {
            float step_dt = (isfinite(dt_sec) && dt_sec > 0.0f) ? dt_sec : 0.0f;
            g_overheat_latch_sec -= step_dt;
            if (g_overheat_latch_sec <= 0.0f) {
                g_overheat_latch_sec = 0.0f;
                g_player_overheating = false;
                g_overheat_entity_id = 0u;
            }
        }
    } else {
        snap->any_player_overheating    = false;
        snap->overheat_target_entity_id = 0u;
    }

    g_boss_just_killed = false;

    if (g_terror_mgr && g_mi_terror_get_lvl && s2cp_is_readable_ptr(g_terror_mgr, 32u)) {
        bool ok = false;
        Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_terror_get_lvl, g_terror_mgr, NULL, &ok);
        if (ok && res && g_il2cpp.object_unbox) {
            int32_t *lvl = (int32_t *)g_il2cpp.object_unbox(res);
            if (lvl && *lvl >= 0) {
                snap->terror_level = (uint32_t)(*lvl);
            }
        }
    }

    Il2CppObject *players[8];
    size_t pcount = collect_players(players);
    snap->player_count = (uint16_t)pcount;
    if (pcount > 0u) {
        g_last_player_count = (uint16_t)pcount;
    }

    s2cp_vec3_t positions[8];
    bool has_pos[8];
    bool is_living[8];
    memset(has_pos, 0, sizeof(has_pos));
    memset(is_living, 0, sizeof(is_living));

    float lowest_living_hp_pct = 2.0f;
    uint32_t lowest_living_entity_id = 0u;
    uint32_t fallback_entity_id = 0u;
    bool has_living = false;

    for (size_t i = 0u; i < pcount; ++i) {
        Il2CppObject *p = players[i];
        uint32_t eid = (uint32_t)read_i32_at(p, g_off_ent_id);
        if (i == 0u) {
            fallback_entity_id = eid;
        }
        has_pos[i] = read_vec3_at(p, g_off_ent_pos, &positions[i]);

        Il2CppObject *stats = read_ptr_at(p, g_off_ent_stats);
        float pct = get_stats_health_pct(stats);
        if (pct <= 0.01f) {
            snap->any_player_downed = true;
            is_living[i] = false;
        } else {
            is_living[i] = true;
            if (eid != 0u && snap->living_player_count < S2CP_MAX_LIVING_PLAYERS) {
                /* Keep living_player_entity_ids sorted ascending for deterministic HOST_RANDOM_LIVING. */
                uint8_t j = snap->living_player_count;
                while (j > 0u && snap->living_player_entity_ids[j - 1u] > eid) {
                    snap->living_player_entity_ids[j] = snap->living_player_entity_ids[j - 1u];
                    --j;
                }
                snap->living_player_entity_ids[j] = eid;
                snap->living_player_count++;
            }
            if (pct < lowest_living_hp_pct) {
                has_living              = true;
                lowest_living_hp_pct    = pct;
                lowest_living_entity_id = eid;
            }
        }
        if (pct < snap->min_player_health_pct) {
            snap->min_player_health_pct = pct;
        }
    }

    /* Point primary_target_entity_id to the lowest-HP living player (fallback to players[0] if all downed). */
    snap->primary_target_entity_id = has_living ? lowest_living_entity_id : fallback_entity_id;

    if (pcount >= 2u) {
        float best_dist = 9999.0f;
        for (size_t i = 0u; i < pcount; ++i) {
            if (!has_pos[i] || !is_living[i]) continue;
            for (size_t j = i + 1u; j < pcount; ++j) {
                if (!has_pos[j] || !is_living[j]) continue;
                float dx = positions[i].x - positions[j].x;
                float dy = positions[i].y - positions[j].y;
                float dz = positions[i].z - positions[j].z;
                float d  = sqrtf(dx * dx + dy * dy + dz * dz);
                if (isfinite(d) && d < best_dist) {
                    best_dist = d;
                }
            }
        }
        snap->coop_min_ally_distance_m = best_dist;
    }

    /* Floor-cleared & GameMode/Campaign gating */
    float step_dt = (isfinite(dt_sec) && dt_sec > 0.0f) ? dt_sec : 0.0f;
    Il2CppObject *gm = g_active_gamemode;

    if (g_hk_gm_update.installed && (!gm || !s2cp_is_readable_ptr(gm, 64u))) {
        snap->suspend_triggers = true;
    } else {
        int32_t gm_state = 3; /* Default Running if optional symbol missing */
        bool is_main_menu = false;
        bool is_tutorial  = false;
        bool is_ended     = false;

        if (gm && s2cp_is_readable_ptr(gm, 64u)) {
            if (g_mi_gm_get_state) {
                gm_state = invoke_i32_0(g_mi_gm_get_state, gm, 3);
            }
            if (g_off_gm_campaign >= 0) {
                Il2CppObject *camp = read_ptr_at(gm, g_off_gm_campaign);
                if (camp && s2cp_is_readable_ptr(camp, 32u)) {
                    if (g_mi_camp_is_mainmenu) {
                        is_main_menu = invoke_bool0(g_mi_camp_is_mainmenu, camp, false);
                    }
                    if (g_mi_camp_is_tutorial) {
                        is_tutorial = invoke_bool0(g_mi_camp_is_tutorial, camp, false);
                    }
                    if (g_mi_camp_is_ended) {
                        is_ended = invoke_bool0(g_mi_camp_is_ended, camp, false);
                    }
                }
            }
        }

        if (is_main_menu || is_tutorial || gm_state < 3) {
            snap->suspend_triggers = true;
        } else if (g_teleporter_triggered || gm_state >= 4 || is_ended) {
            g_floor_cleared = true;
            if (!g_floor_cleared_logged) {
                g_floor_cleared_logged = true;
                s2cp_log(1, "Floor/run ended (teleporter=%d, gm_state=%d, is_ended=%d); EventDirector suspended until next level",
                         g_teleporter_triggered ? 1 : 0, (int)gm_state, is_ended ? 1 : 0);
            }
        } else if (!g_floor_cleared) {
            if (g_recent_spawn_grace_sec > 0.0f) {
                g_recent_spawn_grace_sec -= step_dt;
                if (g_recent_spawn_grace_sec < 0.0f) g_recent_spawn_grace_sec = 0.0f;
            }

            g_hostile_scan_accum_sec += step_dt;
            if (g_hostile_scan_accum_sec >= 0.25f) {
                float scan_dt = g_hostile_scan_accum_sec;
                g_hostile_scan_accum_sec = 0.0f;

                int32_t living_hostiles = count_living_hostile_enemies(players, pcount);
                g_last_living_hostiles = living_hostiles;

                if (living_hostiles > 0) {
                    g_saw_hostile_enemy = true;
                    g_zero_hostiles_accum_sec = 0.0f;
                } else if (living_hostiles == 0 && g_saw_hostile_enemy) {
                    if (g_multistage_wave_active && g_recent_spawn_grace_sec <= 0.0f) {
                        /* Hold off floor_cleared between Wave 1 and Wave 2 of wave 423 (id=15). */
                        g_recent_spawn_grace_sec = 8.0f;
                        g_multistage_wave_active = false;
                    } else if (!g_multistage_wave_active && g_recent_spawn_grace_sec <= 0.0f) {
                        g_zero_hostiles_accum_sec += scan_dt;
                        if (g_zero_hostiles_accum_sec >= 2.0f) {
                            g_floor_cleared        = true;
                            g_overheat_latch_sec   = 0.0f;
                            g_player_overheating   = false;
                            g_overheat_entity_id   = 0u;
                            if (!g_floor_cleared_logged) {
                                g_floor_cleared_logged = true;
                                s2cp_log(1, "Floor cleared detected; EventDirector suspended until next level");
                            }
                        }
                    }
                }
            }

            if (!g_floor_cleared && g_last_living_hostiles == 0 && g_saw_hostile_enemy) {
                snap->suspend_triggers = true;
            }
        }
    }

    snap->floor_cleared = g_floor_cleared;
}

/* ---------------- Real Native Event Execution via Depot 777001_1001 + Game APIs ---------------- */

static bool apply_depot_action_to_entity(uint32_t sub_id, Il2CppObject *target_entity) {
    if (sub_id == 0u || !target_entity || !g_cls_depot_res_id ||
        !g_mi_depot_ctor3 || !g_mi_act_inst || !g_mi_act_add || !g_il2cpp.object_new) {
        return false;
    }

    bool ok = false;
    Il2CppObject *act_mgr = s2cp_il2cpp_invoke_safe(g_mi_act_inst, NULL, NULL, &ok);
    if (!ok || !act_mgr) return false;

    Il2CppObject *depot_res = g_il2cpp.object_new(g_cls_depot_res_id);
    if (!depot_res) return false;

    /* Verified signature: DepotResourceID..ctor(Int64 depotCreator, Int32 depotId, Int32 resourceID) */
    int64_t creator  = 777001LL;
    int32_t depot_id = 1001;
    int32_t res_id   = (int32_t)sub_id;
    void *ctor_args[3] = { &creator, &depot_id, &res_id };
    (void)s2cp_il2cpp_invoke_safe(g_mi_depot_ctor3, depot_res, ctor_args, &ok);
    if (!ok) return false;

    struct { uint8_t has_val; uint8_t pad[3]; float val; }   null_f32 = { 0, {0,0,0}, 0.0f };
    struct { uint8_t has_val; uint8_t pad[3]; int32_t val; } null_i32 = { 0, {0,0,0}, 0 };

    void    *out_action   = NULL;
    int32_t  in_id        = -1;
    uint8_t  show_popup   = 0u;
    uint8_t  is_local     = 1u;
    uint8_t  create_inact = 0u;

    void *add_args[14] = {
        depot_res,          /* [0] DepotResourceID */
        target_entity,      /* [1] GameEntity */
        &out_action,        /* [2] out Action */
        &in_id,             /* [3] int in_id */
        &show_popup,        /* [4] bool in_showPickupPopupAndFeedback */
        &is_local,          /* [5] bool in_isLocal */
        &create_inact,      /* [6] bool in_createInactive */
        NULL,               /* [7] ActionCreator */
        &null_f32,          /* [8] float? startingPower */
        NULL,               /* [9] List<DepotResourceID> mergedActionConfigsIDs */
        &null_f32,          /* [10] float? currentCooldownLapsedTime */
        &null_f32,          /* [11] float? thisCooldownLoopTotalTime */
        &null_i32,          /* [12] int? stacks */
        &null_i32           /* [13] int? charges */
    };

    (void)s2cp_il2cpp_invoke_safe(g_mi_act_add, act_mgr, add_args, &ok);
    return ok;
}

static void enqueue_hud_banner(const s2cp_event_info_t *info) {
    if (!info || !g_sys_msg_mgr || !g_mi_sysmsg_add ||
        !s2cp_is_readable_ptr(g_sys_msg_mgr, 64u)) {
        return;
    }

    bool ru = use_russian_ui();
    const char *title = ru ? info->title_ru : info->title_en;
    const char *desc  = ru ? info->desc_ru  : info->desc_en;

    EnterCriticalSection(&g_gp_cs);
    if (g_banner_count < S2CP_BANNER_QUEUE_CAP) {
        size_t slot = (g_banner_head + g_banner_count) % S2CP_BANNER_QUEUE_CAP;
        snprintf(g_banner_queue[slot].title, sizeof(g_banner_queue[slot].title), "%s", title ? title : "");
        snprintf(g_banner_queue[slot].desc,  sizeof(g_banner_queue[slot].desc),  "%s", desc  ? desc  : "");
        g_banner_queue[slot].is_ru = ru;
        ++g_banner_count;
    }
    LeaveCriticalSection(&g_gp_cs);

    /* SystemMessageType.OtherPlayerDisconnected == 1 is guaranteed in _messageTypeConfigs;
     * hk_sysmsg_next overrides HeadlineLoca and DescriptionLoca with our event text. */
    int32_t msg_type = 1;
    void *args[1] = { &msg_type };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(g_mi_sysmsg_add, g_sys_msg_mgr, args, &ok);
}

static bool apply_action_by_policy(uint32_t sub_id,
                                   s2cp_target_policy_t policy,
                                   bool chaos_second_target,
                                   Il2CppObject *primary,
                                   Il2CppObject *players[8],
                                   size_t pcount) {
    if (sub_id == 0u) {
        return false;
    }
    bool applied = false;

    if (policy == S2CP_TARGET_ALL_PLAYERS) {
        if (pcount > 0u) {
            for (size_t i = 0u; i < pcount; ++i) {
                if (apply_depot_action_to_entity(sub_id, players[i])) {
                    applied = true;
                }
            }
        } else if (primary) {
            applied = apply_depot_action_to_entity(sub_id, primary);
        }
        return applied;
    }

    if (policy == S2CP_TARGET_LIVING_PLAYERS) {
        bool has_living_player = false;
        for (size_t i = 0u; i < pcount; ++i) {
            Il2CppObject *st = read_ptr_at(players[i], g_off_ent_stats);
            if (get_stats_health_pct(st) > 0.01f) {
                has_living_player = true;
                if (apply_depot_action_to_entity(sub_id, players[i])) {
                    applied = true;
                }
            }
        }
        if (!has_living_player && primary) {
            applied = apply_depot_action_to_entity(sub_id, primary);
        }
        return applied;
    }

    /* Targeted policy: PRIMARY_LOWEST_HP, OVERHEAT_PLAYER, HOST_RANDOM_LIVING, ENTITY_ONLY */
    if (!primary) {
        return false;
    }
    applied = apply_depot_action_to_entity(sub_id, primary);

    if (chaos_second_target && pcount >= 2u) {
        uint32_t primary_eid = (uint32_t)read_i32_at(primary, g_off_ent_id);
        for (size_t i = 0u; i < pcount; ++i) {
            uint32_t peid = (uint32_t)read_i32_at(players[i], g_off_ent_id);
            if (players[i] == primary || (primary_eid != 0u && peid == primary_eid)) {
                continue;
            }
            Il2CppObject *st = read_ptr_at(players[i], g_off_ent_stats);
            if (get_stats_health_pct(st) > 0.01f) {
                if (apply_depot_action_to_entity(sub_id, players[i])) {
                    applied = true;
                }
                break;
            }
        }
    }
    return applied;
}

static void execute_native_event(const s2cp_triggered_event_t *evt,
                                 bool is_multiplayer,
                                 bool is_host) {
    if (!evt || evt->event_id <= EVT_NONE) {
        return;
    }

    const s2cp_event_info_t *info = evt->info ? evt->info : s2cp_event_get_info(evt->event_id);
    if (!info) {
        return;
    }

    s2cp_event_exec_plan_t plan;
    if (!s2cp_event_plan_execution(evt, is_multiplayer, is_host, &plan)) {
        return;
    }

    Il2CppObject *players[8];
    size_t pcount = collect_players(players);

    /* Resolve target strictly by wire/host target_entity_id when provided. */
    Il2CppObject *primary = (pcount > 0u) ? players[0] : NULL;
    if (evt->target_entity_id != 0u && g_entity_mgr && g_mi_get_entity_by_id) {
        int32_t eid = (int32_t)evt->target_entity_id;
        void *args[1] = { &eid };
        bool ok = false;
        Il2CppObject *found = s2cp_il2cpp_invoke_safe(g_mi_get_entity_by_id, g_entity_mgr, args, &ok);
        if (ok && found && s2cp_is_readable_ptr(found, 32u)) {
            primary = found;
        }
    }

    bool primary_applied = false;
    bool local_applied   = false;

    if (plan.primary_action_subid != 0u) {
        primary_applied = apply_action_by_policy(
            plan.primary_action_subid,
            plan.primary_target_policy,
            plan.apply_chaos_second_target,
            primary,
            players,
            pcount);
    }

    if (plan.local_action_subid != 0u) {
        local_applied = apply_action_by_policy(
            plan.local_action_subid,
            plan.local_target_policy,
            false,
            primary,
            players,
            pcount);
    }

    if (plan.show_hud_banner) {
        enqueue_hud_banner(info);
    }

    s2cp_log(1, "Event Executed: %s (id=%u, scope=%s, host=%d, primary=777001_1001_%u[%d], local=777001_1001_%u[%d], target=%u, seq=%u, title=\"%s\")",
             info->code_name ? info->code_name : "?",
             (unsigned)evt->event_id,
             (info->exec_scope == S2CP_EXEC_HOST_ONLY_WORLD_SPAWN) ? "HOST_SPAWN" : "ALL_PEERS",
             (!is_multiplayer || is_host) ? 1 : 0,
             (unsigned)plan.primary_action_subid,
             primary_applied ? 1 : 0,
             (unsigned)plan.local_action_subid,
             local_applied ? 1 : 0,
             (unsigned)evt->target_entity_id,
             (unsigned)evt->event_seq,
             info->title_en ? info->title_en : "?");
}

/* ---------------- Gameplay Hooks ---------------- */

static void hk_set_seed(Il2CppObject *self, int32_t seed, const MethodInfo *mi) {
    if (orig_set_seed) orig_set_seed(self, seed, mi);

    EnterCriticalSection(&g_gp_cs);
    g_level_seed           = (uint32_t)seed;
    g_sim_tick             = 0u;
    g_kill_count_total     = 0u;
    g_kill_ts_head         = 0u;
    g_kill_ts_count        = 0u;
    g_boss_just_killed     = false;
    g_player_overheating   = false;
    g_overheat_latch_sec   = 0.0f;
    g_overheat_entity_id   = 0u;
    g_last_event_seq       = 0u;
    g_pending_remote_count = 0u;
    g_banner_head            = 0u;
    g_banner_count           = 0u;
    g_active_banner_active    = false;
    g_active_banner_until_ms  = 0ULL;
    g_active_banner_hl        = NULL;
    g_active_banner_ds        = NULL;
    g_banner_handlers_cleared = false;
    g_floor_cleared             = false;
    g_floor_cleared_logged      = false;
    g_saw_hostile_enemy         = false;
    g_zero_hostiles_accum_sec   = 0.0f;
    g_recent_spawn_grace_sec    = 0.0f;
    g_multistage_wave_active    = false;
    g_teleporter_triggered      = false;
    g_hostile_scan_accum_sec    = 0.0f;
    g_last_living_hostiles      = -1;
    g_active_gamemode           = NULL;
    s2cp_event_director_init(&g_director, g_level_seed, g_cfg.enable_event_director);
    LeaveCriticalSection(&g_gp_cs);

    s2cp_log(1, "EventDirector initialized for level seed=%u (enabled=%d, chaosScale=%.2f)",
             (unsigned)g_level_seed, g_cfg.enable_event_director ? 1 : 0, g_cfg.chaos_scale);
    (void)use_russian_ui();
}

static void hk_teleporter_triggered(Il2CppObject *self, Il2CppObject *entity, const MethodInfo *mi) {
    if (orig_teleporter_triggered) orig_teleporter_triggered(self, entity, mi);
    EnterCriticalSection(&g_gp_cs);
    g_teleporter_triggered = true;
    g_floor_cleared = true;
    bool need_log = !g_floor_cleared_logged;
    g_floor_cleared_logged = true;
    LeaveCriticalSection(&g_gp_cs);
    if (need_log) {
        s2cp_log(1, "LevelEndTeleporter triggered; EventDirector suspended until next level");
    }
}

static void hk_gm_update(Il2CppObject *self, float dt, const MethodInfo *mi) {
    g_active_gamemode = self;
    if (orig_gm_update) orig_gm_update(self, dt, mi);
}

static void hk_sim_update(Il2CppObject *self, float dt, const MethodInfo *mi) {
    if (orig_sim_update) orig_sim_update(self, dt, mi);

    if (!g_cfg.enable_event_director) {
        return;
    }

    ++g_sim_tick;
    uint64_t now_ms = s2cp_now_ms();

    /* Drain any remote host-broadcast events on client */
    s2cp_event_trigger_t remote_batch[S2CP_PENDING_REMOTE_CAP];
    size_t remote_n = 0u;
    EnterCriticalSection(&g_gp_cs);
    if (g_pending_remote_count > 0u) {
        remote_n = g_pending_remote_count;
        memcpy(remote_batch, g_pending_remote, remote_n * sizeof(s2cp_event_trigger_t));
        g_pending_remote_count = 0u;
    }
    LeaveCriticalSection(&g_gp_cs);

    for (size_t i = 0u; i < remote_n; ++i) {
        s2cp_triggered_event_t evt;
        EnterCriticalSection(&g_gp_cs);
        bool ok = s2cp_event_director_apply_remote(&g_director, &remote_batch[i], &evt);
        if (ok && evt.event_seq > g_last_event_seq) {
            g_last_event_seq = evt.event_seq;
        }
        LeaveCriticalSection(&g_gp_cs);
        if (ok) {
            execute_native_event(&evt, true, false);
        }
    }

    /* Host or Solo: evaluate deterministic EventDirector */
    bool is_mp   = s2cp_net_is_multiplayer();
    bool is_host = s2cp_net_is_host();
    if (!is_mp || is_host) {
        s2cp_game_snapshot_t snap;
        s2cp_triggered_event_t evt;
        bool fired = false;

        EnterCriticalSection(&g_gp_cs);
        build_snapshot(&snap, dt, now_ms);
        fired = s2cp_event_director_step(&g_director, dt, &snap, &evt);
        if (fired) {
            g_last_event_seq = evt.event_seq;
            if (evt.info && evt.info->trigger.require_overheat) {
                g_overheat_latch_sec = 0.0f;
                g_player_overheating = false;
                g_overheat_entity_id = 0u;
            }
            if (evt.info && evt.info->exec_scope == S2CP_EXEC_HOST_ONLY_WORLD_SPAWN) {
                if (g_recent_spawn_grace_sec < 6.0f) {
                    g_recent_spawn_grace_sec = 6.0f;
                }
            }
            if (evt.event_id == (s2cp_event_id_t)15) {
                g_multistage_wave_active = true;
            }
        }
        LeaveCriticalSection(&g_gp_cs);

        if (fired) {
            if (is_mp && is_host) {
                (void)s2cp_net_broadcast_event(&evt);
            }
            execute_native_event(&evt, is_mp, is_host);
        }

        /* Periodic N6 deterministic state checksum sync in co-op (every 5s) */
        if (is_mp && is_host && (now_ms - g_last_checksum_ms) >= 5000ULL) {
            g_last_checksum_ms = now_ms;
            uint64_t h = s2cp_compute_state_checksum(
                g_sim_tick, g_level_seed, snap.player_count, g_last_event_seq,
                ((uint64_t)g_kill_count_total << 32) ^ g_director.rng_state);
            s2cp_net_send_state_checksum(
                g_sim_tick, g_level_seed, snap.player_count, g_last_event_seq, h);
        }
    }
}

static void hk_roguelite_died(Il2CppObject *self, Il2CppObject *entity, const MethodInfo *mi) {
    if (orig_roguelite_died) orig_roguelite_died(self, entity, mi);
    if (!entity || !s2cp_is_readable_ptr(entity, 32u)) return;

    bool is_player = read_bool_at(entity, g_off_ent_is_player);
    bool is_boss   = read_bool_at(entity, g_off_ent_is_boss);
    if (!is_player) {
        EnterCriticalSection(&g_gp_cs);
        ++g_kill_count_total;
        g_kill_timestamps[g_kill_ts_head] = s2cp_now_ms();
        g_kill_ts_head = (g_kill_ts_head + 1u) % 64u;
        if (g_kill_ts_count < 64u) ++g_kill_ts_count;
        if (is_boss) g_boss_just_killed = true;
        LeaveCriticalSection(&g_gp_cs);
    }
}

static void hk_overheat(Il2CppObject *self, Il2CppObject *ranged_ctrl, const MethodInfo *mi) {
    if (orig_overheat) orig_overheat(self, ranged_ctrl, mi);
    if (!self || !s2cp_is_readable_ptr(self, 32u)) return;
    Il2CppObject *owner = read_ptr_at(self, g_off_winv_owner);
    if (owner && s2cp_is_readable_ptr(owner, 32u) && read_bool_at(owner, g_off_ent_is_player)) {
        uint32_t eid = (uint32_t)read_i32_at(owner, g_off_ent_id);
        EnterCriticalSection(&g_gp_cs);
        g_player_overheating = true;
        g_overheat_latch_sec = 8.0f;
        if (eid != 0u) {
            g_overheat_entity_id = eid;
        }
        LeaveCriticalSection(&g_gp_cs);
        s2cp_log(2, "Weapon overheat detected on player entity=%u (latch=8.0s)", (unsigned)eid);
    }
}

static void hk_entmgr_start(Il2CppObject *self, const MethodInfo *mi) {
    g_entity_mgr = self;
    if (orig_entmgr_start) orig_entmgr_start(self, mi);
}

static void hk_entmgr_destroy(Il2CppObject *self, const MethodInfo *mi) {
    if (g_entity_mgr == self) g_entity_mgr = NULL;
    g_active_gamemode = NULL;
    if (orig_entmgr_destroy) orig_entmgr_destroy(self, mi);
}

static void hk_sysmsg_start(Il2CppObject *self, const MethodInfo *mi) {
    g_sys_msg_mgr = self;
    if (orig_sysmsg_start) orig_sysmsg_start(self, mi);
    (void)use_russian_ui();
}

static void hk_loca_update_str(Il2CppObject *self, Il2CppString *value, const MethodInfo *mi) {
    Il2CppString *out_val = value;
    if (self && g_il2cpp.string_new) {
        bool override_hl = false;
        bool override_ds = false;
        char text_buf[256];
        text_buf[0] = '\0';

        EnterCriticalSection(&g_gp_cs);
        if (g_active_banner_active) {
            if (s2cp_now_ms() > g_active_banner_until_ms) {
                g_active_banner_active = false;
            } else if (self == g_active_banner_hl) {
                snprintf(text_buf, sizeof(text_buf), "%s", g_active_banner.title);
                override_hl = true;
            } else if (self == g_active_banner_ds) {
                snprintf(text_buf, sizeof(text_buf), "%s", g_active_banner.desc);
                override_ds = true;
            }
        }
        LeaveCriticalSection(&g_gp_cs);

        if (override_hl || override_ds) {
            Il2CppString *custom = g_il2cpp.string_new(text_buf);
            if (custom) {
                out_val = custom;
            }
        }
    }
    if (orig_loca_update_str) {
        orig_loca_update_str(self, out_val, mi);
    }
}

static uint8_t hk_sysmsg_next(Il2CppObject *self, const MethodInfo *mi) {
    g_sys_msg_mgr = self;

    Il2CppObject *hl_pre = self ? read_ptr_at(self, g_off_sysmsg_headline) : NULL;
    Il2CppObject *ds_pre = self ? read_ptr_at(self, g_off_sysmsg_desc)     : NULL;

    bool              had_queued = false;
    bool              restore_handlers = false;
    bool              prev_active = false;
    uint64_t          prev_until = 0ULL;
    Il2CppObject     *prev_hl = NULL;
    Il2CppObject     *prev_ds = NULL;
    s2cp_hud_banner_t prev_banner;
    s2cp_hud_banner_t next_banner;
    memset(&prev_banner, 0, sizeof(prev_banner));
    memset(&next_banner, 0, sizeof(next_banner));

    EnterCriticalSection(&g_gp_cs);
    prev_active = g_active_banner_active;
    prev_until  = g_active_banner_until_ms;
    prev_hl     = g_active_banner_hl;
    prev_ds     = g_active_banner_ds;
    prev_banner = g_active_banner;

    if (g_banner_count > 0u) {
        had_queued               = true;
        next_banner              = g_banner_queue[g_banner_head];
        g_active_banner          = next_banner;
        g_active_banner_hl       = hl_pre;
        g_active_banner_ds       = ds_pre;
        g_active_banner_until_ms = s2cp_now_ms() + 8000ULL;
        g_active_banner_active   = true;
    } else {
        /* Genuine game system message: disable custom override during dequeue. */
        g_active_banner_active = false;
        if (g_banner_handlers_cleared) {
            restore_handlers          = true;
            g_banner_handlers_cleared = false;
        }
    }
    LeaveCriticalSection(&g_gp_cs);

    if (!had_queued && restore_handlers && g_mi_loca_reg_chg) {
        bool ok = false;
        if (hl_pre && s2cp_is_readable_ptr(hl_pre, 16u)) {
            (void)s2cp_il2cpp_invoke_safe(g_mi_loca_reg_chg, hl_pre, NULL, &ok);
        }
        if (ds_pre && s2cp_is_readable_ptr(ds_pre, 16u)) {
            (void)s2cp_il2cpp_invoke_safe(g_mi_loca_reg_chg, ds_pre, NULL, &ok);
        }
    }

    uint8_t ret = orig_sysmsg_next ? orig_sysmsg_next(self, mi) : 0u;
    if (ret == 0u) {
        /* Queue was empty; restore prior banner override state untouched. */
        EnterCriticalSection(&g_gp_cs);
        g_active_banner_active   = prev_active;
        g_active_banner_until_ms = prev_until;
        g_active_banner_hl       = prev_hl;
        g_active_banner_ds       = prev_ds;
        g_active_banner          = prev_banner;
        LeaveCriticalSection(&g_gp_cs);
        return 0u;
    }

    if (!had_queued) {
        return ret;
    }

    Il2CppObject *hl = self ? read_ptr_at(self, g_off_sysmsg_headline) : hl_pre;
    Il2CppObject *ds = self ? read_ptr_at(self, g_off_sysmsg_desc)     : ds_pre;

    EnterCriticalSection(&g_gp_cs);
    if (g_banner_count > 0u) {
        g_banner_head = (g_banner_head + 1u) % S2CP_BANNER_QUEUE_CAP;
        --g_banner_count;
    }
    g_active_banner_hl       = hl;
    g_active_banner_ds       = ds;
    g_active_banner_until_ms = s2cp_now_ms() + 8000ULL;
    g_active_banner_active   = true;
    LeaveCriticalSection(&g_gp_cs);

    /* Detach async OtherPlayerDisconnected listener and push our banner text now. */
    if (g_mi_loca_clear_chg) {
        bool cleared = false;
        bool ok = false;
        if (hl && s2cp_is_readable_ptr(hl, 16u)) {
            (void)s2cp_il2cpp_invoke_safe(g_mi_loca_clear_chg, hl, NULL, &ok);
            if (ok) cleared = true;
        }
        if (ds && s2cp_is_readable_ptr(ds, 16u)) {
            (void)s2cp_il2cpp_invoke_safe(g_mi_loca_clear_chg, ds, NULL, &ok);
            if (ok) cleared = true;
        }
        if (cleared) {
            EnterCriticalSection(&g_gp_cs);
            g_banner_handlers_cleared = true;
            LeaveCriticalSection(&g_gp_cs);
        }
    }

    if (g_mi_loca_update_str && g_il2cpp.string_new) {
        if (hl && s2cp_is_readable_ptr(hl, 16u)) {
            Il2CppString *s_hl = g_il2cpp.string_new(next_banner.title);
            if (s_hl) {
                void *a[1] = { s_hl };
                bool ok = false;
                (void)s2cp_il2cpp_invoke_safe(g_mi_loca_update_str, hl, a, &ok);
            }
        }
        if (ds && s2cp_is_readable_ptr(ds, 16u)) {
            Il2CppString *s_ds = g_il2cpp.string_new(next_banner.desc);
            if (s_ds) {
                void *a[1] = { s_ds };
                bool ok = false;
                (void)s2cp_il2cpp_invoke_safe(g_mi_loca_update_str, ds, a, &ok);
            }
        }
    }

    s2cp_log(1, "HUD banner displayed (ru=%d): \"%s\" — \"%s\"",
             next_banner.is_ru ? 1 : 0, next_banner.title, next_banner.desc);
    return ret;
}

static void hk_terror_init(Il2CppObject *self, float amount_needed, float mult_inc, const MethodInfo *mi) {
    g_terror_mgr = self;
    if (orig_terror_init) orig_terror_init(self, amount_needed, mult_inc, mi);
}

static void hk_terror_prog(Il2CppObject *self, float progress, uint8_t network_trigger, const MethodInfo *mi) {
    g_terror_mgr = self;
    if (orig_terror_prog) orig_terror_prog(self, progress, network_trigger, mi);
}

/* ---------------- Install / Cross-Module Callbacks ---------------- */

static bool install_gp_hook(s2cp_hook_t *hk,
                            const char *label,
                            const MethodInfo *mi,
                            void *detour,
                            void **out_orig) {
    if (!mi) {
        s2cp_log(1, "WARN: MethodInfo not found for %s", label);
        return false;
    }
    void *ptr = s2cp_il2cpp_get_method_ptr(mi);
    if (!ptr) {
        s2cp_log(1, "WARN: Null methodPointer for %s", label);
        return false;
    }
    if (!s2cp_hook_install(hk, label, ptr, detour, out_orig, true)) {
        s2cp_log(0, "ERR: Failed to install gameplay hook %s at RVA 0x%llX",
                 label, (unsigned long long)s2cp_il2cpp_rva(ptr));
        return false;
    }
    s2cp_log(1, "Hooked %-44s RVA=0x%llX (patch=%zuB)",
             label, (unsigned long long)s2cp_il2cpp_rva(ptr), hk->patch_size);
    return true;
}

bool s2cp_gameplay_hooks_install(void) {
    if (!g_gp_cs_init) {
        InitializeCriticalSection(&g_gp_cs);
        g_gp_cs_init = true;
    }
    s2cp_event_director_init(&g_director, 1u, g_cfg.enable_event_director);

    Il2CppClass *cls_rand   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.GameplayManagers", "RandomizationManager");
    Il2CppClass *cls_sim    = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.GameplayManagers", "GameplaySimulationManager");
    Il2CppClass *cls_rl_gm  = s2cp_il2cpp_find_class("Synthetik2.dll", "FlowFire.Synthetik2.Gameplay.GameplayManagers.GameMode", "Synthetik2RogueLiteGameMode");
    Il2CppClass *cls_app    = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Application");
    if (!cls_app) {
        cls_app = s2cp_il2cpp_find_class("UnityEngine.dll", "UnityEngine", "Application");
    }

    g_cls_action_mgr   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Actions", "ActionManager");
    g_cls_depot_res_id = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement", "DepotResourceID");
    g_cls_depot_id     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement", "DepotID");
    g_cls_entity_mgr   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.GameplayManagers", "GameEntityManager");
    g_cls_game_entity  = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities", "GameEntity");
    g_cls_entity_stats = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities", "EntitySimpleStats");
    g_cls_weapon_inv   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities.Weapons", "WeaponInventory");
    g_cls_sys_msg_mgr   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.UI.Gameplay", "SystemMessageManager");
    g_cls_loca_str_evt  = s2cp_il2cpp_find_class("Unity.Localization.dll", "UnityEngine.Localization.Components", "LocalizeStringEvent");
    g_cls_loca_settings = s2cp_il2cpp_find_class("Unity.Localization.dll", "UnityEngine.Localization.Settings", "LocalizationSettings");
    g_cls_locale        = s2cp_il2cpp_find_class("Unity.Localization.dll", "UnityEngine.Localization", "Locale");
    g_cls_terror_mgr    = s2cp_il2cpp_find_class("Synthetik2.dll", "FlowFire.Synthetik2.Gameplay.GameplayManagers", "TerrorLevelManager");
    g_cls_gamemode     = s2cp_il2cpp_find_class("Synthetik2.dll", "FlowFire.Synthetik2.Gameplay.GameplayManagers.GameMode", "Synthetik2GameMode");
    g_cls_campaign     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.GameplayManagers", "Campaign");
    g_cls_diff_mod_cfg = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement", "DifficultyModifierConfig");
    g_cls_s2_team_mgr  = s2cp_il2cpp_find_class("Synthetik2.dll", "FlowFire.Synthetik2.CustomFramework", "S2TeamManager");

    g_mi_act_inst         = s2cp_il2cpp_find_method(g_cls_action_mgr, "get_Instance", 0);
    g_mi_act_add          = s2cp_il2cpp_find_method(g_cls_action_mgr, "AddAction", 14);
    g_mi_depot_ctor3      = s2cp_il2cpp_find_method(g_cls_depot_res_id, ".ctor", 3);
    g_mi_get_local_player = s2cp_il2cpp_find_method(g_cls_entity_mgr, "GetLocalPlayer", 0);
    g_mi_get_players      = s2cp_il2cpp_find_method(g_cls_entity_mgr, "get_Players", 0);
    g_mi_get_entities     = s2cp_il2cpp_find_method(g_cls_entity_mgr, "get_Entities", 0);
    g_mi_get_bosses       = s2cp_il2cpp_find_method(g_cls_entity_mgr, "get_Bosses", 0);
    g_mi_get_entity_by_id = s2cp_il2cpp_find_method(g_cls_entity_mgr, "GetEntityByID", 1);
    g_mi_ent_is_trap      = s2cp_il2cpp_find_method(g_cls_game_entity, "get_IsTrap", 0);
    g_mi_stats_get_pct    = s2cp_il2cpp_find_method(g_cls_entity_stats, "get_HealthPercentage", 0);
    g_mi_terror_get_lvl   = s2cp_il2cpp_find_method(g_cls_terror_mgr, "get_CurrentLevel", 0);
    g_mi_gm_get_state     = s2cp_il2cpp_find_method(g_cls_gamemode, "get_State", 0);
    g_mi_gm_get_team_mgr  = s2cp_il2cpp_find_method(g_cls_gamemode, "get_TeamManager", 0);
    g_mi_tm_get_ml_team   = s2cp_il2cpp_find_method(g_cls_s2_team_mgr, "GetMachineLegionTeam", 0);
    g_mi_camp_is_ended    = s2cp_il2cpp_find_method(g_cls_campaign, "get_IsEnded", 0);
    g_mi_camp_is_mainmenu = s2cp_il2cpp_find_method(g_cls_campaign, "get_IsMainMenuCampaign", 0);
    g_mi_camp_is_tutorial = s2cp_il2cpp_find_method(g_cls_campaign, "get_IsTutorialCampaign", 0);
    g_mi_sysmsg_add       = s2cp_il2cpp_find_method(g_cls_sys_msg_mgr, "AddMessage", 1);
    g_mi_loca_update_str  = s2cp_il2cpp_find_method(g_cls_loca_str_evt, "UpdateString", 1);
    g_mi_loca_clear_chg   = s2cp_il2cpp_find_method(g_cls_loca_str_evt, "ClearChangeHandler", 0);
    g_mi_loca_reg_chg     = s2cp_il2cpp_find_method(g_cls_loca_str_evt, "RegisterChangeHandler", 0);
    g_mi_get_sel_locale   = s2cp_il2cpp_find_method(g_cls_loca_settings, "get_SelectedLocale", 0);
    g_mi_get_locale_name  = s2cp_il2cpp_find_method(g_cls_locale, "get_LocaleName", 0);
    g_mi_app_sys_lang     = s2cp_il2cpp_find_method(cls_app, "get_systemLanguage", 0);
    g_mi_app_persist_path = s2cp_il2cpp_find_method(cls_app, "get_persistentDataPath", 0);

    /* Fallback: if USERPROFILE did not resolve Depots/777001_1001, retry via Application.persistentDataPath. */
    if (!s2cp_event_registry_is_external() && g_mi_app_persist_path &&
        g_il2cpp.string_chars && g_il2cpp.string_length) {
        bool p_ok = false;
        Il2CppString *pstr = (Il2CppString *)s2cp_il2cpp_invoke_safe(g_mi_app_persist_path, NULL, NULL, &p_ok);
        if (p_ok && pstr) {
            int32_t plen = g_il2cpp.string_length(pstr);
            const uint16_t *pch = g_il2cpp.string_chars(pstr);
            if (pch && plen > 0) {
                char persist_utf8[MAX_PATH * 3];
                int n = WideCharToMultiByte(CP_UTF8, 0, (LPCWCH)pch, plen,
                                            persist_utf8, (int)sizeof(persist_utf8) - 1,
                                            NULL, NULL);
                if (n > 0) {
                    persist_utf8[n] = '\0';
                    char depot_cand[MAX_PATH * 4];
                    snprintf(depot_cand, sizeof(depot_cand), "%s/Depots/777001_1001", persist_utf8);
                    if (s2cp_depot_load_runtime_assets(depot_cand)) {
                        s2cp_event_director_init(&g_director, 1u, g_cfg.enable_event_director);
                    }
                }
            }
        }
    }

    g_off_ent_id             = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<ID>k__BackingField");
    g_off_ent_stats          = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "_entityStats");
    g_off_ent_is_player      = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<IsPlayer>k__BackingField");
    g_off_ent_is_boss        = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<IsBoss>k__BackingField");
    g_off_ent_is_active      = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<IsActive>k__BackingField");
    g_off_ent_is_shop        = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<IsShop>k__BackingField");
    g_off_ent_is_chest       = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<IsChest>k__BackingField");
    g_off_ent_is_pickup      = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<IsPickup>k__BackingField");
    g_off_ent_controller     = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "_entityController");
    g_off_ent_team           = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "_team");
    g_off_ent_marked_destroy = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "MarkedForDestroy");
    g_off_ent_pos            = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "Position");
    g_off_stats_perm_invuln  = s2cp_il2cpp_get_field_offset(g_cls_entity_stats, "PermanentInvulnerability");
    g_off_winv_owner       = s2cp_il2cpp_get_field_offset(g_cls_weapon_inv, "_ownerEntity");
    g_off_gm_campaign      = s2cp_il2cpp_get_field_offset(g_cls_gamemode, "<Campaign>k__BackingField");
    g_off_camp_diff_mods   = s2cp_il2cpp_get_field_offset(g_cls_campaign, "<DifficultyModifiers>k__BackingField");
    g_off_diffcfg_resid    = s2cp_il2cpp_get_field_offset(g_cls_diff_mod_cfg, "ResourceID");
    g_off_dresid_depotid   = s2cp_il2cpp_get_field_offset(g_cls_depot_res_id, "_depotID");
    g_off_dresid_idindepot = s2cp_il2cpp_get_field_offset(g_cls_depot_res_id, "_idInDepot");
    g_off_depotid_creator  = s2cp_il2cpp_get_field_offset(g_cls_depot_id, "CreatorID");
    g_off_depotid_id       = s2cp_il2cpp_get_field_offset(g_cls_depot_id, "ID");
    g_off_sysmsg_headline  = s2cp_il2cpp_get_field_offset(g_cls_sys_msg_mgr, "HeadlineLoca");
    g_off_sysmsg_desc      = s2cp_il2cpp_get_field_offset(g_cls_sys_msg_mgr, "DescriptionLoca");

    int installed = 0;
    installed += install_gp_hook(&g_hk_set_seed, "RandomizationManager.SetSeedForLevel",
        s2cp_il2cpp_find_method(cls_rand, "SetSeedForLevel", 1), hk_set_seed, (void **)&orig_set_seed) ? 1 : 0;
    installed += install_gp_hook(&g_hk_sim_update, "GameplaySimulationManager.Update",
        s2cp_il2cpp_find_method(cls_sim, "Update", 1), hk_sim_update, (void **)&orig_sim_update) ? 1 : 0;
    installed += install_gp_hook(&g_hk_gm_update, "Synthetik2GameMode.Update",
        s2cp_il2cpp_find_method(g_cls_gamemode, "Update", 1), hk_gm_update, (void **)&orig_gm_update) ? 1 : 0;
    installed += install_gp_hook(&g_hk_roguelite_died, "Synthetik2RogueLiteGameMode.OnEntityDied",
        s2cp_il2cpp_find_method(cls_rl_gm, "OnEntityDied", 1), hk_roguelite_died, (void **)&orig_roguelite_died) ? 1 : 0;
    {
        const MethodInfo *mi_tp = s2cp_il2cpp_find_method(g_cls_gamemode, "LevelEndTeleporterTriggeredForFirstTime", 1);
        if (mi_tp) {
            installed += install_gp_hook(&g_hk_teleporter_triggered, "Synthetik2GameMode.LevelEndTeleporterTriggered",
                mi_tp, hk_teleporter_triggered, (void **)&orig_teleporter_triggered) ? 1 : 0;
        }
    }
    installed += install_gp_hook(&g_hk_overheat, "WeaponInventory.HandleOnOverheatStarted",
        s2cp_il2cpp_find_method(g_cls_weapon_inv, "HandleOnOverheatStarted", 1), hk_overheat, (void **)&orig_overheat) ? 1 : 0;
    installed += install_gp_hook(&g_hk_entmgr_start, "GameEntityManager.Start",
        s2cp_il2cpp_find_method(g_cls_entity_mgr, "Start", 0), hk_entmgr_start, (void **)&orig_entmgr_start) ? 1 : 0;
    installed += install_gp_hook(&g_hk_entmgr_destroy, "GameEntityManager.OnDestroy",
        s2cp_il2cpp_find_method(g_cls_entity_mgr, "OnDestroy", 0), hk_entmgr_destroy, (void **)&orig_entmgr_destroy) ? 1 : 0;
    installed += install_gp_hook(&g_hk_sysmsg_start, "SystemMessageManager.Start",
        s2cp_il2cpp_find_method(g_cls_sys_msg_mgr, "Start", 0), hk_sysmsg_start, (void **)&orig_sysmsg_start) ? 1 : 0;
    installed += install_gp_hook(&g_hk_sysmsg_next, "SystemMessageManager.GetNextMessage",
        s2cp_il2cpp_find_method(g_cls_sys_msg_mgr, "GetNextMessage", 0), hk_sysmsg_next, (void **)&orig_sysmsg_next) ? 1 : 0;
    installed += install_gp_hook(&g_hk_loca_update_str, "LocalizeStringEvent.UpdateString",
        g_mi_loca_update_str, hk_loca_update_str, (void **)&orig_loca_update_str) ? 1 : 0;

    if (g_cls_terror_mgr) {
        const MethodInfo *mi_t_init = s2cp_il2cpp_find_method(g_cls_terror_mgr, "InitializeData", 2);
        if (mi_t_init) {
            installed += install_gp_hook(&g_hk_terror_init, "TerrorLevelManager.InitializeData",
                mi_t_init, hk_terror_init, (void **)&orig_terror_init) ? 1 : 0;
        }
        const MethodInfo *mi_t_prog = s2cp_il2cpp_find_method(g_cls_terror_mgr, "IncreaseLevelProgress", 2);
        if (mi_t_prog) {
            installed += install_gp_hook(&g_hk_terror_prog, "TerrorLevelManager.IncreaseLevelProgress",
                mi_t_prog, hk_terror_prog, (void **)&orig_terror_prog) ? 1 : 0;
        }
    }

    s2cp_log(1, "Gameplay hooks installed: %d active", installed);
    return installed > 0;
}

void s2cp_gameplay_hooks_shutdown(void) {
    if (g_gp_cs_init) {
        DeleteCriticalSection(&g_gp_cs);
        g_gp_cs_init = false;
    }
}

void s2cp_gameplay_on_remote_event(const s2cp_event_trigger_t *wire_evt) {
    if (!wire_evt || !g_gp_cs_init) return;
    EnterCriticalSection(&g_gp_cs);
    if (g_pending_remote_count < S2CP_PENDING_REMOTE_CAP) {
        g_pending_remote[g_pending_remote_count++] = *wire_evt;
    }
    LeaveCriticalSection(&g_gp_cs);
}

void s2cp_gameplay_on_desync_reconcile(const s2cp_state_checksum_t *remote_cs) {
    if (!remote_cs || !g_gp_cs_init) return;

    EnterCriticalSection(&g_gp_cs);
    s2cp_state_checksum_t local_cs;
    memset(&local_cs, 0, sizeof(local_cs));
    local_cs.tick           = g_sim_tick;
    local_cs.level_seed     = g_level_seed;
    local_cs.player_count   = g_last_player_count;
    local_cs.last_event_seq = g_last_event_seq;
    local_cs.state_hash64   = s2cp_compute_state_checksum(
        local_cs.tick,
        local_cs.level_seed,
        local_cs.player_count,
        local_cs.last_event_seq,
        ((uint64_t)g_kill_count_total << 32) ^ g_director.rng_state);
    s2cp_desync_result_t res = s2cp_check_state_checksum(&local_cs, remote_cs, 120u);
    LeaveCriticalSection(&g_gp_cs);

    if (res == S2CP_SYNC_MISMATCH_RECONCILE) {
        s2cp_log(1, "N6 Checksum mismatch: local(tick=%u seed=%u players=%u seq=%u hash=0x%llX) remote(tick=%u seed=%u players=%u seq=%u hash=0x%llX)",
                 (unsigned)local_cs.tick, (unsigned)local_cs.level_seed,
                 (unsigned)local_cs.player_count, (unsigned)local_cs.last_event_seq,
                 (unsigned long long)local_cs.state_hash64,
                 (unsigned)remote_cs->tick, (unsigned)remote_cs->level_seed,
                 (unsigned)remote_cs->player_count, (unsigned)remote_cs->last_event_seq,
                 (unsigned long long)remote_cs->state_hash64);
    } else {
        s2cp_log(3, "N6 Checksum sync status=%d (localTick=%u remoteTick=%u)",
                 (int)res, (unsigned)local_cs.tick, (unsigned)remote_cs->tick);
    }
}
