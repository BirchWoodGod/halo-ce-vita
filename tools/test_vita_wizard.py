"""Setup's Vita page, without a window (port/linux/src/vita_wizard*.c).

The page's parts that need no window - Steam's library list and MCC's install found in made-up Steam folders, a
picked folder's game and set told from its maps' headers, a drive told from a Vita's memory card, the plan of what a
Vita lacks, the send to a folder (a card) and to a stand-in for the Vita's file server, and the screens themselves -
are compiled with the engine's own made_delta.c into a small program, and run on folders made here. Nothing of any
game is needed: the maps are headers and filler, the maker is a stand-in that writes files and their index.

What must hold: a card written here holds the bytes a Vita that took the same send over the connection and settled
it would hold; a second send carries only what changed; a send cut off leaves every level as it was and the next one
finishes it; nothing outside Warthog's own folder on the card is written; no screen shows a word from the list of
words the page never uses.

    python3 tools/test_vita_wizard.py serve ROOT PORT [--rate KB] [--cut BYTES] [--no-rename]
runs the file server stand-in alone (ROOT as the card), for trying the page by hand."""
import hashlib
import os
import random
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"
ZLIB = ROOT / "port" / "third_party" / "zlib"
ZLIB_SOURCES = ("adler32.c", "crc32.c", "inffast.c", "inflate.c", "inftrees.c", "uncompr.c", "zutil.c")

