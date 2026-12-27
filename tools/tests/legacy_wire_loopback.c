/* legacy_wire_loopback.c: a Halo 1 network game between a machine of ours
and a Legacy (OpenCE) machine of network 44, 45 or 46, both ways, played as
the messages each side sends, over a UDP socket on the loopback address.
tools/test_legacy_wire.py builds it with the game's packet table and encoder
(source/networking/network_messages.c, source/memory/data_*.c, compiled as
the build compiles them), the OpenCE compatibility wire
(source/networking/opence_wire.c), the layouts (port/linux/game/network_rules.c)
and the chat bridge (port/linux/src/delta_chat_bridge.c).

Each game: the join (the join request with its version word, the host's
answer, the game's settings record in its pieces), play (each side's game
update, then a chat line each way, as the distributed messages carry them,
in UTF-8 where the join offered it), and the leave (the client's, after the
lobby and after the game, and the host's).

Our side is our code. The Legacy side is written here from our spec of it
(docs/opence-compat.md), never from their code: how their host of each
number reads a join word, the join word their client of each number sends,
and where it goes in the request. Both sides use the one packet codec,
which is the Xbox game's (its bytes against upstream's table:
tools/test_network_messages.py).

What this does not play: the connection layer (network_connection.c: its
sequence numbers, resends and keep-alives), the game itself on a map, and a
real OpenCE build. The cross-play gate does (the command repository's
crossplay.yml, tools/crossplay_test.py).

Prints one line a step ("ok ..." or "FAIL ...") and the count of failures;
exits 1 on any. Every `long` of the game is 32 bits: int here. */

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "port/linux/include/halo_port_limits.h"
#include "port/linux/game/network_rules.h"
#include "source/networking/opence_wire.h"
#include "delta_chat_bridge.h"

/* ---------- the game's (network_messages.h, in its order) */

enum
{
	MESSAGE_TYPE_COUNT = 35,
	SERVER_MACHINE_ACCEPTED = 4,
	SERVER_GAME_SETTINGS_UPDATE = 6,
	SERVER_GRACEFUL_GAME_EXIT_PREGAME = 9,
	CLIENT_JOIN_GAME_REQUEST = 12,
	CLIENT_GRACEFUL_GAME_EXIT_PREGAME = 18,
	SERVER_GAME_UPDATE = 20,
	CLIENT_GAME_UPDATE = 25,
	CLIENT_GRACEFUL_GAME_EXIT_POSTGAME = 34,

	/* the packet classes (network_messages.c's group) */
	CLASS_SERVER_PREGAME = 2,
	CLASS_CLIENT_PREGAME = 3,
	CLASS_SERVER_INGAME = 4,
	CLASS_CLIENT_INGAME = 5,
	CLASS_CLIENT_POSTGAME = 7,

	/* the message header's kinds (bungie_net/common/message_header.h) */
	MESSAGE_KIND_DATA = 2,
	MESSAGE_KIND_PACKET = 3,
};

void initialize_network_game_packets(void);
void *create_network_game_message(int message_type, const void *message_struct, short message_struct_size);
void *create_network_game_message_with_tail_bytes(int message_type, const void *message_struct,
	short message_struct_size, const void *tail, short tail_size);
unsigned char decode_network_game_message(void *message_struct, const void *encoded_message,
	short *encoded_message_size, short *packet_type, short *packet_version, int expected_packet_class);

/* (tools/test_legacy_wire.py: each message structure's size, compiled with
network_messages.c) */
extern const int network_messages_test_sizes[MESSAGE_TYPE_COUNT];
#define message_sizes network_messages_test_sizes

/* ---------- what the units need of the rest of the game */

char temporary[256];
static unsigned char captured[0x4000];
static unsigned int captured_size;

void *create_message(int type, const void *data, unsigned int data_size, void *buffer, unsigned short buffer_size)
{
	(void)type;
	if (data_size > sizeof(captured) || data_size > buffer_size)
		return NULL;
	memcpy(captured, data, data_size);
	captured_size = data_size;
	return buffer;
}

void display_assert(char *information, char *file, int line, unsigned char fatal)
{
	fprintf(stderr, "assert %s:%d %s%s\n", file, line, information ? information : "", fatal ? " (fatal)" : "");
}

