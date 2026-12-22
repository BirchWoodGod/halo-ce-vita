/*
H3_NET.H

Halo 3 mode's custom games over this engine's network game (h3_net.c): the
front end's (h3_menu.c) Custom Games lobby on LOCAL - a split screen game of
this machine alone, the multiplayer bots joining it (mpbots_lobby.c) - and on
SYSTEM LINK - a game hosted on the local area network, or one found there
(SELECT NETWORK MODE > SYSTEM LINK > HOST GAME / FIND GAME...) and joined.
The lobby is this engine's (its server's pregame) under Halo 3's front end,
whose level plays on meanwhile; START GAME is its start. After the game its
players are back in Halo 3's lobby, the party kept.
*/

#ifndef H3_NET_H
#define H3_NET_H

enum
{
	H3_NET_NONE,
	H3_NET_LOCAL,             /* a split screen game hosted here: no other machine, the bots */
	H3_NET_SYSTEM_LINK,       /* a system link game hosted here */
	H3_NET_JOINED,            /* a system link game of another machine's, joined (or joining) */
	H3_NET_SEARCHING,         /* FIND GAME...: the LAN's games listened for */
};

/* the game the lobby has chosen, as the host sets it */
struct h3_net_game
{
	char map[128];               /* levels\multi\<map>\<map> */
	char variant[32];            /* this engine's variant's name: slayer, team_slayer, ctf, oddball, king, team_king, bomb... */
	long score_to_win;           /* (0: the variant's) */
	short time_limit;            /* minutes, 0 none */
	boolean teams;
	boolean no_friendly_fire;    /* (GENERAL SETTINGS' FRIENDLY FIRE: DISABLED) */
};

#define H3_NET_NAME 32

/* a lobby's player (the roster's row) */
struct h3_net_player
{
	wchar_t name[16];
	char team;                   /* (0 red, 1 blue; NONE free for all) */
	boolean bot, local, host;
};

/* a game found on the LAN (SYSTEM LINK GAMES' row) */
struct h3_net_listed
{
	char leader[H3_NET_NAME];    /* the host's game name - its party leader */
	char map[48];
	short engine;                /* this engine's game engine (1 ctf, 2 slayer, 3 oddball, 4 king, 5 race, 6 bomb) */
	short players, maximum;
	boolean open, playing, compatible;
	/* (the game itself: its host's session key id and address, as advertised - two hosts may have one name) */
	unsigned char id[20];
};

short h3_net_mode(void);
/* a lobby hosted (LOCAL: split screen; SYSTEM LINK: the LAN's) with the game chosen; FALSE if no server could be made */
boolean h3_net_host(short mode, struct h3_net_game const *game);
/* the host's game changed (the lobby's GAME, MAP, options) */
void h3_net_set_game(struct h3_net_game const *game);
/* START GAME (the host); FALSE if this machine is not the host or none is hosted */
boolean h3_net_start(void);
/* the lobby left (B, another network or lobby): its game let go, this machine's own again */
void h3_net_leave(char const *why);
/* FIND GAME...: listening for the LAN's games on, off */
void h3_net_search(boolean on);
/* the games heard (at most `maximum`), their count */
long h3_net_games(struct h3_net_listed *games, long maximum);
/* a listed game joined (its row of h3_net_games); FALSE if it can't be */
boolean h3_net_join(long row);
/* a game joined by its invite's digits from outside the front end (another title's game list, a link opened); FALSE if
not an invite. Begun once the front end is up; the front end opens the custom games lobby for it once
h3_net_outside_join_take says so */
boolean h3_net_join_invite(char const *invite, int open);
boolean h3_net_outside_join_take(void);
/* the lobby's players (at most `maximum`), their count */
long h3_net_players(struct h3_net_player *players, long maximum);
/* LB / RB: this machine's player on the other team */
boolean h3_net_change_team(void);
/* whether this machine leads the lobby (hosts it), whether the joined game's start is counting down (seconds, NONE) */
boolean h3_net_is_host(void);
short h3_net_seconds_to_start(void);
/* the lobby's map and game as the host has set them (a joined machine's lobby shows them) */
boolean h3_net_game_get(struct h3_net_game *game);
/* each frame (h3_menu_update, whatever level is up) */
void h3_net_update(void);
/* (halo2_mode.c) Halo 3's front end about to be loaded at this engine's main menu: a lobby kept through a game is
loaded as the local game it plays under */
void h3_net_menu_loading(void);
/* whether the front end, loaded again, opens a lobby kept through a game (and which: TRUE Forge's) */
boolean h3_net_lobby_kept(boolean *forge);
void h3_net_lobby_forge(boolean forge);

#endif
