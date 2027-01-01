#ifndef S2CP_PROTOCOL_H
#define S2CP_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Transport-agnostic S2CoopPlus control frame tag and magic ('S','2','C','P' LE). */
#define S2CP_WIRE_TAG          0xF9u
#define S2CP_MAGIC             0x50433253u
#define S2CP_PROTOCOL_VERSION  1u

/* Wire header = 12 bytes, wire integrity trailer = 4 bytes (FNV-1a 32). */
#define S2CP_HEADER_SIZE       12u
#define S2CP_TRAILER_SIZE      4u
#define S2CP_MAX_PAYLOAD_SIZE  64u
#define S2CP_MAX_FRAME_SIZE    (S2CP_HEADER_SIZE + S2CP_MAX_PAYLOAD_SIZE + S2CP_TRAILER_SIZE)

typedef enum s2cp_msg_type {
    S2CP_MSG_HANDSHAKE      = 1,
    S2CP_MSG_HEARTBEAT      = 2,
    S2CP_MSG_EVENT_TRIGGER  = 3,
    S2CP_MSG_STATE_CHECKSUM = 4,
    S2CP_MSG_RESYNC         = 5,
    S2CP_MSG_CHEST_EVENT    = 6,
    S2CP_MSG_RIVAL_EVENT    = 7,
    S2CP_MSG_CONFIG_SYNC    = 8
} s2cp_msg_type_t;

/* Capability bits stored in s2cp_handshake_t.flags (backward-compatible with v1.1/v1.2 flags == 0). */
#define S2CP_CAP_HARDENED_N1_N6  (1u << 0)
#define S2CP_CAP_PING_PONG       (1u << 1)
#define S2CP_CAP_RECONNECT_V1    (1u << 2)
#define S2CP_CAP_6_MOD_SLOTS     (1u << 3)
#define S2CP_CAP_CONFIG_SYNC     (1u << 4)

/* Heartbeat flags stored in s2cp_heartbeat_t.flags. */
#define S2CP_HB_FLAG_PING        0x01u
#define S2CP_HB_FLAG_PONG        0x02u
#define S2CP_HB_FLAG_REJOIN_OK   0x04u
#define S2CP_HB_FLAG_HOST_GRACE  0x08u

/* Resync operations & flags for S2CP_MSG_RESYNC. */
typedef enum s2cp_resync_op {
    S2CP_RESYNC_OP_REQUEST      = 1,
    S2CP_RESYNC_OP_SNAPSHOT     = 2,
    S2CP_RESYNC_OP_EVENT_REPLAY = 3
} s2cp_resync_op_t;

#define S2CP_RESYNC_FLAG_FLOOR_CLEARED    0x01u
#define S2CP_RESYNC_FLAG_SUSPEND_TRIGGERS 0x02u

/* Chest event flags stored in s2cp_chest_event_t.flags. */
#define S2CP_CHEST_FLAG_SQUAD_GRANT       1u
#define S2CP_CHEST_FLAG_LOCK_CHEST        2u

typedef enum s2cp_platform {
    S2CP_PLATFORM_UNKNOWN      = 0,
    S2CP_PLATFORM_WINDOWS      = 1,
    S2CP_PLATFORM_LINUX_PROTON = 2
} s2cp_platform_t;

typedef enum s2cp_status {
    S2CP_OK                   = 0,
    S2CP_ERR_INVALID_ARG      = -1,
    S2CP_ERR_BUFFER_TOO_SMALL = -2,
    S2CP_ERR_BAD_TAG          = -3,
    S2CP_ERR_BAD_MAGIC        = -4,
    S2CP_ERR_UNSUPPORTED_VER  = -5,
    S2CP_ERR_BAD_TYPE         = -6,
    S2CP_ERR_BAD_LENGTH       = -7,
    S2CP_ERR_TRUNCATED        = -8,
    S2CP_ERR_CHECKSUM_MISMATCH = -9
} s2cp_status_t;

