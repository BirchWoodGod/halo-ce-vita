/*
H3_MENU_SCENE.C

The life of Halo 3's main menu scene (h3_menu.c shows the menu over it; h3_level.c makes its
level): what the menu's own script and materials move each frame, played here from the map's data.

- The sky's explosions (fx_explosion_*): each one's channels flash by functions of time (a burst
  every 40 seconds, each at its own moment, then a fade over a quarter to six seconds). h3_level.c
  keeps each such map's source texels and curves (h3_level_menu_flash_*); here the map's texture is
  made again whenever its light has changed (at most every H3S_FLASH_MS): its texels written
  over the texture cache's, which the renderer sees written and uploads again. HALO_H3_EXPLOSIONS=0: held, as before (h3_level.c).
  HALO_H3_EXPLOSION_TIME=s: the functions' time held at s seconds (tests: 4.1 is fx_explosion_1's
  burst, 20.1 fx_explosion_2's).
- The banshees: the menu's script starts, with each camera track, `scenery_animation_start
  banshee1 objects\vehicles\banshee\cinematics\ui\mainmenu\mainmenu cin_banshee{1,3,5}` and banshee2
  cin_banshee{2,4,6}, at the camera's speed: the two banshee_cheap scenery fly past the camera in
  step with its track. Each animation's root node decoded whole (h2_animation_blocks_decode) and
  the object placed by it, a frame of the camera's track a frame of its own
  (h3_menu_camera_track); in a lobby the script destroys them: hidden.
- The digging cruisers: `scenery_animation_start_at_frame_loop` of
  objects\vehicles\cov_cruiser\cinematics\vignettes\030vb_excavation's cinematic_cov_cruiser and
  cinematic_cov_cruiser1 - the two cov_cruiser_digging scenery placed at one point, each moved by its
  animation's root, looped at 30 frames a second.

The objects are found by the scenario's placements (banshee1 160.8 282.5 -250, banshee2 134.9
220.8 -250, cruiser1 and cruiser2 464.8 136.7 -280: read on the retail disc; h3_level.c makes
them objects where they are placed). STAND-INs, stated: which cruiser takes which of the two
animations (the first found the first), the cruisers' speed and start frames, and a moved
object's place is its animation's root alone (its other nodes - a banshee's flaps - are not
played). The roots are taken as the world's places (as the camera tracks', made with them).

HALO_H3_MENU_SCENE=0: none of this. HALO_H3_MENU_SCENE_LOG=1: each mover's place now and then.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "h2_animation.h"
#include "h3_animation.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "tag_files/tag_groups.h"
#include "models/model_definitions.h"
#include "rasterizer/rasterizer_geometry.h"
#include "bitmaps/bitmap_group.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "render/render.h"
#include "physics/collisions.h"
#include "render/render_cameras.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#include "h3_sound.h"
#include "h3_frame.h"
#include "h3_fx_tags.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the C library's own: h3_level.c's buffers are freed here) */
#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void h3_menu_scene_update(void);
void h3_menu_scene_draw(void);
void h3_menu_scene_effects_draw(void);
void h3_menu_scene_read(struct h3_cache *cache);
boolean h3_menu_scene(void);
short h3_menu_camera_track(float *frame);

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

void h3_menu_scene_update(void)
{
}

void h3_menu_scene_draw(void)
{
}

void h3_menu_scene_effects_draw(void)
{
}

void h3_menu_scene_read(struct h3_cache *cache)
{
	(void)cache;
}

void h3_menu_scene_storm_part(long model, long part, float scale, long vertex_count, float const *rest, unsigned char const *nodes)
{
	(void)model; (void)part; (void)scale; (void)vertex_count; (void)rest; (void)nodes;
}

void h3_menu_scene_held(char const *name, float const *position, float const *basis)
{
	(void)name; (void)position; (void)basis;
}

#else

enum
{
	H3S_FLASH_MS = 33,
	H3S_FLASH_AGAIN_MS = 2000,
	H3S_MOVERS = 4,
	H3S_MOVER_ANIMATIONS = 3,
	H3S_MAXIMUM_NODES = 64,
};

/* a scenery object moved by an animation's root node */
struct h3s_mover
{
	real_point3d place;                         /* (the scenario's placement) */
	float least_radius, most_radius;            /* (its object's bounding radius: tells a banshee from a cruiser) */
	char const *graph;
	char const *animations[H3S_MOVER_ANIMATIONS]; /* (a camera track's each; one alone: looped) */
	boolean with_camera;
	long object_index;
	short frames[H3S_MOVER_ANIMATIONS];
	float (*places[H3S_MOVER_ANIMATIONS])[7];   /* (a frame: translation 3, rotation 4 - i j k w) */
};

static struct
{
	boolean read;
	unsigned long started;
	unsigned long flash_at;
	long flash_tags[8];
	void *flash_textures[8];
	unsigned long flash_made_at[8];
	struct h3s_mover movers[H3S_MOVERS];
} h3s =
{
	FALSE, 0, 0, { 0 }, { 0 }, { 0 },
	{
		{ { 160.8f, 282.5f, -250.0f }, 0.0f, 30.0f, "objects\\vehicles\\banshee\\cinematics\\ui\\mainmenu\\mainmenu",
			{ "cin_banshee1", "cin_banshee3", "cin_banshee5" }, TRUE, NONE, { 0 }, { NULL } },
		{ { 134.9f, 220.8f, -250.0f }, 0.0f, 30.0f, "objects\\vehicles\\banshee\\cinematics\\ui\\mainmenu\\mainmenu",
			{ "cin_banshee2", "cin_banshee4", "cin_banshee6" }, TRUE, NONE, { 0 }, { NULL } },
		{ { 464.8f, 136.7f, -280.0f }, 60.0f, 400.0f, "objects\\vehicles\\cov_cruiser\\cinematics\\vignettes\\030vb_excavation\\030vb_excavation",
			{ "cinematic_cov_cruiser", NULL, NULL }, FALSE, NONE, { 0 }, { NULL } },
		{ { 464.8f, 136.7f, -280.0f }, 60.0f, 400.0f, "objects\\vehicles\\cov_cruiser\\cinematics\\vignettes\\030vb_excavation\\030vb_excavation",
			{ "cinematic_cov_cruiser1", NULL, NULL }, FALSE, NONE, { 0 }, { NULL } },
	},
};

/* the scene's objects that h3_level.c found held at the sky's markers: the storm's place (its object is
looked for there), and the digging cruisers' - their animation's root is then counted from the marker, in its axes */
static float h3s_storm_place[3] = { 500.0f, -49.7f, -122.2f };
static struct
{
	boolean set;
	float basis[9];
} h3s_held[H3S_MOVERS];

void h3_menu_scene_held(char const *name, float const *position, float const *basis)
{
	long m = !strcmp(name, "cruiser1") ? 2 : !strcmp(name, "cruiser2") ? 3 : NONE;

	if (!strcmp(name, "storm"))
		memcpy(h3s_storm_place, position, sizeof(h3s_storm_place));
	if (m == NONE)
		return;
	h3s.movers[m].place.x = position[0], h3s.movers[m].place.y = position[1], h3s.movers[m].place.z = position[2];
	memcpy(h3s_held[m].basis, basis, sizeof(h3s_held[m].basis));
	h3s_held[m].set = TRUE;
}

static boolean scene_log(void)
{
	static int setting = -1;

	if (setting < 0)
		setting = getenv("HALO_H3_MENU_SCENE_LOG") && atoi(getenv("HALO_H3_MENU_SCENE_LOG"));
	return setting != 0;
}

static void quaternion_turn(float const *q, float const *v, float *out)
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

/* ---------- private code: the movers' animations (h3_menu.c's tracks_read: the same decode) */

static void movers_free(void)
{
	long m, k;

	for (m = 0; m < H3S_MOVERS; m++)
	{
		for (k = 0; k < H3S_MOVER_ANIMATIONS; k++)
		{
			free(h3s.movers[m].places[k]);
			h3s.movers[m].places[k] = NULL;
			h3s.movers[m].frames[k] = 0;
		}
		h3s.movers[m].object_index = NONE;
	}
}

/* the storm's device animation (objects\skies\storm\storm's "device:position"): each node's rotation a frame */
#define H3S_STORM_GRAPH "objects\\skies\\storm\\storm"
enum { H3S_STORM_FRAMES = 64, H3S_STORM_NODES = 8 };
static struct
{
	short frames, nodes;
	float rotation[H3S_STORM_FRAMES][H3S_STORM_NODES][4];
	long object_index;
} h3s_storm;

/* the storm's model as h3_level.c made it (h3_menu_scene_storm_part): each part's vertices at rest
and their nodes. Each ring is a rigid mesh of a node of its own (1 the inner ring, 2 the middle, 3
the outer; 0 the wall and the eye, still), so a ring is turned by writing its vertices turned about
the model's axis, through the vertex buffer's lock (as h3_menu_characters.c plays an idle: the made
model's layout is this engine's - a geometry 0x30 with its parts' block at 0x24, a part 0x68 with its
vertex buffer at 0x54, a vertex 32 bytes, its place three reals first) */
struct D3DVertexBuffer;
void __stdcall D3DVertexBuffer_Lock(struct D3DVertexBuffer *buffer, unsigned int offset, unsigned int size, unsigned char **data, unsigned long flags);
enum { H3S_STORM_PARTS = 16, H3S_GEOMETRY_SIZE = 0x30, H3S_GEOMETRY_PARTS = 0x24, H3S_PART_SIZE = 0x68, H3S_PART_VERTEX_BUFFER = 0x54, H3S_VERTEX_SIZE = 32 };
static struct
{
	long model, count;
	struct h3s_storm_part
	{
		long part, vertex_count;
		float scale;
		float *rest;
		unsigned char *nodes;
		short rank;              /* (its place in the storm's order, far to near from under it: 0 the wall, 1 the eye, 2 the inner ring, 3 the middle, 4 the outer) */
	} parts[H3S_STORM_PARTS];
	long tag;                    /* (NONE - 1: not looked for yet; NONE: not there, or not as made) */
	float shown[H3S_STORM_NODES];
	boolean shown_once;
} h3s_rings = { NONE, 0, { { 0 } }, NONE - 1, { 0 }, FALSE };

