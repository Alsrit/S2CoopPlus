#include "event_director.h"
#include "protocol.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static s2cp_game_snapshot_t make_neutral_snap(uint32_t tick) {
    s2cp_game_snapshot_t s;
    memset(&s, 0, sizeof(s));
    s.tick = tick;
    s.player_count = 2u;
    s.min_player_health_pct = 1.0f;
    s.coop_min_ally_distance_m = 20.0f;
    s.event_cadence_scale = 1.0f;
    s.primary_target_entity_id = 42u;
    s.overheat_target_entity_id = 0u;
    return s;
}

static void test_splitmix64_reference_vectors(void) {
    uint64_t s1 = 0x123456789ABCDEF0ULL;
    uint64_t s2 = 0x123456789ABCDEF0ULL;

    /* Known SplitMix64 invariant: identical seed -> identical sequence across OS/compilers */
    uint64_t v1 = s2cp_splitmix64_next(&s1);
    uint64_t v2 = s2cp_splitmix64_next(&s2);
    CHECK(v1 == v2 && v1 == 0x161922C645CE50E8ULL, "SplitMix64 exact reference vector 1");

    uint64_t v3 = s2cp_splitmix64_next(&s1);
    uint64_t v4 = s2cp_splitmix64_next(&s2);
    CHECK(v3 == v4 && v3 == 0xAD760CAFA1697B60ULL, "SplitMix64 exact reference vector 2");
}

static void test_event_metadata_table(void) {
    CHECK(EVT_MAX_COUNT == 13, "EVT_MAX_COUNT == 13 (EVT_NONE + 12 events)");
    const s2cp_event_info_t *none_info = s2cp_event_get_info(EVT_NONE);
    CHECK(none_info != NULL && none_info->id == EVT_NONE && none_info->code_name != NULL,
          "EVT_NONE metadata entry valid");

    for (int id = EVT_CHAMBER_OVERPRESSURE; id < EVT_MAX_COUNT; ++id) {
        const s2cp_event_info_t *info = s2cp_event_get_info((s2cp_event_id_t)id);
        CHECK(info != NULL, "event info non-null");
        if (!info) {
            continue;
        }
        CHECK(info->id == (s2cp_event_id_t)id, "event info id matches");
        CHECK(info->code_name && info->code_name[0] != '\0', "code_name non-empty");
        CHECK(info->title_en && info->title_en[0] != '\0', "EN title non-empty");
        CHECK(info->desc_en && info->desc_en[0] != '\0', "EN desc non-empty");
        CHECK(info->title_ru && info->title_ru[0] != '\0', "RU title non-empty");
        CHECK(info->desc_ru && info->desc_ru[0] != '\0', "RU desc non-empty");

        char expected_depot[32];
        snprintf(expected_depot, sizeof(expected_depot), "777001_1001_%d", 100 + id);
        CHECK(strcmp(info->depot_action_id, expected_depot) == 0,
              "deterministic depot_action_id format 777001_1001_<100+id>");
    }
    const s2cp_event_info_t *mag = s2cp_event_get_info(EVT_MAGAZINE_LOCK);
    CHECK(mag != NULL && strstr(mag->desc_en, "15s.") != NULL && strstr(mag->desc_en, "8s.") == NULL,
          "kBuiltins[11] EVT_MAGAZINE_LOCK EN desc synced to 15s");
    CHECK(mag != NULL && strstr(mag->desc_ru, "15 с.") != NULL && strstr(mag->desc_ru, "8 с.") == NULL,
          "kBuiltins[11] EVT_MAGAZINE_LOCK RU desc synced to 15 с");
    CHECK(s2cp_event_get_info((s2cp_event_id_t)99) == NULL, "out-of-range event returns NULL");
}

static void test_all_twelve_events_trigger_and_cooldowns(void) {
    s2cp_event_director_t dir;
    s2cp_triggered_event_t evt;
    s2cp_game_snapshot_t snap;

    /* 1. EVT_CHAMBER_OVERPRESSURE (kills_in_last_10s >= 5, CD 42s) */
    s2cp_event_director_init(&dir, 1001u, true);
    /* Isolate 42s per-event CD under 48s Magazine Lock CD before t=30s timed events */
    s2cp_event_director_set_intervals(&dir, 14.0f, 10.0f);
    snap = make_neutral_snap(100u);
    snap.kills_in_last_10s = 4u;
    CHECK(!(s2cp_event_director_step(&dir, 0.5f, &snap, &evt) &&
            evt.event_id == EVT_CHAMBER_OVERPRESSURE),
          "EVT_CHAMBER_OVERPRESSURE does not trigger below 5 kills");
    /* Wait past 14s custom global CD while EVT_MAGAZINE_LOCK is on 48s CD; now 5 kills triggers Overpressure */
    snap.kills_in_last_10s = 5u;
    CHECK(s2cp_event_director_step(&dir, 15.0f, &snap, &evt) &&
          evt.event_id == EVT_CHAMBER_OVERPRESSURE,
          "EVT_CHAMBER_OVERPRESSURE triggers at 5 kills");
    /* Clear last_event_id via Thermal Rupture, then verify 42s per-event CD */
    snap.kills_in_last_10s = 0u;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 15.0f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "intervening EVT_THERMAL_RUPTURE after custom global CD");
    snap.any_player_overheating = false;
    snap.kills_in_last_10s = 5u;
    CHECK(!(s2cp_event_director_step(&dir, 26.0f, &snap, &evt) &&
            evt.event_id == EVT_CHAMBER_OVERPRESSURE),
          "EVT_CHAMBER_OVERPRESSURE respects 42s per-event CD (41.0s elapsed)");
    bool overpressure_retriggered = false;
    for (int step = 0; step < 90; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_CHAMBER_OVERPRESSURE) {
            overpressure_retriggered = true;
            break;
        }
    }
    CHECK(overpressure_retriggered,
          "EVT_CHAMBER_OVERPRESSURE re-triggers after 42s CD and intervening event");

    /* Strict anti-repeat: isolate Rule A with custom 28.5s global CD and dt=29.0s
       (t=29.1s < 30s timed events, > 28s per-event CD and > 28.5s global CD) */
    s2cp_event_director_init(&dir, 1001u, true);
    s2cp_event_director_set_intervals(&dir, 28.5f, 15.0f);
    snap = make_neutral_snap(105u);
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "anti-repeat setup triggers EVT_THERMAL_RUPTURE");
    CHECK(!s2cp_event_director_step(&dir, 29.0f, &snap, &evt),
          "strict anti-repeat holds off rather than repeating back-to-back");

    /* 2. EVT_HUNTER_SQUAD (terror >= 1 or >= 65s fallback, CD 75s) */
    s2cp_event_director_init(&dir, 1002u, true);
    snap = make_neutral_snap(200u);
    snap.terror_level = 1u;
    CHECK(!(s2cp_event_director_step(&dir, 39.0f, &snap, &evt) &&
            evt.event_id == EVT_HUNTER_SQUAD),
          "EVT_HUNTER_SQUAD waits until >= 40s");
    bool hunter_seen = false;
    for (int step = 0; step < 600; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_HUNTER_SQUAD) {
            hunter_seen = true;
            break;
        }
    }
    CHECK(hunter_seen, "EVT_HUNTER_SQUAD triggers with terror_level >= 1");

    /* Solo fallback: terror_level == 0 still reaches EVT_HUNTER_SQUAD once time >= 65s */
    s2cp_event_director_init(&dir, 1022u, true);
    snap = make_neutral_snap(210u);
    snap.player_count = 1u;
    snap.terror_level = 0u;
    bool hunter_fallback_seen = false;
    for (int step = 0; step < 720; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_HUNTER_SQUAD) {
            hunter_fallback_seen = true;
            break;
        }
    }
    CHECK(hunter_fallback_seen, "EVT_HUNTER_SQUAD triggers in solo even when terror_level == 0");

    /* 3. EVT_ORBITAL_LOCK (45..70s cycle, CD 75s) */
    s2cp_event_director_init(&dir, 1003u, true);
    snap = make_neutral_snap(300u);
    bool orbital_seen = false;
    for (int step = 0; step < 600; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_ORBITAL_LOCK) {
            orbital_seen = true;
            break;
        }
    }
    CHECK(orbital_seen, "EVT_ORBITAL_LOCK triggers deterministically in 45..70s window");
    CHECK(!(s2cp_event_director_step(&dir, 4.0f, &snap, &evt) &&
            evt.event_id == EVT_ORBITAL_LOCK),
          "EVT_ORBITAL_LOCK respects cooldown");

    /* 4. EVT_THERMAL_RUPTURE (any_player_overheating, CD 28s, overheat_target_entity_id) */
    s2cp_event_director_init(&dir, 1004u, true);
    /* Isolate 28s per-event cooldown before 120s global cooldown dominates */
    s2cp_event_director_set_intervals(&dir, 14.0f, 10.0f);
    snap = make_neutral_snap(400u);
    snap.primary_target_entity_id = 42u;
    snap.overheat_target_entity_id = 777u;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt),
          "EVT_THERMAL_RUPTURE triggers on overheat");
    CHECK(evt.event_id == EVT_THERMAL_RUPTURE, "event_id == EVT_THERMAL_RUPTURE");
    CHECK(evt.target_entity_id == 777u,
          "EVT_THERMAL_RUPTURE attributes overheat_target_entity_id to overheating player");
    /* Fire an intervening event after 14s custom global CD so last_event_id clears */
    snap.any_player_overheating = false;
    snap.kills_in_last_10s = 5u;
    CHECK(s2cp_event_director_step(&dir, 15.0f, &snap, &evt) &&
          evt.event_id == EVT_CHAMBER_OVERPRESSURE,
          "intervening event fires after custom global CD");
    snap.kills_in_last_10s = 0u;
    snap.any_player_overheating = true;
    snap.overheat_target_entity_id = 0u; /* fallback to primary_target_entity_id */
    CHECK(!s2cp_event_director_step(&dir, 10.0f, &snap, &evt),
          "EVT_THERMAL_RUPTURE respects 28s cooldown (25.0s elapsed)");
    CHECK(s2cp_event_director_step(&dir, 5.0f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "EVT_THERMAL_RUPTURE re-triggers after 28s cooldown + global CD");
    CHECK(evt.target_entity_id == 42u,
          "EVT_THERMAL_RUPTURE falls back to primary_target_entity_id when overheat target is 0");

    /* 5. EVT_SHIELD_INTERFERENCE (player_count >= 2 & <= 8.0m for 5.0s, CD 45s) */
    s2cp_event_director_init(&dir, 1005u, true);
    snap = make_neutral_snap(500u);
    snap.player_count = 2u;
    snap.coop_min_ally_distance_m = 6.5f;
    CHECK(!s2cp_event_director_step(&dir, 4.0f, &snap, &evt),
          "EVT_SHIELD_INTERFERENCE waits until 5.0s");
    CHECK(s2cp_event_director_step(&dir, 1.2f, &snap, &evt),
          "EVT_SHIELD_INTERFERENCE triggers at 5.2s");
    CHECK(evt.event_id == EVT_SHIELD_INTERFERENCE, "event_id == EVT_SHIELD_INTERFERENCE");
    CHECK(!s2cp_event_director_step(&dir, 10.0f, &snap, &evt),
          "EVT_SHIELD_INTERFERENCE respects cooldown");

    /* 6. EVT_CHASSIS_BREACH (HP < 25% or any_player_downed, CD 55s, targets living teammate) */
    s2cp_event_director_init(&dir, 1006u, true);
    snap = make_neutral_snap(600u);
    snap.min_player_health_pct = 0.20f;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt),
          "EVT_CHASSIS_BREACH triggers on low HP (<25%)");
    CHECK(evt.event_id == EVT_CHASSIS_BREACH, "event_id == EVT_CHASSIS_BREACH");
    CHECK(!s2cp_event_director_step(&dir, 5.0f, &snap, &evt),
          "EVT_CHASSIS_BREACH respects cooldown");

    s2cp_event_director_init(&dir, 1016u, true);
    snap = make_neutral_snap(650u);
    snap.any_player_downed = true;
    snap.min_player_health_pct = 0.65f; /* living teammate HP */
    snap.primary_target_entity_id = 88u; /* living teammate entity ID */
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt),
          "EVT_CHASSIS_BREACH triggers when any_player_downed is true");
    CHECK(evt.event_id == EVT_CHASSIS_BREACH, "downed crisis event_id == EVT_CHASSIS_BREACH");
    CHECK(evt.target_entity_id == 88u,
          "EVT_CHASSIS_BREACH targets living teammate (primary_target_entity_id) on downed crisis");

    /* 7. EVT_RIGGED_DROP (boss_just_killed or every 25 kills, CD 40s) */
    s2cp_event_director_init(&dir, 1007u, true);
    snap = make_neutral_snap(700u);
    snap.kill_count_total = 25u;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt),
          "EVT_RIGGED_DROP triggers on 25 kills");
    CHECK(evt.event_id == EVT_RIGGED_DROP, "event_id == EVT_RIGGED_DROP");

    s2cp_event_director_init(&dir, 1017u, true);
    snap = make_neutral_snap(750u);
    snap.boss_just_killed = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_RIGGED_DROP,
          "EVT_RIGGED_DROP triggers on boss kill");

    /* 8. EVT_GRID_BLACKOUT (55..85s cycle, CD 80s) */
    s2cp_event_director_init(&dir, 1008u, true);
    snap = make_neutral_snap(800u);
    bool blackout_seen = false;
    for (int step = 0; step < 600; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_GRID_BLACKOUT) {
            blackout_seen = true;
            break;
        }
    }
    CHECK(blackout_seen, "EVT_GRID_BLACKOUT triggers deterministically in 55..85s window");
    CHECK(!(s2cp_event_director_step(&dir, 4.0f, &snap, &evt) &&
            evt.event_id == EVT_GRID_BLACKOUT),
          "EVT_GRID_BLACKOUT respects cooldown");

    /* 9. EVT_ACIDIC_FALLOUT (kills_in_last_10s >= 3 & t >= 20s, or total >= 8 & t >= 30s; CD 50s) */
    s2cp_event_director_init(&dir, 1009u, true);
    snap = make_neutral_snap(810u);
    snap.kills_in_last_10s = 3u;
    CHECK(!s2cp_event_director_step(&dir, 19.0f, &snap, &evt),
          "EVT_ACIDIC_FALLOUT does not trigger before 20s");
    CHECK(s2cp_event_director_step(&dir, 1.5f, &snap, &evt) &&
          evt.event_id == EVT_ACIDIC_FALLOUT,
          "EVT_ACIDIC_FALLOUT triggers at >= 20s with 3 recent kills");

    s2cp_event_director_init(&dir, 1019u, true);
    snap = make_neutral_snap(815u);
    snap.kill_count_total = 8u;
    CHECK(!s2cp_event_director_step(&dir, 29.0f, &snap, &evt),
          "EVT_ACIDIC_FALLOUT total-kill fallback waits until 30s");
    bool acidic_fallback_seen = false;
    for (int step = 0; step < 300; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_ACIDIC_FALLOUT) {
            acidic_fallback_seen = true;
            break;
        }
    }
    CHECK(acidic_fallback_seen, "EVT_ACIDIC_FALLOUT total-kill fallback triggers at >= 30s");

    /* 10. EVT_SNIPER_OVERWATCH (30..55s cycle, CD 75s) */
    s2cp_event_director_init(&dir, 1010u, true);
    snap = make_neutral_snap(820u);
    bool sniper_seen = false;
    for (int step = 0; step < 600; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_SNIPER_OVERWATCH) {
            sniper_seen = true;
            break;
        }
    }
    CHECK(sniper_seen, "EVT_SNIPER_OVERWATCH triggers deterministically in 30..55s window");

    /* 11. EVT_MAGAZINE_LOCK (kills_in_last_10s >= 4 or (total >= 12 & t >= 25s), CD 48s) */
    s2cp_event_director_init(&dir, 1011u, true);
    snap = make_neutral_snap(830u);
    snap.kills_in_last_10s = 4u;
    CHECK(s2cp_event_director_step(&dir, 0.5f, &snap, &evt) &&
          evt.event_id == EVT_MAGAZINE_LOCK,
          "EVT_MAGAZINE_LOCK triggers on 4 kills in 10s");

    s2cp_event_director_init(&dir, 1021u, true);
    snap = make_neutral_snap(835u);
    snap.kill_count_total = 12u;
    CHECK(s2cp_event_director_step(&dir, 26.0f, &snap, &evt) &&
          evt.event_id == EVT_MAGAZINE_LOCK,
          "EVT_MAGAZINE_LOCK triggers on 12 total kills at >= 25s");

    /* 12. EVT_SHOCK_ASSAULT ((total >= 10 or terror >= 1) & 35..60s cycle, CD 75s) */
    s2cp_event_director_init(&dir, 1012u, true);
    snap = make_neutral_snap(840u);
    snap.kill_count_total = 10u;
    bool shock_seen = false;
    for (int step = 0; step < 600; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_SHOCK_ASSAULT) {
            shock_seen = true;
            break;
        }
    }
    CHECK(shock_seen, "EVT_SHOCK_ASSAULT triggers deterministically in 35..60s window");

    /* Global anti-overlap cooldown: >= 120.0s normal, >= 60.0s under Chaos Protocol (203) at scale 1.0x */
    s2cp_event_director_init(&dir, 1099u, true);
    snap = make_neutral_snap(850u);
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "global CD normal: initial trigger");
    snap.any_player_overheating = false;
    snap.min_player_health_pct = 0.10f;
    CHECK(!s2cp_event_director_step(&dir, 119.5f, &snap, &evt),
          "global CD normal: blocks second event at 119.5s (<120.0s)");
    CHECK(s2cp_event_director_step(&dir, 0.6f, &snap, &evt) &&
          evt.event_id == EVT_CHASSIS_BREACH,
          "global CD normal: allows different event after 120.1s");

    s2cp_event_director_init(&dir, 1098u, true);
    snap = make_neutral_snap(860u);
    snap.chaos_protocol_active = true;
    snap.event_cadence_scale = 1.0f;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "global CD Chaos 203 (scale=1.0x): initial trigger");
    snap.any_player_overheating = false;
    snap.min_player_health_pct = 0.10f;
    CHECK(!s2cp_event_director_step(&dir, 59.5f, &snap, &evt),
          "global CD Chaos 203 (scale=1.0x): blocks second event at 59.5s (<60.0s)");
    CHECK(s2cp_event_director_step(&dir, 0.6f, &snap, &evt) &&
          evt.event_id == EVT_CHASSIS_BREACH,
          "global CD Chaos 203 (scale=1.0x): allows different event after 60.1s");
}

