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
- With game.forge_hosted off, a hosted game of such a map is played on a
  saved layout when game.forge_game_layout names one of the map's
  (forge_net.played): the game is the lobby's game type, with its own
  menus and scores, nobody has the monitor, and the host tells its layout
  as a Forge game's is told, to machines that only follow it. The Forge
  game's entry says so (58), and the host takes no asking in such a game.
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
  there. A refusal is said on that machine's screen. Its undo and redo (the
  host's history, whoever made the step), its properties' changes, its saving
  (the layout saved in the host's folder) and its markers' placing, letting
  go and deleting are asked the same way; what the host says doing one is said
  on the asking machine's screen. Effects, NEW ROUND and DELETE ALL stay the
  host's (forge_net_host_only).
- The host's markers (spawn points, teleporters, game type objects, volumes,
  AI markers; not effects or decals) are told as its objects are.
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
	62	(a palette kind) its run-time maximum reserved (16 bits); (an object
		placed or moved) its Halo 3 symmetry at 62 and spare clips at 63
		(0 the weapon's own, else the clips plus one: forge_halo3_properties.inc)
A marker's entry (FORGE_NET_MARKER, and a client's asking to place or move
one) holds at 12 its id, at 16 its kind (16 bits), at 18 its channel (16
bits), at 3 its team, at 20 its place, at 56 its option (16 bits), at 60
its game types (16 bits) and at 4 a volume's shape, sizes, amount and
target (6 bytes) - any other marker's Halo 3 boundary there: its shape and
sizes (5 bytes) -, and at 62 its Halo 3 symmetry. A client's asking about a property holds the object as
its other askings do (or bit 3 and a marker's id), at 59 the property and at
60 the step (signed); its asking to undo at 59 whether it is a redo; its
asking to save the layout's title at 20 (44 bytes); a notice to the machine
that asked its words at 4 (60 bytes). A client's asking to place, move or delete
holds at 59 its group (0 none; forge_select.inc: a selection's askings, kept as one
step of the host's history) and, to place, at 60 whether the copy is to be selected
rather than held (1), which the host's FORGE_NET_HOLD answers with at 59.
A client's asking to place may hold the object's properties too (61 set to 1): its team at 3, its record flags at
58 (placed at start, physics), its respawn seconds at 56 (16 bits), its Halo 3 symmetry at 62 and spare clips at 63 -
a copy's original's, a prefab's record's. A client says what it holds (FORGE_NET_ASK_HOLD, the object as its other
askings name it) when it takes it and every second while it carries it: the host keeps that object where it is,
at rest, until the client's asking to move it comes or nothing has been said of it for FORGE_NET_HELD_MS. The
layout's options (FORGE_NET_OPTIONS, the host's word; forge_options.inc) hold at 59 whether the map's barriers are
off, at 58 whether the lobby camera is set, its place at 20 (3 floats), its yaw at 32 and pitch at 36; a client's
asking about one (FORGE_NET_ASK_OPTION) holds at 59 which (1 the barriers, at 60 off or on; 2 the camera set, as
the host's; 3 the camera cleared). A marker placed for a client is handed to it as an object is (FORGE_NET_HOLD
with the marker flag, its id at 12).
The Forge game's entry (FORGE_NET_GAME) holds at 4 the map's short name's
hash, at 20 the Halo 3 budget, at 12 the host's layout count and at 28 the
hash of the map variant file the host plays (0 none: h3_map_variant_net.c,
which tells it to the joiners before they load), and at 58 whether the
layout is played, not edited (1).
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
	/* (the host's word) a marker placed or changed; one deleted; (to the machine that asked) a notice */
	FORGE_NET_MARKER = 0x0A,
	FORGE_NET_MARKER_GONE = 0x0B,
	FORGE_NET_NOTICE = 0x0C,
	/* (the host's word) the layout's options */
	FORGE_NET_OPTIONS = 0x0D,
	/* a client's asking */
	FORGE_NET_ASK_PLACE = 0x21,
	FORGE_NET_ASK_MOVE = 0x22,
	FORGE_NET_ASK_DELETE = 0x23,
	FORGE_NET_ASK_UNDO = 0x24,
	FORGE_NET_ASK_PROPERTY = 0x25,
	FORGE_NET_ASK_SAVE = 0x26,
	FORGE_NET_ASK_MARKER_PLACE = 0x27,
	FORGE_NET_ASK_MARKER_MOVE = 0x28,
	FORGE_NET_ASK_MARKER_DELETE = 0x29,
	/* a client says what it holds; asks about a layout option */
	FORGE_NET_ASK_HOLD = 0x2A,
	FORGE_NET_ASK_OPTION = 0x2B,
	/* (the host) how many objects the clients hold at once; how long one is kept with nothing said of it; (a client)
	how often it says what it holds */
	FORGE_NET_HELD_MOST = 64,
	FORGE_NET_HELD_MS = 4000,
	FORGE_NET_HOLD_SAY_MS = 1000,
	/* (the map variant's entries, 0x30 to 0x32, ride the lobby: halo2/h3_map_variant_net.c) */

	FORGE_NET_SHARED_INDEX = 1 << 0,
	FORGE_NET_MAP_OBJECT = 1 << 1,
	FORGE_NET_HOST_OBJECT = 1 << 2,
	/* (an asking about a property) of a marker, its id at 12 */
	FORGE_NET_MARKER_FLAG = 1 << 3,
	FORGE_NET_TEXT_SIZE = 44,
	FORGE_NET_NOTICE_SIZE = 60,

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
	struct forge_halo3_object halo3;
	boolean seen;
};

/* what the host has told of one of the layout's markers */
struct forge_net_marker_sent
{
	long id;
	short kind;
	signed char team;
	unsigned short game_types;
	short channel;
	short option;
	struct forge_transform home;
	unsigned char volume[6];
	unsigned char symmetry;
	boolean seen;
};

/* (the host) an object a client holds: kept where it was taken until that machine lets it go */
/* (the host) a machine's group being asked for: which (0 none), the host's own undo group it is, the objects placed
for it so far and whether one of it was refused - a group is placed whole or not at all */
#define FORGE_NET_GROUP_MACHINES 16
struct forge_net_group
{
	unsigned char asked;
	unsigned short undo;
	long placed[FORGE_FILE_MAXIMUM_PREFAB_RECORDS];
	short placed_count;
	boolean failed;
};

struct forge_net_held
{
	long object_index;
	long machine_index;
	struct forge_transform at;
	unsigned long said;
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
	/* a hosted game played on a saved layout (game.forge_game_layout; a client: its host's word): the layout told
	and followed, nobody editing it */
	boolean played;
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
	/* (the host) a saved layout started from (game.forge_hosted_layout): the map's objects it takes away are taken
	once the map is up, not left unmade as it loads, so that every machine has made the same objects at the same
	indices (forge_net_layout_taken) */
	boolean layout_after_load;
	/* (the host) the markers told; the machine whose asking is being done (its notices said there) */
	struct forge_net_marker_sent markers[FORGE_SPAWN_TABLE];
	short marker_count;
	boolean asking;
	long asker;
	/* (a client) the group its askings are marked with now (0 none), the last; (the host) each machine's group
	being asked for */
	unsigned char client_group;
	unsigned char client_group_last;
	struct forge_net_group groups[FORGE_NET_GROUP_MACHINES];
	/* (the host) the group of the asking being done (forge_net_host_asked), NULL outside one */
	struct forge_net_group *group;
	/* (the host) the objects the clients hold; (a client) when it last said what it holds, and of which object;
	the marker the host handed it */
	struct forge_net_held held[FORGE_NET_HELD_MOST];
	short held_count;
	unsigned long hold_said;
	long hold_said_object;
	long hold_marker_id;
	unsigned long hold_marker_since;
	/* (the host) the layout's options as told */
	boolean options_told;
	boolean told_barriers_off;
	boolean told_camera_set;
	real_point3d told_camera_position;
	real told_camera_yaw;
	real told_camera_pitch;
} forge_net;

