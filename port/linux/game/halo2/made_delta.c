/*
MADE_DELTA.C - a made level's files sent again as only what changed (made_delta.h)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zlib.h>

#include "made_delta.h"
#include "pack_record.h"

void platform_log(const char *format, ...);

/* ---------- files: the unit's paths (the modes' Xbox paths, d:\vitamaps\..., h2_port.h) or the computer's own */

static int delta_host;

static FILE *delta_unit_fopen(char const *path, char const *mode) { return fopen(path, mode); }
static int delta_unit_remove(char const *path) { return remove(path); }
static int delta_unit_rename(char const *from, char const *to) { return rename(from, to); }
#undef fopen
#undef remove
#undef rename
static FILE *delta_fopen(char const *path, char const *mode) { return delta_host ? fopen(path, mode) : delta_unit_fopen(path, mode); }
static int delta_remove(char const *path) { return delta_host ? remove(path) : delta_unit_remove(path); }
static int delta_rename(char const *from, char const *to) { return delta_host ? rename(from, to) : delta_unit_rename(from, to); }
#define fopen delta_fopen
#define remove delta_remove
#define rename delta_rename

void made_delta_host_paths(int on)
{
	delta_host = on;
}

/* ---------- constants */

enum
{
	DELTA_INDEX_HEAD = 16,
	DELTA_INDEX_FILE = MADE_DELTA_NAME + 8 + 8 + 4,
	DELTA_INDEX_CHUNK = 4 + 8,
	DELTA_PATCH_HEAD = 64,
	DELTA_PATCH_OP = 1 + 8 + 4,
	DELTA_VERSION = 1,
	_delta_op_copy = 1,
	_delta_op_literal,
	DELTA_BUFFER = 64 * 1024
};
#define DELTA_INDEX_MAGIC 0x746C6433UL /* "3dlt" */
#define DELTA_PATCH_MAGIC 0x74706433UL /* "3dpt" */
#define DELTA_FNV_BASIS 14695981039346656037ULL
#define DELTA_FNV_PRIME 1099511628211ULL
/* (a cut where the gear hash's top 15 bits are zero: one in 32768 bytes past the minimum) */
#define DELTA_CUT_MASK (0x7FFFULL << 49)

/* ---------- the chunker */

/* the gear table: 256 fixed 64-bit values (splitmix64 from a fixed seed: the same on every build) */
static unsigned long long delta_gear[256];
static int delta_gear_made;

static void delta_gear_make(void)
{
	unsigned long long state = 0x3D17A5C0FFEE1234ULL;
	int k;

	if (delta_gear_made)
		return;
	for (k = 0; k < 256; k++)
	{
		unsigned long long z = (state += 0x9E3779B97F4A7C15ULL);

		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		delta_gear[k] = z ^ (z >> 31);
	}
	delta_gear_made = 1;
}

static unsigned long long delta_hash_bytes(unsigned long long hash, unsigned char const *bytes, unsigned long size)
{
	unsigned long i;

	for (i = 0; i < size; i++)
		hash = (hash ^ bytes[i]) * DELTA_FNV_PRIME;
	return hash;
}

static unsigned long delta_sum32(unsigned long sum, unsigned char const *bytes, unsigned long size)
{
	unsigned long i;

	for (i = 0; i < size; i++)
		sum = ((sum ^ bytes[i]) * 16777619UL) & 0xFFFFFFFFUL;
	return sum;
}

/* (the whole file's hash: its chunks' hashes and lengths, in order) */
static unsigned long long delta_whole_add(unsigned long long whole, unsigned long long hash, unsigned long length)
{
	unsigned char raw[12], *p = raw;

	pack_put(&p, hash, 8);
	pack_put(&p, length, 4);
	return delta_hash_bytes(whole, raw, sizeof(raw));
}

void made_delta_chunker_begin(struct made_delta_chunker *chunker, int keep_chunks)
{
	delta_gear_make();
	memset(chunker, 0, sizeof(*chunker));
	chunker->chunk_hash = DELTA_FNV_BASIS;
	chunker->whole = DELTA_FNV_BASIS;
	chunker->capacity = keep_chunks ? 0 : -1;
}

static void delta_chunk_close(struct made_delta_chunker *chunker)
{
	if (!chunker->length)
		return;
	chunker->whole = delta_whole_add(chunker->whole, chunker->chunk_hash, chunker->length);
	if (chunker->capacity >= 0 && !chunker->failed)
	{
		if (chunker->count == chunker->capacity)
		{
			long capacity = chunker->capacity ? 2 * chunker->capacity : 1024;
			struct made_delta_chunk *grown = realloc(chunker->chunks, (size_t)capacity * sizeof(*grown));

			if (!grown)
				chunker->failed = 1;
			else
				chunker->chunks = grown, chunker->capacity = capacity;
		}
		if (!chunker->failed)
		{
			chunker->chunks[chunker->count].hash = chunker->chunk_hash;
			chunker->chunks[chunker->count].length = chunker->length;
		}
	}
	chunker->count++;
	chunker->chunk_hash = DELTA_FNV_BASIS;
	chunker->length = 0;
	chunker->gear = 0;
}

