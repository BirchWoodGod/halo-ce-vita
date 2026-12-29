/*
VITA_FOURTH_CORE.C

The Vita's fourth core (CPU 3: affinity 0x80000, SCE_KERNEL_CPU_MASK_SYSTEM)
for the port's background work, and the threads' run times in halo.log.

The system keeps the fourth core for its own processes. A thread of a game
asks for it with sceKernelChangeThreadCpuAffinityMask(thread, 0x80000); the
kernel's thread manager refuses that mask to a game application unless a
kernel plugin lifts the check (GrapheneCt's CapUnlocker, earlier
CoreUnlocker80000H, hooks SceKernelThreadMgr's affinity test for it), and
Vita3K refuses it too (SCE_KERNEL_ERROR_ILLEGAL_CPU_AFFINITY_MASK). So each
helper asks, reads its mask back, and stays where it was when refused or
given another mask.

"Fourth core helpers" (VITA SETUP's row, tuning.fourth_core_helpers;
env.txt's HALO_CPU3_AUX for a run; read at start-up) has the levels of
Bruno Santana's modified build of Halo CE Vita, whose setting this follows
(he found the fourth core usable with CapUnlocker, and the whole tick there
too much for it: the fourth core above 90% and the game at 10-15 FPS).
Off, the default until the hardware says what the others are worth.
Audio (1): the sound mixer (SDL's audio thread, moved as it is made:
vita_main.c's sceKernelCreateThread) there. All async (2): the mixer and
the work no frame waits for each time - GXM's display queue thread, which
does little but at priority 64 puts one of the game's threads off each
time it wakes (HALO_FOURTH_CORE_DISPLAY=0 leaves it on cores 0-2, a test),
the shader compiler's background compiles, the old shader cache's clean-up
and the texture decoder. (Halo CE Vita also moved its cache file thread,
its map decompression, its checkpoint writer, its log writer and its bots'
path search: this port's game has no such threads of the port's.) The
system's processes share the fourth core (about 10-15% of it while a game
plays, as reported when the plugin came out): a helper there is late at
worst. The game's thread, the render worker and the tick stay on cores
0-2. HALO_AUDIO_CORE (0-2, 4-6) places the mixer on the game's cores
whatever the level, when it is not moved.

The run times: the threads named here (the helpers and the game's busy
threads: the game thread, the render worker, the tick, the mixer, the
display queue) have their kernel run time (runClocks, microseconds) logged
with each frame-timing line (Performance logging) as milliseconds a frame,
with the core each last ran on, and each core's busy share from the
kernel's idle clocks, the fourth core's included (vita_cpu.c's, once a
second, are the overlay's).
*/

#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_host.h"

#define FOURTH_CORE_MASK 0x80000 /* SCE_KERNEL_CPU_MASK_SYSTEM */
#define MAXIMUM_WATCHED 16

static struct
{
	char role[24];
	SceUID thread;
	/* runClocks at the last report */
	unsigned long long run;
	/* on the fourth core (it asked and was given it) */
	int fourth;
	/* filled in (a report skips an entry still being written) */
	volatile int ready;
} watched[MAXIMUM_WATCHED];
static volatile int watched_count;

static SceKernelSystemInfo previous_system;
static unsigned long long previous_report;
static int have_previous_system;

/* (the game's settings: port_config.c) */
const char *config_string(const char *name);

/* Fourth core helpers' level: 0 off, 1 audio, 2 all async (VITA SETUP's
FOURTH CORE HELPERS, tuning.fourth_core_helpers: "off", "audio" or "all";
env.txt's HALO_CPU3_AUX sets it for a run, by its number as before; read
once, by the renderer's start on the game's thread, before any helper asks) */
int vita_host_fourth_core_level(void)
{
	static int level = -1;

	if (level < 0)
	{
		const char *setting = config_string("tuning.fourth_core_helpers");
		int read = !strcmp(setting, "audio") ? 1 : !strcmp(setting, "all") ? 2 : atoi(setting);

		level = read < 0 ? 0 : read > 2 ? 2 : read;
	}
	return level;
}

