/*
IDENTITY.C

Delta's device identity, stage A (identity.h; docs/delta/link.md, "Device
identity"). No SDL and no game: the certificates, the signed messages, the
requests' text and the schedule. browser.c's thread holds the files and
does the asking.
*/

#include "identity.h"
#include "halo_console_features.h"

/* (consoles leave it out until their own endpoints come) */
#ifndef HALO_CONSOLE_NO_DELTA_IDENTITY

#include "../game/content_sha256.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"

#include <stdio.h>
#include <string.h>
#include "../game/content_bytes.h"

static const char issuer_label[] = "chupathingy identity issuer v1\n";
static const char device_label[] = "chupathingy device cert v1\n";
static const char revoked_label[] = "chupathingy device revocations v1\n";
static const char device_id_label[] = "chupathingy device id\n";
static const char enroll_label[] = "chupathingy legacy enroll v1\n";
static const char refresh_label[] = "chupathingy device refresh v1\n";
static const char token_label[] = "chupathingy device token v1\n";
static const char proof_label[] = "delta identity proof v1\n";
static const char start_label[] = "chupathingy device start v1\n";
static const char confirm_label[] = "chupathingy device confirm v1\n";
static const char signout_label[] = "chupathingy device signout v1\n";
static const char code_label[] = "chupathingy device code v1\n";
static const char nameplate_label[] = "chupathingy nameplate v1\n";
static const char grant_label[] = "chupathingy grant v1\n";
/* (a code's characters: no 0, 1, I, L or O, as a console's Link Profile code) */
static const char code_alphabet[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";

/* ---------- SHA-256, for the IDs (the game's one: content_sha256.c) */

void identity_sha256(const void *data, int size, unsigned char *digest)
{
	content_sha256(data, size > 0 ? (size_t)size : 0, digest);
}

/* ---------- keys and signatures */

void identity_public(const unsigned char *seed, unsigned char *public_key)
{
	unsigned char copy[IDENTITY_SEED_SIZE];
	unsigned char secret_key[64];

	/* (the key pair's making wipes the seed it is given) */
	memcpy(copy, seed, sizeof(copy));
	crypto_ed25519_key_pair(secret_key, public_key, copy);
	crypto_wipe(secret_key, sizeof(secret_key));
}

void identity_sign(const unsigned char *seed, const void *message, int size, unsigned char *signature)
{
	unsigned char secret_key[64];

	/* (Monocypher's secret key: the seed, then the public key) */
	memcpy(secret_key, seed, IDENTITY_SEED_SIZE);
	identity_public(seed, secret_key + IDENTITY_SEED_SIZE);
	crypto_ed25519_sign(signature, secret_key, (const unsigned char *)message, (size_t)size);
	crypto_wipe(secret_key, sizeof(secret_key));
}

/* a key of small order: anyone can sign for it */
static int small_order(const unsigned char *public_key)
{
	static const unsigned char zero[32];
	static const unsigned char scalar[32] = { 1 };
	unsigned char x25519_public[32], product[32];

	crypto_eddsa_to_x25519(x25519_public, public_key);
	crypto_x25519(product, scalar, x25519_public);
	return !memcmp(product, zero, sizeof(zero));
}

int identity_verify(const unsigned char *public_key, const void *message, int size, const unsigned char *signature)
{
	/* (Monocypher's check turns away an S past the group's order) */
	return !small_order(public_key) &&
		crypto_ed25519_check(signature, public_key, (const unsigned char *)message, (size_t)size) == 0;
}

static void labeled_hash(const char *label, const unsigned char *data, int size, unsigned char *digest)
{
	unsigned char buffer[64 + IDENTITY_KEY_SIZE];
	int length = (int)strlen(label);

	memcpy(buffer, label, (size_t)length);
	memcpy(buffer + length, data, (size_t)size);
	identity_sha256(buffer, length + size, digest);
}

void identity_device_id(const unsigned char *public_key, unsigned char *id)
{
	unsigned char digest[32];

	labeled_hash(device_id_label, public_key, IDENTITY_KEY_SIZE, digest);
	memcpy(id, digest, IDENTITY_ID_SIZE);
}

void identity_key_id(const unsigned char *public_key, unsigned char *id)
{
	unsigned char digest[32];

	identity_sha256(public_key, IDENTITY_KEY_SIZE, digest);
	memcpy(id, digest, IDENTITY_KEY_ID_SIZE);
}

/* (a body's signature, over its label and the body) */
static int signed_by(const unsigned char *public_key, const char *label, const unsigned char *body, int size,
	const unsigned char *signature)
{
	unsigned char message[64 + IDENTITY_REVOKED_HEADER + 16 * IDENTITY_REVOKED_MOST];
	int length = (int)strlen(label);

	if (size < 0 || length + size > (int)sizeof(message))
		return 0;
	memcpy(message, label, (size_t)length);
	memcpy(message + length, body, (size_t)size);
	return identity_verify(public_key, message, length + size, signature);
}

/* ---------- the certificates and the list */

static int all_zero(const unsigned char *bytes, int size)
{
	int index;

	for (index = 0; index < size; index++)
	{
		if (bytes[index])
			return 0;
	}
	return 1;
}

static int in_date(unsigned long from, unsigned long until, unsigned long now)
{
	if (now + IDENTITY_GRACE < from)
		return IDENTITY_NOT_YET;
	if (now >= until + IDENTITY_GRACE)
		return IDENTITY_EXPIRED;
	return IDENTITY_OK;
}

int identity_parse_issuer(const unsigned char *data, int size, struct identity_issuer *issuer)
{
	if (!data || size != IDENTITY_ISSUER_SIZE || memcmp(data, "CISS", 4) || data[4] != 1 || data[5] || data[6] ||
		data[7])
	{
		return 0;
	}
	issuer->valid_from = content_u32le(data + 8);
	issuer->valid_until = content_u32le(data + 12);
	if (issuer->valid_from >= issuer->valid_until)
		return 0;
	memcpy(issuer->public_key, data + 16, IDENTITY_KEY_SIZE);
	identity_key_id(issuer->public_key, issuer->key_id);
	return 1;
}

int identity_check_issuer(const unsigned char *data, int size, const unsigned char (*roots)[IDENTITY_KEY_SIZE],
	int root_count, unsigned long now, struct identity_issuer *issuer)
{
	int index, signed_ok = 0;

	if (!identity_parse_issuer(data, size, issuer))
		return IDENTITY_MALFORMED;
	for (index = 0; index < root_count && !signed_ok; index++)
	{
		signed_ok = !all_zero(roots[index], IDENTITY_KEY_SIZE) &&
			signed_by(roots[index], issuer_label, data, 48, data + 48);
	}
	if (!signed_ok)
		return IDENTITY_NOT_ROOT_SIGNED;
	if (small_order(issuer->public_key))
		return IDENTITY_WEAK_KEY;
	return in_date(issuer->valid_from, issuer->valid_until, now);
}

int identity_issuer_signed_by(const unsigned char *data, int size, const unsigned char *root)
{
	struct identity_issuer issuer;

	return identity_parse_issuer(data, size, &issuer) && !all_zero(root, IDENTITY_KEY_SIZE) &&
		signed_by(root, issuer_label, data, 48, data + 48);
}

int identity_key_weak(const unsigned char *public_key)
{
	return small_order(public_key);
}

int identity_parse_device(const unsigned char *data, int size, struct identity_device *device)
{
	int length, index;

	if (!data || size < IDENTITY_DEVICE_HEADER + IDENTITY_SIGNATURE_SIZE || memcmp(data, "CDEV", 4) || data[4] != 1)
		return 0;
	length = data[6];
	if ((length && (length < 3 || length > IDENTITY_HANDLE_MOST)) ||
		size != IDENTITY_DEVICE_HEADER + length + IDENTITY_SIGNATURE_SIZE)
	{
		return 0;
	}
	for (index = 0; index < length; index++)
	{
		int c = data[IDENTITY_DEVICE_HEADER + index];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
			return 0;
		device->handle[index] = (char)c;
	}
	device->handle[length] = 0;
	device->platform = data[5];
	device->flags = data[7];
	device->issued = content_u32le(data + 8);
	device->expires = content_u32le(data + 12);
	if (device->issued >= device->expires)
		return 0;
	memcpy(device->serial, data + 16, 8);
	memcpy(device->issuer, data + 24, IDENTITY_KEY_ID_SIZE);
	memcpy(device->account, data + 32, IDENTITY_ID_SIZE);
	memcpy(device->public_key, data + 48, IDENTITY_KEY_SIZE);
	identity_device_id(device->public_key, device->device_id);
	device->capabilities = content_u32le(data + 80);
	device->body_size = IDENTITY_DEVICE_HEADER + length;
	return 1;
}

int identity_check_device(const unsigned char *data, int size, const struct identity_issuer *issuer,
	unsigned long now, struct identity_device *device)
{
	if (!identity_parse_device(data, size, device))
		return IDENTITY_MALFORMED;
	if (!issuer || memcmp(device->issuer, issuer->key_id, IDENTITY_KEY_ID_SIZE))
		return IDENTITY_OTHER_ISSUER;
	if (!signed_by(issuer->public_key, device_label, data, device->body_size, data + device->body_size))
		return IDENTITY_NOT_ISSUER_SIGNED;
	if (device->issued < issuer->valid_from || device->issued > issuer->valid_until)
		return IDENTITY_OUTSIDE_ISSUER;
	if (small_order(device->public_key))
		return IDENTITY_WEAK_KEY;
	return in_date(device->issued, device->expires, now);
}

int identity_parse_nameplate(const unsigned char *data, int size, struct identity_nameplate *nameplate)
{
	if (!data || size != IDENTITY_NAMEPLATE_SIZE || memcmp(data, "CPLT", 4) || data[4] != 1 || data[7])
		return 0;
	nameplate->title = data[5];
	nameplate->plate = data[6];
	nameplate->issued = content_u32le(data + 8);
	nameplate->expires = content_u32le(data + 12);
	if (nameplate->issued >= nameplate->expires)
		return 0;
	memcpy(nameplate->issuer, data + 16, IDENTITY_KEY_ID_SIZE);
	memcpy(nameplate->account, data + 24, IDENTITY_ID_SIZE);
	return 1;
}

int identity_check_nameplate(const unsigned char *data, int size, const struct identity_issuer *issuer,
	unsigned long now, struct identity_nameplate *nameplate)
{
	if (!identity_parse_nameplate(data, size, nameplate))
		return IDENTITY_MALFORMED;
	if (!issuer || memcmp(nameplate->issuer, issuer->key_id, IDENTITY_KEY_ID_SIZE))
		return IDENTITY_OTHER_ISSUER;
	if (!signed_by(issuer->public_key, nameplate_label, data, IDENTITY_NAMEPLATE_HEADER, data + IDENTITY_NAMEPLATE_HEADER))
		return IDENTITY_NOT_ISSUER_SIGNED;
	if (nameplate->issued < issuer->valid_from || nameplate->issued > issuer->valid_until)
		return IDENTITY_OUTSIDE_ISSUER;
	return in_date(nameplate->issued, nameplate->expires, now);
}

int identity_parse_grant(const unsigned char *data, int size, struct identity_grant *grant)
{
	if (!data || size != IDENTITY_GRANT_SIZE || memcmp(data, "CGRT", 4) || data[4] != 1 || data[6] || data[7])
		return 0;
	grant->title = data[5];
	grant->issued = content_u32le(data + 8);
	grant->expires = content_u32le(data + 12);
	if (grant->issued >= grant->expires)
		return 0;
	memcpy(grant->issuer, data + 16, IDENTITY_KEY_ID_SIZE);
	memcpy(grant->account, data + 24, IDENTITY_ID_SIZE);
	grant->unlocks = content_u32le(data + 40);
	grant->roles = content_u32le(data + 44);
	return 1;
}

int identity_check_grant(const unsigned char *data, int size, const struct identity_issuer *issuer,
	unsigned long now, struct identity_grant *grant)
{
	if (!identity_parse_grant(data, size, grant))
		return IDENTITY_MALFORMED;
	if (!issuer || memcmp(grant->issuer, issuer->key_id, IDENTITY_KEY_ID_SIZE))
		return IDENTITY_OTHER_ISSUER;
	if (!signed_by(issuer->public_key, grant_label, data, IDENTITY_GRANT_HEADER, data + IDENTITY_GRANT_HEADER))
		return IDENTITY_NOT_ISSUER_SIGNED;
	if (grant->issued < issuer->valid_from || grant->issued > issuer->valid_until)
		return IDENTITY_OUTSIDE_ISSUER;
	return in_date(grant->issued, grant->expires, now);
}

int identity_check_account_grant(const unsigned char *grant_data, const unsigned char *issuer_data,
	const unsigned char (*roots)[IDENTITY_KEY_SIZE], int root_count, unsigned long now, int title,
	const unsigned char *account, struct identity_grant *grant)
{
	struct identity_issuer issuer;
	int result;

	if (!grant_data || !issuer_data || !account)
		return IDENTITY_MALFORMED;
	result = identity_check_issuer(issuer_data, IDENTITY_ISSUER_SIZE, roots, root_count, now, &issuer);
	if (result != IDENTITY_OK)
		return result;
	result = identity_check_grant(grant_data, IDENTITY_GRANT_SIZE, &issuer, now, grant);
	if (result != IDENTITY_OK)
		return result;
	if (grant->title != title || memcmp(grant->account, account, IDENTITY_ID_SIZE))
		return IDENTITY_NOT_MINE;
	return IDENTITY_OK;
}

int identity_parse_revoked(const unsigned char *data, int size, struct identity_revoked *revoked)
{
	int count, index;

	if (!data || size < IDENTITY_REVOKED_HEADER + IDENTITY_SIGNATURE_SIZE || memcmp(data, "CREV", 4) ||
		data[4] != 1 || data[5] || data[6] || data[7] || data[30] || data[31])
	{
		return 0;
	}
	count = (int)content_u16le(data + 28);
	if (count > IDENTITY_REVOKED_MOST || size != IDENTITY_REVOKED_HEADER + 16 * count + IDENTITY_SIGNATURE_SIZE)
		return 0;
	/* (sorted, no repeats: what identity_is_revoked's search needs) */
	for (index = 1; index < count; index++)
	{
		if (memcmp(data + IDENTITY_REVOKED_HEADER + 16 * (index - 1), data + IDENTITY_REVOKED_HEADER + 16 * index,
			16) >= 0)
		{
			return 0;
		}
	}
	revoked->serial = content_u32le(data + 8);
	revoked->issued = content_u32le(data + 12);
	revoked->next_update = content_u32le(data + 16);
	memcpy(revoked->issuer, data + 20, IDENTITY_KEY_ID_SIZE);
	revoked->count = count;
	revoked->ids = data + IDENTITY_REVOKED_HEADER;
	revoked->body_size = IDENTITY_REVOKED_HEADER + 16 * count;
	return 1;
}

int identity_revoked_issuer_usable(int issuer_check, int saved)
{
	return issuer_check == IDENTITY_OK || (issuer_check == IDENTITY_EXPIRED && saved);
}

int identity_check_revoked(const unsigned char *data, int size, const struct identity_issuer *issuer,
	struct identity_revoked *revoked)
{
	if (!identity_parse_revoked(data, size, revoked))
		return IDENTITY_MALFORMED;
	if (!issuer || memcmp(revoked->issuer, issuer->key_id, IDENTITY_KEY_ID_SIZE))
		return IDENTITY_OTHER_ISSUER;
	if (!signed_by(issuer->public_key, revoked_label, data, revoked->body_size, data + revoked->body_size))
		return IDENTITY_NOT_ISSUER_SIGNED;
	return IDENTITY_OK;
}

int identity_is_revoked(const struct identity_revoked *revoked, const unsigned char *device_id)
{
	int low = 0, high = revoked ? revoked->count - 1 : -1;

	while (low <= high)
	{
		int middle = (low + high) / 2;
		int order = memcmp(revoked->ids + 16 * middle, device_id, 16);

		if (!order)
			return 1;
		if (order < 0)
			low = middle + 1;
		else
			high = middle - 1;
	}
	return 0;
}

int identity_accept(const unsigned char *certificate, int certificate_size, const unsigned char *issuer_data,
	int issuer_size, const unsigned char (*roots)[IDENTITY_KEY_SIZE], int root_count,
	const unsigned char *own_key, unsigned long now, struct identity_device *device)
{
	struct identity_issuer issuer;
	int index, any_root = 0, result;

	for (index = 0; index < root_count; index++)
		any_root |= !all_zero(roots[index], IDENTITY_KEY_SIZE);
	if (any_root)
	{
		result = identity_check_issuer(issuer_data, issuer_size, roots, root_count, now, &issuer);
		if (result != IDENTITY_OK)
			return result;
	}
	else if (!identity_parse_issuer(issuer_data, issuer_size, &issuer))
	{
		return IDENTITY_MALFORMED;
	}
	result = identity_check_device(certificate, certificate_size, &issuer, now, device);
	if (result != IDENTITY_OK)
		return result;
	if (memcmp(device->public_key, own_key, IDENTITY_KEY_SIZE))
		return IDENTITY_NOT_MINE;
	return IDENTITY_OK;
}

/* ---------- what a device signs */

void identity_wipe(void *data, int size)
{
	if (data && size > 0)
		crypto_wipe(data, (size_t)size);
}

static int audience_ok(const char *audience)
{
	int length = audience ? (int)strlen(audience) : 0, index;

	if (length < 1 || length > IDENTITY_AUDIENCE_MOST)
		return 0;
	for (index = 0; index < length; index++)
	{
		char c = audience[index];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-'))
			return 0;
	}
	return 1;
}

int identity_audience(const char *url, char *audience, int size)
{
	const char *start = url ? strstr(url, "://") : NULL;
	int length = 0;

	if (size <= 0)
		return 0;
	audience[0] = 0;
	if (!start)
		return 0;
	for (start += 3; start[length] && !strchr(":/?#", start[length]); length++)
	{
		if (length >= size - 1)
			return audience[0] = 0, 0;
		audience[length] = (char)(start[length] >= 'A' && start[length] <= 'Z' ? start[length] - 'A' + 'a' :
			start[length]);
	}
	audience[length] = 0;
	if (!audience_ok(audience))
		return audience[0] = 0, 0;
	return length;
}

/* label, audience (its length, then it), then up to three fields */
static int message(const char *label, const char *audience, const unsigned char *a, int a_size,
	const unsigned char *b, int b_size, const unsigned char *c, int c_size, unsigned char *out)
{
	int length = (int)strlen(label), audience_length;

	if (!audience_ok(audience))
		return -1;
	audience_length = (int)strlen(audience);
	memcpy(out, label, (size_t)length);
	out[length++] = (unsigned char)audience_length;
	memcpy(out + length, audience, (size_t)audience_length);
	length += audience_length;
	memcpy(out + length, a, (size_t)a_size);
	memcpy(out + length + a_size, b, (size_t)b_size);
	if (c_size)
		memcpy(out + length + a_size + b_size, c, (size_t)c_size);
	return length + a_size + b_size + c_size;
}

int identity_enroll_message(const char *audience, const unsigned char *nonce, const unsigned char *copy_id,
	const unsigned char *public_key, unsigned char *out)
{
	return message(enroll_label, audience, nonce, IDENTITY_NONCE_SIZE, copy_id, IDENTITY_ID_SIZE, public_key,
		IDENTITY_KEY_SIZE, out);
}

int identity_refresh_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	unsigned char *out)
{
	return message(refresh_label, audience, nonce, IDENTITY_NONCE_SIZE, device_id, IDENTITY_ID_SIZE, NULL, 0, out);
}

