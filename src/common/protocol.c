#include "protocol.h"

#include <math.h>
#include <string.h>

#define S2CP_FNV1A_32_OFFSET 0x811C9DC5u
#define S2CP_FNV1A_32_PRIME  0x01000193u
#define S2CP_FNV1A_64_OFFSET 0xCBF29CE484222325ULL
#define S2CP_FNV1A_64_PRIME  0x00000100000001B3ULL

#define S2CP_PAYLOAD_HANDSHAKE_LEN      24u
#define S2CP_PAYLOAD_HEARTBEAT_LEN      20u
#define S2CP_PAYLOAD_EVENT_TRIGGER_LEN  28u
#define S2CP_PAYLOAD_STATE_CHECKSUM_LEN 24u
#define S2CP_PAYLOAD_RESYNC_LEN         60u
#define S2CP_PAYLOAD_CHEST_EVENT_LEN    16u
#define S2CP_PAYLOAD_RIVAL_EVENT_LEN    26u

uint32_t s2cp_fnv1a_32_init(void) {
    return S2CP_FNV1A_32_OFFSET;
}

uint32_t s2cp_fnv1a_32_update(uint32_t hash, const void *data, size_t len) {
    if (!data || len == 0u) {
        return hash;
    }
    const uint8_t *bytes = (const uint8_t *)data;
    for (size_t i = 0; i < len; ++i) {
        hash ^= (uint32_t)bytes[i];
        hash *= S2CP_FNV1A_32_PRIME;
    }
    return hash;
}

uint32_t s2cp_fnv1a_32(const void *data, size_t len) {
    return s2cp_fnv1a_32_update(s2cp_fnv1a_32_init(), data, len);
}

uint64_t s2cp_fnv1a_64_init(void) {
    return S2CP_FNV1A_64_OFFSET;
}

uint64_t s2cp_fnv1a_64_update(uint64_t hash, const void *data, size_t len) {
    if (!data || len == 0u) {
        return hash;
    }
    const uint8_t *bytes = (const uint8_t *)data;
    for (size_t i = 0; i < len; ++i) {
        hash ^= (uint64_t)bytes[i];
        hash *= S2CP_FNV1A_64_PRIME;
    }
    return hash;
}

uint64_t s2cp_fnv1a_64(const void *data, size_t len) {
    return s2cp_fnv1a_64_update(s2cp_fnv1a_64_init(), data, len);
}

void s2cp_write_u16_le(uint8_t *dst, uint16_t val) {
    dst[0] = (uint8_t)(val & 0xFFu);
    dst[1] = (uint8_t)((val >> 8) & 0xFFu);
}

void s2cp_write_u32_le(uint8_t *dst, uint32_t val) {
    dst[0] = (uint8_t)(val & 0xFFu);
    dst[1] = (uint8_t)((val >> 8) & 0xFFu);
    dst[2] = (uint8_t)((val >> 16) & 0xFFu);
    dst[3] = (uint8_t)((val >> 24) & 0xFFu);
}

void s2cp_write_u64_le(uint8_t *dst, uint64_t val) {
    dst[0] = (uint8_t)(val & 0xFFu);
    dst[1] = (uint8_t)((val >> 8) & 0xFFu);
    dst[2] = (uint8_t)((val >> 16) & 0xFFu);
    dst[3] = (uint8_t)((val >> 24) & 0xFFu);
    dst[4] = (uint8_t)((val >> 32) & 0xFFu);
    dst[5] = (uint8_t)((val >> 40) & 0xFFu);
    dst[6] = (uint8_t)((val >> 48) & 0xFFu);
    dst[7] = (uint8_t)((val >> 56) & 0xFFu);
}

uint16_t s2cp_read_u16_le(const uint8_t *src) {
    return (uint16_t)((uint16_t)src[0] | ((uint16_t)src[1] << 8));
}

uint32_t s2cp_read_u32_le(const uint8_t *src) {
    return (uint32_t)src[0] |
           ((uint32_t)src[1] << 8) |
           ((uint32_t)src[2] << 16) |
           ((uint32_t)src[3] << 24);
}