static void forge_net_host_look_markers(struct forge_net_out *out);
static unsigned char *forge_net_ask_entry(struct forge_net_out *out, unsigned char operation, long object_index);
boolean h3_map_variant_net_heard(unsigned long *hash);
unsigned long h3_map_variant_net_told_hash(void);
char const *config_string(char const *name);

/* ---------- private code */

static boolean forge_net_host_allowed(
	void)
{
	return (forge_net.hosted_setting || forge_net.played) && halo3_mode_active() &&
		game_connection() == _game_connection_network_server && !network_game_is_splitscreen_local();
}

static boolean forge_net_host(
	void)
{
	return forge_net_host_allowed() && forge_globals.game_active && (!forge_globals.playing || forge_net.played);
}

/* a network game played on the host's layout, on its host or on a machine that follows it */
static boolean forge_net_played(
	void)
{
	return forge_net.played && forge_globals.game_active && forge_globals.playing;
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
	entry[62] = sent->halo3.symmetry;
	entry[63] = (unsigned char)(sent->halo3.spare_clips == FORGE_SPARE_CLIPS_OWN ? 0 : MIN(sent->halo3.spare_clips, 254) + 1);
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
/* (the host) the layout's options as an entry */
static void forge_net_put_options(struct forge_net_out *out)
{
	unsigned char *entry = forge_net_out_entry(out, FORGE_NET_OPTIONS);

	entry[59] = (unsigned char)(forge_options.barriers_off ? 1 : 0);
	entry[58] = (unsigned char)(forge_options.camera_set ? 1 : 0);
	forge_net_put_real(entry + 20, forge_options.camera_position.x);
	forge_net_put_real(entry + 24, forge_options.camera_position.y);
	forge_net_put_real(entry + 28, forge_options.camera_position.z);
	forge_net_put_real(entry + 32, forge_options.camera_yaw);
	forge_net_put_real(entry + 36, forge_options.camera_pitch);
}

/* (the host) an object a client holds: which entry; NONE */
static short forge_net_held_find(long object_index)
{
	short index;

	for (index = 0; index < forge_net.held_count; index++)
		if (forge_net.held[index].object_index == object_index)
			return index;
	return NONE;
}

static boolean forge_net_held_by_client(
	long object_index)
{
	return forge_net_host() && object_index != NONE && forge_net_held_find(object_index) != NONE;
}

/* (the host) an object held by a client's monitor from now, or still: kept where it is */
static void forge_net_held_add(long object_index, long machine_index)
{
	short index = forge_net_held_find(object_index);

	if (!forge_object_alive(object_index))
		return;
	if (index == NONE)
	{
		if (forge_net.held_count >= FORGE_NET_HELD_MOST)
			return;
		index = forge_net.held_count++;
		forge_net.held[index].object_index = object_index;
		forge_transform_get(object_index, &forge_net.held[index].at);
		platform_log("forge: network: machine %ld holds object %ld (%s): kept at %.2f %.2f %.2f until it lets go", machine_index,
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index), forge_tag_leaf(object_get(object_index)->definition_index),
			forge_net.held[index].at.position.x, forge_net.held[index].at.position.y, forge_net.held[index].at.position.z);
	}
	forge_net.held[index].machine_index = machine_index;
	forge_net.held[index].said = system_milliseconds();
}

/* (the host) an object no longer held by a client (let go, deleted): its physics its own again */
static void forge_net_held_remove(long object_index)
{
	short index = forge_net_held_find(object_index);

	if (index != NONE)
		forge_net.held[index] = forge_net.held[--forge_net.held_count];
}

/* (the host, each tick) what the clients hold kept where it was taken, at rest: a weapon a client placed in the
air no longer falls on the host while that client carries it. One nothing has been said of for FORGE_NET_HELD_MS
(the client left, or let go without a word) is let go where it is */
static void forge_net_held_tick(
	void)
{
	unsigned long now = system_milliseconds();
	short index;

	for (index = 0; index < forge_net.held_count;)
	{
		struct forge_net_held *held = &forge_net.held[index];
		struct object_datum *object = forge_object_alive(held->object_index) ? object_get(held->object_index) : NULL;

		if (!object || now - held->said > FORGE_NET_HELD_MS)
		{
			if (object)
			{
				SET_FLAG(object->object.flags, _object_at_rest_bit, FALSE);
				platform_log("forge: network: object %ld no longer held by machine %ld (nothing said of it for %d ms)",
					(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(held->object_index), held->machine_index, FORGE_NET_HELD_MS);
			}
			*held = forge_net.held[--forge_net.held_count];
			continue;
		}
		if (object->object.parent_object_index == NONE)
		{
			object_set_position(held->object_index, &held->at.position, &held->at.forward, &held->at.up);
			object->object.translational_velocity = *global_zero_vector3d;
			object->object.angular_velocity = *global_zero_vector3d;
		}
		index++;
	}
}

/* (the host) the group being asked: one of it refused, every object placed for it so far taken away again, and
the rest of it refused without a word */
static void forge_net_group_fail(
	void)
{
	struct forge_net_group *group = forge_net.group;
	long ids[FORGE_FILE_MAXIMUM_PREFAB_RECORDS];
	short count = 0;
	short index;

	if (!group)
		return;
	group->failed = TRUE;
	/* (their placings out of the history first: by their ids, while the layout still has them) */
	for (index = 0; index < group->placed_count; index++)
	{
		struct forge_placed const *placed = forge_placed_of_object(group->placed[index]);

		if (placed)
			ids[count++] = placed->id;
	}
	forge_undo_forget(ids, count);
	for (index = 0; index < group->placed_count; index++)
	{
		long object_index = group->placed[index];

		if (!forge_object_alive(object_index))
			continue;
		forge_net_held_remove(object_index);
		forge_placed_forget_object(object_index);
		object_delete(object_index);
		forge_globals.spawned_count--;
	}
	if (group->placed_count)
		platform_log("forge: network: the group's %d objects placed so far taken away again (a group is placed whole or not at all)",
			group->placed_count);
	group->placed_count = 0;
	forge_placed_update();
}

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
			sent->halo3 = placed->halo3;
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
			placed->flags != sent->flags || placed->respawn_seconds != sent->respawn_seconds ||
			placed->halo3.symmetry != sent->halo3.symmetry || placed->halo3.spare_clips != sent->halo3.spare_clips)
		{
			sent->home = placed->home;
			sent->team = placed->team;
			sent->flags = placed->flags;
			sent->respawn_seconds = placed->respawn_seconds;
			sent->halo3 = placed->halo3;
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
	forge_net_host_look_markers(&out);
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
	/* (the layout's options, when they change) */
	if (!forge_net.options_told || forge_net.told_barriers_off != forge_options.barriers_off ||
		forge_net.told_camera_set != forge_options.camera_set ||
		(forge_options.camera_set && (forge_net.told_camera_yaw != forge_options.camera_yaw ||
			forge_net.told_camera_pitch != forge_options.camera_pitch ||
			forge_net.told_camera_position.x != forge_options.camera_position.x ||
			forge_net.told_camera_position.y != forge_options.camera_position.y ||
			forge_net.told_camera_position.z != forge_options.camera_position.z)))
	{
		forge_net.options_told = TRUE;
		forge_net.told_barriers_off = forge_options.barriers_off;
		forge_net.told_camera_set = forge_options.camera_set;
		forge_net.told_camera_position = forge_options.camera_position;
		forge_net.told_camera_yaw = forge_options.camera_yaw;
		forge_net.told_camera_pitch = forge_options.camera_pitch;
		forge_net_put_options(&out);
	}
	forge_net_out_flush(&out);
	if (out.entries_sent)
	{
		forge_net.told_entries += out.entries_sent;
		platform_log("forge: network: %ld edits told (%d layout objects, %d of the map's deleted, %d markers; budget %s)",
			out.entries_sent, forge_net.sent_count, forge_net.gone_count, forge_net.marker_count, forge_net_budget());
	}
}

