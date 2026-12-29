/*
VITA_SETUP.C

The Vita's first start and the updater's screens: the console hooks of
HALO_CONSOLE_SETUP_SCREENS (the game's port/linux/include/
halo_console_features.h) over the setup screens (port/vita/setup), before
the game's renderer starts.

	console_setup_start          main, before the maps are looked for
	vita_setup_folder_asked      main: GAME FOLDER, when the settings' row
	                             asked for it (setup_game_folder), before
	                             the maps are looked for there
	vita_setup_maps              main: the maps found, offered, copied
	                             (setup_find_maps); the Vita's part of what
	                             platform_offer_game_data and
	                             platform_import_start/poll are on the
	                             desktop, whose sdl_platform.c the Vita
	                             replaces
	console_setup_after_data     once the maps are there: the first
	                             start's YOUR GAMES and old saves screens
	                             (first_start: setup/setup_first.c), then
	                             the updater's part before the game
	                             (vita_updater_console_check:
	                             host/vita_update.c)
	console_port_screen          the settings' SWITCH GAME, YOUR GAMES,
	                             COPY OLD SAVES and GAME FOLDER rows
	                             (HALO_CONSOLE_PORT_SCREENS): the game
	                             started again, into that screen
	launcher_restart_to_setup,
	console_game_picker_offered,
	console_level_refused, console_level_without_map,
	console_campaign_missing_words
	                             CHOOSE A GAME asked for by a game's menus,
	                             and the port's word on the levels sent to
	                             the card (HALO_CONSOLE_GAME_PICKER: "the
	                             game chosen" below)
	console_setup_update_question, console_setup_screen_open, _progress,
	_close, console_setup_notice  the updater's question, its progress and
	                             a failure, as updater.c asks them

The picture is drawn by the processor into one of two 960x544 buffers in
CDRAM (a user RAM block when CDRAM has no room), handed to the display;
when the screens are done the display is blacked out and the buffers
given back, before the renderer makes its own (host/vita_gxm.c). The
buttons are read from the pad, the confirm button the system's (circle in
Japan). While a copy runs, the PS button is locked and the system is kept
from sleeping (as Halo CE Vita's Steam download did).

The first start's two screens are shown once: first_start.txt in the data
folder says which have been (a line each, "games" and "saves"). The
settings' rows leave setup_show.txt there, naming the screen, and start the
program again; the start that finds the file removes it and shows that
screen whatever first_start.txt says.

env.txt's test knobs: HALO_SETUP_ONLY_OWN=1 (no other app's folders looked
at, maps or saves, and the first start's two screens not shown: the first
start on a card that has Halo CE Vita's, and unattended test runs),
HALO_SETUP_FIRST=1 (the two screens shown at this start whatever
first_start.txt and HALO_SETUP_ONLY_OWN say), HALO_SETUP_WIFI (the Wi-Fi
address YOUR GAMES says: an address, or "off" for not connected),
HALO_SETUP_FREE_MB (the free space said), HALO_SETUP_UPDATE_TEST=1 (the
update screens shown once with a made-up version, nothing fetched, in
place of the updater's own part),
HALO_SETUP_PAD (presses for a test: "x@5000 d@6200", a button - x o t s u d
l r S - and when, in milliseconds from the first screen) and
HALO_SETUP_SHOTS=1 (the screens' pictures written to the data folder's
setup-shots, a new one at most every 1.5 s, as BMP files).
*/

#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/devctl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <psp2/shellutil.h>
#include <psp2/system_param.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "posix.h"
#include "save_import.h"
#include "setup.h"
#include "setup_games.h"
#include "setup_screens.h"
#include "setup_words.h"
#include "vita_folder.h"
#include "vita_host.h"
#include "vita_update.h"
#include "vita_version.h"

#ifndef VITA_DATA_DIRECTORY
#define VITA_DATA_DIRECTORY "ux0:data/warthog-vita"
#endif

/* the release's data folder (a dev build reads its maps and disc image too) */
#define RELEASE_DATA_DIRECTORY "ux0:data/warthog-vita"
/* the screen a settings row asked for, for the start that shows it */
#define SETUP_SHOW_FILE VITA_DATA_DIRECTORY "/setup_show.txt"

void console_setup_start(void);
void console_setup_after_data(const char *data_root);
void *console_setup_screen_open(void);
void console_setup_screen_progress(void *screen, float fraction, const char *title, const char *line);
void console_setup_screen_close(void *screen);
void console_setup_notice(const char *first, const char *second);
int console_setup_update_question(const char *latest, const char *current);
void vita_updater_console_check(void);
int vita_setup_maps(void);
void vita_setup_folder_asked(void);
void vita_setup_display_release(void);
void vita_host_awake_hold(int on);

/* ---------- the display */

#define DISPLAY_BYTES (SETUP_WIDTH * SETUP_HEIGHT * 4)

static struct
{
	SceUID blocks[2];
	void *buffers[2];
	int current;
	int open;
	int failed;
	int kept; /* closed, but the display still reads a buffer (display_close) */
} display;

static void log_text(const char *line)
{
	vita_host_log(line);
}

static void *display_block(SceUID *uid, int index)
{
	static const struct { SceKernelMemBlockType type; unsigned int alignment; } kinds[] =
	{
		{ SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 256 * 1024 },
		{ SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, 1024 * 1024 },
	};
	unsigned int kind;
	void *base = NULL;

	for (kind = 0; kind < sizeof(kinds) / sizeof(*kinds); kind++)
	{
		unsigned int size = (DISPLAY_BYTES + kinds[kind].alignment - 1) & ~(kinds[kind].alignment - 1);

		*uid = sceKernelAllocMemBlock(index ? "setup display 1" : "setup display 0", kinds[kind].type, size, NULL);
		if (*uid >= 0 && sceKernelGetMemBlockBase(*uid, &base) >= 0)
			return base;
		if (*uid >= 0)
			sceKernelFreeMemBlock(*uid);
		*uid = -1;
	}
	return NULL;
}

static void display_free(void)
{
	int index;

	for (index = 0; index < 2; index++)
	{
		if (display.blocks[index] >= 0)
			sceKernelFreeMemBlock(display.blocks[index]);
		display.blocks[index] = -1;
		display.buffers[index] = NULL;
	}
	display.kept = 0;
	log_text("setup: the screens' display given back");
}

