/*
FORGE_NETWORK.INC

(Halo 3 mode) Forge with more than one machine (included by forge.c, for its
statics). The host's word is the layout: what each machine has placed, moved
and deleted is what the host has, sent reliably to every machine that has
joined (_distributed_message_h3_forge_edits, network_distributed.c).

- A game a machine hosts for others (a player hosting, or a dedicated
  server) is a Forge game of the map when game.forge_hosted is on and the
  map is a Halo 3 multiplayer map Forge has (forge_net_map_loaded). Off, as
  before: a network game is never Forge's.
- The host keeps what it has told (forge_net.sent): each tick it looks over
  its layout and tells what changed - an object placed (once it is let go),
  one moved (where it was let go, once it has come to rest), its properties,
  one deleted, one of the map's own objects deleted, a palette kind's run-time
  minimum and maximum. An object still held by the host's editor is not told
  until it is let go.
- A machine that has loaded is told the Forge game itself, then the whole
  layout as told so far, then an end (forge_network_send_all): a client that
  joins in the middle has the layout as it stands. Hearing the Forge game,
  a client's own Forge game starts (forge_net_client_start): its monitor,
  its palette, its budget - all of it the host's layout's.
- A client decides none of the layout. Its monitor's placing, letting go and
  deleting are asked of the host (forge_net_client_ask_*), which does them
  as its own editor's are done (within its budget) and tells everyone; the
  machine that asked for a placing is handed the object to hold once it is
  there. A refusal is said on that machine's screen. Undo, saving, new rounds,
  properties and markers stay the host's (forge_net_host_only).
- How a client finds an object: one of a kind every machine has at the same
  index (bipeds, vehicles, weapons, equipment: network_objects.c) by the
  host's index, waited for until it is there; one of the map's own by the
  host's index too, every machine having made the map's objects at the same
  indices as the map loaded (its kind checked); one the layout placed that is
  of no such kind (scenery, machines, controls), made by the client itself
  where the host has it, known by the layout's id.

The entries, 64 bytes each, little endian (a message is any number of them;
one of an operation not known is passed over):
	0	operation (below)
	1	flags: bit 0 an object of a kind every machine has at the same index;
		bit 1 one of the map's own (its placement at 2 and 56); bit 2 the
		object's index at 16 is the host's object
	2	the map's placement's category (forge_map_objects.inc)
	3	team (signed; -1 none)
	4	the tag: its path's and group's hash (FNV-1a, 32 bits)
	8	the tag's index on the sender
	12	the layout's id of the object (the host's)
	16	the object's index on the host (-1 none)
	20	position (3 floats), 32 forward (3 floats), 44 up (3 floats)
	56	the map's placement's index (16 bits)
	58	the layout's record flags (FORGE_RECORD_*)
	59	(a palette kind) its run-time minimum; (a refusal) why
	60	respawn seconds (16 bits)
	62	(a palette kind) its run-time maximum reserved (16 bits)
The Forge game's entry (FORGE_NET_GAME) holds at 4 the map's short name's
hash, at 20 the Halo 3 budget and at 12 the host's layout count.
*/

#ifdef HALO_HALO2

#include "../../../../linux/game/network_distributed.h"

/* ---------- constants */

enum
{
	FORGE_NET_ENTRY_SIZE = 64,
	/* (a message's most: a datagram's worth) */
	FORGE_NET_ENTRIES = 16,
	/* (how often the host looks over its layout) */
	FORGE_NET_LOOK_TICKS = 3,
	FORGE_NET_GONE_MOST = FORGE_FILE_MAXIMUM_CANVAS_ENTRIES,

	/* the host's word */
	FORGE_NET_GAME = 1,
	FORGE_NET_PLACE = 2,
	FORGE_NET_MOVE = 3,
	FORGE_NET_DELETE = 4,
	FORGE_NET_MAP_GONE = 5,
	FORGE_NET_KIND = 6,
	FORGE_NET_END = 7,
	/* (to the machine that asked) */
	FORGE_NET_HOLD = 8,
	FORGE_NET_REFUSED = 9,
	/* a client's asking */
	FORGE_NET_ASK_PLACE = 0x21,
	FORGE_NET_ASK_MOVE = 0x22,
	FORGE_NET_ASK_DELETE = 0x23,

	FORGE_NET_SHARED_INDEX = 1 << 0,
	FORGE_NET_MAP_OBJECT = 1 << 1,
	FORGE_NET_HOST_OBJECT = 1 << 2,

	/* why a client's asking was refused */
	FORGE_NET_WHY_BUDGET = 1,
	FORGE_NET_WHY_NOT_PLACED = 2,
	FORGE_NET_WHY_UNKNOWN = 3,
	FORGE_NET_WHY_HELD = 4,
};

/* ---------- structures */

/* what the host has told of one of the layout's objects */
struct forge_net_sent
{
	long id;
	long object_index;
	long tag_index;
	struct forge_transform home;
	signed char team;
	unsigned char flags;
	unsigned short respawn_seconds;
	boolean seen;
};

/* one of the map's own objects deleted (the host's) */
struct forge_net_gone
{
	short category;
	long index;
	long object_index;
	long tag_index;
	boolean told;
};

struct forge_net_message
{
	struct distributed_message_header header;
	unsigned char entries[FORGE_NET_ENTRIES][FORGE_NET_ENTRY_SIZE];
};

/* a message being filled: to every client (machine NONE, to_host FALSE), to one machine, or to the host */
struct forge_net_out
{
	struct forge_net_message message;
	short count;
	long machine_index;
	boolean to_host;
	long entries_sent;
};

/* ---------- prototypes */

boolean halo3_mode_active(void);
boolean network_game_is_splitscreen_local(void);
int config_set(const char *name, const char *value);

/* ---------- globals */

static struct
{
	/* (forge_net_map_loaded) game.forge_hosted, read as the map loads; the map's name */
	boolean hosted_setting;
	char scenario[256];
	/* (the host) */
	struct forge_net_sent sent[FORGE_MAXIMUM_OBJECTS];
	short sent_count;
	struct forge_net_gone gone[FORGE_NET_GONE_MOST];
	short gone_count;
	boolean kinds_known;
	unsigned char kind_minimum[MAXIMUM_FORGE_PALETTE_TAGS];
	unsigned char kind_reserved[MAXIMUM_FORGE_PALETTE_TAGS];
	long looked_at;
	long told_entries, asked_entries;
	/* (a client) its host's Forge game heard, and its whole layout; the layout's id the host handed this machine
	to hold; what it has heard and asked */
	boolean client_active;
	boolean client_whole;
	long hold_id;
	unsigned long hold_since;
	long heard_entries, asks;
} forge_net;

