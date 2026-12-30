/*
FIRST_PERSON_WEAPONS.C

symbols in this file:
000CBC60 0020:
	_animation_update_render_only (0000)
000CBC80 0040:
	_first_person_weapons_initialize (0000)
000CBCC0 0010:
	_first_person_weapons_dispose (0000)
000CBCD0 0050:
	_first_person_weapons_initialize_for_new_map (0000)
000CBD20 0010:
	_first_person_weapons_dispose_from_old_map (0000)
000CBD30 00c0:
	_code_000cbd30 (0000)
000CBDF0 0110:
	_code_000cbdf0 (0000)
000CBF00 0120:
	_code_000cbf00 (0000)
000CC020 0040:
	_code_000cc020 (0000)
000CC060 00a0:
	_code_000cc060 (0000)
000CC100 00b0:
	_code_000cc100 (0000)
000CC1B0 00e0:
	_code_000cc1b0 (0000)
000CC290 0060:
	_code_000cc290 (0000)
000CC2F0 0040:
	_code_000cc2f0 (0000)
000CC330 0080:
	_code_000cc330 (0000)
000CC3B0 0290:
	_first_person_weapon_draw (0000)
000CC640 0080:
	_first_person_weapon_get_local_index (0000)
000CC6C0 00d0:
	_first_person_weapon_get_marker_by_name (0000)
000CC790 00e0:
	_first_person_weapon_center_flashlight (0000)
000CC870 00d0:
	_first_person_weapon_adjust_light (0000)
000CC940 00c0:
	_first_person_weapon_get_node_matrix (0000)
000CCA00 00b0:
	_code_000cca00 (0000)
000CCAB0 0560:
	_code_000ccab0 (0000)
000CD010 00b0:
	_first_person_weapon_render_update (0000)
000CD0C0 0040:
	_first_person_weapon_get_marker_by_name_render (0000)
000CD100 02b0:
	_code_000cd100 (0000)
000CD3B0 0260:
	_code_000cd3b0 (0000)
000CD610 0060:
	_code_000cd610 (0000)
000CD670 0220:
	_code_000cd670 (0000)
000CD890 0050:
	_first_person_weapon_message_from_unit (0000)
000CD8E0 0040:
	_first_person_weapon_message_from_weapon (0000)
000CD920 0170:
	_code_000cd920 (0000)
000CDA90 0600:
	_code_000cda90 (0000)
000CE090 00f0:
	_first_person_weapons_update (0000)
0027076C 0015:
	??_C@_0BF@MEAEHHHF@first_person_weapons?$AA@ (0000)
00270784 0030:
	??_C@_0DA@LGOECHKB@c?3?2halo?2SOURCE?2interface?2first_p@ (0000)
002707B4 0015:
	??_C@_0BF@LKJCKPFC@first?5person?5weapons?$AA@ (0000)
002707CC 0028:
	??_C@_0CI@FFNKKBPO@first_person_weapon?9?$DOweapon_inde@ (0000)
002707F8 0059:
	??_C@_0FJ@DFINBDBK@animation_graph_node_index?$DO?$DN0?5?$CG?$CG@ (0000)
00270854 000b:
	??_C@_0L@HGCOMEEN@flashlight?$AA@ (0000)
00270860 0039:
	??_C@_0DJ@KDPHKICA@node_index?$DO?$DN0?5?$CG?$CG?5node_index?$DManim@ (0000)
0027089C 0035:
	??_C@_0DF@COECBIGL@local?5player?5?$CFd?0?5weapon?5?$CI0x?$CFx?$CJ?0?5@ (0000)
002708D8 00a5:
	??_C@_0KF@OCJNMLNK@first_person_weapon?9?$DOshotgun_rel@ (0000)
00270980 0004:
	__real@c1f00000 (0000)
00453CC8 0004:
	_bss_00453cc8 (0000)
*/

/* ---------- headers */

#define REAL_MATH_EXTERNAL_SIGNED_ANGULAR_DIFFERENCE
#define REAL_MATH_EXTERNAL_REAL_LOCAL_RANDOM
#define REAL_MATH_EXTERNAL_REAL_LOCAL_RANDOM_RANGE
#include "interface/first_person_weapons.h"
#include "mcc_skulls.h" /* port: MCC's skulls on MCC maps */
#ifndef HALO_XBOX_CONSOLE
#include "opensauce_additive.h" /* port: OpenSauce's weapon position on its maps */
#endif

#include "cache/predicted_resources.h"
#include "camera/director.h"
#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "effects/effects.h"
#include "effects/particles.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "items/weapon_datum_flags.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "models/models.h"
#include "networking/network_connection.h"
#include "objects/objects.h"
#include "rasterizer/rasterizer_model_types.h"
#include "render/render.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_manager.h"
#include "units/units.h"
#ifdef HALO_64BIT
#include "rasterizer/rasterizer_model_types.h"
#endif
#include "game/game_engine.h"


/* ---------- constants */

enum
{
	_render_model_first_person_bit = 3,
};

enum
{
	NUMBER_OF_FIRST_PERSON_WEAPON_OVERLAY_FRAMES = 9,
	FIRST_PERSON_WEAPON_RELOAD_SETTLE_TICKS = 44,
};

#define FIRST_PERSON_WEAPON_FIRING_PUSH_BACK_VELOCITY 0.05f

enum first_person_weapon_state
{
	_first_person_weapon_state_idle = 0,
	_first_person_weapon_state_overheating,
	_first_person_weapon_state_overheating_again,
	_first_person_weapon_state_overheated,
	_first_person_weapon_state_charged,
	_first_person_weapon_state_posing,
	_first_person_weapon_state_primary_fire,
	_first_person_weapon_state_secondary_fire,
	_first_person_weapon_state_primary_misfire,
	_first_person_weapon_state_secondary_misfire,
	_first_person_weapon_state_melee,
	_first_person_weapon_state_light_on,
	_first_person_weapon_state_light_off,
	_first_person_weapon_state_reload_while_empty,
	_first_person_weapon_state_reload_while_full,
	_first_person_weapon_state_shotgun_enter_reload,
	_first_person_weapon_state_shotgun_exit_reload_empty,
	_first_person_weapon_state_shotgun_exit_reload_full,
	_first_person_weapon_state_put_away,
	_first_person_weapon_state_ready,
	_first_person_weapon_state_throw_grenade,
	_first_person_weapon_state_throw_grenade_overheated,
	_first_person_weapon_state_overheated_exit,
	_first_person_weapon_state_overheating_super_recoil,
	NUMBER_OF_FIRST_PERSON_WEAPON_STATES,
};

enum
{
	_render_model_effect_type_none = 0,
	_render_model_effect_type_active_camouflage,
};

enum
{
	animation_update_kind_render_only = 0,
};

enum animation_update_result
{
	_animation_no_key_frame = 0,
	_animation_key_frame,
	_animation_will_restart_on_next_frame,
};

/* ---------- macros */

/* ---------- structures */

struct shader;

/* Kept TU-private because moving this recovered layout into a shared header perturbs VC7 output. */
struct animation_state_continuous
{
	short index;
	word pad;
	real frame_index;
};

/* Recovered animation-graph block layouts used only by this translation unit. */
struct animation_graph_sound_reference
{
	struct tag_reference sound;
	long unused;
};

typedef char verify_animation_graph_sound_reference_size[
	sizeof(struct animation_graph_sound_reference) == 0x14 ? 1 : -1];

struct animation_graph_first_person_weapon_animations
{
	long unused[4];
	struct tag_block animations;		// animation_graph_animation_index
};

typedef char verify_animation_graph_first_person_weapon_animations_size[
	sizeof(struct animation_graph_first_person_weapon_animations) == 0x1C ? 1 : -1];

/* Only the leading name is consumed here; the remaining bytes preserve the January layout. */
struct animation_graph_node
{
	char name[TAG_STRING_LENGTH+1];
	byte reserved0020[0x20];
};

typedef char verify_animation_graph_node_size[
	sizeof(struct animation_graph_node) == 0x40 ? 1 : -1];

#ifndef HALO_64BIT
typedef char verify_render_model_effect_size[
	sizeof(struct render_model_effect) == 0x28 ? 1 : -1];
#endif

struct first_person_weapon
{
	boolean visible;
	byte reserved0001[3];
	long unit_index;
	long weapon_index;
	short state;
	short ticks_until_pose;
	short ticks_idle;
	short ticks_until_predict;
	short overlay_animation_index;
	struct animation_state state_animation;
	struct animation_state moving_animation;
	short reserved001e;
	struct animation_state_continuous overcharged_jitter_animation;
	real firing_push_back;
	real firing_push_back_velocity;
	real_vector2d position;
	real_vector2d position_velocity;
	real_vector2d turning;
	real_vector2d turning_velocity;
	boolean rendered;
	byte reserved0051[3];
	real_vector3d render_forward;
	real_euler_angles2d render_facing;
	real_euler_angles2d last_render_facing;
	real_point3d render_position;
	real_point3d last_render_position;
	short interpolation_frame_index;
	short interpolation_frame_count;
	real_orientation node_orientations[MAXIMUM_NODES_PER_ANIMATION];
	real_orientation original_node_orientations[MAXIMUM_NODES_PER_ANIMATION];
	struct real_matrix4x3 node_matrices[MAXIMUM_NODES_PER_ANIMATION];
	boolean weapon_node_remapping_table_valid;
	byte reserved1d8d;
	short weapon_node_remapping_table[MAXIMUM_NODES_PER_ANIMATION];
	boolean hands_node_remapping_table_valid;
	byte reserved1e0f;
	short hands_node_remapping_table[MAXIMUM_NODES_PER_ANIMATION];
	boolean shotgun_empty;
	byte reserved1e91;
	short shotgun_shells_to_reload;
	short shotgun_reload_type;
	short reserved1e96;
	long current_sound_index;
	short current_sound_state;
	byte reserved1e9e[2];
};

typedef char verify_first_person_weapon_size[
	sizeof(struct first_person_weapon) == 0x1EA0 ? 1 : -1];
typedef char verify_first_person_weapon_node_matrices_offset[
	offsetof(struct first_person_weapon, node_matrices) == 0x108C ? 1 : -1];
typedef char verify_first_person_weapon_rendered_offset[
	offsetof(struct first_person_weapon, rendered) == 0x50 ? 1 : -1];
typedef char verify_first_person_weapon_node_orientations_offset[
	offsetof(struct first_person_weapon, node_orientations) == 0x8C ? 1 : -1];
typedef char verify_first_person_weapon_node_remapping_table_offset[
	offsetof(struct first_person_weapon, weapon_node_remapping_table) == 0x1D8E ? 1 : -1];
typedef char verify_first_person_weapon_shotgun_empty_offset[
	offsetof(struct first_person_weapon, shotgun_empty) == 0x1E90 ? 1 : -1];
typedef char verify_first_person_weapon_current_sound_index_offset[
	offsetof(struct first_person_weapon, current_sound_index) == 0x1E98 ? 1 : -1];
typedef char verify_first_person_weapon_current_sound_state_offset[
	offsetof(struct first_person_weapon, current_sound_state) == 0x1E9C ? 1 : -1];
typedef char verify_weapon_first_person_animations_index_offset[
	offsetof(
		struct weapon_definition,
		weapon.interface_definition.first_person_animations.index) == 0x478 ? 1 : -1];
typedef char verify_weapon_flags_offset[
	offsetof(struct weapon_datum, weapon.flags) == 0x1DC ? 1 : -1];
typedef char verify_weapon_type_offset[
	offsetof(struct weapon_definition, weapon.weapon_type) == 0x4E2 ? 1 : -1];
typedef char verify_animation_graph_first_person_weapon_animations_offset[
	offsetof(struct animation_graph, first_person_weapon_animations) == 0x48 ? 1 : -1];
typedef char verify_unit_flags_offset[
	offsetof(struct unit_datum, unit.flags) == 0x1B4 ? 1 : -1];
typedef char verify_unit_active_camouflage_offset[
	offsetof(struct unit_datum, unit.active_camouflage) == 0x32C ? 1 : -1];
typedef char verify_object_outgoing_function_values_offset[
	offsetof(struct object_datum, object.outgoing_function_values) == 0xE4 ? 1 : -1];
typedef char verify_object_outgoing_change_colors_offset[
	offsetof(struct object_datum, object.outgoing_change_colors) == 0x168 ? 1 : -1];
typedef char verify_game_globals_first_person_interface_offset[
	offsetof(struct game_globals, first_person_interface) == 0x17C ? 1 : -1];
typedef char verify_animation_graph_nodes_offset[
	offsetof(struct animation_graph, nodes) == 0x68 ? 1 : -1];

/* ---------- prototypes */

static void first_person_weapon_set_visibility(
	short local_player_index,
	boolean visible);
static void first_person_weapon_build_node_matrices(
	short local_player_index);
static boolean first_person_weapon_animation_fits(
	struct animation_graph const *animation_graph,
	struct animation const *animation);
static void first_person_weapon_predict(
	short local_player_index);
static void first_person_weapon_start_interpolation(
	short local_player_index,
	short frame_count);
static void first_person_weapon_set_state(
	short local_player_index,
	short new_state,
	boolean reset_sounds);
static void first_person_weapon_switch_weapons(
	short local_player_index);
static void first_person_weapon_forget_weapon(
	short local_player_index);
static void first_person_weapon_new_unit(
	short local_player_index,
	long unit_index);
static void first_person_weapon_message(
	short local_player_index,
	short message_type);
static void first_person_weapon_next_state(
	short local_player_index);
static void first_person_weapon_update(
	short local_player_index);
static boolean model_build_remapping_table_for_animation_graph(
	long model_index,
	long animation_graph_index,
	short *node_remapping_table);
static void weapon_play_first_person_weapon_sound(
	long weapon_index,
	short message_type);
static long first_person_weapon_state_from_weapon_message(
	short message_type);
static long first_person_animation_type_from_weapon_state(
	short state);
static void model_remap_node_matrices_to_match_animation_graph(
	long model_index,
	struct real_matrix4x3 *model_node_matrices,
	long animation_graph_index,
	struct real_matrix4x3 const *node_matrices,
	short const *node_remapping_table);
static struct first_person_weapon *first_person_weapon_get(
	short local_player_index);
static short first_person_weapon_index_from_weapon_index(
	long weapon_index);
static short first_person_weapon_index_from_unit_index(
	long unit_index);

#ifndef HALO_XBOX_CONSOLE
/* port/common/content/game/pal_tags.c's */
boolean pal_tags_first_person_advance(short local_player_index, long graph_index, short animation_index,
	short frame_index);
real pal_tags_first_person_fraction(short local_player_index, long graph_index, short animation_index,
	short frame_index);
#endif

/* ---------- globals */

