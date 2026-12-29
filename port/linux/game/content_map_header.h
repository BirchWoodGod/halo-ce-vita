/*
CONTENT_MAP_HEADER.H

Is this a map? A cache file's header asked once, header-only, and the one
place that knows its family: its 'head', its version (Xbox 5, Halo PC 7, MCC
13, Custom Edition 609; Chimera's compressed maps have 0x861A0000 added to
it), its scenario type, its build (an Xbox map's: NTSC, PAL, the Japanese
release's, Stubbs the Zombie's "400", or one this game doesn't know), where
its tags are linked, its 'foot' and OpenSauce's 'yelo' block, from the
file's bytes, little-endian on every processor. It only says what the header
is; each loader still reads the rest its own way, and what a map is played
as (SPV3, Stubbs, a pack's) is map_kind.h's. C89 too (map_report.c).

Which game's cache a header is (content_map_kind_of): Halo 1's (Xbox 5, PC
7, Custom Edition 609, MCC 13, 'foot' at 0x7FC), the Xbox's Halo 2 (8,
'foot' at 0x7FC), MCC's Halo 2 (13, a 0x380 byte header: 'foot' at 0x37C),
MCC's Halo 3 (13, a 0x4000 byte header: 'foot' at 0x3FFC) and the Xbox
360's Halo 3 (11, big-endian, 'foot' at 0x2FFC). All three MCC games share
version 13 and differ only in where the header ends (checked on MCC's own
files); MCC's other games (Reach, Halo 2 Anniversary's multiplayer) have
none of these.
*/

#ifndef CONTENT_MAP_HEADER_H
#define CONTENT_MAP_HEADER_H

#include "content_bytes.h"

/* ---------- constants */

#define CONTENT_MAP_HEADER_SIZE 0x800
/* the most of a file content_map_kind_of reads: MCC's Halo 3 header */
#define CONTENT_MAP_KIND_HEADER_SIZE 0x4000

#define CONTENT_MAP_VERSION_XBOX 5
#define CONTENT_MAP_VERSION_HALO_PC 7
#define CONTENT_MAP_VERSION_MCC 13
#define CONTENT_MAP_VERSION_CUSTOM_EDITION 609
/* (the other games' caches: content_map_kind_of) */
#define CONTENT_MAP_VERSION_HALO2_XBOX 8
#define CONTENT_MAP_VERSION_HALO3_X360 11 /* big-endian */
/* (Chimera's chimera-compress: the real version in the low half) */
#define CONTENT_MAP_COMPRESSED_MARK 0x861A0000UL

#define CONTENT_MAP_HEADER_SIGNATURE 0x68656164UL /* 'head' */
#define CONTENT_MAP_FOOTER_SIGNATURE 0x666F6F74UL /* 'foot' */
#define CONTENT_MAP_OPENSAUCE_SIGNATURE 0x79656C6FUL /* 'yelo' */

/* the header's fields (cache_files.c's struct cache_file_header) */
#define CONTENT_MAP_VERSION_OFFSET 0x04
#define CONTENT_MAP_FILE_LENGTH_OFFSET 0x08
#define CONTENT_MAP_TAG_DATA_OFFSET_OFFSET 0x10
#define CONTENT_MAP_TAG_DATA_SIZE_OFFSET 0x14
#define CONTENT_MAP_NAME_OFFSET 0x20
#define CONTENT_MAP_BUILD_OFFSET 0x40
#define CONTENT_MAP_STRING_SIZE 0x20
#define CONTENT_MAP_TYPE_OFFSET 0x60
#define CONTENT_MAP_OPENSAUCE_OFFSET 0x70
#define CONTENT_MAP_FOOTER_OFFSET 0x7FC
/* where the other games' headers end ('foot' 4 bytes before) */
#define CONTENT_MAP_FOOTER_OFFSET_MCC_HALO2 0x37C
#define CONTENT_MAP_FOOTER_OFFSET_MCC_HALO3 0x3FFC
#define CONTENT_MAP_FOOTER_OFFSET_X360_HALO3 0x2FFC

/* its scenario type (a short at 0x60) */
#define CONTENT_MAP_TYPE_CAMPAIGN 0
#define CONTENT_MAP_TYPE_MULTIPLAYER 1

