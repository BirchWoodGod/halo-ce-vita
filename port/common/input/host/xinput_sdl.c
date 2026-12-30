/*
XINPUT_SDL.C

Xbox controllers and the debug keyboard for the Linux build.

Port 0 is always connected: it is the keyboard and mouse, merged with the
first SDL gamepad when one is present. Further SDL gamepads take ports 1-3;
while one person plays the game (no menu up), they also drive port 0.

In the game the keyboard and mouse are a control scheme of their own
(port/linux/include/halo_keyboard.h): config.toml's [controls] bind each of
the player's actions to up to two keys, mouse buttons or wheel turns
(Settings > Controls Setup changes them), and the game takes the actions
held (halo_keyboard_actions) with the controller's. They press none of its
buttons, but for the pause menu's and the scoreboard's (Start and Back).

In the menus the keys drive the controller, to move about them:
	arrows           D-pad               W A S D          left stick
	space, enter     A                   escape, backspace B
	delete, E        X                   tab              Y
	F1               back                C                black (RB)
(keys held as the game and the menus switch count only once let go of), the
on-screen keyboard takes what is typed, and the mouse is free and drives a
pointer
(port/linux/include/halo_ui_pointer.h, source/interface/ui_widget.c).
F11 switches between fullscreen and the window, and F12 releases or
recaptures the mouse, always.

Mouse aim does not go through the right stick: the game's look code asks
halo_linux_mouse_look for the motion since its last call and adds it to the
stick's facing change, so aiming is direct rather than rate based.

The game's debug keyboard exists only for the console. Backquote (which
opens it) always reaches the keystroke queue, everything else only while
the console is open, since the game also polls a few keys directly (escape
returns to the main menu). While the console is open the keyboard does not
drive the controller.
*/

#include "../../../linux/src/platform.h"
#include "../../../linux/src/sdl_platform.h"
#include "../../../linux/src/port_config.h"
#include "../../../linux/src/touch_input.h"
#include "../../../linux/src/controller_layout.h"
#include "halo_keyboard.h"
#ifdef HALO_GUIDE
#include "../../../linux/src/guide_input.h"
#include "../../../linux/src/delta_input_rules.h"
#endif
#ifdef HALO_CAPTURE
#include "../../../linux/src/capture.h"
#endif
#include "../../../linux/game/network_rules.h"

#include <SDL3/SDL.h>
#if defined(SDL_PLATFORM_LINUX) && !defined(HALO_ANDROID)
#include "halo_xbox_pad_buttons.h"
#endif
#define HALO_PROMPT_SCHEME_FUNCTIONS
#include "halo_prompt_schemes.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORT_COUNT 4
#define VK_OEM_3_BACKQUOTE 0xc0

/* ---------- game hooks */

/* main/console.c */
extern unsigned char console_is_active(void);
/* (game_engine.c: whether the carnage report is shown) */
extern unsigned char game_engine_showing_postgame(void);
/* the host's policy on the mouse's aiming assist (network_distributed.c) */
extern unsigned char network_aim_assist_blocked(void);
/* port/linux/game/menu_functions.c: two or more players on this machine
(co-op, or split screen in a network game) */
extern unsigned char pc_menu_split_players(void);
/* ... whether the split screen setup's SELECT PROFILE is up, and whether a
controller has joined multiplayer on this machine (or plays in its game) */
extern unsigned char pc_menu_split_setup_shown(void);
extern unsigned char pc_menu_controller_joined(short controller);

/* ---------- device tables */

XPP_DEVICE_TYPE XDEVICE_TYPE_GAMEPAD_TABLE;
XPP_DEVICE_TYPE XDEVICE_TYPE_MEMORY_UNIT_TABLE;
XPP_DEVICE_TYPE XDEVICE_TYPE_DEBUG_KEYBOARD_TABLE;

struct controller
{
	BOOL open;
	DWORD packet_number;
	XINPUT_GAMEPAD previous;
};

static struct controller controllers[PORT_COUNT];
static struct controller keyboard_device;
static DWORD reported_gamepads = 0;
static BOOL reported_keyboard = FALSE;

/* ---------- mouse */

static pthread_mutex_t mouse_lock = PTHREAD_MUTEX_INITIALIZER;
static float mouse_pending_x, mouse_pending_y;
static unsigned long mouse_polls_unconsumed = 0;
static float mouse_wheel_accumulated = 0.0f;
/* the wheel's turn for the console's scrollback (halo_console_wheel_steps),
whether the mouse is captured or not */
static float console_wheel_accumulated = 0.0f;
/* the wheel's switch (wheel_update): when the wheel last moved, until when
Y is held, and whether a scroll is under way */
static Uint64 wheel_moved_ms = 0;
static Uint64 wheel_press_until_ms = 0;
static BOOL wheel_scrolling = FALSE;
/* the way the scroll under way turns: 1 up (away), -1 down */
static int wheel_direction = 0;
/* when port 0's aim last moved, by the mouse and by the right stick
(halo_linux_mouse_aiming) */
static Uint64 mouse_aimed_ms = 0;
static Uint64 stick_aimed_ms = 0;
/* (and when a touch screen last looked: Android) */
static Uint64 touch_aimed_ms = 0;

/* the right stick's deflection that counts as aiming with it, clear of a
worn stick's drift */
#define STICK_AIMING_DEFLECTION 8000

/* (input.mouse_vertical_sensitivity, read with it) */
static float vertical_sensitivity = 1.0f;

static float mouse_sensitivity(void)
{
	static float sensitivity;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		sensitivity = (float)config_real("input.mouse_sensitivity");
		if (sensitivity <= 0.0f)
			sensitivity = 1.0f;
		vertical_sensitivity = (float)config_real("input.mouse_vertical_sensitivity");
		if (vertical_sensitivity <= 0.0f)
			vertical_sensitivity = sensitivity;
	}
	return sensitivity;
}

/* radians of yaw and pitch for the mouse motion since the last call; the
game adds these to the facing change of the player on gamepad 0 */
int halo_linux_mouse_look(short gamepad_index, float *yaw, float *pitch)
{
	/* radians per pixel of relative motion at sensitivity 1 */
	const float scale = 0.0022f;
	static int invert;
	static unsigned long read_at = (unsigned long)-1;
	float x, y;

	*yaw = 0.0f;
	*pitch = 0.0f;
	if (gamepad_index != 0)
		return FALSE;
	if (read_at != config_changes())
	{
		read_at = config_changes();
		invert = config_boolean("input.invert_mouse");
	}
	pthread_mutex_lock(&mouse_lock);
	x = mouse_pending_x;
	y = mouse_pending_y;
	mouse_pending_x = 0.0f;
	mouse_pending_y = 0.0f;
	mouse_polls_unconsumed = 0;
	pthread_mutex_unlock(&mouse_lock);
#if defined(HALO_ANDROID) || defined(HALO_ANDROID32)
	/* the touch controls' swipe; it is not the mouse's aiming
	(halo_linux_mouse_aiming), so a thumb keeps the stick's magnetism */
	touch_input_look(scale, yaw, pitch);
	if (*yaw != 0.0f || *pitch != 0.0f)
	{
		pthread_mutex_lock(&mouse_lock);
		touch_aimed_ms = SDL_GetTicks();
		pthread_mutex_unlock(&mouse_lock);
	}
#endif
	if (x == 0.0f && y == 0.0f)
		return *yaw != 0.0f || *pitch != 0.0f;
	*yaw += -x * scale * mouse_sensitivity();
	*pitch += (invert ? y : -y) * scale * vertical_sensitivity;
	return TRUE;
}

/* whether the player on the gamepad aims with the mouse (it moved after the
right stick last did) and input.mouse_aim_assist is off: then the view's
magnetism leaves them be (player_control.c); the bullets' autoaim stays */
int halo_linux_mouse_aiming(short gamepad_index)
{
	static int aim_assist;
	static unsigned long read_at = (unsigned long)-1;
	int aiming;

	if (gamepad_index != 0)
		return FALSE;
	if (read_at != config_changes())
	{
		read_at = config_changes();
		aim_assist = config_boolean("input.mouse_aim_assist");
	}
	/* the host's policy (network.block_mouse_aim_assist, network_distributed.c)
	turns the magnetism off for whoever aims with the mouse, whatever their
	own setting: the mouse aims unless the right stick (or a touch) did last,
	and no stick aiming at all is the mouse's, except before anything aimed
	with a controller connected (a pad player yet to touch the right stick) */
	if (network_aim_assist_blocked())
	{
		int gamepad_connected = SDL_HasGamepad() ? 1 : 0;

		pthread_mutex_lock(&mouse_lock);
		aiming = network_rules_mouse_is_aim_device(mouse_aimed_ms, stick_aimed_ms, touch_aimed_ms,
			gamepad_connected);
		pthread_mutex_unlock(&mouse_lock);
		return aiming;
	}
	if (aim_assist)
		return FALSE;
	pthread_mutex_lock(&mouse_lock);
	aiming = mouse_aimed_ms != 0 && mouse_aimed_ms >= stick_aimed_ms;
	pthread_mutex_unlock(&mouse_lock);
	return aiming;
}

/* the device the player last used (Controls Setup's page, and the button
prompts: platform_prompt_scheme): halo_prompt_schemes.h's, 0 the keyboard
(or mouse), 1 an Xbox-like pad, 2 a PlayStation pad, 3 a Nintendo pad, 4 a
Steam Deck, 6 a Steam Controller */
static int last_input_scheme = 1;
static BOOL last_input_seen = FALSE;
/* (the kind of pad used last, for prompts that never show keys) */
static int last_pad_scheme = 1;
#ifdef HALO_HALO2
/* split screen (halo_keyboard_prompts_player): the first player's own
devices are the keyboard, the mouse and the first port's pad; which of them
he used last (-1: none yet), whatever the other players' pads do. The port
sdl_gamepad_state is reading, and the first port's pad (NULL none) */
static int first_player_scheme = -1;
static int gamepad_state_port;
static SDL_Gamepad *first_port_pad;
/* the pad he may have used last, and its scheme: a pad's port can change
after it is used (the launcher's screen, platform_input_scheme_used, has no
ports; one pad is the first port's until a second player joins, and its A
can still be down from the launcher as the game starts), so it counts for
the first player only while it is the first port's pad, at the time his
prompts are asked for (halo_keyboard_prompts_player) */
static SDL_Gamepad *first_player_pad_pending;
static int first_player_pad_pending_scheme;
#define FIRST_PLAYER_USED(scheme) (first_player_scheme = (scheme), first_player_pad_pending = NULL)
#define FIRST_PLAYER_PAD_USED(pad, scheme) (first_player_pad_pending = (pad), first_player_pad_pending_scheme = (scheme))
#else
#define FIRST_PLAYER_USED(scheme) ((void)0)
#endif

int platform_input_scheme(void)
{
	/* (before any input: a pad if one is connected, else the keyboard; on
	Android the controller's, whose buttons its touch controls are drawn
	as) */
	if (!last_input_seen)
	{
#ifdef HALO_ANDROID
		return 1;
#else
		return SDL_HasGamepad() ? 1 : 0;
#endif
	}
	return last_input_scheme;
}

/* the device every button prompt is drawn for: the menus' (the Chupathingy
menus' and the code-drawn screens', ui_overlay.c; the Xbox and Gearbox
menus' pictures, menu_tags.c) and the HUD's (halo_keyboard_prompts). The
device used last, but with input.keyboard_prompts set to false (in
config.toml alone: the menus no longer have it) never the keyboard: the
controller's buttons always, as that setting's false was */
int platform_prompt_scheme(void)
{
	static int forced = -2;
	int scheme;

	/* (debug.prompt_device: one device's prompts whatever is used, for
	screenshots and tests) */
	if (forced == -2 && config_loaded_yet())
		forced = prompt_scheme_named(config_string("debug.prompt_device"));
	if (forced >= 0)
		return forced;
	scheme = platform_input_scheme();

	if (scheme == 0 && !config_boolean("input.keyboard_prompts"))
		return last_pad_scheme;
	return scheme;
}

/* a pad's scheme: by its type, but the Steam Deck's and the Steam
Controller's by Valve's numbers (halo_prompt_schemes.h) */
static int scheme_of(SDL_Gamepad *gamepad)
{
	int by_type;
	const char *steam_deck = SDL_getenv("SteamDeck");

	switch (SDL_GetGamepadType(gamepad))
	{
	case SDL_GAMEPAD_TYPE_PS3:
	case SDL_GAMEPAD_TYPE_PS4:
	case SDL_GAMEPAD_TYPE_PS5:
		by_type = PROMPT_SCHEME_PLAYSTATION;
		break;
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
		by_type = PROMPT_SCHEME_NINTENDO;
		break;
	default:
		by_type = PROMPT_SCHEME_XBOX;
		break;
	}
	return prompt_scheme_of_pad(by_type, SDL_GetGamepadVendor(gamepad), SDL_GetGamepadProduct(gamepad),
		steam_deck && !strcmp(steam_deck, "1"));
}

void platform_input_scheme_used(void *gamepad)
{
	if (gamepad)
	{
		last_pad_scheme = scheme_of((SDL_Gamepad *)gamepad);
		last_input_scheme = last_pad_scheme;
	}
	else
	{
		last_input_scheme = 0;
	}
	last_input_seen = TRUE;
#ifdef HALO_HALO2
	if (gamepad)
		FIRST_PLAYER_PAD_USED((SDL_Gamepad *)gamepad, last_input_scheme);
	else
#endif
		FIRST_PLAYER_USED(last_input_scheme);
}

/* collects the motion the game has not asked for yet; motion that nobody
consumes for a few polls (menus, cutscenes) is dropped so it cannot jerk
the view later */
static void mouse_poll(const struct platform_input_state *input)
{
	pthread_mutex_lock(&mouse_lock);
	if (++mouse_polls_unconsumed > 4)
	{
		mouse_pending_x = 0.0f;
		mouse_pending_y = 0.0f;
	}
	console_wheel_accumulated += input->mouse_wheel;
	if (!input->mouse_released)
	{
		int button;

		mouse_pending_x += input->mouse_dx;
		mouse_pending_y += input->mouse_dy;
		if (input->mouse_dx != 0.0f || input->mouse_dy != 0.0f)
			mouse_aimed_ms = SDL_GetTicks();
		/* (the mouse used, not nudged: the prompts show the keyboard's) */
		for (button = 1; button < PLATFORM_MOUSE_BUTTON_COUNT && !input->mouse_buttons[button]; button++)
			;
		if (button < PLATFORM_MOUSE_BUTTON_COUNT || input->mouse_wheel != 0.0f ||
			fabsf(input->mouse_dx) + fabsf(input->mouse_dy) > 8.0f)
		{
			last_input_scheme = 0;
			last_input_seen = TRUE;
			FIRST_PLAYER_USED(0);
		}
		/* (the wheel scrolls the console while it is open, never the
		weapons) */
		if (!console_is_active())
		{
			mouse_wheel_accumulated += input->mouse_wheel;
			if (input->mouse_wheel != 0.0f)
				wheel_moved_ms = SDL_GetTicks();
		}
	}
	pthread_mutex_unlock(&mouse_lock);
}

/* ---------- keyboard and mouse as a controller */

static BYTE analog(BOOL down)
{
	return down ? 0xff : 0x00;
}

/* the game's on-screen keyboard is up (platform_text_typing): the keys type
into it (XInputDebugGetKeystroke passes them to the game), but for the
arrows, which move about it, enter (Done, once let go of since it came up)
and escape (cancel) */
static BOOL text_typing;
static BOOL text_typing_enter_armed;
static BOOL text_typing_enter_blocked;
/* (the on-screen keyboard's, and a menu's text field's: menu_functions.c) */
static BOOL text_typing_keyboard, text_typing_field;

static void text_typing_update(void)
{
	BOOL typing = text_typing_keyboard || text_typing_field;

	if (typing && !text_typing)
		text_typing_enter_armed = FALSE;
	if (!typing && text_typing)
		text_typing_enter_blocked = TRUE;
	text_typing = typing;
}

void platform_text_typing(int typing)
{
	text_typing_keyboard = typing != 0;
	text_typing_update();
}

void platform_text_field(int typing)
{
	text_typing_field = typing != 0;
	text_typing_update();
}

