/*
DEVELOPER_FLAMES.C

A flame on a verified Chupathingy tester's, developer's or project lead's
helmet, as the Halo 2 flaming helmets were for Bungie's staff
(display.developer_flames, on by default; a viewer can turn them off, and a
player can turn their own off on the site): blue for a tester, red for a
developer, white for the project lead. Whose it is is
profile_names_flame_role's: a card this copy checked from a bound proof, of
this build's own network, its player shown by their verified name, whose
device certificate carries an account mark (docs/delta/link.md, "Device
identity": account marks); a card with more than one shows the highest. The
rules are port/linux/src/developer_flames_rules.h.

Looks only, by construction: nothing ships, and nothing of it is game state.
The flame is built at run time from the map's own flame sprite, found as the
map's tags load (effects\particles\flash\bitmaps\burning flame, else ...\fire
cloud; a map with neither shows none, said once), drawn from copies of its
bitmaps, one a color, whose pixels are put on that color's ramp as the
texture cache loads them (developer_flames_bitmap_loaded), so the map's own
fire stays orange. Each is added to what's behind it, as the map's fire is.
A sprite whose format has no color of its own (a luminance format) is
tinted instead. The flame's sprites are this file's own, not the game's
particles (which are game state): moved and drawn from the render with
their own random numbers, after the map's particles, at the biped's head
marker. Never in the wearer's own first-person view, on a camouflaged or
invisible player, on a dead player's body, or far away; MCC maps are left
out. At most DEVELOPER_FLAMES_PER_HELMET sprites a helmet and
DEVELOPER_FLAMES_MOST in all, and none start while the game's particles are
past three quarters of display.particle_limit.

Each flame lights what's around it a little, in its color: a glow of the
Light effects (object_lights.c's light_port_glow_new, the engine's own
dynamic lights, so it lights the same on every renderer) at the head, made
for the frame as the lights are found and let go once it is drawn, so no
light of a flame is there while the game ticks or saves. Only for a flame
that shows in a view, at most FLAME_LIGHTS of them (the nearest), and faded
and flickering with it.

Nothing reaches the simulation, saved games, films or the network: OpenCE
players and older builds never agree to verified names, so there is no card
to draw a flame from. The consoles leave it out (HALO_DEVELOPER_FLAMES,
halo_console_features.h): they don't offer verified names yet.
*/

#include "cseries.h"

#ifdef HALO_DEVELOPER_FLAMES

#include "bitmaps/bitmap_group.h"
#include "cache/texture_cache.h"
#include "effects/particles.h"
#include "game/players.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "objects/object_lights.h"
#include "camera/observer.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_sprite.h"
#include "shaders/shader_definitions.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "../src/developer_flames_rules.h"
#include "halo_profile_screen.h"
#include "mcc_cache.h"

#include <math.h>
#include <string.h>

#ifdef HALO_IDENTITY_TEST_KEY
#include "../src/identity.h"
#include "../src/identity_key.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
/* (the test's file is the test's, by host path: not one under the data
root, where port/linux/include/stdio.h's fopen puts every path) */
#ifdef fopen
#undef fopen
#endif
#endif

/* the platform layer's */
void platform_log(char const *format, ...);
int config_boolean(char const *name);
long config_integer(char const *name);
unsigned long system_milliseconds(void);
/* render_particles.c's */
boolean local_player_is_first_person(short local_player_index);
/* object_lights.c's (the Light effects' glows) */
long light_port_glow_definition_get(void);
long light_port_glow_new(long object_index, real_point3d const *position);
boolean light_port_glow_set(long light_index, long object_index, real_rgb_color const *color, real radius);

void developer_flames_tags_loaded(void);
void developer_flames_tags_unloaded(void);
void developer_flames_render(void);
void developer_flames_bitmap_loaded(struct bitmap_data *bitmap);
void developer_flames_lights_update(void);
void developer_flames_lights_frame_end(void);
void developer_flames_lights_forget(void);

/* ---------- constants */

enum
{
	/* a sprite sheet's bitmaps this file copies at most */
	MAXIMUM_FLAME_BITMAPS = 32,
	/* who has a flame is looked at again this often (milliseconds) */
	WEARERS_CHECK_GAP = 250,
	/* the fewest free transparent groups and vertex buffers left to the
	map's effects drawn after these */
	FREE_GROUPS_KEPT = 16,
	/* the effect shaders' framebuffer blend function
	(rasterizer_set_framebuffer_blend_function's): added */
	FLAME_BLEND_ADD = 3,
	/* the most flames that light what's around them, the nearest first:
	the map's own lights keep their share */
	FLAME_LIGHTS = 4,
};

