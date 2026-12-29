/*
VITA_WIZARD_FLOW.C

Setup's Vita page (vita_wizard.h): its screens. One thing is asked on each;
NEXT (or the answer the page would give) is the row picked when a screen
opens, so a player can press the same button all the way through; what the
page can find by itself it finds, once the player has said it may look, and
the other ways are behind OTHER OPTIONS. Anything that goes wrong is a
screen of its own: what happened, the one thing to do, TRY AGAIN.

No window here: the page (vita_wizard_page.c) shows a view's rows and hands
back what was pressed; a test does the same with no page at all. Work that
takes time (the search for the Vita, the look at what it has, the send) runs
on the jobs' other thread and the maker is the jobs' process; this file only
starts them and reads how far they are.

What is remembered between runs (vita-setup.txt): the two yeses (Steam, the
drives), where each game is read from, the levels ticked, the build each
level was made by, card or Wi-Fi and the Vita's address, and that a first
run finished: after that the page opens on UPDATE.
*/

#include "vita_wizard.h"

/* (no Setup on Android or iOS, launcher.h: nothing there asks for the page) */
#if (defined(HALO_HALO2) && !defined(HALO_ANDROID)) || defined(VITA_WIZARD_TEST)

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);

enum
{
	_level_idle,
	_level_waiting,
	_level_making,
	_level_made,
	_level_failed
};

enum
{
	_work_none,
	_work_find,
	_work_probe,
	_work_plan,
	_work_send
};

enum
{
	_way_card,
	_way_wifi
};

/* the steps a heading counts: a first run's, and a later run's (which starts at the make). A step added to the
guide goes into heading() and these */
enum
{
	STEPS_FIRST = 6,
	STEPS_UPDATE = 4
};

/* (a guess until a level has been made this run: the source map's bytes a second of making takes in) */
#define MAKE_BYTES_A_SECOND (2.5 * 1024.0 * 1024.0)
/* (the Vita's Wi-Fi, and a card reader, in bytes a second: for the time a send is said to take) */
#define WIFI_BYTES_A_SECOND (1.5 * 1024.0 * 1024.0)
#define CARD_BYTES_A_SECOND (12.0 * 1024.0 * 1024.0)

struct vw_flow
{
	struct vw_jobs jobs;
	char data_root[VW_PATH];
	struct vw_memory memory;
	int screen, stack[24], depth;
	int update;

	struct vw_source sources[VW_MAXIMUM_SOURCES];
	int source_count, chosen[VW_GAME_COUNT], odst, steam_ok;
	char picked[8][VW_PATH];
	int picked_count;

	struct vw_level levels[VW_MAXIMUM_LEVELS];
	int level_count, halo1_ticked;
	int state[VW_MAXIMUM_LEVELS], percent[VW_MAXIMUM_LEVELS];
	char failed_why[VW_MAXIMUM_LEVELS][160];
	int make_game, make_total, make_done;
	double make_started, make_bytes_done, make_bytes_total;
	int make_stopped;

	/* (cable: the card is the Vita's own, on its USB cable: the same drive, other words on the way to it) */
	int way, cable;
	struct vw_card cards[VW_MAXIMUM_CARDS];
	int card_count, card;
	struct vw_vita vitas[4];
	int vita_count;
	struct vw_vita vita;
	char address[VW_NAME];

	int work;
	volatile int work_finished;
	int work_ok;
	char work_why[VW_WHY];
	volatile int stop;
	struct vw_job job;
	struct vw_plan plan;
	struct vw_target target;
	int target_open;
	struct vw_send_progress progress;
	double send_started;
	int package;

	char error_what[480], error_do[400];
	int error_retry, error_other, error_skip, error_from;
	char status[256];
	int status_good;
};

/* ---------- small things */

static void status(struct vw_flow *flow, int good, const char *format, ...)
{
	va_list list;

	va_start(list, format);
	vsnprintf(flow->status, sizeof(flow->status), format, list);
	va_end(list);
	flow->status_good = good;
}

static void upper(char *text)
{
	for (; *text; text++)
		*text = (char)toupper((unsigned char)*text);
}

static int remembered(const struct vw_flow *flow, const char *key)
{
	char value[16];

	return vw_memory_get(&flow->memory, key, value, sizeof(value))[0] == '1';
}

static void remember(struct vw_flow *flow, const char *key, const char *value)
{
	vw_memory_set(&flow->memory, key, value);
	vw_memory_write(&flow->memory);
}

/* a screen that only shows work going on: never one to come back to */
static int passing(int screen)
{
	return screen == VW_SCREEN_MAKE || screen == VW_SCREEN_WIFI_LOOKING || screen == VW_SCREEN_CHECKING ||
		screen == VW_SCREEN_SEND || screen == VW_SCREEN_ERROR;
}

static void go(struct vw_flow *flow, int screen)
{
	if (!passing(flow->screen) && flow->screen != screen && flow->depth < (int)(sizeof(flow->stack) / sizeof(*flow->stack)))
		flow->stack[flow->depth++] = flow->screen;
	flow->screen = screen;
	flow->status[0] = 0;
}

static void fail(struct vw_flow *flow, int retry, int other, const char *what, const char *what_to_do)
{
	snprintf(flow->error_what, sizeof(flow->error_what), "%s", what);
	snprintf(flow->error_do, sizeof(flow->error_do), "%s", what_to_do);
	flow->error_retry = retry;
	flow->error_other = other;
	flow->error_skip = 0;
	if (flow->screen != VW_SCREEN_ERROR)
		flow->error_from = flow->screen;
	platform_log("vita wizard: shown: %s", what);
	go(flow, VW_SCREEN_ERROR);
}

static const char *level_title(const struct vw_level *level)
{
	return level->shown[0] ? level->shown : level->name;
}

/* ---------- step 1: the games */

static void source_add(struct vw_flow *flow, const struct vw_source *source)
{
	int index;

	for (index = 0; index < flow->source_count; index++)
	{
		if (!strcmp(flow->sources[index].folder, source->folder))
			return;
	}
	if (flow->source_count < VW_MAXIMUM_SOURCES)
		flow->sources[flow->source_count++] = *source;
}

static void folder_add(struct vw_flow *flow, const char *folder, int from)
{
	struct vw_source found[4];
	char why[VW_WHY];
	int count = vw_folder_sources(folder, from, found, 4, why, sizeof(why)), index;

	for (index = 0; index < count; index++)
		source_add(flow, &found[index]);
}

/* how well a source serves: one the Vita plays as it is (the Xbox's, the Xbox 360's) before MCC's, a whole one
before one with files missing */
static int source_score(const struct vw_source *source)
{
	return (source->missing[0] ? 0 : 4) + (source->set != VW_SET_MCC ? 2 : 0) + (source->from == VW_FROM_PICKED ? 1 : 0);
}

static void sources_gather(struct vw_flow *flow)
{
	struct vw_source *own = malloc(sizeof(*own) * VW_MAXIMUM_SOURCES);
	char (*roots)[VW_PATH] = malloc(sizeof(*roots) * VW_MAXIMUM_ROOTS);
	char (*installs)[VW_PATH] = malloc(sizeof(*installs) * VW_MAXIMUM_ROOTS);
	char key[32], value[VW_PATH + 32];
	int count, index, game;

	flow->source_count = 0;
	flow->odst = 0;
	count = own ? vw_app_sources(own, VW_MAXIMUM_SOURCES) : 0;
	for (index = 0; index < count; index++)
		source_add(flow, &own[index]);
	for (index = 0; index < flow->picked_count; index++)
		folder_add(flow, flow->picked[index], VW_FROM_PICKED);
	if (flow->steam_ok && roots && installs)
	{
		int install_count = 0, root_count;

		/* (the app's own finder first: the Steam folder of its settings, the registry's, the usual ones) */
		while (install_count < VW_MAXIMUM_ROOTS && vw_app_mcc_install(install_count, installs[install_count], VW_PATH))
			install_count++;
		root_count = vw_os_steam_roots(roots, VW_MAXIMUM_ROOTS);
		install_count += vw_steam_mcc_installs(roots, root_count, installs + install_count, VW_MAXIMUM_ROOTS - install_count);
		for (index = 0; index < install_count; index++)
		{
			folder_add(flow, installs[index], VW_FROM_STEAM);
			flow->odst |= vw_install_has_odst(installs[index]);
		}
	}
	free(own);
	free(roots);
	free(installs);
	/* (each game's source: the one remembered if it is still there, else the best found) */
	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		flow->chosen[game] = -1;
		snprintf(key, sizeof(key), "source.%d", game);
		vw_memory_get(&flow->memory, key, value, sizeof(value));
		for (index = 0; index < flow->source_count; index++)
		{
			const struct vw_source *source = &flow->sources[index];

			if (source->game != game)
				continue;
			if (value[0] && !strcmp(value, source->folder))
			{
				flow->chosen[game] = index;
				break;
			}
			if (flow->chosen[game] < 0 || source_score(source) > source_score(&flow->sources[flow->chosen[game]]))
				flow->chosen[game] = index;
		}
	}
}

static int game_usable(const struct vw_flow *flow, int game)
{
	return flow->chosen[game] >= 0 && !flow->sources[flow->chosen[game]].missing[0];
}

static int games_usable(const struct vw_flow *flow)
{
	return game_usable(flow, VW_GAME_HALO1) + game_usable(flow, VW_GAME_HALO2) + game_usable(flow, VW_GAME_HALO3);
}

