/*
VITA_PAD.C

The Vita's controls as the Xbox controller on port 0. Halo: Xita's layout
by default (the settings move each Xbox button to another Vita button and
give the touch zones Xbox buttons: vita_controls.c):
	Cross, Circle, Square, Triangle   A, B, X, Y
	L, R                              left trigger (grenade), right trigger (fire)
	Start, Select                     Start, Back
	sticks                            sticks
	D-pad                             the D-pad in menus; in play, which never
	                                  reads it: down left stick click (crouch),
	                                  up right stick click (zoom), left Black
	                                  (switch grenades), right White (flashlight)
Halo 2 and Halo 3: the same places by action (vita_controls.h, each game's
buttons): a button presses the Xbox button the game's own layout has its
action on, so Square is Halo 3's right bumper (action and reload) and D-pad
right its X (equipment). A paired controller being played is, in those two
games, the Xbox controller button for button unless the settings' Paired
layout says "vita" (vita_controls_map_pad).

The sticks: each from where it rests (vita_ctrl_ports.c), then the settings'
Stick dead zone (input.stick_dead_zone, XV_DEADZONE), and for the look stick
Look sensitivity (input.look_sensitivity, XV_LOOK_SENS: percent), Invert
look (input.invert_look, XV_INVERT_Y) and XV_LOOK_CURVE (2: squared).

Gyro aiming (the panel's Controls tab, vita_controls.h): what the Vita turned,
in play, waits here for the game's look code, which takes it once a frame
through vita_pad_gyro_look (port/linux/src/xinput_sdl.c halo_linux_mouse_look)
and adds it to the facing change as mouse aim is added, divided by the
zoom. In hold mode the gyro button only aims, in play.

The game's button prompts: platform_gamepad_prompt_button tells the
engine's handheld prompts (hud_buttons.c) the Vita button an Xbox button is
on now, the menus' or play's, with the settings read here.
*/

#include "platform.h"
#include "vita_controls.h"
#include "vita_host.h"
#include "ui_overlay.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>


unsigned long system_milliseconds(void);
long halo_screen_width(void);

/* set while the game's menus are up (halo_ui_pointer_update, d3d8_gxm.c) */
int vita_menus_active;
/* set while the Delta Guide has the first player's input (vita_xinput.c's
platform_guide_capture): the menus' fixed layout, no gyro, no touch zones */
int vita_guide_capturing;
/* the Vita's buttons and touch zones as last read (VITA_BUTTON_* bits, a
bit per VITA_ZONE_*), before any layout (vita_xinput.c: the Guide's chord) */
unsigned long vita_pad_raw_buttons, vita_pad_raw_touch;
/* the Delta Guide's chord, SELECT with D-pad down (Halo CE Vita's for its
settings panel): the times it was pressed since vita_xinput.c last took
them, and whether its buttons are kept from the game and the Guide (from
the press until both are let go: a D-pad down after SELECT is no crouch, no
Back and no step down) */
int vita_guide_chord_presses, vita_guide_chord_held;
#ifdef HALO_CONSOLE_CAPTURE
/* the screenshot's chord, SELECT with D-pad up (the desktop controller's
Back with the right stick pressed, capture.c): its buttons kept from the
game and the Guide the same way, from the press until both are let go */
static int screenshot_chord_held;
void capture_request_screenshot(void);
#endif

/* (Warthog) Halo CE Vita's Command mode and Forge are not in the game:
their menus' layout and the monitor's flight never hold */
static const int command_menu_pad = 0;
static const int forge_monitor_flying = 0;

/* bumped when the settings change (vita_glue.c) */
extern volatile unsigned long halo_settings_generation;

/* the zoom level of a local player, NONE (-1) unzoomed (source/game/player_control.c) */
extern short player_control_get_zoom_level(short local_player_index);

/* the layout the button prompts follow (vita_controls.h), copied where the
settings are read (the pad's reader, which the panel's changes reach first)
for the prompts that draw them (platform_gamepad_prompt_button) */
static struct vita_controls_config icons_controls;
/* whether the first player's paired controller is played as the Xbox's, button for button (a Halo 2 or Halo 3
game, the settings' Paired layout "original", a paired controller the last one played): the prompts then name its
own buttons */
static volatile int pad_original;
/* the game whose buttons are in force (pad_settings) */
static int controls_game;

