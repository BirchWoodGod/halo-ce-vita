/*
CE_REPAIRS.C

Custom Edition and HaloMD maps' tags repaired where Halo PC's engine let
them be (cache_files.c, the maps past the Xbox's). Such maps were built by
Halo PC's tools and by others that edited the tags afterwards, and some have
things Halo PC's engine read without checking them, where this one asserts
or reads past a tag's end:

  - predicted resources (what the game reads ahead when an object, a
    first-person weapon, the UI or a BSP's cluster comes into view) naming a
    tag that is not a bitmap or sound, or a bitmap past the bitmap tag's:
    dropped (they are only read ahead);
  - predicted resources naming their tag with the salt of another build of
    the map's tags: given the tag's own (Halo PC's engine took the index
    alone, as cache_files.c does for these maps);
  - an object tag whose type is not its group's (a HaloMD map's scenery
    typed a light fixture, which Halo PC's engine made a light fixture of,
    reading the rest of a light fixture past the scenery's end): given its
    group's type;
  - an object's modifier shader that is not a shader, or of a type that
    cannot modify an object (an environment or model shader: Halo PC's
    engine, and this one, draw the object without it, this one logging
    each frame it is drawn): none;
  - a model's shader naming a tag that is not a shader (a HaloMD map's
    model has a light for one, which Halo PC's engine drew with whatever it
    found there): given the model's first shader that is one, or else the
    map's first shader; one naming a shader with the salt of another build:
    given the shader's own;
  - the scenario the map's header names with a group other than the
    scenario's (a map protector renames it: h2_ascension's, Headlong_PB2's
    and pitfall's is 'prot'), which Halo PC's engine took as the scenario
    whatever its group said: given the scenario's group, before the map's
    scenario is checked (ce_map_checks.c);
  - a tag whose parent groups are not its group's (Invader leaves a
    vehicle's and a water shader's none: beavercreek_rev_beta's), which
    the game's tag_get checks a vehicle against as an object: given its
    group's;
  - in a model of an old Halo PC mod (each of which Halo PC's engine let be):
    a marker on a region or node past the model's (h3valhall's warthog has
    its seats' on region 1 of 1), given the first, as Halo PC's tag schema
    corrects it when the tags load; a part without vertices, its strip
    naming vertices it does not have (greatwall's has one naming vertex 2 of
    0), dropped (its neighbours' links to it cut, those after it numbered
    as they now are). Its strip's indices and its vertices' nodes, in the
    model data, are repaired as the model is converted (ce_models.c);
  - a shader whose type is not its group's (drunktank's cyborg armor, a
    model shader typed 0): given its group's;
  - a model's or animation graph's nodes linked into a loop (a node's
    sibling or child one reached already: [h3]_sandtrap's cyborg graph has
    its spine's next sibling the pelvis, the first node), which the game
    walks without end, past its arrays of nodes: that link cut; and a
    node's link past the nodes (h2_ascension's has its parents a byte too
    high, 256 for 1): a sibling or child cut, a parent made the one the
    nodes' tree gives it;
  - a bitmap in MCC's high-quality compression (format 18: BC7, which
    Chimera draws on Halo PC and Halo PC's engine refused): made DXT5's
    format, whose 4x4 blocks are its size, and marked so that its blocks are
    decoded as BC7's when it is drawn (ce_bitmap_is_bc7: xbox_texture_cache.c,
    xbox_textures.c);
  - a structure BSP's tag given an address (a map tool leaves one:
    cursed-bloodgulch's), which Halo PC's engine let be and set as the BSP
    loaded, where the game asserts it has none: none, before the map is
    checked (ce_map_checks.c), as the BSP's own is set when it loads
    (cache_files.c);
  - an effect's flags, in Gearbox's layout ("must be deterministic" in bit
    2, where the Xbox has it in bit 1: ce_effect_flags.h): read as the
    Xbox's, so that its effects are deterministic where Halo PC's are;
  - a block or data that runs on into the next tag's root, which Halo PC's
    retail tools left (a HaloMD map's scenario's script syntax and strings,
    sized to their most where the tool wrote only what was used, and the
    retail UI's var_kill_penalty strings' last definition word): given room
    of its own, the map's bytes copied and the rest zero, so that what the
    game writes there (a console command's syntax) is no other tag's. As the
    tags load only (it takes room in the tag cache), before Halo PC's tag
    schema checks them (tag_schema_pc.c).

The repairs are made before the map is opened, to the image it is checked
in (ce_map_checks.c, so that its checks see the map as it will play), and
again when its tags load and when each of its BSPs loads; a block or field
that lies over the map's tag header or tag index is let be, when it is
checked as when it loads (ce_tags_writable, ce_map_checks.h). Nothing here
touches an Xbox map: only the maps in the slot past the Xbox's are read this
way (cache_files_windows.c).
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"
#include "cseries_windows.h"
#include "errors.h"
#include "structures/structure_bsp_definitions.h"
#include "../../../linux/game/ce_map_checks.h"
#include "../../../linux/game/ce_effect_flags.h"
#include "../../../linux/game/ce_bitmap_reduce.h"

#include <stdio.h>
#include <string.h>

/* ---------- constants */

enum
{
	/* (a tag block's or tag data's count or size: larger ones would not
	fit in a tag cache in any case) */
	CE_MAXIMUM_ELEMENTS = 0x10000,

	/* predicted resources (predicted_resources.h): their type, resource
	index and tag index */
	PREDICTED_RESOURCE_SIZE = 0x08,
	PREDICTED_RESOURCE_BITMAP = 0,
	PREDICTED_RESOURCE_SOUND = 1,
	/* their blocks: an object's (object_definitions.h), a weapon's first
	person's (weapon_definitions.h) and the scenario's UI's
	(scenario_definitions.h) */
	OBJECT_PREDICTED_RESOURCES_OFFSET = 0x170,
	WEAPON_PREDICTED_RESOURCES_OFFSET = 0x4e4,
	SCENARIO_PREDICTED_RESOURCES_OFFSET = 0xec,