int identity_token_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	unsigned char *out)
{
	return message(token_label, audience, nonce, IDENTITY_NONCE_SIZE, device_id, IDENTITY_ID_SIZE, NULL, 0, out);
}

int identity_start_message(const char *audience, const unsigned char *nonce, const unsigned char *public_key,
	unsigned char *out)
{
	return message(start_label, audience, nonce, IDENTITY_NONCE_SIZE, public_key, IDENTITY_KEY_SIZE, NULL, 0, out);
}

int identity_confirm_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	int accept, const char *handle, unsigned char *out)
{
	unsigned char tail[2 + IDENTITY_HANDLE_MOST];
	int length = handle ? (int)strlen(handle) : 0;

	if (length > IDENTITY_HANDLE_MOST)
		return -1;
	tail[0] = (unsigned char)(accept ? 1 : 0);
	tail[1] = (unsigned char)length;
	if (length)
		memcpy(tail + 2, handle, (size_t)length);
	return message(confirm_label, audience, nonce, IDENTITY_NONCE_SIZE, device_id, IDENTITY_ID_SIZE, tail,
		2 + length, out);
}

int identity_signout_message(const char *audience, const unsigned char *nonce, const unsigned char *device_id,
	unsigned char *out)
{
	return message(signout_label, audience, nonce, IDENTITY_NONCE_SIZE, device_id, IDENTITY_ID_SIZE, NULL, 0, out);
}

