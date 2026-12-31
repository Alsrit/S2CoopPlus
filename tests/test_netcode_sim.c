#include "config.h"
#include "event_director.h"
#include "netcode_policy.h"
#include "protocol.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static void test_config_ini(void) {
    s2cp_config_t cfg;
    s2cp_config_set_defaults(&cfg);
    CHECK(cfg.enable_netcode_fixes == true, "default EnableNetcodeFixes");
    CHECK(fabsf(cfg.no_message_timeout_sec - 15.0f) < 1e-5f, "default NoMessageTimeoutSeconds");
    CHECK(cfg.max_connect_retries == 10u, "default MaxConnectRetries");
    CHECK(cfg.keepalive_transient_threshold == 3u, "default KeepaliveTransientThreshold");
    CHECK(cfg.lock_minimap_north == true, "default LockMinimapNorth");
    CHECK(cfg.enable_event_director == true, "default EnableEventDirector");
    CHECK(cfg.unlock_all_modifiers_in_lobby == true, "default UnlockAllModifiersInLobby");
    CHECK(fabsf(cfg.chaos_scale - 1.0f) < 1e-5f, "default ChaosScale");
    CHECK(cfg.log_level == 1, "default LogLevel");

    const char *sample_ini =
        "\xEF\xBB\xBF"
        "; S2CoopPlus configuration\r\n"
        "[Netcode]\r\n"
        "enablenetcodefixes = true\r\n"
        "NoMessageTimeoutSeconds = 18.5 # custom stall timeout\r\n"
        "MaxConnectRetries = 12\r\n"
        "KeepaliveTransientThreshold = 4\r\n"
        "LockMinimapNorth = yes\r\n"
        "[Gameplay]\r\n"
        "EnableEventDirector = 1\r\n"
        "UnlockAllModifiersInLobby = off\r\n"
        "ChaosScale = 2.0\r\n"
        "LogLevel = 2\r\n";

    CHECK(s2cp_config_parse_string(&cfg, sample_ini, strlen(sample_ini)), "parse INI string");
    CHECK(cfg.enable_netcode_fixes == true, "parsed EnableNetcodeFixes");
    CHECK(fabsf(cfg.no_message_timeout_sec - 18.5f) < 1e-5f, "parsed NoMessageTimeoutSeconds");
    CHECK(cfg.max_connect_retries == 12u, "parsed MaxConnectRetries");
    CHECK(cfg.keepalive_transient_threshold == 4u, "parsed KeepaliveTransientThreshold");
    CHECK(cfg.lock_minimap_north == true, "parsed LockMinimapNorth");
    CHECK(cfg.unlock_all_modifiers_in_lobby == false, "parsed UnlockAllModifiersInLobby");
    CHECK(fabsf(cfg.chaos_scale - 2.0f) < 1e-5f, "parsed ChaosScale");
    CHECK(cfg.log_level == 2, "parsed LogLevel");

    const char *bad_ini =
        "NoMessageTimeoutSeconds = not_a_number\n"
        "ChaosScale = 999.0\n"
        "MaxConnectRetries = 0\n";
    CHECK(s2cp_config_parse_string(&cfg, bad_ini, strlen(bad_ini)), "parse bad INI safely");
    CHECK(fabsf(cfg.no_message_timeout_sec - 15.0f) < 1e-5f, "invalid float keeps safe default");
    CHECK(fabsf(cfg.chaos_scale - 4.0f) < 1e-5f, "chaos_scale clamped to 4.0");
    CHECK(cfg.max_connect_retries == 1u, "max_connect_retries clamped to >= 1");
}