	/* the scenario's scripts' syntax and strings (scenario_definitions.h's
	hs_syntax_data and hs_string_constants: tag data, its address at 0xc),
	and a unicode string list's strings (a block of tag data) */
	SCENARIO_SYNTAX_DATA_OFFSET = 0x474,
	SCENARIO_STRING_CONSTANTS_OFFSET = 0x488,
	UNICODE_STRING_SIZE = 0x14,
	/* an object's modifier shader (object_definitions.h: a tag reference,
	its tag index last) */
	OBJECT_MODIFIER_SHADER_OFFSET = 0x90,
	TAG_REFERENCE_INDEX_OFFSET = 0x0c,
	/* a shader's type (shader_definitions.h), Halo PC's: those that can be
	modifiers (shaders.c, shader_type_is_valid_for_modifier: 1, and
	transparent to plasma, with Halo PC's extended chicago at 7) */
	SHADER_TYPE_OFFSET = 0x24,
	SHADER_TYPE_FIRST_MODIFIER = 5,
	SHADER_TYPE_LAST_MODIFIER = 11,
	/* (bitmap_group.h: its bitmaps block) */
	BITMAP_GROUP_BITMAPS_OFFSET = 0x60,
	/* a bitmap (bitmap_group.h's bitmap_data): its format and flags; MCC's
	high-quality compression (BC7), DXT5 and the compressed flag
	(bitmaps.h); the port's mark of a BC7 bitmap made DXT5's format, kept in
	its mipmap pad, which nothing reads, so bitmap_verify still sees Halo's
	own flags only; a high flag no Halo tool sets, cleared from every bitmap
	as before */
	BITMAP_DATA_SIZE = 0x30,
	BITMAP_DATA_FORMAT_OFFSET = 0x0c,
	BITMAP_DATA_FLAGS_OFFSET = 0x0e,
	BITMAP_DATA_MIPMAP_PAD_OFFSET = 0x16,
	BITMAP_FORMAT_DXT5 = 16,
	BITMAP_FORMAT_BC7 = 18,
	BITMAP_COMPRESSED_FLAG = 0x02,
	BITMAP_PORT_BC7_MARK = 0x4337,
	BITMAP_STRAY_HIGH_FLAG = 0x8000,
	/* a bitmap tag's type (bitmap_group.h's bitmap_group, its first
	field) */
	BITMAP_GROUP_TYPE_OFFSET = 0x00,
	/* the most bytes of a HUD, menu or globals tag read for the bitmaps it
	refers to (ce_interface_bitmaps_find; the largest in the maps tested,
	a globals tag, has 33 KB) */
	CE_INTERFACE_TAG_MOST_BYTES = 256 * 1024,

	/* a model's shaders (model_definitions.h): each a tag reference and
	a permutation */
	MODEL_SHADERS_OFFSET = 0xdc,
	MODEL_SHADER_SIZE = 0x20,
	MODEL_HEADER_SIZE = 0xe8,
	SHADER_GROUP = 'shdr',
	/* a model's markers, regions and geometries (ce_models.c): each
	marker's instances, each its region's and node's index (bytes); each
	geometry's parts, each its neighbours (signed bytes) and its vertices'
	count */
	MODEL_MARKERS_OFFSET = 0xac,
	MODEL_REGIONS_OFFSET = 0xc4,
	MODEL_GEOMETRIES_OFFSET = 0xd0,
	MODEL_MARKER_SIZE = 0x40,
	MODEL_MARKER_INSTANCES_OFFSET = 0x34,
	MODEL_MARKER_INSTANCE_SIZE = 0x20,
	MODEL_MARKER_INSTANCE_REGION_OFFSET = 0x00,
	MODEL_MARKER_INSTANCE_NODE_OFFSET = 0x02,
	MODEL_REGION_SIZE = 0x4c,
	MODEL_GEOMETRY_SIZE = 0x30,
	MODEL_GEOMETRY_PARTS_OFFSET = 0x24,
	MODEL_PART_SIZE = 0x84,
	MODEL_PART_PREVIOUS_PART_OFFSET = 0x06,
	MODEL_PART_NEXT_PART_OFFSET = 0x07,
	MODEL_PART_VERTEX_COUNT_OFFSET = 0x58,
	SCENARIO_GROUP = 'scnr',

	/* a model's and an animation graph's nodes (model_definitions.h,
	model_animation_definitions.h): each its next sibling, first child and
	parent, at the same place; the most either has (ce_models.c) */
	MODEL_NODES_OFFSET = 0xb8,
	MODEL_NODE_SIZE = 0x9c,
	ANIMATION_GRAPH_NODES_OFFSET = 0x68,
	ANIMATION_GRAPH_NODE_SIZE = 0x40,
	NODE_LINKS_OFFSET = 0x20,
	CE_MAXIMUM_NODES = 64,
};

/* ---------- structures */

/* what was repaired, for the log */
struct ce_repair_counts
{
	long predicted_resources_dropped;
	long predicted_resources_salted;
	long object_types;
	long modifier_shaders;
	long model_shaders;
	long node_links;
	long parent_groups;
	long bc7_bitmaps;
	long deterministic_effects;
	long bitmaps_reduced;
	long markers_repaired;
	long parts_dropped;
	long shader_types;
};

/* ---------- globals */

/* the object types' groups, by type (object_definitions.h, objects.c) */
static unsigned long const ce_object_type_groups[] =
{
	'bipd', 'vehi', 'weap', 'eqip', 'garb', 'proj', 'scen', 'mach', 'ctrl', 'lifi', 'plac', 'ssce',
};

/* the groups with parents, and their parents (tag_groups.c's, as Halo PC
has them) */
static struct
{
	unsigned long group_tag;
	unsigned long parent_group_tags[2];
} const ce_group_parents[] =
{
	{ 'bipd', { 'unit', 'obje' } },
	{ 'vehi', { 'unit', 'obje' } },
	{ 'weap', { 'item', 'obje' } },
	{ 'eqip', { 'item', 'obje' } },
	{ 'garb', { 'item', 'obje' } },
	{ 'mach', { 'devi', 'obje' } },
	{ 'ctrl', { 'devi', 'obje' } },
	{ 'lifi', { 'devi', 'obje' } },
	{ 'proj', { 'obje', 0xffffffff } },
	{ 'scen', { 'obje', 0xffffffff } },
	{ 'plac', { 'obje', 0xffffffff } },
	{ 'ssce', { 'obje', 0xffffffff } },
	{ 'unit', { 'obje', 0xffffffff } },
	{ 'item', { 'obje', 0xffffffff } },
	{ 'devi', { 'obje', 0xffffffff } },
	{ 'senv', { 'shdr', 0xffffffff } },
	{ 'soso', { 'shdr', 0xffffffff } },
	{ 'sotr', { 'shdr', 0xffffffff } },
	{ 'schi', { 'shdr', 0xffffffff } },
	{ 'scex', { 'shdr', 0xffffffff } },
	{ 'swat', { 'shdr', 0xffffffff } },
	{ 'sgla', { 'shdr', 0xffffffff } },
	{ 'smet', { 'shdr', 0xffffffff } },
	{ 'spla', { 'shdr', 0xffffffff } },
};

/* the loaded map's tags (ce_repairs_tags_loaded), for its BSPs' */
static struct ce_tag_instance *ce_loaded_instances;
static long ce_loaded_tag_count;