const char *config_string(const char *name);
int config_boolean(const char *name);
long config_integer(const char *name);

/* the game whose buttons are in force (0 Halo, 2 Halo 2, 3 Halo 3) and its layout's table, the Xbox button of
each of its twelve controls (port/linux/src/controller_layout.c); 0 and nothing for Halo, whose table is the
profile's and whose buttons here are Xbox buttons */
static int game_layout(unsigned char layout[VITA_LAYOUT_ACTIONS])
{
#ifdef HALO_HALO2
	int controller_layout_game(void);
	int controller_layout_game_buttons(unsigned char *layout);
	int game = controller_layout_game();

	if ((game == VITA_GAME_HALO2 || game == VITA_GAME_HALO3) && controller_layout_game_buttons(layout))
		return game;
#endif
	memset(layout, 0, VITA_LAYOUT_ACTIONS);
	return VITA_GAME_HALO;
}

/* the gyro's settings, and what it turned that the game has not taken */
static struct vita_gyro_config gyro_config;
static struct vita_gyro_state gyro_state;

/* (the game's look code, once a frame while the player can look) the
gyro's yaw and pitch since the last call, in radians; 0 if none */
int vita_pad_gyro_look(short gamepad_index, float *yaw, float *pitch)
{
	/* (debug) HALO_GYRO_LOG=1: what the game took, in degrees, a line
	every 30 frames while it turns */
	static int log_wanted = -1, logged_frames;
	static float logged_yaw, logged_pitch;
	int result;

	*yaw = *pitch = 0.0f;
	if (gamepad_index != 0)
		return 0;
	result = vita_gyro_take(&gyro_state, &gyro_config, player_control_get_zoom_level(0) >= 0, yaw, pitch);
	if (log_wanted < 0)
		log_wanted = getenv("HALO_GYRO_LOG") && atoi(getenv("HALO_GYRO_LOG"));
	if (log_wanted)
	{
		logged_yaw += *yaw * 57.29578f;
		logged_pitch += *pitch * 57.29578f;
		if (++logged_frames >= 30)
		{
			if (logged_yaw != 0.0f || logged_pitch != 0.0f)
				platform_log("gyro: the game took yaw %+.2f pitch %+.2f degrees (mode %d, %.2fx, zoom %d)",
					logged_yaw, logged_pitch, gyro_config.mode, gyro_config.sensitivity,
					player_control_get_zoom_level(0));
			logged_yaw = logged_pitch = 0.0f;
			logged_frames = 0;
		}
	}
	return result;
}

/* (the game's look code, with vita_pad_gyro_look's turns) whether the
stick's aim assist, its friction and adhesion, also acts on them: the Gyro
aim assist setting (HALO_GYRO_ASSIST, on by default) */
int vita_pad_gyro_assist(short gamepad_index)
{
	return gamepad_index == 0 && gyro_config.assist;
}

/* (the game's look code and the player's shots, source/game/player_control.c
and aim_assist.c) whether the player has no aim assist at all: the gyro on
(any mode but off) and the Gyro aim assist setting off
(vita_gyro_unassisted). The stick then has none either; with the gyro off
the stick keeps Halo's own whatever the switch says */
int vita_pad_gyro_unassisted(short gamepad_index)
{
	return gamepad_index == 0 && vita_gyro_unassisted(&gyro_config);
}

/* whether the first player's pad is in menus: the game's own (vita_menus_active), or - a Halo 2 or Halo 3 game - that
title's own, which are no widgets of the game's: its main menu, pause menu and dialogs, lobby and report
(halo2_mode.c). The D-pad steps through them instead of being the stick clicks and the white and black buttons */
static int pad_in_menus(void)
{
#ifdef HALO_HALO2
	int halo2_mode_menu_takes_pad(void);

	if (halo2_mode_menu_takes_pad())
		return VITA_MAP_TITLE_MENUS;
#endif
	return vita_menus_active ? VITA_MAP_MENUS : VITA_MAP_PLAY;
}

