/*
H3_MENU_CHARACTERS.C

Halo 3's main menu: its lobbies' characters breathing. The menu's script
holds each in an idle of its graph (custom_animation_loop: the campaign
lobby's Chief and Arbiter, the custom games lobby's Spartan and Elite);
h3_level.c makes each a model in the idle's first frame - a prop, one rigid
model of this engine's, no nodes to animate - and hands over here the
idle's every frame (each model node's way from its rest place) and each made
part's vertices as they were before the pose, with their four nodes and
weights. While a character's lobby is open its idle is played at 30 frames
a second, looped, on the made model's own vertices: each vertex moved by
its nodes' ways of the frame (two frames blended), written through the
vertex buffer's lock (no renderer change: the buffer's memory is the model
tag's, the lock tells the renderer of the write). What a character holds -
its rifle, its plasma rifles - is moved to its hand's marker each frame.

Not done (stated): the vertices' normals stay the first frame's (the idle
moves little); a made model's bounding sphere stays the first frame's.

HALO_H3_MENU_IDLE=0: none, the first frame held (h3_level.c hands nothing).
HALO_H3_MENU_IDLE_SPEED=x: the idle's speed (1). HALO_H3_MENU_IDLE_LOG=1.
*/

#include "cseries.h"
#include "h3_level.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "models/model_definitions.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "bitmaps/bitmap_group.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* (the C library's own: h3_level.c's buffers - an armour map's bytes - are freed here) */
#undef malloc
#undef free
#undef calloc
#undef realloc

void platform_log(char const *format, ...);

/* the player's look (h3_level.h's h3_menu_appearance: the settings' appearance screens set it)
and the armours the player's characters' models offer (h3_level.c tells them as it makes the
models: each region's list, the default first) */
enum { MAXIMUM_PERMUTATIONS = 24 };
static struct h3_menu_appearance appearance_now;
static boolean appearance_known;
static unsigned long appearance_stamp = 1, appearance_colour_stamp = 1, appearance_emblem_stamp = 1;
static struct
{
	long count;
	struct { char name[32]; short stored; } entries[MAXIMUM_PERMUTATIONS];
} permutation_lists[2][4];

/* (the region's chosen permutation as the model stores it: the look's, else the default) */
static short appearance_stored(long species, int region)
{
	long choice;

	if (species < 0 || species > 1 || region < 0 || region > 3 || permutation_lists[species][region].count < 1)
		return NONE;
	choice = appearance_known ? appearance_now.permutations[species][region] : 0;
	if (choice < 0 || choice >= permutation_lists[species][region].count)
		choice = 0;
	return permutation_lists[species][region].entries[choice].stored;
}

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

void h3_menu_characters_reset(void) {}
long h3_menu_character_new(char const *name, long model, float scale, long node_count, long frame_count, float const *skins, float const *posed)
{
	(void)name; (void)model; (void)scale; (void)node_count; (void)frame_count; (void)skins; (void)posed;
	return NONE;
}
void h3_menu_character_part(long character, long vertex_count, float const *rest, unsigned char const *nodes, unsigned char const *weights,
	int region, int permutation)
{
	(void)character; (void)vertex_count; (void)rest; (void)nodes; (void)weights; (void)region; (void)permutation;
	(void)appearance_stored; (void)appearance_emblem_stamp; (void)appearance_colour_stamp;
}
void h3_menu_character_drop(long character) { (void)character; }
void h3_menu_character_held(char const *holder, int node, float const *own, float const *holder_position, float const *holder_axes,
	float holder_scale, float const *first_position)
{
	(void)holder; (void)node; (void)own; (void)holder_position; (void)holder_axes; (void)holder_scale; (void)first_position;
}
void h3_menu_characters_update(unsigned long milliseconds, short scene) { (void)milliseconds; (void)scene; }

#else

/* (d3d8_resources.c's: the buffer's memory for writing - on the tiers whose renderer cannot
see a write coming, the lock says it) */
struct D3DVertexBuffer;
void __stdcall D3DVertexBuffer_Lock(struct D3DVertexBuffer *buffer, unsigned int offset, unsigned int size, unsigned char **data, unsigned long flags);

