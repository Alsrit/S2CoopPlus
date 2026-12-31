#include "event_director.h"
#include "protocol.h"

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
    CHECK(s2cp_event_get_info((s2cp_event_id_t)99) == NULL, "out-of-range event returns NULL");
}

static void test_all_twelve_events_trigger_and_cooldowns(void) {
    s2cp_event_director_t dir;
    s2cp_triggered_event_t evt;
    s2cp_game_snapshot_t snap;

    /* 1. EVT_CHAMBER_OVERPRESSURE (kills_in_last_10s >= 5, CD 42s) */
    s2cp_event_director_init(&dir, 1001u, true);
    snap = make_neutral_snap(100u);
    snap.kills_in_last_10s = 4u;
    CHECK(!(s2cp_event_director_step(&dir, 0.5f, &snap, &evt) &&
            evt.event_id == EVT_CHAMBER_OVERPRESSURE),
          "EVT_CHAMBER_OVERPRESSURE does not trigger below 5 kills");
    /* Wait past 14s global CD while EVT_MAGAZINE_LOCK is on 48s CD; now 5 kills triggers Overpressure */
    snap.kills_in_last_10s = 5u;
    CHECK(s2cp_event_director_step(&dir, 15.0f, &snap, &evt) &&
          evt.event_id == EVT_CHAMBER_OVERPRESSURE,
          "EVT_CHAMBER_OVERPRESSURE triggers at 5 kills");
    /* Clear last_event_id via Thermal Rupture, then verify 42s per-event CD */
    snap.kills_in_last_10s = 0u;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 15.0f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "intervening EVT_THERMAL_RUPTURE after 14s global CD");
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

    /* Strict anti-repeat: EVT_THERMAL_RUPTURE at t=0.1s, then step 29.0s (t=29.1s < 30s timed events,
       > 28s per-event CD and > 14s global CD) with ONLY overheat eligible -> holds off */
    s2cp_event_director_init(&dir, 1001u, true);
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
    for (int step = 0; step < 120; ++step) {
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
    for (int step = 0; step < 180; ++step) {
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
    for (int step = 0; step < 160; ++step) {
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
    snap = make_neutral_snap(400u);
    snap.primary_target_entity_id = 42u;
    snap.overheat_target_entity_id = 777u;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt),
          "EVT_THERMAL_RUPTURE triggers on overheat");
    CHECK(evt.event_id == EVT_THERMAL_RUPTURE, "event_id == EVT_THERMAL_RUPTURE");
    CHECK(evt.target_entity_id == 777u,
          "EVT_THERMAL_RUPTURE attributes overheat_target_entity_id to overheating player");
    /* Fire an intervening event after 14s global CD so last_event_id clears */
    snap.any_player_overheating = false;
    snap.kills_in_last_10s = 5u;
    CHECK(s2cp_event_director_step(&dir, 15.0f, &snap, &evt) &&
          evt.event_id == EVT_CHAMBER_OVERPRESSURE,
          "intervening event fires after 14s global CD");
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
    for (int step = 0; step < 140; ++step) {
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
    for (int step = 0; step < 30; ++step) {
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
    for (int step = 0; step < 120; ++step) {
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
    for (int step = 0; step < 180; ++step) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt) &&
            evt.event_id == EVT_SHOCK_ASSAULT) {
            shock_seen = true;
            break;
        }
    }
    CHECK(shock_seen, "EVT_SHOCK_ASSAULT triggers deterministically in 35..60s window");

    /* Global anti-overlap cooldown: >= 14.0s normal, >= 10.0s under Chaos Protocol 2.0x */
    s2cp_event_director_init(&dir, 1099u, true);
    snap = make_neutral_snap(850u);
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "global CD normal: initial trigger");
    snap.any_player_overheating = false;
    snap.min_player_health_pct = 0.10f;
    CHECK(!s2cp_event_director_step(&dir, 13.5f, &snap, &evt),
          "global CD normal: blocks second event at 13.5s (<14.0s)");
    CHECK(s2cp_event_director_step(&dir, 0.6f, &snap, &evt) &&
          evt.event_id == EVT_CHASSIS_BREACH,
          "global CD normal: allows different event after 14.1s");

    s2cp_event_director_init(&dir, 1098u, true);
    snap = make_neutral_snap(860u);
    snap.chaos_protocol_active = true;
    snap.event_cadence_scale = 2.0f;
    snap.any_player_overheating = true;
    CHECK(s2cp_event_director_step(&dir, 0.1f, &snap, &evt) &&
          evt.event_id == EVT_THERMAL_RUPTURE,
          "global CD Chaos 2.0x: initial trigger");
    snap.any_player_overheating = false;
    snap.min_player_health_pct = 0.10f;
    CHECK(!s2cp_event_director_step(&dir, 9.5f, &snap, &evt),
          "global CD Chaos 2.0x: blocks second event at 9.5s (<10.0s)");
    CHECK(s2cp_event_director_step(&dir, 0.6f, &snap, &evt) &&
          evt.event_id == EVT_CHASSIS_BREACH,
          "global CD Chaos 2.0x: allows different event after 10.1s");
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
    for (int i = 0; i < 20; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) seen_solo[evt.event_id] = true;
    }

    s2cp_event_director_init(&dir, 2003u, true);
    snap = make_neutral_snap(1020u);
    snap.player_count = 1u;
    snap.terror_level = 1u;
    for (int i = 0; i < 120; ++i) {
        if (s2cp_event_director_step(&dir, 1.0f, &snap, &evt)) seen_solo[evt.event_id] = true;
    }

    s2cp_event_director_init(&dir, 2004u, true);
    snap = make_neutral_snap(1030u);
    snap.player_count = 1u;
    for (int i = 0; i < 180; ++i) {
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
    for (int i = 0; i < 180; ++i) {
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

    /* Chaos Protocol 2.0x halves 40s Hunter Squad timer -> triggers at >= 20s */
    s2cp_game_snapshot_t snap = make_neutral_snap(900u);
    snap.terror_level = 1u;
    snap.chaos_protocol_active = true;
    snap.event_cadence_scale = 2.0f;

    s2cp_triggered_event_t host_evt;
    CHECK(!(s2cp_event_director_step(&host, 19.0f, &snap, &host_evt) &&
            host_evt.event_id == EVT_HUNTER_SQUAD),
          "Chaos Protocol Hunter Squad does not fire at 19s (<20s)");
    bool chaos_hunter_ok = false;
    for (int i = 0; i < 60; ++i) {
        if (s2cp_event_director_step(&host, 1.0f, &snap, &host_evt) &&
            host_evt.event_id == EVT_HUNTER_SQUAD) {
            chaos_hunter_ok = true;
            break;
        }
    }
    CHECK(chaos_hunter_ok, "Chaos Protocol triggers EVT_HUNTER_SQUAD");
    CHECK(host_evt.intensity_bps == 20000u, "Chaos intensity_bps == 20000 (2.0x)");

    /* Chaos Protocol 2.0x halves 28s Thermal Rupture cooldown -> 14s real time */
    s2cp_event_director_t chaos_cd_dir;
    s2cp_event_director_init(&chaos_cd_dir, 0xCAFE888u, true);
    s2cp_game_snapshot_t cd_snap = make_neutral_snap(910u);
    cd_snap.chaos_protocol_active = true;
    cd_snap.event_cadence_scale = 2.0f;
    cd_snap.any_player_overheating = true;
    cd_snap.overheat_target_entity_id = 55u;
    CHECK(s2cp_event_director_step(&chaos_cd_dir, 0.1f, &cd_snap, &host_evt) &&
          host_evt.event_id == EVT_THERMAL_RUPTURE,
          "Chaos thermal initial trigger");
    cd_snap.any_player_overheating = false;
    cd_snap.min_player_health_pct = 0.10f; /* EVT_CHASSIS_BREACH prio 7 clears last_event_id cleanly */
    CHECK(s2cp_event_director_step(&chaos_cd_dir, 10.1f, &cd_snap, &host_evt) &&
          host_evt.event_id == EVT_CHASSIS_BREACH,
          "Chaos intervening EVT_CHASSIS_BREACH after 10.0s global CD");
    cd_snap.min_player_health_pct = 1.0f;
    cd_snap.any_player_overheating = true;
    CHECK(!(s2cp_event_director_step(&chaos_cd_dir, 3.5f, &cd_snap, &host_evt) &&
            host_evt.event_id == EVT_THERMAL_RUPTURE),
          "Chaos halved 28s cooldown blocks Thermal Rupture at 13.6s (<14s)");
    bool chaos_thermal_retriggered = false;
    for (int step = 0; step < 30; ++step) {
        if (s2cp_event_director_step(&chaos_cd_dir, 1.0f, &cd_snap, &host_evt) &&
            host_evt.event_id == EVT_THERMAL_RUPTURE) {
            chaos_thermal_retriggered = true;
            break;
        }
    }
    CHECK(chaos_thermal_retriggered,
          "Chaos halved 28s cooldown allows Thermal Rupture after >=14s + 10s global CD");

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
    for (int step = 0; step < 120; ++step) {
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
    for (int step = 0; step < 180; ++step) {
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
        { "solo-normal", 1u, false, 1.0f, 14.0f },
        { "solo-chaos",  1u, true,  2.0f, 10.0f },
        { "coop-normal", 2u, false, 1.0f, 14.0f },
        { "coop-chaos",  2u, true,  2.0f, 10.0f }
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

            for (uint32_t step = 0u; step < 3600u && total_fired < 24u; ++step) {
                sim_t += dt;
                s2cp_game_snapshot_t snap = make_neutral_snap(2000u + step);
                snap.player_count = reg->player_count;
                snap.chaos_protocol_active = reg->chaos;
                snap.event_cadence_scale = reg->scale;
                snap.kill_count_total = step / 4u;
                snap.terror_level = step / 180u;
                /* Periodic combat bursts (3..6 kills in last 10s) */
                snap.kills_in_last_10s = ((step % 40u) < 12u) ? 5u : (((step % 28u) < 10u) ? 3u : 1u);
                /* Periodic weapon overheat pulses */
                snap.any_player_overheating = ((step % 70u) >= 10u && (step % 70u) <= 13u);
                snap.overheat_target_entity_id = snap.any_player_overheating ? 77u : 0u;
                /* Periodic low-HP crisis */
                snap.min_player_health_pct = ((step % 220u) >= 150u && (step % 220u) <= 156u) ? 0.20f : 0.85f;
                /* Periodic boss kill */
                snap.boss_just_killed = (step == 600u || step == 1400u);
                /* Periodic co-op close proximity */
                snap.coop_min_ally_distance_m = (reg->player_count >= 2u && (step % 90u) < 16u) ? 5.0f : 22.0f;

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
        { "sparse-solo-normal", false, 1.0f, 14.0f },
        { "sparse-solo-chaos",  true,  2.0f, 10.0f }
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

            for (uint32_t step = 0u; step < 12000u && total_fired < 24u; ++step) {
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
    CHECK(client.global_cooldown_remaining >= 14.0f - 1e-4f,
          "apply_remote sets global_cooldown_remaining >= 14.0f for normal intensity");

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
    CHECK(client.global_cooldown_remaining >= 10.0f - 1e-4f,
          "apply_remote sets global_cooldown_remaining >= 10.0f under 2.0x intensity");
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

    if (g_failures == 0) {
        printf("[PASS] test_event_director: all assertions passed.\n");
        return 0;
    }
    fprintf(stderr, "[FAIL] test_event_director: %d assertion(s) failed.\n", g_failures);
    return 1;
}
