/*
VITA_CONTROLS.C

The mapping layer between the Vita's controls and the Xbox controller
(port/vita/include/vita_controls.h): touch zones, the Xbox button each zone
presses and the Vita button of each Xbox button (the settings panel's
Controls tab), and the Vita button each of the game's button icons
shows with the panel's Button icons PlayStation (vita_button_glyph).
vita_input.c feeds the touch panels in, vita_pad.c (the platform layer)
asks for the controller's state, vita_settings.c shows the rows.

The zones, in the screen's 960 x 544 pixels:
	front, top left     0..160 x 0..120     (over the weapon and ammo HUD)
	front, top right    800..960 x 0..120   (over the shield meter)
	front, left edge    0..120 x 190..400   (beside the D-pad, above the
	                                         motion tracker: no HUD there)
	front, right edge   840..960 x 190..400 (beside the face buttons)
	rear, left half     0..440 x all
	rear, right half    520..960 x all      (a strip between the two counts
	                                         for neither)
The bottom corners are left alone: the motion tracker is bottom left.
Forge's monitor turns the zones off and takes the front screen for its
fingers, but for a finger that comes down in a zone, which counts for nothing
(vita_pad.c vita_pad_forge_touch, port/linux/game/forge_touch.inc).

The rear pad is where the hands holding the Vita rest, so its fingers go
through a guard (the panel's Rear touch guard): one that comes down in the
pad's outer border never counts, and one further in only once held a
while. On hardware the hands resting on the pad pressed a rear zone's
button (Black) with the old 0.1 s and no border.
	guard     border   hold
	Off       none     0.1 s
	Light     48 px    0.15 s
	Normal    96 px    0.25 s   (the default)
	Strong    144 px   0.4 s
*/

#include "vita_controls.h"
#include "vita_host.h"
#include "lang.h" /* (N_: the button names, translated where shown) */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the game's settings (port_config.c) */
const char *config_string(const char *name);
int config_boolean(const char *name);
double config_real(const char *name);

const struct vita_touch_zone vita_touch_zones[VITA_ZONE_COUNT] = {
	{ VITA_TOUCH_FRONT, 0, 0, 160, 120, "tl" },
	{ VITA_TOUCH_FRONT, 800, 0, 960, 120, "tr" },
	{ VITA_TOUCH_FRONT, 0, 190, 120, 400, "el" },
	{ VITA_TOUCH_FRONT, 840, 190, 960, 400, "er" },
	{ VITA_TOUCH_REAR, 0, 0, 440, 544, "rl" },
	{ VITA_TOUCH_REAR, 520, 0, 960, 544, "rr" },
};

const struct vita_rear_guard vita_rear_guards[VITA_REAR_GUARD_COUNT] = {
	{ 0, 100 },
	{ 48, 150 },
	{ 96, 250 },
	{ 144, 400 },
};

static const char *const rear_guard_values[VITA_REAR_GUARD_COUNT] = { VITA_REAR_GUARD_VALUES };

int vita_rear_guard_named(const char *value)
{
	int guard;

	for (guard = 0; value && guard < VITA_REAR_GUARD_COUNT; guard++)
		if (strcmp(value, rear_guard_values[guard]) == 0)
			return guard;
	return VITA_REAR_GUARD_DEFAULT;
}

const char *const vita_touch_variables[VITA_ZONE_COUNT] = {
	"input.touch_top_left", "input.touch_top_right", "input.touch_left_edge", "input.touch_right_edge",
	"input.touch_rear_left", "input.touch_rear_right",
};

const char *const vita_xbox_variables[VITA_XBOX_COUNT] = {
	NULL, "HALO_XBOX_A", "HALO_XBOX_B", "HALO_XBOX_X", "HALO_XBOX_Y", "HALO_XBOX_BLACK", "HALO_XBOX_WHITE",
	"HALO_XBOX_LEFT_TRIGGER", "HALO_XBOX_RIGHT_TRIGGER", "HALO_XBOX_LEFT_STICK", "HALO_XBOX_RIGHT_STICK",
	"HALO_XBOX_BACK",
};

/* Xita's layout: A B X Y on Cross Circle Square Triangle, Black and White
on D-pad left and right, the triggers on L and R, the sticks' clicks
(crouch, zoom) on D-pad down and up, Back on Select */
const unsigned long vita_xbox_defaults[VITA_XBOX_COUNT] = {
	0, VITA_BUTTON_CROSS, VITA_BUTTON_CIRCLE, VITA_BUTTON_SQUARE, VITA_BUTTON_TRIANGLE, VITA_BUTTON_LEFT,
	VITA_BUTTON_RIGHT, VITA_BUTTON_L, VITA_BUTTON_R, VITA_BUTTON_DOWN, VITA_BUTTON_UP, VITA_BUTTON_SELECT,
};

static const char *const xbox_values[VITA_XBOX_COUNT] = { VITA_XBOX_VALUES };
static const char *const button_values[VITA_BUTTON_CHOICES] = { VITA_BUTTON_VALUES };
static const unsigned long button_bits[VITA_BUTTON_CHOICES] = {
	VITA_BUTTON_CROSS, VITA_BUTTON_CIRCLE, VITA_BUTTON_SQUARE, VITA_BUTTON_TRIANGLE, VITA_BUTTON_L, VITA_BUTTON_R,
	VITA_BUTTON_UP, VITA_BUTTON_DOWN, VITA_BUTTON_LEFT, VITA_BUTTON_RIGHT, VITA_BUTTON_SELECT, 0,
};

