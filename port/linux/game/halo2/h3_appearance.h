/*
H3_APPEARANCE.H

(Halo 3 mode) a player's Halo 3 appearance (h3_appearance.c): the Spartan or
the Elite, the armour worn on each of four parts - a permutation's name of
the map's own model, "base" the model's own -, three armour colours and the
emblem's numbers. It is the profile's, kept in the player's store of each
game's profile (title_profile.h, title 3):

	3 model spartan            (or elite)
	3 armor <helmet> <left shoulder> <right shoulder> <chest>
	3 colors <primary> <secondary> <detail>          (RRGGBB each)
	3 emblem <foreground> <background> <flags> <colour> <colour> <colour>

A field not kept is the default's (the Spartan, every part base, the sage
green of a new profile).

In a game the host decides: a joiner tells the host its own players'
appearances, the host checks and keeps every machine's and tells every
joiner the table (the distributed netcode's kind 60, as Halo 2's emblems are
carried: h2_emblem_net.h), a player spawns as the model the host has for it,
and every machine puts each player's armour and colours on its unit
(h3_players.inc made the models).
*/

#ifndef __H3_APPEARANCE_H
#define __H3_APPEARANCE_H

#include <stdint.h>

enum
{
	H3_APPEARANCE_VERSION = 1,
	H3_APPEARANCE_PARTS = 4,        /* helmet, left shoulder, right shoulder, chest */
	H3_APPEARANCE_NAME_SIZE = 16,
	H3_APPEARANCE_COLORS = 3,       /* primary, secondary, detail */
	H3_APPEARANCE_EMBLEM = 6,
	H3_APPEARANCE_MODELS = 2,       /* 0 the Spartan, 1 the Elite */
};

struct h3_appearance
{
	uint8_t model;
	uint8_t colors[H3_APPEARANCE_COLORS][3];
	uint8_t emblem[H3_APPEARANCE_EMBLEM];
	char armor[H3_APPEARANCE_PARTS][H3_APPEARANCE_NAME_SIZE];
};

/* both ways (86 bytes): a joiner's own (machine ignored by the host), the
host's for any player; present 0: gone (the host's alone) */
struct h3_appearance_net_entry
{
	uint16_t version;
	uint8_t machine;
	uint8_t controller;
	uint8_t present;
	uint8_t reserved;
	struct h3_appearance appearance;
};

typedef char h3_appearance_net_entry_size_assert[sizeof(struct h3_appearance_net_entry) == 86 ? 1 : -1];

/* a new profile's */
void h3_appearance_default(struct h3_appearance *appearance);
/* what came from a file or the wire checked: 0 not one to keep */
int h3_appearance_valid(struct h3_appearance const *appearance);
/* a profile's (the default where it keeps none), kept */
void h3_appearance_profile_get(long profile_index, struct h3_appearance *appearance);
boolean h3_appearance_profile_set(long profile_index, struct h3_appearance const *appearance);
/* a local player's (its profile's; tests: HALO_H3_APPEARANCE, HALO_H3_APPEARANCE_<player 1..4>,
"<model> <helmet> <left> <right> <chest> <primary> <secondary> <detail>") */
void h3_appearance_local(short local_player_index, struct h3_appearance *appearance);
/* any player's of the game; FALSE: none known (the default given) */
boolean h3_appearance_player(long player_index, struct h3_appearance *appearance);

/* (players.c, through player_models_unit) the unit a player spawns as on a
Halo 3 level: the host's choice */
long h3_appearance_unit(long player_index, long unit_definition_index);
/* (halo2_mode.c, each pass in Halo 3 mode) each player's armour and colours
put on its unit */
void h3_appearance_update(void);

/* (network_distributed.c) */
unsigned short h3_appearance_net_entry_size(void);
void h3_appearance_net_host_tick(void);
void h3_appearance_net_client_tick(void);
void h3_appearance_net_send_all(long machine_index);
void h3_appearance_net_handle(void const *entries, short count, long machine_index);

#endif