static void test_solo_vs_coop_event_coverage(void) {
    s2cp_event_director_t dir;
    s2cp_triggered_event_t evt;
    s2cp_game_snapshot_t snap;
    bool seen_solo[EVT_MAX_COUNT];
    bool seen_coop[EVT_MAX_COUNT];
    memset(seen_solo, 0, sizeof(seen_solo));
    memset(seen_coop, 0, sizeof(seen_coop));

    /* Solo (player_count = 1): EVT_SHIELD_INTERFERENCE must NEVER trigger */
    s2cp_event_director_init(&dir, 2001u, true);
    snap = make_neutral_snap(1000u);
    snap.player_count = 1u;
    snap.coop_min_ally_distance_m = 2.0f;
    for (int i = 0; i < 12; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) {
            seen_solo[evt.event_id] = true;
        }
    }
    CHECK(!seen_solo[EVT_SHIELD_INTERFERENCE],
          "solo (player_count=1) never triggers EVT_SHIELD_INTERFERENCE");

    /* Verify all 11 non-coop-only events trigger in solo */
    s2cp_event_director_init(&dir, 2002u, true);
    snap = make_neutral_snap(1010u);
    snap.player_count = 1u;
    snap.kills_in_last_10s = 5u;
    for (int i = 0; i < 900; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) seen_solo[evt.event_id] = true;
    }

    s2cp_event_director_init(&dir, 2003u, true);
    snap = make_neutral_snap(1020u);
    snap.player_count = 1u;
    snap.terror_level = 1u;
    for (int i = 0; i < 900; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) seen_solo[evt.event_id] = true;
    }

    s2cp_event_director_init(&dir, 2004u, true);
    snap = make_neutral_snap(1030u);
    snap.player_count = 1u;
    for (int i = 0; i < 900; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) seen_solo[evt.event_id] = true;
    }

    s2cp_event_director_init(&dir, 2005u, true);
    snap = make_neutral_snap(1040u);
    snap.player_count = 1u;
    snap.any_player_overheating = true;
    if (s2cp_event_director_step(&dir, 0.1f, &snap, &evt)) seen_solo[evt.event_id] = true;

    s2cp_event_director_init(&dir, 2006u, true);
    snap = make_neutral_snap(1050u);
    snap.player_count = 1u;
    snap.min_player_health_pct = 0.15f;
    if (s2cp_event_director_step(&dir, 0.1f, &snap, &evt)) seen_solo[evt.event_id] = true;

    s2cp_event_director_init(&dir, 2007u, true);
    snap = make_neutral_snap(1060u);
    snap.player_count = 1u;
    snap.kill_count_total = 25u;
    if (s2cp_event_director_step(&dir, 0.1f, &snap, &evt)) seen_solo[evt.event_id] = true;

    s2cp_event_director_init(&dir, 2009u, true);
    snap = make_neutral_snap(1062u);
    snap.player_count = 1u;
    snap.kills_in_last_10s = 3u;
    if (s2cp_event_director_step(&dir, 21.0f, &snap, &evt)) seen_solo[evt.event_id] = true;

    s2cp_event_director_init(&dir, 2010u, true);
    snap = make_neutral_snap(1064u);
    snap.player_count = 1u;
    snap.kills_in_last_10s = 4u;
    if (s2cp_event_director_step(&dir, 0.5f, &snap, &evt)) seen_solo[evt.event_id] = true;

    s2cp_event_director_init(&dir, 2011u, true);
    snap = make_neutral_snap(1066u);
    snap.player_count = 1u;
    snap.kill_count_total = 10u;
    for (int i = 0; i < 900; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) seen_solo[evt.event_id] = true;
    }

    for (int id = EVT_CHAMBER_OVERPRESSURE; id < EVT_MAX_COUNT; ++id) {
        if (id == EVT_SHIELD_INTERFERENCE) {
            CHECK(!seen_solo[id], "solo excludes EVT_SHIELD_INTERFERENCE");
        } else {
            CHECK(seen_solo[id], "solo triggers each of the 11 applicable events");
        }
    }

    /* Co-op (player_count = 2): all 12 events trigger including EVT_SHIELD_INTERFERENCE */
    for (int id = EVT_CHAMBER_OVERPRESSURE; id < EVT_MAX_COUNT; ++id) {
        if (id != EVT_SHIELD_INTERFERENCE) {
            seen_coop[id] = seen_solo[id];
        }
    }
    s2cp_event_director_init(&dir, 2008u, true);
    snap = make_neutral_snap(1070u);
    snap.player_count = 2u;
    snap.coop_min_ally_distance_m = 5.0f;
    for (int i = 0; i < 6; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) {
            seen_coop[evt.event_id] = true;
        }
    }
    for (int id = EVT_CHAMBER_OVERPRESSURE; id < EVT_MAX_COUNT; ++id) {
        CHECK(seen_coop[id], "co-op (player_count=2) triggers all 12 events");
    }
}

static void verify_wire_roundtrip_for_event(const s2cp_triggered_event_t *host_evt,
                                          s2cp_event_director_t *client) {
    s2cp_frame_t tx_frame;
    memset(&tx_frame, 0, sizeof(tx_frame));
    tx_frame.msg_type = S2CP_MSG_EVENT_TRIGGER;
    s2cp_event_to_wire(host_evt, &tx_frame.body.event_trigger);

    uint8_t wire_buf[S2CP_MAX_FRAME_SIZE];
    size_t wire_len = 0u;
    CHECK(s2cp_encode_frame(&tx_frame, wire_buf, sizeof(wire_buf), &wire_len) == S2CP_OK,
          "encode S2CP_MSG_EVENT_TRIGGER");

    s2cp_frame_t rx_frame;
    CHECK(s2cp_decode_frame(wire_buf, wire_len, &rx_frame) == S2CP_OK,
          "decode S2CP_MSG_EVENT_TRIGGER");

    s2cp_triggered_event_t client_evt;
    CHECK(s2cp_event_director_apply_remote(client, &rx_frame.body.event_trigger, &client_evt),
          "apply remote event on client");

    CHECK(client_evt.event_id == host_evt->event_id, "client event_id matches host");
    CHECK(client_evt.event_seq == host_evt->event_seq, "client event_seq matches host");
    CHECK(client_evt.tick == host_evt->tick, "client tick matches host");
    CHECK(client_evt.target_entity_id == host_evt->target_entity_id,
          "client target_entity_id matches host");
    CHECK(client_evt.sub_seed == host_evt->sub_seed, "client sub_seed matches host");
    CHECK(client_evt.sub_roll_u32 == host_evt->sub_roll_u32, "client sub_roll_u32 matches host");
    CHECK(client_evt.param == host_evt->param, "client param matches host");
    CHECK(client_evt.intensity_bps == host_evt->intensity_bps, "client intensity matches host");
}