HARNESS = r"""
/* wizardtool: Setup's Vita page with no window, for tests */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "vita_wizard.h"
#include "made_delta.h"

void platform_log(const char *format, ...)
{
	va_list list;

	va_start(list, format);
	vfprintf(stderr, format, list);
	va_end(list);
	fputc('\n', stderr);
}

/* (posix_files.c's and posix_net.c's own callers in the app) */
int discord_register_desktop_file(void) { return 0; }
int link_register_desktop_file(void) { return 0; }
int link_register_query_answer(void) { return 0; }

/* ---------- the app's own, as a test gives them */

int vw_app_mcc_install(int which, char *path, int size)
{
	(void)which, (void)path, (void)size;
	return 0;
}

int vw_app_sources(struct vw_source *sources, int maximum)
{
	const char *named = getenv("VW_TEST_APP_SOURCES");
	char why[VW_WHY];
	int count = 0;

	while (named && *named && count < maximum)
	{
		char folder[VW_PATH];
		int length = (int)strcspn(named, ";");

		snprintf(folder, sizeof(folder), "%.*s", length, named);
		count += vw_folder_sources(folder, VW_FROM_APP, sources + count, 1, why, sizeof(why));
		named += length + (named[length] == ';');
	}
	return count;
}

void vw_app_level_name(const struct vw_source *source, const char *name, char *shown, int size)
{
	(void)source;
	snprintf(shown, (size_t)size, "%s", name);
	if (shown[0] >= 'a' && shown[0] <= 'z')
		shown[0] -= 32;
}

int vw_app_package(char *path, int size)
{
	const char *named = getenv("VW_TEST_PACKAGE");

	snprintf(path, (size_t)size, "%s", named ? named : "");
	return named && named[0];
}

/* ---------- jobs: work done at once, the maker a program the test names */

static FILE *maker;
static int maker_status;

static int job_start(void *context, void (*work)(void *), void *argument)
{
	(void)context;
	work(argument);
	return 1;
}

static int job_busy(void *context) { (void)context; return 0; }
static void job_wait(void *context) { (void)context; }

static int make_start(void *context, const char *folder, const char *const *levels, int count, const char *const *environment)
{
	char command[8192];
	int index, used;

	(void)context;
	if (!getenv("VW_TEST_MAKER"))
		return 0;
	used = snprintf(command, sizeof(command), "env");
	for (index = 0; environment[index]; index++)
		used += snprintf(command + used, sizeof(command) - used, " '%s'", environment[index]);
	used += snprintf(command + used, sizeof(command) - used, " %s '%s'", getenv("VW_TEST_MAKER"), folder);
	for (index = 0; index < count; index++)
		used += snprintf(command + used, sizeof(command) - used, " %s", levels[index]);
	maker = popen(command, "r");
	return maker != NULL;
}

static int make_line(void *context, char *line, int size)
{
	(void)context;
	if (!maker || !fgets(line, size, maker))
		return 0;
	line[strcspn(line, "\r\n")] = 0;
	return 1;
}

static int make_running(void *context, int *exit_status)
{
	(void)context;
	if (maker && !feof(maker))
		return 1;
	if (maker)
		maker_status = pclose(maker);
	maker = NULL;
	*exit_status = maker_status;
	return 0;
}

static void make_stop(void *context)
{
	(void)context;
	if (maker)
		pclose(maker);
	maker = NULL;
}

static int pick_action;
static char import_path[VW_PATH];

static void job_pick(void *context, int action, const char *text)
{
	(void)context;
	pick_action = action;
	printf("DIALOG %s\n", text);
}

static void job_import(void *context, const char *path)
{
	(void)context;
	snprintf(import_path, sizeof(import_path), "%s", path);
	printf("IMPORT %s\n", path);
}

static double job_seconds(void *context)
{
	struct timespec t;

	(void)context;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec * 1e-9;
}

static int job_kit_ready(void *context)
{
	(void)context;
	return !getenv("VW_TEST_NO_KIT");
}

static void show(struct vw_flow *flow)
{
	static struct vw_view view;
	const char *status;
	int index, good;

	vw_flow_view(flow, &view);
	printf("SCREEN %d\nHEADING %s\nTEXT %s\n", view.screen, view.heading, view.text);
	if (view.progress >= 0)
		printf("BAR %d %s\n", view.progress, view.progress_text);
	for (index = 0; index < view.row_count; index++)
		printf("ROW%s %s | %s | %s\n", index == view.first ? "*" : "", view.rows[index].label, view.rows[index].value,
			view.rows[index].help);
	status = vw_flow_status(flow, &good);
	if (status[0])
		printf("STATUS %s\n", status);
	printf("END\n");
	fflush(stdout);
}

/* press:<the start of a row's label>, first (the row picked as the screen opens), back, left:<label>, pick:<path>,
type:<text>, tick (until nothing is going on), tick1, show */
static int flow_run(const char *data_root, int count, char **steps)
{
	static struct vw_view view;
	struct vw_jobs jobs;
	struct vw_flow *flow;
	int step, index;

	memset(&jobs, 0, sizeof(jobs));
	jobs.start = job_start, jobs.busy = job_busy, jobs.wait = job_wait;
	jobs.make_start = make_start, jobs.make_line = make_line, jobs.make_running = make_running, jobs.make_stop = make_stop;
	jobs.pick = job_pick, jobs.import_image = job_import, jobs.seconds = job_seconds, jobs.kit_ready = job_kit_ready;
	jobs.build = getenv("VW_TEST_BUILD") ? getenv("VW_TEST_BUILD") : "build 1";
	flow = vw_flow_open(&jobs, data_root);
	for (step = 0; step < count; step++)
	{
		const char *word = steps[step];

		vw_flow_view(flow, &view);
		if (!strcmp(word, "show"))
			show(flow);
		else if (!strcmp(word, "back"))
			printf("BACK %d\n", vw_flow_back(flow));
		else if (!strcmp(word, "first"))
			vw_flow_act(flow, view.rows[view.first].action, view.rows[view.first].argument);
		else if (!strncmp(word, "press:", 6) || !strncmp(word, "left:", 5))
		{
			const char *label = strchr(word, ':') + 1;

			for (index = 0; index < view.row_count && strncmp(view.rows[index].label, label, strlen(label)); index++)
				;
			if (index == view.row_count)
			{
				printf("NO ROW %s\n", label);
				show(flow);
				return 3;
			}
			if (word[0] == 'l')
				vw_flow_cycle(flow, view.rows[index].action, view.rows[index].argument, -1);
			else if (view.rows[index].cycles)
				vw_flow_cycle(flow, view.rows[index].action, view.rows[index].argument, 1);
			else
				vw_flow_act(flow, view.rows[index].action, view.rows[index].argument);
		}
		else if (!strncmp(word, "pick:", 5))
			vw_flow_picked(flow, pick_action, word + 5);
		else if (!strncmp(word, "type:", 5))
		{
			for (index = 5; word[index]; index++)
				vw_flow_typed(flow, word[index] == '<' ? 8 : word[index]);
		}
		else if (!strcmp(word, "tick1"))
			vw_flow_tick(flow);
		else if (!strcmp(word, "tick"))
		{
			for (index = 0; index < 100000; index++)
			{
				vw_flow_tick(flow);
				vw_flow_view(flow, &view);
				if (view.screen != VW_SCREEN_MAKE)
					break;
			}
		}
		else
		{
			printf("BAD STEP %s\n", word);
			return 2;
		}
		/* (work is done at once here: its end is seen straight away, as a page's next frame would; the maker's
		is left to tick) */
		vw_flow_view(flow, &view);
		if (view.screen != VW_SCREEN_MAKE)
			vw_flow_tick(flow);
	}
	vw_flow_close(flow);
	return 0;
}

static int open_target(struct vw_target *target, const char *spec, const char *data)
{
	char address[64];
	const char *colon;

	if (!strncmp(spec, "card:", 5))
	{
		vw_folder_target(target, spec + 5, data);
		return 1;
	}
	snprintf(address, sizeof(address), "%s", spec + 5);
	colon = strchr(address, ':');
	address[colon - address] = 0;
	if (!vw_net_target(target, address, atoi(colon + 1), data))
	{
		printf("NO TARGET %s\n", target->why);
		return 0;
	}
	return 1;
}

int main(int argc, char **argv)
{
	static struct vw_source sources[VW_MAXIMUM_SOURCES];
	static struct vw_level levels[VW_MAXIMUM_LEVELS];
	static char paths[VW_MAXIMUM_ROOTS][VW_PATH], installs[VW_MAXIMUM_ROOTS][VW_PATH];
	char why[VW_WHY];
	int count, index;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (argc == 2 && !strcmp(argv[1], "texts"))
	{
		for (index = 0; index < VW_TEXT_COUNT; index++)
			printf("%d\t%s\n", index, vw_text(index));
		for (index = 0; vw_text_never[index]; index++)
			printf("NEVER\t%s\n", vw_text_never[index]);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "vdf"))
	{
		static char text[65536];
		FILE *file = fopen(argv[2], "rb");
		int length = file ? (int)fread(text, 1, sizeof(text) - 1, file) : 0;

		count = vw_vdf_libraries(text, length, paths, VW_MAXIMUM_ROOTS);
		for (index = 0; index < count; index++)
			printf("%s\n", paths[index]);
		return 0;
	}
	if (argc >= 2 && !strcmp(argv[1], "steam"))
	{
		/* (the folders named, or this system's own for the HOME given) */
		int roots = 0;

		for (index = 2; index < argc && roots < VW_MAXIMUM_ROOTS; index++)
			snprintf(paths[roots++], VW_PATH, "%s", argv[index]);
		if (argc == 2)
			roots = vw_os_steam_roots(paths, VW_MAXIMUM_ROOTS);
		count = vw_steam_mcc_installs(paths, roots, installs, VW_MAXIMUM_ROOTS);
		for (index = 0; index < count; index++)
		{
			int found = vw_folder_sources(installs[index], VW_FROM_STEAM, sources, VW_MAXIMUM_SOURCES, why, sizeof(why)), k;

			printf("install %s\n", installs[index]);
			for (k = 0; k < found; k++)
				printf("game %s %s %d\n", vw_game_title(sources[k].game) ? vw_game_title(sources[k].game) : "halo1",
					vw_set_word(sources[k].set), sources[k].level_count);
			if (vw_install_has_odst(installs[index]))
				printf("odst\n");
		}
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "sources"))
	{
		count = vw_folder_sources(argv[2], VW_FROM_PICKED, sources, VW_MAXIMUM_SOURCES, why, sizeof(why));
		for (index = 0; index < count; index++)
		{
			int found = vw_source_levels(&sources[index], levels, VW_MAXIMUM_LEVELS), k;

			printf("source %s %s levels %d missing [%s] %s\n", vw_game_title(sources[index].game) ?
				vw_game_title(sources[index].game) : "halo1", vw_set_word(sources[index].set), sources[index].level_count,
				sources[index].missing, sources[index].folder);
			for (k = 0; k < found; k++)
				printf("level %s %s\n", levels[k].name, levels[k].mission ? "mission" : "multiplayer");
		}
		if (!count)
			printf("none: %s\n", why);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "card"))
	{
		struct vw_card card;
		int is = vw_card_check(argv[2], &card);

		printf("%s %s app %d dev %d marks %d\n", is ? "card" : "not", is ? vw_card_data_folder(&card) : "-", card.has_app,
			card.has_dev_app, card.marks);
		return 0;
	}
	if (argc == 2 && !strcmp(argv[1], "drives"))
	{
		static char labels[32][VW_NAME];

		count = vw_os_drives(paths, labels, VW_MAXIMUM_ROOTS);
		for (index = 0; index < count; index++)
			printf("%s\t%s\n", paths[index], labels[index]);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "index"))
	{
		/* (a made level's folder given its index, as --make-vita-maps does: every file but the index's own) */
		struct made_delta_index made;
		char folder[VW_PATH], *names[64];
		char line[256];
		FILE *list;
		int n = 0;

		snprintf(folder, sizeof(folder), "ls '%s'", argv[2]);
		list = popen(folder, "r");
		while (list && n < 63 && fgets(line, sizeof(line), list))
		{
			line[strcspn(line, "\n")] = 0;
			if (strncmp(line, "delta.idx", 9) && !strstr(line, ".sending"))
				names[n++] = strdup(line);
		}
		names[n] = NULL;
		pclose(list);
		snprintf(folder, sizeof(folder), "%s/", argv[2]);
		made_delta_host_paths(1);
		return !made_delta_index_folder(folder, (const char *const *)names, &made);
	}
	if (argc == 3 && !strcmp(argv[1], "settle"))
	{
		char folder[VW_PATH], settle_why[MADE_DELTA_WHY];

		snprintf(folder, sizeof(folder), "%s/", argv[2]);
		made_delta_host_paths(1);
		index = made_delta_settle(folder, settle_why, sizeof(settle_why));
		printf("settle %d %s\n", index, settle_why);
		return !index;
	}
	if (argc == 3 && !strcmp(argv[1], "probe"))
	{
		struct vw_vita vita;
		char address[64];
		char *colon;

		snprintf(address, sizeof(address), "%s", argv[2]);
		colon = strchr(address, ':');
		*colon = 0;
		index = vw_net_probe(address, atoi(colon + 1), &vita, why, sizeof(why));
		printf("probe %d app %d dev %d %s\n", index, vita.has_app, vita.has_dev_app, index ? "" : why);
		return !index;
	}
	if (argc >= 5 && (!strcmp(argv[1], "plan") || !strcmp(argv[1], "send")))
	{
		/* plan|send MADE TARGET DATA [GAME=SET=FOLDER]... [LEVEL]...  (TARGET card:ROOT or wifi:ADDRESS:PORT; a level
		halo2:lockout or halo2:03a:mission; halo1 every map of its source; VW_TEST_STOP_AFTER: bytes, then a stop) */
		static struct vw_job job;
		static struct vw_plan plan;
		static struct vw_send_progress progress;
		struct vw_target target;
		int ok;

		snprintf(job.made, sizeof(job.made), "%s", argv[2]);
		vw_app_package(job.package, sizeof(job.package));
		job.vita_has_app = getenv("VW_TEST_HAS_APP") != NULL;
		for (index = 5; index < argc; index++)
		{
			char word[VW_PATH];
			char *second, *third;

			snprintf(word, sizeof(word), "%s", argv[index]);
			if ((second = strchr(word, '=')) != NULL)
			{
				int game = atoi(word);

				*second++ = 0;
				third = strchr(second, '=');
				*third++ = 0;
				job.sources[game].game = game;
				job.sources[game].set = !strcmp(second, "xbox") ? VW_SET_XBOX : !strcmp(second, "xbox360") ? VW_SET_XBOX360 : VW_SET_MCC;
				snprintf(job.sources[game].folder, VW_PATH, "%s", third);
				job.has_source[game] = 1;
				if (game == VW_GAME_HALO1)
				{
					job.level_count += vw_source_levels(&job.sources[game], job.levels + job.level_count, 40);
					for (count = 0; count < job.level_count; count++)
						job.levels[count].ticked = 1;
				}
				continue;
			}
			second = strchr(word, ':');
			*second++ = 0;
			if ((third = strchr(second, ':')) != NULL)
				*third = 0;
			job.levels[job.level_count].game = !strcmp(word, "halo2") ? VW_GAME_HALO2 : VW_GAME_HALO3;
			job.levels[job.level_count].mission = third != NULL;
			job.levels[job.level_count].ticked = 1;
			snprintf(job.levels[job.level_count].name, VW_NAME, "%s", second);
			snprintf(job.levels[job.level_count].shown, VW_NAME, "%s", second);
			job.level_count++;
		}
		if (!open_target(&target, argv[3], argv[4]))
			return 4;
		ok = vw_plan_build(&job, &target, &plan, why, sizeof(why));
		if (!ok)
		{
			printf("NO PLAN %s\n", why);
			return 5;
		}
		for (index = 0; index < plan.count; index++)
			printf("item %d %s %s %llu %llu\n", plan.items[index].kind, plan.items[index].state == VW_ITEM_SAME ? "same" :
				plan.items[index].state == VW_ITEM_NEW ? "new" : "changed", plan.items[index].name, plan.items[index].bytes,
				plan.items[index].send_bytes);
		printf("plan new %d changed %d same %d send %llu room %llu\n", plan.new_count, plan.changed_count, plan.same_count,
			plan.send_bytes, plan.room_bytes);
		if (!strcmp(argv[1], "send"))
		{
			if (getenv("VW_TEST_STOP_NOW"))
				progress.stop = 1;
			ok = vw_plan_send(&job, &target, &plan, &progress, why, sizeof(why));
			printf("sent %d bytes %llu %s\n", ok, progress.done_bytes, ok ? "" : why);
		}
		target.close(&target);
		return ok ? 0 : 6;
	}
	if (argc >= 3 && !strcmp(argv[1], "flow"))
		return flow_run(argv[2], argc - 3, argv + 3);
	fprintf(stderr, "usage: wizardtool texts | vdf FILE | steam [ROOT...] | sources FOLDER | card FOLDER | drives | index DIR | "
		"settle DIR | probe ADDRESS:PORT | plan|send MADE TARGET DATA ... | flow DATAROOT STEP...\n");
	return 2;
}
"""

