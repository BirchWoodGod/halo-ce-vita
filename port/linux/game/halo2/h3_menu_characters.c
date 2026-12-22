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
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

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
void h3_menu_character_card_pose(long character, long frame_count, float const *skins, float const *posed)
{
	(void)character; (void)frame_count; (void)skins; (void)posed;
}
void h3_menu_character_held(char const *holder, int node, float const *own, float const *holder_position, float const *holder_axes,
	float holder_scale, float const *first_position)
{
	(void)holder; (void)node; (void)own; (void)holder_position; (void)holder_axes; (void)holder_scale; (void)first_position;
}
void h3_menu_characters_update(unsigned long milliseconds, short scene) { (void)milliseconds; (void)scene; }
void h3_menu_characters_draw(void) {}
unsigned char h3_menu_character_program(char const *source) { (void)source; return FALSE; }
void h3_menu_appearance_card_draw(float x0, float y0, float x1, float y1, long species) { (void)x0; (void)y0; (void)x1; (void)y1; (void)species; }
void h3_menu_appearance_card_matte(struct bitmap_data *bitmap, float across, float down, float aspect) { (void)bitmap; (void)across; (void)down; (void)aspect; }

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

enum { BODY_SPHERES = 5 };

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
		/* (round 9: its body as BODY_SPHERES spheres, one a slab of its height - the shown vertices'
		middle and their mean distance from it, in the model's space; the pass's shadows) */
		float spheres[BODY_SPHERES][4], height[2];
		boolean spheres_known, height_known;
		/* (round 9: its idle on the appearance panes' card - the script's appearance scene's -, and
		whether that one is the one shown) */
		long card_frame_count;
		float (*card_skins)[7], (*card_posed)[7];
		boolean in_card;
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

static void pixel_objects_forget(void);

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
	/* (a level is being made: the objects kept from the object pass are another level's) */
	pixel_objects_forget();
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

void h3_menu_character_card_pose(long index, long frame_count, float const *skins, float const *posed)
{
	struct character *character;
	size_t size;

	if (index < 0 || index >= globals.count || frame_count < 2)
		return;
	character = &globals.characters[index];
	size = (size_t)character->node_count * (size_t)frame_count * sizeof(float[7]);
	character->card_skins = malloc(size);
	character->card_posed = malloc(size);
	if (!character->card_skins || !character->card_posed)
	{
		free(character->card_skins);
		free(character->card_posed);
		character->card_skins = character->card_posed = NULL;
		return;
	}
	memcpy(character->card_skins, skins, size);
	memcpy(character->card_posed, posed, size);
	character->card_frame_count = frame_count;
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
		byte *geometry = (byte *)xbox_pointer(model->geometries.address) + GEOMETRY_SIZE * g;
		struct tag_block const *parts = (struct tag_block const *)(geometry + GEOMETRY_PARTS);

		if (wanted < seen + parts->count)
			return (byte *)H2_XP(parts->address) + PART_SIZE * (wanted - seen);
		seen += parts->count;
	}
	return NULL;
}

static void character_show_pose(struct character *character, float frame_real, boolean card);

static void character_show(struct character *character, float frame_real)
{
	character_show_pose(character, frame_real, FALSE);
}

/* (the time's frame of a character's idle - the card's or the lobby's -, Halo 3's 30 frames a second) */
static float character_frame(struct character const *character, unsigned long milliseconds, boolean card)
{
	static float speed = -1.0f;
	long frames = card && character->card_skins ? character->card_frame_count : character->frame_count;

	if (speed < 0.0f)
		speed = getenv("HALO_H3_MENU_IDLE_SPEED") ? (float)atof(getenv("HALO_H3_MENU_IDLE_SPEED")) : 1.0f;
	return (float)fmod((double)milliseconds * 0.03 * (double)speed, (double)frames);
}

static void character_show_pose(struct character *character, float frame_real, boolean card)
{
	struct model *model;
	boolean second = card && character->card_skins != NULL;
	long frame_count = second ? character->card_frame_count : character->frame_count;
	float (*skins)[7] = second ? character->card_skins : character->skins, (*posed)[7] = second ? character->card_posed : character->posed;
	long f0 = (long)frame_real % frame_count, f1 = (f0 + 1) % frame_count, n, p;
	float t = frame_real - floorf(frame_real);
	double sums[BODY_SPHERES][5];
	float low = 1e30f, high = -1e30f;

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
	memset(sums, 0, sizeof(sums));
	for (n = 0; n < character->node_count; n++)
	{
		blend_places(skins[f0 * character->node_count + n], skins[f1 * character->node_count + n], t, character->now[n]);
		blend_places(posed[f0 * character->node_count + n], posed[f1 * character->node_count + n], t, character->now_posed[n]);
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
			D3DVertexBuffer_Lock((struct D3DVertexBuffer *)H2_XP(buffer->hardware_format), 0, (unsigned int)(made->vertex_count * VERTEX_SIZE), &out, 0);
		if (!out)
			out = (unsigned char *)H2_XP(buffer->base_address);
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
			if (place[2] < low)
				low = place[2];
			if (place[2] > high)
				high = place[2];
			if (character->height_known)
			{
				int slab = (int)((place[2] - character->height[0]) / (character->height[1] - character->height[0]) * (float)BODY_SPHERES);

				slab = slab < 0 ? 0 : slab >= BODY_SPHERES ? BODY_SPHERES - 1 : slab;
				for (c = 0; c < 3; c++)
				{
					sums[slab][c] += place[c];
					sums[slab][3] += place[c] * place[c];
				}
				sums[slab][4] += 1.0;
			}
		}
	}
	/* (its body's spheres of this frame; the slabs are the frame before's height's) */
	if (character->height_known)
	{
		for (n = 0; n < BODY_SPHERES; n++)
		{
			double count = sums[n][4], spread;

			character->spheres[n][3] = 0.0f;
			if (count < 8.0)
				continue;
			spread = sums[n][3] / count;
			for (p = 0; p < 3; p++)
			{
				character->spheres[n][p] = (float)(sums[n][p] / count);
				spread -= (sums[n][p] / count) * (sums[n][p] / count);
			}
			character->spheres[n][3] = spread > 0.0 ? (float)sqrt(spread) : 0.0f;
		}
		character->spheres_known = TRUE;
	}
	if (high > low + 0.01f)
	{
		character->height[0] = low, character->height[1] = high;
		character->height_known = TRUE;
	}
	character->shown = TRUE;
	character->stamp = appearance_stamp;
	character->frame = frame_real;
	character->in_card = second;
}

static void pixel_objects_update(void);
static boolean held_pixel_lit(struct object_datum const *object);
/* (the appearance panes' card: the species it showed last and when - its character's idle is played while it is shown) */
static long card_species = NONE;
static unsigned long card_shown_at, update_now;