static int watch(const char *role, int fourth)
{
	SceUID self = sceKernelGetThreadId();
	int index, count = __atomic_load_n(&watched_count, __ATOMIC_ACQUIRE);

	for (index = 0; index < count; index++)
		if (__atomic_load_n(&watched[index].ready, __ATOMIC_ACQUIRE) && watched[index].thread == self)
		{
			watched[index].fourth = fourth;
			return index;
		}
	index = __atomic_fetch_add(&watched_count, 1, __ATOMIC_ACQ_REL);
	if (index >= MAXIMUM_WATCHED)
	{
		__atomic_store_n(&watched_count, MAXIMUM_WATCHED, __ATOMIC_RELEASE);
		return -1;
	}
	snprintf(watched[index].role, sizeof(watched[index].role), "%s", role);
	watched[index].thread = self;
	watched[index].fourth = fourth;
	{
		SceKernelThreadInfo info;

		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		watched[index].run = sceKernelGetThreadInfo(self, &info) >= 0 ? info.runClocks : 0;
	}
	__atomic_store_n(&watched[index].ready, 1, __ATOMIC_RELEASE);
	return index;
}

void vita_host_thread_watch(const char *role)
{
	watch(role, 0);
}

/* a thread made but not yet started (the sound mixer, which SDL makes:
vita_main.c's sceKernelCreateThread) onto the fourth core: asked, its mask
read back, and put back as it was when refused or given another mask, as
the calling thread's below. 3 when it moved, -1 when it stays */
int vita_host_fourth_core_move_thread(int thread, const char *role)
{
	int before = sceKernelGetThreadCpuAffinityMask(thread);
	int result = sceKernelChangeThreadCpuAffinityMask(thread, FOURTH_CORE_MASK);
	int after = sceKernelGetThreadCpuAffinityMask(thread);
	char message[200];

	if (result >= 0 && after == FOURTH_CORE_MASK)
	{
		snprintf(message, sizeof(message), "fourth core: %s on core 3 (affinity 0x%x, was 0x%x)", role, (unsigned)after,
			(unsigned)before);
		vita_host_log(message);
		return 3;
	}
	if (after != before && before >= 0)
		sceKernelChangeThreadCpuAffinityMask(thread, before);
	snprintf(message, sizeof(message), "fourth core: %s (0x%08x, asked 0x%x, given 0x%x): %s stays on cores 0-2 "
		"(affinity 0x%x)", result < 0 ? "not allowed" : "another mask", (unsigned)result, FOURTH_CORE_MASK, (unsigned)after,
		role, (unsigned)before);
	vita_host_log(message);
	return -1;
}

/* the calling thread onto the fourth core, whatever the setting: 3 when it
moved, -1 when it stays (it is watched either way) */
int vita_host_fourth_core_move(const char *role)
{
	SceUID self = sceKernelGetThreadId();
	int before = sceKernelGetThreadCpuAffinityMask(self);
	int result = sceKernelChangeThreadCpuAffinityMask(self, FOURTH_CORE_MASK);
	int after = sceKernelGetThreadCpuAffinityMask(self);
	char message[200];

	if (result >= 0 && after == FOURTH_CORE_MASK)
	{
		/* (the core it runs on now says the move happened: a thread is
		never left on a core its mask leaves out) */
		snprintf(message, sizeof(message), "fourth core: %s on core 3 (affinity 0x%x, was 0x%x; running on cpu %d)", role,
			(unsigned)after, (unsigned)before, sceKernelGetCpuId());
		vita_host_log(message);
		watch(role, 1);
		return 3;
	}
	/* refused, or another mask given: the one it had */
	if (after != before && before >= 0)
		sceKernelChangeThreadCpuAffinityMask(self, before);
	if (result < 0)
		snprintf(message, sizeof(message), "fourth core: not allowed (0x%08x): %s stays on %s (affinity 0x%x)",
			(unsigned)result, role, before > 0 && before != 0x70000 ? "its core" : "cores 0-2", (unsigned)before);
	else
		snprintf(message, sizeof(message), "fourth core: asked 0x%x, given 0x%x: %s stays on %s (affinity 0x%x)",
			FOURTH_CORE_MASK, (unsigned)after, role, before > 0 && before != 0x70000 ? "its core" : "cores 0-2",
			(unsigned)before);
	vita_host_log(message);
	watch(role, 0);
	return -1;
}

