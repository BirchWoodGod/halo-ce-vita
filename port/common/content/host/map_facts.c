/*
MAP_FACTS.C

A multiplayer map's facts from its own file (map_facts.h): its header
(content_map_header.h), then its tag data, where the tag index names the
scenario and the scenario's blocks hold the rest. A Halo PC or Custom
Edition map's tag data is read from the file as it is; an Xbox map's (its
bytes past the header compressed, as the Xbox's and the packs' are) is
expanded from the start up to the end of its tag data, its bytes before the
tag data let go as they go. Chimera's compressed maps and MCC's are not read
(their size is still known).

The scenario's blocks (as Halo PC lays them out; the Xbox's are the same):
the vehicles (0x78 a placement: its palette entry, and at 0x5A a Custom
Edition placement's spawn flags, game_engine.c's), the vehicle palette (a tag
reference, 0x30 an entry), the player starting locations (their count) and
the netgame flags (0x94 a flag: its type at 0x10, CTF flag 0, oddball spawn
2, race track 3, hill 8).

Nothing in a map is trusted: every block's place and count is checked
against the tag data read, and a map that fails is NONE.
*/

#include "../../../linux/src/map_facts.h"
#include "../../../linux/src/platform.h"

#include "zlib_prefixed.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../linux/game/content_bytes.h"
#include "../../../linux/game/content_map_header.h"

/* ---------- constants */

enum
{
	/* the maps whose facts are kept */
	KEPT = 256,
	PATH_SIZE = 512,
	/* the most tag data read (a big Custom Edition map's is tens of MB) */
	MAXIMUM_TAG_DATA = 96 * 1024 * 1024,
	READ_CHUNK = 256 * 1024,

	TAG_ENTRY_SIZE = 0x20,
	TAG_ENTRY_NAME = 0x10,
	TAG_ENTRY_DATA = 0x14,
	TAG_REFERENCE_INDEX = 0x0C,
	/* (the scenario's blocks: count, then address) */
	SCENARIO_VEHICLES = 0x240,
	SCENARIO_VEHICLE_PALETTE = 0x24C,
	SCENARIO_PLAYERS = 0x354,
	SCENARIO_NETGAME_FLAGS = 0x378,
	SCENARIO_SIZE = 0x384,
	VEHICLE_SIZE = 0x78,
	VEHICLE_SPAWN_FLAGS = 0x5A,
	PALETTE_ENTRY_SIZE = 0x30,
	NETGAME_FLAG_SIZE = 0x94,
	NETGAME_FLAG_TYPE = 0x10,
	/* (more than any map has: a count past it is damage) */
	MAXIMUM_BLOCK_COUNT = 4096,
};

enum
{
	NETGAME_CTF_FLAG = 0,
	NETGAME_ODDBALL_SPAWN = 2,
	NETGAME_RACE_TRACK = 3,
	NETGAME_HILL = 8,
};

/* ---------- globals */

static struct
{
	struct entry
	{
		char path[PATH_SIZE];
		/* (the file's size when it was asked for: read again once it changes) */
		long long size;
		/* when it was asked for last (the thread reads the latest first) */
		unsigned int asked;
		int queued;
		struct map_facts facts;
	} entries[KEPT];
	unsigned int clock;
	int busy;
} facts_cache;

static pthread_mutex_t facts_lock = PTHREAD_MUTEX_INITIALIZER;

/* ---------- the parser */

struct tag_data
{
	const unsigned char *bytes;
	unsigned int size;
	unsigned int base;
};

/* an address's bytes (length of them), or NULL past the tag data */
static const unsigned char *at(const struct tag_data *data, unsigned int address, unsigned int length)
{
	unsigned int offset = address - data->base;

	if (address < data->base || offset > data->size || length > data->size - offset)
		return NULL;
	return data->bytes + offset;
}

/* a tag's name, by its index ("" none) */
static const char *tag_name(const struct tag_data *data, unsigned int tag_array, unsigned int tag_count,
	unsigned int tag_id)
{
	unsigned int index = tag_id & 0xFFFF;
	const unsigned char *entry, *name;
	unsigned int address, length;

	if (tag_id == 0xFFFFFFFFu || index >= tag_count)
		return "";
	entry = at(data, tag_array + index * TAG_ENTRY_SIZE, TAG_ENTRY_SIZE);
	if (!entry)
		return "";
	address = content_u32le(entry + TAG_ENTRY_NAME);
	name = at(data, address, 1);
	if (!name)
		return "";
	/* (it ends within the tag data) */
	for (length = 0; at(data, address + length, 1) && name[length]; length++)
	{
		if (length > 255)
			return "";
	}
	return at(data, address + length, 1) ? (const char *)name : "";
}

