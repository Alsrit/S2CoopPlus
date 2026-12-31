#include "netcode_policy.h"

#include <math.h>
#include <string.h>

static uint64_t s2cp_policy_splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static uint64_t s2cp_sec_to_ms(float sec) {
    if (!isfinite(sec) || sec <= 0.0f) {
        return 0u;
    }
    double ms = (double)sec * 1000.0;
    if (ms >= 86400000.0) {
        return 86400000ULL;
    }
    return (uint64_t)ms;
}

/* ---------------- N1 / N3: P2P Policy ---------------- */

void s2cp_p2p_policy_init(s2cp_p2p_policy_t *p,
                          const s2cp_config_t *cfg,
                          uint64_t now_ms,
                          uint64_t jitter_seed) {
    if (!p) {
        return;
    }
    memset(p, 0, sizeof(*p));

    s2cp_config_t def;
    if (!cfg) {
        s2cp_config_set_defaults(&def);
        cfg = &def;
    }

    p->no_message_timeout_sec      = cfg->no_message_timeout_sec;
    p->connect_attempt_timeout_sec = cfg->connect_attempt_timeout_sec;
    p->relay_ready_timeout_sec     = cfg->relay_ready_timeout_sec;
    p->max_connect_retries         = cfg->max_connect_retries;
    p->verification_grace_sec      = cfg->verification_grace_sec;
    p->heartbeat_interval_sec      = cfg->heartbeat_interval_sec;

    p->last_packet_ms      = now_ms;
    p->last_heartbeat_ms   = now_ms;
    p->connect_started_ms  = now_ms;
    p->verify_started_ms   = now_ms;
    p->next_retry_allowed_ms = now_ms;
    p->jitter_rng          = (jitter_seed != 0ULL) ? jitter_seed : 0x53324350A1B2C3D4ULL;
    p->retry_count         = 0u;
    p->connected           = false;
    p->connect_in_progress = false;
}

void s2cp_p2p_policy_on_packet_received(s2cp_p2p_policy_t *p, uint64_t now_ms) {
    if (!p) {
        return;
    }
    if (now_ms >= p->last_packet_ms) {
        p->last_packet_ms = now_ms;
    }
}

bool s2cp_p2p_policy_is_stalled(const s2cp_p2p_policy_t *p, uint64_t now_ms) {
    if (!p) {
        return false;
    }
    if (now_ms <= p->last_packet_ms) {
        return false;
    }
    uint64_t timeout_ms = s2cp_sec_to_ms(p->no_message_timeout_sec);
    return (now_ms - p->last_packet_ms) >= timeout_ms;
}

bool s2cp_p2p_policy_should_send_heartbeat(s2cp_p2p_policy_t *p, uint64_t now_ms) {
    if (!p) {
        return false;
    }
    uint64_t interval_ms = s2cp_sec_to_ms(p->heartbeat_interval_sec);
    if (interval_ms == 0u) {
        interval_ms = 1500u;
    }
    if (now_ms >= p->last_heartbeat_ms &&
        (now_ms - p->last_heartbeat_ms) >= interval_ms) {
        p->last_heartbeat_ms = now_ms;
        return true;
    }
    return false;
}

void s2cp_p2p_policy_begin_connect(s2cp_p2p_policy_t *p, uint64_t now_ms) {
    if (!p) {
        return;
    }
    p->connect_started_ms    = now_ms;
    p->verify_started_ms     = now_ms;
    p->last_packet_ms        = now_ms;
    p->next_retry_allowed_ms = now_ms;
    p->retry_count           = 0u;
    p->connected             = false;
    p->connect_in_progress   = true;
}

bool s2cp_p2p_policy_should_retry_connect(s2cp_p2p_policy_t *p,
                                          uint64_t now_ms,
                                          uint32_t *out_backoff_ms) {
    if (!p) {
        return false;
    }
    if (p->retry_count >= p->max_connect_retries) {
        p->connect_in_progress = false;
        return false;
    }

    uint32_t shift = p->retry_count;
    if (shift > 4u) {
        shift = 4u;
    }
    uint32_t base_backoff_ms = 500u << shift; /* 500, 1000, 2000, 4000, 8000 */
    uint32_t jitter_ms = (uint32_t)(s2cp_policy_splitmix64(&p->jitter_rng) % 251ULL);
    uint32_t total_backoff_ms = base_backoff_ms + jitter_ms;

    p->retry_count++;
    p->connect_in_progress   = true;
    p->next_retry_allowed_ms = now_ms + (uint64_t)total_backoff_ms;

    if (out_backoff_ms) {
        *out_backoff_ms = total_backoff_ms;
    }
    return true;
}

void s2cp_p2p_policy_on_connected(s2cp_p2p_policy_t *p, uint64_t now_ms) {
    if (!p) {
        return;
    }
    p->connected           = true;
    p->connect_in_progress = false;
    p->retry_count         = 0u;
    p->last_packet_ms      = now_ms;
    p->last_heartbeat_ms   = now_ms;
    p->verify_started_ms   = now_ms;
}

bool s2cp_p2p_policy_should_suppress_cannot_verify(const s2cp_p2p_policy_t *p,
                                                   uint64_t now_ms) {
    if (!p) {
        return false;
    }
    if (p->connect_in_progress || p->retry_count < p->max_connect_retries) {
        uint64_t grace_ms = s2cp_sec_to_ms(p->verification_grace_sec);
        if (now_ms <= p->verify_started_ms ||
            (now_ms - p->verify_started_ms) < grace_ms) {
            return true;
        }
        if (p->connect_in_progress && p->retry_count < p->max_connect_retries) {
            return true;
        }
    }
    return false;
}

/* ---------------- N2: Transient Keepalive Filter ---------------- */

void s2cp_keepalive_filter_init(s2cp_keepalive_filter_t *f,
                                uint32_t transient_threshold,
                                uint32_t window_ms) {
    if (!f) {
        return;
    }
    memset(f, 0, sizeof(*f));
    f->transient_threshold = (transient_threshold > 0u) ? transient_threshold : 3u;
    if (f->transient_threshold > S2CP_KEEPALIVE_MAX_HIST) {
        f->transient_threshold = S2CP_KEEPALIVE_MAX_HIST;
    }
    f->window_ms = (window_ms > 0u) ? window_ms : 30000u;
}

