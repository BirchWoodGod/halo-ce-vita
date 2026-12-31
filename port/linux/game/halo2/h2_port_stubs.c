/* H2_PORT_STUBS.C
	(port) Halo 2 mode's stand-ins for what its units call that is held back
	from this first step (PLAN-next lists each), and the counters h2_port.h
	declares. */

#include "cseries.h"
#include <string.h>
#include <stdio.h>
#include "h2_cache.h"

#ifndef HALO_VITA_CONSOLE /* (the Vita's port has its own) */
unsigned long halo_map_generation = 1;
volatile unsigned long halo_settings_generation = 1;
#endif

/* (render_epoch.h) this engine's one game thread */
int halo_thread_index(void)
{
	return 0;
}

/* (Ark's tools/map_validate.c and vita_main.c) a monotonic clock in
microseconds, for the level builder's timings */
/* (the C library's struct timespec: two longs of the host's - 64-bit on the
64-bit builds, whose copies of these units spell long as int) */
#if defined(_WIN32) || defined(CLOCK_MONOTONIC) || defined(HALO_VITA)
/* (Windows: the platform layer's clock_gettime and struct timespec; a C
library whose time.h declares them in strict C too, as bionic's does and
the Vita's) */
#include <time.h>
#define h2_timespec timespec
#define seconds tv_sec
#define nanoseconds tv_nsec
#define H2_CLOCK_MONOTONIC CLOCK_MONOTONIC
#else
struct h2_timespec
{
#ifdef HALO_64BIT
	long long seconds;
	long long nanoseconds;
#else
	long seconds;
	long nanoseconds;
#endif
};
int clock_gettime(int clock, struct h2_timespec *now);
/* (CLOCK_MONOTONIC: 1 on Linux, 6 on macOS; the game's units see no POSIX names) */
#ifdef __APPLE__
#define H2_CLOCK_MONOTONIC 6
#else
#define H2_CLOCK_MONOTONIC 1
#endif
#endif
#ifndef HALO_VITA_CONSOLE /* (the Vita's host has its own) */
unsigned long long vita_host_time_us(void)
{
	struct h2_timespec now;

	if (clock_gettime(H2_CLOCK_MONOTONIC, &now))
		return 0;
	return (unsigned long long)now.seconds * 1000000ULL + (unsigned long long)(now.nanoseconds / 1000);
}
#endif
#ifdef _WIN32
#undef h2_timespec
#undef seconds
#undef nanoseconds
#endif

/* ---------- (Ark's engine) held back from this first step: no answer */

/* (Ark's Forge canvas, forge_canvas.inc: no mode layout here) */
boolean forge_canvas_item_removed(long equipment_index)
{
	(void)equipment_index;
	return FALSE;
}

boolean forge_canvas_item_due(long equipment_index)
{
	(void)equipment_index;
	return FALSE;
}

void forge_canvas_item_made(long equipment_index, long object_index)
{
	(void)equipment_index;
	(void)object_index;
}

/* the folder of player 1's profile (this engine's player profiles: the
one in use - menus_campaign_profile_ensure takes one -, its blam.sav's
folder, a separator last), where Halo 2's campaign progress is kept
(h2_progress.c: campaign_h2.txt); FALSE with no profile in use */
long player_ui_get_active_player_profile_index(short local_player_index);
boolean player_profile_get_enclosing_directory_path(long profile, char *full_path);

boolean game_state_port_profile_directory(char *path)
{
	/* (the last profile found: a level begun after a win - 00a's game_won to
	01a - has no active profile, and its progress (campaign_h2.txt), the
	saved game's discard and its checkpoints found none: the profile the
	run last had stands until another is active) */
	static char last[256];
	long profile_index = player_ui_get_active_player_profile_index(0);
	size_t length;

	path[0] = 0;
	if (profile_index == NONE || !player_profile_get_enclosing_directory_path(profile_index, path) || !path[0])
	{
		path[0] = 0;
		if (!last[0])
			return FALSE;
		strcpy(path, last);
		return TRUE;
	}
	length = strlen(path);
	if (path[length - 1] != '\\' && path[length - 1] != '/' && length + 1 < 256)
		path[length] = '\\', path[length + 1] = 0;
	snprintf(last, sizeof(last), "%s", path);
	return TRUE;
}

