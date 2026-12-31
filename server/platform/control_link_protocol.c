/*
CONTROL_LINK_PROTOCOL.C

Delta Control's link to the Chupathingy site as bytes (control_link_protocol.h).
*/

#include "control_link_protocol.h"
#include "control_protocol.h"
#include "control_roles.h"

#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "mbedtls/sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- JSON */

struct json_reader
{
	const char *text;
	size_t length;
	size_t at;
	struct control_json_token *tokens;
	int count;
	int used;
};

static void skip_space(struct json_reader *reader)
{
	while (reader->at < reader->length && (reader->text[reader->at] == ' ' || reader->text[reader->at] == '\t' ||
		reader->text[reader->at] == '\r' || reader->text[reader->at] == '\n'))
	{
		reader->at++;
	}
}

static int new_token(struct json_reader *reader, int type, size_t start)
{
	struct control_json_token *token;

	if (reader->used >= reader->count)
		return -1;
	token = &reader->tokens[reader->used];
	memset(token, 0, sizeof(*token));
	token->type = type;
	token->start = (int)start;
	return reader->used++;
}

static int read_value(struct json_reader *reader, int depth);

static int read_string(struct json_reader *reader)
{
	int index;

	/* (at its opening quote) */
	reader->at++;
	index = new_token(reader, CONTROL_JSON_STRING, reader->at);
	if (index < 0)
		return -1;
	while (reader->at < reader->length)
	{
		unsigned char character = (unsigned char)reader->text[reader->at];

		if (character == '"')
		{
			reader->tokens[index].end = (int)reader->at;
			reader->at++;
			reader->tokens[index].next = reader->used;
			return index;
		}
		if (character < 0x20)
			return -1;
		if (character == '\\')
		{
			if (reader->at + 1 >= reader->length)
				return -1;
			reader->at++;
			if (reader->text[reader->at] == 'u')
			{
				int digit;

				if (reader->at + 4 >= reader->length)
					return -1;
				for (digit = 1; digit <= 4; digit++)
				{
					char hex = reader->text[reader->at + digit];

					if (!((hex >= '0' && hex <= '9') || (hex >= 'a' && hex <= 'f') || (hex >= 'A' && hex <= 'F')))
						return -1;
				}
				reader->at += 4;
			}
			else if (!strchr("\"\\/bfnrt", reader->text[reader->at]))
				return -1;
		}
		reader->at++;
	}
	return -1;
}

static int read_primitive(struct json_reader *reader)
{
	size_t start = reader->at;
	int index;

	while (reader->at < reader->length && strchr("0123456789+-.eEtrufalsn", reader->text[reader->at]))
		reader->at++;
	if (reader->at == start)
		return -1;
	{
		size_t length = reader->at - start;
		const char *text = reader->text + start;

		/* (true, false, null, or a number) */
		if (!((length == 4 && !memcmp(text, "true", 4)) || (length == 5 && !memcmp(text, "false", 5)) ||
			(length == 4 && !memcmp(text, "null", 4)) || strspn(text, "0123456789+-.eE") >= length))
		{
			return -1;
		}
	}
	index = new_token(reader, CONTROL_JSON_PRIMITIVE, start);
	if (index < 0)
		return -1;
	reader->tokens[index].end = (int)reader->at;
	reader->tokens[index].next = reader->used;
	return index;
}

static int read_container(struct json_reader *reader, int depth, int object)
{
	int index = new_token(reader, object ? CONTROL_JSON_OBJECT : CONTROL_JSON_ARRAY, reader->at);
	char close = object ? '}' : ']';

	if (index < 0 || depth > 16)
		return -1;
	reader->at++;
	skip_space(reader);
	if (reader->at < reader->length && reader->text[reader->at] == close)
	{
		reader->at++;
		reader->tokens[index].end = (int)reader->at;
		reader->tokens[index].next = reader->used;
		return index;
	}
	for (;;)
	{
		skip_space(reader);
		if (object)
		{
			if (reader->at >= reader->length || reader->text[reader->at] != '"' || read_string(reader) < 0)
				return -1;
			skip_space(reader);
			if (reader->at >= reader->length || reader->text[reader->at] != ':')
				return -1;
			reader->at++;
		}
		if (read_value(reader, depth + 1) < 0)
			return -1;
		reader->tokens[index].size++;
		skip_space(reader);
		if (reader->at >= reader->length)
			return -1;
		if (reader->text[reader->at] == ',')
		{
			reader->at++;
			continue;
		}
		if (reader->text[reader->at] != close)
			return -1;
		reader->at++;
		reader->tokens[index].end = (int)reader->at;
		reader->tokens[index].next = reader->used;
		return index;
	}
}

static int read_value(struct json_reader *reader, int depth)
{
	skip_space(reader);
	if (reader->at >= reader->length)
		return -1;
	switch (reader->text[reader->at])
	{
	case '{': return read_container(reader, depth, 1);
	case '[': return read_container(reader, depth, 0);
	case '"': return read_string(reader);
	default: return read_primitive(reader);
	}
}

int control_json_parse(const char *text, size_t length, struct control_json_token *tokens, int count)
{
	struct json_reader reader;

	reader.text = text;
	reader.length = length;
	reader.at = 0;
	reader.tokens = tokens;
	reader.count = count;
	reader.used = 0;
	if (read_value(&reader, 0) < 0)
		return -1;
	skip_space(&reader);
	return reader.at == length ? reader.used : -1;
}

/* whether a string token's text, undone, is key (a key is plain: no
escapes) */
static int key_is(const char *text, const struct control_json_token *token, const char *key)
{
	size_t length = strlen(key);

	return token->type == CONTROL_JSON_STRING && (size_t)(token->end - token->start) == length &&
		!memcmp(text + token->start, key, length);
}

int control_json_member(const char *text, const struct control_json_token *tokens, int object, const char *key)
{
	int member;
	int at;

	if (object < 0 || tokens[object].type != CONTROL_JSON_OBJECT)
		return -1;
	at = object + 1;
	for (member = 0; member < tokens[object].size; member++)
	{
		int value = at + 1;

		if (key_is(text, &tokens[at], key))
			return value;
		at = tokens[value].next;
	}
	return -1;
}

static int hex_digit(char character)
{
	if (character >= '0' && character <= '9')
		return character - '0';
	if (character >= 'a' && character <= 'f')
		return character - 'a' + 10;
	if (character >= 'A' && character <= 'F')
		return character - 'A' + 10;
	return -1;
}

int control_json_text(const char *text, const struct control_json_token *token, char *out, size_t size)
{
	int at;
	size_t length = 0;

	if (token->type != CONTROL_JSON_STRING || !size)
		return 0;
	for (at = token->start; at < token->end; at++)
	{
		int character = (unsigned char)text[at];

		if (character == '\\')
		{
			at++;
			switch (text[at])
			{
			case 'n': character = '\n'; break;
			case 't': character = '\t'; break;
			case 'r': character = '\r'; break;
			case 'b': case 'f': return 0;
			case 'u':
				character = hex_digit(text[at + 1]) << 12 | hex_digit(text[at + 2]) << 8 | hex_digit(text[at + 3]) << 4 |
					hex_digit(text[at + 4]);
				at += 4;
				break;
			default: character = (unsigned char)text[at]; break;
			}
		}
		/* (printable ASCII, and line ends and tabs in a payload's text) */
		if ((character < 0x20 && character != '\n' && character != '\t' && character != '\r') || character > 0x7E)
			return 0;
		if (length + 1 >= size)
			return 0;
		out[length++] = (char)character;
	}
	out[length] = 0;
	return 1;
}

int control_json_number(const char *text, const struct control_json_token *token, uint64_t *value)
{
	uint64_t number = 0;
	int at;

	if (token->type != CONTROL_JSON_PRIMITIVE || token->end <= token->start || token->end - token->start > 18)
		return 0;
	for (at = token->start; at < token->end; at++)
	{
		if (text[at] < '0' || text[at] > '9')
			return 0;
		number = number * 10 + (uint64_t)(text[at] - '0');
	}
	*value = number;
	return 1;
}

int control_json_boolean(const char *text, const struct control_json_token *token, int *value)
{
	if (token->type != CONTROL_JSON_PRIMITIVE)
		return 0;
	if (token->end - token->start == 4 && !memcmp(text + token->start, "true", 4))
		*value = 1;
	else if (token->end - token->start == 5 && !memcmp(text + token->start, "false", 5))
		*value = 0;
	else
		return 0;
	return 1;
}

/* ---------- requests and answers */

/* (the tokens' room, shared: the link's thread alone uses this unit) */
static struct control_json_token json_tokens[CONTROL_JSON_TOKENS];

void control_link_public_key(const uint8_t seed[CONTROL_LINK_SEED_BYTES], uint8_t public_key[32])
{
	uint8_t secret[64];
	uint8_t copy[CONTROL_LINK_SEED_BYTES];

	/* (Monocypher wipes the seed it is given) */
	memcpy(copy, seed, sizeof(copy));
	crypto_ed25519_key_pair(secret, public_key, copy);
	crypto_wipe(secret, sizeof(secret));
}

