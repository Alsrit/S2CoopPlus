#include "il2cpp_api.h"
#include "hook_x64.h"
#include "chest_runtime.h"
#include "config_ui.h"
#include "../common/rival_contractor.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------- Deterministic Gameplay & Event Director State ---------------- */

static CRITICAL_SECTION      g_gp_cs;
static bool                  g_gp_cs_init = false;
static s2cp_event_director_t g_director;
static s2cp_chest_director_t g_chest_dir;
static s2cp_config_t         g_startup_cfg;
static bool                  g_startup_cfg_init = false;

static Il2CppObject * volatile g_entity_mgr      = NULL;
static Il2CppObject * volatile g_sys_msg_mgr     = NULL;
static Il2CppObject * volatile g_terror_mgr      = NULL;
static Il2CppObject * volatile g_active_gamemode = NULL;

static uint32_t g_level_seed           = 1u;
static uint32_t g_director_salt_seq    = 0u;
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
static uint16_t g_floor_index               = 0u;
static bool     g_floor_cleared             = false;
static bool     g_floor_cleared_logged      = false;
static bool     g_quiet_sector_logged       = false;
static bool     g_ini_disabled_logged       = false;
static bool     g_last_suspend_triggers     = false;
static bool     g_saw_hostile_enemy         = false;
static float    g_zero_hostiles_accum_sec   = 0.0f;
static float    g_recent_spawn_grace_sec    = 0.0f;
static bool     g_multistage_wave_active    = false;
static bool     g_teleporter_triggered      = false;
static float    g_hostile_scan_accum_sec       = 0.0f;
static int32_t  g_last_living_hostiles         = -1;
static float    g_sim_accum_dt                 = 0.0f;
static float    g_client_player_poll_accum_sec = 0.0f;
static bool     g_mods_cached_for_floor        = false;
static uint32_t g_mods_poll_frames             = 0u;
static uint64_t g_mods_last_refresh_ms         = 0ULL;

/* R7 desync reconcile latch (set in s2cp_gameplay_on_desync_reconcile, consumed by net_hooks.c) */
static volatile LONG g_desync_reconcile_pending = 0;
static uint32_t      g_desync_reconcile_seq     = 0u;

/* R3 one-shot logging flags */
static bool     g_slots_patched_logged      = false;
static bool     g_profile_slots_logged      = false;

/* Bitmask helper for Depot 777001_1001 DifficultyModifierConfig sub-IDs 201..264 (lo) & 265..328 (hi) */
#define S2CP_MOD_SUBID_BASE          201
#define S2CP_MOD_SUBID_MAX           264
#define S2CP_MOD_BIT(sub_id)         (1ULL << (uint32_t)((sub_id) - S2CP_MOD_SUBID_BASE))
#define S2CP_MOD_BIT_CHAOS_PROTOCOL  S2CP_MOD_BIT(203)
#define S2CP_MOD_HI_SUBID_BASE       265
#define S2CP_MOD_HI_SUBID_MAX        328
#define S2CP_MOD_HI_BIT(sub_id)      (1ULL << (uint32_t)((sub_id) - S2CP_MOD_HI_SUBID_BASE))
#define S2CP_MOD_HI_BIT_QUIET_SECTOR S2CP_MOD_HI_BIT(269)
#define S2CP_MOD_HI_BIT_RIVAL_SQUAD  S2CP_MOD_HI_BIT(270)

/* S2CoopPlus Compendium tab ResourceIDs (Depot 777001_1001) */
#define S2CP_COMPENDIUM_EVENTS_SUBID    861
#define S2CP_COMPENDIUM_MODIFIERS_SUBID 862

/* Pending remote event queue (for client receiving host S2CP_MSG_EVENT_TRIGGER on network thread) */
#define S2CP_PENDING_REMOTE_CAP 16u
static s2cp_event_trigger_t g_pending_remote[S2CP_PENDING_REMOTE_CAP];
static size_t               g_pending_remote_count = 0u;

/* Pending remote chest event queue & floor chest controller registry */
static s2cp_chest_event_t     g_pending_remote_chests[S2CP_PENDING_REMOTE_CAP];
static size_t                 g_pending_remote_chest_count = 0u;
static s2cp_floor_chest_ref_t g_floor_chests[S2CP_CHEST_MAX_TRACKED];
static size_t                 g_floor_chests_count = 0u;

/* v1.6.0 Judge Contractor Director state (Modifier 777001_1001_270) */
#define S2CP_RIVAL_TRIGGER_ACT_BASE   1011u
#define S2CP_RIVAL_PERK_ACT_BASE      941u

typedef struct s2cp_rival_role_def {
    uint32_t    trigger_action_id;
    int32_t     entity_sub_id;
    const char *name_en;
    const char *name_ru;
} s2cp_rival_role_def_t;

typedef struct s2cp_rival_perk_def {
    uint32_t    action_id;
    const char *name_en;
    const char *name_ru;
} s2cp_rival_perk_def_t;

static const s2cp_rival_role_def_t kRivalRoles[S2CP_RIVAL_ROLE_COUNT] = {
    { 1011u, 2086793250, "Commando",       "\xD0\x9A\xD0\xBE\xD0\xBC\xD0\xBC\xD0\xB0\xD0\xBD\xD0\xB4\xD0\xBE" },
    { 1012u,  478491386, "Sniper",         "\xD0\xA1\xD0\xBD\xD0\xB0\xD0\xB9\xD0\xBF\xD0\xB5\xD1\x80" },
    { 1013u, 1415220437, "Breacher",       "\xD0\xA8\xD1\x82\xD1\x83\xD1\x80\xD0\xBC\xD0\xBE\xD0\xB2\xD0\xB8\xD0\xBA" },
    { 1014u, 1727018992, "Judge",          "\xD0\xA1\xD1\x83\xD0\xB4\xD1\x8C\xD1\x8F" },
    { 1015u,  811418796, "Ion Trooper",    "\xD0\x98\xD0\xBE\xD0\xBD\xD0\xBD\xD0\xB8\xD0\xBA" },
    { 1016u,  416843523, "Chrono Trooper", "\xD0\xA5\xD1\x80\xD0\xBE\xD0\xBD\xD0\xBE-\xD0\xB1\xD0\xBE\xD0\xB5\xD1\x86" },
    { 1017u,  662923303, "Assassin",       "\xD0\x90\xD1\x81\xD1\x81\xD0\xB0\xD1\x81\xD0\xB8\xD0\xBD" },
    { 1018u,  422051095, "Zealot",         "\xD0\x97\xD0\xB8\xD0\xBB\xD0\xBE\xD1\x82" }
};

static const s2cp_rival_perk_def_t kRivalPerks[S2CP_RIVAL_PERK_COUNT] = {
    { 941u, "AP Rounds",       "\xD0\x91\xD1\x80\xD0\xBE\xD0\xBD\xD0\xB5\xD0\xB1\xD0\xBE\xD0\xB9\xD0\xBD\xD1\x8B\xD0\xB5" },
    { 942u, "Ricochet Optics", "\xD0\xA0\xD0\xB8\xD0\xBA\xD0\xBE\xD1\x88\xD0\xB5\xD1\x82-\xD0\xBE\xD0\xBF\xD1\x82\xD0\xB8\xD0\xBA\xD0\xB0" },
    { 943u, "Overdrive",       "\xD0\xA4\xD0\xBE\xD1\x80\xD1\x81\xD0\xB0\xD0\xB6" },
    { 944u, "Reactive Shield", "\xD0\xA0\xD0\xB5\xD0\xB0\xD0\xBA\xD1\x82\xD0\xB8\xD0\xB2\xD0\xBD\xD1\x8B\xD0\xB9 \xD1\x89\xD0\xB8\xD1\x82" },
    { 945u, "Hollow-Point",    "\xD0\xA0\xD0\xB0\xD0\xB7\xD1\x80\xD1\x8B\xD0\xB2\xD0\xBD\xD1\x8B\xD0\xB5" },
    { 946u, "Autoloader",      "\xD0\x90\xD0\xB2\xD1\x82\xD0\xBE\xD0\xB7\xD0\xB0\xD1\x80\xD1\x8F\xD0\xB4\xD0\xBD\xD0\xB8\xD0\xBA" },
    { 947u, "Heavy Alloy",     "\xD0\xA3\xD1\x81\xD0\xB8\xD0\xBB\xD0\xB5\xD0\xBD\xD0\xBD\xD0\xB0\xD1\x8F \xD0\xB1\xD1\x80\xD0\xBE\xD0\xBD\xD1\x8F" },
    { 948u, "Vampiric Core",   "\xD0\x92\xD0\xB0\xD0\xBC\xD0\xBF\xD0\xB8\xD1\x80\xD0\xB8\xD0\xB7\xD0\xBC" },
    { 949u, "Blast Rig",       "\xD0\x92\xD0\xB7\xD1\x80\xD1\x8B\xD0\xB2\xD0\xBF\xD0\xB0\xD0\xBA\xD0\xB5\xD1\x82" },
    { 950u, "Tactical Optics", "\xD0\xA2\xD0\xB0\xD0\xBA\xD1\x82\xD0\xB8\xD1\x87\xD0\xB5\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 \xD0\xBF\xD1\x80\xD0\xB8\xD1\x86\xD0\xB5\xD0\xBB" }
};

typedef struct s2cp_rival_slot {
    uint8_t  role;
    uint8_t  perk_a;
    uint8_t  perk_b;
    uint8_t  weapon_idx;
    bool     armed;
    bool     dead;
    uint32_t eid;
    uint64_t entity_key;
} s2cp_rival_slot_t;

static bool               g_rival_spawned_this_floor  = false;
static bool               g_rival_expired             = false;
static uint8_t            g_rival_floor_tier          = 1u;
static uint8_t            g_rival_module_count        = 1u;
static uint16_t           g_rival_bounty_credits      = 0u;
static uint32_t           g_rival_bounty_action_id    = 0u;
static float              g_rival_hp_bonus_mod        = 0.15f;
static float              g_rival_hostile_poll_sec    = 0.0f;
static float              g_rival_arm_window_sec      = 0.0f;
static bool               g_rival_active              = false;
static bool               g_rival_bounty_paid         = false;
static uint8_t            g_rival_squad_size          = 0u;
static s2cp_rival_slot_t  g_rival_slots[S2CP_RIVAL_MAX_SQUAD];
static uint64_t           g_rival_rng_state           = 0x736263705249564Cull;
static s2cp_rival_event_t g_pending_remote_rivals[S2CP_PENDING_REMOTE_CAP];
static size_t             g_pending_remote_rival_count = 0u;
static s2cp_rival_event_t g_last_client_rival_evt;
static uint64_t           g_last_client_rival_ms      = 0ULL;
static bool               g_has_last_client_rival_evt = false;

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

/* v1.4.4 native right-side ActionFeedbackPanel queue (Action 777001_1001_990 -> ShowFeedbackPanel Side=1) */
#define S2CP_FB_QUEUE_CAP   8u
#define S2CP_FB_ACTIVE_CAP  4u
typedef struct s2cp_fb_active_slot {
    bool          in_use;
    uint64_t      until_ms;
    Il2CppObject *hl_loca;
    Il2CppObject *ds_loca;
    char          title[128];
    char          desc[256];
} s2cp_fb_active_slot_t;

static s2cp_hud_banner_t     g_fb_queue[S2CP_FB_QUEUE_CAP];
static size_t                g_fb_queue_head  = 0u;
static size_t                g_fb_queue_count = 0u;
static s2cp_fb_active_slot_t g_fb_active[S2CP_FB_ACTIVE_CAP];
static size_t                g_fb_active_next = 0u;
static bool                  g_mod_scan_logged = false;

/* v1.4.3 shared structs */
typedef struct s2cp_vec2 {
    float x, y;
} s2cp_vec2_t;

typedef struct s2cp_mod_value_pair {
    float flat;
    float mod;
} s2cp_mod_value_pair_t;

typedef struct s2cp_rect {
    float x, y, width, height;
} s2cp_rect_t;

/* v1.4.3 per-floor entity balance tracking & drop RNG (Items 2, 3, 4) */
#define S2CP_ELITE_TRACK_CAP 512u
#define S2CP_DRONE_TRACK_CAP 256u
static uint64_t g_elite_buffed_keys[S2CP_ELITE_TRACK_CAP];
static size_t   g_elite_buffed_count       = 0u;
static uint64_t g_drone_nerfed_keys[S2CP_DRONE_TRACK_CAP];
static size_t   g_drone_nerfed_count       = 0u;
static uint32_t g_drone_refill_blocked_cnt = 0u;
static uint32_t g_plating_capped_cnt       = 0u;
static uint32_t g_upkit_spawn_rolled_cnt   = 0u;
static uint32_t g_upkit_spawn_skipped_cnt  = 0u;
static bool     g_balance_probe_logged     = false;
static uint64_t g_drop_rng_state           = 0x9E3779B97F4A7C15ULL;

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
static Il2CppClass *g_cls_s2_team_mgr        = NULL;
static Il2CppClass *g_cls_compendium_col     = NULL;
static Il2CppClass *g_cls_comp_options_tab   = NULL;
static Il2CppClass *g_cls_comp_ui            = NULL;
static Il2CppClass *g_cls_compendium         = NULL;
static Il2CppClass *g_cls_comp_entry_ui_base = NULL;
static Il2CppClass *g_cls_comp_stat_occ      = NULL;
static Il2CppClass *g_cls_comp_entry_base    = NULL;
static Il2CppClass *g_cls_rect_transform     = NULL;
static Il2CppClass *g_cls_component          = NULL;
static Il2CppClass *g_cls_hlg                = NULL;
static Il2CppClass *g_cls_layout_rebuilder   = NULL;
static Il2CppClass *g_cls_s2_constants       = NULL;
static Il2CppClass *g_cls_fw_env             = NULL;
static Il2CppClass *g_cls_s2_profile         = NULL;
static Il2CppClass *g_cls_player_profile     = NULL;
static Il2CppClass *g_cls_iprofile_mgr       = NULL;
static Il2CppClass *g_cls_lobby_diff_mgr     = NULL;
static Il2CppClass *g_cls_depot_selector     = NULL;
static Il2CppClass *g_cls_depot_data_mgr     = NULL;
static Il2CppClass *g_cls_depot              = NULL;
static Il2CppClass *g_cls_depot_selection    = NULL;
static Il2CppClass *g_cls_s2_lobby_mgr       = NULL;
static Il2CppClass *g_cls_chest_ctrl         = NULL;
static Il2CppClass *g_cls_chest_cfg          = NULL;
static Il2CppClass *g_cls_transform          = NULL;
static Il2CppClass *g_cls_unity_object       = NULL;
static Il2CppClass *g_cls_behaviour          = NULL;
static Il2CppClass *g_cls_entity_complex_stats = NULL;
static Il2CppClass *g_cls_entity_class       = NULL;
static Il2CppClass *g_cls_game_entity_comp   = NULL;
static Il2CppClass *g_cls_mod_cur_shield     = NULL;
static Il2CppClass *g_cls_pickup_drop_gm     = NULL;
static Il2CppClass *g_cls_category           = NULL;
static Il2CppClass *g_cls_abstract_spawn     = NULL;
static Il2CppClass *g_cls_spawn_item         = NULL;

static FieldInfo   *g_fld_fw_constants       = NULL;
static FieldInfo   *g_fld_fw_profile_mgr     = NULL;
static FieldInfo   *g_fld_fw_depot_mgr       = NULL;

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
static const MethodInfo *g_mi_fw_get_campaign  = NULL;
static const MethodInfo *g_mi_sysmsg_add       = NULL;
static const MethodInfo *g_mi_loca_update_str  = NULL;
static const MethodInfo *g_mi_loca_clear_chg   = NULL;
static const MethodInfo *g_mi_loca_reg_chg     = NULL;
static const MethodInfo *g_mi_get_sel_locale   = NULL;
static const MethodInfo *g_mi_get_locale_name  = NULL;
static const MethodInfo *g_mi_app_sys_lang          = NULL;
static const MethodInfo *g_mi_app_persist_path      = NULL;
static const MethodInfo *g_mi_iprofile_mgr_get_act  = NULL;
static const MethodInfo *g_mi_rt_get_apos           = NULL;
static const MethodInfo *g_mi_rt_set_apos           = NULL;
static const MethodInfo *g_mi_rt_get_size           = NULL;
static const MethodInfo *g_mi_rt_set_size           = NULL;
static const MethodInfo *g_mi_rt_get_amin           = NULL;
static const MethodInfo *g_mi_rt_set_amin           = NULL;
static const MethodInfo *g_mi_rt_get_amax           = NULL;
static const MethodInfo *g_mi_rt_set_amax           = NULL;
static const MethodInfo *g_mi_rt_get_pivot          = NULL;
static const MethodInfo *g_mi_rt_set_pivot          = NULL;
static const MethodInfo *g_mi_rt_get_rect           = NULL;
static const MethodInfo *g_mi_tr_get_parent         = NULL;
static const MethodInfo *g_mi_tr_get_scale          = NULL;
static const MethodInfo *g_mi_tr_set_scale          = NULL;
static const MethodInfo *g_mi_beh_set_enabled       = NULL;
static const MethodInfo *g_mi_ec_get_rank           = NULL;
static const MethodInfo *g_mi_ent_get_class         = NULL;
static const MethodInfo *g_mi_ent_get_depot_resid   = NULL;
static const MethodInfo *g_mi_stats_get_entity      = NULL;
static const MethodInfo *g_mi_stats_get_max_hp      = NULL;
static const MethodInfo *g_mi_stats_set_max_hp      = NULL;
static const MethodInfo *g_mi_stats_get_cur_hp      = NULL;
static const MethodInfo *g_mi_stats_set_cur_hp      = NULL;
static const MethodInfo *g_mi_cstats_get_max_sh     = NULL;
static const MethodInfo *g_mi_cstats_set_max_sh     = NULL;
static const MethodInfo *g_mi_cstats_get_cur_sh     = NULL;
static const MethodInfo *g_mi_cstats_set_cur_sh     = NULL;
static const MethodInfo *g_mi_cstats_get_dmg        = NULL;
static const MethodInfo *g_mi_cstats_set_dmg        = NULL;
static const MethodInfo *g_mi_cstats_get_fr         = NULL;
static const MethodInfo *g_mi_cstats_set_fr         = NULL;
static const MethodInfo *g_mi_cstats_get_spd        = NULL;
static const MethodInfo *g_mi_cstats_set_spd        = NULL;
static const MethodInfo *g_mi_cstats_get_armor      = NULL;
static const MethodInfo *g_mi_cstats_set_armor      = NULL;
static const MethodInfo *g_mi_cstats_get_max_pl     = NULL;
static const MethodInfo *g_mi_cstats_set_max_pl     = NULL;
static const MethodInfo *g_mi_cstats_get_cur_pl     = NULL;
static const MethodInfo *g_mi_cstats_set_cur_pl     = NULL;
static const MethodInfo *g_mi_comp_get_transform    = NULL;
static const MethodInfo *g_mi_comp_get_component    = NULL;
static const MethodInfo *g_mi_hlg_get_spacing       = NULL;
static const MethodInfo *g_mi_hlg_set_spacing       = NULL;
static const MethodInfo *g_mi_layout_rebuild        = NULL;
static const MethodInfo *g_mi_depotsel_add          = NULL;
static const MethodInfo *g_mi_depotsel_validate     = NULL;
static const MethodInfo *g_mi_depotsel_save         = NULL;
static const MethodInfo *g_mi_tr_get_pos            = NULL;
static const MethodInfo *g_mi_chest_apply_visuals   = NULL;
static const MethodInfo *g_mi_chest_disable_minimap = NULL;
static const MethodInfo *g_mi_chest_override_active = NULL;

typedef const Il2CppType *(*fn_il2cpp_class_get_type_t)(Il2CppClass *klass);
typedef Il2CppObject *(*fn_il2cpp_type_get_object_t)(const Il2CppType *type);
static fn_il2cpp_class_get_type_t  g_fn_class_get_type  = NULL;
static fn_il2cpp_type_get_object_t g_fn_type_get_object = NULL;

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
static int32_t g_off_sysmsg_headline       = -1;
static int32_t g_off_sysmsg_desc           = -1;
static int32_t g_off_sysmsg_icon           = -1;
static int32_t g_off_sysmsg_msg_parent     = -1;
static int32_t g_off_unity_cached_ptr      = -1;
static int32_t g_off_ent_depot_resid       = -1;
static int32_t g_off_ent_class             = -1;
static int32_t g_off_gec_entity            = -1;
static int32_t g_off_mcs_amount            = -1;
static int32_t g_off_pdfgm_source          = -1;
static int32_t g_off_pdfgm_category        = -1;
static int32_t g_off_pdfgm_model           = -1;
static int32_t g_off_pdfgm_chance          = -1;
static int32_t g_off_cat_source            = -1;
static int32_t g_off_spawnitem_category    = -1;
static int32_t g_off_spawnitem_model       = -1;
static int32_t g_off_comp_entry_resid      = -1;
static int32_t g_off_comp_entry_occ        = -1;
static int32_t g_off_comp_stat_occ_entry   = -1;
static int32_t g_off_comp_tab_options      = -1;
static int32_t g_off_comp_tab_content_owner = -1;
static int32_t g_off_comp_ui_entries       = -1;
static int32_t g_off_s2const_slots         = -1;
static int32_t g_off_profile_active_mods   = -1;
static int32_t g_off_list_version          = -1;
static int32_t g_off_depotsel_list         = -1;
static int32_t g_off_ddm_loaded            = -1;
static int32_t g_off_ddm_available         = -1;
static int32_t g_off_depot_depot_id        = -1;
static int32_t g_off_depotsel_id           = -1;
static int32_t g_off_depotsel_selected     = -1;
static int32_t g_off_chest_is_active       = -1;
static int32_t g_off_chest_action_id       = -1;
static int32_t g_off_chest_config          = -1;
static int32_t g_off_chest_opened_by       = -1;
static int32_t g_off_chest_opened_local    = -1;
static int32_t g_off_chest_entity          = -1;
static int32_t g_off_chestcfg_resid        = -1;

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
typedef void (*fn_compendium_set_t)(Il2CppObject *self, Il2CppObject *compendiums_list, Il2CppObject *kv_store, const MethodInfo *mi);
typedef void (*fn_compendium_options_tab_init_t)(Il2CppObject *self, Il2CppObject *owner, const MethodInfo *mi);
typedef void (*fn_compendium_ui_show_t)(Il2CppObject *self, Il2CppObject *compendium, Il2CppObject *compendium_collection_ui, const MethodInfo *mi);
typedef void (*fn_compendium_entry_show_t)(Il2CppObject *self, Il2CppObject *entry, const MethodInfo *mi);
typedef double (*fn_compendium_stat_get_val_t)(Il2CppObject *self, const MethodInfo *mi);
typedef Il2CppObject *(*fn_obj0_t)(Il2CppObject *self, const MethodInfo *mi);
typedef void (*fn_void1_obj_t)(Il2CppObject *self, Il2CppObject *arg, const MethodInfo *mi);
typedef Il2CppObject *(*fn_static_obj0_t)(const MethodInfo *mi);
typedef void (*fn_chest_net_open_t)(Il2CppObject *self, int32_t entity_id, const MethodInfo *mi);
typedef void (*fn_chest_open_t)(Il2CppObject *self, Il2CppObject *opened_by, uint8_t is_network_trigger, const MethodInfo *mi);
typedef void (*fn_set_starting_rank_t)(Il2CppObject *self, int32_t rank, int32_t exp_in_rank, uint8_t is_player, const MethodInfo *mi);
typedef void (*fn_set_cur_rank_t)(Il2CppObject *self, int32_t new_rank, uint8_t force_update_actions, const MethodInfo *mi);
typedef void (*fn_void1_i32_t)(Il2CppObject *self, int32_t value, const MethodInfo *mi);
typedef void (*fn_void1_u8_t)(Il2CppObject *self, uint8_t value, const MethodInfo *mi);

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
static s2cp_hook_t g_hk_compendium_set;
static s2cp_hook_t g_hk_comp_options_tab_init;
static s2cp_hook_t g_hk_compendium_ui_show;
static s2cp_hook_t g_hk_comp_entry_show;
static s2cp_hook_t g_hk_comp_stat_occ_get;
static s2cp_hook_t g_hk_s2const_ctor;
static s2cp_hook_t g_hk_s2profile_init;
static s2cp_hook_t g_hk_lobby_init_mods;
static s2cp_hook_t g_hk_lobby_get_swappable;
static s2cp_hook_t g_hk_depot_update_sel;
static s2cp_hook_t g_hk_depot_init_save;
static s2cp_hook_t g_hk_lobby_get_loaded_depots;
static s2cp_hook_t g_hk_chest_init_comp;
static s2cp_hook_t g_hk_chest_on_active;
static s2cp_hook_t g_hk_chest_net_open;
static s2cp_hook_t g_hk_chest_open;
static s2cp_hook_t g_hk_entity_activate;
static s2cp_hook_t g_hk_entmgr_registered;
static s2cp_hook_t g_hk_entity_class_set_rank;
static s2cp_hook_t g_hk_entity_class_set_cur_rank;
static s2cp_hook_t g_hk_stats_set_plating;
static s2cp_hook_t g_hk_mod_shield_apply;
static s2cp_hook_t g_hk_pickup_drop_init;
static s2cp_hook_t g_hk_abstract_spawn_apply;

static fn_set_seed_t                orig_set_seed             = NULL;
static fn_sim_update_t              orig_sim_update           = NULL;
static fn_sim_update_t              orig_gm_update            = NULL;
static fn_on_entity_died_t          orig_roguelite_died       = NULL;
static fn_teleporter_triggered_t    orig_teleporter_triggered = NULL;
static fn_overheat_t                orig_overheat             = NULL;
static fn_void0_t                   orig_entmgr_start         = NULL;
static fn_void0_t                   orig_entmgr_destroy       = NULL;
static fn_void0_t                   orig_sysmsg_start         = NULL;
static fn_bool0_t                   orig_sysmsg_next          = NULL;
static fn_loca_update_str_t         orig_loca_update_str      = NULL;
static fn_terror_init_t             orig_terror_init          = NULL;
static fn_terror_prog_t             orig_terror_prog          = NULL;
static fn_compendium_set_t          orig_compendium_set       = NULL;
static fn_compendium_options_tab_init_t orig_comp_options_tab_init = NULL;
static fn_compendium_ui_show_t      orig_compendium_ui_show   = NULL;
static fn_compendium_entry_show_t   orig_comp_entry_show      = NULL;
static fn_compendium_stat_get_val_t orig_comp_stat_occ_get    = NULL;
static fn_void0_t                   orig_s2const_ctor         = NULL;
static fn_void0_t                   orig_s2profile_init       = NULL;
static fn_void0_t                   orig_lobby_init_mods      = NULL;
static fn_obj0_t                    orig_lobby_get_swappable  = NULL;
static fn_void1_obj_t               orig_depot_update_sel     = NULL;
static fn_void0_t                   orig_depot_init_save      = NULL;
static fn_static_obj0_t             orig_lobby_get_loaded_depots = NULL;
static fn_void1_obj_t               orig_chest_init_comp      = NULL;
static fn_void0_t                   orig_chest_on_active      = NULL;
static fn_chest_net_open_t          orig_chest_net_open       = NULL;
static fn_chest_open_t              orig_chest_open           = NULL;
static fn_void0_t                   orig_entity_activate      = NULL;
static fn_void1_obj_t               orig_entmgr_registered    = NULL;
static fn_set_starting_rank_t       orig_entity_class_set_rank = NULL;
static fn_set_cur_rank_t            orig_entity_class_set_cur_rank = NULL;
static fn_void1_i32_t               orig_stats_set_plating    = NULL;
static fn_void1_obj_t               orig_mod_shield_apply     = NULL;
static fn_void1_obj_t               orig_pickup_drop_init     = NULL;
static fn_void1_u8_t                orig_abstract_spawn_apply = NULL;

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