uint64_t s2cp_read_u64_le(const uint8_t *src) {
    return (uint64_t)src[0] |
           ((uint64_t)src[1] << 8) |
           ((uint64_t)src[2] << 16) |
           ((uint64_t)src[3] << 24) |
           ((uint64_t)src[4] << 32) |
           ((uint64_t)src[5] << 40) |
           ((uint64_t)src[6] << 48) |
           ((uint64_t)src[7] << 56);
}

static uint32_t s2cp_float_to_bits(float v) {
    if (v == 0.0f) {
        v = 0.0f;
    }
    uint32_t bits = 0u;
    memcpy(&bits, &v, sizeof(bits));
    return bits;
}

static float s2cp_bits_to_float(uint32_t bits) {
    float v = 0.0f;
    memcpy(&v, &bits, sizeof(v));
    return v;
}

static bool s2cp_cfg_sync_validate_values(const s2cp_config_sync_t *cs) {
    if (!cs) {
        return false;
    }
    if (cs->mimic_chest_chance_pct > 100u) {
        return false;
    }
    if (!isfinite(cs->event_interval_sec) ||
        cs->event_interval_sec < 10.0f || cs->event_interval_sec > 600.0f) {
        return false;
    }
    if (!isfinite(cs->chaos_event_interval_sec) ||
        cs->chaos_event_interval_sec < 5.0f || cs->chaos_event_interval_sec > 600.0f) {
        return false;
    }
    if (!isfinite(cs->event_entry_delay_sec) ||
        cs->event_entry_delay_sec < 0.0f || cs->event_entry_delay_sec > 120.0f) {
        return false;
    }
    if (!isfinite(cs->chaos_scale) ||
        cs->chaos_scale < 0.25f || cs->chaos_scale > 4.0f) {
        return false;
    }
    if (!isfinite(cs->upgrade_kit_drop_scale) ||
        cs->upgrade_kit_drop_scale < 0.0f || cs->upgrade_kit_drop_scale > 1.0f) {
        return false;
    }
    if (!isfinite(cs->elite_power_scale) ||
        cs->elite_power_scale < 0.0f || cs->elite_power_scale > 3.0f) {
        return false;
    }
    if (!isfinite(cs->rival_squad_interval_sec) ||
        cs->rival_squad_interval_sec < 60.0f || cs->rival_squad_interval_sec > 900.0f) {
        return false;
    }
    return true;
}

uint32_t s2cp_config_sync_compute_hash(const s2cp_config_sync_t *sync) {
    if (!sync) {
        return 0u;
    }
    uint8_t canon[30];
    canon[0] = (uint8_t)(sync->flags & S2CP_CFG_SYNC_CANONICAL_MASK);
    canon[1] = sync->mimic_chest_chance_pct;
    s2cp_write_u32_le(canon + 2,  s2cp_float_to_bits(sync->event_interval_sec));
    s2cp_write_u32_le(canon + 6,  s2cp_float_to_bits(sync->chaos_event_interval_sec));
    s2cp_write_u32_le(canon + 10, s2cp_float_to_bits(sync->event_entry_delay_sec));
    s2cp_write_u32_le(canon + 14, s2cp_float_to_bits(sync->chaos_scale));
    s2cp_write_u32_le(canon + 18, s2cp_float_to_bits(sync->upgrade_kit_drop_scale));
    s2cp_write_u32_le(canon + 22, s2cp_float_to_bits(sync->elite_power_scale));
    s2cp_write_u32_le(canon + 26, s2cp_float_to_bits(sync->rival_squad_interval_sec));
    return s2cp_fnv1a_32(canon, sizeof(canon));
}

