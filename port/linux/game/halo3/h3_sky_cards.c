/*
H3_SKY_CARDS.C

A Halo 3 sky's cards of light (h3_sky_cards.h), read from their render
methods: the postprocess block at 0x28 - its template at 0, its float
constants at 0x1C (one for each of the template's parameter names at 0x48,
in their order), its blend mode at 0x68 - and the template's options, the
numbers of its name (the seventh the self-illumination's).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "h3_sky_cards.h"
#include "../halo2/h3_cache.h"

#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	RENDER_METHOD_POSTPROCESS = 0x28,
	POSTPROCESS_SIZE = 0x8C,
	POSTPROCESS_CONSTANTS = 0x1C,
	POSTPROCESS_BLEND_MODE = 0x68,
	TEMPLATE_PARAMETER_NAMES = 0x48,
	BLEND_MODE_ADDITIVE = 1,
	OPTION_SELF_ILLUMINATION = 6,
	SELF_ILLUMINATION_SIMPLE = 1,
	SELF_ILLUMINATION_FROM_DIFFUSE = 4,
};

/* ---------- private code */

/* a template's option in a category, by its name's numbers
(..\_0_0_0_0_0_0_1_1_0..: the category's number after that many
underscores); -1 none */
static int template_option(
	char const *name,
	int category)
{
	char const *slash = name ? strrchr(name, '\\') : NULL;
	int i;

	name = slash ? slash + 1 : name;
	for (i = 0; name && *name == '_'; i++)
	{
		name++;
		if (i == category)
			return atoi(name);
		while (*name && *name != '_')
			name++;
	}
	return -1;
}

/* the render method's float parameter named name */
static boolean constant_read(
	struct h3_cache *cache,
	unsigned long postprocess,
	unsigned long template_address,
	char const *name,
	float value[4])
{
	long name_count, constant_count, i;
	unsigned long names, constants;

	if (!h3_cache_block(cache, template_address + TEMPLATE_PARAMETER_NAMES, 4, &name_count, &names) ||
		!h3_cache_block(cache, postprocess + POSTPROCESS_CONSTANTS, 0x10, &constant_count, &constants) || constant_count != name_count)
	{
		return FALSE;
	}
	for (i = 0; i < name_count; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * i)), name))
		{
			int k;

			for (k = 0; k < 4; k++)
				value[k] = h3_cache_readf(cache, constants + 0x10 * i + 4 * k);
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------- public code */

boolean h3_sky_card_light(
	struct h3_cache *cache,
	long tag,
	float light[3],
	float albedo[3])
{
	struct h3_cache_tag method, template_info;
	float colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, intensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float albedo_colour[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	unsigned long postprocess;
	long count, template_tag;
	int option, k;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &method) || method.group_tag != 'rmsh' || !method.address ||
		!h3_cache_block(cache, method.address + RENDER_METHOD_POSTPROCESS, POSTPROCESS_SIZE, &count, &postprocess) || count < 1 ||
		(long)h3_cache_read32(cache, postprocess + POSTPROCESS_BLEND_MODE) != BLEND_MODE_ADDITIVE)
	{
		return FALSE;
	}
	template_tag = h3_cache_reference(cache, postprocess);
	if (template_tag == NONE || !h3_cache_tag_get(cache, template_tag, &template_info) || !template_info.address)
		return FALSE;
	option = template_option(h3_cache_tag_name(cache, template_tag), OPTION_SELF_ILLUMINATION);
	if (option != SELF_ILLUMINATION_SIMPLE && option != SELF_ILLUMINATION_FROM_DIFFUSE)
		return FALSE;
	if (!constant_read(cache, postprocess, template_info.address, "self_illum_color", colour) ||
		!constant_read(cache, postprocess, template_info.address, "self_illum_intensity", intensity))
	{
		return FALSE;
	}
	/* (a render method with no albedo colour of its own: its albedo is its maps', times 1) */
	constant_read(cache, postprocess, template_info.address, "albedo_color", albedo_colour);
	for (k = 0; k < 3; k++)
	{
		light[k] = colour[k] > 0.0f && intensity[0] > 0.0f ? colour[k] * intensity[0] : 0.0f;
		albedo[k] = albedo_colour[k] > 0.0f ? albedo_colour[k] : 0.0f;
	}
	return TRUE;
}
