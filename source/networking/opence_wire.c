/*
OPENCE_WIRE.C

The OpenCE compatibility wire's rules (opence_wire.h): numbers in, numbers
out, no game state, so tools/test_opence_wire.py builds this file alone.
*/

#include "../../port/linux/include/halo_port_limits.h"

#include "opence_wire.h"

#include <string.h>

/* (the join bits in the rules table are halo_port_limits.h's names) */
typedef char opence_wire_join_bit_assert[
	HALO_PORT_JOIN_ENEMY_ENTRY == 0x8000 && (HALO_PORT_JOIN_FEATURES & ~HALO_PORT_JOIN_MASK) == 0 ? 1 : -1];

struct opence_wire_rule_row
{
	unsigned join_bit;
	unsigned round_bit;
	unsigned variant_bit;
	unsigned first_version;
};

static const struct opence_wire_rule_row opence_wire_rule_rows[NUMBER_OF_OPENCE_WIRE_RULES] =
{
#define OPENCE_WIRE_RULE_ROW(name, join_bit, round_bit, variant_bit, first_version) \
	{ join_bit, round_bit, variant_bit, first_version },
	OPENCE_WIRE_RULES(OPENCE_WIRE_RULE_ROW)
#undef OPENCE_WIRE_RULE_ROW
};

unsigned opence_wire_features_played(void)
{
	return HALO_PORT_JOIN_FEATURES;
}

unsigned opence_wire_join_word(unsigned host_version, int flags_known, unsigned flags, unsigned maximum)
{
	unsigned features = opence_wire_features_played();

	if (!flags_known || !(flags & HALO_PORT_ADVERTISED_CAPABILITIES_FLAG) || !features ||
		maximum < OPENCE_WIRE_FEATURES_VERSION)
	{
		return host_version & 0xFFFF;
	}
	/* (a host of 46: the lobby status too, which such a host takes with the
	features in a word of 46 alone) */
	if ((flags & HALO_PORT_ADVERTISED_PREVIEW_FLAG) || (host_version & 0xFFFF) == OPENCE_WIRE_LOBBY_VERSION)
		return OPENCE_WIRE_LOBBY_VERSION | features | HALO_PORT_JOIN_LOBBY;
	return OPENCE_WIRE_FEATURES_VERSION | features;
}

unsigned opence_wire_join_word_read(unsigned word, int reads_features, unsigned *features)
{
	unsigned found = 0;

	word &= 0xFFFF;
	if (reads_features && (word & ~HALO_PORT_JOIN_MASK) == OPENCE_WIRE_FEATURES_VERSION)
	{
		/* (a feature this build doesn't play, none today, is masked off:
		the host reads it as not offered) */
		found = word & HALO_PORT_JOIN_MASK & opence_wire_features_played();
		word = OPENCE_WIRE_FEATURES_VERSION;
	}
	/* (46 with lobby status: 45's features, and the lobby bit) */
	else if (reads_features && (word & HALO_PORT_JOIN_LOBBY) &&
		(word & ~(HALO_PORT_JOIN_MASK | HALO_PORT_JOIN_LOBBY)) == OPENCE_WIRE_LOBBY_VERSION)
	{
		found = (word & HALO_PORT_JOIN_MASK & opence_wire_features_played()) | HALO_PORT_JOIN_LOBBY;
		word = OPENCE_WIRE_FEATURES_VERSION;
	}
	if (features)
		*features = found;
	return word;
}

int opence_wire_join_word_taken(unsigned word, unsigned announce, int reads_features)
{
	unsigned version = opence_wire_join_word_read(word, reads_features, 0);

	if (version == announce)
		return 1;
	return reads_features && version == OPENCE_WIRE_FEATURES_VERSION &&
		announce >= OPENCE_WIRE_FEATURES_OLDEST_HOST && announce <= OPENCE_WIRE_LOBBY_VERSION;
}

unsigned opence_wire_advertised_flags(int reads_features, int lobby_status)
{
	if (!reads_features)
		return 0;
	return HALO_PORT_ADVERTISED_CAPABILITIES_FLAG | (lobby_status ? HALO_PORT_ADVERTISED_PREVIEW_FLAG : 0);
}

/* ---------- lobby status (version 46) */

