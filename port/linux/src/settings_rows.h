/*
SETTINGS_ROWS.H

The settings rows the setup screen's Settings (launcher.c) and the Guide's
SETTINGS (port/linux/game/guide.c) share: each a config.toml key, its label,
its values and how a step changes it, so that the same setting reads and
changes the same way wherever it shows (settings_rows.c). The rows are drawn
with ui_style_setting (ui_overlay_style.c).

Plain types only: the game's units and the platform's both call it.
*/

#ifndef __SETTINGS_ROWS_H
#define __SETTINGS_ROWS_H

#include "launcher.h"

/* the Guide's SETTINGS has ALL, the setup screen's list of every setting,
where there is no setup screen to hold it: Android's (launcher.h) */
#if defined(HALO_ANDROID) && !defined(HALO_LAUNCHER)
#define SETTINGS_ALL_IN_GUIDE 1
#endif

/* (settings_rows.c) the bots' playlist's row and key, for the builds that
have it (HALO_MPBOTS_PLAYLIST: port/linux/game/mpbots_playlist.inc), after
BOT ROUTES */
#ifdef HALO_MPBOTS_PLAYLIST
#define SETTINGS_ROWS_MPBOTS_PLAYLIST { _in_network | _in_guide, "BOT PLAYLIST", "mpbots.playlist", _kind_words, NULL, NULL, 0, 0 },
#define SETTINGS_LINES_MPBOTS_PLAYLIST "mpbots.playlist",
#else
#define SETTINGS_ROWS_MPBOTS_PLAYLIST
#define SETTINGS_LINES_MPBOTS_PLAYLIST
#endif

/* where a row shows: the setup screen's tabs, and the Guide's SETTINGS */
enum
{
	SETTINGS_GROUP_DISPLAY,
	SETTINGS_GROUP_AUDIO,
	SETTINGS_GROUP_NETWORK,
	SETTINGS_GROUP_UPDATES,
	SETTINGS_GROUP_GUIDE,
	/* (the Guide's MODERN LIGHTING page,
	which its SETTINGS row of that name opens) */
	SETTINGS_GROUP_LIGHTING,

	NUMBER_OF_SETTINGS_GROUPS
};

struct settings_row;

/* a group's row at index (in this build: rows whose key it has not are
left out); NULL past the last */
const struct settings_row *settings_row_at(int group, int index);
/* a group's rows (settings_row_at's count) */
int settings_row_count(int group);
const char *settings_row_label(const struct settings_row *row);
const char *settings_row_key(const struct settings_row *row);
/* whether a change takes a restart to show (the setup screen's NEEDS A
RESTART) */
int settings_row_restart(const struct settings_row *row);
/* whether a change takes a restart to show once the game is running (the
Guide's NEEDS A RESTART): settings_row_restart's, and the settings the
game reads as it starts (clips), which the setup screen sets in time */
int settings_row_restart_in_game(const struct settings_row *row);
/* its value, as the row shows it ("ON", "BORDERLESS", "1920x1080") */
void settings_row_value(const struct settings_row *row, char *text, int size);
/* the next value (step 1) or the one before (-1), written to config.toml;
what shows at once (the window's mode and size) is applied */
void settings_row_change(const struct settings_row *row, int step);
/* a line to show under the rows while this one is chosen (why it can't be
on here: RAY TRACING: NO RAY TRACING ON THIS GPU), or NULL */
const char *settings_row_note(const struct settings_row *row);
/* back to the default (the PRESET row: every setting it sets too) */
void settings_row_reset(const struct settings_row *row);

/* whether the row shows its value between arrows (0: a row that opens
something, STEAM ACCOUNT and WORKSHOP FOLDER) */
/* whether a row can't be changed now (its value says UNAVAILABLE, and
settings_row_note why): shown without its arrows */
int settings_row_unavailable(const struct settings_row *row);
int settings_row_arrows(const struct settings_row *row);
/* what WORKSHOP FOLDER does when changed (the Guide: the folder picker) */
void settings_rows_set_folder_action(void (*action)(void));
/* what the STEAM row does when changed (the Guide: its Workshop's link row); unset, the row is hidden */
void settings_rows_set_steam_link_action(void (*action)(void));
/* whether the Guide has WORKSHOP (MCC on this computer): WORKSHOP MAPS shows
in its SETTINGS only then (guide_workshop.c, each frame) */
void settings_rows_set_workshop_offered(int offered);

/* ---------- the setup screen's ALL (launcher.c): each setting of
port_config.c's table that no other place of the setup screen has a row of,
by section, in the table's order. Where the Guide has it
(SETTINGS_ALL_IN_GUIDE): each setting no other page of the Guide's SETTINGS
has a row of, the rows of the menus' settings pages among them */

