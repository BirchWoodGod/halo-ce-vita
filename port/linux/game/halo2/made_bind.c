/*
MADE_BIND.C - a made level's tables, kept as data and put back (made_bind.h says what and why)

A record: its name's length (2 bytes) and name, its layout's signature (4), its count (4), its data's size (4), the
data (each field by its kind, pack_record.h's writers). A heap record of a pointer that is not set has count 0 and no
data. The records follow one another in the order the units bind them; a reader takes them in the same order.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "made_bind.h"
#include "pack_record.h"

void platform_log(const char *format, ...);

enum { MADE_BIND_NAME_MOST = 96 };

struct made_bind_copy
{
	void *table, *copy;
	unsigned long size, count;
	struct made_bind_layout const *skipping;    /* (a layout with skipped fields: those not put back) */
};

struct made_bind_block
{
	void *memory;
	void (*release)(void *memory);
};

struct made_bind
{
	int writing, failed, committed;
	char why[200];
	/* (writing) the records; (reading) the data and where the next record begins */
	unsigned char *data;
	unsigned char const *in;
	unsigned long size, capacity, at;
	/* (reading) each table's copy, each heap block */
	struct made_bind_copy *copies;
	unsigned long copy_count, copy_room;
	struct made_bind_block *blocks;
	unsigned long block_count, block_room;
	unsigned long tables, heap_blocks, bytes;
};

/* ---------- layouts */

static unsigned long kind_element(int kind, struct made_bind_layout const *nest)
{
	switch (kind)
	{
	case MADE_BIND_LONG: return (unsigned long)sizeof(long);
	case MADE_BIND_ULONG: return (unsigned long)sizeof(unsigned long);
	case MADE_BIND_WCHAR: return (unsigned long)sizeof(wchar_t);
	case MADE_BIND_POINTER: return (unsigned long)sizeof(void *);
	case MADE_BIND_NEST: return nest ? nest->size : 1;
	default: return 1;
	}
}

/* the bytes a structure of layout is kept in */
static unsigned long layout_kept(struct made_bind_layout const *layout)
{
	unsigned long k, n = 0;

	for (k = 0; k < layout->field_count; k++)
	{
		struct made_bind_field const *f = &layout->fields[k];
		unsigned long count = f->size / kind_element(f->kind, f->nest);

		switch (f->kind)
		{
		case MADE_BIND_BYTES: n += f->size; break;
		case MADE_BIND_LONG: case MADE_BIND_ULONG: case MADE_BIND_WCHAR: n += 4 * count; break;
		case MADE_BIND_POINTER: n += count; break;
		case MADE_BIND_NEST: n += count * layout_kept(f->nest); break;
		default: break;
		}
	}
	return n;
}

static unsigned long fnv(unsigned long sum, void const *bytes, unsigned long size)
{
	unsigned char const *p = bytes;
	unsigned long k;

	for (k = 0; k < size; k++)
		sum = ((sum ^ p[k]) * 16777619UL) & 0xFFFFFFFFUL;
	return sum;
}

unsigned long made_bind_layout_signature(struct made_bind_layout const *layout)
{
	unsigned long k, sum = 2166136261UL;

	for (k = 0; k < layout->field_count; k++)
	{
		struct made_bind_field const *f = &layout->fields[k];
		unsigned char word[8];
		unsigned char *p = word;
		unsigned long count = f->size / kind_element(f->kind, f->nest);

		sum = fnv(sum, f->name, (unsigned long)strlen(f->name));
		pack_put(&p, (unsigned long long)f->kind, 4);
		/* (a skipped field's size not in it: it may differ between builds - as many as the build has players) */
		pack_put(&p, f->kind == MADE_BIND_BYTES ? f->size : f->kind == MADE_BIND_SKIP ? 0 : count, 4);
		sum = fnv(sum, word, sizeof(word));
		if (f->kind == MADE_BIND_NEST && f->nest)
		{
			p = word;
			pack_put(&p, made_bind_layout_signature(f->nest), 4);
			sum = fnv(sum, word, 4);
		}
	}
	return sum;
}

