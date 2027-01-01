#include "config.h"
#include "config_schema.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static bool read_text_file(const char *path, char *buf, size_t cap, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }
    size_t n = fread(buf, 1u, cap - 1u, fp);
    fclose(fp);
    buf[n] = '\0';
    if (out_len) {
        *out_len = n;
    }
    return true;
}

static size_t count_substr(const char *haystack, const char *needle) {
    size_t count = 0u;
    size_t nlen = strlen(needle);
    if (nlen == 0u) {
        return 0u;
    }
    const char *p = haystack;
    while ((p = strstr(p, needle)) != NULL) {
        count++;
        p += nlen;
    }
    return count;
}

static void ascii_toggle_case(const char *src, char *dst, size_t cap) {
    size_t i = 0u;
    for (; src[i] != '\0' && i + 1u < cap; ++i) {
        char c = src[i];
        if ((i & 1u) == 0u) {
            if (c >= 'a' && c <= 'z') {
                c = (char)(c - ('a' - 'A'));
            }
        } else {
            if (c >= 'A' && c <= 'Z') {
                c = (char)(c + ('a' - 'A'));
            }
        }
        dst[i] = c;
    }
    dst[i] = '\0';
}

static void mutate_all_fields(s2cp_config_t *cfg) {
    cfg->enable_netcode_fixes              = false;
    cfg->no_message_timeout_sec            = 42.5f;
    cfg->connect_attempt_timeout_sec       = 27.0f;
    cfg->relay_ready_timeout_sec           = 19.5f;
    cfg->max_connect_retries               = 17u;
    cfg->verification_grace_sec            = 33.0f;
    cfg->heartbeat_interval_sec            = 3.25f;
    cfg->keepalive_transient_threshold     = 7u;
    cfg->keepalive_window_ms               = 90000u;
    cfg->lock_minimap_north                = false;
    cfg->reliable_resend_min_ms            = 1250u;
    cfg->reliable_failure_timeout_sec      = 75.0f;
    cfg->defer_timeout_ms                  = 22000u;
    cfg->reconnect_grace_sec               = 180.0f;
    cfg->auto_reconnect_attempts           = 6u;
    cfg->auto_reconnect_delay_sec          = 5.5f;
    cfg->loading_screen_safety_timeout_sec = 55.0f;

    cfg->enable_event_director             = false;
    cfg->event_interval_sec                = 240.0f;
    cfg->chaos_event_interval_sec          = 95.0f;
    cfg->event_entry_delay_sec             = 12.0f;
    cfg->mimic_chest_chance_pct            = 65u;
    cfg->unlock_all_modifiers_in_lobby     = false;
    cfg->chaos_scale                       = 2.25f;
    cfg->vanilla_balance                   = true;
    cfg->upgrade_kit_drop_scale            = 0.75f;
    cfg->elite_power_scale                 = 2.4f;
    cfg->fix_shield_drone_plating          = false;
    cfg->hud_banner_right                  = false;
    cfg->enable_rival_squad                = false;
    cfg->rival_squad_interval_sec          = 480.0f;

    cfg->log_level                         = 3;
}

static void test_schema_metadata_and_lookup(void) {
    CHECK(s2cp_config_param_count() == 32u, "parameter count == 32");
    CHECK(S2CP_CFG_PARAM_COUNT == 32u, "S2CP_CFG_PARAM_COUNT == 32");
    CHECK(s2cp_config_param_desc(32u) == NULL, "out-of-bounds index 32 returns NULL");
    CHECK(s2cp_config_param_desc(999u) == NULL, "out-of-bounds index 999 returns NULL");

    size_t cat_counts[S2CP_CFG_CAT_COUNT] = {0u, 0u, 0u};

    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
        CHECK(d != NULL, "descriptor non-NULL");
        if (!d) {
            continue;
        }
        CHECK(d->ini_key != NULL && d->ini_key[0] != '\0', "ini_key non-empty");
        CHECK(d->section != NULL && d->section[0] != '\0', "section non-empty");
        CHECK(d->label_en != NULL && d->label_en[0] != '\0', "label_en non-empty");
        CHECK(d->label_ru != NULL && d->label_ru[0] != '\0', "label_ru non-empty");
        CHECK(d->desc_en != NULL && d->desc_en[0] != '\0', "desc_en non-empty");
        CHECK(d->desc_ru != NULL && d->desc_ru[0] != '\0', "desc_ru non-empty");
        CHECK(d->category < S2CP_CFG_CAT_COUNT, "valid category");
        if (d->category < S2CP_CFG_CAT_COUNT) {
            cat_counts[d->category]++;
        }

        CHECK(s2cp_config_find_param(d->ini_key) == (int)i, "exact key lookup matches index");

        char mixed[128];
        ascii_toggle_case(d->ini_key, mixed, sizeof(mixed));
        CHECK(s2cp_config_find_param(mixed) == (int)i, "case-insensitive lookup matches index");

        bool expected_restart =
            (strcmp(d->ini_key, "EnableNetcodeFixes") == 0 ||
             strcmp(d->ini_key, "UnlockAllModifiersInLobby") == 0);
        CHECK(d->requires_restart == expected_restart,
              "requires_restart true only for EnableNetcodeFixes and UnlockAllModifiersInLobby");
    }

    CHECK(cat_counts[S2CP_CFG_CAT_NETCODE] == 17u, "Netcode category has 17 params");
    CHECK(cat_counts[S2CP_CFG_CAT_GAMEPLAY] == 14u, "Gameplay category has 14 params");
    CHECK(cat_counts[S2CP_CFG_CAT_DIAGNOSTICS] == 1u, "Diagnostics category has 1 param");

    CHECK(s2cp_config_find_param(NULL) == -1, "NULL key returns -1");
    CHECK(s2cp_config_find_param("") == -1, "empty key returns -1");
    CHECK(s2cp_config_find_param("NonExistentParam") == -1, "unknown key returns -1");
    CHECK(s2cp_config_find_param("EnableNetcodeFix") == -1, "prefix key returns -1");

    for (int c = 0; c < (int)S2CP_CFG_CAT_COUNT; ++c) {
        const char *en = s2cp_config_category_name((s2cp_cfg_category_t)c, false);
        const char *ru = s2cp_config_category_name((s2cp_cfg_category_t)c, true);
        CHECK(en != NULL && en[0] != '\0', "category EN name non-empty");
        CHECK(ru != NULL && ru[0] != '\0', "category RU name non-empty");
        CHECK(strcmp(en, ru) != 0, "category EN and RU names differ");
    }
    CHECK(strcmp(s2cp_config_category_name(S2CP_CFG_CAT_COUNT, false), "") == 0,
          "invalid category returns empty string");
}