static int vehicle_kind(const char *name)
{
	if (strstr(name, "rwarthog") || strstr(name, "rocket"))
		return MAP_FACTS_ROCKET_WARTHOG;
	if (strstr(name, "warthog") || strstr(name, "puma"))
		return MAP_FACTS_WARTHOG;
	if (strstr(name, "banshee"))
		return MAP_FACTS_BANSHEE;
	if (strstr(name, "ghost"))
		return MAP_FACTS_GHOST;
	if (strstr(name, "scorpion") || strstr(name, "tank"))
		return MAP_FACTS_SCORPION;
	if (strstr(name, "turret") || strstr(name, "shade") || strstr(name, "gun"))
		return MAP_FACTS_TURRET;
	return MAP_FACTS_OTHER_VEHICLE;
}

/* a block of the scenario: its count and first element's bytes (count *
size of them); FALSE when its place is outside the tag data */
static int block(const struct tag_data *data, const unsigned char *scenario, unsigned int offset,
	unsigned int element_size, unsigned int *count, const unsigned char **elements)
{
	unsigned int address;

	*count = content_u32le(scenario + offset);
	address = content_u32le(scenario + offset + 4);
	*elements = NULL;
	if (!*count)
		return 1;
	if (*count > MAXIMUM_BLOCK_COUNT)
		return 0;
	*elements = at(data, address, *count * element_size);
	return *elements != NULL;
}

/* a map's tag data's facts (xbox_family: an Xbox map's rule for its
vehicles); 1 when its scenario was read */
static int parse_tags(const unsigned char *tags, unsigned int size, unsigned int tag_base, int xbox_family,
	struct map_facts *facts)
{
	struct tag_data data;
	const unsigned char *index, *entry, *scenario, *vehicles, *palette, *players, *flags;
	unsigned int tag_array, tag_count, scenario_id, vehicle_count, palette_count, player_count, flag_count;
	unsigned int element, type;
	int kinds[64];

	data.bytes = tags;
	data.size = size;
	data.base = tag_base;
	facts->scenario_read = 0;
	if (size < 16)
		return 0;
	index = tags;
	tag_array = content_u32le(index);
	scenario_id = content_u32le(index + 4);
	tag_count = content_u32le(index + 12);
	if (!tag_count || tag_count > 0x10000)
		return 0;
	entry = at(&data, tag_array + (scenario_id & 0xFFFF) * TAG_ENTRY_SIZE, TAG_ENTRY_SIZE);
	if (!entry || memcmp(entry, "rncs", 4))
		return 0;
	scenario = at(&data, content_u32le(entry + TAG_ENTRY_DATA), SCENARIO_SIZE);
	if (!scenario ||
		!block(&data, scenario, SCENARIO_VEHICLES, VEHICLE_SIZE, &vehicle_count, &vehicles) ||
		!block(&data, scenario, SCENARIO_VEHICLE_PALETTE, PALETTE_ENTRY_SIZE, &palette_count, &palette) ||
		!block(&data, scenario, SCENARIO_PLAYERS, 4, &player_count, &players) ||
		!block(&data, scenario, SCENARIO_NETGAME_FLAGS, NETGAME_FLAG_SIZE, &flag_count, &flags))
	{
		return 0;
	}
	facts->spawns = (int)player_count;
	/* (each palette entry's kind, by its tag's name) */
	for (element = 0; element < palette_count && element < 64; element++)
	{
		unsigned int id = content_u32le(palette + element * PALETTE_ENTRY_SIZE + TAG_REFERENCE_INDEX);

		kinds[element] = vehicle_kind(tag_name(&data, tag_array, tag_count, id));
	}
	for (element = 0; element < vehicle_count; element++)
	{
		const unsigned char *vehicle = vehicles + element * VEHICLE_SIZE;
		int palette_index = (int)(short)content_u16le(vehicle);
		unsigned int spawn_flags = content_u16le(vehicle + VEHICLE_SPAWN_FLAGS);
		int kind, game, any = 0;

		if (palette_index < 0 || palette_index >= (int)palette_count || palette_index >= 64)
			continue;
		kind = kinds[palette_index];
		for (game = 0; game < MAP_FACTS_GAME_TYPES; game++)
		{
			int placed;

			/* (the Xbox's maps: the multiplayer vehicles of its own, the
			globals' three and turrets, in every game type) */
			if (xbox_family)
				placed = kind != MAP_FACTS_ROCKET_WARTHOG && kind != MAP_FACTS_BANSHEE;
			/* (Halo PC's: by the placement's spawn flags; Race has none) */
			else
				placed = game == MAP_FACTS_RACE || ((spawn_flags >> game) & 1);
			if (placed)
			{
				facts->vehicles[game][kind]++;
				any = 1;
			}
		}
		if (any)
			facts->vehicles_any[kind]++;
	}
	facts->game_types = 1u << MAP_FACTS_SLAYER;
	for (element = 0; element < flag_count; element++)
	{
		type = content_u16le(flags + element * NETGAME_FLAG_SIZE + NETGAME_FLAG_TYPE);
		if (type == NETGAME_CTF_FLAG)
			facts->game_types |= 1u << MAP_FACTS_CTF;
		else if (type == NETGAME_ODDBALL_SPAWN)
			facts->game_types |= 1u << MAP_FACTS_ODDBALL;
		else if (type == NETGAME_RACE_TRACK)
			facts->game_types |= 1u << MAP_FACTS_RACE;
		else if (type == NETGAME_HILL)
			facts->game_types |= 1u << MAP_FACTS_KING;
	}
	facts->scenario_read = 1;
	return 1;
}

