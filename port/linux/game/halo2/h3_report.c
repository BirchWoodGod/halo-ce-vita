/*
H3_REPORT.C

Halo 3's carnage report at a game's end (h3_report.h). Its numbers are the
game's own, read as Halo 2's report reads them (carnage_report_read, a joined
player's the host's); its pages those of Halo 3's whose numbers this engine
has: RESULTS (place, score, the winner), CARNAGE (kills, assists, deaths, K/D
spread), MEDALS (each player's medals and their counts, h3_medals.h, kept as
the report reads its numbers; on a Halo 3 level whose medals are read) and the
game type's own. LB and RB, or left and right (Q and E on a
keyboard), go through them; up and down move a list longer than the screen. A
and B are the game's end's as they were (game_engine.c) and are named along
the bottom.

HALO_H3_REPORT=0: the plain table. HALO_H3_REPORT_TAGS=0: built without
Halo 3's screen. HALO_H3_REPORT_MEDALS=0: no medal page. HALO_H3_REPORT_STEP_MS=n: the next page each n
milliseconds (tests).
*/

#include "cseries.h"
#include "halo2_mode.h"
#include "h3_level.h"
#include "h3_report.h"
#include "h3_medals.h"
#include "h3_sound.h"
#include "h3_appearance.h"
#include "carnage_report.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "input/input.h"
#include "networking/network_game_globals.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#include "tag_files/tag_groups.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean h3_menu_scene(void);

enum
{
	PAGE_RESULTS,
	PAGE_CARNAGE,
	PAGE_MEDALS,
	PAGE_OBJECTIVES,
	NUMBER_OF_PAGES,

	/* (the numbers read again for the game's last ones from the host, then kept: a host goes on to its next game under
	the report) */
	READ_MS = 500,
	SETTLE_MS = 4000,
	/* (not drawn for this long: another game's report the next time) */
	STALE_MS = 1000,
	STICK = 16000,
};

static struct
{
	boolean up;
	unsigned long opened, drawn, read, stepped;
	short page;
	short first;
	boolean held[4];
	struct carnage_report report;
	/* (each row's player's own of the game type, NONE on a team's) */
	short objective[CARNAGE_REPORT_MAXIMUM_ROWS][3];
	/* (each row's player's medals, by the map's list: h3_medals.h; none on a team's) */
	long medal_count;
	unsigned short medals[CARNAGE_REPORT_MAXIMUM_ROWS][H3_MEDALS_MAXIMUM];
} h3_report;

/* ---------- private code */

static void sound_play(char const *name)
{
	long tag = tag_loaded(SOUND_DEFINITION_TAG, name);

	if (tag != NONE)
		scripted_sound_new(tag, NONE, 1.0f);
}

static long report_weight(struct carnage_report const *report)
{
	long k, weight = report->row_count;

	for (k = 0; k < report->row_count; k++)
		weight += report->rows[k].kills + report->rows[k].deaths + report->rows[k].assists + report->rows[k].suicides +
			(report->rows[k].score_value > 0 ? report->rows[k].score_value : 0);
	return weight;
}

