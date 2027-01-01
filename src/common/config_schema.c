#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "config_schema.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const s2cp_cfg_param_desc_t kParamDescs[S2CP_CFG_PARAM_COUNT] = {
    /* [Netcode] (17 parameters) */
    {
        "EnableNetcodeFixes",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_BOOL,
        offsetof(s2cp_config_t, enable_netcode_fixes),
        0.0, 1.0, 1.0, 1.0,
        true,
        false,
        "Enable Netcode Fixes",
        "Исправления сетевого кода",
        "Enables co-op netcode stability fixes (timeouts, keepalive filter, deferred replay, minimap lock).",
        "Включает исправления стабильности сетевой игры (таймауты, фильтр обрывов, повторный ввод и фиксацию карты)."
    },
    {
        "NoMessageTimeoutSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, no_message_timeout_sec),
        3.0, 120.0, 1.0, 5.0,
        false,
        false,
        "No-Message Timeout (s)",
        "Таймаут без сообщений (с)",
        "Seconds without incoming packets before timing out (survives level-load stalls and latency spikes).",
        "Время в секундах без входящих пакетов до разрыва связи (помогает пережить долгую загрузку уровня)."
    },
    {
        "ConnectAttemptTimeoutSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, connect_attempt_timeout_sec),
        3.0, 120.0, 1.0, 5.0,
        false,
        false,
        "Connect Attempt Timeout (s)",
        "Таймаут попытки подключения (с)",
        "Maximum wait time in seconds for each peer-to-peer connection attempt.",
        "Максимальное время ожидания в секундах для одной попытки прямого подключения."
    },
    {
        "RelayReadyTimeoutSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, relay_ready_timeout_sec),
        3.0, 120.0, 1.0, 5.0,
        false,
        false,
        "Relay Ready Timeout (s)",
        "Таймаут готовности реле (с)",
        "Maximum wait time in seconds for Steam relay initialization during co-op handshake.",
        "Максимальное время ожидания в секундах инициализации сетевого реле при подключении."
    },
    {
        "MaxConnectRetries",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_U32,
        offsetof(s2cp_config_t, max_connect_retries),
        1.0, 30.0, 1.0, 5.0,
        false,
        false,
        "Max Connect Retries",
        "Максимум повторов подключения",
        "Number of connection retry attempts with exponential backoff before failing.",
        "Количество повторных попыток подключения с нарастающей задержкой до отмены."
    },
    {
        "VerificationGraceSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, verification_grace_sec),
        5.0, 120.0, 1.0, 5.0,
        false,
        false,
        "Verification Grace Window (s)",
        "Задержка проверки сервера (с)",
        "Grace window in seconds before reporting a server verification error while retries are active.",
        "Время в секундах до ошибки проверки сервера, пока продолжаются попытки подключения."
    },
    {
        "HeartbeatIntervalSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, heartbeat_interval_sec),
        0.25, 10.0, 0.25, 1.0,
        false,
        false,
        "Heartbeat Interval (s)",
        "Интервал пульса связи (с)",
        "Interval in seconds between co-op keepalive heartbeat frames.",
        "Интервал в секундах между контрольными сигналами поддержания сетевого соединения."
    },
    {
        "KeepaliveTransientThreshold",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_U32,
        offsetof(s2cp_config_t, keepalive_transient_threshold),
        1.0, 16.0, 1.0, 2.0,
        false,
        false,
        "Keepalive Blip Threshold",
        "Порог кратковременных сбоев",
        "Number of transient network errors allowed within the sliding window before disconnecting.",
        "Число кратковременных сетевых сбоев в пределах окна до разрыва соединения."
    },
    {
        "KeepaliveWindowMs",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_U32,
        offsetof(s2cp_config_t, keepalive_window_ms),
        5000.0, 300000.0, 1000.0, 5000.0,
        false,
        false,
        "Keepalive Filter Window (ms)",
        "Окно фильтра сбоев (мс)",
        "Sliding window duration in milliseconds for counting transient keepalive errors.",
        "Длительность скользящего окна в миллисекундах для подсчета кратковременных сбоев связи."
    },
    {
        "LockMinimapNorth",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_BOOL,
        offsetof(s2cp_config_t, lock_minimap_north),
        0.0, 1.0, 1.0, 1.0,
        false,
        false,
        "Lock Minimap North",
        "Фиксировать мини-карту на север",
        "Locks minimap rotation facing north in co-op sessions to prevent camera drift.",
        "Фиксирует поворот мини-карты строго на север в совместной игре без сбивания угла."
    },
    {
        "ReliableResendMinMs",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_U32,
        offsetof(s2cp_config_t, reliable_resend_min_ms),
        200.0, 5000.0, 50.0, 250.0,
        false,
        false,
        "Reliable Resend Min (ms)",
        "Мин. интервал повтора пакетов (мс)",
        "Minimum adaptive resend interval in milliseconds for reliable network packets.",
        "Минимальный адаптивный интервал в миллисекундах для повторной отправки надежных пакетов."
    },
    {
        "ReliableFailureTimeoutSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, reliable_failure_timeout_sec),
        15.0, 180.0, 1.0, 5.0,
        false,
        false,
        "Reliable Failure Timeout (s)",
        "Таймаут надежной доставки (с)",
        "Total timeout in seconds before unacknowledged reliable packets trigger a disconnect.",
        "Общий таймаут в секундах до разрыва связи при неподтвержденных надежных пакетах."
    },
    {
        "DeferTimeoutMs",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_U32,
        offsetof(s2cp_config_t, defer_timeout_ms),
        2000.0, 60000.0, 500.0, 2500.0,
        false,
        false,
        "Deferred Packet TTL (ms)",
        "Время жизни отложенных пакетов (мс)",
        "Wall-clock expiration time in milliseconds for out-of-order deferred serialization packets.",
        "Время ожидания в миллисекундах для отложенных пакетов синхронизации не по порядку."
    },
    {
        "ReconnectGraceSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, reconnect_grace_sec),
        0.0, 600.0, 5.0, 30.0,
        false,
        false,
        "Host Reconnect Grace (s)",
        "Окно переподключения хоста (с)",
        "Seconds the host holds a disconnected teammate slot open for rejoin (0 disables).",
        "Время в секундах, которое хост удерживает место для переподключения игрока (0 отключает)."
    },
    {
        "AutoReconnectAttempts",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_U32,
        offsetof(s2cp_config_t, auto_reconnect_attempts),
        0.0, 10.0, 1.0, 2.0,
        false,
        false,
        "Auto-Reconnect Attempts",
        "Попытки автопереподключения",
        "Automatic client rejoin attempts after a transient co-op disconnect (0 disables).",
        "Количество автоматических попыток переподключения после случайного разрыва (0 отключает)."
    },
    {
        "AutoReconnectDelaySeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, auto_reconnect_delay_sec),
        0.5, 15.0, 0.5, 2.0,
        false,
        false,
        "Auto-Reconnect Delay (s)",
        "Задержка автопереподключения (с)",
        "Delay in seconds between automatic client rejoin attempts.",
        "Пауза в секундах между автоматическими попытками возврата в сессию."
    },
    {
        "LoadingScreenSafetyTimeoutSeconds",
        "Netcode",
        S2CP_CFG_CAT_NETCODE,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, loading_screen_safety_timeout_sec),
        5.0, 120.0, 1.0, 5.0,
        false,
        false,
        "Loading Safety Timeout (s)",
        "Страховочный таймаут загрузки (с)",
        "Maximum seconds before clearing a stuck co-op loading screen overlay.",
        "Максимальное время в секундах до принудительного снятия зависшего экрана загрузки."
    },

    /* [Gameplay] (14 parameters) */
    {
        "EnableEventDirector",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_BOOL,
        offsetof(s2cp_config_t, enable_event_director),
        0.0, 1.0, 1.0, 1.0,
        false,
        true,
        "Enable Sector Events",
        "События сектора",
        "Enables conditional Sector Events during co-op runs.",
        "Включает динамические события сектора во время совместных забегов."
    },
    {
        "EventIntervalSeconds",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, event_interval_sec),
        10.0, 600.0, 5.0, 30.0,
        false,
        true,
        "Sector Event Interval (s)",
        "Интервал событий сектора (с)",
        "Minimum interval in seconds between Sector Events in normal runs.",
        "Минимальный интервал в секундах между событиями сектора в обычном режиме."
    },
    {
        "ChaosEventIntervalSeconds",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, chaos_event_interval_sec),
        5.0, 600.0, 5.0, 30.0,
        false,
        true,
        "Chaos Event Interval (s)",
        "Интервал событий Хаоса (с)",
        "Minimum interval in seconds between Sector Events when Chaos Protocol is active.",
        "Минимальный интервал в секундах между событиями при активном Протоколе Хаоса."
    },
    {
        "EventEntryDelaySeconds",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, event_entry_delay_sec),
        0.0, 120.0, 1.0, 5.0,
        false,
        true,
        "Floor Entry Delay (s)",
        "Задержка после входа на этаж (с)",
        "Grace delay in seconds after entering a new floor before Sector Events can trigger.",
        "Защитная пауза в секундах после перехода на новый этаж до начала событий сектора."
    },
    {
        "MimicChestChancePercent",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_U32,
        offsetof(s2cp_config_t, mimic_chest_chance_pct),
        0.0, 100.0, 5.0, 15.0,
        false,
        true,
        "Mimic Chest Chance (%)",
        "Шанс мимика в сундуке (%)",
        "Percentage chance for a Data Chest to trigger a Mimic ambush instead of a stat cache.",
        "Вероятность в процентах того, что сундук с данными окажется засадой мимика."
    },
    {
        "UnlockAllModifiersInLobby",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_BOOL,
        offsetof(s2cp_config_t, unlock_all_modifiers_in_lobby),
        0.0, 1.0, 1.0, 1.0,
        true,
        false,
        "Unlock Lobby Modifiers",
        "Открыть модификаторы в лобби",
        "Exposes custom co-op modifiers and unlocks difficulty modifiers in private lobbies.",
        "Открывает дополнительные модификаторы сложности и совместной игры в закрытом лобби."
    },
    {
        "ChaosScale",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, chaos_scale),
        0.25, 4.0, 0.05, 0.25,
        false,
        true,
        "Chaos Intensity Scale",
        "Множитель темпа Хаоса",
        "Event cadence multiplier scaling Sector Event intervals and Chaos intensity.",
        "Множитель частоты событий сектора и интенсивности режима Хаоса."
    },
    {
        "VanillaBalance",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_BOOL,
        offsetof(s2cp_config_t, vanilla_balance),
        0.0, 1.0, 1.0, 1.0,
        false,
        true,
        "Vanilla Combat Balance",
        "Базовый игровой баланс",
        "Disables custom combat balance overrides (kit drops, elite scaling, drone plating cap).",
        "Отключает правки боевого баланса (частоту наборов улучшения, силу элитных врагов и броню дронов)."
    },
    {
        "UpgradeKitDropScale",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, upgrade_kit_drop_scale),
        0.0, 1.0, 0.05, 0.25,
        false,
        true,
        "Upgrade Kit Drop Scale",
        "Множитель выпадения наборов",
        "Multiplier for Upgrade Kit drop rates from damage and elite kills.",
        "Множитель частоты выпадения наборов улучшения за урон и убийство элитных врагов."
    },
    {
        "ElitePowerScale",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, elite_power_scale),
        0.0, 3.0, 0.1, 0.5,
        false,
        true,
        "Elite Power Scale",
        "Множитель силы элитных врагов",
        "Strength multiplier for elite enemy buffs above baseline (0 disables extra buffs).",
        "Множитель усиления элитных врагов сверх базы (0 полностью отключает усиление)."
    },
    {
        "FixShieldDronePlating",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_BOOL,
        offsetof(s2cp_config_t, fix_shield_drone_plating),
        0.0, 1.0, 1.0, 1.0,
        false,
        true,
        "Fix Shield Drone Plating",
        "Баланс брони щитовых дронов",
        "Caps non-boss plating stacks and prevents excessive Shield Link drone tankiness.",
        "Ограничивает слои брони у обычных врагов и избыточную прочность щитовых дронов."
    },
    {
        "HudBannerPosition",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_BANNER_ENUM,
        offsetof(s2cp_config_t, hud_banner_right),
        0.0, 1.0, 1.0, 1.0,
        false,
        false,
        "HUD Banner Position",
        "Позиция баннера событий",
        "Screen placement for Sector Event and Data Chest notification banners.",
        "Расположение всплывающих баннеров событий сектора и сундуков на экране."
    },
    {
        "EnableRivalSquad",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_BOOL,
        offsetof(s2cp_config_t, enable_rival_squad),
        0.0, 1.0, 1.0, 1.0,
        false,
        true,
        "Enable Judge Contractor",
        "Отряд Судьи-контрактника",
        "Enables the optional once-per-floor Judge squad when modifier 270 is active.",
        "Включает появление отряда Судьи раз за этаж при активном модификаторе 270."
    },
    {
        "RivalSquadIntervalSeconds",
        "Gameplay",
        S2CP_CFG_CAT_GAMEPLAY,
        S2CP_CFG_TYPE_F32,
        offsetof(s2cp_config_t, rival_squad_interval_sec),
        60.0, 900.0, 10.0, 60.0,
        false,
        true,
        "Rival Squad Interval (s)",
        "Интервал отряда соперников (с)",
        "Compatibility interval in seconds (Judge Contractor issues strictly one contract per floor).",
        "Совместимый интервал в секундах (Судья-контрактник выдает строго один контракт на этаж)."
    },

    /* [Diagnostics] (1 parameter) */
    {
        "LogLevel",
        "Diagnostics",
        S2CP_CFG_CAT_DIAGNOSTICS,
        S2CP_CFG_TYPE_I32_ENUM,
        offsetof(s2cp_config_t, log_level),
        0.0, 3.0, 1.0, 1.0,
        false,
        false,
        "Log Level",
        "Уровень журнала",
        "Diagnostic log verbosity written to disk (0 Errors, 1 Info, 2 Verbose, 3 Debug).",
        "Подробность записей диагностического журнала (0 Ошибки, 1 Инфо, 2 Подробно, 3 Отладка)."
    }
};