/* each helmet's: sprites started a second, their life (seconds), their
size (world units across), how fast they rise (world units a second), and
how far above the head marker they start */
#define FLAME_RATE 20.0f
#define FLAME_LIFE_SHORTEST 0.4f
#define FLAME_LIFE_LONGEST 0.7f
#define FLAME_SIZE_SMALLEST 0.10f
#define FLAME_SIZE_LARGEST 0.17f
#define FLAME_RISE_SLOWEST 0.12f
#define FLAME_RISE_FASTEST 0.24f
#define FLAME_ABOVE_HEAD 0.025f
#define FLAME_SPREAD 0.025f
/* (the sprite's frames a second, and how far into its life it fades in) */
#define FLAME_FRAMES_PER_SECOND 15.0f
#define FLAME_FADE_IN 0.12f
/* the light at a flame: how far it reaches (world units), how far above the
head marker it is, how bright it is at most, and how much it flickers */
#define FLAME_LIGHT_RADIUS 2.0f
#define FLAME_LIGHT_ABOVE_HEAD 0.12f
#define FLAME_LIGHT_STRENGTH 0.35f
#define FLAME_LIGHT_FLICKER 0.18f
/* (a bitmap whose pixels the texture cache loads from the map: the
bitmaps' _bitmap_cached_bit, xbox_texture_cache.c) */
#define FLAME_BITMAP_CACHED_BIT 7
/* (camouflage drawn past this hides the flame) */
#define FLAME_CAMOUFLAGE 0.05f

/* the map's flame sprites, the first found */
static char const *const flame_bitmap_names[] =
{
	"effects\\particles\\flash\\bitmaps\\burning flame",
	"effects\\particles\\flash\\bitmaps\\fire cloud",
};

/* ---------- structures */

struct developer_flame
{
	boolean live;
	short wearer;
	short sequence_index;
	short first_sprite;
	real age;
	real life;
	real size;
	real rotation;
	real spin;
	/* from the head marker, as it moves */
	real_vector3d offset;
	real_vector3d velocity;
};

struct developer_flames_wearer_state
{
	/* the player (its datum index), NONE: a free slot */
	long player_index;
	/* whose flame (DEVELOPER_FLAMES_TESTER, _DEVELOPER or _OWNER) */
	short role;
	long unit_index;
	boolean has_head;
	boolean alive;
	boolean drawn;
	boolean camouflaged;
	real_point3d head;
	real owed;
	short live;
};

/* ---------- globals */

/* the flame's bitmap group in this map (NONE: none, or an MCC map) */
static long flame_group_index = NONE;
static struct
{
	long bitmap_count;
	struct bitmap_data *bitmaps;
	/* recolored: each role's copies drawn in its place, their pixels on its
	ramp; else the map's own, tinted */
	boolean recolored;
	/* each role's copies (by its index) */
	struct bitmap_data copies[NUMBER_OF_DEVELOPER_FLAMES_ROLES][MAXIMUM_FLAME_BITMAPS];
	/* the sequences with sprites */
	short sequence_count;
	short sequences[8];
} flame_art;

static struct developer_flame flames[DEVELOPER_FLAMES_MOST];
static short flames_live;
static struct developer_flames_wearer_state wearers[DEVELOPER_FLAMES_WEARERS];
/* the flames' shader: the game's additive effect, added */
static struct shader_effect_definition flame_shader;
static unsigned long flames_random_state = 0x9E3779B9UL;
static long flames_frame = NONE;
static unsigned long flames_time;
static unsigned long wearers_checked;
static boolean wearers_checked_once;
/* the flames' lights this frame (their light indices), and the frame they
were made for */
static long flame_lights[FLAME_LIGHTS];
static short flame_light_count;
static long flame_lights_frame = NONE;

/* ---------- private code */

/* the flames' own random numbers (never the game's: no seed the
simulation reads changes) */
static real flames_random(
	real lower,
	real upper)
{
	flames_random_state ^= flames_random_state << 13;
	flames_random_state ^= flames_random_state >> 17;
	flames_random_state ^= flames_random_state << 5;
	flames_random_state &= 0xFFFFFFFFUL;
	return lower + (upper - lower) * (real)(flames_random_state >> 8) / (real)0x1000000;
}

static void flames_clear(
	void)
{
	short index;

	memset(flames, 0, sizeof(flames));
	flames_live = 0;
	for (index = 0; index < DEVELOPER_FLAMES_WEARERS; index++)
	{
		memset(&wearers[index], 0, sizeof(wearers[index]));
		wearers[index].player_index = NONE;
		wearers[index].unit_index = NONE;
		wearers[index].role = DEVELOPER_FLAMES_NONE;
	}
	wearers_checked_once = FALSE;
}