static void display_close(void)
{
	SceDisplayFrameBuf shown;

	if (!display.open)
		return;
	/* (black, then the buffers given back once the display has let go) */
	sceDisplaySetFrameBuf(NULL, SCE_DISPLAY_SETBUF_NEXTFRAME);
	sceDisplayWaitVblankStart();
	sceDisplayWaitVblankStart();
	display.open = 0;
	/* Vita3K takes no NULL: it goes on reading the last buffer, and crashes
	once that is freed. A display that still names one of them keeps them
	until the game has drawn (vita_setup_display_release) */
	memset(&shown, 0, sizeof(shown));
	shown.size = sizeof(shown);
	if (sceDisplayGetFrameBuf(&shown, SCE_DISPLAY_SETBUF_IMMEDIATE) >= 0 && shown.base &&
		(shown.base == display.buffers[0] || shown.base == display.buffers[1]))
	{
		display.kept = 1;
		log_text("setup: the display still shows the screens; their memory is kept until the game draws");
		return;
	}
	display_free();
}

/* (the heartbeat thread, once the game's own frames are shown) */
void vita_setup_display_release(void)
{
	if (display.kept)
		display_free();
}

static int display_ready(void)
{
	int index;

	if (display.open)
		return 1;
	if (display.failed)
		return 0;
	if (display.kept)
	{
		display.kept = 0;
		display.open = 1;
		return 1;
	}
	for (index = 0; index < 2; index++)
	{
		display.buffers[index] = display_block(&display.blocks[index], index);
		if (!display.buffers[index])
		{
			display.open = 1;
			display_close();
			display.failed = 1;
			log_text("setup: no memory for the screens' display");
			return 0;
		}
	}
	display.open = 1;
	display.current = 0;
	return 1;
}

/* (HALO_SETUP_SHOTS) the picture as a 32-bit BMP in the data folder's
setup-shots, when it differs from the last one written and 1.5 s have
passed */
static void shot_write(const unsigned char *pixels)
{
	static int count;
	static unsigned long long last_time;
	static unsigned int last_sum;
	const char *wanted = getenv("HALO_SETUP_SHOTS");
	unsigned long long now = sceKernelGetProcessTimeWide() / 1000;
	unsigned char header[54];
	unsigned int sum = 2166136261u, index, row;
	char path[160];
	unsigned char *picture, *line;
	SceUID file;

	if (!wanted || *wanted != '1' || count >= 60 || (count && now - last_time < 1500))
		return;
	for (index = 0; index < DISPLAY_BYTES; index += 64)
		sum = (sum ^ pixels[index] ^ pixels[index + 1] << 8 ^ pixels[index + 2] << 16) * 16777619u;
	if (count && sum == last_sum)
		return;
	sceIoMkdir(VITA_DATA_DIRECTORY "/setup-shots", 0777);
	snprintf(path, sizeof(path), VITA_DATA_DIRECTORY "/setup-shots/%02d.bmp", count);
	/* (the whole picture made first and written at once: a row at a time,
	each write waited behind a disc image copy's on the card, and the
	screens stopped for as long) */
	picture = malloc(sizeof(header) + DISPLAY_BYTES);
	if (!picture)
		return;
	memset(header, 0, sizeof(header));
	header[0] = 'B', header[1] = 'M';
	*(unsigned int *)(void *)(header + 2) = sizeof(header) + DISPLAY_BYTES;
	*(unsigned int *)(void *)(header + 10) = sizeof(header);
	*(unsigned int *)(void *)(header + 14) = 40;
	*(int *)(void *)(header + 18) = SETUP_WIDTH;
	*(int *)(void *)(header + 22) = -SETUP_HEIGHT;
	header[26] = 1, header[28] = 32;
	*(unsigned int *)(void *)(header + 34) = DISPLAY_BYTES;
	memcpy(picture, header, sizeof(header));
	line = picture + sizeof(header);
	for (row = 0; row < SETUP_HEIGHT; row++, line += SETUP_WIDTH * 4)
	{
		const unsigned char *from = pixels + row * SETUP_WIDTH * 4;

		for (index = 0; index < SETUP_WIDTH; index++)
		{
			line[index * 4] = from[index * 4 + 2];
			line[index * 4 + 1] = from[index * 4 + 1];
			line[index * 4 + 2] = from[index * 4];
			line[index * 4 + 3] = 0xFF;
		}
	}
	file = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
	if (file >= 0)
	{
		sceIoWrite(file, picture, sizeof(header) + DISPLAY_BYTES);
		sceIoClose(file);
	}
	free(picture);
	last_time = now;
	last_sum = sum;
	count++;
}

static void present(const unsigned char *pixels)
{
	SceDisplayFrameBuf frame;

	shot_write(pixels);
	if (!display_ready())
		return;
	memcpy(display.buffers[display.current], pixels, DISPLAY_BYTES);
	memset(&frame, 0, sizeof(frame));
	frame.size = sizeof(frame);
	frame.base = display.buffers[display.current];
	frame.pitch = SETUP_WIDTH;
	frame.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
	frame.width = SETUP_WIDTH;
	frame.height = SETUP_HEIGHT;
	sceDisplaySetFrameBuf(&frame, SCE_DISPLAY_SETBUF_NEXTFRAME);
	display.current ^= 1;
}

/* ---------- the system */

/* (HALO_SETUP_PAD) the test's presses held now: each held 150 ms from its
time, and seen at least once (a screen busy past its 150 ms, writing a
shot, sees it late rather than never) */
static unsigned int test_presses(void)
{
	static unsigned long long start;
	static unsigned char seen[64];
	int step = 0;
	const char *script = getenv("HALO_SETUP_PAD");
	unsigned long long now = sceKernelGetProcessTimeWide() / 1000;
	unsigned int held = 0;

	if (!script || !*script)
		return 0;
	if (!start)
		start = now;
	while (*script)
	{
		char name;
		unsigned long long at;
		int used = 0;

		while (*script == ' ')
			script++;
		if (!*script || sscanf(script, "%c@%llu%n", &name, &at, &used) != 2 || !used)
			break;
		script += used;
		step++;
		if (now - start < at || (now - start >= at + 150 && (step > 64 || seen[step - 1])))
			continue;
		if (step <= 64)
			seen[step - 1] = 1;
		held |= name == 'x' ? SETUP_BUTTON_CROSS : name == 'o' ? SETUP_BUTTON_CIRCLE :
			name == 't' ? SETUP_BUTTON_TRIANGLE : name == 's' ? SETUP_BUTTON_SQUARE : name == 'u' ? SETUP_BUTTON_UP :
			name == 'd' ? SETUP_BUTTON_DOWN : name == 'l' ? SETUP_BUTTON_LEFT : name == 'r' ? SETUP_BUTTON_RIGHT :
			name == 'S' ? SETUP_BUTTON_START : 0;
	}
	return held;
}