bool s2cp_keepalive_filter_should_suppress(s2cp_keepalive_filter_t *f,
                                           s2cp_disconnect_reason_t reason,
                                           uint64_t now_ms,
                                           uint32_t *out_retry_backoff_ms) {
    if (out_retry_backoff_ms) {
        *out_retry_backoff_ms = 0u;
    }
    if (!f) {
        return false;
    }

    /* Non-network disconnects (kicks, version mismatch, user leave, auth) must pass immediately. */
    if (reason != S2CP_DISCONNECT_NETWORK_ERROR) {
        f->escalated_total++;
        return false;
    }

    /* Prune timestamps outside the sliding window [now_ms - window_ms, now_ms]. */
    uint32_t kept = 0u;
    for (uint32_t i = 0u; i < f->blip_count; ++i) {
        uint64_t t = f->blip_times_ms[i];
        if (now_ms >= t && (now_ms - t) <= (uint64_t)f->window_ms) {
            f->blip_times_ms[kept++] = t;
        }
    }
    f->blip_count = kept;

    if (f->blip_count < S2CP_KEEPALIVE_MAX_HIST) {
        f->blip_times_ms[f->blip_count++] = now_ms;
    } else {
        for (uint32_t i = 1u; i < S2CP_KEEPALIVE_MAX_HIST; ++i) {
            f->blip_times_ms[i - 1u] = f->blip_times_ms[i];
        }
        f->blip_times_ms[S2CP_KEEPALIVE_MAX_HIST - 1u] = now_ms;
    }

    if (f->blip_count < f->transient_threshold) {
        uint32_t shift = (f->blip_count > 0u) ? (f->blip_count - 1u) : 0u;
        if (shift > 4u) {
            shift = 4u;
        }
        if (out_retry_backoff_ms) {
            *out_retry_backoff_ms = 1000u << shift; /* 1s, 2s, 4s... */
        }
        f->suppressed_total++;
        return true;
    }

    f->escalated_total++;
    return false;
}

void s2cp_keepalive_filter_on_keepalive_ok(s2cp_keepalive_filter_t *f) {
    if (!f) {
        return;
    }
    f->blip_count = 0u;
}

/* ---------------- N4: Bounded Deferred Serialization Queue ---------------- */

void s2cp_defer_queue_init(s2cp_defer_queue_t *q, uint32_t ttl_ticks) {
    if (!q) {
        return;
    }
    memset(q, 0, sizeof(*q));
    q->ttl_ticks  = (ttl_ticks > 0u) ? ttl_ticks : S2CP_DEFER_TTL_TICKS;
    q->ttl_ms     = 0u;
    q->next_order = 1u;
}

void s2cp_defer_queue_set_ttl_ms(s2cp_defer_queue_t *q, uint32_t ttl_ms) {
    if (!q) {
        return;
    }
    q->ttl_ms = ttl_ms;
}

static bool s2cp_defer_is_expired(const s2cp_defer_entry_t *e,
                                  uint32_t current_tick,
                                  uint64_t now_ms,
                                  uint32_t ttl_ticks,
                                  uint32_t ttl_ms) {
    if (ttl_ms > 0u && now_ms > 0ULL && e->enqueued_ms > 0ULL) {
        return (now_ms >= e->enqueued_ms) &&
               ((now_ms - e->enqueued_ms) >= (uint64_t)ttl_ms);
    }
    if (ttl_ticks == 0u) {
        return false;
    }
    return (uint32_t)(current_tick - e->enqueued_tick) >= ttl_ticks;
}

size_t s2cp_defer_expire_stale_timed(s2cp_defer_queue_t *q,
                                     uint32_t current_tick,
                                     uint64_t now_ms,
                                     s2cp_defer_expire_cb on_expire,
                                     void *user_ctx) {
    if (!q) {
        return 0u;
    }
    size_t expired = 0u;
    for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
        s2cp_defer_entry_t *e = &q->entries[i];
        if (e->active &&
            s2cp_defer_is_expired(e, current_tick, now_ms, q->ttl_ticks, q->ttl_ms)) {
            if (on_expire) {
                on_expire(e, user_ctx);
            }
            e->active = false;
            q->stats.active_count--;
            q->stats.expired_total++;
            expired++;
        }
    }
    return expired;
}

size_t s2cp_defer_expire_stale(s2cp_defer_queue_t *q,
                               uint32_t current_tick,
                               s2cp_defer_expire_cb on_expire,
                               void *user_ctx) {
    return s2cp_defer_expire_stale_timed(q, current_tick, 0ULL, on_expire, user_ctx);
}

static s2cp_defer_enqueue_status_t s2cp_defer_enqueue_internal(s2cp_defer_queue_t *q,
                                                               s2cp_defer_kind_t kind,
                                                               uint64_t entity_or_shop_id,
                                                               uint32_t seq,
                                                               uint32_t current_tick,
                                                               uint64_t now_ms,
                                                               uint64_t opaque_handle,
                                                               uint32_t aux_data,
                                                               bool preserve_timestamps,
                                                               s2cp_defer_expire_cb on_evict,
                                                               void *user_ctx) {
    if (!q || kind < S2CP_DEFER_PICKUP_DEFAULT || kind > S2CP_DEFER_ACTION_CREATE) {
        return S2CP_DEFER_ERR_INVALID;
    }

    /* 1. Deduplicate in-place on (kind, entity_or_shop_id) across ticks. */
    size_t free_idx = S2CP_DEFER_MAX;
    for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
        s2cp_defer_entry_t *e = &q->entries[i];
        if (e->active) {
            if (e->kind == (uint8_t)kind &&
                e->entity_or_shop_id == entity_or_shop_id) {
                if (on_evict) {
                    on_evict(e, user_ctx);
                }
                e->opaque_handle = opaque_handle;
                e->aux_data      = aux_data;
                e->seq           = seq;
                if (!preserve_timestamps) {
                    e->enqueued_tick = current_tick;
                    e->enqueued_ms   = now_ms;
                }
                q->stats.dedup_updated_total++;
                return S2CP_DEFER_UPDATED_EXISTING;
            }
        } else if (free_idx == S2CP_DEFER_MAX) {
            free_idx = i;
        }
    }

    /* 2. If full, first expire stale entries to reclaim space cleanly. */
    if (free_idx == S2CP_DEFER_MAX) {
        (void)s2cp_defer_expire_stale_timed(q, current_tick, now_ms, on_evict, user_ctx);
        for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
            if (!q->entries[i].active) {
                free_idx = i;
                break;
            }
        }
    }

    /* 3. If still full, evict the oldest entry cleanly without dropping the batch. */
    bool evicted = false;
    if (free_idx == S2CP_DEFER_MAX) {
        size_t oldest_idx = 0u;
        uint64_t oldest_order = q->entries[0].insert_order;
        for (size_t i = 1u; i < S2CP_DEFER_MAX; ++i) {
            if (q->entries[i].insert_order < oldest_order) {
                oldest_order = q->entries[i].insert_order;
                oldest_idx = i;
            }
        }
        if (on_evict) {
            on_evict(&q->entries[oldest_idx], user_ctx);
        }
        q->entries[oldest_idx].active = false;
        q->stats.active_count--;
        q->stats.evicted_oldest_total++;
        free_idx = oldest_idx;
        evicted = true;
    }

    s2cp_defer_entry_t *dst = &q->entries[free_idx];
    dst->entity_or_shop_id = entity_or_shop_id;
    dst->opaque_handle     = opaque_handle;
    dst->insert_order      = q->next_order++;
    dst->enqueued_ms       = now_ms;
    dst->seq               = seq;
    dst->enqueued_tick     = current_tick;
    dst->aux_data          = aux_data;
    dst->kind              = (uint8_t)kind;
    dst->active            = true;

    q->stats.active_count++;
    q->stats.enqueued_total++;
    if (q->stats.active_count > q->stats.peak_count) {
        q->stats.peak_count = q->stats.active_count;
    }

    return evicted ? S2CP_DEFER_EVICTED_OLDEST : S2CP_DEFER_ENQUEUED;
}

