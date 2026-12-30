/*
H3_MAP_VARIANT_NET.C

(Halo 3 mode) The map variant a network game is played on, told by its host
to every machine that joins, so the machines need not each pick the same one.

A map variant is laid over the scenario's placements as the map opens
(h3_map_variant.c), and every machine makes the level's objects from that
at the same indices as the host's: a joiner on another variant (or on the
map as it is while the host plays one) has other objects than the host's,
and the network's objects disagree. So the variant has to be there before
the joiner opens the map, in the lobby, before the distributed netcode runs:
the entries ride the machines' connection streams there, as the lobby's
emblems and appearances do (h2_emblem_net.c), under the Forge edits' kind
(_distributed_message_h3_forge_edits, 92) with operations of their own.

- The host tells each machine of its game, as it is seen in the game's
  record, the variant file of the game's map once (and again when the file
  changes): the file's bytes in pieces, then an end that names it. No
  variant: the end alone, size 0 - the joiner plays the map as it is.
- A joiner that has heard no end within a moment of reaching the lobby asks
  for it (a host that missed it, a machine whose push went before it was
  listening); asked, the host tells it again.
- The joiner keeps the file in the Forge folder's "network" folder (the
  host's file's name) and plays the host's variant in place of its own
  choice (h3_map_variant_host_set) while it is in that game; out of it, its
  own choice again. The file is checked against the hash the host sent.

The entries, 64 bytes each, little endian:
	0	operation: 0x30 a joiner's asking, 0x31 a piece, 0x32 the end
	1	version (1)
	4	the file's size (0: none)
	8	(a piece) where in the file the piece starts
	12	the file's hash (FNV-1a, 32 bits)
	16	(a piece) up to 48 of the file's bytes; (the end) the file's name,
		ended by a zero; (an asking) the map's name as the game's record has it
A Halo CE build, or a Halo 1 game in this one, never sends or reads them.
*/

#include "cseries.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "bungie_net/common/message_header.h"
#include "h3_map_variant.h"
#include "h3_level.h"
#include "network_distributed.h"
#include "network_wire.h"
#include "halo2_mode.h"
#include "../../src/port_folders.h"
#include "../../src/posix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
const char *platform_folder(enum port_folder folder);
boolean network_distributed_client_send_reliably(void *message, word size);
boolean network_distributed_server_send_to_machine_reliably(long machine_index, void *message, word size);
int network_distributed_share_widen(boolean hosting, void const *message, int size, void *out, int room);
int network_distributed_share_narrow(boolean hosting, void const *message, int size, void *out, int room);

/* ---------- constants */

enum
{
	H3MVNET_ENTRY_SIZE = 64,
	H3MVNET_ENTRIES = 8,
	H3MVNET_VERSION = 1,
	H3MVNET_ASK = 0x30,
	H3MVNET_PIECE = 0x31,
	H3MVNET_END = 0x32,
	H3MVNET_DATA = 16,
	H3MVNET_PIECE_SIZE = H3MVNET_ENTRY_SIZE - H3MVNET_DATA,
	/* (the largest file told: the Collection's are some 16 KB) */
	H3MVNET_MOST = 0x10000,
	/* (network_game_globals.c's client states: searching, joining, pregame, ingame) */
	H3MVNET_CLIENT_PREGAME = 2,
	H3MVNET_CLIENT_INGAME = 3,
	/* (a joiner: how long in the lobby before it asks, and asks again) */
	H3MVNET_ASK_AFTER_MS = 750,
	H3MVNET_ASK_AGAIN_MS = 2000,
	/* (the host: how often its variant's file is looked for again) */
	H3MVNET_LOOK_MS = 1000,
	H3MVNET_MACHINES = 128,
};

/* ---------- structures */

struct h3mvnet_message
{
	struct distributed_message_header header;
	unsigned char entries[H3MVNET_ENTRIES][H3MVNET_ENTRY_SIZE];
};

/* ---------- globals */

