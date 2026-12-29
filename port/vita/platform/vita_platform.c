/*
VITA_PLATFORM.C

The game's window and system events on the Vita (sdl_platform.h, in place
of the game's sdl_platform.c): the display is GXM's (host/vita_gxm.c, under
the Direct3D device of platform/d3d8_gxm.c), SDL3 is up for the sound only
(dsound_sdl.c's mixer), and what a desktop's window has that a handheld does
not (a mouse, a keyboard, a clipboard, message boxes, other windows) answers
as nothing there.
*/

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "port_config.h"
#include "sdl_platform.h"
#include "vita_host.h"
#include "vita_gxm.h"

static BOOL sdl_started;
static BOOL menus_active;

#ifdef HALO_CONSOLE_TICK_OVERLAP
#include "tick_overlap.h"

/* ---------- the tick beside the render (HALO_CONSOLE_TICK_OVERLAP, the
game's port/linux/include/tick_overlap.h): its two threads' waits on kernel
semaphores (vitasdk's pthread_cond_timedwait slept through broadcasts to
its deadline: Halo CE Vita's 1-2 s campaign freezes), the tick on the third
core (the render worker has the second: d3d8_gxm.c), the process clock */

/* (a frame-split build's: platform/vita_frame_split.c) */
void vita_frame_split_tick_thread(void) __attribute__((weak));

static int tick_wake_wait(int id, unsigned long timeout_us)
{
	/* (the host's: 0 taken, 1 timed out; the game's: 1 woken, 0 not) */
	int result = vita_host_wake_wait(id, timeout_us);

	return result == 0 ? 1 : result == 1 ? 0 : result;
}

static void tick_thread_started(void)
{
	/* HALO_TICK_CORE (0-2): the tick's core, 2 by default */
	const char *setting = getenv("HALO_TICK_CORE");
	int core = setting ? atoi(setting) : 2;

	vita_host_pin_current_thread(core >= 0 && core <= 2 ? core : 2);
	vita_host_thread_watch("tick");
	if (vita_frame_split_tick_thread)
		vita_frame_split_tick_thread();
}

__attribute__((constructor)) static void tick_overlap_port(void)
{
	static const struct console_tick_overlap_port port =
	{
		vita_host_wake_create,
		tick_wake_wait,
		vita_host_wake_signal,
		tick_thread_started,
		vita_host_time_us,
	};

	console_tick_overlap_port_set(&port);
}
#endif

BOOL platform_sdl_initialize(void)
{
	if (sdl_started)
		return TRUE;
	SDL_SetHint(SDL_HINT_APP_NAME, "Warthog");
	/* (GXM owns the display: host/vita_gxm.c; the pad is read directly:
	host/vita_input.c) */
	if (!SDL_Init(SDL_INIT_AUDIO | SDL_INIT_EVENTS))
	{
		platform_log("SDL_Init failed: %s", SDL_GetError());
		return FALSE;
	}
	sdl_started = TRUE;
	return TRUE;
}

/* GXM, the display and the renderer (host/vita_gxm.c), the memory window
mapped for the GPU */
BOOL platform_video_initialize(unsigned long width, unsigned long height)
{
	static int result = -1;
	unsigned long size = 0;
	void *arena;

	(void)width;
	(void)height;
	if (result >= 0)
		return result == 0;
	if (!platform_sdl_initialize())
		platform_log("SDL is not up: no sound");
	/* (Fourth core helpers' level, the game's setting, read here on the
	game's thread before the renderer's threads ask for it) */
	vita_host_fourth_core_level();
	arena = vita_host_arena(&size);
	result = arena ? vgxm_initialize(arena, size) : -1;
	if (result != 0)
		result = 1;
	return result == 0;
}

void platform_video_drawable_size(int *width, int *height)
{
	*width = 960;
	*height = 544;
}

void platform_video_window_size(int *width, int *height)
{
	*width = 960;
	*height = 544;
}

void platform_video_present_area(int *x, int *y, int *width, int *height)
{
	*x = 0;
	*y = 0;
	*width = 960;
	*height = 544;
}

void platform_video_swap(void)
{
}

BOOL platform_video_hdr(float *sdr_white, float *headroom)
{
	*sdr_white = 1.0f;
	*headroom = 1.0f;
	return FALSE;
}

BOOL platform_video_float_window(void)
{
	return FALSE;
}

