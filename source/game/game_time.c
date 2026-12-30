/*
GAME_TIME.C

symbols in this file:
000A4D00 0020:
	_game_time_initialized (0000)
000A4D20 0030:
	_game_time_initialize (0000)
000A4D50 0050:
	_game_time_initialize_for_new_map (0000)
000A4DA0 0020:
	_game_time_dispose_from_old_map (0000)
000A4DC0 0010:
	_game_time_dispose (0000)
000A4DD0 0040:
	_game_time_end (0000)
000A4E10 0040:
	_game_time_get (0000)
000A4E50 0040:
	_game_time_get_elapsed (0000)
000A4E90 0040:
	_local_time_get (0000)
000A4ED0 0040:
	_local_time_get_elapsed (0000)
000A4F10 0040:
	_game_predicting (0000)
000A4F50 0050:
	_game_in_progress (0000)
000A4FA0 0040:
	_game_time_get_paused (0000)
000A4FE0 0050:
	_game_time_set_paused (0000)
000A5030 0040:
	_game_time_get_speed (0000)
000A5070 0050:
	_game_time_set_speed (0000)
000A50C0 0010:
	_game_time_statistics_new (0000)
000A50D0 01e0:
	_game_time_statistics_frame (0000)
000A52B0 00e0:
	_game_time_start (0000)
000A5390 0360:
	_game_time_update (0000)
0025C480 0012:
	??_C@_0BC@ENHAGKAA@game?5time?5globals?$AA@ (0000)
0025C494 0035:
	??_C@_0DF@KKMNPDPK@game_time_globals?5?$CG?$CG?5?$CBgame_time_@ (0000)
0025C4CC 0020:
	??_C@_0CA@INLHHDGN@c?3?2halo?2SOURCE?2game?2game_time?4c?$AA@ (0000)
0025C4EC 0012:
	??_C@_0BC@NOJBGBLH@game_time_globals?$AA@ (0000)
0025C500 0034:
	??_C@_0DE@PPGKJIJK@game_time_globals?5?$CG?$CG?5game_time_g@ (0000)
0025C534 001b:
	??_C@_0BL@DECMFGMD@?$CBgame_time_globals?9?$DOactive?$AA@ (0000)
0025C550 0021:
	??_C@_0CB@OIFBECDL@ticks_elapsed?5?$DM?$DN?5maximum_actions@ (0000)
0025C578 004c:
	??_C@_0EM@FOLKNDLG@game_time_globals?9?$DOleftover_dt?$DO?$DN@ (0000)
0025C5C8 004c:
	??_C@_0EM@FBBKPKLD@update?5server?5is?5too?5far?5ahead?5o@ (0000)
0043EE04 002c:
	_bss_0043ee04 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries_windows.h"
#include "cseries/errors.h"
#include "real_math.h"
#include "game.h"
#include "player_queues_new.h"
#include "networking/network_client_manager.h"
#include "networking/network_game_globals.h"
#include "networking/network_server_manager.h"
#include "saved games/game_state.h"
#include "interface/ui_widget.h" /* port: main_menu_is_active, for debug.freeze_at_tick */
#include "halo_perf_log.h" /* port: console.perf_log */
#include "mcc_game_speed.h" /* port: port/common/mcc/game/mcc_game_speed.c */
#include "ragdolls.h" /* port: display.ragdolls (port/common/modes/ragdolls/game/ragdolls.c) */
#include "scenario/scenario.h" /* port: global_structure_bsp_try_and_get */
/* port/linux/game/network_distributed.c's */
void network_distributed_tick(void);
/* port/linux/game/determinism_check.c's */
void determinism_check_tick_end(void);

/* ---------- constants */

enum
{
	SOME_LARGE_NUMBER_OF_TICKS = 1000, // 0x03E8
	/* port: the most ticks a client's frame runs once it has fallen behind
	(game_time_client_guard_cap); a console may run fewer
	(HALO_CONSOLE_CLIENT_GUARD_TICKS) */
#ifndef HALO_CONSOLE_CLIENT_GUARD_TICKS
	GAME_TIME_CLIENT_GUARD_TICKS = 5,
#else
	GAME_TIME_CLIENT_GUARD_TICKS = HALO_CONSOLE_CLIENT_GUARD_TICKS,
#endif
};