/* (the object the level placed at the holder's marker in the idle's first frame) */
static void held_find(struct held *held, boolean say)
{
	struct object_iterator iterator;
	struct object_datum *object;
	float nearest = 0.05f * 0.05f;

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
	if (held->object == NONE && say)
		platform_log("h3 menu: %s's idle: what it holds at %.2f %.2f %.2f was not found: left where it is", held->holder, held->first[0],
			held->first[1], held->first[2]);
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
		held_find(held, TRUE);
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

	update_now = milliseconds;
	if (!globals.count)
		return;
	appearance_test(milliseconds);
	if (speed < 0.0f)
		speed = getenv("HALO_H3_MENU_IDLE_SPEED") ? (float)atof(getenv("HALO_H3_MENU_IDLE_SPEED")) : 1.0f;
	for (c = 0; c < globals.count; c++)
	{
		struct character *character = &globals.characters[c];

		character->shown = FALSE;
		/* (the card's character: its idle played, what it holds at its hands) */
		if (character->species != NONE && character->species == card_species && milliseconds - card_shown_at < 500)
		{
			character_show_pose(character, character_frame(character, milliseconds, TRUE), TRUE);
			continue;
		}
		if (scene == NONE || character_scene(character->name) != scene)
		{
			/* (the player's, its look changed while its lobby is not open - the settings' armour
			screen -: shown once in it, at the frame it held) */
			if (character->species != NONE && (character->stamp != appearance_stamp || character->in_card))
			{
				character_show(character, character->in_card ? 0.0f : character->frame);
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
	pixel_objects_update();
}


/* ---------- the characters lit per pixel

Round 8. This engine's model shader lights a vertex and has no bump map; Halo 3's armour is a
bump-mapped cook-torrance metal in the player's colours. So the lobbies' characters are drawn
here instead of by the object pass: their objects are kept from it (the invisible bit, set after
the front end's own each update) and drawn with render_model under a fragment program of this
file's (d3d8_gl.c's halo_custom_fragment_program: the draws keep the engine's translated model
vertex program and take the caller's fragment program) - into the frame's light before Halo 3's
frame pass (h3_frame.c calls h3_menu_characters_draw), and into the appearance panes' card over
the interface (h3_menu_appearance_card_draw).

What the vertex program hands over (rasterizer_xbox_models.c's reflection permutation, read from
its translated text): xT0 the base map's coordinates, xT1 the detail map's (h3_level.c puts the
bump map there, at its scale), xT2 the multipurpose map's (the change colour map), xT3 the eye
vector reflected about the vertex normal - the normal is the half vector of it and the eye
vector, which is made per pixel from the camera -, xD1 the reflection's tint and brightness
(h3_level.c writes the material's values there, the same face on and edge on: specular
coefficient, roughness, flags, environment share).

The material: Halo 3's albedo two/four_change_color (base x detail made one map by h3_level.c,
times lerp(1, colour, mask) for the primary, secondary and detail colours), its bump map through
a tangent frame made from the screen derivatives of the place and the map's coordinates, a
cook-torrance highlight (Beckmann, Schlick) of each light with the material's roughness and
specular coefficient, and the sky mirrored by the fresnel. The lights' DIRECTIONS are the lobby's
light placement's (read) and the sky's; every STRENGTH below is a stand-in fitted to the 360's
custom games lobby capture and its armour card captures.

HALO_H3_MENU_PIXEL_LIGHT=0 round 7's characters. HALO_H3_MENU_PIXEL_DEBUG=n a value drawn (1 the
normal, 2 the bumped normal, 3 the albedo, 4 the change colour map, 5 the material's values).
HALO_H3_MENU_PL_KEY (1.6) / _KEY_CAMPAIGN (1.6) / _SKY (0.55) / _FILL (1.4) / _AMBIENT (0.35) /
_SPECULAR (0.8) / _ENV (1) / _VISOR (1: the mirrors' - the visors' - environment's gain) / _EXPOSURE (0.85):
the lobbies' stand-in strengths (round 9's: fitted again with the materials' own specular tint, fresnel
colour, diffuse coefficient and environment tint, and the bodies' shadows);
HALO_H3_MENU_PL_BUMP (1) the bump maps' strength, _BUMP_GREEN (1; -1 the green channel turned
over), _FRESNEL (1) times the materials' fresnel colour, _FLIP (0) the view's rays turned over.
HALO_H3_MENU_LIGHT_CONE (22) / _CONE_END (40): the lobby light's cone, degrees from its axis.
HALO_H3_MENU_PL_LOG=1: each character's light. HALO_H3_MENU_CARD=0 no card character;
HALO_H3_MENU_CARD_CAMERA / _CAMERA_ELITE="yaw pitch distance fov height": the card's camera about
its character (degrees round from its front and above, world units, the view's degrees, world
units above its middle); HALO_H3_MENU_CARD_KEY (2.2) / _FILL (0.3) / _RIM (1.2) / _AMBIENT (0.09) /
_ENV (2) / _SPECULAR (1) / _VISOR (5) / _EXPOSURE (0.85) / _FIELD (0.45: the backdrop's light
corner, the primary colour this far to white): the card's stand-ins; HALO_H3_MENU_CARD_LOG=1. */
#include <xtl.h>
#include "render/render.h"
#include "render/render_cameras.h"
#include "render/render_cameras_internal.h"
#include "models/models.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_models.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "objects/object_definitions.h"

extern void (*halo_custom_fragment_program)(const char *source, const float *uniforms, int vec4_count);
boolean h3_menu_scene(void);
void rasterizer_set_frustum_z(real z_near, real z_far);
void rasterizer_set_depth_range(real minimum, real maximum);

enum { PIXEL_UNIFORMS = 31, PIXEL_SPHERES = 20, MAXIMUM_PIXEL_SPHERES = 10 };

static char const character_fragment_source[] =
	"#version 450 core\n"
	"in vec4 xD0;\n"
	"in vec4 xD1;\n"
	"in vec4 xT0;\n"
	"in vec4 xT1;\n"
	"in vec4 xT2;\n"
	"in vec4 xT3;\n"
	"in float xFog;\n"
	"layout(location = 0) out vec4 fragment_color;\n"
	"uniform sampler2D tex0;\n"
	"uniform sampler2D tex1;\n"
	"uniform sampler2D tex2;\n"
	"uniform samplerCube tex3;\n"
	"uniform vec4 texture_scale[4];\n"
	"uniform vec4 h2u[32];\n"
	/* h2u: 0 the viewport; 1 debug, display encode, flip, exposure; 2..4 the camera's ray (centre, right, up);
	5..10 three lights (the way to each, its colour); 11 the sky's colour and the environment's gain;
	12 the ground's colour and the specular gain; 13..15 the primary, secondary and detail colours;
	16 bump strength, fresnel, backdrop (2: a shadow on the ground), bump green sign; 17 18 the backdrop's two colours;
	19 the mirrors' gain, the spheres' count, their shade of the sky's light, their shadow in the lobby's light;
	21..30 the characters' bodies as spheres (the centre from the camera, the radius) */
	"vec3 highlight(vec3 n, vec3 v, vec3 l, float m, vec3 f0, vec3 f90)\n"
	"{\n"
	"	vec3 h = normalize(v + l);\n"
	"	float nl = dot(n, l), nv = max(dot(n, v), 0.05), nh = max(dot(n, h), 0.001), vh = max(dot(v, h), 0.001);\n"
	"	if (nl <= 0.0) return vec3(0.0);\n"
	"	float m2 = max(m * m, 0.0004), c2 = nh * nh;\n"
	"	float d = exp((c2 - 1.0) / (m2 * c2)) / (3.14159 * m2 * c2 * c2);\n"
	"	float g = min(1.0, min(2.0 * nh * nv / vh, 2.0 * nh * nl / vh));\n"
	"	vec3 f = f0 + (f90 - f0) * pow(1.0 - vh, 5.0);\n"
	"	return min(d * g / (4.0 * nv), 6.0) * f;\n"
	"}\n"
	"vec3 encode(vec3 light)\n"
	"{\n"
	"	light = max(light * h2u[1].w, vec3(0.0));\n"
	"	return h2u[1].y > 0.5 ? pow(light / (1.0 + 0.25 * light), vec3(1.0 / 2.2)) : sqrt(min(light, vec3(1.6)));\n"
	"}\n"
	/* (the bodies' spheres: how much of the sky's light they keep from a place with this normal, and
	whether one stands between the place and a light) */
	"float shade(vec3 p, vec3 n)\n"
	"{\n"
	"	float sum = 0.0;\n"
	"	int count = int(h2u[19].y + 0.5);\n"
	"	for (int i = 0; i < count; i++)\n"
	"	{\n"
	"		vec3 d = h2u[21 + i].xyz - p;\n"
	"		float r = h2u[21 + i].w, l2 = max(dot(d, d), 1e-6);\n"
	"		sum += max(dot(n, d) * inversesqrt(l2), 0.0) * min(r * r / l2, 1.0);\n"
	"	}\n"
	"	return clamp(1.0 - h2u[19].z * sum, 0.3, 1.0);\n"
	"}\n"
	"float shadow(vec3 p, vec3 l)\n"
	"{\n"
	"	float lit = 1.0;\n"
	"	int count = int(h2u[19].y + 0.5);\n"
	"	for (int i = 0; i < count; i++)\n"
	"	{\n"
	"		vec3 d = h2u[21 + i].xyz - p;\n"
	"		float r = h2u[21 + i].w, t = dot(d, l);\n"
	"		if (t > 0.0)\n"
	"			lit *= 1.0 - h2u[19].w * (1.0 - smoothstep(0.55 * r, 1.05 * r, sqrt(max(dot(d, d) - t * t, 0.0)))) * smoothstep(0.0, 0.6 * r, t);\n"
	"	}\n"
	"	return lit;\n"
	"}\n"
	"void main()\n"
	"{\n"
	"	if (h2u[16].z > 1.5)\n"
	"	{\n"
	"		float d = length(xT0.xy * 2.0 - 1.0), a = 1.0 - smoothstep(0.15, 1.0, d);\n"
	"		fragment_color = vec4(0.0, 0.0, 0.0, h2u[17].a * a * a);\n"
	"		return;\n"
	"	}\n"
	"	if (h2u[16].z > 0.5)\n"
	"	{\n"
	"		float t = clamp(0.55 * xT0.y + 0.45 * xT0.x, 0.0, 1.0);\n"
	"		if (h2u[17].a > 0.5)\n"
	"		{\n"
	"			fragment_color = vec4(mix(h2u[18].rgb, h2u[17].rgb, clamp(dot(texture(tex0, xT0.xy).rgb, vec3(0.333)) * h2u[18].a, 0.0, 1.0)), 1.0);\n"
	"			return;\n"
	"		}\n"
	"		fragment_color = vec4(mix(h2u[17].rgb, h2u[18].rgb, t * t * (3.0 - 2.0 * t)), 1.0);\n"
	"		return;\n"
	"	}\n"
	"	vec2 ndc = (gl_FragCoord.xy - h2u[0].xy) / max(h2u[0].zw, vec2(1.0)) * 2.0 - 1.0;\n"
	"	if (h2u[1].z > 0.5) ndc.y = -ndc.y;\n"
	"	vec3 ray = normalize(h2u[2].xyz + ndc.x * h2u[3].xyz + ndc.y * h2u[4].xyz);\n"
	"	vec3 v = -ray;\n"
	"	float far = length(xT3.xyz);\n"
	"	vec3 n = normalize(xT3.xyz / max(far, 1e-5) + v);\n"
	"	vec3 n0 = n;\n"
	/* (the material's values, two a channel: h3_level.c) */
	"	vec4 q = xD1 * 64.0;\n"
	"	vec4 q2 = fract(q) * 64.0;\n"
	"	vec4 second = floor(q2) / 63.0;\n"
	"	vec4 third = clamp((fract(q2) - 0.1) / 0.8, 0.0, 1.0);\n"
	"	float coefficient = floor(q.r) / 31.0, rough = clamp(floor(q.g) / 62.0, 0.05, 1.0), share = floor(q.a) / 31.0;\n"
	"	float flags = floor(q.b), diffuse_share = third.a * 2.0;\n"
	"	vec3 place = ray * (1.0 / gl_FragCoord.w) / max(dot(ray, normalize(h2u[2].xyz)), 0.01);\n"
	"	bool bumped = mod(flags, 2.0) > 0.5, dyed = mod(floor(flags / 2.0), 2.0) > 0.5, four = mod(floor(flags / 4.0), 2.0) > 0.5,\n"
	"		decal = mod(floor(flags / 8.0), 2.0) > 0.5;\n"
	"	if (bumped && h2u[16].x > 0.0)\n"
	"	{\n"
	/* (the place from the pixel's depth along the view: the reflected vector's length is the eye's only at the vertices) */
	"		vec3 dp1 = dFdx(place), dp2 = dFdy(place);\n"
	"		vec2 uv = xT1.xy * texture_scale[1].xy;\n"
	"		vec2 d1 = dFdx(uv), d2 = dFdy(uv);\n"
	"		vec3 p2 = cross(dp2, n), p1 = cross(n, dp1);\n"
	"		vec3 t = p2 * d1.x + p1 * d2.x, b = p2 * d1.y + p1 * d2.y;\n"
	"		float scale = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-20));\n"
	"		vec3 m = texture(tex1, uv).rgb * 2.0 - 1.0;\n"
	"		m.xy *= h2u[16].x;\n"
	"		n = normalize(t * scale * m.x + b * scale * m.y * h2u[16].w + n * max(m.z, 0.05));\n"
	"	}\n"
	"	vec4 base = texture(tex0, xT0.xy * texture_scale[0].xy);\n"
	"	vec3 albedo = base.rgb * base.rgb;\n"
	"	vec4 mask = vec4(0.0);\n"
	"	if (dyed)\n"
	"	{\n"
	"		mask = texture(tex2, xT2.xy * texture_scale[2].xy);\n"
	"		albedo *= mix(vec3(1.0), h2u[13].rgb, mask.r) * mix(vec3(1.0), h2u[14].rgb, mask.g);\n"
	"		if (four) albedo *= mix(vec3(1.0), h2u[15].rgb, mask.b);\n"
	"	}\n"
	/* (Halo 3's cook-torrance material: the highlight's colour face on its specular tint, the
	albedo's by its albedo blend, and edge on its fresnel colour - the visor's an orange gold to a
	pale gold, the armour's a grey to a blue; the diffuse light times its diffuse coefficient) */
	"	float kept = shade(place, n);\n"
	"	vec3 diffuse = mix(h2u[12].rgb, h2u[11].rgb, n.z * 0.5 + 0.5) * kept;\n"
	"	vec3 specular = vec3(0.0);\n"
	"	vec3 f0 = clamp(mix(third.rgb, albedo, second.a), 0.0, 1.0);\n"
	"	vec3 f90 = clamp(second.rgb * h2u[16].y, 0.0, 1.0);\n"
	"	for (int i = 0; i < 3; i++)\n"
	"	{\n"
	"		vec3 l = h2u[5 + 2 * i].xyz, c = h2u[6 + 2 * i].rgb;\n"
	"		c *= i == 0 ? shadow(place, l) : kept;\n"
	"		diffuse += c * max(dot(n, l), 0.0);\n"
	"		specular += c * highlight(n, v, l, rough, f0, f90);\n"
	"	}\n"
	"	float nv = max(dot(n, v), 0.0);\n"
	"	vec3 mirrored = reflect(ray, n);\n"
	"	vec3 sky = mix(h2u[12].rgb, h2u[11].rgb, smoothstep(-0.3, 0.5, mirrored.z)) * mix(1.0, kept, 0.7);\n"
	"	vec3 fresnel = f0 + (f90 - f0) * pow(1.0 - nv, 5.0);\n"
	/* (a mirror - its environment's share past 1.2, the visors -: its environment is the level's cube on a 360;
	here the sky's two colours, times a gain: a STAND-IN) */
	/* (round 11, h2u[20]: the level's cube map in tex3 (h3_level.c writes the default dynamic cube map there) -
	x on, y its light's scale, z debug; its colours squared as this pass's other maps are) */
	"	if (h2u[20].x > 0.5)\n"
	"	{\n"
	"		vec4 e = texture(tex3, h2u[20].w > 0.5 ? mirrored.xzy : mirrored);\n"
	"		sky = e.rgb * e.rgb * h2u[20].y * mix(1.0, kept, 0.7);\n"
	"		if (h2u[20].z > 0.5) { vec4 d = texture(tex3, h2u[20].w > 0.5 ? n.xzy : n); fragment_color = vec4(h2u[20].z > 1.5 ? d.aaa : d.rgb, 1.0); return; }\n"
	"	}\n"
	"	else if (share > 1.2)\n"
	"		sky *= h2u[19].x;\n"
	"	vec3 light = albedo * diffuse * diffuse_share + specular * coefficient * h2u[12].w + sky * fresnel * share * h2u[11].w;\n"
	"	float dbg = h2u[1].x;\n"
	"	if (dbg > 0.5)\n"
	"	{\n"
	"		fragment_color = vec4(dbg < 1.5 ? n0 * 0.5 + 0.5 : dbg < 2.5 ? n * 0.5 + 0.5 : dbg < 3.5 ? base.rgb : dbg < 4.5 ? mask.rgb :\n"
	"			dbg < 5.5 ? vec3(coefficient * 0.5, rough, share * 0.5) : dbg < 7.5 && dbg > 6.5 ? second.rgb : dbg > 7.5 && dbg < 8.5 ? third.rgb : dbg > 8.5 && dbg < 9.5 ? vec3(kept, shadow(place, h2u[5].xyz), diffuse_share * 0.5) : dbg < 6.5 ? texture(tex1, xT1.xy * texture_scale[1].xy).rgb : vec3(flags / 16.0), 1.0);\n"
	"		return;\n"
	"	}\n"
	"	if (decal)\n"
	"	{\n"
	"		fragment_color = vec4(encode(albedo * diffuse), base.a);\n"
	"		return;\n"
	"	}\n"
	"	fragment_color = vec4(encode(light), 1.0);\n"
	"}\n";

/* (d3d8_bgfx.inl) whether source is the characters' program: it reads the draw's own four textures and
its uniforms alone, so a device without the extra textures runs it too */
unsigned char h3_menu_character_program(char const *source)
{
	return source == character_fragment_source;
}

int halo_ml_renderer_bgfx(void);

static float pixel_setting(char const *name, float fallback)
{
	char const *value = getenv(name);

	return value && *value ? (float)atof(value) : fallback;
}

/* (the device's shader check) the characters' fragment program */
char const *h3_menu_character_pass_source(void)
{
	return character_fragment_source;
}

static boolean pixel_light_on(void)
{
	static int on = -1;

	if (on < 0)
		on = halo_custom_fragment_program != NULL && pixel_setting("HALO_H3_MENU_PIXEL_LIGHT", 1.0f) != 0.0f;
	return on;
}

/* the characters' objects kept from the object pass: found each update, their own visibility (the
front end's, by lobby) remembered */
enum { MAXIMUM_PIXEL_OBJECTS = 16 };
static struct { long object; long character; boolean visible, held; } pixel_objects[MAXIMUM_PIXEL_OBJECTS];
static long pixel_object_count;

static void pixel_objects_forget(void)
{
	pixel_object_count = 0;
	card_species = NONE;
}

static void pixel_objects_update(void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	pixel_object_count = 0;
	if (!pixel_light_on())
		return;
	/* (each character's model looked for now: its object is kept from the object pass before its lobby first opens) */
	{
		long c;

		for (c = 0; c < globals.count; c++)
			if (globals.characters[c].tag == NONE - 1)
			{
				char name[64];

				snprintf(name, sizeof(name), "h3\\instances\\model %ld", globals.characters[c].model);
				if (tag_loaded('mode', name) == NONE)
					continue;
				character_show(&globals.characters[c], 0.0f);
				globals.characters[c].shown = FALSE;
			}
	}
	object_iterator_new(&iterator, _object_mask_all, 0);
	while ((object = object_iterator_next(&iterator)) != NULL && pixel_object_count < MAXIMUM_PIXEL_OBJECTS)
	{
		struct object_definition *definition = object_definition_get(object->definition_index);
		long c, found = NONE;

		if (definition->object.model.index == NONE)
			continue;
		for (c = 0; c < globals.count && found == NONE; c++)
			if (globals.characters[c].tag != NONE && globals.characters[c].tag != NONE - 1 && globals.characters[c].tag == definition->object.model.index)
				found = c;
		if (found == NONE)
			continue;
		pixel_objects[pixel_object_count].object = iterator.index;
		pixel_objects[pixel_object_count].character = found;
		pixel_objects[pixel_object_count].visible = !TEST_FLAG(object->object.flags, _object_invisible_bit);
		pixel_objects[pixel_object_count].held = FALSE;
		pixel_object_count++;
		SET_FLAG(object->object.flags, _object_invisible_bit, TRUE);
	}
	/* (and what they hold: its materials are the pass's too, h3_level.c) */
	{
		long h, c;

		for (h = 0; h < globals.held_count && pixel_object_count < MAXIMUM_PIXEL_OBJECTS; h++)
		{
			struct held *held = &globals.held[h];

			/* (looked for before its holder is first shown: not given up on) */
			if (held->object == NONE - 1)
			{
				held_find(held, FALSE);
				if (held->object == NONE)
					held->object = NONE - 1;
			}
			if (held->object == NONE || held->object == NONE - 1 || !(object = object_try_and_get(held->object)))
				continue;
			/* (the assault rifle alone: h3_level.c's prop_character_variant) */
			if (!held_pixel_lit(object))
				continue;
			for (c = 0; c < globals.count && strcmp(globals.characters[c].name, held->holder); c++)
				;
			pixel_objects[pixel_object_count].object = held->object;
			pixel_objects[pixel_object_count].character = c < globals.count ? c : 0;
			pixel_objects[pixel_object_count].visible = !TEST_FLAG(object->object.flags, _object_invisible_bit);
			pixel_objects[pixel_object_count].held = TRUE;
			pixel_object_count++;
			SET_FLAG(object->object.flags, _object_invisible_bit, TRUE);
		}
	}
}

/* whether what a character holds is drawn by the pass: its model's first material one of the
pass's - a model shader with a reflection cube (h3_level.c gives every one of the pass's one) */
static boolean held_pixel_lit(struct object_datum const *object)
{
	struct object_definition *definition = object_definition_get(object->definition_index);
	struct model *model;
	char const *name;

	if (definition->object.model.index == NONE)
		return FALSE;
	model = (struct model *)tag_get('mode', definition->object.model.index);
	if (model->shaders.count < 1)
		return FALSE;
	name = tag_get_name(((struct tag_reference const *)xbox_pointer(model->shaders.address))->index);
	return name && strstr(name, "assault_rifle") != NULL;
}

static void colour_linear(unsigned long rgb, float *out)
{
	int k;

	for (k = 0; k < 3; k++)
	{
		float c = (float)((rgb >> (16 - 8 * k)) & 0xFF) / 255.0f;

		out[k] = c * c;
	}
	out[3] = 0.0f;
}

static void unit3(float *v)
{
	float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

	if (length > 1e-6f)
		v[0] /= length, v[1] /= length, v[2] /= length;
}

/* the pass's uniforms common to a view: the camera's ray and the look's colours */
static void pixel_uniforms_view(float (*u)[4], struct render_camera const *camera, struct render_frustum const *frustum, boolean display)
{
	real_point2d screen;
	real_point3d origin;
	real_vector3d centre, right, up;
	unsigned long primary, secondary, detail;
	int k;

	memset(u, 0, sizeof(float[4]) * PIXEL_UNIFORMS);
	screen.x = 0.0f, screen.y = 0.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &origin, &centre);
	screen.x = 1.0f, screen.y = 0.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &origin, &right);
	screen.x = 0.0f, screen.y = -1.0f;
	render_camera_screen_to_world(camera, frustum, &screen, &origin, &up);
	for (k = 0; k < 3; k++)
	{
		u[1][k] = centre.n[k];
		u[2][k] = right.n[k] - centre.n[k];
		u[3][k] = up.n[k] - centre.n[k];
	}
	u[0][0] = pixel_setting("HALO_H3_MENU_PIXEL_DEBUG", 0.0f);
	u[0][1] = display ? 1.0f : 0.0f;
	/* (bgfx's rows are top down: the view ray's way up the other way round) */
	u[0][2] = pixel_setting("HALO_H3_MENU_PL_FLIP", halo_ml_renderer_bgfx() ? 1.0f : 0.0f);
	/* (the look's colours; till one is chosen Halo 3's default steel, or the make's test colours) */
	primary = getenv("HALO_H3_PLAYER_COLOR") ? strtoul(getenv("HALO_H3_PLAYER_COLOR"), NULL, 16) : 0x5E6A73UL;
	secondary = getenv("HALO_H3_PLAYER_COLOR2") ? strtoul(getenv("HALO_H3_PLAYER_COLOR2"), NULL, 16) : 0x5E6A73UL;
	detail = getenv("HALO_H3_PLAYER_COLOR3") ? strtoul(getenv("HALO_H3_PLAYER_COLOR3"), NULL, 16) : secondary;
	if (appearance_known)
	{
		primary = appearance_now.primary;
		secondary = appearance_now.secondary;
		detail = appearance_now.detail;
	}
	colour_linear(primary, u[12]);
	colour_linear(secondary, u[13]);
	colour_linear(detail, u[14]);
	u[15][0] = pixel_setting("HALO_H3_MENU_PL_BUMP", 1.0f);
	u[15][1] = pixel_setting("HALO_H3_MENU_PL_FRESNEL", 1.0f);
	u[15][3] = pixel_setting("HALO_H3_MENU_PL_BUMP_GREEN", 1.0f);
}

static void pixel_light(float (*u)[4], int light, float x, float y, float z, float r, float g, float b)
{
	float *way = u[4 + 2 * light], *colour = u[5 + 2 * light];

	way[0] = x, way[1] = y, way[2] = z;
	unit3(way);
	colour[0] = r, colour[1] = g, colour[2] = b;
}

static void pixel_object_draw(long object_index, float (*uniforms)[4], boolean custom)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *definition = object_definition_get(object->definition_index);
	struct render_model_effect effect;
	static struct render_lighting lighting;
	short region_count;

	memset(&effect, 0, sizeof(effect));
	memset(&lighting, 0, sizeof(lighting));
	lighting.ambient_color.red = lighting.ambient_color.green = lighting.ambient_color.blue = 0.6f;
	lighting.distant_light_count = 2;
	lighting.distant_lights[0].direction.k = -1.0f;
	lighting.distant_lights[0].color.red = lighting.distant_lights[0].color.green = lighting.distant_lights[0].color.blue = 0.4f;
	lighting.distant_lights[1].direction.k = 1.0f;
	lighting.reflection_tint_color.alpha = lighting.reflection_tint_color.red = lighting.reflection_tint_color.green =
		lighting.reflection_tint_color.blue = 1.0f;
	if (custom)
		halo_custom_fragment_program(character_fragment_source, &uniforms[0][0], PIXEL_UNIFORMS);
	render_model(definition->object.model.index, 4000.0f, object_get_node_matrices(object_index),
		(char const *)object_get_region_permutations(object_index, &region_count), object_get_change_colors(object_index),
		object_get_function_values(object_index), &lighting, &object->object.bounding_sphere_center,
		object->object.bounding_sphere_radius, &effect, object_index, object->object.forced_shader_permutation_index, 0);
	if (custom)
		halo_custom_fragment_program(NULL, NULL, 0);
}