/* (the host, forge_notice) a notice raised while a client's asking is done: said on that machine's screen alone */
static boolean forge_net_notice_relayed(
	char const *text)
{
	static struct forge_net_out out;

	if (!forge_net.asking || !forge_net_host())
		return FALSE;
	forge_net_out_begin(&out, forge_net.asker, FALSE);
	snprintf((char *)forge_net_out_entry(&out, FORGE_NET_NOTICE) + 4, FORGE_NET_NOTICE_SIZE, "%s", text ? text : "");
	forge_net_out_flush(&out);
	return TRUE;
}

static void forge_net_marker_keep(struct forge_net_marker_sent *sent, struct forge_spawn const *spawn)
{
	sent->id = spawn->id;
	sent->kind = spawn->kind;
	sent->team = spawn->team;
	sent->game_types = spawn->game_types;
	sent->channel = spawn->channel;
	sent->option = spawn->option;
	sent->home = spawn->home;
	sent->symmetry = spawn->symmetry;
	if (!forge_spawn_is_volume(spawn))
	{
		/* (a hill's Halo 3 boundary in a volume's place) */
		sent->volume[0] = spawn->shape;
		csmemcpy(sent->volume + 1, spawn->shape_size, sizeof(spawn->shape_size));
		sent->volume[5] = 0;
		return;
	}
	sent->volume[0] = spawn->volume_shape;
	sent->volume[1] = spawn->volume_size[0];
	sent->volume[2] = spawn->volume_size[1];
	sent->volume[3] = spawn->volume_size[2];
	sent->volume[4] = spawn->volume_amount;
	sent->volume[5] = spawn->volume_target;
}

static boolean forge_net_marker_same(struct forge_net_marker_sent const *sent, struct forge_spawn const *spawn)
{
	struct forge_net_marker_sent now;

	forge_net_marker_keep(&now, spawn);
	return sent->kind == now.kind && sent->team == now.team && sent->game_types == now.game_types &&
		sent->channel == now.channel && sent->option == now.option && forge_transforms_equal(&sent->home, &now.home) &&
		!memcmp(sent->volume, now.volume, sizeof(now.volume)) && sent->symmetry == now.symmetry;
}

static void forge_net_put_marker(struct forge_net_out *out, struct forge_net_marker_sent const *sent)
{
	unsigned char *entry = forge_net_out_entry(out, FORGE_NET_MARKER);

	entry[3] = (unsigned char)sent->team;
	csmemcpy(entry + 4, sent->volume, sizeof(sent->volume));
	forge_net_put32(entry + 12, (unsigned long)sent->id);
	forge_net_put16(entry + 16, (unsigned short)sent->kind);
	forge_net_put16(entry + 18, (unsigned short)sent->channel);
	forge_net_put_transform(entry, &sent->home);
	forge_net_put16(entry + 56, (unsigned short)sent->option);
	forge_net_put16(entry + 60, sent->game_types);
	entry[62] = sent->symmetry;
}

/* (the host's look) its markers' changes: an effect's or a decal's stay its own (their tags are of its campaign maps),
one held by its editor is told once let go */
static void forge_net_host_look_markers(
	struct forge_net_out *out)
{
	short index;

	for (index = 0; index < forge_net.marker_count; index++)
		forge_net.markers[index].seen = FALSE;
	for (index = 0; index < forge_globals.spawn_count && index < FORGE_SPAWN_TABLE; index++)
	{
		struct forge_spawn *spawn = &forge_globals.spawns[index];
		struct forge_net_marker_sent *sent = NULL;
		short at;

		if (forge_spawn_is_effect(spawn))
			continue;
		for (at = 0; at < forge_net.marker_count; at++)
		{
			if (forge_net.markers[at].id == spawn->id)
			{
				sent = &forge_net.markers[at];
				break;
			}
		}
		if (sent)
			sent->seen = TRUE;
		if (spawn->id == forge_globals.held_marker_id)
			continue;
		if (!sent)
		{
			if (forge_net.marker_count >= FORGE_SPAWN_TABLE)
				continue;
			sent = &forge_net.markers[forge_net.marker_count++];
			forge_net_marker_keep(sent, spawn);
			sent->seen = TRUE;
			forge_net_put_marker(out, sent);
			continue;
		}
		if (!forge_net_marker_same(sent, spawn))
		{
			forge_net_marker_keep(sent, spawn);
			sent->seen = TRUE;
			forge_net_put_marker(out, sent);
		}
	}
	for (index = 0; index < forge_net.marker_count; index++)
	{
		if (forge_net.markers[index].seen)
			continue;
		forge_net_put32(forge_net_out_entry(out, FORGE_NET_MARKER_GONE) + 12, (unsigned long)forge_net.markers[index].id);
		forge_net.markers[index] = forge_net.markers[--forge_net.marker_count];
		index--;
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

/* (forge_net_asked_object) the object by its id or index alone, not by where the asking says it is */
static boolean forge_net_asked_exact;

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
	if (!forge_net_asked_exact)
	{
		struct forge_transform transform;

		if (!forge_net_get_transform(entry, &transform))
			return NONE;
		return forge_net_object_near(&transform.position, forge_net_get32(entry + 4));
	}
	return NONE;
}

static void forge_net_host_asked_one(unsigned char const *entry, long machine_index);

/* (the host) a client's asking done; one of a group (forge_select.inc: a selection's), in one undo group with the
group's others */
static void forge_net_host_asked(unsigned char const *entry, long machine_index)
{
	boolean grouped = entry[59] != 0 &&
		(entry[0] == FORGE_NET_ASK_PLACE || entry[0] == FORGE_NET_ASK_MOVE || entry[0] == FORGE_NET_ASK_DELETE);

	if (grouped)
	{
		struct forge_net_group *group = &forge_net.groups[(unsigned long)machine_index % FORGE_NET_GROUP_MACHINES];

		if (group->asked != entry[59] || !group->undo)
		{
			if (++forge_globals.undo_group_next == 0)
				forge_globals.undo_group_next = 1;
			group->asked = entry[59];
			group->undo = forge_globals.undo_group_next;
			group->placed_count = 0;
			group->failed = FALSE;
		}
		forge_globals.undo_group = group->undo;
		forge_net.group = group;
	}
	forge_net_host_asked_one(entry, machine_index);
	if (grouped)
	{
		forge_globals.undo_group = 0;
		forge_net.group = NULL;
	}
}

static void forge_net_host_asked_one(unsigned char const *entry, long machine_index)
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
		boolean grouped = entry[59] != 0;

