/*
STUBBS_PLAYER.C

Stubbs mode's player (stubbs_player.h): the camera behind Stubbs and his
HUD. Called only in Stubbs mode; each body does nothing until it is
written.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "stubbs_mode.h"
#include "stubbs_player.h"
#include "stubbs_engine.h"

#include "bitmaps/bitmaps.h"
#include "camera/director.h"
#include "models/model_animation_definitions.h"
#include "interface/hud_messaging.h"
#include "interface/hud_unit.h"
#include "game/game.h"
#include "saved games/game_state.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "text/unicode.h"
#include "tag_files/tag_groups.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "units/vehicle_definitions.h"
#include "../../../../linux/game/content_bytes.h"

#include <stdio.h>
#include <string.h>

#ifndef HALO_CONSOLE_NO_STUBBS /* (the header's empty ones on a console) */

/* ---------- the camera

Stubbs is played from behind, in third person. The camera is Halo's
following camera (following_camera.c, as a vehicle's third-person seats
use), on the camera tracks of Stubbs's own unit tag (its "loose" track
first: Sigmmma's reclaimer, GPL-3.0, stubbs/defs/unit.py), which
stubbs_mode.c copies to where Halo has them. Only a living unit on foot:
a dead one gets Halo's death camera. director_desired_perspective asks
this for drawing and for aiming alike (director_camera_deterministic), so
both agree.

In a vehicle's seat too: Halo follows a seat from behind only when the
seat has its third-person camera flag, and the sod-o-mobile's driver seat
(a30, b10, b30) has not, so Stubbs drove it from inside its hull. The
retail game's code reads a seat's driver and gunner flags where Halo's
does, but nowhere its third-person camera flags: in it a seat is seen as
the game is, from behind, on the seat's own camera
track (Halo's following camera already takes a driver seat's). So a seat
with a track is followed, Halo's perspective for it kept. */

static boolean stubbs_player_seat_followed(
	struct unit_datum *unit)
{
	struct unit_datum *vehicle = vehicle_try_and_get(unit->object.parent_object_index);
	struct unit_seat const *seat;

	if (!vehicle || unit->unit.parent_seat_index == NONE)
		return FALSE;
	seat = TAG_BLOCK_GET_ELEMENT(&vehicle_definition_get(vehicle->definition_index)->unit.seats,
		unit->unit.parent_seat_index, struct unit_seat);
	/* (the following camera's own choice of the seat's camera, so the
	track it follows on is the seat's: following_camera.c) */
	return seat && (seat->flags & (FLAG(_unit_seat_invisible_bit) | FLAG(_unit_seat_driver_bit) |
		FLAG(_unit_seat_third_person_camera_bit))) && seat->camera.unit_camera_tracks.count > 0;
}

boolean stubbs_player_camera_following(
	long unit_index,
	short *perspective)
{
	struct unit_datum *unit;
	struct unit_definition *definition;

	if (unit_index == NONE)
		return FALSE;
	unit = unit_try_and_get(unit_index);
	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return FALSE;
	if (unit->object.parent_object_index != NONE)
		return stubbs_player_seat_followed(unit);
	/* (the camera needs a track: a unit without one keeps Halo's first
	person, since the globals' default track is cleared in Stubbs's maps) */
	definition = unit_definition_get(unit->definition_index);
	if (definition->unit.camera.unit_camera_tracks.count <= 0)
		return FALSE;
	{
		struct tag_reference const *track = (struct tag_reference const *)TAG_BLOCK_GET_ELEMENT(
			&definition->unit.camera.unit_camera_tracks, 0, struct tag_reference);

		if (!track || track->index == NONE)
			return FALSE;
	}
	*perspective = _director_perspective_third_person;
	return TRUE;
}

/* ---------- the melee

Stubbs fights with his hands: the player's melee button when Halo would
not swing (no weapon in hand, or one with no melee). Halo's player melee is
the weapon's (its first-person animation sets the blow's timing, bipeds.c),
and an unarmed Halo player can't melee, so in Stubbs mode the blow is
Stubbs's own punch from his animation graph, played as Halo plays a
player's third-person swing (the unit's action animation), and timed by it.
Its damage is then Halo's player melee (unit_cause_player_melee_damage):
Stubbs's unit melee_damage (his first blow's, stubbs_mode.c), along his
aim.

His blows chain: melee again soon after a blow ends is the next blow of
his combo, the second, then the third (a lunge, then a two-handed blow),
then the first again. Each has its own animation (stubbs_mode.c puts the
second and third in slots of Halo's list Halo never plays) and its own
damage, from his unit's melee block (the block stubbs_mode.c reads his
first blow's from: Sigmmma's reclaimer, GPL-3.0, reads it as Halo's powered
seats). His first blow is his weapon class's melee attack, in Halo's slot. */