void identity_device_code(const unsigned char *public_key, const unsigned char *code_nonce, char *code)
{
	unsigned char data[sizeof(code_label) - 1 + IDENTITY_KEY_SIZE + IDENTITY_NONCE_SIZE], digest[32];
	int index, at = 0;

	memcpy(data, code_label, sizeof(code_label) - 1);
	memcpy(data + sizeof(code_label) - 1, public_key, IDENTITY_KEY_SIZE);
	memcpy(data + sizeof(code_label) - 1 + IDENTITY_KEY_SIZE, code_nonce, IDENTITY_NONCE_SIZE);
	identity_sha256(data, (int)sizeof(data), digest);
	for (index = 0; index < IDENTITY_CODE_LENGTH; index++)
	{
		if (index == IDENTITY_CODE_LENGTH / 2)
			code[at++] = '-';
		code[at++] = code_alphabet[digest[index] % (sizeof(code_alphabet) - 1)];
	}
	code[at] = 0;
}

int identity_approval_code(const char *typed, char *code)
{
	int length = 0;

	for (; typed && *typed; typed++)
	{
		char c = *typed >= 'a' && *typed <= 'z' ? (char)(*typed - 'a' + 'A') : *typed;

		if (c == '-' || c == ' ')
			continue;
		if (!c || !strchr(code_alphabet, c) || length == IDENTITY_CODE_LENGTH)
			return code[0] = 0, 0;
		code[length++] = c;
	}
	code[length] = 0;
	return length == 6 || length == IDENTITY_CODE_LENGTH || (code[0] = 0, 0);
}

