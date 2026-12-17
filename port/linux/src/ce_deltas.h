/*
CE_DELTAS.H

The message deltas of a Custom Edition 1.0.10 server's object stream, read
field by field (ce_deltas.c): every delta type's fields in the wire's
order, how each kind of field is sent, and a reader that takes one delta
off a payload's bit stream into a ce_delta (each field's numbers as sent,
not yet turned into the game's own), and its writer, the reverse (for our
client's own deltas, and to check the reader).

The fields' order and names are those of Kornner Studios' OpenSauce
(Halo1_CE.message_delta_definitions.xml, GPL-3.0). How each kind of field
is sent was read from the retail client's own readers and checked against
our captures of Custom Edition's own server.

A delta comes whole, or with only some of its fields ("partial"): then a
bit for each of its body's fields comes first (1: sent), its header is
still whole, and some kinds of field are sent as a change from the last
whole copy the client has:
  - a point or vector: a bit for each component first, then the
    components sent, 32 bits each;
  - an array: a bit for each element first, then the elements sent;
  - a velocity: its three numbers only (a whole delta sends a bit first:
    1 for none, the zero vector);
  - a position: a bit first, 1 for the whole position, 0 for a small
    offset (3 times a sign bit and 9 bits).
The server says at the join whether it sends the compact motion (byte 9 of
its new client challenge: 1, never seen from Custom Edition's own
server): narrower positions, velocities and directions.

What a server sends is anyone's: every count and length is checked, and
nothing is read past the payload. The numbers are as sent: reals come
through ce_delta_real/ce_delta_reals (which refuse a value that is not a
number or infinite), and texts are raw, for whatever shows them to clean.

SPDX-FileCopyrightText: 2005-2012 Kornner Studios
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_DELTAS_H
#define CE_DELTAS_H

#include "ce_wire.h"

enum
{
	/* delta types 0 to 56 (a type is 6 bits on the wire: 57 to 63 are none) */
	CE_DELTA_TYPES = 57,
	/* room for a delta's fields, header and body (the most any has is 18:
	21, player_score_update) */
	CE_DELTA_FIELDS = 20,
	/* a delta's numbers, at most (15, hud_chat: two numbers and 255
	characters) */
	CE_DELTA_WORDS = 264,
	/* the deltas sent as a count (4 bits, less one) and that many entries:
	other players' actions (38) and the server's keep-alive (53) */
	CE_DELTA_SUPER_REMOTE_PLAYERS_ACTIONS = 38,
	CE_DELTA_SUPER_ENTRIES = 16,
};

/* each kind of field (Halo1_CE.message_delta_definitions.xml's names) */
enum ce_field_type
{
	CE_FIELD_OBJECT_INDEX,
	CE_FIELD_LOCALITY_REFERENCE_POSITION,
	CE_FIELD_TRANSLATIONAL_VELOCITY,
	CE_FIELD_INTEGER_SMALL,
	CE_FIELD_BOOLEAN,
	CE_FIELD_POINT3D,
	CE_FIELD_ANGULAR_VELOCITY,
	CE_FIELD_INTEGER_MEDIUM,
	CE_FIELD_FIXED_WIDTH_6BITS,
	CE_FIELD_GRENADE_COUNTS,
	CE_FIELD_FIXED_WIDTH_3BITS,
	CE_FIELD_FIXED_WIDTH_NORMAL_8BIT,
	CE_FIELD_TIME,
	CE_FIELD_DEFINITION_INDEX,
	CE_FIELD_INTEGER_LARGE,
	CE_FIELD_PLAYER_INDEX,
	CE_FIELD_DAMAGE_DATA_FLAGS,
	CE_FIELD_VECTOR3D,
	CE_FIELD_REAL,
	CE_FIELD_VECTOR2D,
	CE_FIELD_UPDATE_TICK_COUNT,
	CE_FIELD_CONTROL_FLAGS,
	CE_FIELD_DIGITAL_THROTTLE,
	CE_FIELD_FIXED_WIDTH_1BIT,
	CE_FIELD_FIXED_WIDTH_WEAPON_INDEX,
	CE_FIELD_FIXED_WIDTH_GRENADE_INDEX,
	CE_FIELD_UPDATE_ID,
	CE_FIELD_HUD_CHAT_MESSAGE_PTR,
	CE_FIELD_SLAYER_SCORE_ARRAY,
	CE_FIELD_CTF_SCORE_ARRAY,
	CE_FIELD_ODDBALL_SCORE_ARRAY,
	CE_FIELD_KING_SCORE_ARRAY,
	CE_FIELD_RACE_SCORE_ARRAY,
	CE_FIELD_OBJECT_CHANGE_COLORS,
	CE_FIELD_NETWORK_GAME_NAME,
	CE_FIELD_NETWORK_MAP,
	CE_FIELD_GAME_VARIANT,
	CE_FIELD_NETWORK_GAME_PLAYERS,
	CE_FIELD_PARAMETERS_PROTOCOL_ARRAY,
	CE_FIELD_LOCAL_PLAYER_UPDATE_SEQUENCE_NUMBER,
	CE_FIELD_REMOTE_PLAYER_ACTION_UPDATE_BASELINE_ID,
	CE_FIELD_REMOTE_PLAYER_UPDATE_SEQUENCE_NUMBER,
	CE_FIELD_FIXED_WIDTH_NORMAL_16BIT,
	CE_FIELD_MOTD_TEXT,
	CE_FIELD_RCON_PASSWORD,
	CE_FIELD_RCON_COMMAND,
	CE_FIELD_RCON_RESPONSE,
	CE_FIELD_TYPES,
};