/* the calling thread onto the fourth core if Fourth core helpers is at
`level` or above */
int vita_host_fourth_core_join(const char *role, int level)
{
	if (vita_host_fourth_core_level() < level)
	{
		char message[200];

		snprintf(message, sizeof(message), "fourth core: %s stays on cores 0-2 (VITA SETUP > FOURTH CORE HELPERS: "
			"%s)", role, vita_host_fourth_core_level() ? "Audio" : "Off");
		vita_host_log(message);
		watch(role, 0);
		return -1;
	}
	return vita_host_fourth_core_move(role);
}

/* the calling thread, on the fourth core, off it to cores 0-2 (aside) or
back (not): 1 when its mask changed. The sound mixer while the loading
screen's chant plays (dsound_sdl.c): a map's load keeps the fourth core
busy (the cache file thread at 77-86% of it in insider.20 and .21 testers'
logs at All async, cores 0-2 under 20%), and the chant's mixes came late
there - crackle; nothing played during loads before insider.21 */
int vita_host_fourth_core_step_aside(int aside)
{
	SceUID self = sceKernelGetThreadId();
	int mask = aside ? 0x70000 : FOURTH_CORE_MASK;

	if (sceKernelGetThreadCpuAffinityMask(self) == mask)
		return 0;
	return sceKernelChangeThreadCpuAffinityMask(self, mask) >= 0;
}

/* with each frame-timing line: the watched threads' run time a frame, and
the cores' busy shares, since the last */
void vita_host_thread_times_report(unsigned long frames)
{
	char line[1000];
	int length, index, shown = 0, count = __atomic_load_n(&watched_count, __ATOMIC_ACQUIRE);
	unsigned long long now = sceKernelGetProcessTimeWide(), fourth_total = 0;
	SceKernelSystemInfo system;

	if (!frames)
		return;
	if (count > MAXIMUM_WATCHED)
		count = MAXIMUM_WATCHED;
	length = snprintf(line, sizeof(line), "thread-times (ms/frame, %lu frames)", frames);
	for (index = 0; index < count; index++)
	{
		SceKernelThreadInfo info;
		unsigned long long run;

		if (!__atomic_load_n(&watched[index].ready, __ATOMIC_ACQUIRE))
			continue;
		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if (sceKernelGetThreadInfo(watched[index].thread, &info) < 0)
			continue;
		run = info.runClocks >= watched[index].run ? info.runClocks - watched[index].run : 0;
		watched[index].run = info.runClocks;
		if (watched[index].fourth)
			fourth_total += run;
		if (length < (int)sizeof(line))
			length += snprintf(line + length, sizeof(line) - (size_t)length, "%s %s %.2f [cpu %d%s]",
				shown++ ? " |" : ":", watched[index].role, (double)run / 1000.0 / (double)frames,
				(int)info.lastExecutedCpuId, watched[index].fourth ? ", core 3" : "");
	}
	vita_host_log(line);

	memset(&system, 0, sizeof(system));
	system.size = sizeof(system);
	/* (Vita3K answers with nothing filled in: no core active) */
	if (sceKernelGetSystemInfo(&system) < 0 || !(system.activeCpuMask & 0xf000f))
	{
		have_previous_system = 0;
		snprintf(line, sizeof(line), "core-load: unknown (no idle clocks); fourth core helpers %.2f ms/frame",
			(double)fourth_total / 1000.0 / (double)frames);
		vita_host_log(line);
		return;
	}
	if (have_previous_system && now > previous_report)
	{
		unsigned long long elapsed = now - previous_report;
		unsigned int core;

		length = snprintf(line, sizeof(line), "core-load (busy %% over %.1f s):", (double)elapsed / 1e6);
		for (core = 0; core < 4; core++)
		{
			unsigned long long old_idle = previous_system.cpuInfo[core].idleClock, idle = system.cpuInfo[core].idleClock;

			if (idle < old_idle || (idle - old_idle > elapsed && idle - old_idle - elapsed > 2000u))
				length += snprintf(line + length, sizeof(line) - (size_t)length, " core%u ?", core);
			else
				length += snprintf(line + length, sizeof(line) - (size_t)length, " core%u %u%%", core,
					idle - old_idle >= elapsed ? 0u : (unsigned)(100 - (idle - old_idle) * 100 / elapsed));
		}
		snprintf(line + length, sizeof(line) - (size_t)length, "; active mask 0x%x; fourth core helpers %.2f ms/frame",
			(unsigned)system.activeCpuMask, (double)fourth_total / 1000.0 / (double)frames);
		vita_host_log(line);
	}
	previous_system = system;
	previous_report = now;
	have_previous_system = 1;
}