static bool s2cp_schema_is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

static char s2cp_schema_tolower(char c) {
    if (c >= 'A' && c <= 'Z') {
        return (char)(c + ('a' - 'A'));
    }
    return c;
}

static int s2cp_schema_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        char ca = s2cp_schema_tolower(*a);
        char cb = s2cp_schema_tolower(*b);
        if (ca != cb) {
            return (int)(unsigned char)ca - (int)(unsigned char)cb;
        }
        ++a;
        ++b;
    }
    return (int)(unsigned char)s2cp_schema_tolower(*a) -
           (int)(unsigned char)s2cp_schema_tolower(*b);
}

static int s2cp_schema_strncasecmp_exact(const char *span, size_t span_len, const char *lit) {
    size_t lit_len = strlen(lit);
    if (span_len != lit_len) {
        return 1;
    }
    for (size_t i = 0u; i < span_len; ++i) {
        if (s2cp_schema_tolower(span[i]) != s2cp_schema_tolower(lit[i])) {
            return 1;
        }
    }
    return 0;
}

static int s2cp_schema_find_param_n(const char *key, size_t key_len) {
    if (!key || key_len == 0u) {
        return -1;
    }
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (s2cp_schema_strncasecmp_exact(key, key_len, kParamDescs[i].ini_key) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static bool s2cp_schema_copy_str(char *out, size_t cap, const char *src) {
    if (!out || cap == 0u || !src) {
        return false;
    }
    size_t len = strlen(src);
    if (len >= cap) {
        return false;
    }
    memcpy(out, src, len + 1u);
    return true;
}

static bool s2cp_schema_read_bool(const s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d) {
    bool v = false;
    memcpy(&v, (const uint8_t *)cfg + d->offset, sizeof(v));
    return v;
}

static void s2cp_schema_write_bool(s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d, bool v) {
    memcpy((uint8_t *)cfg + d->offset, &v, sizeof(v));
}

static uint32_t s2cp_schema_read_u32(const s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d) {
    uint32_t v = 0u;
    memcpy(&v, (const uint8_t *)cfg + d->offset, sizeof(v));
    return v;
}

static void s2cp_schema_write_u32(s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d, uint32_t v) {
    memcpy((uint8_t *)cfg + d->offset, &v, sizeof(v));
}

static int32_t s2cp_schema_read_i32(const s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d) {
    int32_t v = 0;
    memcpy(&v, (const uint8_t *)cfg + d->offset, sizeof(v));
    return v;
}

static void s2cp_schema_write_i32(s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d, int32_t v) {
    memcpy((uint8_t *)cfg + d->offset, &v, sizeof(v));
}

static float s2cp_schema_read_f32(const s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d) {
    float v = 0.0f;
    memcpy(&v, (const uint8_t *)cfg + d->offset, sizeof(v));
    return v;
}

static void s2cp_schema_write_f32(s2cp_config_t *cfg, const s2cp_cfg_param_desc_t *d, float v) {
    memcpy((uint8_t *)cfg + d->offset, &v, sizeof(v));
}

static bool s2cp_schema_parse_bool_str(const char *val, bool *out) {
    if (!val || !*val || !out) {
        return false;
    }
    if (strcmp(val, "1") == 0 ||
        s2cp_schema_strcasecmp(val, "true") == 0 ||
        s2cp_schema_strcasecmp(val, "yes") == 0 ||
        s2cp_schema_strcasecmp(val, "on") == 0) {
        *out = true;
        return true;
    }
    if (strcmp(val, "0") == 0 ||
        s2cp_schema_strcasecmp(val, "false") == 0 ||
        s2cp_schema_strcasecmp(val, "no") == 0 ||
        s2cp_schema_strcasecmp(val, "off") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static bool s2cp_schema_parse_banner_str(const char *val, bool *out_right) {
    if (!val || !*val || !out_right) {
        return false;
    }
    if (s2cp_schema_strcasecmp(val, "right") == 0) {
        *out_right = true;
        return true;
    }
    if (s2cp_schema_strcasecmp(val, "top") == 0) {
        *out_right = false;
        return true;
    }
    return s2cp_schema_parse_bool_str(val, out_right);
}

static bool s2cp_schema_parse_float_str(const char *val, float *out) {
    if (!val || !*val || !out) {
        return false;
    }
    char *end = NULL;
    float parsed = strtof(val, &end);
    if (end == val || !isfinite(parsed) || *end != '\0') {
        return false;
    }
    *out = parsed;
    return true;
}

static bool s2cp_schema_parse_u32_str(const char *val, uint32_t *out, bool *out_overflow) {
    if (!val || !*val || *val == '-' || !out) {
        return false;
    }
    errno = 0;
    char *end = NULL;
    unsigned long parsed = strtoul(val, &end, 10);
    if (end == val || *end != '\0') {
        return false;
    }
    bool overflow = (errno == ERANGE);
    if (parsed > 0xFFFFFFFFUL) {
        parsed = 0xFFFFFFFFUL;
        overflow = true;
    }
    *out = (uint32_t)parsed;
    if (out_overflow) {
        *out_overflow = overflow;
    }
    return true;
}

static bool s2cp_schema_parse_i32_str(const char *val, int32_t *out, bool *out_overflow) {
    if (!val || !*val || !out) {
        return false;
    }
    errno = 0;
    char *end = NULL;
    long parsed = strtol(val, &end, 10);
    if (end == val || *end != '\0') {
        return false;
    }
    bool overflow = (errno == ERANGE);
    if (parsed < -2147483647L - 1L) {
        parsed = -2147483647L - 1L;
        overflow = true;
    } else if (parsed > 2147483647L) {
        parsed = 2147483647L;
        overflow = true;
    }
    *out = (int32_t)parsed;
    if (out_overflow) {
        *out_overflow = overflow;
    }
    return true;
}

size_t s2cp_config_param_count(void) {
    return S2CP_CFG_PARAM_COUNT;
}

const s2cp_cfg_param_desc_t *s2cp_config_param_desc(size_t index) {
    if (index >= S2CP_CFG_PARAM_COUNT) {
        return NULL;
    }
    return &kParamDescs[index];
}

int s2cp_config_find_param(const char *ini_key) {
    if (!ini_key || !*ini_key) {
        return -1;
    }
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (s2cp_schema_strcasecmp(ini_key, kParamDescs[i].ini_key) == 0) {
            return (int)i;
        }
    }
    return -1;
}

const char *s2cp_config_category_name(s2cp_cfg_category_t cat, bool ru) {
    switch (cat) {
    case S2CP_CFG_CAT_NETCODE:
        return ru ? "Сеть" : "Netcode";
    case S2CP_CFG_CAT_GAMEPLAY:
        return ru ? "Геймплей" : "Gameplay";
    case S2CP_CFG_CAT_DIAGNOSTICS:
        return ru ? "Диагностика" : "Diagnostics";
    default:
        return "";
    }
}

bool s2cp_config_format_param_value(const s2cp_config_t *cfg,
                                    size_t index,
                                    char *out,
                                    size_t cap) {
    if (!cfg || !out || cap == 0u || index >= S2CP_CFG_PARAM_COUNT) {
        return false;
    }
    const s2cp_cfg_param_desc_t *d = &kParamDescs[index];
    char buf[64];
    int n = 0;

    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL:
        return s2cp_schema_copy_str(out, cap, s2cp_schema_read_bool(cfg, d) ? "1" : "0");

    case S2CP_CFG_TYPE_BANNER_ENUM:
        return s2cp_schema_copy_str(out, cap, s2cp_schema_read_bool(cfg, d) ? "right" : "top");

    case S2CP_CFG_TYPE_U32:
        n = snprintf(buf, sizeof(buf), "%u", (unsigned)s2cp_schema_read_u32(cfg, d));
        if (n < 0 || (size_t)n >= sizeof(buf)) {
            return false;
        }
        return s2cp_schema_copy_str(out, cap, buf);

    case S2CP_CFG_TYPE_I32_ENUM:
        n = snprintf(buf, sizeof(buf), "%d", (int)s2cp_schema_read_i32(cfg, d));
        if (n < 0 || (size_t)n >= sizeof(buf)) {
            return false;
        }
        return s2cp_schema_copy_str(out, cap, buf);

    case S2CP_CFG_TYPE_F32: {
        float fv = s2cp_schema_read_f32(cfg, d);
        double dv = isfinite(fv) ? (double)fv : d->min_val;
        if (fabs(dv) < 0.0005) {
            dv = 0.0;
        }
        n = snprintf(buf, sizeof(buf), "%.2f", dv);
        if (n < 0 || (size_t)n >= sizeof(buf)) {
            return false;
        }
        char *dot = strchr(buf, '.');
        if (dot && strlen(dot + 1) == 2u && buf[n - 1] == '0') {
            buf[n - 1] = '\0';
        }
        return s2cp_schema_copy_str(out, cap, buf);
    }

    default:
        return false;
    }
}

bool s2cp_config_format_param_display(const s2cp_config_t *cfg,
                                      size_t index,
                                      bool ru,
                                      char *out,
                                      size_t cap) {
    if (!cfg || !out || cap == 0u || index >= S2CP_CFG_PARAM_COUNT) {
        return false;
    }
    const s2cp_cfg_param_desc_t *d = &kParamDescs[index];

    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL: {
        bool v = s2cp_schema_read_bool(cfg, d);
        return s2cp_schema_copy_str(out, cap, ru ? (v ? "ВКЛ" : "ВЫКЛ") : (v ? "ON" : "OFF"));
    }

    case S2CP_CFG_TYPE_BANNER_ENUM: {
        bool right = s2cp_schema_read_bool(cfg, d);
        return s2cp_schema_copy_str(out, cap, ru ? (right ? "Справа" : "Сверху") : (right ? "Right" : "Top"));
    }

    case S2CP_CFG_TYPE_I32_ENUM: {
        int32_t lv = s2cp_schema_read_i32(cfg, d);
        switch (lv) {
        case 0:
            return s2cp_schema_copy_str(out, cap, ru ? "0: Ошибки" : "0: Errors");
        case 1:
            return s2cp_schema_copy_str(out, cap, ru ? "1: Инфо" : "1: Info");
        case 2:
            return s2cp_schema_copy_str(out, cap, ru ? "2: Подробно" : "2: Verbose");
        case 3:
            return s2cp_schema_copy_str(out, cap, ru ? "3: Отладка" : "3: Debug");
        default:
            return s2cp_config_format_param_value(cfg, index, out, cap);
        }
    }

    case S2CP_CFG_TYPE_U32:
    case S2CP_CFG_TYPE_F32:
        return s2cp_config_format_param_value(cfg, index, out, cap);

    default:
        return false;
    }
}

bool s2cp_config_set_param_from_string(s2cp_config_t *cfg,
                                       size_t index,
                                       const char *raw_val,
                                       bool *out_clamped) {
    if (out_clamped) {
        *out_clamped = false;
    }
    if (!cfg || !raw_val || index >= S2CP_CFG_PARAM_COUNT) {
        return false;
    }

    while (*raw_val && s2cp_schema_is_space(*raw_val)) {
        ++raw_val;
    }
    size_t len = strlen(raw_val);
    while (len > 0u && s2cp_schema_is_space(raw_val[len - 1u])) {
        --len;
    }

    char trimmed[128];
    if (len == 0u || len >= sizeof(trimmed)) {
        return false;
    }
    memcpy(trimmed, raw_val, len);
    trimmed[len] = '\0';

    const s2cp_cfg_param_desc_t *d = &kParamDescs[index];
    s2cp_config_t tmp = *cfg;
    bool clamped = false;

    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL: {
        bool bv = false;
        if (!s2cp_schema_parse_bool_str(trimmed, &bv)) {
            return false;
        }
        s2cp_schema_write_bool(&tmp, d, bv);
        s2cp_config_sanitize(&tmp);
        break;
    }

    case S2CP_CFG_TYPE_BANNER_ENUM: {
        bool rv = false;
        if (!s2cp_schema_parse_banner_str(trimmed, &rv)) {
            return false;
        }
        s2cp_schema_write_bool(&tmp, d, rv);
        s2cp_config_sanitize(&tmp);
        break;
    }

    case S2CP_CFG_TYPE_U32: {
        uint32_t uv = 0u;
        bool overflow = false;
        if (!s2cp_schema_parse_u32_str(trimmed, &uv, &overflow)) {
            return false;
        }
        s2cp_schema_write_u32(&tmp, d, uv);
        s2cp_config_sanitize(&tmp);
        clamped = overflow || (s2cp_schema_read_u32(&tmp, d) != uv);
        break;
    }

    case S2CP_CFG_TYPE_I32_ENUM: {
        int32_t iv = 0;
        bool overflow = false;
        if (!s2cp_schema_parse_i32_str(trimmed, &iv, &overflow)) {
            return false;
        }
        s2cp_schema_write_i32(&tmp, d, iv);
        s2cp_config_sanitize(&tmp);
        clamped = overflow || (s2cp_schema_read_i32(&tmp, d) != iv);
        break;
    }

    case S2CP_CFG_TYPE_F32: {
        float fv = 0.0f;
        if (!s2cp_schema_parse_float_str(trimmed, &fv)) {
            return false;
        }
        s2cp_schema_write_f32(&tmp, d, fv);
        s2cp_config_sanitize(&tmp);
        clamped = (s2cp_schema_read_f32(&tmp, d) != fv);
        break;
    }

    default:
        return false;
    }

    *cfg = tmp;
    if (out_clamped) {
        *out_clamped = clamped;
    }
    return true;
}

