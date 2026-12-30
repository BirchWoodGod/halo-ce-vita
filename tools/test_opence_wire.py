"""The OpenCE compatibility wire (source/networking/opence_wire.h).

Its rules, built alone with network_rules.c: the join word a client of ours
sends (OpenCE's 45 feature bits only to a host that advertises 0x08), how a
host reads one (every host of ours advertises 0x08 and masks off UTF-8 chat,
which this build doesn't play), admission for a round that needs a rule, the seat rule of
enemy vehicle entry, and the join request's bytes on the wire. A model of an
OpenCE 45 host's reading (written from our spec, docs/opence-compat.md)
checks that it takes our word as a 45 that plays enemy vehicle entry.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r"""
#include "port/linux/include/halo_port_limits.h"
#include "port/linux/game/network_rules.h"
#include "source/networking/opence_wire.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

/* an OpenCE 45 host's reading of a join word (our spec of it): the two bits
masked off only when the rest is 45, then 43 to 45 taken; the bits kept */
static int their_host_takes(unsigned word, unsigned *features)
{
	unsigned version = word;

	*features = 0;
	if ((word & ~0xC000u) == 45)
	{
		*features = word & 0xC000u;
		version = 45;
	}
	return version >= 43 && version <= 45;
}

int main(void)
{
	unsigned char tail[512];
	unsigned features, word, version;
	int extra, index;

	/* what this build plays */
	CHECK(opence_wire_features_played() == 0xC000, "the features played are UTF-8 chat and enemy vehicle entry");

	/* the client's word */
	CHECK(opence_wire_join_word(44, 0, 0, 45) == 44, "no advertisement: the number alone");
	CHECK(opence_wire_join_word(44, 1, 0x01, 45) == 44, "no flag 0x08: the number alone");
	CHECK(opence_wire_join_word(44, 1, 0x01 | 0x04, 45) == 44, "a dedicated server without 0x08: the number alone");
	CHECK(opence_wire_join_word(45, 1, 0x05, 45) == 45, "a 45 without 0x08: the number alone");
	for (version = 43; version <= 45; version++)
	{
		word = opence_wire_join_word(version, 1, 0x01 | 0x08, 45);
		CHECK(word == 0xC02D, "to a host with 0x08: 45 with both features, whatever it advertised");
		CHECK(their_host_takes(word, &features) && features == 0xC000, "their host takes our word");
	}
	CHECK(opence_wire_join_word(44, 1, 0x08, 44) == 44, "a build that does not join 45 offers nothing");
	CHECK(opence_wire_join_word(0xFFFF, 0, 0, 45) == 0xFFFF, "an unknown host: as before");

	/* a host's reading */
	CHECK(opence_wire_join_word_read(0x802D, 0, &features) == 0x802D && features == 0, "a host without 0x08 strips nothing");
	CHECK(opence_wire_join_word_read(0x802D, 1, &features) == 45 && features == 0x8000, "45 with enemy vehicle entry");
	CHECK(opence_wire_join_word_read(0xC02D, 1, &features) == 45 && features == 0xC000, "45 with both: both kept");
	CHECK(opence_wire_join_word_read(0x402D, 1, &features) == 45 && features == 0x4000, "45 with UTF-8 chat alone");
	CHECK(opence_wire_join_word_taken(0x402D, 44, 1), "an OpenCE 45 client offering chat: taken by a host of 44");
	CHECK(!opence_wire_admission_refused(0, features, 0), "and admitted while no rule is on");
	CHECK(opence_wire_admission_refused(0x8000, features, 0), "chat alone, the rule on: refused");
	CHECK(opence_wire_join_word_read(0x402B, 1, &features) == 0x402B && features == 0, "43 with a bit is no 43");
	CHECK(opence_wire_join_word_read(44, 1, &features) == 44 && features == 0, "a plain 44");
	CHECK(opence_wire_join_word_taken(44, 44, 0) && opence_wire_join_word_taken(44, 44, 1), "a plain match taken");
	CHECK(!opence_wire_join_word_taken(0x802D, 44, 0), "bits to a host that does not read them: not taken");
	CHECK(opence_wire_join_word_taken(0x802D, 44, 1) && opence_wire_join_word_taken(0x802D, 43, 1) &&
		opence_wire_join_word_taken(0x802D, 45, 1), "45 with bits taken by a reading host of 43 to 45");
	CHECK(!opence_wire_join_word_taken(0x802D, 42, 1), "nor by one of 42");
	CHECK(!opence_wire_join_word_taken(0x402C, 44, 1), "44 with a bit: not taken");
	CHECK(opence_wire_advertised_flags(1, 0) == HALO_PORT_ADVERTISED_CAPABILITIES_FLAG &&
		opence_wire_advertised_flags(0, 0) == 0 && opence_wire_advertised_flags(0, 1) == 0, "the advertisement's flag");
	CHECK(opence_wire_advertised_flags(1, 1) == (HALO_PORT_ADVERTISED_CAPABILITIES_FLAG |
		HALO_PORT_ADVERTISED_PREVIEW_FLAG), "the lobby status's flag beside it");
	/* OpenCE's 46: lobby status (bit 13), offered with the features in a
	word of 46 to a host with 0x08 and 0x10, or 0x08 and 46 advertised */
	CHECK(opence_wire_join_word(44, 1, 0x01 | 0x08 | 0x10, 45) == (46 | 0xC000 | 0x2000), "a 46 host listing 44");
	CHECK(opence_wire_join_word(46, 1, 0x01 | 0x08, 47) == (46 | 0xC000 | 0x2000), "a host advertising 46");
	CHECK(opence_wire_join_word(45, 1, 0x01 | 0x08, 46) == (45 | 0xC000), "a 45 host: 45's features alone");
	CHECK(opence_wire_join_word(44, 1, 0x01 | 0x10, 45) == 44, "0x10 without 0x08: the number alone");
	CHECK(opence_wire_join_word_read(46 | 0xE000, 1, &features) == 45 && features == 0xE000,
		"46 with every bit: 45's features and lobby status");
	CHECK(opence_wire_join_word_read(46 | 0x2000, 1, &features) == 45 && features == 0x2000, "46 with lobby status alone");
	CHECK(opence_wire_join_word_read(46 | 0x2000, 0, &features) == (46 | 0x2000) && features == 0,
		"a host without 0x08 strips nothing");
	CHECK(opence_wire_join_word_read(46 | 0x8000, 1, &features) == (46 | 0x8000) && features == 0,
		"46 without the lobby bit is no word of OpenCE's");
	CHECK(opence_wire_join_word_taken(46 | 0xA000, 44, 1), "a 46 client's word taken by a host of 44");
	CHECK(!opence_wire_join_word_taken(45 | 0x2000, 44, 1), "45 with the lobby bit: not taken");
	/* a host announcing 46 (a table's row) takes the word its own machine
	and OpenCE's 46 clients send it, and 45's */
	CHECK(opence_wire_join_word_taken(46 | 0xE000, 46, 1) && opence_wire_join_word_taken(46 | 0x2000, 46, 1),
		"a 46 client's word with lobby status taken by a host of 46");
	CHECK(opence_wire_join_word_taken(opence_wire_join_word(46, 1, 0x01 | 0x08 | 0x10, 47), 46, 1),
		"the word a host of 46 makes for its own machine, taken by it");
	CHECK(opence_wire_join_word_taken(45 | 0xC000, 46, 1) && opence_wire_join_word_taken(46, 46, 0),
		"45 with features, and a plain 46, taken by a host of 46");
	CHECK(!opence_wire_join_word_taken(46 | 0xE000, 46, 0), "not by one that does not read the bits");
	CHECK(!opence_wire_join_word_taken(46 | 0xE000, 47, 1) && !opence_wire_join_word_taken(45 | 0xC000, 47, 1),
		"nor by a host of 47");
	/* the lobby status's entries */
	{
		struct opence_wire_lobby_status status, back;
		unsigned char entry[OPENCE_WIRE_LOBBY_STATUS_SIZE];
		unsigned long sent_at = 0;
		int i;

		CHECK(OPENCE_WIRE_LOBBY_STATUS_SIZE == 264 && OPENCE_WIRE_LOBBY_REPLY_SIZE == 4, "the entries' sizes");
		memset(&status, 0, sizeof(status));
		for (i = 0; i < OPENCE_WIRE_LOBBY_MACHINES; i++)
			status.pings[i] = -1;
		status.sent_at = 0x12345678ul;
		status.pings[0] = 0;
		status.pings[3] = 2500;
		status.percent = 50;
		opence_wire_lobby_status_write(entry, &status);
		CHECK(entry[0] == 0x78 && entry[3] == 0x12 && entry[4] == 0 && entry[6] == 0xFF && entry[7] == 0xFF &&
			entry[260] == 50 && entry[261] == 0 && entry[262] == 0, "the status's bytes, little-endian");
		CHECK(entry[10] == (999 & 0xFF) && entry[11] == (999 >> 8), "a round trip past the limit is 999");
		CHECK(opence_wire_lobby_status_read(entry, (int)sizeof(entry), &back) && back.sent_at == 0x12345678ul &&
			back.pings[3] == 999 && back.pings[1] == -1 && back.percent == 50, "and read back");
		CHECK(!opence_wire_lobby_status_read(entry, (int)sizeof(entry) - 1, &back), "a short status");
		entry[261] = 2;
		CHECK(!opence_wire_lobby_status_read(entry, (int)sizeof(entry), &back), "a percent and a multiplier");
		entry[260] = 0;
		entry[261] = 1;
		CHECK(!opence_wire_lobby_status_read(entry, (int)sizeof(entry), &back), "a multiplier of 1");
		entry[261] = 0;
		entry[10] = 0xE8;
		entry[11] = 0x03;
		CHECK(!opence_wire_lobby_status_read(entry, (int)sizeof(entry), &back), "a round trip of 1000");
		opence_wire_lobby_reply_write(entry, 0xCAFEF00Dul);
		CHECK(opence_wire_lobby_reply_read(entry, 4, &sent_at) && sent_at == 0xCAFEF00Dul &&
			!opence_wire_lobby_reply_read(entry, 5, &sent_at), "the answer");
	}

	/* the roster preview's datagrams (version 46): 254 bytes, the type
	last; the places as OpenCE's 46 lays them out */
	{
		struct opence_wire_preview preview, back;
		unsigned char packet[OPENCE_WIRE_PREVIEW_SIZE];
		int i;

		CHECK(OPENCE_WIRE_PREVIEW_SIZE == 254 && OPENCE_WIRE_PREVIEW_ROWS == 8, "the datagram's size and page");
		memset(&preview, 0, sizeof(preview));
		memset(packet, 0xAA, sizeof(packet));
		for (i = 0; i < 8; i++)
			preview.nonce[i] = (unsigned char)(i + 1);
		preview.challenge[0] = 0x5C;
		preview.minutes = 0x0102;
		preview.rows[0].name[0] = 'A';
		preview.rows[0].name[1] = 0x00E9;
		preview.rows[0].ping = 85;
		preview.rows[1].name[0] = 'B';
		preview.rows[1].ping = -1;
		preview.rows[1].blue = 1;
		preview.rows[1].speaking = 1;
		preview.first = 8;
		preview.total = 10;
		preview.red = 9;
		preview.host = 0;
		preview.version = 46;
		preview.type = OPENCE_WIRE_PREVIEW_REPLY;
		opence_wire_preview_write(packet, &preview);
		CHECK(packet[0] == 0xAA && packet[1] == 0xAA, "the message header is the game's");
		CHECK(packet[2] == 1 && packet[9] == 8 && packet[10] == 0x5C && packet[18] == 0x02 && packet[19] == 0x01,
			"the nonce, the challenge and the minutes");
		CHECK(packet[20] == 'A' && packet[21] == 0 && packet[22] == 0xE9 && packet[23] == 0 && packet[44] == 85 &&
			packet[45] == 0 && packet[46] == 0 && packet[47] == 0, "the first row: a UTF-16 name, the round trip");
		CHECK(packet[48] == 'B' && packet[72] == 0xFF && packet[73] == 0xFF && packet[74] == 1 && packet[75] == 1,
			"the second row: not known, on Blue, talking");
		CHECK(packet[244] == 8 && packet[245] == 10 && packet[246] == 9 && packet[247] == 0 && packet[252] == 46 &&
			packet[253] == 127, "the tail: first, total, red, host row, version, type");
		opence_wire_preview_read(packet, &back);
		CHECK(!memcmp(&back, &preview, sizeof(back)), "and read back");
		CHECK(opence_wire_preview_rows(&back) == 2, "two players on the second page");
		CHECK(opence_wire_preview_reply_valid(&back, 1, 16), "a team game's page is taken");
		CHECK(!opence_wire_preview_reply_valid(&back, 0, 16), "a page with Red counted is no free for all's");
		CHECK(!opence_wire_preview_reply_valid(&back, 1, 9), "more players than the game takes");
		back.rows[0].blue = 1;
		CHECK(!opence_wire_preview_reply_valid(&back, 1, 16), "Blue before Red is done");
		back.rows[0].blue = 0;
		back.rows[1].name[11] = 'x';
		CHECK(!opence_wire_preview_reply_valid(&back, 1, 16), "a name not ended");
		back.rows[1].name[11] = 0;
		back.rows[1].name[1] = 7;
		CHECK(!opence_wire_preview_reply_valid(&back, 1, 16), "a control character in a name");
		back.rows[1].name[1] = 0;
		back.host = 3;
		CHECK(!opence_wire_preview_reply_valid(&back, 1, 16), "a host row past the page's players");
		back.host = 8;
		back.percent = 50;
		back.multiplier = 2;
		CHECK(!opence_wire_preview_reply_valid(&back, 1, 16), "a percent and a multiplier");
		back.percent = 0;
		CHECK(opence_wire_preview_reply_valid(&back, 1, 16), "a multiplier alone");
		back.version = 45;
		CHECK(!opence_wire_preview_reply_valid(&back, 1, 16), "another version");
		/* the request */
		memset(&preview, 0, sizeof(preview));
		preview.type = OPENCE_WIRE_PREVIEW_REQUEST;
		preview.version = 46;
		preview.first = 16;
		CHECK(!opence_wire_preview_request_valid(&preview), "a request without a nonce");
		preview.nonce[7] = 1;
		CHECK(opence_wire_preview_request_valid(&preview), "a request of the third page");
		preview.first = 12;
		CHECK(!opence_wire_preview_request_valid(&preview), "a page that starts mid-row");
		preview.first = 128;
		CHECK(!opence_wire_preview_request_valid(&preview), "a page past the players");
		preview.first = 0;
		preview.type = OPENCE_WIRE_PREVIEW_REPLY;
		CHECK(!opence_wire_preview_request_valid(&preview), "a reply is no request");
	}

	/* King of the Hill with more than one hill (OpenCE's Multi-Hill, its
	46's Headhunter): the plain state, or the plain state and 20 bytes of
	hills; nothing else */
	{
		unsigned char state[1500 + OPENCE_WIRE_KING_HILLS_SIZE + 4];
		struct opence_wire_king_hills hills;
		long plain = 1500;

		CHECK(OPENCE_WIRE_KING_HILLS_SIZE == 20, "the block of hills is 20 bytes");
		memset(state, 0xAB, sizeof(state));
		CHECK(opence_wire_king_state_plain(state, plain, plain, &hills) == plain && hills.count == 0,
			"the plain state alone, whatever its bytes");
		memset(state + plain, 0, OPENCE_WIRE_KING_HILLS_SIZE);
		state[plain] = 1;
		state[plain + 4] = 7;
		state[plain + 8] = 0x34;
		state[plain + 9] = 0x12;
		CHECK(opence_wire_king_state_plain(state, plain + 20, plain, &hills) == plain && hills.count == 1 &&
			hills.hill_ids[0] == 7 && hills.hill_ids[1] == 0x1234 && hills.hill_ids[3] == 0,
			"two hills: the plain part, and the other hill's id, little-endian");
		CHECK(opence_wire_king_state_plain(state, plain + 20, plain, NULL) == plain, "read without the hills");
		state[plain] = 0;
		CHECK(opence_wire_king_state_plain(state, plain + 20, plain, &hills) == plain && hills.count == 0,
			"a block that says one hill");
		state[plain] = 4;
		CHECK(opence_wire_king_state_plain(state, plain + 20, plain, &hills) == plain && hills.count == 4,
			"five hills, the most");
		state[plain] = 5;
		CHECK(opence_wire_king_state_plain(state, plain + 20, plain, &hills) == -1, "six hills: refused");
		state[plain] = 0xFF;
		state[plain + 1] = 0xFF;
		state[plain + 2] = 0xFF;
		state[plain + 3] = 0xFF;
		CHECK(opence_wire_king_state_plain(state, plain + 20, plain, &hills) == -1, "a count of -1: refused");
		state[plain] = 1;
		state[plain + 1] = 0;
		state[plain + 2] = 0;
		state[plain + 3] = 1;
		CHECK(opence_wire_king_state_plain(state, plain + 20, plain, &hills) == -1, "a count past 4 in its high byte");
		state[plain + 3] = 0;
		CHECK(opence_wire_king_state_plain(state, plain + 19, plain, &hills) == -1, "a short block");
		CHECK(opence_wire_king_state_plain(state, plain + 21, plain, &hills) == -1, "a long block");
		CHECK(opence_wire_king_state_plain(state, plain + 24, plain, &hills) == -1, "a block of 24");
		CHECK(opence_wire_king_state_plain(state, plain - 1, plain, &hills) == -1, "a short state");
		CHECK(opence_wire_king_state_plain(state, 20, 0, &hills) == -1 &&
			opence_wire_king_state_plain(state, 0, 0, &hills) == -1, "no plain size");
	}

	/* the rules table */
	CHECK(NUMBER_OF_OPENCE_WIRE_RULES == 1, "one rule");
	CHECK(opence_wire_rule_join_bit(_opence_wire_rule_enemy_vehicle_entry) == HALO_PORT_JOIN_ENEMY_ENTRY, "its join bit");
	CHECK(opence_wire_rule_round_mask(_opence_wire_rule_enemy_vehicle_entry) == 0x10, "its round bit, cooperative_flags bit 4");
	CHECK(opence_wire_rule_first_version(_opence_wire_rule_enemy_vehicle_entry) == 45, "its first version");
	CHECK(opence_wire_rule_join_bit(-1) == 0 && opence_wire_rule_round_mask(NUMBER_OF_OPENCE_WIRE_RULES) == 0, "no rule");
	CHECK(opence_wire_round_needs(0x10) == 0x8000, "a round with enemy vehicle entry needs its bit");
	CHECK(opence_wire_round_needs(0x01 | 0x02 | 0x04 | 0x08) == 0, "co-op's bits and vehicle riding need nothing");

	/* admission */
	CHECK(opence_wire_admission_refused(0x8000, 0, 0), "a machine without the bit, the rule on: refused");
	CHECK(opence_wire_admission_refused(0x8000, 0x4000, 0), "chat alone is not enough");
	CHECK(!opence_wire_admission_refused(0x8000, 0x8000, 0), "a machine with the bit: taken");
	CHECK(!opence_wire_admission_refused(0x8000, 0, 1), "the host's own machine: never refused");
	CHECK(!opence_wire_admission_refused(0, 0, 0), "the rule off: everyone");

	/* the seat rule */
	CHECK(opence_wire_enemy_seat_allowed(1, 1), "the rule on, a vehicle: allowed");
	CHECK(!opence_wire_enemy_seat_allowed(1, 0), "the rule on, a biped: stock");
	CHECK(!opence_wire_enemy_seat_allowed(0, 1), "the rule off: stock");

	/* the join request on the wire: the word at 234 of the 236 bytes past 0x70, big-endian */
	for (version = 42; version <= 46; version++)
	{
		word = opence_wire_join_word(version, 1, 0x08, 45);
		extra = network_rules_join_request_tail_word(version, word, tail, (int)sizeof(tail));
		CHECK(extra == 236, "the join request's length with a word");
		CHECK(version == 46 ? tail[234] == 0xE0 && tail[235] == 0x2E : tail[234] == 0xC0 && tail[235] == 0x2D,
			"the word on the wire");
		for (index = 0; index < 234; index++)
		{
			if (tail[index])
			{
				CHECK(0, "the bytes before the word are zeros");
				break;
			}
		}
		extra = network_rules_join_request_tail(version, tail, (int)sizeof(tail));
		CHECK(extra == 236 && tail[234] == 0 && tail[235] == version, "the plain request as before");
	}
	extra = network_rules_join_request_tail_word(41, 0x802D, tail, (int)sizeof(tail));
	CHECK(extra == 234, "a host of 41: no word");
	for (index = 0; index < extra; index++)
	{
		if (tail[index])
		{
			CHECK(0, "a host of 41's bytes are zeros");
			break;
		}
	}
	CHECK(network_rules_join_request_tail_word(39, 0x802D, tail, (int)sizeof(tail)) == 0, "a host of 39: the Xbox's request");
	CHECK(network_rules_join_request_tail_word(44, 0x802D, tail, 100) == -1, "no room");
	/* the layout alone refuses bits, as before; the wire (every host of ours
	reads them) takes the number off them */
	network_rules_join_request_tail_word(44, 0x802D, tail, (int)sizeof(tail));
	CHECK(network_rules_join_request_refused(44, tail, 236), "our hosts refuse a word with bits, as before");
	CHECK(network_rules_join_request_word(44, tail, 236) == 0x802D, "the host reads the word back");
	CHECK(network_rules_join_request_word(44, tail, 234) == -1, "a request of another length has none");
	CHECK(network_rules_join_request_word(41, tail, 234) == -1, "a host of 41 reads none");
	/* (every host of ours takes it: 45 with the bit, to a host of 44) */
	CHECK(opence_wire_join_word_taken((unsigned)network_rules_join_request_word(44, tail, 236), 44, 1),
		"a host of ours takes it");
	CHECK(opence_wire_join_word_taken(45, 44, 1), "and a plain 45, refused later by the rule if it needs one");

	/* OpenCE 46's shield look permission (1.1.0c, message 113): the header
	(12 bytes, data, kind 113, one entry, a time), the value, 16 bits of 0 */
	{
		static const unsigned char look_good[12] = { 0xC8, 0x00, 113, 1, 0x10, 0x20, 0, 0, 1, 0, 0, 0 };
		unsigned char look[12];
		int allowed = -1;

		CHECK(network_rules_shield_look_read(look_good, 12, 0, &allowed) && allowed == 1, "113: allowed");
		memcpy(look, look_good, sizeof(look));
		look[8] = 0;
		allowed = -1;
		CHECK(network_rules_shield_look_read(look, 12, 0, &allowed) && allowed == 0, "113: not allowed");
		CHECK(!network_rules_shield_look_read(look_good, 12, 1, &allowed), "113 from a datagram: dropped");
		CHECK(!network_rules_shield_look_read(look_good, 11, 0, &allowed), "113 of another size: dropped");
		memcpy(look, look_good, sizeof(look));
		look[8] = 2;
		CHECK(!network_rules_shield_look_read(look, 12, 0, &allowed), "113 saying 2: dropped");
		memcpy(look, look_good, sizeof(look));
		look[10] = 1;
		CHECK(!network_rules_shield_look_read(look, 12, 0, &allowed), "113 whose reserved half isn't 0: dropped");
		memcpy(look, look_good, sizeof(look));
		look[2] = NETWORK_RULES_SHIELD_EFFECTS_KIND;
		CHECK(!network_rules_shield_look_read(look, 12, 0, &allowed), "another kind: dropped");
		memcpy(look, look_good, sizeof(look));
		look[3] = 2;
		CHECK(!network_rules_shield_look_read(look, 12, 0, &allowed), "two entries: dropped");
		memcpy(look, look_good, sizeof(look));
		look[0] = 0xC4;
		CHECK(!network_rules_shield_look_read(look, 12, 0, &allowed), "not a data message: dropped");
	}
	/* ... and our hosts' own 113, as OpenCE's: the same bytes, read back */
	{
		static const unsigned char look_good[12] = { 0xC8, 0x00, 113, 1, 0x10, 0x20, 0, 0, 1, 0, 0, 0 };
		unsigned char look[12];
		int allowed = -1;

		network_rules_shield_look_write(look, 1, 0x2010);
		CHECK(!memcmp(look, look_good, sizeof(look)), "our 113 (allowed) is OpenCE's bytes");
		network_rules_shield_look_write(look, 0, 0x2010);
		CHECK(network_rules_shield_look_read(look, 12, 0, &allowed) && allowed == 0, "our 113 (not allowed) reads back");
		network_rules_shield_look_write(look, 7, 0);
		CHECK(network_rules_shield_look_read(look, 12, 0, &allowed) && allowed == 1, "any other value is sent as 1");
	}
	/* OpenCE 1.1.1's kill feed policy (message 114), shaped as 113: theirs
	read, ours written as their bytes */
	{
		static const unsigned char feed_good[12] = { 0xC8, 0x00, 114, 1, 0x10, 0x20, 0, 0, 0, 0, 0, 0 };
		unsigned char feed[12];
		int allowed = -1;

		CHECK(network_rules_kill_feed_read(feed_good, 12, 0, &allowed) && allowed == 0, "114: off for everyone");
		memcpy(feed, feed_good, sizeof(feed));
		feed[8] = 1;
		CHECK(network_rules_kill_feed_read(feed, 12, 0, &allowed) && allowed == 1, "114: each player's own");
		CHECK(!network_rules_kill_feed_read(feed_good, 12, 1, &allowed), "114 from a datagram: dropped");
		CHECK(!network_rules_kill_feed_read(feed_good, 11, 0, &allowed), "114 of another size: dropped");
		memcpy(feed, feed_good, sizeof(feed));
		feed[8] = 2;
		CHECK(!network_rules_kill_feed_read(feed, 12, 0, &allowed), "114 saying 2: dropped");
		memcpy(feed, feed_good, sizeof(feed));
		feed[10] = 1;
		CHECK(!network_rules_kill_feed_read(feed, 12, 0, &allowed), "114 whose reserved half isn't 0: dropped");
		memcpy(feed, feed_good, sizeof(feed));
		feed[2] = NETWORK_RULES_SHIELD_LOOK_KIND;
		CHECK(!network_rules_kill_feed_read(feed, 12, 0, &allowed), "113 is not 114");
		memcpy(feed, feed_good, sizeof(feed));
		feed[3] = 2;
		CHECK(!network_rules_kill_feed_read(feed, 12, 0, &allowed), "114 of two entries: dropped");
		network_rules_kill_feed_write(feed, 0, 0x2010);
		CHECK(!memcmp(feed, feed_good, sizeof(feed)), "our 114 (off) is OpenCE's bytes");
		network_rules_kill_feed_write(feed, 5, 0);
		CHECK(network_rules_kill_feed_read(feed, 12, 0, &allowed) && allowed == 1, "any other value is sent as 1");
	}

	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def compiler():
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    return cc


def test_opence_wire_rules(tmp_path):
    source = tmp_path / "opence_wire_test.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "opence_wire_test"
    subprocess.run([compiler(), "-std=c11", "-Wall", "-Werror", "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"),
                    str(source), str(ROOT / "port/linux/game/network_rules.c"),
                    str(ROOT / "source/networking/opence_wire.c"), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def read(path):
    return (ROOT / path).read_text(encoding="latin-1")


def test_round_bit_is_the_network_games():
    """the rules table's round bit is network_game_manager.h's"""
    header = read("source/networking/network_game_manager.h")
    match = re.search(r"_network_game_cooperative_enemy_vehicle_entry_bit\s*=\s*(\d+)", header)
    assert match and int(match.group(1)) == 4
    rules = read("source/networking/opence_wire.h")
    assert re.search(r"X\(enemy_vehicle_entry, 0x8000, 4, 7, 45\)", rules)


def test_every_host_reads_feature_bits():
    """every host of ours advertises OpenCE's flag 0x08 and takes a word of
    45 with feature bits, always (a player's host too, with no rule on); it
    advertises 45 only while a round needs a rule"""
    game = read("source/networking/opence_wire_game.c")
    reads = re.search(r"int opence_wire_host_reads_features\(void\)\s*\{(.*?)\n\}", game, re.S).group(1)
    assert reads.strip() == "return 1;"
    takes = re.search(r"int opence_wire_host_takes_features\(void\)\s*\{(.*?)\n\}", game, re.S).group(1)
    assert takes.strip() == "return opence_wire_host_reads_features();"
    advertised = re.search(r"unsigned opence_wire_host_advertised_version\(unsigned announce\)\s*\{(.*?)\n\}",
                           game, re.S).group(1)
    assert "opence_wire_host_needs_now(global_network_game_server_get()) != 0" in advertised
    assert "opence_wire_host_reads_features" not in advertised
    handler = read("source/networking/network_server_message_handler.c")
    assert re.search(r"HALO_PORT_ADVERTISED_DISTRIBUTED_FLAG\s*\|\s*\(byte\)opence_wire_advertised_flags\("
                     r"opence_wire_host_reads_features\(\),\s*opence_wire_host_lobby_status\(\)\s*\|\|\s*"
                     r"opence_wire_host_answers_previews\(\)\)", handler)


def test_hosts_answer_roster_previews():
    """a host answers OpenCE's roster preview (126) of its game under way,
    and says 0x10 then; a client takes the host's page (127) from datagrams"""
    handler = read("source/networking/network_server_message_handler.c")
    assert re.search(r"case OPENCE_WIRE_PREVIEW_REQUEST:\s*opence_wire_preview_answer\(server, source_address, message,",
                     handler)
    game = read("source/networking/opence_wire_game.c")
    answers = re.search(r"int opence_wire_host_answers_previews\(void\)\s*\{(.*?)\n\}", game, re.S).group(1)
    assert "network_game_server_playing(server)" in answers
    answer = re.search(r"void opence_wire_preview_answer\(.*?\n\}", game, re.S).group(0)
    for check in ("network_game_server_accepts_late_joins(server)", "source->port != NETWORK_GAME_CLIENT_PORT",
                  "transport_is_nonce(request.nonce", "opence_wire_preview_allowed("):
        assert check in answer, check
    client = read("source/networking/network_client_message_handler.c")
    assert re.search(r"== OPENCE_WIRE_PREVIEW_REPLY\)\s*\{\s*opence_wire_preview_receive\(", client)


def test_only_operators_turn_hosting_on():
    """a host turns the rule on only once something configures it: the
    dedicated server (its settings) and the network test; a player's host
    never does, whatever its gametype says"""
    callers = []
    for folder in ("source", "port/common", "port/linux/game", "port/linux/src", "port/linux/host"):
        for path in (ROOT / folder).rglob("*.c"):
            if re.search(r"opence_wire_host_configure\(\s*(?!int)\S", path.read_text(encoding="latin-1")):
                callers.append(str(path.relative_to(ROOT)))
    assert sorted(callers) == ["port/common/server/host/dedicated.c", "port/common/server/host/server_admin.c",
                               "port/linux/game/network_test.c"], callers
    game = read("source/networking/opence_wire_game.c")
    rule = re.search(r"int opence_wire_host_round_rule\(.*?\n\}", game, re.S).group(0)
    assert "if (!opence_wire_host.hosts_rules)\n\t\treturn 0;" in rule
    # the round bit is written at round start alone, before the settings go out
    manager = read("source/networking/network_server_manager.c")
    sets = [m.start() for m in re.finditer(r"SET_FLAG\([^;]*_network_game_cooperative_enemy_vehicle_entry_bit", manager)]
    assert len(sets) == 1
    start = manager.index("boolean network_game_server_start_network_game(")
    assert manager.index("network_game_server_opence_round_start(server)", start) < \
        manager.index("network_game_server_send_game_settings_to_all_machines", start)


def test_seat_rule_is_wired():
    """units.c's seat check asks the compatibility wire, only for the enemy
    refusal"""
    units = read("source/units/units.c")
    check = units[units.index("boolean unit_can_enter_seat("):]
    check = check[:check.index("\n}\n")]
    assert "game_team_is_enemy(" in check
    assert re.search(r"!opence_wire_enemy_seat_allowed\(\s*opence_wire_rule_in_play\(_opence_wire_rule_enemy_vehicle_entry\),"
                     r"\s*target_unit->object\.type==_object_type_vehicle\)", check)
    # the occupant of the seat itself blocks it first, friend or foe, and the
    # enemy test is for a player's unit alone (an AI's entry is as stock)
    occupant = check.index("child_unit->unit.parent_seat_index==seat_index")
    enemy = check.index("unit->unit.player_index!=NONE")
    assert occupant < enemy
    # no exception for OpenSauce maps beyond their own seat rules
    assert "opensauce_units_can_enter_seat" in check


def test_client_word_goes_through_the_wire():
    """the client's join request takes its word from the compatibility wire"""
    client = read("source/networking/network_client_manager.c")
    assert re.search(r"opence_wire_join_word\(version, network_game_client_joined_flags_known,", client)
    assert "network_rules_join_request_tail_word(version, word, tail," in client


def test_king_reader_takes_the_hills_block():
    """the King state reader (and its byte swap) take an OpenCE host's state
    with the block of hills past it, reading the plain part as before; our
    host writes the plain state alone"""
    king = read("source/game/game_engine_king.c")
    reader = king[king.index("boolean game_engine_king_read_network_state("):]
    reader = reader[:reader.index("\n}\n")]
    assert "king_network_state_plain_size(buffer, size)" in reader
    assert "opence_wire_king_state_plain(buffer, size, plain_size, NULL)" in king
    swap = king[king.index("void game_engine_king_network_state_byte_swap("):]
    swap = swap[:swap.index("\n}\n")]
    assert "king_network_state_plain_size(buffer, size)" in swap
    writer = king[king.index("long game_engine_king_write_network_state("):]
    writer = writer[:writer.index("\n}\n")]
    assert "OPENCE_WIRE_KING" not in writer and "return sizeof(king_globals);" in writer


def test_shield_look_reaches_its_reader():
    """a host's 113 goes to the reader before the unknown-kind path, and
    each new game starts from 'not allowed'"""
    source = read("port/linux/game/network_distributed.c")
    look = source.index("if (header.type == NETWORK_RULES_SHIELD_LOOK_KIND)")
    unknown = source.index("if (!distributed_kind_known(header.type))")
    assert look < unknown
    block = source[look:unknown]
    assert "machine_index == NONE" in block and "_game_connection_network_client" in block
    assert "network_connection_last_read_was_unreliable()" in block
    assert "opence_wire_shield_look_heard(allowed)" in block
    reset = source.index("distributed_shield_effects_heard = FALSE;\n\topence_wire_shield_look_new_game();")
    assert reset > 0
    rules = read("port/linux/game/network_rules.h")
    assert re.search(r"#define NETWORK_RULES_SHIELD_LOOK_KIND 113\b", rules)


def test_kill_feed_policy_reaches_its_reader():
    """OpenCE 1.1.1's kill feed policy (114) goes to its reader before the
    unknown-kind path: from the host alone, reliably, each new game starting
    from "each player's own"; our hosts send it only to lobby-bit machines"""
    source = read("port/linux/game/network_distributed.c")
    feed = source.index("if (header.type == NETWORK_RULES_KILL_FEED_KIND)\n\t{")
    unknown = source.index("if (!distributed_kind_known(header.type))")
    assert feed < unknown
    block = source[feed:unknown]
    assert "machine_index == NONE" in block and "_game_connection_network_client" in block
    assert "network_connection_last_read_was_unreliable()" in block
    assert "opence_wire_kill_feed_heard(allowed)" in block
    assert "distributed_kill_feed_sent = NONE;\n\topence_wire_kill_feed_new_game();" in source
    send = source[source.index("static void distributed_send_kill_feed_to("):]
    send = send[:send.index("\n}\n")]
    assert "if (!opence_wire_host_machine_reads_shield_look(machine_index))\n\t\treturn;" in send
    assert "distributed_tell_kill_feed(machine_index);" in source and "distributed_tell_kill_feed(NONE);" in source
    wire = read("source/networking/opence_wire_game.c")
    assert "} opence_wire_kill_feed = { TRUE, FALSE };" in wire
    rules = read("port/linux/game/network_rules.h")
    assert re.search(r"#define NETWORK_RULES_KILL_FEED_KIND 114\b", rules)
    assert re.search(r"#define NETWORK_RULES_KILL_FEED_SIZE 12\b", rules)