/* (HALO_PAD_FILE, as the game's own pad reads it - host/vita_input.c: the
file looked for every half second, its steps "name:hold_ms:pause_ms" pressed
one after another, the file deleted) the same steps on these screens, which
come before the game reads its pad: x c z v (cross circle square triangle),
up down left right and start */
static unsigned int file_presses(void)
{
	enum { MAXIMUM_STEPS = 32 };
	static struct { unsigned int buttons, hold_ms, pause_ms; } steps[MAXIMUM_STEPS];
	static int count, at;
	static unsigned long long step_start, last_poll;
	const char *path = getenv("HALO_PAD_FILE");
	unsigned long long now = sceKernelGetProcessTimeWide() / 1000;

	if (!path || !*path)
		return 0;
	while (at < count && now - step_start >= steps[at].hold_ms + steps[at].pause_ms)
	{
		step_start += steps[at].hold_ms + steps[at].pause_ms;
		at++;
	}
	if (at < count)
		return now - step_start < steps[at].hold_ms ? steps[at].buttons : 0;
	if (now - last_poll >= 500)
	{
		static const struct { const char *name; unsigned int button; } names[] =
		{
			{ "x", SETUP_BUTTON_CROSS }, { "c", SETUP_BUTTON_CIRCLE }, { "z", SETUP_BUTTON_SQUARE },
			{ "v", SETUP_BUTTON_TRIANGLE }, { "up", SETUP_BUTTON_UP }, { "down", SETUP_BUTTON_DOWN },
			{ "left", SETUP_BUTTON_LEFT }, { "right", SETUP_BUTTON_RIGHT }, { "start", SETUP_BUTTON_START },
		};
		char text[512], *token, *token_end;
		FILE *file;
		size_t size;

		last_poll = now;
		file = fopen(path, "r");
		if (!file)
			return 0;
		size = fread(text, 1, sizeof(text) - 1, file);
		fclose(file);
		sceIoRemove(path);
		text[size] = 0;
		count = at = 0;
		for (token = strtok_r(text, " \t\r\n", &token_end); token && count < MAXIMUM_STEPS;
			token = strtok_r(NULL, " \t\r\n", &token_end))
		{
			char *hold = strchr(token, ':');
			char *pause = hold ? strchr(hold + 1, ':') : NULL;
			unsigned int name;

			steps[count].buttons = 0;
			steps[count].hold_ms = hold ? (unsigned int)atoi(hold + 1) : 150;
			steps[count].pause_ms = pause ? (unsigned int)atoi(pause + 1) : 1500;
			if (hold)
				*hold = 0;
			for (name = 0; name < sizeof(names) / sizeof(*names); name++)
			{
				if (!strcmp(token, names[name].name))
					steps[count].buttons = names[name].button;
			}
			count++;
		}
		step_start = now;
		log_text("setup: pad steps taken from the pad file");
	}
	return 0;
}

static unsigned int buttons(void)
{
	static int sampling;
	SceCtrlData pad;
	unsigned int held = test_presses() | file_presses();

	if (!sampling)
	{
		sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
		sampling = 1;
	}
	memset(&pad, 0, sizeof(pad));
	if (sceCtrlPeekBufferPositive(0, &pad, 1) < 0)
		return held;
	if ((pad.buttons & SCE_CTRL_UP) || pad.ly < 40)
		held |= SETUP_BUTTON_UP;
	if ((pad.buttons & SCE_CTRL_DOWN) || pad.ly > 215)
		held |= SETUP_BUTTON_DOWN;
	if (pad.buttons & SCE_CTRL_LEFT)
		held |= SETUP_BUTTON_LEFT;
	if (pad.buttons & SCE_CTRL_RIGHT)
		held |= SETUP_BUTTON_RIGHT;
	if (pad.buttons & SCE_CTRL_CROSS)
		held |= SETUP_BUTTON_CROSS;
	if (pad.buttons & SCE_CTRL_CIRCLE)
		held |= SETUP_BUTTON_CIRCLE;
	if (pad.buttons & SCE_CTRL_TRIANGLE)
		held |= SETUP_BUTTON_TRIANGLE;
	if (pad.buttons & SCE_CTRL_SQUARE)
		held |= SETUP_BUTTON_SQUARE;
	if (pad.buttons & SCE_CTRL_START)
		held |= SETUP_BUTTON_START;
	return held;
}

static unsigned long long now_ms(void)
{
	return sceKernelGetProcessTimeWide() / 1000;
}

static void sleep_ms(unsigned int milliseconds)
{
	sceKernelDelayThread(milliseconds * 1000);
}

/* the free bytes of the device (ux0:) the path is on: the I/O manager's
count, else the app manager's (the devctl is refused on some firmware) */
static long long free_space(const char *path)
{
	struct { unsigned long long maximum, free; unsigned int cluster; unsigned int unknown; } space;
	const char *override = getenv("HALO_SETUP_FREE_MB");
	const char *colon = strchr(path, ':');
	char device[8];
	uint64_t maximum = 0, free_bytes = 0;

	if (override && *override)
		return (long long)strtoull(override, NULL, 10) << 20;
	snprintf(device, sizeof(device), "%.*s", colon && colon - path < 6 ? (int)(colon - path + 1) : 4,
		colon ? path : "ux0:");
	memset(&space, 0, sizeof(space));
	if (sceIoDevctl(device, 0x3001, NULL, 0, &space, sizeof(space)) >= 0 && space.maximum)
		return (long long)space.free;
	if (sceAppMgrGetDevInfo(device, &maximum, &free_bytes) >= 0 && maximum)
		return (long long)free_bytes;
	return -1;
}

static void keep_awake(void)
{
	sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
}

