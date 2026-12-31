#ifndef S2CP_NETCODE_POLICY_H
#define S2CP_NETCODE_POLICY_H

#include "config.h"
#include "protocol.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S2CP_DEFER_MAX          512u
#define S2CP_DEFER_AUX_CAP      1024u
#define S2CP_DEFER_TTL_TICKS    120u
#define S2CP_KEEPALIVE_MAX_HIST 16u
#define S2CP_RTT_RING_CAP       16u
#define S2CP_MAX_PEERS          8u
#define S2CP_DESYNC_TICK_GRACE  180u

/* N1/N3: P2P Stall, Heartbeat, Retry & Verification Grace Policy */
typedef struct s2cp_p2p_policy {
    float    no_message_timeout_sec;
    float    connect_attempt_timeout_sec;
    float    relay_ready_timeout_sec;
    uint32_t max_connect_retries;
    float    verification_grace_sec;
    float    heartbeat_interval_sec;

    uint64_t last_packet_ms;
    uint64_t last_heartbeat_ms;
    uint64_t connect_started_ms;
    uint64_t verify_started_ms;
    uint64_t next_retry_allowed_ms;
    uint64_t jitter_rng;
    uint32_t retry_count;
    bool     connected;
    bool     connect_in_progress;
} s2cp_p2p_policy_t;

void s2cp_p2p_policy_init(s2cp_p2p_policy_t *p,
                          const s2cp_config_t *cfg,
                          uint64_t now_ms,
                          uint64_t jitter_seed);
void s2cp_p2p_policy_on_packet_received(s2cp_p2p_policy_t *p, uint64_t now_ms);
bool s2cp_p2p_policy_is_stalled(const s2cp_p2p_policy_t *p, uint64_t now_ms);
bool s2cp_p2p_policy_should_send_heartbeat(s2cp_p2p_policy_t *p, uint64_t now_ms);
void s2cp_p2p_policy_begin_connect(s2cp_p2p_policy_t *p, uint64_t now_ms);
bool s2cp_p2p_policy_should_retry_connect(s2cp_p2p_policy_t *p,
                                          uint64_t now_ms,
                                          uint32_t *out_backoff_ms);
void s2cp_p2p_policy_on_connected(s2cp_p2p_policy_t *p, uint64_t now_ms);
bool s2cp_p2p_policy_should_suppress_cannot_verify(const s2cp_p2p_policy_t *p, uint64_t now_ms);

/* N2: Transient Keepalive Error Filter */
typedef enum s2cp_disconnect_reason {
    S2CP_DISCONNECT_NETWORK_ERROR    = 1,
    S2CP_DISCONNECT_TIMEOUT          = 2,
    S2CP_DISCONNECT_KICKED           = 3,
    S2CP_DISCONNECT_VERSION_MISMATCH = 4,
    S2CP_DISCONNECT_USER_LEFT        = 5,
    S2CP_DISCONNECT_AUTH_FAILED      = 6
} s2cp_disconnect_reason_t;

typedef struct s2cp_keepalive_filter {
    uint32_t transient_threshold;
    uint32_t window_ms;
    uint64_t blip_times_ms[S2CP_KEEPALIVE_MAX_HIST];
    uint32_t blip_count;
    uint32_t suppressed_total;
    uint32_t escalated_total;
} s2cp_keepalive_filter_t;

void s2cp_keepalive_filter_init(s2cp_keepalive_filter_t *f,
                                uint32_t transient_threshold,
                                uint32_t window_ms);
bool s2cp_keepalive_filter_should_suppress(s2cp_keepalive_filter_t *f,
                                           s2cp_disconnect_reason_t reason,
                                           uint64_t now_ms,
                                           uint32_t *out_retry_backoff_ms);
void s2cp_keepalive_filter_on_keepalive_ok(s2cp_keepalive_filter_t *f);