s2cp_defer_enqueue_status_t s2cp_defer_enqueue_timed(s2cp_defer_queue_t *q,
                                                     s2cp_defer_kind_t kind,
                                                     uint64_t entity_or_shop_id,
                                                     uint32_t seq,
                                                     uint32_t current_tick,
                                                     uint64_t now_ms,
                                                     uint64_t opaque_handle,
                                                     uint32_t aux_data,
                                                     s2cp_defer_expire_cb on_evict,
                                                     void *user_ctx) {
    return s2cp_defer_enqueue_internal(q, kind, entity_or_shop_id, seq, current_tick,
                                       now_ms, opaque_handle, aux_data, false,
                                       on_evict, user_ctx);
}

s2cp_defer_enqueue_status_t s2cp_defer_enqueue(s2cp_defer_queue_t *q,
                                               s2cp_defer_kind_t kind,
                                               uint64_t entity_or_shop_id,
                                               uint32_t seq,
                                               uint32_t current_tick,
                                               uint64_t opaque_handle,
                                               uint32_t aux_data,
                                               s2cp_defer_expire_cb on_evict,
                                               void *user_ctx) {
    return s2cp_defer_enqueue_internal(q, kind, entity_or_shop_id, seq, current_tick,
                                       0ULL, opaque_handle, aux_data, false,
                                       on_evict, user_ctx);
}

static size_t s2cp_defer_collect_sorted_indices(const s2cp_defer_queue_t *q,
                                                size_t out_indices[S2CP_DEFER_MAX]) {
    size_t count = 0u;
    for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
        if (q->entries[i].active) {
            out_indices[count++] = i;
        }
    }
    for (size_t i = 1u; i < count; ++i) {
        size_t key_idx = out_indices[i];
        uint64_t key_order = q->entries[key_idx].insert_order;
        size_t j = i;
        while (j > 0u && q->entries[out_indices[j - 1u]].insert_order > key_order) {
            out_indices[j] = out_indices[j - 1u];
            --j;
        }
        out_indices[j] = key_idx;
    }
    return count;
}

size_t s2cp_defer_drain_ready_timed(s2cp_defer_queue_t *q,
                                    uint32_t current_tick,
                                    uint64_t now_ms,
                                    s2cp_defer_ready_cb is_ready_and_apply,
                                    s2cp_defer_expire_cb on_expire,
                                    void *user_ctx,
                                    size_t max_drain) {
    if (!q || !is_ready_and_apply) {
        return 0u;
    }
    if (max_drain == 0u || max_drain > S2CP_DEFER_MAX) {
        max_drain = S2CP_DEFER_MAX;
    }

    (void)s2cp_defer_expire_stale_timed(q, current_tick, now_ms, on_expire, user_ctx);

    size_t indices[S2CP_DEFER_MAX];
    size_t count = s2cp_defer_collect_sorted_indices(q, indices);

    size_t drained = 0u;
    for (size_t i = 0u; i < count && drained < max_drain; ++i) {
        s2cp_defer_entry_t *e = &q->entries[indices[i]];
        if (!e->active) {
            continue;
        }
        if (is_ready_and_apply(e, user_ctx)) {
            e->active = false;
            q->stats.active_count--;
            q->stats.drained_total++;
            drained++;
        }
    }
    return drained;
}

size_t s2cp_defer_drain_ready(s2cp_defer_queue_t *q,
                              uint32_t current_tick,
                              s2cp_defer_ready_cb is_ready_and_apply,
                              s2cp_defer_expire_cb on_expire,
                              void *user_ctx,
                              size_t max_drain) {
    return s2cp_defer_drain_ready_timed(q, current_tick, 0ULL,
                                        is_ready_and_apply, on_expire, user_ctx, max_drain);
}

size_t s2cp_defer_pop_ready_batch(s2cp_defer_queue_t *q,
                                  uint32_t current_tick,
                                  uint64_t now_ms,
                                  s2cp_defer_entry_t *out_entries,
                                  size_t max_batch,
                                  s2cp_defer_expire_cb on_expire,
                                  void *user_ctx) {
    if (!q || !out_entries || max_batch == 0u) {
        return 0u;
    }
    (void)s2cp_defer_expire_stale_timed(q, current_tick, now_ms, on_expire, user_ctx);

    size_t indices[S2CP_DEFER_MAX];
    size_t count = s2cp_defer_collect_sorted_indices(q, indices);
    size_t popped = 0u;
    for (size_t i = 0u; i < count && popped < max_batch; ++i) {
        s2cp_defer_entry_t *e = &q->entries[indices[i]];
        if (!e->active) {
            continue;
        }
        out_entries[popped++] = *e;
        e->active = false;
        q->stats.active_count--;
    }
    return popped;
}

