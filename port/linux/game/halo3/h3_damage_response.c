/*
H3_DAMAGE_RESPONSE.C

What a hit shows the player it lands on, on a Halo 3 level
(h3_damage_response.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "cseries.h"
#include "h3_damage_response.h"
#include "h2_make_state.h"
#include "../halo2/h3_cache.h"
#include "../halo2/h3_theater.h"
#include "game/game.h"
#include "game/players.h"
#include "math/periodic_functions.h"
#include "objects/objects.h"
#include "render/render_cameras.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"

#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	MAXIMUM_RESPONSES = 512,
	NAME_SIZE = 96,
	/* the most classes a response is read for */
	MAXIMUM_CLASSES = 16,

	/* the globals' (MCC's layout, which a 360 file's is read in): the player
	information block, an element's size and its damage response reference
	(s_player_information_definition, include/game/player_information_definition.h) */
	GLOBALS_PLAYER_INFORMATION = 0x434,
	PLAYER_INFORMATION_SIZE = 0xC0,
	PLAYER_INFORMATION_DAMAGE_RESPONSE = 0xB0,
	/* a damage effect's damage response reference (s_damage_effect_definition,
	include/objects/damage_effect_definitions.h) */
	DAMAGE_EFFECT_DAMAGE_RESPONSE = 0x84,
	/* a response's classes (s_damage_response_class, 0xC0 each,
	include/objects/damage_response_definition.h): its type and flags, then its
	screen flash's type, priority, duration, transition, intensity and colour */
	RESPONSE_CLASS_SIZE = 0xC0,
	CLASS_TYPE = 0x0,
	CLASS_FLAGS = 0x2,
	CLASS_FLASH_TYPE = 0x4,
	CLASS_FLASH_PRIORITY = 0x6,
	CLASS_FLASH_DURATION = 0x8,
	CLASS_FLASH_TRANSITION = 0xC,
	CLASS_FLASH_INTENSITY = 0x10,
	CLASS_FLASH_COLOR = 0x14,

	/* Halo 3's screen flash types (player_effect_render) */
	FLASH_ADDITIVE = 0,
	FLASH_MULTIPLY,
	FLASH_ALPHA_BLEND,
	FLASH_DOUBLE_MULTIPLY,
	FLASH_MAXIMUM,
	FLASH_MULTIPLY_ADD,
	FLASH_INVERSE_ALPHA_BLEND,
	NUMBER_OF_FLASH_TYPES,

	/* this engine's (render_screen_flash: player_effects.c's render types) */
	RENDER_FLASH_LIGHTEN = 1,
	RENDER_FLASH_MAX = 3,
	RENDER_FLASH_TINT = 6
};

/* ---------- structures */

/* the make's: names alone, no tag indices (a kept level comes back in another run) */
static struct
{
	struct h3_damage_response player;
	long count;
	char names[MAXIMUM_RESPONSES][NAME_SIZE];
	struct h3_damage_response responses[MAXIMUM_RESPONSES];
} damage_responses;
H2_MAKE_STATE(damage_responses);

/* each local player's hit this tick, and the flash on his screen
(player_effect_datum's flash and flash_ticks) */
static struct
{
	unsigned char pending;
	long definition_index;
	float scale;
	unsigned char dealt;

	unsigned char on;
	struct h3_damage_flash flash;
	float intensity;
	long start_tick;
	long duration_ticks;
} damage_flashes[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

/* ---------- private code */

static int damage_response_log(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_DAMAGE_RESPONSE_LOG") && atoi(getenv("HALO_H3_DAMAGE_RESPONSE_LOG"));
	return on;
}

/* whether Halo 3's responses are shown (HALO_H3_DAMAGE_RESPONSE=0: the stand-ins' flashes, as before) */
static int damage_response_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H3_DAMAGE_RESPONSE");

		on = !setting || atoi(setting) != 0;
	}
	return on;
}

