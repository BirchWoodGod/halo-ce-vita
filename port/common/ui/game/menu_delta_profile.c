/*
MENU_DELTA_PROFILE.C

The Chupathingy menus' DELTA PROFILE on the overlay (issue #1935), in place
of chupathingy/delta_profile.xml's widgets while display.menus_engine is
"overlay". The same look: the title, the sections on the left in the Xbox's
list items (those that can't be gone to yet greyed), the panel beside them
with the section chosen, and the prompts (Y=REFRESH, B=BACK, A=SELECT).
What each section says is profile_screen.c's, laid out as the widgets had
it: the overview's Spartan with the name, handle and record beside it and
the recent games under them; CLAN's emblem with its name, tag and motto
beside it and its members under them; the other sections' rows (a label, a
recent game's place, a value at the right).

Profiles' DELTA row opens it (PROFILES comes back after), and Online Games'
Start (back to Online Games after). A on PRIVACY opens its settings page
(menu_screens.c), on another section its dialog (profile_screen.c's: Link
Profile, Open on the Web, the devices, the clan), which takes the input and
is drawn over the screen while it is up. X on COPIES is its dialog too.
The pointer picks a section, a click is A, a right click B, the wheel moves
the choice.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)

#include "cseries.h"
#include "input/input.h"
#include "interface/event_manager.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "saved games/player_profile.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"
#include "halo_profile_screen.h"

#include <stdio.h>
#include <string.h>

boolean pc_menu_delta_profile_close(void);

enum
{
	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,
	SOUND_ERROR = 4,

	OPEN_SETTLE = 300,

	MAXIMUM_SECTIONS = 7,
	MAXIMUM_LINES = 24,
	SLOTS = 16,
	SIDE_LINES = 2,
	STATS = 6,
	COLOR_COUNT = 18,
};

/* the look: delta_profile.xml's places (640 by 480) */
#define ROW_X 51.0f
#define ROW_WIDTH 232.0f
#define ROW_HEIGHT 32.0f
#define ROW_TEXT_X 13.0f
#define ROW_TEXT_Y 5.0f
#define SMALL_SIZE 15.6f
#define PANEL_X 275.0f
#define PANEL_Y 78.0f
#define KIND_X 294.0f
#define KIND_Y 88.0f
#define SPARTAN_X 298.0f
#define SPARTAN_Y 140.0f
#define BESIDE_X 400.0f
#define BESIDE_WIDTH 180.0f
#define CLAN_X 364.0f
#define CLAN_WIDTH 216.0f
#define EMBLEM_X 294.0f
#define EMBLEM_Y 116.0f
#define EMBLEM_SIZE 60.0f
#define SLOT_X 294.0f
#define SLOT_Y 116.0f
#define SLOT_SPACING 17.0f
#define SLOT_WIDTH 286.0f
#define PLACE_X 446.0f
#define VALUE_RIGHT 580.0f
#define PROMPT_Y 418.0f
#define PROMPT_TEXT 20.7f
#define COLOR_TEXT 0x2896FFFF
#define COLOR_WHITE 0xFFFFFFFF
#define COLOR_GREYED 0x57698AFF
#define COLOR_DIM 0x8FA6C7FF
#define COLOR_WARN 0xF0A170FF

#define HEADER "pc\\chupathingy\\delta_profile\\header_delta_profile"
#define PRIVACY_PAGE "pc\\chupathingy\\settings\\delta_privacy_setup_screen"

static float const row_top[MAXIMUM_SECTIONS] = { 78.0f, 108.0f, 138.0f, 168.0f, 198.0f, 242.0f, 272.0f };

static struct
{
	short section;
	float refresh[4], back[4], select[4];
	short pointer_x, pointer_y;
} menu_delta;

static short sections(
	void)
{
	return (short)MIN(profile_screen_section_count(), MAXIMUM_SECTIONS);
}

static void delta_open(
	void)
{
	memset(&menu_delta, 0, sizeof(menu_delta));
}

static void delta_back(
	void)
{
	ui_play_audio_feedback_sound(SOUND_BACK);
	profile_screen_card_emblem(0.0f, 0.0f, 0.0f);
	menu_screens_close();
	/* (opened by Online Games: back there) */
	pc_menu_delta_profile_close();
}

static void delta_choose(
	void)
{
	if (menu_screens_open_time() < OPEN_SETTLE)
		return;
	if (menu_delta.section == PROFILE_SCREEN_SECTION_PRIVACY)
	{
		if (menu_screens_open_in_place_of(PRIVACY_PAGE))
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		return;
	}
	if (!profile_screen_section_open(menu_delta.section) || !profile_screen_section_action(menu_delta.section))
		ui_play_audio_feedback_sound(SOUND_ERROR);
}