		/* (one of a group already refused: the group is placed whole or not at all) */
		if (grouped && forge_net.group && forge_net.group->failed)
			return;
		if (tag_index == NONE || forge_palette_of_tag(tag_index) == NONE || !forge_net_get_transform(entry, &transform))
		{
			if (grouped)
				forge_net_group_fail();
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such object here");
			return;
		}
		object_index = forge_place(tag_index, &transform.position, &transform.forward, &transform.up, TRUE, &refusal);
		if (object_index == NONE)
		{
			if (grouped)
				forge_net_group_fail();
			forge_net_refuse(machine_index, refusal == _forge_place_budget || refusal == _forge_place_ai_budget ?
				FORGE_NET_WHY_BUDGET : FORGE_NET_WHY_NOT_PLACED, refusal == _forge_place_budget ? "over the budget" :
				"not placed");
			return;
		}
		if (grouped && forge_net.group && forge_net.group->placed_count < (short)NUMBEROF(forge_net.group->placed))
			forge_net.group->placed[forge_net.group->placed_count++] = object_index;
		/* (the properties the client gave it: a copy's original's, a prefab's record's) */
		if (entry[61] == 1 && forge_placed_of_object(object_index))
		{
			struct forge_placed *placed = forge_placed_of_object(object_index);

			placed->team = (signed char)((signed char)entry[3] >= -1 && (signed char)entry[3] <= FORGE_FILE_MAXIMUM_TEAM ?
				(signed char)entry[3] : NONE);
			placed->flags = (unsigned char)(entry[58] & (FORGE_RECORD_PLACE_AT_START | FORGE_RECORD_PHYSICS_MASK));
			if ((placed->flags & FORGE_RECORD_PHYSICS_MASK) == FORGE_RECORD_PHYSICS_MASK)
				placed->flags &= (unsigned char)~FORGE_RECORD_PHYSICS_MASK;
			placed->respawn_seconds = (unsigned short)MIN(forge_net_get16(entry + 56), FORGE_FILE_MAXIMUM_RESPAWN_SECONDS);
			placed->halo3.symmetry = (unsigned char)(entry[62] < NUMBER_OF_FORGE_SYMMETRIES ? entry[62] : 0);
			placed->halo3.spare_clips = entry[63];
			forge_physics_apply(placed);
			forge_halo3_spare_clips_apply(placed);
		}
		/* (the client's monitor carries it from here: kept where it is until that machine lets it go; one placed
		only to be selected - a prefab's - is nobody's) */
		if (entry[60] != 1)
			forge_net_held_add(object_index, machine_index);
		forge_globals.spawned_count++;
		/* (in the host's history: anyone's undo takes it back) */
		forge_undo_record(_forge_undo_place, object_index, NULL);
		forge_object_name(object_index, name, sizeof(name));
		platform_log("forge: network: machine %ld placed %s (%s) at %.2f %.2f %.2f, id %ld", machine_index, name,
			forge_tag_leaf(tag_index), transform.position.x, transform.position.y, transform.position.z,
			forge_placed_of_object(object_index) ? forge_placed_of_object(object_index)->id : NONE);
		/* (the machine that asked holds it, once it is there) */
		forge_net_out_begin(&out, machine_index, FALSE);
		{
			unsigned char *hold = forge_net_out_entry(&out, FORGE_NET_HOLD);

			forge_net_put32(hold + 12,
				(unsigned long)(forge_placed_of_object(object_index) ? forge_placed_of_object(object_index)->id : NONE));
			/* (a selection's copy: selected there, not held) */
			hold[59] = (unsigned char)(entry[60] == 1 ? 1 : 0);
		}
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
		/* (let go by the client that carried it) */
		forge_net_held_remove(object_index);
		/* (one of the map's own: the layout's from now on, as the host's editor's grab makes it) */
		if (!forge_map_object_take(object_index, TRUE))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_BUDGET, "the map's object can't be taken");
			return;
		}
		{
			struct forge_transform from;

			forge_transform_get(object_index, &from);
			forge_undo_set_transform(object_index, &transform);
			forge_undo_record(_forge_undo_move, object_index, &from);
		}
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
		forge_net_held_remove(object_index);
		forge_object_name(object_index, name, sizeof(name));
		platform_log("forge: network: machine %ld deleted %s (object %ld)", machine_index, name,
			(long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index));
		/* (that one: the host's own selection is the host's) */
		forge_delete_one(object_index);
		return;
	case FORGE_NET_ASK_UNDO:
		platform_log("forge: network: machine %ld asked to %s", machine_index, entry[59] ? "redo" : "undo");
		forge_undo_step(entry[59] != 0);
		return;
	case FORGE_NET_ASK_PROPERTY:
	{
		short property = entry[59];
		short step = (signed char)entry[60] < 0 ? -1 : 1;
		struct forge_spawn *spawn = NULL;
		struct forge_placed *placed = NULL;

		if (property < 0 || property >= NUMBER_OF_FORGE_PROPERTIES)
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such property");
			return;
		}
		if (entry[1] & FORGE_NET_MARKER_FLAG)
			spawn = forge_spawn_of_id((long)forge_net_get32(entry + 12));
		else
		{
			placed = forge_net_placed_of_id((long)forge_net_get32(entry + 12));
			if (!placed && (object_index = forge_net_asked_object(entry)) != NONE)
				placed = forge_placed_of_object(object_index);
		}
		if ((!spawn && !placed) || (spawn && spawn->id == forge_globals.held_marker_id) ||
			(placed && placed->object_index != NONE && placed->object_index == forge_globals.held_object_index))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such object or marker, or the host holds it");
			return;
		}
		platform_log("forge: network: machine %ld changed %s #%ld's property %d (%+d)", machine_index, spawn ? "marker" : "object",
			spawn ? spawn->id : placed->id, property, step);
		forge_property_apply_to(placed, spawn, property, step);
		return;
	}
	case FORGE_NET_ASK_SAVE:
	{
		char title[FORGE_NET_TEXT_SIZE + 1];

		csmemcpy(title, entry + 20, FORGE_NET_TEXT_SIZE);
		title[FORGE_NET_TEXT_SIZE] = 0;
		platform_log("forge: network: machine %ld asked to save the layout as \"%s\"", machine_index, title);
		forge_variant_save(title);
		return;
	}
	case FORGE_NET_ASK_MARKER_PLACE:
	{
		short kind = (short)forge_net_get16(entry + 16);
		struct forge_spawn *spawn;

		if (kind < 0 || kind >= NUMBER_OF_FORGE_MARKER_KINDS || kind == _forge_spawn_effect || kind == _forge_spawn_decal ||
			!forge_net_get_transform(entry, &transform))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such marker");
			return;
		}
		if (forge_objects_counted() >= forge_objects_budget() || forge_spawn_points() >= FORGE_MAXIMUM_SPAWNS ||
			!forge_marker_kind_room(kind, NONE, TRUE))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_BUDGET, "no room for the marker");
			return;
		}
		spawn = forge_spawn_add(0, kind, NONE, 0, forge_marker_new_index(kind), &transform);
		if (!spawn)
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_NOT_PLACED, "the marker not placed");
			return;
		}
		forge_spawn_log("placed (asked by a client)", spawn);
		/* (the machine that asked holds it, once it has heard of it) */
		{
			struct forge_net_out out;
			unsigned char *hold;

			forge_net_out_begin(&out, machine_index, FALSE);
			hold = forge_net_out_entry(&out, FORGE_NET_HOLD);
			hold[1] |= FORGE_NET_MARKER_FLAG;
			forge_net_put32(hold + 12, (unsigned long)spawn->id);
			forge_net_out_flush(&out);
		}
		return;
	}
	case FORGE_NET_ASK_HOLD:
	{
		short held;

		/* (where the client carries it is not where it is here: by its id or index alone) */
		forge_net_asked_exact = TRUE;
		object_index = forge_net_asked_object(entry);
		forge_net_asked_exact = FALSE;
		/* (the host's own, or another machine's first: this machine hears so when it lets go) */
		if (object_index == NONE || object_index == forge_globals.held_object_index)
			return;
		held = forge_net_held_find(object_index);
		if (held != NONE && forge_net.held[held].machine_index != machine_index)
			return;
		forge_net_held_add(object_index, machine_index);
		return;
	}
	case FORGE_NET_ASK_OPTION:
		platform_log("forge: network: machine %ld asked about a layout option (%d)", machine_index, entry[59]);
		if (entry[59] == 1)
			forge_options_barriers_set(entry[60] != 0);
		else if (entry[59] == 2)
		{
			real_point3d position;
			real yaw = forge_net_get_real(entry + 32), pitch = forge_net_get_real(entry + 36);

			position.x = forge_net_get_real(entry + 20);
			position.y = forge_net_get_real(entry + 24);
			position.z = forge_net_get_real(entry + 28);
			if (position.x > -FORGE_FILE_MAXIMUM_COORDINATE && position.x < FORGE_FILE_MAXIMUM_COORDINATE &&
				position.y > -FORGE_FILE_MAXIMUM_COORDINATE && position.y < FORGE_FILE_MAXIMUM_COORDINATE &&
				position.z > -FORGE_FILE_MAXIMUM_COORDINATE && position.z < FORGE_FILE_MAXIMUM_COORDINATE &&
				yaw >= -4.f && yaw <= 4.f && pitch >= -2.f && pitch <= 2.f)
			{
				forge_options_camera_put(&position, yaw, pitch);
			}
			else
				forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "a lobby camera out of range");
		}
		else if (entry[59] == 3)
			forge_options_camera_put(NULL, 0.f, 0.f);
		return;
	case FORGE_NET_ASK_MARKER_MOVE:
	{
		struct forge_spawn *spawn = forge_spawn_of_id((long)forge_net_get32(entry + 12));

		if (!spawn || !forge_net_get_transform(entry, &transform))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such marker to move");
			return;
		}
		if (spawn->id == forge_globals.held_marker_id)
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_HELD, "the marker is held by the host");
			return;
		}
		transform.forward.k = 0.f;
		if (normalize3d(&transform.forward) < 0.0001f)
			transform.forward = *global_forward3d;
		transform.up = *global_up3d;
		spawn->home = transform;
		forge_spawn_log("moved (asked by a client)", spawn);
		return;
	}
	case FORGE_NET_ASK_MARKER_DELETE:
		if (!forge_spawn_of_id((long)forge_net_get32(entry + 12)))
		{
			forge_net_refuse(machine_index, FORGE_NET_WHY_UNKNOWN, "no such marker to delete");
			return;
		}
		forge_spawn_delete((long)forge_net_get32(entry + 12));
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
	forge_net.played = entry[58] == 1;
	forge_globals.playing = forge_net.played;
	forge_globals.variant_pending = FALSE;
	csstrncpy(forge_globals.game_map, forge_maps[map_index].path, sizeof(forge_globals.game_map) - 1);
	forge_globals.game_map[sizeof(forge_globals.game_map) - 1] = 0;
	forge_globals.game_requested = TRUE;
	forge_globals.game_active = TRUE;
	forge_limits_read();
	forge_globals.palette_built = FALSE;
	forge_palette_ready();
	forge_map_objects_active = 1;
	if (forge_net.played)
		platform_log("forge: network: the host's game of %s is played on a layout (%ld layout objects): this machine "
			"follows it", forge_globals.game_map, (long)forge_net_get32(entry + 12));
	else
	platform_log("forge: network: the host's Forge game of %s heard (%ld layout objects, budget $%.0f): this machine "
		"edits it with the host", forge_globals.game_map, (long)forge_net_get32(entry + 12), forge_net_get_real(entry + 20));
	/* (the map variant: the host's, told before this machine loaded - else its objects are not the host's) */
	{
		unsigned long here = 0;
		unsigned long host = forge_net_get32(entry + 28);

		if (!h3_map_variant_net_heard(&here))
		{
			platform_log("forge: network: the host's map variant was not heard before the level loaded (the host's %08lx)", host);
			if (host)
				forge_notice("The host plays a map variant this machine did not get: rejoin");
		}
		else if (here != host)
		{
			platform_log("forge: network: this machine loaded map variant %08lx, the host plays %08lx", here, host);
			forge_notice("The host's map variant changed: rejoin");
		}
		else
			platform_log("forge: network: the map variant is the host's (%08lx)", host);
	}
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
	case FORGE_NET_OPTIONS:
		forge_options.barriers_off = entry[59] != 0;
		forge_options.camera_set = entry[58] != 0;
		forge_options.camera_position.x = forge_net_get_real(entry + 20);
		forge_options.camera_position.y = forge_net_get_real(entry + 24);
		forge_options.camera_position.z = forge_net_get_real(entry + 28);
		forge_options.camera_yaw = forge_net_get_real(entry + 32);
		forge_options.camera_pitch = forge_net_get_real(entry + 36);
		forge_options_log("the host's layout options heard");
		return;
	case FORGE_NET_HOLD:
		/* (a marker this machine asked for: held once it is heard of) */
		if (entry[1] & FORGE_NET_MARKER_FLAG)
		{
			forge_net.hold_marker_id = id;
			forge_net.hold_marker_since = system_milliseconds();
			return;
		}
		/* (a selection's copy: selected, forge_select.inc) */
		if (entry[59] == 1)
		{
			forge_select_add_id(id);
			forge_globals.select.asked_since = system_milliseconds();
			return;
		}
		forge_net.hold_id = id;
		forge_net.hold_since = system_milliseconds();
		/* (the copy of a selection's target: one of the selection) */
		if (forge_select_enabled() && system_milliseconds() - forge_globals.select.asked_since < 5000)
			forge_select_add_id(id);
		return;
	case FORGE_NET_REFUSED:
		forge_notice("%s", entry[59] == FORGE_NET_WHY_BUDGET ? "The host refused: over the budget" :
			entry[59] == FORGE_NET_WHY_HELD ? "The host refused: the host holds it" : "The host refused");
		platform_log("forge: network: the host refused this machine's asking (%d)", entry[59]);
		return;
	case FORGE_NET_NOTICE:
	{
		char text[FORGE_NET_NOTICE_SIZE + 1];

		csmemcpy(text, entry + 4, FORGE_NET_NOTICE_SIZE);
		text[FORGE_NET_NOTICE_SIZE] = 0;
		forge_notice("%s", text);
		return;
	}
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
		placed->halo3.symmetry = (unsigned char)(entry[62] < NUMBER_OF_FORGE_SYMMETRIES ? entry[62] : _forge_symmetry_every_game);
		placed->halo3.spare_clips = (unsigned char)(entry[63] ? entry[63] - 1 : FORGE_SPARE_CLIPS_OWN);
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
	case FORGE_NET_MARKER:
	{
		short kind = (short)forge_net_get16(entry + 16);
		struct forge_spawn *spawn = forge_spawn_of_id(id);

		if (kind < 0 || kind >= NUMBER_OF_FORGE_MARKER_KINDS || !forge_net_get_transform(entry, &transform))
			return;
		if (!spawn)
		{
			spawn = forge_spawn_add(id, kind, (signed char)entry[3], forge_net_get16(entry + 60),
				(short)forge_net_get16(entry + 18), &transform);
			if (!spawn)
			{
				platform_log("forge: network: the host's marker #%ld has no room here", id);
				return;
			}
		}
		/* (held here: where it is let go is this machine's asking) */
		if (spawn->id == forge_globals.held_marker_id)
			return;
		spawn->kind = kind;
		spawn->team = (signed char)entry[3];
		spawn->game_types = forge_net_get16(entry + 60);
		spawn->channel = (short)forge_net_get16(entry + 18);
		spawn->option = (short)forge_net_get16(entry + 56);
		spawn->home = transform;
		spawn->symmetry = (unsigned char)(entry[62] < NUMBER_OF_FORGE_SYMMETRIES ? entry[62] : _forge_symmetry_every_game);
		if (!forge_spawn_is_volume(spawn))
		{
			short size;

			spawn->shape = (unsigned char)(entry[4] == _forge_shape_cylinder || entry[4] == _forge_shape_box ? entry[4] :
				_forge_shape_none);
			for (size = 0; size < FORGE_SHAPE_SIZES; size++)
				spawn->shape_size[size] = (unsigned char)(spawn->shape ? MIN(entry[5 + size], FORGE_FILE_HALO3_MAXIMUM_SHAPE_SIZE) : 0);
			return;
		}
		spawn->volume_shape = entry[4];
		spawn->volume_size[0] = entry[5];
		spawn->volume_size[1] = entry[6];
		spawn->volume_size[2] = entry[7];
		spawn->volume_amount = entry[8];
		spawn->volume_target = entry[9];
		return;
	}
	case FORGE_NET_MARKER_GONE:
	{
		struct forge_spawn *spawn = forge_spawn_of_id(id);

		if (spawn)
			forge_spawn_remove(spawn);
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
	/* (the marker the host placed for this machine: held as one placed here is, once the host's word of it is in) */
	if (forge_net.hold_marker_id != NONE && forge_net.hold_marker_id != 0)
	{
		struct forge_spawn *spawn = forge_spawn_of_id(forge_net.hold_marker_id);
		real_point3d camera;
		real_vector3d forward;

		if (spawn && forge_globals.active && !object_try_and_get(forge_globals.held_object_index) &&
			!forge_globals.held_marker_id && forge_camera_get(&camera, &forward))
		{
			real_vector3d to;

			to.i = spawn->home.position.x - camera.x;
			to.j = spawn->home.position.y - camera.y;
			to.k = spawn->home.position.z - camera.z;
			forge_globals.held_marker_id = spawn->id;
			forge_globals.held_marker_position = spawn->home.position;
			forge_globals.held_forward = spawn->home.forward;
			forge_globals.held_up = *global_up3d;
			forge_globals.held_distance = PIN(dot_product3d(&to, &forward), FORGE_MINIMUM_HOLD_DISTANCE,
				FORGE_MAXIMUM_HOLD_DISTANCE);
			platform_log("forge: network: holding the marker #%ld the host placed for this machine", spawn->id);
			forge_net.hold_marker_id = NONE;
		}
		else if (system_milliseconds() - forge_net.hold_marker_since > 5000)
			forge_net.hold_marker_id = NONE;
	}
	/* (what this machine's monitor holds, and what is carried with it, said to the host: at once when it is taken,
	then every second) */
	if (forge_object_alive(forge_globals.held_object_index))
	{
		unsigned long now = system_milliseconds();

		if (forge_net.hold_said_object != forge_globals.held_object_index || now - forge_net.hold_said >= FORGE_NET_HOLD_SAY_MS)
		{
			struct forge_net_out out;

			forge_net.hold_said_object = forge_globals.held_object_index;
			forge_net.hold_said = now;
			forge_net_out_begin(&out, NONE, TRUE);
			forge_net_ask_entry(&out, FORGE_NET_ASK_HOLD, forge_globals.held_object_index)[59] = 0;
			if (forge_globals.select.carried_for == forge_globals.held_object_index)
			{
				for (index = 0; index < forge_globals.select.carried_count; index++)
				{
					if (forge_object_alive(forge_globals.select.carried[index].object_index))
						forge_net_ask_entry(&out, FORGE_NET_ASK_HOLD, forge_globals.select.carried[index].object_index)[59] = 0;
				}
			}
			forge_net_out_flush(&out);
		}
	}
	else
		forge_net.hold_said_object = NONE;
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
	entry[59] = forge_net.client_group;
	return entry;
}