int control_link_signed_body(const char *path, const char *server_id, const uint8_t seed[CONTROL_LINK_SEED_BYTES],
	int64_t time, const uint8_t nonce[CONTROL_LINK_NONCE_BYTES], const char *payload, char *out, size_t size)
{
	char nonce_text[2 * CONTROL_LINK_NONCE_BYTES + 1];
	char signature_text[129];
	uint8_t secret[64];
	uint8_t public_key[32];
	uint8_t signature[64];
	uint8_t copy[CONTROL_LINK_SEED_BYTES];
	size_t message_size = strlen(path) + strlen(server_id) + strlen(payload) + 96;
	char *message;
	int length;

	control_hex_text(nonce, CONTROL_LINK_NONCE_BYTES, nonce_text);
	if (message_size > size)
		return -1;
	/* (the message signed: in the out buffer's room, before the body is
	written there) */
	message = out;
	length = snprintf(message, size, "delta control request v1\n%s\n%s\n%lld\n%s\n%s", path, server_id, (long long)time,
		nonce_text, payload);
	if (length < 0 || (size_t)length >= size)
		return -1;
	memcpy(copy, seed, sizeof(copy));
	crypto_ed25519_key_pair(secret, public_key, copy);
	crypto_ed25519_sign(signature, secret, (const uint8_t *)message, (size_t)length);
	crypto_wipe(secret, sizeof(secret));
	control_hex_text(signature, sizeof(signature), signature_text);
	/* the body: the payload as a JSON string (its escaped length, not a
	guess at it: a payload of more than a few kilobytes once never fit) */
	{
		static char quoted[CONTROL_LINK_BODY_MOST];

		if (control_json_string(payload, quoted, sizeof(quoted)) < 0)
			return -1;
		length = snprintf(out, size, "{\"server_id\": \"%s\", \"time\": %lld, \"nonce\": \"%s\", \"payload\": %s, "
			"\"signature\": \"%s\"}", server_id, (long long)time, nonce_text, quoted, signature_text);
	}
	return length < 0 || (size_t)length >= size || length > CONTROL_LINK_BODY_MOST ? -1 : length;
}

int control_link_open_answer(const char *answer, size_t length, const uint8_t secret[CONTROL_LINK_SECRET_BYTES],
	const uint8_t nonce[CONTROL_LINK_NONCE_BYTES], char *payload, size_t payload_size)
{
	int count = control_json_parse(answer, length, json_tokens, CONTROL_JSON_TOKENS);
	int payload_token, mac_token;
	char mac_text[80];
	uint8_t mac[32];
	uint8_t expected[32];
	char nonce_text[2 * CONTROL_LINK_NONCE_BYTES + 1];
	crypto_blake2b_ctx context;
	int index;

	if (count <= 0 || payload_size < 2)
		return 0;
	payload_token = control_json_member(answer, json_tokens, 0, "payload");
	mac_token = control_json_member(answer, json_tokens, 0, "mac");
	if (payload_token < 0 || mac_token < 0 || !control_json_text(answer, &json_tokens[mac_token], mac_text,
		sizeof(mac_text)) || strlen(mac_text) != 64 || !control_json_text(answer, &json_tokens[payload_token], payload,
		payload_size))
	{
		return 0;
	}
	for (index = 0; index < 32; index++)
	{
		int high = hex_digit(mac_text[2 * index]);
		int low = hex_digit(mac_text[2 * index + 1]);

		if (high < 0 || low < 0)
			return 0;
		mac[index] = (uint8_t)(high << 4 | low);
	}
	control_hex_text(nonce, CONTROL_LINK_NONCE_BYTES, nonce_text);
	crypto_blake2b_keyed_init(&context, 32, secret, CONTROL_LINK_SECRET_BYTES);
	crypto_blake2b_update(&context, (const uint8_t *)"delta control response v1\n", 26);
	crypto_blake2b_update(&context, (const uint8_t *)nonce_text, strlen(nonce_text));
	crypto_blake2b_update(&context, (const uint8_t *)"\n", 1);
	crypto_blake2b_update(&context, (const uint8_t *)payload, strlen(payload));
	crypto_blake2b_final(&context, expected);
	if (crypto_verify32(mac, expected))
	{
		crypto_wipe(payload, payload_size);
		return 0;
	}
	return 1;
}

/* a string member's text: 1, else 0 (absent, or not a string that fits) */
static int member_text(const char *text, int object, const char *key, char *out, size_t size)
{
	int value = control_json_member(text, json_tokens, object, key);

	return value >= 0 && control_json_text(text, &json_tokens[value], out, size);
}

/* whether a text is one line: no line ends or tabs (a name, which goes to
the log and the audit as it is; a payload's text may have them) */
static int text_one_line(const char *text)
{
	for (; *text; text++)
	{
		if ((unsigned char)*text < 0x20)
			return 0;
	}
	return 1;
}

/* member_text, for a name: one line only */
static int member_name(const char *text, int object, const char *key, char *out, size_t size)
{
	return member_text(text, object, key, out, size) && text_one_line(out);
}

/* 32 hex digits into 16 bytes: 1, else 0 */
static int id_parse(const char *text, unsigned char *id)
{
	int index;

	if (strlen(text) != 2 * SERVER_BAN_ID_BYTES)
		return 0;
	for (index = 0; index < SERVER_BAN_ID_BYTES; index++)
	{
		int high = hex_digit(text[2 * index]);
		int low = hex_digit(text[2 * index + 1]);

		if (high < 0 || low < 0 || (text[2 * index] >= 'A' && text[2 * index] <= 'F') ||
			(text[2 * index + 1] >= 'A' && text[2 * index + 1] <= 'F'))
		{
			return 0;
		}
		id[index] = (unsigned char)(high << 4 | low);
	}
	return 1;
}

/* whether text is 32 lowercase hex digits */
static int ref_valid(const char *text)
{
	unsigned char id[SERVER_BAN_ID_BYTES];

	return id_parse(text, id);
}

/* a shared ban list's entry: 1, else 0 */
static int parse_shared_ban(const char *payload, int at, struct server_shared_ban *ban)
{
	char id_text[2 * SERVER_BAN_ID_BYTES + 2];
	int value, item, item_at;
	uint64_t number;

	memset(ban, 0, sizeof(*ban));
	if (json_tokens[at].type != CONTROL_JSON_OBJECT ||
		!member_text(payload, at, "list", ban->list, sizeof(ban->list)) ||
		!member_text(payload, at, "ref", ban->ref, sizeof(ban->ref)) || !ref_valid(ban->ref))
	{
		return 0;
	}
	value = control_json_member(payload, json_tokens, at, "list_name");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_STRING &&
		!control_json_text(payload, &json_tokens[value], ban->list_name, sizeof(ban->list_name)))
	{
		return 0;
	}
	value = control_json_member(payload, json_tokens, at, "accounts");
	if (value >= 0)
	{
		if (json_tokens[value].type != CONTROL_JSON_ARRAY)
			return 0;
		item_at = value + 1;
		for (item = 0; item < json_tokens[value].size; item++)
		{
			if (!control_json_text(payload, &json_tokens[item_at], id_text, sizeof(id_text)))
				return 0;
			/* (accounts past the most an entry keeps are left out) */
			if (ban->account_count < SERVER_BAN_ACCOUNTS)
			{
				if (!id_parse(id_text, ban->accounts[ban->account_count]))
					return 0;
				ban->account_count++;
			}
			item_at = json_tokens[item_at].next;
		}
	}
	value = control_json_member(payload, json_tokens, at, "device");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_STRING)
	{
		if (!control_json_text(payload, &json_tokens[value], id_text, sizeof(id_text)) ||
			!id_parse(id_text, ban->device))
		{
			return 0;
		}
		ban->has_device = 1;
	}
	if (!ban->account_count && !ban->has_device)
		return 0;
	value = control_json_member(payload, json_tokens, at, "handles");
	if (value >= 0)
	{
		size_t length = 0;

		if (json_tokens[value].type != CONTROL_JSON_ARRAY)
			return 0;
		item_at = value + 1;
		for (item = 0; item < json_tokens[value].size; item++)
		{
			char handle[CONTROL_LINK_HANDLE_SIZE];

			if (!control_json_text(payload, &json_tokens[item_at], handle, sizeof(handle)) || !text_one_line(handle))
				return 0;
			if (length + strlen(handle) + 3 < sizeof(ban->handles))
				length += (size_t)snprintf(ban->handles + length, sizeof(ban->handles) - length, "%s%s",
					length ? ", " : "", handle);
			item_at = json_tokens[item_at].next;
		}
	}
	value = control_json_member(payload, json_tokens, at, "reason");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_STRING &&
		!control_json_text(payload, &json_tokens[value], ban->reason, sizeof(ban->reason)))
	{
		return 0;
	}
	value = control_json_member(payload, json_tokens, at, "source");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_STRING &&
		!control_json_text(payload, &json_tokens[value], ban->source, sizeof(ban->source)))
	{
		return 0;
	}
	value = control_json_member(payload, json_tokens, at, "time");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_PRIMITIVE)
	{
		if (!control_json_number(payload, &json_tokens[value], &number))
			return 0;
		ban->time = (long long)number;
	}
	value = control_json_member(payload, json_tokens, at, "until");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_PRIMITIVE &&
		!(json_tokens[value].end - json_tokens[value].start == 4 && !memcmp(payload + json_tokens[value].start, "null", 4)))
	{
		if (!control_json_number(payload, &json_tokens[value], &number))
			return 0;
		ban->until = (long long)number;
	}
	return 1;
}