/* N4: Bounded Deferred Serialization Queue */
typedef enum s2cp_defer_kind {
    S2CP_DEFER_PICKUP_DEFAULT = 1,
    S2CP_DEFER_PICKUP_WEAPON  = 2,
    S2CP_DEFER_ACTION_TRIGGER = 3,
    S2CP_DEFER_SHOP_INIT      = 4,
    S2CP_DEFER_ACTION_CREATE  = 5
} s2cp_defer_kind_t;

typedef enum s2cp_defer_enqueue_status {
    S2CP_DEFER_ENQUEUED        = 0,
    S2CP_DEFER_UPDATED_EXISTING = 1,
    S2CP_DEFER_EVICTED_OLDEST  = 2,
    S2CP_DEFER_ERR_INVALID     = -1
} s2cp_defer_enqueue_status_t;

typedef struct s2cp_defer_entry {
    uint64_t entity_or_shop_id;
    uint64_t opaque_handle;
    uint64_t insert_order;
    uint64_t enqueued_ms;
    uint32_t seq;
    uint32_t enqueued_tick;
    uint32_t aux_data;
    uint8_t  kind;
    bool     active;
} s2cp_defer_entry_t;

typedef struct s2cp_defer_stats {
    uint64_t enqueued_total;
    uint64_t drained_total;
    uint64_t expired_total;
    uint64_t evicted_oldest_total;
    uint64_t dedup_updated_total;
    size_t   active_count;
    size_t   peak_count;
} s2cp_defer_stats_t;

typedef struct s2cp_defer_queue {
    s2cp_defer_entry_t entries[S2CP_DEFER_MAX];
    s2cp_defer_stats_t stats;
    uint32_t           ttl_ticks;
    uint32_t           ttl_ms;
    uint64_t           next_order;
} s2cp_defer_queue_t;

/* Return true when entry was successfully resolved/applied and should be removed. */
typedef bool (*s2cp_defer_ready_cb)(const s2cp_defer_entry_t *entry, void *user_ctx);
/* Optional cleanup callback when an entry expires or is evicted. */
typedef void (*s2cp_defer_expire_cb)(const s2cp_defer_entry_t *entry, void *user_ctx);

void s2cp_defer_queue_init(s2cp_defer_queue_t *q, uint32_t ttl_ticks);
void s2cp_defer_queue_set_ttl_ms(s2cp_defer_queue_t *q, uint32_t ttl_ms);
s2cp_defer_enqueue_status_t s2cp_defer_enqueue(s2cp_defer_queue_t *q,
                                               s2cp_defer_kind_t kind,
                                               uint64_t entity_or_shop_id,
                                               uint32_t seq,
                                               uint32_t current_tick,
                                               uint64_t opaque_handle,
                                               uint32_t aux_data,
                                               s2cp_defer_expire_cb on_evict,
                                               void *user_ctx);
s2cp_defer_enqueue_status_t s2cp_defer_enqueue_timed(s2cp_defer_queue_t *q,
                                                     s2cp_defer_kind_t kind,
                                                     uint64_t entity_or_shop_id,
                                                     uint32_t seq,
                                                     uint32_t current_tick,
                                                     uint64_t now_ms,
                                                     uint64_t opaque_handle,
                                                     uint32_t aux_data,
                                                     s2cp_defer_expire_cb on_evict,
                                                     void *user_ctx);
size_t s2cp_defer_expire_stale(s2cp_defer_queue_t *q,
                               uint32_t current_tick,
                               s2cp_defer_expire_cb on_expire,
                               void *user_ctx);
size_t s2cp_defer_expire_stale_timed(s2cp_defer_queue_t *q,
                                     uint32_t current_tick,
                                     uint64_t now_ms,
                                     s2cp_defer_expire_cb on_expire,
                                     void *user_ctx);
size_t s2cp_defer_drain_ready(s2cp_defer_queue_t *q,
                              uint32_t current_tick,
                              s2cp_defer_ready_cb is_ready_and_apply,
                              s2cp_defer_expire_cb on_expire,
                              void *user_ctx,
                              size_t max_drain);