static struct first_person_weapon *first_person_weapons;
/* port: the sound manager's index of each first-person weapon's sound, kept
beside the game state: it is the mixer's (none when the sound cannot be
heard or has no channel, by the clock), and the weapon's state went on
differently with none. The state's current_sound_index holds the sound's
definition, that the sound was begun. (A stale index, after a saved game is
loaded, stops nothing: an index names its sound only.) */
static long first_person_weapon_sound_indices[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
#ifdef HALO_HALO2
/* port: the view of a unit no local player is (a Halo 3 film's Theater, the
watched player's own view: halo2/h3_theater.c) - its slot, NONE none - and
the slot posed now (first_person_weapon_posed_index): first_person_weapon_view_*
below */
static short first_person_weapon_view_index= NONE;
static short first_person_weapon_posing_index= NONE;
static boolean first_person_weapon_view_only(short local_player_index);
static void first_person_weapon_view_update(void);
static void first_person_weapon_view_message(long unit_index, long weapon_index, short message_type);
static void first_person_weapon_view_render_update(void);
static short first_person_weapon_drawn_index(void);
static long first_person_weapon_drawn_unit(void);
#endif

/* ---------- public code */

short animation_update_render_only(
	long animation_graph_index,
	struct animation_state *state,
	long *sound_index)
{
	return animation_update_internal(
		0,
		animation_graph_index,
		state,
		sound_index);
}

void first_person_weapons_initialize(
	void)
{
	first_person_weapons = (struct first_person_weapon *)game_state_malloc(
		"first person weapons",
		NULL,
		sizeof(*first_person_weapons) * MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
	match_assert(
		"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
		240,
		first_person_weapons);

	return;
}

void first_person_weapons_dispose(
	void)
{
	return;
}

void first_person_weapons_initialize_for_new_map(
	void)
{
	short local_player_index;

	for (local_player_index=0; local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		csmemset(
			&first_person_weapons[local_player_index],
			0,
			sizeof(first_person_weapons[local_player_index]));
		first_person_weapons[local_player_index].unit_index= NONE;
		/* port: no weapon, not the weapon datum 0 the clear left */
		first_person_weapons[local_player_index].weapon_index= NONE;
		first_person_weapons[local_player_index].current_sound_index= NONE;
		first_person_weapons[local_player_index].current_sound_state= NONE;
		first_person_weapon_sound_indices[local_player_index]= NONE;
	}
	HALO2(first_person_weapon_view_index= NONE; /* port: the Theater's view cleared with them (first_person_weapon_view_update) */)

	return;
}

void first_person_weapons_dispose_from_old_map(
	void)
{
	return;
}

long first_person_weapon_get_local_index(
	long weapon_index)
{
	short local_player_index;

	for (local_player_index=0; local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);

		if ((first_person_weapon->weapon_index==weapon_index HALO2(|| __extension__ ({ boolean h2_dual_fp_is_left(short, long); /* port: a dual wielder's left weapon (h2_dual_fp.c) */ h2_dual_fp_is_left(local_player_index, weapon_index); }))) && first_person_weapon->visible HALO2(&& !first_person_weapon_view_only(local_player_index) /* port: the Theater's view gives out no weapon (first_person_weapon_view_update) */))
		{
			break;
		}
	}

	return (local_player_index==MAXIMUM_NUMBER_OF_LOCAL_PLAYERS) ? NONE : local_player_index;
}

#ifdef HALO_GAME_BROWSER
/* port: a melee-only Bomb game's unseen fists (game_engine_bomb.c) show the
arms for the punch alone: the pistol's melee as far as its swing, then the
arms held there drop out of sight; never its flip and its hold after the
blow, and at any other time no arms at all */
enum
{
	/* the pistol whip's frame where the swing ends */
	FISTS_SWING_FRAME_INDEX= 10,
	/* frames the arms take to drop out of sight after it */
	FISTS_DROP_FRAME_COUNT= 5
};

/* TRUE for the fists, with the frame to show (NONE: none) and how far below
it the arms are (world units) */
static boolean first_person_weapon_fists_frame(
	struct first_person_weapon const *first_person_weapon,
	short *frame_index,
	real *drop)
{
	struct weapon_datum *weapon;
	short swing_frame_index;

	*frame_index= NONE;
	*drop= 0.0f;
	if (first_person_weapon->weapon_index==NONE)
		return FALSE;
	weapon= weapon_get(first_person_weapon->weapon_index);
	if (!game_engine_bomb_hides_weapon(weapon->definition_index))
		return FALSE;
	if (first_person_weapon->state!=_first_person_weapon_state_melee ||
		first_person_weapon->state_animation.index==NONE)
	{
		return TRUE;
	}
	swing_frame_index= FISTS_SWING_FRAME_INDEX;
	/* (the first frame is the pistol's hold) */
	if (first_person_weapon->state_animation.frame_index==0)
	{
		return TRUE;
	}
	if (first_person_weapon->state_animation.frame_index<=swing_frame_index)
	{
		*frame_index= first_person_weapon->state_animation.frame_index;
	}
	else if (first_person_weapon->state_animation.frame_index<=swing_frame_index+FISTS_DROP_FRAME_COUNT)
	{
		*frame_index= swing_frame_index;
		*drop= 0.06f*(first_person_weapon->state_animation.frame_index-swing_frame_index);
	}
	return TRUE;
}
#endif

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* port: with a tick beside the render (tick_overlap.h), the render's passes
over the first-person weapon (its pose, its draw) read its weapon and unit
once and draw only those found: the tick switches weapons (the weapon NONE,
then the next) and makes new ones while the render reads them. A change of
the weapon's visibility (which starts and stops its effects and particles:
the tick's arrays) is made at the join, after the update */
#define FP_WEAPON_INDEX render_weapon_index
#define FP_UNIT_INDEX render_unit_index
#define FP_RENDER_INDICES(first_person_weapon) \
	long const render_weapon_index = (first_person_weapon)->weapon_index; \
	long const render_unit_index = (first_person_weapon)->unit_index
#define FP_RENDER_FOUND() \
	(!halo_epoch_render_overlapped() || first_person_weapon_render_found(render_weapon_index, render_unit_index))

static boolean first_person_weapon_render_found(
	long weapon_index,
	long unit_index)
{
	if (object_try_and_get(weapon_index) && object_try_and_get(unit_index))
		return TRUE;
	halo_tick_overlap_render_race(_tick_overlap_race_first_person);
	return FALSE;
}

static signed char first_person_weapon_visibility_wanted[MAXIMUM_LOCAL_PLAYERS] = { -1, -1, -1, -1 };
static boolean first_person_weapon_visibility_deferred;

/* the join: the visibility the render asked for */
static void first_person_weapons_visibility_at_join(
	void)
{
	short local_player_index;

	first_person_weapon_visibility_deferred = FALSE;
	for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
	{
		struct first_person_weapon *first_person_weapon = first_person_weapon_get(local_player_index);
		signed char wanted = first_person_weapon_visibility_wanted[local_player_index];

		first_person_weapon_visibility_wanted[local_player_index] = -1;
		if (wanted >= 0 &&
			first_person_weapon->unit_index != NONE &&
			first_person_weapon->weapon_index != NONE &&
			(!wanted || weapon_try_and_get(first_person_weapon->weapon_index)))
		{
			first_person_weapon_set_visibility(local_player_index, (boolean)wanted);
		}
	}
}

static void first_person_weapon_render_visibility(
	short local_player_index,
	boolean visible)
{
	if (!halo_epoch_render_overlapped())
	{
		first_person_weapon_set_visibility(local_player_index, visible);
		return;
	}
	if (visible == first_person_weapon_get(local_player_index)->visible)
	{
		first_person_weapon_visibility_wanted[local_player_index] = -1;
		return;
	}
	first_person_weapon_visibility_wanted[local_player_index] = (signed char)(visible ? 1 : 0);
	if (!first_person_weapon_visibility_deferred)
		first_person_weapon_visibility_deferred = halo_tick_overlap_defer(first_person_weapons_visibility_at_join);
}
#else
#define FP_WEAPON_INDEX first_person_weapon->weapon_index
#define FP_UNIT_INDEX first_person_weapon->unit_index
#endif

/* port: display.first_person_weapon: false leaves the weapon and arms
undrawn (their animation, lights and markers go on as before: only the
drawing is skipped). Not the Xbox's: its config.toml has no such key (read
as false there), so the weapon is always drawn, as retail. */
static boolean first_person_weapon_shown(
	void)
{
#ifdef HALO_XBOX_CONSOLE
	return TRUE;
#else
	extern int config_boolean(char const *name);
	extern unsigned long config_changes(void);
	static unsigned long read_at = (unsigned long)-1;
	static boolean shown = TRUE;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		shown = config_boolean("display.first_person_weapon") != 0;
	}
	return shown;
#endif
}

void first_person_weapon_draw(
	void)
{
	if (render.local_player_index!=NONE && first_person_weapon_shown() HALO2(&& first_person_weapon_drawn_index()!=NONE /* port: the Theater's view of a unit no local player is draws its own slot (first_person_weapon_view_update) */))
	{
		struct first_person_weapon *first_person_weapon= first_person_weapon_get(HALO2_ELSE(first_person_weapon_drawn_index(), render.local_player_index));
#ifdef HALO_CONSOLE_TICK_OVERLAP
		FP_RENDER_INDICES(first_person_weapon);
#endif

		if (HALO2_ELSE(first_person_weapon_drawn_unit(), local_player_get_player_index(render.local_player_index))!=NONE)
		{
			long unit_index= HALO2_ELSE(first_person_weapon_drawn_unit(), player_get(
				local_player_get_player_index(render.local_player_index))->unit_index);

			if (unit_index!=NONE &&
				first_person_weapon->visible &&
				FP_UNIT_INDEX!=NONE &&
				FP_WEAPON_INDEX!=NONE
#ifdef HALO_CONSOLE_TICK_OVERLAP
				&& FP_RENDER_FOUND() && (!halo_epoch_render_overlapped() || first_person_weapon_render_found(unit_index, unit_index))
#endif
				)
			{
				struct unit_datum *unit= unit_get(unit_index);
				struct weapon_datum *weapon= weapon_get(FP_WEAPON_INDEX);
				struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

				if (HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index)!=NONE)
				{
					struct real_matrix4x3 model_node_matrices[MAXIMUM_NODES_PER_ANIMATION];
					struct render_model_effect model_effect;
					struct game_globals_first_person_interface *first_person_interface=
						TAG_BLOCK_GET_ELEMENT(
							&scenario_get_game_globals()->first_person_interface,
							0,
							struct game_globals_first_person_interface);
					struct animation_graph *animation_graph= animation_graph_definition_get(
						HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index));
					struct render_lighting *lighting= object_get_cached_render_lighting(unit_index, FLT_MAX); HALO2({ struct render_lighting *h3_first_person_lighting(long, struct render_lighting *); /* port: on a Halo 3 level the first-person view lit by the player's light of this frame (h3_object_light.c) */ lighting= h3_first_person_lighting(unit_index, lighting); })
#ifdef HALO_GAME_BROWSER
					short fists_frame_index;
					real fists_drop;
#endif
					/* port: between the last two ticks, as the world's
					units are drawn (render_interpolation.c) */
					real camouflage_super_amount;
					real active_camouflage= unit_get_drawn_camouflage(unit_index, &camouflage_super_amount);

					model_effect.modifier_shader= NULL;
					if (TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit) ||
						active_camouflage>0.0f)
					{
						model_effect.type= _render_model_effect_type_active_camouflage;
						model_effect.intensity= active_camouflage;
						model_effect.parameter= camouflage_super_amount;
						model_effect.source_object_index= unit_index;
						model_effect.source_object_centroid= render.camera.position;
					}
					else
					{
						model_effect.type= _render_model_effect_type_none;
					}

					/* (port: the arms alone for a melee-only Bomb game's unseen
					fists, game_engine_bomb.c) */
					if (first_person_weapon->weapon_node_remapping_table_valid &&
						HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_model.index)!=NONE
#ifdef HALO_GAME_BROWSER
						&& !game_engine_bomb_hides_weapon(weapon->definition_index)
#endif
						)
					{
						model_remap_node_matrices_to_match_animation_graph(
							HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_model.index),
							model_node_matrices,
							HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index),
							first_person_weapon->node_matrices,
							first_person_weapon->weapon_node_remapping_table);
						render_model(
							HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_model.index),
							0.0f,
							model_node_matrices,
							NULL,
							object_get_change_colors(HALO2_ELSE(__extension__ ({ long halo2_first_person_colour_object(long, long); /* port: a Halo 2 model's arms in the player's colours (h2_bugfix1.c) */ halo2_first_person_colour_object(FP_WEAPON_INDEX, unit_index); }), FP_WEAPON_INDEX)),
							object_get_function_values(FP_WEAPON_INDEX),
							lighting,
							&render.camera.position,
							0.0f,
							&model_effect,
							FP_WEAPON_INDEX,
							0,
							FLAG(_render_model_first_person_bit));
					}

					/* (port: the unseen fists' arms only for the punch:
					first_person_weapon_fists_frame) */
					if (first_person_weapon->hands_node_remapping_table_valid &&
						first_person_interface->hands.index!=NONE
#ifdef HALO_GAME_BROWSER
						&& (!first_person_weapon_fists_frame(first_person_weapon, &fists_frame_index, &fists_drop) ||
							fists_frame_index!=NONE)
#endif
						)
					{
						model_remap_node_matrices_to_match_animation_graph(
							first_person_interface->hands.index,
							model_node_matrices,
							HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index),
							first_person_weapon->node_matrices,
							first_person_weapon->hands_node_remapping_table); HALO2({ extern void const *h3_gameplay_shield_hands(long, real const **, real const **); real const *hand_colours, *hand_values; void const *hand_shader = h3_gameplay_shield_hands(unit_index, &hand_colours, &hand_values); /* port: Halo 3's shield over the hands (h3_gameplay.c) */ if (hand_shader) { model_effect.modifier_shader= (void *)hand_shader; model_effect.modifier_animation.colors= (void *)hand_colours; model_effect.modifier_animation.values= (void *)hand_values; } })
						render_model(
							first_person_interface->hands.index,
							0.0f,
							model_node_matrices,
							NULL,
							object_get_change_colors(unit_index),
							object_get_function_values(unit_index),
							lighting,
							&render.camera.position,
							0.0f,
							&model_effect,
							FP_WEAPON_INDEX,
							0,
							FLAG(_render_model_first_person_bit));
					}
					HALO2(model_effect.modifier_shader= NULL;) HALO2({ void h2_dual_fp_draw(long, struct render_lighting const *, struct render_model_effect const *); /* port: a dual wielder's left weapon in first person (h2_dual_fp.c) */ h2_dual_fp_draw(unit_index, lighting, &model_effect); })
				}
			}
		}
	}

	return;
}

