/*
CINEMATICS.C

symbols in this file:
000813F0 0040:
	_cinematic_initialize (0000)
00081430 0010:
	_cinematic_dispose (0000)
00081440 0030:
	_cinematic_initialize_for_new_map (0000)
00081470 0020:
	_cinematic_dispose_from_old_map (0000)
00081490 0040:
	_cinematic_start (0000)
000814D0 0010:
	_cinematic_can_be_skipped (0000)
000814E0 0010:
	_cinematic_skip_start (0000)
000814F0 0010:
	_cinematic_skip_stop (0000)
00081500 0030:
	_cinematic_show_letterbox (0000)
00081530 0150:
	_draw_quad (0000)
00081680 0020:
	_cinematic_force_title (0000)
000816A0 0020:
	_cinematic_suppress_bsp_object_creation (0000)
000816C0 0050:
	_cinematic_stop (0000)
00081710 0010:
	_cinematic_in_progress (0000)
00081720 0090:
	_cinematic_set_title_delayed (0000)
000817B0 0500:
	_cinematic_render (0000)
00081CB0 0020:
	_cinematic_set_title (0000)
002589FC 0012:
	??_C@_0BC@NGABDHNK@cinematic_globals?$AA@ (0000)
00258A10 0025:
	??_C@_0CF@PIGNLDBH@c?3?2halo?2SOURCE?2cutscene?2cinemati@ (0000)
00258A38 0012:
	??_C@_0BC@PJBLDLNO@cinematic?5globals?$AA@ (0000)
00258A4C 0032:
	??_C@_0DC@GMMMKPOA@no?5free?5chapter?5title?5slots?5to?5d@ (0000)
00258A80 0004:
	__real@3e000000 (0000)
00435CA0 0004:
	_cinematic_globals (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "cinematics.h"
#include "map_kind.h" /* port: port/linux/include/map_kind.h */
#include "ai/ai.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "cache/cache_files.h"
#include "editor/editor_stubs.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "interface/ui_widget.h"
#include "items/projectiles.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_cinematics.h"
#include "render/render.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "text/text_group.h"
#include "mcc_hud_draw.h" /* port: port/common/mcc/game/mcc_hud_draw.c */
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */

/* ---------- constants */

enum
{
	MAXIMUM_QUEUED_CINEMATIC_TITLES = 4,
};

/* ---------- macros */

/* ---------- structures */

struct scenario_cutscene_title
{
	long flags;
	char name[TAG_STRING_LENGTH+1];
	long pad24;
	rectangle2d bounds;
	short text_index;
	word style;
	word justification;
	word pad36;
	unsigned long text_flags;
	pixel32 foreground_color;
	pixel32 shadow_color;
	real fade_in_time;
	real up_time;
	real fade_out_time;
	byte unused50[0x10];
};

typedef char verify_scenario_cutscene_title_size[
	sizeof(struct scenario_cutscene_title) == 0x60 ? 1 : -1];
typedef char verify_scenario_cutscene_title_name_offset[
	offsetof(struct scenario_cutscene_title, name) == 0x04 ? 1 : -1];
typedef char verify_scenario_cutscene_title_bounds_offset[
	offsetof(struct scenario_cutscene_title, bounds) == 0x28 ? 1 : -1];
typedef char verify_scenario_cutscene_title_fade_offset[
	offsetof(struct scenario_cutscene_title, fade_in_time) == 0x44 ? 1 : -1];
typedef char verify_hud_global_single_player_font_offset[
	offsetof(struct hud_globals_definition, messaging.single_player_font.index) == 0x54 ? 1 : -1];
typedef char verify_hud_global_default_title_bounds_offset[
	offsetof(struct hud_globals_definition, defaults.default_title_bounds) == 0x2DC ? 1 : -1];

/* ---------- prototypes */

/* ---------- globals */

struct cinematic_global_data *cinematic_globals = NULL;