size_t s2cp_defer_drain_ready_timed(s2cp_defer_queue_t *q,
                                    uint32_t current_tick,
                                    uint64_t now_ms,
                                    s2cp_defer_ready_cb is_ready_and_apply,
                                    s2cp_defer_expire_cb on_expire,
                                    void *user_ctx,
                                    size_t max_drain);
size_t s2cp_defer_pop_ready_batch(s2cp_defer_queue_t *q,
                                  uint32_t current_tick,
                                  uint64_t now_ms,
                                  s2cp_defer_entry_t *out_entries,
                                  size_t max_batch,
                                  s2cp_defer_expire_cb on_expire,
                                  void *user_ctx);
s2cp_defer_enqueue_status_t s2cp_defer_requeue_entry(s2cp_defer_queue_t *q,
                                                     const s2cp_defer_entry_t *entry,
                                                     s2cp_defer_expire_cb on_evict,
                                                     void *user_ctx);
void s2cp_defer_clear(s2cp_defer_queue_t *q,
                      s2cp_defer_expire_cb on_expire,
                      void *user_ctx);

/* N5: Minimap North Lock Policy & R2 Tab Map Projection */
typedef struct s2cp_minimap_vec3 {
    float x;
    float y;
    float z;
} s2cp_minimap_vec3_t;

float s2cp_normalize_minimap_rotation(float raw_deg,
                                      bool lock_north,
                                      bool is_multiplayer);

s2cp_minimap_vec3_t s2cp_minimap_north_local_pos(s2cp_minimap_vec3_t player_pos,
                                                 s2cp_minimap_vec3_t map_scale,
                                                 float parent_rot_y_deg,
                                                 bool lock_north,
                                                 bool is_multiplayer);

/* N6: Deterministic State Checksum & Desync Detection */
typedef enum s2cp_desync_result {
    S2CP_SYNC_OK                 = 0,
    S2CP_SYNC_TICK_SKEW          = 1,
    S2CP_SYNC_MISMATCH_RECONCILE = 2,
    S2CP_SYNC_INVALID            = 3
} s2cp_desync_result_t;

uint64_t s2cp_compute_state_checksum(uint32_t tick,
                                     uint32_t level_seed,
                                     uint16_t player_count,
                                     uint32_t last_event_seq,
                                     uint64_t extra_state_hash);

s2cp_desync_result_t s2cp_check_state_checksum(const s2cp_state_checksum_t *local_state,
                                               const s2cp_state_checksum_t *remote_state,
                                               uint32_t max_tick_skew);

bool s2cp_is_authoritative_mismatch(const s2cp_state_checksum_t *local_state,
                                    const s2cp_state_checksum_t *remote_state);

bool s2cp_is_authoritative_resync_mismatch(const s2cp_state_checksum_t *local_state,
                                           const s2cp_state_checksum_t *remote_state,
                                           uint64_t local_mod_mask_lo,
                                           uint64_t local_mod_mask_hi,
                                           uint64_t remote_mod_mask_lo,
                                           uint64_t remote_mod_mask_hi);

typedef struct s2cp_desync_filter {
    uint32_t consecutive_mismatches;
    uint32_t threshold;
    uint32_t total_mismatches;
    uint32_t total_reconciles;
} s2cp_desync_filter_t;

void s2cp_desync_filter_init(s2cp_desync_filter_t *f, uint32_t threshold);
s2cp_desync_result_t s2cp_desync_filter_check(s2cp_desync_filter_t *f,
                                              const s2cp_state_checksum_t *local_state,
                                              const s2cp_state_checksum_t *remote_state,
                                              uint32_t max_tick_skew);

/* R6: RTT/Jitter EWMA Tracker (alpha = 0.2) with 16-slot ping correlation ring */
typedef struct s2cp_rtt_ping_slot {
    uint32_t seq;
    uint64_t send_ms;
    bool     valid;
} s2cp_rtt_ping_slot_t;

