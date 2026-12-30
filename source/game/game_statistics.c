/*
GAME_STATISTICS.C

symbols in this file:
000A49B0 0010:
	_game_statistics_start (0000)
000A49C0 0090:
	_game_statistics_stop (0000)
000A4A50 0010:
	_game_statistics_record_damage (0000)
000A4A60 02a0:
	_game_statistics_record_kill (0000)
0043EE00 0001:
	_game_statistics_active (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "real_math.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/game_statistics_internal.h"
#include "game/players.h"
#include "memory/data.h"
#include "units/units.h"
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#ifdef HALO_GAME_BROWSER
#include "shadowrun_mode.h" /* port: port/common/modes/shadowrun/game/shadowrun_mode.c */
#include "shadowrun_abilities.h" /* port: port/common/modes/shadowrun/game/shadowrun_abilities.c */
/* (game_engine_shadowrun.c: its engine's 0x98 and 0x9C money) */
void game_engine_shadowrun_creature_killed(long dead_unit_index, long killing_object_index);
void game_engine_shadowrun_assist(long player_index);
#endif

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes */

/* ---------- globals */

static boolean game_statistics_active = FALSE;

/* ---------- public code */

void game_statistics_start(
	void)
{
	game_statistics_active = TRUE; HALO2({ extern void h2_medals_game_start(void); extern void h3_medals_game_start(void); h2_medals_game_start(); h3_medals_game_start(); })

	return;
}

void
game_statistics_stop(
	short winning_team_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	player = (struct player_datum *)data_iterator_next(&iterator);

	while (player)
	{
		player->statistics.seconds_online = game_time_get() / 30;
		player->statistics.games_played = 1;

		if (player->team_index == winning_team_index)
			player->statistics.games_won++;

		player = (struct player_datum *)data_iterator_next(&iterator);
	}

	game_statistics_active = FALSE;

	return;
}

void game_statistics_record_damage(
	long object_index,
	real damage,
	long owner_player_index,
	long owner_object_index,
	short owner_team_index)
{
	return;
}