void made_delta_chunker_feed(struct made_delta_chunker *chunker, unsigned char const *bytes, unsigned long size)
{
	unsigned long long gear = chunker->gear, hash = chunker->chunk_hash;
	unsigned long length = chunker->length, i;

	for (i = 0; i < size; i++)
	{
		unsigned char b = bytes[i];

		gear = (gear << 1) + delta_gear[b];
		hash = (hash ^ b) * DELTA_FNV_PRIME;
		length++;
		if (length >= MADE_DELTA_CHUNK_MAXIMUM || (length >= MADE_DELTA_CHUNK_MINIMUM && !(gear & DELTA_CUT_MASK)))
		{
			chunker->chunk_hash = hash;
			chunker->length = length;
			delta_chunk_close(chunker);
			gear = 0;
			hash = DELTA_FNV_BASIS;
			length = 0;
		}
	}
	chunker->gear = gear;
	chunker->chunk_hash = hash;
	chunker->length = length;
	chunker->size += size;
}

void made_delta_chunker_end(struct made_delta_chunker *chunker, struct made_delta_file *file)
{
	delta_chunk_close(chunker);
	file->size = chunker->size;
	file->hash = chunker->whole;
	file->chunk_count = chunker->count;
	file->chunks = chunker->capacity >= 0 ? chunker->chunks : NULL;
	chunker->chunks = NULL;
}

int made_delta_file_chunks(char const *path, char const *name, struct made_delta_file *file)
{
	struct made_delta_chunker chunker;
	unsigned char *buffer = malloc(DELTA_BUFFER);
	FILE *in = buffer ? fopen(path, "rb") : NULL;
	size_t got;
	int ok;

	memset(file, 0, sizeof(*file));
	if (!in)
	{
		free(buffer);
		return 0;
	}
	made_delta_chunker_begin(&chunker, 1);
	while ((got = fread(buffer, 1, DELTA_BUFFER, in)) > 0)
		made_delta_chunker_feed(&chunker, buffer, (unsigned long)got);
	ok = !ferror(in) && !chunker.failed;
	fclose(in);
	free(buffer);
	made_delta_chunker_end(&chunker, file);
	strncpy(file->name, name, MADE_DELTA_NAME - 1);
	if (!ok)
		made_delta_file_free(file);
	return ok;
}

void made_delta_file_free(struct made_delta_file *file)
{
	free(file->chunks);
	file->chunks = NULL;
	file->chunk_count = 0;
}

/* ---------- the index */

unsigned char *made_delta_index_bytes(struct made_delta_index const *index, unsigned long *size)
{
	unsigned long bytes = DELTA_INDEX_HEAD + PACK_FOOTER_BYTES, chunks = 0, footer[PACK_FOOTER_WORDS];
	unsigned char *out, *p;
	long f, c;

	for (f = 0; f < index->file_count; f++)
	{
		bytes += DELTA_INDEX_FILE + (unsigned long)index->files[f].chunk_count * DELTA_INDEX_CHUNK;
		chunks += (unsigned long)index->files[f].chunk_count;
	}
	if (!(out = malloc(bytes)))
		return NULL;
	p = out;
	pack_put(&p, DELTA_INDEX_MAGIC, 4);
	pack_put(&p, DELTA_VERSION, 4);
	pack_put(&p, (unsigned long long)index->file_count, 4);
	pack_put(&p, 0, 4);
	for (f = 0; f < index->file_count; f++)
	{
		struct made_delta_file const *file = &index->files[f];

		pack_put_string(&p, file->name, MADE_DELTA_NAME);
		pack_put(&p, file->size, 8);
		pack_put(&p, file->hash, 8);
		pack_put(&p, (unsigned long long)file->chunk_count, 4);
		for (c = 0; c < file->chunk_count; c++)
		{
			pack_put(&p, file->chunks[c].length, 4);
			pack_put(&p, file->chunks[c].hash, 8);
		}
	}
	memset(footer, 0, sizeof(footer));
	footer[0] = DELTA_INDEX_MAGIC;
	footer[1] = (unsigned long)index->file_count;
	footer[2] = chunks;
	footer[3] = delta_sum32(2166136261UL, out, (unsigned long)(p - out));
	footer[PACK_FOOTER_WORDS - 1] = DELTA_VERSION;
	pack_footer_put(p, footer);
	*size = bytes;
	return out;
}

int made_delta_index_parse(unsigned char const *bytes, unsigned long size, struct made_delta_index *index)
{
	unsigned char const *p = bytes;
	unsigned long footer[PACK_FOOTER_WORDS], count, chunks = 0;
	long f, c;

	memset(index, 0, sizeof(*index));
	if (size < DELTA_INDEX_HEAD + PACK_FOOTER_BYTES)
		return 0;
	pack_footer_get(bytes + size - PACK_FOOTER_BYTES, footer);
	if (footer[0] != DELTA_INDEX_MAGIC || footer[PACK_FOOTER_WORDS - 1] != DELTA_VERSION ||
		footer[3] != delta_sum32(2166136261UL, bytes, size - PACK_FOOTER_BYTES) ||
		pack_get(&p, 4) != DELTA_INDEX_MAGIC || pack_get(&p, 4) != DELTA_VERSION)
		return 0;
	count = (unsigned long)pack_get(&p, 4);
	p += 4;
	if (count != footer[1] || count > 4096 || !(index->files = calloc(count + 1, sizeof(*index->files))))
		return 0;
	index->file_count = (long)count;
	for (f = 0; f < index->file_count; f++)
	{
		struct made_delta_file *file = &index->files[f];

		if ((unsigned long)(p - bytes) + DELTA_INDEX_FILE > size - PACK_FOOTER_BYTES)
			break;
		memcpy(file->name, p, MADE_DELTA_NAME);
		file->name[MADE_DELTA_NAME - 1] = 0;
		p += MADE_DELTA_NAME;
		file->size = pack_get(&p, 8);
		file->hash = pack_get(&p, 8);
		file->chunk_count = (long)pack_get(&p, 4);
		if (file->chunk_count < 0 || (unsigned long)(p - bytes) + (unsigned long)file->chunk_count * DELTA_INDEX_CHUNK >
			size - PACK_FOOTER_BYTES || !(file->chunks = malloc((size_t)file->chunk_count * sizeof(*file->chunks) + 1)))
			break;
		for (c = 0; c < file->chunk_count; c++)
		{
			file->chunks[c].length = (unsigned long)pack_get(&p, 4);
			file->chunks[c].hash = pack_get(&p, 8);
		}
		chunks += (unsigned long)file->chunk_count;
	}
	if (f != index->file_count || chunks != footer[2] || (unsigned long)(p - bytes) != size - PACK_FOOTER_BYTES)
	{
		made_delta_index_free(index);
		return 0;
	}
	return 1;
}

