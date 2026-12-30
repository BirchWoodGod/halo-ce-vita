/*
SERVER_COMBAT.C

The dedicated server's combat log and suspicion flags, the game's side
(server_combat.h). Each player is looked at each frame (who they are: their
name, machine, client and hardware id, and their address for the private
log; and where they aim); each trigger pull, each hit on a player and each
kill comes from Delta Stats' hooks (game_events.c), whether Delta Stats
records or not. What it reads of the game it never changes: the units, the
weapons' and damage's tags, the server's own records of machines.

A suspicion flag (combat_log.c) is written to combat.log and to
cheaters.txt (network_distributed.c's file, an address there as a keyed
hash), and its action done here: none unless the rule's action is set, a
kick as sv_kick's, a ban as sv_ban's (bans.txt, with the hardware id). Never
a bot of a server module's, never anything on the wire.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_GAME_BROWSER) && defined(HALO_SERVER)

#include "cseries.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_game_protocol.h"
#include "networking/network_server_manager.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "objects/damage_resistances.h"
#include "physics/collision_model_definitions.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "units/units.h"
#include "tag_files/tag_files.h"
#include "host_evidence.h"
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/server_matchmaking.h"
#include "../../../linux/host/server_admin.h"
#include "../../../linux/host/server_config.h"
#include "../../../linux/host/server_moderation.h"
#include "../../../linux/src/port_folders.h"
#include "../../../linux/host/combat_log.h"
#include "../../../linux/host/combat_log_file.h"
#include "../../../linux/host/server_combat.h"

/* (cseries_windows.c's: the game's clock, in milliseconds) */
unsigned long system_milliseconds(void);

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* the platform layer's */
void platform_log(char const *format, ...);
const char *platform_folder(enum port_folder folder);
/* cache_files.c's */
boolean tag_index_is_group(long tag_index, long group_tag);
/* Delta Peer's (port/linux/src/delta_peer_game.c): whether a machine speaks
Delta with this host (1), not (0), not known yet (-1) */
int delta_peer_game_machine_session(int machine_index);
/* network_damage.c's: whether the damage being dealt is a client's report */
boolean network_damage_dealing_report(void);
/* network_distributed.c's: a machine's address as text (no port), for the
private log; a suspect's line in cheaters.txt; and the host's bans */
void network_distributed_machine_address(long machine_index, char *text, long size);
void network_distributed_address_text(unsigned long address, char *text, long size);
void network_distributed_note_suspect(long machine_index, char const *names, char const *reason);
void network_distributed_ban_until(long machine_index, unsigned long address, char const *names, char const *reason,
	unsigned long until);
/* server_ce.c's: Custom Edition players, the server machine's own */
boolean server_ce_player(long machine_index, long controller_index, unsigned long *address);
boolean server_ce_kick(long machine_index, long controller_index, unsigned long *address);
#ifdef HALO_COMBAT_FORGE
/* (the test module's, tools/tests/combat_forge: a bot it plays as a cheater,
looked at as a player's machine) */
int combat_forge_machine_is_cheater(long machine_index);
void combat_forge_frame(void);
#endif
/* (game_events.c: a flag in the game's events) */
void game_events_flag(long player_index, char const *kind, char const *detail, short severity);

/* ---------- constants */

enum
{
	/* who each player is, looked at again this often (frames) */
	IDENTITY_FRAMES = 30,
	/* the server's refusals of each machine, looked at this often */
	REFUSALS_MILLISECONDS = 1000,
	/* a weapon's tags read once a game (a power of two) */
	WEAPON_CACHE_SIZE = 128,
	/* an action that could not be done (the machine still joining): tried
	again this long after */
	ACTION_RETRY_MILLISECONDS = 1000,
	/* a machine none of whose players was seen this long is another's when
	one is again (seconds) */
	MACHINE_GONE_SECONDS = 300,
	/* HALO_COMBAT_LOG_TIMING's report, this often (ticks) */
	TIMING_REPORT_TICKS = 3 * 60 * 30,
};

#define COMBAT_ACTOR "combat flags"
#define DEGREES_PER_RADIAN 57.29577951308232

/* ---------- structures */

struct weapon_entry
{
	long definition_index;
	struct combat_log_weapon weapon;
};

/* ---------- globals */

