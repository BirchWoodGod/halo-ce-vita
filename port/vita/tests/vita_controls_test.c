/*
VITA_CONTROLS_TEST.C

Each game's buttons (port/vita/host/vita_controls.c) on the desktop, with
made-up settings: Halo's table as shipped, Halo 2's and Halo 3's presets on
the Xbox buttons their layouts have the actions on, an action's own setting,
the touch zones, a paired controller as the Xbox's, the crouch toggle, the
prompts' glyphs and the sticks' dead zone. Build and run:

	cc -Iport/vita/include port/vita/tests/vita_controls_test.c \
		port/vita/host/vita_controls.c -o build/vita_controls_test && build/vita_controls_test
*/

#include "vita_controls.h"
#include "vita_host.h"

#include <stdio.h>
#include <string.h>

/* ---------- the settings (port_config.c's, made up) */

static struct
{
	const char *name, *value;
} settings[32];
static int setting_count;
static int failures;

static void set(const char *name, const char *value)
{
	int index;

	for (index = 0; index < setting_count; index++)
		if (!strcmp(settings[index].name, name))
			break;
	if (index == setting_count)
		setting_count++;
	settings[index].name = name;
	settings[index].value = value;
}

const char *config_string(const char *name)
{
	int index;

	for (index = 0; name && index < setting_count; index++)
		if (!strcmp(settings[index].name, name))
			return settings[index].value;
	return name && !strncmp(name, "input.touch_", 12) ? "off" : name && strstr(name, ".preset") ? "vita" : "default";
}

int config_boolean(const char *name)
{
	const char *value = config_string(name);

	return strcmp(value, "false") != 0;
}

double config_real(const char *name)
{
	(void)name;
	return 1.0;
}

static void check(const char *name, int right)
{
	printf("%s: %s\n", right ? "ok" : "FAILED", name);
	failures += !right;
}

/* ---------- the games' layouts (controller_layout.c's tables: jump, switch grenade, action, switch weapon, melee,
flashlight, grenade, fire, start, back, crouch, zoom on the game's buttons A B X Y Black White LT RT ... Back LS RS) */

static const unsigned char halo2_default[VITA_LAYOUT_ACTIONS] = { 0, 4, 2, 3, 1, 5, 6, 7, 12, 13, 14, 15 };
static const unsigned char halo3_default[VITA_LAYOUT_ACTIONS] = { 0, 5, 4, 3, 1, 2, 6, 7, 12, 13, 14, 15 };
/* (Halo 3's Bumper Jumper: LB jumps, A switches grenades, B is action, RB melees) */
static const unsigned char halo3_jumper[VITA_LAYOUT_ACTIONS] = { 5, 0, 1, 3, 4, 2, 6, 7, 12, 13, 14, 15 };

enum { A, B, X, Y, BLACK, WHITE, LT, RT };

static struct vita_controls_output pressed(const struct vita_controls_config *config, unsigned long buttons,
	unsigned long touch)
{
	struct vita_controls_state state;
	struct vita_controls_output output;
	struct vita_controls_config held = *config;

	/* (crouch held, so that one call shows it) */
	held.crouch_toggle = 0;
	memset(&state, 0, sizeof(state));
	vita_controls_map(&held, &state, buttons, touch, VITA_MAP_PLAY, &output);
	return output;
}

static int only(const struct vita_controls_output *output, int analog, unsigned long digital)
{
	int index;

	for (index = 0; index < 8; index++)
		if ((output->analog[index] != 0) != (index == analog))
			return 0;
	return output->digital == digital;
}

