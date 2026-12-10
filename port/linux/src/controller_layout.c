/*
CONTROLLER_LAYOUT.C

The controller's buttons for the game's actions (controller_layout.h).
*/

#include "controller_layout.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* ---------- the layouts */

#define A CONTROLLER_BUTTON_A
#define B CONTROLLER_BUTTON_B
#define X CONTROLLER_BUTTON_X
#define Y CONTROLLER_BUTTON_Y
#define BLACK CONTROLLER_BUTTON_BLACK
#define WHITE CONTROLLER_BUTTON_WHITE
#define LT CONTROLLER_BUTTON_LEFT_TRIGGER
#define RT CONTROLLER_BUTTON_RIGHT_TRIGGER
#define START CONTROLLER_BUTTON_START
#define BACK CONTROLLER_BUTTON_BACK
#define LS CONTROLLER_BUTTON_LEFT_STICK
#define RS CONTROLLER_BUTTON_RIGHT_STICK

/* the presets' layouts, as player_ui.c's set_local_player_controls_from_player_profile
has them (tools/test_controller_layout.py checks the two agree) */
static const unsigned char preset_layouts[CONTROLLER_PRESET_CUSTOM][CONTROLLER_ACTION_COUNT] =
{
	/* jump, switch grenade, action, switch weapon, melee, flashlight, grenade, fire, start, back, crouch, zoom */
	{ A, BLACK, X, Y, B, WHITE, LT, RT, START, BACK, LS, RS },
	{ A, BLACK, X, Y, B, WHITE, RT, LT, START, BACK, LS, RS },
	{ LT, BLACK, X, Y, B, WHITE, A, RT, START, BACK, LS, RS },
	{ A, BLACK, X, Y, LT, WHITE, B, RT, START, BACK, LS, RS },
	{ A, BLACK, X, Y, RS, WHITE, LT, RT, START, BACK, LS, B },
	/* (Bumper Jumper, as Halo: The Master Chief Collection's) */
	{ WHITE, A, B, Y, BLACK, X, LT, RT, START, BACK, LS, RS },
};

static const char *const preset_titles[CONTROLLER_PRESET_COUNT] =
{
	"DEFAULT", "SWAP TRIGGERS", "SWAP A, L TRIGGER", "SWAP B, L TRIGGER", "SWAP B, R STICK", "BUMPER JUMPER",
	"CUSTOM",
};

static const char *const action_keys[CONTROLLER_ACTION_COUNT] =
{
	"jump", "switch_grenade", "action", "switch_weapon", "melee", "flashlight", "throw_grenade", "fire", "pause",
	"scoreboard", "crouch", "zoom",
};

static const char *const action_titles[CONTROLLER_ACTION_COUNT] =
{
	"JUMP", "SWITCH GRENADE", "ACTION / RELOAD", "SWITCH WEAPON", "MELEE", "FLASHLIGHT", "GRENADE", "FIRE", "PAUSE",
	"SCOREBOARD", "CROUCH", "ZOOM",
};

/* the buttons' names in config.toml (and the other names they are read by) */
static const char *const button_keys[CONTROLLER_BUTTON_COUNT] =
{
	"A", "B", "X", "Y", "RB", "LB", "LT", "RT", "Up", "Down", "Left", "Right", "Start", "Back", "LS", "RS",
};

static const struct
{
	const char *name;
	int button;
} button_aliases[] =
{
	{ "Black", BLACK }, { "White", WHITE }, { "R1", BLACK }, { "L1", WHITE }, { "L2", LT }, { "R2", RT },
	{ "L3", LS }, { "R3", RS }, { "Right Bumper", BLACK }, { "Left Bumper", WHITE },
	{ "Left Trigger", LT }, { "Right Trigger", RT }, { "Left Stick", LS }, { "Right Stick", RS },
};