static struct
{
	boolean configured;
	boolean enabled;
	int keep_days;
	/* the game being logged (a game in progress hosted), by the game's
	time going on */
	boolean in_game;
	long last_tick;
	long frames;
	/* each slot: the player it is (datum index), their unit (a new one is a
	new life), and their machine */
	struct
	{
		long player_index;
		long unit_index;
		long machine_index;
		long controller_index;
		/* who they were when last seen */
		struct combat_log_player who;
		/* the killer's aim as their killing blow landed, this tick */
		float aim_error;
		long aim_error_tick;
		/* their last shot's hit on a player: its tick, damage and the
		object it hit's outermost parent (one impact on a vehicle hits each
		rider: one hit) */
		long impact_tick;
		long impact_definition_index;
		long impact_parent_index;
		/* an action to do: what (combat_log_action, none for none), why,
		and when to try again */
		int action;
		int rule;
		char evidence[COMBAT_LOG_EVIDENCE_SIZE];
		unsigned long action_time;
	} slots[COMBAT_LOG_SLOTS];
	/* each machine: who is on it this server's run (its id, from its join),
	as last seen, and when (the wall clock) */
	struct
	{
		boolean joined;
		long long seen;
		struct combat_log_player who;
	} machines[HOST_EVIDENCE_MACHINES];
	long long session;
	long joins;
	/* each machine's refusals counted when last looked at */
	unsigned long refusals[HOST_EVIDENCE_MACHINES][NUMBER_OF_HOST_EVIDENCE_KINDS];
	unsigned long refusals_time;
	struct weapon_entry weapons[WEAPON_CACHE_SIZE];
	/* the time the hooks took (HALO_COMBAT_LOG_TIMING), microseconds, and the
	ticks it was over */
	boolean timing;
	double timed_microseconds;
	long timed_ticks;
	long timed_lines;
	long timed_start_tick;
} server_combat;

/* ---------- private code */

static double processor_microseconds(
	void)
{
	return (double)clock() * (1000000.0 / (double)CLOCKS_PER_SEC);
}

static void sink(
	void *context,
	char const *line,
	int length)
{
	(void)context;
	server_combat.timed_lines++;
	combat_log_file_write(line, length);
}

static void suspect_found(
	void *context,
	struct combat_log_suspect const *suspect);

static void configure_defaults(
	void)
{
	/* (a server that has not read its settings yet: waiting for its first-run
	setup) */
	if (!server_combat.configured)
	{
		static struct server_settings settings;

		if (!server_admin_read_settings(&settings))
			csmemset(&settings, 0, sizeof(settings));
		dedicated_server_combat_settings(&settings);
	}
}

static long slot_of_player(
	long player_index)
{
	long absolute;

	if (player_index == NONE)
		return NONE;
	absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (absolute < 0 || absolute >= COMBAT_LOG_SLOTS || !player_data || !datum_try_and_get(player_data, player_index))
		return NONE;
	return absolute;
}

/* the player whose object it is (their unit, its vehicle's driver), NONE */
static long player_of_object(
	long object_index)
{
	struct unit_datum *unit = object_index != NONE ? unit_try_and_get(object_index) : NULL;

	if (!unit)
		return NONE;
	if (unit->unit.player_index != NONE)
		return unit->unit.player_index;
	/* (a vehicle: its gun's, the gunner's, else its driver's; a Warthog's
	gun fires as the vehicle, and its gunner deals the hits) */
	if (unit->unit.gunner_object_index != NONE)
	{
		struct unit_datum *gunner = unit_try_and_get(unit->unit.gunner_object_index);

		if (gunner && gunner->unit.player_index != NONE)
			return gunner->unit.player_index;
	}
	if (unit->unit.driver_object_index != NONE)
	{
		struct unit_datum *driver = unit_try_and_get(unit->unit.driver_object_index);

		if (driver)
			return driver->unit.player_index;
	}
	return NONE;
}

static void player_name(
	struct player_datum const *player,
	char *text,
	long size)
{
	long index;

	for (index = 0; index < (long)NUMBEROF(player->name) && player->name[index] && index < size - 1; index++)
		text[index] = player_name_character_ascii(player->name[index]);
	text[index] = 0;
}

/* what a machine is */
static int client_of(
	long machine_index,
	long controller_index,
	unsigned long *ce_address)
{
	int session;

#ifdef HALO_COMBAT_FORGE
	if (combat_forge_machine_is_cheater(machine_index))
		return _combat_log_client_legacy;
#endif
	if (SERVER_BOTS_ELSE(server_bots_machine_is_bot(machine_index), 0))
		return _combat_log_client_bot;
	if (server_ce_player(machine_index, controller_index, ce_address))
		return _combat_log_client_custom_edition;
	if (network_game_server_port_machine_is_virtual(machine_index))
		return _combat_log_client_bot;
	session = delta_peer_game_machine_session((int)machine_index);
	return session > 0 ? _combat_log_client_delta : session == 0 ? _combat_log_client_legacy :
		_combat_log_client_unknown;
}

static void identity(
	struct player_datum const *player,
	struct combat_log_player *out)
{
	long machine_index = player->network_player_data.machine_index;
	long controller_index = player->network_player_data.controller_index;
	unsigned long ce_address = 0;
	char const *hardware_id = network_game_server_machine_hardware_id(machine_index);

	csmemset(out, 0, sizeof(*out));
	player_name(player, out->name, sizeof(out->name));
	out->machine = (int)machine_index;
	out->team = (int)player->team_index;
	out->client = client_of(machine_index, controller_index, &ce_address);
	if (hardware_id && hardware_id[0])
		snprintf(out->hardware_id, sizeof(out->hardware_id), "%s", hardware_id);
	if (out->client == _combat_log_client_custom_edition)
	{
		if (ce_address)
			network_distributed_address_text(ce_address, out->address, sizeof(out->address));
	}
	else if (out->client != _combat_log_client_bot)
	{
		network_distributed_machine_address(machine_index, out->address, sizeof(out->address));
	}
	if (!strcmp(out->address, "unknown"))
		out->address[0] = 0;
	/* (a donated server's combat log keeps it masked) */
	server_matchmaking_mask_address(out->address);
}