#ifdef HALO_CONSOLE_FILL_SAVERS
boolean model_screen_box_grow(long model_definition_index, real_matrix4x3 const *node_matrices, short node_count,
	struct render_frustum const *frustum, real scale, boolean all_parts, real *box);
real first_person_weapon_projection_scale(void);

/* port: render_window's late sky (render.c, #1555): the screen box (x0, y0,
x1, y1, the viewport's -1 to 1, y down) the first-person weapon's and hands'
transparent parts (every part, while camouflaged) can be drawn in this
frame, as first_person_weapon_draw draws them. Those parts are drawn among
the opaque scene and blend over what is under them, the sky where nothing
else is: render_window draws the sky first inside this box. FALSE: none
drawn; the whole screen when it can't be told */
boolean first_person_weapon_screen_box(
	struct render_frustum const *frustum,
	real *box)
{
	boolean any = FALSE;

	box[0] = box[1] = 1.f;
	box[2] = box[3] = -1.f;
	if (render.local_player_index!=NONE && first_person_weapon_shown() &&
		local_player_get_player_index(render.local_player_index)!=NONE)
	{
		struct first_person_weapon *first_person_weapon= first_person_weapon_get(render.local_player_index);
#ifdef HALO_CONSOLE_TICK_OVERLAP
		FP_RENDER_INDICES(first_person_weapon);
#endif
		long unit_index= player_get(local_player_get_player_index(render.local_player_index))->unit_index;

		if (unit_index!=NONE &&
			first_person_weapon->visible &&
			FP_UNIT_INDEX!=NONE &&
			FP_WEAPON_INDEX!=NONE
#ifdef HALO_CONSOLE_TICK_OVERLAP
			&& FP_RENDER_FOUND() && (!halo_epoch_render_overlapped() || first_person_weapon_render_found(unit_index, unit_index))
#endif
			)
		{
			struct unit_datum *unit= unit_get(unit_index);
			struct weapon_datum *weapon= weapon_get(FP_WEAPON_INDEX);
			struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));
			long animations= HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index);

			if (animations!=NONE)
			{
				struct real_matrix4x3 model_node_matrices[MAXIMUM_NODES_PER_ANIMATION];
				struct game_globals_first_person_interface *first_person_interface=
					TAG_BLOCK_GET_ELEMENT(&scenario_get_game_globals()->first_person_interface, 0,
						struct game_globals_first_person_interface);
				real camouflage_super_amount;
				boolean all_parts= TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit) ||
					unit_get_drawn_camouflage(unit_index, &camouflage_super_amount)>0.0f;
				real scale= first_person_weapon_projection_scale();
				boolean known= TRUE;

				if (first_person_weapon->weapon_node_remapping_table_valid &&
					HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_model.index)!=NONE)
				{
					model_remap_node_matrices_to_match_animation_graph(
						HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_model.index),
						model_node_matrices, animations, first_person_weapon->node_matrices,
						first_person_weapon->weapon_node_remapping_table);
					known&= model_screen_box_grow(HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_model.index),
						model_node_matrices, MAXIMUM_NODES_PER_ANIMATION, frustum, scale, all_parts, box);
					any= TRUE;
				}
				if (first_person_weapon->hands_node_remapping_table_valid &&
					first_person_interface->hands.index!=NONE)
				{
					model_remap_node_matrices_to_match_animation_graph(
						first_person_interface->hands.index,
						model_node_matrices, animations, first_person_weapon->node_matrices,
						first_person_weapon->hands_node_remapping_table);
					known&= model_screen_box_grow(first_person_interface->hands.index,
						model_node_matrices, MAXIMUM_NODES_PER_ANIMATION, frustum, scale, all_parts, box);
					any= TRUE;
				}
				if (any && !known)
				{
					box[0] = box[1] = -1.f;
					box[2] = box[3] = 1.f;
				}
			}
		}
	}

	return any && box[0]<=box[2] && box[1]<=box[3];
}

#endif
short first_person_weapon_get_marker_by_name(
	long weapon_index,
	char const *name,
	struct object_marker *markers,
	short maximum_marker_count)
{
	short marker_count= 0;
	struct weapon_datum *weapon= weapon_try_and_get(weapon_index);

	if (weapon)
	{
		short local_player_index= first_person_weapon_index_from_weapon_index(weapon_index);

		if (local_player_index!=NONE &&
			director_get_perspective(local_player_index)==_director_perspective_first_person)
		{
			struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);
			struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

			if (first_person_weapon->weapon_node_remapping_table_valid &&
				HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_model.index)!=NONE &&
				HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index)!=NONE)
			{
				marker_count= model_get_marker_by_name(
					HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_model.index),
					name,
					NULL,
					first_person_weapon->weapon_node_remapping_table,
					(short)animation_graph_definition_get(
						HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index))->nodes.count,
					first_person_weapon->node_matrices,
					FALSE,
					markers,
					maximum_marker_count);
			}
		}
		HALO2(else if (local_player_index==NONE) { short h2_dual_fp_markers(long, char const *, struct object_marker *, short); /* port: a dual wielder's left weapon (h2_dual_fp.c) */ marker_count= h2_dual_fp_markers(weapon_index, name, markers, maximum_marker_count); })
	}

	return marker_count;
}

void first_person_weapon_render_update(
	void)
{
	if (render.local_player_index!=NONE)
	{
		struct first_person_weapon *first_person_weapon= first_person_weapon_get(render.local_player_index);
#ifdef HALO_CONSOLE_TICK_OVERLAP
		FP_RENDER_INDICES(first_person_weapon);
#endif

		if (FP_UNIT_INDEX!=NONE &&
			FP_WEAPON_INDEX!=NONE
#ifdef HALO_CONSOLE_TICK_OVERLAP
			&& FP_RENDER_FOUND()
#endif
			)
		{
			boolean visible= director_get_perspective(render.local_player_index)==_director_perspective_first_person &&
				player_control_get_zoom_level(render.local_player_index)==NONE &&
				!mcc_skull_active(MCC_SKULL_BLIND); /* port: MCC's Blind skull (mcc_skulls.c) */ HALO2({ boolean hud1_zoom_weapon_shown(short, boolean *, real *); boolean hud1_shown; real hud1_drop; /* port: a Halo 2 / Halo 3 zoom's timing - the weapon goes after the press and comes back raised after a zoom out (hud1_zoom.c) */ if (hud1_zoom_weapon_shown(render.local_player_index, &hud1_shown, &hud1_drop)) visible= director_get_perspective(render.local_player_index)==_director_perspective_first_person && hud1_shown && !mcc_skull_active(MCC_SKULL_BLIND); })

#ifdef HALO_CONSOLE_TICK_OVERLAP
			first_person_weapon_render_visibility(render.local_player_index, visible);
#else
			first_person_weapon_set_visibility(render.local_player_index, visible);
#endif
			if (first_person_weapon->visible)
			{
				first_person_weapon_build_node_matrices(render.local_player_index);
				HALO2({ void h2_dual_fp_pose(long); /* port: a dual wielder's left weapon with it (h2_dual_fp.c) */ h2_dual_fp_pose(FP_UNIT_INDEX); })
			}
		}
		HALO2(first_person_weapon_view_render_update(); /* port: the Theater's view of a unit no local player is */)
	}

	return;
}

short first_person_weapon_get_marker_by_name_render(
	long weapon_index,
	char const *name,
	struct object_marker *markers,
	short maximum_marker_count)
{
	if (render.local_player_index==first_person_weapon_index_from_weapon_index(weapon_index) HALO2(|| __extension__ ({ boolean h2_dual_fp_is_left(short, long); /* port: a dual wielder's left weapon (h2_dual_fp.c) */ h2_dual_fp_is_left(render.local_player_index, weapon_index); })))
	{
		return first_person_weapon_get_marker_by_name(
			weapon_index,
			name,
			markers,
			maximum_marker_count);
	}

	return 0;
}

void first_person_weapon_center_flashlight(
	long unit_index,
	real_point3d *position,
	real_vector3d *forward,
	real_vector3d *up)
{
	short local_player_index= first_person_weapon_index_from_unit_index(unit_index);

	if (local_player_index!=NONE)
	{
		struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);

		if (first_person_weapon->visible)
		{
			struct object_marker marker;

			if (first_person_weapon_get_marker_by_name(
				first_person_weapon->weapon_index,
				"flashlight",
				&marker,
				1)>0)
			{
				position->x= marker.matrix.position.x - marker.matrix.forward.i*0.5f;
				position->y= marker.matrix.position.y - marker.matrix.forward.j*0.5f;
				position->z= marker.matrix.position.z - marker.matrix.forward.k*0.5f;
				*forward= marker.matrix.forward;
				*up= marker.matrix.up;
			}
		}
	}

	return;
}

boolean first_person_weapon_adjust_light(
	long weapon_index,
	char const *marker_name,
	real_point3d *position,
	real_vector3d *forward,
	real_vector3d *up)
{
	struct weapon_datum *weapon= weapon_get(weapon_index);
	struct unit_datum *unit= unit_get(weapon->object.parent_object_index);
	long player_index= unit->unit.player_index;
	boolean adjusted= FALSE;

	if (player_index!=NONE)
	{
		struct player_datum *player= player_get(player_index);
		short local_player_index= player->local_player_index;
		struct object_marker marker;

		if (local_player_index!=NONE &&
			local_player_index==render.local_player_index &&
			first_person_weapon_get(local_player_index)->visible &&
			first_person_weapon_get_marker_by_name(weapon_index, marker_name, &marker, 1)>0)
		{
			*position= marker.matrix.position;
			*forward= marker.matrix.forward;
			*up= marker.matrix.up;
			adjusted= TRUE;
		}
	}

	return adjusted;
}

void first_person_weapon_message_from_unit(
	long unit_index,
	short message_type)
{
	short local_player_index= first_person_weapon_index_from_unit_index(unit_index);

	first_person_weapon_message(local_player_index, message_type);
	if (local_player_index==NONE)
	{
		struct unit_datum *unit= unit_get(unit_index);

		HALO2(first_person_weapon_view_message(unit_index, NONE, message_type); /* port: the Theater's view of the unit too */)

		/* port: the weapon in hand's object (not its slot's number, which
		played some other object's sound) */
		if (unit->unit.current_weapon_index>=0 &&
			unit->unit.current_weapon_index<MAXIMUM_WEAPONS_PER_UNIT)
		{
			weapon_play_first_person_weapon_sound(
				unit->unit.weapon_object_indices[unit->unit.current_weapon_index],
				message_type);
		}
	}

	return;
}

void first_person_weapon_message_from_weapon(
	long weapon_index,
	short message_type)
{
	short local_player_index= first_person_weapon_index_from_weapon_index(weapon_index);

	first_person_weapon_message(local_player_index, message_type);
	if (local_player_index==NONE)
	{
		HALO2(first_person_weapon_view_message(NONE, weapon_index, message_type); /* port: the Theater's view of its unit too */)
		weapon_play_first_person_weapon_sound(weapon_index, message_type);
	}

	return;
}

struct real_matrix4x3 *first_person_weapon_get_node_matrix(
	short local_player_index,
	short node_index)
{
	struct first_person_weapon *first_person_weapon;
	struct weapon_datum *weapon;
	struct weapon_definition *weapon_definition;
	struct animation_graph *animation_graph;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
		1433,
		local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
	HALO2(if (node_index>=MAXIMUM_NODES_PER_ANIMATION) { struct real_matrix4x3 *h2_dual_fp_node_matrix(short, short); /* port: a dual wielder's left weapon's (h2_dual_fp.c) */ return h2_dual_fp_node_matrix(local_player_index, node_index); })
	first_person_weapon = &first_person_weapons[local_player_index];
	/* port: the last matrices built when the weapon is gone (an effect or
	particle on it asking before first_person_weapon_forget_weapon stopped
	them was a NULL weapon, and a crash) */
	weapon = first_person_weapon->weapon_index!=NONE ? weapon_try_and_get(first_person_weapon->weapon_index) : NULL;
	if (!weapon)
	{
		return &first_person_weapon->node_matrices[
			node_index>=0 && node_index<MAXIMUM_NODES_PER_ANIMATION ? node_index : 0];
	}
	weapon_definition = HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));
	animation_graph = animation_graph_definition_get(
		HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index));
	match_assert(
		"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
		718,
		node_index>=0 && node_index<animation_graph->nodes.count);

	return &first_person_weapon->node_matrices[node_index];
}

void first_person_weapons_update(
	void)
{
	short local_player_index;

	for (local_player_index=0; local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		long player_index= local_player_get_player_index(local_player_index);

		if (player_index!=NONE)
		{
			struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);
			long unit_index= player_get(player_index)->unit_index;

			if (first_person_weapon->unit_index!=unit_index)
			{
				first_person_weapon_new_unit(local_player_index, unit_index);
			}
			if (first_person_weapon->weapon_index==NONE)
			{
				first_person_weapon_switch_weapons(local_player_index);
			}
			first_person_weapon_update(local_player_index);
		}
	}
	HALO2(first_person_weapon_view_update(); /* port: the Theater's view of a unit no local player is */)

	return;
}

/* ---------- private code */

static void first_person_weapon_set_visibility(
	short local_player_index,
	boolean visible)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);

	if (visible!=first_person_weapon->visible)
	{
		if (visible)
		{
			match_assert(
				"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
				1555,
				first_person_weapon->weapon_index!=NONE);
			HALO2(if (!first_person_weapon_view_only(local_player_index)) /* port: none onto the Theater's view (first_person_weapon_view_update) */) effects_start_on_first_person_weapon(local_player_index, first_person_weapon->weapon_index);
		}
		else HALO2(if (!first_person_weapon_view_only(local_player_index)) /* port: (as above) */)
		{
			effects_stop_on_first_person_weapon(local_player_index);
			particles_stop_on_first_person_weapon(local_player_index);
		}
		first_person_weapon->visible= visible;
	}

	return;
}

/* port: the weapon dropped or deleted: hidden first, which stops the effects
and particles that follow it in first person (they asked for the weapon's
nodes, and found none, until the next update switched weapons; the
renderer shows the next weapon again) */
static void first_person_weapon_forget_weapon(
	short local_player_index)
{
	first_person_weapon_set_visibility(local_player_index, FALSE);
	first_person_weapon_get(local_player_index)->weapon_index= NONE;

	return;
}

/* port: MCC equipment replacement invalidates the cached weapon before deletion. */
#if defined(HALO_MCC) && HALO_MCC
#include "mcc_first_person.inl"
#endif