/* ---------- reading */

/* an Xbox map's tag data: its bytes past the header expanded up to it (the
bytes before let go) */
static unsigned char *expand_tag_data(FILE *stream, const struct content_map_info *map)
{
	unsigned char *in = malloc(READ_CHUNK), *out = malloc(READ_CHUNK);
	unsigned char *tags = malloc(map->tag_data_size);
	unsigned long long position = CONTENT_MAP_HEADER_SIZE;
	unsigned long long start = map->tag_data_offset, end = start + map->tag_data_size;
	z_stream inflater;
	int result = Z_OK, done = 0;

	memset(&inflater, 0, sizeof(inflater));
	if (!in || !out || !tags || fseek(stream, CONTENT_MAP_HEADER_SIZE, SEEK_SET) || inflateInit(&inflater) != Z_OK)
	{
		free(in);
		free(out);
		free(tags);
		return NULL;
	}
	while (!done)
	{
		unsigned long long produced, from, to;

		if (!inflater.avail_in)
		{
			size_t read = fread(in, 1, READ_CHUNK, stream);

			if (!read)
				break;
			inflater.next_in = in;
			inflater.avail_in = (uInt)read;
		}
		inflater.next_out = out;
		inflater.avail_out = READ_CHUNK;
		result = inflate(&inflater, Z_NO_FLUSH);
		if (result != Z_OK && result != Z_STREAM_END)
			break;
		produced = READ_CHUNK - inflater.avail_out;
		from = position > start ? position : start;
		to = position + produced < end ? position + produced : end;
		if (to > from)
			memcpy(tags + (from - start), out + (from - position), (size_t)(to - from));
		position += produced;
		if (position >= end)
			done = 1;
		else if (result == Z_STREAM_END)
			break;
	}
	inflateEnd(&inflater);
	free(in);
	free(out);
	if (!done)
	{
		free(tags);
		return NULL;
	}
	return tags;
}

/* a map's facts from its file (its size already known) */
static void read_facts(const char *host_path, struct map_facts *facts)
{
	unsigned char header[CONTENT_MAP_HEADER_SIZE];
	struct content_map_info map;
	unsigned char *tags = NULL;
	FILE *stream = fopen(host_path, "rb");

	if (!stream)
		return;
	if (fread(header, sizeof(header), 1, stream) == 1 && content_map_probe(header, sizeof(header), &map) &&
		map.type == CONTENT_MAP_TYPE_MULTIPLAYER && !map.compressed && map.tag_base &&
		map.tag_data_size >= 16 && map.tag_data_size <= MAXIMUM_TAG_DATA &&
		(map.family == CONTENT_MAP_FAMILY_XBOX || content_map_family_is_halo_pc(map.family)))
	{
		unsigned char first[2] = { 0, 0 };

		/* (an Xbox map's bytes past the header are compressed, zlib's
		0x78 first; one saved expanded, as a tool may, is read as it is) */
		if (map.family == CONTENT_MAP_FAMILY_XBOX && fread(first, 2, 1, stream) == 1 && first[0] == 0x78 &&
			((first[0] << 8) | first[1]) % 31 == 0)
		{
			tags = expand_tag_data(stream, &map);
		}
		else if ((unsigned long long)map.tag_data_offset + map.tag_data_size <= facts->file_size)
		{
			tags = malloc(map.tag_data_size);
			if (tags && (fseek(stream, (long)map.tag_data_offset, SEEK_SET) ||
				fread(tags, map.tag_data_size, 1, stream) != 1))
			{
				free(tags);
				tags = NULL;
			}
		}
		if (tags)
		{
			parse_tags(tags, map.tag_data_size, map.tag_base, map.family == CONTENT_MAP_FAMILY_XBOX,
				facts);
			free(tags);
		}
	}
	fclose(stream);
}

