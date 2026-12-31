#include "il2cpp_api.h"
#include "hook_x64.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------- Runtime Netcode State ---------------- */

static CRITICAL_SECTION       g_net_cs;
static bool                   g_net_cs_init = false;
static DWORD                  g_n4_bypass_tls = TLS_OUT_OF_INDEXES;

static s2cp_p2p_policy_t      g_p2p_policy;
static s2cp_keepalive_filter_t g_keepalive_filter;
static s2cp_defer_queue_t     g_defer_queue;

static Il2CppObject * volatile g_active_net_client    = NULL;
static Il2CppObject * volatile g_active_net_server    = NULL;
static Il2CppObject * volatile g_active_steam_p2p     = NULL;
static Il2CppObject * volatile g_active_direct_p2p    = NULL;

static uint32_t g_current_tick        = 0u;
static uint32_t g_heartbeat_seq       = 1u;
static uint64_t g_session_nonce       = 0ULL;
static volatile LONG g_is_host        = 0;
static volatile LONG g_is_multiplayer = 0;

/* Cached IL2CPP classes, methods, and field offsets */
static Il2CppClass *g_cls_steam_p2p        = NULL;
static Il2CppClass *g_cls_steam_srv_p2p    = NULL;
static Il2CppClass *g_cls_direct_p2p       = NULL;
static Il2CppClass *g_cls_net_client       = NULL;
static Il2CppClass *g_cls_net_server       = NULL;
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

static int32_t g_off_steam_no_msg          = -1;
static int32_t g_off_steam_conn_timeout    = -1;
static int32_t g_off_steam_max_retries     = -1;
static int32_t g_off_steam_relay_timeout   = -1;
static int32_t g_off_steam_rel_timeout     = -1;
static int32_t g_off_steam_last_msg_time   = -1;
static int32_t g_off_steam_warn_shown      = -1;

static int32_t g_off_srv_relay_timeout     = -1;
static int32_t g_off_srv_rel_timeout       = -1;

static int32_t g_off_direct_no_msg         = -1;
static int32_t g_off_direct_warn_shown     = -1;

static int32_t g_off_netcli_client         = -1;
static int32_t g_off_netsrv_conn           = -1;

static int32_t g_off_reader_ds             = -1;
static int32_t g_off_reader_raw            = -1;
static int32_t g_off_reader_count          = -1;
static int32_t g_off_ds_reader_buf         = -1;
static int32_t g_off_ds_reader_len         = -1;
static int32_t g_off_writer_ds             = -1;

static int32_t g_off_s2net_gamemanager     = -1;
static int32_t g_off_shops_recv_ids        = -1;

static const MethodInfo *g_mi_steam_get_writer     = NULL;
static const MethodInfo *g_mi_steam_ret_writer     = NULL;
static const MethodInfo *g_mi_direct_get_writer    = NULL;
static const MethodInfo *g_mi_direct_ret_writer    = NULL;
static const MethodInfo *g_mi_srv_get_writer       = NULL;
static const MethodInfo *g_mi_srv_ret_writer       = NULL;
static const MethodInfo *g_mi_ds_write_bytes       = NULL;
static const MethodInfo *g_mi_ds_write_byte        = NULL;
static const MethodInfo *g_mi_lobby_clear_mismatch = NULL;

static const MethodInfo *g_mi_pickup_def           = NULL;
static const MethodInfo *g_mi_pickup_wep           = NULL;
static const MethodInfo *g_mi_act_trig             = NULL;
static const MethodInfo *g_mi_act_create           = NULL;
static const MethodInfo *g_mi_shop_init            = NULL;
static const MethodInfo *g_mi_campaign_end         = NULL;
static const MethodInfo *g_mi_dict_contains_key    = NULL;

/* Defer-replay auxiliary state for GCHandles */
typedef struct s2cp_defer_aux {
    uint32_t gc_obj_handle;   /* manager / this handle */
    uint32_t gc_arg1_handle;  /* model handle */
    uint32_t gc_arg2_handle;  /* sender handle */
    int32_t  int_arg;         /* popupSelectionID */
    bool     used;
} s2cp_defer_aux_t;

#define S2CP_DEFER_AUX_CAP 512u
static s2cp_defer_aux_t g_defer_aux[S2CP_DEFER_AUX_CAP];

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
            g_defer_aux[i].gc_obj_handle  = obj  ? g_il2cpp.gchandle_new(obj, false)  : 0u;
            g_defer_aux[i].gc_arg1_handle = arg1 ? g_il2cpp.gchandle_new(arg1, false) : 0u;
            g_defer_aux[i].gc_arg2_handle = arg2 ? g_il2cpp.gchandle_new(arg2, false) : 0u;
            g_defer_aux[i].int_arg        = int_arg;
            return i;
        }
    }
    return 0u;
}