/* ---------- macros */

/* ---------- structures */

struct game_time_globals_struct
{
	boolean initialized;
	boolean active;
	boolean paused;
	/* (these three unused: kept for the game state's layout) */
	short monitor_state;
	short monitor_counter;
	short monitor_latency;
	long local_time;
	short last_local_time_elapsed;
	long server_time;
	real speed;
	real leftover_dt;
};

/* ---------- prototypes */

/* ---------- globals */

static struct game_time_globals_struct *game_time_globals;
/* port: ticks were due and none could run (a client's clock held for the
host, as while Online Games or System Link searches from the main menu): the
frames drawn meanwhile stay on the last tick (game_time_get_tick_fraction) */
static boolean game_time_ticks_waiting = FALSE;

/* port: the client's spiral guard (game_time_client_guard_cap) */
struct game_time_client_guard_state
{
	/* the last frame's ticks due and ticks run */
	long previous_due;
	long previous_run;
	/* on: frames run at most the guard's few, until one is due fewer */
	boolean engaged;
	/* ticks left unrun since the host's clock was last taken */
	long ticks_left;
	/* the few at the game's speed (GAME_TIME_CLIENT_GUARD_TICKS at 1, more
	when faster: 0 until a frame has run) */
	long limit;
	/* this map's line written */
	boolean logged;
};
static struct game_time_client_guard_state game_time_client_guard;

/* port: debug.freeze_at_tick (0: never), read once */
static long game_time_freeze_tick(
	void)
{
	static long freeze_tick = -1;

	if (freeze_tick < 0)
	{
		long config_integer(char const *name);

		freeze_tick = config_integer("debug.freeze_at_tick");
		if (freeze_tick < 0)
			freeze_tick = 0;
	}
	return freeze_tick;
}

/* port: TRUE once a game reaches debug.freeze_at_tick; never in a network
game (a client or host that stops ticking falls out of the game), but for a
determinism replay's, which is hosted with no one else in it
(tools/renderer_gate.py's action views); nor the main menu's scene, whose
lobby has to count down */
static boolean game_time_frozen_at_tick(
	void)
{
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
	extern boolean determinism_check_replaying(void);
#endif
	short connection = game_connection();
	boolean replaying = FALSE;

	/* (as render.c's render_tuning: the consoles without the network
	tests have no determinism check) */
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
	replaying = determinism_check_replaying();
#endif
	HALO2(if (__extension__ ({ boolean halo3_mode_active(void); boolean halo3odst_mode_active(void); halo3_mode_active() || halo3odst_mode_active(); }) && __extension__ ({ boolean h3_film_holds(void); h3_film_holds(); })) return TRUE; /* port: a Halo 3 film the Theater plays holds on its last tick, and at a seek's tick (port/linux/game/halo2/h3_film.c) */) return game_time_freeze_tick() > 0 &&
		game_time_globals->server_time >= game_time_freeze_tick() &&
		connection != _game_connection_network_client &&
		(connection != _game_connection_network_server || replaying) &&
		!main_menu_is_active();
}

/* ---------- public code */

boolean game_time_initialized(
	void)
{
	return (game_time_globals && game_time_globals->initialized);
}

void game_time_initialize(
	void)
{
	game_time_globals = (struct game_time_globals_struct *)game_state_malloc("game time globals", NULL, sizeof(*game_time_globals));
	memset(game_time_globals, 0, sizeof(*game_time_globals));

	return;
}

void game_time_initialize_for_new_map(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 131, game_time_globals && !game_time_globals->initialized);
	memset(game_time_globals, 0, sizeof(*game_time_globals));
	game_time_globals->initialized = TRUE;
	game_time_ticks_waiting = FALSE;
	memset(&game_time_client_guard, 0, sizeof(game_time_client_guard));

	return;
}