int made_bind_layout_check(struct made_bind_layout const *layout)
{
	unsigned long k, end = 0;

	for (k = 0; k < layout->field_count; k++)
	{
		struct made_bind_field const *f = &layout->fields[k];
		unsigned long align = f->align ? f->align : 1, padding = (align - end % align) % align;
		unsigned long element = kind_element(f->kind, f->nest);

		if (f->at != end + padding || (element && f->size % element) || (f->kind == MADE_BIND_NEST && (!f->nest ||
			!made_bind_layout_check(f->nest))))
		{
			platform_log("made bind: layout %s: its field %s (at %lu, %lu bytes) is not right after the one before (which ended at %lu)",
				layout->name, f->name, f->at, f->size, end);
			return 0;
		}
		end = f->at + f->size;
	}
	if (end > layout->size || (layout->size - end) >= (layout->align ? layout->align : 1))
	{
		platform_log("made bind: layout %s: its fields end at %lu, the structure at %lu", layout->name, end, layout->size);
		return 0;
	}
	return 1;
}

/* ---------- the data */

static unsigned char *room(struct made_bind *b, unsigned long n)
{
	if (b->failed)
		return NULL;
	if (b->size + n > b->capacity)
	{
		unsigned long capacity = b->capacity ? b->capacity : 65536;
		unsigned char *grown;

		while (capacity < b->size + n)
			capacity *= 2;
		grown = realloc(b->data, capacity);
		if (!grown)
		{
			made_bind_fail(b, "out of memory");
			return NULL;
		}
		b->data = grown;
		b->capacity = capacity;
	}
	b->size += n;
	return b->data + b->size - n;
}

static int put_fields(struct made_bind *b, unsigned char **p, unsigned char const *s, struct made_bind_layout const *layout)
{
	unsigned long k, n;

	for (k = 0; k < layout->field_count; k++)
	{
		struct made_bind_field const *f = &layout->fields[k];
		unsigned char const *at = s + f->at;
		unsigned long count = f->size / kind_element(f->kind, f->nest);

		switch (f->kind)
		{
		case MADE_BIND_BYTES:
			pack_put_bytes(p, at, f->size);
			break;
		case MADE_BIND_LONG:
			for (n = 0; n < count; n++)
			{
				long v;

				memcpy(&v, at + n * sizeof(long), sizeof(long));
				if (v < -2147483647L - 1 || v > 2147483647L)
				{
					char why[200];

					snprintf(why, sizeof(why), "%s's %s holds %ld, past 32 bits", layout->name, f->name, v);
					made_bind_fail(b, why);
					return 0;
				}
				pack_put(p, (unsigned long long)(unsigned int)(int)v, 4);
			}
			break;
		case MADE_BIND_ULONG:
			for (n = 0; n < count; n++)
			{
				unsigned long v;

				memcpy(&v, at + n * sizeof(unsigned long), sizeof(unsigned long));
				if (v > 0xFFFFFFFFUL)
				{
					char why[200];

					snprintf(why, sizeof(why), "%s's %s holds %lu, past 32 bits", layout->name, f->name, v);
					made_bind_fail(b, why);
					return 0;
				}
				pack_put(p, v, 4);
			}
			break;
		case MADE_BIND_WCHAR:
			for (n = 0; n < count; n++)
			{
				wchar_t v;

				memcpy(&v, at + n * sizeof(wchar_t), sizeof(wchar_t));
				pack_put(p, (unsigned long long)(unsigned int)v, 4);
			}
			break;
		case MADE_BIND_POINTER:
			for (n = 0; n < count; n++)
			{
				void *v;

				memcpy(&v, at + n * sizeof(void *), sizeof(void *));
				pack_put(p, v != NULL, 1);
			}
			break;
		case MADE_BIND_NEST:
			for (n = 0; n < count; n++)
				if (!put_fields(b, p, at + n * f->nest->size, f->nest))
					return 0;
			break;
		default:
			break;
		}
	}
	return 1;
}

