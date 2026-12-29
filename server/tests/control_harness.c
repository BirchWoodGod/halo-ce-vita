/*
CONTROL_HARNESS.C

The dedicated server's console, control API and web admin page
(server/platform/server_control.c) as a program of their own, with a
stand-in for the game's main thread, for tools/test_server_control.py to
drive over real sockets: logins, sessions, CSRF, headers, files, limits,
the console's sv_admin_* commands, and junk requests (built with
AddressSanitizer and UndefinedBehaviorSanitizer where the compiler has
them).

It takes server_control.c's settings (HALO_DEDICATED_CONTROL,
HALO_DEDICATED_CONSOLE), HARNESS_DATA (the data folder) and
HARNESS_SITE_ROLES (set: a site role list, as if from the role cache),
HARNESS_STDERR_LINES (a number n: a line on standard error every n frames,
as platform_log writes the server's log) and
HARNESS_PLAYERS (set: sv_players lists four players who signed in in
different ways), HARNESS_SETUP_MODE (set: started as a server with no playlist, for the
first-run setup; "harness: waiting 1" and "harness: waiting 0" tell when
the hold starts and ends). On its standard
output: the token printed once, the console's output, and a line for each
thing the main thread is handed:
  notice: <the control's own log line>
  audit: <source>: <command>      (a command that is logged)
  quiet: <command>                (a read, not logged)
The stand-in checks each command's permission as server_commands.c does
(refused: "refused <command>"), answers sv_status, sv_players, sv_banlist,
sv_mapcycle and sv_maps with fixed JSON, sv_mod_list with server_roles.c's
own list, a file's save with "saved <n> bytes", and every other command
with "ran <command>"; it answers the
control panel's bind requests as a player's game would, accepted, with the
key 11...11 (player 1), declined (player 2), or not Delta (any other). It
runs until it is killed.
*/

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../port/linux/host/server_control.h"

#include "../../port/linux/host/server_roles.h"

/* ---------- the platform layer's, stood in for */

const char *platform_data_root(void)
{
	const char *root = getenv("HARNESS_DATA");

	return root ? root : ".";
}

/* (as log_address.c writes one: loopback and private plainly, a public
one as a tag) */
const char *log_address(const unsigned char *bytes, int length, int port, char *text, int size)
{
	(void)port;
	if (length == 4 && (bytes[0] == 127 || bytes[0] == 10 || (bytes[0] == 192 && bytes[1] == 168)))
		snprintf(text, (size_t)size, "%u.%u.%u.%u", bytes[0], bytes[1], bytes[2], bytes[3]);
	else
		snprintf(text, (size_t)size, "addr#%02x%02x", bytes[0], bytes[length - 1]);
	return text;
}

/* ---------- the main thread, stood in for */