static void report_read(void)
{
	static struct carnage_report fresh;
	long k;

	if (!carnage_report_read(&fresh) || (h3_report.up && report_weight(&fresh) < report_weight(&h3_report.report)))
		return;
	h3_report.report = fresh;
	h3_report.medal_count = MIN(h3_medals_count(), H3_MEDALS_MAXIMUM);
	for (k = 0; k < fresh.row_count; k++)
	{
		long m;

		for (m = 0; m < H3_MEDALS_MAXIMUM; m++)
			h3_report.medals[k][m] = m < h3_report.medal_count && !fresh.rows[k].team_row && fresh.rows[k].player_index != NONE ?
				(unsigned short)MIN(h3_medals_player_count(fresh.rows[k].player_index, m), 0xFFFF) : 0;
	}
	for (k = 0; k < fresh.row_count; k++)
	{
		struct player_datum const *player = fresh.rows[k].player_index != NONE ? player_try_and_get(fresh.rows[k].player_index) : NULL;
		short *own = h3_report.objective[k];

		own[0] = own[1] = own[2] = 0;
		if (!player)
			continue;
		switch (fresh.type)
		{
		case game_engine_ctf:
			own[0] = player->statistics.multiplayer_statistics.ctf_statistics.flag_scores;
			own[1] = player->statistics.multiplayer_statistics.ctf_statistics.flag_grabs;
			own[2] = player->statistics.multiplayer_statistics.ctf_statistics.flag_returns;
			break;
		case game_engine_oddball:
			own[1] = player->statistics.multiplayer_statistics.oddball_statistics.kills_as_ball_carrier;
			own[2] = player->statistics.multiplayer_statistics.oddball_statistics.ball_carrier_kills;
			break;
		}
	}
}

static boolean has_objectives(void)
{
	long type = h3_report.report.type;

	return type == game_engine_slayer || type == game_engine_ctf || type == game_engine_oddball;
}

/* (a Halo 3 level's medals counted, the map's list read: h3_medals.h) */
static boolean has_medals(void)
{
	return h3_report.medal_count > 0 && !(getenv("HALO_H3_REPORT_MEDALS") && !atoi(getenv("HALO_H3_REPORT_MEDALS")));
}

static short page_next(short page, short step)
{
	do
		page = (short)((page + step + NUMBER_OF_PAGES) % NUMBER_OF_PAGES);
	while ((page == PAGE_OBJECTIVES && !has_objectives()) || (page == PAGE_MEDALS && !has_medals()));
	return page;
}

/* a row's medals (a team's: its players' together), most first, then by the map's order: at
most room of them; their total */
static short medals_of(long k, short *medals, unsigned short *numbers, short room, long *total)
{
	struct carnage_report const *report = &h3_report.report;
	unsigned long sums[H3_MEDALS_MAXIMUM];
	long m, j, n;

	memset(sums, 0, sizeof(sums));
	for (j = 0; j < report->row_count; j++)
	{
		if (j != k && !(report->rows[k].team_row && !report->rows[j].team_row && report->rows[j].team == report->rows[k].team))
			continue;
		for (m = 0; m < h3_report.medal_count; m++)
			sums[m] += h3_report.medals[j][m];
	}
	*total = 0;
	for (m = 0; m < h3_report.medal_count; m++)
		*total += (long)sums[m];
	for (n = 0; n < room; n++)
	{
		long best = NONE;

		for (m = 0; m < h3_report.medal_count; m++)
			if (sums[m] && (best == NONE || sums[m] > sums[best]))
				best = m;
		if (best == NONE)
			break;
		medals[n] = (short)best;
		numbers[n] = (unsigned short)MIN(sums[best], 0xFFFF);
		sums[best] = 0;
	}
	return (short)n;
}

/* Halo 3's TOP MEDALS: the game's medals earned most (the players' rows' together; a tie the
map's later medal), each with the player who earned most of it (a tie the higher row) */
static void top_medals(struct h3_report_ui_view *view)
{
	struct carnage_report const *report = &h3_report.report;
	unsigned long sums[H3_MEDALS_MAXIMUM];
	long m, k;

	memset(sums, 0, sizeof(sums));
	for (k = 0; k < report->row_count; k++)
		if (!report->rows[k].team_row)
			for (m = 0; m < h3_report.medal_count; m++)
				sums[m] += h3_report.medals[k][m];
	view->top_medal_count = 0;
	while (view->top_medal_count < H3_REPORT_TOP_MEDALS)
	{
		long best = NONE, holder = NONE;

		for (m = 0; m < h3_report.medal_count; m++)
			if (sums[m] && (best == NONE || sums[m] >= sums[best]))
				best = m;
		if (best == NONE)
			break;
		sums[best] = 0;
		for (k = 0; k < report->row_count; k++)
			if (!report->rows[k].team_row && h3_report.medals[k][best] && (holder == NONE || h3_report.medals[k][best] > h3_report.medals[holder][best]))
				holder = k;
		if (holder == NONE)
			continue;
		view->top_medals[view->top_medal_count].medal = (short)best;
		view->top_medals[view->top_medal_count].number = h3_report.medals[holder][best];
		snprintf(view->top_medals[view->top_medal_count].player, sizeof(view->top_medals[0].player), "%s", report->rows[holder].name);
		view->top_medal_count++;
	}
}

