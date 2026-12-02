/* tools/test_bgfx_telemetry.py's program: port/linux/src/bgfx_telemetry.h
fed the frame times and compiles given as arguments, its numbers printed.

	bgfx_telemetry_test frames <ms>...   min, avg, p50, p99, max, hitches
	bgfx_telemetry_test compiles <ms>... count, total, slowest
	bgfx_telemetry_test failures <kind>... 1 or 0 for each: the first of its kind
	bgfx_telemetry_test due <seconds>... 1 or 0 for each time, every 60 s */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bgfx_telemetry.h"

static struct bgfx_telemetry_frames frames;

int main(int argc, char **argv)
{
	int index;

	if (argc < 2)
		return 2;
	if (!strcmp(argv[1], "frames"))
	{
		bgfx_telemetry_frames_reset(&frames);
		for (index = 2; index < argc; index++)
			bgfx_telemetry_frame(&frames, atof(argv[index]));
		printf("count=%lu\nmin=%.2f\navg=%.2f\np50=%.2f\np99=%.2f\nmax=%.2f\nhitches=%lu\n", frames.count,
			frames.min_ms, bgfx_telemetry_frames_average(&frames), bgfx_telemetry_frames_percentile(&frames, 50.0),
			bgfx_telemetry_frames_percentile(&frames, 99.0), frames.max_ms, frames.hitches);
		return 0;
	}
	if (!strcmp(argv[1], "compiles"))
	{
		struct bgfx_telemetry_compiles compiles = { 0 };

		for (index = 2; index < argc; index++)
			bgfx_telemetry_compile(&compiles, atof(argv[index]));
		/* (a frame's worth counted together, as Metal's are) */
		bgfx_telemetry_compiles_add(&compiles, 0, 0.0, 999.0);
		printf("count=%lu\ntotal=%.2f\nslowest=%.2f\n", compiles.count, compiles.total_ms, compiles.slowest_ms);
		return 0;
	}
	if (!strcmp(argv[1], "failures"))
	{
		unsigned long logged = 0;

		for (index = 2; index < argc; index++)
			printf("%d\n", bgfx_telemetry_first_failure(&logged, atoi(argv[index])));
		return 0;
	}
	if (!strcmp(argv[1], "due"))
	{
		double next = 0.0;

		for (index = 2; index < argc; index++)
			printf("%d\n", bgfx_telemetry_due(atof(argv[index]), &next, 60.0));
		return 0;
	}
	return 2;
}
