/*
CONSOLE_PERF_LOG.C

The frame timing log (port/linux/include/halo_perf_log.h) for the consoles
that draw through the shared GL layer (HALO_CONSOLE_GL_LAYER: the Xbox
360, the Wii U), on with console.perf_log = true in config.toml. It is the
original Xbox's log (port/xbox/game/xbox_perf_log.c in warthog-xbox) with
the same lines, so a run on any console reads the same way: once a second,
the frame time (average and worst), the game ticks, the render's parts,
sound, network, present (on these consoles it holds the wait for the
screen and for the graphics chip) and the wait before it, the draw calls
and objects drawn; more lines split the render, the objects' update and
the bipeds' finer. Times come from the processor's time base on the
PowerPC consoles, else the performance counter. Counters and timers only
between the lines.

With debug.gpu_stats as well, the GL layer adds its own line (draws,
target changes, data streamed), and the Wii U's its frame split.
*/

#include "cseries.h"
#include "halo_perf_log.h"

#if defined(HALO_PERF_LOG) && !defined(HALO_XBOX_CONSOLE)

#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/players.h"
#include "units/units.h"

int config_boolean(const char *name);

int halo_perf_log_on = FALSE;
unsigned long halo_perf_counters[NUMBER_OF_HALO_PERF_COUNTERS];

/* ---------- the clock */

typedef long long perf_time;

/* The PowerPC consoles read the processor's time base register: two
instructions. The game's performance counter on the Xbox 360 goes through
the port's clock (64-bit divisions in software and a lock, about 6 us a
read in Xenia), and the log reads it a few times for every object, biped
and collision test in a tick: it made a busy second slower with the log on
than without it. The time base's rate is the port's to know, so it is
measured against the performance counter over the log's first half second
(perf_calibrate) */
#if defined(__PPC__) || defined(__powerpc__) || defined(_M_PPC)
#define PERF_TIME_BASE
#endif

static perf_time perf_now(void)
{
#ifdef PERF_TIME_BASE
	unsigned long upper, lower, again;

	/* (the 32-bit reads of the 64-bit register: the upper half read again
	in case the lower carried into it between them) */
	do
	{
		__asm__ __volatile__("mftbu %0" : "=r"(upper));
		__asm__ __volatile__("mftb %0" : "=r"(lower));
		__asm__ __volatile__("mftbu %0" : "=r"(again));
	} while (upper != again);
	return (perf_time)(((unsigned long long)upper << 32) | lower);
#else
	LARGE_INTEGER now;

	QueryPerformanceCounter(&now);
	return (perf_time)now.QuadPart;
#endif
}

#ifdef PERF_TIME_BASE
/* the time base's ticks a millisecond, from the performance counter: 0 until
half a second has gone by since the first call, then the rate */
static double perf_calibrate(void)
{
	static boolean begun = FALSE;
	static perf_time time_base_start;
	static LARGE_INTEGER counter_start, frequency;
	LARGE_INTEGER counter;
	double milliseconds;

	if (!begun)
	{
		begun = TRUE;
		if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
			frequency.QuadPart = 1000000;
		QueryPerformanceCounter(&counter_start);
		time_base_start = perf_now();
		return 0.0;
	}
	QueryPerformanceCounter(&counter);
	milliseconds = (double)(counter.QuadPart - counter_start.QuadPart) * 1000.0 / (double)frequency.QuadPart;
	if (milliseconds < 500.0)
		return 0.0;
	return (double)(perf_now() - time_base_start) / milliseconds;
}
#endif

/* ---------- the second being measured */

static struct
{
	boolean started;
	perf_time second_start;
	perf_time last_frame;
	/* (counter ticks a millisecond) */
	double ticks_per_millisecond;

	long frames;
	perf_time frame_total;
	perf_time frame_maximum;
	long slow_frames;

	perf_time phase_start[NUMBER_OF_HALO_PERF_PHASES];
	perf_time phase_total[NUMBER_OF_HALO_PERF_PHASES];
	/* (how deep each phase is: a nested one is timed only outermost) */
	int phase_depth[NUMBER_OF_HALO_PERF_PHASES];
	int render_part;
	perf_time render_part_start;

	short zoom_level;
} perf;