/* a copy running: the PS button locked (the system would suspend the app
mid-copy) and auto-suspend held off */
static void busy(int on)
{
	static int shell_ready, locked;

	if (!shell_ready)
		shell_ready = sceShellUtilInitEvents(0) >= 0 ? 1 : -1;
	/* (the host's hold too, for a copy that outlasts the screens: it counts
	once the game's threads run, vita_main.c) */
	vita_host_awake_hold(on);
	if (on)
		keep_awake();
	if (shell_ready < 0)
		return;
	if (on && !locked)
		locked = sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN) >= 0;
	else if (!on && locked)
	{
		sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
		locked = 0;
	}
	log_text(on ? (locked ? "setup: PS button locked, auto-suspend held off" : "setup: auto-suspend held off")
		: "setup: PS button unlocked");
}

/* this Vita's address on the network it is connected to, as the network
control service gives it (host/vita_net.c) */
static int wifi_address(char *text, int size)
{
	const char *test = getenv("HALO_SETUP_WIFI");
	unsigned int address;

	if (test && *test)
	{
		snprintf(text, (size_t)size, "%s", test);
		return strcmp(test, "off") != 0;
	}
	address = (unsigned int)posix_local_ipv4_address();
	/* (none, this machine itself, or ad hoc play's stand-in: not an address
	a PC can send to) */
	if (!address || (address & 0xFF) == 127 || (address & 0xFFFF) == (169u | 254u << 8))
		return 0;
	snprintf(text, (size_t)size, "%u.%u.%u.%u", address & 0xFF, address >> 8 & 0xFF, address >> 16 & 0xFF,
		address >> 24);
	return 1;
}

static const struct setup_system *vita_system(void)
{
	static struct setup_system system;
	static int made;

	if (!made)
	{
		int enter = SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;

		sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &enter);
		system.present = present;
		system.buttons = buttons;
		system.now_ms = now_ms;
		system.sleep_ms = sleep_ms;
		system.free_space = free_space;
		system.busy = busy;
		system.keep_awake = keep_awake;
		system.log = log_text;
		system.wifi_address = wifi_address;
		system.circle_confirms = enter == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE;
		system.version = HALO_VITA_VERSION;
		made = 1;
	}
	return &system;
}

/* the screens done: their memory and the display given back */
static void screens_done(void)
{
	display_close();
	setup_release();
}

/* ---------- the first start */

/* the game folder's card when it is not ux0: ("uma0:"), for a screen that
says where a copy goes; NULL on ux0:, the memory card */
static const char *game_card(void)
{
	return strcmp(vita_folder_device(), "ux0:") ? vita_folder_device() : NULL;
}

/* where the maps and the disc images are looked for (setup_find_maps): on
ux0: as ever, and the same folders on uma0: and imc0: when those cards are
mounted (an SD2Vita kept as uma0:, a PS TV's or a Vita 2000's imc0:). A dev
build reads the release's maps too, and Halo CE Vita's (1.1.x) and Project
Ark's (1.2.0) where they are */
static struct
{
	char text[32][VITA_FOLDER_SIZE];
	const char *maps[2 * 12];
	const char *images[12];
	int text_count, maps_count, image_count;
} looked;

static const char *looked_text(const char *device, const char *rest)
{
	char *text = looked.text[looked.text_count < 31 ? looked.text_count++ : 31];

	snprintf(text, VITA_FOLDER_SIZE, "%s%s", device, rest);
	return text;
}

static void looked_maps(const char *folder, const char *name)
{
	if (looked.maps_count < 12 && strcmp(folder, vita_folder()))
	{
		looked.maps[looked.maps_count * 2] = looked_text(folder, "/maps");
		looked.maps[looked.maps_count * 2 + 1] = name;
		looked.maps_count++;
	}
}

static void looked_image(const char *folder)
{
	int index;

	for (index = 0; index < looked.image_count; index++)
	{
		if (!strcmp(looked.images[index], folder))
			return;
	}
	if (looked.image_count < 12)
		looked.images[looked.image_count++] = folder;
}

static void looked_make(void)
{
	const int release = !strcmp(VITA_DATA_DIRECTORY, RELEASE_DATA_DIRECTORY);
	char line[200];
	int choice;

	memset(&looked, 0, sizeof(looked));
	looked_image(vita_folder());
	looked_image(VITA_DATA_DIRECTORY);
	if (!release)
		looked_image(RELEASE_DATA_DIRECTORY);
	for (choice = VITA_FOLDER_UX0; choice < VITA_FOLDER_CHOICES; choice++)
	{
		const char *device = vita_folder_device_of_choice(choice);

		if (!vita_folder_card_present(choice, vita_folder_path_exists, NULL))
			continue;
		if (choice != VITA_FOLDER_UX0)
		{
			snprintf(line, sizeof(line), "setup: %s is mounted: its maps folders and disc images are looked for too", device);
			log_text(line);
		}
		/* (Warthog's own on another card than the game folder's, and a dev
		build's on any) */
		if (!release)
			looked_maps(looked_text(device, strchr(RELEASE_DATA_DIRECTORY, ':') + 1), "Warthog's maps");
		looked_maps(vita_folder_of_choice(choice), "Warthog's maps");
		looked_maps(looked_text(device, "data/haloce-vita"), "Halo CE Vita's maps");
		looked_maps(looked_text(device, "data/project-ark"), "Project Ark's maps");
		looked_image(looked_text(device, "data"));
		looked_image(device);
	}
}

/* GAME FOLDER (setup/setup_folder.c) shown, the player's choice kept
(host/vita_folder.c) and the game folder chosen again by it
(vita_host_game_folder_choose): only before the maps are looked for, when
nothing has read the folder yet. 1: the choice changed */
static int game_folder_screen(void)
{
	struct setup_folder folder;
	char line[200];
	int row, chosen;

	memset(&folder, 0, sizeof(folder));
	folder.choice = vita_folder_choice_read();
	for (row = SETUP_FOLDER_UX0; row < SETUP_FOLDER_ROWS; row++)
	{
		/* (the rows are the folder's choices: VITA_FOLDER_UX0 ...) */
		folder.cards[row].device = vita_folder_device_of_choice(row);
		folder.cards[row].folder = vita_folder_of_choice(row);
		folder.cards[row].present = vita_folder_card_present(row, vita_folder_path_exists, NULL);
		folder.cards[row].has_files = folder.cards[row].present &&
			vita_folder_has_game_files(row, vita_folder_path_exists, NULL);
	}
	chosen = setup_game_folder(vita_system(), &folder);
	if (chosen < 0)
		return 0;
	if (!vita_folder_choice_write(chosen))
	{
		snprintf(line, sizeof(line), "setup: the game folder's choice could not be written (%s)", VITA_FOLDER_CHOICE_FILE);
		log_text(line);
		setup_notice_titled(vita_system(), WORDS_FOLDER_TITLE, WORDS_FOLDER_NOT_KEPT, WORDS_FOLDER_NOT_KEPT_DO, 0);
		return 0;
	}
	snprintf(line, sizeof(line), "setup: the game folder's choice kept: %s (%s)", vita_folder_choice_word(chosen),
		VITA_FOLDER_CHOICE_FILE);
	log_text(line);
	vita_host_game_folder_choose();
	return 1;
}

