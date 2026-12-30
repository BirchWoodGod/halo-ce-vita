/*
H3_IMPACT_EFFECTS.C

A Halo 3 level's impact effects by the surface hit (h3_impact_effects.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "cseries.h"
#include "h3_impact_effects.h"
#include "h2_make_state.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"

#include <stdlib.h>
#include <string.h>

#if defined(HALO_VITA)
void platform_log(char const *format, ...);
#endif

/* ---------- constants */

enum
{
	MAXIMUM_PROJECTILES = 128,
	MAXIMUM_MATERIALS = 256,
	MAXIMUM_EFFECTS = 1024,
	NAME_SIZE = 128
};

/* ---------- structures */

/* the make's: names alone, no tag indices (a kept level comes back in another run) */
#if defined(HALO_VITA)
/* (the Vita: made on the make's first line, in the C library's heap - the game's is full in a match - and let go at
the next clear: 272 KB less of the program's static memory, held only while a level that has lines is up) */
static struct impact_effects_table
#else
static struct
#endif
{
	long projectile_count;
	long effect_count;
	char projectiles[MAXIMUM_PROJECTILES][NAME_SIZE];
	char effects[MAXIMUM_EFFECTS][NAME_SIZE];
	/* (an effect's index plus one; 0: no line) */
	unsigned short lines[MAXIMUM_PROJECTILES][MAXIMUM_MATERIALS];
	long line_count;
	/* (the second effects, the same way; the last: on anything with no line) */
	unsigned short seconds[MAXIMUM_PROJECTILES][MAXIMUM_MATERIALS + 1];
	long second_count;
#if defined(HALO_VITA)
} *impact_effects_made;
#define impact_effects (*impact_effects_made)
#define IMPACT_EFFECTS_MADE (impact_effects_made != NULL)
#else
} impact_effects;
H2_MAKE_STATE(impact_effects);
#define IMPACT_EFFECTS_MADE 1
#endif

/* the game's: where each effect's tag was found last (tried first, checked by its name: tag_loaded_near) */
static long effect_tags[MAXIMUM_EFFECTS];

/* ---------- public code */

void h3_impact_effects_clear(void)
{
#if defined(HALO_VITA)
	if (impact_effects_made)
		(free)(impact_effects_made);
	impact_effects_made = NULL;
#else
	memset(&impact_effects, 0, sizeof(impact_effects));
#endif
}

/* the make's line: which projectile and which effect (FALSE: no room) */
static unsigned char impact_effects_place(char const *projectile, char const *effect, long *projectile_index, long *effect_index)
{
	long p, e;

	if (!projectile || !effect || !projectile[0] || !effect[0] || strlen(projectile) >= NAME_SIZE || strlen(effect) >= NAME_SIZE)
		return FALSE;
#if defined(HALO_VITA)
	if (!impact_effects_made)
	{
		if (!(impact_effects_made = (malloc)(sizeof(*impact_effects_made))))
			return FALSE;
		memset(impact_effects_made, 0, sizeof(*impact_effects_made));
		platform_log("h3 impact effects: the table made (%lu KB)", (unsigned long)(sizeof(*impact_effects_made) >> 10));
	}
#endif
	for (p = 0; p < impact_effects.projectile_count && strcmp(impact_effects.projectiles[p], projectile); p++)
		;
	for (e = 0; e < impact_effects.effect_count && strcmp(impact_effects.effects[e], effect); e++)
		;
	if (p >= MAXIMUM_PROJECTILES || e >= MAXIMUM_EFFECTS)
		return FALSE;
	if (p == impact_effects.projectile_count)
	{
		strcpy(impact_effects.projectiles[p], projectile);
		impact_effects.projectile_count++;
	}
	if (e == impact_effects.effect_count)
	{
		strcpy(impact_effects.effects[e], effect);
		effect_tags[e] = NONE;
		impact_effects.effect_count++;
	}
	*projectile_index = p;
	*effect_index = e;
	return TRUE;
}

unsigned char h3_impact_effects_add(char const *projectile, long material_index, char const *effect)
{
	long p, e;

	if (material_index < 0 || material_index >= MAXIMUM_MATERIALS || !impact_effects_place(projectile, effect, &p, &e))
		return FALSE;
	if (!impact_effects.lines[p][material_index])
		impact_effects.line_count++;
	impact_effects.lines[p][material_index] = (unsigned short)(e + 1);
	return TRUE;
}