int made_delta_index_write(char const *path, struct made_delta_index const *index)
{
	unsigned long size;
	unsigned char *bytes = made_delta_index_bytes(index, &size);
	FILE *out = bytes ? fopen(path, "wb") : NULL;
	int ok = out && fwrite(bytes, 1, size, out) == size;

	if (out && fclose(out))
		ok = 0;
	free(bytes);
	return ok;
}

int made_delta_index_read(char const *path, struct made_delta_index *index)
{
	FILE *in = fopen(path, "rb");
	unsigned char *bytes = NULL;
	long size = -1;
	int ok = 0;

	memset(index, 0, sizeof(*index));
	if (!in)
		return 0;
	if (!fseek(in, 0, SEEK_END) && (size = ftell(in)) > 0 && size < 64L * 1024 * 1024 && !fseek(in, 0, SEEK_SET) &&
		(bytes = malloc((size_t)size)) && fread(bytes, 1, (size_t)size, in) == (size_t)size)
		ok = made_delta_index_parse(bytes, (unsigned long)size, index);
	fclose(in);
	free(bytes);
	return ok;
}

void made_delta_index_free(struct made_delta_index *index)
{
	long f;

	for (f = 0; index->files && f < index->file_count; f++)
		free(index->files[f].chunks);
	free(index->files);
	memset(index, 0, sizeof(*index));
}

struct made_delta_file const *made_delta_index_find(struct made_delta_index const *index, char const *name)
{
	long f;

	for (f = 0; index && f < index->file_count; f++)
		if (!strcmp(index->files[f].name, name))
			return &index->files[f];
	return NULL;
}

/* ---------- patches */

/* the base's chunks by hash (an open-addressed table of indices + 1), for the patch writer */
struct delta_lookup
{
	struct made_delta_file const *base;
	unsigned long long *offsets;
	long *slots;
	unsigned long mask;
};

static int delta_lookup_make(struct delta_lookup *lookup, struct made_delta_file const *base)
{
	unsigned long slots = 16, k;
	unsigned long long at = 0;
	long c;

	memset(lookup, 0, sizeof(*lookup));
	lookup->base = base;
	while (base && slots < 2UL * (unsigned long)base->chunk_count + 16)
		slots *= 2;
	lookup->mask = slots - 1;
	lookup->slots = calloc(slots, sizeof(*lookup->slots));
	lookup->offsets = malloc(((size_t)(base ? base->chunk_count : 0) + 1) * sizeof(*lookup->offsets));
	if (!lookup->slots || !lookup->offsets)
		return 0;
	for (c = 0; base && c < base->chunk_count; c++)
	{
		lookup->offsets[c] = at;
		at += base->chunks[c].length;
		for (k = (unsigned long)base->chunks[c].hash & lookup->mask; lookup->slots[k]; k = (k + 1) & lookup->mask)
			;
		lookup->slots[k] = c + 1;
	}
	return 1;
}

/* the base's chunk with this hash and length (the first such), or -1 */
static long delta_lookup_find(struct delta_lookup const *lookup, struct made_delta_chunk const *chunk)
{
	unsigned long k;

	for (k = (unsigned long)chunk->hash & lookup->mask; lookup->slots[k]; k = (k + 1) & lookup->mask)
	{
		long c = lookup->slots[k] - 1;

		if (lookup->base->chunks[c].hash == chunk->hash && lookup->base->chunks[c].length == chunk->length)
			return c;
	}
	return -1;
}

static void delta_lookup_free(struct delta_lookup *lookup)
{
	free(lookup->slots);
	free(lookup->offsets);
}

unsigned long long made_delta_literal_bytes(struct made_delta_file const *base, struct made_delta_file const *target)
{
	struct delta_lookup lookup;
	unsigned long long literal = 0;
	long c;

	if (!delta_lookup_make(&lookup, base))
	{
		delta_lookup_free(&lookup);
		return target->size;
	}
	for (c = 0; c < target->chunk_count; c++)
		if (delta_lookup_find(&lookup, &target->chunks[c]) < 0)
			literal += target->chunks[c].length;
	delta_lookup_free(&lookup);
	return literal;
}

/* (a patch's bytes: the head, the ops - each literal's bytes after it, deflated where that is smaller -, the footer) */
#ifndef HALO_VITA
/* (stb's zlib writer, public domain: the PC's side alone writes patches) */
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "../../../third_party/stb/stb_image_write.h"

struct delta_out
{
	FILE *file;
	unsigned long sum;
	unsigned long long size;
	int ok;
};