enum
{
	STUBBS_ANIMATION_MELEE = 39, /* (Halo's _unit_weapon_class_animation_melee_attack) */
	STUBBS_UNIT_ANIMATION_ACTION_MELEE = 7, /* (unit_animation_start_action's) */
	STUBBS_MELEE_LONGEST_TICKS = 120, /* (bipeds.c counts them down in a char) */

	/* the combo's blows */
	_stubbs_melee_blow_first = 0,
	_stubbs_melee_blow_second,
	_stubbs_melee_blow_third,
	NUMBER_OF_STUBBS_MELEE_BLOWS,

	/* how long after a blow ends the next press is the combo's next blow */
	STUBBS_MELEE_COMBO_TICKS = 15,

	/* his unit's melee block (in Stubbs's layout): its elements, each with a
	damage effect reference, and which element each blow's is */
	STUBBS_UNIT_MELEE_BLOCK_OFFSET = 0x330,
	STUBBS_UNIT_MELEE_ELEMENT_SIZE = 0xD0,
	STUBBS_UNIT_MELEE_DAMAGE_OFFSET = 0x20,
	STUBBS_UNIT_MELEE_ELEMENT_COUNT_LARGEST = 64,
	MAXIMUM_STUBBS_MELEE_DEFINITIONS = 32,
	MAXIMUM_STUBBS_MELEE_PLAYERS = 16,
};

/* each blow's animation slot (stubbs_mode.c) and melee block element */
static struct
{
	short animation_slot;
	short element;
} const stubbs_melee_blows[NUMBER_OF_STUBBS_MELEE_BLOWS] =
{
	{ STUBBS_ANIMATION_MELEE, 0 },
	{ 52, 6 }, /* (Halo's unused11) */
	{ 53, 7 }, /* (Halo's unused12) */
};

/* the units whose melee block names the combo's blows' damage */
static struct stubbs_melee_definition
{
	long definition_index;
	long damage_indices[NUMBER_OF_STUBBS_MELEE_BLOWS];
} stubbs_melee_definitions[MAXIMUM_STUBBS_MELEE_DEFINITIONS];
static short stubbs_melee_definition_count;

/* each player's last blow: which, by which unit, the game tick it ends,
whether the button was down last tick and whether it was pressed again
once the blow landed (the next blow to follow) */
static struct stubbs_melee_player
{
	long unit_index;
	short blow;
	long end_time;
	boolean pressed;
	boolean queued;
} stubbs_melee_players[MAXIMUM_STUBBS_MELEE_PLAYERS];

void stubbs_player_note_unit_definition(
	void const *tag_instance,
	void const *definition,
	void const *tag_cache,
	unsigned long tag_data_size)
{
	unsigned char const *instance = tag_instance;
	unsigned char const *unit = definition;
	unsigned char const *base = tag_cache;
	struct stubbs_melee_definition *noted;
	long count = content_s32(unit + STUBBS_UNIT_MELEE_BLOCK_OFFSET);
	unsigned long address = (unsigned long)content_s32(unit + STUBBS_UNIT_MELEE_BLOCK_OFFSET + 4);
	unsigned long offset = address - STUBBS_XBOX_TAG_CACHE_BASE;
	short blow;

	/* (only a unit with every blow: Stubbs; the civilians have one) */
	if (count <= stubbs_melee_blows[NUMBER_OF_STUBBS_MELEE_BLOWS - 1].element ||
		count > STUBBS_UNIT_MELEE_ELEMENT_COUNT_LARGEST ||
		stubbs_melee_definition_count >= MAXIMUM_STUBBS_MELEE_DEFINITIONS)
	{
		return;
	}
	if (address < STUBBS_XBOX_TAG_CACHE_BASE || offset > tag_data_size ||
		(unsigned long)count * STUBBS_UNIT_MELEE_ELEMENT_SIZE > tag_data_size - offset)
	{
		return;
	}
	noted = &stubbs_melee_definitions[stubbs_melee_definition_count++];
	noted->definition_index = content_s32(instance + 0x0C);
	for (blow = 0; blow < NUMBER_OF_STUBBS_MELEE_BLOWS; blow++)
	{
		unsigned char const *reference = base + offset +
			stubbs_melee_blows[blow].element * STUBBS_UNIT_MELEE_ELEMENT_SIZE + STUBBS_UNIT_MELEE_DAMAGE_OFFSET;

		noted->damage_indices[blow] = (unsigned long)content_s32(reference) == 'jpt!' ?
			content_s32(reference + 0x0C) : NONE;
	}
}