static void first_person_weapon_predict(
	short local_player_index)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);

	if (first_person_weapon->weapon_index!=NONE)
	{
		struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);
		struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

		predicted_resources_precache(&weapon_definition->weapon.predicted_resources);
	}
	first_person_weapon->ticks_until_predict= TICKS_PER_SECOND;

	return;
}

static void first_person_weapon_start_interpolation(
	short local_player_index,
	short frame_count)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);
	struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);
	struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));
	struct animation_graph *animation_graph= animation_graph_definition_get(
		HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index));

	/* port: no more nodes than the weapon's orientations hold (a map's count) */
	csmemcpy(
		first_person_weapon->original_node_orientations,
		first_person_weapon->node_orientations,
		PIN(animation_graph->nodes.count, 0, MAXIMUM_NODES_PER_ANIMATION)*sizeof(real_orientation));
	if (frame_count>=first_person_weapon->interpolation_frame_count-
		first_person_weapon->interpolation_frame_index)
	{
		first_person_weapon->interpolation_frame_index= 0;
		first_person_weapon->interpolation_frame_count= frame_count;
	}

	return;
}

static void first_person_weapon_set_state(
	short local_player_index,
	short new_state,
	boolean reset_sounds)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);

	if (first_person_weapon->weapon_index!=NONE)
	{
		struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);

		if (TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit))
		{
			switch (new_state)
			{
				case _first_person_weapon_state_ready:
					new_state= _first_person_weapon_state_overheating_again;
					break;

				case _first_person_weapon_state_throw_grenade:
					new_state= _first_person_weapon_state_throw_grenade_overheated;
					break;
			}
		}
	}

	HALO2(if (HALO2_SCRIPTS_LEVEL() && new_state==_first_person_weapon_state_put_away && first_person_weapon->state==_first_person_weapon_state_put_away) return; /* port: a Halo 2 weapon switch has already begun the lowering (h2_spec_play.c) */)

	switch (new_state)
	{
		case _first_person_weapon_state_ready:
			if (first_person_weapon->state==_first_person_weapon_state_ready)
			{
				new_state= NONE;
			}
			break;

		case _first_person_weapon_state_light_off:
		case _first_person_weapon_state_light_on:
			if (first_person_weapon->state!=_first_person_weapon_state_idle &&
				first_person_weapon->state!=_first_person_weapon_state_posing)
			{
				new_state= NONE;
			}
			break;

		case _first_person_weapon_state_primary_fire:
		case _first_person_weapon_state_secondary_fire:
		case _first_person_weapon_state_primary_misfire:
		case _first_person_weapon_state_secondary_misfire:
			if (first_person_weapon->state!=_first_person_weapon_state_idle &&
				first_person_weapon->state!=_first_person_weapon_state_posing &&
				first_person_weapon->state!=_first_person_weapon_state_primary_fire &&
				first_person_weapon->state!=_first_person_weapon_state_charged &&
				first_person_weapon->state!=_first_person_weapon_state_shotgun_enter_reload &&
				first_person_weapon->state!=_first_person_weapon_state_overheated_exit &&
				first_person_weapon->state!=_first_person_weapon_state_shotgun_exit_reload_empty &&
				first_person_weapon->state!=_first_person_weapon_state_shotgun_exit_reload_full &&
				first_person_weapon->state!=_first_person_weapon_state_reload_while_empty &&
				first_person_weapon->state!=_first_person_weapon_state_reload_while_full)
			{
				new_state= NONE;
			}
			break;
	}

	if (new_state!=NONE && first_person_weapon->weapon_index!=NONE)
	{
		struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);
		struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));
		short animation_type;
		short interpolation_frame_count;

		if (weapon_definition->weapon.weapon_type==_weapon_type_plasma_pistol &&
			new_state==_first_person_weapon_state_overheated &&
			!TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit))
		{
			new_state= _first_person_weapon_state_idle;
		}
		animation_type= (short)first_person_animation_type_from_weapon_state(new_state);
		if (weapon_definition->weapon.weapon_type==_weapon_type_shotgun &&
			first_person_weapon->state==_first_person_weapon_state_shotgun_exit_reload_empty)
		{
			interpolation_frame_count= 0;
		}
		else
		{
			switch (new_state)
			{
				case _first_person_weapon_state_overheated:
				case _first_person_weapon_state_melee:
				case _first_person_weapon_state_ready:
					interpolation_frame_count= 0;
					break;

				case _first_person_weapon_state_primary_fire:
				case _first_person_weapon_state_secondary_fire:
				case _first_person_weapon_state_primary_misfire:
				case _first_person_weapon_state_secondary_misfire:
					interpolation_frame_count= 3;
					break;

				default:
					interpolation_frame_count= 6;
					break;
			}
		}
		HALO2({ short h2_fp_blend_frames(short kind, short frames); /* port: a Halo 2 level's blends from one first-person animation into the next (h2_dual_fp.c) */ switch (new_state) { case _first_person_weapon_state_primary_fire: case _first_person_weapon_state_secondary_fire: case _first_person_weapon_state_primary_misfire: case _first_person_weapon_state_secondary_misfire: case _first_person_weapon_state_overheated: case _first_person_weapon_state_ready: case _first_person_weapon_state_overheating_again: case _first_person_weapon_state_shotgun_exit_reload_empty: case _first_person_weapon_state_shotgun_exit_reload_full: interpolation_frame_count= h2_fp_blend_frames(0, interpolation_frame_count); break; case _first_person_weapon_state_melee: case _first_person_weapon_state_reload_while_empty: case _first_person_weapon_state_reload_while_full: case _first_person_weapon_state_shotgun_enter_reload: interpolation_frame_count= h2_fp_blend_frames(1, interpolation_frame_count); break; case _first_person_weapon_state_put_away: interpolation_frame_count= h2_fp_blend_frames(3, interpolation_frame_count); break; default: interpolation_frame_count= h2_fp_blend_frames(2, interpolation_frame_count); break; } })

		if (first_person_weapon->unit_index!=NONE &&
			first_person_weapon->weapon_index!=NONE)
		{
			struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);
			struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));
			struct animation_graph *animation_graph= animation_graph_definition_get(
				HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index));

			if (animation_graph->first_person_weapon_animations.count)
			{
				struct animation_graph_first_person_weapon_animations *first_person_weapon_animations=
					TAG_BLOCK_GET_ELEMENT(
						&animation_graph->first_person_weapon_animations,
						HALO2_ELSE((__extension__ ({ short h2_dual_fp_set(long, long); /* port: a dual wielder's weapons play their graph's dual wielded set (h2_dual_fp.c) */ h2_dual_fp_set(first_person_weapon->unit_index, animation_graph->first_person_weapon_animations.count); })), (0)),
						struct animation_graph_first_person_weapon_animations);

				if (first_person_weapon_animations &&
					animation_type>=0 &&
					animation_type<first_person_weapon_animations->animations.count)
				{
					short animation_index= animation_graph_animation_index_get(
						&first_person_weapon_animations->animations)[animation_type].animation_index;

					if (animation_index!=NONE)
					{
						if (reset_sounds &&
							first_person_weapon->current_sound_index!=NONE &&
							first_person_weapon->current_sound_state!=_first_person_weapon_state_overheating)
						{
							/* port: the sound manager's index (above) */
							sound_stop_impulse(first_person_weapon_sound_indices[first_person_weapon-first_person_weapons]);
							first_person_weapon_sound_indices[first_person_weapon-first_person_weapons]= NONE;
							first_person_weapon->current_sound_index= NONE;
							first_person_weapon->current_sound_state= NONE;
						}
						if (interpolation_frame_count>0)
						{
							first_person_weapon_start_interpolation(
								local_player_index,
								interpolation_frame_count);
						}
						else
						{
							/* port: a cut, not blended between ticks either
							(port/linux/game/render_interpolation.c) */
							render_interpolation_first_person_cut(local_player_index);
						}
						first_person_weapon->state= new_state;
						first_person_weapon->state_animation.index= animation_index;
						first_person_weapon->state_animation.frame_index= 0;
					}
				}
			}
		}
	}

	return;
}

/* port: the weapon's orientations are the animation graph's nodes (64 at
most, the weapon's arrays): an animation of more nodes than the graph has,
or than the arrays hold (the map's counts), is not applied, said once. Every
retail first-person animation has the graph's count (up to 54). That is not
the first-person model's count (up to 17, the weapon without the hands),
which every retail animation is above. */
static boolean first_person_weapon_animation_fits(
	struct animation_graph const *animation_graph,
	struct animation const *animation)
{
	static boolean too_many_nodes_reported = FALSE;

	if (animation->node_count>=0 &&
		animation->node_count<=animation_graph->nodes.count &&
		animation->node_count<=MAXIMUM_NODES_PER_ANIMATION)
	{
		return TRUE;
	}

	if (!too_many_nodes_reported)
	{
		too_many_nodes_reported= TRUE;
		error(
			_error_silent,
			"first person animation %.32s of %d nodes (the graph has %d) not applied",
			animation->name,
			animation->node_count,
			animation_graph->nodes.count);
	}

	return FALSE;
}

static void first_person_weapon_build_node_matrices(
	short local_player_index)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);
#ifdef HALO_CONSOLE_TICK_OVERLAP
	FP_RENDER_INDICES(first_person_weapon);
#endif

	if (!first_person_weapon->rendered)
	{
		euler_angles2d_from_vector3d(&first_person_weapon->render_facing, &render.camera.forward);
		first_person_weapon->render_position= render.camera.position;
	}
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
	/* The native ports draw several frames per tick. The turning sway
	(first_person_weapon_update) takes the facing change since the last
	frame as a tick's worth: move the last facing on once a tick. */
	{
		static long last_render_ticks[MAXIMUM_LOCAL_PLAYERS] = { NONE, NONE, NONE, NONE };

		if (!halo_interpolation_enabled() || last_render_ticks[local_player_index] != game_time_get())
		{
			first_person_weapon->last_render_facing= first_person_weapon->render_facing;
			first_person_weapon->last_render_position= first_person_weapon->render_position;
			last_render_ticks[local_player_index]= game_time_get();
		}
	}
#else
	first_person_weapon->last_render_facing= first_person_weapon->render_facing;
	first_person_weapon->last_render_position= first_person_weapon->render_position;
#endif
	euler_angles2d_from_vector3d(&first_person_weapon->render_facing, &render.camera.forward);
	first_person_weapon->render_position= render.camera.position;
	first_person_weapon->render_forward= render.camera.forward;
	first_person_weapon->rendered= TRUE;

	if (FP_WEAPON_INDEX!=NONE &&
		!weapon_try_and_get(FP_WEAPON_INDEX))
	{
#ifdef HALO_CONSOLE_TICK_OVERLAP
		/* (one the tick has just made, or the tick's to forget, when one
		runs beside the render) */
		if (halo_epoch_render_overlapped())
			return;
#endif
		error(
			_error_log,
			"local player %d, weapon (0x%x), deleted unexpectedly",
			local_player_index,
			FP_WEAPON_INDEX);
		first_person_weapon_forget_weapon(local_player_index);
	}

	if (FP_WEAPON_INDEX!=NONE
#ifdef HALO_CONSOLE_TICK_OVERLAP
		&& FP_RENDER_FOUND()
#endif
		)
	{
		struct weapon_datum *weapon= weapon_get(FP_WEAPON_INDEX);
		struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));
		struct model *model= model_definition_get(
			HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_model.index));
		struct animation_graph *animation_graph= animation_graph_definition_get(
			HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index));
#ifdef HALO_GAME_BROWSER
		short fists_frame_index;
		real fists_drop;
		boolean fists= first_person_weapon_fists_frame(first_person_weapon, &fists_frame_index, &fists_drop);
