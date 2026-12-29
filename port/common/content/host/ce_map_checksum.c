/*
CE_MAP_CHECKSUM.C

A Custom Edition map's checksum (ce_map_checksum.h).

A cache file starts with a 2048-byte header: "head" (as a little-endian
word), the engine (609: Custom Edition), at 16 the tag data's offset and
at 20 its size, at 0x64 the checksum the map was built with. The tag data
starts with its own header: the tag array's address (in memory, where the
tag data is loaded at 0x40440000), the scenario's tag id, at 12 the count
of tags, at 20 the model data's offset in the file and at 32 its size.
Each tag is 32 bytes: its id at 12, its data's address at 20. The
scenario's structure BSPs are a list at 0x5a4 in its data (a count and an
address), each 32 bytes: the BSP's offset in the file and its size.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../../linux/src/ce_map_checksum.h"
#include "../../../linux/game/content_map_header.h"

#include <stdio.h>
#include <string.h>

enum
{
	HEADER_SIZE = 2048,
	HEADER_CHECKSUM = 0x64,
	TAG_DATA_ADDRESS = 0x40440000,
	TAG_SIZE = 32,
	SCENARIO_BSPS = 0x5a4,
	BSP_SIZE = 32,
	/* (more is no map: a guard against loops over junk) */
	MOST_TAGS = 65535,
	MOST_BSPS = 256,
	CHUNK = 16384,
};