void game_time_dispose_from_old_map(
	void)
{
	if (game_time_globals)
	{
		game_time_globals->initialized = FALSE;
		game_time_globals->active = FALSE;
	}

	return;
}

void game_time_dispose(
	void)
{
	return;
}

void game_time_end(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 196, game_time_globals);
	game_time_globals->active = FALSE;

	return;
}

void game_time_set_distributed(
	long time)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 0, game_time_globals && game_time_globals->initialized);

	game_time_globals->local_time = time;
	game_time_globals->server_time = time;
	game_time_globals->leftover_dt = 0.f;
	game_time_client_guard.ticks_left = 0;

	return;
}

long game_time_get(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 463, game_time_globals && game_time_globals->initialized);

#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: the render's clock, while a tick runs beside it, is the one of
	the update whose state it draws (port/linux/include/tick_overlap.h) */
	if (halo_epoch_render_overlapped())
		return halo_tick_overlap_game_time;
#endif
	return game_time_globals->local_time;
}

short game_time_get_elapsed(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 471, game_time_globals && game_time_globals->initialized);

#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: the render's once-a-frame countdowns (flashes, shakes, titles)
	count the ticks of the update whose state it draws, while the next one
	runs beside it and has set its own count to 0 (tick_overlap.h) */
	if (halo_epoch_render_overlapped())
		return halo_tick_overlap_elapsed;
#endif
	return game_time_globals->last_local_time_elapsed;
}

long local_time_get(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 479, game_time_globals && game_time_globals->initialized);

	return game_time_globals->local_time;
}

short local_time_get_elapsed(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 487, game_time_globals && game_time_globals->initialized);

#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: (as game_time_get_elapsed) */
	if (halo_epoch_render_overlapped())
		return halo_tick_overlap_elapsed;
#endif
	return game_time_globals->last_local_time_elapsed;
}

boolean game_predicting(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 495, game_time_globals && game_time_globals->initialized);

	return FALSE;
}

boolean game_in_progress(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 505, game_time_globals);

	if (game_time_globals->initialized)
	{
		if (game_time_globals->active)
		{
			return TRUE;
		}

		/* bug? */
		if (game_time_globals->paused)
		{
			return TRUE;
		}
		else
		{
			return FALSE;
		}
	}

	return FALSE;
}

boolean game_time_get_paused(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 533, game_time_globals);

	return game_time_globals->paused;
}

void game_time_set_paused(
	boolean paused)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 541, game_time_globals);

	if (game_time_globals->initialized)
	{
		game_time_globals->active = !paused;
	}

	game_time_globals->paused = paused;

	return;
}

/* how far the clock has run into the next tick, 0 to 1: the native ports
draw frames between ticks (port/linux/game/render_interpolation.c) */
real game_time_get_tick_fraction(
	void)
{
	real fraction;

#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: (the render's, while a tick runs beside it: the fraction the
	update whose state it draws left, tick_overlap.h) */
	if (halo_epoch_render_overlapped())
		return halo_tick_overlap_fraction;
#endif
	if (!game_time_globals || !game_time_globals->active || game_time_globals->paused)
		return 1.0f;
	/* (no tick to blend toward: the clock running on into one that never
	came drew the last two ticks' poses back and forth, a judder where the
	Xbox's background stood still; #477) */
	if (game_time_ticks_waiting)
		return 1.0f;
	fraction = game_time_globals->leftover_dt * game_time_globals->speed * TICKS_PER_SECOND;
	/* port: MCC clients interpolate using only the host's approved speed. */
	if (network_game_distributed_client())
		fraction = game_time_globals->leftover_dt * mcc_game_speed_client(game_time_globals->speed) * TICKS_PER_SECOND;
	return PIN(fraction, 0.0f, 1.0f);
}

real game_time_get_speed(
	void)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 555, game_time_globals);

	/* port: a client of another's game runs at the host's speed (its own
	set before it joined too: cheats_network_client_enforce) */
	if (network_game_distributed_client())
		return mcc_game_speed_client(1.0f); /* port: legacy clients remain at one */
	return game_time_globals->speed;
}