typedef struct s2cp_rtt_tracker {
    uint32_t rtt_ms;
    uint32_t jitter_ms;
    uint32_t min_rtt_ms;
    uint32_t max_rtt_ms;
    uint32_t samples;
    double   rtt_ewma;
    double   jitter_ewma;
    s2cp_rtt_ping_slot_t ring[S2CP_RTT_RING_CAP];
    size_t   ring_head;
} s2cp_rtt_tracker_t;

void s2cp_rtt_tracker_init(s2cp_rtt_tracker_t *t);
void s2cp_rtt_tracker_record_ping(s2cp_rtt_tracker_t *t, uint32_t seq, uint64_t send_ms);
bool s2cp_rtt_tracker_on_pong(s2cp_rtt_tracker_t *t,
                              uint32_t seq,
                              uint64_t echoed_send_ms,
                              uint64_t now_ms);
uint32_t s2cp_rtt_tracker_adaptive_resend_ms(const s2cp_rtt_tracker_t *t,
                                             uint32_t reliable_resend_min_ms);

/* R6/R7: Peer Registry & 64-bit Anti-Replay Sliding Window */
typedef enum s2cp_peer_state {
    S2CP_PEER_EMPTY        = 0,
    S2CP_PEER_ACTIVE       = 1,
    S2CP_PEER_GRACE        = 2,
    S2CP_PEER_RECONNECTING = 3
} s2cp_peer_state_t;

typedef enum s2cp_replay_status {
    S2CP_REPLAY_NEW       = 0,
    S2CP_REPLAY_DUPLICATE = 1,
    S2CP_REPLAY_GAP       = 2,
    S2CP_REPLAY_INVALID   = 3
} s2cp_replay_status_t;

typedef struct s2cp_peer_slot {
    uint64_t steam_id;
    uint64_t backend_guid_hash;
    uint64_t gameplay_guid_hash;
    uint64_t session_nonce;
    uint64_t last_rx_ms;
    uint64_t grace_deadline_ms;
    uint64_t event_replay_bitmap64;
    int32_t  net_conn_id;
    int32_t  grace_old_conn_id;
    uint32_t capabilities;
    uint32_t last_hb_seq;
    uint32_t last_event_seq;
    uint32_t rtt_ms;
    uint32_t jitter_ms;
    uint8_t  state;
} s2cp_peer_slot_t;

typedef struct s2cp_peer_table {
    s2cp_peer_slot_t peers[S2CP_MAX_PEERS];
} s2cp_peer_table_t;

s2cp_replay_status_t s2cp_anti_replay_check(uint32_t *last_seq,
                                            uint64_t *bitmap64,
                                            uint32_t incoming_seq);

#define S2CP_EVENT_REPLAY_MAX_BURSTS 3u

typedef struct s2cp_replay_backoff {
    uint32_t last_req_seq;
    uint32_t last_target_seq;
    uint32_t burst_count;
    uint64_t next_allowed_ms;
} s2cp_replay_backoff_t;

void s2cp_replay_backoff_reset(s2cp_replay_backoff_t *rb);
bool s2cp_replay_backoff_allow(s2cp_replay_backoff_t *rb,
                               uint32_t req_seq,
                               uint32_t target_seq,
                               uint64_t now_ms,
                               uint32_t *out_delay_ms);

void s2cp_peer_table_init(s2cp_peer_table_t *t);
s2cp_peer_slot_t *s2cp_peer_table_upsert_active(s2cp_peer_table_t *t,
                                                int32_t conn_id,
                                                uint64_t steam_id,
                                                uint64_t backend_guid_hash,
                                                uint64_t gameplay_guid_hash,
                                                uint64_t now_ms);
s2cp_peer_slot_t *s2cp_peer_table_find_by_conn(s2cp_peer_table_t *t, int32_t conn_id);
s2cp_peer_slot_t *s2cp_peer_table_find_by_guid(s2cp_peer_table_t *t,
                                               uint64_t backend_guid_hash,
                                               uint64_t gameplay_guid_hash);
bool s2cp_peer_table_enter_grace(s2cp_peer_table_t *t,
                                 int32_t conn_id,
                                 uint64_t now_ms,
                                 uint64_t grace_ms);
