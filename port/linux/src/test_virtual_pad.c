/*
TEST_VIRTUAL_PAD.C

port, tests only (the Halo 2 / Halo 3 build, HALO_HALO2): a controller made
of nothing, for testing the game with a controller where no real one is
(under Xvfb). HALO_TEST_VIRTUAL_PAD=<file> attaches an SDL virtual gamepad
(SDL_AttachVirtualJoystick: this process's alone - no other program sees
it, unlike a uinput device) as SDL starts, and a thread of its own plays
the file's lines on it, so the setup screen, the Delta Guide and the games
all get it the way they get a real pad (its Guide button too):

    wait MS                      nothing pressed for MS milliseconds
    waittick N                   until the game's tick reaches N (a game running)
    press BUTTON[+BUTTON..] MS   held MS milliseconds (default 120), then let go
    hold BUTTON[+BUTTON..] MS    the same (for clarity in a script)
    stick left|right X Y MS      a stick at X Y (-1..1, y up) for MS, then centred
    down BUTTON[+..] / up BUTTON  pressed until its "up" (with sticks and other buttons)
    set left|right X Y           a stick put at X Y and left there
    p2 LINE                      the line played on a second pad (HALO_TEST_VIRTUAL_PAD_SECOND=1)
    mark TEXT                    a line in the log (screenshots are timed by it)
    part                         the start of the next run's lines: the game started
                                 again (SWITCH GAME, SETUP) plays the script from the
                                 part after the one this run played
                                 (HALO_TEST_VIRTUAL_PAD_PART counts, from 1)

BUTTON: a b x y back start guide lb rb ls rs up down left right lt rt.
Lines starting with # are left out. Every press is logged ("virtual pad:").
Without the variable nothing here runs.
*/

#ifdef HALO_HALO2

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

static SDL_Joystick *virtual_pad;
/* (HALO_TEST_VIRTUAL_PAD_SECOND=1: a second pad, played by the lines that
start "p2 "; the line's pad while it plays) */
static SDL_Joystick *virtual_pad2, *line_pad;