/* (the reflected polynomial 0xedb88320, a byte at a time) */
static const unsigned int crc_table[256] =
{
	0x00000000u, 0x77073096u, 0xee0e612cu, 0x990951bau, 0x076dc419u, 0x706af48fu,
	0xe963a535u, 0x9e6495a3u, 0x0edb8832u, 0x79dcb8a4u, 0xe0d5e91eu, 0x97d2d988u,
	0x09b64c2bu, 0x7eb17cbdu, 0xe7b82d07u, 0x90bf1d91u, 0x1db71064u, 0x6ab020f2u,
	0xf3b97148u, 0x84be41deu, 0x1adad47du, 0x6ddde4ebu, 0xf4d4b551u, 0x83d385c7u,
	0x136c9856u, 0x646ba8c0u, 0xfd62f97au, 0x8a65c9ecu, 0x14015c4fu, 0x63066cd9u,
	0xfa0f3d63u, 0x8d080df5u, 0x3b6e20c8u, 0x4c69105eu, 0xd56041e4u, 0xa2677172u,
	0x3c03e4d1u, 0x4b04d447u, 0xd20d85fdu, 0xa50ab56bu, 0x35b5a8fau, 0x42b2986cu,
	0xdbbbc9d6u, 0xacbcf940u, 0x32d86ce3u, 0x45df5c75u, 0xdcd60dcfu, 0xabd13d59u,
	0x26d930acu, 0x51de003au, 0xc8d75180u, 0xbfd06116u, 0x21b4f4b5u, 0x56b3c423u,
	0xcfba9599u, 0xb8bda50fu, 0x2802b89eu, 0x5f058808u, 0xc60cd9b2u, 0xb10be924u,
	0x2f6f7c87u, 0x58684c11u, 0xc1611dabu, 0xb6662d3du, 0x76dc4190u, 0x01db7106u,
	0x98d220bcu, 0xefd5102au, 0x71b18589u, 0x06b6b51fu, 0x9fbfe4a5u, 0xe8b8d433u,
	0x7807c9a2u, 0x0f00f934u, 0x9609a88eu, 0xe10e9818u, 0x7f6a0dbbu, 0x086d3d2du,
	0x91646c97u, 0xe6635c01u, 0x6b6b51f4u, 0x1c6c6162u, 0x856530d8u, 0xf262004eu,
	0x6c0695edu, 0x1b01a57bu, 0x8208f4c1u, 0xf50fc457u, 0x65b0d9c6u, 0x12b7e950u,
	0x8bbeb8eau, 0xfcb9887cu, 0x62dd1ddfu, 0x15da2d49u, 0x8cd37cf3u, 0xfbd44c65u,
	0x4db26158u, 0x3ab551ceu, 0xa3bc0074u, 0xd4bb30e2u, 0x4adfa541u, 0x3dd895d7u,
	0xa4d1c46du, 0xd3d6f4fbu, 0x4369e96au, 0x346ed9fcu, 0xad678846u, 0xda60b8d0u,
	0x44042d73u, 0x33031de5u, 0xaa0a4c5fu, 0xdd0d7cc9u, 0x5005713cu, 0x270241aau,
	0xbe0b1010u, 0xc90c2086u, 0x5768b525u, 0x206f85b3u, 0xb966d409u, 0xce61e49fu,
	0x5edef90eu, 0x29d9c998u, 0xb0d09822u, 0xc7d7a8b4u, 0x59b33d17u, 0x2eb40d81u,
	0xb7bd5c3bu, 0xc0ba6cadu, 0xedb88320u, 0x9abfb3b6u, 0x03b6e20cu, 0x74b1d29au,
	0xead54739u, 0x9dd277afu, 0x04db2615u, 0x73dc1683u, 0xe3630b12u, 0x94643b84u,
	0x0d6d6a3eu, 0x7a6a5aa8u, 0xe40ecf0bu, 0x9309ff9du, 0x0a00ae27u, 0x7d079eb1u,
	0xf00f9344u, 0x8708a3d2u, 0x1e01f268u, 0x6906c2feu, 0xf762575du, 0x806567cbu,
	0x196c3671u, 0x6e6b06e7u, 0xfed41b76u, 0x89d32be0u, 0x10da7a5au, 0x67dd4accu,
	0xf9b9df6fu, 0x8ebeeff9u, 0x17b7be43u, 0x60b08ed5u, 0xd6d6a3e8u, 0xa1d1937eu,
	0x38d8c2c4u, 0x4fdff252u, 0xd1bb67f1u, 0xa6bc5767u, 0x3fb506ddu, 0x48b2364bu,
	0xd80d2bdau, 0xaf0a1b4cu, 0x36034af6u, 0x41047a60u, 0xdf60efc3u, 0xa867df55u,
	0x316e8eefu, 0x4669be79u, 0xcb61b38cu, 0xbc66831au, 0x256fd2a0u, 0x5268e236u,
	0xcc0c7795u, 0xbb0b4703u, 0x220216b9u, 0x5505262fu, 0xc5ba3bbeu, 0xb2bd0b28u,
	0x2bb45a92u, 0x5cb36a04u, 0xc2d7ffa7u, 0xb5d0cf31u, 0x2cd99e8bu, 0x5bdeae1du,
	0x9b64c2b0u, 0xec63f226u, 0x756aa39cu, 0x026d930au, 0x9c0906a9u, 0xeb0e363fu,
	0x72076785u, 0x05005713u, 0x95bf4a82u, 0xe2b87a14u, 0x7bb12baeu, 0x0cb61b38u,
	0x92d28e9bu, 0xe5d5be0du, 0x7cdcefb7u, 0x0bdbdf21u, 0x86d3d2d4u, 0xf1d4e242u,
	0x68ddb3f8u, 0x1fda836eu, 0x81be16cdu, 0xf6b9265bu, 0x6fb077e1u, 0x18b74777u,
	0x88085ae6u, 0xff0f6a70u, 0x66063bcau, 0x11010b5cu, 0x8f659effu, 0xf862ae69u,
	0x616bffd3u, 0x166ccf45u, 0xa00ae278u, 0xd70dd2eeu, 0x4e048354u, 0x3903b3c2u,
	0xa7672661u, 0xd06016f7u, 0x4969474du, 0x3e6e77dbu, 0xaed16a4au, 0xd9d65adcu,
	0x40df0b66u, 0x37d83bf0u, 0xa9bcae53u, 0xdebb9ec5u, 0x47b2cf7fu, 0x30b5ffe9u,
	0xbdbdf21cu, 0xcabac28au, 0x53b39330u, 0x24b4a3a6u, 0xbad03605u, 0xcdd70693u,
	0x54de5729u, 0x23d967bfu, 0xb3667a2eu, 0xc4614ab8u, 0x5d681b02u, 0x2a6f2b94u,
	0xb40bbe37u, 0xc30c8ea1u, 0x5a05df1bu, 0x2d02ef8du,
};