unsigned long ce_resources_allocate(unsigned long size);
static long ce_overruns_repair(struct ce_image const *image, void *tag_instances, long tag_count,
	unsigned long scenario_tag_index);

/* ---------- private code */

static struct ce_tag_instance *ce_instance(
	void *tag_instances,
	long index)
{
	return (struct ce_tag_instance *)((byte *)tag_instances + index * CE_TAG_INSTANCE_SIZE);
}

/* the instance a tag index names by its index alone (as Halo PC's engine
took it), or NULL */
static struct ce_tag_instance *ce_instance_by_index(
	void *tag_instances,
	long tag_count,
	unsigned long tag_index)
{
	if (tag_index == 0xffffffff || (tag_index & 0xffff) >= (unsigned long)tag_count)
		return NULL;
	return ce_instance(tag_instances, (long)(tag_index & 0xffff));
}

static boolean ce_is_of_group(
	struct ce_tag_instance const *instance,
	unsigned long group_tag)
{
	return instance->group_tag == group_tag || instance->parent_group_tags[0] == group_tag ||
		instance->parent_group_tags[1] == group_tag;
}

static boolean ce_is_shader(
	struct ce_tag_instance const *instance)
{
	return instance->group_tag == 'scex' || ce_is_of_group(instance, SHADER_GROUP);
}

/* a tag block at field (count, address): its elements, if all of them are
in the image (no refusal: the checks refuse what they read) */
static byte *ce_block(
	struct ce_image const *image,
	byte const *field,
	unsigned long element_size,
	long *count)
{
	long block_count = (long)ce_read_long(field);
	byte *elements;

	*count = 0;
	if (block_count <= 0 || block_count > CE_MAXIMUM_ELEMENTS)
		return NULL;
	elements = ce_image_pointer(image, ce_read_long(field + 4), (unsigned long)block_count * element_size);
	if (elements)
		*count = block_count;
	return elements;
}

/* a predicted resources block: those naming nothing they can be dropped
(the rest moved down over them, the count lessened), those naming their tag
with another salt given its own */
static void ce_predicted_resources_repair(
	struct ce_image const *image,
	byte *field,
	void *tag_instances,
	long tag_count,
	struct ce_repair_counts *counts)
{
	long count, index, kept = 0;
	byte *resources = ce_block(image, field, PREDICTED_RESOURCE_SIZE, &count);

	/* (a block that lies over the tag header or tag index is let be:
	ce_map_checks.h) */
	if (!resources || !ce_tags_writable(field, 4) ||
		!ce_tags_writable(resources, (unsigned long)count * PREDICTED_RESOURCE_SIZE))
	{
		return;
	}
	for (index = 0; index < count; index++)
	{
		byte *resource = resources + index * PREDICTED_RESOURCE_SIZE;
		short type = ce_read_short(resource);
		short resource_index = ce_read_short(resource + 2);
		unsigned long tag_index = ce_read_long(resource + 4);
		struct ce_tag_instance *instance = ce_instance_by_index(tag_instances, tag_count, tag_index);
		boolean valid = TRUE;

		if (type == PREDICTED_RESOURCE_BITMAP)
		{
			byte *group = instance && instance->group_tag == 'bitm' ?
				ce_image_pointer(image, instance->base_address, BITMAP_GROUP_BITMAPS_OFFSET + 4) : NULL;

			valid = group && resource_index >= 0 &&
				(unsigned long)resource_index < ce_read_long(group + BITMAP_GROUP_BITMAPS_OFFSET);
		}
		else if (type == PREDICTED_RESOURCE_SOUND)
			valid = instance && instance->group_tag == 'snd!';
		if (!valid)
		{
			counts->predicted_resources_dropped++;
			continue;
		}
		if (instance && instance->tag_index != tag_index)
		{
			ce_write_long(resource + 4, instance->tag_index);
			counts->predicted_resources_salted++;
		}
		if (kept != index)
			memmove(resources + kept * PREDICTED_RESOURCE_SIZE, resource, PREDICTED_RESOURCE_SIZE);
		kept++;
	}
	if (kept != count)
		ce_write_long(field, (unsigned long)kept);
}

/* an object tag's type made its group's, if it is not */
static void ce_object_type_repair(
	struct ce_image const *image,
	struct ce_tag_instance const *instance,
	struct ce_repair_counts *counts)
{
	byte *object = ce_image_pointer(image, instance->base_address, OBJECT_PREDICTED_RESOURCES_OFFSET + 0xc);
	short type, group_type;

	if (!object)
		return;
	for (group_type = 0; group_type < (short)NUMBEROF(ce_object_type_groups); group_type++)
	{
		if (ce_object_type_groups[group_type] == instance->group_tag)
			break;
	}
	type = ce_read_short(object);
	if (group_type >= (short)NUMBEROF(ce_object_type_groups) || type == group_type ||
		!ce_tags_writable(object, sizeof(short)))
	{
		return;
	}
	error(_error_silent, "%s map: object %s is typed %d, not its group's %d (made its group's)",
		ce_map_family_name(), ce_image_tag_name(image, instance), type, group_type);
	memcpy(object, &group_type, sizeof(group_type));
	counts->object_types++;
}

/* an object's modifier shader made none if it is not a shader, or not of
a type that can be one (render_objects.c draws the object without it) */
static void ce_modifier_shader_repair(
	struct ce_image const *image,
	struct ce_tag_instance const *instance,
	void *tag_instances,
	long tag_count,
	struct ce_repair_counts *counts)
{
	byte *reference = ce_image_pointer(image, instance->base_address + OBJECT_MODIFIER_SHADER_OFFSET, 0x10);
	struct ce_tag_instance *shader;
	byte *data;
	short type;

	if (!reference || ce_read_long(reference + TAG_REFERENCE_INDEX_OFFSET) == 0xffffffff ||
		!ce_tags_writable(reference + TAG_REFERENCE_INDEX_OFFSET, 4))
	{
		return;
	}
	shader = ce_instance_by_index(tag_instances, tag_count, ce_read_long(reference + TAG_REFERENCE_INDEX_OFFSET));
	data = shader && ce_is_shader(shader) ? ce_image_pointer(image, shader->base_address, SHADER_TYPE_OFFSET + 2) :
		NULL;
	type = data ? ce_read_short(data + SHADER_TYPE_OFFSET) : -1;
	if (type == 1 || (type >= SHADER_TYPE_FIRST_MODIFIER && type <= SHADER_TYPE_LAST_MODIFIER))
	{
		if (shader->tag_index != ce_read_long(reference + TAG_REFERENCE_INDEX_OFFSET))
			ce_write_long(reference + TAG_REFERENCE_INDEX_OFFSET, shader->tag_index);
		return;
	}
	ce_write_long(reference + TAG_REFERENCE_INDEX_OFFSET, 0xffffffff);
	counts->modifier_shaders++;
}