static void test_chaos_protocol_and_wire_roundtrip(void) {
    s2cp_event_director_t host;
    s2cp_event_director_t client;
    s2cp_event_director_init(&host, 0xCAFE777u, true);
    s2cp_event_director_init(&client, 0xCAFE777u, true);

    /* Chaos Protocol 203 (scale=1.0x) gives 2.0x wave/timer intensity (60s global CD) */
    s2cp_game_snapshot_t snap = make_neutral_snap(900u);
    snap.terror_level = 1u;
    snap.chaos_protocol_active = true;
    snap.event_cadence_scale = 1.0f;

    s2cp_triggered_event_t host_evt;
    CHECK(!(s2cp_event_director_step(&host, 19.0f, &snap, &host_evt) &&
            host_evt.event_id == EVT_HUNTER_SQUAD),
          "Chaos Protocol Hunter Squad does not fire at 19s (<20s)");
    bool chaos_hunter_ok = false;
    for (int i = 0; i < 400; ++i) {
        if (s2cp_event_director_step(&host, 1.0f, &snap, &host_evt) &&
            host_evt.event_id == EVT_HUNTER_SQUAD) {
            chaos_hunter_ok = true;
            break;
        }
    }
    CHECK(chaos_hunter_ok, "Chaos Protocol triggers EVT_HUNTER_SQUAD");
    CHECK(host_evt.intensity_bps == 20000u, "Chaos intensity_bps == 20000 (2.0x)");

    /* Chaos Protocol 203 (scale=1.0x) enforces 60.0s global CD without double-halving */
    s2cp_event_director_t chaos_cd_dir;
    s2cp_event_director_init(&chaos_cd_dir, 0xCAFE888u, true);
    s2cp_game_snapshot_t cd_snap = make_neutral_snap(910u);
    cd_snap.chaos_protocol_active = true;
    cd_snap.event_cadence_scale = 1.0f;
    cd_snap.any_player_overheating = true;
    cd_snap.overheat_target_entity_id = 55u;
    CHECK(s2cp_event_director_step(&chaos_cd_dir, 0.1f, &cd_snap, &host_evt) &&
          host_evt.event_id == EVT_THERMAL_RUPTURE,
          "Chaos thermal initial trigger");
    cd_snap.any_player_overheating = false;
    cd_snap.min_player_health_pct = 0.10f; /* EVT_CHASSIS_BREACH prio 7 clears last_event_id cleanly */
    CHECK(!s2cp_event_director_step(&chaos_cd_dir, 59.5f, &cd_snap, &host_evt),
          "Chaos 203 (scale=1.0x) blocks Chassis Breach at 59.5s (<60.0s)");
    CHECK(s2cp_event_director_step(&chaos_cd_dir, 0.6f, &cd_snap, &host_evt) &&
          host_evt.event_id == EVT_CHASSIS_BREACH,
          "Chaos intervening EVT_CHASSIS_BREACH after 60.0s global CD");
    cd_snap.min_player_health_pct = 1.0f;
    cd_snap.any_player_overheating = true;
    CHECK(!(s2cp_event_director_step(&chaos_cd_dir, 3.5f, &cd_snap, &host_evt) &&
            host_evt.event_id == EVT_THERMAL_RUPTURE),
          "Chaos 60.0s global CD blocks Thermal Rupture at 3.5s");
    bool chaos_thermal_retriggered = false;
    for (int step = 0; step < 400; ++step) {
        if (s2cp_event_director_step(&chaos_cd_dir, 1.0f, &cd_snap, &host_evt) &&
            host_evt.event_id == EVT_THERMAL_RUPTURE) {
            chaos_thermal_retriggered = true;
            break;
        }
    }
    CHECK(chaos_thermal_retriggered,
          "Chaos Thermal Rupture re-triggers cleanly after 60.0s global CD");

    /* Chaos Protocol + ChaosScale=2.0x halves 60.0s Chaos interval to 30.0s global CD */
    {
        s2cp_event_director_t c2x;
        s2cp_event_director_init(&c2x, 0xCAFE889u, true);
        s2cp_game_snapshot_t s2x = make_neutral_snap(920u);
        s2x.chaos_protocol_active = true;
        s2x.event_cadence_scale = 2.0f;
        s2x.any_player_overheating = true;
        CHECK(s2cp_event_director_step(&c2x, 0.1f, &s2x, &host_evt) &&
              host_evt.event_id == EVT_THERMAL_RUPTURE,
              "Chaos + ChaosScale=2.0x initial trigger");
        s2x.any_player_overheating = false;
        s2x.min_player_health_pct = 0.10f;
        CHECK(!s2cp_event_director_step(&c2x, 29.5f, &s2x, &host_evt),
              "Chaos + ChaosScale=2.0x blocks at 29.5s (<30.0s)");
        CHECK(s2cp_event_director_step(&c2x, 0.6f, &s2x, &host_evt) &&
              host_evt.event_id == EVT_CHASSIS_BREACH,
              "Chaos + ChaosScale=2.0x allows at 30.1s (>=30.0s)");
    }

    verify_wire_roundtrip_for_event(&host_evt, &client);

    /* Wire roundtrip for new events EVT_9..EVT_12 */
    s2cp_event_director_t h9, c9;
    s2cp_event_director_init(&h9, 0xCAFE909u, true);
    s2cp_event_director_init(&c9, 0xCAFE909u, true);
    s2cp_game_snapshot_t s9 = make_neutral_snap(1200u);
    s9.kills_in_last_10s = 3u;
    if (s2cp_event_director_step(&h9, 21.0f, &s9, &host_evt) &&
        host_evt.event_id == EVT_ACIDIC_FALLOUT) {
        verify_wire_roundtrip_for_event(&host_evt, &c9);
    } else {
        CHECK(false, "wire roundtrip trigger EVT_ACIDIC_FALLOUT");
    }

    s2cp_event_director_t h11, c11;
    s2cp_event_director_init(&h11, 0xCAFE911u, true);
    s2cp_event_director_init(&c11, 0xCAFE911u, true);
    s2cp_game_snapshot_t s11 = make_neutral_snap(1210u);
    s11.kills_in_last_10s = 4u;
    if (s2cp_event_director_step(&h11, 0.5f, &s11, &host_evt) &&
        host_evt.event_id == EVT_MAGAZINE_LOCK) {
        verify_wire_roundtrip_for_event(&host_evt, &c11);
    } else {
        CHECK(false, "wire roundtrip trigger EVT_MAGAZINE_LOCK");
    }

    s2cp_event_director_t h10, c10;
    s2cp_event_director_init(&h10, 0xCAFE910u, true);
    s2cp_event_director_init(&c10, 0xCAFE910u, true);
    s2cp_game_snapshot_t s10 = make_neutral_snap(1220u);
    bool got10 = false;
    for (int step = 0; step < 600; ++step) {
        if (s2cp_event_director_step(&h10, 1.0f, &s10, &host_evt)) {
            if (host_evt.event_id == EVT_SNIPER_OVERWATCH) {
                verify_wire_roundtrip_for_event(&host_evt, &c10);
                got10 = true;
                break;
            }
            s2cp_triggered_event_t tmp_c;
            s2cp_frame_t tf;
            memset(&tf, 0, sizeof(tf));
            s2cp_event_to_wire(&host_evt, &tf.body.event_trigger);
            (void)s2cp_event_director_apply_remote(&c10, &tf.body.event_trigger, &tmp_c);
        }
    }
    CHECK(got10, "wire roundtrip trigger EVT_SNIPER_OVERWATCH");

    s2cp_event_director_t h12, c12;
    s2cp_event_director_init(&h12, 0xCAFE912u, true);
    s2cp_event_director_init(&c12, 0xCAFE912u, true);
    s2cp_game_snapshot_t s12 = make_neutral_snap(1230u);
    s12.kill_count_total = 10u;
    bool got12 = false;
    for (int step = 0; step < 800; ++step) {
        if (s2cp_event_director_step(&h12, 1.0f, &s12, &host_evt)) {
            if (host_evt.event_id == EVT_SHOCK_ASSAULT) {
                verify_wire_roundtrip_for_event(&host_evt, &c12);
                got12 = true;
                break;
            }
            s2cp_triggered_event_t tmp_c;
            s2cp_frame_t tf;
            memset(&tf, 0, sizeof(tf));
            s2cp_event_to_wire(&host_evt, &tf.body.event_trigger);
            (void)s2cp_event_director_apply_remote(&c12, &tf.body.event_trigger, &tmp_c);
        }
    }
    CHECK(got12, "wire roundtrip trigger EVT_SHOCK_ASSAULT");

    /* Deterministic tie-breaking: two fresh directors with same seed & equal-priority candidates */
    s2cp_event_director_t d1, d2;
    s2cp_event_director_init(&d1, 0xABCDEF01u, true);
    s2cp_event_director_init(&d2, 0xABCDEF01u, true);
    s2cp_game_snapshot_t tie_snap = make_neutral_snap(1500u);
    tie_snap.kills_in_last_10s = 5u; /* EVT_CHAMBER_OVERPRESSURE (prio 5) */
    tie_snap.player_count = 2u;
    tie_snap.coop_min_ally_distance_m = 4.0f; /* EVT_SHIELD_INTERFERENCE (prio 5) */

    s2cp_triggered_event_t e1, e2;
    CHECK(s2cp_event_director_step(&d1, 5.5f, &tie_snap, &e1), "director 1 tie-break triggers");
    CHECK(s2cp_event_director_step(&d2, 5.5f, &tie_snap, &e2), "director 2 tie-break triggers");
    CHECK(e1.event_id == e2.event_id && e1.sub_roll_u32 == e2.sub_roll_u32 && e1.param == e2.param,
          "deterministic tie-breaking produces bit-identical output");
}

static void test_coop_proximity_chaos_scaling(void) {
    s2cp_event_director_t normal_dir;
    s2cp_event_director_t chaos_dir;
    s2cp_triggered_event_t evt;

    /* 2.6s of <= 8.0m co-op proximity does NOT trigger under Normal (1.0x) */
    s2cp_event_director_init(&normal_dir, 0x71001u, true);
    s2cp_game_snapshot_t normal_snap = make_neutral_snap(1600u);
    normal_snap.player_count = 2u;
    normal_snap.coop_min_ally_distance_m = 5.0f;
    CHECK(!s2cp_event_director_step(&normal_dir, 2.6f, &normal_snap, &evt),
          "2.6s co-op proximity does not trigger EVT_SHIELD_INTERFERENCE under Normal (1.0x)");

    /* 2.6s of <= 8.0m co-op proximity DOES trigger under Chaos Protocol (2.0x -> 5.2s >= 5.0s) */
    s2cp_event_director_init(&chaos_dir, 0x71001u, true);
    s2cp_game_snapshot_t chaos_snap = normal_snap;
    chaos_snap.chaos_protocol_active = true;
    chaos_snap.event_cadence_scale = 2.0f;
    CHECK(s2cp_event_director_step(&chaos_dir, 2.6f, &chaos_snap, &evt) &&
          evt.event_id == EVT_SHIELD_INTERFERENCE,
          "2.6s co-op proximity triggers EVT_SHIELD_INTERFERENCE under Chaos Protocol (2.0x)");
    CHECK(evt.intensity_bps == 20000u, "Chaos proximity intensity_bps == 20000");
}

static void test_antispam_rotation_long_run(void) {
    static const uint32_t kSeeds[6] = {
        58939u, 54283u, 92066u, 0xA11CE001u, 0xBEEF4202u, 0x77700103u
    };
    struct regime {
        const char *label;
        uint16_t    player_count;
        bool        chaos;
        float       scale;
        float       min_global_cd;
    };
    static const struct regime kRegimes[4] = {
        { "solo-normal", 1u, false, 1.0f, 120.0f },
        { "solo-chaos",  1u, true,  1.0f,  60.0f },
        { "coop-normal", 2u, false, 1.0f, 120.0f },
        { "coop-chaos",  2u, true,  1.0f,  60.0f }
    };

    bool global_seen_solo[EVT_MAX_COUNT];
    bool global_seen_coop[EVT_MAX_COUNT];
    memset(global_seen_solo, 0, sizeof(global_seen_solo));
    memset(global_seen_coop, 0, sizeof(global_seen_coop));

    for (size_t s = 0u; s < 6u; ++s) {
        for (size_t r = 0u; r < 4u; ++r) {
            const struct regime *reg = &kRegimes[r];
            s2cp_event_director_t dir;
            s2cp_event_director_init(&dir, kSeeds[s], true);

            s2cp_event_id_t history[32];
            uint32_t counts[EVT_MAX_COUNT];
            memset(counts, 0, sizeof(counts));

            uint32_t total_fired = 0u;
            float sim_t = 0.0f;
            float last_fire_t = -1000.0f;
            const float dt = 0.5f;

            for (uint32_t step = 0u; step < 14400u && total_fired < 24u; ++step) {
                sim_t += dt;
                s2cp_game_snapshot_t snap = make_neutral_snap(2000u + step);
                snap.player_count = reg->player_count;
                snap.chaos_protocol_active = reg->chaos;
                snap.event_cadence_scale = reg->scale;
                snap.kill_count_total = step / 4u;
                snap.terror_level = step / 180u;
                /* Periodic combat bursts (3..6 kills in last 10s; coprime periods avoid 120s/60s phase lock) */
                snap.kills_in_last_10s = ((step % 41u) < 12u) ? 5u : (((step % 29u) < 10u) ? 3u : 1u);
                /* Periodic weapon overheat pulses */
                snap.any_player_overheating = ((step % 73u) >= 10u && (step % 73u) <= 23u);
                snap.overheat_target_entity_id = snap.any_player_overheating ? 77u : 0u;
                /* Periodic low-HP crisis */
                snap.min_player_health_pct = ((step % 223u) >= 150u && (step % 223u) <= 169u) ? 0.20f : 0.85f;
                /* Periodic boss kill */
                snap.boss_just_killed = (step == 600u || step == 1400u);
                /* Periodic co-op close proximity (28 ticks = 14s allows 5s accum + wide eligibility) */
                snap.coop_min_ally_distance_m = (reg->player_count >= 2u && (step % 89u) < 28u) ? 5.0f : 22.0f;

                s2cp_triggered_event_t evt;
                if (s2cp_event_director_step(&dir, dt, &snap, &evt)) {
                    if (total_fired > 0u) {
                        float gap = sim_t - last_fire_t;
                        if (gap + 1e-3f < reg->min_global_cd) {
                            fprintf(stderr, "[FAIL] seed=%u %s gap=%.2f < %.2f\n",
                                    kSeeds[s], reg->label, (double)gap, (double)reg->min_global_cd);
                            g_failures++;
                        }
                        if (evt.event_id == history[total_fired - 1u]) {
                            fprintf(stderr, "[FAIL] seed=%u %s back-to-back repeat evt=%d\n",
                                    kSeeds[s], reg->label, (int)evt.event_id);
                            g_failures++;
                        }
                    }
                    if (total_fired >= 3u) {
                        if (evt.event_id == history[total_fired - 2u] &&
                            history[total_fired - 1u] == history[total_fired - 3u]) {
                            fprintf(stderr, "[FAIL] seed=%u %s A-B-A-B ping-pong loop (%d <-> %d)\n",
                                    kSeeds[s], reg->label,
                                    (int)history[total_fired - 1u], (int)evt.event_id);
                            g_failures++;
                        }
                    }
                    last_fire_t = sim_t;
                    history[total_fired++] = evt.event_id;
                    counts[evt.event_id]++;
                    if (reg->player_count == 1u) {
                        global_seen_solo[evt.event_id] = true;
                    } else {
                        global_seen_coop[evt.event_id] = true;
                    }
                }
            }

            CHECK(total_fired >= 20u, "simulation produced >= 20 events");
            CHECK(counts[EVT_SHIELD_INTERFERENCE] == 0u || reg->player_count >= 2u,
                  "EVT_SHIELD_INTERFERENCE never fired in solo simulation");

            uint32_t max_cnt = 0u;
            for (int id = 1; id < EVT_MAX_COUNT; ++id) {
                if (counts[id] > max_cnt) {
                    max_cnt = counts[id];
                }
            }
            if (max_cnt * 100u > total_fired * 30u) {
                fprintf(stderr, "[FAIL] seed=%u %s max event share %u/%u (>30%%)\n",
                        kSeeds[s], reg->label, max_cnt, total_fired);
                g_failures++;
            }
        }
    }

    for (int id = 1; id < EVT_MAX_COUNT; ++id) {
        if (id == EVT_SHIELD_INTERFERENCE) {
            CHECK(!global_seen_solo[id], "solo long-run never triggers EVT_SHIELD_INTERFERENCE");
            CHECK(global_seen_coop[id], "co-op long-run triggers EVT_SHIELD_INTERFERENCE");
        } else {
            CHECK(global_seen_solo[id], "solo long-run triggers every non-coop event (1..4, 6..12)");
            CHECK(global_seen_coop[id], "co-op long-run triggers every event (1..12)");
        }
    }
}

