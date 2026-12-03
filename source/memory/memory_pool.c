/*
MEMORY_POOL.C

symbols in this file:
0010DB50 0010:
	_memory_pool_allocation_size (0000)
0010DB60 0050:
	_memory_pool_initialize (0000)
0010DBB0 0010:
	_memory_pool_get_free_size (0000)
0010DBC0 0020:
	_memory_pool_get_used_size (0000)
0010DBE0 0030:
	_memory_pool_get_contiguous_free_size (0000)
0010DC10 0010:
	_memory_pool_block_compute_actual_size (0000)
0010DC20 0030:
	_memory_pool_block_new (0000)
0010DC50 0170:
	_memory_pool_verify (0000)
0010DDC0 00b0:
	_memory_pool_block_get (0000)
0010DE70 0040:
	_memory_pool_new (0000)
0010DEB0 0030:
	_memory_pool_delete (0000)
0010DEE0 00e0:
	_memory_pool_block_allocate (0000)
0010DFC0 00a0:
	_memory_pool_block_free (0000)
0010E060 0060:
	_memory_pool_compact (0000)
0010E0C0 0120:
	_memory_pool_block_reallocate (0000)
0027E458 0041:
	??_C@_0EB@NADHALE@?$CIbyte?5?$CK?$CJblock?$CLblock?9?$DOsize?$DM?$DN?$CIbyte@ (0000)
0027E49C 002a:
	??_C@_0CK@LLMKELFI@?$CIbyte?5?$CK?$CJblock?$DO?$DN?$CIbyte?5?$CK?$CJpool?9?$DObas@ (0000)
0027E4C8 0032:
	??_C@_0DC@HIOFDAGC@block?9?$DOtrailer_signature?$DN?$DNBLOCK_@ (0000)
0027E4FC 0030:
	??_C@_0DA@IHOELNEF@block?9?$DOheader_signature?$DN?$DNBLOCK_H@ (0000)
0027E52C 002d:
	??_C@_0CN@BLDKBJCH@block?9?$DOnext_block?5?$HM?$HM?5pool?9?$DOlast_@ (0000)
0027E55C 0026:
	??_C@_0CG@CJPANJAP@block?9?$DOprevious_block?$DN?$DNprevious_@ (0000)
0027E584 000d:
	??_C@_0N@EHOFABCJ@pool?9?$DOsize?$DO0?$AA@ (0000)
0027E594 0020:
	??_C@_0CA@HGIACAOK@pool?9?$DOsignature?$DN?$DNPOOL_SIGNATURE?$AA@ (0000)
0027E5B4 0024:
	??_C@_0CE@POLAKNJH@c?3?2halo?2SOURCE?2memory?2memory_poo@ (0000)
0027E5D8 000c:
	??_C@_0M@MJBIHABJ@other_block?$AA@ (0000)
0027E5E4 0025:
	??_C@_0CF@IJNEMAOG@expected?5reference?5?$CF08x?5but?5got?5@ (0000)
0027E60C 001a:
	??_C@_0BK@MFLHGBFC@reference?5?$CG?$CG?5?$CI?$CKreference?$CJ?$AA@ (0000)
0027E628 0013:
	??_C@_0BD@IKFFHLNA@pool?9?$DOfree_size?$DO?$DN0?$AA@ (0000)
0027E63C 001c:
	??_C@_0BM@JADHFLPK@pool?9?$DOfree_size?$DM?$DNpool?9?$DOsize?$AA@ (0000)
0027E658 001c:
	??_C@_0BM@HDOIAFHN@actual_new_size?$DOblock?9?$DOsize?$AA@ (0000)
0027E674 0032:
	??_C@_0DC@FAPCJHLD@pool?9?$DOfree_size?$DO?$DN0?5?$CG?$CG?5pool?9?$DOfree@ (0000)
0027E6A8 000c:
	??_C@_0M@PJCPCKMH@new_size?$DO?$DN0?$AA@ (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "memory_pool.h"

/* ---------- constants */

#define POOL_SIGNATURE 'pool'
#define BLOCK_HEADER_SIGNATURE 'head'
#define BLOCK_TRAILER_SIGNATURE 'tail'

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes */

static long memory_pool_block_compute_actual_size(
	long size);
static void *memory_pool_block_new(
	struct memory_pool *pool,
	long size);