typedef enum s2cp_handshake_compat {
    S2CP_COMPAT_OK                 = 0,
    S2CP_COMPAT_INVALID            = 1,
    S2CP_COMPAT_PROTO_MISMATCH     = 2,
    S2CP_COMPAT_MOD_HASH_MISMATCH  = 3,
    S2CP_COMPAT_DEPOT_HASH_MISMATCH = 4
} s2cp_handshake_compat_t;

/* Fixed wire size: 24 bytes */
typedef struct s2cp_handshake {
    uint16_t proto_ver;
    uint8_t  platform;
    uint8_t  flags;
    uint32_t mod_hash;
    uint32_t depot_hash;
    uint32_t game_build;
    uint64_t session_nonce;
} s2cp_handshake_t;

/* Fixed wire size: 20 bytes */
typedef struct s2cp_heartbeat {
    uint32_t seq;
    uint64_t timestamp_ms;
    uint32_t rtt_ms;
    uint32_t flags;
} s2cp_heartbeat_t;

/* Fixed wire size: 28 bytes */
typedef struct s2cp_event_trigger {
    uint32_t event_seq;
    uint16_t event_id;
    uint16_t intensity_bps;
    uint32_t tick;
    uint32_t target_entity_id;
    uint32_t param;
    uint64_t rng_seed;
} s2cp_event_trigger_t;

/* Fixed wire size: 24 bytes */
typedef struct s2cp_state_checksum {
    uint32_t tick;
    uint32_t level_seed;
    uint16_t player_count;
    uint16_t flags;
    uint32_t last_event_seq;
    uint64_t state_hash64;
} s2cp_state_checksum_t;

/* Fixed wire size: 60 bytes (total frame 76 bytes <= S2CP_MAX_FRAME_SIZE 80) */
typedef struct s2cp_resync_msg {
    uint8_t  op;
    uint8_t  flags;
    uint8_t  difficulty_slot_count;
    uint8_t  reserved;
    uint16_t floor_index;
    uint16_t last_event_id;
    uint32_t req_seq;
    uint32_t server_tick;
    uint32_t level_seed;
    uint32_t director_elapsed_ms;
    uint32_t director_cooldown_ms;
    uint32_t last_event_seq;
    uint64_t active_mod_mask_lo;
    uint64_t active_mod_mask_hi;
    uint64_t director_rng_state;
    uint32_t kill_count_total;
} s2cp_resync_msg_t;

/* Fixed wire size: 16 bytes */
typedef struct s2cp_chest_event {
    uint64_t chest_key;
    uint8_t  kind;
    uint8_t  variant;
    uint16_t flags;
    uint32_t opener_entity_id;
} s2cp_chest_event_t;

/* Rival event kinds stored in s2cp_rival_event_t.event_kind. */
#define S2CP_RIVAL_EVENT_DEPLOYED         0u
#define S2CP_RIVAL_EVENT_ELIMINATED       1u
#define S2CP_RIVAL_EVENT_EXPIRED          2u
#define S2CP_RIVAL_PERK_NONE_WIRE         0xFFu

/* Fixed wire size: 26 bytes */
typedef struct s2cp_rival_event {
    uint32_t level_seed;
    uint8_t  event_kind;
    uint8_t  squad_size;
    uint8_t  floor_tier;
    uint8_t  module_count;
    uint16_t bounty_credits;
    uint8_t  roles[4];
    uint8_t  perks_a[4];
    uint8_t  perks_b[4];
    uint8_t  weapons[4];
} s2cp_rival_event_t;

/* Config sync wire payload length and flags for S2CP_MSG_CONFIG_SYNC (36B payload / 52B frame). */
#define S2CP_PAYLOAD_CONFIG_SYNC_LEN     36u
#define S2CP_CFG_SYNC_FLAG_AUTHORITATIVE 0x01u
#define S2CP_CFG_SYNC_FLAG_REQUEST       0x02u
#define S2CP_CFG_SYNC_BIT_EVENT_DIR      0x04u
#define S2CP_CFG_SYNC_BIT_VANILLA_BAL    0x08u
#define S2CP_CFG_SYNC_BIT_FIX_PLATING    0x10u
#define S2CP_CFG_SYNC_BIT_RIVAL_SQUAD    0x20u
#define S2CP_CFG_SYNC_CANONICAL_MASK     0x3Cu
#define S2CP_CFG_SYNC_RESERVED_MASK      0xC0u

