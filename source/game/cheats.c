/*
CHEATS.C

symbols in this file:
00094C50 0020:
	_cheats_initialize (0000)
00094C70 0010:
	_cheats_dispose (0000)
00094C80 0010:
	_cheats_dispose_from_old_map (0000)
00094C90 00b0:
	_cheats_update (0000)
00094D40 0090:
	_cheats_load (0000)
00094DD0 0060:
	_cheat_active_camouflage_local_player (0000)
00094E30 0060:
	_cheat_player_index (0000)
00094E90 0010:
	_cheats_initialize_for_new_map (0000)
00094EA0 00b0:
	_cheat_teleport_to_camera (0000)
00094F50 0050:
	_cheat_active_camouflage (0000)
00094FA0 0150:
	_cheat_objects (0000)
000950F0 00d0:
	_cheat_all_weapons (0000)
000951C0 0050:
	_cheat_all_powerups (0000)
00095210 0050:
	_cheat_all_vehicles (0000)
0025AC64 003b:
	??_C@_0DL@LCJIJOPI@Cannot?5execute?5cheats?5attached?5t@ (0000)
0025ACA0 0005:
	??_C@_04JNJDPIIA@?$AN?6?7?$DL?$AA@ (0000)
0025ACA8 000e:
	??_C@_0O@KAFNGCBO@d?3?2cheats?4txt?$AA@ (0000)
0025ACB8 003a:
	??_C@_0DK@OACLODJP@Camera?5is?5outside?5BSP?4?4?4?5cannot?5@ (0000)
0025ACF4 001d:
	??_C@_0BN@DPPGFJCA@c?3?2halo?2SOURCE?2game?2cheats?4c?$AA@ (0000)
0025AD14 0004:
	__real@3ec90fdb (0000)
0043D808 0c81:
	_cheat_strings (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "cheats.h"
#include "cache/cache_files.h"
#include "camera/director.h"
#include "camera/observer.h"
#include "game/game.h" /* port: game_connection, cheat_objects */
#include "game/game_globals.h"
#include "game/players.h"
#include "hs/hs.h"
#include "input/input.h"
#include "interface/terminal.h"
#include "items/weapon_definitions.h"
#include "main/console.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h" /* port: cheats_refused_on_map */
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "spv3_mode.h" /* port: port/common/modes/spv3/game/spv3_mode.c */
#include "map_kind.h" /* port: cheats_refused_on_map */
#ifdef HALO_64BIT
#include "cseries/errors.h"
#endif

/* ---------- constants */

enum
{
	MAXIMUM_CHEATS = NUMBER_OF_GAMEPAD_BUTTONS,
	MAXIMUM_CHEAT_LENGTH = 200
};

#define CHEATS_FILENAME "d:\\cheats.txt"

/* ---------- macros */

#define TAG_BLOCK_TRY_AND_GET_ELEMENT(block_address, index, type) \
	((block_address)->count ? TAG_BLOCK_GET_ELEMENT((block_address), (index), type) : NULL)

/* ---------- structures */

/* ---------- prototypes */

/* ---------- globals */

static char cheat_strings[MAXIMUM_CHEATS][MAXIMUM_CHEAT_LENGTH] = {0};
/* January emits this otherwise unreferenced byte after cheat_strings.
 * Its original name and purpose are unknown; the name is descriptive only. */
static boolean cheats_unused_flag = FALSE;

/* ---------- code */

void cheats_initialize(
	void)
{
	csmemset(cheat_strings, 0, sizeof(cheat_strings));

	return;
}

void cheats_dispose(
	void)
{
	return;
}

void cheats_dispose_from_old_map(
	void)
{
	return;
}