static void forge_net_client_group_begin(
	void)
{
	if (!forge_net_client())
		return;
	if (++forge_net.client_group_last == 0)
		forge_net.client_group_last = 1;
	forge_net.client_group = forge_net.client_group_last;
}

static void forge_net_client_group_end(
	void)
{
	forge_net.client_group = 0;
}

/* (a client's asking to place) the properties the object is to have, when the caller gave them
(forge_net_ask_properties) */
static void forge_net_put_properties(unsigned char *entry)
{
	struct forge_placed const *properties = forge_net_ask_properties;

	if (!properties)
		return;
	entry[3] = (unsigned char)properties->team;
	entry[58] = properties->flags;
	forge_net_put16(entry + 56, properties->respawn_seconds);
	entry[61] = 1;
	entry[62] = properties->halo3.symmetry;
	entry[63] = properties->halo3.spare_clips;
}

/* a layout option asked of the host: 1 the map's barriers (value: off), 2 the lobby camera set, 3 cleared */
static void forge_net_client_ask_option(
	short what,
	boolean value,
	real_point3d const *position,
	real yaw,
	real pitch)
{
	struct forge_net_out out;
	unsigned char *entry;

	forge_net_out_begin(&out, NONE, TRUE);
	entry = forge_net_out_entry(&out, FORGE_NET_ASK_OPTION);
	entry[59] = (unsigned char)what;
	entry[60] = (unsigned char)(value ? 1 : 0);
	if (position)
	{
		forge_net_put_real(entry + 20, position->x);
		forge_net_put_real(entry + 24, position->y);
		forge_net_put_real(entry + 28, position->z);
		forge_net_put_real(entry + 32, yaw);
		forge_net_put_real(entry + 36, pitch);
	}
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host about a layout option (%d, %d)", what, value);
}

