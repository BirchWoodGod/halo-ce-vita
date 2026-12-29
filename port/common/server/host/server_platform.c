/*
SERVER_PLATFORM.C

The dedicated server's platform layer (server/README.md), in place of
sdl_platform.c: the same functions, for a program that has no window, no
display, no sound device and no player at the machine. The server build
(tools/server_build.py) links this instead of SDL.

What the game asks of a window it gets as from a game whose window is not
there yet: no video (d3d8_gl.c draws nothing), no input (server_input.c),
no clipboard, no message boxes (a message is logged). Stopping is SIGTERM's
or SIGINT's (a service stopped, Ctrl+C): the next frame's event pump ends
the program, which withdraws its game from the lists on the way out, as the
game's dedicated mode does on SDL's quit event. On Windows the same are
Ctrl+C, Ctrl+Break, the console window closed, and a service's Stop
(server_windows.c, which also installs the server as a service).

Before the game starts (a constructor, so nothing has been loaded yet), the
program checks what it was given: --version and --help answer and exit,
writing nothing (print_only; cmd and token likewise); a
run with neither HALO_DEDICATED (a playlist) nor HALO_PROBE (an invite) is
told how to start a server, unless its control panel is on (it then
starts for the panel's first-run setup, which chooses the playlist: one
included with the server until then); a data folder without maps, or a playlist that
cannot be read, is a clear error (exit status 1) instead of a server that
never hosts.
*/

#include "platform.h"
#include "sdl_platform.h"
#include "port_config.h"
#include "posix.h"
#include "browser.h"
#include "p2p.h"
#include "halo_port_limits.h"
#include "delta.h"
#include "networks_game.h"
#include "../../../linux/host/server_control.h"
#include "../../../linux/host/server_link.h"
#include "../../../linux/game/game_assets.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif

/* (given for this file by the build, as for updater.c: tools/server_build.py) */
#ifndef HALO_VERSION
#define HALO_VERSION "dev"
#endif

/* SIGTERM or SIGINT arrived: the next pump stops the server */
static volatile sig_atomic_t stop_requested;

#ifdef _WIN32
/* server_windows.c's: plain types */
void server_windows_console_handlers(void (*stop)(void));
int server_windows_service_start(void (*stop)(void));
int server_windows_install_service(const char *name);
int server_windows_uninstall_service(const char *name);
#endif

/* ---------- start-up checks */

static void print_version(void)
{
	printf("%s, network version %d\n", build_identity(), delta_legacy_announce());
}

/* --version, cmd and token only print, or ask the running server: they read
the settings (the data folder, network.announce) but write none, and log to
standard error alone, so a run of one leaves no config.toml or debug.txt
behind */
static void print_only(void)
{
	config_read_only();
	platform_log_stderr_only();
}