void controller_layout_preset(int preset, const char *custom_text, unsigned char layout[CONTROLLER_ACTION_COUNT])
{
	if (preset == CONTROLLER_PRESET_CUSTOM)
	{
		controller_layout_parse(custom_text ? custom_text : "", layout);
		return;
	}
	if (preset < 0 || preset >= CONTROLLER_PRESET_CUSTOM)
		preset = CONTROLLER_PRESET_DEFAULT;
	memcpy(layout, preset_layouts[preset], CONTROLLER_ACTION_COUNT);
}

int controller_layout_movable_action(int action)
{
	return action >= 0 && action < CONTROLLER_ACTION_COUNT && action != CONTROLLER_ACTION_START &&
		action != CONTROLLER_ACTION_BACK;
}

int controller_layout_movable_button(int button)
{
	return button >= 0 && button < CONTROLLER_BUTTON_COUNT && button != START && button != BACK &&
		(button < CONTROLLER_BUTTON_DPAD_UP || button > CONTROLLER_BUTTON_DPAD_RIGHT);
}

int controller_layout_action_on(const unsigned char layout[CONTROLLER_ACTION_COUNT], int button)
{
	int action;

	for (action = 0; action < CONTROLLER_ACTION_COUNT; action++)
	{
		if (layout[action] == button)
			return action;
	}
	return -1;
}

int controller_layout_assign(unsigned char layout[CONTROLLER_ACTION_COUNT], int action, int button)
{
	int other;

	if (!controller_layout_movable_action(action) || !controller_layout_movable_button(button) ||
		layout[action] == button)
	{
		return -1;
	}
	other = controller_layout_action_on(layout, button);
	if (other >= 0)
		layout[other] = layout[action];
	layout[action] = (unsigned char)button;
	return other;
}

/* a name, ignoring case and the spaces and underscores around and in it */
static int same_name(const char *text, size_t length, const char *name)
{
	size_t index = 0;

	for (; *name; name++)
	{
		if (*name == ' ' || *name == '_')
			continue;
		while (index < length && (text[index] == ' ' || text[index] == '_'))
			index++;
		if (index >= length || tolower((unsigned char)text[index]) != tolower((unsigned char)*name))
			return 0;
		index++;
	}
	while (index < length && (text[index] == ' ' || text[index] == '_'))
		index++;
	return index == length;
}

static int button_named(const char *text, size_t length)
{
	size_t index;

	for (index = 0; index < CONTROLLER_BUTTON_COUNT; index++)
	{
		if (same_name(text, length, button_keys[index]))
			return (int)index;
	}
	for (index = 0; index < sizeof(button_aliases) / sizeof(button_aliases[0]); index++)
	{
		if (same_name(text, length, button_aliases[index].name))
			return button_aliases[index].button;
	}
	return -1;
}

/* custom_text read onto a default (controller_layout_parse's, for Halo's or
Halo 3's) */
static int parse_onto(const unsigned char base[CONTROLLER_ACTION_COUNT], const char *text,
	unsigned char layout[CONTROLLER_ACTION_COUNT])
{
	int taken = 0;

	memcpy(layout, base, CONTROLLER_ACTION_COUNT);
	while (text && *text)
	{
		size_t length = strcspn(text, ",;");
		const char *equals = memchr(text, '=', length);

		if (equals)
		{
			int action, button = button_named(equals + 1, length - (size_t)(equals + 1 - text));

			for (action = 0; action < CONTROLLER_ACTION_COUNT; action++)
			{
				if (same_name(text, (size_t)(equals - text), action_keys[action]))
					break;
			}
			if (action < CONTROLLER_ACTION_COUNT && controller_layout_movable_action(action) &&
				controller_layout_movable_button(button))
			{
				controller_layout_assign(layout, action, button);
				taken++;
			}
		}
		text += length;
		if (*text)
			text++;
	}
	return taken;
}

int controller_layout_parse(const char *text, unsigned char layout[CONTROLLER_ACTION_COUNT])
{
	return parse_onto(preset_layouts[CONTROLLER_PRESET_DEFAULT], text, layout);
}