void release_assert_failed(const char *information, const char *file, int line, unsigned char fatal)
{
	display_assert((char *)information, (char *)file, line, fatal);
	exit(1);
}

void system_exit(int code)
{
	exit(code ? code : 1);
}

void error(int priority, const char *format, ...)
{
	va_list arguments;

	(void)priority;
	va_start(arguments, format);
	vfprintf(stderr, format, arguments);
	va_end(arguments);
	fputc('\n', stderr);
}

unsigned int system_milliseconds(void) { return 1; }
int halo_linux_vsnprintf(char *buffer, size_t count, const char *format, va_list arguments) { return vsnprintf(buffer, count, format, arguments); }
char *csprintf(char *buffer, char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	vsnprintf(buffer, sizeof(temporary), format, arguments);
	va_end(arguments);
	return buffer;
}
void *csmemcpy(void *destination, const void *source, unsigned int size) { return memmove(destination, source, size); }
void *csmemset(void *buffer, int c, unsigned int size) { return memset(buffer, c, size); }
char *csstrcpy(char *destination, const char *source) { return strcpy(destination, source); }
char *csstrncpy(char *s1, const char *s2, unsigned int size) { return strncpy(s1, s2, size); }

/* ---------- checks */

static int failures;

static void check(int condition, const char *game, const char *step)
{
	printf("%s %s: %s\n", condition ? "ok" : "FAIL", game, step);
	if (!condition)
		failures++;
}

/* ---------- the loopback: two sockets on 127.0.0.1, a datagram each
message, its first two bytes the message header (big-endian: its size in
bits 4 to 15, its kind in bits 2 and 3), as the game's connection carries it */

struct machine
{
	int socket;
	struct sockaddr_in address;
};

static int machine_open(struct machine *machine)
{
	socklen_t length = sizeof(machine->address);

	machine->socket = socket(AF_INET, SOCK_DGRAM, 0);
	if (machine->socket < 0)
		return 0;
	memset(&machine->address, 0, sizeof(machine->address));
	machine->address.sin_family = AF_INET;
	machine->address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	machine->address.sin_port = 0;
	return bind(machine->socket, (struct sockaddr *)&machine->address, sizeof(machine->address)) == 0 &&
		getsockname(machine->socket, (struct sockaddr *)&machine->address, &length) == 0;
}

static int machine_send(struct machine const *from, struct machine const *to, int kind, unsigned char const *body,
	int size)
{
	unsigned char datagram[0x1000];
	unsigned header = (unsigned)(2 + size) << 4 | (unsigned)kind << 2;

	if (size < 0 || 2 + size > (int)sizeof(datagram) || 2 + size > 0xFFF)
		return 0;
	datagram[0] = (unsigned char)(header >> 8);
	datagram[1] = (unsigned char)header;
	memcpy(datagram + 2, body, (size_t)size);
	return sendto(from->socket, datagram, (size_t)(2 + size), 0, (struct sockaddr const *)&to->address,
		sizeof(to->address)) == 2 + size;
}

/* the next datagram (within a second), its body into body: its size, or -1;
its kind in *kind, and whether it came from from */
static int machine_receive(struct machine const *at, struct machine const *from, int *kind, unsigned char *body,
	int room)
{
	unsigned char datagram[0x1000];
	struct pollfd wait = { at->socket, POLLIN, 0 };
	struct sockaddr_in source;
	socklen_t length = sizeof(source);
	ssize_t got;
	unsigned header;

	if (poll(&wait, 1, 1000) != 1)
		return -1;
	got = recvfrom(at->socket, datagram, sizeof(datagram), 0, (struct sockaddr *)&source, &length);
	if (got < 2 || source.sin_port != from->address.sin_port || source.sin_addr.s_addr != from->address.sin_addr.s_addr)
		return -1;
	header = (unsigned)datagram[0] << 8 | datagram[1];
	if ((int)(header >> 4) != got || got - 2 > room)
		return -1;
	*kind = (int)(header >> 2 & 3);
	memcpy(body, datagram + 2, (size_t)(got - 2));
	return (int)(got - 2);
}

