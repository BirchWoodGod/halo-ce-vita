/*
AI_NAV_VITA.H

ai_nav.c's memory on the Vita (included by ai_nav.c alone, after its other
headers: it redefines the game's malloc, free and realloc for that file).
Other builds: nothing here.
*/

#ifndef AI_NAV_VITA_H
#define AI_NAV_VITA_H

#ifdef HALO_VITA
/* the Vita: the searches' large arrays are blocks of the console's own
memory, not the Xbox heap's - a Halo 3 level's added floors make them
megabytes, more than its heap has left, and a full heap halts the game
(the small ones, and any a block is refused for, are the game's malloc's) */
void *vita_host_block_alloc(const char *name, unsigned long size, int *uid);
void vita_host_block_free(int uid);

#define NAV_VITA_BLOCK_LEAST (64 * 1024)
#define NAV_VITA_MAGIC 0x6E617662UL

struct nav_vita_header
{
	unsigned long magic;
	long uid; /* NONE: the game's malloc's */
	unsigned long size;
	unsigned long unused;
};

static void *nav_vita_malloc(size_t size)
{
	struct nav_vita_header *header = NULL;
	int uid = NONE;

	if (size >= NAV_VITA_BLOCK_LEAST)
		header = (struct nav_vita_header *)vita_host_block_alloc("ai_nav", (unsigned long)(sizeof(*header) + size), &uid);
	if (!header)
	{
		uid = NONE;
		header = (struct nav_vita_header *)malloc(sizeof(*header) + size);
		if (!header)
			return NULL;
	}
	header->magic = NAV_VITA_MAGIC;
	header->uid = uid;
	header->size = (unsigned long)size;
	header->unused = 0;
	return header + 1;
}

static void nav_vita_free(void *memory)
{
	struct nav_vita_header *header;

	if (!memory)
		return;
	header = (struct nav_vita_header *)memory - 1;
	header->magic = 0;
	if (header->uid != NONE)
		vita_host_block_free((int)header->uid);
	else
		free(header);
}

static void *nav_vita_realloc(void *memory, size_t size)
{
	void *grown;

	if (!memory)
		return nav_vita_malloc(size);
	grown = nav_vita_malloc(size);
	if (!grown)
		return NULL;
	memcpy(grown, memory, MIN((size_t)((struct nav_vita_header *)memory - 1)->size, size));
	nav_vita_free(memory);
	return grown;
}

#undef malloc
#undef free
#undef realloc
#define malloc(size) nav_vita_malloc(size)
#define free(memory) nav_vita_free(memory)
#define realloc(memory, size) nav_vita_realloc(memory, size)

/* the bots' path search thread asks for the fourth core (the app's Fourth
core helpers at All async; Off, its default, leaves the thread on cores 0-2),
as Halo CE Vita 1.1.3's did */
int vita_host_fourth_core_join(const char *role, int level);
#define NAV_VITA_HELPER_THREAD() ((void)vita_host_fourth_core_join("bot paths", 2))
#else
#define NAV_VITA_HELPER_THREAD() ((void)0)
#endif

#endif