void platform_display_apply(void)
{
}

BOOL platform_screen_mode(long *width, long *height)
{
	(void)width;
	(void)height;
	return FALSE;
}

/* the one display: the Vita's 960x544 */
int platform_display_resolutions(long *widths, long *heights, int maximum)
{
	if (maximum < 1)
		return 0;
	widths[0] = 960;
	heights[0] = 544;
	return 1;
}

int platform_display_native_size(long *width, long *height)
{
	*width = 960;
	*height = 544;
	return 1;
}

int platform_window_sizes(long *widths, long *heights, int maximum)
{
	return platform_display_resolutions(widths, heights, maximum);
}

int halo_interpolation_enabled(void)
{
	static int enabled;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("display.interpolation");
	}
	return enabled;
}

void platform_pump_events(void)
{
	if (sdl_started)
		SDL_PumpEvents();
}

void platform_mouse_capture(BOOL capture)
{
	(void)capture;
}

void platform_show_message(const char *title, const char *message)
{
	platform_log("%s: %s", title, message);
}

/* nothing to offer here: the first start's screens find the player's game
files and copy a disc image's maps before the game starts (host/vita_setup.c,
port/vita/setup) */
BOOL platform_offer_game_data(char *destination, unsigned long size)
{
	(void)destination;
	(void)size;
	return FALSE;
}

/* (the main menu's QUIT) the process ends */
void platform_request_quit(void)
{
	platform_log("quit asked for");
	exit(0);
}

void platform_menus_set_active(BOOL active)
{
	menus_active = active;
}

void platform_binding_capture_begin(void)
{
}

int platform_binding_capture_poll(int *input)
{
	(void)input;
	return 0;
}

void platform_scoreboard_scroll(int open, long *notches, long *pages)
{
	(void)open;
	*notches = 0;
	*pages = 0;
}

void platform_ui_pointer_set_active(BOOL active)
{
	(void)active;
}

BOOL platform_ui_pointer_read(struct platform_ui_pointer *pointer)
{
	(void)pointer;
	return FALSE;
}

void platform_test_pointer_event(float x, float y, int button, int wheel)
{
	(void)x;
	(void)y;
	(void)button;
	(void)wheel;
}

void platform_input_read(struct platform_input_state *state, BOOL consume_motion)
{
	(void)consume_motion;
	memset(state, 0, sizeof(*state));
}

/* ---------- the system's keyboard (host/vita_ime.c)

The game's on-screen keyboard, its menus' text fields and the Guide's search
open it themselves (the game's HALO_CONSOLE_SYSTEM_KEYBOARD:
console_system_keyboard_*, below) and take what was entered. A field that
still takes keys (platform_text_field: the game list's passwords, Online
Games' and an invite's) opens it as a password's; what is entered there
comes back as keystrokes, each character pressed and let go, then Enter; a
cancel types nothing. While the keyboard is up, and after it until every
button has been let go of (the one that closed it), the game gets no
buttons (vita_xinput.c) */

/* 0 the pad is the game's, 1 the keyboard is up, 2 it has gone and a
button is still held */
int vita_ime_active;
/* who opened it: 0 none, 1 a field that takes keys, 2 the game */
static int ime_owner;
static struct
{
	struct platform_keystroke queue[256];
	int head, count;
} typed;

static void typed_key(BYTE virtual_key, CHAR ascii)
{
	struct platform_keystroke *keystroke;
	int release;

	for (release = 0; release < 2 && typed.count < (int)(sizeof(typed.queue) / sizeof(typed.queue[0])); release++)
	{
		keystroke = &typed.queue[(typed.head + typed.count++) % (sizeof(typed.queue) / sizeof(typed.queue[0]))];
		keystroke->virtual_key = virtual_key;
		keystroke->ascii = release ? 0 : ascii;
		keystroke->flags = release ? 0x40 : 0;
	}
}