#ifdef HALO_IDENTITY_TEST_KEY
/* a test's build alone (identity_key.h's root keys a test's: never the real
keys): HALO_DEVELOPER_FLAMES_TEST names, for each of this machine's own
players in turn (split screen), split by ";", a file of a test-signed issuer
certificate and device certificate, in hex, a line each, or nothing for
none. A player whose card checks against this build's root keys and carries
an account mark has its flame, in any game, by the same rules as a card
from a game (developer_flames_card_role), so its drawing can be seen; one
that doesn't check, or has no mark, has none. Read once */
static int flames_test_card(
	short local_player_index)
{
	static int known[MAXIMUM_LOCAL_PLAYERS] = { -1, -1, -1, -1 };
	char const *list = getenv("HALO_DEVELOPER_FLAMES_TEST");
	char path[512], line[2][1024];
	unsigned char issuer_data[IDENTITY_ISSUER_SIZE], device_data[IDENTITY_DEVICE_MOST];
	struct identity_issuer issuer;
	struct identity_device device;
	struct developer_flames_card card;
	FILE *file;
	int length[2], index;
	size_t path_length;
	unsigned long now = (unsigned long)time(NULL);

	if (local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS)
		return DEVELOPER_FLAMES_NONE;
	if (known[local_player_index] >= 0)
		return known[local_player_index];
	known[local_player_index] = DEVELOPER_FLAMES_NONE;
	for (index = 0; list && index < local_player_index; index++)
	{
		list = strchr(list, ';');
		if (list)
			list++;
	}
	if (!list)
		return DEVELOPER_FLAMES_NONE;
	path_length = strcspn(list, ";");
	if (!path_length || path_length >= sizeof(path))
		return DEVELOPER_FLAMES_NONE;
	memcpy(path, list, path_length);
	path[path_length] = 0;
	if (!(file = fopen(path, "r")))
		return DEVELOPER_FLAMES_NONE;
	for (index = 0; index < 2; index++)
	{
		if (!fgets(line[index], sizeof(line[index]), file))
			line[index][0] = 0;
		length[index] = (int)strcspn(line[index], "\r\n");
	}
	fclose(file);
	if (length[0] != 2 * IDENTITY_ISSUER_SIZE || length[1] % 2 || length[1] / 2 > IDENTITY_DEVICE_MOST ||
		!identity_unhex(line[0], length[0], issuer_data, IDENTITY_ISSUER_SIZE) ||
		!identity_unhex(line[1], length[1], device_data, length[1] / 2) ||
		identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE,
			(const unsigned char (*)[IDENTITY_KEY_SIZE])identity_root_keys, IDENTITY_ROOT_KEY_COUNT, now, &issuer) !=
			IDENTITY_OK ||
		identity_check_device(device_data, length[1] / 2, &issuer, now, &device) != IDENTITY_OK)
	{
		platform_log("developer flames: local player %d's test card doesn't check against this build's root keys: "
			"no flame", local_player_index);
		return DEVELOPER_FLAMES_NONE;
	}
	memset(&card, 0, sizeof(card));
	card.option_on = config_boolean("display.developer_flames");
	card.names_on = config_boolean("display.profile_names");
	card.on_delta = card.checked = card.name_shown = card.bound = 1;
	card.capabilities = device.capabilities;
	known[local_player_index] = developer_flames_card_role(&card);
	platform_log("developer flames: local player %d's test card checks (capabilities 0x%08lx): flame %d",
		local_player_index, device.capabilities, known[local_player_index]);
	return known[local_player_index];
}
#endif

/* the wearers: the players profile_names_flame_role gives a flame, and
whose, looked at again every WEARERS_CHECK_GAP; one no longer a wearer
loses their flames */
static void flames_check_wearers(
	void)
{
	long found[DEVELOPER_FLAMES_WEARERS];
	short found_role[DEVELOPER_FLAMES_WEARERS];
	short found_count = 0, index;
	long player_index;

	for (player_index = data_next_index(player_data, NONE);
		player_index != NONE && found_count < DEVELOPER_FLAMES_WEARERS;
		player_index = data_next_index(player_data, player_index))
	{
		int role = profile_names_flame_role(DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index));

#ifdef HALO_IDENTITY_TEST_KEY
		if (role == DEVELOPER_FLAMES_NONE)
			role = flames_test_card(player_get(player_index)->local_player_index);
#endif
		if (role > DEVELOPER_FLAMES_NONE && role < NUMBER_OF_DEVELOPER_FLAMES_ROLES)
		{
			found_role[found_count] = (short)role;
			found[found_count++] = player_index;
		}
	}
	for (index = 0; index < DEVELOPER_FLAMES_WEARERS; index++)
	{
		short other;
		boolean kept = FALSE;

		for (other = 0; other < found_count; other++)
		{
			if (found[other] == wearers[index].player_index)
			{
				/* (a mark changed: the same flame, its new color) */
				kept = TRUE;
				wearers[index].role = found_role[other];
				found[other] = NONE;
			}
		}
		if (!kept && wearers[index].player_index != NONE)
		{
			short flame;

			for (flame = 0; flame < DEVELOPER_FLAMES_MOST; flame++)
			{
				if (flames[flame].live && flames[flame].wearer == index)
				{
					flames[flame].live = FALSE;
					flames_live--;
				}
			}
			memset(&wearers[index], 0, sizeof(wearers[index]));
			wearers[index].player_index = NONE;
			wearers[index].unit_index = NONE;
			wearers[index].role = DEVELOPER_FLAMES_NONE;
		}
	}
	for (index = 0; index < found_count; index++)
	{
		short slot;

		if (found[index] == NONE)
			continue;
		for (slot = 0; slot < DEVELOPER_FLAMES_WEARERS && wearers[slot].player_index != NONE; slot++)
			;
		if (slot < DEVELOPER_FLAMES_WEARERS)
		{
			memset(&wearers[slot], 0, sizeof(wearers[slot]));
			wearers[slot].player_index = found[index];
			wearers[slot].unit_index = NONE;
			wearers[slot].role = found_role[index];
		}
	}
}