/* whether this Vita has another card than ux0: mounted */
static int other_card_present(void)
{
	return vita_folder_card_present(VITA_FOLDER_UMA0, vita_folder_path_exists, NULL) ||
		vita_folder_card_present(VITA_FOLDER_IMC0, vita_folder_path_exists, NULL);
}

static int file_has_line(const char *path, const char *word);
static int quiet_run(void);

/* the game folder's screens at a start, before the maps are looked for in
the folder chosen: the settings' GAME FOLDER row's screen
(console_port_screen: setup_show.txt's "folder"); else, when the card the
player chose is not mounted at this start, a notice that says so and where
Warthog looks this time (not in an unattended run) */
void vita_setup_folder_asked(void)
{
	const char *test = getenv("HALO_GAME_FOLDER");
	const int choice = test && *test ? vita_folder_choice_parse(test) : vita_folder_choice_read();

	if (file_has_line(SETUP_SHOW_FILE, "folder"))
	{
		sceIoRemove(SETUP_SHOW_FILE);
		log_text("setup: the settings asked for the game folder's screen");
		game_folder_screen();
		screens_done();
	}
	else if (choice > VITA_FOLDER_AUTO && !vita_folder_card_present(choice, vita_folder_path_exists, NULL) && !quiet_run())
	{
		char first[300];

		snprintf(first, sizeof(first), WORDS_FOLDER_CARD_GONE, vita_folder_device_of_choice(choice), vita_folder());
		setup_notice_titled(vita_system(), WORDS_FOLDER_TITLE, first, WORDS_FOLDER_CARD_GONE_DO, 20000);
		screens_done();
	}
}

int vita_setup_maps(void)
{
	const char *only_own = getenv("HALO_SETUP_ONLY_OWN");
	struct setup_places places;
	char root[512] = "";
	int result;

	do
	{
		looked_make();
		memset(&places, 0, sizeof(places));
		places.data_folder = vita_folder();
		places.card = game_card();
		places.folder_offered = other_card_present();
		places.maps_folders = looked.maps;
		places.maps_folder_count = only_own && *only_own == '1' ? 0 : looked.maps_count;
		places.image_folders = looked.images;
		places.image_folder_count = looked.image_count;
		places.choice_file = VITA_DATA_DIRECTORY "/maps_source.txt";
		result = setup_find_maps(vita_system(), &places, root, sizeof(root));
		/* (GAME FOLDER asked for from the maps screens: shown, and the maps
		looked for again, in the folder chosen) */
		if (result == SETUP_MAPS_FOLDER)
			game_folder_screen();
	}
	while (result == SETUP_MAPS_FOLDER);
	screens_done();
	if (result == SETUP_MAPS_ELSEWHERE)
	{
		char line[600];

		setenv("HALO_MAPS_ROOT", root, 1);
		snprintf(line, sizeof(line), "setup: the maps are read from %s", root);
		log_text(line);
	}
	else if (result == SETUP_MAPS_QUIT)
	{
		vita_host_log("vita: no maps, the player quit from the setup");
		sceKernelExitProcess(0);
	}
	return result;
}

/* ---------- the first start's screens after the maps */

#define FIRST_START_FILE VITA_DATA_DIRECTORY "/first_start.txt"
/* the first start's screens wait this long for a player who isn't there */
#define FIRST_START_MILLISECONDS 60000

#ifdef HALO_HALO2
/* this build's versions of the compiled levels' makers (game/vita_halo2.c) */
void vita_made_level_versions(unsigned long *versions);
#endif

/* whether a small text file has the word as one of its lines */
static int file_has_line(const char *path, const char *word)
{
	char line[64];
	FILE *file = fopen(path, "r");
	int found = 0;

	if (!file)
		return 0;
	while (!found && fgets(line, sizeof(line), file))
	{
		line[strcspn(line, "\r\n")] = 0;
		found = !strcmp(line, word);
	}
	fclose(file);
	return found;
}

static void first_start_done(const char *word)
{
	FILE *file;

	if (file_has_line(FIRST_START_FILE, word))
		return;
	file = fopen(FIRST_START_FILE, "a");
	if (!file)
		return;
	fprintf(file, "%s\n", word);
	fclose(file);
}

static void games_places(struct setup_games_places *places, unsigned long *versions);

static void your_games(unsigned long long milliseconds)
{
	struct setup_games_places places;
	unsigned long versions[SETUP_GAMES_VERSIONS];

	games_places(&places, versions);
	setup_your_games(vita_system(), &places, milliseconds);
}

static const struct save_import_system *saves_system(void)
{
	static struct save_import_system system;
	static char today[16];
	SceDateTime date;

	memset(&date, 0, sizeof(date));
	if (sceRtcGetCurrentClockLocalTime(&date) >= 0 && date.year)
		snprintf(today, sizeof(today), "%04d%02d%02d", date.year, date.month, date.day);
	system.log = log_text;
	system.free_space = free_space;
	system.today = today[0] ? today : "0";
	return &system;
}

/* the older apps' profiles offered (setup_old_saves): Project Ark's, Halo CE
Vita's (on the card, or where its 1.1.3 could be told to keep its folder)
and, for the release, a Warthog Dev's. Their folders are only read */
static int old_saves(int asked, unsigned long long milliseconds)
{
	static const struct save_import_source sources[] =
	{
		{ "ux0:data/project-ark", WORDS_APP_ARK },
		{ "ux0:data/haloce-vita", WORDS_APP_HALOCE },
		{ "uma0:data/haloce-vita", WORDS_APP_HALOCE },
		{ "imc0:data/haloce-vita", WORDS_APP_HALOCE },
		{ "ux0:data/warthog-vita-dev", WORDS_APP_DEV },
	};
	const int release = !strcmp(VITA_DATA_DIRECTORY, RELEASE_DATA_DIRECTORY);
	static struct save_import import;

	memset(&import, 0, sizeof(import));
	import.data_folder = VITA_DATA_DIRECTORY;
	import.source_count = (int)(sizeof(sources) / sizeof(*sources)) - !release;
	memcpy(import.sources, sources, (size_t)import.source_count * sizeof(*sources));
	return setup_old_saves(vita_system(), &import, saves_system(), asked, milliseconds);
}