/* (the engine's handheld prompts, hud_buttons.c) the overlay's picture
(UI_BUTTON_*) of the Vita button an Xbox button (the game's numbering, 0 to
15) is on now - the menus' fixed layout while a menu has the pad, else the
player's own -, whatever the button icons setting; -1 where the overlay has
no picture of that Vita button (the D-pad's up and down, a touch zone) or
the button is on none: the prompt keeps the map's picture or its word */
int platform_gamepad_prompt_button(short gamepad_button)
{
	if (pad_original)
	{
		/* (a paired controller as the Xbox's: its own buttons - the bumpers and triggers by their words,
		platform_gamepad_prompt_label; in the menus the Vita's fixed layout, which is the pad's too) */
		static const int own[16] = { UI_BUTTON_A, UI_BUTTON_B, UI_BUTTON_X, UI_BUTTON_Y, -1, -1, -1, -1, -1, -1,
			UI_BUTTON_DPAD_LEFT, UI_BUTTON_DPAD_RIGHT, UI_BUTTON_START, UI_BUTTON_BACK, -1, -1 };

		return gamepad_button >= 0 && gamepad_button < 16 ? own[gamepad_button] : -1;
	}
	switch (vita_button_glyph(&icons_controls, gamepad_button, pad_in_menus() || command_menu_pad))
	{
	case VITA_GLYPH_CROSS: return UI_BUTTON_A;
	case VITA_GLYPH_CIRCLE: return UI_BUTTON_B;
	case VITA_GLYPH_SQUARE: return UI_BUTTON_X;
	case VITA_GLYPH_TRIANGLE: return UI_BUTTON_Y;
	case VITA_GLYPH_L: return UI_BUTTON_LEFT_SHOULDER;
	case VITA_GLYPH_R: return UI_BUTTON_RIGHT_SHOULDER;
	case VITA_GLYPH_LEFT: return UI_BUTTON_DPAD_LEFT;
	case VITA_GLYPH_RIGHT: return UI_BUTTON_DPAD_RIGHT;
	case VITA_GLYPH_START: return UI_BUTTON_START;
	case VITA_GLYPH_SELECT: return UI_BUTTON_BACK;
	default: return -1;
	}
}

/* (the engine's handheld prompts, hud_buttons.c) the word on a key cap for an Xbox button whose control the
overlay has no picture of: the D-pad's up and down, a touch zone, a paired controller's bumpers, triggers and
stick clicks; NULL where there is a picture, or the button is on no control */
const char *platform_gamepad_prompt_label(short gamepad_button)
{
	static const char *const own[16] = { NULL, NULL, NULL, NULL, "R1", "L1", "L2", "R2", "UP", "DOWN", NULL, NULL, NULL,
		NULL, "L3", "R3" };
	static const char *const labels[VITA_GLYPH_COUNT] = {
		NULL, NULL, NULL, NULL, NULL, NULL, NULL, "UP", "DOWN", NULL, NULL, NULL, NULL, "TOUCH TL", "TOUCH TR",
		"TOUCH L", "TOUCH R", "REAR L", "REAR R",
	};
	int glyph;

	if (gamepad_button < 0 || gamepad_button >= 16)
		return NULL;
	if (pad_original)
		return own[gamepad_button];
	/* (Halo keeps the map's picture or word there, as it always had) */
	if (controls_game == VITA_GAME_HALO)
		return NULL;
	glyph = vita_button_glyph(&icons_controls, gamepad_button, pad_in_menus() || command_menu_pad);
	return glyph > VITA_GLYPH_NONE && glyph < VITA_GLYPH_COUNT ? labels[glyph] : NULL;
}

/* (the engine's HALO_CONSOLE_PROMPT_BUTTON_NAMES: a Halo 2 or Halo 3 prompt's bumper, "Press .. to drive") the Vita
control an Xbox button is on in play, by the Controls page's name for it; NULL on none, or before the settings are read */
const char *halo_console_prompt_button_name(short gamepad_button)
{
	static const char *const names[VITA_GLYPH_COUNT] = {
		NULL, "Cross", "Circle", "Square", "Triangle", "L", "R", "D-pad up", "D-pad down", "D-pad left", "D-pad right",
		"Start", "Select", "Touch top left", "Touch top right", "Touch left edge", "Touch right edge", "Rear touch left",
		"Rear touch right",
	};
	int glyph = vita_button_glyph(&icons_controls, gamepad_button, 0);

	return glyph > VITA_GLYPH_NONE && glyph < VITA_GLYPH_COUNT ? names[glyph] : NULL;
}

static int setting(const char *name, int fallback, int low, int high)
{
	const char *value = getenv(name);
	int result = value ? atoi(value) : fallback;

	return result < low ? low : result > high ? high : result;
}