static void delta_press(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		delta_choose();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		delta_back();
		break;
	case _gamepad_analog_button_y:
		/* ("port delta profile refresh") */
		profile_screen_refresh();
		break;
	case _gamepad_analog_button_x:
		/* ("port delta profile copies") */
		if (menu_delta.section == 1)
			profile_screen_section_action(1);
		break;
	case _gamepad_binary_button_dpad_up:
	case _gamepad_binary_button_dpad_down:
	{
		short section = (short)(menu_delta.section + (button == _gamepad_binary_button_dpad_up ? -1 : 1));

		if (section >= 0 && section < sections())
		{
			menu_delta.section = section;
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
		break;
	}
	default:
		break;
	}
}

/* each frame before the input: a dialog of profile_screen.c's up takes it */
static boolean delta_process(
	void)
{
	if (!profile_screen_active())
		return FALSE;
	profile_screen_process();
	return TRUE;
}

static boolean inside(
	float const box[4],
	short x,
	short y)
{
	return box[2] > box[0] && x >= box[0] && x < box[2] && y >= box[1] && y < box[3];
}

static short section_at(
	short x,
	short y)
{
	short section;

	if (x < ROW_X || x >= ROW_X + ROW_WIDTH)
		return NONE;
	for (section = 0; section < sections(); section++)
	{
		if (y >= row_top[section] && y < row_top[section] + ROW_HEIGHT)
			return section;
	}
	return NONE;
}

static void delta_pointer(
	struct halo_ui_pointer const *pointer)
{
	short section;

	if (profile_screen_active())
	{
		profile_screen_pointer(pointer);
		return;
	}
	if (pointer->right_clicks)
	{
		delta_back();
		return;
	}
	if (pointer->wheel_steps)
		delta_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch && (pointer->x != menu_delta.pointer_x || pointer->y != menu_delta.pointer_y))
	{
		menu_delta.pointer_x = pointer->x;
		menu_delta.pointer_y = pointer->y;
		section = section_at(pointer->x, pointer->y);
		if (section != NONE && section != menu_delta.section)
		{
			menu_delta.section = section;
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
	}
	if (!pointer->left_clicks)
		return;
	if (inside(menu_delta.refresh, pointer->click_x, pointer->click_y))
		delta_press(_gamepad_analog_button_y);
	else if (inside(menu_delta.back, pointer->click_x, pointer->click_y))
		delta_back();
	else if (inside(menu_delta.select, pointer->click_x, pointer->click_y))
		delta_choose();
	else if ((section = section_at(pointer->click_x, pointer->click_y)) != NONE)
	{
		menu_delta.section = section;
		delta_choose();
	}
}

/* a prompt as the menus' bar has it: the button, then "=WORD"; its place */
static void prompt(
	int glyph,
	char const *word,
	float x,
	float box[4])
{
	float width = ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE, x, PROMPT_Y + 1.0f, COLOR_WHITE) + 2.0f;

	width += ui_overlay_text_glow(UI_FONT_MENU, PROMPT_TEXT, x + width, PROMPT_Y - 1.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		0x2896FF50, "=") - 2.5f;
	width += ui_overlay_text_glow(UI_FONT_MENU, PROMPT_TEXT, x + width, PROMPT_Y - 1.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		0x2896FF50, word);
	box[0] = x - 2.0f;
	box[1] = PROMPT_Y - 4.0f;
	box[2] = x + width + 2.0f;
	box[3] = PROMPT_Y + 20.0f;
}

/* a label and its value: split at the tab (no tab: the label alone) */
static void split(
	char *text,
	char const **label,
	char const **value)
{
	char *tab = strchr(text, '\t');

	*label = text;
	*value = "";
	if (tab)
	{
		*tab = 0;
		*value = tab + 1;
	}
}

static unsigned int style_color(
	short style)
{
	switch (style)
	{
	case _profile_line_dim:
		return COLOR_DIM;
	case _profile_line_warn:
		return COLOR_WARN;
	case _profile_line_text:
	case _profile_line_title:
		return COLOR_WHITE;
	default:
		return COLOR_TEXT;
	}
}

/* text's width in the menus' small font, as the widgets measure it */
static float small_width(
	char const *text)
{
	float width = menu_text_width("ui\\small_ui", text);

	return width > 0.0f ? width : ui_overlay_text_width(UI_FONT_MENU_SMALL, SMALL_SIZE, text);
}