static void typing_gamepad(const struct platform_input_state *input, XINPUT_GAMEPAD *pad)
{
	const unsigned char *k = input->keys;
	BOOL enter = k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER];

	if (k[SDL_SCANCODE_UP]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
	if (k[SDL_SCANCODE_DOWN]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
	if (k[SDL_SCANCODE_LEFT]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
	if (k[SDL_SCANCODE_RIGHT]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
	if (!enter)
		text_typing_enter_armed = TRUE;
	else if (text_typing_enter_armed)
		pad->wButtons |= XINPUT_GAMEPAD_START;
	pad->bAnalogButtons[XINPUT_GAMEPAD_B] |= analog(k[SDL_SCANCODE_ESCAPE]);
}

#ifdef HALO_CAPTURE
static int capture_key(int clip);
#endif

/* whether a key is one that takes a screenshot or a clip (Print Screen,
controls.screenshot's, controls.clip's): pressing one is not using the
keyboard, so the prompts stay the controller's */
static BOOL capture_scancode(int scancode)
{
#ifdef HALO_CAPTURE
	return scancode == SDL_SCANCODE_PRINTSCREEN || scancode == capture_key(0) || scancode == capture_key(1);
#else
	(void)scancode;
	return FALSE;
#endif
}

static void keyboard_gamepad(const struct platform_input_state *input, XINPUT_GAMEPAD *pad)
{
	const unsigned char *k = input->keys;
	BOOL mouse = !input->mouse_released;
	const unsigned char *m = input->mouse_buttons;
	int x = 0, y = 0;
	BOOL enter = k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER];

	/* The Enter that finished typing must be released before it can
	   activate the menu underneath the keyboard. */
	if (!enter)
		text_typing_enter_blocked = FALSE;

	{
		int scancode;

		/* (not a system shortcut: Command held, as a screenshot's; not the
		screenshot's and clip's keys; and the modifiers alone do not count) */
		for (scancode = SDL_SCANCODE_A; scancode < SDL_SCANCODE_LCTRL && !k[SDL_SCANCODE_LGUI] &&
			!k[SDL_SCANCODE_RGUI]; scancode++)
		{
			if (k[scancode] && !capture_scancode(scancode))
			{
				last_input_scheme = 0;
				last_input_seen = TRUE;
				FIRST_PLAYER_USED(0);
				break;
			}
		}
	}
	if (text_typing)
	{
		typing_gamepad(input, pad);
		return;
	}

	if (k[SDL_SCANCODE_D]) x++;
	if (k[SDL_SCANCODE_A]) x--;
	if (k[SDL_SCANCODE_W]) y++;
	if (k[SDL_SCANCODE_S]) y--;
	if (x || y)
	{
		/* full deflection, diagonals on the unit circle */
		float length = (x && y) ? 0.70710678f : 1.0f;

		pad->sThumbLX = (SHORT)(x * 32767 * length);
		pad->sThumbLY = (SHORT)(y * 32767 * length);
	}

	if (k[SDL_SCANCODE_UP]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
	if (k[SDL_SCANCODE_DOWN]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
	if (k[SDL_SCANCODE_LEFT]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
	if (k[SDL_SCANCODE_RIGHT]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
	if (k[SDL_SCANCODE_F1]) pad->wButtons |= XINPUT_GAMEPAD_BACK;
	/* (and F2 Start, beside it as the pad's two are: Online Games' My
	Profile; escape is B) */
	if (k[SDL_SCANCODE_F2]) pad->wButtons |= XINPUT_GAMEPAD_START;

	/* (escape backs out, as backspace does: the pause menu's B resumes the
	game, the main menu's asks to quit; Start would choose, as A does) */
	pad->bAnalogButtons[XINPUT_GAMEPAD_A] |= analog(k[SDL_SCANCODE_SPACE] ||
		(enter && !text_typing_enter_blocked));
	pad->bAnalogButtons[XINPUT_GAMEPAD_B] |= analog(k[SDL_SCANCODE_ESCAPE] || k[SDL_SCANCODE_BACKSPACE] ||
		(mouse && m[SDL_BUTTON_X1]));
#ifdef HALO_ANDROID
	/* the system back key (gesture or button) backs out of menus */
	pad->bAnalogButtons[XINPUT_GAMEPAD_B] |= analog(k[SDL_SCANCODE_AC_BACK]);
#endif
	pad->bAnalogButtons[XINPUT_GAMEPAD_X] |= analog(k[SDL_SCANCODE_DELETE] || k[SDL_SCANCODE_E]);
	pad->bAnalogButtons[XINPUT_GAMEPAD_Y] |= analog(k[SDL_SCANCODE_TAB]);
	/* (Online Games' Link Profile: browser_screen.c) */
	pad->bAnalogButtons[XINPUT_GAMEPAD_BLACK] |= analog(k[SDL_SCANCODE_C]);
	/* (and Q, the left bumper's: the game type editor's pages, with C) */
	pad->bAnalogButtons[XINPUT_GAMEPAD_WHITE] |= analog(k[SDL_SCANCODE_Q]);
	/* (X, the right trigger's: Online Games' next sort, ui_overlay.c's key
	cap for it) */
	pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] |= analog(k[SDL_SCANCODE_X]);
}

static BOOL chat_typing;

#ifdef HALO_GUIDE
/* ---------- the Guide's input (guide_input.h): while it is open, the
first player's keyboard and controllers drive it alone */

static BOOL guide_capture;
static unsigned int guide_held;
/* the buttons held as it closed (XINPUT_GAMEPAD_* masks, and a bit for
each analog button), up for the game until let go of */
static WORD guide_released_buttons;
static unsigned int guide_released_analog;

/* CONFIRM BUTTON: RIGHT while the Guide itself has the input
(platform_guide_confirm_swap); never for the others that take it the
Guide's way (the Forge menu, the halt screen) */
static BOOL guide_confirm_swap;

void platform_guide_confirm_swap(int swap)
{
	guide_confirm_swap = swap != 0;
}

void platform_guide_capture(int capture)
{
	guide_capture = capture != 0;
	/* (whoever takes it now: unswapped until the Guide says otherwise) */
	guide_confirm_swap = FALSE;
	if (!guide_capture)
		guide_held = 0;
}

unsigned int platform_guide_held(void)
{
	return guide_capture ? guide_held : 0;
}

/* the asks to open or close it (platform_guide_toggles) */
static int guide_toggles;

int platform_guide_toggles(void)
{
	int toggles = guide_toggles;

	guide_toggles = 0;
	return toggles;
}

/* controls.delta's keys, read again when config.toml changes: whether one
of them is down now */
static BOOL guide_key_down(const struct platform_input_state *input)
{
	static unsigned long read_at = (unsigned long)-1;
	static int keys[DELTA_KEYS_MOST], key_count;
	int index;

	if (read_at != config_changes())
	{
		char names[DELTA_KEYS_MOST][DELTA_KEY_NAME_SIZE];
		int count = delta_keys_split(config_string("controls.delta"), names, DELTA_KEYS_MOST);

		read_at = config_changes();
		key_count = 0;
		for (index = 0; index < count; index++)
		{
			int key = halo_input_from_name(names[index]);

			/* (a key alone, not a mouse button; never the console's `) */
			if (key >= 0 && key < SDL_SCANCODE_COUNT && key != SDL_SCANCODE_GRAVE)
				keys[key_count++] = key;
		}
	}
	for (index = 0; index < key_count; index++)
	{
		if (input->keys[keys[index]])
			return TRUE;
	}
	return FALSE;
}

/* the asks to open or close the Guide this poll: its key and the Guide
button pressed, Back held in the menus with delta.hold_back (pad: port 0's,
everything merged). The Guide is the first player's: only their gamepads
(port 0's, and those sharing its player) ask, never split screen's others,
and nothing opens it over chat's or a field's typing */
#ifdef HALO_CAPTURE
/* capture_asks': the capture buttons' Back and a stick held, taken from the
menus (and from DELTA's hold of Back) */
static BOOL capture_combination;
#endif

static void guide_asks(const struct platform_input_state *input, SDL_Gamepad *gamepads[], int count,
	XINPUT_GAMEPAD *pad)
{
	static BOOL key_was, button_was;
	static struct delta_back_hold back_hold;
	int index, back;
#ifdef HALO_HALO2
	int back_was_down;
#endif
	BOOL typing_free = guide_capture || (!chat_typing && !text_typing);
	BOOL key_down = !console_is_active() && typing_free && guide_key_down(input);
	BOOL button_down = FALSE;

	if (key_down && !key_was)
		guide_toggles++;
	key_was = key_down;
	if (config_boolean("controls.delta_button") && typing_free && !console_is_active())
	{
		for (index = 0; index < count; index++)
			button_down = button_down || (gamepads[index] && SDL_GetGamepadButton(gamepads[index], SDL_GAMEPAD_BUTTON_GUIDE));
	}
#if defined(HALO_ANDROID) || defined(HALO_ANDROID32)
	/* (the touch controls' Guide: a button of its own, which the player can
	hide, so not GUIDE BUTTON's, controls.delta_button) */
	if (typing_free && !console_is_active())
		button_down = button_down || touch_input_guide_held();
#endif
	if (button_down && !button_was)
		guide_toggles++;
	button_was = button_down;
	/* (Back held in the menus, once a hold; never in a game, where Back is
	the scoreboard. While it is down the menus don't get it: a tap reaches
	them once let go, a hold never, so the main menu's Back doesn't quit
	under DELTA) */
#ifdef HALO_CAPTURE
	/* (Back taken by the capture buttons: their press is no hold and no tap,
	cleared from the pad before this read it) */
	if (capture_combination)
		delta_back_hold_cancel(&back_hold);
#endif
#ifdef HALO_HALO2
	back_was_down = (pad->wButtons & XINPUT_GAMEPAD_BACK) != 0;
#endif
	back = delta_back_hold_step(&back_hold, (pad->wButtons & XINPUT_GAMEPAD_BACK) != 0,
		!guide_capture && input->menus && config_boolean("delta.hold_back"), (unsigned long)SDL_GetTicks());
	if (back & DELTA_BACK_OPEN)
		guide_toggles++;
	if (back & DELTA_BACK_PASS)
		pad->wButtons |= XINPUT_GAMEPAD_BACK;
	else
		pad->wButtons &= (WORD)~XINPUT_GAMEPAD_BACK;
#ifdef HALO_HALO2
	/* (port, the Halo 2 / Halo 3 build: Back and Start held together a second
	open DELTA, for where Steam or the desktop takes the Guide button; the
	pair is kept from the games - delta_input_rules.h. Read from the pad as
	it came, before the hold of Back above took Back from it, so a hold in
	the menus with delta.hold_back still counts. HALO_DELTA_BACK_START=0: off) */
	{
		static struct delta_back_start back_start;
		static int off = -1;
		int pair;

		if (off < 0)
			off = getenv("HALO_DELTA_BACK_START") && getenv("HALO_DELTA_BACK_START")[0] == '0';
		pair = off ? 0 : delta_back_start_step(&back_start, back_was_down, (pad->wButtons & XINPUT_GAMEPAD_START) != 0,
			typing_free && !console_is_active(), (unsigned long)SDL_GetTicks());
		if (pair & DELTA_BACK_START_OPEN)
		{
			platform_log("delta: Back and Start held: the Delta Guide");
			guide_toggles++;
		}
		if (pair & DELTA_BACK_START_TAKE)
		{
			pad->wButtons &= (WORD)~(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_START);
			delta_back_hold_cancel(&back_hold);
		}
	}
#endif
}

#ifdef HALO_CAPTURE
/* controls.screenshot's and controls.clip's keys, read again when
config.toml changes (-1: none) */
static int capture_key(int clip)
{
	static unsigned long read_at = (unsigned long)-1;
	static int keys[2] = { -1, -1 };

	if (read_at != config_changes())
	{
		int index;

		read_at = config_changes();
		for (index = 0; index < 2; index++)
		{
			keys[index] = halo_input_from_name(config_string(index ? "controls.clip" : "controls.screenshot"));
			if (keys[index] < 0 || keys[index] >= SDL_SCANCODE_COUNT)
				keys[index] = -1;
		}
	}
	return keys[clip ? 1 : 0];
}

/* a screenshot or a clip asked for this poll: Print Screen or
controls.screenshot's key, controls.clip's (neither while typing, should it
be a letter's), or with controls.capture_buttons the first player's Share
button or Back with the right stick pressed, and Back with the left stick
for a clip. Back and the sticks' clicks of those, until Back is let go,
are the capture's alone: the menus and DELTA's hold of Back do not get
them (pad) */
static void capture_asks(const struct platform_input_state *input, SDL_Gamepad *gamepads[], int count,
	XINPUT_GAMEPAD *pad)
{
	static BOOL shot_was, clip_was;
	BOOL combination = capture_combination;
	BOOL back_held = FALSE;
	int shot_key = capture_key(0), clip_key = capture_key(1), index;
	BOOL typing = chat_typing || text_typing || console_is_active();
	BOOL shot_down = input->keys[SDL_SCANCODE_PRINTSCREEN] || (shot_key >= 0 && input->keys[shot_key] && !typing);
	BOOL clip_down = clip_key >= 0 && input->keys[clip_key] && !typing;

	if (config_boolean("controls.capture_buttons"))
	{
		for (index = 0; index < count; index++)
		{
			SDL_Gamepad *gamepad = gamepads[index];
			BOOL back = gamepad && SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_BACK);

			if (gamepad && (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_MISC1) ||
				(back && SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_STICK))))
			{
				shot_down = TRUE;
			}
			if (back && SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_LEFT_STICK))
				clip_down = TRUE;
			if (back && (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_LEFT_STICK) ||
				SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_STICK)))
			{
				combination = TRUE;
			}
			back_held = back_held || back;
		}
	}
	if (!back_held)
		combination = FALSE;
	capture_combination = combination;
	if (combination)
		pad->wButtons &= (WORD)~(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB);
	if (shot_down && !shot_was)
		capture_request_screenshot();
	shot_was = shot_down;
	if (clip_down && !clip_was)
		capture_request_clip();
	clip_was = clip_down;
}

#endif
/* the keyboard's Enter and Escape this poll, while the Guide has the
first player's input (kept out of CONFIRM BUTTON's swap) */
static BYTE guide_key_a, guide_key_b;

/* the keyboard, as the Guide reads it */
static void guide_keyboard(const struct platform_input_state *input, XINPUT_GAMEPAD *pad)
{
	const unsigned char *k = input->keys;

	/* (a text box of the Guide's: the letters type, so only the arrows,
	enter and escape are the Guide's) */
	if (text_typing)
	{
		if (k[SDL_SCANCODE_UP]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
		if (k[SDL_SCANCODE_DOWN]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
		pad->bAnalogButtons[XINPUT_GAMEPAD_A] |= analog(k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER]);
		pad->bAnalogButtons[XINPUT_GAMEPAD_B] |= analog(k[SDL_SCANCODE_ESCAPE]);
		return;
	}

	if (k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_UP;
	if (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
	if (k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
	if (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) pad->wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
	pad->bAnalogButtons[XINPUT_GAMEPAD_A] |= analog(k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_KP_ENTER] ||
		k[SDL_SCANCODE_SPACE]);
	pad->bAnalogButtons[XINPUT_GAMEPAD_B] |= analog(k[SDL_SCANCODE_ESCAPE] || k[SDL_SCANCODE_BACKSPACE]);
#ifdef HALO_ANDROID
	pad->bAnalogButtons[XINPUT_GAMEPAD_B] |= analog(k[SDL_SCANCODE_AC_BACK]);
#endif
	pad->bAnalogButtons[XINPUT_GAMEPAD_X] |= analog(k[SDL_SCANCODE_M]);
	pad->bAnalogButtons[XINPUT_GAMEPAD_Y] |= analog(k[SDL_SCANCODE_TAB]);
	pad->bAnalogButtons[XINPUT_GAMEPAD_WHITE] |= analog(k[SDL_SCANCODE_Q]);
	pad->bAnalogButtons[XINPUT_GAMEPAD_BLACK] |= analog(k[SDL_SCANCODE_E]);
	pad->bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] |= analog(k[SDL_SCANCODE_PAGEUP]);
	pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] |= analog(k[SDL_SCANCODE_PAGEDOWN]);
}

/* (an analog button counts as held past a third of its travel) */
#define GUIDE_ANALOG_HELD 0x50

/* port 0's state, after everything is merged into it: the Guide's while it
is open (the game gets a controller at rest), and what was held as it
closed kept up until let go of */
static void guide_take(XINPUT_GAMEPAD *pad)
{
	static BOOL was_capturing;
	int index;

	if (guide_capture)
	{
		unsigned int held = 0;

		if ((pad->wButtons & XINPUT_GAMEPAD_DPAD_UP) || pad->sThumbLY > 16000) held |= GUIDE_INPUT_UP;
		if ((pad->wButtons & XINPUT_GAMEPAD_DPAD_DOWN) || pad->sThumbLY < -16000) held |= GUIDE_INPUT_DOWN;
		if ((pad->wButtons & XINPUT_GAMEPAD_DPAD_LEFT) || pad->sThumbLX < -16000) held |= GUIDE_INPUT_LEFT;
		if ((pad->wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) || pad->sThumbLX > 16000) held |= GUIDE_INPUT_RIGHT;
		if (pad->wButtons & XINPUT_GAMEPAD_START) held |= GUIDE_INPUT_START;
		if (pad->wButtons & XINPUT_GAMEPAD_BACK) held |= GUIDE_INPUT_BACK;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_A] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_A;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_B] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_B;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_X] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_X;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_Y] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_Y;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_WHITE] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_LEFT_BUMPER;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_BLACK] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_RIGHT_BUMPER;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_LEFT_TRIGGER;
		if (pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] > GUIDE_ANALOG_HELD) held |= GUIDE_INPUT_RIGHT_TRIGGER;
		guide_held = held;
		/* (and what is held as it closes, up afterwards) */
		guide_released_buttons = pad->wButtons;
		guide_released_analog = 0;
		for (index = 0; index < 8; index++)
		{
			if (pad->bAnalogButtons[index] > 8)
				guide_released_analog |= 1u << index;
		}
		memset(pad, 0, sizeof(*pad));
		was_capturing = TRUE;
		return;
	}
	if (!was_capturing)
		return;
	guide_released_buttons &= pad->wButtons;
	pad->wButtons &= (WORD)~guide_released_buttons;
	for (index = 0; index < 8; index++)
	{
		if (!(guide_released_analog & (1u << index)))
			continue;
		if (pad->bAnalogButtons[index] > 8)
			pad->bAnalogButtons[index] = 0;
		else
			guide_released_analog &= ~(1u << index);
	}
	if (!guide_released_buttons && !guide_released_analog)
		was_capturing = FALSE;
}
#endif

/* the keys held when the game and the menus switch, or text chat's line or
log opens or closes, count as up until let go of: the escape that opens the
pause menu does not also back out of it, nor the one that closes it (or the
chat's line) pause the game again, nor the enter that sends a line press
anything */
static void keys_held_over_switch(struct platform_input_state *input)
{
	static unsigned char held[SDL_SCANCODE_COUNT];
	static int menus = -1;
	int scancode;
	int now = (input->menus != FALSE) | (chat_typing ? 2 : 0);

#ifdef HALO_GUIDE
	/* (the Guide opening or closing too) */
	now |= guide_capture ? 4 : 0;
#endif

	if (menus != now)
	{
		menus = now;
		memcpy(held, input->keys, sizeof(held));
	}
	for (scancode = 0; scancode < SDL_SCANCODE_COUNT; scancode++)
	{
		if (!input->keys[scancode])
			held[scancode] = 0;
		else if (held[scancode])
			input->keys[scancode] = 0;
	}
}

/* ---------- the keyboard and mouse's own controls */

#define MAXIMUM_BINDINGS 2

static const char *const binding_settings[NUMBER_OF_HALO_KEYBOARD_ACTIONS] =
{
	"controls.move_forward", "controls.move_backward", "controls.strafe_left", "controls.strafe_right",
	"controls.jump", "controls.crouch", "controls.fire", "controls.throw_grenade", "controls.melee",
	"controls.reload", "controls.zoom", "controls.switch_weapon", "controls.switch_grenade", "controls.action",
	"controls.flashlight", "controls.scoreboard", "controls.pause", "controls.chat_all", "controls.chat_team",
	"controls.chat_log", "controls.push_to_talk", "controls.voice_channel", "controls.vehicle_secondary_fire",
	"controls.walk",
#ifdef HALO_HALO2
	/* (Halo 2 and Halo 3 modes' own: binding_setting names each game's) */
	NULL, NULL, NULL,
#endif
};

static const struct
{
	const char *name;
	int input;
} named_inputs[] =
{
	/* (SDL's names are "," and "Keypad ,", which a list of bindings, split
	at commas, cannot hold) */
	{ "Comma", SDL_SCANCODE_COMMA },
	{ "Keypad Comma", SDL_SCANCODE_KP_COMMA },
	/* (SDL's is "\\", which a TOML string holds only escaped: controls.delta's
	Mac default names it) */
	{ "Backslash", SDL_SCANCODE_BACKSLASH },
	{ "Mouse Left", INPUT_MOUSE + SDL_BUTTON_LEFT },
	{ "Mouse Right", INPUT_MOUSE + SDL_BUTTON_RIGHT },
	{ "Mouse Middle", INPUT_MOUSE + SDL_BUTTON_MIDDLE },
	{ "Mouse 4", INPUT_MOUSE + SDL_BUTTON_X1 },
	{ "Mouse 5", INPUT_MOUSE + SDL_BUTTON_X2 },
	{ "Wheel", INPUT_WHEEL },
	{ "Wheel Up", INPUT_WHEEL_UP },
	{ "Wheel Down", INPUT_WHEEL_DOWN },
};

/* the bindings, read again when config.toml changes; -1 for none */
static int bindings[NUMBER_OF_HALO_KEYBOARD_ACTIONS][MAXIMUM_BINDINGS];
static unsigned long bindings_read_at = (unsigned long)-1;
static unsigned long keyboard_actions_held;
/* the number keys 1 to 9 down with the actions (bit 0 for 1) */
static unsigned long number_keys_held;
/* B and the menus' back keys down with the actions (halo_keyboard_game_menu_keys) */
static unsigned long game_menu_keys_held;
/* the letter keys down while the menus have the keyboard (bit 0 A to bit 25
Z: halo_keyboard_menu_letters) */
static unsigned long menu_letters_held;

/* Forge's monitor's keys (halo_keyboard.h's halo_forge_key), read as the
actions' are */
static const char *const forge_binding_settings[NUMBER_OF_HALO_FORGE_KEYS] =
{
	"controls.forge_up", "controls.forge_down", "controls.forge_fast", "controls.forge_grab", "controls.forge_rotate",
	"controls.forge_nearer", "controls.forge_farther", "controls.forge_copy", "controls.forge_delete",
	"controls.forge_upright", "controls.forge_speed", "controls.forge_nudge", "controls.forge_menu",
	"controls.forge_monitor",
};
static int forge_bindings[NUMBER_OF_HALO_FORGE_KEYS][MAXIMUM_BINDINGS];
static unsigned long forge_keys_held;

/* the setting that names an action's keys: [controls]', and for the actions
only Halo 2 and Halo 3 modes have, the game's own table's (NULL: no such
action in the game being played, Halo's own among them) */
static const char *binding_setting(int action)
{
#ifdef HALO_HALO2
	extern int halo2_mode_game(void);
	int game = halo2_mode_game();

	switch (action)
	{
	case HALO_KEYBOARD_DUAL_WIELD:
		return game == 3 ? "controls_halo3.dual_wield" : game ? "controls_halo2.dual_wield" : NULL;
	case HALO_KEYBOARD_FIRE_LEFT:
		return game == 3 ? "controls_halo3.fire_left" : game ? "controls_halo2.fire_left" : NULL;
	case HALO_KEYBOARD_EQUIPMENT:
		return game == 3 ? "controls_halo3.equipment" : NULL;
	case HALO_KEYBOARD_RELOAD_LEFT:
		return game == 3 ? "controls_halo3.reload_left" : game ? "controls_halo2.reload_left" : NULL;
	default:
		break;
	}
#ifndef HALO_CONSOLE_NO_CONTROLS
	/* ([controls]' actions: the game's own table's keys where it names any,
	[controls_halo2] or [controls_halo3]; else [controls]', as in Halo) */
	return config_game_binding(halo2_mode_game(), binding_settings[action]);
#endif
#endif
	return binding_settings[action];
}

/* (the C library's case: SDL's string functions are not the Android
guest's) */
static int same_name(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
	{
		if ((*a >= 'a' && *a <= 'z' ? *a - 32 : *a) != (*b >= 'a' && *b <= 'z' ? *b - 32 : *b))
			return FALSE;
	}
	return *a == *b;
}

int halo_input_from_name(const char *name)
{
	SDL_Scancode scancode;
	size_t index;

	for (index = 0; index < sizeof(named_inputs) / sizeof(named_inputs[0]); index++)
	{
		if (same_name(name, named_inputs[index].name))
			return named_inputs[index].input;
	}
	/* (the other mouse buttons, as halo_input_name names them) */
	if (!strncmp(name, "Mouse ", 6) && name[6] >= '1' && name[6] <= '9' && !name[7] &&
		name[6] - '0' < PLATFORM_MOUSE_BUTTON_COUNT)
	{
		return INPUT_MOUSE + (name[6] - '0');
	}
	scancode = SDL_GetScancodeFromName(name);
	return scancode != SDL_SCANCODE_UNKNOWN ? (int)scancode : -1;
}

void halo_input_name(int input, char *name, size_t size)
{
	size_t index;

	for (index = 0; index < sizeof(named_inputs) / sizeof(named_inputs[0]); index++)
	{
		if (named_inputs[index].input == input)
		{
			snprintf(name, size, "%s", named_inputs[index].name);
			return;
		}
	}
	if (input >= 0 && input < SDL_SCANCODE_COUNT && *SDL_GetScancodeName((SDL_Scancode)input))
		snprintf(name, size, "%s", SDL_GetScancodeName((SDL_Scancode)input));
	else if (input >= INPUT_MOUSE && input < INPUT_WHEEL)
		snprintf(name, size, "Mouse %d", input - INPUT_MOUSE);
	else
		snprintf(name, size, "%s", "");
}