void halo_perf_begin(int phase)
{
	/* (the collision tests: the game tick's only; the bipeds' parts: the
	bipeds' update's only) */
	if (HALO_PERF_PHASE_OUTSIDE(phase, perf.phase_depth))
		return;
	if (perf.phase_depth[phase]++)
		return;
	perf.phase_start[phase] = perf_now();
}

void halo_perf_end(int phase)
{
	if (HALO_PERF_PHASE_OUTSIDE(phase, perf.phase_depth))
		return;
	if (perf.phase_depth[phase] <= 0 || --perf.phase_depth[phase])
		return;
	perf.phase_total[phase] += perf_now() - perf.phase_start[phase];
}

void halo_perf_render_part(int phase)
{
	perf_time now = perf_now();

	if (perf.render_part != NONE)
		perf.phase_total[perf.render_part] += now - perf.render_part_start;
	perf.render_part = phase;
	perf.render_part_start = now;
}

int halo_perf_render_part_now(void)
{
	return halo_perf_log_on ? perf.render_part : NONE;
}

/* the local player's zoom: a line when it changes */
static void perf_zoom_update(void)
{
	short zoom_level = NONE;

	if (game_in_progress())
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

		if (player && player->unit_index != NONE)
			zoom_level = unit_get_zoom_level(player->unit_index);
	}

	if (zoom_level != perf.zoom_level)
	{
		if (perf.zoom_level == NONE)
			error(_error_log, "perf: zoom in (level %d)", zoom_level + 1);
		else if (zoom_level == NONE)
			error(_error_log, "perf: zoom out");
		else
			error(_error_log, "perf: zoom level %d", zoom_level + 1);
		perf.zoom_level = zoom_level;
	}
}

static double perf_milliseconds(perf_time ticks, long frames)
{
	return frames > 0 ? (double)ticks / perf.ticks_per_millisecond / (double)frames : 0.0;
}