static void sources_remember(struct vw_flow *flow)
{
	char key[32];
	int game, index;

	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		snprintf(key, sizeof(key), "source.%d", game);
		vw_memory_set(&flow->memory, key, flow->chosen[game] >= 0 ? flow->sources[flow->chosen[game]].folder : "");
	}
	vw_memory_forget(&flow->memory, "picked.");
	for (index = 0; index < flow->picked_count; index++)
	{
		snprintf(key, sizeof(key), "picked.%d", index);
		vw_memory_set(&flow->memory, key, flow->picked[index]);
	}
	vw_memory_write(&flow->memory);
}

/* ---------- step 2: the levels */

static void level_key(const struct vw_level *level, const char *what, char *key, int size)
{
	snprintf(key, (size_t)size, "%s.%s/%s", what, vw_game_title(level->game), level->name);
}

static void levels_gather(struct vw_flow *flow)
{
	char key[VW_NAME + 32], value[VW_PATH];
	int game, index;

	flow->level_count = 0;
	for (game = VW_GAME_HALO2; game < VW_GAME_COUNT; game++)
	{
		const struct vw_source *source;
		int first = flow->level_count, count;

		if (!game_usable(flow, game))
			continue;
		source = &flow->sources[flow->chosen[game]];
		count = vw_source_levels(source, flow->levels + first, VW_MAXIMUM_LEVELS - first);
		for (index = first; index < first + count; index++)
		{
			struct vw_level *level = &flow->levels[index];

			vw_app_level_name(source, level->name, level->shown, sizeof(level->shown));
			level_key(level, "level", key, sizeof(key));
			vw_memory_get(&flow->memory, key, value, sizeof(value));
			level->ticked = value[0] ? value[0] == '1' : !level->mission;
			flow->state[index] = _level_idle;
			flow->percent[index] = 0;
			flow->failed_why[index][0] = 0;
		}
		flow->level_count += count;
	}
	vw_memory_get(&flow->memory, "halo1", value, sizeof(value));
	flow->halo1_ticked = game_usable(flow, VW_GAME_HALO1) && (!value[0] || value[0] == '1');
}

static void levels_remember(struct vw_flow *flow)
{
	char key[VW_NAME + 32];
	int index;

	for (index = 0; index < flow->level_count; index++)
	{
		level_key(&flow->levels[index], "level", key, sizeof(key));
		vw_memory_set(&flow->memory, key, flow->levels[index].ticked ? "1" : "0");
	}
	vw_memory_set(&flow->memory, "halo1", flow->halo1_ticked ? "1" : "0");
	vw_memory_write(&flow->memory);
}

/* what a made level is marked with: the build that made it and the map it was made from */
static void level_mark(const struct vw_flow *flow, const struct vw_level *level, char *mark, int size)
{
	const struct vw_source *source = &flow->sources[flow->chosen[level->game]];

	snprintf(mark, (size_t)size, "%s|%s|%llu", flow->jobs.build ? flow->jobs.build : "", vw_set_word(source->set), level->bytes);
}

/* whether a level's made files are this build's, of this map */
static int level_current(const struct vw_flow *flow, const struct vw_level *level)
{
	char key[VW_NAME + 32], value[VW_PATH], mark[VW_PATH], path[VW_PATH];

	level_key(level, "made", key, sizeof(key));
	vw_memory_get(&flow->memory, key, value, sizeof(value));
	level_mark(flow, level, mark, sizeof(mark));
	snprintf(path, sizeof(path), "%s/" VW_MADE_FOLDER "/vitamaps/%s/%s/delta.idx", flow->data_root, vw_game_title(level->game),
		level->name);
	return value[0] && !strcmp(value, mark) && vw_is_file(path);
}

static int levels_ticked(const struct vw_flow *flow, unsigned long long *bytes, int *to_make, double *make_seconds)
{
	int count = 0, index;

	if (bytes)
		*bytes = 0;
	if (to_make)
		*to_make = 0;
	if (make_seconds)
		*make_seconds = 0.0;
	for (index = 0; index < flow->level_count; index++)
	{
		if (!flow->levels[index].ticked)
			continue;
		count++;
		if (bytes)
			*bytes += flow->levels[index].bytes;
		if (!level_current(flow, &flow->levels[index]))
		{
			if (to_make)
				++*to_make;
			if (make_seconds)
				*make_seconds += (double)flow->levels[index].bytes / MAKE_BYTES_A_SECOND + 4.0;
		}
	}
	return count;
}

/* ---------- step 3: the make */

static void after_make(struct vw_flow *flow);

/* the next game's maker started: 1 started, 0 none left, -1 it could not be */
static int make_next(struct vw_flow *flow)
{
	static char named[VW_MAXIMUM_LEVELS][VW_NAME + 8];
	const char *levels[VW_MAXIMUM_LEVELS], *environment[4];
	char folder[VW_PATH], files[VW_PATH + 32], menus[64], made[VW_PATH];
	int game, index, count;

	for (game = VW_GAME_HALO2; game < VW_GAME_COUNT; game++)
	{
		const struct vw_source *source;

		count = 0;
		for (index = 0; index < flow->level_count; index++)
		{
			if (flow->levels[index].game == game && flow->state[index] == _level_waiting)
			{
				snprintf(named[count], sizeof(named[0]), "%s:%s", vw_game_title(game), flow->levels[index].name);
				levels[count] = named[count];
				count++;
			}
		}
		if (!count)
			continue;
		source = &flow->sources[flow->chosen[game]];
		snprintf(folder, sizeof(folder), "%s", source->folder);
		snprintf(files, sizeof(files), "HALO_FILES_FOLDER_HALO%d=%s", game == VW_GAME_HALO2 ? 2 : 3, folder);
		snprintf(menus, sizeof(menus), "HALO_PACK_MENUS=halo%d_%s", game == VW_GAME_HALO2 ? 2 : 3, vw_set_word(source->set));
		environment[0] = files;
		environment[1] = menus;
		environment[2] = NULL;
		snprintf(made, sizeof(made), "%s/" VW_MADE_FOLDER, flow->data_root);
		flow->make_game = game;
		if (!flow->jobs.make_start(flow->jobs.context, made, levels, count, environment))
			return -1;
		return 1;
	}
	return 0;
}

static void make_begin(struct vw_flow *flow, int only_failed)
{
	int index, needs_kit = 0, started;

	flow->make_total = flow->make_done = 0;
	flow->make_bytes_done = flow->make_bytes_total = 0.0;
	flow->make_stopped = 0;
	for (index = 0; index < flow->level_count; index++)
	{
		int wanted = flow->levels[index].ticked && (only_failed ? flow->state[index] == _level_failed :
			!level_current(flow, &flow->levels[index]));

		if (flow->levels[index].ticked && !wanted && flow->state[index] != _level_failed)
			flow->state[index] = _level_made;
		if (!wanted)
			continue;
		flow->state[index] = _level_waiting;
		flow->percent[index] = 0;
		flow->failed_why[index][0] = 0;
		flow->make_total++;
		flow->make_bytes_total += (double)flow->levels[index].bytes;
		needs_kit = 1;
	}
	if (!flow->make_total)
	{
		after_make(flow);
		return;
	}
	if (needs_kit && flow->jobs.kit_ready && !flow->jobs.kit_ready(flow->jobs.context))
	{
		fail(flow, VW_ACT_NEXT, 0, vw_text(VW_TEXT_KIT_MISSING), vw_text(VW_TEXT_KIT_MISSING_DO));
		return;
	}
	flow->make_started = flow->jobs.seconds(flow->jobs.context);
	started = make_next(flow);
	if (started < 0)
		fail(flow, VW_ACT_NEXT, 0, vw_text(VW_TEXT_MAKE_NO_START), vw_text(VW_TEXT_MAKE_NO_START_DO));
	else
		go(flow, VW_SCREEN_MAKE);
}

/* a line of the maker's: "level 2/5 halo3/guardian: 40%", "...: done (71 MB, 19 s)", "...: failed: <why>" */
static void make_line(struct vw_flow *flow, const char *line)
{
	char title[16], name[VW_NAME], key[VW_NAME + 32], mark[VW_PATH];
	const char *rest;
	int which, of, index, used = 0;

	if (sscanf(line, "level %d/%d %15[^/]/%63[^:]:%n", &which, &of, title, name, &used) < 4 || !used)
		return;
	rest = line + used;
	while (*rest == ' ')
		rest++;
	for (index = 0; index < flow->level_count; index++)
	{
		struct vw_level *level = &flow->levels[index];

		if (strcmp(vw_game_title(level->game), title) || strcmp(level->name, name))
			continue;
		if (!strncmp(rest, "done", 4))
		{
			if (flow->state[index] != _level_made)
			{
				flow->make_done++;
				flow->make_bytes_done += (double)level->bytes;
			}
			flow->state[index] = _level_made;
			flow->percent[index] = 100;
			level_key(level, "made", key, sizeof(key));
			level_mark(flow, level, mark, sizeof(mark));
			remember(flow, key, mark);
		}
		else if (!strncmp(rest, "failed:", 7))
		{
			flow->state[index] = _level_failed;
			snprintf(flow->failed_why[index], sizeof(flow->failed_why[index]), "%s", rest + 7 + (rest[7] == ' '));
		}
		else
		{
			flow->state[index] = _level_making;
			flow->percent[index] = atoi(rest);
		}
	}
}

static void make_failed_screen(struct vw_flow *flow)
{
	char list[320] = "", what[480];
	int index, failed = 0;

	for (index = 0; index < flow->level_count; index++)
	{
		if (flow->state[index] != _level_failed)
			continue;
		failed++;
		platform_log("vita wizard: %s could not be made: %s", flow->levels[index].name,
			flow->failed_why[index][0] ? flow->failed_why[index] : "the maker stopped early");
		if (failed <= 6)
			snprintf(list + strlen(list), sizeof(list) - strlen(list), "%s%s", failed > 1 ? ", " : "", level_title(&flow->levels[index]));
	}
	snprintf(what, sizeof(what), vw_text(VW_TEXT_MAKE_FAILED), failed, list);
	fail(flow, VW_ACT_RETRY, 0, what, vw_text(VW_TEXT_MAKE_FAILED_DO));
	flow->error_skip = 1;
}

