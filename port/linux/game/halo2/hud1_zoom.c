/*
HUD1_ZOOM.C

port, Halo 2 and Halo 3 modes: a weapon's zoom (scope) as the two games show it - when the view magnifies and how
fast, how much, where the aim point sits, when the scope's overlay and the HUD's other parts come and go, when the
first-person weapon goes and comes back. Halo CE never reaches this file (the engine's hooks are HALO2(...) lines).

The rules (measured on the original games):
- the magnification (one engine rule for both games): the magnification shown is not the tag's; the measured
  ratio tan(unzoomed) / tan(zoomed) by tag value 2 -> 2.164, 3.5 -> 3.851, 4 -> 4.410, 9 -> 9.971, 9.5 -> 10.527
  (ratio / tag 1.082, 1.100, 1.103, 1.108, 1.108), interpolated in the tag value between them (hud1_zoom_measured).
- the view per level, absolute: Halo 2 vertical 50.29 deg unzoomed at any width (half tangent
  0.46947) over the measured ratio - battle rifle / carbine 24.47 deg, sniper / beam level 1 13.90, level 2 5.11;
  Halo 3 the 16:9 picture's 43.50 deg high unzoomed (half tangent 0.3989) over the ratio - battle rifle
  20.89, sniper 10.34 / 4.58 -; a screen narrower than 16:9 the non-widescreen picture's, measured at 5:4: 47 deg high
  (+-1.5, from object sizes; half tangent 0.4348), the same ratios.
- the aim point: kept where the unzoomed view has it - the camera pitched up over the aim by
  atan(k x the half tangent), Halo 2 k = tan(4.95 deg) / 0.46947 (0.092 of the height under the middle), Halo 3
  k = the unzoomed view's share (h3_first_person_aim_fraction: 0.224, 0.112 of the height) -, so the picture zooms
  about the aim and the reticle stays where it was.
- the timing, in updates from P, the update the zoom button goes down:
  Halo 2: zoom in - P+1 the weapon and the motion tracker gone, P+2 the scope (mask, label, marks), the view
    magnifying over ~5 updates as an S-curve (log magnification smoothstep from P+0.5 to P+5.5: the measured level
    1 -> 2 steps 3.85, 3.98, 4.63, 6.25, 8.80, 10.46, 10.53 fit within 0.04 of the log range); a step 1 -> 2 the
    same, its label at P+2; zoom out - P+1 the scope gone (still magnified), P+2 near 1x and the weapon raised back
    in from below, P+3 normal (smoothstep P+0.5..P+2.5; the raise P+2..P+3).
  Halo 3: zoom in - P+2 the weapon gone, the scope at full strength, the shield bar and tracker gone; the view still
    1x at P+3, then 1.63, 2.6, 3.96, 4.41 over P+4..P+7 (smoothstep P+2.75..P+6.5); a step 1 -> 2 the same delay and
    curve; zoom out - P+2 the scope gone and the HUD back while still magnified, ~1.5x at P+3, 1x at P+4
    (smoothstep P+1.9..P+3.8); the weapon back at P+3, sliding up into place over ~3 updates.
  (Fits of the measured steps to one smoothstep each: INFERRED shapes, the measured points within a few hundredths
  of the log range.)
HALO_H2_HUD1=0 / HALO_H3_HUD1=0: each game's zoom as before (h2_hud.c / h3_hud.c's switches).
HALO_HUD1_ZOOM_LOG=1: each change and the shown magnification while it moves.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "game/player_control.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "camera/director.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

boolean halo2_mode_active(void);
boolean halo3_mode_active(void);
boolean h2_hud1_enabled(void);
boolean h3_hud1_enabled(void);
real render_interpolation_fraction(void);
void platform_log(char const *format, ...);

#define HUD1_PLAYERS 4
#define HUD1_MOVE_UPDATES 14   /* (updates after a change by which every curve, delay and raise is over) */

/* (the measured unzoomed half tangents and the aim's rule, see above) */
#define HUD1_H2_HALF_TANGENT 0.46947f
#define HUD1_H2_AIM_K (0.086600f / 0.46947f)   /* tan(4.95 deg) / the half tangent */
#define HUD1_H3_HALF_TANGENT_WIDE 0.3989f
#define HUD1_H3_HALF_TANGENT_NARROW 0.4348f