static uint16_t s2cp_expected_payload_len(uint8_t msg_type) {
    switch (msg_type) {
        case S2CP_MSG_HANDSHAKE:      return S2CP_PAYLOAD_HANDSHAKE_LEN;
        case S2CP_MSG_HEARTBEAT:      return S2CP_PAYLOAD_HEARTBEAT_LEN;
        case S2CP_MSG_EVENT_TRIGGER:  return S2CP_PAYLOAD_EVENT_TRIGGER_LEN;
        case S2CP_MSG_STATE_CHECKSUM: return S2CP_PAYLOAD_STATE_CHECKSUM_LEN;
        case S2CP_MSG_RESYNC:         return S2CP_PAYLOAD_RESYNC_LEN;
        case S2CP_MSG_CHEST_EVENT:    return S2CP_PAYLOAD_CHEST_EVENT_LEN;
        case S2CP_MSG_RIVAL_EVENT:    return S2CP_PAYLOAD_RIVAL_EVENT_LEN;
        case S2CP_MSG_CONFIG_SYNC:    return S2CP_PAYLOAD_CONFIG_SYNC_LEN;
        default:                      return 0u;
    }
}

bool s2cp_is_control_frame(const uint8_t *buf, size_t len) {
    if (!buf || len < S2CP_HEADER_SIZE) {
        return false;
    }
    if (buf[0] != (uint8_t)S2CP_WIRE_TAG) {
        return false;
    }
    return s2cp_read_u32_le(buf + 1) == S2CP_MAGIC;
}