/* (forge_select.inc) a copy of one of the selection asked for: held once placed, or selected */
static boolean forge_net_client_ask_copy(
	long tag_index,
	struct forge_transform const *transform,
	boolean select_only)
{
	struct forge_net_out out;
	unsigned char *entry;

	forge_net_out_begin(&out, NONE, TRUE);
	entry = forge_net_out_entry(&out, FORGE_NET_ASK_PLACE);
	forge_net_put_tag(entry, tag_index);
	forge_net_put_transform(entry, transform);
	entry[59] = forge_net.client_group;
	entry[60] = (unsigned char)(select_only ? 1 : 0);
	forge_net_put_properties(entry);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host for a copy of %s at %.2f %.2f %.2f (group %d, %s)", forge_tag_leaf(tag_index),
		transform->position.x, transform->position.y, transform->position.z, (int)forge_net.client_group,
		select_only ? "selected" : "held");
	return TRUE;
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
	entry[59] = forge_net.client_group;
	forge_net_put_properties(entry);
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

static void forge_net_client_ask_undo(
	boolean redo)
{
	struct forge_net_out out;

	forge_net_out_begin(&out, NONE, TRUE);
	forge_net_out_entry(&out, FORGE_NET_ASK_UNDO)[59] = (unsigned char)(redo ? 1 : 0);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to %s", redo ? "redo" : "undo");
}