bool s2cp_config_step_param(s2cp_config_t *cfg,
                            size_t index,
                            int direction,
                            bool coarse) {
    if (!cfg || index >= S2CP_CFG_PARAM_COUNT || direction == 0) {
        return false;
    }
    const s2cp_cfg_param_desc_t *d = &kParamDescs[index];
    int dir = (direction > 0) ? 1 : -1;

    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL:
    case S2CP_CFG_TYPE_BANNER_ENUM: {
        bool v = s2cp_schema_read_bool(cfg, d);
        s2cp_schema_write_bool(cfg, d, !v);
        break;
    }

    case S2CP_CFG_TYPE_I32_ENUM: {
        int32_t v = s2cp_schema_read_i32(cfg, d);
        int64_t next = (int64_t)v + (int64_t)dir;
        if (next < (int64_t)d->min_val) {
            next = (int64_t)d->min_val;
        } else if (next > (int64_t)d->max_val) {
            next = (int64_t)d->max_val;
        }
        s2cp_schema_write_i32(cfg, d, (int32_t)next);
        break;
    }

    case S2CP_CFG_TYPE_U32: {
        uint32_t v = s2cp_schema_read_u32(cfg, d);
        double step = coarse ? d->step_coarse : d->step_fine;
        double next = (double)v + (double)dir * step;
        if (next < d->min_val) {
            next = d->min_val;
        } else if (next > d->max_val) {
            next = d->max_val;
        }
        s2cp_schema_write_u32(cfg, d, (uint32_t)llround(next));
        break;
    }

    case S2CP_CFG_TYPE_F32: {
        float v = s2cp_schema_read_f32(cfg, d);
        double cur = isfinite(v) ? (double)v : d->min_val;
        double step = coarse ? d->step_coarse : d->step_fine;
        double next = cur + (double)dir * step;
        next = round(next * 100.0) / 100.0;
        if (next < d->min_val) {
            next = d->min_val;
        } else if (next > d->max_val) {
            next = d->max_val;
        }
        s2cp_schema_write_f32(cfg, d, (float)next);
        break;
    }

    default:
        return false;
    }

    s2cp_config_sanitize(cfg);
    return true;
}

