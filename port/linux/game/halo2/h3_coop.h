/*
H3_COOP.H

Halo 3 campaign co-op (h3_coop.c): who plays a mission - the local players the
campaign lobby's joined controllers give, and in a network co-op game the
players who joined it -, each one's number as the scripts count them (player0
to player3), and where each one starts.
*/

#ifndef H3_COOP_H
#define H3_COOP_H

#define H3_COOP_MAXIMUM_PLAYERS 4

struct player_starting_location;

/* whether a mission is played in co-op: more than one local player, or a
network co-op game (asked before the level is made, and while it plays) */
boolean h3_coop_wanted(void);
/* (h3_level.c, a campaign level being made) whether its co-op players' starting
locations are kept: co-op wanted, or any network game (its level a campaign
level: network co-op) */
boolean h3_coop_level_wanted(void);
/* the same, on a Halo 3 campaign level (not multiplayer, not Firefight) */
boolean h3_coop_active(void);
/* how many play: 1 alone */
short h3_coop_player_count(void);
/* the player the scripts call player<slot> (0 to 3): NONE if not there */
long h3_coop_player_index(short slot);
/* that player's unit, alive: NONE if none */
long h3_coop_player_unit(short slot);
/* the slot of a player: NONE if not one of the first four */
short h3_coop_player_slot(long player_index);

/* whether a map is one of Halo 3's campaign missions, in Halo 3 mode (a
network co-op game's level: its path levels\solo\<name>\<name>, or its name) */
boolean h3_coop_campaign_level(char const *map_name);

/* the campaign lobby (h3_menu.c): controllers 2 to 4 join with A or START and
leave with B while it is up; the count it starts a mission with */
/* (each front end's update) controllers 2 to 4 join (A, Start) and leave (B) while a lobby that takes them is up -
the campaign's, a custom games lobby hosted here -; campaign_lobby: such a lobby is up */
void h3_coop_lobby_update(boolean campaign_lobby);
short h3_coop_lobby_count(void);
/* the controllers joined (bit n: controller n), the first's not among them */
unsigned h3_coop_lobby_controllers(void);
/* a mission started from the lobby: player_spawn_count and each local
player's controller set for it; alone (START SOLO GAME) one player */
void h3_coop_lobby_start(void);
void h3_coop_solo_start(void);
/* each tick of Halo 3 mode's menus: the front end plays one player */
void h3_coop_menu_update(boolean front_end);

/* the level's starting locations (h3_level.c): for co-op, the scenario's
own location for each campaign player after the Chief's */
void h3_coop_starts_reset(void);
void h3_coop_start_set(short slot, long location_index);
/* (h2_rules.c, players.c's spawn) a co-op player's starting location, and a
step behind its first player for one the level has none for */
boolean h3_coop_spawn_location(long player_index, long *location_index);
boolean h3_coop_spawn_spread(long player_index, struct player_starting_location const *location,
	struct player_starting_location *moved);

/* (h3_campaign.c, each tick of a mission) each co-op player's deaths and new bodies logged */
void h3_coop_update(void);
/* (halo2_mode.c, each tick of a network co-op joiner: no scripts run there) */
void h3_coop_client_update(void);

#endif