/* a binding's name as the keyboard's layout labels the key: config.toml
names a key by where it sits (its scancode, named as on a US keyboard), so
WASD stays under the fingers on any layout, as Halo PC's DirectInput keys
did, but the menus show what is printed on it: the zoom key "Z" (the key
right of the left Shift) shows as Y on a German keyboard. A key with no
character of its own (Space, Left Shift, the keypad's) keeps its name, as
does one whose character the menus' font has not (beyond Latin-1). */
void halo_input_shown_name(const char *binding, char *shown, size_t size)
{
	int input = halo_input_from_name(binding);
	SDL_Keycode key;

	snprintf(shown, size, "%s", binding);
#ifdef HALO_ANDROID
	/* (the Android guest's SDL has no keyboard layouts to ask: the US
	names, which match a hardware keyboard's usual labels there) */
	(void)input;
	(void)key;
	return;
#else
	if (input < 0 || input >= SDL_SCANCODE_COUNT)
		return;
	/* (as in key events: the French number row shows its numbers, and a
	non-Latin layout's letters the US ones) */
	key = SDL_GetKeyFromScancode((SDL_Scancode)input, SDL_KMOD_NONE, true);
	if (key == ',')
		snprintf(shown, size, "%s", "Comma");
	else if (key > ' ' && key < 0x7f)
		snprintf(shown, size, "%c", key >= 'a' && key <= 'z' ? (char)(key - 'a' + 'A') : (char)key);
	else if (key >= 0xa1 && key <= 0xff && size >= 2)
	{
		/* (Latin-1, a byte the menus take as its character; the small
		letters made capitals but for sharp s and y with diaeresis) */
		if (key >= 0xe0 && key <= 0xfe && key != 0xf7)
			key -= 0x20;
		shown[0] = (char)key;
		shown[1] = 0;
	}
#endif
}

/* the key of an action, as the menus show it (halo_input_shown_name): its
first binding; 0 for an action with none */
int halo_keyboard_action_shown(int action, char *shown, unsigned long size)
{
	char binding[64];
	const char *text;
	size_t length;

	if (action < 0 || action >= NUMBER_OF_HALO_KEYBOARD_ACTIONS || !size)
		return 0;
	if (!binding_setting(action))
		return 0;
	text = config_string(binding_setting(action));
	text += strspn(text, " ");
	length = strcspn(text, ",");
	while (length && text[length - 1] == ' ')
		length--;
	if (!length || length >= sizeof(binding))
		return 0;
	memcpy(binding, text, length);
	binding[length] = 0;
	halo_input_shown_name(binding, shown, size);
	return shown[0] != 0;
}

/* the game's button prompts show the keyboard's keys (Halo PC's) in place
of the controller's buttons while the keyboard or mouse was used last (or,
before any input, on the desktop with no controller connected):
platform_prompt_scheme's. Android's touch controls are drawn as the
controller's buttons, and touches leave the prompts the controller's; a
keyboard or mouse used there shows its keys too. */
int halo_keyboard_prompts(void)
{
	return platform_prompt_scheme() == 0;
}

#ifdef HALO_HALO2
/* the same for one player of a split screen game (Halo 2 and Halo 3 modes'
prompts): the first player's show the keys while the keyboard or mouse is
the one of his own devices he used last - another player's controller does
not turn his prompts into buttons, nor his keyboard theirs into keys -, and
the other players' are their controllers' always. One player: as
halo_keyboard_prompts. HALO_PROMPTS_PER_PLAYER=0: the device used last by
anyone, as before. HALO_TEST_PROMPT_PAD=<port>: tests, that port's
controller counts as used at every reading. HALO_CONTROLS_LOG=1: a line
when the first player's answer changes */
int halo_keyboard_prompts_player(int local_player_index)
{
	extern short local_player_count(void);
	static int per_player = -1, logged = -1;
	int scheme, keys;

	if (local_player_count() <= 1)
		return local_player_index <= 0 && halo_keyboard_prompts();
	if (local_player_index != 0)
		return 0;
	if (per_player < 0)
		per_player = !(SDL_getenv("HALO_PROMPTS_PER_PLAYER") && !atoi(SDL_getenv("HALO_PROMPTS_PER_PLAYER")));
	if (!per_player || prompt_scheme_named(config_string("debug.prompt_device")) >= 0 || !config_boolean("input.keyboard_prompts"))
		return halo_keyboard_prompts();
	scheme = first_player_pad_pending && first_player_pad_pending == first_port_pad ? first_player_pad_pending_scheme :
		first_player_scheme >= 0 ? first_player_scheme : first_port_pad ? 1 : 0;
	keys = scheme == 0;
	if (logged != (keys | (halo_keyboard_prompts() ? 2 : 0)) && SDL_getenv("HALO_CONTROLS_LOG"))
	{
		logged = keys | (halo_keyboard_prompts() ? 2 : 0);
		platform_log("prompts: split screen, the first player's show %s (the device used last by anyone: %s)",
			keys ? "the keyboard's keys" : "his controller's buttons", halo_keyboard_prompts() ? "the keyboard" : "a controller");
	}
	return keys;
}
#endif

/* a setting's keys ("Left Ctrl, C") as inputs, -1 for none */
static void binding_read(const char *setting, int inputs[MAXIMUM_BINDINGS])
{
	const char *text = setting ? config_string(setting) : "";
	int slot;

	for (slot = 0; slot < MAXIMUM_BINDINGS; slot++)
	{
		char name[64];
		size_t length;

		inputs[slot] = -1;
		while (*text == ' ' || *text == ',')
			text++;
		length = strcspn(text, ",");
		if (!length)
			continue;
		snprintf(name, sizeof(name), "%.*s", (int)length, text);
		while (*name && name[strlen(name) - 1] == ' ')
			name[strlen(name) - 1] = 0;
		inputs[slot] = halo_input_from_name(name);
		/* ("None": no key, said outright - a game's own table's way to
		leave an action [controls] has a key for without one) */
		if (inputs[slot] < 0 && !same_name(name, "None"))
			platform_log("controls: %s has no key or button named \"%s\"", setting, name);
		text += length;
	}
}

static void bindings_read(void)
{
	int action;

	if (bindings_read_at == config_changes())
		return;
	bindings_read_at = config_changes();
	for (action = 0; action < NUMBER_OF_HALO_KEYBOARD_ACTIONS; action++)
	{
		binding_read(binding_setting(action), bindings[action]);
#ifdef HALO_HALO2
		/* (HALO_CONTROLS_LOG=1: the actions whose keys are a game's own) */
		if (binding_setting(action) && binding_setting(action) != binding_settings[action] &&
			getenv("HALO_CONTROLS_LOG") && atoi(getenv("HALO_CONTROLS_LOG")))
		{
			platform_log("controls: %s = \"%s\"%s%s", binding_setting(action), config_string(binding_setting(action)),
				binding_settings[action] ? " in place of " : "", binding_settings[action] ? binding_settings[action] : "");
		}
#endif
	}
	for (action = 0; action < NUMBER_OF_HALO_FORGE_KEYS; action++)
		binding_read(forge_binding_settings[action], forge_bindings[action]);
}

int halo_keyboard_action_bound(int action)
{
	int slot;

	if (action < 0 || action >= NUMBER_OF_HALO_KEYBOARD_ACTIONS)
		return FALSE;
	bindings_read();
	for (slot = 0; slot < MAXIMUM_BINDINGS; slot++)
	{
		if (bindings[action][slot] >= 0)
			return TRUE;
	}
	return FALSE;
}

static BOOL input_held(const struct platform_input_state *input, int code)
{
	BOOL wheel = SDL_GetTicks() < wheel_press_until_ms;

	if (code < 0)
		return FALSE;
	if (code < SDL_SCANCODE_COUNT)
		return input->keys[code] != 0;
	if (code < INPUT_WHEEL)
		return !input->mouse_released && input->mouse_buttons[code - INPUT_MOUSE];
	if (code == INPUT_WHEEL)
		return wheel;
	return wheel && wheel_direction == (code == INPUT_WHEEL_UP ? 1 : -1);
}

/* ---------- the debug camera's mouse and keyboard

The director's flying camera (source/camera/director.c), as Halo PC's
Custom Edition and Sapien fly it: the middle mouse button held flies it,
the player's movement keys move it and the mouse looks, R raises it and F
lowers it, and the wheel turned while the middle button is held changes its
speed. Backspace held switches the camera, as the controller's black button
(RB) held does outside a game (in a game RB is the player's). The middle button, R and F are fixed keys, read where they
sit (scancodes, as the bindings are). None of them counts while the
console, text chat, a menu, the Guide or an on-screen keyboard has the
keyboard, or (the middle button, R and F) while the mouse is released. The
director asks once a frame (halo_linux_debug_camera_input); the state is
kept under mouse_lock. */

/* whether the director's camera is a free one (the flying camera): the
middle button is the camera's then, not its zoom binding's, and while it
flies the camera the keyboard and mouse hold no action but movement (and
the pause menu's and the scoreboard's) */
static BOOL debug_camera_free;
static BOOL debug_camera_middle, debug_camera_up, debug_camera_down, debug_camera_switch;
/* (the wheel's notches turned while the middle button was held, until the
director reads them; none while it is not held) */
static float debug_camera_wheel;

static void debug_camera_poll(const struct platform_input_state *input)
{
	BOOL keyboard = !console_is_active() && !chat_typing && !text_typing && !input->menus;
	BOOL mouse;

#ifdef HALO_GUIDE
	keyboard = keyboard && !guide_capture;
#endif
	mouse = keyboard && !input->mouse_released;
	pthread_mutex_lock(&mouse_lock);
	debug_camera_middle = mouse && input->mouse_buttons[SDL_BUTTON_MIDDLE];
	debug_camera_up = mouse && input->keys[SDL_SCANCODE_R];
	debug_camera_down = mouse && input->keys[SDL_SCANCODE_F];
	debug_camera_switch = keyboard && input->keys[SDL_SCANCODE_BACKSPACE];
	if (debug_camera_middle)
		debug_camera_wheel += input->mouse_wheel;
	else
		debug_camera_wheel = 0.0f;
	pthread_mutex_unlock(&mouse_lock);
}

/* the debug camera's mouse and keyboard for the player on the gamepad (the
first's alone: the keyboard and mouse are port 0's), read once a frame by
the director, which says whether its camera is a free one: whether the
middle button is held (the return), R and F, Backspace, and the wheel's
notches since the last call (up, away from the player, positive) */
int halo_linux_debug_camera_input(short gamepad_index, int free_camera, int *up, int *down, int *switch_key,
	float *wheel)
{
	int middle;

	*up = FALSE;
	*down = FALSE;
	*switch_key = FALSE;
	*wheel = 0.0f;
	if (gamepad_index != 0)
		return FALSE;
	pthread_mutex_lock(&mouse_lock);
	debug_camera_free = free_camera != 0;
	middle = debug_camera_middle;
	*up = debug_camera_up;
	*down = debug_camera_down;
	*switch_key = debug_camera_switch;
	*wheel = debug_camera_wheel;
	debug_camera_wheel = 0.0f;
	pthread_mutex_unlock(&mouse_lock);
	return middle;
}

/* whether Forge is on (game.forge): its monitor's keys are read only then */
static BOOL forge_keys_wanted(void)
{
#ifdef HALO_CONSOLE_NO_FORGE
	return FALSE;
#else
	static BOOL on;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		on = config_boolean("game.forge") != 0;
	}
	return on;
#endif
}

/* in the game: the actions held, and the controller's Start and Back for
the pause menu and the scoreboard */
/* a key the Shadowrun mode's item slots take from the stock actions: 1 is
LB's slot and 2 RB's (shadowrun_buy_menu.c reads them), while the slot
holds an item; 1 is also the stock switch weapon's, which then waits.
Outside the mode, or with the slot empty, every key is the stock one's */
static BOOL keyboard_key_taken_by_shadowrun(int code)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	extern boolean shadowrun_buy_menu_slot_key_taken(short slot);

	if (code == SDL_SCANCODE_1)
		return shadowrun_buy_menu_slot_key_taken(0) ? TRUE : FALSE;
	if (code == SDL_SCANCODE_2)
		return shadowrun_buy_menu_slot_key_taken(1) ? TRUE : FALSE;
#else
	(void)code;
#endif
	return FALSE;
}

/* the text chat's keys held (say, say to team, the log), alone: at the
carnage report, whose keys are the menus' (it takes A and B as they do),
so that the players can talk there too */
static unsigned long keyboard_chat_actions(const struct platform_input_state *input)
{
	static const int actions[] = { HALO_KEYBOARD_CHAT_ALL, HALO_KEYBOARD_CHAT_TEAM, HALO_KEYBOARD_CHAT_LOG };
	unsigned long held = 0;
	int index, slot;

	bindings_read();
	for (index = 0; index < (int)(sizeof(actions) / sizeof(actions[0])); index++)
	{
		for (slot = 0; slot < MAXIMUM_BINDINGS; slot++)
		{
			if (input_held(input, bindings[actions[index]][slot]))
				held |= 1UL << actions[index];
		}
	}
	return held;
}

static void keyboard_controls(const struct platform_input_state *input, XINPUT_GAMEPAD *pad)
{
	unsigned long held = 0;
	int action, slot;
	BOOL camera_free, camera_flying;

	pthread_mutex_lock(&mouse_lock);
	camera_free = debug_camera_free;
	camera_flying = debug_camera_free && debug_camera_middle;
	pthread_mutex_unlock(&mouse_lock);
	bindings_read();
	for (action = 0; action < NUMBER_OF_HALO_KEYBOARD_ACTIONS; action++)
	{
		for (slot = 0; slot < MAXIMUM_BINDINGS; slot++)
		{
			/* (on the debug camera the middle button is the camera's) */
			if (camera_free && bindings[action][slot] == INPUT_MOUSE + SDL_BUTTON_MIDDLE)
				continue;
			if (keyboard_key_taken_by_shadowrun(bindings[action][slot]))
				continue;
			if (input_held(input, bindings[action][slot]))
				held |= 1UL << action;
		}
	}
	/* (the movement keys move the camera, by the player's movement: the
	director inhibits the player's own) */
	if (camera_flying)
	{
		held &= (1UL << HALO_KEYBOARD_MOVE_FORWARD) | (1UL << HALO_KEYBOARD_MOVE_BACKWARD) |
			(1UL << HALO_KEYBOARD_STRAFE_LEFT) | (1UL << HALO_KEYBOARD_STRAFE_RIGHT) |
			(1UL << HALO_KEYBOARD_PAUSE) | (1UL << HALO_KEYBOARD_SCOREBOARD);
	}
	if (held & (1UL << HALO_KEYBOARD_PAUSE))
		pad->wButtons |= XINPUT_GAMEPAD_START;
	if (held & (1UL << HALO_KEYBOARD_SCOREBOARD))
		pad->wButtons |= XINPUT_GAMEPAD_BACK;
	keyboard_actions_held = held;
	{
		int key;

		number_keys_held = 0;
		for (key = 0; key < 9; key++)
		{
			if (!camera_flying && input->keys[SDL_SCANCODE_1 + key])
				number_keys_held |= 1UL << key;
		}
		game_menu_keys_held = 0;
		if (!camera_flying && input->keys[SDL_SCANCODE_B])
			game_menu_keys_held |= HALO_KEYBOARD_GAME_MENU_B;
		if (!camera_flying && (input->keys[SDL_SCANCODE_ESCAPE] || input->keys[SDL_SCANCODE_BACKSPACE]))
			game_menu_keys_held |= HALO_KEYBOARD_GAME_MENU_BACK;
	}
	/* (Forge's keys: the monitor's, which only Forge reads, and only while
	Forge is on) */
	held = 0;
	if (forge_keys_wanted())
	{
		for (action = 0; action < NUMBER_OF_HALO_FORGE_KEYS; action++)
		{
			for (slot = 0; slot < MAXIMUM_BINDINGS; slot++)
			{
				if (input_held(input, forge_bindings[action][slot]))
					held |= 1UL << action;
			}
		}
	}
	forge_keys_held = held;
}

unsigned long halo_forge_keys(void)
{
	return forge_keys_held;
}

int halo_forge_key_shown(int key, char *shown, unsigned long size)
{
	char binding[64];
	const char *text;
	size_t length;

	if (key < 0 || key >= NUMBER_OF_HALO_FORGE_KEYS || !size)
		return 0;
	text = config_string(forge_binding_settings[key]);
	text += strspn(text, " ");
	length = strcspn(text, ",");
	while (length && text[length - 1] == ' ')
		length--;
	if (!length || length >= sizeof(binding))
	{
		shown[0] = 0;
		return 0;
	}
	memcpy(binding, text, length);
	binding[length] = 0;
	halo_input_shown_name(binding, shown, size);
	return shown[0] != 0;
}

/* text chat's typing (platform_chat_typing: chat_typing, above), and escape
pressed while it types (platform_chat_escape) */
static BOOL chat_escape_held, chat_escape_pressed;

void platform_chat_typing(int typing)
{
	chat_typing = typing != 0;
	chat_escape_pressed = FALSE;
}

int platform_chat_escape(void)
{
	BOOL pressed = chat_escape_pressed;

	chat_escape_pressed = FALSE;
	return pressed;
}

/* (escape, seen as the key itself rather than as a keystroke) */
static void chat_escape_update(const struct platform_input_state *input)
{
	BOOL held = input->keys[SDL_SCANCODE_ESCAPE] != 0;

	if (chat_typing && held && !chat_escape_held)
		chat_escape_pressed = TRUE;
	chat_escape_held = held;
}

unsigned long halo_keyboard_actions(short controller_index)
{
	HALO2({ extern unsigned long halo2_test_keys; /* port, tests only: keys held by "@equip gp phys keys" (h3_spec_physics.c) */ if (controller_index == 0 && halo2_test_keys) return keyboard_actions_held | halo2_test_keys; })
	return controller_index == 0 ? keyboard_actions_held : 0;
}

unsigned long halo_keyboard_number_keys(void)
{
	return number_keys_held;
}

unsigned long halo_keyboard_game_menu_keys(void)
{
	return game_menu_keys_held;
}

unsigned long halo_keyboard_menu_letters(void)
{
	return menu_letters_held;
}

/* (the letters down, while the menus drive the controller with the
keyboard and no text box takes them) */
static unsigned long menu_letters(const struct platform_input_state *input)
{
	unsigned long letters = 0;
	int letter;

	if (text_typing)
		return 0;
	for (letter = 0; letter < 26; letter++)
	{
		if (input->keys[SDL_SCANCODE_A + letter])
			letters |= 1UL << letter;
	}
	return letters;
}

/* A scroll of the wheel switches weapons once: it holds Y for WHEEL_PRESS_MS
once the wheel has turned a notch, and the scroll lasts until the wheel has
been still for WHEEL_SCROLL_GAP_MS. One notch often arrives as several events
over a few tens of milliseconds (high-resolution and smooth-scrolling
wheels), and one flick turns several notches; switching for each would bring
the same weapon straight back. Timed in milliseconds, not polls: polls come
once a frame, at the display's refresh rate. */
#define WHEEL_PRESS_MS 50
#define WHEEL_SCROLL_GAP_MS 200

/* debug.test_input "bot:<seed>": a scripted player for the automated
network tests (port/linux/game/network_test.c), different for each seed:
it walks and strafes in circles, turns, fires every few seconds, jumps now
and then and throws a grenade every seven seconds; "look:<seed>" stands
still, only turning and looking up and down (where remote players aim and
whether they stand) */
static int test_input_holding_action;
static Uint64 test_input_holding_action_since;

/* the automated tests (port/linux/game/network_test.c): the scripted player
stands still, holding the action button (X: picking up, swapping weapons)
after a second */
void test_input_hold_action(int hold)
{
	if (hold && !test_input_holding_action)
		test_input_holding_action_since = SDL_GetTicks();
	test_input_holding_action = hold;
}

/* ... and the melee button (B) held, the player standing still */
static int test_input_holding_melee;

void test_input_hold_melee(int hold)
{
	test_input_holding_melee = hold;
}

/* ... and the trigger (right), the player standing still: a flag or ball
in hand is thrown down */
static int test_input_holding_fire;

void test_input_hold_fire(int hold)
{
	test_input_holding_fire = hold;
}

/* debug.test_input "menu:<buttons>": the buttons pressed one a second, from
the first poll, for testing the menus: a, b, x, y, lb, rb (white and black),
up, down, left, right, start, back, rs (the right stick's click),
key:<a key's name> (a key of the
keyboard, as SDL names it: key:C; key:W+C holds both; hold:W keeps a key
down all its second), the mouse's (move,
click, rclick, wheel, below), shot, fire (the trigger held all its second),
fireshot (fire, and a shot 600 ms in), press:<key> and type:<text>
(keystrokes for a text box or the console: press:Ctrl+F, type:spv3:), the
debug camera's fly tokens
(test_input_debug_camera), aim:<x>:<y> (the mouse moved that many pixels at
the token's start, as the game's aim takes it: test_input_aim) or wait
(none), separated by spaces or commas */
static char test_input_menu[4096];
static Uint64 test_input_menu_since;