/* network_game_globals.c's */
boolean network_game_distributed_client(void);
boolean network_game_host_cheats_refused(void);
/* bipeds.c's, player_control.c's */
extern boolean rider_ejection;
extern boolean player_autoaim_flag;
extern boolean player_magnetism_flag;
/* game_time.c's */
boolean game_time_reset_speed(void);
/* network_game_globals.c's, port_config.c's, delta_peer_game.c's */
struct network_game_server *global_network_game_server_get(void);
long config_integer(const char *name);
#ifdef HALO_GAME_BROWSER
int delta_peer_game_hosting_xbox(void);
#endif

/* port: the objects a network game's host made from its console (its
cheats, its object_create), this game: past network.host_console_objects
(32 unless set; 8 while an original Xbox machine plays, whose object array
is the PC's eighth) the next is refused, and none is kept at an index past
the Xbox's own half (1,024: one there takes the place of the console's own
objects, port/linux/game/network_objects.c). A map's own scripts are not
counted: the objects they make by name are the map's, one each at most */
enum
{
	CONSOLE_OBJECTS_DEFAULT = 32,
	CONSOLE_OBJECTS_WITH_XBOX = 8,
	CONSOLE_OBJECTS_XBOX_INDEX_LIMIT = 1024
};

static long cheats_console_objects_made = 0;
static boolean cheats_console_objects_refusal_logged = FALSE;

/* whether the quota counts this object: the host of a network game, a
command typed or a cheat button's (terminal_command_running) */
static boolean cheats_console_objects_counted(
	void)
{
	return terminal_command_running && global_network_game_server_get() != NULL &&
		!network_game_distributed_client();
}

static boolean cheats_console_objects_xbox(
	void)
{
#ifdef HALO_GAME_BROWSER
	return delta_peer_game_hosting_xbox() != 0;
#else
	return FALSE;
#endif
}

static void cheats_console_objects_refused(
	char const *why)
{
	if (!cheats_console_objects_refusal_logged)
	{
		error(_error_log, "the host's console: objects refused (%s; %ld made this game)", why,
			cheats_console_objects_made);
		cheats_console_objects_refusal_logged = TRUE;
	}
	console_warning("no more objects from the console this game (%s)", why);
}

boolean cheats_console_object_allowed(
	void)
{
	long limit;

	if (!cheats_console_objects_counted())
		return TRUE;
	limit = config_integer("network.host_console_objects");
	if (limit < 0)
		limit = CONSOLE_OBJECTS_DEFAULT;
	if (limit > 0 && cheats_console_objects_xbox() && limit > CONSOLE_OBJECTS_WITH_XBOX)
		limit = CONSOLE_OBJECTS_WITH_XBOX;
	if (limit > 0 && cheats_console_objects_made >= limit)
	{
		cheats_console_objects_refused("network.host_console_objects");
		return FALSE;
	}
	return TRUE;
}

boolean cheats_console_object_made(
	long object_index)
{
	if (object_index == NONE || !cheats_console_objects_counted())
		return TRUE;
	if (cheats_console_objects_xbox() &&
		DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index) >= CONSOLE_OBJECTS_XBOX_INDEX_LIMIT)
	{
		object_delete(object_index);
		cheats_console_objects_refused("an original Xbox plays, and the game has many objects");
		return FALSE;
	}
	cheats_console_objects_made++;
	return TRUE;
}

/* port: what the map's own scripts set rider_ejection to (TRUE until they
set it, and again with each new map). A client in another's game keeps it,
as Halo PC's clients do, which run the map's scripts too: a map that turns
ejection off (Coldsnap's settings script) would otherwise have its clients
throw their players out of an overturned vehicle the host keeps them in
(cheats_network_client_enforce) */
static boolean cheats_map_rider_ejection = TRUE;

void cheats_map_set_rider_ejection(
	boolean value)
{
	cheats_map_rider_ejection = value;

	return;
}

/* port: the same for player_autoaim and player_magnetism, which a map's
scripts may turn off for its own games: a client kept forcing them back on */
static boolean cheats_map_player_autoaim = TRUE;
static boolean cheats_map_player_magnetism = TRUE;