/* where each family's tags are linked: the Xbox's tag cache (Stubbs'
0x1B000 below it), Halo PC's */
#define CONTENT_MAP_TAG_BASE_XBOX 0x803A6000U
#define CONTENT_MAP_TAG_BASE_STUBBS 0x8038B000U
#define CONTENT_MAP_TAG_BASE_SHADOWRUN 0x803B0000U /* port: 0xA000 above Halo's */
#define CONTENT_MAP_TAG_BASE_SHADOWRUN_2005 0x8069E000U /* port: its 2005 build's, 0x2EE000 above 2004's */
#define CONTENT_MAP_TAG_BASE_HALO_PC 0x40440000U
/* where the game has a Halo PC or Custom Edition map's tags once they are
loaded, and the size of the tag cache there: where the map links them, or
the Xbox tag cache on a console that moves them into it
(HALO_CONSOLE_CE_MOVED_TAG_CACHE: port/linux/include/halo_port_features.h) */
#ifdef HALO_CONSOLE_CE_MOVED_TAG_CACHE
#define CONTENT_MAP_LOADED_TAG_BASE_HALO_PC CONTENT_MAP_TAG_BASE_XBOX
#define CONTENT_MAP_LOADED_TAG_CACHE_SIZE_HALO_PC 0x01600000UL
#else
#define CONTENT_MAP_LOADED_TAG_BASE_HALO_PC CONTENT_MAP_TAG_BASE_HALO_PC
#define CONTENT_MAP_LOADED_TAG_CACHE_SIZE_HALO_PC 0x01700000UL
#endif
/* whether a cache file of a version is played as one of another's family:
its own, and with HALO_CE_MCC_MAPS an MCC Halo CE map as Halo PC's */
#ifdef HALO_CE_MCC_MAPS
#define CONTENT_MAP_VERSION_PLAYED_AS(version, as) ((version) == (as) || \
	((as) == CONTENT_MAP_VERSION_HALO_PC && (version) == CONTENT_MAP_VERSION_MCC))
#else
#define CONTENT_MAP_VERSION_PLAYED_AS(version, as) ((version) == (as))
#endif

/* a header's family, by its version (a compressed map's as its own) */
enum content_map_family
{
	CONTENT_MAP_FAMILY_UNKNOWN = 0,    /* a version this game doesn't read */
	CONTENT_MAP_FAMILY_XBOX,           /* 5: the Xbox's, a pack's, Stubbs' */
	CONTENT_MAP_FAMILY_HALO_PC,        /* 7: Halo PC retail's (HaloMD's) */
	CONTENT_MAP_FAMILY_CUSTOM_EDITION, /* 609 */
	CONTENT_MAP_FAMILY_MCC             /* 13 */
};

/* which game's cache a header is (content_map_kind_of) */
enum content_map_kind
{
	CONTENT_MAP_KIND_UNKNOWN = 0, /* none of these, or the bytes stop short */
	CONTENT_MAP_KIND_HALO1,       /* Xbox 5, PC 7, CE 609, MCC 13: 'foot' at 0x7FC */
	CONTENT_MAP_KIND_HALO2_XBOX,  /* 8: 'foot' at 0x7FC */
	CONTENT_MAP_KIND_HALO2_MCC,   /* 13: 'foot' at 0x37C */
	CONTENT_MAP_KIND_HALO3_MCC,   /* 13: 'foot' at 0x3FFC */
	CONTENT_MAP_KIND_HALO3_X360   /* 11, big-endian: 'foot' at 0x2FFC */
};

/* a header's build (the string at 0x40), as this game knows it */
enum content_map_build
{
	CONTENT_MAP_BUILD_UNREAD = -1, /* the bytes stop short of it */
	CONTENT_MAP_BUILD_UNKNOWN = 0, /* any other: another game's, a tool's */
	CONTENT_MAP_BUILD_NTSC,        /* the Xbox's NTSC releases' */
	CONTENT_MAP_BUILD_PAL,         /* its PAL release's */
	CONTENT_MAP_BUILD_JAPANESE,    /* its Japanese release's */
	CONTENT_MAP_BUILD_ASIA,        /* its Asia release's (English and Chinese) */
	CONTENT_MAP_BUILD_STUBBS,      /* Stubbs the Zombie's ("400") */
	CONTENT_MAP_BUILD_SHADOWRUN,   /* port: the Shadowrun prototype's (2004) */
	CONTENT_MAP_BUILD_SHADOWRUN_2005 /* port: its 2005 build's (The Artifact) */
};

/* ---------- types */