/* ---------- each game's buttons (vita_controls.h) */

/* the settings of a game's actions, in VITA_XBOX_*'s order (the action each
is in Halo's default layout) */
#define ACTION_VARIABLES(section, light) \
	{ NULL, section ".jump", section ".melee", section ".action", section ".switch_weapon", section ".switch_grenade", \
		section "." light, section ".grenade", section ".fire", section ".crouch", section ".zoom", \
		section ".scoreboard" }

static const char *const action_variables[3][VITA_XBOX_COUNT] = {
	ACTION_VARIABLES("vita_buttons_halo", "flashlight"),
	ACTION_VARIABLES("vita_buttons_halo2", "flashlight"),
	ACTION_VARIABLES("vita_buttons_halo3", "equipment"),
};

static int game_row(int game)
{
	return game == VITA_GAME_HALO2 ? 1 : game == VITA_GAME_HALO3 ? 2 : 0;
}

const char *vita_preset_variable(int game)
{
	return game == VITA_GAME_HALO2 ? "vita_buttons_halo2.preset" : game == VITA_GAME_HALO3 ?
		"vita_buttons_halo3.preset" : NULL;
}

const char *vita_action_variable(int game, int xbox_button)
{
	return xbox_button > VITA_XBOX_OFF && xbox_button < VITA_XBOX_COUNT ?
		action_variables[game_row(game)][xbox_button] : NULL;
}

int vita_preset_named(const char *value)
{
	static const char *const values[VITA_PRESET_COUNT] = { VITA_PRESET_VALUES };
	int preset;

	for (preset = 0; value && preset < VITA_PRESET_COUNT; preset++)
		if (strcmp(value, values[preset]) == 0)
			return preset;
	return VITA_PRESET_VITA;
}

unsigned long vita_preset_button(int preset, int xbox_button)
{
	if (xbox_button <= VITA_XBOX_OFF || xbox_button >= VITA_XBOX_COUNT)
		return 0;
	/* (Jumper: jump and the grenade change places) */
	if (preset == VITA_PRESET_JUMPER && xbox_button == VITA_XBOX_A)
		return VITA_BUTTON_L;
	if (preset == VITA_PRESET_JUMPER && xbox_button == VITA_XBOX_LEFT_TRIGGER)
		return VITA_BUTTON_CROSS;
	return vita_xbox_defaults[xbox_button];
}

int vita_preset_zone(int preset, int zone)
{
	if (preset == VITA_PRESET_REAR_TOUCH && zone == VITA_ZONE_REAR_LEFT)
		return VITA_XBOX_LEFT_STICK;
	if (preset == VITA_PRESET_REAR_TOUCH && zone == VITA_ZONE_REAR_RIGHT)
		return VITA_XBOX_RIGHT_STICK;
	return VITA_XBOX_OFF;
}

int vita_touch_zone_at(int panel, int x, int y)
{
	int zone;

	for (zone = 0; zone < VITA_ZONE_COUNT; zone++)
	{
		const struct vita_touch_zone *rectangle = &vita_touch_zones[zone];

		if (rectangle->panel == panel && x >= rectangle->left && x < rectangle->right && y >= rectangle->top &&
			y < rectangle->bottom)
			return zone;
	}
	return -1;
}

unsigned long vita_touch_update(struct vita_touch_tracker *tracker, const struct vita_touch_contact *contacts,
	int count, unsigned long long now_us, int *started)
{
	int seen[VITA_TOUCH_TRACKED];
	unsigned long held = 0;
	int index, finger, new_fingers = 0;
	const struct vita_rear_guard *guard = &vita_rear_guards[tracker->rear_guard >= 0 &&
		tracker->rear_guard < VITA_REAR_GUARD_COUNT ? tracker->rear_guard : VITA_REAR_GUARD_DEFAULT];
	unsigned long long rear_hold_us = (unsigned long long)guard->hold_ms * 1000;

	memset(seen, 0, sizeof(seen));
	for (index = 0; index < count; index++)
	{
		const struct vita_touch_contact *contact = &contacts[index];
		int free_slot = -1;

		for (finger = 0; finger < VITA_TOUCH_TRACKED; finger++)
		{
			if (!tracker->fingers[finger].used)
			{
				if (free_slot < 0)
					free_slot = finger;
				continue;
			}
			if (tracker->fingers[finger].panel == contact->panel && tracker->fingers[finger].id == contact->id)
				break;
		}
		if (finger == VITA_TOUCH_TRACKED)
		{
			/* (a finger come down: the zone it starts in is the one it
			counts for, as long as it stays down) */
			if (free_slot < 0)
				continue;
			finger = free_slot;
			tracker->fingers[finger].used = 1;
			tracker->fingers[finger].panel = contact->panel;
			tracker->fingers[finger].id = contact->id;
			tracker->fingers[finger].zone = vita_touch_zone_at(contact->panel, contact->x, contact->y);
			/* (the rear pad's border, where the hands holding the Vita
			rest: never a zone) */
			if (contact->panel == VITA_TOUCH_REAR && (contact->x < guard->edge || contact->y < guard->edge ||
				contact->x >= VITA_TOUCH_WIDTH - guard->edge || contact->y >= VITA_TOUCH_HEIGHT - guard->edge))
				tracker->fingers[finger].zone = -1;
			tracker->fingers[finger].since = now_us;
			new_fingers++;
		}
		seen[finger] = 1;
	}
	for (finger = 0; finger < VITA_TOUCH_TRACKED; finger++)
	{
		if (!tracker->fingers[finger].used)
			continue;
		if (!seen[finger])
		{
			tracker->fingers[finger].used = 0;
			continue;
		}
		if (tracker->fingers[finger].zone < 0)
			continue;
		if (tracker->fingers[finger].panel == VITA_TOUCH_REAR &&
			now_us - tracker->fingers[finger].since < rear_hold_us)
			continue;
		held |= 1UL << tracker->fingers[finger].zone;
	}
	if (started)
		*started = new_fingers;
	return held;
}