#endif

		if (animation_graph->first_person_weapon_animations.count)
		{
			struct animation_graph_first_person_weapon_animations *first_person_weapon_animations=
				TAG_BLOCK_GET_ELEMENT(
					&animation_graph->first_person_weapon_animations,
					HALO2_ELSE((__extension__ ({ short h2_dual_fp_set(long, long); /* port: a dual wielder's weapons play their graph's dual wielded set (h2_dual_fp.c) */ h2_dual_fp_set(FP_UNIT_INDEX, animation_graph->first_person_weapon_animations.count); })), (0)),
					struct animation_graph_first_person_weapon_animations);

			if (first_person_weapon_animations)
			{
				short firing_animation_index;
				short overlay_animation_index;

				if (first_person_weapon->state_animation.index!=NONE)
				{
					struct animation *state_animation= TAG_BLOCK_GET_ELEMENT(
						&animation_graph->animations,
						first_person_weapon->state_animation.index,
						struct animation);

					short frame_index= first_person_weapon->state_animation.frame_index;
					boolean held= FALSE;

#ifdef HALO_GAME_BROWSER
					/* (port: the unseen fists' arms held at the swing's end) */
					if (fists && fists_frame_index!=NONE && fists_frame_index!=frame_index)
					{
						frame_index= fists_frame_index;
						held= TRUE;
					}
#endif
					animation_get_node_orientations(
						NULL,
						state_animation,
						frame_index,
						first_person_weapon->node_orientations);
#ifndef HALO_XBOX_CONSOLE
					/* port: a PAL map's animation, slowed to the NTSC maps' pace,
					between the frame it is on and the next: held on the frame, it
					stood still for that tick, and a reload moved in fits and starts
					(port/common/content/game/pal_tags.c) */
					{
						real fraction= pal_tags_first_person_fraction(
							local_player_index,
							HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index),
							first_person_weapon->state_animation.index,
							first_person_weapon->state_animation.frame_index);

						if (fraction>0.0f && !held &&
							first_person_weapon->state_animation.frame_index+1<state_animation->frame_count)
						{
							real_orientation next_node_orientations[MAXIMUM_NODES_PER_ANIMATION];
							short node_index;

							animation_get_node_orientations(
								NULL,
								state_animation,
								(short)(first_person_weapon->state_animation.frame_index+1),
								next_node_orientations);
							/* port: no more nodes than the orientations hold (a
							map's count) */
							for (node_index= 0; node_index<MIN(state_animation->node_count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
							{
								orientations_interpolate(
									&first_person_weapon->node_orientations[node_index],
									&next_node_orientations[node_index],
									fraction,
									&first_person_weapon->node_orientations[node_index]);
							}
						}
					}
#endif
				}
				else
				{
					match_vassert(
						"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
						1294,
						FALSE,
						NULL);
					model_get_node_orientations(model, first_person_weapon->node_orientations);
				}

				firing_animation_index= VALID_INDEX(
					_first_person_weapon_animation_ammunition,
					first_person_weapon_animations->animations.count) ?
					animation_graph_animation_index_get(
						&first_person_weapon_animations->animations)
							[_first_person_weapon_animation_ammunition].animation_index :
					(short)NONE;
				if (firing_animation_index!=NONE)
				{
					struct animation *firing_animation= TAG_BLOCK_GET_ELEMENT(
						&animation_graph->animations,
						firing_animation_index,
						struct animation);

					/* port: and one of the graph's nodes (see first_person_weapon_animation_fits) */
					if (!first_person_weapon_animation_fits(animation_graph, firing_animation))
					{
						/* (not applied) */
					}
					else if (weapon_definition->weapon.weapon_type==_weapon_type_needler &&
						(first_person_weapons->state==_first_person_weapon_state_reload_while_empty ||
						first_person_weapons->state==_first_person_weapon_state_reload_while_full))
					{
						short frame_index= weapon->weapon.magazines[0].rounds_loaded;
						short settle_ticks= weapon->weapon.magazines[0].original_time-
							weapon->weapon.magazines[0].state_timer;

						if (settle_ticks>=FIRST_PERSON_WEAPON_RELOAD_SETTLE_TICKS)
						{
							struct weapon_magazine_definition *magazine_definition= TAG_BLOCK_GET_ELEMENT(
								&weapon_definition->weapon.magazines,
								0,
								struct weapon_magazine_definition);
							real settle_fraction= (settle_ticks-FIRST_PERSON_WEAPON_RELOAD_SETTLE_TICKS)*0.2f;
							short predicted_frame_index;

							if (settle_fraction>1.0f)
							{
								settle_fraction= 1.0f;
							}
							predicted_frame_index= (short)MIN(
								weapon->weapon.magazines[0].rounds_total,
								magazine_definition->rounds_loaded_maximum);
							frame_index= (short)((predicted_frame_index-frame_index)*settle_fraction)+
								frame_index;
						}
						overlay_animation_apply(
							firing_animation,
							frame_index,
							first_person_weapon->node_orientations);
					}
					else if (weapon->weapon.magazines[0].rounds_loaded<firing_animation->frame_count)
					{
						overlay_animation_apply(
							firing_animation,
							weapon->weapon.magazines[0].rounds_loaded,
							first_person_weapon->node_orientations);
					}
				}

				if (first_person_weapon->moving_animation.index!=NONE)
				{
					struct animation *moving_animation= TAG_BLOCK_GET_ELEMENT(
						&animation_graph->animations,
						first_person_weapon->moving_animation.index,
						struct animation);

					/* port: and one of the graph's nodes */
					if (first_person_weapon_animation_fits(animation_graph, moving_animation))
					{
						overlay_animation_apply(
							moving_animation,
							first_person_weapon->moving_animation.frame_index,
							first_person_weapon->node_orientations);
					}
				}

				if (first_person_weapon->overcharged_jitter_animation.index!=NONE)
				{
					struct animation *overcharged_jitter_animation= TAG_BLOCK_GET_ELEMENT(
						&animation_graph->animations,
						first_person_weapon->overcharged_jitter_animation.index,
						struct animation);

					/* port: and one of the graph's nodes */
					if (first_person_weapon_animation_fits(animation_graph, overcharged_jitter_animation))
					{
						overlay_animation_apply_continuous_scaled(
							overcharged_jitter_animation,
							first_person_weapon->overcharged_jitter_animation.frame_index,
							weapon->weapon.overcharged+0.5f,
							first_person_weapon->node_orientations);
					}
				}

				overlay_animation_index= VALID_INDEX(
					_first_person_weapon_animation_overlays,
					first_person_weapon_animations->animations.count) ?
					animation_graph_animation_index_get(
						&first_person_weapon_animations->animations)
							[_first_person_weapon_animation_overlays].animation_index :
					(short)NONE;
				if (overlay_animation_index!=NONE)
				{
					struct animation *overlay_animation= TAG_BLOCK_GET_ELEMENT(
						&animation_graph->animations,
						overlay_animation_index,
						struct animation);

					/* port: and one of the graph's nodes */
					if (overlay_animation->frame_count>=NUMBER_OF_FIRST_PERSON_WEAPON_OVERLAY_FRAMES &&
						first_person_weapon_animation_fits(animation_graph, overlay_animation))
					{
						if (first_person_weapon->position.i>0.0f)
						{
							overlay_animation_apply_scaled(
								overlay_animation,
								0,
								first_person_weapon->position.i,
								first_person_weapon->node_orientations);
						}
						else if (first_person_weapon->position.i<0.0f)
						{
							overlay_animation_apply_scaled(
								overlay_animation,
								1,
								-first_person_weapon->position.i,
								first_person_weapon->node_orientations);
						}

						if (first_person_weapon->position.j>0.0f)
						{
							overlay_animation_apply_scaled(
								overlay_animation,
								3,
								first_person_weapon->position.j,
								first_person_weapon->node_orientations);
						}
						else if (first_person_weapon->position.j<0.0f)
						{
							overlay_animation_apply_scaled(
								overlay_animation,
								2,
								-first_person_weapon->position.j,
								first_person_weapon->node_orientations);
						}

						HALO2(if (__extension__ ({ boolean h2_fp_turning_overlays(void const *); /* port: a graph with pitch_and_turn has its turning there, not in its overlays (h2_dual_fp.c) */ h2_fp_turning_overlays(first_person_weapon_animations); })))
						{
							if (first_person_weapon->turning.i>0.0f)
							{
								overlay_animation_apply_scaled(
									overlay_animation,
									4,
									first_person_weapon->turning.i,
									first_person_weapon->node_orientations);
							}
							else if (first_person_weapon->turning.i<0.0f)
							{
								overlay_animation_apply_scaled(
									overlay_animation,
									5,
									-first_person_weapon->turning.i,
									first_person_weapon->node_orientations);
							}

							if (first_person_weapon->turning.j>0.0f)
							{
								overlay_animation_apply_scaled(
									overlay_animation,
									7,
									first_person_weapon->turning.j,
									first_person_weapon->node_orientations);
							}
							else if (first_person_weapon->turning.j<0.0f)
							{
								overlay_animation_apply_scaled(
									overlay_animation,
									6,
									-first_person_weapon->turning.j,
									first_person_weapon->node_orientations);
							}
						}

						if (first_person_weapon->firing_push_back>0.0f)
						{
							overlay_animation_apply_scaled(
								overlay_animation,
								8,
								first_person_weapon->firing_push_back,
								first_person_weapon->node_orientations);
						}
					}
				}
				HALO2({ void h2_fp_sway(short, struct animation_graph *, void const *, short, real_vector2d const *, real_vector2d const *, real_orientation *); /* port: Halo 2's pitch_and_turn (h2_dual_fp.c) */ h2_fp_sway(local_player_index, animation_graph, first_person_weapon_animations, first_person_weapon->moving_animation.index != NONE ? first_person_weapon->moving_animation.frame_index : NONE, &first_person_weapon->position, &first_person_weapon->turning, first_person_weapon->node_orientations); })
				if (first_person_weapon->interpolation_frame_count>0
#ifdef HALO_GAME_BROWSER
					/* (port: the unseen fists' punch starts out of sight, not
					from the pistol's pose) */
					&& !fists
#endif
					)
				{
					interpolate_node_orientations(
						(short)animation_graph->nodes.count,
						first_person_weapon->original_node_orientations,
						first_person_weapon->node_orientations,
						first_person_weapon->interpolation_frame_index,
						first_person_weapon->interpolation_frame_count);
				}
			}
		}

		animation_graph_node_matrices_from_orientations(
			HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index),
			first_person_weapon->node_matrices,
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
			/* port: the pose between the last two ticks, node by node
			(render_interpolation.c); no more nodes than the weapon's
			orientations hold (a map's count) */
			render_interpolation_first_person_pose(
				local_player_index,
				first_person_weapon->node_orientations,
				(short)MIN(animation_graph->nodes.count, MAXIMUM_NODES_PER_ANIMATION),
				FP_WEAPON_INDEX,
				HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, FP_UNIT_INDEX), weapon_definition->weapon.interface_definition.first_person_animations.index)),
#else
			first_person_weapon->node_orientations,
#endif
			&render.camera.position,
			&render.camera.forward,
			&render.camera.up); HALO2_HOOK_FP_OFFSET(weapon_definition, first_person_weapon->node_matrices, animation_graph->nodes.count);
#ifdef HALO_GAME_BROWSER
		/* (port: the unseen fists' arms dropping out of sight after the
		swing) */
		if (fists && fists_drop>0.0f)
		{
			short node_index;

			for (node_index= 0; node_index<MIN(animation_graph->nodes.count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
			{
				point_from_line3d(&first_person_weapon->node_matrices[node_index].position, &render.camera.up,
					-fists_drop, &first_person_weapon->node_matrices[node_index].position);
			}
		}
#endif
#ifndef HALO_XBOX_CONSOLE
		/* port: on an OpenSauce map, the player's weapon position, as
		OpenSauce's weapon view had it; drawn only (opensauce_additive.c) */
		opensauce_additive_first_person_offset(
			first_person_weapon->node_matrices,
			(short)MIN(animation_graph->nodes.count, MAXIMUM_NODES_PER_ANIMATION),
			&render.camera);
#endif
	}

	return;
}

static void first_person_weapon_message(
	short local_player_index,
	short message_type)
{
	if (local_player_index!=NONE)
	{
		struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);
		short state= NONE;

		switch (message_type)
		{
			case _first_person_weapon_message_drop:
				first_person_weapon_forget_weapon(local_player_index);
				break;

			case _first_person_weapon_message_ready:
				first_person_weapon_switch_weapons(local_player_index);
				break;

			case _first_person_weapon_message_primary_fire:
				first_person_weapon->firing_push_back_velocity+=
					FIRST_PERSON_WEAPON_FIRING_PUSH_BACK_VELOCITY;
				break;

			case _first_person_weapon_message_reload_while_empty:
			case _first_person_weapon_message_reload_while_full:
				HALO2(if (!first_person_weapon_view_only(local_player_index)) /* port: the Theater's view changes no unit (first_person_weapon_view_update) */) player_control_unzoom(first_person_weapon->unit_index);
				break;
		}

		if (first_person_weapon->weapon_index!=NONE)
		{
			struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);

			if (weapon->definition_index!=NONE)
			{
				struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

				switch (weapon_definition->weapon.weapon_type)
				{
					case _weapon_type_shotgun:
						if (message_type==_first_person_weapon_message_reload_while_empty ||
							message_type==_first_person_weapon_message_reload_while_full)
						{
							struct weapon_magazine_definition *magazine_definition= TAG_BLOCK_GET_ELEMENT(
								&weapon_definition->weapon.magazines,
								0,
								struct weapon_magazine_definition);
							short rounds_loaded= weapon->weapon.magazines[0].rounds_loaded;
							short rounds_total= weapon->weapon.magazines[0].rounds_total;

							if (first_person_weapon->state==_first_person_weapon_state_shotgun_enter_reload ||
								first_person_weapon->state==_first_person_weapon_state_overheated_exit ||
								first_person_weapon->state==_first_person_weapon_state_shotgun_exit_reload_empty ||
								first_person_weapon->state==_first_person_weapon_state_shotgun_exit_reload_full ||
								first_person_weapon->state==_first_person_weapon_state_reload_while_empty ||
								first_person_weapon->state==_first_person_weapon_state_reload_while_full ||
								weapon->weapon.magazines[0].state)
							{
								if (MIN(magazine_definition->rounds_loaded_maximum-rounds_loaded, rounds_total)==1)
								{
									first_person_weapon->shotgun_reload_type= _shotgun_reload_type_last_round;
								}
								else
								{
									first_person_weapon->shotgun_reload_type= NONE;
								}
							}
							else
							{
								short shells_to_reload= (short)MIN(
									magazine_definition->rounds_loaded_maximum-rounds_loaded,
									rounds_total);

								first_person_weapon->shotgun_shells_to_reload= shells_to_reload;
								first_person_weapon->shotgun_empty= rounds_loaded==0;
								first_person_weapon->shotgun_reload_type= (shells_to_reload!=1) ?
									_shotgun_reload_type_first_round :
									_shotgun_reload_type_first_and_last_round;
							}

							switch (first_person_weapon->shotgun_reload_type)
							{
								case _shotgun_reload_type_first_round:
								case _shotgun_reload_type_first_and_last_round:
									state= _first_person_weapon_state_shotgun_enter_reload;
									break;

								case NONE:
									state= _first_person_weapon_state_reload_while_empty;
									break;
							}
						}
						break;
				}
			}
		}

		if (state==NONE)
		{
			state= (short)first_person_weapon_state_from_weapon_message(message_type);
		}
#ifdef HALO_GAME_BROWSER
		/* (port: a melee-only Bomb game's unseen fists go straight to rest:
		none of the pistol's draw or holster, game_engine_bomb.c) */
		if ((state==_first_person_weapon_state_ready || state==_first_person_weapon_state_put_away) &&
			first_person_weapon->weapon_index!=NONE &&
			game_engine_bomb_hides_weapon(weapon_get(first_person_weapon->weapon_index)->definition_index))
		{
			state= _first_person_weapon_state_idle;
		}
#endif
		if (state!=NONE)
		{
			first_person_weapon_set_state(local_player_index, state, TRUE);
		}
		switch (message_type)
		{
			case _first_person_weapon_message_ready:
				first_person_weapon->interpolation_frame_count= 0;
				break;
		}
	}

	return;
}