static void test_formatting_and_display(void) {
    s2cp_config_t cfg;
    s2cp_config_set_defaults(&cfg);

    char val[64];
    char disp_en[64];
    char disp_ru[64];

    int idx_fixes = s2cp_config_find_param("EnableNetcodeFixes");
    int idx_retries = s2cp_config_find_param("MaxConnectRetries");
    int idx_msg_to = s2cp_config_find_param("NoMessageTimeoutSeconds");
    int idx_hb = s2cp_config_find_param("HeartbeatIntervalSeconds");
    int idx_drop = s2cp_config_find_param("UpgradeKitDropScale");
    int idx_banner = s2cp_config_find_param("HudBannerPosition");
    int idx_log = s2cp_config_find_param("LogLevel");

    CHECK(idx_fixes >= 0 && idx_retries >= 0 && idx_msg_to >= 0 && idx_hb >= 0 &&
          idx_drop >= 0 && idx_banner >= 0 && idx_log >= 0,
          "required formatting test keys found");

    /* Bool true/false */
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_fixes, val, sizeof(val)) &&
          strcmp(val, "1") == 0, "bool true formats as 1");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_fixes, false, disp_en, sizeof(disp_en)) &&
          strcmp(disp_en, "ON") == 0, "bool true EN display ON");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_fixes, true, disp_ru, sizeof(disp_ru)) &&
          strcmp(disp_ru, "\xD0\x92\xD0\x9A\xD0\x9B") == 0, "bool true RU display VKL");

    cfg.enable_netcode_fixes = false;
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_fixes, val, sizeof(val)) &&
          strcmp(val, "0") == 0, "bool false formats as 0");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_fixes, false, disp_en, sizeof(disp_en)) &&
          strcmp(disp_en, "OFF") == 0, "bool false EN display OFF");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_fixes, true, disp_ru, sizeof(disp_ru)) &&
          strcmp(disp_ru, "\xD0\x92\xD0\xAB\xD0\x9A\xD0\x9B") == 0, "bool false RU display VYKL");

    /* U32 */
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_retries, val, sizeof(val)) &&
          strcmp(val, "10") == 0, "u32 formats cleanly");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_retries, false, disp_en, sizeof(disp_en)) &&
          strcmp(disp_en, "10") == 0, "u32 EN display matches value");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_retries, true, disp_ru, sizeof(disp_ru)) &&
          strcmp(disp_ru, "10") == 0, "u32 RU display matches value");

    /* Floats */
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_msg_to, val, sizeof(val)) &&
          strcmp(val, "15.0") == 0, "float 15.0 trims second trailing zero");
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_hb, val, sizeof(val)) &&
          strcmp(val, "1.5") == 0, "float 1.5 formats as 1.5");
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_drop, val, sizeof(val)) &&
          strcmp(val, "0.25") == 0, "float 0.25 keeps two decimals");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_drop, true, disp_ru, sizeof(disp_ru)) &&
          strcmp(disp_ru, "0.25") == 0, "float display formats as 0.25");

    /* HudBannerPosition */
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_banner, val, sizeof(val)) &&
          strcmp(val, "right") == 0, "banner right value");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_banner, false, disp_en, sizeof(disp_en)) &&
          strcmp(disp_en, "Right") == 0, "banner right EN");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_banner, true, disp_ru, sizeof(disp_ru)) &&
          strcmp(disp_ru, "\xD0\xA1\xD0\xBF\xD1\x80\xD0\xB0\xD0\xB2\xD0\xB0") == 0, "banner right RU");

    cfg.hud_banner_right = false;
    CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_banner, val, sizeof(val)) &&
          strcmp(val, "top") == 0, "banner top value");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_banner, false, disp_en, sizeof(disp_en)) &&
          strcmp(disp_en, "Top") == 0, "banner top EN");
    CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_banner, true, disp_ru, sizeof(disp_ru)) &&
          strcmp(disp_ru, "\xD0\xA1\xD0\xB2\xD0\xB5\xD1\x80\xD1\x85\xD1\x83") == 0, "banner top RU");

    /* LogLevel 0..3 */
    static const char *const kLogEn[4] = {
        "0: Errors", "1: Info", "2: Verbose", "3: Debug"
    };
    static const char *const kLogRu[4] = {
        "0: \xD0\x9E\xD1\x88\xD0\xB8\xD0\xB1\xD0\xBA\xD0\xB8",
        "1: \xD0\x98\xD0\xBD\xD1\x84\xD0\xBE",
        "2: \xD0\x9F\xD0\xBE\xD0\xB4\xD1\x80\xD0\xBE\xD0\xB1\xD0\xBD\xD0\xBE",
        "3: \xD0\x9E\xD1\x82\xD0\xBB\xD0\xB0\xD0\xB4\xD0\xBA\xD0\xB0"
    };
    for (int lv = 0; lv <= 3; ++lv) {
        cfg.log_level = lv;
        char expected_v[8];
        snprintf(expected_v, sizeof(expected_v), "%d", lv);
        CHECK(s2cp_config_format_param_value(&cfg, (size_t)idx_log, val, sizeof(val)) &&
              strcmp(val, expected_v) == 0, "LogLevel value matches");
        CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_log, false, disp_en, sizeof(disp_en)) &&
              strcmp(disp_en, kLogEn[lv]) == 0, "LogLevel EN display matches");
        CHECK(s2cp_config_format_param_display(&cfg, (size_t)idx_log, true, disp_ru, sizeof(disp_ru)) &&
              strcmp(disp_ru, kLogRu[lv]) == 0, "LogLevel RU display matches");
    }

    /* Bounds & null safety */
    CHECK(!s2cp_config_format_param_value(NULL, 0u, val, sizeof(val)), "format_value rejects NULL cfg");
    CHECK(!s2cp_config_format_param_value(&cfg, 0u, NULL, sizeof(val)), "format_value rejects NULL out");
    CHECK(!s2cp_config_format_param_value(&cfg, 0u, val, 0u), "format_value rejects cap=0");
    CHECK(!s2cp_config_format_param_value(&cfg, (size_t)idx_msg_to, val, 3u), "format_value rejects small cap");
    CHECK(!s2cp_config_format_param_value(&cfg, 32u, val, sizeof(val)), "format_value rejects index 32");
    CHECK(!s2cp_config_format_param_display(&cfg, 32u, false, disp_en, sizeof(disp_en)),
          "format_display rejects index 32");
}