int vita_xbox_named(const char *value)
{
	int xbox;

	for (xbox = 0; value && xbox < VITA_XBOX_COUNT; xbox++)
		if (strcmp(value, xbox_values[xbox]) == 0)
			return xbox;
	return VITA_XBOX_OFF;
}

unsigned long vita_button_named(const char *value, unsigned long fallback)
{
	int index;

	for (index = 0; value && index < VITA_BUTTON_CHOICES; index++)
		if (strcmp(value, button_values[index]) == 0)
			return button_bits[index];
	return fallback;
}

/* (1.1.4, the Forge menu's CONTROLS: menu_functions.c) the name of what
holds Xbox button `xbox` in the player's settings now (VITA_BUTTON_NAMES:
"Cross", "D-pad down"...; a touch zone's row when a zone alone holds it; "None"
when nothing does), an English key for T() */
const char *vita_xbox_button_name(int xbox_button)
{
	static const char *const button_names[VITA_BUTTON_CHOICES] = { VITA_BUTTON_NAMES };
	static const char *const zone_names[VITA_ZONE_COUNT] = {
		N_("Touch top left"), N_("Touch top right"), N_("Touch left edge"), N_("Touch right edge"),
		N_("Rear touch left"), N_("Rear touch right"),
	};
	struct vita_controls_config config;
	int index;

	if (xbox_button <= VITA_XBOX_OFF || xbox_button >= VITA_XBOX_COUNT)
		return "None";
	vita_controls_config_load(&config);
	for (index = 0; index < VITA_BUTTON_CHOICES; index++)
		if (button_bits[index] && config.xbox_button[xbox_button] == button_bits[index])
			return button_names[index];
	for (index = 0; index < VITA_ZONE_COUNT; index++)
		if (config.zone_xbox[index] == xbox_button)
			return zone_names[index];
	return "None";
}

/* the Xbox button crouch is on (the left stick's click unless the game's layout moved it) */
static int crouch_button(const struct vita_controls_config *config)
{
	return config->crouch_xbox > VITA_XBOX_OFF && config->crouch_xbox < VITA_XBOX_COUNT ? config->crouch_xbox :
		VITA_XBOX_LEFT_STICK;
}

void vita_controls_config_load(struct vita_controls_config *config)
{
	vita_controls_config_load_game(config, VITA_GAME_HALO, NULL);
}

void vita_controls_config_load_game(struct vita_controls_config *config, int game, const unsigned char *layout)
{
	/* the game's control (a layout table's entry) each row is in Halo's default layout: jump, melee, action,
	switch weapon, switch grenade, flashlight, grenade, fire, crouch, zoom, back */
	static const int row_control[VITA_XBOX_COUNT] = { -1, 0, 4, 2, 3, 1, 5, 6, 7, 10, 11, 9 };
	/* the Xbox button (a VITA_XBOX_*) of the game's numbering: the analog eight, the D-pad's four and Start
	(none here), Back, the sticks' clicks */
	static const int xbox_of_game_button[16] = {
		VITA_XBOX_A, VITA_XBOX_B, VITA_XBOX_X, VITA_XBOX_Y, VITA_XBOX_BLACK, VITA_XBOX_WHITE, VITA_XBOX_LEFT_TRIGGER,
		VITA_XBOX_RIGHT_TRIGGER, VITA_XBOX_OFF, VITA_XBOX_OFF, VITA_XBOX_OFF, VITA_XBOX_OFF, VITA_XBOX_OFF,
		VITA_XBOX_BACK, VITA_XBOX_LEFT_STICK, VITA_XBOX_RIGHT_STICK,
	};
	int own = game == VITA_GAME_HALO2 || game == VITA_GAME_HALO3;
	int preset = own ? vita_preset_named(config_string(vita_preset_variable(game))) : VITA_PRESET_VITA;
	int target[VITA_XBOX_COUNT];
	int row, zone;

	/* the Xbox button each row presses: itself in Halo, the game's layout's for the row's action in the others */
	for (row = 0; row < VITA_XBOX_COUNT; row++)
	{
		int button = own && layout && row_control[row] >= 0 ? layout[row_control[row]] : -1;

		target[row] = button >= 0 && button < 16 && xbox_of_game_button[button] != VITA_XBOX_OFF ?
			xbox_of_game_button[button] : row;
	}
	memset(config, 0, sizeof(*config));
	for (row = VITA_XBOX_A; row < VITA_XBOX_COUNT; row++)
	{
		unsigned long button = own ? vita_preset_button(preset, row) : vita_xbox_defaults[row];

		/* (the row's setting: a button's name, "default" for the above; Halo's, an env.txt's older variable over it) */
		button = vita_button_named(config_string(vita_action_variable(game, row)), button);
		if (!own)
			button = vita_button_named(getenv(vita_xbox_variables[row]), button);
		config->xbox_button[target[row]] = button;
	}
	for (zone = 0; zone < VITA_ZONE_COUNT; zone++)
	{
		int row_of_zone = vita_xbox_named(config_string(vita_touch_variables[zone]));

		if (row_of_zone == VITA_XBOX_OFF && own)
			row_of_zone = vita_preset_zone(preset, zone);
		config->zone_xbox[zone] = row_of_zone == VITA_XBOX_OFF ? VITA_XBOX_OFF : target[row_of_zone];
	}
	/* (the settings' Crouch: Toggle unless input.crouch_toggle, HALO_CROUCH_TOGGLE, says Hold) */
	config->crouch_toggle = config_boolean("input.crouch_toggle");
	config->crouch_xbox = target[VITA_XBOX_LEFT_STICK];
}

