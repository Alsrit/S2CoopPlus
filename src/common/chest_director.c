#include "chest_director.h"
#include "event_director.h"
#include "protocol.h"

#include <math.h>
#include <string.h>

static const s2cp_chest_entry_t *chest_find_const(const s2cp_chest_director_t *cd,
                                                  uint64_t chest_key) {
    if (!cd || chest_key == 0ULL) {
        return NULL;
    }
    for (size_t i = 0u; i < S2CP_CHEST_MAX_TRACKED; ++i) {
        if (cd->entries[i].occupied && cd->entries[i].chest_key == chest_key) {
            return &cd->entries[i];
        }
    }
    return NULL;
}

static s2cp_chest_entry_t *chest_find_or_create(s2cp_chest_director_t *cd,
                                                uint64_t chest_key) {
    if (!cd || chest_key == 0ULL) {
        return NULL;
    }
    size_t free_idx = S2CP_CHEST_MAX_TRACKED;
    size_t evict_idx = S2CP_CHEST_MAX_TRACKED;
    for (size_t i = 0u; i < S2CP_CHEST_MAX_TRACKED; ++i) {
        s2cp_chest_entry_t *e = &cd->entries[i];
        if (e->occupied) {
            if (e->chest_key == chest_key) {
                return e;
            }
            if (!e->mimic_triggered && e->claimed_count == 0u &&
                evict_idx == S2CP_CHEST_MAX_TRACKED) {
                evict_idx = i;
            }
        } else if (free_idx == S2CP_CHEST_MAX_TRACKED) {
            free_idx = i;
        }
    }

    size_t dst_idx = (free_idx < S2CP_CHEST_MAX_TRACKED) ? free_idx : evict_idx;
    if (dst_idx >= S2CP_CHEST_MAX_TRACKED) {
        return NULL;
    }

    s2cp_chest_entry_t *dst = &cd->entries[dst_idx];
    memset(dst, 0, sizeof(*dst));
    uint8_t variant = 0u;
    s2cp_chest_kind_t kind = s2cp_chest_classify(cd, chest_key, &variant);
    dst->occupied  = true;
    dst->chest_key = chest_key;
    dst->kind      = (uint8_t)kind;
    dst->variant   = variant;
    return dst;
}

uint64_t s2cp_chest_compute_key(uint32_t cfg_id, float world_x, float world_z) {
    double dx = isfinite(world_x) ? ((double)world_x * 2.0) : 0.0;
    double dz = isfinite(world_z) ? ((double)world_z * 2.0) : 0.0;
    int32_t qx = (int32_t)llround(dx);
    int32_t qz = (int32_t)llround(dz);

    uint8_t buf[12];
    s2cp_write_u32_le(buf + 0, cfg_id);
    s2cp_write_u32_le(buf + 4, (uint32_t)qx);
    s2cp_write_u32_le(buf + 8, (uint32_t)qz);

    uint64_t h = s2cp_fnv1a_64(buf, sizeof(buf));
    return (h != 0ULL) ? h : 1ULL;
}

void s2cp_chest_director_reset(s2cp_chest_director_t *cd,
                               uint32_t level_seed,
                               uint32_t mimic_chance_pct) {
    if (!cd) {
        return;
    }
    memset(cd, 0, sizeof(*cd));
    cd->level_seed       = level_seed;
    cd->mimic_chance_pct = (mimic_chance_pct > 100u) ? 100u : mimic_chance_pct;
}

s2cp_chest_kind_t s2cp_chest_classify(const s2cp_chest_director_t *cd,
                                      uint64_t chest_key,
                                      uint8_t *out_variant) {
    if (out_variant) {
        *out_variant = 0u;
    }
    if (!cd || chest_key == 0ULL) {
        return S2CP_CHEST_NONE;
    }

    uint64_t z = (uint64_t)cd->level_seed ^ chest_key;
    uint64_t roll = s2cp_splitmix64_next(&z);

    if ((roll % 100ULL) < (uint64_t)cd->mimic_chance_pct) {
        if (out_variant) {
            *out_variant = (uint8_t)((roll >> 16) % (uint64_t)S2CP_CHEST_MIMIC_COUNT);
        }
        return S2CP_CHEST_MIMIC;
    }

    if (out_variant) {
        *out_variant = (uint8_t)((roll >> 16) % (uint64_t)S2CP_CHEST_BUFF_COUNT);
    }
    return S2CP_CHEST_BUFF_STAT;
}