static struct
{
	/* (the host) the game's map and its variant's file, as last looked for */
	char map[64];
	char file[900];
	unsigned char *bytes;
	unsigned long size, hash;
	boolean have, found;
	unsigned long looked_at;
	/* (the host) what each machine of the game was told: the hash and map, told TRUE */
	struct
	{
		boolean told;
		unsigned long hash;
		char map[64];
	} machines[H3MVNET_MACHINES];
	/* (a joiner) the file as it comes; the end heard (for this game); when it asked; the host's variant set */
	unsigned char *incoming;
	unsigned long incoming_size, incoming_hash, incoming_received;
	boolean heard, kept;
	unsigned long heard_hash, heard_size;
	unsigned long in_lobby_since, asked_at;
	boolean in_lobby;
	boolean overriding;
	char heard_name[48];
} h3mvnet;

/* ---------- private code */

/* (a file by its path on this machine: the paths here are host paths, not the game's) */
static FILE *h3mvnet_open(char const *path, char const *mode)
{
#ifdef _WIN32
	return fopen(path, mode);
#else
#pragma push_macro("fopen")
#undef fopen
	return fopen(path, mode);
#pragma pop_macro("fopen")
#endif
}

static void h3mvnet_put32(unsigned char *p, unsigned long value)
{
	p[0] = (unsigned char)value;
	p[1] = (unsigned char)(value >> 8);
	p[2] = (unsigned char)(value >> 16);
	p[3] = (unsigned char)(value >> 24);
}

static unsigned long h3mvnet_get32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static unsigned long h3mvnet_hash(unsigned char const *bytes, unsigned long size)
{
	unsigned long hash = 2166136261UL;
	unsigned long i;

	for (i = 0; i < size; i++)
	{
		hash ^= bytes[i];
		hash = (hash * 16777619UL) & 0xFFFFFFFFUL;
	}
	return hash;
}

/* a map's name as a cache names it: the record's path's last part, no ".map" */
static void h3mvnet_map_leaf(char const *name, char *out, size_t size)
{
	char const *leaf = name;
	char const *p;
	size_t length;

	for (p = name; *p; p++)
	{
		if (*p == '\\' || *p == '/')
			leaf = p + 1;
	}
	snprintf(out, size, "%s", leaf);
	length = strlen(out);
	if (length > 4 && !strcasecmp(out + length - 4, ".map"))
		out[length - 4] = 0;
}

static boolean h3mvnet_wanted(void)
{
	return halo2_mode_game() == 3 && !network_wire_crossplay() && network_game_get_game() != NULL;
}

static void h3mvnet_send(struct h3mvnet_message *message, short count, long machine_index)
{
	word size = (word)(sizeof(message->header) + (size_t)count * H3MVNET_ENTRY_SIZE);
	byte wide[sizeof(*message) + 64];
	int wide_size;
	word header = 0;

	if (count <= 0)
		return;
	build_message_header(&header, size, 2, 0);
	memcpy(&message->header.header, &header, sizeof(header));
	message->header.type = _distributed_message_h3_forge_edits;
	message->header.count = (byte)count;
	message->header.game_time = 0;
	wide_size = network_distributed_share_widen(machine_index != NONE, message, (int)size, wide, (int)sizeof(wide));
	if (!wide_size)
		return;
	if (machine_index == NONE)
		network_distributed_client_send_reliably(wide, (word)wide_size);
	else
		network_distributed_server_send_to_machine_reliably(machine_index, wide, (word)wide_size);
}

static unsigned char *h3mvnet_entry(struct h3mvnet_message *message, short *count, unsigned char operation, long machine_index)
{
	unsigned char *entry;

	if (*count >= H3MVNET_ENTRIES)
	{
		h3mvnet_send(message, *count, machine_index);
		*count = 0;
	}
	entry = message->entries[(*count)++];
	memset(entry, 0, H3MVNET_ENTRY_SIZE);
	entry[0] = operation;
	entry[1] = H3MVNET_VERSION;
	return entry;
}