/* a machine's player (in a slot), as the machine's join or rename: its id
on who */
static void machine_seen(
	long slot,
	struct combat_log_player *who)
{
	long long now = (long long)time(NULL);
	long machine = who->machine;

	if (machine < 0 || machine >= HOST_EVIDENCE_MACHINES)
		return;
	if (!server_combat.session)
		server_combat.session = now;
	/* (a new machine: none here, another's address or hardware id, or none
	seen of it in five minutes) */
	if (!server_combat.machines[machine].joined || now - server_combat.machines[machine].seen > MACHINE_GONE_SECONDS ||
		strcmp(server_combat.machines[machine].who.address, who->address) ||
		(server_combat.machines[machine].who.hardware_id[0] && who->hardware_id[0] &&
			strcmp(server_combat.machines[machine].who.hardware_id, who->hardware_id)))
	{
		snprintf(who->id, sizeof(who->id), "%llx-%ld", server_combat.session, ++server_combat.joins);
		server_combat.machines[machine].joined = TRUE;
		server_combat.machines[machine].who = *who;
		combat_log_player_seen((int)slot, who, FALSE);
		combat_log_join((int)slot, who);
	}
	else
	{
		snprintf(who->id, sizeof(who->id), "%s", server_combat.machines[machine].who.id);
		if (strcmp(server_combat.machines[machine].who.name, who->name))
		{
			char old_name[COMBAT_LOG_NAME_SIZE];

			snprintf(old_name, sizeof(old_name), "%s", server_combat.machines[machine].who.name);
			combat_log_player_seen((int)slot, who, FALSE);
			combat_log_rename((int)slot, who, old_name);
		}
		server_combat.machines[machine].who = *who;
	}
	server_combat.machines[machine].seen = now;
}

/* a machine's refusals this game (host_evidence.h), as an "evidence" line */
static void machine_evidence(
	long slot,
	long machine,
	char const *why)
{
	char const *names[NUMBER_OF_HOST_EVIDENCE_KINDS];
	unsigned long counts[NUMBER_OF_HOST_EVIDENCE_KINDS];
	int kind;

	if (machine < 0 || machine >= HOST_EVIDENCE_MACHINES || !host_evidence_total(machine))
		return;
	for (kind = 0; kind < NUMBER_OF_HOST_EVIDENCE_KINDS; kind++)
	{
		names[kind] = host_evidence_kind_name(kind);
		counts[kind] = host_evidence_count(machine, (enum host_evidence_kind)kind);
	}
	combat_log_evidence((int)slot, (int)machine, why, NUMBER_OF_HOST_EVIDENCE_KINDS, names, counts);
}

/* a weapon as its tags have it: its fastest trigger's pulls a second
(none set is no limit but the tick's, weapon_trigger_can_fire_again: a
pull a tick, or every other for a latched trigger), the most projectiles
a pull makes, and the farthest its projectiles go (none for a guided one,
or one without a range) */
static void weapon_from_tags(
	long definition_index,
	struct combat_log_weapon *out)
{
	struct weapon_definition *weapon;
	short trigger_index;
	boolean unbounded = FALSE;

	csmemset(out, 0, sizeof(*out));
	out->id = definition_index;
	out->range = -1.0f;
	snprintf(out->name, sizeof(out->name), "%s", tag_get_name(definition_index));
	if (!tag_index_is_group(definition_index, WEAPON_DEFINITION_TAG))
		return;
	weapon = weapon_definition_get(definition_index);
	for (trigger_index = 0; trigger_index < weapon->weapon.triggers.count; trigger_index++)
	{
		struct weapon_trigger_definition *trigger = TAG_BLOCK_GET_ELEMENT(
			&weapon->weapon.triggers, trigger_index, struct weapon_trigger_definition);
		real rate = MAX(trigger->initial_rate_of_fire, trigger->final_rate_of_fire);

		if (rate <= 0.0001f)
			rate = TEST_FLAG(trigger->flags, _weapon_trigger_latched_bit) ? TICKS_PER_SECOND / 2.0f : (real)TICKS_PER_SECOND;
		out->rate = MAX(out->rate, rate);
		out->projectiles = MAX(out->projectiles, MAX(trigger->projectiles_per_shot, 1));
		if (trigger->projectile.index != NONE && tag_index_is_group(trigger->projectile.index, PROJECTILE_DEFINITION_TAG))
		{
			struct projectile_definition *projectile = projectile_definition_get(trigger->projectile.index);

			if (projectile->projectile.maximum_range > 0.0f && projectile->projectile.guided_angular_velocity <= 0.0f)
				out->range = MAX(out->range, projectile->projectile.maximum_range);
			else
				unbounded = TRUE;
		}
	}
	if (unbounded)
		out->range = -1.0f;
}