void game_time_set_speed(
	real speed)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 562, game_time_globals);

	/* port: a speed (a map's script's, game_speed) that is a number, not
	negative and not past a hundred: a NaN or an infinity stopped the game's
	time for good */
	if (!(speed >= 0.0f && speed <= 100.0f))
		return;
	game_time_globals->speed = speed;

	return;
}

/* port: the game's own speed put back; whether it was another
(cheats_network_client_enforce) */
boolean game_time_reset_speed(
	void)
{
	boolean changed;

	if (!game_time_globals)
		return FALSE;
	changed = game_time_globals->speed != 1.0f;
	game_time_globals->speed = 1.0f;

	return changed;
}

/* whether a client's clock waits for the host's first game update, which
brings the host's time (the host ticks only once every machine has
loaded) */
boolean game_time_held(
	void)
{
	struct network_game_client *client;

	if (game_connection() != _game_connection_network_client)
		return FALSE;
	client = global_network_game_client_get();
	return client && !network_game_client_server_has_started_game(client);
}

void game_time_start(
	void)
{
	short connection;

	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 162, game_time_globals && game_time_globals->initialized);
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 163, !game_time_globals->active);

	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 562, game_time_globals);

	game_time_globals->speed = 1.f;
	game_time_globals->leftover_dt = 0;
	game_time_globals->active = TRUE;

	connection = game_connection();

	switch (connection)
	{
	case _game_connection_local:
	case _game_connection_network_server:
	{
		update_server_start();
		break;
	}
	case _game_connection_network_client:
	case _game_connection_film_playback:
	{
		update_client_start();
		break;
	}
	}

	return;
}

#ifdef HALO_CONSOLE_HOST_ALONE_TICKS
/* port: this machine hosts, and no other machine is in its game
(network_server_manager.c) */
static boolean connection_is_server_alone(
	void)
{
	return game_connection() == _game_connection_network_server && network_game_server_port_alone();
}
#endif

/* port: the client's spiral guard. A client of the distributed netcode
ran every tick a frame was due, up to a second's. On a machine that can't
simulate the game's 30 ticks a second (an original Xbox in a game of more
than about 24 players: a tick of 30 ms or more, and the frame drawn on
top), the frame that ran them took longer than the ticks it ran covered,
so the next was due more: a second's ticks a frame, one frame a second,
for the rest of the game, the host's clock taken each time it got a second
ahead. Once a frame was due more than GAME_TIME_CLIENT_GUARD_TICKS, a
frame that is due more still, and more than the last ran, runs only that
many, as do the frames after it until one is due fewer. The rest are left
unrun: the host's units are the host's, and its updates put them where
they are; the host's clock is taken sooner (game_time_client_catch_up_ticks).
A machine that keeps up runs the ticks it did before: one long frame (a
load, a hitch) is followed by shorter ones, and the guard needs two in a
row with the second due more. Two growing stalls in a row on a machine
that does keep up hold one frame to the few, and the next frame turns the
guard off again: the host's clock covers what that frame left, as it did
for the old cap of a second.
Hosts, local games and films never have it. A faster game (an MCC map's
game speed) is due more ticks a frame at the same frame rate, so the few
grow with the speed. Five: a client keeps every tick while a tick costs up
to about 30 ms on the Xbox (five a frame, with the drawing), and a spiral's
frame of a second becomes about a fifth of one. The original Xbox runs two
(HALO_CONSOLE_CLIENT_GUARD_TICKS): there a tick that stays over its 33 ms
(64 ms in a busy second online, #2012) made five a frame a third of a
second; two make it about a seventh, the world jumping ahead on the host's
clock in between rather than playing on at a few frames a second */
static long game_time_client_guard_cap(
	long ticks_due,
	long cap,
	real speed)
{
	struct game_time_client_guard_state *guard = &game_time_client_guard;
	long limit = (long)ceil(GAME_TIME_CLIENT_GUARD_TICKS * MAX(speed, 1.0f));
	guard->limit = limit;

	/* (on after two frames running due more than the few, the second more
	than the first ran; off once a frame is due fewer) */
	if (ticks_due < limit)
		guard->engaged = FALSE;
	else if (guard->previous_due > limit && ticks_due > guard->previous_run && ticks_due > limit)
		guard->engaged = TRUE;
	guard->previous_due = ticks_due;
	if (guard->engaged && ticks_due > limit && cap > limit)
	{
		long left = MIN(ticks_due, cap) - limit;

		cap = limit;
		guard->ticks_left += left;
		HALO_PERF_COUNT(_halo_perf_tick_guard_frames, 1);
		HALO_PERF_COUNT(_halo_perf_tick_guard_ticks_left, left);
		if (!guard->logged)
		{
			guard->logged = TRUE;
			error(_error_log,
				"game time: this machine can't keep up with the game (%ld ticks due in a frame); "
				"running %d a frame until it can, the host's clock for the rest",
				ticks_due, (int)limit);
		}
	}
	guard->previous_run = MIN(ticks_due, cap);

	return cap;
}

