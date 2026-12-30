/*
H2_WORKSHOP_JOIN.C

(port) Halo 2 and Halo 3: a join's Workshop map got from Steam
(h2_workshop_join.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "cseries.h"
#include "halo2_mode.h"
#include "../../include/halo_port_features.h"
#include "h2_workshop_join.h"
#include "h2_workshop_maps.h"
#include "../../src/workshop_browser.h"
#include "../../src/delta_services/delta_content.h"
#if defined(HALO_GAME_BROWSER)
#include "../direct_join.h"
#include "../../src/p2p.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_MCC) && !HALO_MCC
/* (a build without MCC's maps, a console's: no Workshop, nothing offered) */
int h2_workshop_join_offer(char const *map_name, unsigned long ipv4, unsigned short port)
{
	(void)map_name, (void)ipv4, (void)port;
	return 0;
}

void h2_workshop_join_update(void)
{
}

int h2_workshop_join_busy(void)
{
	return 0;
}
#else

void platform_log(const char *format, ...);
unsigned long system_milliseconds(void);
long config_integer(const char *name);
int config_boolean(const char *name);
const char *config_string(const char *name);
boolean halo2_mode_join_invite(char const *link, int open);
/* (the front ends' dialogs: h2_menu.c's choice dialog, h3_menu.c's) */
int h2_menu_choice_open(char const *title, char const *message, char const *const *words, int count);
int h2_menu_choice_answer(void);
void h2_menu_choice_text(char const *message);
void h2_menu_choice_close(void);
int h3_menu_choice_open(char const *title, char const *message, char const *const *words, int count);
int h3_menu_choice_answer(void);
void h3_menu_choice_text(char const *message);
void h3_menu_choice_close(void);
/* (Halo 3 on files without its front end's mainmenu.map, MCC's: the basic front end, h3_menu_basic.c) */
int h3_menu_basic_choice_open(char const *title, char const *message, char const *const *words, int count);
int h3_menu_basic_choice_answer(void);
void h3_menu_basic_choice_text(char const *message);
void h3_menu_basic_choice_close(void);
boolean h3_menu_basic_shown(void);
#if defined(HALO_GAME_BROWSER)
void h2_menu_join_from_outside(int system_link);
#endif

/* ---------- constants */

/* (ui_widget.c, the port's) the error queued for the main menu taken off it: NONE when none was */
short ui_widget_port_take_main_menu_error(void);
void display_error_when_main_menu_loaded(short error_code);

enum
{
	/* the dialog's answers */
	ANSWER_NONE = -1,
	/* (ui_widget.h's _error_network_failed_to_join_game, as h3_host_migration.c's H3HM_ERROR_FAILED_TO_JOIN) */
	ERROR_FAILED_TO_JOIN = 7,
	/* Steam's answer waited for this long at most (its own request times out first) */
	CHECK_WAIT = 30000,
	/* the dialog's line kept this fresh while the item downloads */
	PROGRESS_INTERVAL = 250,
	/* the join again tried this long (the front end's menu loading again first) */
	REJOIN_WAIT = 20000,
};

enum workshop_join_step
{
	_step_idle = 0,
	/* Steam asked about the item */
	_step_checking,
	/* the player asked */
	_step_asking,
	/* the item downloading */
	_step_getting,
	/* in place: the game joined again */
	_step_rejoining,
	/* (Halo 2) why it ended, in the choice dialog */
	_step_telling,
};

#define DIALOG_TITLE "WORKSHOP MAP"
#define NOT_HERE "This game's map is from MCC's Steam Workshop."

/* ---------- globals */

static struct
{
	enum workshop_join_step step;
	int title;
	char id[H2_WORKSHOP_ID_SIZE];
	/* the level, for the log */
	char level[64];
	/* Steam's title for it, once it answers */
	char shown[96];
	long long size;
	/* the host, for the join again: its invite when it was joined by one, else its address */
	char invite[160];
	unsigned long ipv4;
	unsigned short port;
	unsigned long since;
	unsigned long progress_time;
	/* the dialog up (its words as shown) */
	int dialog;
	/* the item got by the last offer: a join again that still can't play its map is told why, never offered it again */
	char got[H2_WORKSHOP_ID_SIZE];
	/* the join left for the offer: the engine's own "failed to join" queued for its main menu, forgotten next pass
	(the front end's dialog says what happens instead) */
	int forget_error;
	/* (Halo 2) the offer's choice dialog was up: why it ends is said in that dialog, with OK (the error dialog opened
	just after it wasn't seen) */
	int asked;
	char told[256];
} wj;