s2cp_defer_enqueue_status_t s2cp_defer_requeue_entry(s2cp_defer_queue_t *q,
                                                     const s2cp_defer_entry_t *entry,
                                                     s2cp_defer_expire_cb on_evict,
                                                     void *user_ctx) {
    if (!q || !entry) {
        return S2CP_DEFER_ERR_INVALID;
    }
    return s2cp_defer_enqueue_internal(q, (s2cp_defer_kind_t)entry->kind,
                                       entry->entity_or_shop_id, entry->seq,
                                       entry->enqueued_tick, entry->enqueued_ms,
                                       entry->opaque_handle, entry->aux_data, true,
                                       on_evict, user_ctx);
}

void s2cp_defer_clear(s2cp_defer_queue_t *q,
                      s2cp_defer_expire_cb on_expire,
                      void *user_ctx) {
    if (!q) {
        return;
    }
    for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
        if (q->entries[i].active) {
            if (on_expire) {
                on_expire(&q->entries[i], user_ctx);
            }
            q->entries[i].active = false;
        }
    }
    q->stats.active_count = 0u;
}

/* ---------------- N5: Minimap North Lock ---------------- */

float s2cp_normalize_minimap_rotation(float raw_deg,
                                      bool lock_north,
                                      bool is_multiplayer) {
    if (!isfinite(raw_deg)) {
        return 0.0f;
    }
    if (lock_north && is_multiplayer) {
        return 0.0f;
    }
    float norm = fmodf(raw_deg, 360.0f);
    if (norm < 0.0f) {
        norm += 360.0f;
    }
    if (norm >= 360.0f || norm == -0.0f) {
        norm = 0.0f;
    }
    return norm;
}

s2cp_minimap_vec3_t s2cp_minimap_north_local_pos(s2cp_minimap_vec3_t player_pos,
                                                 s2cp_minimap_vec3_t map_scale,
                                                 float parent_rot_y_deg,
                                                 bool lock_north,
                                                 bool is_multiplayer) {
    float px = isfinite(player_pos.x) ? player_pos.x : 0.0f;
    float py = isfinite(player_pos.y) ? player_pos.y : 0.0f;
    float pz = isfinite(player_pos.z) ? player_pos.z : 0.0f;

    float sx = isfinite(map_scale.x) ? map_scale.x : 1.0f;
    float sy = isfinite(map_scale.y) ? map_scale.y : 1.0f;
    float sz = isfinite(map_scale.z) ? map_scale.z : 1.0f;

    float vx = -(px * sx);
    float vy = -(py * sy);
    float vz = -(pz * sz);

    if (lock_north && is_multiplayer) {
        s2cp_minimap_vec3_t out = { vx, vy, vz };
        return out;
    }

    float yaw = isfinite(parent_rot_y_deg) ? parent_rot_y_deg : 0.0f;
    float rad = -yaw * (3.14159265358979323846f / 180.0f);
    float c = cosf(rad);
    float s = sinf(rad);

    /* Unity Quaternion.Euler(0, -parentRotY, 0) * v */
    s2cp_minimap_vec3_t out;
    out.x = vx * c + vz * s;
    out.y = vy;
    out.z = -vx * s + vz * c;
    return out;
}

/* ---------------- N6: Desync Detection ---------------- */

uint64_t s2cp_compute_state_checksum(uint32_t tick,
                                     uint32_t level_seed,
                                     uint16_t player_count,
                                     uint32_t last_event_seq,
                                     uint64_t extra_state_hash) {
    uint8_t buf[22];
    s2cp_write_u32_le(buf + 0, tick);
    s2cp_write_u32_le(buf + 4, level_seed);
    s2cp_write_u16_le(buf + 8, player_count);
    s2cp_write_u32_le(buf + 10, last_event_seq);
    s2cp_write_u64_le(buf + 14, extra_state_hash);
    return s2cp_fnv1a_64(buf, sizeof(buf));
}

s2cp_desync_result_t s2cp_check_state_checksum(const s2cp_state_checksum_t *local_state,
                                               const s2cp_state_checksum_t *remote_state,
                                               uint32_t max_tick_skew) {
    if (!local_state || !remote_state) {
        return S2CP_SYNC_INVALID;
    }
    if (local_state->level_seed != remote_state->level_seed ||
        local_state->player_count != remote_state->player_count) {
        return S2CP_SYNC_MISMATCH_RECONCILE;
    }
    uint32_t tick_diff = (local_state->tick >= remote_state->tick)
                             ? (local_state->tick - remote_state->tick)
                             : (remote_state->tick - local_state->tick);
    if (tick_diff == 0u) {
        if (local_state->last_event_seq != remote_state->last_event_seq ||
            local_state->state_hash64 != remote_state->state_hash64) {
            return S2CP_SYNC_MISMATCH_RECONCILE;
        }
        return S2CP_SYNC_OK;
    }
    if (tick_diff <= max_tick_skew &&
        local_state->last_event_seq == remote_state->last_event_seq) {
        return S2CP_SYNC_TICK_SKEW;
    }
    return S2CP_SYNC_MISMATCH_RECONCILE;
}

bool s2cp_is_authoritative_mismatch(const s2cp_state_checksum_t *local_state,
                                    const s2cp_state_checksum_t *remote_state) {
    if (!local_state || !remote_state) {
        return true;
    }
    if (local_state->level_seed != remote_state->level_seed) {
        return true;
    }
    if (local_state->player_count != remote_state->player_count) {
        return true;
    }
    if (local_state->flags != remote_state->flags) {
        return true;
    }
    if (local_state->last_event_seq != remote_state->last_event_seq) {
        return true;
    }
    return false;
}

bool s2cp_is_authoritative_resync_mismatch(const s2cp_state_checksum_t *local_state,
                                           const s2cp_state_checksum_t *remote_state,
                                           uint64_t local_mod_mask_lo,
                                           uint64_t local_mod_mask_hi,
                                           uint64_t remote_mod_mask_lo,
                                           uint64_t remote_mod_mask_hi) {
    if (s2cp_is_authoritative_mismatch(local_state, remote_state)) {
        return true;
    }
    if (local_mod_mask_lo != remote_mod_mask_lo ||
        local_mod_mask_hi != remote_mod_mask_hi) {
        return true;
    }
    return false;
}

void s2cp_desync_filter_init(s2cp_desync_filter_t *f, uint32_t threshold) {
    if (!f) {
        return;
    }
    memset(f, 0, sizeof(*f));
    f->threshold = (threshold > 0u) ? threshold : 2u;
}

