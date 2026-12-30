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
	/* (h3_net_host alone) a game hosted for the internet and announced on the game list, as this engine's own menus
	announce the games they host; once hosted its mode is H3_NET_SYSTEM_LINK, h3_net_hosting_listed TRUE */
	H3_NET_LISTED,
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
	/* (the campaign lobby's: a mission played as network co-op - map levels\solo\<mission>\<mission> - at this
	difficulty, h3_coop.c) */
	boolean coop;
	short difficulty;
};

#define H3_NET_NAME 32

/* a lobby's player (the roster's row) */
struct h3_net_player
{
	wchar_t name[16];
	char team;                   /* (0 red, 1 blue; NONE free for all) */
	boolean bot, local, host;
	/* (its machine and controller in the lobby's game: its nameplate's, h2_nameplate.c; NONE none) */
	short machine, controller;
};

/* a game found on the LAN (SYSTEM LINK GAMES' row) */
struct h3_net_listed
{
	char leader[H3_NET_NAME];    /* the host's game name - its party leader */
	char map[48];
	short engine;                /* this engine's game engine (1 ctf, 2 slayer, 3 oddball, 4 king, 5 race, 6 bomb; 0 co-op) */
	boolean coop;                /* a co-op game of a campaign level (its lobby: CAMPAIGN's, h3_coop.c): no game engine,
	                                its map a levels\solo\ one */
	short players, maximum;
	boolean open, playing, compatible;
	/* (the game itself: its host's session key id and address, as advertised - two hosts may have one name) */
	unsigned char id[20];
};

/* a listed game's password as it is typed: the front ends' password line (the basic front end's ONLINE GAMES, Halo 3's
own XBOX LIVE GAMES). A game with a password is listed locked, by its host's key alone; the password opens its
invite (browser.h's browser_unlock_game), which joins it as any listed game's */
enum { H3_NET_PASSWORD_LENGTH = 32, H3_NET_ADDRESS_LENGTH = 96 };
struct h3_net_password
{
	boolean on;
	/* (the line types a host's address, DIRECT IP's: shown as typed while it is typed, as long as an address may be) */
	boolean address;
	char invite[80];             /* the locked row's */
	char text[H3_NET_ADDRESS_LENGTH + 1];
	short at;                    /* the caret */
	boolean wrong;               /* the last one tried was not it */
	short opened;                /* (tests: HALO_TEST_H3_PASSWORD's entry typed next) */
	boolean keys_held[64];
};
/* the line opened for a locked row's game, closed (its text wiped) */
void h3_net_password_open(struct h3_net_password *password, char const *invite);
/* the line opened for a host's address (DIRECT IP): typed and moved in as a password's, shown as typed */
void h3_net_address_open(struct h3_net_password *line);
void h3_net_password_close(struct h3_net_password *password);
/* each frame while it is open: the keyboard's characters and backspace, each once as its key goes down */
void h3_net_password_keys(struct h3_net_password *password);
/* a controller's: up and down change the caret's character, left and right move the caret */
void h3_net_password_letter(struct h3_net_password *password, short delta);
void h3_net_password_move(struct h3_net_password *password, short delta);
/* the text as the line shows it: a star for each character, the caret's own in brackets */
void h3_net_password_shown(struct h3_net_password const *password, char *out, long size);
/* the password tried: 1 it is the game's - its invite in code (80 bytes at least), the line closed; 0 it is not (the
line stays open, its text cleared); -1 the game is no longer listed (closed) */
int h3_net_password_try(struct h3_net_password *password, char *code, long size);

/* why the last join by an invite was refused, as the lists say it: the host's reason or this machine's own check's
(full, closed, another version; its files are not this machine's, its map is not here); "" when it was not refused */
char const *h3_net_join_refusal(void);

/* DIRECT IP: the game at a typed address (an address or host name, with a port or not) joined as this engine's own
DIRECT IP joins one (direct_join.h): looked for, and joined once heard, when the front ends open the custom games
lobby for it (h3_net_outside_join_take, h3_net_joined_by_address). FALSE with the reason in h3_net_address_status.
The address is never logged or shown again as it is. h3_net_join_saved: one of the addresses kept, by its place in
direct_join.h's list */
boolean h3_net_join_address(char const *text);
boolean h3_net_join_saved(short index);
/* whether a join by address is looking for its host; its last word ("" none); given up (B) */
boolean h3_net_address_looking(void);
char const *h3_net_address_status(void);
void h3_net_address_cancel(void);
/* whether the lobby's game was joined by its address */
boolean h3_net_joined_by_address(void);
/* the saved addresses' count and one's name as a list shows it (never the address) */
short h3_net_saved_count(void);
boolean h3_net_saved_name(short index, char *name, int size);

/* why a join was refused, for the front ends' own dialog: said (halo2_mode.c's halo2_mode_join_message - the host's
refusal, this machine's own check's - and the front ends, as a joined lobby's game goes; the same reason within a few
seconds is said once), and taken by the front end that is up, which shows it until it is read. Before, the system's
message box said it, beside the front end's own line */
void h3_net_refused_say(char const *text);
boolean h3_net_refused_take(char *text, long size);

short h3_net_mode(void);
/* a lobby hosted (LOCAL: split screen; SYSTEM LINK: the LAN's; H3_NET_LISTED: the internet's, announced on the game
list) with the game chosen; FALSE if no server could be made */
boolean h3_net_host(short mode, struct h3_net_game const *game);
/* whether this machine has a network the LAN can reach it on: FALSE with no address but loopback (Wi-Fi off, a network
namespace of its own), where a System Link lobby's own client finds the network down and the lobby ends at once */
boolean h3_net_network_available(void);
/* whether the lobby hosted is one for the game list, and how its listing stands, a line for the lobby ("" when it is
not one): listed, or why not */
boolean h3_net_hosting_listed(void);
char const *h3_net_listing_line(void);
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
/* the most players a lobby's header says it takes ("1 Player (16 max)"): co-op's 4 (H3_COOP_MAXIMUM_PLAYERS), else the
lobby's network game's own most as its host set it (a server's past 16 too); a game that set none, H3_NET_LOBBY_MOST
while it holds no more players; with no network game, H3_NET_LOBBY_MOST */
#define H3_NET_LOBBY_MOST 16
short h3_net_lobby_most(boolean coop);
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
