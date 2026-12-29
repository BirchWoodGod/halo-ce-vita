/*
SHADOWRUN_FUNCTIONS.C

The Shadowrun prototype's script functions that Halo lacks, a table of their
own after Halo's (Shadowrun mode only: shadowrun_mode.c). They take the place
of Stubbs mode's table (stubbs_functions.c asks here first), the two modes
never being on together. Signatures and bodies from its 2005 executable's
function table (01.12.07.0132, its .rdata 0x240F60 on); The Artifact's
scripts call them (missionlet: artifact, spawnelf, temp).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "hs/hs.h"
#include "game/players.h"
#include "memory/data.h"
#include "shadowrun_mode.h"
#include "shadowrun_abilities.h"
#include "shadowrun_functions.h"
#include "shadowrun_enemies.h"

#include <string.h>

boolean hs_macro_function_parse(short function_index, long expression_index);
extern long const hs_function_table_count;

static void shadowrun_function_evaluate(short function_index, long thread_index, boolean initialize);

#define SHADOWRUN_FUNCTION(name, return_type, count, parameter, help) \
	{ return_type, 0, name, hs_macro_function_parse, shadowrun_function_evaluate, help, NULL, count, { parameter } }

static struct hs_function_definition shadowrun_functions[] =
{
	/* its 0xB1840 -> 0xAB640: each player's unit is given the magic (its
	0x16CD40(unit, id, 1): unit +0x4B0[id] = 1, +0x550 one more, then
	0xAB4A0(1)) */
	SHADOWRUN_FUNCTION("player_change_magic", _hs_type_void, 1, _hs_type_long_integer,
		"gives every player the spell with this number"),
	/* its 0xB18E0 -> 0xAB5C0: each player's unit selects it: unit +0x564
	(selected) and +0x568 (wanted) = id + 1, player +0x228 = 1, +0x22C =
	id + 1 */
	SHADOWRUN_FUNCTION("player_set_magic", _hs_type_void, 1, _hs_type_long_integer,
		"selects the spell with this number for every player"),
	/* port: ours, not FASA's: the map's unused enemies (The Artifact's
	Ninja, sp2's claws marine) placed in front of the first player
	(shadowrun_enemies.c) */
	SHADOWRUN_FUNCTION("sr_place_ninjas", _hs_type_void, 1, _hs_type_short_integer,
		"places this many of the map's unused enemies (the Ninja, the claws marine) in front of the player"),
};

#define SHADOWRUN_FUNCTION_COUNT ((long)(sizeof(shadowrun_functions) / sizeof(*shadowrun_functions)))

long shadowrun_function_count(
	void)
{
	return shadowrun_mode_active() ? SHADOWRUN_FUNCTION_COUNT : 0;
}

struct hs_function_definition *shadowrun_function_get(
	long index)
{
	if (index < 0 || index >= shadowrun_function_count())
		return NULL;
	return &shadowrun_functions[index];
}

long shadowrun_function_find(
	char const *name)
{
	long index;

	for (index = 0; name && index < shadowrun_function_count(); index++)
	{
		if (!_stricmp(shadowrun_functions[index].name, name))
			return index;
	}
	return NONE;
}

static void shadowrun_function_evaluate(
	short function_index,
	long thread_index,
	boolean initialize)
{
	long index = function_index - hs_function_table_count;
	long *arguments;
	struct hs_function_definition *function = shadowrun_function_get(index);
	struct data_iterator iterator;
	struct player_datum *player;
	long magic, count = 0;

	if (!function)
	{
		hs_return(thread_index, 0);
		return;
	}
	arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	if (!arguments)
		return;
	if (!strcmp(function->name, "sr_place_ninjas"))
	{
		short wanted = *(short *)arguments;

		/* (a cheat: none in an online game) */
		if (shadowrun_mode_cheat_refused("sr_place_ninjas"))
		{
			hs_return(thread_index, 0);
			return;
		}

		shadowrun_mode_log("script: (sr_place_ninjas %d) placed %ld", wanted,
			shadowrun_enemies_place_near_player(wanted));
		hs_return(thread_index, 0);
		return;
	}
	magic = arguments[0];
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long player_index = iterator.datum_index;

		if (!strcmp(function->name, "player_change_magic"))
			shadowrun_abilities_give(player_index, magic);
		else
			shadowrun_abilities_select(player_index, magic + 1);
		count++;
	}
	shadowrun_mode_log("script: (%s %ld) for %ld players", function->name, magic, count);
	hs_return(thread_index, 0);
}