enum
{
	HUD1_IDLE = 0,
	HUD1_IN,        /* (from none to a level) */
	HUD1_STEP,      /* (from a level to another) */
	HUD1_OUT,       /* (from a level to none) */
};

static struct
{
	long unit_index, weapon_index;
	short level;              /* the level the zoom is going to (NONE none) */
	short from_level;         /* the level it comes from */
	short kind;
	long change_tick;         /* P: the update the level changed in */
	float from_log, to_log;   /* the shown log half tangent ratio's ends (log of the magnification shown) */
	float unzoomed_half;      /* the last unzoomed view's half tangent (the caller's), 0 none yet */
	float view_log;           /* the log half tangent the last frame of this move drew (view_valid) */
	boolean view_valid;
	float start_view_log;     /* a move that began during another: the view then on screen (mid) */
	boolean mid;
} hud1z[HUD1_PLAYERS];

/* whether local player lp sees in first person on foot (not in a seat) */
boolean hud1_zoom_first_person_on_foot(short local_player_index)
{
	long unit_index = player_control_get_unit_index(local_player_index);
	struct object_datum *unit = unit_index != NONE ? object_try_and_get(unit_index) : NULL;

	return unit && unit->object.parent_object_index == NONE &&
		director_get_perspective(local_player_index) == _director_perspective_first_person;
}

/* which game's rules apply now: 2, 3, 0 none */
int hud1_zoom_game(void)
{
	if (halo3_mode_active())
		return h3_hud1_enabled() ? 3 : 0;
	if (halo2_mode_active())
		return h2_hud1_enabled() ? 2 : 0;
	return 0;
}

static boolean hud1_zoom_logging(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_HUD1_ZOOM_LOG") && atoi(getenv("HALO_HUD1_ZOOM_LOG")) != 0;
	return on;
}

/* the magnification shown for a tag magnification (the measured ratios, interpolated in the tag value; past the
ends the end's ratio over the tag) */
real hud1_zoom_measured(real tag)
{
	static float const tags[] = { 2.0f, 3.5f, 4.0f, 9.0f, 9.5f };
	static float const shown[] = { 2.164f, 3.851f, 4.410f, 9.971f, 10.527f };
	int k;

	if (!(tag > 1.0f))
		return 1.0f;
	if (tag <= tags[0])
		return tag * shown[0] / tags[0];
	for (k = 1; k < 5; k++)
	{
		if (tag <= tags[k])
		{
			float t = (tag - tags[k - 1]) / (tags[k] - tags[k - 1]);
			float ratio = shown[k - 1] / tags[k - 1] + (shown[k] / tags[k] - shown[k - 1] / tags[k - 1]) * t;

			return tag * ratio;
		}
	}
	return tag * shown[4] / tags[4];
}

/* the log of the magnification shown at a level of a weapon (0 for none) */
static float hud1_zoom_level_log(long weapon_index, short level)
{
	if (level == NONE || weapon_index == NONE || !weapon_try_and_get(weapon_index))
		return 0.0f;
	return logf(hud1_zoom_measured(weapon_get_zoom_magnification(weapon_index, level)));
}

static float hud1_smoothstep(float x)
{
	x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
	return x * x * (3.0f - 2.0f * x);
}

/* updates since the change, at the frame drawn: the frame after update N has the game's time N + 1 (and a frame
between updates N - 1 and N the fraction of the way: render_interpolation_fraction) - N - P */
static float hud1_zoom_since(short local_player_index)
{
	real fraction = render_interpolation_fraction();

	return (float)(game_time_get() - hud1z[local_player_index].change_tick) - 2.0f + (float)fraction;
}

/* how far the view has moved from the change's start to its end (0..1) */
static float hud1_zoom_view_progress(int game, short kind, float since)
{
	if (kind == HUD1_IDLE)
		return 1.0f;
	if (game == 2)
		return kind == HUD1_OUT ? hud1_smoothstep((since - 0.5f) / 2.0f) : hud1_smoothstep((since - 0.5f) / 5.0f);
	return kind == HUD1_OUT ? hud1_smoothstep((since - 1.9f) / 1.9f) : hud1_smoothstep((since - 2.75f) / 3.75f);
}

