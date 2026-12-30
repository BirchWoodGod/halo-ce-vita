/*
HUD.C

symbols in this file:
000BF660 0030:
	_code_000bf660 (0000)
000BF690 0050:
	_hud_initialize (0000)
000BF6E0 0020:
	_hud_dispose (0000)
000BF700 0080:
	_hud_initialize_for_new_map (0000)
000BF780 0020:
	_hud_dispose_from_old_map (0000)
000BF7A0 0020:
	_scripted_show_hud (0000)
000BF7C0 0020:
	_scripted_show_hud_help_text (0000)
000BF7E0 0060:
	_hud_update (0000)
000BF840 0030:
	_code_000bf840 (0000)
000BF870 06d0:
	_code_000bf870 (0000)
000BFF40 0050:
	_hud_get_item_string (0000)
000BFF90 0020:
	_hud_picked_up_grenade (0000)
000BFFB0 0030:
	_hud_picked_up_ammunition (0000)
000BFFE0 0020:
	_hud_picked_up_weapon (0000)
000C0000 0020:
	_hud_picked_up_powerup (0000)
000C0020 00d0:
	_code_000c0020 (0000)
000C00F0 0060:
	_hud_load (0000)
000C0150 00e0:
	_hud_autosave (0000)
000C0230 0160:
	_hud_draw_friendly_indicator (0000)
000C0390 00a0:
	_hud_draw_players (0000)
000C0430 0370:
	_code_000c0430 (0000)
000C07A0 0140:
	_hud_draw_screen (0000)
0026FC1C 0015:
	??_C@_0BF@NENKDAEK@hud_scripted_globals?$AA@ (0000)
0026FC34 001f:
	??_C@_0BP@ILJLOMEO@c?3?2halo?2SOURCE?2interface?2hud?4c?$AA@ (0000)
0026FC54 0015:
	??_C@_0BF@MENHAMGO@hud?5scripted?5globals?$AA@ (0000)
0026FC6C 0036:
	??_C@_0DG@OKALAJAB@interface_get_tag_index?$CI_interfa@ (0000)
0026FCA4 0013:
	??_C@_0BD@EAHBLILM@ACTIVE?9CAMOUFLAGE?5?$AA@ (0000)
0026FCB8 0016:
	??_C@_0BG@GFCGCBJE@FULL?9SPECTRUM?5VISION?5?$AA@ (0000)
0026FCD0 0005:
	??_C@_04OPODHAPJ@?$CFs?$HMn?$AA@ (0000)
0026FCD8 0037:
	??_C@_0DH@GKJDMEOF@?$CFs?$HMntotal?5?$CFd?1?$CFd?$HMnloaded?5?$CFd?1?$CFd?$HMnh@ (0000)
0026FD10 0008:
	??_C@_07IFCAFJHP@?$CFd?5?$CFs?$HMn?$AA@ (0000)
0026FD18 001a:
	??_C@_0BK@NJIPBDGF@?$CFs?5?$CIpress?5WHITE?5to?5use?$CJ?$HMn?$AA@ (0000)
002E4C34 0004:
	_default_string (0000)
00453AAC 0008:
	_hud_globals (0000)
	_hud_scripted_globals (0004)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "mcc_grenades.h"
#include "mcc_cache.h"
#include "mcc_hud_draw.h"
#include "bitmaps/bitmap_group.h"
#include "camera/director.h"
#include "cache/texture_cache.h"
#include "cutscene/cinematics.h"
#include "devices/device_controls.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#ifdef HALO_CUSTOM_EDITION
#include "interface/hud_draw.h" /* port: hud_bitmap_group_scale */
#endif
#include "interface/hud_messaging.h"
#include "interface/hud_unit.h"
#include "interface/hud_weapon.h"
#include "interface/interface.h"
#include "interface/motion_sensor.h"
#include "interface/weapon_hud_interface_definition.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "memory/data.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/collision_usage.h"
#include "physics/collisions.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_camera_projection.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "tag_files/tag_files.h"
#include "text/draw_string.h"
#include "coop_spectate.h" /* port: port/linux/game/coop_spectate.c */
#include "headhunter.h" /* port: port/linux/game/headhunter.c */
#include "follow_camera.h" /* port: port/common/ui/game/follow_camera.c */
#include "powerup_timers.h" /* port: port/common/ui/game/powerup_timers.c */
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#ifdef HALO_PORT_CHAT
#include "chat.h" /* port: port/linux/game/chat.c */
#endif
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */
#include "stubbs_functions.h" /* port: port/common/modes/stubbs/game/stubbs_functions.c */
#include "stubbs_player.h" /* port: port/common/modes/stubbs/game/stubbs_player.c */
#include "shadowrun_mode.h" /* port: port/common/modes/shadowrun/game/shadowrun_mode.c */
#include "text/font_group.h"
#include "text/text_group.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "mcc_skulls.h" /* port: MCC's skulls on MCC maps */
#include "lua_scripting.h" /* port: mods' Lua scripts (port/linux/game/lua_scripting.c) */

/* ---------- constants */

enum
{
	NUMBER_OF_TEMPORARY_HUD_RETICLE_POINTS = 16
};

enum player_respawn_failure
{
	_player_respawn_failure_none = 0,
	_player_respawn_failure_combat,
	_player_respawn_failure_enemies,
	_player_respawn_failure_moving,
	_player_respawn_failure_vehicle,
	NUMBER_OF_PLAYER_RESPAWN_FAILURES,
};

enum hud_state_message_type
{
	_hud_message_pickup = 0,
	_hud_message_swap_powerup,
	_hud_message_touch_device,
	_hud_message_custom_device,
	_hud_message_swap_weapon,
	_hud_message_remind_to_switch_weapons,
	_hud_message_enter_vehicle,
	_hud_message_exit_vehicle,
	_hud_message_flip_vehicle,
	_hud_message_respawn_failed_moving,
	_hud_message_respawn_failed_unsafe,
	_hud_message_respawn_failed_combat,
	_hud_message_respawn_failed_vehicle,
	NUMBER_OF_HUD_STATE_MESSAGE_TYPES,
};

/* ---------- macros */

#define hud_globals_definition_get(index) \
	((struct hud_globals_definition *)tag_get('hudg', (index)))
#define weapon_hud_interface_definition_get(index) \
	((struct weapon_hud_interface_definition *)tag_get('wphi', (index)))

/* ---------- structures */

struct weapon_interface_magazine_state
{
	boolean reloading;
	boolean can_fire;
	short rounds_loaded;
	short rounds_loaded_maximum;
	short rounds_remaining;
	short rounds_remaining_maximum;
};

struct weapon_interface_state
{
	real heat;
	real age;
	boolean overheated;
	byte pad09;
	short magazine_count;
	struct weapon_interface_magazine_state magazines[2];
};

typedef char hud_scripted_globals_size_assert[
	sizeof(struct hud_scripted_globals_definition) == 0x4 ? 1 : -1];
typedef char hud_scripted_globals_show_hud_help_text_offset_assert[
	offsetof(struct hud_scripted_globals_definition, show_hud_help_text) == 0x1 ? 1 : -1];
typedef char hud_globals_hud_item_messages_index_offset_assert[
	offsetof(struct hud_globals_definition, messaging.hud_item_messages.index) == 0xA0 ? 1 : -1];