static void free_defer_aux(uint32_t idx) {
    if (idx == 0u || idx >= S2CP_DEFER_AUX_CAP || !g_defer_aux[idx].used) {
        return;
    }
    if (g_il2cpp.gchandle_free) {
        if (g_defer_aux[idx].gc_obj_handle)  g_il2cpp.gchandle_free(g_defer_aux[idx].gc_obj_handle);
        if (g_defer_aux[idx].gc_arg1_handle) g_il2cpp.gchandle_free(g_defer_aux[idx].gc_arg1_handle);
        if (g_defer_aux[idx].gc_arg2_handle) g_il2cpp.gchandle_free(g_defer_aux[idx].gc_arg2_handle);
    }
    memset(&g_defer_aux[idx], 0, sizeof(g_defer_aux[idx]));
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
typedef void *(*fn_sret_void0_t)(void *sret, Il2CppObject *self, const MethodInfo *mi);
typedef void (*fn_static_void1_t)(Il2CppObject *arg, const MethodInfo *mi);
typedef void (*fn_void_i32_t)(Il2CppObject *self, int32_t arg, const MethodInfo *mi);
typedef void (*fn_void_obj_t)(Il2CppObject *self, Il2CppObject *arg, const MethodInfo *mi);
typedef void (*fn_void_obj2_t)(Il2CppObject *self, Il2CppObject *a1, Il2CppObject *a2, const MethodInfo *mi);
typedef void (*fn_void_f32_t)(Il2CppObject *self, float arg, const MethodInfo *mi);
typedef void (*fn_msg_recv_t)(Il2CppObject *self, int32_t conn_id, Il2CppObject *reader, const MethodInfo *mi);
typedef void (*fn_net_send_t)(Il2CppObject *self, Il2CppObject *writer, int32_t pipeline, Il2CppObject *player, int32_t send_type, const MethodInfo *mi);
typedef void (*fn_dispatch_payload_t)(Il2CppObject *self, Il2CppObject *src, int32_t off, int32_t len, const MethodInfo *mi);

static s2cp_hook_t g_hk_steam_ctor;
static s2cp_hook_t g_hk_steam_warn;
static s2cp_hook_t g_hk_steam_connect;
static s2cp_hook_t g_hk_steam_dispatch;
static s2cp_hook_t g_hk_srv_ctor;
static s2cp_hook_t g_hk_direct_ctor;
static s2cp_hook_t g_hk_direct_warn;
static s2cp_hook_t g_hk_direct_connect;
static s2cp_hook_t g_hk_force_disc;
static s2cp_hook_t g_hk_cannot_verify;
static s2cp_hook_t g_hk_cli_connected;
static s2cp_hook_t g_hk_cli_disconn;
static s2cp_hook_t g_hk_cli_recv;
static s2cp_hook_t g_hk_cli_update;
static s2cp_hook_t g_hk_srv_cli_conn;
static s2cp_hook_t g_hk_srv_recv;
static s2cp_hook_t g_hk_srv_fallback;
static s2cp_hook_t g_hk_srv_update;
static s2cp_hook_t g_hk_pickup_def;
static s2cp_hook_t g_hk_pickup_wep;
static s2cp_hook_t g_hk_pickup_upd;
static s2cp_hook_t g_hk_act_trig;
static s2cp_hook_t g_hk_act_create;
static s2cp_hook_t g_hk_act_upd;
static s2cp_hook_t g_hk_shop_init;
static s2cp_hook_t g_hk_shop_upd;
static s2cp_hook_t g_hk_campaign_end;
static s2cp_hook_t g_hk_minimap_rot;
static s2cp_hook_t g_hk_lobby_mismatch;
static s2cp_hook_t g_hk_diff_rem_nondrop;
static s2cp_hook_t g_hk_diff_rem_excl;

static fn_ctor_t             orig_steam_ctor       = NULL;
static fn_void0_t            orig_steam_warn       = NULL;
static fn_void_obj_t         orig_steam_connect    = NULL;
static fn_dispatch_payload_t orig_steam_dispatch   = NULL;
static fn_ctor_t             orig_srv_ctor         = NULL;
static fn_ctor_t             orig_direct_ctor      = NULL;
static fn_void0_t            orig_direct_warn      = NULL;
static fn_void_obj_t         orig_direct_connect   = NULL;
static fn_void_i32_t         orig_force_disc       = NULL;
static fn_void0_t            orig_cannot_verify    = NULL;
static fn_void0_t            orig_cli_connected    = NULL;
static fn_void0_t            orig_cli_disconn      = NULL;
static fn_msg_recv_t         orig_cli_recv         = NULL;
static fn_void0_t            orig_cli_update       = NULL;
static fn_void_i32_t         orig_srv_cli_conn     = NULL;
static fn_msg_recv_t         orig_srv_recv         = NULL;
static fn_sret_void0_t       orig_srv_fallback     = NULL;
static fn_void0_t            orig_srv_update       = NULL;
static fn_void_obj_t         orig_pickup_def       = NULL;
static fn_void_obj_t         orig_pickup_wep       = NULL;
static fn_void0_t            orig_pickup_upd       = NULL;
static fn_void_obj2_t        orig_act_trig         = NULL;
static fn_void_obj2_t        orig_act_create       = NULL;
static fn_void0_t            orig_act_upd          = NULL;
static fn_void_i32_t         orig_shop_init        = NULL;
static fn_void0_t            orig_shop_upd         = NULL;
static fn_void0_t            orig_campaign_end     = NULL;
static fn_void_f32_t         orig_minimap_rot      = NULL;
static fn_void_obj_t         orig_lobby_mismatch   = NULL;
static fn_static_void1_t     orig_diff_rem_nondrop = NULL;
static fn_static_void1_t     orig_diff_rem_excl    = NULL;

static fn_net_send_t         raw_cli_send          = NULL;
static fn_net_send_t         raw_srv_send          = NULL;
static const MethodInfo     *g_mi_cli_send         = NULL;
static const MethodInfo     *g_mi_srv_send         = NULL;

/* ---------------- Safe Field & Managed Invoke Helpers ---------------- */

static void write_f32_field(Il2CppObject *obj, int32_t off, float val) {
    if (!obj || off < 0) return;
    uint8_t *p = (uint8_t *)obj + off;
    if (s2cp_is_readable_ptr(p, sizeof(float))) {
        *(float *)p = val;
    }
}

static void write_i32_field(Il2CppObject *obj, int32_t off, int32_t val) {
    if (!obj || off < 0) return;
    uint8_t *p = (uint8_t *)obj + off;
    if (s2cp_is_readable_ptr(p, sizeof(int32_t))) {
        *(int32_t *)p = val;
    }
}

static void write_bool_field(Il2CppObject *obj, int32_t off, bool val) {
    if (!obj || off < 0) return;
    uint8_t *p = (uint8_t *)obj + off;
    if (s2cp_is_readable_ptr(p, sizeof(uint8_t))) {
        *p = val ? 1u : 0u;
    }
}

static Il2CppObject *read_obj_field(Il2CppObject *obj, int32_t off) {
    if (!obj || off < 0) return NULL;
    uint8_t *p = (uint8_t *)obj + off;
    if (!s2cp_is_readable_ptr(p, sizeof(void *))) return NULL;
    return *(Il2CppObject **)p;
}

static bool is_n4_bypass_active(void) {
    if (g_n4_bypass_tls == TLS_OUT_OF_INDEXES) return false;
    return TlsGetValue(g_n4_bypass_tls) != NULL;
}

/*
 * Invokes a hooked managed method inside il2cpp_runtime_invoke + VEH guard with
 * thread-local N4 hook bypass enabled so any managed NullReferenceException (0xE06D7363)
 * is cleanly captured in Il2CppException* instead of crashing or aborting the batch.
 */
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
        return true; /* Unknown layout -> do not block */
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

static void apply_steam_p2p_overrides(Il2CppObject *self) {
    if (!self || !g_cfg.enable_netcode_fixes) return;
    write_f32_field(self, g_off_steam_no_msg,        g_cfg.no_message_timeout_sec);
    write_f32_field(self, g_off_steam_conn_timeout,  g_cfg.connect_attempt_timeout_sec);
    write_f32_field(self, g_off_steam_relay_timeout, g_cfg.relay_ready_timeout_sec);
    write_i32_field(self, g_off_steam_max_retries,   (int32_t)g_cfg.max_connect_retries);
    write_f32_field(self, g_off_steam_rel_timeout,   g_cfg.no_message_timeout_sec);
}

static void apply_direct_p2p_overrides(Il2CppObject *self) {
    if (!self || !g_cfg.enable_netcode_fixes) return;
    write_f32_field(self, g_off_direct_no_msg, g_cfg.no_message_timeout_sec);
}

static void apply_steam_srv_overrides(Il2CppObject *self) {
    if (!self || !g_cfg.enable_netcode_fixes) return;
    write_f32_field(self, g_off_srv_relay_timeout, g_cfg.relay_ready_timeout_sec);
    write_f32_field(self, g_off_srv_rel_timeout,   g_cfg.no_message_timeout_sec);
}

/* ---------------- S2CP 0xF9 Wire Frame Encoding/Decoding over FFGStream ---------------- */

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
            const uint8_t *ds_base = (const uint8_t *)reader + g_off_reader_ds;
            const uint8_t *buf_ptr = *(const uint8_t *const *)(ds_base + ds_buf_rel);
            int32_t ds_len = *(const int32_t *)(ds_base + ds_len_rel);
            if (buf_ptr && ds_len > 0 && ds_len <= 65536 &&
                s2cp_is_readable_ptr(buf_ptr, (size_t)ds_len)) {
                *out_buf = buf_ptr;
                *out_len = (size_t)ds_len;
                return true;
            }
        }
    }

    if (g_off_reader_raw >= 0 && g_off_reader_count >= 0) {
        Il2CppArray *arr = *(Il2CppArray **)((uint8_t *)reader + g_off_reader_raw);
        int32_t cnt = *(const int32_t *)((const uint8_t *)reader + g_off_reader_count);
        if (arr && cnt > 0 && cnt <= 65536) {
            uint32_t arr_len = 0u;
            const uint8_t *data = s2cp_il2cpp_get_array_data(arr, &arr_len);
            if (data && arr_len >= (uint32_t)cnt && s2cp_is_readable_ptr(data, (size_t)cnt)) {
                *out_buf = data;
                *out_len = (size_t)cnt;
                return true;
            }
        }
    }

    return false;
}