/* where a wearer's head is now, and whether their flame may show at all
(alive, drawn, not camouflaged) */
static void flames_place_wearer(
	struct developer_flames_wearer_state *wearer)
{
	struct player_datum *player = player_try_and_get(wearer->player_index);
	long unit_index = player ? player->unit_index : NONE;
	struct object_marker marker;

	wearer->unit_index = unit_index;
	wearer->has_head = FALSE;
	wearer->alive = FALSE;
	wearer->drawn = FALSE;
	wearer->camouflaged = FALSE;
	if (unit_index == NONE || !object_try_and_get(unit_index))
		return;
	{
		struct unit_datum *unit = unit_get(unit_index);
		real super_amount = 0.0f;

		wearer->alive = !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
		wearer->drawn = !TEST_FLAG(unit->object.flags, _object_invisible_bit);
		wearer->camouflaged = unit_get_drawn_camouflage(unit_index, &super_amount) > FLAME_CAMOUFLAGE;
	}
	/* (a custom biped without a head marker: no flame) */
	if (object_get_marker_by_name(unit_index, "head", &marker, 1) > 0)
	{
		wearer->has_head = TRUE;
		wearer->head = marker.matrix.position;
	}
}

static void flames_spawn(
	short wearer_index)
{
	short index;

	if (!flame_art.sequence_count)
		return;
	for (index = 0; index < DEVELOPER_FLAMES_MOST && flames[index].live; index++)
		;
	if (index == DEVELOPER_FLAMES_MOST)
		return;
	{
		struct developer_flame *flame = &flames[index];
		struct bitmap_group *group = bitmap_group_get(flame_group_index);
		struct bitmap_group_sequence *sequence;

		flame->live = TRUE;
		flame->wearer = wearer_index;
		flame->sequence_index = flame_art.sequences[(short)flames_random(0.0f, (real)flame_art.sequence_count - 0.001f)];
		sequence = TAG_BLOCK_GET_ELEMENT(&group->sequences, flame->sequence_index, struct bitmap_group_sequence);
		flame->first_sprite = (short)flames_random(0.0f, (real)sequence->sprites.count - 0.001f);
		flame->age = 0.0f;
		flame->life = flames_random(FLAME_LIFE_SHORTEST, FLAME_LIFE_LONGEST);
		flame->size = flames_random(FLAME_SIZE_SMALLEST, FLAME_SIZE_LARGEST);
		flame->rotation = flames_random(-0.4f, 0.4f);
		flame->spin = flames_random(-0.8f, 0.8f);
		flame->offset.i = flames_random(-FLAME_SPREAD, FLAME_SPREAD);
		flame->offset.j = flames_random(-FLAME_SPREAD, FLAME_SPREAD);
		flame->offset.k = FLAME_ABOVE_HEAD + flames_random(0.0f, FLAME_SPREAD);
		flame->velocity.i = flames_random(-0.03f, 0.03f);
		flame->velocity.j = flames_random(-0.03f, 0.03f);
		flame->velocity.k = flames_random(FLAME_RISE_SLOWEST, FLAME_RISE_FASTEST);
		flames_live++;
		wearers[wearer_index].live++;
	}
}