/* the Xbox buttons held (held[VITA_XBOX_*]) as the controller's, crouch through the toggle */
static void controls_output(const struct vita_controls_config *config, struct vita_controls_state *state, int *held,
	struct vita_controls_output *output)
{
	int crouch = crouch_button(config);
	int xbox;

	/* crouch is held on the Xbox; Toggle (the settings' Crouch) makes a
	press crouch and the next one stand */
	if (config->crouch_toggle)
	{
		if (held[crouch] && !state->crouch_was_down)
			state->crouched = !state->crouched;
		state->crouch_was_down = held[crouch];
		held[crouch] = state->crouched;
	}
	else
		state->crouch_was_down = held[crouch];
	if (held[VITA_XBOX_LEFT_STICK]) output->digital |= VITA_PAD_LEFT_THUMB;
	if (held[VITA_XBOX_RIGHT_STICK]) output->digital |= VITA_PAD_RIGHT_THUMB;
	if (held[VITA_XBOX_BACK]) output->digital |= VITA_PAD_BACK;
	/* (A to the right trigger: the analog buttons in order) */
	for (xbox = VITA_XBOX_A; xbox <= VITA_XBOX_RIGHT_TRIGGER; xbox++)
		output->analog[xbox - VITA_XBOX_A] = held[xbox] ? 255 : 0;
}

/* the menus' fixed layout: D-pad, A B X Y, the triggers (in a Halo 2 or Halo 3 game's own menus the bumpers
too); the crouch toggle starts over standing */
static void controls_menus(const struct vita_controls_config *config, struct vita_controls_state *state,
	unsigned long buttons, int menus, struct vita_controls_output *output)
{
	state->crouched = 0;
	state->crouch_was_down = (buttons & (config->xbox_button[crouch_button(config)] | VITA_BUTTON_L3)) != 0;
	if (buttons & VITA_BUTTON_SELECT) output->digital |= VITA_PAD_BACK;
	if (buttons & VITA_BUTTON_UP) output->digital |= VITA_PAD_DPAD_UP;
	if (buttons & VITA_BUTTON_DOWN) output->digital |= VITA_PAD_DPAD_DOWN;
	if (buttons & VITA_BUTTON_LEFT) output->digital |= VITA_PAD_DPAD_LEFT;
	if (buttons & VITA_BUTTON_RIGHT) output->digital |= VITA_PAD_DPAD_RIGHT;
	output->analog[0] = (buttons & VITA_BUTTON_CROSS) ? 255 : 0;
	output->analog[1] = (buttons & VITA_BUTTON_CIRCLE) ? 255 : 0;
	output->analog[2] = (buttons & VITA_BUTTON_SQUARE) ? 255 : 0;
	output->analog[3] = (buttons & VITA_BUTTON_TRIANGLE) ? 255 : 0;
	output->analog[6] = (buttons & VITA_BUTTON_L) ? 255 : 0;
	output->analog[7] = (buttons & VITA_BUTTON_R) ? 255 : 0;
	if (menus == VITA_MAP_TITLE_MENUS)
	{
		output->analog[4] = (buttons & (VITA_BUTTON_R | VITA_BUTTON_R1)) ? 255 : 0;
		output->analog[5] = (buttons & (VITA_BUTTON_L | VITA_BUTTON_L1)) ? 255 : 0;
	}
}

void vita_controls_map(const struct vita_controls_config *config, struct vita_controls_state *state,
	unsigned long buttons, unsigned long touch, int menus, struct vita_controls_output *output)
{
	int held[VITA_XBOX_COUNT];
	int xbox, zone;

	memset(output, 0, sizeof(*output));
	if (buttons & VITA_BUTTON_START)
		output->digital |= VITA_PAD_START;
	if (menus)
	{
		controls_menus(config, state, buttons, menus, output);
		return;
	}
	/* in play: each Xbox button held by its Vita button or by a zone set
	to it */
	for (xbox = 0; xbox < VITA_XBOX_COUNT; xbox++)
		held[xbox] = config->xbox_button[xbox] && (buttons & config->xbox_button[xbox]) != 0;
	for (zone = 0; zone < VITA_ZONE_COUNT; zone++)
		if ((touch & (1UL << zone)) && config->zone_xbox[zone] > VITA_XBOX_OFF &&
			config->zone_xbox[zone] < VITA_XBOX_COUNT)
			held[config->zone_xbox[zone]] = 1;
	/* a paired DualShock's stick clicks are the Xbox sticks' (whatever
	Vita buttons those are on) */
	if (buttons & VITA_BUTTON_L3)
		held[VITA_XBOX_LEFT_STICK] = 1;
	if (buttons & VITA_BUTTON_R3)
		held[VITA_XBOX_RIGHT_STICK] = 1;
	controls_output(config, state, held, output);
}

