/*
TAG_SCHEMA_GROUPS.C

The tag groups' schemas (tag_schema.h), from each tag_schema_*.c.
*/

/* ---------- headers */

#include "cseries.h"
#include "cache/physical_memory_map.h"
#include "../../../linux/game/tag_schema.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "ai/actor_types.h"

#include <string.h>

/* ---------- globals */

struct tag_schema_group const *const tag_schema_group_lists[] =
{
	tag_schema_object_groups,
	tag_schema_model_groups,
	tag_schema_collision_groups,
	tag_schema_render_groups,
	tag_schema_effect_groups,
	tag_schema_scenario_groups,
	NULL
};

/* (cache/physical_memory_map.h's tag cache) */
struct tag_schema_layout const tag_schema_xbox_layout =
{
	"Xbox",
	tag_schema_group_lists,
	NULL,
	TAG_CACHE_LARGEST_SIZE,
	0
};

/* Stubbs the Zombie's maps (port/common/modes/stubbs/game/stubbs_mode.c), once Stubbs
mode has rewritten their tags in the Xbox layout: the Xbox layout, but for
the maxima Stubbs's tools went past where the game has no array of that
size: a model's shaders (his characters have up to 35; the 32 is Halo's
tools', and the game reads them by the block's count); and, where the build
has room for them (HALO_STUBBS_LIMITS), his material types: the globals'
materials, a material effect's and a projectile's responses to them, and
each material type field; and his teams, a unit's default team and an
encounter's */
enum
{
	STUBBS_MAXIMUM_SHADERS_PER_MODEL = 64,
};

static long tag_schema_stubbs_field_maximum(
	struct tag_schema_field const *field,
	long maximum)
{
	struct tag_schema_definition const *element = field->definition;

	if (field->type == _tag_schema_block && field->name && !strcmp(field->name, "shaders") &&
		element && element->name && !strcmp(element->name, "model_shader_reference"))
	{
		return STUBBS_MAXIMUM_SHADERS_PER_MODEL;
	}
#ifdef HALO_STUBBS_LIMITS
	if (maximum == NUMBER_OF_HALO_MATERIAL_TYPES && field->name &&
		((field->type == _tag_schema_block &&
			(!strcmp(field->name, "materials") || !strcmp(field->name, "material_responses"))) ||
		(field->type == _tag_schema_enum &&
			(!strcmp(field->name, "material_type") || !strcmp(field->name, "shield_material_type") ||
			!strcmp(field->name, "runtime_physics_material_type") || !strcmp(field->name, "runtime_material_type")))))
	{
		return NUMBER_OF_MATERIAL_TYPES;
	}
	if (maximum == NUMBER_OF_SOLO_CAMPAIGN_TEAMS && field->type == _tag_schema_enum && field->name &&
		(!strcmp(field->name, "default_team") || !strcmp(field->name, "team_index")))
	{
		return NUMBER_OF_STUBBS_CAMPAIGN_TEAMS;
	}
#endif
	return maximum;
}

struct tag_schema_layout const tag_schema_stubbs_layout =
{
	"Stubbs",
	tag_schema_group_lists,
	NULL,
	TAG_CACHE_LARGEST_SIZE,
	0,
	tag_schema_stubbs_field_maximum
};

/* the Shadowrun prototype's maps (port/common/modes/shadowrun/game/shadowrun_mode.c): the
Xbox layout, but for its actor types and its third grenade type, the anti-magic grenade (its
globals' grenades and an equipment's or a unit's grenade type: its
executable keeps three counts, its unit's 0x2E2..0x2E4), which the port's
extra grenade types play (mcc_grenades.c). A fourth: the 2005 build's
globals' "tree of life grenade" (its Tree of Life is thrown: its 0x17A9B0
sets the unit's 0x2E6 to 3); their fifth is empty */
enum
{
	SHADOWRUN_NUMBER_OF_GRENADE_TYPES = 4,
};

static long tag_schema_shadowrun_field_maximum(
	struct tag_schema_field const *field,
	long maximum)
{
	if (maximum == 2 && field->name &&
		((field->type == _tag_schema_enum && !strcmp(field->name, "grenade_type")) ||
		(field->type == _tag_schema_block && !strcmp(field->name, "grenades"))))
	{
		return SHADOWRUN_NUMBER_OF_GRENADE_TYPES;
	}
	/* its 2005 build's actor types: 24 (actor_types.c) */
	if (field == tag_schema_actor_type_field)
		return NUMBER_OF_SHADOWRUN_ACTOR_TYPES;
	return maximum;
}

/* (its own groups first: tag_schema_shadowrun.c) */
struct tag_schema_layout const tag_schema_shadowrun_layout =
{
	"Shadowrun",
	tag_schema_shadowrun_group_lists,
	NULL,
#ifdef HALO_HALO2
	/* (Halo's TAG_CACHE_SIZE: with Halo 2 mode built in it is the mode's,
	chosen at run time, physical_memory_map.h) */
	0x1600000,
#else
	TAG_CACHE_SIZE,
#endif
	0,
	tag_schema_shadowrun_field_maximum
};