static void delta_out_put(struct delta_out *out, unsigned char const *bytes, unsigned long size)
{
	if (out->ok && size && fwrite(bytes, 1, size, out->file) != size)
		out->ok = 0;
	out->sum = delta_sum32(out->sum, bytes, size);
	out->size += size;
}

/* an op: its kind, a copy's place in the base (a literal's deflated size: 0 its bytes as they are), its length */
static void delta_op_put(struct delta_out *out, int kind, unsigned long long offset, unsigned long length)
{
	unsigned char raw[DELTA_PATCH_OP], *p = raw;

	pack_put(&p, (unsigned long long)kind, 1);
	pack_put(&p, offset, 8);
	pack_put(&p, length, 4);
	delta_out_put(out, raw, sizeof(raw));
}

static void delta_literal_put(struct delta_out *out, unsigned char *bytes, unsigned long length)
{
	int packed_size = 0;
	unsigned char *packed = stbi_zlib_compress(bytes, (int)length, &packed_size, 8);

	if (packed && packed_size > 0 && (unsigned long)packed_size < length - length / 32)
	{
		delta_op_put(out, _delta_op_literal, (unsigned long long)packed_size, length);
		delta_out_put(out, packed, (unsigned long)packed_size);
	}
	else
	{
		delta_op_put(out, _delta_op_literal, 0, length);
		delta_out_put(out, bytes, length);
	}
	STBIW_FREE(packed);
}

int made_delta_patch_write(FILE *file, struct made_delta_file const *base, char const *target_path,
	struct made_delta_file const *target, unsigned long long *literal, unsigned long long *patch_size)
{
	struct delta_lookup lookup;
	struct delta_out out;
	unsigned char head[DELTA_PATCH_HEAD], raw[PACK_FOOTER_BYTES], *p, *buffer = malloc(MADE_DELTA_CHUNK_MAXIMUM);
	unsigned long footer[PACK_FOOTER_WORDS], ops = 0;
	unsigned long long copy_at = 0, copy_length = 0, at = 0, new_bytes = 0;
	FILE *in = buffer ? fopen(target_path, "rb") : NULL;
	long c;
	int ok;

	memset(&lookup, 0, sizeof(lookup));
	memset(&out, 0, sizeof(out));
	out.file = file;
	out.sum = 2166136261UL;
	out.ok = 1;
	ok = in && delta_lookup_make(&lookup, base);
	if (ok)
	{
		for (c = 0; c < target->chunk_count; c++)
			if (delta_lookup_find(&lookup, &target->chunks[c]) < 0)
				new_bytes += target->chunks[c].length;
		memset(head, 0, sizeof(head));
		p = head;
		pack_put(&p, DELTA_PATCH_MAGIC, 4);
		pack_put(&p, DELTA_VERSION, 4);
		pack_put(&p, base ? base->size : 0, 8);
		pack_put(&p, base ? base->hash : 0, 8);
		pack_put(&p, target->size, 8);
		pack_put(&p, target->hash, 8);
		pack_put(&p, new_bytes, 8);
		delta_out_put(&out, head, sizeof(head));
		for (c = 0; ok && c < target->chunk_count; c++)
		{
			struct made_delta_chunk const *chunk = &target->chunks[c];
			long from = delta_lookup_find(&lookup, chunk);

			if (from >= 0)
			{
				/* (a copy: run on from the last one if its bytes follow it in the base) */
				if (copy_length && lookup.offsets[from] == copy_at + copy_length && copy_length + chunk->length < 0x80000000ULL)
					copy_length += chunk->length;
				else
				{
					if (copy_length)
						delta_op_put(&out, _delta_op_copy, copy_at, (unsigned long)copy_length), ops++;
					copy_at = lookup.offsets[from];
					copy_length = chunk->length;
				}
			}
			else
			{
				if (copy_length)
					delta_op_put(&out, _delta_op_copy, copy_at, (unsigned long)copy_length), ops++;
				copy_length = 0;
				ok = !fseek(in, (long)at, SEEK_SET) && fread(buffer, 1, chunk->length, in) == chunk->length;
				if (ok)
					delta_literal_put(&out, buffer, chunk->length), ops++;
			}
			at += chunk->length;
		}
		if (ok && copy_length)
			delta_op_put(&out, _delta_op_copy, copy_at, (unsigned long)copy_length), ops++;
		memset(footer, 0, sizeof(footer));
		footer[0] = DELTA_PATCH_MAGIC;
		footer[1] = ops;
		footer[2] = out.sum;
		footer[PACK_FOOTER_WORDS - 1] = DELTA_VERSION;
		pack_footer_put(raw, footer);
		if (ok)
			delta_out_put(&out, raw, sizeof(raw));
	}
	delta_lookup_free(&lookup);
	if (in)
		fclose(in);
	free(buffer);
	if (literal)
		*literal = new_bytes;
	if (patch_size)
		*patch_size = out.size;
	return ok && out.ok;
}
#endif

/* (a target's chunks against what was written) */
static int delta_same_chunks(struct made_delta_file const *a, struct made_delta_file const *b)
{
	long c;

	if (a->size != b->size || a->hash != b->hash || a->chunk_count != b->chunk_count)
		return 0;
	for (c = 0; c < a->chunk_count; c++)
		if (a->chunks[c].hash != b->chunks[c].hash || a->chunks[c].length != b->chunks[c].length)
			return 0;
	return 1;
}