static bool send_s2cp_frame_via_transport(bool as_server, const s2cp_frame_t *frame) {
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
    const MethodInfo *mi_get = NULL;
    const MethodInfo *mi_ret = NULL;
    if (conn_cls == g_cls_steam_p2p) {
        mi_get = g_mi_steam_get_writer;
        mi_ret = g_mi_steam_ret_writer;
    } else if (conn_cls == g_cls_direct_p2p) {
        mi_get = g_mi_direct_get_writer;
        mi_ret = g_mi_direct_ret_writer;
    } else if (conn_cls == g_cls_steam_srv_p2p) {
        mi_get = g_mi_srv_get_writer;
        mi_ret = g_mi_srv_ret_writer;
    } else if (conn_cls) {
        mi_get = s2cp_il2cpp_find_method(conn_cls, "GetStreamWriter", 0);
        mi_ret = s2cp_il2cpp_find_method(conn_cls, "ReturnStreamWriter", 1);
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
        uint8_t *p = wire;
        int32_t len_i32 = (int32_t)wire_len;
        void *args[2] = { &p, &len_i32 };
        (void)s2cp_il2cpp_invoke_safe(g_mi_ds_write_bytes, ds_writer_ptr, args, &wrote);
    }
    if (!wrote && g_mi_ds_write_byte) {
        wrote = true;
        for (size_t i = 0u; i < wire_len; ++i) {
            uint8_t b = wire[i];
            void *args[1] = { &b };
            bool step_ok = false;
            (void)s2cp_il2cpp_invoke_safe(g_mi_ds_write_byte, ds_writer_ptr, args, &step_ok);
            if (!step_ok) {
                wrote = false;
                break;
            }
        }
    }

    if (wrote) {
        s2cp_veh_guard_t guard;
        if (S2CP_VEH_TRY(&guard)) {
            /* Verified NetworkingPipeline: Reliable == 0, Unreliable == 1 */
            if (as_server && raw_srv_send && g_mi_srv_send) {
                raw_srv_send(mgr, writer_obj, 0 /* Reliable */, NULL, 0 /* Broadcast */, g_mi_srv_send);
            } else if (!as_server && raw_cli_send && g_mi_cli_send) {
                raw_cli_send(mgr, writer_obj, 0 /* Reliable */, NULL, 0, g_mi_cli_send);
            }
            S2CP_VEH_END(&guard);
        } else {
            S2CP_VEH_END(&guard);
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

static void send_local_handshake(bool as_server) {
    s2cp_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.msg_type                     = S2CP_MSG_HANDSHAKE;
    frame.flags                        = 0u;
    frame.body.handshake.proto_ver     = S2CP_PROTOCOL_VERSION;
    frame.body.handshake.platform      = g_local_platform;
    frame.body.handshake.flags         = 0u;
    frame.body.handshake.mod_hash      = g_mod_hash;
    frame.body.handshake.depot_hash    = g_depot_hash;
    frame.body.handshake.game_build    = g_game_build;
    frame.body.handshake.session_nonce = g_session_nonce;
    (void)send_s2cp_frame_via_transport(as_server, &frame);
}

static void handle_s2cp_frame(bool received_on_server, int32_t peer_id, const uint8_t *buf, size_t len) {
    s2cp_frame_t frame;
    s2cp_status_t st = s2cp_decode_frame(buf, len, &frame);
    if (st != S2CP_OK) {
        s2cp_log(1, "Rejected malformed S2CP 0xF9 frame from peer %d (%s)", peer_id, s2cp_status_str(st));
        return;
    }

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
            s2cp_log(1, "S2CP Handshake peer=%d platform=%s build=%u compat=%d (local=%s, localDepot=0x%08X, remoteDepot=0x%08X)",
                     peer_id,
                     s2cp_platform_name(frame.body.handshake.platform),
                     (unsigned)frame.body.handshake.game_build,
                     (int)compat,
                     s2cp_platform_name(g_local_platform),
                     (unsigned)g_depot_hash,
                     (unsigned)frame.body.handshake.depot_hash);
            if (compat == S2CP_COMPAT_DEPOT_HASH_MISMATCH) {
                s2cp_log(1, "WARN: Depot 777001_1001 hash mismatch with peer=%d (local=0x%08X != remote=0x%08X) — reinstall identical S2CoopPlus pack on both peers",
                         peer_id,
                         (unsigned)g_depot_hash,
                         (unsigned)frame.body.handshake.depot_hash);
            }
            if (received_on_server) {
                send_local_handshake(true);
            }
            break;
        }
        case S2CP_MSG_HEARTBEAT: {
            s2cp_log(3, "S2CP Heartbeat peer=%d seq=%u rtt=%ums",
                     peer_id,
                     (unsigned)frame.body.heartbeat.seq,
                     (unsigned)frame.body.heartbeat.rtt_ms);
            break;
        }
        case S2CP_MSG_EVENT_TRIGGER: {
            if (!received_on_server) {
                s2cp_log(2, "S2CP EventTrigger received from host: event_id=%u seq=%u tick=%u",
                         (unsigned)frame.body.event_trigger.event_id,
                         (unsigned)frame.body.event_trigger.event_seq,
                         (unsigned)frame.body.event_trigger.tick);
                s2cp_gameplay_on_remote_event(&frame.body.event_trigger);
            }
            break;
        }
        case S2CP_MSG_STATE_CHECKSUM: {
            s2cp_gameplay_on_desync_reconcile(&frame.body.state_checksum);
            break;
        }
        default:
            break;
    }
}

/* ---------------- Deferred Serialization Replay Callback ---------------- */

static bool try_replay_deferred_cb(const s2cp_defer_entry_t *entry, void *user_ctx) {
    (void)user_ctx;
    if (!entry || entry->aux_data == 0u || entry->aux_data >= S2CP_DEFER_AUX_CAP) {
        return true;
    }
    const s2cp_defer_aux_t *aux = &g_defer_aux[entry->aux_data];
    if (!aux->used || !g_il2cpp.gchandle_get_target) {
        return true;
    }

    Il2CppObject *mgr  = aux->gc_obj_handle  ? (Il2CppObject *)g_il2cpp.gchandle_get_target(aux->gc_obj_handle)  : NULL;
    Il2CppObject *arg1 = aux->gc_arg1_handle ? (Il2CppObject *)g_il2cpp.gchandle_get_target(aux->gc_arg1_handle) : NULL;
    Il2CppObject *arg2 = aux->gc_arg2_handle ? (Il2CppObject *)g_il2cpp.gchandle_get_target(aux->gc_arg2_handle) : NULL;

    if (!mgr || !s2cp_is_readable_ptr(mgr, 16u)) {
        free_defer_aux(entry->aux_data);
        return true;
    }

    bool ok = false;
    bool threw = false;

    switch ((s2cp_defer_kind_t)entry->kind) {
        case S2CP_DEFER_PICKUP_DEFAULT:
            if (arg1 && g_mi_pickup_def) {
                void *args[1] = { arg1 };
                ok = invoke_n4_guarded(g_mi_pickup_def, mgr, args, &threw);
            }
            break;
        case S2CP_DEFER_PICKUP_WEAPON:
            if (arg1 && g_mi_pickup_wep) {
                void *args[1] = { arg1 };
                ok = invoke_n4_guarded(g_mi_pickup_wep, mgr, args, &threw);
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
                    ok = false; /* Keep waiting until ShopCreationModel arrives */
                } else {
                    int32_t pid = aux->int_arg;
                    void *args[1] = { &pid };
                    ok = invoke_n4_guarded(g_mi_shop_init, mgr, args, &threw);
                }
            }
            break;
        default:
            ok = true;
            break;
    }

    if (ok) {
        free_defer_aux(entry->aux_data);
        return true;
    }
    return false;
}

