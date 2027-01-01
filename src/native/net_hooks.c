#include "il2cpp_api.h"
#include "hook_x64.h"
#include "chest_director.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------- Runtime Netcode State (R6 & R7) ---------------- */

static CRITICAL_SECTION         g_net_cs;
static volatile bool            g_net_cs_init = false;
static DWORD                    g_n4_bypass_tls = TLS_OUT_OF_INDEXES;
static DWORD                    g_entity_ask_tls = TLS_OUT_OF_INDEXES;

static bool net_cs_enter_if_init(void) {
    if (!g_net_cs_init) {
        return false;
    }
    EnterCriticalSection(&g_net_cs);
    return true;
}

static void net_cs_leave_if_init(bool entered) {
    if (entered) {
        LeaveCriticalSection(&g_net_cs);
    }
}

static s2cp_p2p_policy_t        g_client_policy;
static s2cp_p2p_policy_t        g_host_policy;
static s2cp_keepalive_filter_t  g_keepalive_filter;
static s2cp_defer_queue_t       g_defer_queue;
static s2cp_rtt_tracker_t       g_rtt_tracker;
static s2cp_peer_table_t        g_peer_table;
static s2cp_desync_filter_t     g_desync_filter;
static s2cp_reconnect_fsm_t     g_reconnect_fsm;

static Il2CppObject * volatile  g_active_net_client    = NULL;
static Il2CppObject * volatile  g_active_net_server    = NULL;
static Il2CppObject * volatile  g_active_steam_p2p     = NULL;
static Il2CppObject * volatile  g_active_steam_srv_p2p = NULL;
static Il2CppObject * volatile  g_active_direct_p2p    = NULL;
static Il2CppObject * volatile  g_active_direct_srv_p2p = NULL;
static Il2CppObject * volatile  g_active_lobby_mgr     = NULL;
static Il2CppObject * volatile  g_active_loading_mgr   = NULL;
static Il2CppObject * volatile  g_active_pickup_cli    = NULL;

static volatile LONG g_current_tick        = 0;
static volatile LONG g_heartbeat_seq       = 1;
static volatile LONG g_session_counter     = 0;
static uint64_t      g_session_nonce       = 0ULL;
static volatile LONG g_is_host             = 0;
static volatile LONG g_is_multiplayer      = 0;
static uint64_t      g_last_cli_tick_ms    = 0ULL;

typedef enum s2cp_lobby_role {
    S2CP_LOBBY_ROLE_NONE = 0,
    S2CP_LOBBY_ROLE_HOST = 1,
    S2CP_LOBBY_ROLE_CLIENT = 2
} s2cp_lobby_role_t;

/* Local vs host-authoritative config isolation & dual-path sync state (guarded by g_net_cs) */
static s2cp_config_t     g_local_cfg;
static bool              g_local_cfg_init          = false;
static s2cp_config_t     g_remote_host_cfg;
static bool              g_has_remote_host_cfg     = false;
static uint16_t          g_remote_host_seq         = 0u;
static uint32_t          g_remote_host_hash        = 0u;
static uint16_t          g_host_config_seq         = 1u;
static s2cp_lobby_role_t g_lobby_role              = S2CP_LOBBY_ROLE_NONE;
static bool              g_lobby_is_host           = false;
static uint64_t          g_last_lobby_poll_ms      = 0ULL;
static uint64_t          g_last_lobby_req_ms       = 0ULL;
static uint64_t          g_last_pushed_lobby_id    = 0ULL;
static uint16_t          g_last_pushed_seq         = 0u;
static uint32_t          g_last_pushed_cfg_hash    = 0u;
static uint64_t          g_last_pushed_peers_sig   = 0ULL;
static uint64_t          g_client_cfg_req_last_ms  = 0ULL;
static uint32_t          g_client_cfg_req_retries  = 0u;

/* Client-side anti-replay & peer capabilities */
static uint32_t      g_client_last_event_seq    = 0u;
static uint64_t      g_client_replay_bitmap64   = 0ULL;
static uint8_t       g_remote_host_caps         = 0u;
static uint64_t      g_last_resync_req_ms       = 0ULL;

/* Host-side 16-entry recent EventTrigger ring for gap replay */
#define S2CP_EVENT_RING_CAP 16u
static s2cp_event_trigger_t g_host_event_ring[S2CP_EVENT_RING_CAP];
static size_t               g_host_event_ring_count = 0u;

/* R1: Per-peer EVENT_REPLAY exponential backoff & EntityAsk warning rate limit */
#define S2CP_REPLAY_BACKOFF_CAP 16u
typedef struct s2cp_peer_replay_backoff {
    bool                  used;
    int32_t               peer_id;
    s2cp_replay_backoff_t st;
} s2cp_peer_replay_backoff_t;
static s2cp_peer_replay_backoff_t g_host_replay_backoff[S2CP_REPLAY_BACKOFF_CAP];

static uint32_t g_entity_ask_warn_seen       = 0u;
static uint32_t g_entity_ask_warn_suppressed = 0u;
static uint64_t g_entity_ask_warn_win_ms     = 0ULL;

/* R3: Client 500ms local pickup debounce table (never locks failed pickups permanently) */
#define S2CP_PICKUP_DEBOUNCE_CAP 64u
#define S2CP_PICKUP_DEBOUNCE_MS  500ULL
typedef struct s2cp_pickup_debounce {
    int32_t  pickup_eid;
    uint64_t last_try_ms;
} s2cp_pickup_debounce_t;
static s2cp_pickup_debounce_t g_cli_pickup_debounce[S2CP_PICKUP_DEBOUNCE_CAP];

/* Defer epoch incremented on CampaignEnd/shutdown so unlocked replays never requeue stale items */
static uint32_t g_defer_epoch = 0u;
static bool     g_in_non_joined_retry = false;

/* Connect/relay true start timestamps for Fetch() timeout adjustment (no const writes) */
#define S2CP_CONN_TIMING_CAP 8u
typedef struct s2cp_conn_timing {
    uintptr_t connector_ptr;
    float     true_connect_start;
    float     true_relay_start;
    bool      used;
} s2cp_conn_timing_t;
static s2cp_conn_timing_t g_conn_timing[S2CP_CONN_TIMING_CAP];

/* Reliable resend native timing table (256 slots) */
#define S2CP_REL_TIMING_CAP 1024u
#define S2CP_REL_BATCH_CAP  256u
typedef struct s2cp_rel_timing {
    uintptr_t msg_ptr;
    uint32_t  seq;
    float     true_first_send;
    float     true_last_send;
    uint64_t  last_seen_ms;
    bool      used;
} s2cp_rel_timing_t;
static s2cp_rel_timing_t g_rel_timing[S2CP_REL_TIMING_CAP];

/* Cached IL2CPP classes, methods, and field offsets */
static Il2CppClass *g_cls_steam_p2p        = NULL;
static Il2CppClass *g_cls_steam_srv_p2p    = NULL;
static Il2CppClass *g_cls_direct_p2p       = NULL;
static Il2CppClass *g_cls_direct_srv_p2p   = NULL;
static Il2CppClass *g_cls_net_client       = NULL;
static Il2CppClass *g_cls_net_server       = NULL;
static Il2CppClass *g_cls_srv_session      = NULL;
static Il2CppClass *g_cls_ffg_reader       = NULL;
static Il2CppClass *g_cls_ffg_writer       = NULL;
static Il2CppClass *g_cls_ds_reader        = NULL;
static Il2CppClass *g_cls_ds_writer        = NULL;
static Il2CppClass *g_cls_s2_net_mgr       = NULL;
static Il2CppClass *g_cls_pickup_ser       = NULL;
static Il2CppClass *g_cls_actions_ser_cli  = NULL;
static Il2CppClass *g_cls_iactions_ser     = NULL;
static Il2CppClass *g_cls_shops_ser        = NULL;
static Il2CppClass *g_cls_lobby_mgr        = NULL;
static Il2CppClass *g_cls_s2_steam_mgr     = NULL;
static Il2CppClass *g_cls_loading_mgr      = NULL;
static Il2CppClass *g_cls_fw_env           = NULL;
static Il2CppClass *g_cls_campaign         = NULL;
static Il2CppClass *g_cls_time             = NULL;
static Il2CppClass *g_cls_pending_rel_msg     = NULL;
static Il2CppClass *g_cls_rel_conn_state      = NULL;
static Il2CppClass *g_cls_part_guid           = NULL;
static Il2CppClass *g_cls_player_verify_resp  = NULL;
static Il2CppClass *g_cls_camp_started        = NULL;
static Il2CppClass *g_cls_task_bool           = NULL;
static Il2CppClass *g_cls_list_guid           = NULL;
static Il2CppClass *g_cls_list_part_guid      = NULL;
static Il2CppClass *g_cls_string              = NULL;
static Il2CppClass *g_cls_pickup_host         = NULL;
static Il2CppClass *g_cls_entity_host         = NULL;
static Il2CppClass *g_cls_def_pickup          = NULL;
static Il2CppClass *g_cls_wep_pickup          = NULL;
static Il2CppClass *g_cls_interaction_mgr     = NULL;
static Il2CppClass *g_cls_def_pickup_model    = NULL;
static Il2CppClass *g_cls_pickup_rec_model    = NULL;
static Il2CppClass *g_cls_def_pickup_cre      = NULL;
static Il2CppClass *g_cls_wep_pickup_cre      = NULL;
static Il2CppClass *g_cls_game_entity         = NULL;
static Il2CppClass *g_cls_unity_obj           = NULL;
static Il2CppClass *g_cls_game_object         = NULL;
static Il2CppClass *g_cls_component           = NULL;
static Il2CppClass *g_cls_transform           = NULL;
static Il2CppClass *g_cls_unity_debug         = NULL;

typedef Il2CppClass *(*fn_il2cpp_class_get_nested_types_t)(Il2CppClass *klass, void **iter);
typedef const Il2CppType *(*fn_il2cpp_method_get_return_type_t)(const MethodInfo *method);
typedef Il2CppClass *(*fn_il2cpp_class_from_type_t)(const Il2CppType *type);
typedef const Il2CppType *(*fn_il2cpp_field_get_type_t)(FieldInfo *field);

static fn_il2cpp_class_get_nested_types_t   pfn_class_get_nested_types = NULL;
static fn_il2cpp_method_get_return_type_t pfn_method_get_return_type = NULL;
static fn_il2cpp_class_from_type_t        pfn_class_from_type        = NULL;
static fn_il2cpp_field_get_type_t         pfn_field_get_type         = NULL;

static FieldInfo   *g_fld_fw_platform_mgr  = NULL;
static FieldInfo   *g_fld_fw_lobby_mgr     = NULL;
static FieldInfo   *g_fld_loading_instance = NULL;

/* Instance field offsets (never const/literal fields!) */
static int32_t g_off_steam_retry_count     = -1;
static int32_t g_off_steam_next_retry      = -1;
static int32_t g_off_steam_retry_pending   = -1;
static int32_t g_off_steam_waiting_relay   = -1;
static int32_t g_off_steam_relay_start     = -1;
static int32_t g_off_steam_conn_start      = -1;
static int32_t g_off_steam_last_msg_time   = -1;
static int32_t g_off_steam_warn_shown      = -1;
static int32_t g_off_steam_conn_state      = -1;
static int32_t g_off_steam_remote_id       = -1;
static int32_t g_off_steam_pending_rel     = -1;

static int32_t g_off_srv_connections       = -1;
static int32_t g_off_srv_conn_steam_ids    = -1;
static int32_t g_off_srv_handle_to_id      = -1;
static int32_t g_off_srv_reliable_states   = -1;
static int32_t g_off_srv_waiting_relay     = -1;
static int32_t g_off_srv_relay_start       = -1;

static int32_t g_off_direct_last_msg_time  = -1;
static int32_t g_off_direct_warn_shown     = -1;
static int32_t g_off_direct_conn_state     = -1;

static int32_t g_off_relmsg_seq            = -1;
static int32_t g_off_relmsg_first_t        = -1;
static int32_t g_off_relmsg_last_t         = -1;
static int32_t g_off_relstate_pending      = -1;

static int32_t g_off_netcli_client         = -1;
static int32_t g_off_netsrv_conn           = -1;
static int32_t g_off_netsrv_players        = -1;
static int32_t g_off_netsrv_started        = -1;
static int32_t g_off_netsrv_session_guid   = -1;

static int32_t g_off_part_guid             = -1;
static int32_t g_off_pvr_timestamp         = -1;
static int32_t g_off_pvr_verified          = -1;
static int32_t g_off_pvr_gameplay_guid     = -1;
static int32_t g_off_pvr_entity_id         = -1;

static int32_t g_off_cs_loaded             = -1;
static int32_t g_off_cs_seed               = -1;
static int32_t g_off_cs_player_eid         = -1;
static int32_t g_off_cs_host_guid          = -1;
static int32_t g_off_cs_backend_guids      = -1;
static int32_t g_off_cs_gameplay_guids     = -1;

static int32_t g_off_sess_backend_guid     = -1;
static int32_t g_off_sess_gameplay_guid    = -1;
static int32_t g_off_sess_conn_id          = -1;
static int32_t g_off_sess_gamemode_state   = -1;
static int32_t g_off_sess_verified         = -1;
static int32_t g_off_sess_graceful         = -1;
static int32_t g_off_sess_wrong_msgs       = -1;
static int32_t g_off_sess_acked_created    = -1;
static int32_t g_off_sess_acked_removed    = -1;
static int32_t g_off_sess_acked_wep        = -1;
static int32_t g_off_sess_acked_act_create = -1;
static int32_t g_off_sess_acked_act_rem    = -1;

static int32_t g_off_reader_ds             = -1;
static int32_t g_off_reader_raw            = -1;
static int32_t g_off_reader_count          = -1;
static int32_t g_off_ds_reader_buf         = -1;
static int32_t g_off_ds_reader_len         = -1;
static int32_t g_off_writer_ds             = -1;

static int32_t g_off_s2net_gamemanager     = -1;
static int32_t g_off_shops_recv_ids        = -1;
static int32_t g_off_lobby_mgr_lobby       = -1;
static int32_t g_off_lobby_mgr_state       = -1;
static int32_t g_off_steam_mgr_lobby       = -1;

static int32_t g_off_list_items            = -1;
static int32_t g_off_list_size             = -1;
static int32_t g_off_dict_entries          = -1;
static int32_t g_off_dict_count            = -1;

/* R2: MinimapManager & UnityEngine.Object offsets */
static int32_t g_off_unity_cached_ptr      = -1;
static int32_t g_off_minimap_parent        = -1;
static int32_t g_off_minimap_cam_target    = -1;

/* R3: Pickup & Entity offsets */
static int32_t g_off_pickup_host_picked    = -1;
static int32_t g_off_pickup_host_recycled  = -1;
static int32_t g_off_pickup_host_sent_alt  = -1;
static int32_t g_off_pickup_host_active    = -1;
static int32_t g_off_pickup_cli_sent       = -1;
static int32_t g_off_pickup_cli_active     = -1;
static int32_t g_off_def_model_eid         = -1;
static int32_t g_off_rec_model_eid         = -1;
static int32_t g_off_def_cre_eid           = -1;
static int32_t g_off_wep_cre_eid           = -1;
static int32_t g_off_entity_id             = -1;
static int32_t g_off_entity_is_local       = -1;
static int32_t g_off_def_self_destruct     = -1;
static int32_t g_off_def_destruct_timer    = -1;
static int32_t g_off_def_is_setup          = -1;
static int32_t g_off_def_source            = -1;
static int32_t g_off_def_interacted_ids    = -1;
static int32_t g_off_wep_is_setup          = -1;
static int32_t g_off_wep_source            = -1;

static const MethodInfo *g_mi_time_unscaled         = NULL;
static const MethodInfo *g_mi_steam_get_writer      = NULL;
static const MethodInfo *g_mi_steam_ret_writer      = NULL;
static const MethodInfo *g_mi_steam_send_msg        = NULL;
static const MethodInfo *g_mi_steam_start_attempt   = NULL;
static const MethodInfo *g_mi_steam_clear_reliable  = NULL;
static const MethodInfo *g_mi_direct_get_writer     = NULL;
static const MethodInfo *g_mi_direct_ret_writer     = NULL;
static const MethodInfo *g_mi_direct_send_msg       = NULL;
static const MethodInfo *g_mi_direct_create_conn    = NULL;
static const MethodInfo *g_mi_srv_get_writer        = NULL;
static const MethodInfo *g_mi_srv_ret_writer        = NULL;
static const MethodInfo *g_mi_srv_send_msg          = NULL;
static const MethodInfo *g_mi_direct_srv_send_msg   = NULL;
static const MethodInfo *g_mi_ds_write_bytes        = NULL;
static const MethodInfo *g_mi_ds_write_byte         = NULL;
static const MethodInfo *g_mi_lobby_clear_mismatch  = NULL;
static const MethodInfo *g_mi_lobby_join_other      = NULL;
static const MethodInfo *g_mi_lobby_leave_ffg       = NULL;
static const MethodInfo *g_mi_lobby_my_part         = NULL;
static const MethodInfo *g_mi_lobby_parts           = NULL;
static const MethodInfo *g_mi_lobby_open_sp         = NULL;
static const MethodInfo *g_mi_steam_mgr_update      = NULL;
static const MethodInfo *g_mi_loading_disable       = NULL;
static const MethodInfo *g_mi_fw_get_campaign       = NULL;
static const MethodInfo *g_mi_campaign_end_2        = NULL;
static const MethodInfo *g_mi_part_guid_ctor0       = NULL;
static const MethodInfo *g_mi_part_guid_ctor1       = NULL;
static const MethodInfo *g_mi_pvr_ctor0             = NULL;
static const MethodInfo *g_mi_task_bool_ctor        = NULL;
static const MethodInfo *g_mi_camp_started_ctor     = NULL;
static const MethodInfo *g_mi_camp_started_ser      = NULL;
static const MethodInfo *g_mi_netsrv_get_writer     = NULL;
static const MethodInfo *g_mi_netsrv_ret_writer     = NULL;
static const MethodInfo *g_mi_list_guid_ctor        = NULL;
static const MethodInfo *g_mi_list_guid_add         = NULL;
static const MethodInfo *g_mi_list_pguid_ctor       = NULL;
static const MethodInfo *g_mi_list_pguid_add        = NULL;

static const MethodInfo *g_mi_pickup_def            = NULL;
static const MethodInfo *g_mi_pickup_wep            = NULL;
static const MethodInfo *g_mi_act_trig              = NULL;
static const MethodInfo *g_mi_act_create            = NULL;
static const MethodInfo *g_mi_shop_init             = NULL;
static const MethodInfo *g_mi_campaign_end          = NULL;
static const MethodInfo *g_mi_dict_contains_key     = NULL;
static const MethodInfo *g_mi_go_get_transform      = NULL;
static const MethodInfo *g_mi_comp_get_transform    = NULL;
static const MethodInfo *g_mi_tr_get_position       = NULL;
static const MethodInfo *g_mi_tr_get_local_scale    = NULL;
static const MethodInfo *g_mi_tr_set_local_pos      = NULL;
static const MethodInfo *g_mi_tr_set_local_rot      = NULL;

/* Defer-replay auxiliary state for GCHandles */
typedef struct s2cp_defer_aux {
    uintptr_t gc_obj_handle;   /* manager / this handle */
    uintptr_t gc_arg1_handle;  /* model handle */
    uintptr_t gc_arg2_handle;  /* sender handle */
    int32_t   int_arg;         /* popupSelectionID */
    bool      used;
} s2cp_defer_aux_t;

static s2cp_defer_aux_t g_defer_aux[S2CP_DEFER_AUX_CAP];

static uintptr_t safe_net_gchandle_new(Il2CppObject *obj) {
    if (!obj || !g_il2cpp.ready || !g_il2cpp.gchandle_new) {
        return 0u;
    }
    uintptr_t h = 0u;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        h = (uintptr_t)g_il2cpp.gchandle_new(obj, false);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "VEH caught fault in net_hooks gchandle_new (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        h = 0u;
    }
    return h;
}

static Il2CppObject *safe_net_gchandle_get_target(uintptr_t h) {
    if (h == 0u || !g_il2cpp.ready || !g_il2cpp.gchandle_get_target) {
        return NULL;
    }
    if (!s2cp_is_readable_ptr((const void *)h, sizeof(void *))) {
        return NULL;
    }
    Il2CppObject *obj = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        obj = g_il2cpp.gchandle_get_target(h);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "VEH caught fault in net_hooks gchandle_get_target (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        obj = NULL;
    }
    return obj;
}

static void safe_net_gchandle_free(uintptr_t h) {
    if (h == 0u || !g_il2cpp.ready || !g_il2cpp.gchandle_free) {
        return;
    }
    if (!s2cp_is_readable_ptr((const void *)h, sizeof(void *))) {
        return;
    }
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        g_il2cpp.gchandle_free(h);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "VEH caught fault in net_hooks gchandle_free (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
    }
}

static uint32_t alloc_defer_aux(Il2CppObject *obj,
                                Il2CppObject *arg1,
                                Il2CppObject *arg2,
                                int32_t int_arg) {
    if (!g_il2cpp.gchandle_new) {
        return 0u;
    }
    for (uint32_t i = 1u; i < S2CP_DEFER_AUX_CAP; ++i) {
        if (!g_defer_aux[i].used) {
            g_defer_aux[i].used           = true;
            g_defer_aux[i].gc_obj_handle  = safe_net_gchandle_new(obj);
            g_defer_aux[i].gc_arg1_handle = safe_net_gchandle_new(arg1);
            g_defer_aux[i].gc_arg2_handle = safe_net_gchandle_new(arg2);
            g_defer_aux[i].int_arg        = int_arg;
            return i;
        }
    }
    return 0u;
}

static void free_defer_aux_handles(s2cp_defer_aux_t *aux) {
    if (!aux) return;
    if (g_il2cpp.gchandle_free) {
        if (aux->gc_obj_handle)  safe_net_gchandle_free(aux->gc_obj_handle);
        if (aux->gc_arg1_handle) safe_net_gchandle_free(aux->gc_arg1_handle);
        if (aux->gc_arg2_handle) safe_net_gchandle_free(aux->gc_arg2_handle);
    }
    memset(aux, 0, sizeof(*aux));
}

static uint32_t alloc_defer_aux_copy(const s2cp_defer_aux_t *src) {
    if (!src || !src->used) return 0u;
    for (uint32_t i = 1u; i < S2CP_DEFER_AUX_CAP; ++i) {
        if (!g_defer_aux[i].used) {
            g_defer_aux[i] = *src;
            g_defer_aux[i].used = true;
            return i;
        }
    }
    return 0u;
}

static void free_defer_aux(uint32_t idx) {
    if (idx == 0u || idx >= S2CP_DEFER_AUX_CAP || !g_defer_aux[idx].used) {
        return;
    }
    free_defer_aux_handles(&g_defer_aux[idx]);
}

static void on_defer_expire_cb(const s2cp_defer_entry_t *entry, void *user_ctx) {
    (void)user_ctx;
    if (entry && entry->aux_data != 0u) {
        free_defer_aux(entry->aux_data);
    }
}

/* ---------------- Hook Descriptors & Trampoline Pointers ---------------- */

typedef void (*fn_ctor_t)(Il2CppObject *self, const MethodInfo *mi);
typedef void (*fn_void0_t)(Il2CppObject *self, const MethodInfo *mi);
typedef uint8_t (*fn_bool0_t)(Il2CppObject *self, const MethodInfo *mi);
typedef void *(*fn_sret_void0_t)(void *sret, Il2CppObject *self, const MethodInfo *mi);
typedef void *(*fn_sret_obj1_t)(void *sret, Il2CppObject *self, Il2CppObject *a1, const MethodInfo *mi);
typedef void *(*fn_sret_obj2_t)(void *sret, Il2CppObject *self, Il2CppObject *a1, Il2CppObject *a2, const MethodInfo *mi);
typedef void *(*fn_sret_bool2_t)(void *sret, Il2CppObject *self, uint8_t b1, uint8_t b2, const MethodInfo *mi);
typedef void *(*fn_sret_loading3_t)(void *sret, Il2CppObject *self, Il2CppObject *ls, uint8_t skip, int32_t reason, const MethodInfo *mi);
typedef void (*fn_static_void1_t)(Il2CppObject *arg, const MethodInfo *mi);
typedef void (*fn_void_i32_t)(Il2CppObject *self, int32_t arg, const MethodInfo *mi);
typedef void (*fn_void_obj_t)(Il2CppObject *self, Il2CppObject *arg, const MethodInfo *mi);
typedef void (*fn_void_obj2_t)(Il2CppObject *self, Il2CppObject *a1, Il2CppObject *a2, const MethodInfo *mi);
typedef void (*fn_void_i32_obj_t)(Il2CppObject *self, int32_t a1, Il2CppObject *a2, const MethodInfo *mi);
typedef void (*fn_void_f32_t)(Il2CppObject *self, float arg, const MethodInfo *mi);
typedef void (*fn_void_u8_t)(Il2CppObject *self, uint8_t arg, const MethodInfo *mi);
typedef void (*fn_void_obj_u8_t)(Il2CppObject *self, Il2CppObject *a1, uint8_t a2, const MethodInfo *mi);
typedef uint8_t (*fn_lobby_open_sp_t)(Il2CppObject *self, Il2CppObject *in_campaign, uint8_t in_hot_start, const MethodInfo *mi);
typedef struct s2cp_quat {
    float x;
    float y;
    float z;
    float w;
} s2cp_quat_t;
typedef void (*fn_msg_recv_t)(Il2CppObject *self, int32_t conn_id, Il2CppObject *reader, const MethodInfo *mi);
typedef void (*fn_net_send_t)(Il2CppObject *self, Il2CppObject *writer, int32_t pipeline, Il2CppObject *player, int32_t send_type, const MethodInfo *mi);
typedef Il2CppObject *(*fn_obj0_t)(Il2CppObject *self, const MethodInfo *mi);
typedef uint8_t (*fn_bool_obj2_t)(Il2CppObject *self, Il2CppObject *a1, Il2CppObject *a2, const MethodInfo *mi);
typedef void (*fn_dispatch_payload_t)(Il2CppObject *self, Il2CppObject *src, int32_t off, int32_t len, const MethodInfo *mi);
typedef Il2CppObject *(*fn_verify_p2p_t)(Il2CppObject *self, const uint8_t *player_guid_16b, const MethodInfo *mi);
typedef float (*fn_time_unscaled_t)(const MethodInfo *mi);

static s2cp_hook_t g_hk_steam_ctor;
static s2cp_hook_t g_hk_steam_warn;
static s2cp_hook_t g_hk_steam_connect;
static s2cp_hook_t g_hk_steam_start_attempt;
static s2cp_hook_t g_hk_steam_dispatch;
static s2cp_hook_t g_hk_steam_sched_retry;
static s2cp_hook_t g_hk_steam_fetch;
static s2cp_hook_t g_hk_steam_resends;
static s2cp_hook_t g_hk_steam_disable;
static s2cp_hook_t g_hk_steam_destroy;
static s2cp_hook_t g_hk_steam_disc_all;

static s2cp_hook_t g_hk_srv_ctor;
static s2cp_hook_t g_hk_srv_fetch;
static s2cp_hook_t g_hk_srv_resends;
static s2cp_hook_t g_hk_srv_disc_player;
static s2cp_hook_t g_hk_srv_disable;
static s2cp_hook_t g_hk_srv_destroy;
static s2cp_hook_t g_hk_srv_disc_all;

static s2cp_hook_t g_hk_direct_ctor;
static s2cp_hook_t g_hk_direct_warn;
static s2cp_hook_t g_hk_direct_connect;
static s2cp_hook_t g_hk_direct_disable;
static s2cp_hook_t g_hk_direct_disc_all;
static s2cp_hook_t g_hk_direct_srv_disc_player;
static s2cp_hook_t g_hk_direct_srv_disable;
static s2cp_hook_t g_hk_direct_srv_disc_all;

static s2cp_hook_t g_hk_force_disc;
static s2cp_hook_t g_hk_cannot_verify;

static s2cp_hook_t g_hk_cli_init;
static s2cp_hook_t g_hk_cli_destroy;
static s2cp_hook_t g_hk_cli_connected;
static s2cp_hook_t g_hk_cli_disconn;
static s2cp_hook_t g_hk_cli_recv;
static s2cp_hook_t g_hk_cli_update;

static s2cp_hook_t g_hk_srv_init;
static s2cp_hook_t g_hk_srv_cli_conn;
static s2cp_hook_t g_hk_srv_cli_disconn;
static s2cp_hook_t g_hk_srv_mgr_disc_player;
static s2cp_hook_t g_hk_srv_recv;
static s2cp_hook_t g_hk_srv_fallback;
static s2cp_hook_t g_hk_srv_update;
static s2cp_hook_t g_hk_srv_stop_cleanup;
static s2cp_hook_t g_hk_srv_camp_ended;
static s2cp_hook_t g_hk_srv_app_quit;

static s2cp_hook_t g_hk_sess_recv;
static s2cp_hook_t g_hk_sess_verify;

static s2cp_hook_t g_hk_pickup_def;
static s2cp_hook_t g_hk_pickup_wep;
static s2cp_hook_t g_hk_pickup_upd;
static s2cp_hook_t g_hk_act_trig;
static s2cp_hook_t g_hk_act_create;
static s2cp_hook_t g_hk_act_upd;
static s2cp_hook_t g_hk_shop_init;
static s2cp_hook_t g_hk_shop_upd;
static s2cp_hook_t g_hk_campaign_end;
static s2cp_hook_t g_hk_s2net_graceful_disc;
static s2cp_hook_t g_hk_minimap_rot;
static s2cp_hook_t g_hk_minimap_show;
static s2cp_hook_t g_hk_minimap_upd;
static s2cp_hook_t g_hk_entity_host_recv;
static s2cp_hook_t g_hk_debug_log_warn;
static s2cp_hook_t g_hk_pickup_on_wep_created;
static s2cp_hook_t g_hk_pickup_cli_cleanup;
static s2cp_hook_t g_hk_pickup_host_recv;
static s2cp_hook_t g_hk_pickup_host_cleanup;
static s2cp_hook_t g_hk_def_pickup_upd;
static s2cp_hook_t g_hk_def_pickup_pickup;
static s2cp_hook_t g_hk_wep_pickup_pickup;
static s2cp_hook_t g_hk_interaction_remove;

static s2cp_hook_t g_hk_lobby_mismatch;
static s2cp_hook_t g_hk_lobby_joined;
static s2cp_hook_t g_hk_lobby_updated;
static s2cp_hook_t g_hk_lobby_created;
static s2cp_hook_t g_hk_lobby_join_other;
static s2cp_hook_t g_hk_lobby_non_joined;
static s2cp_hook_t g_hk_lobby_leave_ffg;
static s2cp_hook_t g_hk_lobby_leave;
static s2cp_hook_t g_hk_lobby_leave_mp;
static s2cp_hook_t g_hk_lobby_removed;
static s2cp_hook_t g_hk_lobby_open_sp;
static s2cp_hook_t g_hk_steam_mgr_update;

static s2cp_hook_t g_hk_loading_show3;
static s2cp_hook_t g_hk_loading_disable;

static s2cp_hook_t g_hk_diff_rem_nondrop;
static s2cp_hook_t g_hk_diff_rem_excl;

static fn_ctor_t             orig_steam_ctor            = NULL;
static fn_void0_t            orig_steam_warn            = NULL;
static fn_void_obj_t         orig_steam_connect         = NULL;
static fn_void0_t            orig_steam_start_attempt   = NULL;
static fn_dispatch_payload_t orig_steam_dispatch        = NULL;
static fn_bool0_t            orig_steam_sched_retry     = NULL;
static fn_void0_t            orig_steam_fetch           = NULL;
static fn_void0_t            orig_steam_resends         = NULL;
static fn_void0_t            orig_steam_disable         = NULL;
static fn_void0_t            orig_steam_destroy         = NULL;
static fn_void0_t            orig_steam_disc_all        = NULL;

static fn_ctor_t             orig_srv_ctor              = NULL;
static fn_void0_t            orig_srv_fetch             = NULL;
static fn_void0_t            orig_srv_resends           = NULL;
static fn_void_i32_t         orig_srv_disc_player       = NULL;
static fn_void0_t            orig_srv_disable           = NULL;
static fn_void0_t            orig_srv_destroy           = NULL;
static fn_void0_t            orig_srv_disc_all          = NULL;

static fn_ctor_t             orig_direct_ctor           = NULL;
static fn_void0_t            orig_direct_warn           = NULL;
static fn_void_obj_t         orig_direct_connect        = NULL;
static fn_void0_t            orig_direct_disable        = NULL;
static fn_void0_t            orig_direct_disc_all       = NULL;
static fn_void_i32_t         orig_direct_srv_disc_player = NULL;
static fn_void0_t            orig_direct_srv_disable    = NULL;
static fn_void0_t            orig_direct_srv_disc_all   = NULL;

static fn_void_i32_t         orig_force_disc            = NULL;
static fn_obj0_t             orig_cannot_verify         = NULL;

static fn_void_obj_t         orig_cli_init              = NULL;
static fn_void0_t            orig_cli_destroy           = NULL;
static fn_void0_t            orig_cli_connected         = NULL;
static fn_void0_t            orig_cli_disconn           = NULL;
static fn_msg_recv_t         orig_cli_recv              = NULL;
static fn_void0_t            orig_cli_update            = NULL;

static fn_void_obj_t         orig_srv_init              = NULL;
static fn_void_i32_t         orig_srv_cli_conn          = NULL;
static fn_void_i32_t         orig_srv_cli_disconn       = NULL;
static fn_void_obj_t         orig_srv_mgr_disc_player   = NULL;
static fn_msg_recv_t         orig_srv_recv              = NULL;
static fn_sret_void0_t       orig_srv_fallback          = NULL;
static fn_void0_t            orig_srv_update            = NULL;
static fn_void0_t            orig_srv_stop_cleanup      = NULL;
static fn_void_i32_t         orig_srv_camp_ended        = NULL;
static fn_void0_t            orig_srv_app_quit          = NULL;

static fn_void_obj_t         orig_sess_recv             = NULL;
static fn_verify_p2p_t       orig_sess_verify           = NULL;

static fn_void_obj_t         orig_pickup_def            = NULL;
static fn_void_obj_t         orig_pickup_wep            = NULL;
static fn_void0_t            orig_pickup_upd            = NULL;
static fn_void_obj2_t        orig_act_trig              = NULL;
static fn_void_obj2_t        orig_act_create            = NULL;
static fn_void0_t            orig_act_upd               = NULL;
static fn_void_i32_t         orig_shop_init             = NULL;
static fn_void0_t            orig_shop_upd              = NULL;
static fn_void0_t            orig_campaign_end          = NULL;
static fn_void0_t            orig_s2net_graceful_disc   = NULL;
static fn_void_f32_t         orig_minimap_rot           = NULL;
static fn_void_u8_t          orig_minimap_show          = NULL;
static fn_void0_t            orig_minimap_upd           = NULL;
static fn_void_obj2_t        orig_entity_host_recv      = NULL;
static fn_static_void1_t     orig_debug_log_warn        = NULL;
static fn_void_obj_t         orig_pickup_on_wep_created = NULL;
static fn_void0_t            orig_pickup_cli_cleanup    = NULL;
static fn_void_obj2_t        orig_pickup_host_recv      = NULL;
static fn_void0_t            orig_pickup_host_cleanup   = NULL;
static fn_void0_t            orig_def_pickup_upd        = NULL;
static fn_void_obj_u8_t      orig_def_pickup_pickup     = NULL;
static fn_void_obj_u8_t      orig_wep_pickup_pickup     = NULL;
static fn_void_obj_t         orig_interaction_remove    = NULL;

static fn_void_obj_t         orig_lobby_mismatch        = NULL;
static fn_void_obj_t         orig_lobby_joined          = NULL;
static fn_void_obj_t         orig_lobby_updated         = NULL;
static fn_bool_obj2_t        orig_lobby_created         = NULL;
static fn_sret_obj2_t        orig_lobby_join_other      = NULL;
static fn_void_i32_obj_t     orig_lobby_non_joined      = NULL;
static fn_sret_obj1_t        orig_lobby_leave_ffg       = NULL;
static fn_sret_bool2_t       orig_lobby_leave           = NULL;
static fn_sret_void0_t       orig_lobby_leave_mp        = NULL;
static fn_void_i32_t         orig_lobby_removed         = NULL;
static fn_lobby_open_sp_t    orig_lobby_open_sp         = NULL;
static fn_void0_t            orig_steam_mgr_update      = NULL;

static fn_sret_loading3_t    orig_loading_show3         = NULL;
static fn_sret_void0_t       orig_loading_disable       = NULL;

static fn_static_void1_t     orig_diff_rem_nondrop      = NULL;
static fn_static_void1_t     orig_diff_rem_excl         = NULL;

static fn_net_send_t         raw_cli_send               = NULL;
static fn_net_send_t         raw_srv_send               = NULL;
static fn_time_unscaled_t    raw_time_unscaled          = NULL;
static const MethodInfo     *g_mi_cli_send              = NULL;
static const MethodInfo     *g_mi_srv_send              = NULL;

/* ---------------- Safe Field & Utility Helpers ---------------- */

static uint64_t rotate_session_nonce(void) {
    uint64_t cnt = (uint64_t)InterlockedIncrement(&g_session_counter);
    uint64_t z = s2cp_now_ms() ^ ((uint64_t)GetCurrentProcessId() << 32) ^ (cnt * 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z = z ^ (z >> 31);
    if (z == 0ULL) z = 0x5332435000000001ULL;
    g_session_nonce = z;
    return z;
}

static float get_unscaled_time_safe(void) {
    if (raw_time_unscaled && g_mi_time_unscaled) {
        volatile float result = 0.0f;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            result = raw_time_unscaled(g_mi_time_unscaled);
            S2CP_VEH_END(&guard);
            if (isfinite(result)) {
                return result;
            }
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    return (float)((double)(s2cp_now_ms() % 86400000ULL) / 1000.0);
}

static bool read_f32_field(Il2CppObject *obj, int32_t off, float *out) {
    if (!obj || off < 0) return false;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(float))) return false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        float v = *(const float *)p;
        S2CP_VEH_END(&guard);
        *out = v;
        return true;
    }
    S2CP_VEH_END(&guard);
    return false;
}

static void write_f32_field(Il2CppObject *obj, int32_t off, float val) {
    if (!obj || off < 0) return;
    uint8_t *p = (uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(float))) return;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        *(float *)p = val;
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
}

static bool read_i32_field(Il2CppObject *obj, int32_t off, int32_t *out) {
    if (!obj || off < 0) return false;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(int32_t))) return false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        int32_t v = *(const int32_t *)p;
        S2CP_VEH_END(&guard);
        *out = v;
        return true;
    }
    S2CP_VEH_END(&guard);
    return false;
}

static void write_i32_field(Il2CppObject *obj, int32_t off, int32_t val) {
    if (!obj || off < 0) return;
    uint8_t *p = (uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(int32_t))) return;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        *(int32_t *)p = val;
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
}

static bool read_u64_field(Il2CppObject *obj, int32_t off, uint64_t *out) {
    if (!obj || off < 0) return false;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(uint64_t))) return false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        uint64_t v = *(const uint64_t *)p;
        S2CP_VEH_END(&guard);
        *out = v;
        return true;
    }
    S2CP_VEH_END(&guard);
    return false;
}

static bool read_bool_field(Il2CppObject *obj, int32_t off, bool *out) {
    if (!obj || off < 0) return false;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(uint8_t))) return false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        uint8_t v = *p;
        S2CP_VEH_END(&guard);
        *out = (v != 0u);
        return true;
    }
    S2CP_VEH_END(&guard);
    return false;
}

static void write_bool_field(Il2CppObject *obj, int32_t off, bool val) {
    if (!obj || off < 0) return;
    uint8_t *p = (uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(uint8_t))) return;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        *p = val ? 1u : 0u;
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
}

static Il2CppObject *read_obj_field(Il2CppObject *obj, int32_t off) {
    if (!obj || off < 0) return NULL;
    const uint8_t *p = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(void *))) return NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        Il2CppObject *v = *(Il2CppObject * const *)p;
        S2CP_VEH_END(&guard);
        return v;
    }
    S2CP_VEH_END(&guard);
    return NULL;
}

static void write_obj_field(Il2CppObject *obj, int32_t off, Il2CppObject *val) {
    if (!obj || off < 0) return;
    uint8_t *p = (uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(void *))) return;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        *(Il2CppObject **)p = val;
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
}

static uint64_t hash_guid_bytes(const uint8_t *guid16) {
    if (!guid16 || !s2cp_is_readable_ptr(guid16, 16u)) {
        return 0ULL;
    }
    uint8_t copy[16];
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        memcpy(copy, guid16, 16u);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        return 0ULL;
    }
    bool nonzero = false;
    for (size_t i = 0u; i < 16u; ++i) {
        if (copy[i] != 0u) {
            nonzero = true;
            break;
        }
    }
    if (!nonzero) return 0ULL;
    return s2cp_fnv1a_64(copy, 16u);
}

static uint64_t read_guid_hash_field(Il2CppObject *obj, int32_t off) {
    if (!obj || off < 0) return 0ULL;
    return hash_guid_bytes((const uint8_t *)obj + off);
}

static bool read_guid_bytes_field(Il2CppObject *obj, int32_t off, uint8_t out_guid16[16]) {
    if (!obj || off < 0 || !out_guid16) return false;
    const uint8_t *src = (const uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(src, 16u)) return false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        memcpy(out_guid16, src, 16u);
        S2CP_VEH_END(&guard);
        return true;
    }
    S2CP_VEH_END(&guard);
    return false;
}

static void write_guid_bytes_field(Il2CppObject *obj, int32_t off, const uint8_t *guid16) {
    if (!obj || off < 0 || !guid16) return;
    uint8_t *dst = (uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(dst, 16u) || !s2cp_is_readable_ptr(guid16, 16u)) return;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        memcpy(dst, guid16, 16u);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
}

static uint64_t read_participant_guid_hash(Il2CppObject *sess) {
    if (!sess || g_off_sess_gameplay_guid < 0 || g_off_part_guid < 0) return 0ULL;
    Il2CppObject *pg = read_obj_field(sess, g_off_sess_gameplay_guid);
    if (!pg || !s2cp_is_readable_ptr(pg, 32u)) return 0ULL;
    return read_guid_hash_field(pg, g_off_part_guid);
}

static bool read_participant_guid_bytes(Il2CppObject *sess, uint8_t out_guid16[16]) {
    if (!sess || g_off_sess_gameplay_guid < 0 || g_off_part_guid < 0) return false;
    Il2CppObject *pg = read_obj_field(sess, g_off_sess_gameplay_guid);
    if (!pg || !s2cp_is_readable_ptr(pg, 32u)) return false;
    return read_guid_bytes_field(pg, g_off_part_guid, out_guid16);
}

static Il2CppObject *create_participant_guid_obj(const uint8_t *opt_guid16) {
    if (!g_cls_part_guid || !g_il2cpp.object_new) return NULL;
    Il2CppObject *pg = g_il2cpp.object_new(g_cls_part_guid);
    if (!pg) return NULL;
    if (opt_guid16 && g_mi_part_guid_ctor1) {
        uint8_t copy[16];
        memcpy(copy, opt_guid16, 16u);
        void *args[1] = { copy };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_part_guid_ctor1, pg, args, &ok);
        if (ok) return pg;
    }
    if (g_mi_part_guid_ctor0) {
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_part_guid_ctor0, pg, NULL, &ok);
    } else if (g_il2cpp.runtime_object_init) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            g_il2cpp.runtime_object_init(pg);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    if (opt_guid16 && g_off_part_guid >= 0) {
        write_guid_bytes_field(pg, g_off_part_guid, opt_guid16);
    }
    return pg;
}

static Il2CppObject *create_completed_bool_task(bool result_val) {
    if (!g_cls_task_bool || !g_il2cpp.object_new || !g_mi_task_bool_ctor) {
        return NULL;
    }
    Il2CppObject *task_obj = g_il2cpp.object_new(g_cls_task_bool);
    if (!task_obj) return NULL;
    uint8_t val = result_val ? 1u : 0u;
    void *args[1] = { &val };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(g_mi_task_bool_ctor, task_obj, args, &ok);
    return ok ? task_obj : NULL;
}

static Il2CppClass *find_nested_class(Il2CppClass *parent, const char *nested_name) {
    if (!parent || !nested_name || !pfn_class_get_nested_types || !g_il2cpp.class_get_name) {
        return NULL;
    }
    void *iter = NULL;
    Il2CppClass *nt = NULL;
    while ((nt = pfn_class_get_nested_types(parent, &iter)) != NULL) {
        const char *nm = g_il2cpp.class_get_name(nt);
        if (nm && strcmp(nm, nested_name) == 0) {
            return nt;
        }
    }
    return NULL;
}

static const MethodInfo *find_method_hier(Il2CppClass *cls, const char *name, int argc) {
    Il2CppClass *cur = cls;
    for (int depth = 0; depth < 16 && cur; ++depth) {
        const MethodInfo *m = s2cp_il2cpp_find_method(cur, name, argc);
        if (m) return m;
        cur = g_il2cpp.class_get_parent ? g_il2cpp.class_get_parent(cur) : NULL;
    }
    return NULL;
}

static void format_guid_uuid_str(const uint8_t guid16[16], char *out, size_t cap) {
    if (!out || cap == 0u) return;
    uint32_t d1 = (uint32_t)guid16[0] |
                  ((uint32_t)guid16[1] << 8) |
                  ((uint32_t)guid16[2] << 16) |
                  ((uint32_t)guid16[3] << 24);
    uint16_t d2 = (uint16_t)((uint16_t)guid16[4] | ((uint16_t)guid16[5] << 8));
    uint16_t d3 = (uint16_t)((uint16_t)guid16[6] | ((uint16_t)guid16[7] << 8));
    snprintf(out, cap,
             "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             (unsigned)d1, (unsigned)d2, (unsigned)d3,
             (unsigned)guid16[8], (unsigned)guid16[9],
             (unsigned)guid16[10], (unsigned)guid16[11],
             (unsigned)guid16[12], (unsigned)guid16[13],
             (unsigned)guid16[14], (unsigned)guid16[15]);
    out[cap - 1u] = '\0';
}

static void il2cpp_string_to_utf8(Il2CppString *str, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!str || !g_il2cpp.string_chars || !g_il2cpp.string_length ||
        !s2cp_is_readable_ptr(str, 24u)) {
        return;
    }
    uint16_t wbuf[512];
    volatile int32_t copy_len = 0;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        int32_t len = g_il2cpp.string_length(str);
        const uint16_t *chars = g_il2cpp.string_chars(str);
        if (chars && len > 0) {
            int32_t ncpy = (len < 512) ? len : 512;
            if (s2cp_is_readable_ptr(chars, (size_t)ncpy * sizeof(uint16_t))) {
                memcpy(wbuf, chars, (size_t)ncpy * sizeof(uint16_t));
                copy_len = ncpy;
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        return;
    }
    if (copy_len <= 0) return;
    int n = WideCharToMultiByte(CP_UTF8, 0, (const WCHAR *)wbuf, (int)copy_len,
                                out, (int)(cap - 1u), NULL, NULL);
    if (n > 0 && (size_t)n < cap) {
        out[n] = '\0';
    } else {
        out[cap - 1u] = '\0';
    }
}

static bool is_n4_bypass_active(void) {
    if (g_n4_bypass_tls == TLS_OUT_OF_INDEXES) return false;
    return TlsGetValue(g_n4_bypass_tls) != NULL;
}

static bool invoke_n4_guarded(const MethodInfo *mi,
                              Il2CppObject *obj,
                              void **args,
                              bool *out_threw_managed) {
    if (out_threw_managed) *out_threw_managed = false;
    if (!mi || !g_il2cpp.runtime_invoke || g_n4_bypass_tls == TLS_OUT_OF_INDEXES) {
        return false;
    }

    void *prev_bypass = TlsGetValue(g_n4_bypass_tls);
    TlsSetValue(g_n4_bypass_tls, (LPVOID)(uintptr_t)1);

    Il2CppException *exc = NULL;
    bool veh_ok = false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        (void)g_il2cpp.runtime_invoke(mi, obj, args, &exc);
        S2CP_VEH_END(&guard);
        veh_ok = true;
    } else {
        S2CP_VEH_END(&guard);
        veh_ok = false;
    }

    TlsSetValue(g_n4_bypass_tls, prev_bypass);

    if (!veh_ok) {
        return false;
    }
    if (exc != NULL) {
        if (out_threw_managed) *out_threw_managed = true;
        char buf[256];
        buf[0] = '\0';
        if (g_il2cpp.format_exception) {
            g_il2cpp.format_exception(exc, buf, sizeof(buf));
        }
        s2cp_log(1, "N4 Caught managed exception: %s", buf[0] ? buf : "(Il2CppException)");
        return false;
    }
    return true;
}

static bool shop_creation_id_exists(Il2CppObject *shops_mgr, int32_t popup_id) {
    if (!shops_mgr || g_off_shops_recv_ids < 0) {
        return true;
    }
    Il2CppObject *dict = read_obj_field(shops_mgr, g_off_shops_recv_ids);
    if (!dict || !s2cp_is_readable_ptr(dict, 32u)) {
        return false;
    }
    if (!g_mi_dict_contains_key && g_il2cpp.object_get_class) {
        Il2CppClass *dcls = g_il2cpp.object_get_class(dict);
        if (dcls) {
            g_mi_dict_contains_key = s2cp_il2cpp_find_method(dcls, "ContainsKey", 1);
        }
    }
    if (!g_mi_dict_contains_key) {
        return true;
    }
    void *args[1] = { &popup_id };
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(g_mi_dict_contains_key, dict, args, &ok);
    if (ok && res && g_il2cpp.object_unbox) {
        uint8_t *b = (uint8_t *)g_il2cpp.object_unbox(res);
        return (b && *b != 0u);
    }
    return true;
}

static void ensure_list_offsets(Il2CppObject *list) {
    if (!list || (g_off_list_items >= 0 && g_off_list_size >= 0)) return;
    if (!g_il2cpp.object_get_class) return;
    Il2CppClass *cls = g_il2cpp.object_get_class(list);
    if (!cls) return;
    if (g_off_list_items < 0) g_off_list_items = s2cp_il2cpp_get_field_offset(cls, "_items");
    if (g_off_list_size < 0)  g_off_list_size  = s2cp_il2cpp_get_field_offset(cls, "_size");
}

static void ensure_dict_offsets(Il2CppObject *dict) {
    if (!dict || (g_off_dict_entries >= 0 && g_off_dict_count >= 0)) return;
    if (!g_il2cpp.object_get_class) return;
    Il2CppClass *cls = g_il2cpp.object_get_class(dict);
    if (!cls) return;
    if (g_off_dict_entries < 0) g_off_dict_entries = s2cp_il2cpp_get_field_offset(cls, "_entries");
    if (g_off_dict_count < 0)   g_off_dict_count   = s2cp_il2cpp_get_field_offset(cls, "_count");
}

static s2cp_replay_backoff_t *get_peer_replay_backoff_locked(int32_t peer_id) {
    int free_idx = -1;
    for (int i = 0; i < (int)S2CP_REPLAY_BACKOFF_CAP; ++i) {
        if (g_host_replay_backoff[i].used && g_host_replay_backoff[i].peer_id == peer_id) {
            return &g_host_replay_backoff[i].st;
        }
        if (!g_host_replay_backoff[i].used && free_idx < 0) {
            free_idx = i;
        }
    }
    int idx = (free_idx >= 0) ? free_idx : 0;
    g_host_replay_backoff[idx].used    = true;
    g_host_replay_backoff[idx].peer_id = peer_id;
    s2cp_replay_backoff_reset(&g_host_replay_backoff[idx].st);
    return &g_host_replay_backoff[idx].st;
}

static void clear_all_replay_backoffs_locked(void) {
    for (size_t i = 0u; i < S2CP_REPLAY_BACKOFF_CAP; ++i) {
        g_host_replay_backoff[i].used    = false;
        g_host_replay_backoff[i].peer_id = 0;
        s2cp_replay_backoff_reset(&g_host_replay_backoff[i].st);
    }
}

static bool dict_param0_is_int32(const MethodInfo *mi) {
    if (!mi || !g_il2cpp.method_get_param || !g_il2cpp.type_get_name) {
        return false;
    }
    const Il2CppType *pt = g_il2cpp.method_get_param(mi, 0u);
    if (!pt) return false;
    char *tname = g_il2cpp.type_get_name(pt);
    if (!tname) return false;
    bool is_i32 = (strcmp(tname, "System.Int32") == 0);
    if (g_il2cpp.free) g_il2cpp.free(tname);
    return is_i32;
}

/* Safe scan of Dictionary<TRefKey, int>._entries (x64 Entry layout: +0 hashCode, +4 next, +8 key*, +16 int value). */
static bool dict_find_by_int_value_scan(Il2CppObject *dict,
                                        int32_t target_val,
                                        Il2CppObject **out_key_obj) {
    if (out_key_obj) *out_key_obj = NULL;
    if (!dict || !s2cp_is_readable_ptr(dict, 32u)) return false;
    ensure_dict_offsets(dict);
    if (g_off_dict_entries < 0 || g_off_dict_count < 0) return false;

    Il2CppArray *entries_arr = (Il2CppArray *)read_obj_field(dict, g_off_dict_entries);
    int32_t dict_count = 0;
    if (!entries_arr || !read_i32_field(dict, g_off_dict_count, &dict_count) || dict_count <= 0) {
        return false;
    }
    uint32_t arr_len = 0u;
    uint8_t *raw = s2cp_il2cpp_get_array_data(entries_arr, &arr_len);
    if (!raw || arr_len == 0u || !g_il2cpp.array_get_byte_length) return false;
    uint32_t byte_len = g_il2cpp.array_get_byte_length(entries_arr);
    uint32_t stride = byte_len / arr_len;
    if (stride < 20u || stride > 64u) return false;

    size_t limit = (size_t)dict_count;
    if (limit > (size_t)arr_len) limit = (size_t)arr_len;
    volatile bool found = false;
    Il2CppObject *found_key = NULL;

    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        for (size_t i = 0u; i < limit; ++i) {
            const uint8_t *ent = raw + i * stride;
            int32_t hash_code = *(const int32_t *)(ent + 0);
            if (hash_code < 0) continue;
            int32_t val = *(const int32_t *)(ent + 16);
            if (val == target_val) {
                Il2CppObject *kobj = *(Il2CppObject * const *)(ent + 8);
                if (kobj && s2cp_is_readable_ptr(kobj, 16u)) {
                    found_key = kobj;
                }
                found = true;
                break;
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        found = false;
        found_key = NULL;
    }
    if (out_key_obj) *out_key_obj = found_key;
    return found;
}

static bool dict_contains_int_key(Il2CppObject *dict, int32_t key) {
    if (!dict || !s2cp_is_readable_ptr(dict, 24u) || !g_il2cpp.object_get_class) {
        return false;
    }
    Il2CppClass *dcls = g_il2cpp.object_get_class(dict);
    if (!dcls) return false;
    const MethodInfo *mi_ck = s2cp_il2cpp_find_method(dcls, "ContainsKey", 1);
    if (!mi_ck) return false;
    if (!dict_param0_is_int32(mi_ck)) {
        return dict_find_by_int_value_scan(dict, key, NULL);
    }
    void *args[1] = { &key };
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi_ck, dict, args, &ok);
    if (ok && res && g_il2cpp.object_unbox) {
        uint8_t *b = (uint8_t *)g_il2cpp.object_unbox(res);
        return (b && *b != 0u);
    }
    return false;
}

static Il2CppObject *dict_get_obj_by_int_key(Il2CppObject *dict, int32_t key) {
    if (!dict || !s2cp_is_readable_ptr(dict, 24u) || !g_il2cpp.object_get_class) {
        return NULL;
    }
    Il2CppClass *dcls = g_il2cpp.object_get_class(dict);
    if (!dcls) return NULL;
    const MethodInfo *mi_get = s2cp_il2cpp_find_method(dcls, "get_Item", 1);
    if (!mi_get) return NULL;
    if (!dict_param0_is_int32(mi_get)) {
        Il2CppObject *key_obj = NULL;
        (void)dict_find_by_int_value_scan(dict, key, &key_obj);
        return key_obj;
    }
    void *args[1] = { &key };
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi_get, dict, args, &ok);
    return ok ? res : NULL;
}

static int32_t get_list_size(Il2CppObject *list) {
    if (!list || !s2cp_is_readable_ptr(list, 24u)) return -1;
    ensure_list_offsets(list);
    if (g_off_list_size < 0) return -1;
    int32_t sz = -1;
    return read_i32_field(list, g_off_list_size, &sz) ? sz : -1;
}

static Il2CppObject *get_list_elem(Il2CppObject *list, int32_t idx) {
    if (!list || idx < 0 || !s2cp_is_readable_ptr(list, 24u)) return NULL;
    ensure_list_offsets(list);
    if (g_off_list_items < 0 || g_off_list_size < 0) return NULL;
    int32_t sz = 0;
    if (!read_i32_field(list, g_off_list_size, &sz) || idx >= sz) return NULL;
    Il2CppArray *arr = (Il2CppArray *)read_obj_field(list, g_off_list_items);
    if (!arr) return NULL;
    uint32_t cap = 0u;
    Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
    if (!elems || (uint32_t)idx >= cap) return NULL;
    return elems[idx];
}

static bool list_remove_at(Il2CppObject *list, int32_t idx) {
    if (!list || idx < 0 || !s2cp_is_readable_ptr(list, 24u) || !g_il2cpp.object_get_class) {
        return false;
    }
    Il2CppClass *lcls = g_il2cpp.object_get_class(list);
    if (!lcls) return false;
    const MethodInfo *mi_ra = s2cp_il2cpp_find_method(lcls, "RemoveAt", 1);
    if (!mi_ra) return false;
    void *args[1] = { &idx };
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi_ra, list, args, &ok);
    return ok;
}

static bool coll_remove_int(Il2CppObject *coll, int32_t val) {
    if (!coll || !s2cp_is_readable_ptr(coll, 24u) || !g_il2cpp.object_get_class) {
        return false;
    }
    Il2CppClass *ccls = g_il2cpp.object_get_class(coll);
    if (!ccls) return false;
    const MethodInfo *mi_rem = s2cp_il2cpp_find_method(ccls, "Remove", 1);
    if (!mi_rem) return false;
    void *args[1] = { &val };
    bool ok = false;
    Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi_rem, coll, args, &ok);
    if (ok && res && g_il2cpp.object_unbox) {
        uint8_t *b = (uint8_t *)g_il2cpp.object_unbox(res);
        return (b && *b != 0u);
    }
    return ok;
}

static void coll_clear(Il2CppObject *coll) {
    if (!coll || !s2cp_is_readable_ptr(coll, 24u) || !g_il2cpp.object_get_class) {
        return;
    }
    Il2CppClass *ccls = g_il2cpp.object_get_class(coll);
    if (!ccls) return;
    const MethodInfo *mi_clr = s2cp_il2cpp_find_method(ccls, "Clear", 0);
    if (!mi_clr) return;
    bool ok = false;
    (void)s2cp_il2cpp_invoke_safe(mi_clr, coll, NULL, &ok);
}

static int32_t get_pickup_entity_id(Il2CppObject *pickup, int32_t source_off) {
    if (!pickup || source_off < 0 || g_off_entity_id < 0 || !s2cp_is_readable_ptr(pickup, 64u)) {
        return -1;
    }
    Il2CppObject *src = read_obj_field(pickup, source_off);
    if (!src || !s2cp_is_readable_ptr(src, 32u)) return -1;
    int32_t eid = -1;
    return read_i32_field(src, g_off_entity_id, &eid) ? eid : -1;
}

static bool is_pickup_still_active_on_host(Il2CppObject *host_mgr, int32_t pickup_eid) {
    if (!host_mgr || pickup_eid <= 0 || g_off_pickup_host_active < 0 ||
        !s2cp_is_readable_ptr(host_mgr, 64u)) {
        return false;
    }
    Il2CppObject *active_dict = read_obj_field(host_mgr, g_off_pickup_host_active);
    if (!active_dict || !dict_contains_int_key(active_dict, pickup_eid)) {
        return false;
    }
    Il2CppObject *ctrl = dict_get_obj_by_int_key(active_dict, pickup_eid);
    if (!ctrl || !s2cp_is_readable_ptr(ctrl, 64u) || !g_il2cpp.object_get_class) {
        return false;
    }
    Il2CppClass *ccls = g_il2cpp.object_get_class(ctrl);
    bool is_setup = false;
    if (ccls == g_cls_def_pickup && g_off_def_is_setup >= 0) {
        if (read_bool_field(ctrl, g_off_def_is_setup, &is_setup)) {
            return is_setup;
        }
    } else if (ccls == g_cls_wep_pickup && g_off_wep_is_setup >= 0) {
        if (read_bool_field(ctrl, g_off_wep_is_setup, &is_setup)) {
            return is_setup;
        }
    }
    /* Present in _activePickupsID even if unknown controller subtype */
    return true;
}

static bool cli_debounce_allow_and_record(int32_t pickup_eid, uint64_t now_ms) {
    if (pickup_eid <= 0 || !g_net_cs_init) return true;
    bool allowed = true;
    int free_idx = -1;
    int match_idx = -1;
    EnterCriticalSection(&g_net_cs);
    for (int i = 0; i < (int)S2CP_PICKUP_DEBOUNCE_CAP; ++i) {
        if (g_cli_pickup_debounce[i].pickup_eid == pickup_eid) {
            match_idx = i;
            break;
        }
        if (g_cli_pickup_debounce[i].pickup_eid <= 0 && free_idx < 0) {
            free_idx = i;
        }
    }
    if (match_idx >= 0) {
        uint64_t prev = g_cli_pickup_debounce[match_idx].last_try_ms;
        if (now_ms >= prev && (now_ms - prev) < S2CP_PICKUP_DEBOUNCE_MS) {
            allowed = false;
        } else {
            g_cli_pickup_debounce[match_idx].last_try_ms = now_ms;
        }
    } else {
        int idx = (free_idx >= 0) ? free_idx : (int)(now_ms % S2CP_PICKUP_DEBOUNCE_CAP);
        g_cli_pickup_debounce[idx].pickup_eid  = pickup_eid;
        g_cli_pickup_debounce[idx].last_try_ms = now_ms;
    }
    LeaveCriticalSection(&g_net_cs);
    return allowed;
}

static void cli_debounce_clear(int32_t pickup_eid) {
    if (!g_net_cs_init) return;
    EnterCriticalSection(&g_net_cs);
    if (pickup_eid <= 0) {
        memset(g_cli_pickup_debounce, 0, sizeof(g_cli_pickup_debounce));
    } else {
        for (size_t i = 0u; i < S2CP_PICKUP_DEBOUNCE_CAP; ++i) {
            if (g_cli_pickup_debounce[i].pickup_eid == pickup_eid) {
                g_cli_pickup_debounce[i].pickup_eid  = 0;
                g_cli_pickup_debounce[i].last_try_ms = 0ULL;
            }
        }
    }
    LeaveCriticalSection(&g_net_cs);
}

static bool is_unity_obj_alive(Il2CppObject *obj) {
    int32_t off = (g_off_unity_cached_ptr >= 0) ? g_off_unity_cached_ptr : 0x10;
    if (!obj || !s2cp_is_readable_ptr(obj, (size_t)off + sizeof(void *))) {
        return false;
    }
    void *cached = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        cached = *(void *const *)((const uint8_t *)obj + off);
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        return false;
    }
    return cached != NULL;
}

static Il2CppObject *get_transform_of_obj(Il2CppObject *obj) {
    if (!is_unity_obj_alive(obj) || !g_il2cpp.object_get_class) {
        return NULL;
    }
    Il2CppClass *cls = g_il2cpp.object_get_class(obj);
    if (!cls) return NULL;
    if (cls == g_cls_transform) {
        return obj;
    }
    const MethodInfo *mi = NULL;
    if (cls == g_cls_game_object && g_mi_go_get_transform) {
        mi = g_mi_go_get_transform;
    } else if (g_mi_comp_get_transform) {
        mi = g_mi_comp_get_transform;
    }
    if (!mi) return NULL;

    bool ok = false;
    Il2CppObject *tr = s2cp_il2cpp_invoke_safe(mi, obj, NULL, &ok);
    if (!ok || !is_unity_obj_alive(tr)) {
        return NULL;
    }
    return tr;
}

static void apply_minimap_north_lock(Il2CppObject *minimap_mgr) {
    if (!is_unity_obj_alive(minimap_mgr) ||
        g_off_minimap_parent < 0 || g_off_minimap_cam_target < 0 ||
        !g_mi_tr_get_position || !g_mi_tr_get_local_scale ||
        !g_mi_tr_set_local_pos || !g_mi_tr_set_local_rot ||
        !g_il2cpp.object_unbox) {
        return;
    }
    Il2CppObject *map_parent = read_obj_field(minimap_mgr, g_off_minimap_parent);
    Il2CppObject *cam_target = read_obj_field(minimap_mgr, g_off_minimap_cam_target);
    if (!is_unity_obj_alive(map_parent) || !is_unity_obj_alive(cam_target)) {
        return;
    }
    Il2CppObject *map_tr = get_transform_of_obj(map_parent);
    Il2CppObject *cam_tr = get_transform_of_obj(cam_target);
    if (!is_unity_obj_alive(map_tr) || !is_unity_obj_alive(cam_tr)) {
        return;
    }

    bool ok_pos = false;
    Il2CppObject *pos_box = s2cp_il2cpp_invoke_safe(g_mi_tr_get_position, cam_tr, NULL, &ok_pos);
    if (!ok_pos || !pos_box) {
        return;
    }
    const s2cp_minimap_vec3_t *cam_pos = (const s2cp_minimap_vec3_t *)g_il2cpp.object_unbox(pos_box);
    if (!cam_pos || !s2cp_is_readable_ptr(cam_pos, sizeof(s2cp_minimap_vec3_t))) {
        return;
    }

    if (!is_unity_obj_alive(map_tr)) {
        return;
    }
    bool ok_scale = false;
    Il2CppObject *scale_box = s2cp_il2cpp_invoke_safe(g_mi_tr_get_local_scale, map_tr, NULL, &ok_scale);
    if (!ok_scale || !scale_box) {
        return;
    }
    const s2cp_minimap_vec3_t *map_scale = (const s2cp_minimap_vec3_t *)g_il2cpp.object_unbox(scale_box);
    if (!map_scale || !s2cp_is_readable_ptr(map_scale, sizeof(s2cp_minimap_vec3_t))) {
        return;
    }

    if (!is_unity_obj_alive(map_tr)) {
        return;
    }
    s2cp_minimap_vec3_t pos_xz = { cam_pos->x, 0.0f, cam_pos->z };
    s2cp_minimap_vec3_t target_local = s2cp_minimap_north_local_pos(
        pos_xz, *map_scale, 0.0f, g_cfg.lock_minimap_north, s2cp_net_is_multiplayer());
    s2cp_quat_t identity = { 0.0f, 0.0f, 0.0f, 1.0f };

    bool ok_set = false;
    void *pos_args[1] = { &target_local };
    (void)s2cp_il2cpp_invoke_safe(g_mi_tr_set_local_pos, map_tr, pos_args, &ok_set);
    void *rot_args[1] = { &identity };
    (void)s2cp_il2cpp_invoke_safe(g_mi_tr_set_local_rot, map_tr, rot_args, &ok_set);
}

static Il2CppObject *get_fw_static_obj(FieldInfo *fld) {
    if (!fld || !g_il2cpp.field_static_get_value) return NULL;
    Il2CppObject *val = NULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        g_il2cpp.field_static_get_value(fld, &val);
        S2CP_VEH_END(&guard);
        return val;
    }
    S2CP_VEH_END(&guard);
    return NULL;
}

static Il2CppObject *get_loading_screen_mgr(void) {
    if (g_active_loading_mgr && s2cp_is_readable_ptr(g_active_loading_mgr, 32u)) {
        return g_active_loading_mgr;
    }
    Il2CppObject *inst = get_fw_static_obj(g_fld_loading_instance);
    if (inst && s2cp_is_readable_ptr(inst, 32u)) {
        g_active_loading_mgr = inst;
        return inst;
    }
    return NULL;
}

/* ---------------- R6 Transport Timestamp & Reliable Timing Helpers ---------------- */

static s2cp_conn_timing_t *find_or_alloc_conn_timing(Il2CppObject *self, float now_f) {
    uintptr_t key = (uintptr_t)self;
    int free_idx = -1;
    for (int i = 0; i < (int)S2CP_CONN_TIMING_CAP; ++i) {
        if (g_conn_timing[i].used && g_conn_timing[i].connector_ptr == key) {
            return &g_conn_timing[i];
        }
        if (!g_conn_timing[i].used && free_idx < 0) {
            free_idx = i;
        }
    }
    int idx = (free_idx >= 0) ? free_idx : 0;
    g_conn_timing[idx].connector_ptr      = key;
    g_conn_timing[idx].true_connect_start = now_f;
    g_conn_timing[idx].true_relay_start   = now_f;
    g_conn_timing[idx].used               = true;
    return &g_conn_timing[idx];
}

static void clear_conn_timing(Il2CppObject *self) {
    uintptr_t key = (uintptr_t)self;
    for (size_t i = 0u; i < S2CP_CONN_TIMING_CAP; ++i) {
        if (g_conn_timing[i].used && g_conn_timing[i].connector_ptr == key) {
            memset(&g_conn_timing[i], 0, sizeof(g_conn_timing[i]));
        }
    }
}

static void adjust_timeout_field_for_fetch(Il2CppObject *self,
                                           int32_t field_off,
                                           float true_start,
                                           float now_f,
                                           float target_timeout_s,
                                           float stock_timeout_s) {
    if (!self || field_off < 0 || target_timeout_s <= 0.0f) return;
    float elapsed = now_f - true_start;
    if (elapsed < 0.0f) elapsed = 0.0f;
    if (elapsed < target_timeout_s) {
        float safe_cap = (stock_timeout_s > 2.0f) ? (stock_timeout_s - 2.0f) : (stock_timeout_s * 0.5f);
        float field_val = 0.0f;
        if (read_f32_field(self, field_off, &field_val) && (now_f - field_val) > safe_cap) {
            write_f32_field(self, field_off, now_f - safe_cap);
        }
    } else {
        write_f32_field(self, field_off, now_f - (stock_timeout_s + 2.0f));
    }
}

static s2cp_rel_timing_t *upsert_rel_timing(uintptr_t msg_ptr,
                                            uint32_t seq,
                                            float first_send,
                                            float last_send,
                                            uint64_t now_ms) {
    int free_idx = -1;
    int oldest_idx = 0;
    uint64_t oldest_ms = UINT64_MAX;
    for (int i = 0; i < (int)S2CP_REL_TIMING_CAP; ++i) {
        if (g_rel_timing[i].used) {
            if (g_rel_timing[i].msg_ptr == msg_ptr && g_rel_timing[i].seq == seq) {
                g_rel_timing[i].last_seen_ms = now_ms;
                return &g_rel_timing[i];
            }
            if (g_rel_timing[i].last_seen_ms < oldest_ms) {
                oldest_ms  = g_rel_timing[i].last_seen_ms;
                oldest_idx = i;
            }
        } else if (free_idx < 0) {
            free_idx = i;
        }
    }
    int idx = (free_idx >= 0) ? free_idx : oldest_idx;
    g_rel_timing[idx].msg_ptr         = msg_ptr;
    g_rel_timing[idx].seq             = seq;
    g_rel_timing[idx].true_first_send = first_send;
    g_rel_timing[idx].true_last_send  = last_send;
    g_rel_timing[idx].last_seen_ms    = now_ms;
    g_rel_timing[idx].used            = true;
    return &g_rel_timing[idx];
}

typedef struct s2cp_rel_msg_snapshot {
    Il2CppObject *msg;
    uint32_t      seq;
    float         first_send;
    float         last_send;
} s2cp_rel_msg_snapshot_t;

static size_t collect_pending_rel_from_dict(Il2CppObject *dict,
                                            s2cp_rel_msg_snapshot_t *out,
                                            size_t cap) {
    if (!dict || !out || cap == 0u || !s2cp_is_readable_ptr(dict, 32u)) return 0u;
    ensure_dict_offsets(dict);
    if (g_off_dict_entries < 0 || g_off_dict_count < 0) return 0u;

    Il2CppArray *entries_arr = (Il2CppArray *)read_obj_field(dict, g_off_dict_entries);
    int32_t dict_count = 0;
    if (!entries_arr || !read_i32_field(dict, g_off_dict_count, &dict_count) || dict_count <= 0) {
        return 0u;
    }

    uint32_t arr_len = 0u;
    uint8_t *raw = s2cp_il2cpp_get_array_data(entries_arr, &arr_len);
    if (!raw || arr_len == 0u || !g_il2cpp.array_get_byte_length) return 0u;
    uint32_t byte_len = g_il2cpp.array_get_byte_length(entries_arr);
    uint32_t stride = byte_len / arr_len;
    if (stride < 16u || stride > 64u) return 0u;

    size_t limit = (size_t)dict_count;
    if (limit > (size_t)arr_len) limit = (size_t)arr_len;
    volatile size_t out_cnt = 0u;

    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        for (size_t i = 0u; i < limit && out_cnt < cap; ++i) {
            const uint8_t *ent = raw + i * stride;
            int32_t hash_code = *(const int32_t *)(ent + 0);
            if (hash_code < 0) continue;
            Il2CppObject *val = *(Il2CppObject * const *)(ent + (stride - sizeof(void *)));
            if (!val || !s2cp_is_readable_ptr(val, 40u)) continue;
            uint32_t seq = (g_off_relmsg_seq >= 0) ? *(const uint32_t *)((const uint8_t *)val + g_off_relmsg_seq) : 0u;
            float fst = (g_off_relmsg_first_t >= 0) ? *(const float *)((const uint8_t *)val + g_off_relmsg_first_t) : 0.0f;
            float lst = (g_off_relmsg_last_t >= 0) ? *(const float *)((const uint8_t *)val + g_off_relmsg_last_t) : 0.0f;
            size_t idx = out_cnt;
            out[idx].msg        = val;
            out[idx].seq        = seq;
            out[idx].first_send = fst;
            out[idx].last_send  = lst;
            out_cnt = idx + 1u;
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
    return out_cnt;
}

static size_t collect_rel_states_from_dict(Il2CppObject *dict,
                                           Il2CppObject **out_states,
                                           size_t cap) {
    if (!dict || !out_states || cap == 0u || !s2cp_is_readable_ptr(dict, 32u)) return 0u;
    ensure_dict_offsets(dict);
    if (g_off_dict_entries < 0 || g_off_dict_count < 0) return 0u;

    Il2CppArray *entries_arr = (Il2CppArray *)read_obj_field(dict, g_off_dict_entries);
    int32_t dict_count = 0;
    if (!entries_arr || !read_i32_field(dict, g_off_dict_count, &dict_count) || dict_count <= 0) {
        return 0u;
    }

    uint32_t arr_len = 0u;
    uint8_t *raw = s2cp_il2cpp_get_array_data(entries_arr, &arr_len);
    if (!raw || arr_len == 0u || !g_il2cpp.array_get_byte_length) return 0u;
    uint32_t stride = g_il2cpp.array_get_byte_length(entries_arr) / arr_len;
    if (stride < 16u || stride > 64u) return 0u;

    size_t limit = (size_t)dict_count;
    if (limit > (size_t)arr_len) limit = (size_t)arr_len;
    volatile size_t out_cnt = 0u;

    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        for (size_t i = 0u; i < limit && out_cnt < cap; ++i) {
            const uint8_t *ent = raw + i * stride;
            int32_t hash_code = *(const int32_t *)(ent + 0);
            if (hash_code < 0) continue;
            Il2CppObject *val = *(Il2CppObject * const *)(ent + (stride - sizeof(void *)));
            if (val && s2cp_is_readable_ptr(val, 32u)) {
                size_t idx = out_cnt;
                out_states[idx] = val;
                out_cnt = idx + 1u;
            }
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
    }
    return out_cnt;
}

static void adjust_reliable_batch(const s2cp_rel_msg_snapshot_t *batch,
                                  size_t count,
                                  float now_f,
                                  uint64_t now_ms) {
    if (!batch || count == 0u || g_off_relmsg_first_t < 0 || g_off_relmsg_last_t < 0) return;

    bool cs_locked = net_cs_enter_if_init();
    uint32_t resend_ms = s2cp_rtt_tracker_adaptive_resend_ms(
        &g_rtt_tracker, g_cfg.reliable_resend_min_ms);
    float adaptive_resend_s = (float)resend_ms / 1000.0f;
    float failure_timeout_s = g_cfg.reliable_failure_timeout_sec;

    float new_first[S2CP_REL_BATCH_CAP];
    float new_last[S2CP_REL_BATCH_CAP];
    bool  upd_first[S2CP_REL_BATCH_CAP];
    bool  upd_last[S2CP_REL_BATCH_CAP];
    size_t n = (count < S2CP_REL_BATCH_CAP) ? count : S2CP_REL_BATCH_CAP;

    for (size_t i = 0u; i < n; ++i) {
        upd_first[i] = false;
        upd_last[i]  = false;
        s2cp_rel_timing_t *rt = upsert_rel_timing(
            (uintptr_t)batch[i].msg, batch[i].seq,
            batch[i].first_send, batch[i].last_send, now_ms);

        float elapsed_first = now_f - rt->true_first_send;
        if (elapsed_first < 0.0f) elapsed_first = 0.0f;
        if (elapsed_first < failure_timeout_s) {
            if ((now_f - batch[i].first_send) > 25.0f) {
                new_first[i] = now_f - 25.0f;
                upd_first[i] = true;
            }
        } else {
            new_first[i] = now_f - 31.0f;
            upd_first[i] = true;
        }

        float elapsed_last = now_f - rt->true_last_send;
        if (elapsed_last < 0.0f) elapsed_last = 0.0f;
        if (elapsed_last < adaptive_resend_s) {
            new_last[i] = now_f;
            upd_last[i] = true;
        } else {
            /* Push LastSendTime far enough behind now_f to guarantee stock ProcessReliableResends
             * fires immediately regardless of stock resend interval/backoff. */
            new_last[i]        = now_f - 5.0f;
            upd_last[i]        = true;
            rt->true_last_send = now_f;
        }
    }
    net_cs_leave_if_init(cs_locked);

    for (size_t i = 0u; i < n; ++i) {
        if (upd_first[i]) write_f32_field(batch[i].msg, g_off_relmsg_first_t, new_first[i]);
        if (upd_last[i])  write_f32_field(batch[i].msg, g_off_relmsg_last_t,  new_last[i]);
    }
}

/* ---------------- S2CP 0xF9 Wire Frame Transport Helpers ---------------- */

static bool extract_reader_bytes(Il2CppObject *reader, const uint8_t **out_buf, size_t *out_len) {
    *out_buf = NULL;
    *out_len = 0u;
    if (!reader || !s2cp_is_readable_ptr(reader, 64u)) {
        return false;
    }

    if (g_off_reader_ds >= 0 && g_off_ds_reader_buf >= 0 && g_off_ds_reader_len >= 0) {
        int32_t ds_buf_rel = g_off_ds_reader_buf - (int32_t)g_il2cpp.object_header_size;
        int32_t ds_len_rel = g_off_ds_reader_len - (int32_t)g_il2cpp.object_header_size;
        if (ds_buf_rel >= 0 && ds_len_rel >= 0) {
            const uint8_t * volatile buf_ptr = NULL;
            volatile int32_t ds_len = 0;
            s2cp_veh_guard_t guard;
            if (S2CP_VEH_TRY(&guard)) {
                const uint8_t *ds_base = (const uint8_t *)reader + g_off_reader_ds;
                buf_ptr = *(const uint8_t *const *)(ds_base + ds_buf_rel);
                ds_len = *(const int32_t *)(ds_base + ds_len_rel);
                S2CP_VEH_END(&guard);
                if (buf_ptr && ds_len > 0 && ds_len <= 65536 &&
                    s2cp_is_readable_ptr(buf_ptr, (size_t)ds_len)) {
                    *out_buf = buf_ptr;
                    *out_len = (size_t)ds_len;
                    return true;
                }
            } else {
                S2CP_VEH_END(&guard);
            }
        }
    }

    if (g_off_reader_raw >= 0 && g_off_reader_count >= 0) {
        int32_t cnt = 0;
        if (read_i32_field(reader, g_off_reader_count, &cnt) && cnt > 0 && cnt <= 65536) {
            /* RawBuffer is Unity.Collections.NativeArray<byte>: m_Buffer at +0x0, m_Length at +0x8 */
            const uint8_t * volatile raw_ptr = NULL;
            volatile int32_t raw_len = 0;
            s2cp_veh_guard_t guard;
            if (S2CP_VEH_TRY(&guard)) {
                const uint8_t *na_base = (const uint8_t *)reader + g_off_reader_raw;
                raw_ptr = *(const uint8_t *const *)(na_base + 0);
                raw_len = *(const int32_t *)(na_base + 8);
                S2CP_VEH_END(&guard);
                if (raw_ptr && raw_len >= cnt && s2cp_is_readable_ptr(raw_ptr, (size_t)cnt)) {
                    *out_buf = raw_ptr;
                    *out_len = (size_t)cnt;
                    return true;
                }
            } else {
                S2CP_VEH_END(&guard);
            }
        }
    }

    return false;
}

static bool send_s2cp_frame_targeted(bool as_server,
                                     Il2CppObject *target_session,
                                     int32_t target_conn_id,
                                     const s2cp_frame_t *frame) {
    if (!frame || !g_il2cpp.ready) return false;

    uint8_t wire[S2CP_MAX_FRAME_SIZE];
    size_t wire_len = 0u;
    if (s2cp_encode_frame(frame, wire, sizeof(wire), &wire_len) != S2CP_OK) {
        return false;
    }

    Il2CppObject *mgr = as_server ? g_active_net_server : g_active_net_client;
    if (!mgr || !s2cp_is_readable_ptr(mgr, 64u)) {
        return false;
    }

    Il2CppObject *conn = read_obj_field(mgr, as_server ? g_off_netsrv_conn : g_off_netcli_client);
    if (!conn || !s2cp_is_readable_ptr(conn, 32u)) {
        return false;
    }

    Il2CppClass *conn_cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(conn) : NULL;
    const MethodInfo *mi_get  = NULL;
    const MethodInfo *mi_ret  = NULL;
    const MethodInfo *mi_send_direct = NULL;
    if (conn_cls == g_cls_steam_p2p) {
        mi_get = g_mi_steam_get_writer;
        mi_ret = g_mi_steam_ret_writer;
        mi_send_direct = g_mi_steam_send_msg;
    } else if (conn_cls == g_cls_direct_p2p) {
        mi_get = g_mi_direct_get_writer;
        mi_ret = g_mi_direct_ret_writer;
        mi_send_direct = g_mi_direct_send_msg;
    } else if (conn_cls == g_cls_steam_srv_p2p) {
        mi_get = g_mi_srv_get_writer;
        mi_ret = g_mi_srv_ret_writer;
        mi_send_direct = g_mi_srv_send_msg;
    } else if (conn_cls == g_cls_direct_srv_p2p) {
        mi_get = s2cp_il2cpp_find_method(conn_cls, "GetStreamWriter", 0);
        mi_ret = s2cp_il2cpp_find_method(conn_cls, "ReturnStreamWriter", 1);
        mi_send_direct = g_mi_direct_srv_send_msg;
    } else if (conn_cls) {
        mi_get = s2cp_il2cpp_find_method(conn_cls, "GetStreamWriter", 0);
        mi_ret = s2cp_il2cpp_find_method(conn_cls, "ReturnStreamWriter", 1);
        mi_send_direct = s2cp_il2cpp_find_method_by_param_type(conn_cls, "SendMessage", 3, 1, "FFGStreamWriter");
    }

    if (!mi_get || g_off_writer_ds < 0) {
        return false;
    }

    bool ok = false;
    Il2CppObject *writer_obj = s2cp_il2cpp_invoke_safe(mi_get, conn, NULL, &ok);
    if (!ok || !writer_obj || !s2cp_is_readable_ptr(writer_obj, 32u)) {
        return false;
    }

    void *ds_writer_ptr = (uint8_t *)writer_obj + g_off_writer_ds;
    bool wrote = false;

    if (g_mi_ds_write_bytes) {
        int32_t len_i32 = (int32_t)wire_len;
        void *args[2] = { wire, &len_i32 };
        bool inv_ok = false;
        Il2CppObject *ret_obj = s2cp_il2cpp_invoke_safe(g_mi_ds_write_bytes, ds_writer_ptr, args, &inv_ok);
        if (inv_ok && ret_obj && g_il2cpp.object_unbox) {
            uint8_t *b = (uint8_t *)g_il2cpp.object_unbox(ret_obj);
            wrote = (b && *b != 0u);
        } else {
            wrote = false;
        }
    }
    if (!wrote && g_mi_ds_write_byte) {
        wrote = true;
        for (size_t i = 0u; i < wire_len; ++i) {
            uint8_t b = wire[i];
            void *args[1] = { &b };
            bool step_ok = false;
            Il2CppObject *ret_obj = s2cp_il2cpp_invoke_safe(g_mi_ds_write_byte, ds_writer_ptr, args, &step_ok);
            bool byte_ok = false;
            if (step_ok && ret_obj && g_il2cpp.object_unbox) {
                uint8_t *ub = (uint8_t *)g_il2cpp.object_unbox(ret_obj);
                byte_ok = (ub && *ub != 0u);
            }
            if (!byte_ok) {
                wrote = false;
                break;
            }
        }
    }

    if (wrote) {
        if (as_server && target_session && read_participant_guid_hash(target_session) != 0ULL && raw_srv_send && g_mi_srv_send) {
            s2cp_veh_guard_t guard;
            if (S2CP_VEH_TRY(&guard)) {
                /* FFGSendType.Including == 2, Reliable == 0 */
                raw_srv_send(mgr, writer_obj, 0, target_session, 2, g_mi_srv_send);
                S2CP_VEH_END(&guard);
            } else {
                S2CP_VEH_END(&guard);
                wrote = false;
            }
        } else if (as_server && target_conn_id >= 0 && mi_send_direct) {
            int32_t cid = target_conn_id;
            int32_t pipe = 0; /* Reliable */
            void *sargs[3] = { &cid, writer_obj, &pipe };
            (void)s2cp_il2cpp_invoke_safe(mi_send_direct, conn, sargs, &wrote);
        } else if (as_server && raw_srv_send && g_mi_srv_send) {
            s2cp_veh_guard_t guard;
            if (S2CP_VEH_TRY(&guard)) {
                /* FFGSendType.Everyone == 0, Reliable == 0 */
                raw_srv_send(mgr, writer_obj, 0, NULL, 0, g_mi_srv_send);
                S2CP_VEH_END(&guard);
            } else {
                S2CP_VEH_END(&guard);
                wrote = false;
            }
        } else if (!as_server && raw_cli_send && g_mi_cli_send) {
            s2cp_veh_guard_t guard;
            if (S2CP_VEH_TRY(&guard)) {
                raw_cli_send(mgr, writer_obj, 0, NULL, 0, g_mi_cli_send);
                S2CP_VEH_END(&guard);
            } else {
                S2CP_VEH_END(&guard);
                wrote = false;
            }
        } else if (!as_server && mi_send_direct) {
            int32_t cid = 0;
            int32_t pipe = 0;
            void *sargs[3] = { &cid, writer_obj, &pipe };
            (void)s2cp_il2cpp_invoke_safe(mi_send_direct, conn, sargs, &wrote);
        } else {
            wrote = false;
        }
    }

    if (mi_ret) {
        void *ret_args[1] = { writer_obj };
        bool unused_ok = false;
        (void)s2cp_il2cpp_invoke_safe(mi_ret, conn, ret_args, &unused_ok);
    }

    return wrote;
}

static bool send_s2cp_frame_via_transport(bool as_server, const s2cp_frame_t *frame) {
    return send_s2cp_frame_targeted(as_server, NULL, -1, frame);
}

static Il2CppObject *find_server_session_by_conn(Il2CppObject *srv_mgr, int32_t conn_id) {
    if (!srv_mgr || g_off_netsrv_players < 0 || g_off_sess_conn_id < 0) return NULL;
    Il2CppObject *players = read_obj_field(srv_mgr, g_off_netsrv_players);
    if (!players || !s2cp_is_readable_ptr(players, 32u)) return NULL;
    ensure_list_offsets(players);
    if (g_off_list_items < 0 || g_off_list_size < 0) return NULL;

    Il2CppArray *arr = (Il2CppArray *)read_obj_field(players, g_off_list_items);
    int32_t size = 0;
    if (!arr || !read_i32_field(players, g_off_list_size, &size) || size <= 0) return NULL;
    uint32_t cap = 0u;
    Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
    if (!elems) return NULL;
    uint32_t limit = ((uint32_t)size < cap) ? (uint32_t)size : cap;

    for (uint32_t i = 0u; i < limit; ++i) {
        Il2CppObject *s = elems[i];
        int32_t cid = -1;
        if (s && s2cp_is_readable_ptr(s, 64u) && read_i32_field(s, g_off_sess_conn_id, &cid) && cid == conn_id) {
            return s;
        }
    }
    return NULL;
}

static void send_local_handshake(bool as_server, Il2CppObject *target_session, int32_t target_conn_id) {
    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type                     = S2CP_MSG_HANDSHAKE;
    frame.flags                        = 0u;
    frame.body.handshake.proto_ver     = S2CP_PROTOCOL_VERSION;
    frame.body.handshake.platform      = g_local_platform;
    frame.body.handshake.flags         = (uint8_t)(S2CP_CAP_HARDENED_N1_N6 |
                                                   S2CP_CAP_PING_PONG |
                                                   S2CP_CAP_RECONNECT_V1 |
                                                   S2CP_CAP_6_MOD_SLOTS |
                                                   S2CP_CAP_CONFIG_SYNC);
    frame.body.handshake.mod_hash      = g_mod_hash;
    frame.body.handshake.depot_hash    = g_depot_hash;
    frame.body.handshake.game_build    = g_game_build;
    frame.body.handshake.session_nonce = g_session_nonce;
    (void)send_s2cp_frame_targeted(as_server, target_session, target_conn_id, &frame);
}

/* ---------------- Dual-Path Host-Authoritative Config Sync (0xF9 + Steam Lobby) ---------------- */

#define S2CP_STEAM_LOBBY_CFG_KEY     "S2CP_CFG"
#define S2CP_STEAM_LOBBY_CFG_PREFIX  "S2CP1:"
#define S2CP_STEAM_MSG_CFG_CHANNEL   777
#define S2CP_STEAM_SEND_RELIABLE     8
#define S2CP_STEAM_IDENTITY_BYTES    136u
#define S2CP_STEAM_LOBBY_POLL_MS     350ULL
#define S2CP_CLIENT_CFG_RETRY_MS     1500ULL
#define S2CP_CLIENT_CFG_MAX_RETRIES  5u

typedef void *(*fn_steam_mm_get_t)(void);
typedef uint8_t (*fn_steam_mm_set_lobby_data_t)(void *self, uint64_t steam_lobby_id, const char *key, const char *val);
typedef const char *(*fn_steam_mm_get_lobby_data_t)(void *self, uint64_t steam_lobby_id, const char *key);
typedef uint8_t (*fn_steam_mm_req_lobby_data_t)(void *self, uint64_t steam_lobby_id);
typedef void *(*fn_steam_snm_get_t)(void);
typedef int32_t (*fn_steam_snm_send_t)(void *self, const void *identity, const void *data, uint32_t size, int32_t send_flags, int32_t channel);
typedef int32_t (*fn_steam_snm_recv_t)(void *self, int32_t channel, void **out_msgs, int32_t max_msgs);
typedef uint8_t (*fn_steam_snm_accept_t)(void *self, const void *identity);
typedef void *(*fn_steam_user_get_t)(void);
typedef uint64_t (*fn_steam_user_get_id_t)(void *self);
typedef void (*fn_steam_ident_set_id64_t)(void *identity, uint64_t steam_id);
typedef void (*fn_steam_msg_release_t)(void *msg);

typedef struct s2cp_steam_cfg_api {
    fn_steam_mm_get_t            mm_get;
    fn_steam_mm_set_lobby_data_t mm_set_data;
    fn_steam_mm_get_lobby_data_t mm_get_data;
    fn_steam_mm_req_lobby_data_t mm_req_data;
    fn_steam_snm_get_t           snm_get;
    fn_steam_snm_send_t          snm_send;
    fn_steam_snm_recv_t          snm_recv;
    fn_steam_snm_accept_t        snm_accept;
    fn_steam_user_get_t          user_get;
    fn_steam_user_get_id_t       user_get_id;
    fn_steam_ident_set_id64_t    ident_set_id64;
    fn_steam_msg_release_t       msg_release;
} s2cp_steam_cfg_api_t;

static void resolve_steam_cfg_api(s2cp_steam_cfg_api_t *api) {
    memset(api, 0, sizeof(*api));
    HMODULE hsteam = GetModuleHandleW(L"steam_api64.dll");
    if (!hsteam) {
        return;
    }
    api->mm_get         = (fn_steam_mm_get_t)(void *)GetProcAddress(hsteam, "SteamAPI_SteamMatchmaking_v009");
    api->mm_set_data    = (fn_steam_mm_set_lobby_data_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamMatchmaking_SetLobbyData");
    api->mm_get_data    = (fn_steam_mm_get_lobby_data_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamMatchmaking_GetLobbyData");
    api->mm_req_data    = (fn_steam_mm_req_lobby_data_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamMatchmaking_RequestLobbyData");
    api->snm_get        = (fn_steam_snm_get_t)(void *)GetProcAddress(hsteam, "SteamAPI_SteamNetworkingMessages_SteamAPI_v002");
    api->snm_send       = (fn_steam_snm_send_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamNetworkingMessages_SendMessageToUser");
    api->snm_recv       = (fn_steam_snm_recv_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel");
    api->snm_accept     = (fn_steam_snm_accept_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser");
    api->user_get       = (fn_steam_user_get_t)(void *)GetProcAddress(hsteam, "SteamAPI_SteamUser_v023");
    api->user_get_id    = (fn_steam_user_get_id_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamUser_GetSteamID");
    api->ident_set_id64 = (fn_steam_ident_set_id64_t)(void *)GetProcAddress(hsteam, "SteamAPI_SteamNetworkingIdentity_SetSteamID64");
    api->msg_release    = (fn_steam_msg_release_t)(void *)GetProcAddress(hsteam, "SteamAPI_SteamNetworkingMessage_t_Release");
}

static uint64_t get_local_steam_id64(const s2cp_steam_cfg_api_t *api) {
    if (!api || !api->user_get || !api->user_get_id) {
        return 0ULL;
    }
    volatile uint64_t sid = 0ULL;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        void *u = api->user_get();
        if (u) {
            sid = api->user_get_id(u);
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "VEH caught fault in get_local_steam_id64 (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        sid = 0ULL;
    }
    return sid;
}

static uint64_t get_current_steam_lobby_id(void) {
    if (!g_il2cpp.ready || !g_cls_s2_steam_mgr || !g_il2cpp.object_get_class) {
        return 0ULL;
    }
    Il2CppObject *plat_mgr = get_fw_static_obj(g_fld_fw_platform_mgr);
    if (!plat_mgr || !s2cp_is_readable_ptr(plat_mgr, 32u)) {
        return 0ULL;
    }
    /* Strict class identity guard: never touch currentSteamLobby on StandAlonePlatformManager / ServerPlatformManager */
    if (g_il2cpp.object_get_class(plat_mgr) != g_cls_s2_steam_mgr) {
        return 0ULL;
    }
    uint64_t lobby_id = 0ULL;
    if (g_off_steam_mgr_lobby >= 0) {
        (void)read_u64_field(plat_mgr, g_off_steam_mgr_lobby, &lobby_id);
    }
    return lobby_id;
}

static uint64_t extract_participant_steam_id(Il2CppObject *part) {
    if (!part || !s2cp_is_readable_ptr(part, 32u) || !g_il2cpp.object_get_class) {
        return 0ULL;
    }
    Il2CppClass *pcls = g_il2cpp.object_get_class(part);
    const MethodInfo *mi_sid = pcls ? find_method_hier(pcls, "get_SteamId", 0) : NULL;
    if (!mi_sid) {
        return 0ULL;
    }
    bool sok = false;
    Il2CppObject *sres = s2cp_il2cpp_invoke_safe(mi_sid, part, NULL, &sok);
    if (!sok || !sres || !s2cp_is_readable_ptr(sres, 24u)) {
        return 0ULL;
    }
    uint32_t slen = 0u;
    const uint8_t *sdata = s2cp_il2cpp_get_array_data((Il2CppArray *)sres, &slen);
    if (!sdata || slen < 8u || !s2cp_is_readable_ptr(sdata, 8u)) {
        return 0ULL;
    }
    uint8_t sbytes[8];
    volatile bool got = false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        memcpy(sbytes, sdata, 8u);
        got = true;
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "VEH caught fault in extract_participant_steam_id (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
    }
    return got ? s2cp_read_u64_le(sbytes) : 0ULL;
}

static bool extract_participant_is_leader(Il2CppObject *part, bool *out_leader) {
    if (!part || !out_leader || !s2cp_is_readable_ptr(part, 32u) || !g_il2cpp.object_get_class) {
        return false;
    }
    Il2CppClass *pcls = g_il2cpp.object_get_class(part);
    const MethodInfo *mi_ldr = pcls ? find_method_hier(pcls, "get_Leader", 0) : NULL;
    if (!mi_ldr) {
        return false;
    }
    bool lok = false;
    Il2CppObject *lres = s2cp_il2cpp_invoke_safe(mi_ldr, part, NULL, &lok);
    if (!lok || !lres || !g_il2cpp.object_unbox) {
        return false;
    }
    const uint8_t *b = (const uint8_t *)g_il2cpp.object_unbox(lres);
    if (!b || !s2cp_is_readable_ptr(b, 1u)) {
        return false;
    }
    *out_leader = (*b != 0u);
    return true;
}

static Il2CppObject *get_active_lobby_mgr_obj(void) {
    Il2CppObject *lm = get_fw_static_obj(g_fld_fw_lobby_mgr);
    if (lm && s2cp_is_readable_ptr(lm, 32u)) {
        return lm;
    }
    lm = g_active_lobby_mgr;
    if (lm && s2cp_is_readable_ptr(lm, 32u)) {
        return lm;
    }
    return NULL;
}

static Il2CppObject *get_lobby_participants_list(Il2CppObject *lm, Il2CppObject *lobby_obj) {
    if (lobby_obj && s2cp_is_readable_ptr(lobby_obj, 32u) && g_il2cpp.object_get_class) {
        Il2CppClass *lcls = g_il2cpp.object_get_class(lobby_obj);
        const MethodInfo *mi_parts = lcls ? find_method_hier(lcls, "get_LobbyParticipants", 0) : NULL;
        if (mi_parts) {
            bool ok = false;
            Il2CppObject *plist = s2cp_il2cpp_invoke_safe(mi_parts, lobby_obj, NULL, &ok);
            if (ok && plist && s2cp_is_readable_ptr(plist, 32u)) {
                return plist;
            }
        }
    }
    if (lm && g_mi_lobby_parts && s2cp_is_readable_ptr(lm, 32u)) {
        bool ok = false;
        Il2CppObject *plist = s2cp_il2cpp_invoke_safe(g_mi_lobby_parts, lm, NULL, &ok);
        if (ok && plist && s2cp_is_readable_ptr(plist, 32u)) {
            return plist;
        }
    }
    return NULL;
}

static bool check_is_singleplayer_lobby(Il2CppObject *lobby_obj, bool *out_known) {
    if (out_known) *out_known = false;
    if (!g_il2cpp.ready) {
        return false;
    }
    if (lobby_obj && s2cp_is_readable_ptr(lobby_obj, 24u) && g_il2cpp.object_get_class) {
        Il2CppClass *lcls = g_il2cpp.object_get_class(lobby_obj);
        if (lcls) {
            /* FrameworkLobby defines get_IsSingleplayer (lowercase 'p') */
            const MethodInfo *mi_sp = find_method_hier(lcls, "get_IsSingleplayer", 0);
            if (mi_sp && g_il2cpp.object_unbox) {
                bool ok = false;
                Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi_sp, lobby_obj, NULL, &ok);
                if (ok && res) {
                    const uint8_t *b = (const uint8_t *)g_il2cpp.object_unbox(res);
                    if (b && s2cp_is_readable_ptr(b, 1u)) {
                        if (out_known) *out_known = true;
                        return (*b != 0u);
                    }
                }
            }
            /* FrameworkLobby.get_Type(): LobbyType { None=0, SinglePlayer=1, Multiplayer=2 } */
            const MethodInfo *mi_type = find_method_hier(lcls, "get_Type", 0);
            if (mi_type && g_il2cpp.object_unbox) {
                bool ok = false;
                Il2CppObject *res = s2cp_il2cpp_invoke_safe(mi_type, lobby_obj, NULL, &ok);
                if (ok && res) {
                    const int32_t *t = (const int32_t *)g_il2cpp.object_unbox(res);
                    if (t && s2cp_is_readable_ptr(t, sizeof(int32_t))) {
                        if (*t == 1) {
                            if (out_known) *out_known = true;
                            return true;
                        }
                        if (*t == 2) {
                            if (out_known) *out_known = true;
                            return false;
                        }
                    }
                }
            }
            if (g_il2cpp.class_get_name) {
                const char *cname = g_il2cpp.class_get_name(lcls);
                if (cname && (strstr(cname, "SinglePlayer") != NULL || strstr(cname, "Singleplayer") != NULL)) {
                    if (out_known) *out_known = true;
                    return true;
                }
            }
        }
    }
    return false;
}

static bool detect_mp_lobby_state(Il2CppObject *opt_lobby_obj, bool *out_is_host) {
    if (out_is_host) *out_is_host = false;
    if (!g_il2cpp.ready) {
        return false;
    }

    Il2CppObject *lm = get_active_lobby_mgr_obj();
    Il2CppObject *lm_lobby = (lm && g_off_lobby_mgr_lobby >= 0) ? read_obj_field(lm, g_off_lobby_mgr_lobby) : NULL;
    Il2CppObject *lobby_obj = opt_lobby_obj ? opt_lobby_obj : lm_lobby;
    if (!lm || !lobby_obj || !s2cp_is_readable_ptr(lobby_obj, 24u)) {
        return false;
    }

    /* Inspect lm->_lobby (S2Lobby : FrameworkLobby) when available, because opt_lobby_obj
     * from UpdateMultiplayerLobby may be S2LobbyInfo which lacks get_IsSingleplayer/get_Type. */
    Il2CppObject *type_probe = (lm_lobby && s2cp_is_readable_ptr(lm_lobby, 24u)) ? lm_lobby : lobby_obj;
    bool sp_known = false;
    if (check_is_singleplayer_lobby(type_probe, &sp_known)) {
        return false;
    }

    s2cp_lobby_role_t role = S2CP_LOBBY_ROLE_NONE;
    bool fallback_host = false;
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        role = g_lobby_role;
        fallback_host = g_lobby_is_host;
        LeaveCriticalSection(&g_net_cs);
    } else {
        role = g_lobby_role;
        fallback_host = g_lobby_is_host;
    }

    if (!sp_known && role == S2CP_LOBBY_ROLE_NONE) {
        return false;
    }
    if (sp_known && role == S2CP_LOBBY_ROLE_NONE) {
        /* If _state == 0 (Idle) and no MP role recorded, treat as not in MP lobby. */
        int32_t lm_state = -1;
        if (g_off_lobby_mgr_state >= 0 && read_i32_field(lm, g_off_lobby_mgr_state, &lm_state) && lm_state == 0) {
            return false;
        }
    }

    /* Determine host/leader via MyLobbyParticipant.get_Leader() first */
    if (g_mi_lobby_my_part) {
        bool ok_mp = false;
        Il2CppObject *my_part = s2cp_il2cpp_invoke_safe(g_mi_lobby_my_part, lm, NULL, &ok_mp);
        bool leader_flag = false;
        if (ok_mp && my_part && extract_participant_is_leader(my_part, &leader_flag)) {
            if (out_is_host) *out_is_host = leader_flag;
            return true;
        }
    }

    /* Fallback: compare LobbyParticipants leader SteamID against local SteamID */
    s2cp_steam_cfg_api_t api;
    resolve_steam_cfg_api(&api);
    uint64_t my_steam = get_local_steam_id64(&api);
    Il2CppObject *plist = get_lobby_participants_list(lm, lobby_obj);
    if (plist && my_steam != 0ULL) {
        int32_t cnt = get_list_size(plist);
        for (int32_t i = 0; i < cnt && i < 16; ++i) {
            Il2CppObject *part = get_list_elem(plist, i);
            bool leader_flag = false;
            if (part && extract_participant_is_leader(part, &leader_flag) && leader_flag) {
                uint64_t leader_steam = extract_participant_steam_id(part);
                if (leader_steam != 0ULL) {
                    if (out_is_host) *out_is_host = (leader_steam == my_steam);
                    return true;
                }
                break;
            }
        }
    }

    if (out_is_host) {
        *out_is_host = (role == S2CP_LOBBY_ROLE_HOST) ||
                       (role != S2CP_LOBBY_ROLE_CLIENT && fallback_host);
    }
    return true;
}

static uint64_t get_lobby_leader_steam_id(Il2CppObject *lm, Il2CppObject *opt_lobby_obj) {
    Il2CppObject *lobby_obj = opt_lobby_obj;
    if (!lobby_obj && lm && g_off_lobby_mgr_lobby >= 0) {
        lobby_obj = read_obj_field(lm, g_off_lobby_mgr_lobby);
    }
    Il2CppObject *plist = get_lobby_participants_list(lm, lobby_obj);
    if (plist) {
        int32_t cnt = get_list_size(plist);
        for (int32_t i = 0; i < cnt && i < 16; ++i) {
            Il2CppObject *part = get_list_elem(plist, i);
            bool leader_flag = false;
            if (part && extract_participant_is_leader(part, &leader_flag) && leader_flag) {
                uint64_t sid = extract_participant_steam_id(part);
                if (sid != 0ULL) {
                    return sid;
                }
            }
        }
    }
    uint64_t bm_host = 0ULL;
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        bm_host = g_reconnect_fsm.bookmark.host_steam_id;
        LeaveCriticalSection(&g_net_cs);
    }
    return bm_host;
}

static void apply_remote_config_sync_msg(const s2cp_config_sync_t *sync, const char *via_label) {
    if (!sync || (sync->flags & S2CP_CFG_SYNC_FLAG_AUTHORITATIVE) == 0u || sync->config_seq == 0u) {
        return;
    }

    s2cp_config_t effective;
    bool applied = false;

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        bool skip = false;
        if (g_has_remote_host_cfg) {
            if (sync->config_seq == g_remote_host_seq && sync->config_hash == g_remote_host_hash) {
                skip = true;
            } else if (sync->config_seq != g_remote_host_seq) {
                uint16_t forward_delta = (uint16_t)(sync->config_seq - g_remote_host_seq);
                if (forward_delta >= 0x8000u) {
                    skip = true;
                }
            }
        }
        if (!skip) {
            s2cp_config_t local_base = g_local_cfg_init ? g_local_cfg : g_cfg;
            s2cp_config_sanitize(&local_base);
            s2cp_config_t merged = local_base;
            s2cp_config_apply_host_gameplay(&merged, sync);
            g_remote_host_cfg        = merged;
            g_has_remote_host_cfg    = true;
            g_remote_host_seq        = sync->config_seq;
            g_remote_host_hash       = sync->config_hash;
            g_client_cfg_req_retries = 0u;

            effective = local_base;
            s2cp_config_copy_host_gameplay(&effective, &g_remote_host_cfg);
            g_cfg = effective;
            applied = true;
        }
        LeaveCriticalSection(&g_net_cs);
    } else {
        effective = g_cfg;
        s2cp_config_apply_host_gameplay(&effective, sync);
        g_remote_host_cfg     = effective;
        g_has_remote_host_cfg = true;
        g_remote_host_seq     = sync->config_seq;
        g_remote_host_hash    = sync->config_hash;
        g_cfg                 = effective;
        applied               = true;
    }

    if (applied) {
        s2cp_gameplay_apply_live_config(&effective);
        s2cp_net_apply_live_config(&effective);
        s2cp_log(1, "ConfigSync: applied host config via %s (seq=%u hash=0x%08X events=%d interval=%.1fs/%.1fs entry=%.1fs mimic=%u%% chaos=%.2f vanilla=%d kit=%.2f elite=%.2f plating=%d rival=%d)",
                 via_label ? via_label : "?",
                 (unsigned)sync->config_seq,
                 (unsigned)sync->config_hash,
                 effective.enable_event_director ? 1 : 0,
                 effective.event_interval_sec,
                 effective.chaos_event_interval_sec,
                 effective.event_entry_delay_sec,
                 (unsigned)effective.mimic_chest_chance_pct,
                 effective.chaos_scale,
                 effective.vanilla_balance ? 1 : 0,
                 effective.upgrade_kit_drop_scale,
                 effective.elite_power_scale,
                 effective.fix_shield_drone_plating ? 1 : 0,
                 effective.enable_rival_squad ? 1 : 0);
    }
}

static void encode_hex_lower(const uint8_t *src, size_t len, char *dst) {
    static const char kHex[] = "0123456789abcdef";
    for (size_t i = 0u; i < len; ++i) {
        dst[i * 2u]      = kHex[(src[i] >> 4) & 0x0Fu];
        dst[i * 2u + 1u] = kHex[src[i] & 0x0Fu];
    }
    dst[len * 2u] = '\0';
}

static int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static bool decode_lobby_cfg_hex(const char *str, s2cp_frame_t *out_frame) {
    if (!str || !out_frame) {
        return false;
    }
    size_t prefix_len = sizeof(S2CP_STEAM_LOBBY_CFG_PREFIX) - 1u;
    if (strncmp(str, S2CP_STEAM_LOBBY_CFG_PREFIX, prefix_len) != 0) {
        return false;
    }
    const char *hex = str + prefix_len;
    const size_t expected_wire_len = S2CP_HEADER_SIZE + S2CP_PAYLOAD_CONFIG_SYNC_LEN + S2CP_TRAILER_SIZE;
    if (strlen(hex) != expected_wire_len * 2u) {
        return false;
    }
    uint8_t wire[S2CP_MAX_FRAME_SIZE];
    for (size_t i = 0u; i < expected_wire_len; ++i) {
        int hi = hex_nibble(hex[i * 2u]);
        int lo = hex_nibble(hex[i * 2u + 1u]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        wire[i] = (uint8_t)((hi << 4) | lo);
    }
    if (s2cp_decode_frame(wire, expected_wire_len, out_frame) != S2CP_OK) {
        return false;
    }
    return out_frame->msg_type == S2CP_MSG_CONFIG_SYNC &&
           (out_frame->body.config_sync.flags & S2CP_CFG_SYNC_FLAG_AUTHORITATIVE) != 0u;
}

static void push_host_config_to_steam_lobby(const s2cp_config_t *host_cfg,
                                            uint16_t seq,
                                            Il2CppObject *opt_lobby_obj,
                                            bool force_msg_push) {
    if (!host_cfg) {
        return;
    }
    uint64_t steam_lobby_id = get_current_steam_lobby_id();
    if (steam_lobby_id == 0ULL) {
        return;
    }

    s2cp_steam_cfg_api_t api;
    resolve_steam_cfg_api(&api);
    if (!api.mm_get || !api.mm_set_data) {
        return;
    }

    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type = S2CP_MSG_CONFIG_SYNC;
    s2cp_config_extract_sync(host_cfg, seq, &frame.body.config_sync);

    uint8_t wire[S2CP_MAX_FRAME_SIZE];
    size_t wire_len = 0u;
    if (s2cp_encode_frame(&frame, wire, sizeof(wire), &wire_len) != S2CP_OK || wire_len == 0u) {
        return;
    }

    char hex_val[128];
    size_t prefix_len = sizeof(S2CP_STEAM_LOBBY_CFG_PREFIX) - 1u;
    memcpy(hex_val, S2CP_STEAM_LOBBY_CFG_PREFIX, prefix_len);
    encode_hex_lower(wire, wire_len, hex_val + prefix_len);

    uint64_t remote_ids[16];
    size_t remote_cnt = 0u;
    uint64_t peers_sig = s2cp_fnv1a_64_init();
    uint64_t my_steam = get_local_steam_id64(&api);

    Il2CppObject *lm = get_active_lobby_mgr_obj();
    Il2CppObject *lobby_obj = opt_lobby_obj;
    if (!lobby_obj && lm && g_off_lobby_mgr_lobby >= 0) {
        lobby_obj = read_obj_field(lm, g_off_lobby_mgr_lobby);
    }
    Il2CppObject *plist = get_lobby_participants_list(lm, lobby_obj);
    if (plist) {
        int32_t cnt = get_list_size(plist);
        for (int32_t i = 0; i < cnt && i < 16; ++i) {
            Il2CppObject *part = get_list_elem(plist, i);
            uint64_t sid = part ? extract_participant_steam_id(part) : 0ULL;
            if (sid != 0ULL && sid != my_steam && remote_cnt < 16u) {
                remote_ids[remote_cnt++] = sid;
                peers_sig = s2cp_fnv1a_64_update(peers_sig, &sid, sizeof(sid));
            }
        }
    }

    bool need_lobby_data = false;
    bool need_msg_push = false;
    uint32_t cfg_hash = frame.body.config_sync.config_hash;

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        if (g_last_pushed_lobby_id != steam_lobby_id ||
            g_last_pushed_seq != frame.body.config_sync.config_seq ||
            g_last_pushed_cfg_hash != cfg_hash) {
            need_lobby_data = true;
        }
        if (remote_cnt > 0u &&
            (force_msg_push || need_lobby_data || g_last_pushed_peers_sig != peers_sig)) {
            need_msg_push = true;
        }
        LeaveCriticalSection(&g_net_cs);
    } else {
        need_lobby_data = true;
        need_msg_push = force_msg_push && (remote_cnt > 0u);
    }

    if (need_lobby_data) {
        volatile uint8_t set_ok = 0u;
        volatile bool veh_ok = false;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            void *mm = api.mm_get();
            if (mm) {
                set_ok = api.mm_set_data(mm, steam_lobby_id, S2CP_STEAM_LOBBY_CFG_KEY, hex_val);
            }
            S2CP_VEH_END(&guard);
            veh_ok = true;
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "VEH caught fault in push_host_config_to_steam_lobby(SetLobbyData) (code=0x%08lX addr=0x%llX)",
                     (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        }
        if (veh_ok && set_ok != 0u) {
            if (g_net_cs_init) {
                EnterCriticalSection(&g_net_cs);
                g_last_pushed_lobby_id = steam_lobby_id;
                g_last_pushed_seq      = frame.body.config_sync.config_seq;
                g_last_pushed_cfg_hash = cfg_hash;
                LeaveCriticalSection(&g_net_cs);
            } else {
                g_last_pushed_lobby_id = steam_lobby_id;
                g_last_pushed_seq      = frame.body.config_sync.config_seq;
                g_last_pushed_cfg_hash = cfg_hash;
            }
            s2cp_log(1, "ConfigSync: published host config to Steam Lobby Data (lobby=%llu seq=%u hash=0x%08X)",
                     (unsigned long long)steam_lobby_id,
                     (unsigned)frame.body.config_sync.config_seq,
                     (unsigned)cfg_hash);
        } else {
            s2cp_log(1, "WARN: ConfigSync: SetLobbyData did not succeed (lobby=%llu seq=%u veh_ok=%d set_ok=%u)",
                     (unsigned long long)steam_lobby_id,
                     (unsigned)frame.body.config_sync.config_seq,
                     veh_ok ? 1 : 0, (unsigned)set_ok);
        }
    }

    if (need_msg_push && api.snm_get && api.snm_send && api.ident_set_id64) {
        volatile bool veh_ok = false;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            void *snm = api.snm_get();
            if (snm) {
                for (size_t i = 0u; i < remote_cnt; ++i) {
                    uint8_t identity[S2CP_STEAM_IDENTITY_BYTES];
                    memset(identity, 0, sizeof(identity));
                    api.ident_set_id64(identity, remote_ids[i]);
                    (void)api.snm_send(snm,
                                       identity,
                                       wire,
                                       (uint32_t)wire_len,
                                       S2CP_STEAM_SEND_RELIABLE,
                                       S2CP_STEAM_MSG_CFG_CHANNEL);
                }
            }
            S2CP_VEH_END(&guard);
            veh_ok = true;
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "VEH caught fault in push_host_config_to_steam_lobby(SendMessageToUser) (code=0x%08lX addr=0x%llX)",
                     (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        }
        if (veh_ok) {
            if (g_net_cs_init) {
                EnterCriticalSection(&g_net_cs);
                g_last_pushed_peers_sig = peers_sig;
                LeaveCriticalSection(&g_net_cs);
            } else {
                g_last_pushed_peers_sig = peers_sig;
            }
            s2cp_log(2, "ConfigSync: pushed host config to %zu lobby peer(s) via SteamNetworkingMessages ch=%d (seq=%u)",
                     remote_cnt, S2CP_STEAM_MSG_CFG_CHANNEL,
                     (unsigned)frame.body.config_sync.config_seq);
        }
    }
}

static void poll_steam_lobby_config_if_client(bool force_now, Il2CppObject *opt_lobby_obj) {
    if (!g_il2cpp.ready || s2cp_gameplay_is_in_active_run()) {
        return;
    }

    bool is_host = false;
    if (!detect_mp_lobby_state(opt_lobby_obj, &is_host) || is_host) {
        return;
    }

    uint64_t now_ms = s2cp_now_ms();
    bool has_remote = false;
    bool req_due = false;
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        if (!force_now && now_ms >= g_last_lobby_poll_ms &&
            (now_ms - g_last_lobby_poll_ms) < S2CP_STEAM_LOBBY_POLL_MS) {
            LeaveCriticalSection(&g_net_cs);
            return;
        }
        g_last_lobby_poll_ms = now_ms;
        has_remote = g_has_remote_host_cfg;
        if (force_now || (!has_remote && now_ms >= g_last_lobby_req_ms &&
                          (now_ms - g_last_lobby_req_ms) >= 2000ULL)) {
            g_last_lobby_req_ms = now_ms;
            req_due = true;
        }
        LeaveCriticalSection(&g_net_cs);
    }

    s2cp_steam_cfg_api_t api;
    resolve_steam_cfg_api(&api);

    uint64_t steam_lobby_id = get_current_steam_lobby_id();
    char lobby_val[160];
    lobby_val[0] = '\0';

    if (steam_lobby_id != 0ULL && api.mm_get && api.mm_get_data) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            void *mm = api.mm_get();
            if (mm) {
                const char *val = api.mm_get_data(mm, steam_lobby_id, S2CP_STEAM_LOBBY_CFG_KEY);
                if (val && s2cp_is_readable_ptr(val, 1u) && val[0] != '\0') {
                    snprintf(lobby_val, sizeof(lobby_val), "%s", val);
                } else if (req_due && api.mm_req_data) {
                    (void)api.mm_req_data(mm, steam_lobby_id);
                }
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "VEH caught fault in poll_steam_lobby_config_if_client(GetLobbyData) (code=0x%08lX addr=0x%llX)",
                     (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        }
    }

    if (lobby_val[0] != '\0') {
        s2cp_frame_t lf;
        if (decode_lobby_cfg_hex(lobby_val, &lf)) {
            apply_remote_config_sync_msg(&lf.body.config_sync, "SteamLobbyData");
        }
    }

    /* Also poll host -> client one-way fast push channel via SteamNetworkingMessages */
    if (api.snm_get && api.snm_recv && api.msg_release) {
        Il2CppObject *lm = get_active_lobby_mgr_obj();
        uint64_t leader_steam = get_lobby_leader_steam_id(lm, opt_lobby_obj);
        uint8_t copied_frames[4][S2CP_MAX_FRAME_SIZE];
        size_t copied_lens[4];
        size_t copied_cnt = 0u;

        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            void *snm = api.snm_get();
            if (snm) {
                if (leader_steam != 0ULL && api.snm_accept && api.ident_set_id64) {
                    uint8_t identity[S2CP_STEAM_IDENTITY_BYTES];
                    memset(identity, 0, sizeof(identity));
                    api.ident_set_id64(identity, leader_steam);
                    (void)api.snm_accept(snm, identity);
                }
                void *msgs[4];
                memset(msgs, 0, sizeof(msgs));
                int32_t n = api.snm_recv(snm, S2CP_STEAM_MSG_CFG_CHANNEL, msgs, 4);
                if (n < 0) n = 0;
                if (n > 4) n = 4;
                for (int32_t i = 0; i < n; ++i) {
                    uint8_t *msg = (uint8_t *)msgs[i];
                    if (!msg) continue;
                    if (s2cp_is_readable_ptr(msg, 16u)) {
                        const uint8_t *pdata = *(const uint8_t * const *)(msg + 0);
                        int32_t cb_size = *(const int32_t *)(msg + 8);
                        if (pdata &&
                            cb_size >= (int32_t)(S2CP_HEADER_SIZE + S2CP_PAYLOAD_CONFIG_SYNC_LEN + S2CP_TRAILER_SIZE) &&
                            cb_size <= (int32_t)S2CP_MAX_FRAME_SIZE &&
                            s2cp_is_readable_ptr(pdata, (size_t)cb_size) &&
                            s2cp_is_control_frame(pdata, (size_t)cb_size) &&
                            copied_cnt < 4u) {
                            memcpy(copied_frames[copied_cnt], pdata, (size_t)cb_size);
                            copied_lens[copied_cnt] = (size_t)cb_size;
                            copied_cnt++;
                        }
                    }
                    api.msg_release(msg);
                }
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "VEH caught fault in poll_steam_lobby_config_if_client(ReceiveMessagesOnChannel) (code=0x%08lX addr=0x%llX)",
                     (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        }

        for (size_t i = 0u; i < copied_cnt; ++i) {
            s2cp_frame_t mf;
            if (s2cp_decode_frame(copied_frames[i], copied_lens[i], &mf) == S2CP_OK &&
                mf.msg_type == S2CP_MSG_CONFIG_SYNC &&
                (mf.body.config_sync.flags & S2CP_CFG_SYNC_FLAG_AUTHORITATIVE) != 0u) {
                apply_remote_config_sync_msg(&mf.body.config_sync, "SteamNetworkingMessages");
            }
        }
    }
}

static void send_host_config_sync_targeted(Il2CppObject *target_session, int32_t target_conn_id) {
    s2cp_config_t host_cfg;
    uint16_t seq = 1u;

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        host_cfg = g_local_cfg_init ? g_local_cfg : g_cfg;
        seq = (g_host_config_seq == 0u) ? 1u : g_host_config_seq;
        LeaveCriticalSection(&g_net_cs);
    } else {
        host_cfg = g_cfg;
    }

    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type = S2CP_MSG_CONFIG_SYNC;
    s2cp_config_extract_sync(&host_cfg, seq, &frame.body.config_sync);
    (void)send_s2cp_frame_targeted(true, target_session, target_conn_id, &frame);
}

static void send_client_config_sync_request(void) {
    s2cp_frame_t req;
    memset(&req, 0, sizeof(req));
    req.msg_type                    = S2CP_MSG_CONFIG_SYNC;
    req.body.config_sync.config_seq = 0u;
    req.body.config_sync.flags      = S2CP_CFG_SYNC_FLAG_REQUEST;
    (void)send_s2cp_frame_via_transport(false, &req);
}

static void clear_remote_host_config_if_safe_outside_run(const char *reason) {
    if (s2cp_gameplay_is_in_active_run()) {
        return;
    }
    bool recon_idle = true;
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        recon_idle = (g_reconnect_fsm.state == S2CP_RECON_IDLE);
        LeaveCriticalSection(&g_net_cs);
    }
    if (!recon_idle) {
        return;
    }
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        g_lobby_role    = S2CP_LOBBY_ROLE_NONE;
        g_lobby_is_host = false;
        LeaveCriticalSection(&g_net_cs);
    } else {
        g_lobby_role    = S2CP_LOBBY_ROLE_NONE;
        g_lobby_is_host = false;
    }
    s2cp_log(2, "ConfigSync: cleanup outside active run (%s)", reason ? reason : "?");
    s2cp_net_clear_remote_host_config();
}

static void send_resync_request(uint32_t req_seq) {
    uint64_t now_ms = s2cp_now_ms();
    if (now_ms >= g_last_resync_req_ms && (now_ms - g_last_resync_req_ms) < 1000ULL) {
        return;
    }
    g_last_resync_req_ms = now_ms;

    s2cp_frame_t req;
    memset(&req, 0, sizeof(req));
    req.msg_type           = S2CP_MSG_RESYNC;
    req.body.resync.op     = S2CP_RESYNC_OP_REQUEST;
    req.body.resync.req_seq = req_seq;
    (void)send_s2cp_frame_via_transport(false, &req);
}

static void fill_resync_msg_from_snapshot(s2cp_resync_msg_t *rs,
                                          uint8_t op,
                                          uint32_t req_seq,
                                          const s2cp_resync_snapshot_t *snap) {
    memset(rs, 0, sizeof(*rs));
    rs->op                    = op;
    rs->flags                 = snap->flags;
    rs->difficulty_slot_count = snap->difficulty_slot_count;
    rs->reserved              = 0u;
    rs->floor_index           = snap->floor_index;
    rs->last_event_id         = snap->last_event_id;
    rs->req_seq               = req_seq;
    rs->server_tick           = snap->server_tick;
    rs->level_seed            = snap->level_seed;
    rs->director_elapsed_ms   = snap->director_elapsed_ms;
    rs->director_cooldown_ms  = snap->director_cooldown_ms;
    rs->last_event_seq        = snap->last_event_seq;
    rs->active_mod_mask_lo    = snap->active_mod_mask_lo;
    rs->active_mod_mask_hi    = snap->active_mod_mask_hi;
    rs->director_rng_state    = snap->director_rng_state;
    rs->kill_count_total      = snap->kill_count_total;
}

static void send_active_rival_event_targeted(Il2CppObject *target_session, int32_t target_conn_id) {
    s2cp_rival_event_t revt;
    if (s2cp_gameplay_export_active_rival_event(&revt)) {
        s2cp_frame_t rframe;
        memset(&rframe, 0, sizeof(rframe));
        rframe.msg_type         = S2CP_MSG_RIVAL_EVENT;
        rframe.body.rival_event = revt;
        (void)send_s2cp_frame_targeted(true, target_session, target_conn_id, &rframe);
    }
}

static void handle_host_resync_request(int32_t peer_id, const s2cp_resync_msg_t *req) {
    s2cp_resync_snapshot_t snap;
    if (!s2cp_gameplay_export_resync_state(&snap)) {
        return;
    }

    Il2CppObject *sess = find_server_session_by_conn(g_active_net_server, peer_id);

    /* Check if missed events (req_seq, snap.last_event_seq] are all in the 16-entry ring */
    s2cp_event_trigger_t replay_buf[S2CP_EVENT_RING_CAP];
    size_t replay_count = 0u;
    bool can_replay = false;

    if (snap.last_event_seq > req->req_seq &&
        (snap.last_event_seq - req->req_seq) <= S2CP_EVENT_RING_CAP &&
        (req->level_seed == 0u || req->level_seed == snap.level_seed)) {
        bool cs_locked = net_cs_enter_if_init();
        uint32_t expected_next = req->req_seq + 1u;
        while (expected_next <= snap.last_event_seq && replay_count < S2CP_EVENT_RING_CAP) {
            bool found = false;
            for (size_t i = 0u; i < g_host_event_ring_count; ++i) {
                if (g_host_event_ring[i].event_seq == expected_next) {
                    replay_buf[replay_count++] = g_host_event_ring[i];
                    found = true;
                    break;
                }
            }
            if (!found) {
                replay_count = 0u;
                break;
            }
            expected_next++;
        }
        can_replay = (expected_next > snap.last_event_seq && replay_count > 0u);
        net_cs_leave_if_init(cs_locked);
    } else if (req->req_seq >= snap.last_event_seq && g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        s2cp_replay_backoff_t *bo = get_peer_replay_backoff_locked(peer_id);
        s2cp_replay_backoff_reset(bo);
        LeaveCriticalSection(&g_net_cs);
    }

    if (can_replay) {
        bool allow = true;
        uint32_t delay_ms = 0u;
        if (g_net_cs_init) {
            EnterCriticalSection(&g_net_cs);
            s2cp_replay_backoff_t *bo = get_peer_replay_backoff_locked(peer_id);
            allow = s2cp_replay_backoff_allow(bo, req->req_seq, snap.last_event_seq,
                                              s2cp_now_ms(), &delay_ms);
            LeaveCriticalSection(&g_net_cs);
        }
        if (!allow) {
            s2cp_log(2, "R1 Suppressed duplicate EVENT_REPLAY burst (peer=%d req_seq=%u host_seq=%u next_delay_ms=%u)",
                     peer_id, (unsigned)req->req_seq, (unsigned)snap.last_event_seq, (unsigned)delay_ms);
            return;
        }

        s2cp_frame_t rframe;
        memset(&rframe, 0, sizeof(rframe));
        rframe.msg_type = S2CP_MSG_RESYNC;
        fill_resync_msg_from_snapshot(&rframe.body.resync, S2CP_RESYNC_OP_EVENT_REPLAY, req->req_seq, &snap);
        (void)send_s2cp_frame_targeted(true, sess, peer_id, &rframe);

        for (size_t i = 0u; i < replay_count; ++i) {
            s2cp_frame_t evf;
            memset(&evf, 0, sizeof(evf));
            evf.msg_type = S2CP_MSG_EVENT_TRIGGER;
            evf.body.event_trigger = replay_buf[i];
            (void)send_s2cp_frame_targeted(true, sess, peer_id, &evf);
        }
        s2cp_log(1, "R6 Host sent EVENT_REPLAY (%zu events, seq %u..%u) to peer=%d",
                 replay_count, (unsigned)(req->req_seq + 1u), (unsigned)snap.last_event_seq, peer_id);
        return;
    }

    /* Fallback: send full authoritative SNAPSHOT */
    s2cp_frame_t sframe;
    memset(&sframe, 0, sizeof(sframe));
    sframe.msg_type = S2CP_MSG_RESYNC;
    fill_resync_msg_from_snapshot(&sframe.body.resync, S2CP_RESYNC_OP_SNAPSHOT, req->req_seq, &snap);
    (void)send_s2cp_frame_targeted(true, sess, peer_id, &sframe);
    send_active_rival_event_targeted(sess, peer_id);
    send_host_config_sync_targeted(sess, peer_id);
    s2cp_log(1, "R7 Host sent SNAPSHOT resync (tick=%u seed=%u seq=%u slots=%u) to peer=%d",
             (unsigned)snap.server_tick, (unsigned)snap.level_seed,
             (unsigned)snap.last_event_seq, (unsigned)snap.difficulty_slot_count, peer_id);
}

static void handle_s2cp_frame(bool received_on_server, int32_t peer_id, const uint8_t *buf, size_t len) {
    s2cp_frame_t frame;
    s2cp_status_t st = s2cp_decode_frame(buf, len, &frame);
    if (st != S2CP_OK) {
        s2cp_log(1, "Rejected malformed S2CP 0xF9 frame from peer %d (%s)", peer_id, s2cp_status_str(st));
        return;
    }

    uint64_t now_ms = s2cp_now_ms();

    switch (frame.msg_type) {
        case S2CP_MSG_HANDSHAKE: {
            s2cp_handshake_t local_hs;
            memset(&local_hs, 0, sizeof(local_hs));
            local_hs.proto_ver  = S2CP_PROTOCOL_VERSION;
            local_hs.platform   = g_local_platform;
            local_hs.mod_hash   = g_mod_hash;
            local_hs.depot_hash = g_depot_hash;
            local_hs.game_build = g_game_build;
            s2cp_handshake_compat_t compat = s2cp_validate_handshake(&local_hs, &frame.body.handshake);

            if (received_on_server) {
                bool cs_locked = net_cs_enter_if_init();
                s2cp_peer_slot_t *ps = s2cp_peer_table_upsert_active(
                    &g_peer_table, peer_id, 0ULL, 0ULL, 0ULL, now_ms);
                if (ps) {
                    ps->capabilities  = frame.body.handshake.flags;
                    ps->session_nonce = frame.body.handshake.session_nonce;
                }
                net_cs_leave_if_init(cs_locked);
            } else {
                g_remote_host_caps = frame.body.handshake.flags;
            }

            s2cp_log(1, "S2CP Handshake peer=%d platform=%s caps=0x%02X build=%u compat=%d (local=%s, localDepot=0x%08X, remoteDepot=0x%08X)",
                     peer_id,
                     s2cp_platform_name(frame.body.handshake.platform),
                     (unsigned)frame.body.handshake.flags,
                     (unsigned)frame.body.handshake.game_build,
                     (int)compat,
                     s2cp_platform_name(g_local_platform),
                     (unsigned)g_depot_hash,
                     (unsigned)frame.body.handshake.depot_hash);
            if (compat == S2CP_COMPAT_DEPOT_HASH_MISMATCH) {
                s2cp_log(1, "WARN: Depot 777001_1001 hash mismatch with peer=%d (local=0x%08X != remote=0x%08X) - reinstall identical S2CoopPlus pack on both peers",
                         peer_id,
                         (unsigned)g_depot_hash,
                         (unsigned)frame.body.handshake.depot_hash);
            }
            if (received_on_server) {
                Il2CppObject *sess = find_server_session_by_conn(g_active_net_server, peer_id);
                send_local_handshake(true, sess, peer_id);
                send_host_config_sync_targeted(sess, peer_id);
            }
            break;
        }
        case S2CP_MSG_HEARTBEAT: {
            const s2cp_heartbeat_t *hb = &frame.body.heartbeat;
            if ((hb->flags & S2CP_HB_FLAG_PONG) != 0u) {
                bool cs_locked = net_cs_enter_if_init();
                (void)s2cp_rtt_tracker_on_pong(&g_rtt_tracker, hb->seq, hb->timestamp_ms, now_ms);
                if (received_on_server) {
                    s2cp_peer_slot_t *ps = s2cp_peer_table_find_by_conn(&g_peer_table, peer_id);
                    if (ps) {
                        ps->last_rx_ms  = now_ms;
                        ps->last_hb_seq = hb->seq;
                        ps->rtt_ms      = g_rtt_tracker.rtt_ms;
                        ps->jitter_ms   = g_rtt_tracker.jitter_ms;
                    }
                }
                net_cs_leave_if_init(cs_locked);
            }
            if (!received_on_server && (hb->flags & S2CP_HB_FLAG_REJOIN_OK) != 0u) {
                bool cs_locked = net_cs_enter_if_init();
                s2cp_reconnect_on_connected(&g_reconnect_fsm, now_ms);
                s2cp_p2p_policy_on_connected(&g_client_policy, now_ms);
                s2cp_keepalive_filter_on_keepalive_ok(&g_keepalive_filter);
                net_cs_leave_if_init(cs_locked);
                s2cp_log(1, "R7 Client received REJOIN_OK from host (seq=%u)", (unsigned)hb->seq);
            }
            if ((hb->flags & S2CP_HB_FLAG_PING) != 0u) {
                s2cp_frame_t pong;
                memset(&pong, 0, sizeof(pong));
                pong.msg_type                   = S2CP_MSG_HEARTBEAT;
                pong.body.heartbeat.seq         = hb->seq;
                pong.body.heartbeat.timestamp_ms = hb->timestamp_ms;
                bool cs_locked = net_cs_enter_if_init();
                pong.body.heartbeat.rtt_ms      = g_rtt_tracker.rtt_ms;
                uint32_t pong_flags             = S2CP_HB_FLAG_PONG;
                if (received_on_server && s2cp_peer_table_has_grace_peers(&g_peer_table)) {
                    pong_flags |= S2CP_HB_FLAG_HOST_GRACE;
                }
                net_cs_leave_if_init(cs_locked);
                pong.body.heartbeat.flags       = pong_flags;
                Il2CppObject *sess = received_on_server ? find_server_session_by_conn(g_active_net_server, peer_id) : NULL;
                (void)send_s2cp_frame_targeted(received_on_server, sess, peer_id, &pong);
            }
            s2cp_log(3, "S2CP Heartbeat peer=%d seq=%u rtt=%ums flags=0x%X",
                     peer_id, (unsigned)hb->seq, (unsigned)hb->rtt_ms, (unsigned)hb->flags);
            break;
        }
        case S2CP_MSG_EVENT_TRIGGER: {
            if (!received_on_server) {
                uint32_t prev_seq = g_client_last_event_seq;
                s2cp_replay_status_t rstat = s2cp_anti_replay_check(
                    &g_client_last_event_seq, &g_client_replay_bitmap64, frame.body.event_trigger.event_seq);
                if (rstat == S2CP_REPLAY_DUPLICATE || rstat == S2CP_REPLAY_INVALID) {
                    s2cp_log(3, "R6 Anti-replay dropped duplicate/invalid EventTrigger seq=%u",
                             (unsigned)frame.body.event_trigger.event_seq);
                    break;
                }
                if (rstat == S2CP_REPLAY_GAP) {
                    s2cp_log(1, "R6 EventTrigger gap detected (prev=%u incoming=%u) -> requesting RESYNC",
                             (unsigned)prev_seq, (unsigned)frame.body.event_trigger.event_seq);
                    send_resync_request(prev_seq);
                }
                s2cp_log(2, "S2CP EventTrigger received from host: event_id=%u seq=%u tick=%u",
                         (unsigned)frame.body.event_trigger.event_id,
                         (unsigned)frame.body.event_trigger.event_seq,
                         (unsigned)frame.body.event_trigger.tick);
                s2cp_gameplay_on_remote_event(&frame.body.event_trigger);
            }
            break;
        }
        case S2CP_MSG_STATE_CHECKSUM: {
            if (!received_on_server) {
                s2cp_gameplay_on_desync_reconcile(&frame.body.state_checksum);
                uint32_t seq = 0u;
                bool mismatched = s2cp_gameplay_consume_desync_reconcile(&seq);
                bool send_req = false;
                uint32_t streak = 0u;
                uint32_t thresh = 2u;
                bool cs_locked = net_cs_enter_if_init();
                thresh = (g_desync_filter.threshold > 0u) ? g_desync_filter.threshold : 2u;
                if (mismatched) {
                    g_desync_filter.consecutive_mismatches++;
                    g_desync_filter.total_mismatches++;
                    streak = g_desync_filter.consecutive_mismatches;
                    if (streak >= thresh) {
                        g_desync_filter.total_reconciles++;
                        send_req = true;
                    }
                } else {
                    g_desync_filter.consecutive_mismatches = 0u;
                }
                net_cs_leave_if_init(cs_locked);

                if (send_req) {
                    s2cp_log(1, "N6 Confirmed desync (%u/%u) -> sending RESYNC(REQUEST, seq=%u)",
                             (unsigned)streak, (unsigned)thresh, (unsigned)seq);
                    send_resync_request(seq);
                } else if (mismatched) {
                    s2cp_log(2, "N6 Transient checksum mismatch (%u/%u); waiting for confirmation",
                             (unsigned)streak, (unsigned)thresh);
                }
            }
            break;
        }
        case S2CP_MSG_RESYNC: {
            const s2cp_resync_msg_t *rs = &frame.body.resync;
            if (received_on_server && rs->op == (uint8_t)S2CP_RESYNC_OP_REQUEST) {
                handle_host_resync_request(peer_id, rs);
            } else if (!received_on_server && rs->op == (uint8_t)S2CP_RESYNC_OP_SNAPSHOT) {
                s2cp_resync_snapshot_t snap;
                memset(&snap, 0, sizeof(snap));
                snap.server_tick           = rs->server_tick;
                snap.level_seed            = rs->level_seed;
                snap.floor_index           = rs->floor_index;
                snap.difficulty_slot_count = rs->difficulty_slot_count;
                snap.flags                 = rs->flags;
                snap.director_elapsed_ms   = rs->director_elapsed_ms;
                snap.director_cooldown_ms  = rs->director_cooldown_ms;
                snap.last_event_seq        = rs->last_event_seq;
                snap.last_event_id         = rs->last_event_id;
                snap.reserved              = 0u;
                snap.active_mod_mask_lo    = rs->active_mod_mask_lo;
                snap.active_mod_mask_hi    = rs->active_mod_mask_hi;
                snap.director_rng_state    = rs->director_rng_state;
                snap.kill_count_total      = rs->kill_count_total;

                (void)s2cp_gameplay_apply_resync_state(&snap);
                g_client_last_event_seq  = snap.last_event_seq;
                g_client_replay_bitmap64 = (snap.last_event_seq > 0u) ? 1ULL : 0ULL;

                bool cs_locked = net_cs_enter_if_init();
                s2cp_reconnect_on_connected(&g_reconnect_fsm, now_ms);
                s2cp_reconnect_on_loading_screen_hide(&g_reconnect_fsm);
                s2cp_desync_filter_init(&g_desync_filter, 2u);
                net_cs_leave_if_init(cs_locked);
            } else if (!received_on_server && rs->op == (uint8_t)S2CP_RESYNC_OP_EVENT_REPLAY) {
                s2cp_log(2, "R6 Client receiving EVENT_REPLAY stream (req_seq=%u -> host_seq=%u)",
                         (unsigned)rs->req_seq, (unsigned)rs->last_event_seq);
            }
            break;
        }
        case S2CP_MSG_CHEST_EVENT: {
            if (!received_on_server) {
                s2cp_gameplay_on_remote_chest_event(&frame.body.chest_event);
            }
            break;
        }
        case S2CP_MSG_RIVAL_EVENT: {
            if (!received_on_server) {
                s2cp_gameplay_on_remote_rival_event(&frame.body.rival_event);
            }
            break;
        }
        case S2CP_MSG_CONFIG_SYNC: {
            const s2cp_config_sync_t *cs = &frame.body.config_sync;
            if (received_on_server && (cs->flags & S2CP_CFG_SYNC_FLAG_REQUEST) != 0u) {
                Il2CppObject *sess = find_server_session_by_conn(g_active_net_server, peer_id);
                send_host_config_sync_targeted(sess, peer_id);
                s2cp_log(2, "ConfigSync: responded to client REQUEST from peer=%d", peer_id);
            } else if (!received_on_server && (cs->flags & S2CP_CFG_SYNC_FLAG_AUTHORITATIVE) != 0u) {
                apply_remote_config_sync_msg(cs, "P2P");
            }
            break;
        }
        default:
            break;
    }
}

/* ---------------- Lock-Free Deferred Serialization Replay ---------------- */

static bool try_replay_deferred_cb(const s2cp_defer_entry_t *entry,
                                   s2cp_defer_aux_t *aux) {
    if (!entry || !aux || !aux->used || !g_il2cpp.gchandle_get_target) {
        return true;
    }

    Il2CppObject *mgr  = aux->gc_obj_handle  ? safe_net_gchandle_get_target(aux->gc_obj_handle)  : NULL;
    Il2CppObject *arg1 = aux->gc_arg1_handle ? safe_net_gchandle_get_target(aux->gc_arg1_handle) : NULL;
    Il2CppObject *arg2 = aux->gc_arg2_handle ? safe_net_gchandle_get_target(aux->gc_arg2_handle) : NULL;

    if (!mgr || !s2cp_is_readable_ptr(mgr, 16u)) {
        free_defer_aux_handles(aux);
        return true;
    }

    bool ok = false;
    bool threw = false;

    switch ((s2cp_defer_kind_t)entry->kind) {
        case S2CP_DEFER_PICKUP_DEFAULT:
            if (arg1 && g_mi_pickup_def) {
                int32_t eid = -1;
                if (g_off_def_cre_eid >= 0 && g_off_pickup_cli_active >= 0 &&
                    read_i32_field(arg1, g_off_def_cre_eid, &eid) && eid > 0 &&
                    dict_contains_int_key(read_obj_field(mgr, g_off_pickup_cli_active), eid)) {
                    ok = true;
                } else {
                    void *args[1] = { arg1 };
                    ok = invoke_n4_guarded(g_mi_pickup_def, mgr, args, &threw);
                }
            }
            break;
        case S2CP_DEFER_PICKUP_WEAPON:
            if (arg1 && g_mi_pickup_wep) {
                int32_t eid = -1;
                if (g_off_wep_cre_eid >= 0 && g_off_pickup_cli_active >= 0 &&
                    read_i32_field(arg1, g_off_wep_cre_eid, &eid) && eid > 0 &&
                    dict_contains_int_key(read_obj_field(mgr, g_off_pickup_cli_active), eid)) {
                    ok = true;
                } else {
                    void *args[1] = { arg1 };
                    ok = invoke_n4_guarded(g_mi_pickup_wep, mgr, args, &threw);
                }
            }
            break;
        case S2CP_DEFER_ACTION_TRIGGER:
            if (arg1 && g_mi_act_trig) {
                void *args[2] = { arg1, arg2 };
                ok = invoke_n4_guarded(g_mi_act_trig, mgr, args, &threw);
            }
            break;
        case S2CP_DEFER_SHOP_INIT:
            if (g_mi_shop_init) {
                if (!shop_creation_id_exists(mgr, aux->int_arg)) {
                    ok = false;
                } else {
                    int32_t pid = aux->int_arg;
                    void *args[1] = { &pid };
                    ok = invoke_n4_guarded(g_mi_shop_init, mgr, args, &threw);
                }
            }
            break;
        case S2CP_DEFER_ACTION_CREATE:
            if (arg1 && g_mi_act_create) {
                void *args[2] = { arg1, arg2 };
                ok = invoke_n4_guarded(g_mi_act_create, mgr, args, &threw);
            }
            break;
        default:
            ok = true;
            break;
    }

    if (ok) {
        free_defer_aux_handles(aux);
        return true;
    }
    return false;
}

static void drain_deferred_queue(void) {
    if (!g_net_cs_init) return;
    s2cp_defer_entry_t batch[32];
    s2cp_defer_aux_t local_aux[32];
    uint32_t tick = (uint32_t)InterlockedCompareExchange(&g_current_tick, 0, 0);
    uint64_t now_ms = s2cp_now_ms();
    uint32_t epoch = 0u;

    memset(local_aux, 0, sizeof(local_aux));

    EnterCriticalSection(&g_net_cs);
    epoch = g_defer_epoch;
    size_t popped = s2cp_defer_pop_ready_batch(
        &g_defer_queue, tick, now_ms, batch, 32u, on_defer_expire_cb, NULL);
    for (size_t i = 0u; i < popped; ++i) {
        uint32_t idx = batch[i].aux_data;
        if (idx != 0u && idx < S2CP_DEFER_AUX_CAP && g_defer_aux[idx].used) {
            local_aux[i] = g_defer_aux[idx];
            memset(&g_defer_aux[idx], 0, sizeof(g_defer_aux[idx]));
        }
        batch[i].aux_data = 0u;
    }
    LeaveCriticalSection(&g_net_cs);

    if (popped == 0u) return;

    bool succeeded[32];
    size_t replayed = 0u;
    for (size_t i = 0u; i < popped; ++i) {
        succeeded[i] = try_replay_deferred_cb(&batch[i], &local_aux[i]);
        if (succeeded[i]) replayed++;
    }

    EnterCriticalSection(&g_net_cs);
    bool same_epoch = (g_defer_epoch == epoch);
    if (same_epoch) {
        g_defer_queue.stats.drained_total += replayed;
    }
    for (size_t i = 0u; i < popped; ++i) {
        if (!succeeded[i]) {
            if (same_epoch) {
                uint32_t new_aux = alloc_defer_aux_copy(&local_aux[i]);
                if (new_aux != 0u) {
                    batch[i].aux_data = new_aux;
                    if (s2cp_defer_requeue_entry(&g_defer_queue, &batch[i], on_defer_expire_cb, NULL) < 0) {
                        free_defer_aux(new_aux);
                    }
                } else {
                    free_defer_aux_handles(&local_aux[i]);
                }
            } else {
                free_defer_aux_handles(&local_aux[i]);
            }
        }
    }
    size_t remaining = g_defer_queue.stats.active_count;
    LeaveCriticalSection(&g_net_cs);

    if (replayed > 0u) {
        s2cp_log(2, "Deferred serialization replayed %zu item(s) cleanly (remaining=%zu)",
                 replayed, remaining);
    }
}

/* ---------------- R7 Bookmark, Recovery & Cleanup Helpers ---------------- */

static void capture_bookmark_from_lobby_info(Il2CppObject *lobby_obj, const char *password) {
    if (!lobby_obj || !s2cp_is_readable_ptr(lobby_obj, 32u)) return;
    Il2CppClass *cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(lobby_obj) : NULL;
    if (!cls) return;

    char lobby_id_str[64];
    lobby_id_str[0] = '\0';
    uint64_t host_steam = 0ULL;

    const MethodInfo *mi_get_id = s2cp_il2cpp_find_method(cls, "get_LobbyID", 0);
    if (!mi_get_id) mi_get_id = s2cp_il2cpp_find_method(cls, "get_LobbyGuid", 0);
    if (mi_get_id) {
        bool ok = false;
        Il2CppObject *id_obj = s2cp_il2cpp_invoke_safe(mi_get_id, lobby_obj, NULL, &ok);
        if (ok && id_obj && s2cp_is_readable_ptr(id_obj, 24u)) {
            Il2CppClass *id_cls = g_il2cpp.object_get_class ? g_il2cpp.object_get_class(id_obj) : NULL;
            const char *id_name = (id_cls && g_il2cpp.class_get_name) ? g_il2cpp.class_get_name(id_cls) : NULL;
            if (id_name && strcmp(id_name, "String") == 0) {
                il2cpp_string_to_utf8((Il2CppString *)id_obj, lobby_id_str, sizeof(lobby_id_str));
            } else if (g_il2cpp.object_unbox) {
                uint8_t guid_bytes[16];
                volatile bool got_guid = false;
                s2cp_veh_guard_t guard;
                if (S2CP_VEH_TRY(&guard)) {
                    void *ub = g_il2cpp.object_unbox(id_obj);
                    if (ub && s2cp_is_readable_ptr(ub, 16u)) {
                        memcpy(guid_bytes, ub, 16u);
                        got_guid = true;
                    }
                    S2CP_VEH_END(&guard);
                } else {
                    S2CP_VEH_END(&guard);
                }
                if (got_guid) {
                    format_guid_uuid_str(guid_bytes, lobby_id_str, sizeof(lobby_id_str));
                }
            }
        }
    }

    const MethodInfo *mi_parts = s2cp_il2cpp_find_method(cls, "get_LobbyParticipants", 0);
    if (mi_parts) {
        bool ok = false;
        Il2CppObject *plist = s2cp_il2cpp_invoke_safe(mi_parts, lobby_obj, NULL, &ok);
        if (ok && plist && s2cp_is_readable_ptr(plist, 32u)) {
            ensure_list_offsets(plist);
            if (g_off_list_items >= 0 && g_off_list_size >= 0) {
                Il2CppArray *arr = (Il2CppArray *)read_obj_field(plist, g_off_list_items);
                int32_t cnt = 0;
                if (arr && read_i32_field(plist, g_off_list_size, &cnt) && cnt > 0) {
                    uint32_t cap = 0u;
                    Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
                    uint32_t limit = ((uint32_t)cnt < cap) ? (uint32_t)cnt : cap;
                    for (uint32_t i = 0u; elems && i < limit; ++i) {
                        Il2CppObject *part = elems[i];
                        if (!part || !s2cp_is_readable_ptr(part, 32u)) continue;
                        Il2CppClass *pcls = g_il2cpp.object_get_class(part);
                        const MethodInfo *mi_ldr = pcls ? s2cp_il2cpp_find_method(pcls, "get_Leader", 0) : NULL;
                        const MethodInfo *mi_sid = pcls ? s2cp_il2cpp_find_method(pcls, "get_SteamId", 0) : NULL;
                        bool is_leader = false;
                        if (mi_ldr) {
                            bool lok = false;
                            Il2CppObject *lres = s2cp_il2cpp_invoke_safe(mi_ldr, part, NULL, &lok);
                            if (lok && lres && g_il2cpp.object_unbox) {
                                uint8_t *b = (uint8_t *)g_il2cpp.object_unbox(lres);
                                is_leader = (b && *b != 0u);
                            }
                        }
                        if (is_leader && mi_sid) {
                            bool sok = false;
                            Il2CppObject *sres = s2cp_il2cpp_invoke_safe(mi_sid, part, NULL, &sok);
                            if (sok && sres && s2cp_is_readable_ptr(sres, 24u)) {
                                uint32_t slen = 0u;
                                const uint8_t *sdata = s2cp_il2cpp_get_array_data((Il2CppArray *)sres, &slen);
                                if (sdata && slen >= 8u && s2cp_is_readable_ptr(sdata, 8u)) {
                                    uint8_t sbytes[8];
                                    volatile bool got_steam = false;
                                    s2cp_veh_guard_t guard;
                                    if (S2CP_VEH_TRY(&guard)) {
                                        memcpy(sbytes, sdata, 8u);
                                        got_steam = true;
                                        S2CP_VEH_END(&guard);
                                    } else {
                                        S2CP_VEH_END(&guard);
                                    }
                                    if (got_steam) {
                                        uint64_t sid = s2cp_read_u64_le(sbytes);
                                        if (sid != 0ULL) host_steam = sid;
                                    }
                                }
                            }
                            break;
                        }
                    }
                }
            }
        }
    }

    bool cs_locked = net_cs_enter_if_init();
    s2cp_reconnect_bookmark_save(&g_reconnect_fsm, false, host_steam, 0ULL,
                                 lobby_id_str, password, NULL, 0ULL, s2cp_now_ms());
    net_cs_leave_if_init(cs_locked);
}

static void leave_platform_and_ffg_lobby(Il2CppObject *lobby_mgr) {
    if (lobby_mgr && g_mi_lobby_leave_ffg) {
        void *args[1] = { NULL };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_lobby_leave_ffg, lobby_mgr, args, &ok);
    }
    Il2CppObject *plat_mgr = get_fw_static_obj(g_fld_fw_platform_mgr);
    if (plat_mgr && s2cp_is_readable_ptr(plat_mgr, 32u) && g_il2cpp.object_get_class) {
        Il2CppClass *pcls = g_il2cpp.object_get_class(plat_mgr);
        const MethodInfo *mi_leave_plat = pcls ? s2cp_il2cpp_find_method(pcls, "LeavePlatformLobby", 0) : NULL;
        if (mi_leave_plat) {
            bool ok = false;
            (void)s2cp_il2cpp_invoke_safe(mi_leave_plat, plat_mgr, NULL, &ok);
        }
    }
}

static void perform_clean_client_teardown_once(void) {
    bool cs_locked = net_cs_enter_if_init();
    if (g_reconnect_fsm.clean_teardown_done) {
        net_cs_leave_if_init(cs_locked);
        return;
    }
    g_reconnect_fsm.clean_teardown_done = true;
    s2cp_reconnect_on_loading_screen_hide(&g_reconnect_fsm);
    net_cs_leave_if_init(cs_locked);

    if (g_mi_fw_get_campaign && g_mi_campaign_end_2) {
        bool ok = false;
        Il2CppObject *camp = s2cp_il2cpp_invoke_safe(g_mi_fw_get_campaign, NULL, NULL, &ok);
        if (ok && camp && s2cp_is_readable_ptr(camp, 32u)) {
            uint8_t delayed = 0u;
            int32_t reason  = 4; /* CampaignEndReason.Disconnect */
            void *args[2] = { &delayed, &reason };
            (void)s2cp_il2cpp_invoke_safe(g_mi_campaign_end_2, camp, args, &ok);
        }
    }

    Il2CppObject *lsm = get_loading_screen_mgr();
    if (lsm && g_mi_loading_disable) {
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_loading_disable, lsm, NULL, &ok);
    }

    Il2CppObject *lm = g_active_lobby_mgr ? g_active_lobby_mgr : get_fw_static_obj(g_fld_fw_lobby_mgr);
    if (lm && s2cp_is_readable_ptr(lm, 32u)) {
        write_i32_field(lm, g_off_lobby_mgr_state, 0);
        write_obj_field(lm, g_off_lobby_mgr_lobby, NULL);
        leave_platform_and_ffg_lobby(lm);
    }

    if (g_active_net_client && orig_cli_disconn) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_cli_disconn(g_active_net_client, NULL);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        g_lobby_role    = S2CP_LOBBY_ROLE_NONE;
        g_lobby_is_host = false;
        LeaveCriticalSection(&g_net_cs);
    } else {
        g_lobby_role    = S2CP_LOBBY_ROLE_NONE;
        g_lobby_is_host = false;
    }
    s2cp_net_clear_remote_host_config();

    s2cp_log(1, "R7 Clean disconnect teardown completed; rejoin bookmark preserved");
}

static void purge_server_transport_handles(Il2CppObject *srv_conn, int32_t old_conn_id) {
    if (!srv_conn || old_conn_id < 0 || !s2cp_is_readable_ptr(srv_conn, 64u)) return;
    int32_t dicts[3] = { g_off_srv_connections, g_off_srv_conn_steam_ids, g_off_srv_reliable_states };
    for (int d = 0; d < 3; ++d) {
        Il2CppObject *dict = read_obj_field(srv_conn, dicts[d]);
        if (!dict || !s2cp_is_readable_ptr(dict, 32u) || !g_il2cpp.object_get_class) continue;
        Il2CppClass *dcls = g_il2cpp.object_get_class(dict);
        const MethodInfo *mi_rem = dcls ? s2cp_il2cpp_find_method(dcls, "Remove", 1) : NULL;
        if (mi_rem) {
            int32_t key = old_conn_id;
            void *args[1] = { &key };
            bool ok = false;
            (void)s2cp_il2cpp_invoke_safe(mi_rem, dict, args, &ok);
        }
    }
}

static void clear_acked_sets_on_session(Il2CppObject *sess) {
    if (!sess || !s2cp_is_readable_ptr(sess, 64u) || !g_il2cpp.object_get_class) return;
    int32_t offs[5] = {
        g_off_sess_acked_created,
        g_off_sess_acked_removed,
        g_off_sess_acked_wep,
        g_off_sess_acked_act_create,
        g_off_sess_acked_act_rem
    };
    for (int i = 0; i < 5; ++i) {
        Il2CppObject *coll = read_obj_field(sess, offs[i]);
        if (!coll || !s2cp_is_readable_ptr(coll, 24u)) continue;
        Il2CppClass *cls = g_il2cpp.object_get_class(coll);
        const MethodInfo *mi_clr = cls ? s2cp_il2cpp_find_method(cls, "Clear", 0) : NULL;
        if (mi_clr) {
            bool ok = false;
            (void)s2cp_il2cpp_invoke_safe(mi_clr, coll, NULL, &ok);
        }
    }
}

static Il2CppObject *find_grace_session_by_hash(Il2CppObject *srv_mgr,
                                                Il2CppObject *keep_sess,
                                                uint64_t b_hash,
                                                uint64_t g_hash) {
    if (!srv_mgr || g_off_netsrv_players < 0 || (b_hash == 0ULL && g_hash == 0ULL)) return NULL;
    Il2CppObject *players = read_obj_field(srv_mgr, g_off_netsrv_players);
    if (!players || !s2cp_is_readable_ptr(players, 32u)) return NULL;
    ensure_list_offsets(players);
    if (g_off_list_items < 0 || g_off_list_size < 0) return NULL;

    Il2CppArray *arr = (Il2CppArray *)read_obj_field(players, g_off_list_items);
    int32_t size = 0;
    if (!arr || !read_i32_field(players, g_off_list_size, &size) || size <= 0) return NULL;
    uint32_t cap = 0u;
    Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
    if (!elems) return NULL;
    uint32_t limit = ((uint32_t)size < cap) ? (uint32_t)size : cap;

    for (uint32_t i = 0u; i < limit; ++i) {
        Il2CppObject *s = elems[i];
        if (!s || s == keep_sess || !s2cp_is_readable_ptr(s, 64u)) continue;
        int32_t cid = 0;
        if (!read_i32_field(s, g_off_sess_conn_id, &cid) || cid >= 0) continue;
        uint64_t sb = read_guid_hash_field(s, g_off_sess_backend_guid);
        uint64_t sg = read_participant_guid_hash(s);
        if ((b_hash != 0ULL && sb == b_hash) || (g_hash != 0ULL && sg == g_hash)) {
            return s;
        }
    }
    return NULL;
}

static void remove_stale_grace_sessions(Il2CppObject *srv_mgr, Il2CppObject *keep_sess, uint64_t b_hash, uint64_t g_hash) {
    if (!srv_mgr || g_off_netsrv_players < 0) return;
    Il2CppObject *players = read_obj_field(srv_mgr, g_off_netsrv_players);
    if (!players || !s2cp_is_readable_ptr(players, 32u) || !g_il2cpp.object_get_class) return;
    ensure_list_offsets(players);
    if (g_off_list_items < 0 || g_off_list_size < 0) return;

    Il2CppArray *arr = (Il2CppArray *)read_obj_field(players, g_off_list_items);
    int32_t size = 0;
    if (!arr || !read_i32_field(players, g_off_list_size, &size) || size <= 0) return;
    uint32_t cap = 0u;
    Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
    if (!elems) return;

    Il2CppClass *lcls = g_il2cpp.object_get_class(players);
    const MethodInfo *mi_rem = lcls ? s2cp_il2cpp_find_method(lcls, "Remove", 1) : NULL;
    if (!mi_rem) return;

    Il2CppObject *to_remove[8];
    size_t rem_cnt = 0u;
    uint32_t limit = ((uint32_t)size < cap) ? (uint32_t)size : cap;
    for (uint32_t i = 0u; i < limit && rem_cnt < 8u; ++i) {
        Il2CppObject *s = elems[i];
        if (!s || s == keep_sess || !s2cp_is_readable_ptr(s, 64u)) continue;
        int32_t cid = 0;
        if (!read_i32_field(s, g_off_sess_conn_id, &cid) || cid >= 0) continue;
        uint64_t sb = read_guid_hash_field(s, g_off_sess_backend_guid);
        uint64_t sg = read_participant_guid_hash(s);
        if ((b_hash != 0ULL && sb == b_hash) || (g_hash != 0ULL && sg == g_hash)) {
            to_remove[rem_cnt++] = s;
        }
    }
    for (size_t i = 0u; i < rem_cnt; ++i) {
        void *args[1] = { to_remove[i] };
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(mi_rem, players, args, &ok);
    }
}

static bool send_targeted_campaign_started(Il2CppObject *srv_mgr, Il2CppObject *target_session) {
    if (!srv_mgr || !target_session || !g_il2cpp.ready || !g_il2cpp.object_new ||
        !g_cls_camp_started || !g_mi_camp_started_ser || !raw_srv_send || !g_mi_srv_send ||
        !g_mi_ds_write_byte || g_off_writer_ds < 0) {
        return false;
    }

    int32_t seed = 0;
    if (g_mi_fw_get_campaign) {
        bool ok = false;
        Il2CppObject *camp = s2cp_il2cpp_invoke_safe(g_mi_fw_get_campaign, NULL, NULL, &ok);
        if (ok && camp && s2cp_is_readable_ptr(camp, 32u) && g_il2cpp.object_get_class) {
            Il2CppClass *ccls = g_il2cpp.object_get_class(camp);
            const MethodInfo *mi_rm = ccls ? s2cp_il2cpp_find_method(ccls, "get_RandomizationManager", 0) : NULL;
            if (mi_rm) {
                Il2CppObject *rm = s2cp_il2cpp_invoke_safe(mi_rm, camp, NULL, &ok);
                if (ok && rm && s2cp_is_readable_ptr(rm, 32u)) {
                    Il2CppClass *rcls = g_il2cpp.object_get_class(rm);
                    const MethodInfo *mi_seed = rcls ? s2cp_il2cpp_find_method(rcls, "get_Seed", 0) : NULL;
                    if (mi_seed) {
                        Il2CppObject *sobj = s2cp_il2cpp_invoke_safe(mi_seed, rm, NULL, &ok);
                        if (ok && sobj && g_il2cpp.object_unbox) {
                            int32_t *sp = (int32_t *)g_il2cpp.object_unbox(sobj);
                            if (sp) seed = *sp;
                        }
                    }
                }
            }
        }
    }

    Il2CppObject *msg = g_il2cpp.object_new(g_cls_camp_started);
    if (!msg) return false;
    if (g_mi_camp_started_ctor) {
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_camp_started_ctor, msg, NULL, &ok);
    }

    Il2CppObject *b_list = (g_cls_list_guid && g_mi_list_guid_ctor) ? g_il2cpp.object_new(g_cls_list_guid) : NULL;
    if (b_list) {
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_list_guid_ctor, b_list, NULL, &ok);
    }
    Il2CppObject *g_list = (g_cls_list_part_guid && g_mi_list_pguid_ctor) ? g_il2cpp.object_new(g_cls_list_part_guid) : NULL;
    if (g_list) {
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_list_pguid_ctor, g_list, NULL, &ok);
    }

    int32_t target_eid = 200000;
    Il2CppObject *players = (g_off_netsrv_players >= 0) ? read_obj_field(srv_mgr, g_off_netsrv_players) : NULL;
    if (players && s2cp_is_readable_ptr(players, 32u)) {
        ensure_list_offsets(players);
        if (g_off_list_items >= 0 && g_off_list_size >= 0) {
            Il2CppArray *arr = (Il2CppArray *)read_obj_field(players, g_off_list_items);
            int32_t size = 0;
            if (arr && read_i32_field(players, g_off_list_size, &size) && size > 0) {
                uint32_t cap = 0u;
                Il2CppObject **elems = (Il2CppObject **)s2cp_il2cpp_get_array_data(arr, &cap);
                uint32_t limit = ((uint32_t)size < cap) ? (uint32_t)size : cap;
                for (uint32_t i = 0u; elems && i < limit; ++i) {
                    Il2CppObject *s = elems[i];
                    if (!s || !s2cp_is_readable_ptr(s, 64u)) continue;
                    if (s == target_session) {
                        target_eid = (int32_t)((i + 1u) * 100000u);
                    }
                    if (b_list && g_mi_list_guid_add) {
                        uint8_t bguid[16];
                        if (read_guid_bytes_field(s, g_off_sess_backend_guid, bguid)) {
                            void *aargs[1] = { bguid };
                            bool ok = false;
                            (void)s2cp_il2cpp_invoke_safe(g_mi_list_guid_add, b_list, aargs, &ok);
                        }
                    }
                    if (g_list && g_mi_list_pguid_add) {
                        Il2CppObject *pg = read_obj_field(s, g_off_sess_gameplay_guid);
                        if (pg) {
                            void *aargs[1] = { pg };
                            bool ok = false;
                            (void)s2cp_il2cpp_invoke_safe(g_mi_list_pguid_add, g_list, aargs, &ok);
                        }
                    }
                }
            }
        }
    }

    write_bool_field(msg, g_off_cs_loaded, true);
    write_i32_field(msg, g_off_cs_seed, seed);
    write_i32_field(msg, g_off_cs_player_eid, target_eid);
    if (g_off_netsrv_session_guid >= 0) {
        write_obj_field(msg, g_off_cs_host_guid, read_obj_field(srv_mgr, g_off_netsrv_session_guid));
    }
    write_obj_field(msg, g_off_cs_backend_guids, b_list);
    write_obj_field(msg, g_off_cs_gameplay_guids, g_list);

    const MethodInfo *mi_get = g_mi_netsrv_get_writer;
    const MethodInfo *mi_ret = g_mi_netsrv_ret_writer;
    Il2CppObject *writer_src = srv_mgr;
    if (!mi_get) {
        Il2CppObject *conn = (g_off_netsrv_conn >= 0) ? read_obj_field(srv_mgr, g_off_netsrv_conn) : NULL;
        Il2CppClass *ccls = (conn && g_il2cpp.object_get_class) ? g_il2cpp.object_get_class(conn) : NULL;
        if (ccls) {
            mi_get = s2cp_il2cpp_find_method(ccls, "GetStreamWriter", 0);
            mi_ret = s2cp_il2cpp_find_method(ccls, "ReturnStreamWriter", 1);
            writer_src = conn;
        }
    }
    if (!mi_get) return false;

    bool ok = false;
    Il2CppObject *writer = s2cp_il2cpp_invoke_safe(mi_get, writer_src, NULL, &ok);
    if (!ok || !writer || !s2cp_is_readable_ptr(writer, 32u)) return false;

    void *ds_writer_ptr = (uint8_t *)writer + g_off_writer_ds;
    uint8_t msg_type_byte = 3u; /* FFGMessageType.CampaignStarted */
    void *wb_args[1] = { &msg_type_byte };
    Il2CppObject *wb_ret = s2cp_il2cpp_invoke_safe(g_mi_ds_write_byte, ds_writer_ptr, wb_args, &ok);
    bool sent = false;
    if (ok && wb_ret && g_il2cpp.object_unbox && *(uint8_t *)g_il2cpp.object_unbox(wb_ret) != 0u) {
        void *ser_args[1] = { writer };
        bool ser_ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_camp_started_ser, msg, ser_args, &ser_ok);
        if (ser_ok) {
            s2cp_veh_guard_t guard;
            if (S2CP_VEH_TRY(&guard)) {
                /* FFGSendType.Including == 2, Reliable == 0 */
                raw_srv_send(srv_mgr, writer, 0, target_session, 2, g_mi_srv_send);
                S2CP_VEH_END(&guard);
                sent = true;
            } else {
                S2CP_VEH_END(&guard);
            }
        }
    }

    if (mi_ret) {
        void *ret_args[1] = { writer };
        bool unused_ok = false;
        (void)s2cp_il2cpp_invoke_safe(mi_ret, writer_src, ret_args, &unused_ok);
    }
    return sent;
}

/* ---------------- SteamNetworkingSockets SendBufferSize (512KB -> 4MB) & Reliable Window (128 -> 512) ---------------- */

typedef void *(*fn_steam_net_utils_get_t)(void);
typedef uint8_t (*fn_steam_set_global_i32_t)(void *self, int32_t e_val, int32_t val);
typedef uint8_t (*fn_steam_set_cfg_val_t)(void *self, int32_t e_val, int32_t e_scope,
                                          intptr_t scope_obj, int32_t e_type, const void *p_arg);
typedef const char *(*fn_steam_get_cfg_info_t)(void *self, int32_t e_val, int32_t *out_type, int32_t *out_scope);

static volatile LONG g_steam_sendbuf_configured = 0;

static uint8_t set_steam_net_i32(void *utils,
                                 fn_steam_set_global_i32_t fn_set_global,
                                 fn_steam_set_cfg_val_t fn_set_cfg,
                                 fn_steam_get_cfg_info_t fn_get_info,
                                 int32_t e_val,
                                 const char *expected_name,
                                 int32_t val) {
    if (fn_get_info && expected_name) {
        int32_t dtype = 0, scope = 0;
        const char *actual = fn_get_info(utils, e_val, &dtype, &scope);
        if (!actual || !s2cp_is_readable_ptr(actual, 1u) || strcmp(actual, expected_name) != 0) {
            return 0u;
        }
    }
    if (fn_set_global) {
        return fn_set_global(utils, e_val, val);
    }
    if (fn_set_cfg) {
        /* k_ESteamNetworkingConfig_Global = 1, k_ESteamNetworkingConfig_Int32 = 1 */
        return fn_set_cfg(utils, e_val, 1, 0, 1, &val);
    }
    return 0u;
}

static void apply_steam_send_buffer_size_4mb(void) {
    if (!g_cfg.enable_netcode_fixes) return;
    HMODULE hsteam = GetModuleHandleW(L"steam_api64.dll");
    if (!hsteam) return;

    fn_steam_net_utils_get_t fn_get =
        (fn_steam_net_utils_get_t)(void *)GetProcAddress(hsteam, "SteamAPI_SteamNetworkingUtils_SteamAPI_v004");
    if (!fn_get) return;

    fn_steam_set_global_i32_t fn_set_global =
        (fn_steam_set_global_i32_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamNetworkingUtils_SetGlobalConfigValueInt32");
    fn_steam_set_cfg_val_t fn_set_cfg =
        (fn_steam_set_cfg_val_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamNetworkingUtils_SetConfigValue");
    fn_steam_get_cfg_info_t fn_get_info =
        (fn_steam_get_cfg_info_t)(void *)GetProcAddress(hsteam, "SteamAPI_ISteamNetworkingUtils_GetConfigValueInfo");
    if (!fn_set_global && !fn_set_cfg) return;

    const int32_t k_buf_bytes      = 4 * 1024 * 1024;
    const int32_t k_rate_min_bps   = 512 * 1024;
    const int32_t k_rate_max_bps   = 4 * 1024 * 1024;
    int32_t timeout_conn_ms = (int32_t)(g_cfg.reliable_failure_timeout_sec * 1000.0f);
    if (timeout_conn_ms < 45000) timeout_conn_ms = 45000;
    int32_t timeout_init_ms = (int32_t)(g_cfg.connect_attempt_timeout_sec * 1000.0f);
    if (timeout_init_ms < 20000) timeout_init_ms = 20000;

    volatile uint8_t ok_sbuf = 0u, ok_rbuf = 0u, ok_rmin = 0u, ok_rmax = 0u, ok_tconn = 0u, ok_tinit = 0u;

    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        void *utils = fn_get();
        if (utils) {
            ok_sbuf  = set_steam_net_i32(utils, fn_set_global, fn_set_cfg, fn_get_info, 9,  "SendBufferSize",   k_buf_bytes);
            ok_rmin  = set_steam_net_i32(utils, fn_set_global, fn_set_cfg, fn_get_info, 10, "SendRateMin",      k_rate_min_bps);
            ok_rmax  = set_steam_net_i32(utils, fn_set_global, fn_set_cfg, fn_get_info, 11, "SendRateMax",      k_rate_max_bps);
            ok_tinit = set_steam_net_i32(utils, fn_set_global, fn_set_cfg, fn_get_info, 24, "TimeoutInitial",   timeout_init_ms);
            ok_tconn = set_steam_net_i32(utils, fn_set_global, fn_set_cfg, fn_get_info, 25, "TimeoutConnected", timeout_conn_ms);
            ok_rbuf  = set_steam_net_i32(utils, fn_set_global, fn_set_cfg, fn_get_info, 47, "RecvBufferSize",   k_buf_bytes);
        }
        S2CP_VEH_END(&guard);
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "VEH caught fault in apply_steam_send_buffer_size_4mb (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
    }

    if ((ok_sbuf || ok_rmax || ok_tconn) && InterlockedCompareExchange(&g_steam_sendbuf_configured, 1, 0) == 0) {
        s2cp_log(1, "SteamNetworkingUtils tuned: SendBuf=4MB(%u) RecvBuf=4MB(%u) RateMin=512KB/s(%u) RateMax=4MB/s(%u) TimeoutInit=%dms(%u) TimeoutConn=%dms(%u)",
                 (unsigned)ok_sbuf, (unsigned)ok_rbuf, (unsigned)ok_rmin, (unsigned)ok_rmax,
                 (int)timeout_init_ms, (unsigned)ok_tinit, (int)timeout_conn_ms, (unsigned)ok_tconn);
    }
}

static int widen_reliable_window_in_class(Il2CppClass *cls, const char *cls_label) {
    if (!cls || !g_il2cpp.class_get_methods || !g_il2cpp.method_get_name) return 0;
    int patched = 0;
    void *iter = NULL;
    const MethodInfo *mi = NULL;
    while ((mi = g_il2cpp.class_get_methods(cls, &iter)) != NULL) {
        uint8_t *fn = (uint8_t *)s2cp_il2cpp_get_method_ptr(mi);
        if (!fn || !s2cp_is_readable_ptr(fn, 16u)) continue;
        const char *mname = g_il2cpp.method_get_name(mi);
        if (!mname) continue;

        /* Scan within this method (stop at 0xCC 0xCC padding) for:
         *   E8 xx xx xx xx          call Dictionary.get_Count
         *   3D 80 00 00 00          cmp eax, 0x80 (128 MaxPendingReliableMessages)
         *   0F 8D ... | 7D ...      jge ...
         */
        size_t match_off = 0u;
        volatile bool found = false;
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            for (size_t i = 5u; i + 7u < 0x600u; ++i) {
                if (i >= 16u && fn[i] == 0xCCu && fn[i + 1u] == 0xCCu) {
                    break;
                }
                if (fn[i - 5u] == 0xE8u &&
                    fn[i] == 0x3Du && fn[i + 1u] == 0x80u &&
                    fn[i + 2u] == 0x00u && fn[i + 3u] == 0x00u && fn[i + 4u] == 0x00u &&
                    ((fn[i + 5u] == 0x0Fu && fn[i + 6u] == 0x8Du) || fn[i + 5u] == 0x7Du)) {
                    match_off = i;
                    found = true;
                    break;
                }
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            found = false;
        }

        if (found) {
            uint8_t *imm = fn + match_off + 1u;
            DWORD old_prot = 0;
            if (VirtualProtect(imm, 4u, PAGE_EXECUTE_READWRITE, &old_prot)) {
                uint32_t new_limit = 512u; /* 0x00000200 */
                memcpy(imm, &new_limit, sizeof(new_limit));
                FlushInstructionCache(GetCurrentProcess(), imm, 4u);
                DWORD tmp_prot = 0;
                VirtualProtect(imm, 4u, old_prot, &tmp_prot);
                ++patched;
                s2cp_log(1, "Widened reliable pending window 128 -> 512 in %s.%s (RVA=0x%llX)",
                         cls_label ? cls_label : "?", mname,
                         (unsigned long long)s2cp_il2cpp_rva(fn + match_off));
            }
        }
    }
    return patched;
}

/* ---------------- Hook Detour Implementations ---------------- */

static void hk_steam_ctor(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_steam_ctor) orig_steam_ctor(self, mi);
    g_active_steam_p2p = self;
    apply_steam_send_buffer_size_4mb();
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_init(&g_client_policy, &g_cfg, s2cp_now_ms(), g_session_nonce);
    net_cs_leave_if_init(cs_locked);
    s2cp_log(1, "SteamP2PConnector initialized (timestamp-adjusted): NoMessageTimeout=%.1fs MaxRetries=%u",
             g_cfg.no_message_timeout_sec, (unsigned)g_cfg.max_connect_retries);
}

static uint8_t hk_steam_sched_retry(Il2CppObject *self, const MethodInfo *mi) {
    if (!g_cfg.enable_netcode_fixes) {
        return orig_steam_sched_retry ? orig_steam_sched_retry(self, mi) : 0u;
    }
    uint64_t remote_id = 0ULL;
    if (!read_u64_field(self, g_off_steam_remote_id, &remote_id) || remote_id == 0ULL) {
        write_bool_field(self, g_off_steam_retry_pending, false);
        return 0u;
    }

    uint32_t backoff_ms = 0u;
    bool cs_locked = net_cs_enter_if_init();
    bool allow = s2cp_p2p_policy_should_retry_connect(&g_client_policy, s2cp_now_ms(), &backoff_ms);
    uint32_t retry_idx = g_client_policy.retry_count;
    net_cs_leave_if_init(cs_locked);

    if (!allow) {
        write_bool_field(self, g_off_steam_retry_pending, false);
        return 0u;
    }

    float delay_s = (float)backoff_ms / 1000.0f;
    if (delay_s < 1.0f) delay_s = 1.0f;
    else if (delay_s > 4.0f) delay_s = 4.0f;

    int32_t cur_cnt = 0;
    (void)read_i32_field(self, g_off_steam_retry_count, &cur_cnt);
    write_i32_field(self, g_off_steam_retry_count, cur_cnt + 1);
    write_f32_field(self, g_off_steam_next_retry, get_unscaled_time_safe() + delay_s);
    write_bool_field(self, g_off_steam_retry_pending, true);
    write_i32_field(self, g_off_steam_conn_state, 2 /* Connecting */);

    s2cp_log(2, "R6 SteamP2PConnector.ScheduleConnectRetry #%u (delay=%.2fs)",
             (unsigned)retry_idx, delay_s);
    return 1u;
}

static void hk_steam_warn(Il2CppObject *self, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes) {
        bool cs_locked = net_cs_enter_if_init();
        bool stalled = s2cp_p2p_policy_is_stalled(&g_client_policy, s2cp_now_ms());
        net_cs_leave_if_init(cs_locked);
        if (!stalled) {
            write_f32_field(self, g_off_steam_last_msg_time, get_unscaled_time_safe());
            write_bool_field(self, g_off_steam_warn_shown, false);
            return;
        }
    }
    if (orig_steam_warn) orig_steam_warn(self, mi);
}

static void hk_steam_connect(Il2CppObject *self, Il2CppObject *lobby, const MethodInfo *mi) {
    g_active_steam_p2p = self;
    InterlockedExchange(&g_is_multiplayer, 1);
    uint64_t now_ms = s2cp_now_ms();
    float now_f = get_unscaled_time_safe();

    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_begin_connect(&g_client_policy, now_ms);
    s2cp_reconnect_on_connect_begin(&g_reconnect_fsm, now_ms);
    s2cp_conn_timing_t *ct = find_or_alloc_conn_timing(self, now_f);
    ct->true_connect_start = now_f;
    ct->true_relay_start   = now_f;
    net_cs_leave_if_init(cs_locked);

    if (orig_steam_connect) orig_steam_connect(self, lobby, mi);

    uint64_t remote_steam = 0ULL;
    if (read_u64_field(self, g_off_steam_remote_id, &remote_steam) && remote_steam != 0ULL) {
        cs_locked = net_cs_enter_if_init();
        s2cp_reconnect_bookmark_save(&g_reconnect_fsm, false, remote_steam, 0ULL,
                                     NULL, NULL, NULL, 0ULL, now_ms);
        net_cs_leave_if_init(cs_locked);
    }
}

static void hk_steam_start_attempt(Il2CppObject *self, const MethodInfo *mi) {
    float now_f = get_unscaled_time_safe();
    bool cs_locked = net_cs_enter_if_init();
    s2cp_conn_timing_t *ct = find_or_alloc_conn_timing(self, now_f);
    ct->true_connect_start = now_f;
    ct->true_relay_start   = now_f;
    net_cs_leave_if_init(cs_locked);
    if (orig_steam_start_attempt) orig_steam_start_attempt(self, mi);
}

static void hk_steam_dispatch(Il2CppObject *self, Il2CppObject *src, int32_t off, int32_t len, const MethodInfo *mi) {
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_on_packet_received(&g_client_policy, s2cp_now_ms());
    net_cs_leave_if_init(cs_locked);
    if (g_cfg.enable_netcode_fixes) {
        write_f32_field(self, g_off_steam_last_msg_time, get_unscaled_time_safe());
    }
    if (orig_steam_dispatch) orig_steam_dispatch(self, src, off, len, mi);
}

static void hk_steam_fetch(Il2CppObject *self, const MethodInfo *mi) {
    g_active_steam_p2p = self;
    if (g_cfg.enable_netcode_fixes && self) {
        float now_f = get_unscaled_time_safe();
        uint64_t now_ms = s2cp_now_ms();
        int32_t cstate = 0;
        bool waiting_relay = false;
        (void)read_i32_field(self, g_off_steam_conn_state, &cstate);
        (void)read_bool_field(self, g_off_steam_waiting_relay, &waiting_relay);

        if (cstate == 2 /* Connecting */ || waiting_relay) {
            bool cs_locked = net_cs_enter_if_init();
            s2cp_conn_timing_t *ct = find_or_alloc_conn_timing(self, now_f);
            float conn_start  = ct->true_connect_start;
            float relay_start = ct->true_relay_start;
            net_cs_leave_if_init(cs_locked);

            if (cstate == 2) {
                adjust_timeout_field_for_fetch(self, g_off_steam_conn_start, conn_start, now_f,
                                               g_cfg.connect_attempt_timeout_sec, 10.0f);
            }
            if (waiting_relay) {
                adjust_timeout_field_for_fetch(self, g_off_steam_relay_start, relay_start, now_f,
                                               g_cfg.relay_ready_timeout_sec, 10.0f);
            }
        } else if (cstate == 3 /* Connected */) {
            bool cs_locked = net_cs_enter_if_init();
            uint64_t last_rx = g_client_policy.last_packet_ms;
            net_cs_leave_if_init(cs_locked);
            if (now_ms >= last_rx && (now_ms - last_rx) < 2000ULL) {
                write_f32_field(self, g_off_steam_last_msg_time, now_f);
            }
        }
    }
    if (orig_steam_fetch) orig_steam_fetch(self, mi);
}

static void hk_steam_resends(Il2CppObject *self, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes && self && g_off_steam_pending_rel >= 0) {
        Il2CppObject *dict = read_obj_field(self, g_off_steam_pending_rel);
        if (dict) {
            s2cp_rel_msg_snapshot_t batch[S2CP_REL_BATCH_CAP];
            size_t cnt = collect_pending_rel_from_dict(dict, batch, S2CP_REL_BATCH_CAP);
            if (cnt > 0u) {
                adjust_reliable_batch(batch, cnt, get_unscaled_time_safe(), s2cp_now_ms());
            }
        }
    }
    if (orig_steam_resends) orig_steam_resends(self, mi);
}

static void hk_steam_disable(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_steam_disable) orig_steam_disable(self, mi);
    if (g_active_steam_p2p == self) g_active_steam_p2p = NULL;
    bool cs_locked = net_cs_enter_if_init();
    clear_conn_timing(self);
    net_cs_leave_if_init(cs_locked);
}

static void hk_steam_destroy(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_steam_destroy) orig_steam_destroy(self, mi);
    if (g_active_steam_p2p == self) g_active_steam_p2p = NULL;
    bool cs_locked = net_cs_enter_if_init();
    clear_conn_timing(self);
    net_cs_leave_if_init(cs_locked);
}

static void hk_steam_disc_all(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_steam_disc_all) orig_steam_disc_all(self, mi);
    if (g_active_steam_p2p == self) g_active_steam_p2p = NULL;
    bool cs_locked = net_cs_enter_if_init();
    clear_conn_timing(self);
    net_cs_leave_if_init(cs_locked);
}

static void hk_srv_ctor(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_srv_ctor) orig_srv_ctor(self, mi);
    g_active_steam_srv_p2p = self;
    apply_steam_send_buffer_size_4mb();
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_init(&g_host_policy, &g_cfg, s2cp_now_ms(), g_session_nonce ^ 0x484F5354ULL);
    net_cs_leave_if_init(cs_locked);
    s2cp_log(1, "SteamP2PServerConnector initialized (timestamp-adjusted): RelayReadyTimeout=%.1fs ReliableFailureTimeout=%.1fs",
             g_cfg.relay_ready_timeout_sec, g_cfg.reliable_failure_timeout_sec);
}

static void hk_srv_fetch(Il2CppObject *self, const MethodInfo *mi) {
    g_active_steam_srv_p2p = self;
    if (g_cfg.enable_netcode_fixes && self) {
        bool waiting_relay = false;
        if (read_bool_field(self, g_off_srv_waiting_relay, &waiting_relay) && waiting_relay) {
            float now_f = get_unscaled_time_safe();
            bool cs_locked = net_cs_enter_if_init();
            s2cp_conn_timing_t *ct = find_or_alloc_conn_timing(self, now_f);
            float relay_start = ct->true_relay_start;
            net_cs_leave_if_init(cs_locked);
            adjust_timeout_field_for_fetch(self, g_off_srv_relay_start, relay_start, now_f,
                                           g_cfg.relay_ready_timeout_sec, 10.0f);
        }
    }
    if (orig_srv_fetch) orig_srv_fetch(self, mi);
}

static void hk_srv_resends(Il2CppObject *self, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes && self && g_off_srv_reliable_states >= 0 && g_off_relstate_pending >= 0) {
        Il2CppObject *states_dict = read_obj_field(self, g_off_srv_reliable_states);
        if (states_dict) {
            Il2CppObject *states[16];
            size_t scnt = collect_rel_states_from_dict(states_dict, states, 16u);
            float now_f = get_unscaled_time_safe();
            uint64_t now_ms = s2cp_now_ms();
            for (size_t i = 0u; i < scnt; ++i) {
                Il2CppObject *pdict = read_obj_field(states[i], g_off_relstate_pending);
                if (pdict) {
                    s2cp_rel_msg_snapshot_t batch[S2CP_REL_BATCH_CAP];
                    size_t cnt = collect_pending_rel_from_dict(pdict, batch, S2CP_REL_BATCH_CAP);
                    if (cnt > 0u) {
                        adjust_reliable_batch(batch, cnt, now_f, now_ms);
                    }
                }
            }
        }
    }
    if (orig_srv_resends) orig_srv_resends(self, mi);
}

static void hk_srv_disc_player(Il2CppObject *self, int32_t conn_id, const MethodInfo *mi) {
    if (orig_srv_disc_player) orig_srv_disc_player(self, conn_id, mi);
    purge_server_transport_handles(self, conn_id);
}

static void hk_srv_disable(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_srv_disable) orig_srv_disable(self, mi);
    if (g_active_steam_srv_p2p == self) g_active_steam_srv_p2p = NULL;
    bool cs_locked = net_cs_enter_if_init();
    clear_conn_timing(self);
    net_cs_leave_if_init(cs_locked);
}

static void hk_srv_destroy(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_srv_destroy) orig_srv_destroy(self, mi);
    if (g_active_steam_srv_p2p == self) g_active_steam_srv_p2p = NULL;
    bool cs_locked = net_cs_enter_if_init();
    clear_conn_timing(self);
    net_cs_leave_if_init(cs_locked);
}

static void hk_srv_disc_all(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_srv_disc_all) orig_srv_disc_all(self, mi);
    if (g_active_steam_srv_p2p == self) g_active_steam_srv_p2p = NULL;
    bool cs_locked = net_cs_enter_if_init();
    clear_conn_timing(self);
    net_cs_leave_if_init(cs_locked);
}

static void hk_direct_ctor(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_direct_ctor) orig_direct_ctor(self, mi);
    g_active_direct_p2p = self;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_init(&g_client_policy, &g_cfg, s2cp_now_ms(), g_session_nonce);
    net_cs_leave_if_init(cs_locked);
    s2cp_log(1, "DirectP2PConnector initialized: NoMessageTimeout=%.1fs", g_cfg.no_message_timeout_sec);
}

static void hk_direct_warn(Il2CppObject *self, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes) {
        bool cs_locked = net_cs_enter_if_init();
        bool stalled = s2cp_p2p_policy_is_stalled(&g_client_policy, s2cp_now_ms());
        net_cs_leave_if_init(cs_locked);
        if (!stalled) {
            write_f32_field(self, g_off_direct_last_msg_time, get_unscaled_time_safe());
            write_bool_field(self, g_off_direct_warn_shown, false);
            return;
        }
    }
    if (orig_direct_warn) orig_direct_warn(self, mi);
}

static void hk_direct_connect(Il2CppObject *self, Il2CppObject *lobby, const MethodInfo *mi) {
    g_active_direct_p2p = self;
    InterlockedExchange(&g_is_multiplayer, 1);
    uint64_t now_ms = s2cp_now_ms();
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_begin_connect(&g_client_policy, now_ms);
    s2cp_reconnect_on_connect_begin(&g_reconnect_fsm, now_ms);
    s2cp_reconnect_bookmark_save(&g_reconnect_fsm, true, 0ULL, 0ULL, NULL, NULL, NULL, 0ULL, now_ms);
    net_cs_leave_if_init(cs_locked);
    if (orig_direct_connect) orig_direct_connect(self, lobby, mi);
}

static void hk_direct_disable(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_direct_disable) orig_direct_disable(self, mi);
    if (g_active_direct_p2p == self) g_active_direct_p2p = NULL;
}

static void hk_direct_disc_all(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_direct_disc_all) orig_direct_disc_all(self, mi);
    if (g_active_direct_p2p == self) g_active_direct_p2p = NULL;
}

static void hk_direct_srv_disc_player(Il2CppObject *self, int32_t conn_id, const MethodInfo *mi) {
    g_active_direct_srv_p2p = self;
    if (orig_direct_srv_disc_player) orig_direct_srv_disc_player(self, conn_id, mi);
}

static void hk_direct_srv_disable(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_direct_srv_disable) orig_direct_srv_disable(self, mi);
    if (g_active_direct_srv_p2p == self) g_active_direct_srv_p2p = NULL;
}

static void hk_direct_srv_disc_all(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_direct_srv_disc_all) orig_direct_srv_disc_all(self, mi);
    if (g_active_direct_srv_p2p == self) g_active_direct_srv_p2p = NULL;
}

static void hk_force_disc(Il2CppObject *self, int32_t reason, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes) {
        s2cp_disconnect_reason_t mapped =
            (reason == 5) ? S2CP_DISCONNECT_NETWORK_ERROR : S2CP_DISCONNECT_AUTH_FAILED;
        uint32_t backoff_ms = 0u;
        bool cs_locked = net_cs_enter_if_init();
        bool suppress = s2cp_keepalive_filter_should_suppress(
            &g_keepalive_filter, mapped, s2cp_now_ms(), &backoff_ms);
        uint32_t bcnt = g_keepalive_filter.blip_count;
        uint32_t bthr = g_keepalive_filter.transient_threshold;
        net_cs_leave_if_init(cs_locked);
        if (suppress) {
            s2cp_log(1, "N2 Suppressed transient backend NetworkError ForceDisconnect (blip=%u/%u, backoff=%ums)",
                     (unsigned)bcnt, (unsigned)bthr, (unsigned)backoff_ms);
            return;
        }
    }
    if (orig_force_disc) orig_force_disc(self, reason, mi);
}

static Il2CppObject *hk_cannot_verify(Il2CppObject *self, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes) {
        bool cs_locked = net_cs_enter_if_init();
        bool suppress = s2cp_p2p_policy_should_suppress_cannot_verify(&g_client_policy, s2cp_now_ms());
        net_cs_leave_if_init(cs_locked);
        if (suppress) {
            s2cp_log(1, "N3 Suppressed premature SendPlayerCannotVerifyGameServer during P2P retry grace");
            Il2CppObject *task = create_completed_bool_task(true);
            if (task) return task;
        }
    }
    return orig_cannot_verify ? orig_cannot_verify(self, mi) : create_completed_bool_task(false);
}

static void hk_cli_init(Il2CppObject *self, Il2CppObject *s2net_mgr, const MethodInfo *mi) {
    g_active_net_client = self;
    (void)rotate_session_nonce();
    g_client_last_event_seq  = 0u;
    g_client_replay_bitmap64 = 0ULL;
    g_remote_host_caps       = 0u;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_init(&g_client_policy, &g_cfg, s2cp_now_ms(), g_session_nonce);
    s2cp_rtt_tracker_init(&g_rtt_tracker);
    s2cp_desync_filter_init(&g_desync_filter, 2u);
    net_cs_leave_if_init(cs_locked);
    if (orig_cli_init) orig_cli_init(self, s2net_mgr, mi);
}

static void hk_cli_destroy(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_cli_destroy) orig_cli_destroy(self, mi);
    if (g_active_net_client == self) g_active_net_client = NULL;
}

static void hk_cli_connected(Il2CppObject *self, const MethodInfo *mi) {
    g_active_net_client = self;
    InterlockedExchange(&g_is_multiplayer, 1);
    uint64_t now_ms = s2cp_now_ms();

    bool cs_locked = net_cs_enter_if_init();
    bool was_recovering = (g_reconnect_fsm.state == S2CP_RECON_TRANSIENT_RECOVERY ||
                           g_reconnect_fsm.state == S2CP_RECON_REJOINING);
    s2cp_p2p_policy_on_connected(&g_client_policy, now_ms);
    s2cp_keepalive_filter_on_keepalive_ok(&g_keepalive_filter);
    s2cp_reconnect_on_connected(&g_reconnect_fsm, now_ms);
    s2cp_reconnect_on_loading_screen_hide(&g_reconnect_fsm);
    uint32_t last_seq = g_client_last_event_seq;
    bool need_cfg_req = !g_has_remote_host_cfg;
    if (need_cfg_req) {
        g_client_cfg_req_retries = S2CP_CLIENT_CFG_MAX_RETRIES;
        g_client_cfg_req_last_ms = now_ms;
    }
    net_cs_leave_if_init(cs_locked);

    if (orig_cli_connected) orig_cli_connected(self, mi);
    send_local_handshake(false, NULL, -1);
    if (need_cfg_req) {
        send_client_config_sync_request();
    }
    if (was_recovering) {
        s2cp_log(1, "R7 Client transport recovered in-window; requesting RESYNC(seq=%u)",
                 (unsigned)last_seq);
        send_resync_request(last_seq);
    }
}

static void hk_cli_disconn(Il2CppObject *self, const MethodInfo *mi) {
    g_active_net_client = self;
    uint64_t now_ms = s2cp_now_ms();
    bool check_clear_after = false;
    if (g_cfg.enable_netcode_fixes) {
        bool cs_locked = net_cs_enter_if_init();
        g_client_policy.connected = false;
        s2cp_rtt_tracker_init(&g_rtt_tracker);
        s2cp_reconnect_state_t st = s2cp_reconnect_on_unexpected_disconnect(&g_reconnect_fsm, now_ms);
        bool suppress_verify = s2cp_p2p_policy_should_suppress_cannot_verify(&g_client_policy, now_ms);
        net_cs_leave_if_init(cs_locked);

        if (st == S2CP_RECON_TRANSIENT_RECOVERY) {
            s2cp_log(1, "R7 Unexpected Client_Disconnected: holding EndCampaign during transient recovery window (attempts<=%u)",
                     (unsigned)g_cfg.auto_reconnect_attempts);
            if (g_active_steam_p2p && g_mi_steam_clear_reliable) {
                bool ok = false;
                (void)s2cp_il2cpp_invoke_safe(g_mi_steam_clear_reliable, g_active_steam_p2p, NULL, &ok);
            }
            return;
        }
        if (suppress_verify) {
            s2cp_log(2, "N3 Client_Disconnected observed during active connect retry window");
        } else if (st == S2CP_RECON_IDLE) {
            check_clear_after = true;
        }
    } else {
        check_clear_after = true;
    }
    if (orig_cli_disconn) orig_cli_disconn(self, mi);
    if (check_clear_after && !detect_mp_lobby_state(NULL, NULL)) {
        clear_remote_host_config_if_safe_outside_run("Client_Disconnected");
    }
}

static void hk_cli_recv(Il2CppObject *self, int32_t conn_id, Il2CppObject *reader, const MethodInfo *mi) {
    g_active_net_client = self;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_on_packet_received(&g_client_policy, s2cp_now_ms());
    net_cs_leave_if_init(cs_locked);

    if (g_cfg.enable_netcode_fixes && g_active_steam_p2p) {
        write_f32_field(g_active_steam_p2p, g_off_steam_last_msg_time, get_unscaled_time_safe());
    }
    if (g_cfg.enable_netcode_fixes && g_active_direct_p2p) {
        write_f32_field(g_active_direct_p2p, g_off_direct_last_msg_time, get_unscaled_time_safe());
    }

    const uint8_t *buf = NULL;
    size_t len = 0u;
    if (extract_reader_bytes(reader, &buf, &len) && s2cp_is_control_frame(buf, len)) {
        handle_s2cp_frame(false, conn_id, buf, len);
        return;
    }

    if (orig_cli_recv) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_cli_recv(self, conn_id, reader, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "N4 Guarded fault in Client_MessageReceived (conn=%d)", conn_id);
        }
    }
}

static void hk_cli_update(Il2CppObject *self, const MethodInfo *mi) {
    g_active_net_client = self;
    if (orig_cli_update) orig_cli_update(self, mi);

    uint64_t now_ms = s2cp_now_ms();
    if (now_ms >= g_last_cli_tick_ms && (now_ms - g_last_cli_tick_ms) >= 12ULL) {
        g_last_cli_tick_ms = now_ms;
        (void)InterlockedIncrement(&g_current_tick);
    }

    if (g_cfg.enable_netcode_fixes) {
        bool send_hb      = false;
        bool should_retry = false;
        bool exhausted    = false;
        bool ls_timed_out = false;
        uint32_t hb_seq   = 0u;
        uint32_t rtt_ms   = 0u;

        bool cs_locked = net_cs_enter_if_init();
        if (g_client_policy.connected &&
            s2cp_p2p_policy_should_send_heartbeat(&g_client_policy, now_ms)) {
            send_hb = true;
            hb_seq  = (uint32_t)InterlockedIncrement(&g_heartbeat_seq);
            rtt_ms  = g_rtt_tracker.rtt_ms;
            s2cp_rtt_tracker_record_ping(&g_rtt_tracker, hb_seq, now_ms);
        }
        s2cp_reconnect_step_recovery(&g_reconnect_fsm, now_ms, &should_retry, &exhausted);
        ls_timed_out = s2cp_reconnect_is_loading_timed_out(&g_reconnect_fsm, now_ms);
        if (ls_timed_out) {
            s2cp_reconnect_on_loading_screen_hide(&g_reconnect_fsm);
            g_reconnect_fsm.mp_connect_pending = false;
        }
        net_cs_leave_if_init(cs_locked);

        if (send_hb) {
            s2cp_frame_t hb;
            memset(&hb, 0, sizeof(hb));
            hb.msg_type                    = S2CP_MSG_HEARTBEAT;
            hb.body.heartbeat.seq          = hb_seq;
            hb.body.heartbeat.timestamp_ms = now_ms;
            hb.body.heartbeat.rtt_ms       = rtt_ms;
            hb.body.heartbeat.flags        = S2CP_HB_FLAG_PING;
            (void)send_s2cp_frame_via_transport(false, &hb);
        }

        if (!s2cp_net_is_host()) {
            bool send_cfg_req = false;
            bool cfg_cs_locked = net_cs_enter_if_init();
            if (g_client_policy.connected &&
                !g_has_remote_host_cfg &&
                g_client_cfg_req_retries > 0u &&
                now_ms >= g_client_cfg_req_last_ms &&
                (now_ms - g_client_cfg_req_last_ms) >= S2CP_CLIENT_CFG_RETRY_MS) {
                g_client_cfg_req_retries--;
                g_client_cfg_req_last_ms = now_ms;
                send_cfg_req = true;
            }
            net_cs_leave_if_init(cfg_cs_locked);
            if (send_cfg_req) {
                send_client_config_sync_request();
            }
        }

        uint32_t reconcile_seq = 0u;
        if (s2cp_gameplay_consume_desync_reconcile(&reconcile_seq)) {
            send_resync_request(reconcile_seq);
        }

        if (should_retry) {
            s2cp_log(1, "R7 Client transient recovery attempting reconnect...");
            if (g_active_steam_p2p && g_mi_steam_start_attempt) {
                bool ok = false;
                (void)s2cp_il2cpp_invoke_safe(g_mi_steam_start_attempt, g_active_steam_p2p, NULL, &ok);
            } else if (g_active_direct_p2p && g_mi_direct_create_conn) {
                Il2CppObject *lm = g_active_lobby_mgr ? g_active_lobby_mgr : get_fw_static_obj(g_fld_fw_lobby_mgr);
                Il2CppObject *lobby = lm ? read_obj_field(lm, g_off_lobby_mgr_lobby) : NULL;
                void *args[1] = { lobby };
                bool ok = false;
                (void)s2cp_il2cpp_invoke_safe(g_mi_direct_create_conn, g_active_direct_p2p, args, &ok);
            }
        } else if (exhausted) {
            perform_clean_client_teardown_once();
        }

        if (ls_timed_out) {
            s2cp_log(1, "WARN: R7 LoadingScreen safety timeout exceeded (%.1fs) during multiplayer/rejoin; disabling stuck overlay",
                     g_cfg.loading_screen_safety_timeout_sec);
            Il2CppObject *lsm = get_loading_screen_mgr();
            if (lsm && g_mi_loading_disable) {
                bool ok = false;
                (void)s2cp_il2cpp_invoke_safe(g_mi_loading_disable, lsm, NULL, &ok);
            }
        }
    }

    drain_deferred_queue();
}

static void hk_srv_init(Il2CppObject *self, Il2CppObject *s2net_mgr, const MethodInfo *mi) {
    g_active_net_server = self;
    InterlockedExchange(&g_is_host, 1);
    (void)rotate_session_nonce();
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_init(&g_host_policy, &g_cfg, s2cp_now_ms(), g_session_nonce ^ 0x484F5354ULL);
    s2cp_peer_table_init(&g_peer_table);
    g_host_event_ring_count = 0u;
    clear_all_replay_backoffs_locked();
    memset(g_cli_pickup_debounce, 0, sizeof(g_cli_pickup_debounce));
    net_cs_leave_if_init(cs_locked);
    if (orig_srv_init) orig_srv_init(self, s2net_mgr, mi);
}

static void hk_srv_cli_conn(Il2CppObject *self, int32_t conn_id, const MethodInfo *mi) {
    g_active_net_server = self;
    InterlockedExchange(&g_is_host, 1);
    InterlockedExchange(&g_is_multiplayer, 1);
    bool cs_locked = net_cs_enter_if_init();
    (void)s2cp_peer_table_upsert_active(&g_peer_table, conn_id, 0ULL, 0ULL, 0ULL, s2cp_now_ms());
    net_cs_leave_if_init(cs_locked);

    if (orig_srv_cli_conn) orig_srv_cli_conn(self, conn_id, mi);
    Il2CppObject *sess = find_server_session_by_conn(self, conn_id);
    send_local_handshake(true, sess, conn_id);
    send_host_config_sync_targeted(sess, conn_id);
}

static void hk_srv_cli_disconn(Il2CppObject *self, int32_t conn_id, const MethodInfo *mi) {
    g_active_net_server = self;
    if (g_cfg.enable_netcode_fixes && g_cfg.reconnect_grace_sec > 0.0f) {
        Il2CppObject *sess = find_server_session_by_conn(self, conn_id);
        bool graceful = false;
        if (sess) {
            (void)read_bool_field(sess, g_off_sess_graceful, &graceful);
        }
        if (sess && !graceful) {
            uint64_t b_hash = read_guid_hash_field(sess, g_off_sess_backend_guid);
            uint64_t g_hash = read_participant_guid_hash(sess);
            uint64_t now_ms = s2cp_now_ms();
            uint64_t grace_ms = (uint64_t)(g_cfg.reconnect_grace_sec * 1000.0f);

            bool cs_locked = net_cs_enter_if_init();
            s2cp_peer_slot_t *ps = s2cp_peer_table_upsert_active(
                &g_peer_table, conn_id, 0ULL, b_hash, g_hash, now_ms);
            bool entered = ps && s2cp_peer_table_enter_grace(&g_peer_table, conn_id, now_ms, grace_ms);
            net_cs_leave_if_init(cs_locked);

            if (entered) {
                write_bool_field(sess, g_off_sess_verified, false);
                write_i32_field(sess, g_off_sess_conn_id, -1);
                if (g_active_steam_srv_p2p) {
                    purge_server_transport_handles(g_active_steam_srv_p2p, conn_id);
                }
                s2cp_log(1, "R7 Host preserved ServerPlayerSession in GRACE (old_conn=%d, grace=%.0fs)",
                         conn_id, g_cfg.reconnect_grace_sec);
                return;
            }
        }
    }
    if (orig_srv_cli_disconn) orig_srv_cli_disconn(self, conn_id, mi);
}

static void hk_srv_mgr_disc_player(Il2CppObject *self, Il2CppObject *player_sess, const MethodInfo *mi) {
    g_active_net_server = self;
    if (g_cfg.enable_netcode_fixes && g_cfg.reconnect_grace_sec > 0.0f &&
        player_sess && s2cp_is_readable_ptr(player_sess, 64u)) {
        bool graceful = false;
        (void)read_bool_field(player_sess, g_off_sess_graceful, &graceful);
        int32_t conn_id = -1;
        (void)read_i32_field(player_sess, g_off_sess_conn_id, &conn_id);
        if (!graceful && conn_id >= 0) {
            bool cs_locked = net_cs_enter_if_init();
            s2cp_peer_slot_t *ps = s2cp_peer_table_find_by_conn(&g_peer_table, conn_id);
            bool already_grace = (ps && ps->state == (uint8_t)S2CP_PEER_GRACE);
            net_cs_leave_if_init(cs_locked);
            if (already_grace) {
                return;
            }
        }
    }
    if (orig_srv_mgr_disc_player) orig_srv_mgr_disc_player(self, player_sess, mi);
}

static void hk_srv_recv(Il2CppObject *self, int32_t net_id, Il2CppObject *reader, const MethodInfo *mi) {
    g_active_net_server = self;
    InterlockedExchange(&g_is_host, 1);
    uint64_t now_ms = s2cp_now_ms();
    bool cs_locked = net_cs_enter_if_init();
    s2cp_p2p_policy_on_packet_received(&g_host_policy, now_ms);
    s2cp_peer_slot_t *ps = s2cp_peer_table_find_by_conn(&g_peer_table, net_id);
    if (ps) ps->last_rx_ms = now_ms;
    net_cs_leave_if_init(cs_locked);

    const uint8_t *buf = NULL;
    size_t len = 0u;
    if (extract_reader_bytes(reader, &buf, &len) && s2cp_is_control_frame(buf, len)) {
        handle_s2cp_frame(true, net_id, buf, len);
        return;
    }

    if (orig_srv_recv) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_srv_recv(self, net_id, reader, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
            s2cp_log(0, "N4 Guarded fault in Server OnMessageReceived (netId=%d)", net_id);
        }
    }
}

static void *hk_srv_fallback(void *sret, Il2CppObject *self, const MethodInfo *mi) {
    g_active_net_server = self;
    InterlockedExchange(&g_is_host, 1);
    if (orig_srv_fallback) {
        return orig_srv_fallback(sret, self, mi);
    }
    return sret;
}

static void hk_srv_update(Il2CppObject *self, const MethodInfo *mi) {
    g_active_net_server = self;
    InterlockedExchange(&g_is_host, 1);
    if (orig_srv_update) orig_srv_update(self, mi);

    uint64_t now_ms = s2cp_now_ms();
    if (g_cfg.enable_netcode_fixes) {
        bool send_hb = false;
        bool has_grace = false;
        uint32_t hb_seq = 0u;
        uint32_t rtt_ms = 0u;
        int32_t expired_conns[S2CP_MAX_PEERS];
        uint64_t expired_b_hash[S2CP_MAX_PEERS];
        uint64_t expired_g_hash[S2CP_MAX_PEERS];
        size_t expired_cnt = 0u;

        memset(expired_b_hash, 0, sizeof(expired_b_hash));
        memset(expired_g_hash, 0, sizeof(expired_g_hash));

        bool cs_locked = net_cs_enter_if_init();
        if (s2cp_p2p_policy_should_send_heartbeat(&g_host_policy, now_ms)) {
            send_hb = true;
            hb_seq  = (uint32_t)InterlockedIncrement(&g_heartbeat_seq);
            rtt_ms  = g_rtt_tracker.rtt_ms;
            s2cp_rtt_tracker_record_ping(&g_rtt_tracker, hb_seq, now_ms);
        }
        has_grace = s2cp_peer_table_has_grace_peers(&g_peer_table);
        for (size_t i = 0u; i < S2CP_MAX_PEERS && expired_cnt < S2CP_MAX_PEERS; ++i) {
            const s2cp_peer_slot_t *s = &g_peer_table.peers[i];
            if ((s->state == (uint8_t)S2CP_PEER_GRACE || s->state == (uint8_t)S2CP_PEER_RECONNECTING) &&
                now_ms >= s->grace_deadline_ms) {
                expired_b_hash[expired_cnt] = s->backend_guid_hash;
                expired_g_hash[expired_cnt] = s->gameplay_guid_hash;
                expired_cnt++;
            }
        }
        expired_cnt = s2cp_peer_table_expire_grace(&g_peer_table, now_ms, expired_conns, S2CP_MAX_PEERS);
        net_cs_leave_if_init(cs_locked);

        for (size_t i = 0u; i < expired_cnt; ++i) {
            Il2CppObject *dead_sess = find_grace_session_by_hash(self, NULL, expired_b_hash[i], expired_g_hash[i]);
            if (dead_sess) {
                write_i32_field(dead_sess, g_off_sess_conn_id, expired_conns[i]);
            }
            s2cp_log(1, "R7 Host grace window expired for old_conn=%d; cleaning up slot", expired_conns[i]);
            if (orig_srv_cli_disconn) {
                orig_srv_cli_disconn(self, expired_conns[i], NULL);
            }
        }

        if (send_hb) {
            s2cp_frame_t hb;
            memset(&hb, 0, sizeof(hb));
            hb.msg_type                    = S2CP_MSG_HEARTBEAT;
            hb.body.heartbeat.seq          = hb_seq;
            hb.body.heartbeat.timestamp_ms = now_ms;
            hb.body.heartbeat.rtt_ms       = rtt_ms;
            hb.body.heartbeat.flags        = S2CP_HB_FLAG_PING | (has_grace ? S2CP_HB_FLAG_HOST_GRACE : 0u);
            (void)send_s2cp_frame_via_transport(true, &hb);
        }
    }
    drain_deferred_queue();
}

static void clear_server_lifecycle(Il2CppObject *self) {
    if (g_active_net_server == self || !self) {
        g_active_net_server = NULL;
    }
    InterlockedExchange(&g_is_host, 0);
    bool cs_locked = net_cs_enter_if_init();
    s2cp_peer_table_init(&g_peer_table);
    g_host_event_ring_count = 0u;
    clear_all_replay_backoffs_locked();
    net_cs_leave_if_init(cs_locked);
}

static void hk_srv_stop_cleanup(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_srv_stop_cleanup) orig_srv_stop_cleanup(self, mi);
    clear_server_lifecycle(self);
}

static void hk_srv_camp_ended(Il2CppObject *self, int32_t reason, const MethodInfo *mi) {
    if (orig_srv_camp_ended) orig_srv_camp_ended(self, reason, mi);
    clear_server_lifecycle(self);
}

static void hk_srv_app_quit(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_srv_app_quit) orig_srv_app_quit(self, mi);
    clear_server_lifecycle(self);
}

static void hk_sess_recv(Il2CppObject *self, Il2CppObject *reader, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes && self && s2cp_is_readable_ptr(self, 64u)) {
        bool verified = false;
        (void)read_bool_field(self, g_off_sess_verified, &verified);
        if (!verified) {
            bool cs_locked = net_cs_enter_if_init();
            bool in_grace = s2cp_peer_table_has_grace_peers(&g_peer_table) ||
                            s2cp_p2p_policy_should_suppress_cannot_verify(&g_host_policy, s2cp_now_ms());
            net_cs_leave_if_init(cs_locked);
            if (in_grace) {
                write_i32_field(self, g_off_sess_wrong_msgs, 0);
            }
        }
    }
    if (orig_sess_recv) orig_sess_recv(self, reader, mi);
}

static Il2CppObject *hk_sess_verify(Il2CppObject *self, const uint8_t *player_guid_16b, const MethodInfo *mi) {
    uint64_t p_hash = hash_guid_bytes(player_guid_16b);
    int32_t new_conn_id = -1;
    (void)read_i32_field(self, g_off_sess_conn_id, &new_conn_id);

    bool matched_grace = false;
    uint64_t b_hash = 0ULL;
    uint64_t g_hash = 0ULL;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_peer_slot_t *grace_slot = s2cp_peer_table_find_by_guid(&g_peer_table, p_hash, p_hash);
    if (grace_slot && (grace_slot->state == (uint8_t)S2CP_PEER_GRACE ||
                       grace_slot->state == (uint8_t)S2CP_PEER_RECONNECTING)) {
        matched_grace = true;
        b_hash = (grace_slot->backend_guid_hash != 0ULL) ? grace_slot->backend_guid_hash : p_hash;
        g_hash = grace_slot->gameplay_guid_hash;
    }
    net_cs_leave_if_init(cs_locked);

    if (matched_grace && self && s2cp_is_readable_ptr(self, 64u)) {
        write_guid_bytes_field(self, g_off_sess_backend_guid, player_guid_16b);
        write_bool_field(self, g_off_sess_verified, true);

        /* Preserve/reuse the existing ParticipantGameplaySessionGuid from the grace session */
        Il2CppObject *old_sess = g_active_net_server
                                     ? find_grace_session_by_hash(g_active_net_server, self, b_hash, g_hash)
                                     : NULL;
        uint8_t g_bytes[16];
        bool has_g_bytes = old_sess && read_participant_guid_bytes(old_sess, g_bytes);
        if (!has_g_bytes && player_guid_16b && s2cp_is_readable_ptr(player_guid_16b, 16u)) {
            memcpy(g_bytes, player_guid_16b, 16u);
            g_bytes[0] ^= 0x5Au;
            has_g_bytes = true;
        }
        Il2CppObject *pg_obj = create_participant_guid_obj(has_g_bytes ? g_bytes : NULL);
        if (pg_obj) {
            write_obj_field(self, g_off_sess_gameplay_guid, pg_obj);
        }
        uint64_t new_g_hash = read_participant_guid_hash(self);
        if (new_g_hash == 0ULL) new_g_hash = g_hash;

        clear_acked_sets_on_session(self);
        if (g_active_net_server) {
            remove_stale_grace_sessions(g_active_net_server, self, b_hash, g_hash);
        }

        uint64_t now_ms = s2cp_now_ms();
        bool rebind_cs_locked = net_cs_enter_if_init();
        (void)s2cp_peer_table_rebind(&g_peer_table, b_hash, g_hash, 0ULL, new_conn_id, now_ms);
        s2cp_peer_slot_t *rebound = s2cp_peer_table_find_by_conn(&g_peer_table, new_conn_id);
        if (rebound && new_g_hash != 0ULL) {
            rebound->gameplay_guid_hash = new_g_hash;
        }
        uint32_t hb_seq = (uint32_t)InterlockedIncrement(&g_heartbeat_seq);
        uint32_t rtt_ms = g_rtt_tracker.rtt_ms;
        net_cs_leave_if_init(rebind_cs_locked);

        s2cp_log(1, "R7 Host rebound reconnecting peer to ServerPlayerSession (conn=%d, backendHash=0x%016llX)",
                 new_conn_id, (unsigned long long)p_hash);

        /* Targeted REJOIN_OK + CampaignStarted + SNAPSHOT to this peer only */
        s2cp_frame_t hb;
        memset(&hb, 0, sizeof(hb));
        hb.msg_type                    = S2CP_MSG_HEARTBEAT;
        hb.body.heartbeat.seq          = hb_seq;
        hb.body.heartbeat.timestamp_ms = now_ms;
        hb.body.heartbeat.rtt_ms       = rtt_ms;
        hb.body.heartbeat.flags        = S2CP_HB_FLAG_REJOIN_OK;
        (void)send_s2cp_frame_targeted(true, self, new_conn_id, &hb);

        bool camp_started = false;
        if (g_active_net_server &&
            read_bool_field(g_active_net_server, g_off_netsrv_started, &camp_started) &&
            camp_started) {
            (void)send_targeted_campaign_started(g_active_net_server, self);
        }

        s2cp_resync_snapshot_t snap;
        if (s2cp_gameplay_export_resync_state(&snap)) {
            s2cp_frame_t sframe;
            memset(&sframe, 0, sizeof(sframe));
            sframe.msg_type = S2CP_MSG_RESYNC;
            fill_resync_msg_from_snapshot(&sframe.body.resync, S2CP_RESYNC_OP_SNAPSHOT, 0u, &snap);
            (void)send_s2cp_frame_targeted(true, self, new_conn_id, &sframe);
            send_active_rival_event_targeted(self, new_conn_id);
            send_host_config_sync_targeted(self, new_conn_id);
        }

        if (g_cls_player_verify_resp && g_il2cpp.object_new) {
            Il2CppObject *resp = g_il2cpp.object_new(g_cls_player_verify_resp);
            if (resp) {
                if (g_mi_pvr_ctor0) {
                    bool ok = false;
                    (void)s2cp_il2cpp_invoke_safe(g_mi_pvr_ctor0, resp, NULL, &ok);
                }
                write_f32_field(resp, g_off_pvr_timestamp, get_unscaled_time_safe());
                write_bool_field(resp, g_off_pvr_verified, true);
                write_obj_field(resp, g_off_pvr_gameplay_guid, read_obj_field(self, g_off_sess_gameplay_guid));
                return resp;
            }
        }
    }

    Il2CppObject *res = orig_sess_verify ? orig_sess_verify(self, player_guid_16b, mi) : NULL;
    if (res && self && new_conn_id >= 0) {
        bool verified = false;
        (void)read_bool_field(self, g_off_sess_verified, &verified);
        if (verified) {
            uint64_t sb = read_guid_hash_field(self, g_off_sess_backend_guid);
            uint64_t sg = read_participant_guid_hash(self);
            bool upsert_cs_locked = net_cs_enter_if_init();
            (void)s2cp_peer_table_upsert_active(&g_peer_table, new_conn_id, 0ULL, sb, sg, s2cp_now_ms());
            net_cs_leave_if_init(upsert_cs_locked);
        }
    }
    return res;
}

/* ---------------- N4 Serialization & Gameplay Lifecycle Hooks ---------------- */

static void hk_pickup_def(Il2CppObject *self, Il2CppObject *model, const MethodInfo *mi) {
    if (self) g_active_pickup_cli = self;
    if (is_n4_bypass_active()) {
        if (orig_pickup_def) orig_pickup_def(self, model, mi);
        return;
    }
    if (!self || !model || !s2cp_is_readable_ptr(model, 16u)) {
        s2cp_log(2, "N4 Guarded null DefaultPickupCreationModel in CreatePickup");
        return;
    }
    void *args[1] = { model };
    bool threw = false;
    if (!invoke_n4_guarded(mi ? mi : g_mi_pickup_def, self, args, &threw)) {
        uint32_t tick = (uint32_t)InterlockedCompareExchange(&g_current_tick, 0, 0);
        uint64_t now_ms = s2cp_now_ms();
        bool cs_locked = net_cs_enter_if_init();
        uint32_t aux = alloc_defer_aux(self, model, NULL, 0);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue_timed(&g_defer_queue, S2CP_DEFER_PICKUP_DEFAULT,
                                           (uint64_t)(uintptr_t)model, tick, tick, now_ms,
                                           (uint64_t)(uintptr_t)self, aux,
                                           on_defer_expire_cb, NULL);
        }
        net_cs_leave_if_init(cs_locked);
        s2cp_log(1, "N4 Deferred out-of-order DefaultPickup (tick=%u, managedExc=%d)",
                 (unsigned)tick, threw ? 1 : 0);
    }
}

static void hk_pickup_wep(Il2CppObject *self, Il2CppObject *model, const MethodInfo *mi) {
    if (self) g_active_pickup_cli = self;
    if (is_n4_bypass_active()) {
        if (orig_pickup_wep) orig_pickup_wep(self, model, mi);
        return;
    }
    if (!self || !model || !s2cp_is_readable_ptr(model, 16u)) {
        s2cp_log(2, "N4 Guarded null WeaponPickupCreationModel in CreatePickup");
        return;
    }
    void *args[1] = { model };
    bool threw = false;
    if (!invoke_n4_guarded(mi ? mi : g_mi_pickup_wep, self, args, &threw)) {
        uint32_t tick = (uint32_t)InterlockedCompareExchange(&g_current_tick, 0, 0);
        uint64_t now_ms = s2cp_now_ms();
        bool cs_locked = net_cs_enter_if_init();
        uint32_t aux = alloc_defer_aux(self, model, NULL, 0);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue_timed(&g_defer_queue, S2CP_DEFER_PICKUP_WEAPON,
                                           (uint64_t)(uintptr_t)model, tick, tick, now_ms,
                                           (uint64_t)(uintptr_t)self, aux,
                                           on_defer_expire_cb, NULL);
        }
        net_cs_leave_if_init(cs_locked);
        s2cp_log(1, "N4 Deferred out-of-order WeaponPickup (tick=%u, managedExc=%d)",
                 (unsigned)tick, threw ? 1 : 0);
    }
}

static void hk_pickup_upd(Il2CppObject *self, const MethodInfo *mi) {
    if (self) g_active_pickup_cli = self;
    (void)InterlockedIncrement(&g_current_tick);
    if (orig_pickup_upd) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_pickup_upd(self, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    drain_deferred_queue();
}

static void hk_pickup_on_wep_created(Il2CppObject *self, Il2CppObject *weapon, const MethodInfo *mi) {
    if (self) g_active_pickup_cli = self;
    if (orig_pickup_on_wep_created) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_pickup_on_wep_created(self, weapon, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    drain_deferred_queue();
}

static void hk_pickup_cli_cleanup(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_pickup_cli_cleanup) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_pickup_cli_cleanup(self, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    if (g_active_pickup_cli == self) {
        g_active_pickup_cli = NULL;
    }
    cli_debounce_clear(0);
}

static void hk_act_trig(Il2CppObject *self, Il2CppObject *model, Il2CppObject *sender, const MethodInfo *mi) {
    if (is_n4_bypass_active()) {
        if (orig_act_trig) orig_act_trig(self, model, sender, mi);
        return;
    }
    if (!self || !model || !s2cp_is_readable_ptr(model, 16u)) {
        s2cp_log(2, "N4 Guarded null model in TryApplyReceivedTrigger");
        return;
    }
    void *args[2] = { model, sender };
    bool threw = false;
    if (!invoke_n4_guarded(mi ? mi : g_mi_act_trig, self, args, &threw)) {
        uint32_t tick = (uint32_t)InterlockedCompareExchange(&g_current_tick, 0, 0);
        uint64_t now_ms = s2cp_now_ms();
        bool cs_locked = net_cs_enter_if_init();
        uint32_t aux = alloc_defer_aux(self, model, sender, 0);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue_timed(&g_defer_queue, S2CP_DEFER_ACTION_TRIGGER,
                                           (uint64_t)(uintptr_t)model, tick, tick, now_ms,
                                           (uint64_t)(uintptr_t)self, aux,
                                           on_defer_expire_cb, NULL);
        }
        net_cs_leave_if_init(cs_locked);
        s2cp_log(1, "N4 Deferred out-of-order ActionTrigger (tick=%u, managedExc=%d)",
                 (unsigned)tick, threw ? 1 : 0);
    }
}

static void hk_act_create(Il2CppObject *self, Il2CppObject *model, Il2CppObject *sender, const MethodInfo *mi) {
    if (is_n4_bypass_active()) {
        if (orig_act_create) orig_act_create(self, model, sender, mi);
        return;
    }
    if (!self || !model || !s2cp_is_readable_ptr(model, 16u)) {
        return;
    }
    void *args[2] = { model, sender };
    bool threw = false;
    if (!invoke_n4_guarded(mi ? mi : g_mi_act_create, self, args, &threw)) {
        uint32_t tick = (uint32_t)InterlockedCompareExchange(&g_current_tick, 0, 0);
        uint64_t now_ms = s2cp_now_ms();
        bool cs_locked = net_cs_enter_if_init();
        uint32_t aux = alloc_defer_aux(self, model, sender, 0);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue_timed(&g_defer_queue, S2CP_DEFER_ACTION_CREATE,
                                           (uint64_t)(uintptr_t)model, tick, tick, now_ms,
                                           (uint64_t)(uintptr_t)self, aux,
                                           on_defer_expire_cb, NULL);
        }
        net_cs_leave_if_init(cs_locked);
        s2cp_log(1, "N4 Deferred out-of-order TryCreateAction (tick=%u, managedExc=%d)",
                 (unsigned)tick, threw ? 1 : 0);
    }
}

static void hk_act_upd(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_act_upd) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_act_upd(self, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    drain_deferred_queue();
}

static void hk_shop_init(Il2CppObject *self, int32_t popup_id, const MethodInfo *mi) {
    if (is_n4_bypass_active()) {
        if (orig_shop_init) orig_shop_init(self, popup_id, mi);
        return;
    }
    if (!self || !s2cp_is_readable_ptr(self, 16u)) {
        return;
    }
    if (!shop_creation_id_exists(self, popup_id)) {
        uint32_t tick = (uint32_t)InterlockedCompareExchange(&g_current_tick, 0, 0);
        uint64_t now_ms = s2cp_now_ms();
        bool cs_locked = net_cs_enter_if_init();
        uint32_t aux = alloc_defer_aux(self, NULL, NULL, popup_id);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue_timed(&g_defer_queue, S2CP_DEFER_SHOP_INIT,
                                           (uint64_t)(uint32_t)popup_id, tick, tick, now_ms,
                                           (uint64_t)(uintptr_t)self, aux,
                                           on_defer_expire_cb, NULL);
        }
        net_cs_leave_if_init(cs_locked);
        s2cp_log(1, "N4 Deferred out-of-order ShopHandler init (popupId=%d missing in _receivedShopCreationIDs)",
                 popup_id);
        return;
    }

    void *args[1] = { &popup_id };
    bool threw = false;
    (void)invoke_n4_guarded(mi ? mi : g_mi_shop_init, self, args, &threw);
}

static void hk_shop_upd(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_shop_upd) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_shop_upd(self, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    drain_deferred_queue();
}

static void hk_campaign_end(Il2CppObject *self, const MethodInfo *mi) {
    if (is_n4_bypass_active()) {
        if (orig_campaign_end) orig_campaign_end(self, mi);
        return;
    }
    bool cs_locked = net_cs_enter_if_init();
    g_defer_epoch++;
    s2cp_defer_clear(&g_defer_queue, on_defer_expire_cb, NULL);
    s2cp_peer_table_init(&g_peer_table);
    g_host_event_ring_count = 0u;
    g_client_last_event_seq = 0u;
    g_client_replay_bitmap64 = 0ULL;
    g_last_resync_req_ms = 0ULL;
    clear_all_replay_backoffs_locked();
    memset(g_cli_pickup_debounce, 0, sizeof(g_cli_pickup_debounce));
    s2cp_reconnect_on_loading_screen_hide(&g_reconnect_fsm);
    g_reconnect_fsm.mp_connect_pending = false;
    net_cs_leave_if_init(cs_locked);

    InterlockedExchange(&g_is_host, 0);
    InterlockedExchange(&g_is_multiplayer, 0);
    g_active_net_client     = NULL;
    g_active_net_server     = NULL;
    g_active_steam_p2p      = NULL;
    g_active_steam_srv_p2p  = NULL;
    g_active_direct_p2p     = NULL;
    g_active_direct_srv_p2p = NULL;
    g_active_pickup_cli     = NULL;

    if (!self || !s2cp_is_readable_ptr(self, 32u)) {
        if (!detect_mp_lobby_state(NULL, NULL)) {
            clear_remote_host_config_if_safe_outside_run("OnGameManagerCampaignEnd_NullSelf");
        }
        return;
    }
    if (g_off_s2net_gamemanager >= 0) {
        Il2CppObject *gm = read_obj_field(self, g_off_s2net_gamemanager);
        if (!gm || !s2cp_is_readable_ptr(gm, 16u)) {
            s2cp_log(1, "N4 Guarded S2NetworkManager.OnGameManagerCampaignEnd (null GameManager)");
            if (!detect_mp_lobby_state(NULL, NULL)) {
                clear_remote_host_config_if_safe_outside_run("OnGameManagerCampaignEnd_NullGM");
            }
            return;
        }
    }

    bool threw = false;
    if (!invoke_n4_guarded(mi ? mi : g_mi_campaign_end, self, NULL, &threw)) {
        s2cp_log(1, "N4 Caught NRE/fault in S2NetworkManager.OnGameManagerCampaignEnd (managedExc=%d)",
                 threw ? 1 : 0);
    }
    if (!detect_mp_lobby_state(NULL, NULL)) {
        clear_remote_host_config_if_safe_outside_run("OnGameManagerCampaignEnd");
    }
}

static void hk_s2net_graceful_disc(Il2CppObject *self, const MethodInfo *mi) {
    bool cs_locked = net_cs_enter_if_init();
    s2cp_reconnect_on_intentional_leave(&g_reconnect_fsm);
    net_cs_leave_if_init(cs_locked);
    if (orig_s2net_graceful_disc) orig_s2net_graceful_disc(self, mi);
}

static void hk_minimap_rot(Il2CppObject *self, float input_rot, const MethodInfo *mi) {
    float norm = s2cp_normalize_minimap_rotation(
        input_rot, g_cfg.lock_minimap_north, s2cp_net_is_multiplayer());
    if (orig_minimap_rot) orig_minimap_rot(self, norm, mi);
}

static void hk_minimap_show(Il2CppObject *self, uint8_t show, const MethodInfo *mi) {
    if (orig_minimap_show) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_minimap_show(self, show, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    if (show != 0u && g_cfg.lock_minimap_north && s2cp_net_is_multiplayer()) {
        apply_minimap_north_lock(self);
    }
}

static void hk_minimap_upd(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_minimap_upd) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_minimap_upd(self, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    if (g_cfg.lock_minimap_north && s2cp_net_is_multiplayer()) {
        apply_minimap_north_lock(self);
    }
}

/* ---------------- R1 EntityAsk Warning Rate-Limit & R3 Pickup Reliability Hooks ---------------- */

static void hk_entity_host_recv(Il2CppObject *self, Il2CppObject *model, Il2CppObject *session, const MethodInfo *mi) {
    bool set_tls = (g_entity_ask_tls != TLS_OUT_OF_INDEXES);
    void *prev_tls = set_tls ? TlsGetValue(g_entity_ask_tls) : NULL;
    if (set_tls) {
        TlsSetValue(g_entity_ask_tls, (void *)(uintptr_t)1);
    }
    if (orig_entity_host_recv) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_entity_host_recv(self, model, session, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    if (set_tls) {
        TlsSetValue(g_entity_ask_tls, prev_tls);
    }
}

static void hk_debug_log_warn(Il2CppObject *msg, const MethodInfo *mi) {
    if (g_entity_ask_tls != TLS_OUT_OF_INDEXES &&
        TlsGetValue(g_entity_ask_tls) != NULL &&
        msg && g_cls_string && g_il2cpp.object_get_class &&
        g_il2cpp.object_get_class(msg) == g_cls_string) {
        char buf[256];
        il2cpp_string_to_utf8((Il2CppString *)msg, buf, sizeof(buf));
        if (strstr(buf, "EntityAsk") != NULL) {
            uint64_t now_ms = s2cp_now_ms();
            bool suppress = false;
            uint32_t flushed = 0u;

            if (g_net_cs_init) {
                EnterCriticalSection(&g_net_cs);
                if (g_entity_ask_warn_seen < 3u) {
                    g_entity_ask_warn_seen++;
                    g_entity_ask_warn_win_ms = now_ms;
                } else if (now_ms >= g_entity_ask_warn_win_ms &&
                           (now_ms - g_entity_ask_warn_win_ms) >= 30000ULL) {
                    flushed = g_entity_ask_warn_suppressed;
                    g_entity_ask_warn_suppressed = 0u;
                    g_entity_ask_warn_win_ms = now_ms;
                } else {
                    g_entity_ask_warn_suppressed++;
                    suppress = true;
                }
                LeaveCriticalSection(&g_net_cs);
            }
            if (flushed > 0u) {
                s2cp_log(2, "R1 Suppressed %u EntityAsk log-churn warnings in last 30s window",
                         (unsigned)flushed);
            }
            if (suppress) {
                return;
            }
        }
    }
    if (orig_debug_log_warn) {
        orig_debug_log_warn(msg, mi);
    }
}

static void hk_def_pickup_upd(Il2CppObject *self, const MethodInfo *mi) {
    if (s2cp_net_is_multiplayer() && self && s2cp_is_readable_ptr(self, 64u)) {
        if (g_off_def_self_destruct >= 0) {
            bool has_lifetime = false;
            if (read_bool_field(self, g_off_def_self_destruct, &has_lifetime) && has_lifetime) {
                write_bool_field(self, g_off_def_self_destruct, false);
            }
        }
        if (g_off_def_destruct_timer >= 0) {
            float t = 0.0f;
            if (read_f32_field(self, g_off_def_destruct_timer, &t) && t < 60.0f) {
                write_f32_field(self, g_off_def_destruct_timer, 90.0f);
            }
        }
    }
    if (orig_def_pickup_upd) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_def_pickup_upd(self, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
}

static void filter_host_confirm_list(Il2CppObject *host_mgr,
                                     Il2CppObject *list,
                                     int32_t prev_count,
                                     int32_t eid_off,
                                     const char *list_label) {
    if (!host_mgr || !list || prev_count < 0 || eid_off < 0) {
        return;
    }
    int32_t new_count = get_list_size(list);
    for (int32_t i = new_count - 1; i >= prev_count; --i) {
        Il2CppObject *elem = get_list_elem(list, i);
        int32_t pickup_eid = -1;
        if (elem && read_i32_field(elem, eid_off, &pickup_eid) && pickup_eid > 0) {
            if (is_pickup_still_active_on_host(host_mgr, pickup_eid)) {
                if (list_remove_at(list, i)) {
                    s2cp_log(1, "R3 Filtered unconsumed Host confirmation in %s (eid=%d remains active)",
                             list_label, pickup_eid);
                }
            }
        }
    }
}

static void hk_pickup_host_recv(Il2CppObject *self, Il2CppObject *model, Il2CppObject *session, const MethodInfo *mi) {
    bool filter_active = (s2cp_net_is_multiplayer() && self && s2cp_is_readable_ptr(self, 64u));
    Il2CppObject *picked_list   = NULL;
    Il2CppObject *recycled_list = NULL;
    Il2CppObject *sent_alt_list = NULL;
    int32_t prev_picked   = -1;
    int32_t prev_recycled = -1;
    int32_t prev_sent_alt = -1;

    if (filter_active) {
        if (g_off_pickup_host_picked >= 0) {
            picked_list = read_obj_field(self, g_off_pickup_host_picked);
            if (picked_list) prev_picked = get_list_size(picked_list);
        }
        if (g_off_pickup_host_recycled >= 0) {
            recycled_list = read_obj_field(self, g_off_pickup_host_recycled);
            if (recycled_list) prev_recycled = get_list_size(recycled_list);
        }
        if (g_off_pickup_host_sent_alt >= 0) {
            sent_alt_list = read_obj_field(self, g_off_pickup_host_sent_alt);
            if (sent_alt_list) prev_sent_alt = get_list_size(sent_alt_list);
        }
    }

    if (orig_pickup_host_recv) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_pickup_host_recv(self, model, session, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }

    if (filter_active) {
        filter_host_confirm_list(self, picked_list, prev_picked, g_off_def_model_eid, "_itemsPickedUpModels");
        filter_host_confirm_list(self, recycled_list, prev_recycled, g_off_rec_model_eid, "_itemsRecycledModels");
        filter_host_confirm_list(self, sent_alt_list, prev_sent_alt, g_off_def_model_eid, "_pickedupSinceLastSend");
    }
}

static void hk_pickup_host_cleanup(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_pickup_host_cleanup) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_pickup_host_cleanup(self, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    cli_debounce_clear(0);
}

static void prepare_client_pickup_retry(Il2CppObject *pickup_ctrl,
                                        int32_t source_off,
                                        Il2CppObject *collector,
                                        uint8_t is_remote,
                                        bool *out_skip) {
    *out_skip = false;
    if (!s2cp_net_is_multiplayer() || s2cp_net_is_host() || is_remote != 0u ||
        !pickup_ctrl || !collector || !s2cp_is_readable_ptr(collector, 64u)) {
        return;
    }
    bool is_local_player = false;
    if (g_off_entity_is_local >= 0 &&
        (!read_bool_field(collector, g_off_entity_is_local, &is_local_player) || !is_local_player)) {
        return;
    }
    int32_t pickup_eid = get_pickup_entity_id(pickup_ctrl, source_off);
    if (pickup_eid <= 0) return;

    if (!cli_debounce_allow_and_record(pickup_eid, s2cp_now_ms())) {
        *out_skip = true;
        return;
    }

    if (g_active_pickup_cli && g_off_pickup_cli_sent >= 0 &&
        s2cp_is_readable_ptr(g_active_pickup_cli, 64u)) {
        Il2CppObject *sent_set = read_obj_field(g_active_pickup_cli, g_off_pickup_cli_sent);
        if (sent_set) {
            if (coll_remove_int(sent_set, pickup_eid)) {
                s2cp_log(2, "R3 Cleared _alreadySentEntityPickup for retryable pickup eid=%d",
                         pickup_eid);
            }
        }
    }
}

static void hk_def_pickup_pickup(Il2CppObject *self, Il2CppObject *collector, uint8_t is_remote, const MethodInfo *mi) {
    bool skip = false;
    prepare_client_pickup_retry(self, g_off_def_source, collector, is_remote, &skip);
    if (skip) return;

    if (orig_def_pickup_pickup) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_def_pickup_pickup(self, collector, is_remote, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
}

static void hk_wep_pickup_pickup(Il2CppObject *self, Il2CppObject *collector, uint8_t is_remote, const MethodInfo *mi) {
    bool skip = false;
    prepare_client_pickup_retry(self, g_off_wep_source, collector, is_remote, &skip);
    if (skip) return;

    if (orig_wep_pickup_pickup) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_wep_pickup_pickup(self, collector, is_remote, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
}

static void hk_interaction_remove(Il2CppObject *self, Il2CppObject *interactible, const MethodInfo *mi) {
    if (orig_interaction_remove) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            orig_interaction_remove(self, interactible, mi);
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
        }
    }
    if (!interactible || !s2cp_is_readable_ptr(interactible, 64u) || !g_il2cpp.object_get_class) {
        return;
    }
    Il2CppClass *icls = g_il2cpp.object_get_class(interactible);
    if (icls == g_cls_def_pickup) {
        int32_t eid = get_pickup_entity_id(interactible, g_off_def_source);
        if (eid > 0) {
            cli_debounce_clear(eid);
            if (g_active_pickup_cli && g_off_pickup_cli_sent >= 0 &&
                s2cp_is_readable_ptr(g_active_pickup_cli, 64u)) {
                Il2CppObject *sent_set = read_obj_field(g_active_pickup_cli, g_off_pickup_cli_sent);
                if (sent_set) (void)coll_remove_int(sent_set, eid);
            }
        }
        write_bool_field(interactible, g_off_def_is_setup, false);
        write_bool_field(interactible, g_off_def_self_destruct, false);
        write_f32_field(interactible, g_off_def_destruct_timer, 0.0f);
        if (g_off_def_interacted_ids >= 0) {
            Il2CppObject *ids = read_obj_field(interactible, g_off_def_interacted_ids);
            if (ids) coll_clear(ids);
        }
    } else if (icls == g_cls_wep_pickup) {
        int32_t eid = get_pickup_entity_id(interactible, g_off_wep_source);
        if (eid > 0) {
            cli_debounce_clear(eid);
            if (g_active_pickup_cli && g_off_pickup_cli_sent >= 0 &&
                s2cp_is_readable_ptr(g_active_pickup_cli, 64u)) {
                Il2CppObject *sent_set = read_obj_field(g_active_pickup_cli, g_off_pickup_cli_sent);
                if (sent_set) (void)coll_remove_int(sent_set, eid);
            }
        }
        write_bool_field(interactible, g_off_wep_is_setup, false);
    }
}

/* ---------------- R7 Lobby & Loading Screen Hooks (UniTask sret ABI) ---------------- */

static void hk_lobby_mismatch(Il2CppObject *self, Il2CppObject *pending, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    if (g_cfg.enable_netcode_fixes && g_mi_lobby_clear_mismatch && self) {
        s2cp_log(2, "S2LobbyManager.SetPendingModMismatch intercepted -> ClearPendingModMismatch");
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_lobby_clear_mismatch, self, NULL, &ok);
        return;
    }
    if (orig_lobby_mismatch) orig_lobby_mismatch(self, pending, mi);
}

static void hk_lobby_joined(Il2CppObject *self, Il2CppObject *lobby_info, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    if (orig_lobby_joined) orig_lobby_joined(self, lobby_info, mi);
    capture_bookmark_from_lobby_info(lobby_info, NULL);

    bool cs_locked = net_cs_enter_if_init();
    g_lobby_role           = S2CP_LOBBY_ROLE_CLIENT;
    g_lobby_is_host        = false;
    g_has_remote_host_cfg  = false;
    g_remote_host_seq      = 0u;
    g_remote_host_hash     = 0u;
    memset(&g_remote_host_cfg, 0, sizeof(g_remote_host_cfg));
    net_cs_leave_if_init(cs_locked);

    bool is_host = false;
    if (detect_mp_lobby_state(lobby_info, &is_host)) {
        cs_locked = net_cs_enter_if_init();
        g_lobby_role    = is_host ? S2CP_LOBBY_ROLE_HOST : S2CP_LOBBY_ROLE_CLIENT;
        g_lobby_is_host = is_host;
        net_cs_leave_if_init(cs_locked);
        if (!is_host) {
            poll_steam_lobby_config_if_client(true, lobby_info);
        }
    }
}

static void hk_lobby_updated(Il2CppObject *self, Il2CppObject *lobby_info, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    if (orig_lobby_updated) orig_lobby_updated(self, lobby_info, mi);
    capture_bookmark_from_lobby_info(lobby_info, NULL);

    bool is_host = false;
    if (!detect_mp_lobby_state(lobby_info, &is_host)) {
        clear_remote_host_config_if_safe_outside_run("UpdateMultiplayerLobby_SoloOrNone");
        return;
    }

    bool cs_locked = net_cs_enter_if_init();
    g_lobby_role    = is_host ? S2CP_LOBBY_ROLE_HOST : S2CP_LOBBY_ROLE_CLIENT;
    g_lobby_is_host = is_host;
    s2cp_config_t host_cfg = g_local_cfg_init ? g_local_cfg : g_cfg;
    uint16_t seq = (g_host_config_seq == 0u) ? 1u : g_host_config_seq;
    net_cs_leave_if_init(cs_locked);

    if (is_host) {
        push_host_config_to_steam_lobby(&host_cfg, seq, lobby_info, false);
    } else {
        poll_steam_lobby_config_if_client(true, lobby_info);
    }
}

static uint8_t hk_lobby_created(Il2CppObject *self, Il2CppObject *lobby_info, Il2CppObject *password, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    uint8_t ret = orig_lobby_created ? orig_lobby_created(self, lobby_info, password, mi) : 0u;
    char pwd[64];
    il2cpp_string_to_utf8((Il2CppString *)password, pwd, sizeof(pwd));
    capture_bookmark_from_lobby_info(lobby_info, pwd);

    if (ret != 0u) {
        s2cp_net_clear_remote_host_config();
        bool cs_locked = net_cs_enter_if_init();
        g_lobby_role             = S2CP_LOBBY_ROLE_HOST;
        g_lobby_is_host          = true;
        g_last_pushed_lobby_id   = 0ULL;
        g_last_pushed_peers_sig  = 0ULL;
        s2cp_config_t host_cfg   = g_local_cfg_init ? g_local_cfg : g_cfg;
        uint16_t seq             = (g_host_config_seq == 0u) ? 1u : g_host_config_seq;
        net_cs_leave_if_init(cs_locked);
        push_host_config_to_steam_lobby(&host_cfg, seq, lobby_info, false);
    }
    return ret;
}

/* UniTask<LobbyJoinResult> JoinOtherMultiplayerLobby(LobbyBase lobbyBase, string password) */
static void *hk_lobby_join_other(void *sret,
                                 Il2CppObject *self,
                                 Il2CppObject *lobby_base,
                                 Il2CppObject *password,
                                 const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    clear_remote_host_config_if_safe_outside_run("JoinOtherMultiplayerLobby");
    char pwd[64];
    il2cpp_string_to_utf8((Il2CppString *)password, pwd, sizeof(pwd));
    bool cs_locked = net_cs_enter_if_init();
    g_lobby_role    = S2CP_LOBBY_ROLE_CLIENT;
    g_lobby_is_host = false;
    s2cp_reconnect_bookmark_save(&g_reconnect_fsm, false, 0ULL, 0ULL, NULL, pwd, NULL, 0ULL, s2cp_now_ms());
    s2cp_reconnect_on_connect_begin(&g_reconnect_fsm, s2cp_now_ms());
    net_cs_leave_if_init(cs_locked);

    if (orig_lobby_join_other) {
        return orig_lobby_join_other(sret, self, lobby_base, password, mi);
    }
    return sret;
}

static void hk_lobby_non_joined(Il2CppObject *self, int32_t status, Il2CppObject *lobby_base, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    /* LobbyJoinResult.AlreadyInLobby == 4 */
    if (g_cfg.enable_netcode_fixes && status == 4 && self && lobby_base) {
        bool cs_locked = net_cs_enter_if_init();
        bool should_retry = !g_in_non_joined_retry && s2cp_reconnect_on_already_in_lobby(&g_reconnect_fsm);
        if (should_retry) {
            g_in_non_joined_retry = true;
        }
        char pwd[64];
        memcpy(pwd, g_reconnect_fsm.bookmark.lobby_password, sizeof(pwd));
        net_cs_leave_if_init(cs_locked);
        if (should_retry) {
            s2cp_log(1, "R7 HandleNonJoinedStatus(AlreadyInLobby): clearing stale lobby and retrying JoinOtherMultiplayerLobby once");
            leave_platform_and_ffg_lobby(self);
            if (g_mi_lobby_join_other) {
                Il2CppString *pwd_str = (pwd[0] != '\0' && g_il2cpp.string_new)
                                            ? g_il2cpp.string_new(pwd)
                                            : NULL;
                void *args[2] = { lobby_base, pwd_str };
                bool ok = false;
                (void)s2cp_il2cpp_invoke_safe(g_mi_lobby_join_other, self, args, &ok);
            }
            cs_locked = net_cs_enter_if_init();
            g_in_non_joined_retry = false;
            net_cs_leave_if_init(cs_locked);
            return;
        }
    }
    if (orig_lobby_non_joined) orig_lobby_non_joined(self, status, lobby_base, mi);
}

static void *hk_lobby_leave_ffg(void *sret, Il2CppObject *self, Il2CppObject *response, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    if (orig_lobby_leave_ffg) {
        return orig_lobby_leave_ffg(sret, self, response, mi);
    }
    return sret;
}

static void *hk_lobby_leave(void *sret,
                            Il2CppObject *self,
                            uint8_t is_app_quit,
                            uint8_t force_leave,
                            const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_reconnect_on_intentional_leave(&g_reconnect_fsm);
    net_cs_leave_if_init(cs_locked);
    void *ret = orig_lobby_leave ? orig_lobby_leave(sret, self, is_app_quit, force_leave, mi) : sret;
    clear_remote_host_config_if_safe_outside_run("LeaveLobby");
    return ret;
}

static void *hk_lobby_leave_mp(void *sret, Il2CppObject *self, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_reconnect_on_intentional_leave(&g_reconnect_fsm);
    net_cs_leave_if_init(cs_locked);
    void *ret = orig_lobby_leave_mp ? orig_lobby_leave_mp(sret, self, mi) : sret;
    clear_remote_host_config_if_safe_outside_run("LeaveMultiplayerLobby");
    return ret;
}

static void hk_lobby_removed(Il2CppObject *self, int32_t removed_type, const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    if (self && g_off_lobby_mgr_lobby >= 0) {
        Il2CppObject *cur_lobby = read_obj_field(self, g_off_lobby_mgr_lobby);
        if (cur_lobby) {
            capture_bookmark_from_lobby_info(cur_lobby, NULL);
        }
    }
    if (orig_lobby_removed) orig_lobby_removed(self, removed_type, mi);
    clear_remote_host_config_if_safe_outside_run("RemovedFromMultiplayerLobby");
}

static uint8_t hk_lobby_open_sp(Il2CppObject *self,
                                Il2CppObject *in_campaign,
                                uint8_t in_hot_start,
                                const MethodInfo *mi) {
    g_active_lobby_mgr = self;
    uint8_t ret = orig_lobby_open_sp ? orig_lobby_open_sp(self, in_campaign, in_hot_start, mi) : 0u;
    clear_remote_host_config_if_safe_outside_run("OpenSinglePlayerLobby");
    return ret;
}

static void hk_steam_mgr_update(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_steam_mgr_update) orig_steam_mgr_update(self, mi);
    poll_steam_lobby_config_if_client(false, NULL);
}

static void *hk_loading_show3(void *sret,
                              Il2CppObject *self,
                              Il2CppObject *ls,
                              uint8_t skip_fading,
                              int32_t reason,
                              const MethodInfo *mi) {
    g_active_loading_mgr = self;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_reconnect_on_loading_screen_show(&g_reconnect_fsm, s2cp_now_ms());
    net_cs_leave_if_init(cs_locked);
    if (orig_loading_show3) {
        return orig_loading_show3(sret, self, ls, skip_fading, reason, mi);
    }
    return sret;
}

static void *hk_loading_disable(void *sret, Il2CppObject *self, const MethodInfo *mi) {
    g_active_loading_mgr = self;
    bool cs_locked = net_cs_enter_if_init();
    s2cp_reconnect_on_loading_screen_hide(&g_reconnect_fsm);
    net_cs_leave_if_init(cs_locked);
    if (orig_loading_disable) {
        return orig_loading_disable(sret, self, mi);
    }
    return sret;
}

static void hk_diff_rem_nondrop(Il2CppObject *list, const MethodInfo *mi) {
    if (g_cfg.unlock_all_modifiers_in_lobby) {
        return;
    }
    if (orig_diff_rem_nondrop) orig_diff_rem_nondrop(list, mi);
}

static void hk_diff_rem_excl(Il2CppObject *list, const MethodInfo *mi) {
    if (g_cfg.unlock_all_modifiers_in_lobby) {
        return;
    }
    if (orig_diff_rem_excl) orig_diff_rem_excl(list, mi);
}

/* ---------------- Hook Installation & Public Net Helpers ---------------- */

static bool install_il2cpp_hook(s2cp_hook_t *hk,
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
        s2cp_log(0, "ERR: Failed to install hook %s at RVA 0x%llX", label,
                 (unsigned long long)s2cp_il2cpp_rva(ptr));
        return false;
    }
    s2cp_log(1, "Hooked %-46s RVA=0x%llX (patch=%zuB)",
             label, (unsigned long long)s2cp_il2cpp_rva(ptr), hk->patch_size);
    return true;
}

bool s2cp_net_hooks_install(void) {
    if (!g_net_cs_init) {
        InitializeCriticalSection(&g_net_cs);
        g_net_cs_init = true;
    }
    EnterCriticalSection(&g_net_cs);
    if (!g_local_cfg_init) {
        g_local_cfg = g_cfg;
        s2cp_config_sanitize(&g_local_cfg);
        g_local_cfg_init = true;
    }
    g_has_remote_host_cfg    = false;
    g_remote_host_seq        = 0u;
    g_remote_host_hash       = 0u;
    memset(&g_remote_host_cfg, 0, sizeof(g_remote_host_cfg));
    g_host_config_seq        = 1u;
    g_lobby_role             = S2CP_LOBBY_ROLE_NONE;
    g_lobby_is_host          = false;
    g_last_lobby_poll_ms     = 0ULL;
    g_last_lobby_req_ms      = 0ULL;
    g_last_pushed_lobby_id   = 0ULL;
    g_last_pushed_seq        = 0u;
    g_last_pushed_cfg_hash   = 0u;
    g_last_pushed_peers_sig  = 0ULL;
    g_client_cfg_req_last_ms = 0ULL;
    g_client_cfg_req_retries = 0u;
    LeaveCriticalSection(&g_net_cs);
    if (g_n4_bypass_tls == TLS_OUT_OF_INDEXES) {
        g_n4_bypass_tls = TlsAlloc();
    }
    if (g_entity_ask_tls == TLS_OUT_OF_INDEXES) {
        g_entity_ask_tls = TlsAlloc();
    }
    memset(g_defer_aux, 0, sizeof(g_defer_aux));
    memset(g_conn_timing, 0, sizeof(g_conn_timing));
    memset(g_rel_timing, 0, sizeof(g_rel_timing));
    memset(g_host_event_ring, 0, sizeof(g_host_event_ring));
    g_host_event_ring_count = 0u;
    clear_all_replay_backoffs_locked();
    memset(g_cli_pickup_debounce, 0, sizeof(g_cli_pickup_debounce));
    g_entity_ask_warn_seen       = 0u;
    g_entity_ask_warn_suppressed = 0u;
    g_entity_ask_warn_win_ms     = 0ULL;

    (void)rotate_session_nonce();
    uint64_t now_ms = s2cp_now_ms();
    s2cp_p2p_policy_init(&g_client_policy, &g_cfg, now_ms, g_session_nonce);
    s2cp_p2p_policy_init(&g_host_policy, &g_cfg, now_ms, g_session_nonce ^ 0x484F5354ULL);
    s2cp_keepalive_filter_init(&g_keepalive_filter,
                               g_cfg.keepalive_transient_threshold,
                               g_cfg.keepalive_window_ms);
    s2cp_defer_queue_init(&g_defer_queue, S2CP_DEFER_TTL_TICKS);
    s2cp_defer_queue_set_ttl_ms(&g_defer_queue, g_cfg.defer_timeout_ms);
    s2cp_rtt_tracker_init(&g_rtt_tracker);
    s2cp_peer_table_init(&g_peer_table);
    s2cp_desync_filter_init(&g_desync_filter, 2u);
    s2cp_reconnect_fsm_init(&g_reconnect_fsm, &g_cfg);

    g_cls_steam_p2p       = s2cp_il2cpp_find_class("Framework.dll", "Framework.Networked_Multiplayer.P2P", "SteamP2PConnector");
    g_cls_steam_srv_p2p   = s2cp_il2cpp_find_class("Framework.dll", "Framework.Networked_Multiplayer.P2P", "SteamP2PServerConnector");
    g_cls_direct_p2p      = s2cp_il2cpp_find_class("Framework.dll", "Framework.Networked_Multiplayer.P2P", "DirectP2PConnector");
    g_cls_direct_srv_p2p  = s2cp_il2cpp_find_class("Framework.dll", "Framework.Networked_Multiplayer.P2P", "DirectP2PServerConnector");
    g_cls_net_client      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Game.Networking", "GameplayNetworkManagerClient");
    g_cls_net_server      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Game.Networking", "GameplayNetworkManagerServer");
    g_cls_srv_session     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Networking", "ServerPlayerSession");
    g_cls_ffg_reader      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Networking.UnityTransport", "FFGStreamReader");
    g_cls_ffg_writer      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Networking.UnityTransport", "FFGStreamWriter");
    g_cls_ds_reader       = s2cp_il2cpp_find_class("Unity.Collections.dll", "Unity.Collections", "DataStreamReader");
    g_cls_ds_writer       = s2cp_il2cpp_find_class("Unity.Collections.dll", "Unity.Collections", "DataStreamWriter");
    g_cls_s2_net_mgr      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking", "S2NetworkManager");
    g_cls_pickup_ser      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Manager", "PickupSerializationManagerClient");
    g_cls_actions_ser_cli = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Manager", "ActionsSerializationManagerClient");
    g_cls_iactions_ser    = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Manager", "IActionsSerializationManager");
    g_cls_shops_ser       = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Manager", "ShopsSerializationManagerClient");
    g_cls_lobby_mgr       = s2cp_il2cpp_find_class("Synthetik2.dll", "Synthetik2", "S2LobbyManager");
    g_cls_s2_steam_mgr    = s2cp_il2cpp_find_class("Synthetik2.dll", "Synthetik2.CustomFramework.Platforms", "S2SteamManager");
    g_cls_loading_mgr     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.UI", "LoadingScreenManager");
    g_cls_fw_env          = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta", "FrameworkEnvironment");
    g_cls_campaign           = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.GameplayManagers", "Campaign");
    g_cls_time               = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Time");
    g_cls_part_guid          = s2cp_il2cpp_find_class("Framework.dll", "Framework.Meta.Lobby", "ParticipantGameplaySessionGuid");
    g_cls_player_verify_resp = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Networking", "PlayerVerifyResponse");
    g_cls_camp_started       = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Networking", "CampaignStarted");
    g_cls_string             = s2cp_il2cpp_find_class("mscorlib.dll", "System", "String");
    g_cls_pickup_host        = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Manager", "PickupSerializationManagerHost");
    g_cls_entity_host        = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Manager", "EntitySerializationManagerHost");
    g_cls_def_pickup         = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities.Interactibles", "DefaultPickupController");
    g_cls_wep_pickup         = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities.Interactibles", "WeaponPickupController");
    g_cls_interaction_mgr    = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities.Interactibles", "InteractionManager");
    g_cls_def_pickup_model   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Model", "DefaultPickupModel");
    g_cls_pickup_rec_model   = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Model", "PickupRecycleModel");
    g_cls_def_pickup_cre     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Model", "DefaultPickupCreationModel");
    g_cls_wep_pickup_cre     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Meta.Networking.Serialization.Model", "WeaponPickupCreationModel");
    g_cls_game_entity        = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Entities", "GameEntity");
    g_cls_unity_obj          = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Object");
    g_cls_game_object        = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "GameObject");
    g_cls_component          = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Component");
    g_cls_transform          = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Transform");
    g_cls_unity_debug        = s2cp_il2cpp_find_class("UnityEngine.CoreModule.dll", "UnityEngine", "Debug");

    if (g_il2cpp.game_assembly) {
        pfn_class_get_nested_types = (fn_il2cpp_class_get_nested_types_t)(uintptr_t)
            GetProcAddress(g_il2cpp.game_assembly, "il2cpp_class_get_nested_types");
        pfn_method_get_return_type = (fn_il2cpp_method_get_return_type_t)(uintptr_t)
            GetProcAddress(g_il2cpp.game_assembly, "il2cpp_method_get_return_type");
        pfn_class_from_type = (fn_il2cpp_class_from_type_t)(uintptr_t)
            GetProcAddress(g_il2cpp.game_assembly, "il2cpp_class_from_type");
        pfn_field_get_type = (fn_il2cpp_field_get_type_t)(uintptr_t)
            GetProcAddress(g_il2cpp.game_assembly, "il2cpp_field_get_type");
    }

    g_cls_pending_rel_msg = find_nested_class(g_cls_steam_srv_p2p, "PendingReliableMessage");
    if (!g_cls_pending_rel_msg) {
        g_cls_pending_rel_msg = find_nested_class(g_cls_steam_p2p, "PendingReliableMessage");
    }
    g_cls_rel_conn_state = find_nested_class(g_cls_steam_srv_p2p, "ReliableConnectionState");

    Il2CppClass *cls_backend_cli = s2cp_il2cpp_find_class("FFGClientSDK.dll", "FFGClientSDK.Core", "UnityFFGBackendClient");
    Il2CppClass *cls_lobby_svc   = s2cp_il2cpp_find_class("FFGClientSDK.dll", "FFGClientSDK.Core", "LobbyServiceBase");
    Il2CppClass *cls_minimap     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Minimap", "MinimapManager");
    Il2CppClass *cls_diff_helper = s2cp_il2cpp_find_class("Synthetik2.dll", "Synthetik2.Meta.Difficulty", "DifficultyModifierHelper");

    /* Resolve instance field offsets (no const/literal writes) */
    g_off_steam_retry_count     = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_connectRetryCount");
    g_off_unity_cached_ptr      = s2cp_il2cpp_get_field_offset(g_cls_unity_obj, "m_CachedPtr");
    g_off_minimap_parent        = s2cp_il2cpp_get_field_offset(cls_minimap, "_minimapParent");
    g_off_minimap_cam_target    = s2cp_il2cpp_get_field_offset(cls_minimap, "CameraTarget");
    g_off_pickup_host_picked    = s2cp_il2cpp_get_field_offset(g_cls_pickup_host, "_itemsPickedUpModels");
    g_off_pickup_host_recycled  = s2cp_il2cpp_get_field_offset(g_cls_pickup_host, "_itemsRecycledModels");
    g_off_pickup_host_sent_alt  = s2cp_il2cpp_get_field_offset(g_cls_pickup_host, "_pickedupSinceLastSend");
    g_off_pickup_host_active    = s2cp_il2cpp_get_field_offset(g_cls_pickup_host, "_activePickupsID");
    g_off_pickup_cli_sent       = s2cp_il2cpp_get_field_offset(g_cls_pickup_ser, "_alreadySentEntityPickup");
    g_off_pickup_cli_active     = s2cp_il2cpp_get_field_offset(g_cls_pickup_ser, "_activePickupsID");
    g_off_def_model_eid         = s2cp_il2cpp_get_field_offset(g_cls_def_pickup_model, "PickupEntityID");
    g_off_rec_model_eid         = s2cp_il2cpp_get_field_offset(g_cls_pickup_rec_model, "PickupEntityID");
    g_off_def_cre_eid           = s2cp_il2cpp_get_field_offset(g_cls_def_pickup_cre, "<EntityPickupID>k__BackingField");
    g_off_wep_cre_eid           = s2cp_il2cpp_get_field_offset(g_cls_wep_pickup_cre, "<EntityPickupID>k__BackingField");
    g_off_entity_id             = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<ID>k__BackingField");
    g_off_entity_is_local       = s2cp_il2cpp_get_field_offset(g_cls_game_entity, "<IsLocalPlayer>k__BackingField");
    g_off_def_self_destruct     = s2cp_il2cpp_get_field_offset(g_cls_def_pickup, "_selfDestructAfterDuraction");
    g_off_def_destruct_timer    = s2cp_il2cpp_get_field_offset(g_cls_def_pickup, "_destructionTimer");
    g_off_def_is_setup          = s2cp_il2cpp_get_field_offset(g_cls_def_pickup, "<IsSetup>k__BackingField");
    g_off_def_source            = s2cp_il2cpp_get_field_offset(g_cls_def_pickup, "<Source>k__BackingField");
    g_off_def_interacted_ids    = s2cp_il2cpp_get_field_offset(g_cls_def_pickup, "_alreadyInteractedWithEntityPersistentId");
    g_off_wep_is_setup          = s2cp_il2cpp_get_field_offset(g_cls_wep_pickup, "<IsSetup>k__BackingField");
    g_off_wep_source            = s2cp_il2cpp_get_field_offset(g_cls_wep_pickup, "<Source>k__BackingField");
    g_off_steam_next_retry      = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_nextConnectRetryTime");
    g_off_steam_retry_pending   = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_connectRetryPending");
    g_off_steam_waiting_relay   = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_waitingForRelay");
    g_off_steam_relay_start     = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_relayWaitStartTime");
    g_off_steam_conn_start      = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_connectAttemptStartTime");
    g_off_steam_last_msg_time   = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_lastMessageReceivedTime");
    g_off_steam_warn_shown      = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_noMessageReceivedWarningShown");
    g_off_steam_conn_state      = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "<ConnectionState>k__BackingField");
    g_off_steam_remote_id       = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_remoteSteamId");
    g_off_steam_pending_rel     = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_pendingReliableMessages");

    g_off_srv_connections       = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "_connections");
    g_off_srv_conn_steam_ids    = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "_connectionSteamIds");
    g_off_srv_handle_to_id      = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "_handleToId");
    g_off_srv_reliable_states   = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "_reliableStates");
    g_off_srv_waiting_relay     = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "_waitingForRelay");
    g_off_srv_relay_start       = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "_relayWaitStartTime");

    g_off_direct_last_msg_time  = s2cp_il2cpp_get_field_offset(g_cls_direct_p2p, "_lastMessageReceivedTime");
    g_off_direct_warn_shown     = s2cp_il2cpp_get_field_offset(g_cls_direct_p2p, "_noMessageReceivedWarningShown");
    g_off_direct_conn_state     = s2cp_il2cpp_get_field_offset(g_cls_direct_p2p, "<ConnectionState>k__BackingField");

    if (g_cls_pending_rel_msg) {
        g_off_relmsg_seq     = s2cp_il2cpp_get_field_offset(g_cls_pending_rel_msg, "Sequence");
        g_off_relmsg_first_t = s2cp_il2cpp_get_field_offset(g_cls_pending_rel_msg, "FirstSendTime");
        g_off_relmsg_last_t  = s2cp_il2cpp_get_field_offset(g_cls_pending_rel_msg, "LastSendTime");
    }
    if (g_cls_rel_conn_state) {
        g_off_relstate_pending = s2cp_il2cpp_get_field_offset(g_cls_rel_conn_state, "Pending");
    }
    s2cp_log(1, "Nested reliable offsets: seq=%d first=%d last=%d pending=%d",
             g_off_relmsg_seq, g_off_relmsg_first_t, g_off_relmsg_last_t, g_off_relstate_pending);

    g_off_netcli_client         = s2cp_il2cpp_get_field_offset(g_cls_net_client, "Client");
    g_off_netsrv_conn           = s2cp_il2cpp_get_field_offset(g_cls_net_server, "_gameplayServerNetworkConnector");
    g_off_netsrv_players        = s2cp_il2cpp_get_field_offset(g_cls_net_server, "PlayersList");
    g_off_netsrv_started        = s2cp_il2cpp_get_field_offset(g_cls_net_server, "_campaignStarted");
    g_off_netsrv_session_guid   = s2cp_il2cpp_get_field_offset(g_cls_net_server, "<SessionGUID>k__BackingField");

    if (g_cls_part_guid) {
        g_off_part_guid = s2cp_il2cpp_get_field_offset(g_cls_part_guid, "_guid");
    }
    if (g_cls_player_verify_resp) {
        g_off_pvr_timestamp     = s2cp_il2cpp_get_field_offset(g_cls_player_verify_resp, "TimeStamp");
        g_off_pvr_verified      = s2cp_il2cpp_get_field_offset(g_cls_player_verify_resp, "Verified");
        g_off_pvr_gameplay_guid = s2cp_il2cpp_get_field_offset(g_cls_player_verify_resp, "GameplaySessionGUID");
        g_off_pvr_entity_id     = s2cp_il2cpp_get_field_offset(g_cls_player_verify_resp, "PlayerEntityID");
    }
    if (g_cls_camp_started) {
        g_off_cs_loaded         = s2cp_il2cpp_get_field_offset(g_cls_camp_started, "Loaded");
        g_off_cs_seed           = s2cp_il2cpp_get_field_offset(g_cls_camp_started, "CampaignSeed");
        g_off_cs_player_eid     = s2cp_il2cpp_get_field_offset(g_cls_camp_started, "PlayerEntityID");
        g_off_cs_host_guid      = s2cp_il2cpp_get_field_offset(g_cls_camp_started, "HostGameplaySessionGuid");
        g_off_cs_backend_guids  = s2cp_il2cpp_get_field_offset(g_cls_camp_started, "BackendGUIDs");
        g_off_cs_gameplay_guids = s2cp_il2cpp_get_field_offset(g_cls_camp_started, "GameplayGUIDs");
        if (pfn_field_get_type && pfn_class_from_type && g_il2cpp.class_get_field_from_name) {
            FieldInfo *fb = g_il2cpp.class_get_field_from_name(g_cls_camp_started, "BackendGUIDs");
            if (fb) g_cls_list_guid = pfn_class_from_type(pfn_field_get_type(fb));
            FieldInfo *fg = g_il2cpp.class_get_field_from_name(g_cls_camp_started, "GameplayGUIDs");
            if (fg) g_cls_list_part_guid = pfn_class_from_type(pfn_field_get_type(fg));
        }
    }

    g_off_sess_backend_guid     = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "BackendSessionGUID");
    g_off_sess_gameplay_guid    = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "GameplaySessionGUID");
    g_off_sess_conn_id          = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "NetworkConnectionID");
    g_off_sess_gamemode_state   = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "GameModeState");
    g_off_sess_verified         = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "Verified");
    g_off_sess_graceful         = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "_gracefulDisconnected");
    g_off_sess_wrong_msgs       = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "_wrongMessagesBeforeConnectionAsk");
    g_off_sess_acked_created    = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "AckedCreatedEntities");
    g_off_sess_acked_removed    = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "AckedRemovedEntities");
    g_off_sess_acked_wep        = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "AckedWeaponCreations");
    g_off_sess_acked_act_create = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "AckedActionCreations");
    g_off_sess_acked_act_rem    = s2cp_il2cpp_get_field_offset(g_cls_srv_session, "AckedActionRemovals");

    g_off_reader_ds             = s2cp_il2cpp_get_field_offset(g_cls_ffg_reader, "Reader");
    g_off_reader_raw            = s2cp_il2cpp_get_field_offset(g_cls_ffg_reader, "RawBuffer");
    g_off_reader_count          = s2cp_il2cpp_get_field_offset(g_cls_ffg_reader, "CountInstance");
    g_off_ds_reader_buf         = s2cp_il2cpp_get_field_offset(g_cls_ds_reader, "m_BufferPtr");
    g_off_ds_reader_len         = s2cp_il2cpp_get_field_offset(g_cls_ds_reader, "m_Length");
    g_off_writer_ds             = s2cp_il2cpp_get_field_offset(g_cls_ffg_writer, "Writer");

    g_off_s2net_gamemanager     = s2cp_il2cpp_get_field_offset(g_cls_s2_net_mgr, "<GameManager>k__BackingField");
    g_off_shops_recv_ids        = s2cp_il2cpp_get_field_offset(g_cls_shops_ser, "_receivedShopCreationIDs");
    g_off_lobby_mgr_lobby       = s2cp_il2cpp_get_field_offset(g_cls_lobby_mgr, "_lobby");
    g_off_lobby_mgr_state       = s2cp_il2cpp_get_field_offset(g_cls_lobby_mgr, "_state");
    if (g_cls_s2_steam_mgr) {
        g_off_steam_mgr_lobby = s2cp_il2cpp_get_field_offset(g_cls_s2_steam_mgr, "currentSteamLobby");
        if (g_off_steam_mgr_lobby < 0) {
            g_off_steam_mgr_lobby = s2cp_il2cpp_get_field_offset(g_cls_s2_steam_mgr, "<currentSteamLobby>k__BackingField");
        }
        if (g_off_steam_mgr_lobby < 0) {
            g_off_steam_mgr_lobby = s2cp_il2cpp_get_field_offset(g_cls_s2_steam_mgr, "_currentSteamLobby");
        }
    }

    if (g_cls_fw_env && g_il2cpp.class_get_field_from_name) {
        g_fld_fw_platform_mgr = g_il2cpp.class_get_field_from_name(g_cls_fw_env, "PlatformManager");
        g_fld_fw_lobby_mgr    = g_il2cpp.class_get_field_from_name(g_cls_fw_env, "LobbyManager");
    }
    if (g_cls_loading_mgr && g_il2cpp.class_get_field_from_name) {
        g_fld_loading_instance = g_il2cpp.class_get_field_from_name(g_cls_loading_mgr, "_instance");
    }

    /* Resolve MethodInfo helpers */
    g_mi_time_unscaled         = s2cp_il2cpp_find_method(g_cls_time, "get_unscaledTime", 0);
    raw_time_unscaled          = (fn_time_unscaled_t)s2cp_il2cpp_get_method_ptr(g_mi_time_unscaled);

    g_mi_steam_get_writer      = s2cp_il2cpp_find_method(g_cls_steam_p2p, "GetStreamWriter", 0);
    g_mi_steam_ret_writer      = s2cp_il2cpp_find_method(g_cls_steam_p2p, "ReturnStreamWriter", 1);
    g_mi_steam_send_msg        = s2cp_il2cpp_find_method_by_param_type(g_cls_steam_p2p, "SendMessage", 3, 1, "FFGStreamWriter");
    g_mi_steam_start_attempt   = s2cp_il2cpp_find_method(g_cls_steam_p2p, "StartConnectAttempt", 0);
    g_mi_steam_clear_reliable  = s2cp_il2cpp_find_method(g_cls_steam_p2p, "ClearReliableState", 0);

    g_mi_direct_get_writer     = s2cp_il2cpp_find_method(g_cls_direct_p2p, "GetStreamWriter", 0);
    g_mi_direct_ret_writer     = s2cp_il2cpp_find_method(g_cls_direct_p2p, "ReturnStreamWriter", 1);
    g_mi_direct_send_msg       = s2cp_il2cpp_find_method_by_param_type(g_cls_direct_p2p, "SendMessage", 3, 1, "FFGStreamWriter");
    g_mi_direct_create_conn    = s2cp_il2cpp_find_method(g_cls_direct_p2p, "CreateAndConnect", 1);

    g_mi_srv_get_writer        = s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "GetStreamWriter", 0);
    g_mi_srv_ret_writer        = s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "ReturnStreamWriter", 1);
    g_mi_srv_send_msg          = s2cp_il2cpp_find_method_by_param_type(g_cls_steam_srv_p2p, "SendMessage", 3, 1, "FFGStreamWriter");
    g_mi_direct_srv_send_msg   = s2cp_il2cpp_find_method_by_param_type(g_cls_direct_srv_p2p, "SendMessage", 3, 1, "FFGStreamWriter");

    g_mi_ds_write_bytes        = s2cp_il2cpp_find_method(g_cls_ds_writer, "WriteBytesInternal", 2);
    g_mi_ds_write_byte         = s2cp_il2cpp_find_method(g_cls_ds_writer, "WriteByte", 1);
    g_mi_lobby_clear_mismatch  = s2cp_il2cpp_find_method(g_cls_lobby_mgr, "ClearPendingModMismatch", 0);
    g_mi_lobby_join_other      = s2cp_il2cpp_find_method(g_cls_lobby_mgr, "JoinOtherMultiplayerLobby", 2);
    g_mi_lobby_leave_ffg       = s2cp_il2cpp_find_method(g_cls_lobby_mgr, "LeaveFFGLobby", 1);
    g_mi_lobby_my_part         = find_method_hier(g_cls_lobby_mgr, "get_MyLobbyParticipant", 0);
    g_mi_lobby_parts           = find_method_hier(g_cls_lobby_mgr, "get_LobbyParticipants", 0);
    g_mi_lobby_open_sp         = find_method_hier(g_cls_lobby_mgr, "OpenSinglePlayerLobby", 2);
    g_mi_steam_mgr_update      = g_cls_s2_steam_mgr ? find_method_hier(g_cls_s2_steam_mgr, "Update", 0) : NULL;
    g_mi_loading_disable       = s2cp_il2cpp_find_method(g_cls_loading_mgr, "DisableLoadingScreen", 0);
    g_mi_fw_get_campaign       = s2cp_il2cpp_find_method(g_cls_fw_env, "get_Campaign", 0);
    g_mi_campaign_end_2        = s2cp_il2cpp_find_method(g_cls_campaign, "EndCampaign", 2);
    g_mi_part_guid_ctor0       = s2cp_il2cpp_find_method(g_cls_part_guid, ".ctor", 0);
    g_mi_part_guid_ctor1       = s2cp_il2cpp_find_method(g_cls_part_guid, ".ctor", 1);
    g_mi_pvr_ctor0             = s2cp_il2cpp_find_method(g_cls_player_verify_resp, ".ctor", 0);
    g_mi_camp_started_ctor     = s2cp_il2cpp_find_method(g_cls_camp_started, ".ctor", 0);
    g_mi_camp_started_ser      = s2cp_il2cpp_find_method(g_cls_camp_started, "Serialize", 1);
    g_mi_netsrv_get_writer     = s2cp_il2cpp_find_method(g_cls_net_server, "GetStreamWriterFromPool", 0);
    g_mi_netsrv_ret_writer     = s2cp_il2cpp_find_method(g_cls_net_server, "ReturnStreamWriterToPool", 1);
    g_mi_list_guid_ctor        = s2cp_il2cpp_find_method(g_cls_list_guid, ".ctor", 0);
    g_mi_list_guid_add         = s2cp_il2cpp_find_method(g_cls_list_guid, "Add", 1);
    g_mi_list_pguid_ctor       = s2cp_il2cpp_find_method(g_cls_list_part_guid, ".ctor", 0);
    g_mi_list_pguid_add        = s2cp_il2cpp_find_method(g_cls_list_part_guid, "Add", 1);

    const MethodInfo *mi_cannot_verify = s2cp_il2cpp_find_method(cls_lobby_svc, "SendPlayerCannotVerifyGameServer", 0);
    if (mi_cannot_verify && pfn_method_get_return_type && pfn_class_from_type) {
        const Il2CppType *ret_t = pfn_method_get_return_type(mi_cannot_verify);
        if (ret_t) {
            g_cls_task_bool = pfn_class_from_type(ret_t);
            if (g_cls_task_bool) {
                g_mi_task_bool_ctor = s2cp_il2cpp_find_method(g_cls_task_bool, ".ctor", 1);
            }
        }
    }

    g_mi_pickup_def            = s2cp_il2cpp_find_method_by_param_type(g_cls_pickup_ser, "CreatePickup", 1, 0, "DefaultPickupCreationModel");
    g_mi_pickup_wep            = s2cp_il2cpp_find_method_by_param_type(g_cls_pickup_ser, "CreatePickup", 1, 0, "WeaponPickupCreationModel");
    g_mi_act_trig              = s2cp_il2cpp_find_method(g_cls_iactions_ser, "TryApplyReceivedTrigger", 2);
    g_mi_act_create            = s2cp_il2cpp_find_method(g_cls_iactions_ser, "TryCreateAction", 2);
    g_mi_shop_init             = s2cp_il2cpp_find_method(g_cls_shops_ser, "TryToInitializeShopHandler", 1);
    g_mi_campaign_end          = s2cp_il2cpp_find_method(g_cls_s2_net_mgr, "OnGameManagerCampaignEnd", 0);

    g_mi_go_get_transform      = s2cp_il2cpp_find_method(g_cls_game_object, "get_transform", 0);
    g_mi_comp_get_transform    = s2cp_il2cpp_find_method(g_cls_component, "get_transform", 0);
    g_mi_tr_get_position       = s2cp_il2cpp_find_method(g_cls_transform, "get_position", 0);
    g_mi_tr_get_local_scale    = s2cp_il2cpp_find_method(g_cls_transform, "get_localScale", 0);
    g_mi_tr_set_local_pos      = s2cp_il2cpp_find_method(g_cls_transform, "set_localPosition", 1);
    g_mi_tr_set_local_rot      = s2cp_il2cpp_find_method(g_cls_transform, "set_localRotation", 1);

    g_mi_cli_send = s2cp_il2cpp_find_method(g_cls_net_client, "Send", 4);
    g_mi_srv_send = s2cp_il2cpp_find_method(g_cls_net_server, "Send", 4);
    raw_cli_send  = (fn_net_send_t)s2cp_il2cpp_get_method_ptr(g_mi_cli_send);
    raw_srv_send  = (fn_net_send_t)s2cp_il2cpp_get_method_ptr(g_mi_srv_send);

    int installed = 0;

    if (g_cfg.enable_netcode_fixes) {
        (void)widen_reliable_window_in_class(g_cls_steam_p2p, "SteamP2PConnector");
        (void)widen_reliable_window_in_class(g_cls_steam_srv_p2p, "SteamP2PServerConnector");

        installed += install_il2cpp_hook(&g_hk_steam_ctor, "SteamP2PConnector..ctor",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, ".ctor", 0), hk_steam_ctor, (void **)&orig_steam_ctor) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_sched_retry, "SteamP2PConnector.ScheduleConnectRetry",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "ScheduleConnectRetry", 0), hk_steam_sched_retry, (void **)&orig_steam_sched_retry) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_warn, "SteamP2PConnector.CheckNoMessage",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "CheckNoMessageReceivedWarning", 0), hk_steam_warn, (void **)&orig_steam_warn) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_connect, "SteamP2PConnector.CreateAndConnect",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "CreateAndConnect", 1), hk_steam_connect, (void **)&orig_steam_connect) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_start_attempt, "SteamP2PConnector.StartConnectAttempt",
            g_mi_steam_start_attempt, hk_steam_start_attempt, (void **)&orig_steam_start_attempt) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_dispatch, "SteamP2PConnector.DispatchGameplayPayload",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "DispatchGameplayPayload", 3), hk_steam_dispatch, (void **)&orig_steam_dispatch) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_fetch, "SteamP2PConnector.Fetch",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "Fetch", 0), hk_steam_fetch, (void **)&orig_steam_fetch) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_resends, "SteamP2PConnector.ProcessReliableResends",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "ProcessReliableResends", 0), hk_steam_resends, (void **)&orig_steam_resends) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_disable, "SteamP2PConnector.OnDisable",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "OnDisable", 0), hk_steam_disable, (void **)&orig_steam_disable) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_destroy, "SteamP2PConnector.OnDestroy",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "OnDestroy", 0), hk_steam_destroy, (void **)&orig_steam_destroy) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_disc_all, "SteamP2PConnector.DisconnectAll",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "DisconnectAll", 0), hk_steam_disc_all, (void **)&orig_steam_disc_all) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_srv_ctor, "SteamP2PServerConnector..ctor",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, ".ctor", 0), hk_srv_ctor, (void **)&orig_srv_ctor) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_srv_fetch, "SteamP2PServerConnector.Fetch",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "Fetch", 0), hk_srv_fetch, (void **)&orig_srv_fetch) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_srv_resends, "SteamP2PServerConnector.ProcessReliableResends",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "ProcessReliableResends", 0), hk_srv_resends, (void **)&orig_srv_resends) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_srv_disc_player, "SteamP2PServerConnector.DisconnectPlayer",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "DisconnectPlayer", 1), hk_srv_disc_player, (void **)&orig_srv_disc_player) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_srv_disable, "SteamP2PServerConnector.OnDisable",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "OnDisable", 0), hk_srv_disable, (void **)&orig_srv_disable) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_srv_destroy, "SteamP2PServerConnector.OnDestroy",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "OnDestroy", 0), hk_srv_destroy, (void **)&orig_srv_destroy) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_srv_disc_all, "SteamP2PServerConnector.DisconnectAll",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "DisconnectAll", 0), hk_srv_disc_all, (void **)&orig_srv_disc_all) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_direct_ctor, "DirectP2PConnector..ctor",
            s2cp_il2cpp_find_method(g_cls_direct_p2p, ".ctor", 0), hk_direct_ctor, (void **)&orig_direct_ctor) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_warn, "DirectP2PConnector.CheckNoMessage",
            s2cp_il2cpp_find_method(g_cls_direct_p2p, "CheckNoMessageReceivedWarning", 0), hk_direct_warn, (void **)&orig_direct_warn) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_connect, "DirectP2PConnector.CreateAndConnect",
            g_mi_direct_create_conn, hk_direct_connect, (void **)&orig_direct_connect) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_disable, "DirectP2PConnector.OnDisable",
            s2cp_il2cpp_find_method(g_cls_direct_p2p, "OnDisable", 0), hk_direct_disable, (void **)&orig_direct_disable) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_disc_all, "DirectP2PConnector.DisconnectAll",
            s2cp_il2cpp_find_method(g_cls_direct_p2p, "DisconnectAll", 0), hk_direct_disc_all, (void **)&orig_direct_disc_all) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_direct_srv_disc_player, "DirectP2PServerConnector.DisconnectPlayer",
            s2cp_il2cpp_find_method(g_cls_direct_srv_p2p, "DisconnectPlayer", 1), hk_direct_srv_disc_player, (void **)&orig_direct_srv_disc_player) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_srv_disable, "DirectP2PServerConnector.OnDisable",
            s2cp_il2cpp_find_method(g_cls_direct_srv_p2p, "OnDisable", 0), hk_direct_srv_disable, (void **)&orig_direct_srv_disable) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_srv_disc_all, "DirectP2PServerConnector.DisconnectAll",
            s2cp_il2cpp_find_method(g_cls_direct_srv_p2p, "DisconnectAll", 0), hk_direct_srv_disc_all, (void **)&orig_direct_srv_disc_all) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_force_disc, "UnityFFGBackendClient.ForceDisconnect",
            s2cp_il2cpp_find_method(cls_backend_cli, "ForceDisconnect", 1), hk_force_disc, (void **)&orig_force_disc) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_cannot_verify, "LobbyServiceBase.SendPlayerCannotVerify",
            mi_cannot_verify, hk_cannot_verify, (void **)&orig_cannot_verify) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_pickup_def, "PickupSerClient.CreatePickup(Default)",
            g_mi_pickup_def, hk_pickup_def, (void **)&orig_pickup_def) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_wep, "PickupSerClient.CreatePickup(Weapon)",
            g_mi_pickup_wep, hk_pickup_wep, (void **)&orig_pickup_wep) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_upd, "PickupSerClient.ComponentUpdate",
            s2cp_il2cpp_find_method(g_cls_pickup_ser, "ComponentUpdate", 0), hk_pickup_upd, (void **)&orig_pickup_upd) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_on_wep_created, "PickupSerClient.OnNotLocalWeaponCreated",
            s2cp_il2cpp_find_method(g_cls_pickup_ser, "OnNotLocalWeaponCreated", 1), hk_pickup_on_wep_created, (void **)&orig_pickup_on_wep_created) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_cli_cleanup, "PickupSerClient.Cleanup",
            s2cp_il2cpp_find_method(g_cls_pickup_ser, "Cleanup", 0), hk_pickup_cli_cleanup, (void **)&orig_pickup_cli_cleanup) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_host_recv, "PickupSerHost.ReceiveModel",
            s2cp_il2cpp_find_method(g_cls_pickup_host, "ReceiveModel", 2), hk_pickup_host_recv, (void **)&orig_pickup_host_recv) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_host_cleanup, "PickupSerHost.Cleanup",
            s2cp_il2cpp_find_method(g_cls_pickup_host, "Cleanup", 0), hk_pickup_host_cleanup, (void **)&orig_pickup_host_cleanup) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_def_pickup_upd, "DefaultPickupController.Update",
            s2cp_il2cpp_find_method(g_cls_def_pickup, "Update", 0), hk_def_pickup_upd, (void **)&orig_def_pickup_upd) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_def_pickup_pickup, "DefaultPickupController.Pickup",
            s2cp_il2cpp_find_method(g_cls_def_pickup, "Pickup", 2), hk_def_pickup_pickup, (void **)&orig_def_pickup_pickup) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_wep_pickup_pickup, "WeaponPickupController.Pickup",
            s2cp_il2cpp_find_method(g_cls_wep_pickup, "Pickup", 2), hk_wep_pickup_pickup, (void **)&orig_wep_pickup_pickup) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_interaction_remove, "InteractionManager.RemoveInteractible",
            s2cp_il2cpp_find_method(g_cls_interaction_mgr, "RemoveInteractible", 1), hk_interaction_remove, (void **)&orig_interaction_remove) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_entity_host_recv, "EntitySerHost.ReceiveModel",
            s2cp_il2cpp_find_method(g_cls_entity_host, "ReceiveModel", 2), hk_entity_host_recv, (void **)&orig_entity_host_recv) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_debug_log_warn, "UnityEngine.Debug.LogWarning(1)",
            s2cp_il2cpp_find_method(g_cls_unity_debug, "LogWarning", 1), hk_debug_log_warn, (void **)&orig_debug_log_warn) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_act_trig, "IActionsSer.TryApplyReceivedTrigger",
            g_mi_act_trig, hk_act_trig, (void **)&orig_act_trig) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_act_create, "IActionsSer.TryCreateAction",
            g_mi_act_create, hk_act_create, (void **)&orig_act_create) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_act_upd, "ActionsSerClient.ComponentUpdate",
            s2cp_il2cpp_find_method(g_cls_actions_ser_cli, "ComponentUpdate", 0), hk_act_upd, (void **)&orig_act_upd) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_shop_init, "ShopsSerClient.TryToInitializeShopHandler",
            g_mi_shop_init, hk_shop_init, (void **)&orig_shop_init) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_shop_upd, "ShopsSerClient.ComponentUpdate",
            s2cp_il2cpp_find_method(g_cls_shops_ser, "ComponentUpdate", 0), hk_shop_upd, (void **)&orig_shop_upd) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_campaign_end, "S2NetworkManager.OnGameManagerCampaignEnd",
            g_mi_campaign_end, hk_campaign_end, (void **)&orig_campaign_end) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_s2net_graceful_disc, "S2NetworkManager.SendGracefulDisconnect",
            s2cp_il2cpp_find_method(g_cls_s2_net_mgr, "SendGracefulDisconnect", 0), hk_s2net_graceful_disc, (void **)&orig_s2net_graceful_disc) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_minimap_rot, "MinimapManager.SetRotation",
            s2cp_il2cpp_find_method(cls_minimap, "SetRotation", 1), hk_minimap_rot, (void **)&orig_minimap_rot) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_minimap_show, "MinimapManager.ShowMap",
            s2cp_il2cpp_find_method(cls_minimap, "ShowMap", 1), hk_minimap_show, (void **)&orig_minimap_show) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_minimap_upd, "MinimapManager.Update",
            s2cp_il2cpp_find_method(cls_minimap, "Update", 0), hk_minimap_upd, (void **)&orig_minimap_upd) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_lobby_mismatch, "S2LobbyManager.SetPendingModMismatch",
            s2cp_il2cpp_find_method(g_cls_lobby_mgr, "SetPendingModMismatch", 1), hk_lobby_mismatch, (void **)&orig_lobby_mismatch) ? 1 : 0;
    }

    /* S2CP transport, R7 lobby/reconnect, and server session hooks */
    installed += install_il2cpp_hook(&g_hk_cli_init, "GameplayNetClient.Initialize",
        s2cp_il2cpp_find_method(g_cls_net_client, "Initialize", 1), hk_cli_init, (void **)&orig_cli_init) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_destroy, "GameplayNetClient.OnDestroy",
        s2cp_il2cpp_find_method(g_cls_net_client, "OnDestroy", 0), hk_cli_destroy, (void **)&orig_cli_destroy) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_connected, "GameplayNetClient.OnConnected",
        s2cp_il2cpp_find_method(g_cls_net_client, "OnConnected", 0), hk_cli_connected, (void **)&orig_cli_connected) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_disconn, "GameplayNetClient.Client_Disconnected",
        s2cp_il2cpp_find_method(g_cls_net_client, "Client_Disconnected", 0), hk_cli_disconn, (void **)&orig_cli_disconn) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_recv, "GameplayNetClient.Client_MessageReceived",
        s2cp_il2cpp_find_method(g_cls_net_client, "Client_MessageReceived", 2), hk_cli_recv, (void **)&orig_cli_recv) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_update, "GameplayNetClient.Update",
        s2cp_il2cpp_find_method(g_cls_net_client, "Update", 0), hk_cli_update, (void **)&orig_cli_update) ? 1 : 0;

    installed += install_il2cpp_hook(&g_hk_srv_init, "GameplayNetServer.Initialize",
        s2cp_il2cpp_find_method(g_cls_net_server, "Initialize", 1), hk_srv_init, (void **)&orig_srv_init) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_cli_conn, "GameplayNetServer.ClientConnected",
        s2cp_il2cpp_find_method(g_cls_net_server, "ClientManager_ClientConnected", 1), hk_srv_cli_conn, (void **)&orig_srv_cli_conn) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_cli_disconn, "GameplayNetServer.ClientDisconnected",
        s2cp_il2cpp_find_method(g_cls_net_server, "ClientManager_ClientDisconnected", 1), hk_srv_cli_disconn, (void **)&orig_srv_cli_disconn) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_mgr_disc_player, "GameplayNetServer.DisconnectPlayer",
        s2cp_il2cpp_find_method(g_cls_net_server, "DisconnectPlayer", 1), hk_srv_mgr_disc_player, (void **)&orig_srv_mgr_disc_player) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_recv, "GameplayNetServer.OnMessageReceived",
        s2cp_il2cpp_find_method(g_cls_net_server, "OnMessageReceived", 2), hk_srv_recv, (void **)&orig_srv_recv) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_fallback, "GameplayNetServer.StartFallbackForPlayers",
        s2cp_il2cpp_find_method(g_cls_net_server, "StartFallbackForPlayers", 0), hk_srv_fallback, (void **)&orig_srv_fallback) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_update, "GameplayNetServer.Update",
        s2cp_il2cpp_find_method(g_cls_net_server, "Update", 0), hk_srv_update, (void **)&orig_srv_update) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_stop_cleanup, "GameplayNetServer.StopAndCleanup",
        s2cp_il2cpp_find_method(g_cls_net_server, "StopAndCleanup", 0), hk_srv_stop_cleanup, (void **)&orig_srv_stop_cleanup) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_camp_ended, "GameplayNetServer.OnServerCampaignEnded",
        s2cp_il2cpp_find_method(g_cls_net_server, "OnServerCampaignEnded", 1), hk_srv_camp_ended, (void **)&orig_srv_camp_ended) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_app_quit, "GameplayNetServer.OnApplicationQuit",
        s2cp_il2cpp_find_method(g_cls_net_server, "OnApplicationQuit", 0), hk_srv_app_quit, (void **)&orig_srv_app_quit) ? 1 : 0;

    installed += install_il2cpp_hook(&g_hk_sess_recv, "ServerPlayerSession.Client_MessageReceived",
        s2cp_il2cpp_find_method(g_cls_srv_session, "Client_MessageReceived", 1), hk_sess_recv, (void **)&orig_sess_recv) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_sess_verify, "ServerPlayerSession.VerifyConnectingPlayerP2P",
        s2cp_il2cpp_find_method(g_cls_srv_session, "VerifyConnectingPlayerAsP2PHost", 1), hk_sess_verify, (void **)&orig_sess_verify) ? 1 : 0;

    /* R7 Lobby & LoadingScreen hooks (disambiguated overloads + UniTask sret) */
    installed += install_il2cpp_hook(&g_hk_lobby_joined, "S2LobbyManager.JoinedMultiplayerLobby",
        s2cp_il2cpp_find_method_by_param_type(g_cls_lobby_mgr, "JoinedMultiplayerLobby", 1, 0, "S2LobbyInfo"),
        hk_lobby_joined, (void **)&orig_lobby_joined) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_updated, "S2LobbyManager.UpdateMultiplayerLobby",
        s2cp_il2cpp_find_method_by_param_type(g_cls_lobby_mgr, "UpdateMultiplayerLobby", 1, 0, "ILobbyInfo"),
        hk_lobby_updated, (void **)&orig_lobby_updated) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_created, "S2LobbyManager.CreatedMultiplayerLobby",
        s2cp_il2cpp_find_method(g_cls_lobby_mgr, "CreatedMultiplayerLobby", 2), hk_lobby_created, (void **)&orig_lobby_created) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_join_other, "S2LobbyManager.JoinOtherMultiplayerLobby",
        g_mi_lobby_join_other, hk_lobby_join_other, (void **)&orig_lobby_join_other) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_non_joined, "S2LobbyManager.HandleNonJoinedStatus",
        s2cp_il2cpp_find_method(g_cls_lobby_mgr, "HandleNonJoinedStatus", 2), hk_lobby_non_joined, (void **)&orig_lobby_non_joined) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_leave_ffg, "S2LobbyManager.LeaveFFGLobby",
        g_mi_lobby_leave_ffg, hk_lobby_leave_ffg, (void **)&orig_lobby_leave_ffg) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_leave, "S2LobbyManager.LeaveLobby",
        s2cp_il2cpp_find_method(g_cls_lobby_mgr, "LeaveLobby", 2), hk_lobby_leave, (void **)&orig_lobby_leave) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_leave_mp, "S2LobbyManager.LeaveMultiplayerLobby",
        s2cp_il2cpp_find_method(g_cls_lobby_mgr, "LeaveMultiplayerLobby", 0), hk_lobby_leave_mp, (void **)&orig_lobby_leave_mp) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_lobby_removed, "S2LobbyManager.RemovedFromMultiplayerLobby",
        s2cp_il2cpp_find_method(g_cls_lobby_mgr, "RemovedFromMultiplayerLobby", 1), hk_lobby_removed, (void **)&orig_lobby_removed) ? 1 : 0;

    installed += install_il2cpp_hook(&g_hk_lobby_open_sp, "S2LobbyManager.OpenSinglePlayerLobby",
        g_mi_lobby_open_sp, hk_lobby_open_sp, (void **)&orig_lobby_open_sp) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_steam_mgr_update, "S2SteamManager.Update",
        g_mi_steam_mgr_update, hk_steam_mgr_update, (void **)&orig_steam_mgr_update) ? 1 : 0;

    installed += install_il2cpp_hook(&g_hk_loading_show3, "LoadingScreenManager.ShowLoadingScreen(3)",
        s2cp_il2cpp_find_method(g_cls_loading_mgr, "ShowLoadingScreen", 3), hk_loading_show3, (void **)&orig_loading_show3) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_loading_disable, "LoadingScreenManager.DisableLoadingScreen",
        g_mi_loading_disable, hk_loading_disable, (void **)&orig_loading_disable) ? 1 : 0;

    if (g_cfg.unlock_all_modifiers_in_lobby && cls_diff_helper) {
        installed += install_il2cpp_hook(&g_hk_diff_rem_nondrop, "DiffModHelper.RemoveNonDroppable",
            s2cp_il2cpp_find_method(cls_diff_helper, "RemoveNonDroppableModifiers", 1), hk_diff_rem_nondrop, (void **)&orig_diff_rem_nondrop) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_diff_rem_excl, "DiffModHelper.RemoveExcluded",
            s2cp_il2cpp_find_method(cls_diff_helper, "RemoveExcludedModifiers", 1), hk_diff_rem_excl, (void **)&orig_diff_rem_excl) ? 1 : 0;
    }

    s2cp_log(1, "Net hooks installed: %d active", installed);
    return installed > 0;
}

void s2cp_net_hooks_shutdown(void) {
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        g_defer_epoch++;
        s2cp_defer_clear(&g_defer_queue, on_defer_expire_cb, NULL);
        s2cp_peer_table_init(&g_peer_table);
        g_net_cs_init = false;
        LeaveCriticalSection(&g_net_cs);
        DeleteCriticalSection(&g_net_cs);
    }
    if (g_n4_bypass_tls != TLS_OUT_OF_INDEXES) {
        TlsFree(g_n4_bypass_tls);
        g_n4_bypass_tls = TLS_OUT_OF_INDEXES;
    }
    if (g_entity_ask_tls != TLS_OUT_OF_INDEXES) {
        TlsFree(g_entity_ask_tls);
        g_entity_ask_tls = TLS_OUT_OF_INDEXES;
    }
    g_active_pickup_cli = NULL;
}

bool s2cp_net_is_host(void) {
    return InterlockedCompareExchange(&g_is_host, 0, 0) != 0;
}

bool s2cp_net_is_multiplayer(void) {
    return InterlockedCompareExchange(&g_is_multiplayer, 0, 0) != 0;
}

bool s2cp_net_broadcast_event(const s2cp_triggered_event_t *evt) {
    if (!evt || !s2cp_net_is_multiplayer() || !s2cp_net_is_host()) {
        return false;
    }
    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type = S2CP_MSG_EVENT_TRIGGER;
    s2cp_event_to_wire(evt, &frame.body.event_trigger);

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        g_host_event_ring[evt->event_seq % S2CP_EVENT_RING_CAP] = frame.body.event_trigger;
        if (g_host_event_ring_count < S2CP_EVENT_RING_CAP) {
            g_host_event_ring_count++;
        }
        LeaveCriticalSection(&g_net_cs);
    }

    return send_s2cp_frame_via_transport(true, &frame);
}

void s2cp_net_on_level_reset(uint32_t new_seed) {
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        g_client_last_event_seq  = 0u;
        g_client_replay_bitmap64 = 0ULL;
        g_last_resync_req_ms     = 0ULL;
        g_desync_filter.consecutive_mismatches = 0u;
        clear_all_replay_backoffs_locked();
        memset(g_cli_pickup_debounce, 0, sizeof(g_cli_pickup_debounce));
        LeaveCriticalSection(&g_net_cs);
    } else {
        g_client_last_event_seq  = 0u;
        g_client_replay_bitmap64 = 0ULL;
        g_last_resync_req_ms     = 0ULL;
        g_desync_filter.consecutive_mismatches = 0u;
        clear_all_replay_backoffs_locked();
        memset(g_cli_pickup_debounce, 0, sizeof(g_cli_pickup_debounce));
    }
    s2cp_log(1, "R1 Net level reset (seed=%u): reset client event_seq/bitmap and EVENT_REPLAY backoff",
             (unsigned)new_seed);
}

bool s2cp_net_broadcast_chest_event(const s2cp_chest_event_t *evt) {
    if (!evt || !s2cp_net_is_multiplayer() || !s2cp_net_is_host()) {
        return false;
    }
    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type         = S2CP_MSG_CHEST_EVENT;
    frame.flags            = 0u;
    frame.body.chest_event = *evt;
    return send_s2cp_frame_via_transport(true, &frame);
}

bool s2cp_net_broadcast_rival_event(const s2cp_rival_event_t *evt) {
    if (!evt || !s2cp_net_is_multiplayer() || !s2cp_net_is_host()) {
        return false;
    }
    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type         = S2CP_MSG_RIVAL_EVENT;
    frame.flags            = 0u;
    frame.body.rival_event = *evt;
    return send_s2cp_frame_via_transport(true, &frame);
}

void s2cp_net_send_state_checksum(uint32_t tick,
                                  uint32_t level_seed,
                                  uint16_t player_count,
                                  uint32_t last_event_seq,
                                  uint64_t state_hash64) {
    if (!s2cp_net_is_multiplayer()) return;
    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type                           = S2CP_MSG_STATE_CHECKSUM;
    frame.body.state_checksum.tick           = tick;
    frame.body.state_checksum.level_seed     = level_seed;
    frame.body.state_checksum.player_count   = player_count;
    frame.body.state_checksum.last_event_seq = last_event_seq;
    frame.body.state_checksum.state_hash64   = state_hash64;
    (void)send_s2cp_frame_via_transport(s2cp_net_is_host(), &frame);
}

void s2cp_net_apply_live_config(const s2cp_config_t *cfg) {
    if (!cfg || !g_net_cs_init) {
        return;
    }
    s2cp_config_t clean = *cfg;
    s2cp_config_sanitize(&clean);

    EnterCriticalSection(&g_net_cs);

    /* Update client & host P2P policies in-place without resetting timers or retry counters. */
    g_client_policy.no_message_timeout_sec      = clean.no_message_timeout_sec;
    g_client_policy.connect_attempt_timeout_sec = clean.connect_attempt_timeout_sec;
    g_client_policy.relay_ready_timeout_sec     = clean.relay_ready_timeout_sec;
    g_client_policy.max_connect_retries         = clean.max_connect_retries;
    g_client_policy.verification_grace_sec      = clean.verification_grace_sec;
    g_client_policy.heartbeat_interval_sec      = clean.heartbeat_interval_sec;

    g_host_policy.no_message_timeout_sec        = clean.no_message_timeout_sec;
    g_host_policy.connect_attempt_timeout_sec   = clean.connect_attempt_timeout_sec;
    g_host_policy.relay_ready_timeout_sec       = clean.relay_ready_timeout_sec;
    g_host_policy.max_connect_retries           = clean.max_connect_retries;
    g_host_policy.verification_grace_sec        = clean.verification_grace_sec;
    g_host_policy.heartbeat_interval_sec        = clean.heartbeat_interval_sec;

    /* Update keepalive transient filter thresholds in-place (preserving blip timestamps). */
    uint32_t kthresh = (clean.keepalive_transient_threshold > 0u)
                           ? clean.keepalive_transient_threshold
                           : 3u;
    if (kthresh > S2CP_KEEPALIVE_MAX_HIST) {
        kthresh = S2CP_KEEPALIVE_MAX_HIST;
    }
    g_keepalive_filter.transient_threshold = kthresh;
    g_keepalive_filter.window_ms           = (clean.keepalive_window_ms > 0u)
                                                 ? clean.keepalive_window_ms
                                                 : 30000u;

    /* Update deferred serialization queue TTL in-place without dropping queued entries. */
    s2cp_defer_queue_set_ttl_ms(&g_defer_queue, clean.defer_timeout_ms);

    /* Update reconnect FSM thresholds in-place (preserving bookmark & active state). */
    g_reconnect_fsm.max_attempts = clean.auto_reconnect_attempts;
    uint32_t rdelay_ms = (isfinite(clean.auto_reconnect_delay_sec) && clean.auto_reconnect_delay_sec > 0.0f)
                             ? (uint32_t)((double)clean.auto_reconnect_delay_sec * 1000.0)
                             : 2500u;
    if (rdelay_ms == 0u) {
        rdelay_ms = 2500u;
    }
    g_reconnect_fsm.retry_delay_ms = rdelay_ms;

    uint32_t lto_ms = (isfinite(clean.loading_screen_safety_timeout_sec) && clean.loading_screen_safety_timeout_sec > 0.0f)
                          ? (uint32_t)((double)clean.loading_screen_safety_timeout_sec * 1000.0)
                          : 25000u;
    if (lto_ms == 0u) {
        lto_ms = 25000u;
    }
    g_reconnect_fsm.loading_timeout_ms = lto_ms;

    LeaveCriticalSection(&g_net_cs);

    s2cp_log(1, "ConfigUI: applied live netcode config (noMsg=%.1fs hb=%.2fs resendMin=%ums defer=%ums grace=%.0fs autoRecon=%u)",
             clean.no_message_timeout_sec,
             clean.heartbeat_interval_sec,
             (unsigned)clean.reliable_resend_min_ms,
             (unsigned)clean.defer_timeout_ms,
             clean.reconnect_grace_sec,
             (unsigned)clean.auto_reconnect_attempts);
}

s2cp_session_mode_t s2cp_net_get_session_mode(void) {
    if (s2cp_gameplay_is_in_active_run()) {
        if (s2cp_net_is_host()) {
            return S2CP_SESSION_IN_RUN_HOST;
        }
        if (s2cp_net_is_multiplayer()) {
            return S2CP_SESSION_IN_RUN_CLIENT;
        }
        return S2CP_SESSION_IN_RUN_SOLO;
    }

    bool is_host = false;
    if (detect_mp_lobby_state(NULL, &is_host)) {
        return is_host ? S2CP_SESSION_LOBBY_HOST : S2CP_SESSION_LOBBY_CLIENT;
    }
    return S2CP_SESSION_MAIN_MENU;
}

void s2cp_net_get_local_config(s2cp_config_t *out_cfg) {
    if (!out_cfg) {
        return;
    }
    s2cp_config_t copy;
    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        copy = g_local_cfg_init ? g_local_cfg : g_cfg;
        LeaveCriticalSection(&g_net_cs);
    } else {
        copy = g_local_cfg_init ? g_local_cfg : g_cfg;
    }
    s2cp_config_sanitize(&copy);
    *out_cfg = copy;
}

void s2cp_net_set_local_config(const s2cp_config_t *cfg) {
    if (!cfg) {
        return;
    }
    s2cp_config_t clean = *cfg;
    s2cp_config_sanitize(&clean);
    s2cp_config_t effective = clean;

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        g_local_cfg = clean;
        g_local_cfg_init = true;
        if (g_has_remote_host_cfg) {
            s2cp_config_copy_host_gameplay(&effective, &g_remote_host_cfg);
        }
        g_cfg = effective;
        LeaveCriticalSection(&g_net_cs);
    } else {
        g_local_cfg = clean;
        g_local_cfg_init = true;
        if (g_has_remote_host_cfg) {
            s2cp_config_copy_host_gameplay(&effective, &g_remote_host_cfg);
        }
        g_cfg = effective;
    }

    s2cp_gameplay_apply_live_config(&effective);
    s2cp_net_apply_live_config(&effective);
}

bool s2cp_net_get_remote_host_config(s2cp_config_t *out_cfg, uint16_t *out_seq) {
    if (g_il2cpp.ready) {
        poll_steam_lobby_config_if_client(false, NULL);
    }

    bool has = false;
    s2cp_config_t remote_copy;
    uint16_t seq = 0u;
    memset(&remote_copy, 0, sizeof(remote_copy));

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        has = g_has_remote_host_cfg;
        if (has) {
            remote_copy = g_remote_host_cfg;
            seq = g_remote_host_seq;
        }
        LeaveCriticalSection(&g_net_cs);
    } else {
        has = g_has_remote_host_cfg;
        if (has) {
            remote_copy = g_remote_host_cfg;
            seq = g_remote_host_seq;
        }
    }

    if (has && out_cfg) {
        *out_cfg = remote_copy;
    }
    if (out_seq) {
        *out_seq = seq;
    }
    return has;
}

void s2cp_net_broadcast_host_config(const s2cp_config_t *host_cfg) {
    s2cp_config_t clean;
    uint16_t next_seq = 1u;

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        clean = host_cfg ? *host_cfg : (g_local_cfg_init ? g_local_cfg : g_cfg);
        s2cp_config_sanitize(&clean);
        next_seq = (g_host_config_seq == 0u || g_host_config_seq >= 0xFFFFu)
                       ? 1u
                       : (uint16_t)(g_host_config_seq + 1u);
        g_host_config_seq = next_seq;
        LeaveCriticalSection(&g_net_cs);
    } else {
        clean = host_cfg ? *host_cfg : (g_local_cfg_init ? g_local_cfg : g_cfg);
        s2cp_config_sanitize(&clean);
        next_seq = (g_host_config_seq == 0u || g_host_config_seq >= 0xFFFFu)
                       ? 1u
                       : (uint16_t)(g_host_config_seq + 1u);
        g_host_config_seq = next_seq;
    }

    bool is_host = false;
    if (detect_mp_lobby_state(NULL, &is_host) && is_host) {
        push_host_config_to_steam_lobby(&clean, next_seq, NULL, true);
    }

    if (s2cp_net_is_multiplayer() && s2cp_net_is_host()) {
        s2cp_frame_t frame;
        memset(&frame, 0, sizeof(frame));
        frame.msg_type = S2CP_MSG_CONFIG_SYNC;
        s2cp_config_extract_sync(&clean, next_seq, &frame.body.config_sync);
        (void)send_s2cp_frame_targeted(true, NULL, -1, &frame);
    }

    s2cp_log(1, "ConfigSync: host broadcast config (seq=%u)", (unsigned)next_seq);
}

void s2cp_net_clear_remote_host_config(void) {
    bool had = false;
    s2cp_config_t local_copy;

    if (g_net_cs_init) {
        EnterCriticalSection(&g_net_cs);
        had = g_has_remote_host_cfg;
        g_has_remote_host_cfg    = false;
        g_remote_host_seq        = 0u;
        g_remote_host_hash       = 0u;
        memset(&g_remote_host_cfg, 0, sizeof(g_remote_host_cfg));
        g_client_cfg_req_retries = 0u;
        g_client_cfg_req_last_ms = 0ULL;
        local_copy = g_local_cfg_init ? g_local_cfg : g_cfg;
        s2cp_config_sanitize(&local_copy);
        g_cfg = local_copy;
        LeaveCriticalSection(&g_net_cs);
    } else {
        had = g_has_remote_host_cfg;
        g_has_remote_host_cfg    = false;
        g_remote_host_seq        = 0u;
        g_remote_host_hash       = 0u;
        memset(&g_remote_host_cfg, 0, sizeof(g_remote_host_cfg));
        g_client_cfg_req_retries = 0u;
        g_client_cfg_req_last_ms = 0ULL;
        local_copy = g_local_cfg_init ? g_local_cfg : g_cfg;
        s2cp_config_sanitize(&local_copy);
        g_cfg = local_copy;
    }

    if (had) {
        s2cp_gameplay_apply_live_config(&local_copy);
        s2cp_net_apply_live_config(&local_copy);
        s2cp_log(1, "ConfigSync: cleared remote host config and reverted to local S2CoopPlus.ini");
    }
}

bool s2cp_net_run_selftest(void) {
    uint32_t veh_start = s2cp_veh_get_fault_count();
    uint32_t exc_start = s2cp_il2cpp_get_managed_exc_count();

    HMODULE hsteam = GetModuleHandleW(L"steam_api64.dll");
    if (!hsteam) {
        s2cp_log(0, "Selftest Net: FAIL steam_api64.dll is not loaded");
        return false;
    }

    s2cp_steam_cfg_api_t api;
    resolve_steam_cfg_api(&api);
    bool syms_ok = (api.mm_get != NULL &&
                    api.mm_set_data != NULL &&
                    api.mm_get_data != NULL &&
                    api.mm_req_data != NULL &&
                    api.snm_get != NULL &&
                    api.snm_send != NULL &&
                    api.snm_recv != NULL &&
                    api.snm_accept != NULL &&
                    api.user_get != NULL &&
                    api.user_get_id != NULL &&
                    api.ident_set_id64 != NULL &&
                    api.msg_release != NULL);
    if (!syms_ok) {
        s2cp_log(0,
                 "Selftest Net: FAIL missing Steamworks exports (mm=%d/%d/%d/%d snm=%d/%d/%d/%d user=%d/%d ident=%d rel=%d)",
                 api.mm_get != NULL ? 1 : 0,
                 api.mm_set_data != NULL ? 1 : 0,
                 api.mm_get_data != NULL ? 1 : 0,
                 api.mm_req_data != NULL ? 1 : 0,
                 api.snm_get != NULL ? 1 : 0,
                 api.snm_send != NULL ? 1 : 0,
                 api.snm_recv != NULL ? 1 : 0,
                 api.snm_accept != NULL ? 1 : 0,
                 api.user_get != NULL ? 1 : 0,
                 api.user_get_id != NULL ? 1 : 0,
                 api.ident_set_id64 != NULL ? 1 : 0,
                 api.msg_release != NULL ? 1 : 0);
        return false;
    }

    volatile void *mm = NULL;
    volatile void *snm = NULL;
    volatile void *su = NULL;
    volatile uint64_t steam_id = 0ULL;
    volatile s2cp_session_mode_t mode = S2CP_SESSION_MAIN_MENU;
    bool is_host = false;
    volatile bool mp_lobby = false;
    volatile uint64_t lobby_id = 0ULL;
    s2cp_config_t cfg;
    s2cp_config_t rcfg;
    uint16_t rseq = 0u;
    volatile bool has_remote = false;
    memset(&cfg, 0, sizeof(cfg));
    memset(&rcfg, 0, sizeof(rcfg));

    volatile bool veh_ok = false;
    s2cp_veh_guard_t guard;
    if (S2CP_VEH_TRY(&guard)) {
        mm = api.mm_get();
        snm = api.snm_get();
        su = api.user_get();
        steam_id = get_local_steam_id64(&api);

        uint8_t ident[S2CP_STEAM_IDENTITY_BYTES];
        memset(ident, 0, sizeof(ident));
        api.ident_set_id64(ident, steam_id ? steam_id : 76561198000000000ULL);

        mode = s2cp_net_get_session_mode();
        mp_lobby = detect_mp_lobby_state(NULL, &is_host);
        lobby_id = get_current_steam_lobby_id();
        s2cp_net_get_local_config(&cfg);
        has_remote = s2cp_net_get_remote_host_config(&rcfg, &rseq);
        poll_steam_lobby_config_if_client(true, NULL);

        S2CP_VEH_END(&guard);
        veh_ok = true;
    } else {
        S2CP_VEH_END(&guard);
        s2cp_log(0, "Selftest Net: VEH caught fault (code=0x%08lX addr=0x%llX)",
                 (unsigned long)guard.caught_code, (unsigned long long)guard.caught_addr);
        veh_ok = false;
    }

    uint32_t veh_delta = s2cp_veh_get_fault_count() - veh_start;
    uint32_t exc_delta = s2cp_il2cpp_get_managed_exc_count() - exc_start;
    bool ok = syms_ok && veh_ok && (veh_delta == 0u) && (exc_delta == 0u);
    s2cp_log(ok ? 1 : 0,
             "Selftest Net: %s (exports=12/12 mm=%p snm=%p user=%p steamId=%llu mode=%d mpLobby=%d isHost=%d lobbyId=%llu hasRemote=%d rseq=%u veh_delta=%u exc_delta=%u)",
             ok ? "PASS" : "FAIL",
             (const void *)mm,
             (const void *)snm,
             (const void *)su,
             (unsigned long long)steam_id,
             (int)mode,
             mp_lobby ? 1 : 0,
             is_host ? 1 : 0,
             (unsigned long long)lobby_id,
             has_remote ? 1 : 0,
             (unsigned)rseq,
             (unsigned)veh_delta,
             (unsigned)exc_delta);
    return ok;
}