unsigned int ce_map_crc32(unsigned int crc, const unsigned char *data, unsigned long length)
{
	unsigned long index;

	crc = ~crc;
	for (index = 0; index < length; index++)
		crc = crc_table[(crc ^ data[index]) & 0xff] ^ (crc >> 8);
	return ~crc;
}

struct map
{
	ce_map_read_function read;
	void *context;
	unsigned long size;
};

static int read_at(const struct map *map, unsigned long offset, void *out, unsigned long length)
{
	if (offset > map->size || length > map->size - offset)
		return 0;
	return map->read(map->context, offset, out, length);
}

static int read_u32(const struct map *map, unsigned long offset, unsigned int *value)
{
	unsigned char bytes[4];

	if (!read_at(map, offset, bytes, 4))
		return 0;
	*value = (unsigned int)bytes[0] | ((unsigned int)bytes[1] << 8) | ((unsigned int)bytes[2] << 16) |
		((unsigned int)bytes[3] << 24);
	return 1;
}

/* the CRC continued over a part of the file; *budget the bytes still
allowed (all the parts together no more than the file: a map whose list
names one part many times is none) */
static int crc_range(const struct map *map, unsigned long offset, unsigned long length, unsigned int *crc,
	unsigned long *budget)
{
	unsigned char chunk[CHUNK];

	if (offset > map->size || length > map->size - offset || length > *budget)
		return 0;
	*budget -= length;
	while (length)
	{
		unsigned long step = length < CHUNK ? length : CHUNK;

		if (!map->read(map->context, offset, chunk, step))
			return 0;
		*crc = ce_map_crc32(*crc, chunk, step);
		offset += step;
		length -= step;
	}
	return 1;
}

/* an address in the tag data as an offset in the file */
static int tag_offset(unsigned int address, unsigned int tag_data, unsigned int tag_data_size, unsigned long length,
	unsigned long *offset)
{
	unsigned long inside;

	if (address < TAG_DATA_ADDRESS)
		return 0;
	inside = (unsigned long)(address - TAG_DATA_ADDRESS);
	if (inside > tag_data_size || length > tag_data_size - inside)
		return 0;
	*offset = (unsigned long)tag_data + inside;
	return 1;
}