static void get_fields(unsigned char const **p, unsigned char *s, struct made_bind_layout const *layout)
{
	unsigned long k, n;

	for (k = 0; k < layout->field_count; k++)
	{
		struct made_bind_field const *f = &layout->fields[k];
		unsigned char *at = s + f->at;
		unsigned long count = f->size / kind_element(f->kind, f->nest);

		switch (f->kind)
		{
		case MADE_BIND_BYTES:
			pack_get_bytes(p, at, f->size);
			break;
		case MADE_BIND_LONG:
			for (n = 0; n < count; n++)
			{
				long v = (long)(int)(unsigned int)pack_get(p, 4);

				memcpy(at + n * sizeof(long), &v, sizeof(long));
			}
			break;
		case MADE_BIND_ULONG:
			for (n = 0; n < count; n++)
			{
				unsigned long v = (unsigned long)pack_get(p, 4);

				memcpy(at + n * sizeof(unsigned long), &v, sizeof(unsigned long));
			}
			break;
		case MADE_BIND_WCHAR:
			for (n = 0; n < count; n++)
			{
				wchar_t v = (wchar_t)pack_get(p, 4);

				memcpy(at + n * sizeof(wchar_t), &v, sizeof(wchar_t));
			}
			break;
		case MADE_BIND_POINTER:
			for (n = 0; n < count; n++)
			{
				void *v = NULL;

				(void)pack_get(p, 1);
				memcpy(at + n * sizeof(void *), &v, sizeof(void *));
			}
			break;
		case MADE_BIND_NEST:
			for (n = 0; n < count; n++)
				get_fields(p, at + n * f->nest->size, f->nest);
			break;
		default:
			break;
		}
	}
}

/* (writing) a record's head; its data's place (size bytes) */
static unsigned char *record_put(struct made_bind *b, char const *name, unsigned long signature, unsigned long count,
	unsigned long size)
{
	unsigned long length = (unsigned long)strlen(name);
	unsigned char *p;

	if (length > MADE_BIND_NAME_MOST)
		length = MADE_BIND_NAME_MOST;
	p = room(b, 2 + length + 12 + size);
	if (!p)
		return NULL;
	pack_put(&p, length, 2);
	pack_put_bytes(&p, name, length);
	pack_put(&p, signature, 4);
	pack_put(&p, count, 4);
	pack_put(&p, size, 4);
	b->bytes += size;
	return p;
}

/* (reading) the next record, which must be name's with this signature; its count and data (size bytes) */
static unsigned char const *record_get(struct made_bind *b, char const *name, unsigned long signature, unsigned long *count,
	unsigned long *size)
{
	unsigned long length = (unsigned long)strlen(name), n;
	unsigned char const *p = b->in + b->at;
	char why[300];

	if (b->failed)
		return NULL;
	if (length > MADE_BIND_NAME_MOST)
		length = MADE_BIND_NAME_MOST;
	if (b->at + 2 > b->size || (n = (unsigned long)pack_get(&p, 2)) > MADE_BIND_NAME_MOST || b->at + 2 + n + 12 > b->size)
	{
		snprintf(why, sizeof(why), "it ends before %s", name);
		made_bind_fail(b, why);
		return NULL;
	}
	if (n != length || memcmp(p, name, length))
	{
		snprintf(why, sizeof(why), "its next table is %.*s, not %s", (int)n, (char const *)p, name);
		made_bind_fail(b, why);
		return NULL;
	}
	p += n;
	if ((unsigned long)pack_get(&p, 4) != signature)
	{
		snprintf(why, sizeof(why), "%s was kept in another layout (another version of its structure)", name);
		made_bind_fail(b, why);
		return NULL;
	}
	*count = (unsigned long)pack_get(&p, 4);
	*size = (unsigned long)pack_get(&p, 4);
	if (b->at + 2 + n + 12 + *size > b->size)
	{
		snprintf(why, sizeof(why), "it ends within %s", name);
		made_bind_fail(b, why);
		return NULL;
	}
	b->at += 2 + n + 12 + *size;
	b->bytes += *size;
	return p;
}

/* ---------- the units' calls */

int made_bind_writing(struct made_bind const *bind)
{
	return bind->writing;
}

int made_bind_failed(struct made_bind const *bind)
{
	return bind->failed;
}

void made_bind_fail(struct made_bind *bind, char const *why)
{
	if (bind->failed)
		return;
	bind->failed = 1;
	snprintf(bind->why, sizeof(bind->why), "%s", why);
}