void controller_layout_format(const unsigned char layout[CONTROLLER_ACTION_COUNT], char *text, size_t size)
{
	size_t used = 0;
	int action;

	if (!size)
		return;
	text[0] = 0;
	for (action = 0; action < CONTROLLER_ACTION_COUNT; action++)
	{
		int written;

		if (!controller_layout_movable_action(action) || layout[action] >= CONTROLLER_BUTTON_COUNT)
			continue;
		written = snprintf(text + used, size - used, "%s%s=%s", used ? ", " : "", action_keys[action],
			button_keys[layout[action]]);
		if (written < 0 || (size_t)written >= size - used)
			break;
		used += (size_t)written;
	}
}

const char *controller_layout_action_title(int action)
{
	return action >= 0 && action < CONTROLLER_ACTION_COUNT ? action_titles[action] : "";
}

const char *controller_layout_preset_title(int preset)
{
	return preset >= 0 && preset < CONTROLLER_PRESET_COUNT ? preset_titles[preset] : preset_titles[0];
}

/* ---------- the controllers' names for their buttons */

/* A, B, X, Y, black (RB), white (LB), LT, RT, the d-pad, Start, Back, LS, RS:
each kind's short names, then its long ones */
static const char *const glyphs[CONTROLLER_KIND_COUNT][2][CONTROLLER_BUTTON_COUNT] =
{
	/* Xbox Series and One */
	{ { "A", "B", "X", "Y", "RB", "LB", "LT", "RT", "Up", "Down", "Left", "Right", "Menu", "View", "LS", "RS" },
	  { "A", "B", "X", "Y", "RB", "LB", "LT", "RT", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Menu",
	    "View", "LS", "RS" } },
	/* Xbox 360 */
	{ { "A", "B", "X", "Y", "RB", "LB", "LT", "RT", "Up", "Down", "Left", "Right", "Start", "Back", "LS", "RS" },
	  { "A", "B", "X", "Y", "RB", "LB", "LT", "RT", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Start",
	    "Back", "LS", "RS" } },
	/* the Duke */
	{ { "A", "B", "X", "Y", "Black", "White", "L", "R", "Up", "Down", "Left", "Right", "Start", "Back", "LS", "RS" },
	  { "A", "B", "X", "Y", "Black", "White", "L trigger", "R trigger", "D-pad up", "D-pad down", "D-pad left",
	    "D-pad right", "Start", "Back", "LS", "RS" } },
	/* Controller S */
	{ { "A", "B", "X", "Y", "Black", "White", "L", "R", "Up", "Down", "Left", "Right", "Start", "Back", "LS", "RS" },
	  { "A", "B", "X", "Y", "Black", "White", "L trigger", "R trigger", "D-pad up", "D-pad down", "D-pad left",
	    "D-pad right", "Start", "Back", "LS", "RS" } },
	/* DualSense */
	{ { "Cross", "Circle", "Square", "Triangle", "R1", "L1", "L2", "R2", "Up", "Down", "Left", "Right", "Options",
	    "Create", "L3", "R3" },
	  { "Cross", "Circle", "Square", "Triangle", "R1", "L1", "L2", "R2", "D-pad up", "D-pad down", "D-pad left",
	    "D-pad right", "Options", "Create", "L3", "R3" } },
	/* DualShock */
	{ { "Cross", "Circle", "Square", "Triangle", "R1", "L1", "L2", "R2", "Up", "Down", "Left", "Right", "Options",
	    "Share", "L3", "R3" },
	  { "Cross", "Circle", "Square", "Triangle", "R1", "L1", "L2", "R2", "D-pad up", "D-pad down", "D-pad left",
	    "D-pad right", "Options", "Share", "L3", "R3" } },
	/* a Switch's (by place: the bottom button is B) */
	{ { "B", "A", "Y", "X", "R", "L", "ZL", "ZR", "Up", "Down", "Left", "Right", "+", "-", "LS", "RS" },
	  { "B", "A", "Y", "X", "R", "L", "ZL", "ZR", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Plus",
	    "Minus", "LS", "RS" } },
	/* the Wii U Pro Controller (as a Switch's) */
	{ { "B", "A", "Y", "X", "R", "L", "ZL", "ZR", "Up", "Down", "Left", "Right", "+", "-", "LS", "RS" },
	  { "B", "A", "Y", "X", "R", "L", "ZL", "ZR", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Plus",
	    "Minus", "LS", "RS" } },
	/* the Steam Deck */
	{ { "A", "B", "X", "Y", "R1", "L1", "L2", "R2", "Up", "Down", "Left", "Right", "Menu", "View", "L3", "R3" },
	  { "A", "B", "X", "Y", "R1", "L1", "L2", "R2", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Menu",
	    "View", "L3", "R3" } },
	/* any other (by the Xbox's names, as SDL maps it) */
	{ { "A", "B", "X", "Y", "RB", "LB", "LT", "RT", "Up", "Down", "Left", "Right", "Start", "Back", "LS", "RS" },
	  { "A", "B", "X", "Y", "RB", "LB", "LT", "RT", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Start",
	    "Back", "LS", "RS" } },
};