static void test_protocol_wire_and_handshake(void) {
    uint8_t buf[S2CP_MAX_FRAME_SIZE];
    size_t out_len = 0u;

    /* 1. Handshake encode/decode + cross-platform Linux Proton <-> Windows Steam */
    s2cp_frame_t hs_win;
    memset(&hs_win, 0, sizeof(hs_win));
    hs_win.msg_type = S2CP_MSG_HANDSHAKE;
    hs_win.flags    = 0x01u;
    hs_win.body.handshake.proto_ver     = S2CP_PROTOCOL_VERSION;
    hs_win.body.handshake.platform      = S2CP_PLATFORM_WINDOWS;
    hs_win.body.handshake.mod_hash      = 0xA1B2C3D4u;
    hs_win.body.handshake.depot_hash    = 0x11223344u;
    hs_win.body.handshake.game_build    = 23399302u;
    hs_win.body.handshake.session_nonce = 0xCAFEBABE12345678ULL;

    CHECK(s2cp_encode_frame(&hs_win, buf, sizeof(buf), &out_len) == S2CP_OK, "encode handshake");
    CHECK(out_len == S2CP_HEADER_SIZE + 24u + S2CP_TRAILER_SIZE, "handshake exact wire length");
    CHECK(buf[0] == (uint8_t)S2CP_WIRE_TAG, "wire tag 0xF9");
    CHECK(buf[1] == 'S' && buf[2] == '2' && buf[3] == 'C' && buf[4] == 'P', "magic S2CP LE");
    CHECK(s2cp_is_control_frame(buf, out_len), "is_control_frame true");

    s2cp_frame_t decoded;
    CHECK(s2cp_decode_frame(buf, out_len, &decoded) == S2CP_OK, "decode handshake");
    CHECK(decoded.msg_type == S2CP_MSG_HANDSHAKE, "decoded type");
    CHECK(decoded.body.handshake.platform == S2CP_PLATFORM_WINDOWS, "decoded platform");
    CHECK(decoded.body.handshake.mod_hash == 0xA1B2C3D4u, "decoded mod_hash");
    CHECK(decoded.body.handshake.depot_hash == 0x11223344u, "decoded depot_hash");
    CHECK(decoded.body.handshake.session_nonce == 0xCAFEBABE12345678ULL, "decoded nonce");

    /* Linux Proton peer with identical mod/depot hashes */
    s2cp_handshake_t hs_linux = hs_win.body.handshake;
    hs_linux.platform      = S2CP_PLATFORM_LINUX_PROTON;
    hs_linux.session_nonce = 0x9988776655443322ULL;
    CHECK(s2cp_validate_handshake(&hs_linux, &decoded.body.handshake) == S2CP_COMPAT_OK,
          "Linux Proton <-> Windows Steam handshake compatible");

    /* Mismatch checks */
    s2cp_handshake_t bad_hs = hs_win.body.handshake;
    bad_hs.depot_hash ^= 1u;
    CHECK(s2cp_validate_handshake(&hs_linux, &bad_hs) == S2CP_COMPAT_DEPOT_HASH_MISMATCH,
          "detect depot_hash mismatch");
    bad_hs = hs_win.body.handshake;
    bad_hs.mod_hash ^= 1u;
    CHECK(s2cp_validate_handshake(&hs_linux, &bad_hs) == S2CP_COMPAT_MOD_HASH_MISMATCH,
          "detect mod_hash mismatch");
    bad_hs = hs_win.body.handshake;
    bad_hs.proto_ver = 99u;
    CHECK(s2cp_validate_handshake(&hs_linux, &bad_hs) == S2CP_COMPAT_PROTO_MISMATCH,
          "detect proto_ver mismatch");

    /* 2. Heartbeat, EventTrigger, StateChecksum roundtrips */
    s2cp_frame_t hb;
    memset(&hb, 0, sizeof(hb));
    hb.msg_type = S2CP_MSG_HEARTBEAT;
    hb.body.heartbeat.seq = 42u;
    hb.body.heartbeat.timestamp_ms = 123456789ULL;
    hb.body.heartbeat.rtt_ms = 38u;
    CHECK(s2cp_encode_frame(&hb, buf, sizeof(buf), &out_len) == S2CP_OK, "encode heartbeat");
    CHECK(s2cp_decode_frame(buf, out_len, &decoded) == S2CP_OK, "decode heartbeat");
    CHECK(decoded.body.heartbeat.seq == 42u && decoded.body.heartbeat.rtt_ms == 38u,
          "heartbeat fields match");

    s2cp_frame_t cs;
    memset(&cs, 0, sizeof(cs));
    cs.msg_type = S2CP_MSG_STATE_CHECKSUM;
    cs.body.state_checksum.tick = 1800u;
    cs.body.state_checksum.level_seed = 0x777001u;
    cs.body.state_checksum.player_count = 2u;
    cs.body.state_checksum.last_event_seq = 5u;
    cs.body.state_checksum.state_hash64 =
        s2cp_compute_state_checksum(1800u, 0x777001u, 2u, 5u, 0xDEADBEEFULL);
    CHECK(s2cp_encode_frame(&cs, buf, sizeof(buf), &out_len) == S2CP_OK, "encode checksum");
    CHECK(s2cp_decode_frame(buf, out_len, &decoded) == S2CP_OK, "decode checksum");
    CHECK(decoded.body.state_checksum.state_hash64 == cs.body.state_checksum.state_hash64,
          "checksum payload exact");

    /* 3. Bounds & corruption checks */
    uint8_t corrupt[S2CP_MAX_FRAME_SIZE];
    memcpy(corrupt, buf, out_len);
    corrupt[out_len - 1u] ^= 0xFFu;
    CHECK(s2cp_decode_frame(corrupt, out_len, &decoded) == S2CP_ERR_CHECKSUM_MISMATCH,
          "reject corrupted trailer");
    CHECK(s2cp_decode_frame(buf, out_len - 1u, &decoded) == S2CP_ERR_TRUNCATED,
          "reject truncated frame");
    corrupt[0] = 0x01u;
    CHECK(s2cp_decode_frame(corrupt, out_len, &decoded) == S2CP_ERR_BAD_TAG,
          "reject non-0xF9 stock frame");
    CHECK(!s2cp_is_control_frame(corrupt, out_len), "stock frame not treated as S2CP");
    CHECK(s2cp_encode_frame(&cs, buf, 8u, &out_len) == S2CP_ERR_BUFFER_TOO_SMALL,
          "reject undersized encode buffer");
}