static struct { short set; float position[3], travel[3]; } lobby_lights[16];
static long lobby_light_count;

/* a lobby's light on a character at a place: the way from the place to the light (the nearest of
the lobbies' lights within reach, as h3_menu_character_light_at) and how much of the light
reaches it - whole within HALO_H3_MENU_LIGHT_CONE degrees of the light's axis (22), none past
HALO_H3_MENU_LIGHT_CONE_END (40): the lights' tags' cone is 60 degrees across; its falloff is a
stand-in. 0: no light's */
static short pixel_lobby_light(float const *place, float *way, float *reach)
{
	static float inner = -1.0f, outer;
	float travel[3], best = 1e30f;
	short set = h3_menu_character_light_at(place[0], place[1], place[2], travel);
	long i, found = NONE;
	int k;

	*reach = 0.0f;
	if (!set)
		return 0;
	if (inner < 0.0f)
	{
		inner = cosf(0.01745329f * pixel_setting("HALO_H3_MENU_LIGHT_CONE", 22.0f));
		outer = cosf(0.01745329f * pixel_setting("HALO_H3_MENU_LIGHT_CONE_END", 40.0f));
	}
	for (i = 0; i < lobby_light_count; i++)
	{
		float d = 0.0f;

		for (k = 0; k < 3; k++)
			d += (place[k] - lobby_lights[i].position[k]) * (place[k] - lobby_lights[i].position[k]);
		if (lobby_lights[i].set == set && d < best)
			best = d, found = i;
	}
	if (found == NONE)
		return 0;
	{
		float along = 0.0f;

		for (k = 0; k < 3; k++)
			way[k] = lobby_lights[found].position[k] - place[k];
		unit3(way);
		for (k = 0; k < 3; k++)
			along -= way[k] * lobby_lights[found].travel[k];
		*reach = along >= inner ? 1.0f : along <= outer ? 0.0f : (along - outer) / (inner - outer);
	}
	return set;
}