int made_delta_apply(char const *base_path, char const *patch_path, char const *out_path,
	struct made_delta_file const *target, char *why, unsigned long why_size)
{
	struct made_delta_chunker chunker;
	struct made_delta_file made;
	unsigned char head[DELTA_PATCH_HEAD], raw[PACK_FOOTER_BYTES], op[DELTA_PATCH_OP];
	unsigned char *buffer = malloc(DELTA_BUFFER), *packed = malloc(2 * MADE_DELTA_CHUNK_MAXIMUM), *plain = malloc(MADE_DELTA_CHUNK_MAXIMUM);
	unsigned char const *q;
	unsigned long footer[PACK_FOOTER_WORDS], sum = 2166136261UL, n;
	unsigned long long base_size, target_size, target_hash;
	FILE *patch = fopen(patch_path, "rb"), *base = NULL, *out = NULL;
	long patch_size = -1, at;
	int ok = 0;

	why[0] = 0;
	memset(&made, 0, sizeof(made));
	made_delta_chunker_begin(&chunker, 1);
	if (!buffer || !packed || !plain || !patch)
	{
		snprintf(why, why_size, "the patch cannot be read");
		goto done;
	}
	if (fseek(patch, 0, SEEK_END) || (patch_size = ftell(patch)) < DELTA_PATCH_HEAD + PACK_FOOTER_BYTES ||
		fseek(patch, -(long)PACK_FOOTER_BYTES, SEEK_END) || fread(raw, 1, sizeof(raw), patch) != sizeof(raw) ||
		fseek(patch, 0, SEEK_SET) || fread(head, 1, sizeof(head), patch) != sizeof(head))
	{
		snprintf(why, why_size, "the patch is not whole");
		goto done;
	}
	pack_footer_get(raw, footer);
	q = head;
	if (pack_get(&q, 4) != DELTA_PATCH_MAGIC || pack_get(&q, 4) != DELTA_VERSION || footer[0] != DELTA_PATCH_MAGIC ||
		footer[PACK_FOOTER_WORDS - 1] != DELTA_VERSION)
	{
		snprintf(why, why_size, "not a patch of this version");
		goto done;
	}
	sum = delta_sum32(sum, head, sizeof(head));
	base_size = pack_get(&q, 8);
	q += 8;
	target_size = pack_get(&q, 8);
	target_hash = pack_get(&q, 8);
	if (target && (target_size != target->size || target_hash != target->hash))
	{
		snprintf(why, why_size, "the patch is not for the target the index names");
		goto done;
	}
	if (base_size && !(base = fopen(base_path, "rb")))
	{
		snprintf(why, why_size, "the file it patches is not there");
		goto done;
	}
	if (base && (fseek(base, 0, SEEK_END) || (unsigned long long)ftell(base) != base_size))
	{
		snprintf(why, why_size, "the file it patches is not the one it was made from (its size)");
		goto done;
	}
	if (!(out = fopen(out_path, "wb")))
	{
		snprintf(why, why_size, "the new file cannot be written");
		goto done;
	}
	ok = 1;
	for (n = 0; ok && n < footer[1]; n++)
	{
		unsigned long long offset;
		unsigned long length, done_bytes;
		int kind;

		if (!(ok = fread(op, 1, sizeof(op), patch) == sizeof(op)))
			break;
		sum = delta_sum32(sum, op, sizeof(op));
		q = op;
		kind = (int)pack_get(&q, 1);
		offset = pack_get(&q, 8);
		length = (unsigned long)pack_get(&q, 4);
		if (kind == _delta_op_copy)
		{
			ok = base && offset + length <= base_size && !fseek(base, (long)offset, SEEK_SET);
			for (done_bytes = 0; ok && done_bytes < length; done_bytes += (unsigned long)DELTA_BUFFER)
			{
				unsigned long piece = length - done_bytes < DELTA_BUFFER ? length - done_bytes : DELTA_BUFFER;

				ok = fread(buffer, 1, piece, base) == piece && fwrite(buffer, 1, piece, out) == piece;
				made_delta_chunker_feed(&chunker, buffer, piece);
			}
		}
		else if (kind == _delta_op_literal && length <= MADE_DELTA_CHUNK_MAXIMUM && offset <= 2UL * MADE_DELTA_CHUNK_MAXIMUM)
		{
			/* (a literal: its bytes as they are, or deflated - offset their deflated size) */
			if (!offset)
				ok = fread(plain, 1, length, patch) == length;
			else
			{
				uLongf got = length;

				ok = fread(packed, 1, (size_t)offset, patch) == (size_t)offset &&
					uncompress(plain, &got, packed, (uLong)offset) == Z_OK && got == length;
				if (ok)
					sum = delta_sum32(sum, packed, (unsigned long)offset);
			}
			if (ok && !offset)
				sum = delta_sum32(sum, plain, length);
			ok = ok && fwrite(plain, 1, length, out) == length;
			made_delta_chunker_feed(&chunker, plain, length);
		}
		else
			ok = 0;
	}
	at = ok ? ftell(patch) : -1;
	if (!ok)
		snprintf(why, why_size, "the patch's steps could not be followed (one past its file's end, or a read or write failed)");
	else if (at != patch_size - (long)PACK_FOOTER_BYTES || sum != footer[2])
		ok = 0, snprintf(why, why_size, "the patch is not whole (its sum)");
	if (fclose(out))
		ok = 0, snprintf(why, why_size, "the new file could not be written whole");
	out = NULL;
	made_delta_chunker_end(&chunker, &made);
	if (ok && made.size != target_size)
		ok = 0, snprintf(why, why_size, "the new file is not the target's size");
	else if (ok && target && !delta_same_chunks(&made, target))
		ok = 0, snprintf(why, why_size, "the new file's chunks are not the target's");
	else if (ok && made.hash != target_hash)
		ok = 0, snprintf(why, why_size, "the new file is not the target (its hash)");
	if (!ok)
		remove(out_path);
done:
	made_delta_file_free(&made);
	if (out)
	{
		fclose(out);
		remove(out_path);
	}
	if (base)
		fclose(base);
	if (patch)
		fclose(patch);
	free(buffer);
	free(packed);
	free(plain);
	free(chunker.chunks);
	return ok;
}