static void heading(struct h3_report_ui_view *view, short column, char const *id, char const *words)
{
	view->headings[column] = id;
	view->heading_words[column] = words;
}

static void number(char *out, size_t size, long value)
{
	snprintf(out, size, "%ld", value);
}

static void place_words(char *out, size_t size, long place)
{
	long n = place + 1;

	snprintf(out, size, "%ld%s", n, n % 100 >= 11 && n % 100 <= 13 ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th");
}

static unsigned long row_color(struct carnage_report_row const *row)
{
	/* (the lobby's bars' colours, h3_menu.c: red, blue; the others in their way) */
	static unsigned long const teams[CARNAGE_REPORT_MAXIMUM_TEAMS] = { 0x531D25, 0x1F3C78, 0x7A6A1E, 0x2C5A2C, 0x4B2C6E, 0x7A4318, 0x4E3A28, 0x7A3A5C };
	struct h3_appearance appearance;

	if (row->team >= 0 && row->team < CARNAGE_REPORT_MAXIMUM_TEAMS)
		return teams[row->team];
	if (row->player_index != NONE && player_try_and_get(row->player_index) && h3_appearance_player(row->player_index, &appearance))
		return (unsigned long)appearance.colors[0][0] << 16 | (unsigned long)appearance.colors[0][1] << 8 | appearance.colors[0][2];
	return 0x5E6A73;
}

static void view_make(struct h3_report_ui_view *view)
{
	struct carnage_report const *report = &h3_report.report;
	long k, c;

	memset(view, 0, sizeof(*view));
	view->teams = report->teams;
	switch (h3_report.page)
	{
	case PAGE_RESULTS:
		view->page = "page_results", view->page_words = "RESULTS";
		heading(view, 0, "header_results_place", "PLACE");
		heading(view, 1, "header_results_score", "SCORE");
		view->summary = TRUE;
		break;
	case PAGE_CARNAGE:
		view->page = "page_carnage", view->page_words = "CARNAGE";
		heading(view, 0, "header_carnage_kills", "KILLS");
		heading(view, 1, "header_carnage_assists", "ASSISTS");
		heading(view, 2, "header_carnage_deaths", "DEATHS");
		heading(view, 3, "header_carnage_kdspread", "K/D SPREAD");
		break;
	case PAGE_MEDALS:
		/* (the map's own words for the medals: FIELD STATS' column heading) */
		view->page = "header_fieldstats_medals", view->page_words = "MEDALS";
		view->medals = TRUE;
		break;
	default:
		if (report->type == game_engine_ctf)
		{
			view->page = "page_objectives_ctf", view->page_words = "CTF";
			heading(view, 0, "header_objectives_ctf_captures", "CAPTURES");
			heading(view, 1, "header_objectives_ctf_grabs", "GRABS");
			heading(view, 2, "header_objectives_ctf_returns", "RETURNS");
		}
		else if (report->type == game_engine_oddball)
		{
			view->page = "page_objectives_oddball", view->page_words = "ODDBALL";
			heading(view, 0, "header_objectives_oddball_score", "SCORE");
			heading(view, 1, "header_objectives_oddball_ball_kills", "BALL KILLS");
			heading(view, 2, "header_objectives_oddball_carrier_kills", "CARRIER KILLS");
		}
		else
		{
			view->page = "page_objectives_slayer", view->page_words = "SLAYER";
			heading(view, 0, "header_objectives_slayer_kills", "KILLS");
			heading(view, 1, "header_objectives_slayer_suicides", "SUICIDES");
			heading(view, 2, "header_objectives_slayer_betrayals", "BETRAYALS");
			heading(view, 3, "header_objectives_slayer_score", "SCORE");
		}
		break;
	}
	if (h3_report.first > report->row_count - H3_REPORT_ROWS)
		h3_report.first = (short)(report->row_count - H3_REPORT_ROWS);
	if (h3_report.first < 0)
		h3_report.first = 0;
	view->more_above = h3_report.first > 0;
	view->more_below = h3_report.first + H3_REPORT_ROWS < report->row_count;
	for (k = h3_report.first; k < report->row_count && view->row_count < H3_REPORT_ROWS; k++)
	{
		struct carnage_report_row const *from = &report->rows[k];
		struct h3_report_ui_row *row = &view->rows[view->row_count++];
		struct player_datum const *player = from->player_index != NONE ? player_try_and_get(from->player_index) : NULL;

		row->team_row = from->team_row;
		row->local = from->local && !from->team_row;
		row->quit = from->quit;
		row->color = row_color(from);
		/* (the report's own name: a player's as the game had it when it was read) */
		for (c = 0; from->name[c] && c < (long)NUMBEROF(row->name) - 1; c++)
			row->name[c] = (wchar_t)(unsigned char)from->name[c];
		(void)player;
		switch (h3_report.page)
		{
		case PAGE_RESULTS:
			place_words(row->values[0], sizeof(row->values[0]), from->place);
			snprintf(row->values[1], sizeof(row->values[1]), "%s", from->score);
			break;
		case PAGE_MEDALS:
			row->medal_count = medals_of(k, row->medals, row->medal_numbers, H3_REPORT_MEDALS, &row->medal_total);
			break;
		case PAGE_CARNAGE:
			number(row->values[0], sizeof(row->values[0]), from->kills);
			number(row->values[1], sizeof(row->values[1]), from->assists);
			number(row->values[2], sizeof(row->values[2]), from->deaths);
			snprintf(row->values[3], sizeof(row->values[3]), "%s%ld", from->kills > from->deaths ? "+" : "", from->kills - from->deaths);
			break;
		default:
			if (report->type == game_engine_slayer)
			{
				number(row->values[0], sizeof(row->values[0]), from->kills);
				number(row->values[1], sizeof(row->values[1]), from->suicides);
				number(row->values[2], sizeof(row->values[2]), from->betrayals);
				snprintf(row->values[3], sizeof(row->values[3]), "%s", from->score);
			}
			else
			{
				/* (a team's: its players' together) */
				long own[3] = { 0, 0, 0 }, j;

				for (j = 0; j < report->row_count; j++)
					if (j == k || (from->team_row && !report->rows[j].team_row && report->rows[j].team == from->team))
						for (c = 0; c < 3; c++)
							own[c] += h3_report.objective[j][c];
				for (c = 0; c < 3; c++)
					number(row->values[c], sizeof(row->values[c]), own[c]);
				if (report->type == game_engine_oddball)
					snprintf(row->values[0], sizeof(row->values[0]), "%s", from->score);
			}
			break;
		}
	}
	for (k = 0; k < report->row_count; k++)
		if (report->rows[k].won && report->rows[k].team_row == report->teams)
			snprintf(view->winner, sizeof(view->winner), "%s", report->rows[k].name);
	if (view->summary && has_medals())
		top_medals(view);
	/* (game_engine.c's: A takes the host's players back to the lobby, B leaves the game) */
	if (global_network_game_server_get())
		snprintf(view->accept, sizeof(view->accept), "Continue");
	snprintf(view->back, sizeof(view->back), "Leave Game");
}

static boolean pressed(short input)
{
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
	boolean down = FALSE, result;

	switch (input)
	{
	case 0: down = (pad && (pad->buttons[_gamepad_analog_button_white] || pad->buttons[_gamepad_binary_button_dpad_left] ||
			pad->sticks[_gamepad_stick_left].x < -STICK)) || input_key_is_down(_key_q) || input_key_is_down(_key_left_arrow); break;
	case 1: down = (pad && (pad->buttons[_gamepad_analog_button_black] || pad->buttons[_gamepad_binary_button_dpad_right] ||
			pad->sticks[_gamepad_stick_left].x > STICK)) || input_key_is_down(_key_e) || input_key_is_down(_key_right_arrow); break;
	case 2: down = (pad && (pad->buttons[_gamepad_binary_button_dpad_up] || pad->sticks[_gamepad_stick_left].y > STICK)) ||
			input_key_is_down(_key_up_arrow); break;
	case 3: down = (pad && (pad->buttons[_gamepad_binary_button_dpad_down] || pad->sticks[_gamepad_stick_left].y < -STICK)) ||
			input_key_is_down(_key_down_arrow); break;
	}
	result = down && !h3_report.held[input];
	h3_report.held[input] = down;
	return result;
}

/* ---------- public code */

/* (halo2_mode.c, for chat.c) whether the report is up: its d-pad and
stick move through it */
boolean h3_report_up(void)
{
	return h3_report.up && system_milliseconds() - h3_report.drawn < STALE_MS;
}

boolean dedicated_server_active(void); /* (port/common/server/host/dedicated.c) */

boolean h3_report_wanted(void)
{
	char const *setting = getenv("HALO_H3_REPORT");
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

	if ((setting && !atoi(setting)) || !game_engine_running() || !game_engine_force_single_screen() || !scenario ||
		strncmp(scenario, "h3\\", 3) || h3_menu_scene())
	{
		return FALSE;
	}
	/* (a dedicated server: no screen and no player of its own - the game's
	end is the report's, but its art is never made or drawn: h3_report_draw) */
	if (dedicated_server_active())
		return TRUE;
	return h3_report_ui_available();
}

int h3_report_draw(void)
{
	static struct h3_report_ui_view view;
	unsigned long now = system_milliseconds();
	char const *step = HALO_ENV_TICK("HALO_H3_REPORT_STEP_MS");
	short k, moved = 0;

	if (!h3_report_wanted())
	{
		h3_report.up = FALSE;
		return FALSE;
	}
	if (dedicated_server_active())
		return TRUE;
	if (h3_report.up && now - h3_report.drawn >= STALE_MS)
		h3_report.up = FALSE;
	h3_report.drawn = now;
	if (!h3_report.up)
	{
		memset(&h3_report.report, 0, sizeof(h3_report.report));
		report_read();
		h3_report.up = TRUE;
		h3_report.opened = h3_report.read = h3_report.stepped = now;
		h3_report.page = PAGE_RESULTS;
		h3_report.first = 0;
		/* (what is held as it opens is the game's, not a press here) */
		for (k = 0; k < (short)NUMBEROF(h3_report.held); k++)
			h3_report.held[k] = TRUE;
		platform_log("h3 report: opened: type %ld, %s, %ld rows", h3_report.report.type, h3_report.report.teams ? "teams" : "free for all",
			h3_report.report.row_count);
	}
	else if (now - h3_report.read >= READ_MS && now - h3_report.opened < SETTLE_MS)
	{
		h3_report.read = now;
		report_read();
	}
	if (pressed(0))
		moved = -1;
	if (pressed(1))
		moved = 1;
	if (step && atol(step) > 0 && now - h3_report.stepped >= (unsigned long)atol(step))
		h3_report.stepped = now, moved = 1;
	if (moved)
	{
		h3_report.page = page_next(h3_report.page, moved);
		sound_play(H3_MENU_SOUND_CURSOR_HORIZONTAL);
	}
	if (pressed(2))
		h3_report.first--;
	if (pressed(3))
		h3_report.first++;
	view_make(&view);
	return h3_report_ui_draw(&view);
}