static void test_sparse_zero_kill_solo_stress(void) {
    static const uint32_t kSeeds[4] = { 58939u, 54283u, 92066u, 0xA11CE001u };
    struct sparse_regime {
        const char *label;
        bool        chaos;
        float       scale;
        float       min_global_cd;
    };
    static const struct sparse_regime kSparse[2] = {
        { "sparse-solo-normal", false, 1.0f, 120.0f },
        { "sparse-solo-chaos",  true,  1.0f,  60.0f }
    };

    for (size_t s = 0u; s < 4u; ++s) {
        for (size_t r = 0u; r < 2u; ++r) {
            const struct sparse_regime *reg = &kSparse[r];
            s2cp_event_director_t dir;
            s2cp_event_director_init(&dir, kSeeds[s], true);

            s2cp_event_id_t history[32];
            uint32_t counts[EVT_MAX_COUNT];
            memset(counts, 0, sizeof(counts));

            uint32_t total_fired = 0u;
            float sim_t = 0.0f;
            float last_fire_t = -1000.0f;
            const float dt = 0.5f;

            for (uint32_t step = 0u; step < 36000u && total_fired < 24u; ++step) {
                sim_t += dt;
                s2cp_game_snapshot_t snap = make_neutral_snap(5000u + step);
                snap.player_count = 1u;
                snap.kill_count_total = 0u;
                snap.kills_in_last_10s = 0u;
                snap.terror_level = 0u;
                snap.any_player_overheating = false;
                snap.any_player_downed = false;
                snap.min_player_health_pct = 1.0f;
                snap.boss_just_killed = false;
                snap.chaos_protocol_active = reg->chaos;
                snap.event_cadence_scale = reg->scale;

                s2cp_triggered_event_t evt;
                if (s2cp_event_director_step(&dir, dt, &snap, &evt)) {
                    if (total_fired > 0u) {
                        float gap = sim_t - last_fire_t;
                        if (gap + 1e-3f < reg->min_global_cd) {
                            fprintf(stderr, "[FAIL] sparse seed=%u %s gap=%.2f < %.2f\n",
                                    kSeeds[s], reg->label, (double)gap, (double)reg->min_global_cd);
                            g_failures++;
                        }
                        if (evt.event_id == history[total_fired - 1u]) {
                            fprintf(stderr, "[FAIL] sparse seed=%u %s back-to-back repeat evt=%d\n",
                                    kSeeds[s], reg->label, (int)evt.event_id);
                            g_failures++;
                        }
                    }
                    if (total_fired >= 3u) {
                        if (evt.event_id == history[total_fired - 2u] &&
                            history[total_fired - 1u] == history[total_fired - 3u]) {
                            fprintf(stderr, "[FAIL] sparse seed=%u %s A-B-A-B ping-pong (%d <-> %d)\n",
                                    kSeeds[s], reg->label,
                                    (int)history[total_fired - 1u], (int)evt.event_id);
                            g_failures++;
                        }
                    }
                    last_fire_t = sim_t;
                    history[total_fired++] = evt.event_id;
                    counts[evt.event_id]++;
                }
            }

            CHECK(total_fired >= 20u, "sparse 0-kill solo produced >= 20 events");
            CHECK(counts[EVT_HUNTER_SQUAD] > 0u, "sparse 0-kill triggers EVT_HUNTER_SQUAD");
            CHECK(counts[EVT_ORBITAL_LOCK] > 0u, "sparse 0-kill triggers EVT_ORBITAL_LOCK");
            CHECK(counts[EVT_GRID_BLACKOUT] > 0u, "sparse 0-kill triggers EVT_GRID_BLACKOUT");
            CHECK(counts[EVT_SNIPER_OVERWATCH] > 0u, "sparse 0-kill triggers EVT_SNIPER_OVERWATCH");

            uint32_t max_cnt = 0u;
            for (int id = 1; id < EVT_MAX_COUNT; ++id) {
                if (counts[id] > max_cnt) {
                    max_cnt = counts[id];
                }
            }
            if (max_cnt * 100u > total_fired * 30u) {
                fprintf(stderr, "[FAIL] sparse seed=%u %s max event share %u/%u (>30%%)\n",
                        kSeeds[s], reg->label, max_cnt, total_fired);
                g_failures++;
            }
        }
    }
}

static void test_apply_remote_validation_and_state(void) {
    s2cp_event_director_t client;
    s2cp_event_director_init(&client, 0xFACEB00Cu, true);

    s2cp_event_director_t snapshot_before;
    memcpy(&snapshot_before, &client, sizeof(client));

    s2cp_triggered_event_t out_evt;
    memset(&out_evt, 0, sizeof(out_evt));

    /* Reject invalid wire IDs (0 and EVT_MAX_COUNT) with zero state mutation */
    s2cp_event_trigger_t bad_zero;
    memset(&bad_zero, 0, sizeof(bad_zero));
    bad_zero.event_seq = 1u;
    bad_zero.event_id  = (uint16_t)EVT_NONE;
    bad_zero.intensity_bps = 10000u;
    CHECK(!s2cp_event_director_apply_remote(&client, &bad_zero, &out_evt),
          "apply_remote rejects event_id == 0 (EVT_NONE)");
    CHECK(memcmp(&client, &snapshot_before, sizeof(client)) == 0,
          "apply_remote does not mutate client state on event_id == 0");

    s2cp_event_trigger_t bad_max = bad_zero;
    bad_max.event_id = (uint16_t)EVT_MAX_COUNT;
    CHECK(!s2cp_event_director_apply_remote(&client, &bad_max, &out_evt),
          "apply_remote rejects event_id == EVT_MAX_COUNT");
    CHECK(memcmp(&client, &snapshot_before, sizeof(client)) == 0,
          "apply_remote does not mutate client state on event_id == EVT_MAX_COUNT");

    /* Valid wire ID #1 updates last_event_id, prev_event_id, trigger_counts, global_cooldown_remaining */
    s2cp_event_trigger_t w1;
    memset(&w1, 0, sizeof(w1));
    w1.event_seq        = 1u;
    w1.event_id         = (uint16_t)EVT_ORBITAL_LOCK;
    w1.intensity_bps    = 10000u;
    w1.tick             = 500u;
    w1.target_entity_id = 42u;
    w1.rng_seed         = 0x1122334455667788ULL;
    CHECK(s2cp_event_director_apply_remote(&client, &w1, &out_evt),
          "apply_remote accepts valid EVT_ORBITAL_LOCK");
    CHECK(client.last_event_id == EVT_ORBITAL_LOCK, "apply_remote sets last_event_id");
    CHECK(client.prev_event_id == EVT_NONE, "apply_remote preserves prev_event_id == EVT_NONE on first event");
    CHECK(client.trigger_counts[EVT_ORBITAL_LOCK] == 1u && client.total_triggers == 1u,
          "apply_remote increments trigger_counts and total_triggers");
    CHECK(client.cooldown_remaining[EVT_ORBITAL_LOCK] > 0.0f,
          "apply_remote sets per-event cooldown_remaining");
    CHECK(client.global_cooldown_remaining >= 120.0f - 1e-4f,
          "apply_remote sets global_cooldown_remaining >= 120.0f for normal intensity");

    /* Valid wire ID #2 rotates prev_event_id <- last_event_id and respects Chaos intensity */
    s2cp_event_trigger_t w2 = w1;
    w2.event_seq     = 2u;
    w2.event_id      = (uint16_t)EVT_SNIPER_OVERWATCH;
    w2.intensity_bps = 20000u;
    w2.tick          = 700u;
    CHECK(s2cp_event_director_apply_remote(&client, &w2, &out_evt),
          "apply_remote accepts valid EVT_SNIPER_OVERWATCH");
    CHECK(client.last_event_id == EVT_SNIPER_OVERWATCH, "apply_remote updates last_event_id");
    CHECK(client.prev_event_id == EVT_ORBITAL_LOCK, "apply_remote shifts prev_event_id");
    CHECK(client.trigger_counts[EVT_SNIPER_OVERWATCH] == 1u && client.total_triggers == 2u,
          "apply_remote tracks second trigger count");
    CHECK(client.global_cooldown_remaining >= 60.0f - 1e-4f,
          "apply_remote sets global_cooldown_remaining >= 60.0f under 2.0x intensity");
}

static void test_floor_cleared_and_suspend_triggers(void) {
    s2cp_event_director_t dir;
    s2cp_triggered_event_t evt;
    s2cp_game_snapshot_t snap;

    /* 1. Non-latching snap.suspend_triggers pauses triggers WITHOUT latching dir.floor_cleared,
          and does not mutate rng_state or next_event_seq; clearing suspend_triggers resumes normally. */
    s2cp_event_director_init(&dir, 0x555111u, true);
    uint64_t rng_before = dir.rng_state;
    uint32_t seq_before = dir.next_event_seq;
    float time_before = dir.level_time_sec;

    snap = make_neutral_snap(4000u);
    snap.suspend_triggers = true;
    snap.any_player_overheating = true;
    snap.overheat_target_entity_id = 77u;
    snap.kills_in_last_10s = 5u;
    snap.kill_count_total = 30u;
    snap.min_player_health_pct = 0.10f;
    snap.any_player_downed = true;
    snap.boss_just_killed = true;

    for (int i = 0; i < 60; ++i) {
        snap.tick = 4000u + (uint32_t)i;
        CHECK(!s2cp_event_director_step(&dir, 1.0f, &snap, &evt),
              "suspend_triggers suppresses event triggers");
        CHECK(!dir.floor_cleared, "suspend_triggers does not latch dir.floor_cleared");
        CHECK(dir.rng_state == rng_before, "suspend_triggers does not mutate dir.rng_state");
        CHECK(dir.next_event_seq == seq_before, "suspend_triggers does not mutate dir.next_event_seq");
        CHECK(dir.total_triggers == 0u, "suspend_triggers does not increment total_triggers");
        CHECK((dir.level_time_sec - time_before) < 1e-6f && (time_before - dir.level_time_sec) < 1e-6f,
              "suspend_triggers does not advance level_time_sec");
    }

    snap.suspend_triggers = false;
    snap.any_player_downed = false;
    snap.min_player_health_pct = 1.0f;
    snap.kills_in_last_10s = 0u;
    snap.kill_count_total = 0u;
    snap.boss_just_killed = false;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "clearing suspend_triggers resumes normal triggering");

    /* 2. snap.floor_cleared == true latches dir.floor_cleared = true and suppresses all triggers
          even after snap.floor_cleared is later false and overheat/kills/crisis/timers are maxed,
          without mutating dir.rng_state or dir.next_event_seq. */
    s2cp_event_director_init(&dir, 0x555222u, true);
    snap = make_neutral_snap(4100u);
    snap.any_player_overheating = true;
    snap.overheat_target_entity_id = 77u;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "floor_cleared test: initial event fires before floor clear");

    rng_before = dir.rng_state;
    seq_before = dir.next_event_seq;
    uint32_t triggers_before = dir.total_triggers;

    snap = make_neutral_snap(4101u);
    snap.floor_cleared = true;
    snap.any_player_overheating = true;
    snap.min_player_health_pct = 0.05f;
    snap.any_player_downed = true;
    CHECK(!s2cp_event_director_step(&dir, 1.0f, &snap, &evt),
          "snap.floor_cleared == true blocks triggering");
    CHECK(dir.floor_cleared, "snap.floor_cleared == true latches dir.floor_cleared = true");
    CHECK(dir.rng_state == rng_before, "floor_cleared does not mutate dir.rng_state");
    CHECK(dir.next_event_seq == seq_before, "floor_cleared does not mutate dir.next_event_seq");

    /* Later steps with snap.floor_cleared = false and maxed triggers stay suppressed */
    snap.floor_cleared = false;
    snap.kills_in_last_10s = 10u;
    snap.kill_count_total = 100u;
    snap.terror_level = 3u;
    snap.boss_just_killed = true;
    snap.coop_min_ally_distance_m = 2.0f;
    for (int i = 0; i < 200; ++i) {
        snap.tick = 4102u + (uint32_t)i;
        CHECK(!s2cp_event_director_step(&dir, 1.0f, &snap, &evt),
              "latched dir.floor_cleared keeps suppressing all triggers even with maxed conditions");
        CHECK(dir.floor_cleared, "dir.floor_cleared stays latched true");
        CHECK(dir.rng_state == rng_before, "latched floor_cleared never mutates dir.rng_state");
        CHECK(dir.next_event_seq == seq_before, "latched floor_cleared never mutates dir.next_event_seq");
        CHECK(dir.total_triggers == triggers_before, "latched floor_cleared never increments total_triggers");
    }

    /* 3. s2cp_event_director_set_floor_cleared(&dir, ...) works as specified */
    s2cp_event_director_init(&dir, 0x555333u, true);
    rng_before = dir.rng_state;
    seq_before = dir.next_event_seq;
    s2cp_event_director_set_floor_cleared(&dir, true);
    CHECK(dir.floor_cleared, "set_floor_cleared(true) sets dir.floor_cleared = true");
    snap = make_neutral_snap(4400u);
    snap.any_player_overheating = true;
    snap.min_player_health_pct = 0.05f;
    snap.kills_in_last_10s = 8u;
    CHECK(!s2cp_event_director_step(&dir, 20.0f, &snap, &evt),
          "set_floor_cleared(true) suppresses triggers");
    CHECK(dir.rng_state == rng_before && dir.next_event_seq == seq_before,
          "set_floor_cleared(true) preserves rng_state and next_event_seq");

    s2cp_event_director_set_floor_cleared(&dir, false);
    CHECK(!dir.floor_cleared, "set_floor_cleared(false) clears dir.floor_cleared");
    snap.min_player_health_pct = 1.0f;
    snap.kills_in_last_10s = 0u;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "set_floor_cleared(false) restores normal triggering");

    /* 4. s2cp_event_director_init(&dir, next_seed, true) (simulating SetSeedForLevel on next floor)
          resets dir.floor_cleared = false and restores normal event triggering. */
    s2cp_event_director_set_floor_cleared(&dir, true);
    CHECK(dir.floor_cleared, "floor_cleared latched before level transition");
    s2cp_event_director_init(&dir, 0x555444u, true);
    CHECK(!dir.floor_cleared, "s2cp_event_director_init resets dir.floor_cleared = false");
    snap = make_neutral_snap(4500u);
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "next level after SetSeedForLevel triggers events normally");
}