static void print_usage(FILE *stream)
{
	fprintf(stream,
		"Usage: HALO_DEDICATED=playlists/<name>.txt chupathingyce-server [option]\n"
		"\n"
		"Hosts games around the clock from a playlist, listed on stats.chupathingy.org\n"
		"and in the in-game Server Browser. The data folder (HALO_DATA_ROOT, else the\n"
		"current folder or the program's) holds maps/ (ui.map and the multiplayer\n"
		"maps) and playlists/.\n"
		"\n"
		"Start a server:\n"
		"  cd /path/to/data\n"
		"  HALO_DEDICATED=playlists/free_for_all.txt HALO_DEDICATED_NAME=\"My Server\" chupathingyce-server\n"
		"\n"
		"Settings, by task (environment variables; every one in server/docs/settings.md):\n"
		"\n"
		" The games\n"
		"  HALO_DEDICATED                  the playlist, in the data folder (with the control\n"
		"                                  panel on and none set, its first-run setup picks one)\n"
		"                                  HALO_DEDICATED=playlists/team_slayer.txt\n"
		"  HALO_DEDICATED_IDLE_LIMIT       minutes without a score that end a game (5; 0 never)\n"
		"                                  HALO_DEDICATED_IDLE_LIMIT=10\n"
		"\n"
		" Players\n"
		"  HALO_DEDICATED_MINIMUM_PLAYERS  players a game waits for (1)\n"
		"                                  HALO_DEDICATED_MINIMUM_PLAYERS=2\n"
		"  HALO_DEDICATED_MAXIMUM_PLAYERS  players a game takes (16)\n"
		"                                  HALO_DEDICATED_MAXIMUM_PLAYERS=12\n"
		"\n"
		" The lists\n"
		"  HALO_DEDICATED_NAME             the server's name (15 characters at most)\n"
		"                                  HALO_DEDICATED_NAME=\"My Server\"\n"
		"  HALO_DEDICATED_PUBLIC           false: not in the in-game Server Browser\n"
		"                                  HALO_DEDICATED_PUBLIC=false\n"
		"\n"
		" Commands and the control panel\n"
		"  HALO_DEDICATED_COMMANDS         a file of commands in the data folder, run at start\n"
		"                                  HALO_DEDICATED_COMMANDS=startup.txt\n"
		"  HALO_DEDICATED_CONSOLE          commands typed on standard input (on in a terminal)\n"
		"                                  HALO_DEDICATED_CONSOLE=false\n"
		"  HALO_DEDICATED_CONTROL          the control panel's port or address (port 8080, this\n"
		"                                  machine only; off for none)\n"
		"                                  HALO_DEDICATED_CONTROL=9090\n"
		"\n"
		" Folders\n"
		"  HALO_DATA_ROOT                  the data folder (maps, playlists, bans, the log)\n"
		"                                  HALO_DATA_ROOT=/srv/halo\n"
		"  HALO_SAVE_ROOT                  where the server's saves go\n"
		"                                  HALO_SAVE_ROOT=/srv/halo/saves\n"
		"\n"
		"Once it runs, type help on its console (or chupathingyce-server cmd help) for its commands.\n"
		"\n"
		"From the same machine, once it runs (in the data folder, or with HALO_DATA_ROOT):\n"
		"  chupathingyce-server cmd <command>  runs a command on the running server\n"
		"                                      chupathingyce-server cmd sv_players\n"
		"  chupathingyce-server token          prints the control token (control_token.txt)\n"
		"  chupathingyce-server token reset    makes a new token; the old one stops working\n"
		"\n"
		"Options:\n"
		"  --version             prints the version\n"
		"  --help                prints this\n"
		"  --workshop-get <id>   downloads an MCC Workshop item once the server runs\n"
		"                        (link Steam first: sv_steam_link)\n"
		"  --donate <domain> --donor <name> --donate-invite <invite>\n"
		"                        donates this matchmaking server (HALO_DEDICATED_MATCHMAKING)\n"
		"                        to that network's pool, with the invite its staff gave you\n"
		"                        (HALO_DEDICATED_DONATE, _HANDLE and _INVITE; server/docs/settings.md)\n"
#ifdef _WIN32
		"  --install-service [name]    makes a Windows service of this server, with the\n"
		"                              HALO_* settings set now (ChupathingyServer unless named)\n"
		"                              chupathingyce-server --install-service\n"
		"  --uninstall-service [name]  stops the service and takes it out\n"
#endif
		"\n"
		"HALO_PROBE=<invite> reads the game an invite leads to, prints it and exits.\n"
		"\n"
		"More: server/README.md, https://github.com/ChupathingyCE/chupathingyce\n");
}

static BOOL readable(const char *path)
{
	FILE *file = fopen(path, "r");

	if (!file)
		return FALSE;
	fclose(file);
	return TRUE;
}

/* the playlist's path in the data folder (as dedicated.c reads it, d:\<name>) */
static void playlist_path(const char *playlist, char *path, unsigned long size)
{
	char xbox_path[512];
	char *cursor;

	snprintf(xbox_path, sizeof(xbox_path), "d:\\%s", playlist);
	for (cursor = xbox_path; *cursor; cursor++)
	{
		if (*cursor == '/')
			*cursor = '\\';
	}
	platform_translate_path(xbox_path, path, size);
}