/* a model's shaders that name a tag that is not a shader (or a shader of
another salt) repaired */
static void ce_model_shaders_repair(
	struct ce_image const *image,
	struct ce_tag_instance const *instance,
	void *tag_instances,
	long tag_count,
	struct ce_repair_counts *counts)
{
	byte *model = ce_image_pointer(image, instance->base_address, MODEL_HEADER_SIZE);
	byte *shaders;
	long count, index;
	struct ce_tag_instance *substitute = NULL;

	if (!model)
		return;
	shaders = ce_block(image, model + MODEL_SHADERS_OFFSET, MODEL_SHADER_SIZE, &count);
	if (shaders && !ce_tags_writable(shaders, (unsigned long)count * MODEL_SHADER_SIZE))
		return;
	for (index = 0; index < count; index++)
	{
		byte *reference = shaders + index * MODEL_SHADER_SIZE;
		struct ce_tag_instance *shader = ce_instance_by_index(tag_instances, tag_count,
			ce_read_long(reference + TAG_REFERENCE_INDEX_OFFSET));

		if (shader && ce_is_shader(shader))
		{
			if (shader->tag_index != ce_read_long(reference + TAG_REFERENCE_INDEX_OFFSET))
				ce_write_long(reference + TAG_REFERENCE_INDEX_OFFSET, shader->tag_index);
			continue;
		}
		/* (the model's first shader that is one, else the map's first) */
		if (!substitute)
		{
			long other;

			for (other = 0; other < count && !substitute; other++)
			{
				struct ce_tag_instance *candidate = ce_instance_by_index(tag_instances, tag_count,
					ce_read_long(shaders + other * MODEL_SHADER_SIZE + TAG_REFERENCE_INDEX_OFFSET));

				if (candidate && ce_is_shader(candidate))
					substitute = candidate;
			}
			for (other = 0; other < tag_count && !substitute; other++)
			{
				if (ce_is_shader(ce_instance(tag_instances, other)))
					substitute = ce_instance(tag_instances, other);
			}
			if (!substitute)
				return;
		}
		ce_write_long(reference, substitute->group_tag);
		ce_write_long(reference + TAG_REFERENCE_INDEX_OFFSET, substitute->tag_index);
		counts->model_shaders++;
	}
}

/* a model's or an animation graph's nodes (the block at field, each
node_size bytes): a next sibling or first child past the nodes cut, then the
nodes walked from the first, by next siblings and first children, as the
game walks them, and a link to a node reached already cut; a parent past
the nodes made the node's parent in that walk (none if it is not reached) */
static void ce_node_links_repair(
	struct ce_image const *image,
	byte *field,
	unsigned long node_size,
	struct ce_repair_counts *counts)
{
	long node_count;
	byte *nodes = ce_block(image, field, node_size, &node_count);
	boolean reached[CE_MAXIMUM_NODES];
	short parents[CE_MAXIMUM_NODES];
	short queue[CE_MAXIMUM_NODES];
	long read_index = 0, write_index = 0, index;

	if (!nodes || node_count > CE_MAXIMUM_NODES || !ce_tags_writable(nodes, (unsigned long)node_count * node_size))
		return;
	for (index = 0; index < node_count; index++)
	{
		byte *links = nodes + index * node_size + NODE_LINKS_OFFSET;
		long link;

		for (link = 0; link < 2; link++)
		{
			short linked = ce_read_short(links + link * sizeof(short));

			if (linked != NONE && (linked < 0 || linked >= node_count))
			{
				ce_write_short(links + link * sizeof(short), NONE);
				counts->node_links++;
			}
		}
	}
	memset(reached, 0, sizeof(reached));
	reached[0] = TRUE;
	parents[0] = NONE;
	queue[write_index++] = 0;
	while (read_index < write_index)
	{
		short node_index = queue[read_index++];
		byte *links = nodes + node_index * node_size + NODE_LINKS_OFFSET;
		long link;

		/* (its next sibling, of its parent, then its first child) */
		for (link = 0; link < 2; link++)
		{
			short linked = ce_read_short(links + link * sizeof(short));

			if (linked == NONE)
				continue;
			if (reached[linked])
			{
				ce_write_short(links + link * sizeof(short), NONE);
				counts->node_links++;
				continue;
			}
			reached[linked] = TRUE;
			parents[linked] = link ? node_index : parents[node_index];
			queue[write_index++] = linked;
		}
	}
	for (index = 0; index < node_count; index++)
	{
		byte *parent = nodes + index * node_size + NODE_LINKS_OFFSET + 2 * sizeof(short);
		short parent_index = ce_read_short(parent);

		if (parent_index != NONE && (parent_index < 0 || parent_index >= node_count))
		{
			ce_write_short(parent, reached[index] ? parents[index] : NONE);
			counts->node_links++;
		}
	}
}

/* a model's marker instances on a region or node past the model's given its
first, as Halo PC's tag schema corrects them when the tags load (tag_validate.c;
h3valhall's warthog has its seats' markers on region 1 of 1, which Halo PC's
engine found with the object's permutation of a region it does not have) */
static void ce_model_markers_repair(
	struct ce_image const *image,
	byte *model,
	struct ce_repair_counts *counts)
{
	long marker_count, region_count, node_count, marker;
	byte *markers = ce_block(image, model + MODEL_MARKERS_OFFSET, MODEL_MARKER_SIZE, &marker_count);

	ce_block(image, model + MODEL_REGIONS_OFFSET, MODEL_REGION_SIZE, &region_count);
	ce_block(image, model + MODEL_NODES_OFFSET, MODEL_NODE_SIZE, &node_count);
	/* (a model of no regions or nodes is left to the checks, which refuse
	it) */
	if (!region_count || !node_count)
		return;
	for (marker = 0; markers && marker < marker_count; marker++)
	{
		long count, index;
		byte *instances = ce_block(image, markers + marker * MODEL_MARKER_SIZE + MODEL_MARKER_INSTANCES_OFFSET,
			MODEL_MARKER_INSTANCE_SIZE, &count);

		for (index = 0; instances && index < count; index++)
		{
			byte *instance = instances + index * MODEL_MARKER_INSTANCE_SIZE;
			byte *region = instance + MODEL_MARKER_INSTANCE_REGION_OFFSET;
			byte *node = instance + MODEL_MARKER_INSTANCE_NODE_OFFSET;

			if ((*region < region_count && *node < node_count) ||
				!ce_tags_writable(instance, MODEL_MARKER_INSTANCE_SIZE))
			{
				continue;
			}
			if (*region >= region_count)
				*region = 0;
			if (*node >= node_count)
				*node = 0;
			counts->markers_repaired++;
		}
	}
}