/* (the Windows virtual key a character's key has: the game passes on only
keys it knows, input_xbox.c) */
static BYTE typed_virtual_key(char c)
{
	static const char oem[] = ";=,-./`[\\]'";
	static const char oem_shifted[] = ":+<_>?~{|}\"";
	static const char digit_shifted[] = ")!@#$%^&*(";
	static const BYTE oem_keys[] = { 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xC0, 0xDB, 0xDC, 0xDD, 0xDE };
	const char *found;

	if (c >= 'a' && c <= 'z')
		return (BYTE)(c - 32);
	if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')
		return (BYTE)c;
	if (c && (found = strchr(oem, c)) != NULL)
		return oem_keys[found - oem];
	if (c && (found = strchr(oem_shifted, c)) != NULL)
		return oem_keys[found - oem_shifted];
	if (c && (found = strchr(digit_shifted, c)) != NULL)
		return (BYTE)('0' + (found - digit_shifted));
	return 0;
}

static void ime_closed(void)
{
	ime_owner = 0;
	vita_ime_active = 2;
}

/* once a frame (XInputGetState): a keyboard put away ended, a field's
answer typed, and the pad given back once its buttons are let go of */
void vita_ime_pump(int buttons_held)
{
	unsigned short text[72];
	int result, index;

	vita_ime_service();
	if (ime_owner == 1)
	{
		result = vita_ime_poll(text, (int)(sizeof(text) / sizeof(text[0])));
		if (result)
		{
			ime_closed();
			if (result > 0)
			{
				for (index = 0; text[index]; index++)
				{
					if (text[index] >= 0x20 && text[index] <= 0x7E)
						typed_key(typed_virtual_key((char)text[index]), (CHAR)text[index]);
				}
				typed_key(0x0D, '\r');
			}
			/* (cancelled: the field stays, and B closes it, as the desktop's
			escape does not reach a field) */
		}
	}
	if (vita_ime_active == 2 && !buttons_held)
		vita_ime_active = 0;
}

BOOL platform_next_keystroke(struct platform_keystroke *keystroke)
{
	if (!typed.count)
		return FALSE;
	*keystroke = typed.queue[typed.head];
	typed.head = (typed.head + 1) % (int)(sizeof(typed.queue) / sizeof(typed.queue[0]));
	typed.count--;
	return TRUE;
}

void platform_test_keystroke(int scancode, int modifiers)
{
	(void)scancode;
	(void)modifiers;
}

int platform_movie_skip_pressed(void)
{
	return 0;
}

/* the game's own (HALO_CONSOLE_SYSTEM_KEYBOARD: interface/virtual_keyboard.h) */

long console_system_keyboard_open(wchar_t const *caption, wchar_t const *text, long maximum, long masked)
{
	static const unsigned short untitled[] = { 0 };

	if (ime_owner)
		return 0;
	if (vita_ime_open(caption ? (const unsigned short *)caption : untitled, (const unsigned short *)text,
		(int)maximum, masked != 0) != 0)
		return 0;
	ime_owner = 2;
	vita_ime_active = 1;
	return 1;
}

long console_system_keyboard_poll(wchar_t *text, long size)
{
	int result;

	if (ime_owner != 2)
		return -1;
	result = vita_ime_poll((unsigned short *)text, (int)size);
	if (result)
		ime_closed();
	return result;
}

void console_system_keyboard_close(void)
{
	if (ime_owner != 2)
		return;
	vita_ime_close();
	ime_closed();
}

/* ---------- a keyboard's typing: the game's on-screen keyboard opens the
system's itself (console_system_keyboard_open, above) */

void platform_text_typing(int typing)
{
	(void)typing;
}

void platform_text_field(int typing)
{
	/* (a field opened: the keyboard, its text shown as dots, as the
	field's own stars) */
	static const unsigned short title[] = { 'P', 'a', 's', 's', 'w', 'o', 'r', 'd', 0 };
	static const unsigned short empty[] = { 0 };

	if (typing && !ime_owner && vita_ime_open(title, empty, 32, 1) == 0)
	{
		ime_owner = 1;
		vita_ime_active = 1;
	}
	else if (!typing && ime_owner == 1)
	{
		vita_ime_close();
		ime_closed();
	}
}

void platform_chat_typing(int typing)
{
	(void)typing;
}

int platform_chat_escape(void)
{
	return 0;
}

int platform_clipboard_get(char *text, int size)
{
	if (size > 0)
		text[0] = 0;
	return 0;
}

void platform_clipboard_set(const char *text)
{
	(void)text;
}

int platform_take_clipboard_invite(char *text, int size)
{
	if (size > 0)
		text[0] = 0;
	return 0;
}

void platform_open_url(const char *url)
{
	platform_log("a web page the Vita does not open: %s", url);
}
