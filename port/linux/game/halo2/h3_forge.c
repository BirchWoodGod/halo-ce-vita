/*
H3_FORGE.C

Halo 3 Forge's palette (h3_forge.h): kept as a Halo 3 multiplayer level is
made, read by the port's Forge on that level. Only data: the made level's
tags are looked up by Forge (forge.c) by the made names kept here.
*/

#include <stdio.h>
#include <string.h>
#include "h2_make_state.h"

#include "h3_forge.h"
#include "made_bind.h"

void platform_log(const char *format, ...);

static struct
{
	char map[64];
	float budget;
	struct h3_forge_entry entries[H3_FORGE_MAXIMUM_ENTRIES];
	long count;
} h3_forge;
/* (a dedicated server's kept level brings it back: h2_make_state.h) */
H2_MAKE_STATE(h3_forge);

void h3_forge_clear(void)
{
	h3_forge.map[0] = 0;
	h3_forge.budget = 0.0f;
	h3_forge.count = 0;
}

void h3_forge_begin(
	char const *map_name,
	float budget)
{
	h3_forge_clear();
	snprintf(h3_forge.map, sizeof(h3_forge.map), "%s", map_name ? map_name : "");
	h3_forge.budget = budget;
}

void h3_forge_add(
	struct h3_forge_entry const *entry)
{
	if (!entry || h3_forge.count >= H3_FORGE_MAXIMUM_ENTRIES)
		return;
	h3_forge.entries[h3_forge.count++] = *entry;
}

void h3_forge_end(void)
{
	static char const *const words[NUMBER_OF_H3_FORGE_PALETTES] = { "vehicles", "weapons", "equipment", "scenery", "teleporters" };
	long counts[NUMBER_OF_H3_FORGE_PALETTES] = { 0 }, made[NUMBER_OF_H3_FORGE_PALETTES] = { 0 };
	long i;

	for (i = 0; i < h3_forge.count; i++)
	{
		struct h3_forge_entry const *e = &h3_forge.entries[i];

		if (e->palette < 0 || e->palette >= NUMBER_OF_H3_FORGE_PALETTES)
			continue;
		counts[e->palette]++;
		if (e->made_name[0])
			made[e->palette]++;
		else
			platform_log("h3 forge: %s's %s %s (%s) is not made: not offered", h3_forge.map, words[e->palette], e->display, e->path);
	}
	platform_log("h3 forge: %s's Map Variant palettes: budget %.0f; vehicles %ld of %ld made, weapons %ld of %ld, equipment %ld "
		"of %ld, scenery %ld of %ld, teleporters %ld of %ld", h3_forge.map, h3_forge.budget, made[0], counts[0], made[1],
		counts[1], made[2], counts[2], made[3], counts[3], made[4], counts[4]);
}

char const *h3_forge_map(void)
{
	return h3_forge.map;
}

float h3_forge_budget(void)
{
	return h3_forge.budget;
}

long h3_forge_count(void)
{
	return h3_forge.count;
}

struct h3_forge_entry const *h3_forge_get(
	long index)
{
	return index >= 0 && index < h3_forge.count ? &h3_forge.entries[index] : NULL;
}

/* (the bind, made_bind.h: a level loaded with no make) the Forge palette as the make left it */
void h3_forge_bind(struct made_bind *bind)
{
	MADE_BIND_PLAIN(bind, h3_forge);
}
