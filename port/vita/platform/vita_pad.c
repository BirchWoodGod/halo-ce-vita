/*
VITA_PAD.C

The Vita's controls as the Xbox controller on port 0, by default in Xita's
layout (the settings panel's Controls tab puts each Xbox button on another
Vita button and gives the touch zones Xbox buttons: vita_controls.c):
	Cross, Circle, Square, Triangle   A, B, X, Y
	L, R                              left trigger (grenade), right trigger (fire)
	Start, Select                     Start, Back
	sticks                            sticks
	D-pad                             the D-pad in menus; in play, which never
	                                  reads it: down left stick click (crouch),
	                                  up right stick click (zoom), left Black
	                                  (switch grenades), right White (flashlight)
The look stick takes Xita's settings: XV_LOOK_SENS (percent), XV_LOOK_CURVE
(2: squared), XV_INVERT_Y, and XV_DEADZONE (percent, both sticks).

Gyro aiming (the panel's Controls tab, vita_controls.h): what the Vita turned,
in play, waits here for the game's look code, which takes it once a frame
through vita_pad_gyro_look (port/linux/src/xinput_sdl.c halo_linux_mouse_look)
and adds it to the facing change as mouse aim is added, divided by the
zoom. In hold mode the gyro button only aims, in play.

The game's button icons (the panel's Button icons): vita_pad_button_glyph
tells the HUD (source/interface/hud_draw.c) the Vita button an Xbox button
is on now, the menus' or play's, with the settings read here.
*/

#include "platform.h"
#include "vita_controls.h"
#include "vita_host.h"
#include "ui_overlay.h"

#include <math.h>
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

/* (Warthog) Halo CE Vita's Command mode and Forge are not in the game:
their menus' layout and the monitor's flight never hold */
static const int command_menu_pad = 0;
static const int forge_monitor_flying = 0;

/* bumped when the settings change (vita_glue.c) */
extern volatile unsigned long halo_settings_generation;

/* the zoom level of a local player, NONE (-1) unzoomed (source/game/player_control.c) */
extern short player_control_get_zoom_level(short local_player_index);

/* the button icons' settings (the panel's Button icons, vita_controls.h):
whether they are PlayStation's, and the layout they follow, copied where
the settings are read (the pad's reader, which the panel's changes reach
first) for the HUD that draws them (vita_pad_button_glyph) */
static volatile int icons_playstation;
static struct vita_controls_config icons_controls;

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
		return 1;
#endif
	return vita_menus_active;
}

/* (the game's button icons, source/interface/hud_draw.c) the glyph of
the Vita button an Xbox button (the game's numbering, 0 to 15) is on now,
in the menus or in play: VITA_GLYPH_NONE while the icons are the Xbox's or
the button is on none */
int vita_pad_button_glyph(short gamepad_button)
{
	if (!icons_playstation)
		return VITA_GLYPH_NONE;
	return vita_button_glyph(&icons_controls, gamepad_button, pad_in_menus() || command_menu_pad);
}

/* (the engine's handheld prompts, hud_buttons.c) the overlay's picture
(UI_BUTTON_*) of the Vita button an Xbox button (the game's numbering, 0 to
15) is on now - the menus' fixed layout while a menu has the pad, else the
player's own -, whatever the button icons setting; -1 where the overlay has
no picture of that Vita button (the D-pad's up and down, a touch zone) or
the button is on none: the prompt keeps the map's picture or its word */
int platform_gamepad_prompt_button(short gamepad_button)
{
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

/* (the score hint, source/interface/hud_draw.c hud_vita_score_hint) the
glyph of the Vita button an Xbox button is on in play, whatever the button
icons are; VITA_GLYPH_NONE if on none, or before the settings are read */
int vita_pad_play_button_glyph(short gamepad_button)
{
	return vita_button_glyph(&icons_controls, gamepad_button, 0);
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

static void stick(unsigned char raw_x, unsigned char raw_y, int deadzone, int sensitivity, int curve, int invert,
	SHORT *out_x, SHORT *out_y)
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
	*out_x = (SHORT)x;
	*out_y = (SHORT)(invert ? -y : y);
}


/* the sticks' settings, and the zones' and the Xbox buttons' (the panel's
Controls tab): every player's */
static int deadzone = -1, sensitivity, curve, invert;
static struct vita_controls_config controls;

static void pad_sticks(const struct vita_host_pad *pad, XINPUT_GAMEPAD *gamepad)
{
	stick(pad->lx, pad->ly, deadzone, 100, 0, 0, &gamepad->sThumbLX, &gamepad->sThumbLY);
	stick(pad->rx, pad->ry, deadzone, sensitivity, curve, invert, &gamepad->sThumbRX, &gamepad->sThumbRY);
}

/* whether another player's controller is in the menus: the main menu's, or
in a game that player's own pause menu (vita_menus_active is the first
player's there) */
unsigned char ui_widgets_active_for_local_player(short controller_index);
int halo_main_menu_loaded(void);

static int player_in_menus(int player)
{
	return ui_widgets_active_for_local_player((short)player) || (vita_menus_active && halo_main_menu_loaded());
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
	static unsigned long settings_seen;
	struct vita_host_pad pad;
	struct vita_controls_output output;
	int index;

	/* (read again after a change in the settings panel) */
	if (deadzone < 0 || settings_seen != halo_settings_generation)
	{
		settings_seen = halo_settings_generation;
		deadzone = setting("XV_DEADZONE", 0, 0, 99);
		sensitivity = setting("XV_LOOK_SENS", 100, 0, 400);
		curve = setting("XV_LOOK_CURVE", 0, 0, 2);
		invert = setting("XV_INVERT_Y", 0, 0, 1);
		vita_controls_config_load(&controls);
		vita_gyro_config_load(&gyro_config);
		icons_controls = controls;
		icons_playstation = vita_button_icons_playstation();
	}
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
	vita_pad_raw_buttons = pad.buttons;
	vita_pad_raw_touch = pad.touch;
	/* the gyro, in play: in hold mode its button only aims */
	vita_gyro_accumulate(&gyro_state, &gyro_config, pad.gyro,
		vita_gyro_active(&gyro_config, pad.buttons, pad_in_menus() || vita_guide_capturing));
	if (gyro_config.mode == VITA_GYRO_HOLD && !pad_in_menus() && !vita_guide_capturing)
		pad.buttons &= ~gyro_config.button;
	/* the buttons and the touch zones held as the Xbox's buttons
	(vita_controls.c): crouch is the left stick's click, which the Vita
	does not have; HALO_CROUCH_TOGGLE (the panel's Crouch, on by default)
	makes a press crouch and the next one stand */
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
		vita_controls_map(&controls, &controls_state, pad.buttons, pad.touch,
			pad_in_menus() || command_menu_pad || vita_guide_capturing, &output);
	gamepad->wButtons |= (WORD)output.digital;
	for (index = 0; index < 8; index++)
		gamepad->bAnalogButtons[index] = output.analog[index];
	pad_sticks(&pad, gamepad);
}