/* the shown characters' bodies' spheres for the pass (round 9): each body sphere of each shown
character (only: that one alone - the card's) from the model's space to the world's by its object's
axes, from the camera. The pass shades the sky's and the fill's light by them (a sphere's share of
the sky over a place: its solid angle times the cosine) and takes the lobby's light away behind
them: the characters shade themselves and each other. A STAND-IN for Halo 3's shadow maps - five
spheres a body. HALO_H3_MENU_PL_SHADE (0.6: the sky's light kept from a place, 0.3 of it at the least), _SHADOW (0.85: the
lobby's light), _SPHERE (1: the spheres' size), HALO_H3_MENU_CARD_SHADE / _SHADOW (0.8 / 0.6) */
static void pixel_spheres(float (*u)[4], real_point3d const *camera, struct character const *only, float shade, float shadow)
{
	float size = pixel_setting("HALO_H3_MENU_PL_SPHERE", 1.0f);
	long i, count = 0;
	int n, k;

	for (i = 0; i < pixel_object_count; i++)
	{
		struct character const *character = &globals.characters[pixel_objects[i].character];
		struct object_datum *object;
		real_vector3d left;

		if (pixel_objects[i].held || (!only && !pixel_objects[i].visible) || (only && character != only) || !character->spheres_known ||
			!(object = object_try_and_get(pixel_objects[i].object)))
		{
			continue;
		}
		left.i = object->object.up.j * object->object.forward.k - object->object.up.k * object->object.forward.j;
		left.j = object->object.up.k * object->object.forward.i - object->object.up.i * object->object.forward.k;
		left.k = object->object.up.i * object->object.forward.j - object->object.up.j * object->object.forward.i;
		for (n = 0; n < BODY_SPHERES && count < MAXIMUM_PIXEL_SPHERES; n++)
		{
			float const *sphere = character->spheres[n];

			if (sphere[3] <= 0.0f)
				continue;
			for (k = 0; k < 3; k++)
				u[PIXEL_SPHERES + count][k] = object->object.position.n[k] + sphere[0] * object->object.forward.n[k] + sphere[1] * left.n[k] +
					sphere[2] * object->object.up.n[k] - camera->n[k];
			u[PIXEL_SPHERES + count][3] = sphere[3] * size;
			count++;
		}
	}
	u[18][1] = (float)count;
	u[18][2] = shade;
	u[18][3] = shadow;
}