/* (the host) the game's map's variant file read again when the map changed or a moment has passed */
static void h3mvnet_host_look(char const *map, unsigned long now)
{
	char file[900];
	boolean have;

	if (!strcmp(map, h3mvnet.map) && h3mvnet.looked_at && now - h3mvnet.looked_at < H3MVNET_LOOK_MS)
		return;
	h3mvnet.looked_at = now;
	have = h3_map_variant_file(map, h3_maps_directory_of(map), file, sizeof(file));
	if (!strcmp(map, h3mvnet.map) && have == h3mvnet.found && (!have || !strcmp(file, h3mvnet.file)))
		return;
	h3mvnet.found = have;
	snprintf(h3mvnet.map, sizeof(h3mvnet.map), "%s", map);
	snprintf(h3mvnet.file, sizeof(h3mvnet.file), "%s", have ? file : "");
	h3mvnet.have = FALSE;
	h3mvnet.size = 0;
	h3mvnet.hash = 0;
	if (have)
	{
		FILE *stream = h3mvnet_open(file, "rb");
		long length = -1;

		if (stream && fseek(stream, 0, SEEK_END) == 0)
			length = ftell(stream);
		if (stream && length > 0 && length <= H3MVNET_MOST && fseek(stream, 0, SEEK_SET) == 0)
		{
			if (!h3mvnet.bytes)
				h3mvnet.bytes = malloc(H3MVNET_MOST);
			if (h3mvnet.bytes && fread(h3mvnet.bytes, 1, (size_t)length, stream) == (size_t)length)
			{
				h3mvnet.size = (unsigned long)length;
				h3mvnet.hash = h3mvnet_hash(h3mvnet.bytes, h3mvnet.size);
				h3mvnet.have = TRUE;
			}
		}
		if (stream)
			fclose(stream);
		if (!h3mvnet.have)
			platform_log("h3 map variant net: %s: the variant's file %s is not read (%ld bytes): the joiners play the map as it is",
				map, file, length);
	}
	platform_log("h3 map variant net: %s: the joiners are told %s%s%s", map, h3mvnet.have ? "the variant " : "no variant",
		h3mvnet.have ? file : "", h3mvnet.have ? "" : " (the map as it is)");
}

/* (the host) its variant's file to a machine: its pieces, then the end */
static void h3mvnet_host_tell(long machine_index)
{
	struct h3mvnet_message message;
	short count = 0;
	unsigned long offset;
	unsigned char *entry;
	char const *leaf = h3mvnet.file;
	char const *p;

	for (offset = 0; h3mvnet.have && offset < h3mvnet.size; offset += H3MVNET_PIECE_SIZE)
	{
		unsigned long piece = h3mvnet.size - offset < H3MVNET_PIECE_SIZE ? h3mvnet.size - offset : H3MVNET_PIECE_SIZE;

		entry = h3mvnet_entry(&message, &count, H3MVNET_PIECE, machine_index);
		h3mvnet_put32(entry + 4, h3mvnet.size);
		h3mvnet_put32(entry + 8, offset);
		h3mvnet_put32(entry + 12, h3mvnet.hash);
		memcpy(entry + H3MVNET_DATA, h3mvnet.bytes + offset, piece);
	}
	for (p = h3mvnet.file; *p; p++)
	{
		if (*p == '/' || *p == '\\')
			leaf = p + 1;
	}
	entry = h3mvnet_entry(&message, &count, H3MVNET_END, machine_index);
	h3mvnet_put32(entry + 4, h3mvnet.have ? h3mvnet.size : 0);
	h3mvnet_put32(entry + 12, h3mvnet.have ? h3mvnet.hash : 0);
	snprintf((char *)entry + H3MVNET_DATA, H3MVNET_PIECE_SIZE, "%s", h3mvnet.have ? leaf : "");
	h3mvnet_send(&message, count, machine_index);
	if (machine_index >= 0 && machine_index < H3MVNET_MACHINES)
	{
		h3mvnet.machines[machine_index].told = TRUE;
		h3mvnet.machines[machine_index].hash = h3mvnet.have ? h3mvnet.hash : 0;
		snprintf(h3mvnet.machines[machine_index].map, sizeof(h3mvnet.machines[machine_index].map), "%s", h3mvnet.map);
	}
	platform_log("h3 map variant net: machine %ld told the map variant of %s: %s (%lu bytes)", machine_index, h3mvnet.map,
		h3mvnet.have ? leaf : "none", h3mvnet.have ? h3mvnet.size : 0UL);
}