void h3_menu_scene_storm_part(long model, long part, float scale, long vertex_count, float const *rest, unsigned char const *nodes)
{
	struct h3s_storm_part *p;
	long i;

	if (model == NONE)
	{
		/* (a level's make begins: the last one's let go) */
		for (i = 0; i < h3s_rings.count; i++)
		{
			free(h3s_rings.parts[i].rest);
			free(h3s_rings.parts[i].nodes);
		}
		memset(&h3s_rings, 0, sizeof(h3s_rings));
		h3s_rings.model = NONE;
		h3s_rings.tag = NONE - 1;
		return;
	}
	if (h3s_rings.count >= H3S_STORM_PARTS || vertex_count < 1 || !rest || !nodes || (h3s_rings.count && h3s_rings.model != model))
		return;
	p = &h3s_rings.parts[h3s_rings.count];
	p->rest = malloc((size_t)vertex_count * 12);
	p->nodes = malloc((size_t)vertex_count);
	if (!p->rest || !p->nodes)
	{
		free(p->rest);
		free(p->nodes);
		return;
	}
	memcpy(p->rest, rest, (size_t)vertex_count * 12);
	memcpy(p->nodes, nodes, (size_t)vertex_count);
	p->part = part;
	p->vertex_count = vertex_count;
	p->scale = scale;
	/* (its rank: a ring's by its node - 1 the inner, 2 the middle, 3 the outer; the still node's parts
	are the wall, 3000 units out, and the eye's) */
	{
		float most = 0.0f;

		for (i = 0; i < vertex_count; i++)
			most = fmaxf(most, fabsf(rest[3 * i]));
		p->rank = (short)(nodes[0] >= 1 && nodes[0] <= 3 ? 1 + nodes[0] : most > 2000.0f ? 0 : 1);
	}
	if (getenv("HALO_H3_MENU_STORM_LOG"))
	{
		float low[3] = { 1e9f, 1e9f, 1e9f }, high[3] = { -1e9f, -1e9f, -1e9f }, near_axis = 1e9f, far_axis = 0.0f, z_near = 0.0f, z_far = 0.0f;
		int c;

		for (i = 0; i < vertex_count; i++)
		{
			float r = sqrtf(rest[3 * i] * rest[3 * i] + rest[3 * i + 1] * rest[3 * i + 1]);

			for (c = 0; c < 3; c++)
				low[c] = fminf(low[c], rest[3 * i + c]), high[c] = fmaxf(high[c], rest[3 * i + c]);
			if (r < near_axis)
				near_axis = r, z_near = rest[3 * i + 2];
			if (r > far_axis)
				far_axis = r, z_far = rest[3 * i + 2];
		}
		platform_log("h3 menu scene: storm part %ld (node %d, rank %d, scale %.3f): %ld vertices, x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f; from its axis %.0f (z %.0f) out to %.0f (z %.0f)",
			part, (int)nodes[0], (int)p->rank, scale, vertex_count, low[0], high[0], low[1], high[1], low[2], high[2], near_axis, z_near, far_axis, z_far);
	}
	h3s_rings.model = model;
	h3s_rings.count++;
}

static byte *storm_model_part(struct model *model, long wanted);

/* the storm's parts' order. This engine draws an object's blended parts in the order of their
centroids' depths along the view, and the storm is all round the camera: its wall's two halves'
centroids are behind the camera as often as not, and the wall - the cloud deck over the rings - was
then drawn last, over the rings (an earlier version left it out for that). Halo 3 draws the storm from under
it: so each part's centroid (the made model's part, 0x14; its node the root, 8) is put far out along
the view, the wall farthest, then the eye, the inner, middle and outer rings - every frame, by the
view's camera. HALO_H3_MENU_STORM_ORDER=0: the made centroids */
static void storm_parts_order(real_point3d const *place)
{
	struct model *model;
	long i;
	int k;

	if (h3s_rings.tag == NONE || h3s_rings.tag == NONE - 1 || (getenv("HALO_H3_MENU_STORM_ORDER") && !atoi(getenv("HALO_H3_MENU_STORM_ORDER"))))
		return;
	model = (struct model *)tag_get('mode', h3s_rings.tag);
	for (i = 0; i < h3s_rings.count; i++)
	{
		byte *part = storm_model_part(model, h3s_rings.parts[i].part);
		float far_out = getenv("HALO_H3_MENU_STORM_ORDER") && atoi(getenv("HALO_H3_MENU_STORM_ORDER")) == 2 ? 60000.0f + 5000.0f * (float)h3s_rings.parts[i].rank :
			90000.0f - 5000.0f * (float)h3s_rings.parts[i].rank, centroid[3];
		short root = 0;

		if (!part)
			continue;
		for (k = 0; k < 3; k++)
			centroid[k] = render.camera.position.n[k] + render.camera.forward.n[k] * far_out - place->n[k];
		memcpy(part + 8, &root, sizeof(root));
		memcpy(part + 0x14, centroid, sizeof(centroid));
	}
}

static byte *storm_model_part(struct model *model, long wanted)
{
	long g, seen = 0;

	for (g = 0; g < model->geometries.count; g++)
	{
		byte *geometry = (byte *)xbox_pointer(model->geometries.address) + H3S_GEOMETRY_SIZE * g;
		struct tag_block const *parts = (struct tag_block const *)(geometry + H3S_GEOMETRY_PARTS);

		if (wanted < seen + parts->count)
			return (byte *)H2_XP(parts->address) + H3S_PART_SIZE * (wanted - seen);
		seen += parts->count;
	}
	return NULL;
}

/* the rings shown each at its angle (radians about the model's axis, by node): TRUE when the made
model took them */
static boolean storm_rings_show(float const *angles)
{
	struct model *model;
	long i, v;
	short n;
	boolean changed = !h3s_rings.shown_once;

	if (!h3s_rings.count || (getenv("HALO_H3_MENU_STORM_RINGS") && !atoi(getenv("HALO_H3_MENU_STORM_RINGS"))))
		return FALSE;
	if (h3s_rings.tag == NONE - 1)
	{
		char name[64];
		boolean matches = TRUE;

		snprintf(name, sizeof(name), "h3\\instances\\model %ld", h3s_rings.model);
		h3s_rings.tag = tag_loaded('mode', name);
		if (h3s_rings.tag != NONE)
		{
			model = (struct model *)tag_get('mode', h3s_rings.tag);
			for (i = 0; i < h3s_rings.count && matches; i++)
			{
				byte *part = storm_model_part(model, h3s_rings.parts[i].part);
				struct vertex_buffer const *buffer = part ? (struct vertex_buffer const *)(part + H3S_PART_VERTEX_BUFFER) : NULL;

				matches = buffer && buffer->count == h3s_rings.parts[i].vertex_count && buffer->base_address;
			}
			if (!matches)
				h3s_rings.tag = NONE;
		}
		platform_log("h3 menu scene: the storm's rings: %s, %ld parts%s", name, h3s_rings.count,
			h3s_rings.tag != NONE ? ": each ring turned at its own rate" : " - not the model made of them: the storm turned as one");
	}
	if (h3s_rings.tag == NONE)
		return FALSE;
	for (n = 0; n < H3S_STORM_NODES; n++)
		changed |= fabsf(angles[n] - h3s_rings.shown[n]) > 1e-5f;
	if (!changed)
		return TRUE;
	model = (struct model *)tag_get('mode', h3s_rings.tag);
	for (i = 0; i < h3s_rings.count; i++)
	{
		struct h3s_storm_part const *made = &h3s_rings.parts[i];
		byte *part = storm_model_part(model, made->part);
		struct vertex_buffer const *buffer = part ? (struct vertex_buffer const *)(part + H3S_PART_VERTEX_BUFFER) : NULL;
		unsigned char *out = NULL;
		boolean turns = FALSE;

		if (!buffer || buffer->count != made->vertex_count)
			continue;
		/* (a part of the still node alone: left as made) */
		for (v = 0; v < made->vertex_count && !turns; v++)
			turns = made->nodes[v] < H3S_STORM_NODES && (angles[made->nodes[v]] != 0.0f || h3s_rings.shown[made->nodes[v]] != 0.0f);
		if (!turns)
			continue;
		if (buffer->hardware_format)
			D3DVertexBuffer_Lock((struct D3DVertexBuffer *)H2_XP(buffer->hardware_format), 0, (unsigned int)(made->vertex_count * H3S_VERTEX_SIZE), &out, 0);
		if (!out)
			out = (unsigned char *)H2_XP(buffer->base_address);
		for (v = 0; out && v < made->vertex_count; v++)
		{
			float const *rest = made->rest + 3 * v;
			float angle = made->nodes[v] < H3S_STORM_NODES ? angles[made->nodes[v]] : 0.0f, c = cosf(angle), sn = sinf(angle), place[3];

			place[0] = (rest[0] * c - rest[1] * sn) * made->scale;
			place[1] = (rest[0] * sn + rest[1] * c) * made->scale;
			place[2] = rest[2] * made->scale;
			memcpy(out + H3S_VERTEX_SIZE * v, place, sizeof(place));
		}
	}
	memcpy(h3s_rings.shown, angles, sizeof(h3s_rings.shown));
	h3s_rings.shown_once = TRUE;
	return TRUE;
}

