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
220.8 -250, cruiser1 and cruiser2 464.8 136.7 -280: read on the owner's disc; h3_level.c makes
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
#include "bitmaps/bitmap_group.h"
#include "math/real_math.h"
#include "objects/objects.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the C library's own: h3_level.c's buffers are freed here) */
#undef malloc
#undef free
#undef calloc
#undef realloc

void h3_menu_scene_update(void);
void h3_menu_scene_read(struct h3_cache *cache);
boolean h3_menu_scene(void);
short h3_menu_camera_track(float *frame);

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

void h3_menu_scene_update(void)
{
}

void h3_menu_scene_read(struct h3_cache *cache)
{
	(void)cache;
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
	boolean relative = getenv("HALO_H3_MENU_MOVERS_RELATIVE") && atoi(getenv("HALO_H3_MENU_MOVERS_RELATIVE"));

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
			/* (the cruisers' loop: 61 frames a circle of 1500..1750 units - at 30 a second two seconds a
			turn. The script's own speeds: "object_set_custom_animation_speed cruiser1 0.009" and
			"scenery_animation_start_at_frame_loop cruiser2 030vb_excavation cinematic_cov_cruiser1
			<frame>", "object_set_custom_animation_speed cruiser2 0.01" - about 220 and 200 seconds
			a turn (0.005 for both was a guess before). HALO_H3_MENU_CRUISER_SPEED: a scale of them
			(1). The second cruiser starts HALO_H3_MENU_CRUISER_FRAME (20) frames on - a STAND-IN:
			the script's start frame is an expression not read) */
			static float speed = -1.0f, offset;

			if (speed < 0.0f)
			{
				speed = getenv("HALO_H3_MENU_CRUISER_SPEED") ? (float)atof(getenv("HALO_H3_MENU_CRUISER_SPEED")) : 1.0f;
				offset = getenv("HALO_H3_MENU_CRUISER_FRAME") ? (float)atof(getenv("HALO_H3_MENU_CRUISER_FRAME")) : 20.0f;
			}
			frame_real = fmodf((float)(now - h3s.started) * 0.03f * speed * (m & 1 ? 0.01f : 0.009f) + (m & 1 ? offset : 0.0f), (float)(mover->frames[which] - 1));
		}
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
		/* (the root's place is the world's: the animations are made in the camera tracks' own space -
		a pair of banshees wing to wing past the camera, the cruisers circling the scene high up -,
		whatever the objects' placements. HALO_H3_MENU_MOVERS_RELATIVE=1: from each one's placement) */
		position.x = (relative ? mover->place.x : 0.0f) + place[0];
		position.y = (relative ? mover->place.y : 0.0f) + place[1];
		position.z = (relative ? mover->place.z : 0.0f) + place[2];
		quaternion_turn(place + 3, forward_axis, turned);
		/* (a banshee's root at rest faces back along x - each track's first frames, standing: -1 0 0 -,
		and it flies the other way: its nose is the root's -x. The cruisers' is +x, as they fly) */
		if (mover->with_camera)
			turned[0] = -turned[0], turned[1] = -turned[1], turned[2] = -turned[2];
		forward.i = turned[0], forward.j = turned[1], forward.k = turned[2];
		quaternion_turn(place + 3, up_axis, turned);
		up.i = turned[0], up.j = turned[1], up.k = turned[2];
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
	float seconds = getenv("HALO_H3_EXPLOSION_TIME") ? (float)atof(getenv("HALO_H3_EXPLOSION_TIME")) : (float)(now - h3s.started) * 0.001f;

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
	flashes_update(now);
}

#endif
