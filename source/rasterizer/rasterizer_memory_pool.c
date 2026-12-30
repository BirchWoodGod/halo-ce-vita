/*
RASTERIZER_MEMORY_POOL.C
*/

/* ---------- headers */

#include "cseries.h"
#include "errors.h"
#include "real_math.h"
#include "rasterizer.h"
#include "rasterizer_memory_pool.h"

/* ---------- constants */

/* port: the pool of the builds with the Halo 2 and Halo 3 modes, four times
the desktop's: a Halo 2 campaign frame (04a's recycling centre, 06a's halls,
07a's) spends the 768 KB - each transparent part's lighting and node
matrices are copied here - and the parts past it were drawn without them.
Only those modes' levels use more than the desktop's (rasterizer_memory_alloc);
HALO_H2_FRAME_LIMITS_OLD=1 keeps the desktop's there too, a test */
#ifdef HALO_HALO2
#define RASTERIZER_MEMORY_POOL_HALO2_SIZE (4 * RASTERIZER_MEMORY_POOL_SIZE)
boolean halo2_frame_limits_old(void);
#endif

/* ---------- globals */

/* swapped? */
static void *global_memory_pool;
static long global_memory_index;
/* port: whether the pool ran out, logged once (a frame that runs out
usually means every frame does) */
static boolean pool_exceeded_logged;

/* ---------- public code */

boolean rasterizer_memory_pool_initialize(
	void)
{
	boolean success = TRUE;
	global_memory_pool = match_malloc("c:\\halo\\SOURCE\\rasterizer\\rasterizer_memory_pool.c", 19, HALO2_ELSE(RASTERIZER_MEMORY_POOL_HALO2_SIZE, RASTERIZER_MEMORY_POOL_SIZE));

	if (!global_memory_pool)
	{
		error(_error_silent, "### ERROR rasterizer failed to allocate global memory pool");
		success = FALSE;
	}

	return success;
}

void rasterizer_memory_pool_begin(
	void)
{
	global_memory_index = 0;

	return;
}

void *rasterizer_memory_alloc(
	const void *src,
	unsigned long size)
{
	void *pointer = NULL;

	if (global_memory_index+size <= HALO2_ELSE((unsigned long)(HALO2_MODE() && !halo2_frame_limits_old() ? RASTERIZER_MEMORY_POOL_HALO2_SIZE : RASTERIZER_MEMORY_POOL_SIZE), RASTERIZER_MEMORY_POOL_SIZE))
	{
		pointer = (byte *)global_memory_pool+global_memory_index;
		global_memory_index+= size;

		if (src)
		{
			memcpy(pointer, src, size);
		}
	}
	else if (!pool_exceeded_logged)
	{
		pool_exceeded_logged = TRUE;
		error(_error_silent, "### ERROR rasterizer memory pool exceeded (not logged again)");
	}

	return pointer;
}

const void *rasterizer_memory_alloc_const(
	const void *src,
	unsigned long size)
{
	match_assert("c:\\halo\\SOURCE\\rasterizer\\rasterizer_memory_pool.c", 66, src);
	return rasterizer_memory_alloc(src, size);
}

void rasterizer_memory_pool_end(
	void)
{
	return;
}

void rasterizer_memory_pool_dispose(
	void)
{
	if (global_memory_pool!=NULL)
	{
		match_free("c:\\halo\\SOURCE\\rasterizer\\rasterizer_memory_pool.c", 80, global_memory_pool);
	}

	global_memory_pool = NULL;
	global_memory_index = 0;

	return;
}