s2cp_desync_result_t s2cp_desync_filter_check(s2cp_desync_filter_t *f,
                                              const s2cp_state_checksum_t *local_state,
                                              const s2cp_state_checksum_t *remote_state,
                                              uint32_t max_tick_skew) {
    s2cp_desync_result_t raw = s2cp_check_state_checksum(local_state, remote_state, max_tick_skew);
    if (!f) {
        return raw;
    }
    if (raw == S2CP_SYNC_OK || raw == S2CP_SYNC_TICK_SKEW) {
        f->consecutive_mismatches = 0u;
        return raw;
    }
    if (raw == S2CP_SYNC_MISMATCH_RECONCILE) {
        f->consecutive_mismatches++;
        f->total_mismatches++;
        uint32_t thresh = (f->threshold > 0u) ? f->threshold : 2u;
        if (f->consecutive_mismatches < thresh) {
            return S2CP_SYNC_TICK_SKEW;
        }
        f->total_reconciles++;
        return S2CP_SYNC_MISMATCH_RECONCILE;
    }
    return raw;
}

/* ---------------- R6: RTT/Jitter EWMA Tracker ---------------- */

void s2cp_rtt_tracker_init(s2cp_rtt_tracker_t *t) {
    if (!t) {
        return;
    }
    memset(t, 0, sizeof(*t));
}

void s2cp_rtt_tracker_record_ping(s2cp_rtt_tracker_t *t, uint32_t seq, uint64_t send_ms) {
    if (!t) {
        return;
    }
    s2cp_rtt_ping_slot_t *slot = &t->ring[t->ring_head % S2CP_RTT_RING_CAP];
    slot->seq     = seq;
    slot->send_ms = send_ms;
    slot->valid   = true;
    t->ring_head  = (t->ring_head + 1u) % S2CP_RTT_RING_CAP;
}

bool s2cp_rtt_tracker_on_pong(s2cp_rtt_tracker_t *t,
                              uint32_t seq,
                              uint64_t echoed_send_ms,
                              uint64_t now_ms) {
    if (!t) {
        return false;
    }
    uint64_t send_ms = 0ULL;
    bool found = false;
    for (size_t i = 0u; i < S2CP_RTT_RING_CAP; ++i) {
        if (t->ring[i].valid && t->ring[i].seq == seq) {
            send_ms = t->ring[i].send_ms;
            t->ring[i].valid = false;
            found = true;
            break;
        }
    }
    if (!found) {
        if (echoed_send_ms == 0ULL || now_ms < echoed_send_ms) {
            return false;
        }
        send_ms = echoed_send_ms;
    }
    if (now_ms < send_ms) {
        return false;
    }
    uint64_t diff = now_ms - send_ms;
    if (diff > 30000ULL) {
        diff = 30000ULL;
    }
    double sample = (double)diff;
    if (t->samples == 0u) {
        t->rtt_ewma    = sample;
        t->jitter_ewma = 0.0;
        t->min_rtt_ms  = (uint32_t)diff;
        t->max_rtt_ms  = (uint32_t)diff;
    } else {
        double delta = fabs(sample - t->rtt_ewma);
        t->rtt_ewma    = 0.8 * t->rtt_ewma + 0.2 * sample;
        t->jitter_ewma = 0.8 * t->jitter_ewma + 0.2 * delta;
        if ((uint32_t)diff < t->min_rtt_ms) t->min_rtt_ms = (uint32_t)diff;
        if ((uint32_t)diff > t->max_rtt_ms) t->max_rtt_ms = (uint32_t)diff;
    }
    t->samples++;
    t->rtt_ms    = (uint32_t)(t->rtt_ewma + 0.5);
    t->jitter_ms = (uint32_t)(t->jitter_ewma + 0.5);
    return true;
}

uint32_t s2cp_rtt_tracker_adaptive_resend_ms(const s2cp_rtt_tracker_t *t,
                                             uint32_t reliable_resend_min_ms) {
    uint32_t floor_ms = (reliable_resend_min_ms > 0u) ? reliable_resend_min_ms : 600u;
    if (!t || t->samples == 0u) {
        return floor_ms;
    }
    double raw = (double)t->rtt_ms * 1.5 + (double)t->jitter_ms;
    uint32_t computed = (raw > 0.0) ? (uint32_t)(raw + 0.5) : 0u;
    if (computed < floor_ms) {
        return floor_ms;
    }
    uint32_t ceiling_ms = (floor_ms > 2500u) ? floor_ms : 2500u;
    if (computed > ceiling_ms) {
        return ceiling_ms;
    }
    return computed;
}

/* ---------------- R6/R7: Peer Registry & Anti-Replay ---------------- */

s2cp_replay_status_t s2cp_anti_replay_check(uint32_t *last_seq,
                                            uint64_t *bitmap64,
                                            uint32_t incoming_seq) {
    if (!last_seq || !bitmap64 || incoming_seq == 0u) {
        return S2CP_REPLAY_INVALID;
    }
    if (*last_seq == 0u) {
        *last_seq = incoming_seq;
        *bitmap64 = 1ULL;
        return (incoming_seq > 1u) ? S2CP_REPLAY_GAP : S2CP_REPLAY_NEW;
    }
    if (incoming_seq == *last_seq) {
        return S2CP_REPLAY_DUPLICATE;
    }
    if (incoming_seq > *last_seq) {
        uint32_t diff = incoming_seq - *last_seq;
        if (diff >= 64u) {
            *bitmap64 = 1ULL;
        } else {
            *bitmap64 = (*bitmap64 << diff) | 1ULL;
        }
        *last_seq = incoming_seq;
        return (diff > 1u) ? S2CP_REPLAY_GAP : S2CP_REPLAY_NEW;
    }
    uint32_t age = *last_seq - incoming_seq;
    if (age >= 64u) {
        return S2CP_REPLAY_DUPLICATE;
    }
    uint64_t bit = 1ULL << age;
    if ((*bitmap64 & bit) != 0ULL) {
        return S2CP_REPLAY_DUPLICATE;
    }
    *bitmap64 |= bit;
    return S2CP_REPLAY_NEW;
}

void s2cp_peer_table_init(s2cp_peer_table_t *t) {
    if (!t) {
        return;
    }
    memset(t, 0, sizeof(*t));
    for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
        t->peers[i].net_conn_id       = -1;
        t->peers[i].grace_old_conn_id = -1;
    }
}