/* ---------- private code */

static boolean forge_net_host_allowed(
	void)
{
	return forge_net.hosted_setting && halo3_mode_active() && game_connection() == _game_connection_network_server &&
		!network_game_is_splitscreen_local();
}

static boolean forge_net_host(
	void)
{
	return forge_net_host_allowed() && forge_globals.game_active && !forge_globals.playing;
}

static boolean forge_net_client(
	void)
{
	return forge_net.client_active && game_connection() == _game_connection_network_client;
}

/* (a network client) TRUE, said on the screen, when what was asked for is the host's alone */
static boolean forge_net_host_only(
	char const *what)
{
	if (!forge_net_client())
		return FALSE;
	forge_notice("%s: the host's in a network Forge game", what);
	return TRUE;
}

static void forge_net_put16(unsigned char *bytes, unsigned short value)
{
	bytes[0] = (unsigned char)value;
	bytes[1] = (unsigned char)(value >> 8);
}

static void forge_net_put32(unsigned char *bytes, unsigned long value)
{
	bytes[0] = (unsigned char)value;
	bytes[1] = (unsigned char)(value >> 8);
	bytes[2] = (unsigned char)(value >> 16);
	bytes[3] = (unsigned char)(value >> 24);
}

static unsigned short forge_net_get16(unsigned char const *bytes)
{
	return (unsigned short)(bytes[0] | (bytes[1] << 8));
}

static unsigned long forge_net_get32(unsigned char const *bytes)
{
	return (unsigned long)bytes[0] | ((unsigned long)bytes[1] << 8) | ((unsigned long)bytes[2] << 16) |
		((unsigned long)bytes[3] << 24);
}

static void forge_net_put_real(unsigned char *bytes, real value)
{
	unsigned long word;
	float single = (float)value;

	csmemcpy(&word, &single, sizeof(single));
	forge_net_put32(bytes, word);
}

static real forge_net_get_real(unsigned char const *bytes)
{
	unsigned long word = forge_net_get32(bytes);
	float single;
	unsigned int bits = (unsigned int)word;

	csmemcpy(&single, &bits, sizeof(single));
	return (real)single;
}

static unsigned long forge_net_hash_text(unsigned long hash, char const *text)
{
	for (; text && *text; text++)
	{
		hash ^= (unsigned char)*text;
		hash *= 16777619UL;
		hash &= 0xFFFFFFFFUL;
	}
	return hash;
}

/* a tag's hash: its path and its group */
static unsigned long forge_net_tag_hash(
	long tag_index)
{
	unsigned long hash = 2166136261UL;
	unsigned long group;
	int shift;

	if (tag_index == NONE)
		return 0;
	hash = forge_net_hash_text(hash, tag_get_name(tag_index));
	group = (unsigned long)tag_get_group_tag(tag_index);
	for (shift = 0; shift < 32; shift += 8)
	{
		hash ^= (group >> shift) & 0xFF;
		hash *= 16777619UL;
		hash &= 0xFFFFFFFFUL;
	}
	return hash;
}

/* the sender's tag here: the palette's of that index and hash, else of that hash; NONE */
static long forge_net_tag(
	long tag_index,
	unsigned long hash)
{
	short index;

	forge_palette_ready();
	for (index = 0; index < forge_globals.palette_count; index++)
	{
		if (forge_globals.palette[index].tag_index == tag_index && forge_net_tag_hash(tag_index) == hash)
			return tag_index;
	}
	for (index = 0; index < forge_globals.palette_count; index++)
	{
		if (forge_net_tag_hash(forge_globals.palette[index].tag_index) == hash)
			return forge_globals.palette[index].tag_index;
	}
	return NONE;
}

/* whether a tag's objects are of a kind every machine has at the same index (network_objects.c) */
static boolean forge_net_shared_kind(
	long tag_index)
{
	long group;

	if (tag_index == NONE)
		return FALSE;
	group = tag_get_group_tag(tag_index);
	return group == VEHICLE_DEFINITION_TAG || group == WEAPON_DEFINITION_TAG || group == EQUIPMENT_DEFINITION_TAG ||
		group == BIPED_DEFINITION_TAG;
}

static void forge_net_put_transform(unsigned char *entry, struct forge_transform const *transform)
{
	forge_net_put_real(entry + 20, transform->position.x);
	forge_net_put_real(entry + 24, transform->position.y);
	forge_net_put_real(entry + 28, transform->position.z);
	forge_net_put_real(entry + 32, transform->forward.i);
	forge_net_put_real(entry + 36, transform->forward.j);
	forge_net_put_real(entry + 40, transform->forward.k);
	forge_net_put_real(entry + 44, transform->up.i);
	forge_net_put_real(entry + 48, transform->up.j);
	forge_net_put_real(entry + 52, transform->up.k);
}

/* an entry's place and facing; FALSE when it is no place (not a number, out of the world, no facing) */
static boolean forge_net_get_transform(unsigned char const *entry, struct forge_transform *transform)
{
	transform->position.x = forge_net_get_real(entry + 20);
	transform->position.y = forge_net_get_real(entry + 24);
	transform->position.z = forge_net_get_real(entry + 28);
	transform->forward.i = forge_net_get_real(entry + 32);
	transform->forward.j = forge_net_get_real(entry + 36);
	transform->forward.k = forge_net_get_real(entry + 40);
	transform->up.i = forge_net_get_real(entry + 44);
	transform->up.j = forge_net_get_real(entry + 48);
	transform->up.k = forge_net_get_real(entry + 52);
	if (!(transform->position.x > -5000.f && transform->position.x < 5000.f) ||
		!(transform->position.y > -5000.f && transform->position.y < 5000.f) ||
		!(transform->position.z > -5000.f && transform->position.z < 5000.f))
	{
		return FALSE;
	}
	if (!(normalize3d(&transform->forward) > 0.0001f) || !(normalize3d(&transform->up) > 0.0001f))
		return FALSE;
	return TRUE;
}