/* a model's parts without vertices dropped (each part's strip names at least
two vertices: ce_models_check would refuse them), the rest moved down over
them and the count lessened; a neighbour's link to one cut, a link to a part
after it made the number that part now has */
static void ce_model_parts_repair(
	struct ce_image const *image,
	byte *model,
	struct ce_repair_counts *counts)
{
	long geometry_count, geometry;
	byte *geometries = ce_block(image, model + MODEL_GEOMETRIES_OFFSET, MODEL_GEOMETRY_SIZE, &geometry_count);

	for (geometry = 0; geometries && geometry < geometry_count; geometry++)
	{
		byte *field = geometries + geometry * MODEL_GEOMETRY_SIZE + MODEL_GEOMETRY_PARTS_OFFSET;
		/* (each part's number once those are dropped, NONE if it is: a
		neighbour is a signed byte, and names one of the first 128) */
		signed char numbers[128];
		long count, index, kept = 0;
		byte *parts = ce_block(image, field, MODEL_PART_SIZE, &count);

		if (!parts)
			continue;
		for (index = 0; index < count; index++)
		{
			boolean dropped = !ce_read_long(parts + index * MODEL_PART_SIZE + MODEL_PART_VERTEX_COUNT_OFFSET);

			if (index < (long)NUMBEROF(numbers))
				numbers[index] = dropped ? NONE : (signed char)kept;
			if (!dropped)
				kept++;
		}
		if (kept == count || !ce_tags_writable(field, 4) ||
			!ce_tags_writable(parts, (unsigned long)count * MODEL_PART_SIZE))
		{
			continue;
		}
		counts->parts_dropped += count - kept;
		kept = 0;
		for (index = 0; index < count; index++)
		{
			byte *part = parts + index * MODEL_PART_SIZE;
			long side;

			if (!ce_read_long(part + MODEL_PART_VERTEX_COUNT_OFFSET))
				continue;
			for (side = 0; side < 2; side++)
			{
				signed char *neighbour = (signed char *)(part + (side ? MODEL_PART_NEXT_PART_OFFSET :
					MODEL_PART_PREVIOUS_PART_OFFSET));

				/* (one past the parts is left to the checks, which refuse it) */
				if (*neighbour >= 0 && *neighbour < count)
					*neighbour = numbers[(long)*neighbour];
			}
			if (kept != index)
				memmove(parts + kept * MODEL_PART_SIZE, part, MODEL_PART_SIZE);
			kept++;
		}
		ce_write_long(field, (unsigned long)kept);
	}
}

/* a shader given its group's type, if it has another (Halo PC's numbering:
ce_models.c's ce_shaders_check, and ce_shaders_tags_loaded, which makes it
the Xbox's after this) */
static void ce_shader_type_repair(
	struct ce_image const *image,
	struct ce_tag_instance const *instance,
	struct ce_repair_counts *counts)
{
	static struct
	{
		unsigned long group_tag;
		short type;
	} const types[] =
	{
		{ 'senv', 3 }, { 'soso', 4 }, { 'sotr', 5 }, { 'schi', 6 }, { 'scex', 7 },
		{ 'swat', 8 }, { 'sgla', 9 }, { 'smet', 10 }, { 'spla', 11 },
	};
	byte *shader;
	long index;

	for (index = 0; index < (long)NUMBEROF(types); index++)
	{
		if (types[index].group_tag == instance->group_tag)
			break;
	}
	if (index >= (long)NUMBEROF(types))
		return;
	shader = ce_image_pointer(image, instance->base_address, SHADER_TYPE_OFFSET + sizeof(short));
	if (!shader || ce_read_short(shader + SHADER_TYPE_OFFSET) == types[index].type ||
		!ce_tags_writable(shader + SHADER_TYPE_OFFSET, sizeof(short)))
	{
		return;
	}
	ce_write_short(shader + SHADER_TYPE_OFFSET, types[index].type);
	counts->shader_types++;
}

/* a tag given its group's parent groups, if it has others */
static void ce_parent_groups_repair(
	struct ce_tag_instance *instance,
	struct ce_repair_counts *counts)
{
	long index;

	for (index = 0; index < NUMBEROF(ce_group_parents); index++)
	{
		if (ce_group_parents[index].group_tag != instance->group_tag)
			continue;
		if (instance->parent_group_tags[0] != ce_group_parents[index].parent_group_tags[0] ||
			instance->parent_group_tags[1] != ce_group_parents[index].parent_group_tags[1])
		{
			instance->parent_group_tags[0] = ce_group_parents[index].parent_group_tags[0];
			instance->parent_group_tags[1] = ce_group_parents[index].parent_group_tags[1];
			counts->parent_groups++;
		}
		return;
	}
}

#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
extern int platform_ce_alias;
int config_boolean(char const *name);

/* whether a 64 MB console's Custom Edition map has its large bitmaps' top
levels let go (ce_bitmap_reduce.h; console.ce_reduce_bitmaps), as its tags
are repaired; and the map's bitmap tags a HUD, menu or globals tag refers
to (ce_interface_bitmaps_find), by their tags' index, which keep every
level */
static boolean ce_bitmaps_reducing;
static byte ce_interface_bitmaps[0x10000 / 8];

/* the groups of the tags whose bitmaps the HUD and menus draw by the
pixel (interface.c, ui_widget.c): the unit, weapon and grenade HUDs, the
HUD's globals and its numbers, the menus' widgets, meters, the game's
globals (the motion sensor's and the multiplayer HUD's) and the
multiplayer map descriptions */
static unsigned long const ce_interface_groups[] =
{
	'unhi', 'wphi', 'grhi', 'hudg', 'hud#', 'DeLa', 'metr', 'matg', 'mply',
};

