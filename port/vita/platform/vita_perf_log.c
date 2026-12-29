/*
VITA_PERF_LOG.C

The game's own frame timing hooks (halo_perf_log.h) on the Vita, in a test
build made with configure.py --vita-perf-log: HALO_PERF_LOG=n in env.txt
writes, every n frames presented, to halo.log:

  perf: the frame, and the main loop's parts a frame (the render's parts
        inside render);
  perf tick: a tick's parts, a tick (the objects' update's parts inside
        objects; the physics and the collision tests wherever in the tick);
  perf bipeds: the bipeds' update's parts, a tick;
  perf counts: draws, objects and models drawn a frame; objects and bipeds
        updated a tick;
  thread-times, core-load: the busy threads' run times a frame and each
        core's busy share (host/vita_fourth_core.c).

The tick runs on a thread of its own beside the render
(HALO_CONSOLE_TICK_OVERLAP), so each thread keeps its own phases: a thread
is told from another by where its stack is. Times are the system's process
clock (microseconds). Each hook that is on reads it once: with thousands of
collision tests a tick the log itself costs something, so compare frame
rates with a build without it.
*/

#include <psp2/kernel/processmgr.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_host.h"
#include "halo_perf_log.h"

#ifdef HALO_PERF_LOG

int halo_perf_log_on = 0;
unsigned long halo_perf_counters[NUMBER_OF_HALO_PERF_COUNTERS];

enum
{
	PERF_THREADS = 4,
	/* (a thread's stack is 2 MB at most: an address within this of one seen
	before is the same thread's) */
	PERF_STACK_SPAN = 0x200000
};

static struct perf_thread
{
	unsigned long stack;
	unsigned long long phase_start[NUMBER_OF_HALO_PERF_PHASES];
	unsigned long long phase_total[NUMBER_OF_HALO_PERF_PHASES];
	unsigned long phase_calls[NUMBER_OF_HALO_PERF_PHASES];
	int phase_depth[NUMBER_OF_HALO_PERF_PHASES];
	int render_part;
	unsigned long long render_part_start;
} perf_threads[PERF_THREADS];
static volatile long perf_thread_count;
static unsigned long perf_period, perf_frames;
static unsigned long long perf_frame_started, perf_frame_total, perf_frame_worst;
static int perf_known = -1;

static const char *const perf_phase_names[NUMBER_OF_HALO_PERF_PHASES] = {
	"tick", "render", "world", "objects", "transparent", "effects", "hud", "sound", "network", "present", "vsync_wait",
	"begin", "setup", "lens_flares", "screen_effect", "end", "render_sound", "occlusion_wait", "texture_wait",
	"units", "ai", "effects", "game_engine", "objects", "physics", "collision", "netcode",
	"bipeds", "vehicles", "weapons", "items", "projectiles", "other_types", "damage", "nodes", "functions", "lights",
	"activation", "garbage",
	"local", "remote", "unit", "movement", "physics", "animation", "collision",
	"visibility", "sky", "lights_setup", "structure_setup", "lightmaps", "lights", "decals", "textures", "shine", "fog",
	"detail_objects", "debug",
	"first_person", "models", "shadows", "markers",
	"interface", "flash", "widgets",
	"p0", "p1", "p2", "p3", "p4", "p5", "p6", "p7",
};

/* the calling thread's record (the last one for a fifth thread) */
static struct perf_thread *perf_thread(void)
{
	unsigned long here = (unsigned long)&here;
	long index, count = perf_thread_count;

	for (index = 0; index < count; index++)
		if (here - perf_threads[index].stack + PERF_STACK_SPAN < 2 * PERF_STACK_SPAN)
			return &perf_threads[index];
	index = __atomic_fetch_add(&perf_thread_count, 1, __ATOMIC_ACQ_REL);
	if (index >= PERF_THREADS)
	{
		__atomic_store_n(&perf_thread_count, PERF_THREADS, __ATOMIC_RELEASE);
		return &perf_threads[PERF_THREADS - 1];
	}
	perf_threads[index].stack = here;
	perf_threads[index].render_part = -1;
	return &perf_threads[index];
}