static void test_set_from_string_and_sanitize_parity(void) {
    s2cp_config_t cfg;
    s2cp_config_t orig;
    bool clamped = true;

    s2cp_config_set_defaults(&cfg);
    orig = cfg;

    int idx_bool = s2cp_config_find_param("EnableNetcodeFixes");
    int idx_banner = s2cp_config_find_param("HudBannerPosition");
    int idx_log = s2cp_config_find_param("LogLevel");

    /* Valid boolean aliases */
    static const char *const kTrueStrs[] = {"1", "true", "YES", "On", "  true  "};
    static const char *const kFalseStrs[] = {"0", "FALSE", "no", "oFf", " 0 "};
    for (size_t i = 0u; i < sizeof(kTrueStrs) / sizeof(kTrueStrs[0]); ++i) {
        cfg.enable_netcode_fixes = false;
        CHECK(s2cp_config_set_param_from_string(&cfg, (size_t)idx_bool, kTrueStrs[i], &clamped),
              "accept true boolean alias");
        CHECK(cfg.enable_netcode_fixes == true && !clamped, "bool true set without clamping");
    }
    for (size_t i = 0u; i < sizeof(kFalseStrs) / sizeof(kFalseStrs[0]); ++i) {
        cfg.enable_netcode_fixes = true;
        CHECK(s2cp_config_set_param_from_string(&cfg, (size_t)idx_bool, kFalseStrs[i], &clamped),
              "accept false boolean alias");
        CHECK(cfg.enable_netcode_fixes == false && !clamped, "bool false set without clamping");
    }

    /* Valid banner aliases */
    CHECK(s2cp_config_set_param_from_string(&cfg, (size_t)idx_banner, "TOP", &clamped) &&
          cfg.hud_banner_right == false && !clamped, "banner TOP");
    CHECK(s2cp_config_set_param_from_string(&cfg, (size_t)idx_banner, " right ", &clamped) &&
          cfg.hud_banner_right == true && !clamped, "banner right");

    /* Invalid syntax rejections must never mutate *cfg */
    static const char *const kBadBool[] = {"", "   ", "2", "maybe", "1true"};
    s2cp_config_set_defaults(&cfg);
    orig = cfg;
    for (size_t i = 0u; i < sizeof(kBadBool) / sizeof(kBadBool[0]); ++i) {
        CHECK(!s2cp_config_set_param_from_string(&cfg, (size_t)idx_bool, kBadBool[i], &clamped),
              "reject invalid bool string");
        CHECK(memcmp(&cfg, &orig, sizeof(cfg)) == 0 && !clamped, "rejected bool leaves cfg intact");
    }
    CHECK(!s2cp_config_set_param_from_string(&cfg, (size_t)idx_banner, "left", &clamped),
          "reject invalid banner pos");
    CHECK(memcmp(&cfg, &orig, sizeof(cfg)) == 0 && !clamped, "rejected banner leaves cfg intact");
    CHECK(!s2cp_config_set_param_from_string(&cfg, (size_t)idx_log, "1.5", &clamped),
          "reject float for LogLevel");
    CHECK(memcmp(&cfg, &orig, sizeof(cfg)) == 0 && !clamped, "rejected LogLevel leaves cfg intact");
    CHECK(!s2cp_config_set_param_from_string(&cfg, 32u, "1", &clamped), "reject out-of-range index");
    CHECK(!s2cp_config_set_param_from_string(&cfg, 0u, NULL, &clamped), "reject NULL raw_val");

    /* Per-parameter checks across ALL 32 parameters */
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
        s2cp_config_set_defaults(&cfg);
        orig = cfg;

        if (d->type == S2CP_CFG_TYPE_F32) {
            /* Reject NaN / Inf / non-numeric without mutating cfg */
            static const char *const kBadFloats[] = {"nan", "NaN", "inf", "-inf", "Infinity", "12abc", ""};
            for (size_t j = 0u; j < sizeof(kBadFloats) / sizeof(kBadFloats[0]); ++j) {
                CHECK(!s2cp_config_set_param_from_string(&cfg, i, kBadFloats[j], &clamped),
                      "reject invalid/NaN/Inf float string");
                CHECK(memcmp(&cfg, &orig, sizeof(cfg)) == 0 && !clamped,
                      "rejected float leaves cfg untouched");
            }

            /* Below-min clamping parity with s2cp_config_sanitize */
            char low_str[64];
            float below = (float)(d->min_val - 10.0);
            snprintf(low_str, sizeof(low_str), "%.2f", (double)below);
            CHECK(s2cp_config_set_param_from_string(&cfg, i, low_str, &clamped),
                  "below-min float accepted and clamped");
            CHECK(clamped == true, "below-min float sets out_clamped=true");
            s2cp_config_t ref = orig;
            memcpy((uint8_t *)&ref + d->offset, &below, sizeof(below));
            s2cp_config_sanitize(&ref);
            CHECK(s2cp_config_equals(&cfg, &ref), "below-min float matches s2cp_config_sanitize");

            /* Above-max clamping parity with s2cp_config_sanitize */
            s2cp_config_set_defaults(&cfg);
            char high_str[64];
            float above = (float)(d->max_val + 100.0);
            snprintf(high_str, sizeof(high_str), "%.2f", (double)above);
            CHECK(s2cp_config_set_param_from_string(&cfg, i, high_str, &clamped),
                  "above-max float accepted and clamped");
            CHECK(clamped == true, "above-max float sets out_clamped=true");
            ref = orig;
            memcpy((uint8_t *)&ref + d->offset, &above, sizeof(above));
            s2cp_config_sanitize(&ref);
            CHECK(s2cp_config_equals(&cfg, &ref), "above-max float matches s2cp_config_sanitize");

            /* Exact bounds do not clamp */
            char min_str[64];
            char max_str[64];
            snprintf(min_str, sizeof(min_str), "%.2f", d->min_val);
            snprintf(max_str, sizeof(max_str), "%.2f", d->max_val);
            CHECK(s2cp_config_set_param_from_string(&cfg, i, min_str, &clamped) && !clamped,
                  "exact min float not clamped");
            CHECK(s2cp_config_set_param_from_string(&cfg, i, max_str, &clamped) && !clamped,
                  "exact max float not clamped");
        } else if (d->type == S2CP_CFG_TYPE_U32) {
            /* Reject negative / non-integer */
            static const char *const kBadU32[] = {"-1", "abc", "1.5", "10ms", ""};
            for (size_t j = 0u; j < sizeof(kBadU32) / sizeof(kBadU32[0]); ++j) {
                CHECK(!s2cp_config_set_param_from_string(&cfg, i, kBadU32[j], &clamped),
                      "reject invalid u32 string");
                CHECK(memcmp(&cfg, &orig, sizeof(cfg)) == 0 && !clamped,
                      "rejected u32 leaves cfg untouched");
            }

            if (d->min_val > 0.0) {
                char low_str[32];
                uint32_t below = (uint32_t)(d->min_val - 1.0);
                snprintf(low_str, sizeof(low_str), "%u", (unsigned)below);
                CHECK(s2cp_config_set_param_from_string(&cfg, i, low_str, &clamped),
                      "below-min u32 accepted and clamped");
                CHECK(clamped == true, "below-min u32 sets out_clamped=true");
                s2cp_config_t ref = orig;
                memcpy((uint8_t *)&ref + d->offset, &below, sizeof(below));
                s2cp_config_sanitize(&ref);
                CHECK(s2cp_config_equals(&cfg, &ref), "below-min u32 matches s2cp_config_sanitize");
            }

            s2cp_config_set_defaults(&cfg);
            char high_str[32];
            uint32_t above = (uint32_t)d->max_val + 500u;
            snprintf(high_str, sizeof(high_str), "%u", (unsigned)above);
            CHECK(s2cp_config_set_param_from_string(&cfg, i, high_str, &clamped),
                  "above-max u32 accepted and clamped");
            CHECK(clamped == true, "above-max u32 sets out_clamped=true");
            s2cp_config_t ref = orig;
            memcpy((uint8_t *)&ref + d->offset, &above, sizeof(above));
            s2cp_config_sanitize(&ref);
            CHECK(s2cp_config_equals(&cfg, &ref), "above-max u32 matches s2cp_config_sanitize");

            /* Exact bounds do not clamp */
            char min_str[32];
            char max_str[32];
            snprintf(min_str, sizeof(min_str), "%u", (unsigned)d->min_val);
            snprintf(max_str, sizeof(max_str), "%u", (unsigned)d->max_val);
            CHECK(s2cp_config_set_param_from_string(&cfg, i, min_str, &clamped) && !clamped,
                  "exact min u32 not clamped");
            CHECK(s2cp_config_set_param_from_string(&cfg, i, max_str, &clamped) && !clamped,
                  "exact max u32 not clamped");
        } else if (d->type == S2CP_CFG_TYPE_I32_ENUM) {
            CHECK(s2cp_config_set_param_from_string(&cfg, i, "-5", &clamped) && clamped,
                  "below-min i32 clamped");
            s2cp_config_t ref = orig;
            ref.log_level = -5;
            s2cp_config_sanitize(&ref);
            CHECK(s2cp_config_equals(&cfg, &ref), "below-min i32 matches sanitize");

            s2cp_config_set_defaults(&cfg);
            CHECK(s2cp_config_set_param_from_string(&cfg, i, "99", &clamped) && clamped,
                  "above-max i32 clamped");
            ref = orig;
            ref.log_level = 99;
            s2cp_config_sanitize(&ref);
            CHECK(s2cp_config_equals(&cfg, &ref), "above-max i32 matches sanitize");
        }
    }
}