static void first_person_weapon_switch_weapons(
	short local_player_index)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);
	boolean visible= first_person_weapon->visible;

	first_person_weapon->weapon_index= NONE;
	if (visible)
	{
		first_person_weapon_set_visibility(local_player_index, FALSE);
	}

	if (first_person_weapon->unit_index!=NONE)
	{
		struct unit_datum *unit= unit_get(first_person_weapon->unit_index);
		long weapon_index= unit_inventory_get_weapon(
			first_person_weapon->unit_index,
			unit->unit.current_weapon_index);

		if (weapon_index!=NONE)
		{
			struct weapon_datum *weapon= weapon_get(weapon_index);
			struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

			if (HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_model.index)!=NONE &&
				HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index)!=NONE)
			{
				struct animation_graph *animation_graph= animation_graph_definition_get(
					HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index));

				if (animation_graph->first_person_weapon_animations.count)
				{
					struct animation_graph_first_person_weapon_animations *first_person_weapon_animations=
						TAG_BLOCK_GET_ELEMENT(
							&animation_graph->first_person_weapon_animations,
							HALO2_ELSE((__extension__ ({ short h2_dual_fp_set(long, long); /* port: a dual wielder's weapons play their graph's dual wielded set (h2_dual_fp.c) */ h2_dual_fp_set(first_person_weapon->unit_index, animation_graph->first_person_weapon_animations.count); })), (0)),
							struct animation_graph_first_person_weapon_animations);

					if (first_person_weapon_animations)
					{
						struct game_globals_first_person_interface *first_person_interface;

						first_person_weapon->overlay_animation_index= NONE;
						if (VALID_INDEX(
							_first_person_weapon_animation_overlays,
							first_person_weapon_animations->animations.count))
						{
							short overlay_animation_index= animation_graph_animation_index_get(
								&first_person_weapon_animations->animations)
									[_first_person_weapon_animation_overlays].animation_index;

							if (overlay_animation_index!=NONE &&
								TAG_BLOCK_GET_ELEMENT(
									&animation_graph->animations,
									overlay_animation_index,
									struct animation)->frame_count>=
										NUMBER_OF_FIRST_PERSON_WEAPON_OVERLAY_FRAMES)
							{
								first_person_weapon->overlay_animation_index= overlay_animation_index;
							}
						}

						first_person_interface= TAG_BLOCK_GET_ELEMENT(
							&scenario_get_game_globals()->first_person_interface,
							0,
							struct game_globals_first_person_interface);
						if (HALO2_FP_OWN_ARMS_SKIP(weapon_definition, first_person_weapon) first_person_interface->hands.index!=NONE)
						{
							first_person_weapon->hands_node_remapping_table_valid=
								model_build_remapping_table_for_animation_graph(
									first_person_interface->hands.index,
									HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index),
									first_person_weapon->hands_node_remapping_table);
						}
						first_person_weapon->weapon_node_remapping_table_valid=
							model_build_remapping_table_for_animation_graph(
								HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_model.index),
								HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index),
								first_person_weapon->weapon_node_remapping_table);

						if (first_person_weapon->weapon_node_remapping_table_valid &&
							first_person_weapon->hands_node_remapping_table_valid HALO2_FP_OWN_ARMS(weapon_definition, first_person_weapon))
						{
							first_person_weapon->weapon_index= weapon_index;
							first_person_weapon->state= NONE;
							first_person_weapon->state_animation.index= NONE;
							first_person_weapon->moving_animation.index= NONE;
							first_person_weapon->overcharged_jitter_animation.index= NONE;
							first_person_weapon->firing_push_back= 0.0f;
							first_person_weapon->firing_push_back_velocity= 0.0f;
							first_person_weapon->ticks_idle= 0;
							first_person_weapon->current_sound_index= NONE;
							first_person_weapon->current_sound_state= NONE;
							first_person_weapon_set_state(
								local_player_index,
								_first_person_weapon_state_idle,
								TRUE);
							first_person_weapon->interpolation_frame_count= 0;
							if (visible)
							{
								first_person_weapon_set_visibility(local_player_index, TRUE);
							}
						}
					}
				}
			}
		}
	}
	first_person_weapon_predict(local_player_index);

	return;
}

static void first_person_weapon_new_unit(
	short local_player_index,
	long unit_index)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);

	first_person_weapon->rendered= FALSE;
	first_person_weapon->unit_index= unit_index;
	first_person_weapon_switch_weapons(local_player_index);

	return;
}

static void first_person_weapon_next_state(
	short local_player_index)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);
	short new_state= NONE;

	switch (first_person_weapon->state)
	{
		case _first_person_weapon_state_idle:
		case _first_person_weapon_state_posing:
		case _first_person_weapon_state_primary_fire:
		case _first_person_weapon_state_secondary_fire:
		case _first_person_weapon_state_primary_misfire:
		case _first_person_weapon_state_secondary_misfire:
		case _first_person_weapon_state_melee:
		case _first_person_weapon_state_light_off:
		case _first_person_weapon_state_light_on:
		case _first_person_weapon_state_shotgun_exit_reload_empty:
		case _first_person_weapon_state_shotgun_exit_reload_full:
		case _first_person_weapon_state_ready:
		case _first_person_weapon_state_throw_grenade:
		case _first_person_weapon_state_overheated_exit:
			new_state= _first_person_weapon_state_idle;
			break;

		case _first_person_weapon_state_overheating:
		case _first_person_weapon_state_overheating_again:
		case _first_person_weapon_state_throw_grenade_overheated:
		case _first_person_weapon_state_overheating_super_recoil:
			new_state= _first_person_weapon_state_overheated;
			break;

		case _first_person_weapon_state_put_away:
			HALO2(if (!HALO2_SCRIPTS_LEVEL()) /* port: Halo 2 holds the last frame, the weapon at its lowest (first_person_weapon_update) */)
			first_person_weapon->state_animation.frame_index--;
			HALO2(if (__extension__ ({ boolean h2_spec_lowering_dropped(long); /* port: a Halo 2 weapon switch that was not made: the weapon is drawn again (h2_spec_play.c) */ h2_spec_lowering_dropped(first_person_weapon->weapon_index); })) new_state= _first_person_weapon_state_ready;)
			break;

		case _first_person_weapon_state_shotgun_enter_reload:
		{
			struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);
			struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

			if (weapon_definition->weapon.weapon_type==_weapon_type_shotgun &&
				first_person_weapon->shotgun_reload_type==_shotgun_reload_type_first_and_last_round)
			{
				new_state= first_person_weapon->shotgun_empty ?
					_first_person_weapon_state_shotgun_exit_reload_empty :
					_first_person_weapon_state_shotgun_exit_reload_full;
			}
			else
			{
				new_state= _first_person_weapon_state_idle;
			}
			break;
		}

		case _first_person_weapon_state_reload_while_empty:
		case _first_person_weapon_state_reload_while_full:
		{
			struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);
			struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

			if (weapon_definition->weapon.weapon_type!=_weapon_type_shotgun ||
				!first_person_weapon->shotgun_reload_type ||
				first_person_weapon->shotgun_reload_type==NONE)
			{
				new_state= _first_person_weapon_state_idle;
			}
			else
			{
				match_assert(
					"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
					799,
					first_person_weapon->shotgun_reload_type == _shotgun_reload_type_first_and_last_round ||
						first_person_weapon->shotgun_reload_type == _shotgun_reload_type_last_round);
				new_state= first_person_weapon->shotgun_empty ?
					_first_person_weapon_state_shotgun_exit_reload_empty :
					_first_person_weapon_state_shotgun_exit_reload_full;
			}
			break;
		}
	}

	if (new_state!=NONE)
	{
		first_person_weapon_set_state(local_player_index, new_state, FALSE);
	}

	return;
}

static void first_person_weapon_update(
	short local_player_index)
{
	struct first_person_weapon *first_person_weapon= first_person_weapon_get(local_player_index);

	if (first_person_weapon->weapon_index!=NONE &&
		!weapon_try_and_get(first_person_weapon->weapon_index))
	{
		error(
			_error_log,
			"local player %d, weapon (0x%x), deleted unexpectedly",
			local_player_index,
			first_person_weapon->weapon_index);
		first_person_weapon_forget_weapon(local_player_index);
	}

	if (first_person_weapon->unit_index!=NONE && first_person_weapon->weapon_index!=NONE)
	{
		struct unit_datum *unit= unit_get(first_person_weapon->unit_index);
		struct weapon_datum *weapon= weapon_get(first_person_weapon->weapon_index);
		struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));
		struct animation_graph *animation_graph;
		long sound_definition_index;
		short animation_update_result;
		boolean moving;

		model_definition_get(HALO2_ELSE(HALO2_FP_MODEL(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_model.index));
		animation_graph= animation_graph_definition_get(
			HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index)); HALO2({ boolean h2_fp_set_changed(short, long, long, long); /* port: a second weapon taken or dropped: the other set's poses at once (h2_dual_fp.c) */ if (h2_fp_set_changed(local_player_index, first_person_weapon->unit_index, first_person_weapon->weapon_index, animation_graph->first_person_weapon_animations.count)) { first_person_weapon->moving_animation.index= NONE; if (first_person_weapon->state==_first_person_weapon_state_idle || first_person_weapon->state==_first_person_weapon_state_posing) first_person_weapon_set_state(local_player_index, _first_person_weapon_state_idle, FALSE); } })

		if (first_person_weapon->state==_first_person_weapon_state_overheated ||
			first_person_weapon->state==_first_person_weapon_state_overheating)
		{
			if (TEST_FLAG(weapon->weapon.flags, _weapon_overheated_exit_bit))
			{
				first_person_weapon_set_state(
					local_player_index,
					_first_person_weapon_state_overheated_exit,
					TRUE);
			}
			if (!TEST_FLAG(weapon->weapon.flags, _weapon_overheated_bit))
			{
				first_person_weapon_set_state(
					local_player_index,
					_first_person_weapon_state_idle,
					TRUE);
			}
		}

		HALO2(if (HALO2_SCRIPTS_LEVEL() && first_person_weapon->state==_first_person_weapon_state_put_away && first_person_weapon->state_animation.index!=NONE && first_person_weapon->state_animation.frame_index>0 && first_person_weapon->state_animation.frame_index+1>=TAG_BLOCK_GET_ELEMENT(&animation_graph_definition_get(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index))->animations, first_person_weapon->state_animation.index, struct animation)->frame_count) first_person_weapon->state_animation.frame_index--; /* port: a Halo 2 weapon put away holds its last frame: the update below plays it again */)

#ifndef HALO_XBOX_CONSOLE
		/* port: a PAL map's first-person animation at the NTSC maps' pace,
		which the weapon's timing keeps (port/common/content/game/pal_tags.c) */
		if (!pal_tags_first_person_advance(local_player_index,
			HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index),
			first_person_weapon->state_animation.index, first_person_weapon->state_animation.frame_index))
		{
			animation_update_result= _animation_no_key_frame;
			sound_definition_index= NONE;
		}
		else
#endif
		animation_update_result= animation_update_render_only(
			HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index),
			&first_person_weapon->state_animation,
			&sound_definition_index);
		if (animation_update_result==_animation_key_frame)
		{
			/* a key frame does not advance the first-person weapon state */
		}
		else if (animation_update_result==_animation_will_restart_on_next_frame)
		{
			first_person_weapon_next_state(local_player_index);
		}

		if (sound_definition_index!=NONE &&
			director_get_perspective(local_player_index)==_director_perspective_first_person HALO2(&& !first_person_weapon_view_only(local_player_index) /* port: no sounds from the Theater's view (first_person_weapon_view_update) */))
		{
			/* port: the sound manager's index beside the game state, the
			sound's definition in it (above) */
			first_person_weapon_sound_indices[first_person_weapon-first_person_weapons]= object_impulse_sound_new(
				first_person_weapon->weapon_index,
				sound_definition_index,
				NONE,
				global_origin3d,
				global_forward3d,
				1.0f);
			first_person_weapon->current_sound_index= sound_definition_index;
			first_person_weapon->current_sound_state= first_person_weapon->state;
		}

		moving= magnitude3d(&unit->unit.throttle)>0.1f;
		if (unit_flying_through_air(first_person_weapon->unit_index))
		{
			moving= FALSE;
		}

		if (first_person_weapon->moving_animation.index!=NONE)
		{
			animation_update_render_only(
				HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, first_person_weapon->unit_index), weapon_definition->weapon.interface_definition.first_person_animations.index),
				&first_person_weapon->moving_animation,
				NULL);
			if (!moving)
			{
				if (first_person_weapon->state==_first_person_weapon_state_idle)
				{
					first_person_weapon_start_interpolation(local_player_index, HALO2_ELSE(HALO2_FP_MOVING_BLEND(FALSE, 6), 6));
				}
				first_person_weapon->moving_animation.index= NONE;
			}
		}
		else if (moving)
		{
			struct animation_graph_first_person_weapon_animations *first_person_weapon_animations=
				!animation_graph->first_person_weapon_animations.count ?
					NULL :
					TAG_BLOCK_GET_ELEMENT(
						&animation_graph->first_person_weapon_animations,
						HALO2_ELSE((__extension__ ({ short h2_dual_fp_set(long, long); /* port: a dual wielder's weapons play their graph's dual wielded set (h2_dual_fp.c) */ h2_dual_fp_set(first_person_weapon->unit_index, animation_graph->first_person_weapon_animations.count); })), (0)),
						struct animation_graph_first_person_weapon_animations);

			first_person_weapon->moving_animation.frame_index= 0;
			HALO2({ short frames= HALO2_FP_MOVING_BLEND(TRUE, 0); /* port: a Halo 2 level's walk blended in (h2_dual_fp.c) */ if (frames>0 && (first_person_weapon->interpolation_frame_count==0 || first_person_weapon->interpolation_frame_count-first_person_weapon->interpolation_frame_index<frames)) first_person_weapon_start_interpolation(local_player_index, frames); })
			/* no NULL test: a non-NONE
			 * weapon_index is only committed by first_person_weapon_switch_weapons inside
			 * `if (animation_graph->first_person_weapon_animations.count)` for this same graph. The
			 * new-map reset leaves weapon_index 0 but unit_index NONE, and first_person_weapon_new_unit
			 * runs switch_weapons (which stores NONE first) as soon as it sets unit_index, so the NULL
			 * arm above cannot reach this read. */
			first_person_weapon->moving_animation.index=
				VALID_INDEX(
					_first_person_weapon_animation_moving,
					first_person_weapon_animations->animations.count) ?
					animation_graph_animation_index_get(
						&first_person_weapon_animations->animations)
							[_first_person_weapon_animation_moving].animation_index :
					(short)NONE;
		}

		if (first_person_weapon->overcharged_jitter_animation.index==NONE)
		{
			if (first_person_weapon->state==_first_person_weapon_state_charged)
			{
				struct animation_graph_first_person_weapon_animations *first_person_weapon_animations=
					!animation_graph->first_person_weapon_animations.count ?
						NULL :
						TAG_BLOCK_GET_ELEMENT(
							&animation_graph->first_person_weapon_animations,
							HALO2_ELSE((__extension__ ({ short h2_dual_fp_set(long, long); /* port: a dual wielder's weapons play their graph's dual wielded set (h2_dual_fp.c) */ h2_dual_fp_set(first_person_weapon->unit_index, animation_graph->first_person_weapon_animations.count); })), (0)),
							struct animation_graph_first_person_weapon_animations);

				first_person_weapon->overcharged_jitter_animation.frame_index= 0.0f;
				/* no NULL test: the same switch_weapons invariant as the moving animation
				 * above. */
				first_person_weapon->overcharged_jitter_animation.index=
					VALID_INDEX(
						_first_person_weapon_animation_overcharged_jitter,
						first_person_weapon_animations->animations.count) ?
						animation_graph_animation_index_get(
							&first_person_weapon_animations->animations)
								[_first_person_weapon_animation_overcharged_jitter].animation_index :
						(short)NONE;
			}
		}
		else if (first_person_weapon->state==_first_person_weapon_state_charged)
		{
			struct animation *animation= TAG_BLOCK_GET_ELEMENT(
				&animation_graph->animations,
				first_person_weapon->overcharged_jitter_animation.index,
				struct animation);

			first_person_weapon->overcharged_jitter_animation.frame_index= (real)fmod(
				(weapon->weapon.overcharged+1.0f)*2.0f+
					first_person_weapon->overcharged_jitter_animation.frame_index,
				(real)animation->frame_count);
		}
		else
		{
			first_person_weapon->overcharged_jitter_animation.index= NONE;
		}

		if (first_person_weapon->rendered)
		{
			real_vector2d turning;

			accelerate_to_position(
				&first_person_weapon->position.i,
				&first_person_weapon->position_velocity.i,
				unit->unit.throttle.i,
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 0, 0.08f), 0.08f),
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 1, 0.5f), 0.5f),
				-1.0f,
				1.0f,
				FALSE);
			accelerate_to_position(
				&first_person_weapon->position.j,
				&first_person_weapon->position_velocity.j,
				unit->unit.throttle.j,
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 0, 0.08f), 0.08f),
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 1, 0.5f), 0.5f),
				-1.0f,
				1.0f,
				FALSE);

			turning.i= signed_angular_difference(
				first_person_weapon->last_render_facing.yaw,
				first_person_weapon->render_facing.yaw)*30.0f;
			turning.j= signed_angular_difference(
				first_person_weapon->last_render_facing.pitch,
				first_person_weapon->render_facing.pitch)*-30.0f;

			turning.i= PIN(turning.i, -1.0f, 1.0f);
			turning.j= PIN(turning.j, -1.0f, 1.0f);

			accelerate_to_position(
				&first_person_weapon->turning.i,
				&first_person_weapon->turning_velocity.i,
				turning.i,
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 2, 0.03f), 0.03f),
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 3, 0.2f), 0.2f),
				-1.0f,
				1.0f,
				FALSE);
			accelerate_to_position(
				&first_person_weapon->turning.j,
				&first_person_weapon->turning_velocity.j,
				turning.j,
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 2, 0.03f), 0.03f),
				HALO2_ELSE(HALO2_FP_SWAY(weapon_definition, 3, 0.2f), 0.2f),
				-1.0f,
				1.0f,
				FALSE);
		}

		accelerate_to_position(
			&first_person_weapon->firing_push_back,
			&first_person_weapon->firing_push_back_velocity,
			0.0f,
			0.01f,
			0.2f,
			0.0f,
			1.0f,
			FALSE);
		if (first_person_weapon->firing_push_back==1.0f)
		{
			first_person_weapon->firing_push_back_velocity= 0.0f;
		}

		if (first_person_weapon->interpolation_frame_count>0)
		{
			first_person_weapon->interpolation_frame_index++;
			if (first_person_weapon->interpolation_frame_index>=
				first_person_weapon->interpolation_frame_count)
			{
				first_person_weapon->interpolation_frame_count= 0;
			}
		}

		if (HALO2_ELSE(first_person_weapon_view_only(local_player_index) ? unit_get_zoom_level(first_person_weapon->unit_index)!=NONE : /* port: the Theater's view, its unit's zoom (first_person_weapon_view_update) */ (player_control_get_autoaim_level(local_player_index)!=0.0f || player_control_get_zoom_level(local_player_index)!=NONE), player_control_get_autoaim_level(local_player_index)!=0.0f ||
			player_control_get_zoom_level(local_player_index)!=NONE) ||
			first_person_weapon->firing_push_back!=0.0f ||
			first_person_weapon->position.i!=0.0f ||
			first_person_weapon->position.j!=0.0f ||
			first_person_weapon->turning.i!=0.0f ||
			first_person_weapon->turning.j!=0.0f)
		{
			first_person_weapon->ticks_idle= 0;
			if (first_person_weapon->state==_first_person_weapon_state_posing)
			{
				first_person_weapon_set_state(
					local_player_index,
					_first_person_weapon_state_idle,
					TRUE);
			}
		}
		else if (first_person_weapon->state==_first_person_weapon_state_idle)
		{
			struct game_globals_player_information *player_information= TAG_BLOCK_GET_ELEMENT(
				&scenario_get_game_globals()->player_information,
				0,
				struct game_globals_player_information);

			if (!first_person_weapon->ticks_until_pose)
			{
				first_person_weapon->ticks_until_pose= (short)(real_local_random_range(
					player_information->first_person_idle_time_lower_bound,
					player_information->first_person_idle_time_upper_bound)*TICKS_PER_SECOND);
			}
			first_person_weapon->ticks_idle++;
			if (first_person_weapon->ticks_idle>first_person_weapon->ticks_until_pose)
			{
				first_person_weapon->ticks_until_pose= 0;
				if (real_local_random()>=player_information->first_person_idle_skip_fraction)
				{
					first_person_weapon_set_state(
						local_player_index,
						_first_person_weapon_state_posing,
						TRUE);
				}
			}
		}
		else
		{
			first_person_weapon->ticks_idle= 0;
		}
	}

	first_person_weapon->ticks_until_predict--;
	if (first_person_weapon->ticks_until_predict<=0)
	{
		first_person_weapon_predict(local_player_index);
	}

	return;
}