static void test_json_registry_30_events_and_fallback(void) {
    /* Verify fallback built-in state first */
    s2cp_event_registry_reset_builtin();
    CHECK(!s2cp_event_registry_is_external(), "builtin registry is not external");
    CHECK(s2cp_event_registry_count() == 12u, "builtin registry has 12 events");
    CHECK(s2cp_event_registry_max_id() == 12u, "builtin registry max_id == 12");

    /* Missing file and malformed JSON must fail cleanly without corrupting registry */
    CHECK(!s2cp_event_registry_load_file("depot/777001_1001/does_not_exist_events.json"),
          "missing JSON file returns false");
    CHECK(s2cp_event_registry_count() == 12u && !s2cp_event_registry_is_external(),
          "failed file load preserves built-in 12-event fallback");

    const char *bad_json = "{ \"schema_version\": 1, \"events\": [ { \"id\": 1 } ";
    CHECK(!s2cp_event_registry_load_json(bad_json, strlen(bad_json)),
          "truncated JSON rejected");
    const char *dup_json =
        "{\"schema_version\":1,\"events\":["
        "{\"id\":1,\"code_name\":\"A\",\"depot_action_subid\":101,\"base_cooldown_sec\":10.0,\"priority\":5,"
        "\"title_en\":\"A\",\"desc_en\":\"A\",\"title_ru\":\"A\",\"desc_ru\":\"A\",\"trigger\":{}},"
        "{\"id\":1,\"code_name\":\"B\",\"depot_action_subid\":102,\"base_cooldown_sec\":10.0,\"priority\":5,"
        "\"title_en\":\"B\",\"desc_en\":\"B\",\"title_ru\":\"B\",\"desc_ru\":\"B\",\"trigger\":{}}]}";
    CHECK(!s2cp_event_registry_load_json(dup_json, strlen(dup_json)),
          "duplicate event ID rejected");
    CHECK(s2cp_event_registry_count() == 12u, "rejected JSON leaves registry intact");

    /* Load real depot/777001_1001/S2CoopPlus_events.json with all 30 events */
    CHECK(s2cp_event_registry_load_file("depot/777001_1001/S2CoopPlus_events.json"),
          "load real depot/777001_1001/S2CoopPlus_events.json");
    CHECK(s2cp_event_registry_is_external(), "loaded registry marked external");
    CHECK(s2cp_event_registry_count() == 30u, "loaded registry has 30 events");
    CHECK(s2cp_event_registry_max_id() == 30u, "loaded registry max_id == 30");

    for (uint32_t id = 1u; id <= 30u; ++id) {
        const s2cp_event_info_t *info = s2cp_event_get_info((s2cp_event_id_t)id);
        CHECK(info != NULL, "event 1..30 present in JSON registry");
        if (!info) continue;
        CHECK((uint32_t)info->id == id, "JSON event id matches slot");
        CHECK(info->depot_action_subid == 100u + id, "JSON depot_action_subid == 100 + id");
        CHECK(info->code_name && info->code_name[0] != '\0', "JSON code_name non-empty");
        CHECK(info->title_en && info->title_en[0] != '\0', "JSON title_en non-empty");
        CHECK(info->desc_en && info->desc_en[0] != '\0', "JSON desc_en non-empty");
        CHECK(info->title_ru && info->title_ru[0] != '\0', "JSON title_ru non-empty");
        CHECK(info->desc_ru && info->desc_ru[0] != '\0', "JSON desc_ru non-empty");
        CHECK(info->base_cooldown_sec > 0.0f && info->priority > 0u, "JSON cooldown/priority valid");
    }
    CHECK(s2cp_event_get_info((s2cp_event_id_t)31) == NULL, "unregistered id 31 returns NULL");

    /* Regression guard: verify existing v1.1 events 1..21 keep exact v1.1 parameters */
    struct v11_event_expect {
        uint32_t             id;
        const char          *code_name;
        uint32_t             client_local_subid;
        s2cp_exec_scope_t    exec_scope;
        s2cp_target_policy_t target_policy;
        s2cp_target_policy_t local_target_policy;
        bool                 chaos_second_target;
        bool                 crisis_priority;
        float                base_cooldown_sec;
        uint8_t              priority;
        uint16_t             min_players;
        bool                 require_no_downed;
    };
    static const struct v11_event_expect kV11Expect[21] = {
        {  1u, "EVT_CHAMBER_OVERPRESSURE",   0u, S2CP_EXEC_LOCAL_ALL_PEERS,       S2CP_TARGET_ALL_PLAYERS,        S2CP_TARGET_ALL_PLAYERS, false, false,  42.0f, 5u, 0u, false },
        {  2u, "EVT_HUNTER_SQUAD",           0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, true,  false,  75.0f, 5u, 0u, false },
        {  3u, "EVT_ORBITAL_LOCK",           0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, true,  false,  75.0f, 5u, 0u, false },
        {  4u, "EVT_THERMAL_RUPTURE",        0u, S2CP_EXEC_LOCAL_ALL_PEERS,       S2CP_TARGET_OVERHEAT_PLAYER,    S2CP_TARGET_ENTITY_ONLY, false, false,  28.0f, 6u, 0u, false },
        {  5u, "EVT_SHIELD_INTERFERENCE",    0u, S2CP_EXEC_LOCAL_ALL_PEERS,       S2CP_TARGET_ALL_PLAYERS,        S2CP_TARGET_ALL_PLAYERS, false, false,  45.0f, 5u, 2u, false },
        {  6u, "EVT_CHASSIS_BREACH",       134u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_LIVING_PLAYERS, false, true, 55.0f, 7u, 0u, false },
        {  7u, "EVT_RIGGED_DROP",            0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ENTITY_ONLY, false, false,  40.0f, 6u, 0u, false },
        {  8u, "EVT_GRID_BLACKOUT",        135u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, false, false,  80.0f, 5u, 0u, false },
        {  9u, "EVT_ACIDIC_FALLOUT",         0u, S2CP_EXEC_LOCAL_ALL_PEERS,       S2CP_TARGET_ALL_PLAYERS,        S2CP_TARGET_ALL_PLAYERS, false, false,  50.0f, 5u, 0u, false },
        { 10u, "EVT_SNIPER_OVERWATCH",       0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, true,  false,  75.0f, 5u, 0u, false },
        { 11u, "EVT_MAGAZINE_LOCK",          0u, S2CP_EXEC_LOCAL_ALL_PEERS,       S2CP_TARGET_ALL_PLAYERS,        S2CP_TARGET_ALL_PLAYERS, false, false,  48.0f, 5u, 0u, false },
        { 12u, "EVT_SHOCK_ASSAULT",          0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, true,  false,  75.0f, 5u, 0u, false },
        { 13u, "EVT_PRIORITY_TARGET",      131u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_HOST_RANDOM_LIVING, S2CP_TARGET_ENTITY_ONLY, false, false,  75.0f, 6u, 2u, true  },
        { 14u, "EVT_SUPPRESSION_PYLONS",     0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, false, false,  75.0f, 5u, 0u, false },
        { 15u, "EVT_EXECUTION_WARRANT",      0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, false, false, 100.0f, 6u, 0u, false },
        { 16u, "EVT_DOUBLE_FEED_SURGE",      0u, S2CP_EXEC_LOCAL_ALL_PEERS,       S2CP_TARGET_ALL_PLAYERS,        S2CP_TARGET_ALL_PLAYERS, false, false,  55.0f, 5u, 0u, false },
        { 17u, "EVT_MORTAR_BARRAGE",       132u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, false, false,  75.0f, 5u, 0u, false },
        { 18u, "EVT_CHRONO_RIFT",          133u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, false, false,  85.0f, 5u, 0u, false },
        { 19u, "EVT_TOXIC_CONTAINMENT",      0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, false, false,  85.0f, 5u, 0u, false },
        { 20u, "EVT_FIREBOX_AIRDROP",        0u, S2CP_EXEC_HOST_ONLY_WORLD_SPAWN, S2CP_TARGET_PRIMARY_LOWEST_HP,  S2CP_TARGET_ALL_PLAYERS, false, false,  80.0f, 5u, 0u, false },
        { 21u, "EVT_OPTICS_JAMMING",         0u, S2CP_EXEC_LOCAL_ALL_PEERS,       S2CP_TARGET_ALL_PLAYERS,        S2CP_TARGET_ALL_PLAYERS, false, false,  60.0f, 5u, 0u, false },
    };
    for (size_t i = 0u; i < 21u; ++i) {
        const struct v11_event_expect *ex = &kV11Expect[i];
        const s2cp_event_info_t *info = s2cp_event_get_info((s2cp_event_id_t)ex->id);
        CHECK(info != NULL, "v1.1 event present");
        if (!info) continue;
        CHECK(strcmp(info->code_name, ex->code_name) == 0, "v1.1 code_name unchanged");
        CHECK(info->depot_action_subid == 100u + ex->id, "v1.1 depot_action_subid unchanged");
        CHECK(info->client_local_action_subid == ex->client_local_subid, "v1.1 client_local_action_subid unchanged");
        CHECK(info->exec_scope == ex->exec_scope, "v1.1 exec_scope unchanged");
        CHECK(info->target_policy == ex->target_policy, "v1.1 target_policy unchanged");
        CHECK(info->local_target_policy == ex->local_target_policy, "v1.1 local_target_policy unchanged");
        CHECK(info->chaos_second_target == ex->chaos_second_target, "v1.1 chaos_second_target unchanged");
        CHECK(info->crisis_priority == ex->crisis_priority, "v1.1 crisis_priority unchanged");
        CHECK((info->base_cooldown_sec - ex->base_cooldown_sec) < 1e-4f &&
              (ex->base_cooldown_sec - info->base_cooldown_sec) < 1e-4f,
              "v1.1 base_cooldown_sec unchanged");
        CHECK(info->priority == ex->priority, "v1.1 priority unchanged");
        CHECK(info->trigger.min_players == ex->min_players, "v1.1 min_players unchanged");
        CHECK(info->trigger.require_no_downed == ex->require_no_downed, "v1.1 require_no_downed unchanged");
    }

    /* Verify exec_scope & HOST_ONLY_WORLD_SPAWN plan on Host vs Client vs Solo */
    s2cp_triggered_event_t evt;
    s2cp_event_exec_plan_t plan;

    /* id=13 EVT_PRIORITY_TARGET: HOST_ONLY_WORLD_SPAWN + client_local_action_subid=131 (TARGET_ENTITY) */
    memset(&evt, 0, sizeof(evt));
    evt.event_id         = (s2cp_event_id_t)13;
    evt.intensity_bps    = 10000u;
    evt.target_entity_id = 303u;
    evt.info             = s2cp_event_get_info((s2cp_event_id_t)13);
    CHECK(s2cp_event_plan_execution(&evt, true, true, &plan), "plan PRIORITY_TARGET on host");
    CHECK(plan.primary_action_subid == 113u && plan.local_action_subid == 131u &&
          plan.local_target_policy == S2CP_TARGET_ENTITY_ONLY && plan.show_hud_banner,
          "host runs spawn 113 + local mark 131 on TARGET_ENTITY");
    CHECK(s2cp_event_plan_execution(&evt, true, false, &plan), "plan PRIORITY_TARGET on client");
    CHECK(plan.primary_action_subid == 0u && plan.local_action_subid == 131u &&
          plan.local_target_policy == S2CP_TARGET_ENTITY_ONLY && plan.show_hud_banner,
          "client skips world spawn (0) and runs ONLY local mark 131 + HUD");

    /* id=14 EVT_SUPPRESSION_PYLONS: HOST_ONLY_WORLD_SPAWN with client_local=0 */
    evt.event_id = (s2cp_event_id_t)14;
    evt.info     = s2cp_event_get_info((s2cp_event_id_t)14);
    CHECK(s2cp_event_plan_execution(&evt, true, true, &plan) &&
          plan.primary_action_subid == 114u && plan.local_action_subid == 0u,
          "host spawns SUPPRESSION_PYLONS (114)");
    CHECK(s2cp_event_plan_execution(&evt, true, false, &plan) &&
          plan.primary_action_subid == 0u && plan.local_action_subid == 0u && plan.show_hud_banner,
          "client gets HUD only for SUPPRESSION_PYLONS (0 double spawns)");

    /* id=17 EVT_MORTAR_BARRAGE: HOST_ONLY_WORLD_SPAWN + local debuff 132 on ALL_PLAYERS */
    evt.event_id = (s2cp_event_id_t)17;
    evt.info     = s2cp_event_get_info((s2cp_event_id_t)17);
    CHECK(s2cp_event_plan_execution(&evt, true, true, &plan) &&
          plan.primary_action_subid == 117u && plan.local_action_subid == 132u &&
          plan.local_target_policy == S2CP_TARGET_ALL_PLAYERS,
          "host runs MORTAR_BARRAGE spawn 117 + local debuff 132");
    CHECK(s2cp_event_plan_execution(&evt, true, false, &plan) &&
          plan.primary_action_subid == 0u && plan.local_action_subid == 132u &&
          plan.local_target_policy == S2CP_TARGET_ALL_PLAYERS,
          "client runs ONLY local debuff 132 + HUD for MORTAR_BARRAGE");

    /* id=16 EVT_DOUBLE_FEED_SURGE: LOCAL_ALL_PEERS runs on both host and client */
    evt.event_id = (s2cp_event_id_t)16;
    evt.info     = s2cp_event_get_info((s2cp_event_id_t)16);
    CHECK(s2cp_event_plan_execution(&evt, true, false, &plan) &&
          plan.primary_action_subid == 116u && plan.primary_target_policy == S2CP_TARGET_ALL_PLAYERS,
          "LOCAL_ALL_PEERS runs 116 on remote client");

    /* Verify execution plans for v1.2 events 22..30 */
    struct v12_plan_expect {
        uint32_t             id;
        const char          *code_name;
        uint32_t             host_primary_subid;
        uint32_t             client_primary_subid;
        s2cp_target_policy_t primary_policy;
        uint32_t             local_subid;
        s2cp_target_policy_t local_policy;
        bool                 chaos_second_target;
    };
    static const struct v12_plan_expect kV12Plans[9] = {
        { 22u, "EVT_RIOT_PHALANX",       122u,   0u, S2CP_TARGET_PRIMARY_LOWEST_HP,  0u, S2CP_TARGET_ALL_PLAYERS, true  },
        { 23u, "EVT_ION_LANCE_SWEEP",    123u,   0u, S2CP_TARGET_PRIMARY_LOWEST_HP, 136u, S2CP_TARGET_ALL_PLAYERS, false },
        { 24u, "EVT_ARC_STORM_FRONT",    124u,   0u, S2CP_TARGET_PRIMARY_LOWEST_HP, 137u, S2CP_TARGET_ALL_PLAYERS, false },
        { 25u, "EVT_RECOIL_FEEDBACK",    125u, 125u, S2CP_TARGET_ALL_PLAYERS,         0u, S2CP_TARGET_ALL_PLAYERS, false },
        { 26u, "EVT_THERMAL_THROTTLE",   126u, 126u, S2CP_TARGET_ALL_PLAYERS,         0u, S2CP_TARGET_ALL_PLAYERS, false },
        { 27u, "EVT_SIEGE_SPIDER_NEST",  127u,   0u, S2CP_TARGET_PRIMARY_LOWEST_HP,   0u, S2CP_TARGET_ALL_PLAYERS, false },
        { 28u, "EVT_BREACHER_SPEARHEAD", 128u,   0u, S2CP_TARGET_PRIMARY_LOWEST_HP,   0u, S2CP_TARGET_ALL_PLAYERS, true  },
        { 29u, "EVT_SIGNAL_DISRUPTOR",   129u,   0u, S2CP_TARGET_PRIMARY_LOWEST_HP, 138u, S2CP_TARGET_ALL_PLAYERS, false },
        { 30u, "EVT_CROSSFIRE_PROTOCOL", 130u,   0u, S2CP_TARGET_HOST_RANDOM_LIVING, 139u, S2CP_TARGET_ALL_PLAYERS, false },
    };
    for (size_t i = 0u; i < 9u; ++i) {
        const struct v12_plan_expect *ep = &kV12Plans[i];
        const s2cp_event_info_t *info = s2cp_event_get_info((s2cp_event_id_t)ep->id);
        CHECK(info != NULL && strcmp(info->code_name, ep->code_name) == 0,
              "v1.2 event present with expected code_name");
        if (!info) continue;

        memset(&evt, 0, sizeof(evt));
        evt.event_id = (s2cp_event_id_t)ep->id;
        evt.intensity_bps = 20000u; /* Chaos 2.0x to verify chaos_second_target */
        evt.target_entity_id = 42u;
        evt.info = info;

        CHECK(s2cp_event_plan_execution(&evt, true, true, &plan), "v1.2 host plan succeeds");
        CHECK(plan.primary_action_subid == ep->host_primary_subid &&
              plan.primary_target_policy == ep->primary_policy &&
              plan.local_action_subid == ep->local_subid &&
              (ep->local_subid == 0u || plan.local_target_policy == ep->local_policy) &&
              plan.apply_chaos_second_target == ep->chaos_second_target &&
              plan.show_hud_banner,
              "v1.2 host execution plan matches spec");

        CHECK(s2cp_event_plan_execution(&evt, true, false, &plan), "v1.2 client plan succeeds");
        CHECK(plan.primary_action_subid == ep->client_primary_subid &&
              plan.primary_target_policy == ep->primary_policy &&
              plan.local_action_subid == ep->local_subid &&
              (ep->local_subid == 0u || plan.local_target_policy == ep->local_policy) &&
              !plan.apply_chaos_second_target &&
              plan.show_hud_banner,
              "v1.2 remote client execution plan prevents world double-spawns");
    }

    /* HOST_RANDOM_LIVING: order-independent sorted SplitMix64 target choice + wire roundtrip */
    uint32_t seen_targets_mask = 0u;
    for (uint32_t seed = 100u; seed < 124u; ++seed) {
        s2cp_event_director_t d_a, d_b, d_cli;
        s2cp_event_director_init(&d_a, seed, true);
        s2cp_event_director_init(&d_b, seed, true);
        s2cp_event_director_init(&d_cli, seed, true);

        s2cp_game_snapshot_t sa = make_neutral_snap(3000u);
        sa.player_count = 3u;
        sa.any_player_downed = false;
        sa.living_player_count = 3u;
        sa.living_player_entity_ids[0] = 300u;
        sa.living_player_entity_ids[1] = 100u;
        sa.living_player_entity_ids[2] = 200u;

        s2cp_game_snapshot_t sb = sa;
        sb.living_player_entity_ids[0] = 200u;
        sb.living_player_entity_ids[1] = 300u;
        sb.living_player_entity_ids[2] = 100u;

        /* Step to t=51s (PRIORITY_TARGET prio 6 wins over timed/50s prio 5 events) */
        s2cp_triggered_event_t ea, eb;
        bool fa = s2cp_event_director_step(&d_a, 51.0f, &sa, &ea);
        bool fb = s2cp_event_director_step(&d_b, 51.0f, &sb, &eb);
        CHECK(fa && fb, "HOST_RANDOM_LIVING triggers at t=51s");
        CHECK(ea.event_id == (s2cp_event_id_t)13 && eb.event_id == (s2cp_event_id_t)13,
              "EVT_PRIORITY_TARGET selected at t=51s in 3p co-op");
        CHECK(ea.target_entity_id == eb.target_entity_id,
              "HOST_RANDOM_LIVING target is identical regardless of input player order");
        CHECK(ea.target_entity_id == 100u || ea.target_entity_id == 200u || ea.target_entity_id == 300u,
              "HOST_RANDOM_LIVING target is one of the living players");
        if (ea.target_entity_id == 100u) seen_targets_mask |= 1u;
        if (ea.target_entity_id == 200u) seen_targets_mask |= 2u;
        if (ea.target_entity_id == 300u) seen_targets_mask |= 4u;

        /* Wire roundtrip: client strictly receives host-chosen target_entity_id */
        verify_wire_roundtrip_for_event(&ea, &d_cli);
    }
    CHECK(seen_targets_mask == 7u, "HOST_RANDOM_LIVING distributes across all 3 living players");

    /* PRIORITY_TARGET (13) and CROSSFIRE_PROTOCOL (30) must NOT trigger when any_player_downed == true */
    {
        s2cp_event_director_t d_down;
        s2cp_event_director_init(&d_down, 777u, true);
        s2cp_game_snapshot_t sd = make_neutral_snap(3100u);
        sd.player_count = 2u;
        sd.any_player_downed = true;
        sd.living_player_count = 1u;
        sd.living_player_entity_ids[0] = 100u;
        for (int step = 0; step < 80; ++step) {
            s2cp_triggered_event_t ed;
            if (s2cp_event_director_step(&d_down, 1.0f, &sd, &ed)) {
                CHECK(ed.event_id != (s2cp_event_id_t)13 && ed.event_id != (s2cp_event_id_t)30,
                      "EVT_PRIORITY_TARGET and EVT_CROSSFIRE_PROTOCOL blocked when any_player_downed is true");
            }
        }
    }

    /* Full 30-event anti-spam rotation long run across 6 seeds x 4 regimes */
    static const uint32_t kSeeds[6] = {
        58939u, 54283u, 92066u, 0xA11CE001u, 0xBEEF4202u, 0x77700103u
    };
    struct regime30 {
        const char *label;
        uint16_t    player_count;
        bool        chaos;
        float       scale;
        float       min_global_cd;
    };
    static const struct regime30 kRegimes[4] = {
        { "v12-solo-normal", 1u, false, 1.0f, 120.0f },
        { "v12-solo-chaos",  1u, true,  1.0f,  60.0f },
        { "v12-coop-normal", 2u, false, 1.0f, 120.0f },
        { "v12-coop-chaos",  2u, true,  1.0f,  60.0f }
    };

    bool seen_solo[S2CP_EVENT_CAPACITY];
    bool seen_coop[S2CP_EVENT_CAPACITY];
    memset(seen_solo, 0, sizeof(seen_solo));
    memset(seen_coop, 0, sizeof(seen_coop));

    for (size_t s = 0u; s < 6u; ++s) {
        for (size_t r = 0u; r < 4u; ++r) {
            const struct regime30 *reg = &kRegimes[r];
            s2cp_event_director_t dir;
            s2cp_event_director_init(&dir, kSeeds[s], true);

            s2cp_event_id_t history[64];
            uint32_t counts[S2CP_EVENT_CAPACITY];
            memset(counts, 0, sizeof(counts));

            uint32_t total_fired = 0u;
            float sim_t = 0.0f;
            float last_fire_t = -1000.0f;
            const float dt = 0.5f;

            for (uint32_t step = 0u; step < 36000u && total_fired < 60u; ++step) {
                sim_t += dt;
                s2cp_game_snapshot_t snap = make_neutral_snap(8000u + step);
                snap.player_count = reg->player_count;
                snap.chaos_protocol_active = reg->chaos;
                snap.event_cadence_scale = reg->scale;
                snap.kill_count_total = step / 4u;
                snap.terror_level = step / 150u;
                snap.kills_in_last_10s = ((step % 41u) < 12u) ? 5u : (((step % 29u) < 10u) ? 3u : 1u);
                snap.any_player_overheating = ((step % 73u) >= 10u && (step % 73u) <= 23u);
                snap.overheat_target_entity_id = snap.any_player_overheating ? 77u : 0u;
                snap.min_player_health_pct = ((step % 223u) >= 150u && (step % 223u) <= 169u) ? 0.20f : 0.85f;
                snap.boss_just_killed = (step == 600u || step == 1400u || step == 2200u);
                snap.coop_min_ally_distance_m = (reg->player_count >= 2u && (step % 89u) < 28u) ? 5.0f : 22.0f;
                snap.living_player_count = (uint8_t)reg->player_count;
                snap.living_player_entity_ids[0] = 42u;
                snap.living_player_entity_ids[1] = 84u;

                s2cp_triggered_event_t ev;
                if (s2cp_event_director_step(&dir, dt, &snap, &ev)) {
                    if (total_fired > 0u) {
                        float gap = sim_t - last_fire_t;
                        if (gap + 1e-3f < reg->min_global_cd) {
                            fprintf(stderr, "[FAIL] v1.2 seed=%u %s gap=%.2f < %.2f\n",
                                    kSeeds[s], reg->label, (double)gap, (double)reg->min_global_cd);
                            g_failures++;
                        }
                        if (ev.event_id == history[total_fired - 1u]) {
                            fprintf(stderr, "[FAIL] v1.2 seed=%u %s back-to-back repeat evt=%d\n",
                                    kSeeds[s], reg->label, (int)ev.event_id);
                            g_failures++;
                        }
                    }
                    if (total_fired >= 3u) {
                        if (ev.event_id == history[total_fired - 2u] &&
                            history[total_fired - 1u] == history[total_fired - 3u]) {
                            fprintf(stderr, "[FAIL] v1.2 seed=%u %s A-B-A-B ping-pong (%d <-> %d)\n",
                                    kSeeds[s], reg->label,
                                    (int)history[total_fired - 1u], (int)ev.event_id);
                            g_failures++;
                        }
                    }
                    last_fire_t = sim_t;
                    history[total_fired++] = ev.event_id;
                    counts[(uint32_t)ev.event_id]++;
                    if (reg->player_count == 1u) {
                        seen_solo[(uint32_t)ev.event_id] = true;
                    } else {
                        seen_coop[(uint32_t)ev.event_id] = true;
                    }
                }
            }

            CHECK(total_fired >= 50u && total_fired < 64u,
                  "30-event simulation produced >= 50 and < 64 events");
            uint32_t max_cnt = 0u;
            for (uint32_t id = 1u; id <= 30u; ++id) {
                if (counts[id] > max_cnt) {
                    max_cnt = counts[id];
                }
            }
            if (max_cnt * 100u > total_fired * 30u) {
                fprintf(stderr, "[FAIL] v1.2 seed=%u %s max event share %u/%u (>30%%)\n",
                        kSeeds[s], reg->label, max_cnt, total_fired);
                g_failures++;
            }
        }
    }

    for (uint32_t id = 1u; id <= 30u; ++id) {
        if (id == 5u || id == 13u || id == 30u) {
            CHECK(!seen_solo[id], "solo never triggers co-op-only events (5, 13, 30)");
            CHECK(seen_coop[id], "co-op triggers co-op-only events (5, 13, 30)");
        } else {
            CHECK(seen_solo[id], "solo 30-event long-run covers all 27 solo-eligible events");
            CHECK(seen_coop[id], "co-op 30-event long-run covers all 30 events");
        }
    }

    s2cp_event_registry_reset_builtin();
}