enum
{
	MAXIMUM_CHARACTERS = 8,
	MAXIMUM_HELD = 8,
	/* (the made model's layout, this engine's: a geometry 0x30 with its parts' block at 0x24, a
	part 0x68 with its vertex buffer's count at 0x58, its vertices at 0x60 and its hardware
	buffer at 0x64; a compressed model vertex 32 bytes, its place three reals first) */
	GEOMETRY_SIZE = 0x30,
	GEOMETRY_PARTS = 0x24,
	PART_SIZE = 0x68,
	PART_VERTEX_BUFFER = 0x54,
	VERTEX_SIZE = 32,
};

struct character_part
{
	long vertex_count;
	int region, permutation;     /* (an armour's: its region 0..3 and its permutation as stored; else region -1) */
	float *rest;
	unsigned char *nodes, *weights;
};

static struct
{
	long count;
	struct character
	{
		char name[32];
		long model;
		float scale;
		long node_count, frame_count;
		float (*skins)[7], (*posed)[7];
		long part_count;
		struct character_part *parts;
		long tag;                /* (found: its model's tag; NONE - 1 not looked for yet, NONE not there or not as made) */
		long species;            /* (the player's: 0 the Spartan, 1 the Elite; NONE another's) */
		unsigned long stamp;     /* (the look it was last shown in) */
		float frame;             /* (the frame last shown) */
		float (*now)[7];         /* (the frame being shown: each node's way, and its place) */
		float (*now_posed)[7];
		boolean shown;
	} characters[MAXIMUM_CHARACTERS];
	long held_count;
	struct held
	{
		char holder[32];
		int node;
		float own[7], position[3], axes[9], scale, first[3];
		long object;             /* (NONE - 1: not looked for yet) */
	} held[MAXIMUM_HELD];
} globals;

static void turn(float const *q, float const *v, float *out)
{
	float t[3], x, y, z;

	t[0] = 2.0f * (q[1] * v[2] - q[2] * v[1]);
	t[1] = 2.0f * (q[2] * v[0] - q[0] * v[2]);
	t[2] = 2.0f * (q[0] * v[1] - q[1] * v[0]);
	x = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1];
	y = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2];
	z = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0];
	out[0] = x, out[1] = y, out[2] = z;
}

static void product(float const *a, float const *b, float *out)
{
	float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];

	out[0] = x, out[1] = y, out[2] = z, out[3] = w;
}

/* a place (a move, then a turn i j k w) between two, the turn the shorter way round */
static void blend_places(float const *a, float const *b, float t, float *out)
{
	float dot = a[3] * b[3] + a[4] * b[4] + a[5] * b[5] + a[6] * b[6], sign = dot < 0.0f ? -1.0f : 1.0f, length = 0.0f;
	int k;

	for (k = 0; k < 3; k++)
		out[k] = a[k] + (b[k] - a[k]) * t;
	for (k = 3; k < 7; k++)
	{
		out[k] = a[k] + (sign * b[k] - a[k]) * t;
		length += out[k] * out[k];
	}
	length = length > 0.0f ? 1.0f / sqrtf(length) : 1.0f;
	for (k = 3; k < 7; k++)
		out[k] *= length;
}

void h3_menu_characters_reset(void)
{
	long c, p;

	for (c = 0; c < globals.count; c++)
	{
		struct character *character = &globals.characters[c];

		for (p = 0; p < character->part_count; p++)
		{
			free(character->parts[p].rest);
			free(character->parts[p].nodes);
			free(character->parts[p].weights);
		}
		free(character->parts);
		free(character->skins);
		free(character->posed);
		free(character->now);
		free(character->now_posed);
	}
	memset(&globals, 0, sizeof(globals));
}