static boolean model_build_remapping_table_for_animation_graph(
	long model_index,
	long animation_graph_index,
	short *node_remapping_table)
{
	struct model *model= model_definition_get(model_index);
	struct animation_graph *animation_graph= animation_graph_definition_get(animation_graph_index);
	boolean valid= TRUE;
	short model_node_index;

	/* port: no more model nodes than the table holds, and only graph nodes
	the weapon's matrices hold (a map's counts) */
	for (model_node_index=0; model_node_index<MIN(model->nodes.count, MAXIMUM_NODES_PER_ANIMATION); model_node_index++)
	{
		struct model_node *model_node= TAG_BLOCK_GET_ELEMENT(
			&model->nodes,
			model_node_index,
			struct model_node);
		short animation_graph_node_index= NONE;
		short node_index;

		for (node_index=0; node_index<MIN(animation_graph->nodes.count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
		{
			struct animation_graph_node *animation_graph_node= TAG_BLOCK_GET_ELEMENT(
				&animation_graph->nodes,
				node_index,
				struct animation_graph_node);

			if (!csstrcmp(model_node->name, animation_graph_node->name))
			{
				animation_graph_node_index= node_index;
				break;
			}
		}

		if (animation_graph_node_index!=NONE)
		{
			node_remapping_table[model_node_index]= animation_graph_node_index;
		}
		else
		{
			valid= FALSE;
		}
	}

	return valid;
}

static void weapon_play_first_person_weapon_sound(
	long weapon_index,
	short message_type)
{
	if (weapon_index!=NONE && message_type!=NONE && weapon_try_and_get(weapon_index))
	{
		struct weapon_datum *weapon= weapon_get(weapon_index);
		struct weapon_definition *weapon_definition= HALO2_ELSE(HALO2_FIRST_PERSON_DEFINITION(weapon), weapon_definition_get((weapon)->definition_index));

		if (HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, weapon->object.parent_object_index), weapon_definition->weapon.interface_definition.first_person_animations.index)!=NONE)
		{
			short state= (short)first_person_weapon_state_from_weapon_message(message_type);

			if (state!=NONE)
			{
				short animation_type= (short)first_person_animation_type_from_weapon_state(state);

				if (animation_type!=NONE)
				{
					struct animation_graph *animation_graph= animation_graph_definition_get(
						HALO2_ELSE(HALO2_FP_ANIMATIONS(weapon_definition, weapon->object.parent_object_index), weapon_definition->weapon.interface_definition.first_person_animations.index));
					struct animation_graph_first_person_weapon_animations *first_person_weapon_animations=
						!animation_graph->first_person_weapon_animations.count ?
							NULL :
							TAG_BLOCK_GET_ELEMENT(
								&animation_graph->first_person_weapon_animations,
								HALO2_ELSE((__extension__ ({ short h2_dual_fp_set(long, long); /* port: a dual wielder's weapons play their graph's dual wielded set (h2_dual_fp.c) */ h2_dual_fp_set(weapon->object.parent_object_index, animation_graph->first_person_weapon_animations.count); })), (0)),
								struct animation_graph_first_person_weapon_animations);
					/* port: and the graph has first-person animations (a map's
					graph without them was a NULL read) */
					short animation_index= (first_person_weapon_animations &&
						animation_type>=0 &&
						animation_type<first_person_weapon_animations->animations.count) ?
							animation_graph_animation_index_get(
								&first_person_weapon_animations->animations)
									[animation_type].animation_index :
							(short)NONE;

					if (animation_index!=NONE)
					{
						short sound_index= TAG_BLOCK_GET_ELEMENT(
							&animation_graph->animations,
							animation_index,
							struct animation)->sound_index;

						/* port: a sound the graph has (a map's index) */
						if (VALID_INDEX(sound_index, animation_graph->sound_references.count))
						{
							long definition_index= TAG_BLOCK_GET_ELEMENT(
								&animation_graph->sound_references,
								sound_index,
								struct animation_graph_sound_reference)->sound.index;

							if (definition_index!=NONE)
							{
								object_impulse_sound_new(
									weapon_index,
									definition_index,
									NONE,
									global_origin3d,
									global_forward3d,
									1.0f);
							}
						}
					}
				}
			}
		}
	}

	return;
}

static long first_person_weapon_state_from_weapon_message(
	short message_type)
{
	switch (message_type)
	{
		case _first_person_weapon_message_primary_fire:
			return _first_person_weapon_state_primary_fire;
		case _first_person_weapon_message_secondary_fire:
			return _first_person_weapon_state_secondary_fire;
		case _first_person_weapon_message_primary_misfire:
			return _first_person_weapon_state_primary_misfire;
		case _first_person_weapon_message_secondary_misfire:
			return _first_person_weapon_state_secondary_misfire;
		case _first_person_weapon_message_melee:
			return _first_person_weapon_state_melee;
		case _first_person_weapon_message_light_on:
			return _first_person_weapon_state_light_on;
		case _first_person_weapon_message_light_off:
			return _first_person_weapon_state_light_off;
		case _first_person_weapon_message_reload_while_empty:
			return _first_person_weapon_state_reload_while_empty;
		case _first_person_weapon_message_reload_while_full:
			return _first_person_weapon_state_reload_while_full;
		case _first_person_weapon_message_put_away:
			return _first_person_weapon_state_put_away;
		case _first_person_weapon_message_ready:
			return _first_person_weapon_state_ready;
		case _first_person_weapon_message_charged:
			return _first_person_weapon_state_charged;
		case _first_person_weapon_message_overheating:
			return _first_person_weapon_state_overheating;
		case _first_person_weapon_message_throw_grenade:
			return _first_person_weapon_state_throw_grenade;
		case _first_person_weapon_message_overheating_super_recoil:
			return _first_person_weapon_state_overheating_super_recoil;
	}

	return NONE;
}

static long first_person_animation_type_from_weapon_state(
	short state)
{
	switch (state)
	{
		case _first_person_weapon_state_idle:
			return _first_person_weapon_animation_idle;
		case _first_person_weapon_state_overheated:
			return _first_person_weapon_animation_overheated;
		case _first_person_weapon_state_charged:
			return _first_person_weapon_animation_overcharged;
		case _first_person_weapon_state_posing:
			return _first_person_weapon_animation_posing;
		case _first_person_weapon_state_primary_fire:
			return _first_person_weapon_animation_primary_fire;
		case _first_person_weapon_state_secondary_fire:
			return _first_person_weapon_animation_secondary_fire;
		case _first_person_weapon_state_primary_misfire:
			return _first_person_weapon_animation_primary_misfire;
		case _first_person_weapon_state_secondary_misfire:
			return _first_person_weapon_animation_secondary_misfire;
		case _first_person_weapon_state_melee:
			return _first_person_weapon_animation_melee;
		case _first_person_weapon_state_light_on:
			return _first_person_weapon_animation_light_on;
		case _first_person_weapon_state_light_off:
			return _first_person_weapon_animation_light_off;
		case _first_person_weapon_state_reload_while_empty:
			return _first_person_weapon_animation_reload_while_empty;
		case _first_person_weapon_state_reload_while_full:
			return _first_person_weapon_animation_reload_while_full;
		case _first_person_weapon_state_put_away:
			return _first_person_weapon_animation_put_away;
		case _first_person_weapon_state_ready:
			return _first_person_weapon_animation_ready;
		case _first_person_weapon_state_throw_grenade:
			return _first_person_weapon_animation_throw_grenade;
		case _first_person_weapon_state_throw_grenade_overheated:
			return _first_person_weapon_animation_throw_grenade_overheated;
		case _first_person_weapon_state_overheating:
			return _first_person_weapon_animation_overheating;
		case _first_person_weapon_state_overheating_again:
			return _first_person_weapon_animation_overheating_again;
		case _first_person_weapon_state_shotgun_enter_reload:
			return _first_person_weapon_animation_shotgun_enter;
		case _first_person_weapon_state_shotgun_exit_reload_empty:
			return _first_person_weapon_animation_shotgun_exit_empty;
		case _first_person_weapon_state_shotgun_exit_reload_full:
			return _first_person_weapon_animation_shotgun_exit_full;
		case _first_person_weapon_state_overheated_exit:
			return _first_person_weapon_animation_overheated_exit;
		case _first_person_weapon_state_overheating_super_recoil:
			return _first_person_weapon_animation_overheated_supercharge_enter;
	}

	return NONE;
}

