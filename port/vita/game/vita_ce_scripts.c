/*
VITA_CE_SCRIPTS.C

An MCC Halo CE map's script nodes in an array of this game's size
(configure.py --vita-ce-maps; called by vita_ce_tags.c once the map's tags
are moved, before the game reads them).

MCC's maps keep the scenario's script syntax nodes in an array of 32767
(655,396 bytes), with the holes its compiler leaves; the game takes a
scenario's array only at its own size, 19001 nodes (hs.c), and ran such a
map with no scripts ("its size isn't a script node array's"). The nodes in
use are packed into an array of 19001, in place and in order, and every
link to one (a node's next, a call's first argument, a script's root, a
global's initializer) is made its new index. MCC's ten campaign levels use
5,593 to 18,837 nodes (a10 the most), so each fits.

A map with more nodes in use than the game has, or with a script taking
parameters (MCC's scripts may; none of its own levels' do), keeps its array
as it is, and the game runs it without its scripts, as before.

From Halo CE Vita v1.1.3 port/linux/game/cache_file_formats.c
(mcc_cea_script_nodes_pack).
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	MCC_SYNTAX_NODES = 32767,
	GAME_SYNTAX_NODES = 19001,
	/* a data array's header (memory/data.h), and a syntax node (hs.h) */
	DATA_ARRAY_HEADER_SIZE = 0x38,
	DATA_ARRAY_MAXIMUM_COUNT = 0x20,
	DATA_ARRAY_ELEMENT_SIZE = 0x22,
	DATA_ARRAY_FIRST_FREE = 0x2c,
	DATA_ARRAY_COUNT = 0x2e,
	DATA_ARRAY_ACTUAL_COUNT = 0x30,
	DATA_ARRAY_DATA = 0x34,
	SYNTAX_NODE_SIZE = 0x14,
	SYNTAX_NODE_FLAGS = 0x06,
	SYNTAX_NODE_NEXT = 0x08,
	SYNTAX_NODE_DATA = 0x10,
	SYNTAX_NODE_PRIMITIVE_FLAG = 1,
	/* (a script's parameter: a primitive global reference with bit 4) */
	SYNTAX_NODE_PARAMETER_FLAGS_MASK = 0x17,
	SYNTAX_NODE_PARAMETER_FLAGS = 0x15,
	/* the scenario's script syntax data (its size, and its address), its
	scripts and its globals (scenario_definitions.h) */
	SCENARIO_SYNTAX_DATA = 0x474,
	SCENARIO_SYNTAX_DATA_ADDRESS = 0x0c,
	SCENARIO_SCRIPTS = 0x49c,
	SCENARIO_GLOBALS = 0x4a8,
	SCENARIO_SIZE = 0x4b4,
	SCRIPT_SIZE = 0x5c,
	SCRIPT_ROOT = 0x24,
	SCRIPT_PARAMETERS = 0x50,
	GLOBAL_SIZE = 0x5c,
	GLOBAL_INITIALIZER = 0x28,
	NO_NODE = 0xffff,
};

/* ---------- private code */

static unsigned long u32_at(void const *bytes)
{
	uint32_t word;

	memcpy(&word, bytes, 4);
	return word;
}

static void u32_set(void *bytes, unsigned long word)
{
	uint32_t value = (uint32_t)word;

	memcpy(bytes, &value, 4);
}

static unsigned short u16_at(void const *bytes)
{
	uint16_t word;

	memcpy(&word, bytes, 2);
	return word;
}

static void u16_set(void *bytes, unsigned short word)
{
	memcpy(bytes, &word, 2);
}

/* a node's index (its place and its identifier) in the packed array, or
NONE when it names no node in use */
static unsigned long packed_index(unsigned long node_index, unsigned short const *packed, long node_count)
{
	unsigned long place = node_index & 0xffff;

	if (node_index == 0xffffffffUL || place >= (unsigned long)node_count || packed[place] == NO_NODE)
		return 0xffffffffUL;
	return (node_index & ~0xffffUL) | packed[place];
}

/* ---------- public code */