long h3_menu_character_new(char const *name, long model, float scale, long node_count, long frame_count, float const *skins, float const *posed)
{
	struct character *character;
	size_t size = (size_t)node_count * (size_t)frame_count * sizeof(float[7]);

	if (globals.count >= MAXIMUM_CHARACTERS || node_count < 1 || frame_count < 2)
		return NONE;
	character = &globals.characters[globals.count];
	memset(character, 0, sizeof(*character));
	snprintf(character->name, sizeof(character->name), "%s", name);
	character->model = model;
	character->scale = scale;
	character->node_count = node_count;
	character->frame_count = frame_count;
	character->skins = malloc(size);
	character->posed = malloc(size);
	character->now = calloc((size_t)node_count, sizeof(float[7]));
	character->now_posed = calloc((size_t)node_count, sizeof(float[7]));
	character->tag = NONE - 1;
	character->species = !strcmp(name, "spartan_cheap") ? 0 : !strcmp(name, "elite_cheap") ? 1 : NONE;
	if (!character->skins || !character->posed || !character->now || !character->now_posed)
	{
		free(character->skins);
		free(character->posed);
		free(character->now);
		free(character->now_posed);
		return NONE;
	}
	memcpy(character->skins, skins, size);
	memcpy(character->posed, posed, size);
	return globals.count++;
}

/* (its model was not made after all: the last one handed over, let go) */
void h3_menu_character_drop(long character)
{
	if (character != NONE && character == globals.count - 1)
	{
		struct character *c = &globals.characters[character];
		long p;

		for (p = 0; p < c->part_count; p++)
		{
			free(c->parts[p].rest);
			free(c->parts[p].nodes);
			free(c->parts[p].weights);
		}
		free(c->parts);
		free(c->skins);
		free(c->posed);
		free(c->now);
		free(c->now_posed);
		memset(c, 0, sizeof(*c));
		globals.count--;
	}
}

void h3_menu_character_part(long index, long vertex_count, float const *rest, unsigned char const *nodes, unsigned char const *weights,
	int region, int permutation)
{
	struct character *character;
	struct character_part *grown, *part;

	if (index < 0 || index >= globals.count)
		return;
	character = &globals.characters[index];
	grown = realloc(character->parts, (size_t)(character->part_count + 1) * sizeof(*grown));
	if (!grown)
		return;
	character->parts = grown;
	part = &grown[character->part_count++];
	memset(part, 0, sizeof(*part));
	part->vertex_count = vertex_count;
	part->region = region;
	part->permutation = permutation;
	if (rest && nodes && weights && vertex_count > 0)
	{
		part->rest = malloc((size_t)vertex_count * 12);
		part->nodes = malloc((size_t)vertex_count * 4);
		part->weights = malloc((size_t)vertex_count * 4);
		if (part->rest && part->nodes && part->weights)
		{
			memcpy(part->rest, rest, (size_t)vertex_count * 12);
			memcpy(part->nodes, nodes, (size_t)vertex_count * 4);
			memcpy(part->weights, weights, (size_t)vertex_count * 4);
		}
		else
		{
			free(part->rest);
			free(part->nodes);
			free(part->weights);
			part->rest = NULL;
			part->nodes = part->weights = NULL;
		}
	}
}

void h3_menu_character_held(char const *holder, int node, float const *own, float const *holder_position, float const *holder_axes,
	float holder_scale, float const *first_position)
{
	struct held *held;

	if (globals.held_count >= MAXIMUM_HELD)
		return;
	held = &globals.held[globals.held_count++];
	snprintf(held->holder, sizeof(held->holder), "%s", holder);
	held->node = node;
	memcpy(held->own, own, sizeof(held->own));
	memcpy(held->position, holder_position, sizeof(held->position));
	memcpy(held->axes, holder_axes, sizeof(held->axes));
	held->scale = holder_scale;
	memcpy(held->first, first_position, sizeof(held->first));
	held->object = NONE - 1;
}

/* a character's lobby (the main menu's row: 0 campaign, 2 custom games), NONE: none's */
static short character_scene(char const *name)
{
	if (!strcmp(name, "mp_masterchief") || !strcmp(name, "dervish"))
		return 0;
	if (!strcmp(name, "spartan_cheap") || !strcmp(name, "elite_cheap"))
		return 2;
	return NONE;
}

/* the made model's part'th part (its geometries' parts in their order), NULL if it has none */
static byte *model_part(struct model *model, long wanted)
{
	long g, seen = 0;

	for (g = 0; g < model->geometries.count; g++)
	{
		byte *geometry = (byte *)model->geometries.address + GEOMETRY_SIZE * g;
		struct tag_block const *parts = (struct tag_block const *)(geometry + GEOMETRY_PARTS);

		if (wanted < seen + parts->count)
			return (byte *)parts->address + PART_SIZE * (wanted - seen);
		seen += parts->count;
	}
	return NULL;
}