unsigned char h3_impact_effects_add_second(char const *projectile, long material_index, char const *effect)
{
	long p, e;

	if (material_index == NONE)
		material_index = MAXIMUM_MATERIALS;
	if (material_index < 0 || material_index > MAXIMUM_MATERIALS || !impact_effects_place(projectile, effect, &p, &e))
		return FALSE;
	if (!impact_effects.seconds[p][material_index])
		impact_effects.second_count++;
	impact_effects.seconds[p][material_index] = (unsigned short)(e + 1);
	return TRUE;
}

long h3_impact_effects_count(void)
{
	return IMPACT_EFFECTS_MADE ? impact_effects.line_count : 0;
}

/* whether the lines are asked for (HALO_H3_FX_SURFACE_IMPACTS=0: not) */
static int impact_effects_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_FX_SURFACE_IMPACTS");

		on = !setting || atoi(setting) != 0;
	}
	return on;
}

/* which of the make's projectiles a definition is, NONE */
static long impact_effects_projectile(long projectile_definition_index)
{
	char const *name = projectile_definition_index != NONE ? tag_get_name(projectile_definition_index) : NULL;
	long p;

	for (p = 0; name && p < impact_effects.projectile_count; p++)
	{
		if (!strcmp(impact_effects.projectiles[p], name))
			return p;
	}
	return NONE;
}

/* an effect of the make's (its index plus one; 0 none) as a loaded tag, NONE */
static long impact_effects_tag(unsigned short line)
{
	long e = (long)line - 1;

	if (e < 0 || e >= impact_effects.effect_count)
		return NONE;
	return effect_tags[e] = tag_loaded_near('effe', impact_effects.effects[e], effect_tags[e]);
}

long h3_impact_effect(long projectile_definition_index, long material_index, long chosen)
{
	long p, effect;

	if (!impact_effects_on() || !IMPACT_EFFECTS_MADE || !impact_effects.line_count || material_index < 0 || material_index >= MAXIMUM_MATERIALS)
		return chosen;
	p = impact_effects_projectile(projectile_definition_index);
	if (p == NONE)
		return chosen;
	effect = impact_effects_tag(impact_effects.lines[p][material_index]);
	return effect != NONE ? effect : chosen;
}

long h3_impact_second_effect(long projectile_definition_index, long material_index)
{
	static int on = -1;
	long p;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_FX_SECOND_IMPACTS");

		on = !setting || atoi(setting) != 0;
	}
	if (!on || !impact_effects_on() || !IMPACT_EFFECTS_MADE || !impact_effects.second_count)
		return NONE;
	p = impact_effects_projectile(projectile_definition_index);
	if (p == NONE)
		return NONE;
	if (material_index >= 0 && material_index < MAXIMUM_MATERIALS && impact_effects.seconds[p][material_index])
		return impact_effects_tag(impact_effects.seconds[p][material_index]);
	return impact_effects_tag(impact_effects.seconds[p][MAXIMUM_MATERIALS]);
}

/* ---------- the Vita layer (warthog-vita): the bind (made_bind.h) - a level loaded with no make, the Vita's from a
PC-made level - kept at the file's end, apart from main's code */

#include "../halo2/made_bind.h"

/* the lines as the make left them; where each effect's tag is, found again by name */
void h3_impact_effects_bind(struct made_bind *bind)
{
	long e;

	if (!made_bind_writing(bind))
	{
		h3_impact_effects_clear();
		for (e = 0; e < MAXIMUM_EFFECTS; e++)
			effect_tags[e] = NONE;
	}
#if defined(HALO_VITA)
	/* (its room made to read into, a writer's too when it made none: the bind keeps the table whole) */
	if (!impact_effects_made)
	{
		if (!(impact_effects_made = (malloc)(sizeof(*impact_effects_made))))
		{
			made_bind_fail(bind, "the impact effects: no room");
			return;
		}
		memset(impact_effects_made, 0, sizeof(*impact_effects_made));
	}
	made_bind_plain(bind, "impact_effects", impact_effects_made, (unsigned long)sizeof(*impact_effects_made));
#else
	MADE_BIND_PLAIN(bind, impact_effects);
#endif
}