static void test_p2p_stall_and_retry_policy(void) {
    s2cp_config_t cfg;
    s2cp_config_set_defaults(&cfg);

    s2cp_p2p_policy_t pol;
    s2cp_p2p_policy_init(&pol, &cfg, 1000ULL, 0x12345ULL);

    /* N1: Survives 3s..14.9s stall without disconnecting (stock 3.0s would have dropped!) */
    CHECK(!s2cp_p2p_policy_is_stalled(&pol, 4000ULL), "survive 3.0s stall");
    CHECK(!s2cp_p2p_policy_is_stalled(&pol, 12000ULL), "survive 11.0s stall");
    CHECK(!s2cp_p2p_policy_is_stalled(&pol, 15999ULL), "survive 14.999s stall");
    CHECK(s2cp_p2p_policy_is_stalled(&pol, 16000ULL), "stall triggers at 15.0s");

    /* Packet arrival at 14.0s resets stall timer */
    s2cp_p2p_policy_on_packet_received(&pol, 15000ULL);
    CHECK(!s2cp_p2p_policy_is_stalled(&pol, 20000ULL), "packet arrival clears stall");

    /* Heartbeat schedule every 1.5s */
    CHECK(!s2cp_p2p_policy_should_send_heartbeat(&pol, 2400ULL), "heartbeat not due before 1.5s");
    CHECK(s2cp_p2p_policy_should_send_heartbeat(&pol, 2500ULL), "heartbeat due at 1.5s");
    CHECK(!s2cp_p2p_policy_should_send_heartbeat(&pol, 3900ULL), "heartbeat debounced until +1.5s");
    CHECK(s2cp_p2p_policy_should_send_heartbeat(&pol, 4000ULL), "second heartbeat due at +1.5s");

    /* N3: 10 connect retries with exponential + jittered backoff & verification grace */
    s2cp_p2p_policy_begin_connect(&pol, 10000ULL);
    CHECK(s2cp_p2p_policy_should_suppress_cannot_verify(&pol, 15000ULL),
          "suppress premature CannotVerify during active connect/grace");

    uint32_t prev_base = 0u;
    for (uint32_t i = 0u; i < 10u; ++i) {
        uint32_t backoff = 0u;
        CHECK(s2cp_p2p_policy_should_retry_connect(&pol, 10000ULL + i * 1000ULL, &backoff),
              "retry allowed up to 10 attempts");
        CHECK(backoff >= 500u && backoff <= 8250u, "backoff within [500, 8250]ms");
        if (i < 5u) {
            uint32_t expected_min = 500u << i;
            CHECK(backoff >= expected_min && backoff <= expected_min + 250u,
                  "exponential backoff + deterministic jitter");
        }
        prev_base = backoff;
    }
    (void)prev_base;

    uint32_t exhausted_backoff = 0u;
    CHECK(!s2cp_p2p_policy_should_retry_connect(&pol, 25000ULL, &exhausted_backoff),
          "11th retry rejected after max_connect_retries=10");
    CHECK(!s2cp_p2p_policy_should_suppress_cannot_verify(&pol, 31000ULL),
          "CannotVerify allowed once retries exhausted and 20s grace elapsed");
}

