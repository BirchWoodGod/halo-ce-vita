/*
VITA_WIZARD_PAGE.C

Setup's Vita page (vita_wizard_page.h): what the guide's screens
(vita_wizard_flow.c) need from the app. The maker is this program again,
chupathingy --make-vita-maps (h3_vita_maps.c), with its lines read as they
come; the search for the Vita, the look at what it has and the send run on
one worker thread; the games already in the data folder and MCC's install
come from the app's own finders (halo2_files.h, steam_workshop.h).
*/

#include "launcher.h"
#include "vita_wizard_page.h"

#if defined(HALO_HALO2) && defined(HALO_LAUNCHER)

#include "build_identity.h"
#include "halo2_files.h"
#include "posix.h"
#include "steam_workshop.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);

static struct
{
	struct vw_flow *flow;
	struct vw_view view;
	char data_root[VW_PATH], xbox_maps[VW_PATH], executable[VW_PATH], build[160];
	vita_wizard_name_proc name;

	SDL_Process *process;
	char line[512];
	size_t used;
	int exit_status;

	SDL_Thread *thread;
	SDL_AtomicInt working;
	void (*work)(void *argument);
	void *work_argument;

	int pick_action;
	char pick_text[160];
	char import_path[VW_PATH];
} page;

/* ---------- the app's own */

int vw_app_mcc_install(int which, char *path, int size)
{
	return steam_workshop_mcc_install(which, path, (unsigned long)size);
}

int vw_app_sources(struct vw_source *sources, int maximum)
{
	static const struct
	{
		int game;
		const char *set;
	} sets[] = { { 2, HALO2_FILES_SET_XBOX }, { 2, HALO2_FILES_SET_MCC }, { 3, HALO2_FILES_SET_XBOX360 },
		{ 3, HALO2_FILES_SET_MCC } };
	char path[VW_PATH], why[VW_WHY];
	int count = 0;
	size_t index;

	/* (Halo's Xbox maps, then each set of Halo 2's and Halo 3's the player put in the data folder) */
	if (page.xbox_maps[0] && count < maximum)
		count += vw_folder_sources(page.xbox_maps, VW_FROM_APP, sources + count, 1, why, sizeof(why));
	for (index = 0; index < sizeof(sets) / sizeof(*sets) && count < maximum; index++)
	{
		if (halo2_files_set_folder(sets[index].game, sets[index].set, path, sizeof(path)) &&
			halo2_files_set_local(sets[index].game, sets[index].set))
			count += vw_folder_sources(path, VW_FROM_APP, sources + count, 1, why, sizeof(why));
	}
	return count;
}

void vw_app_level_name(const struct vw_source *source, const char *name, char *shown, int size)
{
	char path[VW_PATH];

	shown[0] = 0;
	if (!page.name || source->game == VW_GAME_HALO1)
		return;
	snprintf(path, sizeof(path), "%s/%s.map", source->folder, name);
	page.name(path, name, source->game == VW_GAME_HALO3, shown, (size_t)size);
}

/* the install file for a Vita that has no Warthog yet: one the player (or the app's package) put beside the app or
in the data folder. The updater's release list names it warthog.vpk; fetching it from a release is not done here */
int vw_app_package(char *path, int size)
{
	static const char *const places[] = { "%s/vita/warthog.vpk", "%s/warthog.vpk" };
	char folder[VW_PATH], *slash;
	size_t place;

	for (place = 0; place < sizeof(places) / sizeof(*places); place++)
	{
		snprintf(path, (size_t)size, places[place], page.data_root);
		if (vw_is_file(path))
			return 1;
	}
	snprintf(folder, sizeof(folder), "%s", page.executable);
	if ((slash = strrchr(folder, '/')) != NULL)
	{
		*slash = 0;
		snprintf(path, (size_t)size, "%s/warthog.vpk", folder);
		if (vw_is_file(path))
			return 1;
	}
	path[0] = 0;
	return 0;
}

/* ---------- the worker */

