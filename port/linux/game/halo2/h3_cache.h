/*
H3_CACHE.H

An MCC (PC) Halo 3 cache file (version 13, header 0x4000 bytes), read for
the game: its header and sections, its tag index and names, its string ids,
its tag data (read as it is wanted, through a small cache of blocks: the
section is tens of megabytes, more than the Vita can hold beside a level),
and its resources (the zone tag's resources, the play tag's pages - raw
deflate - in this map or in the shared maps beside it), read in one pass
per page for everything a level wants from it. Read only; every count,
offset and address checked against what was read: the file is anyone's.

Layouts: the file read against the retail zanzibar.map and guardian.map
(tools/h3port's h3map.py on h3engine/guardian); the field names from
Assembly's Halo3MCC plugins (XboxChaos, read as a reference, no code).

An address here is an offset in the tag section: a tag's (its 32-bit
pointer times four, less the section's virtual base), a block's elements'.
*/

#ifndef __H3_CACHE_H
#define __H3_CACHE_H

#include "cseries.h"

/* ---------- constants */

enum
{
	H3_CACHE_HEADER_SIZE = 0x4000,
	/* (an Xbox 360 map's header: its signature, 256 bytes) */
	H3_CACHE_X360_SIGNATURE = 0x36C,
	H3_CACHE_X360_SIGNATURE_SIZE = 0x100,
	H3_CACHE_VERSION = 13,
	H3_CACHE_NAME_SIZE = 256,
	H3_CACHE_WHY_SIZE = 160,
	/* the most bytes h3_cache_at gives at once */
	H3_CACHE_AT_MAXIMUM = 0x10000,
	/* the blocks h3_cache_overlay_block replaces at most */
	H3_OVERLAY_MAXIMUM = 16,
};

/* ---------- structures */

struct h3_cache;

struct h3_cache_tag
{
	unsigned long group_tag;
	unsigned long address;   /* 0: no data in this map */
};

/* a resource: its control (definition) bytes, fixed up - each pointer in
it the fixup's value: its type in the top three bits (1: the control, 2:
the required page's data, 3: the optional page's), the offset in the low
29 bits - and where its data is */
struct h3_resource
{
	long index;
	unsigned char *control;
	unsigned long control_size;
	unsigned long root;         /* the root structure's offset in the control */
	unsigned char type;
	long page[2];               /* required, optional (NONE: none) */
	unsigned long offset[2];    /* the data's offset in each page */
	unsigned long size[2];      /* each page's bytes from there to its end */
	unsigned long part_size[2]; /* the resource's own bytes in each page (0: not known) */
};

/* a range of a page wanted: size bytes at offset (of the page's
uncompressed data) to out (NULL: the reader allocates them), done called
once they are all there (with out; the caller then owns an allocated one) */
struct h3_page_request
{
	long page;
	unsigned long offset;
	unsigned long size;
	unsigned char *out;
	void (*done)(void *context, struct h3_page_request *request);
	void *context;
	long tag;                   /* (the caller's) */
	boolean got;
};

/* a long read watched: a word that stops it (non-zero, the read fails at once;
NULL none) and a call for each few megabytes read from the file (NULL none) */
struct h3_cache_read_control
{
	int volatile const *cancel;
	void (*progress)(unsigned long bytes);
};

/* (a memo's proof) what one thread read of a cache between
h3_cache_record_begin and h3_cache_record_end: the tag data's ranges (every
read of it goes through h3_cache_read: the tags, the resources' controls,
the pages' records with their checksums), the tag table's entries, the tags'
names and the string ids looked up. A make that reads the same notes and
finds the same bytes there read the same map for it */
struct h3_cache_note
{
	unsigned int kind;          /* H3_CACHE_NOTE_* */
	unsigned int a, b;          /* a range's address and size; a tag's index; a string id */
};
enum
{
	H3_CACHE_NOTE_RANGE = 1,
	H3_CACHE_NOTE_TAG,          /* h3_cache_tag_get and h3_cache_tag_from_datum's: its group and address */
	H3_CACHE_NOTE_NAME,         /* a tag's name */
	H3_CACHE_NOTE_STRING,       /* a string id's text */
};

/* ---------- prototypes/H3_CACHE.C */

/* whether the file at path is an MCC Halo 3 map */
boolean h3_cache_file_is_halo3(
	char const *path);

/* maps_directory/name.map opened (its header, index, names and string ids
read); NULL and why if not */
struct h3_cache *h3_cache_open(
	char const *maps_directory,
	char const *name,
	char *why,
	long why_size);

void h3_cache_close(
	struct h3_cache *cache);

char const *h3_cache_name(
	struct h3_cache const *cache);
/* whether it is an Xbox 360 map (h3_x360.h): its tags read as MCC's, its
resources' page data big-endian (the makers swap it: h3x_swap_*) */
boolean h3_cache_is_x360(
	struct h3_cache const *cache);