typedef char hud_globals_loading_begin_index_offset_assert[
	offsetof(struct hud_globals_definition, loading_begin_index) == 0x3D8 ? 1 : -1];
typedef char hud_globals_checkpoint_sound_index_offset_assert[
	offsetof(struct hud_globals_definition, checkpoint_sound.index) == 0x3EC ? 1 : -1];
typedef char icon_hud_element_definition_size_assert[
	sizeof(struct icon_hud_element_definition) == 0x10 ? 1 : -1];
typedef char weapon_hud_interface_definition_messaging_icon_offset_assert[
	offsetof(struct weapon_hud_interface_definition, messaging_icon) == 0x13C ? 1 : -1];
typedef char weapon_interface_state_size_assert[
	sizeof(struct weapon_interface_state) == 0x20 ? 1 : -1];

/* ---------- prototypes */
static void hud_draw_players(
	void);
static void temporary_hud_draw_reticle(
	real angle,
	union real_argb_color const *color);
static void temporary_hud_draw(
	void);

/* ---------- globals */

struct hud_globals_definition *hud_globals = NULL;
struct hud_scripted_globals_definition *hud_scripted_globals = NULL;
boolean temporary_hud;

static wchar_t const *default_string = L"";

/* ---------- public code */

static boolean weapon_state_is_depleted(
	struct weapon_interface_state const *state)
{
	return (state->magazines[0].rounds_loaded_maximum &&
		!state->magazines[0].rounds_loaded &&
		!state->magazines[0].rounds_remaining) ||
		state->age == 1.0f;
}

void hud_initialize(
	void)
{
	hud_scripted_globals = game_state_malloc(
		"hud scripted globals",
		NULL,
		sizeof(*hud_scripted_globals));
	match_assert(
		"c:\\halo\\SOURCE\\interface\\hud.c",
		87,
		hud_scripted_globals);
	hud_messaging_initialize();
	hud_initialize_unit_interface();
	hud_initialize_weapon_interface();
	hud_initialize_nav_points();
	motion_sensor_initialize();
	return;
}

void hud_dispose(
	void)
{
	motion_sensor_dispose();
	hud_dispose_nav_points();
	hud_dispose_weapon_interface();
	hud_dispose_unit_interface();
	hud_messaging_dispose();
	return;
}

void hud_initialize_for_new_map(
	void)
{
	csmemset(hud_scripted_globals, 0, sizeof(*hud_scripted_globals));
	hud_scripted_globals->show_hud = TRUE;
	match_assert(
		"c:\\halo\\SOURCE\\interface\\hud.c",
		113,
		interface_get_tag_index(_interface_hud_globals)!=NONE);
	hud_globals = hud_globals_definition_get(
		interface_get_tag_index(_interface_hud_globals));
	hud_messaging_initialize_for_new_map();
	hud_initialize_unit_interface_for_new_map();
	hud_initialize_weapon_interface_for_new_map();
	hud_initialize_nav_points_for_new_map();
	motion_sensor_initialize_for_new_map();
	return;
}

void hud_dispose_from_old_map(
	void)
{
	motion_sensor_dispose_from_old_map();
	hud_dispose_nav_points_from_old_map();
	hud_dispose_weapon_interface_from_old_map();
	hud_dispose_unit_interface_from_old_map();
	hud_messaging_dispose_from_old_map();
	return;
}

boolean scripted_show_hud(
	boolean show)
{
	hud_scripted_globals->show_hud = show;
	return hud_scripted_globals->show_hud;
}

boolean scripted_show_hud_help_text(
	boolean show)
{
	hud_scripted_globals->show_hud_help_text = show;
	/* port: Stubbs mode only: for every player, as the retail Stubbs game
	keeps it (port/common/modes/stubbs/game/stubbs_functions.c) */
	if (stubbs_mode_active())
	{
		stubbs_functions_help_text_shown_to_all(show);
	}
	return hud_scripted_globals->show_hud_help_text;
}

void hud_update(
	void)
{
	short local_player_index;
	long player_index;

	hud_update_weapon();
	hud_update_unit();
	hud_update_nav_points();
	hud_messaging_globals_update();
	if (game_engine_force_single_screen())
	{
		for (local_player_index = 0;
			local_player_index < MAXIMUM_LOCAL_PLAYERS;
			local_player_index++)
		{
			player_index = local_player_get_player_index(local_player_index);
			if (player_index != NONE)
			{
				hud_play_unit_sounds(
					datum_get(player_data, player_index),
					FALSE);
			}
		}
	}
	return;
}

static long get_object_icon_text_index(
	long object_index)
{
	if (object_index == NONE)
		return NONE;

	return object_definition_get(
		object_get(object_index)->definition_index)->object.icon_text_index;
}

/* port: a vehicle's name for its prompts: its icon text index where the
hud's icon text has that string, else HUD_STATE_TEXT_GENERIC_VEHICLE
("vehicle"), not "<missing string>": an MCC map's own vehicle can name one
past the list (#1376). A retail map's vehicles all have theirs. */
static short hud_vehicle_name_index(
	long object_index)
{
	long list_index = hud_globals->messaging.alternate_icon_text.index;
	long text_index = get_object_icon_text_index(object_index);
	struct string_list const *list;

	if (text_index == NONE || list_index == NONE)
		return (short)text_index;
	list = unicode_string_list_definition_get(list_index);
	if (!list || !VALID_INDEX(text_index, list->strings.count))
		return HUD_STATE_TEXT_GENERIC_VEHICLE;
	return (short)text_index;
}