/* YOUR GAMES and the old saves, once each (first_start.txt), or the one a
settings row asked for (setup_show.txt); 1: CHOOSE A GAME was asked for
instead (game_choose) */
static int first_start(void)
{
	const char *only_own = getenv("HALO_SETUP_ONLY_OWN");
	const char *forced = getenv("HALO_SETUP_FIRST");
	const int force = forced && *forced == '1';
	const int asked_games = file_has_line(SETUP_SHOW_FILE, "games");
	const int asked_saves = file_has_line(SETUP_SHOW_FILE, "saves");
	const int asked_pick = file_has_line(SETUP_SHOW_FILE, "pick");
	const int quiet = !force && only_own && *only_own == '1';

	/* (a copy of old saves that was cut short: finished or cleared, before
	anything reads the saves) */
	save_import_recover(VITA_DATA_DIRECTORY, saves_system());
	if (asked_games || asked_saves || asked_pick)
		sceIoRemove(SETUP_SHOW_FILE);
	if (asked_pick)
		return 1;
	if (asked_games || force || (!quiet && !asked_saves && !file_has_line(FIRST_START_FILE, "games")))
	{
		your_games(asked_games ? 0 : FIRST_START_MILLISECONDS);
		first_start_done("games");
	}
	if (asked_saves || force || (!quiet && !asked_games && !file_has_line(FIRST_START_FILE, "saves")))
	{
		if (old_saves(asked_saves, asked_saves ? 0 : FIRST_START_MILLISECONDS))
			first_start_done("saves");
	}
	return 0;
}

/* the program started again into a screen (games, saves, pick, folder): the
word left in setup_show.txt for the start that shows it. 0: it could not be */
static int start_again_for(const char *word)
{
	char line[200], program[256];
	FILE *file = fopen(SETUP_SHOW_FILE, "w");
	int result;

	if (!file)
		return 0;
	fprintf(file, "%s\n", word);
	fclose(file);
	vita_host_log_flush();
	/* (this version's own program: an update's slot's when this one runs
	from a slot. Not the installed one, which would count the start as one
	more of a version on trial: three screens asked for before the game has
	drawn for a while would put a good version back) */
	vita_update_app_file("eboot.bin", program, sizeof(program));
	result = sceAppMgrLoadExec(program, NULL, NULL);
	if (result >= 0)
		sceKernelDelayThread(10 * 1000 * 1000);
	snprintf(line, sizeof(line), "setup: the program could not be started again (0x%08x)", result);
	vita_host_log(line);
	sceIoRemove(SETUP_SHOW_FILE);
	return 0;
}

/* (HALO_CONSOLE_PORT_SCREENS: the game's menu_functions.c, at the main menu
with no network game, the settings' changes saved) a settings row's
screen: the program started again, into it */
int console_port_screen(const char *row)
{
	const char *word = strstr(row, "port_screen_games") ? "games" : strstr(row, "port_screen_saves") ? "saves" :
		strstr(row, "port_screen_pick") ? "pick" : strstr(row, "port_screen_folder") ? "folder" : NULL;
	char line[200];

	snprintf(line, sizeof(line), "setup: the settings' row %s: %s", row, word ? "starting again for its screen" :
		"no screen of that name");
	vita_host_log(line);
	return word ? start_again_for(word) : 0;
}

/* ---------- the game chosen

One app holds a program for each memory layout: eboot.bin plays Halo:
Combat Evolved, halo2.bin Halo 2 and halo3.bin Halo 3 (port/vita/build.py:
the game's memory window is sized when a program is built, and each game
has its own size). CHOOSE A GAME (setup/setup_pick.c) is shown by whichever
program is started without a game named, when more than one can be started
or when a game's menus asked for it (setup_show.txt's "pick": the settings'
SWITCH GAME row, Other Games in Halo 2 and Halo 3, the Guide's SWITCH GAME:
each starts this version's eboot.bin again). A game this program plays is started here
(HALO_PACK_MENUS names Halo 2 or Halo 3 and the set of the player's files);
another's program is started in this one's place, with the game named in
game_pick.txt, which that program takes at its start and removes.

A test version built as one program alone (a dev build's eboot.bin with
Halo 2's or Halo 3's layout) plays Halo: Combat Evolved and its own game,
and says so of the other. An unattended run (HALO_SETUP_ONLY_OWN=1) and a
run whose env.txt names the game (HALO_PACK_MENUS) see no screen and are
asked nothing, as before. */

#define GAME_PICK_FILE VITA_DATA_DIRECTORY "/game_pick.txt"
#define LAST_GAME_FILE VITA_DATA_DIRECTORY "/last_game.txt"

/* the games this program plays, a bit each (1 Halo: Combat Evolved, 2 Halo
2, 4 Halo 3): build.py's, by the memory window it was built with */
#ifndef VITA_PROGRAM_GAMES
#ifdef HALO_HALO2
#define VITA_PROGRAM_GAMES 7
#else
#define VITA_PROGRAM_GAMES 1
#endif
#endif

static const char *const game_words[SETUP_PICK_GAMES] = { "halo", "halo2", "halo3" };
static const char *const game_programs[SETUP_PICK_GAMES] = { "eboot.bin", "halo2.bin", "halo3.bin" };

/* an unattended run (HALO_SETUP_ONLY_OWN=1 without HALO_SETUP_FIRST=1): read
once, as the games' lists ask every frame */
static int quiet_run(void)
{
	static int quiet = -1;

	if (quiet < 0)
	{
		const char *only_own = getenv("HALO_SETUP_ONLY_OWN");
		const char *forced = getenv("HALO_SETUP_FIRST");

		quiet = only_own && *only_own == '1' && !(forced && *forced == '1');
	}
	return quiet;
}

static int game_program(int game, char *path, int size);