/* the data folder's playlists, by name, on stream: what HALO_DEDICATED may
name (a line saying there are none if there are none) */
static int compare_names(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static void print_playlists(FILE *stream)
{
	static char names[64][128];
	char folder[1024];
	char name[256];
	void *directory;
	int count = 0;
	int index;

	playlist_path("playlists", folder, sizeof(folder));
	directory = posix_directory_open(folder);
	while (directory && count < 64 && posix_directory_next(directory, name, sizeof(name)))
	{
		size_t length = strlen(name);

		if (length < 5 || length >= sizeof(names[0]) || name[0] == '.' || strcmp(name + length - 4, ".txt"))
			continue;
		snprintf(names[count++], sizeof(names[0]), "%s", name);
	}
	if (directory)
		posix_directory_close(directory);
	if (!count)
	{
		fprintf(stream, "The data folder has no playlists folder with a playlist in it: copy the one that came\n"
			"with the server into it (server/docs/playlists.md).\n");
		return;
	}
	qsort(names, (size_t)count, sizeof(names[0]), compare_names);
	fprintf(stream, "The data folder's playlists:\n");
	for (index = 0; index < count; index++)
		fprintf(stream, "    playlists/%s\n", names[index]);
}

/* the data folder and the playlist, before anything loads from them */
static void server_check_data(void)
{
	const char *root = platform_data_root();
	char path[1024];

	platform_translate_path("d:\\maps\\ui.map", path, sizeof(path));
	if (!readable(path))
	{
		fprintf(stderr,
			"chupathingyce-server: no maps: %s is missing.\n"
			"Put ui.map and the multiplayer maps in the data folder's maps folder (maps, or\n"
			GAME_ASSETS_SHOWN_XBOX "), or point HALO_DATA_ROOT at the folder that holds it\n"
			"(server/README.md).\n", path);
		platform_log("no maps: %s is missing", path);
		exit(EXIT_FAILURE);
	}
	if (browser_dedicated())
	{
		playlist_path(getenv("HALO_DEDICATED"), path, sizeof(path));
		if (!readable(path))
		{
			fprintf(stderr, "chupathingyce-server: cannot read the playlist %s (HALO_DEDICATED, in the data folder %s).\n"
				"Check its name, and that it is in the data folder: HALO_DEDICATED=playlists/free_for_all.txt\n",
				path, root);
			print_playlists(stderr);
			platform_log("cannot read the playlist %s", path);
			exit(EXIT_FAILURE);
		}
	}
}

/* the playlist a server started for the first-run setup hosts until its
owner chooses one (the setup's choice is kept, as sv_playlist_use's, while
HALO_DEDICATED is this): free_for_all.txt, else the first of the data
folder's playlists by name; 0 if there is none */
static int setup_playlist(char *playlist, unsigned long size)
{
	char folder[1024];
	char path[1024];
	char name[256];
	void *directory;

	playlist_path("playlists/free_for_all.txt", path, sizeof(path));
	if (readable(path))
	{
		snprintf(playlist, size, "playlists/free_for_all.txt");
		return 1;
	}
	playlist[0] = 0;
	playlist_path("playlists", folder, sizeof(folder));
	directory = posix_directory_open(folder);
	if (!directory)
		return 0;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		size_t length = strlen(name);
		char candidate[300];

		if (length < 5 || length > 200 || name[0] == '.' || strcmp(name + length - 4, ".txt"))
			continue;
		snprintf(candidate, sizeof(candidate), "playlists/%s", name);
		if (playlist[0] && strcmp(candidate, playlist) >= 0)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		if (readable(path))
			snprintf(playlist, size, "%s", candidate);
	}
	posix_directory_close(directory);
	return playlist[0] != 0;
}

/* no playlist given, and the control panel on: the server starts for the
panel's first-run setup (1), else 0 */
static int setting_off(const char *value)
{
	static const char *const words[] = { "0", "false", "no", "off" };
	size_t word;

	for (word = 0; word < sizeof(words) / sizeof(words[0]); word++)
	{
		size_t index;

		for (index = 0; words[word][index] && (value[index] | 0x20) == words[word][index]; index++)
			;
		if (!words[word][index] && !value[index])
			return 1;
	}
	return 0;
}

static int start_for_setup(void)
{
	const char *control = server_control_setting();
	char playlist[300];

	if (!control[0] || setting_off(control))
	{
		return 0;
	}
	/* (none to host until then: server_arguments says what to do) */
	if (!setup_playlist(playlist, sizeof(playlist)))
		return 0;
#ifdef _WIN32
	{
		char variable[320];

		snprintf(variable, sizeof(variable), "HALO_DEDICATED=%s", playlist);
		_putenv(variable);
	}
#else
	setenv("HALO_DEDICATED", playlist, 1);
#endif
	server_control_setup_mode();
	printf("No playlist set (HALO_DEDICATED): the server waits, not hosting, for its setup in the control panel\n"
		"(the link below). No browser? chupathingyce-server cmd sv_setup_start hosts now, with\n"
		"%s; sv_playlist_use changes it.\n", playlist);
	fflush(stdout);
	return 1;
}