void *made_bind_table(struct made_bind *bind, char const *name, void *table, struct made_bind_layout const *layout,
	unsigned long count)
{
	unsigned long kept = layout_kept(layout), signature = made_bind_layout_signature(layout), n;

	if (bind->failed)
		return NULL;
	if (!made_bind_layout_check(layout))
	{
		made_bind_fail(bind, "a table's layout is not its structure's (the log says which)");
		return NULL;
	}
	if (bind->writing)
	{
		unsigned char *p = record_put(bind, name, signature, count, kept * count);

		for (n = 0; p && n < count; n++)
			if (!put_fields(bind, &p, (unsigned char const *)table + n * layout->size, layout))
				return NULL;
		if (!p)
			return NULL;
		bind->tables++;
		return table;
	}
	{
		unsigned long got_count, size;
		unsigned char const *p = record_get(bind, name, signature, &got_count, &size);
		unsigned char *copy;

		if (!p)
			return NULL;
		if (got_count != count || size != kept * count)
		{
			char why[200];

			snprintf(why, sizeof(why), "%s holds %lu of %lu bytes, this build's %lu of %lu", name, got_count, size, count, kept * count);
			made_bind_fail(bind, why);
			return NULL;
		}
		if (bind->copy_count == bind->copy_room)
		{
			unsigned long r = bind->copy_room ? bind->copy_room * 2 : 64;
			struct made_bind_copy *grown = realloc(bind->copies, r * sizeof(*grown));

			if (!grown)
			{
				made_bind_fail(bind, "out of memory");
				return NULL;
			}
			bind->copies = grown;
			bind->copy_room = r;
		}
		copy = malloc((size_t)(layout->size * count) + 1);
		if (!copy)
		{
			made_bind_fail(bind, "out of memory");
			return NULL;
		}
		/* (its skipped fields the load's own) */
		memcpy(copy, table, (size_t)(layout->size * count));
		for (n = 0; n < count; n++)
			get_fields(&p, copy + n * layout->size, layout);
		bind->copies[bind->copy_count].table = table;
		bind->copies[bind->copy_count].copy = copy;
		bind->copies[bind->copy_count].size = layout->size * count;
		bind->copies[bind->copy_count].count = count;
		bind->copies[bind->copy_count].skipping = NULL;
		for (n = 0; n < layout->field_count; n++)
			if (layout->fields[n].kind == MADE_BIND_SKIP)
				bind->copies[bind->copy_count].skipping = layout;
		bind->copy_count++;
		bind->tables++;
		return copy;
	}
}

void *made_bind_plain(struct made_bind *bind, char const *name, void *table, unsigned long size)
{
	struct made_bind_field field;
	struct made_bind_layout layout;

	field.name = "plain";
	field.at = 0;
	field.size = size;
	field.align = 1;
	field.kind = MADE_BIND_BYTES;
	field.nest = NULL;
	layout.name = name;
	layout.size = size;
	layout.align = 1;
	layout.field_count = 1;
	layout.fields = &field;
	return made_bind_table(bind, name, table, &layout, 1);
}

static int block_note(struct made_bind *b, void *memory, void (*release)(void *memory))
{
	if (b->block_count == b->block_room)
	{
		unsigned long r = b->block_room ? b->block_room * 2 : 64;
		struct made_bind_block *grown = realloc(b->blocks, r * sizeof(*grown));

		if (!grown)
			return 0;
		b->blocks = grown;
		b->block_room = r;
	}
	b->blocks[b->block_count].memory = memory;
	b->blocks[b->block_count].release = release;
	b->block_count++;
	return 1;
}

static void *heap_bind(struct made_bind *bind, char const *name, void **pointer, struct made_bind_layout const *layout,
	unsigned long size, unsigned long room, unsigned long count, void *(*alloc)(size_t size), void (*release)(void *memory))
{
	unsigned long kept = layout ? layout_kept(layout) : size, signature = layout ? made_bind_layout_signature(layout) : 0, n;
	unsigned long each = layout ? layout->size : size;

	if (bind->failed)
		return NULL;
	if (layout && !made_bind_layout_check(layout))
	{
		made_bind_fail(bind, "a heap block's layout is not its structure's (the log says which)");
		return NULL;
	}
	if (bind->writing)
	{
		unsigned long c = *pointer ? count : 0;
		unsigned char *p = record_put(bind, name, signature, c, kept * c);

		if (!p)
			return NULL;
		for (n = 0; n < c; n++)
		{
			if (layout && !put_fields(bind, &p, (unsigned char const *)*pointer + n * each, layout))
				return NULL;
			if (!layout)
				pack_put_bytes(&p, (unsigned char const *)*pointer + n * each, each);
		}
		if (c)
			bind->heap_blocks++;
		return *pointer;
	}
	{
		unsigned long got_count, got_size;
		unsigned char const *p = record_get(bind, name, signature, &got_count, &got_size);
		unsigned char *memory;

		if (!p)
			return NULL;
		if (!got_count)
		{
			*pointer = NULL;
			return NULL;
		}
		if (got_size != kept * got_count || (count && got_count != count))
		{
			char why[200];

			snprintf(why, sizeof(why), "%s holds %lu of %lu bytes, this build's %lu of %lu", name, got_count, got_size, count,
				kept * count);
			made_bind_fail(bind, why);
			return NULL;
		}
		if (room < each * got_count)
			room = each * got_count;
		memory = alloc((size_t)room);
		if (!memory || !block_note(bind, memory, release))
		{
			if (memory)
				release(memory);
			made_bind_fail(bind, "out of memory");
			return NULL;
		}
		memset(memory, 0, (size_t)room);
		for (n = 0; n < got_count; n++)
		{
			if (layout)
				get_fields(&p, memory + n * each, layout);
			else
				pack_get_bytes(&p, memory + n * each, each);
		}
		*pointer = memory;
		bind->heap_blocks++;
		return memory;
	}
}