static struct stubbs_melee_player *stubbs_melee_player_get(
	struct unit_datum const *unit)
{
	long index;

	if (unit->unit.player_index == NONE)
		return NULL;
	index = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.player_index);
	return index < MAXIMUM_STUBBS_MELEE_PLAYERS ? &stubbs_melee_players[index] : NULL;
}

/* a blow's animation in the unit's weapon class, NONE when it has none */
static short stubbs_melee_blow_animation(
	struct unit_datum const *unit,
	struct animation_graph *graph,
	short blow)
{
	struct animation_graph_unit_seat *seat;
	struct animation_graph_weapon_class *weapon_class;
	short slot = stubbs_melee_blows[blow].animation_slot;
	short animation_index;

	if (unit->unit.animation.seat_index < 0 || unit->unit.animation.seat_index >= graph->unit_seats.count)
		return NONE;
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	if (unit->unit.animation.weapon_index < 0 || unit->unit.animation.weapon_index >= seat->weapon_classes.count)
		return NONE;
	weapon_class = TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index,
		struct animation_graph_weapon_class);
	if (weapon_class->animations.count <= slot)
		return NONE;
	animation_index = animation_graph_animation_index_get(&weapon_class->animations)[slot].animation_index;
	if (animation_index < 0 || animation_index >= graph->animations.count)
		return NONE;
	return animation_index;
}

boolean stubbs_player_melee_begin(
	long biped_index,
	short *ticks,
	short *attack_tick)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);
	struct unit_definition *definition;
	struct animation_graph *graph;
	struct stubbs_melee_player *player;
	struct animation *animation;
	short animation_index;
	short frame_count, key_frame;
	short blow = _stubbs_melee_blow_first;

	if (!unit || unit->unit.current_zoom_level != NONE)
		return FALSE;
	definition = unit_definition_get(unit->definition_index);
	if (definition->object.animation_graph.index == NONE)
		return FALSE;
	graph = animation_graph_definition_get(definition->object.animation_graph.index);
	/* (soon after his last blow: the combo's next) */
	player = stubbs_melee_player_get(unit);
	if (player && player->unit_index == biped_index && player->blow < _stubbs_melee_blow_third &&
		game_time_get() - player->end_time <= STUBBS_MELEE_COMBO_TICKS &&
		stubbs_melee_blow_animation(unit, graph, (short)(player->blow + 1)) != NONE)
	{
		blow = (short)(player->blow + 1);
	}
	animation_index = stubbs_melee_blow_animation(unit, graph, blow);
	if (animation_index == NONE)
	{
		static boolean reported;

		if (!reported)
		{
			reported = TRUE;
			stubbs_mode_log("the player's unit has no punch animation: no melee");
		}
		return FALSE;
	}
	animation_index = animation_choose_random_permutation_internal(TRUE, definition->object.animation_graph.index,
		animation_index);
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, animation_index, struct animation);
	frame_count = MIN(animation->frame_count, STUBBS_MELEE_LONGEST_TICKS);
	if (frame_count <= 1)
		return FALSE;
	key_frame = animation->private_key_frame_index;
	if (key_frame <= 0 || key_frame >= frame_count)
		key_frame = frame_count / 2;
	unit->unit.animation.action_animation.index = animation_index;
	unit->unit.animation.action_animation.frame_index = 0;
	unit->unit.animation.action = STUBBS_UNIT_ANIMATION_ACTION_MELEE;
	*ticks = frame_count;
	*attack_tick = (short)(frame_count - key_frame);
	if (player)
	{
		player->unit_index = biped_index;
		player->blow = blow;
		player->end_time = game_time_get() + frame_count;
		player->pressed = TRUE;
		player->queued = FALSE;
	}
	{
		static boolean reported[NUMBER_OF_STUBBS_MELEE_BLOWS];

		if (!reported[blow])
		{
			reported[blow] = TRUE;
			stubbs_mode_log("the player's blow %d: %d ticks, the blow at %d, damage effect %08lX", blow + 1,
				frame_count, key_frame, (unsigned long)stubbs_player_melee_damage(biped_index));
		}
	}
	return TRUE;
}