static void graph_read(struct h3_cache *cache, char const *graph)
{
	long jmad = h3_cache_find_tag(cache, 'jmad', graph);
	struct h2_graph_source source;
	struct h3_animation_source *opened;
	char why[160];
	unsigned long group_tag, address, nodes = 0, animations = 0;
	long node_count = 0, animation_count = 0, i;

	why[0] = 0;
	if (jmad == NONE || !(opened = h3_animation_source_open(cache, jmad, &source, why, sizeof(why))))
	{
		platform_log("h3 menu scene: %s not read (%ld): %s", graph, jmad, why);
		return;
	}
	if (source.tag_get(source.context, jmad, &group_tag, &address) &&
		source.block(source.context, address + source.layout->nodes, source.layout->node_size, &node_count, &nodes) &&
		source.block(source.context, address + source.layout->animations, source.layout->animation_size, &animation_count, &animations))
		platform_log("h3 menu scene: %s: %ld nodes, %ld animations", graph, node_count, animation_count);
	if (source.tag_get(source.context, jmad, &group_tag, &address) &&
		source.block(source.context, address + source.layout->nodes, source.layout->node_size, &node_count, &nodes) &&
		source.block(source.context, address + source.layout->animations, source.layout->animation_size, &animation_count, &animations) &&
		node_count >= 1 && node_count <= H3S_MAXIMUM_NODES)
	{
		for (i = 0; i < animation_count; i++)
		{
			unsigned char const *e = source.at(source.context, animations + source.layout->animation_size * (unsigned long)i, source.layout->animation_size);
			unsigned char entry[0x100];
			char text[64] = "";
			unsigned long id = 0;
			short frames = 0;
			long m, k, f;
			struct h2_animation_data d;
			struct h2_animation_pose *poses;
			unsigned char sets[H3S_MAXIMUM_NODES + 1];
			boolean wanted = FALSE;

			if (!e)
				continue;
			memcpy(entry, e, source.layout->animation_size < sizeof(entry) ? source.layout->animation_size : sizeof(entry));
			memcpy(&id, entry, 4);
			memcpy(&frames, entry + source.layout->a_frames, 2);
			source.string(source.context, id, text, sizeof(text));
			if (scene_log())
				platform_log("h3 menu scene: %s animation %ld %s: %d frames", graph, i, text, (int)frames);
			for (m = 0; m < H3S_MOVERS; m++)
				for (k = 0; k < H3S_MOVER_ANIMATIONS; k++)
					wanted |= !strcmp(h3s.movers[m].graph, graph) && h3s.movers[m].animations[k] && !strcmp(h3s.movers[m].animations[k], text) &&
						!h3s.movers[m].places[k];
			/* (the storm's device animation: its rings' turns kept - h3s_storm) */
			if (!strcmp(graph, H3S_STORM_GRAPH) && !strcmp(text, "device:position") && frames >= 2 && frames <= H3S_STORM_FRAMES &&
				node_count <= H3S_STORM_NODES && source.animation_data(source.context, animations + source.layout->animation_size * (unsigned long)i, &d) &&
				d.bytes && (poses = calloc((size_t)frames * (size_t)node_count, sizeof(*poses))))
			{
				for (f = 0; f < (long)frames * node_count; f++)
					poses[f].rotation[3] = 1.0f, poses[f].scale = 1.0f;
				memset(sets, 0, sizeof(sets));
				if (h2_animation_blocks_decode(poses, sets, (short)node_count, frames, d.bytes, d.static_size, d.animated_size, d.static_flags,
					d.animated_flags))
				{
					h3s_storm.frames = frames;
					h3s_storm.nodes = (short)node_count;
					for (f = 0; f < frames; f++)
						for (k = 0; k < node_count; k++)
							memcpy(h3s_storm.rotation[f][k], poses[f * node_count + k].rotation, 16);
					if (scene_log())
					{
						for (k = 1; k < node_count; k++)
						{
							char line[600];
							int at = 0;

							for (f = 0; f < frames && at < 560; f++)
								at += snprintf(line + at, sizeof(line) - (size_t)at, " %.0f", 114.59156f * atan2f(poses[f * node_count + k].rotation[2], poses[f * node_count + k].rotation[3]));
							platform_log("h3 menu scene: storm node %ld degrees:%s", k, line);
						}
					}
					for (k = 0; k < node_count; k++)
						platform_log("h3 menu scene: storm node %ld (set %d): rotation %.3f %.3f %.3f %.3f, at %d %.3f %.3f %.3f %.3f, at %d %.3f %.3f %.3f %.3f; translation %.1f %.1f %.1f",
							k, (int)sets[k], poses[k].rotation[0], poses[k].rotation[1], poses[k].rotation[2], poses[k].rotation[3], (int)(frames / 4),
							poses[(frames / 4) * node_count + k].rotation[0], poses[(frames / 4) * node_count + k].rotation[1],
							poses[(frames / 4) * node_count + k].rotation[2], poses[(frames / 4) * node_count + k].rotation[3], (int)(frames - 1),
							poses[(frames - 1) * node_count + k].rotation[0], poses[(frames - 1) * node_count + k].rotation[1],
							poses[(frames - 1) * node_count + k].rotation[2], poses[(frames - 1) * node_count + k].rotation[3],
							poses[k].translation[0], poses[k].translation[1], poses[k].translation[2]);
				}
				free(poses);
				continue;
			}
			if (!wanted || frames < 1 || frames > 20000 ||
				!source.animation_data(source.context, animations + source.layout->animation_size * (unsigned long)i, &d) || !d.bytes ||
				!(poses = calloc((size_t)frames * (size_t)node_count, sizeof(*poses))))
			{
				continue;
			}
			for (f = 0; f < (long)frames * node_count; f++)
			{
				poses[f].rotation[3] = 1.0f;
				poses[f].scale = 1.0f;
			}
			memset(sets, 0, sizeof(sets));
			if (h2_animation_blocks_decode(poses, sets, (short)node_count, frames, d.bytes, d.static_size, d.animated_size, d.static_flags,
				d.animated_flags))
			{
				for (m = 0; m < H3S_MOVERS; m++)
				{
					for (k = 0; k < H3S_MOVER_ANIMATIONS; k++)
					{
						struct h3s_mover *mover = &h3s.movers[m];

						if (strcmp(mover->graph, graph) || !mover->animations[k] || strcmp(mover->animations[k], text) || mover->places[k] ||
							!(mover->places[k] = calloc((size_t)frames, sizeof(*mover->places[k]))))
						{
							continue;
						}
						mover->frames[k] = frames;
						for (f = 0; f < frames; f++)
						{
							/* (the root node: its place in the object's space) */
							memcpy(mover->places[k][f], poses[f * node_count].translation, 12);
							memcpy(mover->places[k][f] + 3, poses[f * node_count].rotation, 16);
						}
						platform_log("h3 menu scene: %s: %d frames, %ld nodes (root set %d); its root from %.1f %.1f %.1f through %.1f %.1f %.1f to %.1f %.1f %.1f",
							text, (int)frames, node_count, (int)sets[0], mover->places[k][0][0], mover->places[k][0][1], mover->places[k][0][2],
							mover->places[k][frames / 2][0], mover->places[k][frames / 2][1], mover->places[k][frames / 2][2],
							mover->places[k][frames - 1][0], mover->places[k][frames - 1][1], mover->places[k][frames - 1][2]);
						/* (HALO_H3_MENU_SCENE_LOG=2: every frame's root, for working a still out offline) */
						if (getenv("HALO_H3_MENU_SCENE_LOG") && atoi(getenv("HALO_H3_MENU_SCENE_LOG")) >= 2 && !mover->with_camera)
						{
							for (f = 0; f < frames; f++)
								platform_log("h3 menu scene: %s root %d: %.1f %.1f %.1f turn %.4f %.4f %.4f %.4f", text, (int)f, mover->places[k][f][0],
									mover->places[k][f][1], mover->places[k][f][2], mover->places[k][f][3], mover->places[k][f][4], mover->places[k][f][5],
									mover->places[k][f][6]);
						}
					}
				}
			}
			else
				platform_log("h3 menu scene: %s: not decoded", text);
			free(poses);
		}
	}
	h3_animation_source_close(opened);
}

void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width, unsigned long *height);
void h3_bitmap_free(unsigned char *pixels);

/* (the lightning particle's bitmap, kept as it is read - its texture is made at the first draw) */
static unsigned char *h3s_bolt_read;
static unsigned long h3s_bolt_read_width, h3s_bolt_read_height;

/* (h3_menu_effects.inc: the lightning's and the digging beam's effect tags) */
static void fxm_read(struct h3_cache *cache);
/* (each mover's frame of its animation now, for the beam's target node: movers_update may say it -
fxm_mover_frame[m] = frame_real - and under 0 it is found from the object's place) */
static float fxm_mover_frame[H3S_MOVERS] = { -1.0f, -1.0f, -1.0f, -1.0f };