static void h3mvnet_host_tick(struct network_game *game, unsigned long now)
{
	char map[64];
	boolean present[H3MVNET_MACHINES];
	long own = NONE;
	short k;

	if (global_network_game_client_get())
		own = network_game_client_get_machine_index(global_network_game_client_get());
	h3mvnet_map_leaf(game->map.name, map, sizeof(map));
	if (!map[0])
		return;
	h3mvnet_host_look(map, now);
	memset(present, 0, sizeof(present));
	for (k = 0; k < game->machine_count && k < HALO_PORT_MAXIMUM_NETWORK_MACHINES; k++)
	{
		long machine_index = (long)(unsigned char)game->machines[k].machine_index;

		if (machine_index < 0 || machine_index >= H3MVNET_MACHINES || machine_index == own)
			continue;
		present[machine_index] = TRUE;
		if (h3mvnet.machines[machine_index].told && h3mvnet.machines[machine_index].hash == (h3mvnet.have ? h3mvnet.hash : 0) &&
			!strcmp(h3mvnet.machines[machine_index].map, h3mvnet.map))
		{
			continue;
		}
		h3mvnet_host_tell(machine_index);
	}
	/* (a machine gone: the next one at its index is told afresh) */
	for (k = 0; k < H3MVNET_MACHINES; k++)
	{
		if (!present[k])
			h3mvnet.machines[k].told = FALSE;
	}
}

/* (a joiner) the host's variant set from the end heard: the file kept, or none */
static void h3mvnet_joiner_end(unsigned char const *entry)
{
	unsigned long size = h3mvnet_get32(entry + 4);
	unsigned long hash = h3mvnet_get32(entry + 12);
	char name[H3MVNET_PIECE_SIZE];
	char leaf[H3MVNET_PIECE_SIZE + 8], folder[900], path[1000];
	char const *forge = platform_folder(_port_folder_forge);
	boolean ingame = global_network_game_client_get() &&
		network_game_client_get_state(global_network_game_client_get(), NULL) == H3MVNET_CLIENT_INGAME;

	memcpy(name, entry + H3MVNET_DATA, sizeof(name));
	name[sizeof(name) - 1] = 0;
	h3mvnet.heard = TRUE;
	h3mvnet.kept = FALSE;
	h3mvnet.heard_hash = hash;
	h3mvnet.heard_size = size;
	snprintf(h3mvnet.heard_name, sizeof(h3mvnet.heard_name), "%s", name);
	if (!size)
	{
		h3_map_variant_host_set("");
		h3mvnet.overriding = TRUE;
		h3mvnet.kept = TRUE;
		platform_log("h3 map variant net: the host plays no map variant: this machine plays the map as it is%s",
			ingame ? " (heard after the level loaded: from its next load)" : "");
		return;
	}
	if (size > H3MVNET_MOST || !h3mvnet.incoming || h3mvnet.incoming_size != size || h3mvnet.incoming_hash != hash ||
		h3mvnet.incoming_received < size || h3mvnet_hash(h3mvnet.incoming, size) != hash)
	{
		platform_log("h3 map variant net: the host's map variant %s (%lu bytes) did not come whole (%lu here): this machine's own "
			"choice is played", name, size, h3mvnet.incoming_received);
		return;
	}
	/* (kept by the host's file's name: only plain characters of it, as .mvar; its hash when nothing is left) */
	{
		size_t k, length = 0;

		for (k = 0; name[k] && length + 1 < sizeof(leaf); k++)
		{
			char c = name[k];

			if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
				(c == '.' && length > 0))
			{
				leaf[length++] = c;
			}
		}
		leaf[length] = 0;
		if (length > 5 && !strcasecmp(leaf + length - 5, ".mvar"))
			leaf[length - 5] = 0;
		if (!leaf[0])
			snprintf(leaf, sizeof(leaf), "%08lx", hash);
	}
	if (!forge || !forge[0])
	{
		platform_log("h3 map variant net: the host's map variant %s is not kept (no Forge folder): this machine's own choice is played",
			name);
		return;
	}
	snprintf(folder, sizeof(folder), "%s/network", forge);
	posix_make_directory(forge);
	posix_make_directory(folder);
	snprintf(path, sizeof(path), "%s/%s.mvar", folder, leaf);
	{
		FILE *stream = h3mvnet_open(path, "wb");
		boolean written = stream && fwrite(h3mvnet.incoming, 1, size, stream) == size;

		if (stream && fclose(stream) != 0)
			written = FALSE;
		if (!written)
		{
			platform_log("h3 map variant net: the host's map variant %s is not written to %s: this machine's own choice is played",
				name, path);
			return;
		}
	}
	h3_map_variant_host_set(path);
	h3mvnet.overriding = TRUE;
	h3mvnet.kept = TRUE;
	platform_log("h3 map variant net: the host's map variant %s (%lu bytes, hash %08lx) kept as %s: played%s", name, size,
		hash, path, ingame ? " (heard after the level loaded: from its next load)" : " as the level loads");
}