static short axis(int value)
{
	return (short)(value > 32767 ? 32767 : value < -32767 ? -32767 : value);
}

/* the game's own dead range of an axis (of 32767; source/input/input_xbox.c's, and Halo 3's left stick's as
measured: port/linux/game/halo2/h3_spec_physics.c), which a smaller Stick dead zone starts at */
#define GAME_DEAD_RANGE 9000
#define GAME_DEAD_RANGE_HALO3_LEFT 7849

static void stick(unsigned char raw_x, unsigned char raw_y, int deadzone, int sensitivity, int curve, int invert,
	int dead_zone, int game_range, SHORT *out_x, SHORT *out_y)
{
	int x = axis(((int)raw_x - 128) * 256);
	int y = axis(-(((int)raw_y - 128) * 256));

	if (deadzone || curve == 2 || sensitivity != 100)
	{
		float fx = (float)x, fy = (float)y;
		float radius = sqrtf(fx * fx + fy * fy);
		float dead = 32767.0f * deadzone / 100.0f;

		if (radius <= dead)
		{
			x = y = 0;
		}
		else
		{
			float magnitude = fminf(radius / 32767.0f, 1.0f);
			float scale = 1.0f;

			if (deadzone)
			{
				magnitude = (magnitude - deadzone / 100.0f) / (1.0f - deadzone / 100.0f);
				scale = magnitude * 32767.0f / radius;
			}
			if (curve == 2)
				scale *= magnitude;
			scale *= sensitivity / 100.0f;
			x = axis((int)(fx * scale));
			y = axis((int)(fy * scale));
		}
	}
	if (dead_zone != VITA_DEAD_ZONE_XBOX)
	{
		x = vita_dead_zone_axis(x, dead_zone, game_range);
		y = vita_dead_zone_axis(y, dead_zone, game_range);
	}
	*out_x = (SHORT)x;
	*out_y = (SHORT)(invert ? -y : y);
}


/* the sticks' settings, and the zones' and the Xbox buttons' (the settings'
controls pages): every player's */
static int deadzone = -1, dead_zone, sensitivity, curve, invert;
static struct vita_controls_config controls;
/* the game's layout the buttons were last made for, and the settings' Paired layout */
static unsigned char controls_layout[VITA_LAYOUT_ACTIONS];
static int paired_original;

static void pad_sticks(const struct vita_host_pad *pad, XINPUT_GAMEPAD *gamepad)
{
	stick(pad->lx, pad->ly, deadzone, 100, 0, 0, dead_zone,
		controls_game == VITA_GAME_HALO3 ? GAME_DEAD_RANGE_HALO3_LEFT : GAME_DEAD_RANGE, &gamepad->sThumbLX,
		&gamepad->sThumbLY);
	stick(pad->rx, pad->ry, deadzone, sensitivity, curve, invert, dead_zone, GAME_DEAD_RANGE, &gamepad->sThumbRX,
		&gamepad->sThumbRY);
}

/* the settings read again after a change (the settings' generation), and the buttons made again when the game or
its own layout changed (Halo 2's BUTTONS screen, Halo 3's BUTTON LAYOUT) */
static void pad_settings(void)
{
	static unsigned long settings_seen;
	unsigned char layout[VITA_LAYOUT_ACTIONS];
	int game = game_layout(layout);
	int changed = deadzone < 0 || settings_seen != halo_settings_generation;

	if (changed)
	{
		settings_seen = halo_settings_generation;
		dead_zone = vita_dead_zone_named(config_string("input.stick_dead_zone"), &deadzone);
		sensitivity = (int)config_integer("input.look_sensitivity");
		sensitivity = sensitivity < 10 ? 10 : sensitivity > 400 ? 400 : sensitivity;
		curve = setting("XV_LOOK_CURVE", 0, 0, 2);
		invert = config_boolean("input.invert_look");
		paired_original = strcmp(config_string("input.paired_layout"), "vita") != 0;
		vita_gyro_config_load(&gyro_config);
	}
	if (changed || game != controls_game || memcmp(layout, controls_layout, sizeof(layout)))
	{
		controls_game = game;
		vita_host_pad_game(game);
		memcpy(controls_layout, layout, sizeof(layout));
		vita_controls_config_load_game(&controls, game, game == VITA_GAME_HALO ? NULL : layout);
		icons_controls = controls;
	}
}