static void character_show(struct character *character, float frame_real)
{
	struct model *model;
	long f0 = (long)frame_real % character->frame_count, f1 = (f0 + 1) % character->frame_count, n, p;
	float t = frame_real - floorf(frame_real);

	if (character->tag == NONE - 1)
	{
		char name[64];
		boolean matches = TRUE;

		snprintf(name, sizeof(name), "h3\\instances\\model %ld", character->model);
		character->tag = tag_loaded('mode', name);
		/* (the model as it was made: each part's vertices as many as were handed over) */
		if (character->tag != NONE)
		{
			model = (struct model *)tag_get('mode', character->tag);
			for (p = 0; p < character->part_count && matches; p++)
			{
				byte *part = model_part(model, p);
				struct vertex_buffer const *buffer = part ? (struct vertex_buffer const *)(part + PART_VERTEX_BUFFER) : NULL;

				matches = buffer && buffer->count == character->parts[p].vertex_count && buffer->base_address;
			}
			if (!matches || model_part(model, character->part_count))
			{
				platform_log("h3 menu: %s's idle: %s is not the model made of it (%ld parts): not played", character->name, name, character->part_count);
				character->tag = NONE;
			}
			else
				platform_log("h3 menu: %s's idle: %ld frames on %s (%ld parts)", character->name, character->frame_count, name, character->part_count);
		}
		else
			platform_log("h3 menu: %s's idle: no %s: not played", character->name, name);
	}
	character->shown = FALSE;
	if (character->tag == NONE)
		return;
	model = (struct model *)tag_get('mode', character->tag);
	for (n = 0; n < character->node_count; n++)
	{
		blend_places(character->skins[f0 * character->node_count + n], character->skins[f1 * character->node_count + n], t, character->now[n]);
		blend_places(character->posed[f0 * character->node_count + n], character->posed[f1 * character->node_count + n], t, character->now_posed[n]);
	}
	for (p = 0; p < character->part_count; p++)
	{
		struct character_part const *made = &character->parts[p];
		byte *part = model_part(model, p);
		struct vertex_buffer const *buffer = part ? (struct vertex_buffer const *)(part + PART_VERTEX_BUFFER) : NULL;
		unsigned char *out = NULL;
		long v;

		if (!made->rest || !buffer || buffer->count != made->vertex_count)
			continue;
		if (buffer->hardware_format)
			D3DVertexBuffer_Lock((struct D3DVertexBuffer *)buffer->hardware_format, 0, (unsigned int)(made->vertex_count * VERTEX_SIZE), &out, 0);
		if (!out)
			out = (unsigned char *)buffer->base_address;
		/* (an armour that is not the one worn: its vertices gathered at the model's origin - no
		triangle of it is left to draw) */
		if (made->region >= 0 && character->species != NONE && (short)made->permutation != appearance_stored(character->species, made->region))
		{
			static float const nowhere[3] = { 0.0f, 0.0f, 0.0f };

			for (v = 0; out && v < made->vertex_count; v++)
				memcpy(out + VERTEX_SIZE * v, nowhere, sizeof(nowhere));
			continue;
		}
		for (v = 0; out && v < made->vertex_count; v++)
		{
			float moved[3] = { 0.0f, 0.0f, 0.0f }, total = 0.0f, place[3];
			int k, c;

			for (k = 0; k < 4; k++)
			{
				long node = made->nodes[4 * v + k];
				float weight = (float)made->weights[4 * v + k], turned[3];

				if (weight <= 0.0f || node >= character->node_count)
					continue;
				turn(character->now[node] + 3, made->rest + 3 * v, turned);
				for (c = 0; c < 3; c++)
					moved[c] += weight * (turned[c] + character->now[node][c]);
				total += weight;
			}
			if (total <= 0.0f)
				continue;
			for (c = 0; c < 3; c++)
				place[c] = moved[c] / total * character->scale;
			memcpy(out + VERTEX_SIZE * v, place, sizeof(place));
		}
	}
	character->shown = TRUE;
	character->stamp = appearance_stamp;
	character->frame = frame_real;
}