/* once a frame (not each view of a split screen): the wearers looked at,
the sprites aged and moved, and new ones started */
static void flames_update(
	void)
{
	unsigned long now = system_milliseconds();
	real dt;
	long pool_limit, pool_live;
	short index;

	if (render.frame_index == flames_frame)
		return;
	flames_frame = render.frame_index;
	dt = flames_time ? (real)(now - flames_time) / 1000.0f : 0.0f;
	flames_time = now;
	if (!(dt >= 0.0f) || dt > 0.1f)
		dt = 0.1f;
	if (!wearers_checked_once || now - wearers_checked >= WEARERS_CHECK_GAP)
	{
		wearers_checked = now;
		wearers_checked_once = TRUE;
		flames_check_wearers();
	}
	for (index = 0; index < DEVELOPER_FLAMES_WEARERS; index++)
	{
		wearers[index].live = 0;
		if (wearers[index].player_index != NONE)
			flames_place_wearer(&wearers[index]);
	}
	for (index = 0; index < DEVELOPER_FLAMES_MOST; index++)
	{
		struct developer_flame *flame = &flames[index];

		if (!flame->live)
			continue;
		flame->age += dt;
		if (flame->age >= flame->life || wearers[flame->wearer].player_index == NONE)
		{
			flame->live = FALSE;
			flames_live--;
			continue;
		}
		flame->offset.i += flame->velocity.i * dt;
		flame->offset.j += flame->velocity.j * dt;
		flame->offset.k += flame->velocity.k * dt;
		flame->rotation += flame->spin * dt;
		wearers[flame->wearer].live++;
	}
	/* (the game's particles, and their limit: 0 is the pool's) */
	pool_limit = config_integer("display.particle_limit");
	if (pool_limit <= 0)
		pool_limit = particle_data ? particle_data->maximum_count : 0;
	pool_live = particle_data ? particle_data->actual_count : 0;
	for (index = 0; index < DEVELOPER_FLAMES_WEARERS; index++)
	{
		struct developer_flames_wearer_state *wearer = &wearers[index];

		if (wearer->player_index == NONE || !wearer->has_head || !wearer->alive || !wearer->drawn ||
			wearer->camouflaged)
		{
			wearer->owed = 0.0f;
			continue;
		}
		wearer->owed += dt * FLAME_RATE;
		while (wearer->owed >= 1.0f)
		{
			wearer->owed -= 1.0f;
			if (!developer_flames_may_spawn(wearer->live, flames_live, pool_live, pool_limit))
			{
				wearer->owed = 0.0f;
				break;
			}
			flames_spawn(index);
		}
	}
}

/* the unit this view's player looks out of in first person (NONE: none) */
static long flames_view_unit(
	void)
{
	short local_player_index = render.local_player_index;
	long player_index;
	struct player_datum *player;

	if (local_player_index == NONE || !local_player_is_first_person(local_player_index))
		return NONE;
	player_index = local_player_get_player_index(local_player_index);
	player = player_index == NONE ? NULL : player_try_and_get(player_index);
	return player ? player->unit_index : NONE;
}

/* a sprite's scale for a flame size across (build_sprite multiplies the
sprite's share of its bitmap by the bitmap's width) */
static real flames_sprite_scale(
	struct bitmap_group *group,
	short sequence_index,
	short sprite_index,
	real size)
{
	struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(&group->sequences, sequence_index,
		struct bitmap_group_sequence);
	struct bitmap_group_sprite *sprite = TAG_BLOCK_GET_ELEMENT(&sequence->sprites, sprite_index,
		struct bitmap_group_sprite);
	struct bitmap_data *bitmap;
	real across;

	if (sprite->bitmap_index < 0 || sprite->bitmap_index >= group->bitmaps.count)
		return 0.0f;
	bitmap = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, sprite->bitmap_index, struct bitmap_data);
	across = (sprite->bounds.x1 - sprite->bounds.x0) * (real)bitmap->width;
	return across > 0.0f ? size / across : 0.0f;
}

/* ---------- public code */

/* the map's flame sprite, as its tags load (cache_files.c) */
void developer_flames_tags_loaded(
	void)
{
	short name_index;
	long group_index = NONE;

	flames_clear();
	flame_group_index = NONE;
	flame_art.bitmap_count = 0;
	flame_art.bitmaps = NULL;
	flame_art.recolored = FALSE;
	flame_art.sequence_count = 0;
	/* (an MCC map's particles are its own: mcc_particles.c) */
	if (mcc_cache_tags_loaded())
		return;
	for (name_index = 0; name_index < (short)NUMBEROF(flame_bitmap_names) && group_index == NONE; name_index++)
		group_index = tag_loaded(BITMAP_GROUP_TAG, flame_bitmap_names[name_index]);
	if (group_index == NONE)
	{
		platform_log("developer flames: this map has no flame sprite; no flames");
		return;
	}
	{
		struct bitmap_group *group = bitmap_group_get(group_index);
		long index;
		short role;
		boolean recolorable = group->bitmaps.count > 0 && group->bitmaps.count <= MAXIMUM_FLAME_BITMAPS;

		for (index = 0; index < group->sequences.count && flame_art.sequence_count < (short)NUMBEROF(flame_art.sequences);
			index++)
		{
			struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(&group->sequences, index,
				struct bitmap_group_sequence);

			if (sequence->first_bitmap_index != NONE && sequence->sprites.count > 0)
				flame_art.sequences[flame_art.sequence_count++] = (short)index;
		}
		if (!flame_art.sequence_count)
		{
			platform_log("developer flames: %s has no sprites; no flames", flame_bitmap_names[name_index - 1]);
			return;
		}
		flame_art.bitmaps = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
		flame_art.bitmap_count = group->bitmaps.count;
		for (index = 0; recolorable && index < group->bitmaps.count; index++)
		{
			struct bitmap_data const *bitmap = &flame_art.bitmaps[index];

			/* (a copy the texture cache loads on its own, from the map: the
			bitmap's pixels must be the cache's, not the tag's) */
			recolorable = TEST_FLAG(bitmap->flags, FLAME_BITMAP_CACHED_BIT) &&
				developer_flames_recolorable(bitmap->format);
		}
		if (recolorable)
		{
			for (role = DEVELOPER_FLAMES_NONE + 1; role < NUMBER_OF_DEVELOPER_FLAMES_ROLES; role++)
			{
				for (index = 0; index < group->bitmaps.count; index++)
				{
					flame_art.copies[role][index] = flame_art.bitmaps[index];
					flame_art.copies[role][index].cache_block_index = NONE;
					flame_art.copies[role][index].base_address = XBOX_NULL;
				}
			}
		}
		flame_art.recolored = recolorable;
		flame_shader = global_shader_effect_additive;
		flame_shader.framebuffer_blend_function = FLAME_BLEND_ADD;
		flame_group_index = group_index;
		platform_log("developer flames: %s, %ld bitmaps (format %d), %s",
			flame_bitmap_names[name_index - 1], (long)group->bitmaps.count, (int)flame_art.bitmaps[0].format,
			recolorable ? "colored copies" : "tinted");
	}
}