void halo_perf_begin(int phase)
{
	struct perf_thread *thread = perf_thread();

	if (HALO_PERF_PHASE_OUTSIDE(phase, thread->phase_depth))
		return;
	if (thread->phase_depth[phase]++)
		return;
	thread->phase_calls[phase]++;
	thread->phase_start[phase] = sceKernelGetProcessTimeWide();
}

void halo_perf_end(int phase)
{
	struct perf_thread *thread = perf_thread();

	if (HALO_PERF_PHASE_OUTSIDE(phase, thread->phase_depth))
		return;
	if (thread->phase_depth[phase] <= 0 || --thread->phase_depth[phase])
		return;
	thread->phase_total[phase] += sceKernelGetProcessTimeWide() - thread->phase_start[phase];
}

void halo_perf_render_part(int phase)
{
	struct perf_thread *thread = perf_thread();
	unsigned long long now = sceKernelGetProcessTimeWide();

	if (thread->render_part >= 0)
		thread->phase_total[thread->render_part] += now - thread->render_part_start;
	thread->render_part = phase >= 0 && phase < NUMBER_OF_HALO_PERF_PHASES ? phase : -1;
	thread->render_part_start = now;
}

int halo_perf_render_part_now(void)
{
	return halo_perf_log_on ? perf_thread()->render_part : -1;
}

/* the renderer's layer (d3d8_gxm.c): the time the game's thread spent inside
its calls, and its draws, by the render's part running */
enum { PERF_LAYER_PARTS = _halo_perf_render_hud - _halo_perf_render_world + 2 };
static unsigned long long perf_layer_time[PERF_LAYER_PARTS];
static unsigned long perf_layer_calls[PERF_LAYER_PARTS], perf_layer_draws[PERF_LAYER_PARTS];

static int perf_layer_part(void)
{
	int part = perf_thread()->render_part;

	return part >= _halo_perf_render_world && part <= _halo_perf_render_hud ? part - _halo_perf_render_world : PERF_LAYER_PARTS - 1;
}

void vita_perf_log_layer_time(unsigned long long microseconds)
{
	int part = perf_layer_part();

	perf_layer_time[part] += microseconds;
	perf_layer_calls[part]++;
}

void vita_perf_log_layer_draw(void)
{
	perf_layer_draws[perf_layer_part()]++;
}

static void vita_perf_log_layer(double per_frame)
{
	static char line[600];
	int n, part;

	n = snprintf(line, sizeof(line), "perf layer (the renderer's calls on the game's thread: ms/frame, calls, draws a frame):");
	for (part = 0; part < PERF_LAYER_PARTS; part++)
		n += snprintf(line + n, sizeof(line) - (size_t)n, " | %s %.2f %.0f %.0f",
			part == PERF_LAYER_PARTS - 1 ? "other" : perf_phase_names[_halo_perf_render_world + part],
			(double)perf_layer_time[part] / 1000.0 * per_frame, (double)perf_layer_calls[part] * per_frame,
			(double)perf_layer_draws[part] * per_frame);
	vita_host_log(line);
	memset(perf_layer_time, 0, sizeof(perf_layer_time));
	memset(perf_layer_calls, 0, sizeof(perf_layer_calls));
	memset(perf_layer_draws, 0, sizeof(perf_layer_draws));
}

static double perf_total(int phase)
{
	unsigned long long total = 0;
	long index;

	for (index = 0; index < PERF_THREADS; index++)
		total += perf_threads[index].phase_total[phase];
	return (double)total / 1000.0;
}

static unsigned long perf_calls(int phase)
{
	unsigned long total = 0;
	long index;

	for (index = 0; index < PERF_THREADS; index++)
		total += perf_threads[index].phase_calls[phase];
	return total;
}

static int perf_add(char *line, int n, int size, int first, int last, double per)
{
	int phase;

	for (phase = first; phase <= last; phase++)
		n += snprintf(line + n, (size_t)(size - n), " | %s %.2f", perf_phase_names[phase], perf_total(phase) * per);
	return n;
}

