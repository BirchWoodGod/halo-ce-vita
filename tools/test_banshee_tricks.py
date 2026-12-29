"""The Banshee's tricks on a Halo 2 and a Halo 3 level, and a quick press of
the jump button reaching them at any frame rate (#4445).

Both originals start a trick the same way: the jump button (A, the
keyboard's jump key) read as held on a tick, the boost not, and the stick
pushed far, past 0.75 along it or 0.7 across. Back (144..216 degrees) is the
loop; any other way is a roll to that side, none within 5 degrees of
straight ahead. There is no double tap. Then no new trick until the wait is
over (Halo 2 1.5 s, Halo 3 the tag's maximum trick frequency, 2.2 s on the
Banshee).

- Halo 2: Kirk's halo2-decompiled, vehicles.cpp vehicle_get_requested_trick
  (retail 0xf4360), vehicle_update_controls (0xef4f0: the 0.4 throttle floor
  only for a throttle of 0 up to 0.4; a trick asks for the boost and flies on
  full forward, or full left or right with the slide at its fastest),
  vehicle_update_flight_physics (0xf4800: the 1.5 s wait, the roll's
  sideways speed 7.5 x the slide, eased out, times the boost);
  unit_object_type.cpp (a trick holds the unit's boost).
- Halo 3: Aaron Summers (summers-aaron), Halo 3 decomp, commit f0728e3:
  objectslibxbox/vehicle_type_alien_fighter.cpp compute_new_trick_type,
  update_control, update_physics; vehicle_utilities.cpp
  vehicle_update_control_classic (vehicle flag 3 from control bit 1, jump).

The frame-to-tick latch (source/game/player_queues_new.c) and the taps the
pad and keyboard keep between readings (port/common/input/host/xinput_sdl.c,
port/linux/src/sdl_platform.c) are played here at frame rates from 10 to 500
with taps from 8 ms, the trick rules on what each tick gets. The source is
read for the rules the model plays."""
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port/linux/game/halo2"
PHYSICS = (HALO2 / "h2_vehicle_physics.c").read_text(encoding="latin-1")
BOOST = (HALO2 / "h2_vehicle_boost.c").read_text(encoding="latin-1")
QUEUES = (ROOT / "source/game/player_queues_new.c").read_text(encoding="latin-1")
PAD = (ROOT / "port/common/input/host/xinput_sdl.c").read_text(encoding="latin-1")
SDL = (ROOT / "port/linux/src/sdl_platform.c").read_text(encoding="latin-1")

TICK = 1.0 / 30.0
JUMP = 1 << 1
NONE, LEFT, RIGHT, LOOP = 0, 1, 2, 3
FRAME_RATES = (10, 20, 30, 45, 60, 75, 120, 144, 165, 240, 360, 500)


def body(text, start, end):
    at = text.index(start)
    return text[at:text.index(end, at)]


# ---------- the rules, read from the source


def test_the_latch_is_the_one_played():
    queue = body(QUEUES, "void update_client_queue(", "void update_client_queue_push(")
    for line in ("update_client_pending_down_flags[local_player_index] |= action->control_flags;",
                 "update_client_pending_up_flags[local_player_index] |= ~action->control_flags;",
                 "(tick_flags & ~update_client_pending_up_flags[local_player_index]) |",
                 "(~tick_flags & update_client_pending_down_flags[local_player_index]);"):
        assert line in queue, line
    push = body(QUEUES, "void update_client_queue_push(", "static short update_client_local_player_index(")
    assert "if (update_client_pending_game_time != game_time_get() ||" in push
    assert "saved_action_collection.actions[local_player_index].control_flags;" in push


def test_taps_between_readings_are_kept():
    # (the pad: a button pressed and let go of since the last reading reads down once)
    assert "return SDL_GetGamepadButton(gamepad, button) || (taps && (taps->buttons & (1u << button)) != 0);" in PAD
    # (the keyboard: a key down at any event since the last poll reads down at that poll)
    assert "keys_pressed[event.key.scancode] = 1;" in SDL
    assert "state->keys[scancode] |= keys_pressed[scancode];" in SDL


def test_halo2_asks_as_halo2():
    asked = body(PHYSICS, "static unsigned char h2vp_trick_asked(", "\n}\n")
    for text in ("!brake_control || TEST_FLAG(vehicle->unit.control_flags, _unit_control_crouch_modifier_bit)",
                 "fabs(throttle) <= 0.75f && fabs(steering) <= 0.7f",
                 "direction >= 2.5132742f && direction <= 3.7699113f",
                 "direction < 0.08726646f || direction > 6.195919f",
                 "direction <= 2.5132742f ? H2VP_TRICK_LEFT : H2VP_TRICK_RIGHT"):
        assert text in asked, text
    assert "#define H2VP_TRICK_WAIT 1.5f" in PHYSICS
    assert "brake_control = TEST_FLAG(vehicle->unit.control_flags, _unit_control_jump_bit) != 0;" in PHYSICS


