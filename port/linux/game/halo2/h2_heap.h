/* H2_HEAP.H
	(port, the 64-bit builds) Halo 2 mode's C heap: what its units allocate
	with the C library's malloc, calloc, realloc and free comes from a heap
	inside the game's Xbox address space instead (h2_host_compat.c), so that
	a pointer to it fits the 32-bit fields of the game's structures that
	hold it - as every pointer did in the 32-bit build the units were
	written for. What the heap has no room for is the C library's, and
	free and realloc tell the two apart. The 32-bit build has the same
	h2_heap_address_for, which gives the data's own address.

	h2_port.h includes this ahead of each unit; a unit that undefines the
	game's malloc (cseries.h's) for the C library's includes it again after
	its #undef lines. Nothing here without HALO_64BIT. */

#ifdef HALO_64BIT
#include <stddef.h>
#ifndef H2_HEAP_DECLARED
#define H2_HEAP_DECLARED
void *h2_heap_malloc(size_t size);
void *h2_heap_calloc(size_t count, size_t size);
void *h2_heap_realloc(void *pointer, size_t size);
void h2_heap_free(void *pointer);
char *h2_heap_strdup(char const *text);
/* (C11's aligned_alloc, from the heap: freed by h2_heap_free) */
void *h2_heap_aligned_alloc(size_t alignment, size_t size);
/* the Xbox address of size bytes a 32-bit field points to for a while (a
bitmap's pixels while they are uploaded): their own when they are in the
Xbox address space, else a copy's in the heap (*copy, given back with
h2_heap_free once the field lets go of it); 0 if there is no room */
unsigned int h2_heap_address_for(void const *data, size_t size, void **copy);
/* scratch a level's make reads and writes itself and the game never points
at (a map's pages as read, a decoded source texture, an Xbox 360 map's tags
before they are gathered): on a console whose Xbox addresses are a window of
its memory, a block of 1 MB or more is asked of the memory outside the window
first (the Vita: video memory, the contiguous pool, user RAM), so the window
keeps its room for what the game does point at. The heap's own otherwise;
freed and grown with h2_heap_free and h2_heap_realloc either way */
void *h2_heap_scratch_malloc(size_t size);
void *h2_heap_scratch_calloc(size_t count, size_t size);
#endif
#ifndef H2_HEAP_IMPLEMENTATION
#undef malloc
#undef calloc
#undef realloc
#undef free
#undef strdup
#undef aligned_alloc
#define malloc h2_heap_malloc
#define calloc h2_heap_calloc
#define realloc h2_heap_realloc
#define free h2_heap_free
#define strdup h2_heap_strdup
#define aligned_alloc h2_heap_aligned_alloc
#endif
#else
#define h2_heap_address_for(data, size, copy) (*(copy) = 0, (void *)(data))
#define h2_heap_free(pointer) free(pointer)
#define h2_heap_scratch_malloc(size) malloc(size)
#define h2_heap_scratch_calloc(count, size) calloc(count, size)
#endif

/* a block a unit keeps from level to level and the game never points at
with an Xbox address (Halo 2's menu file and its copies, 1.6 MB each): on
the Vita a memory block of user RAM outside the window, whose game heap has
no room to spare for five of them beside a level; elsewhere the unit's own
malloc and free. Freed by h2_heap_kept_free alone. */
#ifdef HALO_VITA
#include <stddef.h>
void *h2_heap_kept_malloc(size_t size);
void h2_heap_kept_free(void *pointer);
#else
#define h2_heap_kept_malloc(size) malloc(size)
#define h2_heap_kept_free(pointer) free(pointer)
#endif