void vita_controls_map_pad(const struct vita_controls_config *config, struct vita_controls_state *state,
	unsigned long buttons, int menus, struct vita_controls_output *output)
{
	int held[VITA_XBOX_COUNT];

	memset(output, 0, sizeof(*output));
	if (buttons & VITA_BUTTON_START)
		output->digital |= VITA_PAD_START;
	if (menus)
	{
		controls_menus(config, state, buttons, menus, output);
		return;
	}
	memset(held, 0, sizeof(held));
	held[VITA_XBOX_A] = (buttons & VITA_BUTTON_CROSS) != 0;
	held[VITA_XBOX_B] = (buttons & VITA_BUTTON_CIRCLE) != 0;
	held[VITA_XBOX_X] = (buttons & VITA_BUTTON_SQUARE) != 0;
	held[VITA_XBOX_Y] = (buttons & VITA_BUTTON_TRIANGLE) != 0;
	held[VITA_XBOX_BLACK] = (buttons & VITA_BUTTON_R1) != 0;
	held[VITA_XBOX_WHITE] = (buttons & VITA_BUTTON_L1) != 0;
	held[VITA_XBOX_LEFT_TRIGGER] = (buttons & VITA_BUTTON_L) != 0;
	held[VITA_XBOX_RIGHT_TRIGGER] = (buttons & VITA_BUTTON_R) != 0;
	held[VITA_XBOX_LEFT_STICK] = (buttons & VITA_BUTTON_L3) != 0;
	held[VITA_XBOX_RIGHT_STICK] = (buttons & VITA_BUTTON_R3) != 0;
	held[VITA_XBOX_BACK] = (buttons & VITA_BUTTON_SELECT) != 0;
	controls_output(config, state, held, output);
}

/* ---------- the sticks' dead zone (vita_controls.h) */

int vita_dead_zone_named(const char *value, int *extra)
{
	int percent = value ? atoi(value) : 0;

	*extra = 0;
	if (value && strcmp(value, "small") == 0)
		return VITA_DEAD_ZONE_SMALL;
	if (value && strcmp(value, "medium") == 0)
		return VITA_DEAD_ZONE_MEDIUM;
	*extra = percent < 0 ? 0 : percent > 99 ? 99 : percent;
	return VITA_DEAD_ZONE_XBOX;
}

int vita_dead_zone_axis(int value, int dead_zone, int game_range)
{
	static const int per_mille[VITA_DEAD_ZONE_COUNT] = { VITA_DEAD_ZONE_PER_MILLE };
	int size = value < 0 ? -value : value, dead, result;

	if (dead_zone < 0 || dead_zone >= VITA_DEAD_ZONE_COUNT || dead_zone == VITA_DEAD_ZONE_XBOX || game_range <= 0 ||
		game_range >= 32767)
		return value;
	if (size > 32767)
		size = 32767;
	dead = 32767 * per_mille[dead_zone] / 1000;
	if (size <= dead)
		return 0;
	/* (just past the game's own range at the dead zone's end, 32767 at the stick's) */
	result = game_range + 1 + (int)((long long)(size - dead) * (32767 - game_range - 1) / (32767 - dead));
	return value < 0 ? -result : result;
}

/* ---------- button icons */

int vita_button_icons_playstation(void)
{
	const char *value = getenv("HALO_BUTTON_ICONS");

	if (value && strcmp(value, "playstation") == 0)
		return 1;
	if (value && strcmp(value, "xbox") == 0)
		return 0;
	return VITA_BUTTON_ICONS_DEFAULT == 1;
}

static int glyph_of_button(unsigned long button)
{
	static const unsigned long bits[] = {
		VITA_BUTTON_CROSS, VITA_BUTTON_CIRCLE, VITA_BUTTON_SQUARE, VITA_BUTTON_TRIANGLE, VITA_BUTTON_L, VITA_BUTTON_R,
		VITA_BUTTON_UP, VITA_BUTTON_DOWN, VITA_BUTTON_LEFT, VITA_BUTTON_RIGHT, VITA_BUTTON_START, VITA_BUTTON_SELECT,
	};
	int index;

	for (index = 0; index < (int)(sizeof(bits) / sizeof(bits[0])); index++)
		if (button & bits[index])
			return VITA_GLYPH_CROSS + index;
	return VITA_GLYPH_NONE;
}