static void hud_show_action_response(
	long player_index)
{
	struct player_datum *player = player_get(player_index);
	short respawn_failure = players_get_respawn_failure();
	short item_name_index; HALO2(extern void hud_h2_prompt_tail_set(short local_player_index, wchar_t const *tail); extern wchar_t const *h2_vehicle_seat_prompt(long vehicle_index, short seat_index, boolean evict); hud_h2_prompt_tail_set(render.local_player_index, NULL);) HALO2({ boolean hud1_zoom_hides_prompt(short); /* port (hud1): no prompt over a Halo 3 scope (hud1_zoom.c) */ if (hud1_zoom_hides_prompt(render.local_player_index)) { hud_enable_custom_state_message(render.local_player_index, FALSE); return; } })

#ifndef HALO_CONSOLE_NO_FORGE
	/* port: Forge's monitor (port/common/modes/forge/game/forge.c): its hidden unit's
	prompt is not its to act on, and one shown as the monitor started (a
	weapon at the player's feet) is taken off the screen */
	{
		extern boolean forge_monitor_hides_prompt(short local_player_index);

		if (forge_monitor_hides_prompt(render.local_player_index))
		{
			hud_enable_custom_state_message(render.local_player_index, FALSE);
			return;
		}
	}
#endif
	if (respawn_failure != _player_respawn_failure_none &&
		player->unit_index == NONE)
	{
		switch (respawn_failure)
		{
		case _player_respawn_failure_combat:
			hud_set_state_message(
				render.local_player_index,
				_hud_message_respawn_failed_combat);
			return;

		case _player_respawn_failure_enemies:
			hud_set_state_message(
				render.local_player_index,
				_hud_message_respawn_failed_unsafe);
			return;

		case _player_respawn_failure_moving:
			hud_set_state_message(
				render.local_player_index,
				_hud_message_respawn_failed_moving);
			return;

		case _player_respawn_failure_vehicle:
			hud_set_state_message(
				render.local_player_index,
				_hud_message_respawn_failed_vehicle);
			return;

		case 5:
			/* port: Stubbs mode only: the level's script has turned co-op
			respawns off (player_enable_respawn; players_respawn_coop gives
			this reason). Which message the retail Stubbs game shows for it
			is not worked out, so none is shown. Halo never has this
			reason and still falls to its assert. */
			if (stubbs_mode_active())
			{
				hud_enable_custom_state_message(render.local_player_index, FALSE);
				return;
			}
			/* fallthrough */

		default:
			match_assert(
				"c:\\halo\\SOURCE\\interface\\hud.c",
				424,
				!"unreachable");
			break;
		}

		return;
	}

	if (player->action_object_index == NONE)
	{
		item_name_index = NONE;
	}
	else
	{
		item_name_index = object_definition_get(
			object_get(player->action_object_index)->definition_index)->object.icon_text_index;
	} HALO2({ /* port: a Halo 2 weapon's prompt in Halo 2's words and its own name, not its stand-in's (h2_hud.c) */ boolean h2_hud_weapon_prompt_show(short local_player_index, long player_index); if (h2_hud_weapon_prompt_show(render.local_player_index, player_index)) return; })

	switch (player->action_result)
	{
	case _player_action_result_pickup_powerup:
	case _player_action_result_pickup_weapon:
		hud_set_state_message(
			render.local_player_index,
			_hud_message_pickup);
		hud_set_state_message_text(
			render.local_player_index,
			0,
			item_name_index,
			FALSE);
		return;

	case _player_action_result_swap_for_powerup:
		hud_set_state_message(
			render.local_player_index,
			_hud_message_swap_powerup);
		hud_set_state_message_text(
			render.local_player_index,
			0,
			(short)get_object_icon_text_index(
				unit_get_current_equipment(player->unit_index)),
			FALSE);
		hud_set_state_message_text(
			render.local_player_index,
			1,
			item_name_index,
			FALSE);
		return;

	case _player_action_result_exit_vehicle:
	{
		struct unit_datum *unit = unit_get(player->unit_index);

		hud_set_state_message(
			render.local_player_index,
			_hud_message_exit_vehicle);
		hud_set_state_message_text(
			render.local_player_index,
			0,
			hud_vehicle_name_index(unit->object.parent_object_index),
			FALSE);
		return;
	}

	case _player_action_result_touch_device:
	{
		struct control_datum *control = control_get(player->action_object_index);

		if (control->control.custom_name_index != NONE)
		{
			hud_set_state_message(
				render.local_player_index,
				_hud_message_custom_device);
			hud_set_state_message_text(
				render.local_player_index,
				0,
				control->control.custom_name_index,
				TRUE);
		}
		else
		{
			hud_set_state_message(
				render.local_player_index,
				_hud_message_touch_device);
			hud_set_state_message_text(
				render.local_player_index,
				0,
				item_name_index,
				FALSE);
		}

		return;
	}

	case _player_action_result_swap_for_weapon:
	{
		struct weapon_datum *weapon = weapon_try_and_get(player->action_object_index);

		if (weapon != NULL)
		{
			struct icon_hud_element_definition const *icon = NULL;
			struct weapon_definition *weapon_definition = weapon_definition_get(
				weapon->definition_index);
			long hud_interface_index =
				weapon_definition->weapon.interface_definition.hud_interface.index;

			if (hud_interface_index != NONE)
			{
				icon = &weapon_hud_interface_definition_get(
					hud_interface_index)->messaging_icon;
				if (icon->sequence_index == NONE)
					icon = NULL;
			}

			hud_set_state_message(
				render.local_player_index,
				_hud_message_swap_weapon);
			if (icon != NULL)
			{
				hud_set_state_message_icon(
					render.local_player_index,
					0,
					icon); HALO2({ /* port: a Halo 3 weapon's own picture in its prompt, not its stand-in's (h3_hud_messages.c) */ void h3_hud_prompt_weapon_note(short local_player_index, void const *icon, long definition_index); h3_hud_prompt_weapon_note(render.local_player_index, icon, weapon->definition_index); })
			}
			else
			{
				hud_set_state_message_text(
					render.local_player_index,
					0,
					item_name_index,
					FALSE);
			}
		}

		return;
	}

	case _player_action_result_add_weapon_to_inventory:
	{
		struct weapon_datum *weapon = weapon_try_and_get(player->action_object_index);

		if (weapon != NULL)
		{
			struct icon_hud_element_definition const *icon = NULL;
			struct weapon_definition *weapon_definition = weapon_definition_get(
				weapon->definition_index);
			long hud_interface_index =
				weapon_definition->weapon.interface_definition.hud_interface.index;

			if (hud_interface_index != NONE)
			{
				icon = &weapon_hud_interface_definition_get(
					hud_interface_index)->messaging_icon;
				if (icon->sequence_index == NONE)
					icon = NULL;
			}

			hud_set_state_message(
				render.local_player_index,
				_hud_message_pickup);
			if (icon != NULL)
			{
				hud_set_state_message_icon(
					render.local_player_index,
					0,
					icon); HALO2({ /* port: a Halo 3 weapon's own picture in its prompt, not its stand-in's (h3_hud_messages.c) */ void h3_hud_prompt_weapon_note(short local_player_index, void const *icon, long definition_index); h3_hud_prompt_weapon_note(render.local_player_index, icon, weapon->definition_index); })
			}
			else
			{
				hud_set_state_message_text(
					render.local_player_index,
					0,
					item_name_index,
					FALSE);
			}
		}

		return;
	}

	case _player_action_result_enter_vehicle:
	case _player_action_result_evict_from_vehicle:
	{
		hud_set_state_message(
			render.local_player_index,
			_hud_message_enter_vehicle);
		hud_set_state_message_text(
			render.local_player_index,
			0,
			TAG_BLOCK_GET_ELEMENT(
				&unit_definition_get(
					unit_get(player->action_object_index)->definition_index)->unit.seats,
				player->action_seat_index,
				struct unit_seat)->icon_text_index,
			FALSE);
		hud_set_state_message_text(
			render.local_player_index,
			1,
			hud_vehicle_name_index(player->action_object_index),
			FALSE); HALO2({ /* port: a Halo 3 vehicle's seat prompt names the Halo 3 vehicle, not its stand-in ("driver seat of Ghost" on a Wraith; h3_spec_vehicles.c) */ wchar_t const *h3_vehicle_seat_prompt(long vehicle_index, short seat_index, boolean evict); wchar_t const *h2_tail = h2_vehicle_seat_prompt(player->action_object_index, player->action_seat_index, player->action_result == _player_action_result_evict_from_vehicle); hud_h2_prompt_tail_set(render.local_player_index, h2_tail ? h2_tail : h3_vehicle_seat_prompt(player->action_object_index, player->action_seat_index, player->action_result == _player_action_result_evict_from_vehicle)); })
		HALO2({ /* port: Halo 3 takes this seat with the button held, and its prompt says so - "Hold RB to drive Warthog", not "Press" (h3_spec_rules.c) */ boolean halo3_mode_active(void); boolean h3_spec_seat_held(long unit_index); void hud_h3_prompt_hold_set(short local_player_index, boolean hold); if (halo3_mode_active()) hud_h3_prompt_hold_set(render.local_player_index, h3_spec_seat_held(player->unit_index)); })
		return;
	}

	case _player_action_result_flip_vehicle:
		hud_set_state_message(
			render.local_player_index,
			_hud_message_flip_vehicle);
		hud_set_state_message_text(
			render.local_player_index,
			0,
			hud_vehicle_name_index(player->action_object_index),
			FALSE); HALO2({ /* port: a Halo 2 or Halo 3 vehicle's own name, not its stand-in's ("flip Ghost" on a Wraith), in one run of text; h2_vehicle_damage.c, h3_spec_vehicles.c (both answer NULL off their levels) */ wchar_t const *h2_vehicle_flip_prompt(long vehicle_index); wchar_t const *h3_vehicle_flip_prompt(long vehicle_index); void hud_h2_prompt_tail_set(short local_player_index, wchar_t const *tail); wchar_t const *h3_flip = h3_vehicle_flip_prompt(player->action_object_index); hud_h2_prompt_tail_set(render.local_player_index, h3_flip ? h3_flip : h2_vehicle_flip_prompt(player->action_object_index)); })
		return;

	default:
	{
		wchar_t state_message[1024]; HALO2(extern boolean h2_rules_level(void);)

		/* (port: a dead player's line on a Halo 2 level is drawn where Halo 2
		writes it, h2_hud.c's h2_hud_draw_status) */
		HALO2(if (h2_rules_level() && player->unit_index == NONE) { hud_enable_custom_state_message(render.local_player_index, FALSE); return; })
		if (game_engine_get_state_message(
			player_index,
			state_message,
			1024))
		{
			hud_enable_custom_state_message(render.local_player_index, TRUE);
			hud_set_state_text(render.local_player_index, state_message);
			return;
		}

		if (player->unit_index == NONE)
		{
			hud_enable_custom_state_message(render.local_player_index, FALSE);
			return;
		}

		{
			long weapon_index = unit_inventory_get_weapon(
				player->unit_index,
				unit_get(player->unit_index)->unit.current_weapon_index);
			struct unit_datum *unit = unit_get(player->unit_index);
			boolean allow_swap_prompt = TRUE;

			if (unit->object.parent_object_index != NONE &&
				unit->unit.parent_seat_index != NONE)
			{
				struct unit_datum *parent_unit = unit_get(
					unit->object.parent_object_index);
				struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
					&unit_definition_get(
						parent_unit->definition_index)->unit.seats,
					unit->unit.parent_seat_index,
					struct unit_seat);

				allow_swap_prompt =
					!TEST_FLAG(seat->flags, _unit_seat_driver_bit) &&
					!TEST_FLAG(seat->flags, _unit_seat_gunner_bit);
			}

			if (weapon_index != NONE && allow_swap_prompt)
			{
				struct weapon_interface_state weapon_state;

				weapon_build_weapon_interface_state(weapon_index, &weapon_state);
				if (weapon_state_is_depleted(&weapon_state))
				{
					short weapon_slot = unit->unit.current_weapon_index;
					short weapon_count = unit_get_weapon_count(player->unit_index);
					long candidate_weapon_index;

					do
					{
						weapon_slot = unit_inventory_next_weapon(
							player->unit_index,
							weapon_slot,
							1);
						candidate_weapon_index = unit_inventory_get_weapon(
							player->unit_index,
							weapon_slot);
						weapon_build_weapon_interface_state(
							candidate_weapon_index,
							&weapon_state);
						if (!weapon_state_is_depleted(&weapon_state) ||
							candidate_weapon_index == weapon_index)
						{
							break;
						}
					}
					while (!--weapon_count);

					if (!weapon_state_is_depleted(&weapon_state) &&
						candidate_weapon_index != weapon_index)
					{
						struct weapon_datum *candidate_weapon;

						hud_set_state_message(
							render.local_player_index,
							_hud_message_remind_to_switch_weapons);
						candidate_weapon = weapon_try_and_get(
							candidate_weapon_index);
						if (candidate_weapon != NULL)
						{
							long hud_interface_index = weapon_definition_get(
								candidate_weapon->definition_index)->weapon.interface_definition.hud_interface.index;
							struct icon_hud_element_definition const *icon = NULL;

							if (hud_interface_index != NONE)
							{
								icon = &weapon_hud_interface_definition_get(
									hud_interface_index)->messaging_icon;
								if (icon->sequence_index == NONE)
									icon = NULL;
							}

							if (icon != NULL)
							{
								hud_set_state_message_icon(
									render.local_player_index,
									0,
									icon); HALO2({ void h3_hud_prompt_weapon_note(short local_player_index, void const *icon, long definition_index); h3_hud_prompt_weapon_note(render.local_player_index, icon, candidate_weapon->definition_index); })
							}
							else
							{
								hud_set_state_message_text(
									render.local_player_index,
									0,
									item_name_index,
									FALSE);
							}

							return;
						}
					}
				}
			}
		}

		hud_enable_custom_state_message(render.local_player_index, FALSE);
		return;
	}
	}

	return;
}