static const char *answer(const char *line, int json)
{
	static char output[16384];

	/* (the roles' list is the real one: server_roles.c's) */
	if (!strcmp(line, "sv_mod_list"))
	{
		server_roles_list_text(json, output, sizeof(output));
		return output;
	}

	if (json && !strcmp(line, "sv_status"))
	{
		/* (HARNESS_REACH: the reach fields, server_platform.c's; a reachable,
		listed server's by default) */
		const char *reach = getenv("HARNESS_REACH");

		snprintf(output, sizeof(output), "{\"name\": \"Harness\", \"version\": \"0.0.0\", \"network_version\": 11, "
			"\"state\": \"in_game\", "
			"\"map\": \"bloodgulch\", \"game_type\": \"slayer\", \"chosen\": false, \"next_map\": null, "
			"\"next_game_type\": null, \"playlist\": \"playlists/test.txt\", \"entry\": 1, \"entries\": 2, "
			"\"players\": 1, \"maximum_players\": 16, \"minimum_players\": 1, \"public\": false, "
			"\"idle_limit_minutes\": 0, \"uptime_seconds\": 90, \"reach\": {%s}}", reach && reach[0] ? reach :
			"\"internet\": true, \"port\": 2302, \"port_fixed\": true, \"upnp\": \"no_router\", "
			"\"nat\": \"open\", \"listing\": \"listed\", \"listing_status\": 0");
		return output;
	}
	/* (HARNESS_PLAYERS set: four players, one signed in by their moderator
	key, one by their Delta profile, a moderator already, one not signed in) */
	if (json && !strcmp(line, "sv_players") && getenv("HARNESS_PLAYERS"))
	{
		return "{\"players\": [{\"number\": 1, \"name\": \"Grif\", \"machine\": 0, \"team\": \"red\", \"score\": 3, "
			"\"ping\": 20, \"id\": null, \"moderator_key\": "
			"\"5555555555555555555555555555555555555555555555555555555555555555\", \"role\": \"none\", \"profile\": null}, "
			"{\"number\": 2, \"name\": \"Simmons\", \"machine\": 1, \"team\": \"red\", \"score\": 1, \"ping\": 35, "
			"\"id\": null, \"moderator_key\": null, \"role\": null, \"profile\": \"simmons\"}, "
			"{\"number\": 3, \"name\": \"Caboose\", \"machine\": 2, \"team\": \"blue\", \"score\": 0, \"ping\": 60, "
			"\"id\": null, \"moderator_key\": "
			"\"6666666666666666666666666666666666666666666666666666666666666666\", \"role\": \"moderator\", "
			"\"profile\": \"caboose\"}, "
			"{\"number\": 4, \"name\": \"Donut\", \"machine\": 3, \"team\": \"blue\", \"score\": 2, \"ping\": 41, "
			"\"id\": null, \"moderator_key\": null, \"role\": null, \"profile\": null}], \"count\": 4, "
			"\"maximum_players\": 16}";
	}
	if (json && !strcmp(line, "sv_players"))
	{
		return "{\"players\": [{\"number\": 1, \"name\": \"<b>x</b>\", \"machine\": 0, \"team\": null, \"score\": 3, "
			"\"ping\": 20, \"id\": null}], \"count\": 1, \"maximum_players\": 16}";
	}
	if (json && !strcmp(line, "sv_evidence"))
	{
		return "{\"kinds\": [\"movement\", \"vehicle\", \"hit_report\", \"clock\", \"line_of_sight\", "
			"\"malformed\"], \"players\": [{\"number\": 1, \"name\": \"<b>x</b>\", \"machine\": 0, \"total\": 4, "
			"\"evidence\": {\"movement\": 3, \"vehicle\": 0, \"hit_report\": 1, \"clock\": 0, \"line_of_sight\": 0, "
			"\"malformed\": 0}}], \"count\": 1}";
	}
	if (json && !strcmp(line, "sv_gametypes"))
	{
		return "{\"gametypes\": [{\"name\": \"snipers\", \"title\": \"Snipers\", \"base\": \"slayer\", "
			"\"problem\": null}], \"builtins\": [{\"name\": \"slayer\", \"kind\": \"slayer\"}, {\"name\": \"ctf\", "
			"\"kind\": \"ctf\"}], \"folder\": \"admin/gametypes\"}";
	}
	if (json && !strcmp(line, "sv_reports all"))
		return "{\"reports\": [], \"open\": 0}";
	if (json && !strcmp(line, "sv_banlist"))
		return "{\"bans\": [], \"count\": 0}";
	if (json && !strcmp(line, "sv_mapcycle"))
	{
		return "{\"playlist\": \"playlists/test.txt\", \"entry\": 1, \"state\": \"in_game\", \"entries\": [{\"number\": "
			"1, \"map\": \"bloodgulch\", \"game_type\": \"slayer\"}, {\"number\": 2, \"map\": \"prisoner\", "
			"\"game_type\": \"team_slayer\"}], \"chosen\": null, \"next\": null}";
	}
	if (json && !strcmp(line, "sv_maps"))
		return "{\"maps\": [\"bloodgulch\", \"prisoner\"], \"game_types\": [\"slayer\", \"ctf\"]}";
	/* (the first-run setup's form reads these two) */
	if (json && !strcmp(line, "sv_settings"))
	{
		return "{\"file\": \"server_settings.txt\", \"file_problem\": null, \"settings\": [{\"key\": \"name\", "
			"\"kind\": \"text\", \"minimum\": 0, \"maximum\": 15, \"label\": \"Server name\", \"value\": \"Dedicated\", "
			"\"saved\": null, \"environment_variable\": \"HALO_DEDICATED_NAME\", \"environment\": null, \"source\": "
			"\"default\", \"applies\": \"now\"}, {\"key\": \"maximum_players\", \"kind\": \"number\", \"minimum\": 1, "
			"\"maximum\": 16, \"label\": \"Most players\", \"value\": \"16\", \"saved\": null, \"environment_variable\": "
			"\"HALO_DEDICATED_MAXIMUM_PLAYERS\", \"environment\": null, \"source\": \"default\", \"applies\": \"lobby\"}, "
			"{\"key\": \"public\", \"kind\": \"boolean\", \"minimum\": 0, \"maximum\": 1, \"label\": \"Listed\", "
			"\"value\": \"true\", \"saved\": null, \"environment_variable\": \"HALO_DEDICATED_PUBLIC\", \"environment\": "
			"null, \"source\": \"default\", \"applies\": \"restart\"}]}";
	}
	if (json && !strcmp(line, "sv_playlists"))
	{
		return "{\"playlists\": [{\"name\": \"free_for_all\", \"path\": \"playlists/free_for_all.txt\", \"entries\": 8, "
			"\"editable\": false, \"shipped\": true, \"active\": true, \"next\": false}, {\"name\": \"team_slayer\", "
			"\"path\": \"playlists/team_slayer.txt\", \"entries\": 6, \"editable\": false, \"shipped\": true, "
			"\"active\": false, \"next\": false}, {\"name\": \"big_maps\", \"path\": \"playlists/big_maps.txt\", "
			"\"entries\": 5, \"editable\": false, \"shipped\": true, \"active\": false, \"next\": false}], \"active\": "
			"\"playlists/free_for_all.txt\", \"next\": null, \"folder\": \"playlists\"}";
	}
	/* (a shipped playlist's games, for the first-run setup's list) */
	if (json && !strncmp(line, "sv_playlist ", 12))
	{
		static const char *const games[][2] = {
			{ "bloodgulch", "slayer" }, { "prisoner", "slayer" }, { "hangemhigh", "slayer" },
			{ "chillout", "slayer" }, { "damnation", "rockets" }, { "derelict", "slayer" },
			{ "longest", "slayer" }, { "wizard", "snipers" },
		};
		const char *name = line + 12;
		size_t length = 0;
		size_t index;
		/* (free_for_all 8 games, team_slayer 6, big_maps 5, as sv_playlists
		says) */
		size_t count = !strcmp(name, "free_for_all") ? 8 : !strcmp(name, "team_slayer") ? 6 :
			!strcmp(name, "big_maps") ? 5 : 0;

		if (!count)
		{
			snprintf(output, sizeof(output), "{\"error\": \"no playlist by that name\"}");
			return output;
		}
		length += (size_t)snprintf(output + length, sizeof(output) - length, "{\"name\": \"%s\", \"path\": "
			"\"playlists/%s.txt\", \"editable\": false, \"shipped\": true, \"active\": %s, \"entries\": [", name, name,
			count == 8 ? "true" : "false");
		for (index = 0; index < count; index++)
		{
			length += (size_t)snprintf(output + length, sizeof(output) - length, "%s{\"number\": %u, \"map\": \"%s\", "
				"\"game_type\": \"%s\", \"problem\": null}", index ? ", " : "", (unsigned)(index + 1), games[index][0],
				count == 6 ? "team_slayer" : games[index][1]);
		}
		snprintf(output + length, sizeof(output) - length, "]}");
		return output;
	}
	snprintf(output, sizeof(output), "ran %s\n", line);
	return output;
}