static void test_step_and_normalized(void) {
    s2cp_config_t cfg;
    s2cp_config_set_defaults(&cfg);

    CHECK(!s2cp_config_step_param(NULL, 0u, 1, false), "step rejects NULL cfg");
    CHECK(!s2cp_config_step_param(&cfg, 32u, 1, false), "step rejects invalid index");
    CHECK(!s2cp_config_step_param(&cfg, 0u, 0, false), "step rejects direction 0");

    /* Bool & banner cycling */
    int idx_bool = s2cp_config_find_param("LockMinimapNorth");
    int idx_banner = s2cp_config_find_param("HudBannerPosition");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_bool, 1, false) && cfg.lock_minimap_north == false,
          "bool step +1 toggles to false");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_bool, -1, false) && cfg.lock_minimap_north == true,
          "bool step -1 toggles back to true");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_banner, 1, false) && cfg.hud_banner_right == false,
          "banner step +1 cycles to top");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_banner, 1, false) && cfg.hud_banner_right == true,
          "banner step +1 cycles back to right");

    /* LogLevel enum clamping */
    int idx_log = s2cp_config_find_param("LogLevel");
    cfg.log_level = 0;
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_log, -1, false) && cfg.log_level == 0,
          "LogLevel clamps at 0");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_log, 1, false) && cfg.log_level == 1, "LogLevel 0->1");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_log, 1, false) && cfg.log_level == 2, "LogLevel 1->2");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_log, 1, false) && cfg.log_level == 3, "LogLevel 2->3");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_log, 1, false) && cfg.log_level == 3,
          "LogLevel clamps at 3");

    /* Fine vs coarse numeric stepping */
    int idx_msg_to = s2cp_config_find_param("NoMessageTimeoutSeconds");
    int idx_retries = s2cp_config_find_param("MaxConnectRetries");
    s2cp_config_set_defaults(&cfg);
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_msg_to, 1, false) &&
          fabsf(cfg.no_message_timeout_sec - 16.0f) < 1e-5f, "fine +1 on NoMessageTimeoutSeconds");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_msg_to, 1, true) &&
          fabsf(cfg.no_message_timeout_sec - 21.0f) < 1e-5f, "coarse +1 on NoMessageTimeoutSeconds");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_msg_to, -1, true) &&
          fabsf(cfg.no_message_timeout_sec - 16.0f) < 1e-5f, "coarse -1 on NoMessageTimeoutSeconds");

    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_retries, 1, false) && cfg.max_connect_retries == 11u,
          "fine +1 on MaxConnectRetries");
    CHECK(s2cp_config_step_param(&cfg, (size_t)idx_retries, 1, true) && cfg.max_connect_retries == 16u,
          "coarse +1 on MaxConnectRetries");

    /* Clamp at bounds across all numeric parameters */
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
        if (d->type != S2CP_CFG_TYPE_U32 && d->type != S2CP_CFG_TYPE_F32) {
            continue;
        }
        CHECK(s2cp_config_set_param_normalized(&cfg, i, 0.0f), "normalize 0.0");
        CHECK(fabsf(s2cp_config_get_param_normalized(&cfg, i) - 0.0f) < 1e-5f, "get_normalized == 0.0");
        CHECK(s2cp_config_step_param(&cfg, i, -1, true), "step -1 at min");
        CHECK(fabsf(s2cp_config_get_param_normalized(&cfg, i) - 0.0f) < 1e-5f, "clamped at min");

        CHECK(s2cp_config_set_param_normalized(&cfg, i, 1.0f), "normalize 1.0");
        CHECK(fabsf(s2cp_config_get_param_normalized(&cfg, i) - 1.0f) < 1e-5f, "get_normalized == 1.0");
        CHECK(s2cp_config_step_param(&cfg, i, 1, true), "step +1 at max");
        CHECK(fabsf(s2cp_config_get_param_normalized(&cfg, i) - 1.0f) < 1e-5f, "clamped at max");

        CHECK(s2cp_config_set_param_normalized(&cfg, i, 0.5f), "normalize 0.5");
        float norm = s2cp_config_get_param_normalized(&cfg, i);
        CHECK(norm >= 0.0f && norm <= 1.0f, "normalized midpoint in [0, 1]");
    }

    /* Normalized edge inputs */
    CHECK(s2cp_config_set_param_normalized(&cfg, (size_t)idx_msg_to, -0.5f) &&
          fabsf(cfg.no_message_timeout_sec - 3.0f) < 1e-5f, "normalized < 0 clamps to min");
    CHECK(s2cp_config_set_param_normalized(&cfg, (size_t)idx_msg_to, 1.5f) &&
          fabsf(cfg.no_message_timeout_sec - 120.0f) < 1e-5f, "normalized > 1 clamps to max");
    CHECK(s2cp_config_set_param_normalized(&cfg, (size_t)idx_msg_to, NAN) &&
          fabsf(cfg.no_message_timeout_sec - 3.0f) < 1e-5f, "normalized NaN maps safely to min");
    CHECK(!s2cp_config_set_param_normalized(&cfg, 32u, 0.5f), "set_normalized rejects index 32");
    CHECK(fabsf(s2cp_config_get_param_normalized(&cfg, 32u)) < 1e-6f, "get_normalized rejects index 32");
}

static void test_equals_and_needs_restart(void) {
    s2cp_config_t a;
    s2cp_config_t b;
    s2cp_config_set_defaults(&a);
    s2cp_config_set_defaults(&b);

    CHECK(!s2cp_config_equals(NULL, &b) && !s2cp_config_equals(&a, NULL), "equals rejects NULL");
    CHECK(s2cp_config_equals(&a, &a), "equals self");
    CHECK(s2cp_config_equals(&a, &b), "equals identical defaults");
    CHECK(!s2cp_config_needs_restart(&a, &b), "needs_restart false on identical configs");
    CHECK(!s2cp_config_needs_restart(NULL, &b) && !s2cp_config_needs_restart(&a, NULL),
          "needs_restart rejects NULL");

    /* Mutate every parameter individually and verify equals & needs_restart */
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
        s2cp_config_set_defaults(&b);
        CHECK(s2cp_config_step_param(&b, i, 1, false), "step param to differ from default");
        CHECK(!s2cp_config_equals(&a, &b), "equals detects difference in single param");
        bool expected_restart =
            (strcmp(d->ini_key, "EnableNetcodeFixes") == 0 ||
             strcmp(d->ini_key, "UnlockAllModifiersInLobby") == 0);
        CHECK(s2cp_config_needs_restart(&a, &b) == expected_restart,
              "needs_restart matches requires_restart flag");
    }

    /* Mutating all 30 live parameters simultaneously still does NOT trigger restart */
    mutate_all_fields(&b);
    b.enable_netcode_fixes = a.enable_netcode_fixes;
    b.unlock_all_modifiers_in_lobby = a.unlock_all_modifiers_in_lobby;
    CHECK(!s2cp_config_equals(&a, &b), "equals false when all 30 live fields changed");
    CHECK(!s2cp_config_needs_restart(&a, &b), "needs_restart false when only live fields changed");
}