/* ---------- text */

void identity_hex(const unsigned char *bytes, int size, char *text)
{
	static const char digits[] = "0123456789abcdef";
	int index;

	for (index = 0; index < size; index++)
	{
		text[index * 2] = digits[bytes[index] >> 4];
		text[index * 2 + 1] = digits[bytes[index] & 15];
	}
	text[size * 2] = 0;
}

static int hex_value(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

int identity_unhex(const char *text, int length, unsigned char *bytes, int size)
{
	int index;

	if (!text || length != 2 * size)
		return 0;
	for (index = 0; index < size; index++)
	{
		int high = hex_value((unsigned char)text[index * 2]), low = hex_value((unsigned char)text[index * 2 + 1]);

		if (high < 0 || low < 0)
			return 0;
		bytes[index] = (unsigned char)(high << 4 | low);
	}
	return 1;
}

static const char *skip_space(const char *at)
{
	while (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n')
		at++;
	return at;
}

/* past a JSON string starting at its quote (NULL if it does not end) */
static const char *skip_string(const char *at)
{
	for (at++; *at && *at != '"'; at++)
	{
		if (*at == '\\' && at[1])
			at++;
	}
	return *at ? at + 1 : NULL;
}

/* to the comma or bracket after a JSON value (NULL if it is cut off) */
static const char *skip_value(const char *at)
{
	int depth = 0;

	for (;;)
	{
		if (!*at)
			return NULL;
		if (*at == '"')
		{
			at = skip_string(at);
			if (!at)
				return NULL;
			continue;
		}
		if (!depth && (*at == ',' || *at == '}' || *at == ']'))
			return at;
		if (*at == '{' || *at == '[')
			depth++;
		else if (*at == '}' || *at == ']')
			depth--;
		at++;
	}
}

int identity_json_member(const char *json, const char *name, char *out, int size)
{
	const char *at = json ? skip_space(json) : NULL;
	int name_length = (int)strlen(name);

	if (!at || *at != '{' || size <= 0)
		return -1;
	at = skip_space(at + 1);
	while (*at == '"')
	{
		const char *key = at + 1, *end = skip_string(at), *value, *value_end;

		if (!end)
			return -1;
		at = skip_space(end);
		if (*at != ':')
			return -1;
		value = skip_space(at + 1);
		value_end = skip_value(value);
		if (!value_end)
			return -1;
		if (end - 1 - key == name_length && !memcmp(key, name, (size_t)name_length))
		{
			int length;

			if (*value == '"')
			{
				value++;
				length = (int)(value_end - value) - 1;
				while (length > 0 && value[length] != '"')
					length--;
			}
			else
			{
				length = (int)(value_end - value);
				while (length > 0 && (value[length - 1] == ' ' || value[length - 1] == '\n' ||
					value[length - 1] == '\r' || value[length - 1] == '\t'))
				{
					length--;
				}
			}
			if (length > size - 1)
				length = size - 1;
			memcpy(out, value, (size_t)length);
			out[length] = 0;
			return length;
		}
		at = skip_space(value_end);
		if (*at != ',')
			return -1;
		at = skip_space(at + 1);
	}
	return -1;
}

int identity_json_true(const char *json, const char *name)
{
	char value[8];

	return identity_json_member(json, name, value, sizeof(value)) == 4 && !strcmp(value, "true");
}

/* (a JSON string's characters: printable ASCII, no quote or backslash) */
static void clean_text(char *out, int size, const char *text)
{
	int used = 0;

	for (; text && *text && used < size - 1; text++)
	{
		if (*text >= ' ' && *text <= '~' && *text != '"' && *text != '\\')
			out[used++] = *text;
	}
	out[used] = 0;
}

int identity_enroll_body(char *out, int size, const char *player_key_hex, const unsigned char *public_key,
	const char *nonce_hex, const unsigned char *signature, const char *platform, const char *build)
{
	char key_text[2 * IDENTITY_KEY_SIZE + 1], signature_text[2 * IDENTITY_SIGNATURE_SIZE + 1];
	char platform_text[24], build_text[48], client_text[48];
	int length;

	identity_hex(public_key, IDENTITY_KEY_SIZE, key_text);
	identity_hex(signature, IDENTITY_SIGNATURE_SIZE, signature_text);
	clean_text(platform_text, sizeof(platform_text), platform);
	clean_text(build_text, sizeof(build_text), build);
	clean_text(client_text, sizeof(client_text), IDENTITY_CLIENT_ID);
	length = snprintf(out, (size_t)size, "{\"key\": \"%s\", \"device_key\": \"%s\", \"nonce\": \"%s\", "
		"\"signature\": \"%s\", \"platform\": \"%s\", \"build\": \"%s\", \"client_id\": \"%s\"}", player_key_hex,
		key_text, nonce_hex, signature_text, platform_text, build_text, client_text);
	return length < 0 || length >= size ? -1 : length;
}

int identity_signed_body(char *out, int size, const unsigned char *device_id, const char *nonce_hex,
	const unsigned char *signature)
{
	char id_text[2 * IDENTITY_ID_SIZE + 1], signature_text[2 * IDENTITY_SIGNATURE_SIZE + 1];
	int length;

	identity_hex(device_id, IDENTITY_ID_SIZE, id_text);
	identity_hex(signature, IDENTITY_SIGNATURE_SIZE, signature_text);
	length = snprintf(out, (size_t)size, "{\"device_id\": \"%s\", \"nonce\": \"%s\", \"signature\": \"%s\"}",
		id_text, nonce_hex, signature_text);
	return length < 0 || length >= size ? -1 : length;
}

int identity_start_body(char *out, int size, const unsigned char *public_key, const char *nonce_hex,
	const unsigned char *signature, const char *platform, const char *build, const char *name)
{
	char key_text[2 * IDENTITY_KEY_SIZE + 1], signature_text[2 * IDENTITY_SIGNATURE_SIZE + 1];
	char platform_text[24], build_text[48], name_text[40], client_text[48];
	int length;

	identity_hex(public_key, IDENTITY_KEY_SIZE, key_text);
	identity_hex(signature, IDENTITY_SIGNATURE_SIZE, signature_text);
	clean_text(platform_text, sizeof(platform_text), platform);
	clean_text(build_text, sizeof(build_text), build);
	clean_text(name_text, 33, name);
	clean_text(client_text, sizeof(client_text), IDENTITY_CLIENT_ID);
	length = snprintf(out, (size_t)size, "{\"device_key\": \"%s\", \"nonce\": \"%s\", \"signature\": \"%s\", "
		"\"platform\": \"%s\", \"build\": \"%s\", \"name\": \"%s\", \"client_id\": \"%s\"}", key_text, nonce_hex,
		signature_text, platform_text, build_text, name_text, client_text);
	return length < 0 || length >= size ? -1 : length;
}

int identity_confirm_body(char *out, int size, const char *poll_token, const unsigned char *device_id,
	const char *nonce_hex, const unsigned char *signature, int accept)
{
	char id_text[2 * IDENTITY_ID_SIZE + 1], signature_text[2 * IDENTITY_SIGNATURE_SIZE + 1], token_text[72];
	int length;

	identity_hex(device_id, IDENTITY_ID_SIZE, id_text);
	identity_hex(signature, IDENTITY_SIGNATURE_SIZE, signature_text);
	clean_text(token_text, IDENTITY_POLL_TOKEN_SIZE, poll_token);
	length = snprintf(out, (size_t)size, "{\"poll_token\": \"%s\", \"device_id\": \"%s\", \"nonce\": \"%s\", "
		"\"accept\": %s, \"signature\": \"%s\"}", token_text, id_text, nonce_hex, accept ? "true" : "false",
		signature_text);
	return length < 0 || length >= size ? -1 : length;
}

/* a member of decimal digits: 1 and its value, or 0 */
static int json_number(const char *json, const char *name, unsigned long *value)
{
	char number[16];
	int length, index;
	unsigned long seconds = 0;

	length = identity_json_member(json, name, number, sizeof(number));
	for (index = 0; index < length && number[index] >= '0' && number[index] <= '9'; index++)
		seconds = seconds * 10 + (unsigned long)(number[index] - '0');
	if (length <= 0 || index != length)
		return 0;
	*value = seconds;
	return 1;
}

int identity_start_answer(const char *json, unsigned char *code_nonce, char *poll_token, unsigned long *interval,
	unsigned long *lifetime)
{
	char text[2 * IDENTITY_NONCE_SIZE + 1];
	int index;

	if (identity_json_member(json, "code_nonce", text, sizeof(text)) != 2 * IDENTITY_NONCE_SIZE ||
		!identity_unhex(text, 2 * IDENTITY_NONCE_SIZE, code_nonce, IDENTITY_NONCE_SIZE) ||
		identity_json_member(json, "poll_token", poll_token, IDENTITY_POLL_TOKEN_SIZE) != IDENTITY_POLL_TOKEN_SIZE - 1 ||
		!json_number(json, "interval", interval) || !json_number(json, "expires_in", lifetime) || !*lifetime)
	{
		poll_token[0] = 0;
		return 0;
	}
	for (index = 0; index < IDENTITY_POLL_TOKEN_SIZE - 1; index++)
	{
		if (!((poll_token[index] >= '0' && poll_token[index] <= '9') || (poll_token[index] >= 'a' && poll_token[index] <= 'f')))
			return poll_token[0] = 0, 0;
	}
	/* (asked no more often than every 2 seconds, nor less than every 30) */
	if (*interval < 2)
		*interval = 2;
	if (*interval > 30)
		*interval = 30;
	return 1;
}

int identity_nonce_answer(const char *json, char *nonce_hex, unsigned char *nonce)
{
	return identity_json_member(json, "nonce", nonce_hex, 2 * IDENTITY_NONCE_SIZE + 1) == 2 * IDENTITY_NONCE_SIZE &&
		identity_unhex(nonce_hex, 2 * IDENTITY_NONCE_SIZE, nonce, IDENTITY_NONCE_SIZE);
}

int identity_certificate_answer(const char *json, unsigned char *certificate, int *certificate_size,
	unsigned char *issuer, int *issuer_size)
{
	char text[2 * IDENTITY_DEVICE_MOST + 2];
	int length;

	length = identity_json_member(json, "certificate", text, sizeof(text));
	if (length <= 0 || length > 2 * IDENTITY_DEVICE_MOST || length % 2 ||
		!identity_unhex(text, length, certificate, length / 2))
	{
		return 0;
	}
	*certificate_size = length / 2;
	length = identity_json_member(json, "issuer", text, sizeof(text));
	if (length != 2 * IDENTITY_ISSUER_SIZE || !identity_unhex(text, length, issuer, IDENTITY_ISSUER_SIZE))
		return 0;
	*issuer_size = IDENTITY_ISSUER_SIZE;
	return 1;
}

int identity_token_answer(const char *json, char *token, int size, unsigned long *lifetime)
{
	char number[16];
	int length, index;
	unsigned long seconds = 0;

	length = identity_json_member(json, "token", token, size);
	if (length <= 0 || length >= IDENTITY_TOKEN_SIZE || length >= size)
		return 0;
	for (index = 0; index < length; index++)
	{
		char c = token[index];

		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
			c == '-'))
		{
			token[0] = 0;
			return 0;
		}
	}
	length = identity_json_member(json, "expires_in", number, sizeof(number));
	for (index = 0; index < length && number[index] >= '0' && number[index] <= '9'; index++)
		seconds = seconds * 10 + (unsigned long)(number[index] - '0');
	if (length <= 0 || index != length || !seconds)
	{
		token[0] = 0;
		return 0;
	}
	*lifetime = seconds;
	return 1;
}

