/*
OPENSAUCE_SESSION.C

The network session a map loads in, for OpenSauce's maps
(opensauce_maps_session_now, opensauce_maps.h): whether this machine hosts a
game the internet may join (Online Games, online co-op, a dedicated server:
p2p_set_hosting_allowed), or has joined a host on the internet (a public
address, or an internet peer reached through the tunnel, whose game address
is a virtual one: p2p_peer_public_address, which takes it in the network's
byte order, as a socket holds it, where the game's transport keeps it in
this machine's). System link and offline play are neither. Without the
game list (--no-game-browser) there is no internet play, so no session is
an online one.

And what an OpenSauce map played online needs of it: whether this machine
hosts them online (a dedicated server's opensauce_maps setting), whether the
game hosted on one is played only between Delta machines (an OpenSauce map
whose header asks for something, hosted for the internet:
network_server_manager.c drops the others), and whether a joined host's map
is this machine's file (Delta Peer's MAP, delta_peer_game.c).
*/

#include "cseries.h"
#include "opensauce_maps.h"

#include <stdio.h>
#include <string.h>

#if defined(OPENSAUCE_MAPS) && defined(HALO_GAME_BROWSER)

#include "bungie_net/network/transport.h"
#include "memory/byte_swapping.h"
#include "networking/network_game_globals.h"
#include "networking/network_client_manager.h"
#include "../../../../linux/game/network_rules.h"
#include "halo_map_families.h"
#include "main/main.h"
#include "opensauce.h"
#include "../../../../linux/game/content_map_header.h"
#include "../../../../linux/src/p2p.h"

/* (delta_peer_game.c's, port/linux/src/delta_peer.h) */
int delta_peer_game_host_map_state(const char *map_name);
/* (the platform layer's, platform.h: an Xbox path's file on this machine,
opened by that path) */
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
FILE *platform_host_fopen(const char *path, const char *mode);

static int opensauce_online_hosting;

void opensauce_maps_set_online_hosting(
	int on)
{
	opensauce_online_hosting = on ? 1 : 0;
}

int opensauce_maps_online_hosting(
	void)
{
	return opensauce_online_hosting;
}

/* a Halo PC map's file, by its name (<file>@ce, ...): its header's first
bytes, to OpenSauce's block's end, into header. FALSE if it is no such map's
or they can't be read */
static boolean opensauce_session_map_header(
	char const *map_name,
	unsigned char *header,
	unsigned long size)
{
	char file[64], path[384], host_path[1024];
	short family;
	FILE *stream;
	boolean read;

	if (!map_name || !map_name[0])
		return FALSE;
	family = map_family_parse(map_name, file, (long)sizeof(file));
	if (family == _map_family_xbox || family == _map_family_pack || !file[0] ||
		!map_family_find(family, file, path, (long)sizeof(path)))
	{
		return FALSE;
	}
	platform_translate_path(path, host_path, sizeof(host_path));
	stream = platform_host_fopen(host_path, "rb");
	if (!stream)
		return FALSE;
	read = fread(header, 1, size, stream) == size;
	fclose(stream);
	return read;
}

/* a Halo PC map's file, by its name: its OpenSauce header's flags (0: none,
or no such header) and whether it is a multiplayer map. FALSE if it is no
such map's or its header can't be read */
static boolean opensauce_session_map_flags(
	char const *map_name,
	unsigned short *flags,
	boolean *multiplayer)
{
	unsigned char header[OPENSAUCE_HEADER_OFFSET + 8];

	*flags = 0;
	*multiplayer = FALSE;
	if (!opensauce_session_map_header(map_name, header, sizeof(header)))
		return FALSE;
	*multiplayer = content_u16le(header + CONTENT_MAP_TYPE_OFFSET) == CONTENT_MAP_TYPE_MULTIPLAYER;
	if (opensauce_maps_header_local_only(header))
	{
		unsigned char const *yelo = header + OPENSAUCE_HEADER_OFFSET;

		*flags = (unsigned short)(yelo[6] | (yelo[7] << 8));
	}
	return TRUE;
}

int opensauce_maps_named_flagged(
	char const *map_name)
{
	unsigned short flags;
	boolean multiplayer;

	return opensauce_session_map_flags(map_name, &flags, &multiplayer) && flags;
}

int config_boolean(char const *name);
void platform_log(const char *format, ...);

/* whether a Halo PC map's file (<file>@ce, ...) is an OpenSauce campaign
map: OpenSauce's header block, and a solo scenario */
static boolean opensauce_session_campaign_map(
	char const *map_name)
{
	unsigned char header[OPENSAUCE_HEADER_OFFSET + 8];
	struct content_map_info info;

	return opensauce_session_map_header(map_name, header, sizeof(header)) &&
		content_map_probe(header, sizeof(header), &info) && info.opensauce == 1 &&
		info.type == CONTENT_MAP_TYPE_CAMPAIGN;
}

