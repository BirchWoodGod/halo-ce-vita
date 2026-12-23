/*
H3_HUD_SCOREBOARD.H

Halo 3's scoreboard on a Halo 3 multiplayer level (h3_hud_scoreboard.c): what
the HUD's score display - ui\chud\scoreboard, drawn by h3_hud.c - shows, and
the panel held Back opens, drawn from the screen ui\halox\scoreboard\scoreboard
in place of this engine's.
*/

#ifndef __H3_HUD_SCOREBOARD_H
#define __H3_HUD_SCOREBOARD_H

/* what the score display shows a player */
struct h3_hud_scoreboard_values
{
	boolean teams;
	/* the player's (his team's) score and the best other's, the score to win (0: none) */
	long friendly, enemy, goal;
	boolean enemy_present;
	/* the game's object (a flag, the ball) held by the player's side, by another */
	boolean friendly_holds, enemy_holds;
	/* the two bars' colours (red, green, blue: linear) */
	float friendly_color[3], enemy_color[3];
};

/* whether Halo 3's scoreboard is drawn (HALO_H3_HUD_SCOREBOARD=0: this engine's, as before) */
boolean h3_hud_scoreboard_enabled(void);
/* a local player's scores; FALSE outside a multiplayer game */
boolean h3_hud_scoreboard_values(
	short local_player_index,
	struct h3_hud_scoreboard_values *values);
/* a line of the score display by its string's name ("chud_variant_name": the game type's
name; "chud_time_left": the time left); FALSE: nothing to show */
boolean h3_hud_scoreboard_text(
	char const *name,
	wchar_t *out,
	long size);
/* a line of the HUD in Halo 3's font, its baseline at the canvas's (x, y) - origin -1 from the point, 1 up
to it, 0 about it -, along the helmet's curve; FALSE without the font */
boolean h3_hud_scoreboard_text_draw(
	wchar_t const *text,
	short font,
	float x,
	float y,
	float origin,
	float scale,
	float const *rgb,
	float alpha);
/* (h3_hud.c) the whole HUD's fade, 0..1 (the panel draws its own quads at 1); the old one returned */
float h3_hud_fade_set(float fade);
/* how far the panel held Back shows (0..1): the HUD is faded by the rest */
float h3_hud_scoreboard_panel_shown(void);
/* (game_engine.c) the panel in place of this engine's scoreboard; FALSE: not drawn */
int h3_hud_scoreboard_draw(
	long player_index,
	float alpha);

#endif