static void forge_net_out_begin(struct forge_net_out *out, long machine_index, boolean to_host)
{
	out->count = 0;
	out->machine_index = machine_index;
	out->to_host = to_host;
	out->entries_sent = 0;
}

static void forge_net_out_flush(struct forge_net_out *out)
{
	word size;

	if (out->count <= 0)
		return;
	size = (word)(sizeof(out->message.header) + (size_t)out->count * FORGE_NET_ENTRY_SIZE);
	if (out->to_host)
		distributed_send(&out->message, _distributed_message_h3_forge_edits, out->count, size, _distributed_to_host_reliably);
	else if (out->machine_index != NONE)
		distributed_send_to_machine_reliably(out->machine_index, &out->message, _distributed_message_h3_forge_edits,
			out->count, size);
	else
		distributed_send(&out->message, _distributed_message_h3_forge_edits, out->count, size,
			_distributed_to_clients_reliably);
	out->entries_sent += out->count;
	out->count = 0;
}

/* the next entry of the message, emptied (the message sent when full) */
static unsigned char *forge_net_out_entry(struct forge_net_out *out, unsigned char operation)
{
	unsigned char *entry;

	if (out->count >= FORGE_NET_ENTRIES)
		forge_net_out_flush(out);
	entry = out->message.entries[out->count++];
	csmemset(entry, 0, FORGE_NET_ENTRY_SIZE);
	entry[0] = operation;
	entry[3] = (unsigned char)(signed char)NONE;
	forge_net_put32(entry + 8, (unsigned long)NONE);
	forge_net_put32(entry + 12, (unsigned long)NONE);
	forge_net_put32(entry + 16, (unsigned long)NONE);
	return entry;
}

static void forge_net_put_tag(unsigned char *entry, long tag_index)
{
	forge_net_put32(entry + 4, forge_net_tag_hash(tag_index));
	forge_net_put32(entry + 8, (unsigned long)tag_index);
}

/* the budget as the HUD says it (Halo 3's money, else the objects) */
static char const *forge_net_budget(
	void)
{
	static char words[FORGE_LINE_SIZE];

	forge_placed_update();
	if (!forge_halo3_budget_words(words, (int)sizeof(words)))
		snprintf(words, sizeof(words), "%d/%d objects", forge_objects_counted(), forge_objects_budget());
	return words;
}

/* ---- the host */

static struct forge_net_sent *forge_net_sent_of_id(long id)
{
	short index;

	for (index = 0; index < forge_net.sent_count; index++)
	{
		if (forge_net.sent[index].id == id)
			return &forge_net.sent[index];
	}
	return NULL;
}

static struct forge_placed *forge_net_placed_of_id(long id)
{
	short index;

	for (index = 0; id != NONE && index < forge_globals.placed_count && index < FORGE_MAXIMUM_OBJECTS; index++)
	{
		if (forge_globals.placed[index].id == id)
			return &forge_globals.placed[index];
	}
	return NULL;
}

/* (the host) an entry of one of the layout's objects as told */
static void forge_net_put_sent(struct forge_net_out *out, unsigned char operation, struct forge_net_sent const *sent,
	struct forge_placed const *placed)
{
	unsigned char *entry = forge_net_out_entry(out, operation);

	entry[1] = (unsigned char)((forge_net_shared_kind(sent->tag_index) ? FORGE_NET_SHARED_INDEX : 0) |
		(sent->object_index != NONE ? FORGE_NET_HOST_OBJECT : 0));
	if (placed && placed->map_category != NONE)
	{
		entry[1] |= FORGE_NET_MAP_OBJECT;
		entry[2] = (unsigned char)placed->map_category;
		forge_net_put16(entry + 56, (unsigned short)placed->map_index);
	}
	entry[3] = (unsigned char)sent->team;
	forge_net_put_tag(entry, sent->tag_index);
	forge_net_put32(entry + 12, (unsigned long)sent->id);
	forge_net_put32(entry + 16, (unsigned long)sent->object_index);
	forge_net_put_transform(entry, &sent->home);
	entry[58] = sent->flags;
	forge_net_put16(entry + 60, sent->respawn_seconds);
}

static void forge_net_put_gone(struct forge_net_out *out, struct forge_net_gone const *gone)
{
	unsigned char *entry = forge_net_out_entry(out, FORGE_NET_MAP_GONE);

	entry[1] = (unsigned char)(FORGE_NET_MAP_OBJECT | FORGE_NET_HOST_OBJECT |
		(forge_net_shared_kind(gone->tag_index) ? FORGE_NET_SHARED_INDEX : 0));
	entry[2] = (unsigned char)gone->category;
	forge_net_put16(entry + 56, (unsigned short)gone->index);
	forge_net_put_tag(entry, gone->tag_index);
	forge_net_put32(entry + 16, (unsigned long)gone->object_index);
}

static void forge_net_put_kind(struct forge_net_out *out, short palette)
{
	unsigned char *entry = forge_net_out_entry(out, FORGE_NET_KIND);

	forge_net_put_tag(entry, forge_globals.palette[palette].tag_index);
	entry[59] = forge_halo3_run.minimum[palette];
	forge_net_put16(entry + 62, forge_halo3_run.reserved[palette]);
}

/* (forge_map_object_take, the host) one of the map's own objects taken: deleted (not kept) - told as the host next
looks over its layout */
static void forge_net_map_taken(
	long object_index,
	short category,
	long index,
	boolean keep)
{
	struct forge_net_gone *gone;

	if (keep || !forge_net_host() || forge_net.gone_count >= FORGE_NET_GONE_MOST)
		return;
	gone = &forge_net.gone[forge_net.gone_count++];
	gone->category = category;
	gone->index = index;
	gone->object_index = object_index;
	gone->tag_index = object_get(object_index)->definition_index;
	gone->told = FALSE;
}