static int button_named(const char *name)
{
	static const struct { const char *name; int button; } names[] =
	{
		{ "a", SDL_GAMEPAD_BUTTON_SOUTH }, { "b", SDL_GAMEPAD_BUTTON_EAST }, { "x", SDL_GAMEPAD_BUTTON_WEST },
		{ "y", SDL_GAMEPAD_BUTTON_NORTH }, { "back", SDL_GAMEPAD_BUTTON_BACK }, { "start", SDL_GAMEPAD_BUTTON_START },
		{ "guide", SDL_GAMEPAD_BUTTON_GUIDE }, { "lb", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER },
		{ "rb", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER }, { "ls", SDL_GAMEPAD_BUTTON_LEFT_STICK },
		{ "rs", SDL_GAMEPAD_BUTTON_RIGHT_STICK }, { "up", SDL_GAMEPAD_BUTTON_DPAD_UP },
		{ "down", SDL_GAMEPAD_BUTTON_DPAD_DOWN }, { "left", SDL_GAMEPAD_BUTTON_DPAD_LEFT },
		{ "right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT },
		/* (the triggers are axes: -2, -3) */
		{ "lt", -2 }, { "rt", -3 },
	};
	size_t index;

	for (index = 0; index < sizeof(names) / sizeof(*names); index++)
	{
		if (!SDL_strcasecmp(name, names[index].name))
			return names[index].button;
	}
	return -1;
}

static void buttons_set(char *list, int down)
{
	char *save = NULL, *name;

	for (name = SDL_strtok_r(list, "+", &save); name; name = SDL_strtok_r(NULL, "+", &save))
	{
		int button = button_named(name);

		if (button >= 0)
			SDL_SetJoystickVirtualButton(line_pad, button, down);
		else if (button == -2 || button == -3)
			SDL_SetJoystickVirtualAxis(line_pad, button == -2 ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER :
				SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, down ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);
		else
			platform_log("virtual pad: no button %s", name);
	}
}

static int SDLCALL virtual_pad_thread(void *data)
{
	FILE *file = (FILE *)data;
	char line[256];
	const char *part_text = getenv("HALO_TEST_VIRTUAL_PAD_PART");
	int part = part_text && atoi(part_text) > 0 ? atoi(part_text) : 1, at = 1;
	char next[16];

	/* (a start of the game from this one - exec - plays the next part) */
	snprintf(next, sizeof(next), "%d", part + 1);
	SDL_setenv_unsafe("HALO_TEST_VIRTUAL_PAD_PART", next, 1);
	platform_log("virtual pad: playing part %d", part);
	while (fgets(line, sizeof(line), file))
	{
		char verb[32] = "", what[160] = "";
		double x = 0, y = 0;
		long ms = 0;

		line[strcspn(line, "\r\n")] = '\0';
		if (!line[0] || line[0] == '#')
			continue;
		line_pad = virtual_pad;
		if (!strncmp(line, "p2 ", 3))
		{
			if (!virtual_pad2)
				continue;
			memmove(line, line + 3, strlen(line + 3) + 1);
			line_pad = virtual_pad2;
		}
		if (sscanf(line, "%31s", verb) != 1)
			continue;
		if (!strcmp(verb, "part"))
		{
			if (++at > part)
				break;
			continue;
		}
		if (at != part)
			continue;
		if (!strcmp(verb, "wait") && sscanf(line, "%*s %ld", &ms) == 1)
			SDL_Delay((Uint32)ms);
		else if (!strcmp(verb, "waittick") && sscanf(line, "%*s %ld", &ms) == 1)
		{
			/* (build round 3: until the game's tick reaches N - a level's load time varies with the machine's load) */
			long test_virtual_pad_game_tick(void);

			while (test_virtual_pad_game_tick() < ms)
				SDL_Delay(20);
			platform_log("virtual pad: tick %ld reached", test_virtual_pad_game_tick());
		}
		else if (!strcmp(verb, "press") || !strcmp(verb, "hold"))
		{
			char copy[160];

			ms = 120;
			if (sscanf(line, "%*s %159s %ld", what, &ms) < 1)
				continue;
			platform_log("virtual pad: %s %s %ld ms", verb, what, ms);
			snprintf(copy, sizeof(copy), "%s", what);
			buttons_set(copy, 1);
			SDL_Delay((Uint32)ms);
			snprintf(copy, sizeof(copy), "%s", what);
			buttons_set(copy, 0);
			/* (a gap after it, so that two presses are two) */
			SDL_Delay(80);
		}
		else if (!strcmp(verb, "stick") && sscanf(line, "%*s %159s %lf %lf %ld", what, &x, &y, &ms) == 4)
		{
			int right = !strcmp(what, "right");
			Sint16 ax = (Sint16)(x * 32767.0), ay = (Sint16)(-y * 32767.0);

			platform_log("virtual pad: stick %s %.2f %.2f %ld ms", what, x, y, ms);
			SDL_SetJoystickVirtualAxis(line_pad, right ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX, ax);
			SDL_SetJoystickVirtualAxis(line_pad, right ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY, ay);
			SDL_Delay((Uint32)ms);
			SDL_SetJoystickVirtualAxis(line_pad, right ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX, 0);
			SDL_SetJoystickVirtualAxis(line_pad, right ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY, 0);
			SDL_Delay(80);
		}
		else if ((!strcmp(verb, "down") || !strcmp(verb, "up")) && sscanf(line, "%*s %159s", what) == 1)
		{
			/* (build round 3: held until its "up", so a stick and buttons can be
			down together - driving with LT, RB while moving) */
			platform_log("virtual pad: %s %s", verb, what);
			buttons_set(what, !strcmp(verb, "down"));
		}
		else if (!strcmp(verb, "set") && sscanf(line, "%*s %159s %lf %lf", what, &x, &y) == 3)
		{
			/* ("set left|right X Y": the stick left there until the next set) */
			int right = !strcmp(what, "right");

			platform_log("virtual pad: set %s %.2f %.2f", what, x, y);
			SDL_SetJoystickVirtualAxis(line_pad, right ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX, (Sint16)(x * 32767.0));
			SDL_SetJoystickVirtualAxis(line_pad, right ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY, (Sint16)(-y * 32767.0));
		}
		else if (!strcmp(verb, "mark"))
		{
			platform_log("virtual pad: mark %s", line + 5);
			/* (build round 3: "mark shot..." also saves the next frame to debug.screenshot_directory) */
			if (!strncmp(line + 5, "shot", 4))
			{
				void halo_test_screenshot(void);

				halo_test_screenshot();
			}
		}
		else
			platform_log("virtual pad: line not understood: %s", line);
	}
	fclose(file);
	platform_log("virtual pad: script done");
	return 0;
}

/* sdl_platform.c, once SDL's gamepads have started */
void test_virtual_pad_start(void)
{
	static int started;
	const char *path = getenv("HALO_TEST_VIRTUAL_PAD");
	SDL_VirtualJoystickDesc desc;
	SDL_JoystickID id;
	FILE *file;

	if (started || !path || !path[0])
		return;
	started = 1;
	file = fopen(path, "r");
	if (!file)
	{
		platform_log("virtual pad: can't read %s", path);
		return;
	}
	/* (a test's window need not have the focus: SDL otherwise stops passing
	on the pad's changes once the window is in the background) */
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	SDL_INIT_INTERFACE(&desc);
	desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
	desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
	desc.vendor_id = 0x045E;
	desc.product_id = 0x028E;
	desc.name = "Chupathingy test pad (virtual)";
	id = SDL_AttachVirtualJoystick(&desc);
	if (!id || !(virtual_pad = SDL_OpenJoystick(id)))
	{
		platform_log("virtual pad: not attached (%s)", SDL_GetError());
		fclose(file);
		return;
	}
	/* (the triggers at rest) */
	SDL_SetJoystickVirtualAxis(virtual_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
	SDL_SetJoystickVirtualAxis(virtual_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
	platform_log("virtual pad: attached (%s), playing %s", desc.name, path);
	if (getenv("HALO_TEST_VIRTUAL_PAD_SECOND") && atoi(getenv("HALO_TEST_VIRTUAL_PAD_SECOND")) > 0)
	{
		desc.name = "Chupathingy test pad 2 (virtual)";
		id = SDL_AttachVirtualJoystick(&desc);
		if (id && (virtual_pad2 = SDL_OpenJoystick(id)) != NULL)
		{
			SDL_SetJoystickVirtualAxis(virtual_pad2, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
			SDL_SetJoystickVirtualAxis(virtual_pad2, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
			platform_log("virtual pad: a second attached (%s): the lines \"p2 ...\"", desc.name);
		}
		else
			platform_log("virtual pad: a second not attached (%s)", SDL_GetError());
	}
	SDL_DetachThread(SDL_CreateThread(virtual_pad_thread, "virtual pad", file));
}

#endif