void cheats_map_set_player_autoaim(
	boolean value)
{
	cheats_map_player_autoaim = value;

	return;
}

void cheats_map_set_player_magnetism(
	boolean value)
{
	cheats_map_player_magnetism = value;

	return;
}

/* port: what the machine draws of the world put back as it draws it for
everyone: nothing seen through walls (wireframe, a drawing mode, the
environment or its parts left out), past fog, or under grass and water;
whether any was other */
static boolean cheats_network_client_rasterizer_enforce(
	void)
{
	boolean changed = FALSE;
	boolean *environment_part;

	if (rasterizer_debug_options.wireframe_enabled || rasterizer_debug_options.drawing_mode != 0 ||
		!rasterizer_debug_options.draw_water || !rasterizer_debug_options.draw_detail_objects ||
		!rasterizer_debug_options.draw_lens_flares || !rasterizer_debug_options.fog_atmospheric_enabled ||
		!rasterizer_debug_options.fog_planar_enabled)
	{
		changed = TRUE;
	}
	rasterizer_debug_options.wireframe_enabled = FALSE;
	rasterizer_debug_options.drawing_mode = 0;
	rasterizer_debug_options.draw_water = TRUE;
	rasterizer_debug_options.draw_detail_objects = TRUE;
	rasterizer_debug_options.draw_lens_flares = TRUE;
	rasterizer_debug_options.fog_atmospheric_enabled = TRUE;
	rasterizer_debug_options.fog_planar_enabled = TRUE;
	/* (the environment and its parts, lightmaps to screen fog, all drawn,
	as rasterizer_frame_begin leaves them from its switch: 2, given) */
	for (environment_part = &rasterizer_debug_options.draw_environment_lightmaps;
		environment_part <= &rasterizer_debug_options.draw_environment_fog_screen;
		environment_part++)
	{
		if (!*environment_part)
			changed = TRUE;
		*environment_part = TRUE;
	}
	if (rasterizer_debug_options.draw_environment != 2)
		changed = TRUE;
	rasterizer_debug_options.draw_environment = 2;

	return changed;
}

/* port: a client in another's game plays by the host's rules: none of its
own cheats, its own game speed or its own changes to how players play, nor
what its drawing shows it that others' does not, set before it joined too
(after, hs_compile_and_evaluate refuses them); each frame and each tick. So
does the host of a public internet game with others in it, unless
network.host_cheats is on (network_game_host_cheats_refused): its cheats
set before (init.txt, a game alone) are put back as the first player
joins */
void cheats_network_client_enforce(
	void)
{
	static struct cheat_globals const none = { 0 };
	boolean changed;
	boolean host = FALSE;

	if (!network_game_distributed_client())
	{
		if (!network_game_host_cheats_refused())
			return;
		host = TRUE;
	}
	changed = csmemcmp(&cheat, &none, sizeof(cheat)) != 0 || rider_ejection != cheats_map_rider_ejection ||
		player_autoaim_flag != cheats_map_player_autoaim || player_magnetism_flag != cheats_map_player_magnetism;
	csmemset(&cheat, 0, sizeof(cheat));
	rider_ejection = cheats_map_rider_ejection;
	player_autoaim_flag = cheats_map_player_autoaim;
	player_magnetism_flag = cheats_map_player_magnetism;
	changed |= game_time_reset_speed();
	changed |= cheats_network_client_rasterizer_enforce();
	if (changed && host)
	{
		console_warning("hosting a public game with other players: cheats, game speed and drawing put back "
			"(network.host_cheats = true allows them, and Online Games shows it)");
		error(_error_log, "hosting a public game with other players: cheats, game speed and drawing put back");
	}
	else if (changed)
	{
		console_warning("playing in another's game: its host's rules (cheats, game speed and drawing put back)");
		error(_error_log, "playing in another's game: cheats, game speed and drawing put back to the host's");
	}

	return;
}