/* a place of the world on the screen (the interface's quads' pixels), FALSE behind the camera */
static boolean pixel_project(real_point3d const *world, float *x, float *y)
{
	real_point3d view;
	float inverse, sx, sy;

	if (!render.frustum.projection_valid)
		return FALSE;
	matrix4x3_transform_point(&render.frustum.world_to_view, world, &view);
	if (view.z > -0.1f)
		return FALSE;
	inverse = -1.0f / view.z;
	sx = (render.frustum.projection_matrix[0][0] * view.x + render.frustum.projection_matrix[2][0] * view.z) * inverse;
	sy = -(render.frustum.projection_matrix[1][1] * view.y + render.frustum.projection_matrix[2][1] * view.z) * inverse;
	*x = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0) * (sx + 1.0f) * 0.5f;
	*y = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0) * (sy + 1.0f) * 0.5f;
	return TRUE;
}

/* the characters' shadows on the ground (round 9): under each shown character a dark round patch
on the ground at its feet (its object's place), HALO_H3_MENU_GROUND_SHADOW_SIZE (0.55) world units
out, taking HALO_H3_MENU_GROUND_SHADOW (0.6; 0 none) of the ground's light at its middle - drawn
into the frame's light before the characters. A STAND-IN for Halo 3's shadow maps: the patch is
round whatever the pose, and lies on a level plane */
static void ground_shadows(void)
{
	static float uniforms[PIXEL_UNIFORMS][4];
	float strength = pixel_setting("HALO_H3_MENU_GROUND_SHADOW", 0.6f), size = pixel_setting("HALO_H3_MENU_GROUND_SHADOW_SIZE", 0.55f);
	long emblem = tag_loaded(BITMAP_GROUP_TAG, "h3\\bitmaps\\emblem");
	struct bitmap_group *group = emblem != NONE ? bitmap_group_get(emblem) : NULL;
	long i;
	int k;

	if (strength <= 0.0f || !group || group->bitmaps.count < 1)
		return;
	for (i = 0; i < pixel_object_count; i++)
	{
		struct character const *character = &globals.characters[pixel_objects[i].character];
		struct object_datum *object;
		struct dynamic_screen_vertex vertices[4];
		struct rasterizer_dynamic_screen_geometry_parameters parameters;
		real_point3d corner, middle;
		float xs[4], ys[4], area = 0.0f;
		boolean seen = TRUE;

		if (pixel_objects[i].held || !pixel_objects[i].visible || !character->spheres_known || !(object = object_try_and_get(pixel_objects[i].object)))
			continue;
		/* (under its body's middle, at its feet's height) */
		middle = object->object.position;
		{
			real_vector3d left;
			float const *sphere = character->spheres[BODY_SPHERES / 2];

			left.i = object->object.up.j * object->object.forward.k - object->object.up.k * object->object.forward.j;
			left.j = object->object.up.k * object->object.forward.i - object->object.up.i * object->object.forward.k;
			left.k = object->object.up.i * object->object.forward.j - object->object.up.j * object->object.forward.i;
			middle.x += sphere[0] * object->object.forward.i + sphere[1] * left.i;
			middle.y += sphere[0] * object->object.forward.j + sphere[1] * left.j;
		}
		middle.z += 0.02f;
		for (k = 0; k < 4 && seen; k++)
		{
			corner = middle;
			corner.x += (k == 1 || k == 2 ? size : -size);
			corner.y += (k >= 2 ? size : -size);
			seen = pixel_project(&corner, &xs[k], &ys[k]);
		}
		if (!seen)
			continue;
		for (k = 0; k < 4; k++)
			area += xs[k] * ys[(k + 1) % 4] - xs[(k + 1) % 4] * ys[k];
		memset(uniforms, 0, sizeof(uniforms));
		uniforms[15][2] = 2.0f;
		uniforms[16][3] = strength;
		for (k = 0; k < 4; k++)
		{
			/* (wound as the interface's quads: turned over when the patch is seen the other way round) */
			int from = area >= 0.0f ? k : 3 - k;

			vertices[k].position.x = xs[from];
			vertices[k].position.y = ys[from];
			vertices[k].texture_coordinates.x = from == 1 || from == 2 ? 1.0f : 0.0f;
			vertices[k].texture_coordinates.y = from >= 2 ? 1.0f : 0.0f;
			vertices[k].color = 0xFFFFFFFF;
		}
		csmemset(&parameters, 0, sizeof(parameters));
		parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
		parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
		parameters.map[0] = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
		halo_custom_fragment_program(character_fragment_source, &uniforms[0][0], PIXEL_UNIFORMS);
		rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
		halo_custom_fragment_program(NULL, NULL, 0);
	}
}