static void h3_menu_scene_bolt_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'bitm', "objects\\skies\\storm\\fx\\bitmaps\\lightning");

	fxm_read(cache);
	if (h3s_bolt_read || tag == NONE)
		return;
	h3_bitmap_image_read_rgba(cache, tag, 0, &h3s_bolt_read, &h3s_bolt_read_width, &h3s_bolt_read_height);
	platform_log("h3 menu scene: the lightning's bitmap %lux%lu%s", h3s_bolt_read_width, h3s_bolt_read_height, h3s_bolt_read ? "" : " (not read)");
}

/* (h3_menu.c's h3m_load, the map open there: opened again here it was unpacked a second time -
seconds of a stopped menu) */
void h3_menu_scene_read(struct h3_cache *cache)
{
	long m, n;

	movers_free();
	memset(h3s.flash_tags, 0xFF, sizeof(h3s.flash_tags));
	memset(h3s.flash_textures, 0, sizeof(h3s.flash_textures));
	h3s.started = system_milliseconds();
	h3s.read = TRUE;
	if (getenv("HALO_H3_MENU_SCENE") && !atoi(getenv("HALO_H3_MENU_SCENE")))
		return;
	for (m = 0; m < H3S_MOVERS; m++)
	{
		/* (a graph once) */
		for (n = 0; n < m && strcmp(h3s.movers[n].graph, h3s.movers[m].graph); n++)
			;
		if (n == m)
			graph_read(cache, h3s.movers[m].graph);
	}
	h3s_storm.frames = 0;
	h3s_storm.object_index = NONE;
	graph_read(cache, H3S_STORM_GRAPH);
	h3_menu_scene_bolt_read(cache);
	platform_log("h3 menu scene: %ld flashing maps", h3_level_menu_flash_count());
}

/* ---------- private code: the movers */

static void movers_find(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long m;

	object_iterator_new(&iterator, _object_mask_all, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		for (m = 0; m < H3S_MOVERS; m++)
		{
			struct h3s_mover *mover = &h3s.movers[m];
			float dx = object->object.position.x - mover->place.x, dy = object->object.position.y - mover->place.y,
				dz = object->object.position.z - mover->place.z;
			long other;

			if (mover->object_index != NONE || dx * dx + dy * dy + dz * dz > 0.25f ||
				object->object.bounding_sphere_radius < mover->least_radius || object->object.bounding_sphere_radius > mover->most_radius ||
				object->object.parent_object_index != NONE)
			{
				continue;
			}
			/* (an object a mover: two cruisers stand at one point) */
			for (other = 0; other < H3S_MOVERS && h3s.movers[other].object_index != iterator.index; other++)
				;
			if (other < H3S_MOVERS)
				continue;
			mover->object_index = iterator.index;
			platform_log("h3 menu scene: mover %ld (%s) is object %lx, radius %.1f", m, mover->animations[0], (unsigned long)iterator.index,
				object->object.bounding_sphere_radius);
			break;
		}
	}
}

static void movers_update(unsigned long now)
{
	float camera_frame = 0.0f;
	short track = h3_menu_camera_track(&camera_frame);
	long m;
	static unsigned long logged;
	boolean log_now = scene_log() && (long)(now - logged) > 3000;
	boolean relative = HALO_ENV_TICK("HALO_H3_MENU_MOVERS_RELATIVE") && atoi(HALO_ENV_TICK("HALO_H3_MENU_MOVERS_RELATIVE"));

	if (log_now)
		logged = now;
	for (m = 0; m < H3S_MOVERS; m++)
	{
		struct h3s_mover *mover = &h3s.movers[m];
		struct object_datum *object;
		short which = mover->with_camera ? track : 0;
		float frame_real, blend, place[7], turned[3], length = 0.0f, dot = 0.0f;
		static float const forward_axis[3] = { 1.0f, 0.0f, 0.0f }, up_axis[3] = { 0.0f, 0.0f, 1.0f };
		long frame, next;
		short c;
		real_point3d position;
		real_vector3d forward, up;

		if (mover->object_index == NONE || !(object = object_try_and_get(mover->object_index)))
			continue;
		/* (a banshee without its camera's track - a lobby, where the script destroys it: hidden) */
		if (which < 0 || which >= H3S_MOVER_ANIMATIONS || !mover->places[which])
		{
			if (mover->with_camera)
				SET_FLAG(object->object.flags, _object_invisible_bit, TRUE);
			continue;
		}
		if (mover->with_camera)
		{
			SET_FLAG(object->object.flags, _object_invisible_bit, FALSE);
			frame_real = camera_frame;
		}
		else
		{
			/* (the cruisers' loop: 61 frames a circle of 1500..1750 units. The scenario's script starts
			them as the level starts (its startup script "mainmenu" wakes "sc_bridge_cruiser"):
			"scenery_animation_start_loop cruiser1 030vb_excavation cinematic_cov_cruiser",
			"object_set_custom_animation_speed cruiser1 0.009", "scenery_animation_start_at_frame_loop
			cruiser2 030vb_excavation cinematic_cov_cruiser1 (random_range 35 40)",
			"object_set_custom_animation_speed cruiser2 0.01" - the first from its frame 0, the second
			from a random one of its frames 35..39 (random_range's top taken as not reached: the
			engine's rule for it is not read here), 0.27 and 0.3 frames a second: about 220 and 200
			seconds a turn. Earlier, the second cruiser started 20 frames on, a stand-in.
			HALO_H3_MENU_CRUISER_FRAME=n: the second's start frame (tests; a still's);
			HALO_H3_MENU_CRUISER_TIME=s: how long they have flown (a still's: the level's own clock
			otherwise); HALO_H3_MENU_CRUISER_SPEED: a scale of the script's speeds, 1) */
			static float speed = -1.0f, offset, flown;
			static unsigned long offset_started;
			static boolean offset_set;

			if (speed < 0.0f)
			{
				speed = getenv("HALO_H3_MENU_CRUISER_SPEED") ? (float)atof(getenv("HALO_H3_MENU_CRUISER_SPEED")) : 1.0f;
				flown = getenv("HALO_H3_MENU_CRUISER_TIME") ? (float)atof(getenv("HALO_H3_MENU_CRUISER_TIME")) : -1.0f;
			}
			if (!offset_set || offset_started != h3s.started)
			{
				/* (a level's start: the script's random start frame once) */
				offset_set = TRUE;
				offset_started = h3s.started;
				offset = HALO_ENV_TICK("HALO_H3_MENU_CRUISER_FRAME") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_CRUISER_FRAME")) : (float)(35 + (long)(system_milliseconds() % 5));
				platform_log("h3 menu scene: the second cruiser starts at its frame %.0f (the script's random_range 35 40%s)", offset,
					HALO_ENV_TICK("HALO_H3_MENU_CRUISER_FRAME") ? ": set by HALO_H3_MENU_CRUISER_FRAME" : "");
			}
			frame_real = fmodf((flown >= 0.0f ? flown * 1000.0f : (float)(now - h3s.started)) * 0.03f * speed * (m & 1 ? 0.01f : 0.009f) + (m & 1 ? offset : 0.0f),
				(float)(mover->frames[which] - 1));
		}
		fxm_mover_frame[m] = frame_real;
		frame = (long)frame_real;
		frame = frame < 0 ? 0 : frame > mover->frames[which] - 1 ? mover->frames[which] - 1 : frame;
		next = frame + 1 < mover->frames[which] ? frame + 1 : frame;
		blend = frame_real - (float)frame;
		blend = blend < 0.0f ? 0.0f : blend > 1.0f ? 1.0f : blend;
		for (c = 0; c < 4; c++)
			dot += mover->places[which][frame][3 + c] * mover->places[which][next][3 + c];
		for (c = 0; c < 3; c++)
			place[c] = mover->places[which][frame][c] + blend * (mover->places[which][next][c] - mover->places[which][frame][c]);
		for (c = 3; c < 7; c++)
		{
			place[c] = mover->places[which][frame][c] + blend * ((dot < 0.0f ? -1.0f : 1.0f) * mover->places[which][next][c] - mover->places[which][frame][c]);
			length += place[c] * place[c];
		}
		length = length > 0.0f ? 1.0f / sqrtf(length) : 1.0f;
		for (c = 3; c < 7; c++)
			place[c] *= length;
		/* (the banshees' root is the world's: their animations are made in the camera tracks' own space - a
		pair wing to wing past the camera -, whatever their placements, and they have no parent. The digging
		cruisers are children of the sky at its "ark" marker (h3_level.c): their root is counted
		from the marker in the marker's axes - they circle the Ark 1500..1750 units out at about the
		cliff's height (the 360's capture: a cruiser at the horizon, its beam's foot 13 degrees under it),
		not the camera 300 units up, as earlier versions had them. HALO_H3_MENU_MOVERS_RELATIVE=0 / 1: none / all
		from their placements) */
		{
			boolean held = h3s_held[m].set && !(HALO_ENV_TICK("HALO_H3_MENU_MOVERS_RELATIVE") && !relative);
			float const *basis = h3s_held[m].basis;
			float local[3];
			int a;

			if (held)
			{
				position.x = mover->place.x + place[0] * basis[0] + place[1] * basis[3] + place[2] * basis[6];
				position.y = mover->place.y + place[0] * basis[1] + place[1] * basis[4] + place[2] * basis[7];
				position.z = mover->place.z + place[0] * basis[2] + place[1] * basis[5] + place[2] * basis[8];
			}
			else
			{
				position.x = (relative ? mover->place.x : 0.0f) + place[0];
				position.y = (relative ? mover->place.y : 0.0f) + place[1];
				position.z = (relative ? mover->place.z : 0.0f) + place[2];
			}
			quaternion_turn(place + 3, forward_axis, local);
			/* (a banshee's root at rest faces back along x - each track's first frames, standing: -1 0 0 -,
			and it flies the other way: its nose is the root's -x. The cruisers' is +x, as they fly) */
			if (mover->with_camera)
				local[0] = -local[0], local[1] = -local[1], local[2] = -local[2];
			for (a = 0; a < 3; a++)
				turned[a] = held ? local[0] * basis[a] + local[1] * basis[3 + a] + local[2] * basis[6 + a] : local[a];
			forward.i = turned[0], forward.j = turned[1], forward.k = turned[2];
			quaternion_turn(place + 3, up_axis, local);
			for (a = 0; a < 3; a++)
				turned[a] = held ? local[0] * basis[a] + local[1] * basis[3 + a] + local[2] * basis[6 + a] : local[a];
			up.i = turned[0], up.j = turned[1], up.k = turned[2];
		}
		object_set_position(mover->object_index, &position, &forward, &up);
		if (log_now)
			platform_log("h3 menu scene: mover %ld (%s) frame %ld of %d at %.1f %.1f %.1f forward %.2f %.2f %.2f", m, mover->animations[which], frame,
				(int)mover->frames[which], position.x, position.y, position.z, forward.i, forward.j, forward.k);
	}
}

