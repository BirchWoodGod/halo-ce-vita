/* HALO2_MENU_PORT.H
	(port) Included by Project Ark's h2_menu.c (Halo 2's own front end,
	Halo 2 mode) after this engine's p2p.h, for what it took from Ark's own
	build that this engine has otherwise or not at all. Halo 2 mode plays
	offline and split screen for now: the menu's Xbox Live game browser
	lists nothing, hosts give out no join code, and its connection choice
	changes nothing (the system link one is the machine's own LAN). */
#ifndef HALO2_MENU_PORT_H
#define HALO2_MENU_PORT_H

/* the version its settings show */
#ifndef HALO_VITA_VERSION_SHOWN
#define HALO_VITA_VERSION_SHOWN "Chupathingy"
#endif

/* (Ark's p2p.h: its online lobby's listing, as the menu reads it; its id
the game list's whole invite, 64 digits - Ark's own lobby ids are 32 -,
since a join needs every digit of it: browser_join) */
#define P2P_CODE_SIZE 10
#define P2P_CODE_HIDDEN 1
#define P2P_LOBBY_JOIN_GONE (-2)
struct p2p_lobby_entry
{
	char id[65], name[33], map[33], gametype[25], rules[96], players_line[64];
	int players, maximum, score_limit, bots, compatible, version, own, locked, pc_map, halo2;
	/* (its game type's engine (game_engine.h's: 1 CTF ... 6 Bomb), whether
	it plays in teams, and whether a dedicated server hosts it) */
	int engine, teams, dedicated;
	/* (the round trip to its host in milliseconds, -1 not known; an
	estimate's, browser.h's ping_estimated) */
	int ping, ping_estimated;
	/* (the files its host plays, as its tag: "MCC", "Xbox", "360"; empty
	when not said - browser.h's browser_files_tag) */
	char files[8];
};
int h2_menu_offline_code(char *code, int size);
int h2_menu_offline_zero(void);
void h2_menu_offline_browse(int on);
int h2_menu_offline_entry(int index, struct p2p_lobby_entry *entry);
int h2_menu_offline_status(char *text, int size);
int h2_menu_offline_join(char const *id, char const *password);
#define p2p_hosting_code(code, size) h2_menu_offline_code(code, size)
#define p2p_hosting_code_state() h2_menu_offline_zero()
#define p2p_lobby_browse(on) h2_menu_offline_browse(on)
#define p2p_lobby_refresh() h2_menu_offline_browse(1)
#define p2p_lobby_entry(index, entry) h2_menu_offline_entry(index, entry)
#define p2p_lobby_join_state() h2_menu_offline_zero()
#define p2p_lobby_join(id, password) h2_menu_offline_join(id, password)
#define p2p_status(text, size) h2_menu_offline_status(text, size)

/* (Ark's network_connection.h: the connection the menus choose) */
#define NETWORK_CONNECTION_ONLINE 1
#define NETWORK_CONNECTION_WIFI 2
#define network_connection_choose(connection) ((void)(connection))

/* (Ark's main_set_map_name changes the map at the loop's next pass, as
this engine's needs asking for: main.c's main_halo2_map_change) */
void main_halo2_map_change(char const *map_name);
#define main_set_map_name(name) main_halo2_map_change(name)

#endif