wchar_t const *hud_get_item_string(
	long string_index)
{
	long string_list_index = hud_globals->messaging.hud_item_messages.index;
	wchar_t const *string = default_string;

	if (string_list_index != NONE)
	{
		struct string_list const *string_list =
			unicode_string_list_definition_get(string_list_index);
		if (string_list && VALID_INDEX(string_index, string_list->strings.count))
		{
			string = unicode_string_list_get_string(
				string_list_index,
				(short)string_index);
		}
	}

	return string;
}

void hud_picked_up_grenade(
	short local_player_index,
	long grenade_definition_index)
{
	if (local_player_index != NONE)
	{
		hud_add_item_message(
			local_player_index,
			grenade_definition_index,
			1,
			-1);
	}

	return;
}

void hud_picked_up_ammunition(
	short local_player_index,
	long weapon_definition_index,
	short ammunition_count)
{
	if (local_player_index != NONE)
	{
		hud_add_item_message(
			local_player_index,
			weapon_definition_index,
			ammunition_count,
			1);
	}

	return;
}

void hud_picked_up_weapon(
	short local_player_index,
	long weapon_definition_index)
{
#ifdef HALO_GAME_BROWSER
	/* port: Bomb's bomb is the map's oddball ball: no "odd ball" line */
	if (game_engine_bomb_hides_pickup(weapon_definition_index))
		return;
#endif
	HALO2({ /* port: Assault's bomb is the stand-in flag: no "flag" line (h2_assault.c tells its taking) */ boolean h2_assault_hides_pickup(long); if (h2_assault_hides_pickup(weapon_definition_index)) return; })
	if (local_player_index != NONE)
	{
		hud_add_item_message(
			local_player_index,
			weapon_definition_index,
			0,
			0);
	}

	return;
}

void hud_picked_up_powerup(
	short local_player_index,
	long powerup_definition_index)
{
	if (local_player_index != NONE)
	{
		hud_add_item_message(
			local_player_index,
			powerup_definition_index,
			0,
			0);
	}

	return;
}