void game_statistics_record_kill(
	long dead_unit_index,
	long killing_player_index,
	long killing_object_index,
	short killing_team_index)
{
	if (game_statistics_active)
	{
		long dead_player_index = player_index_from_unit_index(dead_unit_index);
		long statistic_index;
		boolean magic_kill = FALSE;

#ifdef HALO_GAME_BROWSER
		/* port: the Shadowrun prototype's (its 0x98CC0): a kill by a caster's
		creature (an elemental or a raised zombie) is its caster's, a magic
		kill, counted apart from its kills (its player's 0xA8, not 0x98) */
		if (shadowrun_mode_active())
		{
			long caster_player_index = shadowrun_abilities_creature_caster(killing_object_index);

			shadowrun_mode_log("kill: unit %08lX by player %08lX, object %08lX (its caster %08lX)", (unsigned long)dead_unit_index,
				(unsigned long)killing_player_index, (unsigned long)killing_object_index, (unsigned long)caster_player_index);

			/* (its 0xA4A90: an enemy's creature killed pays, the engine's 0x98) */
			game_engine_shadowrun_creature_killed(dead_unit_index, killing_object_index);
			if (caster_player_index != NONE && player_try_and_get(caster_player_index))
			{
				killing_player_index = caster_player_index;
				killing_team_index = (short)player_get(caster_player_index)->team_index;
				magic_kill = TRUE;
			}
		}
#endif
		/* port: a unit keeps its attackers' player indices, and a player who
		has left the game since has no player (a NULL from player_get) */
		if (killing_player_index != NONE && !player_try_and_get(killing_player_index))
			killing_player_index = NONE;

		/* only player victims are tallied (NONE otherwise); the later HCEA build
		   still indexes kills[] and assists[] through this NONE-or-zero value */
		if (dead_player_index == NONE)
		{
			/* port: the co-op scoreboard counts enemies' kills too
			(port/linux/game/network_coop.c) */
			network_coop_record_kill(dead_unit_index, killing_player_index);
			statistic_index = NONE;
		}
		else
			statistic_index = 0;

		if (statistic_index != NONE)
		{
			struct player_datum *dead_player = player_get(dead_player_index);
			long dead_team_index = dead_player->team_index;
			boolean friendly_fire;
			long assist_time;
			long recent_kill_time;
			struct unit_datum *dead_unit;
			struct unit_attacker *attackers;
			struct unit_attacker *attacker;
			short killer_attacker_index;
			short best_attacker_index;
			real best_damage;
			short attacker_index;
			long credited_player_index;
			real assist_damage;
			boolean credited_friendly_fire;
			HALO2(long h2_assisted[MAXIMUM_ATTACKERS_PER_UNIT]; short h2_assisted_count = 0;)

			dead_player = player_get(dead_player_index);
			if (killing_player_index == dead_player_index)
				dead_player->statistics.suicides++;

			dead_player->statistics.deaths++;
			dead_player->statistics.kills_in_a_row = 0;
			dead_player->statistics.last_kill_time = NONE;
			dead_player->statistics.multiple_kills = 0;

			friendly_fire = killing_player_index == NONE ||
				!game_team_is_enemy(dead_team_index, killing_team_index);
			assist_time = game_time_get() - 120;
			recent_kill_time = game_time_get() - 180;
			dead_unit = unit_get(dead_unit_index);
			best_attacker_index = NONE;
			best_damage = REAL_MIN;
			killer_attacker_index = NONE;
			attacker_index = 0;
			attacker = dead_unit->unit.attackers;
			attackers = attacker;
			for (;
				attacker_index < MAXIMUM_ATTACKERS_PER_UNIT;
				attacker_index++, attacker++)
			{
				if (attacker->player_index == killing_player_index)
					killer_attacker_index = (short)attacker_index;

				if ((killer_attacker_index == attacker_index ||
					(friendly_fire && game_team_is_enemy(dead_team_index, (short)attacker->player_index))) &&
					attacker->game_time_stamp > (unsigned long)recent_kill_time &&
					attacker->damage_inflicted > best_damage)
				{
					best_attacker_index = attacker_index;
					best_damage = attacker->damage_inflicted;
				}
			}

			credited_friendly_fire = FALSE;

			if (best_attacker_index == NONE)
				best_attacker_index = killer_attacker_index;

			if (best_attacker_index != NONE &&
				(dead_unit->unit.attackers[best_attacker_index].player_index == NONE ||
				player_try_and_get(dead_unit->unit.attackers[best_attacker_index].player_index)))
			{
				credited_player_index =
					dead_unit->unit.attackers[best_attacker_index].player_index;
				assist_damage =
					dead_unit->unit.attackers[best_attacker_index].damage_inflicted * 0.4f;
			}
			else
			{
				credited_player_index = killing_player_index;
				assist_damage = 0.f;
			}

			HALO2({ extern boolean h3_gameplay_death_is_own(long dead_unit_index); /* port: on a Halo 3 level a fall out of the level that nobody is credited with is the player's own death, a suicide (h3_gameplay.c) */ if (credited_player_index == NONE && h3_gameplay_death_is_own(dead_unit_index)) { credited_player_index = dead_player_index; dead_player->statistics.suicides++; } })
			if (credited_player_index != NONE)
			{
				struct player_datum *credited_player = player_get(credited_player_index);

				if (game_team_is_enemy(dead_team_index, (short)credited_player->team_index))
				{
					if (!magic_kill)
						credited_player->statistics.kills[statistic_index]++;
					credited_player->statistics.kills_in_a_row++;
					if (credited_player->statistics.last_kill_time >= assist_time)
						credited_player->statistics.multiple_kills++;
					else
						credited_player->statistics.multiple_kills = 1;
					credited_player->statistics.last_kill_time = (short)game_time_get();
				}
				else
				{
					credited_player->statistics.friendly_fire_kills++;
					credited_friendly_fire = TRUE;
				}
			}

			if (assist_damage > 0.f)
			{
				attacker = attackers;
				for (attacker_index = 0;
					attacker_index < MAXIMUM_ATTACKERS_PER_UNIT;
					attacker_index++, attacker++)
				{
					if ((attacker_index == killer_attacker_index || attacker->damage_inflicted > assist_damage) &&
						attacker->player_index != NONE &&
						attacker->player_index != credited_player_index)
					{
						struct player_datum *assisting_player = player_try_and_get(attacker->player_index);

						if (assisting_player && game_team_is_enemy(dead_team_index, (short)assisting_player->team_index))
						{
							assisting_player->statistics.assists[statistic_index]++;
							HALO2(h2_assisted[h2_assisted_count++] = attacker->player_index;)
#ifdef HALO_GAME_BROWSER
							/* port: (Shadowrun) an assist pays, its engine's 0x9C */
							if (shadowrun_mode_active())
								game_engine_shadowrun_assist(attacker->player_index);
#endif
						}
					}
				}
			}

			HALO2(if (credited_player_index != NONE && !credited_friendly_fire) { long h2_rules_vehicle_driver_assist(long killer_player_index, short dead_team_index); long h2_driver = h2_rules_vehicle_driver_assist(credited_player_index, (short)dead_team_index); short h2_i; for (h2_i = 0; h2_i < h2_assisted_count && h2_driver != NONE; h2_i++) if (h2_assisted[h2_i] == h2_driver) h2_driver = NONE; if (h2_driver != NONE && h2_driver != credited_player_index) player_get(h2_driver)->statistics.assists[statistic_index]++; } /* port: Halo 2's driver of the killer's vehicle gets an assist, on a Halo 2 level (h2_rules.c) */)
			game_engine_player_killed(
				credited_player_index,
				killing_object_index,
				dead_player_index,
				credited_friendly_fire);
		}
	}

	return;
}

/* ---------- private code */