static void h3mvnet_joiner_heard(unsigned char const *entry)
{
	unsigned long size = h3mvnet_get32(entry + 4);
	unsigned long offset = h3mvnet_get32(entry + 8);
	unsigned long hash = h3mvnet_get32(entry + 12);

	if (entry[0] == H3MVNET_END)
	{
		h3mvnet_joiner_end(entry);
		return;
	}
	if (entry[0] != H3MVNET_PIECE || !size || size > H3MVNET_MOST || offset >= size)
		return;
	if (!h3mvnet.incoming)
		h3mvnet.incoming = malloc(H3MVNET_MOST);
	if (!h3mvnet.incoming)
		return;
	/* (a new file: from its first piece) */
	if (h3mvnet.incoming_size != size || h3mvnet.incoming_hash != hash || offset == 0)
	{
		if (offset != 0)
			return;
		h3mvnet.incoming_size = size;
		h3mvnet.incoming_hash = hash;
		h3mvnet.incoming_received = 0;
	}
	if (offset != h3mvnet.incoming_received)
		return;
	{
		unsigned long piece = size - offset < H3MVNET_PIECE_SIZE ? size - offset : H3MVNET_PIECE_SIZE;

		memcpy(h3mvnet.incoming + offset, entry + H3MVNET_DATA, piece);
		h3mvnet.incoming_received = offset + piece;
	}
}

static void h3mvnet_joiner_tick(struct network_game *game, unsigned long now)
{
	struct network_game_client *client = global_network_game_client_get();
	short state = network_game_client_get_state(client, NULL);

	if (state != H3MVNET_CLIENT_PREGAME && state != H3MVNET_CLIENT_INGAME)
		return;
	if (state == H3MVNET_CLIENT_PREGAME && !h3mvnet.in_lobby)
	{
		h3mvnet.in_lobby = TRUE;
		h3mvnet.in_lobby_since = now;
	}
	/* (no end heard a moment into the lobby: asked for) */
	if (state == H3MVNET_CLIENT_PREGAME && !h3mvnet.heard && network_game_client_get_machine_index(client) >= 0 &&
		now - h3mvnet.in_lobby_since >= H3MVNET_ASK_AFTER_MS && (!h3mvnet.asked_at || now - h3mvnet.asked_at >= H3MVNET_ASK_AGAIN_MS))
	{
		struct h3mvnet_message message;
		short count = 0;
		unsigned char *entry = h3mvnet_entry(&message, &count, H3MVNET_ASK, NONE);

		snprintf((char *)entry + H3MVNET_DATA, H3MVNET_PIECE_SIZE, "%s", game->map.name);
		h3mvnet_send(&message, count, NONE);
		platform_log("h3 map variant net: the host asked for its map variant (%s)%s", game->map.name,
			h3mvnet.asked_at ? " again" : "");
		h3mvnet.asked_at = now;
	}
}

/* ---------- public code */

