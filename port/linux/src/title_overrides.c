/*
TITLE_OVERRIDES.C

The table of settings a title needs different on a platform or renderer
(title_overrides.h), and putting them in place for the session as the
title and the renderer call for them (port_config.c's config_override).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "title_overrides.h"
#include "titles.h"
#include "port_config.h"
#include "platform.h"
#include "opensauce_postprocess.h"

#include <stdio.h>
#include <string.h>

/* ---------- the table */

/* (opensauce_postprocess_drawn as an entry's needed(): the map carries
post-processing and it is drawn here) */
static int opensauce_postprocessing_drawn(void)
{
	return opensauce_postprocess_drawn();
}

static const struct title_override title_overrides[] =
{
	/* The OpenSauce post-processing that reads depth (SPV3's VISR outlines,
	depth of field, ambient occlusion, depth fade) can't read a multisampled
	depth buffer on bgfx's Vulkan, Direct3D or OpenGL, only on Metal
	(opensauce_postprocess_bgfx.inl's bgpp_gbuffer_make), so MSAA leaves
	those effects out there. Anti-aliasing is off while the map's
	post-processing is drawn. Remove this entry when game issue #3005 is
	fixed. */
	{ TITLE_HALO1, TITLE_CONTENT_SPV3 | TITLE_CONTENT_OPENSAUCE, TITLE_PLATFORM_ANY,
	  TITLE_RENDERER_VULKAN | TITLE_RENDERER_D3D11 | TITLE_RENDERER_D3D12 | TITLE_RENDERER_BGFX_GL,
	  "display.anti_aliasing", "off", "OFF",
	  "the map's depth effects can't read multisampled depth on this renderer (#3005)",
	  opensauce_postprocessing_drawn },
};

#define NUMBER_OF_TITLE_OVERRIDES ((int)(sizeof(title_overrides) / sizeof(title_overrides[0])))

/* ---------- public code */

unsigned title_renderer_of_word(const char *word)
{
	static const struct
	{
		const char *word;
		unsigned renderer;
	} words[] =
	{
		{ "metal", TITLE_RENDERER_METAL },
		{ "vulkan", TITLE_RENDERER_VULKAN },
		{ "d3d11", TITLE_RENDERER_D3D11 },
		{ "d3d12", TITLE_RENDERER_D3D12 },
		{ "bgfx-gl", TITLE_RENDERER_BGFX_GL },
		{ "opengl", TITLE_RENDERER_OPENGL },
		{ "native-vulkan", TITLE_RENDERER_NATIVE_VULKAN },
	};
	size_t index;

	for (index = 0; word && index < sizeof(words) / sizeof(words[0]); index++)
	{
		if (!strcmp(word, words[index].word))
			return words[index].renderer;
	}
	return 0;
}

const struct title_override *title_override_at(int index)
{
	return index >= 0 && index < NUMBER_OF_TITLE_OVERRIDES ? &title_overrides[index] : NULL;
}

int title_override_matches(const struct title_override *entry, int title, unsigned content, unsigned platform,
	unsigned renderer)
{
	return (entry->title == TITLE_UNKNOWN || entry->title == title) && (!entry->content || (entry->content & content)) &&
		(entry->platforms & platform) && (entry->renderers & renderer);
}

void title_overrides_update(const char *renderer_word)
{
	/* (each entry's: whether it stands, and its row's note, which
	port_config.c keeps a pointer to) */
	static int applied[NUMBER_OF_TITLE_OVERRIDES];
	static char notes[NUMBER_OF_TITLE_OVERRIDES][64];
	int title = title_current(), index;
	unsigned content = title_overrides_content_now(), renderer = title_renderer_of_word(renderer_word);

	for (index = 0; index < NUMBER_OF_TITLE_OVERRIDES; index++)
	{
		const struct title_override *entry = &title_overrides[index];
		int wanted = title_override_matches(entry, title, content, TITLE_PLATFORM_NOW, renderer) &&
			(!entry->needed || entry->needed());

		if (wanted)
		{
			/* (the title in the note: SPV3 by name, any other by its map) */
			snprintf(notes[index], sizeof(notes[index]), "%s %s ON THIS RENDERER", entry->shown,
				content & TITLE_CONTENT_SPV3 ? "IN SPV3" : "FOR THIS MAP");
			if (!applied[index])
			{
				applied[index] = config_override(entry->key, entry->value, notes[index]);
				if (applied[index])
					platform_log("settings: %s = \"%s\" for this session on %s: %s", entry->key, entry->value,
						renderer_word, entry->reason);
			}
		}
		else if (applied[index])
		{
			applied[index] = 0;
			config_override_clear(entry->key);
			platform_log("settings: %s is the player's own again", entry->key);
		}
	}
}