static int SDLCALL worker(void *argument)
{
	(void)argument;
	page.work(page.work_argument);
	SDL_SetAtomicInt(&page.working, 0);
	return 0;
}

static void job_wait(void *context)
{
	(void)context;
	if (page.thread)
	{
		SDL_WaitThread(page.thread, NULL);
		page.thread = NULL;
	}
}

static int job_busy(void *context)
{
	(void)context;
	return SDL_GetAtomicInt(&page.working);
}

static int job_start(void *context, void (*work)(void *argument), void *argument)
{
	if (job_busy(context))
		return 0;
	job_wait(context);
	page.work = work;
	page.work_argument = argument;
	SDL_SetAtomicInt(&page.working, 1);
	page.thread = SDL_CreateThread(worker, "vita wizard", NULL);
	if (!page.thread)
		SDL_SetAtomicInt(&page.working, 0);
	return page.thread != NULL;
}

/* ---------- the maker */

static void make_stop(void *context)
{
	(void)context;
	if (page.process)
	{
		SDL_KillProcess(page.process, true);
		SDL_WaitProcess(page.process, true, NULL);
		SDL_DestroyProcess(page.process);
		page.process = NULL;
	}
}

/* (the program ending by any way out of Setup: no maker is left running behind it) */
static void make_stop_at_exit(void)
{
	if (page.process)
		SDL_KillProcess(page.process, true);
}

static int make_start(void *context, const char *folder, const char *const *levels, int count, const char *const *environment)
{
	const char *arguments[VW_MAXIMUM_LEVELS + 4];
	SDL_Environment *inherited = SDL_CreateEnvironment(true);
	SDL_PropertiesID properties;
	int index;

	static int at_exit;

	make_stop(context);
	if (!at_exit)
	{
		at_exit = 1;
		atexit(make_stop_at_exit);
	}
	arguments[0] = page.executable;
	arguments[1] = "--make-vita-maps";
	arguments[2] = folder;
	for (index = 0; index < count; index++)
		arguments[3 + index] = levels[index];
	arguments[3 + count] = NULL;
	for (index = 0; inherited && environment[index]; index++)
	{
		char name[64];
		const char *equals = strchr(environment[index], '=');

		if (!equals || (size_t)(equals - environment[index]) >= sizeof(name))
			continue;
		snprintf(name, sizeof(name), "%.*s", (int)(equals - environment[index]), environment[index]);
		SDL_SetEnvironmentVariable(inherited, name, equals + 1, true);
	}
	properties = SDL_CreateProperties();
	SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
	if (inherited)
		SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, inherited);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
	page.process = SDL_CreateProcessWithProperties(properties);
	SDL_DestroyProperties(properties);
	if (inherited)
		SDL_DestroyEnvironment(inherited);
	page.used = 0;
	platform_log("launcher: the Vita page: making %d level%s into %s%s", count, count == 1 ? "" : "s", folder,
		page.process ? "" : " could not start");
	return page.process != NULL;
}

static int make_line(void *context, char *line, int size)
{
	SDL_IOStream *output = page.process ? SDL_GetProcessOutput(page.process) : NULL;
	char byte;

	(void)context;
	while (output && SDL_ReadIO(output, &byte, 1) == 1)
	{
		if (byte == '\n' || page.used + 1 >= sizeof(page.line))
		{
			page.line[page.used] = 0;
			page.used = 0;
			snprintf(line, (size_t)size, "%s", page.line);
			return 1;
		}
		if (byte != '\r')
			page.line[page.used++] = byte;
	}
	return 0;
}

static int make_running(void *context, int *exit_status)
{
	int status = 0;

	(void)context;
	if (!page.process)
	{
		*exit_status = page.exit_status;
		return 0;
	}
	if (!SDL_WaitProcess(page.process, false, &status))
		return 1;
	/* (its last lines are read before it is let go: one more turn) */
	if (SDL_GetProcessOutput(page.process) && SDL_GetIOStatus(SDL_GetProcessOutput(page.process)) == SDL_IO_STATUS_READY)
		return 1;
	SDL_DestroyProcess(page.process);
	page.process = NULL;
	page.exit_status = status;
	*exit_status = status;
	return 0;
}