def test_halo3_asks_as_halo3():
    asked = body(PHYSICS, "static unsigned char h3vp_trick_asked(", "\n}\n")
    for text in ("!brake_flag || boost_held || !(fabs(throttle) > 0.75f || fabs(steering) > 0.7f)",
                 "angle >= 2.5132742f && angle <= 3.7699113f",
                 "angle >= 0.08726646f && angle <= 6.195919f",
                 "angle <= 2.5132742f ? H2VP_TRICK_LEFT : H2VP_TRICK_RIGHT"):
        assert text in asked, text
    # (the cruising throttle floor, only a throttle of 0 or more)
    assert "if (!(vehicle->unit.throttle.i < 0.0f) && !(vehicle->unit.throttle.i > f[H3VP_CRUISING_THROTTLE]))" in PHYSICS


def test_halo2s_floor_leaves_the_stick_pulled_back():
    floor = body(PHYSICS, "if (d->type == H2VP_VEHICLE_TYPE_FIGHTER && !h3_fighter && vehicle->unit.throttle.i >= 0.0f &&",
                 "throttle = vehicle->unit.throttle.i;")
    assert "vehicle->unit.throttle.i < H2VP_FIGHTER_THROTTLE)" in floor
    assert "#define H2VP_FIGHTER_THROTTLE 0.4f" in PHYSICS
    # (and the old floor, every throttle under 0.4 raised, is gone)
    assert "!h3_fighter && vehicle->unit.throttle.i < H2VP_FIGHTER_THROTTLE)" not in PHYSICS


def test_halo2s_trick_flies_on_its_own_input_and_boosts():
    floor = body(PHYSICS, "if (d->type == H2VP_VEHICLE_TYPE_FIGHTER && !h3_fighter && vehicle->unit.throttle.i >= 0.0f &&",
                 "throttle = vehicle->unit.throttle.i;")
    override = floor[floor.index("h2vp_trick_running(s) && h2_vehicle_boost_capable(vehicle_index)"):]
    for text in ("set_real_vector3d(&vehicle->unit.throttle, 1.0f, 0.0f, 0.0f);",
                 "set_real_vector3d(&vehicle->unit.throttle, 0.0f, 1.0f, 0.0f);",
                 "s->turn = (real)fabs(d->slide[0]);",
                 "set_real_vector3d(&vehicle->unit.throttle, 0.0f, -1.0f, 0.0f);",
                 "s->turn = -(real)fabs(d->slide[1]);"):
        assert text in override, text
    running = body(PHYSICS, "static boolean h2vp_trick_running(", "\n}\n")
    assert "s->trick_ticks * H2VP_DT < duration" in running
    assert "h2_vehicle_physics_trick_running(unit_index)) && unit->object.body_vitality > 0.0f" in BOOST
    # (the roll's sideways lunge: 7.5 x the slide, eased out, times the boost)
    assert "#define H2VP_TRICK_STRAFE 7.5f" in PHYSICS
    assert "real flip_scale = rolling ? (1.0f - fraction) * H2VP_TRICK_STRAFE * boost_power : 1.0f;" in PHYSICS


# ---------- the model


def h2_trick(throttle, steering, jump, boost=False):
    """vehicle_update_controls' floor, then vehicle_get_requested_trick"""
    if 0.0 <= throttle < 0.4:
        throttle = 0.4
    return asked(throttle, steering, jump and not boost)


def h3_trick(throttle, steering, jump, boost=False):
    """update_control's cruising floor (0.75 on the Banshee), then compute_new_trick_type"""
    if not throttle < 0.0 and not throttle > 0.75:
        throttle = 0.75
    if not jump or boost or not (abs(throttle) > 0.75 or abs(steering) > 0.7):
        return NONE
    return angle_trick(throttle, steering)


def asked(throttle, steering, jump):
    if not jump or (abs(throttle) <= 0.75 and abs(steering) <= 0.7):
        return NONE
    return angle_trick(throttle, steering)


def angle_trick(throttle, steering):
    direction = math.fmod(math.atan2(steering, throttle) + 4 * math.pi, 2 * math.pi)
    if 2.5132742 <= direction <= 3.7699113:
        return LOOP
    if direction < 0.08726646 or direction > 6.195919:
        return NONE
    return LEFT if direction <= 2.5132742 else RIGHT