/* (halo2_mode.c's tick, both modes) each local player's zoom followed: a change of level starts a move */
void hud1_zoom_tick(void)
{
	int game = hud1_zoom_game();
	short local_player_index;

	for (local_player_index = 0; local_player_index < HUD1_PLAYERS; local_player_index++)
	{
		long unit_index = NONE, weapon_index = NONE;
		short level = NONE;
		struct unit_datum *unit;

		if (game && local_player_get_player_index(local_player_index) != NONE)
		{
			unit_index = player_control_get_unit_index(local_player_index);
			if (unit_index != NONE && (unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit)) != NULL)
			{
				weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
				level = player_control_get_zoom_level(local_player_index);
			}
		}
		/* (another unit or weapon, or game time gone back - a checkpoint revert, a restart of the level: no move, the
		level as it is, idle) */
		if (unit_index != hud1z[local_player_index].unit_index || weapon_index != hud1z[local_player_index].weapon_index ||
			game_time_get() < hud1z[local_player_index].change_tick)
		{
			hud1z[local_player_index].unit_index = unit_index;
			hud1z[local_player_index].weapon_index = weapon_index;
			hud1z[local_player_index].level = hud1z[local_player_index].from_level = level;
			hud1z[local_player_index].kind = HUD1_IDLE;
			hud1z[local_player_index].from_log = hud1z[local_player_index].to_log = hud1_zoom_level_log(weapon_index, level);
			hud1z[local_player_index].change_tick = game_time_get();
			hud1z[local_player_index].view_valid = hud1z[local_player_index].mid = FALSE;
			if (hud1_zoom_logging())
				platform_log("hud1 zoom: player %d tick %ld idle at level %d (unit or weapon changed, or time went back)", (int)local_player_index,
					(long)game_time_get(), (int)level);
			continue;
		}
		/* (a move over - every curve, delay and raise ends within HUD1_MOVE_UPDATES: idle at its level) */
		if (hud1z[local_player_index].kind != HUD1_IDLE && game_time_get() - hud1z[local_player_index].change_tick > HUD1_MOVE_UPDATES)
		{
			hud1z[local_player_index].kind = HUD1_IDLE;
			hud1z[local_player_index].from_level = hud1z[local_player_index].level;
			hud1z[local_player_index].from_log = hud1z[local_player_index].to_log;
			hud1z[local_player_index].view_valid = hud1z[local_player_index].mid = FALSE;
		}
		if (level != hud1z[local_player_index].level)
		{
			/* (the shown view of a move cut short: the same progress the frames drew, with their fraction) */
			float since = hud1_zoom_since(local_player_index);
			float progress = hud1_zoom_view_progress(game, hud1z[local_player_index].kind, since);
			float shown = hud1z[local_player_index].from_log + (hud1z[local_player_index].to_log - hud1z[local_player_index].from_log) * progress;

			/* (the new move starts from the view on screen, not from a recomputed one: no jump) */
			hud1z[local_player_index].mid = hud1z[local_player_index].kind != HUD1_IDLE && hud1z[local_player_index].view_valid;
			hud1z[local_player_index].start_view_log = hud1z[local_player_index].view_log;
			hud1z[local_player_index].view_valid = FALSE;
			hud1z[local_player_index].from_level = hud1z[local_player_index].level;
			hud1z[local_player_index].level = level;
			hud1z[local_player_index].kind = level == NONE ? HUD1_OUT : hud1z[local_player_index].from_level == NONE ? HUD1_IN : HUD1_STEP;
			hud1z[local_player_index].from_log = shown;
			hud1z[local_player_index].to_log = hud1_zoom_level_log(weapon_index, level);
			hud1z[local_player_index].change_tick = game_time_get();
			if (hud1_zoom_logging())
				platform_log("hud1 zoom: player %d tick %ld level %d -> %d (%s%s), shown x%.3f -> x%.3f", (int)local_player_index,
					(long)game_time_get(), (int)hud1z[local_player_index].from_level, (int)level,
					hud1z[local_player_index].kind == HUD1_OUT ? "out" : hud1z[local_player_index].kind == HUD1_IN ? "in" : "step",
					hud1z[local_player_index].mid ? ", mid-move" : "", expf(shown), expf(hud1z[local_player_index].to_log));
		}
	}
}