MAKER = r'''#!/usr/bin/env python3
"""a stand-in for chupathingy --make-vita-maps FOLDER TITLE:LEVEL...: each level's files written from its map's bytes
and the build named (VW_TEST_BUILD), with the index the engine's own made_delta writes; the lines the real one prints"""
import hashlib, os, subprocess, sys, random
tool, folder, levels = sys.argv[1], sys.argv[2], sys.argv[3:]
build = os.environ.get("VW_TEST_BUILD", "build 1")
fail = os.environ.get("VW_TEST_FAIL", "").split(",")
for number, level in enumerate(levels, 1):
    title, name = level.split(":")
    source = os.path.join(os.environ["HALO_FILES_FOLDER_HALO" + title[-1]], name + ".map")
    where = f"level {number}/{len(levels)} {title}/{name}"
    if name in fail:
        print(f"{where}: failed: its map could not be read", flush=True)
        continue
    print(f"{where}: 10%", flush=True)
    if os.environ.get("VW_TEST_DIE") == name:
        os._exit(9)
    out = os.path.join(folder, "vitamaps", title, name)
    os.makedirs(out, exist_ok=True)
    rng = random.Random(open(source, "rb").read(4096))
    body = rng.randbytes(300000)
    # (a build changes a few bytes of the level's file, as a fog change does)
    mark = hashlib.md5(build.encode()).digest()
    with open(os.path.join(out, name + (".map" if title == "halo2" else ".h3level")), "wb") as f:
        f.write(body[:150000] + mark + body[150000 + len(mark):])
    if title == "halo3":
        open(os.path.join(out, name + ".h3pixels"), "wb").write(rng.randbytes(200000))
        open(os.path.join(out, name + ".h3sound"), "wb").write(rng.randbytes(30000))
    open(os.path.join(out, "manifest.txt"), "w").write(f"title {title}\nlevel {name}\n")
    subprocess.run([tool, "index", out], check=True)
    if title == "halo3":
        # (the shared map's sounds: one pack for every level made into the folder, each make adding what it lacks at its end)
        sounds = os.path.join(folder, "vitamaps", "halo3", "sounds")
        os.makedirs(sounds, exist_ok=True)
        pack = os.path.join(sounds, "shared.h3sound")
        have = open(pack, "rb").read() if os.path.exists(pack) else b""
        mark = b"sounds of " + name.encode() + b"\n"
        if mark not in have:
            open(pack, "wb").write(have + mark + random.Random(name).randbytes(120000))
        subprocess.run([tool, "index", sounds], check=True)
    print(f"{where}: 90%", flush=True)
    print(f"{where}: done (1 MB, 0 s)", flush=True)
'''


# ---------- the Vita's file server, standing in

class Server:
    """one connection at a time, passive mode, the commands VitaShell's server has that the page uses. root is the
    card: "ux0:/data/x" is root/data/x. cut: the connection is dropped once that many bytes have been stored."""

    def __init__(self, root, port=0, rate=0, cut=0, no_rename=False):
        self.root, self.rate, self.cut, self.no_rename = Path(root), rate, cut, no_rename
        self.stored = 0
        self.commands = []
        self.listener = socket.socket()
        self.listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.listener.bind(("127.0.0.1", port))
        self.listener.listen(4)
        self.port = self.listener.getsockname()[1]
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def path(self, name):
        assert name.startswith("ux0:/"), name
        relative = name[5:]
        assert ".." not in relative
        return self.root / relative

    def serve(self):
        while True:
            try:
                connection, _ = self.listener.accept()
            except OSError:
                return
            try:
                self.session(connection)
            except (OSError, AssertionError, ConnectionError):
                pass
            finally:
                connection.close()

    def session(self, connection):
        reader = connection.makefile("rb")
        passive = None
        renaming = None

        def say(line):
            connection.sendall((line + "\r\n").encode())

        say("220 Vita file server stand-in")
        while True:
            line = reader.readline()
            if not line:
                return
            word, _, argument = line.decode().rstrip("\r\n").partition(" ")
            word = word.upper()
            self.commands.append((word, argument))
            if word == "USER":
                say("331 password")
            elif word == "PASS":
                say("230 in")
            elif word == "TYPE":
                say("200 binary")
            elif word == "PASV":
                if passive:
                    passive.close()
                passive = socket.socket()
                passive.bind(("127.0.0.1", 0))
                passive.listen(1)
                port = passive.getsockname()[1]
                say(f"227 Entering Passive Mode (127,0,0,1,{port >> 8},{port & 255})")
            elif word == "MKD":
                target = self.path(argument)
                if target.is_dir():
                    say("550 exists")
                else:
                    target.mkdir(parents=False)
                    say("257 made")
            elif word == "DELE":
                target = self.path(argument)
                if target.is_file():
                    target.unlink()
                    say("250 gone")
                else:
                    say("550 not there")
            elif word == "RNFR":
                if self.no_rename:
                    say("502 not here")
                elif self.path(argument).is_file():
                    renaming = self.path(argument)
                    say("350 to?")
                else:
                    say("550 not there")
            elif word == "RNTO":
                if renaming and not self.path(argument).exists():
                    renaming.rename(self.path(argument))
                    say("250 renamed")
                else:
                    say("550 no")
                renaming = None
            elif word == "RETR":
                target = self.path(argument)
                if not target.is_file() or not passive:
                    say("550 not there")
                    continue
                say("150 coming")
                data, _ = passive.accept()
                data.sendall(target.read_bytes())
                data.close()
                say("226 sent")
            elif word == "STOR":
                target = self.path(argument)
                if not target.parent.is_dir() or not passive:
                    say("550 no folder")
                    continue
                say("150 send")
                data, _ = passive.accept()
                with open(target, "wb") as out:
                    while True:
                        piece = data.recv(65536)
                        if not piece:
                            break
                        out.write(piece)
                        self.stored += len(piece)
                        if self.rate:
                            time.sleep(len(piece) / (self.rate * 1024.0))
                        if self.cut and self.stored >= self.cut:
                            # (the Vita went to sleep: both connections drop, the file is left in part)
                            out.flush()
                            data.close()
                            connection.close()
                            self.cut = 0
                            return
                data.close()
                say("226 stored")
            elif word == "QUIT":
                say("221 bye")
                return
            else:
                say("502 not here")

    def close(self):
        self.listener.close()


# ---------- made-up games, cards and Steam folders

