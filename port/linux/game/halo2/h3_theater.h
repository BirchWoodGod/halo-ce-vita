/*
H3_THEATER.H

Halo 3's Theater while a film plays (h3_theater.c): its playback controls,
its cameras (the film's players' own views, following, orbiting, the free
camera), its HUD, film bar and control pad, clips and screenshots. The film
and its playback are h3_film.c's. Each entry does nothing outside a film the
Theater plays.
*/

#ifndef __H3_THEATER_H
#define __H3_THEATER_H

struct observer_command;

/* (h3_film.c, each pass of the main loop) the Theater's controls read and done */
void h3_theater_update(void);
/* (director.c) the Theater's camera for that local player, after the game's own director has run (the game's
director state stays the recorded one: it moves where a local player's shots start). TRUE: it set the camera */
boolean h3_theater_camera(short local_player_index, struct observer_command const *game_command);
/* (hud.c) the Theater's HUD drawn in the game's HUD's place: TRUE when it drew */
int h3_theater_hud_draw(short local_player_index);
/* (render_objects.c) the unit whose eyes the view is: not drawn; NONE none */
long h3_theater_first_person_unit(short local_player_index);
/* (render_objects.c) whether the object is the Theater's view's eyes (not drawn); the local player's own unit let go
of (NONE) when the view is not his eyes */
boolean h3_theater_hides(long object_index, short local_player_index, long *own_unit_index);
/* (render_objects.c) no first-person weapon drawn: the Theater's view is not the watched player's eyes */
boolean h3_theater_hides_first_person_weapon(short local_player_index);
/* (first_person_weapons.c) the unit whose eyes the view is when he is not the local player: his weapon and arms are
drawn from a draw-only state of the view's own (the local player's stays the film's: it moves where his shots start);
NONE none */
long h3_theater_first_person_view_unit(void);
/* (h3_hud_waypoints.c) every player's name over his head, not just the teammates' */
boolean h3_theater_names_all(void);
/* (h3_pause.c) START in a film: the Theater's control pad, not the pause menu. TRUE when it took it */
boolean h3_theater_start_pressed(void);

/* ---------- what the Theater shows (drawn by h3_forge_ui.c's h3_theater_ui.inc from the level's own screens) */

#define H3_THEATER_ROWS 10

struct h3_theater_view
{
	/* the film: ticks played, its length, the first shown (a clip's start), the speed (0 paused), and its state */
	long tick, length, first_tick;
	float speed;
	boolean seeking, at_end, out_of_sync;
	/* Halo 3's marks (every 300 ticks), and a clip: 0 none, 2 being recorded from its start */
	long mark_ticks;
	short clip_state;
	long clip_start;
	/* the control pad: open, its rows (play, pause, replay, skip_back, skip_forward, start_recording, set_end,
	take_screenshot, exit: Halo 3's pad's elements that are not disabled) and the focused one; the exit's question
	(answer 0 yes) */
	boolean pad_open;
	short row_count, focus;
	char rows[H3_THEATER_ROWS][24];
	boolean asking_exit;
	short answer;
	/* the watched player's name ("" the free camera) and the camera's name */
	wchar_t watched[16];
	char camera[24];
	/* a line said for a while ("" none) */
	char note[96];
};

/* (h3_forge_ui.c) the film bar and the control pad drawn from the level's own tags, ui\chud\saved_film and
ui\halox\director\saved_film_control_pad: FALSE when they can't be, or with HALO_H3_THEATER_MAP_UI=0 (the Theater draws
its plain ones) */
boolean h3_theater_ui_bar_draw(struct h3_theater_view const *view);
boolean h3_theater_ui_pad_draw(struct h3_theater_view const *view);

#endif