static void drain_deferred_queue(void) {
    if (!g_net_cs_init) return;
    EnterCriticalSection(&g_net_cs);
    if (g_defer_queue.stats.active_count > 0u) {
        size_t drained = s2cp_defer_drain_ready(
            &g_defer_queue, g_current_tick, try_replay_deferred_cb, on_defer_expire_cb, NULL, 16u);
        if (drained > 0u) {
            s2cp_log(2, "Deferred serialization replayed %zu item(s) cleanly (remaining=%zu)",
                     drained, g_defer_queue.stats.active_count);
        }
    }
    LeaveCriticalSection(&g_net_cs);
}

/* ---------------- Hook Detour Implementations ---------------- */

static void hk_steam_ctor(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_steam_ctor) orig_steam_ctor(self, mi);
    apply_steam_p2p_overrides(self);
    g_active_steam_p2p = self;
    EnterCriticalSection(&g_net_cs);
    s2cp_p2p_policy_init(&g_p2p_policy, &g_cfg, s2cp_now_ms(), g_session_nonce);
    LeaveCriticalSection(&g_net_cs);
    s2cp_log(1, "SteamP2PConnector initialized: NoMessageTimeout=%.1fs MaxRetries=%u",
             g_cfg.no_message_timeout_sec, (unsigned)g_cfg.max_connect_retries);
}

static void hk_steam_warn(Il2CppObject *self, const MethodInfo *mi) {
    apply_steam_p2p_overrides(self);
    if (g_cfg.enable_netcode_fixes) {
        EnterCriticalSection(&g_net_cs);
        bool stalled = s2cp_p2p_policy_is_stalled(&g_p2p_policy, s2cp_now_ms());
        LeaveCriticalSection(&g_net_cs);
        if (!stalled) {
            write_bool_field(self, g_off_steam_warn_shown, false);
            return;
        }
    }
    if (orig_steam_warn) orig_steam_warn(self, mi);
}

static void hk_steam_connect(Il2CppObject *self, Il2CppObject *lobby, const MethodInfo *mi) {
    apply_steam_p2p_overrides(self);
    g_active_steam_p2p = self;
    InterlockedExchange(&g_is_multiplayer, 1);
    EnterCriticalSection(&g_net_cs);
    s2cp_p2p_policy_begin_connect(&g_p2p_policy, s2cp_now_ms());
    LeaveCriticalSection(&g_net_cs);
    if (orig_steam_connect) orig_steam_connect(self, lobby, mi);
}

static void hk_steam_dispatch(Il2CppObject *self, Il2CppObject *src, int32_t off, int32_t len, const MethodInfo *mi) {
    EnterCriticalSection(&g_net_cs);
    s2cp_p2p_policy_on_packet_received(&g_p2p_policy, s2cp_now_ms());
    LeaveCriticalSection(&g_net_cs);
    if (orig_steam_dispatch) orig_steam_dispatch(self, src, off, len, mi);
}

static void hk_srv_ctor(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_srv_ctor) orig_srv_ctor(self, mi);
    apply_steam_srv_overrides(self);
    s2cp_log(1, "SteamP2PServerConnector initialized: RelayReadyTimeout=%.1fs ReliableFailureTimeout=%.1fs",
             g_cfg.relay_ready_timeout_sec, g_cfg.no_message_timeout_sec);
}

static void hk_direct_ctor(Il2CppObject *self, const MethodInfo *mi) {
    if (orig_direct_ctor) orig_direct_ctor(self, mi);
    apply_direct_p2p_overrides(self);
    g_active_direct_p2p = self;
    s2cp_log(1, "DirectP2PConnector initialized: NoMessageTimeout=%.1fs", g_cfg.no_message_timeout_sec);
}