static boolean hud1_zoom_player(short local_player_index, int *game)
{
	*game = hud1_zoom_game();
	return *game && local_player_index >= 0 && local_player_index < HUD1_PLAYERS &&
		hud1z[local_player_index].unit_index != NONE && hud1z[local_player_index].unit_index == player_control_get_unit_index(local_player_index);
}

/* the zoom level whose scope (mask, marks, label) is drawn now: NONE none. FALSE: not this file's (the caller's
own rule) */
boolean hud1_zoom_scope_level(short local_player_index, short *level)
{
	int game;
	float since;

	if (!hud1_zoom_player(local_player_index, &game))
		return FALSE;
	since = hud1_zoom_since(local_player_index);
	switch (hud1z[local_player_index].kind)
	{
		case HUD1_IN: *level = since >= 2.0f ? hud1z[local_player_index].level : NONE; break;
		case HUD1_STEP: *level = since >= 2.0f ? hud1z[local_player_index].level : hud1z[local_player_index].from_level; break;
		case HUD1_OUT: *level = since >= (game == 2 ? 1.0f : 2.0f) ? NONE : hud1z[local_player_index].from_level; break;
		default: *level = hud1z[local_player_index].level; break;
	}
	return TRUE;
}

/* whether the HUD is in its zoomed state (the motion tracker and the like hidden): Halo 2 from P+1 in and to P+1 out,
Halo 3 P+2 both ways. FALSE: not this file's */
boolean hud1_zoom_hud_zoomed(short local_player_index, boolean *zoomed)
{
	int game;
	float since;

	if (!hud1_zoom_player(local_player_index, &game))
		return FALSE;
	since = hud1_zoom_since(local_player_index);
	switch (hud1z[local_player_index].kind)
	{
		case HUD1_IN: *zoomed = since >= (game == 2 ? 1.0f : 2.0f); break;
		case HUD1_OUT: *zoomed = since < (game == 2 ? 1.0f : 2.0f); break;
		default: *zoomed = hud1z[local_player_index].level != NONE; break;
	}
	return TRUE;
}

/* (first_person_weapons.c) whether the first-person weapon is drawn, and how far down it still is (0 in place, 1
all the way down: raised back in after a zoom out). FALSE: not this file's */
boolean hud1_zoom_weapon_shown(short local_player_index, boolean *shown, real *drop)
{
	int game;
	float since, back, length;

	if (!hud1_zoom_player(local_player_index, &game))
		return FALSE;
	since = hud1_zoom_since(local_player_index);
	*drop = 0.0f;
	switch (hud1z[local_player_index].kind)
	{
		case HUD1_IN: *shown = since < (game == 2 ? 1.0f : 2.0f); break;
		case HUD1_STEP: *shown = FALSE; break;
		case HUD1_OUT:
			back = game == 2 ? 2.0f : 3.0f;
			length = game == 2 ? 1.0f : 3.0f;
			*shown = since >= back;
			if (*shown && since < back + length)
				*drop = 1.0f - hud1_smoothstep((since - back) / length);
			break;
		default: *shown = hud1z[local_player_index].level == NONE; break;
	}
	return TRUE;
}

