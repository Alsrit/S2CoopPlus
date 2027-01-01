#ifndef S2CP_CONFIG_SCHEMA_H
#define S2CP_CONFIG_SCHEMA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config.h"
#include "protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define S2CP_CFG_PARAM_COUNT 32u

typedef enum s2cp_session_mode {
    S2CP_SESSION_MAIN_MENU = 0,     /* Solo / Main Menu (not in MP lobby, not in active run) */
    S2CP_SESSION_LOBBY_HOST = 1,    /* Multiplayer Squad/Lobby pre-run, local player is host/leader */
    S2CP_SESSION_LOBBY_CLIENT = 2,  /* Multiplayer Squad/Lobby pre-run, connected to host */
    S2CP_SESSION_IN_RUN_SOLO = 3,   /* Active singleplayer run */
    S2CP_SESSION_IN_RUN_HOST = 4,   /* Active multiplayer run, local player is host */
    S2CP_SESSION_IN_RUN_CLIENT = 5  /* Active multiplayer run, connected to host */
} s2cp_session_mode_t;

typedef enum s2cp_cfg_type {
    S2CP_CFG_TYPE_BOOL = 0,
    S2CP_CFG_TYPE_U32,
    S2CP_CFG_TYPE_I32_ENUM,    /* LogLevel: 0..3 */
    S2CP_CFG_TYPE_F32,
    S2CP_CFG_TYPE_BANNER_ENUM  /* HudBannerPosition: right(1) / top(0) */
} s2cp_cfg_type_t;

typedef enum s2cp_cfg_category {
    S2CP_CFG_CAT_NETCODE = 0,
    S2CP_CFG_CAT_GAMEPLAY,
    S2CP_CFG_CAT_DIAGNOSTICS,
    S2CP_CFG_CAT_COUNT
} s2cp_cfg_category_t;

typedef struct s2cp_cfg_param_desc {
    const char         *ini_key;
    const char         *section;
    s2cp_cfg_category_t category;
    s2cp_cfg_type_t     type;
    size_t              offset;
    double              min_val;
    double              max_val;
    double              step_fine;
    double              step_coarse;
    bool                requires_restart;
    bool                host_authoritative;
    const char         *label_en;
    const char         *label_ru;
    const char         *desc_en;
    const char         *desc_ru;
} s2cp_cfg_param_desc_t;

size_t s2cp_config_param_count(void);
const s2cp_cfg_param_desc_t *s2cp_config_param_desc(size_t index);
int s2cp_config_find_param(const char *ini_key);
const char *s2cp_config_category_name(s2cp_cfg_category_t cat, bool ru);

bool s2cp_config_format_param_value(const s2cp_config_t *cfg,
                                    size_t index,
                                    char *out,
                                    size_t cap);

bool s2cp_config_format_param_display(const s2cp_config_t *cfg,
                                      size_t index,
                                      bool ru,
                                      char *out,
                                      size_t cap);

bool s2cp_config_set_param_from_string(s2cp_config_t *cfg,
                                       size_t index,
                                       const char *raw_val,
                                       bool *out_clamped);

bool s2cp_config_step_param(s2cp_config_t *cfg,
                            size_t index,
                            int direction,
                            bool coarse);

bool s2cp_config_set_param_normalized(s2cp_config_t *cfg,
                                      size_t index,
                                      float t_0_to_1);

float s2cp_config_get_param_normalized(const s2cp_config_t *cfg, size_t index);

bool s2cp_config_equals(const s2cp_config_t *a, const s2cp_config_t *b);

bool s2cp_config_editable_equals(const s2cp_config_t *a,
                                 const s2cp_config_t *b,
                                 s2cp_session_mode_t mode);

bool s2cp_config_is_param_editable(size_t index, s2cp_session_mode_t mode);

void s2cp_config_extract_sync(const s2cp_config_t *cfg,
                              uint16_t seq,
                              s2cp_config_sync_t *out_sync);

void s2cp_config_apply_host_gameplay(s2cp_config_t *dst,
                                     const s2cp_config_sync_t *src);

void s2cp_config_copy_host_gameplay(s2cp_config_t *dst,
                                    const s2cp_config_t *host_src);

void s2cp_config_save_local_preserving_host(s2cp_config_t *dst,
                                            const s2cp_config_t *local_base,
                                            const s2cp_config_t *draft,
                                            s2cp_session_mode_t mode);

bool s2cp_config_needs_restart(const s2cp_config_t *startup_cfg,
                               const s2cp_config_t *active_cfg);

bool s2cp_config_serialize_ini(const s2cp_config_t *cfg,
                               const char *existing_ini,
                               size_t existing_len,
                               char *out_buf,
                               size_t out_cap,
                               size_t *out_len);

bool s2cp_config_save_file(const s2cp_config_t *cfg, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_CONFIG_SCHEMA_H */