/* ---------- public code */

void cinematic_initialize(
	void)
{
	cinematic_globals = game_state_malloc(
		"cinematic globals",
		NULL,
		sizeof(*cinematic_globals));
	match_assert(
		"c:\\halo\\SOURCE\\cutscene\\cinematics.c",
		24,
		cinematic_globals);

	return;
}

void cinematic_dispose(
	void)
{
	return;
}

void cinematic_initialize_for_new_map(
	void)
{
	csmemset(cinematic_globals, 0, sizeof(*cinematic_globals));
	csmemset(
		cinematic_globals->queued_titles,
		NONE,
		sizeof(cinematic_globals->queued_titles));

	return;
}

/* port: whether the checkpoint a skip goes back to exists. A skip reverts to
the checkpoint cinematic_skip_start's script takes; any game_save during the
cutscene replaced it (a level's "save whenever safe" loop, a50's and b40's
general_save, c20's, d20's and d40's), and a skip then came back past the
script's game_reverted test, partway into the cutscene, and the rest of it
played again (OpenCE #684: Mercury Rising's intro). Once that checkpoint
exists, other saves are held until the cutscene ends (main_save_map_private).
Not kept in the game state: a revert or a load while the cutscene can be
skipped is its checkpoint coming back */
static boolean cinematic_skip_checkpoint_taken = FALSE;

void cinematic_skip_start(
	void)
{
	cinematic_globals->can_be_skipped = TRUE;
	/* port: (the next cutscene's own checkpoint is never held) */
	cinematic_skip_checkpoint_taken = FALSE;

	return;
}

/* port: whether the save asked for is held: in a skippable cutscene whose
checkpoint exists. Xbox content keeps the retail game's saves (keep-it-halo),
but in network co-op, which the Xbox never had */
boolean cinematic_port_skip_holds_saves(
	void)
{
	return cinematic_globals && cinematic_globals->can_be_skipped && cinematic_skip_checkpoint_taken &&
		(!map_kind_is(MAP_KIND_XBOX) || network_coop_active());
}

void cinematic_port_skip_note_saved(
	void)
{
	if (cinematic_globals && cinematic_globals->can_be_skipped)
		cinematic_skip_checkpoint_taken = TRUE;

	return;
}

void cinematic_port_skip_note_loaded(
	void)
{
	cinematic_skip_checkpoint_taken = cinematic_globals && cinematic_globals->can_be_skipped;

	return;
}

void cinematic_skip_stop(
	void)
{
	cinematic_globals->can_be_skipped = FALSE;

	return;
}

void cinematic_dispose_from_old_map(
	void)
{
	cinematic_globals->show_letterbox = FALSE;
	cinematic_globals->in_progress = FALSE;

	return;
}

void cinematic_start(
	void)
{
	player_input_enable(FALSE);
	ai_globals_dialogue_triggers_enabled(FALSE);
	cinematic_globals->show_letterbox = TRUE; HALO2_HOOK_CINEMATIC_LETTERBOX(cinematic_globals->show_letterbox);
	cinematic_globals->letterbox_last_game_time = game_time_get();
	cinematic_globals->in_progress = TRUE;
	projectiles_delete_all();

	return;
}

boolean cinematic_can_be_skipped(
	void)
{
	return cinematic_globals->can_be_skipped;
}

void cinematic_show_letterbox(
	boolean show)
{
	cinematic_globals->show_letterbox = show;
	if (show)
	{
		cinematic_globals->letterbox_last_game_time = game_time_get();
	}

	return;
}

void cinematic_force_title(
	unsigned short title_index)
{
	cinematic_globals->queued_titles[0].title_index = title_index;
	cinematic_globals->queued_titles[0].time = 0;

	return;
}

void cinematic_suppress_bsp_object_creation(
	boolean suppress)
{
	cinematic_globals->suppress_bsp_object_creation = suppress;

	return;
}

