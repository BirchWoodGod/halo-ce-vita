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
static struct
{
	long projectile_count;
	long effect_count;
	char projectiles[MAXIMUM_PROJECTILES][NAME_SIZE];
	char effects[MAXIMUM_EFFECTS][NAME_SIZE];
	/* (an effect's index plus one; 0: no line) */
	unsigned short lines[MAXIMUM_PROJECTILES][MAXIMUM_MATERIALS];
	long line_count;
} impact_effects;
H2_MAKE_STATE(impact_effects);

/* the game's: where each effect's tag was found last (tried first, checked by its name: tag_loaded_near) */
static long effect_tags[MAXIMUM_EFFECTS];

/* ---------- public code */

void h3_impact_effects_clear(void)
{
	memset(&impact_effects, 0, sizeof(impact_effects));
}

unsigned char h3_impact_effects_add(char const *projectile, long material_index, char const *effect)
{
	long p, e;

	if (!projectile || !effect || !projectile[0] || !effect[0] || strlen(projectile) >= NAME_SIZE || strlen(effect) >= NAME_SIZE ||
		material_index < 0 || material_index >= MAXIMUM_MATERIALS)
	{
		return FALSE;
	}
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
	if (!impact_effects.lines[p][material_index])
		impact_effects.line_count++;
	impact_effects.lines[p][material_index] = (unsigned short)(e + 1);
	return TRUE;
}

long h3_impact_effects_count(void)
{
	return impact_effects.line_count;
}

long h3_impact_effect(long projectile_definition_index, long material_index, long chosen)
{
	static int on = -1;
	char const *name;
	long p, e, effect;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_FX_SURFACE_IMPACTS");

		on = !setting || atoi(setting) != 0;
	}
	if (!on || !impact_effects.line_count || projectile_definition_index == NONE || material_index < 0 || material_index >= MAXIMUM_MATERIALS)
		return chosen;
	name = tag_get_name(projectile_definition_index);
	for (p = 0; name && p < impact_effects.projectile_count && strcmp(impact_effects.projectiles[p], name); p++)
		;
	if (!name || p >= impact_effects.projectile_count || !impact_effects.lines[p][material_index])
		return chosen;
	e = (long)impact_effects.lines[p][material_index] - 1;
	effect = effect_tags[e] = tag_loaded_near('effe', impact_effects.effects[e], effect_tags[e]);
	return effect != NONE ? effect : chosen;
}