static void make_tick(struct vw_flow *flow)
{
	char line[512];
	int exit_status = 0, index, failed = 0, started;

	while (flow->jobs.make_line(flow->jobs.context, line, sizeof(line)))
		make_line(flow, line);
	if (flow->jobs.make_running(flow->jobs.context, &exit_status))
		return;
	while (flow->jobs.make_line(flow->jobs.context, line, sizeof(line)))
		make_line(flow, line);
	/* (this game's levels the maker did not finish) */
	for (index = 0; index < flow->level_count; index++)
	{
		if (flow->levels[index].game == flow->make_game &&
			(flow->state[index] == _level_waiting || flow->state[index] == _level_making))
		{
			flow->state[index] = flow->make_stopped ? _level_idle : _level_failed;
		}
	}
	if (flow->make_stopped)
	{
		for (index = 0; index < flow->level_count; index++)
		{
			if (flow->state[index] == _level_waiting)
				flow->state[index] = _level_idle;
		}
		return;
	}
	started = make_next(flow);
	if (started > 0)
		return;
	for (index = 0; index < flow->level_count; index++)
		failed += flow->state[index] == _level_failed;
	if (started < 0)
		fail(flow, VW_ACT_NEXT, 0, vw_text(VW_TEXT_MAKE_NO_START), vw_text(VW_TEXT_MAKE_NO_START_DO));
	else if (failed)
		make_failed_screen(flow);
	else
		after_make(flow);
}

/* ---------- step 4: the Vita */

static void work_start(struct vw_flow *flow, int work, void (*proc)(void *));

static void cards_look(struct vw_flow *flow)
{
	char (*roots)[VW_PATH] = malloc(sizeof(*roots) * 32);
	char (*labels)[VW_NAME] = malloc(sizeof(*labels) * 32);
	const char *named = getenv("HALO_VITA_WIZARD_DRIVES");
	int count = 0, index;

	flow->card_count = 0;
	if (!roots || !labels)
	{
		free(roots);
		free(labels);
		return;
	}
	if (named && named[0])
	{
		/* (a test's drives: folders, ';' between) */
		while (*named && count < 32)
		{
			int length = (int)strcspn(named, ";");
			const char *name;

			snprintf(roots[count], VW_PATH, "%.*s", length, named);
			name = strrchr(roots[count], '/');
			snprintf(labels[count], VW_NAME, "%s", name ? name + 1 : roots[count]);
			count++;
			named += length + (named[length] == ';');
		}
	}
	else
		count = vw_os_drives(roots, labels, 32);
	for (index = 0; index < count && flow->card_count < VW_MAXIMUM_CARDS; index++)
	{
		struct vw_card *card = &flow->cards[flow->card_count];

		if (vw_card_check(roots[index], card))
		{
			snprintf(card->label, sizeof(card->label), "%s", labels[index]);
			flow->card_count++;
		}
		else
			platform_log("vita wizard: the drive %s is not a Vita's card: not offered", roots[index]);
	}
	free(roots);
	free(labels);
	if (flow->card_count)
		go(flow, VW_SCREEN_CARD);
	else
		fail(flow, VW_ACT_LOOK_AGAIN, 1, vw_text(VW_TEXT_CARD_NONE), vw_text(VW_TEXT_CARD_NONE_DO));
}

static void work_find(void *argument)
{
	struct vw_flow *flow = argument;

	flow->vita_count = vw_net_find(flow->vitas, 4, &flow->stop);
	flow->work_ok = flow->vita_count > 0;
	flow->work_finished = 1;
}

static void work_probe(void *argument)
{
	struct vw_flow *flow = argument;

	flow->work_ok = vw_net_probe(flow->address, VW_VITA_PORT, &flow->vita, flow->work_why, sizeof(flow->work_why));
	flow->work_finished = 1;
}

static void wifi_look(struct vw_flow *flow)
{
	go(flow, VW_SCREEN_WIFI_LOOKING);
	work_start(flow, _work_find, work_find);
}

static void find_begin(struct vw_flow *flow)
{
	if (flow->way == _way_wifi)
	{
		/* (a later run: the address of last time, asked straight away) */
		if (flow->update && flow->address[0])
		{
			go(flow, VW_SCREEN_WIFI_LOOKING);
			work_start(flow, _work_probe, work_probe);
		}
		else
			go(flow, VW_SCREEN_WIFI_ASK);
	}
	else if (flow->update && remembered(flow, "drives_ok"))
		cards_look(flow);
	else
		go(flow, VW_SCREEN_CARD_ASK);
}

static void after_make(struct vw_flow *flow)
{
	if (flow->update)
		find_begin(flow);
	else
		go(flow, VW_SCREEN_WAY);
}

/* ---------- step 5: the plan and the send */

static const char *data_folder(const struct vw_flow *flow)
{
	if (flow->way == _way_card)
		return vw_card_data_folder(&flow->cards[flow->card]);
	return flow->vita.has_dev_app && !flow->vita.has_app ? "data/warthog-vita-dev" : "data/warthog-vita";
}

static void job_build(struct vw_flow *flow)
{
	struct vw_job *job = &flow->job;
	int game, index;

	memset(job, 0, sizeof(*job));
	snprintf(job->made, sizeof(job->made), "%s/" VW_MADE_FOLDER, flow->data_root);
	flow->package = vw_app_package(job->package, sizeof(job->package));
	job->vita_has_app = flow->way == _way_card ? flow->cards[flow->card].has_app || flow->cards[flow->card].has_dev_app :
		flow->vita.has_app || flow->vita.has_dev_app;
	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		if (!game_usable(flow, game))
			continue;
		job->sources[game] = flow->sources[flow->chosen[game]];
		job->has_source[game] = 1;
	}
	if (flow->halo1_ticked && job->has_source[VW_GAME_HALO1])
	{
		job->level_count = vw_source_levels(&job->sources[VW_GAME_HALO1], job->levels, 40);
		for (index = 0; index < job->level_count; index++)
			job->levels[index].ticked = 1;
	}
	for (index = 0; index < flow->level_count && job->level_count < VW_MAXIMUM_JOB_LEVELS; index++)
	{
		/* (the levels made: one that failed is left out, the others go) */
		if (flow->levels[index].ticked && level_current(flow, &flow->levels[index]))
			job->levels[job->level_count++] = flow->levels[index];
	}
}

static void target_close(struct vw_flow *flow)
{
	if (flow->target_open && flow->target.close)
		flow->target.close(&flow->target);
	flow->target_open = 0;
}

static void work_plan(void *argument)
{
	struct vw_flow *flow = argument;

	flow->work_why[0] = 0;
	target_close(flow);
	if (flow->way == _way_card)
	{
		vw_folder_target(&flow->target, flow->cards[flow->card].root, data_folder(flow));
		flow->target_open = 1;
	}
	else
	{
		flow->target_open = vw_net_target(&flow->target, flow->vita.address, flow->vita.port, data_folder(flow));
		if (!flow->target_open)
			snprintf(flow->work_why, sizeof(flow->work_why), "%s", flow->target.why);
	}
	flow->work_ok = flow->target_open && vw_plan_build(&flow->job, &flow->target, &flow->plan, flow->work_why,
		sizeof(flow->work_why));
	flow->work_finished = 1;
}

static void work_send(void *argument)
{
	struct vw_flow *flow = argument;

	flow->work_ok = vw_plan_send(&flow->job, &flow->target, &flow->plan, &flow->progress, flow->work_why, sizeof(flow->work_why));
	flow->work_finished = 1;
}

static void check_begin(struct vw_flow *flow)
{
	job_build(flow);
	go(flow, VW_SCREEN_CHECKING);
	work_start(flow, _work_plan, work_plan);
}

static void send_begin(struct vw_flow *flow)
{
	memset(&flow->progress, 0, sizeof(flow->progress));
	flow->send_started = flow->jobs.seconds(flow->jobs.context);
	go(flow, VW_SCREEN_SEND);
	work_start(flow, _work_send, work_send);
}

static void work_start(struct vw_flow *flow, int work, void (*proc)(void *))
{
	/* (work given up on, a search say, ends within its own waits) */
	flow->jobs.wait(flow->jobs.context);
	flow->work = work;
	flow->work_finished = 0;
	flow->work_ok = 0;
	flow->stop = 0;
	if (!flow->jobs.start(flow->jobs.context, proc, flow))
	{
		flow->work = _work_none;
		fail(flow, VW_ACT_RETRY, 0, vw_text(VW_TEXT_MAKE_NO_START), vw_text(VW_TEXT_MAKE_NO_START_DO));
	}
}

static void finished(struct vw_flow *flow)
{
	remember(flow, "way", flow->way == _way_wifi ? "wifi" : flow->cable ? "cable" : "card");
	if (flow->way == _way_wifi)
		remember(flow, "address", flow->vita.address);
	remember(flow, "done", "1");
	target_close(flow);
	flow->depth = 0;
	flow->screen = VW_SCREEN_DONE;
	flow->status[0] = 0;
}