bool s2cp_config_set_param_normalized(s2cp_config_t *cfg,
                                      size_t index,
                                      float t_0_to_1) {
    if (!cfg || index >= S2CP_CFG_PARAM_COUNT) {
        return false;
    }
    const s2cp_cfg_param_desc_t *d = &kParamDescs[index];
    double t = isfinite(t_0_to_1) ? (double)t_0_to_1 : 0.0;
    if (t < 0.0) {
        t = 0.0;
    } else if (t > 1.0) {
        t = 1.0;
    }

    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL:
    case S2CP_CFG_TYPE_BANNER_ENUM:
        s2cp_schema_write_bool(cfg, d, t >= 0.5);
        break;

    case S2CP_CFG_TYPE_I32_ENUM: {
        double raw = d->min_val + t * (d->max_val - d->min_val);
        long long iv = llround(raw);
        if (iv < (long long)d->min_val) {
            iv = (long long)d->min_val;
        } else if (iv > (long long)d->max_val) {
            iv = (long long)d->max_val;
        }
        s2cp_schema_write_i32(cfg, d, (int32_t)iv);
        break;
    }

    case S2CP_CFG_TYPE_U32: {
        double raw = d->min_val + t * (d->max_val - d->min_val);
        double q = raw;
        if (d->step_fine > 0.0) {
            q = d->min_val + round((raw - d->min_val) / d->step_fine) * d->step_fine;
        }
        if (q < d->min_val) {
            q = d->min_val;
        } else if (q > d->max_val) {
            q = d->max_val;
        }
        s2cp_schema_write_u32(cfg, d, (uint32_t)llround(q));
        break;
    }

    case S2CP_CFG_TYPE_F32: {
        double raw = d->min_val + t * (d->max_val - d->min_val);
        double q = raw;
        if (d->step_fine > 0.0) {
            q = d->min_val + round((raw - d->min_val) / d->step_fine) * d->step_fine;
        }
        q = round(q * 100.0) / 100.0;
        if (q < d->min_val) {
            q = d->min_val;
        } else if (q > d->max_val) {
            q = d->max_val;
        }
        s2cp_schema_write_f32(cfg, d, (float)q);
        break;
    }

    default:
        return false;
    }

    s2cp_config_sanitize(cfg);
    return true;
}

