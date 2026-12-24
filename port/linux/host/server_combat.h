/*
SERVER_COMBAT.H

The dedicated server's combat log and suspicion flags (server/docs/
combat.md): the game's side. It watches the host's own game (each shot,
each hit on a player and each kill, as Delta Stats' recorder is told them,
game_events.c, and each frame the players' aim) and hands what it saw to
combat_log.c, which writes logs/combat.log (combat_log_file.h) and
decides the flags. It only reads the game: nothing of the simulation, the
wire or any client changes. The server program's alone (HALO_SERVER).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SERVER_COMBAT_H
#define SERVER_COMBAT_H

#ifdef HALO_SERVER

struct combat_log_settings;

/* the settings (dedicated.c, at the start; sv_set): the log on or off,
the days its files are kept, and the rules' thresholds and actions */
void server_combat_configure(struct combat_log_settings const *settings, int keep_days);
int server_combat_keep_days(void);

/* each frame (server_commands_update): the players' aim, their minutes,
and the game's start and end */
void server_combat_update(void);

/* (game_events.c, from damage.c, weapons.c and game_stats.c) a unit took
damage; a trigger made projectiles; a player died */
void server_combat_damage(long object_index, long definition_index, long owner_player_index, long owner_object_index,
	short category, int area_of_effect, int headshot, float amount, int killing);
void server_combat_shots(long owner_object_index, long weapon_definition_index, short count);
void server_combat_player_killed(long killing_player_index, long dead_player_index, int friendly_fire);

#endif

#endif