static void test_keepalive_transient_filter(void) {
    s2cp_keepalive_filter_t f;
    s2cp_keepalive_filter_init(&f, 3u, 30000u);

    uint32_t backoff = 0u;
    /* Blip 1 & 2 suppressed within 30s */
    CHECK(s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_NETWORK_ERROR, 1000ULL, &backoff),
          "1st NetworkError blip suppressed");
    CHECK(backoff == 1000u, "1st blip backoff 1000ms");

    CHECK(s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_NETWORK_ERROR, 5000ULL, &backoff),
          "2nd NetworkError blip suppressed");
    CHECK(backoff == 2000u, "2nd blip backoff 2000ms");

    /* Blip 3 inside 30s escalates */
    CHECK(!s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_NETWORK_ERROR, 10000ULL, &backoff),
          "3rd NetworkError blip within 30s escalates");

    /* Keepalive OK resets streak, and sliding 30s window prunes old blips */
    s2cp_keepalive_filter_on_keepalive_ok(&f);
    CHECK(s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_NETWORK_ERROR, 11000ULL, &backoff),
          "post-OK blip #1 suppressed");
    CHECK(s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_NETWORK_ERROR, 20000ULL, &backoff),
          "post-OK blip #2 suppressed");
    /* At t=42000, blip at t=11000 is >30s old, so window only has {20000, 42000} -> 2 blips -> suppressed! */
    CHECK(s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_NETWORK_ERROR, 42000ULL, &backoff),
          "sliding 30s window expires old blip");

    /* Genuine non-network disconnects pass immediately */
    s2cp_keepalive_filter_on_keepalive_ok(&f);
    CHECK(!s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_KICKED, 43000ULL, &backoff),
          "KICKED passes immediately");
    CHECK(!s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_VERSION_MISMATCH, 43100ULL, &backoff),
          "VERSION_MISMATCH passes immediately");
    CHECK(!s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_USER_LEFT, 43200ULL, &backoff),
          "USER_LEFT passes immediately");
    CHECK(!s2cp_keepalive_filter_should_suppress(&f, S2CP_DISCONNECT_AUTH_FAILED, 43300ULL, &backoff),
          "AUTH_FAILED passes immediately");
}

typedef struct sim_world_state {
    bool     entity_10_spawned;
    bool     shop_99_spawned;
    uint32_t drained_order[32];
    size_t   drained_count;
    size_t   expired_count;
    uint32_t last_evicted_aux;
    uint64_t last_evicted_handle;
} sim_world_state_t;

static bool sim_ready_cb(const s2cp_defer_entry_t *entry, void *ctx) {
    sim_world_state_t *w = (sim_world_state_t *)ctx;
    if (entry->kind == S2CP_DEFER_SHOP_INIT && entry->entity_or_shop_id == 99u) {
        if (!w->shop_99_spawned) {
            return false;
        }
    } else if (entry->entity_or_shop_id == 10u) {
        if (!w->entity_10_spawned) {
            return false;
        }
    }
    if (w->drained_count < 32u) {
        w->drained_order[w->drained_count++] = entry->seq;
    }
    return true;
}

static void sim_expire_cb(const s2cp_defer_entry_t *entry, void *ctx) {
    sim_world_state_t *w = (sim_world_state_t *)ctx;
    w->expired_count++;
    w->last_evicted_aux = entry->aux_data;
    w->last_evicted_handle = entry->opaque_handle;
}