/* whether a cache is Reach's map (port/linux/game/reach: only with
configure.py --reach and HALO_REACH=1) */
boolean h3_cache_is_reach(
	struct h3_cache const *cache);

/* (an Xbox 360 map) the CRC-32 of its header's signature: what a map variant saved on this map file keeps to say so.
FALSE: none known (MCC's maps have no such header) */
boolean h3_cache_map_signature_hash(
	struct h3_cache const *cache,
	unsigned long *hash);

/* whether two caches of an Xbox 360 map read the one tag section
translation (shared: none made again for the second) */
boolean h3_cache_translation_shared(
	struct h3_cache const *cache,
	struct h3_cache const *other);
/* a parked translation (no open cache holds it) freed now: its KB, 0 if
none was parked, -1 if an open cache holds it */
#define H3_CACHE_UNPARK 1
long h3_cache_translation_unpark(void);

char const *h3_cache_scenario_path(
	struct h3_cache const *cache);

long h3_cache_tag_count(
	struct h3_cache const *cache);
boolean h3_cache_tag_get(
	struct h3_cache const *cache,
	long index,
	struct h3_cache_tag *tag);
/* a tag's name, or "" */
char const *h3_cache_tag_name(
	struct h3_cache const *cache,
	long index);
/* the first tag of group whose name is name (NULL: any) - NONE if none */
long h3_cache_find_tag(
	struct h3_cache const *cache,
	unsigned long group_tag,
	char const *name);
/* the tag a datum names (NONE: none, or no data here) */
long h3_cache_tag_from_datum(
	struct h3_cache const *cache,
	unsigned long datum);

/* size bytes of the tag data at address to out (FALSE: not all there) */
boolean h3_cache_read(
	struct h3_cache *cache,
	unsigned long address,
	unsigned long size,
	void *out);
/* size bytes (at most H3_CACHE_AT_MAXIMUM) at address, in one of the
cache's scratch buffers: good for the next 31 calls; NULL if not there */
void const *h3_cache_at(
	struct h3_cache *cache,
	unsigned long address,
	unsigned long size);
unsigned long h3_cache_read32(
	struct h3_cache *cache,
	unsigned long address);
short h3_cache_read16(
	struct h3_cache *cache,
	unsigned long address);
float h3_cache_readf(
	struct h3_cache *cache,
	unsigned long address);
/* a tag block at address: its count and its elements' address, every
element of element_size bytes there (FALSE: not) */
boolean h3_cache_block(
	struct h3_cache *cache,
	unsigned long address,
	unsigned long element_size,
	long *count,
	unsigned long *elements);
/* a tag block given other elements for this cache's readers (a map variant's objects over the
scenario's): from now on h3_cache_block at address gives count elements whose bytes are a copy of
data (count * element_size bytes), read as any tag data. The map's file is not touched. FALSE if
there is no room: the block stays the map's */
boolean h3_cache_overlay_block(
	struct h3_cache *cache,
	unsigned long address,
	unsigned long element_size,
	long count,
	void const *data);
/* a tag data reference at address: its size and its bytes' address */
boolean h3_cache_data(
	struct h3_cache *cache,
	unsigned long address,
	unsigned long *size,
	unsigned long *bytes);
long h3_cache_reference(
	struct h3_cache *cache,
	unsigned long address);
/* the first-person hands (a render model's tag) of one of the globals'
player representations (2 a multiplayer Spartan, 3 an Elite); NONE where
the map has none, or on an Xbox 360 map */
long h3_cache_player_hands(
	struct h3_cache *cache,
	long representation);
/* a string id's text ("" if not one) */
char const *h3_cache_string(
	struct h3_cache const *cache,
	unsigned long string_id);

/* (the other way) a string id by its text: 0 not one */
unsigned long h3_cache_string_id(
	struct h3_cache const *cache,
	char const *text);

/* a string list's (unic) English range of the map's strings: its first
string and how many (FALSE: not one) */
boolean h3_cache_unic_range(
	struct h3_cache *cache,
	long tag,
	long *first,
	long *count);
/* the English text (UTF-8; the cache's, good until it is closed) of a string
id among count of the map's strings from first - a string list's range; count
0: all of them. NULL: none */
char const *h3_cache_locale_text(
	struct h3_cache *cache,
	unsigned long string_id,
	long first,
	long count);

/* a resource (of a datum's low 16 bits), its control copied and fixed
up; FALSE if it cannot be */
boolean h3_cache_resource_get(
	struct h3_cache *cache,
	long index,
	struct h3_resource *resource);
void h3_resource_free(
	struct h3_resource *resource);
/* a fixed-up pointer of its control at offset: its kind (2, 4, 6: the
fixup's type, its top three bits, doubled) and offset (the low 29 bits);
FALSE if it is none or past the control */
boolean h3_resource_pointer(
	struct h3_resource const *resource,
	unsigned long offset,
	unsigned long *kind,
	unsigned long *target);
/* a word of its control (0 past it) */
unsigned long h3_resource_read32(
	struct h3_resource const *resource,
	unsigned long offset);