static void temporary_hud_draw_reticle(
	real angle,
	real_argb_color const *color)
{
	real_point3d points[NUMBER_OF_TEMPORARY_HUD_RETICLE_POINTS];
	real radius = tangent(angle * 0.5f) * 0.0625f;
	long point_index;
	long next_point_index;
	long line_count;
	real_point3d *point;

	angle = 0.0f;
	for (point_index = 0; point_index < NUMBER_OF_TEMPORARY_HUD_RETICLE_POINTS; point_index++)
	{
		set_real_point3d(
			&points[point_index],
			cosine(angle) * radius,
			sine(angle) * radius,
			-0.0625f);
		matrix4x3_transform_point(
			&render.frustum.view_to_world,
			&points[point_index],
			&points[point_index]);
		angle += _pi / 8.0f;
	}

	next_point_index = 1;
	line_count = NUMBER_OF_TEMPORARY_HUD_RETICLE_POINTS;
	point = points;
	do
	{
		rasterizer_debug_line(
			point,
			&points[next_point_index % NUMBER_OF_TEMPORARY_HUD_RETICLE_POINTS],
			color);
		next_point_index++;
		point++;
	}
	while (--line_count);

	return;
}

void hud_load(
	boolean load)
{
	short string_index = load
		? hud_globals->loading_begin_index
		: hud_globals->loading_end_index;

	scripted_hud_messages_clear();
	if (string_index != NONE)
	{
		hud_print_message(
			local_player_get_next(NONE),
			hud_get_item_string(string_index));
	}

	return;
}

void hud_autosave(
	boolean active)
{
	short string_index = active
		? hud_globals->checkpoint_begin_index
		: hud_globals->checkpoint_end_index;
	short local_player_index;

	network_coop_note_hud(_coop_hud_checkpoint, active);
	scripted_hud_messages_clear();
	if (active && hud_globals->checkpoint_sound.index != NONE)
	{
		unspatialized_impulse_sound_new(
			hud_globals->checkpoint_sound.index,
			1.0f);
	}

	if (string_index != NONE)
	{
		for (local_player_index = 0;
			local_player_index < MAXIMUM_LOCAL_PLAYERS;
			local_player_index++)
		{
			if (local_player_get_player_index(local_player_index) != NONE)
			{
				hud_print_message(
					local_player_index,
					hud_get_item_string(string_index));
			}
		}
	}

	return;
}

static void hud_draw_friendly_indicator(
	long player_index)
{
	struct player_datum const *player = player_get(player_index);
	real_point3d head_position;
	real_point3d view_position;
	real_point2d screen_position;
	point2d position;
	real_rectangle2d clip;
	struct bitmap_data *bitmap;
	real depth_factor;
	real fade;

	unit_get_head_position(
		player->unit_index,
		&head_position);
	head_position.z += 0.30000001f;
	matrix4x3_transform_point(
		&render.frustum.world_to_view,
		&head_position,
		&view_position);
	if (render_camera_view_to_screen(
		&render.camera,
		&render.frustum,
		&view_position,
		&screen_position))
	{
		bitmap = bitmap_group_get_bitmap_from_sequence(
			interface_get_tag_index(_interface_bitmap_multiplayer_hud),
			0,
			0);
		/* port: a map whose multiplayer HUD bitmap has none (a Halo PC
		campaign map's, SPV3's) draws no indicator: the original read the
		missing bitmap and crashed the moment a co-op teammate was in view */
		if (bitmap && _texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE))
		{
			position.x =
				(short)fast_ftol(screen_position.x) - render.camera.viewport_bounds.x0;
			position.y =
				(short)fast_ftol(screen_position.y) - render.camera.viewport_bounds.y0;
			depth_factor = 1.0f -
				((-view_position.z - render.frustum.z_near) * 100.0f) /
				(render.frustum.z_far - render.frustum.z_near);
			fade = PIN(depth_factor, 0.075000003f, 1.0f);
			clip.x0 = 0.0f;
			clip.x1 = 1.0f;
			clip.y0 = (1.0f - fade) * 0.5f;
			clip.y1 = 1.0f;
			interface_draw_bitmap(
				bitmap,
				&position,
				&clip,
				(mcc_cache_tags_loaded() ?
				 mcc_hud_bitmap_scale(interface_get_tag_index(_interface_bitmap_multiplayer_hud)) :
#ifdef HALO_CUSTOM_EDITION
				/* port: at its bitmap's HUD scale */
				hud_bitmap_group_scale(interface_get_tag_index(_interface_bitmap_multiplayer_hud))),
#else
				1.0f),
#endif
				0.0f,
				1.0f);
		}
	}

	return;
}

static void hud_draw_players(
	void)
{
	long player_index = local_player_get_player_index(render.local_player_index);
	long team_index = player_get(player_index)->team_index;

	if (player_index != NONE)
	{
		/* port: a session holds as many players as the build's network
		tables (the Xbox's 16; more on the consoles' 32-player builds and on
		the desktop) */
		long teammate_indices[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
		long teammate_count = 0;
		struct data_iterator iterator;
		struct player_datum *player;
		long teammate_index;

		data_iterator_new(&iterator, player_data);
		while ((player = data_iterator_next(&iterator)) != NULL)
		{
			if (player_index != iterator.datum_index &&
				team_index == player->team_index &&
				player->unit_index != NONE)
			{
				/* port: never write past the buffer, whatever the player
				data holds (the original had no bound, safe at 16 players) */
				if (teammate_count < (long)NUMBEROF(teammate_indices))
					teammate_indices[teammate_count++] = iterator.datum_index;
			}
		}

		for (teammate_index = 0;
			teammate_index < teammate_count;
			teammate_index++)
		{
			hud_draw_friendly_indicator(teammate_indices[teammate_index]);
		}
	}

	return;
}

#ifndef HALO_CONSOLE_NO_PLAYER_NAMES
/* port: in multiplayer and network co-op, players' names above their heads
(display.player_names: "all", "allies", "enemies" or "none", the default:
the Xbox named only the player under the reticle), where the game's host
allows them (port/linux/game/host_rules.c: its network.allow_player_names, or a
dedicated server's allow_player_names; a host that says nothing allows none, as
the Xbox's game had none). An ally's goes
above the triangle the game draws over teammates; an enemy's only within the
motion sensor's reach, while the view sees them and they are not
camouflaged, so that it never gives away where they hide. Whose names show
follows the gametype's motion tracker: none if it shows no players, only
allies' if it shows only friends (game_engine_draw_object_in_motion_sensor). */

/* the platform layer's (port/linux/src/port_config.c) */
const char *config_string(const char *name);
double config_real(const char *name);
unsigned long config_changes(void);
/* (port/linux/game/host_rules.c) */
boolean host_rules_player_names(void);

enum
{
	_player_names_none,
	_player_names_all,
	_player_names_allies,
	_player_names_enemies,
};

static short hud_player_names_setting(
	void)
{
	static short setting = NONE;
	static unsigned long read_at = (unsigned long)-1;

	/* (read again when Settings changes it) */
	if (read_at != config_changes())
	{
		const char *value = config_string("display.player_names");

		read_at = config_changes();
		setting = _player_names_none;
		if (value)
		{
			if (!csstrcmp(value, "all"))
				setting = _player_names_all;
			else if (!csstrcmp(value, "allies") || !csstrcmp(value, "allys"))
				setting = _player_names_allies;
			else if (!csstrcmp(value, "enemies"))
				setting = _player_names_enemies;
		}
	}

	/* (the host's to allow: none where it does not) */
	if (setting != _player_names_none && !host_rules_player_names())
		return _player_names_none;
	return setting;
}

/* display.player_name_scale: how large the names are drawn, 0.25 to 4 times
three quarters of the HUD's text */
static real hud_player_name_scale(
	void)
{
	static real scale = 0.0f;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		scale = 0.75f * PIN((real)config_real("display.player_name_scale"), 0.25f, 4.0f);
	}

	return scale;
}