static void work_tick(struct vw_flow *flow)
{
	char what[480], first[32], second[32];
	int work = flow->work;

	if (work == _work_none || !flow->work_finished || flow->jobs.busy(flow->jobs.context))
		return;
	flow->work = _work_none;
	if (flow->stop && work != _work_send)
		return;
	switch (work)
	{
	case _work_find:
		if (flow->work_ok)
		{
			flow->vita = flow->vitas[0];
			go(flow, VW_SCREEN_WIFI);
		}
		else
			fail(flow, VW_ACT_LOOK_AGAIN, 1, vw_text(VW_TEXT_WIFI_NONE), vw_text(VW_TEXT_WIFI_NONE_DO));
		break;
	case _work_probe:
		if (flow->work_ok)
		{
			snprintf(flow->address, sizeof(flow->address), "%s", flow->vita.address);
			/* (a later run asks before it writes too: the screen that names the Vita) */
			if (flow->update)
				go(flow, VW_SCREEN_WIFI);
			else
				check_begin(flow);
		}
		else
		{
			snprintf(what, sizeof(what), vw_text(VW_TEXT_WIFI_NO_ANSWER), flow->address);
			fail(flow, VW_ACT_TYPE, 1, what, vw_text(VW_TEXT_WIFI_NO_ANSWER_DO));
		}
		break;
	case _work_plan:
		if (!flow->work_ok)
		{
			platform_log("vita wizard: the Vita could not be checked: %s", flow->work_why);
			fail(flow, VW_ACT_RETRY, 1, vw_text(VW_TEXT_PLAN_FAILED), vw_text(flow->way == _way_card ?
				VW_TEXT_PLAN_FAILED_DO_CARD : VW_TEXT_PLAN_FAILED_DO_WIFI));
		}
		else if (flow->way == _way_card && flow->cards[flow->card].free_bytes &&
			flow->plan.room_bytes > flow->cards[flow->card].free_bytes)
		{
			vw_size_text(flow->plan.room_bytes, first, sizeof(first));
			vw_size_text(flow->cards[flow->card].free_bytes, second, sizeof(second));
			snprintf(what, sizeof(what), vw_text(VW_TEXT_PLAN_NO_ROOM), first, second);
			fail(flow, VW_ACT_RETRY, 0, what, vw_text(VW_TEXT_PLAN_NO_ROOM_DO));
		}
		else
			go(flow, VW_SCREEN_PLAN);
		break;
	case _work_send:
		if (flow->work_ok)
			finished(flow);
		else if (flow->stop)
			fail(flow, VW_ACT_RETRY, 0, vw_text(VW_TEXT_SEND_STOPPED), vw_text(VW_TEXT_SEND_STOPPED_DO));
		else
			fail(flow, VW_ACT_RETRY, 1, vw_text(flow->way == _way_card ? VW_TEXT_SEND_FAILED_CARD : VW_TEXT_SEND_FAILED_WIFI),
				vw_text(flow->way == _way_card ? VW_TEXT_SEND_FAILED_CARD_DO : VW_TEXT_SEND_FAILED_WIFI_DO));
		break;
	}
}

/* ---------- opening */

struct vw_flow *vw_flow_open(const struct vw_jobs *jobs, const char *data_root)
{
	struct vw_flow *flow = calloc(1, sizeof(*flow));
	char path[VW_PATH], key[32], value[VW_PATH];
	int index;

	if (!flow)
		return NULL;
	flow->jobs = *jobs;
	snprintf(flow->data_root, sizeof(flow->data_root), "%s", data_root);
	vw_join(path, sizeof(path), data_root, "vita-setup.txt");
	vw_memory_read(&flow->memory, path);
	flow->steam_ok = remembered(flow, "steam_ok");
	for (index = 0; index < 8; index++)
	{
		snprintf(key, sizeof(key), "picked.%d", index);
		if (vw_memory_get(&flow->memory, key, value, sizeof(value))[0])
			snprintf(flow->picked[flow->picked_count++], VW_PATH, "%s", value);
	}
	vw_memory_get(&flow->memory, "way", value, sizeof(value));
	flow->way = !strcmp(value, "wifi") ? _way_wifi : _way_card;
	flow->cable = strcmp(value, "card") != 0;
	vw_memory_get(&flow->memory, "address", flow->address, sizeof(flow->address));
	sources_gather(flow);
	levels_gather(flow);
	flow->update = remembered(flow, "done") && games_usable(flow) && (levels_ticked(flow, NULL, NULL, NULL) || flow->halo1_ticked);
	if (flow->update)
		flow->screen = VW_SCREEN_UPDATE;
	else
		/* (the question about Steam is asked once: after a yes or a no the page opens on the games it knows) */
		flow->screen = flow->steam_ok || remembered(flow, "steam_asked") ? VW_SCREEN_GAMES : VW_SCREEN_GAMES_ASK;
	return flow;
}

void vw_flow_close(struct vw_flow *flow)
{
	if (!flow)
		return;
	flow->stop = 1;
	flow->progress.stop = 1;
	flow->make_stopped = 1;
	flow->jobs.make_stop(flow->jobs.context);
	/* (the other thread's work ends at its next step: a send stops between two files or two pieces of one) */
	flow->jobs.wait(flow->jobs.context);
	target_close(flow);
	vw_memory_free(&flow->memory);
	free(flow);
}

int vw_flow_working(const struct vw_flow *flow)
{
	return flow->screen == VW_SCREEN_MAKE || flow->screen == VW_SCREEN_SEND;
}

const char *vw_flow_status(const struct vw_flow *flow, int *good)
{
	if (good)
		*good = flow->status_good;
	return flow->status;
}

/* ---------- what is pressed */

static void address_default(struct vw_flow *flow)
{
	if (!flow->address[0])
		vw_net_prefix(flow->address, sizeof(flow->address));
}

static void retry(struct vw_flow *flow)
{
	int action = flow->error_retry;

	/* (the screen before the error is the one on the stack's top) */
	flow->screen = flow->depth ? flow->stack[--flow->depth] : VW_SCREEN_GAMES;
	switch (action)
	{
	case VW_ACT_LOOK_AGAIN:
		if (flow->way == _way_wifi)
			wifi_look(flow);
		else
			cards_look(flow);
		break;
	case VW_ACT_CONNECT:
		go(flow, VW_SCREEN_WIFI_LOOKING);
		work_start(flow, _work_probe, work_probe);
		break;
	case VW_ACT_RETRY:
		if (flow->error_skip)
			make_begin(flow, 1);
		else
			check_begin(flow);
		break;
	case VW_ACT_PICK_CARD:
		flow->jobs.pick(flow->jobs.context, VW_ACT_PICK_CARD, vw_text(VW_TEXT_CARD_PICK_DIALOG));
		break;
	case VW_ACT_TYPE:
		/* (back at the numbers, to be looked at again; a later run's remembered address had no such screen) */
		if (flow->screen != VW_SCREEN_WIFI_TYPE)
			go(flow, VW_SCREEN_WIFI_TYPE);
		break;
	default:
		make_begin(flow, 0);
		break;
	}
}