/* debug.test_input "follow:<file>": the same buttons, read from a file as
another program writes them there; each line that appears is played as a
menu: script from that moment (for a test that answers what the game shows,
such as a dance-off's steps) */
static char test_input_follow_path[256];
static long test_input_follow_offset;

static void test_input_follow_poll(void)
{
	FILE *file;
	char text[sizeof(test_input_menu)];
	size_t length;

	if (!test_input_follow_path[0] || !(file = fopen(test_input_follow_path, "rb")))
		return;
	if (!fseek(file, test_input_follow_offset, SEEK_SET) &&
		(length = fread(text, 1, sizeof(text) - 1, file)) > 0)
	{
		char *end;

		text[length] = 0;
		/* (whole lines only: the rest waits for its newline) */
		if ((end = strrchr(text, '\n')) != NULL)
		{
			*end = 0;
			test_input_follow_offset += (long)(end - text) + 1;
			for (end = text; *end; end++)
			{
				if (*end == '\n' || *end == '\r')
					*end = ' ';
			}
			snprintf(test_input_menu, sizeof(test_input_menu), "%s", text);
			test_input_menu_since = SDL_GetTicks();
		}
	}
	fclose(file);
}

/* the token of this second, held or not (NULL for none) */
static const char *test_input_menu_current(size_t *length)
{
	Uint64 step = (SDL_GetTicks() - test_input_menu_since) / 1000;
	const char *token = test_input_menu;

	for (;;)
	{
		token += strspn(token, " ,");
		*length = strcspn(token, " ,");
		if (!*length)
			return NULL;
		if (!step)
			return token;
		step--;
		token += *length;
	}
}

/* the button or key pressed now (NULL for none) */
static const char *test_input_menu_token(size_t *length)
{
	Uint64 elapsed = SDL_GetTicks() - test_input_menu_since;
	Uint64 step = elapsed / 1000;
	const char *token = test_input_menu;

	/* (pressed for the first 150 ms of its second) */
	if (!test_input_menu[0] || elapsed % 1000 >= 150)
		return NULL;
	for (;;)
	{
		token += strspn(token, " ,");
		*length = strcspn(token, " ,");
		if (!*length)
			return NULL;
		if (!step)
			return token;
		step--;
		token += *length;
	}
}

/* a key by its name in a test token: SDL's ("`", "Return"), the game's
own as config.toml names keys (halo_input_from_name: "Backslash",
"Comma"), or Grave for the console's key; SDL_SCANCODE_UNKNOWN for none */
static SDL_Scancode test_input_key_named(const char *name)
{
	SDL_Scancode scancode = SDL_GetScancodeFromName(name);
	int key;

	if (scancode != SDL_SCANCODE_UNKNOWN)
		return scancode;
	if (!SDL_strcasecmp(name, "Grave"))
		return SDL_SCANCODE_GRAVE;
	key = halo_input_from_name(name);
	return key > 0 && key < SDL_SCANCODE_COUNT ? (SDL_Scancode)key : SDL_SCANCODE_UNKNOWN;
}

#ifndef HALO_ANDROID
BOOL halo_ui_point_to_window(short x, short y, float *window_x, float *window_y);
void halo_test_screenshot(void);

/* the mouse's tokens of debug.test_input "menu:": move:<x>:<y>,
click:<x>:<y>, rclick:<x>:<y>, grab:<x>:<y> and drop:<x>:<y> (the left
button pressed and held, then let go of: a drag between them) and
wheel:<notches> (positive away from the user), at a point of the menus'
640x480 (the middle 640 of a wide screen); a click moves there first and
clicks 300 ms later. And shot saves the
window to debug.screenshot_directory. Each acts once in its second. */
static void test_input_type(const char *text)
{
	if (!strncmp(text, "press:", 6))
	{
		char names[64];
		char *name, *next;
		int modifiers = 0;
		SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN;

		snprintf(names, sizeof(names), "%s", text + 6);
		for (name = names; name; name = next)
		{
			next = strchr(name, '+');
			if (next)
				*next++ = 0;
			if (!SDL_strcasecmp(name, "ctrl"))
				modifiers |= SDL_KMOD_LCTRL;
			else if (!SDL_strcasecmp(name, "shift"))
				modifiers |= SDL_KMOD_LSHIFT;
			else if (!SDL_strcasecmp(name, "alt"))
				modifiers |= SDL_KMOD_LALT;
			else
				scancode = test_input_key_named(name);
		}
		if (scancode != SDL_SCANCODE_UNKNOWN)
			platform_test_keystroke(scancode, modifiers);
		return;
	}
	for (text += 5; *text; text++)
	{
		SDL_Keymod modifiers = SDL_KMOD_NONE;
		SDL_Scancode scancode = SDL_GetScancodeFromKey((SDL_Keycode)(unsigned char)*text, &modifiers);

		if (scancode != SDL_SCANCODE_UNKNOWN)
			platform_test_keystroke(scancode, modifiers);
	}
}

static void test_input_menu_pointer(void)
{
	static Uint64 step_done = (Uint64)-1;
	static Uint64 click_step = (Uint64)-1;
	static Uint64 script_done = 0;
	Uint64 elapsed;
	Uint64 step;
	const char *token = test_input_menu;
	size_t length;
	char text[64];
	int x = 0, y = 0, wheel = 0;
	float window_x, window_y;

	if (!test_input_menu[0])
		return;
	/* (a new script counts its steps from the start again: its shot at the
	step number of the last script's shot still runs) */
	if (script_done != test_input_menu_since)
	{
		script_done = test_input_menu_since;
		step_done = (Uint64)-1;
		click_step = (Uint64)-1;
	}
	elapsed = SDL_GetTicks() - test_input_menu_since;
	step = elapsed / 1000;
	for (;;)
	{
		token += strspn(token, " ,");
		length = strcspn(token, " ,");
		if (!length)
			return;
		if (!step)
			break;
		step--;
		token += length;
	}
	step = elapsed / 1000;
	if (length >= sizeof(text))
		return;
	memcpy(text, token, length);
	text[length] = 0;
#ifdef HALO_CAPTURE
	/* (and capture, a player's screenshot, and clip, a clip) */
	if (!strcmp(text, "capture"))
	{
		if (step_done != step)
			capture_request_screenshot();
		step_done = step;
		return;
	}
	if (!strcmp(text, "clip"))
	{
		if (step_done != step)
			capture_request_clip();
		step_done = step;
		return;
	}
#endif
	if (!strcmp(text, "shot"))
	{
		if (step_done != step)
			halo_test_screenshot();
		step_done = step;
		return;
	}
	/* (press:<keys>, a key with its modifiers, as press:Ctrl+F or
	press:Grave, and type:<text>, its characters one after another, into
	the keystrokes a text box and the console read: platform_test_keystroke) */
	if (!strncmp(text, "press:", 6) || !strncmp(text, "type:", 5))
	{
		if (step_done != step)
			test_input_type(text);
		step_done = step;
		return;
	}
	/* (fireshot: the trigger held all of its second, test_input_menu_gamepad,
	and the window saved 600 ms in, the weapon firing: the Light effects'
	pictures, tools/light_effects_check.py) */
	if (!strcmp(text, "fireshot"))
	{
		if (step_done != step && elapsed % 1000 >= 600)
		{
			halo_test_screenshot();
			step_done = step;
		}
		return;
	}
	if (sscanf(text, "wheel:%d", &wheel) == 1)
	{
		if (step_done != step)
			platform_test_pointer_event(0.0f, 0.0f, 0, wheel);
		step_done = step;
		return;
	}
	if (sscanf(text, "move:%d:%d", &x, &y) != 2 && sscanf(text, "click:%d:%d", &x, &y) != 2 &&
		sscanf(text, "rclick:%d:%d", &x, &y) != 2 && sscanf(text, "grab:%d:%d", &x, &y) != 2 &&
		sscanf(text, "drop:%d:%d", &x, &y) != 2)
	{
		return;
	}
	if (!halo_ui_point_to_window((short)x, (short)y, &window_x, &window_y))
		return;
	if (step_done != step)
	{
		step_done = step;
		platform_test_pointer_event(window_x, window_y, 0, 0);
		platform_log("test input: %s at window %.1f,%.1f", text, window_x, window_y);
	}
	if (text[0] != 'm' && click_step != step && elapsed % 1000 >= 300)
	{
		click_step = step;
		/* (grab: the left button pressed there and held, until a drop lets
		it go: a drag between them) */
		if (text[0] == 'g' || text[0] == 'd')
			platform_test_pointer_button(window_x, window_y, SDL_BUTTON_LEFT, text[0] == 'g');
		else
			platform_test_pointer_event(window_x, window_y, text[0] == 'r' ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT, 0);
	}
}
#endif

/* hold:<keys>'s keys held for the game's own keyboard too (the keys it
reads as held: the console's ` opens it, input_key_is_down): pressed as
the token starts, let go of as it ends (the next token, or a new script) */
static void test_input_hold_keystrokes(const char *token, size_t length)
{
	static SDL_Scancode held[8];
	static int held_count;
	static Uint64 held_step = (Uint64)-1, held_script;
	Uint64 step = (SDL_GetTicks() - test_input_menu_since) / 1000;
	char names[64];
	char *name, *next;
	int index;

	if (token && held_count && held_step == step && held_script == test_input_menu_since)
		return;
	for (index = 0; index < held_count; index++)
		platform_test_key(held[index], 0, 0);
	held_count = 0;
	held_step = (Uint64)-1;
	if (!token)
		return;
	held_step = step;
	held_script = test_input_menu_since;
	snprintf(names, sizeof(names), "%.*s", (int)length, token);
	for (name = names; name && held_count < (int)(sizeof(held) / sizeof(held[0])); name = next)
	{
		SDL_Scancode scancode;

		next = strchr(name, '+');
		if (next)
			*next++ = 0;
		scancode = test_input_key_named(name);
		if (scancode != SDL_SCANCODE_UNKNOWN)
		{
			platform_test_key(scancode, 0, 1);
			held[held_count++] = scancode;
		}
	}
}

/* (a key goes in with the keyboard's, as if typed, before the keys drive
the controller; key:W+C holds both) */
static void test_input_menu_keys(struct platform_input_state *input)
{
	size_t length;
	const char *token;
	char names[64];
	char *name, *next;

#ifndef HALO_ANDROID
	test_input_menu_pointer();
#endif
	/* (hold:<keys> keeps them down all of the token's second, for a walk or
	a climb a test drives; key:<keys> taps them) */
	token = test_input_menu_current(&length);
	if (token && length > 5 && length - 5 < sizeof(names) && !strncmp(token, "hold:", 5))
	{
		memcpy(names, token + 5, length - 5);
		names[length - 5] = 0;
		test_input_hold_keystrokes(token + 5, length - 5);
	}
	else
	{
		test_input_hold_keystrokes(NULL, 0);
		token = test_input_menu_token(&length);
		if (!token || length <= 4 || length - 4 >= sizeof(names) || strncmp(token, "key:", 4))
			return;
		memcpy(names, token + 4, length - 4);
		names[length - 4] = 0;
	}
	for (name = names; name; name = next)
	{
		SDL_Scancode scancode;

		next = strchr(name, '+');
		if (next)
			*next++ = 0;
		scancode = test_input_key_named(name);
		if (scancode != SDL_SCANCODE_UNKNOWN)
			input->keys[scancode] = 1;
	}
}

/* debug.test_input's aim:<x>:<y>: the mouse moved that many pixels at the
token's start, added to the motion the game's aim reads
(halo_linux_mouse_look) as mouse_poll adds a captured mouse's */
static void test_input_aim(void)
{
	static Uint64 step_done = (Uint64)-1;
	static Uint64 script_done = 0;
	Uint64 step;
	size_t length;
	const char *token = test_input_menu_current(&length);
	char text[32];
	int x = 0, y = 0;

	if (!token || length <= 4 || length >= sizeof(text) || strncmp(token, "aim:", 4))
		return;
	memcpy(text, token, length);
	text[length] = 0;
	step = (SDL_GetTicks() - test_input_menu_since) / 1000;
	/* (once a token: a script that starts again starts its count again) */
	if ((step_done == step && script_done == test_input_menu_since) || sscanf(text, "aim:%d:%d", &x, &y) != 2)
		return;
	step_done = step;
	script_done = test_input_menu_since;
	pthread_mutex_lock(&mouse_lock);
	mouse_pending_x += (float)x;
	mouse_pending_y += (float)y;
	mouse_aimed_ms = SDL_GetTicks();
	pthread_mutex_unlock(&mouse_lock);
	platform_log("test input: aim %d %d", x, y);
}

/* the debug camera's tokens of debug.test_input "menu:", each the middle
mouse button held all of its second (the camera flown, halo_linux_debug_camera_input):
fly alone, fly:<keys> with keys held too (as key: names them: fly:W+R),
flywheel:<notches> with the wheel turned at its start (positive away from
the user) and flylook:<x>:<y> with the mouse moved that many pixels at its
start */
static void test_input_debug_camera(struct platform_input_state *input)
{
	static Uint64 step_done = (Uint64)-1;
	static Uint64 script_done = 0;
	Uint64 step;
	size_t length;
	const char *token = test_input_menu_current(&length);
	char text[64];
	int wheel = 0, x = 0, y = 0;

	if (!token || length < 3 || length >= sizeof(text) || strncmp(token, "fly", 3))
		return;
	if (script_done != test_input_menu_since)
	{
		script_done = test_input_menu_since;
		step_done = (Uint64)-1;
	}
	memcpy(text, token, length);
	text[length] = 0;
	step = (SDL_GetTicks() - test_input_menu_since) / 1000;
	input->mouse_released = FALSE;
	input->mouse_buttons[SDL_BUTTON_MIDDLE] = 1;
	if (!strncmp(text, "fly:", 4))
	{
		char *name, *next;

		for (name = text + 4; name; name = next)
		{
			SDL_Scancode scancode;

			next = strchr(name, '+');
			if (next)
				*next++ = 0;
			scancode = SDL_GetScancodeFromName(name);
			if (scancode != SDL_SCANCODE_UNKNOWN)
				input->keys[scancode] = 1;
		}
	}
	else if (step_done != step && sscanf(text, "flywheel:%d", &wheel) == 1)
	{
		input->mouse_wheel += (float)wheel;
		step_done = step;
	}
	else if (step_done != step && sscanf(text, "flylook:%d:%d", &x, &y) == 2)
	{
		pthread_mutex_lock(&mouse_lock);
		mouse_pending_x += (float)x;
		mouse_pending_y += (float)y;
		pthread_mutex_unlock(&mouse_lock);
		step_done = step;
	}
}

static void test_input_menu_gamepad(XINPUT_GAMEPAD *pad)
{
	static const struct
	{
		const char *name;
		int analog;
		WORD digital;
	} buttons[] =
	{
		{ "a", XINPUT_GAMEPAD_A, 0 },
		{ "b", XINPUT_GAMEPAD_B, 0 },
		{ "x", XINPUT_GAMEPAD_X, 0 },
		{ "y", XINPUT_GAMEPAD_Y, 0 },
		{ "lb", XINPUT_GAMEPAD_WHITE, 0 },
		{ "rb", XINPUT_GAMEPAD_BLACK, 0 },
		{ "up", -1, XINPUT_GAMEPAD_DPAD_UP },
		{ "down", -1, XINPUT_GAMEPAD_DPAD_DOWN },
		{ "left", -1, XINPUT_GAMEPAD_DPAD_LEFT },
		{ "right", -1, XINPUT_GAMEPAD_DPAD_RIGHT },
		{ "start", -1, XINPUT_GAMEPAD_START },
		{ "back", -1, XINPUT_GAMEPAD_BACK },
		/* (the right stick's click: the debug camera's flying, director.c) */
		{ "rs", -1, XINPUT_GAMEPAD_RIGHT_THUMB },
	};
	size_t length;
	const char *token = test_input_menu_current(&length);
	unsigned int index;

	/* (fire and fireshot: the trigger held all of the second) */
	if (token && ((length == 4 && !strncmp(token, "fire", 4)) || (length == 8 && !strncmp(token, "fireshot", 8))))
	{
		pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] = 255;
		return;
	}
	token = test_input_menu_token(&length);
	if (!token)
		return;
	for (index = 0; index < sizeof(buttons) / sizeof(buttons[0]); index++)
	{
		if (strlen(buttons[index].name) == length && !strncmp(token, buttons[index].name, length))
		{
			if (buttons[index].analog >= 0)
				pad->bAnalogButtons[buttons[index].analog] = 255;
			else
				pad->wButtons |= buttons[index].digital;
			return;
		}
	}
}

#if !defined(HALO_ANDROID) && !defined(HALO_CONSOLE_NO_TEST_GAMEPADS)
/* debug.test_gamepads: that many virtual gamepads (SDL's), attached at the
first poll, for tests of more than one controller (split screen). The menu
script's pad<n>:<button> (pad2:a) presses a button of virtual gamepad n (from
1) through SDL, as a real one would, for its 150 ms: a, b, x, y, lb, rb, up,
down, left, right, start, back, a stick's click (ls, rs), a stick pushed all the way (ls_up, rs_left
and so on) or a trigger pulled (lt, rt); pad<n>:unplug and pad<n>:plug take
it out and put it back (as a new controller, as SDL sees a real one);
pad<n>:hold:<what>[+<what>..] holds those buttons, sticks and triggers all
its second (pad1:hold:ls_up+rt: a vehicle driven forward, firing) */
static int test_virtual_pad_count;
static SDL_JoystickID test_virtual_pads[PORT_COUNT];

static void test_virtual_pad_plug(int index)
{
	static char names[PORT_COUNT][32];
	SDL_VirtualJoystickDesc desc;

	SDL_INIT_INTERFACE(&desc);
	snprintf(names[index], sizeof(names[index]), "Test Gamepad %d", index + 1);
	desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
	desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	desc.name = names[index];
	test_virtual_pads[index] = SDL_AttachVirtualJoystick(&desc);
	if (!test_virtual_pads[index])
	{
		platform_log("test gamepads: %s", SDL_GetError());
		return;
	}
	/* (opened now, not at its event: this poll already sees it) */
	SDL_OpenGamepad(test_virtual_pads[index]);
	platform_log("test gamepads: %d plugged in", index + 1);
}

static void test_virtual_pads_attach(void)
{
	static int attached;
	int count, index;

	if (attached)
		return;
	attached = 1;
	count = config_integer("debug.test_gamepads");
	if (count > PORT_COUNT)
		count = PORT_COUNT;
	/* (a test's window need not have the focus) */
	if (count > 0)
		SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	for (index = 0; index < count; index++)
		test_virtual_pad_plug(index);
	test_virtual_pad_count = count > 0 ? count : 0;
}