/* a response (a drdf of cache) into response: the first class for a shielded
player (type 0 or 2) and for an unshielded one (1 or 2), as
player_effect_start_response picks it */
static unsigned char damage_response_classes_read(struct h3_cache *cache, long response_tag, struct h3_damage_response *response)
{
	struct h3_cache_tag t;
	unsigned long classes = 0;
	long count = 0, i;
	int side;

	memset(response, 0, sizeof(*response));
	if (!cache || response_tag == NONE || !h3_cache_tag_get(cache, response_tag, &t) || t.group_tag != 'drdf' || !t.address ||
		!h3_cache_block(cache, t.address, RESPONSE_CLASS_SIZE, &count, &classes))
	{
		return FALSE;
	}
	response->read = TRUE;
	for (side = 0; side < 2; side++)
	{
		for (i = 0; i < count && i < MAXIMUM_CLASSES; i++)
		{
			unsigned long c = classes + RESPONSE_CLASS_SIZE * (unsigned long)i;
			short type = h3_cache_read16(cache, c + CLASS_TYPE);
			struct h3_damage_flash *flash = &response->flash[side];
			int k;

			/* (shielded: a class not of type 1; unshielded: not of type 0) */
			if ((side == 0 && type == 1) || (side == 1 && type == 0))
				continue;
			response->found[side] = TRUE;
			response->flags[side] = (unsigned short)h3_cache_read16(cache, c + CLASS_FLAGS);
			flash->type = h3_cache_read16(cache, c + CLASS_FLASH_TYPE);
			flash->priority = h3_cache_read16(cache, c + CLASS_FLASH_PRIORITY);
			flash->duration = h3_cache_readf(cache, c + CLASS_FLASH_DURATION);
			flash->transition = h3_cache_read16(cache, c + CLASS_FLASH_TRANSITION);
			flash->intensity = h3_cache_readf(cache, c + CLASS_FLASH_INTENSITY);
			for (k = 0; k < 4; k++)
				flash->color[k] = h3_cache_readf(cache, c + CLASS_FLASH_COLOR + 4 * (unsigned long)k);
			break;
		}
	}
	if (damage_response_log())
	{
		for (side = 0; side < 2; side++)
		{
			struct h3_damage_flash const *f = &response->flash[side];

			platform_log("h3 damage response: %s, %s: %s; flash type %d priority %d, %.2f s, transition %d, intensity %.2f, argb %.2f %.2f %.2f %.2f",
				h3_cache_tag_name(cache, response_tag), side ? "unshielded" : "shielded", response->found[side] ? "a class" : "no class",
				(int)f->type, (int)f->priority, f->duration, (int)f->transition, f->intensity, f->color[0], f->color[1], f->color[2], f->color[3]);
		}
	}
	return TRUE;
}

/* the globals' player information's response (a drdf of cache), NONE */
static long damage_response_player_tag(struct h3_cache *cache)
{
	long globals = cache ? h3_cache_find_tag(cache, 'matg', NULL) : NONE, count = 0;
	struct h3_cache_tag t;
	unsigned long elements = 0;

	if (globals == NONE || !h3_cache_tag_get(cache, globals, &t) || !t.address ||
		!h3_cache_block(cache, t.address + GLOBALS_PLAYER_INFORMATION, PLAYER_INFORMATION_SIZE, &count, &elements) || count < 1)
	{
		return NONE;
	}
	return h3_cache_reference(cache, elements + PLAYER_INFORMATION_DAMAGE_RESPONSE);
}

/* the response a damage effect (this engine's tag) has: the make's for it, else the globals' player response */
static struct h3_damage_response const *damage_response_for(long definition_index)
{
	char const *name = definition_index != NONE ? tag_get_name(definition_index) : NULL;
	long k;

	for (k = 0; name && k < damage_responses.count; k++)
	{
		if (!strcmp(damage_responses.names[k], name))
			return &damage_responses.responses[k];
	}
	return damage_responses.player.read ? &damage_responses.player : NULL;
}

/* player_effect_update_screen_flash: a flash taken unless the one on the
screen is of a higher priority and has longer left than the new one lasts, or
the new one is too faint to see */
static void damage_flash_start(short local_player_index, struct h3_damage_flash const *flash, float magnitude)
{
	long now = game_time_get();
	long left = damage_flashes[local_player_index].on ?
		damage_flashes[local_player_index].duration_ticks - (now - damage_flashes[local_player_index].start_tick) : 0;

	if ((damage_flashes[local_player_index].on && left > 0 && damage_flashes[local_player_index].flash.priority > flash->priority &&
		(float)left / (float)TICKS_PER_SECOND > flash->duration) || !(flash->intensity >= 0.0001f))
	{
		return;
	}
	damage_flashes[local_player_index].on = TRUE;
	damage_flashes[local_player_index].flash = *flash;
	damage_flashes[local_player_index].intensity = flash->intensity * magnitude;
	damage_flashes[local_player_index].start_tick = now;
	damage_flashes[local_player_index].duration_ticks = (long)(flash->duration * (float)TICKS_PER_SECOND);
}