/* the map's tags (size bytes, moved to base) and its scenario's address */
void vita_ce_mcc_scripts(unsigned char *tags, unsigned long base, unsigned long size, unsigned long scenario_address)
{
	unsigned long const mcc_bytes = DATA_ARRAY_HEADER_SIZE + (unsigned long)MCC_SYNTAX_NODES * SYNTAX_NODE_SIZE;
	unsigned long const game_bytes = DATA_ARRAY_HEADER_SIZE + (unsigned long)GAME_SYNTAX_NODES * SYNTAX_NODE_SIZE;
	unsigned char *scenario, *array, *nodes, *elements;
	unsigned long array_address, count, address, index;
	unsigned short *packed;
	long node_count, node_index, packed_count = 0;

	if (scenario_address < base || scenario_address - base > size || size - (scenario_address - base) < SCENARIO_SIZE)
		return;
	scenario = tags + (scenario_address - base);
	if (u32_at(scenario + SCENARIO_SYNTAX_DATA) != mcc_bytes)
		return;
	array_address = u32_at(scenario + SCENARIO_SYNTAX_DATA + SCENARIO_SYNTAX_DATA_ADDRESS);
	if (array_address < base || (array_address & 3) || array_address - base > size ||
		size - (array_address - base) < mcc_bytes)
	{
		return;
	}
	array = tags + (array_address - base);
	nodes = array + DATA_ARRAY_HEADER_SIZE;
	node_count = (short)u16_at(array + DATA_ARRAY_COUNT);
	if (u16_at(array + DATA_ARRAY_MAXIMUM_COUNT) != MCC_SYNTAX_NODES ||
		u16_at(array + DATA_ARRAY_ELEMENT_SIZE) != SYNTAX_NODE_SIZE || node_count < 0)
	{
		return;
	}
	/* (a script taking parameters, which this game's scripts have no notion of) */
	count = u32_at(scenario + SCENARIO_SCRIPTS);
	address = u32_at(scenario + SCENARIO_SCRIPTS + 4);
	if (count && (address < base || address - base > size || count > (size - (address - base)) / SCRIPT_SIZE))
		return;
	for (index = 0; index < count; index++)
	{
		if (u32_at(tags + (address - base) + index * SCRIPT_SIZE + SCRIPT_PARAMETERS))
		{
			platform_log("custom edition: an MCC map's scripts take parameters: its script nodes are left, and it "
				"runs without its scripts");
			return;
		}
	}
	/* (one more, so that no nodes is not a failed allocation) */
	packed = malloc(((size_t)node_count + 1) * sizeof(*packed));
	if (!packed)
		return;
	for (node_index = 0; node_index < node_count; node_index++)
	{
		unsigned char const *node = nodes + (unsigned long)node_index * SYNTAX_NODE_SIZE;

		packed[node_index] = u16_at(node) ? (unsigned short)packed_count++ : NO_NODE;
		if (u16_at(node) &&
			(u16_at(node + SYNTAX_NODE_FLAGS) & SYNTAX_NODE_PARAMETER_FLAGS_MASK) == SYNTAX_NODE_PARAMETER_FLAGS)
		{
			packed_count = GAME_SYNTAX_NODES + 1;
			break;
		}
	}
	if (packed_count > GAME_SYNTAX_NODES)
	{
		platform_log("custom edition: an MCC map's scripts use more nodes than the game's %d, or name a script's "
			"parameter: its script nodes are left, and it runs without its scripts", GAME_SYNTAX_NODES);
		free(packed);
		return;
	}
	/* the links, then the nodes moved down (each to a place no higher than
	its own) */
	for (node_index = 0; node_index < node_count; node_index++)
	{
		unsigned char *node = nodes + (unsigned long)node_index * SYNTAX_NODE_SIZE;

		if (packed[node_index] == NO_NODE)
			continue;
		u32_set(node + SYNTAX_NODE_NEXT, packed_index(u32_at(node + SYNTAX_NODE_NEXT), packed, node_count));
		if (!(u16_at(node + SYNTAX_NODE_FLAGS) & SYNTAX_NODE_PRIMITIVE_FLAG))
			u32_set(node + SYNTAX_NODE_DATA, packed_index(u32_at(node + SYNTAX_NODE_DATA), packed, node_count));
	}
	for (index = 0; index < count; index++)
	{
		unsigned char *root = tags + (address - base) + index * SCRIPT_SIZE + SCRIPT_ROOT;

		u32_set(root, packed_index(u32_at(root), packed, node_count));
	}
	count = u32_at(scenario + SCENARIO_GLOBALS);
	address = u32_at(scenario + SCENARIO_GLOBALS + 4);
	if (count && (address < base || address - base > size || count > (size - (address - base)) / GLOBAL_SIZE))
		count = 0;
	for (index = 0; index < count; index++)
	{
		unsigned char *initializer = tags + (address - base) + index * GLOBAL_SIZE + GLOBAL_INITIALIZER;

		u32_set(initializer, packed_index(u32_at(initializer), packed, node_count));
	}
	for (node_index = 0; node_index < node_count; node_index++)
	{
		if (packed[node_index] != NO_NODE && packed[node_index] != node_index)
		{
			memmove(nodes + (unsigned long)packed[node_index] * SYNTAX_NODE_SIZE,
				nodes + (unsigned long)node_index * SYNTAX_NODE_SIZE, SYNTAX_NODE_SIZE);
		}
	}
	free(packed);
	memset(nodes + (unsigned long)packed_count * SYNTAX_NODE_SIZE, 0,
		(unsigned long)(GAME_SYNTAX_NODES - packed_count) * SYNTAX_NODE_SIZE);
	/* the game's array: its size, and the header the game goes by (its data
	pointer is set as the scripts load) */
	u16_set(array + DATA_ARRAY_MAXIMUM_COUNT, GAME_SYNTAX_NODES);
	u16_set(array + DATA_ARRAY_FIRST_FREE, (unsigned short)packed_count);
	u16_set(array + DATA_ARRAY_COUNT, (unsigned short)packed_count);
	u16_set(array + DATA_ARRAY_ACTUAL_COUNT, (unsigned short)packed_count);
	u32_set(array + DATA_ARRAY_DATA, 0);
	u32_set(scenario + SCENARIO_SYNTAX_DATA, game_bytes);
	platform_log("custom edition: an MCC map's %ld script nodes packed into the game's array of %d", packed_count,
		GAME_SYNTAX_NODES);
}

#endif
