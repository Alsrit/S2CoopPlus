#ifndef S2CP_EVENT_DIRECTOR_H
#define S2CP_EVENT_DIRECTOR_H

#include "protocol.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S2CP_EVENT_CAPACITY     64u
#define S2CP_EVENT_MAX_ANY_OF   4u
#define S2CP_MAX_LIVING_PLAYERS 8u
#define S2CP_RECENT_HISTORY_LEN 8u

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
    EVT_MAX_COUNT            = 13,
    EVT_DYNAMIC_CAPACITY     = 64
} s2cp_event_id_t;

typedef enum s2cp_exec_scope {
    S2CP_EXEC_LOCAL_ALL_PEERS       = 0,
    S2CP_EXEC_HOST_ONLY_WORLD_SPAWN = 1
} s2cp_exec_scope_t;

typedef enum s2cp_target_policy {
    S2CP_TARGET_PRIMARY_LOWEST_HP  = 0,
    S2CP_TARGET_ALL_PLAYERS        = 1,
    S2CP_TARGET_LIVING_PLAYERS     = 2,
    S2CP_TARGET_OVERHEAT_PLAYER    = 3,
    S2CP_TARGET_HOST_RANDOM_LIVING = 4,
    S2CP_TARGET_ENTITY_ONLY        = 5
} s2cp_target_policy_t;

typedef struct s2cp_trigger_clause {
    float    min_time_sec;
    float    min_scaled_time_sec;
    uint32_t min_terror;
    uint32_t min_kills_total;
    uint32_t min_kills_10s;
    bool     or_boss_killed;
} s2cp_trigger_clause_t;

typedef struct s2cp_event_trigger_spec {
    uint16_t              min_players;
    bool                  require_no_downed;
    bool                  require_overheat;
    bool                  require_crisis;
    float                 require_hp_below;
    float                 min_coop_prox_sec;
    uint32_t              kill_milestone_step;
    bool                  or_boss_killed;
    uint32_t              timer_init_min;
    uint32_t              timer_init_max;
    uint32_t              timer_repeat_min;
    uint32_t              timer_repeat_max;
    float                 min_time_sec;
    float                 min_scaled_time_sec;
    uint32_t              min_terror;
    uint32_t              min_kills_total;
    uint32_t              min_kills_10s;
    uint8_t               any_of_count;
    s2cp_trigger_clause_t any_of[S2CP_EVENT_MAX_ANY_OF];
} s2cp_event_trigger_spec_t;