static void hk_direct_warn(Il2CppObject *self, const MethodInfo *mi) {
    apply_direct_p2p_overrides(self);
    if (g_cfg.enable_netcode_fixes) {
        EnterCriticalSection(&g_net_cs);
        bool stalled = s2cp_p2p_policy_is_stalled(&g_p2p_policy, s2cp_now_ms());
        LeaveCriticalSection(&g_net_cs);
        if (!stalled) {
            write_bool_field(self, g_off_direct_warn_shown, false);
            return;
        }
    }
    if (orig_direct_warn) orig_direct_warn(self, mi);
}

static void hk_direct_connect(Il2CppObject *self, Il2CppObject *lobby, const MethodInfo *mi) {
    apply_direct_p2p_overrides(self);
    g_active_direct_p2p = self;
    InterlockedExchange(&g_is_multiplayer, 1);
    EnterCriticalSection(&g_net_cs);
    s2cp_p2p_policy_begin_connect(&g_p2p_policy, s2cp_now_ms());
    LeaveCriticalSection(&g_net_cs);
    if (orig_direct_connect) orig_direct_connect(self, lobby, mi);
}

static void hk_force_disc(Il2CppObject *self, int32_t reason, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes) {
        s2cp_disconnect_reason_t mapped =
            (reason == 5) ? S2CP_DISCONNECT_NETWORK_ERROR : S2CP_DISCONNECT_AUTH_FAILED;
        uint32_t backoff_ms = 0u;
        EnterCriticalSection(&g_net_cs);
        bool suppress = s2cp_keepalive_filter_should_suppress(
            &g_keepalive_filter, mapped, s2cp_now_ms(), &backoff_ms);
        LeaveCriticalSection(&g_net_cs);
        if (suppress) {
            s2cp_log(1, "N2 Suppressed transient backend NetworkError ForceDisconnect (blip=%u/%u, backoff=%ums)",
                     (unsigned)g_keepalive_filter.blip_count,
                     (unsigned)g_keepalive_filter.transient_threshold,
                     (unsigned)backoff_ms);
            return;
        }
    }
    if (orig_force_disc) orig_force_disc(self, reason, mi);
}

static void hk_cannot_verify(Il2CppObject *self, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes) {
        EnterCriticalSection(&g_net_cs);
        bool suppress = s2cp_p2p_policy_should_suppress_cannot_verify(&g_p2p_policy, s2cp_now_ms());
        LeaveCriticalSection(&g_net_cs);
        if (suppress) {
            s2cp_log(1, "N3 Suppressed premature SendPlayerCannotVerifyGameServer during P2P retry grace");
            return;
        }
    }
    if (orig_cannot_verify) orig_cannot_verify(self, mi);
}

static void hk_cli_connected(Il2CppObject *self, const MethodInfo *mi) {
    g_active_net_client = self;
    InterlockedExchange(&g_is_multiplayer, 1);
    EnterCriticalSection(&g_net_cs);
    s2cp_p2p_policy_on_connected(&g_p2p_policy, s2cp_now_ms());
    s2cp_keepalive_filter_on_keepalive_ok(&g_keepalive_filter);
    LeaveCriticalSection(&g_net_cs);

    if (orig_cli_connected) orig_cli_connected(self, mi);
    send_local_handshake(false);
}

static void hk_cli_disconn(Il2CppObject *self, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes) {
        EnterCriticalSection(&g_net_cs);
        bool suppress = s2cp_p2p_policy_should_suppress_cannot_verify(&g_p2p_policy, s2cp_now_ms());
        LeaveCriticalSection(&g_net_cs);
        if (suppress) {
            s2cp_log(2, "N3 Client_Disconnected observed during active connect retry window");
        }
    }
    if (orig_cli_disconn) orig_cli_disconn(self, mi);
}

static void hk_cli_recv(Il2CppObject *self, int32_t conn_id, Il2CppObject *reader, const MethodInfo *mi) {
    g_active_net_client = self;
    EnterCriticalSection(&g_net_cs);
    s2cp_p2p_policy_on_packet_received(&g_p2p_policy, s2cp_now_ms());
    LeaveCriticalSection(&g_net_cs);

    const uint8_t *buf = NULL;
    size_t len = 0u;
    if (extract_reader_bytes(reader, &buf, &len) && s2cp_is_control_frame(buf, len)) {
        handle_s2cp_frame(false, conn_id, buf, len);
        return; /* Strip 0xF9 frame before stock Mirror/FFG deserialization */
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

    if (g_cfg.enable_netcode_fixes) {
        EnterCriticalSection(&g_net_cs);
        bool send_hb = g_p2p_policy.connected &&
                       s2cp_p2p_policy_should_send_heartbeat(&g_p2p_policy, s2cp_now_ms());
        LeaveCriticalSection(&g_net_cs);
        if (send_hb) {
            s2cp_frame_t hb;
            memset(&hb, 0, sizeof(hb));
            hb.msg_type                    = S2CP_MSG_HEARTBEAT;
            hb.body.heartbeat.seq          = g_heartbeat_seq++;
            hb.body.heartbeat.timestamp_ms = s2cp_now_ms();
            (void)send_s2cp_frame_via_transport(false, &hb);
        }
    }
    drain_deferred_queue();
}

static void hk_srv_cli_conn(Il2CppObject *self, int32_t conn_id, const MethodInfo *mi) {
    g_active_net_server = self;
    InterlockedExchange(&g_is_host, 1);
    InterlockedExchange(&g_is_multiplayer, 1);
    if (orig_srv_cli_conn) orig_srv_cli_conn(self, conn_id, mi);
    send_local_handshake(true);
}

static void hk_srv_recv(Il2CppObject *self, int32_t net_id, Il2CppObject *reader, const MethodInfo *mi) {
    g_active_net_server = self;
    InterlockedExchange(&g_is_host, 1);
    EnterCriticalSection(&g_net_cs);
    s2cp_p2p_policy_on_packet_received(&g_p2p_policy, s2cp_now_ms());
    LeaveCriticalSection(&g_net_cs);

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

/* Verified Win64 sret ABI: StartFallbackForPlayers returns 16-byte UniTask in RCX */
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

    if (g_cfg.enable_netcode_fixes) {
        EnterCriticalSection(&g_net_cs);
        bool send_hb = s2cp_p2p_policy_should_send_heartbeat(&g_p2p_policy, s2cp_now_ms());
        LeaveCriticalSection(&g_net_cs);
        if (send_hb) {
            s2cp_frame_t hb;
            memset(&hb, 0, sizeof(hb));
            hb.msg_type                    = S2CP_MSG_HEARTBEAT;
            hb.body.heartbeat.seq          = g_heartbeat_seq++;
            hb.body.heartbeat.timestamp_ms = s2cp_now_ms();
            (void)send_s2cp_frame_via_transport(true, &hb);
        }
    }
    drain_deferred_queue();
}

static void hk_pickup_def(Il2CppObject *self, Il2CppObject *model, const MethodInfo *mi) {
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
        EnterCriticalSection(&g_net_cs);
        uint32_t aux = alloc_defer_aux(self, model, NULL, 0);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue(&g_defer_queue, S2CP_DEFER_PICKUP_DEFAULT,
                                     (uint64_t)(uintptr_t)model, g_current_tick,
                                     g_current_tick, (uint64_t)(uintptr_t)self, aux,
                                     on_defer_expire_cb, NULL);
        }
        LeaveCriticalSection(&g_net_cs);
        s2cp_log(1, "N4 Deferred out-of-order DefaultPickup (tick=%u, managedExc=%d)",
                 (unsigned)g_current_tick, threw ? 1 : 0);
    }
}