static void forge_net_client_ask_property(
	struct forge_placed const *placed,
	struct forge_spawn const *spawn,
	short property,
	short step)
{
	struct forge_net_out out;
	unsigned char *entry;

	forge_net_out_begin(&out, NONE, TRUE);
	if (placed && forge_object_alive(placed->object_index))
		entry = forge_net_ask_entry(&out, FORGE_NET_ASK_PROPERTY, placed->object_index);
	else
	{
		entry = forge_net_out_entry(&out, FORGE_NET_ASK_PROPERTY);
		if (spawn)
			entry[1] |= FORGE_NET_MARKER_FLAG;
		forge_net_put32(entry + 12, (unsigned long)(spawn ? spawn->id : placed ? placed->id : NONE));
	}
	entry[59] = (unsigned char)property;
	entry[60] = (unsigned char)(signed char)(step < 0 ? -1 : 1);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to change %s #%ld's property %d (%+d)", spawn ? "marker" : "object",
		spawn ? spawn->id : placed ? placed->id : NONE, property, step < 0 ? -1 : 1);
}

static void forge_net_client_ask_save(
	char const *title)
{
	struct forge_net_out out;

	forge_net_out_begin(&out, NONE, TRUE);
	snprintf((char *)forge_net_out_entry(&out, FORGE_NET_ASK_SAVE) + 20, FORGE_NET_TEXT_SIZE, "%s", title);
	forge_net_out_flush(&out);
	forge_net.asks++;
	forge_notice("Saving on the host: %s", title);
	platform_log("forge: network: asked the host to save the layout as \"%s\"", title);
}

static void forge_net_client_ask_marker_place(
	short kind,
	struct forge_transform const *home)
{
	struct forge_net_out out;
	unsigned char *entry;

	forge_net_out_begin(&out, NONE, TRUE);
	entry = forge_net_out_entry(&out, FORGE_NET_ASK_MARKER_PLACE);
	forge_net_put16(entry + 16, (unsigned short)kind);
	forge_net_put_transform(entry, home);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to place a marker (%d) at %.2f %.2f %.2f", kind, home->position.x,
		home->position.y, home->position.z);
}

static void forge_net_client_ask_marker_move(
	struct forge_spawn const *spawn)
{
	struct forge_net_out out;
	unsigned char *entry;

	forge_net_out_begin(&out, NONE, TRUE);
	entry = forge_net_out_entry(&out, FORGE_NET_ASK_MARKER_MOVE);
	forge_net_put32(entry + 12, (unsigned long)spawn->id);
	forge_net_put_transform(entry, &spawn->home);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to move marker #%ld to %.2f %.2f %.2f", spawn->id, spawn->home.position.x,
		spawn->home.position.y, spawn->home.position.z);
}

static void forge_net_client_ask_marker_delete(
	long id)
{
	struct forge_net_out out;

	forge_net_out_begin(&out, NONE, TRUE);
	forge_net_put32(forge_net_out_entry(&out, FORGE_NET_ASK_MARKER_DELETE) + 12, (unsigned long)id);
	forge_net_out_flush(&out);
	forge_net.asks++;
	platform_log("forge: network: asked the host to delete marker #%ld", id);
}

/* the layout a setting names (".hmv" or not, as the console's "forge start" takes it), read: FALSE with why */
static boolean forge_net_layout_read(
	short map_index,
	char const *setting,
	char *layout,
	size_t layout_size,
	char *why,
	int why_size)
{
	snprintf(layout, layout_size, "%s", setting ? setting : "");
	if (layout[0] && !strstr(layout, FORGE_FILE_EXTENSION) && strlen(layout) + strlen(FORGE_FILE_EXTENSION) < layout_size)
		strcat(layout, FORGE_FILE_EXTENSION);
	forge_globals.variant_title[0] = 0;
	forge_globals.variant_file[0] = 0;
	return layout[0] && forge_layout_read(map_index, layout, why, why_size);
}

/* (forge_net_map_loaded, the host) a game played on the saved layout game.forge_game_layout names: the lobby's game.
Hosted for others (network), the layout is placed once the map is up and told to every machine; a game of this
machine's own players has it as a layout played from the console has. A layout that does not read leaves the game
the map's own */
static void forge_net_map_loaded_played(
	short map_index,
	char const *scenario_name,
	boolean network)
{
	char layout[FORGE_FILE_NAME_SIZE];
	char why[FORGE_LINE_SIZE];

	why[0] = 0;
	if (!forge_net_layout_read(map_index, config_string("game.forge_game_layout"), layout, sizeof(layout), why, (int)sizeof(why)))
	{
		forge_net.played = FALSE;
		forge_globals.variant_pending = FALSE;
		platform_log("forge: the game's layout %s is not read (%s): %s is played as it is", layout, why, scenario_name);
		return;
	}
	if (!forge_enabled() && config_set("game.forge", "true"))
		platform_log("forge: Forge turned on for this run (game.forge) for a game played on a layout");
	forge_globals.playing = TRUE;
	csstrncpy(forge_globals.game_map, forge_maps[map_index].path, sizeof(forge_globals.game_map) - 1);
	forge_globals.game_map[sizeof(forge_globals.game_map) - 1] = 0;
	forge_globals.game_requested = TRUE;
	forge_limits_read();
	forge_net.played = network;
	forge_net.layout_after_load = network;
	platform_log(network ? "forge: %s hosted for others is played on the layout \"%s\" (%s, game.forge_game_layout): told to "
		"the machines that join" : "forge: %s is played on the layout \"%s\" (%s, game.forge_game_layout)", scenario_name,
		forge_globals.variant_title, layout);
}

