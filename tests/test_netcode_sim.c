#include "chest_director.h"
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
    CHECK(fabsf(cfg.event_interval_sec - 120.0f) < 1e-5f, "default EventIntervalSeconds");
    CHECK(fabsf(cfg.chaos_event_interval_sec - 60.0f) < 1e-5f, "default ChaosEventIntervalSeconds");
    CHECK(cfg.unlock_all_modifiers_in_lobby == true, "default UnlockAllModifiersInLobby");
    CHECK(fabsf(cfg.chaos_scale - 1.0f) < 1e-5f, "default ChaosScale");
    CHECK(fabsf(cfg.event_entry_delay_sec - 25.0f) < 1e-5f, "default EventEntryDelaySeconds");
    CHECK(cfg.mimic_chest_chance_pct == 35u, "default MimicChestChancePercent");
    CHECK(cfg.log_level == 1, "default LogLevel");
    CHECK(cfg.reliable_resend_min_ms == 600u, "default ReliableResendMinMs");
    CHECK(fabsf(cfg.reliable_failure_timeout_sec - 45.0f) < 1e-5f, "default ReliableFailureTimeoutSeconds");
    CHECK(cfg.defer_timeout_ms == 10000u, "default DeferTimeoutMs");
    CHECK(fabsf(cfg.reconnect_grace_sec - 90.0f) < 1e-5f, "default ReconnectGraceSeconds");
    CHECK(cfg.auto_reconnect_attempts == 3u, "default AutoReconnectAttempts");
    CHECK(fabsf(cfg.auto_reconnect_delay_sec - 2.5f) < 1e-5f, "default AutoReconnectDelaySeconds");
    CHECK(fabsf(cfg.loading_screen_safety_timeout_sec - 25.0f) < 1e-5f, "default LoadingScreenSafetyTimeoutSeconds");
    CHECK(cfg.vanilla_balance == false, "default VanillaBalance");
    CHECK(fabsf(cfg.upgrade_kit_drop_scale - 0.25f) < 1e-5f, "default UpgradeKitDropScale");
    CHECK(fabsf(cfg.elite_power_scale - 1.0f) < 1e-5f, "default ElitePowerScale");
    CHECK(cfg.fix_shield_drone_plating == true, "default FixShieldDronePlating");
    CHECK(cfg.hud_banner_right == true, "default HudBannerPosition=right");
    CHECK(cfg.enable_rival_squad == true, "default EnableRivalSquad");
    CHECK(fabsf(cfg.rival_squad_interval_sec - 300.0f) < 1e-5f, "default RivalSquadIntervalSeconds");

    const char *sample_ini =
        "\xEF\xBB\xBF"
        "; S2CoopPlus configuration\r\n"
        "[Netcode]\r\n"
        "enablenetcodefixes = true\r\n"
        "NoMessageTimeoutSeconds = 18.5 # custom stall timeout\r\n"
        "MaxConnectRetries = 12\r\n"
        "KeepaliveTransientThreshold = 4\r\n"
        "LockMinimapNorth = yes\r\n"
        "ReliableResendMinMs = 850\r\n"
        "ReliableFailureTimeoutSeconds = 60.0\r\n"
        "DeferTimeoutMs = 15000\r\n"
        "ReconnectGraceSeconds = 120.0\r\n"
        "AutoReconnectAttempts = 5\r\n"
        "AutoReconnectDelaySeconds = 4.0\r\n"
        "LoadingScreenSafetyTimeoutSeconds = 40.0\r\n"
        "[Gameplay]\r\n"
        "EnableEventDirector = 0\r\n"
        "EventIntervalSeconds = 90.0\r\n"
        "ChaosEventIntervalSeconds = 45.0\r\n"
        "UnlockAllModifiersInLobby = off\r\n"
        "ChaosScale = 2.0\r\n"
        "EventEntryDelaySeconds = 18.0\r\n"
        "MimicChestChancePercent = 50\r\n"
        "VanillaBalance = 1\r\n"
        "UpgradeKitDropScale = 0.5\r\n"
        "ElitePowerScale = 1.75\r\n"
        "FixShieldDronePlating = false\r\n"
        "HudBannerPosition = top\r\n"
        "EnableRivalSquad = 0\r\n"
        "RivalSquadIntervalSeconds = 240.0\r\n"
        "LogLevel = 2\r\n";

    CHECK(s2cp_config_parse_string(&cfg, sample_ini, strlen(sample_ini)), "parse INI string");
    CHECK(cfg.enable_netcode_fixes == true, "parsed EnableNetcodeFixes");
    CHECK(fabsf(cfg.no_message_timeout_sec - 18.5f) < 1e-5f, "parsed NoMessageTimeoutSeconds");
    CHECK(cfg.max_connect_retries == 12u, "parsed MaxConnectRetries");
    CHECK(cfg.keepalive_transient_threshold == 4u, "parsed KeepaliveTransientThreshold");
    CHECK(cfg.lock_minimap_north == true, "parsed LockMinimapNorth");
    CHECK(cfg.enable_event_director == false, "parsed EnableEventDirector=0");
    CHECK(fabsf(cfg.event_interval_sec - 90.0f) < 1e-5f, "parsed EventIntervalSeconds");
    CHECK(fabsf(cfg.chaos_event_interval_sec - 45.0f) < 1e-5f, "parsed ChaosEventIntervalSeconds");
    CHECK(cfg.unlock_all_modifiers_in_lobby == false, "parsed UnlockAllModifiersInLobby");
    CHECK(fabsf(cfg.chaos_scale - 2.0f) < 1e-5f, "parsed ChaosScale");
    CHECK(fabsf(cfg.event_entry_delay_sec - 18.0f) < 1e-5f, "parsed EventEntryDelaySeconds");
    CHECK(cfg.mimic_chest_chance_pct == 50u, "parsed MimicChestChancePercent");
    CHECK(cfg.log_level == 2, "parsed LogLevel");
    CHECK(cfg.reliable_resend_min_ms == 850u, "parsed ReliableResendMinMs");
    CHECK(fabsf(cfg.reliable_failure_timeout_sec - 60.0f) < 1e-5f, "parsed ReliableFailureTimeoutSeconds");
    CHECK(cfg.defer_timeout_ms == 15000u, "parsed DeferTimeoutMs");
    CHECK(fabsf(cfg.reconnect_grace_sec - 120.0f) < 1e-5f, "parsed ReconnectGraceSeconds");
    CHECK(cfg.auto_reconnect_attempts == 5u, "parsed AutoReconnectAttempts");
    CHECK(fabsf(cfg.auto_reconnect_delay_sec - 4.0f) < 1e-5f, "parsed AutoReconnectDelaySeconds");
    CHECK(fabsf(cfg.loading_screen_safety_timeout_sec - 40.0f) < 1e-5f, "parsed LoadingScreenSafetyTimeoutSeconds");
    CHECK(cfg.vanilla_balance == true, "parsed VanillaBalance=1");
    CHECK(fabsf(cfg.upgrade_kit_drop_scale - 0.5f) < 1e-5f, "parsed UpgradeKitDropScale");
    CHECK(fabsf(cfg.elite_power_scale - 1.75f) < 1e-5f, "parsed ElitePowerScale");
    CHECK(cfg.fix_shield_drone_plating == false, "parsed FixShieldDronePlating=false");
    CHECK(cfg.hud_banner_right == false, "parsed HudBannerPosition=top");
    CHECK(cfg.enable_rival_squad == false, "parsed EnableRivalSquad=0");
    CHECK(fabsf(cfg.rival_squad_interval_sec - 240.0f) < 1e-5f, "parsed RivalSquadIntervalSeconds");

    const char *bad_ini =
        "NoMessageTimeoutSeconds = not_a_number\n"
        "EventIntervalSeconds = 2.0\n"
        "ChaosEventIntervalSeconds = 1.0\n"
        "ChaosScale = 999.0\n"
        "EventEntryDelaySeconds = -10.0\n"
        "MimicChestChancePercent = -5\n"
        "MaxConnectRetries = 0\n"
        "ReliableResendMinMs = 50\n"
        "ReliableFailureTimeoutSeconds = 1.0\n"
        "DeferTimeoutMs = 500\n"
        "ReconnectGraceSeconds = -5.0\n"
        "AutoReconnectAttempts = 0\n"
        "AutoReconnectDelaySeconds = 0.1\n"
        "LoadingScreenSafetyTimeoutSeconds = 1.0\n"
        "UpgradeKitDropScale = -2.0\n"
        "ElitePowerScale = -1.5\n"
        "HudBannerPosition = invalid_pos\n"
        "RivalSquadIntervalSeconds = 15.0\n";
    CHECK(s2cp_config_parse_string(&cfg, bad_ini, strlen(bad_ini)), "parse low-clamped INI safely");
    CHECK(fabsf(cfg.no_message_timeout_sec - 15.0f) < 1e-5f, "invalid float keeps safe default");
    CHECK(fabsf(cfg.event_interval_sec - 10.0f) < 1e-5f, "EventIntervalSeconds clamped >= 10.0");
    CHECK(fabsf(cfg.chaos_event_interval_sec - 5.0f) < 1e-5f, "ChaosEventIntervalSeconds clamped >= 5.0");
    CHECK(fabsf(cfg.chaos_scale - 4.0f) < 1e-5f, "chaos_scale clamped to 4.0");
    CHECK(fabsf(cfg.event_entry_delay_sec - 0.0f) < 1e-5f, "EventEntryDelaySeconds clamped >= 0.0");
    CHECK(cfg.mimic_chest_chance_pct == 35u, "negative MimicChestChancePercent keeps safe default 35");
    CHECK(cfg.max_connect_retries == 1u, "max_connect_retries clamped to >= 1");
    CHECK(cfg.reliable_resend_min_ms == 200u, "ReliableResendMinMs clamped >= 200");
    CHECK(fabsf(cfg.reliable_failure_timeout_sec - 15.0f) < 1e-5f, "ReliableFailureTimeoutSeconds clamped >= 15");
    CHECK(cfg.defer_timeout_ms == 2000u, "DeferTimeoutMs clamped >= 2000");
    CHECK(fabsf(cfg.reconnect_grace_sec - 0.0f) < 1e-5f, "ReconnectGraceSeconds clamped >= 0");
    CHECK(cfg.auto_reconnect_attempts == 0u, "AutoReconnectAttempts allows 0");
    CHECK(fabsf(cfg.auto_reconnect_delay_sec - 0.5f) < 1e-5f, "AutoReconnectDelaySeconds clamped >= 0.5");
    CHECK(fabsf(cfg.loading_screen_safety_timeout_sec - 5.0f) < 1e-5f, "LoadingScreenSafetyTimeoutSeconds clamped >= 5");
    CHECK(fabsf(cfg.upgrade_kit_drop_scale - 0.0f) < 1e-5f, "UpgradeKitDropScale clamped >= 0.0");
    CHECK(fabsf(cfg.elite_power_scale - 0.0f) < 1e-5f, "ElitePowerScale clamped >= 0.0");
    CHECK(cfg.hud_banner_right == true, "invalid HudBannerPosition keeps default right");
    CHECK(fabsf(cfg.rival_squad_interval_sec - 60.0f) < 1e-5f, "RivalSquadIntervalSeconds clamped >= 60.0");

    const char *invalid_interval_ini =
        "EventIntervalSeconds = nan_value\n"
        "ChaosEventIntervalSeconds = inf_value\n";
    CHECK(s2cp_config_parse_string(&cfg, invalid_interval_ini, strlen(invalid_interval_ini)),
          "parse invalid interval INI safely");
    CHECK(fabsf(cfg.event_interval_sec - 120.0f) < 1e-5f,
          "invalid EventIntervalSeconds falls back to 120.0");
    CHECK(fabsf(cfg.chaos_event_interval_sec - 60.0f) < 1e-5f,
          "invalid ChaosEventIntervalSeconds falls back to 60.0");

    const char *high_ini =
        "EventIntervalSeconds = 9999.0\n"
        "ChaosEventIntervalSeconds = 9999.0\n"
        "EventEntryDelaySeconds = 500.0\n"
        "MimicChestChancePercent = 250\n"
        "ReliableResendMinMs = 99999\n"
        "ReliableFailureTimeoutSeconds = 999.0\n"
        "DeferTimeoutMs = 999999\n"
        "ReconnectGraceSeconds = 9999.0\n"
        "AutoReconnectAttempts = 99\n"
        "AutoReconnectDelaySeconds = 99.0\n"
        "LoadingScreenSafetyTimeoutSeconds = 999.0\n"
        "UpgradeKitDropScale = 5.0\n"
        "ElitePowerScale = 12.0\n"
        "HudBannerPosition = RIGHT\n"
        "RivalSquadIntervalSeconds = 9999.0\n";
    CHECK(s2cp_config_parse_string(&cfg, high_ini, strlen(high_ini)), "parse high-clamped INI safely");
    CHECK(fabsf(cfg.event_interval_sec - 600.0f) < 1e-5f, "EventIntervalSeconds clamped <= 600.0");
    CHECK(fabsf(cfg.chaos_event_interval_sec - 600.0f) < 1e-5f, "ChaosEventIntervalSeconds clamped <= 600.0");
    CHECK(fabsf(cfg.event_entry_delay_sec - 120.0f) < 1e-5f, "EventEntryDelaySeconds clamped <= 120.0");
    CHECK(cfg.mimic_chest_chance_pct == 100u, "MimicChestChancePercent clamped <= 100");
    CHECK(cfg.reliable_resend_min_ms == 5000u, "ReliableResendMinMs clamped <= 5000");
    CHECK(fabsf(cfg.reliable_failure_timeout_sec - 180.0f) < 1e-5f, "ReliableFailureTimeoutSeconds clamped <= 180");
    CHECK(cfg.defer_timeout_ms == 60000u, "DeferTimeoutMs clamped <= 60000");
    CHECK(fabsf(cfg.reconnect_grace_sec - 600.0f) < 1e-5f, "ReconnectGraceSeconds clamped <= 600");
    CHECK(cfg.auto_reconnect_attempts == 10u, "AutoReconnectAttempts clamped <= 10");
    CHECK(fabsf(cfg.auto_reconnect_delay_sec - 15.0f) < 1e-5f, "AutoReconnectDelaySeconds clamped <= 15");
    CHECK(fabsf(cfg.loading_screen_safety_timeout_sec - 120.0f) < 1e-5f, "LoadingScreenSafetyTimeoutSeconds clamped <= 120");
    CHECK(fabsf(cfg.upgrade_kit_drop_scale - 1.0f) < 1e-5f, "UpgradeKitDropScale clamped <= 1.0");
    CHECK(fabsf(cfg.elite_power_scale - 3.0f) < 1e-5f, "ElitePowerScale clamped <= 3.0");
    CHECK(cfg.hud_banner_right == true, "HudBannerPosition=RIGHT parsed as right");
    CHECK(fabsf(cfg.rival_squad_interval_sec - 900.0f) < 1e-5f, "RivalSquadIntervalSeconds clamped <= 900.0");

    CHECK(s2cp_config_load_file(&cfg, "assets/S2CoopPlus.ini"), "load repo assets/S2CoopPlus.ini");
    CHECK(cfg.enable_event_director == true &&
          fabsf(cfg.event_interval_sec - 120.0f) < 1e-5f &&
          fabsf(cfg.chaos_event_interval_sec - 60.0f) < 1e-5f &&
          fabsf(cfg.event_entry_delay_sec - 25.0f) < 1e-5f &&
          cfg.mimic_chest_chance_pct == 35u &&
          cfg.reliable_resend_min_ms == 600u &&
          cfg.defer_timeout_ms == 10000u && cfg.auto_reconnect_attempts == 3u &&
          cfg.vanilla_balance == false &&
          fabsf(cfg.upgrade_kit_drop_scale - 0.25f) < 1e-5f &&
          fabsf(cfg.elite_power_scale - 1.0f) < 1e-5f &&
          cfg.fix_shield_drone_plating == true &&
          cfg.hud_banner_right == true &&
          cfg.enable_rival_squad == true &&
          fabsf(cfg.rival_squad_interval_sec - 300.0f) < 1e-5f,
          "assets/S2CoopPlus.ini matches defaults");
}