/* the bitmap tags a HUD, menu or globals tag refers to, marked: each such
tag's bytes, up to the next tag's (a map's tool lays out each tag's own
blocks after it), read for a tag reference to a bitmap tag of the map (its
group, then its handle 12 bytes on). By what the tags hold, not by their
names: a protected map names every tag "<protected>" */
static void ce_interface_bitmaps_find(
	struct ce_image const *image,
	void *tag_instances,
	long tag_count)
{
	long index;

	memset(ce_interface_bitmaps, 0, sizeof(ce_interface_bitmaps));
	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance const *instance = ce_instance(tag_instances, index);
		unsigned long start = instance->base_address, end = image->base + image->size;
		long group, other;
		byte *data;
		unsigned long offset;

		for (group = 0; group < (long)NUMBEROF(ce_interface_groups); group++)
		{
			if (instance->group_tag == ce_interface_groups[group])
				break;
		}
		if (group == (long)NUMBEROF(ce_interface_groups) || start < image->base || start >= end)
			continue;
		for (other = 0; other < tag_count; other++)
		{
			unsigned long other_start = ce_instance(tag_instances, other)->base_address;

			if (other_start > start && other_start < end)
				end = other_start;
		}
		if (end - start > CE_INTERFACE_TAG_MOST_BYTES)
			end = start + CE_INTERFACE_TAG_MOST_BYTES;
		data = ce_image_pointer(image, start, end - start);
		if (!data)
			continue;
		for (offset = 0; offset + 16 <= end - start; offset += 4)
		{
			unsigned long tag_index;
			struct ce_tag_instance const *bitmap;

			if (ce_read_long(data + offset) != 'bitm')
				continue;
			tag_index = ce_read_long(data + offset + 12);
			bitmap = ce_instance_by_index(tag_instances, tag_count, tag_index);
			if (bitmap && bitmap->tag_index == tag_index && bitmap->group_tag == 'bitm')
				ce_interface_bitmaps[(tag_index & 0xffff) / 8] |= (byte)(1 << (tag_index & 7));
		}
	}
}

/* whether a bitmap tag is one the HUD or the menus draw: one a HUD, menu
or globals tag refers to, or one under ui\ (the game finds some of those by
their names: virtual_keyboard.c) */
static boolean ce_interface_bitmap(
	struct ce_image const *image,
	struct ce_tag_instance const *instance)
{
	char const *name = ce_image_tag_name(image, instance);

	return (ce_interface_bitmaps[(instance->tag_index & 0xffff) / 8] & (1 << (instance->tag_index & 7))) ||
		(name && strncmp(name, "ui\\", 3) == 0);
}
#endif

/* a bitmap tag's BC7 bitmaps made DXT5's format and marked; the mark taken
from any other; on a 64 MB console, its large bitmaps' top levels let go
(ce_bitmap_reduce) */
static void ce_bitmaps_repair(
	struct ce_image const *image,
	struct ce_tag_instance const *instance,
	struct ce_repair_counts *counts)
{
	byte *group = ce_image_pointer(image, instance->base_address, BITMAP_GROUP_BITMAPS_OFFSET + 0xc);
	byte *bitmaps;
	long count, index;
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	short group_type = group ? ce_read_short(group + BITMAP_GROUP_TYPE_OFFSET) : 0;
	boolean interface_drawn = group && ce_bitmaps_reducing && ce_interface_bitmap(image, instance);
#endif

	if (!group)
		return;
	bitmaps = ce_block(image, group + BITMAP_GROUP_BITMAPS_OFFSET, BITMAP_DATA_SIZE, &count);
	if (bitmaps && !ce_tags_writable(bitmaps, (unsigned long)count * BITMAP_DATA_SIZE))
		return;
	for (index = 0; index < count; index++)
	{
		byte *bitmap = bitmaps + index * BITMAP_DATA_SIZE;
		short format, mark;
		unsigned short flags;

		memcpy(&format, bitmap + BITMAP_DATA_FORMAT_OFFSET, sizeof(format));
		memcpy(&flags, bitmap + BITMAP_DATA_FLAGS_OFFSET, sizeof(flags));
		memcpy(&mark, bitmap + BITMAP_DATA_MIPMAP_PAD_OFFSET, sizeof(mark));
		flags &= (unsigned short)~BITMAP_STRAY_HIGH_FLAG;
		if (format == BITMAP_FORMAT_BC7)
		{
			format = BITMAP_FORMAT_DXT5;
			flags |= BITMAP_COMPRESSED_FLAG;
			mark = BITMAP_PORT_BC7_MARK;
			counts->bc7_bitmaps++;
		}
		else if (mark == BITMAP_PORT_BC7_MARK)
			mark = 0;
		memcpy(bitmap + BITMAP_DATA_FORMAT_OFFSET, &format, sizeof(format));
		memcpy(bitmap + BITMAP_DATA_FLAGS_OFFSET, &flags, sizeof(flags));
		memcpy(bitmap + BITMAP_DATA_MIPMAP_PAD_OFFSET, &mark, sizeof(mark));
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
		if (ce_bitmaps_reducing && ce_bitmap_reduce(bitmap, group_type, interface_drawn))
			counts->bitmaps_reduced++;
#endif
	}
}

/* an effect's flags read as the Xbox's (ce_effect_flags.h) */
static void ce_effect_flags_repair(
	struct ce_image const *image,
	struct ce_tag_instance const *instance,
	struct ce_repair_counts *counts)
{
	byte *effect = ce_image_pointer(image, instance->base_address, CE_EFFECT_FLAGS_OFFSET + 4);
	unsigned long flags;

	if (!effect || !ce_tags_writable(effect + CE_EFFECT_FLAGS_OFFSET, 4))
		return;
	flags = ce_effect_flags_from_gearbox(ce_read_long(effect + CE_EFFECT_FLAGS_OFFSET));
	ce_write_long(effect + CE_EFFECT_FLAGS_OFFSET, flags);
	if (flags & CE_EFFECT_XBOX_MUST_BE_DETERMINISTIC)
		counts->deterministic_effects++;
}

static void ce_repairs_log(
	struct ce_repair_counts const *counts)
{
	char reduced[64] = "";
	char models[256] = "";

	if (ce_map_checking() || !(counts->predicted_resources_dropped | counts->predicted_resources_salted |
		counts->object_types | counts->modifier_shaders | counts->model_shaders | counts->node_links |
		counts->parent_groups | counts->bc7_bitmaps | counts->deterministic_effects | counts->bitmaps_reduced |
		counts->markers_repaired | counts->parts_dropped | counts->shader_types))
	{
		return;
	}
	/* (an old Halo PC mod's alone, so that other maps' line is as it was) */
	if (counts->markers_repaired | counts->parts_dropped | counts->shader_types)
		snprintf(models, sizeof(models), "; %ld model markers on a region or node past their model's given its "
			"first, %ld parts without vertices dropped, %ld shaders given their group's type", counts->markers_repaired,
			counts->parts_dropped, counts->shader_types);
	/* (a 64 MB console's alone: ce_bitmap_reduce.h) */
	if (counts->bitmaps_reduced > 0)
		snprintf(reduced, sizeof(reduced), "; %ld bitmaps without their top levels (a 64 MB console)",
			counts->bitmaps_reduced);
	error(_error_silent, "%s map: %ld predicted resources dropped and %ld given their tags' salts, %ld object "
		"types, %ld modifier shaders and %ld model shaders repaired, %ld node links looping back or out of the nodes, "
		"%ld tags' parent groups, %ld BC7 bitmaps; %ld effects deterministic%s%s", ce_map_family_name(),
		counts->predicted_resources_dropped, counts->predicted_resources_salted, counts->object_types,
		counts->modifier_shaders, counts->model_shaders, counts->node_links, counts->parent_groups,
		counts->bc7_bitmaps, counts->deterministic_effects, models, reduced);
}

