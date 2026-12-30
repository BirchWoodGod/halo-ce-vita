/*
LUA_CHIMERA_TEXT.C

Chimera's draw_text for mods' Lua scripts (lua_chimera_api.c registers it):
text a script asks for in a frame, drawn with the HUD's text drawing
(draw_string_set_draw_mode, rasterizer_draw_unicode_string) as the HUD's
messages are, then dropped. A script draws it again each frame it should
show, from its "preframe" or "frame" callback, as under Chimera.

draw_text(text, left, top, right, bottom, font, align, alpha, red, green,
blue): the box is in Halo PC's 640 by 480 screen, its sides stretched to a
wider screen as Chimera stretches them (lua_game.cpp). Here the screen is
the first local player's HUD safe zone (display.hud_safe_zone, the whole
view with "xbox"), so the text stays where the HUD's own text stays, and is
the size the HUD's text is. The font is a font tag's id or one of Chimera's
generic fonts: "console" (the terminal's), "system" (the menus'), "large"
(the HUD messages'), "small" (the split screen HUD messages'), "smaller"
(ui\gamespy, else small), "ticker" (ui\ticker, else console); any other name
is "console", as Chimera has it. align is "left", "right" or "center". In
the text, "|n" starts a new line one font's height down and "|l", "|r" and
"|c" align what follows in the same box, as Chimera's text does; a tab
("|t" or a tab character) starts what follows at the box's left.

A frame keeps 256 texts and 4,096 characters at most, 64 texts of each
script. Colors are held to 0 to 1 and boxes near the screen; a sandboxed
script's (a map's own) boxes stay inside the safe zone.

Adapted from Chimera (github.com/SnowyMouse/chimera, by Snowy Mouse, its
current developers Aerocatia and Cambidd, and its contributors): its
lua_game.cpp (lua_draw_text, by JerryBrick) and output/draw_text.cpp (the
generic fonts and the text's formatting, by Snowy Mouse), GPL-3.0-only.
Rewritten in C for this game's text drawing.

SPDX-FileCopyrightText: Snowy Mouse and the Chimera contributors
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-only
*/

#ifdef HALO_LUA

#include "cseries.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/players.h"
#include "interface/hud_definitions.h"
#include "interface/hud_draw.h"
#include "interface/interface.h"
#include "math/integer_math.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/font_group.h"

#include "lua_internal.h"
#include "lua_scripting.h"
#include "lua_twiddlings.h"

#include <stdio.h>
#include <string.h>

/* ---------- constants */

/* Halo PC's screen, which a script's box is in */
#define LUA_TEXT_SCREEN_WIDTH 640
#define LUA_TEXT_SCREEN_HEIGHT 480
/* the texts a frame keeps at most, and a text's characters */
#define LUA_TEXT_MAXIMUM_ENTRIES 256
#define LUA_TEXT_MAXIMUM_LENGTH 256
/* a script's texts in a frame at most, so that one script can't take the
others' room; and the characters of a frame's texts at most, which bounds
its draws */
#define LUA_TEXT_MAXIMUM_ENTRIES_PER_SCRIPT 64
#define LUA_TEXT_MAXIMUM_CHARACTERS 4096
/* how far outside Halo PC's screen a box may reach (a script's own scripts
may draw off the safe zone, as under Chimera; a sandboxed one, a map's
own, stays inside it) */
#define LUA_TEXT_BOX_MARGIN 640.0f

/* draw_string's justifications (as ui_widget.c and hud_messaging.c have them) */
enum
{
	_text_justification_left,
	_text_justification_right,
	_text_justification_center
};

/* Chimera's generic fonts (draw_text.hpp) */
enum lua_text_font
{
	_lua_text_font_console,
	_lua_text_font_system,
	_lua_text_font_small,
	_lua_text_font_large,
	_lua_text_font_smaller,
	_lua_text_font_ticker,
	_lua_text_font_tag
};

/* ---------- types */

struct lua_text
{
	wchar_t text[LUA_TEXT_MAXIMUM_LENGTH];
	/* the box, in Halo PC's screen */
	real left, top, right, bottom;
	enum lua_text_font font;
	long font_tag;
	short justification;
	real_argb_color color;
	/* a sandboxed script's: drawn no further than the safe zone */
	boolean sandbox;
};

/* ---------- globals */

/* (hud_messaging.c) */
extern struct hud_messaging_parameters_definition *hud_msg_def;

static struct lua_text lua_texts[LUA_TEXT_MAXIMUM_ENTRIES];
static short lua_text_count;
/* this frame's texts of each script, and characters of all of them */
static short lua_text_script_counts[LUA_MAXIMUM_SCRIPTS];
static long lua_text_characters;

/* ---------- private code */

/* a number a script gives, NaN as 0, held to [minimum, maximum] */
static real lua_text_number(
	lua_State *state,
	int argument,
	real minimum,
	real maximum)
{
	lua_Number value = luaL_checknumber(state, argument);

	if (value != value)
		return 0.0f;
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return (real)value;
}