static void model_remap_node_matrices_to_match_animation_graph(
	long model_index,
	struct real_matrix4x3 *model_node_matrices,
	long animation_graph_index,
	struct real_matrix4x3 const *node_matrices,
	short const *node_remapping_table)
{
	struct model *model= model_definition_get(model_index);
	struct animation_graph *animation_graph= animation_graph_definition_get(animation_graph_index);
	short node_index;

	/* port: no more nodes than the table and model_node_matrices hold (a
	map's count) */
	for (node_index=0; node_index<MIN(model->nodes.count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
	{
		short animation_graph_node_index= node_remapping_table[node_index];

		match_assert(
			"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
			1587,
			animation_graph_node_index>=0 && animation_graph_node_index<animation_graph->nodes.count);
		model_node_matrices[node_index]= node_matrices[animation_graph_node_index];
	}

	return;
}

static struct first_person_weapon *first_person_weapon_get(
	short local_player_index)
{
	match_assert(
		"c:\\halo\\SOURCE\\interface\\first_person_weapons.c",
		1433,
		local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);

	return &first_person_weapons[local_player_index];
}

static short first_person_weapon_index_from_weapon_index(
	long weapon_index)
{
	short local_player_index;

	for (local_player_index=0; local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		long player_index= local_player_get_player_index(local_player_index);

		if (player_index!=NONE)
		{
			long unit_index= player_get(player_index)->unit_index;

			if (unit_index!=NONE)
			{
				struct unit_datum *unit= unit_get(unit_index);

				if (unit->unit.current_weapon_index!=NONE &&
					weapon_index==unit->unit.weapon_object_indices[unit->unit.current_weapon_index])
				{
					return local_player_index;
				}
			}
		}
	}

	return NONE;
}

static short first_person_weapon_index_from_unit_index(
	long unit_index)
{
	short local_player_index;

	for (local_player_index=0; local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		long player_index= local_player_get_player_index(local_player_index);

		if (player_index!=NONE && player_get(player_index)->unit_index==unit_index)
		{
			return local_player_index;
		}
	}

	return NONE;
}

#ifdef HALO_HALO2
#include <stdlib.h>
#include <string.h>
void platform_log(char const *format, ...);
/* (port) a first-person view of a unit no local player is: a Halo 3 film's
Theater shows the watched player's own view with his weapon and arms in it,
as Halo 3 draws each view's (halo2/h3_theater.c). The local players' states
stay as the film makes them - the local player's weapon moves where his shots
start (first_person_weapon_get_marker_by_name) -, so the view has a state of
its own, in the last slot no local player has: updated each tick and sent
its unit's weapon messages as a local player's is, posed and drawn for the
view, and draw-only. Nothing of it goes back into the game: no effects or
particles moved onto it, no sounds, no unzoom, none of its markers given out
(the unit's weapon keeps its third-person ones), and the local random
numbers it draws put back. */
boolean halo3_mode_active(void);
boolean halo3odst_mode_active(void);
long h3_theater_first_person_view_unit(void);
void h2_dual_fp_pose(long unit_index);

static boolean first_person_weapon_view_only(
	short local_player_index)
{
	return local_player_index!=NONE && local_player_index==first_person_weapon_view_index;
}

/* the unit the view is of now, NONE none */
static long first_person_weapon_view_unit(
	void)
{
	return halo3_mode_active() || halo3odst_mode_active() ? h3_theater_first_person_view_unit() : NONE;
}

/* the view's slot made the unit's (NONE: none, the slot left as a new map
leaves it); ticking, a weapon looked for as each tick does for a local
player. TRUE: the slot is the unit's */
static boolean first_person_weapon_view_select(
	long unit_index,
	boolean ticking)
{
	short slot= NONE;
	struct first_person_weapon *first_person_weapon;

	if (unit_index!=NONE)
	{
		for (slot= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS-1; slot>=0 && local_player_get_player_index(slot)!=NONE; slot--)
		{
		}
		if (slot<0)
		{
			slot= NONE;
		}
	}
	if (first_person_weapon_view_index!=NONE && first_person_weapon_view_index!=slot)
	{
		first_person_weapon= first_person_weapon_get(first_person_weapon_view_index);
		csmemset(first_person_weapon, 0, sizeof(*first_person_weapon));
		first_person_weapon->unit_index= NONE;
		first_person_weapon->weapon_index= NONE;
		first_person_weapon->current_sound_index= NONE;
		first_person_weapon->current_sound_state= NONE;
		first_person_weapon_sound_indices[first_person_weapon_view_index]= NONE;
	}
	first_person_weapon_view_index= slot;
	if (slot==NONE)
	{
		return FALSE;
	}
	first_person_weapon= first_person_weapon_get(slot);
	if (first_person_weapon->unit_index!=unit_index)
	{
		first_person_weapon_new_unit(slot, unit_index);
	}
	if (ticking && first_person_weapon->weapon_index==NONE)
	{
		first_person_weapon_switch_weapons(slot);
	}
	return TRUE;
}

/* (first_person_weapons_update, each tick) */
static void first_person_weapon_view_update(
	void)
{
	unsigned long *seed= get_global_local_random_seed_address();
	unsigned long kept= *seed;

	if (first_person_weapon_view_select(first_person_weapon_view_unit(), TRUE))
	{
		first_person_weapon_update(first_person_weapon_view_index);
	}
	*seed= kept;
}

/* (first_person_weapon_message_from_unit and _from_weapon) a message for no
local player's weapon: the view's when it is its unit's (by the unit, or by
the weapon in its hand) */
static void first_person_weapon_view_message(
	long unit_index,
	long weapon_index,
	short message_type)
{
	struct first_person_weapon *first_person_weapon;
	struct unit_datum *unit;
	unsigned long *seed;
	unsigned long kept;

	if (first_person_weapon_view_index==NONE)
	{
		return;
	}
	first_person_weapon= first_person_weapon_get(first_person_weapon_view_index);
	unit= first_person_weapon->unit_index!=NONE ?
		(struct unit_datum *)object_try_and_get_and_verify_type(first_person_weapon->unit_index, _object_mask_unit) :
		NULL;
	if (!unit ||
		(unit_index!=NONE && unit_index!=first_person_weapon->unit_index) ||
		(unit_index==NONE && (unit->unit.current_weapon_index<0 ||
			unit->unit.current_weapon_index>=MAXIMUM_WEAPONS_PER_UNIT ||
			unit->unit.weapon_object_indices[unit->unit.current_weapon_index]!=weapon_index)))
	{
		return;
	}
	seed= get_global_local_random_seed_address();
	kept= *seed;
	first_person_weapon_message(first_person_weapon_view_index, message_type);
	*seed= kept;
}

/* (first_person_weapon_render_update, each view) the view's slot shown or
not by its unit's zoom, and posed by the view's camera. A unit new to it
(another player watched while the film is paused) is taken at once */
static void first_person_weapon_view_render_update(
	void)
{
	long unit_index= first_person_weapon_view_unit();
	unsigned long *seed;
	unsigned long kept;

	if (unit_index==NONE && first_person_weapon_view_index==NONE)
	{
		return;
	}
	seed= get_global_local_random_seed_address();
	kept= *seed;
	if (first_person_weapon_view_select(unit_index, FALSE))
	{
		struct first_person_weapon *first_person_weapon= first_person_weapon_get(first_person_weapon_view_index);

		if (first_person_weapon->unit_index!=NONE && first_person_weapon->weapon_index!=NONE)
		{
			first_person_weapon_set_visibility(
				first_person_weapon_view_index,
				unit_get_zoom_level(first_person_weapon->unit_index)==NONE && !mcc_skull_active(MCC_SKULL_BLIND));
			if (first_person_weapon->visible)
			{
				first_person_weapon_posing_index= first_person_weapon_view_index;
				first_person_weapon_build_node_matrices(first_person_weapon_view_index);
				h2_dual_fp_pose(first_person_weapon->unit_index);
				first_person_weapon_posing_index= NONE;
			}
		}
	}
	*seed= kept;
}

/* the slot the view draws: the view's local player's, or the Theater's view
of another unit's (NONE: that one not made yet - nothing drawn) */
static short first_person_weapon_drawn_index(
	void)
{
	long unit_index= first_person_weapon_view_unit();

	if (unit_index==NONE)
	{
		return render.local_player_index;
	}
	return first_person_weapon_view_index!=NONE &&
		first_person_weapon_get(first_person_weapon_view_index)->unit_index==unit_index ?
			first_person_weapon_view_index :
			NONE;
}

/* the unit of a slot: its local player's, or the view's */
static long first_person_weapon_slot_unit(
	short local_player_index)
{
	long player_index;

	if (local_player_index==NONE)
	{
		return NONE;
	}
	if (first_person_weapon_view_only(local_player_index))
	{
		return first_person_weapon_get(local_player_index)->unit_index;
	}
	player_index= local_player_get_player_index(local_player_index);
	return player_index!=NONE ? player_get(player_index)->unit_index : NONE;
}

static long first_person_weapon_drawn_unit(
	void)
{
	return first_person_weapon_slot_unit(first_person_weapon_drawn_index());
}

/* (h2_dual_fp.c) the slot drawn now and the slot posed now (the view's while
first_person_weapon_view_render_update poses it), and the unit posed */
short first_person_weapon_drawn_slot(
	void)
{
	return first_person_weapon_drawn_index();
}

short first_person_weapon_posed_index(
	void)
{
	return first_person_weapon_posing_index!=NONE ? first_person_weapon_posing_index : render.local_player_index;
}

long first_person_weapon_posed_unit(
	void)
{
	return first_person_weapon_slot_unit(first_person_weapon_posed_index());
}

/* (port) Halo 2 mode: a Halo 2 weapon's first-person weapon offset -
forward, left and up of the view (Halo 2's "first person weapon offset",
h2_weapons.c writes it in what were unused words; a Halo CE weapon's none) -
as Project Ark's first_person_weapons.c places it */
void halo2_first_person_offset(
	struct weapon_definition const *weapon_definition,
	struct real_matrix4x3 *node_matrices,
	long node_count)
{
	real const *o= weapon_definition->weapon.port_first_person_offset;
	real_vector3d left;
	short node_index;

	/* Halo 3: the weapon held along the aim - the camera is turned up
	over it (h3_frame.c's h3_first_person_view): the pose turned back down by
	as much about the camera */
	{
		boolean halo3_mode_active(void);
		float halo2_first_person_view_pitch(short local_player_index);   /* (Halo 2's too, h2_bugfix1.c) */
		real pitch= halo2_first_person_view_pitch(render.local_player_index);

		if (pitch!=0.0f)
		{
			real_vector3d axis;
			real c= cosine(pitch), s= sine(pitch);

			cross_product3d(&render.camera.up, &render.camera.forward, &axis);
			for (node_index= 0; node_index<MIN(node_count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
			{
				struct real_matrix4x3 *matrix= &node_matrices[node_index];
				real_vector3d *vectors[4];
				real_vector3d offset;
				short k;

				offset.i= matrix->position.x-render.camera.position.x;
				offset.j= matrix->position.y-render.camera.position.y;
				offset.k= matrix->position.z-render.camera.position.z;
				vectors[0]= &matrix->forward, vectors[1]= &matrix->left, vectors[2]= &matrix->up, vectors[3]= &offset;
				for (k= 0; k<4; k++)
				{
					/* (Rodrigues: v cos + (axis x v) sin + axis (axis . v)(1 - cos)) */
					real_vector3d *v= vectors[k], turned, across;
					real along= dot_product3d(&axis, v);

					cross_product3d(&axis, v, &across);
					turned.i= v->i*c+across.i*s+axis.i*along*(1.0f-c);
					turned.j= v->j*c+across.j*s+axis.j*along*(1.0f-c);
					turned.k= v->k*c+across.k*s+axis.k*along*(1.0f-c);
					*v= turned;
				}
				matrix->position.x= render.camera.position.x+offset.i;
				matrix->position.y= render.camera.position.y+offset.j;
				matrix->position.z= render.camera.position.z+offset.k;
			}
		}
	}

	/* a zoom out's raise: the arms and weapon brought back up from below the view over the updates after it
	comes back (hud1_zoom.c; both games) - 0.15 world units down at its start
	(inferred: the games show it raised in from below, not how far) */
	{
		boolean hud1_zoom_weapon_shown(short local_player_index, boolean *shown, real *drop);
		boolean shown;
		real drop;

		if (hud1_zoom_weapon_shown(first_person_weapon_posed_index(), &shown, &drop) && drop>0.0f)
		{
			for (node_index= 0; node_index<MIN(node_count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
			{
				node_matrices[node_index].position.x-= render.camera.up.i*0.15f*drop;
				node_matrices[node_index].position.y-= render.camera.up.j*0.15f*drop;
				node_matrices[node_index].position.z-= render.camera.up.k*0.15f*drop;
			}
		}
	}

	/* Halo 3: the view of the arms and weapon is from the graph's
	"camera control" node (h3_weapons.c keeps it, past the model's nodes):
	the pose is moved so that node lies on the camera (render.camera),
	wherever the animation holds it. Only with HALO_H3_FP_CAMERA_CONTROL=1
	(graph builder; off by default: no such node, as before);
	HALO_H3_FP_CAMERA_LOG=1 logs it */
	{
		struct animation_graph *graph= weapon_definition->weapon.interface_definition.first_person_animations.index!=NONE ?
			animation_graph_definition_get(weapon_definition->weapon.interface_definition.first_person_animations.index) : NULL;
		short camera_node= NONE;

		if (graph)
		{
			for (node_index= 0; node_index<MIN(graph->nodes.count, MIN(node_count, MAXIMUM_NODES_PER_ANIMATION)); node_index++)
			{
				struct animation_graph_node *node= TAG_BLOCK_GET_ELEMENT(&graph->nodes, node_index, struct animation_graph_node);

				if (node && !strcmp(node->name, "camera control"))
				{
					camera_node= node_index;
					break;
				}
			}
		}
		if (camera_node!=NONE)
		{
			real_matrix4x3 camera, inverse, move;

			matrix4x3_from_point_and_vectors(&camera, &render.camera.position, &render.camera.forward, &render.camera.up);
			matrix4x3_inverse(&node_matrices[camera_node], &inverse);
			matrix4x3_multiply(&camera, &inverse, &move);
			if (getenv("HALO_H3_FP_CAMERA_LOG") && atoi(getenv("HALO_H3_FP_CAMERA_LOG")))
			{
				real_matrix4x3 camera_inverse, local;

				matrix4x3_inverse(&camera, &camera_inverse);
				matrix4x3_multiply(&camera_inverse, &node_matrices[camera_node], &local);
				platform_log("h3 fp camera: node %d of %ld at %.4f %.4f %.4f (forward %.3f %.3f %.3f up %.3f %.3f %.3f scale %.3f)",
					(int)camera_node, node_count, local.position.x, local.position.y, local.position.z,
					local.forward.i, local.forward.j, local.forward.k, local.up.i, local.up.j, local.up.k, local.scale);
			}
			for (node_index= 0; node_index<MIN(node_count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
			{
				real_matrix4x3 placed;

				matrix4x3_multiply(&move, &node_matrices[node_index], &placed);
				node_matrices[node_index]= placed;
			}
		}
	}

	cross_product3d(&render.camera.up, &render.camera.forward, &left);
	for (node_index= 0; node_index<MIN(node_count, MAXIMUM_NODES_PER_ANIMATION); node_index++)
	{
		struct real_matrix4x3 *matrix= &node_matrices[node_index];

		matrix->position.x+= o[0]*render.camera.forward.i+o[1]*left.i+o[2]*render.camera.up.i;
		matrix->position.y+= o[0]*render.camera.forward.j+o[1]*left.j+o[2]*render.camera.up.j;
		matrix->position.z+= o[0]*render.camera.forward.k+o[1]*left.k+o[2]*render.camera.up.k;
	}
	{
		void h2_first_person_weapon_view(struct real_matrix4x3 *matrices, long count);   /* (h2_bugfix1.c) */

		h2_first_person_weapon_view(node_matrices, MIN(node_count, MAXIMUM_NODES_PER_ANIMATION));
	}
}
#endif