static void *read_thread(void *argument)
{
	(void)argument;
	for (;;)
	{
		struct entry *next = NULL;
		struct map_facts facts;
		char path[PATH_SIZE];
		int index;

		pthread_mutex_lock(&facts_lock);
		for (index = 0; index < KEPT; index++)
		{
			struct entry *entry = &facts_cache.entries[index];

			if (entry->queued && (!next || entry->asked > next->asked))
				next = entry;
		}
		if (!next)
		{
			facts_cache.busy = 0;
			pthread_mutex_unlock(&facts_lock);
			return NULL;
		}
		next->queued = 0;
		memcpy(path, next->path, sizeof(path));
		facts = next->facts;
		pthread_mutex_unlock(&facts_lock);

		read_facts(path, &facts);
		facts.state = MAP_FACTS_READY;

		pthread_mutex_lock(&facts_lock);
		/* (the entry still the path's: it may have been taken for another) */
		if (!strcmp(next->path, path))
			next->facts = facts;
		pthread_mutex_unlock(&facts_lock);
	}
}

/* ---------- public code */

int map_facts_get(const char *path, struct map_facts *facts)
{
	char host_path[PATH_SIZE];
	struct entry *entry = NULL, *oldest = NULL;
	long long size = -1;
	FILE *stream;
	int index, state;

	memset(facts, 0, sizeof(*facts));
	if (!path || !path[0])
		return MAP_FACTS_NONE;
	platform_translate_path(path, host_path, sizeof(host_path));
	stream = fopen(host_path, "rb");
	if (stream)
	{
		if (!fseek(stream, 0, SEEK_END))
			size = (long long)ftell(stream);
		fclose(stream);
	}
	if (size <= 0)
		return MAP_FACTS_NONE;
	pthread_mutex_lock(&facts_lock);
	facts_cache.clock++;
	for (index = 0; index < KEPT && !entry; index++)
	{
		struct entry *kept = &facts_cache.entries[index];

		if (!strcmp(kept->path, host_path))
			entry = kept;
		else if (!kept->queued && (!oldest || kept->asked < oldest->asked))
			oldest = kept;
	}
	if (entry && entry->size != size && !entry->queued)
	{
		/* (the file changed: read again) */
		entry->facts.state = MAP_FACTS_NONE;
	}
	if (!entry && oldest)
	{
		entry = oldest;
		memset(entry, 0, sizeof(*entry));
		snprintf(entry->path, sizeof(entry->path), "%s", host_path);
	}
	if (!entry)
	{
		pthread_mutex_unlock(&facts_lock);
		return MAP_FACTS_LOADING;
	}
	entry->asked = facts_cache.clock;
	if (entry->facts.state == MAP_FACTS_NONE && !entry->queued)
	{
		memset(&entry->facts, 0, sizeof(entry->facts));
		entry->size = size;
		entry->facts.state = MAP_FACTS_LOADING;
		entry->facts.file_size = size > 0xFFFFFFFFLL ? 0xFFFFFFFFu : (unsigned int)size;
		entry->queued = 1;
	}
	if (entry->queued && !facts_cache.busy)
	{
		pthread_t thread;
		pthread_attr_t attributes;

		pthread_attr_init(&attributes);
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		facts_cache.busy = !pthread_create(&thread, &attributes, read_thread, NULL);
		pthread_attr_destroy(&attributes);
	}
	*facts = entry->facts;
	state = entry->facts.state;
	pthread_mutex_unlock(&facts_lock);
	return state;
}