/* the menu script's pad<n>:<button> now pressed on its virtual pad, every
other button of the virtual pads let go */
static void test_virtual_pads_update(void)
{
	static const struct
	{
		const char *name;
		SDL_GamepadButton button;
	} buttons[] =
	{
		{ "a", SDL_GAMEPAD_BUTTON_SOUTH },
		{ "b", SDL_GAMEPAD_BUTTON_EAST },
		{ "x", SDL_GAMEPAD_BUTTON_WEST },
		{ "y", SDL_GAMEPAD_BUTTON_NORTH },
		{ "lb", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER },
		{ "rb", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER },
		{ "up", SDL_GAMEPAD_BUTTON_DPAD_UP },
		{ "down", SDL_GAMEPAD_BUTTON_DPAD_DOWN },
		{ "left", SDL_GAMEPAD_BUTTON_DPAD_LEFT },
		{ "right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT },
		{ "start", SDL_GAMEPAD_BUTTON_START },
		{ "back", SDL_GAMEPAD_BUTTON_BACK },
		{ "ls", SDL_GAMEPAD_BUTTON_LEFT_STICK },
		{ "rs", SDL_GAMEPAD_BUTTON_RIGHT_STICK },
	};
	static const struct
	{
		const char *name;
		SDL_GamepadAxis axis;
		Sint16 value;
	} sticks[] =
	{
		{ "ls_up", SDL_GAMEPAD_AXIS_LEFTY, -32767 },
		{ "ls_down", SDL_GAMEPAD_AXIS_LEFTY, 32767 },
		{ "ls_left", SDL_GAMEPAD_AXIS_LEFTX, -32767 },
		{ "ls_right", SDL_GAMEPAD_AXIS_LEFTX, 32767 },
		{ "rs_up", SDL_GAMEPAD_AXIS_RIGHTY, -32767 },
		{ "rs_down", SDL_GAMEPAD_AXIS_RIGHTY, 32767 },
		{ "rs_left", SDL_GAMEPAD_AXIS_RIGHTX, -32767 },
		{ "rs_right", SDL_GAMEPAD_AXIS_RIGHTX, 32767 },
		{ "rt", SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767 },
		{ "lt", SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767 },
	};
	size_t length = 0;
	const char *token;
	const char *action = "";
	size_t action_length = 0;
	int pad = 0, index;
	SDL_GamepadButton pressed = SDL_GAMEPAD_BUTTON_INVALID;
	int stick = -1;
	unsigned held_buttons = 0, held_sticks = 0;

	test_virtual_pads_attach();
	if (!test_virtual_pad_count)
		return;
	token = test_input_menu_token(&length);
	/* (a hold: token, all its second) */
	if (!token && (token = test_input_menu_current(&length)) != NULL &&
		!(length > 10 && !strncmp(token, "pad", 3) && !strncmp(token + 4, ":hold:", 6)))
	{
		token = NULL;
	}
	if (token && length > 10 && !strncmp(token, "pad", 3) && token[3] >= '1' &&
		token[3] < '1' + test_virtual_pad_count && !strncmp(token + 4, ":hold:", 6))
	{
		const char *part = token + 10;
		const char *end = token + length;

		pad = token[3] - '0';
		while (part < end)
		{
			size_t part_length = strcspn(part, "+");

			if (part + part_length > end)
				part_length = (size_t)(end - part);
			for (index = 0; index < (int)(sizeof(buttons) / sizeof(buttons[0])); index++)
			{
				if (strlen(buttons[index].name) == part_length && !strncmp(part, buttons[index].name, part_length))
					held_buttons |= 1u << buttons[index].button;
			}
			for (index = 0; index < (int)(sizeof(sticks) / sizeof(sticks[0])); index++)
			{
				if (strlen(sticks[index].name) == part_length && !strncmp(part, sticks[index].name, part_length))
					held_sticks |= 1u << index;
			}
			part += part_length + 1;
		}
	}
	else if (token && length > 5 && !strncmp(token, "pad", 3) && token[3] >= '1' &&
		token[3] < '1' + test_virtual_pad_count && token[4] == ':')
	{
		pad = token[3] - '0';
		action = token + 5;
		action_length = length - 5;
		for (index = 0; index < (int)(sizeof(buttons) / sizeof(buttons[0])); index++)
		{
			if (strlen(buttons[index].name) == action_length && !strncmp(action, buttons[index].name, action_length))
				pressed = buttons[index].button;
		}
		for (index = 0; index < (int)(sizeof(sticks) / sizeof(sticks[0])); index++)
		{
			if (strlen(sticks[index].name) == action_length && !strncmp(action, sticks[index].name, action_length))
				stick = index;
		}
		if (action_length == 6 && !strncmp(action, "unplug", 6) && test_virtual_pads[pad - 1])
		{
			SDL_DetachVirtualJoystick(test_virtual_pads[pad - 1]);
			test_virtual_pads[pad - 1] = 0;
			platform_log("test gamepads: %d unplugged", pad);
		}
		else if (action_length == 4 && !strncmp(action, "plug", 4) && !test_virtual_pads[pad - 1])
			test_virtual_pad_plug(pad - 1);
	}
	for (index = 0; index < test_virtual_pad_count; index++)
	{
		SDL_Joystick *joystick = test_virtual_pads[index] ? SDL_GetJoystickFromID(test_virtual_pads[index]) : NULL;
		int button;

		if (!joystick)
			continue;
		for (button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; button++)
		{
			SDL_SetJoystickVirtualButton(joystick, button,
				index + 1 == pad && (button == (int)pressed || (held_buttons >> button & 1)));
		}
		for (button = 0; button < SDL_GAMEPAD_AXIS_COUNT; button++)
		{
			int held, value = (button == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || button == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? -32768 : 0);

			if (index + 1 == pad && stick >= 0 && (int)sticks[stick].axis == button)
				value = sticks[stick].value;
			for (held = 0; index + 1 == pad && held < (int)(sizeof(sticks) / sizeof(sticks[0])); held++)
			{
				if ((held_sticks >> held & 1) && (int)sticks[held].axis == button)
					value = sticks[held].value;
			}
			SDL_SetJoystickVirtualAxis(joystick, button, (Sint16)value);
		}
	}
	/* (in force for this poll's read) */
	SDL_UpdateJoysticks();
}
#endif

static void test_input_gamepad(XINPUT_GAMEPAD *pad)
{
	static int checked;
	static int seed = -1;
	static int looking;
	double t;

	if (!checked)
	{
		const char *setting = config_string("debug.test_input");

		checked = 1;
		if (!strncmp(setting, "menu:", 5))
		{
			snprintf(test_input_menu, sizeof(test_input_menu), "%s", setting + 5);
			test_input_menu_since = SDL_GetTicks();
		}
		else if (!strncmp(setting, "follow:", 7))
			snprintf(test_input_follow_path, sizeof(test_input_follow_path), "%s", setting + 7);
		else if (!strncmp(setting, "bot:", 4))
			seed = atoi(setting + 4);
		else if (!strcmp(setting, "bot"))
			seed = 0;
		else if (!strncmp(setting, "look:", 5))
		{
			seed = atoi(setting + 5);
			looking = 1;
		}
	}
	test_input_follow_poll();
	/* (HALO_TEST_INPUT_FILE: a file whose text, when it appears, is a new
	"menu:" script from now, for tests that wait on the game between steps;
	the file is emptied once read) */
	{
		static const char *file_name;
		static Uint64 file_checked;
		static int file_known;

		if (!file_known)
		{
			file_name = getenv("HALO_TEST_INPUT_FILE");
			file_known = 1;
		}
		if (file_name && *file_name && SDL_GetTicks() - file_checked >= 250)
		{
			FILE *file = fopen(file_name, "rb");

			file_checked = SDL_GetTicks();
			if (file)
			{
				char text[sizeof(test_input_menu)];
				size_t length = fread(text, 1, sizeof(text) - 1, file);

				fclose(file);
				text[length] = 0;
				if (length)
				{
					snprintf(test_input_menu, sizeof(test_input_menu), "%s", text);
					test_input_menu_since = SDL_GetTicks();
					file = fopen(file_name, "wb");
					if (file)
						fclose(file);
				}
			}
		}
	}
	if (test_input_menu[0])
	{
		test_input_menu_gamepad(pad);
		return;
	}
	if (test_input_holding_melee)
	{
		pad->bAnalogButtons[XINPUT_GAMEPAD_B] = 255;
		return;
	}
	if (test_input_holding_fire)
	{
		pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] = 255;
		return;
	}
	if (seed < 0)
		return;
	if (test_input_holding_action)
	{
		/* (standing still, the button held from a second on) */
		if (SDL_GetTicks() - test_input_holding_action_since >= 1000)
			pad->bAnalogButtons[HALO2_ELSE(__extension__ ({ unsigned char buttons[CONTROLLER_ACTION_COUNT]; /* port: the action's button in the layout of the game in force (Halo 3's default: RB; its X uses equipment) */ controller_layout_game_buttons(buttons) && buttons[CONTROLLER_ACTION_ACTION] <= CONTROLLER_BUTTON_RIGHT_TRIGGER ? buttons[CONTROLLER_ACTION_ACTION] : XINPUT_GAMEPAD_X; }), XINPUT_GAMEPAD_X)] = 255;
		return;
	}
	/* (not in the menus: the bot's presses and turns there picked whatever
	the main menu's cursor was on, Forge or the settings, while a joining
	copy waited for its game; the network test joins and adds its players
	itself) */
	{
		extern unsigned char main_menu_is_active(void);

		if (main_menu_is_active())
			return;
#ifdef HALO_HALO2
		{
			/* (Halo 2's and Halo 3's own menus, over their menu level) */
			int halo2_mode_menu_scene(void);

			if (halo2_mode_menu_scene())
				return;
		}
#endif
	}
	t = (double)SDL_GetTicks() / 1000.0 + seed * 1.7;
	if (looking)
	{
		pad->sThumbRX = (SHORT)(sin(t * 0.5) * 14000.0);
		pad->sThumbRY = (SHORT)(sin(t * 0.3) * 32000.0);
		return;
	}
	pad->sThumbLY = (SHORT)(sin(t * 0.9) * 32000.0);
	pad->sThumbLX = (SHORT)(cos(t * 0.6 + seed) * 20000.0);
	pad->sThumbRX = (SHORT)(sin(t * 0.4) * 14000.0);
	if (fmod(t, 3.0) < 0.3)
		pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] = 255;
	if (fmod(t, 5.0) < 0.1)
		pad->bAnalogButtons[XINPUT_GAMEPAD_A] = 255;
	if (fmod(t, 7.0) < 0.2)
		pad->bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] = 255;
}

/* the mouse wheel's whole notches since the last call, away from the
player positive (the console's scrollback, terminal.c: it asks each frame,
open or not, so that a turn before it opened is not kept) */
int halo_console_wheel_steps(void)
{
	int steps;

	pthread_mutex_lock(&mouse_lock);
	steps = (int)console_wheel_accumulated;
	console_wheel_accumulated -= (float)steps;
	pthread_mutex_unlock(&mouse_lock);
	return steps;
}

static void wheel_update(void)
{
	Uint64 now = SDL_GetTicks();

	pthread_mutex_lock(&mouse_lock);
	if (!wheel_scrolling)
	{
		if (fabsf(mouse_wheel_accumulated) >= 1.0f)
		{
			wheel_scrolling = TRUE;
			wheel_direction = mouse_wheel_accumulated > 0.0f ? 1 : -1;
			wheel_press_until_ms = now + WHEEL_PRESS_MS;
		}
	}
	else if (now >= wheel_press_until_ms && now - wheel_moved_ms >= WHEEL_SCROLL_GAP_MS)
	{
		wheel_scrolling = FALSE;
		mouse_wheel_accumulated = 0.0f;
	}
	pthread_mutex_unlock(&mouse_lock);
}

/* ---------- gamepad ports */

/* the gamepads' ports (their SDL ids, 0 for none): while two or more people
play here (pc_menu_split_players), a controller keeps its port when another
is plugged in or out, so that no player takes over another's view, and the
port of one unplugged is kept for the next controller plugged in; else the
ports follow the order the controllers were connected in */
static SDL_JoystickID port_gamepad_ids[PORT_COUNT];
/* the ports kept for controllers unplugged while people play */
static BOOL port_gamepad_kept[PORT_COUNT];
/* the gamepad made player 1's (platform_gamepad_make_first; 0 none), or the
keyboard: the first port's while one person plays, kept once others join.
Asked for, it waits for the gamepads to be at rest (sdl_gamepads): a
button held as a gamepad changes port is pressed again on the new one */
static SDL_JoystickID first_gamepad_id;
static BOOL first_keyboard;
static BOOL first_asked;
static SDL_JoystickID first_asked_id;
static BOOL first_asked_keyboard;

/* the controller of the port made player 1's (-1: the keyboard and mouse,
no gamepad on the first port then): whoever led the way to adding players
(lobby_screen.c's ADD PLAYERS) is player 1 and the top-left quarter,
whichever controller was connected first */
void platform_gamepad_make_first(int port)
{
	if (port < 0)
	{
		first_asked_keyboard = TRUE;
		first_asked_id = 0;
		first_asked = TRUE;
	}
	else if (port < PORT_COUNT && port_gamepad_ids[port])
	{
		first_asked_keyboard = FALSE;
		first_asked_id = port_gamepad_ids[port];
		first_asked = TRUE;
	}
}

/* the ports in connection order again, as before ADD PLAYERS (its preview
backed out of, or the game it joined over): waits for the gamepads to be
at rest, as platform_gamepad_make_first does */
void platform_gamepad_first_reset(void)
{
	if (!first_gamepad_id && !first_keyboard && !first_asked)
		return;
	first_asked_keyboard = FALSE;
	first_asked_id = 0;
	first_asked = TRUE;
}

/* each listed gamepad's port (port_of; -1 for none), the gamepads listed in
connection order; returns the number of ports in use: one past the last with
a gamepad, or kept for one */
static int gamepad_ports_assign(const SDL_JoystickID *listed, int count, BOOL keep, int *port_of)
{
	BOOL taken[PORT_COUNT] = { FALSE };
	int index, port, ports = 0;

	for (index = 0; index < count; index++)
		port_of[index] = -1;
	if (!keep)
	{
		/* (one person: the ports in connection order, none kept, but for
		the gamepad made first, on the first port, or none there when the
		keyboard was) */
		int order[PORT_COUNT];
		int ordered = 0, start = first_keyboard ? 1 : 0;

		for (index = 0; index < count && index < PORT_COUNT; index++)
		{
			if (first_gamepad_id && listed[index] == first_gamepad_id)
				order[ordered++] = index;
		}
		for (index = 0; index < count && index < PORT_COUNT; index++)
		{
			if (!first_gamepad_id || listed[index] != first_gamepad_id)
				order[ordered++] = index;
		}
		for (port = 0; port < PORT_COUNT; port++)
		{
			port_gamepad_ids[port] = 0;
			port_gamepad_kept[port] = FALSE;
		}
		for (index = 0; index < ordered && index + start < PORT_COUNT; index++)
		{
			port_gamepad_ids[index + start] = listed[order[index]];
			port_of[order[index]] = index + start;
			ports = index + start + 1;
		}
		return ports;
	}
	/* the controllers still connected keep their ports; an unplugged one's
	port is kept for the next */
	for (port = 0; port < PORT_COUNT; port++)
	{
		if (!port_gamepad_ids[port])
			continue;
		for (index = 0; index < count && !taken[port]; index++)
		{
			if (port_of[index] < 0 && listed[index] == port_gamepad_ids[port])
			{
				port_of[index] = port;
				taken[port] = TRUE;
			}
		}
		if (!taken[port])
		{
			port_gamepad_ids[port] = 0;
			port_gamepad_kept[port] = TRUE;
		}
	}
	/* a controller plugged in takes a kept port first, then a free one */
	for (index = 0; index < count; index++)
	{
		int free_port = -1;

		if (port_of[index] >= 0)
			continue;
		for (port = 0; port < PORT_COUNT && free_port < 0; port++)
		{
			if (!taken[port] && port_gamepad_kept[port])
				free_port = port;
		}
		for (port = 0; port < PORT_COUNT && free_port < 0; port++)
		{
			if (!taken[port])
				free_port = port;
		}
		if (free_port < 0)
			break;
		port_gamepad_ids[free_port] = listed[index];
		port_gamepad_kept[free_port] = FALSE;
		port_of[index] = free_port;
		taken[free_port] = TRUE;
	}
	for (port = 0; port < PORT_COUNT; port++)
	{
		if (taken[port] || port_gamepad_kept[port])
			ports = port + 1;
	}
	return ports;
}

/* the ports 1-3 whose gamepads also drive port 0 (gamepad_shares_first_port) */
static BOOL port_gamepad_shared[PORT_COUNT];

/* whether the gamepad on a port from 1 also drives port 0 now: while one
person plays the game (sharing: no menu up, nobody else playing here), any
gamepad drives their player, as any gamepad drives their menus (ui_widget.c,
widget_takes_any_controller). Windows can list another device as a gamepad
before the one in hand (a receiver's, a driver's virtual pad), and port 0
had only the first. A gamepad joins at rest: a button held as a menu closes
is not pressed again in the game */
static BOOL gamepad_shares_first_port(int port, BOOL sharing, BOOL present, BOOL idle)
{
	if (port <= 0 || port >= PORT_COUNT)
		return FALSE;
	if (!sharing || !present)
		port_gamepad_shared[port] = FALSE;
	else if (idle)
		port_gamepad_shared[port] = TRUE;
	return port_gamepad_shared[port];
}

/* ---------- SDL gamepads */

static BOOL gamepad_idle(SDL_Gamepad *gamepad);

/* more gamepads listed than there are ports (a receiver's or a driver's
virtual pads, Steam Input's, some keyboards, listed before the one in
hand): the ones that had a button pressed, which a device nobody holds
never has, while they stay connected */
enum
{
	MAXIMUM_LISTED_GAMEPADS = 32,
};
static SDL_JoystickID used_gamepad_ids[MAXIMUM_LISTED_GAMEPADS];

static BOOL gamepad_used(SDL_JoystickID id)
{
	int index;

	for (index = 0; index < MAXIMUM_LISTED_GAMEPADS; index++)
	{
		if (id && used_gamepad_ids[index] == id)
			return TRUE;
	}
	return FALSE;
}

/* the used gamepads kept in step with the ones listed: pressed[index] for
one with a button down now; one no longer listed is forgotten */
static void gamepads_used_update(const SDL_JoystickID *listed, const BOOL *pressed, int count)
{
	int index, slot;

	for (slot = 0; slot < MAXIMUM_LISTED_GAMEPADS; slot++)
	{
		for (index = 0; index < count && listed[index] != used_gamepad_ids[slot]; index++)
			;
		if (index >= count)
			used_gamepad_ids[slot] = 0;
	}
	for (index = 0; index < count; index++)
	{
		if (!pressed[index] || gamepad_used(listed[index]))
			continue;
		for (slot = 0; slot < MAXIMUM_LISTED_GAMEPADS && used_gamepad_ids[slot]; slot++)
			;
		if (slot < MAXIMUM_LISTED_GAMEPADS)
			used_gamepad_ids[slot] = listed[index];
	}
}

/* which of the listed gamepads are given to the ports (chosen: their places
in the list, in the list's order; returns how many, PORT_COUNT at most).
All of them when they fit. With more than fit: while people play here
(keep), first the ones that hold a port, so that nobody loses theirs to a
device listed before it; then player 1's own, then the ones used, each in
the list's order; then, while one person plays, the rest (while people play
here a port left free waits for a gamepad someone presses a button on, not
for a device nobody holds) */
static int gamepads_choose(const SDL_JoystickID *listed, int count, BOOL keep, int *chosen)
{
	BOOL picked[MAXIMUM_LISTED_GAMEPADS] = { FALSE };
	int index, pass, port, found = 0, total = 0;

	if (count > MAXIMUM_LISTED_GAMEPADS)
		count = MAXIMUM_LISTED_GAMEPADS;
	if (count <= PORT_COUNT)
	{
		for (index = 0; index < count; index++)
			chosen[index] = index;
		return count;
	}
	for (pass = 0; pass < (keep ? 3 : 4) && found < PORT_COUNT; pass++)
	{
		for (index = 0; index < count && found < PORT_COUNT; index++)
		{
			BOOL wanted = FALSE;

			if (picked[index])
				continue;
			switch (pass)
			{
			case 0:
				for (port = 0; keep && port < PORT_COUNT && !wanted; port++)
					wanted = port_gamepad_ids[port] == listed[index];
				break;
			case 1:
				wanted = first_gamepad_id && listed[index] == first_gamepad_id;
				break;
			case 2:
				wanted = gamepad_used(listed[index]);
				break;
			default:
				wanted = TRUE;
				break;
			}
			if (wanted)
			{
				picked[index] = TRUE;
				found++;
			}
		}
	}
	for (index = 0; index < count; index++)
	{
		if (picked[index])
			chosen[total++] = index;
	}
	return total;
}

static BOOL gamepad_any_button_down(SDL_Gamepad *gamepad)
{
	int index;

	for (index = 0; index < SDL_GAMEPAD_BUTTON_COUNT; index++)
	{
		if (SDL_GetGamepadButton(gamepad, (SDL_GamepadButton)index))
			return TRUE;
	}
	return FALSE;
}

/* the SDL gamepads by port (NULL for a port with none: gamepad_ports_assign);
returns the number of ports in use */
/* a determinism run (debug.determinism, determinism_check.c): its player is
the scripted one (debug.test_input) or the recording's, so no real device -
a key, the mouse, a controller that isn't a test's virtual one - is read:
one pressed while the map loaded was taken into the recording's first tick */
static int real_devices_ignored(void)
{
	static int known, ignored;

	if (!known)
	{
		const char *setting = config_string("debug.determinism");

		known = 1;
		/* Only a manual campaign capture takes live input. */
		if (setting && !strncmp(setting, "record:", 7) && config_boolean("debug.campaign_checkpoint"))
			return 0;
		ignored = setting && setting[0];
	}
	return ignored;
}

#if defined(HALO_ANDROID)
/* ---------- a handheld's own controls

A handheld's built-in controls are a gamepad to Android, and often say
they are plugged in (InputDevice.isExternal), so they are known here by
their names, from what owners have read off the devices: AYN's "Odin
Controller" (0x2020, 0x0111 in its Odin style, 0x0112 in Xbox), Retroid's
"Retroid Pocket Controller" (0x2022), AYANEO's "AYANEO Controller" (0x4001,
0x0428) and Anbernic's. The name is what counts: AYN's and Retroid's
systems put a plugged-in pad under their own ids too, with the pad's own
name. A built-in pad is player 1's, ahead of any other (sdl_gamepads), its
A and B and X and Y swap with input.swap_ab, and its extra buttons are back
paddles (gamepad_paddle_down) */
static BOOL gamepad_built_in(SDL_Gamepad *gamepad)
{
	static const char *const names[] =
	{
		"odin controller", "retroid pocket controller", "ayaneo controller", "anbernic",
	};
	const char *name = gamepad ? SDL_GetGamepadName(gamepad) : NULL;
	int index;

	if (!name)
		return FALSE;
	for (index = 0; index < (int)(sizeof(names) / sizeof(names[0])); index++)
	{
		size_t length = strlen(names[index]);

		if (!SDL_strncasecmp(name, names[index], length))
			return TRUE;
	}
	return FALSE;
}
#else
#define gamepad_built_in(gamepad) FALSE
#endif