/* (debug) HALO_PAD_LOG=1: a line each time what the first player holds, or the Xbox buttons made of it, changes:
the Vita's buttons, a paired controller's own, the touch zones, and the Xbox controller's buttons the game reads */
static void pad_log(const struct vita_host_pad *pad, const struct vita_controls_output *output, int menus)
{
	static const char *const analog_names[8] = { "A", "B", "X", "Y", "BLACK", "WHITE", "LT", "RT" };
	static const struct
	{
		unsigned long bit;
		const char *name;
	} digital_names[] = {
		{ VITA_PAD_DPAD_UP, "DPAD_UP" }, { VITA_PAD_DPAD_DOWN, "DPAD_DOWN" }, { VITA_PAD_DPAD_LEFT, "DPAD_LEFT" },
		{ VITA_PAD_DPAD_RIGHT, "DPAD_RIGHT" }, { VITA_PAD_START, "START" }, { VITA_PAD_BACK, "BACK" },
		{ VITA_PAD_LEFT_THUMB, "LS" }, { VITA_PAD_RIGHT_THUMB, "RS" },
	};
	static int wanted = -1;
	static unsigned long seen[5];
	unsigned long now[5] = { pad->buttons, pad->full, pad->touch, output->digital, 0 };
	char text[160] = "";
	int index;

	if (wanted < 0)
		wanted = getenv("HALO_PAD_LOG") && atoi(getenv("HALO_PAD_LOG"));
	if (!wanted)
		return;
	for (index = 0; index < 8; index++)
		if (output->analog[index])
			now[4] |= 1UL << index;
	now[4] |= (unsigned long)(pad_original != 0) << 8 | (unsigned long)menus << 9;
	if (!memcmp(seen, now, sizeof(seen)))
		return;
	memcpy(seen, now, sizeof(seen));
	for (index = 0; index < 8; index++)
		if (output->analog[index])
			snprintf(text + strlen(text), sizeof(text) - strlen(text), " %s", analog_names[index]);
	for (index = 0; index < (int)(sizeof(digital_names) / sizeof(digital_names[0])); index++)
		if (output->digital & digital_names[index].bit)
			snprintf(text + strlen(text), sizeof(text) - strlen(text), " %s", digital_names[index].name);
	platform_log("pad: game %d %s%s: buttons %04lx own %04lx touch %02lx ->%s", controls_game,
		menus == VITA_MAP_PLAY ? "play" : menus == VITA_MAP_MENUS ? "menus" : "title menus",
		pad_original ? ", paired as the Xbox's" : pad->paired ? ", paired" : "", pad->buttons, pad->full, pad->touch,
		text[0] ? text : " nothing");
}

/* whether a pad read is a paired controller played as the Xbox's */
static int pad_is_original(const struct vita_host_pad *pad)
{
	return pad->paired && paired_original && controls_game != VITA_GAME_HALO;
}

/* whether another player's controller is in the menus: the main menu's, or
in a game that player's own pause menu (vita_menus_active is the first
player's there) */
unsigned char ui_widgets_active_for_local_player(short controller_index);
int halo_main_menu_loaded(void);

static int player_in_menus(int player)
{
	return ui_widgets_active_for_local_player((short)player) || (vita_menus_active && halo_main_menu_loaded()) ?
		VITA_MAP_MENUS : VITA_MAP_PLAY;
}

/* a paired controller with a player of its own (player 1 to 3, the second to
the fourth), read after the first player's: no touch zones, gyro or Guide; 0
if that player has none */
int vita_pad_player_state(int player, XINPUT_GAMEPAD *gamepad)
{
	/* (each one's crouch toggle) */
	static struct vita_controls_state states[4];
	struct vita_controls_output output;
	struct vita_host_pad pad;
	int index;

	if (!vita_host_player_pad_read(player, &pad))
		return 0;
	if (pad_is_original(&pad))
		vita_controls_map_pad(&controls, &states[player], pad.full, player_in_menus(player), &output);
	else
		vita_controls_map(&controls, &states[player], pad.buttons, 0, player_in_menus(player), &output);
	gamepad->wButtons |= (WORD)output.digital;
	for (index = 0; index < 8; index++)
		gamepad->bAnalogButtons[index] = output.analog[index];
	pad_sticks(&pad, gamepad);
	return 1;
}