static struct combat_log_weapon const *weapon_get(
	long definition_index)
{
	unsigned long hash = ((unsigned long)definition_index * 2654435761u) & (WEAPON_CACHE_SIZE - 1);
	short probe;

	for (probe = 0; probe < WEAPON_CACHE_SIZE; probe++)
	{
		struct weapon_entry *entry = &server_combat.weapons[(hash + probe) & (WEAPON_CACHE_SIZE - 1)];

		if (entry->definition_index == definition_index)
			return &entry->weapon;
		if (entry->definition_index == NONE)
		{
			entry->definition_index = definition_index;
			weapon_from_tags(definition_index, &entry->weapon);
			return &entry->weapon;
		}
	}
	return NULL;
}

static void forget_weapons(
	void)
{
	long index;

	for (index = 0; index < WEAPON_CACHE_SIZE; index++)
		server_combat.weapons[index].definition_index = NONE;
}

/* the game's damage categories (damage.c's _damage_category_*) as kinds;
melee by its tag's name too, as Delta Stats has it */
static int kind_of(
	short category,
	long definition_index)
{
	static unsigned char const kinds[] = {
		_combat_log_kind_other, _combat_log_kind_fall, _combat_log_kind_bullet, _combat_log_kind_grenade,
		_combat_log_kind_explosion, _combat_log_kind_bullet, _combat_log_kind_melee, _combat_log_kind_projectile,
		_combat_log_kind_bullet, _combat_log_kind_vehicle, _combat_log_kind_projectile, _combat_log_kind_projectile,
		_combat_log_kind_bullet,
	};
	int kind = category >= 0 && category < (short)NUMBEROF(kinds) ? kinds[category] : _combat_log_kind_other;

	if (definition_index != NONE && strstr(tag_get_name(definition_index), "melee"))
		kind = _combat_log_kind_melee;
	return kind;
}

/* the most a hit of the damage can take of a unit's shield and body
together, in damage points (as the game counts them, damage.c's): its
damage at the most, by the game type's and the players' multipliers and
the strongest of the damage's material modifiers and the unit's shield and
body multipliers; less than 0 when it cannot be known */
static float most_of_hit(
	long definition_index,
	long victim_object_index,
	long attacker_player_index,
	long victim_player_index,
	int kind)
{
	struct damage_effect_definition *definition;
	struct object_datum *victim = (struct object_datum *)object_try_and_get(victim_object_index);
	struct object_definition const *object_definition;
	real points, modifier = 1.0f, body_multiplier = 1.0f;
	real most = 0.0f;
	short index;

	if (!victim || definition_index == NONE || !tag_index_is_group(definition_index, DAMAGE_EFFECT_DEFINITION_TAG))
		return -1.0f;
	/* (a vehicle's and a fall's grow with speed, as an explosion's with how
	many it hits: no bound here) */
	if (kind != _combat_log_kind_bullet && kind != _combat_log_kind_projectile && kind != _combat_log_kind_melee)
		return -1.0f;
	definition = damage_effect_definition_get(definition_index);
	points = MAX(definition->damage.damage_minimum, definition->damage.damage_upper_bound);
	/* (a melee blow in the air hits harder: twice, at the most) */
	if (kind == _combat_log_kind_melee)
		points *= 2.0f;
	if (game_engine_running())
		points *= game_engine_get_damage_multiplier(attacker_player_index, victim_player_index);
	for (index = 0; index < NUMBER_OF_HALO_MATERIAL_TYPES; index++)
		modifier = MAX(modifier, definition->damage.material_modifiers[index]);
	object_definition = object_definition_get(victim->definition_index);
	if (object_definition->object.collision_model.index != NONE)
	{
		struct collision_model const *model = collision_model_definition_get(object_definition->object.collision_model.index);

		for (index = 0; index < model->resistance.materials.count; index++)
		{
			struct damage_resistance_material const *material = TAG_BLOCK_GET_ELEMENT(
				&model->resistance.materials, index, struct damage_resistance_material);

			body_multiplier = MAX(body_multiplier, material->body_damage_multiplier);
			body_multiplier = MAX(body_multiplier, material->shield_damage_multiplier);
		}
	}
	/* (in damage points, as the hit's amount is: the shield's and the
	body's together never more than the blow's points, scaled by the most
	any of its modifiers and the victim's multipliers can make them) */
	most = points * MAX(modifier, body_multiplier);
	return most > 0.0f ? most : -1.0f;
}

static boolean object_center(
	long object_index,
	real_point3d *center)
{
	struct object_datum *object = object_index != NONE ? (struct object_datum *)object_try_and_get(object_index) : NULL;

	if (!object)
		return FALSE;
	*center = object->object.bounding_sphere_center;
	return TRUE;
}

/* a player's unit, or what they ride */
static long player_unit(
	long player_index)
{
	struct player_datum *player = player_index != NONE && player_data ? (struct player_datum *)datum_try_and_get(player_data,
		player_index) : NULL;

	return player ? player->unit_index : NONE;
}

static void forget_slot(
	long slot)
{
	csmemset(&server_combat.slots[slot], 0, sizeof(server_combat.slots[slot]));
	server_combat.slots[slot].player_index = NONE;
	server_combat.slots[slot].unit_index = NONE;
	server_combat.slots[slot].machine_index = NONE;
	server_combat.slots[slot].impact_tick = NONE;
}