static float read_f32_at(Il2CppObject *obj, int32_t off) {
    if (!obj || off < 0) return 0.0f;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(float))) return 0.0f;
    return *(const float *)p;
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
    if (!list || (g_off_list_items >= 0 && g_off_list_size >= 0 && g_off_list_version >= 0)) return;
    Il2CppClass *lcls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(list) : NULL;
    if (lcls) {
        if (g_off_list_items < 0)   g_off_list_items   = s2cp_il2cpp_get_field_offset(lcls, "_items");
        if (g_off_list_size < 0)    g_off_list_size    = s2cp_il2cpp_get_field_offset(lcls, "_size");
        if (g_off_list_version < 0) g_off_list_version = s2cp_il2cpp_get_field_offset(lcls, "_version");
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

static Il2CppObject *get_active_player_profile_obj(void);
static bool is_class_or_subclass(Il2CppClass *cls, Il2CppClass *base);

static bool extract_s2cp_mod_subid_from_item(Il2CppObject *item, int32_t *out_subid) {
    if (!item || !out_subid || !s2cp_is_readable_ptr(item, 24u)) {
        return false;
    }
    if (read_depot_resource_subid(item, 777001LL, 1001, out_subid)) {
        return true;
    }
    Il2CppClass *icls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(item) : NULL;
    if (g_off_diffcfg_resid >= 0 && (!icls || !g_cls_diff_mod_cfg || is_class_or_subclass(icls, g_cls_diff_mod_cfg))) {
        Il2CppObject *rid = read_ptr_at(item, g_off_diffcfg_resid);
        if (rid && read_depot_resource_subid(rid, 777001LL, 1001, out_subid)) {
            return true;
        }
    }
    if (icls) {
        static const char *const k_res_fields[] = {
            "ResourceID", "<ResourceID>k__BackingField", "_resourceID", "DepotResourceID"
        };
        for (size_t i = 0u; i < sizeof(k_res_fields) / sizeof(k_res_fields[0]); ++i) {
            int32_t off = s2cp_il2cpp_get_field_offset(icls, k_res_fields[i]);
            if (off >= 0) {
                Il2CppObject *rid = read_ptr_at(item, off);
                if (rid && read_depot_resource_subid(rid, 777001LL, 1001, out_subid)) {
                    return true;
                }
            }
        }
        static const char *const k_cfg_fields[] = {
            "SourceConfiguration", "<SourceConfiguration>k__BackingField", "_sourceConfiguration",
            "Configuration", "<Configuration>k__BackingField", "Config", "_config"
        };
        for (size_t i = 0u; i < sizeof(k_cfg_fields) / sizeof(k_cfg_fields[0]); ++i) {
            int32_t off = s2cp_il2cpp_get_field_offset(icls, k_cfg_fields[i]);
            if (off >= 0) {
                Il2CppObject *cfg = read_ptr_at(item, off);
                if (cfg && s2cp_is_readable_ptr(cfg, 32u)) {
                    if (g_off_diffcfg_resid >= 0) {
                        Il2CppObject *rid = read_ptr_at(cfg, g_off_diffcfg_resid);
                        if (rid && read_depot_resource_subid(rid, 777001LL, 1001, out_subid)) {
                            return true;
                        }
                    }
                    Il2CppClass *ccls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(cfg) : NULL;
                    int32_t roff = ccls ? s2cp_il2cpp_get_field_offset(ccls, "ResourceID") : -1;
                    if (roff >= 0) {
                        Il2CppObject *rid = read_ptr_at(cfg, roff);
                        if (rid && read_depot_resource_subid(rid, 777001LL, 1001, out_subid)) {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

static bool read_active_mods_from_il2cpp(uint64_t *out_lo,
                                         uint64_t *out_hi,
                                         uint8_t *out_slot_count) {
    if (out_lo) *out_lo = 0ULL;
    if (out_hi) *out_hi = 0ULL;
    if (out_slot_count) *out_slot_count = 0u;

    if (!g_il2cpp.ready) {
        return false;
    }

    uint64_t mask       = 0ULL;
    uint64_t mask_hi    = 0ULL;
    uint32_t slot_count = 0u;
    uint32_t camp_cnt   = 0u;
    uint32_t prof_cnt   = 0u;
    bool     valid      = false;

    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        Il2CppObject *gm = g_active_gamemode;
        if (gm && s2cp_is_readable_ptr(gm, 64u) &&
            g_off_gm_campaign >= 0 && g_off_camp_diff_mods >= 0) {
            Il2CppObject *camp = read_ptr_at(gm, g_off_gm_campaign);
            if (camp && s2cp_is_readable_ptr(camp, 32u)) {
                Il2CppObject *mods = read_ptr_at(camp, g_off_camp_diff_mods);
                if (mods && s2cp_is_readable_ptr(mods, 32u)) {
                    Il2CppObject **elems = NULL;
                    uint32_t limit = 0u;
                    Il2CppClass *mcls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(mods) : NULL;
                    const char *mcname = (mcls && g_il2cpp.class_get_name) ? g_il2cpp.class_get_name(mcls) : NULL;
                    if (mcname && strstr(mcname, "[]") != NULL) {
                        elems = (Il2CppObject **)s2cp_il2cpp_get_array_data((Il2CppArray *)mods, &limit);
                        valid = true;
                    } else {
                        ensure_list_offsets(mods);
                        if (g_off_list_items >= 0 && g_off_list_size >= 0) {
                            int32_t cnt = read_i32_at(mods, g_off_list_size);
                            Il2CppArray *arr = (Il2CppArray *)read_ptr_at(mods, g_off_list_items);
                            valid = true;
                            if (arr && cnt > 0) {
                                uint32_t cap = 0u;
                                elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
                                limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
                            }
                        }
                    }

                    if (valid && elems && limit > 0u) {
                        camp_cnt = limit;
                        for (uint32_t i = 0u; i < limit; ++i) {
                            Il2CppObject *item = elems[i];
                            if (!item || !s2cp_is_readable_ptr(item, 24u)) continue;

                            if (slot_count < 6u) {
                                ++slot_count;
                            }

                            int32_t sub_id = 0;
                            if (extract_s2cp_mod_subid_from_item(item, &sub_id)) {
                                if (sub_id >= S2CP_MOD_SUBID_BASE && sub_id <= S2CP_MOD_SUBID_MAX) {
                                    mask |= S2CP_MOD_BIT(sub_id);
                                } else if (sub_id >= S2CP_MOD_HI_SUBID_BASE && sub_id <= S2CP_MOD_HI_SUBID_MAX) {
                                    mask_hi |= S2CP_MOD_HI_BIT(sub_id);
                                }
                            }
                        }
                    }
                }
            }
        }

        /* Also scan S2PlayerProfile.ActiveDifficultyModifiers on Host/Solo (where lobby-selected
         * Depot 777001_1001 modifiers like Chaos Protocol 203 & Quiet Sector 269 are stored). */
        if ((!s2cp_net_is_multiplayer() || s2cp_net_is_host()) && g_off_profile_active_mods >= 0) {
            Il2CppObject *prof = get_active_player_profile_obj();
            if (prof && s2cp_is_readable_ptr(prof, (size_t)g_off_profile_active_mods + sizeof(void *))) {
                Il2CppArray *parr = (Il2CppArray *)read_ptr_at(prof, g_off_profile_active_mods);
                if (parr) {
                    uint32_t plen = 0u;
                    Il2CppObject **pelems = (Il2CppObject **)s2cp_il2cpp_get_array_data(parr, &plen);
                    if (pelems && plen > 0u) {
                        valid = true;
                        uint32_t lim = (plen > 16u) ? 16u : plen;
                        for (uint32_t i = 0u; i < lim; ++i) {
                            Il2CppObject *item = pelems[i];
                            if (!item || !s2cp_is_readable_ptr(item, 24u)) continue;
                            ++prof_cnt;
                            int32_t sub_id = 0;
                            if (extract_s2cp_mod_subid_from_item(item, &sub_id)) {
                                if (sub_id >= S2CP_MOD_SUBID_BASE && sub_id <= S2CP_MOD_SUBID_MAX) {
                                    mask |= S2CP_MOD_BIT(sub_id);
                                } else if (sub_id >= S2CP_MOD_HI_SUBID_BASE && sub_id <= S2CP_MOD_HI_SUBID_MAX) {
                                    mask_hi |= S2CP_MOD_HI_BIT(sub_id);
                                }
                            }
                        }
                    }
                }
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        valid   = false;
        mask    = 0ULL;
        mask_hi = 0ULL;
        slot_count = 0u;
    }

    if (valid && !g_mod_scan_logged) {
        g_mod_scan_logged = true;
        s2cp_log(1, "Active mod scan: camp_cnt=%u prof_cnt=%u lo=0x%016llX hi=0x%016llX (chaos=%d, quiet=%d)",
                 (unsigned)camp_cnt, (unsigned)prof_cnt,
                 (unsigned long long)mask, (unsigned long long)mask_hi,
                 (mask & S2CP_MOD_BIT_CHAOS_PROTOCOL) ? 1 : 0,
                 (mask_hi & S2CP_MOD_HI_BIT_QUIET_SECTOR) ? 1 : 0);
    }

    if (out_lo) *out_lo = mask;
    if (out_hi) *out_hi = mask_hi;
    if (out_slot_count) *out_slot_count = (uint8_t)slot_count;
    return valid;
}

static uint64_t refresh_active_mod_mask_cached(uint64_t now_ms) {
    bool should_refresh = false;
    uint64_t cached = 0ULL;

    EnterCriticalSection(&g_gp_cs);
    cached = g_active_mod_mask;
    if (g_mods_cached_for_floor) {
        if ((now_ms - g_mods_last_refresh_ms) >= 5000ULL) {
            should_refresh = true;
        }
    } else {
        if (g_mods_poll_frames == 0u || (g_mods_poll_frames % 60u) == 0u) {
            should_refresh = true;
        }
        ++g_mods_poll_frames;
    }
    LeaveCriticalSection(&g_gp_cs);

    if (!should_refresh) {
        return cached;
    }

    uint64_t mask    = 0ULL;
    uint64_t mask_hi = 0ULL;
    bool ok = read_active_mods_from_il2cpp(&mask, &mask_hi, NULL);
    bool should_log = false;

    EnterCriticalSection(&g_gp_cs);
    if (ok) {
        g_mods_cached_for_floor = true;
        g_mods_last_refresh_ms  = now_ms;
        g_active_mod_mask       = mask;
        g_active_mod_mask_hi    = mask_hi;
        if (mask != g_last_logged_mod_mask || mask_hi != g_last_logged_mod_mask_hi) {
            g_last_logged_mod_mask    = mask;
            g_last_logged_mod_mask_hi = mask_hi;
            should_log = true;
        }
        cached = mask;
    }
    LeaveCriticalSection(&g_gp_cs);

    if (should_log) {
        s2cp_log(1, "Active Depot 777001_1001 modifier mask updated: lo=0x%016llX hi=0x%016llX (chaos=%d, quiet=%d)",
                 (unsigned long long)mask,
                 (unsigned long long)mask_hi,
                 (mask & S2CP_MOD_BIT_CHAOS_PROTOCOL) ? 1 : 0,
                 (mask_hi & S2CP_MOD_HI_BIT_QUIET_SECTOR) ? 1 : 0);
    }
    return cached;
}

static bool is_chaos_protocol_active(void) {
    return (g_active_mod_mask & S2CP_MOD_BIT_CHAOS_PROTOCOL) != 0ULL;
}

static bool is_quiet_sector_active(void) {
    return (g_active_mod_mask_hi & S2CP_MOD_HI_BIT_QUIET_SECTOR) != 0ULL;
}

static bool is_rival_squad_mod_active(void) {
    return (g_active_mod_mask_hi & S2CP_MOD_HI_BIT_RIVAL_SQUAD) != 0ULL;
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
        } else if (!g_floor_cleared && !is_quiet_sector_active()) {
            if (g_recent_spawn_grace_sec > 0.0f) {
                g_recent_spawn_grace_sec -= step_dt;
                if (g_recent_spawn_grace_sec < 0.0f) g_recent_spawn_grace_sec = 0.0f;
            }

            float effective_entry_delay = (g_director.entry_delay_sec <= 0.0f)
                ? 0.0f
                : (snap->chaos_protocol_active
                       ? fmaxf(fminf(g_director.entry_delay_sec, 10.0f), g_director.entry_delay_sec * 0.6f)
                       : g_director.entry_delay_sec);

            bool director_needs_hostile_scan =
                (g_director.level_time_sec >= effective_entry_delay) &&
                (g_director.global_cooldown_remaining <= 3.0f);

            if (director_needs_hostile_scan) {
                g_hostile_scan_accum_sec += step_dt;
                if (g_hostile_scan_accum_sec >= 0.50f) {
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
            }

            if (!g_floor_cleared && g_last_living_hostiles == 0 && g_saw_hostile_enemy) {
                snap->suspend_triggers = true;
            }
        }
    }

    if (is_quiet_sector_active()) {
        snap->suspend_triggers = true;
        if (!g_quiet_sector_logged) {
            g_quiet_sector_logged = true;
            s2cp_log(1, "Quiet Sector modifier active (777001_1001_269); sector events disabled for this run");
        }
    }

    g_last_suspend_triggers = snap->suspend_triggers;
    snap->floor_cleared     = g_floor_cleared;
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

static bool apply_depot_action_to_entity(uint32_t sub_id, Il2CppObject *entity);

static Il2CppObject *get_local_player_entity_for_hud(void) {
    Il2CppObject *em = g_entity_mgr;
    if (em && g_mi_get_local_player && s2cp_is_readable_ptr(em, 32u)) {
        bool ok = false;
        Il2CppObject *lp = s2cp_il2cpp_invoke_safe(g_mi_get_local_player, em, NULL, &ok);
        if (ok && lp && s2cp_is_readable_ptr(lp, 32u)) {
            return lp;
        }
    }
    return NULL;
}

static void enqueue_hud_banner_text(const char *title_en,
                                    const char *desc_en,
                                    const char *title_ru,
                                    const char *desc_ru) {
    bool ru = use_russian_ui();
    const char *title = ru ? title_ru : title_en;
    const char *desc  = ru ? desc_ru  : desc_en;

    /* Native right-side card (identical to Upgrade Kit / Stat Upgrade toast) via ShowFeedbackPanel Action 990. */
    if (g_cfg.hud_banner_right) {
        Il2CppObject *lp = get_local_player_entity_for_hud();
        if (lp) {
            EnterCriticalSection(&g_gp_cs);
            if (g_fb_queue_count < S2CP_FB_QUEUE_CAP) {
                size_t slot = (g_fb_queue_head + g_fb_queue_count) % S2CP_FB_QUEUE_CAP;
                snprintf(g_fb_queue[slot].title, sizeof(g_fb_queue[slot].title), "%s", title ? title : "");
                snprintf(g_fb_queue[slot].desc,  sizeof(g_fb_queue[slot].desc),  "%s", desc  ? desc  : "");
                g_fb_queue[slot].is_ru = ru;
                ++g_fb_queue_count;
            }
            LeaveCriticalSection(&g_gp_cs);

            if (apply_depot_action_to_entity(990u, lp)) {
                s2cp_log(1, "HUD right feedback panel triggered (ru=%d): \"%s\" — \"%s\"",
                         ru ? 1 : 0, title ? title : "", desc ? desc : "");
                return;
            }
            EnterCriticalSection(&g_gp_cs);
            if (g_fb_queue_count > 0u) {
                --g_fb_queue_count;
            }
            LeaveCriticalSection(&g_gp_cs);
        }
    }

    if (!g_sys_msg_mgr || !g_mi_sysmsg_add ||
        !s2cp_is_readable_ptr(g_sys_msg_mgr, 64u)) {
        return;
    }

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

static void enqueue_hud_banner(const s2cp_event_info_t *info) {
    if (!info) {
        return;
    }
    enqueue_hud_banner_text(info->title_en, info->desc_en, info->title_ru, info->desc_ru);
}

static void show_rival_hud_banner(const s2cp_rival_event_t *evt) {
    if (!evt || evt->squad_size < 1u || evt->squad_size > S2CP_RIVAL_MAX_SQUAD) {
        return;
    }

    char title_en[128];
    char title_ru[128];
    char desc_en[256];
    char desc_ru[256];
    uint16_t bounty = (evt->bounty_credits > 0u)
                          ? evt->bounty_credits
                          : s2cp_rival_bounty_credits(evt->floor_tier, evt->squad_size);

    if (evt->event_kind == (uint8_t)S2CP_RIVAL_EVENT_EXPIRED) {
        snprintf(title_en, sizeof(title_en), "CONTRACT EXPIRED");
        snprintf(title_ru, sizeof(title_ru),
                 "\xD0\x9A\xD0\x9E\xD0\x9D\xD0\xA2\xD0\xA0\xD0\x90\xD0\x9A\xD0\xA2 \xD0\x98\xD0\xA1\xD0\xA2\xD0\x81\xD0\x9A");
        snprintf(desc_en, sizeof(desc_en), "Squad skipped before teleport. No penalty.");
        snprintf(desc_ru, sizeof(desc_ru),
                 "\xD0\x9E\xD1\x82\xD1\x80\xD1\x8F\xD0\xB4 \xD0\xBF\xD1\x80\xD0\xBE\xD0\xBF\xD1\x83\xD1\x89\xD0\xB5\xD0\xBD \xD0\xB4\xD0\xBE \xD1\x82\xD0\xB5\xD0\xBB\xD0\xB5\xD0\xBF\xD0\xBE\xD1\x80\xD1\x82\xD0\xB0. \xD0\x91\xD0\xB5\xD0\xB7 \xD1\x88\xD1\x82\xD1\x80\xD0\xB0\xD1\x84\xD0\xB0.");
        enqueue_hud_banner_text(title_en, desc_en, title_ru, desc_ru);
        return;
    }

    if (evt->event_kind == (uint8_t)S2CP_RIVAL_EVENT_ELIMINATED) {
        snprintf(title_en, sizeof(title_en), "CONTRACT COMPLETED");
        snprintf(title_ru, sizeof(title_ru),
                 "\xD0\x9A\xD0\x9E\xD0\x9D\xD0\xA2\xD0\xA0\xD0\x90\xD0\x9A\xD0\xA2 \xD0\x92\xD0\xAB\xD0\x9F\xD0\x9E\xD0\x9B\xD0\x9D\xD0\x95\xD0\x9D");
        snprintf(desc_en, sizeof(desc_en), "Bounty paid: +%u Credits each.", (unsigned)bounty);
        snprintf(desc_ru, sizeof(desc_ru),
                 "\xD0\x9D\xD0\xB0\xD0\xB3\xD1\x80\xD0\xB0\xD0\xB4\xD0\xB0: +%u \xD0\xBA\xD1\x80\xD0\xB5\xD0\xB4\xD0\xB8\xD1\x82\xD0\xBE\xD0\xB2 \xD0\xBA\xD0\xB0\xD0\xB6\xD0\xB4\xD0\xBE\xD0\xBC\xD1\x83.",
                 (unsigned)bounty);
        enqueue_hud_banner_text(title_en, desc_en, title_ru, desc_ru);
        return;
    }

    char roles_en[112] = "";
    char roles_ru[128] = "";
    char perks_en[96]  = "";
    char perks_ru[128] = "";
    uint32_t seen_perks = 0u;
    size_t perk_shown = 0u;

    for (uint8_t i = 0u; i < evt->squad_size && i < S2CP_RIVAL_MAX_SQUAD; ++i) {
        uint8_t r = (evt->roles[i] < S2CP_RIVAL_ROLE_COUNT) ? evt->roles[i] : 0u;
        size_t len_en = strlen(roles_en);
        snprintf(roles_en + len_en, sizeof(roles_en) - len_en, "%s%s",
                 (i > 0u) ? ", " : "", kRivalRoles[r].name_en);
        size_t len_ru = strlen(roles_ru);
        snprintf(roles_ru + len_ru, sizeof(roles_ru) - len_ru, "%s%s",
                 (i > 0u) ? ", " : "", kRivalRoles[r].name_ru);

        const uint8_t slot_perks[2] = {
            (evt->perks_a[i] < S2CP_RIVAL_PERK_COUNT) ? evt->perks_a[i] : 0u,
            evt->perks_b[i]
        };
        for (size_t k = 0u; k < 2u; ++k) {
            uint8_t p = slot_perks[k];
            if (p >= S2CP_RIVAL_PERK_COUNT) {
                continue;
            }
            if (perk_shown < 3u && (seen_perks & (1u << p)) == 0u) {
                seen_perks |= (1u << p);
                size_t plen_en = strlen(perks_en);
                snprintf(perks_en + plen_en, sizeof(perks_en) - plen_en, "%s%s",
                         (perk_shown > 0u) ? ", " : "", kRivalPerks[p].name_en);
                size_t plen_ru = strlen(perks_ru);
                snprintf(perks_ru + plen_ru, sizeof(perks_ru) - plen_ru, "%s%s",
                         (perk_shown > 0u) ? ", " : "", kRivalPerks[p].name_ru);
                ++perk_shown;
            }
        }
    }

    snprintf(title_en, sizeof(title_en), "JUDGE CONTRACT (%u)", (unsigned)evt->squad_size);
    snprintf(title_ru, sizeof(title_ru),
             "\xD0\x9A\xD0\x9E\xD0\x9D\xD0\xA2\xD0\xA0\xD0\x90\xD0\x9A\xD0\xA2 \xD0\xA1\xD0\xA3\xD0\x94\xD0\xAC\xD0\x98 (%u)",
             (unsigned)evt->squad_size);
    snprintf(desc_en, sizeof(desc_en), "%s advancing. Gear: %s. Bounty: +%u Credits.",
             roles_en, perks_en, (unsigned)bounty);
    snprintf(desc_ru, sizeof(desc_ru),
             "%s \xD0\xBD\xD0\xB0 \xD0\xBF\xD0\xBE\xD0\xB4\xD1\x85\xD0\xBE\xD0\xB4\xD0\xB5. \xD0\x9C\xD0\xBE\xD0\xB4\xD1\x83\xD0\xBB\xD0\xB8: %s. \xD0\x9D\xD0\xB0\xD0\xB3\xD1\x80\xD0\xB0\xD0\xB4\xD0\xB0: +%u \xD0\xBA\xD1\x80\xD0\xB5\xD0\xB4\xD0\xB8\xD1\x82\xD0\xBE\xD0\xB2.",
             roles_ru, perks_ru, (unsigned)bounty);
    enqueue_hud_banner_text(title_en, desc_en, title_ru, desc_ru);
}

static void complete_rival_squad_elimination_host(void) {
    s2cp_rival_event_t evt;
    uint32_t bounty_act_id = 0u;
    memset(&evt, 0, sizeof(evt));

    EnterCriticalSection(&g_gp_cs);
    if (!g_rival_active || g_teleporter_triggered || g_rival_expired || g_rival_bounty_paid) {
        LeaveCriticalSection(&g_gp_cs);
        return;
    }
    g_rival_active         = false;
    g_rival_bounty_paid    = true;
    g_rival_arm_window_sec = 0.0f;

    uint8_t sq = (g_rival_squad_size >= 1u && g_rival_squad_size <= S2CP_RIVAL_MAX_SQUAD)
                     ? g_rival_squad_size : 1u;
    uint8_t tier = (g_rival_floor_tier >= 1u && g_rival_floor_tier <= 3u)
                       ? g_rival_floor_tier : s2cp_rival_floor_to_tier(g_floor_index);
    uint8_t mod_cnt = (g_rival_module_count >= 1u && g_rival_module_count <= 2u)
                          ? g_rival_module_count : 1u;
    uint16_t bounty_credits = (g_rival_bounty_credits > 0u)
                                  ? g_rival_bounty_credits
                                  : s2cp_rival_bounty_credits(tier, sq);
    bounty_act_id = (g_rival_bounty_action_id >= 1081u && g_rival_bounty_action_id <= 1092u)
                        ? g_rival_bounty_action_id
                        : s2cp_rival_bounty_action_id(tier, sq);

    evt.level_seed     = g_level_seed;
    evt.event_kind     = (uint8_t)S2CP_RIVAL_EVENT_ELIMINATED;
    evt.squad_size     = sq;
    evt.floor_tier     = tier;
    evt.module_count   = mod_cnt;
    evt.bounty_credits = bounty_credits;
    for (uint8_t i = 0u; i < sq; ++i) {
        evt.roles[i]   = g_rival_slots[i].role;
        evt.perks_a[i] = g_rival_slots[i].perk_a;
        evt.perks_b[i] = (g_rival_slots[i].perk_b == S2CP_RIVAL_PERK_NONE)
                             ? (uint8_t)S2CP_RIVAL_PERK_NONE_WIRE
                             : g_rival_slots[i].perk_b;
        evt.weapons[i] = g_rival_slots[i].weapon_idx;
    }
    LeaveCriticalSection(&g_gp_cs);

    Il2CppObject *players[8];
    size_t pcount = collect_players(players);
    size_t rewarded = 0u;
    for (size_t i = 0u; i < pcount; ++i) {
        Il2CppObject *st = read_ptr_at(players[i], g_off_ent_stats);
        if (get_stats_health_pct(st) > 0.01f) {
            if (apply_depot_action_to_entity(bounty_act_id, players[i])) {
                ++rewarded;
            }
        }
    }
    show_rival_hud_banner(&evt);
    if (s2cp_net_is_multiplayer() && s2cp_net_is_host()) {
        (void)s2cp_net_broadcast_rival_event(&evt);
    }
    s2cp_log(1, "Judge Contract eliminated: bounty 777001_1001_%u (+%u Credits) granted to %zu/%zu living players",
             (unsigned)bounty_act_id, (unsigned)evt.bounty_credits, rewarded, pcount);
}

static void drain_remote_rival_events(void) {
    bool has_pending = false;
    EnterCriticalSection(&g_gp_cs);
    has_pending = (g_pending_remote_rival_count > 0u);
    LeaveCriticalSection(&g_gp_cs);
    if (!has_pending) {
        return;
    }

    if (s2cp_net_is_multiplayer() && !s2cp_net_is_host()) {
        bool hud_ready = g_cfg.hud_banner_right
                             ? (get_local_player_entity_for_hud() != NULL)
                             : (g_sys_msg_mgr != NULL);
        if (!hud_ready) {
            return;
        }
    }

    s2cp_rival_event_t batch[S2CP_PENDING_REMOTE_CAP];
    size_t n = 0u;

    EnterCriticalSection(&g_gp_cs);
    if (g_pending_remote_rival_count > 0u) {
        n = g_pending_remote_rival_count;
        memcpy(batch, g_pending_remote_rivals, n * sizeof(s2cp_rival_event_t));
        g_pending_remote_rival_count = 0u;
    }
    LeaveCriticalSection(&g_gp_cs);

    if (n == 0u) return;
    uint64_t now_ms = s2cp_now_ms();
    for (size_t i = 0u; i < n; ++i) {
        const s2cp_rival_event_t *re = &batch[i];
        bool dup = false;
        EnterCriticalSection(&g_gp_cs);
        if (g_has_last_client_rival_evt &&
            (now_ms >= g_last_client_rival_ms && (now_ms - g_last_client_rival_ms) < 10000ULL) &&
            memcmp(&g_last_client_rival_evt, re, sizeof(*re)) == 0) {
            dup = true;
        } else {
            g_last_client_rival_evt     = *re;
            g_last_client_rival_ms      = now_ms;
            g_has_last_client_rival_evt = true;
        }
        LeaveCriticalSection(&g_gp_cs);
        if (!dup) {
            show_rival_hud_banner(re);
            s2cp_log(1, "Client processed remote Judge Contract event (kind=%u squad=%u tier=%u bounty=%u seed=%u)",
                     (unsigned)re->event_kind, (unsigned)re->squad_size,
                     (unsigned)re->floor_tier, (unsigned)re->bounty_credits,
                     (unsigned)re->level_seed);
        }
    }
}

static void step_host_rival_squad_director(float step_dt, const s2cp_game_snapshot_t *snap) {
    if (s2cp_net_is_multiplayer() && !s2cp_net_is_host()) {
        return;
    }
    if (!snap || g_cfg.vanilla_balance || !g_cfg.enable_rival_squad) {
        return;
    }

    /* Advance arming window if a contract squad was recently deployed. */
    bool check_post_arm_clear = false;
    bool arm_expired_empty    = false;
    EnterCriticalSection(&g_gp_cs);
    if (g_rival_active && g_rival_arm_window_sec > 0.0f) {
        g_rival_arm_window_sec -= step_dt;
        if (g_rival_arm_window_sec <= 0.0f) {
            g_rival_arm_window_sec = 0.0f;
            uint8_t armed_n = 0u;
            uint8_t dead_n  = 0u;
            for (uint8_t i = 0u; i < g_rival_squad_size && i < S2CP_RIVAL_MAX_SQUAD; ++i) {
                if (g_rival_slots[i].armed) {
                    ++armed_n;
                    if (g_rival_slots[i].dead) ++dead_n;
                }
            }
            if (armed_n == 0u) {
                g_rival_active = false;
                arm_expired_empty = true;
            } else if (dead_n == armed_n && !g_teleporter_triggered && !g_rival_expired && !g_rival_bounty_paid) {
                check_post_arm_clear = true;
            }
        }
    }
    LeaveCriticalSection(&g_gp_cs);

    if (arm_expired_empty) {
        s2cp_log(1, "Judge Contract arming window expired with 0 matched spawns; contract closed for this floor");
    }
    if (check_post_arm_clear) {
        complete_rival_squad_elimination_host();
        return;
    }

    /* Strict once-per-floor gating: ONLY when modifier 270 is active, not Quiet Sector,
     * not cleared/teleporter/suspended, past floor entry delay, with living hostiles on the floor. */
    if (!is_rival_squad_mod_active() || is_quiet_sector_active() ||
        g_floor_cleared || g_teleporter_triggered || snap->suspend_triggers) {
        return;
    }

    bool already_handled = false;
    EnterCriticalSection(&g_gp_cs);
    already_handled = (g_rival_spawned_this_floor || g_rival_active || g_rival_bounty_paid || g_rival_expired);
    LeaveCriticalSection(&g_gp_cs);
    if (already_handled) {
        return;
    }

    float effective_entry_delay = (g_director.entry_delay_sec <= 0.0f)
        ? 0.0f
        : (snap->chaos_protocol_active
               ? fmaxf(fminf(g_director.entry_delay_sec, 10.0f), g_director.entry_delay_sec * 0.6f)
               : g_director.entry_delay_sec);
    if (g_director.level_time_sec < effective_entry_delay) {
        return;
    }

    /* Confirm living hostiles > 0 (poll at 1 Hz if EventDirector hasn't scanned recently). */
    int32_t living_hostiles = g_last_living_hostiles;
    g_rival_hostile_poll_sec += step_dt;
    if (living_hostiles <= 0 || g_rival_hostile_poll_sec >= 1.0f) {
        g_rival_hostile_poll_sec = 0.0f;
        Il2CppObject *players[8];
        size_t pcount = collect_players(players);
        int32_t scanned = count_living_hostile_enemies(players, pcount);
        if (scanned >= 0) {
            living_hostiles = scanned;
            g_last_living_hostiles = scanned;
            if (scanned > 0) {
                g_saw_hostile_enemy = true;
            }
        }
    }
    if (living_hostiles <= 0) {
        return;
    }

    Il2CppObject *players[8];
    size_t pcount = collect_players(players);
    Il2CppObject *primary = (pcount > 0u) ? players[0] : NULL;
    if (snap->primary_target_entity_id != 0u && g_entity_mgr && g_mi_get_entity_by_id) {
        int32_t peid = (int32_t)snap->primary_target_entity_id;
        void *args[1] = { &peid };
        bool ok = false;
        Il2CppObject *found = s2cp_il2cpp_invoke_safe(g_mi_get_entity_by_id, g_entity_mgr, args, &ok);
        if (ok && found && s2cp_is_readable_ptr(found, 32u)) {
            primary = found;
        }
    }
    if (!primary) {
        return;
    }

    uint32_t living_players = (snap->living_player_count > 0u)
                                  ? (uint32_t)snap->living_player_count
                                  : ((pcount > 0u) ? (uint32_t)pcount : 1u);

    s2cp_rival_contract_plan_t plan;
    s2cp_rival_event_t evt;
    memset(&evt, 0, sizeof(evt));

    EnterCriticalSection(&g_gp_cs);
    if (g_rival_spawned_this_floor || g_rival_active || g_rival_bounty_paid || g_rival_expired) {
        LeaveCriticalSection(&g_gp_cs);
        return;
    }
    s2cp_rival_roll_contract(&g_rival_rng_state, g_floor_index, living_players, &plan);

    memset(g_rival_slots, 0, sizeof(g_rival_slots));
    g_rival_spawned_this_floor = true;
    g_rival_active             = true;
    g_rival_bounty_paid        = false;
    g_rival_expired            = false;
    g_rival_arm_window_sec     = 8.0f;
    if (g_recent_spawn_grace_sec < 12.0f) {
        g_recent_spawn_grace_sec = 12.0f;
    }

    g_rival_squad_size       = plan.squad_size;
    g_rival_floor_tier       = plan.floor_tier;
    g_rival_module_count     = plan.module_count;
    g_rival_bounty_credits   = plan.bounty_credits;
    g_rival_bounty_action_id = plan.bounty_action_id;
    g_rival_hp_bonus_mod     = plan.hp_bonus_mod;

    evt.level_seed     = g_level_seed;
    evt.event_kind     = (uint8_t)S2CP_RIVAL_EVENT_DEPLOYED;
    evt.squad_size     = plan.squad_size;
    evt.floor_tier     = plan.floor_tier;
    evt.module_count   = plan.module_count;
    evt.bounty_credits = plan.bounty_credits;

    for (uint8_t i = 0u; i < plan.squad_size && i < S2CP_RIVAL_MAX_SQUAD; ++i) {
        g_rival_slots[i].role       = plan.roles[i];
        g_rival_slots[i].perk_a     = plan.perks_a[i];
        g_rival_slots[i].perk_b     = plan.perks_b[i];
        g_rival_slots[i].weapon_idx = plan.weapons[i];

        evt.roles[i]   = plan.roles[i];
        evt.perks_a[i] = plan.perks_a[i];
        evt.perks_b[i] = (plan.perks_b[i] == S2CP_RIVAL_PERK_NONE)
                             ? (uint8_t)S2CP_RIVAL_PERK_NONE_WIRE
                             : plan.perks_b[i];
        evt.weapons[i] = plan.weapons[i];
    }
    LeaveCriticalSection(&g_gp_cs);

    uint8_t triggered = 0u;
    for (uint8_t i = 0u; i < plan.squad_size && i < S2CP_RIVAL_MAX_SQUAD; ++i) {
        uint32_t act_id = S2CP_RIVAL_TRIGGER_ACT_BASE + (uint32_t)evt.roles[i];
        if (apply_depot_action_to_entity(act_id, primary)) {
            ++triggered;
        }
    }

    if (triggered == 0u) {
        EnterCriticalSection(&g_gp_cs);
        g_rival_active = false;
        g_rival_arm_window_sec = 0.0f;
        LeaveCriticalSection(&g_gp_cs);
        s2cp_log(1, "WARN: Judge Contract deploy failed to trigger any 1011..1018 wave action");
        return;
    }

    show_rival_hud_banner(&evt);
    if (s2cp_net_is_multiplayer() && s2cp_net_is_host()) {
        (void)s2cp_net_broadcast_rival_event(&evt);
    }
    s2cp_log(1, "Judge Contract deployed (floor=%u tier=%u size=%u/%u mods=%u bounty=%u[act=%u] triggered=%u roles=%u,%u,%u,%u)",
             (unsigned)g_floor_index, (unsigned)plan.floor_tier,
             (unsigned)plan.squad_size, (unsigned)living_players,
             (unsigned)plan.module_count, (unsigned)plan.bounty_credits,
             (unsigned)plan.bounty_action_id, (unsigned)triggered,
             (unsigned)evt.roles[0], (unsigned)evt.roles[1],
             (unsigned)evt.roles[2], (unsigned)evt.roles[3]);
}

/* ---------------- R5: Data Chest Skin Reuse (Buff/Stat Chest + Single-Trigger Mimic) ---------------- */

static void show_chest_hud_banner(uint8_t kind, uint8_t variant) {
    if (kind == (uint8_t)S2CP_CHEST_MIMIC) {
        enqueue_hud_banner_text(S2CP_MIMIC_TITLE_EN, S2CP_MIMIC_DESC_EN,
                                S2CP_MIMIC_TITLE_RU, S2CP_MIMIC_DESC_RU);
    } else if (kind == (uint8_t)S2CP_CHEST_BUFF_STAT) {
        uint8_t idx = (uint8_t)(variant % S2CP_CHEST_BUFF_COUNT);
        enqueue_hud_banner_text(S2CP_BUFF_TITLE_EN, S2CP_CHEST_BUFF_TEXTS[idx].desc_en,
                                S2CP_BUFF_TITLE_RU, S2CP_CHEST_BUFF_TEXTS[idx].desc_ru);
    }
}

static bool identify_data_chest(Il2CppObject *chest_ctrl, uint32_t *out_cfg_id) {
    if (out_cfg_id) *out_cfg_id = 0u;
    if (!chest_ctrl || !s2cp_is_readable_ptr(chest_ctrl, 64u)) {
        return false;
    }

    uint32_t cfg_id = 0u;
    if (g_off_chest_config >= 0 && g_off_chestcfg_resid >= 0) {
        Il2CppObject *cfg = read_ptr_at(chest_ctrl, g_off_chest_config);
        if (cfg && s2cp_is_readable_ptr(cfg, 32u)) {
            Il2CppObject *res_id_obj = read_ptr_at(cfg, g_off_chestcfg_resid);
            int32_t sub_id = 0;
            if (res_id_obj && read_depot_resource_subid(res_id_obj, 0LL, 0, &sub_id)) {
                if (sub_id == (int32_t)S2CP_CHEST_CFG_DATA_SET ||
                    sub_id == (int32_t)S2CP_CHEST_CFG_DATA_BONUS) {
                    cfg_id = (uint32_t)sub_id;
                }
            }
        }
    }

    if (cfg_id == 0u && g_off_chest_action_id >= 0) {
        Il2CppObject *act_res = read_ptr_at(chest_ctrl, g_off_chest_action_id);
        int32_t act_sub = 0;
        if (act_res && read_depot_resource_subid(act_res, 0LL, 0, &act_sub)) {
            if (act_sub == (int32_t)S2CP_CHEST_ACT_DATA_SET) {
                cfg_id = S2CP_CHEST_CFG_DATA_SET;
            } else if (act_sub == (int32_t)S2CP_CHEST_ACT_DATA_BONUS) {
                cfg_id = S2CP_CHEST_CFG_DATA_BONUS;
            }
        }
    }

    if (cfg_id == 0u) {
        return false;
    }
    if (out_cfg_id) *out_cfg_id = cfg_id;
    return true;
}

static bool read_chest_world_pos(Il2CppObject *chest_ctrl, s2cp_vec3_t *out_pos) {
    if (!chest_ctrl || !out_pos) return false;
    memset(out_pos, 0, sizeof(*out_pos));

    if (g_mi_comp_get_transform && g_mi_tr_get_pos && g_il2cpp.object_unbox) {
        bool ok = false;
        Il2CppObject *tr = s2cp_il2cpp_invoke_safe(g_mi_comp_get_transform, chest_ctrl, NULL, &ok);
        if (ok && tr && s2cp_is_readable_ptr(tr, 16u)) {
            Il2CppObject *boxed = s2cp_il2cpp_invoke_safe(g_mi_tr_get_pos, tr, NULL, &ok);
            if (ok && boxed) {
                const s2cp_vec3_t *v = (const s2cp_vec3_t *)g_il2cpp.object_unbox(boxed);
                if (v && s2cp_is_readable_ptr(v, sizeof(s2cp_vec3_t)) &&
                    isfinite(v->x) && isfinite(v->y) && isfinite(v->z)) {
                    *out_pos = *v;
                    return true;
                }
            }
        }
    }

    if (g_off_chest_entity >= 0 && g_off_ent_pos >= 0) {
        Il2CppObject *ent = read_ptr_at(chest_ctrl, g_off_chest_entity);
        if (ent && s2cp_is_readable_ptr(ent, 32u) && read_vec3_at(ent, g_off_ent_pos, out_pos)) {
            return true;
        }
    }
    return false;
}

static uint64_t compute_chest_key_from_ctrl(Il2CppObject *chest_ctrl, uint32_t cfg_id) {
    s2cp_vec3_t pos;
    if (!read_chest_world_pos(chest_ctrl, &pos)) {
        pos.x = 0.0f;
        pos.z = 0.0f;
    }
    return s2cp_chest_compute_key(cfg_id, pos.x, pos.z);
}

static void track_floor_chest(Il2CppObject *chest_ctrl, uint64_t chest_key, uint32_t cfg_id) {
    if (!chest_ctrl || !g_gp_cs_init) return;
    EnterCriticalSection(&g_gp_cs);
    for (size_t i = 0u; i < g_floor_chests_count; ++i) {
        if (g_floor_chests[i].ctrl == chest_ctrl) {
            if (chest_key != 0ULL) g_floor_chests[i].chest_key = chest_key;
            if (cfg_id != 0u)      g_floor_chests[i].cfg_id = cfg_id;
            LeaveCriticalSection(&g_gp_cs);
            return;
        }
    }
    if (g_floor_chests_count < S2CP_CHEST_MAX_TRACKED) {
        g_floor_chests[g_floor_chests_count].ctrl      = chest_ctrl;
        g_floor_chests[g_floor_chests_count].chest_key = chest_key;
        g_floor_chests[g_floor_chests_count].cfg_id    = cfg_id;
        ++g_floor_chests_count;
    }
    LeaveCriticalSection(&g_gp_cs);
}

static void clear_chest_vanilla_action(Il2CppObject *chest_ctrl) {
    if (!chest_ctrl || g_off_chest_action_id < 0) return;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        uint8_t *addr = (uint8_t *)chest_ctrl + g_off_chest_action_id;
        if (s2cp_is_readable_ptr(addr, sizeof(void *))) {
            *(Il2CppObject **)addr = NULL;
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
}

static void lock_and_close_chest_visuals(Il2CppObject *chest_ctrl) {
    if (!chest_ctrl || !s2cp_is_readable_ptr(chest_ctrl, 64u)) return;

    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        if (g_off_chest_is_active >= 0) {
            uint8_t *p = (uint8_t *)chest_ctrl + g_off_chest_is_active;
            if (s2cp_is_readable_ptr(p, 1u)) {
                *p = 0u;
            }
        }
        if (g_off_chest_opened_local >= 0) {
            uint8_t *p = (uint8_t *)chest_ctrl + g_off_chest_opened_local;
            if (s2cp_is_readable_ptr(p, 1u)) {
                *p = 1u;
            }
        }
        if (g_off_chest_action_id >= 0) {
            uint8_t *p = (uint8_t *)chest_ctrl + g_off_chest_action_id;
            if (s2cp_is_readable_ptr(p, sizeof(void *))) {
                *(Il2CppObject **)p = NULL;
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        return;
    }

    if (g_mi_chest_override_active) {
        uint8_t active_flag = 0u;
        void *args[1] = { &active_flag };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_chest_override_active, chest_ctrl, args, &ok);
    }
    if (g_mi_chest_apply_visuals) {
        uint8_t disable_minimap = 1u;
        void *args[1] = { &disable_minimap };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_chest_apply_visuals, chest_ctrl, args, &ok);
    }
    if (g_mi_chest_disable_minimap) {
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_chest_disable_minimap, chest_ctrl, NULL, &ok);
    }
}

static uint32_t get_local_player_entity_id(void) {
    if (!g_entity_mgr || !g_mi_get_local_player || g_off_ent_id < 0 ||
        !s2cp_is_readable_ptr(g_entity_mgr, 32u)) {
        return 0u;
    }
    bool ok = false;
    Il2CppObject *lp = s2cp_il2cpp_invoke_safe(g_mi_get_local_player, g_entity_mgr, NULL, &ok);
    if (!ok || !lp || !s2cp_is_readable_ptr(lp, 32u)) {
        return 0u;
    }
    return (uint32_t)read_i32_at(lp, g_off_ent_id);
}

static void lock_matching_floor_chests(uint64_t chest_key) {
    if (chest_key == 0ULL || !g_gp_cs_init) return;

    Il2CppObject *matches[8];
    size_t match_n = 0u;

    EnterCriticalSection(&g_gp_cs);
    for (size_t i = 0u; i < g_floor_chests_count; ++i) {
        Il2CppObject *c = g_floor_chests[i].ctrl;
        if (!c || !s2cp_is_readable_ptr(c, 64u)) continue;
        if (g_floor_chests[i].chest_key == chest_key) {
            if (match_n < 8u) {
                matches[match_n++] = c;
            }
        }
    }
    LeaveCriticalSection(&g_gp_cs);

    if (match_n == 0u) {
        /* Fallback: compute keys lazily for tracked floor chests whose transform initialized late. */
        Il2CppObject *cands[S2CP_CHEST_MAX_TRACKED];
        uint32_t cfg_ids[S2CP_CHEST_MAX_TRACKED];
        size_t cand_n = 0u;
        EnterCriticalSection(&g_gp_cs);
        for (size_t i = 0u; i < g_floor_chests_count && cand_n < S2CP_CHEST_MAX_TRACKED; ++i) {
            if (g_floor_chests[i].ctrl && s2cp_is_readable_ptr(g_floor_chests[i].ctrl, 64u)) {
                cands[cand_n] = g_floor_chests[i].ctrl;
                cfg_ids[cand_n] = g_floor_chests[i].cfg_id;
                ++cand_n;
            }
        }
        LeaveCriticalSection(&g_gp_cs);

        for (size_t i = 0u; i < cand_n; ++i) {
            uint32_t cid = cfg_ids[i];
            if (cid == 0u && !identify_data_chest(cands[i], &cid)) {
                continue;
            }
            uint64_t k = compute_chest_key_from_ctrl(cands[i], cid);
            track_floor_chest(cands[i], k, cid);
            if (k == chest_key && match_n < 8u) {
                matches[match_n++] = cands[i];
            }
        }
    }

    for (size_t i = 0u; i < match_n; ++i) {
        lock_and_close_chest_visuals(matches[i]);
    }
}

static void drain_remote_chest_events(void) {
    s2cp_chest_event_t batch[S2CP_PENDING_REMOTE_CAP];
    size_t n = 0u;

    EnterCriticalSection(&g_gp_cs);
    if (g_pending_remote_chest_count > 0u) {
        n = g_pending_remote_chest_count;
        memcpy(batch, g_pending_remote_chests, n * sizeof(s2cp_chest_event_t));
        g_pending_remote_chest_count = 0u;
    }
    LeaveCriticalSection(&g_gp_cs);

    if (n == 0u) return;
    uint32_t local_eid = get_local_player_entity_id();

    for (size_t i = 0u; i < n; ++i) {
        const s2cp_chest_event_t *ce = &batch[i];
        if (ce->kind == (uint8_t)S2CP_CHEST_MIMIC) {
            EnterCriticalSection(&g_gp_cs);
            s2cp_chest_mark_mimic_remote(&g_chest_dir, ce->chest_key, ce->variant);
            LeaveCriticalSection(&g_gp_cs);
            lock_matching_floor_chests(ce->chest_key);
            show_chest_hud_banner(ce->kind, ce->variant);
            s2cp_log(1, "R5 Client applied remote Mimic lock (key=0x%016llX variant=%u opener=%u)",
                     (unsigned long long)ce->chest_key, (unsigned)ce->variant, (unsigned)ce->opener_entity_id);
        } else if (ce->kind == (uint8_t)S2CP_CHEST_BUFF_STAT) {
            if ((ce->flags & S2CP_CHEST_FLAG_LOCK_CHEST) != 0u) {
                lock_matching_floor_chests(ce->chest_key);
            }
            if ((ce->flags & S2CP_CHEST_FLAG_SQUAD_GRANT) != 0u ||
                (local_eid != 0u && ce->opener_entity_id == local_eid)) {
                show_chest_hud_banner(ce->kind, ce->variant);
            }
            s2cp_log(1, "R5 Client processed remote Buff Cache event (key=0x%016llX variant=%u flags=0x%X opener=%u local=%u)",
                     (unsigned long long)ce->chest_key, (unsigned)ce->variant,
                     (unsigned)ce->flags, (unsigned)ce->opener_entity_id, (unsigned)local_eid);
        }
    }
}

static void hk_chest_init_comp(Il2CppObject *self, Il2CppObject *entity, const MethodInfo *mi) {
    if (orig_chest_init_comp) orig_chest_init_comp(self, entity, mi);
    uint32_t cfg_id = 0u;
    if (identify_data_chest(self, &cfg_id)) {
        uint64_t key = compute_chest_key_from_ctrl(self, cfg_id);
        track_floor_chest(self, key, cfg_id);
    }
}

static void hk_chest_on_active(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_chest_on_active) orig_chest_on_active(self, mi);
    uint32_t cfg_id = 0u;
    if (identify_data_chest(self, &cfg_id)) {
        uint64_t key = compute_chest_key_from_ctrl(self, cfg_id);
        track_floor_chest(self, key, cfg_id);
        bool locked = false;
        EnterCriticalSection(&g_gp_cs);
        locked = s2cp_chest_is_mimic_triggered(&g_chest_dir, key);
        LeaveCriticalSection(&g_gp_cs);
        if (locked) {
            lock_and_close_chest_visuals(self);
        }
    }
}

static void hk_chest_network_open(Il2CppObject *self, int32_t entity_id, const MethodInfo *mi) {
    uint32_t cfg_id = 0u;
    if (identify_data_chest(self, &cfg_id)) {
        uint64_t chest_key = compute_chest_key_from_ctrl(self, cfg_id);
        track_floor_chest(self, chest_key, cfg_id);
        bool mimic_done = false;
        EnterCriticalSection(&g_gp_cs);
        mimic_done = s2cp_chest_is_mimic_triggered(&g_chest_dir, chest_key);
        LeaveCriticalSection(&g_gp_cs);
        if (mimic_done) {
            lock_and_close_chest_visuals(self);
            s2cp_log(1, "R5 Suppressed duplicate ChestController.NetworkOpen on triggered Mimic (key=0x%016llX opener=%d)",
                     (unsigned long long)chest_key, (int)entity_id);
            return;
        }
    }
    if (orig_chest_net_open) orig_chest_net_open(self, entity_id, mi);
}

static void hk_chest_open(Il2CppObject *self,
                          Il2CppObject *opened_by,
                          uint8_t is_network_trigger,
                          const MethodInfo *mi) {
    uint32_t cfg_id = 0u;
    if (!identify_data_chest(self, &cfg_id)) {
        if (orig_chest_open) orig_chest_open(self, opened_by, is_network_trigger, mi);
        return;
    }

    uint64_t chest_key = compute_chest_key_from_ctrl(self, cfg_id);
    track_floor_chest(self, chest_key, cfg_id);

    uint32_t opener_eid = (opened_by && s2cp_is_readable_ptr(opened_by, 32u) && g_off_ent_id >= 0)
                              ? (uint32_t)read_i32_at(opened_by, g_off_ent_id)
                              : 0u;
    bool is_mp   = s2cp_net_is_multiplayer();
    bool is_host = s2cp_net_is_host();

    EnterCriticalSection(&g_gp_cs);
    if (g_chest_dir.level_seed != g_level_seed && g_level_seed != 0u) {
        s2cp_chest_director_reset(&g_chest_dir, g_level_seed, g_cfg.mimic_chest_chance_pct);
    }
    uint8_t variant = 0u;
    s2cp_chest_kind_t kind = s2cp_chest_classify(&g_chest_dir, chest_key, &variant);
    bool mimic_done = s2cp_chest_is_mimic_triggered(&g_chest_dir, chest_key);
    LeaveCriticalSection(&g_gp_cs);

    if (kind == S2CP_CHEST_MIMIC && mimic_done) {
        lock_and_close_chest_visuals(self);
        s2cp_log(1, "R5 Ignored repeat ChestController.Open on already-triggered Mimic (key=0x%016llX opener=%u net=%u)",
                 (unsigned long long)chest_key, (unsigned)opener_eid, (unsigned)is_network_trigger);
        return;
    }

    /* Always suppress vanilla Data currency reward (0_0_1530840103 / 0_0_1510686706). */
    clear_chest_vanilla_action(self);

    /* Client peer: allow orig_chest_open to forward SendOpenChest to Host & update local visuals. */
    if (is_mp && !is_host) {
        if (orig_chest_open) orig_chest_open(self, opened_by, is_network_trigger, mi);
        if (kind == S2CP_CHEST_MIMIC || cfg_id == S2CP_CHEST_CFG_DATA_BONUS) {
            lock_and_close_chest_visuals(self);
        }
        return;
    }

    /* Host or Solo authoritative branch */
    if (kind == S2CP_CHEST_MIMIC) {
        EnterCriticalSection(&g_gp_cs);
        bool triggered_now = s2cp_chest_try_trigger_mimic(&g_chest_dir, chest_key, &variant);
        LeaveCriticalSection(&g_gp_cs);
        if (!triggered_now) {
            lock_and_close_chest_visuals(self);
            return;
        }

        if (orig_chest_open) orig_chest_open(self, opened_by, is_network_trigger, mi);
        lock_and_close_chest_visuals(self);

        Il2CppObject *mimic_target = opened_by;
        if (!mimic_target || !s2cp_is_readable_ptr(mimic_target, 32u)) {
            Il2CppObject *players[8];
            if (collect_players(players) > 0u) {
                mimic_target = players[0];
            }
        }
        uint32_t mimic_subid = S2CP_CHEST_MIMIC_ACTION_BASE + (uint32_t)(variant % S2CP_CHEST_MIMIC_COUNT);
        bool spawned = apply_depot_action_to_entity(mimic_subid, mimic_target);

        EnterCriticalSection(&g_gp_cs);
        if (g_recent_spawn_grace_sec < 6.0f) {
            g_recent_spawn_grace_sec = 6.0f;
        }
        LeaveCriticalSection(&g_gp_cs);

        show_chest_hud_banner((uint8_t)S2CP_CHEST_MIMIC, variant);

        if (is_mp && is_host) {
            s2cp_chest_event_t cevt;
            memset(&cevt, 0, sizeof(cevt));
            cevt.chest_key        = chest_key;
            cevt.kind             = (uint8_t)S2CP_CHEST_MIMIC;
            cevt.variant          = variant;
            cevt.flags            = S2CP_CHEST_FLAG_LOCK_CHEST;
            cevt.opener_entity_id = opener_eid;
            (void)s2cp_net_broadcast_chest_event(&cevt);
        }

        s2cp_log(1, "R5 Mimic Chest triggered ONCE (cfg=%u key=0x%016llX variant=%u action=777001_1001_%u[%d] opener=%u net=%u)",
                 (unsigned)cfg_id, (unsigned long long)chest_key, (unsigned)variant,
                 (unsigned)mimic_subid, spawned ? 1 : 0, (unsigned)opener_eid, (unsigned)is_network_trigger);
        return;
    }

    if (kind == S2CP_CHEST_BUFF_STAT) {
        if (cfg_id == S2CP_CHEST_CFG_DATA_BONUS) {
            Il2CppObject *players[8];
            size_t pcount = collect_players(players);
            Il2CppObject *living_objs[8];
            uint32_t living_ids[8];
            size_t living_n = 0u;

            for (size_t i = 0u; i < pcount && living_n < 8u; ++i) {
                Il2CppObject *st = read_ptr_at(players[i], g_off_ent_stats);
                if (get_stats_health_pct(st) > 0.01f) {
                    uint32_t peid = (uint32_t)read_i32_at(players[i], g_off_ent_id);
                    if (peid != 0u) {
                        living_objs[living_n] = players[i];
                        living_ids[living_n]  = peid;
                        ++living_n;
                    }
                }
            }
            if (living_n == 0u && opened_by && opener_eid != 0u) {
                living_objs[0] = opened_by;
                living_ids[0]  = opener_eid;
                living_n = 1u;
            }

            EnterCriticalSection(&g_gp_cs);
            bool claimed = s2cp_chest_try_claim_squad_buff(&g_chest_dir, chest_key, living_ids, living_n, &variant);
            LeaveCriticalSection(&g_gp_cs);
            if (!claimed) {
                lock_and_close_chest_visuals(self);
                return;
            }

            if (orig_chest_open) orig_chest_open(self, opened_by, is_network_trigger, mi);
            lock_and_close_chest_visuals(self);

            uint32_t buff_subid = S2CP_CHEST_BUFF_ACTION_BASE + (uint32_t)(variant % S2CP_CHEST_BUFF_COUNT);
            size_t applied_cnt = 0u;
            for (size_t i = 0u; i < living_n; ++i) {
                if (apply_depot_action_to_entity(buff_subid, living_objs[i])) {
                    ++applied_cnt;
                }
            }

            show_chest_hud_banner((uint8_t)S2CP_CHEST_BUFF_STAT, variant);

            if (is_mp && is_host) {
                s2cp_chest_event_t cevt;
                memset(&cevt, 0, sizeof(cevt));
                cevt.chest_key        = chest_key;
                cevt.kind             = (uint8_t)S2CP_CHEST_BUFF_STAT;
                cevt.variant          = variant;
                cevt.flags            = S2CP_CHEST_FLAG_SQUAD_GRANT | S2CP_CHEST_FLAG_LOCK_CHEST;
                cevt.opener_entity_id = opener_eid;
                (void)s2cp_net_broadcast_chest_event(&cevt);
            }

            s2cp_log(1, "R5 Bonus Buff Cache squad-granted (key=0x%016llX variant=%u action=777001_1001_%u applied=%zu/%zu)",
                     (unsigned long long)chest_key, (unsigned)variant, (unsigned)buff_subid, applied_cnt, living_n);
            return;
        }

        /* Standard Chest Set - Data (451722301): per-player claim (max 1x per player). */
        if (opener_eid == 0u) {
            opener_eid = get_local_player_entity_id();
        }
        EnterCriticalSection(&g_gp_cs);
        bool claimed = s2cp_chest_try_claim_buff(&g_chest_dir, chest_key, opener_eid, &variant);
        LeaveCriticalSection(&g_gp_cs);
        if (!claimed) {
            return;
        }

        if (orig_chest_open) orig_chest_open(self, opened_by, is_network_trigger, mi);

        Il2CppObject *buff_target = opened_by;
        if (!buff_target || !s2cp_is_readable_ptr(buff_target, 32u)) {
            Il2CppObject *players[8];
            if (collect_players(players) > 0u) {
                buff_target = players[0];
            }
        }
        uint32_t buff_subid = S2CP_CHEST_BUFF_ACTION_BASE + (uint32_t)(variant % S2CP_CHEST_BUFF_COUNT);
        bool applied = apply_depot_action_to_entity(buff_subid, buff_target);

        uint32_t local_eid = get_local_player_entity_id();
        if (!is_mp || (local_eid != 0u && opener_eid == local_eid)) {
            show_chest_hud_banner((uint8_t)S2CP_CHEST_BUFF_STAT, variant);
        }
        if (is_mp && is_host) {
            s2cp_chest_event_t cevt;
            memset(&cevt, 0, sizeof(cevt));
            cevt.chest_key        = chest_key;
            cevt.kind             = (uint8_t)S2CP_CHEST_BUFF_STAT;
            cevt.variant          = variant;
            cevt.flags            = 0u;
            cevt.opener_entity_id = opener_eid;
            (void)s2cp_net_broadcast_chest_event(&cevt);
        }

        s2cp_log(1, "R5 Buff Cache granted (cfg=%u key=0x%016llX variant=%u action=777001_1001_%u[%d] opener=%u)",
                 (unsigned)cfg_id, (unsigned long long)chest_key, (unsigned)variant,
                 (unsigned)buff_subid, applied ? 1 : 0, (unsigned)opener_eid);
        return;
    }

    if (orig_chest_open) orig_chest_open(self, opened_by, is_network_trigger, mi);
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

static void mix_host_director_entropy(void) {
    if (!s2cp_net_is_multiplayer() || s2cp_net_is_host()) {
        ++g_director_salt_seq;
        uint64_t salt = s2cp_now_ms()
                        ^ ((uint64_t)GetCurrentProcessId() << 32)
                        ^ ((uint64_t)g_floor_index << 16)
                        ^ ((uint64_t)g_director_salt_seq * 0xD6E8FEB86659FD93ULL);
        s2cp_event_director_mix_entropy(&g_director, salt);
    }
}

/* ---------------- Gameplay Hooks ---------------- */

static void ensure_switchable_slots_six(void);
static void ensure_active_profile_slots_six(void);

static void hk_set_seed(Il2CppObject *self, int32_t seed, const MethodInfo *mi) {
    if (orig_set_seed) orig_set_seed(self, seed, mi);

    EnterCriticalSection(&g_gp_cs);
    bool is_next_floor = (g_teleporter_triggered && g_floor_index < UINT16_MAX);
    if (is_next_floor) {
        ++g_floor_index;
    } else {
        g_floor_index = 1u;
    }
    g_level_seed           = (uint32_t)seed;
    g_sim_tick             = 0u;
    g_kill_count_total     = 0u;
    g_kill_ts_head         = 0u;
    g_kill_ts_count        = 0u;
    g_boss_just_killed     = false;
    g_player_overheating   = false;
    g_overheat_latch_sec   = 0.0f;
    g_overheat_entity_id   = 0u;
    g_last_event_seq             = 0u;
    g_pending_remote_count       = 0u;
    g_pending_remote_chest_count = 0u;

    size_t kept_rivals = 0u;
    for (size_t i = 0u; i < g_pending_remote_rival_count; ++i) {
        if (g_pending_remote_rivals[i].level_seed == (uint32_t)seed) {
            if (kept_rivals != i) {
                g_pending_remote_rivals[kept_rivals] = g_pending_remote_rivals[i];
            }
            ++kept_rivals;
        }
    }
    g_pending_remote_rival_count = kept_rivals;

    g_floor_chests_count         = 0u;
    g_rival_active               = false;
    g_rival_bounty_paid          = false;
    g_rival_expired              = false;
    g_rival_spawned_this_floor   = false;
    g_rival_arm_window_sec       = 0.0f;
    g_rival_hostile_poll_sec     = 0.0f;
    g_rival_squad_size           = 0u;
    g_rival_floor_tier           = 1u;
    g_rival_module_count         = 1u;
    g_rival_bounty_credits       = 0u;
    g_rival_bounty_action_id     = 0u;
    g_rival_hp_bonus_mod         = 0.15f;
    memset(g_rival_slots, 0, sizeof(g_rival_slots));
    if (!is_next_floor) {
        g_has_last_client_rival_evt = false;
        g_rival_rng_state = ((uint64_t)g_level_seed ^ 0x736263705249564Cull)
                            + (s2cp_now_ms() * 0xD6E8FEB86659FD93ULL);
        if (g_rival_rng_state == 0ULL) {
            g_rival_rng_state = 0x736263705249564Cull;
        }
    }
    g_banner_head                = 0u;
    g_banner_count               = 0u;
    g_active_banner_active       = false;
    g_active_banner_until_ms     = 0ULL;
    g_active_banner_hl           = NULL;
    g_active_banner_ds           = NULL;
    g_banner_handlers_cleared    = false;
    g_floor_cleared              = false;
    g_floor_cleared_logged       = false;
    g_quiet_sector_logged        = false;
    g_ini_disabled_logged        = false;
    g_last_suspend_triggers      = false;
    g_saw_hostile_enemy          = false;
    g_zero_hostiles_accum_sec    = 0.0f;
    g_recent_spawn_grace_sec     = 0.0f;
    g_multistage_wave_active     = false;
    g_teleporter_triggered       = false;
    g_hostile_scan_accum_sec     = 0.0f;
    g_last_living_hostiles       = -1;
    g_sim_accum_dt               = 0.0f;
    g_client_player_poll_accum_sec = 0.0f;
    g_mods_cached_for_floor      = false;
    g_mod_scan_logged            = false;
    g_mods_poll_frames           = 0u;
    g_mods_last_refresh_ms       = 0ULL;
    g_active_gamemode            = NULL;
    g_active_mod_mask            = 0ULL;
    g_active_mod_mask_hi         = 0ULL;
    g_elite_buffed_count         = 0u;
    g_drone_nerfed_count         = 0u;
    g_drone_refill_blocked_cnt   = 0u;
    g_plating_capped_cnt         = 0u;
    g_upkit_spawn_rolled_cnt     = 0u;
    g_upkit_spawn_skipped_cnt    = 0u;
    g_balance_probe_logged       = false;
    g_drop_rng_state             = ((uint64_t)g_level_seed ^ 0xA5A5F00D52435031ULL)
                                   + ((uint64_t)g_floor_index * 0x9E3779B97F4A7C15ULL);
    if (g_drop_rng_state == 0ULL) {
        g_drop_rng_state = 0x9E3779B97F4A7C15ULL;
    }
    s2cp_event_director_reset_level(&g_director, g_level_seed, g_cfg.enable_event_director, is_next_floor);
    s2cp_event_director_set_intervals(&g_director, g_cfg.event_interval_sec, g_cfg.chaos_event_interval_sec);
    s2cp_event_director_set_entry_delay(&g_director, g_cfg.event_entry_delay_sec);
    s2cp_chest_director_reset(&g_chest_dir, g_level_seed, g_cfg.mimic_chest_chance_pct);
    mix_host_director_entropy();
    uint8_t recent_kept = g_director.recent_history_count;
    uint32_t run_triggers = g_director.total_triggers;
    uint16_t floor_num = g_floor_index;
    uint32_t new_seed = g_level_seed;
    LeaveCriticalSection(&g_gp_cs);

    s2cp_net_on_level_reset(new_seed);

    if (g_entity_mgr) {
        Il2CppObject *players[8];
        size_t pcount = collect_players(players);
        if (pcount > 0u) {
            EnterCriticalSection(&g_gp_cs);
            g_last_player_count = (uint16_t)pcount;
            LeaveCriticalSection(&g_gp_cs);
        }
    }
    if (!g_slots_patched_logged || !g_profile_slots_logged) {
        ensure_switchable_slots_six();
        ensure_active_profile_slots_six();
    }

    s2cp_log(1, "EventDirector initialized for level seed=%u (floor=%u, nextFloor=%d, recent=%u, runTriggers=%u, enabled=%d, eventInterval=%.1fs, chaosInterval=%.1fs, entryDelay=%.1fs, mimicPct=%u, chaosScale=%.2f)",
             (unsigned)g_level_seed,
             (unsigned)floor_num,
             is_next_floor ? 1 : 0,
             (unsigned)recent_kept,
             (unsigned)run_triggers,
             g_cfg.enable_event_director ? 1 : 0,
             g_cfg.event_interval_sec,
             g_cfg.chaos_event_interval_sec,
             g_cfg.event_entry_delay_sec,
             (unsigned)g_cfg.mimic_chest_chance_pct,
             g_cfg.chaos_scale);
    (void)use_russian_ui();
}

static void hk_teleporter_triggered(Il2CppObject *self, Il2CppObject *entity, const MethodInfo *mi) {
    if (orig_teleporter_triggered) orig_teleporter_triggered(self, entity, mi);

    bool expired_now = false;
    s2cp_rival_event_t exp_evt;
    memset(&exp_evt, 0, sizeof(exp_evt));

    EnterCriticalSection(&g_gp_cs);
    g_teleporter_triggered = true;
    g_floor_cleared = true;
    bool need_log = !g_floor_cleared_logged;
    g_floor_cleared_logged = true;

    if ((!s2cp_net_is_multiplayer() || s2cp_net_is_host()) &&
        g_rival_active && !g_rival_bounty_paid && !g_rival_expired) {
        g_rival_active         = false;
        g_rival_expired        = true;
        g_rival_arm_window_sec = 0.0f;
        expired_now            = true;

        uint8_t sq = (g_rival_squad_size >= 1u && g_rival_squad_size <= S2CP_RIVAL_MAX_SQUAD)
                         ? g_rival_squad_size : 1u;
        uint8_t tier = (g_rival_floor_tier >= 1u && g_rival_floor_tier <= 3u)
                           ? g_rival_floor_tier : s2cp_rival_floor_to_tier(g_floor_index);
        uint8_t mod_cnt = (g_rival_module_count >= 1u && g_rival_module_count <= 2u)
                              ? g_rival_module_count : 1u;
        uint16_t bounty_credits = (g_rival_bounty_credits > 0u)
                                      ? g_rival_bounty_credits
                                      : s2cp_rival_bounty_credits(tier, sq);

        exp_evt.level_seed     = g_level_seed;
        exp_evt.event_kind     = (uint8_t)S2CP_RIVAL_EVENT_EXPIRED;
        exp_evt.squad_size     = sq;
        exp_evt.floor_tier     = tier;
        exp_evt.module_count   = mod_cnt;
        exp_evt.bounty_credits = bounty_credits;
        for (uint8_t i = 0u; i < sq; ++i) {
            exp_evt.roles[i]   = g_rival_slots[i].role;
            exp_evt.perks_a[i] = g_rival_slots[i].perk_a;
            exp_evt.perks_b[i] = (g_rival_slots[i].perk_b == S2CP_RIVAL_PERK_NONE)
                                     ? (uint8_t)S2CP_RIVAL_PERK_NONE_WIRE
                                     : g_rival_slots[i].perk_b;
            exp_evt.weapons[i] = g_rival_slots[i].weapon_idx;
        }
    }
    LeaveCriticalSection(&g_gp_cs);

    if (need_log) {
        s2cp_log(1, "LevelEndTeleporter triggered; EventDirector suspended until next level");
    }
    if (expired_now) {
        show_rival_hud_banner(&exp_evt);
        if (s2cp_net_is_multiplayer() && s2cp_net_is_host()) {
            (void)s2cp_net_broadcast_rival_event(&exp_evt);
        }
        s2cp_log(1, "Judge Contract expired cleanly at teleporter (floor=%u, tier=%u, squad=%u, no penalty)",
                 (unsigned)g_floor_index, (unsigned)exp_evt.floor_tier, (unsigned)exp_evt.squad_size);
    }
}

static void hk_gm_update(Il2CppObject *self, float dt, const MethodInfo *mi) {
    g_active_gamemode = self;
    if (orig_gm_update) orig_gm_update(self, dt, mi);
}

static void hk_sim_update(Il2CppObject *self, float dt, const MethodInfo *mi) {
    if (orig_sim_update) orig_sim_update(self, dt, mi);

    ++g_sim_tick;
    float frame_dt = (isfinite(dt) && dt > 0.0f) ? dt : 0.0f;

    /* Always drain remote R5 Chest/Mimic and v1.5.0 Rival Squad events on the main simulation thread. */
    drain_remote_chest_events();
    drain_remote_rival_events();

    if (!g_cfg.enable_event_director) {
        size_t dropped = 0u;
        bool need_log = false;
        EnterCriticalSection(&g_gp_cs);
        dropped = g_pending_remote_count;
        g_pending_remote_count = 0u;
        if (!g_ini_disabled_logged) {
            g_ini_disabled_logged = true;
            need_log = true;
        }
        LeaveCriticalSection(&g_gp_cs);
        if (need_log || dropped > 0u) {
            s2cp_log(1, "EventDirector disabled via EnableEventDirector=0 (drained=%zu remote events)", dropped);
        }
        return;
    }

    uint64_t now_ms = s2cp_now_ms();
    bool is_mp   = s2cp_net_is_multiplayer();
    bool is_host = s2cp_net_is_host();

    /* Keep g_last_player_count accurate on Client without per-frame IL2CPP walks. */
    if (is_mp && !is_host) {
        g_client_player_poll_accum_sec += frame_dt;
        float poll_cadence = (g_last_player_count <= 1u) ? 0.5f : 2.0f;
        if (g_client_player_poll_accum_sec >= poll_cadence) {
            g_client_player_poll_accum_sec = 0.0f;
            Il2CppObject *players[8];
            size_t pcount = collect_players(players);
            if (pcount > 0u) {
                EnterCriticalSection(&g_gp_cs);
                g_last_player_count = (uint16_t)pcount;
                LeaveCriticalSection(&g_gp_cs);
            }
        }
    }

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

    if (remote_n > 0u) {
        (void)refresh_active_mod_mask_cached(now_ms);
    }

    for (size_t i = 0u; i < remote_n; ++i) {
        s2cp_triggered_event_t evt;
        bool quiet_on = false;
        bool log_quiet = false;
        bool ok = false;

        EnterCriticalSection(&g_gp_cs);
        quiet_on = is_quiet_sector_active();
        if (quiet_on) {
            if (!g_quiet_sector_logged) {
                g_quiet_sector_logged = true;
                log_quiet = true;
            }
        } else {
            ok = s2cp_event_director_apply_remote(&g_director, &remote_batch[i], &evt);
            if (ok && evt.event_seq > g_last_event_seq) {
                g_last_event_seq = evt.event_seq;
            }
        }
        LeaveCriticalSection(&g_gp_cs);

        if (quiet_on) {
            if (log_quiet) {
                s2cp_log(1, "Quiet Sector modifier active (777001_1001_269); skipping remote sector events on client");
            }
            continue;
        }
        if (ok) {
            execute_native_event(&evt, true, false);
        }
    }

    /* Host or Solo: evaluate deterministic EventDirector at 10 Hz using accumulated dt */
    if (!is_mp || is_host) {
        g_sim_accum_dt += frame_dt;
        if (g_sim_accum_dt < 0.10f) {
            return;
        }
        float step_dt = g_sim_accum_dt;
        g_sim_accum_dt = 0.0f;

        s2cp_game_snapshot_t snap;
        s2cp_triggered_event_t evt;
        bool fired = false;

        (void)refresh_active_mod_mask_cached(now_ms);

        EnterCriticalSection(&g_gp_cs);
        build_snapshot(&snap, step_dt, now_ms);
        fired = s2cp_event_director_step(&g_director, step_dt, &snap, &evt);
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

        /* v1.6.0 Judge Contractor Director (Modifier 270, strictly once per floor). */
        step_host_rival_squad_director(step_dt, &snap);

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
        uint32_t dead_eid = (g_off_ent_id >= 0) ? (uint32_t)read_i32_at(entity, g_off_ent_id) : 0u;
        uint64_t dead_key = (dead_eid != 0u)
                                ? (uint64_t)dead_eid
                                : (0x8000000000000000ULL | (uint64_t)(uintptr_t)entity);
        bool rival_squad_wiped = false;

        EnterCriticalSection(&g_gp_cs);
        ++g_kill_count_total;
        g_kill_timestamps[g_kill_ts_head] = s2cp_now_ms();
        g_kill_ts_head = (g_kill_ts_head + 1u) % 64u;
        if (g_kill_ts_count < 64u) ++g_kill_ts_count;
        if (is_boss) g_boss_just_killed = true;

        if (g_rival_active && !g_rival_bounty_paid && !g_rival_expired && !g_teleporter_triggered) {
            bool matched = false;
            uint8_t armed_n = 0u;
            uint8_t dead_n  = 0u;
            for (uint8_t i = 0u; i < g_rival_squad_size && i < S2CP_RIVAL_MAX_SQUAD; ++i) {
                if (g_rival_slots[i].armed && !g_rival_slots[i].dead &&
                    ((dead_eid != 0u && g_rival_slots[i].eid == dead_eid) ||
                     g_rival_slots[i].entity_key == dead_key)) {
                    g_rival_slots[i].dead = true;
                    matched = true;
                }
                if (g_rival_slots[i].armed) {
                    ++armed_n;
                    if (g_rival_slots[i].dead) ++dead_n;
                }
            }
            if (matched && armed_n > 0u && dead_n == armed_n &&
                (g_rival_arm_window_sec <= 0.0f || armed_n == g_rival_squad_size)) {
                rival_squad_wiped = true;
            }
        }
        LeaveCriticalSection(&g_gp_cs);

        if (rival_squad_wiped && (!s2cp_net_is_multiplayer() || s2cp_net_is_host())) {
            complete_rival_squad_elimination_host();
        }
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

static bool append_depot_res_to_list_if_missing(Il2CppObject *list,
                                                int64_t creator,
                                                int32_t depot_id,
                                                int32_t sub_id) {
    if (!list || !s2cp_is_readable_ptr(list, 32u) ||
        !g_cls_depot_res_id || !g_mi_depot_ctor3 || !g_il2cpp.object_new) {
        return false;
    }

    ensure_list_offsets(list);
    if (g_off_list_items >= 0 && g_off_list_size >= 0) {
        int32_t cnt = read_i32_at(list, g_off_list_size);
        Il2CppArray *arr = (Il2CppArray *)read_ptr_at(list, g_off_list_items);
        if (arr && cnt > 0) {
            uint32_t cap = 0u;
            Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
            if (elems) {
                uint32_t limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
                for (uint32_t i = 0u; i < limit; ++i) {
                    int32_t found_sub = 0;
                    if (elems[i] && read_depot_resource_subid(elems[i], creator, depot_id, &found_sub) &&
                        found_sub == sub_id) {
                        return false;
                    }
                }
            }
        }
    }

    Il2CppClass *lcls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(list) : NULL;
    const MethodInfo *mi_add = lcls ? s2cp_il2cpp_find_method(lcls, "Add", 1) : NULL;
    if (!mi_add) {
        return false;
    }

    Il2CppObject *res = g_il2cpp.object_new(g_cls_depot_res_id);
    if (!res) {
        return false;
    }
    int64_t c = creator;
    int32_t d = depot_id;
    int32_t s = sub_id;
    void *ctor_args[3] = { &c, &d, &s };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(g_mi_depot_ctor3, res, ctor_args, &ok);
    if (!ok) {
        return false;
    }

    void *add_args[1] = { res };
    (void)s2cp_il2cpp_invoke_safe(mi_add, list, add_args, &ok);
    return ok;
}

static void hk_compendium_set(Il2CppObject *self,
                              Il2CppObject *compendiums_list,
                              Il2CppObject *kv_store,
                              const MethodInfo *mi) {
    if (compendiums_list && s2cp_is_readable_ptr(compendiums_list, 32u)) {
        bool added_events = append_depot_res_to_list_if_missing(
            compendiums_list, 777001LL, 1001, S2CP_COMPENDIUM_EVENTS_SUBID);
        bool added_mods = append_depot_res_to_list_if_missing(
            compendiums_list, 777001LL, 1001, S2CP_COMPENDIUM_MODIFIERS_SUBID);
        if (added_events || added_mods) {
            s2cp_log(1, "CompendiumCollection.Set: injected S2CoopPlus tabs (events=%d, modifiers=%d)",
                     added_events ? 1 : 0, added_mods ? 1 : 0);
        }
    }
    if (orig_compendium_set) {
        orig_compendium_set(self, compendiums_list, kv_store, mi);
    }
}

static const MethodInfo *find_method_hierarchy(Il2CppClass *cls,
                                               const char *name,
                                               int param_count);

static bool invoke_get_vec2(const MethodInfo *mi, Il2CppObject *obj, s2cp_vec2_t *out) {
    if (!mi || !obj || !out || !g_il2cpp.object_unbox ||
        !s2cp_is_readable_ptr(obj, 16u)) {
        return false;
    }
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (!ok || !res) {
        return false;
    }
    const s2cp_vec2_t *v = (const s2cp_vec2_t *)g_il2cpp.object_unbox(res);
    if (!v || !s2cp_is_readable_ptr(v, sizeof(s2cp_vec2_t))) {
        return false;
    }
    if (!isfinite(v->x) || !isfinite(v->y)) {
        return false;
    }
    *out = *v;
    return true;
}

static bool invoke_set_vec2(const MethodInfo *mi, Il2CppObject *obj, s2cp_vec2_t v) {
    if (!mi || !obj || !isfinite(v.x) || !isfinite(v.y) ||
        !s2cp_is_readable_ptr(obj, 16u)) {
        return false;
    }
    void *args[1] = { &v };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, args, &ok);
    return ok;
}

static Il2CppObject *read_prop_or_field_obj(Il2CppObject *obj,
                                            const char *getter_name,
                                            const char *f1,
                                            const char *f2,
                                            const char *f3) {
    if (!obj || !s2cp_is_readable_ptr(obj, 16u)) {
        return NULL;
    }
    Il2CppClass *cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(obj) : NULL;
    if (cls && getter_name) {
        const MethodInfo *mi = find_method_hierarchy(cls, getter_name, 0);
        if (mi) {
            bool ok = false;
            Il2CppObject *ret = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
            if (ok && ret && s2cp_is_readable_ptr(ret, 16u)) {
                return ret;
            }
        }
    }
    if (cls) {
        const char *fields[3] = { f1, f2, f3 };
        for (int i = 0; i < 3; ++i) {
            if (!fields[i]) continue;
            int32_t off = s2cp_il2cpp_get_field_offset(cls, fields[i]);
            if (off >= 0) {
                Il2CppObject *val = read_ptr_at(obj, off);
                if (val && s2cp_is_readable_ptr(val, 16u)) {
                    return val;
                }
            }
        }
    }
    return NULL;
}

static void hk_compendium_options_tab_init(Il2CppObject *self,
                                           Il2CppObject *owner,
                                           const MethodInfo *mi) {
    if (orig_comp_options_tab_init) {
        orig_comp_options_tab_init(self, owner, mi);
    }
    if (!self || !s2cp_is_readable_ptr(self, 64u)) {
        return;
    }

    int32_t off_opts = (g_off_comp_tab_options >= 0) ? g_off_comp_tab_options : 0x30;
    Il2CppObject *opts = read_ptr_at(self, off_opts);
    int32_t count = 0;
    if (opts && s2cp_is_readable_ptr(opts, 32u)) {
        ensure_list_offsets(opts);
        if (g_off_list_size >= 0) {
            count = read_i32_at(opts, g_off_list_size);
        }
    }

    int32_t off_co = (g_off_comp_tab_content_owner >= 0) ? g_off_comp_tab_content_owner : 0x38;
    Il2CppObject *co = read_ptr_at(self, off_co);
    if (!co || !s2cp_is_readable_ptr(co, 16u)) {
        co = self;
    }

    Il2CppObject *rect = NULL;
    Il2CppClass *co_cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(co) : NULL;
    if (g_cls_rect_transform && co_cls && is_class_or_subclass(co_cls, g_cls_rect_transform)) {
        rect = co;
    } else {
        const MethodInfo *mi_gt = co_cls ? find_method_hierarchy(co_cls, "get_transform", 0) : NULL;
        if (!mi_gt) {
            mi_gt = g_mi_comp_get_transform;
        }
        if (mi_gt) {
            bool ok = false;
            Il2CppObject *tr = s2cp_il2cpp_invoke_safe(mi_gt, co, NULL, &ok);
            if (ok && tr && s2cp_is_readable_ptr(tr, 16u)) {
                Il2CppClass *tr_cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(tr) : NULL;
                if (!g_cls_rect_transform || !tr_cls || is_class_or_subclass(tr_cls, g_cls_rect_transform)) {
                    rect = tr;
                }
            }
        }
    }

    if (!rect) {
        s2cp_log(1, "CompendiumCollectionAvailableOptionsTab.Initialize: options=%d (RectTransform unavailable)",
                 (int)count);
        return;
    }

    s2cp_vec2_t orig_pos  = { 0.0f, 0.0f };
    s2cp_vec2_t orig_size = { 0.0f, 0.0f };
    bool have_pos  = invoke_get_vec2(g_mi_rt_get_apos, rect, &orig_pos);
    bool have_size = invoke_get_vec2(g_mi_rt_get_size, rect, &orig_size);
    if (!have_pos || !have_size) {
        s2cp_log(1, "CompendiumCollectionAvailableOptionsTab.Initialize: options=%d (RectTransform read failed)",
                 (int)count);
        return;
    }

    float new_x = orig_pos.x;
    float new_w = orig_size.x;

    if (count > 6) {
        Il2CppObject *hlg = NULL;
        if (g_cls_hlg && g_mi_comp_get_component && g_fn_class_get_type && g_fn_type_get_object) {
            const Il2CppType *htype = g_fn_class_get_type(g_cls_hlg);
            Il2CppObject *sys_type = htype ? g_fn_type_get_object(htype) : NULL;
            if (sys_type) {
                void *gc_args[1] = { sys_type };
                bool ok = false;
                Il2CppObject *comp = s2cp_il2cpp_invoke_safe(g_mi_comp_get_component, rect, gc_args, &ok);
                if (ok && comp && s2cp_is_readable_ptr(comp, 16u)) {
                    hlg = comp;
                }
            }
        }

        const float x_right = 1387.0f;
        const float pad_lr  = 16.0f;
        float tab_w   = 76.0f;
        float spacing = 8.0f;
        if (hlg && g_mi_hlg_get_spacing) {
            bool ok = false;
            Il2CppObject *sres = s2cp_il2cpp_invoke_safe(g_mi_hlg_get_spacing, hlg, NULL, &ok);
            if (ok && sres && g_il2cpp.object_unbox) {
                float sp = *(const float *)g_il2cpp.object_unbox(sres);
                if (isfinite(sp) && sp >= 0.0f && sp <= 32.0f) {
                    spacing = sp;
                }
            }
        }

        float total_w = pad_lr + (float)count * tab_w + (float)(count - 1) * spacing;
        if (x_right - total_w < 460.0f) {
            if (spacing > 4.0f) {
                spacing = 4.0f;
                if (hlg && g_mi_hlg_set_spacing) {
                    void *sp_args[1] = { &spacing };
                    bool ok = false;
                    (void)s2cp_il2cpp_invoke_safe(g_mi_hlg_set_spacing, hlg, sp_args, &ok);
                }
                total_w = pad_lr + (float)count * tab_w + (float)(count - 1) * spacing;
            }
            if (x_right - total_w < 460.0f && count > 0) {
                float avail = (x_right - 460.0f) - pad_lr - (float)(count - 1) * spacing;
                float scaled_w = avail / (float)count;
                if (scaled_w < 32.0f) {
                    scaled_w = 32.0f;
                }
                if (scaled_w < tab_w) {
                    tab_w = scaled_w;
                    if (opts && g_off_list_items >= 0) {
                        Il2CppArray *arr = (Il2CppArray *)read_ptr_at(opts, g_off_list_items);
                        if (arr) {
                            uint32_t cap = 0u;
                            Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
                            uint32_t limit = ((uint32_t)count < cap) ? (uint32_t)count : cap;
                            for (uint32_t i = 0u; i < limit; ++i) {
                                Il2CppObject *opt = elems ? elems[i] : NULL;
                                if (!opt || !s2cp_is_readable_ptr(opt, 16u)) continue;
                                Il2CppClass *ocls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(opt) : NULL;
                                const MethodInfo *mi_ogt = ocls ? find_method_hierarchy(ocls, "get_transform", 0) : NULL;
                                if (!mi_ogt) mi_ogt = g_mi_comp_get_transform;
                                if (mi_ogt) {
                                    bool ok = false;
                                    Il2CppObject *otr = s2cp_il2cpp_invoke_safe(mi_ogt, opt, NULL, &ok);
                                    if (ok && otr && s2cp_is_readable_ptr(otr, 16u)) {
                                        s2cp_vec2_t osz = { tab_w, tab_w };
                                        (void)invoke_set_vec2(g_mi_rt_set_size, otr, osz);
                                    }
                                }
                            }
                        }
                    }
                    total_w = pad_lr + (float)count * tab_w + (float)(count - 1) * spacing;
                }
            }
        }

        new_x = x_right - total_w;
        if (new_x < 460.0f) {
            new_x = 460.0f;
        }
        new_w = total_w;

        s2cp_vec2_t next_pos = { new_x, orig_pos.y };
        s2cp_vec2_t next_sz  = { new_w, orig_size.y };
        (void)invoke_set_vec2(g_mi_rt_set_apos, rect, next_pos);
        (void)invoke_set_vec2(g_mi_rt_set_size, rect, next_sz);
        if (g_mi_layout_rebuild) {
            void *rb_args[1] = { rect };
            bool ok = false;
            (void)s2cp_il2cpp_invoke_safe(g_mi_layout_rebuild, NULL, rb_args, &ok);
        }
    }

    s2cp_log(1, "CompendiumCollectionAvailableOptionsTab.Initialize: options=%d pos_x=%.1f->%.1f width=%.1f",
             (int)count, orig_pos.x, new_x, new_w);
}

static void hk_compendium_ui_show(Il2CppObject *self,
                                  Il2CppObject *compendium,
                                  Il2CppObject *compendium_collection_ui,
                                  const MethodInfo *mi) {
    if (orig_compendium_ui_show) {
        orig_compendium_ui_show(self, compendium, compendium_collection_ui, mi);
    }
    if (!self || !compendium || !s2cp_is_readable_ptr(compendium, 48u)) {
        return;
    }

    Il2CppObject *cfg = read_prop_or_field_obj(
        compendium, "get_Source",
        "Source", "<Source>k__BackingField", "_source");
    if (!cfg) {
        cfg = read_ptr_at(compendium, 0x10);
    }
    if (!cfg) {
        cfg = read_prop_or_field_obj(
            compendium, "get_Configuration",
            "Configuration", "<Configuration>k__BackingField", "_configuration");
    }
    Il2CppObject *res_id_obj = cfg ? read_prop_or_field_obj(
        cfg, "get_ResourceID",
        "ResourceID", "<ResourceID>k__BackingField", "_resourceID") : NULL;
    if (!res_id_obj) {
        res_id_obj = read_prop_or_field_obj(
            compendium, "get_ResourceID",
            "compendiumResourceID", "ResourceID", "<ResourceID>k__BackingField");
    }

    int32_t sub_id = 0;
    if (res_id_obj &&
        read_depot_resource_subid(res_id_obj, 777001LL, 1001, &sub_id) &&
        (sub_id == S2CP_COMPENDIUM_EVENTS_SUBID || sub_id == S2CP_COMPENDIUM_MODIFIERS_SUBID)) {
        Il2CppObject *entries_list = read_prop_or_field_obj(
            compendium, "get_Entries",
            "Entries", "<Entries>k__BackingField", "_entries");
        if (!entries_list) {
            entries_list = read_ptr_at(compendium, 0x28);
        }
        int32_t entries_cnt = -1;
        if (entries_list && s2cp_is_readable_ptr(entries_list, 32u)) {
            ensure_list_offsets(entries_list);
            if (g_off_list_size >= 0) {
                entries_cnt = read_i32_at(entries_list, g_off_list_size);
            }
        }

        int32_t off_ui_entries = (g_off_comp_ui_entries >= 0) ? g_off_comp_ui_entries : 0x60;
        Il2CppObject *ui_list = read_ptr_at(self, off_ui_entries);
        if (!ui_list || !s2cp_is_readable_ptr(ui_list, 32u)) {
            ui_list = read_prop_or_field_obj(self, NULL, "_widgets", NULL, NULL);
        }
        if (!ui_list || !s2cp_is_readable_ptr(ui_list, 32u)) {
            ui_list = read_ptr_at(self, 0x48);
        }
        int32_t widgets_cnt = -1;
        if (ui_list && s2cp_is_readable_ptr(ui_list, 32u)) {
            ensure_list_offsets(ui_list);
            if (g_off_list_size >= 0) {
                widgets_cnt = read_i32_at(ui_list, g_off_list_size);
            }
        }

        s2cp_log(1, "CompendiumUI.ShowCompendium: shown 777001_1001_%d (entries=%d, ui_widgets=%d)",
                 (int)sub_id, (int)entries_cnt, (int)widgets_cnt);
    }
}

/* ---------------- R1: Compendium Immediate Unlock Hooks ---------------- */

static bool is_s2cp_compendium_entry_id(int32_t sub_id) {
    return (sub_id >= 101 && sub_id <= 130) || (sub_id >= 851 && sub_id <= 895);
}

static bool is_s2cp_compendium_entry_obj(Il2CppObject *entry) {
    if (!entry || g_off_comp_entry_resid < 0) return false;

    bool match = false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        if (s2cp_is_readable_ptr(entry, (size_t)g_off_comp_entry_resid + sizeof(void *))) {
            Il2CppObject *res_id_obj = read_ptr_at(entry, g_off_comp_entry_resid);
            int32_t sub_id = 0;
            if (res_id_obj &&
                read_depot_resource_subid(res_id_obj, 777001LL, 1001, &sub_id) &&
                is_s2cp_compendium_entry_id(sub_id)) {
                match = true;
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        match = false;
    }
    return match;
}

static void hk_compendium_entry_show(Il2CppObject *self,
                                     Il2CppObject *entry,
                                     const MethodInfo *mi) {
    if (entry && g_off_comp_entry_occ >= 0 && is_s2cp_compendium_entry_obj(entry)) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            uint8_t *occ_addr = (uint8_t *)entry + g_off_comp_entry_occ;
            if (s2cp_is_readable_ptr(occ_addr, sizeof(int32_t))) {
                int32_t *occ_ptr = (int32_t *)occ_addr;
                if (*occ_ptr < 1) {
                    *occ_ptr = 1;
                }
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    if (orig_comp_entry_show) {
        orig_comp_entry_show(self, entry, mi);
    }
}

static double hk_compendium_stat_occ_get_value(Il2CppObject *self, const MethodInfo *mi) {
    double v = orig_comp_stat_occ_get ? orig_comp_stat_occ_get(self, mi) : 0.0;
    if (v < 1.0 && self && g_off_comp_stat_occ_entry >= 0) {
        Il2CppObject *entry = NULL;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            if (s2cp_is_readable_ptr(self, (size_t)g_off_comp_stat_occ_entry + sizeof(void *))) {
                entry = read_ptr_at(self, g_off_comp_stat_occ_entry);
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            entry = NULL;
        }
        if (entry && is_s2cp_compendium_entry_obj(entry)) {
            return 1.0;
        }
    }
    return v;
}

/* ---------------- R3: Difficulty Modifier Limit 3 -> 6 ---------------- */

static const MethodInfo *find_method_hierarchy(Il2CppClass *cls,
                                               const char *name,
                                               int param_count) {
    if (!cls || !name) return NULL;
    for (int depth = 0; depth < 16 && cls; ++depth) {
        const MethodInfo *m = s2cp_il2cpp_find_method(cls, name, param_count);
        if (m) return m;
        cls = g_il2cpp.class_get_parent ? g_il2cpp.class_get_parent(cls) : NULL;
    }
    return NULL;
}

static void ensure_switchable_slots_six(void) {
    if (!g_il2cpp.ready || !g_il2cpp.field_static_get_value ||
        !g_cls_s2_constants || !g_fld_fw_constants || g_off_s2const_slots < 0) {
        return;
    }

    volatile int32_t patched_from = -1;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        Il2CppObject *constants = NULL;
        g_il2cpp.field_static_get_value(g_fld_fw_constants, &constants);
        if (constants && s2cp_is_readable_ptr(constants, (size_t)g_off_s2const_slots + sizeof(int32_t))) {
            Il2CppClass *ccls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(constants) : NULL;
            if (!ccls || is_class_or_subclass(ccls, g_cls_s2_constants)) {
                int32_t *slot_ptr = (int32_t *)((uint8_t *)constants + g_off_s2const_slots);
                if (*slot_ptr < 6) {
                    patched_from = *slot_ptr;
                    *slot_ptr = 6;
                }
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        patched_from = -1;
    }

    if (patched_from >= 0 && !g_slots_patched_logged) {
        g_slots_patched_logged = true;
        s2cp_log(1, "DifficultyModifiersSwitchableSlots patched %d -> 6", (int)patched_from);
    }
}

static Il2CppObject *get_active_player_profile_obj(void) {
    if (!g_il2cpp.ready || !g_il2cpp.field_static_get_value || !g_fld_fw_profile_mgr) {
        return NULL;
    }

    Il2CppObject *mgr = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        g_il2cpp.field_static_get_value(g_fld_fw_profile_mgr, &mgr);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        mgr = NULL;
    }

    if (!mgr || !s2cp_is_readable_ptr(mgr, 16u)) {
        return NULL;
    }

    Il2CppObject *profile = NULL;
    Il2CppClass *mgr_cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(mgr) : NULL;

    const MethodInfo *mi_get_prof = find_method_hierarchy(mgr_cls, "get_ActiveProfile", 0);
    if (!mi_get_prof) {
        mi_get_prof = find_method_hierarchy(mgr_cls, "get_Profile", 0);
    }
    if (!mi_get_prof && g_mi_iprofile_mgr_get_act &&
        s2cp_il2cpp_get_method_ptr(g_mi_iprofile_mgr_get_act) != NULL) {
        mi_get_prof = g_mi_iprofile_mgr_get_act;
    }

    if (mi_get_prof) {
        bool ok = false;
        profile = s2cp_il2cpp_invoke_safe(mi_get_prof, mgr, NULL, &ok);
        if (!ok) {
            profile = NULL;
        }
    }

    if (!profile && mgr_cls) {
        int32_t off_prof = s2cp_il2cpp_get_field_offset(mgr_cls, "<Profile>k__BackingField");
        if (off_prof >= 0) {
            profile = read_ptr_at(mgr, off_prof);
        }
    }

    if (!profile || !s2cp_is_readable_ptr(profile, 32u)) {
        return NULL;
    }
    if (g_cls_player_profile && g_il2cpp.object_get_class) {
        Il2CppClass *pcls = g_il2cpp.object_get_class(profile);
        if (pcls && !is_class_or_subclass(pcls, g_cls_player_profile)) {
            return NULL;
        }
    }
    return profile;
}

static void ensure_active_profile_slots_six(void) {
    if (!g_il2cpp.ready || !g_il2cpp.array_new ||
        !g_cls_depot_res_id || g_off_profile_active_mods < 0) {
        return;
    }

    Il2CppObject *profile = get_active_player_profile_obj();
    if (!profile || !s2cp_is_readable_ptr(profile, (size_t)g_off_profile_active_mods + sizeof(void *))) {
        return;
    }

    s2cp_veh_guard_t guard;

    Il2CppArray *cur_arr = (Il2CppArray *)read_ptr_at(profile, g_off_profile_active_mods);
    uint32_t cur_len = 0u;
    Il2CppObject **cur_elems = NULL;
    if (cur_arr) {
        cur_elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(cur_arr, &cur_len);
        if (cur_len >= 6u) {
            return;
        }
    }

    Il2CppArray *new_arr = NULL;
    volatile bool resized = false;
    if (S2CP_VEH_TRY(&guard)) {
        new_arr = g_il2cpp.array_new(g_cls_depot_res_id, 6u);
        if (new_arr) {
            uint32_t new_len = 0u;
            Il2CppObject **new_elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(new_arr, &new_len);
            if (new_elems && new_len >= 6u) {
                uint32_t copy_n = (cur_elems && cur_len < 6u) ? cur_len : 0u;
                for (uint32_t i = 0u; i < copy_n; ++i) {
                    new_elems[i] = cur_elems[i];
                }
                for (uint32_t i = copy_n; i < 6u; ++i) {
                    new_elems[i] = NULL;
                }
                *(Il2CppArray **)((uint8_t *)profile + g_off_profile_active_mods) = new_arr;
                resized = true;
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        resized = false;
    }

    if (resized && !g_profile_slots_logged) {
        g_profile_slots_logged = true;
        s2cp_log(1, "ActiveDifficultyModifiers resized %u -> 6 on active PlayerProfile", (unsigned)cur_len);
    }
}

static void hk_s2const_ctor(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_s2const_ctor) {
        orig_s2const_ctor(self, mi);
    }
    if (self && g_off_s2const_slots >= 0) {
        volatile int32_t prev = -1;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            uint8_t *addr = (uint8_t *)self + g_off_s2const_slots;
            if (s2cp_is_readable_ptr(addr, sizeof(int32_t))) {
                int32_t *p = (int32_t *)addr;
                if (*p != 6) {
                    prev = *p;
                    *p = 6;
                }
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            prev = -1;
        }
        if (prev >= 0 && !g_slots_patched_logged) {
            g_slots_patched_logged = true;
            s2cp_log(1, "Synthetik2Constants..ctor: DifficultyModifiersSwitchableSlots %d -> 6", (int)prev);
        }
    }
}

static void hk_s2profile_init(Il2CppObject *self, const MethodInfo *mi) {
    ensure_switchable_slots_six();
    if (orig_s2profile_init) {
        orig_s2profile_init(self, mi);
    }
}

static void hk_lobby_init_mods(Il2CppObject *self, const MethodInfo *mi) {
    ensure_switchable_slots_six();
    ensure_active_profile_slots_six();
    if (orig_lobby_init_mods) {
        orig_lobby_init_mods(self, mi);
    }
}

static Il2CppObject *hk_lobby_get_swappable(Il2CppObject *self, const MethodInfo *mi) {
    ensure_switchable_slots_six();
    ensure_active_profile_slots_six();
    return orig_lobby_get_swappable ? orig_lobby_get_swappable(self, mi) : NULL;
}

/* ---------------- R8: Pin S2CoopPlus [777001_1001] Across Multiplayer Lobbies & Self-Heal ---------------- */

static volatile LONG g_in_depot_update_sel = 0;
static volatile LONG g_in_depot_init_save  = 0;

static bool is_depot_id_bytes_s2cp(const uint8_t *depot_id_bytes) {
    if (!depot_id_bytes) {
        return false;
    }
    int32_t hdr = (int32_t)g_il2cpp.object_header_size;
    int32_t cr_rel = (g_off_depotid_creator >= hdr) ? (g_off_depotid_creator - hdr) : 0;
    int32_t id_rel = (g_off_depotid_id >= hdr) ? (g_off_depotid_id - hdr) : 8;
    if (!s2cp_is_readable_ptr(depot_id_bytes + cr_rel, sizeof(int64_t)) ||
        !s2cp_is_readable_ptr(depot_id_bytes + id_rel, sizeof(int32_t))) {
        return false;
    }
    int64_t creator  = *(const int64_t *)(depot_id_bytes + cr_rel);
    int32_t depot_id = *(const int32_t *)(depot_id_bytes + id_rel);
    return (creator == 777001LL && depot_id == 1001);
}

static bool is_depot_obj_s2cp(Il2CppObject *depot_obj) {
    if (!depot_obj || !s2cp_is_readable_ptr(depot_obj, 48u)) {
        return false;
    }
    int32_t off_did = (g_off_depot_depot_id >= 0) ? g_off_depot_depot_id : 0x20;
    return is_depot_id_bytes_s2cp((const uint8_t *)depot_obj + off_did);
}

static Il2CppObject *find_s2cp_depot_in_list(Il2CppObject *depot_list) {
    if (!depot_list || !s2cp_is_readable_ptr(depot_list, 32u)) {
        return NULL;
    }
    ensure_list_offsets(depot_list);
    if (g_off_list_items < 0 || g_off_list_size < 0) {
        return NULL;
    }

    Il2CppObject *found = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        int32_t cnt = read_i32_at(depot_list, g_off_list_size);
        Il2CppArray *arr = (Il2CppArray *)read_ptr_at(depot_list, g_off_list_items);
        if (arr && cnt > 0) {
            uint32_t cap = 0u;
            Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
            uint32_t limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
            for (uint32_t i = 0u; elems && i < limit; ++i) {
                if (elems[i] && is_depot_obj_s2cp(elems[i])) {
                    found = elems[i];
                    break;
                }
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        found = NULL;
    }
    return found;
}

static Il2CppObject *find_s2cp_depot_object(void) {
    if (!g_il2cpp.ready || !g_il2cpp.field_static_get_value || !g_fld_fw_depot_mgr) {
        return NULL;
    }

    Il2CppObject *ddm = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        g_il2cpp.field_static_get_value(g_fld_fw_depot_mgr, &ddm);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        ddm = NULL;
    }

    if (!ddm || !s2cp_is_readable_ptr(ddm, 40u)) {
        return NULL;
    }

    int32_t off_avail  = (g_off_ddm_available >= 0) ? g_off_ddm_available : 0x20;
    int32_t off_loaded = (g_off_ddm_loaded >= 0) ? g_off_ddm_loaded : 0x18;

    Il2CppObject *avail_list = read_ptr_at(ddm, off_avail);
    Il2CppObject *found = find_s2cp_depot_in_list(avail_list);
    if (found) {
        return found;
    }

    Il2CppObject *loaded_list = read_ptr_at(ddm, off_loaded);
    return find_s2cp_depot_in_list(loaded_list);
}

static void hk_depot_update_selected_list(Il2CppObject *self,
                                          Il2CppObject *new_selected_depots,
                                          const MethodInfo *mi) {
    if (new_selected_depots && s2cp_is_readable_ptr(new_selected_depots, 32u) &&
        InterlockedCompareExchange(&g_in_depot_update_sel, 1, 0) == 0) {
        if (!find_s2cp_depot_in_list(new_selected_depots)) {
            Il2CppObject *s2cp_depot = find_s2cp_depot_object();
            if (s2cp_depot) {
                Il2CppClass *lcls = g_il2cpp.object_get_class
                                        ? g_il2cpp.object_get_class(new_selected_depots)
                                        : NULL;
                const MethodInfo *mi_add = lcls ? s2cp_il2cpp_find_method(lcls, "Add", 1) : NULL;
                if (mi_add) {
                    void *args[1] = { s2cp_depot };
                    bool ok = false;
                    (void)s2cp_il2cpp_invoke_safe(mi_add, new_selected_depots, args, &ok);
                    if (ok) {
                        s2cp_log(1, "DepotSelector.UpdateSelectedList: pinned S2CoopPlus [777001_1001] into selection");
                    }
                }
            }
        }
        InterlockedExchange(&g_in_depot_update_sel, 0);
    }

    if (orig_depot_update_sel) {
        orig_depot_update_sel(self, new_selected_depots, mi);
    }
}

static void hk_depot_init_from_save(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_depot_init_save) {
        orig_depot_init_save(self, mi);
    }
    if (!self || !s2cp_is_readable_ptr(self, 32u) ||
        InterlockedCompareExchange(&g_in_depot_init_save, 1, 0) != 0) {
        return;
    }

    bool already_selected   = false;
    bool repaired_unselected = false;

    int32_t off_sel_list = (g_off_depotsel_list >= 0) ? g_off_depotsel_list : 0x10;
    Il2CppObject *sel_list = read_ptr_at(self, off_sel_list);
    if (sel_list && s2cp_is_readable_ptr(sel_list, 32u)) {
        ensure_list_offsets(sel_list);
        if (g_off_list_items >= 0 && g_off_list_size >= 0) {
            int32_t hdr = (int32_t)g_il2cpp.object_header_size;
            int32_t id_rel  = (g_off_depotsel_id >= hdr) ? (g_off_depotsel_id - hdr) : 0;
            int32_t sel_rel = (g_off_depotsel_selected >= hdr) ? (g_off_depotsel_selected - hdr) : 0x18;

            s2cp_veh_guard_t guard;
            if (S2CP_VEH_TRY(&guard)) {
                int32_t cnt = read_i32_at(sel_list, g_off_list_size);
                Il2CppArray *arr = (Il2CppArray *)read_ptr_at(sel_list, g_off_list_items);
                if (arr && cnt > 0) {
                    uint32_t cap = 0u;
                    uint8_t *base = (uint8_t *)s2cp_il2cpp_get_array_data(arr, &cap);
                    uint32_t byte_len = (g_il2cpp.array_get_byte_length && cap > 0u)
                                            ? g_il2cpp.array_get_byte_length(arr) : 0u;
                    uint32_t stride = (cap > 0u && byte_len > 0u && (byte_len % cap) == 0u)
                                          ? (byte_len / cap) : 32u;
                    if (base && stride >= 24u && stride <= 128u &&
                        (uint32_t)sel_rel < stride && (uint32_t)(id_rel + 12) <= stride) {
                        uint32_t limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
                        for (uint32_t i = 0u; i < limit; ++i) {
                            uint8_t *elem = base + (size_t)i * stride;
                            if (is_depot_id_bytes_s2cp(elem + id_rel)) {
                                if (elem[sel_rel] != 0u) {
                                    already_selected = true;
                                } else {
                                    elem[sel_rel] = 1u;
                                    repaired_unselected = true;
                                }
                                break;
                            }
                        }
                    }
                }
                S2CP_VEH_END(&guard);
            } else {
                S2CP_VEH_END(&guard);
            }
        }
    }

    if (repaired_unselected) {
        bool ok = false;
        if (g_mi_depotsel_validate) {
            (void)s2cp_il2cpp_invoke_safe(g_mi_depotsel_validate, self, NULL, &ok);
        }
        if (g_mi_depotsel_save) {
            (void)s2cp_il2cpp_invoke_safe(g_mi_depotsel_save, self, NULL, &ok);
        }
        s2cp_log(1, "DepotSelector.InitializeDepotSelectionFromSave: re-enabled S2CoopPlus [777001_1001] in DepotSelection.json");
    } else if (!already_selected && g_mi_depotsel_add) {
        Il2CppObject *s2cp_depot = find_s2cp_depot_object();
        if (s2cp_depot) {
            uint8_t save_flag = 0u;
            void *args[2] = { s2cp_depot, &save_flag };
            bool ok = false;
            (void)s2cp_il2cpp_invoke_safe(g_mi_depotsel_add, self, args, &ok);
            if (ok) {
                if (g_mi_depotsel_validate) {
                    (void)s2cp_il2cpp_invoke_safe(g_mi_depotsel_validate, self, NULL, &ok);
                }
                if (g_mi_depotsel_save) {
                    (void)s2cp_il2cpp_invoke_safe(g_mi_depotsel_save, self, NULL, &ok);
                }
                s2cp_log(1, "DepotSelector.InitializeDepotSelectionFromSave: auto-restored S2CoopPlus [777001_1001] into DepotSelection.json");
            }
        }
    }

    InterlockedExchange(&g_in_depot_init_save, 0);
}

static Il2CppObject *hk_lobby_get_loaded_depot_ids(const MethodInfo *mi) {
    Il2CppObject *list = orig_lobby_get_loaded_depots ? orig_lobby_get_loaded_depots(mi) : NULL;
    if (!list || !s2cp_is_readable_ptr(list, 32u)) {
        return list;
    }

    ensure_list_offsets(list);
    if (g_off_list_items < 0 || g_off_list_size < 0) {
        return list;
    }

    int32_t removed = 0;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        int32_t cnt = read_i32_at(list, g_off_list_size);
        Il2CppArray *arr = (Il2CppArray *)read_ptr_at(list, g_off_list_items);
        if (arr && cnt > 0) {
            uint32_t cap = 0u;
            uint8_t *base = (uint8_t *)s2cp_il2cpp_get_array_data(arr, &cap);
            uint32_t byte_len = (g_il2cpp.array_get_byte_length && cap > 0u)
                                    ? g_il2cpp.array_get_byte_length(arr) : 0u;
            uint32_t stride = (cap > 0u && byte_len > 0u && (byte_len % cap) == 0u)
                                  ? (byte_len / cap) : 16u;
            if (base && stride >= 12u && stride <= 64u) {
                uint32_t limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
                uint32_t write_idx = 0u;
                for (uint32_t i = 0u; i < limit; ++i) {
                    uint8_t *src = base + (size_t)i * stride;
                    if (is_depot_id_bytes_s2cp(src)) {
                        ++removed;
                        continue;
                    }
                    if (write_idx != i) {
                        memmove(base + (size_t)write_idx * stride, src, stride);
                    }
                    ++write_idx;
                }
                if (removed > 0) {
                    if (write_idx < limit) {
                        memset(base + (size_t)write_idx * stride, 0,
                               (size_t)(limit - write_idx) * stride);
                    }
                    *(int32_t *)((uint8_t *)list + g_off_list_size) = (int32_t)write_idx;
                    int32_t off_ver = (g_off_list_version >= 0) ? g_off_list_version : 0x1C;
                    if (s2cp_is_readable_ptr((uint8_t *)list + off_ver, sizeof(int32_t))) {
                        *(int32_t *)((uint8_t *)list + off_ver) += 1;
                    }
                }
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        removed = 0;
    }

    if (removed > 0) {
        s2cp_log(1, "S2LobbyManager.GetCurrentlyLoadedDepotIDs: filtered S2CoopPlus [777001_1001] from join-prompt mismatch check (removed=%d)",
                 (int)removed);
    }
    return list;
}

static void hk_entmgr_start(Il2CppObject *self, const MethodInfo *mi) {
    g_entity_mgr = self;
    if (orig_entmgr_start) orig_entmgr_start(self, mi);
}

static void hk_entmgr_destroy(Il2CppObject *self, const MethodInfo *mi) {
    if (g_entity_mgr == self) g_entity_mgr = NULL;
    g_active_gamemode = NULL;
    if (g_gp_cs_init) {
        EnterCriticalSection(&g_gp_cs);
        g_floor_chests_count = 0u;
        LeaveCriticalSection(&g_gp_cs);
    }
    if (orig_entmgr_destroy) orig_entmgr_destroy(self, mi);
}

static bool invoke_get_f32(const MethodInfo *mi, Il2CppObject *obj, float *out) {
    if (!mi || !obj || !out || !g_il2cpp.object_unbox || !s2cp_is_readable_ptr(obj, 16u)) {
        return false;
    }
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (!ok || !res) {
        return false;
    }
    const float *v = (const float *)g_il2cpp.object_unbox(res);
    if (!v || !s2cp_is_readable_ptr(v, sizeof(float)) || !isfinite(*v)) {
        return false;
    }
    *out = *v;
    return true;
}

static bool invoke_set_f32(const MethodInfo *mi, Il2CppObject *obj, float v) {
    if (!mi || !obj || !isfinite(v) || !s2cp_is_readable_ptr(obj, 16u)) {
        return false;
    }
    void *args[1] = { &v };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, args, &ok);
    return ok;
}

static bool invoke_get_mvp(const MethodInfo *mi, Il2CppObject *obj, s2cp_mod_value_pair_t *out) {
    if (!mi || !obj || !out || !g_il2cpp.object_unbox || !s2cp_is_readable_ptr(obj, 16u)) {
        return false;
    }
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (!ok || !res) {
        return false;
    }
    const s2cp_mod_value_pair_t *v = (const s2cp_mod_value_pair_t *)g_il2cpp.object_unbox(res);
    if (!v || !s2cp_is_readable_ptr(v, sizeof(s2cp_mod_value_pair_t))) {
        return false;
    }
    if (!isfinite(v->flat) || !isfinite(v->mod)) {
        return false;
    }
    *out = *v;
    return true;
}

static bool invoke_set_mvp(const MethodInfo *mi, Il2CppObject *obj, s2cp_mod_value_pair_t v) {
    if (!mi || !obj || !isfinite(v.flat) || !isfinite(v.mod) || !s2cp_is_readable_ptr(obj, 16u)) {
        return false;
    }
    void *args[1] = { &v };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, args, &ok);
    return ok;
}

static bool scale_mvp_stat(Il2CppObject *stats,
                           const MethodInfo *mi_get,
                           const MethodInfo *mi_set,
                           float mult_factor,
                           float flat_add) {
    s2cp_mod_value_pair_t mvp;
    if (!invoke_get_mvp(mi_get, stats, &mvp)) {
        return false;
    }
    if (fabsf(mult_factor - 1.0f) > 1e-5f) {
        if (fabsf(mvp.flat) > 1e-4f) {
            mvp.flat *= mult_factor;
        } else {
            mvp.mod += (mult_factor - 1.0f);
        }
    }
    if (fabsf(flat_add) > 1e-5f) {
        mvp.flat += flat_add;
    }
    return invoke_set_mvp(mi_set, stats, mvp);
}

static bool is_shield_defender_drone_id(int32_t sub_id) {
    /* Official 0_0 DepotResIDs:
     * 802395881  Ball Defender
     * 395143250  Proto Ball Defender
     * 2044715377 Heavy Proto Ball Defender
     * 1266335177 Ball Defender Chrono
     * 500727718  Shield Link Drone
     */
    return (sub_id == 802395881 ||
            sub_id == 395143250 ||
            sub_id == 2044715377 ||
            sub_id == 1266335177 ||
            sub_id == 500727718);
}

static bool read_safe_depot_subid_00(Il2CppObject *res_id_obj, int32_t *out_subid) {
    if (!res_id_obj || !out_subid || !s2cp_is_readable_ptr(res_id_obj, 24u)) {
        return false;
    }
    if (g_cls_depot_res_id && g_il2cpp.object_get_class) {
        Il2CppClass *cls = g_il2cpp.object_get_class(res_id_obj);
        if (cls && !is_class_or_subclass(cls, g_cls_depot_res_id)) {
            return false;
        }
    }
    return read_depot_resource_subid(res_id_obj, 0LL, 0, out_subid);
}

static bool get_entity_depot_subid_00(Il2CppObject *entity, int32_t *out_subid) {
    if (!entity || !out_subid || !s2cp_is_readable_ptr(entity, 64u)) {
        return false;
    }
    Il2CppObject *res_id_obj = (g_off_ent_depot_resid >= 0) ? read_ptr_at(entity, g_off_ent_depot_resid) : NULL;
    if (!res_id_obj && g_mi_ent_get_depot_resid) {
        bool ok = false;
        res_id_obj = s2cp_il2cpp_invoke_safe(g_mi_ent_get_depot_resid, entity, NULL, &ok);
        if (!ok) res_id_obj = NULL;
    }
    return read_safe_depot_subid_00(res_id_obj, out_subid);
}

static Il2CppObject *get_entity_class_obj(Il2CppObject *entity) {
    if (!entity || !s2cp_is_readable_ptr(entity, 64u)) {
        return NULL;
    }
    Il2CppObject *ec = (g_off_ent_class >= 0) ? read_ptr_at(entity, g_off_ent_class) : NULL;
    if ((!ec || !s2cp_is_readable_ptr(ec, 32u)) && g_mi_ent_get_class) {
        bool ok = false;
        ec = s2cp_il2cpp_invoke_safe(g_mi_ent_get_class, entity, NULL, &ok);
        if (!ok) ec = NULL;
    }
    return (ec && s2cp_is_readable_ptr(ec, 32u)) ? ec : NULL;
}

static bool invoke_set_i32(const MethodInfo *mi, Il2CppObject *obj, int32_t v) {
    if (!mi || !obj || !s2cp_is_readable_ptr(obj, 16u)) {
        return false;
    }
    void *args[1] = { &v };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi, obj, args, &ok);
    return ok;
}

static Il2CppObject *get_stats_owner_entity(Il2CppObject *stats) {
    if (!stats || !s2cp_is_readable_ptr(stats, 32u)) {
        return NULL;
    }
    Il2CppObject *ent = (g_off_gec_entity >= 0) ? read_ptr_at(stats, g_off_gec_entity) : NULL;
    if ((!ent || !s2cp_is_readable_ptr(ent, 64u)) && g_mi_stats_get_entity) {
        bool ok = false;
        ent = s2cp_il2cpp_invoke_safe(g_mi_stats_get_entity, stats, NULL, &ok);
        if (!ok) ent = NULL;
    }
    return (ent && s2cp_is_readable_ptr(ent, 64u)) ? ent : NULL;
}

static bool is_hostile_nonboss_entity(Il2CppObject *ent) {
    if (!ent || !s2cp_is_readable_ptr(ent, 64u)) return false;
    if (g_off_ent_is_player >= 0 && read_bool_at(ent, g_off_ent_is_player)) return false;
    if (g_off_ent_is_boss >= 0 && read_bool_at(ent, g_off_ent_is_boss)) return false;
    if (g_off_ent_is_shop >= 0 && read_bool_at(ent, g_off_ent_is_shop)) return false;
    if (g_off_ent_is_chest >= 0 && read_bool_at(ent, g_off_ent_is_chest)) return false;
    if (g_off_ent_is_pickup >= 0 && read_bool_at(ent, g_off_ent_is_pickup)) return false;
    if (g_mi_ent_is_trap && invoke_bool0(g_mi_ent_is_trap, ent, false)) return false;

    /* Protect player allies/summons/turrets by checking team against local/first player. */
    if (g_off_ent_team >= 0 && g_entity_mgr && s2cp_is_readable_ptr(g_entity_mgr, 32u)) {
        Il2CppObject *ent_team = read_ptr_at(ent, g_off_ent_team);
        if (ent_team && s2cp_is_readable_ptr(ent_team, 16u)) {
            Il2CppObject *players[8];
            size_t pcount = collect_players(players);
            if (pcount > 0u && players[0] && s2cp_is_readable_ptr(players[0], 64u)) {
                Il2CppObject *player_team = read_ptr_at(players[0], g_off_ent_team);
                if (player_team && ent_team == player_team) {
                    return false;
                }
            }
        }
    }
    return true;
}

static bool tracked_key_contains(const uint64_t *arr, size_t count, uint64_t key) {
    for (size_t i = 0u; i < count; ++i) {
        if (arr[i] == key) return true;
    }
    return false;
}

static bool tracked_key_try_insert(uint64_t *arr, size_t *count, size_t cap, uint64_t key) {
    if (tracked_key_contains(arr, *count, key)) {
        return false;
    }
    if (*count < cap) {
        arr[(*count)++] = key;
    } else if (cap > 0u) {
        arr[(size_t)(key % (uint64_t)cap)] = key;
    }
    return true;
}

static float drop_rng_next_unit(void) {
    uint64_t z;
    EnterCriticalSection(&g_gp_cs);
    g_drop_rng_state += 0x9E3779B97F4A7C15ULL;
    z = g_drop_rng_state;
    LeaveCriticalSection(&g_gp_cs);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z = z ^ (z >> 31);
    return (float)((z >> 40) & 0xFFFFFFULL) / 16777216.0f;
}

static void maybe_apply_host_entity_balance(Il2CppObject *entity) {
    if (!g_il2cpp.ready || !entity || g_cfg.vanilla_balance) {
        return;
    }
    if (s2cp_net_is_multiplayer() && !s2cp_net_is_host()) {
        return;
    }
    bool rival_arming = false;
    if (g_gp_cs_init) {
        EnterCriticalSection(&g_gp_cs);
        rival_arming = (g_rival_active && g_rival_arm_window_sec > 0.0f);
        LeaveCriticalSection(&g_gp_cs);
    }
    if (g_cfg.elite_power_scale <= 0.001f && !g_cfg.fix_shield_drone_plating && !rival_arming) {
        return;
    }
    if (!is_hostile_nonboss_entity(entity)) {
        return;
    }

    uint32_t eid = (g_off_ent_id >= 0) ? (uint32_t)read_i32_at(entity, g_off_ent_id) : 0u;
    uint64_t track_key = (eid != 0u) ? (uint64_t)eid : (0x8000000000000000ULL | (uint64_t)(uintptr_t)entity);

    Il2CppObject *stats = (g_off_ent_stats >= 0) ? read_ptr_at(entity, g_off_ent_stats) : NULL;
    if (!stats || !s2cp_is_readable_ptr(stats, 32u)) {
        return;
    }

    /* Ensure stats are initialized before scaling. */
    s2cp_mod_value_pair_t max_hp_check;
    float cur_hp_check = 0.0f;
    bool has_max_hp = invoke_get_mvp(g_mi_stats_get_max_hp, stats, &max_hp_check);
    bool has_cur_hp_chk = invoke_get_f32(g_mi_stats_get_cur_hp, stats, &cur_hp_check);
    if (!has_max_hp || (max_hp_check.flat <= 1.0f && (!has_cur_hp_chk || cur_hp_check <= 1.0f))) {
        return;
    }

    bool is_complex = false;
    if (g_cls_entity_complex_stats && g_il2cpp.object_get_class) {
        Il2CppClass *scls = g_il2cpp.object_get_class(stats);
        if (scls && is_class_or_subclass(scls, g_cls_entity_complex_stats)) {
            is_complex = true;
        }
    }

    int32_t sub_id = 0;
    bool has_sub_id = get_entity_depot_subid_00(entity, &sub_id);
    Il2CppObject *ec = get_entity_class_obj(entity);
    int32_t rank = (ec && g_mi_ec_get_rank) ? invoke_i32_0(g_mi_ec_get_rank, ec, 0) : 0;

    if (!g_balance_probe_logged) {
        g_balance_probe_logged = true;
        s2cp_log(1, "Balance probe (first hostile): eid=%u sub_id=%d rank=%d complex=%d maxHP=(flat=%.1f,mod=%.2f) curHP=%.1f",
                 (unsigned)eid, has_sub_id ? (int)sub_id : -1, (int)rank, is_complex ? 1 : 0,
                 max_hp_check.flat, max_hp_check.mod, cur_hp_check);
    }

    /* Item 3: Cap starting MaxPlating/CurrentPlating on non-boss hostiles & reduce Ball Defender MaxShield by -35%. */
    if (g_cfg.fix_shield_drone_plating && is_complex) {
        bool is_drone = has_sub_id && is_shield_defender_drone_id(sub_id);
        int32_t pl_cap = is_drone ? 3 : 4;
        if (g_mi_cstats_get_max_pl && g_mi_cstats_set_max_pl) {
            int32_t max_pl = invoke_i32_0(g_mi_cstats_get_max_pl, stats, 0);
            if (max_pl > pl_cap) {
                (void)invoke_set_i32(g_mi_cstats_set_max_pl, stats, pl_cap);
            }
        }
        if (g_mi_cstats_get_cur_pl && g_mi_cstats_set_cur_pl) {
            int32_t cur_pl = invoke_i32_0(g_mi_cstats_get_cur_pl, stats, 0);
            if (cur_pl > pl_cap) {
                (void)invoke_set_i32(g_mi_cstats_set_cur_pl, stats, pl_cap);
            }
        }

        if (is_drone) {
            bool should_nerf = false;
            size_t nerf_idx = 0u;
            EnterCriticalSection(&g_gp_cs);
            if (!tracked_key_contains(g_drone_nerfed_keys, g_drone_nerfed_count, track_key)) {
                should_nerf = true;
            }
            LeaveCriticalSection(&g_gp_cs);

            if (should_nerf) {
                s2cp_mod_value_pair_t sh_mvp;
                if (invoke_get_mvp(g_mi_cstats_get_max_sh, stats, &sh_mvp) && sh_mvp.flat > 1.0f) {
                    float old_cur_sh = 0.0f;
                    bool has_cur_sh = invoke_get_f32(g_mi_cstats_get_cur_sh, stats, &old_cur_sh);
                    if (scale_mvp_stat(stats, g_mi_cstats_get_max_sh, g_mi_cstats_set_max_sh, 0.65f, 0.0f)) {
                        if (has_cur_sh && old_cur_sh > 0.0f) {
                            (void)invoke_set_f32(g_mi_cstats_set_cur_sh, stats, old_cur_sh * 0.65f);
                        }
                        EnterCriticalSection(&g_gp_cs);
                        (void)tracked_key_try_insert(g_drone_nerfed_keys, &g_drone_nerfed_count, S2CP_DRONE_TRACK_CAP, track_key);
                        nerf_idx = g_drone_nerfed_count;
                        LeaveCriticalSection(&g_gp_cs);
                        s2cp_log((nerf_idx <= 6u) ? 1 : 2,
                                 "Balance Item3: Shield drone 0_0_%d (eid=%u) MaxShield -35%% (flat %.1f->%.1f)",
                                 (int)sub_id, (unsigned)eid, sh_mvp.flat, sh_mvp.flat * 0.65f);
                    }
                }
            }
        }
    }

    /* Item 2: Strengthen Elite enemies (Rank >= 1) scaled by ElitePowerScale and player count. */
    if (g_cfg.elite_power_scale > 0.001f && rank >= 1) {
        bool already_buffed = false;
        EnterCriticalSection(&g_gp_cs);
        already_buffed = tracked_key_contains(g_elite_buffed_keys, g_elite_buffed_count, track_key);
        LeaveCriticalSection(&g_gp_cs);

        if (!already_buffed) {
            uint32_t pcount = (g_last_player_count >= 1u) ? (uint32_t)g_last_player_count : 1u;
            float extra_p   = (pcount > 1u) ? (float)(pcount - 1u) : 0.0f;
            float sc        = g_cfg.elite_power_scale;
            float hp_mult   = 1.0f + (0.60f + 0.25f * extra_p) * sc;
            float sh_mult   = 1.0f + (0.40f + 0.15f * extra_p) * sc;
            float dmg_mult  = 1.0f + 0.20f * sc;
            float fr_mult   = 1.0f + 0.15f * sc;
            float spd_mult  = 1.0f + 0.10f * sc;
            float armor_add = 15.0f * sc;

            float old_cur_hp = 0.0f;
            bool has_cur_hp = invoke_get_f32(g_mi_stats_get_cur_hp, stats, &old_cur_hp);
            bool hp_ok = scale_mvp_stat(stats, g_mi_stats_get_max_hp, g_mi_stats_set_max_hp, hp_mult, 0.0f);
            if (hp_ok && has_cur_hp && old_cur_hp > 0.0f) {
                (void)invoke_set_f32(g_mi_stats_set_cur_hp, stats, old_cur_hp * hp_mult);
            }

            if (is_complex) {
                float old_cur_sh = 0.0f;
                bool has_cur_sh = invoke_get_f32(g_mi_cstats_get_cur_sh, stats, &old_cur_sh);
                s2cp_mod_value_pair_t sh_cur_mvp;
                if (invoke_get_mvp(g_mi_cstats_get_max_sh, stats, &sh_cur_mvp) && sh_cur_mvp.flat > 0.5f) {
                    if (scale_mvp_stat(stats, g_mi_cstats_get_max_sh, g_mi_cstats_set_max_sh, sh_mult, 0.0f) &&
                        has_cur_sh && old_cur_sh > 0.0f) {
                        (void)invoke_set_f32(g_mi_cstats_set_cur_sh, stats, old_cur_sh * sh_mult);
                    }
                }
                (void)scale_mvp_stat(stats, g_mi_cstats_get_dmg, g_mi_cstats_set_dmg, dmg_mult, 0.0f);
                (void)scale_mvp_stat(stats, g_mi_cstats_get_fr, g_mi_cstats_set_fr, fr_mult, 0.0f);
                (void)scale_mvp_stat(stats, g_mi_cstats_get_spd, g_mi_cstats_set_spd, spd_mult, 0.0f);
                (void)scale_mvp_stat(stats, g_mi_cstats_get_armor, g_mi_cstats_set_armor, 1.0f, armor_add);
            }

            size_t elite_idx = 0u;
            EnterCriticalSection(&g_gp_cs);
            (void)tracked_key_try_insert(g_elite_buffed_keys, &g_elite_buffed_count, S2CP_ELITE_TRACK_CAP, track_key);
            elite_idx = g_elite_buffed_count;
            LeaveCriticalSection(&g_gp_cs);

            s2cp_log((elite_idx <= 8u) ? 1 : 2,
                     "Balance Item2: Elite buffed (eid=%u sub_id=%d rank=%d players=%u scale=%.2f hp=%.2fx sh=%.2fx dmg=%.2fx fr=%.2fx spd=%.2fx armor=+%.1f)",
                     (unsigned)eid, has_sub_id ? (int)sub_id : -1, (int)rank, (unsigned)pcount, sc,
                     hp_mult, sh_mult, dmg_mult, fr_mult, spd_mult, armor_add);
        }
    }

    /* v1.6.0 Judge Contractor: arm newly spawned contract fighters matching expected role sub_ids. */
    if (has_sub_id && rival_arming) {
        int matched_slot = -1;
        uint8_t role_idx = 0u, perk_a = 0u, perk_b = S2CP_RIVAL_PERK_NONE, wpn_idx = 0u, sq_sz = 0u;
        float hp_bonus = 0.15f;

        EnterCriticalSection(&g_gp_cs);
        if (g_rival_active && g_rival_arm_window_sec > 0.0f) {
            bool already_slot = false;
            for (uint8_t i = 0u; i < g_rival_squad_size && i < S2CP_RIVAL_MAX_SQUAD; ++i) {
                if (g_rival_slots[i].armed &&
                    ((eid != 0u && g_rival_slots[i].eid == eid) || g_rival_slots[i].entity_key == track_key)) {
                    already_slot = true;
                    break;
                }
            }
            if (!already_slot) {
                for (uint8_t i = 0u; i < g_rival_squad_size && i < S2CP_RIVAL_MAX_SQUAD; ++i) {
                    uint8_t r = g_rival_slots[i].role;
                    if (!g_rival_slots[i].armed && r < S2CP_RIVAL_ROLE_COUNT &&
                        kRivalRoles[r].entity_sub_id == sub_id) {
                        g_rival_slots[i].armed      = true;
                        g_rival_slots[i].dead       = false;
                        g_rival_slots[i].eid        = eid;
                        g_rival_slots[i].entity_key = track_key;
                        matched_slot = (int)i;
                        role_idx     = r;
                        perk_a       = g_rival_slots[i].perk_a;
                        perk_b       = g_rival_slots[i].perk_b;
                        wpn_idx      = g_rival_slots[i].weapon_idx;
                        sq_sz        = g_rival_squad_size;
                        hp_bonus     = g_rival_hp_bonus_mod;
                        break;
                    }
                }
            }
        }
        LeaveCriticalSection(&g_gp_cs);

        if (matched_slot >= 0) {
            bool ok_a = apply_depot_action_to_entity(S2CP_RIVAL_PERK_ACT_BASE + (uint32_t)perk_a, entity);
            bool ok_b = false;
            if (perk_b != S2CP_RIVAL_PERK_NONE && perk_b < S2CP_RIVAL_PERK_COUNT) {
                ok_b = apply_depot_action_to_entity(S2CP_RIVAL_PERK_ACT_BASE + (uint32_t)perk_b, entity);
            }
            uint32_t wpn_act = s2cp_rival_weapon_action_id(wpn_idx);
            bool ok_w = apply_depot_action_to_entity(wpn_act, entity);

            float hp_mult = 1.0f + hp_bonus;
            float old_cur_hp = 0.0f;
            bool has_cur_hp = invoke_get_f32(g_mi_stats_get_cur_hp, stats, &old_cur_hp);
            if (scale_mvp_stat(stats, g_mi_stats_get_max_hp, g_mi_stats_set_max_hp, hp_mult, 0.0f) &&
                has_cur_hp && old_cur_hp > 0.0f) {
                (void)invoke_set_f32(g_mi_stats_set_cur_hp, stats, old_cur_hp * hp_mult);
            }

            s2cp_log(1, "Judge Contract member armed (slot=%d/%u eid=%u role=%u sub_id=%d perks=%u[%d],%u[%d] wpn=%u[%d] hp=%.2fx)",
                     matched_slot + 1, (unsigned)sq_sz, (unsigned)eid, (unsigned)role_idx, (int)sub_id,
                     (unsigned)perk_a, ok_a ? 1 : 0, (unsigned)perk_b, ok_b ? 1 : 0,
                     (unsigned)wpn_act, ok_w ? 1 : 0, hp_mult);
        }
    }
}

static void hk_entity_activate(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_entity_activate) orig_entity_activate(self, mi);
    maybe_apply_host_entity_balance(self);
}

static void hk_entmgr_registered(Il2CppObject *self, Il2CppObject *entity, const MethodInfo *mi) {
    if (orig_entmgr_registered) orig_entmgr_registered(self, entity, mi);
    maybe_apply_host_entity_balance(entity);
}

static void hk_entity_class_set_rank(Il2CppObject *self,
                                     int32_t rank,
                                     int32_t exp_in_rank,
                                     uint8_t is_player,
                                     const MethodInfo *mi) {
    if (orig_entity_class_set_rank) orig_entity_class_set_rank(self, rank, exp_in_rank, is_player, mi);
    if (!is_player && rank >= 1 && self && g_off_gec_entity >= 0 && s2cp_is_readable_ptr(self, 32u)) {
        Il2CppObject *ent = read_ptr_at(self, g_off_gec_entity);
        if (ent && s2cp_is_readable_ptr(ent, 64u)) {
            maybe_apply_host_entity_balance(ent);
        }
    }
}

static void hk_entity_class_set_cur_rank(Il2CppObject *self,
                                         int32_t new_rank,
                                         uint8_t force_update_actions,
                                         const MethodInfo *mi) {
    if (orig_entity_class_set_cur_rank) orig_entity_class_set_cur_rank(self, new_rank, force_update_actions, mi);
    if (new_rank >= 1 && self && g_off_gec_entity >= 0 && s2cp_is_readable_ptr(self, 32u)) {
        Il2CppObject *ent = read_ptr_at(self, g_off_gec_entity);
        if (ent && s2cp_is_readable_ptr(ent, 64u)) {
            maybe_apply_host_entity_balance(ent);
        }
    }
}

static void hk_stats_set_current_plating(Il2CppObject *self, int32_t value, const MethodInfo *mi) {
    int32_t clamped = value;
    if (!g_cfg.vanilla_balance && g_cfg.fix_shield_drone_plating && clamped > 3 && self) {
        Il2CppObject *ent = get_stats_owner_entity(self);
        if (ent && is_hostile_nonboss_entity(ent)) {
            int32_t sub_id = 0;
            bool is_drone = get_entity_depot_subid_00(ent, &sub_id) && is_shield_defender_drone_id(sub_id);
            int32_t cap = is_drone ? 3 : 4;
            if (clamped > cap) {
                clamped = cap;
                uint32_t n = 0u;
                EnterCriticalSection(&g_gp_cs);
                n = ++g_plating_capped_cnt;
                LeaveCriticalSection(&g_gp_cs);
                s2cp_log((n <= 6u) ? 1 : 2,
                         "Balance Item3: Capped enemy plating %d->%d (drone=%d sub_id=%d)",
                         (int)value, (int)clamped, is_drone ? 1 : 0, (int)sub_id);
            }
        }
    }
    if (orig_stats_set_plating) orig_stats_set_plating(self, clamped, mi);
}

static void hk_mod_shield_apply(Il2CppObject *self,
                                Il2CppObject *complex_stats,
                                const MethodInfo *mi) {
    if (!g_cfg.vanilla_balance && g_cfg.fix_shield_drone_plating &&
        self && complex_stats && g_off_mcs_amount >= 0 &&
        s2cp_is_readable_ptr(self, (size_t)g_off_mcs_amount + sizeof(float))) {
        float amt = read_f32_at(self, g_off_mcs_amount);
        if (isfinite(amt) && amt >= 1000.0f) {
            Il2CppObject *ent = get_stats_owner_entity(complex_stats);
            if (ent && is_hostile_nonboss_entity(ent)) {
                int32_t sub_id = 0;
                if (get_entity_depot_subid_00(ent, &sub_id) && is_shield_defender_drone_id(sub_id)) {
                    uint32_t n = 0u;
                    EnterCriticalSection(&g_gp_cs);
                    n = ++g_drone_refill_blocked_cnt;
                    LeaveCriticalSection(&g_gp_cs);
                    s2cp_log((n <= 6u) ? 1 : 2,
                             "Balance Item3: Neutralized instant +%.0f shield refill on drone 0_0_%d",
                             amt, (int)sub_id);
                    return;
                }
            }
        }
    }
    if (orig_mod_shield_apply) orig_mod_shield_apply(self, complex_stats, mi);
}

static bool depot_resource_base_matches_00(Il2CppObject *res_base, int32_t id_a, int32_t id_b) {
    if (!res_base || !s2cp_is_readable_ptr(res_base, 32u)) {
        return false;
    }
    Il2CppObject *res_id_obj = read_prop_or_field_obj(
        res_base, "get_ResourceID", "ResourceID", "<ResourceID>k__BackingField", "_resourceID");
    int32_t sub_id = 0;
    if (read_safe_depot_subid_00(res_id_obj, &sub_id)) {
        return (sub_id == id_a || sub_id == id_b);
    }
    return false;
}

static void hk_pickup_drop_init(Il2CppObject *self, Il2CppObject *depot_res_base, const MethodInfo *mi) {
    if (orig_pickup_drop_init) orig_pickup_drop_init(self, depot_res_base, mi);
    if (!self || g_cfg.vanilla_balance || g_cfg.upgrade_kit_drop_scale >= 0.9999f || g_off_pdfgm_chance < 0) {
        return;
    }

    bool is_upgrade_kit = false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        if (depot_resource_base_matches_00(depot_res_base, 20679163, 181308323)) {
            is_upgrade_kit = true;
        }
        if (!is_upgrade_kit && g_off_pdfgm_source >= 0) {
            Il2CppObject *src = read_ptr_at(self, g_off_pdfgm_source);
            if (depot_resource_base_matches_00(src, 20679163, 181308323)) {
                is_upgrade_kit = true;
            }
        }
        if (!is_upgrade_kit && g_off_pdfgm_model >= 0) {
            Il2CppObject *pm = read_ptr_at(self, g_off_pdfgm_model);
            int32_t pm_id = 0;
            if (read_safe_depot_subid_00(pm, &pm_id) && pm_id == 911453144) {
                is_upgrade_kit = true;
            }
        }
        if (!is_upgrade_kit && g_off_pdfgm_category >= 0 && g_off_cat_source >= 0) {
            Il2CppObject *cat = read_ptr_at(self, g_off_pdfgm_category);
            if (cat && s2cp_is_readable_ptr(cat, (size_t)g_off_cat_source + sizeof(void *))) {
                Il2CppObject *cat_src = read_ptr_at(cat, g_off_cat_source);
                if (depot_resource_base_matches_00(cat_src, 393438041, 393438041)) {
                    is_upgrade_kit = true;
                }
            }
        }

        if (is_upgrade_kit &&
            s2cp_is_readable_ptr((uint8_t *)self + g_off_pdfgm_chance, sizeof(float))) {
            float *chance_ptr = (float *)((uint8_t *)self + g_off_pdfgm_chance);
            float old_c = *chance_ptr;
            if (isfinite(old_c) && old_c > 0.0f) {
                float new_c = old_c * g_cfg.upgrade_kit_drop_scale;
                *chance_ptr = new_c;
                s2cp_log(1, "Balance Item4: Scaled Upgrade Kit damage drop chance %.6f -> %.6f (scale=%.2f)",
                         old_c, new_c, g_cfg.upgrade_kit_drop_scale);
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
}

static void hk_abstract_spawn_apply(Il2CppObject *self, uint8_t is_network_trigger, const MethodInfo *mi) {
    if (!g_cfg.vanilla_balance &&
        g_cfg.upgrade_kit_drop_scale < 0.9999f &&
        !is_network_trigger &&
        (!s2cp_net_is_multiplayer() || s2cp_net_is_host()) &&
        self && g_cls_spawn_item && g_il2cpp.object_get_class &&
        s2cp_is_readable_ptr(self, 32u)) {
        Il2CppClass *cls = g_il2cpp.object_get_class(self);
        if (cls && is_class_or_subclass(cls, g_cls_spawn_item)) {
            bool is_upgrade_kit = false;
            int32_t sub_id = 0;
            if (g_off_spawnitem_category >= 0) {
                Il2CppObject *cat_id = read_ptr_at(self, g_off_spawnitem_category);
                if (read_safe_depot_subid_00(cat_id, &sub_id) && sub_id == 393438041) {
                    is_upgrade_kit = true;
                }
            }
            if (!is_upgrade_kit && g_off_spawnitem_model >= 0) {
                Il2CppObject *mdl_id = read_ptr_at(self, g_off_spawnitem_model);
                if (read_safe_depot_subid_00(mdl_id, &sub_id) && sub_id == 911453144) {
                    is_upgrade_kit = true;
                }
            }

            if (is_upgrade_kit) {
                float r = drop_rng_next_unit();
                uint32_t rolled = 0u, skipped = 0u;
                bool suppress = (g_cfg.upgrade_kit_drop_scale <= 0.0f) || (r >= g_cfg.upgrade_kit_drop_scale);
                EnterCriticalSection(&g_gp_cs);
                rolled = ++g_upkit_spawn_rolled_cnt;
                if (suppress) {
                    skipped = ++g_upkit_spawn_skipped_cnt;
                } else {
                    skipped = g_upkit_spawn_skipped_cnt;
                }
                LeaveCriticalSection(&g_gp_cs);
                if (suppress) {
                    s2cp_log((rolled <= 8u) ? 1 : 2,
                             "Balance Item4: Suppressed Upgrade Kit SpawnItem drop (roll=%.3f >= scale=%.2f, skipped=%u/%u)",
                             r, g_cfg.upgrade_kit_drop_scale, (unsigned)skipped, (unsigned)rolled);
                    return;
                }
                s2cp_log((rolled <= 8u) ? 1 : 2,
                         "Balance Item4: Allowed Upgrade Kit SpawnItem drop (roll=%.3f < scale=%.2f, skipped=%u/%u)",
                         r, g_cfg.upgrade_kit_drop_scale, (unsigned)skipped, (unsigned)rolled);
            }
        }
    }
    if (orig_abstract_spawn_apply) orig_abstract_spawn_apply(self, is_network_trigger, mi);
}

static void hk_sysmsg_start(Il2CppObject *self, const MethodInfo *mi) {
    g_sys_msg_mgr = self;
    if (orig_sysmsg_start) orig_sysmsg_start(self, mi);
    (void)use_russian_ui();
}

static bool il2cpp_str_to_utf8_small(Il2CppString *s, char *out, size_t out_cap) {
    if (!s || !out || out_cap < 2u || !g_il2cpp.string_chars || !g_il2cpp.string_length) {
        return false;
    }
    int32_t len = g_il2cpp.string_length(s);
    if (len <= 0 || len > 96) {
        return false;
    }
    const uint16_t *ch = g_il2cpp.string_chars(s);
    if (!ch || !s2cp_is_readable_ptr(ch, (size_t)len * sizeof(uint16_t))) {
        return false;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, (LPCWCH)ch, len, out, (int)(out_cap - 1u), NULL, NULL);
    if (n <= 0 || (size_t)n >= out_cap) {
        return false;
    }
    out[n] = '\0';
    return true;
}

static void hk_loca_update_str(Il2CppObject *self, Il2CppString *value, const MethodInfo *mi) {
    Il2CppString *out_val = value;
    if (self && g_il2cpp.string_new) {
        bool override_text = false;
        char text_buf[256];
        text_buf[0] = '\0';
        uint64_t now = s2cp_now_ms();
        bool need_sentinel = false;

        EnterCriticalSection(&g_gp_cs);
        if (g_active_banner_active) {
            if (now > g_active_banner_until_ms) {
                g_active_banner_active = false;
            } else if (self == g_active_banner_hl) {
                snprintf(text_buf, sizeof(text_buf), "%s", g_active_banner.title);
                override_text = true;
            } else if (self == g_active_banner_ds) {
                snprintf(text_buf, sizeof(text_buf), "%s", g_active_banner.desc);
                override_text = true;
            }
        }
        if (!override_text) {
            for (size_t i = 0u; i < S2CP_FB_ACTIVE_CAP; ++i) {
                if (!g_fb_active[i].in_use) continue;
                if (now > g_fb_active[i].until_ms) {
                    g_fb_active[i].in_use = false;
                    continue;
                }
                if (self == g_fb_active[i].hl_loca) {
                    snprintf(text_buf, sizeof(text_buf), "%s", g_fb_active[i].title);
                    override_text = true;
                    break;
                }
                if (self == g_fb_active[i].ds_loca) {
                    snprintf(text_buf, sizeof(text_buf), "%s", g_fb_active[i].desc);
                    override_text = true;
                    break;
                }
            }
        }
        if (!override_text) {
            if (g_fb_queue_count > 0u) {
                need_sentinel = true;
            } else {
                for (size_t i = 0u; i < S2CP_FB_ACTIVE_CAP; ++i) {
                    if (g_fb_active[i].in_use && now <= g_fb_active[i].until_ms &&
                        (!g_fb_active[i].hl_loca || !g_fb_active[i].ds_loca)) {
                        need_sentinel = true;
                        break;
                    }
                }
            }
        }
        LeaveCriticalSection(&g_gp_cs);

        if (!override_text && need_sentinel && value) {
            char val_utf8[160];
            if (il2cpp_str_to_utf8_small(value, val_utf8, sizeof(val_utf8))) {
                bool is_hl = (strcmp(val_utf8, "Sector Alert") == 0 ||
                              strcmp(val_utf8, "\xD0\xA1\xD0\xB5\xD0\xBA\xD1\x82\xD0\xBE\xD1\x80\xD0\xBD\xD1\x8B\xD0\xB9 \xD1\x81\xD0\xB8\xD0\xB3\xD0\xBD\xD0\xB0\xD0\xBB") == 0);
                bool is_ds = (!is_hl && (strcmp(val_utf8, "Sector condition active.") == 0 ||
                              strcmp(val_utf8, "\xD0\xA3\xD1\x81\xD0\xBB\xD0\xBE\xD0\xB2\xD0\xB8\xD0\xB5 \xD1\x81\xD0\xB5\xD0\xBA\xD1\x82\xD0\xBE\xD1\x80\xD0\xB0 \xD0\xB0\xD0\xBA\xD1\x82\xD0\xB8\xD0\xB2\xD0\xBD\xD0\xBE.") == 0));
                if (is_hl || is_ds) {
                    EnterCriticalSection(&g_gp_cs);
                    s2cp_fb_active_slot_t *slot = NULL;
                    for (size_t i = 0u; i < S2CP_FB_ACTIVE_CAP; ++i) {
                        if (!g_fb_active[i].in_use || now > g_fb_active[i].until_ms) continue;
                        if (is_hl && g_fb_active[i].hl_loca == NULL && g_fb_active[i].ds_loca != NULL) {
                            slot = &g_fb_active[i];
                            break;
                        }
                        if (is_ds && g_fb_active[i].ds_loca == NULL && g_fb_active[i].hl_loca != NULL) {
                            slot = &g_fb_active[i];
                            break;
                        }
                    }
                    if (!slot && g_fb_queue_count > 0u) {
                        slot = &g_fb_active[g_fb_active_next % S2CP_FB_ACTIVE_CAP];
                        g_fb_active_next = (g_fb_active_next + 1u) % S2CP_FB_ACTIVE_CAP;
                        s2cp_hud_banner_t b = g_fb_queue[g_fb_queue_head];
                        g_fb_queue_head = (g_fb_queue_head + 1u) % S2CP_FB_QUEUE_CAP;
                        --g_fb_queue_count;
                        memset(slot, 0, sizeof(*slot));
                        slot->in_use   = true;
                        slot->until_ms = now + 8000ULL;
                        snprintf(slot->title, sizeof(slot->title), "%s", b.title);
                        snprintf(slot->desc,  sizeof(slot->desc),  "%s", b.desc);
                    }
                    if (slot) {
                        if (is_hl) {
                            slot->hl_loca = self;
                            snprintf(text_buf, sizeof(text_buf), "%s", slot->title);
                        } else {
                            slot->ds_loca = self;
                            snprintf(text_buf, sizeof(text_buf), "%s", slot->desc);
                        }
                        override_text = true;
                    }
                    LeaveCriticalSection(&g_gp_cs);
                }
            }
        }

        if (override_text) {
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
    s2cp_event_director_set_intervals(&g_director, g_cfg.event_interval_sec, g_cfg.chaos_event_interval_sec);
    s2cp_event_director_set_entry_delay(&g_director, g_cfg.event_entry_delay_sec);
    s2cp_chest_director_reset(&g_chest_dir, 1u, g_cfg.mimic_chest_chance_pct);
    mix_host_director_entropy();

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
    g_cls_diff_mod_cfg   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement", "DifficultyModifierConfig");
    g_cls_s2_team_mgr        = s2cp_il2cpp_find_class("Synthetik2.dll", "FlowFire.Synthetik2.CustomFramework", "S2TeamManager");
    g_cls_compendium_col     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Compendium", "CompendiumCollection");
    g_cls_comp_options_tab   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Compendium.UI.Widgets.CompendiumCollection", "CompendiumCollectionAvailableOptionsTab");
    g_cls_comp_ui            = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Compendium.UI", "CompendiumUI");
    g_cls_compendium         = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Compendium", "Compendium");
    g_cls_comp_entry_ui_base = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Compendium.UI.Entries", "CompendiumEntryUIBase");
    g_cls_comp_stat_occ      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Compendium.UI.StatsWrapper", "CompendiumEntryStatOccurence");
    g_cls_comp_entry_base    = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Compendium.Entries", "CompendiumEntryBase");
    g_cls_rect_transform     = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "RectTransform");
    if (!g_cls_rect_transform) {
        g_cls_rect_transform = s2cp_il2cpp_find_class("UnityEngine.dll", "UnityEngine", "RectTransform");
    }
    g_cls_component          = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Component");
    if (!g_cls_component) {
        g_cls_component = s2cp_il2cpp_find_class("UnityEngine.dll", "UnityEngine", "Component");
    }
    g_cls_hlg                = s2cp_il2cpp_find_class("UnityEngine.UI.dll", "UnityEngine.UI", "HorizontalLayoutGroup");
    g_cls_layout_rebuilder   = s2cp_il2cpp_find_class("UnityEngine.UI.dll", "UnityEngine.UI", "LayoutRebuilder");
    g_cls_s2_constants       = s2cp_il2cpp_find_class("Synthetik2.dll", "FlowFire.Synthetik2.CustomFramework.Meta", "Synthetik2Constants");
    g_cls_fw_env             = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta", "FrameworkEnvironment");
    g_cls_s2_profile         = s2cp_il2cpp_find_class("Synthetik2.dll", "FlowFire.Synthetik2", "S2PlayerProfile");
    g_cls_player_profile     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.PlayerProfileRelated", "PlayerProfile");
    g_cls_iprofile_mgr       = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.PlayerProfileRelated", "IPlayerProfileManager");
    g_cls_lobby_diff_mgr     = s2cp_il2cpp_find_class("Synthetik2.dll", "Synthetik2.Custom_Framework.Meta.Lobby", "S2LobbyDifficultyModifierManager");
    g_cls_depot_selector     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement.Depots", "DepotSelector");
    g_cls_depot_data_mgr     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement", "DepotDataManager");
    g_cls_depot              = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement", "Depot");
    g_cls_depot_selection    = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement.Depots", "DepotSelection");
    g_cls_s2_lobby_mgr       = s2cp_il2cpp_find_class("Synthetik2.dll", "Synthetik2", "S2LobbyManager");
    g_cls_chest_ctrl         = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Pickups", "ChestController");
    g_cls_chest_cfg          = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.AssetManagement.Depots.ConfigurationTypes.Spawning", "ChestConfiguration");
    g_cls_transform          = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Transform");
    if (!g_cls_transform) {
        g_cls_transform = s2cp_il2cpp_find_class("UnityEngine.dll", "UnityEngine", "Transform");
    }
    g_cls_unity_object       = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Object");
    if (!g_cls_unity_object) {
        g_cls_unity_object = s2cp_il2cpp_find_class("UnityEngine.dll", "UnityEngine", "Object");
    }
    g_cls_behaviour          = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Behaviour");
    if (!g_cls_behaviour) {
        g_cls_behaviour = s2cp_il2cpp_find_class("UnityEngine.dll", "UnityEngine", "Behaviour");
    }
    g_cls_entity_complex_stats = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities", "EntityComplexStats");
    g_cls_entity_class         = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Classes", "EntityClass");
    g_cls_game_entity_comp     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities", "GameEntityComponent");
    g_cls_mod_cur_shield       = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Actions", "ModifyCurrentShield");
    g_cls_pickup_drop_gm       = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.GameplayManagers.PickupPool", "PickupDropFromGameMode");
    g_cls_category             = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay", "Category");
    g_cls_abstract_spawn       = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Actions", "AbstractSpawn");
    g_cls_spawn_item           = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Actions", "SpawnItem");

    if (g_cls_fw_env && g_il2cpp.class_get_field_from_name) {
        g_fld_fw_constants   = g_il2cpp.class_get_field_from_name(g_cls_fw_env, "Constants");
        g_fld_fw_profile_mgr = g_il2cpp.class_get_field_from_name(g_cls_fw_env, "PlayerProfileManager");
        g_fld_fw_depot_mgr   = g_il2cpp.class_get_field_from_name(g_cls_fw_env, "DepotDataManager");
        if (!g_fld_fw_depot_mgr) {
            g_fld_fw_depot_mgr = g_il2cpp.class_get_field_from_name(g_cls_fw_env, "<DepotDataManager>k__BackingField");
        }
    }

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
    g_mi_fw_get_campaign  = s2cp_il2cpp_find_method(g_cls_fw_env, "get_Campaign", 0);
    g_mi_sysmsg_add       = s2cp_il2cpp_find_method(g_cls_sys_msg_mgr, "AddMessage", 1);
    g_mi_loca_update_str  = s2cp_il2cpp_find_method(g_cls_loca_str_evt, "UpdateString", 1);
    g_mi_loca_clear_chg   = s2cp_il2cpp_find_method(g_cls_loca_str_evt, "ClearChangeHandler", 0);
    g_mi_loca_reg_chg     = s2cp_il2cpp_find_method(g_cls_loca_str_evt, "RegisterChangeHandler", 0);
    g_mi_get_sel_locale   = s2cp_il2cpp_find_method(g_cls_loca_settings, "get_SelectedLocale", 0);
    g_mi_get_locale_name  = s2cp_il2cpp_find_method(g_cls_locale, "get_LocaleName", 0);
    g_mi_app_sys_lang     = s2cp_il2cpp_find_method(cls_app, "get_systemLanguage", 0);
    g_mi_app_persist_path = s2cp_il2cpp_find_method(cls_app, "get_persistentDataPath", 0);
    g_mi_iprofile_mgr_get_act = s2cp_il2cpp_find_method(g_cls_iprofile_mgr, "get_ActiveProfile", 0);
    g_mi_rt_get_apos          = find_method_hierarchy(g_cls_rect_transform, "get_anchoredPosition", 0);
    g_mi_rt_set_apos          = find_method_hierarchy(g_cls_rect_transform, "set_anchoredPosition", 1);
    g_mi_rt_get_size          = find_method_hierarchy(g_cls_rect_transform, "get_sizeDelta", 0);
    g_mi_rt_set_size          = find_method_hierarchy(g_cls_rect_transform, "set_sizeDelta", 1);
    g_mi_rt_get_amin          = find_method_hierarchy(g_cls_rect_transform, "get_anchorMin", 0);
    g_mi_rt_set_amin          = find_method_hierarchy(g_cls_rect_transform, "set_anchorMin", 1);
    g_mi_rt_get_amax          = find_method_hierarchy(g_cls_rect_transform, "get_anchorMax", 0);
    g_mi_rt_set_amax          = find_method_hierarchy(g_cls_rect_transform, "set_anchorMax", 1);
    g_mi_rt_get_pivot         = find_method_hierarchy(g_cls_rect_transform, "get_pivot", 0);
    g_mi_rt_set_pivot         = find_method_hierarchy(g_cls_rect_transform, "set_pivot", 1);
    g_mi_rt_get_rect          = find_method_hierarchy(g_cls_rect_transform, "get_rect", 0);
    g_mi_tr_get_parent        = find_method_hierarchy(g_cls_transform, "get_parent", 0);
    g_mi_tr_get_scale         = find_method_hierarchy(g_cls_transform, "get_localScale", 0);
    g_mi_tr_set_scale         = find_method_hierarchy(g_cls_transform, "set_localScale", 1);
    g_mi_beh_set_enabled      = find_method_hierarchy(g_cls_behaviour, "set_enabled", 1);
    g_mi_ec_get_rank          = find_method_hierarchy(g_cls_entity_class, "get_CurrentRank", 0);
    g_mi_ent_get_class        = find_method_hierarchy(g_cls_game_entity, "get_EntityClass", 0);
    g_mi_ent_get_depot_resid  = find_method_hierarchy(g_cls_game_entity, "get_DepotResID", 0);
    g_mi_stats_get_entity     = find_method_hierarchy(g_cls_entity_stats, "get_Entity", 0);
    g_mi_stats_get_max_hp     = find_method_hierarchy(g_cls_entity_stats, "get_MaxHealth", 0);
    g_mi_stats_set_max_hp     = find_method_hierarchy(g_cls_entity_stats, "set_MaxHealth", 1);
    g_mi_stats_get_cur_hp     = find_method_hierarchy(g_cls_entity_stats, "get_CurrentHealth", 0);
    g_mi_stats_set_cur_hp     = find_method_hierarchy(g_cls_entity_stats, "set_CurrentHealth", 1);
    g_mi_cstats_get_max_sh    = find_method_hierarchy(g_cls_entity_complex_stats, "get_MaxShield", 0);
    g_mi_cstats_set_max_sh    = find_method_hierarchy(g_cls_entity_complex_stats, "set_MaxShield", 1);
    g_mi_cstats_get_cur_sh    = find_method_hierarchy(g_cls_entity_complex_stats, "get_CurrentShield", 0);
    g_mi_cstats_set_cur_sh    = find_method_hierarchy(g_cls_entity_complex_stats, "set_CurrentShield", 1);
    g_mi_cstats_get_dmg       = find_method_hierarchy(g_cls_entity_complex_stats, "get_DamageGeneral", 0);
    g_mi_cstats_set_dmg       = find_method_hierarchy(g_cls_entity_complex_stats, "set_DamageGeneral", 1);
    g_mi_cstats_get_fr        = find_method_hierarchy(g_cls_entity_complex_stats, "get_FireRate", 0);
    g_mi_cstats_set_fr        = find_method_hierarchy(g_cls_entity_complex_stats, "set_FireRate", 1);
    g_mi_cstats_get_spd       = find_method_hierarchy(g_cls_entity_complex_stats, "get_MovementSpeed", 0);
    g_mi_cstats_set_spd       = find_method_hierarchy(g_cls_entity_complex_stats, "set_MovementSpeed", 1);
    g_mi_cstats_get_armor     = find_method_hierarchy(g_cls_entity_complex_stats, "get_Armor", 0);
    g_mi_cstats_set_armor     = find_method_hierarchy(g_cls_entity_complex_stats, "set_Armor", 1);
    g_mi_cstats_get_max_pl    = find_method_hierarchy(g_cls_entity_complex_stats, "get_MaxPlating", 0);
    g_mi_cstats_set_max_pl    = find_method_hierarchy(g_cls_entity_complex_stats, "set_MaxPlating", 1);
    g_mi_cstats_get_cur_pl    = find_method_hierarchy(g_cls_entity_complex_stats, "get_CurrentPlating", 0);
    g_mi_cstats_set_cur_pl    = find_method_hierarchy(g_cls_entity_complex_stats, "set_CurrentPlating", 1);
    g_mi_comp_get_transform   = find_method_hierarchy(g_cls_component, "get_transform", 0);
    g_mi_comp_get_component   = s2cp_il2cpp_find_method_by_param_type(g_cls_component, "GetComponent", 1, 0, "Type");
    g_mi_hlg_get_spacing      = find_method_hierarchy(g_cls_hlg, "get_spacing", 0);
    g_mi_hlg_set_spacing      = find_method_hierarchy(g_cls_hlg, "set_spacing", 1);
    g_mi_layout_rebuild       = s2cp_il2cpp_find_method(g_cls_layout_rebuilder, "ForceRebuildLayoutImmediate", 1);
    g_mi_depotsel_add          = s2cp_il2cpp_find_method(g_cls_depot_selector, "AddDepotToSelection", 2);
    g_mi_depotsel_validate     = s2cp_il2cpp_find_method(g_cls_depot_selector, "ValidateSelection", 0);
    g_mi_depotsel_save         = s2cp_il2cpp_find_method(g_cls_depot_selector, "SaveCurrentDepotSelection", 0);
    g_mi_tr_get_pos            = s2cp_il2cpp_find_method(g_cls_transform, "get_position", 0);
    g_mi_chest_apply_visuals   = s2cp_il2cpp_find_method(g_cls_chest_ctrl, "ApplyOpenedVisuals", 1);
    g_mi_chest_disable_minimap = s2cp_il2cpp_find_method(g_cls_chest_ctrl, "DisableMinimapLocation", 0);
    g_mi_chest_override_active = s2cp_il2cpp_find_method(g_cls_chest_ctrl, "OverrideActiveFlag", 1);
    if (g_il2cpp.game_assembly) {
        g_fn_class_get_type  = (fn_il2cpp_class_get_type_t)(void *)GetProcAddress(g_il2cpp.game_assembly, "il2cpp_class_get_type");
        g_fn_type_get_object = (fn_il2cpp_type_get_object_t)(void *)GetProcAddress(g_il2cpp.game_assembly, "il2cpp_type_get_object");
    }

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
                        s2cp_event_director_reset_level(&g_director, g_level_seed, g_cfg.enable_event_director, false);
                        s2cp_event_director_set_intervals(&g_director, g_cfg.event_interval_sec, g_cfg.chaos_event_interval_sec);
                        s2cp_event_director_set_entry_delay(&g_director, g_cfg.event_entry_delay_sec);
                        mix_host_director_entropy();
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
    g_off_sysmsg_headline     = s2cp_il2cpp_get_field_offset(g_cls_sys_msg_mgr, "HeadlineLoca");
    g_off_sysmsg_desc         = s2cp_il2cpp_get_field_offset(g_cls_sys_msg_mgr, "DescriptionLoca");
    g_off_sysmsg_icon         = s2cp_il2cpp_get_field_offset(g_cls_sys_msg_mgr, "Icon");
    g_off_sysmsg_msg_parent   = s2cp_il2cpp_get_field_offset(g_cls_sys_msg_mgr, "MessageParent");
    g_off_unity_cached_ptr    = s2cp_il2cpp_get_field_offset(g_cls_unity_object, "m_CachedPtr");
    g_off_ent_depot_resid     = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "_depotResID");
    g_off_ent_class           = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "_entityClass");
    g_off_gec_entity          = s2cp_il2cpp_get_field_offset(g_cls_game_entity_comp, "_gameEntity");
    g_off_mcs_amount          = s2cp_il2cpp_get_field_offset(g_cls_mod_cur_shield, "Amount");
    g_off_pdfgm_source        = s2cp_il2cpp_get_field_offset(g_cls_pickup_drop_gm, "<Source>k__BackingField");
    g_off_pdfgm_category      = s2cp_il2cpp_get_field_offset(g_cls_pickup_drop_gm, "<CategoryToDrop>k__BackingField");
    g_off_pdfgm_model         = s2cp_il2cpp_get_field_offset(g_cls_pickup_drop_gm, "<PickupModel>k__BackingField");
    g_off_pdfgm_chance        = s2cp_il2cpp_get_field_offset(g_cls_pickup_drop_gm, "DropChanceByDamageDone");
    g_off_cat_source          = s2cp_il2cpp_get_field_offset(g_cls_category, "<Source>k__BackingField");
    g_off_spawnitem_category  = s2cp_il2cpp_get_field_offset(g_cls_spawn_item, "Category");
    g_off_spawnitem_model     = s2cp_il2cpp_get_field_offset(g_cls_spawn_item, "OptionalPickupModel");
    g_off_comp_entry_resid      = s2cp_il2cpp_get_field_offset(g_cls_comp_entry_base, "TrackedObjectResourceID");
    g_off_comp_entry_occ        = s2cp_il2cpp_get_field_offset(g_cls_comp_entry_base, "Occurrences");
    g_off_comp_stat_occ_entry   = s2cp_il2cpp_get_field_offset(g_cls_comp_stat_occ, "_entry");
    g_off_comp_tab_options      = s2cp_il2cpp_get_field_offset(g_cls_comp_options_tab, "_compendiumOptions");
    g_off_comp_tab_content_owner = s2cp_il2cpp_get_field_offset(g_cls_comp_options_tab, "ContentOwner");
    g_off_comp_ui_entries       = s2cp_il2cpp_get_field_offset(g_cls_comp_ui, "_entries");
    g_off_s2const_slots         = s2cp_il2cpp_get_field_offset(g_cls_s2_constants, "DifficultyModifiersSwitchableSlots");
    g_off_profile_active_mods = s2cp_il2cpp_get_field_offset(g_cls_player_profile, "ActiveDifficultyModifiers");
    g_off_depotsel_list       = s2cp_il2cpp_get_field_offset(g_cls_depot_selector, "_depotSelection");
    g_off_ddm_loaded          = s2cp_il2cpp_get_field_offset(g_cls_depot_data_mgr, "<LoadedDepots>k__BackingField");
    g_off_ddm_available       = s2cp_il2cpp_get_field_offset(g_cls_depot_data_mgr, "<AvailableDepots>k__BackingField");
    g_off_depot_depot_id      = s2cp_il2cpp_get_field_offset(g_cls_depot, "DepotID");
    if (g_off_depot_depot_id < 0) {
        g_off_depot_depot_id = s2cp_il2cpp_get_field_offset(g_cls_depot, "<DepotID>k__BackingField");
    }
    g_off_depotsel_id         = s2cp_il2cpp_get_field_offset(g_cls_depot_selection, "ID");
    if (g_off_depotsel_id < 0) {
        g_off_depotsel_id = s2cp_il2cpp_get_field_offset(g_cls_depot_selection, "<ID>k__BackingField");
    }
    g_off_depotsel_selected   = s2cp_il2cpp_get_field_offset(g_cls_depot_selection, "Selected");
    if (g_off_depotsel_selected < 0) {
        g_off_depotsel_selected = s2cp_il2cpp_get_field_offset(g_cls_depot_selection, "<Selected>k__BackingField");
    }
    g_off_chest_is_active     = s2cp_il2cpp_get_field_offset(g_cls_chest_ctrl, "_isActive");
    g_off_chest_action_id     = s2cp_il2cpp_get_field_offset(g_cls_chest_ctrl, "_actionId");
    g_off_chest_config        = s2cp_il2cpp_get_field_offset(g_cls_chest_ctrl, "ChestConfig");
    g_off_chest_opened_by     = s2cp_il2cpp_get_field_offset(g_cls_chest_ctrl, "_alreadyOpenedBy");
    g_off_chest_opened_local  = s2cp_il2cpp_get_field_offset(g_cls_chest_ctrl, "_openedByLocalPlayer");
    g_off_chest_entity        = s2cp_il2cpp_get_field_offset(g_cls_chest_ctrl, "<Source>k__BackingField");
    g_off_chestcfg_resid      = s2cp_il2cpp_get_field_offset(g_cls_chest_cfg, "ResourceID");
    if (g_off_chestcfg_resid < 0) {
        g_off_chestcfg_resid  = s2cp_il2cpp_get_field_offset(g_cls_chest_cfg, "<ResourceID>k__BackingField");
    }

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

    if (g_cls_compendium_col) {
        const MethodInfo *mi_c_set = s2cp_il2cpp_find_method(g_cls_compendium_col, "Set", 2);
        if (mi_c_set) {
            installed += install_gp_hook(&g_hk_compendium_set, "CompendiumCollection.Set",
                mi_c_set, hk_compendium_set, (void **)&orig_compendium_set) ? 1 : 0;
        }
    }

    if (g_cls_comp_options_tab) {
        const MethodInfo *mi_tab_init = s2cp_il2cpp_find_method(g_cls_comp_options_tab, "Initialize", 1);
        if (mi_tab_init) {
            installed += install_gp_hook(&g_hk_comp_options_tab_init, "CompendiumCollectionAvailableOptionsTab.Initialize",
                mi_tab_init, hk_compendium_options_tab_init, (void **)&orig_comp_options_tab_init) ? 1 : 0;
        }
    }

    if (g_cls_comp_ui) {
        const MethodInfo *mi_ui_show = s2cp_il2cpp_find_method(g_cls_comp_ui, "ShowCompendium", 2);
        if (mi_ui_show) {
            installed += install_gp_hook(&g_hk_compendium_ui_show, "CompendiumUI.ShowCompendium",
                mi_ui_show, hk_compendium_ui_show, (void **)&orig_compendium_ui_show) ? 1 : 0;
        }
    }

    if (g_cls_comp_entry_ui_base) {
        const MethodInfo *mi_ce_show = s2cp_il2cpp_find_method(g_cls_comp_entry_ui_base, "Show", 1);
        if (mi_ce_show) {
            installed += install_gp_hook(&g_hk_comp_entry_show, "CompendiumEntryUIBase.Show",
                mi_ce_show, hk_compendium_entry_show, (void **)&orig_comp_entry_show) ? 1 : 0;
        }
    }

    if (g_cls_comp_stat_occ) {
        const MethodInfo *mi_cs_get = s2cp_il2cpp_find_method(g_cls_comp_stat_occ, "GetValue", 0);
        if (mi_cs_get) {
            installed += install_gp_hook(&g_hk_comp_stat_occ_get, "CompendiumEntryStatOccurence.GetValue",
                mi_cs_get, hk_compendium_stat_occ_get_value, (void **)&orig_comp_stat_occ_get) ? 1 : 0;
        }
    }

    if (g_cls_s2_constants) {
        const MethodInfo *mi_s2c_ctor = s2cp_il2cpp_find_method(g_cls_s2_constants, ".ctor", 0);
        if (mi_s2c_ctor) {
            installed += install_gp_hook(&g_hk_s2const_ctor, "Synthetik2Constants..ctor",
                mi_s2c_ctor, hk_s2const_ctor, (void **)&orig_s2const_ctor) ? 1 : 0;
        }
    }

    if (g_cls_s2_profile) {
        const MethodInfo *mi_s2p_init = s2cp_il2cpp_find_method(g_cls_s2_profile, "InitializeProfile", 0);
        if (mi_s2p_init) {
            installed += install_gp_hook(&g_hk_s2profile_init, "S2PlayerProfile.InitializeProfile",
                mi_s2p_init, hk_s2profile_init, (void **)&orig_s2profile_init) ? 1 : 0;
        }
    }

    if (g_cls_lobby_diff_mgr) {
        const MethodInfo *mi_l_init = s2cp_il2cpp_find_method(g_cls_lobby_diff_mgr, "InitializeSelectedDifficultiesWithLastLoaded", 0);
        if (mi_l_init) {
            installed += install_gp_hook(&g_hk_lobby_init_mods, "S2LobbyDiffModMgr.InitSelectedWithLastLoaded",
                mi_l_init, hk_lobby_init_mods, (void **)&orig_lobby_init_mods) ? 1 : 0;
        }
        const MethodInfo *mi_l_get = s2cp_il2cpp_find_method(g_cls_lobby_diff_mgr, "GetSwappableDifficultyModifiers", 0);
        if (mi_l_get) {
            installed += install_gp_hook(&g_hk_lobby_get_swappable, "S2LobbyDiffModMgr.GetSwappableDiffModifiers",
                mi_l_get, hk_lobby_get_swappable, (void **)&orig_lobby_get_swappable) ? 1 : 0;
        }
    }

    if (g_cls_depot_selector) {
        const MethodInfo *mi_ds_upd = s2cp_il2cpp_find_method(g_cls_depot_selector, "UpdateSelectedList", 1);
        if (mi_ds_upd) {
            installed += install_gp_hook(&g_hk_depot_update_sel, "DepotSelector.UpdateSelectedList",
                mi_ds_upd, hk_depot_update_selected_list, (void **)&orig_depot_update_sel) ? 1 : 0;
        }
        const MethodInfo *mi_ds_init = s2cp_il2cpp_find_method(g_cls_depot_selector, "InitializeDepotSelectionFromSave", 0);
        if (mi_ds_init) {
            installed += install_gp_hook(&g_hk_depot_init_save, "DepotSelector.InitializeDepotSelectionFromSave",
                mi_ds_init, hk_depot_init_from_save, (void **)&orig_depot_init_save) ? 1 : 0;
        }
    }

    if (g_cls_s2_lobby_mgr) {
        const MethodInfo *mi_get_depots = s2cp_il2cpp_find_method(g_cls_s2_lobby_mgr, "GetCurrentlyLoadedDepotIDs", 0);
        if (mi_get_depots) {
            installed += install_gp_hook(&g_hk_lobby_get_loaded_depots, "S2LobbyManager.GetCurrentlyLoadedDepotIDs",
                mi_get_depots, hk_lobby_get_loaded_depot_ids, (void **)&orig_lobby_get_loaded_depots) ? 1 : 0;
        }
    }

    if (g_cls_chest_ctrl) {
        const MethodInfo *mi_ch_init = s2cp_il2cpp_find_method(g_cls_chest_ctrl, "InitializeComponent", 1);
        if (mi_ch_init) {
            installed += install_gp_hook(&g_hk_chest_init_comp, "ChestController.InitializeComponent",
                mi_ch_init, hk_chest_init_comp, (void **)&orig_chest_init_comp) ? 1 : 0;
        }
        const MethodInfo *mi_ch_act = s2cp_il2cpp_find_method(g_cls_chest_ctrl, "OnActive", 0);
        if (mi_ch_act) {
            installed += install_gp_hook(&g_hk_chest_on_active, "ChestController.OnActive",
                mi_ch_act, hk_chest_on_active, (void **)&orig_chest_on_active) ? 1 : 0;
        }
        const MethodInfo *mi_ch_net = s2cp_il2cpp_find_method(g_cls_chest_ctrl, "NetworkOpen", 1);
        if (mi_ch_net) {
            installed += install_gp_hook(&g_hk_chest_net_open, "ChestController.NetworkOpen",
                mi_ch_net, hk_chest_network_open, (void **)&orig_chest_net_open) ? 1 : 0;
        }
        const MethodInfo *mi_ch_open = s2cp_il2cpp_find_method(g_cls_chest_ctrl, "Open", 2);
        if (mi_ch_open) {
            installed += install_gp_hook(&g_hk_chest_open, "ChestController.Open",
                mi_ch_open, hk_chest_open, (void **)&orig_chest_open) ? 1 : 0;
        }
    }

    if (g_cls_game_entity) {
        const MethodInfo *mi_ent_act = s2cp_il2cpp_find_method(g_cls_game_entity, "ActivateEntity", 0);
        if (mi_ent_act) {
            installed += install_gp_hook(&g_hk_entity_activate, "GameEntity.ActivateEntity",
                mi_ent_act, hk_entity_activate, (void **)&orig_entity_activate) ? 1 : 0;
        }
    }

    if (g_cls_entity_mgr) {
        const MethodInfo *mi_ent_reg = s2cp_il2cpp_find_method(g_cls_entity_mgr, "EntityRegisteredAndCreated", 1);
        if (mi_ent_reg) {
            installed += install_gp_hook(&g_hk_entmgr_registered, "GameEntityManager.EntityRegisteredAndCreated",
                mi_ent_reg, hk_entmgr_registered, (void **)&orig_entmgr_registered) ? 1 : 0;
        }
    }

    if (g_cls_entity_class) {
        const MethodInfo *mi_ec_rank = s2cp_il2cpp_find_method(g_cls_entity_class, "SetStartingRankInfo", 3);
        if (mi_ec_rank) {
            installed += install_gp_hook(&g_hk_entity_class_set_rank, "EntityClass.SetStartingRankInfo",
                mi_ec_rank, hk_entity_class_set_rank, (void **)&orig_entity_class_set_rank) ? 1 : 0;
        }
        const MethodInfo *mi_ec_crank = s2cp_il2cpp_find_method(g_cls_entity_class, "SetCurrentRank", 2);
        if (mi_ec_crank) {
            installed += install_gp_hook(&g_hk_entity_class_set_cur_rank, "EntityClass.SetCurrentRank",
                mi_ec_crank, hk_entity_class_set_cur_rank, (void **)&orig_entity_class_set_cur_rank) ? 1 : 0;
        }
    }

    if (g_cls_entity_complex_stats) {
        const MethodInfo *mi_set_pl = s2cp_il2cpp_find_method(g_cls_entity_complex_stats, "set_CurrentPlating", 1);
        if (mi_set_pl) {
            installed += install_gp_hook(&g_hk_stats_set_plating, "EntityComplexStats.set_CurrentPlating",
                mi_set_pl, hk_stats_set_current_plating, (void **)&orig_stats_set_plating) ? 1 : 0;
        }
    }

    if (g_cls_mod_cur_shield) {
        const MethodInfo *mi_mcs = s2cp_il2cpp_find_method(g_cls_mod_cur_shield, "ModifyShield", 1);
        if (mi_mcs) {
            installed += install_gp_hook(&g_hk_mod_shield_apply, "ModifyCurrentShield.ModifyShield",
                mi_mcs, hk_mod_shield_apply, (void **)&orig_mod_shield_apply) ? 1 : 0;
        }
    }

    if (g_cls_pickup_drop_gm) {
        const MethodInfo *mi_pdfgm = s2cp_il2cpp_find_method(g_cls_pickup_drop_gm, "InitializeData", 1);
        if (mi_pdfgm) {
            installed += install_gp_hook(&g_hk_pickup_drop_init, "PickupDropFromGameMode.InitializeData",
                mi_pdfgm, hk_pickup_drop_init, (void **)&orig_pickup_drop_init) ? 1 : 0;
        }
    }

    if (g_cls_abstract_spawn) {
        const MethodInfo *mi_asp = s2cp_il2cpp_find_method(g_cls_abstract_spawn, "ApplyResult", 1);
        if (mi_asp) {
            installed += install_gp_hook(&g_hk_abstract_spawn_apply, "AbstractSpawn.ApplyResult",
                mi_asp, hk_abstract_spawn_apply, (void **)&orig_abstract_spawn_apply) ? 1 : 0;
        }
    }

    ensure_switchable_slots_six();

    g_startup_cfg = g_cfg;
    g_startup_cfg_init = true;

    bool ui_ok = s2cp_config_ui_install();

    s2cp_log(1, "Gameplay hooks installed: %d active (config_ui=%s VanillaBalance=%d UpgradeKitDropScale=%.2f ElitePowerScale=%.2f FixShieldDronePlating=%d HudBannerPosition=%s)",
             installed,
             ui_ok ? "OK" : "PARTIAL",
             g_cfg.vanilla_balance ? 1 : 0,
             g_cfg.upgrade_kit_drop_scale,
             g_cfg.elite_power_scale,
             g_cfg.fix_shield_drone_plating ? 1 : 0,
             g_cfg.hud_banner_right ? "right" : "top");
    return installed > 0;
}

void s2cp_gameplay_hooks_shutdown(void) {
    s2cp_config_ui_shutdown();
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

void s2cp_gameplay_on_remote_chest_event(const s2cp_chest_event_t *evt) {
    if (!evt || !g_gp_cs_init) return;
    EnterCriticalSection(&g_gp_cs);
    if (evt->kind == (uint8_t)S2CP_CHEST_MIMIC) {
        s2cp_chest_mark_mimic_remote(&g_chest_dir, evt->chest_key, evt->variant);
    }
    if (g_pending_remote_chest_count < S2CP_PENDING_REMOTE_CAP) {
        g_pending_remote_chests[g_pending_remote_chest_count++] = *evt;
    }
    LeaveCriticalSection(&g_gp_cs);
}

void s2cp_gameplay_on_remote_rival_event(const s2cp_rival_event_t *evt) {
    if (!evt || !g_gp_cs_init) return;
    EnterCriticalSection(&g_gp_cs);
    if (g_pending_remote_rival_count < S2CP_PENDING_REMOTE_CAP) {
        g_pending_remote_rivals[g_pending_remote_rival_count++] = *evt;
    }
    LeaveCriticalSection(&g_gp_cs);
}

void s2cp_gameplay_on_desync_reconcile(const s2cp_state_checksum_t *remote_cs) {
    if (!remote_cs || !g_gp_cs_init) return;

    bool should_reconcile = false;
    s2cp_state_checksum_t local_cs;

    EnterCriticalSection(&g_gp_cs);
    memset(&local_cs, 0, sizeof(local_cs));
    local_cs.tick           = g_sim_tick;
    local_cs.level_seed     = g_level_seed;
    local_cs.player_count   = g_last_player_count;
    local_cs.flags          = 0u;
    local_cs.last_event_seq = g_last_event_seq;
    local_cs.state_hash64   = s2cp_compute_state_checksum(
        local_cs.tick,
        local_cs.level_seed,
        local_cs.player_count,
        local_cs.last_event_seq,
        ((uint64_t)g_kill_count_total << 32) ^ g_director.rng_state);

    should_reconcile = s2cp_is_authoritative_mismatch(&local_cs, remote_cs);
    if (should_reconcile) {
        g_desync_reconcile_seq = g_last_event_seq;
        InterlockedExchange(&g_desync_reconcile_pending, 1);
    } else if (g_sim_tick != remote_cs->tick) {
        /* Authoritative state matches; align FPS-driven sim tick gently without snapshot storm. */
        g_sim_tick = remote_cs->tick;
    }
    LeaveCriticalSection(&g_gp_cs);

    if (should_reconcile) {
        s2cp_log(1, "N6 Authoritative state mismatch: local(tick=%u seed=%u players=%u seq=%u) remote(tick=%u seed=%u players=%u seq=%u)",
                 (unsigned)local_cs.tick, (unsigned)local_cs.level_seed,
                 (unsigned)local_cs.player_count, (unsigned)local_cs.last_event_seq,
                 (unsigned)remote_cs->tick, (unsigned)remote_cs->level_seed,
                 (unsigned)remote_cs->player_count, (unsigned)remote_cs->last_event_seq);
    } else {
        s2cp_log(3, "N6 Authoritative sync OK (alignedTick=%u remoteTick=%u)",
                 (unsigned)local_cs.tick, (unsigned)remote_cs->tick);
    }
}

static uint8_t count_mask_bits_capped6(uint64_t lo, uint64_t hi) {
    uint32_t c = 0u;
    while (lo && c < 6u) {
        lo &= (lo - 1ULL);
        ++c;
    }
    while (hi && c < 6u) {
        hi &= (hi - 1ULL);
        ++c;
    }
    return (uint8_t)c;
}

bool s2cp_gameplay_export_resync_state(s2cp_resync_snapshot_t *out_snap) {
    if (!out_snap || !g_gp_cs_init) {
        return false;
    }
    memset(out_snap, 0, sizeof(*out_snap));

    /* Read IL2CPP state outside g_gp_cs (VEH-guarded, no lock held across IL2CPP calls). */
    uint64_t mod_lo = 0ULL;
    uint64_t mod_hi = 0ULL;
    uint8_t  slot_count = 0u;
    bool     gm_valid = read_active_mods_from_il2cpp(&mod_lo, &mod_hi, &slot_count);

    EnterCriticalSection(&g_gp_cs);
    if (gm_valid) {
        g_active_mod_mask    = mod_lo;
        g_active_mod_mask_hi = mod_hi;
    } else {
        mod_lo     = g_active_mod_mask;
        mod_hi     = g_active_mod_mask_hi;
        slot_count = count_mask_bits_capped6(mod_lo, mod_hi);
    }

    uint8_t flags = 0u;
    if (g_director.floor_cleared || g_floor_cleared) {
        flags |= 0x01u;
    }
    if (g_last_suspend_triggers || !g_cfg.enable_event_director ||
        (mod_hi & S2CP_MOD_HI_BIT_QUIET_SECTOR) != 0ULL) {
        flags |= 0x02u;
    }

    float elapsed_s = (isfinite(g_director.level_time_sec) && g_director.level_time_sec > 0.0f)
                          ? g_director.level_time_sec : 0.0f;
    float cd_s      = (isfinite(g_director.global_cooldown_remaining) && g_director.global_cooldown_remaining > 0.0f)
                          ? g_director.global_cooldown_remaining : 0.0f;

    uint32_t last_seq = g_last_event_seq;
    if (last_seq == 0u && g_director.next_event_seq > 1u) {
        last_seq = g_director.next_event_seq - 1u;
    }

    out_snap->server_tick           = g_sim_tick;
    out_snap->level_seed            = g_level_seed;
    out_snap->floor_index           = g_floor_index;
    out_snap->difficulty_slot_count = (slot_count <= 6u) ? slot_count : 6u;
    out_snap->flags                 = flags;
    out_snap->director_elapsed_ms   = (uint32_t)(elapsed_s * 1000.0f + 0.5f);
    out_snap->director_cooldown_ms  = (uint32_t)(cd_s * 1000.0f + 0.5f);
    out_snap->last_event_seq        = last_seq;
    out_snap->kill_count_total      = g_kill_count_total;
    out_snap->last_event_id         = (uint16_t)g_director.last_event_id;
    out_snap->reserved              = 0u;
    out_snap->active_mod_mask_lo    = mod_lo;
    out_snap->active_mod_mask_hi    = mod_hi;
    out_snap->director_rng_state    = g_director.rng_state;
    LeaveCriticalSection(&g_gp_cs);

    return true;
}

bool s2cp_gameplay_apply_resync_state(const s2cp_resync_snapshot_t *snap) {
    if (!snap || !g_gp_cs_init) {
        return false;
    }

    size_t cached_pcount = 0u;
    if (g_il2cpp.ready && g_entity_mgr) {
        Il2CppObject *players[8];
        cached_pcount = collect_players(players);
    }

    EnterCriticalSection(&g_gp_cs);
    if (g_director.level_seed != snap->level_seed || g_director.rng_state == 0ULL) {
        s2cp_event_director_reset_level(&g_director, snap->level_seed, g_cfg.enable_event_director, true);
    }
    s2cp_event_director_set_intervals(&g_director, g_cfg.event_interval_sec, g_cfg.chaos_event_interval_sec);
    s2cp_event_director_set_entry_delay(&g_director, g_cfg.event_entry_delay_sec);
    if (g_chest_dir.level_seed != snap->level_seed) {
        s2cp_chest_director_reset(&g_chest_dir, snap->level_seed, g_cfg.mimic_chest_chance_pct);
        g_floor_chests_count = 0u;
    }

    if (cached_pcount > 0u) {
        g_last_player_count = (uint16_t)cached_pcount;
    }
    g_sim_tick              = snap->server_tick;
    g_level_seed            = snap->level_seed;
    g_floor_index           = snap->floor_index;
    g_active_mod_mask       = snap->active_mod_mask_lo;
    g_active_mod_mask_hi    = snap->active_mod_mask_hi;
    g_mods_cached_for_floor = true;
    g_mods_last_refresh_ms  = s2cp_now_ms();
    g_last_event_seq        = snap->last_event_seq;
    g_kill_count_total      = snap->kill_count_total;
    g_pending_remote_count  = 0u;

    g_director.level_seed                = snap->level_seed;
    g_director.rng_state                 = snap->director_rng_state;
    g_director.level_time_sec            = (float)snap->director_elapsed_ms / 1000.0f;
    g_director.global_cooldown_remaining = (float)snap->director_cooldown_ms / 1000.0f;
    g_director.next_event_seq            = snap->last_event_seq + 1u;
    g_director.last_event_id             = (snap->last_event_id < S2CP_EVENT_CAPACITY)
                                               ? (s2cp_event_id_t)snap->last_event_id
                                               : EVT_NONE;
    if (g_director.last_event_id != EVT_NONE &&
        (g_director.recent_history_count == 0u ||
         g_director.recent_history[0] != g_director.last_event_id)) {
        for (size_t k = S2CP_RECENT_HISTORY_LEN - 1u; k > 0u; --k) {
            g_director.recent_history[k] = g_director.recent_history[k - 1u];
        }
        g_director.recent_history[0] = g_director.last_event_id;
        if (g_director.recent_history_count < (uint8_t)S2CP_RECENT_HISTORY_LEN) {
            g_director.recent_history_count++;
        }
        if (g_director.recent_history_count >= 2u) {
            g_director.prev_event_id = g_director.recent_history[1];
        }
    }
    g_director.floor_cleared             = ((snap->flags & 0x01u) != 0u);
    g_floor_cleared                      = g_director.floor_cleared;
    g_last_suspend_triggers              = ((snap->flags & 0x02u) != 0u);
    g_quiet_sector_logged                = false;
    g_has_last_client_rival_evt          = false;
    InterlockedExchange(&g_desync_reconcile_pending, 0);
    LeaveCriticalSection(&g_gp_cs);

    s2cp_log(1, "R7 Applied resync snapshot (tick=%u seed=%u floor=%u slots=%u seq=%u lo=0x%016llX hi=0x%016llX)",
             (unsigned)snap->server_tick,
             (unsigned)snap->level_seed,
             (unsigned)snap->floor_index,
             (unsigned)snap->difficulty_slot_count,
             (unsigned)snap->last_event_seq,
             (unsigned long long)snap->active_mod_mask_lo,
             (unsigned long long)snap->active_mod_mask_hi);
    return true;
}

bool s2cp_gameplay_consume_desync_reconcile(uint32_t *out_last_event_seq) {
    if (InterlockedCompareExchange(&g_desync_reconcile_pending, 0, 1) != 1) {
        return false;
    }
    uint32_t seq = 0u;
    if (g_gp_cs_init) {
        EnterCriticalSection(&g_gp_cs);
        seq = g_desync_reconcile_seq;
        LeaveCriticalSection(&g_gp_cs);
    } else {
        seq = g_desync_reconcile_seq;
    }
    if (out_last_event_seq) {
        *out_last_event_seq = seq;
    }
    return true;
}

bool s2cp_gameplay_export_active_rival_event(s2cp_rival_event_t *out_evt) {
    if (!out_evt || !g_gp_cs_init) {
        return false;
    }
    memset(out_evt, 0, sizeof(*out_evt));

    EnterCriticalSection(&g_gp_cs);
    if (!g_rival_active || g_rival_bounty_paid || g_rival_expired ||
        g_teleporter_triggered || g_rival_squad_size < 1u ||
        g_rival_squad_size > S2CP_RIVAL_MAX_SQUAD) {
        LeaveCriticalSection(&g_gp_cs);
        return false;
    }

    uint8_t sq = g_rival_squad_size;
    uint8_t tier = (g_rival_floor_tier >= 1u && g_rival_floor_tier <= 3u)
                       ? g_rival_floor_tier : s2cp_rival_floor_to_tier(g_floor_index);
    uint8_t mod_cnt = (g_rival_module_count >= 1u && g_rival_module_count <= 2u)
                          ? g_rival_module_count : 1u;
    uint16_t bounty_credits = (g_rival_bounty_credits > 0u)
                                  ? g_rival_bounty_credits
                                  : s2cp_rival_bounty_credits(tier, sq);

    out_evt->level_seed     = g_level_seed;
    out_evt->event_kind     = (uint8_t)S2CP_RIVAL_EVENT_DEPLOYED;
    out_evt->squad_size     = sq;
    out_evt->floor_tier     = tier;
    out_evt->module_count   = mod_cnt;
    out_evt->bounty_credits = bounty_credits;
    for (uint8_t i = 0u; i < sq; ++i) {
        out_evt->roles[i]   = g_rival_slots[i].role;
        out_evt->perks_a[i] = g_rival_slots[i].perk_a;
        out_evt->perks_b[i] = (g_rival_slots[i].perk_b == S2CP_RIVAL_PERK_NONE)
                                  ? (uint8_t)S2CP_RIVAL_PERK_NONE_WIRE
                                  : g_rival_slots[i].perk_b;
        out_evt->weapons[i] = g_rival_slots[i].weapon_idx;
    }
    LeaveCriticalSection(&g_gp_cs);
    return true;
}

bool s2cp_ui_use_russian(void) {
    return use_russian_ui();
}

static bool read_campaign_bool_prop(const MethodInfo *mi, Il2CppObject *camp, bool *out_val) {
    if (!mi || !camp || !out_val || !g_il2cpp.object_unbox || !s2cp_is_readable_ptr(camp, 32u)) {
        return false;
    }
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi, camp, NULL, &ok);
    if (!ok || !res) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)g_il2cpp.object_unbox(res);
    if (!b || !s2cp_is_readable_ptr(b, 1u)) {
        return false;
    }
    *out_val = (*b != 0u);
    return true;
}

bool s2cp_gameplay_is_in_active_run(void) {
    if (!g_il2cpp.ready) {
        return false;
    }

    if (g_mi_fw_get_campaign) {
        bool ok_camp = false;
        Il2CppObject *camp = s2cp_il2cpp_invoke_safe(g_mi_fw_get_campaign, NULL, NULL, &ok_camp);
        if (ok_camp) {
            if (!camp || !s2cp_is_readable_ptr(camp, 32u)) {
                return false;
            }
            bool flag = false;
            if (read_campaign_bool_prop(g_mi_camp_is_mainmenu, camp, &flag) && flag) {
                return false;
            }
            if (read_campaign_bool_prop(g_mi_camp_is_ended, camp, &flag) && flag) {
                return false;
            }

            /* Campaign is active (!IsMainMenuCampaign && !IsEnded).
             * During floor transitions, hk_set_seed and hk_entmgr_destroy intentionally clear
             * g_active_gamemode / g_entity_mgr; treat that transient window as active run. */
            Il2CppObject *em = g_entity_mgr;
            Il2CppObject *gm = g_active_gamemode;
            if (!em || !gm || !s2cp_is_readable_ptr(em, 32u) || !s2cp_is_readable_ptr(gm, 64u)) {
                return true;
            }
            if (g_mi_gm_get_state && g_il2cpp.object_unbox) {
                bool ok_st = false;
                Il2CppObject *st_res = s2cp_il2cpp_invoke_safe(g_mi_gm_get_state, gm, NULL, &ok_st);
                if (ok_st && st_res) {
                    const int32_t *st_ptr = (const int32_t *)g_il2cpp.object_unbox(st_res);
                    if (st_ptr && s2cp_is_readable_ptr(st_ptr, sizeof(int32_t))) {
                        int32_t gm_state = *st_ptr;
                        /* GameModeState: PreGame=0, Loading=1, WaitingToStart=2, Running=3, WaitingToEnd=4, Finished=5, Abort=6 */
                        return (gm_state >= 1 && gm_state <= 4);
                    }
                }
            }
            return true;
        }
    }

    /* Fallback if FrameworkEnvironment.get_Campaign could not be resolved */
    Il2CppObject *em = g_entity_mgr;
    Il2CppObject *gm = g_active_gamemode;
    if (!em || !gm || !s2cp_is_readable_ptr(em, 32u) || !s2cp_is_readable_ptr(gm, 64u)) {
        return false;
    }
    if (g_off_gm_campaign >= 0) {
        Il2CppObject *camp = read_ptr_at(gm, g_off_gm_campaign);
        if (camp && s2cp_is_readable_ptr(camp, 32u)) {
            bool flag = false;
            if (read_campaign_bool_prop(g_mi_camp_is_mainmenu, camp, &flag) && flag) {
                return false;
            }
            if (read_campaign_bool_prop(g_mi_camp_is_ended, camp, &flag) && flag) {
                return false;
            }
        }
    }
    if (g_mi_gm_get_state && g_il2cpp.object_unbox) {
        bool ok_st = false;
        Il2CppObject *st_res = s2cp_il2cpp_invoke_safe(g_mi_gm_get_state, gm, NULL, &ok_st);
        if (ok_st && st_res) {
            const int32_t *st_ptr = (const int32_t *)g_il2cpp.object_unbox(st_res);
            if (st_ptr && s2cp_is_readable_ptr(st_ptr, sizeof(int32_t))) {
                int32_t gm_state = *st_ptr;
                return (gm_state >= 1 && gm_state <= 4);
            }
        }
    }
    return false;
}

void s2cp_gameplay_get_startup_config(s2cp_config_t *out_cfg) {
    if (!out_cfg) {
        return;
    }
    if (g_startup_cfg_init) {
        *out_cfg = g_startup_cfg;
    } else {
        *out_cfg = g_cfg;
    }
}

void s2cp_gameplay_apply_live_config(const s2cp_config_t *cfg) {
    if (!cfg) {
        return;
    }
    s2cp_config_t clean = *cfg;
    s2cp_config_sanitize(&clean);

    if (g_gp_cs_init) {
        EnterCriticalSection(&g_gp_cs);
        g_cfg = clean;
        g_director.enabled = clean.enable_event_director;
        if (clean.enable_event_director) {
            g_ini_disabled_logged = false;
        }
        s2cp_event_director_set_intervals(&g_director,
                                          clean.event_interval_sec,
                                          clean.chaos_event_interval_sec);
        s2cp_event_director_set_entry_delay(&g_director, clean.event_entry_delay_sec);
        g_chest_dir.mimic_chance_pct = (clean.mimic_chest_chance_pct <= 100u)
                                           ? clean.mimic_chest_chance_pct
                                           : 100u;
        LeaveCriticalSection(&g_gp_cs);
    } else {
        g_cfg = clean;
    }

    s2cp_log(1, "ConfigUI: applied live gameplay config (events=%d interval=%.1fs/%.1fs entry=%.1fs mimic=%u%% chaos=%.2f vanilla=%d kit=%.2f elite=%.2f plating=%d banner=%s rival=%d rivalInt=%.0fs log=%d)",
             clean.enable_event_director ? 1 : 0,
             clean.event_interval_sec,
             clean.chaos_event_interval_sec,
             clean.event_entry_delay_sec,
             (unsigned)clean.mimic_chest_chance_pct,
             clean.chaos_scale,
             clean.vanilla_balance ? 1 : 0,
             clean.upgrade_kit_drop_scale,
             clean.elite_power_scale,
             clean.fix_shield_drone_plating ? 1 : 0,
             clean.hud_banner_right ? "right" : "top",
             clean.enable_rival_squad ? 1 : 0,
             clean.rival_squad_interval_sec,
             (int)clean.log_level);
}

static bool selftest_check_il2cpp_str_nonempty(Il2CppString *str) {
    if (!str || !g_il2cpp.string_length || !s2cp_is_readable_ptr(str, 24u)) {
        return false;
    }
    volatile int32_t len = 0;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        len = g_il2cpp.string_length(str);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "Selftest Gameplay: VEH caught fault in string_length (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        return false;
    }
    return (len > 0);
}

static bool selftest_check_loc_term(Il2CppObject *s2cp_depot,
                                    const MethodInfo *mi_get_cfg_by_id,
                                    Il2CppClass *cls_loca_term_cfg,
                                    int32_t off_lang_vals,
                                    Il2CppObject *rid,
                                    int32_t mod_id,
                                    const char *field_label) {
    if (!s2cp_depot || !mi_get_cfg_by_id || !rid || !s2cp_is_readable_ptr(rid, 24u)) {
        s2cp_log(0, "Selftest Gameplay: mod %d missing DepotResourceID for %s",
                 (int)mod_id, field_label);
        return false;
    }
    int32_t loc_subid = 0;
    if (!read_depot_resource_subid(rid, 777001LL, 1001, &loc_subid) || loc_subid <= 0) {
        s2cp_log(0, "Selftest Gameplay: mod %d %s invalid DepotResourceID (subid=%d)",
                 (int)mod_id, field_label, (int)loc_subid);
        return false;
    }

    void *args[1] = { rid };
    bool ok = false;
    Il2CppObject *loc_cfg = s2cp_il2cpp_invoke_safe(mi_get_cfg_by_id, s2cp_depot, args, &ok);
    if (!ok || !loc_cfg || !s2cp_is_readable_ptr(loc_cfg, 32u)) {
        s2cp_log(0, "Selftest Gameplay: mod %d %s loc_%d failed GetConfigByID (ok=%d obj=%p)",
                 (int)mod_id, field_label, (int)loc_subid, ok ? 1 : 0, (void *)loc_cfg);
        return false;
    }
    if (cls_loca_term_cfg && g_il2cpp.object_get_class) {
        Il2CppClass *lcls = g_il2cpp.object_get_class(loc_cfg);
        if (!lcls || !is_class_or_subclass(lcls, cls_loca_term_cfg)) {
            s2cp_log(0, "Selftest Gameplay: mod %d %s loc_%d unexpected class",
                     (int)mod_id, field_label, (int)loc_subid);
            return false;
        }
    }
    if (off_lang_vals < 0) {
        s2cp_log(0, "Selftest Gameplay: LanguagesValues field offset unresolved");
        return false;
    }

    Il2CppObject *lv_obj = read_ptr_at(loc_cfg, off_lang_vals);
    if (!lv_obj || !s2cp_is_readable_ptr(lv_obj, 24u)) {
        s2cp_log(0, "Selftest Gameplay: mod %d %s loc_%d LanguagesValues is null",
                 (int)mod_id, field_label, (int)loc_subid);
        return false;
    }

    Il2CppArray *arr = NULL;
    uint32_t elem_count = 0u;
    Il2CppClass *lv_cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(lv_obj) : NULL;
    const char *lv_cname = (lv_cls && g_il2cpp.class_get_name) ? g_il2cpp.class_get_name(lv_cls) : NULL;
    if (lv_cname && strstr(lv_cname, "[]") != NULL) {
        arr = (Il2CppArray *)lv_obj;
        (void)s2cp_il2cpp_get_array_data(arr, &elem_count);
    } else {
        ensure_list_offsets(lv_obj);
        if (g_off_list_items >= 0 && g_off_list_size >= 0) {
            int32_t sz = read_i32_at(lv_obj, g_off_list_size);
            arr = (Il2CppArray *)read_ptr_at(lv_obj, g_off_list_items);
            if (sz > 0) {
                uint32_t cap = 0u;
                (void)s2cp_il2cpp_get_array_data(arr, &cap);
                elem_count = ((uint32_t)sz < cap) ? (uint32_t)sz : cap;
            }
        }
    }

    uint32_t arr_cap = 0u;
    Il2CppString **elems = arr ? (Il2CppString **)s2cp_il2cpp_get_array_data(arr, &arr_cap) : NULL;
    if (!elems || elem_count < 4u || arr_cap < 4u ||
        !s2cp_is_readable_ptr(elems, 4u * sizeof(void *))) {
        s2cp_log(0, "Selftest Gameplay: mod %d %s loc_%d LanguagesValues too small (cnt=%u cap=%u)",
                 (int)mod_id, field_label, (int)loc_subid, (unsigned)elem_count, (unsigned)arr_cap);
        return false;
    }

    Il2CppString *en_str = NULL;
    Il2CppString *ru_str = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        en_str = elems[0];
        ru_str = elems[3];
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "Selftest Gameplay: VEH caught fault reading LanguagesValues for loc_%d",
                 (int)loc_subid);
        return false;
    }

    if (!selftest_check_il2cpp_str_nonempty(en_str) || !selftest_check_il2cpp_str_nonempty(ru_str)) {
        s2cp_log(0, "Selftest Gameplay: mod %d %s loc_%d missing EN or RU translation (en=%p ru=%p)",
                 (int)mod_id, field_label, (int)loc_subid, (void *)en_str, (void *)ru_str);
        return false;
    }
    return true;
}

bool s2cp_gameplay_run_selftest(void) {
    static const int32_t kModIds[26] = {
        201, 202, 203, 204, 205, 206,
        251, 252, 253, 254, 255, 256, 257, 258, 259, 260,
        261, 262, 263, 264, 265, 266, 267, 268, 269, 270
    };

    uint32_t veh_start = s2cp_veh_get_fault_count();
    uint32_t exc_start = s2cp_il2cpp_get_managed_exc_count();

    if (!g_il2cpp.ready) {
        s2cp_log(0, "Selftest Gameplay: FAIL IL2CPP not ready");
        return false;
    }

    /* 1. Verify SwitchableSlots == 6 */
    ensure_switchable_slots_six();
    int32_t switchable_slots = -1;
    if (g_il2cpp.field_static_get_value && g_fld_fw_constants && g_off_s2const_slots >= 0) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            Il2CppObject *constants = NULL;
            g_il2cpp.field_static_get_value(g_fld_fw_constants, &constants);
            if (constants && s2cp_is_readable_ptr(constants, (size_t)g_off_s2const_slots + sizeof(int32_t))) {
                switchable_slots = *(const int32_t *)((const uint8_t *)constants + g_off_s2const_slots);
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "Selftest Gameplay: VEH caught fault reading Synthetik2Constants (code=0x%08lX addr=0x%llX)",
                     (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        }
    }

    /* 2. Verify 30 events in runtime registry */
    size_t evt_count = s2cp_event_registry_count();

    /* 3. Verify Depot 777001_1001 loaded in DepotDataManager */
    Il2CppObject *s2cp_depot = find_s2cp_depot_object();
    bool in_loaded_depots = false;
    if (g_il2cpp.field_static_get_value && g_fld_fw_depot_mgr) {
        Il2CppObject *ddm = NULL;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            g_il2cpp.field_static_get_value(g_fld_fw_depot_mgr, &ddm);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "Selftest Gameplay: VEH caught fault reading DepotDataManager (code=0x%08lX addr=0x%llX)",
                     (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
            ddm = NULL;
        }
        if (ddm && s2cp_is_readable_ptr(ddm, 40u)) {
            int32_t off_loaded = (g_off_ddm_loaded >= 0) ? g_off_ddm_loaded : 0x18;
            Il2CppObject *loaded_list = read_ptr_at(ddm, off_loaded);
            if (find_s2cp_depot_in_list(loaded_list) != NULL) {
                in_loaded_depots = true;
            }
        }
    }

    bool configs_loaded = false;
    if (s2cp_depot && g_cls_depot) {
        const MethodInfo *mi_loaded = s2cp_il2cpp_find_method(g_cls_depot, "get_IsConfigsLoaded", 0);
        if (mi_loaded && g_il2cpp.object_unbox) {
            bool ok = false;
            Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi_loaded, s2cp_depot, NULL, &ok);
            if (ok && res) {
                const uint8_t *b = (const uint8_t *)g_il2cpp.object_unbox(res);
                if (b && s2cp_is_readable_ptr(b, 1u) && *b != 0u) {
                    configs_loaded = true;
                }
            }
        }
    }

    /* 4. Verify LocalizationSettings selected locale */
    bool locale_ok = false;
    char locale_name[64];
    snprintf(locale_name, sizeof(locale_name), "(unresolved)");
    if (g_mi_get_sel_locale && g_mi_get_locale_name) {
        bool ok = false;
        Il2CppObject *loc = s2cp_il2cpp_invoke_safe(g_mi_get_sel_locale, NULL, NULL, &ok);
        if (ok && loc && s2cp_is_readable_ptr(loc, 16u)) {
            Il2CppString *lname = (Il2CppString *)s2cp_il2cpp_invoke_safe(g_mi_get_locale_name, loc, NULL, &ok);
            if (ok && selftest_check_il2cpp_str_nonempty(lname)) {
                locale_ok = true;
                int32_t llen = g_il2cpp.string_length(lname);
                const uint16_t *lch = g_il2cpp.string_chars ? g_il2cpp.string_chars(lname) : NULL;
                if (lch && llen > 0) {
                    int n = WideCharToMultiByte(CP_UTF8, 0, (LPCWCH)lch, llen,
                                                locale_name, (int)sizeof(locale_name) - 1,
                                                NULL, NULL);
                    if (n > 0) locale_name[n] = '\0';
                }
            }
        }
    }

    /* 5. Inspect all 26 custom DifficultyModifierConfig entries (201..206, 251..270) & localization terms */
    uint32_t mods_ok = 0u;
    uint32_t loc_terms_ok = 0u;
    bool judge270_ok = false;

    const MethodInfo *mi_get_cfg_by_id = g_cls_depot
        ? s2cp_il2cpp_find_method_by_param_type(g_cls_depot, "GetConfigByID", 1, 0, "DepotResourceID")
        : NULL;
    if (!mi_get_cfg_by_id && g_cls_depot) {
        mi_get_cfg_by_id = s2cp_il2cpp_find_method(g_cls_depot, "GetConfigByID", 1);
    }
    const MethodInfo *mi_has_res = g_cls_depot
        ? s2cp_il2cpp_find_method_by_param_type(g_cls_depot, "DoesResourceIDExistsInResources", 1, 0, "DepotResourceID")
        : NULL;
    const MethodInfo *mi_is_valid = g_cls_diff_mod_cfg
        ? find_method_hierarchy(g_cls_diff_mod_cfg, "IsValid", 0)
        : NULL;
    const MethodInfo *mi_loc_name = g_cls_diff_mod_cfg
        ? find_method_hierarchy(g_cls_diff_mod_cfg, "GetLocalizedName", 0)
        : NULL;
    const MethodInfo *mi_loc_desc = g_cls_diff_mod_cfg
        ? find_method_hierarchy(g_cls_diff_mod_cfg, "GetLocalizedDescription", 0)
        : NULL;
    const MethodInfo *mi_loc_sec = g_cls_diff_mod_cfg
        ? find_method_hierarchy(g_cls_diff_mod_cfg, "GetLocalizedSecondaryDescription", 0)
        : NULL;

    int32_t off_mod_resid = (g_off_diffcfg_resid >= 0)
        ? g_off_diffcfg_resid
        : s2cp_il2cpp_get_field_offset(g_cls_diff_mod_cfg, "ResourceID");
    int32_t off_mod_name  = s2cp_il2cpp_get_field_offset(g_cls_diff_mod_cfg, "Name");
    int32_t off_mod_desc  = s2cp_il2cpp_get_field_offset(g_cls_diff_mod_cfg, "Description");
    int32_t off_mod_sec   = s2cp_il2cpp_get_field_offset(g_cls_diff_mod_cfg, "SecondayDescription");
    int32_t off_mod_icon  = s2cp_il2cpp_get_field_offset(g_cls_diff_mod_cfg, "Icon");

    Il2CppClass *cls_loca_term_cfg = s2cp_il2cpp_find_class(
        "Framework.dll",
        "FlowFire.Framework.AssetManagement.Depots.ConfigurationTypes.Localization",
        "LocalizationTermConfiguration");
    int32_t off_lang_vals = cls_loca_term_cfg
        ? s2cp_il2cpp_get_field_offset(cls_loca_term_cfg, "LanguagesValues")
        : -1;

    if (s2cp_depot && mi_get_cfg_by_id && g_cls_depot_res_id && g_mi_depot_ctor3 &&
        g_il2cpp.object_new && off_mod_resid >= 0 && off_mod_name >= 0 &&
        off_mod_desc >= 0 && off_mod_sec >= 0) {
        for (size_t i = 0u; i < 26u; ++i) {
            int32_t mod_id = kModIds[i];
            Il2CppObject *rid = g_il2cpp.object_new(g_cls_depot_res_id);
            if (!rid) {
                s2cp_log(0, "Selftest Gameplay: failed to allocate DepotResourceID for mod %d", (int)mod_id);
                continue;
            }
            int64_t c = 777001LL;
            int32_t d = 1001;
            int32_t s = mod_id;
            void *ctor_args[3] = { &c, &d, &s };
            bool ok = false;
            (void)s2cp_il2cpp_invoke_safe(g_mi_depot_ctor3, rid, ctor_args, &ok);
            if (!ok) {
                s2cp_log(0, "Selftest Gameplay: DepotResourceID..ctor failed for mod %d", (int)mod_id);
                continue;
            }

            if (mi_has_res && g_il2cpp.object_unbox) {
                void *has_args[1] = { rid };
                Il2CppObject *hres = s2cp_il2cpp_invoke_safe(mi_has_res, s2cp_depot, has_args, &ok);
                const uint8_t *hb = (ok && hres) ? (const uint8_t *)g_il2cpp.object_unbox(hres) : NULL;
                if (!ok || !hb || !s2cp_is_readable_ptr(hb, 1u) || *hb == 0u) {
                    s2cp_log(0, "Selftest Gameplay: Depot 777001_1001 missing resource for mod %d", (int)mod_id);
                    continue;
                }
            }

            void *get_args[1] = { rid };
            Il2CppObject *mod_cfg = s2cp_il2cpp_invoke_safe(mi_get_cfg_by_id, s2cp_depot, get_args, &ok);
            if (!ok || !mod_cfg || !s2cp_is_readable_ptr(mod_cfg, 32u)) {
                s2cp_log(0, "Selftest Gameplay: GetConfigByID failed for mod %d", (int)mod_id);
                continue;
            }
            if (g_cls_diff_mod_cfg && g_il2cpp.object_get_class) {
                Il2CppClass *mcls = g_il2cpp.object_get_class(mod_cfg);
                if (!mcls || !is_class_or_subclass(mcls, g_cls_diff_mod_cfg)) {
                    s2cp_log(0, "Selftest Gameplay: mod %d is not DifficultyModifierConfig", (int)mod_id);
                    continue;
                }
            }

            int32_t read_subid = 0;
            Il2CppObject *cfg_rid = read_ptr_at(mod_cfg, off_mod_resid);
            if (!read_depot_resource_subid(cfg_rid, 777001LL, 1001, &read_subid) || read_subid != mod_id) {
                s2cp_log(0, "Selftest Gameplay: mod %d ResourceID mismatch (%d)", (int)mod_id, (int)read_subid);
                continue;
            }

            if (mi_is_valid && g_il2cpp.object_unbox) {
                Il2CppObject *vres = s2cp_il2cpp_invoke_safe(mi_is_valid, mod_cfg, NULL, &ok);
                const uint8_t *vb = (ok && vres) ? (const uint8_t *)g_il2cpp.object_unbox(vres) : NULL;
                if (!ok || !vb || !s2cp_is_readable_ptr(vb, 1u) || *vb == 0u) {
                    s2cp_log(0, "Selftest Gameplay: mod %d IsValid() returned false", (int)mod_id);
                    continue;
                }
            }

            bool runtime_loc_ok = true;
            if (mi_loc_name) {
                Il2CppString *s_name = (Il2CppString *)s2cp_il2cpp_invoke_safe(mi_loc_name, mod_cfg, NULL, &ok);
                if (!ok || !selftest_check_il2cpp_str_nonempty(s_name)) runtime_loc_ok = false;
            }
            if (mi_loc_desc) {
                Il2CppString *s_desc = (Il2CppString *)s2cp_il2cpp_invoke_safe(mi_loc_desc, mod_cfg, NULL, &ok);
                if (!ok || !selftest_check_il2cpp_str_nonempty(s_desc)) runtime_loc_ok = false;
            }
            if (mi_loc_sec) {
                Il2CppString *s_sec = (Il2CppString *)s2cp_il2cpp_invoke_safe(mi_loc_sec, mod_cfg, NULL, &ok);
                if (!ok || !selftest_check_il2cpp_str_nonempty(s_sec)) runtime_loc_ok = false;
            }
            if (!runtime_loc_ok) {
                s2cp_log(0, "Selftest Gameplay: mod %d GetLocalized*() returned empty or threw exception", (int)mod_id);
                continue;
            }

            bool terms_ok = true;
            if (selftest_check_loc_term(s2cp_depot, mi_get_cfg_by_id, cls_loca_term_cfg, off_lang_vals,
                                        read_ptr_at(mod_cfg, off_mod_name), mod_id, "Name")) {
                loc_terms_ok++;
            } else {
                terms_ok = false;
            }
            if (selftest_check_loc_term(s2cp_depot, mi_get_cfg_by_id, cls_loca_term_cfg, off_lang_vals,
                                        read_ptr_at(mod_cfg, off_mod_desc), mod_id, "Description")) {
                loc_terms_ok++;
            } else {
                terms_ok = false;
            }
            if (selftest_check_loc_term(s2cp_depot, mi_get_cfg_by_id, cls_loca_term_cfg, off_lang_vals,
                                        read_ptr_at(mod_cfg, off_mod_sec), mod_id, "SecondayDescription")) {
                loc_terms_ok++;
            } else {
                terms_ok = false;
            }

            if (terms_ok) {
                mods_ok++;
                if (mod_id == 270) {
                    int32_t icon_sub = 0;
                    Il2CppObject *icon_rid = (off_mod_icon >= 0) ? read_ptr_at(mod_cfg, off_mod_icon) : NULL;
                    if (read_depot_resource_subid(icon_rid, 0LL, 0, &icon_sub) && icon_sub > 0) {
                        judge270_ok = true;
                    } else {
                        s2cp_log(0, "Selftest Gameplay: Judge Contractor 270 missing valid Icon resource");
                    }
                }
            }
        }
    }

    uint32_t veh_delta = s2cp_veh_get_fault_count() - veh_start;
    uint32_t exc_delta = s2cp_il2cpp_get_managed_exc_count() - exc_start;
    bool pass = (s2cp_depot != NULL) &&
                in_loaded_depots &&
                configs_loaded &&
                (switchable_slots == 6) &&
                (evt_count == 30u) &&
                locale_ok &&
                (mods_ok == 26u) &&
                (loc_terms_ok == 78u) &&
                judge270_ok &&
                (veh_delta == 0u) &&
                (exc_delta == 0u);

    s2cp_log(pass ? 1 : 0,
             "Selftest Gameplay: %s (depot=%d loaded=%d cfgLoaded=%d slots=%d events=%zu locale=%s(%d) modifiers=%u/26 loc_terms=%u/78 judge270=%d veh_delta=%u exc_delta=%u)",
             pass ? "PASS" : "FAIL",
             s2cp_depot != NULL ? 1 : 0,
             in_loaded_depots ? 1 : 0,
             configs_loaded ? 1 : 0,
             (int)switchable_slots,
             evt_count,
             locale_name,
             locale_ok ? 1 : 0,
             (unsigned)mods_ok,
             (unsigned)loc_terms_ok,
             judge270_ok ? 1 : 0,
             (unsigned)veh_delta,
             (unsigned)exc_delta);
    return pass;
}