int halo2_profile_directory(char *path)
{
	return game_state_port_profile_directory(path);
}

/* ---- Halo 2's campaign save (savegame_h2.bin in the profile's folder)

A Halo 2 campaign level's game is saved as Halo 2 saves it: each checkpoint
also written to the profile (game_state.c's game_state_save, the hook
halo2_checkpoint_to_profile), and Save and Quit's (the pause menu,
h2_menu.c) the last checkpoint's; CAMPAIGN OPTIONS' Resume reads its header
(h2_progress_saved_game) and loads its level, whose start takes it
(main.c's game_state_try_and_load_from_persistent_storage, the header's map
and difficulty this level's). It is its own file beside the Halo CE
campaign's savegame.bin (game_state_xbox.c asks halo2_save_file_name), so
neither campaign's save takes the other's place. A new level begun (New
Campaign, Select Level, the next level after a win) lets it go
(h2_progress_level_begun). */
#include <stdio.h>
#include <stdlib.h>
#include "game/game.h"
#include "tag_files/tag_groups.h"
#include "halo2_mode.h"
void platform_log(char const *format, ...);

static int h2_save_chosen;

/* the folder of the save (the profile's) */
static boolean h2_save_directory(char *path)
{
	return game_state_port_profile_directory(path);
}

static boolean h2_save_campaign_level(void)
{
	extern long global_scenario_index;
	long h2_campaign_level_index(char const *map_name);
	boolean h2_rules_level(void);

	return halo2_mode_active() && global_scenario_index != NONE && h2_rules_level() &&
		h2_campaign_level_index(tag_get_name(global_scenario_index)) != NONE;
}

/* (game_state_xbox.c) the profile's save file in Halo 2 and Halo 3 modes:
never Halo CE's savegame.bin, which a Halo 3 mission's SAVE AND QUIT
(h3_pause.c) and a Halo 2 multiplayer level's header read used to write over
or open. Halo 3's is savegame_h3.bin (ODST's savegame_odst.bin), written by
SAVE AND QUIT and read back when the mission starts again; Halo 2's is
savegame_h2.bin */
char const *halo2_save_file_name(void)
{
	boolean halo3_mode_active(void);
	boolean halo3odst_mode_active(void);

	return halo3odst_mode_active() ? "savegame_odst.bin" : halo3_mode_active() ? "savegame_h3.bin" : "savegame_h2.bin";
}

int halo2_checkpoint_to_profile(int begin)
{
	extern short player_spawn_count;
	static int previous;
	static unsigned long started;
	unsigned long system_milliseconds(void);
	char directory[256];

	if (!begin)
	{
		h2_save_chosen = previous;
		platform_log("h2 save: checkpoint at tick %ld written to the profile's savegame_h2.bin (%lu ms)", (long)game_time_get(),
			system_milliseconds() - started);
		return FALSE;
	}
	/* (one player's campaign, a profile chosen: co-op keeps none, as Save and Quit) */
	if (!h2_save_campaign_level() || player_spawn_count != 1 || !h2_save_directory(directory) ||
		getenv("HALO_H2_NO_CHECKPOINT_SAVE"))
	{
		return FALSE;
	}
	previous = h2_save_chosen;
	h2_save_chosen = 2;
	started = system_milliseconds();
	return TRUE;
}

void game_state_port_discard_h2_save(void)
{
	char path[300];

	if (!h2_save_directory(path) || strlen(path) > 250)
		return;
	strcat(path, "savegame_h2.bin");
	if (remove(path) == 0)
		platform_log("h2 save: the profile's savegame_h2.bin let go");
	else if (getenv("HALO_H2_SAVE_LOG"))
	{
		void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
		char host[1200];

		platform_translate_path(path, host, sizeof(host));
		platform_log("h2 save: %s (%s) not removed", path, host);
	}
}

/* (h2_progress.c) the save the persistent storage calls use: 2 Halo 2's,
else as the level is; the previous choice returned for the caller to put
back */
boolean game_state_set_persistent_storage_custom(boolean custom)
{
	int previous = h2_save_chosen;

	h2_save_chosen = custom == 2 ? 2 : 0;
	return (boolean)previous;
}