typedef struct s2cp_event_info {
    s2cp_event_id_t           id;
    const char               *code_name;
    const char               *depot_action_id;
    const char               *title_en;
    const char               *desc_en;
    const char               *title_ru;
    const char               *desc_ru;
    uint32_t                  depot_action_subid;
    uint32_t                  client_local_action_subid;
    bool                      client_local_on_host;
    s2cp_exec_scope_t         exec_scope;
    s2cp_target_policy_t      target_policy;
    s2cp_target_policy_t      local_target_policy;
    bool                      chaos_second_target;
    bool                      crisis_priority;
    float                     base_cooldown_sec;
    uint8_t                   priority;
    s2cp_event_trigger_spec_t trigger;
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
    uint32_t living_player_entity_ids[S2CP_MAX_LIVING_PLAYERS];
    uint8_t  living_player_count;
    bool     floor_cleared;    /* true once host/game determines the current floor is cleared */
    bool     suspend_triggers; /* non-latching pause (menu/tutorial/non-Running state or zero-hostile debounce) */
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

typedef struct s2cp_event_exec_plan {
    uint32_t             primary_action_subid;
    s2cp_target_policy_t primary_target_policy;
    bool                 apply_chaos_second_target;
    uint32_t             local_action_subid;
    s2cp_target_policy_t local_target_policy;
    bool                 show_hud_banner;
} s2cp_event_exec_plan_t;

typedef struct s2cp_event_director {
    uint64_t        rng_state;
    uint32_t        level_seed;
    float           level_time_sec;
    uint32_t        next_event_seq;
    float           cooldown_remaining[S2CP_EVENT_CAPACITY];
    float           global_cooldown_remaining;
    float           coop_proximity_accum_sec;
    float           next_timer_sec[S2CP_EVENT_CAPACITY];
    uint32_t        last_kill_milestone[S2CP_EVENT_CAPACITY];
    s2cp_event_id_t last_event_id;
    s2cp_event_id_t prev_event_id;
    s2cp_event_id_t recent_history[S2CP_RECENT_HISTORY_LEN]; /* [0]=most recent (last_event_id), ... */
    uint8_t         recent_history_count;
    uint32_t        trigger_counts[S2CP_EVENT_CAPACITY];
    uint32_t        total_triggers;
    bool            enabled;
    bool            floor_cleared; /* latched true until s2cp_event_director_init() on next floor */
    float           event_interval_sec;       /* Base global cooldown in normal mode (default 120.0f) */
    float           chaos_event_interval_sec; /* Base global cooldown under Chaos Protocol 203 (default 60.0f) */
    float           entry_delay_sec;          /* Floor entry grace delay (default 0.0f in init; 25.0f via config) */
} s2cp_event_director_t;

/* Pure local SplitMix64 PRNG helpers. */
uint64_t s2cp_splitmix64_next(uint64_t *state);
uint32_t s2cp_splitmix64_range_u32(uint64_t *state, uint32_t min_inc, uint32_t max_inc);

/* Data-driven event registry (up to 63 events from S2CoopPlus_events.json, fallback to 12 built-ins). */
void     s2cp_event_registry_reset_builtin(void);
bool     s2cp_event_registry_load_json(const char *json_buf, size_t len);
bool     s2cp_event_registry_load_file(const char *file_path);
size_t   s2cp_event_registry_count(void);
uint16_t s2cp_event_registry_max_id(void);
bool     s2cp_event_registry_is_external(void);

/* Deterministic cross-platform FNV-1a 32-bit hash of Depot 777001_1001 tree (sorted, CRLF->LF). */
bool s2cp_compute_depot_tree_hash(const char *depot_dir,
                                  uint32_t *out_hash,
                                  size_t *out_file_count);

/* Initialize or reset director for a level seed (clean state, deterministic). */
void s2cp_event_director_init(s2cp_event_director_t *dir,
                              uint32_t level_seed,
                              bool enabled);

/* Transition to a new level/floor while preserving anti-repeat rotation state:
 * - preserve_run_counts=true  (next floor in same run): preserves trigger_counts, total_triggers,
 *   and recent_history[S2CP_RECENT_HISTORY_LEN], applying a floor-entry grace cooldown to recently
 *   triggered events so early-reactive events do not repeat at the start of every floor.
 * - preserve_run_counts=false (new run in same session): resets trigger_counts/total_triggers,
 *   while preserving recent_history[S2CP_RECENT_HISTORY_LEN] and floor-entry grace cooldowns
 *   so consecutive runs do not open with the same events.
 * Preserves configured event_interval_sec / chaos_event_interval_sec. */
void s2cp_event_director_reset_level(s2cp_event_director_t *dir,
                                     uint32_t level_seed,
                                     bool enabled,
                                     bool preserve_run_counts);

/* Mix additional host-only entropy salt into rng_state and re-roll initial level timers.
 * Deterministic for a given (dir, salt) pair; call on host/solo when extra randomization
 * across runs/floors is desired beyond level_seed. */
void s2cp_event_director_mix_entropy(s2cp_event_director_t *dir, uint64_t salt);

/* Configure base global cooldown intervals (normal [10..600]s, Chaos Protocol [5..600]s). */
void s2cp_event_director_set_intervals(s2cp_event_director_t *dir,
                                       float event_interval_sec,
                                       float chaos_event_interval_sec);

/* Configure floor entry grace delay ([0..120]s; Chaos Protocol scales non-zero values by 0.6x with 10s floor). */
void s2cp_event_director_set_entry_delay(s2cp_event_director_t *dir,
                                         float delay_sec);

/* Explicitly set or clear floor-cleared latch (cleared automatically by s2cp_event_director_init). */
void s2cp_event_director_set_floor_cleared(s2cp_event_director_t *dir, bool cleared);

/* Host simulation step: evaluates local conditions and triggers at most one event per step. */
bool s2cp_event_director_step(s2cp_event_director_t *dir,
                              float dt_sec,
                              const s2cp_game_snapshot_t *snap,
                              s2cp_triggered_event_t *out_evt);

/* Convert a triggered event into an S2CP wire payload (28 bytes unchanged). */
void s2cp_event_to_wire(const s2cp_triggered_event_t *evt,
                        s2cp_event_trigger_t *out_wire);

/* Client application of host-broadcast wire event with bit-identical sub-roll computation. */
bool s2cp_event_director_apply_remote(s2cp_event_director_t *dir,
                                      const s2cp_event_trigger_t *wire_evt,
                                      s2cp_triggered_event_t *out_evt);

/* Plan peer-specific execution (HOST_ONLY_WORLD_SPAWN vs LOCAL_ALL_PEERS). */
bool s2cp_event_plan_execution(const s2cp_triggered_event_t *evt,
                               bool is_multiplayer,
                               bool is_host,
                               s2cp_event_exec_plan_t *out_plan);

/* Lookup metadata (EN/RU HUD strings, depot action sub-ID, scope, target policy, cooldown). */
const s2cp_event_info_t *s2cp_event_get_info(s2cp_event_id_t id);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_EVENT_DIRECTOR_H */
