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
    q->next_order = 1u;
}

static bool s2cp_defer_is_expired(const s2cp_defer_entry_t *e,
                                  uint32_t current_tick,
                                  uint32_t ttl_ticks) {
    if (ttl_ticks == 0u) {
        return false;
    }
    return (uint32_t)(current_tick - e->enqueued_tick) >= ttl_ticks;
}

size_t s2cp_defer_expire_stale(s2cp_defer_queue_t *q,
                               uint32_t current_tick,
                               s2cp_defer_expire_cb on_expire,
                               void *user_ctx) {
    if (!q) {
        return 0u;
    }
    size_t expired = 0u;
    for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
        s2cp_defer_entry_t *e = &q->entries[i];
        if (e->active && s2cp_defer_is_expired(e, current_tick, q->ttl_ticks)) {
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

s2cp_defer_enqueue_status_t s2cp_defer_enqueue(s2cp_defer_queue_t *q,
                                               s2cp_defer_kind_t kind,
                                               uint64_t entity_or_shop_id,
                                               uint32_t seq,
                                               uint32_t current_tick,
                                               uint64_t opaque_handle,
                                               uint32_t aux_data,
                                               s2cp_defer_expire_cb on_evict,
                                               void *user_ctx) {
    if (!q || kind < S2CP_DEFER_PICKUP_DEFAULT || kind > S2CP_DEFER_SHOP_INIT) {
        return S2CP_DEFER_ERR_INVALID;
    }

    /* 1. Update in place if matching (kind, entity_or_shop_id, seq) already queued. */
    size_t free_idx = S2CP_DEFER_MAX;
    for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
        s2cp_defer_entry_t *e = &q->entries[i];
        if (e->active) {
            if (e->kind == (uint8_t)kind &&
                e->entity_or_shop_id == entity_or_shop_id &&
                e->seq == seq) {
                if (on_evict) {
                    on_evict(e, user_ctx);
                }
                e->opaque_handle = opaque_handle;
                e->aux_data      = aux_data;
                e->enqueued_tick = current_tick;
                q->stats.dedup_updated_total++;
                return S2CP_DEFER_UPDATED_EXISTING;
            }
        } else if (free_idx == S2CP_DEFER_MAX) {
            free_idx = i;
        }
    }

    /* 2. If full, first expire stale entries to reclaim space cleanly. */
    if (free_idx == S2CP_DEFER_MAX) {
        (void)s2cp_defer_expire_stale(q, current_tick, on_evict, user_ctx);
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

size_t s2cp_defer_drain_ready(s2cp_defer_queue_t *q,
                              uint32_t current_tick,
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

    /* First expire any stale items. */
    (void)s2cp_defer_expire_stale(q, current_tick, on_expire, user_ctx);

    /* Collect active indices and sort by insert_order (FIFO replay). */
    size_t indices[S2CP_DEFER_MAX];
    size_t count = 0u;
    for (size_t i = 0u; i < S2CP_DEFER_MAX; ++i) {
        if (q->entries[i].active) {
            indices[count++] = i;
        }
    }

    for (size_t i = 1u; i < count; ++i) {
        size_t key_idx = indices[i];
        uint64_t key_order = q->entries[key_idx].insert_order;
        size_t j = i;
        while (j > 0u && q->entries[indices[j - 1u]].insert_order > key_order) {
            indices[j] = indices[j - 1u];
            --j;
        }
        indices[j] = key_idx;
    }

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
    if (tick_diff <= max_tick_skew) {
        return S2CP_SYNC_TICK_SKEW;
    }
    return S2CP_SYNC_MISMATCH_RECONCILE;
}