/* ---------- private code */

/* (wj.dialog: 0 none up, 1 Halo 2's choice dialog or Halo 3's front end's dialog, 2 Halo 3's basic front end's) */
static int dialog_open(char const *message, char const *const *words, int count)
{
	if (wj.title != 3)
	{
		if (!h2_menu_choice_open(DIALOG_TITLE, message, words, count))
			return 0;
		wj.asked = 1;
		return 1;
	}
	if (wj.dialog != 2 && h3_menu_choice_open(DIALOG_TITLE, message, words, count))
		return 1;
	return h3_menu_basic_choice_open(DIALOG_TITLE, message, words, count) ? 2 : 0;
}

static int dialog_answer(void)
{
	return wj.title != 3 ? h2_menu_choice_answer() : wj.dialog == 2 ? h3_menu_basic_choice_answer() :
		h3_menu_choice_answer();
}

static void dialog_text(char const *message)
{
	if (wj.title != 3)
		h2_menu_choice_text(message);
	else if (wj.dialog == 2)
		h3_menu_basic_choice_text(message);
	else
		h3_menu_choice_text(message);
}

static void dialog_close(void)
{
	int up = wj.dialog;

	if (!up)
		return;
	wj.dialog = 0;
	if (wj.title != 3)
		h2_menu_choice_close();
	else if (up == 2)
		h3_menu_basic_choice_close();
	else
		h3_menu_choice_close();
}

/* the offer given up: why, said in the front end's own dialog (NULL: nothing more to say) */
static void give_up(char const *why)
{
	dialog_close();
	if (why && why[0])
	{
		platform_log("halo%d: the Workshop map %s not got: %s", wj.title, wj.level, why);
		if (wj.title == 2 && wj.asked)
		{
			snprintf(wj.told, sizeof(wj.told), "%s", why);
			wj.step = _step_telling;
			return;
		}
		halo2_mode_join_refusal_show(why);
	}
	wj.step = _step_idle;
}

#ifndef HALO_RELEASE
/* (tests) a screenshot named NAME: the game's frame (HALO_SCREENSHOT_DIR's NAME_NNNNN.bmp); Halo 3's front ends,
drawn on the overlay, the window as shown (windowNNNNN.bmp), its name in the log */
static void debug_shot(char const *name)
{
	extern char halo_screenshot_name[64];
	void halo_test_screenshot(void);

	if (halo2_mode_game() == 3)
	{
		halo_test_screenshot();
		platform_log("halo3: the Workshop test's screenshot %s: the window", name);
	}
	else
		snprintf(halo_screenshot_name, sizeof(halo_screenshot_name), "%s", name);
}

/* (debug.workshop_join_answer, HALO_WORKSHOP_JOIN_ANSWER: "yes", "always", "no" or "cancel", the dialog answered by
itself after it has shown 4 s, a screenshot of it taken at 3 s (HALO_SCREENSHOT_DIR), for tests. Debug builds only) */
static int debug_answer(char const *shot)
{
	extern char halo_screenshot_name[64];
	static unsigned long up_since;
	static int shot_taken;
	static char last[16];
	char const *answer = config_string("debug.workshop_join_answer");
	unsigned long now = system_milliseconds();

	if (!answer || !answer[0])
		return ANSWER_NONE;
	/* (Halo 3's basic front end comes back a moment after the join is left: its time counts from when it shows) */
	if (strcmp(last, shot) || (wj.dialog == 2 && !h3_menu_basic_shown()))
	{
		snprintf(last, sizeof(last), "%s", shot);
		up_since = now;
		shot_taken = 0;
	}
	if (!shot_taken && now - up_since > 3000 && !halo_screenshot_name[0])
	{
		char name[64];

		snprintf(name, sizeof(name), "wsjoin_h%d_%s", wj.title, shot);
		debug_shot(name);
		shot_taken = 1;
	}
	if (now - up_since < 4000)
		return ANSWER_NONE;
	last[0] = 0;
	if (!strcmp(shot, "getting"))
		return !strcmp(answer, "cancel") ? 0 : ANSWER_NONE;
	return !strcmp(answer, "yes") ? 0 : !strcmp(answer, "always") ? 1 : 2;
}
#else
static int debug_answer(char const *shot)
{
	(void)shot;
	return ANSWER_NONE;
}
#endif