void developer_flames_tags_unloaded(
	void)
{
	flames_clear();
	flame_group_index = NONE;
	flame_art.bitmap_count = 0;
	flame_art.bitmaps = NULL;
	flame_art.recolored = FALSE;
	flame_art.sequence_count = 0;
}

/* the texture cache's, once each time a bitmap's pixels are loaded and
before they are drawn: a role's copies' put on its ramp */
void developer_flames_bitmap_loaded(
	struct bitmap_data *bitmap)
{
	short role;

	if (!flame_art.recolored)
		return;
	for (role = DEVELOPER_FLAMES_NONE + 1; role < NUMBER_OF_DEVELOPER_FLAMES_ROLES; role++)
	{
		if (bitmap >= flame_art.copies[role] && bitmap < flame_art.copies[role] + flame_art.bitmap_count)
			break;
	}
	if (role == NUMBER_OF_DEVELOPER_FLAMES_ROLES)
		return;
	if (!developer_flames_recolor(role, bitmap->format, (unsigned char *)xbox_pointer(bitmap->base_address),
		bitmap->pixels_size))
	{
		platform_log("developer flames: bitmap %ld's pixels (format %d, %ld bytes) can't be recolored (flame %d)",
			(long)(bitmap - flame_art.copies[role]), (int)bitmap->format, (long)bitmap->pixels_size, (int)role);
	}
}

/* (one role's flames in this view, as one run of sprites drawn from its
copies: shown, how many of its sprites show) */
static void flames_render_role(
	short role,
	real const view_fade[DEVELOPER_FLAMES_WEARERS],
	short shown)
{
	struct build_sprite_data sprite_data;
	struct bitmap_group *group = bitmap_group_get(flame_group_index);
	real tint_red = 1.0f, tint_green = 1.0f, tint_blue = 1.0f;
	real_vector3d up = { 0.0f, 0.0f, 1.0f };
	short index;

	if (rasterizer_transparent_geometry_free_group_count() < FREE_GROUPS_KEPT ||
		rasterizer_dynamic_vertex_buffer_free_count() < FREE_GROUPS_KEPT)
	{
		return;
	}
	/* (these copies loaded, and recolored, before they are drawn) */
	if (flame_art.recolored)
	{
		for (index = 0; index < flame_art.bitmap_count; index++)
			_texture_cache_bitmap_get_hardware_format(&flame_art.copies[role][index], TRUE, TRUE);
	}
	else
	{
		float r, g, b;

		developer_flames_tint(role, &r, &g, &b);
		tint_red = r;
		tint_green = g;
		tint_blue = b;
	}
	build_sprites_begin(&sprite_data, shown, flame_group_index, &flame_shader, 0);
	for (index = 0; index < DEVELOPER_FLAMES_MOST; index++)
	{
		struct developer_flame const *flame = &flames[index];
		struct bitmap_group_sequence *sequence;
		real fade, scale, life_left;
		real_argb_color color;
		real_point3d position;
		short sprite_index;

		if (!flame->live || view_fade[flame->wearer] <= 0.0f || wearers[flame->wearer].role != role)
			continue;
		sequence = TAG_BLOCK_GET_ELEMENT(&group->sequences, flame->sequence_index, struct bitmap_group_sequence);
		sprite_index = (short)((flame->first_sprite + (long)(flame->age * FLAME_FRAMES_PER_SECOND)) %
			sequence->sprites.count);
		fade = view_fade[flame->wearer];
		if (flame->age < FLAME_FADE_IN)
			fade *= flame->age / FLAME_FADE_IN;
		life_left = (flame->life - flame->age) / flame->life;
		if (life_left < 0.5f)
			fade *= life_left / 0.5f;
		/* (it shrinks a little as it rises) */
		scale = flames_sprite_scale(group, flame->sequence_index, sprite_index,
			flame->size * (0.7f + 0.3f * life_left));
		if (scale <= 0.0f || fade <= 0.0f)
			continue;
		position.x = wearers[flame->wearer].head.x + flame->offset.i;
		position.y = wearers[flame->wearer].head.y + flame->offset.j;
		position.z = wearers[flame->wearer].head.z + flame->offset.k;
		/* (faded in its color: added or taken away, less of it; drawn over,
		its premultiplied color and its alpha alike, build_sprite giving the
		alpha the fade) */
		color.alpha = 1.0f;
		color.red = tint_red * fade;
		color.green = tint_green * fade;
		color.blue = tint_blue * fade;
		build_sprite(&sprite_data, 0, flame->sequence_index, sprite_index, &position, &up, flame->rotation, scale,
			&color, fade, 0);
	}
	/* (nothing built: nothing to draw, and the builder holds nothing) */
	if (!sprite_data.sprite_count && !sprite_data.group_count)
		return;
	/* (drawn from these copies, not the map's own bitmaps) */
	if (flame_art.recolored)
	{
		for (index = 0; index < sprite_data.group_count; index++)
		{
			long bitmap_index = (long)(sprite_data.groups[index].bitmap - flame_art.bitmaps);

			if (bitmap_index >= 0 && bitmap_index < flame_art.bitmap_count)
				sprite_data.groups[index].bitmap = &flame_art.copies[role][bitmap_index];
		}
	}
	build_sprites_end(&sprite_data);
}