static void perf_second_log(perf_time now)
{
	long frames = perf.frames;
	double frame_count = frames > 0 ? (double)frames : 1.0;
	unsigned long elapsed = (unsigned long)((double)(now - perf.second_start) / perf.ticks_per_millisecond);
	perf_time tick_other;

	/* (the tick less its parts: the scripts, the first-person weapons, the
	HUD, the game state's checks; the physics and the collision tests are
	inside the parts) */
	tick_other = perf.phase_total[_halo_perf_tick] - perf.phase_total[_halo_perf_tick_units] -
		perf.phase_total[_halo_perf_tick_ai] - perf.phase_total[_halo_perf_tick_effects] -
		perf.phase_total[_halo_perf_tick_game_engine] - perf.phase_total[_halo_perf_tick_objects];

	error(_error_log,
		"perf: %ld frames in %lu ms, frame %.1f avg %.1f max, %ld over 34 ms; "
		"tick %.1f (%.1f ticks: units %.1f ai %.1f effects %.1f game engine %.1f objects %.1f (physics %.1f) "
		"other %.1f; collision tests %.1f), netcode %.1f, render %.1f (world %.1f objects %.1f transparent %.1f effects %.1f hud %.1f), "
		"sound %.1f, network %.1f, present %.1f, vsync wait %.1f; "
		"%.0f draws, %.0f objects, %.0f models (%.0f high lod) a frame; zoom %d; "
		"tick guard %lu frames (%lu ticks left)",
		frames, elapsed,
		perf_milliseconds(perf.frame_total, frames),
		perf_milliseconds(perf.frame_maximum, 1),
		perf.slow_frames,
		perf_milliseconds(perf.phase_total[_halo_perf_tick], frames),
		(double)halo_perf_counters[_halo_perf_ticks] / frame_count,
		perf_milliseconds(perf.phase_total[_halo_perf_tick_units], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_tick_ai], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_tick_effects], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_tick_game_engine], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_tick_objects], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_tick_physics], frames),
		perf_milliseconds(tick_other, frames),
		perf_milliseconds(perf.phase_total[_halo_perf_tick_collision], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_tick_netcode], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_render], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_render_world], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_render_objects], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_render_transparent], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_render_effects], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_render_hud], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_sound], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_network], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_present], frames),
		perf_milliseconds(perf.phase_total[_halo_perf_vsync_wait], frames),
		(double)halo_perf_counters[_halo_perf_draws] / frame_count,
		(double)halo_perf_counters[_halo_perf_objects] / frame_count,
		(double)halo_perf_counters[_halo_perf_models] / frame_count,
		(double)halo_perf_counters[_halo_perf_models_high_lod] / frame_count,
		perf.zoom_level + 1,
		halo_perf_counters[_halo_perf_tick_guard_frames],
		halo_perf_counters[_halo_perf_tick_guard_ticks_left]);

	{
		static int const render_parts[] =
		{
			_halo_perf_render_world,
			_halo_perf_render_objects,
			_halo_perf_render_transparent,
			_halo_perf_render_effects,
			_halo_perf_render_hud,
			_halo_perf_render_begin,
			_halo_perf_render_setup,
			_halo_perf_render_lens_flares,
			_halo_perf_render_screen_effect,
			_halo_perf_render_end
		};
		perf_time other = perf.phase_total[_halo_perf_render] - perf.phase_total[_halo_perf_render_sound];
		int index;

		/* (the render less its sound and its parts: the views' cameras,
		main_game_render's own work) */
		for (index = 0; index < (int)NUMBEROF(render_parts); index++)
			other -= perf.phase_total[render_parts[index]];
		error(_error_log,
			"perf: render detail: begin %.1f setup %.1f lens flares %.1f (%.0f tests) screen effect %.1f (%.1f passes) "
			"end %.1f sound %.1f other %.1f; occlusion wait %.1f, texture wait %.1f (%.1f loads a frame)",
			perf_milliseconds(perf.phase_total[_halo_perf_render_begin], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_render_setup], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_render_lens_flares], frames),
			(double)halo_perf_counters[_halo_perf_visibility_tests] / frame_count,
			perf_milliseconds(perf.phase_total[_halo_perf_render_screen_effect], frames),
			(double)halo_perf_counters[_halo_perf_screen_effect_passes] / frame_count,
			perf_milliseconds(perf.phase_total[_halo_perf_render_end], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_render_sound], frames),
			perf_milliseconds(other, frames),
			perf_milliseconds(perf.phase_total[_halo_perf_occlusion_wait], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_texture_wait], frames),
			(double)halo_perf_counters[_halo_perf_texture_loads] / frame_count);
	}

	/* the objects' update split (objects_update), in a second that ran it,
	as the original Xbox's log has it (port/xbox/game/xbox_perf_log.c) */
	if (perf.phase_total[_halo_perf_tick_objects] > 0)
	{
		static int const object_parts[] =
		{
			_halo_perf_objects_bipeds,
			_halo_perf_objects_vehicles,
			_halo_perf_objects_weapons,
			_halo_perf_objects_items,
			_halo_perf_objects_projectiles,
			_halo_perf_objects_other_types,
			_halo_perf_objects_damage,
			_halo_perf_objects_nodes,
			_halo_perf_objects_functions,
			_halo_perf_objects_lights,
			_halo_perf_objects_activation,
			_halo_perf_objects_garbage
		};
		perf_time other = perf.phase_total[_halo_perf_tick_objects];
		double ticks = halo_perf_counters[_halo_perf_ticks] > 0 ? (double)halo_perf_counters[_halo_perf_ticks] : 1.0;
		int index;

		/* (the objects' update less its parts: the loops over the objects
		and the deletions) */
		for (index = 0; index < (int)NUMBEROF(object_parts); index++)
			other -= perf.phase_total[object_parts[index]];
		error(_error_log,
			"perf: objects detail: %.0f updated a tick; bipeds %.1f vehicles %.1f weapons %.1f items %.1f "
			"projectiles %.1f other types %.1f; damage %.1f nodes %.1f functions %.1f lights %.1f "
			"activation %.1f garbage %.1f other %.1f",
			(double)halo_perf_counters[_halo_perf_objects_updated] / ticks,
			perf_milliseconds(perf.phase_total[_halo_perf_objects_bipeds], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_vehicles], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_weapons], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_items], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_projectiles], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_other_types], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_damage], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_nodes], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_functions], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_lights], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_activation], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_objects_garbage], frames),
			perf_milliseconds(other, frames));
	}

	/* the bipeds' update split (biped_update), in a second that ran it */
	if (perf.phase_total[_halo_perf_objects_bipeds] > 0)
	{
		double ticks = halo_perf_counters[_halo_perf_ticks] > 0 ? (double)halo_perf_counters[_halo_perf_ticks] : 1.0;
		perf_time others = perf.phase_total[_halo_perf_objects_bipeds] -
			perf.phase_total[_halo_perf_bipeds_local] - perf.phase_total[_halo_perf_bipeds_remote];
		/* (the bipeds' update less its parts: the facing, the melee, the
		footsteps, the checks; the physics and the collision tests nest) */
		perf_time other = perf.phase_total[_halo_perf_objects_bipeds] -
			perf.phase_total[_halo_perf_bipeds_unit] - perf.phase_total[_halo_perf_bipeds_movement] -
			perf.phase_total[_halo_perf_bipeds_animation];

		error(_error_log,
			"perf: bipeds detail: %.1f updated a tick (%.1f local players, %.1f remote players; "
			"%.1f dead, %.1f at rest, %.1f relaxing); "
			"local %.1f remote %.1f others %.1f; unit %.1f movement %.1f (physics %.1f) animation %.1f "
			"other %.1f; collision tests %.1f",
			(double)halo_perf_counters[_halo_perf_bipeds_updated] / ticks,
			(double)halo_perf_counters[_halo_perf_bipeds_local_updated] / ticks,
			(double)halo_perf_counters[_halo_perf_bipeds_remote_updated] / ticks,
			(double)halo_perf_counters[_halo_perf_bipeds_dead_updated] / ticks,
			(double)halo_perf_counters[_halo_perf_bipeds_dead_at_rest_updated] / ticks,
			(double)halo_perf_counters[_halo_perf_bipeds_limp_relaxing] / ticks,
			perf_milliseconds(perf.phase_total[_halo_perf_bipeds_local], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_bipeds_remote], frames),
			perf_milliseconds(others, frames),
			perf_milliseconds(perf.phase_total[_halo_perf_bipeds_unit], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_bipeds_movement], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_bipeds_physics], frames),
			perf_milliseconds(perf.phase_total[_halo_perf_bipeds_animation], frames),
			perf_milliseconds(other, frames),
			perf_milliseconds(perf.phase_total[_halo_perf_bipeds_collision], frames));
	}
}