/* where the card's games are looked for, and the versions of the compiled
levels' makers they are judged by: this program's, or - a program without
the Halo 2 and Halo 3 modes that has their programs beside it - the ones it
was built beside (build.py reads them from the game's headers) */
static void games_places(struct setup_games_places *places, unsigned long *versions)
{
	static char own_maps[VITA_FOLDER_SIZE + 8];

	memset(places, 0, sizeof(*places));
	/* (the game folder: the maps and the levels compiled on a PC are there) */
	places->data_folder = vita_folder();
	vita_folder_path(own_maps, sizeof(own_maps), "maps");
	places->halo_maps = getenv("HALO_MAPS_ROOT") && *getenv("HALO_MAPS_ROOT") ? getenv("HALO_MAPS_ROOT") : own_maps;
#ifdef HALO_HALO2
	vita_made_level_versions(versions);
	places->versions = versions;
#elif defined(VITA_MADE_LEVEL_VERSIONS)
	{
		static const unsigned long built[SETUP_GAMES_VERSIONS] = { VITA_MADE_LEVEL_VERSIONS };
		char path[256];

		if (game_program(SETUP_PICK_HALO2, path, sizeof(path)) || game_program(SETUP_PICK_HALO3, path, sizeof(path)))
		{
			memcpy(versions, built, sizeof(built));
			places->versions = versions;
		}
	}
#else
	(void)versions;
#endif
}

/* a small text file's first line as one of the games' words; -1: none */
static int game_file_read(const char *path)
{
	char line[32] = "";
	FILE *file = fopen(path, "r");
	int game;

	if (!file)
		return -1;
	if (!fgets(line, sizeof(line), file))
		line[0] = 0;
	fclose(file);
	line[strcspn(line, "\r\n")] = 0;
	for (game = 0; game < SETUP_PICK_GAMES; game++)
	{
		if (!strcmp(line, game_words[game]))
			return game;
	}
	return -1;
}

static int game_file_write(const char *path, int game)
{
	FILE *file = fopen(path, "w");

	if (!file)
		return 0;
	fprintf(file, "%s\n", game_words[game]);
	fclose(file);
	return 1;
}

/* another game's program, where this app has it: beside the program that
runs (an update's slot holds its own; one that left it out has none, as the
installed one is an older version's) */
static int game_program(int game, char *path, int size)
{
	char own[256];
	SceIoStat status;
	const int from_slot = vita_update_app_file(game_programs[SETUP_PICK_HALO], own, sizeof(own));

	if (vita_update_app_file(game_programs[game], path, size) != from_slot)
		return 0;
	return sceIoGetstat(path, &status) >= 0;
}

/* Halo 2 or Halo 3 named for the game's start, with the set of the player's
files its first ready level was made from (halo3_xbox360, halo2_xbox;
halo3: the older single folder) */
static void game_name_for_start(int game, const struct setup_games *games)
{
	const int title = game == SETUP_PICK_HALO2 ? SETUP_GAMES_HALO2 : SETUP_GAMES_HALO3;
	char value[40], line[120];
	int index;

	snprintf(value, sizeof(value), "%s", game_words[game]);
	for (index = 0; index < games->count; index++)
	{
		if (games->levels[index].title == title && games->levels[index].state == SETUP_LEVEL_READY)
		{
			if (games->levels[index].set[0])
				snprintf(value, sizeof(value), "%s_%s", game_words[game], games->levels[index].set);
			break;
		}
	}
	setenv("HALO_PACK_MENUS", value, 1);
	snprintf(line, sizeof(line), "setup: the game: %s (HALO_PACK_MENUS=%s)", game_words[game], value);
	vita_host_log(line);
}

/* the game for this start: the one handed to this program, the only one
that can be started, or the player's choice. asked: a game's menus started
the program again for the screen */
static void game_choose(int asked)
{
	static struct setup_games games;
	struct setup_games_places places;
	struct setup_pick pick;
	unsigned long versions[SETUP_GAMES_VERSIONS];
	const char *named = getenv("HALO_PACK_MENUS");
	const int handed = game_file_read(GAME_PICK_FILE);
	char line[300], path[256];
	int game, count = 0, chosen = SETUP_PICK_HALO;

	if (handed >= 0)
		sceIoRemove(GAME_PICK_FILE);
	if ((named && *named) || (quiet_run() && !asked && handed < 0))
		return;
	games_places(&places, versions);
	memset(&pick, 0, sizeof(pick));
	pick.places = &places;
	pick.first = game_file_read(LAST_GAME_FILE);
	for (game = 0; game < SETUP_PICK_GAMES; game++)
		pick.in_app[game] = (VITA_PROGRAM_GAMES >> game & 1) || game_program(game, path, sizeof(path));
	setup_games_scan(&places, &games);
	for (game = 0; game < SETUP_PICK_GAMES; game++)
	{
		if (setup_pick_startable(&pick, &games, game))
			count++, chosen = count == 1 ? game : chosen;
	}
	if (handed >= 0 && (VITA_PROGRAM_GAMES >> handed & 1))
	{
		/* (named by the program that showed the screen) */
		chosen = handed;
		snprintf(line, sizeof(line), "setup: the game handed to this program: %s", game_words[chosen]);
		vita_host_log(line);
	}
	else
	{
		for (;;)
		{
			int result;

			if (asked || count > 1)
				chosen = setup_pick_game(vita_system(), &pick);
			else
			{
				snprintf(line, sizeof(line), "setup: one game can be started (%s): no choice to show", game_words[chosen]);
				vita_host_log(line);
			}
			game_file_write(LAST_GAME_FILE, chosen);
			if (VITA_PROGRAM_GAMES >> chosen & 1)
				break;
			/* (another program's: started in this one's place) */
			if (!game_program(chosen, path, sizeof(path)) || !game_file_write(GAME_PICK_FILE, chosen))
				result = -1;
			else
			{
				snprintf(line, sizeof(line), "setup: %s chosen: handing over to %s", game_words[chosen], path);
				vita_host_log(line);
				screens_done();
				vita_host_log_flush();
				result = sceAppMgrLoadExec(path, NULL, NULL);
				if (result >= 0)
					sceKernelDelayThread(10 * 1000 * 1000);
			}
			sceIoRemove(GAME_PICK_FILE);
			snprintf(line, sizeof(line), "setup: %s's program could not be started (0x%08x)", game_words[chosen], result);
			vita_host_log(line);
			snprintf(line, sizeof(line), WORDS_PICK_FAILED, chosen == SETUP_PICK_HALO2 ? WORDS_GAME_HALO2 : chosen ==
				SETUP_PICK_HALO3 ? WORDS_GAME_HALO3 : WORDS_GAME_HALO);
			setup_notice_titled(vita_system(), WORDS_PICK_TITLE, line, WORDS_PICK_FAILED_DO, 0);
			asked = 1;
		}
		setup_games_scan(&places, &games);
	}
	if (chosen != SETUP_PICK_HALO)
		game_name_for_start(chosen, &games);
}