float s2cp_config_get_param_normalized(const s2cp_config_t *cfg, size_t index) {
    if (!cfg || index >= S2CP_CFG_PARAM_COUNT) {
        return 0.0f;
    }
    const s2cp_cfg_param_desc_t *d = &kParamDescs[index];
    if (d->max_val <= d->min_val) {
        return 0.0f;
    }

    double val = 0.0;
    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL:
    case S2CP_CFG_TYPE_BANNER_ENUM:
        return s2cp_schema_read_bool(cfg, d) ? 1.0f : 0.0f;
    case S2CP_CFG_TYPE_U32:
        val = (double)s2cp_schema_read_u32(cfg, d);
        break;
    case S2CP_CFG_TYPE_I32_ENUM:
        val = (double)s2cp_schema_read_i32(cfg, d);
        break;
    case S2CP_CFG_TYPE_F32: {
        float fv = s2cp_schema_read_f32(cfg, d);
        val = isfinite(fv) ? (double)fv : d->min_val;
        break;
    }
    default:
        return 0.0f;
    }

    double t = (val - d->min_val) / (d->max_val - d->min_val);
    if (t < 0.0) {
        t = 0.0;
    } else if (t > 1.0) {
        t = 1.0;
    }
    return (float)t;
}

static bool s2cp_schema_param_equal(const s2cp_config_t *a,
                                    const s2cp_config_t *b,
                                    const s2cp_cfg_param_desc_t *d) {
    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL:
    case S2CP_CFG_TYPE_BANNER_ENUM:
        return s2cp_schema_read_bool(a, d) == s2cp_schema_read_bool(b, d);
    case S2CP_CFG_TYPE_U32:
        return s2cp_schema_read_u32(a, d) == s2cp_schema_read_u32(b, d);
    case S2CP_CFG_TYPE_I32_ENUM:
        return s2cp_schema_read_i32(a, d) == s2cp_schema_read_i32(b, d);
    case S2CP_CFG_TYPE_F32: {
        float fa = s2cp_schema_read_f32(a, d);
        float fb = s2cp_schema_read_f32(b, d);
        if (!isfinite(fa) || !isfinite(fb)) {
            return false;
        }
        return fabsf(fa - fb) < 1e-6f;
    }
    default:
        return false;
    }
}

bool s2cp_config_equals(const s2cp_config_t *a, const s2cp_config_t *b) {
    if (!a || !b) {
        return false;
    }
    if (a == b) {
        return true;
    }
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (!s2cp_schema_param_equal(a, b, &kParamDescs[i])) {
            return false;
        }
    }
    return true;
}

bool s2cp_config_is_param_editable(size_t index, s2cp_session_mode_t mode) {
    if (index >= S2CP_CFG_PARAM_COUNT) {
        return false;
    }
    const s2cp_cfg_param_desc_t *d = &kParamDescs[index];
    switch (mode) {
    case S2CP_SESSION_MAIN_MENU:
    case S2CP_SESSION_LOBBY_HOST:
        return true;

    case S2CP_SESSION_LOBBY_CLIENT:
        return !d->host_authoritative;

    case S2CP_SESSION_IN_RUN_SOLO:
    case S2CP_SESSION_IN_RUN_HOST:
    case S2CP_SESSION_IN_RUN_CLIENT:
        if (d->category == S2CP_CFG_CAT_GAMEPLAY &&
            strcmp(d->ini_key, "HudBannerPosition") != 0) {
            return false;
        }
        return true;

    default:
        return false;
    }
}

bool s2cp_config_editable_equals(const s2cp_config_t *a,
                                 const s2cp_config_t *b,
                                 s2cp_session_mode_t mode) {
    if (!a || !b) {
        return false;
    }
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (s2cp_config_is_param_editable(i, mode) &&
            !s2cp_schema_param_equal(a, b, &kParamDescs[i])) {
            return false;
        }
    }
    return true;
}

static uint32_t s2cp_schema_fnv1a_32(const uint8_t *data, size_t len) {
    uint32_t hash = 0x811C9DC5u;
    for (size_t i = 0u; i < len; ++i) {
        hash ^= (uint32_t)data[i];
        hash *= 0x01000193u;
    }
    return hash;
}

static void s2cp_schema_write_f32_le(uint8_t *dst, float v) {
    uint32_t bits = 0u;
    memcpy(&bits, &v, sizeof(bits));
    dst[0] = (uint8_t)(bits & 0xFFu);
    dst[1] = (uint8_t)((bits >> 8) & 0xFFu);
    dst[2] = (uint8_t)((bits >> 16) & 0xFFu);
    dst[3] = (uint8_t)((bits >> 24) & 0xFFu);
}