/* ---------- when to ask */

int identity_due(const struct identity_state *state, int has_player_key, unsigned long now)
{
	if (state->off || state->signed_out || now < state->wait_until)
		return IDENTITY_STEP_NONE;
	if (!state->has_certificate || state->must_enroll)
		return has_player_key ? IDENTITY_STEP_ENROLL : IDENTITY_STEP_NONE;
	/* (an expired one too: a refresh, with the device key alone) */
	if (now >= state->refresh_at)
		return IDENTITY_STEP_REFRESH;
	return IDENTITY_STEP_NONE;
}

void identity_have_certificate(struct identity_state *state, const struct identity_device *device,
	unsigned long refresh_after, unsigned long now)
{
	state->has_certificate = 1;
	state->must_enroll = 0;
	state->issued = device->issued;
	state->expires = device->expires;
	/* (a duration: seconds from now; at half the life when not given, and
	never past the end) */
	state->refresh_at = refresh_after ? now + refresh_after :
		device->issued + (device->expires - device->issued) / 2;
	if (state->refresh_at > device->expires)
		state->refresh_at = device->expires;
	state->failures = 0;
	state->busy_failures = 0;
	state->day_tries = 0;
}

void identity_saved_certificate_taken(struct identity_state *state, unsigned long now)
{
	if (state->has_certificate && now > state->issued + IDENTITY_LATER && now < state->refresh_at)
		state->refresh_at = now;
}