static void test_protocol_wire_and_handshake(void) {
    uint8_t buf[S2CP_MAX_FRAME_SIZE];
    size_t out_len = 0u;

    /* 1. Handshake encode/decode + cross-platform Linux Proton <-> Windows Steam + v1.1/v1.2 flags=0 compat */
    s2cp_frame_t hs_win;
    memset(&hs_win, 0, sizeof(hs_win));
    hs_win.msg_type = S2CP_MSG_HANDSHAKE;
    hs_win.flags    = 0x01u;
    hs_win.body.handshake.proto_ver     = S2CP_PROTOCOL_VERSION;
    hs_win.body.handshake.platform      = S2CP_PLATFORM_WINDOWS;
    hs_win.body.handshake.flags         =
        S2CP_CAP_HARDENED_N1_N6 | S2CP_CAP_PING_PONG | S2CP_CAP_RECONNECT_V1 | S2CP_CAP_6_MOD_SLOTS;
    hs_win.body.handshake.mod_hash      = 0xA1B2C3D4u;
    hs_win.body.handshake.depot_hash    = 0x11223344u;
    hs_win.body.handshake.game_build    = 23399302u;
    hs_win.body.handshake.session_nonce = 0xCAFEBABE12345678ULL;

    CHECK(s2cp_encode_frame(&hs_win, buf, sizeof(buf), &out_len) == S2CP_OK, "encode handshake");
    CHECK(out_len == S2CP_HEADER_SIZE + 24u + S2CP_TRAILER_SIZE && out_len == 40u, "handshake exact wire length 40B");
    CHECK(buf[0] == (uint8_t)S2CP_WIRE_TAG, "wire tag 0xF9");
    CHECK(buf[1] == 'S' && buf[2] == '2' && buf[3] == 'C' && buf[4] == 'P', "magic S2CP LE");
    CHECK(s2cp_is_control_frame(buf, out_len), "is_control_frame true");

    s2cp_frame_t decoded;
    CHECK(s2cp_decode_frame(buf, out_len, &decoded) == S2CP_OK, "decode handshake");
    CHECK(decoded.msg_type == S2CP_MSG_HANDSHAKE, "decoded type");
    CHECK(decoded.body.handshake.platform == S2CP_PLATFORM_WINDOWS, "decoded platform");
    CHECK(decoded.body.handshake.flags == hs_win.body.handshake.flags, "decoded handshake capability flags");
    CHECK(decoded.body.handshake.mod_hash == 0xA1B2C3D4u, "decoded mod_hash");
    CHECK(decoded.body.handshake.depot_hash == 0x11223344u, "decoded depot_hash");
    CHECK(decoded.body.handshake.session_nonce == 0xCAFEBABE12345678ULL, "decoded nonce");

    /* Linux Proton v1.1/v1.2 peer (flags == 0) remains compatible */
    s2cp_handshake_t hs_linux = hs_win.body.handshake;
    hs_linux.platform      = S2CP_PLATFORM_LINUX_PROTON;
    hs_linux.flags         = 0u;
    hs_linux.session_nonce = 0x9988776655443322ULL;
    CHECK(s2cp_validate_handshake(&hs_linux, &decoded.body.handshake) == S2CP_COMPAT_OK,
          "Linux Proton (flags=0 v1.1/v1.2) <-> Windows Steam (v1.3) handshake compatible");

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

    /* 2. Heartbeat (20B/36B), StateChecksum (24B/40B), and S2CP_MSG_RESYNC (60B/76B) roundtrips */
    s2cp_frame_t hb;
    memset(&hb, 0, sizeof(hb));
    hb.msg_type = S2CP_MSG_HEARTBEAT;
    hb.body.heartbeat.seq = 42u;
    hb.body.heartbeat.timestamp_ms = 123456789ULL;
    hb.body.heartbeat.rtt_ms = 38u;
    hb.body.heartbeat.flags = S2CP_HB_FLAG_PING | S2CP_HB_FLAG_REJOIN_OK;
    CHECK(s2cp_encode_frame(&hb, buf, sizeof(buf), &out_len) == S2CP_OK, "encode heartbeat");
    CHECK(out_len == S2CP_HEADER_SIZE + 20u + S2CP_TRAILER_SIZE && out_len == 36u, "heartbeat exact wire length 36B");
    CHECK(s2cp_decode_frame(buf, out_len, &decoded) == S2CP_OK, "decode heartbeat");
    CHECK(decoded.body.heartbeat.seq == 42u && decoded.body.heartbeat.rtt_ms == 38u &&
          decoded.body.heartbeat.flags == (S2CP_HB_FLAG_PING | S2CP_HB_FLAG_REJOIN_OK),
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
    CHECK(out_len == S2CP_HEADER_SIZE + 24u + S2CP_TRAILER_SIZE && out_len == 40u, "checksum exact wire length 40B");
    CHECK(s2cp_decode_frame(buf, out_len, &decoded) == S2CP_OK, "decode checksum");
    CHECK(decoded.body.state_checksum.state_hash64 == cs.body.state_checksum.state_hash64,
          "checksum payload exact");

    static const uint8_t kResyncOps[3] = {
        S2CP_RESYNC_OP_REQUEST, S2CP_RESYNC_OP_SNAPSHOT, S2CP_RESYNC_OP_EVENT_REPLAY
    };
    for (size_t i = 0u; i < 3u; ++i) {
        s2cp_frame_t rs;
        memset(&rs, 0, sizeof(rs));
        rs.msg_type = S2CP_MSG_RESYNC;
        rs.body.resync.op                    = kResyncOps[i];
        rs.body.resync.flags                 = S2CP_RESYNC_FLAG_FLOOR_CLEARED | S2CP_RESYNC_FLAG_SUSPEND_TRIGGERS;
        rs.body.resync.difficulty_slot_count = 6u;
        rs.body.resync.reserved              = 0xAAu;
        rs.body.resync.floor_index           = 4u;
        rs.body.resync.last_event_id         = 29u;
        rs.body.resync.req_seq               = 11u;
        rs.body.resync.server_tick           = 98765u;
        rs.body.resync.level_seed            = 0x55AA1234u;
        rs.body.resync.director_elapsed_ms   = 42500u;
        rs.body.resync.director_cooldown_ms  = 7200u;
        rs.body.resync.last_event_seq        = 15u;
        rs.body.resync.active_mod_mask_lo    = 0x0123456789ABCDEFULL;
        rs.body.resync.active_mod_mask_hi    = 0xFEDCBA9876543210ULL | (1ULL << 4);
        rs.body.resync.director_rng_state    = 0xCAFEBABE11223344ULL;
        rs.body.resync.kill_count_total      = 1337u + (uint32_t)i;

        CHECK(s2cp_encode_frame(&rs, buf, sizeof(buf), &out_len) == S2CP_OK, "encode S2CP_MSG_RESYNC");
        CHECK(out_len == S2CP_HEADER_SIZE + 60u + S2CP_TRAILER_SIZE && out_len == 76u &&
              out_len <= S2CP_MAX_FRAME_SIZE,
              "S2CP_MSG_RESYNC exact wire length 76B <= S2CP_MAX_FRAME_SIZE");
        CHECK(s2cp_decode_frame(buf, out_len, &decoded) == S2CP_OK, "decode S2CP_MSG_RESYNC");
        CHECK(decoded.msg_type == S2CP_MSG_RESYNC &&
              decoded.body.resync.op == kResyncOps[i] &&
              decoded.body.resync.flags == rs.body.resync.flags &&
              decoded.body.resync.difficulty_slot_count == 6u &&
              decoded.body.resync.floor_index == 4u &&
              decoded.body.resync.last_event_id == 29u &&
              decoded.body.resync.req_seq == 11u &&
              decoded.body.resync.server_tick == 98765u &&
              decoded.body.resync.level_seed == 0x55AA1234u &&
              decoded.body.resync.director_elapsed_ms == 42500u &&
              decoded.body.resync.director_cooldown_ms == 7200u &&
              decoded.body.resync.last_event_seq == 15u &&
              decoded.body.resync.active_mod_mask_lo == rs.body.resync.active_mod_mask_lo &&
              decoded.body.resync.active_mod_mask_hi == rs.body.resync.active_mod_mask_hi &&
              decoded.body.resync.director_rng_state == rs.body.resync.director_rng_state &&
              decoded.body.resync.kill_count_total == rs.body.resync.kill_count_total,
              "S2CP_MSG_RESYNC fields roundtrip exactly");
    }
    /* Invalid resync op (0 or 4) rejected on both encode and wire decode */
    for (uint8_t bad_op = 0u; bad_op <= 4u; bad_op += 4u) {
        s2cp_frame_t bad_rs;
        uint8_t bad_wire[S2CP_MAX_FRAME_SIZE];
        size_t bad_len = 0u;
        memset(&bad_rs, 0, sizeof(bad_rs));
        bad_rs.msg_type = S2CP_MSG_RESYNC;
        bad_rs.body.resync.op = bad_op;
        s2cp_status_t enc_st = s2cp_encode_frame(&bad_rs, bad_wire, sizeof(bad_wire), &bad_len);
        CHECK(enc_st != S2CP_OK && enc_st == S2CP_ERR_INVALID_ARG,
              "encode rejects invalid resync op");

        memcpy(bad_wire, buf, out_len);
        bad_wire[S2CP_HEADER_SIZE] = bad_op;
        s2cp_write_u32_le(bad_wire + out_len - S2CP_TRAILER_SIZE,
                          s2cp_fnv1a_32(bad_wire, out_len - S2CP_TRAILER_SIZE));
        CHECK(s2cp_decode_frame(bad_wire, out_len, &decoded) == S2CP_ERR_BAD_LENGTH,
              "decode rejects invalid resync op");
    }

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

    /* Overflow stress test: enqueue 600 entries into 512-slot queue (88 evictions) */
    s2cp_defer_queue_init(&q, S2CP_DEFER_TTL_TICKS);
    size_t evicted_cb_calls = 0u;
    sim_world_state_t ov_ctx;
    memset(&ov_ctx, 0, sizeof(ov_ctx));

    for (uint32_t i = 0u; i < 600u; ++i) {
        s2cp_defer_enqueue_status_t st = s2cp_defer_enqueue(
            &q, S2CP_DEFER_ACTION_TRIGGER, 5000u + i, i, 1000u + (i / 10u),
            (uint64_t)i, i, sim_expire_cb, &ov_ctx);
        if (i < S2CP_DEFER_MAX) {
            CHECK(st == S2CP_DEFER_ENQUEUED, "first 512 enqueue normally");
        } else {
            CHECK(st == S2CP_DEFER_EVICTED_OLDEST, "entries >512 evict oldest cleanly");
            evicted_cb_calls++;
        }
    }
    CHECK(S2CP_DEFER_MAX == 512u && q.stats.active_count == S2CP_DEFER_MAX, "queue bounded at 512");
    CHECK(q.stats.evicted_oldest_total == 88u, "88 oldest evicted");
    CHECK(ov_ctx.expired_count == 88u && evicted_cb_calls == 88u, "evict callback invoked 88 times");

    /* Drain all remaining 512 items cleanly */
    size_t drained_all = s2cp_defer_drain_ready(&q, 1080u, always_ready_cb, NULL, NULL, 0u);
    CHECK(drained_all == S2CP_DEFER_MAX && q.stats.active_count == 0u,
          "remaining 512 items drained cleanly");

    /* R6: S2CP_DEFER_ACTION_CREATE = 5 bounds check, cross-tick dedup, wall-clock defer_ttl_ms (10s), batch pop/requeue */
    s2cp_defer_queue_init(&q, S2CP_DEFER_TTL_TICKS);
    s2cp_defer_queue_set_ttl_ms(&q, 10000u);
    CHECK(s2cp_defer_enqueue_timed(&q, (s2cp_defer_kind_t)0, 1u, 1u, 10u, 5000ULL, 0ULL, 0u, NULL, NULL) == S2CP_DEFER_ERR_INVALID,
          "defer kind 0 rejected");
    CHECK(s2cp_defer_enqueue_timed(&q, (s2cp_defer_kind_t)6, 1u, 1u, 10u, 5000ULL, 0ULL, 0u, NULL, NULL) == S2CP_DEFER_ERR_INVALID,
          "defer kind 6 rejected");
    CHECK(s2cp_defer_enqueue_timed(&q, S2CP_DEFER_ACTION_CREATE, 777u, 10u, 10u, 5000ULL, 0xA1ULL, 11u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "S2CP_DEFER_ACTION_CREATE=5 enqueues cleanly");
    CHECK(s2cp_defer_enqueue_timed(&q, S2CP_DEFER_ACTION_CREATE, 777u, 11u, 30u, 6000ULL, 0xA2ULL, 22u, NULL, NULL) == S2CP_DEFER_UPDATED_EXISTING,
          "cross-tick dedup on (ACTION_CREATE, 777) updates in-place");
    CHECK(q.stats.active_count == 1u && q.stats.dedup_updated_total == 1u, "cross-tick dedup keeps active_count == 1");
    /* Survives past 120 ticks (tick=1000) while wall-clock < 10000ms (6000 + 9999 = 15999) */
    CHECK(s2cp_defer_expire_stale_timed(&q, 1000u, 15999ULL, NULL, NULL) == 0u && q.stats.active_count == 1u,
          "wall-clock defer_ttl_ms=10000 survives past 2s/120 ticks up to 9.999s");
    CHECK(s2cp_defer_expire_stale_timed(&q, 1001u, 16000ULL, NULL, NULL) == 1u && q.stats.active_count == 0u,
          "wall-clock defer_ttl_ms=10000 expires cleanly at 10.0s");

    /* Batch pop + requeue preserving timestamps & FIFO order */
    CHECK(s2cp_defer_enqueue_timed(&q, S2CP_DEFER_ACTION_CREATE, 801u, 201u, 100u, 20000ULL, 0xB1ULL, 1u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "batch item 1");
    CHECK(s2cp_defer_enqueue_timed(&q, S2CP_DEFER_ACTION_CREATE, 802u, 202u, 101u, 20100ULL, 0xB2ULL, 2u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "batch item 2");
    CHECK(s2cp_defer_enqueue_timed(&q, S2CP_DEFER_ACTION_CREATE, 803u, 203u, 102u, 20200ULL, 0xB3ULL, 3u, NULL, NULL) == S2CP_DEFER_ENQUEUED,
          "batch item 3");
    s2cp_defer_entry_t batch[2];
    size_t popped = s2cp_defer_pop_ready_batch(&q, 105u, 20500ULL, batch, 2u, NULL, NULL);
    CHECK(popped == 2u && batch[0].seq == 201u && batch[1].seq == 202u && q.stats.active_count == 1u,
          "batch pop returns first 2 entries in FIFO order");
    CHECK(s2cp_defer_requeue_entry(&q, &batch[1], NULL, NULL) == S2CP_DEFER_ENQUEUED && q.stats.active_count == 2u,
          "requeue restores failed entry without losing timestamps");
    CHECK(s2cp_defer_expire_stale_timed(&q, 105u, 30100ULL, NULL, NULL) == 1u && q.stats.active_count == 1u,
          "requeued entry kept original enqueued_ms=20100 and expired at 30100");
    s2cp_defer_clear(&q, NULL, NULL);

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

    /* Verify S2CP_MSG_RIVAL_EVENT = 7 wire payload (14 bytes, frame = 30 bytes) roundtrip + bounds checks. */
    {
        uint8_t rbuf[S2CP_MAX_FRAME_SIZE];
        size_t rlen = 0u;
        s2cp_frame_t rf, rdec;
        memset(&rf, 0, sizeof(rf));
        rf.msg_type = S2CP_MSG_RIVAL_EVENT;
        rf.body.rival_event.level_seed = 0x13579BDFu;
        rf.body.rival_event.event_kind = S2CP_RIVAL_EVENT_DEPLOYED;
        rf.body.rival_event.squad_size = 3u;
        rf.body.rival_event.roles[0] = 0u;
        rf.body.rival_event.roles[1] = 4u;
        rf.body.rival_event.roles[2] = 7u;
        rf.body.rival_event.perks[0] = 1u;
        rf.body.rival_event.perks[1] = 5u;
        rf.body.rival_event.perks[2] = 9u;
        CHECK(s2cp_encode_frame(&rf, rbuf, sizeof(rbuf), &rlen) == S2CP_OK, "encode S2CP_MSG_RIVAL_EVENT");
        CHECK(rlen == (size_t)S2CP_HEADER_SIZE + 14u + (size_t)S2CP_TRAILER_SIZE, "S2CP_MSG_RIVAL_EVENT wire size = 30B");
        CHECK(s2cp_decode_frame(rbuf, rlen, &rdec) == S2CP_OK, "decode S2CP_MSG_RIVAL_EVENT");
        CHECK(rdec.msg_type == S2CP_MSG_RIVAL_EVENT &&
              rdec.body.rival_event.level_seed == 0x13579BDFu &&
              rdec.body.rival_event.event_kind == S2CP_RIVAL_EVENT_DEPLOYED &&
              rdec.body.rival_event.squad_size == 3u &&
              rdec.body.rival_event.roles[0] == 0u &&
              rdec.body.rival_event.roles[1] == 4u &&
              rdec.body.rival_event.roles[2] == 7u &&
              rdec.body.rival_event.roles[3] == 0u &&
              rdec.body.rival_event.perks[0] == 1u &&
              rdec.body.rival_event.perks[1] == 5u &&
              rdec.body.rival_event.perks[2] == 9u &&
              rdec.body.rival_event.perks[3] == 0u,
              "S2CP_MSG_RIVAL_EVENT roundtrip exact match");

        /* Eliminated event_kind = 1 */
        rf.body.rival_event.event_kind = S2CP_RIVAL_EVENT_ELIMINATED;
        CHECK(s2cp_encode_frame(&rf, rbuf, sizeof(rbuf), &rlen) == S2CP_OK &&
              s2cp_decode_frame(rbuf, rlen, &rdec) == S2CP_OK &&
              rdec.body.rival_event.event_kind == S2CP_RIVAL_EVENT_ELIMINATED,
              "S2CP_MSG_RIVAL_EVENT ELIMINATED roundtrip");

        /* Reject out-of-range fields */
        rf.body.rival_event.squad_size = 5u;
        CHECK(s2cp_encode_frame(&rf, rbuf, sizeof(rbuf), &rlen) == S2CP_ERR_INVALID_ARG,
              "reject rival squad_size > 4");
        rf.body.rival_event.squad_size = 1u;
        rf.body.rival_event.roles[0] = 8u;
        CHECK(s2cp_encode_frame(&rf, rbuf, sizeof(rbuf), &rlen) == S2CP_ERR_INVALID_ARG,
              "reject rival role > 7");
        rf.body.rival_event.roles[0] = 0u;
        rf.body.rival_event.perks[0] = 10u;
        CHECK(s2cp_encode_frame(&rf, rbuf, sizeof(rbuf), &rlen) == S2CP_ERR_INVALID_ARG,
              "reject rival perk > 9");
        rf.body.rival_event.perks[0] = 0u;
        rf.body.rival_event.event_kind = 2u;
        CHECK(s2cp_encode_frame(&rf, rbuf, sizeof(rbuf), &rlen) == S2CP_ERR_INVALID_ARG,
              "reject rival event_kind > 1");
    }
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

static void test_r6_rtt_peer_table_antireplay_and_n6_filter(void) {
    /* 1. RTT/jitter EWMA & Ping-Pong correlation + adaptive resend floor */
    s2cp_rtt_tracker_t rt;
    s2cp_rtt_tracker_init(&rt);
    CHECK(s2cp_rtt_tracker_adaptive_resend_ms(&rt, 600u) == 600u,
          "adaptive resend defaults to ReliableResendMinMs=600 when empty");

    static const uint64_t kLatencies[6] = { 40ULL, 120ULL, 450ULL, 80ULL, 300ULL, 150ULL };
    for (uint32_t i = 0u; i < 6u; ++i) {
        uint64_t send_t = 10000ULL + i * 1500ULL;
        s2cp_rtt_tracker_record_ping(&rt, i + 1u, send_t);
        CHECK(s2cp_rtt_tracker_on_pong(&rt, i + 1u, 0ULL, send_t + kLatencies[i]),
              "ping-pong sample matched by seq");
    }
    CHECK(rt.samples == 6u && rt.min_rtt_ms == 40u && rt.max_rtt_ms == 450u,
          "RTT tracker min/max/sample count accurate");
    CHECK(rt.rtt_ms > 100u && rt.rtt_ms < 260u && rt.jitter_ms > 40u,
          "RTT/jitter EWMA converges cleanly under noisy latencies");
    uint32_t adapt = s2cp_rtt_tracker_adaptive_resend_ms(&rt, 600u);
    CHECK(adapt >= 600u && adapt <= 2500u, "adaptive resend respects [600, 2500]ms floor/cap");

    /* Low RTT still respects floor; extreme RTT capped at 2500ms */
    s2cp_rtt_tracker_t low_rt, high_rt;
    s2cp_rtt_tracker_init(&low_rt);
    s2cp_rtt_tracker_record_ping(&low_rt, 1u, 1000ULL);
    CHECK(s2cp_rtt_tracker_on_pong(&low_rt, 1u, 0ULL, 1040ULL), "low RTT pong");
    CHECK(s2cp_rtt_tracker_adaptive_resend_ms(&low_rt, 600u) == 600u,
          "40ms RTT clamps adaptive resend up to 600ms floor");
    s2cp_rtt_tracker_init(&high_rt);
    s2cp_rtt_tracker_record_ping(&high_rt, 1u, 1000ULL);
    CHECK(s2cp_rtt_tracker_on_pong(&high_rt, 1u, 0ULL, 4000ULL), "high RTT pong");
    CHECK(s2cp_rtt_tracker_adaptive_resend_ms(&high_rt, 600u) == 2500u,
          "3000ms RTT clamps adaptive resend down to 2500ms cap");
    CHECK(!s2cp_rtt_tracker_on_pong(&high_rt, 99u, 5000ULL, 4000ULL),
          "invalid negative delta pong rejected");

    /* 2. s2cp_peer_table_t 8-slot add / grace / rebind / expire */
    s2cp_peer_table_t pt;
    s2cp_peer_table_init(&pt);
    CHECK(s2cp_peer_table_active_count(&pt) == 0u && !s2cp_peer_table_has_grace_peers(&pt),
          "peer table initially empty");
    for (int i = 0; i < (int)S2CP_MAX_PEERS; ++i) {
        s2cp_peer_slot_t *sl = s2cp_peer_table_upsert_active(
            &pt, 10 + i, 76561198000000000ULL + (uint64_t)i,
            0xB000ULL + (uint64_t)i, 0xC000ULL + (uint64_t)i, 1000ULL);
        CHECK(sl != NULL && sl->state == S2CP_PEER_ACTIVE, "add 8 peer slots");
    }
    CHECK(s2cp_peer_table_active_count(&pt) == 8u, "8 active peers");
    CHECK(s2cp_peer_table_upsert_active(&pt, 99, 999ULL, 0xBEEFULL, 0xCAFEULL, 1000ULL) == NULL,
          "9th peer rejected when 8-slot table full");

    CHECK(s2cp_peer_table_enter_grace(&pt, 12, 10000ULL, 90000ULL), "peer 12 enters grace");
    CHECK(s2cp_peer_table_has_grace_peers(&pt) && s2cp_peer_table_active_count(&pt) == 7u,
          "grace tracked and active count decremented");
    CHECK(s2cp_peer_table_find_by_conn(&pt, 12) == NULL, "dead conn_id=12 cleared on grace");
    s2cp_peer_slot_t *grace_slot = s2cp_peer_table_find_by_guid(&pt, 0xB002ULL, 0ULL);
    CHECK(grace_slot != NULL && grace_slot->state == S2CP_PEER_GRACE, "peer found by GUID during grace");

    s2cp_peer_slot_t *rebound = s2cp_peer_table_rebind(&pt, 0xB002ULL, 0xC002ULL, 76561198000000002ULL, 22, 25000ULL);
    CHECK(rebound == grace_slot && rebound->state == S2CP_PEER_ACTIVE && rebound->net_conn_id == 22 &&
          !s2cp_peer_table_has_grace_peers(&pt) && s2cp_peer_table_active_count(&pt) == 8u,
          "rebind restores exact slot with new conn_id=22");

    CHECK(s2cp_peer_table_enter_grace(&pt, 15, 30000ULL, 90000ULL), "peer 15 enters grace");
    int32_t expired_conns[4] = { 0 };
    CHECK(s2cp_peer_table_expire_grace(&pt, 119999ULL, expired_conns, 4u) == 0u,
          "grace does not expire before 90s deadline");
    CHECK(s2cp_peer_table_expire_grace(&pt, 120000ULL, expired_conns, 4u) == 1u &&
          expired_conns[0] == 15 && s2cp_peer_table_active_count(&pt) == 7u &&
          !s2cp_peer_table_has_grace_peers(&pt),
          "grace expires cleanly at deadline and frees slot");

    /* 3. 64-bit anti-replay sliding window */
    uint32_t last_seq = 0u;
    uint64_t bitmap = 0ULL;
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 0u) == S2CP_REPLAY_INVALID, "seq=0 invalid");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 1u) == S2CP_REPLAY_NEW, "seq=1 new");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 1u) == S2CP_REPLAY_DUPLICATE, "seq=1 duplicate rejected");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 2u) == S2CP_REPLAY_NEW, "seq=2 new");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 5u) == S2CP_REPLAY_GAP, "seq=5 detects gap");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 3u) == S2CP_REPLAY_NEW, "out-of-order seq=3 accepted");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 3u) == S2CP_REPLAY_DUPLICATE, "out-of-order seq=3 replay rejected");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 4u) == S2CP_REPLAY_NEW, "out-of-order seq=4 accepted");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 80u) == S2CP_REPLAY_GAP, "seq=80 advances window");
    CHECK(s2cp_anti_replay_check(&last_seq, &bitmap, 10u) == S2CP_REPLAY_DUPLICATE, "seq=10 age>=64 rejected");

    /* 4. N6 consecutive mismatch filter */
    s2cp_desync_filter_t df;
    s2cp_desync_filter_init(&df, 2u);
    s2cp_state_checksum_t h_cs = {
        .tick = 1000u, .level_seed = 0x1234u, .player_count = 2u,
        .flags = 0u, .last_event_seq = 5u, .state_hash64 = 0xAAAABBBBULL
    };
    s2cp_state_checksum_t c_cs = h_cs;
    c_cs.tick = 1150u; /* within S2CP_DESYNC_TICK_GRACE (180), same last_event_seq */
    CHECK(s2cp_desync_filter_check(&df, &h_cs, &c_cs, S2CP_DESYNC_TICK_GRACE) == S2CP_SYNC_TICK_SKEW &&
          df.consecutive_mismatches == 0u && df.total_reconciles == 0u,
          "1 skewed tick within 180 ticks ignored without reconcile");

    /* 1 transient mismatch -> suppressed; followed by OK -> counter resets */
    c_cs = h_cs;
    c_cs.state_hash64 ^= 1ULL;
    CHECK(s2cp_desync_filter_check(&df, &h_cs, &c_cs, S2CP_DESYNC_TICK_GRACE) == S2CP_SYNC_TICK_SKEW &&
          df.consecutive_mismatches == 1u && df.total_reconciles == 0u,
          "single transient mismatch suppressed by N6 filter");
    CHECK(s2cp_desync_filter_check(&df, &h_cs, &h_cs, S2CP_DESYNC_TICK_GRACE) == S2CP_SYNC_OK &&
          df.consecutive_mismatches == 0u,
          "matching checksum resets consecutive mismatch count");

    /* 2 consecutive mismatches -> triggers reconcile */
    CHECK(s2cp_desync_filter_check(&df, &h_cs, &c_cs, S2CP_DESYNC_TICK_GRACE) == S2CP_SYNC_TICK_SKEW,
          "consecutive mismatch 1/2 held");
    CHECK(s2cp_desync_filter_check(&df, &h_cs, &c_cs, S2CP_DESYNC_TICK_GRACE) == S2CP_SYNC_MISMATCH_RECONCILE &&
          df.consecutive_mismatches == 2u && df.total_reconciles == 1u,
          "2 consecutive mismatches trigger N6 reconcile");
}