s2cp_status_t s2cp_encode_frame(const s2cp_frame_t *frame,
                                uint8_t *out_buf,
                                size_t out_cap,
                                size_t *out_len) {
    if (!frame || !out_buf || !out_len) {
        return S2CP_ERR_INVALID_ARG;
    }

    uint16_t payload_len = s2cp_expected_payload_len(frame->msg_type);
    if (payload_len == 0u || payload_len > S2CP_MAX_PAYLOAD_SIZE) {
        return S2CP_ERR_BAD_TYPE;
    }

    size_t total_len = (size_t)S2CP_HEADER_SIZE + (size_t)payload_len + (size_t)S2CP_TRAILER_SIZE;
    if (out_cap < total_len) {
        return S2CP_ERR_BUFFER_TOO_SMALL;
    }

    /* Wire header (12 bytes) */
    out_buf[0] = (uint8_t)S2CP_WIRE_TAG;
    s2cp_write_u32_le(out_buf + 1, S2CP_MAGIC);
    out_buf[5] = (uint8_t)S2CP_PROTOCOL_VERSION;
    out_buf[6] = frame->msg_type;
    out_buf[7] = frame->flags;
    s2cp_write_u16_le(out_buf + 8, payload_len);
    s2cp_write_u16_le(out_buf + 10, 0u);

    uint8_t *p = out_buf + S2CP_HEADER_SIZE;
    switch (frame->msg_type) {
        case S2CP_MSG_HANDSHAKE: {
            const s2cp_handshake_t *hs = &frame->body.handshake;
            s2cp_write_u16_le(p + 0, hs->proto_ver);
            p[2] = hs->platform;
            p[3] = hs->flags;
            s2cp_write_u32_le(p + 4, hs->mod_hash);
            s2cp_write_u32_le(p + 8, hs->depot_hash);
            s2cp_write_u32_le(p + 12, hs->game_build);
            s2cp_write_u64_le(p + 16, hs->session_nonce);
            break;
        }
        case S2CP_MSG_HEARTBEAT: {
            const s2cp_heartbeat_t *hb = &frame->body.heartbeat;
            s2cp_write_u32_le(p + 0, hb->seq);
            s2cp_write_u64_le(p + 4, hb->timestamp_ms);
            s2cp_write_u32_le(p + 12, hb->rtt_ms);
            s2cp_write_u32_le(p + 16, hb->flags);
            break;
        }
        case S2CP_MSG_EVENT_TRIGGER: {
            const s2cp_event_trigger_t *ev = &frame->body.event_trigger;
            s2cp_write_u32_le(p + 0, ev->event_seq);
            s2cp_write_u16_le(p + 4, ev->event_id);
            s2cp_write_u16_le(p + 6, ev->intensity_bps);
            s2cp_write_u32_le(p + 8, ev->tick);
            s2cp_write_u32_le(p + 12, ev->target_entity_id);
            s2cp_write_u32_le(p + 16, ev->param);
            s2cp_write_u64_le(p + 20, ev->rng_seed);
            break;
        }
        case S2CP_MSG_STATE_CHECKSUM: {
            const s2cp_state_checksum_t *cs = &frame->body.state_checksum;
            s2cp_write_u32_le(p + 0, cs->tick);
            s2cp_write_u32_le(p + 4, cs->level_seed);
            s2cp_write_u16_le(p + 8, cs->player_count);
            s2cp_write_u16_le(p + 10, cs->flags);
            s2cp_write_u32_le(p + 12, cs->last_event_seq);
            s2cp_write_u64_le(p + 16, cs->state_hash64);
            break;
        }
        case S2CP_MSG_RESYNC: {
            const s2cp_resync_msg_t *rs = &frame->body.resync;
            if (rs->op < (uint8_t)S2CP_RESYNC_OP_REQUEST ||
                rs->op > (uint8_t)S2CP_RESYNC_OP_EVENT_REPLAY) {
                return S2CP_ERR_INVALID_ARG;
            }
            p[0] = rs->op;
            p[1] = rs->flags;
            p[2] = rs->difficulty_slot_count;
            p[3] = rs->reserved;
            s2cp_write_u16_le(p + 4, rs->floor_index);
            s2cp_write_u16_le(p + 6, rs->last_event_id);
            s2cp_write_u32_le(p + 8, rs->req_seq);
            s2cp_write_u32_le(p + 12, rs->server_tick);
            s2cp_write_u32_le(p + 16, rs->level_seed);
            s2cp_write_u32_le(p + 20, rs->director_elapsed_ms);
            s2cp_write_u32_le(p + 24, rs->director_cooldown_ms);
            s2cp_write_u32_le(p + 28, rs->last_event_seq);
            s2cp_write_u64_le(p + 32, rs->active_mod_mask_lo);
            s2cp_write_u64_le(p + 40, rs->active_mod_mask_hi);
            s2cp_write_u64_le(p + 48, rs->director_rng_state);
            s2cp_write_u32_le(p + 56, rs->kill_count_total);
            break;
        }
        case S2CP_MSG_CHEST_EVENT: {
            const s2cp_chest_event_t *ce = &frame->body.chest_event;
            if (ce->kind != 1u && ce->kind != 2u) {
                return S2CP_ERR_INVALID_ARG;
            }
            s2cp_write_u64_le(p + 0, ce->chest_key);
            p[8] = ce->kind;
            p[9] = ce->variant;
            s2cp_write_u16_le(p + 10, ce->flags);
            s2cp_write_u32_le(p + 12, ce->opener_entity_id);
            break;
        }
        case S2CP_MSG_RIVAL_EVENT: {
            const s2cp_rival_event_t *re = &frame->body.rival_event;
            if (re->event_kind > (uint8_t)S2CP_RIVAL_EVENT_EXPIRED ||
                re->squad_size < 1u || re->squad_size > 4u ||
                re->floor_tier < 1u || re->floor_tier > 3u ||
                re->module_count < 1u || re->module_count > 2u) {
                return S2CP_ERR_INVALID_ARG;
            }
            s2cp_write_u32_le(p + 0, re->level_seed);
            p[4] = re->event_kind;
            p[5] = re->squad_size;
            p[6] = re->floor_tier;
            p[7] = re->module_count;
            s2cp_write_u16_le(p + 8, re->bounty_credits);
            for (uint32_t i = 0u; i < 4u; ++i) {
                if (i < (uint32_t)re->squad_size) {
                    if (re->roles[i] > 7u ||
                        re->perks_a[i] > 9u ||
                        (re->perks_b[i] > 9u && re->perks_b[i] != (uint8_t)S2CP_RIVAL_PERK_NONE_WIRE) ||
                        re->weapons[i] > 9u) {
                        return S2CP_ERR_INVALID_ARG;
                    }
                    p[10u + i] = re->roles[i];
                    p[14u + i] = re->perks_a[i];
                    p[18u + i] = re->perks_b[i];
                    p[22u + i] = re->weapons[i];
                } else {
                    p[10u + i] = 0u;
                    p[14u + i] = 0u;
                    p[18u + i] = 0u;
                    p[22u + i] = 0u;
                }
            }
            break;
        }
        case S2CP_MSG_CONFIG_SYNC: {
            const s2cp_config_sync_t *cs = &frame->body.config_sync;
            uint8_t mode_bits = (uint8_t)(cs->flags &
                (S2CP_CFG_SYNC_FLAG_AUTHORITATIVE | S2CP_CFG_SYNC_FLAG_REQUEST));
            if (mode_bits == 0u ||
                mode_bits == (uint8_t)(S2CP_CFG_SYNC_FLAG_AUTHORITATIVE | S2CP_CFG_SYNC_FLAG_REQUEST) ||
                (cs->flags & S2CP_CFG_SYNC_RESERVED_MASK) != 0u) {
                return S2CP_ERR_INVALID_ARG;
            }
            if (mode_bits == S2CP_CFG_SYNC_FLAG_REQUEST) {
                if (cs->config_seq != 0u) {
                    return S2CP_ERR_INVALID_ARG;
                }
                memset(p, 0, S2CP_PAYLOAD_CONFIG_SYNC_LEN);
                p[2] = cs->flags;
            } else {
                if (cs->config_seq == 0u || !s2cp_cfg_sync_validate_values(cs)) {
                    return S2CP_ERR_INVALID_ARG;
                }
                s2cp_write_u16_le(p + 0, cs->config_seq);
                p[2] = cs->flags;
                p[3] = cs->mimic_chest_chance_pct;
                s2cp_write_u32_le(p + 4,  s2cp_float_to_bits(cs->event_interval_sec));
                s2cp_write_u32_le(p + 8,  s2cp_float_to_bits(cs->chaos_event_interval_sec));
                s2cp_write_u32_le(p + 12, s2cp_float_to_bits(cs->event_entry_delay_sec));
                s2cp_write_u32_le(p + 16, s2cp_float_to_bits(cs->chaos_scale));
                s2cp_write_u32_le(p + 20, s2cp_float_to_bits(cs->upgrade_kit_drop_scale));
                s2cp_write_u32_le(p + 24, s2cp_float_to_bits(cs->elite_power_scale));
                s2cp_write_u32_le(p + 28, s2cp_float_to_bits(cs->rival_squad_interval_sec));
                s2cp_write_u32_le(p + 32, s2cp_config_sync_compute_hash(cs));
            }
            break;
        }
        default:
            return S2CP_ERR_BAD_TYPE;
    }

    uint32_t frame_hash = s2cp_fnv1a_32(out_buf, (size_t)S2CP_HEADER_SIZE + (size_t)payload_len);
    s2cp_write_u32_le(out_buf + S2CP_HEADER_SIZE + payload_len, frame_hash);
    *out_len = total_len;
    return S2CP_OK;
}