static int sdl_gamepads(SDL_Gamepad *gamepads[PORT_COUNT])
{
	SDL_JoystickID *ids;
	SDL_JoystickID all_ids[MAXIMUM_LISTED_GAMEPADS];
	SDL_Gamepad *all[MAXIMUM_LISTED_GAMEPADS];
	SDL_JoystickID listed_ids[PORT_COUNT];
	SDL_Gamepad *listed[PORT_COUNT];
	int chosen[PORT_COUNT];
	int port_of[PORT_COUNT];
	int count = 0, index, found = 0, ports, every = 0;

	memset(gamepads, 0, sizeof(SDL_Gamepad *) * PORT_COUNT);
	ids = SDL_GetGamepads(&count);
#ifdef HALO_ANDROID
	{
		/* Android can list input devices with a few gamepad buttons (the
		emulator's keyboard, some phones' key devices) as generic gamepads:
		a handheld's own controls take the first ports, then recognised
		controllers, then the rest */
		int pass;

		for (pass = 0; pass < 3 && ids; pass++)
		{
			for (index = 0; index < count && every < MAXIMUM_LISTED_GAMEPADS; index++)
			{
				SDL_Gamepad *gamepad = SDL_GetGamepadFromID(ids[index]);
				SDL_GamepadType type;
				int rank;

				if (!gamepad)
					continue;
				type = SDL_GetGamepadType(gamepad);
				rank = gamepad_built_in(gamepad) ? 0 :
					type != SDL_GAMEPAD_TYPE_UNKNOWN && type != SDL_GAMEPAD_TYPE_STANDARD ? 1 : 2;
				if (rank == pass)
				{
					all_ids[every] = ids[index];
					all[every++] = gamepad;
				}
			}
		}
	}
#else
	for (index = 0; ids && index < count && every < MAXIMUM_LISTED_GAMEPADS; index++)
	{
		SDL_Gamepad *gamepad = SDL_GetGamepadFromID(ids[index]);

		if (gamepad && !(real_devices_ignored() && !SDL_IsJoystickVirtual(ids[index])))
		{
			all_ids[every] = ids[index];
			all[every++] = gamepad;
		}
	}
#endif
	/* (every one listed is looked at, not the first four: with more than
	fit, the ones in use get the ports: gamepads_choose) */
	if (every > PORT_COUNT)
	{
		BOOL pressed[MAXIMUM_LISTED_GAMEPADS];

		for (index = 0; index < every; index++)
			pressed[index] = gamepad_any_button_down(all[index]);
		gamepads_used_update(all_ids, pressed, every);
	}
	found = gamepads_choose(all_ids, every, pc_menu_split_players() != 0, chosen);
	for (index = 0; index < found; index++)
	{
		listed_ids[index] = all_ids[chosen[index]];
		listed[index] = all[chosen[index]];
	}
	SDL_free(ids);
	/* (player 1's gamepad, asked for, once every gamepad is at rest) */
	if (first_asked)
	{
		BOOL idle = TRUE;

		for (index = 0; index < found && idle; index++)
			idle = gamepad_idle(listed[index]);
		if (idle)
		{
			first_gamepad_id = first_asked_id;
			first_keyboard = first_asked_keyboard;
			first_asked = FALSE;
			platform_log("gamepads: player 1 is %s now", first_keyboard ? "the keyboard and mouse" :
				first_gamepad_id ? "the gamepad that led the way" : "port 1's, in connection order");
		}
	}
	ports = gamepad_ports_assign(listed_ids, found, pc_menu_split_players() != 0, port_of);
	for (index = 0; index < found; index++)
	{
		if (port_of[index] >= 0)
			gamepads[port_of[index]] = listed[index];
	}
	return ports;
}

/* the gamepad last used (its SDL id; 0 none yet), which the Controls screen
names first (Android's 32-bit guest has no SDL_GetGamepadID: the first; the
native 64-bit build has SDL itself, as gamepads_log says) */
#if !defined(HALO_ANDROID) || defined(HALO_64BIT)
#define GAMEPAD_IDS_AND_NAMES 1
static SDL_JoystickID last_used_gamepad;
#endif

int platform_gamepad_count(void)
{
	SDL_Gamepad *gamepads[PORT_COUNT];
	int ports = sdl_gamepads(gamepads), port, count = 0;

	for (port = 0; port < ports; port++)
	{
		if (gamepads[port])
			count++;
	}
	return count;
}

/* whether a controller is in use (64-bit Android's Forge: forge.c, and its
row, settings_rows.c): one connected that SDL knows by its type, or the one
last pressed while it is still connected. Android can list a phone's few
gamepad keys, or the emulator's keyboard, as a gamepad of no known type
(sdl_gamepads), which alone isn't one. Looked at again at most twice a
second: the Guide's SETTINGS asks for its rows many times a frame */
int platform_gamepad_in_use(void)
{
	static Uint64 looked_ms;
	static int in_use = -1;
	Uint64 now = SDL_GetTicks();

	if (in_use < 0 || now - looked_ms >= 500)
	{
		SDL_Gamepad *gamepads[PORT_COUNT];
		int ports = sdl_gamepads(gamepads), port;

		looked_ms = now;
		in_use = 0;
		for (port = 0; port < ports && !in_use; port++)
		{
			SDL_GamepadType type;

			if (!gamepads[port])
				continue;
			type = SDL_GetGamepadType(gamepads[port]);
			if (type != SDL_GAMEPAD_TYPE_UNKNOWN && type != SDL_GAMEPAD_TYPE_STANDARD)
				in_use = 1;
#ifdef GAMEPAD_IDS_AND_NAMES
			if (last_used_gamepad && SDL_GetGamepadID(gamepads[port]) == last_used_gamepad)
				in_use = 1;
#endif
		}
	}
	return in_use;
}

/* a gamepad's name (as it names itself, else its kind's) and its kind
(controller_layout.h's CONTROLLER_KIND_*): index -1 is the one last used,
else the first; -1 if there is none */
int platform_gamepad_describe(int index, char *name, size_t size)
{
	SDL_Gamepad *gamepads[PORT_COUNT];
	SDL_Gamepad *gamepad = NULL;
	int ports = sdl_gamepads(gamepads), count = 0, type, kind, each;
	const char *own;

	if (size)
		name[0] = 0;
	/* (the connected ones in port order, none between) */
	for (each = 0; each < ports; each++)
	{
		if (gamepads[each])
			gamepads[count++] = gamepads[each];
	}
	if (index < 0)
	{
#ifdef GAMEPAD_IDS_AND_NAMES
		for (each = 0; each < count && !gamepad; each++)
		{
			if (last_used_gamepad && SDL_GetGamepadID(gamepads[each]) == last_used_gamepad)
				gamepad = gamepads[each];
		}
#else
		(void)each;
#endif
		index = 0;
	}
	if (!gamepad && index < count)
		gamepad = gamepads[index];
	if (!gamepad)
		return -1;
	switch (SDL_GetGamepadType(gamepad))
	{
	case SDL_GAMEPAD_TYPE_XBOX360: type = 1; break;
	case SDL_GAMEPAD_TYPE_XBOXONE: type = 2; break;
	case SDL_GAMEPAD_TYPE_PS3: type = 3; break;
	case SDL_GAMEPAD_TYPE_PS4: type = 4; break;
	case SDL_GAMEPAD_TYPE_PS5: type = 5; break;
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
	case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: type = 6; break;
	default: type = 0; break;
	}
#ifndef GAMEPAD_IDS_AND_NAMES
	/* (Android's 32-bit guest reaches SDL only through host_imports.list,
	which has no SDL_GetGamepadName or SDL_GetGamepadID: the kind's name, the
	first pad) */
	own = NULL;
#else
	own = SDL_GetGamepadName(gamepad);
#endif
	kind = controller_layout_kind(type, own);
	if (size)
		snprintf(name, size, "%s", own && *own ? own : controller_layout_kind_title(kind));
	return kind;
}

/* whether one gamepad is port 1's (port_gamepad) */
static BOOL lone_gamepad_split;

/* no button of the gamepad held, its sticks and triggers at rest */
static BOOL gamepad_idle(SDL_Gamepad *gamepad)
{
	int index;

	for (index = 0; index < SDL_GAMEPAD_BUTTON_COUNT; index++)
	{
		if (SDL_GetGamepadButton(gamepad, (SDL_GamepadButton)index))
			return FALSE;
	}
	for (index = 0; index < SDL_GAMEPAD_AXIS_COUNT; index++)
	{
		if (abs(SDL_GetGamepadAxis(gamepad, (SDL_GamepadAxis)index)) > 8000)
			return FALSE;
	}
	return TRUE;
}

/* the split screen setup's SELECT PROFILE (a box for each controller):
player 1 joined there with the keyboard or the mouse, not with the one
gamepad, which is then its own controller, player 2's to join (#852); and
whether player 1 had joined there at the last poll. Told apart by the
gamepad: used in the second before player 1 joined, it was the one that
joined; else the keyboard's Enter or a click of the mouse did (which goes
to the menus straight, not through here: ui_widget.c) */
static BOOL keyboard_joined_setup;
static BOOL setup_player_1_joined;
static Uint64 lone_gamepad_used_ms;

/* whether the one gamepad is apart from the keyboard's controller while
nobody else plays here: the keyboard joined the split screen setup as
player 1, or the gamepad joined it (or plays) as player 2 */
static BOOL lone_gamepad_apart(SDL_Gamepad *gamepad)
{
	BOOL joined = pc_menu_split_setup_shown() && pc_menu_controller_joined(0);
	Uint64 now = SDL_GetTicks();

	if (!gamepad_idle(gamepad))
		lone_gamepad_used_ms = now;
	if (!joined)
		keyboard_joined_setup = FALSE;
	else if (!setup_player_1_joined)
		keyboard_joined_setup = !lone_gamepad_used_ms || now - lone_gamepad_used_ms > 1000;
	setup_player_1_joined = joined;
	return keyboard_joined_setup || pc_menu_controller_joined(1);
}

/* the gamepad of a port: the first shares port 0 with the keyboard, but for
two or more players with one gamepad (co-op, split screen, the keyboard's
player in the split screen setup: lone_gamepad_apart), port 1 has it (the
keyboard's player is 1, the gamepad's 2). It changes port only at rest:
a button held across the change would be pressed again on the other port
(the B that leaves a profile screen leaving the game as player 1's) */
static SDL_Gamepad *port_gamepad(SDL_Gamepad *gamepads[PORT_COUNT], int count, int port)
{
	if (count == 1 && gamepads[0])
	{
		/* (lone_gamepad_apart asked every time: it follows the joins) */
		BOOL apart = lone_gamepad_apart(gamepads[0]);
		BOOL split = pc_menu_split_players() != 0 || apart;

		if (split != lone_gamepad_split && gamepad_idle(gamepads[0]))
			lone_gamepad_split = split;
		if (lone_gamepad_split)
			return port == 1 ? gamepads[0] : NULL;
	}
	return port < count ? gamepads[port] : NULL;
}

static SHORT stick(Sint16 value, BOOL flip)
{
	int result = flip ? -(int)value - 1 : value;

	if (result < -32768) result = -32768;
	if (result > 32767) result = 32767;
	return (SHORT)result;
}

static void merge_button(XINPUT_GAMEPAD *pad, int analog_index, BOOL down)
{
	if (down)
		pad->bAnalogButtons[analog_index] = 0xff;
}

#ifdef HALO_PORT_GYRO_AIM
/* ---------- gyro aiming

The controller's gyroscope turns the view as well as the stick, each local
player from their own pad, as player_control.c adds the mouse's turn: the
turn since the last call, in radians (halo_linux_gyro_look). Whether it
aims is input.gyro_aim (true always, zoom only while zoomed in:
halo_linux_gyro_zoom_only); its sensitivity and invert are its own, apart
from the stick's (gyro_aim.h).

With SDL's sensors (HALO_PORT_GYRO_SDL) a pad's gyroscope and accelerometer
are turned on the first time its player's turn is asked for while gyro aim
is on, and off again when it is turned off. Each gyroscope sample goes
through the pad's filter (Lord BirchWood's: gyro_aim.c) as SDL's events
bring it (platform_gamepad_sensor). On the Switch the host reads the sensor
(port/switch/host/host_sdl2.c, host_sdl_gamepad_gyro) and gives the turn
already added up, with its own filter. */
#include "../../../linux/src/gyro_aim.h"

static struct
{
	struct gyro_aim_settings settings;
	unsigned long read_at;
} gyro = { { 0 }, (unsigned long)-1 };

/* (read again when the settings change) */
static void gyro_settings_read(void)
{
	if (gyro.read_at == config_changes())
		return;
	gyro.read_at = config_changes();
	gyro_aim_settings_parse(&gyro.settings, config_string("input.gyro_aim"),
#ifdef HALO_PORT_GYRO_SDL
		config_string("input.gyro_horizontal_axis"),
#else
		NULL,
#endif
		config_real("input.gyro_sensitivity_horizontal"), config_real("input.gyro_sensitivity_vertical"),
		config_boolean("input.gyro_invert_horizontal"), config_boolean("input.gyro_invert_vertical"),
#ifdef HALO_PORT_GYRO_SDL
		config_real("input.gyro_deadzone")
#else
		GYRO_AIM_DEADZONE_DEFAULT
#endif
		);
}

/* whether the gyroscope aims only while the player is zoomed in
(input.gyro_aim = "zoom"): player_control.c drops its turn otherwise */
int halo_linux_gyro_zoom_only(void)
{
	gyro_settings_read();
	return gyro.settings.zoom_only;
}

#ifdef HALO_PORT_GYRO_SDL
/* the pads whose sensors are on, or that have none */
#define GYRO_PADS 8
/* a turn the game has not taken for this long is dropped: the view does not
jump when play comes back from the menus or a pause */
#define GYRO_STALE_MS 200

enum
{
	_gyro_pad_free,
	_gyro_pad_on,
	_gyro_pad_no_sensor,
	/* (SDL listed a gyroscope but would not turn it on: not asked again
	until gyro aim is turned off and on, so the log says it once) */
	_gyro_pad_failed,
};

struct gyro_pad
{
	SDL_JoystickID id;
	int state;
	struct gyro_filter filter;
	/* the latest accelerometer reading (g), if the pad has one */
	int has_accel;
	float accel[3];
	/* the previous gyroscope sample's time (nanoseconds), 0 for none */
	Uint64 sample_ns;
	/* the turn not yet taken, and when it last was */
	float angle[3];
	Uint64 taken_ms;
};

/* (SDL's events arrive on the thread that pumps them, the turn is taken
on the game's) */
static pthread_mutex_t gyro_lock = PTHREAD_MUTEX_INITIALIZER;
static struct gyro_pad gyro_pads[GYRO_PADS];
static float gyro_deadzone;
static int gyro_sensors_wanted;

static struct gyro_pad *gyro_pad_find(SDL_JoystickID id)
{
	int index;

	for (index = 0; index < GYRO_PADS; index++)
		if (gyro_pads[index].state != _gyro_pad_free && gyro_pads[index].id == id)
			return &gyro_pads[index];
	return NULL;
}

/* a pad's place: a free one, else the one asked for the longest ago (a
controller gone: SDL never gives an ID twice) */
static struct gyro_pad *gyro_pad_add(SDL_JoystickID id)
{
	struct gyro_pad *pad = NULL;
	int index;

	for (index = 0; index < GYRO_PADS && !pad; index++)
		if (gyro_pads[index].state == _gyro_pad_free)
			pad = &gyro_pads[index];
	if (!pad)
	{
		pad = &gyro_pads[0];
		for (index = 1; index < GYRO_PADS; index++)
			if (gyro_pads[index].taken_ms < pad->taken_ms)
				pad = &gyro_pads[index];
	}
	memset(pad, 0, sizeof(*pad));
	pad->id = id;
	gyro_filter_reset(&pad->filter);
	return pad;
}

/* gyro aim turned off or on: every pad's sensors off, as the game
started, and every pad forgotten, so that one found with no gyroscope is
asked again */
static void gyro_sensors_off(void)
{
	SDL_JoystickID ids[GYRO_PADS];
	int index, count = 0;

	pthread_mutex_lock(&gyro_lock);
	for (index = 0; index < GYRO_PADS; index++)
	{
		if (gyro_pads[index].state == _gyro_pad_on)
			ids[count++] = gyro_pads[index].id;
		gyro_pads[index].state = _gyro_pad_free;
	}
	pthread_mutex_unlock(&gyro_lock);
	for (index = 0; index < count; index++)
	{
		SDL_Gamepad *gamepad = SDL_GetGamepadFromID(ids[index]);

		if (gamepad)
		{
			SDL_SetGamepadSensorEnabled(gamepad, SDL_SENSOR_GYRO, false);
			SDL_SetGamepadSensorEnabled(gamepad, SDL_SENSOR_ACCEL, false);
		}
	}
}

/* the sensors follow input.gyro_aim, in the menus too (XInputGetState,
each frame): turned off, every pad's go off at once */
static void gyro_sensors_follow(void)
{
	gyro_settings_read();
	if (gyro.settings.enabled == gyro_sensors_wanted)
		return;
	gyro_sensors_wanted = gyro.settings.enabled;
	gyro_sensors_off();
}

/* a pad's sensors on, the first time its turn is asked for; FALSE for a
pad with no gyroscope. A pad found with none is asked again each time
(cheap: SDL keeps the answer), so a sensor SDL finds later is used; a
controller plugged in again is a new ID to SDL, asked anew */
static BOOL gyro_sensors_on(SDL_Gamepad *gamepad, SDL_JoystickID id)
{
	struct gyro_pad *pad;
	BOOL on, listed;

	pthread_mutex_lock(&gyro_lock);
	pad = gyro_pad_find(id);
	if (pad)
	{
		on = pad->state == _gyro_pad_on;
		pthread_mutex_unlock(&gyro_lock);
		if (on || pad->state == _gyro_pad_failed || !SDL_GamepadHasSensor(gamepad, SDL_SENSOR_GYRO))
			return on;
		pthread_mutex_lock(&gyro_lock);
		/* (it has one now: asked again below) */
		pad = gyro_pad_find(id);
		if (pad)
			pad->state = _gyro_pad_free;
	}
	pthread_mutex_unlock(&gyro_lock);
	listed = SDL_GamepadHasSensor(gamepad, SDL_SENSOR_GYRO);
	on = listed && SDL_SetGamepadSensorEnabled(gamepad, SDL_SENSOR_GYRO, true);
	if (on && SDL_GamepadHasSensor(gamepad, SDL_SENSOR_ACCEL))
		SDL_SetGamepadSensorEnabled(gamepad, SDL_SENSOR_ACCEL, true);
	{
		const char *name = SDL_GetGamepadName(gamepad);

		platform_log("gyro aim: %s %s", name ? name : "(unnamed)",
			on ? "aims with its gyroscope" : "has no gyroscope SDL can read");
	}
	pthread_mutex_lock(&gyro_lock);
	pad = gyro_pad_add(id);
	pad->state = on ? _gyro_pad_on : listed ? _gyro_pad_failed : _gyro_pad_no_sensor;
	pad->taken_ms = SDL_GetTicks();
	pthread_mutex_unlock(&gyro_lock);
	return on;
}

/* a sensor's reading, from SDL's events (sdl_platform.c): data is the
gyroscope's radians a second or the accelerometer's metres a second
squared, on SDL's axes (gyro_aim.h's); timestamp_ns the reading's time */
void platform_gamepad_sensor(Uint32 id, int sensor, const float *data, Uint64 timestamp_ns)
{
	struct gyro_pad *pad;

	pthread_mutex_lock(&gyro_lock);
	pad = gyro_pad_find((SDL_JoystickID)id);
	if (pad && pad->state == _gyro_pad_on)
	{
		if (sensor == SDL_SENSOR_ACCEL)
		{
			pad->has_accel = TRUE;
			pad->accel[0] = data[0] / SDL_STANDARD_GRAVITY;
			pad->accel[1] = data[1] / SDL_STANDARD_GRAVITY;
			pad->accel[2] = data[2] / SDL_STANDARD_GRAVITY;
		}
		else if (sensor == SDL_SENSOR_GYRO)
		{
			float dt = pad->sample_ns && timestamp_ns > pad->sample_ns ?
				(float)(timestamp_ns - pad->sample_ns) * 1.0e-9f : 0.0f;

			pad->sample_ns = timestamp_ns;
			/* (the bias is learnt all the same) */
			if (SDL_GetTicks() - pad->taken_ms > GYRO_STALE_MS)
				pad->angle[0] = pad->angle[1] = pad->angle[2] = 0.0f;
			gyro_filter_sample(&pad->filter, data, pad->has_accel ? pad->accel : NULL, dt, gyro_deadzone,
				pad->angle);
		}
	}
	pthread_mutex_unlock(&gyro_lock);
}
#elif defined(HALO_SWITCH_CONSOLE)
void host_sdl_gamepad_gyro(unsigned int gamepad, float *yaw, float *pitch);
#endif