/* port: SPV3's maps take no cheats (Masterz1337, SPV3's lead: they break
its scripts and the game's state). SPV3 mode, or an OpenSauce campaign level
played outside it; never a stock map. The map's own scripts keep theirs:
only what a player types, binds or set before is refused */
boolean cheats_refused_on_map(
	void)
{
	struct scenario *scenario;

	if (spv3_mode_active() || map_kind_is(MAP_KIND_SPV3))
		return TRUE;
	if (!map_kind_is(MAP_KIND_OPENSAUCE))
		return FALSE;
	scenario = global_scenario_try_and_get();
	return scenario && scenario->type == _scenario_type_solo;
}

void cheats_update(
	void)
{
	cheats_network_client_enforce();
	if (cheat.controller_enabled && !cheats_refused_on_map())
	{
		short local_player_index;

		for (local_player_index = local_player_get_next(NONE);
			local_player_index!=NONE;
			local_player_index = local_player_get_next(local_player_index))
		{
			struct gamepad_state const *gamepad = input_get_gamepad_state(local_player_index);

			if (gamepad && gamepad->buttons[_gamepad_binary_button_back]>0)
			{
				short button_index;

				for (button_index = 0; button_index<MAXIMUM_CHEATS; button_index++)
				{
					if (cheat_strings[button_index][0] && gamepad->buttons[button_index]>0)
					{
						director_inhibit_input(local_player_index);

						if (gamepad->buttons[button_index]==1)
						{
							console_printf(FALSE, "%s", cheat_strings[button_index]); /* port: never a format */
							if (!hs_compile_and_evaluate(cheat_strings[button_index]))
								cheat_strings[button_index][0] = 0;
						}
					}
				}
			}
		}
	}

	return;
}

void cheats_load(
	void)
{
	FILE *file = fopen(CHEATS_FILENAME, "r");

	if (file)
	{
		short cheat_index;

		for (cheat_index = 0; cheat_index<MAXIMUM_CHEATS; cheat_index++)
		{
			if (!fgets(cheat_strings[cheat_index], MAXIMUM_CHEAT_LENGTH-1, file))
				break;

			csstrtok(cheat_strings[cheat_index], "\r\n\t;");

			if ((cheat_index==_gamepad_binary_button_back || cheat_index==_gamepad_binary_button_start)
				&& cheat_strings[cheat_index][0])
			{
				cheat_strings[cheat_index][0] = 0;
				error(2, "Cannot execute cheats attached to the back or start button");
			}
		}

		fclose(file);
	}

	return;
}

void cheat_active_camouflage_local_player(
	short local_player_index)
{
	if (local_player_index>=0 && local_player_index<MAXIMUM_LOCAL_PLAYERS)
	{
		long player_index = local_player_get_player_index(local_player_index);

		if (player_index!=NONE)
		{
			struct player_datum *player = player_get(player_index);
			struct unit_datum *unit = unit_get(player->unit_index);

			unit->unit.active_camouflage = 1.0f;
			if (TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit))
				unit->unit.flags |= FLAG(_unit_super_camouflaged_bit);
			unit->unit.flags |= FLAG(_unit_active_camouflaged_bit);
		}
	}

	return;
}

static long cheat_player_index(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long player_index = NONE;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator))!=NULL)
	{
		if (player->unit_index!=NONE)
		{
			player_index = iterator.datum_index;
			break;
		}
	}

	return player_index;
}

void cheats_initialize_for_new_map(
	void)
{
	static struct cheat_globals const none = { 0 };

	/* port: cheats set before (init.txt, another map) are off on SPV3's
	maps, before its scripts run */
	if (cheats_refused_on_map() && csmemcmp(&cheat, &none, sizeof(cheat)) != 0)
	{
		csmemset(&cheat, 0, sizeof(cheat));
		console_warning(CHEATS_REFUSED_ON_MAP_TEXT);
		error(_error_log, "cheats: set before this map, turned off (an SPV3 map)");
	}
	/* port: (the new map's scripts set their own) */
	cheats_map_rider_ejection = TRUE;
	cheats_map_player_autoaim = TRUE;
	cheats_map_player_magnetism = TRUE;
	/* port: (each game's console objects counted anew) */
	cheats_console_objects_made = 0;
	cheats_console_objects_refusal_logged = FALSE;
	cheats_load();

	return;
}