static void forget_game(
	void)
{
	long slot;

	for (slot = 0; slot < COMBAT_LOG_SLOTS; slot++)
		forget_slot(slot);
	csmemset(server_combat.refusals, 0, sizeof(server_combat.refusals));
	forget_weapons();
}

/* a flagged player's action, done (TRUE), or not yet (the machine still
joining) */
static boolean act(
	long slot,
	struct player_datum const *player)
{
	long machine_index = player->network_player_data.machine_index;
	long controller_index = player->network_player_data.controller_index;
	int action = server_combat.slots[slot].action;
	char const *rule = combat_log_rule_name(server_combat.slots[slot].rule);
	unsigned long ce_address = 0;
	boolean ce_player = server_ce_player(machine_index, controller_index, &ce_address);
	char name[COMBAT_LOG_NAME_SIZE];
	char reason[128];

	player_name(player, name, sizeof(name));
	snprintf(reason, sizeof(reason), "combat flag %s", rule);
	if (action == _combat_log_action_kick)
	{
		if (!ce_player)
			server_moderation_notice(machine_index, TRUE, "Kicked", "Removed by the server's cheat checks");
		if (ce_player)
			(void)server_ce_kick(machine_index, controller_index, NULL);
		else if (!network_game_server_drop_machine(machine_index, _rejection_code_game_is_closed))
			return FALSE;
		server_audit("server", COMBAT_ACTOR, SERVER_ROLE_OWNER, "sv_kick", name, reason, TRUE,
			server_combat.slots[slot].evidence);
		error(_error_silent, "combat: kicked %s: %s", name, reason);
		return TRUE;
	}
	if (action == _combat_log_action_ban)
	{
		int minutes = combat_log_settings_get()->ban_minutes;
		unsigned long address = ce_player ? ce_address : network_game_server_machine_address(machine_index);
		char ban_reason[160];
		char detail[32];

		if (!ce_player)
			server_moderation_notice(machine_index, TRUE, "Banned", "Removed by the server's cheat checks");
		if (ce_player)
			(void)server_ce_kick(machine_index, controller_index, NULL);
		else if (!network_game_server_drop_machine(machine_index, _rejection_code_blacklisted_machine))
			return FALSE;
		if (minutes > 0)
			snprintf(detail, sizeof(detail), "for %dm", minutes);
		else
			snprintf(detail, sizeof(detail), "for ever");
		snprintf(ban_reason, sizeof(ban_reason), "banned by the %s %s: %s", COMBAT_ACTOR, detail, reason);
		/* (as sv_ban: bans.txt's line, with the machine's hardware id) */
		network_distributed_ban_until(ce_player ? NONE : machine_index, address, name, ban_reason,
			minutes > 0 ? (unsigned long)time(NULL) + (unsigned long)minutes * 60 : 0);
		server_audit("server", COMBAT_ACTOR, SERVER_ROLE_OWNER, "sv_ban", name, reason, TRUE,
			server_combat.slots[slot].evidence);
		error(_error_silent, "combat: banned %s %s: %s", name, detail, reason);
		return TRUE;
	}
	return TRUE;
}

static void suspect_found(
	void *context,
	struct combat_log_suspect const *suspect)
{
	long slot = suspect->slot;
	char reason[COMBAT_LOG_EVIDENCE_SIZE + 64];
	char names[COMBAT_LOG_NAME_SIZE];
	struct player_datum *player;

	(void)context;
	if (slot < 0 || slot >= COMBAT_LOG_SLOTS || server_combat.slots[slot].player_index == NONE || !player_data)
		return;
	player = (struct player_datum *)datum_try_and_get(player_data, server_combat.slots[slot].player_index);
	if (!player)
		return;
	player_name(player, names, sizeof(names));
	snprintf(reason, sizeof(reason), "suspect (%s, not dropped): %s", combat_log_rule_name(suspect->rule),
		suspect->evidence);
	network_distributed_note_suspect(player->network_player_data.machine_index, names, reason);
	error(_error_silent, "combat: %s flagged: %s", names, combat_log_rule_name(suspect->rule));
	/* (to the network's moderators too: the flag in the game's events, its
	severity the rule's action) */
	game_events_flag(server_combat.slots[slot].player_index, combat_log_rule_name(suspect->rule), suspect->evidence,
		suspect->action == _combat_log_action_ban ? 3 : suspect->action == _combat_log_action_kick ? 2 : 1);
	/* (an action, done next frame, not inside the game's damage) */
	if (suspect->action != _combat_log_action_none && !server_combat.slots[slot].action)
	{
		server_combat.slots[slot].action = suspect->action;
		server_combat.slots[slot].rule = suspect->rule;
		snprintf(server_combat.slots[slot].evidence, sizeof(server_combat.slots[slot].evidence), "%s",
			suspect->evidence);
		server_combat.slots[slot].action_time = system_milliseconds() ? system_milliseconds() : 1;
	}
}