/* a wait that doubles from first to IDENTITY_LATER with each count */
static unsigned long growing(int first, int *count)
{
	unsigned long wait = (unsigned long)first << (*count < 8 ? *count : 8);

	if (wait > IDENTITY_LATER)
		wait = IDENTITY_LATER;
	(*count)++;
	return wait;
}

int identity_answered(struct identity_state *state, int status, const char *response, unsigned long now)
{
	int answer;

	if (status == 200)
	{
		state->failures = 0;
		state->busy_failures = 0;
		state->waiting_for_game = 0;
		return IDENTITY_ANSWER_OK;
	}
	if (status == 404 && identity_json_true(response, "enroll"))
		answer = IDENTITY_ANSWER_ENROLL;
	else if (status == 403 && (identity_json_true(response, "revoked") || identity_json_true(response, "signed_out")))
		answer = IDENTITY_ANSWER_OFF;
	else if (status == 409 && identity_json_true(response, "other_copy") && !state->new_key_made)
		answer = IDENTITY_ANSWER_NEW_KEY;
	else if (status == 403 && identity_json_true(response, "unknown_copy"))
		answer = IDENTITY_ANSWER_UNKNOWN_COPY;
	else if (status == 403 || status == 409)
		answer = IDENTITY_ANSWER_DAY;
	else if (status == 404 || status == 405 || status == 501)
		answer = IDENTITY_ANSWER_LATER;
	else if (status == 503)
		answer = IDENTITY_ANSWER_BUSY;
	else
		answer = IDENTITY_ANSWER_RETRY;
	switch (answer)
	{
	case IDENTITY_ANSWER_ENROLL:
		state->must_enroll = 1;
		identity_wipe(state->token, sizeof(state->token));
		break;
	case IDENTITY_ANSWER_OFF:
		/* (revoked or signed out on the site: signed out here too, so the
		player key never goes in its place; browser.c keeps it on disk) */
		state->off = 1;
		state->signed_out = 1;
		state->has_certificate = 0;
		identity_wipe(state->token, sizeof(state->token));
		break;
	case IDENTITY_ANSWER_NEW_KEY:
		/* (the caller makes the new key; enrolled with it right away) */
		state->new_key_made = 1;
		state->has_certificate = 0;
		state->must_enroll = 1;
		identity_wipe(state->token, sizeof(state->token));
		break;
	case IDENTITY_ANSWER_DAY:
		if (++state->day_tries >= IDENTITY_DAY_TRIES)
			state->off = 1;
		state->wait_until = now + IDENTITY_DAY;
		break;
	case IDENTITY_ANSWER_UNKNOWN_COPY:
		/* (not counted: the copy becomes known with its first game) */
		state->waiting_for_game = 1;
		state->wait_until = now + IDENTITY_LATER;
		break;
	case IDENTITY_ANSWER_LATER:
		/* (an older site: no tokens to it either) */
		state->wait_until = now + IDENTITY_LATER;
		state->tokens_off_until = now + IDENTITY_LATER;
		break;
	case IDENTITY_ANSWER_BUSY:
		state->wait_until = now + growing(IDENTITY_BUSY_FIRST, &state->busy_failures);
		break;
	default:
		state->wait_until = now + growing(IDENTITY_RETRY_FIRST, &state->failures);
		break;
	}
	return answer;
}

int identity_token(const struct identity_state *state, unsigned long now, char *token, int size)
{
	if (state->off || !state->has_certificate || !state->token[0] || now + 60 >= state->token_until ||
		now < state->tokens_off_until || (int)strlen(state->token) >= size)
	{
		return 0;
	}
	strcpy(token, state->token);
	return 1;
}

int identity_token_due(const struct identity_state *state, unsigned long now)
{
	return !state->off && state->has_certificate && !state->must_enroll && now >= state->wait_until &&
		now >= state->tokens_off_until && (!state->token[0] || now + IDENTITY_TOKEN_MARGIN >= state->token_until);
}

void identity_set_token(struct identity_state *state, const char *token, unsigned long lifetime, unsigned long now)
{
	snprintf(state->token, sizeof(state->token), "%s", token);
	state->token_until = now + lifetime;
}

int identity_token_sent(struct identity_state *state, int status, const char *response, unsigned long now)
{
	char reason[16];

	(void)now;
	if (status == 401 && identity_json_member(response, "token", reason, sizeof(reason)) > 0)
	{
		/* (a site restart ends every token) */
		identity_wipe(state->token, sizeof(state->token));
		return strcmp(reason, "unknown") ? IDENTITY_SENT_NEW_TOKEN : IDENTITY_SENT_UNKNOWN_TOKEN;
	}
	/* (anything else the site answered stands, a 400 too) */
	return IDENTITY_SENT_DONE;
}

int identity_key_allowed(const struct identity_state *state, unsigned long now)
{
	/* (a site that answered 404 for identity: it knows only the key) */
	if (now < state->tokens_off_until)
		return 1;
	return !state->has_certificate && !state->signed_out;
}