static void test_r7_reconnect_fsm_grace_and_resync(void) {
    s2cp_config_t cfg;
    s2cp_config_set_defaults(&cfg);

    s2cp_reconnect_fsm_t fsm;
    s2cp_reconnect_fsm_init(&fsm, &cfg);
    CHECK(fsm.state == S2CP_RECON_IDLE && !fsm.bookmark.valid, "FSM starts IDLE without bookmark");

    /* Loading screen safety timeout must NOT trigger when IDLE (boot/menu) */
    s2cp_reconnect_on_loading_screen_show(&fsm, 1000ULL);
    CHECK(!s2cp_reconnect_is_loading_timed_out(&fsm, 60000ULL),
          "loading screen timeout gated off outside multiplayer/rejoin transitions");
    s2cp_reconnect_on_loading_screen_hide(&fsm);

    /* 1. Transient auto-recovery holds EndCampaign and recovers on attempt 2 */
    s2cp_reconnect_bookmark_save(&fsm, false, 76561198000000001ULL, 0x1122334455ULL,
                                 "lobby-abc", "secret", NULL, 0xBEEF1234ULL, 5000ULL);
    s2cp_reconnect_on_connect_begin(&fsm, 5100ULL);
    s2cp_reconnect_on_connected(&fsm, 6000ULL);
    CHECK(fsm.state == S2CP_RECON_CONNECTED && fsm.bookmark.valid && fsm.bookmark.match_started,
          "bookmark armed and match_started set on connect");

    CHECK(s2cp_reconnect_on_unexpected_disconnect(&fsm, 10000ULL) == S2CP_RECON_TRANSIENT_RECOVERY,
          "unexpected drop enters TRANSIENT_RECOVERY (holds EndCampaign)");
    bool should_retry = false, exhausted = false;
    s2cp_reconnect_step_recovery(&fsm, 10000ULL, &should_retry, &exhausted);
    CHECK(should_retry && !exhausted && fsm.attempt_count == 1u, "recovery attempt 1");
    s2cp_reconnect_step_recovery(&fsm, 12000ULL, &should_retry, &exhausted);
    CHECK(!should_retry && !exhausted, "retry debounced before 2.5s delay");
    s2cp_reconnect_step_recovery(&fsm, 12500ULL, &should_retry, &exhausted);
    CHECK(should_retry && !exhausted && fsm.attempt_count == 2u, "recovery attempt 2");

    /* Attempt 2 succeeds -> resumes CONNECTED without teardown */
    s2cp_reconnect_on_connected(&fsm, 13000ULL);
    CHECK(fsm.state == S2CP_RECON_CONNECTED && !fsm.clean_teardown_done && fsm.attempt_count == 0u,
          "attempt 2 recovery resumes CONNECTED without teardown");

    /* 2. Exhausted retries -> clean teardown + preserved bookmark + AlreadyInLobby + >25s loading guard */
    CHECK(s2cp_reconnect_on_unexpected_disconnect(&fsm, 20000ULL) == S2CP_RECON_TRANSIENT_RECOVERY,
          "second drop enters TRANSIENT_RECOVERY");
    for (uint32_t a = 0u; a < 3u; ++a) {
        s2cp_reconnect_step_recovery(&fsm, 20000ULL + a * 2500ULL, &should_retry, &exhausted);
        CHECK(should_retry && !exhausted, "retry step within max_attempts=3");
    }
    s2cp_reconnect_step_recovery(&fsm, 27500ULL, &should_retry, &exhausted);
    CHECK(!should_retry && exhausted && fsm.state == S2CP_RECON_CLEAN_MENU_REJOIN_READY,
          "exhausted retries transition to CLEAN_MENU_REJOIN_READY");
    CHECK(fsm.bookmark.valid && fsm.bookmark.host_steam_id == 76561198000000001ULL &&
          strcmp(fsm.bookmark.backend_lobby_id, "lobby-abc") == 0 &&
          strcmp(fsm.bookmark.lobby_password, "secret") == 0,
          "rejoin bookmark preserved after clean teardown");

    CHECK(s2cp_reconnect_begin_manual_rejoin(&fsm, 30000ULL) && fsm.state == S2CP_RECON_REJOINING,
          "manual rejoin transitions to REJOINING");
    CHECK(s2cp_reconnect_on_already_in_lobby(&fsm), "AlreadyInLobby clear-and-retry allowed once");
    CHECK(!s2cp_reconnect_on_already_in_lobby(&fsm), "AlreadyInLobby bounded to single retry");

    s2cp_reconnect_on_loading_screen_show(&fsm, 40000ULL);
    CHECK(!s2cp_reconnect_is_loading_timed_out(&fsm, 64999ULL),
          "loading screen timeout does not trip before 25s");
    CHECK(s2cp_reconnect_is_loading_timed_out(&fsm, 65000ULL),
          "loading screen safety timeout trips at >25s during REJOINING");
    s2cp_reconnect_on_loading_screen_hide(&fsm);
    CHECK(!s2cp_reconnect_is_loading_timed_out(&fsm, 70000ULL), "hiding loading screen clears timeout");

    /* 3. Host grace slot + rebind + 6-modifier-slot resync snapshot */
    s2cp_peer_table_t host_peers;
    s2cp_peer_table_init(&host_peers);
    s2cp_peer_slot_t *host_cli = s2cp_peer_table_upsert_active(
        &host_peers, 3, 76561198000000099ULL, 0xBEEF1234ULL, 0xDEAD5678ULL, 10000ULL);
    CHECK(host_cli != NULL, "host registers peer conn=3");
    CHECK(s2cp_peer_table_enter_grace(&host_peers, 3, 20000ULL, 90000ULL),
          "host places disconnected peer in S2CP_PEER_GRACE");
    s2cp_peer_slot_t *rejoined = s2cp_peer_table_rebind(
        &host_peers, 0xBEEF1234ULL, 0ULL, 76561198000000099ULL, 9, 31000ULL);
    CHECK(rejoined == host_cli && rejoined->state == S2CP_PEER_ACTIVE && rejoined->net_conn_id == 9,
          "host rebinds returning peer to new conn_id=9");

    s2cp_frame_t snap_tx, snap_rx;
    uint8_t wire[S2CP_MAX_FRAME_SIZE];
    size_t wire_len = 0u;
    memset(&snap_tx, 0, sizeof(snap_tx));
    snap_tx.msg_type = S2CP_MSG_RESYNC;
    snap_tx.body.resync.op = S2CP_RESYNC_OP_SNAPSHOT;
    snap_tx.body.resync.difficulty_slot_count = 6u;
    snap_tx.body.resync.flags = S2CP_RESYNC_FLAG_SUSPEND_TRIGGERS;
    snap_tx.body.resync.level_seed = 0x777001u;
    snap_tx.body.resync.last_event_seq = 12u;
    snap_tx.body.resync.active_mod_mask_lo = (1ULL << 0) | (1ULL << 2) | (1ULL << 4) | (1ULL << 57) | (1ULL << 59);
    snap_tx.body.resync.active_mod_mask_hi = (1ULL << 4); /* Quiet Sector (269) = 6th slot */
    snap_tx.body.resync.kill_count_total = 4219u;
    CHECK(s2cp_encode_frame(&snap_tx, wire, sizeof(wire), &wire_len) == S2CP_OK &&
          wire_len == 76u &&
          s2cp_decode_frame(wire, wire_len, &snap_rx) == S2CP_OK,
          "host->client 6-modifier-slot resync snapshot roundtrips");
    CHECK(snap_rx.body.resync.difficulty_slot_count == 6u &&
          snap_rx.body.resync.active_mod_mask_lo == snap_tx.body.resync.active_mod_mask_lo &&
          (snap_rx.body.resync.active_mod_mask_hi & (1ULL << 4)) != 0ULL &&
          snap_rx.body.resync.kill_count_total == 4219u,
          "6 modifier slots + Quiet Sector + kill_count_total preserved across rejoin resync");

    /* 4. Intentional leave clears bookmark & bypasses grace */
    s2cp_reconnect_on_intentional_leave(&fsm);
    CHECK(!fsm.bookmark.valid && fsm.intentional_leave && fsm.state == S2CP_RECON_IDLE,
          "intentional leave clears bookmark and resets FSM to IDLE");
    CHECK(s2cp_reconnect_on_unexpected_disconnect(&fsm, 80000ULL) == S2CP_RECON_IDLE,
          "disconnect after intentional leave stays IDLE (no recovery/grace)");
    CHECK(!s2cp_reconnect_begin_manual_rejoin(&fsm, 81000ULL),
          "manual rejoin disallowed after intentional leave cleared bookmark");
}