static void test_disable_event_director_and_quiet_sector(void) {
    s2cp_event_director_t dir;
    s2cp_triggered_event_t evt;
    s2cp_game_snapshot_t snap;

    /* 1. EnableEventDirector=0 (enabled=false): suppresses step() AND apply_remote() */
    s2cp_event_director_init(&dir, 0x269001u, false);
    uint64_t rng0 = dir.rng_state;
    uint32_t seq0 = dir.next_event_seq;
    snap = make_neutral_snap(6000u);
    snap.any_player_overheating = true;
    snap.overheat_target_entity_id = 42u;
    snap.kills_in_last_10s = 8u;
    snap.kill_count_total = 30u;
    snap.min_player_health_pct = 0.10f;
    snap.any_player_downed = true;
    snap.terror_level = 3u;
    snap.boss_just_killed = true;

    for (int i = 0; i < 60; ++i) {
        snap.tick = 6000u + (uint32_t)i;
        CHECK(!s2cp_event_director_step(&dir, 1.0f, &snap, &evt),
              "enabled=false suppresses s2cp_event_director_step");
    }
    CHECK(dir.rng_state == rng0 && dir.next_event_seq == seq0 &&
          dir.total_triggers == 0u && dir.level_time_sec == 0.0f,
          "enabled=false leaves director state untouched during step()");

    s2cp_event_trigger_t wire;
    memset(&wire, 0, sizeof(wire));
    wire.event_seq        = 1u;
    wire.event_id         = (uint16_t)EVT_THERMAL_RUPTURE;
    wire.intensity_bps    = 10000u;
    wire.tick             = 6050u;
    wire.target_entity_id = 42u;
    wire.rng_seed         = 0xAABBCCDDEEFF0011ULL;
    CHECK(!s2cp_event_director_apply_remote(&dir, &wire, &evt),
          "enabled=false suppresses s2cp_event_director_apply_remote");
    CHECK(dir.last_event_id == EVT_NONE && dir.prev_event_id == EVT_NONE &&
          dir.total_triggers == 0u && dir.next_event_seq == seq0,
          "enabled=false leaves director state untouched during apply_remote()");

    /* 2. Quiet Sector (269) -> snap.suspend_triggers=true suppresses step() */
    s2cp_event_director_init(&dir, 0x269002u, true);
    rng0 = dir.rng_state;
    seq0 = dir.next_event_seq;
    snap.suspend_triggers = true;
    for (int i = 0; i < 90; ++i) {
        snap.tick = 6100u + (uint32_t)i;
        CHECK(!s2cp_event_director_step(&dir, 1.0f, &snap, &evt),
              "Quiet Sector suspend_triggers suppresses step()");
    }
    CHECK(!dir.floor_cleared && dir.rng_state == rng0 &&
          dir.next_event_seq == seq0 && dir.total_triggers == 0u &&
          dir.level_time_sec == 0.0f,
          "Quiet Sector suspend_triggers preserves director state without latching floor_cleared");

    /* 3. Both off (enabled=true, suspend_triggers=false): normal triggering + apply_remote */
    snap = make_neutral_snap(6200u);
    snap.suspend_triggers = false;
    snap.any_player_overheating = true;
    snap.overheat_target_entity_id = 42u;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "normal triggering works when enabled=true and suspend_triggers=false");

    s2cp_event_director_t remote_cli;
    s2cp_event_director_init(&remote_cli, 0x269002u, true);
    s2cp_event_to_wire(&evt, &wire);
    s2cp_triggered_event_t remote_evt;
    CHECK(s2cp_event_director_apply_remote(&remote_cli, &wire, &remote_evt) &&
          remote_evt.event_id == EVT_THERMAL_RUPTURE,
          "apply_remote works when enabled=true");
}