/* ---------- a patch put in place where it changes nothing's place (a fog's bytes in the tags)

When the target is the base's size and every copy of the patch is from its own place, the patch writes its literal
chunks into the file where they go and leaves the rest: a few hundred kilobytes written on the card, not the whole
file again. First a journal (<file>.dundo: each place's old bytes) is written whole; then the chunks; then each is read
back and checked against the target's chunk. A step that fails puts the old bytes back; a journal found at the next
settle (a run cut off mid-way) is put back first, so the file is always the base or the target. */

#define DELTA_UNDO_SUFFIX ".dundo"
#define DELTA_UNDO_MAGIC 0x6F646433UL /* "3ddo" */

struct delta_place
{
	unsigned long long at;
	unsigned long length, packed;   /* (packed: its deflated size, 0 as it is) */
	long patch_at;                  /* its bytes' place in the patch */
	long chunk;                     /* the target's chunk it is */
};

/* the journal's places put back into the file: TRUE done (or no journal) */
static int delta_undo(char const *file_path, char const *undo_path)
{
	unsigned char head[16], raw[12], *buffer = malloc(MADE_DELTA_CHUNK_MAXIMUM);
	unsigned char const *q;
	unsigned long count, n, length;
	unsigned long long at;
	FILE *undo = fopen(undo_path, "rb"), *file = NULL;
	int ok;

	if (!undo)
	{
		free(buffer);
		return 1;
	}
	ok = buffer && fread(head, 1, sizeof(head), undo) == sizeof(head) && (q = head, pack_get(&q, 4) == DELTA_UNDO_MAGIC) &&
		(file = fopen(file_path, "r+b")) != NULL;
	count = ok ? (unsigned long)pack_get(&q, 4) : 0;
	for (n = 0; ok && n < count; n++)
	{
		ok = fread(raw, 1, sizeof(raw), undo) == sizeof(raw);
		q = raw;
		at = pack_get(&q, 8);
		length = (unsigned long)pack_get(&q, 4);
		ok = ok && length <= MADE_DELTA_CHUNK_MAXIMUM && fread(buffer, 1, length, undo) == length &&
			!fseek(file, (long)at, SEEK_SET) && fwrite(buffer, 1, length, file) == length;
	}
	if (file && fclose(file))
		ok = 0;
	fclose(undo);
	free(buffer);
	if (ok)
		remove(undo_path);
	return ok;
}

/* 1 put in place, 0 not (the file as it was), -1 not a patch that keeps every place (written beside instead) */
static int delta_apply_in_place(char const *file_path, char const *patch_path, struct made_delta_file const *had,
	struct made_delta_file const *target, char *why, unsigned long why_size)
{
	unsigned char head[DELTA_PATCH_HEAD], raw[PACK_FOOTER_BYTES], op[DELTA_PATCH_OP], undo_head[16], *p;
	unsigned char *plain = malloc(MADE_DELTA_CHUNK_MAXIMUM), *packed = malloc(2 * MADE_DELTA_CHUNK_MAXIMUM);
	unsigned char const *q;
	unsigned long footer[PACK_FOOTER_WORDS], sum = 2166136261UL, n, count = 0, capacity = 0;
	unsigned long long at = 0, chunk_at = 0, base_size, base_hash;
	struct delta_place *places = NULL;
	char undo_path[600];
	char const *test_cut = getenv("MADE_DELTA_TEST_CUT");
	FILE *patch = fopen(patch_path, "rb"), *undo = NULL, *file = NULL;
	long chunk = 0, patch_size = -1;
	int result = -1, written = 0;