/* ---------- public code */

unsigned char h3_damage_response_read(struct h3_cache *cache, long damage_tag, struct h3_damage_response *response)
{
	struct h3_cache_tag t;
	long response_tag = NONE;

	memset(response, 0, sizeof(*response));
	if (!cache)
		return FALSE;
	/* (player_effect_start: the damage effect's response, else the globals' player information's) */
	if (damage_tag != NONE && h3_cache_tag_get(cache, damage_tag, &t) && t.group_tag == 'jpt!' && t.address)
		response_tag = h3_cache_reference(cache, t.address + DAMAGE_EFFECT_DAMAGE_RESPONSE);
	if (response_tag == NONE)
		response_tag = damage_response_player_tag(cache);
	return damage_response_classes_read(cache, response_tag, response);
}

void h3_damage_response_clear(struct h3_cache *cache)
{
	memset(&damage_responses, 0, sizeof(damage_responses));
	if (cache)
		damage_response_classes_read(cache, damage_response_player_tag(cache), &damage_responses.player);
}

unsigned char h3_damage_response_add(char const *name, struct h3_damage_response const *response)
{
	long k;

	if (!name || !name[0] || strlen(name) >= NAME_SIZE || !response || !response->read)
		return FALSE;
	for (k = 0; k < damage_responses.count && strcmp(damage_responses.names[k], name); k++)
		;
	if (k >= MAXIMUM_RESPONSES)
		return FALSE;
	if (k == damage_responses.count)
	{
		strcpy(damage_responses.names[k], name);
		damage_responses.count++;
	}
	damage_responses.responses[k] = *response;
	return TRUE;
}

unsigned char h3_damage_response_hit(long player_index, long definition_index, float scale, float total_damage)
{
	short local_player_index;

	if (!damage_response_on())
		return FALSE;
	/* (a blast past its damage radius: area_of_effect_cause_damage's below 0, nothing) */
	if (player_index == NONE || total_damage < 0.0f)
		return TRUE;
	local_player_index = player_get(player_index)->local_player_index;
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return TRUE;
	damage_flashes[local_player_index].pending = TRUE;
	damage_flashes[local_player_index].definition_index = definition_index;
	damage_flashes[local_player_index].scale = scale;
	/* (unit_damage_aftermath_apply: the flash only for a hit that dealt damage) */
	damage_flashes[local_player_index].dealt = total_damage > 0.0f;
	return TRUE;
}

void h3_damage_response_update(short local_player_index)
{
	struct h3_damage_response const *response;
	struct unit_datum *unit;
	long player_index;
	int side;

	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return;
	/* (a flash from before the game's time went back - a new game, a film's seek -: gone) */
	if (damage_flashes[local_player_index].on && game_time_get() < damage_flashes[local_player_index].start_tick)
		damage_flashes[local_player_index].on = FALSE;
	if (!damage_flashes[local_player_index].pending)
		return;
	damage_flashes[local_player_index].pending = FALSE;
	if (!damage_response_on())
		return;
	player_index = local_player_get_player_index(local_player_index);
	unit = player_index != NONE && player_get(player_index)->unit_index != NONE ? unit_try_and_get(player_get(player_index)->unit_index) : NULL;
	response = damage_response_for(damage_flashes[local_player_index].definition_index);
	if (!unit || !response)
		return;
	/* (player_effect_start_response: the class for the shields as they are after the hit) */
	side = unit->object.shield_vitality > 0.0f ? 0 : 1;
	if (!response->found[side])
		return;
	if (damage_response_log())
	{
		struct h3_damage_flash const *f = &response->flash[side];

		platform_log("h3 damage response: %s hits local player %d (shield %.2f, %s): %s flash type %d, %.2f for %.2f s, argb %.2f %.2f %.2f %.2f",
			tag_get_name(damage_flashes[local_player_index].definition_index), (int)local_player_index, unit->object.shield_vitality,
			damage_flashes[local_player_index].dealt ? "damage dealt" : "no damage", response == &damage_responses.player ? "the player's" : "its own",
			(int)f->type, f->intensity * damage_flashes[local_player_index].scale, f->duration, f->color[0], f->color[1], f->color[2], f->color[3]);
	}
	if (damage_flashes[local_player_index].dealt)
		damage_flash_start(local_player_index, &response->flash[side], damage_flashes[local_player_index].scale);
}