static void s2cp_schema_copy_param(s2cp_config_t *dst,
                                   const s2cp_config_t *src,
                                   const s2cp_cfg_param_desc_t *d) {
    switch (d->type) {
    case S2CP_CFG_TYPE_BOOL:
    case S2CP_CFG_TYPE_BANNER_ENUM:
        s2cp_schema_write_bool(dst, d, s2cp_schema_read_bool(src, d));
        break;
    case S2CP_CFG_TYPE_U32:
        s2cp_schema_write_u32(dst, d, s2cp_schema_read_u32(src, d));
        break;
    case S2CP_CFG_TYPE_I32_ENUM:
        s2cp_schema_write_i32(dst, d, s2cp_schema_read_i32(src, d));
        break;
    case S2CP_CFG_TYPE_F32:
        s2cp_schema_write_f32(dst, d, s2cp_schema_read_f32(src, d));
        break;
    default:
        break;
    }
}

void s2cp_config_extract_sync(const s2cp_config_t *cfg,
                              uint16_t seq,
                              s2cp_config_sync_t *out_sync) {
    if (!out_sync) {
        return;
    }
    memset(out_sync, 0, sizeof(*out_sync));
    if (!cfg) {
        return;
    }

    s2cp_config_t clean = *cfg;
    s2cp_config_sanitize(&clean);

    out_sync->config_seq = (seq == 0u) ? 1u : seq;
    uint8_t flags = S2CP_CFG_SYNC_FLAG_AUTHORITATIVE;
    if (clean.enable_event_director) {
        flags |= S2CP_CFG_SYNC_BIT_EVENT_DIR;
    }
    if (clean.vanilla_balance) {
        flags |= S2CP_CFG_SYNC_BIT_VANILLA_BAL;
    }
    if (clean.fix_shield_drone_plating) {
        flags |= S2CP_CFG_SYNC_BIT_FIX_PLATING;
    }
    if (clean.enable_rival_squad) {
        flags |= S2CP_CFG_SYNC_BIT_RIVAL_SQUAD;
    }

    out_sync->flags                    = flags;
    out_sync->mimic_chest_chance_pct   = (uint8_t)clean.mimic_chest_chance_pct;
    out_sync->event_interval_sec       = clean.event_interval_sec;
    out_sync->chaos_event_interval_sec = clean.chaos_event_interval_sec;
    out_sync->event_entry_delay_sec    = (clean.event_entry_delay_sec == 0.0f) ? 0.0f : clean.event_entry_delay_sec;
    out_sync->chaos_scale              = clean.chaos_scale;
    out_sync->upgrade_kit_drop_scale   = (clean.upgrade_kit_drop_scale == 0.0f) ? 0.0f : clean.upgrade_kit_drop_scale;
    out_sync->elite_power_scale        = (clean.elite_power_scale == 0.0f) ? 0.0f : clean.elite_power_scale;
    out_sync->rival_squad_interval_sec = clean.rival_squad_interval_sec;

    uint8_t canon[30];
    canon[0] = (uint8_t)(out_sync->flags & S2CP_CFG_SYNC_CANONICAL_MASK);
    canon[1] = out_sync->mimic_chest_chance_pct;
    s2cp_schema_write_f32_le(canon + 2,  out_sync->event_interval_sec);
    s2cp_schema_write_f32_le(canon + 6,  out_sync->chaos_event_interval_sec);
    s2cp_schema_write_f32_le(canon + 10, out_sync->event_entry_delay_sec);
    s2cp_schema_write_f32_le(canon + 14, out_sync->chaos_scale);
    s2cp_schema_write_f32_le(canon + 18, out_sync->upgrade_kit_drop_scale);
    s2cp_schema_write_f32_le(canon + 22, out_sync->elite_power_scale);
    s2cp_schema_write_f32_le(canon + 26, out_sync->rival_squad_interval_sec);
    out_sync->config_hash = s2cp_schema_fnv1a_32(canon, sizeof(canon));
}

void s2cp_config_apply_host_gameplay(s2cp_config_t *dst,
                                     const s2cp_config_sync_t *src) {
    if (!dst || !src) {
        return;
    }
    if ((src->flags & S2CP_CFG_SYNC_FLAG_AUTHORITATIVE) == 0u) {
        return;
    }

    s2cp_config_t out = *dst;
    out.enable_event_director    = (src->flags & S2CP_CFG_SYNC_BIT_EVENT_DIR) != 0u;
    out.vanilla_balance          = (src->flags & S2CP_CFG_SYNC_BIT_VANILLA_BAL) != 0u;
    out.fix_shield_drone_plating = (src->flags & S2CP_CFG_SYNC_BIT_FIX_PLATING) != 0u;
    out.enable_rival_squad       = (src->flags & S2CP_CFG_SYNC_BIT_RIVAL_SQUAD) != 0u;
    out.mimic_chest_chance_pct   = (uint32_t)src->mimic_chest_chance_pct;
    out.event_interval_sec       = src->event_interval_sec;
    out.chaos_event_interval_sec = src->chaos_event_interval_sec;
    out.event_entry_delay_sec    = src->event_entry_delay_sec;
    out.chaos_scale              = src->chaos_scale;
    out.upgrade_kit_drop_scale   = src->upgrade_kit_drop_scale;
    out.elite_power_scale        = src->elite_power_scale;
    out.rival_squad_interval_sec = src->rival_squad_interval_sec;
    s2cp_config_sanitize(&out);
    *dst = out;
}

void s2cp_config_copy_host_gameplay(s2cp_config_t *dst,
                                    const s2cp_config_t *host_src) {
    if (!dst || !host_src) {
        return;
    }
    s2cp_config_t out = *dst;
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (kParamDescs[i].host_authoritative) {
            s2cp_schema_copy_param(&out, host_src, &kParamDescs[i]);
        }
    }
    s2cp_config_sanitize(&out);
    *dst = out;
}

void s2cp_config_save_local_preserving_host(s2cp_config_t *dst,
                                            const s2cp_config_t *local_base,
                                            const s2cp_config_t *draft,
                                            s2cp_session_mode_t mode) {
    if (!dst || !local_base || !draft) {
        return;
    }
    s2cp_config_t out = *local_base;
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (s2cp_config_is_param_editable(i, mode)) {
            s2cp_schema_copy_param(&out, draft, &kParamDescs[i]);
        }
    }
    s2cp_config_sanitize(&out);
    *dst = out;
}

bool s2cp_config_needs_restart(const s2cp_config_t *startup_cfg,
                               const s2cp_config_t *active_cfg) {
    if (!startup_cfg || !active_cfg) {
        return false;
    }
    for (size_t i = 0u; i < S2CP_CFG_PARAM_COUNT; ++i) {
        if (kParamDescs[i].requires_restart &&
            !s2cp_schema_param_equal(startup_cfg, active_cfg, &kParamDescs[i])) {
            return true;
        }
    }
    return false;
}

typedef struct s2cp_ini_writer {
    char  *buf;
    size_t cap;
    size_t len;
    bool   overflow;
} s2cp_ini_writer_t;

static void s2cp_writer_append(s2cp_ini_writer_t *w, const char *data, size_t n) {
    if (w->overflow || n == 0u) {
        return;
    }
    if (n > w->cap - 1u - w->len) {
        w->overflow = true;
        return;
    }
    memcpy(w->buf + w->len, data, n);
    w->len += n;
    w->buf[w->len] = '\0';
}

static void s2cp_writer_append_cstr(s2cp_ini_writer_t *w, const char *s) {
    if (s) {
        s2cp_writer_append(w, s, strlen(s));
    }
}