static const char *const kind_titles[CONTROLLER_KIND_COUNT] =
{
	"Xbox Wireless Controller", "Xbox 360 Controller", "Xbox Controller (Duke)", "Xbox Controller S", "DualSense",
	"DualShock 4", "Nintendo Switch Pro Controller", "Wii U Pro Controller", "Steam Deck", "Controller",
};

const char *controller_layout_button_name(int kind, int button)
{
	if (kind < 0 || kind >= CONTROLLER_KIND_COUNT)
		kind = CONTROLLER_KIND_GENERIC;
	return button >= 0 && button < CONTROLLER_BUTTON_COUNT ? glyphs[kind][1][button] : "";
}

const char *controller_layout_kind_title(int kind)
{
	return kind >= 0 && kind < CONTROLLER_KIND_COUNT ? kind_titles[kind] : kind_titles[CONTROLLER_KIND_GENERIC];
}

/* whether the name has the word in it, in any case */
static int name_has(const char *name, const char *word)
{
	size_t length = strlen(word);

	for (; name && *name; name++)
	{
		size_t index;

		for (index = 0; index < length && name[index] &&
			tolower((unsigned char)name[index]) == tolower((unsigned char)word[index]); index++)
			;
		if (index == length)
			return 1;
	}
	return 0;
}

int controller_layout_kind(int sdl_type, const char *name)
{
	/* (the names first: an adapter for the Xbox's own pads, a Wii U Pro
	Controller and the Deck report the type of what they act as) */
	if (name_has(name, "steam deck"))
		return CONTROLLER_KIND_STEAM_DECK;
	if (name_has(name, "wii u"))
		return CONTROLLER_KIND_WII_U_PRO;
	if (name_has(name, "duke"))
		return CONTROLLER_KIND_DUKE;
	if (name_has(name, "controller s") || name_has(name, "x-box pad") || name_has(name, "xbox pad"))
		return CONTROLLER_KIND_CONTROLLER_S;
	switch (sdl_type)
	{
	case 1: return CONTROLLER_KIND_XBOX_360;
	case 2: return CONTROLLER_KIND_XBOX;
	case 3:
	case 4: return CONTROLLER_KIND_DUALSHOCK;
	case 5: return CONTROLLER_KIND_DUALSENSE;
	case 6: return CONTROLLER_KIND_SWITCH_PRO;
	default: return CONTROLLER_KIND_GENERIC;
	}
}

/* ---------- each game's own controls (controller_layout.h) */

/* Halo 2's (its disc's five, by the names its BUTTON LAYOUT gives them, the
same five as Halo's; and Bumper Jumper as Halo's) and Halo 3's (its disc's
six, in its BUTTON LAYOUT's order). Halo 3: RB is "Action/Reload Right
Weapon", X "Use Equipment" (this engine's flashlight control, which Halo 3
mode's equipment reads: h3_equipment.c), LB "Reload/Swap Left Weapon" (the
grenades swapped: no dual wielding in this engine). work/h3-controls/notes.md
gives each layout's source; INFERRED there marks a button the disc's
description does not name */
#define HALO3_PRESET_COUNT 6