/* why ALL leaves a setting of this build out ("home: ..." where another
place of the setup screen has it), or NULL for one it lists */
const char *settings_all_reason(const char *key);
/* whether ALL lists it now (one it lists, its row shown now: HDR's
EXPOSURE only with HDR on) */
int settings_all_listed(const char *key);
/* its row: the label, the help line (or NULL) and the value shown */
const char *settings_all_label(const char *key);
const char *settings_all_help(const char *key);
void settings_all_value(const char *key, char *text, int size);
/* the next value (step 1) or the one before (-1), written to config.toml
as a page of the menus writes it; nonzero if written */
int settings_all_change(const char *key, int step);
/* back to the default (Y) */
void settings_all_reset(const char *key);
#ifdef SETTINGS_ROWS_TEST
/* (the test's) ALL's own values of a key, "a|b|c", or "" */
void settings_all_value_list(const char *key, char *text, int size);
#endif
/* a section's name on ALL ("DISPLAY", "BOTS") */
void settings_all_section_name(const char *section, char *text, int size);

/* ---------- the Guide's SETTINGS pages (guide.c), which the setup
screen's Settings follows too (launcher.c: a tab for each but ABOUT) */

enum
{
	SETTINGS_PAGE_DISPLAY,
	SETTINGS_PAGE_SOUND,
	SETTINGS_PAGE_GAME,
	/* (the mods' switches: Chimera's scripts, the mods folder, OpenSauce's
	looks) */
	SETTINGS_PAGE_MODS,
	SETTINGS_PAGE_GUIDE,
#ifdef SETTINGS_ALL_IN_GUIDE
	/* (ALL: its lines are the Guide's own, from settings_all_*; the page's
	are none) */
	SETTINGS_PAGE_ALL,
#endif
	SETTINGS_PAGE_ABOUT,
	/* (the Shadowrun prototype's mode's: shown only with it loaded,
	settings_page_count) */
	SETTINGS_PAGE_SHADOWRUN,
	NUMBER_OF_SETTINGS_PAGES,

	/* the page a row no page lists goes on, at its end */
	SETTINGS_PAGE_OTHER = SETTINGS_PAGE_GAME,
};

/* the pages' names, in order ("DISPLAY", ...) */
const char *const *settings_page_names(void);
/* the pages shown: all but SHADOWRUN outside Shadowrun mode */
int settings_page_count(void);
/* a page's lines, NULL ended: "#" and a caption that heads a block, "="
and a line of information (=version, =platform), else a row by its key (a
setting's config.toml key, or one of the Guide's own: "@devices", "@link",
"@logs0", "@logs1", "@setup", "@about") */
const char *const *settings_page_lines(int page);
/* the page that lists key, or -1 for none */
int settings_key_page(const char *key);
/* the row of a key in any group, as this build shows it (settings_row_at's
rule), or NULL */
const struct settings_row *settings_row_for_key(const char *key);

/* ---------- the Chupathingy menus' settings pages (menu_screens.c), whose
values are chosen one by one and written together when the page is
accepted, as the pages of widgets had them */

/* the row's help line ("Smooth jagged edges."), or NULL */
const char *settings_row_help(const struct settings_row *row);
/* its values: their count (0 for a row that opens something when changed:
STEAM ACCOUNT, WORKSHOP FOLDER; a preset's end with CUSTOM, which keeps the
settings as they are), one's value and name, the index of config.toml's
(-1: none of them) and of the default's */
int settings_row_choice_count(const struct settings_row *row);
void settings_row_choice(const struct settings_row *row, int index, char *value, int value_size, char *name,
	int name_size);
int settings_row_choice_now(const struct settings_row *row);
int settings_row_choice_default(const struct settings_row *row);
/* the value at index written to config.toml (a preset's sets its settings
again, even where the row shows it already; nothing applied: the window's
mode and size are the caller's, platform_display_apply); nonzero if it was
written */
int settings_row_choose(const struct settings_row *row, int index);
/* whether the row is a preset's (PRESET, LIGHTING): its value picked is
written, its default too (settings_row_choose), never reset */
int settings_row_preset(const struct settings_row *row);
/* the order a page's values are written in: PRESET (0), then LIGHTING (1),
then the rest (2), so that a setting a preset sets keeps the value picked
with it */
int settings_row_write_order(const struct settings_row *row);
/* a page's value accepted: the default set back to following it where it
came from DEFAULTS (defaulted), or for a row not a preset's or HDR's; else
settings_row_choose. 1 written, 2 reset, 0 not written */
int settings_row_accept(const struct settings_row *row, int index, int defaulted);
/* settings_row_for_key, with RESOLUTION and WINDOW SIZE whatever the
display mode is now (a page shows the one its DISPLAY MODE chosen uses),
and HDR's rows whatever HDR is now */
const struct settings_row *settings_row_for_key_any_mode(const char *key);
/* the HDR row's level a key's row shows from (its choices' index: 1 TONE
MAPPED, 2 HDR DISPLAY), or 0 for a row HDR doesn't hide. HDR's rows show
with HDR on, and an HDR display's only with HDR DISPLAY: a page shows them
as its HDR chosen has it (settings_row_for_key_any_mode gives them) */
int settings_key_hdr_level(const char *key);

#endif
