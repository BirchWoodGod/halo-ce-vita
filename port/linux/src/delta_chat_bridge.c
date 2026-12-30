/*
DELTA_CHAT_BRIDGE.C

The bridge between Delta chat and OpenCE's in-game text chat: the rules
that need no game (delta_chat_bridge.h).
*/

#include "delta_chat_bridge.h"
#include "delta_chat.h"
#include "delta_peer.h"

#include <string.h>

/* ---------- the entries */

void delta_chat_bridge_write_line(unsigned char *entry, const struct delta_chat_bridge_line *line)
{
	int length;

	memset(entry, 0, DELTA_CHAT_BRIDGE_LINE_SIZE);
	entry[0] = line->player;
	entry[1] = line->flags;
	for (length = 0; length < DELTA_CHAT_BRIDGE_TEXT_SIZE - 1 && line->text[length]; length++)
		entry[4 + length] = (unsigned char)line->text[length];
}

int delta_chat_bridge_read_line(const unsigned char *entry, int size, struct delta_chat_bridge_line *line)
{
	memset(line, 0, sizeof(*line));
	if (size < DELTA_CHAT_BRIDGE_LINE_SIZE)
		return 0;
	line->player = entry[0];
	line->flags = entry[1];
	/* (UTF-8, OpenCE's from version 45: ASCII is the same bytes) */
	return delta_chat_bridge_clean_utf8((const char *)entry + 4, DELTA_CHAT_BRIDGE_TEXT_SIZE, line->text) > 0;
}

void delta_chat_bridge_write_config(unsigned char *entry, int flags)
{
	memset(entry, 0, DELTA_CHAT_BRIDGE_CONFIG_SIZE);
	entry[0] = (unsigned char)flags;
}

int delta_chat_bridge_read_config(const unsigned char *entry, int size)
{
	return size < DELTA_CHAT_BRIDGE_CONFIG_SIZE ? -1 : entry[0];
}

void delta_chat_bridge_write_config_host(unsigned char *entry, int flags, int host_machine)
{
	delta_chat_bridge_write_config(entry, flags & ~DELTA_CHAT_BRIDGE_HOST_MACHINE);
	if (host_machine >= 0 && host_machine <= 255)
	{
		entry[0] |= DELTA_CHAT_BRIDGE_HOST_MACHINE;
		entry[1] = (unsigned char)host_machine;
	}
}

int delta_chat_bridge_read_config_host(const unsigned char *entry, int size)
{
	if (size < DELTA_CHAT_BRIDGE_CONFIG_SIZE || !(entry[0] & DELTA_CHAT_BRIDGE_HOST_MACHINE))
		return -1;
	return entry[1];
}

/* ---------- the text */

int delta_chat_bridge_clean(const char *text, int size, char *out)
{
	int length = 0;
	int index;

	for (index = 0; index < size && text[index] && length < DELTA_CHAT_BRIDGE_TEXT_SIZE - 1; index++)
	{
		char character = text[index];

		if (character < ' ' || character > '~' || character == '|')
			character = '?';
		if (character == ' ' && !length)
			continue;
		out[length++] = character;
	}
	while (length > 0 && out[length - 1] == ' ')
		length--;
	out[length] = 0;
	return length;
}

/* a code point as ASCII: itself, a letter without its accent, a quote, dash
or space's plain one, or '?' */
static char ascii_character(delta_u32 code)
{
	/* (Latin-1's letters, U+00C0 to U+00FF, without their accents) */
	static const char latin1[] =
		"AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs"
		"aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";

	if (code >= ' ' && code <= '~')
		return (char)code;
	if (code >= 0xC0 && code <= 0xFF)
		return latin1[code - 0xC0];
	switch (code)
	{
	case 0xA0: case 0x2002: case 0x2003: case 0x2009: return ' ';
	case 0x2018: case 0x2019: case 0x201A: case 0x2032: return '\'';
	case 0x201C: case 0x201D: case 0x201E: case 0x2033: return '"';
	case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return '-';
	case 0x2026: return '.';
	default: return '?';
	}
}

int delta_chat_bridge_to_ascii(const char *text, int length, char *out)
{
	const unsigned char *bytes = (const unsigned char *)text;
	char ascii[DELTA_WIRE_CHAT_TEXT_SIZE + 1];
	int count = 0;
	int index = 0;

	while (index < length && count < (int)sizeof(ascii) - 1)
	{
		delta_u32 code = bytes[index];
		int more = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : code >= 0xC0 ? 1 : 0;
		int step;

		if (more)
			code &= more == 1 ? 0x1F : more == 2 ? 0x0F : 0x07;
		for (step = 1; step <= more && index + step < length && (bytes[index + step] & 0xC0) == 0x80; step++)
			code = (code << 6) | (bytes[index + step] & 0x3F);
		/* (a sequence cut short, or a stray continuation byte: one '?') */
		if (step <= more || (bytes[index] & 0xC0) == 0x80)
			code = 0xFFFD;
		index += step;
		/* (an ellipsis is three dots) */
		if (code == 0x2026 && count < (int)sizeof(ascii) - 3)
		{
			ascii[count++] = '.';
			ascii[count++] = '.';
		}
		ascii[count++] = ascii_character(code);
	}
	ascii[count] = 0;
	return delta_chat_bridge_clean(ascii, count, out);
}

/* ---------- the rules */