int main(void)
{
	struct vita_controls_config config;
	struct vita_controls_state state;
	struct vita_controls_output output;
	struct vita_gyro_config gyro;
	int extra;

	/* Halo: the table as shipped */
	vita_controls_config_load(&config);
	output = pressed(&config, VITA_BUTTON_SQUARE, 0);
	check("Halo: Square is X", only(&output, X, 0));
	output = pressed(&config, VITA_BUTTON_LEFT, 0);
	check("Halo: D-pad left is Black", only(&output, BLACK, 0));
	output = pressed(&config, VITA_BUTTON_RIGHT, 0);
	check("Halo: D-pad right is White", only(&output, WHITE, 0));
	output = pressed(&config, VITA_BUTTON_DOWN | VITA_BUTTON_UP, 0);
	check("Halo: D-pad down and up are the sticks' clicks", only(&output, -1, VITA_PAD_LEFT_THUMB | VITA_PAD_RIGHT_THUMB));
	output = pressed(&config, VITA_BUTTON_L | VITA_BUTTON_SELECT, 0);
	check("Halo: L is the left trigger, Select Back", only(&output, LT, VITA_PAD_BACK));
	check("Halo: crouch toggles by default", config.crouch_toggle == 1 && config.crouch_xbox == VITA_XBOX_LEFT_STICK);
	set("vita_buttons_halo.melee", "r");
	set("vita_buttons_halo.fire", "circle");
	vita_controls_config_load(&config);
	output = pressed(&config, VITA_BUTTON_R, 0);
	check("Halo: a moved button (melee on R)", only(&output, B, 0));
	check("Halo: the prompt follows it", vita_button_glyph(&config, B, 0) == VITA_GLYPH_R &&
		vita_button_glyph(&config, RT, 0) == VITA_GLYPH_CIRCLE);
	setting_count = 0;

	/* Halo 2: Halo's places (its default layout is Halo's) */
	vita_controls_config_load_game(&config, VITA_GAME_HALO2, halo2_default);
	output = pressed(&config, VITA_BUTTON_SQUARE, 0);
	check("Halo 2: Square is X (action, reload)", only(&output, X, 0));
	output = pressed(&config, VITA_BUTTON_LEFT, 0);
	check("Halo 2: D-pad left is Black (grenade type)", only(&output, BLACK, 0));
	output = pressed(&config, VITA_BUTTON_RIGHT, 0);
	check("Halo 2: D-pad right is White (flashlight)", only(&output, WHITE, 0));
	output = pressed(&config, VITA_BUTTON_TRIANGLE | VITA_BUTTON_L, 0);
	check("Halo 2: Triangle is Y, L the left trigger (the left weapon)", output.analog[Y] && output.analog[LT] &&
		!output.analog[X]);

	/* Halo 3: the same places by action */
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	output = pressed(&config, VITA_BUTTON_SQUARE, 0);
	check("Halo 3: Square is the right bumper (action, reload)", only(&output, BLACK, 0));
	output = pressed(&config, VITA_BUTTON_RIGHT, 0);
	check("Halo 3: D-pad right is X (equipment)", only(&output, X, 0));
	output = pressed(&config, VITA_BUTTON_LEFT, 0);
	check("Halo 3: D-pad left is the left bumper (grenade type)", only(&output, WHITE, 0));
	output = pressed(&config, VITA_BUTTON_CROSS | VITA_BUTTON_CIRCLE | VITA_BUTTON_TRIANGLE, 0);
	check("Halo 3: Cross, Circle, Triangle are A, B, Y", output.analog[A] && output.analog[B] && output.analog[Y] &&
		!output.analog[X] && !output.analog[BLACK]);
	output = pressed(&config, VITA_BUTTON_L | VITA_BUTTON_R | VITA_BUTTON_UP | VITA_BUTTON_DOWN, 0);
	check("Halo 3: L and R the triggers, D-pad up and down zoom and crouch", output.analog[LT] && output.analog[RT] &&
		output.digital == (VITA_PAD_LEFT_THUMB | VITA_PAD_RIGHT_THUMB));
	check("Halo 3: the action prompt (the right bumper's) shows Square", vita_button_glyph(&config, BLACK, 0) ==
		VITA_GLYPH_SQUARE);
	check("Halo 3: the equipment prompt (X's) shows D-pad right", vita_button_glyph(&config, X, 0) == VITA_GLYPH_RIGHT);
	check("Halo 3: in the menus Square is X", vita_button_glyph(&config, X, 1) == VITA_GLYPH_SQUARE);

	/* the game's own layout changed on its menu: the Vita's places stay with the actions */
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_jumper);
	output = pressed(&config, VITA_BUTTON_CROSS, 0);
	check("Halo 3, the game's Bumper Jumper: Cross still jumps (the left bumper there)", only(&output, WHITE, 0));
	output = pressed(&config, VITA_BUTTON_SQUARE, 0);
	check("Halo 3, the game's Bumper Jumper: Square is still action (B there)", only(&output, B, 0));

	/* the presets */
	set("vita_buttons_halo3.preset", "jumper");
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	output = pressed(&config, VITA_BUTTON_L, 0);
	check("Jumper: L jumps", only(&output, A, 0));
	output = pressed(&config, VITA_BUTTON_CROSS, 0);
	check("Jumper: Cross throws the grenade", only(&output, LT, 0));
	set("vita_buttons_halo3.preset", "rear_touch");
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	output = pressed(&config, 0, 1UL << VITA_ZONE_REAR_RIGHT);
	check("Rear touch: the rear pad's right half zooms", only(&output, -1, VITA_PAD_RIGHT_THUMB));
	output = pressed(&config, 0, 1UL << VITA_ZONE_REAR_LEFT);
	check("Rear touch: its left half crouches", only(&output, -1, VITA_PAD_LEFT_THUMB));
	output = pressed(&config, VITA_BUTTON_UP, 0);
	check("Rear touch: D-pad up still zooms", only(&output, -1, VITA_PAD_RIGHT_THUMB));
	set("input.touch_rear_right", "x");
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	output = pressed(&config, 0, 1UL << VITA_ZONE_REAR_RIGHT);
	check("a zone set to RELOAD reloads in Halo 3 (the right bumper)", only(&output, BLACK, 0));
	vita_controls_config_load_game(&config, VITA_GAME_HALO2, halo2_default);
	output = pressed(&config, 0, 1UL << VITA_ZONE_REAR_RIGHT);
	check("and in Halo 2 (X)", only(&output, X, 0));
	setting_count = 0;

	/* an action's own setting over the preset */
	set("vita_buttons_halo3.equipment", "triangle");
	set("vita_buttons_halo3.switch_weapon", "right");
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	output = pressed(&config, VITA_BUTTON_TRIANGLE, 0);
	check("Halo 3: equipment moved to Triangle", only(&output, X, 0));
	output = pressed(&config, VITA_BUTTON_RIGHT, 0);
	check("Halo 3: switch weapon moved to D-pad right", only(&output, Y, 0));
	vita_controls_config_load_game(&config, VITA_GAME_HALO2, halo2_default);
	output = pressed(&config, VITA_BUTTON_TRIANGLE, 0);
	check("Halo 2 keeps its own (Triangle is Y)", only(&output, Y, 0));
	setting_count = 0;

	/* the crouch toggle, and Hold */
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	memset(&state, 0, sizeof(state));
	vita_controls_map(&config, &state, VITA_BUTTON_DOWN, 0, VITA_MAP_PLAY, &output);
	vita_controls_map(&config, &state, 0, 0, VITA_MAP_PLAY, &output);
	check("crouch: a press crouches, and stays", output.digital == VITA_PAD_LEFT_THUMB);
	vita_controls_map(&config, &state, VITA_BUTTON_DOWN, 0, VITA_MAP_PLAY, &output);
	vita_controls_map(&config, &state, 0, 0, VITA_MAP_PLAY, &output);
	check("crouch: the next press stands", output.digital == 0);
	set("input.crouch_toggle", "false");
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	vita_controls_map(&config, &state, VITA_BUTTON_DOWN, 0, VITA_MAP_PLAY, &output);
	check("crouch, Hold: crouched while held", output.digital == VITA_PAD_LEFT_THUMB);
	vita_controls_map(&config, &state, 0, 0, VITA_MAP_PLAY, &output);
	check("crouch, Hold: standing when let go", output.digital == 0);
	setting_count = 0;

	/* the menus: the fixed layout; a title's own menus have the bumpers on L and R too */
	vita_controls_config_load_game(&config, VITA_GAME_HALO3, halo3_default);
	memset(&state, 0, sizeof(state));
	vita_controls_map(&config, &state, VITA_BUTTON_SQUARE | VITA_BUTTON_LEFT | VITA_BUTTON_L, 0, VITA_MAP_MENUS, &output);
	check("menus: Square is X, the D-pad the D-pad, L the left trigger", output.analog[X] && output.analog[LT] &&
		!output.analog[WHITE] && output.digital == VITA_PAD_DPAD_LEFT);
	vita_controls_map(&config, &state, VITA_BUTTON_L, 0, VITA_MAP_TITLE_MENUS, &output);
	check("a title's menus: L is the left bumper too", output.analog[LT] && output.analog[WHITE] && !output.analog[BLACK]);

	/* a paired controller as the Xbox's */
	memset(&state, 0, sizeof(state));
	config.crouch_toggle = 0;
	vita_controls_map_pad(&config, &state, VITA_BUTTON_R1, VITA_MAP_PLAY, &output);
	check("paired: R1 is the right bumper", only(&output, BLACK, 0));
	vita_controls_map_pad(&config, &state, VITA_BUTTON_L1 | VITA_BUTTON_R, VITA_MAP_PLAY, &output);
	check("paired: L1 the left bumper, R2 the right trigger", output.analog[WHITE] && output.analog[RT] &&
		!output.analog[LT] && !output.analog[BLACK]);
	vita_controls_map_pad(&config, &state, VITA_BUTTON_SQUARE | VITA_BUTTON_L3 | VITA_BUTTON_R3, VITA_MAP_PLAY, &output);
	check("paired: Square is X, L3 and R3 the sticks' clicks", only(&output, X, VITA_PAD_LEFT_THUMB | VITA_PAD_RIGHT_THUMB));
	vita_controls_map_pad(&config, &state, VITA_BUTTON_LEFT | VITA_BUTTON_UP, VITA_MAP_PLAY, &output);
	check("paired: the D-pad does nothing in play", only(&output, -1, 0));
	vita_controls_map_pad(&config, &state, VITA_BUTTON_LEFT | VITA_BUTTON_R1, VITA_MAP_TITLE_MENUS, &output);
	check("paired: in a title's menus the D-pad, and R1 the right bumper", output.digital == VITA_PAD_DPAD_LEFT &&
		output.analog[BLACK]);

	/* the sticks' dead zone */
	check("dead zone: \"xbox\" is the stick as it is", vita_dead_zone_named("xbox", &extra) == VITA_DEAD_ZONE_XBOX &&
		extra == 0 && vita_dead_zone_axis(5000, VITA_DEAD_ZONE_XBOX, 9000) == 5000);
	check("dead zone: \"10\" is the Xbox's and 10 percent", vita_dead_zone_named("10", &extra) == VITA_DEAD_ZONE_XBOX &&
		extra == 10);
	check("dead zone: \"small\"", vita_dead_zone_named("small", &extra) == VITA_DEAD_ZONE_SMALL && extra == 0);
	check("small: dead inside 12 percent", vita_dead_zone_axis(3900, VITA_DEAD_ZONE_SMALL, 9000) == 0 &&
		vita_dead_zone_axis(-3900, VITA_DEAD_ZONE_SMALL, 9000) == 0);
	check("small: just past it the game's range begins", vita_dead_zone_axis(3940, VITA_DEAD_ZONE_SMALL, 9000) > 9000 &&
		vita_dead_zone_axis(3940, VITA_DEAD_ZONE_SMALL, 9000) < 9100);
	check("small: the end is the end, both ways", vita_dead_zone_axis(32767, VITA_DEAD_ZONE_SMALL, 9000) == 32767 &&
		vita_dead_zone_axis(-32767, VITA_DEAD_ZONE_SMALL, 9000) == -32767);
	check("medium: Halo 3's left stick's own range", vita_dead_zone_axis(6600, VITA_DEAD_ZONE_MEDIUM, 7849) > 7849 &&
		vita_dead_zone_axis(6600, VITA_DEAD_ZONE_MEDIUM, 7849) < 7950);

	/* the gyro's rows (Halo CE Vita's Gyro settings page) */
	vita_gyro_config_load(&gyro);
	check("gyro: off, L its button, turn, assist on, by default", gyro.mode == VITA_GYRO_OFF &&
		gyro.button == VITA_BUTTON_L && gyro.turn == VITA_GYRO_TURN_YAW && gyro.assist);
	set("input.gyro_aim", "hold");
	set("input.gyro_button", "r");
	set("input.gyro_horizontal_axis", "roll");
	set("input.gyro_aim_assist", "false");
	vita_gyro_config_load(&gyro);
	check("gyro: While holding, on R, tilt, assist off", gyro.mode == VITA_GYRO_HOLD && gyro.button == VITA_BUTTON_R &&
		gyro.turn == VITA_GYRO_TURN_ROLL && !gyro.assist && vita_gyro_unassisted(&gyro));
	check("gyro: While holding aims only while held", vita_gyro_active(&gyro, VITA_BUTTON_R, 0) &&
		!vita_gyro_active(&gyro, VITA_BUTTON_L, 0) && !vita_gyro_active(&gyro, VITA_BUTTON_R, 1));
	set("input.gyro_button", "none");
	vita_gyro_config_load(&gyro);
	check("gyro: no button is L", gyro.button == VITA_BUTTON_L);
	set("input.gyro_aim", "zoom");
	vita_gyro_config_load(&gyro);
	check("gyro: Only on zoom", gyro.mode == VITA_GYRO_ZOOMED);
	setting_count = 0;
	return failures != 0;
}