static void lobby_put_long(unsigned char *at, unsigned long value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

static unsigned long lobby_get_long(unsigned char const *at)
{
	return (unsigned long)at[0] | (unsigned long)at[1] << 8 | (unsigned long)at[2] << 16 |
		(unsigned long)at[3] << 24;
}

short opence_wire_lobby_ping_clamp(long milliseconds)
{
	if (milliseconds < 0)
		return -1;
	return (short)(milliseconds >= OPENCE_WIRE_LOBBY_PING_LIMIT ? OPENCE_WIRE_LOBBY_PING_LIMIT - 1 : milliseconds);
}

void opence_wire_lobby_status_write(unsigned char *entry, struct opence_wire_lobby_status const *status)
{
	int index;

	memset(entry, 0, OPENCE_WIRE_LOBBY_STATUS_SIZE);
	lobby_put_long(entry, status->sent_at);
	for (index = 0; index < OPENCE_WIRE_LOBBY_MACHINES; index++)
	{
		unsigned value = (unsigned short)opence_wire_lobby_ping_clamp(status->pings[index]);

		entry[4 + 2 * index] = (unsigned char)value;
		entry[5 + 2 * index] = (unsigned char)(value >> 8);
	}
	entry[4 + 2 * OPENCE_WIRE_LOBBY_MACHINES] = status->percent;
	entry[5 + 2 * OPENCE_WIRE_LOBBY_MACHINES] = status->multiplier;
}

int opence_wire_lobby_status_read(unsigned char const *entry, int size, struct opence_wire_lobby_status *status)
{
	int index;

	memset(status, 0, sizeof(*status));
	if (size != OPENCE_WIRE_LOBBY_STATUS_SIZE)
		return 0;
	status->sent_at = lobby_get_long(entry);
	for (index = 0; index < OPENCE_WIRE_LOBBY_MACHINES; index++)
	{
		short value = (short)(unsigned short)(entry[4 + 2 * index] | entry[5 + 2 * index] << 8);

		if (value < -1 || value >= OPENCE_WIRE_LOBBY_PING_LIMIT)
			return 0;
		status->pings[index] = value;
	}
	status->percent = entry[4 + 2 * OPENCE_WIRE_LOBBY_MACHINES];
	status->multiplier = entry[5 + 2 * OPENCE_WIRE_LOBBY_MACHINES];
	if ((status->percent && (status->multiplier || status->percent < 25 || status->percent > 200)) ||
		status->multiplier == 1 || status->multiplier > 32)
	{
		return 0;
	}
	return 1;
}

void opence_wire_lobby_reply_write(unsigned char *entry, unsigned long sent_at)
{
	lobby_put_long(entry, sent_at);
}

int opence_wire_lobby_reply_read(unsigned char const *entry, int size, unsigned long *sent_at)
{
	if (size != OPENCE_WIRE_LOBBY_REPLY_SIZE)
		return 0;
	*sent_at = lobby_get_long(entry);
	return 1;
}

/* ---------- the roster preview (version 46) */

/* (the places in the datagram, after its 2-byte header) */
enum
{
	PREVIEW_NONCE = 2,
	PREVIEW_CHALLENGE = 10,
	PREVIEW_MINUTES = 18,
	PREVIEW_ROWS_AT = 20,
	PREVIEW_ROW_SIZE = 2 * OPENCE_WIRE_PREVIEW_NAME + 4,
	PREVIEW_TAIL = PREVIEW_ROWS_AT + OPENCE_WIRE_PREVIEW_ROWS * PREVIEW_ROW_SIZE
};

typedef char opence_wire_preview_size_assert[PREVIEW_TAIL + 10 == OPENCE_WIRE_PREVIEW_SIZE ? 1 : -1];

static void preview_put_short(unsigned char *at, int value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)((unsigned)value >> 8);
}

static short preview_get_short(unsigned char const *at)
{
	return (short)(unsigned short)(at[0] | at[1] << 8);
}