/* (forge_map_loaded) the last map's network state let go; a Halo 3 multiplayer map hosted for others with
game.forge_hosted on is a Forge game of it */
static void forge_net_map_loaded(
	char const *scenario_name)
{
	short map_index;

	csmemset(&forge_net, 0, sizeof(forge_net));
	forge_net.hold_id = NONE;
	forge_net.hold_marker_id = NONE;
	forge_net.hold_said_object = NONE;
	snprintf(forge_net.scenario, sizeof(forge_net.scenario), "%s", scenario_name ? scenario_name : "");
	if (!halo3_mode_active())
		return;
	forge_net.hosted_setting = config_boolean("game.forge_hosted") != 0;
	/* (game.forge_game_layout: a hosted game played on a saved layout, when the game is not a Forge game) */
	forge_net.played = !forge_net.hosted_setting && config_string("game.forge_game_layout") &&
		config_string("game.forge_game_layout")[0];
	map_index = scenario_name ? forge_map_of_level(scenario_name) : NONE;
	if (map_index != NONE && (!forge_map_is_halo3(map_index) || forge_maps[map_index].campaign))
		map_index = NONE;
	if (!forge_net_host_allowed() || map_index == NONE)
	{
		boolean wanted = forge_net.played;

		forge_net.played = FALSE;
		/* (the lobby's game of this machine's own players, hosted as split screen; never over a Forge game asked for) */
		if (wanted && map_index != NONE && !forge_globals.game_requested && game_connection() == _game_connection_network_server &&
			network_game_is_splitscreen_local())
		{
			forge_net_map_loaded_played(map_index, scenario_name, FALSE);
		}
		return;
	}
	if (forge_net.played)
	{
		forge_net_map_loaded_played(map_index, scenario_name, TRUE);
		return;
	}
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
	/* (game.forge_hosted_layout: a saved layout the game starts from) */
	{
		char const *setting = config_string("game.forge_hosted_layout");
		char layout[FORGE_FILE_NAME_SIZE];
		char why[FORGE_LINE_SIZE];

		forge_globals.variant_title[0] = 0;
		forge_globals.variant_file[0] = 0;
		if (setting && setting[0])
		{
			if (forge_net_layout_read(map_index, setting, layout, sizeof(layout), why, (int)sizeof(why)))
			{
				forge_net.layout_after_load = TRUE;
				platform_log("forge: the hosted Forge game starts from the layout \"%s\" (%s)", forge_globals.variant_title,
					layout);
			}
			else
				platform_log("forge: the hosted layout %s is not read (%s): the map as it is", layout, why);
		}
	}
}

/* (forge_map_loaded) the map's objects the layout takes away: not before they are made, on a network host that starts
from a layout */
static boolean forge_net_layout_canvas_later(
	void)
{
	return forge_net.layout_after_load;
}

/* (forge_variant_apply, a host starting from a layout) the map's objects the layout takes away, taken now: each
deleted as the editor's delete does it, and told to the other machines as such */
static void forge_net_layout_taken(
	struct forge_file_layout const *layout)
{
	static struct forge_file_canvas wanted;
	static long objects[FORGE_MAP_MADE_MOST];
	short count = 0;
	short at;

	if (!forge_net.layout_after_load)
		return;
	forge_net.layout_after_load = FALSE;
	if (!layout || !(layout->flags & FORGE_FILE_FLAG_CANVAS))
		return;
	wanted = layout->canvas;
	wanted.entry_count = (short)PIN(wanted.entry_count, 0, FORGE_FILE_MAXIMUM_CANVAS_ENTRIES);
	forge_map_objects.canvas = wanted;
	for (at = 0; at < forge_map_objects.made_count; at++)
	{
		long object_index = forge_map_objects.made[at].object_index;

		if (forge_object_alive(object_index) && !forge_placed_of_object(object_index) &&
			forge_map_canvas_removed(forge_map_objects.made[at].category, forge_map_objects.made[at].index))
		{
			objects[count++] = object_index;
		}
	}
	csmemset(&forge_map_objects.canvas, 0, sizeof(forge_map_objects.canvas));
	for (at = 0; at < count; at++)
	{
		if (forge_object_alive(objects[at]) && forge_map_object_take(objects[at], FALSE))
			object_delete(objects[at]);
	}
	/* (as the layout has it: whole categories and kept ones too, its items' spawns skipped from now on) */
	forge_map_objects.canvas = wanted;
	platform_log("forge: the layout's %d taken-away map objects taken now (of %d entries, categories %04x), told to the "
		"machines that join", count, wanted.entry_count, wanted.categories);
}

/* ---------- public code (network_distributed.c's) */

/* (network_objects.c) whether this machine, a network Forge game's client, holds the object in its editor: the host's
updates of its place are not taken until it is let go */
boolean forge_network_holds(
	long object_index)
{
	return object_index != NONE && halo3_mode_active() && forge_net_client() && object_index == forge_globals.held_object_index;
}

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
			platform_log(forge_net.played ? "forge: the game of %s on its layout starts (no player here)" :
				"forge: the Forge game of %s starts (no player here: the clients edit it)", forge_globals.game_map);
			if (forge_globals.variant_pending)
			{
				forge_globals.variant_pending = FALSE;
				forge_variant_apply(&forge_variant_layout, FALSE);
			}
		}
		forge_placed_update();
		forge_homes_update();
		forge_physics_update();
	}
	forge_net_held_tick();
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
	forge_net_put32(entry + 28, h3_map_variant_net_told_hash());
	entry[58] = (unsigned char)(forge_net.played ? 1 : 0);
	for (index = 0; index < forge_net.gone_count; index++)
		forge_net_put_gone(&out, &forge_net.gone[index]);
	for (index = 0; index < forge_net.sent_count; index++)
		forge_net_put_sent(&out, FORGE_NET_PLACE, &forge_net.sent[index], forge_net_placed_of_id(forge_net.sent[index].id));
	if (forge_net.kinds_known)
	{
		for (index = 0; index < forge_globals.palette_count; index++)
			forge_net_put_kind(&out, index);
	}
	for (index = 0; index < forge_net.marker_count; index++)
		forge_net_put_marker(&out, &forge_net.markers[index]);
	forge_net_put_options(&out);
	entry = forge_net_out_entry(&out, FORGE_NET_END);
	forge_net_put32(entry + 12, (unsigned long)forge_net.sent_count);
	forge_net_out_flush(&out);
	platform_log("forge: network: machine %ld told the Forge game and its layout: %d objects, %d of the map's deleted, "
		"%d markers (%ld entries)", machine_index, forge_net.sent_count, forge_net.gone_count, forge_net.marker_count,
		out.entries_sent);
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
		else if (machine_index != NONE && forge_net_host() && !forge_net.played && entry[0] >= FORGE_NET_ASK_PLACE)
		{
			forge_net.asking = TRUE;
			forge_net.asker = machine_index;
			forge_net_host_asked(entry, machine_index);
			forge_net.asking = FALSE;
		}
	}
}

#endif