static void memory_pool_verify(
	struct memory_pool *pool);
static struct memory_pool_block *memory_pool_block_get(
	struct memory_pool *pool,
	void **reference);

/* ---------- globals */

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* port: a console's tick beside its render (port/linux/include/tick_overlap.h):
a block the tick frees while the render may read it stays where it is,
linked, until the join (counted free at once, as without the tick's
thread); the pool's last block is then the last one not so kept */
static struct memory_pool_block *memory_pool_last_kept_block(
	struct memory_pool *pool)
{
	struct memory_pool_block *block = pool->last_block;

	while (block && halo_epoch_pool_block_deferred(block))
		block = block->previous_block;
	return block;
}
#endif

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* port: a compaction the tick asks for while the render reads the pool is
put off (tick_overlap.h halo_epoch_compaction_pend) until the pool is next
used or the tick ends, and carried out then, exactly as it would have been:
every use that depends on where the blocks lie (an allocation, a free, a
reallocation, the used size) settles it first */
static void memory_pool_compact_now(
	struct memory_pool *pool);

static __inline__ void memory_pool_settle(
	struct memory_pool *pool)
{
	if (halo_epoch_compaction_pending(pool))
		memory_pool_compact_now(pool);
}

void halo_epoch_pool_compact_now(struct memory_pool *pool)
{
	memory_pool_compact_now(pool);
}
#endif

/* ---------- public code */

long memory_pool_allocation_size(
	long size)
{
	return size+sizeof(struct memory_pool);
}

void memory_pool_initialize(
	struct memory_pool *pool,
	char const *name,
	long size)
{
	csmemset(pool, 0, sizeof(struct memory_pool));
	pool->signature = 'pool';
	csstrncpy(pool->name, name, sizeof(pool->name)-1);
	pool->base_address = pool+1;
	pool->size = size;
	pool->free_size = size;
	pool->first_block = NULL;
	pool->last_block = NULL;
}

struct memory_pool *memory_pool_new(
	char const *name,
	long size)
{
	struct memory_pool *pool = match_malloc(
		"c:\\halo\\SOURCE\\memory\\memory_pool.c",
		70,
		memory_pool_allocation_size(size));

	if (pool)
	{
		memory_pool_initialize(pool, name, size);
	}

	return pool;
}

void memory_pool_delete(
	struct memory_pool *pool)
{
	memory_pool_verify(pool);
	csmemset(pool, 0, sizeof(*pool));
	match_free("c:\\halo\\SOURCE\\memory\\memory_pool.c", 85, pool);
	return;
}

boolean memory_pool_block_allocate(
	struct memory_pool *pool,
	void **reference,
	long size)
{
	long actual_size;
	struct memory_pool_block *block;
#ifdef HALO_CONSOLE_TICK_OVERLAP
	memory_pool_settle(pool);
#endif

	actual_size = size+sizeof(*block);
	if (actual_size&3)
		actual_size = (actual_size|3)+1;
	memory_pool_verify(pool);
	match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 124, size>=0);

#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: room only where kept blocks are: once the render is done they
	are freed, and the block goes where it went without the tick's thread */
	if (pool->last_block && halo_epoch_pool_block_deferred(pool->last_block) &&
		(byte *)pool->last_block+pool->last_block->size+actual_size > (byte *)pool->base_address+pool->size)
	{
		struct memory_pool_block *kept = memory_pool_last_kept_block(pool);
		byte *end = kept ? (byte *)kept+kept->size : (byte *)pool->base_address;

		if (end+actual_size <= (byte *)pool->base_address+pool->size)
			halo_epoch_pool_needs_room();
	}
#endif
	block = pool->last_block
		? (struct memory_pool_block *)((byte *)pool->last_block+pool->last_block->size)
		: pool->base_address;
	if ((byte *)block+actual_size <= (byte *)pool->base_address+pool->size && block)
	{
		block->size = actual_size;
		block->header_signature = BLOCK_HEADER_SIGNATURE;
		block->reference = reference;
		block->next_block = NULL;
		block->previous_block = pool->last_block;
		block->trailer_signature = BLOCK_TRAILER_SIGNATURE;
		if (!pool->first_block)
			pool->first_block = block;
		if (pool->last_block)
			pool->last_block->next_block = block;
		pool->last_block = block;
		pool->free_size -= block->size;
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 156, pool->free_size>=0);
		*reference = block+1;
		return TRUE;
	}
	/*
	The January object retains the private fit helper even though this caller
	contains its exact expanded source shape.
	*/
	if (FALSE)
		memory_pool_block_new(pool, actual_size);
	return FALSE;
}