struct content_map_info
{
	/* the version as the header has it, and without a compressed map's mark */
	uint32_t version;
	uint32_t cache_version;
	int compressed;
	/* its family (content_map_family), by cache_version */
	int family;
	/* 1 when 'foot' ends the header, 0 when not, -1 when the bytes stop short */
	int footer;
	/* 1 when OpenSauce's 'yelo' block follows the header's fields, 0 when
	not, -1 when the bytes stop short */
	int opensauce;
	/* its scenario type (CONTENT_MAP_TYPE_*), -1 when the bytes stop short */
	long type;
	/* its build (content_map_build) */
	int build;
	/* where its tags are linked: its family's (an Xbox map of Stubbs'
	build, Stubbs'); 0 for MCC's and an unknown family's */
	uint32_t tag_base;
	/* its length, its tag data's offset and size; 0 when the bytes stop
	short */
	uint32_t file_length;
	uint32_t tag_data_offset;
	uint32_t tag_data_size;
	/* which game's cache it is (content_map_kind), as far as the bytes
	given show it: MCC's Halo 3 needs CONTENT_MAP_KIND_HEADER_SIZE of them */
	int kind;
};

/* the builds this game knows, and the region of the ones that play
multiplayer together (cache_files.c's cache_files_build_region) */
struct content_map_known_build
{
	const char *build;
	int kind;
	const char *region;
};

/* ---------- code */

/* a version's family (a compressed map's without its mark) */
CONTENT_BYTES_INLINE int content_map_family_of_version(uint32_t cache_version)
{
	switch (cache_version)
	{
	case CONTENT_MAP_VERSION_XBOX:
		return CONTENT_MAP_FAMILY_XBOX;
	case CONTENT_MAP_VERSION_HALO_PC:
		return CONTENT_MAP_FAMILY_HALO_PC;
	case CONTENT_MAP_VERSION_CUSTOM_EDITION:
		return CONTENT_MAP_FAMILY_CUSTOM_EDITION;
	case CONTENT_MAP_VERSION_MCC:
		return CONTENT_MAP_FAMILY_MCC;
	default:
		return CONTENT_MAP_FAMILY_UNKNOWN;
	}
}

/* whether a family is Halo PC's (Custom Edition's or retail's) */
CONTENT_BYTES_INLINE int content_map_family_is_halo_pc(int family)
{
	return family == CONTENT_MAP_FAMILY_CUSTOM_EDITION || family == CONTENT_MAP_FAMILY_HALO_PC;
}

/* whether a version, as a header has it, is Halo PC's (a compressed map's
is not) */
CONTENT_BYTES_INLINE int content_map_version_is_halo_pc(uint32_t version)
{
	return content_map_family_is_halo_pc(content_map_family_of_version(version));
}

/* a build string's entry among the builds this game knows (size bytes of
it at most, as strncmp reads them: it need not end within them), or none */
CONTENT_BYTES_INLINE const struct content_map_known_build *content_map_known_build_of(const char *build,
	size_t size)
{
	static const struct content_map_known_build known[] =
	{
		{ "01.01.14.2342", CONTENT_MAP_BUILD_PAL, "PAL" },
		{ "01.10.12.2276", CONTENT_MAP_BUILD_NTSC, "NTSC" },
		{ "01.08.15.1749", CONTENT_MAP_BUILD_NTSC, "NTSC" },
		/* (its executable made the tag cache 0x48000 larger) */
		{ "01.03.14.0009", CONTENT_MAP_BUILD_JAPANESE, 0 },
		/* (and its Asia release's, 0x7D000 larger: its maps and maps_tw both) */
		{ "01.12.09.0135", CONTENT_MAP_BUILD_ASIA, 0 },
		{ "400", CONTENT_MAP_BUILD_STUBBS, 0 },
		/* port: the Shadowrun prototype (its executable made the tag cache
		0x197D000 bytes, its tags 0xA000 above Halo's) */
		{ "02.03.22.0274", CONTENT_MAP_BUILD_SHADOWRUN, 0 },
		/* port: its 2005 build (the same 0x197D000 byte tag cache, linked
		0x2EE000 higher: tags at 0x8069E000, structure bsps up to 0x8201B000) */
		{ "01.12.07.0132", CONTENT_MAP_BUILD_SHADOWRUN_2005, 0 },
	};
	size_t index, at;

	if (!build)
		return 0;
	for (index = 0; index < sizeof(known) / sizeof(known[0]); index++)
	{
		for (at = 0; at < size && build[at] == known[index].build[at] && build[at]; at++)
			;
		if (at == size || build[at] == known[index].build[at])
			return &known[index];
	}
	return 0;
}