/* each view's, after the map's particles (render.c) */
void developer_flames_render(
	void)
{
	real view_fade[DEVELOPER_FLAMES_WEARERS];
	short shown[NUMBER_OF_DEVELOPER_FLAMES_ROLES];
	long view_unit;
	short index, role;

	if (flame_group_index == NONE)
		return;
	flames_update();
	if (!flames_live)
		return;
	view_unit = flames_view_unit();
	for (index = 0; index < DEVELOPER_FLAMES_WEARERS; index++)
	{
		struct developer_flames_wearer_state const *state = &wearers[index];
		struct developer_flames_wearer wearer;

		wearer.has_head = state->player_index != NONE && state->has_head;
		wearer.alive = state->alive;
		wearer.drawn = state->drawn;
		wearer.camouflaged = state->camouflaged;
		wearer.own_first_person = state->unit_index != NONE && state->unit_index == view_unit;
		wearer.distance = wearer.has_head ? (float)distance3d(&render.camera.position, &state->head) : -1.0f;
		view_fade[index] = developer_flames_wearer_fade(&wearer);
		/* (behind the camera: nothing to draw) */
		if (view_fade[index] > 0.0f)
		{
			real_vector3d toward;

			vector_from_points3d(&render.camera.position, &state->head, &toward);
			if (dot_product3d(&toward, &render.camera.forward) < -0.5f)
				view_fade[index] = 0.0f;
		}
	}
	for (role = 0; role < NUMBER_OF_DEVELOPER_FLAMES_ROLES; role++)
		shown[role] = 0;
	for (index = 0; index < DEVELOPER_FLAMES_MOST; index++)
	{
		struct developer_flame const *flame = &flames[index];

		if (flame->live && view_fade[flame->wearer] > 0.0f)
		{
			role = wearers[flame->wearer].role;
			if (role > DEVELOPER_FLAMES_NONE && role < NUMBER_OF_DEVELOPER_FLAMES_ROLES)
				shown[role]++;
		}
	}
	/* (a run of sprites a role, each from its own copies) */
	for (role = DEVELOPER_FLAMES_NONE + 1; role < NUMBER_OF_DEVELOPER_FLAMES_ROLES; role++)
	{
		if (shown[role])
			flames_render_role(role, view_fade, shown[role]);
	}
}

/* (a role's light color, at full strength) */
static void flames_light_color(
	short role,
	real_rgb_color *color)
{
	switch (role)
	{
	case DEVELOPER_FLAMES_DEVELOPER:
		color->red = 1.0f;
		color->green = 0.32f;
		color->blue = 0.16f;
		break;
	case DEVELOPER_FLAMES_OWNER:
		color->red = 0.55f;
		color->green = 0.5f;
		color->blue = 0.42f;
		break;
	default:
		color->red = 0.32f;
		color->green = 0.56f;
		color->blue = 1.0f;
		break;
	}
}

/* (how much of a wearer's flame shows in the most of this frame's views,
and how far it is from the nearest of their cameras) */
static real flames_light_fade(
	struct developer_flames_wearer_state const *state,
	real *nearest)
{
	short local_player_index;
	real most = 0.0f;

	*nearest = -1.0f;
	for (local_player_index = local_player_get_next(NONE); local_player_index != NONE;
		local_player_index = local_player_get_next(local_player_index))
	{
		struct observer_result const *camera = observer_get_camera(local_player_index);
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player = player_index == NONE ? NULL : player_try_and_get(player_index);
		struct developer_flames_wearer wearer;
		real fade;

		if (!camera)
			continue;
		wearer.has_head = state->has_head;
		wearer.alive = state->alive;
		wearer.drawn = state->drawn;
		wearer.camouflaged = state->camouflaged;
		wearer.own_first_person = player && state->unit_index != NONE && player->unit_index == state->unit_index &&
			local_player_is_first_person(local_player_index);
		wearer.distance = (float)distance3d(&camera->position, &state->head);
		fade = developer_flames_wearer_fade(&wearer);
		if (fade > most)
			most = fade;
		if (*nearest < 0.0f || wearer.distance < *nearest)
			*nearest = wearer.distance;
	}
	return most;
}