/* (halo2_mode.c, each pass of the main loop) the host tells its machines its map variant; a joiner asks for it,
and goes back to its own choice once out of the game */
void h3_map_variant_net_tick(void)
{
	struct network_game *game;
	unsigned long now = system_milliseconds();

	if (!h3mvnet_wanted())
	{
		/* (out of any game: this machine's own choice again; the next game's told afresh) */
		if (h3mvnet.overriding)
		{
			h3_map_variant_host_clear();
			platform_log("h3 map variant net: out of the host's game: this machine's own map variant choice again");
		}
		h3mvnet.overriding = FALSE;
		h3mvnet.heard = FALSE;
		h3mvnet.kept = FALSE;
		h3mvnet.in_lobby = FALSE;
		h3mvnet.asked_at = 0;
		h3mvnet.incoming_received = 0;
		memset(h3mvnet.machines, 0, sizeof(h3mvnet.machines));
		h3mvnet.map[0] = 0;
		h3mvnet.looked_at = 0;
		return;
	}
	game = network_game_get_game();
	if (global_network_game_server_get())
	{
		h3mvnet_host_tick(game, now);
		return;
	}
	if (global_network_game_client_get())
		h3mvnet_joiner_tick(game, now);
}

/* (h2_emblem_net.c's h2_emblem_net_lobby_message: a machine's stream message, machine_index NONE on a joiner) TRUE
if it was a map variant's entries (taken or dropped) */
boolean h3_map_variant_net_message(long machine_index, void const *message, long size)
{
	byte narrow[sizeof(struct h3mvnet_message) + 64];
	struct distributed_message_header const *header;
	unsigned char const *entries;
	int narrow_size;
	short k;

	if (halo2_mode_game() != 3 || size < (long)sizeof(struct distributed_message_header) || size > (long)sizeof(narrow))
		return FALSE;
	narrow_size = network_distributed_share_narrow(machine_index != NONE, message, (int)size, narrow, (int)sizeof(narrow));
	if (narrow_size < (int)(sizeof(struct distributed_message_header) + H3MVNET_ENTRY_SIZE))
		return FALSE;
	header = (struct distributed_message_header const *)narrow;
	entries = narrow + sizeof(*header);
	/* (the Forge edits' own entries go on to the game's netcode) */
	if (header->type != _distributed_message_h3_forge_edits || entries[0] < H3MVNET_ASK || entries[0] > H3MVNET_END)
		return FALSE;
	if (header->count > H3MVNET_ENTRIES || narrow_size < (int)(sizeof(*header) + (size_t)header->count * H3MVNET_ENTRY_SIZE))
		return TRUE;
	for (k = 0; k < header->count; k++)
	{
		unsigned char const *entry = entries + (size_t)k * H3MVNET_ENTRY_SIZE;

		if (machine_index != NONE)
		{
			/* (the host: a joiner's asking answered as the host next looks over its machines) */
			if (entry[0] == H3MVNET_ASK && global_network_game_server_get() && machine_index >= 0 && machine_index < H3MVNET_MACHINES)
			{
				h3mvnet.machines[machine_index].told = FALSE;
				platform_log("h3 map variant net: machine %ld asked for the map variant", machine_index);
			}
		}
		else if (!global_network_game_server_get() && entry[0] != H3MVNET_ASK)
		{
			h3mvnet_joiner_heard(entry);
		}
	}
	return TRUE;
}

/* (a joiner, the Forge game's start: forge_network.inc) the host's variant as this machine plays it - its hash, 0 for
none (also when the host's file was heard but not kept); FALSE when nothing was heard from the host */
boolean h3_map_variant_net_heard(unsigned long *hash)
{
	if (hash)
		*hash = h3mvnet.heard && h3mvnet.kept && h3mvnet.heard_size ? h3mvnet.heard_hash : 0;
	return h3mvnet.heard;
}

/* (the host, forge_network.inc) its variant's hash as told, 0 for none */
unsigned long h3_map_variant_net_told_hash(void)
{
	return h3mvnet.have ? h3mvnet.hash : 0;
}