static void hk_pickup_wep(Il2CppObject *self, Il2CppObject *model, const MethodInfo *mi) {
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
        EnterCriticalSection(&g_net_cs);
        uint32_t aux = alloc_defer_aux(self, model, NULL, 0);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue(&g_defer_queue, S2CP_DEFER_PICKUP_WEAPON,
                                     (uint64_t)(uintptr_t)model, g_current_tick,
                                     g_current_tick, (uint64_t)(uintptr_t)self, aux,
                                     on_defer_expire_cb, NULL);
        }
        LeaveCriticalSection(&g_net_cs);
        s2cp_log(1, "N4 Deferred out-of-order WeaponPickup (tick=%u, managedExc=%d)",
                 (unsigned)g_current_tick, threw ? 1 : 0);
    }
}

static void hk_pickup_upd(Il2CppObject *self, const MethodInfo *mi) {
    ++g_current_tick;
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
        EnterCriticalSection(&g_net_cs);
        uint32_t aux = alloc_defer_aux(self, model, sender, 0);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue(&g_defer_queue, S2CP_DEFER_ACTION_TRIGGER,
                                     (uint64_t)(uintptr_t)model, g_current_tick,
                                     g_current_tick, (uint64_t)(uintptr_t)self, aux,
                                     on_defer_expire_cb, NULL);
        }
        LeaveCriticalSection(&g_net_cs);
        s2cp_log(1, "N4 Deferred out-of-order ActionTrigger (tick=%u, managedExc=%d)",
                 (unsigned)g_current_tick, threw ? 1 : 0);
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
        s2cp_log(1, "N4 Guarded managed/hardware fault in TryCreateAction (tick=%u, managedExc=%d)",
                 (unsigned)g_current_tick, threw ? 1 : 0);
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
    /* ShopsSerializationManagerClient.TryToInitializeShopHandler logs "Shop creation ID not found"
     * and returns silently without throwing; pre-check _receivedShopCreationIDs to defer cleanly. */
    if (!shop_creation_id_exists(self, popup_id)) {
        EnterCriticalSection(&g_net_cs);
        uint32_t aux = alloc_defer_aux(self, NULL, NULL, popup_id);
        if (aux != 0u) {
            (void)s2cp_defer_enqueue(&g_defer_queue, S2CP_DEFER_SHOP_INIT,
                                     (uint64_t)(uint32_t)popup_id, g_current_tick,
                                     g_current_tick, (uint64_t)(uintptr_t)self, aux,
                                     on_defer_expire_cb, NULL);
        }
        LeaveCriticalSection(&g_net_cs);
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
    EnterCriticalSection(&g_net_cs);
    s2cp_defer_clear(&g_defer_queue, on_defer_expire_cb, NULL);
    LeaveCriticalSection(&g_net_cs);

    InterlockedExchange(&g_is_host, 0);
    InterlockedExchange(&g_is_multiplayer, 0);
    g_active_net_client = NULL;
    g_active_net_server = NULL;

    if (!self || !s2cp_is_readable_ptr(self, 32u)) {
        return;
    }
    if (g_off_s2net_gamemanager >= 0) {
        Il2CppObject *gm = read_obj_field(self, g_off_s2net_gamemanager);
        if (!gm || !s2cp_is_readable_ptr(gm, 16u)) {
            s2cp_log(1, "N4 Guarded S2NetworkManager.OnGameManagerCampaignEnd (null GameManager)");
            return;
        }
    }

    bool threw = false;
    if (!invoke_n4_guarded(mi ? mi : g_mi_campaign_end, self, NULL, &threw)) {
        s2cp_log(1, "N4 Caught NRE/fault in S2NetworkManager.OnGameManagerCampaignEnd (managedExc=%d)",
                 threw ? 1 : 0);
    }
}

static void hk_minimap_rot(Il2CppObject *self, float input_rot, const MethodInfo *mi) {
    float norm = s2cp_normalize_minimap_rotation(
        input_rot, g_cfg.lock_minimap_north, s2cp_net_is_multiplayer());
    if (orig_minimap_rot) orig_minimap_rot(self, norm, mi);
}

/* SetPendingModMismatch(ModMismatchPending pending): pending is a 40-byte value-type struct pointer!
 * Never pass NULL to orig_lobby_mismatch; clear mismatch safely via ClearPendingModMismatch(self). */
static void hk_lobby_mismatch(Il2CppObject *self, Il2CppObject *pending, const MethodInfo *mi) {
    if (g_cfg.enable_netcode_fixes && g_mi_lobby_clear_mismatch && self) {
        s2cp_log(2, "S2LobbyManager.SetPendingModMismatch intercepted -> ClearPendingModMismatch");
        bool ok = false;
        (void)s2cp_il2cpp_invoke_safe(g_mi_lobby_clear_mismatch, self, NULL, &ok);
        return;
    }
    if (orig_lobby_mismatch) orig_lobby_mismatch(self, pending, mi);
}

/* Verified static method ABI: RCX = List<DifficultyModifierConfig>, RDX = MethodInfo* */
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
    s2cp_log(1, "Hooked %-44s RVA=0x%llX (patch=%zuB)",
             label, (unsigned long long)s2cp_il2cpp_rva(ptr), hk->patch_size);
    return true;
}