bool s2cp_chest_try_trigger_mimic(s2cp_chest_director_t *cd,
                                  uint64_t chest_key,
                                  uint8_t *out_variant) {
    if (out_variant) {
        *out_variant = 0u;
    }
    s2cp_chest_entry_t *e = chest_find_or_create(cd, chest_key);
    if (!e || e->kind != (uint8_t)S2CP_CHEST_MIMIC) {
        return false;
    }
    if (e->mimic_triggered) {
        return false;
    }
    e->mimic_triggered = true;
    if (out_variant) {
        *out_variant = e->variant;
    }
    return true;
}

bool s2cp_chest_is_mimic_triggered(const s2cp_chest_director_t *cd,
                                   uint64_t chest_key) {
    const s2cp_chest_entry_t *e = chest_find_const(cd, chest_key);
    return (e != NULL && e->mimic_triggered);
}

void s2cp_chest_mark_mimic_remote(s2cp_chest_director_t *cd,
                                  uint64_t chest_key,
                                  uint8_t variant) {
    s2cp_chest_entry_t *e = chest_find_or_create(cd, chest_key);
    if (!e) {
        return;
    }
    e->kind            = (uint8_t)S2CP_CHEST_MIMIC;
    e->variant         = (uint8_t)(variant % S2CP_CHEST_MIMIC_COUNT);
    e->mimic_triggered = true;
}

static bool chest_has_claimed_entity(const s2cp_chest_entry_t *e, uint32_t entity_id) {
    for (uint8_t i = 0u; i < e->claimed_count && i < S2CP_CHEST_MAX_CLAIMED; ++i) {
        if (e->claimed_entity_ids[i] == entity_id) {
            return true;
        }
    }
    return false;
}

bool s2cp_chest_try_claim_buff(s2cp_chest_director_t *cd,
                               uint64_t chest_key,
                               uint32_t entity_id,
                               uint8_t *out_variant) {
    if (out_variant) {
        *out_variant = 0u;
    }
    if (!cd || chest_key == 0ULL || entity_id == 0u) {
        return false;
    }
    s2cp_chest_entry_t *e = chest_find_or_create(cd, chest_key);
    if (!e || e->kind != (uint8_t)S2CP_CHEST_BUFF_STAT) {
        return false;
    }
    if (chest_has_claimed_entity(e, entity_id)) {
        return false;
    }
    if (e->claimed_count >= S2CP_CHEST_MAX_CLAIMED) {
        return false;
    }
    e->claimed_entity_ids[e->claimed_count++] = entity_id;
    if (out_variant) {
        *out_variant = e->variant;
    }
    return true;
}

bool s2cp_chest_is_buff_claimed(const s2cp_chest_director_t *cd,
                                uint64_t chest_key,
                                uint32_t entity_id) {
    if (!cd || chest_key == 0ULL || entity_id == 0u) {
        return false;
    }
    const s2cp_chest_entry_t *e = chest_find_const(cd, chest_key);
    if (!e) {
        return false;
    }
    return chest_has_claimed_entity(e, entity_id);
}

bool s2cp_chest_try_claim_squad_buff(s2cp_chest_director_t *cd,
                                     uint64_t chest_key,
                                     const uint32_t *entity_ids,
                                     size_t count,
                                     uint8_t *out_variant) {
    if (out_variant) {
        *out_variant = 0u;
    }
    if (!cd || chest_key == 0ULL || !entity_ids || count == 0u) {
        return false;
    }
    s2cp_chest_entry_t *e = chest_find_or_create(cd, chest_key);
    if (!e || e->kind != (uint8_t)S2CP_CHEST_BUFF_STAT) {
        return false;
    }
    if (e->claimed_count > 0u) {
        return false;
    }
    for (size_t i = 0u; i < count && e->claimed_count < S2CP_CHEST_MAX_CLAIMED; ++i) {
        uint32_t eid = entity_ids[i];
        if (eid == 0u || chest_has_claimed_entity(e, eid)) {
            continue;
        }
        e->claimed_entity_ids[e->claimed_count++] = eid;
    }
    if (e->claimed_count == 0u) {
        return false;
    }
    if (out_variant) {
        *out_variant = e->variant;
    }
    return true;
}
