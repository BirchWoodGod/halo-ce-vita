/*
VITA_FAST_PATHS.C

The game's faster forms of the render's hottest math (HALO_CONSOLE_FAST_PATHS:
the game's port/linux/include/console_fast_paths.h): which are on, and the
checks' counts. All five on by default (31) since 2026-12-08: on the dev Vita
they checked 0 different in millions of calls each (VERIFY, the threaded and
the single-threaded tick), the frozen draw hash held across 0 and 31, and the
game thread's render went 35.9 -> 34.5 ms a frame in the b30 fight. 0 turns
them off:

HALO_FAST_PATHS=<mask>   1 the node matrices composed in NEON (render_model),
                         2 the skinning constants built in NEON, 4 an
                         object's level of detail pixels found once a frame
                         (only with the render's view of the objects drawn,
                         HALO_RENDER_VIEW, or no tick beside the render), 8 a
                         model's parts kept from its first walk of the tag
                         data, 16 a bitmap's texture cache entry kept for the
                         render's next asks of it; 31 = all
HALO_FAST_PATHS_VERIFY=1 each is also done the game's way and compared (a
                         check, never for play): "fast paths: checked" lines
HALO_FAST_PATHS_AB=n     on for n frames, off for n (a check: the worker's draw
                         hash, HALO_WORKER_HASH=1, names each frame's mode)

The mask a frame uses is chosen when the frame before it is presented
(vita_fast_paths_frame_end, from d3d8_gxm.c's Present), so it never changes
inside a frame.
*/

#include <stdlib.h>

void platform_log(const char *format, ...);

#define FAST_PATHS_VERIFY 0x100
#define FAST_PATHS_COUNTED 5

static int fast_paths_read;
static unsigned long fast_paths_mask, fast_paths_now;
static long fast_paths_ab;
static unsigned long checked[FAST_PATHS_COUNTED], different[FAST_PATHS_COUNTED];

static void fast_paths_setup(void)
{
	const char *setting = getenv("HALO_FAST_PATHS");
	const char *verify = getenv("HALO_FAST_PATHS_VERIFY");
	const char *ab = getenv("HALO_FAST_PATHS_AB");

	fast_paths_read = 1;
	fast_paths_mask = setting && *setting ? strtoul(setting, NULL, 0) & 0xFF : 31;
	if (fast_paths_mask && verify && atoi(verify))
		fast_paths_mask |= FAST_PATHS_VERIFY;
	fast_paths_ab = fast_paths_mask && ab ? atol(ab) : 0;
	fast_paths_now = fast_paths_mask;
	if (fast_paths_mask)
		platform_log("fast paths: 0x%lx%s%s (HALO_FAST_PATHS)", fast_paths_mask & 0xFF,
			fast_paths_mask & FAST_PATHS_VERIFY ? ", each checked (VERIFY)" : "",
			fast_paths_ab ? ", on and off by turns (AB)" : "");
}

unsigned long console_fast_paths(void)
{
	if (!fast_paths_read)
		fast_paths_setup();
	return fast_paths_now;
}

void console_fast_paths_checked(unsigned long path, int same)
{
	int slot = path == 1 ? 0 : path == 2 ? 1 : path == 4 ? 2 : path == 8 ? 3 : 4;

	checked[slot]++;
	if (!same)
		different[slot]++;
}

/* the mask this frame used (the worker's draw hash line), and the next
frame's chosen */
unsigned long vita_fast_paths_frame_end(unsigned long frame)
{
	unsigned long used;

	if (!fast_paths_read)
		fast_paths_setup();
	used = fast_paths_now & 0xFF;
	if (fast_paths_ab > 0)
		fast_paths_now = ((frame + 1) / (unsigned long)fast_paths_ab) & 1 ? 0 : fast_paths_mask;
	if ((fast_paths_mask & 0x10) && frame % 300 == 299)
	{
		/* (xbox_texture_cache.c) */
		extern unsigned long texture_cache_kept_asks, texture_cache_kept_taken;

		platform_log("fast paths: texture lookups %lu asked, %lu (%.1f%%) from the kept entries", texture_cache_kept_asks,
			texture_cache_kept_taken, texture_cache_kept_asks ? 100.0 * texture_cache_kept_taken / texture_cache_kept_asks : 0.0);
		texture_cache_kept_asks = texture_cache_kept_taken = 0;
	}
	if ((fast_paths_mask & FAST_PATHS_VERIFY) && frame % 300 == 299)
		platform_log("fast paths: checked node compose %lu (%lu different), skinning %lu (%lu different), "
			"model parts %lu (%lu different), lod pixels %lu (%lu different), texture lookups %lu (%lu different)",
			checked[0], different[0], checked[1], different[1], checked[3], different[3], checked[2], different[2],
			checked[4], different[4]);
	return used;
}