/* whether the view sees the unit's head: nothing between them but the unit,
or what it rides in */
static boolean hud_player_name_in_sight(
	long unit_index,
	real_point3d const *head_position)
{
	long player_index = local_player_get_player_index(render.local_player_index);
	long ignore_index = player_index == NONE ? NONE : player_get(player_index)->unit_index;
	struct collision_result result;
	real_vector3d vector;
	boolean in_sight = TRUE;

	if (global_current_collision_user_depth >= MAXIMUM_COLLISION_USER_STACK_DEPTH)
		return FALSE;
	global_current_collision_users[global_current_collision_user_depth++] = _collision_user_ui;
	vector.i = head_position->x - render.camera.position.x;
	vector.j = head_position->y - render.camera.position.y;
	vector.k = head_position->z - render.camera.position.z;
	if (collision_test_vector(_collision_test_for_line_of_sight_flags, &render.camera.position, &vector,
		ignore_index, &result))
	{
		long parent_index = unit_get(unit_index)->object.parent_object_index;

		/* (an object: 3) */
		in_sight = result.type == 3 &&
			(result.object_index == unit_index || (parent_index != NONE && result.object_index == parent_index));
	}
	--global_current_collision_user_depth;

	return in_sight;
}

/* how far away enemies' names are shown: the motion sensor's reach */
static real hud_player_name_enemy_range(
	void)
{
	HALO2({ /* port: a Halo 2 level's sensor reach, Halo 2's HUD globals' (h2_hud.c) */ int h2_hud_motion_sensor(real *range, real *minimum_speed); real h2_range; if (h2_hud_motion_sensor(&h2_range, NULL)) return h2_range; })
	return hud_globals ? hud_globals->defaults.motion_sensor_range : 0.0f;
}

/* port: the line of sight to an enemy's head, tested once a tick for each
local player's view rather than at every frame drawn: in a 64-player match
the names' rays and head markers were a tenth of the HUD's time */
static struct
{
	long player_index;
	long tick;
	boolean in_sight;
} hud_player_name_sight[MAXIMUM_LOCAL_PLAYERS][HALO_PORT_MAXIMUM_NETWORK_PLAYERS];

static boolean hud_player_name_in_sight_this_tick(
	long player_index,
	long unit_index,
	real_point3d const *head_position)
{
	long slot = player_index & 0xFFFF;
	short view = render.local_player_index;
	long tick = game_time_get();

	if (slot >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS || !VALID_INDEX(view, MAXIMUM_LOCAL_PLAYERS))
		return hud_player_name_in_sight(unit_index, head_position);
	if (hud_player_name_sight[view][slot].player_index != player_index ||
		hud_player_name_sight[view][slot].tick != tick)
	{
		hud_player_name_sight[view][slot].player_index = player_index;
		hud_player_name_sight[view][slot].tick = tick;
		hud_player_name_sight[view][slot].in_sight = hud_player_name_in_sight(unit_index, head_position);
	}
	return hud_player_name_sight[view][slot].in_sight;
}

HALO2(static real hud_h2_name_opacity = 1.0f; /* port: the aimed player's name's fade on a Halo 2 level (h2_hud.c), 1 otherwise */)

static void hud_draw_player_name(
	long player_index,
	boolean ally,
	boolean indicator,
	real enemy_range)
{
	struct player_datum const *player = player_get(player_index);
	long font_index = hud_get_font_index();
	real_point3d head_position;
	real_point3d view_position;
	real_point2d screen_position;
	/* port: (the name the scoreboard shows: game_engine_player_shown_name) */
	wchar_t name[GAME_ENGINE_SHOWN_NAME_LENGTH];
	wchar_t const *shown;
	real_argb_color color;
	rectangle2d bounds;
	struct font_header *font;
	short x, y, index;
	real depth_factor;
	real distance;

	if (font_index == NONE)
		return;
	/* (port: an enemy whose body is well past the range has no head in it
	either - the head is within a world unit of the body's origin - and is
	not looked for) */
	if (!ally &&
		distance3d(&render.camera.position, &object_get(player->unit_index)->object.position) >= enemy_range + 2.0f)
	{
		return;
	}
	unit_get_head_position(player->unit_index, &head_position);
	distance = distance3d(&render.camera.position, &head_position);
	if (!ally && distance >= enemy_range)
		return;
	if (!ally && unit_get(player->unit_index)->unit.active_camouflage > 0.5f)
		return;
	/* (where the game draws a teammate's triangle; off the screen, no line
	of sight is tested) */
	{
		real_point3d above = head_position;

		above.z += 0.30000001f;
		matrix4x3_transform_point(&render.frustum.world_to_view, &above, &view_position);
	}
	if (!render_camera_view_to_screen(&render.camera, &render.frustum, &view_position, &screen_position))
		return;
	if (!ally && !hud_player_name_in_sight_this_tick(player_index, player->unit_index, &head_position))
		return;
	x = (short)fast_ftol(screen_position.x) - render.camera.viewport_bounds.x0;
	y = (short)fast_ftol(screen_position.y) - render.camera.viewport_bounds.y0;
	if (indicator)
	{
		struct bitmap_data *bitmap = bitmap_group_get_bitmap_from_sequence(
			interface_get_tag_index(_interface_bitmap_multiplayer_hud), 0, 0);

		if (bitmap)
		{
			/* port: match the MCC arrow's scale */
			if (mcc_cache_tags_loaded())
				y -= (short)(bitmap->registration_point.y *
					mcc_hud_bitmap_scale(interface_get_tag_index(_interface_bitmap_multiplayer_hud)));
			else
#ifdef HALO_CUSTOM_EDITION
			/* (the triangle drawn at its bitmap's HUD scale) */
			y -= (short)(bitmap->registration_point.y *
				hud_bitmap_group_scale(interface_get_tag_index(_interface_bitmap_multiplayer_hud)));
#else
			y -= bitmap->registration_point.y;
#endif
		}
	}
	y -= 2;
	font = font_definition_get(font_index);
	bounds.x0 = x - 160;
	bounds.x1 = x + 160;
	bounds.y1 = y;
	bounds.y0 = y - (font->ascending_height + font->descending_height);
	/* port: a verified player by their Delta name, an impersonation masked,
	as the scoreboard shows them; else the game name, as the Xbox drew it */
	shown = game_engine_player_shown_name(player_index, name, NUMBEROF(name));
	if (shown != name)
	{
		for (index = 0; index < (short)NUMBEROF(player->name); index++)
			name[index] = shown[index];
		name[NUMBEROF(player->name)] = 0;
	}
	/* port: Headhunter's skulls carried after it, "Guven (4)" */
	headhunter_name_with_skulls(headhunter_player_skulls(player_index), name, NUMBEROF(name));
	if (ally)
	{
		hud_get_text_color(&color);
		/* (whole up to 15 world units away, then fading to 0.4 at 75) */
		depth_factor = 1.0f - (-view_position.z - 15.0f) / 60.0f;
		color.alpha = PIN(depth_factor, 0.4f, 1.0f);
	}
	else
	{
		color.red = 1.0f;
		color.green = 0.3f;
		color.blue = 0.25f;
		/* (whole up to four fifths of the range, then fading out) */
		color.alpha = PIN((enemy_range - distance) / (0.2f * enemy_range), 0.0f, 1.0f);
	}
	HALO2(color.alpha *= hud_h2_name_opacity;)
	/* (centred: 2; scaled about its bottom's middle, over the head) */
	draw_string_set_draw_mode(font_index, NONE, 2, 0, &color);
	rasterizer_text_set_scale(hud_player_name_scale(), (real)x, (real)y);
#ifdef HALO_PORT_CHAT
	/* port (#2974): an ally's name with color codes in their colors, as
	chat draws it (chat.colors); an enemy's stays red */
	{
		boolean chat_name_colored(wchar_t const *name);
		void chat_draw_name(rectangle2d const *bounds, long font_index, real_argb_color const *color, wchar_t const *name,
			boolean centered);
		wchar_t coded[GAME_ENGINE_SHOWN_NAME_LENGTH + 2];
		wchar_t const *with_codes = game_engine_player_shown_name_with_codes(player_index, coded, NUMBEROF(coded));

		if (ally && !headhunter_player_skulls(player_index) && chat_name_colored(with_codes))
		{
			chat_draw_name(&bounds, font_index, &color, with_codes, TRUE);
			rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
			return;
		}
	}
#endif
	rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, name);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);

	return;
}