/* (the host, every few ticks) what changed of the layout since it was last told, told to every client */
static void forge_net_host_look(
	void)
{
	static struct forge_net_out out;
	unsigned long now = system_milliseconds();
	short index;

	forge_net_out_begin(&out, NONE, FALSE);
	forge_placed_update();
	for (index = 0; index < forge_net.sent_count; index++)
		forge_net.sent[index].seen = FALSE;
	for (index = 0; index < forge_globals.placed_count && index < FORGE_MAXIMUM_OBJECTS; index++)
	{
		struct forge_placed *placed = &forge_globals.placed[index];
		struct forge_net_sent *sent;

		if (placed->ai)
			continue;
		sent = forge_net_sent_of_id(placed->id);
		if (sent)
			sent->seen = TRUE;
		/* (held by the host's editor: told once let go) */
		if (placed->object_index != NONE && placed->object_index == forge_globals.held_object_index)
			continue;
		if (!sent)
		{
			if (!placed->has_home || forge_net.sent_count >= FORGE_MAXIMUM_OBJECTS)
				continue;
			sent = &forge_net.sent[forge_net.sent_count++];
			sent->id = placed->id;
			sent->object_index = placed->object_index;
			sent->tag_index = placed->tag_index;
			sent->home = placed->home;
			sent->team = placed->team;
			sent->flags = placed->flags;
			sent->respawn_seconds = placed->respawn_seconds;
			sent->seen = TRUE;
			forge_net_put_sent(&out, FORGE_NET_PLACE, sent, placed);
			continue;
		}
		/* (made again - an item's respawn -: its new object told) */
		if (placed->object_index != NONE && placed->object_index != sent->object_index)
		{
			sent->object_index = placed->object_index;
			forge_net_put_sent(&out, FORGE_NET_PLACE, sent, placed);
			continue;
		}
		/* (moved: once it has come to rest) */
		if ((long)(placed->settle_until - now) > 0)
			continue;
		if (!forge_transforms_equal(&placed->home, &sent->home) || placed->team != sent->team ||
			placed->flags != sent->flags || placed->respawn_seconds != sent->respawn_seconds)
		{
			sent->home = placed->home;
			sent->team = placed->team;
			sent->flags = placed->flags;
			sent->respawn_seconds = placed->respawn_seconds;
			forge_net_put_sent(&out, FORGE_NET_MOVE, sent, placed);
		}
	}
	/* (deleted, or taken out of the layout) */
	for (index = 0; index < forge_net.sent_count; index++)
	{
		struct forge_net_sent *sent = &forge_net.sent[index];
		unsigned char *entry;

		if (sent->seen)
			continue;
		entry = forge_net_out_entry(&out, FORGE_NET_DELETE);
		forge_net_put_tag(entry, sent->tag_index);
		forge_net_put32(entry + 12, (unsigned long)sent->id);
		forge_net_put32(entry + 16, (unsigned long)sent->object_index);
		*sent = forge_net.sent[--forge_net.sent_count];
		index--;
	}
	for (index = 0; index < forge_net.gone_count; index++)
	{
		if (forge_net.gone[index].told)
			continue;
		forge_net.gone[index].told = TRUE;
		forge_net_put_gone(&out, &forge_net.gone[index]);
	}
	/* (a palette kind's run-time minimum and maximum, from the palette's first numbers) */
	if (forge_halo3.built && forge_globals.palette_built)
	{
		if (!forge_net.kinds_known)
		{
			csmemcpy(forge_net.kind_minimum, forge_halo3_run.minimum, sizeof(forge_net.kind_minimum));
			csmemcpy(forge_net.kind_reserved, forge_halo3_run.reserved, sizeof(forge_net.kind_reserved));
			forge_net.kinds_known = TRUE;
		}
		for (index = 0; index < forge_globals.palette_count; index++)
		{
			if (forge_net.kind_minimum[index] == forge_halo3_run.minimum[index] &&
				forge_net.kind_reserved[index] == forge_halo3_run.reserved[index])
			{
				continue;
			}
			forge_net.kind_minimum[index] = forge_halo3_run.minimum[index];
			forge_net.kind_reserved[index] = forge_halo3_run.reserved[index];
			forge_net_put_kind(&out, index);
		}
	}
	forge_net_out_flush(&out);
	if (out.entries_sent)
	{
		forge_net.told_entries += out.entries_sent;
		platform_log("forge: network: %ld edits told (%d layout objects, %d of the map's deleted; budget %s)",
			out.entries_sent, forge_net.sent_count, forge_net.gone_count, forge_net_budget());
	}
}

/* (the host) a refusal to the machine that asked */
static void forge_net_refuse(long machine_index, unsigned char why, char const *words)
{
	static struct forge_net_out out;

	forge_net_out_begin(&out, machine_index, FALSE);
	forge_net_out_entry(&out, FORGE_NET_REFUSED)[59] = why;
	forge_net_out_flush(&out);
	platform_log("forge: network: machine %ld's asking refused: %s", machine_index, words);
}

/* this machine's object at the absolute index of another machine's handle: the map's objects, and the objects the
network makes, are at the same index on every machine, but not with the same salt (a machine that joined late loaded
the map after objects of its own came and went); NONE when nothing is there */
static long forge_net_local_index(long other_index)
{
	struct data_array *data = object_header_data;
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(other_index);
	struct datum_header const *header;

	if (other_index == NONE || !data || !data->valid || absolute >= data->count)
		return NONE;
	header = (struct datum_header const *)((byte *)xbox_pointer(data->data) + data->size * absolute);
	if (!header->identifier)
		return NONE;
	return DATUM_INDEX_NEW(absolute, (long)(unsigned short)header->identifier);
}

static long forge_net_object_near(real_point3d const *point, unsigned long hash);

/* (the host) the object a client's asking names: the layout's by its id, else one of the map's (or another) by the
host's index, of that tag; NONE */
static long forge_net_asked_object(unsigned char const *entry)
{
	long id = (long)forge_net_get32(entry + 12);
	long object_index = forge_net_local_index((long)forge_net_get32(entry + 16));
	struct forge_placed *placed = forge_net_placed_of_id(id);
	struct object_datum *object;

	if (placed)
		return forge_object_alive(placed->object_index) ? placed->object_index : NONE;
	if (!(entry[1] & FORGE_NET_HOST_OBJECT))
		return NONE;
	if (forge_object_alive(object_index))
	{
		object = object_get(object_index);
		if (forge_net_tag_hash(object->definition_index) == forge_net_get32(entry + 4))
			return object_index;
	}
	/* (not at that index here - a machine that joined late made the map's objects at others: where it says it is) */
	{
		struct forge_transform transform;

		if (!forge_net_get_transform(entry, &transform))
			return NONE;
		return forge_net_object_near(&transform.position, forge_net_get32(entry + 4));
	}
}