bool s2cp_net_hooks_install(void) {
    if (!g_net_cs_init) {
        InitializeCriticalSection(&g_net_cs);
        g_net_cs_init = true;
    }
    if (g_n4_bypass_tls == TLS_OUT_OF_INDEXES) {
        g_n4_bypass_tls = TlsAlloc();
    }
    memset(g_defer_aux, 0, sizeof(g_defer_aux));

    g_session_nonce = ((uint64_t)GetCurrentProcessId() << 32) ^ s2cp_now_ms();
    s2cp_p2p_policy_init(&g_p2p_policy, &g_cfg, s2cp_now_ms(), g_session_nonce);
    s2cp_keepalive_filter_init(&g_keepalive_filter,
                               g_cfg.keepalive_transient_threshold,
                               g_cfg.keepalive_window_ms);
    s2cp_defer_queue_init(&g_defer_queue, S2CP_DEFER_TTL_TICKS);

    g_cls_steam_p2p       = s2cp_il2cpp_find_class("Framework.dll", "Framework.Networked_Multiplayer.P2P", "SteamP2PConnector");
    g_cls_steam_srv_p2p   = s2cp_il2cpp_find_class("Framework.dll", "Framework.Networked_Multiplayer.P2P", "SteamP2PServerConnector");
    g_cls_direct_p2p      = s2cp_il2cpp_find_class("Framework.dll", "Framework.Networked_Multiplayer.P2P", "DirectP2PConnector");
    g_cls_net_client      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Game.Networking", "GameplayNetworkManagerClient");
    g_cls_net_server      = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Game.Networking", "GameplayNetworkManagerServer");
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

    Il2CppClass *cls_backend_cli = s2cp_il2cpp_find_class("FFGClientSDK.dll", "FFGClientSDK.Core", "UnityFFGBackendClient");
    Il2CppClass *cls_lobby_svc   = s2cp_il2cpp_find_class("FFGClientSDK.dll", "FFGClientSDK.Core", "LobbyServiceBase");
    Il2CppClass *cls_minimap     = s2cp_il2cpp_find_class("Framework.dll", "FlowFire.Framework.Gameplay.Minimap", "MinimapManager");
    Il2CppClass *cls_diff_helper = s2cp_il2cpp_find_class("Synthetik2.dll", "Synthetik2.Meta.Difficulty", "DifficultyModifierHelper");

    /* Resolve field offsets */
    g_off_steam_no_msg        = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "NoMessageTimeoutSeconds");
    g_off_steam_conn_timeout  = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "ConnectAttemptTimeoutSeconds");
    g_off_steam_max_retries   = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "MaxConnectRetryCount");
    g_off_steam_relay_timeout = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "RelayReadyTimeoutSeconds");
    g_off_steam_rel_timeout   = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "ReliableFailureTimeoutSeconds");
    g_off_steam_last_msg_time = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_lastMessageReceivedTime");
    g_off_steam_warn_shown    = s2cp_il2cpp_get_field_offset(g_cls_steam_p2p, "_noMessageReceivedWarningShown");

    g_off_srv_relay_timeout   = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "RelayReadyTimeoutSeconds");
    g_off_srv_rel_timeout     = s2cp_il2cpp_get_field_offset(g_cls_steam_srv_p2p, "ReliableFailureTimeoutSeconds");

    g_off_direct_no_msg       = s2cp_il2cpp_get_field_offset(g_cls_direct_p2p, "NoMessageTimeoutSeconds");
    g_off_direct_warn_shown   = s2cp_il2cpp_get_field_offset(g_cls_direct_p2p, "_noMessageReceivedWarningShown");

    g_off_netcli_client       = s2cp_il2cpp_get_field_offset(g_cls_net_client, "Client");
    g_off_netsrv_conn         = s2cp_il2cpp_get_field_offset(g_cls_net_server, "_gameplayServerNetworkConnector");

    g_off_reader_ds           = s2cp_il2cpp_get_field_offset(g_cls_ffg_reader, "Reader");
    g_off_reader_raw          = s2cp_il2cpp_get_field_offset(g_cls_ffg_reader, "RawBuffer");
    g_off_reader_count        = s2cp_il2cpp_get_field_offset(g_cls_ffg_reader, "count");
    g_off_ds_reader_buf       = s2cp_il2cpp_get_field_offset(g_cls_ds_reader, "m_BufferPtr");
    g_off_ds_reader_len       = s2cp_il2cpp_get_field_offset(g_cls_ds_reader, "m_Length");
    g_off_writer_ds           = s2cp_il2cpp_get_field_offset(g_cls_ffg_writer, "Writer");

    g_off_s2net_gamemanager   = s2cp_il2cpp_get_field_offset(g_cls_s2_net_mgr, "<GameManager>k__BackingField");
    g_off_shops_recv_ids      = s2cp_il2cpp_get_field_offset(g_cls_shops_ser, "_receivedShopCreationIDs");

    /* Resolve stream / send / N4 MethodInfo helpers */
    g_mi_steam_get_writer     = s2cp_il2cpp_find_method(g_cls_steam_p2p, "GetStreamWriter", 0);
    g_mi_steam_ret_writer     = s2cp_il2cpp_find_method(g_cls_steam_p2p, "ReturnStreamWriter", 1);
    g_mi_direct_get_writer    = s2cp_il2cpp_find_method(g_cls_direct_p2p, "GetStreamWriter", 0);
    g_mi_direct_ret_writer    = s2cp_il2cpp_find_method(g_cls_direct_p2p, "ReturnStreamWriter", 1);
    g_mi_srv_get_writer       = s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "GetStreamWriter", 0);
    g_mi_srv_ret_writer       = s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, "ReturnStreamWriter", 1);
    g_mi_ds_write_bytes       = s2cp_il2cpp_find_method(g_cls_ds_writer, "WriteBytesInternal", 2);
    g_mi_ds_write_byte        = s2cp_il2cpp_find_method(g_cls_ds_writer, "WriteByte", 1);
    g_mi_lobby_clear_mismatch = s2cp_il2cpp_find_method(g_cls_lobby_mgr, "ClearPendingModMismatch", 0);

    g_mi_pickup_def   = s2cp_il2cpp_find_method_by_param_type(g_cls_pickup_ser, "CreatePickup", 1, 0, "DefaultPickupCreationModel");
    g_mi_pickup_wep   = s2cp_il2cpp_find_method_by_param_type(g_cls_pickup_ser, "CreatePickup", 1, 0, "WeaponPickupCreationModel");
    g_mi_act_trig     = s2cp_il2cpp_find_method(g_cls_iactions_ser, "TryApplyReceivedTrigger", 2);
    g_mi_act_create   = s2cp_il2cpp_find_method(g_cls_iactions_ser, "TryCreateAction", 2);
    g_mi_shop_init    = s2cp_il2cpp_find_method(g_cls_shops_ser, "TryToInitializeShopHandler", 1);
    g_mi_campaign_end = s2cp_il2cpp_find_method(g_cls_s2_net_mgr, "OnGameManagerCampaignEnd", 0);

    g_mi_cli_send = s2cp_il2cpp_find_method(g_cls_net_client, "Send", 4);
    g_mi_srv_send = s2cp_il2cpp_find_method(g_cls_net_server, "Send", 4);
    raw_cli_send  = (fn_net_send_t)s2cp_il2cpp_get_method_ptr(g_mi_cli_send);
    raw_srv_send  = (fn_net_send_t)s2cp_il2cpp_get_method_ptr(g_mi_srv_send);

    int installed = 0;

    if (g_cfg.enable_netcode_fixes) {
        installed += install_il2cpp_hook(&g_hk_steam_ctor, "SteamP2PConnector..ctor",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, ".ctor", 0), hk_steam_ctor, (void **)&orig_steam_ctor) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_warn, "SteamP2PConnector.CheckNoMessage",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "CheckNoMessageReceivedWarning", 0), hk_steam_warn, (void **)&orig_steam_warn) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_connect, "SteamP2PConnector.CreateAndConnect",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "CreateAndConnect", 1), hk_steam_connect, (void **)&orig_steam_connect) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_steam_dispatch, "SteamP2PConnector.DispatchGameplayPayload",
            s2cp_il2cpp_find_method(g_cls_steam_p2p, "DispatchGameplayPayload", 3), hk_steam_dispatch, (void **)&orig_steam_dispatch) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_srv_ctor, "SteamP2PServerConnector..ctor",
            s2cp_il2cpp_find_method(g_cls_steam_srv_p2p, ".ctor", 0), hk_srv_ctor, (void **)&orig_srv_ctor) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_ctor, "DirectP2PConnector..ctor",
            s2cp_il2cpp_find_method(g_cls_direct_p2p, ".ctor", 0), hk_direct_ctor, (void **)&orig_direct_ctor) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_warn, "DirectP2PConnector.CheckNoMessage",
            s2cp_il2cpp_find_method(g_cls_direct_p2p, "CheckNoMessageReceivedWarning", 0), hk_direct_warn, (void **)&orig_direct_warn) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_direct_connect, "DirectP2PConnector.CreateAndConnect",
            s2cp_il2cpp_find_method(g_cls_direct_p2p, "CreateAndConnect", 1), hk_direct_connect, (void **)&orig_direct_connect) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_force_disc, "UnityFFGBackendClient.ForceDisconnect",
            s2cp_il2cpp_find_method(cls_backend_cli, "ForceDisconnect", 1), hk_force_disc, (void **)&orig_force_disc) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_cannot_verify, "LobbyServiceBase.SendPlayerCannotVerify",
            s2cp_il2cpp_find_method(cls_lobby_svc, "SendPlayerCannotVerifyGameServer", 0), hk_cannot_verify, (void **)&orig_cannot_verify) ? 1 : 0;

        installed += install_il2cpp_hook(&g_hk_pickup_def, "PickupSerClient.CreatePickup(Default)",
            g_mi_pickup_def, hk_pickup_def, (void **)&orig_pickup_def) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_wep, "PickupSerClient.CreatePickup(Weapon)",
            g_mi_pickup_wep, hk_pickup_wep, (void **)&orig_pickup_wep) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_pickup_upd, "PickupSerClient.ComponentUpdate",
            s2cp_il2cpp_find_method(g_cls_pickup_ser, "ComponentUpdate", 0), hk_pickup_upd, (void **)&orig_pickup_upd) ? 1 : 0;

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

        installed += install_il2cpp_hook(&g_hk_minimap_rot, "MinimapManager.SetRotation",
            s2cp_il2cpp_find_method(cls_minimap, "SetRotation", 1), hk_minimap_rot, (void **)&orig_minimap_rot) ? 1 : 0;
        installed += install_il2cpp_hook(&g_hk_lobby_mismatch, "S2LobbyManager.SetPendingModMismatch",
            s2cp_il2cpp_find_method(g_cls_lobby_mgr, "SetPendingModMismatch", 1), hk_lobby_mismatch, (void **)&orig_lobby_mismatch) ? 1 : 0;
    }

    /* Always install S2CP transport hooks so crossplay events & handshake work cleanly */
    installed += install_il2cpp_hook(&g_hk_cli_connected, "GameplayNetClient.OnConnected",
        s2cp_il2cpp_find_method(g_cls_net_client, "OnConnected", 0), hk_cli_connected, (void **)&orig_cli_connected) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_disconn, "GameplayNetClient.Client_Disconnected",
        s2cp_il2cpp_find_method(g_cls_net_client, "Client_Disconnected", 0), hk_cli_disconn, (void **)&orig_cli_disconn) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_recv, "GameplayNetClient.Client_MessageReceived",
        s2cp_il2cpp_find_method(g_cls_net_client, "Client_MessageReceived", 2), hk_cli_recv, (void **)&orig_cli_recv) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_cli_update, "GameplayNetClient.Update",
        s2cp_il2cpp_find_method(g_cls_net_client, "Update", 0), hk_cli_update, (void **)&orig_cli_update) ? 1 : 0;

    installed += install_il2cpp_hook(&g_hk_srv_cli_conn, "GameplayNetServer.ClientConnected",
        s2cp_il2cpp_find_method(g_cls_net_server, "ClientManager_ClientConnected", 1), hk_srv_cli_conn, (void **)&orig_srv_cli_conn) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_recv, "GameplayNetServer.OnMessageReceived",
        s2cp_il2cpp_find_method(g_cls_net_server, "OnMessageReceived", 2), hk_srv_recv, (void **)&orig_srv_recv) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_fallback, "GameplayNetServer.StartFallbackForPlayers",
        s2cp_il2cpp_find_method(g_cls_net_server, "StartFallbackForPlayers", 0), hk_srv_fallback, (void **)&orig_srv_fallback) ? 1 : 0;
    installed += install_il2cpp_hook(&g_hk_srv_update, "GameplayNetServer.Update",
        s2cp_il2cpp_find_method(g_cls_net_server, "Update", 0), hk_srv_update, (void **)&orig_srv_update) ? 1 : 0;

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
        s2cp_defer_clear(&g_defer_queue, on_defer_expire_cb, NULL);
        LeaveCriticalSection(&g_net_cs);
        DeleteCriticalSection(&g_net_cs);
        g_net_cs_init = false;
    }
    if (g_n4_bypass_tls != TLS_OUT_OF_INDEXES) {
        TlsFree(g_n4_bypass_tls);
        g_n4_bypass_tls = TLS_OUT_OF_INDEXES;
    }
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