static void hud_draw_player_names(
	void)
{
	short setting = hud_player_names_setting();
	long player_index = local_player_get_player_index(render.local_player_index);
	struct data_iterator iterator;
	struct player_datum *player;
	boolean indicators;
	long team_index;
	real enemy_range;

	if (setting == _player_names_none || player_index == NONE)
		return;
	team_index = player_get(player_index)->team_index;
	/* the campaign always draws teammate triangles (hud_draw_players) */
	indicators = game_engine_display_team_indicators() || !game_engine_running();
	enemy_range = hud_player_name_enemy_range();
	/* (the players the motion tracker would show this local player) */
	game_engine_motion_sensor_viewer(render.local_player_index);
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		/* (allies as the game's triangles tell them: the same team) */
		boolean ally = player->team_index == team_index;

		if (iterator.datum_index == player_index || player->unit_index == NONE)
			continue;
		if ((ally && setting == _player_names_enemies) || (!ally && setting == _player_names_allies) ||
			!game_engine_draw_object_in_motion_sensor(player->unit_index))
		{
			continue;
		}
		hud_draw_player_name(iterator.datum_index, ally, ally && indicators, enemy_range);
	}

	return;
}

#endif /* HALO_CONSOLE_NO_PLAYER_NAMES */

/* port: on a Halo 2 level the player under the reticle has his name over his
head, as Halo 2 draws it (red for an enemy), not in the Halo CE spot a sixth
of the way down the screen (game_engine.c). FALSE: not a Halo 2 level, or no
names drawn in this build (the engine's line then) */
HALO2(boolean hud_h2_draw_aimed_player_name(long player_index) { extern unsigned char h2_rules_level(void); extern int halo2_mode_menu_over_hud(void); long viewer_index = local_player_get_player_index(render.local_player_index); if (!h2_rules_level() || viewer_index == NONE || player_index == NONE || player_get(player_index)->unit_index == NONE) return FALSE; if (halo2_mode_menu_over_hud()) return TRUE; /* (none over Halo 2's pause menu, drawn in the HUD's place before it) */)
#ifndef HALO_CONSOLE_NO_PLAYER_NAMES
HALO2(hud_draw_player_name(player_index, player_get(player_index)->team_index == player_get(viewer_index)->team_index, FALSE, 25.0f); return TRUE;)
#else
HALO2(return FALSE;)
#endif
HALO2(})
#ifndef HALO_CONSOLE_NO_PLAYER_NAMES
HALO2(boolean hud_h2_draw_aimed_player_name_faded(long player_index, real opacity) { boolean drawn; hud_h2_name_opacity = opacity; drawn = hud_h2_draw_aimed_player_name(player_index); hud_h2_name_opacity = 1.0f; return drawn; })
#else
HALO2(boolean hud_h2_draw_aimed_player_name_faded(long player_index, real opacity) { (void)opacity; return hud_h2_draw_aimed_player_name(player_index); } /* port: no names drawn in this build (HALO_CONSOLE_NO_PLAYER_NAMES): nothing to fade */)
#endif

static void temporary_hud_draw(
	void)
{
	long player_index = local_player_get_player_index(render.local_player_index);
	struct player_datum *player;
	struct unit_datum *unit;
	long weapon_index;
	long equipment_index;

	if (player_index == NONE)
		return;

	player = player_get(player_index);
	if (player->unit_index == NONE)
		return;

	unit = unit_get(player->unit_index);
	(void)unit_definition_get(unit->definition_index);
	weapon_index = unit_inventory_get_weapon(
		player->unit_index,
		unit_get(player->unit_index)->unit.current_weapon_index);
	equipment_index = unit_get_current_equipment(player->unit_index);
	if (equipment_index != NONE)
	{
		struct object_datum *equipment = object_get(equipment_index);
		/* port: snprintf, here and below, and the names' paths stripped as
		the grenade's is (a map's tag's name may be any length, and need
		not have a path) */
		snprintf(
			temporary,
			sizeof(temporary),
			"%s (press WHITE to use)|n",
			tag_name_strip_path(tag_get_name(equipment->definition_index)));
	}
	else
	{
		sprintf(temporary, "|n");
	}

	if (unit->unit.current_grenade_index != NONE)
	{
		struct game_globals_grenade *grenade = TAG_BLOCK_GET_ELEMENT(
			&scenario_get_game_globals()->grenades,
			unit->unit.current_grenade_index,
			struct game_globals_grenade);
		if (mcc_grenades_active())
			sprintf(temporary + csstrlen(temporary), "%d %s|n",
				mcc_grenades_get(player->unit_index, unit->unit.current_grenade_index),
				tag_name_strip_path(tag_get_name(grenade->projectile.index)));
		else
		snprintf(
			temporary + csstrlen(temporary),
			sizeof(temporary) - csstrlen(temporary),
			"%d %s|n",
			unit->unit.grenade_counts[unit->unit.current_grenade_index],
			tag_name_strip_path(tag_get_name(grenade->projectile.index)));
	}

	if (weapon_index != NONE)
	{
		struct weapon_datum *weapon = weapon_get(weapon_index);
		struct weapon_definition *weapon_definition = weapon_definition_get(
			weapon->definition_index);

		if (weapon_definition->weapon.magazines.count > 0)
		{
			struct weapon_magazine_definition *magazine_definition =
				TAG_BLOCK_GET_ELEMENT(
					&weapon_definition->weapon.magazines,
					0,
					struct weapon_magazine_definition);
			snprintf(
				temporary + csstrlen(temporary),
				sizeof(temporary) - csstrlen(temporary),
				"%s|ntotal %d/%d|nloaded %d/%d|nheat %3.2f|nage %3.2f|n",
				tag_name_strip_path(tag_get_name(weapon->definition_index)),
				weapon->weapon.magazines[0].rounds_total,
				magazine_definition->rounds_total_maximum,
				weapon->weapon.magazines[0].rounds_loaded,
				magazine_definition->rounds_loaded_maximum,
				weapon->weapon.heat,
				weapon->weapon.age);
		}
		else
		{
			snprintf(
				temporary + csstrlen(temporary),
				sizeof(temporary) - csstrlen(temporary),
				"%s|n",
				tag_name_strip_path(tag_get_name(weapon->definition_index)));
		}

		snprintf(
			temporary + csstrlen(temporary),
			sizeof(temporary) - csstrlen(temporary),
			"%s%s",
			(real)player->powerup_durations[_player_powerup_active_camouflage] > 0.0f
				? "ACTIVE-CAMOUFLAGE "
				: "",
			(real)player->powerup_durations[_player_powerup_full_spectrum_vision] > 0.0f
				? "FULL-SPECTRUM VISION "
				: "");

		temporary_hud_draw_reticle(
			weapon_definition->weapon.aim_assist_parameters.autoaim_angle /
				weapon_get_zoom_magnification(
					weapon_index,
					player_control_get_zoom_level(render.local_player_index)),
			player_control_get_autoaim_level(render.local_player_index) < 1.0f
				? global_real_argb_blue
				: global_real_argb_red);

		{
			struct weapon_trigger_definition *trigger_definition =
				TAG_BLOCK_GET_ELEMENT(
					&weapon_definition->weapon.triggers,
					0,
					struct weapon_trigger_definition);
			real error = TEST_FLAG(
				trigger_definition->flags,
				_weapon_trigger_analog_rate_of_fire_bit)
				? weapon->weapon.primary_trigger
				: weapon->weapon.triggers[0].error;

			temporary_hud_draw_reticle(
				(1.0f - error) *
					trigger_definition->projectile_error_angle_lower_bound +
					error * trigger_definition->projectile_error_angle_upper_bound,
				global_real_argb_yellow);
		}
	}

	{
		rectangle2d bounds = render.camera.window_bounds;
		bounds.x0 += 100;
		draw_string_set_format(NONE, 0, 0);
		draw_string_set_color(global_real_argb_white);
		rasterizer_draw_string(&bounds, NULL, NULL, 0, temporary);
	}

	return;
}