static void forge_net_host_asked(unsigned char const *entry, long machine_index)
{
	struct forge_transform transform;
	long object_index;
	char name[FORGE_NAME_SIZE];

	forge_net.asked_entries++;
	switch (entry[0])
	{
	case FORGE_NET_ASK_PLACE:
	{
		long tag_index = forge_net_tag((long)forge_net_get32(entry + 8), forge_net_get32(entry + 4));
		short refusal;
		struct forge_net_out out;

		if (tag_index == NONE || forge_palette_of_tag(tag_index) == NONE || !forge_net_get_transform(entry, &transform))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such object here");
			return;
		}
		object_index = forge_place(tag_index, &transform.position, &transform.forward, &transform.up, TRUE, &refusal);
		if (object_index == NONE)
		{
			forge_net_refuse(machine_index, refusal == _forge_place_budget || refusal == _forge_place_ai_budget ?
				FORGE_NET_WHY_BUDGET : FORGE_NET_WHY_NOT_PLACED, refusal == _forge_place_budget ? "over the budget" :
				"not placed");
			return;
		}
		forge_globals.spawned_count++;
		forge_object_name(object_index, name, sizeof(name));
		platform_log("forge: network: machine %ld placed %s (%s) at %.2f %.2f %.2f, id %ld", machine_index, name,
			forge_tag_leaf(tag_index), transform.position.x, transform.position.y, transform.position.z,
			forge_placed_of_object(object_index) ? forge_placed_of_object(object_index)->id : NONE);
		/* (the machine that asked holds it, once it is there) */
		forge_net_out_begin(&out, machine_index, FALSE);
		forge_net_put32(forge_net_out_entry(&out, FORGE_NET_HOLD) + 12,
			(unsigned long)(forge_placed_of_object(object_index) ? forge_placed_of_object(object_index)->id : NONE));
		forge_net_out_flush(&out);
		return;
	}
	case FORGE_NET_ASK_MOVE:
	{
		struct forge_placed *placed;

		object_index = forge_net_asked_object(entry);
		if (object_index == NONE || !forge_net_get_transform(entry, &transform))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such object to move");
			return;
		}
		if (object_index == forge_globals.held_object_index)
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_HELD, "held by the host");
			return;
		}
		/* (one of the map's own: the layout's from now on, as the host's editor's grab makes it) */
		if (!forge_map_object_take(object_index, TRUE))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_BUDGET, "the map's object can't be taken");
			return;
		}
		forge_undo_set_transform(object_index, &transform);
		placed = forge_placed_of_object(object_index);
		if (placed)
		{
			placed->home = transform;
			placed->has_home = TRUE;
		}
		forge_object_name(object_index, name, sizeof(name));
		platform_log("forge: network: machine %ld moved %s (object %ld) to %.2f %.2f %.2f", machine_index, name,
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index), transform.position.x, transform.position.y, transform.position.z);
		return;
	}
	case FORGE_NET_ASK_DELETE:
		object_index = forge_net_asked_object(entry);
		if (object_index == NONE)
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such object to delete");
			return;
		}
		forge_object_name(object_index, name, sizeof(name));
		platform_log("forge: network: machine %ld deleted %s (object %ld)", machine_index, name,
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index));
		forge_delete(object_index);
		return;
	}
}

/* ---- a client */

/* (a client) the host's Forge game heard: this machine's own Forge game of the map starts, its layout the host's */
static void forge_net_client_start(
	unsigned char const *entry)
{
	short map_index = forge_map_of_level(forge_net.scenario);

	if (forge_net.client_active)
		return;
	if (map_index == NONE || !forge_map_is_halo3(map_index) ||
		forge_net_hash_text(2166136261UL, forge_map_short(map_index)) != forge_net_get32(entry + 4))
	{
		platform_log("forge: network: the host's Forge game is of another map than %s: not followed", forge_net.scenario);
		return;
	}
	if (!forge_enabled() && config_set("game.forge", "true"))
		platform_log("forge: network: Forge turned on for this run (game.forge) for the host's Forge game");
	forge_net.client_active = TRUE;
	forge_globals.playing = FALSE;
	forge_globals.variant_pending = FALSE;
	csstrncpy(forge_globals.game_map, forge_maps[map_index].path, sizeof(forge_globals.game_map) - 1);
	forge_globals.game_map[sizeof(forge_globals.game_map) - 1] = 0;
	forge_globals.game_requested = TRUE;
	forge_globals.game_active = TRUE;
	forge_limits_read();
	forge_globals.palette_built = FALSE;
	forge_palette_ready();
	forge_map_objects_active = 1;
	platform_log("forge: network: the host's Forge game of %s heard (%ld layout objects, budget $%.0f): this machine "
		"edits it with the host", forge_globals.game_map, (long)forge_net_get32(entry + 12), forge_net_get_real(entry + 20));
}

/* (a client) one of the map's own objects the host took (kept: the layout's object of that id; else deleted) */
static struct forge_placed *forge_net_client_take(long object_index, long tag_index, short category, long index,
	boolean keep)
{
	short made;

	if (category >= 0 && category < NUMBER_OF_FORGE_CANVAS_CATEGORIES && !forge_map_canvas_removed(category, index))
	{
		forge_map_canvas_take_away(category, index);
		forge_halo3_map_object_taken(tag_index);
	}
	made = forge_map_made_of_object(object_index);
	if (made != NONE)
		forge_map_objects.made[made].object_index = NONE;
	if (!keep)
		return NULL;
	forge_placed_add(object_index, tag_index);
	return forge_globals.placed_count > 0 ? &forge_globals.placed[forge_globals.placed_count - 1] : NULL;
}

/* (a client) one of the map's own objects of the host's index, made here at the same index as the map loaded: NONE
when this machine's is not of that tag */
/* the object of a tag of that hash nearest a point (within a metre), none of the layout's: one of the map's found
where it is, not by its index */
static long forge_net_object_near(real_point3d const *point, unsigned long hash)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long nearest = NONE;
	float best = 1.0f;

	object_iterator_new(&iterator, 0xFFFFFFFFUL, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real_vector3d away;
		float distance;

		if (forge_net_tag_hash(object->definition_index) != hash || forge_placed_of_object(iterator.index))
			continue;
		vector_from_points3d(point, &object->object.position, &away);
		distance = magnitude3d(&away);
		if (distance < best)
		{
			best = distance;
			nearest = iterator.index;
		}
	}
	return nearest;
}