void memory_pool_block_free(
	struct memory_pool *pool,
	void **reference)
{
	struct memory_pool_block *block;
#ifdef HALO_CONSOLE_TICK_OVERLAP
	memory_pool_settle(pool);
#endif

	block = memory_pool_block_get(pool, reference);
	pool->free_size += block->size;
	match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 230, pool->free_size<=pool->size);
#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: (kept until the join: tick_overlap.h) */
	if (halo_epoch_pool_free(pool, block))
		return;
	memory_pool_block_release(pool, block);
	return;
}

/* port: a block unlinked and cleared, its size already counted free (the
join's kept blocks, tick_overlap.c) */
void memory_pool_block_release(
	struct memory_pool *pool,
	void *released)
{
	struct memory_pool_block *block = released;

#endif
	if (block->previous_block)
		block->previous_block->next_block = block->next_block;
	else
		pool->first_block = block->next_block;
	if (block->next_block)
		block->next_block->previous_block = block->previous_block;
	else
		pool->last_block = block->previous_block;
	csmemset(block, 0, block->size);
	return;
}

void memory_pool_compact(
	struct memory_pool *pool)
{
#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: (put off while the render reads the pool: above) */
	if (halo_epoch_compaction_pend(pool))
		return;
	memory_pool_compact_now(pool);
}

static void memory_pool_compact_now(
	struct memory_pool *pool)
{
#endif
	byte *destination;
	struct memory_pool_block *block;
	struct memory_pool_block *previous_block;

#ifdef HALO_CONSOLE_TICK_OVERLAP
	/* port: (it moves what the render reads: once the render is done,
	tick_overlap.h) - when a block is to move: a pool with no gaps moves
	nothing, and nothing then waits */
	for (block = pool->first_block, destination = pool->base_address; block; block = block->next_block)
	{
		if ((byte *)block != destination)
			break;
		destination = (byte *)block+block->size;
	}
	if (!block)
	{
		memory_pool_verify(pool);
		return;
	}
	halo_epoch_compaction_defer(pool);
	halo_epoch_compaction_stats_begin(pool, block);
#endif
	block = pool->first_block;
	if (block)
	{
		destination = pool->base_address;
		previous_block = NULL;
		do
		{
			if ((byte *)block > destination)
			{
				csmemmove(destination, block, block->size);
				block = (struct memory_pool_block *)destination;
				*block->reference = block+1;
			}
			block->previous_block = previous_block;
			if (previous_block)
				previous_block->next_block = block;
			else
				pool->first_block = block;
			destination = (byte *)block+block->size;
			previous_block = block;
			block = block->next_block;
		} while (block);
		previous_block->next_block = NULL;
		pool->last_block = previous_block;
	}
#ifdef HALO_CONSOLE_TICK_OVERLAP
	halo_epoch_compaction_stats_end(pool);
#endif
	memory_pool_verify(pool);
	return;
}

boolean memory_pool_block_reallocate(
	struct memory_pool *pool,
	void **reference,
	long new_size)
{
	long actual_new_size;
	struct memory_pool_block *block;
	byte *next_block_address;
#ifdef HALO_CONSOLE_TICK_OVERLAP
	memory_pool_settle(pool);
#endif

	block = memory_pool_block_get(pool, reference);
	actual_new_size = memory_pool_block_compute_actual_size(new_size);
	match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 174, new_size>=0);

	next_block_address = block->next_block ? (byte *)block->next_block : (byte *)pool->base_address+pool->size;
	if ((byte *)block+actual_new_size <= next_block_address)
	{
		pool->free_size += block->size-actual_new_size;
		match_assert(
			"c:\\halo\\SOURCE\\memory\\memory_pool.c",
			184,
			pool->free_size>=0 && pool->free_size<=pool->size);
		block->size = actual_new_size;
		return TRUE;
	}

	{
		void *new_reference;
		struct memory_pool_block *new_block;

		if (memory_pool_block_allocate(pool, &new_reference, new_size))
		{
			match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 200, actual_new_size>block->size);
			csmemcpy(new_reference, *reference, block->size-sizeof(*block));
			memory_pool_block_free(pool, reference);
			new_block = memory_pool_block_get(pool, &new_reference);
			new_block->reference = reference;
			*reference = new_reference;
			return TRUE;
		}
	}
	return FALSE;
}