/* each machine's refusals this game (host_evidence.h), as many more as
since last looked at */
static void note_refusals(
	void)
{
	unsigned long now = system_milliseconds();
	long machine;
	int kind;

	if ((long)(now - server_combat.refusals_time) < REFUSALS_MILLISECONDS)
		return;
	server_combat.refusals_time = now;
	for (machine = 0; machine < HOST_EVIDENCE_MACHINES; machine++)
	{
		if (!host_evidence_total(machine))
		{
			csmemset(server_combat.refusals[machine], 0, sizeof(server_combat.refusals[machine]));
			continue;
		}
		for (kind = 0; kind < NUMBER_OF_HOST_EVIDENCE_KINDS; kind++)
		{
			unsigned long count = host_evidence_count(machine, (enum host_evidence_kind)kind);

			if (count < server_combat.refusals[machine][kind])
				server_combat.refusals[machine][kind] = 0;
			if (count > server_combat.refusals[machine][kind])
			{
				combat_log_refused((int)machine, host_evidence_kind_name(kind), count - server_combat.refusals[machine][kind]);
				server_combat.refusals[machine][kind] = count;
			}
		}
	}
}

static void update_players(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	boolean present[COMBAT_LOG_SLOTS];
	boolean refresh = (server_combat.frames % IDENTITY_FRAMES) == 0;
	unsigned long now = system_milliseconds();
	long slot;

	csmemset(present, 0, sizeof(present));
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		long machine_index = player->network_player_data.machine_index;
		boolean new_player, new_life;
		struct unit_datum *unit;

		if (absolute < 0 || absolute >= COMBAT_LOG_SLOTS || player->quit_out_of_game || machine_index < 0)
			continue;
		present[absolute] = TRUE;
		new_player = server_combat.slots[absolute].player_index != iterator.datum_index ||
			server_combat.slots[absolute].machine_index != machine_index;
		if (new_player)
		{
			forget_slot(absolute);
			server_combat.slots[absolute].player_index = iterator.datum_index;
			server_combat.slots[absolute].machine_index = machine_index;
		}
		new_life = player->unit_index != server_combat.slots[absolute].unit_index && player->unit_index != NONE;
		if (new_player || new_life || refresh)
		{
			struct combat_log_player who;
			struct combat_log_score score;

			identity(player, &who);
			machine_seen(absolute, &who);
			combat_log_player_seen((int)absolute, &who, new_player || new_life);
			server_combat.slots[absolute].who = who;
			csmemset(&score, 0, sizeof(score));
			score.kills = player->statistics.kills[0];
			score.deaths = player->statistics.deaths;
			score.assists = player->statistics.assists[0];
			score.betrayals = player->statistics.friendly_fire_kills;
			score.suicides = player->statistics.suicides;
			combat_log_score((int)absolute, &score);
		}
		server_combat.slots[absolute].unit_index = player->unit_index;
		/* (where they aim) */
		unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		if (unit)
			combat_log_aim((int)absolute, unit->unit.aiming_vector.i, unit->unit.aiming_vector.j, unit->unit.aiming_vector.k);
		/* (an action waiting: done, or tried again in a second) */
		if (server_combat.slots[absolute].action && (long)(now - server_combat.slots[absolute].action_time) >= 0)
		{
			if (act(absolute, player))
				server_combat.slots[absolute].action = _combat_log_action_none;
			else
				server_combat.slots[absolute].action_time = now + ACTION_RETRY_MILLISECONDS;
		}
	}
	for (slot = 0; slot < COMBAT_LOG_SLOTS; slot++)
	{
		if (!present[slot] && server_combat.slots[slot].player_index != NONE)
		{
			long machine = server_combat.slots[slot].machine_index;

			/* (left: their reports and what was refused of them) */
			machine_evidence(slot, machine, "leave");
			combat_log_leave((int)slot, &server_combat.slots[slot].who);
			if (machine >= 0 && machine < HOST_EVIDENCE_MACHINES)
				server_combat.machines[machine].joined = FALSE;
			forget_slot(slot);
			combat_log_player_gone((int)slot);
		}
	}
}

static boolean logging(
	void)
{
	return server_combat.enabled && server_combat.in_game;
}

/* ---------- public code */

void server_combat_configure(
	struct combat_log_settings const *settings,
	int keep_days)
{
	char const *timing = getenv("HALO_COMBAT_LOG_TIMING");
	char const *folder = platform_folder(_port_folder_logs);

	if (!server_combat.configured)
	{
		forget_game();
		server_combat.timing = timing && timing[0] && strcmp(timing, "0") && _stricmp(timing, "false");
	}
	server_combat.configured = TRUE;
	combat_log_configure(settings);
	combat_log_set_sinks(sink, suspect_found, NULL);
	server_combat.keep_days = keep_days;
	combat_log_file_configure(folder ? folder : "", keep_days,
		(unsigned long)COMBAT_LOG_FILE_DEFAULT_MEGABYTES * 1024 * 1024);
	if (server_combat.enabled && !settings->enabled)
		combat_log_file_close();
	server_combat.enabled = settings->enabled ? TRUE : FALSE;
}

int server_combat_keep_days(
	void)
{
	return server_combat.keep_days;
}