boolean cinematic_in_progress(
	void)
{
	return cinematic_globals->in_progress;
}

void cinematic_stop(
	void)
{
	cinematic_globals->show_letterbox = FALSE;
	player_input_enable(TRUE);
	ai_globals_dialogue_triggers_enabled(TRUE);
	cinematic_globals->in_progress = FALSE;
	rasterizer_screen_effects_initialize_for_new_map();
	if (global_rasterizer_model_ambient_reflection_tint)
	{
		csmemset(
			global_rasterizer_model_ambient_reflection_tint,
			0,
			sizeof(*global_rasterizer_model_ambient_reflection_tint));
	}
	rasterizer_set_near_clip_distance(0.0f);
	display_errors_deferred_until_cinematic_stop();

	return;
}

void cinematic_set_title_delayed(
	short title_index,
	real delay)
{
	short title_slot_index;

	network_coop_note_title(title_index, delay);
	for (title_slot_index = 0;
		title_slot_index < MAXIMUM_QUEUED_CINEMATIC_TITLES &&
		cinematic_globals->queued_titles[title_slot_index].title_index != NONE;
		title_slot_index++);

	if (title_slot_index < MAXIMUM_QUEUED_CINEMATIC_TITLES)
	{
		cinematic_globals->queued_titles[title_slot_index].title_index = title_index;
		cinematic_globals->queued_titles[title_slot_index].time =
			(short)-fast_ftol(delay * TICKS_PER_SECOND);
	}
	else
	{
		struct scenario_cutscene_title *title = TAG_BLOCK_GET_ELEMENT(
			&global_scenario_get()->cutscene_chapter_titles,
			title_index,
			struct scenario_cutscene_title);
		error(
			_error_silent,
			"no free chapter title slots to display title '%s'",
			title->name);
	}

	return;
}

/* port: when a title starts to fade out. Halo counts the up time from the
title's start; Stubbs the Zombie (stubbs_mode.c) counts it after the fade
in, so its titles end at fade in + up + fade out */
static real cinematic_title_fade_out_start(
	struct scenario_cutscene_title const *title)
{
	if (stubbs_mode_active())
		return title->fade_in_time + title->up_time;
	return title->up_time;
}

/* port: (Stubbs) the picture a title shows: Stubbs's titles carry a bitmap
reference, kept in the unused bytes at 0x50 (stubbs_mode.c); NONE for a
title of text */
static long cinematic_title_picture(
	struct scenario_cutscene_title const *title)
{
	struct tag_reference reference;

	if (!stubbs_mode_active())
		return NONE;
	memcpy(&reference, title->unused50, sizeof(reference));
	if (reference.group_tag != BITMAP_GROUP_TAG || reference.index == NONE ||
		tag_get_group_tag(reference.index) != BITMAP_GROUP_TAG)
	{
		return NONE;
	}
	return reference.index;
}