long memory_pool_get_free_size(
	struct memory_pool *pool)
{
	return pool->free_size;
}

long memory_pool_get_used_size(
	struct memory_pool *pool)
{
#ifdef HALO_CONSOLE_TICK_OVERLAP
	struct memory_pool_block *kept;

	memory_pool_settle(pool);
	kept = memory_pool_last_kept_block(pool);

	return !kept ? 0 : (long)((byte *)kept + kept->size - (byte *)pool->base_address);
#elif defined(HALO_64BIT)
	return !pool->last_block ? 0 : (unsigned long)((byte *)pool->last_block + pool->last_block->size - (byte *)pool->base_address);
#else
	return !pool->last_block ? 0 : (unsigned long)pool->last_block + pool->last_block->size - (unsigned long)pool->base_address;
#endif
}

long memory_pool_get_contiguous_free_size(
	struct memory_pool *pool)
{
	return pool->size - memory_pool_get_used_size(pool);
}

/* ---------- private code */

static long memory_pool_block_compute_actual_size(
	long size)
{
	size += sizeof(struct memory_pool_block);
	if (size&3)
	{
		size = (size|3)+1;
	}

	return size;
}

static void *memory_pool_block_new(
	struct memory_pool *pool,
	long size)
{
	byte *address;

	address = pool->last_block
		? (byte *)pool->last_block+pool->last_block->size
		: pool->base_address;

	return address+size <= (byte *)pool->base_address+pool->size
		? address
		: NULL;
}

static void memory_pool_verify(
	struct memory_pool *pool)
{
	struct memory_pool_block *block;
	struct memory_pool_block *previous_block;

	match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 340, pool->signature==POOL_SIGNATURE);
	match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 341, pool->size>0);

#if defined(HALO_RELEASE) || defined(HALO_CONSOLE_NO_DEBUG_ASSERTS)
	/* port: the walk over every block of the pool is a check only, at each
	block got, made and moved (every object's create and delete): a release
	build and a console's release-style build leave it out, as the retail
	game did; the pool's own checks above stay */
	(void)block;
	(void)previous_block;
#else
	previous_block = NULL;
	for (block = pool->first_block; block; block = block->next_block)
	{
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 352, block->previous_block==previous_block);
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 353, block->next_block || pool->last_block==block);
#ifdef HALO_CONSOLE_TICK_OVERLAP
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 355, block->header_signature==BLOCK_HEADER_SIGNATURE ||
			halo_epoch_pool_block_deferred(block));
#else
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 355, block->header_signature==BLOCK_HEADER_SIGNATURE);
#endif
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 356, block->trailer_signature==BLOCK_TRAILER_SIGNATURE);
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 358, (byte *)block>=(byte *)pool->base_address);
		match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 359, (byte *)block+block->size<=(byte *)pool->base_address+pool->size);
		previous_block = block;
	}
#endif
	return;
}

static struct memory_pool_block *memory_pool_block_get(
	struct memory_pool *pool,
	void **reference)
{
	struct memory_pool_block *block;
	struct memory_pool_block *other_block;

	match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 372, reference && (*reference));
	memory_pool_verify(pool);
	block = (struct memory_pool_block *)((byte *)*reference-sizeof(*block));
	match_vassert(
		"c:\\halo\\SOURCE\\memory\\memory_pool.c",
		379,
		block->reference==reference,
		csprintf(temporary, "expected reference %08x but got %08x", block->reference, reference));

#if defined(HALO_RELEASE) || defined(HALO_CONSOLE_NO_DEBUG_ASSERTS)
	/* port: (the search for the block among the pool's is a check only, as
	memory_pool_verify's walk is; the reference check above stays) */
	(void)other_block;
#else
	for (other_block = pool->first_block; other_block && block != other_block; other_block = other_block->next_block)
	{
	}
	match_assert("c:\\halo\\SOURCE\\memory\\memory_pool.c", 388, other_block);
#endif
	return block;
}