/* the frame-hitch line's cores (main.c, at each frame's end): each core's
busy share since the last frame's end, from the kernel's idle clocks (one
call a frame), and the watched threads' run times since their last sample
(taken every fourth frame, and after a hitch's report: the window, which
holds the hitch's frame, is named). A hitch whose game thread waited shows
which core was busy meanwhile and with what: the fourth core's helpers
behind a map copy's decompression, or the system there. `describe` 0: the
samples only. The line's length, 0 when the kernel gives no idle clocks
(Vita3K) */
int vita_host_frame_cores(char *line, int size, int describe)
{
	static SceKernelSystemInfo previous;
	static unsigned long long previous_time, threads_time, frames;
	static unsigned long long thread_run[MAXIMUM_WATCHED];
	static int have_previous;
	SceKernelSystemInfo system;
	unsigned long long now = sceKernelGetProcessTimeWide();
	int length = 0, count = __atomic_load_n(&watched_count, __ATOMIC_ACQUIRE), index, sample_threads;

	if (count > MAXIMUM_WATCHED)
		count = MAXIMUM_WATCHED;
	memset(&system, 0, sizeof(system));
	system.size = sizeof(system);
	if (sceKernelGetSystemInfo(&system) < 0 || !(system.activeCpuMask & 0xf000f))
	{
		have_previous = 0;
		return 0;
	}
	if (describe && line && size > 0 && have_previous && now > previous_time)
	{
		unsigned long long elapsed = now - previous_time;
		unsigned int core;
		int shown = 0;

		length = snprintf(line, (size_t)size, "busy over %.1f ms:", (double)elapsed / 1000.0);
		for (core = 0; core < 4 && length < size; core++)
		{
			unsigned long long old_idle = previous.cpuInfo[core].idleClock, idle = system.cpuInfo[core].idleClock;

			if (idle < old_idle || (idle - old_idle > elapsed && idle - old_idle - elapsed > 2000u))
				length += snprintf(line + length, (size_t)(size - length), " core%u ?", core);
			else
				length += snprintf(line + length, (size_t)(size - length), " core%u %u%%", core,
					idle - old_idle >= elapsed ? 0u : (unsigned)(100 - (idle - old_idle) * 100 / elapsed));
		}
		if (threads_time && length < size)
			length += snprintf(line + length, (size_t)(size - length), "; threads' run over the last %.1f ms",
				(double)(now - threads_time) / 1000.0);
		for (index = 0; index < count && threads_time && length < size; index++)
		{
			SceKernelThreadInfo info;
			unsigned long long run;

			if (!__atomic_load_n(&watched[index].ready, __ATOMIC_ACQUIRE))
				continue;
			memset(&info, 0, sizeof(info));
			info.size = sizeof(info);
			if (sceKernelGetThreadInfo(watched[index].thread, &info) < 0)
				continue;
			run = info.runClocks >= thread_run[index] ? info.runClocks - thread_run[index] : 0;
			/* (a thread that ran under a millisecond is left out) */
			if (run >= 1000u)
				length += snprintf(line + length, (size_t)(size - length), "%s %s %.1f ms%s", shown++ ? "," : ":",
					watched[index].role, (double)run / 1000.0, watched[index].fourth ? " [core 3]" : "");
		}
		if (length >= size)
			line[size - 1] = 0;
	}
	previous = system;
	previous_time = now;
	have_previous = 1;
	sample_threads = describe || !(frames++ & 3) || !threads_time;
	if (sample_threads)
	{
		for (index = 0; index < count; index++)
		{
			SceKernelThreadInfo info;

			if (!__atomic_load_n(&watched[index].ready, __ATOMIC_ACQUIRE))
				continue;
			memset(&info, 0, sizeof(info));
			info.size = sizeof(info);
			if (sceKernelGetThreadInfo(watched[index].thread, &info) >= 0)
				thread_run[index] = info.runClocks;
		}
		threads_time = now;
	}
	return length;
}