/* a game message, encoded by the game's codec, sent from one machine and
decoded at the other into decoded (its structure's size): whether it came
over as it went, of its type and class, and decoded to what was sent */
static int message_over(struct machine const *from, struct machine const *to, int type, void const *message,
	int expected_class, void *decoded, unsigned char const *tail, int tail_size, unsigned char *received,
	int *received_size)
{
	unsigned char sent[0x1000];
	int sent_size, size, kind;
	short encoded_size, packet_type = (short)type, packet_version = 1;

	captured_size = 0;
	if (!(tail_size ? create_network_game_message_with_tail_bytes(type, message, (short)message_sizes[type], tail,
		(short)tail_size) : create_network_game_message(type, message, (short)message_sizes[type])))
	{
		return 0;
	}
	sent_size = (int)captured_size;
	memcpy(sent, captured, captured_size);
	if (!machine_send(from, to, MESSAGE_KIND_PACKET, sent, sent_size))
		return 0;
	size = machine_receive(to, from, &kind, received, 0x1000);
	if (size != sent_size || kind != MESSAGE_KIND_PACKET || memcmp(received, sent, (size_t)size))
		return 0;
	*received_size = size;
	encoded_size = (short)size;
	memset(decoded, 0, (size_t)message_sizes[type]);
	return decode_network_game_message(decoded, received, &encoded_size, &packet_type, &packet_version,
		expected_class) && packet_type == type && !memcmp(decoded, message, (size_t)message_sizes[type]);
}

/* ---------- the Legacy side, from our spec of it (docs/opence-compat.md):
a build of network 44 (no join features), 45 (UTF-8 chat and enemy vehicle
entry, bits 14 and 15, to a host that advertises 0x08) or 46 (its hosts
advertise 44 with 0x08 and 0x10; lobby status, bit 13, too). Every one of
them sends the join request of 42's layout: 236 bytes past the 0x70, the
version word big-endian at 234 */

enum
{
	LEGACY_TAIL = 236,
	LEGACY_WORD_AT = 234,
	LEGACY_ADVERTISED = 44,
};

/* the flags a Legacy host of the build advertises (distributed, and its
optional parts) */
static unsigned legacy_host_flags(int build)
{
	return 0x01u | (build >= 45 ? 0x08u : 0) | (build >= 46 ? 0x10u : 0);
}

/* whether their host of the build takes a join word, and the features it
then plays (bits 13 to 15) */
static int legacy_host_takes(int build, unsigned word, unsigned *features)
{
	unsigned number = word;

	*features = 0;
	if (build >= 46 && (word & ~0xE000u) == 46 && (word & 0x2000u))
	{
		*features = word & 0xE000u;
		number = 46;
	}
	else if (build >= 45 && (word & ~0xC000u) == 45)
	{
		*features = word & 0xC000u;
		number = 45;
	}
	return number >= 43 && number <= (unsigned)build;
}

/* the join word their client of the build sends a host that advertised
version and flags */
static unsigned legacy_client_word(int build, unsigned version, unsigned flags)
{
	if (build >= 46 && (flags & 0x08) && ((flags & 0x10) || version == 46))
		return 46 | 0xE000u;
	if (build >= 45 && (flags & 0x08))
		return 45 | 0xC000u;
	return build < (int)version ? (unsigned)build : version;
}

static void legacy_tail(unsigned word, unsigned char *tail)
{
	memset(tail, 0, LEGACY_TAIL);
	tail[LEGACY_WORD_AT] = (unsigned char)(word >> 8);
	tail[LEGACY_WORD_AT + 1] = (unsigned char)word;
}

/* ---------- our host's reading of a join request
(network_server_message_handler.c's network_game_server_join_word_dropped,
which tools/test_legacy_wire.py checks is still this; every host of ours
reads feature bits: opence_wire_game.c's opence_wire_host_reads_features) */

static int our_host_drops(unsigned announce, unsigned char const *tail, int tail_size)
{
	int word;

	if (!network_rules_join_request_refused(announce, tail, tail_size))
		return 0;
	word = network_rules_join_request_word(announce, tail, tail_size);
	return word < 0 || !opence_wire_join_word_taken((unsigned)word, announce, 1);
}

/* ---------- one game */

struct game
{
	char name[96];
	/* the host and the client are ours or Legacy's (their build: 44 to 46) */
	int host_legacy;
	int client_legacy;
	/* our clients' maximum (45 built in, 46 from the published table) */
	unsigned maximum;
};