void stubbs_player_melee_during_blow(
	long biped_index,
	boolean pressed,
	boolean landed)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);
	struct stubbs_melee_player *player = unit ? stubbs_melee_player_get(unit) : NULL;

	if (!player || player->unit_index != biped_index)
		return;
	/* (a new press, not the button still held from the last) */
	if (pressed && !player->pressed && landed && player->blow < _stubbs_melee_blow_third)
		player->queued = TRUE;
	player->pressed = pressed;
}

boolean stubbs_player_melee_queued(
	long biped_index)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);
	struct stubbs_melee_player *player = unit ? stubbs_melee_player_get(unit) : NULL;
	boolean queued;

	if (!player || player->unit_index != biped_index)
		return FALSE;
	queued = player->queued;
	player->queued = FALSE;
	return queued;
}

long stubbs_player_melee_damage(
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	struct stubbs_melee_player const *player = unit ? stubbs_melee_player_get(unit) : NULL;
	short index;

	if (!player || player->unit_index != unit_index)
		return unit ? unit_definition_get(unit->definition_index)->unit.melee_damage.index : NONE;
	for (index = 0; index < stubbs_melee_definition_count; index++)
	{
		if (stubbs_melee_definitions[index].definition_index == unit->definition_index &&
			stubbs_melee_definitions[index].damage_indices[player->blow] != NONE)
		{
			return stubbs_melee_definitions[index].damage_indices[player->blow];
		}
	}
	return unit_definition_get(unit->definition_index)->unit.melee_damage.index;
}

/* ---------- the sprint

Stubbs's "sprint f" animation plays in place of his walk while he sprints,
and as all his movement comes from his animations' frame data (bipeds.c),
he moves at its pace (about half as fast again). It only takes him
forward; sideways and back are his walks. stubbs_mode.c puts the sprint in
Halo's sliding-front slot, which Halo itself never plays, so the
slide-front state is his sprint state. A unit without one (the hand, a
possessed body) walks.

What starts it in the retail game is not known yet. It was the crouch
button here until 0.9.3b, but the retail game's CONTROLLER SETUP puts
crouch on the left stick's click and his animations have a crouch of their
own (crouch idle, moves, turns and melee), so that button is his crouch
now, as Halo's, and the sprint waits for its button (STUBBS_SPRINT_BUTTON
stays 0 until then) */
#define STUBBS_SPRINT_BUTTON 0

boolean stubbs_player_sprint(
	long biped_index,
	short *state_desired)
{
	struct unit_datum *unit = unit_try_and_get(biped_index);
	struct unit_definition *definition;
	struct animation_graph *graph;
	struct animation_graph_unit_seat *seat;
	struct animation_graph_weapon_class *weapon_class;
	short animation_index;

	if (!STUBBS_SPRINT_BUTTON || !unit || unit->unit.player_index == NONE ||
		*state_desired != _unit_state_move_front || unit->object.parent_object_index != NONE)
	{
		return FALSE;
	}
	definition = unit_definition_get(unit->definition_index);
	if (definition->object.animation_graph.index == NONE)
		return FALSE;
	graph = animation_graph_definition_get(definition->object.animation_graph.index);
	if (unit->unit.animation.seat_index < 0 || unit->unit.animation.seat_index >= graph->unit_seats.count)
		return FALSE;
	seat = TAG_BLOCK_GET_ELEMENT(&graph->unit_seats, unit->unit.animation.seat_index, struct animation_graph_unit_seat);
	if (unit->unit.animation.weapon_index < 0 || unit->unit.animation.weapon_index >= seat->weapon_classes.count)
		return FALSE;
	weapon_class = TAG_BLOCK_GET_ELEMENT(&seat->weapon_classes, unit->unit.animation.weapon_index,
		struct animation_graph_weapon_class);
	if (weapon_class->animations.count <= _unit_weapon_class_animation_sliding_front)
		return FALSE;
	animation_index = animation_graph_animation_index_get(&weapon_class->animations)[
		_unit_weapon_class_animation_sliding_front].animation_index;
	if (animation_index == NONE || animation_index >= graph->animations.count)
		return FALSE;
	*state_desired = _unit_state_slide_front;
	return TRUE;
}