/* size bytes at offset of a resource's data - its required part's, then
its optional part's after it (part_size) - into out; FALSE if not there */
boolean h3_resource_data_read(
	struct h3_cache *cache,
	struct h3_resource const *resource,
	unsigned long offset,
	unsigned long size,
	void *out);
/* a page's uncompressed size (0: no such page) */
unsigned long h3_cache_page_size(
	struct h3_cache *cache,
	long page);

/* a page's own record in the map as it is there (the file it is in, where,
its sizes and its data's checksums) copied to out: its bytes, 0 if there is
no such page or size is under H3_CACHE_PAGE_RECORD_SIZE - what says two
reads of a page give the same bytes (a memo's key) */
enum { H3_CACHE_PAGE_RECORD_SIZE = 0x58 };
unsigned long h3_cache_page_record(
	struct h3_cache *cache,
	long page,
	unsigned char *out,
	unsigned long size);

/* the requests read, one pass over each page they name (its deflate
stream inflated once, a window at a time); FALSE (and why) if a page cannot
be read - the requests got before it are done - or control's word stopped
it. control may be NULL */
boolean h3_cache_pages_read(
	struct h3_cache *cache,
	struct h3_page_request *requests,
	long count,
	char *why,
	long why_size,
	struct h3_cache_read_control const *control);
/* the same, each request's buffer the make's scratch (h2_heap_scratch_malloc:
outside the window on a console whose Xbox addresses are a window of its
memory) - for bytes the make reads and lets go and the game never points at */
boolean h3_cache_pages_read_scratch(
	struct h3_cache *cache,
	struct h3_page_request *requests,
	long count,
	char *why,
	long why_size);

/* (the point of use: the cache file thread's, after the make) size bytes at
offset of a page's uncompressed data into out. A raw deflate page is begun
at its last access point at or before offset - the places its inflating can
begin again, kept every megabyte of its output as it is inflated here: the
first read of a page inflates it from its start, the later ones a megabyte
or less before what they want. FALSE if the bytes cannot be read */
boolean h3_cache_page_range_read(
	struct h3_cache *cache,
	long page,
	unsigned long offset,
	unsigned long size,
	void *out);
/* (the log) the access points' windows' bytes held, and the bytes those
reads inflated */
unsigned long h3_cache_access_bytes(
	struct h3_cache const *cache);
unsigned long long h3_cache_access_inflated(
	struct h3_cache const *cache);
/* every page's access points let go but those of the pages named */
void h3_cache_access_keep(
	struct h3_cache *cache,
	long const *pages,
	long page_count);
/* the tag section's blocks and scratch buffers let go (read again when
wanted): a cache kept for its pages alone */
void h3_cache_trim(
	struct h3_cache *cache);

/* how many English strings the map has (0: none read) */
long h3_cache_locale_count(
	struct h3_cache *cache);
/* the English text (UTF-8, as h3_cache_locale_text's) of the map's index-th
string, its string id in *string_id (either may be NULL): a string list's
strings in order, from the first of its range. NULL past the last */
char const *h3_cache_locale_text_at(
	struct h3_cache *cache,
	long index,
	unsigned long *string_id);

/* (an MCC Workshop map's check before it plays, halo2_mode.c) its pages in
shared files: how many, how many stored (codec -1), and a sample of them
read (up to H3_CACHE_CHECK_SAMPLES, spread over them; a compressed one
inflated, its first 4 MB at most). On a shared.map the map wasn't built for
about half of such reads fail (46-56% in all 5 cases surveyed) */
enum { H3_CACHE_CHECK_SAMPLES = 64 };

struct h3_cache_shared_check
{
	long shared_pages;
	long stored_pages;
	long sampled;
	long failed;
	/* the map's pages are in the zone's layout (an Editing Kit map's) */
	boolean zone_layout;
	/* a stored page in a shared file that has a section table: MCC's own
	layout, which a stored page at a file offset can't be told right in */
	boolean stored_in_sectioned;
	/* the shared file of the first page that failed ("" none) */
	char failed_file[64];
};

void h3_cache_shared_pages_check(
	struct h3_cache *cache,
	struct h3_cache_shared_check *check);

/* a thread's reads of the cache noted from now on (one recording at a
time: FALSE if another is on) */
boolean h3_cache_record_begin(
	struct h3_cache *cache);
/* the recording ended: its notes, sorted, a range met by another one range
(malloc'd: the caller frees; NULL and 0 if none or out of memory), and their
sum (h3_cache_record_sum). FALSE if the notes were not all kept */
boolean h3_cache_record_end(
	struct h3_cache *cache,
	struct h3_cache_note **notes,
	long *count,
	unsigned long long *sum);
/* what the notes read now: a 64-bit sum of the notes and of every byte,
entry and text they name */
unsigned long long h3_cache_record_sum(
	struct h3_cache *cache,
	struct h3_cache_note const *notes,
	long count);

#endif