/* a build string's kind (content_map_build), size bytes of it at most */
CONTENT_BYTES_INLINE int content_map_build_of(const char *build, size_t size)
{
	const struct content_map_known_build *known = content_map_known_build_of(build, size);

	return known ? known->kind : CONTENT_MAP_BUILD_UNKNOWN;
}

/* whether bytes read from a header's CONTENT_MAP_OPENSAUCE_OFFSET (4 at
least) are OpenSauce's 'yelo' block */
CONTENT_BYTES_INLINE int content_map_opensauce_block(const void *block)
{
	return content_u32le(block) == CONTENT_MAP_OPENSAUCE_SIGNATURE;
}

/* whether a header (0x74 bytes of it at least) has OpenSauce's 'yelo' block
at 0x70; its 'head' and version are not asked */
CONTENT_BYTES_INLINE int content_map_has_opensauce(const void *header)
{
	return content_map_opensauce_block((const unsigned char *)header + CONTENT_MAP_OPENSAUCE_OFFSET);
}

/* a little-endian header's kind (content_map_kind), from its version
(a compressed map's as its own) and where its 'foot' is; size bytes of it */
CONTENT_BYTES_INLINE int content_map_kind_of_little_endian(const unsigned char *header, size_t size,
	uint32_t cache_version)
{
	int foot_0x7fc = size >= CONTENT_MAP_FOOTER_OFFSET + 4 &&
		content_u32le(header + CONTENT_MAP_FOOTER_OFFSET) == CONTENT_MAP_FOOTER_SIGNATURE;

	switch (cache_version)
	{
	case CONTENT_MAP_VERSION_XBOX:
	case CONTENT_MAP_VERSION_HALO_PC:
	case CONTENT_MAP_VERSION_CUSTOM_EDITION:
		return foot_0x7fc ? CONTENT_MAP_KIND_HALO1 : CONTENT_MAP_KIND_UNKNOWN;
	case CONTENT_MAP_VERSION_HALO2_XBOX:
		return foot_0x7fc ? CONTENT_MAP_KIND_HALO2_XBOX : CONTENT_MAP_KIND_UNKNOWN;
	case CONTENT_MAP_VERSION_MCC:
		if (foot_0x7fc)
			return CONTENT_MAP_KIND_HALO1;
		if (size >= CONTENT_MAP_FOOTER_OFFSET_MCC_HALO2 + 4 &&
			content_u32le(header + CONTENT_MAP_FOOTER_OFFSET_MCC_HALO2) == CONTENT_MAP_FOOTER_SIGNATURE)
		{
			return CONTENT_MAP_KIND_HALO2_MCC;
		}
		if (size >= CONTENT_MAP_FOOTER_OFFSET_MCC_HALO3 + 4 &&
			content_u32le(header + CONTENT_MAP_FOOTER_OFFSET_MCC_HALO3) == CONTENT_MAP_FOOTER_SIGNATURE)
		{
			return CONTENT_MAP_KIND_HALO3_MCC;
		}
		return CONTENT_MAP_KIND_UNKNOWN;
	default:
		return CONTENT_MAP_KIND_UNKNOWN;
	}
}

