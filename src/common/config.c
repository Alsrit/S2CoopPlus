#include "config.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool s2cp_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

static char s2cp_ascii_tolower(char c) {
    if (c >= 'A' && c <= 'Z') {
        return (char)(c + ('a' - 'A'));
    }
    return c;
}

static int s2cp_ascii_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        char ca = s2cp_ascii_tolower(*a);
        char cb = s2cp_ascii_tolower(*b);
        if (ca != cb) {
            return (int)(unsigned char)ca - (int)(unsigned char)cb;
        }
        ++a;
        ++b;
    }
    return (int)(unsigned char)s2cp_ascii_tolower(*a) -
           (int)(unsigned char)s2cp_ascii_tolower(*b);
}

static char *s2cp_trim_span(char *s) {
    while (*s && s2cp_is_space(*s)) {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0u && s2cp_is_space(s[len - 1u])) {
        s[len - 1u] = '\0';
        --len;
    }
    return s;
}

static bool s2cp_parse_bool(const char *val, bool *out) {
    if (!val || !*val) {
        return false;
    }
    if (strcmp(val, "1") == 0 ||
        s2cp_ascii_strcasecmp(val, "true") == 0 ||
        s2cp_ascii_strcasecmp(val, "yes") == 0 ||
        s2cp_ascii_strcasecmp(val, "on") == 0) {
        *out = true;
        return true;
    }
    if (strcmp(val, "0") == 0 ||
        s2cp_ascii_strcasecmp(val, "false") == 0 ||
        s2cp_ascii_strcasecmp(val, "no") == 0 ||
        s2cp_ascii_strcasecmp(val, "off") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static bool s2cp_parse_hud_banner_pos(const char *val, bool *out_right) {
    if (!val || !*val || !out_right) {
        return false;
    }
    if (s2cp_ascii_strcasecmp(val, "right") == 0) {
        *out_right = true;
        return true;
    }
    if (s2cp_ascii_strcasecmp(val, "top") == 0) {
        *out_right = false;
        return true;
    }
    return s2cp_parse_bool(val, out_right);
}

static bool s2cp_parse_float(const char *val, float *out) {
    if (!val || !*val) {
        return false;
    }
    char *end = NULL;
    float parsed = strtof(val, &end);
    if (end == val || !isfinite(parsed)) {
        return false;
    }
    while (*end && s2cp_is_space(*end)) {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }
    *out = parsed;
    return true;
}

static bool s2cp_parse_u32(const char *val, uint32_t *out) {
    if (!val || !*val || *val == '-') {
        return false;
    }
    char *end = NULL;
    unsigned long parsed = strtoul(val, &end, 10);
    if (end == val) {
        return false;
    }
    while (*end && s2cp_is_space(*end)) {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }
    if (parsed > 0xFFFFFFFFUL) {
        parsed = 0xFFFFFFFFUL;
    }
    *out = (uint32_t)parsed;
    return true;
}

static bool s2cp_parse_i32(const char *val, int32_t *out) {
    if (!val || !*val) {
        return false;
    }
    char *end = NULL;
    long parsed = strtol(val, &end, 10);
    if (end == val) {
        return false;
    }
    while (*end && s2cp_is_space(*end)) {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }
    if (parsed < -2147483647L - 1L) {
        parsed = -2147483647L - 1L;
    } else if (parsed > 2147483647L) {
        parsed = 2147483647L;
    }
    *out = (int32_t)parsed;
    return true;
}

static float s2cp_clamp_f32(float v, float lo, float hi) {
    if (!isfinite(v)) {
        return lo;
    }
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

void s2cp_config_set_defaults(s2cp_config_t *cfg) {
    if (!cfg) {
        return;
    }
    cfg->enable_netcode_fixes         = true;
    cfg->no_message_timeout_sec       = 15.0f;
    cfg->connect_attempt_timeout_sec  = 15.0f;
    cfg->relay_ready_timeout_sec      = 12.0f;
    cfg->max_connect_retries          = 10u;
    cfg->verification_grace_sec       = 20.0f;
    cfg->heartbeat_interval_sec       = 1.5f;
    cfg->keepalive_transient_threshold = 3u;
    cfg->keepalive_window_ms          = 30000u;
    cfg->lock_minimap_north           = true;
    cfg->enable_event_director        = true;
    cfg->event_interval_sec           = 120.0f;
    cfg->chaos_event_interval_sec     = 60.0f;
    cfg->unlock_all_modifiers_in_lobby = true;
    cfg->chaos_scale                  = 1.0f;
    cfg->event_entry_delay_sec        = 25.0f;
    cfg->mimic_chest_chance_pct       = 35u;
    cfg->log_level                    = 1;
    cfg->reliable_resend_min_ms             = 600u;
    cfg->reliable_failure_timeout_sec       = 45.0f;
    cfg->defer_timeout_ms                   = 10000u;
    cfg->reconnect_grace_sec                = 90.0f;
    cfg->auto_reconnect_attempts            = 3u;
    cfg->auto_reconnect_delay_sec           = 2.5f;
    cfg->loading_screen_safety_timeout_sec  = 25.0f;
    cfg->vanilla_balance                    = false;
    cfg->upgrade_kit_drop_scale             = 0.25f;
    cfg->elite_power_scale                  = 1.0f;
    cfg->fix_shield_drone_plating           = true;
    cfg->hud_banner_right                   = true;
    cfg->enable_rival_squad                 = true;
    cfg->rival_squad_interval_sec           = 300.0f;
}

void s2cp_config_sanitize(s2cp_config_t *cfg) {
    if (!cfg) {
        return;
    }
    cfg->no_message_timeout_sec      = s2cp_clamp_f32(cfg->no_message_timeout_sec, 3.0f, 120.0f);
    cfg->connect_attempt_timeout_sec = s2cp_clamp_f32(cfg->connect_attempt_timeout_sec, 3.0f, 120.0f);
    cfg->relay_ready_timeout_sec     = s2cp_clamp_f32(cfg->relay_ready_timeout_sec, 3.0f, 120.0f);
    cfg->verification_grace_sec      = s2cp_clamp_f32(cfg->verification_grace_sec, 5.0f, 120.0f);
    cfg->heartbeat_interval_sec      = s2cp_clamp_f32(cfg->heartbeat_interval_sec, 0.25f, 10.0f);
    if (cfg->max_connect_retries < 1u) {
        cfg->max_connect_retries = 1u;
    } else if (cfg->max_connect_retries > 30u) {
        cfg->max_connect_retries = 30u;
    }
    if (cfg->keepalive_transient_threshold < 1u) {
        cfg->keepalive_transient_threshold = 1u;
    } else if (cfg->keepalive_transient_threshold > 16u) {
        cfg->keepalive_transient_threshold = 16u;
    }
    if (cfg->keepalive_window_ms < 5000u) {
        cfg->keepalive_window_ms = 5000u;
    } else if (cfg->keepalive_window_ms > 300000u) {
        cfg->keepalive_window_ms = 300000u;
    }
    if (!isfinite(cfg->event_interval_sec)) {
        cfg->event_interval_sec = 120.0f;
    }
    cfg->event_interval_sec = s2cp_clamp_f32(cfg->event_interval_sec, 10.0f, 600.0f);
    if (!isfinite(cfg->chaos_event_interval_sec)) {
        cfg->chaos_event_interval_sec = 60.0f;
    }
    cfg->chaos_event_interval_sec = s2cp_clamp_f32(cfg->chaos_event_interval_sec, 5.0f, 600.0f);
    cfg->chaos_scale = s2cp_clamp_f32(cfg->chaos_scale, 0.25f, 4.0f);
    if (!isfinite(cfg->event_entry_delay_sec)) {
        cfg->event_entry_delay_sec = 25.0f;
    }
    cfg->event_entry_delay_sec = s2cp_clamp_f32(cfg->event_entry_delay_sec, 0.0f, 120.0f);
    if (cfg->mimic_chest_chance_pct > 100u) {
        cfg->mimic_chest_chance_pct = 100u;
    }
    if (cfg->log_level < 0) {
        cfg->log_level = 0;
    } else if (cfg->log_level > 3) {
        cfg->log_level = 3;
    }
    if (cfg->reliable_resend_min_ms < 200u) {
        cfg->reliable_resend_min_ms = 200u;
    } else if (cfg->reliable_resend_min_ms > 5000u) {
        cfg->reliable_resend_min_ms = 5000u;
    }
    cfg->reliable_failure_timeout_sec = s2cp_clamp_f32(cfg->reliable_failure_timeout_sec, 15.0f, 180.0f);
    if (cfg->defer_timeout_ms < 2000u) {
        cfg->defer_timeout_ms = 2000u;
    } else if (cfg->defer_timeout_ms > 60000u) {
        cfg->defer_timeout_ms = 60000u;
    }
    cfg->reconnect_grace_sec = s2cp_clamp_f32(cfg->reconnect_grace_sec, 0.0f, 600.0f);
    if (cfg->auto_reconnect_attempts > 10u) {
        cfg->auto_reconnect_attempts = 10u;
    }
    cfg->auto_reconnect_delay_sec = s2cp_clamp_f32(cfg->auto_reconnect_delay_sec, 0.5f, 15.0f);
    cfg->loading_screen_safety_timeout_sec = s2cp_clamp_f32(cfg->loading_screen_safety_timeout_sec, 5.0f, 120.0f);
    if (!isfinite(cfg->upgrade_kit_drop_scale)) {
        cfg->upgrade_kit_drop_scale = 0.25f;
    }
    cfg->upgrade_kit_drop_scale = s2cp_clamp_f32(cfg->upgrade_kit_drop_scale, 0.0f, 1.0f);
    if (!isfinite(cfg->elite_power_scale)) {
        cfg->elite_power_scale = 1.0f;
    }
    cfg->elite_power_scale = s2cp_clamp_f32(cfg->elite_power_scale, 0.0f, 3.0f);
    if (!isfinite(cfg->rival_squad_interval_sec)) {
        cfg->rival_squad_interval_sec = 300.0f;
    }
    cfg->rival_squad_interval_sec = s2cp_clamp_f32(cfg->rival_squad_interval_sec, 60.0f, 900.0f);
}

static void s2cp_apply_kv(s2cp_config_t *cfg, const char *key, const char *val) {
    if (s2cp_ascii_strcasecmp(key, "EnableNetcodeFixes") == 0) {
        (void)s2cp_parse_bool(val, &cfg->enable_netcode_fixes);
    } else if (s2cp_ascii_strcasecmp(key, "NoMessageTimeoutSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->no_message_timeout_sec);
    } else if (s2cp_ascii_strcasecmp(key, "ConnectAttemptTimeoutSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->connect_attempt_timeout_sec);
    } else if (s2cp_ascii_strcasecmp(key, "RelayReadyTimeoutSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->relay_ready_timeout_sec);
    } else if (s2cp_ascii_strcasecmp(key, "MaxConnectRetries") == 0) {
        (void)s2cp_parse_u32(val, &cfg->max_connect_retries);
    } else if (s2cp_ascii_strcasecmp(key, "VerificationGraceSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->verification_grace_sec);
    } else if (s2cp_ascii_strcasecmp(key, "HeartbeatIntervalSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->heartbeat_interval_sec);
    } else if (s2cp_ascii_strcasecmp(key, "KeepaliveTransientThreshold") == 0) {
        (void)s2cp_parse_u32(val, &cfg->keepalive_transient_threshold);
    } else if (s2cp_ascii_strcasecmp(key, "KeepaliveWindowMs") == 0) {
        (void)s2cp_parse_u32(val, &cfg->keepalive_window_ms);
    } else if (s2cp_ascii_strcasecmp(key, "LockMinimapNorth") == 0) {
        (void)s2cp_parse_bool(val, &cfg->lock_minimap_north);
    } else if (s2cp_ascii_strcasecmp(key, "EnableEventDirector") == 0) {
        (void)s2cp_parse_bool(val, &cfg->enable_event_director);
    } else if (s2cp_ascii_strcasecmp(key, "EventIntervalSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->event_interval_sec);
    } else if (s2cp_ascii_strcasecmp(key, "ChaosEventIntervalSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->chaos_event_interval_sec);
    } else if (s2cp_ascii_strcasecmp(key, "UnlockAllModifiersInLobby") == 0) {
        (void)s2cp_parse_bool(val, &cfg->unlock_all_modifiers_in_lobby);
    } else if (s2cp_ascii_strcasecmp(key, "ChaosScale") == 0) {
        (void)s2cp_parse_float(val, &cfg->chaos_scale);
    } else if (s2cp_ascii_strcasecmp(key, "EventEntryDelaySeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->event_entry_delay_sec);
    } else if (s2cp_ascii_strcasecmp(key, "MimicChestChancePercent") == 0) {
        (void)s2cp_parse_u32(val, &cfg->mimic_chest_chance_pct);
    } else if (s2cp_ascii_strcasecmp(key, "LogLevel") == 0) {
        (void)s2cp_parse_i32(val, &cfg->log_level);
    } else if (s2cp_ascii_strcasecmp(key, "ReliableResendMinMs") == 0) {
        (void)s2cp_parse_u32(val, &cfg->reliable_resend_min_ms);
    } else if (s2cp_ascii_strcasecmp(key, "ReliableFailureTimeoutSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->reliable_failure_timeout_sec);
    } else if (s2cp_ascii_strcasecmp(key, "DeferTimeoutMs") == 0) {
        (void)s2cp_parse_u32(val, &cfg->defer_timeout_ms);
    } else if (s2cp_ascii_strcasecmp(key, "ReconnectGraceSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->reconnect_grace_sec);
    } else if (s2cp_ascii_strcasecmp(key, "AutoReconnectAttempts") == 0) {
        (void)s2cp_parse_u32(val, &cfg->auto_reconnect_attempts);
    } else if (s2cp_ascii_strcasecmp(key, "AutoReconnectDelaySeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->auto_reconnect_delay_sec);
    } else if (s2cp_ascii_strcasecmp(key, "LoadingScreenSafetyTimeoutSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->loading_screen_safety_timeout_sec);
    } else if (s2cp_ascii_strcasecmp(key, "VanillaBalance") == 0) {
        (void)s2cp_parse_bool(val, &cfg->vanilla_balance);
    } else if (s2cp_ascii_strcasecmp(key, "UpgradeKitDropScale") == 0) {
        (void)s2cp_parse_float(val, &cfg->upgrade_kit_drop_scale);
    } else if (s2cp_ascii_strcasecmp(key, "ElitePowerScale") == 0) {
        (void)s2cp_parse_float(val, &cfg->elite_power_scale);
    } else if (s2cp_ascii_strcasecmp(key, "FixShieldDronePlating") == 0) {
        (void)s2cp_parse_bool(val, &cfg->fix_shield_drone_plating);
    } else if (s2cp_ascii_strcasecmp(key, "HudBannerPosition") == 0) {
        (void)s2cp_parse_hud_banner_pos(val, &cfg->hud_banner_right);
    } else if (s2cp_ascii_strcasecmp(key, "EnableRivalSquad") == 0) {
        (void)s2cp_parse_bool(val, &cfg->enable_rival_squad);
    } else if (s2cp_ascii_strcasecmp(key, "RivalSquadIntervalSeconds") == 0) {
        (void)s2cp_parse_float(val, &cfg->rival_squad_interval_sec);
    }
}

bool s2cp_config_parse_string(s2cp_config_t *cfg, const char *ini_text, size_t len) {
    if (!cfg) {
        return false;
    }
    s2cp_config_set_defaults(cfg);
    if (!ini_text || len == 0u) {
        s2cp_config_sanitize(cfg);
        return true;
    }

    char line_buf[512];
    size_t pos = 0u;

    /* Skip UTF-8 BOM if present. */
    if (len >= 3u &&
        (unsigned char)ini_text[0] == 0xEFu &&
        (unsigned char)ini_text[1] == 0xBBu &&
        (unsigned char)ini_text[2] == 0xBFu) {
        pos = 3u;
    }

    while (pos < len) {
        size_t line_start = pos;
        while (pos < len && ini_text[pos] != '\n') {
            ++pos;
        }
        size_t line_len = pos - line_start;
        if (pos < len && ini_text[pos] == '\n') {
            ++pos;
        }
        if (line_len >= sizeof(line_buf)) {
            line_len = sizeof(line_buf) - 1u;
        }
        memcpy(line_buf, ini_text + line_start, line_len);
        line_buf[line_len] = '\0';

        /* Strip inline comments starting with ';' or '#'. */
        for (size_t i = 0u; line_buf[i] != '\0'; ++i) {
            if (line_buf[i] == ';' || line_buf[i] == '#') {
                line_buf[i] = '\0';
                break;
            }
        }

        char *line = s2cp_trim_span(line_buf);
        if (*line == '\0' || *line == '[') {
            continue;
        }

        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        char *key = s2cp_trim_span(line);
        char *val = s2cp_trim_span(eq + 1);
        if (*key != '\0') {
            s2cp_apply_kv(cfg, key, val);
        }
    }

    s2cp_config_sanitize(cfg);
    return true;
}

bool s2cp_config_load_file(s2cp_config_t *cfg, const char *path) {
    if (!cfg) {
        return false;
    }
    s2cp_config_set_defaults(cfg);
    if (!path || !*path) {
        s2cp_config_sanitize(cfg);
        return false;
    }

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        s2cp_config_sanitize(cfg);
        return false;
    }

    /* Read bounded INI up to 64 KiB. */
    char buf[65536];
    size_t nread = fread(buf, 1u, sizeof(buf) - 1u, fp);
    fclose(fp);
    buf[nread] = '\0';

    return s2cp_config_parse_string(cfg, buf, nread);
}