static int s2cp_schema_match_section(const char *s, size_t len) {
    if (len < 2u || s[0] != '[' || s[len - 1u] != ']') {
        return -1;
    }
    const char *inner = s + 1u;
    size_t inner_len = len - 2u;
    while (inner_len > 0u && s2cp_schema_is_space(*inner)) {
        ++inner;
        --inner_len;
    }
    while (inner_len > 0u && s2cp_schema_is_space(inner[inner_len - 1u])) {
        --inner_len;
    }
    if (s2cp_schema_strncasecmp_exact(inner, inner_len, "Netcode") == 0) {
        return (int)S2CP_CFG_CAT_NETCODE;
    }
    if (s2cp_schema_strncasecmp_exact(inner, inner_len, "Gameplay") == 0) {
        return (int)S2CP_CFG_CAT_GAMEPLAY;
    }
    if (s2cp_schema_strncasecmp_exact(inner, inner_len, "Diagnostics") == 0) {
        return (int)S2CP_CFG_CAT_DIAGNOSTICS;
    }
    return -2; /* Known-syntax unknown section */
}

static const char *s2cp_schema_section_literal(s2cp_cfg_category_t cat) {
    switch (cat) {
    case S2CP_CFG_CAT_NETCODE:
        return "Netcode";
    case S2CP_CFG_CAT_GAMEPLAY:
        return "Gameplay";
    case S2CP_CFG_CAT_DIAGNOSTICS:
        return "Diagnostics";
    default:
        return "";
    }
}

static void s2cp_schema_parse_line_spans(const char *text,
                                         size_t line_start,
                                         size_t line_end_raw,
                                         size_t *out_comment_pos,
                                         int *out_sec_match,
                                         int *out_param_idx,
                                         size_t *out_val_ws_start) {
    size_t comment_pos = line_end_raw;
    for (size_t i = line_start; i < line_end_raw; ++i) {
        if (text[i] == ';' || text[i] == '#') {
            comment_pos = i;
            break;
        }
    }

    size_t t_start = line_start;
    size_t t_end = comment_pos;
    while (t_start < t_end && s2cp_schema_is_space(text[t_start])) {
        ++t_start;
    }
    while (t_end > t_start && s2cp_schema_is_space(text[t_end - 1u])) {
        --t_end;
    }

    *out_comment_pos = comment_pos;
    *out_sec_match = -1;
    *out_param_idx = -1;
    *out_val_ws_start = t_end;

    if (t_start == t_end) {
        return;
    }

    if (text[t_start] == '[' && text[t_end - 1u] == ']') {
        *out_sec_match = s2cp_schema_match_section(text + t_start, t_end - t_start);
        return;
    }

    const char *eq = NULL;
    for (size_t i = t_start; i < t_end; ++i) {
        if (text[i] == '=') {
            eq = text + i;
            break;
        }
    }
    if (!eq) {
        return;
    }

    size_t k_start = t_start;
    size_t k_end = (size_t)(eq - text);
    while (k_end > k_start && s2cp_schema_is_space(text[k_end - 1u])) {
        --k_end;
    }
    *out_param_idx = s2cp_schema_find_param_n(text + k_start, k_end - k_start);
}

static bool s2cp_schema_line_is_blank(const char *text, size_t start, size_t end) {
    for (size_t i = start; i < end; ++i) {
        if (!s2cp_schema_is_space(text[i])) {
            return false;
        }
    }
    return true;
}

static void s2cp_writer_emit_kv(s2cp_ini_writer_t *w,
                                const s2cp_config_t *clean,
                                size_t idx,
                                const char *eol,
                                size_t eol_len) {
    char val_buf[64];
    if (!s2cp_config_format_param_value(clean, idx, val_buf, sizeof(val_buf))) {
        w->overflow = true;
        return;
    }
    s2cp_writer_append_cstr(w, kParamDescs[idx].ini_key);
    s2cp_writer_append(w, "=", 1u);
    s2cp_writer_append_cstr(w, val_buf);
    s2cp_writer_append(w, eol, eol_len);
}