/* radians of yaw and pitch the pad on port gamepad_index turned since the
last call, with the settings' axis, sensitivity and invert; FALSE for
nothing */
int halo_linux_gyro_look(short gamepad_index, float *yaw, float *pitch)
{
#if defined(HALO_PORT_GYRO_SDL) || defined(HALO_SWITCH_CONSOLE)
	SDL_Gamepad *gamepads[PORT_COUNT];
	SDL_Gamepad *gamepad;
	int count;
#endif

	*yaw = 0.0f;
	*pitch = 0.0f;
	gyro_settings_read();
#ifdef HALO_PORT_GYRO_SDL
	gyro_sensors_follow();
#endif
	if (!gyro.settings.enabled || gamepad_index < 0)
		return FALSE;
#if defined(HALO_PORT_GYRO_SDL) || defined(HALO_SWITCH_CONSOLE)
	count = sdl_gamepads(gamepads);
	gamepad = port_gamepad(gamepads, count, gamepad_index);
	if (!gamepad)
		return FALSE;
#endif
#ifdef HALO_PORT_GYRO_SDL
	{
		SDL_JoystickID id = SDL_GetGamepadID(gamepad);
		struct gyro_pad *pad;
		float angle[3] = { 0.0f, 0.0f, 0.0f };

		if (!gyro_sensors_on(gamepad, id))
			return FALSE;
		pthread_mutex_lock(&gyro_lock);
		gyro_deadzone = gyro.settings.deadzone;
		pad = gyro_pad_find(id);
		if (pad)
		{
			if (SDL_GetTicks() - pad->taken_ms <= GYRO_STALE_MS)
				memcpy(angle, pad->angle, sizeof(angle));
			memset(pad->angle, 0, sizeof(pad->angle));
			pad->taken_ms = SDL_GetTicks();
		}
		pthread_mutex_unlock(&gyro_lock);
		gyro_aim_look(&gyro.settings, angle, yaw, pitch);
	}
#elif defined(HALO_SWITCH_CONSOLE)
	{
		float turn_yaw, turn_pitch;

		host_sdl_gamepad_gyro((unsigned int)(uintptr_t)gamepad, &turn_yaw, &turn_pitch);
		gyro_aim_turn(&gyro.settings, turn_yaw, turn_pitch, yaw, pitch);
	}
#endif
	return *yaw != 0.0f || *pitch != 0.0f;
}
#endif

/* a gamepad's buttons pressed and triggers pulled since its last reading
(platform_gamepad_presses_take): a tap let go of before the reading. From the
OpenH1 team's fix (g0atbutt, OpenH1 0473c477) */
struct gamepad_taps
{
	Uint32 buttons;
	unsigned int triggers;
};

/* the gamepad's taps, taken: once a reading */
static void gamepad_taps_take(SDL_Gamepad *gamepad, struct gamepad_taps *taps)
{
	taps->buttons = 0;
	taps->triggers = 0;
	if (gamepad)
		platform_gamepad_presses_take((Uint32)SDL_GetGamepadID(gamepad), &taps->buttons, &taps->triggers);
}

/* a button held, or pressed and let go of since the last reading */
static BOOL gamepad_button_down(SDL_Gamepad *gamepad, const struct gamepad_taps *taps, SDL_GamepadButton button)
{
	return SDL_GetGamepadButton(gamepad, button) || (taps && (taps->buttons & (1u << button)) != 0);
}

/* a trigger as 0 to 255; one pulled and let go of since the last reading
fully pulled */
static int gamepad_trigger(SDL_Gamepad *gamepad, const struct gamepad_taps *taps, SDL_GamepadAxis axis,
	unsigned int bit)
{
	int value = SDL_GetGamepadAxis(gamepad, axis);

	if (taps && (taps->triggers & bit) && value < PLATFORM_GAMEPAD_TRIGGER_PRESSED)
		return 255;
	return value * 255 / 32767;
}

/* whether this gamepad's A and B, and X and Y, are read the other way
round: a handheld's own controls, with input.swap_ab on */
static BOOL gamepad_face_swapped(SDL_Gamepad *gamepad)
{
#if defined(HALO_ANDROID)
	static unsigned long read_at = (unsigned long)-1;
	static BOOL swap;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		swap = config_boolean("input.swap_ab") ? TRUE : FALSE;
	}
	return swap && gamepad_built_in(gamepad);
#else
	(void)gamepad;
	return FALSE;
#endif
}

/* ---------- back paddles

Up to four back paddles, each bound to one of the Xbox controller's buttons
(input.paddle_1 to input.paddle_4: "none", "a", "b", "x", "y",
"black", "white", "lt", "rt", "ls", "rs", "back", "start", "up", "down",
"left", "right"). 1 to 4 are SDL's P1 to P4 (an Elite controller's, a
Steam Deck's with Steam Input off). On Android a handheld's own controls
send their extra buttons as Android's C, Z, 1 and 2 buttons, which SDL's
mapping for an unknown pad leaves out: those are read from the joystick
(buttons 17, 18, 20 and 21 there, SDL_sysjoystick.c's numbering). */
enum
{
	NUMBER_OF_PADDLES = 4,
};

static int paddle_binding(int paddle)
{
	static const char *const keys[NUMBER_OF_PADDLES] =
	{
		"input.paddle_1", "input.paddle_2", "input.paddle_3", "input.paddle_4",
	};
	static const char *const names[] =
	{
		"none", "a", "b", "x", "y", "black", "white", "lt", "rt", "ls", "rs", "back", "start", "up", "down",
		"left", "right", NULL,
	};
	static unsigned long read_at = (unsigned long)-1;
	static int bindings[NUMBER_OF_PADDLES];
	int index, name;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		for (index = 0; index < NUMBER_OF_PADDLES; index++)
		{
			const char *value = config_string(keys[index]);

			bindings[index] = 0;
			for (name = 0; value && names[name]; name++)
			{
				if (!SDL_strcasecmp(value, names[name]))
					bindings[index] = name;
			}
		}
	}
	return paddle >= 0 && paddle < NUMBER_OF_PADDLES ? bindings[paddle] : 0;
}

static BOOL gamepad_paddle_down(SDL_Gamepad *gamepad, int paddle)
{
	static const SDL_GamepadButton buttons[NUMBER_OF_PADDLES] =
	{
		SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2,
		SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, SDL_GAMEPAD_BUTTON_LEFT_PADDLE2,
	};

	if (SDL_GetGamepadButton(gamepad, buttons[paddle]))
		return TRUE;
#if defined(HALO_ANDROID)
	if (gamepad_built_in(gamepad))
	{
		static const int joystick_buttons[NUMBER_OF_PADDLES] = { 17, 20, 18, 21 };
		SDL_Joystick *joystick = SDL_GetGamepadJoystick(gamepad);

		return joystick && joystick_buttons[paddle] < SDL_GetNumJoystickButtons(joystick) &&
			SDL_GetJoystickButton(joystick, joystick_buttons[paddle]);
	}
#endif
	return FALSE;
}

static void gamepad_paddles_merge(SDL_Gamepad *gamepad, XINPUT_GAMEPAD *pad, int *left_trigger, int *right_trigger)
{
	static const WORD digital[] =
	{
		XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_START,
		XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT,
	};
	static const int analog[] =
	{
		XINPUT_GAMEPAD_A, XINPUT_GAMEPAD_B, XINPUT_GAMEPAD_X, XINPUT_GAMEPAD_Y, XINPUT_GAMEPAD_BLACK,
		XINPUT_GAMEPAD_WHITE,
	};
	int paddle;

	for (paddle = 0; paddle < NUMBER_OF_PADDLES; paddle++)
	{
		/* (1 "a" to 6 "white", 7 "lt", 8 "rt", 9 "ls" to 16 "right") */
		int binding = paddle_binding(paddle);

		if (!binding || !gamepad_paddle_down(gamepad, paddle))
			continue;
		if (binding <= 6)
			merge_button(pad, analog[binding - 1], TRUE);
		else if (binding == 7)
			*left_trigger = 255;
		else if (binding == 8)
			*right_trigger = 255;
		else
			pad->wButtons |= digital[binding - 9];
	}
}

static void sdl_gamepad_state(SDL_Gamepad *gamepad, XINPUT_GAMEPAD *pad)
{
	struct gamepad_taps tapped;
	struct gamepad_taps const *taps = &tapped;
	static const struct
	{
		SDL_GamepadButton button;
		WORD mask;
	} digital[] =
	{
		{ SDL_GAMEPAD_BUTTON_DPAD_UP, XINPUT_GAMEPAD_DPAD_UP },
		{ SDL_GAMEPAD_BUTTON_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_DOWN },
		{ SDL_GAMEPAD_BUTTON_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_LEFT },
		{ SDL_GAMEPAD_BUTTON_DPAD_RIGHT, XINPUT_GAMEPAD_DPAD_RIGHT },
		{ SDL_GAMEPAD_BUTTON_START, XINPUT_GAMEPAD_START },
		{ SDL_GAMEPAD_BUTTON_BACK, XINPUT_GAMEPAD_BACK },
		{ SDL_GAMEPAD_BUTTON_LEFT_STICK, XINPUT_GAMEPAD_LEFT_THUMB },
		{ SDL_GAMEPAD_BUTTON_RIGHT_STICK, XINPUT_GAMEPAD_RIGHT_THUMB },
	};
	int index;
	int left_trigger, right_trigger;
	SHORT value;

	/* (what was pressed and let go of since the last reading counts once) */
	gamepad_taps_take(gamepad, &tapped);
	for (index = 0; index < (int)(sizeof(digital) / sizeof(digital[0])); index++)
	{
		if (gamepad_button_down(gamepad, taps, digital[index].button))
			pad->wButtons |= digital[index].mask;
	}
	{
		/* (a handheld's own controls with A and B, X and Y swapped:
		input.swap_ab) */
		BOOL swapped = gamepad_face_swapped(gamepad);

		merge_button(pad, XINPUT_GAMEPAD_A, gamepad_button_down(gamepad, taps,
			swapped ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH));
		merge_button(pad, XINPUT_GAMEPAD_B, gamepad_button_down(gamepad, taps,
			swapped ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST));
		merge_button(pad, XINPUT_GAMEPAD_X, gamepad_button_down(gamepad, taps,
			swapped ? SDL_GAMEPAD_BUTTON_NORTH : SDL_GAMEPAD_BUTTON_WEST));
		merge_button(pad, XINPUT_GAMEPAD_Y, gamepad_button_down(gamepad, taps,
			swapped ? SDL_GAMEPAD_BUTTON_WEST : SDL_GAMEPAD_BUTTON_NORTH));
	}
	/* the Duke's white and black buttons sit where later pads have shoulders */
	merge_button(pad, XINPUT_GAMEPAD_WHITE, gamepad_button_down(gamepad, taps, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
	merge_button(pad, XINPUT_GAMEPAD_BLACK, gamepad_button_down(gamepad, taps, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
#if defined(SDL_PLATFORM_LINUX) && !defined(HALO_ANDROID)
	/* an original Xbox pad's black and white are BTN_C and BTN_Z (halo_xbox_pad_buttons.h) */
	if (xbox_pad_has_black_white_buttons(SDL_GetGamepadVendor(gamepad), SDL_GetGamepadProduct(gamepad)))
	{
		SDL_Joystick *joystick = SDL_GetGamepadJoystick(gamepad);

		if (joystick && SDL_GetNumJoystickButtons(joystick) >= XBOX_PAD_MINIMUM_JOYSTICK_BUTTONS)
		{
			merge_button(pad, XINPUT_GAMEPAD_BLACK, SDL_GetJoystickButton(joystick, XBOX_PAD_BLACK_JOYSTICK_BUTTON));
			merge_button(pad, XINPUT_GAMEPAD_WHITE, SDL_GetJoystickButton(joystick, XBOX_PAD_WHITE_JOYSTICK_BUTTON));
		}
	}
#endif

	left_trigger = gamepad_trigger(gamepad, taps, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1);
	right_trigger = gamepad_trigger(gamepad, taps, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 2);
	/* (the back paddles, as the buttons they are bound to: input.paddle_*) */
	gamepad_paddles_merge(gamepad, pad, &left_trigger, &right_trigger);
	if (left_trigger > pad->bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER])
		pad->bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] = (BYTE)left_trigger;
	if (right_trigger > pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER])
		pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] = (BYTE)right_trigger;

	/* (a button pressed, a trigger pulled or a stick pushed: this pad) */
	{
		int button;
		BOOL used = left_trigger > 64 || right_trigger > 64 ||
			abs(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX)) > 16000 ||
			abs(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY)) > 16000 HALO2(|| (__extension__ ({ int h2_bugfix1_pad_look_used(int, int); /* port: Halo 2 mode, the look stick a use too (h2_bugfix1.c) */ h2_bugfix1_pad_look_used(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX), SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY)); })));

		for (button = 0; button < SDL_GAMEPAD_BUTTON_COUNT && !used; button++)
			used = SDL_GetGamepadButton(gamepad, (SDL_GamepadButton)button);
		if (used)
		{
			last_input_scheme = scheme_of(gamepad);
			last_pad_scheme = last_input_scheme;
			last_input_seen = TRUE;
#ifdef HALO_HALO2
			if (gamepad_state_port == 0)
				FIRST_PLAYER_PAD_USED(gamepad, last_input_scheme);
#endif
#ifdef GAMEPAD_IDS_AND_NAMES
			last_used_gamepad = SDL_GetGamepadID(gamepad);
#endif
		}
	}
	/* a stick only overrides the keyboard when it is pushed further */
	value = stick(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX), FALSE);
	if (abs(value) > abs(pad->sThumbLX)) pad->sThumbLX = value;
	value = stick(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY), TRUE);
	if (abs(value) > abs(pad->sThumbLY)) pad->sThumbLY = value;
	value = stick(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX), FALSE);
	if (abs(value) > abs(pad->sThumbRX)) pad->sThumbRX = value;
	value = stick(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY), TRUE);
	if (abs(value) > abs(pad->sThumbRY)) pad->sThumbRY = value;
}

/* ---------- XAPI */

VOID WINAPI XInitDevices(DWORD preallocation_type_count, PXDEVICE_PREALLOC_TYPE preallocation_types)
{
	(void)preallocation_type_count;
	(void)preallocation_types;
	platform_sdl_initialize();
}

static DWORD connected_gamepads(void)
{
	SDL_Gamepad *gamepads[PORT_COUNT];
	int count = sdl_gamepads(gamepads);
	DWORD mask = XDEVICE_PORT0_MASK;
	int port;

	/* the first pad shares port 0 with the keyboard (port_gamepad) */
	for (port = 1; port < PORT_COUNT; port++)
	{
		if (port_gamepad(gamepads, count, port))
			mask |= 1UL << port;
	}
	return mask;
}

/* the gamepads on each port, in the game's log (debug.txt: the 32-bit builds'
platform_log reaches standard error alone), when they change, each with
SDL's mapping on a line of its own: which of the device's axes are the
sticks (a stick that turns too slowly on one axis, Android's #977, shows
there). Android's 32-bit guest has neither SDL_GetGamepadID nor
SDL_GetGamepadName; the native 64-bit build has SDL itself */
#if !defined(HALO_ANDROID) || defined(HALO_64BIT)
static void gamepads_log(void)
{
	static SDL_JoystickID logged[PORT_COUNT];
	static BOOL logged_once;
	SDL_Gamepad *gamepads[PORT_COUNT];
	SDL_JoystickID ids[PORT_COUNT];
	int count = sdl_gamepads(gamepads), port, listed = 0;
	char line[512];
	size_t length = 0;

	for (port = 0; port < PORT_COUNT; port++)
	{
		SDL_Gamepad *gamepad = port_gamepad(gamepads, count, port);

		ids[port] = gamepad ? SDL_GetGamepadID(gamepad) : 0;
	}
	if (logged_once && !memcmp(ids, logged, sizeof(ids)))
		return;
	logged_once = TRUE;
	memcpy(logged, ids, sizeof(ids));
	SDL_free(SDL_GetGamepads(&listed));
	length = (size_t)snprintf(line, sizeof(line), "gamepads: %d connected", listed);
	for (port = 0; port < PORT_COUNT && length < sizeof(line); port++)
	{
		SDL_Gamepad *gamepad = port_gamepad(gamepads, count, port);
		const char *name = gamepad ? SDL_GetGamepadName(gamepad) : NULL;

		if (gamepad)
		{
			length += (size_t)snprintf(line + length, sizeof(line) - length, "; port %d: %s", port + 1,
				name && *name ? name : "(unnamed)");
		}
	}
#ifdef HALO_64BIT
	platform_log("%s", line);
	for (port = 0; port < PORT_COUNT; port++)
	{
		SDL_Gamepad *gamepad = port_gamepad(gamepads, count, port);
		char *mapping = gamepad ? SDL_GetGamepadMapping(gamepad) : NULL;

		if (mapping)
			platform_log("gamepads: port %d's mapping: %s", port + 1, mapping);
		SDL_free(mapping);
	}
#else
	{
		void error(short priority, const char *format, ...);

		/* (cseries/errors.h's _error_log: debug.txt alone) */
		error(3, "%s", line);
	}
#endif
}
#endif

BOOL WINAPI XGetDeviceChanges(PXPP_DEVICE_TYPE device_type, PDWORD insertions, PDWORD removals)
{
	*insertions = 0;
	*removals = 0;
	if (device_type == XDEVICE_TYPE_GAMEPAD)
	{
		DWORD connected = connected_gamepads();

		*insertions = connected & ~reported_gamepads;
		*removals = reported_gamepads & ~connected;
#if !defined(HALO_ANDROID) || defined(HALO_64BIT)
		gamepads_log();
#endif
		reported_gamepads = connected;
	}
	else if (device_type == XDEVICE_TYPE_DEBUG_KEYBOARD)
	{
		if (!reported_keyboard)
		{
			*insertions = 1;
			reported_keyboard = TRUE;
		}
	}
	return *insertions || *removals;
}

HANDLE WINAPI XInputOpen(PXPP_DEVICE_TYPE device_type, DWORD port, DWORD slot,
	PXINPUT_POLLING_PARAMETERS polling_parameters)
{
	(void)slot;
	(void)polling_parameters;
	if (device_type == XDEVICE_TYPE_GAMEPAD && port < PORT_COUNT)
	{
		memset(&controllers[port], 0, sizeof(controllers[port]));
		controllers[port].open = TRUE;
		return (HANDLE)&controllers[port];
	}
	if (device_type == XDEVICE_TYPE_DEBUG_KEYBOARD && port == 0)
	{
		keyboard_device.open = TRUE;
		return (HANDLE)&keyboard_device;
	}
	SetLastError(ERROR_DEVICE_NOT_CONNECTED);
	return NULL;
}

VOID WINAPI XInputClose(HANDLE device)
{
	struct controller *controller = (struct controller *)device;

	if (controller)
		controller->open = FALSE;
}

static int controller_port(HANDLE device)
{
	int port;

	for (port = 0; port < PORT_COUNT; port++)
	{
		if (device == (HANDLE)&controllers[port] && controllers[port].open)
			return port;
	}
	return -1;
}

/* reads a controller's state; for port 0 the keyboard, mouse, debug input
and touchscreen are merged into the first gamepad's; runs on the game's main
thread (touch_input_gamepad relies on it); returns ERROR_SUCCESS or
ERROR_DEVICE_NOT_CONNECTED for an unknown port */
/* the server monitor (debug.network_test "monitor:<name>",
port/linux/game/net_monitor.c) plays nothing: no gamepad, keyboard or mouse
of this machine reaches the game */
static int input_blocked(void)
{
	static int checked, blocked;

	if (!checked)
	{
		checked = 1;
		blocked = !strncmp(config_string("debug.network_test"), "monitor:", 8);
	}
	return blocked;
}

#ifdef HALO_GUIDE
/* one person here, in the menus (pc_menu_split_players false): every
gamepad is theirs for the Delta Guide too, as every one drives the menus
(widget_takes_any_controller). Before, only port 0's opened it or moved in
it there, and a second controller (a PS5 controller beside the Steam
Deck's own, Steam Input's pad listed after a real one) did nothing, #1241.
Set at port 0's reading; the other pads' Back and Start that the Guide's
asks took (a hold of Back, Back and Start held together) are kept from
their own ports (guide_others_taken), and while the Guide is open, or a
pad still holds what it pressed there, their ports read at rest */
static BOOL guide_every_pad;
static WORD guide_others_taken;
static BOOL guide_port_rests[PORT_COUNT];
#endif

#if defined(__linux__) && !defined(HALO_ANDROID) && !defined(HALO_ANDROID32)
/* under gamescope (the Steam Deck's Game Mode), while the game's window
doesn't have the focus - Steam's menu or its Quick Access menu over the
game, which take it -, the controllers read at rest, and once it is back,
each until it is let go: with Steam Input off the game reads the Deck's
controls itself, and Steam's menus got the presses meant for them too,
#1819. The desktop's own window manager keeps the background presses as
before. The log says when it starts and ends */
static BOOL gamepads_held_by_steam(SDL_Gamepad *gamepads[], int count)
{
	static int gamescope = -1;
	static BOOL resting, logged;
	BOOL unfocused;
	int index;

	if (gamescope < 0)
	{
		const char *display = getenv("GAMESCOPE_WAYLAND_DISPLAY");

		gamescope = display && display[0] ? 1 : 0;
	}
	if (!gamescope)
		return FALSE;
	unfocused = platform_window_unfocused();
	if (unfocused)
		resting = TRUE;
	else if (resting)
	{
		resting = FALSE;
		for (index = 0; index < count; index++)
			resting = resting || (gamepads[index] && !gamepad_idle(gamepads[index]));
	}
	if (resting != logged)
	{
		logged = resting;
		platform_log("input: %s", resting ? "the window lost the focus under gamescope (Steam's menu): the "
			"controllers are held at rest" : "the controllers are the game's again");
	}
	return resting;
}
#else
#define gamepads_held_by_steam(gamepads, count) FALSE
#endif