/* ---------- private code: the explosions */

static void flashes_update(unsigned long now)
{
	long count = h3_level_menu_flash_count(), i;
	float seconds = HALO_ENV_TICK("HALO_H3_EXPLOSION_TIME") ? (float)atof(HALO_ENV_TICK("HALO_H3_EXPLOSION_TIME")) : (float)(now - h3s.started) * 0.001f;

	if ((long)(now - h3s.flash_at) < H3S_FLASH_MS)
		return;
	h3s.flash_at = now;
	for (i = 0; i < count && i < (long)NUMBEROF(h3s.flash_tags); i++)
	{
		struct bitmap_group *group;
		struct bitmap_data *bitmap;
		unsigned char *bytes = NULL;
		unsigned long size = 0, width = 0, height = 0;
		unsigned short format = 0;
		float brightest = 0.0f;
		boolean fresh;
		void *pixels;

		if (h3s.flash_tags[i] == NONE)
		{
			h3s.flash_tags[i] = tag_loaded(BITMAP_GROUP_TAG, h3_level_menu_flash_path(i));
			if (h3s.flash_tags[i] == NONE)
			{
				h3s.flash_tags[i] = NONE - 1;
				platform_log("h3 menu scene: %s is not in the level (no flash)", h3_level_menu_flash_path(i));
			}
		}
		/* (a tag's index is a datum's: negative as a long) */
		if (h3s.flash_tags[i] == NONE - 1)
			continue;
		group = bitmap_group_get(h3s.flash_tags[i]);
		if (!group || group->bitmaps.count < 1)
		{
			if (scene_log())
				platform_log("h3 menu scene: %s: no bitmap in its tag", h3_level_menu_flash_path(i));
			h3s.flash_tags[i] = NONE - 1;
			continue;
		}
		bitmap = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
		/* (a level's map is the texture cache's: its texels in the cache's memory while it is
		loaded, and the renderer makes its texture again when that memory is written. Not loaded
		- not drawn yet, or let go -: made when it is; and made anew every H3S_FLASH_AGAIN_MS,
		since the cache reads the make's black map over it whenever it loads the map again) */
		pixels = bitmap->cache_block_index != NONE && bitmap->base_address ? xbox_pointer(bitmap->base_address) : NULL;
		if (!pixels)
		{
			static unsigned long logged;

			if (scene_log() && (long)(now - logged) > 5000)
			{
				logged = now;
				platform_log("h3 menu scene: %s is not loaded (not drawn)", h3_level_menu_flash_path(i));
			}
			h3s.flash_textures[i] = NULL;
			continue;
		}
		fresh = h3s.flash_textures[i] != pixels || (long)(now - h3s.flash_made_at[i]) > H3S_FLASH_AGAIN_MS;
		if (!h3_level_menu_flash_bytes(i, seconds, fresh, &bytes, &size, &width, &height, &format, &brightest) || !bytes)
			continue;
		if ((unsigned long)bitmap->width != width || (unsigned long)bitmap->height != height || (unsigned short)bitmap->format != format ||
			size > (unsigned long)bitmap->pixels_size)
		{
			static boolean logged;

			if (!logged)
				platform_log("h3 menu scene: %s: the level's map is %dx%d format %d (%ld bytes), the flash's %lux%lu format %d (%lu): not made",
					h3_level_menu_flash_path(i), (int)bitmap->width, (int)bitmap->height, (int)bitmap->format, (long)bitmap->pixels_size, width,
					height, (int)format, size);
			logged = TRUE;
			free(bytes);
			continue;
		}
		memcpy(pixels, bytes, size);
		h3s.flash_textures[i] = pixels;
		h3s.flash_made_at[i] = now;
		free(bytes);
		if (scene_log())
			platform_log("h3 menu scene: %s made at %.2f s: brightest %.2f", h3_level_menu_flash_path(i), seconds, brightest);
	}
}

/* ---------- public code */

