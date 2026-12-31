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
    bool     unlock_all_modifiers_in_lobby;
    float    chaos_scale;
    int32_t  log_level;
} s2cp_config_t;

void s2cp_config_set_defaults(s2cp_config_t *cfg);
void s2cp_config_sanitize(s2cp_config_t *cfg);
bool s2cp_config_parse_string(s2cp_config_t *cfg, const char *ini_text, size_t len);
bool s2cp_config_load_file(s2cp_config_t *cfg, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_CONFIG_H */