/* the lights at the flames, for this frame: the lights' (object_lights.c's
lights_preprocess_scene, through plasma_lighting_update), before they are
found. Made once a frame; a split screen's other views find the same */
void developer_flames_lights_update(
	void)
{
	short chosen[FLAME_LIGHTS];
	real chosen_distance[FLAME_LIGHTS], chosen_strength[FLAME_LIGHTS];
	short chosen_count = 0, index;
	real seconds;

	if (flame_lights_frame == render.frame_index)
		return;
	developer_flames_lights_frame_end();
	flame_lights_frame = render.frame_index;
	if (flame_group_index == NONE || !config_boolean("display.developer_flames"))
		return;
	flames_update();
	if (!flames_live || light_port_glow_definition_get() == NONE)
		return;
	for (index = 0; index < DEVELOPER_FLAMES_WEARERS; index++)
	{
		struct developer_flames_wearer_state const *state = &wearers[index];
		real distance, strength;
		short at;

		/* (a flame that shows: its sprites live, the particles' budget
		allowing, and seen in a view) */
		if (state->player_index == NONE || state->live <= 0 || state->role <= DEVELOPER_FLAMES_NONE ||
			state->role >= NUMBER_OF_DEVELOPER_FLAMES_ROLES)
		{
			continue;
		}
		strength = flames_light_fade(state, &distance);
		/* (as bright as the flame is full: fewer sprites, less light) */
		strength *= MIN(1.0f, (real)state->live / (real)(DEVELOPER_FLAMES_PER_HELMET / 2));
		if (strength <= 0.0f)
			continue;
		/* (the nearest, kept in order) */
		for (at = chosen_count; at > 0 && chosen_distance[at - 1] > distance; at--)
		{
			if (at < FLAME_LIGHTS)
			{
				chosen[at] = chosen[at - 1];
				chosen_distance[at] = chosen_distance[at - 1];
				chosen_strength[at] = chosen_strength[at - 1];
			}
		}
		if (at >= FLAME_LIGHTS)
			continue;
		chosen[at] = index;
		chosen_distance[at] = distance;
		chosen_strength[at] = strength;
		if (chosen_count < FLAME_LIGHTS)
			chosen_count++;
	}
	seconds = (real)(flames_time % 600000UL) / 1000.0f;
	for (index = 0; index < chosen_count; index++)
	{
		struct developer_flames_wearer_state const *state = &wearers[chosen[index]];
		real_point3d position = state->head;
		real_rgb_color color;
		real flicker;
		long light_index;

		/* (a flicker of two slow waves, each wearer's its own) */
		flicker = 1.0f - FLAME_LIGHT_FLICKER * 0.5f * (1.0f + (real)sin(seconds * 11.0f + chosen[index] * 1.7f) *
			(real)sin(seconds * 6.3f + chosen[index] * 0.9f));
		flames_light_color(state->role, &color);
		color.red *= FLAME_LIGHT_STRENGTH * chosen_strength[index] * flicker;
		color.green *= FLAME_LIGHT_STRENGTH * chosen_strength[index] * flicker;
		color.blue *= FLAME_LIGHT_STRENGTH * chosen_strength[index] * flicker;
		position.z += FLAME_LIGHT_ABOVE_HEAD;
		light_index = light_port_glow_new(NONE, &position);
		if (light_index == NONE)
			break;
		flame_lights[flame_light_count++] = light_index;
		if (!light_port_glow_set(light_index, NONE, &color, FLAME_LIGHT_RADIUS))
		{
			flame_light_count--;
			light_delete(light_index);
		}
	}
}

/* the frame drawn (main.c, through plasma_lighting_frame_end): the flames'
lights let go before the game ticks again */
void developer_flames_lights_frame_end(
	void)
{
	static real_rgb_color const black = { 0.0f, 0.0f, 0.0f };
	short index;

	for (index = 0; index < flame_light_count; index++)
	{
		/* (still the glow it was: not one a new map's lights took) */
		if (light_port_glow_set(flame_lights[index], NONE, &black, 0.0f))
			light_delete(flame_lights[index]);
	}
	flame_light_count = 0;
	flame_lights_frame = NONE;
}

/* the lights array made again (a new map, or lights_port_recover): the
flames' lights went with it */
void developer_flames_lights_forget(
	void)
{
	flame_light_count = 0;
	flame_lights_frame = NONE;
}

#endif /* HALO_DEVELOPER_FLAMES */