/* the download begun: the game's own Steam download (workshop_join_start) */
static void get_begin(void)
{
	char why[96];

	if (!workshop_join_start(wj.id, why, (int)sizeof(why)))
	{
		char line[192];

		snprintf(line, sizeof(line), "%s wasn't downloaded. %s", wj.shown, why);
		give_up(line);
		return;
	}
	platform_log("halo%d: getting Workshop item %s (\"%s\") from Steam for the game on %s", wj.title, wj.id, wj.shown,
		wj.level);
	wj.step = _step_getting;
	wj.since = system_milliseconds();
	wj.progress_time = 0;
	wj.dialog = 0;
}

/* the question: "Get <title> from the Steam Workshop?" */
static void ask_update(void)
{
	static char const *const words[] = { "YES", "ALWAYS", "NO" };
	char message[256];
	int answer;

	if (wj.size > 0)
		snprintf(message, sizeof(message), "Get %s from the Steam Workshop (%.1f MB)?", wj.shown, (double)wj.size / 1048576.0);
	else
		snprintf(message, sizeof(message), "Get %s from the Steam Workshop?", wj.shown);
	if (!wj.dialog)
	{
		wj.dialog = dialog_open(message, words, 3);
		return;
	}
	answer = dialog_answer();
	if (answer == ANSWER_NONE && (answer = debug_answer("ask")) != ANSWER_NONE)
	{
		platform_log("halo%d: the Workshop question answered by the test: %s", wj.title, words[answer]);
		dialog_close();
	}
	if (answer == ANSWER_NONE)
		return;
	wj.dialog = 0;
	if (answer == 1)
	{
		workshop_join_set_setting(WORKSHOP_JOIN_ALWAYS);
		platform_log("halo%d: Workshop maps when joining: always, from now on", wj.title);
	}
	if (answer == 0 || answer == 1)
		get_begin();
	else
	{
		/* (as Halo 1's NO: the join can't happen, said plainly) */
		snprintf(message, sizeof(message), "You don't have %s, so you can't join this game. You can get it in the Delta "
			"Guide's Workshop.", wj.shown);
		platform_log("halo%d: the player said no", wj.title);
		give_up(message);
	}
}

/* Steam's answer about the item taken in */
static void check_update(void)
{
	char title[sizeof(wj.shown)];
	long long size = 0;
	long limit;
	int state = workshop_join_checked(title, (int)sizeof(title), &size);

	if (state == WORKSHOP_CHECK_ASKING && system_milliseconds() - wj.since < CHECK_WAIT)
		return;
	if (state != WORKSHOP_CHECK_OK)
	{
		char line[192];

		snprintf(line, sizeof(line), "%s %s", NOT_HERE, state == WORKSHOP_CHECK_REFUSED ?
			(wj.title == 3 ? "Steam says it isn't a Halo 3 item." : "Steam says it isn't a Halo 2 item.") :
			state == WORKSHOP_CHECK_HIDDEN ? "It is private or removed." : "Steam didn't answer.");
		give_up(line);
		return;
	}
	snprintf(wj.shown, sizeof(wj.shown), "%s", title[0] ? title : "the map");
	wj.size = size;
	limit = config_integer("network.workshop_downloads_limit_mb");
	/* (ALWAYS: got at once, unless it is over the limit, which asks first) */
	if (workshop_join_setting() == WORKSHOP_JOIN_ALWAYS && size > 0 && limit > 0 &&
		(unsigned long long)size <= ((unsigned long long)limit << 20))
	{
		get_begin();
		return;
	}
	wj.step = _step_asking;
	wj.dialog = 0;
}

