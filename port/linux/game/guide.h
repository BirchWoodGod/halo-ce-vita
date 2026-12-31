/*
GUIDE.H

The Guide (port/common/ui/game/guide.c): a menu of its own, drawn by the port
over whatever is on screen (any of the three menu sets, or a game in
progress), the same in each. The first player opens it and it takes their
input until it closes; the game keeps running under it, and pauses only
where the pause menu would (a game on this machine alone). Desktop and
Android, and a console that asks for it (HALO_CONSOLE_GUIDE); not on the
other consoles yet (HALO_CONSOLE_NO_GUIDE).
*/

#ifndef GUIDE_H
#define GUIDE_H

/* (HALO_GUIDE: halo_console_features.h) */

#ifdef HALO_GUIDE

struct halo_ui_pointer;

/* opened (on its first section, or where it was last) or closed; closing
gives the input back to what was under it */
void guide_open(void);
void guide_close(void);
/* opened on PARTY (the menus' DELTA rows) */
void guide_open_party(void);
/* opened on FRIENDS, where a player who isn't signed in signs in */
void guide_open_friends(void);
/* whether this copy is signed in to Delta */
boolean guide_signed_in(void);
/* the Guide opened on WORKSHOP (back from its search's on-screen keyboard) */
void guide_open_workshop(void);
/* the Guide opened on SETTINGS, on the row of that config key */
void guide_open_setting(char const *key);
/* opened on the About screen (the menus' ABOUT rows): B closes it */
void guide_about_open(void);
boolean guide_active(void);
/* the key its prompts show (controls.delta's; on a Mac the backslash key,
not the F3 macOS takes) */
void guide_key_shown(char *key, int size);

/* each frame from the menus (ui_widget.c's process_ui_widgets), whether a
menu is up: what opens or closes it, and its toasts' time */
void guide_update(boolean menu_open);
/* while it is open, instead of the menus: its input */
void guide_process(void);
/* the menus' pointer while it is open */
void guide_pointer(struct halo_ui_pointer const *pointer);
/* each frame, after the menus and the screens of code (the first player's
render): the Guide, or a toast */
void guide_render(void);
/* the ui.map's plasma map handed to the overlay (ui_overlay_plasma_source)
once it is in the texture cache: the Chupathingy menus on the overlay draw
their plasma from it too (menu_screens.c) */
void guide_plasma_look(void);

/* while it is open: the first player's controls are the Guide's
(player_control.c gives their player none) */
boolean guide_takes_player(void);

/* a toast: a short line at the bottom of the screen for a few seconds,
quiet, never over a game unless delta.notify_in_game is on (the Guide's
own: a new invite or friend request, a friend online with
delta.notify_online) */
void guide_toast(char const *title, char const *line);

/* the pause menu's DELTA with what waits in it (invites, friend
requests): "DELTA 2" for the text of its string list; else NULL */
wchar_t const *guide_pause_label(long string_list_tag);

/* ---------- matchmaking for the Multiplayer menu's FIND GAME

PARTY's FIND GAME, its search and its join, for the menus' own FIND GAME
(the Multiplayer menu's row: ui_widget.c; its screen: menu_find_game.c).
One search: what the menus start, cancel or join is PARTY's, and the
other way round. */

/* whether FIND GAME can open now, else why not */
enum
{
	/* the playlists to pick from */
	_guide_match_open,
	/* a search, or a game found: shown, CANCEL the leader's */
	_guide_match_busy,
	/* no playlists heard: the site's matchmaking isn't answering */
	_guide_match_not_answering,
	/* in a party, not its leader: the leader searches */
	_guide_match_leader_searches,
	/* the site answered, but none of its playlists is for this copy's
	files (Halo 2 on the Xbox's, Halo 3 on the Xbox 360's, before their
	playlists are on) */
	_guide_match_no_playlists,
};
short guide_match_access(void);
/* the screen opened: the map sets found again, the playlists asked for */
void guide_match_refresh(void);
short guide_match_playlist_count(void);
/* a playlist's name, and what shows beside it ("7 searching", or why it
can't be searched: "Party too big", "Missing maps"); TRUE when it can be
searched */
boolean guide_match_playlist(short index, char *name, int name_size, char *value, int value_size);
/* a playlist's ID ("h2_rumble_pit"), "" past the last */
void guide_match_playlist_id(short index, char *id, int size);
/* A on a playlist: searched (FALSE: not, its reason in the message) */
boolean guide_match_search(short index);
/* whether this copy can cancel the search (searching, and it leads) */
boolean guide_match_can_cancel(void);
boolean guide_match_cancel(void);
/* whether the game this copy is in is a match's, joined for its search (its host closes it after the game: no error) */
boolean guide_match_in_game(void);
/* the search's lines, as PARTY shows them: the first its heading
(SEARCHING, GAME FOUND, or No game found alone), then its lines; how many */
enum
{
	GUIDE_MATCH_LINE_SIZE = 96,
	GUIDE_MATCH_MAXIMUM_LINES = 5,
};
short guide_match_status(char lines[][GUIDE_MATCH_LINE_SIZE], short maximum);
/* "Sending" while an action is out, else the last refusal for a few
seconds, else "" */
char const *guide_match_message(void);
/* whether the game found is being joined (FIND GAME's screen goes for
the join's) */
boolean guide_match_joining(void);
/* the game found (its map's and game type's names as the site gives
them: "lockout", "slayer"), and whether it was joined: TRUE while a game
is found */
boolean guide_match_found(char *map, int map_size, char *game_type, int game_type_size, boolean *joined);
/* the game found starts with the battle rifle (Halo 2, Halo 3: the match's "loadout") */
boolean guide_match_battle_rifles(void);
/* a playlist's size: teams (0 free for all), the fewest and most
players, the largest party it takes; FALSE past the last */
boolean guide_match_playlist_size(short index, int *teams, int *minimum, int *maximum, int *largest_party);
/* (Halo 2's hopper rules) a playlist's level for this copy's player (1 to
50 as shown, 0 none yet), the access level it needs (0 to 7) and whether
it is listed to everyone anyway; FALSE past the last */
boolean guide_match_playlist_levels(short index, int *level, int *required_level, boolean *always_listed);
/* whether this profile is busy on another of its machines (searching, in a
match or a party there: the site's seat for one profile on two machines),
so this one can't search until it's done */
boolean guide_match_elsewhere(void);
/* the search under way: its playlist's ID, its seconds, the players
searching, whether a server is being looked for; FALSE when none is on
(no game found last time: no_game TRUE) */
boolean guide_match_searching(char *playlist, int size, int *seconds, int *searching, boolean *looking, boolean *no_game);
/* FIND GAME's link (halo://find/<playlist>, browser.c holds it), taken: 1
with its playlist's ID in key, -1 for one that didn't read, 0 for none */
short guide_match_take_link(char *key, int size);
/* the index of the playlist of that ID among guide_match_playlist's, or
NONE (not listed, or not playable on this copy) */
short guide_match_playlist_find(char const *id);

#endif

#endif