def ticks_seen(fps, presses, until, phase=0.0):
    """the jump bit each tick gets, the frames at fps (first at phase) and the
    button down over each (start, end) in presses, as the game builds them:
    each frame pushes (a new tick seen: its flags kept, the pending ones
    cleared), reads the pad (down now, or tapped since the last reading) and
    queues its action; the ticks due then take the saved action"""
    frame = 1.0 / fps
    tick_flags = down = up = saved = 0
    pending_tick = None
    ticks_run = 0
    seen = []
    last_read = -1.0
    t = phase
    while t < until:
        # (update_client_queue_push)
        if pending_tick != ticks_run:
            pending_tick = ticks_run
            tick_flags = saved
            down = up = 0
        # (the reading: down now, or a tap pressed since the last one)
        held = any(start <= t < end for start, end in presses)
        tapped = any(last_read < start <= t for start, end in presses)
        last_read = t
        flags = JUMP if held or tapped else 0
        # (update_client_queue)
        down |= flags
        up |= ~flags
        saved = (tick_flags & ~up) | (~tick_flags & down)
        # (the ticks due by now take it)
        while (ticks_run + 1) * TICK <= t + frame:
            seen.append(bool(saved & JUMP))
            ticks_run += 1
        t += frame
    return seen


def rising_edges(seen):
    return sum(1 for i, now in enumerate(seen) if now and (i == 0 or not seen[i - 1]))


def test_a_quick_tap_reaches_a_tick_at_every_frame_rate():
    for fps in FRAME_RATES:
        for length in (0.008, 0.016, 0.030, 0.050, 0.080, 0.120):
            for phase in (0.0, 0.0031, 0.0117, 0.0209):
                start = 0.5 + phase * 3
                seen = ticks_seen(fps, [(start, start + length)], 1.5, phase)
                assert rising_edges(seen) == 1, (fps, length, phase, seen)


def test_a_double_tap_is_two_presses_at_every_frame_rate():
    # (two quick presses 120 to 250 ms apart: each reaches its own tick, as the Xbox read the pad once a tick)
    for fps in FRAME_RATES:
        for gap in (0.120, 0.180, 0.250):
            for phase in (0.0, 0.0071, 0.0193):
                first = 0.5 + phase
                presses = [(first, first + 0.040), (first + gap, first + gap + 0.040)]
                seen = ticks_seen(fps, presses, 1.5, phase)
                assert rising_edges(seen) == 2, (fps, gap, phase, seen)


def test_a_tap_with_the_stick_held_starts_a_trick_at_every_frame_rate():
    # (the stick held left from before the tap to after it: the tick that sees the press starts the roll)
    for fps in FRAME_RATES:
        for length in (0.008, 0.030, 0.080):
            seen = ticks_seen(fps, [(0.5, 0.5 + length)], 1.2, 0.0037)
            assert any(h2_trick(0.0, 1.0, jump) == LEFT for jump in seen), (fps, length)
            assert any(h3_trick(0.0, 1.0, jump) == LEFT for jump in seen), (fps, length)


def test_the_tricks_each_way_on_the_pad_and_the_keyboard():
    # (throttle forward, steering left: the pad's full stick, the keyboard's keys - diagonals on the unit circle)
    d = 0.70710678
    cases = {
        (0.0, 1.0): LEFT, (0.0, -1.0): RIGHT, (-1.0, 0.0): LOOP,
        (d, d): LEFT, (d, -d): RIGHT, (-d, d): LEFT, (-d, -d): RIGHT,
        (1.0, 0.0): NONE,
    }
    for (throttle, steering), want in cases.items():
        assert h2_trick(throttle, steering, True) == want, ("halo2", throttle, steering)
        assert h3_trick(throttle, steering, True) == want, ("halo3", throttle, steering)
        assert h2_trick(throttle, steering, False) == NONE
        assert h3_trick(throttle, steering, False) == NONE
        assert h2_trick(throttle, steering, True, boost=True) == NONE
        assert h3_trick(throttle, steering, True, boost=True) == NONE


def test_the_old_halo2_floor_lost_the_loop():
    # (every throttle under 0.4 raised to 0.4: the stick back read as ahead, no loop)
    def old(throttle, steering, jump):
        return asked(max(throttle, 0.4), steering, jump)
    assert old(-1.0, 0.0, True) == NONE
    assert h2_trick(-1.0, 0.0, True) == LOOP