static void test_m4_gate2_regressions(void) {
    s2cp_config_t cfg;
    s2cp_config_set_defaults(&cfg);

    /* 1. AlreadyInLobby bounded retry: on_connect_begin must NOT reset already_in_lobby_retried; on_connected resets it */
    s2cp_reconnect_fsm_t fsm;
    s2cp_reconnect_fsm_init(&fsm, &cfg);
    s2cp_reconnect_bookmark_save(&fsm, false, 76561198000000010ULL, 0x998877ULL,
                                 "lobby-gate2", "pw", NULL, 0xCAFE0001ULL, 1000ULL);
    CHECK(s2cp_reconnect_begin_manual_rejoin(&fsm, 1100ULL), "begin manual rejoin for AlreadyInLobby test");
    CHECK(s2cp_reconnect_on_already_in_lobby(&fsm) && fsm.already_in_lobby_retried,
          "first AlreadyInLobby allowed once and arms flag");
    s2cp_reconnect_on_connect_begin(&fsm, 1200ULL);
    CHECK(fsm.already_in_lobby_retried,
          "on_connect_begin does NOT reset already_in_lobby_retried");
    CHECK(!s2cp_reconnect_on_already_in_lobby(&fsm),
          "second AlreadyInLobby after on_connect_begin returns false (no infinite loop)");
    s2cp_reconnect_on_connected(&fsm, 2000ULL);
    CHECK(!fsm.already_in_lobby_retried,
          "on_connected resets already_in_lobby_retried for future sessions");
    CHECK(s2cp_reconnect_on_already_in_lobby(&fsm),
          "AlreadyInLobby allowed once again in a subsequent session after on_connected");

    /* 2. Unexpected disconnect state guard: never enters TRANSIENT_RECOVERY from IDLE or CLEAN_MENU_REJOIN_READY */
    s2cp_reconnect_fsm_t guard_fsm;
    s2cp_reconnect_fsm_init(&guard_fsm, &cfg);
    guard_fsm.mp_connect_pending = true;
    CHECK(guard_fsm.state == S2CP_RECON_IDLE, "guard FSM starts IDLE");
    CHECK(s2cp_reconnect_on_unexpected_disconnect(&guard_fsm, 5000ULL) == S2CP_RECON_IDLE &&
          !guard_fsm.mp_connect_pending,
          "unexpected disconnect from IDLE does NOT enter TRANSIENT_RECOVERY");

    guard_fsm.state = S2CP_RECON_CLEAN_MENU_REJOIN_READY;
    guard_fsm.mp_connect_pending = true;
    CHECK(s2cp_reconnect_on_unexpected_disconnect(&guard_fsm, 6000ULL) == S2CP_RECON_CLEAN_MENU_REJOIN_READY &&
          !guard_fsm.mp_connect_pending,
          "unexpected disconnect from CLEAN_MENU_REJOIN_READY does NOT enter TRANSIENT_RECOVERY");

    /* 3. s2cp_peer_table_rebind slot deduplication & 20-cycle non-exhaustion */
    s2cp_peer_table_t pt;
    s2cp_peer_table_init(&pt);
    for (int i = 0; i < (int)(S2CP_MAX_PEERS - 2u); ++i) {
        s2cp_peer_slot_t *other = s2cp_peer_table_upsert_active(
            &pt, 100 + i, 76561198000000100ULL + (uint64_t)i,
            0xD000ULL + (uint64_t)i, 0xE000ULL + (uint64_t)i, 1000ULL);
        CHECK(other != NULL, "fill 6 background active peers");
    }
    int32_t cur_conn = 200;
    s2cp_peer_slot_t *target = s2cp_peer_table_upsert_active(
        &pt, cur_conn, 76561198000000999ULL, 0xF00DULL, 0xF00EULL, 1000ULL);
    CHECK(target != NULL && s2cp_peer_table_active_count(&pt) == 7u,
          "7th active peer registered leaving 1 free slot for transient connect");

    for (int cycle = 0; cycle < 20; ++cycle) {
        uint64_t now = 10000ULL + (uint64_t)cycle * 1000ULL;
        int32_t new_conn = 300 + cycle;
        CHECK(s2cp_peer_table_enter_grace(&pt, cur_conn, now, 90000ULL),
              "disconnect places target peer in S2CP_PEER_GRACE");
        s2cp_peer_slot_t *tmp_slot = s2cp_peer_table_upsert_active(
            &pt, new_conn, 0ULL, 0ULL, 0ULL, now + 100ULL);
        CHECK(tmp_slot != NULL && tmp_slot != target && tmp_slot->state == S2CP_PEER_ACTIVE,
              "temporary zero-GUID slot allocated for new_conn_id");
        s2cp_peer_slot_t *rebound = s2cp_peer_table_rebind(
            &pt, 0xF00DULL, 0xF00EULL, 76561198000000999ULL, new_conn, now + 200ULL);
        CHECK(rebound == target && rebound->state == S2CP_PEER_ACTIVE && rebound->net_conn_id == new_conn,
              "rebind restores original target slot to ACTIVE with new_conn_id");
        CHECK(tmp_slot->state == S2CP_PEER_EMPTY && tmp_slot->net_conn_id == -1,
              "rebind clears temporary zero-GUID slot to S2CP_PEER_EMPTY");
        size_t conn_matches = 0u;
        for (size_t s = 0u; s < S2CP_MAX_PEERS; ++s) {
            if (pt.peers[s].state != (uint8_t)S2CP_PEER_EMPTY &&
                pt.peers[s].net_conn_id == new_conn) {
                conn_matches++;
            }
        }
        CHECK(conn_matches == 1u && s2cp_peer_table_active_count(&pt) == 7u &&
              !s2cp_peer_table_has_grace_peers(&pt),
              "exactly one slot holds new_conn_id and S2CP_MAX_PEERS=8 is never exhausted");
        cur_conn = new_conn;
    }

    /* 4. kill_count_total preserved in S2CP_MSG_RESYNC (op=2) snapshot round-trip */
    s2cp_frame_t kf_tx, kf_rx;
    uint8_t kwire[S2CP_MAX_FRAME_SIZE];
    size_t kwire_len = 0u;
    memset(&kf_tx, 0, sizeof(kf_tx));
    kf_tx.msg_type = S2CP_MSG_RESYNC;
    kf_tx.body.resync.op = S2CP_RESYNC_OP_SNAPSHOT;
    kf_tx.body.resync.kill_count_total = 0x12345678u;
    CHECK(s2cp_encode_frame(&kf_tx, kwire, sizeof(kwire), &kwire_len) == S2CP_OK &&
          kwire_len == 76u &&
          s2cp_decode_frame(kwire, kwire_len, &kf_rx) == S2CP_OK &&
          kf_rx.body.resync.op == S2CP_RESYNC_OP_SNAPSHOT &&
          kf_rx.body.resync.kill_count_total == 0x12345678u,
          "kill_count_total preserved in 76B S2CP_MSG_RESYNC (op=2) snapshot");
}