static void test_custom_intervals_and_chaos_scale(void) {
    s2cp_event_director_t dir;
    s2cp_triggered_event_t evt;
    s2cp_game_snapshot_t snap;

    /* 1. Default intervals after init: 120.0f normal / 60.0f Chaos */
    s2cp_event_director_init(&dir, 0x314159u, true);
    CHECK(fabsf(dir.event_interval_sec - 120.0f) < 1e-4f,
          "default event_interval_sec == 120.0f");
    CHECK(fabsf(dir.chaos_event_interval_sec - 60.0f) < 1e-4f,
          "default chaos_event_interval_sec == 60.0f");

    /* 2. Custom INI intervals (90.0f normal / 45.0f Chaos) at ChaosScale = 1.0f */
    s2cp_event_director_set_intervals(&dir, 90.0f, 45.0f);
    CHECK(fabsf(dir.event_interval_sec - 90.0f) < 1e-4f,
          "custom event_interval_sec == 90.0f");
    CHECK(fabsf(dir.chaos_event_interval_sec - 45.0f) < 1e-4f,
          "custom chaos_event_interval_sec == 45.0f");

    snap = make_neutral_snap(7000u);
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "custom 90s normal: initial trigger");
    snap.any_player_overheating = false;
    snap.min_player_health_pct = 0.10f;
    CHECK(!s2cp_event_director_step(&dir, 89.5f, &snap, &evt),
          "custom 90s normal: blocks at 89.5s (<90.0s)");
    CHECK(s2cp_event_director_step(&dir, 0.6f, &snap, &evt) &&
          evt.event_id == EVT_CHASSIS_BREACH,
          "custom 90s normal: allows at 90.1s (>=90.0s)");

    s2cp_event_director_init(&dir, 0x31415Au, true);
    s2cp_event_director_set_intervals(&dir, 90.0f, 45.0f);
    snap = make_neutral_snap(7100u);
    snap.chaos_protocol_active = true;
    snap.event_cadence_scale = 1.0f;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "custom 45s Chaos: initial trigger");
    CHECK(evt.intensity_bps == 20000u,
          "custom 45s Chaos keeps intensity_bps == 20000");
    snap.any_player_overheating = false;
    snap.min_player_health_pct = 0.10f;
    CHECK(!s2cp_event_director_step(&dir, 44.5f, &snap, &evt),
          "custom 45s Chaos: blocks at 44.5s (<45.0s, no double-halving)");
    CHECK(s2cp_event_director_step(&dir, 0.6f, &snap, &evt) &&
          evt.event_id == EVT_CHASSIS_BREACH,
          "custom 45s Chaos: allows at 45.1s (>=45.0s)");

    /* 3. ChaosScale table on default 120.0f / 60.0f intervals */
    struct scale_case {
        const char *label;
        bool        chaos;
        float       scale;
        float       expected_gcd;
    };
    static const struct scale_case kScaleCases[6] = {
        { "normal scale=1.0", false, 1.0f, 120.0f },
        { "chaos  scale=1.0", true,  1.0f,  60.0f },
        { "normal scale=2.0", false, 2.0f,  60.0f },
        { "chaos  scale=2.0", true,  2.0f,  30.0f },
        { "normal scale=0.5", false, 0.5f, 240.0f },
        { "chaos  scale=0.5", true,  0.5f, 120.0f }
    };
    for (size_t i = 0u; i < 6u; ++i) {
        const struct scale_case *sc = &kScaleCases[i];
        s2cp_event_director_init(&dir, 0x314160u + (uint32_t)i, true);
        snap = make_neutral_snap(7200u + (uint32_t)i * 10u);
        snap.chaos_protocol_active = sc->chaos;
        snap.event_cadence_scale = sc->scale;
        snap.any_player_overheating = true;
        CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
              evt.event_id == EVT_THERMAL_RUPTURE,
              "ChaosScale table: initial trigger");
        snap.any_player_overheating = false;
        snap.min_player_health_pct = 0.10f;
        CHECK(!s2cp_event_director_step(&dir, sc->expected_gcd - 0.5f, &snap, &evt),
              "ChaosScale table: blocks 0.5s before expected cooldown");
        CHECK(s2cp_event_director_step(&dir, 0.6f, &snap, &evt) &&
              evt.event_id == EVT_CHASSIS_BREACH,
              "ChaosScale table: allows after expected cooldown");
    }

    /* 4. Clamping [10.0, 600.0] / [5.0, 600.0] and non-finite fallback */
    s2cp_event_director_init(&dir, 0x314170u, true);
    s2cp_event_director_set_intervals(&dir, 1.0f, 1.0f);
    CHECK(fabsf(dir.event_interval_sec - 10.0f) < 1e-4f,
          "set_intervals clamps low normal interval to 10.0f");
    CHECK(fabsf(dir.chaos_event_interval_sec - 5.0f) < 1e-4f,
          "set_intervals clamps low chaos interval to 5.0f");

    s2cp_event_director_set_intervals(&dir, 9999.0f, 9999.0f);
    CHECK(fabsf(dir.event_interval_sec - 600.0f) < 1e-4f,
          "set_intervals clamps high normal interval to 600.0f");
    CHECK(fabsf(dir.chaos_event_interval_sec - 600.0f) < 1e-4f,
          "set_intervals clamps high chaos interval to 600.0f");

    s2cp_event_director_set_intervals(&dir, NAN, INFINITY);
    CHECK(fabsf(dir.event_interval_sec - 120.0f) < 1e-4f,
          "set_intervals non-finite normal interval falls back to 120.0f");
    CHECK(fabsf(dir.chaos_event_interval_sec - 60.0f) < 1e-4f,
          "set_intervals non-finite chaos interval falls back to 60.0f");

    /* 5. Anti-spam rotation preserved under custom intervals (90.0f / 45.0f) */
    for (int chaos_mode = 0; chaos_mode <= 1; ++chaos_mode) {
        bool chaos = (chaos_mode != 0);
        float min_gap = chaos ? 45.0f : 90.0f;
        s2cp_event_director_init(&dir, 0x314180u + (uint32_t)chaos_mode, true);
        s2cp_event_director_set_intervals(&dir, 90.0f, 45.0f);

        s2cp_event_id_t history[24];
        uint32_t counts[EVT_MAX_COUNT];
        memset(counts, 0, sizeof(counts));
        uint32_t total_fired = 0u;
        float sim_t = 0.0f;
        float last_fire_t = -1000.0f;
        const float dt = 0.5f;

        for (uint32_t step = 0u; step < 12000u && total_fired < 20u; ++step) {
            sim_t += dt;
            s2cp_game_snapshot_t rs = make_neutral_snap(7500u + step);
            rs.player_count = 2u;
            rs.chaos_protocol_active = chaos;
            rs.event_cadence_scale = 1.0f;
            rs.kill_count_total = step / 4u;
            rs.terror_level = step / 180u;
            rs.kills_in_last_10s = ((step % 40u) < 12u) ? 5u : 1u;
            rs.any_player_overheating = ((step % 70u) >= 10u && (step % 70u) <= 13u);
            rs.overheat_target_entity_id = rs.any_player_overheating ? 77u : 0u;
            rs.min_player_health_pct = ((step % 220u) >= 150u && (step % 220u) <= 156u) ? 0.20f : 0.85f;
            rs.coop_min_ally_distance_m = ((step % 90u) < 16u) ? 5.0f : 22.0f;

            if (s2cp_event_director_step(&dir, dt, &rs, &evt)) {
                if (total_fired > 0u) {
                    float gap = sim_t - last_fire_t;
                    CHECK(gap + 1e-3f >= min_gap,
                          "custom interval rotation enforces minimum global cooldown");
                    CHECK(evt.event_id != history[total_fired - 1u],
                          "custom interval rotation blocks back-to-back repeat");
                }
                if (total_fired >= 3u) {
                    CHECK(!(evt.event_id == history[total_fired - 2u] &&
                            history[total_fired - 1u] == history[total_fired - 3u]),
                          "custom interval rotation blocks A-B-A-B ping-pong");
                }
                last_fire_t = sim_t;
                history[total_fired++] = evt.event_id;
                counts[evt.event_id]++;
            }
        }
        CHECK(total_fired == 20u, "custom interval rotation fired 20 events");
        uint32_t max_cnt = 0u;
        for (int id = 1; id < EVT_MAX_COUNT; ++id) {
            if (counts[id] > max_cnt) max_cnt = counts[id];
        }
        CHECK(max_cnt * 100u <= total_fired * 30u,
              "custom interval rotation respects <=30% max share cap");
    }
}