static int computed(const struct map *map, unsigned int *checksum)
{
	unsigned int tag_data, tag_data_size, tag_array, scenario_id, tag_count, model_offset, model_size;
	unsigned int bsp_count, bsp_address, crc = 0;
	unsigned long budget = map->size;
	unsigned long array_offset, scenario_offset = 0, list_offset = 0;
	unsigned int index;
	int found = 0;

	if (!read_u32(map, 16, &tag_data) || !read_u32(map, 20, &tag_data_size) ||
		(unsigned long)tag_data > map->size || (unsigned long)tag_data_size > map->size - tag_data || tag_data_size < 40)
	{
		return 0;
	}
	if (!read_u32(map, tag_data, &tag_array) || !read_u32(map, tag_data + 4, &scenario_id) ||
		!read_u32(map, tag_data + 12, &tag_count) || !read_u32(map, tag_data + 20, &model_offset) ||
		!read_u32(map, tag_data + 32, &model_size))
	{
		return 0;
	}
	if (tag_count == 0 || tag_count > MOST_TAGS ||
		!tag_offset(tag_array, tag_data, tag_data_size, (unsigned long)tag_count * TAG_SIZE, &array_offset))
	{
		return 0;
	}
	for (index = 0; index < tag_count && !found; index++)
	{
		unsigned int id, address;

		if (!read_u32(map, array_offset + (unsigned long)index * TAG_SIZE + 12, &id))
			return 0;
		if (id != scenario_id)
			continue;
		if (!read_u32(map, array_offset + (unsigned long)index * TAG_SIZE + 20, &address) ||
			!tag_offset(address, tag_data, tag_data_size, SCENARIO_BSPS + 12, &scenario_offset))
		{
			return 0;
		}
		found = 1;
	}
	if (!found || !read_u32(map, scenario_offset + SCENARIO_BSPS, &bsp_count) ||
		!read_u32(map, scenario_offset + SCENARIO_BSPS + 4, &bsp_address) || bsp_count > MOST_BSPS)
	{
		return 0;
	}
	if (bsp_count && !tag_offset(bsp_address, tag_data, tag_data_size, (unsigned long)bsp_count * BSP_SIZE, &list_offset))
		return 0;
	for (index = 0; index < bsp_count; index++)
	{
		unsigned int start, size;

		if (!read_u32(map, list_offset + (unsigned long)index * BSP_SIZE, &start) ||
			!read_u32(map, list_offset + (unsigned long)index * BSP_SIZE + 4, &size) ||
			!crc_range(map, start, size, &crc, &budget))
		{
			return 0;
		}
	}
	if (!crc_range(map, model_offset, model_size, &crc, &budget) ||
		!crc_range(map, tag_data, tag_data_size, &crc, &budget))
		return 0;
	*checksum = ~crc;
	return 1;
}

int ce_map_checksum(ce_map_read_function read, void *context, unsigned long size, unsigned int *checksum)
{
	struct map map;
	unsigned char head[8];
	struct content_map_info header;
	unsigned int header_checksum;

	map.read = read;
	map.context = context;
	map.size = size;
	*checksum = 0;
	if (!read || size < HEADER_SIZE || !read_at(&map, 0, head, sizeof(head)) ||
		!content_map_probe(head, sizeof(head), &header) || header.compressed ||
		header.family != CONTENT_MAP_FAMILY_CUSTOM_EDITION || !read_u32(&map, HEADER_CHECKSUM, &header_checksum))
	{
		return CE_MAP_CHECKSUM_NONE;
	}
	if (computed(&map, checksum))
		return CE_MAP_CHECKSUM_COMPUTED;
	*checksum = header_checksum;
	return CE_MAP_CHECKSUM_HEADER;
}

struct memory
{
	const unsigned char *data;
	unsigned long size;
};

static int memory_read(void *context, unsigned long offset, void *out, unsigned long length)
{
	const struct memory *memory = context;

	if (offset > memory->size || length > memory->size - offset)
		return 0;
	memcpy(out, memory->data + offset, length);
	return 1;
}

int ce_map_checksum_memory(const unsigned char *data, unsigned long size, unsigned int *checksum)
{
	struct memory memory;

	memory.data = data;
	memory.size = size;
	return ce_map_checksum(memory_read, &memory, size, checksum);
}

static int file_read(void *context, unsigned long offset, void *out, unsigned long length)
{
	FILE *file = context;

	if (offset > 0x7fffffffUL || fseek(file, (long)offset, SEEK_SET))
		return 0;
	return fread(out, 1, length, file) == length;
}

int ce_map_checksum_file(const char *path, unsigned int *checksum)
{
	FILE *file = fopen(path, "rb");
	long size;
	int kind;

	*checksum = 0;
	if (!file)
		return CE_MAP_CHECKSUM_NONE;
	if (fseek(file, 0, SEEK_END) || (size = ftell(file)) <= 0)
	{
		fclose(file);
		return CE_MAP_CHECKSUM_NONE;
	}
	kind = ce_map_checksum(file_read, file, (unsigned long)size, checksum);
	fclose(file);
	return kind;
}