static void held_show(struct held *held)
{
	struct character const *character = NULL;
	struct object_datum *object;
	float place[3], turned[3], rotation[4], axis[3];
	static float const forward_axis[3] = { 1.0f, 0.0f, 0.0f }, up_axis[3] = { 0.0f, 0.0f, 1.0f };
	real_point3d position;
	real_vector3d forward, up;
	long c;
	int k;

	for (c = 0; c < globals.count && !character; c++)
		if (!strcmp(globals.characters[c].name, held->holder) && globals.characters[c].shown)
			character = &globals.characters[c];
	if (!character || held->node < 0 || held->node >= character->node_count)
		return;
	if (held->object == NONE - 1)
	{
		struct object_iterator iterator;
		float nearest = 0.05f * 0.05f;

		/* (the object the level placed at the marker in the idle's first frame) */
		held->object = NONE;
		object_iterator_new(&iterator, _object_mask_all, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			float dx = object->object.position.x - held->first[0], dy = object->object.position.y - held->first[1],
				dz = object->object.position.z - held->first[2], d = dx * dx + dy * dy + dz * dz;

			if (d < nearest)
			{
				nearest = d;
				held->object = iterator.index;
			}
		}
		if (held->object == NONE)
			platform_log("h3 menu: %s's idle: what it holds at %.2f %.2f %.2f was not found: left where it is", held->holder, held->first[0],
				held->first[1], held->first[2]);
	}
	if (held->object == NONE)
		return;
	turn(character->now_posed[held->node] + 3, held->own, turned);
	for (k = 0; k < 3; k++)
		place[k] = character->now_posed[held->node][k] + turned[k];
	product(character->now_posed[held->node] + 3, held->own + 3, rotation);
	/* (the holder's axes - forward, left, up -, as h3_level.c placed it) */
	position.x = held->position[0] + held->scale * (place[0] * held->axes[0] + place[1] * held->axes[3] + place[2] * held->axes[6]);
	position.y = held->position[1] + held->scale * (place[0] * held->axes[1] + place[1] * held->axes[4] + place[2] * held->axes[7]);
	position.z = held->position[2] + held->scale * (place[0] * held->axes[2] + place[1] * held->axes[5] + place[2] * held->axes[8]);
	turn(rotation, forward_axis, axis);
	forward.i = axis[0] * held->axes[0] + axis[1] * held->axes[3] + axis[2] * held->axes[6];
	forward.j = axis[0] * held->axes[1] + axis[1] * held->axes[4] + axis[2] * held->axes[7];
	forward.k = axis[0] * held->axes[2] + axis[1] * held->axes[5] + axis[2] * held->axes[8];
	turn(rotation, up_axis, axis);
	up.i = axis[0] * held->axes[0] + axis[1] * held->axes[3] + axis[2] * held->axes[6];
	up.j = axis[0] * held->axes[1] + axis[1] * held->axes[4] + axis[2] * held->axes[7];
	up.k = axis[0] * held->axes[2] + axis[1] * held->axes[5] + axis[2] * held->axes[8];
	object_set_position(held->object, &position, &forward, &up);
}

/* the player's armour maps in the look's colours: h3_level.c keeps each map's texels before the
dye and makes it again (h3_level_menu_armor_bytes); here, when the colours have changed, each is
made - one an update, the frame is not held up - and written over the level's map in the texture
cache's memory, as the scene's flashing explosions are (h3_menu_scene.c): the renderer makes
its texture again when that memory is written; written again when the cache has loaded the map
anew (the level's own, in the make's colours), looked for every ARMOR_AGAIN_MS. Nothing is done
till a look is set: the make's colours (HALO_H3_PLAYER_COLOR...) stay. */
enum { MAXIMUM_ARMORS = 40, ARMOR_AGAIN_MS = 1500 };
static struct
{
	long tag;                    /* (0: not looked for; NONE - 1: not there) */
	unsigned char *bytes;
	unsigned long size, width, height, stamp, written_at;
	unsigned short format;
	void *texture;
} armors[MAXIMUM_ARMORS];