static enum lua_text_font lua_text_font_from_name(
	char const *name)
{
	if (!strcmp(name, "system"))
		return _lua_text_font_system;
	if (!strcmp(name, "small"))
		return _lua_text_font_small;
	if (!strcmp(name, "smaller"))
		return _lua_text_font_smaller;
	if (!strcmp(name, "large"))
		return _lua_text_font_large;
	if (!strcmp(name, "ticker"))
		return _lua_text_font_ticker;
	return _lua_text_font_console;
}

/* a generic font's tag (Chimera's get_generic_font), NONE for none */
static long lua_text_font_index(
	enum lua_text_font font,
	long font_tag)
{
	long index = NONE;

	switch (font)
	{
	case _lua_text_font_tag:
		return font_tag;
	case _lua_text_font_smaller:
		index = tag_loaded(FONT_GROUP_TAG, "ui\\gamespy");
		return index != NONE ? index : lua_text_font_index(_lua_text_font_small, NONE);
	case _lua_text_font_ticker:
		index = tag_loaded(FONT_GROUP_TAG, "ui\\ticker");
		return index != NONE ? index : lua_text_font_index(_lua_text_font_console, NONE);
	case _lua_text_font_system:
		return interface_get_tag_index(_interface_font_system);
	case _lua_text_font_large:
		return hud_msg_def ? hud_msg_def->single_player_font.index : NONE;
	case _lua_text_font_small:
		if (hud_msg_def && hud_msg_def->multi_player_font.index != NONE)
			return hud_msg_def->multi_player_font.index;
		return lua_text_font_index(_lua_text_font_large, NONE);
	default:
		return interface_get_tag_index(_interface_font_terminal);
	}
}

/* a font tag's id a script gives (get_tag's tag + 0xC): TRUE when it is a
font of the loaded map's */
static boolean lua_text_font_tag_valid(
	long font_tag)
{
	unsigned int instance = twiddlings_tag_instance_address(font_tag);
	unsigned int group = 0;

	return instance && twiddlings_read(instance, &group, sizeof(group)) && group == FONT_GROUP_TAG;
}

static short lua_text_line_height(
	long font_index)
{
	struct font_header const *font = font_definition_get(font_index);

	return (short)(font->ascending_height + font->descending_height + font->leading_height);
}

/* a part of a text in its box, from start up to end (Chimera's
handle_formatting's parts): a line that starts in the box is drawn whole,
as Halo PC draws it, even when the box is less than a line high (scripts
give 15 for a font taller than that) */
static void lua_text_draw_part(
	wchar_t const *text,
	long start,
	long end,
	rectangle2d const *box,
	rectangle2d const *clip,
	short line_height,
	short justification,
	long font_index,
	real_argb_color const *color)
{
	wchar_t part[LUA_TEXT_MAXIMUM_LENGTH];
	long length = MIN(end - start, (long)NUMBEROF(part) - 1);
	rectangle2d bounds = *box;

	if (length <= 0 || box->y1 <= box->y0)
		return;
	bounds.y1 = MAX(bounds.y1, (short)(bounds.y0 + line_height));
	memcpy(part, text + start, length * sizeof(wchar_t));
	part[length] = 0;
	draw_string_set_draw_mode(font_index, NONE, justification, 0, color);
	rasterizer_draw_unicode_string(&bounds, clip, NULL, 0, part);
}

static void lua_text_draw(
	struct lua_text const *entry,
	rectangle2d const *screen)
{
	long font_index = lua_text_font_index(entry->font, entry->font_tag);
	real width = (real)(screen->x1 - screen->x0) / LUA_TEXT_SCREEN_WIDTH;
	real height = (real)(screen->y1 - screen->y0) / LUA_TEXT_SCREEN_HEIGHT;
	short justification = entry->justification;
	rectangle2d const *clip = entry->sandbox ? screen : NULL;
	short line_height;
	rectangle2d box;
	long start = 0;
	long index;

	if (font_index == NONE)
		return;
	line_height = lua_text_line_height(font_index);
	box.x0 = (short)(screen->x0 + entry->left * width);
	box.x1 = (short)(screen->x0 + entry->right * width);
	box.y0 = (short)(screen->y0 + entry->top * height);
	box.y1 = (short)(screen->y0 + entry->bottom * height);
	for (index = 0; entry->text[index]; index++)
	{
		wchar_t character = entry->text[index];
		wchar_t control = 0;

		if (character == L'\t')
			control = L't';
		else if (character == L'|')
		{
			switch (entry->text[index + 1])
			{
			case L'n':
			case L'r':
			case L'l':
			case L'c':
			case L't':
				control = entry->text[index + 1];
				break;
			}
		}
		if (!control)
			continue;
		lua_text_draw_part(entry->text, start, index, &box, clip, line_height, justification, font_index,
			&entry->color);
		switch (control)
		{
		case L'n':
			box.y0 = (short)(box.y0 + line_height);
			justification = entry->justification;
			break;
		case L'r':
			justification = _text_justification_right;
			break;
		case L'l':
		case L't':
			justification = _text_justification_left;
			break;
		case L'c':
			justification = _text_justification_center;
			break;
		}
		if (character == L'|')
			index++;
		start = index + 1;
	}
	lua_text_draw_part(entry->text, start, index, &box, clip, line_height, justification, font_index, &entry->color);
}

