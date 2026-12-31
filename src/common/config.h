#ifndef S2CP_CONFIG_H
#define S2CP_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct s2cp_config {
    bool     enable_netcode_fixes;
    float    no_message_timeout_sec;
    float    connect_attempt_timeout_sec;
    float    relay_ready_timeout_sec;
    uint32_t max_connect_retries;
    float    verification_grace_sec;
    float    heartbeat_interval_sec;
    uint32_t keepalive_transient_threshold;
    uint32_t keepalive_window_ms;
    bool     lock_minimap_north;
    bool     enable_event_director;
    float    event_interval_sec;
    float    chaos_event_interval_sec;
    bool     unlock_all_modifiers_in_lobby;
    float    chaos_scale;
    float    event_entry_delay_sec;
    uint32_t mimic_chest_chance_pct;
    int32_t  log_level;
    /* R6/R7 Netcode hardening & reconnect/rejoin fields */
    uint32_t reliable_resend_min_ms;
    float    reliable_failure_timeout_sec;
    uint32_t defer_timeout_ms;
    float    reconnect_grace_sec;
    uint32_t auto_reconnect_attempts;
    float    auto_reconnect_delay_sec;
    float    loading_screen_safety_timeout_sec;
    /* v1.4.3 gameplay balance & HUD options */
    bool     vanilla_balance;
    float    upgrade_kit_drop_scale;
    float    elite_power_scale;
    bool     fix_shield_drone_plating;
    bool     hud_banner_right;
    /* v1.5.0 Rival Squad (Modifier 270) options */
    bool     enable_rival_squad;
    float    rival_squad_interval_sec;
} s2cp_config_t;

void s2cp_config_set_defaults(s2cp_config_t *cfg);
void s2cp_config_sanitize(s2cp_config_t *cfg);
bool s2cp_config_parse_string(s2cp_config_t *cfg, const char *ini_text, size_t len);
bool s2cp_config_load_file(s2cp_config_t *cfg, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_CONFIG_H */