void vw_flow_act(struct vw_flow *flow, int action, int argument)
{
	int index;

	flow->status[0] = 0;
	switch (action)
	{
	case VW_ACT_BACK:
		vw_flow_back(flow);
		break;
	case VW_ACT_YES:
		if (flow->screen == VW_SCREEN_GAMES_ASK || flow->screen == VW_SCREEN_GAMES_OTHER)
		{
			flow->steam_ok = 1;
			remember(flow, "steam_ok", "1");
			sources_gather(flow);
			if (flow->screen == VW_SCREEN_GAMES_OTHER)
				vw_flow_back(flow);
			else
				go(flow, VW_SCREEN_GAMES);
		}
		else if (flow->screen == VW_SCREEN_CARD_ASK)
		{
			remember(flow, "drives_ok", "1");
			cards_look(flow);
		}
		else if (flow->screen == VW_SCREEN_WIFI_ASK)
			wifi_look(flow);
		break;
	case VW_ACT_NO:
		if (flow->screen == VW_SCREEN_GAMES_ASK)
		{
			remember(flow, "steam_asked", "1");
			go(flow, VW_SCREEN_GAMES);
			go(flow, VW_SCREEN_GAMES_OTHER);
		}
		break;
	case VW_ACT_OTHER:
		if (flow->screen == VW_SCREEN_ERROR)
			flow->screen = flow->depth ? flow->stack[--flow->depth] : VW_SCREEN_GAMES;
		if (flow->screen == VW_SCREEN_GAMES || flow->screen == VW_SCREEN_GAMES_ASK)
			go(flow, VW_SCREEN_GAMES_OTHER);
		else
			go(flow, flow->way == _way_wifi ? VW_SCREEN_WIFI_OTHER : VW_SCREEN_CARD_OTHER);
		break;
	case VW_ACT_GAME:
		vw_flow_cycle(flow, action, argument, 1);
		break;
	case VW_ACT_PICK_XBOX:
		flow->jobs.pick(flow->jobs.context, action, vw_text(VW_TEXT_PICK_XBOX_DIALOG));
		break;
	case VW_ACT_PICK_MCC:
		flow->jobs.pick(flow->jobs.context, action, vw_text(VW_TEXT_PICK_MCC_DIALOG));
		break;
	case VW_ACT_PICK_IMAGE:
		flow->jobs.pick(flow->jobs.context, action, vw_text(VW_TEXT_PICK_IMAGE_DIALOG));
		break;
	case VW_ACT_PICK_CARD:
		flow->jobs.pick(flow->jobs.context, action, vw_text(VW_TEXT_CARD_PICK_DIALOG));
		break;
	case VW_ACT_NEXT:
		if (flow->screen == VW_SCREEN_GAMES)
		{
			if (!games_usable(flow))
			{
				status(flow, 0, "%s", vw_text(VW_TEXT_GAMES_NEXT_NONE_HELP));
				break;
			}
			sources_remember(flow);
			levels_gather(flow);
			go(flow, VW_SCREEN_LEVELS);
		}
		else if (flow->screen == VW_SCREEN_LEVELS)
		{
			if (!levels_ticked(flow, NULL, NULL, NULL) && !flow->halo1_ticked)
			{
				status(flow, 0, "%s", vw_text(VW_TEXT_LEVELS_NONE));
				break;
			}
			levels_remember(flow);
			make_begin(flow, 0);
		}
		break;
	case VW_ACT_LEVEL:
		if (argument >= 0 && argument < flow->level_count)
			flow->levels[argument].ticked = !flow->levels[argument].ticked;
		break;
	case VW_ACT_HALO1:
		flow->halo1_ticked = !flow->halo1_ticked;
		break;
	case VW_ACT_LEVELS_ALL:
	{
		int all = 1;

		for (index = 0; index < flow->level_count; index++)
			all &= flow->levels[index].ticked;
		for (index = 0; index < flow->level_count; index++)
			flow->levels[index].ticked = !all;
		break;
	}
	case VW_ACT_STOP:
		if (flow->screen == VW_SCREEN_MAKE)
		{
			flow->make_stopped = 1;
			flow->jobs.make_stop(flow->jobs.context);
			vw_flow_back(flow);
		}
		else if (flow->screen == VW_SCREEN_SEND)
		{
			flow->stop = 1;
			flow->progress.stop = 1;
		}
		break;
	case VW_ACT_RETRY:
	case VW_ACT_LOOK_AGAIN:
		if (flow->screen == VW_SCREEN_ERROR)
			retry(flow);
		else
		{
			/* (from the screen that asks whether this is the one: the look again, from the screen before it) */
			vw_flow_back(flow);
			if (flow->way == _way_wifi)
				wifi_look(flow);
			else
				cards_look(flow);
		}
		break;
	case VW_ACT_SKIP:
		flow->screen = flow->depth ? flow->stack[--flow->depth] : VW_SCREEN_LEVELS;
		after_make(flow);
		break;
	case VW_ACT_WAY_CARD:
	case VW_ACT_WAY_CABLE:
	case VW_ACT_WAY_WIFI:
		if (flow->screen == VW_SCREEN_WIFI_OTHER && action == VW_ACT_WAY_CARD)
		{
			/* (from Wi-Fi's other ways: the question of cable or card reader is the first screen's) */
			vw_flow_back(flow);
			if (flow->screen == VW_SCREEN_WIFI_ASK || flow->screen == VW_SCREEN_WIFI)
				vw_flow_back(flow);
			if (flow->screen != VW_SCREEN_WAY)
				go(flow, VW_SCREEN_WAY);
			flow->way = _way_card;
			break;
		}
		flow->way = action == VW_ACT_WAY_WIFI ? _way_wifi : _way_card;
		if (action != VW_ACT_WAY_WIFI)
			flow->cable = action == VW_ACT_WAY_CABLE;
		if (flow->screen == VW_SCREEN_CARD_OTHER || flow->screen == VW_SCREEN_WIFI_OTHER)
			vw_flow_back(flow);
		if (flow->screen == VW_SCREEN_CARD_ASK || flow->screen == VW_SCREEN_WIFI_ASK || flow->screen == VW_SCREEN_CARD ||
			flow->screen == VW_SCREEN_WIFI)
			vw_flow_back(flow);
		go(flow, flow->way == _way_wifi ? VW_SCREEN_WIFI_ASK : VW_SCREEN_CARD_ASK);
		break;
	case VW_ACT_USE_CARD:
		if (argument >= 0 && argument < flow->card_count)
		{
			flow->card = argument;
			check_begin(flow);
		}
		break;
	case VW_ACT_USE_VITA:
		if (argument >= 0 && argument < flow->vita_count)
			flow->vita = flow->vitas[argument];
		snprintf(flow->address, sizeof(flow->address), "%s", flow->vita.address);
		check_begin(flow);
		break;
	case VW_ACT_TYPE:
		if (flow->screen == VW_SCREEN_WIFI_OTHER)
			vw_flow_back(flow);
		address_default(flow);
		go(flow, VW_SCREEN_WIFI_TYPE);
		break;
	case VW_ACT_ADDRESS:
	case VW_ACT_CONNECT:
		go(flow, VW_SCREEN_WIFI_LOOKING);
		work_start(flow, _work_probe, work_probe);
		break;
	case VW_ACT_SEND:
		/* (with nothing to send a card still has what an earlier send left waiting put in place) */
		if (flow->plan.send_bytes || flow->target.settles_here)
			send_begin(flow);
		else
			finished(flow);
		break;
	case VW_ACT_UPDATE:
		make_begin(flow, 0);
		break;
	case VW_ACT_CHANGE:
		go(flow, VW_SCREEN_LEVELS);
		break;
	case VW_ACT_RESTART:
		flow->update = 0;
		go(flow, VW_SCREEN_GAMES_ASK);
		break;
	default:
		break;
	}
}

void vw_flow_cycle(struct vw_flow *flow, int action, int argument, int step)
{
	if (action == VW_ACT_GAME && argument >= 0 && argument < VW_GAME_COUNT && flow->chosen[argument] >= 0)
	{
		int index = flow->chosen[argument], tried;

		for (tried = 0; tried < flow->source_count; tried++)
		{
			index = (index + (step < 0 ? flow->source_count - 1 : 1)) % flow->source_count;
			if (flow->sources[index].game == argument)
				break;
		}
		flow->chosen[argument] = index;
	}
	else if (action == VW_ACT_ADDRESS)
	{
		/* (a controller's way to the address: its last number up and down) */
		char *dot = strrchr(flow->address, '.');
		int last = dot ? atoi(dot + 1) : 0;

		if (dot)
		{
			last = (last + (step < 0 ? 255 : 1)) % 256;
			snprintf(dot + 1, sizeof(flow->address) - (size_t)(dot + 1 - flow->address), "%d", last);
		}
	}
}

void vw_flow_typed(struct vw_flow *flow, int key)
{
	size_t length = strlen(flow->address);

	if (flow->screen != VW_SCREEN_WIFI_TYPE)
		return;
	if (key == 8)
	{
		if (length)
			flow->address[length - 1] = 0;
	}
	else if ((isdigit(key) || key == '.') && length < 15)
	{
		flow->address[length] = (char)key;
		flow->address[length + 1] = 0;
	}
}

int vw_flow_back(struct vw_flow *flow)
{
	if (flow->screen == VW_SCREEN_MAKE)
	{
		flow->make_stopped = 1;
		flow->jobs.make_stop(flow->jobs.context);
	}
	if (flow->screen == VW_SCREEN_SEND)
	{
		/* (a send is stopped first; its end shows what to do next) */
		flow->stop = 1;
		flow->progress.stop = 1;
		return 1;
	}
	if (flow->screen == VW_SCREEN_WIFI_LOOKING || flow->screen == VW_SCREEN_CHECKING)
		flow->stop = 1;
	flow->status[0] = 0;
	if (flow->screen == VW_SCREEN_DONE || !flow->depth)
		return 0;
	flow->screen = flow->stack[--flow->depth];
	return 1;
}

void vw_flow_picked(struct vw_flow *flow, int action, const char *path)
{
	struct vw_source found[4];
	char why[VW_WHY], names[160] = "";
	int count, index;

	if (action == VW_ACT_PICK_IMAGE)
	{
		flow->jobs.import_image(flow->jobs.context, path);
		return;
	}
	if (action == VW_ACT_PICK_CARD)
	{
		struct vw_card card;

		if (vw_card_check(path, &card))
		{
			const char *name = strrchr(path, '/');

			snprintf(card.label, sizeof(card.label), "%s", name && name[1] ? name + 1 : path);
			flow->cards[0] = card;
			flow->card_count = 1;
			flow->way = _way_card;
			if (flow->screen == VW_SCREEN_CARD_OTHER)
				vw_flow_back(flow);
			go(flow, VW_SCREEN_CARD);
		}
		else
			fail(flow, VW_ACT_PICK_CARD, 0, vw_text(VW_TEXT_CARD_PICK_WRONG), vw_text(VW_TEXT_CARD_PICK_WRONG_DO));
		return;
	}
	count = vw_folder_sources(path, VW_FROM_PICKED, found, 4, why, sizeof(why));
	if (!count)
	{
		status(flow, 0, "%s", vw_text(VW_TEXT_PICKED_NOTHING));
		return;
	}
	if (flow->picked_count < 8)
		snprintf(flow->picked[flow->picked_count++], VW_PATH, "%s", path);
	sources_gather(flow);
	for (index = 0; index < count; index++)
	{
		int at;

		snprintf(names + strlen(names), sizeof(names) - strlen(names), "%s%s", index ? ", " : "", vw_game_name(found[index].game));
		/* (what was just picked is what the player means to use) */
		for (at = 0; at < flow->source_count; at++)
		{
			if (!strcmp(flow->sources[at].folder, found[index].folder))
				flow->chosen[found[index].game] = at;
		}
	}
	sources_remember(flow);
	if (flow->screen == VW_SCREEN_GAMES_OTHER)
		vw_flow_back(flow);
	status(flow, 1, vw_text(VW_TEXT_PICKED_ADDED), names);
}

void vw_flow_imported(struct vw_flow *flow)
{
	sources_gather(flow);
	if (flow->screen == VW_SCREEN_GAMES_OTHER)
		vw_flow_back(flow);
}

void vw_flow_tick(struct vw_flow *flow)
{
	if (flow->screen == VW_SCREEN_MAKE)
		make_tick(flow);
	work_tick(flow);
}

/* ---------- what is shown */

static struct vw_row *row(struct vw_view *view, int action, const char *label, const char *help)
{
	struct vw_row *made = &view->rows[view->row_count < VW_MAXIMUM_ROWS ? view->row_count++ : VW_MAXIMUM_ROWS - 1];