/* the storm turned. Its machine's "device:position" animation turns its three rings about its axis, the
same way: in the animation's 39 steps the outer ring once, the middle one three times, the inner eight
(read: h3s_storm). The machine's position runs at its tag's 0.00125 a second (mach 0x104, the rate
h3_level.c's gears take), 800 seconds a cycle: the outer ring 0.45 degrees a second, the middle 1.35,
the inner 3.6. Each ring's vertices are turned by its own node's turns (storm_rings_show).
Where the made model is not there to write (HALO_H3_MENU_STORM_RINGS=0: so), the older way: this
port's prop is one rigid object, and the whole storm is turned as one ring - the outer
(HALO_H3_MENU_STORM_RING: 1 inner, 2 middle, 3 outer). HALO_H3_MENU_STORM_TURN=0: still;
HALO_H3_MENU_STORM_CYCLE: seconds a cycle; HALO_H3_MENU_STORM_AT=s: the turn held as s seconds in (tests) */
static void storm_update(unsigned long now)
{
	static real_vector3d forward0, up0;
	static real_point3d place;
	static unsigned long started;
	static int logged;
	struct object_datum *object;
	float cycle = HALO_ENV_TICK("HALO_H3_MENU_STORM_CYCLE") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_STORM_CYCLE")) : 800.0f, turns, angle, c, sn;
	int ring = HALO_ENV_TICK("HALO_H3_MENU_STORM_RING") ? atoi(HALO_ENV_TICK("HALO_H3_MENU_STORM_RING")) : 3;
	real_vector3d side, forward;

	if (h3s_storm.frames < 2 || (HALO_ENV_TICK("HALO_H3_MENU_STORM_TURN") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_STORM_TURN"))) || cycle <= 0.0f)
		return;
	if (h3s_storm.object_index == NONE)
	{
		struct object_iterator iterator;

		/* (the storm's prop: the big object at the machine's placement, read on the retail disc) */
		object_iterator_new(&iterator, _object_mask_all, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			float dx = object->object.position.x - h3s_storm_place[0], dy = object->object.position.y - h3s_storm_place[1],
				dz = object->object.position.z - h3s_storm_place[2];

			if (dx * dx + dy * dy + dz * dz < 1.0f && object->object.bounding_sphere_radius > 400.0f && object->object.parent_object_index == NONE)
			{
				h3s_storm.object_index = iterator.index;
				forward0 = object->object.forward, up0 = object->object.up, place = object->object.position;
				started = now;
				platform_log("h3 menu scene: the storm is object %lx, radius %.0f, forward %.2f %.2f %.2f up %.2f %.2f %.2f", (unsigned long)iterator.index,
					object->object.bounding_sphere_radius, forward0.i, forward0.j, forward0.k, up0.i, up0.j, up0.k);
				break;
			}
		}
		if (h3s_storm.object_index == NONE)
		{
			if (!logged++)
				platform_log("h3 menu scene: the storm's object not found (not turned)");
			return;
		}
	}
	if (!(object = object_try_and_get(h3s_storm.object_index)))
	{
		h3s_storm.object_index = NONE;
		return;
	}
	/* (each ring's turns a cycle, from the animation's own frames: its angle's steps summed) */
	{
		short f, node, wanted = (short)(ring >= 1 && ring < h3s_storm.nodes ? ring : h3s_storm.nodes - 1);
		float seconds = HALO_ENV_TICK("HALO_H3_MENU_STORM_AT") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_STORM_AT")) : (float)(now - started) * 0.001f;
		float angles[H3S_STORM_NODES] = { 0.0f };

		turns = 0.0f;
		for (node = 0; node < h3s_storm.nodes && node < H3S_STORM_NODES; node++)
		{
			float total = 0.0f;

			for (f = 1; f < h3s_storm.frames; f++)
			{
				float const *a = h3s_storm.rotation[f - 1][node], *b = h3s_storm.rotation[f][node];
				/* (the step's angle about z: of b times a's conjugate) */
				float z = b[2] * a[3] - b[3] * a[2], w = b[3] * a[3] + b[2] * a[2], step = 2.0f * atan2f(z, w);

				if (step > 3.14159265f)
					step -= 6.2831853f;
				if (step < -3.14159265f)
					step += 6.2831853f;
				total += step;
			}
			angles[node] = fmodf(total * seconds / cycle, 6.2831853f);
			if (node == wanted)
				turns = total / 6.2831853f;
		}
		angle = 6.2831853f * turns * seconds / cycle;
		if (storm_rings_show(angles))
		{
			storm_parts_order(&place);
			if (scene_log() && logged < 6 && (now - started) / 4000 >= (unsigned long)logged)
			{
				logged++;
				platform_log("h3 menu scene: the storm's rings turned %.2f / %.2f / %.2f degrees (inner, middle, outer; a cycle %.0f s)", angles[1] * 57.29578f,
					angles[2] * 57.29578f, angles[3] * 57.29578f, cycle);
			}
			return;
		}
	}
	c = cosf(angle), sn = sinf(angle);
	/* (its forward turned about its up: forward cos + (up x forward) sin) */
	side.i = up0.j * forward0.k - up0.k * forward0.j;
	side.j = up0.k * forward0.i - up0.i * forward0.k;
	side.k = up0.i * forward0.j - up0.j * forward0.i;
	forward.i = forward0.i * c + side.i * sn, forward.j = forward0.j * c + side.j * sn, forward.k = forward0.k * c + side.k * sn;
	object_set_position(h3s_storm.object_index, &place, &forward, &up0);
	if (scene_log() && logged < 6 && (now - started) / 4000 >= (unsigned long)logged)
	{
		logged++;
		platform_log("h3 menu scene: the storm turned %.2f degrees (%.2f turns a cycle of %.0f s)", angle * 57.29578f, turns, cycle);
	}
}

void h3_menu_scene_update(void)
{
	unsigned long now = system_milliseconds();
	static int setting = -1;

	if (setting < 0)
		setting = !(getenv("HALO_H3_MENU_SCENE") && !atoi(getenv("HALO_H3_MENU_SCENE")));
	if (!setting || !h3_menu_scene())
		return;
	if (!h3s.read)
		return;
	movers_find();
	movers_update(now);
	storm_update(now);
	flashes_update(now);
	/* (tests: HALO_H3_MENU_TRACK_FILE=path - the camera's track and frame written there ten times a
	second, for a capture script to name its shots by) */
	if (HALO_ENV_TICK("HALO_H3_MENU_TRACK_FILE"))
	{
		static unsigned long written;

		if (now - written >= 100)
		{
			float frame = 0.0f;
			short track = h3_menu_camera_track(&frame);
			FILE *f = fopen(HALO_ENV_TICK("HALO_H3_MENU_TRACK_FILE"), "w");

			written = now;
			if (f)
			{
				fprintf(f, "%d %04d\n", (int)track, (int)frame);
				fclose(f);
			}
		}
	}
}

/* ---------- the storm's lightning and the cruisers' digging beams

The menu's storm (objects\skies\storm\storm_main_menu) throws lightning - its effect
lightning_bolt_random_main_menu, one particle system of objects\skies\storm\fx\lightning, with the
sound sound\levels\main_menu\lightning - and the two digging cruisers burn the plain with
objects\vehicles\cov_cruiser\fx\digging_beam. This engine plays neither kind of effect (Halo 3's
effe / prt3 / beam tags). STAND-INs, drawn over the finished frame before the interface, while the
main menu's camera tracks play (not in a lobby: nothing is hidden behind what is near - the bolts
and beams are far off, over the plain):

- a bolt: every HALO_H3_MENU_LIGHTNING_MIN..MAX seconds (1.5..6), from the storm's cloud to the
  plain at a random place round the storm's middle (the machine's placement; 500..2400 units
  out and at least 700 along x from the cliff, 180..320 up to 250 down), a jagged line of a dozen pieces with a fork, flickering for a third
  of a second; the game's own lightning sound with it (h3_sound.c carries it).
- a beam: from each digging cruiser (the movers' objects) straight down to the plain, a core
  and a glow where it lands, wavering.

Nothing of their look is read from the tags (the bolt's bitmap, the beam's energy_braids, their
colours and timings): stated. HALO_H3_MENU_LIGHTNING=0, HALO_H3_MENU_BEAM=0: none.
HALO_H3_MENU_LIGHTNING_HOLD=1: a bolt always (stills). */

void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);
extern struct render_globals render;

enum { H3S_BOLTS = 3, H3S_BOLT_POINTS = 14, H3S_GLOW = 64 };

struct h3s_bolt
{
	unsigned long start, length;
	real_point3d points[H3S_BOLT_POINTS], fork[5];
	float width;
	short stroke;                /* (which of the bitmap's four) */
};

static struct
{
	struct bitmap_data *glow, *line;
	/* (the storm's own lightning: objects\skies\storm\fx\bitmaps\lightning - four strokes side by side) */
	struct bitmap_data *bolt_map;
	unsigned char *bolt_pixels;
	long bolt_width, bolt_height;
	unsigned long next;
	unsigned long seed;
	struct h3s_bolt bolts[H3S_BOLTS];
	real_point3d storm;
	boolean storm_known;
} h3s_sky;

static float sky_random(void)
{
	h3s_sky.seed = h3s_sky.seed * 1664525UL + 1013904223UL;
	return (float)((h3s_sky.seed >> 8) & 0xFFFF) / 65535.0f;
}

static struct bitmap_data *sky_texture(long width, long height, unsigned char const *bgra)
{
	struct bitmap_data *bitmap = malloc(sizeof(*bitmap));
	boolean made;
	void *staged = NULL;

	if (!bitmap)
		return NULL;
	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = BITMAP_GROUP_TAG;
	bitmap->width = (short)width;
	bitmap->height = (short)height;
	bitmap->depth = 1;
	bitmap->format = 11;
	bitmap->flags = FLAG(0);
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	/* (the pixels by an address a 32-bit field holds while they upload: a
	copy in the mode's heap where they lie outside it, h2_heap.h) */
	bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(bgra, (size_t)width * height * 4, &staged);
	platform_contiguous_side_begin();
	made = rasterizer_bitmap_new(bitmap) && bitmap->hardware_format;
	if (made)
		rasterizer_bitmap_changed(bitmap);
	platform_contiguous_side_end();
	bitmap->base_address = XBOX_NULL;
	if (staged)
		h2_heap_free(staged);
	if (!made)
	{
		free(bitmap);
		return NULL;
	}
	return bitmap;
}

static void sky_textures_make(void)
{
	static unsigned char glow[4 * H3S_GLOW * H3S_GLOW], line[4 * 16 * 4];
	long x, y;

	if (h3s_sky.glow)
		return;
	for (y = 0; y < H3S_GLOW; y++)
		for (x = 0; x < H3S_GLOW; x++)
		{
			float dx = ((float)x + 0.5f) / H3S_GLOW * 2.0f - 1.0f, dy = ((float)y + 0.5f) / H3S_GLOW * 2.0f - 1.0f;
			float d = sqrtf(dx * dx + dy * dy), v = d >= 1.0f ? 0.0f : (1.0f - d) * (1.0f - d);
			unsigned char *t = glow + 4 * (y * H3S_GLOW + x);

			t[0] = t[1] = t[2] = (unsigned char)(v * 255.0f);
			t[3] = 255;
		}
	/* (a line's profile across: soft edges, a bright middle) */
	for (y = 0; y < 4; y++)
		for (x = 0; x < 16; x++)
		{
			float d = fabsf(((float)x + 0.5f) / 16.0f * 2.0f - 1.0f), v = d >= 1.0f ? 0.0f : (1.0f - d) * (1.0f - d);
			unsigned char *t = line + 4 * (y * 16 + x);

			t[0] = t[1] = t[2] = (unsigned char)(v * 255.0f);
			t[3] = 255;
		}
	/* (each from a copy in the heap: the bitmap's pixel field is an Xbox
	address, which the program's own data has none of on 64-bit) */
	h3s_sky.glow = h3s_sky.line = NULL;
	{
		unsigned char *copy = malloc(sizeof(glow) > sizeof(line) ? sizeof(glow) : sizeof(line));

		if (copy)
		{
			memcpy(copy, glow, sizeof(glow));
			h3s_sky.glow = sky_texture(H3S_GLOW, H3S_GLOW, copy);
			memcpy(copy, line, sizeof(line));
			h3s_sky.line = sky_texture(16, 4, copy);
			free(copy);
		}
	}
	/* (the lightning's bitmap: its light times its alpha, added) */
	if (h3s_bolt_read && h3s_bolt_read_width >= 4 && h3s_bolt_read_height >= 4 && h3s_bolt_read_width <= 1024 && h3s_bolt_read_height <= 1024)
	{
		unsigned long n = h3s_bolt_read_width * h3s_bolt_read_height, i;

		for (i = 0; i < n; i++)
		{
			unsigned char *t = h3s_bolt_read + 4 * i, r = t[0];
			unsigned a = t[3];

			t[0] = (unsigned char)(t[2] * a / 255), t[1] = (unsigned char)(t[1] * a / 255), t[2] = (unsigned char)(r * a / 255), t[3] = 255;
		}
		h3s_sky.bolt_map = sky_texture((long)h3s_bolt_read_width, (long)h3s_bolt_read_height, h3s_bolt_read);
	}
}

/* a world point on the screen (FALSE: behind the camera) */
static boolean sky_project(real_point3d const *world, float *x, float *y)
{
	real_point3d view;
	float inverse, sx, sy;

	if (!render.frustum.projection_valid)
		return FALSE;
	matrix4x3_transform_point(&render.frustum.world_to_view, world, &view);
	if (view.z > -1.0f)
		return FALSE;
	inverse = -1.0f / view.z;
	sx = (render.frustum.projection_matrix[0][0] * view.x + render.frustum.projection_matrix[2][0] * view.z) * inverse;
	sy = -(render.frustum.projection_matrix[1][1] * view.y + render.frustum.projection_matrix[2][1] * view.z) * inverse;
	*x = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0) * (sx + 1.0f) * 0.5f;
	*y = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0) * (sy + 1.0f) * 0.5f;
	return TRUE;
}