/* port: (Stubbs) a title's picture over the window: the first bitmap of
its group at the window's height and 4:3 (Stubbs's screen), centered, the
rest of a wider window black. Faded as the text is */
static void cinematic_title_picture_draw(
	long bitmap_group_index,
	real fade_amount)
{
	struct bitmap_group *group = bitmap_group_get(bitmap_group_index);
	struct bitmap_data *bitmap;
	rectangle2d const *window = &render.camera.viewport_bounds;
	struct dynamic_screen_vertex vertices[NUMBER_OF_POINTS_PER_RECTANGLE];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	pixel32 alpha;
	real width, x0, x1;
	short vertex_index;

	if (!group || group->bitmaps.count < 1 || window->y1 <= window->y0)
		return;
	bitmap = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, 0, struct bitmap_data);
	alpha = (pixel32)PIN(fast_ftol(fade_amount * 255.0f), 0, 255) << 24;
	width = MIN((real)(window->y1 - window->y0) * 4.0f / 3.0f, (real)(window->x1 - window->x0));
	x0 = (real)(window->x0 + window->x1) * 0.5f - width * 0.5f;
	x1 = x0 + width;
	if (x0 > (real)window->x0 + 0.5f)
	{
		rectangle2d bar = *window;

		bar.x1 = (short)fast_ftol(x0);
		draw_quad(&bar, alpha);
		bar.x0 = (short)fast_ftol(x1);
		bar.x1 = window->x1;
		draw_quad(&bar, alpha);
	}
	for (vertex_index = 0; vertex_index < NUMBER_OF_POINTS_PER_RECTANGLE; vertex_index++)
	{
		real u = ((vertex_index + 1) & 2) ? 1.0f : 0.0f;
		real v = vertex_index > 1 ? 1.0f : 0.0f;

		vertices[vertex_index].position.x = u ? x1 : x0;
		vertices[vertex_index].position.y = v ? (real)window->y1 : (real)window->y0;
		vertices[vertex_index].texture_coordinates.u = u;
		vertices[vertex_index].texture_coordinates.v = v;
		vertices[vertex_index].color = alpha | 0x00FFFFFF;
	}
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_scale[0].i = parameters.map_scale[0].j =
		parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.meter_parameters = NULL;
	parameters.point_sampled = FALSE;
	parameters.framebuffer_blend_function = 0; /* alpha blend, as draw_quad */
	parameters.map[0] = bitmap;
	rasterizer_globals.current_lock_operation = _rasterizer_lock_cinematics;
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
	rasterizer_globals.current_lock_operation = _rasterizer_lock_none;
}

/* port: whether a title holds on screen: in Stubbs mode one whose up time
is 0 stays once faded in, until cinematic_clear_title moves its time on
(stubbs_functions.c) */
static boolean cinematic_title_holding(
	struct scenario_cutscene_title const *title,
	short time)
{
	return stubbs_mode_active() && title->up_time == 0.0f && (real)time <= title->fade_in_time;
}

/* port: how far an edge of a title's bounds (in 640 columns) moves on a
screen extra columns wider: one left of the middle keeps its distance to the
left side, one right of it to the right side, one at the middle stays there */
static short cinematic_title_edge_shift(
	short x,
	short extra)
{
	return x < 320 ? 0 : x > 320 ? extra : (short)(extra / 2);
}

/* port: draw_string cuts the text at its box's bottom, and a title's box can
end above the font's descenders: the chapter titles' box on b40 is 19 rows,
and the HUD's title font has 17 above the baseline and 4 below, so the tail
of a g, y or p was cut off (the "g" of "Rolling Thunder"). The bottom moves
down to the descenders of the last line that starts in the box, never far
enough to let another line in, so the text stays where it was and no line is
added or lost */
static void cinematic_title_fit_descenders(
	rectangle2d *bounds,
	long font_index,
	short style)
{
	struct font_header *font;
	long styled_font_index = font_index;
	short line_height;
	short first_baseline;
	short last_baseline;

	if (style != _text_style_plain && style >= 0 && style < NUMBER_OF_TEXT_STYLES &&
		font_definition_get(font_index)->style_fonts[style].index != NONE)
	{
		styled_font_index = font_definition_get(font_index)->style_fonts[style].index;
	}
	font = font_definition_get(styled_font_index);

	line_height = (short)(font->leading_height + font->descending_height + font->ascending_height);
	first_baseline = (short)(bounds->y0 + font->ascending_height);
	if (font->descending_height <= 0 || line_height <= font->descending_height || first_baseline >= bounds->y1)
		return;

	last_baseline = (short)(first_baseline + (bounds->y1 - 1 - first_baseline) / line_height * line_height);
	bounds->y1 = MAX(bounds->y1, (short)(last_baseline + font->descending_height));
}

