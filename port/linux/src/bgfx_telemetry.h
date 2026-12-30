/*
BGFX_TELEMETRY.H

The bgfx renderer's numbers for a tester's debug.txt (debug.bgfx_telemetry,
on in the bgfx tester builds: d3d8_bgfx.inl logs them). This is only the
counting, in plain C with nothing of bgfx's, so tools/test_bgfx_telemetry.py
can check it: a minute's frame times (min, average, 99th percentile, max),
the shaders and pipelines made in it (how many, and the slowest), and which
kinds of bgfx handle have already been logged as not made.
*/

#ifndef BGFX_TELEMETRY_H
#define BGFX_TELEMETRY_H

#include <string.h>

/* the frame times' histogram: buckets of a tenth of a millisecond up to
100 ms, and one for every longer frame (whose percentile is the max) */
#define BGFX_TELEMETRY_BUCKET_MS 0.1
#define BGFX_TELEMETRY_BUCKETS 1000
/* a frame this long or longer is a hitch, counted on its own */
#define BGFX_TELEMETRY_HITCH_MS 50.0

struct bgfx_telemetry_frames
{
	unsigned long count, hitches;
	double total_ms, min_ms, max_ms;
	unsigned long buckets[BGFX_TELEMETRY_BUCKETS + 1];
};

struct bgfx_telemetry_compiles
{
	unsigned long count;
	double total_ms, slowest_ms;
};

static inline void bgfx_telemetry_frames_reset(struct bgfx_telemetry_frames *frames)
{
	memset(frames, 0, sizeof(*frames));
}

static inline void bgfx_telemetry_frame(struct bgfx_telemetry_frames *frames, double ms)
{
	long bucket;

	if (!(ms >= 0.0))
		return;
	bucket = (long)(ms / BGFX_TELEMETRY_BUCKET_MS);
	if (bucket > BGFX_TELEMETRY_BUCKETS)
		bucket = BGFX_TELEMETRY_BUCKETS;
	frames->buckets[bucket]++;
	if (!frames->count || ms < frames->min_ms)
		frames->min_ms = ms;
	if (ms > frames->max_ms)
		frames->max_ms = ms;
	if (ms >= BGFX_TELEMETRY_HITCH_MS)
		frames->hitches++;
	frames->total_ms += ms;
	frames->count++;
}

static inline double bgfx_telemetry_frames_average(const struct bgfx_telemetry_frames *frames)
{
	return frames->count ? frames->total_ms / (double)frames->count : 0.0;
}

/* the frame time that percent of the frames (99 for the 99th percentile)
were at or under: the top of the bucket it falls in (a tenth of a
millisecond), never more than the longest frame; 0 with no frames */
static inline double bgfx_telemetry_frames_percentile(const struct bgfx_telemetry_frames *frames, double percent)
{
	unsigned long wanted, seen = 0;
	long bucket;

	if (!frames->count)
		return 0.0;
	/* (the rank, rounded up: the 99th percentile of 100 frames is the 99th) */
	wanted = (unsigned long)((double)frames->count * percent / 100.0);
	if ((double)wanted < (double)frames->count * percent / 100.0)
		wanted++;
	if (wanted < 1)
		wanted = 1;
	for (bucket = 0; bucket <= BGFX_TELEMETRY_BUCKETS; bucket++)
	{
		seen += frames->buckets[bucket];
		if (seen >= wanted)
		{
			double top = (double)(bucket + 1) * BGFX_TELEMETRY_BUCKET_MS;

			return bucket == BGFX_TELEMETRY_BUCKETS || top > frames->max_ms ? frames->max_ms : top;
		}
	}
	return frames->max_ms;
}

static inline void bgfx_telemetry_compile(struct bgfx_telemetry_compiles *compiles, double ms)
{
	compiles->count++;
	compiles->total_ms += ms;
	if (ms > compiles->slowest_ms)
		compiles->slowest_ms = ms;
}

/* (count compiles whose times are known only together: Metal's, read as
totals before and after a frame, with the slowest single one beside them) */
static inline void bgfx_telemetry_compiles_add(struct bgfx_telemetry_compiles *compiles, unsigned long count,
	double total_ms, double slowest_ms)
{
	compiles->count += count;
	compiles->total_ms += total_ms;
	if (count && slowest_ms > compiles->slowest_ms)
		compiles->slowest_ms = slowest_ms;
}

/* whether a failure of this kind (0 to 31) is the first: 1 once, then 0 */
static inline int bgfx_telemetry_first_failure(unsigned long *logged, int kind)
{
	unsigned long bit = 1UL << (kind & 31);

	if (*logged & bit)
		return 0;
	*logged |= bit;
	return 1;
}

/* whether a period has passed since the last report (at *next): 1 and the
next one's time set; the first call only starts the count */
static inline int bgfx_telemetry_due(double now, double *next, double period)
{
	if (*next <= 0.0)
	{
		*next = now + period;
		return 0;
	}
	if (now < *next)
		return 0;
	/* (a long stall, a minimized window, moves the next report from now) */
	*next = now - *next >= period ? now + period : *next + period;
	return 1;
}

#endif
