#ifndef S2CP_EVENT_DIRECTOR_H
#define S2CP_EVENT_DIRECTOR_H

#include "protocol.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum s2cp_event_id {
    EVT_NONE                 = 0,
    EVT_CHAMBER_OVERPRESSURE = 1,
    EVT_HUNTER_SQUAD         = 2,
    EVT_ORBITAL_LOCK         = 3,
    EVT_THERMAL_RUPTURE      = 4,
    EVT_SHIELD_INTERFERENCE  = 5,
    EVT_CHASSIS_BREACH       = 6,
    EVT_RIGGED_DROP          = 7,
    EVT_GRID_BLACKOUT        = 8,
    EVT_ACIDIC_FALLOUT       = 9,
    EVT_SNIPER_OVERWATCH     = 10,
    EVT_MAGAZINE_LOCK        = 11,
    EVT_SHOCK_ASSAULT        = 12,
    EVT_MAX_COUNT            = 13
} s2cp_event_id_t;

typedef struct s2cp_event_info {
    s2cp_event_id_t id;
    const char     *code_name;
    const char     *depot_action_id;
    const char     *title_en;
    const char     *desc_en;
    const char     *title_ru;
    const char     *desc_ru;
    float           base_cooldown_sec;
    uint8_t         priority;
} s2cp_event_info_t;

typedef struct s2cp_game_snapshot {
    uint32_t tick;
    uint32_t kill_count_total;
    uint32_t kills_in_last_10s;
    uint32_t terror_level;
    uint16_t player_count;
    bool     any_player_overheating;
    bool     any_player_downed;
    float    min_player_health_pct;
    float    coop_min_ally_distance_m;
    bool     boss_just_killed;
    bool     chaos_protocol_active;
    float    event_cadence_scale;
    uint32_t primary_target_entity_id;
    uint32_t overheat_target_entity_id;
} s2cp_game_snapshot_t;

typedef struct s2cp_triggered_event {
    s2cp_event_id_t          event_id;
    uint32_t                 event_seq;
    uint32_t                 tick;
    uint64_t                 sub_seed;
    uint32_t                 sub_roll_u32;
    uint32_t                 param;
    uint32_t                 target_entity_id;
    uint16_t                 intensity_bps;
    const s2cp_event_info_t *info;
} s2cp_triggered_event_t;

typedef struct s2cp_event_director {
    uint64_t        rng_state;
    uint32_t        level_seed;
    float           level_time_sec;
    uint32_t        next_event_seq;
    float           cooldown_remaining[EVT_MAX_COUNT];
    float           global_cooldown_remaining;
    float           coop_proximity_accum_sec;
    float           next_hunter_time_sec;
    float           next_orbital_time_sec;
    float           next_blackout_time_sec;
    float           next_sniper_time_sec;
    float           next_shock_time_sec;
    uint32_t        last_drop_kill_milestone;
    s2cp_event_id_t last_event_id;
    s2cp_event_id_t prev_event_id;
    uint32_t        trigger_counts[EVT_MAX_COUNT];
    uint32_t        total_triggers;
    bool            enabled;
} s2cp_event_director_t;

/* Pure local SplitMix64 PRNG helpers. */
uint64_t s2cp_splitmix64_next(uint64_t *state);
uint32_t s2cp_splitmix64_range_u32(uint64_t *state, uint32_t min_inc, uint32_t max_inc);

/* Initialize or reset director for a level seed. */
void s2cp_event_director_init(s2cp_event_director_t *dir,
                              uint32_t level_seed,
                              bool enabled);

/* Host simulation step: evaluates local conditions and triggers at most one event per step. */
bool s2cp_event_director_step(s2cp_event_director_t *dir,
                              float dt_sec,
                              const s2cp_game_snapshot_t *snap,
                              s2cp_triggered_event_t *out_evt);

/* Convert a triggered event into an S2CP wire payload. */
void s2cp_event_to_wire(const s2cp_triggered_event_t *evt,
                        s2cp_event_trigger_t *out_wire);

/* Client application of host-broadcast wire event with bit-identical sub-roll computation. */
bool s2cp_event_director_apply_remote(s2cp_event_director_t *dir,
                                      const s2cp_event_trigger_t *wire_evt,
                                      s2cp_triggered_event_t *out_evt);

/* Lookup metadata (EN/RU HUD strings, depot action sub-ID, cooldown). */
const s2cp_event_info_t *s2cp_event_get_info(s2cp_event_id_t id);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_EVENT_DIRECTOR_H */