/* ---------- the buttons a HUD message names

Stubbs's maps' HUD messages use three of Halo's icon numbers for buttons of
his own, by his game's own names for them (its ui_widget table of icon
names: 21 "flatulence", 24 "hand", 25 "head"): a10's "Press [21] to
unleash your flatulence", a40's "Use [21] to holster/unholster your gun"
(possessed) and "Use [24] to throw your hand", a50's "Use [25] to bowl your
head". Halo's names for them are the flashlight (21), switch weapons (24)
and switch grenades (25). His buttons are Halo's controls in the places
controller_layout.c's Stubbs layouts put them: his flatulence is Halo's
switch weapon (B by default), his hand Halo's switch grenades (black) and
his head Halo's flashlight (white). Halo's icon types: 21 the flashlight,
22 jump, 24 switch weapons, 25 switch grenades (hud_messaging.c's
hud_icon_type) */

enum
{
	HALO_ICON_INTEGRATED_LIGHT = 21,
	HALO_ICON_ROTATE_WEAPONS = 24,
	HALO_ICON_ROTATE_GRENADES = 25,
};

short stubbs_player_hud_message_icon(
	short icon)
{
	switch (icon)
	{
	case HALO_ICON_INTEGRATED_LIGHT: /* flatulence (or a gun holstered) */
		return HALO_ICON_ROTATE_WEAPONS;
	case HALO_ICON_ROTATE_WEAPONS: /* the hand */
		return HALO_ICON_ROTATE_GRENADES;
	case HALO_ICON_ROTATE_GRENADES: /* the head */
		return HALO_ICON_INTEGRATED_LIGHT;
	default:
		return icon;
	}
}

/* ---------- the controls' names

Controls Setup (the pause menu's CONTROLS: controls_screen.c) names Halo's
actions. In Stubbs mode the rows whose control does something else for him
say what it does (the controls the Stubbs layouts put his buttons on,
controller_layout.c): his flatulence is Halo's switch weapon, his gut
grenade its grenade, his hand its switch grenades and his head its
flashlight. The rest (jump, fire, melee, action, crouch, zoom) are the
same for him or for a human he drives, and keep their names. */

char const *stubbs_player_control_title(
	char const *title)
{
	static struct
	{
		char const *halo;
		char const *stubbs;
	} const titles[] =
	{
		{ "SWITCH WEAPON", "FLATULENCE" },
		{ "GRENADE", "GUT GRENADE" },
		{ "THROW GRENADE", "GUT GRENADE" },
		{ "SWITCH GRENADE", "HAND" },
		{ "FLASHLIGHT", "HEAD" },
	};
	short index;

	if (!title || !stubbs_mode_active())
		return title;
	for (index = 0; index < (short)NUMBEROF(titles); index++)
	{
		if (!strcmp(title, titles[index].halo))
			return titles[index].stubbs;
	}
	return title;
}

/* ---------- the HUD

Stubbs's own HUD is not Halo's unit HUD (its unhi tags are laid out
differently), so a plain health meter is drawn here instead: a bar in the
top left, its fill the unit's body vitality, flashing red for a moment when
he is hurt, hidden and blinking as the scripts' hud_show_health and
hud_blink_health say. Drawn over Halo's HUD in each player's view, never in a
cinematic (hud.c). */

enum
{
	STUBBS_HUD_BITMAP_SIZE = 8,
	STUBBS_HUD_FORMAT_A8R8G8B8 = 11, /* (bitmaps.c's _bitmap_format_a8r8g8b8) */
	STUBBS_HUD_BLEND_ALPHA = 0, /* (_shader_framebuffer_blend_function_alpha_blend) */
};

boolean rasterizer_bitmap_new(struct bitmap_data *bitmap);
void rasterizer_bitmap_changed(struct bitmap_data *bitmap);

/* a white texture the bars are drawn with, tinted by their vertices' color */
static struct bitmap_data *stubbs_hud_white(
	void)
{
	static struct bitmap_data *white;
	static boolean attempted;

	if (!attempted)
	{
		attempted = TRUE;
		white = bitmap_2d_new(STUBBS_HUD_BITMAP_SIZE, STUBBS_HUD_BITMAP_SIZE, 0, STUBBS_HUD_FORMAT_A8R8G8B8);
		if (white)
		{
			memset(bitmap_mipmap_address(white, 0), 0xFF, STUBBS_HUD_BITMAP_SIZE * STUBBS_HUD_BITMAP_SIZE * 4);
			if (!rasterizer_bitmap_new(white))
			{
				bitmap_delete(white);
				white = NULL;
			}
			else
				rasterizer_bitmap_changed(white);
		}
	}
	return white;
}