def map_bytes(kind, seed, size=20000):
    """a map file that is its kind's header and filler"""
    body = bytearray(random.Random(seed).randbytes(size))
    body[0:0x4000] = bytes(0x4000)
    if kind == "halo3_xbox360":
        body[0:4] = b"head"
        body[4:8] = (11).to_bytes(4, "big")
        body[0x2FFC:0x3000] = b"foot"
        return bytes(body)
    version, foot = {"halo1_xbox": (5, 0x7FC), "halo2_xbox": (8, 0x7FC), "halo2_mcc": (13, 0x37C), "halo3_mcc": (13, 0x3FFC),
                     "halo1_mcc": (13, 0x7FC)}[kind]
    body[0:4] = b"daeh"
    body[4:8] = version.to_bytes(4, "little")
    body[foot:foot + 4] = b"toof"
    return bytes(body)


def maps_folder(path, kind, names):
    path.mkdir(parents=True, exist_ok=True)
    for name in names:
        (path / f"{name}.map").write_bytes(map_bytes(kind, f"{kind}/{name}"))
    return path


HALO2_NAMES = ["shared", "mainmenu", "single_player_shared", "lockout", "midship", "03a_oldmombasa"]
HALO3_NAMES = ["shared", "mainmenu", "guardian", "chill", "010_jungle"]
HALO1_NAMES = ["ui", "bloodgulch", "a10"]


def mcc_install(library, games=("halo1", "halo2", "halo3"), folder="Halo The Master Chief Collection"):
    install = library / "steamapps" / "common" / folder
    if "halo1" in games:
        maps_folder(install / "halo1" / "maps", "halo1_mcc", HALO1_NAMES)
    if "halo2" in games:
        maps_folder(install / "halo2" / "h2_maps_win64_dx11", "halo2_mcc", HALO2_NAMES)
    if "halo3" in games:
        maps_folder(install / "halo3" / "maps", "halo3_mcc", HALO3_NAMES)
    if "halo3odst" in games:
        maps_folder(install / "halo3odst" / "maps", "halo3_mcc", ["shared", "h100"])
    return install


def vita_card(path, app=False, others=True):
    """a Vita's memory card: its own folders, another app's files, and Warthog installed or not"""
    for folder in ("app", "appmeta", "data", "license", "user", "shell"):
        (path / folder).mkdir(parents=True, exist_ok=True)
    (path / "id.dat").write_text("MID=1\n")
    if others:
        (path / "app" / "PCSE00001").mkdir()
        (path / "app" / "PCSE00001" / "eboot.bin").write_bytes(b"another game" * 100)
        (path / "data" / "haloce-vita" / "maps").mkdir(parents=True)
        (path / "data" / "haloce-vita" / "maps" / "ui.map").write_bytes(b"its own" * 50)
        (path / "user" / "00" / "savedata").mkdir(parents=True)
        (path / "user" / "00" / "savedata" / "save.bin").write_bytes(b"a save" * 20)
    if app:
        (path / "app" / "WRTV00001" / "sce_sys").mkdir(parents=True)
        (path / "app" / "WRTV00001" / "sce_sys" / "param.sfo").write_bytes(b"\0PSF" + bytes(64))
    return path


def tree(path, below=None):
    """every file under path and its hash, less those under below"""
    found = {}
    for file in sorted(path.rglob("*")):
        relative = file.relative_to(path).as_posix()
        if file.is_file() and not (below and relative.startswith(below)):
            found[relative] = hashlib.md5(file.read_bytes()).hexdigest()
    return found


# ---------- the harness

_built = {}


