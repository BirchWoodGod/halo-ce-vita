"""Bots and a Halo 3 turret they find no way up to (#3842).

On Valhalla the machine gun turret sits on its rock. A bot going for it from
the low ground south of it got a search that ended under the rock, and stood
there jumping at the rock's face until its 25 s for a vehicle ran out; the
next bot did the same. port/common/modes/mpbots/game/mpbots.c now gives such a turret up as
soon as the search says there is no way to it (its search finished, not out
of room), and leaves it be 30 s; and a bot that comes no nearer in 4 s, nor
walks 2 units, below the turret gives it up too - on a Halo 3 level only, so Halo 1 games
(Custom Edition gun towers) are as before.

Each bot still found that out by itself, the next bot going the same way, so
the place a bot gave a turret up is now kept 120 s for every bot: a bot near
it (8 units, on the same ground) leaves that turret be, and one that walks
onto it going for the turret gives it up at once. And a bot gives a Halo 3
turret up after 10 s further than 5 units from it, as Halo 3's AI gives up a
seat it goes for (actors.cpp, actor_vehicle_update:
k_vehicle_enter_timeout_seconds).

These read the source."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BOTS = (ROOT / "port/common/modes/mpbots/game/mpbots.c").read_text(encoding="latin-1")


def search_take():
    start = BOTS.index("static void mpbots_search_take(struct mpbots_bot *bot, boolean alive)\n{")
    return BOTS[start:BOTS.index("\n}\n", start)]


def test_a_turret_with_no_way_up_is_given_up():
    body = search_take()
    start = body.index("bot->goal_kind == _mpbots_goal_vehicle && bot->vehicle_turret && !reached")
    rule = body[start:body.index("}", start)]
    for text in ("state->heap_count <= 1", "state->node_count < PATH_NODE_LIST_SIZE", "halo3_mode_active()",
                 "mpbots_turret_give_up(bot, &search->start_point, \"no way up to it\""):
        assert text in rule, text


def test_the_rule_comes_before_the_path_is_followed():
    body = search_take()
    assert body.index("bot->vehicle_turret && !reached") < body.index("bot->path_tick = game_time_get();\n")


def approach():
    start = BOTS.index("static void mpbots_vehicle_approach(struct mpbots_bot *bot, struct mpbots_tick *tick)\n{")
    return BOTS[start:BOTS.index("\n}\n", start)]


def test_a_bot_stuck_below_a_turret_gives_it_up():
    body = approach()
    start = body.index("if (bot->vehicle_turret && halo3_mode_active())")
    rule = body[start:body.index("distance = mpbots_distance2d(target, position);", start)]
    for text in ("away < bot->vehicle_near_distance - 0.5f", "mpbots_distance2d(&bot->vehicle_near_point, position) > 2.0f",
                 "now - bot->vehicle_near_tick > TICKS_PER_SECOND * 4", "target->z - position->z > 1.5f",
                 "mpbots_turret_give_up(bot, position, \"stuck below it\", away, TRUE)"):
        assert text in rule, text
    # (each new vehicle goal starts its own watch)
    assert BOTS.count("bot->vehicle_near_tick = 0;") == 2
    assert BOTS.count("bot->vehicle_far_ticks = 0;") == 2


def give_up():
    start = BOTS.index("static void mpbots_turret_give_up(struct mpbots_bot *bot, real_point3d const *position, char const *why, real away, boolean note)\n{")
    return BOTS[start:BOTS.index("\n}\n", start)]


def test_a_give_up_is_noted_for_every_bot():
    body = give_up()
    for text in ("if (note)\n\t\tmpbots_turret_failure_note(bot->vehicle_index, position)",
                 "mpbots_vehicle_avoid(bot, bot->vehicle_index, TICKS_PER_SECOND * 30)", "mpbots_vehicle_forget(bot)"):
        assert text in body, text
    assert "#define MPBOTS_TURRET_FAILURE_SECONDS 120" in BOTS


def test_halo_3s_enter_timeout():
    body = approach()
    start = body.index("if (bot->vehicle_turret && halo3_mode_active())")
    rule = body[start:body.index("if (now > bot->vehicle_deadline_tick", start)]
    for text in ("mpbots_distance3d(&vehicle->object.position, position) > 5.0f", "bot->vehicle_far_ticks++",
                 "bot->vehicle_far_ticks > TICKS_PER_SECOND * MPBOTS_TURRET_ENTER_SECONDS",
                 "mpbots_turret_failure_near(bot->vehicle_index, position, 1.5f)"):
        assert text in rule, text
    assert "#define MPBOTS_TURRET_ENTER_SECONDS 10" in BOTS


def test_bots_near_a_noted_place_leave_the_turret_be():
    start = BOTS.index("static void mpbots_turret_consider(struct mpbots_bot *bot, struct mpbots_tick *tick)\n{")
    body = BOTS[start:BOTS.index("\n}\n", start)]
    assert "halo3_mode_active() && mpbots_turret_failure_near(vehicle_index, &tick->position, MPBOTS_TURRET_FAILURE_REACH)" in body
    # (the same ground only: a bot up on the rock is not kept from it)
    start = BOTS.index("static boolean mpbots_turret_failure_near(")
    near = BOTS[start:BOTS.index("\n}\n", start)]
    assert "fabs(mpbots_globals.turret_failures[index].point.z - point->z) < 2.0f" in near


def test_the_places_are_cleared_each_game():
    assert "csmemset(mpbots_globals.turret_failures, 0, sizeof(mpbots_globals.turret_failures));" in BOTS