static void stop_handler(int signal_number)
{
	(void)signal_number;
	stop_requested = 1;
}

#ifdef _WIN32
static void stop_now(void)
{
	stop_requested = 1;
}
#endif

/* after the Xbox address space is reserved (xbox_memory.c, priority 101),
before the game starts */
__attribute__((constructor(102)))
static void server_arguments(void)
{
#ifndef _WIN32
	struct sigaction action;
#else
	BOOL service = FALSE;
#endif
	char argument[256];
	int index;

	for (index = 1; posix_command_line_argument(index, argument, sizeof(argument)); index++)
	{
#ifdef _WIN32
		if (!strcmp(argument, "--install-service") || !strcmp(argument, "--uninstall-service"))
		{
			char name[128] = "";

			posix_command_line_argument(index + 1, name, sizeof(name));
			exit(!strcmp(argument, "--install-service") ? server_windows_install_service(name)
				: server_windows_uninstall_service(name));
		}
		if (!strcmp(argument, "--service"))
		{
			service = TRUE;
			continue;
		}
#endif
		/* (a Workshop item fetched once the server runs: sv_workshop_get's, by
		the environment the game's side reads, HALO_WORKSHOP_GET) */
		if (!strcmp(argument, "--workshop-get"))
		{
			char id[64] = "", list[1024];
			const char *before = getenv("HALO_WORKSHOP_GET");

			posix_command_line_argument(++index, id, sizeof(id));
			snprintf(list, sizeof(list), "%s%s%s", before ? before : "", before && before[0] ? "," : "", id);
#ifdef _WIN32
			_putenv_s("HALO_WORKSHOP_GET", list);
#else
			setenv("HALO_WORKSHOP_GET", list, 1);
#endif
			continue;
		}
		/* (donating the server to a network's matchmaking: the environment's
		settings, which the server reads, HALO_DEDICATED_DONATE and the rest) */
		if (!strcmp(argument, "--donate") || !strcmp(argument, "--donor") || !strcmp(argument, "--donate-invite"))
		{
			char value[256] = "";
			const char *variable = !strcmp(argument, "--donate") ? "HALO_DEDICATED_DONATE" :
				!strcmp(argument, "--donor") ? "HALO_DEDICATED_DONATE_HANDLE" : "HALO_DEDICATED_DONATE_INVITE";

			if (!posix_command_line_argument(++index, value, sizeof(value)) || !value[0])
			{
				fprintf(stderr, "chupathingyce-server: %s needs a value (--help lists the options)\n", argument);
				exit(2);
			}
#ifdef _WIN32
			_putenv_s(variable, value);
#else
			setenv(variable, value, 1);
#endif
			continue;
		}
		/* (the command tool: a command for the server running from this
		data folder, through its control API, with the token kept for it) */
		if (!strcmp(argument, "cmd"))
		{
			char line[1024] = "";
			char word[256];
			size_t used = 0;

			print_only();
			while (posix_command_line_argument(++index, word, sizeof(word)))
			{
				/* (a word the shell kept whole, spaces and all, in quotes
				again) */
				int quote = strchr(word, ' ') != NULL && !strchr(word, '"');
				int written = snprintf(line + used, sizeof(line) - used, "%s%s%s%s", used ? " " : "",
					quote ? "\"" : "", word, quote ? "\"" : "");

				if (written < 0 || (size_t)written >= sizeof(line) - used)
				{
					fprintf(stderr, "chupathingyce-server cmd: the command is too long\n");
					exit(2);
				}
				used += (size_t)written;
			}
			if (!line[0])
			{
				fprintf(stderr, "usage: chupathingyce-server cmd <command>, for example\n"
					"    chupathingyce-server cmd sv_players\n"
					"Run it in the server's data folder (or set HALO_DATA_ROOT). help lists the commands:\n"
					"    chupathingyce-server cmd help\n");
				exit(2);
			}
			exit(server_control_cmd(line));
		}
		/* (the control token kept in the data folder: shown, or a new one) */
		if (!strcmp(argument, "token"))
		{
			char next[32] = "";

			print_only();
			posix_command_line_argument(index + 1, next, sizeof(next));
			if (next[0] && strcmp(next, "reset"))
			{
				fprintf(stderr, "usage: chupathingyce-server token [reset]\n");
				exit(2);
			}
			exit(server_control_token(next[0] != 0));
		}
		if (!strcmp(argument, "--version") || !strcmp(argument, "-v"))
		{
			print_only();
			print_version();
			exit(EXIT_SUCCESS);
		}
		/* (the build alone: the network version, --version's, reads the
		settings and the save root's legacy table) */
		if (!strcmp(argument, "--help") || !strcmp(argument, "-h"))
		{
			printf("%s\n\n", build_identity());
			print_usage(stdout);
			exit(EXIT_SUCCESS);
		}
		fprintf(stderr, "chupathingyce-server: unknown argument %s (--help lists the options and settings)\n", argument);
		exit(2);
	}
#ifdef _WIN32
	/* (the service manager answered first: it waits only so long) */
	if (service && !server_windows_service_start(stop_now))
		exit(2);
#endif
	/* (no sound to open: dsound_sdl.c's mixer runs on its own clock) */
#ifdef _WIN32
	if (!getenv("HALO_NO_AUDIO"))
		_putenv("HALO_NO_AUDIO=1");
#else
	setenv("HALO_NO_AUDIO", "1", 0);
#endif
	if (!browser_dedicated() && !browser_probe() && !start_for_setup())
	{
		print_version();
		fprintf(stderr, "\nNo playlist: set HALO_DEDICATED to a playlist in the data folder, for example\n"
			"\n"
			"    HALO_DEDICATED=playlists/free_for_all.txt chupathingyce-server\n"
			"\n");
		print_playlists(stderr);
		if (!server_control_setting()[0] || setting_off(server_control_setting()))
		{
			fprintf(stderr, "\nOr turn the control panel on (HALO_DEDICATED_CONTROL=8080) and pick one in its "
				"first-run setup.\n");
		}
		fprintf(stderr, "\n--help lists every setting.\n");
		exit(2);
	}
	/* (donated: checked before anything starts. A donated server is a
	matchmaking server linked to the network it is donated to, and nothing
	else) */
	{
		const char *network = getenv("HALO_DEDICATED_DONATE");

		if (network && network[0] && browser_dedicated())
		{
			const char *playlists = getenv("HALO_DEDICATED_MATCHMAKING");
			char invite[SERVER_LINK_DONATE_INVITE_SIZE];
			char why[256];

			if (!playlists || !playlists[0])
			{
				fprintf(stderr, "chupathingyce-server: a donated server plays the network's matches: set "
					"HALO_DEDICATED_MATCHMAKING to the playlists it plays (server/docs/settings.md)\n");
				exit(2);
			}
			if (!server_link_donate_check(network, getenv("HALO_DEDICATED_DONATE_HANDLE"),
				getenv("HALO_DEDICATED_DONATE_INVITE"), invite, why, (int)sizeof(why)))
			{
				fprintf(stderr, "chupathingyce-server: not donated: %s\n", why);
				exit(2);
			}
		}
	}
	/* which server this is, first in its log (build_identity.c) */
	build_identity_log();
	server_check_data();
	/* (the legacy table: a newer one fetched meanwhile) */
	delta_legacy_start();
#ifdef HALO_DELTA_PEER_IDENTITY
	/* (the networks whose players' names are checked: networks_game.h) */
	networks_start();
#endif
#ifdef _WIN32
	/* Ctrl+C, Ctrl+Break and the window closed stop it at the next frame
	(Windows has no SIGPIPE: a closed connection's write fails) */
	server_windows_console_handlers(stop_now);
	(void)stop_handler;
#else
	/* a write to a connection the other end closed fails instead of ending
	the server (as sdl_platform.c); SIGTERM and SIGINT stop it at the next
	frame */
	signal(SIGPIPE, SIG_IGN);
	memset(&action, 0, sizeof(action));
	action.sa_handler = stop_handler;
	sigemptyset(&action.sa_mask);
	sigaction(SIGTERM, &action, NULL);
	sigaction(SIGINT, &action, NULL);
#endif
}