static void perf_second_start(perf_time now)
{
	perf.second_start = now;
	perf.frames = 0;
	perf.frame_total = 0;
	perf.frame_maximum = 0;
	perf.slow_frames = 0;
	csmemset(perf.phase_total, 0, sizeof(perf.phase_total));
	csmemset(halo_perf_counters, 0, sizeof(halo_perf_counters));
}

void halo_perf_frame(void)
{
	static int known = -1;
	perf_time now;

	if (known < 0)
	{
		known = config_boolean("console.perf_log") ? 1 : 0;
		perf.render_part = NONE;
		perf.zoom_level = NONE;
#ifndef PERF_TIME_BASE
		{
			LARGE_INTEGER frequency;

			if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
				frequency.QuadPart = 1000000;
			perf.ticks_per_millisecond = (double)frequency.QuadPart / 1000.0;
		}
#endif
	}
	if (!known)
		return;
	if (!halo_perf_log_on)
	{
		/* (on once the counter's rate is known: the time base's, after
		its first half second) */
#ifdef PERF_TIME_BASE
		perf.ticks_per_millisecond = perf_calibrate();
		if (perf.ticks_per_millisecond <= 0.0)
			return;
#endif
		halo_perf_log_on = TRUE;
		error(_error_log, "perf: timing on, a line a second (counter %.0f kHz): times in ms a frame",
			perf.ticks_per_millisecond);
	}

	now = perf_now();
	if (!perf.started)
	{
		perf.started = TRUE;
		perf.last_frame = now;
		perf_second_start(now);
		return;
	}

	{
		perf_time frame = now - perf.last_frame;

		perf.last_frame = now;
		perf.frames++;
		perf.frame_total += frame;
		if (frame > perf.frame_maximum)
			perf.frame_maximum = frame;
		if ((double)frame > perf.ticks_per_millisecond * 34.0)
			perf.slow_frames++;
	}

	perf_zoom_update();

	if ((double)(now - perf.second_start) >= perf.ticks_per_millisecond * 1000.0)
	{
		perf_second_log(now);
		perf_second_start(now);
	}
}

#endif