void opence_wire_preview_write(unsigned char *packet, struct opence_wire_preview const *preview)
{
	int row, index;

	memset(packet + 2, 0, OPENCE_WIRE_PREVIEW_SIZE - 2);
	memcpy(packet + PREVIEW_NONCE, preview->nonce, sizeof(preview->nonce));
	memcpy(packet + PREVIEW_CHALLENGE, preview->challenge, sizeof(preview->challenge));
	preview_put_short(packet + PREVIEW_MINUTES, preview->minutes);
	for (row = 0; row < OPENCE_WIRE_PREVIEW_ROWS; row++)
	{
		unsigned char *at = packet + PREVIEW_ROWS_AT + row * PREVIEW_ROW_SIZE;
		struct opence_wire_preview_row const *entry = &preview->rows[row];

		for (index = 0; index < OPENCE_WIRE_PREVIEW_NAME; index++)
			preview_put_short(at + 2 * index, entry->name[index]);
		preview_put_short(at + 2 * OPENCE_WIRE_PREVIEW_NAME, entry->ping);
		at[2 * OPENCE_WIRE_PREVIEW_NAME + 2] = entry->blue;
		at[2 * OPENCE_WIRE_PREVIEW_NAME + 3] = entry->speaking;
	}
	packet[PREVIEW_TAIL] = preview->first;
	packet[PREVIEW_TAIL + 1] = preview->total;
	packet[PREVIEW_TAIL + 2] = preview->red;
	packet[PREVIEW_TAIL + 3] = preview->host;
	packet[PREVIEW_TAIL + 4] = preview->difficulty;
	packet[PREVIEW_TAIL + 5] = preview->friendly_fire;
	packet[PREVIEW_TAIL + 6] = preview->percent;
	packet[PREVIEW_TAIL + 7] = preview->multiplier;
	packet[PREVIEW_TAIL + 8] = preview->version;
	packet[PREVIEW_TAIL + 9] = preview->type;
}

void opence_wire_preview_read(unsigned char const *packet, struct opence_wire_preview *preview)
{
	int row, index;

	memset(preview, 0, sizeof(*preview));
	memcpy(preview->nonce, packet + PREVIEW_NONCE, sizeof(preview->nonce));
	memcpy(preview->challenge, packet + PREVIEW_CHALLENGE, sizeof(preview->challenge));
	preview->minutes = preview_get_short(packet + PREVIEW_MINUTES);
	for (row = 0; row < OPENCE_WIRE_PREVIEW_ROWS; row++)
	{
		unsigned char const *at = packet + PREVIEW_ROWS_AT + row * PREVIEW_ROW_SIZE;
		struct opence_wire_preview_row *entry = &preview->rows[row];

		for (index = 0; index < OPENCE_WIRE_PREVIEW_NAME; index++)
			entry->name[index] = (unsigned short)preview_get_short(at + 2 * index);
		entry->ping = preview_get_short(at + 2 * OPENCE_WIRE_PREVIEW_NAME);
		entry->blue = at[2 * OPENCE_WIRE_PREVIEW_NAME + 2];
		entry->speaking = at[2 * OPENCE_WIRE_PREVIEW_NAME + 3];
	}
	preview->first = packet[PREVIEW_TAIL];
	preview->total = packet[PREVIEW_TAIL + 1];
	preview->red = packet[PREVIEW_TAIL + 2];
	preview->host = packet[PREVIEW_TAIL + 3];
	preview->difficulty = packet[PREVIEW_TAIL + 4];
	preview->friendly_fire = packet[PREVIEW_TAIL + 5];
	preview->percent = packet[PREVIEW_TAIL + 6];
	preview->multiplier = packet[PREVIEW_TAIL + 7];
	preview->version = packet[PREVIEW_TAIL + 8];
	preview->type = packet[PREVIEW_TAIL + 9];
}

int opence_wire_advertises_previews(unsigned char flags)
{
	unsigned char const required = HALO_PORT_ADVERTISED_CAPABILITIES_FLAG | HALO_PORT_ADVERTISED_PREVIEW_FLAG |
		HALO_PORT_ADVERTISED_IN_PROGRESS_FLAG;

	return (flags & required) == required;
}

int opence_wire_preview_request_valid(struct opence_wire_preview const *request)
{
	int index;

	if (request->type != OPENCE_WIRE_PREVIEW_REQUEST || request->version != OPENCE_WIRE_LOBBY_VERSION ||
		request->first >= OPENCE_WIRE_PREVIEW_PLAYERS || request->first % OPENCE_WIRE_PREVIEW_ROWS)
	{
		return 0;
	}
	for (index = 0; index < (int)sizeof(request->nonce); index++)
	{
		if (request->nonce[index])
			return 1;
	}
	return 0;
}

int opence_wire_preview_rows(struct opence_wire_preview const *reply)
{
	int count = (int)reply->total - (int)reply->first;

	return count < 0 ? 0 : count > OPENCE_WIRE_PREVIEW_ROWS ? OPENCE_WIRE_PREVIEW_ROWS : count;
}