s2cp_peer_slot_t *s2cp_peer_table_find_by_conn(s2cp_peer_table_t *t, int32_t conn_id) {
    if (!t || conn_id < 0) {
        return NULL;
    }
    for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
        s2cp_peer_slot_t *p = &t->peers[i];
        if (p->state != (uint8_t)S2CP_PEER_EMPTY && p->net_conn_id == conn_id) {
            return p;
        }
    }
    return NULL;
}

s2cp_peer_slot_t *s2cp_peer_table_find_by_guid(s2cp_peer_table_t *t,
                                               uint64_t backend_guid_hash,
                                               uint64_t gameplay_guid_hash) {
    if (!t || (backend_guid_hash == 0ULL && gameplay_guid_hash == 0ULL)) {
        return NULL;
    }
    for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
        s2cp_peer_slot_t *p = &t->peers[i];
        if (p->state == (uint8_t)S2CP_PEER_EMPTY) {
            continue;
        }
        if ((backend_guid_hash != 0ULL && p->backend_guid_hash == backend_guid_hash) ||
            (gameplay_guid_hash != 0ULL && p->gameplay_guid_hash == gameplay_guid_hash)) {
            return p;
        }
    }
    return NULL;
}

s2cp_peer_slot_t *s2cp_peer_table_upsert_active(s2cp_peer_table_t *t,
                                                int32_t conn_id,
                                                uint64_t steam_id,
                                                uint64_t backend_guid_hash,
                                                uint64_t gameplay_guid_hash,
                                                uint64_t now_ms) {
    if (!t || conn_id < 0) {
        return NULL;
    }
    s2cp_peer_slot_t *slot = s2cp_peer_table_find_by_conn(t, conn_id);
    if (!slot) {
        slot = s2cp_peer_table_find_by_guid(t, backend_guid_hash, gameplay_guid_hash);
    }
    if (!slot && steam_id != 0ULL) {
        for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
            if (t->peers[i].state != (uint8_t)S2CP_PEER_EMPTY &&
                t->peers[i].steam_id == steam_id) {
                slot = &t->peers[i];
                break;
            }
        }
    }
    if (!slot) {
        for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
            if (t->peers[i].state == (uint8_t)S2CP_PEER_EMPTY) {
                slot = &t->peers[i];
                memset(slot, 0, sizeof(*slot));
                break;
            }
        }
    }
    if (!slot) {
        return NULL;
    }
    slot->net_conn_id       = conn_id;
    slot->grace_old_conn_id = -1;
    if (steam_id != 0ULL)           slot->steam_id = steam_id;
    if (backend_guid_hash != 0ULL)  slot->backend_guid_hash = backend_guid_hash;
    if (gameplay_guid_hash != 0ULL) slot->gameplay_guid_hash = gameplay_guid_hash;
    slot->last_rx_ms        = now_ms;
    slot->grace_deadline_ms = 0ULL;
    slot->state             = (uint8_t)S2CP_PEER_ACTIVE;
    return slot;
}

bool s2cp_peer_table_enter_grace(s2cp_peer_table_t *t,
                                 int32_t conn_id,
                                 uint64_t now_ms,
                                 uint64_t grace_ms) {
    if (!t || conn_id < 0 || grace_ms == 0ULL) {
        return false;
    }
    s2cp_peer_slot_t *slot = s2cp_peer_table_find_by_conn(t, conn_id);
    if (!slot) {
        return false;
    }
    slot->state             = (uint8_t)S2CP_PEER_GRACE;
    slot->grace_old_conn_id = conn_id;
    slot->net_conn_id       = -1;
    slot->grace_deadline_ms = now_ms + grace_ms;
    return true;
}

s2cp_peer_slot_t *s2cp_peer_table_rebind(s2cp_peer_table_t *t,
                                         uint64_t backend_guid_hash,
                                         uint64_t gameplay_guid_hash,
                                         uint64_t steam_id,
                                         int32_t new_conn_id,
                                         uint64_t now_ms) {
    if (!t || new_conn_id < 0) {
        return NULL;
    }
    s2cp_peer_slot_t *slot = s2cp_peer_table_find_by_guid(t, backend_guid_hash, gameplay_guid_hash);
    if (!slot && steam_id != 0ULL) {
        for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
            if ((t->peers[i].state == (uint8_t)S2CP_PEER_GRACE ||
                 t->peers[i].state == (uint8_t)S2CP_PEER_RECONNECTING) &&
                t->peers[i].steam_id == steam_id) {
                slot = &t->peers[i];
                break;
            }
        }
    }
    if (!slot) {
        return NULL;
    }
    /* Clear any temporary zero-GUID placeholder slot currently bound to new_conn_id. */
    for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
        s2cp_peer_slot_t *dup = &t->peers[i];
        if (dup == slot || dup->state == (uint8_t)S2CP_PEER_EMPTY) {
            continue;
        }
        if (dup->net_conn_id == new_conn_id &&
            dup->steam_id == 0ULL &&
            dup->backend_guid_hash == 0ULL &&
            dup->gameplay_guid_hash == 0ULL) {
            if (slot->capabilities == 0u && dup->capabilities != 0u) {
                slot->capabilities = dup->capabilities;
            }
            if (slot->session_nonce == 0ULL && dup->session_nonce != 0ULL) {
                slot->session_nonce = dup->session_nonce;
            }
            memset(dup, 0, sizeof(*dup));
            dup->net_conn_id       = -1;
            dup->grace_old_conn_id = -1;
            dup->state             = (uint8_t)S2CP_PEER_EMPTY;
        }
    }

    slot->net_conn_id       = new_conn_id;
    slot->grace_old_conn_id = -1;
    if (steam_id != 0ULL)           slot->steam_id = steam_id;
    if (backend_guid_hash != 0ULL)  slot->backend_guid_hash = backend_guid_hash;
    if (gameplay_guid_hash != 0ULL) slot->gameplay_guid_hash = gameplay_guid_hash;
    slot->last_rx_ms        = now_ms;
    slot->grace_deadline_ms = 0ULL;
    slot->state             = (uint8_t)S2CP_PEER_ACTIVE;
    return slot;
}

size_t s2cp_peer_table_expire_grace(s2cp_peer_table_t *t,
                                    uint64_t now_ms,
                                    int32_t *out_expired_conn_ids,
                                    size_t max_out) {
    if (!t) {
        return 0u;
    }
    size_t expired = 0u;
    for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
        s2cp_peer_slot_t *p = &t->peers[i];
        if (p->state == (uint8_t)S2CP_PEER_GRACE &&
            now_ms >= p->grace_deadline_ms) {
            if (out_expired_conn_ids && expired < max_out) {
                out_expired_conn_ids[expired] = p->grace_old_conn_id;
            }
            memset(p, 0, sizeof(*p));
            p->net_conn_id       = -1;
            p->grace_old_conn_id = -1;
            p->state             = (uint8_t)S2CP_PEER_EMPTY;
            expired++;
        }
    }
    return expired;
}