static void stubbs_hud_rectangle(
	real x0,
	real y0,
	real x1,
	real y1,
	pixel32 color)
{
	struct bitmap_data *white = stubbs_hud_white();
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	struct dynamic_screen_vertex vertices[4];
	short index;

	if (!white || x1 <= x0 || y1 <= y0)
		return;
	memset(&parameters, 0, sizeof(parameters));
	parameters.map[0] = white;
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = STUBBS_HUD_BLEND_ALPHA;
	for (index = 0; index < 4; index++)
	{
		boolean right = ((index + 1) & 2) != 0;
		boolean bottom = index > 1;

		vertices[index].position.x = right ? x1 : x0;
		vertices[index].position.y = bottom ? y1 : y0;
		vertices[index].texture_coordinates.x = right ? 1.0f : 0.0f;
		vertices[index].texture_coordinates.y = bottom ? 1.0f : 0.0f;
		vertices[index].color = color;
	}
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

static pixel32 stubbs_hud_color(
	real alpha,
	real red,
	real green,
	real blue)
{
	return ((pixel32)(PIN(alpha, 0.0f, 1.0f) * 255.0f) << 24) |
		((pixel32)(PIN(red, 0.0f, 1.0f) * 255.0f) << 16) |
		((pixel32)(PIN(green, 0.0f, 1.0f) * 255.0f) << 8) |
		(pixel32)(PIN(blue, 0.0f, 1.0f) * 255.0f);
}

/* which special attacks the scripts have shown (hud_show_special_attack):
in the game state, Stubbs mode only, so a saved game loaded in the middle
of a level names the attacks its scripts had shown by then */
struct stubbs_player_hud_state
{
	unsigned long special_attacks_shown;
};
typedef char stubbs_player_hud_state_size_assert[!(sizeof(struct stubbs_player_hud_state) & 3) ? 1 : -1];

static struct stubbs_player_hud_state stubbs_hud_state_outside;
static struct stubbs_player_hud_state *stubbs_hud_state = &stubbs_hud_state_outside;

void stubbs_player_hud_draw(
	short local_player_index,
	long unit_index)
{
	struct unit_datum *unit = unit_try_and_get(unit_index);
	rectangle2d window = render.camera.window_bounds;
	real width = (real)(window.x1 - window.x0);
	real height = (real)(window.y1 - window.y0);
	real scale, x0, y0, bar_width, bar_height, border, health, hurt;
	long font_index;
	long script_flags;

	/* (not while a script holds the camera, as Halo's own HUD) */
	{
		director_perspective perspective = director_get_perspective(local_player_index);

		if (perspective == _director_perspective_scripted || perspective == _director_perspective_neutral)
			return;
	}
	/* (the scripts' hud_show_health and hud_blink_health, as Halo's health
	panel: hud_unit.c's script flags, bit 0 hides it and bit 1 blinks it;
	a10's tutorial shows it only once it has been explained) */
	script_flags = hud_unit_port_script_flags();
	if (TEST_FLAG(script_flags, 0))
		return;
	if (TEST_FLAG(script_flags, 1) && (game_time_get() / 8) % 2)
		return;
	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || width <= 0.0f || height <= 0.0f)
		return;
	/* (sized from the view's height, 480 the Xbox's, so a split screen's
	view gets a smaller meter) */
	scale = height / 480.0f;
	border = MAX(1.0f, 2.0f * scale);
	bar_width = 150.0f * scale;
	bar_height = 12.0f * scale;
	/* (drawn in the view's own coordinates, so a split screen's second
	view starts at its own top left; a short view keeps room for the label
	above the bar) */
	x0 = 36.0f * scale;
	y0 = MAX(40.0f * scale, 30.0f);
	health = PIN(unit->object.body_vitality, 0.0f, 1.0f);
	/* (recent damage fades over about a second: the flash) */
	hurt = PIN(unit->object.recent_body_damage * 4.0f, 0.0f, 1.0f);

	stubbs_hud_rectangle(x0 - border, y0 - border, x0 + bar_width + border, y0 + bar_height + border,
		stubbs_hud_color(0.75f, 0.05f, 0.06f, 0.04f));
	stubbs_hud_rectangle(x0, y0, x0 + bar_width * health, y0 + bar_height,
		stubbs_hud_color(0.9f,
			0.35f + 0.6f * (1.0f - health) + 0.5f * hurt,
			0.75f * health + 0.15f - 0.4f * hurt,
			0.15f));

	font_index = hud_get_font_index();
	if (font_index != NONE)
	{
		struct font_header *font = font_definition_get(font_index);
		real_argb_color color = *global_real_argb_white;
		rectangle2d bounds;
		short line_height = (short)(font->ascending_height + font->descending_height);

		bounds.x0 = (short)x0;
		bounds.x1 = (short)(x0 + bar_width * 2.0f);
		bounds.y1 = (short)(y0 - border - 1.0f);
		bounds.y0 = (short)(bounds.y1 - line_height);
		color.red = 0.82f;
		color.green = 0.9f;
		color.blue = 0.6f;
		draw_string_set_draw_mode(font_index, NONE, 0, 0, &color);
		rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, L"HEALTH");

		/* (the special attacks the scripts have shown, under the bar: each
		named, with how many the body has left; one he has none of is dim) */
		{
			static char const *const names[] = { "GAS", "GRENADE", "HAND", "HEAD" };
			long origin_unit_index = unit->unit.player_index != NONE ?
				stubbs_engine_player_origin_unit(unit->unit.player_index) : unit_index;
			short index;
			real x = x0;

			bounds.y0 = (short)(y0 + bar_height + border + 4.0f * scale);
			bounds.y1 = (short)(bounds.y0 + line_height);
			for (index = 0; index < (short)NUMBEROF(names); index++)
			{
				wchar_t text[32];
				char narrow[32];
				short count, character;

				/* (as the retail HUD: only an attack the scripts showed and
				the unit can hold at all, its most above none) */
				if (!TEST_FLAG(stubbs_hud_state->special_attacks_shown, index) ||
					stubbs_engine_special_attack_get_maximum(origin_unit_index, index) <= 0)
				{
					continue;
				}
				count = stubbs_engine_special_attack_get_count(origin_unit_index, index);
				if (count > 1)
					snprintf(narrow, sizeof(narrow), "%s %d", names[index], (int)count);
				else
					snprintf(narrow, sizeof(narrow), "%s", names[index]);
				for (character = 0; character < (short)NUMBEROF(text); character++)
				{
					text[character] = (wchar_t)narrow[character];
					if (!narrow[character])
						break;
				}
				text[NUMBEROF(text) - 1] = 0;
				color.red = count > 0 ? 0.82f : 0.45f;
				color.green = count > 0 ? 0.9f : 0.45f;
				color.blue = count > 0 ? 0.6f : 0.4f;
				bounds.x0 = (short)x;
				bounds.x1 = (short)(x + bar_width * 2.0f);
				draw_string_set_draw_mode(font_index, NONE, 0, 0, &color);
				rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, text);
				x += (real)(strlen(narrow) + 2) * (real)line_height * 0.7f;
			}
		}
	}
}