/* a slot of the panel: its label (colored by style), a recent game's
place, and its value at the right */
static void slot_render(
	short slot,
	char const *label,
	char const *place,
	char const *value,
	short style)
{
	float y = SLOT_Y + slot * SLOT_SPACING;

	/* (in the slot's widgets' boxes: line_label_0, line_place_0 and
	line_value_0) */
	menu_text_at(TRUE, SLOT_X, y, SLOT_WIDTH, UI_ALIGN_LEFT, style_color(style), label);
	menu_text_at(TRUE, PLACE_X, y, 80.0f, UI_ALIGN_LEFT, COLOR_WHITE, place);
	menu_text_at(TRUE, VALUE_RIGHT, y, 140.0f, UI_ALIGN_RIGHT, COLOR_WHITE, value);
}

/* the panel's slots from slot on, filled with lines (as the widgets'
"port delta profile update" fills them): a label and its value in one slot,
a recent game's map, place and kills-deaths in theirs, text wider than the
slot broken over as many as it takes */
static void slots_fill(
	short slot,
	struct profile_line *lines,
	short count)
{
	short index;

	for (index = 0; index < count && slot < SLOTS; index++)
	{
		struct profile_line *line = &lines[index];
		char const *label, *value;

		if (line->style == _profile_line_game || line->style == _profile_line_head)
		{
			/* (map, type, place, kills-deaths: the type left out here) */
			char *columns[4] = { line->text, "", "", "" };
			short column;

			for (column = 1; column < 4; column++)
			{
				char *tab = strchr(columns[column - 1], '\t');

				if (!tab)
					break;
				*tab = 0;
				columns[column] = tab + 1;
			}
			slot_render(slot++, columns[0], columns[2], columns[3], line->style);
			continue;
		}
		if (line->style == _profile_line_tile)
			continue;
		split(line->text, &label, &value);
		if (value[0] || small_width(label) <= SLOT_WIDTH)
		{
			slot_render(slot++, label, "", value, line->style);
			continue;
		}
		{
			/* (over as many slots as it takes, broken at spaces) */
			char shown[192];
			char const *text = label;

			while (*text && slot < SLOTS)
			{
				int fit = 0, length = (int)strlen(text), at;

				for (at = 1; at <= length; at++)
				{
					if (text[at] != ' ' && text[at] != 0)
						continue;
					snprintf(shown, sizeof(shown), "%.*s", at, text);
					if (fit && small_width(shown) > SLOT_WIDTH)
						break;
					fit = at;
				}
				if (!fit)
					fit = length;
				snprintf(shown, sizeof(shown), "%.*s", fit, text);
				slot_render(slot++, shown, "", "", line->style);
				text += fit;
				while (*text == ' ')
					text++;
			}
		}
	}
}

static void panel_render(
	void)
{
	struct profile_line lines[MAXIMUM_LINES];
	short section = menu_delta.section;
	short count = profile_screen_panel_lines(section, lines, MAXIMUM_LINES);
	short first = 0, slot = 0, side = 0, stat = 0;
	boolean beside, clan;

	menu_text_at(FALSE, KIND_X, KIND_Y, 400.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		profile_screen_section_name(section));
	/* the overview of a profile: the Spartan; beside it the name, handle,
	badges and record; the recent games under them */
	beside = section == 0 && count > 1 && lines[0].style == _profile_line_title && lines[1].style == _profile_line_sub;
	/* the clan: its emblem, its name, tag and motto beside it, its members
	under them */
	clan = section == PROFILE_SCREEN_SECTION_CLAN && count > 1 && lines[0].style == _profile_line_title &&
		lines[1].style == _profile_line_sub;
	if (clan)
	{
		menu_text_at(FALSE, CLAN_X, SLOT_Y, CLAN_WIDTH, UI_ALIGN_LEFT, COLOR_WHITE, lines[0].text);
		for (first = 1; first < count && (lines[first].style == _profile_line_sub || lines[first].style == _profile_line_badges);
			first++)
		{
			if (side < SIDE_LINES)
			{
				menu_text_at(TRUE, CLAN_X, 142.0f + side * 17.0f, CLAN_WIDTH, UI_ALIGN_LEFT,
					side ? COLOR_WHITE : COLOR_TEXT, lines[first].text);
				side++;
			}
		}
		profile_screen_card_emblem(EMBLEM_X, EMBLEM_Y, EMBLEM_SIZE);
		slot = 4;
	}
	else
		profile_screen_card_emblem(0.0f, 0.0f, 0.0f);
	if (beside)
	{
		if (player_ui_get_active_player_profile_index(0) != NONE)
		{
			struct player_profile active;

			player_ui_get_active_player_profile(0, &active);
			menu_picture_in_widget("ui\\shell\\bitmaps\\colors_sm", (short)PIN(active.primary_color_index, 0, COLOR_COUNT - 1),
				SPARTAN_X, SPARTAN_Y, SPARTAN_X + 112.0f, SPARTAN_Y + 136.0f, COLOR_WHITE);
		}
		menu_text_at(FALSE, BESIDE_X, 124.0f, BESIDE_WIDTH, UI_ALIGN_LEFT, COLOR_WHITE, lines[0].text);
		for (first = 1; first < count && (lines[first].style == _profile_line_sub || lines[first].style == _profile_line_badges ||
			lines[first].style == _profile_line_tile); first++)
		{
			if (lines[first].style == _profile_line_tile)
			{
				char const *label, *value;
				float y = 188.0f + stat * 17.0f;

				if (stat >= STATS)
					continue;
				split(lines[first].text, &label, &value);
				menu_text_at(TRUE, BESIDE_X, y, 100.0f, UI_ALIGN_LEFT, COLOR_TEXT, label);
				menu_text_at(TRUE, BESIDE_X + BESIDE_WIDTH, y, 80.0f, UI_ALIGN_RIGHT, COLOR_WHITE,
					value);
				stat++;
			}
			else if (side < SIDE_LINES)
			{
				menu_text_at(TRUE, BESIDE_X, 150.0f + side * 17.0f, BESIDE_WIDTH, UI_ALIGN_LEFT,
					COLOR_TEXT, lines[first].text);
				side++;
			}
		}
		slot = 11;
	}
	slots_fill(slot, lines + first, (short)(count - first));
}