int vita_button_glyph(const struct vita_controls_config *config, int gamepad_button, int menus)
{
	/* the game's numbering: the analog buttons (A to the right trigger),
	then the D-pad, Start, Back and the sticks' clicks */
	static const int xbox_of_gamepad[16] = {
		VITA_XBOX_A, VITA_XBOX_B, VITA_XBOX_X, VITA_XBOX_Y, VITA_XBOX_BLACK, VITA_XBOX_WHITE, VITA_XBOX_LEFT_TRIGGER,
		VITA_XBOX_RIGHT_TRIGGER, VITA_XBOX_OFF, VITA_XBOX_OFF, VITA_XBOX_OFF, VITA_XBOX_OFF, VITA_XBOX_OFF,
		VITA_XBOX_BACK, VITA_XBOX_LEFT_STICK, VITA_XBOX_RIGHT_STICK,
	};
	/* the menus' fixed layout (vita_controls_map) */
	static const int menu_glyphs[16] = {
		VITA_GLYPH_CROSS, VITA_GLYPH_CIRCLE, VITA_GLYPH_SQUARE, VITA_GLYPH_TRIANGLE, VITA_GLYPH_NONE, VITA_GLYPH_NONE,
		VITA_GLYPH_L, VITA_GLYPH_R, VITA_GLYPH_UP, VITA_GLYPH_DOWN, VITA_GLYPH_LEFT, VITA_GLYPH_RIGHT, VITA_GLYPH_START,
		VITA_GLYPH_SELECT, VITA_GLYPH_NONE, VITA_GLYPH_NONE,
	};
	int xbox, zone, glyph;

	if (gamepad_button < 0 || gamepad_button >= 16)
		return VITA_GLYPH_NONE;
	if (menus)
		return menu_glyphs[gamepad_button];
	/* (Start stays on Start) */
	if (gamepad_button == 12)
		return VITA_GLYPH_START;
	xbox = xbox_of_gamepad[gamepad_button];
	if (xbox == VITA_XBOX_OFF)
		return VITA_GLYPH_NONE;
	glyph = glyph_of_button(config->xbox_button[xbox]);
	if (glyph != VITA_GLYPH_NONE)
		return glyph;
	for (zone = 0; zone < VITA_ZONE_COUNT; zone++)
		if (config->zone_xbox[zone] == xbox)
			return VITA_GLYPH_TOUCH_TOP_LEFT + zone;
	return VITA_GLYPH_NONE;
}

/* ---------- the score hint

The multiplayer hint "Hold BACK for score" (string 100 of
ui\multiplayer_game_text: the Xbox maps' own words, and a Custom Edition
map's Halo PC hint after cache_file_formats.c names the Xbox's BACK in its
"%s") names the Vita button the Xbox's Back (the scoreboard) is on: SELECT
as shipped (source/interface/hud_draw.c hud_vita_score_hint). */

static int is_letter(wchar_t character)
{
	return (character >= L'A' && character <= L'Z') || (character >= L'a' && character <= L'z');
}

int vita_text_name_button(wchar_t *text, int capacity, const wchar_t *xbox_name, const wchar_t *vita_name)
{
	int length, xbox_length, vita_length, index, tail;

	if (!text || capacity <= 0 || !xbox_name || !vita_name || !xbox_name[0])
		return 0;
	for (length = 0; length < capacity && text[length]; length++)
		;
	if (length >= capacity)
		return 0;
	for (xbox_length = 0; xbox_name[xbox_length]; xbox_length++)
		;
	for (vita_length = 0; vita_name[vita_length]; vita_length++)
		;
	for (index = 0; index + xbox_length <= length; index++)
	{
		int matched = 0;

		while (matched < xbox_length && text[index + matched] == xbox_name[matched])
			matched++;
		/* (a word of its own, not part of one) */
		if (matched < xbox_length || (index > 0 && is_letter(text[index - 1])) ||
			is_letter(text[index + xbox_length]))
			continue;
		/* the rest moved to after the Vita's name, cut short to fit */
		tail = length - (index + xbox_length);
		if (index + vita_length >= capacity)
			return 0;
		if (index + vita_length + tail >= capacity)
			tail = capacity - 1 - (index + vita_length);
		memmove(text + index + vita_length, text + index + xbox_length, (size_t)tail * sizeof(wchar_t));
		memcpy(text + index, vita_name, (size_t)vita_length * sizeof(wchar_t));
		text[index + vita_length + tail] = 0;
		return 1;
	}
	return 0;
}

/* ---------- gyro aiming */

static const char *const gyro_mode_values[VITA_GYRO_MODES] = { "off", "on", "zoomed", "hold" };

void vita_gyro_config_load(struct vita_gyro_config *config)
{
	/* (the game's settings for the Vita, input.gyro_*: port_config.c, Halo
	CE Vita's Gyro settings page's rows; the older names, HALO_GYRO's, still
	win for a test's env.txt. HALO_GYRO_BUTTON, HALO_GYRO_TURN and
	HALO_GYRO_ASSIST are the settings' own variables) */
	const char *aim = config_string("input.gyro_aim");
	const char *mode = getenv("HALO_GYRO") ? getenv("HALO_GYRO") :
		!strcmp(aim, "true") ? "on" : !strcmp(aim, "zoom") ? "zoomed" : !strcmp(aim, "hold") ? "hold" : "off";
	char sensitivity_text[16];
	const char *sensitivity = getenv("HALO_GYRO_SENS");
	const char *invert = getenv("HALO_GYRO_INVERT_Y") ? getenv("HALO_GYRO_INVERT_Y") :
		config_boolean("input.gyro_invert_vertical") ? "1" : "0";
	const char *turn = config_string("input.gyro_horizontal_axis");
	int index, percent;

	config->mode = VITA_GYRO_OFF;
	for (index = 0; mode && index < VITA_GYRO_MODES; index++)
		if (strcmp(mode, gyro_mode_values[index]) == 0)
			config->mode = index;
	config->button = vita_button_named(config_string("input.gyro_button"), VITA_BUTTON_L);
	/* (none: Hold would aim with nothing held) */
	if (!config->button)
		config->button = VITA_BUTTON_L;
	if (!sensitivity)
	{
		/* (input.gyro_sensitivity_horizontal: 1 is the Vita's own turn,
		100 percent) */
		snprintf(sensitivity_text, sizeof(sensitivity_text), "%d", (int)(config_real("input.gyro_sensitivity_horizontal") * 100.0 + 0.5));
		sensitivity = sensitivity_text;
	}
	percent = sensitivity ? atoi(sensitivity) : VITA_GYRO_DEFAULT_SENS;
	if (percent <= 0 || percent > 1000)
		percent = VITA_GYRO_DEFAULT_SENS;
	config->sensitivity = percent / 100.0f;
	config->invert_y = invert ? atoi(invert) != 0 : 0;
	config->turn = turn && strcmp(turn, "roll") == 0 ? VITA_GYRO_TURN_ROLL : VITA_GYRO_TURN_YAW;
	config->assist = config_boolean("input.gyro_aim_assist");
}