/* ---------- public code */

/* the map's structure BSPs' tags given no address (one a map tool left:
it is set as the BSP loads, cache_files.c); the number that had one */
long ce_repairs_bsp_addresses(
	void *tag_instances,
	long tag_count)
{
	long index, count = 0;

	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = ce_instance(tag_instances, index);

		if (instance->group_tag == 'sbsp' && instance->base_address)
		{
			instance->base_address = 0;
			count++;
		}
	}
	return count;
}

/* the scenario the map's header names (scenario_tag_index, which must be a
tag's handle) given the scenario's group if it has another; TRUE if it was */
boolean ce_repairs_scenario_group(
	void *tag_instances,
	long tag_count,
	unsigned long scenario_tag_index)
{
	struct ce_tag_instance *scenario = ce_instance_by_index(tag_instances, tag_count, scenario_tag_index);

	if (!scenario || scenario->tag_index != scenario_tag_index || scenario->group_tag == SCENARIO_GROUP)
		return FALSE;
	scenario->group_tag = SCENARIO_GROUP;
	scenario->parent_group_tags[0] = 0xffffffff;
	scenario->parent_group_tags[1] = 0xffffffff;
	return TRUE;
}

/* the map's tags repaired, in the image they are checked or loaded in (its
resource maps' tags already copied in: ce_resources.c) */
void ce_repairs_apply(
	struct ce_image const *image,
	void *tag_instances,
	long tag_count,
	unsigned long scenario_tag_index)
{
	struct ce_repair_counts counts;
	long index;

	memset(&counts, 0, sizeof(counts));
	/* (first: the repairs below find objects and shaders by their parents) */
	for (index = 0; index < tag_count; index++)
		ce_parent_groups_repair(ce_instance(tag_instances, index), &counts);
	/* (and the shaders' types: an object's modifier shader is kept by its
	shader's type) */
	for (index = 0; index < tag_count; index++)
	{
		if (ce_is_shader(ce_instance(tag_instances, index)))
			ce_shader_type_repair(image, ce_instance(tag_instances, index), &counts);
	}
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	/* (and on a 64 MB console, the bitmaps the HUD and menus draw, which
	keep every level) */
	ce_bitmaps_reducing = platform_ce_alias && config_boolean("console.ce_reduce_bitmaps");
	if (ce_bitmaps_reducing)
		ce_interface_bitmaps_find(image, tag_instances, tag_count);
#endif
	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = ce_instance(tag_instances, index);
		byte *data;

		if (ce_is_of_group(instance, 'obje'))
		{
			ce_object_type_repair(image, instance, &counts);
			ce_modifier_shader_repair(image, instance, tag_instances, tag_count, &counts);
			data = ce_image_pointer(image, instance->base_address, OBJECT_PREDICTED_RESOURCES_OFFSET + 0xc);
			if (data)
				ce_predicted_resources_repair(image, data + OBJECT_PREDICTED_RESOURCES_OFFSET, tag_instances, tag_count,
					&counts);
			data = instance->group_tag == 'weap' ?
				ce_image_pointer(image, instance->base_address, WEAPON_PREDICTED_RESOURCES_OFFSET + 0xc) : NULL;
			if (data)
				ce_predicted_resources_repair(image, data + WEAPON_PREDICTED_RESOURCES_OFFSET, tag_instances, tag_count,
					&counts);
		}
		else if (instance->group_tag == 'mod2')
		{
			ce_model_shaders_repair(image, instance, tag_instances, tag_count, &counts);
			data = ce_image_pointer(image, instance->base_address, MODEL_NODES_OFFSET + 0xc);
			if (data)
				ce_node_links_repair(image, data + MODEL_NODES_OFFSET, MODEL_NODE_SIZE, &counts);
			data = ce_image_pointer(image, instance->base_address, MODEL_HEADER_SIZE);
			if (data)
			{
				ce_model_markers_repair(image, data, &counts);
				ce_model_parts_repair(image, data, &counts);
			}
		}
		else if (instance->group_tag == 'bitm')
			ce_bitmaps_repair(image, instance, &counts);
		else if (instance->group_tag == 'effe')
			ce_effect_flags_repair(image, instance, &counts);
		else if (instance->group_tag == 'antr')
		{
			data = ce_image_pointer(image, instance->base_address, ANIMATION_GRAPH_NODES_OFFSET + 0xc);
			if (data)
				ce_node_links_repair(image, data + ANIMATION_GRAPH_NODES_OFFSET, ANIMATION_GRAPH_NODE_SIZE, &counts);
		}
	}
	{
		struct ce_tag_instance *scenario = ce_instance_by_index(tag_instances, tag_count, scenario_tag_index);
		byte *data = scenario && scenario->group_tag == SCENARIO_GROUP ?
			ce_image_pointer(image, scenario->base_address, SCENARIO_PREDICTED_RESOURCES_OFFSET + 0xc) : NULL;

		if (data)
			ce_predicted_resources_repair(image, data + SCENARIO_PREDICTED_RESOURCES_OFFSET, tag_instances, tag_count,
				&counts);
	}
	ce_repairs_log(&counts);
}

/* whether a bitmap (bitmap_group.h's bitmap_data, in the loaded map's
tags) is one of MCC's BC7 bitmaps, made DXT5's format: its blocks are BC7's
(xbox_texture_cache.c) */
boolean ce_bitmap_is_bc7(
	void const *bitmap)
{
	short format, mark;

	memcpy(&format, (byte const *)bitmap + BITMAP_DATA_FORMAT_OFFSET, sizeof(format));
	memcpy(&mark, (byte const *)bitmap + BITMAP_DATA_MIPMAP_PAD_OFFSET, sizeof(mark));
	return format == BITMAP_FORMAT_DXT5 && mark == BITMAP_PORT_BC7_MARK;
}

/* the map's tags loaded (cache_files.c), before anything else reads them:
its scenario given the scenario's group, as it was before the checks
(ce_map_checks.c), which read the map's tags so. Its resource maps' tags are
copied in next, and a scenario of another group would be read as a tag of
that group there (a sound's or a bitmap's), which nothing checked it as */
void ce_repairs_scenario_loaded(
	void *tag_instances,
	long tag_count,
	unsigned long scenario_tag_index)
{
	long bsps;

	if (ce_repairs_scenario_group(tag_instances, tag_count, scenario_tag_index))
		error(_error_silent, "Custom Edition map: its scenario given the scenario's group");
	bsps = ce_repairs_bsp_addresses(tag_instances, tag_count);
	if (bsps)
		error(_error_silent, "%s map: %ld structure BSP tags' addresses cleared, to be set as they load",
			ce_map_family_name(), bsps);
}