	why[0] = 0;
	snprintf(undo_path, sizeof(undo_path), "%s%s", file_path, DELTA_UNDO_SUFFIX);
	if (!plain || !packed || !patch || !had || had->size != target->size)
		goto done;
	if (fseek(patch, 0, SEEK_END) || (patch_size = ftell(patch)) < DELTA_PATCH_HEAD + PACK_FOOTER_BYTES ||
		fseek(patch, -(long)PACK_FOOTER_BYTES, SEEK_END) || fread(raw, 1, sizeof(raw), patch) != sizeof(raw) ||
		fseek(patch, 0, SEEK_SET) || fread(head, 1, sizeof(head), patch) != sizeof(head))
		goto done;
	pack_footer_get(raw, footer);
	q = head;
	if (pack_get(&q, 4) != DELTA_PATCH_MAGIC || pack_get(&q, 4) != DELTA_VERSION || footer[0] != DELTA_PATCH_MAGIC)
		goto done;
	base_size = pack_get(&q, 8);
	base_hash = pack_get(&q, 8);
	if (base_size != had->size || base_hash != had->hash || pack_get(&q, 8) != target->size || pack_get(&q, 8) != target->hash)
		goto done;
	sum = delta_sum32(sum, head, sizeof(head));
	/* (every op read and summed; each copy from its own place, each literal one of the target's chunks) */
	for (n = 0; n < footer[1]; n++)
	{
		unsigned long long offset;
		unsigned long length;
		int kind;

		if (fread(op, 1, sizeof(op), patch) != sizeof(op))
			goto done;
		sum = delta_sum32(sum, op, sizeof(op));
		q = op;
		kind = (int)pack_get(&q, 1);
		offset = pack_get(&q, 8);
		length = (unsigned long)pack_get(&q, 4);
		if (kind == _delta_op_copy)
		{
			if (offset != at)
				goto done;
		}
		else if (kind == _delta_op_literal && length <= MADE_DELTA_CHUNK_MAXIMUM && offset <= 2UL * MADE_DELTA_CHUNK_MAXIMUM)
		{
			unsigned long stored = offset ? (unsigned long)offset : length;

			while (chunk < target->chunk_count && chunk_at < at)
				chunk_at += target->chunks[chunk++].length;
			if (chunk >= target->chunk_count || chunk_at != at || target->chunks[chunk].length != length)
				goto done;
			if (count == capacity)
			{
				struct delta_place *grown;

				capacity = capacity ? 2 * capacity : 64;
				if (!(grown = realloc(places, capacity * sizeof(*grown))))
					goto done;
				places = grown;
			}
			places[count].at = at;
			places[count].length = length;
			places[count].packed = (unsigned long)offset;
			places[count].patch_at = ftell(patch);
			places[count].chunk = chunk;
			count++;
			if (fread(packed, 1, stored, patch) != stored)
				goto done;
			sum = delta_sum32(sum, packed, stored);
		}
		else
			goto done;
		at += length;
	}
	if (at != target->size || ftell(patch) != patch_size - (long)PACK_FOOTER_BYTES || sum != footer[2])
	{
		result = 0;
		snprintf(why, why_size, "the patch is not whole (its sum)");
		goto done;
	}
	/* (the journal: each place's old bytes) */
	result = 0;
	if (!(file = fopen(file_path, "rb")) || !(undo = fopen(undo_path, "wb")))
	{
		snprintf(why, why_size, "the file or its journal cannot be opened");
		goto done;
	}
	p = undo_head;
	pack_put(&p, DELTA_UNDO_MAGIC, 4);
	pack_put(&p, count, 4);
	pack_put(&p, 0, 8);
	written = fwrite(undo_head, 1, sizeof(undo_head), undo) == sizeof(undo_head);
	for (n = 0; written && n < count; n++)
	{
		unsigned char place[12];

		p = place;
		pack_put(&p, places[n].at, 8);
		pack_put(&p, places[n].length, 4);
		written = fwrite(place, 1, sizeof(place), undo) == sizeof(place) && !fseek(file, (long)places[n].at, SEEK_SET) &&
			fread(plain, 1, places[n].length, file) == places[n].length && fwrite(plain, 1, places[n].length, undo) == places[n].length;
	}
	fclose(file);
	file = NULL;
	if (fclose(undo))
		written = 0;
	undo = NULL;
	if (!written)
	{
		snprintf(why, why_size, "its journal could not be written (no room on the card?)");
		remove(undo_path);
		goto done;
	}
	/* (the chunks written where they go, then each read back and checked) */
	written = (file = fopen(file_path, "r+b")) != NULL;
	for (n = 0; written && n < count; n++)
	{
		unsigned long stored = places[n].packed ? places[n].packed : places[n].length;

		written = !fseek(patch, places[n].patch_at, SEEK_SET) && fread(packed, 1, stored, patch) == stored;
		if (written && places[n].packed)
		{
			uLongf got = places[n].length;

			written = uncompress(plain, &got, packed, (uLong)stored) == Z_OK && got == places[n].length;
		}
		else if (written)
			memcpy(plain, packed, stored);
		written = written && !fseek(file, (long)places[n].at, SEEK_SET) && fwrite(plain, 1, places[n].length, file) == places[n].length;
	}
	if (file && fclose(file))
		written = 0;
	file = NULL;
	/* (tests: MADE_DELTA_TEST_CUT=1 - the run cut off here, the chunks written, the journal and the patch left) */
	if (written && test_cut && atoi(test_cut))
		exit(3);
	if (written && (file = fopen(file_path, "rb")) != NULL)
	{
		for (n = 0; written && n < count; n++)
			written = !fseek(file, (long)places[n].at, SEEK_SET) && fread(plain, 1, places[n].length, file) == places[n].length &&
				delta_hash_bytes(DELTA_FNV_BASIS, plain, places[n].length) == target->chunks[places[n].chunk].hash;
		fclose(file);
		file = NULL;
	}
	else
		written = 0;
	if (!written)
	{
		snprintf(why, why_size, "the patch's chunks could not be written where they go (%s)", delta_undo(file_path, undo_path) ?
			"the file put back as it was" : "the file NOT put back: its journal kept");
		goto done;
	}
	remove(undo_path);
	result = 1;
done:
	if (file)
		fclose(file);
	if (undo)
		fclose(undo);
	if (patch)
		fclose(patch);
	free(places);
	free(plain);
	free(packed);
	return result;
}

/* ---------- the card's side: what a send left, put in place */

static int delta_exists(char const *path)
{
	FILE *file = fopen(path, "rb");

	if (file)
		fclose(file);
	return file != NULL;
}