/* (a client) this machine's object of one of the map's placements, of a tag of that hash, where the placement puts it */
static long forge_net_placement_object(short category, long index, unsigned long hash)
{
	struct scenario *scenario = global_scenario_index != NONE ? global_scenario_get() : NULL;
	struct scenario_object_datum const *placement;
	struct tag_block *block;
	long element_size;

	if (!scenario || category < 0 || category >= NUMBER_OF_FORGE_CANVAS_CATEGORIES || forge_map_object_types[category] == NONE)
		return NONE;
	block = scenario_get_object_type_scenario_datums(scenario, forge_map_object_types[category], &element_size);
	if (!block || index < 0 || index >= block->count || element_size <= 0)
		return NONE;
	placement = (struct scenario_object_datum const *)tag_block_get_element_with_size(block, index, element_size);
	return forge_net_object_near(&placement->position, hash);
}

/* (a client) this machine's object of one of the map's placements the host names: at the host's index when that is
it (the map loaded as the host's did), else where its placement puts it (a machine that joined late: the host may
have used an index again by then) */
static long forge_net_client_map_object(unsigned char const *entry, long tag_index)
{
	long object_index = forge_net_local_index((long)forge_net_get32(entry + 16));
	unsigned long hash = forge_net_get32(entry + 4);

	(void)tag_index;
	if (!(entry[1] & FORGE_NET_HOST_OBJECT))
		return NONE;
	if (forge_object_alive(object_index) && forge_net_tag_hash(object_get(object_index)->definition_index) == hash &&
		!forge_placed_of_object(object_index))
	{
		return object_index;
	}
	object_index = forge_net_placement_object(entry[2], forge_net_get16(entry + 56), hash);
	if (object_index != NONE)
	{
		platform_log("forge: network: the map's %s (%s %d) found where its placement is, object %ld (the host's %ld)",
			forge_tag_leaf(object_get(object_index)->definition_index),
			forge_map_category_log_names[PIN(entry[2], 0, NUMBER_OF_FORGE_CANVAS_CATEGORIES - 1)], forge_net_get16(entry + 56),
			DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index), DATUM_INDEX_TO_ABSOLUTE_INDEX((long)forge_net_get32(entry + 16)));
	}
	return object_index;
}

/* (a client) an object of no shared kind made here where the host has the layout's */
static long forge_net_client_make(long tag_index, struct forge_transform const *transform)
{
	struct object_placement_data placement;
	long object_index;

	object_placement_data_new(&placement, tag_index, NONE);
	SET_FLAG(placement.flags, _new_object_never_automatically_delete_bit, TRUE);
	placement.position = transform->position;
	placement.forward = transform->forward;
	placement.up = transform->up;
	forge_placing_exact = 1;
	object_index = object_new(&placement);
	forge_placing_exact = 0;
	return object_index;
}

/* (a client) one of the layout's objects put where the host says (not while this machine's monitor holds it, nor
one of a shared kind, which the host's object updates move) */
static void forge_net_client_put(struct forge_placed *placed, struct forge_transform const *transform, boolean shared)
{
	struct object_datum *object;

	placed->home = *transform;
	placed->has_home = TRUE;
	if (shared || !forge_object_alive(placed->object_index) || placed->object_index == forge_globals.held_object_index)
		return;
	object = object_get(placed->object_index);
	object_set_position(placed->object_index, &transform->position, &transform->forward, &transform->up);
	object->object.translational_velocity = *global_zero_vector3d;
	object->object.angular_velocity = *global_zero_vector3d;
}