bool s2cp_peer_table_has_grace_peers(const s2cp_peer_table_t *t) {
    if (!t) {
        return false;
    }
    for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
        if (t->peers[i].state == (uint8_t)S2CP_PEER_GRACE) {
            return true;
        }
    }
    return false;
}

size_t s2cp_peer_table_active_count(const s2cp_peer_table_t *t) {
    if (!t) {
        return 0u;
    }
    size_t cnt = 0u;
    for (size_t i = 0u; i < S2CP_MAX_PEERS; ++i) {
        if (t->peers[i].state == (uint8_t)S2CP_PEER_ACTIVE) {
            cnt++;
        }
    }
    return cnt;
}

/* ---------------- R7: Reconnect FSM & Bookmark ---------------- */

void s2cp_reconnect_fsm_init(s2cp_reconnect_fsm_t *fsm, const s2cp_config_t *cfg) {
    if (!fsm) {
        return;
    }
    memset(fsm, 0, sizeof(*fsm));
    s2cp_config_t def;
    if (!cfg) {
        s2cp_config_set_defaults(&def);
        cfg = &def;
    }
    fsm->state              = S2CP_RECON_IDLE;
    fsm->max_attempts       = cfg->auto_reconnect_attempts;
    fsm->retry_delay_ms     = (uint32_t)s2cp_sec_to_ms(cfg->auto_reconnect_delay_sec);
    if (fsm->retry_delay_ms == 0u) {
        fsm->retry_delay_ms = 2500u;
    }
    fsm->loading_timeout_ms = (uint32_t)s2cp_sec_to_ms(cfg->loading_screen_safety_timeout_sec);
    if (fsm->loading_timeout_ms == 0u) {
        fsm->loading_timeout_ms = 25000u;
    }
}