int vita_gyro_unassisted(const struct vita_gyro_config *config)
{
	return config->mode != VITA_GYRO_OFF && !config->assist;
}

static float gyro_absolute(float value)
{
	return value < 0.0f ? -value : value;
}

/* (no libm: the desktop test builds this alone) */
static float gyro_square_root(float value)
{
	float guess = value > 1.0f ? value : 1.0f;
	int step;

	if (value <= 0.0f)
		return 0.0f;
	for (step = 0; step < 20; step++)
		guess = 0.5f * (guess + value / guess);
	return guess;
}

static void gyro_window_start(struct vita_gyro_filter *filter, const float rate[3], const float accel[3], float dt)
{
	int axis;

	filter->window_time = dt;
	for (axis = 0; axis < 3; axis++)
	{
		filter->window_sum[axis] = rate[axis] * dt;
		filter->window_low[axis] = filter->window_high[axis] = rate[axis];
		filter->accel_low[axis] = filter->accel_high[axis] = accel ? accel[axis] : 0.0f;
	}
}

/* the bias: learnt from each second the Vita lies still (the first one
taken as it is, later ones halfway) */
static void gyro_calibrate(struct vita_gyro_filter *filter, const float rate[3], const float accel[3], float dt)
{
	int axis, still = 1;

	if (filter->window_time <= 0.0f)
	{
		gyro_window_start(filter, rate, accel, dt);
		return;
	}
	for (axis = 0; axis < 3; axis++)
	{
		float low = rate[axis] < filter->window_low[axis] ? rate[axis] : filter->window_low[axis];
		float high = rate[axis] > filter->window_high[axis] ? rate[axis] : filter->window_high[axis];
		float accel_value = accel ? accel[axis] : 0.0f;
		float accel_low = accel_value < filter->accel_low[axis] ? accel_value : filter->accel_low[axis];
		float accel_high = accel_value > filter->accel_high[axis] ? accel_value : filter->accel_high[axis];

		if (high - low > VITA_GYRO_STILL_SPREAD || accel_high - accel_low > VITA_GYRO_STILL_ACCEL ||
			gyro_absolute(rate[axis]) > VITA_GYRO_STILL_MEAN)
			still = 0;
		filter->window_low[axis] = low;
		filter->window_high[axis] = high;
		filter->accel_low[axis] = accel_low;
		filter->accel_high[axis] = accel_high;
	}
	if (!still)
	{
		/* (moved: a new window from this sample) */
		gyro_window_start(filter, rate, accel, dt);
		return;
	}
	filter->window_time += dt;
	for (axis = 0; axis < 3; axis++)
		filter->window_sum[axis] += rate[axis] * dt;
	if (filter->window_time >= VITA_GYRO_STILL_TIME)
	{
		for (axis = 0; axis < 3; axis++)
		{
			float mean = filter->window_sum[axis] / filter->window_time;

			if (gyro_absolute(mean) > VITA_GYRO_STILL_MEAN)
				break;
		}
		if (axis == 3)
		{
			for (axis = 0; axis < 3; axis++)
			{
				float mean = filter->window_sum[axis] / filter->window_time;

				filter->bias[axis] = filter->still_count ? 0.5f * (filter->bias[axis] + mean) : mean;
			}
			filter->still_count++;
		}
		filter->window_time = 0.0f;
	}
}