static void test_serialize_ini_roundtrips(void) {
    char repo_ini[65536];
    size_t repo_ini_len = 0u;
    bool loaded_repo_ini = read_text_file("assets/S2CoopPlus.ini", repo_ini, sizeof(repo_ini), &repo_ini_len);
    if (!loaded_repo_ini) {
        loaded_repo_ini = read_text_file("../assets/S2CoopPlus.ini", repo_ini, sizeof(repo_ini), &repo_ini_len);
    }
    CHECK(loaded_repo_ini, "loaded repo assets/S2CoopPlus.ini");

    char out[65536];
    size_t out_len = 0u;
    s2cp_config_t def_cfg;
    s2cp_config_set_defaults(&def_cfg);

    if (loaded_repo_ini) {
        /* 1. Unmodified defaults serialize byte-identically to assets/S2CoopPlus.ini */
        CHECK(s2cp_config_serialize_ini(&def_cfg, repo_ini, repo_ini_len, out, sizeof(out), &out_len),
              "serialize unmodified assets/S2CoopPlus.ini");
        CHECK(out_len == repo_ini_len && memcmp(out, repo_ini, repo_ini_len) == 0,
              "unmodified assets/S2CoopPlus.ini serializes byte-identically");

        /* 2. Mutate all 32 fields and verify exact parse round-trip */
        s2cp_config_t mut;
        s2cp_config_set_defaults(&mut);
        mutate_all_fields(&mut);
        CHECK(s2cp_config_serialize_ini(&mut, repo_ini, repo_ini_len, out, sizeof(out), &out_len),
              "serialize mutated assets/S2CoopPlus.ini");
        s2cp_config_t parsed;
        CHECK(s2cp_config_parse_string(&parsed, out, out_len), "parse mutated serialized INI");
        CHECK(s2cp_config_equals(&mut, &parsed), "all 32 mutated fields round-trip identically");
        CHECK(strstr(out, "; N1: Raised from stock 3.0s") != NULL,
              "comments preserved in mutated assets/S2CoopPlus.ini");
    }

    /* 3. UTF-8 BOM stripping without duplicating [Netcode] */
    const char *bom_ini =
        "\xEF\xBB\xBF[Netcode]\n"
        "EnableNetcodeFixes=1\n";
    CHECK(s2cp_config_serialize_ini(&def_cfg, bom_ini, strlen(bom_ini), out, sizeof(out), &out_len),
          "serialize BOM INI");
    CHECK(!(out_len >= 3u && (unsigned char)out[0] == 0xEFu &&
            (unsigned char)out[1] == 0xBBu && (unsigned char)out[2] == 0xBFu),
          "UTF-8 BOM stripped from serialized output");
    CHECK(count_substr(out, "[Netcode]") == 1u, "BOM stripping does not duplicate [Netcode]");
    s2cp_config_t parsed_bom;
    CHECK(s2cp_config_parse_string(&parsed_bom, out, out_len) && s2cp_config_equals(&def_cfg, &parsed_bom),
          "BOM INI round-trips cleanly");

    /* 4. CRLF preservation, header/section comments, blank lines, unknown keys, inline ';' & '#' comments */
    const char *crlf_ini =
        "; Header comment line 1\r\n"
        "# Header comment line 2\r\n"
        "\r\n"
        "[Netcode]\r\n"
        "EnableNetcodeFixes = 1 ; keep semicolon inline\r\n"
        "NoMessageTimeoutSeconds = 15.0 # keep hash inline\r\n"
        "UnknownNetcodeKey = custom_value_42\r\n"
        "\r\n"
        "[CustomSection]\r\n"
        "CustomFoo = bar\r\n";
    s2cp_config_t mut2;
    s2cp_config_set_defaults(&mut2);
    mutate_all_fields(&mut2);
    CHECK(s2cp_config_serialize_ini(&mut2, crlf_ini, strlen(crlf_ini), out, sizeof(out), &out_len),
          "serialize CRLF INI with comments and unknown keys");
    CHECK(strstr(out, "; keep semicolon inline\r\n") != NULL, "inline ';' comment preserved with CRLF");
    CHECK(strstr(out, "# keep hash inline\r\n") != NULL, "inline '#' comment preserved with CRLF");
    CHECK(strstr(out, "; Header comment line 1\r\n# Header comment line 2\r\n\r\n[Netcode]\r\n") != NULL,
          "header comments and blank line preserved");
    CHECK(strstr(out, "UnknownNetcodeKey = custom_value_42\r\n") != NULL, "unknown key preserved");
    CHECK(strstr(out, "[CustomSection]\r\nCustomFoo = bar\r\n") != NULL, "unknown section preserved");
    /* Verify zero bare LF in CRLF mode */
    bool has_bare_lf = false;
    for (size_t i = 0u; i < out_len; ++i) {
        if (out[i] == '\n' && (i == 0u || out[i - 1u] != '\r')) {
            has_bare_lf = true;
            break;
        }
    }
    CHECK(!has_bare_lf, "CRLF INI has zero bare LF characters");
    s2cp_config_t parsed_crlf;
    CHECK(s2cp_config_parse_string(&parsed_crlf, out, out_len) && s2cp_config_equals(&mut2, &parsed_crlf),
          "CRLF INI with missing keys/sections round-trips all 32 fields");

    /* 5. LF preservation */
    const char *lf_ini =
        "[Diagnostics]\n"
        "LogLevel=1 # diag level\n";
    CHECK(s2cp_config_serialize_ini(&mut2, lf_ini, strlen(lf_ini), out, sizeof(out), &out_len),
          "serialize LF INI");
    CHECK(strchr(out, '\r') == NULL, "LF INI emits zero CR characters");
    CHECK(strstr(out, "LogLevel=3 # diag level\n") != NULL, "LF INI updates LogLevel and keeps inline comment");
    s2cp_config_t parsed_lf;
    CHECK(s2cp_config_parse_string(&parsed_lf, out, out_len) && s2cp_config_equals(&mut2, &parsed_lf),
          "LF INI round-trips all 32 fields");

    /* 6. Duplicate known keys across sections round-trip identically to sanitized cfg */
    const char *dup_ini =
        "[Netcode]\n"
        "LogLevel=0\n"
        "ChaosScale=0.5\n"
        "[Gameplay]\n"
        "ChaosScale=3.5\n"
        "EnableNetcodeFixes=1\n"
        "[Diagnostics]\n"
        "LogLevel=2\n";
    CHECK(s2cp_config_serialize_ini(&mut2, dup_ini, strlen(dup_ini), out, sizeof(out), &out_len),
          "serialize duplicate-key INI");
    s2cp_config_t parsed_dup;
    CHECK(s2cp_config_parse_string(&parsed_dup, out, out_len) && s2cp_config_equals(&mut2, &parsed_dup),
          "duplicate known keys across sections round-trip identically");

    /* 7. NULL / empty template recovery */
    CHECK(s2cp_config_serialize_ini(&mut2, NULL, 0u, out, sizeof(out), &out_len),
          "serialize from NULL template");
    CHECK(strstr(out, "[Netcode]") != NULL &&
          strstr(out, "[Gameplay]") != NULL &&
          strstr(out, "[Diagnostics]") != NULL,
          "NULL template emits all 3 sections");
    s2cp_config_t parsed_null;
    CHECK(s2cp_config_parse_string(&parsed_null, out, out_len) && s2cp_config_equals(&mut2, &parsed_null),
          "NULL template round-trips all 32 fields");

    /* Error cases */
    CHECK(!s2cp_config_serialize_ini(&mut2, NULL, 0u, out, 32u, &out_len),
          "serialize rejects undersized output buffer");
    CHECK(!s2cp_config_serialize_ini(NULL, NULL, 0u, out, sizeof(out), &out_len),
          "serialize rejects NULL cfg");
}