void server_combat_update(
	void)
{
	struct dedicated_status status;
	boolean playing;
	double started = 0.0;

	configure_defaults();
	if (!server_combat.enabled)
	{
		server_combat.in_game = FALSE;
		return;
	}
	if (server_combat.timing)
		started = processor_microseconds();
	dedicated_server_get_status(&status);
	playing = status.state == _dedicated_state_in_game && global_network_game_server_get() && game_in_progress() &&
		game_engine_running() && player_data && game_engine_can_score();
	combat_log_set_time((long long)time(NULL), playing ? game_time_get() : server_combat.last_tick);
	if (playing && (!server_combat.in_game || game_time_get() < server_combat.last_tick))
	{
		/* (a new game: the game's time went back, or none was played) */
		if (server_combat.in_game)
			combat_log_game_end();
		forget_game();
		combat_log_game(status.map, status.variant);
		server_combat.in_game = TRUE;
		server_combat.timed_start_tick = game_time_get();
		server_combat.timed_microseconds = 0.0;
		server_combat.timed_ticks = 0;
		server_combat.timed_lines = 0;
	}
	else if (!playing && server_combat.in_game)
	{
		long slot;

		for (slot = 0; slot < COMBAT_LOG_SLOTS; slot++)
		{
			if (server_combat.slots[slot].player_index != NONE)
				machine_evidence(slot, server_combat.slots[slot].machine_index, "game_end");
		}
		combat_log_game_end();
		server_combat.in_game = FALSE;
		if (server_combat.timing && server_combat.timed_ticks > 0)
		{
			platform_log("combat log: %.2f microseconds of processor time a tick over %ld ticks (%ld lines)",
				server_combat.timed_microseconds / (double)server_combat.timed_ticks, server_combat.timed_ticks,
				server_combat.timed_lines);
		}
	}
	if (playing)
	{
		if (server_combat.last_tick != game_time_get())
			server_combat.timed_ticks += game_time_get() > server_combat.last_tick ? game_time_get() - server_combat.last_tick : 1;
		server_combat.last_tick = game_time_get();
		update_players();
		note_refusals();
		combat_log_update();
		/* (HALO_COMBAT_LOG_TIMING: what it cost, every three minutes too) */
		if (server_combat.timing && server_combat.timed_ticks >= TIMING_REPORT_TICKS)
		{
			platform_log("combat log: %.2f microseconds of processor time a tick over %ld ticks (%ld lines)",
				server_combat.timed_microseconds / (double)server_combat.timed_ticks, server_combat.timed_ticks,
				server_combat.timed_lines);
			server_combat.timed_microseconds = 0.0;
			server_combat.timed_ticks = 0;
			server_combat.timed_lines = 0;
		}
#ifdef HALO_COMBAT_FORGE
		combat_forge_frame();
#endif
	}
	server_combat.frames++;
	if (server_combat.timing)
		server_combat.timed_microseconds += processor_microseconds() - started;
}

void server_combat_damage(
	long object_index,
	long definition_index,
	long owner_player_index,
	long owner_object_index,
	short category,
	int area_of_effect,
	int headshot,
	float amount,
	int killing)
{
	struct unit_datum *victim_unit;
	struct combat_log_hit hit;
	long victim_player_index;
	long attacker_object_index;
	real_point3d victim_center, attacker_center;
	double started = 0.0;

	if (!logging())
		return;
	if (server_combat.timing)
		started = processor_microseconds();
	combat_log_set_time((long long)time(NULL), game_time_get());
	victim_unit = unit_try_and_get(object_index);
	victim_player_index = victim_unit ? victim_unit->unit.player_index : NONE;
	if (victim_player_index != NONE && slot_of_player(victim_player_index) != NONE)
	{
		if (owner_player_index == NONE)
			owner_player_index = player_of_object(owner_object_index);
		csmemset(&hit, 0, sizeof(hit));
		hit.attacker = (int)slot_of_player(owner_player_index);
		hit.victim = (int)slot_of_player(victim_player_index);
		hit.damage_id = definition_index;
		snprintf(hit.damage_name, sizeof(hit.damage_name), "%s", definition_index != NONE ? tag_get_name(definition_index) : "");
		hit.kind = kind_of(category, definition_index);
		hit.area = area_of_effect ? 1 : 0;
		hit.headshot = headshot ? 1 : 0;
		hit.amount = amount;
		hit.killing = killing ? 1 : 0;
		hit.reported = network_damage_dealing_report() ? 1 : 0;
		if (hit.attacker >= 0 && !hit.area)
		{
			long parent_index = object_get_ultimate_parent(object_index);

			hit.same_impact = server_combat.slots[hit.attacker].impact_tick == game_time_get() &&
				server_combat.slots[hit.attacker].impact_definition_index == definition_index &&
				server_combat.slots[hit.attacker].impact_parent_index == parent_index ? 1 : 0;
			server_combat.slots[hit.attacker].impact_tick = game_time_get();
			server_combat.slots[hit.attacker].impact_definition_index = definition_index;
			server_combat.slots[hit.attacker].impact_parent_index = parent_index;
		}
		hit.most = hit.attacker >= 0 ? most_of_hit(definition_index, object_index, owner_player_index, victim_player_index,
			hit.kind) : -1.0f;
		hit.distance = -1.0f;
		attacker_object_index = player_unit(owner_player_index);
		if (attacker_object_index == NONE)
			attacker_object_index = owner_object_index;
		if (hit.attacker >= 0 && object_center(object_index, &victim_center) &&
			object_center(attacker_object_index, &attacker_center))
		{
			real_vector3d line;
			struct unit_datum *attacker_unit = unit_try_and_get(attacker_object_index);

			line.i = victim_center.x - attacker_center.x;
			line.j = victim_center.y - attacker_center.y;
			line.k = victim_center.z - attacker_center.z;
			hit.distance = (float)sqrt(line.i * line.i + line.j * line.j + line.k * line.k);
			/* (the killer's aim as their blow landed, against the line to the
			victim's middle) */
			if (killing && attacker_unit && hit.victim >= 0)
			{
				real_vector3d const *aim = &attacker_unit->unit.aiming_vector;
				double lengths = sqrt((double)aim->i * aim->i + (double)aim->j * aim->j + (double)aim->k * aim->k) *
					hit.distance;

				if (lengths > 1e-6)
				{
					double cosine = ((double)aim->i * line.i + (double)aim->j * line.j + (double)aim->k * line.k) / lengths;

					server_combat.slots[hit.victim].aim_error = (float)(acos(PIN(cosine, -1.0, 1.0)) * DEGREES_PER_RADIAN);
					server_combat.slots[hit.victim].aim_error_tick = game_time_get();
				}
			}
		}
		combat_log_hit(&hit);
	}
	if (server_combat.timing)
		server_combat.timed_microseconds += processor_microseconds() - started;
}