/* a poll's newer members (reports_taken, bans_digest, shared_bans). None of
them ever refuses the poll: an item that is not right is left out (a ref,
a shared ban entry), and a member that is not right at all is ignored, so
one bad entry on the site never stops a server's polls (its commands, its
roles) */
static void parse_poll_extras(const char *payload, struct control_link_poll *poll)
{
	static const char *const report_keys[] = { "reports_taken", "reports_refused" };
	int key, value;

	/* (the reports the site took, and those it never will: both done here) */
	for (key = 0; key < 2; key++)
	{
		int item, at;

		value = control_json_member(payload, json_tokens, 0, report_keys[key]);
		if (value < 0 || json_tokens[value].type != CONTROL_JSON_ARRAY)
			continue;
		at = value + 1;
		for (item = 0; item < json_tokens[value].size; item++)
		{
			char ref[SERVER_REPORT_ID_SIZE + 1];

			if (control_json_text(payload, &json_tokens[at], ref, sizeof(ref)) && ref_valid(ref) &&
				poll->reports_taken_count < CONTROL_LINK_REPORTS_TAKEN)
			{
				memcpy(poll->reports_taken[poll->reports_taken_count++], ref, SERVER_REPORT_ID_SIZE);
			}
			at = json_tokens[at].next;
		}
	}
	value = control_json_member(payload, json_tokens, 0, "bans_digest");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_STRING &&
		control_json_text(payload, &json_tokens[value], poll->bans_digest, sizeof(poll->bans_digest)))
	{
		size_t index;

		for (index = 0; poll->bans_digest[index] && hex_digit(poll->bans_digest[index]) >= 0; index++)
			;
		poll->has_bans_digest = !poll->bans_digest[index];
		if (!poll->has_bans_digest)
			poll->bans_digest[0] = 0;
	}
	value = control_json_member(payload, json_tokens, 0, "shared_bans");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_OBJECT)
	{
		int version = control_json_member(payload, json_tokens, value, "version");
		int entries = control_json_member(payload, json_tokens, value, "entries");
		int item, at;

		/* (no version or no entries: the member is left alone, and the site
		sends it again) */
		if (version < 0 || entries < 0 ||
			!control_json_number(payload, &json_tokens[version], &poll->shared_bans_version) ||
			json_tokens[entries].type != CONTROL_JSON_ARRAY)
		{
			poll->shared_bans_version = 0;
			return;
		}
		at = entries + 1;
		for (item = 0; item < json_tokens[entries].size; item++)
		{
			/* (entries past the most the server takes, and an entry that is
			not right, are left out) */
			if (poll->shared_ban_count < SERVER_BAN_SHARED_MOST &&
				parse_shared_ban(payload, at, &poll->shared_bans[poll->shared_ban_count]))
			{
				poll->shared_ban_count++;
			}
			else
				poll->shared_bans_skipped++;
			at = json_tokens[at].next;
		}
		poll->has_shared_bans = 1;
		poll->shared_bans_start = json_tokens[value].start;
		poll->shared_bans_end = json_tokens[value].end;
	}
}

/* ---------- matchmaking */

/* whether text is a match ID: 32 lowercase hex digits */
static int match_id_valid(const char *text)
{
	unsigned char bytes[16];

	return id_parse(text, bytes);
}

/* a match's text member (a playlist's, a map's, a game type's): one line,
no spaces, at most size - 1 */
static int member_word(const char *text, int object, const char *key, char *out, size_t size)
{
	const char *at;

	if (!member_name(text, object, key, out, size) || !out[0])
		return 0;
	for (at = out; *at; at++)
	{
		if (*at == ' ' || *at == '"' || *at == ';')
			return 0;
	}
	return 1;
}

/* (newer sites) a reservation's "veto": {"vetoes": 1 to 3, "seconds": 5 to
60, "percent": 1 to 100, "picks": [{"map", "game_type"}, ...]}, the
picks that replace a vetoed one in turn. One that doesn't read leaves the
match without a veto: it is played as picked */
static void parse_match_veto(const char *payload, int object, struct control_link_match *match)
{
	int veto = control_json_member(payload, json_tokens, object, "veto");
	int value, item, at;
	uint64_t vetoes, seconds = 10, percent = 51;

	match->vetoes = 0;
	match->pick_count = 0;
	if (veto < 0 || json_tokens[veto].type != CONTROL_JSON_OBJECT)
		return;
	value = control_json_member(payload, json_tokens, veto, "vetoes");
	if (value < 0 || !control_json_number(payload, &json_tokens[value], &vetoes) || vetoes < 1 ||
		vetoes > CONTROL_LINK_MATCH_PICKS)
	{
		return;
	}
	value = control_json_member(payload, json_tokens, veto, "seconds");
	if (value >= 0 && (!control_json_number(payload, &json_tokens[value], &seconds) || seconds < 5 || seconds > 60))
		return;
	value = control_json_member(payload, json_tokens, veto, "percent");
	if (value >= 0 && (!control_json_number(payload, &json_tokens[value], &percent) || percent < 1 || percent > 100))
		return;
	value = control_json_member(payload, json_tokens, veto, "picks");
	if (value < 0 || json_tokens[value].type != CONTROL_JSON_ARRAY || json_tokens[value].size < 1)
		return;
	at = value + 1;
	for (item = 0; item < json_tokens[value].size && match->pick_count < CONTROL_LINK_MATCH_PICKS; item++)
	{
		if (json_tokens[at].type != CONTROL_JSON_OBJECT ||
			!member_word(payload, at, "map", match->pick_maps[match->pick_count], CONTROL_LINK_MATCH_TEXT_SIZE) ||
			!member_word(payload, at, "game_type", match->pick_game_types[match->pick_count],
			CONTROL_LINK_MATCH_TEXT_SIZE))
		{
			match->pick_count = 0;
			return;
		}
		match->pick_count++;
		at = json_tokens[at].next;
	}
	match->vetoes = (int)vetoes < match->pick_count ? (int)vetoes : match->pick_count;
	match->veto_seconds = (int)seconds;
	match->veto_percent = (int)percent;
}

/* the reservation in an answer's "match" member, into match: NULL, else
why it is not one */
static const char *parse_match(const char *payload, int object, struct control_link_match *match)
{
	int value, item, at;
	uint64_t number;
	char key_text[CONTROL_KEY_TEXT + 2];

	memset(match, 0, sizeof(*match));
	if (json_tokens[object].type != CONTROL_JSON_OBJECT)
		return "not an object";
	if (!member_text(payload, object, "id", match->id, sizeof(match->id)) || !match_id_valid(match->id))
		return "no match ID";
	if (!member_word(payload, object, "playlist", match->playlist, sizeof(match->playlist)) ||
		!member_word(payload, object, "map", match->map, sizeof(match->map)) ||
		!member_word(payload, object, "game_type", match->game_type, sizeof(match->game_type)))
	{
		return "no playlist, map or game type";
	}
	/* (newer sites) the starting weapons over the game type's: one word
	("br"); none said, or not a word, the game type's own */
	if (!member_word(payload, object, "loadout", match->loadout, sizeof(match->loadout)))
		match->loadout[0] = 0;
	value = control_json_member(payload, json_tokens, object, "teams");
	if (value < 0 || !control_json_boolean(payload, &json_tokens[value], &match->teams))
		return "no teams";
	value = control_json_member(payload, json_tokens, object, "min_players");
	if (value < 0 || !control_json_number(payload, &json_tokens[value], &number) || number < 1 ||
		number > CONTROL_LINK_MATCH_PLAYERS * 4)
	{
		return "no minimum players";
	}
	match->minimum_players = (int)number;
	/* (newer sites) the bots to add: a match started short of its
	playlist's least (more than the server takes are cut down there) */
	value = control_json_member(payload, json_tokens, object, "bots");
	if (value >= 0 && (!control_json_number(payload, &json_tokens[value], &number) ||
		number > CONTROL_LINK_MATCH_PLAYERS))
	{
		return "too many bots";
	}
	match->bots = value >= 0 ? (int)number : 0;
	value = control_json_member(payload, json_tokens, object, "expires");
	if (value < 0 || !control_json_number(payload, &json_tokens[value], &match->expires))
		return "no expiry";
	/* (newer sites) the site's clock, for the tickets' times */
	value = control_json_member(payload, json_tokens, object, "now");
	if (value >= 0 && !control_json_number(payload, &json_tokens[value], &match->site_time))
		match->site_time = 0;
	if (!member_text(payload, object, "ticket_key", key_text, sizeof(key_text)) ||
		!control_key_parse(key_text, match->ticket_key))
	{
		return "no ticket key";
	}
	value = control_json_member(payload, json_tokens, object, "players");
	if (value < 0 || json_tokens[value].type != CONTROL_JSON_ARRAY || json_tokens[value].size < 1 ||
		json_tokens[value].size > CONTROL_LINK_MATCH_PLAYERS)
	{
		return "no players, or too many";
	}
	at = value + 1;
	for (item = 0; item < json_tokens[value].size; item++)
	{
		struct control_link_match_player *player = &match->players[match->player_count];
		char account[40];
		int field, other;

		if (json_tokens[at].type != CONTROL_JSON_OBJECT ||
			!member_text(payload, at, "account", account, sizeof(account)) || !id_parse(account, player->account))
		{
			return "a player without an account";
		}
		field = control_json_member(payload, json_tokens, at, "slot");
		if (field < 0 || !control_json_number(payload, &json_tokens[field], &number) ||
			number >= CONTROL_LINK_MATCH_PLAYERS)
		{
			return "a player without a slot";
		}
		player->slot = (int)number;
		player->team = -1;
		field = control_json_member(payload, json_tokens, at, "team");
		if (field >= 0 && json_tokens[field].type == CONTROL_JSON_PRIMITIVE &&
			control_json_number(payload, &json_tokens[field], &number))
		{
			if (number > 1)
				return "a team past blue";
			player->team = (int)number;
		}
		player->players = 1;
		field = control_json_member(payload, json_tokens, at, "players");
		if (field >= 0)
		{
			if (!control_json_number(payload, &json_tokens[field], &number) || number < 1 || number > 4)
				return "a machine's players past 4";
			player->players = (int)number;
		}
		/* (newer sites) whose the slot is: a profile's, or a guest's */
		{
			char kind[16];

			player->profile = member_text(payload, at, "kind", kind, sizeof(kind)) && !strcmp(kind, "profile");
		}
		/* (each slot and account once) */
		for (other = 0; other < match->player_count; other++)
		{
			if (match->players[other].slot == player->slot ||
				!memcmp(match->players[other].account, player->account, sizeof(player->account)))
			{
				return "a slot or an account twice";
			}
		}
		if (match->teams ? player->team < 0 : player->team >= 0)
			return "a team that does not fit the game";
		match->player_count++;
		at = json_tokens[at].next;
	}
	parse_match_veto(payload, object, match);
	return NULL;
}