/* (the armour's emblem, the level's "h3\\bitmaps\\emblem", likewise: made again when the look's
emblem has changed) */
static void emblem_update(unsigned long now)
{
	static long tag;
	static unsigned char *bytes;
	static unsigned long size, width, height, stamp, written_at;
	static unsigned short format;
	static void *texture;
	struct bitmap_group *group;
	struct bitmap_data *bitmap;
	void *pixels;

	if (!tag)
	{
		tag = tag_loaded(BITMAP_GROUP_TAG, "h3\\bitmaps\\emblem");
		if (tag == NONE)
			tag = NONE - 1;
	}
	if (tag == NONE - 1)
		return;
	if (stamp != appearance_emblem_stamp)
	{
		free(bytes);
		bytes = NULL;
		if (!h3_level_menu_emblem_bytes(&appearance_now, &bytes, &size, &width, &height, &format))
			bytes = NULL;
		stamp = appearance_emblem_stamp;
		texture = NULL;
	}
	if (!bytes)
		return;
	group = bitmap_group_get(tag);
	if (!group || group->bitmaps.count < 1)
		return;
	bitmap = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
	pixels = bitmap->cache_block_index != NONE && bitmap->base_address ? xbox_pointer(bitmap->base_address) : NULL;
	if (!pixels)
	{
		texture = NULL;
		return;
	}
	if (texture == pixels && (long)(now - written_at) < ARMOR_AGAIN_MS)
		return;
	if ((unsigned long)bitmap->width != width || (unsigned long)bitmap->height != height || (unsigned short)bitmap->format != format ||
		size > (unsigned long)bitmap->pixels_size)
	{
		platform_log("h3 menu: the emblem: the level's map is %dx%d format %d (%ld bytes), the look's %lux%lu format %d (%lu): not made",
			(int)bitmap->width, (int)bitmap->height, (int)bitmap->format, (long)bitmap->pixels_size, width, height, (int)format, size);
		free(bytes);
		bytes = NULL;
		return;
	}
	if (texture != pixels || memcmp(pixels, bytes, size))
		memcpy(pixels, bytes, size);
	texture = pixels;
	written_at = now;
}

static void armors_update(unsigned long now)
{
	long count = h3_level_menu_armor_count(), i;
	boolean made_one = FALSE;

	if (!appearance_known)
		return;
	emblem_update(now);
	for (i = 0; i < count && i < MAXIMUM_ARMORS; i++)
	{
		struct bitmap_group *group;
		struct bitmap_data *bitmap;
		void *pixels;

		if (!armors[i].tag)
		{
			armors[i].tag = tag_loaded(BITMAP_GROUP_TAG, h3_level_menu_armor_path(i));
			if (armors[i].tag == NONE)
				armors[i].tag = NONE - 1;
		}
		if (armors[i].tag == NONE - 1)
			continue;
		if (armors[i].stamp != appearance_colour_stamp && !made_one)
		{
			free(armors[i].bytes);
			armors[i].bytes = NULL;
			if (!h3_level_menu_armor_bytes(i, appearance_now.primary, appearance_now.secondary, &armors[i].bytes, &armors[i].size, &armors[i].width,
				&armors[i].height, &armors[i].format))
				armors[i].bytes = NULL;
			armors[i].stamp = appearance_colour_stamp;
			armors[i].texture = NULL;
			made_one = TRUE;
		}
		if (!armors[i].bytes || armors[i].stamp != appearance_colour_stamp)
			continue;
		group = bitmap_group_get(armors[i].tag);
		if (!group || group->bitmaps.count < 1)
			continue;
		bitmap = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
		pixels = bitmap->cache_block_index != NONE && bitmap->base_address ? xbox_pointer(bitmap->base_address) : NULL;
		if (!pixels)
		{
			armors[i].texture = NULL;
			continue;
		}
		if (armors[i].texture == pixels && (long)(now - armors[i].written_at) < ARMOR_AGAIN_MS)
			continue;
		if ((unsigned long)bitmap->width != armors[i].width || (unsigned long)bitmap->height != armors[i].height ||
			(unsigned short)bitmap->format != armors[i].format || armors[i].size > (unsigned long)bitmap->pixels_size)
		{
			platform_log("h3 menu: %s: the level's map is %dx%d format %d (%ld bytes), the look's %lux%lu format %d (%lu): not dyed",
				h3_level_menu_armor_path(i), (int)bitmap->width, (int)bitmap->height, (int)bitmap->format, (long)bitmap->pixels_size, armors[i].width,
				armors[i].height, (int)armors[i].format, armors[i].size);
			free(armors[i].bytes);
			armors[i].bytes = NULL;
			continue;
		}
		/* (written again only where it differs: the cache's own copy back, or a first time) */
		if (armors[i].texture != pixels || memcmp(pixels, armors[i].bytes, armors[i].size > 4096 ? 4096 : armors[i].size))
			memcpy(pixels, armors[i].bytes, armors[i].size);
		armors[i].texture = pixels;
		armors[i].written_at = now;
	}
}