/* port: how many ticks the host's clock may be ahead of a client's before
the client takes it (network_client_manager.c): a second, or once the
spiral guard has left ticks unrun, the guard's few */
long game_time_client_catch_up_ticks(
	void)
{
	if (game_time_client_guard.ticks_left <= 0)
		return TICKS_PER_SECOND;
	return game_time_client_guard.limit > 0 ? game_time_client_guard.limit : GAME_TIME_CLIENT_GUARD_TICKS;
}

void game_time_update(
	real time_delta_sec)
{
	match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 205, game_time_globals);
	/* port: MCC speed updates must continue when simulation is stopped. */
	mcc_game_speed_frame();

	/* port: a structure bsp switch that failed, with the old bsp not loaded
	again either, leaves no bsp and the main menu on its way
	(scenario_switch_structure_bsp). No tick or frame of the game runs until
	it loads: the world's sounds, the antennas and the AI's encounters look
	up clusters in the bsp, and crashed */
	if (!global_structure_bsp_try_and_get())
	{
		game_time_globals->last_local_time_elapsed = 0;
		return;
	}

	if (game_time_globals->active)
	{
		long connection;
		long ticks_elapsed;
		real ticks_per_second;

		/* set_speed refuses a NaN or a value past 100; a value already stored
		there would make every leftover a NaN */
		if (!valid_real(game_time_globals->speed) || game_time_globals->speed < 0.f ||
			game_time_globals->speed > 100.f)
			game_time_globals->speed = 1.f;
		if (!valid_real(game_time_globals->leftover_dt) ||
			game_time_globals->leftover_dt < 0.f ||
			game_time_globals->leftover_dt >= 100.f)
			game_time_globals->leftover_dt = 0.f;
		ticks_per_second = game_time_globals->speed*TICKS_PER_SECOND;
		/* port: preserve native client cheat enforcement; use MCC host state separately. */
		if (network_game_distributed_client())
			ticks_per_second = mcc_game_speed_client(game_time_globals->speed)*TICKS_PER_SECOND;

		/* The native builds draw several frames per tick
		(port/linux/game/render_interpolation.c). A frame that runs no tick has
		elapsed no game time: without this, the ticks of the last frame that
		ran some would count again on every frame after it, and whatever
		advances by game_time_get_elapsed() once a frame (chapter titles, HUD
		messages and flashes, screen flashes, camera shake and impulses) would
		run as many times too fast as there are frames per tick. On the Xbox
		every frame ran at least one tick. */
		game_time_globals->last_local_time_elapsed = 0;

		/* a NaN fails every comparison, so the frame cap keeps it */
		if (!valid_real(time_delta_sec) || time_delta_sec < 0.f)
			time_delta_sec = 0.f;

		if (ticks_per_second > 0.f)
		{
			boolean discard_leftover_time;
			real game_time;
			real ticks_elapsed_real;

			connection = game_connection();
			switch (connection)
			{
			case _game_connection_film_playback:
				connection = TICKS_PER_SECOND;
				discard_leftover_time = FALSE;
				goto calculate_elapsed_ticks;
			case _game_connection_network_client:
			case _game_connection_network_server:
				/* (the distributed netcode: every machine ticks on its own
				clock, and the host waits for nobody) */
				connection = TICKS_PER_SECOND;
#ifdef HALO_CONSOLE_HOST_ALONE_TICKS
				/* port: a host with no other machine in its game (its own
				players and bots) runs a few ticks a frame at most, as a local
				game does: a tick that costs more than its 33 ms - a handheld
				with bots in a fight - then slows the game for as long as it
				lasts, where a second's ticks a frame made each frame take
				over a second (and so be due a second's again) */
				if (connection_is_server_alone())
					connection = HALO_CONSOLE_HOST_ALONE_TICKS;
#endif
				break;
			case _game_connection_local:
				connection = 7;
				break;
			default:
				connection = 7;
				break;
			}
			discard_leftover_time = TRUE;
			/* port: a determinism check's game (debug.determinism) runs a tick a frame: what the scripts ask of the main loop (a BSP switch, a skip, a revert) happens between frames, after however many ticks the frame ran - one tick a frame, the same tick in every run (port/linux/game/determinism_check.c) */
			HALO2(if (HALO2_MODE() && __extension__ ({ boolean determinism_check_tick_a_frame(void); determinism_check_tick_a_frame(); })) connection = 1;) HALO2(if (__extension__ ({ boolean halo3_mode_active(void); boolean halo3odst_mode_active(void); halo3_mode_active() || halo3odst_mode_active(); })) { long h3_film_main_tick_limit(void); long limit = h3_film_main_tick_limit(); /* port: a Halo 3 campaign film played back runs a tick a frame, and none while the main loop has the film's next record to play (port/linux/game/halo3/h3_film_campaign.inc) */ if (limit >= 0 && connection > limit) connection = limit; })

		calculate_elapsed_ticks:
			game_time = time_delta_sec + game_time_globals->leftover_dt;
			ticks_elapsed_real = (real)floor(game_time*ticks_per_second);
			ticks_elapsed = (long)(ticks_elapsed_real <= (real)SOME_LARGE_NUMBER_OF_TICKS ?
				ticks_elapsed_real : (real)SOME_LARGE_NUMBER_OF_TICKS);
			/* port: a client that has fallen behind runs a few (the guard above;
			not while its clock waits for the host's first update, which runs no
			tick: a slow load would read as falling behind) */
			if (game_connection() == _game_connection_network_client && !game_time_held())
				connection = game_time_client_guard_cap(ticks_elapsed, connection,
					ticks_per_second/TICKS_PER_SECOND);
			if (ticks_elapsed > connection)
			{
				ticks_elapsed = connection;
				if (discard_leftover_time)
					game_time = ticks_elapsed_real/ticks_per_second;
			}

			game_time_globals->leftover_dt = game_time - ticks_elapsed_real/ticks_per_second;
			/* a NaN fails the old "< 0" reset and is then added back on every
			later frame, which leaves the menu camera illegal for the session */
			if (!valid_real(game_time_globals->leftover_dt) ||
				game_time_globals->leftover_dt < 0.f ||
				game_time_globals->leftover_dt >= 100.f)
				game_time_globals->leftover_dt = 0.f;
			match_assert("c:\\halo\\SOURCE\\game\\game_time.c", 306,
				game_time_globals->leftover_dt>=0.f && game_time_globals->leftover_dt<100.f);

			if (ticks_elapsed > 0)
			{
				long final_local_time;
				long maximum_possible_server_time;

				final_local_time = game_time_globals->local_time + ticks_elapsed;
				switch (game_connection())
				{
				case _game_connection_local:
					update_client_local_ticks(ticks_elapsed);
					break;
				case _game_connection_network_server:
					network_game_server_update_ticks(global_network_game_server_get(), (short)ticks_elapsed);
					break;
				}

				/* (a client of the distributed netcode ticks on its own clock,
				with its own input and the latest the host relayed, from the
				host's first game update, which brings the host's time: the
				host ticks only once every machine has loaded) */
				if (game_connection() == _game_connection_network_client)
				{
					maximum_possible_server_time = game_time_held() ?
						game_time_globals->server_time : final_local_time;
				}
				else
					maximum_possible_server_time = update_client_get_maximum_possible_server_time();
				game_time_ticks_waiting = maximum_possible_server_time <= game_time_globals->server_time;
				if (maximum_possible_server_time > game_time_globals->server_time)
				{
					long final_server_time = MIN(maximum_possible_server_time, final_local_time);
					long server_updates = final_server_time - game_time_globals->server_time;
					long update_index;

					for (update_index = 0; update_index < server_updates; update_index++)
					{
						/* port: debug.freeze_at_tick stops the game at that tick,
						as game_speed 0 would, so that every run draws the same
						moment (tools/renderer_gate.py's pictures) */
						if (game_time_frozen_at_tick())
						{
							game_time_globals->speed = 0.f;
							game_time_globals->leftover_dt = 0.f;
							break;
						}
						HALO2(if (__extension__ ({ boolean halo3_mode_active(void); boolean halo3odst_mode_active(void); halo3_mode_active() || halo3odst_mode_active(); }) && __extension__ ({ boolean h3_film_main_waits(void); h3_film_main_waits(); })) break; /* port: a Halo 3 campaign film played back: no tick before the loop has done what the film says came before it (port/linux/game/halo3/h3_film_campaign.inc) */) HALO_PERF_BEGIN(_halo_perf_tick); HALO2({ void halo2_test_commands_tick(void); halo2_test_commands_tick(); }) /* (port: the test commands' tick-exact dispatch, main.c halo2_test_commands_update) */
						game_tick();
						HALO_PERF_END(_halo_perf_tick);
						HALO_PERF_COUNT(_halo_perf_ticks, 1);
#ifdef HALO_PORT_RAGDOLLS
						/* port: the dead bodies' ragdolls a tick on, after the
						game's and before its poses are kept for the frames
						(port/common/modes/ragdolls/game/ragdolls.c: their own state only,
						none of the game's) */
						ragdolls_tick();
#endif
						HALO2({ void h2_phantoms_tick(void); void h2_explosives_tick(void); /* port: a Halo 2 level's physics props, then its vehicles' rigid hulls, a tick on (ragdolls_props.c, h2_jolt_hull.c) */ ragdolls_props_tick(); h2_jolt_hulls_tick(); h2_phantoms_tick(); h2_explosives_tick(); }) render_interpolation_tick();
						game_time_globals->server_time++;
						game_time_globals->local_time++;
						/* the distributed netcode's per-tick state */
						HALO_PERF_BEGIN(_halo_perf_tick_netcode);
						network_distributed_tick();
						HALO_PERF_END(_halo_perf_tick_netcode);
						/* debug.determinism's hashes of the tick's state
						(port/linux/game/determinism_check.c) */
#ifndef HALO_CONSOLE_NO_NETWORK_TEST
						determinism_check_tick_end();
#endif
						/* port: a tick whose bsp switch failed (above): none
						after it, and no frame */
						if (!global_structure_bsp_try_and_get())
							break;
					}
				}

				/* (none while a client's clock waits: a frame that runs no tick
				reports none) */
				game_time_globals->last_local_time_elapsed = game_time_held() ? 0 : (short)ticks_elapsed;
			}
		}

		/* The effects and the widgets that move every frame (game_frame) hang
		off objects: they read the pose between the last two ticks, as the
		renderer does, and the ticks above have taken their snapshots already
		(port/linux/game/render_interpolation.c). The frames of one tick share
		the fraction, so what they hang off is drawn where they put it. */
		render_interpolation_frame_begin();
		if (global_structure_bsp_try_and_get())
			game_frame(game_time_get_speed()*time_delta_sec);
		render_interpolation_frame_end();
	}
	else
	{
		game_time_globals->last_local_time_elapsed = 0;
	}

	return;
}

/* ---------- private code */