void cinematic_render(
	void)
{
	if ((cinematic_globals->show_letterbox ||
		cinematic_globals->letterbox_amount > 0.0f) &&
		!ui_widgets_active())
	{
		long game_time;
		long elapsed_ticks;
		real letterbox_amount;

		game_time = game_time_get();
		elapsed_ticks =
			game_time - cinematic_globals->letterbox_last_game_time;
		cinematic_globals->letterbox_last_game_time = game_time;
		if (cinematic_globals->show_letterbox)
		{
			cinematic_globals->letterbox_amount +=
				(real)elapsed_ticks * (1.0f / (real)TICKS_PER_SECOND);
			letterbox_amount =
				MIN(cinematic_globals->letterbox_amount, 1.0f);
		}
		else
		{
			cinematic_globals->letterbox_amount =
				cinematic_globals->letterbox_amount -
				(real)elapsed_ticks * (1.0f / (real)TICKS_PER_SECOND);
			letterbox_amount =
				MAX(cinematic_globals->letterbox_amount, 0.0f);
		}

		cinematic_globals->letterbox_amount = letterbox_amount;

		if (cinematic_globals->letterbox_amount > 0.0f)
		{
			rectangle2d bar;
			real bar_height;
			real viewport_height;

			bar_height = cinematic_globals->letterbox_amount * 0.125f;
			viewport_height = (real)(
				render.camera.viewport_bounds.y1 -
				render.camera.viewport_bounds.y0);

			bar.x0 = (short)fast_ftol((real)render.camera.viewport_bounds.x0);
			bar.x1 = (short)fast_ftol((real)render.camera.viewport_bounds.x1);
			bar.y0 = (short)fast_ftol((real)render.camera.viewport_bounds.y0);
			bar_height *= viewport_height;
			bar.y1 = (short)fast_ftol(
				(real)render.camera.viewport_bounds.y0 + bar_height);
			draw_quad(&bar, 0xFF000000);

			bar.x0 = (short)fast_ftol((real)render.camera.viewport_bounds.x0);
			bar.x1 = (short)fast_ftol((real)render.camera.viewport_bounds.x1);
			bar.y0 = (short)fast_ftol(
				(real)render.camera.viewport_bounds.y1 - bar_height);
			bar.y1 = (short)fast_ftol((real)render.camera.viewport_bounds.y1);
			draw_quad(&bar, 0xFF000000);
		}
	}

	{
		short title_slot_index;

		for (title_slot_index = 0;
			title_slot_index < MAXIMUM_QUEUED_CINEMATIC_TITLES;
			title_slot_index++)
		{
			struct cinematic_title *active_title;
			struct scenario_cutscene_title *title;
			struct string_list *string_list;
			rectangle2d const *title_bounds;
			long font_index;
			long help_text_tag_index;
			long picture_index;
			real fade_amount;

			active_title =
				&cinematic_globals->queued_titles[title_slot_index];

			if (active_title->title_index == NONE)
				continue;

			font_index = hud_globals->messaging.single_player_font.index;
			if (font_index == NONE)
				continue;

			title = TAG_BLOCK_GET_ELEMENT(
				&global_scenario_get()->cutscene_chapter_titles,
				active_title->title_index,
				struct scenario_cutscene_title);

			/* port: (Stubbs) a picture instead of text, then its time as a
			text title's */
			picture_index = cinematic_title_picture(title);
			if (picture_index != NONE)
			{
				if (!ui_widgets_active() && active_title->time >= 0)
				{
					real title_time = (real)active_title->time;

					fade_amount = 1.0f;
					if (title_time < title->fade_in_time)
						fade_amount = title_time / title->fade_in_time;
					else if (title_time > cinematic_title_fade_out_start(title) && title->fade_out_time > 0.0f)
						fade_amount = 1.0f - (title_time - cinematic_title_fade_out_start(title)) / title->fade_out_time;
					cinematic_title_picture_draw(picture_index, PIN(fade_amount, 0.0f, 1.0f));
				}
				goto picture_done;
			}

			help_text_tag_index =
				global_scenario_get()->ingame_help_text.index;
			if (help_text_tag_index == NONE)
				continue;

			string_list =
				unicode_string_list_definition_get(help_text_tag_index);
			if (title->text_index < 0 ||
				title->text_index >= string_list->strings.count)
			{
				continue;
			}

			title_bounds = &title->bounds;
			fade_amount = 1.0f;
			if (title_bounds->x1 == title_bounds->x0 ||
				title_bounds->y1 == title_bounds->y0)
			{
				title_bounds = &hud_globals->defaults.default_title_bounds;
			}

			if (!game_in_editor())
			{
				real title_time = (real)active_title->time;

				if (title_time < title->fade_in_time)
				{
					fade_amount =
						title_time / title->fade_in_time;
				}
				else if (title_time > cinematic_title_fade_out_start(title))
				{
					fade_amount =
						1.0f -
						(title_time - cinematic_title_fade_out_start(title)) /
						title->fade_out_time;
				}

				fade_amount = PIN(fade_amount, 0.0f, 1.0f);
			}

			/* port: not drawn over a menu, as the letterbox is not (the
			fullscreen overlays come after the players' windows and their
			menus); the title's time goes on as before */
			if (!ui_widgets_active())
			{
				real_argb_color text_color;
				long shadow_alpha;

				pixel32_to_real_argb_color(
					title->foreground_color,
					&text_color);
				text_color.alpha *= fade_amount;

				if (fabs(text_color.red - 1.0f) < _real_epsilon &&
					fabs(text_color.green - 1.0f) < _real_epsilon &&
					fabs(text_color.blue - 1.0f) < _real_epsilon)
				{
					text_color.red = MIN(text_color.red, 0.8f);
					text_color.green = MIN(text_color.green, 0.8f);
					text_color.blue = MIN(text_color.blue, 0.8f);
				}

				draw_string_set_draw_mode(
					font_index,
					title->style - 1,
					title->justification,
					title->text_flags,
					&text_color);

				shadow_alpha = PIN(
					fast_ftol(
						(real)(long)(byte)(title->shadow_color >> 24) *
						fade_amount),
					0,
					255);

				rasterizer_text_set_shadow_color(
					((pixel32)shadow_alpha << 24) |
					(title->shadow_color & 0x00FFFFFF));

				{
					/* port: the bounds are for 640 columns. On a wider screen
					each side of them keeps its distance to the nearer side of
					the screen, as the HUD's elements keep theirs to the corner
					they are anchored to: the chapter titles (0 to 597, right
					justified) stay at the lower right, the subtitles that are
					left justified at the left */
					static rectangle2d wide_bounds;
					short extra = (short)(halo_screen_width() - 640);

					wide_bounds = *title_bounds;
					wide_bounds.x0 += cinematic_title_edge_shift(title_bounds->x0, extra);
					wide_bounds.x1 += cinematic_title_edge_shift(title_bounds->x1, extra);
					/* port: MCC title layout uses the final screen anchor. */
					mcc_hud_title_bounds(&wide_bounds, title->justification, title->text_flags);
					cinematic_title_fit_descenders(&wide_bounds, font_index, (short)(title->style - 1));
					/* port: an MCC title past the bottom moves up to fit */
					mcc_hud_title_fit(&wide_bounds, mcc_hud_title_text(unicode_string_list_get_string(
						help_text_tag_index, title->text_index)));
					title_bounds = &wide_bounds;
				}
				/* port: an MCC title's line breaks as MCC counts them
				(mcc_hud_title_text) */
				rasterizer_draw_unicode_string(
					title_bounds,
					NULL,
					NULL,
					0,
					mcc_hud_title_text(unicode_string_list_get_string(
						help_text_tag_index,
						title->text_index)));

				rasterizer_text_set_shadow_color(0);
			}

		picture_done:
			if (cinematic_title_holding(title, active_title->time))
			{
				/* port: (Stubbs) up to the end of its fade in, no further */
				short time = (short)(active_title->time + (game_time_get_paused() ? 0 : game_time_get_elapsed()));

				active_title->time = (real)time > title->fade_in_time ? (short)title->fade_in_time : time;
				continue;
			}
			active_title->time += game_time_get_paused()
				? 0
				: game_time_get_elapsed();

			if (!game_in_editor() &&
				(real)active_title->time >=
					cinematic_title_fade_out_start(title) + title->fade_out_time)
			{
				active_title->title_index = NONE;
				active_title->time = NONE;
			}
		}
	}

	return;
}