/* whether the chosen save's file is there (opening it would make one) */
boolean game_state_persistent_storage_exists(void)
{
	char path[300];
	FILE *file;

	if (!h2_save_directory(path) || strlen(path) > 250)
		return FALSE;
	strcat(path, halo2_save_file_name());
	file = fopen(path, "rb");
	if (!file)
		return FALSE;
	fclose(file);
	return TRUE;
}

#include "../title_profile.h"
#include "../appearance_sync.h"

/* ---- the player's Halo 2 profile: its appearance (the Spartan or Elite,
the armor colors, the emblem - "c0 c1 c2 c3 foreground background flags
model"), Halo 2's fields in the player's one store of each game's profile
(title_profile.c) */

boolean player_profile_emblem_get(long player_profile_index, byte *values)
{
	char text[TITLE_PROFILE_VALUE_LENGTH];
	unsigned int v[8];
	int k;

	if (!title_profile_get(player_profile_index, TITLE_PROFILE_HALO2, "appearance", text, sizeof(text)) ||
		sscanf(text, "%u %u %u %u %u %u %u %u", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) != 8)
	{
		return FALSE;
	}
	for (k = 0; k < 8; k++)
		values[k] = (byte)v[k];
	return TRUE;
}

boolean player_profile_emblem_set(long player_profile_index, byte const *values)
{
	char text[64];

	snprintf(text, sizeof(text), "%u %u %u %u %u %u %u %u", values[0], values[1], values[2], values[3], values[4], values[5],
		values[6], values[7]);
	if (!title_profile_set(player_profile_index, TITLE_PROFILE_HALO2, "appearance", text))
		return FALSE;
	appearance_sync_edited(player_profile_index, TITLE_PROFILE_HALO2);
	return TRUE;
}

/* (Ark's physical_memory_map.c) the large tag cache's relocation bits: this
engine has no large tag cache */
unsigned char *physical_memory_tag_cache_relocation_bits(void)
{
	return NULL;
}

/* (Ark's matrix_math.c) the parent's matrix times an orientation's */
#include "math/matrix_math.h"
void matrix4x3_multiply_orientation(real_matrix4x3 const *parent, real_orientation const *orientation,
	real_matrix4x3 *result)
{
	matrix4x3_from_orientation(result, orientation);
	matrix4x3_multiply(parent, result, result);
}

#if defined(__linux__) && (defined(__GLIBC__) || defined(__BIONIC__))
/* (glibc 2.33's mallinfo2, which the level builder's memory log asks for: the
portable build's glibc 2.31 has only mallinfo, whose counts are int) */
struct h2_port_mallinfo2 { size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
struct h2_port_mallinfo { int arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
extern struct h2_port_mallinfo h2_port_mallinfo(void) __asm__("mallinfo");
struct h2_port_mallinfo2 h2_port_mallinfo2(void) __asm__("mallinfo2");
struct h2_port_mallinfo2 h2_port_mallinfo2(void)
{
	struct h2_port_mallinfo old = h2_port_mallinfo();
	struct h2_port_mallinfo2 info;

	info.arena = (unsigned)old.arena;
	info.ordblks = (unsigned)old.ordblks;
	info.smblks = (unsigned)old.smblks;
	info.hblks = (unsigned)old.hblks;
	info.hblkhd = (unsigned)old.hblkhd;
	info.usmblks = (unsigned)old.usmblks;
	info.fsmblks = (unsigned)old.fsmblks;
	info.uordblks = (unsigned)old.uordblks;
	info.fordblks = (unsigned)old.fordblks;
	info.keepcost = (unsigned)old.keepcost;
	return info;
}
#elif defined(__linux__)
/* (musl, the static server's C library: no mallinfo of any kind; the memory
logs read zero, as on hosts other than Linux) */
struct h2_port_mallinfo2 { size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
struct h2_port_mallinfo2 h2_port_mallinfo2(void) __asm__("mallinfo2");
struct h2_port_mallinfo2 h2_port_mallinfo2(void)
{
	struct h2_port_mallinfo2 info;

