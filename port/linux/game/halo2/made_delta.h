/*
MADE_DELTA.H - a made level's files sent again as only what changed (the delta)

A level made ahead for the Vita (vitamaps/<title>/<level>/: Halo 3's pack, image and bind, Halo 2's made level file) is
tens to hundreds of megabytes, and an engine update that changes a few bytes of it would send all of it again. Each
file is cut into chunks where its own bytes say (a rolling hash over the last 64 bytes: content-defined, so bytes put
in or taken out move only the chunks around them, not every chunk after them), and each chunk is known by its length
and a 64-bit hash. The folder's index (delta.idx) lists every file's size, hash and chunks.

A sender (Setup) reads the card's index, and for a file that changed sends a patch: the chunks the card's copy already
has, by place (copy), and the new ones' bytes (literal). The card applies it the next time the level is opened: the
new file is written beside the old one, checked chunk by chunk against the target index, and only then put in the old
one's place. Nothing on the card is changed until a whole new file is checked, so a send cut short leaves the level as
it was.

On the card:
	delta.idx          the files as they are (settled), written by whoever made them so (the card, or a whole send)
	delta.idx.next     a send's target: every file's index after it (the last file a send puts)
	<file>.dpatch      a patch from the settled <file> to the target
	<file>.dnew        a whole new <file> (when a patch would not be smaller)
made_delta_settle puts the pending ones in place and writes delta.idx; a folder with no delta.idx is left alone.

Every field little-endian at a fixed width (pack_record.h), so the PC's and the Vita's files are the same bytes. Not
title-bound: any made file.
*/

#ifndef __MADE_DELTA_H
#define __MADE_DELTA_H

#include <stdio.h>

enum
{
	MADE_DELTA_CHUNK_MINIMUM = 8 * 1024,
	MADE_DELTA_CHUNK_AVERAGE = 32 * 1024,     /* (the mask's bits: one cut in this many bytes past the minimum) */
	MADE_DELTA_CHUNK_MAXIMUM = 128 * 1024,
	MADE_DELTA_NAME = 64,
	MADE_DELTA_WHY = 200
};

#define MADE_DELTA_INDEX_NAME "delta.idx"
#define MADE_DELTA_NEXT_NAME "delta.idx.next"
#define MADE_DELTA_PATCH_SUFFIX ".dpatch"
#define MADE_DELTA_NEW_SUFFIX ".dnew"

struct made_delta_chunk
{
	unsigned long long hash;
	unsigned long length;
};

struct made_delta_file
{
	char name[MADE_DELTA_NAME];
	unsigned long long size, hash;      /* (hash: of the chunks' hashes and lengths, in order) */
	long chunk_count;
	struct made_delta_chunk *chunks;
};

struct made_delta_index
{
	long file_count;
	struct made_delta_file *files;
};

/* the chunker, fed a file's bytes in any pieces */
struct made_delta_chunker
{
	unsigned long long gear, chunk_hash, size, whole;
	unsigned long length;
	long count, capacity;
	struct made_delta_chunk *chunks;    /* (NULL: kept only as counts and the whole hash) */
	int failed;
};

void made_delta_chunker_begin(struct made_delta_chunker *chunker, int keep_chunks);
void made_delta_chunker_feed(struct made_delta_chunker *chunker, unsigned char const *bytes, unsigned long size);
/* the last chunk closed; the file's size and hash, its chunks (handed over: free them) */
void made_delta_chunker_end(struct made_delta_chunker *chunker, struct made_delta_file *file);

/* a file's chunks (name: what the index calls it); FALSE: it could not be read */
int made_delta_file_chunks(char const *path, char const *name, struct made_delta_file *file);
void made_delta_file_free(struct made_delta_file *file);

/* the index as bytes (malloc'd; *size its length) and back; FALSE: not an index of this version, or not whole */
unsigned char *made_delta_index_bytes(struct made_delta_index const *index, unsigned long *size);
int made_delta_index_parse(unsigned char const *bytes, unsigned long size, struct made_delta_index *index);
int made_delta_index_write(char const *path, struct made_delta_index const *index);
int made_delta_index_read(char const *path, struct made_delta_index *index);
void made_delta_index_free(struct made_delta_index *index);
struct made_delta_file const *made_delta_index_find(struct made_delta_index const *index, char const *name);

/* a patch from base (the card's chunks) to target (the file at target_path, whose chunks are target's), written to
out; *literal the new bytes it carries. FALSE: target could not be read or out written */
int made_delta_patch_write(FILE *out, struct made_delta_file const *base, char const *target_path,
	struct made_delta_file const *target, unsigned long long *literal, unsigned long long *patch_size);
/* the bytes a patch from base to target would carry (no file read: the chunks alone) */
unsigned long long made_delta_literal_bytes(struct made_delta_file const *base, struct made_delta_file const *target);

/* base_path patched (patch_path) into out_path, checked against target; FALSE: why */
int made_delta_apply(char const *base_path, char const *patch_path, char const *out_path,
	struct made_delta_file const *target, char *why, unsigned long why_size);

/* the folder's pending patches and new files put in place (folder: its path with the separator at its end). FALSE: one
of them could not be (why: the first); the files it could are in place and the index says so. A folder without
delta.idx.next is left as it is (TRUE) */
int made_delta_settle(char const *folder, char *why, unsigned long why_size);

/* paths as the computer's own (a PC's sender, a test), not the modes' Xbox paths (the card's d:\vitamaps\...) */
void made_delta_host_paths(int on);

/* (a sender's side) a folder's files and its index made (delta.idx written there); names: the files, NULL-ended */
int made_delta_index_folder(char const *folder, char const *const *names, struct made_delta_index *index);

#endif