static void s2cp_copy_str_trunc(char *dst, size_t dst_cap, const char *src) {
    if (!dst || dst_cap == 0u) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0u;
    for (; i + 1u < dst_cap && src[i] != '\0'; ++i) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

void s2cp_reconnect_bookmark_save(s2cp_reconnect_fsm_t *fsm,
                                  bool is_direct_p2p,
                                  uint64_t host_steam_id,
                                  uint64_t steam_lobby_id,
                                  const char *backend_lobby_id,
                                  const char *lobby_password,
                                  const char *direct_endpoint,
                                  uint64_t local_backend_guid_hash,
                                  uint64_t now_ms) {
    if (!fsm) {
        return;
    }
    fsm->bookmark.valid          = true;
    fsm->bookmark.is_direct_p2p  = is_direct_p2p;
    if (host_steam_id != 0ULL)  fsm->bookmark.host_steam_id  = host_steam_id;
    if (steam_lobby_id != 0ULL) fsm->bookmark.steam_lobby_id = steam_lobby_id;
    if (backend_lobby_id && backend_lobby_id[0] != '\0') {
        s2cp_copy_str_trunc(fsm->bookmark.backend_lobby_id,
                            sizeof(fsm->bookmark.backend_lobby_id), backend_lobby_id);
    }
    if (lobby_password) {
        s2cp_copy_str_trunc(fsm->bookmark.lobby_password,
                            sizeof(fsm->bookmark.lobby_password), lobby_password);
    }
    if (direct_endpoint && direct_endpoint[0] != '\0') {
        s2cp_copy_str_trunc(fsm->bookmark.direct_endpoint,
                            sizeof(fsm->bookmark.direct_endpoint), direct_endpoint);
    }
    if (local_backend_guid_hash != 0ULL) {
        fsm->bookmark.local_backend_guid_hash = local_backend_guid_hash;
    }
    fsm->bookmark.saved_ms = now_ms;
    fsm->intentional_leave = false;
}

void s2cp_reconnect_bookmark_clear(s2cp_reconnect_fsm_t *fsm) {
    if (!fsm) {
        return;
    }
    memset(&fsm->bookmark, 0, sizeof(fsm->bookmark));
}

void s2cp_reconnect_on_connect_begin(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms) {
    if (!fsm) {
        return;
    }
    fsm->intentional_leave         = false;
    fsm->mp_connect_pending        = true;
    fsm->clean_teardown_done       = false;
    if (fsm->loading_screen_active && fsm->loading_screen_started_ms == 0ULL) {
        fsm->loading_screen_started_ms = now_ms;
    }
}

void s2cp_reconnect_on_connected(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms) {
    if (!fsm) {
        return;
    }
    (void)now_ms;
    fsm->state                    = S2CP_RECON_CONNECTED;
    fsm->intentional_leave        = false;
    fsm->mp_connect_pending       = false;
    fsm->attempt_count            = 0u;
    fsm->clean_teardown_done      = false;
    fsm->already_in_lobby_retried = false;
    fsm->bookmark.match_started   = true;
}

void s2cp_reconnect_on_intentional_leave(s2cp_reconnect_fsm_t *fsm) {
    if (!fsm) {
        return;
    }
    fsm->intentional_leave        = true;
    fsm->mp_connect_pending       = false;
    fsm->loading_screen_active    = false;
    fsm->state                    = S2CP_RECON_IDLE;
    fsm->attempt_count            = 0u;
    fsm->clean_teardown_done      = false;
    fsm->already_in_lobby_retried = false;
    s2cp_reconnect_bookmark_clear(fsm);
}

s2cp_reconnect_state_t s2cp_reconnect_on_unexpected_disconnect(s2cp_reconnect_fsm_t *fsm,
                                                               uint64_t now_ms) {
    if (!fsm) {
        return S2CP_RECON_IDLE;
    }
    if (fsm->intentional_leave) {
        fsm->state              = S2CP_RECON_IDLE;
        fsm->mp_connect_pending = false;
        return fsm->state;
    }
    if (fsm->state == S2CP_RECON_TRANSIENT_RECOVERY) {
        return fsm->state;
    }
    if (fsm->state != S2CP_RECON_CONNECTED && fsm->state != S2CP_RECON_REJOINING) {
        fsm->mp_connect_pending = false;
        return fsm->state;
    }
    if (fsm->state == S2CP_RECON_REJOINING) {
        if (fsm->max_attempts > 0u && fsm->attempt_count < fsm->max_attempts) {
            fsm->state                    = S2CP_RECON_TRANSIENT_RECOVERY;
            fsm->recovery_started_ms      = now_ms;
            fsm->next_attempt_ms          = now_ms;
            fsm->clean_teardown_done      = false;
            fsm->already_in_lobby_retried = false;
        } else {
            fsm->state              = S2CP_RECON_CLEAN_MENU_REJOIN_READY;
            fsm->mp_connect_pending = false;
        }
        return fsm->state;
    }
    if (fsm->max_attempts > 0u) {
        fsm->state                    = S2CP_RECON_TRANSIENT_RECOVERY;
        fsm->recovery_started_ms      = now_ms;
        fsm->attempt_count            = 0u;
        fsm->next_attempt_ms          = now_ms;
        fsm->clean_teardown_done      = false;
        fsm->already_in_lobby_retried = false;
    } else {
        fsm->state               = S2CP_RECON_CLEAN_MENU_REJOIN_READY;
        fsm->mp_connect_pending  = false;
    }
    return fsm->state;
}

void s2cp_reconnect_step_recovery(s2cp_reconnect_fsm_t *fsm,
                                  uint64_t now_ms,
                                  bool *out_should_retry,
                                  bool *out_exhausted) {
    if (out_should_retry) *out_should_retry = false;
    if (out_exhausted)    *out_exhausted    = false;
    if (!fsm || fsm->state != S2CP_RECON_TRANSIENT_RECOVERY) {
        return;
    }
    if (fsm->intentional_leave) {
        fsm->state = S2CP_RECON_IDLE;
        return;
    }
    uint64_t max_window_ms = (uint64_t)fsm->max_attempts * (uint64_t)fsm->retry_delay_ms + 5000ULL;
    if (now_ms >= fsm->recovery_started_ms &&
        (now_ms - fsm->recovery_started_ms) >= max_window_ms) {
        fsm->state              = S2CP_RECON_CLEAN_MENU_REJOIN_READY;
        fsm->mp_connect_pending = false;
        if (out_exhausted) *out_exhausted = true;
        return;
    }
    if (now_ms >= fsm->next_attempt_ms) {
        if (fsm->attempt_count < fsm->max_attempts) {
            fsm->attempt_count++;
            fsm->next_attempt_ms = now_ms + (uint64_t)fsm->retry_delay_ms;
            if (out_should_retry) *out_should_retry = true;
        } else {
            fsm->state              = S2CP_RECON_CLEAN_MENU_REJOIN_READY;
            fsm->mp_connect_pending = false;
            if (out_exhausted) *out_exhausted = true;
        }
    }
}

bool s2cp_reconnect_begin_manual_rejoin(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms) {
    if (!fsm || !fsm->bookmark.valid) {
        return false;
    }
    fsm->state                    = S2CP_RECON_REJOINING;
    fsm->intentional_leave        = false;
    fsm->mp_connect_pending       = true;
    fsm->clean_teardown_done      = false;
    fsm->already_in_lobby_retried = false;
    if (fsm->loading_screen_active) {
        fsm->loading_screen_started_ms = now_ms;
    }
    return true;
}

bool s2cp_reconnect_on_already_in_lobby(s2cp_reconnect_fsm_t *fsm) {
    if (!fsm || fsm->already_in_lobby_retried) {
        return false;
    }
    fsm->already_in_lobby_retried = true;
    return true;
}

void s2cp_reconnect_on_loading_screen_show(s2cp_reconnect_fsm_t *fsm, uint64_t now_ms) {
    if (!fsm) {
        return;
    }
    fsm->loading_screen_active     = true;
    fsm->loading_screen_started_ms = now_ms;
}

void s2cp_reconnect_on_loading_screen_hide(s2cp_reconnect_fsm_t *fsm) {
    if (!fsm) {
        return;
    }
    fsm->loading_screen_active     = false;
    fsm->loading_screen_started_ms = 0ULL;
}

bool s2cp_reconnect_is_loading_timed_out(const s2cp_reconnect_fsm_t *fsm, uint64_t now_ms) {
    if (!fsm || !fsm->loading_screen_active || fsm->loading_screen_started_ms == 0ULL) {
        return false;
    }
    bool in_mp_transition = (fsm->state == S2CP_RECON_TRANSIENT_RECOVERY) ||
                            (fsm->state == S2CP_RECON_REJOINING) ||
                            fsm->mp_connect_pending;
    if (!in_mp_transition) {
        return false;
    }
    if (now_ms <= fsm->loading_screen_started_ms) {
        return false;
    }
    return (now_ms - fsm->loading_screen_started_ms) >= (uint64_t)fsm->loading_timeout_ms;
}

/* ---------------- R1: Bounded Event Replay Backoff ---------------- */

void s2cp_replay_backoff_reset(s2cp_replay_backoff_t *rb) {
    if (!rb) {
        return;
    }
    memset(rb, 0, sizeof(*rb));
}

bool s2cp_replay_backoff_allow(s2cp_replay_backoff_t *rb,
                               uint32_t req_seq,
                               uint32_t target_seq,
                               uint64_t now_ms,
                               uint32_t *out_delay_ms) {
    if (out_delay_ms) {
        *out_delay_ms = 0u;
    }
    if (!rb) {
        return false;
    }
    if (req_seq >= target_seq) {
        s2cp_replay_backoff_reset(rb);
        return false;
    }
    if (rb->last_req_seq != req_seq || rb->last_target_seq != target_seq) {
        rb->last_req_seq    = req_seq;
        rb->last_target_seq = target_seq;
        rb->burst_count     = 0u;
        rb->next_allowed_ms = now_ms;
    }
    if (rb->burst_count >= S2CP_EVENT_REPLAY_MAX_BURSTS) {
        return false;
    }
    if (now_ms < rb->next_allowed_ms) {
        return false;
    }
    rb->burst_count++;
    uint32_t shift = rb->burst_count - 1u;
    if (shift > 2u) {
        shift = 2u;
    }
    uint32_t delay_ms = 5000u << shift; /* 5000ms -> 10000ms -> 20000ms */
    rb->next_allowed_ms = now_ms + (uint64_t)delay_ms;
    if (out_delay_ms) {
        *out_delay_ms = delay_ms;
    }
    return true;
}