def tool(work):
    if "tool" in _built:
        return _built["tool"]
    work.mkdir(parents=True, exist_ok=True)
    (work / "harness.c").write_text(HARNESS)
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    binary = work / "wizardtool"
    # (the tree's own zlib, as the game's build: no library of the machine's is needed)
    sources = [work / "harness.c", SRC / "vita_wizard.c", SRC / "vita_wizard_text.c", SRC / "vita_wizard_flow.c",
               SRC / "vita_wizard_net.c", SRC / "vita_wizard_linux.c", SRC / "posix_files.c", SRC / "posix_net.c",
               HALO2 / "made_delta.c", *[ZLIB / name for name in ZLIB_SOURCES]]
    result = subprocess.run([compiler, "-std=gnu11", "-O1", "-g", "-Wall", "-Wno-unused-function", "-Wno-format-truncation",
                             "-Wno-comment", "-D_GNU_SOURCE", "-D_FILE_OFFSET_BITS=64", "-DVITA_WIZARD_TEST", "-DZ_PREFIX",
                             "-Dz_errmsg=z_port_errmsg", "-I", str(SRC), "-I", str(HALO2), "-I", str(ZLIB), "-o", str(binary),
                             *map(str, sources), "-lpthread", "-ldl"], capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    assert "vita_wizard" not in result.stderr and "harness.c" not in result.stderr, result.stderr
    maker = work / "maker.py"
    maker.write_text(MAKER)
    _built["tool"] = binary
    _built["maker"] = maker
    return binary


def run(binary, *arguments, env=None, check=True):
    environment = dict(os.environ)
    for name in ("HALO_VITA_WIZARD_DRIVES", "HALO_VITA_WIZARD_FIND"):
        environment.pop(name, None)
    environment.update(env or {})
    result = subprocess.run([str(binary), *map(str, arguments)], capture_output=True, text=True, env=environment)
    if check:
        assert result.returncode == 0, result.stdout + result.stderr
    return result


def make(binary, made, source, title, names, build="build 1"):
    """levels made by the stand-in maker, as the page's make would"""
    env = dict(os.environ, VW_TEST_BUILD=build)
    env["HALO_FILES_FOLDER_HALO" + title[-1]] = str(source)
    subprocess.run([sys.executable, str(_built["maker"]), str(binary), str(made), *[f"{title}:{name}" for name in names]],
                   check=True, env=env, capture_output=True)


def screens(output):
    """a flow run's screens: each a dict of its number, heading, text, rows and status"""
    found, current = [], None
    for line in output.splitlines():
        word, _, rest = line.partition(" ")
        if word == "SCREEN":
            current = {"screen": int(rest), "rows": [], "text": "", "status": "", "bar": ""}
        elif current is None:
            continue
        elif word == "HEADING":
            current["heading"] = rest
        elif word == "TEXT":
            current["text"] = rest
        elif word in ("ROW", "ROW*"):
            current["rows"].append(rest)
            if word == "ROW*":
                current["first"] = rest
        elif word == "STATUS":
            current["status"] = rest
        elif word == "BAR":
            current["bar"] = rest
        elif word == "END":
            found.append(current)
            current = None
        else:
            current["text"] += "\n" + line
    return found


# ---------- tests

def test_no_screen_uses_the_words_players_do_not_know(tmp_path):
    binary = tool(tmp_path)
    lines = run(binary, "texts").stdout.splitlines()
    never = [line.split("\t")[1] for line in lines if line.startswith("NEVER")]
    texts = [line.split("\t", 1) for line in lines if not line.startswith("NEVER") and "\t" in line]
    assert len(never) >= 10 and len(texts) > 100
    for number, text in texts:
        assert text.strip(), f"sentence {number} is empty"
        for word in never:
            assert word not in text.lower(), f"sentence {number} says '{word}': {text}"
    # (the screens' own code: no sentence of its own beside the table's, but the few words it joins)
    flow = (SRC / "vita_wizard_flow.c").read_text().lower()
    for word in ("ftp", "ux0", "vpk", "delta "):
        assert f'"{word}' not in flow and f" {word}" not in "".join(
            line for line in flow.splitlines() if "snprintf" in line and '"' in line)


def test_steam_library_list(tmp_path):
    binary = tool(tmp_path)
    vdf = tmp_path / "libraryfolders.vdf"
    vdf.write_text('"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"/home/someone/.local/share/Steam"\n\t\t"apps"\n\t\t{\n'
                   '\t\t\t"976730"\t\t"1"\n\t\t}\n\t}\n\t"1"\n\t{\n\t\t"path"\t\t"D:\\\\Steam Games\\\\Library"\n\t}\n'
                   '\t"2"\n\t{\n\t\t"label"\t\t"path"\n\t}\n}\n')
    assert run(binary, "vdf", vdf).stdout.splitlines() == ["/home/someone/.local/share/Steam", "D:/Steam Games/Library"]
    vdf.write_text('"path" "unterminated')
    assert run(binary, "vdf", vdf).stdout == ""


def test_mcc_found_in_made_up_steam_folders(tmp_path):
    binary = tool(tmp_path)
    # no Steam at all
    home = tmp_path / "none"
    home.mkdir()
    assert run(binary, "steam", env={"HOME": str(home)}).stdout == ""
    # Steam with no MCC in it
    home = tmp_path / "empty"
    (home / ".local/share/Steam/steamapps/common/Some Other Game").mkdir(parents=True)
    assert run(binary, "steam", env={"HOME": str(home)}).stdout == ""
    # MCC with only some of its games
    home = tmp_path / "some"
    mcc_install(home / ".local/share/Steam", games=("halo1", "halo2"))
    out = run(binary, "steam", env={"HOME": str(home)}).stdout
    assert "game halo2 mcc 3" in out and "halo3" not in out and out.count("install ") == 1
    # (MCC's Halo 1 maps are not the Xbox's the Vita plays: not a source)
    assert "halo1" not in out
    # two libraries: MCC in the second, which the first one's list names; a Flatpak Steam as well
    home = tmp_path / "two"
    first = home / ".steam/steam"
    second = tmp_path / "big drive" / "SteamLibrary"
    (first / "steamapps").mkdir(parents=True)
    mcc_install(second, games=("halo2", "halo3", "halo3odst"))
    (first / "steamapps/libraryfolders.vdf").write_text(f'"libraryfolders"\n{{\n"0"\n{{\n"path" "{first}"\n}}\n"1"\n{{\n"path" '
                                                        f'"{second}"\n}}\n}}\n')
    out = run(binary, "steam", env={"HOME": str(home)}).stdout
    assert f"install {second}/steamapps/common/Halo The Master Chief Collection" in out
    assert "game halo2 mcc 3" in out and "game halo3 mcc 3" in out and "odst" in out
    # the folder MCC's own app manifest names, in a Flatpak Steam
    home = tmp_path / "flatpak"
    library = home / ".var/app/com.valvesoftware.Steam/.local/share/Steam"
    mcc_install(library, games=("halo3",), folder="Halo-MCC")
    (library / "steamapps/appmanifest_976730.acf").write_text('"AppState"\n{\n\t"appid"\t"976730"\n\t"installdir"\t"Halo-MCC"\n}\n')
    out = run(binary, "steam", env={"HOME": str(home)}).stdout
    assert "Halo-MCC" in out and "game halo3 mcc 3" in out


def test_a_picked_folder_is_told_by_its_maps(tmp_path):
    binary = tool(tmp_path)
    xbox = maps_folder(tmp_path / "h2" / "maps", "halo2_xbox", HALO2_NAMES)
    out = run(binary, "sources", xbox).stdout
    assert "source halo2 xbox levels 3 missing []" in out
    assert "level lockout multiplayer" in out and "level 03a_oldmombasa mission" in out and "level shared" not in out
    # the folder above the maps folder works too
    assert "source halo2 xbox levels 3" in run(binary, "sources", tmp_path / "h2").stdout
    x360 = maps_folder(tmp_path / "h3", "halo3_xbox360", HALO3_NAMES)
    out = run(binary, "sources", x360).stdout
    assert "source halo3 xbox360 levels 3 missing []" in out and "level 010_jungle mission" in out
    halo = maps_folder(tmp_path / "h1", "halo1_xbox", HALO1_NAMES)
    assert "source halo1 xbox levels 3 missing []" in run(binary, "sources", halo).stdout
    # a set with a file missing says which
    broken = maps_folder(tmp_path / "broken", "halo2_xbox", ["lockout", "midship"])
    assert "missing [shared.map]" in run(binary, "sources", broken).stdout
    broken = maps_folder(tmp_path / "broken1", "halo1_xbox", ["a10"])
    assert "missing [ui.map, bloodgulch.map]" in run(binary, "sources", broken).stdout
    # an MCC install picked whole: each game folder of it
    install = mcc_install(tmp_path / "lib")
    out = run(binary, "sources", install).stdout
    assert "source halo2 mcc levels 3" in out and "source halo3 mcc levels 3" in out
    # a folder of other things
    other = tmp_path / "photos"
    other.mkdir()
    (other / "holiday.map").write_bytes(b"not a map at all" * 100)
    assert run(binary, "sources", other).stdout.startswith("none: That folder has no Halo")


def test_a_vita_card_is_told_from_other_drives(tmp_path):
    binary = tool(tmp_path)
    assert run(binary, "card", vita_card(tmp_path / "card")).stdout.startswith("card data/warthog-vita app 0")
    assert run(binary, "card", vita_card(tmp_path / "card2", app=True)).stdout.startswith("card data/warthog-vita app 1")
    # a tester's card with the test build alone keeps its folder
    dev = vita_card(tmp_path / "card3")
    (dev / "app" / "WRTD00001").mkdir()
    assert run(binary, "card", dev).stdout.startswith("card data/warthog-vita-dev app 0 dev 1")
    # a USB stick of photos; a stick that happens to have folders named app and data
    stick = tmp_path / "stick"
    (stick / "DCIM").mkdir(parents=True)
    (stick / "DCIM" / "1.jpg").write_bytes(b"jpg")
    assert run(binary, "card", stick).stdout.startswith("not")
    stick = tmp_path / "stick2"
    (stick / "app").mkdir(parents=True)
    (stick / "data").mkdir()
    assert run(binary, "card", stick).stdout.startswith("not")
    assert run(binary, "card", tmp_path / "nothing here").stdout.startswith("not")


def sources_and_levels(tmp_path):
    halo2 = maps_folder(tmp_path / "src" / "halo2", "halo2_xbox", HALO2_NAMES)
    (halo2 / "fonts").mkdir()
    (halo2 / "fonts" / "font1").write_bytes(b"font" * 100)
    halo3 = maps_folder(tmp_path / "src" / "halo3", "halo3_xbox360", HALO3_NAMES)
    (halo3 / "info").mkdir()
    (halo3 / "info" / "guardian.mapinfo").write_bytes(b"info" * 30)
    return halo2, halo3


def send_arguments(made, target, halo2, halo3, data="data/warthog-vita"):
    return [made, target, data, f"1=xbox={halo2}", f"2=xbox360={halo3}", "halo2:lockout", "halo3:guardian"]


def test_a_card_written_here_is_what_the_vita_settles_to(tmp_path):
    """the same levels to a card in this computer and to a Vita over the connection: after the Vita's own settle the
    two hold the same bytes; other apps' folders on the card are as they were"""
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    made = tmp_path / "made"
    make(binary, made, halo2, "halo2", ["lockout"])
    make(binary, made, halo3, "halo3", ["guardian"])
    card = vita_card(tmp_path / "card")
    before = tree(card, "data/warthog-vita/")
    package = tmp_path / "warthog.vpk"
    package.write_bytes(b"PK" + random.Random(7).randbytes(50000))
    out = run(binary, "send", *send_arguments(made, f"card:{card}", halo2, halo3), env={"VW_TEST_PACKAGE": str(package)}).stdout
    assert "plan new 2 changed 0 same 0" in out and "sent 1" in out, out
    assert tree(card, "data/warthog-vita/") == before, "something outside Warthog's own folder changed"
    data = card / "data" / "warthog-vita"
    assert (data / "install" / "warthog.vpk").read_bytes() == package.read_bytes()
    assert (data / "maps_halo2_xbox" / "lockout.map").read_bytes() == (halo2 / "lockout.map").read_bytes()
    assert (data / "maps_halo2_xbox" / "shared.map").is_file() and (data / "maps_halo2_xbox" / "fonts" / "font1").is_file()
    assert not (data / "maps_halo2_xbox" / "midship.map").exists(), "a level not ticked was sent"
    assert not (data / "maps_halo2_xbox" / "single_player_shared.map").exists(), "the missions' shared map without a mission"
    assert (data / "maps_halo3_xbox360" / "info" / "guardian.mapinfo").is_file()
    for title, name in (("halo2", "lockout"), ("halo3", "guardian")):
        for file in (made / "vitamaps" / title / name).iterdir():
            assert (data / "vitamaps" / title / name / file.name).read_bytes() == file.read_bytes(), file.name
    assert not list(data.rglob("*.part")) and not list(data.rglob("*.dnew")) and not list(data.rglob("*.dpatch"))
    assert not list(data.rglob("delta.idx.next")) and not list(made.rglob("*.sending"))

    # the same over the connection, then the Vita's settle (the engine's own) on what arrived
    vita = vita_card(tmp_path / "vita")
    server = Server(vita)
    out = run(binary, "send", *send_arguments(made, f"wifi:127.0.0.1:{server.port}", halo2, halo3),
              env={"VW_TEST_PACKAGE": str(package)}).stdout
    assert "sent 1" in out, out
    words = {word for word, _ in server.commands}
    assert words <= {"USER", "PASS", "TYPE", "PASV", "MKD", "DELE", "RETR", "STOR", "RNFR", "RNTO", "QUIT"}, words
    assert all(argument.startswith("ux0:/data/warthog-vita") for word, argument in server.commands
               if word in ("MKD", "DELE", "STOR", "RNFR", "RNTO")), "a write outside Warthog's own folder"
    server.close()
    pending = vita / "data" / "warthog-vita" / "vitamaps" / "halo3" / "guardian"
    assert (pending / "delta.idx.next").is_file() and not (pending / "guardian.h3level").exists()
    # (a Vita's card taken out before the Vita opened the levels, put in this computer: nothing to send, and what
    # waits is put in place here)
    waiting = tmp_path / "waiting"
    shutil.copytree(vita, waiting)
    out = run(binary, "send", *send_arguments(made, f"card:{waiting}", halo2, halo3), env={"VW_TEST_PACKAGE": str(package)}).stdout
    assert "plan new 0 changed 0 same 2 send 0" in out and "sent 1" in out, out
    assert tree(waiting) == tree(card)
    # (and the Halo 3 levels' shared sounds, which the Vita settles when it opens a Halo 3 level)
    for title, name in (("halo2", "lockout"), ("halo3", "guardian"), ("halo3", "sounds")):
        run(binary, "settle", vita / "data" / "warthog-vita" / "vitamaps" / title / name)
    assert tree(vita) == tree(card), "the card written here is not what the Vita holds after the same send"


def test_halo3_sounds_go_once_with_the_halo3_levels(tmp_path):
    """the sounds every Halo 3 level shares go with the first Halo 3 level, once; a Halo 2 send has none; a level made
    later adds only its own to them, and a send carries that and not the whole; the card's copy is the made one"""
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    made = tmp_path / "made"
    make(binary, made, halo2, "halo2", ["lockout"])
    card = vita_card(tmp_path / "card")
    halo2_only = [made, f"card:{card}", "data/warthog-vita", f"1=xbox={halo2}", "halo2:lockout"]
    out = run(binary, "send", *halo2_only).stdout
    assert " sounds " not in out and "sent 1" in out, out
    make(binary, made, halo3, "halo3", ["guardian"])
    whole = (made / "vitamaps/halo3/sounds/shared.h3sound").stat().st_size
    out = run(binary, "send", *send_arguments(made, f"card:{card}", halo2, halo3)).stdout
    sounds = [line.split() for line in out.splitlines() if line.startswith("item 3 ")]
    assert len(sounds) == 1 and sounds[0][2:4] == ["new", "sounds"] and int(sounds[0][5]) >= whole, out
    assert "plan new 1 changed 0 same 1" in out and "sent 1" in out, out
    data = card / "data" / "warthog-vita" / "vitamaps" / "halo3" / "sounds"
    assert (data / "shared.h3sound").read_bytes() == (made / "vitamaps/halo3/sounds/shared.h3sound").read_bytes()
    # (two Halo 3 levels ticked: still one sounds item)
    make(binary, made, halo3, "halo3", ["chill"])
    grown = (made / "vitamaps/halo3/sounds/shared.h3sound").stat().st_size
    arguments = send_arguments(made, f"card:{card}", halo2, halo3) + ["halo3:chill"]
    out = run(binary, "plan", *arguments).stdout
    sounds = [line.split() for line in out.splitlines() if line.startswith("item 3 ")]
    assert len(sounds) == 1 and sounds[0][2:4] == ["changed", "sounds"], out
    assert int(sounds[0][4]) == grown and 0 < int(sounds[0][5]) < grown * 3 // 4, f"the whole pack sent again: {sounds}"
    out = run(binary, "send", *arguments).stdout
    assert "plan new 1 changed 0 same 2" in out and "sent 1" in out, out
    assert (data / "shared.h3sound").read_bytes() == (made / "vitamaps/halo3/sounds/shared.h3sound").read_bytes()
    assert not list(data.glob("*.dpatch")) and not list(data.glob("*.dnew")) and not (data / "delta.idx.next").exists()
    # over the connection: the folder waits for the Vita's settle like a level's
    vita = vita_card(tmp_path / "vita")
    server = Server(vita)
    out = run(binary, "send", *send_arguments(made, f"wifi:127.0.0.1:{server.port}", halo2, halo3)).stdout
    server.close()
    assert "sent 1" in out, out
    waiting = vita / "data/warthog-vita/vitamaps/halo3/sounds"
    assert (waiting / "delta.idx.next").is_file()
    run(binary, "settle", waiting)
    assert (waiting / "shared.h3sound").read_bytes() == (made / "vitamaps/halo3/sounds/shared.h3sound").read_bytes()


def test_a_second_send_carries_only_what_changed(tmp_path):
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    made = tmp_path / "made"
    make(binary, made, halo2, "halo2", ["lockout"])
    make(binary, made, halo3, "halo3", ["guardian"])
    for kind in ("card", "wifi"):
        card = vita_card(tmp_path / kind)
        server = Server(card)
        target = f"card:{card}" if kind == "card" else f"wifi:127.0.0.1:{server.port}"
        run(binary, "send", *send_arguments(made, target, halo2, halo3))
        # nothing changed: nothing to send (over the connection the Vita has not even settled yet)
        out = run(binary, "plan", *send_arguments(made, target, halo2, halo3)).stdout
        assert "plan new 0 changed 0 same 2 send 0" in out, out
        # a new build changes a few bytes of one level
        changed = tmp_path / f"made-{kind}"
        shutil.copytree(made, changed)
        make(binary, changed, halo2, "halo2", ["lockout"], build="build 2")
        if kind == "wifi":
            for title, name in (("halo2", "lockout"), ("halo3", "guardian")):
                run(binary, "settle", card / "data" / "warthog-vita" / "vitamaps" / title / name)
        before = server.stored
        out = run(binary, "send", *send_arguments(changed, target, halo2, halo3)).stdout
        assert "plan new 0 changed 1 same 1" in out and "sent 1" in out, out
        sent = int(out.split("plan new")[1].split("send ")[1].split()[0])
        assert 0 < sent < 150000, f"a few changed bytes sent as {sent}"
        if kind == "wifi":
            assert server.stored - before < 150000
            run(binary, "settle", card / "data" / "warthog-vita" / "vitamaps" / "halo2" / "lockout")
        level = card / "data" / "warthog-vita" / "vitamaps" / "halo2" / "lockout" / "lockout.map"
        assert level.read_bytes() == (changed / "vitamaps" / "halo2" / "lockout" / "lockout.map").read_bytes()
        server.close()


def test_a_send_cut_off_breaks_nothing_and_the_next_one_finishes(tmp_path):
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    made = tmp_path / "made"
    make(binary, made, halo2, "halo2", ["lockout"])
    make(binary, made, halo3, "halo3", ["guardian"])
    # over the connection: the Vita drops it part way through the first send, then through an update
    vita = vita_card(tmp_path / "vita")
    server = Server(vita, cut=70000)
    target = f"wifi:127.0.0.1:{server.port}"
    out = run(binary, "send", *send_arguments(made, target, halo2, halo3), check=False)
    assert out.returncode == 6 and "sent 0" in out.stdout, out.stdout
    data = vita / "data" / "warthog-vita"
    assert not list(data.rglob("delta.idx.next")), "a level's target index arrived before its files"
    listed = (data / "pc-setup-files.txt").read_text() if (data / "pc-setup-files.txt").exists() else ""
    for part in data.rglob("*.part"):
        assert part.name[:-5] not in listed, "a file in part is listed as there"
    out = run(binary, "send", *send_arguments(made, target, halo2, halo3)).stdout
    assert "sent 1" in out
    for title, name in (("halo2", "lockout"), ("halo3", "guardian"), ("halo3", "sounds")):
        run(binary, "settle", data / "vitamaps" / title / name)
    whole = tree(vita)
    # (the list of what is there, added to by the second send: one whole line a file)
    lines = (data / "pc-setup-files.txt").read_bytes().decode("ascii").splitlines()
    assert len(lines) == len(set(lines)) >= 5 and all(re.fullmatch(r"[\w./-]+ \d+ [0-9a-f]{8}", line) for line in lines), lines
    assert not [name for name in whole if name.endswith(".part")]
    changed = tmp_path / "made2"
    shutil.copytree(made, changed)
    make(binary, changed, halo3, "halo3", ["guardian"], build="build 2")
    server.cut, server.stored = 10, 0
    out = run(binary, "send", *send_arguments(changed, target, halo2, halo3), check=False)
    assert out.returncode == 6
    run(binary, "settle", data / "vitamaps" / "halo3" / "guardian")
    assert {k: v for k, v in tree(vita).items() if not k.endswith((".dpatch", ".part"))} == whole, "a cut update changed a level"
    run(binary, "send", *send_arguments(changed, target, halo2, halo3))
    run(binary, "settle", data / "vitamaps" / "halo3" / "guardian")
    assert (data / "vitamaps/halo3/guardian/guardian.h3level").read_bytes() == \
        (changed / "vitamaps/halo3/guardian/guardian.h3level").read_bytes()
    server.close()
    # a server that cannot rename gets its files under their own names
    plain = vita_card(tmp_path / "plain")
    server = Server(plain, no_rename=True)
    run(binary, "send", *send_arguments(made, f"wifi:127.0.0.1:{server.port}", halo2, halo3))
    assert (plain / "data/warthog-vita/maps_halo2_xbox/lockout.map").read_bytes() == (halo2 / "lockout.map").read_bytes()
    server.close()
    # a card: stopped before anything is written, then a level's new file left cut short beside the old one
    card = vita_card(tmp_path / "card")
    out = run(binary, "send", *send_arguments(made, f"card:{card}", halo2, halo3), env={"VW_TEST_STOP_NOW": "1"}, check=False)
    assert out.returncode == 6 and not (card / "data" / "warthog-vita").exists()
    run(binary, "send", *send_arguments(made, f"card:{card}", halo2, halo3))
    good = tree(card)
    folder = card / "data/warthog-vita/vitamaps/halo3/guardian"
    target_file = changed / "vitamaps/halo3/guardian/guardian.h3level"
    (folder / "guardian.h3level.dpatch").write_bytes(target_file.read_bytes()[:5000])     # (a patch cut short)
    shutil.copy(changed / "vitamaps/halo3/guardian/delta.idx", folder / "delta.idx.next")
    run(binary, "settle", folder, check=False)
    assert tree(card) == good, "a cut patch changed the card's level"
    run(binary, "send", *send_arguments(changed, f"card:{card}", halo2, halo3))
    assert (folder / "guardian.h3level").read_bytes() == target_file.read_bytes()


def test_nothing_is_written_outside_warthogs_folder(tmp_path):
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    made = tmp_path / "made"
    make(binary, made, halo2, "halo2", ["lockout"])
    # a level whose name tries to leave the folder is not a file the page writes
    card = vita_card(tmp_path / "card")
    before = tree(card)
    out = run(binary, "send", made, f"card:{card}", "data/warthog-vita", f"1=xbox={halo2}", "halo2:../../../app/PCSE00001/eboot",
              check=False)
    assert {k: v for k, v in tree(card).items() if not k.startswith("data/warthog-vita/")} == \
        {k: v for k, v in before.items() if not k.startswith("data/warthog-vita/")}, out.stdout


def flow(binary, data_root, steps, env=None):
    environment = {"VW_TEST_MAKER": f"{sys.executable} {_built['maker']} {binary}", "HOME": str(data_root / "home")}
    environment.update(env or {})
    return run(binary, "flow", data_root, *steps, env=environment)


def test_the_screens_first_run_then_update(tmp_path):
    """NEXT all the way with a card, every screen's first row the one a player wants; then a later run opens on
    UPDATE, and after a new build shows only the levels it changed"""
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    root = tmp_path / "root"
    mcc_install(root / "home" / ".local/share/Steam", games=("halo2", "halo3odst"))
    card = vita_card(tmp_path / "VITA CARD")
    stick = tmp_path / "PHOTOS"
    (stick / "DCIM").mkdir(parents=True)
    untouched = tree(card)
    package = tmp_path / "warthog.vpk"
    package.write_bytes(b"PK" + bytes(3000))
    env = {"VW_TEST_APP_SOURCES": f"{halo3}", "HALO_VITA_WIZARD_DRIVES": f"{stick};{card}", "VW_TEST_PACKAGE": str(package)}
    steps = ["show", "first", "show", "first", "show", "first", "show", "tick", "show", "first", "show", "first", "show",
             "first", "show", "first", "show"]
    seen = screens(flow(binary, root, steps, env).stdout)
    order = [screen["screen"] for screen in seen]
    # games (asked), games (found), levels, [make passes], way, card (asked), card (found), plan, done
    assert order[:3] == [0, 1, 3], order
    assert "May Setup look" in seen[0]["text"] and seen[0]["first"].startswith("YES, LOOK FOR IT")
    assert seen[0]["heading"] == "VITA GUIDE, STEP 1 OF 6: YOUR GAMES"
    games = "\n".join(seen[1]["rows"])
    assert "HALO 2 | From Steam" in games and "HALO 3 | Already in Chupathingy" in games and "COMBAT EVOLVED | Not found" in games
    assert "ODST" in seen[1]["text"] and seen[1]["first"].startswith("NEXT")
    levels = "\n".join(seen[2]["rows"])
    assert "LOCKOUT | [x]" in levels and "03A_OLDMOMBASA | [ ]" in levels and "GUARDIAN | [x]" in levels
    assert seen[2]["first"].startswith("NEXT | 4 ticked")
    assert seen[3]["screen"] == 4 and "Level" in seen[3]["bar"] and seen[3]["rows"][1].startswith("STOP")
    rest = [screen["screen"] for screen in seen[4:]]
    assert rest == [5, 6, 7, 15, 17], rest
    assert seen[4]["first"].startswith("USB CABLE")
    assert "May Setup look for your Vita on this PC" in seen[5]["text"]
    assert "VITA CARD" in seen[6]["text"] and "PHOTOS" not in str(seen[6]) and "isn't on it yet" in seen[6]["text"]
    plan = seen[7]
    assert "4 new levels" in plan["text"] and "Warthog's install file" in plan["text"] and plan["first"].startswith("SEND NOW")
    assert "Halo 3's sounds" in plan["text"] and any(row.startswith("HALO 3 SOUNDS | New, ") for row in plan["rows"]), plan
    done = seen[8]
    assert done["heading"] == "VITA GUIDE, STEP 6 OF 6: DONE" and "1. Tell this PC" in done["text"] and "warthog-vita, then install" in done["text"]
    data = card / "data" / "warthog-vita"
    assert (data / "vitamaps/halo2/lockout/lockout.map").is_file() and (data / "vitamaps/halo3/chill/chill.h3level").is_file()
    assert (data / "maps_halo2_mcc/lockout.map").is_file() and (data / "maps_halo3_xbox360/guardian.map").is_file()
    assert (data / "vitamaps/halo3/sounds/shared.h3sound").read_bytes() == \
        (root / "warthog-vita-maps/vitamaps/halo3/sounds/shared.h3sound").read_bytes()
    assert tree(card, "data/warthog-vita/") == untouched
    assert not (stick / "data").exists()
    memory = (root / "vita-setup.txt").read_text()
    assert "done 1" in memory and "steam_ok 1" in memory and "drives_ok 1" in memory and "way cable" in memory

    # a later run, nothing changed: UPDATE, straight to the card's question, nothing to send
    seen = screens(flow(binary, root, ["show", "first", "tick", "show", "first", "show", "first", "show"], env).stdout)
    assert seen[0]["screen"] == 18 and "Nothing changed on this PC" in seen[0]["text"] and seen[0]["first"].startswith("UPDATE MY VITA")
    assert [screen["screen"] for screen in seen[1:]] == [7, 15, 17], seen
    assert "already has everything" in seen[2]["text"]

    # a new build: the levels are made again and only their changes are sent
    env["VW_TEST_BUILD"] = "build 2"
    seen = screens(flow(binary, root, ["show", "first", "tick", "show", "first", "show", "first", "show"], env).stdout)
    assert "4 of your levels need making again" in seen[0]["text"]
    assert seen[2]["screen"] == 15 and "4 changed levels" in seen[2]["text"] and "new level" not in seen[2]["text"]
    assert "sounds" not in seen[2]["text"] and not any("SOUNDS" in row for row in seen[2]["rows"]), "unchanged sounds listed"
    assert "install file" not in seen[2]["text"] and "files" not in seen[2]["text"].split("Only what changed")[1]
    assert seen[2]["heading"] == "VITA GUIDE, STEP 3 OF 4: SEND"
    for level in ("halo2/lockout/lockout.map", "halo3/guardian/guardian.h3level"):
        assert (data / "vitamaps" / level).read_bytes() == (root / "warthog-vita-maps/vitamaps" / level).read_bytes()
    assert tree(card, "data/warthog-vita/") == untouched


def test_the_screens_wifi_other_options_and_back(tmp_path):
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    root = tmp_path / "root"
    (root / "home").mkdir(parents=True)
    vita = vita_card(tmp_path / "vita", app=True)
    server = Server(vita)
    env = {"HALO_VITA_WIZARD_FIND": f"127.0.0.1:{server.port}"}
    # no Steam: the player says no and picks their Xbox files, one folder at a time
    steps = ["press:NO, I'LL SHOW", "show", "press:MY DISC COPY IS A FOLDER", "pick:" + str(tmp_path / "home"), "show",
             "press:MY DISC COPY IS A FOLDER", "pick:" + str(halo2), "show", "press:OTHER OPTIONS", "press:MY DISC COPY IS A FOLDER",
             "pick:" + str(halo3), "show", "back", "show"]
    seen = screens(flow(binary, root, steps, env).stdout)
    assert seen[0]["screen"] == 2 and len(seen[0]["rows"]) == 5
    assert seen[1]["screen"] == 2 and "No Halo levels in that folder" in seen[1]["status"]
    assert seen[2]["screen"] == 1 and "Added: Halo 2." in seen[2]["status"] and "HALO 2 | The copy you picked" in "\n".join(seen[2]["rows"])
    assert "HALO 3 | The copy you picked" in "\n".join(seen[3]["rows"])
    assert seen[4]["screen"] == 0, "BACK from the found games is the first question"
    assert "steam_asked 1" in (root / "vita-setup.txt").read_text() and "steam_ok" not in (root / "vita-setup.txt").read_text()
    # NEXT with no level ticked is refused in plain words
    steps = ["press:NEXT", "press:LOCKOUT", "press:MIDSHIP", "press:GUARDIAN", "press:CHILL", "press:NEXT", "show",
             "press:LOCKOUT", "press:NEXT", "tick", "press:WI-FI", "show", "first", "tick1", "show", "first", "tick1", "show",
             "first", "tick1", "show"]
    seen = screens(flow(binary, root, steps, env).stdout)
    assert seen[0]["screen"] == 3 and seen[0]["status"] == "Tick at least one level first."
    assert seen[1]["screen"] == 9 and "open VitaShell and press SELECT" in seen[1]["text"]
    assert seen[2]["screen"] == 11 and "found a Vita at 127.0.0.1" in seen[2]["text"] and "already on it" in seen[2]["text"]
    assert seen[3]["screen"] == 15 and "1 new level" in seen[3]["text"] and "install file" not in seen[3]["text"]
    assert seen[4]["screen"] == 17 and "Press Circle" in seen[4]["text"] and "First time only" not in seen[4]["text"]
    assert (vita / "data/warthog-vita/vitamaps/halo2/lockout/delta.idx.next").is_file()
    assert "address 127.0.0.1" in (root / "vita-setup.txt").read_text()
    server.close()


def test_each_error_says_what_to_do(tmp_path):
    binary = tool(tmp_path)
    halo2, halo3 = sources_and_levels(tmp_path)
    root = tmp_path / "root"
    (root / "home").mkdir(parents=True)
    env = {"VW_TEST_APP_SOURCES": f"{halo2};{halo3}", "HALO_VITA_WIZARD_DRIVES": str(tmp_path / "no drive"),
           "HALO_VITA_WIZARD_FIND": "127.0.0.1:9"}
    to_levels = ["press:NO, I'LL SHOW", "back", "press:NEXT"]
    roots = []

    def last(steps, more=None):
        # (each from a data folder of its own: nothing made or remembered by the one before)
        roots.append(tmp_path / f"root{len(roots)}")
        (roots[-1] / "home").mkdir(parents=True)
        return screens(flow(binary, roots[-1], to_levels + steps + ["show"], dict(env, **(more or {}))).stdout)[-1]

    # no games at all
    empty = tmp_path / "empty"
    (empty / "home").mkdir(parents=True)
    seen = screens(flow(binary, empty, ["first", "show", "press:NEXT", "show"]).stdout)
    assert "didn't find any Halo games" in seen[0]["text"] and seen[0]["first"].startswith("OTHER OPTIONS")
    assert seen[1]["screen"] == 1 and "needs at least one game" in seen[1]["status"]
    # a level that cannot be made: which, why, TRY AGAIN, or go on without it
    error = last(["press:NEXT", "tick"], {"VW_TEST_FAIL": "guardian"})
    assert error["screen"] == 19 and "1 of your levels could not be made" in error["text"] and "Guardian" in error["text"]
    assert error["first"].startswith("TRY AGAIN") and any(row.startswith("GO ON WITHOUT THEM") for row in error["rows"])
    assert error["heading"] == "VITA GUIDE, STEP 3 OF 6: MAKE THE LEVELS"
    # the maker dying is a failed level, not a hang
    error = last(["press:NEXT", "tick"], {"VW_TEST_DIE": "chill"})
    assert error["screen"] == 19 and "could not be made" in error["text"]
    # the first Halo missing
    error = last(["press:NEXT", "tick"], {"VW_TEST_NO_KIT": "1"})
    assert error["screen"] == 19 and "first Halo" in error["text"] and "ADD MAPS FROM A FILE" in error["text"]
    # (made now: on to the Vita) no card in the PC
    made = ["press:NEXT", "tick"]
    error = last(made + ["press:MEMORY CARD", "first"])
    assert error["screen"] == 19 and "didn't find a Vita memory card" in error["text"] and "TRY AGAIN" in error["text"]
    assert error["first"].startswith("TRY AGAIN") and any(row.startswith("OTHER OPTIONS") for row in error["rows"])
    # a folder picked that is no card
    error = last(made + ["press:MEMORY CARD", "press:OTHER OPTIONS", "press:PICK THE CARD MYSELF", "pick:" + str(halo2)])
    assert error["screen"] == 19 and "doesn't look like a Vita memory card" in error["text"]
    # no Vita on the Wi-Fi; no answer at a typed address
    error = last(made + ["press:WI-FI", "first", "tick1"])
    assert error["screen"] == 19 and "didn't find a Vita on your Wi-Fi" in error["text"]
    typed = last(made + ["press:WI-FI", "press:OTHER OPTIONS", "press:TYPE THE ADDRESS", "type:<<<<<<<<<<<<<<<<127.0.0.1"])
    assert typed["screen"] == 12 and "ADDRESS | 127.0.0.1_" in typed["rows"][0]
    # the card has no room
    card = vita_card(tmp_path / "card")
    full = dict(env, HALO_VITA_WIZARD_DRIVES=str(card))
    # the card pulled out between the question and the send; a Vita that drops the connection
    gone = last(made + ["press:MEMORY CARD", "first"], full)
    assert gone["screen"] == 7
    vita = vita_card(tmp_path / "vita", app=True)
    server = Server(vita, cut=30000)
    error = last(made + ["press:WI-FI", "first", "tick1", "first", "tick1", "first", "tick1"],
                 dict(env, HALO_VITA_WIZARD_FIND=f"127.0.0.1:{server.port}"))
    assert error["screen"] == 19 and "connection to your Vita was lost" in error["text"] and "Nothing on the Vita was damaged" in error["text"]
    assert "TRY AGAIN" in error["text"] and error["first"].startswith("TRY AGAIN")
    # the next go sends the rest
    # (the page opened again after the cut: the games it knows, the levels made; then the send of the rest)
    again = screens(flow(binary, roots[-1], ["press:NEXT", "press:NEXT", "tick", "press:WI-FI", "first", "first", "show", "first",
                                             "show"], dict(env, HALO_VITA_WIZARD_FIND=f"127.0.0.1:{server.port}")).stdout)
    assert "Size:" in again[0]["text"]
    assert again[-1]["screen"] == 17, again[-1]
    server.close()


if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "serve":
        options = sys.argv[4:]

        def option(name, default=0):
            return int(options[options.index(name) + 1]) if name in options else default

        served = Server(sys.argv[2], int(sys.argv[3]), rate=option("--rate"), cut=option("--cut"), no_rename="--no-rename" in options)
        print(f"serving {sys.argv[2]} as a Vita's file server on 127.0.0.1:{served.port}", flush=True)
        while True:
            time.sleep(3600)
    sys.exit(subprocess.call([sys.executable, "-m", "pytest", "-q", __file__]))