void vita_gyro_filter_sample(struct vita_gyro_filter *filter, const float rate[3], const float accel[3], float dt,
	int calibrate, float angle[3])
{
	float corrected[3], magnitude, smoothing, alpha;
	int axis;

	if (dt < 0.0f || dt > VITA_GYRO_MAXIMUM_GAP)
		dt = 0.0f;
	if (calibrate)
		gyro_calibrate(filter, rate, accel, dt);
	else
		filter->window_time = 0.0f;
	for (axis = 0; axis < 3; axis++)
		corrected[axis] = rate[axis] - filter->bias[axis];
	/* small motion smoothed (fully at VITA_GYRO_SMOOTH_LOW and under, not
	at all from VITA_GYRO_SMOOTH_HIGH) */
	magnitude = gyro_square_root(corrected[0] * corrected[0] + corrected[1] * corrected[1] +
		corrected[2] * corrected[2]);
	smoothing = magnitude <= VITA_GYRO_SMOOTH_LOW ? 1.0f : magnitude >= VITA_GYRO_SMOOTH_HIGH ? 0.0f :
		(VITA_GYRO_SMOOTH_HIGH - magnitude) / (VITA_GYRO_SMOOTH_HIGH - VITA_GYRO_SMOOTH_LOW);
	alpha = smoothing > 0.0f ? dt / (VITA_GYRO_SMOOTH_TIME * smoothing + dt) : 1.0f;
	if (dt <= 0.0f && smoothing > 0.0f)
		alpha = 0.0f;
	for (axis = 0; axis < 3; axis++)
		filter->smoothed[axis] += (corrected[axis] - filter->smoothed[axis]) * alpha;
	/* the deadzone, on the smoothed rate's size */
	magnitude = gyro_square_root(filter->smoothed[0] * filter->smoothed[0] +
		filter->smoothed[1] * filter->smoothed[1] + filter->smoothed[2] * filter->smoothed[2]);
	for (axis = 0; axis < 3; axis++)
	{
		filter->rate[axis] = magnitude > VITA_GYRO_DEADZONE ?
			filter->smoothed[axis] * (magnitude - VITA_GYRO_DEADZONE) / magnitude : 0.0f;
		angle[axis] += filter->rate[axis] * dt;
	}
}

int vita_gyro_active(const struct vita_gyro_config *config, unsigned long buttons, int menus)
{
	if (menus || config->mode == VITA_GYRO_OFF)
		return 0;
	if (config->mode == VITA_GYRO_HOLD)
		return config->button && (buttons & config->button) != 0;
	return 1;
}

void vita_gyro_look(const struct vita_gyro_config *config, const float angle[3], float *yaw, float *pitch)
{
	*yaw = (config->turn == VITA_GYRO_TURN_ROLL ? angle[2] : angle[1]) * config->sensitivity;
	*pitch = (config->invert_y ? -angle[0] : angle[0]) * config->sensitivity;
}

void vita_gyro_accumulate(struct vita_gyro_state *state, const struct vita_gyro_config *config,
	const float angle[3], int active)
{
	float yaw, pitch;

	if (!active || !state->active || ++state->unconsumed > VITA_GYRO_MAXIMUM_UNCONSUMED)
	{
		state->yaw = state->pitch = 0.0f;
		state->unconsumed = 0;
	}
	state->active = active;
	if (!active)
		return;
	vita_gyro_look(config, angle, &yaw, &pitch);
	state->yaw += yaw;
	state->pitch += pitch;
}

int vita_gyro_take(struct vita_gyro_state *state, const struct vita_gyro_config *config, int zoomed, float *yaw,
	float *pitch)
{
	*yaw = state->yaw;
	*pitch = state->pitch;
	state->yaw = state->pitch = 0.0f;
	state->unconsumed = 0;
	if (!state->active || (config->mode == VITA_GYRO_ZOOMED && !zoomed))
		*yaw = *pitch = 0.0f;
	return *yaw != 0.0f || *pitch != 0.0f;
}

/* ---------- the menus' pointer (vita_controls.h) */

void vita_touch_to_menus(int screen_width, int touch_x, int touch_y, short *x, short *y)
{
	int drawn_width, left;

	if (screen_width < 640)
		screen_width = 640;
	drawn_width = screen_width * VITA_TOUCH_HEIGHT / 480;
	if (drawn_width > VITA_TOUCH_WIDTH)
		drawn_width = VITA_TOUCH_WIDTH;
	left = (VITA_TOUCH_WIDTH - drawn_width) / 2;
	*x = (short)((touch_x - left) * screen_width / drawn_width - (screen_width - 640) / 2);
	*y = (short)(touch_y * 480 / VITA_TOUCH_HEIGHT);
}

int vita_touch_pointer(struct vita_touch_pointer *pointer, const struct vita_touch_contact *contacts, int count,
	unsigned long long now_us, int screen_width, short *x, short *y, int *tap, int *moved)
{
	const struct vita_touch_contact *finger = NULL;
	int index;

	*tap = 0;
	*moved = 0;
	for (index = 0; index < count && !finger; index++)
		if (contacts[index].panel == VITA_TOUCH_FRONT)
			finger = &contacts[index];
	if (!finger)
	{
		if (!pointer->down)
			return 0;
		/* (lifted: a tap where it came down, soon) */
		pointer->down = 0;
		*x = pointer->x;
		*y = pointer->y;
		*tap = now_us - pointer->since <= VITA_TAP_MICROSECONDS;
		return 1;
	}
	vita_touch_to_menus(screen_width, finger->x, finger->y, x, y);
	if (!pointer->down || pointer->id != finger->id)
	{
		pointer->down = 1;
		pointer->id = finger->id;
		pointer->start_x = finger->x;
		pointer->start_y = finger->y;
		pointer->since = now_us;
		*moved = 1;
	}
	else
	{
		*moved = *x != pointer->x || *y != pointer->y;
		/* (moved away: a drag, no tap when lifted) */
		if (abs(finger->x - pointer->start_x) > VITA_TAP_SLOP || abs(finger->y - pointer->start_y) > VITA_TAP_SLOP)
			pointer->since = 0;
	}
	pointer->x = *x;
	pointer->y = *y;
	return 1;
}