int opence_wire_preview_reply_valid(struct opence_wire_preview const *reply, int teams, int maximum)
{
	int count = opence_wire_preview_rows(reply);
	int row, index;

	if (reply->type != OPENCE_WIRE_PREVIEW_REPLY || reply->version != OPENCE_WIRE_LOBBY_VERSION ||
		reply->first >= OPENCE_WIRE_PREVIEW_PLAYERS || reply->first % OPENCE_WIRE_PREVIEW_ROWS ||
		reply->total > maximum || reply->total > OPENCE_WIRE_PREVIEW_PLAYERS || reply->red > reply->total ||
		(!teams && reply->red) || reply->difficulty > 3 || reply->friendly_fire > 3 || reply->minutes < 0 ||
		(reply->host != OPENCE_WIRE_PREVIEW_ROWS && reply->host >= count) ||
		(reply->percent && (reply->multiplier || reply->percent < 25 || reply->percent > 200)) ||
		(reply->multiplier && (reply->multiplier < 2 || reply->multiplier > 32)))
	{
		return 0;
	}
	for (row = 0; row < count; row++)
	{
		struct opence_wire_preview_row const *entry = &reply->rows[row];

		if (entry->ping < -1 || entry->blue != (teams && reply->first + row >= reply->red) || entry->speaking > 1 ||
			entry->name[OPENCE_WIRE_PREVIEW_NAME - 1])
		{
			return 0;
		}
		for (index = 0; entry->name[index]; index++)
		{
			if (entry->name[index] < ' ')
				return 0;
		}
	}
	return 1;
}

/* (the block's numbers: 4 bytes, little-endian, signed) */
static int king_get_int(unsigned char const *bytes)
{
	unsigned long value = (unsigned long)bytes[0] | ((unsigned long)bytes[1] << 8) |
		((unsigned long)bytes[2] << 16) | ((unsigned long)bytes[3] << 24);

	return value & 0x80000000ul ? -(int)(0xFFFFFFFFul - value) - 1 : (int)value;
}

long opence_wire_king_state_plain(unsigned char const *state, long size, long plain_size,
	struct opence_wire_king_hills *hills)
{
	struct opence_wire_king_hills read;
	int index;

	memset(&read, 0, sizeof(read));
	if (plain_size <= 0 || !state)
		return -1;
	if (size != plain_size)
	{
		if (size != plain_size + OPENCE_WIRE_KING_HILLS_SIZE)
			return -1;
		read.count = king_get_int(state + plain_size);
		if (read.count < 0 || read.count > OPENCE_WIRE_KING_EXTRA_HILLS)
			return -1;
		for (index = 0; index < OPENCE_WIRE_KING_EXTRA_HILLS; index++)
			read.hill_ids[index] = king_get_int(state + plain_size + 4 + 4 * index);
	}
	if (hills)
		*hills = read;
	return plain_size;
}

unsigned opence_wire_rule_join_bit(int rule)
{
	return rule >= 0 && rule < NUMBER_OF_OPENCE_WIRE_RULES ? opence_wire_rule_rows[rule].join_bit : 0;
}

unsigned opence_wire_rule_round_mask(int rule)
{
	return rule >= 0 && rule < NUMBER_OF_OPENCE_WIRE_RULES ? 1u << opence_wire_rule_rows[rule].round_bit : 0;
}

unsigned opence_wire_rule_first_version(int rule)
{
	return rule >= 0 && rule < NUMBER_OF_OPENCE_WIRE_RULES ? opence_wire_rule_rows[rule].first_version : 0;
}

unsigned opence_wire_round_needs(unsigned cooperative_flags)
{
	unsigned needs = 0;
	int rule;

	for (rule = 0; rule < NUMBER_OF_OPENCE_WIRE_RULES; rule++)
	{
		if (cooperative_flags & opence_wire_rule_round_mask(rule))
			needs |= opence_wire_rule_join_bit(rule);
	}
	return needs;
}

int opence_wire_admission_refused(unsigned needs, unsigned features, int local)
{
	return !local && (needs & ~features) != 0;
}

int opence_wire_enemy_seat_allowed(int enemy_vehicle_entry, int target_is_vehicle)
{
	return enemy_vehicle_entry && target_is_vehicle;
}