void server_combat_report(
	long machine_index,
	short player_index,
	long damage_definition_index,
	long target_object_index,
	int accepted,
	char const *refusal,
	short sight,
	float sight_distance)
{
	struct unit_datum *target;
	long slot, target_slot = NONE;
	double started = 0.0;

	if (!logging())
		return;
	if (server_combat.timing)
		started = processor_microseconds();
	combat_log_set_time((long long)time(NULL), game_time_get());
	/* (the report's player by its absolute index, the machine's own) */
	slot = player_index >= 0 && player_index < COMBAT_LOG_SLOTS &&
		server_combat.slots[player_index].machine_index == machine_index ? player_index : NONE;
	if (slot == NONE)
	{
		for (slot = 0; slot < COMBAT_LOG_SLOTS && server_combat.slots[slot].machine_index != machine_index; slot++)
			;
		if (slot == COMBAT_LOG_SLOTS)
			slot = NONE;
	}
	target = target_object_index != NONE ? unit_try_and_get(target_object_index) : NULL;
	if (target && target->unit.player_index != NONE)
		target_slot = slot_of_player(target->unit.player_index);
	if (slot != NONE)
	{
		combat_log_report((int)slot, (int)machine_index,
			damage_definition_index != NONE && tag_index_is_group(damage_definition_index, DAMAGE_EFFECT_DEFINITION_TAG) ?
				tag_get_name(damage_definition_index) : "", (int)target_slot, accepted, refusal, sight, sight_distance);
	}
	if (server_combat.timing)
		server_combat.timed_microseconds += processor_microseconds() - started;
}

void server_combat_shots(
	long owner_object_index,
	long weapon_definition_index,
	short count)
{
	long slot;
	struct combat_log_weapon const *weapon;
	double started = 0.0;

	if (!logging() || count <= 0)
		return;
	if (server_combat.timing)
		started = processor_microseconds();
	combat_log_set_time((long long)time(NULL), game_time_get());
	slot = slot_of_player(player_of_object(owner_object_index));
	weapon = slot != NONE ? weapon_get(weapon_definition_index) : NULL;
	if (weapon)
		combat_log_shot((int)slot, weapon, count);
	if (server_combat.timing)
		server_combat.timed_microseconds += processor_microseconds() - started;
}

void server_combat_player_killed(
	long killing_player_index,
	long dead_player_index,
	int friendly_fire)
{
	struct combat_log_kill kill;
	double started = 0.0;

	if (!logging() || dead_player_index == NONE)
		return;
	if (server_combat.timing)
		started = processor_microseconds();
	csmemset(&kill, 0, sizeof(kill));
	kill.victim = (int)slot_of_player(dead_player_index);
	kill.killer = killing_player_index != NONE ? (int)slot_of_player(killing_player_index) : -1;
	kill.friendly = friendly_fire ? 1 : 0;
	kill.aim_error = -1.0f;
	if (kill.victim >= 0 && server_combat.slots[kill.victim].aim_error_tick == game_time_get())
		kill.aim_error = server_combat.slots[kill.victim].aim_error;
	if (kill.victim >= 0)
	{
		combat_log_set_time((long long)time(NULL), game_time_get());
		combat_log_kill(&kill);
	}
	if (server_combat.timing)
		server_combat.timed_microseconds += processor_microseconds() - started;
}

#endif