int made_delta_settle(char const *folder, char *why, unsigned long why_size)
{
	struct made_delta_index now, next, settled;
	char path[600], other[600], what[MADE_DELTA_WHY];
	long f, done = 0, failed = 0, in_place_count = 0;
	int ok = 1;

	why[0] = 0;
	snprintf(path, sizeof(path), "%s%s", folder, MADE_DELTA_NEXT_NAME);
	if (!delta_exists(path))
		return 1;
	if (!made_delta_index_read(path, &next))
	{
		snprintf(why, why_size, "a send's index (%s) is not whole: nothing of it put in place", MADE_DELTA_NEXT_NAME);
		remove(path);
		return 0;
	}
	snprintf(path, sizeof(path), "%s%s", folder, MADE_DELTA_INDEX_NAME);
	if (!made_delta_index_read(path, &now))
		memset(&now, 0, sizeof(now));
	memset(&settled, 0, sizeof(settled));
	settled.files = calloc((size_t)next.file_count + 1, sizeof(*settled.files));
	for (f = 0; settled.files && f < next.file_count; f++)
	{
		struct made_delta_file const *target = &next.files[f], *had = made_delta_index_find(&now, target->name);
		struct made_delta_file *keep = &settled.files[settled.file_count];
		char file[600], patch[600], made[600];
		int put = 0, placed = 0, stuck = 0;

		what[0] = 0;
		snprintf(file, sizeof(file), "%s%s", folder, target->name);
		snprintf(patch, sizeof(patch), "%s%s%s", folder, target->name, MADE_DELTA_PATCH_SUFFIX);
		snprintf(made, sizeof(made), "%s%s%s", folder, target->name, MADE_DELTA_NEW_SUFFIX);
		/* (a run cut off while a patch was put in place: the file put back first, the patch put in again) */
		{
			char undo[600];

			snprintf(undo, sizeof(undo), "%s%s", file, DELTA_UNDO_SUFFIX);
			if (!delta_undo(file, undo))
			{
				snprintf(what, sizeof(what), "a patch cut off mid-way could not be taken back (its journal kept)");
				stuck = 1;
			}
		}
		if (stuck)
			;
		else if (delta_exists(patch))
		{
			int in_place = delta_apply_in_place(file, patch, had, target, what, sizeof(what));

			if (in_place > 0)
				placed = 1;
			else if (in_place < 0 && made_delta_apply(file, patch, made, target, what, sizeof(what)))
				put = 1;
			remove(patch);
		}
		else if (delta_exists(made))
		{
			struct made_delta_file got;

			if (made_delta_file_chunks(made, target->name, &got) && delta_same_chunks(&got, target))
				put = 1;
			else
			{
				snprintf(what, sizeof(what), "the new file sent is not the target (not whole, or another)");
				remove(made);
			}
			made_delta_file_free(&got);
		}
		if (put)
		{
			remove(file);
			if (rename(made, file))
			{
				snprintf(what, sizeof(what), "the new file could not be put in the old one's place (it is left as %s%s)",
					target->name, MADE_DELTA_NEW_SUFFIX);
				put = 0;
				had = NULL;
			}
		}
		if (put || placed || (!what[0] && had && had->size == target->size && had->hash == target->hash))
		{
			/* (put in place, or already the target) */
			*keep = *target;
			keep->chunks = malloc((size_t)target->chunk_count * sizeof(*keep->chunks) + 1);
			if (keep->chunks)
				memcpy(keep->chunks, target->chunks, (size_t)target->chunk_count * sizeof(*keep->chunks));
			else
				keep->chunk_count = 0;
			settled.file_count++;
			done += put || placed;
			in_place_count += placed;
		}
		else
		{
			/* (left as it was: the settled index's entry for it, if it had one) */
			if (!what[0])
				snprintf(what, sizeof(what), "neither a patch nor a new file was sent, and the card's copy is not the target");
			if (had)
			{
				*keep = *had;
				keep->chunks = malloc((size_t)had->chunk_count * sizeof(*keep->chunks) + 1);
				if (keep->chunks)
					memcpy(keep->chunks, had->chunks, (size_t)had->chunk_count * sizeof(*keep->chunks));
				else
					keep->chunk_count = 0;
				settled.file_count++;
			}
			if (ok)
				snprintf(why, why_size, "%s: %s", target->name, what);
			ok = 0;
			failed++;
		}
	}
	snprintf(other, sizeof(other), "%s%s", folder, MADE_DELTA_NEXT_NAME);
	if (settled.files && made_delta_index_write(path, &settled))
		remove(other);
	else if (ok)
		ok = 0, snprintf(why, why_size, "the folder's index could not be written");
	platform_log("made delta: %s: %ld of %ld files put in place from a send (%ld of them patched where they lie), %ld not%s%s", folder,
		done, next.file_count, in_place_count, failed, ok ? "" : ": ", ok ? "" : why);
	made_delta_index_free(&settled);
	made_delta_index_free(&now);
	made_delta_index_free(&next);
	return ok;
}

int made_delta_index_folder(char const *folder, char const *const *names, struct made_delta_index *index)
{
	char path[600];
	long n, count = 0;

	memset(index, 0, sizeof(*index));
	while (names[count])
		count++;
	if (!(index->files = calloc((size_t)count + 1, sizeof(*index->files))))
		return 0;
	for (n = 0; n < count; n++)
	{
		snprintf(path, sizeof(path), "%s%s", folder, names[n]);
		if (made_delta_file_chunks(path, names[n], &index->files[index->file_count]))
			index->file_count++;
	}
	snprintf(path, sizeof(path), "%s%s", folder, MADE_DELTA_INDEX_NAME);
	return made_delta_index_write(path, index);
}