/* port: a chapter title's fade in, up and fade out times (Stubbs mode's
cinematic_clear_title: port/common/modes/stubbs/game/stubbs_functions.c); FALSE for none */
boolean cinematic_title_get_times(
	short title_index,
	real *fade_in_time,
	real *up_time,
	real *fade_out_time)
{
	struct scenario *scenario = global_scenario_index != NONE ? global_scenario_get() : NULL;
	struct scenario_cutscene_title const *title;

	if (!scenario || !VALID_INDEX(title_index, scenario->cutscene_chapter_titles.count))
		return FALSE;
	title = TAG_BLOCK_GET_ELEMENT(&scenario->cutscene_chapter_titles, title_index, struct scenario_cutscene_title);
	*fade_in_time = title->fade_in_time;
	*up_time = title->up_time;
	*fade_out_time = title->fade_out_time;
	return TRUE;
}

void cinematic_set_title(
	unsigned short title_index)
{
	cinematic_set_title_delayed(title_index, 0.0f);

	return;
}

/* ---------- private code */

void draw_quad(
	rectangle2d *rectangle,
	pixel32 color)
{
	struct bitmap_data *map;
	real_point2d positions[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	struct dynamic_screen_vertex vertices[4];
	real_point2d *position;
	struct dynamic_screen_vertex *vertex;
	short vertex_index;
	struct game_globals *game_globals;
	struct game_globals_rasterizer_data *rasterizer_data;

	global_scenario_get();
	game_globals = scenario_get_game_globals();
	rasterizer_data = game_globals->rasterizer_data.count
		? TAG_BLOCK_GET_ELEMENT(
			&game_globals->rasterizer_data,
			0,
			struct game_globals_rasterizer_data)
		: NULL;
	map = TAG_BLOCK_GET_ELEMENT(
		&bitmap_group_get(rasterizer_data->default_textures[0].index)->bitmaps,
		1,
		struct bitmap_data);

	rasterizer_globals.current_lock_operation = _rasterizer_lock_cinematics;

	positions[0].x = (real)rectangle->x0;
	positions[0].y = (real)rectangle->y0;
	positions[1].x = (real)rectangle->x1;
	positions[1].y = (real)rectangle->y0;
	positions[2].x = (real)rectangle->x1;
	positions[2].y = (real)rectangle->y1;
	positions[3].x = (real)rectangle->x0;
	positions[3].y = (real)rectangle->y1;

	position = positions;
	vertex = vertices;
	for (vertex_index = 0; vertex_index < NUMBEROF(vertices); vertex_index++)
	{
		vertex->position.x = position->x;
		vertex->color = color;
		vertex->texture_coordinates.x = 0.0f;
		vertex->texture_coordinates.y = 0.0f;
		vertex->position.y = position->y;
		position++;
		vertex++;
	}

	csmemset(&parameters, 0, sizeof(parameters));
	parameters.framebuffer_blend_function = 0;
	parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_texture_scale[0].i = 1.0f;
	parameters.map_scale[0].j = 1.0f;
	parameters.map_scale[0].i = 1.0f;
	parameters.meter_parameters = NULL;
	parameters.point_sampled = FALSE;
	parameters.map[0] = map;

	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);

	rasterizer_globals.current_lock_operation = _rasterizer_lock_none;

	return;
}