/* ---------- the platform layer's start (all done above) */

BOOL platform_sdl_initialize(void)
{
	return TRUE;
}

/* no disc image to offer: a server is given its maps */
BOOL platform_offer_game_data(char *destination, unsigned long size)
{
	(void)destination;
	(void)size;
	return FALSE;
}

/* as sdl_platform.c's (display.interpolation, on unless set off): the game's
main loop then runs unthrottled by the Xbox's 60 Hz display, which with no
display to wait for would spin; the director paces it (dedicated.c) */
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

/* ---------- no window */

BOOL platform_screen_mode(long *width, long *height)
{
	(void)width;
	(void)height;
	return FALSE;
}

/* (Video Setup's lists: a server has no display) */
int platform_display_resolutions(long *widths, long *heights, int maximum)
{
	(void)widths;
	(void)heights;
	(void)maximum;
	return 0;
}

int platform_window_sizes(long *widths, long *heights, int maximum)
{
	(void)widths;
	(void)heights;
	(void)maximum;
	return 0;
}

BOOL platform_video_initialize(unsigned long width, unsigned long height)
{
	(void)width;
	(void)height;
	return FALSE;
}

void platform_display_apply(void)
{
}

void platform_video_drawable_size(int *width, int *height)
{
	*width = 640;
	*height = 480;
}