static void parse_poll_match(const char *payload, struct control_link_poll *poll)
{
	int value = control_json_member(payload, json_tokens, 0, "match");

	if (value >= 0 && json_tokens[value].type != CONTROL_JSON_PRIMITIVE)
	{
		poll->match_refused = parse_match(payload, value, &poll->match);
		poll->has_match = poll->match_refused == NULL;
		if (!poll->has_match)
			memset(&poll->match, 0, sizeof(poll->match));
	}
	if (!member_text(payload, 0, "match_cancel", poll->match_cancel, sizeof(poll->match_cancel)) ||
		!match_id_valid(poll->match_cancel))
	{
		poll->match_cancel[0] = 0;
	}
	if (!member_text(payload, 0, "match_done", poll->match_done, sizeof(poll->match_done)) ||
		!match_id_valid(poll->match_done))
	{
		poll->match_done[0] = 0;
	}
}

/* ---------- donated servers */

static int lower_letter_or_digit(char character)
{
	return (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9');
}

int control_link_donate_domain_valid(const char *text)
{
	size_t length, index;
	const char *port;

	if (!text)
		return 0;
	length = strlen(text);
	if (!length || length >= CONTROL_LINK_DONATE_DOMAIN_SIZE)
		return 0;
	port = strchr(text, ':');
	for (index = 0; text + index < (port ? port : text + length); index++)
	{
		char character = text[index];

		if (!lower_letter_or_digit(character) && ((character != '.' && character != '-') || !index))
			return 0;
	}
	if (!index || text[index - 1] == '.' || text[index - 1] == '-')
		return 0;
	if (port)
	{
		size_t digits = strlen(port + 1);

		if (!digits || digits > 5)
			return 0;
		for (index = 1; port[index]; index++)
		{
			if (port[index] < '0' || port[index] > '9')
				return 0;
		}
	}
	return 1;
}

int control_link_donate_handle_valid(const char *text)
{
	size_t length, index;

	if (!text)
		return 0;
	length = strlen(text);
	if (!length || length >= CONTROL_LINK_DONATE_HANDLE_SIZE || text[0] == ' ' || text[length - 1] == ' ')
		return 0;
	for (index = 0; index < length; index++)
	{
		char character = text[index];

		if (!lower_letter_or_digit(character) && !(character >= 'A' && character <= 'Z') && character != ' ' &&
			character != '_' && character != '.' && character != '-')
		{
			return 0;
		}
	}
	return 1;
}

int control_link_donate_invite_clean(const char *text, char *out)
{
	/* (the site's link code letters: no 0, 1, I, L or O) */
	static const char alphabet[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
	char letters[9];
	int count = 0;

	if (!text || !out)
		return 0;
	for (; *text; text++)
	{
		char character = *text >= 'a' && *text <= 'z' ? (char)(*text - 'a' + 'A') : *text;

		if (character == '-' && count == 4)
			continue;
		if (count >= 8 || !strchr(alphabet, character) || !character)
			return 0;
		letters[count++] = character;
	}
	if (count != 8)
		return 0;
	memcpy(out, letters, 4);
	out[4] = '-';
	memcpy(out + 5, letters + 4, 4);
	out[9] = 0;
	return 1;
}

int control_link_donate_url_matches(const char *url, const char *domain)
{
	const char *host;
	size_t length, index;

	if (!url || !domain || !control_link_donate_domain_valid(domain))
		return 0;
	host = strstr(url, "://");
	if (!host)
		return 0;
	host += 3;
	length = strcspn(host, "/?#");
	/* (the domain itself, or a name under it: stats.chupathingy.org for
	chupathingy.org, never chupathingy.org.example or xchupathingy.org) */
	if (length < strlen(domain))
		return 0;
	if (length > strlen(domain))
	{
		if (host[length - strlen(domain) - 1] != '.')
			return 0;
		host += length - strlen(domain);
		length = strlen(domain);
	}
	for (index = 0; index < length; index++)
	{
		char character = host[index] >= 'A' && host[index] <= 'Z' ? (char)(host[index] - 'A' + 'a') : host[index];

		if (character != domain[index])
			return 0;
	}
	return 1;
}

int control_link_donate_map_valid(const char *name)
{
	size_t index;
	int at = 0;

	if (!name || !name[0] || strlen(name) >= CONTROL_LINK_DONATE_MAP_SIZE)
		return 0;
	for (index = 0; name[index]; index++)
	{
		char character = name[index];

		if (character == '@')
		{
			if (at++ || !index || !name[index + 1])
				return 0;
			continue;
		}
		if (!lower_letter_or_digit(character) && character != '_' && character != '-')
			return 0;
	}
	return 1;
}

void control_link_mask_address(char *text)
{
	size_t index;
	int dots = 0, colons = 0;

	if (!text || !text[0] || !((text[0] >= '0' && text[0] <= '9') || (text[0] >= 'a' && text[0] <= 'f') ||
		(text[0] >= 'A' && text[0] <= 'F') || text[0] == '['))
	{
		return;
	}
	/* (IPv4: digits and three dots, then a port or nothing) */
	for (index = 0; text[index] && ((text[index] >= '0' && text[index] <= '9') || text[index] == '.'); index++)
	{
		if (text[index] == '.' && ++dots == 3)
		{
			size_t end = index + 1;

			while (text[end] >= '0' && text[end] <= '9')
				end++;
			if (end == index + 1 || (text[end] && text[end] != ':'))
				return;
			text[index + 1] = 'x';
			memmove(text + index + 2, text + end, strlen(text + end) + 1);
			return;
		}
	}
	if (dots)
		return;
	/* (IPv6, in brackets or not: hex digits and colons; its first three
	groups kept, a scope after "%" left out, the bracket and port kept) */
	{
		size_t start = text[0] == '[' ? 1 : 0;
		size_t end = start;
		size_t after;
		char rest[64];

		while ((text[end] >= '0' && text[end] <= '9') || (text[end] >= 'a' && text[end] <= 'f') ||
			(text[end] >= 'A' && text[end] <= 'F') || text[end] == ':')
		{
			end++;
		}
		if (text[end] && text[end] != ']' && text[end] != '%')
			return;
		after = end;
		if (text[after] == '%')
		{
			while (text[after] && text[after] != ']')
				after++;
		}
		for (index = start; index < end; index++)
		{
			if (text[index] == ':' && ++colons == 3)
				break;
		}
		if (index >= end || strlen(text + after) >= sizeof(rest))
			return;
		snprintf(rest, sizeof(rest), "%s", text + after);
		/* (a "::" there already: one colon is enough) */
		{
			size_t look;
			int compressed = 0;

			for (look = start; look + 1 <= index; look++)
			{
				if (text[look] == ':' && text[look + 1] == ':')
					compressed = 1;
			}
			if (compressed)
				colons = -1;
		}
		if (colons < 0)
		{
			text[index + 1] = 'x';
			memmove(text + index + 2, rest, strlen(rest) + 1);
		}
		else
		{
			text[index + 1] = ':';
			text[index + 2] = 'x';
			memmove(text + index + 3, rest, strlen(rest) + 1);
		}
	}
}

/* the answer's "donate" member: has_donate only when it is all right */
static void parse_poll_donate(const char *payload, struct control_link_poll *poll)
{
	static const char *const states[] = { "pending", "approved", "suspended", "rejected", "wrong_network", "invite",
		"off" };
	struct control_link_donate *donate = &poll->donate;
	int value = control_json_member(payload, json_tokens, 0, "donate");
	int member, item, at;
	size_t index;

	if (value < 0 || json_tokens[value].type != CONTROL_JSON_OBJECT)
		return;
	memset(donate, 0, sizeof(*donate));
	if (!member_word(payload, value, "state", donate->state, sizeof(donate->state)))
		return;
	for (index = 0; index < sizeof(states) / sizeof(states[0]) && strcmp(states[index], donate->state); index++)
		;
	if (index == sizeof(states) / sizeof(states[0]))
		return;
	/* (the line: one printable line, only with the server approved) */
	member = control_json_member(payload, json_tokens, value, "line");
	if (member >= 0 && (!member_name(payload, value, "line", donate->line, sizeof(donate->line)) ||
		strcmp(donate->state, "approved")))
	{
		donate->line[0] = 0;
	}
	member = control_json_member(payload, json_tokens, value, "want");
	if (member >= 0 && json_tokens[member].type == CONTROL_JSON_ARRAY)
	{
		at = member + 1;
		for (item = 0; item < json_tokens[member].size; item++)
		{
			char *name = donate->wanted[donate->wanted_count];

			if (donate->wanted_count < CONTROL_LINK_DONATE_WANTED && json_tokens[at].type == CONTROL_JSON_STRING &&
				control_json_text(payload, &json_tokens[at], name, CONTROL_LINK_DONATE_MAP_SIZE) &&
				control_link_donate_map_valid(name))
			{
				donate->wanted_count++;
			}
			else
				name[0] = 0;
			at = json_tokens[at].next;
		}
	}
	member = control_json_member(payload, json_tokens, value, "problems");
	if (member >= 0 && json_tokens[member].type == CONTROL_JSON_ARRAY)
	{
		at = member + 1;
		for (item = 0; item < json_tokens[member].size; item++)
		{
			char *problem = donate->problems[donate->problem_count];

			if (donate->problem_count < CONTROL_LINK_DONATE_PROBLEMS && json_tokens[at].type == CONTROL_JSON_STRING &&
				control_json_text(payload, &json_tokens[at], problem, CONTROL_LINK_DONATE_PROBLEM_SIZE) &&
				text_one_line(problem))
			{
				donate->problem_count++;
			}
			else
				problem[0] = 0;
			at = json_tokens[at].next;
		}
	}
	poll->has_donate = 1;
}

static uint32_t ticket_u32(const uint8_t *bytes)
{
	return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void ticket_put_u32(uint8_t *bytes, uint32_t value)
{
	bytes[0] = (uint8_t)value;
	bytes[1] = (uint8_t)(value >> 8);
	bytes[2] = (uint8_t)(value >> 16);
	bytes[3] = (uint8_t)(value >> 24);
}

#define TICKET_LABEL "delta match ticket v1\n"

/* the message a ticket's signature is of: the label and its first 64 bytes */
static void ticket_message(const uint8_t *bytes, uint8_t *message)
{
	memcpy(message, TICKET_LABEL, sizeof(TICKET_LABEL) - 1);
	memcpy(message + sizeof(TICKET_LABEL) - 1, bytes, CONTROL_LINK_TICKET_SIGNED);
}

/* a key's ID: the first 8 bytes of its SHA-256 */
static void ticket_key_id(const uint8_t key[32], uint8_t id[8])
{
	uint8_t digest[32];

	mbedtls_sha256(key, 32, digest, 0);
	memcpy(id, digest, 8);
}

/* the server's ID ("s" and 16 hex digits) as 8 bytes: 1, else 0 */
static int server_id_bytes(const char *server_id, uint8_t *bytes)
{
	int index;

	if (!server_id || server_id[0] != 's' || strlen(server_id) != 17)
		return 0;
	for (index = 0; index < 8; index++)
	{
		int high = hex_digit(server_id[1 + 2 * index]);
		int low = hex_digit(server_id[2 + 2 * index]);

		if (high < 0 || low < 0)
			return 0;
		bytes[index] = (uint8_t)(high << 4 | low);
	}
	return 1;
}

int control_link_check_ticket(const uint8_t *bytes, const struct control_link_match *match, const char *server_id,
	uint32_t now, struct control_link_ticket *ticket)
{
	uint8_t message[sizeof(TICKET_LABEL) - 1 + CONTROL_LINK_TICKET_SIGNED];
	uint8_t key_id[8];
	uint8_t match_bytes[16];
	uint8_t server[8];
	int index;

	memset(ticket, 0, sizeof(*ticket));
	if (memcmp(bytes, "CMTK", 4) || bytes[4] != 1 || bytes[5] < 1 || bytes[5] > 4 ||
		(bytes[6] > 1 && bytes[6] != CONTROL_LINK_TICKET_NO_TEAM) || bytes[7] >= CONTROL_LINK_MATCH_PLAYERS)
	{
		return CONTROL_LINK_TICKET_MALFORMED;
	}
	ticket->players = bytes[5];
	ticket->team = bytes[6] == CONTROL_LINK_TICKET_NO_TEAM ? -1 : bytes[6];
	ticket->slot = bytes[7];
	ticket->issued = ticket_u32(bytes + 8);
	ticket->expires = ticket_u32(bytes + 12);
	memcpy(ticket->match, bytes + 16, 16);
	memcpy(ticket->server, bytes + 32, 8);
	memcpy(ticket->account, bytes + 40, 16);
	ticket_key_id(match->ticket_key, key_id);
	ticket_message(bytes, message);
	if (memcmp(bytes + 56, key_id, 8) ||
		crypto_ed25519_check(bytes + CONTROL_LINK_TICKET_SIGNED, match->ticket_key, message, sizeof(message)))
	{
		return CONTROL_LINK_TICKET_NOT_SIGNED;
	}
	if (!id_parse(match->id, match_bytes) || memcmp(match_bytes, ticket->match, 16))
		return CONTROL_LINK_TICKET_OTHER_MATCH;
	if (!server_id_bytes(server_id, server) || memcmp(server, ticket->server, 8))
		return CONTROL_LINK_TICKET_OTHER_SERVER;
	if ((uint64_t)now >= (uint64_t)ticket->expires + CONTROL_LINK_TICKET_SKEW || ticket->issued > now + 300)
		return CONTROL_LINK_TICKET_EXPIRED;
	for (index = 0; index < match->player_count; index++)
	{
		const struct control_link_match_player *player = &match->players[index];

		if (player->slot == ticket->slot && !memcmp(player->account, ticket->account, 16) &&
			player->team == ticket->team && ticket->players <= player->players)
		{
			ticket->profile = player->profile;
			return CONTROL_LINK_TICKET_GOOD;
		}
	}
	return CONTROL_LINK_TICKET_NOT_RESERVED;
}

void control_link_sign_ticket(const struct control_link_ticket *ticket, const uint8_t seed[32],
	uint8_t bytes[CONTROL_LINK_TICKET_BYTES])
{
	uint8_t message[sizeof(TICKET_LABEL) - 1 + CONTROL_LINK_TICKET_SIGNED];
	uint8_t secret[64];
	uint8_t public_key[32];
	uint8_t copy[32];

	memset(bytes, 0, CONTROL_LINK_TICKET_BYTES);
	memcpy(bytes, "CMTK", 4);
	bytes[4] = 1;
	bytes[5] = (uint8_t)ticket->players;
	bytes[6] = (uint8_t)(ticket->team < 0 ? CONTROL_LINK_TICKET_NO_TEAM : ticket->team);
	bytes[7] = (uint8_t)ticket->slot;
	ticket_put_u32(bytes + 8, ticket->issued);
	ticket_put_u32(bytes + 12, ticket->expires);
	memcpy(bytes + 16, ticket->match, 16);
	memcpy(bytes + 32, ticket->server, 8);
	memcpy(bytes + 40, ticket->account, 16);
	memcpy(copy, seed, 32);
	crypto_ed25519_key_pair(secret, public_key, copy);
	ticket_key_id(public_key, bytes + 56);
	ticket_message(bytes, message);
	crypto_ed25519_sign(bytes + CONTROL_LINK_TICKET_SIGNED, secret, message, sizeof(message));
	crypto_wipe(secret, sizeof(secret));
}

const char *control_link_ticket_check_name(int check)
{
	switch (check)
	{
	case CONTROL_LINK_TICKET_GOOD: return "good";
	case CONTROL_LINK_TICKET_MALFORMED: return "not a ticket";
	case CONTROL_LINK_TICKET_NOT_SIGNED: return "not signed by the match's key";
	case CONTROL_LINK_TICKET_OTHER_MATCH: return "for another match";
	case CONTROL_LINK_TICKET_OTHER_SERVER: return "for another server";
	case CONTROL_LINK_TICKET_EXPIRED: return "expired";
	case CONTROL_LINK_TICKET_NOT_RESERVED: return "not a place in the match";
	}
	return "unknown";
}

int control_link_parse_poll(const char *payload, size_t length, struct control_link_poll *poll)
{
	int count = control_json_parse(payload, length, json_tokens, CONTROL_JSON_TOKENS);
	int value;

	memset(poll, 0, sizeof(*poll));
	if (count <= 0 || json_tokens[0].type != CONTROL_JSON_OBJECT)
		return 0;
	value = control_json_member(payload, json_tokens, 0, "unlinked");
	if (value >= 0 && !control_json_boolean(payload, &json_tokens[value], &poll->unlinked))
		return 0;
	value = control_json_member(payload, json_tokens, 0, "poll_seconds");
	{
		uint64_t seconds = 5;

		if (value >= 0 && !control_json_number(payload, &json_tokens[value], &seconds))
			return 0;
		poll->poll_seconds = seconds < 1 ? 1 : seconds > 60 ? 60 : (int)seconds;
	}
	value = control_json_member(payload, json_tokens, 0, "commands");
	if (value >= 0)
	{
		int item;
		int at = value + 1;

		if (json_tokens[value].type != CONTROL_JSON_ARRAY || json_tokens[value].size > CONTROL_LINK_COMMANDS)
			return 0;
		for (item = 0; item < json_tokens[value].size; item++)
		{
			struct control_link_command *command = &poll->commands[poll->command_count];
			int id = control_json_member(payload, json_tokens, at, "id");

			if (json_tokens[at].type != CONTROL_JSON_OBJECT || id < 0 ||
				!control_json_number(payload, &json_tokens[id], &command->id) ||
				!member_name(payload, at, "actor", command->actor, sizeof(command->actor)) ||
				!member_text(payload, at, "command", command->command, sizeof(command->command)))
			{
				return 0;
			}
			if (control_json_member(payload, json_tokens, at, "reason") >= 0 &&
				json_tokens[control_json_member(payload, json_tokens, at, "reason")].type == CONTROL_JSON_STRING &&
				!member_text(payload, at, "reason", command->reason, sizeof(command->reason)))
			{
				return 0;
			}
			poll->command_count++;
			at = json_tokens[at].next;
		}
	}
	value = control_json_member(payload, json_tokens, 0, "roles");
	if (value >= 0 && json_tokens[value].type == CONTROL_JSON_OBJECT)
	{
		int version = control_json_member(payload, json_tokens, value, "version");
		int entries = control_json_member(payload, json_tokens, value, "entries");
		int item;
		int at;

		if (version < 0 || entries < 0 || !control_json_number(payload, &json_tokens[version], &poll->roles_version) ||
			json_tokens[entries].type != CONTROL_JSON_ARRAY || json_tokens[entries].size > CONTROL_LINK_ROLE_ENTRIES)
		{
			return 0;
		}
		poll->has_roles = 1;
		at = entries + 1;
		for (item = 0; item < json_tokens[entries].size; item++)
		{
			struct control_link_role *role = &poll->roles[poll->role_count];
			char role_text[16];
			int keys = control_json_member(payload, json_tokens, at, "keys");
			char account_text[40];

			if (json_tokens[at].type != CONTROL_JSON_OBJECT ||
				!member_name(payload, at, "handle", role->handle, sizeof(role->handle)) ||
				!member_text(payload, at, "role", role_text, sizeof(role_text)) ||
				(role->role = control_role_parse(role_text)) < 0)
			{
				return 0;
			}
			/* (an account: 32 hex digits; a site before them sends none) */
			if (control_json_member(payload, json_tokens, at, "account") >= 0)
			{
				char padded[CONTROL_KEY_TEXT + 1];
				uint8_t bytes[CONTROL_KEY_BYTES];

				if (!member_text(payload, at, "account", account_text, sizeof(account_text)) ||
					strlen(account_text) != 32)
				{
					return 0;
				}
				snprintf(padded, sizeof(padded), "%s00000000000000000000000000000000", account_text);
				if (!control_key_parse(padded, bytes))
					return 0;
				memcpy(role->account, bytes, sizeof(role->account));
				role->has_account = 1;
			}
			if (keys >= 0)
			{
				int key;
				int key_at = keys + 1;

				if (json_tokens[keys].type != CONTROL_JSON_ARRAY)
					return 0;
				for (key = 0; key < json_tokens[keys].size; key++)
				{
					char key_text[CONTROL_KEY_TEXT + 2];

					if (!control_json_text(payload, &json_tokens[key_at], key_text, sizeof(key_text)))
						return 0;
					/* (keys past the most an entry keeps are left out) */
					if (role->key_count < CONTROL_LINK_ENTRY_KEYS)
					{
						if (!control_key_parse(key_text, role->keys[role->key_count]))
							return 0;
						role->key_count++;
					}
					key_at = json_tokens[key_at].next;
				}
			}
			poll->role_count++;
			at = json_tokens[at].next;
		}
	}
	parse_poll_extras(payload, poll);
	parse_poll_match(payload, poll);
	parse_poll_donate(payload, poll);
	return 1;
}

/* ---------- the site's role list, kept */

static void roles_cache_mac(const uint8_t secret[CONTROL_LINK_SECRET_BYTES], const char *header, size_t header_length,
	const char *list, size_t list_length, uint8_t mac[32])
{
	crypto_blake2b_ctx context;

	crypto_blake2b_keyed_init(&context, 32, secret, CONTROL_LINK_SECRET_BYTES);
	crypto_blake2b_update(&context, (const uint8_t *)"delta_roles.cache v1\n", 21);
	crypto_blake2b_update(&context, (const uint8_t *)header, header_length);
	crypto_blake2b_update(&context, (const uint8_t *)"\n", 1);
	crypto_blake2b_update(&context, (const uint8_t *)list, list_length);
	crypto_blake2b_final(&context, mac);
}

/* text appended at out + *length, as far as it fits: 1, else 0 */
static int put(char *out, size_t size, size_t *length, const char *text)
{
	size_t more = strlen(text);

	if (*length + more >= size)
		return 0;
	memcpy(out + *length, text, more + 1);
	*length += more;
	return 1;
}

int control_link_roles_cache_text(const struct control_link_poll *poll, int64_t heard,
	const uint8_t secret[CONTROL_LINK_SECRET_BYTES], char *out, size_t size)
{
	static const char comment[] = "# The Chupathingy Dedicated Server's copy of the Chupathingy site's role list "
		"(server/docs/moderation.md),\n# kept so a restart while the site is down keeps its roles for a while. "
		"Written by the server: edited, it is refused.\n";
	char header[96];
	char number[32];
	char mac_text[65];
	uint8_t mac[32];
	size_t length = 0, list_start, header_at;
	int index, key;

	if (!poll->has_roles || size < sizeof(comment) + 200)
		return -1;
	memcpy(out, comment, sizeof(comment));
	length = sizeof(comment) - 1;
	/* (the header's line is written once the MAC is known: room kept) */
	header_at = length;
	memset(out + length, ' ', 160);
	length += 160;
	out[length++] = '\n';
	out[length] = 0;
	list_start = length;
	snprintf(number, sizeof(number), "%llu", (unsigned long long)poll->roles_version);
	if (!put(out, size, &length, "{\"roles\": {\"version\": ") || !put(out, size, &length, number) ||
		!put(out, size, &length, ", \"entries\": ["))
	{
		return -1;
	}
	for (index = 0; index < poll->role_count; index++)
	{
		const struct control_link_role *role = &poll->roles[index];
		char handle[CONTROL_LINK_HANDLE_SIZE * 6 + 3];

		if (control_json_string(role->handle, handle, sizeof(handle)) < 0 ||
			!put(out, size, &length, index ? ", {\"handle\": " : "{\"handle\": ") || !put(out, size, &length, handle) ||
			!put(out, size, &length, ", \"role\": \"") || !put(out, size, &length, control_role_name(role->role)) ||
			!put(out, size, &length, "\", "))
		{
			return -1;
		}
		if (role->has_account)
		{
			char account[CONTROL_KEY_TEXT + 1];
			uint8_t bytes[CONTROL_KEY_BYTES];

			memset(bytes, 0, sizeof(bytes));
			memcpy(bytes, role->account, sizeof(role->account));
			control_key_text(bytes, account);
			account[32] = 0;
			if (!put(out, size, &length, "\"account\": \"") || !put(out, size, &length, account) ||
				!put(out, size, &length, "\", "))
			{
				return -1;
			}
		}
		if (!put(out, size, &length, "\"keys\": ["))
			return -1;
		for (key = 0; key < role->key_count; key++)
		{
			char key_text[CONTROL_KEY_TEXT + 1];

			control_key_text(role->keys[key], key_text);
			if (!put(out, size, &length, key ? ", \"" : "\"") || !put(out, size, &length, key_text) ||
				!put(out, size, &length, "\""))
			{
				return -1;
			}
		}
		if (!put(out, size, &length, "]}"))
			return -1;
	}
	if (!put(out, size, &length, "]}}\n"))
		return -1;
	snprintf(header, sizeof(header), "v1 %lld %llu", (long long)heard, (unsigned long long)poll->roles_version);
	roles_cache_mac(secret, header, strlen(header), out + list_start, length - list_start, mac);
	control_hex_text(mac, sizeof(mac), mac_text);
	/* (the header's line, then the room kept for it closed up) */
	{
		char line[170];
		int line_length = snprintf(line, sizeof(line), "%s %s\n", header, mac_text);

		memcpy(out + header_at, line, (size_t)line_length);
		memmove(out + header_at + line_length, out + list_start, length - list_start + 1);
		length = header_at + (size_t)line_length + (length - list_start);
	}
	return (int)length;
}

int control_link_roles_cache_open(const char *text, size_t length, const uint8_t secret[CONTROL_LINK_SECRET_BYTES],
	struct control_link_poll *poll, int64_t *heard)
{
	const char *line = text;
	const char *end = text + length;
	const char *list;
	char header[96];
	char mac_text[65];
	long long heard_value;
	unsigned long long version;
	uint8_t mac[32], expected[32];
	size_t header_length;
	int consumed = 0;
	int index;

	memset(poll, 0, sizeof(*poll));
	/* (past the comments) */
	while (line < end && *line == '#')
	{
		const char *next = memchr(line, '\n', (size_t)(end - line));

		if (!next)
			return 0;
		line = next + 1;
	}
	list = memchr(line, '\n', (size_t)(end - line));
	if (!list || (size_t)(list - line) >= sizeof(header) + 70)
		return 0;
	if (sscanf(line, "v1 %lld %llu %64s%n", &heard_value, &version, mac_text, &consumed) != 3 ||
		line + consumed != list || strlen(mac_text) != 64 || heard_value <= 0)
	{
		return 0;
	}
	for (index = 0; index < 32; index++)
	{
		int high = hex_digit(mac_text[2 * index]);
		int low = hex_digit(mac_text[2 * index + 1]);

		if (high < 0 || low < 0)
			return 0;
		mac[index] = (uint8_t)(high << 4 | low);
	}
	/* (the header: all but " <mac>") */
	if (consumed < 66 || line[consumed - 65] != ' ')
		return 0;
	header_length = (size_t)consumed - 65;
	list++;
	roles_cache_mac(secret, line, header_length, list, (size_t)(end - list), expected);
	if (crypto_verify32(mac, expected))
		return 0;
	if (!control_link_parse_poll(list, (size_t)(end - list), poll) || !poll->has_roles ||
		poll->roles_version != version || poll->command_count || poll->unlinked)
	{
		memset(poll, 0, sizeof(*poll));
		return 0;
	}
	*heard = (int64_t)heard_value;
	return 1;
}

/* ---------- the shared ban lists, kept */

static void shared_bans_cache_mac(const uint8_t secret[CONTROL_LINK_SECRET_BYTES], const char *header,
	size_t header_length, const char *list, size_t list_length, uint8_t mac[32])
{
	crypto_blake2b_ctx context;

	crypto_blake2b_keyed_init(&context, 32, secret, CONTROL_LINK_SECRET_BYTES);
	crypto_blake2b_update(&context, (const uint8_t *)"shared_bans.cache v1\n", 21);
	crypto_blake2b_update(&context, (const uint8_t *)header, header_length);
	crypto_blake2b_update(&context, (const uint8_t *)"\n", 1);
	crypto_blake2b_update(&context, (const uint8_t *)list, list_length);
	crypto_blake2b_final(&context, mac);
}

int control_link_shared_bans_cache_text(const char *payload, const struct control_link_poll *poll, int64_t heard,
	const uint8_t secret[CONTROL_LINK_SECRET_BYTES], char *out, size_t size)
{
	static const char comment[] = "# The Chupathingy Dedicated Server's copy of the shared ban lists it takes "
		"(server/docs/moderation.md),\n# kept so a restart while the site is down keeps them. Written by the server: "
		"edited, it is refused.\n";
	char header[96], mac_text[65];
	uint8_t mac[32];
	size_t length, list_start, member;
	int line_length;

	if (!poll->has_shared_bans || poll->shared_bans_end <= poll->shared_bans_start)
		return -1;
	member = (size_t)(poll->shared_bans_end - poll->shared_bans_start);
	snprintf(header, sizeof(header), "v1 %lld %llu", (long long)heard, (unsigned long long)poll->shared_bans_version);
	if (sizeof(comment) + strlen(header) + 70 + member + 32 >= size)
		return -1;
	memcpy(out, comment, sizeof(comment));
	length = sizeof(comment) - 1;
	/* (the list first, after room for the header's line, then the line) */
	list_start = length + strlen(header) + 66;
	memcpy(out + list_start, "{\"shared_bans\": ", 16);
	memcpy(out + list_start + 16, payload + poll->shared_bans_start, member);
	memcpy(out + list_start + 16 + member, "}\n", 3);
	shared_bans_cache_mac(secret, header, strlen(header), out + list_start, 16 + member + 2, mac);
	control_hex_text(mac, sizeof(mac), mac_text);
	line_length = snprintf(out + length, size - length, "%s %s", header, mac_text);
	out[length + (size_t)line_length] = '\n';
	length = list_start + 16 + member + 2;
	out[length] = 0;
	return (int)length;
}

int control_link_shared_bans_cache_open(const char *text, size_t length,
	const uint8_t secret[CONTROL_LINK_SECRET_BYTES], struct control_link_poll *poll, int64_t *heard)
{
	const char *line = text;
	const char *end = text + length;
	const char *list;
	char mac_text[65];
	long long heard_value;
	unsigned long long version;
	uint8_t mac[32], expected[32];
	int consumed = 0;
	int index;

	memset(poll, 0, sizeof(*poll));
	while (line < end && *line == '#')
	{
		const char *next = memchr(line, '\n', (size_t)(end - line));

		if (!next)
			return 0;
		line = next + 1;
	}
	list = memchr(line, '\n', (size_t)(end - line));
	if (!list || list - line > 160)
		return 0;
	if (sscanf(line, "v1 %lld %llu %64s%n", &heard_value, &version, mac_text, &consumed) != 3 ||
		line + consumed != list || strlen(mac_text) != 64 || heard_value <= 0 || consumed < 66 ||
		line[consumed - 65] != ' ')
	{
		return 0;
	}
	for (index = 0; index < 32; index++)
	{
		int high = hex_digit(mac_text[2 * index]);
		int low = hex_digit(mac_text[2 * index + 1]);

		if (high < 0 || low < 0)
			return 0;
		mac[index] = (uint8_t)(high << 4 | low);
	}
	list++;
	shared_bans_cache_mac(secret, line, (size_t)consumed - 65, list, (size_t)(end - list), expected);
	if (crypto_verify32(mac, expected))
		return 0;
	if (!control_link_parse_poll(list, (size_t)(end - list), poll) || !poll->has_shared_bans ||
		poll->shared_bans_version != version || poll->command_count || poll->unlinked || poll->has_roles)
	{
		memset(poll, 0, sizeof(*poll));
		return 0;
	}
	*heard = (int64_t)heard_value;
	return 1;
}

int control_link_command_bans(const char *command)
{
	return !strncmp(command, "sv_ban", 6) && (command[6] == 0 || command[6] == ' ' || !strncmp(command + 6, "_account", 8));
}

int control_link_ban_allowed(struct control_link_ban_budget *budget, int64_t now)
{
	if (!budget->started || now < budget->time)
	{
		budget->started = 1;
		budget->left = CONTROL_LINK_BANS_AT_ONCE;
		budget->time = now;
	}
	while (budget->left < CONTROL_LINK_BANS_AT_ONCE && now - budget->time >= CONTROL_LINK_BAN_SECONDS)
	{
		budget->left++;
		budget->time += CONTROL_LINK_BAN_SECONDS;
	}
	if (budget->left == CONTROL_LINK_BANS_AT_ONCE)
		budget->time = now;
	if (budget->left <= 0)
		return 0;
	budget->left--;
	return 1;
}

int control_link_roles_fresh(int64_t heard, int64_t now, int hours)
{
	if (hours < 1)
		hours = 1;
	if (hours > CONTROL_LINK_ROLES_HOURS_MAXIMUM)
		hours = CONTROL_LINK_ROLES_HOURS_MAXIMUM;
	/* (a time to come: a clock set back; not trusted) */
	return heard > 0 && heard <= now + 60 && now - heard < (int64_t)hours * 3600;
}

int control_link_parse_start(const char *answer, size_t length, char *code, size_t code_size, char *token,
	size_t token_size, int *expires)
{
	int count = control_json_parse(answer, length, json_tokens, CONTROL_JSON_TOKENS);
	int value;
	uint64_t seconds = 600;

	if (count <= 0 || json_tokens[0].type != CONTROL_JSON_OBJECT || !member_text(answer, 0, "code", code, code_size) ||
		!member_text(answer, 0, "token", token, token_size) || !code[0] || !token[0])
	{
		return 0;
	}
	value = control_json_member(answer, json_tokens, 0, "expires");
	if (value >= 0 && !control_json_number(answer, &json_tokens[value], &seconds))
		return 0;
	*expires = seconds > 3600 ? 3600 : (int)seconds;
	return 1;
}

int control_link_parse_status(const char *answer, size_t length, char *state, size_t state_size, char *server_id,
	size_t server_id_size, char *owner, size_t owner_size)
{
	int count = control_json_parse(answer, length, json_tokens, CONTROL_JSON_TOKENS);

	server_id[0] = owner[0] = 0;
	if (count <= 0 || json_tokens[0].type != CONTROL_JSON_OBJECT || !member_text(answer, 0, "state", state, state_size))
		return 0;
	if (!strcmp(state, "linked") && (!member_text(answer, 0, "server_id", server_id, server_id_size) || !server_id[0] ||
		strspn(server_id, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != strlen(server_id)))
	{
		return 0;
	}
	if (!member_name(answer, 0, "owner", owner, owner_size))
		owner[0] = 0;
	return 1;
}

int control_link_command_line(const char *command, const char *reason, char *line, size_t size, const char **why)
{
	static const char *const taken[] = { "sv_warn", "sv_kick", "sv_ban", "sv_unban", "sv_map", "sv_mapcycle_next",
		"sv_end_game", "sv_name", "sv_maxplayers", "sv_ban_account", "sv_lock", "sv_unlock" };
	size_t word = strcspn(command, " \t");
	size_t index;
	int known = 0;
	int reasoned;
	size_t length;

	for (index = 0; command[index]; index++)
	{
		unsigned char character = (unsigned char)command[index];

		if (character < 0x20 || character > 0x7E || character == ';')
		{
			*why = "a command is printable ASCII, without ;";
			return 0;
		}
	}
	for (index = 0; index < sizeof(taken) / sizeof(taken[0]); index++)
	{
		if (strlen(taken[index]) == word && !strncmp(command, taken[index], word))
			known = 1;
	}
	if (!known)
	{
		*why = "not a command the site may send";
		return 0;
	}
	reasoned = reason && reason[0] && ((word == 7 && !strncmp(command, "sv_warn", word)) ||
		(word == 7 && !strncmp(command, "sv_kick", word)) || (word == 6 && !strncmp(command, "sv_ban", word)) ||
		(word == 14 && !strncmp(command, "sv_ban_account", word)));
	length = (size_t)snprintf(line, size, "%s", command);
	if (length >= size)
	{
		*why = "the command is too long";
		return 0;
	}
	if (reasoned)
	{
		/* the reason, the line's last word, in quotes */
		if (length + 3 >= size)
		{
			*why = "the command is too long";
			return 0;
		}
		line[length++] = ' ';
		line[length++] = '"';
		for (; *reason; reason++)
		{
			unsigned char character = (unsigned char)*reason;

			if (character < 0x20 || character > 0x7E)
			{
				*why = "a reason is printable ASCII";
				return 0;
			}
			if (length + 4 >= size)
			{
				*why = "the command is too long";
				return 0;
			}
			if (character == '"' || character == '\\')
				line[length++] = '\\';
			line[length++] = (char)character;
		}
		line[length++] = '"';
		line[length] = 0;
	}
	return 1;
}

/* ---------- sv_link_status */

/* text as a JSON string, or null if it is empty or does not fit (out has
size bytes) */
static void json_string_or_null(const char *text, char *out, size_t size)
{
	if (!text || !text[0] || control_json_string(text, out, size) < 0)
		snprintf(out, size, "null");
}

int control_link_page(const char *site, const char *code, char *out, size_t size)
{
	int length;

	if (!site)
		site = "";
	if (control_link_donate_url_matches(site, "chupathingy.org") ||
		control_link_donate_url_matches(site, "halo.milenko.org"))
	{
		length = code && code[0] ? snprintf(out, size, "https://chupathingy.org/account/servers/add?code=%s", code) :
			snprintf(out, size, "https://chupathingy.org/account/servers/add");
	}
	else
	{
		length = code && code[0] ? snprintf(out, size, "%s/servers/link?code=%s", site, code) :
			snprintf(out, size, "%s/servers/link", site);
	}
	return length < 0 || (size_t)length >= size ? -1 : length;
}

int control_link_busy_seconds(int status, const char *error)
{
	const char *at;
	long seconds;

	if (status != 429)
		return 0;
	at = error ? strstr(error, "Retry-After: ") : NULL;
	seconds = at ? strtol(at + 13, NULL, 10) : 0;
	if (seconds <= 0)
		return CONTROL_LINK_BUSY_SECONDS;
	return seconds > CONTROL_LINK_BUSY_MOST ? CONTROL_LINK_BUSY_MOST : (int)seconds;
}

int control_link_status_json(const struct control_link_status *status, char *out, size_t size)
{
	char page_url[600], page[1600];
	char site[1600], server_id[6 * CONTROL_LINK_SERVER_ID_SIZE + 8], owner[6 * CONTROL_LINK_HANDLE_SIZE + 8],
		code[6 * CONTROL_LINK_CODE_SIZE + 8], problem[1000], badge_tier[64], badge_label[6 * 32 + 8];
	int length;

	json_string_or_null(status->site, site, sizeof(site));
	json_string_or_null(status->server_id, server_id, sizeof(server_id));
	json_string_or_null(status->owner, owner, sizeof(owner));
	json_string_or_null(status->code, code, sizeof(code));
	json_string_or_null(status->problem, problem, sizeof(problem));
	json_string_or_null(status->badge_tier, badge_tier, sizeof(badge_tier));
	json_string_or_null(status->badge_label, badge_label, sizeof(badge_label));
	/* (the page to open, the code in it: only while there is a code) */
	if (status->code && status->code[0] &&
		control_link_page(status->site, status->code, page_url, sizeof(page_url)) > 0)
		json_string_or_null(page_url, page, sizeof(page));
	else
		snprintf(page, sizeof(page), "null");
	length = snprintf(out, size, "{\"state\": \"%s\", \"enabled\": %s, \"site\": %s, \"page\": %s, "
		"\"server_id\": %s, \"owner\": %s, \"code\": %s, \"heard_seconds_ago\": %lld, \"role_cap\": \"%s\", \"problem\": %s, "
		"\"roles\": {\"state\": \"%s\", \"accounts\": %d, \"version\": %llu, \"expire_hours\": %d}, "
		"\"badge\": {\"state\": \"%s\", \"tier\": %s, \"label\": %s, \"expires\": %llu}}", status->state,
		status->enabled ? "true" : "false", site, page, server_id, owner, code, status->heard_seconds_ago, status->role_cap,
		problem, status->roles_state, status->role_accounts, status->roles_version, status->roles_hours,
		status->badge_state ? status->badge_state : "off", badge_tier, badge_label, status->badge_expires);
	return length < 0 || (size_t)length >= size ? -1 : length;
}

/* ---------- the site's address */

int control_link_url_allowed(const char *url)
{
	static const char *const local_hosts[] = { "http://127.0.0.1", "http://localhost", "http://[::1]" };
	size_t index;

	if (!url)
		return 0;
	if (!strncmp(url, "https://", 8))
		return url[8] && url[8] != '/' && url[8] != ':';
	for (index = 0; index < sizeof(local_hosts) / sizeof(local_hosts[0]); index++)
	{
		size_t length = strlen(local_hosts[index]);
		const char *rest = url + length;

		if (strncmp(url, local_hosts[index], length))
			continue;
		/* (not http://127.0.0.1.example.org, nor http://localhost@elsewhere) */
		if (*rest == ':')
		{
			const char *digits = ++rest;

			while (*rest >= '0' && *rest <= '9')
				rest++;
			if (rest == digits || rest - digits > 5)
				return 0;
		}
		return !*rest || *rest == '/';
	}
	return 0;
}

/* ---------- matchmaking's admission rules (port/linux/host/server_match_rules.h) */

int control_link_match_ticket_wait(int playing, int full, int refused)
{
	int wait = playing ? CONTROL_LINK_MATCH_PLAYING_WAIT : CONTROL_LINK_MATCH_TICKET_WAIT;

	if (full && wait > CONTROL_LINK_MATCH_FULL_WAIT)
		wait = CONTROL_LINK_MATCH_FULL_WAIT;
	if (refused && wait > CONTROL_LINK_MATCH_REFUSED_WAIT)
		wait = CONTROL_LINK_MATCH_REFUSED_WAIT;
	return wait;
}

int control_link_match_crowded(int maximum_players, int players, int unticketed_players, int open_places)
{
	return players >= maximum_players && unticketed_players > open_places;
}

int control_link_match_full(int maximum_players, int players, int open_places)
{
	return players >= maximum_players && open_places > 0;
}

int control_link_match_identity_wait(int refused)
{
	return refused ? CONTROL_LINK_MATCH_REFUSED_IDENTITY_WAIT : CONTROL_LINK_MATCH_IDENTITY_WAIT;
}

int control_link_match_pending(int slot_taken, int verified, int same_account, unsigned int waited, int refused)
{
	if (slot_taken)
		return CONTROL_LINK_MATCH_PENDING_SLOT_TAKEN;
	if (verified)
		return same_account ? CONTROL_LINK_MATCH_PENDING_ADMIT : CONTROL_LINK_MATCH_PENDING_OTHER_ACCOUNT;
	if (waited >= (unsigned int)control_link_match_identity_wait(refused))
		return CONTROL_LINK_MATCH_PENDING_NOT_VERIFIED;
	return CONTROL_LINK_MATCH_PENDING_WAIT;
}

void control_link_match_note_room(struct control_link_match_room *room, int full, int crowded, unsigned int now,
	const int *open, int slot_count)
{
	unsigned int spell;
	int slot;

	if (!full || crowded)
	{
		room->last = 0;
		return;
	}
	/* (the first full frame starts the spell; each later one adds the time
	since the last) */
	spell = room->last ? now - room->last : 0;
	room->last = now ? now : 1;
	if (spell > 1000)
		spell = 1000;
	for (slot = 0; slot < slot_count && slot < CONTROL_LINK_MATCH_ROOM_SLOTS; slot++)
	{
		if (open[slot])
			room->held[slot] += spell;
	}
}

int control_link_match_kept_out(const struct control_link_match_room *room, int slot)
{
	return slot >= 0 && slot < CONTROL_LINK_MATCH_ROOM_SLOTS && room->held[slot] >= CONTROL_LINK_MATCH_KEPT_OUT;
}

int control_link_match_no_show(int arrived, int waited_whole, int kept_out)
{
	return !arrived && waited_whole && !kept_out;
}

int control_link_match_grows(int open, int same_setup, int kept, int taken_count, int new_count, int new_players,
	int maximum_players)
{
	return open && same_setup && kept == taken_count && new_count > taken_count &&
		new_count <= CONTROL_LINK_MATCH_ROOM_SLOTS && new_players <= maximum_players;
}