extern struct menu_screen_class const menu_delta_profile_screen;

static void delta_render(
	void)
{
	short section, pass;

	if (!menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, COLOR_WHITE))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
	menu_picture_in_widget(HEADER, 0, 35.0f, 11.0f, 35.0f + 363.0f, 11.0f + 59.0f, COLOR_WHITE);
	/* (the section chosen drawn after the others and after the panel: its
	frame on top (the rows are 32 high and 30 apart, and the next row covered
	its bottom edge), and its end over the panel's edge, as the widgets join a
	list's chosen item to its panel) */
	for (pass = 0; pass < 2; pass++)
	{
		if (pass == 1)
		{
			menu_picture_in_widget("pc\\bitmaps\\list_field", 0, PANEL_X, PANEL_Y, PANEL_X + 320.0f, PANEL_Y + 362.0f,
				COLOR_WHITE);
			menu_screens_joined_panel_plasma(PANEL_X + 2.0f, PANEL_Y + 2.0f, 310.0f, 318.0f,
				menu_delta.section == 0, FALSE);
		}
		for (section = 0; section < sections(); section++)
		{
			boolean lit = section == menu_delta.section;
			float top = row_top[section];

			if (lit != (pass == 1))
				continue;
			menu_picture_in_widget(section ? "pc\\bitmaps\\list_item_bkd" : "pc\\bitmaps\\list_item_bkd_top",
				lit ? 1 : 0, ROW_X, top, ROW_X + ROW_WIDTH, top + ROW_HEIGHT, COLOR_WHITE);
			if (lit)
				/* (on to the row's end, under the panel's edge: the row's
				picture is drawn over the panel's plasma there) */
				menu_screens_tab_plasma(ROW_X, top, ROW_X + ROW_WIDTH, top + ROW_HEIGHT);
			menu_text_at(FALSE, ROW_X + ROW_TEXT_X, top + ROW_TEXT_Y, ROW_WIDTH - ROW_TEXT_X - 4.0f,
				UI_ALIGN_LEFT, profile_screen_section_open(section) ? COLOR_TEXT : COLOR_GREYED,
				profile_screen_section_name(section));
		}
	}
	panel_render();
	{
		char const *const words[3] = { "refresh", "back", "select" };
		float places[3][4];

		if (menu_screens_prompts(menu_delta_profile_screen.tag_name, words, 3, places))
		{
			memcpy(menu_delta.refresh, places[0], sizeof(places[0]));
			memcpy(menu_delta.back, places[1], sizeof(places[1]));
			memcpy(menu_delta.select, places[2], sizeof(places[2]));
		}
		else
		{
			prompt(UI_BUTTON_Y, "REFRESH", 18.0f, menu_delta.refresh);
			prompt(UI_BUTTON_B, "BACK", 335.0f, menu_delta.back);
			prompt(UI_BUTTON_A, "SELECT", 473.0f, menu_delta.select);
		}
	}
	/* (a dialog of profile_screen.c's over the screen: it was drawn before
	the overlay's screens, so once more over this one) */
	if (profile_screen_active())
		profile_screen_render();
}

struct menu_screen_class const menu_delta_profile_screen =
{
	"pc\\chupathingy\\delta_profile\\screen",
	"delta",
	FALSE,
	delta_open,
	delta_press,
	delta_pointer,
	delta_render,
	NULL,
	delta_process,
};

#endif