bool s2cp_config_serialize_ini(const s2cp_config_t *cfg,
                               const char *existing_ini,
                               size_t existing_len,
                               char *out_buf,
                               size_t out_cap,
                               size_t *out_len) {
    if (out_len) {
        *out_len = 0u;
    }
    if (!cfg || !out_buf || out_cap == 0u) {
        return false;
    }
    if (existing_len > 0u && !existing_ini) {
        return false;
    }

    s2cp_config_t clean = *cfg;
    s2cp_config_sanitize(&clean);

    const char *src = existing_ini ? existing_ini : "";
    size_t start_pos = 0u;
    if (existing_len >= 3u &&
        (unsigned char)src[0] == 0xEFu &&
        (unsigned char)src[1] == 0xBBu &&
        (unsigned char)src[2] == 0xBFu) {
        start_pos = 3u;
    }

    /* Detect EOL style from first newline (default LF). */
    const char *eol = "\n";
    size_t eol_len = 1u;
    for (size_t i = start_pos; i < existing_len; ++i) {
        if (src[i] == '\n') {
            if (i > start_pos && src[i - 1u] == '\r') {
                eol = "\r\n";
                eol_len = 2u;
            }
            break;
        }
    }

    /* Pass 1: discover present keys and insertion points for known sections. */
    bool seen_key[S2CP_CFG_PARAM_COUNT];
    memset(seen_key, 0, sizeof(seen_key));

    bool sec_exists[S2CP_CFG_CAT_COUNT];
    size_t sec_insert_line[S2CP_CFG_CAT_COUNT];
    memset(sec_exists, 0, sizeof(sec_exists));
    memset(sec_insert_line, 0, sizeof(sec_insert_line));

    int cur_sec = -1;
    size_t line_idx = 0u;
    size_t pos = start_pos;
    while (pos < existing_len) {
        size_t line_start = pos;
        size_t nl_pos = pos;
        while (nl_pos < existing_len && src[nl_pos] != '\n') {
            ++nl_pos;
        }
        size_t line_end_raw = nl_pos;
        if (line_end_raw > line_start && src[line_end_raw - 1u] == '\r') {
            --line_end_raw;
        }
        pos = (nl_pos < existing_len && src[nl_pos] == '\n') ? (nl_pos + 1u) : nl_pos;

        size_t comment_pos = 0u;
        size_t val_ws_start = 0u;
        int sec_match = -1;
        int param_idx = -1;
        s2cp_schema_parse_line_spans(src, line_start, line_end_raw,
                                     &comment_pos, &sec_match, &param_idx, &val_ws_start);

        if (sec_match != -1) {
            if (sec_match >= 0 && sec_match < (int)S2CP_CFG_CAT_COUNT) {
                cur_sec = sec_match;
                sec_exists[cur_sec] = true;
                sec_insert_line[cur_sec] = line_idx;
            } else {
                cur_sec = -1;
            }
        } else {
            if (cur_sec >= 0 && cur_sec < (int)S2CP_CFG_CAT_COUNT &&
                !s2cp_schema_line_is_blank(src, line_start, line_end_raw)) {
                sec_insert_line[cur_sec] = line_idx;
            }
            if (param_idx >= 0) {
                seen_key[param_idx] = true;
            }
        }
        ++line_idx;
    }

    /* Pass 2: rewrite existing lines in-place and insert missing keys under known sections. */
    s2cp_ini_writer_t w = { out_buf, out_cap, 0u, false };
    out_buf[0] = '\0';

    line_idx = 0u;
    pos = start_pos;
    while (pos < existing_len && !w.overflow) {
        size_t line_start = pos;
        size_t nl_pos = pos;
        while (nl_pos < existing_len && src[nl_pos] != '\n') {
            ++nl_pos;
        }
        size_t line_end_raw = nl_pos;
        if (line_end_raw > line_start && src[line_end_raw - 1u] == '\r') {
            --line_end_raw;
        }
        size_t next_pos = (nl_pos < existing_len && src[nl_pos] == '\n') ? (nl_pos + 1u) : nl_pos;
        pos = next_pos;

        size_t comment_pos = 0u;
        size_t val_ws_start = 0u;
        int sec_match = -1;
        int param_idx = -1;
        s2cp_schema_parse_line_spans(src, line_start, line_end_raw,
                                     &comment_pos, &sec_match, &param_idx, &val_ws_start);

        if (param_idx >= 0) {
            char val_buf[64];
            if (!s2cp_config_format_param_value(&clean, (size_t)param_idx, val_buf, sizeof(val_buf))) {
                return false;
            }
            s2cp_writer_append_cstr(&w, kParamDescs[param_idx].ini_key);
            s2cp_writer_append(&w, "=", 1u);
            s2cp_writer_append_cstr(&w, val_buf);
            if (comment_pos < line_end_raw) {
                if (val_ws_start < comment_pos) {
                    s2cp_writer_append(&w, src + val_ws_start, comment_pos - val_ws_start);
                }
                s2cp_writer_append(&w, src + comment_pos, line_end_raw - comment_pos);
            }
            s2cp_writer_append(&w, src + line_end_raw, next_pos - line_end_raw);
        } else {
            s2cp_writer_append(&w, src + line_start, next_pos - line_start);
        }

        for (size_t s = 0u; s < S2CP_CFG_CAT_COUNT; ++s) {
            if (!sec_exists[s] || sec_insert_line[s] != line_idx) {
                continue;
            }
            bool any_missing = false;
            for (size_t k = 0u; k < S2CP_CFG_PARAM_COUNT; ++k) {
                if (kParamDescs[k].category == (s2cp_cfg_category_t)s && !seen_key[k]) {
                    any_missing = true;
                    break;
                }
            }
            if (!any_missing) {
                continue;
            }
            if (line_end_raw == next_pos) {
                s2cp_writer_append(&w, eol, eol_len);
            }
            for (size_t k = 0u; k < S2CP_CFG_PARAM_COUNT; ++k) {
                if (kParamDescs[k].category == (s2cp_cfg_category_t)s && !seen_key[k]) {
                    s2cp_writer_emit_kv(&w, &clean, k, eol, eol_len);
                    seen_key[k] = true;
                }
            }
        }

        ++line_idx;
    }

    /* Append any missing sections and remaining missing keys cleanly at EOF. */
    for (size_t s = 0u; s < S2CP_CFG_CAT_COUNT && !w.overflow; ++s) {
        bool any_missing = false;
        for (size_t k = 0u; k < S2CP_CFG_PARAM_COUNT; ++k) {
            if (kParamDescs[k].category == (s2cp_cfg_category_t)s && !seen_key[k]) {
                any_missing = true;
                break;
            }
        }
        if (!any_missing) {
            continue;
        }
        if (w.len > 0u) {
            if (w.buf[w.len - 1u] != '\n') {
                s2cp_writer_append(&w, eol, eol_len);
            }
            bool ends_with_blank =
                (w.len >= 2u && w.buf[w.len - 2u] == '\n') ||
                (w.len >= 3u && w.buf[w.len - 2u] == '\r' && w.buf[w.len - 3u] == '\n');
            if (!ends_with_blank) {
                s2cp_writer_append(&w, eol, eol_len);
            }
        }
        s2cp_writer_append(&w, "[", 1u);
        s2cp_writer_append_cstr(&w, s2cp_schema_section_literal((s2cp_cfg_category_t)s));
        s2cp_writer_append(&w, "]", 1u);
        s2cp_writer_append(&w, eol, eol_len);

        for (size_t k = 0u; k < S2CP_CFG_PARAM_COUNT; ++k) {
            if (kParamDescs[k].category == (s2cp_cfg_category_t)s && !seen_key[k]) {
                s2cp_writer_emit_kv(&w, &clean, k, eol, eol_len);
                seen_key[k] = true;
            }
        }
    }

    if (w.overflow) {
        return false;
    }
    if (out_len) {
        *out_len = w.len;
    }
    return true;
}

bool s2cp_config_save_file(const s2cp_config_t *cfg, const char *path) {
    if (!cfg || !path || !*path) {
        return false;
    }

    const size_t kBufCap = 65536u;
    size_t path_len = strlen(path);
    if (path_len + 5u > 4096u) {
        return false;
    }

    char tmp_path[4096];
    memcpy(tmp_path, path, path_len);
    memcpy(tmp_path + path_len, ".tmp", 5u);

    char *existing_buf = (char *)malloc(kBufCap);
    char *out_buf = (char *)malloc(kBufCap);
    if (!existing_buf || !out_buf) {
        free(existing_buf);
        free(out_buf);
        return false;
    }

    bool ok = false;
    size_t existing_len = 0u;
    size_t out_len = 0u;

#ifdef _WIN32
    WCHAR wpath[4096];
    WCHAR wtmp[4096];
    int wn = MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, (int)(sizeof(wpath) / sizeof(wpath[0])));
    int wtn = MultiByteToWideChar(CP_UTF8, 0, tmp_path, -1, wtmp, (int)(sizeof(wtmp) / sizeof(wtmp[0])));
    if (wn <= 0 || wtn <= 0) {
        goto cleanup;
    }

    FILE *rfp = _wfopen(wpath, L"rb");
    if (rfp) {
        existing_len = fread(existing_buf, 1u, kBufCap - 1u, rfp);
        fclose(rfp);
        existing_buf[existing_len] = '\0';
    }

    if (!s2cp_config_serialize_ini(cfg, existing_buf, existing_len, out_buf, kBufCap, &out_len)) {
        goto cleanup;
    }

    FILE *wfp = _wfopen(wtmp, L"wb");
    if (!wfp) {
        goto cleanup;
    }

    bool write_ok = (out_len == 0u || fwrite(out_buf, 1u, out_len, wfp) == out_len) &&
                    fflush(wfp) == 0 &&
                    !ferror(wfp);
    if (fclose(wfp) != 0) {
        write_ok = false;
    }
    if (!write_ok) {
        _wremove(wtmp);
        goto cleanup;
    }

    if (!MoveFileExW(wtmp, wpath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        _wremove(wtmp);
        goto cleanup;
    }
    ok = true;
#else
    FILE *rfp = fopen(path, "rb");
    if (rfp) {
        existing_len = fread(existing_buf, 1u, kBufCap - 1u, rfp);
        fclose(rfp);
        existing_buf[existing_len] = '\0';
    }

    if (!s2cp_config_serialize_ini(cfg, existing_buf, existing_len, out_buf, kBufCap, &out_len)) {
        goto cleanup;
    }

    FILE *wfp = fopen(tmp_path, "wb");
    if (!wfp) {
        goto cleanup;
    }

    bool write_ok = (out_len == 0u || fwrite(out_buf, 1u, out_len, wfp) == out_len) &&
                    fflush(wfp) == 0 &&
                    !ferror(wfp);
    if (fclose(wfp) != 0) {
        write_ok = false;
    }
    if (!write_ok) {
        remove(tmp_path);
        goto cleanup;
    }

    if (rename(tmp_path, path) != 0) {
        remove(tmp_path);
        goto cleanup;
    }
    ok = true;
#endif

cleanup:
    free(existing_buf);
    free(out_buf);
    return ok;
}