void identity_confirmed(struct identity_state *state, unsigned long now)
{
	if (state->waiting_for_game)
	{
		state->waiting_for_game = 0;
		/* (soon: the site records the game first) */
		if (state->wait_until > now + IDENTITY_RETRY_FIRST)
			state->wait_until = now + IDENTITY_RETRY_FIRST;
	}
}

/* ---------- proofs in games */

int identity_tag_valid(const char *tag, int length)
{
	int index;

	if (!tag || length < IDENTITY_TAG_LEAST || length > IDENTITY_TAG_MOST)
		return 0;
	for (index = 0; index < length; index++)
	{
		char c = tag[index];

		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
			return 0;
	}
	return 1;
}

int identity_tag_is_handle(const char *tag, const char *handle)
{
	int index;

	if (!tag || !handle || !handle[0])
		return 0;
	for (index = 0; tag[index] && handle[index]; index++)
	{
		char c = tag[index] >= 'A' && tag[index] <= 'Z' ? (char)(tag[index] - 'A' + 'a') : tag[index];

		if (c != handle[index])
			return 0;
	}
	return !tag[index] && !handle[index];
}

int identity_proof_message(const unsigned char *nonce, const char *binding, int binding_length, int machine_index,
	int local_player, const unsigned char *serial, int flags, unsigned long time, const char *tag, int tag_length,
	unsigned char *out)
{
	int length = (int)strlen(proof_label);

	if (binding_length < 0 || binding_length > IDENTITY_BINDING_MOST || machine_index < 0 || machine_index > 255 ||
		local_player < 0 || local_player >= IDENTITY_LOCAL_PLAYERS || tag_length < 0 || tag_length > IDENTITY_TAG_MOST ||
		flags < 0 || flags > 255)
	{
		return -1;
	}
	memcpy(out, proof_label, (size_t)length);
	memcpy(out + length, nonce, IDENTITY_PROOF_NONCE_SIZE);
	length += IDENTITY_PROOF_NONCE_SIZE;
	out[length++] = (unsigned char)binding_length;
	if (binding_length)
		memcpy(out + length, binding, (size_t)binding_length);
	length += binding_length;
	out[length++] = (unsigned char)machine_index;
	out[length++] = (unsigned char)local_player;
	memcpy(out + length, serial, 8);
	length += 8;
	out[length++] = (unsigned char)flags;
	out[length++] = (unsigned char)time;
	out[length++] = (unsigned char)(time >> 8);
	out[length++] = (unsigned char)(time >> 16);
	out[length++] = (unsigned char)(time >> 24);
	out[length++] = (unsigned char)tag_length;
	if (tag_length)
		memcpy(out + length, tag, (size_t)tag_length);
	return length + tag_length;
}

int identity_check_proof(const unsigned char *issuer, int issuer_size, const unsigned char *certificate,
	int certificate_size, const unsigned char (*roots)[IDENTITY_KEY_SIZE], int root_count,
	const struct identity_revoked *revoked, unsigned long now, const unsigned char *message, int message_size,
	const unsigned char *signature, struct identity_device *device)
{
	struct identity_issuer checked;
	int result;

	/* (all-zero roots trust nothing here: unlike a copy's own certificate,
	another's is never taken on its word) */
	result = identity_check_issuer(issuer, issuer_size, roots, root_count, now, &checked);
	if (result != IDENTITY_OK)
		return result;
	result = identity_check_device(certificate, certificate_size, &checked, now, device);
	if (result != IDENTITY_OK)
		return result;
	if (!(device->capabilities & IDENTITY_CAN_PLAY))
		return IDENTITY_CANNOT_PLAY;
	if (revoked && identity_is_revoked(revoked, device->device_id))
		return IDENTITY_REVOKED;
	if (message_size <= 0 || !identity_verify(device->public_key, message, message_size, signature))
		return IDENTITY_NOT_DEVICE_SIGNED;
	return IDENTITY_OK;
}


int identity_proof_fresh(unsigned long time, unsigned long now, unsigned long age)
{
	return time <= now + IDENTITY_GRACE && now <= time + age + IDENTITY_GRACE;
}

/* a code point's look-alike Latin letter (0: none, dropped) */
static char lookalike_letter(unsigned long c)
{
	/* (0 o, 1 i, 3 e, 4 a, 5 s, 7 t, 8 b; 2, 6 and 9 stay digits) */
	static const char digits[] = "oi2eas6tb9";
	/* (U+00C0 to U+017F, Latin-1 and Latin Extended-A: each letter's base
	letter, _ for none: the site's LOOKALIKE_ACCENTS is the same) */
	static const char accents[] =
		"aaaaaaaceeeeiiiidnooooo_ouuuuypsaaaaaaaceeeeiiiidnooooo_ouuuuypy"
		"aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllll"
		"lllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
	static const struct { unsigned long code; char letter; } others[] =
	{
		/* Cyrillic */
		{ 0x430, 'a' }, { 0x435, 'e' }, { 0x43E, 'o' }, { 0x440, 'p' }, { 0x441, 'c' }, { 0x443, 'y' },
		{ 0x445, 'x' }, { 0x456, 'i' }, { 0x458, 'j' }, { 0x455, 's' }, { 0x43A, 'k' }, { 0x43C, 'm' },
		{ 0x43D, 'h' }, { 0x442, 't' }, { 0x432, 'b' }, { 0x410, 'a' }, { 0x415, 'e' }, { 0x41E, 'o' },
		{ 0x420, 'p' }, { 0x421, 'c' }, { 0x423, 'y' }, { 0x425, 'x' }, { 0x406, 'i' }, { 0x41A, 'k' },
		{ 0x41C, 'm' }, { 0x41D, 'h' }, { 0x422, 't' }, { 0x412, 'b' },
		/* Greek */
		{ 0x3B1, 'a' }, { 0x3BF, 'o' }, { 0x3C1, 'p' }, { 0x3B9, 'i' }, { 0x3BA, 'k' }, { 0x3BD, 'v' },
		{ 0x3C4, 't' }, { 0x3C5, 'u' }, { 0x391, 'a' }, { 0x392, 'b' }, { 0x395, 'e' }, { 0x397, 'h' },
		{ 0x399, 'i' }, { 0x39A, 'k' }, { 0x39C, 'm' }, { 0x39D, 'n' }, { 0x39F, 'o' }, { 0x3A1, 'p' },
		{ 0x3A4, 't' }, { 0x3A7, 'x' }, { 0x3A5, 'y' },
		/* signs */
		{ '@', 'a' }, { '$', 's' }, { '!', 'i' }, { '|', 'i' },
	};
	int index;

	if (c >= 'A' && c <= 'Z')
		return (char)(c - 'A' + 'a');
	if (c >= 'a' && c <= 'z')
		return (char)c;
	if (c >= '0' && c <= '9')
		return digits[c - '0'];
	if (c >= 0xC0 && c < 0x180)
		return accents[c - 0xC0] == '_' ? 0 : accents[c - 0xC0];
	/* (full-width digits and Latin letters as the plain ones) */
	if (c >= 0xFF10 && c <= 0xFF19)
		return digits[c - 0xFF10];
	if ((c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A))
		return (char)('a' + (c - 0xFF21) % 0x20);
	for (index = 0; index < (int)(sizeof(others) / sizeof(others[0])); index++)
	{
		if (others[index].code == c)
			return others[index].letter;
	}
	return 0;
}

