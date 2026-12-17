/*
CRC.C

symbols in this file:
001088D0 0010:
	_crc_new (0000)
001088E0 0040:
	_build_crc_table (0000)
00108920 0080:
	_crc_checksum_buffer (0000)
0027D2E4 000f:
	??_C@_0P@JPGOHOCM@buffer_size?$DO?$DN0?$AA@ (0000)
0027D2F4 001c:
	??_C@_0BM@FPJPBIIF@c?3?2halo?2SOURCE?2memory?2crc?4c?$AA@ (0000)
00456220 0401:
	_crc_globals (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "memory/crc.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

#pragma pack(push, 1)
struct crc_globals
{
	unsigned long table[256];
	boolean initialized;
};
#pragma pack(pop)

/* ---------- prototypes */

/* ---------- globals */

#if !defined(HALO_ANDROID) && !defined(__APPLE__) /* Mach-O section names differ; the default is .bss anyway */
#pragma bss_seg(".bss")
#endif
static struct crc_globals crc_globals;
#if !defined(HALO_ANDROID) && !defined(__APPLE__)
#pragma bss_seg()
#endif

#ifdef HALO_CONSOLE_SAFE_SAVES
/* port: table n gives a byte's CRC with n zero bytes after it, for eight
bytes a step (crc_checksum_buffer); table 0 is the game's own */
static unsigned long crc_slice_tables[8][256];
#endif

/* ---------- public code */

void crc_new(
	unsigned long *crc_reference)
{
	*crc_reference = 0xFFFFFFFF;
	return;
}

/* The descriptive private name follows the recovered cross-build CRC implementation. */
static void build_crc_table(
	unsigned long *crc_table)
{
	unsigned long byte_index;
	long byte_count;

	byte_index = 0;
	byte_count = 256;
	do
	{
		unsigned long crc = byte_index;
		long bit_count;

		bit_count = 8;
		do
		{
			if (crc & 1)
				crc = (crc >> 1) ^ 0xEDB88320;
			else
				crc >>= 1;
		} while (--bit_count);

		*crc_table = crc;
		byte_index++;
		crc_table++;
	} while (--byte_count);

	return;
}

#ifdef HALO_CONSOLE_SAFE_SAVES
static void build_crc_slice_tables(
	unsigned long (*tables)[256])
{
	long table, index;

	build_crc_table(tables[0]);
	for (table = 1; table < 8; table++)
	{
		for (index = 0; index < 256; index++)
			tables[table][index] = (tables[table - 1][index] >> 8) ^ tables[0][tables[table - 1][index] & 0xFF];
	}

	return;
}
#endif

void crc_checksum_buffer(
	unsigned long *crc_reference,
	void const *buffer,
	long buffer_size)
{
	unsigned long crc;
	unsigned long table_index;

	match_assert("c:\\halo\\SOURCE\\memory\\crc.c", 42, buffer_size>=0);

	if (!crc_globals.initialized)
	{
		build_crc_table(crc_globals.table);
#ifdef HALO_CONSOLE_SAFE_SAVES
		build_crc_slice_tables(crc_slice_tables);
#endif
		crc_globals.initialized = TRUE;
	}

	crc = *crc_reference;
#ifdef HALO_CONSOLE_SAFE_SAVES
	/* port: eight bytes a step through eight tables (slicing-by-8 of the
	same reflected CRC-32, so the same result): a campaign save's checksum
	covers the native builds' 16 MB game state at every resume and every
	Save and Quit, byte by byte a quarter of a second on the Vita
	(halo_console_features.h). The bytes after the last eight go byte by
	byte below, as does a starting value past 32 bits (crc_new makes none) */
	if (buffer_size >= 16 && !(crc >> 16 >> 16))
	{
		byte const *bytes = buffer;

		while (buffer_size >= 8)
		{
			unsigned long low = crc ^ ((unsigned long)bytes[0] | ((unsigned long)bytes[1] << 8) |
				((unsigned long)bytes[2] << 16) | ((unsigned long)bytes[3] << 24));
			unsigned long high = (unsigned long)bytes[4] | ((unsigned long)bytes[5] << 8) |
				((unsigned long)bytes[6] << 16) | ((unsigned long)bytes[7] << 24);

			crc = crc_slice_tables[7][low & 0xFF] ^ crc_slice_tables[6][(low >> 8) & 0xFF] ^
				crc_slice_tables[5][(low >> 16) & 0xFF] ^ crc_slice_tables[4][(low >> 24) & 0xFF] ^
				crc_slice_tables[3][high & 0xFF] ^ crc_slice_tables[2][(high >> 8) & 0xFF] ^
				crc_slice_tables[1][(high >> 16) & 0xFF] ^ crc_slice_tables[0][(high >> 24) & 0xFF];
			bytes += 8;
			buffer_size -= 8;
		}
		buffer = bytes;
	}
#endif
	if (buffer_size > 0)
	{
		do
		{
			table_index = (*(byte const *)buffer ^ crc) & 0xFF;
			table_index = crc_globals.table[table_index];
			crc >>= 8;
			buffer = (byte const *)buffer + 1;
			crc ^= table_index;
		} while (--buffer_size);
	}

	*crc_reference = crc;
	return;
}

/* ---------- private code */