s2cp_status_t s2cp_decode_frame(const uint8_t *in_buf,
                                size_t in_len,
                                s2cp_frame_t *out_frame) {
    if (!in_buf || !out_frame) {
        return S2CP_ERR_INVALID_ARG;
    }
    if (in_len < (size_t)S2CP_HEADER_SIZE + (size_t)S2CP_TRAILER_SIZE) {
        return S2CP_ERR_TRUNCATED;
    }
    if (in_buf[0] != (uint8_t)S2CP_WIRE_TAG) {
        return S2CP_ERR_BAD_TAG;
    }
    if (s2cp_read_u32_le(in_buf + 1) != S2CP_MAGIC) {
        return S2CP_ERR_BAD_MAGIC;
    }
    if (in_buf[5] != (uint8_t)S2CP_PROTOCOL_VERSION) {
        return S2CP_ERR_UNSUPPORTED_VER;
    }

    uint8_t msg_type = in_buf[6];
    uint16_t expected_len = s2cp_expected_payload_len(msg_type);
    if (expected_len == 0u) {
        return S2CP_ERR_BAD_TYPE;
    }

    uint16_t wire_payload_len = s2cp_read_u16_le(in_buf + 8);
    if (wire_payload_len != expected_len || wire_payload_len > S2CP_MAX_PAYLOAD_SIZE) {
        return S2CP_ERR_BAD_LENGTH;
    }

    size_t total_len = (size_t)S2CP_HEADER_SIZE + (size_t)wire_payload_len + (size_t)S2CP_TRAILER_SIZE;
    if (in_len < total_len) {
        return S2CP_ERR_TRUNCATED;
    }

    uint32_t expected_hash = s2cp_fnv1a_32(in_buf, (size_t)S2CP_HEADER_SIZE + (size_t)wire_payload_len);
    uint32_t wire_hash = s2cp_read_u32_le(in_buf + S2CP_HEADER_SIZE + wire_payload_len);
    if (expected_hash != wire_hash) {
        return S2CP_ERR_CHECKSUM_MISMATCH;
    }

    memset(out_frame, 0, sizeof(*out_frame));
    out_frame->msg_type = msg_type;
    out_frame->flags = in_buf[7];

    const uint8_t *p = in_buf + S2CP_HEADER_SIZE;
    switch (msg_type) {
        case S2CP_MSG_HANDSHAKE: {
            s2cp_handshake_t *hs = &out_frame->body.handshake;
            hs->proto_ver = s2cp_read_u16_le(p + 0);
            hs->platform = p[2];
            hs->flags = p[3];
            hs->mod_hash = s2cp_read_u32_le(p + 4);
            hs->depot_hash = s2cp_read_u32_le(p + 8);
            hs->game_build = s2cp_read_u32_le(p + 12);
            hs->session_nonce = s2cp_read_u64_le(p + 16);
            break;
        }
        case S2CP_MSG_HEARTBEAT: {
            s2cp_heartbeat_t *hb = &out_frame->body.heartbeat;
            hb->seq = s2cp_read_u32_le(p + 0);
            hb->timestamp_ms = s2cp_read_u64_le(p + 4);
            hb->rtt_ms = s2cp_read_u32_le(p + 12);
            hb->flags = s2cp_read_u32_le(p + 16);
            break;
        }
        case S2CP_MSG_EVENT_TRIGGER: {
            s2cp_event_trigger_t *ev = &out_frame->body.event_trigger;
            ev->event_seq = s2cp_read_u32_le(p + 0);
            ev->event_id = s2cp_read_u16_le(p + 4);
            ev->intensity_bps = s2cp_read_u16_le(p + 6);
            ev->tick = s2cp_read_u32_le(p + 8);
            ev->target_entity_id = s2cp_read_u32_le(p + 12);
            ev->param = s2cp_read_u32_le(p + 16);
            ev->rng_seed = s2cp_read_u64_le(p + 20);
            break;
        }
        case S2CP_MSG_STATE_CHECKSUM: {
            s2cp_state_checksum_t *cs = &out_frame->body.state_checksum;
            cs->tick = s2cp_read_u32_le(p + 0);
            cs->level_seed = s2cp_read_u32_le(p + 4);
            cs->player_count = s2cp_read_u16_le(p + 8);
            cs->flags = s2cp_read_u16_le(p + 10);
            cs->last_event_seq = s2cp_read_u32_le(p + 12);
            cs->state_hash64 = s2cp_read_u64_le(p + 16);
            break;
        }
        case S2CP_MSG_RESYNC: {
            s2cp_resync_msg_t *rs = &out_frame->body.resync;
            rs->op                    = p[0];
            rs->flags                 = p[1];
            rs->difficulty_slot_count = p[2];
            rs->reserved              = p[3];
            rs->floor_index           = s2cp_read_u16_le(p + 4);
            rs->last_event_id         = s2cp_read_u16_le(p + 6);
            rs->req_seq               = s2cp_read_u32_le(p + 8);
            rs->server_tick           = s2cp_read_u32_le(p + 12);
            rs->level_seed            = s2cp_read_u32_le(p + 16);
            rs->director_elapsed_ms   = s2cp_read_u32_le(p + 20);
            rs->director_cooldown_ms  = s2cp_read_u32_le(p + 24);
            rs->last_event_seq        = s2cp_read_u32_le(p + 28);
            rs->active_mod_mask_lo    = s2cp_read_u64_le(p + 32);
            rs->active_mod_mask_hi    = s2cp_read_u64_le(p + 40);
            rs->director_rng_state    = s2cp_read_u64_le(p + 48);
            rs->kill_count_total      = s2cp_read_u32_le(p + 56);
            if (rs->op < (uint8_t)S2CP_RESYNC_OP_REQUEST ||
                rs->op > (uint8_t)S2CP_RESYNC_OP_EVENT_REPLAY) {
                return S2CP_ERR_BAD_LENGTH;
            }
            break;
        }
        case S2CP_MSG_CHEST_EVENT: {
            s2cp_chest_event_t *ce = &out_frame->body.chest_event;
            ce->chest_key        = s2cp_read_u64_le(p + 0);
            ce->kind             = p[8];
            ce->variant          = p[9];
            ce->flags            = s2cp_read_u16_le(p + 10);
            ce->opener_entity_id = s2cp_read_u32_le(p + 12);
            if (ce->kind != 1u && ce->kind != 2u) {
                return S2CP_ERR_BAD_LENGTH;
            }
            break;
        }
        case S2CP_MSG_RIVAL_EVENT: {
            s2cp_rival_event_t *re = &out_frame->body.rival_event;
            re->level_seed     = s2cp_read_u32_le(p + 0);
            re->event_kind     = p[4];
            re->squad_size     = p[5];
            re->floor_tier     = p[6];
            re->module_count   = p[7];
            re->bounty_credits = s2cp_read_u16_le(p + 8);
            if (re->event_kind > (uint8_t)S2CP_RIVAL_EVENT_EXPIRED ||
                re->squad_size < 1u || re->squad_size > 4u ||
                re->floor_tier < 1u || re->floor_tier > 3u ||
                re->module_count < 1u || re->module_count > 2u) {
                return S2CP_ERR_BAD_LENGTH;
            }
            for (uint32_t i = 0u; i < 4u; ++i) {
                if (i < (uint32_t)re->squad_size) {
                    re->roles[i]   = p[10u + i];
                    re->perks_a[i] = p[14u + i];
                    re->perks_b[i] = p[18u + i];
                    re->weapons[i] = p[22u + i];
                    if (re->roles[i] > 7u ||
                        re->perks_a[i] > 9u ||
                        (re->perks_b[i] > 9u && re->perks_b[i] != (uint8_t)S2CP_RIVAL_PERK_NONE_WIRE) ||
                        re->weapons[i] > 9u) {
                        return S2CP_ERR_BAD_LENGTH;
                    }
                } else {
                    re->roles[i]   = 0u;
                    re->perks_a[i] = 0u;
                    re->perks_b[i] = 0u;
                    re->weapons[i] = 0u;
                }
            }
            break;
        }
        case S2CP_MSG_CONFIG_SYNC: {
            s2cp_config_sync_t *cs = &out_frame->body.config_sync;
            uint16_t seq = s2cp_read_u16_le(p + 0);
            uint8_t flags = p[2];
            uint8_t mode_bits = (uint8_t)(flags &
                (S2CP_CFG_SYNC_FLAG_AUTHORITATIVE | S2CP_CFG_SYNC_FLAG_REQUEST));
            if (mode_bits == 0u ||
                mode_bits == (uint8_t)(S2CP_CFG_SYNC_FLAG_AUTHORITATIVE | S2CP_CFG_SYNC_FLAG_REQUEST) ||
                (flags & S2CP_CFG_SYNC_RESERVED_MASK) != 0u) {
                return S2CP_ERR_BAD_LENGTH;
            }
            cs->config_seq = seq;
            cs->flags      = flags;
            if (mode_bits == S2CP_CFG_SYNC_FLAG_REQUEST) {
                if (seq != 0u) {
                    return S2CP_ERR_BAD_LENGTH;
                }
                /* Settings payload bytes p[3..35] are ignored for REQUEST. */
            } else {
                if (seq == 0u) {
                    return S2CP_ERR_BAD_LENGTH;
                }
                cs->mimic_chest_chance_pct   = p[3];
                cs->event_interval_sec       = s2cp_bits_to_float(s2cp_read_u32_le(p + 4));
                cs->chaos_event_interval_sec = s2cp_bits_to_float(s2cp_read_u32_le(p + 8));
                cs->event_entry_delay_sec    = s2cp_bits_to_float(s2cp_read_u32_le(p + 12));
                cs->chaos_scale              = s2cp_bits_to_float(s2cp_read_u32_le(p + 16));
                cs->upgrade_kit_drop_scale   = s2cp_bits_to_float(s2cp_read_u32_le(p + 20));
                cs->elite_power_scale        = s2cp_bits_to_float(s2cp_read_u32_le(p + 24));
                cs->rival_squad_interval_sec = s2cp_bits_to_float(s2cp_read_u32_le(p + 28));
                cs->config_hash              = s2cp_read_u32_le(p + 32);

                if (!s2cp_cfg_sync_validate_values(cs)) {
                    return S2CP_ERR_BAD_LENGTH;
                }
                if (cs->config_hash != s2cp_config_sync_compute_hash(cs)) {
                    return S2CP_ERR_CHECKSUM_MISMATCH;
                }
            }
            break;
        }
        default:
            return S2CP_ERR_BAD_TYPE;
    }

    return S2CP_OK;
}