int identity_lookalike_key(const char *name, char *out)
{
	char folded[IDENTITY_LOOKALIKE_MOST + 1];
	const unsigned char *at = (const unsigned char *)name;
	int length = 0, used = 0, index;

	while (at && *at && length < IDENTITY_LOOKALIKE_MOST)
	{
		unsigned long c = *at++;
		char letter;

		if (c >= 0xC0 && (*at & 0xC0) == 0x80)
		{
			if (c < 0xE0)
				c = (c & 0x1F) << 6 | (*at++ & 0x3F);
			else if (c < 0xF0 && (at[1] & 0xC0) == 0x80)
			{
				c = (c & 0x0F) << 12 | (unsigned long)(at[0] & 0x3F) << 6 | (at[1] & 0x3F);
				at += 2;
			}
			else
			{
				while ((*at & 0xC0) == 0x80)
					at++;
				continue;
			}
		}
		letter = lookalike_letter(c);
		if (letter)
			folded[length++] = letter;
	}
	for (index = 0; index < length; index++)
	{
		if (folded[index] == 'r' && index + 1 < length && folded[index + 1] == 'n')
		{
			out[used++] = 'm';
			index++;
		}
		else if (folded[index] == 'v' && index + 1 < length && folded[index + 1] == 'v')
		{
			out[used++] = 'w';
			index++;
		}
		else
			out[used++] = folded[index] == 'l' ? 'i' : folded[index];
	}
	out[used] = 0;
	return used;
}

/* an @ or one of its forms (full-width, small), and the signs that read as
one: the copyright sign, the circled a (small and capital) and the
combining enclosing circle, which rings the letter before it */
static int at_sign(unsigned long c)
{
	return c == '@' || c == 0xFF20 || c == 0xFE6B || c == 0xA9 || c == 0x24D0 || c == 0x24B6 || c == 0x20DD;
}

/* what an unverified name never keeps, wherever it is: combining marks
(which can draw a ring or a dot over the letter before them) and the
Hangul fillers, which draw nothing */
static int invisible_mark(unsigned long c)
{
	return (c >= 0x300 && c <= 0x36F) || (c >= 0x20D0 && c <= 0x20FF) || c == 0x3164 || c == 0xFFA0 ||
		c == 0x115F || c == 0x1160;
}

/* what may not lead an unverified name: spaces, invisible marks and dots */
static int leading_junk(unsigned long c)
{
	return c == ' ' || c == '\t' || c == '.' || c == ',' || c == '\'' || c == '`' || c == ':' || c == ';' ||
		c == 0xA0 || c == 0xAD || c == 0xB7 || c == 0x2022 || c == 0x2027 || c == 0x2219 || c == 0x22C5 ||
		c == 0x30FB || c == 0x3002 || c == 0xFF0E || c == 0xFF61 || c == 0xFEFF || c == 0x3000 ||
		(c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F) || (c >= 0x2060 && c <= 0x2064);
}

/* the verified mark (a Delta) and the triangles that read as it: the
letter and the increment sign, the up-pointing triangles (black, white,
small, the up arrowhead, the one with a dot) and the Canadian syllabic I */
static int delta_sign(unsigned long c)
{
	return c == 0x394 || c == 0x2206 || (c >= 0x25B2 && c <= 0x25B5) || c == 0x25EC || c == 0x2BC5 || c == 0x1403;
}

int identity_unverified_name(const unsigned short *name, int length, unsigned short *out, int size)
{
	int index, used = 0;

	if (!out || size < 1)
		return 0;
	for (index = 0; name && index < length && name[index] && used < size - 1; index++)
	{
		if (at_sign(name[index]) || invisible_mark(name[index]) ||
			(!used && (leading_junk(name[index]) || delta_sign(name[index]))))
			continue;
		out[used++] = name[index];
	}
	out[used] = 0;
	return used;
}

/* whether a look-alike key is the handle's, or its cut's */
static int key_is_handle(const char *key, const char *handle, int cut)
{
	char other[IDENTITY_LOOKALIKE_MOST + 1], part[IDENTITY_LOOKALIKE_MOST + 1];

	if (strlen(key) < 2)
		return 0;
	identity_lookalike_key(handle, other);
	if (!strcmp(key, other))
		return 1;
	if (cut > 0 && (int)strlen(handle) > cut && cut <= IDENTITY_LOOKALIKE_MOST)
	{
		memcpy(part, handle, (size_t)cut);
		part[cut] = 0;
		identity_lookalike_key(part, other);
		return strlen(other) >= 2 && !strcmp(key, other);
	}
	return 0;
}

int identity_impersonates(const char *name, const char *handle, int cut)
{
	char key[IDENTITY_LOOKALIKE_MOST + 1], shown[IDENTITY_LOOKALIKE_MOST * 4 + 1];
	const unsigned char *at = (const unsigned char *)name;
	int used = 0;

	if (!name || !handle || !handle[0])
		return 0;
	identity_lookalike_key(name, key);
	if (key_is_handle(key, handle, cut))
		return 1;
	/* (as it shows: every @ dropped, its full-width and small forms too) */
	while (*at && used < (int)sizeof(shown) - 4)
	{
		if (*at == '@')
			at++;
		else if ((at[0] == 0xEF && at[1] == 0xBC && at[2] == 0xA0) || (at[0] == 0xEF && at[1] == 0xB9 && at[2] == 0xAB))
			at += 3;
		else
			shown[used++] = (char)*at++;
	}
	shown[used] = 0;
	identity_lookalike_key(shown, key);
	return key_is_handle(key, handle, cut);
}


int identity_account_choice(const char *line, int owner, unsigned char *account)
{
	char text[80];
	const char *at = line ? line : "";
	int length;

	if ((unsigned char)at[0] == 0xEF && (unsigned char)at[1] == 0xBB && (unsigned char)at[2] == 0xBF)
		at += 3;
	while (*at == ' ' || *at == '\t')
		at++;
	snprintf(text, sizeof(text), "%s", at);
	length = (int)strlen(text);
	while (length && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r' ||
		text[length - 1] == '\n'))
	{
		length--;
	}
	text[length] = 0;
	if (!strcmp(text, "guest"))
		return 0;
	if (length == 2 * IDENTITY_ID_SIZE && identity_unhex(text, length, account, IDENTITY_ID_SIZE))
		return 2;
	return owner ? 1 : 0;
}

#endif