#if defined(__cplusplus)
static_assert(S2CP_PAYLOAD_CONFIG_SYNC_LEN <= S2CP_MAX_PAYLOAD_SIZE, "CONFIG_SYNC exceeds 64B");
#else
_Static_assert(S2CP_PAYLOAD_CONFIG_SYNC_LEN <= S2CP_MAX_PAYLOAD_SIZE, "CONFIG_SYNC exceeds 64B");
#endif

/* Fixed wire size: 36 bytes (total frame 52 bytes <= S2CP_MAX_FRAME_SIZE 80) */
typedef struct s2cp_config_sync {
    uint16_t config_seq;
    uint8_t  flags;
    uint8_t  mimic_chest_chance_pct;
    float    event_interval_sec;
    float    chaos_event_interval_sec;
    float    event_entry_delay_sec;
    float    chaos_scale;
    float    upgrade_kit_drop_scale;
    float    elite_power_scale;
    float    rival_squad_interval_sec;
    uint32_t config_hash;
} s2cp_config_sync_t;

typedef struct s2cp_frame {
    uint8_t msg_type;
    uint8_t flags;
    union {
        s2cp_handshake_t      handshake;
        s2cp_heartbeat_t      heartbeat;
        s2cp_event_trigger_t  event_trigger;
        s2cp_state_checksum_t state_checksum;
        s2cp_resync_msg_t     resync;
        s2cp_chest_event_t    chest_event;
        s2cp_rival_event_t    rival_event;
        s2cp_config_sync_t    config_sync;
    } body;
} s2cp_frame_t;

/* FNV-1a 32-bit and 64-bit hashes (deterministic across all platforms). */
uint32_t s2cp_fnv1a_32_init(void);
uint32_t s2cp_fnv1a_32_update(uint32_t hash, const void *data, size_t len);
uint32_t s2cp_fnv1a_32(const void *data, size_t len);

uint64_t s2cp_fnv1a_64_init(void);
uint64_t s2cp_fnv1a_64_update(uint64_t hash, const void *data, size_t len);
uint64_t s2cp_fnv1a_64(const void *data, size_t len);

/* Explicit little-endian serialization helpers. */
void s2cp_write_u16_le(uint8_t *dst, uint16_t val);
void s2cp_write_u32_le(uint8_t *dst, uint32_t val);
void s2cp_write_u64_le(uint8_t *dst, uint64_t val);
uint16_t s2cp_read_u16_le(const uint8_t *src);
uint32_t s2cp_read_u32_le(const uint8_t *src);
uint64_t s2cp_read_u64_le(const uint8_t *src);

/* Quick check on raw network frame buffer before full decode. */
bool s2cp_is_control_frame(const uint8_t *buf, size_t len);

/* Encode/decode full S2CP control frame with zero struct-padding on the wire. */
s2cp_status_t s2cp_encode_frame(const s2cp_frame_t *frame,
                                uint8_t *out_buf,
                                size_t out_cap,
                                size_t *out_len);

s2cp_status_t s2cp_decode_frame(const uint8_t *in_buf,
                                size_t in_len,
                                s2cp_frame_t *out_frame);

/* Canonical FNV-1a 32-bit hash over the 12 host-authoritative config values. */
uint32_t s2cp_config_sync_compute_hash(const s2cp_config_sync_t *sync);

/* Cross-platform Linux Proton <-> Windows Steam handshake compatibility check. */
s2cp_handshake_compat_t s2cp_validate_handshake(const s2cp_handshake_t *local_hs,
                                                const s2cp_handshake_t *remote_hs);

const char *s2cp_platform_name(uint8_t platform);
const char *s2cp_status_str(s2cp_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_PROTOCOL_H */