static void play(struct game const *game)
{
	struct machine host, client;
	unsigned char received[0x1000], tail[1024];
	unsigned char *message, *decoded;
	unsigned flags, word, features = 0;
	int received_size = 0, tail_size, legacy_build;
	char const *name = game->name;

	legacy_build = game->host_legacy ? game->host_legacy : game->client_legacy;
	if (!machine_open(&host) || !machine_open(&client))
	{
		check(0, name, "the loopback sockets");
		return;
	}
	message = calloc(1, 0x4000);
	decoded = calloc(1, 0x4000);

	/* ---- the join */

	/* (what the host advertised: ours, 44 with 0x08, and 0x10 in its lobby) */
	flags = game->host_legacy ? legacy_host_flags(game->host_legacy) :
		HALO_PORT_ADVERTISED_DISTRIBUTED_FLAG | opence_wire_advertised_flags(1, 1);
	if (game->client_legacy)
	{
		word = legacy_client_word(game->client_legacy, LEGACY_ADVERTISED, flags);
		legacy_tail(word, tail);
		tail_size = LEGACY_TAIL;
	}
	else
	{
		word = opence_wire_join_word(LEGACY_ADVERTISED, 1, flags, game->maximum);
		tail_size = network_rules_join_request_tail_word(LEGACY_ADVERTISED, word, tail, (int)sizeof(tail));
		check(tail_size == LEGACY_TAIL && tail[LEGACY_WORD_AT] == (unsigned char)(word >> 8) &&
			tail[LEGACY_WORD_AT + 1] == (unsigned char)word, name, "our join request carries 42's tail, the word at 234");
	}
	/* (the request: the machine's name in 16-bit characters, a token, the
	hardware id) */
	memset(message, 0, (size_t)message_sizes[CLIENT_JOIN_GAME_REQUEST]);
	{
		static const char machine_name[] = "Loopback";
		int index;

		for (index = 0; machine_name[index]; index++)
			message[index * 2] = (unsigned char)machine_name[index];
		for (index = 0; index < 0x10; index++)
			message[0x40 + index] = (unsigned char)(0xA0 + index);
		memcpy(message + 0x50, "0123456789abcdef0123456789abcdef", 0x20);
	}
	check(message_over(&client, &host, CLIENT_JOIN_GAME_REQUEST, message, CLASS_CLIENT_PREGAME, decoded, tail,
		tail_size, received, &received_size), name, "the join request reaches the host as sent");
	{
		unsigned char const *got_tail = received + 1 + 0x70;
		int got_tail_size = received_size - 2 - 0x70;

		if (game->host_legacy)
		{
			unsigned got = got_tail_size == LEGACY_TAIL ?
				(unsigned)got_tail[LEGACY_WORD_AT] << 8 | got_tail[LEGACY_WORD_AT + 1] : 0;

			check(legacy_host_takes(game->host_legacy, got, &features), name, "their host takes our join word");
			check(features == (game->host_legacy >= 46 ? 0xE000u : game->host_legacy >= 45 ? 0xC000u : 0), name,
				"with the features their host reads");
		}
		else
		{
			int got = network_rules_join_request_word(LEGACY_ADVERTISED, got_tail, got_tail_size);

			check(!our_host_drops(LEGACY_ADVERTISED, got_tail, got_tail_size), name, "our host takes their join word");
			check(got >= 0 && opence_wire_join_word_read((unsigned)got, 1, &features) &&
				features == (game->client_legacy >= 46 ? 0xE000u : game->client_legacy >= 45 ? 0xC000u : 0), name,
				"with the features their client offered");
		}
	}
	/* (the host's answer: the machine's index and the game's) */
	memset(message, 0, (size_t)message_sizes[SERVER_MACHINE_ACCEPTED]);
	message[0] = 1;
	message[4] = 0x5A;
	check(message_over(&host, &client, SERVER_MACHINE_ACCEPTED, message, CLASS_SERVER_PREGAME, decoded, NULL, 0,
		received, &received_size), name, "the host's answer reaches the client");
	/* (the game's settings: 44's record, which 45 and 46 keep, in pieces of
	0xE00: its total, the piece's offset and length, its bytes) */
	{
		struct network_rules_layout layout;
		unsigned char *record = calloc(1, 0x4000), *rebuilt = calloc(1, 0x4000);
		int total, offset, pieces_ok = 1;

		network_rules_layout_built_in(LEGACY_ADVERTISED, &layout);
		total = layout.settings_size;
		check(total == 13200, name, "44's settings record is 13,200 bytes");
		for (offset = 0; offset < total; offset++)
			record[offset] = (unsigned char)(offset * 7 + 3);
		for (offset = 0; offset < total && total <= 0x4000; offset += HALO_PORT_NETWORK_GAME_SETTINGS_FRAGMENT_SIZE)
		{
			int length = total - offset < HALO_PORT_NETWORK_GAME_SETTINGS_FRAGMENT_SIZE ? total - offset :
				HALO_PORT_NETWORK_GAME_SETTINGS_FRAGMENT_SIZE;
			unsigned short header[4] = { (unsigned short)total, (unsigned short)offset, (unsigned short)length, 0 };

			memset(message, 0, (size_t)message_sizes[SERVER_GAME_SETTINGS_UPDATE]);
			memcpy(message, header, sizeof(header));
			memcpy(message + 8, record + offset, (size_t)length);
			if (!message_over(&host, &client, SERVER_GAME_SETTINGS_UPDATE, message, CLASS_SERVER_PREGAME, decoded,
				NULL, 0, received, &received_size))
			{
				pieces_ok = 0;
				break;
			}
			memcpy(&header, decoded, sizeof(header));
			if (header[0] != total || header[1] != offset || header[2] != length)
				pieces_ok = 0;
			memcpy(rebuilt + header[1], decoded + 8, header[2]);
		}
		check(pieces_ok && !memcmp(rebuilt, record, (size_t)total), name,
			"the settings record arrives whole, piece by piece");
		free(record);
		free(rebuilt);
	}

	/* ---- play: a game update each way, then a chat line each way */

	/* (its update number and a player's action; the host's, its update
	number, random seed and game time) */
	memset(message, 0, (size_t)message_sizes[CLIENT_GAME_UPDATE]);
	{
		uint32_t number = 0x21;
		short players = 1;

		memcpy(message, &number, sizeof(number));
		memcpy(message + 6, &players, sizeof(players));
	}
	check(message_over(&client, &host, CLIENT_GAME_UPDATE, message, CLASS_CLIENT_INGAME, decoded, NULL, 0,
		received, &received_size), name, "the client's game update reaches the host");
	memset(message, 0, (size_t)message_sizes[SERVER_GAME_UPDATE]);
	{
		uint32_t number = 0x22, seed = 0x1234567, time = 900;

		memcpy(message, &number, sizeof(number));
		memcpy(message + 4, &seed, sizeof(seed));
		memcpy(message + 8, &time, sizeof(time));
	}
	check(message_over(&host, &client, SERVER_GAME_UPDATE, message, CLASS_SERVER_INGAME, decoded, NULL, 0,
		received, &received_size), name, "the host's game update reaches the client");
	{
		/* (a line: the client's up, the host's down to it; UTF-8 only where
		the join offered it and the host reads it, else the client's ASCII;
		the distributed header and 44's 4 further bytes, its epoch) */
		static const char said[] = "gg caf\xc3\xa9 \xe4\xbd\xa0\xe5\xa5\xbd";
		int utf8 = (features & HALO_PORT_JOIN_UTF8) != 0;
		int kinds[2] = { DELTA_CHAT_BRIDGE_UP, DELTA_CHAT_BRIDGE_DOWN };
		int turn;

		for (turn = 0; turn < 2; turn++)
		{
			struct machine *from = turn ? &host : &client, *to = turn ? &client : &host;
			struct delta_chat_bridge_line line, back;
			unsigned char plain[8 + DELTA_CHAT_BRIDGE_LINE_SIZE], wire[64 + DELTA_CHAT_BRIDGE_LINE_SIZE];
			unsigned char stripped[64 + DELTA_CHAT_BRIDGE_LINE_SIZE];
			unsigned header = (unsigned)sizeof(plain) << 4 | MESSAGE_KIND_DATA << 2;
			uint32_t epoch = 0;
			int size, kind, stripped_size;
			char wanted[DELTA_CHAT_BRIDGE_TEXT_SIZE];

			memset(&line, 0, sizeof(line));
			line.player = 1;
			delta_chat_bridge_text_for(said, (int)strlen(said), utf8, line.text);
			delta_chat_bridge_text_for(said, (int)strlen(said), utf8, wanted);
			memset(plain, 0, sizeof(plain));
			plain[0] = (unsigned char)header;
			plain[1] = (unsigned char)(header >> 8);
			plain[2] = (unsigned char)kinds[turn];
			plain[3] = 1;
			plain[4] = 0x10;
			delta_chat_bridge_write_line(plain + 8, &line);
			size = network_rules_header_expand(plain, (int)sizeof(plain), wire, (int)sizeof(wire),
				NETWORK_RULES_EPOCH_HEADER_EXTRA, 1, 3);
			check(size == (int)sizeof(plain) + NETWORK_RULES_EPOCH_HEADER_EXTRA && machine_send(from, to,
				MESSAGE_KIND_DATA, wire, size), name, turn ? "the host's chat line goes out" : "the client's chat line goes out");
			size = machine_receive(to, from, &kind, received, (int)sizeof(received));
			stripped_size = size > 0 ? network_rules_header_strip(received, size, stripped, NETWORK_RULES_EPOCH_HEADER_EXTRA,
				1, 3, 0, &epoch) : 0;
			check(kind == MESSAGE_KIND_DATA && size == (int)sizeof(plain) + NETWORK_RULES_EPOCH_HEADER_EXTRA &&
				received[2] == kinds[turn] && stripped_size == (int)sizeof(plain) && epoch == 3 &&
				delta_chat_bridge_read_line(stripped + 8, stripped_size - 8, &back) && !strcmp(back.text, wanted),
				name, turn ? "the host's line reads the same at the client" : "the client's line reads the same at the host");
			if (turn == 0)
			{
				check(utf8 == (legacy_build >= 45), name, utf8 ? "the line went as UTF-8" : "the line went as ASCII");
			}
		}
	}

	/* ---- the leave: the client's, in the lobby and after a game, and the host's */

	memset(message, 0, 4);
	message[0] = 1;
	check(message_over(&client, &host, CLIENT_GRACEFUL_GAME_EXIT_PREGAME, message, CLASS_CLIENT_PREGAME, decoded, NULL,
		0, received, &received_size), name, "the client's leave from the lobby reaches the host");
	check(message_over(&client, &host, CLIENT_GRACEFUL_GAME_EXIT_POSTGAME, message, CLASS_CLIENT_POSTGAME, decoded,
		NULL, 0, received, &received_size), name, "the client's leave after the game reaches the host");
	check(message_over(&host, &client, SERVER_GRACEFUL_GAME_EXIT_PREGAME, message, CLASS_SERVER_PREGAME, decoded,
		NULL, 0, received, &received_size), name, "the host's leave reaches the client");

	close(host.socket);
	close(client.socket);
	free(message);
	free(decoded);
}