void *made_bind_heap(struct made_bind *bind, char const *name, void **pointer, struct made_bind_layout const *layout,
	unsigned long count, void *(*alloc)(size_t size), void (*release)(void *memory))
{
	return heap_bind(bind, name, pointer, layout, 0, 0, count, alloc, release);
}

void *made_bind_heap_bytes(struct made_bind *bind, char const *name, void **pointer, unsigned long size,
	unsigned long room, void *(*alloc)(size_t size), void (*release)(void *memory))
{
	/* (no bytes: kept as a pointer not set) */
	if (bind->writing && !size)
	{
		void *none = NULL;

		return heap_bind(bind, name, &none, NULL, 1, 0, 1, alloc, release), *pointer;
	}
	return heap_bind(bind, name, pointer, NULL, size, room, 1, alloc, release);
}

/* ---------- the owner's calls */

struct made_bind *made_bind_begin_write(void)
{
	struct made_bind *b = calloc(1, sizeof(*b));

	if (b)
		b->writing = 1;
	return b;
}

struct made_bind *made_bind_begin_read(unsigned char const *data, unsigned long size)
{
	struct made_bind *b = calloc(1, sizeof(*b));

	if (b)
	{
		b->in = data;
		b->size = size;
	}
	return b;
}

unsigned char const *made_bind_data(struct made_bind const *bind, unsigned long *size)
{
	if (bind->failed || !bind->writing)
		return NULL;
	*size = bind->size;
	return bind->data;
}

int made_bind_commit(struct made_bind *bind)
{
	unsigned long k;

	if (bind->writing || bind->failed || bind->committed)
		return 0;
	if (bind->at != bind->size)
	{
		made_bind_fail(bind, "it holds tables this build does not bind");
		return 0;
	}
	for (k = 0; k < bind->copy_count; k++)
	{
		struct made_bind_copy const *c = &bind->copies[k];

		if (!c->skipping)
			memcpy(c->table, c->copy, (size_t)c->size);
		else
		{
			unsigned long n, f;

			/* (a skipped field - a lock another thread may hold - never written over) */
			for (n = 0; n < c->count; n++)
			{
				for (f = 0; f < c->skipping->field_count; f++)
				{
					struct made_bind_field const *field = &c->skipping->fields[f];
					unsigned long at = n * c->skipping->size + field->at;

					if (field->kind != MADE_BIND_SKIP)
						memcpy((unsigned char *)c->table + at, (unsigned char const *)c->copy + at, (size_t)field->size);
				}
			}
		}
		free(c->copy);
	}
	bind->copy_count = 0;
	bind->block_count = 0;
	bind->committed = 1;
	return 1;
}

void made_bind_end(struct made_bind *bind)
{
	unsigned long k;

	if (!bind)
		return;
	for (k = 0; k < bind->copy_count; k++)
		free(bind->copies[k].copy);
	for (k = 0; k < bind->block_count; k++)
		bind->blocks[k].release(bind->blocks[k].memory);
	free(bind->copies);
	free(bind->blocks);
	if (bind->writing)
		free(bind->data);
	free(bind);
}

char const *made_bind_why(struct made_bind const *bind)
{
	return bind->why;
}

void made_bind_figures(struct made_bind const *bind, unsigned long *tables, unsigned long *blocks, unsigned long *bytes)
{
	*tables = bind->tables;
	*blocks = bind->heap_blocks;
	*bytes = bind->bytes;
}