	memset(made, 0, sizeof(*made));
	made->action = action;
	snprintf(made->label, sizeof(made->label), "%s", label);
	snprintf(made->help, sizeof(made->help), "%s", help ? help : "");
	return made;
}

static void back_row(struct vw_view *view)
{
	row(view, VW_ACT_BACK, vw_text(VW_TEXT_BACK), "")->gap = 1;
}

static void heading(const struct vw_flow *flow, struct vw_view *view, int screen)
{
	int step, of = flow->update ? STEPS_UPDATE : STEPS_FIRST, name;

	switch (screen)
	{
	case VW_SCREEN_GAMES_ASK:
	case VW_SCREEN_GAMES:
	case VW_SCREEN_GAMES_OTHER:
		step = 1, name = VW_TEXT_STEP_GAMES;
		break;
	case VW_SCREEN_LEVELS:
		step = 2, name = VW_TEXT_STEP_LEVELS;
		break;
	case VW_SCREEN_MAKE:
		step = 3, name = VW_TEXT_STEP_MAKE;
		break;
	case VW_SCREEN_CHECKING:
	case VW_SCREEN_PLAN:
	case VW_SCREEN_SEND:
		step = 5, name = VW_TEXT_STEP_SEND;
		break;
	case VW_SCREEN_DONE:
		step = 6, name = VW_TEXT_STEP_DONE;
		break;
	default:
		step = 4, name = VW_TEXT_STEP_FIND;
		break;
	}
	if (screen == VW_SCREEN_UPDATE || (flow->update && step < 3))
		snprintf(view->heading, sizeof(view->heading), "%s", vw_text(VW_TEXT_UPDATE_ROW));
	else
		snprintf(view->heading, sizeof(view->heading), vw_text(VW_TEXT_STEP), flow->update ? step - (STEPS_FIRST - STEPS_UPDATE) : step, of,
			vw_text(name));
}

static void view_games(struct vw_flow *flow, struct vw_view *view)
{
	char help[400], text[96];
	int game, usable = games_usable(flow);

	snprintf(view->text, sizeof(view->text), "%s%s%s", vw_text(usable ? VW_TEXT_GAMES_FOUND : VW_TEXT_GAMES_FOUND_NONE),
		flow->odst ? "\n\n" : "", flow->odst ? vw_text(VW_TEXT_GAMES_ODST) : "");
	row(view, VW_ACT_NEXT, vw_text(VW_TEXT_NEXT), vw_text(usable ? VW_TEXT_GAMES_NEXT_HELP : VW_TEXT_GAMES_NEXT_NONE_HELP))->dim = !usable;
	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		const struct vw_source *source = flow->chosen[game] >= 0 ? &flow->sources[flow->chosen[game]] : NULL;
		struct vw_row *made;
		int others = 0, index;

		for (index = 0; index < flow->source_count; index++)
			others += flow->sources[index].game == game;
		snprintf(text, sizeof(text), "%s", vw_game_name(game));
		upper(text);
		if (!source)
			snprintf(help, sizeof(help), "%s", vw_text(game == VW_GAME_HALO1 ? VW_TEXT_GAME_HELP_NONE_HALO1 : VW_TEXT_GAME_HELP_NONE));
		else if (source->missing[0])
			snprintf(help, sizeof(help), vw_text(VW_TEXT_GAME_HELP_MISSING), source->missing, source->folder);
		else
		{
			snprintf(help, sizeof(help), "%s", others > 1 ? vw_text(VW_TEXT_GAME_HELP_SWITCH) : "");
			snprintf(help + strlen(help), sizeof(help) - strlen(help), vw_text(VW_TEXT_GAME_HELP), source->level_count,
				source->folder);
		}
		made = row(view, source ? VW_ACT_GAME : VW_ACT_INFO, text, help);
		made->argument = game;
		made->gap = game == 0;
		made->cycles = others > 1;
		made->good = source && !source->missing[0];
		made->dim = !source;
		snprintf(made->value, sizeof(made->value), "%s", !source ? vw_text(VW_TEXT_GAME_NOT_FOUND) :
			source->from == VW_FROM_STEAM ? vw_text(VW_TEXT_GAME_FROM_STEAM) : source->from == VW_FROM_PICKED ?
			vw_text(VW_TEXT_GAME_FROM_PICKED) : vw_text(VW_TEXT_GAME_FROM_APP));
	}
	row(view, VW_ACT_OTHER, vw_text(VW_TEXT_OTHER_OPTIONS), vw_text(VW_TEXT_OTHER_GAMES))->gap = 1;
	back_row(view);
	view->first = usable ? 0 : VW_GAME_COUNT + 1;
}

static void view_levels(struct vw_flow *flow, struct vw_view *view)
{
	char size[32], time[48], help[320], label[72];
	unsigned long long bytes = 0;
	double seconds = 0.0;
	int ticked = levels_ticked(flow, &bytes, NULL, &seconds), index, all = 1;
	struct vw_row *made;

	snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_LEVELS));
	if (flow->halo1_ticked)
		bytes += flow->sources[flow->chosen[VW_GAME_HALO1]].bytes;
	vw_size_text(bytes, size, sizeof(size));
	vw_time_text(seconds, time, sizeof(time));
	snprintf(help, sizeof(help), vw_text(VW_TEXT_LEVELS_NEXT_HELP), time);
	made = row(view, VW_ACT_NEXT, vw_text(VW_TEXT_NEXT), help);
	snprintf(made->value, sizeof(made->value), vw_text(VW_TEXT_LEVELS_NEXT_VALUE), ticked + flow->halo1_ticked, size);
	if (game_usable(flow, VW_GAME_HALO1))
	{
		vw_size_text(flow->sources[flow->chosen[VW_GAME_HALO1]].bytes, size, sizeof(size));
		snprintf(help, sizeof(help), vw_text(VW_TEXT_HALO1_HELP), size);
		made = row(view, VW_ACT_HALO1, vw_text(VW_TEXT_HALO1_ROW), help);
		made->gap = 1;
		snprintf(made->tag, sizeof(made->tag), "H1");
		snprintf(made->value, sizeof(made->value), "%s %s", flow->halo1_ticked ? "[x]" : "[ ]", size);
	}
	for (index = 0; index < flow->level_count; index++)
	{
		const struct vw_level *level = &flow->levels[index];

		all &= level->ticked;
		vw_size_text(level->bytes, size, sizeof(size));
		snprintf(help, sizeof(help), vw_text(level->mission ? VW_TEXT_LEVEL_MISSION_HELP : VW_TEXT_LEVEL_HELP),
			vw_game_name(level->game), size);
		snprintf(label, sizeof(label), "%s", level_title(level));
		upper(label);
		made = row(view, VW_ACT_LEVEL, label, help);
		made->argument = index;
		made->gap = index == 0 || level->game != flow->levels[index - 1].game;
		snprintf(made->tag, sizeof(made->tag), "%s", level->game == VW_GAME_HALO2 ? "H2" : "H3");
		snprintf(made->value, sizeof(made->value), "%s %s", level->ticked ? "[x]" : "[ ]", size);
	}
	if (flow->level_count)
		row(view, VW_ACT_LEVELS_ALL, vw_text(all ? VW_TEXT_LEVELS_NO_MISSIONS : VW_TEXT_LEVELS_ALL),
			vw_text(VW_TEXT_LEVELS_ALL_HELP))->gap = 1;
	back_row(view);
}

static void view_make(struct vw_flow *flow, struct vw_view *view)
{
	char left[48];
	double elapsed = flow->jobs.seconds(flow->jobs.context) - flow->make_started, done = flow->make_bytes_done, rate, remaining;
	int index, current = -1;

	for (index = 0; index < flow->level_count; index++)
	{
		if (flow->state[index] == _level_making)
		{
			current = index;
			done += (double)flow->levels[index].bytes * flow->percent[index] / 100.0;
		}
	}
	snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_MAKE));
	view->progress = flow->make_bytes_total > 0.0 ? (int)(done * 1000.0 / flow->make_bytes_total) : 0;
	rate = done > 0.0 && elapsed > 3.0 ? done / elapsed : MAKE_BYTES_A_SECOND;
	remaining = (flow->make_bytes_total - done) / rate;
	vw_time_text(remaining, left, sizeof(left));
	snprintf(view->progress_text, sizeof(view->progress_text), vw_text(VW_TEXT_MAKE_NOW),
		flow->make_done + 1 > flow->make_total ? flow->make_total : flow->make_done + 1, flow->make_total,
		current >= 0 ? level_title(&flow->levels[current]) : "getting ready");
	snprintf(view->progress_text + strlen(view->progress_text), sizeof(view->progress_text) - strlen(view->progress_text), ". ");
	snprintf(view->progress_text + strlen(view->progress_text), sizeof(view->progress_text) - strlen(view->progress_text),
		vw_text(VW_TEXT_MAKE_LEFT), left);
	row(view, VW_ACT_INFO, vw_text(VW_TEXT_WORKING), vw_text(VW_TEXT_WORKING_HELP));
	row(view, VW_ACT_STOP, vw_text(VW_TEXT_STOP), vw_text(VW_TEXT_MAKE_STOP_HELP));
}

static const char *card_app_text(const struct vw_card *card)
{
	return vw_text(card->has_app || card->has_dev_app ? VW_TEXT_CARD_HAS_APP : VW_TEXT_CARD_NO_APP);
}

