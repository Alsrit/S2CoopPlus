#ifndef S2CP_CHEST_DIRECTOR_H
#define S2CP_CHEST_DIRECTOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S2CP_CHEST_MAX_TRACKED 64u
#define S2CP_CHEST_MAX_CLAIMED 8u
#define S2CP_CHEST_BUFF_COUNT  10u
#define S2CP_CHEST_MIMIC_COUNT 3u

typedef enum s2cp_chest_kind_e {
    S2CP_CHEST_NONE      = 0,
    S2CP_CHEST_BUFF_STAT = 1,
    S2CP_CHEST_MIMIC     = 2
} s2cp_chest_kind_t;

typedef struct s2cp_chest_entry {
    bool     occupied;
    uint64_t chest_key;
    uint8_t  kind;
    uint8_t  variant;
    bool     mimic_triggered;
    uint8_t  claimed_count;
    uint32_t claimed_entity_ids[S2CP_CHEST_MAX_CLAIMED];
} s2cp_chest_entry_t;

typedef struct s2cp_chest_director {
    uint32_t           level_seed;
    uint32_t           mimic_chance_pct;
    s2cp_chest_entry_t entries[S2CP_CHEST_MAX_TRACKED];
} s2cp_chest_director_t;

uint64_t s2cp_chest_compute_key(uint32_t cfg_id, float world_x, float world_z);

void s2cp_chest_director_reset(s2cp_chest_director_t *cd,
                               uint32_t level_seed,
                               uint32_t mimic_chance_pct);

s2cp_chest_kind_t s2cp_chest_classify(const s2cp_chest_director_t *cd,
                                      uint64_t chest_key,
                                      uint8_t *out_variant);

bool s2cp_chest_try_trigger_mimic(s2cp_chest_director_t *cd,
                                  uint64_t chest_key,
                                  uint8_t *out_variant);

bool s2cp_chest_is_mimic_triggered(const s2cp_chest_director_t *cd,
                                   uint64_t chest_key);

void s2cp_chest_mark_mimic_remote(s2cp_chest_director_t *cd,
                                  uint64_t chest_key,
                                  uint8_t variant);

bool s2cp_chest_try_claim_buff(s2cp_chest_director_t *cd,
                               uint64_t chest_key,
                               uint32_t entity_id,
                               uint8_t *out_variant);

bool s2cp_chest_is_buff_claimed(const s2cp_chest_director_t *cd,
                                uint64_t chest_key,
                                uint32_t entity_id);

bool s2cp_chest_try_claim_squad_buff(s2cp_chest_director_t *cd,
                                     uint64_t chest_key,
                                     const uint32_t *entity_ids,
                                     size_t count,
                                     uint8_t *out_variant);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_CHEST_DIRECTOR_H */