int main(int argc, char **argv)
{
	struct timespec pause = { 0, 5 * 1000 * 1000 };
	unsigned long frame = 0;
	const char *stderr_lines = getenv("HARNESS_STDERR_LINES");
	unsigned long stderr_every = stderr_lines ? strtoul(stderr_lines, NULL, 10) : 0;
	int waiting = 0;

	signal(SIGPIPE, SIG_IGN);
	setvbuf(stdout, NULL, _IOLBF, 0);
	/* (control_harness cmd <line>: the command tool, against a harness
	running in the same data folder) */
	if (argc == 3 && !strcmp(argv[1], "cmd"))
		return server_control_cmd(argv[2]);
	if (getenv("HARNESS_SITE_ROLES"))
	{
		/* the site's list as control_link.c gives it, from the cache: alice a
		moderator with two games' keys, bob the site's owner capped at admin */
		static const char *const handles[] = { "alice", "bob" };
		static const int handle_roles[] = { SERVER_ROLE_MODERATOR, SERVER_ROLE_ADMIN };
		static const int site_roles[] = { SERVER_ROLE_MODERATOR, SERVER_ROLE_OWNER };
		static const int key_counts[] = { 2, 1 };
		static const char *const key_names[] = { "alice", "alice", "bob" };
		static const int key_roles[] = { SERVER_ROLE_MODERATOR, SERVER_ROLE_MODERATOR, SERVER_ROLE_ADMIN };
		unsigned char keys[3 * 32];

		memset(keys, 0x22, 32);
		memset(keys + 32, 0x33, 32);
		memset(keys + 64, 0x44, 32);
		server_roles_set_site_handles(2, handles, handle_roles, site_roles, key_counts, NULL);
		server_roles_set_site(3, keys, key_roles, key_names, 7);
		server_roles_set_site_state(SERVER_SITE_ROLES_CACHED, (long long)time(NULL) - 3600, SERVER_ROLE_ADMIN, 24);
	}
	if (getenv("HARNESS_SETUP_MODE"))
		server_control_setup_mode();
	server_control_start();
	printf("harness: started\n");
	for (;;)
	{
		char line[256];
		char source[96];
		int flags = 0;
		unsigned int permissions = 0;
		int role = 0;
		int ticket;
		unsigned int request;
		int player;
		char account[40];

		while ((ticket = server_control_next(line, sizeof(line), source, sizeof(source), &flags, &permissions,
			&role)) != 0)
		{
			unsigned int needed;
			int changes = 0;

			if (flags & CONTROL_NOTICE)
			{
				printf("notice: %s\n", line);
				server_control_log(line);
				continue;
			}
			if (flags & CONTROL_QUIET)
				printf("quiet: %s\n", line);
			else
				printf("audit: %s: %s (%s %x)\n", source, line, server_role_name(role), permissions);
			needed = server_command_permission(line, &changes);
			if (needed && !(permissions & needed))
			{
				char refused[300];

				snprintf(refused, sizeof(refused), "refused %s\n", line);
				server_control_finish(ticket, 0, refused);
				continue;
			}
			if (server_control_payload(ticket))
			{
				char saved[64];

				snprintf(saved, sizeof(saved), "saved %lu bytes\n", (unsigned long)strlen(server_control_payload(ticket)));
				server_control_finish(ticket, 1, saved);
				continue;
			}
			server_control_finish(ticket, 1, answer(line, (flags & CONTROL_JSON) != 0));
		}
		while (server_roles_bind_take(&request, &player, account, sizeof(account)))
		{
			static const unsigned char key[32] = { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
				0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,
				0x11, 0x11, 0x11, 0x11 };

			printf("bind: %s, player %d\n", account, player);
			server_roles_bind_answer(request, player == 1 ? SERVER_BIND_ACCEPTED : player == 2 ? SERVER_BIND_DECLINED :
				SERVER_BIND_NOT_DELTA, player == 1 ? key : NULL);
		}
		if (server_control_setup_waiting() != waiting)
		{
			waiting = server_control_setup_waiting();
			printf("harness: waiting %d\n", waiting);
		}
		/* (a log line now and then, one with a public address) */
		if (!(++frame % 200))
			server_control_log(frame % 400 ? "a log line\n" : "joined from 8.8.8.8:2302\n");
		if (stderr_every && !(frame % stderr_every))
			fprintf(stderr, "halo: log line %lu\n", frame / stderr_every);
		nanosleep(&pause, NULL);
	}
	return 0;
}