/* the download followed, its share in the dialog; CANCEL stops it */
static void get_update(void)
{
	static char const *const words[] = { "CANCEL" };
	unsigned long long done = 0, total = 0;
	unsigned long now = system_milliseconds();
	char why[96], message[256];
	int state = workshop_join_poll(&done, &total, why, (int)sizeof(why));

	if (state == WORKSHOP_JOIN_INSTALLED)
	{
		dialog_close();
		snprintf(wj.got, sizeof(wj.got), "%s", wj.id);
		platform_log("halo%d: Workshop item %s in place: joining the game again", wj.title, wj.id);
		wj.step = _step_rejoining;
		wj.since = now;
		return;
	}
	if (state == WORKSHOP_JOIN_FAILED)
	{
		snprintf(message, sizeof(message), "%s wasn't downloaded. %s", wj.shown, why[0] ? why : "Download failed.");
		give_up(message);
		return;
	}
	if (total > 0)
		snprintf(message, sizeof(message), "Getting %s from the Steam Workshop: %.1f of %.1f MB", wj.shown,
			(double)done / 1048576.0, (double)total / 1048576.0);
	else
		snprintf(message, sizeof(message), "Getting %s from the Steam Workshop...", wj.shown);
	if (!wj.dialog)
	{
		wj.dialog = dialog_open(message, words, 1);
		wj.progress_time = now;
		return;
	}
	if (now - wj.progress_time >= PROGRESS_INTERVAL)
	{
		dialog_text(message);
		wj.progress_time = now;
	}
	if (dialog_answer() != ANSWER_NONE || (total > 0 && done > 0 && debug_answer("getting") != ANSWER_NONE))
	{
		dialog_close();
		workshop_join_cancel();
		platform_log("halo%d: the Workshop download of %s cancelled", wj.title, wj.id);
		snprintf(message, sizeof(message), "%s wasn't downloaded, so you can't join this game.", wj.shown);
		give_up(message);
	}
}

/* (Halo 2) why the offer ended, in the choice dialog it was asked in, until OK */
static void telling_update(void)
{
	static char const *const words[] = { "OK" };

	if (!wj.dialog)
	{
		wj.dialog = dialog_open(wj.told, words, 1);
		/* (the menu not up for it: its error dialog, as a refusal) */
		if (!wj.dialog)
		{
			halo2_mode_join_refusal_show(wj.told);
			wj.step = _step_idle;
		}
		return;
	}
	if (dialog_answer() == ANSWER_NONE && debug_answer("refused") == ANSWER_NONE)
		return;
	dialog_close();
	wj.step = _step_idle;
}

/* the game joined again, by its invite or its address, once the front end lets a join begin */
static void rejoin_update(void)
{
	int begun = 0;

#if defined(HALO_GAME_BROWSER)
	if (wj.invite[0])
		begun = halo2_mode_join_invite(wj.invite, 0);
	else if (direct_join_again(wj.ipv4, wj.port))
	{
		begun = 1;
		/* (Halo 2's menu: the join taken as its own, as the command line's address is) */
		if (wj.title == 2)
			h2_menu_join_from_outside(1);
	}
#endif
	if (begun)
	{
		platform_log("halo%d: the game on %s joined again (%s)", wj.title, wj.level, wj.invite[0] ? "its invite" :
			"its address");
		wj.step = _step_idle;
		return;
	}
	if (system_milliseconds() - wj.since > REJOIN_WAIT)
	{
		char line[192];

		snprintf(line, sizeof(line), "Got %s. Join the game again.", wj.shown);
		give_up(line);
	}
}

/* ---------- public code */

