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

#define S2CP_DEFER_MAX         256u
#define S2CP_DEFER_TTL_TICKS   120u
#define S2CP_KEEPALIVE_MAX_HIST 16u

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
    S2CP_DEFER_SHOP_INIT      = 4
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
    uint64_t           next_order;
} s2cp_defer_queue_t;

/* Return true when entry was successfully resolved/applied and should be removed. */
typedef bool (*s2cp_defer_ready_cb)(const s2cp_defer_entry_t *entry, void *user_ctx);
/* Optional cleanup callback when an entry expires or is evicted. */
typedef void (*s2cp_defer_expire_cb)(const s2cp_defer_entry_t *entry, void *user_ctx);

void s2cp_defer_queue_init(s2cp_defer_queue_t *q, uint32_t ttl_ticks);
s2cp_defer_enqueue_status_t s2cp_defer_enqueue(s2cp_defer_queue_t *q,
                                               s2cp_defer_kind_t kind,
                                               uint64_t entity_or_shop_id,
                                               uint32_t seq,
                                               uint32_t current_tick,
                                               uint64_t opaque_handle,
                                               uint32_t aux_data,
                                               s2cp_defer_expire_cb on_evict,
                                               void *user_ctx);
size_t s2cp_defer_expire_stale(s2cp_defer_queue_t *q,
                               uint32_t current_tick,
                               s2cp_defer_expire_cb on_expire,
                               void *user_ctx);
size_t s2cp_defer_drain_ready(s2cp_defer_queue_t *q,
                              uint32_t current_tick,
                              s2cp_defer_ready_cb is_ready_and_apply,
                              s2cp_defer_expire_cb on_expire,
                              void *user_ctx,
                              size_t max_drain);
void s2cp_defer_clear(s2cp_defer_queue_t *q,
                      s2cp_defer_expire_cb on_expire,
                      void *user_ctx);

/* N5: Minimap North Lock Policy */
float s2cp_normalize_minimap_rotation(float raw_deg,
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

#ifdef __cplusplus
}
#endif

#endif /* S2CP_NETCODE_POLICY_H */