/* the scripts' (hud_show_special_attack <index> <shown>): which of the
special attacks the HUD names (a10 shows the gut grenade only once its
tutorial reaches it) */

void stubbs_player_hud_show_special_attack(
	short special_attack,
	boolean show)
{
	if (special_attack >= 0 && special_attack < 32)
		SET_FLAG(stubbs_hud_state->special_attacks_shown, special_attack, show);
}

void stubbs_player_hud_state_initialize(
	void)
{
	if (!stubbs_mode_active())
		return;
	stubbs_hud_state = game_state_malloc("stubbs hud", "state", sizeof(*stubbs_hud_state));
	stubbs_player_hud_state_initialize_for_new_map();
}

void stubbs_player_hud_state_initialize_for_new_map(
	void)
{
	/* (the last level's shown attacks are not this one's: a10 shows the gut
	grenade only once its tutorial reaches it. A saved game loaded puts its
	own back over this) */
	stubbs_hud_state->special_attacks_shown = 0;
}

void stubbs_player_tags_new_map(
	void)
{
	/* (the last level's units and their blows are not this one's; the
	shown attacks start over with the game state:
	stubbs_player_hud_state_initialize_for_new_map) */
	stubbs_melee_definition_count = 0;
	csmemset(stubbs_melee_players, 0, sizeof(stubbs_melee_players));
}

#endif
