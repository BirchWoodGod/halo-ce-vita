/* headhunter.h: Headhunter, a mode of King of the Hill (port/linux/game/headhunter.c) */
#ifndef HALO_HEADHUNTER_H
#define HALO_HEADHUNTER_H

#ifdef HALO_GAME_BROWSER

/* the game being played is Headhunter: the mode byte's 4 on the King engine
(source/game/game_modes.c's game_mode_active) */
boolean headhunter_enabled(void);
/* a skull on the ground may be deleted (weapons.c's and objects.c's checks
that a game's objective is not) */
boolean headhunter_can_delete_skull(long object_index);
/* the hills' nav point (game_engine_king.c's markers): Headhunter's the
oddball's skull, ball_blue, where the map's HUD has it; King of the Hill's
crown, crown_blue, otherwise */
char const *headhunter_hill_nav_point(void);

/* ---- the rules, shared with the tests */

/* whether a death drops the dead player's own skull: a kill by an enemy
(not by themselves, a teammate or the map: those drop only the skulls
carried) */
boolean headhunter_own_skull(long killing_player_index, long dead_player_index, boolean friendly_fire);
/* the skulls a dead player drops: those they carried, and their own */
long headhunter_skulls_dropped(long carried, boolean own_skull);
/* the skull objects a drop is made of, and the skulls the first of them is
worth (each later one worth one less, at least) */
short headhunter_drop_objects(long skulls);
long headhunter_drop_object_value(long skulls, short object_count, short object);
/* (the host, King's moving hills, game_engine_king.c) the hills in play
moved to others: Headhunter's chat says so */
void headhunter_hills_moved(void);
/* the skulls each player carries, which the host sends with King's state
(game_engine_king.c), by absolute player index, and a player's as this
machine knows them (a client: the host's last) */
void headhunter_write_carried(byte *counts, long count);
void headhunter_read_carried(byte const *counts, long count);
long headhunter_player_skulls(long player_index);
/* a name over a head with the skulls carried after it, "Guven (4)" (none
carried: the name alone) */
void headhunter_name_with_skulls(long skulls, wchar_t *name, long size);
/* a delivery of this many skulls at once earns a Skullamanjaro */
boolean headhunter_skullamanjaro(long delivered);
/* the chat's lines: a player's skulls carried (said to them alone), a
delivery (team NONE in a free for all; score_to_win 0 for none) */
void headhunter_carried_text(long carried, char *text, long size);
void headhunter_delivery_text(char const *name, long delivered, long team_index, long score, long score_to_win,
	char *text, long size);
void headhunter_skullamanjaro_text(char const *name, long delivered, char *text, long size);

/* ---- King's hooks (source/game/game_engine_king.c): each map's start (any
game), and in Headhunter alone its start, each tick, a pickup asked for,
a death (before King's handler, which says whether the player was on a
hill, and after it), the score strings and the messages of the hill */
void headhunter_initialize_for_new_map(void);
void headhunter_game_starting(void);
void headhunter_update(void);
boolean headhunter_allow_pick_up(long weapon_index);
boolean headhunter_player_killed_before(long dead_player_index);
void headhunter_player_killed_after(long killing_player_index, long dead_player_index, boolean friendly_fire,
	boolean on_hill);
/* a score of King's ticks in skulls, and the scores' name */
wchar_t *headhunter_format_score(long score, wchar_t *string);
wchar_t *headhunter_format_score_name(wchar_t *string);
/* a message of the hill: TRUE when Headhunter has its own (written to the
buffer, or *shown FALSE for none), FALSE for King's */
boolean headhunter_format_message(long player_index, long message, long team_score, wchar_t *buffer,
	long buffer_size, boolean *shown);

#else

/* (a build without the modes layer: never Headhunter) */
#define headhunter_enabled() FALSE
#define headhunter_can_delete_skull(object_index) ((void)(object_index), FALSE)
#define headhunter_hill_nav_point() "crown_blue"
#define headhunter_hills_moved() ((void)0)
#define headhunter_player_skulls(player_index) ((void)(player_index), 0L)
#define headhunter_name_with_skulls(skulls, name, size) ((void)(skulls), (void)(name), (void)(size))
#define headhunter_initialize_for_new_map() ((void)0)

#endif

#endif