void cheat_teleport_to_camera(
	void)
{
	long player_index = cheat_player_index();

	if (player_index!=NONE)
	{
		struct player_datum *player = player_get(player_index);

		if (player->local_player_index!=NONE)
		{
			struct observer_result const *result = observer_get_camera(player->local_player_index);

			match_assert("c:\\halo\\SOURCE\\game\\cheats.c", 256, result);

			if (result->location.cluster_index!=NONE)
			{
				long object_index = unit_get(player->unit_index)->object.parent_object_index;

				if (object_index==NONE)
					object_index = player->unit_index;

				object_set_position(object_index, &result->position, NULL, NULL);
			}
			else
			{
				terminal_printf(global_real_argb_orange, "Camera is outside BSP... cannot initiate teleportation...");
			}
		}
	}

	return;
}

void cheat_active_camouflage(
	void)
{
	long player_index = cheat_player_index();

	if (player_index!=NONE)
	{
		struct player_datum *player = player_get(player_index);
		struct unit_datum *unit = unit_get(player->unit_index);

		unit->unit.active_camouflage = 1.0f;
		if (TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit))
			unit->unit.flags |= FLAG(_unit_super_camouflaged_bit);
		unit->unit.flags |= FLAG(_unit_active_camouflaged_bit);
	}

	return;
}

static void cheat_objects(
	struct tag_reference *references,
	short reference_count)
{
	long player_index = cheat_player_index();

	if (player_index!=NONE)
	{
		struct player_datum *player = player_get(player_index);
		struct unit_datum *unit = unit_get(player->unit_index);
		real_point3d origin;
		real_vector3d forward, up;
		short reference_index;

		object_get_origin(player->unit_index, &origin);
		object_get_orientation(player->unit_index, &forward, &up);

		for (reference_index = 0; reference_index<reference_count; reference_index++)
		{
			if (references[reference_index].index!=NONE)
			{
				struct object_placement_data data;
				real angle_separation = CEILING(2*_pi/reference_count, _pi/8);
				real angle = arctangent(forward.i, forward.j)+
					(reference_index-reference_count/2)*angle_separation;

				/* port: a network game's host makes no flag or ball (a weapon
				that must be readied): those belong to the game engine, and
				clients refuse one it does not own. Found in chester's GulchCE. */
				if (game_connection() == _game_connection_network_server &&
					object_definition_get(references[reference_index].index)->object.type == _object_type_weapon &&
					TEST_FLAG(weapon_definition_get(references[reference_index].index)->weapon.flags,
						_weapon_must_be_readied_bit))
				{
					continue;
				}

				object_placement_data_new(&data, references[reference_index].index, NONE);

				data.position.x = cosine(angle)*1.5f+origin.x;
				data.position.y = sine(angle)*1.5f+origin.y;
				data.position.z = origin.z+0.8f;
				data.forward = forward;
				data.up = up;

				/* port: a network game's host, no more than its quota */
				if (!cheats_console_object_allowed())
					break;
				cheats_console_object_made(object_new(&data));
			}
		}
	}

	return;
}

/* port: a block's references (the map's count and address): none from a
block with no count or no address, and no more than a short counts (the
count was cast to one, and wrapped) */
static void cheat_objects_from_block(
	struct tag_block const *block)
{
	if (block->count > 0 && block->address)
	{
		cheat_objects(
			XBOX_POINTER(struct tag_reference, block->address),
			(short)MIN(block->count, SHORT_MAX));
	}