/* (debug) HALO_CORE3_PROBE=1: other ways to the fourth core than moving a
running thread, tried once at start and logged: a thread made with core 3 in
its mask (alone, and with cores 0-2), and the game thread's own mask widened
to all four. A thread made runs a busy half second and notes each core it
ran on */
static volatile unsigned int probe_cores_seen;

static int probe_entry(SceSize size, void *argument)
{
	unsigned long long until = sceKernelGetProcessTimeWide() + 500000;

	(void)size;
	(void)argument;
	while (sceKernelGetProcessTimeWide() < until)
		__atomic_fetch_or(&probe_cores_seen, 1u << (sceKernelGetCpuId() & 7), __ATOMIC_RELAXED);
	return 0;
}

void vita_host_fourth_core_probe(void)
{
	static const int masks[] = { FOURTH_CORE_MASK, 0xF0000, 0 };
	const char *setting = getenv("HALO_CORE3_PROBE");
	char message[200];
	unsigned int index;
	SceUID self = sceKernelGetThreadId();
	int before, result, after;

	if (!setting || !atoi(setting))
		return;
	for (index = 0; index < sizeof(masks) / sizeof(*masks); index++)
	{
		SceUID thread = sceKernelCreateThread("core3 probe", probe_entry, 0x10000100, 0x4000, 0, masks[index], NULL);
		int started = -1, mask = -1;

		probe_cores_seen = 0;
		if (thread >= 0)
		{
			mask = sceKernelGetThreadCpuAffinityMask(thread);
			started = sceKernelStartThread(thread, 0, NULL);
			if (started >= 0)
				sceKernelWaitThreadEnd(thread, NULL, NULL);
			sceKernelDeleteThread(thread);
		}
		snprintf(message, sizeof(message), "core3 probe: a thread made with mask 0x%x: 0x%08x, its mask 0x%x, start 0x%08x, "
			"ran on cores 0x%x", (unsigned)masks[index], (unsigned)thread, (unsigned)mask, (unsigned)started,
			probe_cores_seen);
		vita_host_log(message);
	}
	before = sceKernelGetThreadCpuAffinityMask(self);
	result = sceKernelChangeThreadCpuAffinityMask(self, 0xF0000);
	after = sceKernelGetThreadCpuAffinityMask(self);
	snprintf(message, sizeof(message), "core3 probe: the game thread's mask 0x%x -> 0xf0000: 0x%08x, now 0x%x",
		(unsigned)before, (unsigned)result, (unsigned)after);
	vita_host_log(message);
	if (after != before && before >= 0)
		sceKernelChangeThreadCpuAffinityMask(self, before);
}