/* (display.hdr's: the server has no display, and no window) */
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

void platform_video_window_size(int *width, int *height)
{
	*width = 640;
	*height = 480;
}

void platform_video_swap(void)
{
}

void platform_mouse_capture(BOOL capture)
{
	(void)capture;
}

/* ---------- no player at the machine */

BOOL platform_next_keystroke(struct platform_keystroke *keystroke)
{
	(void)keystroke;
	return FALSE;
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

/* (no invite to ask about: port/linux/game/invite_prompt.c) */
int platform_take_clipboard_invite(char *text, int size)
{
	if (size > 0)
		text[0] = 0;
	return 0;
}

void platform_show_message(const char *title, const char *message)
{
	platform_log("%s: %s", title, message);
}

void platform_open_url(const char *url)
{
	(void)url;
}

void platform_request_quit(void)
{
	stop_requested = 1;
}

/* (the server plays no movies: bink_playback.c) */
int platform_movie_skip_pressed(void)
{
	return 0;
}

void platform_scoreboard_scroll(int open, long *notches, long *pages)
{
	(void)open;
	if (notches)
		*notches = 0;
	if (pages)
		*pages = 0;
}

void platform_menus_set_active(BOOL active)
{
	(void)active;
}

void platform_binding_capture_begin(void)
{
}

int platform_binding_capture_poll(int *input)
{
	(void)input;
	return 3;
}

void platform_ui_pointer_set_active(BOOL active)
{
	(void)active;
}

BOOL platform_ui_pointer_read(struct platform_ui_pointer *pointer)
{
	memset(pointer, 0, sizeof(*pointer));
	return FALSE;
}

void platform_input_read(struct platform_input_state *state, BOOL consume_motion)
{
	(void)consume_motion;
	memset(state, 0, sizeof(*state));
}

/* ---------- events */

/* every frame (server_input.c's XInputGetState): stops as asked */
void platform_pump_events(void)
{
	if (stop_requested)
	{
		platform_log("dedicated server: stopping");
		exit(EXIT_SUCCESS);
	}
}

/* ---------- the version (updater.c's, which the server leaves out: it
updates as its deployment does, server/README.md) */

void updater_start(void)
{
}

const char *updater_version(void)
{
	return HALO_VERSION;
}

/* whether people can join, for sv_status (server_commands.c): internet
play's port and UPnP, the NAT as the STUN servers saw it, and the game
list's listing. As JSON, an object's fields (no braces); else lines. Never
an address: only the port, and states */
int server_platform_reach(char *text, int size, int json)
{
	struct p2p_reach reach;
	int internet = 0;
	int listing, status = 0;
	const char *upnp, *nat, *listed;
	static const char *const listings[] = { "listed", "not_hosting", "private", "off", "no_list", "waiting", "failed" };

	if (size <= 0)
		return 0;
	text[0] = 0;
#ifdef HALO_GAME_BROWSER
	internet = p2p_hosting_reach(&reach);
	listing = browser_host_listing(&status);
#else
	memset(&reach, 0, sizeof(reach));
	listing = BROWSER_HOST_NO_LIST;
#endif
	upnp = !internet ? "off" : reach.upnp == P2P_UPNP_FORWARDED ? "forwarded" : !reach.upnp_allowed ? "off" :
		reach.upnp == P2P_UPNP_NO_ROUTER ? "no_router" : reach.upnp == P2P_UPNP_REFUSED ? "refused" : "not_asked";
	nat = !internet ? "off" : reach.strict ? "strict" : reach.stun_answers >= 2 || (reach.settled && reach.stun_answers) ?
		"open" : !reach.settled ? "checking" : "unknown";
	listed = listing >= 0 && listing < (int)(sizeof(listings) / sizeof(listings[0])) ? listings[listing] : "no_list";
	if (json)
	{
		snprintf(text, (size_t)size, "\"internet\": %s, \"port\": %u, \"port_fixed\": %s, \"upnp\": \"%s\", "
			"\"nat\": \"%s\", \"listing\": \"%s\", \"listing_status\": %d", internet ? "true" : "false",
			(unsigned)reach.port, reach.port_fixed ? "true" : "false", upnp, nat, listed, status);
		return 1;
	}
	if (!internet)
		snprintf(text, (size_t)size, "internet play: off (network.online)\n");
	else
	{
		snprintf(text, (size_t)size, "internet play: UDP %u%s; %s; %s\n", (unsigned)reach.port,
			reach.port_fixed ? "" : " (a new port each run)",
			!strcmp(upnp, "forwarded") ? "forwarded by the router (UPnP)" : !strcmp(upnp, "no_router") ?
			"UPnP found no router" : !strcmp(upnp, "refused") ? "the router refused UPnP" : !strcmp(upnp, "off") ?
			"UPnP off" : "UPnP not asked yet",
			!strcmp(nat, "open") ? "most players can reach it" : !strcmp(nat, "strict") ?
			"strict NAT: forward the port" : !strcmp(nat, "checking") ? "checking the network" :
			"the STUN servers did not answer");
	}
	{
		size_t used = strlen(text);
		static const char *const reasons[] = { "listed", "not hosting on the internet yet", "not public",
			"off (network.list_hosted_games)", "no game list (network.browser_url)", "waiting for the game list",
			"the game list did not take it" };

		snprintf(text + used, (size_t)size - used, "game list: %s", reasons[listing >= 0 && listing < 7 ? listing : 4]);
		used = strlen(text);
		if (listing == BROWSER_HOST_FAILED)
		{
			if (status)
				snprintf(text + used, (size_t)size - used, " (HTTP %d)", status);
			else
				snprintf(text + used, (size_t)size - used, " (no answer)");
		}
		used = strlen(text);
		snprintf(text + used, (size_t)size - used, "\n");
	}
	return 1;
}

#ifdef HALO_HALO2
/* ---------- Halo 2 mode's (configure.py --halo2), where the desktop's
units that give them are not in the server: no test pad (xinput_sdl.c's),
Jolt Physics' clock (physics_jolt.cpp's, which Halo 3 mode's physics times
itself by) where the server is built without Jolt (HALO_JOLT:
tools/server_build.py), and no Opus (Halo 2's sound banks, which no one
hears here: a stream that can't be decoded is skipped, h2_sound_codec.c) */
#include <time.h>

void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads)
{
	(void)lx;
	(void)ly;
	(void)rx;
	(void)ry;
	(void)trigger;
	(void)reads;
}

#ifndef HALO_JOLT
unsigned int physics_jolt_clock_us(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned int)((unsigned long long)now.tv_sec * 1000000ull + (unsigned long long)now.tv_nsec / 1000ull);
}
#endif

int opus_decoder_get_size(int channels)
{
	(void)channels;
	return 0x7FFFFFFF;
}

int opus_decoder_init(void *decoder, int rate, int channels)
{
	(void)decoder;
	(void)rate;
	(void)channels;
	return -1;
}

int opus_decode(void *decoder, unsigned char const *data, int length, short *pcm, int frames, int fec)
{
	(void)decoder;
	(void)data;
	(void)length;
	(void)pcm;
	(void)frames;
	(void)fec;
	return -1;
}
#endif