/* whether bytes (size of them) start as a cache file's header does: 'head'
and its version (8 bytes at least); info says what else of it is there */
CONTENT_BYTES_INLINE int content_map_probe(const void *bytes, size_t size, struct content_map_info *info)
{
	const unsigned char *header = (const unsigned char *)bytes;
	struct content_map_info found;

	if (!header || size < CONTENT_MAP_VERSION_OFFSET + 4 || content_u32le(header) != CONTENT_MAP_HEADER_SIGNATURE)
		return 0;
	found.version = content_u32le(header + CONTENT_MAP_VERSION_OFFSET);
	found.compressed = (found.version & 0xFFFF0000UL) == CONTENT_MAP_COMPRESSED_MARK;
	found.cache_version = found.compressed ? found.version & 0xFFFFUL : found.version;
	found.family = content_map_family_of_version(found.cache_version);
	found.footer = size < CONTENT_MAP_FOOTER_OFFSET + 4 ? -1 :
		content_u32le(header + CONTENT_MAP_FOOTER_OFFSET) == CONTENT_MAP_FOOTER_SIGNATURE;
	found.opensauce = size < CONTENT_MAP_OPENSAUCE_OFFSET + 4 ? -1 : content_map_has_opensauce(header);
	found.type = size < CONTENT_MAP_TYPE_OFFSET + 2 ? -1L : (long)content_u16le(header + CONTENT_MAP_TYPE_OFFSET);
	found.build = size < CONTENT_MAP_BUILD_OFFSET + CONTENT_MAP_STRING_SIZE ? CONTENT_MAP_BUILD_UNREAD :
		content_map_build_of((const char *)header + CONTENT_MAP_BUILD_OFFSET, CONTENT_MAP_STRING_SIZE);
	switch (found.family)
	{
	case CONTENT_MAP_FAMILY_XBOX:
		found.tag_base = found.build == CONTENT_MAP_BUILD_STUBBS ? CONTENT_MAP_TAG_BASE_STUBBS :
			found.build == CONTENT_MAP_BUILD_SHADOWRUN ? CONTENT_MAP_TAG_BASE_SHADOWRUN :
			found.build == CONTENT_MAP_BUILD_SHADOWRUN_2005 ? CONTENT_MAP_TAG_BASE_SHADOWRUN_2005 :
			CONTENT_MAP_TAG_BASE_XBOX;
		break;
	case CONTENT_MAP_FAMILY_HALO_PC:
	case CONTENT_MAP_FAMILY_CUSTOM_EDITION:
		found.tag_base = CONTENT_MAP_TAG_BASE_HALO_PC;
		break;
	default:
		found.tag_base = 0;
		break;
	}
	if (size < CONTENT_MAP_TAG_DATA_SIZE_OFFSET + 4)
		found.file_length = found.tag_data_offset = found.tag_data_size = 0;
	else
	{
		found.file_length = content_u32le(header + CONTENT_MAP_FILE_LENGTH_OFFSET);
		found.tag_data_offset = content_u32le(header + CONTENT_MAP_TAG_DATA_OFFSET_OFFSET);
		found.tag_data_size = content_u32le(header + CONTENT_MAP_TAG_DATA_SIZE_OFFSET);
	}
	found.kind = content_map_kind_of_little_endian(header, size, found.cache_version);
	if (info)
		*info = found;
	return 1;
}

/* which game's cache bytes (size of them, CONTENT_MAP_KIND_HEADER_SIZE to
tell every kind) start, content_map_kind (UNKNOWN: none, or not enough of
them read); info, when not NULL, what content_map_probe says of a
little-endian one (zeroed for the Xbox 360's) */
CONTENT_BYTES_INLINE int content_map_kind_of(const void *bytes, size_t size, struct content_map_info *info)
{
	const unsigned char *header = (const unsigned char *)bytes;
	struct content_map_info found;

	if (content_map_probe(bytes, size, &found))
	{
		if (info)
			*info = found;
		return found.kind;
	}
	if (info)
	{
		size_t at;

		for (at = 0; at < sizeof(*info); at++)
			((unsigned char *)info)[at] = 0;
	}
	/* (the Xbox 360's: 'head' and its version stored big-endian) */
	if (header && size >= CONTENT_MAP_FOOTER_OFFSET_X360_HALO3 + 4 &&
		content_u32be(header) == CONTENT_MAP_HEADER_SIGNATURE &&
		content_u32be(header + CONTENT_MAP_VERSION_OFFSET) == CONTENT_MAP_VERSION_HALO3_X360 &&
		content_u32be(header + CONTENT_MAP_FOOTER_OFFSET_X360_HALO3) == CONTENT_MAP_FOOTER_SIGNATURE)
	{
		return CONTENT_MAP_KIND_HALO3_X360;
	}
	return CONTENT_MAP_KIND_UNKNOWN;
}

/* a kind's game, as the player knows it */
CONTENT_BYTES_INLINE const char *content_map_kind_game(int kind)
{
	switch (kind)
	{
	case CONTENT_MAP_KIND_HALO1:
		return "Halo";
	case CONTENT_MAP_KIND_HALO2_XBOX:
	case CONTENT_MAP_KIND_HALO2_MCC:
		return "Halo 2";
	case CONTENT_MAP_KIND_HALO3_MCC:
	case CONTENT_MAP_KIND_HALO3_X360:
		return "Halo 3";
	default:
		return 0;
	}
}

#endif