/* whether what is near the camera - the cliff, the tether's wreck: the level's own collision,
within 80 units - stands before a far point (these are drawn over the finished frame) */
static boolean sky_hidden(real_point3d const *world)
{
	struct collision_result collision;
	real_point3d from = render.camera.position;
	real_vector3d to;
	float length;

	to.i = world->x - from.x;
	to.j = world->y - from.y;
	to.k = world->z - from.z;
	length = sqrtf(to.i * to.i + to.j * to.j + to.k * to.k);
	if (length > 80.0f)
	{
		to.i *= 80.0f / length;
		to.j *= 80.0f / length;
		to.k *= 80.0f / length;
	}
	return collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), &from, &to, NONE,
		&collision);
}

static void sky_quad(struct bitmap_data *bitmap, float const *xs, float const *ys, pixel32 color)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	short k;

	for (k = 0; k < 4; k++)
	{
		vertices[k].position.x = xs[k];
		vertices[k].position.y = ys[k];
		vertices[k].texture_coordinates.x = k == 1 || k == 2 ? 1.0f : 0.0f;
		vertices[k].texture_coordinates.y = k >= 2 ? 1.0f : 0.0f;
		vertices[k].color = color;
	}
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = 3; /* (added) */
	parameters.map[0] = bitmap;
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

static pixel32 sky_color(float r, float g, float b, float strength)
{
	float c[3] = { r * strength, g * strength, b * strength };
	pixel32 out = 0xFF;
	int k;

	for (k = 0; k < 3; k++)
		out = (out << 8) | (pixel32)((c[k] < 0.0f ? 0.0f : c[k] > 1.0f ? 1.0f : c[k]) * 255.0f + 0.5f);
	return out;
}

/* a line between two world points, width pixels wide at each end */
static void sky_line(real_point3d const *a, real_point3d const *b, float width_a, float width_b, pixel32 color)
{
	float ax, ay, bx, by, nx, ny, length, xs[4], ys[4];

	if (!h3s_sky.line || !sky_project(a, &ax, &ay) || !sky_project(b, &bx, &by) || sky_hidden(a) || sky_hidden(b))
		return;
	nx = -(by - ay);
	ny = bx - ax;
	length = sqrtf(nx * nx + ny * ny);
	if (length < 0.01f || length > 4000.0f)
		return;
	nx /= length;
	ny /= length;
	/* (wound as the interface's quads are - left top, right top, right bottom, left bottom on the
	screen: the other way round is culled) */
	xs[0] = ax + nx * width_a, ys[0] = ay + ny * width_a;
	xs[1] = ax - nx * width_a, ys[1] = ay - ny * width_a;
	xs[2] = bx - nx * width_b, ys[2] = by - ny * width_b;
	xs[3] = bx + nx * width_b, ys[3] = by + ny * width_b;
	sky_quad(h3s_sky.line, xs, ys, color);
}

static void sky_glow(real_point3d const *at, float radius, pixel32 color)
{
	float x, y, xs[4], ys[4];

	if (!h3s_sky.glow || !sky_project(at, &x, &y) || sky_hidden(at))
		return;
	xs[0] = xs[3] = x - radius;
	xs[1] = xs[2] = x + radius;
	ys[0] = ys[1] = y - radius;
	ys[2] = ys[3] = y + radius;
	sky_quad(h3s_sky.glow, xs, ys, color);
}

static void bolt_new(struct h3s_bolt *bolt, unsigned long now)
{
	float angle = sky_random() * 6.2831853f, reach = 500.0f + 1900.0f * sky_random();
	float top = 180.0f + 140.0f * sky_random(), bottom = -250.0f, wander = 0.035f * (top - bottom);
	float x = h3s_sky.storm.x + reach * cosf(angle), y = h3s_sky.storm.y + reach * sinf(angle), fx, fy;
	short k, from;
	long tag;

	/* (in front of the camera rather than behind it: the storm lies along +x from the cliff) */
	if (x < 700.0f)
		x = 700.0f + 1500.0f * sky_random();
	bolt->start = now;
	bolt->length = 220 + (unsigned long)(260.0f * sky_random());
	bolt->width = 1.2f + 1.3f * sky_random();
	bolt->stroke = (short)(sky_random() * 3.999f);
	for (k = 0; k < H3S_BOLT_POINTS; k++)
	{
		float t = (float)k / (float)(H3S_BOLT_POINTS - 1);

		bolt->points[k].x = x + (k ? wander * (sky_random() - 0.5f) * 2.0f : 0.0f);
		bolt->points[k].y = y + (k ? wander * (sky_random() - 0.5f) * 2.0f : 0.0f);
		bolt->points[k].z = top + (bottom - top) * t;
		x = bolt->points[k].x;
		y = bolt->points[k].y;
	}
	from = (short)(3 + (short)(sky_random() * 5.0f));
	fx = bolt->points[from].x;
	fy = bolt->points[from].y;
	for (k = 0; k < 5; k++)
	{
		bolt->fork[k].x = fx;
		bolt->fork[k].y = fy;
		bolt->fork[k].z = bolt->points[from].z - (float)k * 0.045f * (top - bottom);
		fx += wander * (0.6f + sky_random());
		fy += wander * (sky_random() - 0.3f) * 2.0f;
	}
	if ((tag = tag_loaded(SOUND_DEFINITION_TAG, H3_MENU_SOUND_LIGHTNING)) != NONE &&
		!(getenv("HALO_H3_MENU_LIGHTNING_SOUND") && !atoi(getenv("HALO_H3_MENU_LIGHTNING_SOUND"))))
	{
		scripted_sound_new(tag, NONE, getenv("HALO_H3_MENU_LIGHTNING_GAIN") ? (float)atof(getenv("HALO_H3_MENU_LIGHTNING_GAIN")) : 0.6f);
	}
	if (scene_log())
		platform_log("h3 menu scene: lightning at %.0f %.0f, %.0f down to %.0f, %lu ms", bolt->points[0].x, bolt->points[0].y, top, bottom, bolt->length);
}

/* the two effects from Halo 3's own tags (HALO_H3_MENU_FX_TAGS=0, or a tag not read: the stand-ins below) */
#include "h3_menu_effects.inc"

static int h3s_draw_lightning = -1, h3s_draw_beam;