/* ---------- public code */

/* draw_text(text, left, top, right, bottom, font, align, alpha, red, green,
blue) (Chimera's lua_game.cpp): drawn this frame */
int lua_chimera_draw_text(
	lua_State *state)
{
	struct lua_text entry;
	struct lua_script *script = lua_script_from_state(state);
	long slot = (long)(script - lua_scripts);
	char const *text;
	char const *align;
	real margin_x = script->sandbox ? 0.0f : LUA_TEXT_BOX_MARGIN;
	real margin_y = script->sandbox ? 0.0f : LUA_TEXT_BOX_MARGIN * LUA_TEXT_SCREEN_HEIGHT / LUA_TEXT_SCREEN_WIDTH;
	long index;

	if (lua_gettop(state) != 11)
		return luaL_error(state, "wrong number of arguments in %s", "draw_text");
	text = luaL_checkstring(state, 1);
	/* (held near the screen, so they fit the screen's coordinates; a map's
	script's inside the safe zone) */
	entry.left = lua_text_number(state, 2, -margin_x, LUA_TEXT_SCREEN_WIDTH + margin_x);
	entry.top = lua_text_number(state, 3, -margin_y, LUA_TEXT_SCREEN_HEIGHT + margin_y);
	entry.right = lua_text_number(state, 4, -margin_x, LUA_TEXT_SCREEN_WIDTH + margin_x);
	entry.bottom = lua_text_number(state, 5, -margin_y, LUA_TEXT_SCREEN_HEIGHT + margin_y);
	entry.font_tag = NONE;
	if (lua_type(state, 6) == LUA_TNUMBER)
	{
		entry.font = _lua_text_font_tag;
		entry.font_tag = (long)(unsigned long)(lua_Unsigned)luaL_checkinteger(state, 6);
		if (!lua_text_font_tag_valid(entry.font_tag))
			return luaL_error(state, "invalid font tag in draw_text");
	}
	else
	{
		entry.font = lua_text_font_from_name(luaL_checkstring(state, 6));
	}
	align = luaL_checkstring(state, 7);
	if (!strcmp(align, "left"))
		entry.justification = _text_justification_left;
	else if (!strcmp(align, "right"))
		entry.justification = _text_justification_right;
	else if (!strcmp(align, "center"))
		entry.justification = _text_justification_center;
	else
		return luaL_error(state, "invalid alignment in draw_text");
	/* (0 to 1, as the text's drawing takes them) */
	entry.color.alpha = lua_text_number(state, 8, 0.0f, 1.0f);
	entry.color.red = lua_text_number(state, 9, 0.0f, 1.0f);
	entry.color.green = lua_text_number(state, 10, 0.0f, 1.0f);
	entry.color.blue = lua_text_number(state, 11, 0.0f, 1.0f);
	for (index = 0; text[index] && index < (long)NUMBEROF(entry.text) - 1; index++)
		entry.text[index] = (wchar_t)(unsigned char)text[index];
	entry.text[index] = 0;
	if (lua_text_count >= LUA_TEXT_MAXIMUM_ENTRIES || lua_text_characters + index > LUA_TEXT_MAXIMUM_CHARACTERS)
	{
		lua_log_once("draw_text full", "%s: draw_text: more than %d texts or %d characters in a frame; the rest are "
			"not drawn", script->name, LUA_TEXT_MAXIMUM_ENTRIES, LUA_TEXT_MAXIMUM_CHARACTERS);
		return 0;
	}
	if (slot >= 0 && slot < LUA_MAXIMUM_SCRIPTS)
	{
		if (lua_text_script_counts[slot] >= LUA_TEXT_MAXIMUM_ENTRIES_PER_SCRIPT)
		{
			char key[96];

			snprintf(key, sizeof(key), "draw_text script %s", script->name);
			lua_log_once(key, "%s: draw_text: more than %d texts in a frame; the rest are not drawn", script->name,
				LUA_TEXT_MAXIMUM_ENTRIES_PER_SCRIPT);
			return 0;
		}
		lua_text_script_counts[slot]++;
	}
	entry.sandbox = script->sandbox;
	lua_text_characters += index;
	lua_texts[lua_text_count++] = entry;
	return 0;
}

void lua_chimera_text_clear(
	void)
{
	lua_text_count = 0;
	lua_text_characters = 0;
	memset(lua_text_script_counts, 0, sizeof(lua_text_script_counts));
}

void lua_scripting_draw_text(
	short local_player_index)
{
	rectangle2d screen;
	short index;

	if (!lua_text_count || local_player_index != local_player_get_next(NONE))
		return;
	/* (as the HUD's messages are placed: the safe zone, in the view's own
	coordinates) */
	hud_safe_zone_bounds(&screen);
	offset_rectangle2d(&screen, (short)-render.camera.viewport_bounds.x0, (short)-render.camera.viewport_bounds.y0);
	for (index = 0; index < lua_text_count; index++)
		lua_text_draw(&lua_texts[index], &screen);
}

#endif