	return;
}

/* port: SPV3's maps list no weapons in their globals, so the cheat takes their
first weapon tags, and SPV3 puts a trap for it among them: a weapon that blows
up as it is made, with an explosion 900 units across that kills the player and
throws the body out of the world. The console refuses the cheat on SPV3's
maps now (cheats_refused_on_map); should it run anyway, it is handed out as
on Halo PC (the dead camera copes: dead_camera.c), and SPV3 mode logs it. */
static boolean cheat_weapon_is_spv3_trap(
	long tag_index)
{
	struct item_definition const *definition;
	char const *effect_name;

	if (!spv3_mode_active())
		return FALSE;
	definition = item_definition_get(tag_index);
	if (definition->item.detonation_effect.index == NONE)
		return FALSE;
	effect_name = tag_get_name(definition->item.detonation_effect.index);

	return effect_name && !csstrcmp(effect_name, "cmt\\globals\\spv3\\cheat_all_weapons\\crash");
}

void cheat_all_weapons(
	void)
{
	struct game_globals *globals = scenario_get_game_globals();

	if (TAG_BLOCK_TRY_AND_GET_ELEMENT(&globals->weapon_list, 0, struct tag_reference))
	{
		cheat_objects_from_block(&globals->weapon_list);
	}
	else
	{
		struct tag_reference references[MAXIMUM_CHEATS];
		struct tag_iterator iterator;
		long tag_index;
		short reference_count = 0;

		tag_iterator_new(&iterator, WEAPON_DEFINITION_TAG);
		for (tag_index = tag_iterator_next(&iterator);
			tag_index!=NONE && reference_count<NUMBEROF(references);
			tag_index = tag_iterator_next(&iterator))
		{
			if (cheat_weapon_is_spv3_trap(tag_index))
				spv3_mode_log("cheat_all_weapons: SPV3's trap for the cheat fires (%s explodes as it is made)", tag_get_name(tag_index));
			references[reference_count].index = tag_index;
			reference_count++;
		}

		cheat_objects(references, reference_count);
	}

	return;
}

void cheat_all_powerups(
	void)
{
	struct game_globals *globals = scenario_get_game_globals();

	cheat_objects_from_block(&globals->cheat_powerups);

	return;
}

void cheat_all_vehicles(
	void)
{
	struct game_globals *globals = scenario_get_game_globals();

	/* port: a block with an address, too */
	if (globals->multiplayer_information.count > 0 && globals->multiplayer_information.address)
	{
		cheat_objects_from_block(
			&TAG_BLOCK_GET_ELEMENT(&globals->multiplayer_information, 0,
				struct game_globals_multiplayer_information)->vehicles);
	}

	return;
}

#ifdef HALO_CUSTOM_EDITION
/* port: Halo PC's cheat_spawn_warthog (haloce.exe 1.0.10): the first of the
vehicles cheat_all_vehicles drops (the globals' multiplayer information's)
whose tag's name has "warthog" in it, dropped by the player; none when the
list has none */
void cheat_spawn_warthog(
	void)
{
	struct game_globals *globals = scenario_get_game_globals();
	struct tag_block const *vehicles;
	long index;

	if (globals->multiplayer_information.count <= 0 || !globals->multiplayer_information.address)
		return;
	vehicles = &TAG_BLOCK_GET_ELEMENT(&globals->multiplayer_information, 0,
		struct game_globals_multiplayer_information)->vehicles;
	if (vehicles->count <= 0 || !vehicles->address)
		return;
	for (index = 0; index < vehicles->count; index++)
	{
		struct tag_reference *reference = XBOX_POINTER(struct tag_reference, vehicles->address) + index;
		char const *name = reference->index != NONE ? tag_get_name(reference->index) : NULL;

		if (name && strstr(name, "warthog"))
		{
			cheat_objects(reference, 1);
			break;
		}
	}

	return;
}
#endif