static void test_m1_chest_protocol_minimap_desync_and_director(void) {
    /* 1. S2CP_MSG_CHEST_EVENT (16B payload -> 32B frame) encode/decode round-trip */
    uint8_t wire[S2CP_MAX_FRAME_SIZE];
    size_t wire_len = 0u;
    s2cp_frame_t tx, rx;
    memset(&tx, 0, sizeof(tx));
    tx.msg_type = S2CP_MSG_CHEST_EVENT;
    tx.flags = 0x01u;
    tx.body.chest_event.chest_key = 0x9876543210ABCDEFULL;
    tx.body.chest_event.kind = S2CP_CHEST_MIMIC;
    tx.body.chest_event.variant = 2u;
    tx.body.chest_event.flags = S2CP_CHEST_FLAG_SQUAD_GRANT | S2CP_CHEST_FLAG_LOCK_CHEST;
    tx.body.chest_event.opener_entity_id = 4242u;

    CHECK(s2cp_encode_frame(&tx, wire, sizeof(wire), &wire_len) == S2CP_OK,
          "encode S2CP_MSG_CHEST_EVENT");
    CHECK(wire_len == S2CP_HEADER_SIZE + 16u + S2CP_TRAILER_SIZE && wire_len == 32u,
          "S2CP_MSG_CHEST_EVENT exact wire length 32B");
    CHECK(s2cp_decode_frame(wire, wire_len, &rx) == S2CP_OK,
          "decode S2CP_MSG_CHEST_EVENT");
    CHECK(rx.msg_type == S2CP_MSG_CHEST_EVENT &&
          rx.body.chest_event.chest_key == 0x9876543210ABCDEFULL &&
          rx.body.chest_event.kind == S2CP_CHEST_MIMIC &&
          rx.body.chest_event.variant == 2u &&
          rx.body.chest_event.flags == (S2CP_CHEST_FLAG_SQUAD_GRANT | S2CP_CHEST_FLAG_LOCK_CHEST) &&
          rx.body.chest_event.opener_entity_id == 4242u,
          "S2CP_MSG_CHEST_EVENT payload fields roundtrip exactly");

    tx.body.chest_event.kind = 0u;
    CHECK(s2cp_encode_frame(&tx, wire, sizeof(wire), &wire_len) == S2CP_ERR_INVALID_ARG,
          "encode rejects invalid chest kind 0");
    tx.body.chest_event.kind = 3u;
    CHECK(s2cp_encode_frame(&tx, wire, sizeof(wire), &wire_len) == S2CP_ERR_INVALID_ARG,
          "encode rejects invalid chest kind 3");

    /* 2. Authoritative desync check (ignores FPS tick skew & volatile state_hash64) */
    s2cp_state_checksum_t local_cs = {
        .tick = 1781u,
        .level_seed = 0x55AA1122u,
        .player_count = 2u,
        .flags = 0u,
        .last_event_seq = 3u,
        .state_hash64 = 0x1111222233334444ULL
    };
    s2cp_state_checksum_t remote_cs = local_cs;
    remote_cs.tick = 5226u; /* large FPS drift (3445 ticks) */
    remote_cs.state_hash64 = 0x9999AAAABBBBCCCCULL;
    CHECK(!s2cp_is_authoritative_mismatch(&local_cs, &remote_cs),
          "authoritative mismatch ignores pure FPS tick skew when seed/players/seq match");
    CHECK(!s2cp_is_authoritative_resync_mismatch(&local_cs, &remote_cs, 0xAULL, 0xBULL, 0xAULL, 0xBULL),
          "authoritative resync mismatch passes when mod masks also match");

    remote_cs.level_seed ^= 1u;
    CHECK(s2cp_is_authoritative_mismatch(&local_cs, &remote_cs),
          "authoritative mismatch catches level_seed divergence");
    remote_cs.level_seed = local_cs.level_seed;

    remote_cs.player_count = 1u;
    CHECK(s2cp_is_authoritative_mismatch(&local_cs, &remote_cs),
          "authoritative mismatch catches player_count divergence");
    remote_cs.player_count = local_cs.player_count;

    remote_cs.last_event_seq = 4u;
    CHECK(s2cp_is_authoritative_mismatch(&local_cs, &remote_cs),
          "authoritative mismatch catches last_event_seq divergence");
    remote_cs.last_event_seq = local_cs.last_event_seq;

    CHECK(s2cp_is_authoritative_resync_mismatch(&local_cs, &remote_cs, 0xAULL, 0xBULL, 0xCULL, 0xBULL),
          "authoritative resync mismatch catches active_mod_mask divergence");

    /* 3. Minimap North-lock local-position projection invariance */
    s2cp_minimap_vec3_t player_pos = { 34.5f, 0.0f, -18.25f };
    s2cp_minimap_vec3_t map_scale = { 2.0f, 1.0f, 2.0f };
    s2cp_minimap_vec3_t ref_pos = s2cp_minimap_north_local_pos(player_pos, map_scale, 0.0f, true, true);
    static const float kTestYaws[5] = { 0.0f, 45.0f, 137.5f, -90.0f, 270.0f };
    for (size_t i = 0u; i < 5u; ++i) {
        s2cp_minimap_vec3_t locked = s2cp_minimap_north_local_pos(player_pos, map_scale, kTestYaws[i], true, true);
        CHECK(fabsf(locked.x - ref_pos.x) < 1e-5f &&
              fabsf(locked.y - ref_pos.y) < 1e-5f &&
              fabsf(locked.z - ref_pos.z) < 1e-5f,
              "minimap north-lock localPosition invariant across arbitrary parentRotY");
    }
    s2cp_minimap_vec3_t unlocked_90 = s2cp_minimap_north_local_pos((s2cp_minimap_vec3_t){0.0f, 0.0f, -10.0f},
                                                                   (s2cp_minimap_vec3_t){1.0f, 1.0f, 1.0f},
                                                                   -90.0f, false, true);
    /* -playerPos = (0,0,+10), Euler(0, -(-90), 0) = Euler(0, +90, 0) -> (+10, 0, 0) */
    CHECK(fabsf(unlocked_90.x - 10.0f) < 1e-4f && fabsf(unlocked_90.z) < 1e-4f,
          "unlocked minimap preserves Quaternion.Euler(0, -parentRotY, 0) projection");

    /* 4. Bounded EVENT_REPLAY backoff (5s -> 10s -> 20s, max 3 bursts per gap) */
    s2cp_replay_backoff_t rb;
    s2cp_replay_backoff_reset(&rb);
    uint32_t d_ms = 0u;
    CHECK(!s2cp_replay_backoff_allow(&rb, 2u, 2u, 1000ULL, &d_ms), "caught-up seq skips replay");
    CHECK(s2cp_replay_backoff_allow(&rb, 1u, 3u, 1000ULL, &d_ms) && d_ms == 5000u,
          "replay burst 1 allowed with 5000ms backoff");
    CHECK(!s2cp_replay_backoff_allow(&rb, 1u, 3u, 5999ULL, &d_ms), "replay debounced before 5000ms");
    CHECK(s2cp_replay_backoff_allow(&rb, 1u, 3u, 6000ULL, &d_ms) && d_ms == 10000u,
          "replay burst 2 allowed with 10000ms backoff");
    CHECK(s2cp_replay_backoff_allow(&rb, 1u, 3u, 16000ULL, &d_ms) && d_ms == 20000u,
          "replay burst 3 allowed with 20000ms backoff");
    CHECK(!s2cp_replay_backoff_allow(&rb, 1u, 3u, 100000ULL, &d_ms),
          "replay burst 4 capped after 3 identical bursts");
    CHECK(s2cp_replay_backoff_allow(&rb, 2u, 4u, 100000ULL, &d_ms) && d_ms == 5000u,
          "new gap resets replay burst budget");

    /* 5. ChestDirector deterministic classification, single-trigger Mimic, per-player & squad Buffs */
    uint64_t k1 = s2cp_chest_compute_key(451722301u, 12.1f, -4.2f);
    uint64_t k2 = s2cp_chest_compute_key(451722301u, 12.2f, -4.1f); /* same 0.5m quantized cell (24, -8) */
    uint64_t k3 = s2cp_chest_compute_key(451722301u, 20.0f, -4.0f);
    uint64_t k_bonus = s2cp_chest_compute_key(817440341u, 12.1f, -4.2f);
    CHECK(k1 != 0ULL && k1 == k2 && k1 != k3 && k1 != k_bonus,
          "chest_key quantizes 0.5m grid deterministically and distinguishes cfg_id/pos");

    s2cp_chest_director_t cd;
    s2cp_chest_director_reset(&cd, 0x777001u, 35u);
    uint64_t mimic_key = 0ULL;
    uint64_t buff_key = 0ULL;
    for (uint32_t i = 0u; i < 64u && (mimic_key == 0ULL || buff_key == 0ULL); ++i) {
        uint64_t key = s2cp_chest_compute_key(451722301u, (float)i * 3.0f, (float)i * -2.0f);
        uint8_t var = 0u;
        s2cp_chest_kind_t kind = s2cp_chest_classify(&cd, key, &var);
        if (kind == S2CP_CHEST_MIMIC && mimic_key == 0ULL) {
            CHECK(var < S2CP_CHEST_MIMIC_COUNT, "mimic variant in 0..2");
            mimic_key = key;
        } else if (kind == S2CP_CHEST_BUFF_STAT && buff_key == 0ULL) {
            CHECK(var < S2CP_CHEST_BUFF_COUNT, "buff variant in 0..9");
            buff_key = key;
        }
    }
    CHECK(mimic_key != 0ULL && buff_key != 0ULL, "35% roll produces both MIMIC and BUFF_STAT chests");

    /* Strict single-trigger Mimic across 4 co-op players */
    uint8_t mvar1 = 99u, mvar2 = 99u;
    CHECK(!s2cp_chest_is_mimic_triggered(&cd, mimic_key), "mimic initially untriggered");
    CHECK(s2cp_chest_try_trigger_mimic(&cd, mimic_key, &mvar1) && mvar1 < S2CP_CHEST_MIMIC_COUNT,
          "1st player triggers mimic chest once");
    CHECK(s2cp_chest_is_mimic_triggered(&cd, mimic_key), "mimic marked triggered");
    for (int p = 2; p <= 4; ++p) {
        CHECK(!s2cp_chest_try_trigger_mimic(&cd, mimic_key, &mvar2),
              "2nd/3rd/4th players blocked from re-triggering mimic");
    }
    CHECK(!s2cp_chest_try_claim_buff(&cd, mimic_key, 101u, &mvar2),
          "mimic chest never grants buff");

    /* Remote mimic lock prevents local trigger */
    uint64_t remote_mimic = s2cp_chest_compute_key(451722301u, 99.0f, 99.0f);
    s2cp_chest_mark_mimic_remote(&cd, remote_mimic, 1u);
    CHECK(s2cp_chest_is_mimic_triggered(&cd, remote_mimic) &&
          !s2cp_chest_try_trigger_mimic(&cd, remote_mimic, &mvar2),
          "remote mimic lock prevents duplicate local trigger");

    /* Per-player buff claim tracking (claimed_entity_ids[8], zero double-claim) */
    uint8_t bvar = 99u;
    uint32_t players[4] = { 101u, 102u, 103u, 104u };
    for (size_t i = 0u; i < 4u; ++i) {
        CHECK(!s2cp_chest_is_buff_claimed(&cd, buff_key, players[i]), "player not yet claimed");
        CHECK(s2cp_chest_try_claim_buff(&cd, buff_key, players[i], &bvar) && bvar < S2CP_CHEST_BUFF_COUNT,
              "each co-op player can claim buff chest once");
        CHECK(s2cp_chest_is_buff_claimed(&cd, buff_key, players[i]), "player marked claimed");
        CHECK(!s2cp_chest_try_claim_buff(&cd, buff_key, players[i], &bvar),
              "same player cannot double-claim buff chest");
    }
    CHECK(!s2cp_chest_try_claim_buff(&cd, buff_key, 0u, &bvar), "entity_id 0 rejected");
    CHECK(!s2cp_chest_try_trigger_mimic(&cd, buff_key, &bvar), "buff chest cannot trigger mimic");

    /* Squad grant on Bonus | Data Chest (0_0_817440341) */
    s2cp_chest_director_t cd0;
    s2cp_chest_director_reset(&cd0, 0x12345u, 0u); /* 0% mimic => always BUFF_STAT */
    uint64_t squad_key = s2cp_chest_compute_key(817440341u, 15.0f, 25.0f);
    uint32_t squad_ids[4] = { 201u, 202u, 203u, 204u };
    CHECK(s2cp_chest_try_claim_squad_buff(&cd0, squad_key, squad_ids, 4u, &bvar),
          "squad buff chest grants once for all living players");
    CHECK(!s2cp_chest_try_claim_squad_buff(&cd0, squad_key, squad_ids, 4u, &bvar),
          "squad buff chest cannot trigger a second time");
    for (size_t i = 0u; i < 4u; ++i) {
        CHECK(s2cp_chest_is_buff_claimed(&cd0, squad_key, squad_ids[i]) &&
              !s2cp_chest_try_claim_buff(&cd0, squad_key, squad_ids[i], &bvar),
              "squad members marked claimed so individual re-claim blocked");
    }

    /* Reset on new floor seed clears previous triggers/claims */
    s2cp_chest_director_reset(&cd, 0x888002u, 35u);
    CHECK(!s2cp_chest_is_mimic_triggered(&cd, mimic_key) &&
          !s2cp_chest_is_buff_claimed(&cd, buff_key, 101u),
          "chest_director_reset clears floor chest state");
}

int main(void) {
    test_config_ini();
    test_protocol_wire_and_handshake();
    test_p2p_stall_and_retry_policy();
    test_keepalive_transient_filter();
    test_deferred_queue_out_of_order_and_overflow();
    test_minimap_and_desync_checksum();
    test_dynamic_depot_tree_hash_and_wire_size();
    test_r6_rtt_peer_table_antireplay_and_n6_filter();
    test_r7_reconnect_fsm_grace_and_resync();
    test_m4_gate2_regressions();
    test_m1_chest_protocol_minimap_desync_and_director();

    if (g_failures == 0) {
        printf("[PASS] test_netcode_sim: all assertions passed.\n");
        return 0;
    }
    fprintf(stderr, "[FAIL] test_netcode_sim: %d assertion(s) failed.\n", g_failures);
    return 1;
}