/* how a kind of field is sent */
enum ce_field_kind
{
	/* a number of bits (a whole number, flags, a real's 32 bits) */
	CE_KIND_BITS,
	/* count components (2 or 3) of 32 bits (reals) */
	CE_KIND_POINT,
	/* a velocity: three numbers over -range to range (31 bits each, 16
	in the compact motion), or none */
	CE_KIND_VELOCITY,
	/* a position: three numbers (31 bits each, 25 in the compact motion),
	or in a partial delta an offset from the last */
	CE_KIND_POSITION,
	/* a direction: two angles of 20 bits each (in the compact motion,
	bits each) */
	CE_KIND_NORMAL,
	/* count elements, each a 32-bit number */
	CE_KIND_ARRAY,
	/* a length (enough bits for count) and that many characters of bits
	each, raw: any value a character's bits hold (control characters,
	format codes), for whatever shows the text to clean */
	CE_KIND_TEXT,
	/* the game settings' own parts: read only in the whole game settings
	(ce_reader.c) */
	CE_KIND_SETTINGS,
};

struct ce_field_encoding
{
	unsigned char kind;
	/* CE_KIND_BITS: the width; CE_KIND_VELOCITY: the range; CE_KIND_NORMAL:
	each angle's width in the compact motion; CE_KIND_TEXT: a character's */
	unsigned char bits;
	/* CE_KIND_POINT, CE_KIND_ARRAY: components or elements; CE_KIND_TEXT:
	characters at most */
	unsigned short count;
};

extern const struct ce_field_encoding ce_field_encodings[CE_FIELD_TYPES];

struct ce_delta_definition
{
	const char *name;
	/* fields: the header's (always whole) first, then the body's */
	unsigned char header_fields;
	unsigned char body_fields;
	unsigned char fields[CE_DELTA_FIELDS];
};

extern const struct ce_delta_definition ce_delta_definitions[CE_DELTA_TYPES];

/* a field's form, as sent */
enum
{
	/* not sent (a partial delta's): the client keeps what it had */
	CE_FORM_NOT_SENT,
	/* its numbers, whole */
	CE_FORM_WHOLE,
	/* a velocity: none (the zero vector; no numbers) */
	CE_FORM_ZERO,
	/* a position: an offset from the last, each number a sign (bit 9) and
	9 bits (of 8 world units) */
	CE_FORM_OFFSET,
	/* a partial delta's point or array: some of its numbers (word_sent) */
	CE_FORM_SOME,
};

struct ce_delta_field
{
	unsigned char type;
	unsigned char form;
	/* its numbers: words[first] on (a text's: its characters) */
	unsigned short first;
	unsigned short count;
};

/* one delta, read */
struct ce_delta
{
	int type;
	/* only some of its fields were sent */
	int partial;
	/* a delta sent as entries (38 or 53): this one's place and how many
	came (else 0 and 1) */
	int entry;
	int entries;
	/* read in the compact motion */
	int compact;
	int fields;
	struct ce_delta_field field[CE_DELTA_FIELDS];
	int words;
	unsigned int word[CE_DELTA_WORDS];
	/* CE_FORM_SOME: which numbers were sent */
	unsigned char word_sent[CE_DELTA_WORDS];
};

/* whether ce_delta_read reads a delta type (all but the game settings,
which ce_reader.c reads whole) */
int ce_delta_readable(int type);
/* a delta's fields (after its type, read by the caller) into delta: 1, or 0
when it breaks a rule (a text longer than its field holds) or runs past
the end of bits (then what bits has left is not to be read further) */
int ce_delta_read(struct ce_bits *bits, int type, int partial, int compact, struct ce_delta *delta);
/* a delta's fields as ce_delta_read takes them (its type and the entries'
count are the caller's to write first): 1, or 0 when the delta isn't one
ce_delta_read could have given or bits has no room */
int ce_delta_write(struct ce_bits *bits, const struct ce_delta *delta, int compact);
/* a field's numbers (index: in the definition's order), or NULL when it
was not sent */
const unsigned int *ce_delta_value(const struct ce_delta *delta, int index, int *count);

/* a field's numbers as the game's, as the retail client turns them (each:
1, or 0 when the field wasn't sent or isn't of that kind) */
/* a point or vector's reals into out (2 or 3 of them; a partial delta's
components not sent are left as they were): how many, or 0 (out left as
it was) when one sent is not a number or infinite */
int ce_delta_reals(const struct ce_delta *delta, int index, float *out);
/* a real field's (CE_FIELD_REAL: a scale, an angle, a speed): 0 when it
is not a number or infinite. Read reals with these, not from the words */
int ce_delta_real(const struct ce_delta *delta, int index, float *out);
/* a position in world units; an offset is added to what position holds
(the last position) */
int ce_delta_position(const struct ce_delta *delta, int index, float position[3]);
/* a velocity, per tick (none: zero) */
int ce_delta_velocity(const struct ce_delta *delta, int index, float velocity[3]);
/* a direction, a unit vector */
int ce_delta_direction(const struct ce_delta *delta, int index, float direction[3]);

#endif