static bool s2cp_is_valid_platform(uint8_t platform) {
    return platform == (uint8_t)S2CP_PLATFORM_WINDOWS ||
           platform == (uint8_t)S2CP_PLATFORM_LINUX_PROTON;
}

s2cp_handshake_compat_t s2cp_validate_handshake(const s2cp_handshake_t *local_hs,
                                                const s2cp_handshake_t *remote_hs) {
    if (!local_hs || !remote_hs) {
        return S2CP_COMPAT_INVALID;
    }
    if (!s2cp_is_valid_platform(local_hs->platform) ||
        !s2cp_is_valid_platform(remote_hs->platform)) {
        return S2CP_COMPAT_INVALID;
    }
    if (local_hs->proto_ver == 0u || local_hs->proto_ver != remote_hs->proto_ver) {
        return S2CP_COMPAT_PROTO_MISMATCH;
    }
    if (local_hs->mod_hash != remote_hs->mod_hash) {
        return S2CP_COMPAT_MOD_HASH_MISMATCH;
    }
    if (local_hs->depot_hash != remote_hs->depot_hash) {
        return S2CP_COMPAT_DEPOT_HASH_MISMATCH;
    }
    return S2CP_COMPAT_OK;
}

const char *s2cp_platform_name(uint8_t platform) {
    switch (platform) {
        case S2CP_PLATFORM_WINDOWS:      return "Windows-Steam";
        case S2CP_PLATFORM_LINUX_PROTON: return "Linux-Proton";
        default:                         return "Unknown";
    }
}

const char *s2cp_status_str(s2cp_status_t status) {
    switch (status) {
        case S2CP_OK:                    return "OK";
        case S2CP_ERR_INVALID_ARG:       return "INVALID_ARG";
        case S2CP_ERR_BUFFER_TOO_SMALL:  return "BUFFER_TOO_SMALL";
        case S2CP_ERR_BAD_TAG:           return "BAD_TAG";
        case S2CP_ERR_BAD_MAGIC:         return "BAD_MAGIC";
        case S2CP_ERR_UNSUPPORTED_VER:   return "UNSUPPORTED_VER";
        case S2CP_ERR_BAD_TYPE:          return "BAD_TYPE";
        case S2CP_ERR_BAD_LENGTH:        return "BAD_LENGTH";
        case S2CP_ERR_TRUNCATED:         return "TRUNCATED";
        case S2CP_ERR_CHECKSUM_MISMATCH: return "CHECKSUM_MISMATCH";
        default:                         return "UNKNOWN";
    }
}