static void forge_net_client_heard(unsigned char const *entry)
{
	long id = (long)forge_net_get32(entry + 12);
	boolean shared = (entry[1] & FORGE_NET_SHARED_INDEX) != 0;
	struct forge_placed *placed = forge_net_placed_of_id(id);
	struct forge_transform transform;
	long tag_index;
	long object_index;

	forge_net.heard_entries++;
	switch (entry[0])
	{
	case FORGE_NET_GAME:
		forge_net_client_start(entry);
		return;
	case FORGE_NET_END:
		forge_net.client_whole = TRUE;
		forge_placed_update();
		platform_log("forge: network: the host's layout heard whole: %d objects here (the host's %ld), budget %s",
			forge_globals.placed_count, (long)forge_net_get32(entry + 12), forge_net_budget());
		return;
	case FORGE_NET_HOLD:
		forge_net.hold_id = id;
		forge_net.hold_since = system_milliseconds();
		return;
	case FORGE_NET_REFUSED:
		forge_notice("%s", entry[59] == FORGE_NET_WHY_BUDGET ? "The host refused: over the budget" :
			entry[59] == FORGE_NET_WHY_HELD ? "The host refused: the host holds it" : "The host refused");
		platform_log("forge: network: the host refused this machine's asking (%d)", entry[59]);
		return;
	}
	if (!forge_net.client_active)
		return;
	switch (entry[0])
	{
	case FORGE_NET_PLACE:
	case FORGE_NET_MOVE:
		if (!forge_net_get_transform(entry, &transform))
			return;
		if (!placed && entry[0] == FORGE_NET_PLACE)
		{
			tag_index = (entry[1] & FORGE_NET_MAP_OBJECT) ? NONE : forge_net_tag((long)forge_net_get32(entry + 8),
				forge_net_get32(entry + 4));
			object_index = NONE;
			/* (one of the map's own: this machine's at the host's index) */
			if (entry[1] & FORGE_NET_MAP_OBJECT)
			{
				object_index = forge_net_client_map_object(entry, NONE);
				tag_index = object_index != NONE ? object_get(object_index)->definition_index :
					forge_net_tag((long)forge_net_get32(entry + 8), forge_net_get32(entry + 4));
				if (object_index == NONE && !shared)
					platform_log("forge: network: the map's object %ld (%s %d) is not here: made again", (long)forge_net_get32(entry + 16),
						forge_map_category_log_names[PIN(entry[2], 0, NUMBER_OF_FORGE_CANVAS_CATEGORIES - 1)], forge_net_get16(entry + 56));
			}
			if (tag_index == NONE)
			{
				platform_log("forge: network: the host's layout object %ld is of a kind not here", id);
				return;
			}
			if (object_index == NONE && !shared)
				object_index = forge_net_client_make(tag_index, &transform);
			if (entry[1] & FORGE_NET_MAP_OBJECT)
				placed = forge_net_client_take(object_index, tag_index, entry[2], forge_net_get16(entry + 56), TRUE);
			else
			{
				forge_placed_add(object_index, tag_index);
				placed = forge_globals.placed_count > 0 ? &forge_globals.placed[forge_globals.placed_count - 1] : NULL;
			}
			if (!placed)
				return;
			placed->id = id;
			if (entry[1] & FORGE_NET_MAP_OBJECT)
			{
				placed->map_category = entry[2];
				placed->map_index = forge_net_get16(entry + 56);
			}
		}
		if (!placed)
			return;
		/* (a shared kind's object: the host's, at its index, once it is here) */
		if (shared && (entry[1] & FORGE_NET_HOST_OBJECT))
		{
			long here;

			/* (the host's handle kept: the object may come later, and its salt may be another here) */
			placed->net_object_index = (long)forge_net_get32(entry + 16);
			here = forge_net_local_index(placed->net_object_index);
			if (forge_object_alive(here) && object_get(here)->definition_index == placed->tag_index)
				placed->object_index = here;
		}
		placed->team = (signed char)entry[3];
		placed->flags = entry[58];
		placed->respawn_seconds = forge_net_get16(entry + 60);
		forge_net_client_put(placed, &transform, shared);
		forge_physics_apply(placed);
		return;
	case FORGE_NET_DELETE:
		if (!placed)
			return;
		if (placed->object_index == forge_globals.held_object_index)
			forge_globals.held_object_index = NONE;
		if (!shared && forge_object_alive(placed->object_index))
			object_delete(placed->object_index);
		forge_placed_forget_id(id);
		return;
	case FORGE_NET_MAP_GONE:
	{
		long index = forge_net_get16(entry + 56);
		short category = entry[2];

		object_index = forge_net_client_map_object(entry, NONE);
		tag_index = object_index != NONE ? object_get(object_index)->definition_index :
			forge_net_tag((long)forge_net_get32(entry + 8), forge_net_get32(entry + 4));
		forge_net_client_take(object_index, tag_index, category, index, FALSE);
		if (object_index == forge_globals.held_object_index && object_index != NONE)
			forge_globals.held_object_index = NONE;
		if (object_index != NONE && !shared)
		{
			real_point3d where = object_get(object_index)->object.position;

			platform_log("forge: network: the map's %s (%s %ld) deleted as the host did: object %ld at %.2f %.2f %.2f",
				forge_tag_leaf(object_get(object_index)->definition_index),
				forge_map_category_log_names[PIN(category, 0, NUMBER_OF_FORGE_CANVAS_CATEGORIES - 1)], index,
				DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index), where.x, where.y, where.z);
			object_delete(object_index);
		}
		else if (object_index == NONE && !shared)
		{
			/* (a machine that joined late: the host used the index again, for an object the network made, and that
			object took the index here too - the map's object there went with it) */
			long here = forge_net_local_index((long)forge_net_get32(entry + 16));

			platform_log("forge: network: the map's object %ld (%s %ld) the host deleted is gone here already (at that index here: %s)",
				DATUM_INDEX_TO_ABSOLUTE_INDEX((long)forge_net_get32(entry + 16)),
				forge_map_category_log_names[PIN(category, 0, NUMBER_OF_FORGE_CANVAS_CATEGORIES - 1)], index,
				forge_object_alive(here) ? forge_tag_leaf(object_get(here)->definition_index) : "nothing");
		}
		return;
	}
	case FORGE_NET_KIND:
	{
		short palette;

		tag_index = forge_net_tag((long)forge_net_get32(entry + 8), forge_net_get32(entry + 4));
		palette = tag_index != NONE ? forge_palette_of_tag(tag_index) : NONE;
		if (palette == NONE)
			return;
		forge_halo3_run.minimum[palette] = entry[59];
		forge_halo3_run.reserved[palette] = (unsigned char)MIN(forge_net_get16(entry + 62), 255);
		return;
	}
	}
}

/* (a client, each frame of its Forge game) the host's shared objects found as they come, the object the host handed
this machine held */
static void forge_net_client_update(
	void)
{
	short index;

	for (index = 0; index < forge_globals.placed_count && index < FORGE_MAXIMUM_OBJECTS; index++)
	{
		struct forge_placed *placed = &forge_globals.placed[index];

		long here;

		if (placed->net_object_index == NONE || placed->object_index != NONE)
			continue;
		here = forge_net_local_index(placed->net_object_index);
		if (forge_object_alive(here) && object_get(here)->definition_index == placed->tag_index)
			placed->object_index = here;
	}
	if (forge_net.hold_id != NONE && forge_net.hold_id != 0)
	{
		struct forge_placed *placed = forge_net_placed_of_id(forge_net.hold_id);

		if (placed && forge_object_alive(placed->object_index) && forge_globals.active &&
			!object_try_and_get(forge_globals.held_object_index) && !forge_globals.held_marker_id)
		{
			forge_grab_local(placed->object_index);
			forge_net.hold_id = NONE;
		}
		else if (system_milliseconds() - forge_net.hold_since > 5000)
		{
			forge_net.hold_id = NONE;
		}
	}
}

/* (a client) an entry of its asking about one of its objects: the layout's by its id, else by the host's index (the
map's own, made at the same index everywhere) */
static unsigned char *forge_net_ask_entry(struct forge_net_out *out, unsigned char operation, long object_index)
{
	unsigned char *entry = forge_net_out_entry(out, operation);
	struct forge_placed *placed = forge_placed_of_object(object_index);
	struct forge_transform transform;

	forge_net_put_tag(entry, object_get(object_index)->definition_index);
	if (placed)
		forge_net_put32(entry + 12, (unsigned long)placed->id);
	else
	{
		entry[1] |= FORGE_NET_HOST_OBJECT;
		forge_net_put32(entry + 16, (unsigned long)object_index);
	}
	forge_transform_get(object_index, &transform);
	forge_net_put_transform(entry, &transform);
	return entry;
}

static boolean forge_net_client_ask_place(
	long tag_index,
	real_point3d const *position,
	real_vector3d const *forward,
	real_vector3d const *up)
{
	struct forge_net_out out;
	struct forge_transform transform;
	unsigned char *entry;

	forge_net_out_begin(&out, NONE, TRUE);
	entry = forge_net_out_entry(&out, FORGE_NET_ASK_PLACE);
	forge_net_put_tag(entry, tag_index);
	transform.position = *position;
	transform.forward = *forward;
	transform.up = *up;
	forge_net_put_transform(entry, &transform);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to place %s at %.2f %.2f %.2f", forge_tag_leaf(tag_index), position->x,
		position->y, position->z);
	return TRUE;
}