static const unsigned char halo3_layouts[HALO3_PRESET_COUNT][CONTROLLER_ACTION_COUNT] =
{
	/* jump, switch grenade, action, switch weapon, melee, flashlight (equipment), grenade, fire, start, back, crouch, zoom */
	/* Default */
	{ A, WHITE, BLACK, Y, B, X, LT, RT, START, BACK, LS, RS },
	/* Southpaw: "the left and right controls are flipped" - the disc's picture of it flips the
	triggers alone (LT "Use Right Weapon", RT "Use Left Weapon"; the bumpers as Default's) */
	{ A, WHITE, BLACK, Y, B, X, RT, LT, START, BACK, LS, RS },
	/* Boxer: the left trigger melees, B throws a grenade */
	{ A, WHITE, BLACK, Y, LT, X, B, RT, START, BACK, LS, RS },
	/* Green Thumb: the right stick melees, B zooms */
	{ A, WHITE, BLACK, Y, RS, X, LT, RT, START, BACK, LS, B },
	/* Bumper Jumper: LB jumps, RB melees (the disc's picture); A swaps grenades, B is action/reload
	(INFERRED: the picture's face-button labels are not drawn by this port's menu) */
	{ WHITE, A, B, Y, BLACK, X, LT, RT, START, BACK, LS, RS },
	/* Walkie Talkie: team broadcast on LB; the disc's picture is Default's, and this
	engine's controller has no broadcast control, so the buttons are Default's */
	{ A, WHITE, BLACK, Y, B, X, LT, RT, START, BACK, LS, RS },
};

static const char *const halo3_preset_titles[HALO3_PRESET_COUNT + 1] =
{
	"DEFAULT", "SOUTHPAW", "BOXER", "GREEN THUMB", "BUMPER JUMPER", "WALKIE TALKIE", "CUSTOM",
};

static const char *const halo2_preset_titles[CONTROLLER_PRESET_COUNT] =
{
	"DEFAULT", "SOUTHPAW", "JUMPY", "BOXER", "GREEN THUMB", "BUMPER JUMPER", "CUSTOM",
};

static const char *const halo2_action_titles[CONTROLLER_ACTION_COUNT] =
{
	"JUMP", "SWAP GRENADES", "RELOAD / ACTION", "SWITCH WEAPONS", "MELEE", "FLASHLIGHT", "GRENADE", "FIRE", "PAUSE",
	"SCOREBOARD", "CROUCH", "ZOOM",
};

static const char *const halo3_action_titles[CONTROLLER_ACTION_COUNT] =
{
	"JUMP", "SWAP GRENADES", "ACTION / RELOAD", "SWAP WEAPONS", "MELEE", "USE EQUIPMENT", "GRENADE", "FIRE", "PAUSE",
	"SCOREBOARD", "CROUCH", "ZOOM",
};

static int layout_game = CONTROLLER_GAME_HALO;
static int game_presets_chosen[2];

void (*controller_layout_game_preset_changed)(int game, int preset);

static int known_game(int game)
{
	return game == CONTROLLER_GAME_HALO2 || game == CONTROLLER_GAME_HALO3 ? game : CONTROLLER_GAME_HALO;
}

void controller_layout_set_game(int game)
{
	layout_game = known_game(game);
}

int controller_layout_game(void)
{
	return layout_game;
}

int controller_layout_game_preset_count(int game)
{
	return known_game(game) == CONTROLLER_GAME_HALO3 ? HALO3_PRESET_COUNT + 1 : CONTROLLER_PRESET_COUNT;
}

int controller_layout_game_custom_preset(int game)
{
	return controller_layout_game_preset_count(game) - 1;
}

const char *controller_layout_game_preset_title(int game, int preset)
{
	switch (known_game(game))
	{
	case CONTROLLER_GAME_HALO3:
		return halo3_preset_titles[preset >= 0 && preset <= HALO3_PRESET_COUNT ? preset : 0];
	case CONTROLLER_GAME_HALO2:
		return halo2_preset_titles[preset >= 0 && preset < CONTROLLER_PRESET_COUNT ? preset : 0];
	default:
		return controller_layout_preset_title(preset);
	}
}