void hud_draw_screen(
	void)
{
	long player_index = local_player_get_player_index(render.local_player_index);
	director_perspective perspective = director_get_perspective(render.local_player_index);

	rasterizer_hud_begin(); HALO2_HOOK_HUD_MENU();
	if (player_index != NONE HALO2(&& !(__extension__ ({ boolean halo3_mode_active(void); boolean halo3odst_mode_active(void); halo3_mode_active() || halo3odst_mode_active(); }) && __extension__ ({ int h3_theater_hud_draw(short); h3_theater_hud_draw(render.local_player_index); /* port: a Halo 3 film's Theater HUD, the watched player's (port/linux/game/halo2/h3_theater.c) */ }))))
	{
		struct player_datum *player = player_get(player_index);

		if ((!game_engine_running() || game_engine_display_team_indicators()) &&
			!cinematic_in_progress() HALO2(&& !__extension__ ({ extern int h3_hud_waypoints_players_drawn(void); h3_hud_waypoints_players_drawn(); /* port: a Halo 3 level's teammates have its own waypoints (h3_hud_waypoints.c) */ })))
		{
			hud_draw_players();
		}

		/* port: players' names above their heads, in multiplayer and network co-op */
#ifndef HALO_CONSOLE_NO_PLAYER_NAMES
		if ((game_engine_running() || network_coop_active()) && !cinematic_in_progress() HALO2(&& !__extension__ ({ extern int h3_hud_waypoints_players_drawn(void); h3_hud_waypoints_players_drawn(); })))
			hud_draw_player_names();
#endif
		/* port: who a dead network co-op player is watching */
		if (player->unit_index == NONE && coop_spectating() && !cinematic_in_progress())
			coop_spectate_draw(render.local_player_index);
		/* port: who a dead multiplayer player's camera follows */
		if (player->unit_index == NONE && game_engine_running() && !cinematic_in_progress())
			follow_camera_draw(render.local_player_index);
		/* port: the seconds left on a living player's powerups
		(display.powerup_timers, off by default) */
		if (player->unit_index != NONE && hud_scripted_globals->show_hud && !cinematic_in_progress())
			powerup_timers_draw(render.local_player_index);
		/* port: the network co-op vote to skip a cinematic */
		if (cinematic_in_progress())
			coop_skip_vote_draw(render.local_player_index);
#ifdef HALO_PORT_CHAT
		/* port: text chat's lines (port/linux/game/chat.c); in network co-op
		through cinematics too, so the players can talk over a cutscene (only
		a menu hides them there) */
		if (!cinematic_in_progress() || network_coop_active())
			chat_draw(render.local_player_index);
#endif
#ifndef HALO_CONSOLE_NO_FORGE
		/* port: Forge's monitor's HUD (port/common/modes/forge/game/forge.c) */
		if (!cinematic_in_progress())
		{
			extern void forge_draw(short local_player_index);

			forge_draw(render.local_player_index);
		}
#endif

		if (!game_time_get_paused() &&
			render.local_player_index == local_player_get_next(NONE))
		{
			motion_sensor_tick();
		}

		/* port: MCC's Blind skull, "HUD and weapon do not display onscreen" (mcc_skulls.c) */
		if (hud_scripted_globals->show_hud && !mcc_skull_active(MCC_SKULL_BLIND))
		{
			if (perspective != _director_perspective_neutral &&
				perspective != _director_perspective_scripted &&
				player->unit_index != NONE)
			{
				/* port: Stubbs's weapon HUDs are laid out his own way (the dam's
				track halted drawing one): his HUD is stubbs_player_hud_draw's
				(Stubbs mode only: port/common/modes/stubbs/game/stubbs_player.c) */
				if (!stubbs_mode_active() && !shadowrun_mode_hud_replaces_stock() &&
					!HALO2_HUD_DRAWN(render.local_player_index, player->unit_index))
					hud_render_weapon_interface(player);
				hud_show_action_response(player_index);
				hud_play_unit_sounds(player, hud_scripted_globals->show_hud);
				/* port: the Shadowrun prototype's 2005 HUD style draws its own
				in their place (port/common/modes/shadowrun/game/shadowrun_buy_menu.c) */
				if (!shadowrun_mode_hud_replaces_stock() && !HALO2_HUD_SHOWN())
					hud_render_unit_interface(player);
				hud_render_nav_points(render.local_player_index);
				if (!HALO2_HUD_SHOWN()) hud_render_damage_indicators(render.local_player_index);
			}
			else
			{
				hud_show_action_response(player_index);
				hud_play_unit_sounds(player, hud_scripted_globals->show_hud);
			}
		}
		else
		{
			hud_play_unit_sounds(player, FALSE);
		}
		/* port: Stubbs mode's HUD (port/common/modes/stubbs/game/stubbs_player.c) */
		if (stubbs_mode_active() && hud_scripted_globals->show_hud && player->unit_index != NONE &&
			!cinematic_in_progress())
		{
			stubbs_player_hud_draw(render.local_player_index, player->unit_index);
		}

		hud_messaging_update(render.local_player_index); HALO2({ extern void h2_script_text_draw(short local_player_index); extern void h3_hud_messages_draw(short local_player_index); h2_script_text_draw(render.local_player_index); h3_hud_messages_draw(render.local_player_index); /* port: a Halo 3 level's event lines (h3_hud_messages.c) */ })
		/* port: mods' Lua scripts' draw_text (port/linux/game/lua_chimera_text.c) */
		lua_scripting_draw_text(render.local_player_index);
	}

	rasterizer_hud_end();
	if (temporary_hud)
	{
		temporary_hud_draw();
	}

	return;
}

/* ---------- private code */