int delta_chat_bridge_scope(int flags)
{
	return flags & (DELTA_CHAT_BRIDGE_TEAM | DELTA_CHAT_BRIDGE_VEHICLE) ? _delta_chat_scope_team :
		_delta_chat_scope_all;
}

int delta_chat_bridge_flags(int scope)
{
	return scope == _delta_chat_scope_team ? DELTA_CHAT_BRIDGE_TEAM : 0;
}

int delta_chat_bridge_host_config(int mode, int legacy)
{
	/* (Delta chat has no rule against links: they are allowed here too;
	and it is UTF-8, so the host takes OpenCE's UTF-8 lines) */
	if (mode == _delta_chat_mode_off || !legacy)
		return 0;
	return DELTA_CHAT_BRIDGE_ALLOWED | DELTA_CHAT_BRIDGE_LINKS | DELTA_CHAT_BRIDGE_UTF8;
}

int delta_chat_bridge_clean_utf8(const char *text, int size, char *out)
{
	const unsigned char *bytes = (const unsigned char *)text;
	int length = 0;
	int index = 0;

	while (index < size && bytes[index])
	{
		delta_u32 code = bytes[index];
		int more = code >= 0xF8 ? -1 : code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : code >= 0xC0 ? 1 :
			code >= 0x80 ? -1 : 0;
		int step = 1;
		int good = more >= 0;

		if (more > 0)
		{
			code &= more == 1 ? 0x1F : more == 2 ? 0x0F : 0x07;
			for (; step <= more && index + step < size && (bytes[index + step] & 0xC0) == 0x80; step++)
				code = (code << 6) | (bytes[index + step] & 0x3F);
			/* (cut short, overlong, a surrogate or past Unicode: not a character) */
			if (step <= more || (more == 1 && code < 0x80) || (more == 2 && code < 0x800) ||
				(more == 3 && code < 0x10000) || (code >= 0xD800 && code <= 0xDFFF) || code > 0x10FFFF)
			{
				good = 0;
			}
		}
		/* (controls, DEL, C1's controls and '|', which starts a drawing code,
		are '?', as an invalid byte is) */
		if (!good || code < 0x20 || code == 0x7F || (code >= 0x80 && code < 0xA0) || code == '|')
		{
			if (length + 1 > DELTA_CHAT_BRIDGE_TEXT_SIZE - 1)
				break;
			out[length++] = '?';
			index += good ? step : 1;
			continue;
		}
		/* (at most 63 bytes, cut where a character ends; the spaces it begins
		with dropped) */
		if (length + step > DELTA_CHAT_BRIDGE_TEXT_SIZE - 1)
			break;
		if (code == ' ' && !length)
		{
			index++;
			continue;
		}
		memcpy(out + length, bytes + index, (size_t)step);
		length += step;
		index += step;
	}
	while (length > 0 && out[length - 1] == ' ')
		length--;
	out[length] = 0;
	return length;
}

int delta_chat_bridge_text_for(const char *text, int length, int utf8, char *out)
{
	return utf8 ? delta_chat_bridge_clean_utf8(text, length, out) : delta_chat_bridge_to_ascii(text, length, out);
}

int delta_chat_bridge_take(struct delta_chat_bridge_budget *budget, delta_u32 now, delta_u32 cooldown,
	const char *text, int length, int *paused_seconds)
{
	return delta_chat_bridge_take_grows(budget, now, cooldown, 0, text, length, paused_seconds);
}

int delta_chat_bridge_take_grows(struct delta_chat_bridge_budget *budget, delta_u32 now, delta_u32 cooldown,
	int grows, const char *text, int length, int *paused_seconds)
{
	*paused_seconds = 0;
	if (budget->paused)
	{
		delta_u32 left = budget->paused_until - now;

		if (left && left < 0x80000000u)
		{
			*paused_seconds = (int)((left + 999) / 1000);
			return _delta_chat_refused_too_fast;
		}
		budget->paused = 0;
	}
	if (!delta_rate_take(&budget->rate, now, DELTA_PEER_CHAT_SAY_RATE, DELTA_PEER_CHAT_SAY_BURST) ||
		(delta_chat_strikes_cost(length, grows) > 1 &&
		!delta_rate_take(&budget->rate, now, DELTA_PEER_CHAT_SAY_RATE, DELTA_PEER_CHAT_SAY_BURST)))
	{
		delta_u32 pause = delta_chat_strikes_pause(&budget->strikes, now, cooldown, grows);

		if (pause)
		{
			budget->paused = 1;
			budget->paused_until = now + pause;
			*paused_seconds = (int)((pause + 999) / 1000);
		}
		return _delta_chat_refused_too_fast;
	}
	if (budget->has_last && budget->last_fingerprint == delta_chat_fingerprint(text, length) &&
		now - budget->last_time < DELTA_CHAT_REPEAT_TIME)
	{
		return _delta_chat_refused_too_fast;
	}
	return _delta_chat_refused_none;
}

void delta_chat_bridge_said(struct delta_chat_bridge_budget *budget, delta_u32 now, const char *text, int length)
{
	budget->has_last = 1;
	budget->last_fingerprint = delta_chat_fingerprint(text, length);
	budget->last_time = now;
}

int delta_chat_bridge_client_allowed(int known, int flags)
{
	return known && (flags & DELTA_CHAT_BRIDGE_ALLOWED);
}