static void test_save_file_atomic_and_errors(void) {
    char tmp_path[256];
    char tmp_dot_tmp[264];
    snprintf(tmp_path, sizeof(tmp_path), "/tmp/s2cp_test_cfg_%lu.ini", (unsigned long)time(NULL));
    snprintf(tmp_dot_tmp, sizeof(tmp_dot_tmp), "%s.tmp", tmp_path);

    /* Ensure clean start */
    remove(tmp_path);
    remove(tmp_dot_tmp);

    s2cp_config_t mut;
    s2cp_config_set_defaults(&mut);
    mutate_all_fields(&mut);

    /* Save to new file and reload */
    CHECK(s2cp_config_save_file(&mut, tmp_path), "atomic save to fresh temp file");
    FILE *leftover = fopen(tmp_dot_tmp, "rb");
    CHECK(leftover == NULL, "no leftover .tmp after save");
    if (leftover) {
        fclose(leftover);
        remove(tmp_dot_tmp);
    }

    s2cp_config_t reloaded;
    CHECK(s2cp_config_load_file(&reloaded, tmp_path), "reload saved temp INI");
    CHECK(s2cp_config_equals(&mut, &reloaded), "all 32 fields match after save + load");

    /* Write custom comments/unknown key, then perform second save and verify preservation */
    const char *custom_content =
        "; User custom comment\n"
        "[Netcode]\n"
        "EnableNetcodeFixes=1 ; keep me\n"
        "CustomUserOption=42\n";
    FILE *wfp = fopen(tmp_path, "wb");
    CHECK(wfp != NULL, "open temp file for comment-preservation setup");
    if (wfp) {
        fwrite(custom_content, 1u, strlen(custom_content), wfp);
        fclose(wfp);
    }

    s2cp_config_t mut2;
    s2cp_config_set_defaults(&mut2);
    mut2.enable_netcode_fixes = false;
    mut2.log_level = 2;
    mut2.hud_banner_right = false;
    CHECK(s2cp_config_save_file(&mut2, tmp_path), "second save preserves existing comments");

    char saved_text[65536];
    size_t saved_len = 0u;
    CHECK(read_text_file(tmp_path, saved_text, sizeof(saved_text), &saved_len), "read back second save");
    CHECK(strstr(saved_text, "; User custom comment\n") != NULL, "header comment preserved on second save");
    CHECK(strstr(saved_text, "EnableNetcodeFixes=0 ; keep me\n") != NULL,
          "inline comment preserved and value updated on second save");
    CHECK(strstr(saved_text, "CustomUserOption=42\n") != NULL, "unknown user option preserved on second save");

    s2cp_config_t reloaded2;
    CHECK(s2cp_config_load_file(&reloaded2, tmp_path), "reload after second save");
    CHECK(s2cp_config_equals(&mut2, &reloaded2), "all 32 fields match after second save");

    remove(tmp_path);
    remove(tmp_dot_tmp);

    /* Non-existent parent dir fails cleanly with no leftover .tmp */
    const char *bad_path = "/tmp/s2cp_nonexistent_parent_dir_999111/S2CoopPlus.ini";
    const char *bad_tmp = "/tmp/s2cp_nonexistent_parent_dir_999111/S2CoopPlus.ini.tmp";
    CHECK(!s2cp_config_save_file(&mut2, bad_path), "save_file fails cleanly when parent dir missing");
    FILE *bad_leftover = fopen(bad_tmp, "rb");
    CHECK(bad_leftover == NULL, "no leftover .tmp on failed save");
    if (bad_leftover) {
        fclose(bad_leftover);
    }

    CHECK(!s2cp_config_save_file(NULL, tmp_path), "save_file rejects NULL cfg");
    CHECK(!s2cp_config_save_file(&mut2, NULL), "save_file rejects NULL path");
    CHECK(!s2cp_config_save_file(&mut2, ""), "save_file rejects empty path");
}

static void test_per_param_default_reset_and_dirty_detection(void) {
    s2cp_config_t defaults;
    s2cp_config_t draft;
    s2cp_config_set_defaults(&defaults);
    s2cp_config_sanitize(&defaults);

    /* 1. Single-parameter dirty detection & per-row [R] reset across all 32 parameters */
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        draft = defaults;
        CHECK(s2cp_config_equals(&draft, &defaults), "initial draft matches defaults");
        CHECK(s2cp_config_step_param(&draft, i, 1, false), "mutate single param makes draft dirty");
        CHECK(!s2cp_config_equals(&draft, &defaults), "dirty draft detected after single-param change");

        char def_val[64];
        bool clamped = true;
        CHECK(s2cp_config_format_param_value(&defaults, i, def_val, sizeof(def_val)),
              "format default value for single-param reset");
        CHECK(s2cp_config_set_param_from_string(&draft, i, def_val, &clamped) && !clamped,
              "reset single param via formatted default without clamping");
        CHECK(s2cp_config_equals(&draft, &defaults),
              "single-param reset restores exact equality with defaults");
    }

    /* 2. Full-config mutation followed by parameter-by-parameter reset restores defaults */
    draft = defaults;
    mutate_all_fields(&draft);
    s2cp_config_sanitize(&draft);
    CHECK(!s2cp_config_equals(&draft, &defaults), "fully mutated draft differs from defaults");

    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        char def_val[64];
        bool clamped = true;
        CHECK(s2cp_config_format_param_value(&defaults, i, def_val, sizeof(def_val)),
              "format default value in full-reset sweep");
        CHECK(s2cp_config_set_param_from_string(&draft, i, def_val, &clamped) && !clamped,
              "apply default value in full-reset sweep");
    }
    CHECK(s2cp_config_equals(&draft, &defaults),
          "resetting all 32 parameters individually restores exact defaults");
}

static bool is_in_key_list(const char *key, const char *const *list, size_t count) {
    for (size_t i = 0u; i < count; ++i) {
        if (strcmp(key, list[i]) == 0) {
            return true;
        }
    }
    return false;
}