static void view_card(struct vw_flow *flow, struct vw_view *view)
{
	char free_text[32], total[32], label[96], help[320];
	int index;

	for (index = 0; index < flow->card_count; index++)
	{
		const struct vw_card *card = &flow->cards[index];
		struct vw_row *made;

		vw_size_text(card->free_bytes, free_text, sizeof(free_text));
		vw_size_text(card->total_bytes, total, sizeof(total));
		if (flow->card_count == 1)
			snprintf(view->text, sizeof(view->text), vw_text(VW_TEXT_CARD_FOUND), card->label, free_text, total, card_app_text(card));
		if (flow->card_count == 1)
		{
			snprintf(label, sizeof(label), "%s", vw_text(VW_TEXT_CARD_USE_ONE));
			snprintf(help, sizeof(help), "%s", vw_text(VW_TEXT_CARD_USE_ONE_HELP));
		}
		else
		{
			snprintf(label, sizeof(label), vw_text(VW_TEXT_CARD_USE), card->label);
			upper(label);
			snprintf(help, sizeof(help), vw_text(VW_TEXT_CARD_USE_HELP), free_text, total, card_app_text(card));
		}
		made = row(view, VW_ACT_USE_CARD, label, help);
		made->argument = index;
	}
	if (flow->card_count > 1)
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_CARD_FOUND_MANY));
	row(view, VW_ACT_LOOK_AGAIN, vw_text(VW_TEXT_LOOK_AGAIN), "")->gap = 1;
	row(view, VW_ACT_OTHER, vw_text(VW_TEXT_OTHER_OPTIONS), vw_text(VW_TEXT_OTHER_OPTIONS_HELP));
	back_row(view);
}

/* what the plan sends, in a few words: "2 new levels, 1 changed level, your Halo 2 files and Warthog's install file" */
static void plan_words(const struct vw_flow *flow, char *out, int size)
{
	const struct vw_plan *plan = &flow->plan;
	int files[VW_GAME_COUNT] = { 0, 0, 0 }, app = 0, sounds = 0, index, parts = 0, game;

	for (index = 0; index < plan->count; index++)
	{
		if (!plan->items[index].send_bytes)
			continue;
		if (plan->items[index].kind == VW_ITEM_APP)
			app = 1;
		else if (plan->items[index].kind == VW_ITEM_SOUNDS)
			sounds = 1;
		else if (plan->items[index].kind == VW_ITEM_GAME_FILE)
			files[plan->items[index].game] = 1;
	}
	out[0] = 0;
	if (plan->new_count)
		snprintf(out + strlen(out), (size_t)size - strlen(out), "%s%d new level%s", parts++ ? ", " : "", plan->new_count,
			plan->new_count == 1 ? "" : "s");
	if (plan->changed_count)
		snprintf(out + strlen(out), (size_t)size - strlen(out), "%s%d changed level%s", parts++ ? ", " : "", plan->changed_count,
			plan->changed_count == 1 ? "" : "s");
	if (sounds)
		snprintf(out + strlen(out), (size_t)size - strlen(out), "%s%s", parts++ ? ", " : "", vw_text(VW_TEXT_PLAN_SOUNDS_WORDS));
	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		if (files[game])
			snprintf(out + strlen(out), (size_t)size - strlen(out), "%syour %s files", parts++ ? ", " : "", vw_game_name(game));
	}
	if (app)
		snprintf(out + strlen(out), (size_t)size - strlen(out), "%sWarthog's install file", parts++ ? ", " : "");
}

static double send_rate(const struct vw_flow *flow)
{
	return flow->way == _way_card ? CARD_BYTES_A_SECOND : WIFI_BYTES_A_SECOND;
}

static void view_plan(struct vw_flow *flow, struct vw_view *view)
{
	const struct vw_plan *plan = &flow->plan;
	char words[240], size[32], time[48], label[96], help[320], room[96];
	unsigned long long files[VW_GAME_COUNT] = { 0, 0, 0 };
	int index, game;
	struct vw_row *made;

	if (!plan->send_bytes)
	{
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_PLAN_NOTHING));
		row(view, VW_ACT_SEND, vw_text(VW_TEXT_DONE_ROW), "");
		back_row(view);
		return;
	}
	plan_words(flow, words, sizeof(words));
	vw_size_text(plan->send_bytes, size, sizeof(size));
	vw_time_text((double)plan->send_bytes / send_rate(flow) + 5.0, time, sizeof(time));
	room[0] = 0;
	if (flow->way == _way_card && flow->cards[flow->card].free_bytes)
	{
		vw_size_text(flow->cards[flow->card].free_bytes, label, sizeof(label));
		snprintf(room, sizeof(room), vw_text(VW_TEXT_PLAN_ROOM), label);
	}
	snprintf(view->text, sizeof(view->text), vw_text(plan->same_count || flow->update ? VW_TEXT_PLAN_UPDATE : VW_TEXT_PLAN), words,
		size, time, room);
	row(view, VW_ACT_SEND, vw_text(VW_TEXT_PLAN_SEND), vw_text(flow->way == _way_wifi ? VW_TEXT_PLAN_SEND_HELP_WIFI :
		VW_TEXT_PLAN_SEND_HELP));
	for (index = 0; index < plan->count; index++)
	{
		const struct vw_item *item = &plan->items[index];

		if (!item->send_bytes)
			continue;
		if (item->kind == VW_ITEM_GAME_FILE)
		{
			files[item->game] += item->send_bytes;
			continue;
		}
		vw_size_text(item->send_bytes, size, sizeof(size));
		if (item->kind == VW_ITEM_APP)
			made = row(view, VW_ACT_INFO, vw_text(VW_TEXT_PLAN_APP), vw_text(VW_TEXT_PLAN_APP_HELP));
		else if (item->kind == VW_ITEM_SOUNDS)
		{
			char whole[32];

			vw_size_text(item->bytes, whole, sizeof(whole));
			snprintf(help, sizeof(help), vw_text(VW_TEXT_PLAN_SOUNDS_HELP), whole);
			made = row(view, VW_ACT_INFO, vw_text(VW_TEXT_PLAN_SOUNDS), help);
			snprintf(made->tag, sizeof(made->tag), "H3");
		}
		else
		{
			char whole[32];

			snprintf(label, sizeof(label), "%s", item->shown);
			upper(label);
			vw_size_text(item->bytes, whole, sizeof(whole));
			snprintf(help, sizeof(help), vw_text(VW_TEXT_PLAN_LEVEL_HELP), whole);
			made = row(view, VW_ACT_INFO, label, help);
			snprintf(made->tag, sizeof(made->tag), "%s", item->game == VW_GAME_HALO2 ? "H2" : "H3");
		}
		snprintf(made->value, sizeof(made->value), "%s%s%s", item->kind == VW_ITEM_LEVEL || item->kind == VW_ITEM_SOUNDS ?
			vw_text(item->state == VW_ITEM_NEW ? VW_TEXT_PLAN_NEW : VW_TEXT_PLAN_CHANGED) : "",
			item->kind == VW_ITEM_LEVEL || item->kind == VW_ITEM_SOUNDS ? ", " : "", size);
		made->gap = view->row_count == 2;
	}
	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		if (!files[game])
			continue;
		snprintf(label, sizeof(label), vw_text(VW_TEXT_PLAN_GAME_FILES), vw_game_name(game));
		upper(label);
		made = row(view, VW_ACT_INFO, label, vw_text(VW_TEXT_PLAN_GAME_FILES_HELP));
		vw_size_text(files[game], made->value, sizeof(made->value));
		made->gap = view->row_count == 2;
	}
	back_row(view);
}

static void view_send(struct vw_flow *flow, struct vw_view *view)
{
	const struct vw_plan *plan = &flow->plan;
	const struct vw_item *item = &plan->items[flow->progress.item < plan->count ? flow->progress.item : 0];
	unsigned long long done = flow->progress.done_bytes;
	double elapsed = flow->jobs.seconds(flow->jobs.context) - flow->send_started, rate;
	char first[32], second[32], left[48], what[96];

	if (item->kind == VW_ITEM_APP)
		snprintf(what, sizeof(what), "Warthog's install file");
	else if (item->kind == VW_ITEM_GAME_FILE)
		snprintf(what, sizeof(what), "your %s files", vw_game_name(item->game));
	else
		snprintf(what, sizeof(what), "%s", item->shown);
	snprintf(view->text, sizeof(view->text), vw_text(VW_TEXT_SEND), what);
	view->progress = plan->send_bytes ? (int)(done * 1000 / plan->send_bytes) : 0;
	rate = done > 0 && elapsed > 2.0 ? (double)done / elapsed : send_rate(flow);
	vw_size_text(done, first, sizeof(first));
	vw_size_text(plan->send_bytes, second, sizeof(second));
	vw_time_text((double)(plan->send_bytes - done) / rate, left, sizeof(left));
	snprintf(view->progress_text, sizeof(view->progress_text), vw_text(VW_TEXT_SEND_LEFT), first, second, left);
	row(view, VW_ACT_INFO, vw_text(VW_TEXT_WORKING), vw_text(VW_TEXT_WORKING_HELP));
	row(view, VW_ACT_STOP, vw_text(VW_TEXT_STOP), vw_text(VW_TEXT_SEND_STOP_HELP));
}

static void view_done(struct vw_flow *flow, struct vw_view *view)
{
	const char *folder = strrchr(data_folder(flow), '/');
	char install[320];
	int step = 1, sent_app = 0, index;

	for (index = 0; index < flow->plan.count; index++)
		sent_app |= flow->plan.items[index].kind == VW_ITEM_APP;
	snprintf(view->text, sizeof(view->text), "%s\n\n%d. %s", vw_text(flow->plan.send_bytes ? VW_TEXT_DONE : VW_TEXT_DONE_NOTHING), step,
		vw_text(flow->way == _way_card ? VW_TEXT_DONE_CARD_1 : VW_TEXT_DONE_WIFI_1));
	step++;
	if (sent_app)
	{
		snprintf(install, sizeof(install), vw_text(VW_TEXT_DONE_INSTALL), folder ? folder + 1 : "warthog-vita");
		snprintf(view->text + strlen(view->text), sizeof(view->text) - strlen(view->text), "\n%d. %s", step++, install);
	}
	else if (!flow->job.vita_has_app && !flow->package)
		snprintf(view->text + strlen(view->text), sizeof(view->text) - strlen(view->text), "\n%d. %s", step++,
			vw_text(VW_TEXT_DONE_NO_PACKAGE));
	snprintf(view->text + strlen(view->text), sizeof(view->text) - strlen(view->text), "\n%d. %s", step, vw_text(VW_TEXT_DONE_PLAY));
	row(view, VW_ACT_BACK, vw_text(VW_TEXT_DONE_ROW), vw_text(VW_TEXT_DONE_ROW_HELP));
}