static bool always_ready_cb(const s2cp_defer_entry_t *entry, void *ctx) {
    (void)entry;
    (void)ctx;
    return true;
}

static void test_deferred_queue_out_of_order_and_overflow(void) {
    s2cp_defer_queue_t q;
    s2cp_defer_queue_init(&q, S2CP_DEFER_TTL_TICKS);

    sim_world_state_t world;
    memset(&world, 0, sizeof(world));

    /* Out-of-order packets arrive before entity 10 and shop 99 exist */
    CHECK(s2cp_defer_enqueue(&q, S2CP_DEFER_PICKUP_DEFAULT, 10u, 101u, 10u, 0x1001ULL, 1u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "enqueue pickup default");
    CHECK(s2cp_defer_enqueue(&q, S2CP_DEFER_PICKUP_WEAPON, 10u, 102u, 11u, 0x1002ULL, 2u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "enqueue pickup weapon");
    CHECK(s2cp_defer_enqueue(&q, S2CP_DEFER_ACTION_TRIGGER, 10u, 103u, 12u, 0x1003ULL, 3u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "enqueue action trigger");
    CHECK(s2cp_defer_enqueue(&q, S2CP_DEFER_SHOP_INIT, 99u, 104u, 13u, 0x1004ULL, 4u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "enqueue shop init");

    /* Duplicate key updates in place without growing active_count, and invokes on_evict for displaced payload */
    CHECK(s2cp_defer_enqueue(&q, S2CP_DEFER_SHOP_INIT, 99u, 104u, 14u, 0x1005ULL, 5u, sim_expire_cb, &world) == S2CP_DEFER_UPDATED_EXISTING,
          "dedup update existing");
    CHECK(q.stats.active_count == 4u, "active_count stays 4 after dedup");
    CHECK(world.expired_count == 1u && world.last_evicted_aux == 4u && world.last_evicted_handle == 0x1004ULL,
          "duplicate-key overwrite invokes on_evict for displaced aux_data/handle");
    world.expired_count = 0u;

    /* Nothing drains before entities exist */
    CHECK(s2cp_defer_drain_ready(&q, 20u, sim_ready_cb, sim_expire_cb, &world, 0u) == 0u,
          "0 drained while targets missing");

    /* Entity 10 spawns at tick 25 -> first 3 drain in FIFO order; shop 99 stays queued */
    world.entity_10_spawned = true;
    CHECK(s2cp_defer_drain_ready(&q, 25u, sim_ready_cb, sim_expire_cb, &world, 0u) == 3u,
          "3 entity_10 items drained");
    CHECK(q.stats.active_count == 1u, "shop_99 still deferred");
    CHECK(world.drained_order[0] == 101u && world.drained_order[1] == 102u && world.drained_order[2] == 103u,
          "FIFO replay order preserved");

    /* Shop 99 never spawns -> expires cleanly at tick 14 + 120 = 134 */
    CHECK(s2cp_defer_drain_ready(&q, 133u, sim_ready_cb, sim_expire_cb, &world, 0u) == 0u,
          "not expired at 119 ticks");
    CHECK(s2cp_defer_drain_ready(&q, 134u, sim_ready_cb, sim_expire_cb, &world, 0u) == 0u,
          "expired at 120 ticks");
    CHECK(world.expired_count == 1u && q.stats.active_count == 0u && q.stats.expired_total == 1u,
          "TTL expiration clean");

    /* Overflow stress test: enqueue 300 entries into 256-slot queue */
    s2cp_defer_queue_init(&q, S2CP_DEFER_TTL_TICKS);
    size_t evicted_cb_calls = 0u;
    sim_world_state_t ov_ctx;
    memset(&ov_ctx, 0, sizeof(ov_ctx));

    for (uint32_t i = 0u; i < 300u; ++i) {
        s2cp_defer_enqueue_status_t st = s2cp_defer_enqueue(
            &q, S2CP_DEFER_ACTION_TRIGGER, 5000u + i, i, 1000u + (i / 10u),
            (uint64_t)i, i, sim_expire_cb, &ov_ctx);
        if (i < S2CP_DEFER_MAX) {
            CHECK(st == S2CP_DEFER_ENQUEUED, "first 256 enqueue normally");
        } else {
            CHECK(st == S2CP_DEFER_EVICTED_OLDEST, "entries >256 evict oldest cleanly");
            evicted_cb_calls++;
        }
    }
    CHECK(q.stats.active_count == S2CP_DEFER_MAX, "queue bounded at 256");
    CHECK(q.stats.evicted_oldest_total == 44u, "44 oldest evicted");
    CHECK(ov_ctx.expired_count == 44u && evicted_cb_calls == 44u, "evict callback invoked 44 times");

    /* Drain all remaining 256 items cleanly */
    size_t drained_all = s2cp_defer_drain_ready(&q, 1050u, always_ready_cb, NULL, NULL, 0u);
    CHECK(drained_all == S2CP_DEFER_MAX && q.stats.active_count == 0u,
          "remaining 256 items drained cleanly");

    /* Tick wraparound regression test: enqueue at 0xFFFFFFF0u (16 before wrap), TTL = 120 */
    s2cp_defer_queue_init(&q, S2CP_DEFER_TTL_TICKS);
    sim_world_state_t wrap_ctx;
    memset(&wrap_ctx, 0, sizeof(wrap_ctx));
    CHECK(s2cp_defer_enqueue(&q, S2CP_DEFER_PICKUP_DEFAULT, 777u, 1u, 0xFFFFFFF0u, 0x777ULL, 77u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "enqueue near uint32_t max tick");
    CHECK(s2cp_defer_expire_stale(&q, 0xFFFFFFFFu, sim_expire_cb, &wrap_ctx) == 0u,
          "not expired at 0xFFFFFFFFu (15 ticks elapsed)");
    CHECK(s2cp_defer_expire_stale(&q, 103u, sim_expire_cb, &wrap_ctx) == 0u,
          "not expired after wrap at tick 103 (119 ticks elapsed)");
    CHECK(s2cp_defer_expire_stale(&q, 200u, sim_expire_cb, &wrap_ctx) == 1u,
          "expired cleanly after uint32_t tick wrap at tick 200");
    CHECK(wrap_ctx.expired_count == 1u && q.stats.active_count == 0u && q.stats.expired_total == 1u,
          "wrapped tick expiration updated stats and invoked callback");
}

static void test_minimap_and_desync_checksum(void) {
    /* N5 Minimap North Lock */
    CHECK(fabsf(s2cp_normalize_minimap_rotation(137.5f, true, true)) < 1e-6f,
          "multiplayer north lock forces 0 deg");
    CHECK(fabsf(s2cp_normalize_minimap_rotation(NAN, true, true)) < 1e-6f,
          "NaN rotation clamped safely to 0");
    CHECK(fabsf(s2cp_normalize_minimap_rotation(-45.0f, false, true) - 315.0f) < 1e-4f,
          "unlocked rotation normalized to [0, 360)");
    CHECK(fabsf(s2cp_normalize_minimap_rotation(90.0f, true, false) - 90.0f) < 1e-4f,
          "singleplayer preserves rotation");

    /* N6 Desync Detection */
    s2cp_state_checksum_t host = {
        .tick = 3600u,
        .level_seed = 0xCAFE1234u,
        .player_count = 2u,
        .flags = 0u,
        .last_event_seq = 4u,
        .state_hash64 = s2cp_compute_state_checksum(3600u, 0xCAFE1234u, 2u, 4u, 0x9988776655ULL)
    };
    s2cp_state_checksum_t client = host;

    CHECK(s2cp_check_state_checksum(&host, &client, 6u) == S2CP_SYNC_OK,
          "identical Linux<->Windows checksum passes");

    client.tick = 3603u;
    CHECK(s2cp_check_state_checksum(&host, &client, 6u) == S2CP_SYNC_TICK_SKEW,
          "small tick skew flagged gently");

    client.tick = 3600u;
    client.last_event_seq = 3u;
    CHECK(s2cp_check_state_checksum(&host, &client, 6u) == S2CP_SYNC_MISMATCH_RECONCILE,
          "event_seq mismatch triggers reconciliation");

    client.last_event_seq = 4u;
    client.state_hash64 ^= 1ULL;
    CHECK(s2cp_check_state_checksum(&host, &client, 6u) == S2CP_SYNC_MISMATCH_RECONCILE,
          "hash mismatch triggers reconciliation");
}

static void write_test_file(const char *path, const char *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    CHECK(fp != NULL, "create temp test file");
    if (!fp) return;
    CHECK(fwrite(data, 1u, len, fp) == len, "write temp test file");
    fclose(fp);
}

static void test_dynamic_depot_tree_hash_and_wire_size(void) {
    /* Verify S2CP_MSG_EVENT_TRIGGER wire payload stays strictly 28 bytes (frame = 44 bytes). */
    s2cp_frame_t evf;
    memset(&evf, 0, sizeof(evf));
    evf.msg_type = S2CP_MSG_EVENT_TRIGGER;
    evf.body.event_trigger.event_seq = 7u;
    evf.body.event_trigger.event_id = 21u;
    evf.body.event_trigger.intensity_bps = 10000u;
    evf.body.event_trigger.tick = 1234u;
    evf.body.event_trigger.target_entity_id = 99u;
    evf.body.event_trigger.param = 42u;
    evf.body.event_trigger.rng_seed = 0x1122334455667788ULL;
    uint8_t wire[S2CP_MAX_FRAME_SIZE];
    size_t wire_len = 0u;
    CHECK(s2cp_encode_frame(&evf, wire, sizeof(wire), &wire_len) == S2CP_OK,
          "encode 21st event trigger on unchanged 0xF9 wire");
    CHECK(wire_len == S2CP_HEADER_SIZE + 28u + S2CP_TRAILER_SIZE,
          "S2CP_MSG_EVENT_TRIGGER payload remains strictly 28 bytes");

    /* Hash real Depot 777001_1001 tree deterministically */
    uint32_t h1 = 0u, h2 = 0u;
    size_t cnt1 = 0u, cnt2 = 0u;
    CHECK(s2cp_compute_depot_tree_hash("depot/777001_1001", &h1, &cnt1),
          "compute dynamic depot hash for depot/777001_1001");
    CHECK(s2cp_compute_depot_tree_hash("depot/777001_1001", &h2, &cnt2),
          "second dynamic depot hash call succeeds");
    CHECK(h1 != 0u && h1 == h2 && cnt1 == cnt2 && cnt1 >= 100u,
          "dynamic depot hash is deterministic across calls");

    uint32_t missing_h = 0u;
    CHECK(!s2cp_compute_depot_tree_hash("depot/nonexistent_777001", &missing_h, NULL),
          "missing depot directory returns false");

    /* CRLF vs LF parity across 4096-byte chunk boundary + mismatch detection */
    char dir_lf[128], dir_crlf[128], sub_lf[160], sub_crlf[160];
    char p_lf_1[200], p_lf_2[200], p_crlf_1[200], p_crlf_2[200], p_crlf_3[200];
    unsigned long pid = (unsigned long)getpid();
    snprintf(dir_lf, sizeof(dir_lf), "/tmp/s2cp_hash_lf_%lu", pid);
    snprintf(dir_crlf, sizeof(dir_crlf), "/tmp/s2cp_hash_crlf_%lu", pid);
    snprintf(sub_lf, sizeof(sub_lf), "%s/Sub", dir_lf);
    snprintf(sub_crlf, sizeof(sub_crlf), "%s/Sub", dir_crlf);
    snprintf(p_lf_1, sizeof(p_lf_1), "%s/events.json", dir_lf);
    snprintf(p_lf_2, sizeof(p_lf_2), "%s/a.json", sub_lf);
    snprintf(p_crlf_1, sizeof(p_crlf_1), "%s/events.json", dir_crlf);
    snprintf(p_crlf_2, sizeof(p_crlf_2), "%s/a.json", sub_crlf);
    snprintf(p_crlf_3, sizeof(p_crlf_3), "%s/extra.json", sub_crlf);

    (void)mkdir(dir_lf, 0700);
    (void)mkdir(sub_lf, 0700);
    (void)mkdir(dir_crlf, 0700);
    (void)mkdir(sub_crlf, 0700);

    /* Place a CRLF straddling the 4096-byte read buffer boundary */
    char buf_lf[4120];
    char buf_crlf[4121];
    memset(buf_lf, 'A', 4095u);
    buf_lf[4095] = '\n';
    memcpy(buf_lf + 4096, "line2\nline3\n", 12u);

    memset(buf_crlf, 'A', 4095u);
    buf_crlf[4095] = '\r'; /* byte 4095 of first 4096-byte chunk */
    buf_crlf[4096] = '\n'; /* byte 0 of second 4096-byte chunk */
    memcpy(buf_crlf + 4097, "line2\r\nline3\r\n", 14u);

    write_test_file(p_lf_1, buf_lf, 4108u);
    write_test_file(p_lf_2, "{\"id\":1}\n", 9u);
    write_test_file(p_crlf_1, buf_crlf, 4111u);
    write_test_file(p_crlf_2, "{\"id\":1}\r\n", 10u);

    uint32_t h_lf = 0u, h_crlf = 0u, h_mod = 0u, h_extra = 0u;
    size_t c_lf = 0u, c_crlf = 0u;
    CHECK(s2cp_compute_depot_tree_hash(dir_lf, &h_lf, &c_lf), "hash LF tree");
    CHECK(s2cp_compute_depot_tree_hash(dir_crlf, &h_crlf, &c_crlf), "hash CRLF tree");
    CHECK(c_lf == 2u && c_crlf == 2u && h_lf == h_crlf,
          "Linux LF and Windows CRLF trees produce bit-identical g_depot_hash");

    /* Handshake accepts identical LF/CRLF depot hashes */
    s2cp_handshake_t hs_lin = { S2CP_PROTOCOL_VERSION, S2CP_PLATFORM_LINUX_PROTON, 0u, 0x53324350u, h_lf, 23399302u, 1ULL };
    s2cp_handshake_t hs_win = { S2CP_PROTOCOL_VERSION, S2CP_PLATFORM_WINDOWS,      0u, 0x53324350u, h_crlf, 23399302u, 2ULL };
    CHECK(s2cp_validate_handshake(&hs_lin, &hs_win) == S2CP_COMPAT_OK,
          "Linux LF <-> Windows CRLF handshake passes with dynamic g_depot_hash");

    /* Mutating 1 byte changes hash and fails handshake */
    write_test_file(p_crlf_2, "{\"id\":2}\r\n", 10u);
    CHECK(s2cp_compute_depot_tree_hash(dir_crlf, &h_mod, NULL), "hash modified tree");
    CHECK(h_mod != h_lf, "1-byte depot edit changes dynamic g_depot_hash");
    hs_win.depot_hash = h_mod;
    CHECK(s2cp_validate_handshake(&hs_lin, &hs_win) == S2CP_COMPAT_DEPOT_HASH_MISMATCH,
          "handshake rejects mismatched dynamic g_depot_hash");

    /* Restoring file and adding an extra file also changes hash */
    write_test_file(p_crlf_2, "{\"id\":1}\r\n", 10u);
    write_test_file(p_crlf_3, "{}\n", 3u);
    CHECK(s2cp_compute_depot_tree_hash(dir_crlf, &h_extra, NULL), "hash tree with extra file");
    CHECK(h_extra != h_lf, "added depot file changes dynamic g_depot_hash");

    unlink(p_lf_1);
    unlink(p_lf_2);
    unlink(p_crlf_1);
    unlink(p_crlf_2);
    unlink(p_crlf_3);
    rmdir(sub_lf);
    rmdir(dir_lf);
    rmdir(sub_crlf);
    rmdir(dir_crlf);
}

int main(void) {
    test_config_ini();
    test_protocol_wire_and_handshake();
    test_p2p_stall_and_retry_policy();
    test_keepalive_transient_filter();
    test_deferred_queue_out_of_order_and_overflow();
    test_minimap_and_desync_checksum();
    test_dynamic_depot_tree_hash_and_wire_size();

    if (g_failures == 0) {
        printf("[PASS] test_netcode_sim: all assertions passed.\n");
        return 0;
    }
    fprintf(stderr, "[FAIL] test_netcode_sim: %d assertion(s) failed.\n", g_failures);
    return 1;
}