/* (h3_frame.c, before Halo 3's frame pass) the open lobby's characters into the frame's light */
void h3_menu_characters_draw(void)
{
	static float uniforms[PIXEL_UNIFORMS][4];
	long i;
	boolean begun = FALSE;

	if (!pixel_light_on() || !pixel_object_count || !h3_menu_scene())
		return;
	ground_shadows();
	for (i = 0; i < pixel_object_count; i++)
	{
		struct object_datum *object;
		float (*u)[4] = uniforms, way[3] = { 0.0f, 0.0f, 1.0f }, to_camera[3], reach = 0.0f, place[3];
		float key, sky, fill, ambient;
		short set;
		int k;

		if (!pixel_objects[i].visible || !(object = object_try_and_get(pixel_objects[i].object)))
			continue;
		if (!begun)
		{
			rasterizer_models_begin(FALSE);
			begun = TRUE;
		}
		pixel_uniforms_view(u, &render.camera, &render.frustum, FALSE);
		/* (a character's place for its light: its own, not what it holds') */
		{
			struct object_datum *holder = object;
			long j;

			if (pixel_objects[i].held)
				for (j = 0; j < pixel_object_count; j++)
					if (!pixel_objects[j].held && pixel_objects[j].character == pixel_objects[i].character && object_try_and_get(pixel_objects[j].object))
						holder = object_get(pixel_objects[j].object);
			for (k = 0; k < 3; k++)
				place[k] = holder->object.bounding_sphere_center.n[k];
		}
		set = pixel_lobby_light(place, way, &reach);
		key = reach * (set == 1 ? pixel_setting("HALO_H3_MENU_PL_KEY", 1.6f) : pixel_setting("HALO_H3_MENU_PL_KEY_CAMPAIGN", 1.6f));
		if (getenv("HALO_H3_MENU_PL_LOG"))
		{
			static int logged;

			if (logged++ % 600 < pixel_object_count)
				platform_log("h3 chars: object %ld (character %ld%s) at %.2f %.2f %.2f: light set %d from %.2f %.2f %.2f, reach %.2f; camera at %.2f %.2f %.2f", i,
					pixel_objects[i].character, pixel_objects[i].held ? ", held" : "", place[0], place[1], place[2], (int)set, way[0], way[1], way[2], reach,
					render.camera.position.x, render.camera.position.y, render.camera.position.z);
		}
		sky = pixel_setting("HALO_H3_MENU_PL_SKY", 0.55f);
		fill = pixel_setting("HALO_H3_MENU_PL_FILL", 1.4f);
		ambient = pixel_setting("HALO_H3_MENU_PL_AMBIENT", 0.35f);
		for (k = 0; k < 3; k++)
			to_camera[k] = render.camera.position.n[k] - object->object.bounding_sphere_center.n[k];
		unit3(to_camera);
		/* (the lobby's light as its placement aims it; the storm's sky from overhead; a fill from the camera's side) */
		pixel_light(u, 0, way[0], way[1], way[2], key, key, key);
		pixel_light(u, 1, 0.0f, 0.0f, 1.0f, 0.8f * sky, 0.9f * sky, sky);
		pixel_light(u, 2, to_camera[0], to_camera[1], to_camera[2] + 0.4f, fill, fill, fill);
		u[10][0] = 0.8f * ambient * 2.0f, u[10][1] = 0.9f * ambient * 2.0f, u[10][2] = ambient * 2.0f;
		u[10][3] = pixel_setting("HALO_H3_MENU_PL_ENV", 1.0f);
		u[11][0] = u[11][1] = u[11][2] = ambient * 0.5f;
		u[11][3] = pixel_setting("HALO_H3_MENU_PL_SPECULAR", 0.8f);
		u[0][3] = pixel_setting("HALO_H3_MENU_PL_EXPOSURE", 0.244f) /* (round 10: 0.85 under the menu's old exposure, 1.2 stops; the same picture at 3) */;
		u[18][0] = pixel_setting("HALO_H3_MENU_PL_VISOR", 1.0f);
		pixel_spheres(u, &render.camera.position, NULL, pixel_setting("HALO_H3_MENU_PL_SHADE", 0.6f), pixel_setting("HALO_H3_MENU_PL_SHADOW", 0.85f));
		pixel_object_draw(pixel_objects[i].object, u, TRUE);
	}
	if (begun)
		rasterizer_models_end();
}