/* whether the lightning and the beams are drawn now: the scene on and read, a main menu's camera track playing */
static boolean scene_draw_wanted(void)
{
	float frame;

	if (h3s_draw_lightning < 0)
	{
		h3s_draw_lightning = !(getenv("HALO_H3_MENU_LIGHTNING") && !atoi(getenv("HALO_H3_MENU_LIGHTNING")));
		h3s_draw_beam = !(getenv("HALO_H3_MENU_BEAM") && !atoi(getenv("HALO_H3_MENU_BEAM")));
	}
	if (HALO_ENV_TICK("HALO_H3_MENU_SCENE") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_SCENE")))
		return FALSE;
	return h3s.read && h3_menu_scene() && h3_menu_camera_track(&frame) != NONE;
}

/* (h3_frame.c, before Halo 3's frame pass - as the lobbies' characters are) the two effects from
their tags, into the frame's light. HALO_H3_MENU_FX_FRAME=0: over the finished frame instead
(h3_menu_scene_draw, as the stand-ins are - and as they are when this is not called) */
void h3_menu_scene_effects_draw(void)
{
	static int setting = -1;

	if (setting < 0)
		setting = !(getenv("HALO_H3_MENU_FX_FRAME") && !atoi(getenv("HALO_H3_MENU_FX_FRAME")));
	fxm.frame_drew = FALSE;
	fxm.hooked = setting != 0;
	if (!setting || !(fxm.lightning.read || fxm.digging.read) || !render.frustum.projection_valid || !scene_draw_wanted())
		return;
	fxm.in_frame = TRUE;
	if (!h3s_sky.storm_known)
	{
		/* (the storm machine's placement, read on the retail disc) */
		h3s_sky.storm.x = 500.0f, h3s_sky.storm.y = -49.7f, h3s_sky.storm.z = -122.2f;
		h3s_sky.storm_known = TRUE;
	}
	fxm.frame_ms = system_milliseconds();
	/* (the plain's haze. The older way drew what the pass's haze took of the effects' light again over the
	finished frame - after the screen effect, so cyan-white where the menu is blue, and without bloom. Now the
	frame is kept as it stands here, and the pass adds what the effects add to it AFTER its haze and before
	everything else of its (exposure, bloom, tone curve, screen effect): the effects stand before the haze, their
	render methods' fog being off (read), and are otherwise the frame's light like any other.
	HALO_H3_MENU_FX_HAZE: 2 this (default), 0 the older second drawing, 1 the first way, under the haze) */
	{
		static int haze = -1;

		if (haze < 0)
			haze = getenv("HALO_H3_MENU_FX_HAZE") ? atoi(getenv("HALO_H3_MENU_FX_HAZE")) : 2;
		fxm.kept = haze == 2 && h3_frame_keep_before_effects();
	}
	fxm_draw(fxm.frame_ms, h3s_draw_lightning != 0, h3s_draw_beam != 0, &fxm.frame_lightning, &fxm.frame_beam);
	fxm.frame_drew = TRUE;
}

void h3_menu_scene_draw(void)
{
	boolean tags_lightning = FALSE, tags_beam = FALSE;
	static int lightning = -1, beam = -1, hold;
	static float least, most;
	unsigned long now = system_milliseconds();
	float frame;
	short k, n;

	if (lightning < 0)
	{
		lightning = !(getenv("HALO_H3_MENU_LIGHTNING") && !atoi(getenv("HALO_H3_MENU_LIGHTNING")));
		beam = !(getenv("HALO_H3_MENU_BEAM") && !atoi(getenv("HALO_H3_MENU_BEAM")));
		hold = getenv("HALO_H3_MENU_LIGHTNING_HOLD") && atoi(getenv("HALO_H3_MENU_LIGHTNING_HOLD"));
		least = getenv("HALO_H3_MENU_LIGHTNING_MIN") ? (float)atof(getenv("HALO_H3_MENU_LIGHTNING_MIN")) : 1.5f;
		most = getenv("HALO_H3_MENU_LIGHTNING_MAX") ? (float)atof(getenv("HALO_H3_MENU_LIGHTNING_MAX")) : 6.0f;
		h3s_sky.seed = now | 1;
	}
	if (HALO_ENV_TICK("HALO_H3_MENU_SCENE") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_SCENE")))
		return;
	if (!h3s.read || !h3_menu_scene() || h3_menu_camera_track(&frame) == NONE)
		return;
	sky_textures_make();
	if (!h3s_sky.storm_known)
	{
		/* (the storm machine's placement, read on the retail disc) */
		h3s_sky.storm.x = 500.0f, h3s_sky.storm.y = -49.7f, h3s_sky.storm.z = -122.2f;
		h3s_sky.storm_known = TRUE;
	}
	/* (the effects from their tags: drawn already this frame, into its light - else here) */
	if (fxm.frame_drew)
	{
		tags_lightning = fxm.frame_lightning, tags_beam = fxm.frame_beam;
		/* (what the pass's haze over the plain took of their light, again - the same moment: nothing moves,
		nothing new is emitted) */
		if (fxm.before_haze && !fxm.kept && h3_frame_sky_ground_on())
		{
			boolean again_lightning, again_beam;

			fxm.over_haze = TRUE;
			fxm.shown_exposure = h3_frame_shown_exposure();
			fxm_draw(fxm.frame_ms, tags_lightning, tags_beam, &again_lightning, &again_beam);
			fxm.over_haze = FALSE;
		}
	}
	else if (!fxm.hooked)
		fxm_draw(now, lightning != 0, beam != 0, &tags_lightning, &tags_beam);
	else
		tags_lightning = fxm.lightning.read, tags_beam = fxm.digging.read;
	fxm.frame_drew = FALSE;
	if (lightning && !tags_lightning)
	{
		if (!h3s_sky.next)
			h3s_sky.next = now + 800;
		if ((long)(now - h3s_sky.next) >= 0 || hold)
		{
			for (k = 0; k < H3S_BOLTS; k++)
			{
				if (!h3s_sky.bolts[k].length || now - h3s_sky.bolts[k].start > h3s_sky.bolts[k].length)
				{
					if (!hold || !h3s_sky.bolts[k].length)
						bolt_new(&h3s_sky.bolts[k], now);
					else
						h3s_sky.bolts[k].start = now;
					break;
				}
			}
			h3s_sky.next = now + (unsigned long)(1000.0f * (least + (most - least) * sky_random()));
		}
		for (k = 0; k < H3S_BOLTS; k++)
		{
			struct h3s_bolt const *bolt = &h3s_sky.bolts[k];
			float t, strength;
			pixel32 core, halo;

			if (!bolt->length || now - bolt->start > bolt->length)
				continue;
			t = (float)(now - bolt->start) / (float)bolt->length;
			/* (two strokes and a fade) */
			strength = hold ? 1.0f : t < 0.15f ? 1.0f : t < 0.3f ? 0.35f : t < 0.45f ? 0.9f : (1.0f - t) / 0.55f * 0.7f;
			core = sky_color(0.80f, 0.88f, 1.0f, strength);
			halo = sky_color(0.25f, 0.38f, 0.75f, strength * 0.6f);
			/* (the bolt as the storm's own particle draws it: one of its bitmap's four strokes, a quarter as
			wide as it is tall, upright between the cloud and the plain, facing the camera, added - with a
			soft glow at its head. Its place, height, length and strokes are still this file's STAND-INs:
			the particle system's own values are not read. HALO_H3_MENU_LIGHTNING_DRAWN=1: the older lines) */
			if (h3s_sky.bolt_map && !(HALO_ENV_TICK("HALO_H3_MENU_LIGHTNING_DRAWN") && atoi(HALO_ENV_TICK("HALO_H3_MENU_LIGHTNING_DRAWN"))))
			{
				real_point3d const *top = &bolt->points[0], *bottom = &bolt->points[H3S_BOLT_POINTS - 1];
				float ax, ay, bx, by, nx, ny, length, half, xs[4], ys[4], u0 = 0.25f * (float)bolt->stroke;
				struct dynamic_screen_vertex vertices[4];
				struct rasterizer_dynamic_screen_geometry_parameters parameters;
				float gain = HALO_ENV_TICK("HALO_H3_MENU_LIGHTNING_LIGHT") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_LIGHTNING_LIGHT")) : 0.8f;
				pixel32 tint = sky_color(0.62f, 0.76f, 1.0f, strength * gain);

				if (!sky_project(top, &ax, &ay) || !sky_project(bottom, &bx, &by) || sky_hidden(top))
					continue;
				nx = -(by - ay), ny = bx - ax;
				length = sqrtf(nx * nx + ny * ny);
				if (length < 4.0f || length > 4000.0f)
					continue;
				nx /= length, ny /= length;
				half = 0.125f * length;
				xs[0] = ax + nx * half, ys[0] = ay + ny * half;
				xs[1] = ax - nx * half, ys[1] = ay - ny * half;
				xs[2] = bx - nx * half, ys[2] = by - ny * half;
				xs[3] = bx + nx * half, ys[3] = by + ny * half;
				for (n = 0; n < 4; n++)
				{
					vertices[n].position.x = xs[n];
					vertices[n].position.y = ys[n];
					vertices[n].texture_coordinates.x = u0 + (n == 1 || n == 2 ? 0.25f : 0.0f);
					vertices[n].texture_coordinates.y = n >= 2 ? 1.0f : 0.0f;
					vertices[n].color = tint;
				}
				csmemset(&parameters, 0, sizeof(parameters));
				parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
				parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
				parameters.framebuffer_blend_function = 3;
				parameters.map[0] = h3s_sky.bolt_map;
				rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
				sky_glow(top, 30.0f, sky_color(0.22f, 0.32f, 0.65f, strength * 0.3f));
				continue;
			}
			for (n = 0; n + 1 < H3S_BOLT_POINTS; n++)
			{
				sky_line(&bolt->points[n], &bolt->points[n + 1], bolt->width * 4.0f, bolt->width * 4.0f, halo);
				sky_line(&bolt->points[n], &bolt->points[n + 1], bolt->width, bolt->width, core);
			}
			for (n = 0; n + 1 < 5; n++)
				sky_line(&bolt->fork[n], &bolt->fork[n + 1], bolt->width * 0.7f, bolt->width * 0.5f, core);
			sky_glow(&bolt->points[0], 34.0f, sky_color(0.30f, 0.40f, 0.75f, strength * 0.35f));
			sky_glow(&bolt->points[H3S_BOLT_POINTS - 1], 12.0f, sky_color(0.6f, 0.7f, 1.0f, strength * 0.7f));
		}
	}
	if (beam && !tags_beam)
	{
		short m;

		for (m = 0; m < H3S_MOVERS; m++)
		{
			struct h3s_mover const *mover = &h3s.movers[m];
			struct object_datum *object;
			real_point3d top, bottom, middle;
			float waver = 0.85f + 0.15f * sinf((float)now * 0.021f + (float)m * 1.7f) * sinf((float)now * 0.0043f);
			float width = HALO_ENV_TICK("HALO_H3_MENU_BEAM_WIDTH") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_BEAM_WIDTH")) : 1.3f;
			/* (fainter and thinner than the older lines, by the 360's captures - a pale thread and a small flare; a STAND-IN
			still: the digging beam's own beam and particle tags are not read. HALO_H3_MENU_BEAM_LIGHT, 0.55) */
			float light = HALO_ENV_TICK("HALO_H3_MENU_BEAM_LIGHT") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_BEAM_LIGHT")) : 0.55f;

			if (mover->with_camera || mover->object_index == NONE || !(object = object_try_and_get(mover->object_index)))
				continue;
			top = object->object.position;
			top.z -= 30.0f;
			bottom = top;
			bottom.z = -265.0f;
			middle = top;
			middle.z = 0.5f * (top.z + bottom.z);
			{
				short piece;

				for (piece = 0; piece < 8; piece++)
				{
					real_point3d a = top, b = top;
					float ta = (float)piece / 8.0f, tb = (float)(piece + 1) / 8.0f;

					a.z = top.z + (bottom.z - top.z) * ta;
					b.z = top.z + (bottom.z - top.z) * tb;
					sky_line(&a, &b, width * (3.5f + 1.5f * ta), width * (3.5f + 1.5f * tb), sky_color(0.25f, 0.40f, 0.85f, 0.55f * waver * light));
					sky_line(&a, &b, width * (0.8f + 0.6f * ta), width * (0.8f + 0.6f * tb), sky_color(0.85f, 0.92f, 1.0f, waver * light));
				}
			}
			sky_glow(&bottom, 34.0f * waver, sky_color(0.55f, 0.70f, 1.0f, 0.9f * waver * light));
			sky_glow(&bottom, 10.0f, sky_color(1.0f, 1.0f, 1.0f, waver * light));
			(void)middle;
		}
	}
}


#endif