static void test_session_ownership_editability_and_sync_isolation(void) {
    static const char *const kHostAuthKeys[12] = {
        "EnableEventDirector",
        "EventIntervalSeconds",
        "ChaosEventIntervalSeconds",
        "EventEntryDelaySeconds",
        "MimicChestChancePercent",
        "ChaosScale",
        "VanillaBalance",
        "UpgradeKitDropScale",
        "ElitePowerScale",
        "FixShieldDronePlating",
        "EnableRivalSquad",
        "RivalSquadIntervalSeconds"
    };

    /* 1. Exact count (12 host-authoritative, 20 local) and exact key membership */
    size_t host_auth_count = 0u;
    size_t local_count = 0u;
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
        CHECK(d != NULL, "descriptor present in ownership check");
        if (!d) {
            continue;
        }
        bool in_host_list = is_in_key_list(d->ini_key, kHostAuthKeys, 12u);
        if (d->host_authoritative) {
            host_auth_count++;
            CHECK(in_host_list, "host_authoritative param is in exact 12-key host list");
            CHECK(d->category == S2CP_CFG_CAT_GAMEPLAY, "host_authoritative param belongs to Gameplay");
        } else {
            local_count++;
            CHECK(!in_host_list, "local param is NOT in host-authoritative list");
        }
    }
    CHECK(host_auth_count == 12u, "exact count of host_authoritative == true params is 12");
    CHECK(local_count == 20u, "exact count of host_authoritative == false params is 20");
    for (size_t k = 0u; k < 12u; ++k) {
        int idx = s2cp_config_find_param(kHostAuthKeys[k]);
        CHECK(idx >= 0 && s2cp_config_param_desc((size_t)idx)->host_authoritative,
              "every expected host-authoritative key exists and has host_authoritative == true");
    }

    int idx_banner = s2cp_config_find_param("HudBannerPosition");
    int idx_unlock = s2cp_config_find_param("UnlockAllModifiersInLobby");
    int idx_log    = s2cp_config_find_param("LogLevel");
    int idx_nlock  = s2cp_config_find_param("LockMinimapNorth");
    CHECK(idx_banner >= 0 && idx_unlock >= 0 && idx_log >= 0 && idx_nlock >= 0,
          "required local keys present");
    CHECK(!s2cp_config_param_desc((size_t)idx_banner)->host_authoritative &&
          !s2cp_config_param_desc((size_t)idx_unlock)->host_authoritative &&
          !s2cp_config_param_desc((size_t)idx_log)->host_authoritative &&
          !s2cp_config_param_desc((size_t)idx_nlock)->host_authoritative,
          "HudBannerPosition, UnlockAllModifiersInLobby, LogLevel, LockMinimapNorth are local");

    /* 2. Exhaustive 6 x 32 editability matrix across all 6 s2cp_session_mode_t states */
    static const s2cp_session_mode_t kModes[6] = {
        S2CP_SESSION_MAIN_MENU,
        S2CP_SESSION_LOBBY_HOST,
        S2CP_SESSION_LOBBY_CLIENT,
        S2CP_SESSION_IN_RUN_SOLO,
        S2CP_SESSION_IN_RUN_HOST,
        S2CP_SESSION_IN_RUN_CLIENT
    };
    for (size_t m = 0u; m < 6u; ++m) {
        s2cp_session_mode_t mode = kModes[m];
        size_t editable_cnt = 0u;
        for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
            const s2cp_cfg_param_desc_t *d = s2cp_config_param_desc(i);
            bool got = s2cp_config_is_param_editable(i, mode);
            bool expected = false;
            if (mode == S2CP_SESSION_MAIN_MENU || mode == S2CP_SESSION_LOBBY_HOST) {
                expected = true;
            } else if (mode == S2CP_SESSION_LOBBY_CLIENT) {
                expected = !d->host_authoritative;
            } else {
                /* IN_RUN_SOLO / IN_RUN_HOST / IN_RUN_CLIENT */
                expected = !(d->category == S2CP_CFG_CAT_GAMEPLAY &&
                             strcmp(d->ini_key, "HudBannerPosition") != 0);
            }
            CHECK(got == expected, "6x32 editability matrix matches policy");
            if (got) {
                editable_cnt++;
            }
        }
        if (mode == S2CP_SESSION_MAIN_MENU || mode == S2CP_SESSION_LOBBY_HOST) {
            CHECK(editable_cnt == 32u, "MAIN_MENU / LOBBY_HOST have 32 editable params");
        } else if (mode == S2CP_SESSION_LOBBY_CLIENT) {
            CHECK(editable_cnt == 20u, "LOBBY_CLIENT has 20 editable local params");
        } else {
            CHECK(editable_cnt == 19u, "IN_RUN_* has 19 editable params (17 Netcode + HudBannerPosition + LogLevel)");
        }
    }
    CHECK(!s2cp_config_is_param_editable(32u, S2CP_SESSION_MAIN_MENU),
          "out-of-bounds param index returns false");
    CHECK(!s2cp_config_is_param_editable(0u, (s2cp_session_mode_t)99),
          "invalid session mode returns false");

    /* 3. Extract sync + apply host gameplay + editable_equals */
    s2cp_config_t host_cfg;
    s2cp_config_set_defaults(&host_cfg);
    host_cfg.enable_event_director      = false;
    host_cfg.event_interval_sec         = 85.0f;
    host_cfg.chaos_event_interval_sec   = 35.0f;
    host_cfg.event_entry_delay_sec      = 10.0f;
    host_cfg.mimic_chest_chance_pct     = 80u;
    host_cfg.chaos_scale                = 2.5f;
    host_cfg.vanilla_balance            = true;
    host_cfg.upgrade_kit_drop_scale     = 0.85f;
    host_cfg.elite_power_scale          = 2.2f;
    host_cfg.fix_shield_drone_plating   = false;
    host_cfg.enable_rival_squad         = false;
    host_cfg.rival_squad_interval_sec   = 540.0f;
    /* Also set distinct host-local prefs that must NOT leak into client */
    host_cfg.hud_banner_right           = false;
    host_cfg.unlock_all_modifiers_in_lobby = false;
    host_cfg.log_level                  = 3;
    host_cfg.no_message_timeout_sec     = 60.0f;

    s2cp_config_sync_t sync;
    s2cp_config_extract_sync(&host_cfg, 7u, &sync);
    CHECK(sync.config_seq == 7u &&
          (sync.flags & S2CP_CFG_SYNC_FLAG_AUTHORITATIVE) != 0u &&
          sync.mimic_chest_chance_pct == 80u &&
          fabsf(sync.event_interval_sec - 85.0f) < 1e-5f &&
          fabsf(sync.chaos_event_interval_sec - 35.0f) < 1e-5f &&
          fabsf(sync.event_entry_delay_sec - 10.0f) < 1e-5f &&
          fabsf(sync.chaos_scale - 2.5f) < 1e-5f &&
          fabsf(sync.upgrade_kit_drop_scale - 0.85f) < 1e-5f &&
          fabsf(sync.elite_power_scale - 2.2f) < 1e-5f &&
          fabsf(sync.rival_squad_interval_sec - 540.0f) < 1e-5f,
          "s2cp_config_extract_sync extracts all 12 host-authoritative values");

    s2cp_config_sync_t sync_seq0;
    s2cp_config_extract_sync(&host_cfg, 0u, &sync_seq0);
    CHECK(sync_seq0.config_seq == 1u, "extract_sync clamps seq=0 to 1");

    /* Client's original local config saved on disk */
    s2cp_config_t client_local;
    s2cp_config_set_defaults(&client_local);
    client_local.event_interval_sec         = 180.0f;
    client_local.chaos_scale                = 1.25f;
    client_local.mimic_chest_chance_pct     = 20u;
    client_local.vanilla_balance            = false;
    client_local.hud_banner_right           = true;
    client_local.lock_minimap_north         = true;
    client_local.log_level                  = 1;
    client_local.no_message_timeout_sec     = 15.0f;
    client_local.unlock_all_modifiers_in_lobby = true;

    char tmp_ini[256];
    snprintf(tmp_ini, sizeof(tmp_ini), "/tmp/s2cp_test_isolation_%lu.ini", (unsigned long)time(NULL));
    remove(tmp_ini);
    CHECK(s2cp_config_save_file(&client_local, tmp_ini), "write client initial S2CoopPlus.ini");

    /* Client receives host sync into effective runtime config */
    s2cp_config_t effective = client_local;
    s2cp_config_apply_host_gameplay(&effective, &sync);
    CHECK(effective.enable_event_director == false &&
          fabsf(effective.event_interval_sec - 85.0f) < 1e-5f &&
          fabsf(effective.chaos_event_interval_sec - 35.0f) < 1e-5f &&
          fabsf(effective.event_entry_delay_sec - 10.0f) < 1e-5f &&
          effective.mimic_chest_chance_pct == 80u &&
          fabsf(effective.chaos_scale - 2.5f) < 1e-5f &&
          effective.vanilla_balance == true &&
          fabsf(effective.upgrade_kit_drop_scale - 0.85f) < 1e-5f &&
          fabsf(effective.elite_power_scale - 2.2f) < 1e-5f &&
          effective.fix_shield_drone_plating == false &&
          effective.enable_rival_squad == false &&
          fabsf(effective.rival_squad_interval_sec - 540.0f) < 1e-5f,
          "effective runtime config adopts all 12 host-authoritative values");
    CHECK(effective.hud_banner_right == true &&
          effective.unlock_all_modifiers_in_lobby == true &&
          effective.log_level == 1 &&
          fabsf(effective.no_message_timeout_sec - 15.0f) < 1e-5f,
          "s2cp_config_apply_host_gameplay preserves client's 20 local fields");

    /* editable_equals ignores host-only differences in LOBBY_CLIENT */
    CHECK(s2cp_config_editable_equals(&effective, &client_local, S2CP_SESSION_LOBBY_CLIENT),
          "LOBBY_CLIENT draft with host overlay is NOT dirty vs client_local");
    CHECK(!s2cp_config_editable_equals(&effective, &client_local, S2CP_SESSION_LOBBY_HOST),
          "LOBBY_HOST detects difference on host-authoritative fields");

    /* 4. Client edits local settings in LOBBY_CLIENT & saves -> disk S2CoopPlus.ini NEVER gets host gameplay values */
    s2cp_config_t ui_draft = effective;
    ui_draft.hud_banner_right       = false; /* Top */
    ui_draft.lock_minimap_north     = false;
    ui_draft.log_level              = 2;
    ui_draft.no_message_timeout_sec = 25.0f;
    CHECK(!s2cp_config_editable_equals(&ui_draft, &client_local, S2CP_SESSION_LOBBY_CLIENT),
          "local edit makes LOBBY_CLIENT dirty");

    s2cp_config_t to_save;
    s2cp_config_save_local_preserving_host(&to_save, &client_local, &ui_draft, S2CP_SESSION_LOBBY_CLIENT);
    CHECK(s2cp_config_save_file(&to_save, tmp_ini), "save client local edits to disk");

    s2cp_config_t reloaded_disk;
    CHECK(s2cp_config_load_file(&reloaded_disk, tmp_ini), "reload client S2CoopPlus.ini from disk");
    CHECK(reloaded_disk.hud_banner_right == false &&
          reloaded_disk.lock_minimap_north == false &&
          reloaded_disk.log_level == 2 &&
          fabsf(reloaded_disk.no_message_timeout_sec - 25.0f) < 1e-5f,
          "disk INI persists client's edited local settings");
    CHECK(reloaded_disk.enable_event_director == true &&
          fabsf(reloaded_disk.event_interval_sec - 180.0f) < 1e-5f &&
          fabsf(reloaded_disk.chaos_scale - 1.25f) < 1e-5f &&
          reloaded_disk.mimic_chest_chance_pct == 20u &&
          reloaded_disk.vanilla_balance == false &&
          reloaded_disk.fix_shield_drone_plating == true &&
          reloaded_disk.enable_rival_squad == true,
          "disk INI NEVER overwritten by host's 12 gameplay settings");

    /* 5. Same preservation check during IN_RUN_HOST, IN_RUN_SOLO, IN_RUN_CLIENT */
    static const s2cp_session_mode_t kInRunModes[3] = {
        S2CP_SESSION_IN_RUN_SOLO,
        S2CP_SESSION_IN_RUN_HOST,
        S2CP_SESSION_IN_RUN_CLIENT
    };
    for (size_t rm = 0u; rm < 3u; ++rm) {
        s2cp_config_t base = reloaded_disk;
        s2cp_config_t tampered_draft = host_cfg; /* has changed gameplay + UnlockAllModifiersInLobby=false */
        tampered_draft.hud_banner_right = true;
        tampered_draft.log_level = 3;
        tampered_draft.connect_attempt_timeout_sec = 44.0f;

        s2cp_config_t saved_run;
        s2cp_config_save_local_preserving_host(&saved_run, &base, &tampered_draft, kInRunModes[rm]);
        CHECK(s2cp_config_save_file(&saved_run, tmp_ini), "save local settings during IN_RUN_*");
        s2cp_config_t check_run;
        CHECK(s2cp_config_load_file(&check_run, tmp_ini), "reload after IN_RUN_* save");
        CHECK(check_run.hud_banner_right == true &&
              check_run.log_level == 3 &&
              fabsf(check_run.connect_attempt_timeout_sec - 44.0f) < 1e-5f,
              "IN_RUN_* saves editable local HudBannerPosition/LogLevel/Netcode");
        CHECK(fabsf(check_run.event_interval_sec - 180.0f) < 1e-5f &&
              check_run.mimic_chest_chance_pct == 20u &&
              check_run.unlock_all_modifiers_in_lobby == true,
              "IN_RUN_* preserves all 12 gameplay rules AND UnlockAllModifiersInLobby");
    }

    /* 6. Disconnect revert: s2cp_config_copy_host_gameplay(&effective, &local_cfg) restores original INI gameplay values */
    s2cp_config_copy_host_gameplay(&effective, &reloaded_disk);
    CHECK(effective.enable_event_director == reloaded_disk.enable_event_director &&
          fabsf(effective.event_interval_sec - 180.0f) < 1e-5f &&
          fabsf(effective.chaos_scale - 1.25f) < 1e-5f &&
          effective.mimic_chest_chance_pct == 20u &&
          effective.vanilla_balance == false &&
          effective.fix_shield_drone_plating == true &&
          effective.enable_rival_squad == true &&
          fabsf(effective.rival_squad_interval_sec - 300.0f) < 1e-5f,
          "disconnect revert restores client's original local gameplay settings");

    remove(tmp_ini);
}

int main(void) {
    test_schema_metadata_and_lookup();
    test_formatting_and_display();
    test_set_from_string_and_sanitize_parity();
    test_step_and_normalized();
    test_equals_and_needs_restart();
    test_serialize_ini_roundtrips();
    test_save_file_atomic_and_errors();
    test_per_param_default_reset_and_dirty_detection();
    test_session_ownership_editability_and_sync_isolation();

    if (g_failures == 0) {
        printf("PASS: test_config_editor (all checks passed)\n");
        return 0;
    }
    fprintf(stderr, "FAIL: test_config_editor (%d failures)\n", g_failures);
    return 1;
}