s2cp_peer_slot_t *s2cp_peer_table_rebind(s2cp_peer_table_t *t,
                                         uint64_t backend_guid_hash,
                                         uint64_t gameplay_guid_hash,
                                         uint64_t steam_id,
                                         int32_t new_conn_id,
                                         uint64_t now_ms);
size_t s2cp_peer_table_expire_grace(s2cp_peer_table_t *t,
                                    uint64_t now_ms,
                                    int32_t *out_expired_conn_ids,
                                    size_t max_out);
bool s2cp_peer_table_has_grace_peers(const s2cp_peer_table_t *t);
size_t s2cp_peer_table_active_count(const s2cp_peer_table_t *t);

/* R7: Client Rejoin Bookmark & Deterministic Reconnect FSM */
typedef enum s2cp_reconnect_state {
    S2CP_RECON_IDLE                   = 0,
    S2CP_RECON_CONNECTED              = 1,
    S2CP_RECON_TRANSIENT_RECOVERY     = 2,
    S2CP_RECON_CLEAN_MENU_REJOIN_READY = 3,
    S2CP_RECON_REJOINING              = 4
} s2cp_reconnect_state_t;

typedef struct s2cp_rejoin_bookmark {
    bool     valid;
    bool     match_started;
    bool     is_direct_p2p;
    uint64_t host_steam_id;
    uint64_t steam_lobby_id;
    char     backend_lobby_id[64];
    char     lobby_password[64];
    char     direct_endpoint[64];
    uint64_t local_backend_guid_hash;
    uint32_t last_event_seq;
    uint64_t saved_ms;
} s2cp_rejoin_bookmark_t;

typedef struct s2cp_reconnect_fsm {
    s2cp_reconnect_state_t state;
    bool     intentional_leave;
    bool     mp_connect_pending;
    bool     loading_screen_active;
    bool     already_in_lobby_retried;
    bool     clean_teardown_done;
    uint64_t loading_screen_started_ms;
    uint64_t recovery_started_ms;
    uint64_t next_attempt_ms;
    uint32_t attempt_count;
    uint32_t max_attempts;
    uint32_t retry_delay_ms;
    uint32_t loading_timeout_ms;
    s2cp_rejoin_bookmark_t bookmark;
} s2cp_reconnect_fsm_t;

void s2cp_reconnect_fsm_init(s2cp_reconnect_fsm_t *fsm, const s2cp_config_t *cfg);
void s2cp_reconnect_bookmark_save(s2cp_reconnect_fsm_t *fsm,
                                  bool is_direct_p2p,
                                  uint64_t host_steam_id,
                                  uint64_t steam_lobby_id,
                                  const char *backend_lobby_id,
                                  const char *lobby_password,
                                  const char *direct_endpoint,
                                  uint64_t local_backend_guid_hash,
                                  uint64_t now_ms);
void s2cp_reconnect_bookmark_clear(s2cp_reconnect_fsm_t *fsm);
void s2cp_reconnect_on_connect_begin(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms);
void s2cp_reconnect_on_connected(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms);
void s2cp_reconnect_on_intentional_leave(s2cp_reconnect_fsm_t *fsm);
s2cp_reconnect_state_t s2cp_reconnect_on_unexpected_disconnect(s2cp_reconnect_fsm_t *fsm,
                                                               uint64_t now_ms);
void s2cp_reconnect_step_recovery(s2cp_reconnect_fsm_t *fsm,
                                  uint64_t now_ms,
                                  bool *out_should_retry,
                                  bool *out_exhausted);
bool s2cp_reconnect_begin_manual_rejoin(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms);
bool s2cp_reconnect_on_already_in_lobby(s2cp_reconnect_fsm_t *fsm);
void s2cp_reconnect_on_loading_screen_show(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms);
void s2cp_reconnect_on_loading_screen_hide(s2cp_reconnect_fsm_t *fsm);
bool s2cp_reconnect_is_loading_timed_out(const s2cp_reconnect_fsm_t *fsm, uint64_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_NETCODE_POLICY_H */