void vw_flow_view(struct vw_flow *flow, struct vw_view *view)
{
	char text[480], time[48];
	int screen = flow->screen;

	memset(view, 0, sizeof(*view));
	view->screen = screen;
	view->progress = -1;
	heading(flow, view, screen == VW_SCREEN_ERROR ? flow->error_from : screen);
	switch (screen)
	{
	case VW_SCREEN_GAMES_ASK:
		if (vw_os_own_files_first())
		{
			snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_GAMES_ASK_OWN_FIRST));
			row(view, VW_ACT_NO, vw_text(VW_TEXT_GAMES_NO), vw_text(VW_TEXT_GAMES_NO_HELP));
			row(view, VW_ACT_YES, vw_text(VW_TEXT_LOOK_STEAM), vw_text(VW_TEXT_LOOK_STEAM_HELP));
		}
		else
		{
			snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_GAMES_ASK));
			row(view, VW_ACT_YES, vw_text(VW_TEXT_YES_LOOK), vw_text(VW_TEXT_GAMES_YES_HELP));
			row(view, VW_ACT_NO, vw_text(VW_TEXT_GAMES_NO), vw_text(VW_TEXT_GAMES_NO_HELP));
		}
		back_row(view);
		break;
	case VW_SCREEN_GAMES:
		view_games(flow, view);
		break;
	case VW_SCREEN_GAMES_OTHER:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_OTHER_GAMES));
		row(view, VW_ACT_PICK_XBOX, vw_text(VW_TEXT_PICK_XBOX), vw_text(VW_TEXT_PICK_XBOX_HELP));
		row(view, VW_ACT_PICK_IMAGE, vw_text(VW_TEXT_PICK_IMAGE), vw_text(VW_TEXT_PICK_IMAGE_HELP));
		row(view, VW_ACT_PICK_MCC, vw_text(VW_TEXT_PICK_MCC), vw_text(VW_TEXT_PICK_MCC_HELP));
		row(view, VW_ACT_YES, vw_text(VW_TEXT_LOOK_STEAM), vw_text(VW_TEXT_LOOK_STEAM_HELP));
		back_row(view);
		break;
	case VW_SCREEN_LEVELS:
		view_levels(flow, view);
		break;
	case VW_SCREEN_MAKE:
		view_make(flow, view);
		break;
	case VW_SCREEN_WAY:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_WAY));
		row(view, VW_ACT_WAY_CABLE, vw_text(VW_TEXT_WAY_CABLE), vw_text(VW_TEXT_WAY_CABLE_HELP));
		row(view, VW_ACT_WAY_CARD, vw_text(VW_TEXT_WAY_CARD), vw_text(VW_TEXT_WAY_CARD_HELP));
		row(view, VW_ACT_WAY_WIFI, vw_text(VW_TEXT_WAY_WIFI), vw_text(VW_TEXT_WAY_WIFI_HELP));
		back_row(view);
		view->first = flow->way == _way_wifi ? 2 : flow->cable ? 0 : 1;
		break;
	case VW_SCREEN_CARD_ASK:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(flow->cable ? VW_TEXT_CABLE_ASK : VW_TEXT_CARD_ASK));
		row(view, VW_ACT_YES, vw_text(VW_TEXT_YES_LOOK), vw_text(VW_TEXT_CARD_YES_HELP));
		row(view, VW_ACT_OTHER, vw_text(VW_TEXT_OTHER_OPTIONS), vw_text(VW_TEXT_OTHER_OPTIONS_HELP));
		back_row(view);
		break;
	case VW_SCREEN_CARD:
		view_card(flow, view);
		break;
	case VW_SCREEN_CARD_OTHER:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_OTHER_CARD));
		row(view, VW_ACT_PICK_CARD, vw_text(VW_TEXT_CARD_PICK), vw_text(VW_TEXT_CARD_PICK_HELP));
		row(view, VW_ACT_WAY_WIFI, vw_text(VW_TEXT_USE_WIFI), vw_text(VW_TEXT_USE_WIFI_HELP));
		back_row(view);
		break;
	case VW_SCREEN_WIFI_ASK:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_WIFI_ASK));
		row(view, VW_ACT_YES, vw_text(VW_TEXT_YES_LOOK), vw_text(VW_TEXT_WIFI_YES_HELP));
		row(view, VW_ACT_OTHER, vw_text(VW_TEXT_OTHER_OPTIONS), vw_text(VW_TEXT_OTHER_OPTIONS_HELP));
		back_row(view);
		break;
	case VW_SCREEN_WIFI_LOOKING:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_WIFI_LOOKING));
		row(view, VW_ACT_BACK, vw_text(VW_TEXT_STOP), "");
		break;
	case VW_SCREEN_WIFI:
		snprintf(view->text, sizeof(view->text), vw_text(VW_TEXT_WIFI_FOUND), flow->vita.address,
			vw_text(flow->vita.has_app || flow->vita.has_dev_app ? VW_TEXT_CARD_HAS_APP : VW_TEXT_CARD_NO_APP));
		snprintf(text, sizeof(text), vw_text(VW_TEXT_WIFI_USE), flow->vita.address);
		row(view, VW_ACT_USE_VITA, text, vw_text(VW_TEXT_WIFI_USE_HELP))->argument = -1;
		row(view, VW_ACT_LOOK_AGAIN, vw_text(VW_TEXT_LOOK_AGAIN), "")->gap = 1;
		row(view, VW_ACT_OTHER, vw_text(VW_TEXT_OTHER_OPTIONS), vw_text(VW_TEXT_OTHER_OPTIONS_HELP));
		back_row(view);
		break;
	case VW_SCREEN_WIFI_TYPE:
	{
		struct vw_row *made;

		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_WIFI_TYPE));
		made = row(view, VW_ACT_ADDRESS, vw_text(VW_TEXT_WIFI_ADDRESS), vw_text(VW_TEXT_WIFI_ADDRESS_HELP));
		snprintf(made->value, sizeof(made->value), "%s_", flow->address);
		made->cycles = 1;
		row(view, VW_ACT_CONNECT, vw_text(VW_TEXT_WIFI_CONNECT), "");
		back_row(view);
		break;
	}
	case VW_SCREEN_WIFI_OTHER:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_OTHER_WIFI));
		row(view, VW_ACT_TYPE, vw_text(VW_TEXT_WIFI_TYPE_ROW), vw_text(VW_TEXT_WIFI_TYPE_ROW_HELP));
		row(view, VW_ACT_WAY_CARD, vw_text(VW_TEXT_USE_CARD), vw_text(VW_TEXT_USE_CARD_HELP));
		back_row(view);
		break;
	case VW_SCREEN_CHECKING:
		snprintf(view->text, sizeof(view->text), "%s", vw_text(VW_TEXT_CHECKING));
		row(view, VW_ACT_BACK, vw_text(VW_TEXT_STOP), "");
		break;
	case VW_SCREEN_PLAN:
		view_plan(flow, view);
		break;
	case VW_SCREEN_SEND:
		view_send(flow, view);
		break;
	case VW_SCREEN_DONE:
		view_done(flow, view);
		break;
	case VW_SCREEN_UPDATE:
	{
		double seconds = 0.0;
		int to_make = 0;

		levels_ticked(flow, NULL, &to_make, &seconds);
		vw_time_text(seconds, time, sizeof(time));
		if (to_make)
			snprintf(text, sizeof(text), vw_text(VW_TEXT_UPDATE_REMAKE), to_make, time);
		else
			snprintf(text, sizeof(text), "%s", vw_text(VW_TEXT_UPDATE_NOTHING));
		snprintf(view->text, sizeof(view->text), "%s\n\n%s", vw_text(VW_TEXT_UPDATE), text);
		row(view, VW_ACT_UPDATE, vw_text(VW_TEXT_UPDATE_ROW), vw_text(VW_TEXT_UPDATE_ROW_HELP));
		row(view, VW_ACT_CHANGE, vw_text(VW_TEXT_UPDATE_CHANGE), vw_text(VW_TEXT_UPDATE_CHANGE_HELP))->gap = 1;
		row(view, VW_ACT_RESTART, vw_text(VW_TEXT_UPDATE_RESTART), vw_text(VW_TEXT_UPDATE_RESTART_HELP));
		back_row(view);
		break;
	}
	case VW_SCREEN_ERROR:
		snprintf(view->text, sizeof(view->text), "%s\n\n%s", flow->error_what, flow->error_do);
		row(view, VW_ACT_RETRY, vw_text(VW_TEXT_TRY_AGAIN), vw_text(VW_TEXT_TRY_AGAIN_HELP));
		if (flow->error_skip)
			row(view, VW_ACT_SKIP, vw_text(VW_TEXT_MAKE_SKIP), vw_text(VW_TEXT_MAKE_SKIP_HELP));
		if (flow->error_other)
			row(view, VW_ACT_OTHER, vw_text(VW_TEXT_OTHER_OPTIONS), vw_text(VW_TEXT_OTHER_OPTIONS_HELP));
		back_row(view);
		break;
	}
}

#endif