int h2_workshop_join_offer(char const *map_name, unsigned long ipv4, unsigned short port)
{
	struct delta_content_custom host;
	char const *level;
	char id[H2_WORKSHOP_ID_SIZE], stem[H2_WORKSHOP_STEM_SIZE], why[128], line[256];
	int title = halo2_mode_game();

	if (!halo2_mode_active() || (title != 2 && title != 3) || !map_name || !map_name[0])
		return 0;
	level = strrchr(map_name, '\\') ? strrchr(map_name, '\\') + 1 : map_name;
	/* (the item: the host's custom identity's, else its level's <file>@<item id>) */
	if (delta_content_custom_unpack(map_name, &host) && host.workshop_id)
		snprintf(id, sizeof(id), "%llu", host.workshop_id);
	else if (!h2_workshop_level_parse(level, id, stem, sizeof(stem)))
		return 0;
	/* (the last offer's line still up: put away for this one) */
	if (wj.step == _step_telling)
	{
		dialog_close();
		wj.step = _step_idle;
	}
	if (wj.step != _step_idle)
	{
		platform_log("halo%d: the game on %s not joined: a Workshop map is already being got", title, level);
		halo2_mode_join_refusal_show("Another Workshop map is being downloaded.");
		return 1;
	}
	{
		char got[sizeof(wj.got)];

		memcpy(got, wj.got, sizeof(got));
		memset(&wj, 0, sizeof(wj));
		memcpy(wj.got, got, sizeof(got));
	}
	wj.forget_error = 1;
	wj.title = title;
	snprintf(wj.id, sizeof(wj.id), "%s", id);
	snprintf(wj.level, sizeof(wj.level), "%s", level);
	platform_log("halo%d: the game's map %s is Workshop item %s, not here", title, level, id);
	/* (its author asked that it stay in MCC: never offered) */
	if (workshop_browser_opted_out(id))
	{
		give_up("This game's Workshop map can't be played here. Its author asked that it be played only in MCC.");
		return 1;
	}
	/* (got by the last offer, and still not playable: why, never offered again) */
	if (!strcmp(wj.got, id))
	{
		why[0] = 0;
		halo2_mode_refuses_map(map_name, why, (long)sizeof(why));
		snprintf(line, sizeof(line), "%s", why[0] ? why : "This game's Workshop map can't be played here.");
		wj.got[0] = 0;
		give_up(line);
		return 1;
	}
	if (!halo2_mode_workshop_files_mcc())
	{
		snprintf(line, sizeof(line), "%s Halo %d Workshop maps play on Halo %d's MCC files.", NOT_HERE, title, title);
		give_up(line);
		return 1;
	}
	if (workshop_join_setting() == WORKSHOP_JOIN_NEVER)
	{
		snprintf(line, sizeof(line), "%s Get it in the Delta Guide's Workshop, or set MAPS WHEN JOINING to ASK.", NOT_HERE);
		give_up(line);
		return 1;
	}
	/* (Steam is asked only with internet play on: workshop_browser.c's steam_asked) */
	if (!config_boolean("network.online"))
	{
		give_up(NOT_HERE " Turn on Internet Play in Settings to get it from Steam.");
		return 1;
	}
	if (!workshop_join_ready(why, (int)sizeof(why)))
	{
		snprintf(line, sizeof(line), "%s %s", NOT_HERE, why);
		give_up(line);
		return 1;
	}
	/* (the host, for the join again) */
#if defined(HALO_GAME_BROWSER)
	if (!p2p_joined_invite(wj.invite, (int)sizeof(wj.invite)))
		wj.invite[0] = 0;
#endif
	wj.ipv4 = ipv4;
	wj.port = port;
	if (!workshop_join_check(id))
	{
		give_up(NOT_HERE " Steam didn't answer.");
		return 1;
	}
	snprintf(wj.shown, sizeof(wj.shown), "the map");
	wj.step = _step_checking;
	wj.since = system_milliseconds();
	platform_log("halo%d: Steam asked about Workshop item %s", title, id);
	return 1;
}

void h2_workshop_join_update(void)
{
	if (wj.forget_error)
	{
		short error = ui_widget_port_take_main_menu_error();

		wj.forget_error = 0;
		if (error != NONE && error != ERROR_FAILED_TO_JOIN)
			display_error_when_main_menu_loaded(error);
	}

	switch (wj.step)
	{
	case _step_checking: check_update(); break;
	case _step_asking: ask_update(); break;
	case _step_getting: get_update(); break;
	case _step_rejoining: rejoin_update(); break;
	case _step_telling: telling_update(); break;
	default: break;
	}
#ifndef HALO_RELEASE
	/* (tests: a refused join's line in its dialog, its screenshot taken - debug.workshop_join_answer set) */
	{
		extern char halo_screenshot_name[64];
		char const *answer = config_string("debug.workshop_join_answer");
		static char seen[192];
		static unsigned long seen_at;
		static int count;

		if (answer && answer[0] && strcmp(seen, halo2_mode_join_refusal()))
		{
			snprintf(seen, sizeof(seen), "%s", halo2_mode_join_refusal());
			seen_at = seen[0] ? system_milliseconds() | 1 : 0;
		}
		if (seen_at && system_milliseconds() - seen_at > 3000 && !halo_screenshot_name[0])
		{
			char name[64];

			snprintf(name, sizeof(name), "wsjoin_h%d_refused_%d", halo2_mode_game(), count++);
			debug_shot(name);
			seen_at = 0;
		}
	}
#endif
}

int h2_workshop_join_busy(void)
{
	return wj.step != _step_idle;
}
#endif