/* (h2_bugfix1.c h2_first_person_view, h3_frame.c h3_first_person_view) the first-person view while a zoom is on or
moving: its half tangent (vertical) and the camera's pitch over the aim. unzoomed_half: the caller's half tangent of
the view unzoomed, when it has one this frame (0: not - the last one kept stands); aspect: the view's width over
height. FALSE: nothing to change (no zoom, not this file's) */
boolean hud1_zoom_view(short local_player_index, float unzoomed_half, float aspect, float *half, float *pitch)
{
	int game;
	float since, progress, shown_log, base, unzoomed;

	if (!hud1_zoom_player(local_player_index, &game))
		return FALSE;
	since = hud1_zoom_since(local_player_index);
	progress = hud1_zoom_view_progress(game, hud1z[local_player_index].kind, since);
	/* (the unzoomed view kept while there is no zoom - settled: ten updates past a zoom out) */
	if (unzoomed_half > 0.0f && hud1z[local_player_index].level == NONE && (hud1z[local_player_index].kind == HUD1_IDLE || since > 10.0f))
		hud1z[local_player_index].unzoomed_half = unzoomed_half;
	if (hud1z[local_player_index].level == NONE && (hud1z[local_player_index].kind == HUD1_IDLE || progress >= 1.0f))
		return FALSE;
	base = game == 2 ? HUD1_H2_HALF_TANGENT : aspect >= 1.7f ? HUD1_H3_HALF_TANGENT_WIDE : HUD1_H3_HALF_TANGENT_NARROW;
	unzoomed = hud1z[local_player_index].unzoomed_half > 0.0f ? hud1z[local_player_index].unzoomed_half : base;
	/* (the ends: a level's view the game's own base over the magnification shown; none, the caller's unzoomed view -
	the log of the half tangent moved between them) */
	{
		float from = hud1z[local_player_index].from_level == NONE && hud1z[local_player_index].kind != HUD1_IDLE ?
			logf(unzoomed) : logf(base) - hud1z[local_player_index].from_log;
		float to = hud1z[local_player_index].level == NONE ? logf(unzoomed) : logf(base) - hud1z[local_player_index].to_log;

		/* (a move that began part of the way through another: its start the view on screen then, whichever way) */
		if (hud1z[local_player_index].kind != HUD1_IDLE && hud1z[local_player_index].mid)
			from = hud1z[local_player_index].start_view_log;
		else if (hud1z[local_player_index].kind != HUD1_IDLE && hud1z[local_player_index].from_level != NONE)
			from = logf(base) - hud1z[local_player_index].from_log;
		shown_log = from + (to - from) * progress;
		hud1z[local_player_index].view_log = shown_log;
		hud1z[local_player_index].view_valid = TRUE;
	}
	*half = expf(shown_log);
	{
		float h3_first_person_aim_fraction(short local_player_index);

		*pitch = atanf((game == 2 ? HUD1_H2_AIM_K : h3_first_person_aim_fraction(local_player_index)) * *half);
	}
	if (hud1_zoom_logging() && hud1z[local_player_index].kind != HUD1_IDLE && progress < 1.0f)
	{
		static long last_tick = -1;
		static float last_since = -100.0f;

		if (since - last_since >= 0.25f || game_time_get() != last_tick)
		{
			last_tick = game_time_get();
			last_since = since;
			platform_log("hud1 zoom: player %d +%.2f updates (time %ld, fraction %.2f): shown x%.3f (half tangent %.4f, %.2f deg high), pitch %.2f deg",
				(int)local_player_index, since, (long)game_time_get(), (double)render_interpolation_fraction(), unzoomed / *half, *half,
				2.0f * atanf(*half) * 57.29578f, *pitch * 57.29578f);
		}
	}
	return TRUE;
}

/* (interface.c) whether this game's own HUD draws a scope for the player's weapon - then the weapon tag's stand-in screen
effect (mask, blur) is left off; where it does not (HUD off, the weapon's HUD missing, a Halo 3 weapon without scope
items) the stand-in stays, as before */
boolean hud1_zoom_scope_owned(short local_player_index)
{
	boolean h3_hud1_weapon_has_scope(long weapon_index);
	int halo2_mode_hud_shown(void);
	int game = hud1_zoom_game();

	if (!game || local_player_index < 0 || local_player_index >= HUD1_PLAYERS || !halo2_mode_hud_shown())
		return FALSE;
	return game == 2 || h3_hud1_weapon_has_scope(hud1z[local_player_index].weapon_index);
}

/* (hud.c's action prompt) whether a Halo 3 zoom hides it: no pickup prompt over a scope (retail shows none in
its zoomed frames) */
boolean hud1_zoom_hides_prompt(short local_player_index)
{
	boolean zoomed = FALSE;

	return hud1_zoom_game() == 3 && hud1_zoom_hud_zoomed(local_player_index, &zoomed) && zoomed;
}