unsigned char h3_damage_response_screen_flash(short local_player_index, struct render_screen_flash *flash)
{
	struct h3_damage_flash const *f;
	float left, intensity, alpha;
	long player_index;

	if (!damage_response_on() || local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return FALSE;
	flash->intensity = 0.0f;
	/* (a film's view that is not the watched player's own eyes - the free camera, following or orbiting him - or the
	eyes of a player other than the one whose hits are kept here: no flash, neither Halo 3's nor the engine's) */
	if (h3_theater_hides_first_person_weapon(local_player_index) || (local_player_index == 0 && h3_theater_first_person_view_unit() != NONE))
		return TRUE;
	player_index = local_player_get_player_index(local_player_index);
	if (player_index == NONE || player_get(player_index)->unit_index == NONE)
		damage_flashes[local_player_index].on = FALSE;
	if (!damage_flashes[local_player_index].on)
		return FALSE;
	f = &damage_flashes[local_player_index].flash;
	/* (player_effect_get_screen_flash: the transition over the time left, times the intensity; drawn between ticks) */
	left = (float)damage_flashes[local_player_index].duration_ticks -
		render_interpolation_ticks_since(game_time_get(), damage_flashes[local_player_index].start_tick);
	if (damage_flashes[local_player_index].duration_ticks > 0 && left <= 0.0f)
	{
		damage_flashes[local_player_index].on = FALSE;
		return FALSE;
	}
	intensity = damage_flashes[local_player_index].duration_ticks > 0 ?
		transition_function_evaluate(f->transition, left / (float)damage_flashes[local_player_index].duration_ticks) * damage_flashes[local_player_index].intensity :
		damage_flashes[local_player_index].intensity;
	intensity = PIN(intensity, 0.0f, 1.0f);
	alpha = PIN(f->color[0], 0.0f, 1.0f);
	/* (player_effect_render's blend for each type, as this engine's flashes draw: lighten adds the colour times the
	intensity over the view kept by one less the alpha times the intensity; tint keeps the view times one less the
	colour's complement times the intensity; max the greater) */
	flash->color.alpha = 0.0f;
	flash->color.red = f->color[1];
	flash->color.green = f->color[2];
	flash->color.blue = f->color[3];
	switch (f->type)
	{
	case FLASH_MULTIPLY:
	case FLASH_DOUBLE_MULTIPLY: /* (doubled in Halo 3: drawn as a multiply) */
		flash->type = RENDER_FLASH_TINT;
		flash->intensity = intensity;
		break;
	case FLASH_ALPHA_BLEND:
		flash->type = RENDER_FLASH_LIGHTEN;
		flash->color.red *= alpha;
		flash->color.green *= alpha;
		flash->color.blue *= alpha;
		flash->color.alpha = alpha;
		flash->intensity = intensity;
		break;
	case FLASH_MAXIMUM:
		flash->type = RENDER_FLASH_MAX;
		flash->color.alpha = alpha;
		flash->intensity = intensity;
		break;
	case FLASH_INVERSE_ALPHA_BLEND:
	{
		/* (the view kept by the alpha times the intensity's complement, the colour over the rest) */
		float kept = alpha * (1.0f - intensity);

		flash->type = RENDER_FLASH_LIGHTEN;
		flash->color.alpha = 1.0f;
		flash->intensity = 1.0f - kept;
		break;
	}
	case FLASH_ADDITIVE:
	case FLASH_MULTIPLY_ADD: /* (the view plus the colour times the view in Halo 3: drawn added) */
	default:
		flash->type = RENDER_FLASH_LIGHTEN;
		flash->intensity = intensity;
		break;
	}
	return TRUE;
}