/* the map's tags loaded (cache_files.c), its resource maps' tags copied in:
repaired in place, in its tag cache */
void ce_repairs_tags_loaded(
	void *tag_instances,
	long tag_count,
	unsigned long scenario_tag_index)
{
	struct ce_image image;

	image.data = xbox_pointer(CE_IMAGE_TAG_CACHE_BASE);
	image.base = CE_IMAGE_TAG_CACHE_BASE;
	image.size = CE_IMAGE_TAG_CACHE_SIZE;
	ce_loaded_instances = tag_instances;
	ce_loaded_tag_count = tag_count;
	/* (writing nothing over its tag header or tag index, as when it was
	checked: ce_map_checks.h) */
	ce_tags_guard_begin_loaded(tag_instances, tag_count);
	ce_repairs_apply(&image, tag_instances, tag_count, scenario_tag_index);
	{
		long moved = ce_overruns_repair(&image, tag_instances, tag_count, scenario_tag_index);

		if (moved)
			error(_error_silent, "%s map: %ld blocks and data that ran on into the next tag given room of their own",
				ce_map_family_name(), moved);
	}
	ce_tags_guard_end();
}

/* the bytes at address that the map's data there has before the next tag's
root (another tag's that lies in them): size bytes if none does */
static unsigned long ce_bytes_before_a_root(
	void *tag_instances,
	long tag_count,
	unsigned long address,
	unsigned long size)
{
	unsigned long before = size;
	long index;

	for (index = 0; index < tag_count; index++)
	{
		unsigned long root = ce_instance(tag_instances, index)->base_address;

		if (root > address && root - address < before)
			before = root - address;
	}
	return before;
}

/* a tag block or data at field (its address at address_offset in it, its
bytes size) whose bytes run on into the next tag's root, which Halo PC's
retail tools left so (a HaloMD map's scenario's script syntax and strings,
sized to their most, and the retail UI's var_kill_penalty strings' last
definition word): given room of their own in the tag cache, the map's
bytes before the next tag copied there and the rest zero, so that what the
game writes there as it runs (a console command's syntax and strings) is
not another tag's, and Halo PC's tag schema finds every tag's bytes its own
(tag_schema_pc.c). TRUE if it was moved */
static boolean ce_overrun_repair(
	struct ce_image const *image,
	void *tag_instances,
	long tag_count,
	byte *field,
	unsigned long address_offset,
	unsigned long size,
	unsigned long other)
{
	unsigned long address = ce_read_long(field + address_offset);
	unsigned long before;
	unsigned long room;
	byte *from, *to;

	if (!size || !address || !ce_image_pointer(image, address, size) ||
		!ce_tags_writable(field + address_offset, sizeof(unsigned long)))
	{
		return FALSE;
	}
	before = ce_bytes_before_a_root(tag_instances, tag_count, address, size);
	/* (or before the tag's other data, other, which may follow it there:
	the scenario's script strings after its syntax) */
	if (other > address && other - address < before)
		before = other - address;
	if (before >= size)
		return FALSE;
	room = ce_resources_allocate(size);
	to = room ? ce_image_pointer(image, room, size) : NULL;
	from = ce_image_pointer(image, address, size);
	if (!to || !from)
		return FALSE;
	memcpy(to, from, before);
	memset(to + before, 0, size - before);
	ce_write_long(field + address_offset, room);
	return TRUE;
}

/* the loaded map's blocks and data that run on into the next tag
(ce_overrun_repair): the scenario's scripts' syntax and strings, and each
unicode string list's strings; how many were moved */
static long ce_overruns_repair(
	struct ce_image const *image,
	void *tag_instances,
	long tag_count,
	unsigned long scenario_tag_index)
{
	struct ce_tag_instance *scenario = ce_instance_by_index(tag_instances, tag_count, scenario_tag_index);
	long moved = 0;
	long index;

	if (scenario && scenario->group_tag == 'scnr')
	{
		byte *root = ce_image_pointer(image, scenario->base_address, SCENARIO_STRING_CONSTANTS_OFFSET + 0x14);

		if (root)
		{
			unsigned long syntax = ce_read_long(root + SCENARIO_SYNTAX_DATA_OFFSET + 0x0c);
			unsigned long strings = ce_read_long(root + SCENARIO_STRING_CONSTANTS_OFFSET + 0x0c);

			moved += ce_overrun_repair(image, tag_instances, tag_count, root + SCENARIO_SYNTAX_DATA_OFFSET, 0x0c,
				ce_read_long(root + SCENARIO_SYNTAX_DATA_OFFSET), strings);
			moved += ce_overrun_repair(image, tag_instances, tag_count, root + SCENARIO_STRING_CONSTANTS_OFFSET, 0x0c,
				ce_read_long(root + SCENARIO_STRING_CONSTANTS_OFFSET), syntax);
		}
	}
	for (index = 0; index < tag_count; index++)
	{
		struct ce_tag_instance *instance = ce_instance(tag_instances, index);
		byte *root;
		long count;

		if (instance->group_tag != 'ustr')
			continue;
		root = ce_image_pointer(image, instance->base_address, 0x0c);
		count = root ? (long)ce_read_long(root) : 0;
		if (count > 0 && count <= CE_MAXIMUM_ELEMENTS)
		{
			moved += ce_overrun_repair(image, tag_instances, tag_count, root, 0x04,
				(unsigned long)count * UNICODE_STRING_SIZE, 0);
		}
	}
	return moved;
}

/* one of its structure BSPs loaded (cache_files.c): its clusters'
predicted resources repaired */
void ce_repairs_bsp_loaded(
	struct structure_bsp *structure)
{
	struct ce_image image;
	struct ce_repair_counts counts;
	long index;

	if (!ce_loaded_instances)
		return;
	image.data = xbox_pointer(CE_IMAGE_TAG_CACHE_BASE);
	image.base = CE_IMAGE_TAG_CACHE_BASE;
	image.size = CE_IMAGE_TAG_CACHE_SIZE;
	memset(&counts, 0, sizeof(counts));
	ce_tags_guard_begin_loaded(ce_loaded_instances, ce_loaded_tag_count);
	for (index = 0; index < structure->clusters.count; index++)
	{
		struct structure_cluster *cluster = TAG_BLOCK_GET_ELEMENT(&structure->clusters, index, struct structure_cluster);

		ce_predicted_resources_repair(&image, (byte *)&cluster->predicted_resources, ce_loaded_instances,
			ce_loaded_tag_count, &counts);
	}
	ce_tags_guard_end();
	ce_repairs_log(&counts);
}

#endif