static boolean forge_net_client_ask_move(
	long object_index)
{
	struct forge_net_out out;

	if (!forge_object_alive(object_index))
		return FALSE;
	forge_net_out_begin(&out, NONE, TRUE);
	forge_net_ask_entry(&out, FORGE_NET_ASK_MOVE, object_index);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to move object %ld (%s)", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index),
		forge_tag_leaf(object_get(object_index)->definition_index));
	return TRUE;
}

static boolean forge_net_client_ask_delete(
	long object_index)
{
	struct forge_net_out out;

	if (!forge_object_alive(object_index))
		return FALSE;
	forge_net_out_begin(&out, NONE, TRUE);
	forge_net_ask_entry(&out, FORGE_NET_ASK_DELETE, object_index);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to delete object %ld (%s)", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index),
		forge_tag_leaf(object_get(object_index)->definition_index));
	return TRUE;
}

/* (forge_map_loaded) the last map's network state let go; a Halo 3 multiplayer map hosted for others with
game.forge_hosted on is a Forge game of it */
static void forge_net_map_loaded(
	char const *scenario_name)
{
	short map_index;

	csmemset(&forge_net, 0, sizeof(forge_net));
	forge_net.hold_id = NONE;
	snprintf(forge_net.scenario, sizeof(forge_net.scenario), "%s", scenario_name ? scenario_name : "");
	if (!halo3_mode_active())
		return;
	forge_net.hosted_setting = config_boolean("game.forge_hosted") != 0;
	if (!forge_net_host_allowed() || !scenario_name)
		return;
	map_index = forge_map_of_level(scenario_name);
	if (map_index == NONE || !forge_map_is_halo3(map_index) || forge_maps[map_index].campaign)
		return;
	if (!forge_enabled() && config_set("game.forge", "true"))
		platform_log("forge: Forge turned on for this run (game.forge) for a Forge game hosted for others");
	forge_globals.playing = FALSE;
	forge_globals.variant_pending = FALSE;
	csstrncpy(forge_globals.game_map, forge_maps[map_index].path, sizeof(forge_globals.game_map) - 1);
	forge_globals.game_map[sizeof(forge_globals.game_map) - 1] = 0;
	forge_globals.game_requested = TRUE;
	forge_limits_read();
	platform_log("forge: %s hosted for others (game.forge_hosted): a Forge game of it, edited with the machines that join",
		scenario_name);
}

/* ---------- public code (network_distributed.c's) */

unsigned short forge_network_entry_size(
	void)
{
	return FORGE_NET_ENTRY_SIZE;
}

/* (the host, each tick) its layout's changes told; a dedicated server's placed spots followed as its editor's are */
void forge_network_host_tick(
	void)
{
	if (!forge_net_host())
		return;
	if (local_player_get_player_index(forge_globals.local_player_index) == NONE)
	{
		/* (a host with no player of its own - a dedicated server -: its Forge game starts as it is up, its palette
		made for the clients' asking) */
		if (forge_globals.game_requested)
		{
			forge_globals.game_requested = FALSE;
			forge_palette_ready();
			platform_log("forge: the Forge game of %s starts (no player here: the clients edit it)", forge_globals.game_map);
		}
		forge_placed_update();
		forge_homes_update();
		forge_physics_update();
	}
	if (game_time_get() - forge_net.looked_at < FORGE_NET_LOOK_TICKS && game_time_get() >= forge_net.looked_at)
		return;
	forge_net.looked_at = game_time_get();
	forge_net_host_look();
}

/* (the host) a machine that has loaded told the Forge game and its whole layout as told so far */
void forge_network_send_all(
	long machine_index)
{
	static struct forge_net_out out;
	unsigned char *entry;
	short index;

	if (!forge_net_host())
		return;
	/* (what changed first told to everyone, so the whole is what the others have) */
	forge_net_host_look();
	forge_net_out_begin(&out, machine_index, FALSE);
	entry = forge_net_out_entry(&out, FORGE_NET_GAME);
	forge_net_put32(entry + 4, forge_net_hash_text(2166136261UL, forge_map_short(forge_map_of_level(forge_net.scenario))));
	forge_net_put32(entry + 12, (unsigned long)forge_net.sent_count);
	forge_net_put_real(entry + 20, h3_forge_budget());
	for (index = 0; index < forge_net.gone_count; index++)
		forge_net_put_gone(&out, &forge_net.gone[index]);
	for (index = 0; index < forge_net.sent_count; index++)
		forge_net_put_sent(&out, FORGE_NET_PLACE, &forge_net.sent[index], forge_net_placed_of_id(forge_net.sent[index].id));
	if (forge_net.kinds_known)
	{
		for (index = 0; index < forge_globals.palette_count; index++)
			forge_net_put_kind(&out, index);
	}
	entry = forge_net_out_entry(&out, FORGE_NET_END);
	forge_net_put32(entry + 12, (unsigned long)forge_net.sent_count);
	forge_net_out_flush(&out);
	platform_log("forge: network: machine %ld told the Forge game and its layout: %d objects, %d of the map's deleted "
		"(%ld entries)", machine_index, forge_net.sent_count, forge_net.gone_count, out.entries_sent);
}

/* a message of the kind: the host's word on a client, a client's asking on the host */
void forge_network_handle(
	void const *entries,
	short count,
	long machine_index)
{
	unsigned char const *bytes = (unsigned char const *)entries;
	short index;

	if (!halo3_mode_active() || count <= 0)
		return;
	for (index = 0; index < count; index++)
	{
		unsigned char const *entry = bytes + (size_t)index * FORGE_NET_ENTRY_SIZE;

		if (machine_index == NONE && game_connection() == _game_connection_network_client)
		{
			if (entry[0] < FORGE_NET_ASK_PLACE)
				forge_net_client_heard(entry);
		}
		else if (machine_index != NONE && forge_net_host() && entry[0] >= FORGE_NET_ASK_PLACE)
		{
			forge_net_host_asked(entry, machine_index);
		}
	}
}

#endif