static void perf_report(void)
{
	static char line[1200];
	double per_frame = 1.0 / (double)perf_frames;
	unsigned long ticks = halo_perf_counters[_halo_perf_ticks];
	double per_tick = ticks ? 1.0 / (double)ticks : 0.0;
	double frame = (double)perf_frame_total / 1000.0 * per_frame;
	int n;
	long index;

	n = snprintf(line, sizeof(line), "perf (ms/frame, %lu frames, %.1f fps, worst frame %.1f ms, %.2f ticks/frame): frame %.2f",
		perf_frames, frame > 0.0 ? 1000.0 / frame : 0.0, (double)perf_frame_worst / 1000.0, (double)ticks * per_frame, frame);
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_tick, _halo_perf_render, per_frame);
	n += snprintf(line + n, sizeof(line) - (size_t)n, " [");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_render_world, _halo_perf_render_hud, per_frame);
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_render_begin, _halo_perf_render_sound, per_frame);
	n += snprintf(line + n, sizeof(line) - (size_t)n, " ]");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_sound, _halo_perf_vsync_wait, per_frame);
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_occlusion_wait, _halo_perf_texture_wait, per_frame);
	vita_host_log(line);

	n = snprintf(line, sizeof(line), "perf tick (ms/tick, %lu ticks): tick %.2f", ticks, perf_total(_halo_perf_tick) * per_tick);
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_tick_units, _halo_perf_tick_objects, per_tick);
	n += snprintf(line + n, sizeof(line) - (size_t)n, " [");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_objects_bipeds, _halo_perf_objects_garbage, per_tick);
	n += snprintf(line + n, sizeof(line) - (size_t)n, " ]");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_tick_physics, _halo_perf_tick_netcode, per_tick);
	n += snprintf(line + n, sizeof(line) - (size_t)n, " | collision tests %.1f a tick, physics updates %.1f",
		(double)perf_calls(_halo_perf_tick_collision) * per_tick, (double)perf_calls(_halo_perf_tick_physics) * per_tick);
	vita_host_log(line);

	n = snprintf(line, sizeof(line), "perf bipeds (ms/tick):");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_bipeds_local, _halo_perf_bipeds_collision, per_tick);
	vita_host_log(line);

	n = snprintf(line, sizeof(line), "perf world (ms/frame, inside world):");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_world_visibility, _halo_perf_world_debug, per_frame);
	n += snprintf(line + n, sizeof(line) - (size_t)n, "; objects:");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_objects_first_person, _halo_perf_objects_markers, per_frame);
	n += snprintf(line + n, sizeof(line) - (size_t)n, "; hud:");
	n = perf_add(line, n, (int)sizeof(line), _halo_perf_hud_interface, _halo_perf_hud_widgets, per_frame);
	vita_host_log(line);
	vita_perf_log_layer(per_frame);
	if (perf_calls(_halo_perf_probe_0) + perf_calls(_halo_perf_probe_1) + perf_calls(_halo_perf_probe_2) + perf_calls(_halo_perf_probe_3) +
		perf_calls(_halo_perf_probe_4) + perf_calls(_halo_perf_probe_5) + perf_calls(_halo_perf_probe_6) + perf_calls(_halo_perf_probe_7))
	{
		int probe;

		n = snprintf(line, sizeof(line), "perf probes (ms/frame, calls a frame):");
		for (probe = _halo_perf_probe_0; probe <= _halo_perf_probe_7; probe++)
			n += snprintf(line + n, sizeof(line) - (size_t)n, " | %s %.2f %.1f", perf_phase_names[probe], perf_total(probe) * per_frame,
				(double)perf_calls(probe) * per_frame);
		vita_host_log(line);
	}
	{
		/* (host/vita_getenv.c) the settings' lookups since the last line, both threads' */
		extern unsigned long vita_getenv_calls, vita_getenv_asked;
		static unsigned long calls_before, asked_before;

		snprintf(line, sizeof(line), "perf settings: a frame: lookups %.0f, of them asked of the library %.0f",
			(double)(vita_getenv_calls - calls_before) * per_frame, (double)(vita_getenv_asked - asked_before) * per_frame);
		vita_host_log(line);
		calls_before = vita_getenv_calls;
		asked_before = vita_getenv_asked;
	}
	snprintf(line, sizeof(line), "perf culling: a frame: buckets %.0f, pairings %.0f, triangles %.0f, surfaces %.0f",
		(double)halo_perf_counters[_halo_perf_culling_buckets] * per_frame,
		(double)halo_perf_counters[_halo_perf_culling_pairings] * per_frame,
		(double)halo_perf_counters[_halo_perf_culling_triangles] * per_frame,
		(double)halo_perf_counters[_halo_perf_structure_surfaces] * per_frame);
	vita_host_log(line);

	snprintf(line, sizeof(line), "perf counts: a frame: draws %.0f, objects %.0f, models %.0f (%.0f at the high detail), texture loads %.2f, "
		"screen effect passes %.1f, visibility tests %.1f; a tick: objects updated %.0f, bipeds %.1f (local %.1f, remote %.1f, dead %.1f)",
		(double)halo_perf_counters[_halo_perf_draws] * per_frame, (double)halo_perf_counters[_halo_perf_objects] * per_frame,
		(double)halo_perf_counters[_halo_perf_models] * per_frame, (double)halo_perf_counters[_halo_perf_models_high_lod] * per_frame,
		(double)halo_perf_counters[_halo_perf_texture_loads] * per_frame,
		(double)halo_perf_counters[_halo_perf_screen_effect_passes] * per_frame,
		(double)halo_perf_counters[_halo_perf_visibility_tests] * per_frame,
		(double)halo_perf_counters[_halo_perf_objects_updated] * per_tick, (double)halo_perf_counters[_halo_perf_bipeds_updated] * per_tick,
		(double)halo_perf_counters[_halo_perf_bipeds_local_updated] * per_tick,
		(double)halo_perf_counters[_halo_perf_bipeds_remote_updated] * per_tick,
		(double)halo_perf_counters[_halo_perf_bipeds_dead_updated] * per_tick);
	vita_host_log(line);

	/* the watched threads' run times a frame and the cores' busy shares (host/vita_fourth_core.c) */
	vita_host_thread_times_report(perf_frames);

	/* (the other thread may be inside a phase: its start and depth stay) */
	for (index = 0; index < PERF_THREADS; index++)
	{
		memset(perf_threads[index].phase_total, 0, sizeof(perf_threads[index].phase_total));
		memset(perf_threads[index].phase_calls, 0, sizeof(perf_threads[index].phase_calls));
	}
	memset(halo_perf_counters, 0, sizeof(halo_perf_counters));
	perf_frames = 0;
	perf_frame_total = 0;
	perf_frame_worst = 0;
}

/* once each pass of the main loop, at its end */
void halo_perf_frame(void)
{
	unsigned long long now;

	if (perf_known < 0)
	{
		const char *setting = getenv("HALO_PERF_LOG");

		perf_period = setting ? strtoul(setting, NULL, 10) : 0;
		perf_known = perf_period > 0;
		if (perf_known)
		{
			char line[120];

			snprintf(line, sizeof(line), "perf: timing on, lines every %lu frames (HALO_PERF_LOG): times in ms", perf_period);
			vita_host_log(line);
			/* (the game's thread, for the threads' run times with each report) */
			vita_host_thread_watch("game");
			halo_perf_log_on = 1;
		}
	}
	if (!perf_known)
		return;
	now = sceKernelGetProcessTimeWide();
	if (perf_frame_started)
	{
		unsigned long long frame = now - perf_frame_started;

		/* (a map's load, a pause over 2 s: not a frame of the game's) */
		if (frame <= 2000000ull)
		{
			perf_frames++;
			perf_frame_total += frame;
			if (frame > perf_frame_worst)
				perf_frame_worst = frame;
		}
		if (perf_frames >= perf_period)
			perf_report();
	}
	perf_frame_started = now;
}

#endif