/* ---------- the rest of the jobs */

static void job_pick(void *context, int action, const char *text)
{
	(void)context;
	page.pick_action = action;
	snprintf(page.pick_text, sizeof(page.pick_text), "%s", text);
}

static void job_import(void *context, const char *path)
{
	(void)context;
	snprintf(page.import_path, sizeof(page.import_path), "%s", path);
}

static double job_seconds(void *context)
{
	(void)context;
	return (double)SDL_GetTicks() / 1000.0;
}

static int job_kit_ready(void *context)
{
	(void)context;
	return halo2_files_kit_source();
}

/* ---------- the page */

int vita_wizard_page_open(const char *data_root, const char *xbox_maps, const char *executable, vita_wizard_name_proc name)
{
	struct vw_jobs jobs;

	vita_wizard_page_close();
	snprintf(page.data_root, sizeof(page.data_root), "%s", data_root);
	snprintf(page.xbox_maps, sizeof(page.xbox_maps), "%s", xbox_maps ? xbox_maps : "");
	snprintf(page.executable, sizeof(page.executable), "%s", executable);
	/* (a level is made again by another build: the version, the commit and this program's own size) */
	snprintf(page.build, sizeof(page.build), "%s %s %llu", build_identity_version(), build_identity_commit(),
		vw_file_size(executable));
	page.name = name;
	page.pick_action = 0;
	page.import_path[0] = 0;
	memset(&jobs, 0, sizeof(jobs));
	jobs.start = job_start;
	jobs.busy = job_busy;
	jobs.wait = job_wait;
	jobs.make_start = make_start;
	jobs.make_line = make_line;
	jobs.make_running = make_running;
	jobs.make_stop = make_stop;
	jobs.pick = job_pick;
	jobs.import_image = job_import;
	jobs.seconds = job_seconds;
	jobs.kit_ready = job_kit_ready;
	jobs.build = page.build;
	page.flow = vw_flow_open(&jobs, data_root);
	return page.flow != NULL;
}

void vita_wizard_page_close(void)
{
	if (page.flow)
		vw_flow_close(page.flow);
	page.flow = NULL;
	job_wait(NULL);
}

const struct vw_view *vita_wizard_page_view(void)
{
	if (page.flow)
		vw_flow_view(page.flow, &page.view);
	else
		memset(&page.view, 0, sizeof(page.view));
	return &page.view;
}

void vita_wizard_page_act(int action, int argument)
{
	if (page.flow)
		vw_flow_act(page.flow, action, argument);
}

void vita_wizard_page_cycle(int action, int argument, int step)
{
	if (page.flow)
		vw_flow_cycle(page.flow, action, argument, step);
}

int vita_wizard_page_back(void)
{
	return page.flow ? vw_flow_back(page.flow) : 0;
}

void vita_wizard_page_poll(void)
{
	if (page.flow)
		vw_flow_tick(page.flow);
}

int vita_wizard_page_wants_pick(const char **text)
{
	int action = page.pick_action;

	page.pick_action = 0;
	*text = page.pick_text;
	return action;
}

void vita_wizard_page_picked(int action, const char *path)
{
	if (page.flow)
		vw_flow_picked(page.flow, action, path);
}

int vita_wizard_page_wants_import(char *path, size_t size)
{
	if (!page.import_path[0])
		return 0;
	snprintf(path, size, "%s", page.import_path);
	page.import_path[0] = 0;
	return 1;
}

void vita_wizard_page_imported(void)
{
	/* (the sets found once a run are looked for again: the image's maps are new) */
	halo2_files_forget();
	if (page.flow)
		vw_flow_imported(page.flow);
}

void vita_wizard_page_typed(int key)
{
	if (page.flow)
		vw_flow_typed(page.flow, key);
}

const char *vita_wizard_page_status(int *good)
{
	return page.flow ? vw_flow_status(page.flow, good) : "";
}

#endif