	memset(&info, 0, sizeof(info));
	return info;
}
#endif

#ifndef HALO_VITA_CONSOLE /* (the Vita's host has its own) */
/* (Ark's Vita host) pins a builder thread to a core: nothing to do here */
void vita_host_pin_current_thread(int core)
{
	(void)core;
}
#endif

/* (Halo 2's front end, h2_menu.c, offline: halo2_menu_port.h) no online
game to give a code for, list or join */
#include "halo2_menu_port.h"
int h2_menu_offline_code(char *code, int size)
{
	if (code && size > 0)
		code[0] = 0;
	return 0;
}

int h2_menu_offline_zero(void)
{
	return 0;
}

/* (the beta's XBOX LIVE, HALO_H2_BETA_MENU: the game list's Halo 2 games,
this engine's browser.c - those this copy plays as its own title, open to
it - taken once a browse asks for them) */
#include "../../src/browser.h"
#include "titles.h"
static struct
{
	struct browser_game games[BROWSER_MAXIMUM_GAMES];
	int count;
} h2_menu_listed;

void h2_menu_offline_browse(int on)
{
	struct browser_game *games = h2_menu_listed.games;
	int count, k;

	h2_menu_listed.count = 0;
	if (!on)
		return;
	count = browser_get_games(games, BROWSER_MAXIMUM_GAMES);
	for (k = 0; k < count; k++)
	{
		if ((games[k].version & TITLES_CLOSED_VERSION) || !browser_game_shown(&games[k]))
			continue;
		games[h2_menu_listed.count++] = games[k];
	}
}

int h2_menu_offline_entry(int index, struct p2p_lobby_entry *entry)
{
	struct browser_game const *game;
	int c;

	if (index < 0 || index >= h2_menu_listed.count)
		return 0;
	game = &h2_menu_listed.games[index];
	memset(entry, 0, sizeof(*entry));
	snprintf(entry->id, sizeof(entry->id), "%s", game->invite);
	for (c = 0; c < (int)sizeof(entry->name) - 1 && c < BROWSER_NAME_LENGTH && game->name[c]; c++)
		entry->name[c] = game->name[c] >= 32 && game->name[c] < 127 ? (char)game->name[c] : '?';
	/* (its map's file's name: a Halo 2 host lists its scenario's path,
	levels\multi\lockout\lockout, longer than the entry keeps) */
	{
		char const *file = strrchr(game->map, '\\');

		snprintf(entry->map, sizeof(entry->map), "%s", game->map_title[0] ? game->map_title : file ? file + 1 : game->map);
	}
	snprintf(entry->gametype, sizeof(entry->gametype), "%s", game->gametype);
	snprintf(entry->rules, sizeof(entry->rules), "%s", game->joins_locked ? "That game takes no new players now." :
		game->gametype[0] ? game->gametype : "Halo 2");
	snprintf(entry->players_line, sizeof(entry->players_line), "%d of %d players", game->players, game->maximum_players);
	entry->players = game->players;
	entry->maximum = game->maximum_players;
	entry->score_limit = game->score_limit;
	entry->bots = game->bots;
	entry->compatible = !game->joins_locked;
	/* (its files' tag: on either set, joined with this copy's own files, the
	join's own check saying when they can't be - browser.h) */
	snprintf(entry->files, sizeof(entry->files), "%s", browser_files_tag(game->files) ? browser_files_tag(game->files) : "");
	entry->locked = game->locked;
	entry->halo2 = 1;
	entry->engine = game->engine;
	entry->teams = game->teams;
	entry->dedicated = game->hosting == BROWSER_HOSTING_DEDICATED || game->hosting == BROWSER_HOSTING_OFFICIAL;
	entry->ping = game->ping;
	entry->ping_estimated = game->ping_estimated;
	return 1;
}

int h2_menu_offline_status(char *text, int size)
{
	if (text && size > 0)
		snprintf(text, (size_t)size, "Halo 2 mode plays offline and split screen for now");
	return 0;
}

int h2_menu_offline_join(char const *id, char const *password)
{
	(void)password;
	if (!id || !id[0])
		return 0;
	return browser_join(id, 0);
}

/* (Ark's carnage_report.c: its postgame statistics, which this engine
keeps otherwise; Halo 2's own report reads them itself, h2_menu.c
carnage_report_read) */
#include "carnage_report.h"
void carnage_report_log(struct carnage_report const *report, char const *why)
{
	/* (a line a row, said again only when it changes: the loopback tests
	compare the host's and the joiners' lines) */
	static char said[CARNAGE_REPORT_MAXIMUM_ROWS][160];
	static long said_count = -1;
	long k;

	if (report->row_count != said_count)
	{
		said_count = report->row_count;
		platform_log("h2 pcr: %s: %ld rows", why, report->row_count);
	}
	for (k = 0; k < report->row_count && k < CARNAGE_REPORT_MAXIMUM_ROWS; k++)
	{
		struct carnage_report_row const *row = &report->rows[k];
		char line[160];

		snprintf(line, sizeof(line), "%s: score %s (%ld) kills %ld deaths %ld assists %ld best spree %u medals %ld%s",
			row->name, row->score, row->score_value, row->kills, row->deaths, row->assists, (unsigned)row->h2.best_spree,
			row->h2_medal_total, row->h2_known ? "" : " (no medal record)");
		if (strcmp(line, said[k]))
		{
			snprintf(said[k], sizeof(said[k]), "%s", line);
			platform_log("h2 pcr: row %ld: %s", k, line);
		}
	}
}

/* (Ark's port_config.c, as Halo 2's settings screen asks: this engine's
config_set for the run and config_write for config.toml) */
int config_set(const char *name, const char *value);
int config_write(const char *name, const char *value);

int config_set_override(const char *name, const char *text)
{
	return config_set(name, text);
}

int config_write_string(const char *name, const char *value)
{
	return config_write(name, value);
}

int config_write_real(const char *name, double value)
{
	char text[32];

	snprintf(text, sizeof(text), "%g", value);
	return config_write(name, text);
}

/* (Ark's settings panel: its game hub asked for from Halo 2's menu; this
engine's setup screen is the hub - none asked from here yet) */
volatile int halo_hub_request;

/* a profile for a campaign started from Halo 2's menu (Halo 2 keeps a
campaign's levels in the profile): player 1's in use, else the one last
used or the first (player_ui_assign_player1_profile), else a new untitled
one ("New001"), as the PC menus' Settings makes (menu_functions.c's
pc_menu_profile_edit_begin, its edit left at once). FALSE if none */
boolean player_ui_assign_player1_profile(void);
boolean pc_menu_profile_edit_begin(void);
void player_ui_end_editing_profile(void);

#include "saved games/player_profile.h"

void player_profiles_enumerate_available_to_local_player_index(short local_player_index, word *number_of_profiles,
	long *player_profile_indices, boolean include_default_profiles);
void saved_game_file_get_useable_untitled_profile_name(wchar_t *display_name);
long player_profile_new(short local_player_index, wchar_t *name);
void player_ui_set_active_player_profile(short local_player_index, long profile_index, struct player_profile *profile);

/* whether a profile here has that name already */
static boolean profile_name_taken(wchar_t const *name)
{
	long indices[32];
	word count = NUMBEROF(indices), k;

	player_profiles_enumerate_available_to_local_player_index(0, &count, indices, FALSE);
	for (k = 0; k < count; k++)
	{
		struct player_profile profile;
		int c;

		if (!player_profile_get(indices[k], &profile))
			continue;
		for (c = 0; c < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && profile.player_name[c] == name[c] && name[c]; c++)
			;
		if (c < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && profile.player_name[c] == name[c])
			return TRUE;
	}
	return FALSE;
}

/* a new profile's name: the untitled one this engine's menus give ("New001"), from Halo's own strings; in Halo 2 and
Halo 3 mode those are not loaded (their levels are the games' own), and the name came back empty - the profile was made
with no name, which the menus showed as PLAYER, and no second one could be made -: "Player 1", "Player 2", ... the first
not taken */
void halo2_mode_untitled_profile_name(wchar_t *name)
{
	int number;

	saved_game_file_get_useable_untitled_profile_name(name);
	name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1] = 0;
	if (name[0])
		return;
	for (number = 1; number < 100; number++)
	{
		char text[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];
		int c;

		snprintf(text, sizeof(text), "Player %d", number);
		for (c = 0; text[c]; c++)
			name[c] = (wchar_t)text[c];
		name[c] = 0;
		if (!profile_name_taken(name))
			return;
	}
}

void player_ui_remember_player1_profile(boolean save);
void saved_game_file_remember_player1_last_used_profile_directory(char const *directory_path);

/* player 1's profile remembered as the one last played, by its folder as it is now (a renamed profile's folder is a new
one: Halo kept the old, which was gone, and the next start took the first profile instead) */
void halo2_mode_profile_remember(void)
{
	long index = player_ui_get_active_player_profile_index(0);
	char path[300];

	if (index == NONE || !player_profile_get_enclosing_directory_path(index, path) || !path[0])
		return;
	player_ui_remember_player1_profile(FALSE);
	saved_game_file_remember_player1_last_used_profile_directory(path);
}

/* a new profile made with that name and made player 1's (NONE: none could be made) */
long halo2_mode_profile_new(void)
{
	wchar_t name[128];
	long index;
	struct player_profile profile;

	halo2_mode_untitled_profile_name(name);
	index = player_profile_new(0, name);
	if (index != NONE && player_profile_get(index, &profile))
	{
		player_ui_set_active_player_profile(0, index, &profile);
		halo2_mode_profile_remember();
	}
	return index;
}

boolean menus_campaign_profile_ensure(void)
{
	if (player_ui_get_active_player_profile_index(0) != NONE || player_ui_assign_player1_profile())
		return TRUE;
	/* (Halo 2 and Halo 3 mode: one made with a name of its own - Halo's untitled names come from strings their levels do not
	load) */
	if (halo2_mode_profile_new() != NONE)
		return TRUE;
	if (!pc_menu_profile_edit_begin())
		return FALSE;
	player_ui_end_editing_profile();
	return player_ui_get_active_player_profile_index(0) != NONE;
}

/* (Ark's bots.c: no multiplayer bots on this engine yet) */
int bots_machine_is_bot(long machine_index)
{
	(void)machine_index;
	return 0;
}

/* (Ark's test pad: none here - the main menu is ready at once) */
int test_input_main_menu_ready(void)
{
	return 1;
}

/* (Ark's custom_edition_maps.c) a level's title as the menus show it: a Halo
2 map's, Halo 2's own name for it (halo2_mode.c's table), else its file's
name; NULL for none */
char const *halo2_mode_map_title(char const *file);
boolean halo2_mode_custom_map_text(char const *map_name, char *name, long name_size, char *description, long description_size);
char const *custom_edition_maps_level_title(char const *level_name)
{
	static char file[64];
	/* (an MCC Workshop map's, <file>@<item id>: its item's own name, kept for the name asked again each frame) */
	static char workshop_level[64], workshop_title[128];
	static int workshop_named;
	char const *name = level_name;
	char const *separator;
	size_t length;

	if (!level_name || !level_name[0])
		return NULL;
	if ((separator = strrchr(level_name, '\\')) != NULL)
		name = separator + 1;
	if (strchr(name, '@') && strlen(name) < sizeof(workshop_level))
	{
		if (strcmp(workshop_level, name))
		{
			char description[8];

			snprintf(workshop_level, sizeof(workshop_level), "%s", name);
			workshop_named = halo2_mode_custom_map_text(name, workshop_title, (long)sizeof(workshop_title), description,
				(long)sizeof(description)) && workshop_title[0];
		}
		if (workshop_named)
			return workshop_title;
	}
	length = strcspn(name, "@");
	if (length >= sizeof(file))
		length = sizeof(file) - 1;
	memcpy(file, name, length);
	file[length] = 0;
	return halo2_mode_map_title(file);
}


/* (h2_port.h) */
void *h2_window_calloc(unsigned long count, unsigned long size)
{
	unsigned long bytes = count * size;
	void *data;

	if (size && bytes / size != count)
		return NULL;
	data = malloc(bytes ? bytes : 1);
	if (data)
		memset(data, 0, bytes ? bytes : 1);
	return data;
}