/* the appearance panes' card (h3_level.h): the player's character of that species drawn into the
card's picture - a view of its own (a camera about the character, the card's rectangle its
viewport, the depth cleared under it) over the interface, after Halo 3's frame pass: the menu's
screen effect does not reach it. Halo 3 draws the scenario's appearance scene (bipeds chief and
elite at -45 -10/-20 -35 before a matte, lights appearance and appearance_fill) into the card;
here, a STAND-IN: the custom games lobby's Spartan or Elite - the same armours in the same look -
in its lobby idle, before a gradient of the primary colour, under three stand-in lights about the
camera; the camera fitted to the 360's armour card captures (no camera for it is in the scenario) */
static struct bitmap_data *card_matte;
static float card_matte_across = 1.0f, card_matte_down = 1.0f, card_matte_aspect = 1.0f;

void h3_menu_appearance_card_matte(struct bitmap_data *bitmap, float across, float down, float aspect)
{
	card_matte = bitmap;
	card_matte_across = across;
	card_matte_down = down;
	card_matte_aspect = aspect > 0.0f ? aspect : 1.0f;
}

void h3_menu_appearance_card_draw(float x0, float y0, float x1, float y1, long species)
{
	static float uniforms[PIXEL_UNIFORMS][4];
	static float views[2][5] = { { -1.0f } };
	float *view;
	struct character *character = NULL;
	struct object_datum *object = NULL;
	struct render_camera camera, kept_camera = render.camera, kept_window_camera = global_window_parameters.camera;
	struct render_frustum frustum, kept_frustum = render.frustum, kept_window_frustum = global_window_parameters.frustum;
	D3DVIEWPORT8 viewport;
	real_vector3d forward, left, up = { { 0.0f, 0.0f, 1.0f } };
	real_point3d target;
	float (*u)[4] = uniforms, yaw, pitch, exposure;
	unsigned long primary = appearance_known ? appearance_now.primary : getenv("HALO_H3_PLAYER_COLOR") ? strtoul(getenv("HALO_H3_PLAYER_COLOR"), NULL, 16) : 0x5E6A73UL;
	long object_index = NONE, c, i;
	int k;

	if (!pixel_light_on() || !h3_menu_scene() || pixel_setting("HALO_H3_MENU_CARD", 1.0f) == 0.0f || x1 - x0 < 8.0f || y1 - y0 < 8.0f)
		return;
	if (views[0][0] == -1.0f)
	{
		/* (degrees round from its front, degrees above, world units away, the view's degrees, world units above its middle) */
		/* (round 10: farther and higher - at 0.80 / 0.07 the taller helmets' tops were cut at the card's top; the 360's card
		shows the helmet whole with a margin, down to the knees) */
		views[0][0] = -28.0f, views[0][1] = 5.0f, views[0][2] = 0.95f, views[0][3] = 30.0f, views[0][4] = 0.13f;
		/* (round 9: the Elite in its card's pose - the script's combat:pistol:idle:var0 -, seen from before it) */
		views[1][0] = -20.0f, views[1][1] = 0.0f, views[1][2] = 0.95f, views[1][3] = 30.0f, views[1][4] = 0.05f;
		if (pixel_setting("HALO_H3_MENU_CARD_POSE", 1.0f) == 0.0f)
		{
			views[0][2] = 0.80f, views[0][4] = 0.13f;
			views[1][0] = 30.0f, views[1][1] = 5.0f, views[1][2] = 1.05f, views[1][4] = 0.10f;
		}
		if (getenv("HALO_H3_MENU_CARD_CAMERA"))
			sscanf(getenv("HALO_H3_MENU_CARD_CAMERA"), "%f %f %f %f %f", &views[0][0], &views[0][1], &views[0][2], &views[0][3], &views[0][4]);
		if (getenv("HALO_H3_MENU_CARD_CAMERA_ELITE"))
			sscanf(getenv("HALO_H3_MENU_CARD_CAMERA_ELITE"), "%f %f %f %f %f", &views[1][0], &views[1][1], &views[1][2], &views[1][3], &views[1][4]);
	}
	view = views[species ? 1 : 0];
	card_species = species ? 1 : 0;
	card_shown_at = update_now;
	for (c = 0; c < globals.count && !character; c++)
		if (globals.characters[c].species == card_species)
			character = &globals.characters[c];
	if (!character)
		return;
	/* (its model's tag looked for before its lobby has been opened) */
	if (character->tag == NONE - 1)
		return;
	for (i = 0; i < pixel_object_count && object_index == NONE; i++)
		if (&globals.characters[pixel_objects[i].character] == character && !pixel_objects[i].held)
			object_index = pixel_objects[i].object;
	if (object_index == NONE || !(object = object_try_and_get(object_index)))
		return;
	/* (round 9: its card's pose at once - the card's first frame showed the lobby's, a jump - and what it holds at its hand) */
	if (!character->in_card && character->card_skins)
	{
		character_show_pose(character, character_frame(character, update_now, TRUE), TRUE);
		for (c = 0; c < globals.held_count; c++)
			if (!strcmp(globals.held[c].holder, character->name))
				held_show(&globals.held[c]);
	}
	/* the card's field: a gradient of the primary colour */
	{
		long emblem = tag_loaded(BITMAP_GROUP_TAG, "h3\\bitmaps\\emblem");
		struct bitmap_group *group = emblem != NONE ? bitmap_group_get(emblem) : NULL;

		if (group && group->bitmaps.count > 0)
		{
			struct dynamic_screen_vertex vertices[4];
			struct rasterizer_dynamic_screen_geometry_parameters parameters;

			memset(u, 0, sizeof(uniforms));
			u[15][2] = 1.0f;
			for (k = 0; k < 3; k++)
			{
				float colour = (float)((primary >> (16 - 8 * k)) & 0xFF) / 255.0f;

				u[16][k] = colour + (1.0f - colour) * pixel_setting("HALO_H3_MENU_CARD_FIELD", 0.45f);
				u[17][k] = colour * (card_matte ? pixel_setting("HALO_H3_MENU_CARD_MATTE_DARK", 0.55f) : 0.95f);
			}
			u[17][3] = pixel_setting("HALO_H3_MENU_CARD_MATTE_LIGHT", 1.6f);
			/* (the matte: the picture's middle, as wide as the card's shape takes of its height; its light
			between the field's two colours) */
			{
				float share = card_matte ? (x1 - x0) / (y1 - y0) / card_matte_aspect : 1.0f, u0, u1;

				share = share > 1.0f ? 1.0f : share;
				u0 = card_matte ? card_matte_across * 0.5f * (1.0f - share) : 0.0f;
				u1 = card_matte ? card_matte_across * 0.5f * (1.0f + share) : 1.0f;
				for (k = 0; k < 4; k++)
				{
					vertices[k].position.x = k == 1 || k == 2 ? x1 : x0;
					vertices[k].position.y = k >= 2 ? y1 : y0;
					vertices[k].texture_coordinates.x = k == 1 || k == 2 ? u1 : u0;
					vertices[k].texture_coordinates.y = k >= 2 ? (card_matte ? card_matte_down : 1.0f) : 0.0f;
					vertices[k].color = 0xFFFFFFFF;
				}
				u[16][3] = card_matte ? 1.0f : 0.0f;
			}
			csmemset(&parameters, 0, sizeof(parameters));
			parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
			parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
			parameters.map[0] = card_matte ? card_matte : TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
			halo_custom_fragment_program(character_fragment_source, &u[0][0], PIXEL_UNIFORMS);
			rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
			halo_custom_fragment_program(NULL, NULL, 0);
		}
	}
	/* the camera: about the character's middle, turned view[0] degrees from its front, view[1] above */
	forward = object->object.forward;
	forward.k = 0.0f;
	unit3(forward.n);
	left.i = -forward.j, left.j = forward.i, left.k = 0.0f;
	target = object->object.bounding_sphere_center;
	target.z += view[4];
	yaw = view[0] * 0.01745329f;
	pitch = view[1] * 0.01745329f;
	camera = render.camera;
	for (k = 0; k < 3; k++)
	{
		float away = cosf(pitch) * (cosf(yaw) * forward.n[k] + sinf(yaw) * left.n[k]) + sinf(pitch) * up.n[k];

		camera.position.n[k] = target.n[k] + view[2] * away;
		camera.forward.n[k] = -away;
	}
	{
		float d = camera.forward.i * up.i + camera.forward.j * up.j + camera.forward.k * up.k;

		for (k = 0; k < 3; k++)
			camera.up.n[k] = up.n[k] - d * camera.forward.n[k];
		unit3(camera.up.n);
	}
	camera.mirrored = FALSE;
	camera.vertical_field_of_view = view[3] * 0.01745329f;
	camera.viewport_bounds.x0 = (short)(render.camera.viewport_bounds.x0 + (short)(x0 + 0.5f));
	camera.viewport_bounds.x1 = (short)(render.camera.viewport_bounds.x0 + (short)(x1 + 0.5f));
	camera.viewport_bounds.y0 = (short)(render.camera.viewport_bounds.y0 + (short)(y0 + 0.5f));
	camera.viewport_bounds.y1 = (short)(render.camera.viewport_bounds.y0 + (short)(y1 + 0.5f));
	camera.window_bounds = camera.viewport_bounds;
	camera.z_near = 0.05f;
	camera.z_far = 30.0f;
	render_camera_build_frustum(&camera, NULL, &frustum, TRUE);
	render.camera = camera;
	render.frustum = frustum;
	global_window_parameters.camera = camera;
	global_window_parameters.frustum = frustum;
	viewport.X = camera.viewport_bounds.x0;
	viewport.Y = camera.viewport_bounds.y0;
	viewport.Width = camera.viewport_bounds.x1 - camera.viewport_bounds.x0;
	viewport.Height = camera.viewport_bounds.y1 - camera.viewport_bounds.y0;
	viewport.MinZ = 0.0f;
	viewport.MaxZ = 1.0f;
	IDirect3DDevice8_SetViewport(global_d3d_device, &viewport);
	IDirect3DDevice8_Clear(global_d3d_device, 0, NULL, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
	rasterizer_set_frustum_z(-1.0f, -1.0f);
	rasterizer_models_begin(FALSE);
	/* its lights, about the camera: a key from over its left shoulder, a fill from its right, a rim from behind the character */
	pixel_uniforms_view(u, &camera, &frustum, TRUE);
	{
		/* (round 10: the Elite's armour is mostly its reflection - little diffuse light -, and under the Spartan's card's dim
		surroundings the default steel came out a dark chrome; its card's surroundings are brighter: ambient 0.2, the
		environment's share 4 (STAND-INs still - the level's cube map is not read). HALO_H3_MENU_CARD_AMBIENT_ELITE, _ENV_ELITE) */
		float right[3], key = pixel_setting("HALO_H3_MENU_CARD_KEY", 2.2f), fill = pixel_setting("HALO_H3_MENU_CARD_FILL", 0.3f),
			rim = pixel_setting("HALO_H3_MENU_CARD_RIM", 1.2f), ambient = card_species ? pixel_setting("HALO_H3_MENU_CARD_AMBIENT_ELITE", 0.2f) :
			pixel_setting("HALO_H3_MENU_CARD_AMBIENT", 0.09f);

		right[0] = camera.forward.j * camera.up.k - camera.forward.k * camera.up.j;
		right[1] = camera.forward.k * camera.up.i - camera.forward.i * camera.up.k;
		right[2] = camera.forward.i * camera.up.j - camera.forward.j * camera.up.i;
		pixel_light(u, 0, -camera.forward.i - 0.7f * right[0] + 0.6f * camera.up.i, -camera.forward.j - 0.7f * right[1] + 0.6f * camera.up.j,
			-camera.forward.k - 0.7f * right[2] + 0.6f * camera.up.k, key, key, key);
		pixel_light(u, 1, -0.6f * camera.forward.i + right[0], -0.6f * camera.forward.j + right[1], -0.6f * camera.forward.k + right[2] + 0.2f,
			fill, fill, fill);
		pixel_light(u, 2, camera.forward.i + 0.5f * right[0] + 0.5f * camera.up.i, camera.forward.j + 0.5f * right[1] + 0.5f * camera.up.j,
			camera.forward.k + 0.5f * right[2] + 0.5f * camera.up.k, rim, rim, rim);
		u[10][0] = u[10][1] = u[10][2] = ambient * 1.3f;
		u[10][3] = card_species ? pixel_setting("HALO_H3_MENU_CARD_ENV_ELITE", 4.0f) : pixel_setting("HALO_H3_MENU_CARD_ENV", 2.0f);
		u[11][0] = u[11][1] = u[11][2] = ambient * 0.7f;
		u[11][3] = pixel_setting("HALO_H3_MENU_CARD_SPECULAR", 1.0f);
		exposure = pixel_setting("HALO_H3_MENU_CARD_EXPOSURE", 0.85f);
		u[0][3] = exposure;
		u[18][0] = pixel_setting("HALO_H3_MENU_CARD_VISOR", 5.0f);
		/* (round 11: the card mirrors the level's cube map - h3_level.c's HALO_H3_MENU_LEVEL_CUBE, on since round 12 read the cube right; its light's
		scale HALO_H3_MENU_CARD_CUBE; _CUBE_DEBUG 1 the cube by the surface's normal, 2 its alpha) */
		u[19][0] = pixel_setting("HALO_H3_MENU_LEVEL_CUBE", 1.0f) != 0.0f ? 1.0f : 0.0f;
		u[19][1] = pixel_setting("HALO_H3_MENU_CARD_CUBE", 1.0f);
		u[19][2] = pixel_setting("HALO_H3_MENU_CARD_CUBE_DEBUG", 0.0f);
		u[19][3] = pixel_setting("HALO_H3_MENU_CARD_CUBE_AXES", 0.0f);
		pixel_spheres(u, &camera.position, character, pixel_setting("HALO_H3_MENU_CARD_SHADE", 0.8f), pixel_setting("HALO_H3_MENU_CARD_SHADOW", 0.6f));
	}
	pixel_object_draw(object_index, u, TRUE);
	/* (and what it holds) */
	if (getenv("HALO_H3_MENU_CARD_LOG"))
	{
		static int logged;

		if (logged++ % 120 == 0)
			for (c = 0; c < globals.held_count; c++)
			{
				struct object_datum *held_object = globals.held[c].object != NONE && globals.held[c].object != NONE - 1 ? object_try_and_get(globals.held[c].object) : NULL;

				platform_log("h3 chars: card: held %ld of %s: object %lx at %.2f %.2f %.2f (the character at %.2f %.2f %.2f), pixel lit %d", c, globals.held[c].holder,
					(unsigned long)globals.held[c].object, held_object ? held_object->object.position.x : 0.0f, held_object ? held_object->object.position.y : 0.0f,
					held_object ? held_object->object.position.z : 0.0f, object->object.position.x, object->object.position.y, object->object.position.z,
					held_object ? (int)held_pixel_lit(held_object) : -1);
			}
	}
	/* (in the card's pose the first thing it holds alone: the script's appearance Elite has one plasma rifle, in its right hand) */
	{
		boolean one = FALSE;

		for (c = 0; c < globals.held_count; c++)
			if (!strcmp(globals.held[c].holder, character->name) && globals.held[c].object != NONE && globals.held[c].object != NONE - 1 &&
				object_try_and_get(globals.held[c].object))
			{
				if (!(one && character->in_card))
					pixel_object_draw(globals.held[c].object, u, held_pixel_lit(object_get(globals.held[c].object)));
				one = TRUE;
			}
	}
	rasterizer_models_end();
	render.camera = kept_camera;
	render.frustum = kept_frustum;
	global_window_parameters.camera = kept_window_camera;
	global_window_parameters.frustum = kept_window_frustum;
	rasterizer_set_frustum_z(-1.0f, -1.0f);
	rasterizer_set_depth_range(0.0f, 1.0f);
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

/* the player's look as last set: TRUE and its colours (0xRRGGBB), FALSE none set yet */
int h3_menu_appearance_colours(unsigned long *primary, unsigned long *secondary, unsigned long *detail)
{
	if (!appearance_known)
		return 0;
	*primary = appearance_now.primary;
	*secondary = appearance_now.secondary;
	*detail = appearance_now.detail;
	return 1;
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
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
static struct { short set; float position[3], travel[3]; } lobby_lights[16];
static long lobby_light_count;
#endif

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