int opensauce_maps_cooperative_level(
	char const *map_name)
{
	if (!config_boolean("network.opensauce_coop") || !opensauce_session_campaign_map(map_name))
		return 0;
	platform_log("opensauce: %.63s hosted for co-op (network.opensauce_coop): its scripts, transforms and "
		"grenade counts are not all kept in step yet", map_name);
	return 1;
}

int opensauce_maps_join_refusal(
	char const *map_name,
	char *text,
	int size)
{
	struct opensauce_maps_session session;
	unsigned short flags;
	boolean multiplayer;
	char file[64];

	if (!map_name || !text || size <= 0)
		return 0;
	opensauce_maps_session_now(&session);
	if (!session.joined || session.host_on_lan || session.host_map != _opensauce_host_map_different)
		return 0;
	/* (this machine's file an OpenSauce map's alone: a missing map, or
	another map's file, keeps the game's own words) */
	if (!opensauce_session_map_flags(map_name, &flags, &multiplayer) || !flags)
		return 0;
	map_family_parse(map_name, file, (long)sizeof(file));
	snprintf(text, (size_t)size, "You need this exact version of %.63s.", file[0] ? file : map_name);
	return 1;
}

int opensauce_maps_host_needs_delta(
	char const *map_name)
{
	static char last_name[64];
	static boolean last_flagged;
	struct opensauce_maps_session session;

	/* (only with the setting on: off, the host's games are main's, whatever
	map a vote, the playlist or sv_map names before it loads) */
	if (!map_name || !map_name[0] || !opensauce_online_hosting)
		return 0;
	opensauce_maps_session_now(&session);
	if (!session.hosting || !session.hosting_internet)
		return 0;
	/* (asked each frame for each machine: the last map's kept, by its name) */
	if (!last_name[0] || strncmp(last_name, map_name, sizeof(last_name) - 1))
	{
		unsigned short flags;
		boolean multiplayer;

		last_flagged = opensauce_session_map_flags(map_name, &flags, &multiplayer) && flags;
		strncpy(last_name, map_name, sizeof(last_name) - 1);
		last_name[sizeof(last_name) - 1] = 0;
	}
	return last_flagged ? 1 : 0;
}

void opensauce_maps_session_now(
	struct opensauce_maps_session *session)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game_client *client = global_network_game_client_get();

	memset(session, 0, sizeof(*session));
	if (server)
	{
		session->hosting = TRUE;
		session->hosting_internet = p2p_hosting_internet() ? TRUE : FALSE;
		session->online_hosting = opensauce_online_hosting ? TRUE : FALSE;
	}
	else if (client)
	{
		struct transport_address host;
		unsigned long address;

		memset(&host, 0, sizeof(host));
		network_game_client_get_remote_server_address(client, &host);
		address = host.address.ipv4_address;
		session->joined = TRUE;
		session->host_on_lan = network_rules_address_joins_as_lan((uint32_t)address) &&
			!p2p_peer_public_address(NETWORK_SWAP4(address));
		/* (the host's map, for a game joined from the internet: what Delta
		Peer's MAP says of it) */
		if (!session->host_on_lan)
		{
			char const *map_name = main_get_multiplayer_map_name();

			switch (delta_peer_game_host_map_state(map_name))
			{
			case 0: session->host_map = _opensauce_host_map_pending; break;
			case 1: session->host_map = _opensauce_host_map_same; break;
			case 2: session->host_map = _opensauce_host_map_different; break;
			default: session->host_map = _opensauce_host_map_none; break;
			}
		}
	}
}

#else

#if defined(OPENSAUCE_MAPS)
void opensauce_maps_session_now(
	struct opensauce_maps_session *session)
{
	memset(session, 0, sizeof(*session));
}
#endif

/* (no internet play, or no OpenSauce maps: none hosted or joined online) */
void opensauce_maps_set_online_hosting(
	int on)
{
	(void)on;
}

int opensauce_maps_online_hosting(
	void)
{
	return 0;
}

int opensauce_maps_host_needs_delta(
	char const *map_name)
{
	(void)map_name;
	return 0;
}

int opensauce_maps_named_flagged(
	char const *map_name)
{
	(void)map_name;
	return 0;
}

int opensauce_maps_cooperative_level(
	char const *map_name)
{
	(void)map_name;
	return 0;
}

int opensauce_maps_join_refusal(
	char const *map_name,
	char *text,
	int size)
{
	(void)map_name;
	(void)text;
	(void)size;
	return 0;
}

#endif