/* ---------- what the game's menus ask (HALO_CONSOLE_GAME_PICKER, the game's
halo_console_features.h): the picker, and the port's word on each level */

int launcher_restart_to_setup(void)
{
	vita_host_log("setup: the game's menus ask for the list of games: starting again for it");
	return start_again_for("pick");
}

int console_game_picker_offered(void)
{
	return !quiet_run();
}

const char *console_campaign_missing_words(void)
{
	return WORDS_CAMPAIGN_MISSING;
}

#ifdef HALO_HALO2
/* the card's levels, looked at once a run (the game asks every frame a list
is drawn) */
static const struct setup_games *levels_scanned(void)
{
	static struct setup_games games;
	static int scanned;

	if (!scanned)
	{
		struct setup_games_places places;
		unsigned long versions[SETUP_GAMES_VERSIONS];

		games_places(&places, versions);
		setup_games_scan(&places, &games);
		scanned = 1;
	}
	return &games;
}

/* (a level is asked for by its file's name, or by a path that ends in it) */
static const char *level_file_name(const char *level)
{
	const char *slash = strrchr(level, '\\');
	const char *other = strrchr(level, '/');

	if (other && (!slash || other > slash))
		slash = other;
	return slash ? slash + 1 : level;
}

int console_level_refused(int title, const char *level, char *why, unsigned long why_size)
{
	const struct setup_games *games;
	const char *name, *words = WORDS_LEVEL_WHY_NOT_MADE;
	const int wanted = title == 2 ? SETUP_GAMES_HALO2 : SETUP_GAMES_HALO3;
	int index;

	if (why && why_size)
		why[0] = 0;
	/* (an unattended run starts what its script names, made on the Vita or not) */
	if ((title != 2 && title != 3) || !level || quiet_run())
		return 0;
	games = levels_scanned();
	name = level_file_name(level);
	for (index = 0; index < games->count; index++)
	{
		const struct setup_games_level *made = &games->levels[index];

		if (made->title != wanted || strcasecmp(made->folder, name))
			continue;
		if (made->state == SETUP_LEVEL_READY)
			return 0;
		words = made->state == SETUP_LEVEL_SEND_AGAIN ? WORDS_LEVEL_WHY_SEND_AGAIN : WORDS_LEVEL_WHY_NO_MAP;
		break;
	}
	if (why && why_size)
		snprintf(why, why_size, "%s", words);
	return 1;
}

int console_level_without_map(int title, int index, char *level, unsigned long level_size, char *name,
	unsigned long name_size)
{
	const struct setup_games *games = levels_scanned();
	const int wanted = title == 2 ? SETUP_GAMES_HALO2 : SETUP_GAMES_HALO3;
	int at;

	if (quiet_run())
		return 0;
	for (at = 0; at < games->count; at++)
	{
		const struct setup_games_level *made = &games->levels[at];

		if (made->title != wanted || made->state != SETUP_LEVEL_NO_MAP || index--)
			continue;
		snprintf(level, level_size, "%s", made->folder);
		snprintf(name, name_size, "%s", made->name);
		return 1;
	}
	return 0;
}
#endif

/* ---------- the hooks */

void console_setup_start(void)
{
	vita_host_log("setup: start");
}

/* the updater before the game (HALO_CONSOLE_SETUP_SCREENS's
updater_console_check): host/vita_update.c asks about an update an earlier
check found, and downloads it, on the screens the hooks below show.
HALO_SETUP_UPDATE_TEST=1 shows them once instead, with nothing fetched */
void vita_updater_console_check(void)
{
	const char *test = getenv("HALO_SETUP_UPDATE_TEST");
	void *screen;
	int step;

	if (!test || *test != '1')
	{
		char program[256];

		if (vita_update_before_game(program, sizeof(program)))
			vita_update_chain(program);
		return;
	}
	vita_host_log("update: the update screens shown as a test (nothing fetched)");
	if (console_setup_update_question("0.9.3 (build 2)", HALO_VITA_VERSION) == 1)
	{
		screen = console_setup_screen_open();
		for (step = 0; step <= 40; step++)
		{
			char line[64];

			snprintf(line, sizeof(line), "%d of 40 MB (a test: nothing is downloaded)", step);
			console_setup_screen_progress(screen, (float)step / 40.0f, "Downloading the update...", line);
			sceKernelDelayThread(50 * 1000);
		}
		console_setup_screen_close(screen);
		console_setup_notice("The update was not installed. Warthog is as it was before:",
			"Nothing was downloaded (a test of the screens).");
	}
}

void console_setup_after_data(const char *data_root)
{
	char line[600];

	snprintf(line, sizeof(line), "setup: the maps are there (%s)", data_root);
	vita_host_log(line);
	/* (a program started for the game another one's screen chose shows
	nothing of its own: the first start's screens and the updater's question
	were that program's) */
	if (game_file_read(GAME_PICK_FILE) >= 0)
		game_choose(0);
	else
	{
		const int asked_pick = first_start();

		vita_updater_console_check();
		game_choose(asked_pick);
	}
	screens_done();
}

int console_setup_update_question(const char *latest, const char *current)
{
	int answer = setup_update_question(vita_system(), latest, current);
	char line[160];

	snprintf(line, sizeof(line), "update: the player answered %d", answer);
	vita_host_log(line);
	return answer;
}

void *console_setup_screen_open(void)
{
	return setup_progress_open(vita_system());
}

void console_setup_screen_progress(void *screen, float fraction, const char *title, const char *line)
{
	setup_progress_show(screen, fraction, title, line);
}

void console_setup_screen_close(void *screen)
{
	setup_progress_close(screen);
}

void console_setup_notice(const char *first, const char *second)
{
	setup_notice(vita_system(), first, second);
}