void vita_pad_state(XINPUT_GAMEPAD *gamepad)
{
	/* the crouch toggle's state */
	static struct vita_controls_state controls_state;
	struct vita_host_pad pad;
	struct vita_controls_output output;
	int index;

	pad_settings();
	vita_host_pad_read(&pad);
#ifdef HALO_GAME_BROWSER
	if ((pad.buttons & VITA_BUTTON_SELECT) && (pad.buttons & VITA_BUTTON_DOWN))
	{
		if (!vita_guide_chord_held)
			vita_guide_chord_presses++;
		vita_guide_chord_held = 1;
	}
	else if (!(pad.buttons & (VITA_BUTTON_SELECT | VITA_BUTTON_DOWN)))
		vita_guide_chord_held = 0;
	if (vita_guide_chord_held)
		pad.buttons &= ~(VITA_BUTTON_SELECT | VITA_BUTTON_DOWN);
#endif
#ifdef HALO_CONSOLE_CAPTURE
	if ((pad.buttons & VITA_BUTTON_SELECT) && (pad.buttons & VITA_BUTTON_UP))
	{
		if (!screenshot_chord_held)
			capture_request_screenshot();
		screenshot_chord_held = 1;
	}
	else if (!(pad.buttons & (VITA_BUTTON_SELECT | VITA_BUTTON_UP)))
		screenshot_chord_held = 0;
	if (screenshot_chord_held)
		pad.buttons &= ~(VITA_BUTTON_SELECT | VITA_BUTTON_UP);
#endif
	vita_pad_raw_buttons = pad.buttons;
	vita_pad_raw_touch = pad.touch;
	/* the gyro, in play: in hold mode its button only aims */
	vita_gyro_accumulate(&gyro_state, &gyro_config, pad.gyro,
		vita_gyro_active(&gyro_config, pad.buttons, pad_in_menus() || vita_guide_capturing));
	if (gyro_config.mode == VITA_GYRO_HOLD && !pad_in_menus() && !vita_guide_capturing)
		pad.buttons &= ~gyro_config.button;
	/* (what the chord and the gyro's button took is taken from a paired controller's own buttons too) */
	pad.full &= pad.buttons | VITA_BUTTON_L1 | VITA_BUTTON_R1;
	/* the buttons and the touch zones held as the Xbox's buttons
	(vita_controls.c): crouch is the left stick's click, which the Vita
	does not have; the settings' Crouch (input.crouch_toggle, Toggle by
	default) makes a press crouch and the next one stand */
	/* (Forge's monitor, port/linux/game/forge.c: D-pad down flies down
	while it is held, never latched by the crouch toggle; the touch zones,
	whose buttons (a weapon switch, a grenade) would be the monitor's
	delete or copy, are off, as the design has them in Forge) */
	if (forge_monitor_flying)
	{
		struct vita_controls_config flying = controls;

		flying.crouch_toggle = 0;
		vita_controls_map(&flying, &controls_state, pad.buttons, 0, pad_in_menus(), &output);
	}
	else
	{
		int menus = command_menu_pad || vita_guide_capturing ? VITA_MAP_MENUS : pad_in_menus();

		pad_original = pad_is_original(&pad);
		if (pad_original)
			vita_controls_map_pad(&controls, &controls_state, pad.full, menus, &output);
		else
			vita_controls_map(&controls, &controls_state, pad.buttons, pad.touch, menus, &output);
		pad_log(&pad, &output, menus);
	}
	gamepad->wButtons |= (WORD)output.digital;
	for (index = 0; index < 8; index++)
		gamepad->bAnalogButtons[index] = output.analog[index];
	pad_sticks(&pad, gamepad);
	{
		/* ((debug) HALO_PAD_LOG=2: the sticks too, as read (after their rest) and as the game gets them, every 20th read) */
		static int wanted = -1, reads;

		if (wanted < 0)
			wanted = getenv("HALO_PAD_LOG") && atoi(getenv("HALO_PAD_LOG")) >= 2;
		if (wanted && ++reads % 20 == 0)
			platform_log("pad: sticks %u %u, %u %u -> %d %d, %d %d", pad.lx, pad.ly, pad.rx, pad.ry, gamepad->sThumbLX,
				gamepad->sThumbLY, gamepad->sThumbRX, gamepad->sThumbRY);
	}
}