int controller_layout_game_preset_named(int game, const char *name)
{
	int preset;

	for (preset = 0; name && preset < controller_layout_game_preset_count(game); preset++)
	{
		const char *title = controller_layout_game_preset_title(game, preset);

		if (same_name(name, strlen(name), title))
			return preset;
		/* ("Walkie-Talkie") */
		if (strchr(name, '-'))
		{
			char spaced[48];
			size_t index;

			snprintf(spaced, sizeof(spaced), "%s", name);
			for (index = 0; spaced[index]; index++)
			{
				if (spaced[index] == '-')
					spaced[index] = ' ';
			}
			if (same_name(spaced, strlen(spaced), title))
				return preset;
		}
	}
	return -1;
}

int controller_layout_game_parse(int game, const char *text, unsigned char layout[CONTROLLER_ACTION_COUNT])
{
	if (known_game(game) != CONTROLLER_GAME_HALO3)
		return controller_layout_parse(text, layout);
	return parse_onto(halo3_layouts[0], text, layout);
}

void controller_layout_game_preset(int game, int preset, const char *custom_text,
	unsigned char layout[CONTROLLER_ACTION_COUNT])
{
	if (known_game(game) != CONTROLLER_GAME_HALO3)
	{
		controller_layout_preset(preset, custom_text, layout);
		return;
	}
	if (preset == HALO3_PRESET_COUNT)
	{
		controller_layout_game_parse(game, custom_text ? custom_text : "", layout);
		return;
	}
	if (preset < 0 || preset > HALO3_PRESET_COUNT)
		preset = 0;
	memcpy(layout, halo3_layouts[preset], CONTROLLER_ACTION_COUNT);
}

const char *controller_layout_game_action_title(int game, int action)
{
	if (action < 0 || action >= CONTROLLER_ACTION_COUNT)
		return "";
	switch (known_game(game))
	{
	case CONTROLLER_GAME_HALO3: return halo3_action_titles[action];
	case CONTROLLER_GAME_HALO2: return halo2_action_titles[action];
	default: return action_titles[action];
	}
}

const char *controller_layout_game_setting(int game, const char *setting)
{
	/* (every one of controls_halo2's and controls_halo3's, port_config.c) */
	static char names[2][48][48];
	static int used[2];
	int slot, index;
	const char *section;

	game = known_game(game);
	if (game == CONTROLLER_GAME_HALO || !setting || strncmp(setting, "controls.", 9))
		return setting;
	slot = game == CONTROLLER_GAME_HALO3;
	section = slot ? "controls_halo3." : "controls_halo2.";
	for (index = 0; index < used[slot]; index++)
	{
		if (!strcmp(names[slot][index] + strlen(section), setting + 9))
			return names[slot][index];
	}
	if (used[slot] >= 48 || strlen(section) + strlen(setting + 9) >= sizeof(names[0][0]))
		return setting;
	snprintf(names[slot][used[slot]], sizeof(names[0][0]), "%s%s", section, setting + 9);
	return names[slot][used[slot]++];
}

void controller_layout_set_game_preset(int game, int preset)
{
	game = known_game(game);
	if (game == CONTROLLER_GAME_HALO)
		return;
	if (preset < 0 || preset >= controller_layout_game_preset_count(game))
		preset = 0;
	game_presets_chosen[game == CONTROLLER_GAME_HALO3] = preset;
}

int controller_layout_game_preset_chosen(int game)
{
	game = known_game(game);
	return game == CONTROLLER_GAME_HALO ? 0 : game_presets_chosen[game == CONTROLLER_GAME_HALO3];
}

int controller_layout_game_buttons(const char *custom_text, unsigned char layout[CONTROLLER_ACTION_COUNT])
{
	if (layout_game == CONTROLLER_GAME_HALO)
		return 0;
	controller_layout_game_preset(layout_game, controller_layout_game_preset_chosen(layout_game), custom_text, layout);
	return 1;
}