DWORD WINAPI XInputGetState(HANDLE device, PXINPUT_STATE state)
{
	int port = controller_port(device);
	SDL_Gamepad *gamepads[PORT_COUNT];
	int count;

	memset(state, 0, sizeof(*state));
	if (port < 0)
		return ERROR_DEVICE_NOT_CONNECTED;
	/* (its controller there, its buttons never pressed) */
	if (input_blocked())
	{
		platform_pump_events();
		return ERROR_SUCCESS;
	}
#if !defined(HALO_ANDROID) && !defined(HALO_CONSOLE_NO_TEST_GAMEPADS)
	test_virtual_pads_update();
#endif
	platform_pump_events();
#ifdef HALO_PORT_GYRO_SDL
	/* (gyro aim's sensors off as soon as it is turned off) */
	if (port == 0)
		gyro_sensors_follow();
#endif
	count = sdl_gamepads(gamepads);
	if (port == 0)
	{
		struct platform_input_state input;

		platform_input_read(&input, TRUE);
		if (!real_devices_ignored())
			mouse_poll(&input);
		wheel_update();
		keyboard_actions_held = 0;
		number_keys_held = 0;
		game_menu_keys_held = 0;
		forge_keys_held = 0;
		menu_letters_held = 0;
		keys_held_over_switch(&input);
		test_input_menu_keys(&input);
		test_input_debug_camera(&input);
		test_input_aim();
		debug_camera_poll(&input);
		chat_escape_update(&input);
		if (!console_is_active() && !chat_typing && !real_devices_ignored())
		{
#ifdef HALO_GUIDE
			if (guide_capture)
			{
				guide_keyboard(&input, &state->Gamepad);
				/* (the keyboard's Enter and Escape kept apart from the pads'
				A and B, which CONFIRM BUTTON may swap) */
				guide_key_a = state->Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A];
				guide_key_b = state->Gamepad.bAnalogButtons[XINPUT_GAMEPAD_B];
				state->Gamepad.bAnalogButtons[XINPUT_GAMEPAD_A] = 0;
				state->Gamepad.bAnalogButtons[XINPUT_GAMEPAD_B] = 0;
			}
			else
#endif
			if (input.menus)
			{
				keyboard_gamepad(&input, &state->Gamepad);
				menu_letters_held = menu_letters(&input);
				/* (the carnage report: the chat's keys too) */
				if (game_engine_showing_postgame())
					keyboard_actions_held = keyboard_chat_actions(&input);
			}
			else
				keyboard_controls(&input, &state->Gamepad);
		}
#ifdef HALO_HALO2
		gamepad_state_port = 0;
		first_port_pad = port_gamepad(gamepads, count, 0);
#endif
		if (port_gamepad(gamepads, count, 0))
			sdl_gamepad_state(gamepads[0], &state->Gamepad);
		{
			/* one person in the game: every gamepad is theirs */
			BOOL sharing = !input.menus && !pc_menu_split_players();
			int other;

			for (other = 1; other < PORT_COUNT; other++)
			{
				SDL_Gamepad *gamepad = port_gamepad(gamepads, count, other);

				if (gamepad_shares_first_port(other, sharing, gamepad != NULL, gamepad && gamepad_idle(gamepad)))
					sdl_gamepad_state(gamepad, &state->Gamepad);
			}
		}
#ifdef HALO_GUIDE
		/* (CONFIRM BUTTON: RIGHT, the Guide's alone: the pads' right face
		button is its A, the bottom one its B; then the keyboard's back in) */
		if (guide_capture)
		{
			BYTE *buttons = state->Gamepad.bAnalogButtons;

			if (guide_confirm_swap)
			{
				BYTE a = buttons[XINPUT_GAMEPAD_A];

				buttons[XINPUT_GAMEPAD_A] = buttons[XINPUT_GAMEPAD_B];
				buttons[XINPUT_GAMEPAD_B] = a;
			}
			if (guide_key_a > buttons[XINPUT_GAMEPAD_A])
				buttons[XINPUT_GAMEPAD_A] = guide_key_a;
			if (guide_key_b > buttons[XINPUT_GAMEPAD_B])
				buttons[XINPUT_GAMEPAD_B] = guide_key_b;
			guide_key_a = guide_key_b = 0;
		}
#endif
		test_input_gamepad(&state->Gamepad); HALO2({ void halo2_test_pad_apply(XINPUT_GAMEPAD *pad); halo2_test_pad_apply(&state->Gamepad); })
		touch_input_gamepad(&state->Gamepad);
#if defined(HALO_ANDROID) || defined(HALO_ANDROID32)
		touch_input_controls(&state->Gamepad, input.menus);
#endif
#ifdef HALO_GUIDE
		{
			/* (the first player's own gamepads: port 0's, and those sharing
			its player; in the menus with one person here, every one:
			guide_every_pad) */
			SDL_Gamepad *own[PORT_COUNT];
			int own_count = 0, other;
			WORD others = 0;

			guide_every_pad = input.menus && !pc_menu_split_players();
			if (port_gamepad(gamepads, count, 0))
				own[own_count++] = port_gamepad(gamepads, count, 0);
			for (other = 1; other < PORT_COUNT; other++)
			{
				SDL_Gamepad *gamepad = port_gamepad(gamepads, count, other);

				if (!gamepad || !(port_gamepad_shared[other] || guide_every_pad))
					continue;
				own[own_count++] = gamepad;
				/* (its Back and Start, read as they are: its taps stay its
				port's own reading's) */
				if (!port_gamepad_shared[other])
				{
					if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_BACK))
						others |= XINPUT_GAMEPAD_BACK;
					if (SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_START))
						others |= XINPUT_GAMEPAD_START;
				}
			}
#ifdef HALO_CAPTURE
			/* (first: a capture's Back is not DELTA's hold, nor, cleared from
			the pad, a release that would make a tap: guide_asks cancels the
			hold while capture_combination is set) */
			capture_asks(&input, own, own_count, &state->Gamepad);
#endif
			if (others)
			{
				/* (the asks over port 0's buttons and the others' Back and
				Start; port 0 keeps its own as the asks left them, and the
				others' that the asks took stay off their ports) */
				XINPUT_GAMEPAD asked = state->Gamepad;
				WORD mine = state->Gamepad.wButtons & (XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_START);

				asked.wButtons |= others;
				guide_asks(&input, own, own_count, &asked);
				state->Gamepad.wButtons = (WORD)((state->Gamepad.wButtons & ~(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_START)) |
					(asked.wButtons & mine));
				guide_others_taken = (WORD)(others & ~asked.wButtons);
			}
			else
			{
				guide_asks(&input, own, own_count, &state->Gamepad);
				guide_others_taken = 0;
			}
			/* (the Guide open: the other pads move in it too, and their
			ports rest until each is let go) */
			if (guide_capture && guide_every_pad)
			{
				for (other = 1; other < PORT_COUNT; other++)
				{
					SDL_Gamepad *gamepad = port_gamepad(gamepads, count, other);

					if (gamepad && !port_gamepad_shared[other])
					{
						sdl_gamepad_state(gamepad, &state->Gamepad);
						guide_port_rests[other] = TRUE;
					}
				}
			}
		}
		guide_take(&state->Gamepad);
#endif
		if (abs(state->Gamepad.sThumbRX) > STICK_AIMING_DEFLECTION ||
			abs(state->Gamepad.sThumbRY) > STICK_AIMING_DEFLECTION)
		{
			pthread_mutex_lock(&mouse_lock);
			stick_aimed_ms = SDL_GetTicks();
			pthread_mutex_unlock(&mouse_lock);
		}
	}
	else if (port_gamepad(gamepads, count, port))
	{
#ifdef HALO_HALO2
		gamepad_state_port = port;
#endif
		sdl_gamepad_state(port_gamepad(gamepads, count, port), &state->Gamepad);
#ifdef HALO_GUIDE
		/* (guide_every_pad: what the Guide's asks took, and the pad at rest
		while the Guide is open and until it is let go after) */
		if (guide_every_pad)
			state->Gamepad.wButtons &= (WORD)~guide_others_taken;
		if (guide_port_rests[port])
		{
			if (!guide_capture && gamepad_idle(port_gamepad(gamepads, count, port)))
				guide_port_rests[port] = FALSE;
			else
				memset(&state->Gamepad, 0, sizeof(state->Gamepad));
		}
#endif
	}
#ifdef HALO_HALO2
	/* (tests: HALO_TEST_PROMPT_PAD=<port>, that port's controller used, at every reading of any port) */
	{
		static int test_port = -2;

		if (test_port == -2)
			test_port = SDL_getenv("HALO_TEST_PROMPT_PAD") ? atoi(SDL_getenv("HALO_TEST_PROMPT_PAD")) : -1;
		if (test_port >= 0)
		{
			last_input_scheme = last_pad_scheme = 1;
			last_input_seen = TRUE;
			if (test_port == 0)
				FIRST_PLAYER_USED(1);
		}
	}
#endif

	/* (Steam's menus over the game under gamescope: gamepads_held_by_steam,
	read once a frame, at port 0's) */
	{
		static BOOL held;

		if (port == 0)
			held = gamepads_held_by_steam(gamepads, count);
		if (held)
			memset(&state->Gamepad, 0, sizeof(state->Gamepad));
	}
	if (memcmp(&state->Gamepad, &controllers[port].previous, sizeof(state->Gamepad)))
	{
		controllers[port].packet_number++;
		controllers[port].previous = state->Gamepad;
	}
	state->dwPacketNumber = controllers[port].packet_number;
	return ERROR_SUCCESS;
}

/* every rumble the port sends goes through here: input.controller_vibration
(on by default) lets none reach the hardware while it is false. HALO_RUMBLE_LOG=1
logs the first dropped call and then every 20th */
static unsigned long rumble_suppressed;
static bool rumble_pad(SDL_Gamepad *gamepad, Uint16 low, Uint16 high, Uint32 milliseconds)
{
	if (!config_boolean("input.controller_vibration"))
	{
		if ((low || high) && (rumble_suppressed++ % 20) == 0 && getenv("HALO_RUMBLE_LOG"))
			fprintf(stderr, "rumble: suppressed (input.controller_vibration=false) low=%u high=%u, %lu so far\n",
				(unsigned)low, (unsigned)high, rumble_suppressed);
		return true;
	}
	return SDL_RumbleGamepad(gamepad, low, high, milliseconds);
}

/* the Guide's buzz (platform_guide_buzz): until when, and how strong */
#define GUIDE_BUZZ_TIME 120
#define GUIDE_BUZZ_LOW 0x3000
#define GUIDE_BUZZ_HIGH 0x5000
static Uint64 guide_buzz_until;

/* the first player's pads (port 0's, and those sharing its player) buzz
for GUIDE_BUZZ_TIME: the Guide's refused press. The game's own rumble,
refreshed every frame, keeps it up meanwhile (XInputSetState) */
void platform_guide_buzz(void)
{
	SDL_Gamepad *gamepads[PORT_COUNT];
	int count = sdl_gamepads(gamepads), port;

	guide_buzz_until = SDL_GetTicks() + GUIDE_BUZZ_TIME;
	for (port = 0; port < PORT_COUNT; port++)
	{
		if ((port == 0 || port_gamepad_shared[port]) && port_gamepad(gamepads, count, port))
			rumble_pad(port_gamepad(gamepads, count, port), GUIDE_BUZZ_LOW, GUIDE_BUZZ_HIGH, GUIDE_BUZZ_TIME);
	}
}

DWORD WINAPI XInputSetState(HANDLE device, PXINPUT_FEEDBACK feedback)
{
	WORD low, high;
	int port = controller_port(device);
	SDL_Gamepad *gamepads[PORT_COUNT];
	int count;

	if (!feedback)
		return ERROR_INVALID_PARAMETER;
	feedback->Header.dwStatus = ERROR_SUCCESS;
	if (port < 0)
		return ERROR_DEVICE_NOT_CONNECTED;
#if defined(HALO_ANDROID) || defined(HALO_ANDROID32)
	/* the phone vibrates for the touch controls' player */
	if (port == 0 && config_boolean("input.controller_vibration"))
		touch_input_rumble(feedback->Rumble.wLeftMotorSpeed, feedback->Rumble.wRightMotorSpeed);
#endif
	count = sdl_gamepads(gamepads);
	low = feedback->Rumble.wLeftMotorSpeed;
	high = feedback->Rumble.wRightMotorSpeed;
	/* (the Guide's buzz, while it lasts, not stopped by the game's) */
	if (port == 0 && SDL_GetTicks() < guide_buzz_until)
	{
		low = low > GUIDE_BUZZ_LOW ? low : GUIDE_BUZZ_LOW;
		high = high > GUIDE_BUZZ_HIGH ? high : GUIDE_BUZZ_HIGH;
	}
	if (port_gamepad(gamepads, count, port))
	{
		/* the game refreshes the motors every frame; rumble a little longer
		than that so they do not stutter */
		rumble_pad(port_gamepad(gamepads, count, port), low, high, 100);
	}
	if (port == 0)
	{
		int other;

		/* (and the gamepads sharing port 0's player: XInputGetState) */
		for (other = 1; other < PORT_COUNT; other++)
		{
			if (port_gamepad_shared[other] && port_gamepad(gamepads, count, other))
			{
				rumble_pad(port_gamepad(gamepads, count, other), low, high, 100);
			}
		}
	}
	return ERROR_SUCCESS;
}

DWORD WINAPI XInputDebugInitKeyboardQueue(PXINPUT_DEBUG_KEYQUEUE_PARAMETERS parameters)
{
	(void)parameters;
	return ERROR_SUCCESS;
}

DWORD WINAPI XInputDebugGetKeystroke(PXINPUT_DEBUG_KEYSTROKE keystroke)
{
	struct platform_keystroke next;

	memset(keystroke, 0, sizeof(*keystroke));
	while (platform_next_keystroke(&next))
	{
		BOOL key_up = (next.flags & XINPUT_DEBUG_KEYSTROKE_FLAG_KEYUP) != 0;

		/* key ups always pass, so no key is left latched down; while typing,
		escape does not (it cancels, as B: the game's own escape leaves the
		menus, main.c); text chat's line and log take every key, escape
		included (chat.c: it closes them) */
#ifdef HALO_GUIDE
		/* (the Guide takes the keys: only their key ups pass) */
		if (guide_capture && !key_up && !console_is_active() && !text_typing)
			continue;
#endif
		if (key_up || next.virtual_key == VK_OEM_3_BACKQUOTE || console_is_active() || chat_typing ||
			(text_typing && next.virtual_key != 0x1B /* escape */))
		{
			keystroke->VirtualKey = next.virtual_key;
			keystroke->Ascii = next.ascii;
			keystroke->Flags = next.flags;
			return ERROR_SUCCESS;
		}
	}
	return ERROR_HANDLE_EOF;
}

#ifdef HALO_HALO2
/* (port, Halo 2 and Halo 3 modes: Project Ark's xinput_sdl.c) the campaign
harnesses' "@aim pad lx ly rx ry buttons reads" (player_control.c): the
sticks (-1 to 1) and buttons held for that many pad reads - buttons 1 the
right trigger, 2 the left, 4 the left stick's click, 8 A, 16 B, 32 the
right stick's click, 64 Y, 128 X, 256 white, 512 black, 1024 Back -, let go in a
cutscene (a press there skips it) */
static struct
{
	float sticks[4];
	int trigger;
	int reads;
} halo2_test_pad_hold;

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads)
{
	halo2_test_pad_hold.sticks[0] = lx;
	halo2_test_pad_hold.sticks[1] = ly;
	halo2_test_pad_hold.sticks[2] = rx;
	halo2_test_pad_hold.sticks[3] = ry;
	halo2_test_pad_hold.trigger = trigger;
	halo2_test_pad_hold.reads = reads;
}

void halo2_test_pad_apply(XINPUT_GAMEPAD *pad)
{
	extern unsigned char cinematic_in_progress(void);

	static int held, held_trigger;

	if (halo2_test_pad_hold.reads > 0 && cinematic_in_progress())
		halo2_test_pad_hold.reads = 0;
	if (halo2_test_pad_hold.reads <= 0)
	{
		/* (a hold ended: what it set let go - the state is the caller's,
		kept from read to read, and nothing else clears a trigger or a
		button that no pad holds) */
		if (held)
		{
			int b;

			held = 0;
			pad->sThumbLX = pad->sThumbLY = pad->sThumbRX = pad->sThumbRY = 0;
			for (b = 0; b < 8; b++)
				pad->bAnalogButtons[b] = 0;
			pad->wButtons &= (WORD)~(XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB | XINPUT_GAMEPAD_BACK);
		}
		return;
	}
	/* (a hold whose buttons changed lets go of
	the ones it no longer holds - they stayed down before, as a release does
	not come from anywhere else) */
	if (held && halo2_test_pad_hold.trigger != held_trigger)
	{
		int b;

		for (b = 0; b < 8; b++)
			pad->bAnalogButtons[b] = 0;
		pad->wButtons &= (WORD)~(XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB | XINPUT_GAMEPAD_BACK);
	}
	held_trigger = halo2_test_pad_hold.trigger;
	held = 1;
	halo2_test_pad_hold.reads--;
	pad->sThumbLX = (SHORT)(halo2_test_pad_hold.sticks[0] * 32767.0f);
	pad->sThumbLY = (SHORT)(halo2_test_pad_hold.sticks[1] * 32767.0f);
	pad->sThumbRX = (SHORT)(halo2_test_pad_hold.sticks[2] * 32767.0f);
	pad->sThumbRY = (SHORT)(halo2_test_pad_hold.sticks[3] * 32767.0f);
	if (halo2_test_pad_hold.trigger & 1)
		pad->bAnalogButtons[XINPUT_GAMEPAD_RIGHT_TRIGGER] = 255;
	if (halo2_test_pad_hold.trigger & 2)
		pad->bAnalogButtons[XINPUT_GAMEPAD_LEFT_TRIGGER] = 255;
	if (halo2_test_pad_hold.trigger & 4)
		pad->wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
	if (halo2_test_pad_hold.trigger & 8)
		pad->bAnalogButtons[XINPUT_GAMEPAD_A] = 255;
	if (halo2_test_pad_hold.trigger & 16)
		pad->bAnalogButtons[XINPUT_GAMEPAD_B] = 255;
	if (halo2_test_pad_hold.trigger & 32)
		pad->wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
	if (halo2_test_pad_hold.trigger & 64)
		pad->bAnalogButtons[XINPUT_GAMEPAD_Y] = 255;
	if (halo2_test_pad_hold.trigger & 128)
		pad->bAnalogButtons[XINPUT_GAMEPAD_X] = 255;
	if (halo2_test_pad_hold.trigger & 256)
		pad->bAnalogButtons[XINPUT_GAMEPAD_WHITE] = 255;
	if (halo2_test_pad_hold.trigger & 512)
		pad->bAnalogButtons[XINPUT_GAMEPAD_BLACK] = 255;
	/* (Back: the scoreboard while held) */
	if (halo2_test_pad_hold.trigger & 1024)
		pad->wButtons |= XINPUT_GAMEPAD_BACK;
}
#endif

#ifdef HALO_HALO2
/* whether both sticks are clicked in now, on any pad, or the keyboard's
Crouch and Zoom are held (the stick clicks' actions) - for a screen drawn
while nothing else reads input (Halo 3's loading screen's date egg). Reads
the pads as they are, taking no taps from the game's own reading */
int halo_stick_clicks_held(void)
{
	SDL_Gamepad *gamepads[PORT_COUNT];
	struct platform_input_state input;
	int count, k, slot, crouch = 0, zoom = 0;

	if (input_blocked())
		return 0;
#if !defined(HALO_ANDROID) && !defined(HALO_CONSOLE_NO_TEST_GAMEPADS)
	test_virtual_pads_update();
#endif
	platform_pump_events();
	count = sdl_gamepads(gamepads);
	for (k = 0; k < count; k++)
	{
		if (gamepads[k] && SDL_GetGamepadButton(gamepads[k], SDL_GAMEPAD_BUTTON_LEFT_STICK) &&
			SDL_GetGamepadButton(gamepads[k], SDL_GAMEPAD_BUTTON_RIGHT_STICK))
			return 1;
	}
	platform_input_read(&input, FALSE);
	bindings_read();
	for (slot = 0; slot < MAXIMUM_BINDINGS; slot++)
	{
		crouch |= input_held(&input, bindings[HALO_KEYBOARD_CROUCH][slot]) != 0;
		zoom |= input_held(&input, bindings[HALO_KEYBOARD_ZOOM][slot]) != 0;
	}
	return crouch && zoom;
}
#endif