static void test_antirepeat_window_floors_and_seed_diversity(void) {
    CHECK(s2cp_event_registry_load_file("depot/777001_1001/S2CoopPlus_events.json"),
          "anti-repeat suite loads 30-event JSON registry");
    CHECK(s2cp_event_registry_count() == 30u, "anti-repeat suite has 30 events");

    /* 1. Rolling 8-event exclusion window + full-pool uniform rotation (30 co-op / 27 solo) */
    for (int mode = 0; mode < 2; ++mode) {
        bool is_coop = (mode == 1);
        uint32_t expected_pool = is_coop ? 30u : 27u;
        s2cp_event_director_t dir;
        s2cp_event_director_init(&dir, is_coop ? 0x2026C00Du : 0x20265010u, true);

        s2cp_event_id_t history[96];
        uint32_t counts[S2CP_EVENT_CAPACITY];
        memset(counts, 0, sizeof(counts));

        uint32_t total_fired = 0u;
        uint32_t target_events = expected_pool * 3u;
        const float dt = 1.0f;

        for (uint32_t step = 0u; step < 30000u && total_fired < target_events; ++step) {
            s2cp_game_snapshot_t snap = make_neutral_snap(10000u + step);
            snap.player_count = is_coop ? 2u : 1u;
            snap.chaos_protocol_active = true; /* 60s global CD */
            snap.event_cadence_scale = 1.0f;
            snap.kill_count_total = step;
            snap.kills_in_last_10s = 6u;
            snap.terror_level = 3u;
            snap.any_player_overheating = true;
            snap.overheat_target_entity_id = 42u;
            snap.any_player_downed = false;
            snap.min_player_health_pct = 0.20f; /* keeps EVT_CHASSIS_BREACH (prio 7) constantly eligible */
            snap.coop_min_ally_distance_m = is_coop ? 4.0f : 25.0f;
            snap.living_player_count = (uint8_t)snap.player_count;
            snap.living_player_entity_ids[0] = 42u;
            snap.living_player_entity_ids[1] = 84u;

            /* Wait until t >= 95s so all 30 (or 27) events are simultaneously eligible from trigger #1 */
            if (step < 95u) {
                snap.suspend_triggers = false;
                /* keep conditions quiet during warm-up so all timers unlock together */
                snap.kills_in_last_10s = 0u;
                snap.any_player_overheating = false;
                snap.min_player_health_pct = 1.0f;
                snap.coop_min_ally_distance_m = 25.0f;
                snap.kill_count_total = 0u;
                snap.terror_level = 0u;
            }

            s2cp_triggered_event_t evt;
            if (s2cp_event_director_step(&dir, dt, &snap, &evt)) {
                /* Zero repeats within sliding window of S2CP_RECENT_HISTORY_LEN (8) events */
                uint32_t win = (total_fired < S2CP_RECENT_HISTORY_LEN)
                                   ? total_fired : (uint32_t)S2CP_RECENT_HISTORY_LEN;
                for (uint32_t k = 1u; k <= win; ++k) {
                    if (evt.event_id == history[total_fired - k]) {
                        fprintf(stderr, "[FAIL] mode=%d repeat within %u-event window: evt=%d at idx=%u\n",
                                mode, (unsigned)S2CP_RECENT_HISTORY_LEN, (int)evt.event_id, total_fired);
                        g_failures++;
                    }
                }
                history[total_fired++] = evt.event_id;
                counts[(uint32_t)evt.event_id]++;

                /* After the first full cycle (when warm-up was skipped cleanly), no single event
                 * may dominate or jump ahead of unseen events (even crisis prio 7 Chassis Breach). */
                if (total_fired == expected_pool) {
                    uint32_t distinct_first_cycle = 0u;
                    for (uint32_t id = 1u; id <= 30u; ++id) {
                        if (counts[id] > 0u) distinct_first_cycle++;
                    }
                    CHECK(distinct_first_cycle >= expected_pool - 2u,
                          "first full cycle covers nearly every eligible event before repeats");
                }
            }
        }

        CHECK(total_fired == target_events, "3-cycle rotation fired all expected events");
        uint32_t min_c = UINT32_MAX;
        uint32_t max_c = 0u;
        for (uint32_t id = 1u; id <= 30u; ++id) {
            bool coop_only = (id == 5u || id == 13u || id == 30u);
            if (!is_coop && coop_only) {
                CHECK(counts[id] == 0u, "solo excludes co-op-only events in 3-cycle test");
                continue;
            }
            if (counts[id] < min_c) min_c = counts[id];
            if (counts[id] > max_c) max_c = counts[id];
        }
        CHECK(min_c >= 2u && max_c <= 4u && (max_c - min_c) <= 1u,
              "3-cycle rotation distributes evenly across all eligible events (max-min <= 1)");
    }

    /* 2. Multi-floor run simulation (10 floors with reset_level(preserve_run_counts=true)):
     *    Early-reactive conditions (co-op proximity, overheat, 4-5 kills, low HP) are hot from
     *    t=0s on EVERY floor. Must NEVER repeat back-to-back or within the last 8 events across
     *    floor transitions, and must preserve intervals/history while clearing floor_cleared. */
    for (int mode = 0; mode < 2; ++mode) {
        bool is_coop = (mode == 1);
        s2cp_event_director_t dir;
        s2cp_event_director_init(&dir, 0xF10000u + (uint32_t)mode, true);
        s2cp_event_director_set_intervals(&dir, 120.0f, 60.0f);

        s2cp_event_id_t run_history[64];
        uint32_t run_counts[S2CP_EVENT_CAPACITY];
        memset(run_counts, 0, sizeof(run_counts));
        uint32_t run_fired = 0u;

        for (uint32_t floor_idx = 1u; floor_idx <= 10u; ++floor_idx) {
            if (floor_idx > 1u) {
                uint32_t prev_total = dir.total_triggers;
                uint8_t prev_recent = dir.recent_history_count;
                s2cp_event_id_t prev_last = dir.last_event_id;
                s2cp_event_director_set_floor_cleared(&dir, true);
                s2cp_event_director_reset_level(&dir, 0xF10000u + floor_idx * 7919u, true, true);
                CHECK(!dir.floor_cleared, "reset_level clears floor_cleared latch");
                CHECK(dir.level_time_sec == 0.0f, "reset_level resets level_time_sec");
                CHECK(dir.total_triggers == prev_total, "reset_level(true) preserves total_triggers");
                CHECK(dir.recent_history_count == prev_recent, "reset_level(true) preserves recent_history_count");
                CHECK(dir.last_event_id == prev_last, "reset_level(true) preserves last_event_id");
                CHECK(fabsf(dir.event_interval_sec - 120.0f) < 1e-4f &&
                      fabsf(dir.chaos_event_interval_sec - 60.0f) < 1e-4f,
                      "reset_level preserves configured intervals");
            }

            /* Simulate a 210s floor (1..2 events per floor under 120s normal interval) */
            for (uint32_t sec = 0u; sec < 210u; ++sec) {
                s2cp_game_snapshot_t snap = make_neutral_snap(floor_idx * 1000u + sec);
                snap.player_count = is_coop ? 2u : 1u;
                snap.chaos_protocol_active = false;
                snap.event_cadence_scale = 1.0f;
                snap.kill_count_total = sec / 3u;
                snap.kills_in_last_10s = (sec >= 6u) ? 5u : 0u;
                snap.terror_level = (sec >= 40u) ? 2u : 0u;
                snap.any_player_overheating = (sec >= 8u && (sec % 15u) < 4u);
                snap.overheat_target_entity_id = snap.any_player_overheating ? 42u : 0u;
                snap.min_player_health_pct = (sec >= 12u && (sec % 40u) < 5u) ? 0.20f : 0.90f;
                snap.coop_min_ally_distance_m = is_coop ? 4.0f : 25.0f;
                snap.living_player_count = (uint8_t)snap.player_count;
                snap.living_player_entity_ids[0] = 42u;
                snap.living_player_entity_ids[1] = 84u;

                s2cp_triggered_event_t evt;
                if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) {
                    uint32_t win = (run_fired < S2CP_RECENT_HISTORY_LEN)
                                       ? run_fired : (uint32_t)S2CP_RECENT_HISTORY_LEN;
                    for (uint32_t k = 1u; k <= win; ++k) {
                        if (evt.event_id == run_history[run_fired - k]) {
                            fprintf(stderr, "[FAIL] multi-floor mode=%d floor=%u repeat within %u-window: evt=%d\n",
                                    mode, floor_idx, (unsigned)S2CP_RECENT_HISTORY_LEN, (int)evt.event_id);
                            g_failures++;
                        }
                    }
                    if (run_fired < 64u) {
                        run_history[run_fired++] = evt.event_id;
                    }
                    run_counts[(uint32_t)evt.event_id]++;
                }
            }
        }

        CHECK(run_fired >= 12u, "10-floor run fired >= 12 events");
        uint32_t distinct_run = 0u;
        uint32_t max_run_cnt = 0u;
        for (uint32_t id = 1u; id <= 30u; ++id) {
            if (run_counts[id] > 0u) distinct_run++;
            if (run_counts[id] > max_run_cnt) max_run_cnt = run_counts[id];
        }
        CHECK(distinct_run == run_fired && max_run_cnt == 1u,
              "10-floor run fires completely distinct events with zero repeats across all 10 floors");
    }

    /* 3. Consecutive new runs (reset_level(preserve_run_counts=false)) with same level_seed=0:
     *    Must reset trigger_counts/total_triggers, preserve recent_history, and open 8 consecutive
     *    runs with 8 completely distinct events (zero duplicate opening events). */
    {
        s2cp_event_director_t dir;
        s2cp_event_director_init(&dir, 0u, true);
        s2cp_event_id_t openings[8];
        memset(openings, 0, sizeof(openings));

        for (uint32_t run = 0u; run < 8u; ++run) {
            if (run > 0u) {
                s2cp_event_director_reset_level(&dir, 0u, true, false);
                CHECK(dir.total_triggers == 0u, "new run resets total_triggers to 0");
                CHECK(dir.recent_history_count == (uint8_t)run,
                      "new run preserves recent_history across consecutive runs");
            }
            s2cp_event_director_mix_entropy(&dir, 0x90010000ULL + (uint64_t)run * 0x12345ULL);

            bool got_first = false;
            for (uint32_t sec = 0u; sec < 150u && !got_first; ++sec) {
                s2cp_game_snapshot_t snap = make_neutral_snap(20000u + run * 500u + sec);
                snap.player_count = 2u;
                snap.kill_count_total = sec / 2u;
                snap.kills_in_last_10s = (sec >= 5u) ? 5u : 0u;
                snap.terror_level = (sec >= 30u) ? 1u : 0u;
                snap.any_player_overheating = (sec >= 6u);
                snap.overheat_target_entity_id = 42u;
                snap.coop_min_ally_distance_m = 4.0f;
                snap.living_player_count = 2u;
                snap.living_player_entity_ids[0] = 42u;
                snap.living_player_entity_ids[1] = 84u;

                s2cp_triggered_event_t evt;
                if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) {
                    openings[run] = evt.event_id;
                    got_first = true;
                }
            }
            CHECK(got_first, "consecutive new run fired opening event");
            for (uint32_t prev = 0u; prev < run; ++prev) {
                CHECK(openings[run] != openings[prev],
                      "consecutive new runs do not repeat opening events across 8 runs");
            }
        }
    }

    /* 4. Seed & host-entropy diversity + bit-identical determinism for matching (seed, salt) */
    {
        /* Determinism check: identical (seed, salt) => bit-identical output */
        s2cp_event_director_t da, db;
        s2cp_event_director_init(&da, 0u, true);
        s2cp_event_director_init(&db, 0u, true);
        s2cp_event_director_mix_entropy(&da, 0xCAFEBABE12345678ULL);
        s2cp_event_director_mix_entropy(&db, 0xCAFEBABE12345678ULL);
        CHECK(da.rng_state == db.rng_state, "mix_entropy is deterministic for identical (seed, salt)");

        s2cp_game_snapshot_t snap = make_neutral_snap(30000u);
        snap.player_count = 1u;
        snap.kill_count_total = 18u;
        snap.terror_level = 1u;
        s2cp_triggered_event_t ea, eb;
        CHECK(s2cp_event_director_step(&da, 65.0f, &snap, &ea) &&
              s2cp_event_director_step(&db, 65.0f, &snap, &eb),
              "matching (seed, salt) directors both trigger");
        CHECK(ea.event_id == eb.event_id &&
              ea.sub_seed == eb.sub_seed &&
              ea.sub_roll_u32 == eb.sub_roll_u32 &&
              ea.param == eb.param,
              "matching (seed, salt) produces bit-identical triggered event");

        /* Diversity across 24 distinct run seeds (equal-priority prio-5 pool at t=65s) */
        bool seen_by_seed[S2CP_EVENT_CAPACITY];
        bool seen_by_salt[S2CP_EVENT_CAPACITY];
        memset(seen_by_seed, 0, sizeof(seen_by_seed));
        memset(seen_by_salt, 0, sizeof(seen_by_salt));

        for (uint32_t i = 0u; i < 24u; ++i) {
            s2cp_event_director_t ds, dm;
            s2cp_event_director_init(&ds, 100000u + i * 2654435761u, true);
            s2cp_event_director_init(&dm, 0u, true);
            s2cp_event_director_mix_entropy(&dm, 0x10000000ULL + (uint64_t)i * 0x9E3779B9ULL);

            s2cp_triggered_event_t es, em;
            if (s2cp_event_director_step(&ds, 65.0f, &snap, &es)) {
                seen_by_seed[(uint32_t)es.event_id] = true;
            }
            if (s2cp_event_director_step(&dm, 65.0f, &snap, &em)) {
                seen_by_salt[(uint32_t)em.event_id] = true;
            }
        }
        uint32_t distinct_seed = 0u;
        uint32_t distinct_salt = 0u;
        for (uint32_t id = 1u; id <= 30u; ++id) {
            if (seen_by_seed[id]) distinct_seed++;
            if (seen_by_salt[id]) distinct_salt++;
        }
        CHECK(distinct_seed >= 8u, "24 distinct run seeds produce >= 8 distinct opening events");
        CHECK(distinct_salt >= 8u, "24 distinct mix_entropy salts on seed=0 produce >= 8 distinct opening events");
    }

    s2cp_event_registry_reset_builtin();
}

static void test_floor_entry_delay(void) {
    s2cp_event_director_t dir;
    s2cp_triggered_event_t evt;

    /* Default init keeps entry_delay_sec == 0.0f so existing tests stay unbroken */
    s2cp_event_director_init(&dir, 0xE47001u, true);
    CHECK(fabsf(dir.entry_delay_sec) < 1e-6f, "init defaults entry_delay_sec to 0.0f");

    /* Set 25.0f entry delay: (a) zero events fire during 0..24.9s despite hot conditions */
    s2cp_event_director_set_entry_delay(&dir, 25.0f);
    CHECK(fabsf(dir.entry_delay_sec - 25.0f) < 1e-5f, "set_entry_delay stores 25.0f");

    s2cp_game_snapshot_t hot_snap = make_neutral_snap(50000u);
    hot_snap.player_count = 2u;
    hot_snap.terror_level = 5u;
    hot_snap.kills_in_last_10s = 10u;
    hot_snap.any_player_overheating = true;
    hot_snap.overheat_target_entity_id = 42u;
    hot_snap.min_player_health_pct = 0.10f;
    hot_snap.coop_min_ally_distance_m = 3.0f;

    CHECK(!s2cp_event_director_step(&dir, 10.0f, &hot_snap, &evt),
          "entry_delay=25.0s blocks hot triggers at t=10.0s");
    CHECK(!s2cp_event_director_step(&dir, 14.9f, &hot_snap, &evt),
          "entry_delay=25.0s blocks hot triggers at t=24.9s");

    /* (b) Eligible event triggers once level_time_sec >= 25.0f */
    CHECK(s2cp_event_director_step(&dir, 0.2f, &hot_snap, &evt) && evt.event_id != EVT_NONE,
          "entry_delay=25.0s allows eligible event at t=25.1s");

    /* (c) reset_level preserves entry_delay_sec=25.0f and re-arms delay on next floor */
    s2cp_event_director_reset_level(&dir, 0xE47002u, true, true);
    CHECK(fabsf(dir.entry_delay_sec - 25.0f) < 1e-5f && fabsf(dir.level_time_sec) < 1e-6f,
          "reset_level preserves 25.0s entry_delay_sec and resets level_time_sec");
    CHECK(!s2cp_event_director_step(&dir, 24.5f, &hot_snap, &evt),
          "next floor blocks events until 25.0s after reset_level");
    CHECK(s2cp_event_director_step(&dir, 0.6f, &hot_snap, &evt) && evt.event_id != EVT_NONE,
          "next floor fires event once 25.0s elapsed");

    /* (d) Chaos Protocol scales 25.0s -> 15.0s while keeping 0.0s -> 0.0s */
    s2cp_event_director_init(&dir, 0xE47003u, true);
    s2cp_event_director_set_entry_delay(&dir, 25.0f);
    s2cp_game_snapshot_t chaos_snap = hot_snap;
    chaos_snap.chaos_protocol_active = true;
    CHECK(!s2cp_event_director_step(&dir, 14.9f, &chaos_snap, &evt),
          "Chaos Protocol scales 25.0s entry delay to 15.0s (blocks at 14.9s)");
    CHECK(s2cp_event_director_step(&dir, 0.2f, &chaos_snap, &evt) && evt.event_id != EVT_NONE,
          "Chaos Protocol fires once scaled 15.0s entry delay elapses");

    s2cp_event_director_init(&dir, 0xE47004u, true);
    s2cp_event_director_set_entry_delay(&dir, 0.0f);
    CHECK(s2cp_event_director_step(&dir, 0.1f, &chaos_snap, &evt) && evt.event_id != EVT_NONE,
          "entry_delay=0.0s stays 0.0s even under Chaos Protocol");

    /* Clamping [0.0f, 120.0f] */
    s2cp_event_director_set_entry_delay(&dir, -5.0f);
    CHECK(fabsf(dir.entry_delay_sec - 0.0f) < 1e-6f, "set_entry_delay clamps <0 to 0.0f");
    s2cp_event_director_set_entry_delay(&dir, 999.0f);
    CHECK(fabsf(dir.entry_delay_sec - 120.0f) < 1e-5f, "set_entry_delay clamps >120 to 120.0f");
}

int main(void) {
    test_splitmix64_reference_vectors();
    test_event_metadata_table();
    test_all_twelve_events_trigger_and_cooldowns();
    test_solo_vs_coop_event_coverage();
    test_chaos_protocol_and_wire_roundtrip();
    test_coop_proximity_chaos_scaling();
    test_antispam_rotation_long_run();
    test_sparse_zero_kill_solo_stress();
    test_apply_remote_validation_and_state();
    test_floor_cleared_and_suspend_triggers();
    test_json_registry_30_events_and_fallback();
    test_disable_event_director_and_quiet_sector();
    test_custom_intervals_and_chaos_scale();
    test_antirepeat_window_floors_and_seed_diversity();
    test_floor_entry_delay();

    if (g_failures == 0) {
        printf("[PASS] test_event_director: all assertions passed.\n");
        return 0;
    }
    fprintf(stderr, "[FAIL] test_event_director: %d assertion(s) failed.\n", g_failures);
    return 1;
}