/* (tests: HALO_H3_MENU_APPEARANCE_TEST="ms,species,RRGGBB,RRGGBB,helmet,left,right,chest[,emblem,background]" -
that look set once, ms after the first update) */
static void appearance_test(unsigned long now)
{
	static unsigned long first;
	static int done;
	char const *text = getenv("HALO_H3_MENU_APPEARANCE_TEST");
	struct h3_menu_appearance look;
	unsigned long ms = 0;
	long v[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

	if (!text || done)
		return;
	if (!first)
		first = now ? now : 1;
	memset(&look, 0, sizeof(look));
	if (sscanf(text, "%lu,%ld,%lx,%lx,%ld,%ld,%ld,%ld,%ld,%ld", &ms, &v[0], &look.primary, &look.secondary, &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) < 4 ||
		now - first < ms)
		return;
	done = 1;
	look.species = v[0];
	look.detail = look.secondary;
	look.permutations[0][0] = look.permutations[1][0] = v[1];
	look.permutations[0][1] = look.permutations[1][1] = v[2];
	look.permutations[0][2] = look.permutations[1][2] = v[3];
	look.permutations[0][3] = look.permutations[1][3] = v[4];
	look.emblem_foreground = v[5];
	look.emblem_background = v[6];
	look.emblem_primary = 0xFFFFFF;
	look.emblem_secondary = look.primary;
	look.emblem_background_colour = look.secondary;
	h3_menu_appearance_set(&look);
	platform_log("h3 menu: test look set: colours %06lx %06lx, armour %ld %ld %ld %ld", look.primary, look.secondary, v[1], v[2], v[3], v[4]);
}

void h3_menu_characters_update(unsigned long milliseconds, short scene)
{
	static float speed = -1.0f;
	static unsigned long logged;
	long c;

	if (!globals.count)
		return;
	appearance_test(milliseconds);
	if (speed < 0.0f)
		speed = getenv("HALO_H3_MENU_IDLE_SPEED") ? (float)atof(getenv("HALO_H3_MENU_IDLE_SPEED")) : 1.0f;
	for (c = 0; c < globals.count; c++)
	{
		struct character *character = &globals.characters[c];

		character->shown = FALSE;
		if (scene == NONE || character_scene(character->name) != scene)
		{
			/* (the player's, its look changed while its lobby is not open - the settings' armour
			screen -: shown once in it, at the frame it held) */
			if (character->species != NONE && character->stamp != appearance_stamp)
			{
				character_show(character, character->frame);
				/* (not "shown" for what it holds: its lobby is not open, its weapons may not be there yet) */
				character->shown = FALSE;
			}
			continue;
		}
		/* (Halo 3's 30 frames a second) */
		character_show(character, (float)fmod((double)milliseconds * 0.03 * (double)speed, (double)character->frame_count));
		if (getenv("HALO_H3_MENU_IDLE_LOG") && character->shown && milliseconds - logged > 1000)
		{
			logged = milliseconds;
			platform_log("h3 menu: %s's idle at frame %.1f of %ld", character->name, fmod((double)milliseconds * 0.03 * (double)speed,
				(double)character->frame_count), character->frame_count);
		}
	}
	for (c = 0; c < globals.held_count; c++)
		held_show(&globals.held[c]);
	armors_update(milliseconds);
}

#endif

/* the player's look set (h3_level.h): the player's characters wear it from their next update -
the armours' parts shown and hidden (character_show), the armour maps dyed (armors_update) */
void h3_menu_appearance_set(struct h3_menu_appearance const *appearance)
{
	if (!appearance_known || appearance->primary != appearance_now.primary || appearance->secondary != appearance_now.secondary)
		appearance_colour_stamp++;
	if (!appearance_known || appearance->emblem_foreground != appearance_now.emblem_foreground ||
		appearance->emblem_background != appearance_now.emblem_background || appearance->emblem_toggle != appearance_now.emblem_toggle ||
		appearance->emblem_primary != appearance_now.emblem_primary || appearance->emblem_secondary != appearance_now.emblem_secondary ||
		appearance->emblem_background_colour != appearance_now.emblem_background_colour)
		appearance_emblem_stamp++;
	appearance_now = *appearance;
	appearance_known = TRUE;
	appearance_stamp++;
}

long h3_menu_appearance_permutation_count(long species, long region)
{
	if (species < 0 || species > 1 || region < 0 || region > 3 || permutation_lists[species][region].count < 1)
		return 1;
	return permutation_lists[species][region].count;
}

char const *h3_menu_appearance_permutation_name(long species, long region, long index)
{
	if (species < 0 || species > 1 || region < 0 || region > 3 || index < 0 || index >= permutation_lists[species][region].count)
		return "base";
	return permutation_lists[species][region].entries[index].name;
}

void h3_menu_character_permutation(long species, int region, short stored, char const *name)
{
	long n;

	if (species < 0 || species > 1 || region < 0 || region > 3)
		return;
	n = permutation_lists[species][region].count;
	if (n >= MAXIMUM_PERMUTATIONS)
		return;
	snprintf(permutation_lists[species][region].entries[n].name, sizeof(permutation_lists[species][region].entries[n].name), "%s", name);
	permutation_lists[species][region].entries[n].stored = stored;
	permutation_lists[species][region].count = n + 1;
	if (getenv("HALO_H3_MENU_LOG"))
		platform_log("h3 menu: armour: species %ld region %d choice %ld: %s", species, region, n, name);
}

/* the lobbies' lights (h3_level.h) */
static struct { short set; float position[3], travel[3]; } lobby_lights[16];
static long lobby_light_count;

void h3_menu_character_lights_reset(void)
{
	lobby_light_count = 0;
	/* (a level is being made: the armours' lists are told again) */
	memset(permutation_lists, 0, sizeof(permutation_lists));
}

void h3_menu_character_light_add(short set, float const position[3], float const travel[3])
{
	if (lobby_light_count < (long)(sizeof(lobby_lights) / sizeof(lobby_lights[0])))
	{
		lobby_lights[lobby_light_count].set = set;
		memcpy(lobby_lights[lobby_light_count].position, position, 12);
		memcpy(lobby_lights[lobby_light_count].travel, travel, 12);
		lobby_light_count++;
	}
}

/* (within HALO_H3_MENU_LIGHT_REACH of the light's place, 2.5 world units: the lobbies are 4 and
more apart, their characters within 1.6 of their lights) */
short h3_menu_character_light_at(float x, float y, float z, float travel[3])
{
	static float reach = -1.0f;
	float best = 0.0f;
	short set = 0;
	long i;

	if (reach < 0.0f)
		reach = getenv("HALO_H3_MENU_LIGHT_REACH") ? (float)atof(getenv("HALO_H3_MENU_LIGHT_REACH")) : 2.5f;
	for (i = 0; i < lobby_light_count; i++)
	{
		float dx = x - lobby_lights[i].position[0], dy = y - lobby_lights[i].position[1], dz = z - lobby_lights[i].position[2];
		float d = dx * dx + dy * dy + dz * dz;

		if (lobby_lights[i].set < 1 || lobby_lights[i].set > 3 || d > reach * reach || (set && d >= best))
			continue;
		best = d;
		set = lobby_lights[i].set;
		memcpy(travel, lobby_lights[i].travel, 12);
	}
	return set;
}