int main(void)
{
	struct game games[16];
	int count = 0, build, maximum, index;

	initialize_network_game_packets();

	/* our client to their host of each number (with our built-in maximum,
	and the published table's), and their client of each to our host */
	for (build = 44; build <= 46; build++)
	{
		for (maximum = 45; maximum <= 46; maximum++)
		{
			struct game *game = &games[count++];

			memset(game, 0, sizeof(*game));
			snprintf(game->name, sizeof(game->name), "ours joins Legacy %d (maximum %d)", build, maximum);
			game->host_legacy = build;
			game->maximum = (unsigned)maximum;
		}
	}
	for (build = 44; build <= 46; build++)
	{
		struct game *game = &games[count++];

		memset(game, 0, sizeof(*game));
		snprintf(game->name, sizeof(game->name), "Legacy %d joins ours", build);
		game->client_legacy = build;
		game->maximum = 45;
	}
	for (index = 0; index < count; index++)
		play(&games[index]);

	/* what our host of 44 drops: another number, and the short request of
	a build too old to play 44 (a console's) */
	{
		unsigned char tail[LEGACY_TAIL];

		legacy_tail(47, tail);
		check(our_host_drops(LEGACY_ADVERTISED, tail, LEGACY_TAIL), "our host", "drops a join word of 47");
		legacy_tail(46 | 0x8000u, tail);
		check(our_host_drops(LEGACY_ADVERTISED, tail, LEGACY_TAIL), "our host", "drops 46 with features but no lobby bit");
		check(our_host_drops(LEGACY_ADVERTISED, tail, 0), "our host", "drops a join request with no version word");
	}

	printf("%d failures\n", failures);
	return failures != 0;
}
