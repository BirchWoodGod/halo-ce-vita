/*
NETWORK_CLIENT_MESSAGE_HANDLER.C

symbols in this file:
00116AB0 00b0:
	_network_game_client_handle_message_server_game_advertise (0000)
00116B60 0090:
	_network_game_client_handle_message_server_pong (0000)
00116BF0 00a0:
	_network_game_client_handle_message_server_machine_accepted (0000)
00116C90 00a0:
	_network_game_client_handle_message_server_machine_rejected (0000)
00116D30 0130:
	_network_game_client_handle_message_server_game_settings_update (0000)
00116E60 0100:
	_network_game_client_handle_message_server_pregame_countdown (0000)
00116F60 00e0:
	_network_game_client_handle_message_server_pregame_keep_alive (0000)
00117040 00e0:
	_network_game_client_handle_message_server_postgame_keep_alive (0000)
00117120 00d0:
	_network_game_client_handle_message_server_begin_game (0000)
001171F0 00b0:
	_network_game_client_handle_message_server_graceful_game_exit_pregame (0000)
001172A0 00c0:
	_network_game_client_handle_message_server_game_update (0000)
00117360 00c0:
	_network_game_client_handle_message_server_add_player_ingame (0000)
00117420 00c0:
	_network_game_client_handle_message_server_remove_player_ingame (0000)
001174E0 00a0:
	_network_game_client_handle_message_server_game_over (0000)
00117580 00c0:
	_network_game_client_handle_message_server_switch_to_pregame (0000)
00117640 00b0:
	_network_game_client_handle_message_server_graceful_game_exit_postgame (0000)
001176F0 0440:
	_network_game_client_handle_message (0000)
00281928 0045:
	??_C@_0EF@JEKJBGGG@ignoring?5an?5advertised?5game?5beca@ (0000)
00281970 0038:
	??_C@_0DI@DKMFJKNC@failed?5to?5decode?5a?5message_serve@ (0000)
002819A8 003e:
	??_C@_0DO@KGHCHMKG@ignoring?5a?5pong?5message?5because?5@ (0000)
002819E8 002e:
	??_C@_0CO@MNCKPDII@failed?5to?5decode?5a?5message_serve@ (0000)
00281A18 005e:
	??_C@_0FO@MDHPOCDK@ignoring?5a?5message_server_machin@ (0000)
00281A78 003a:
	??_C@_0DK@OHJLEEJA@failed?5to?5decode?5a?5message_serve@ (0000)
00281AB8 005e:
	??_C@_0FO@KFHDMLDG@ignoring?5a?5message_server_machin@ (0000)
00281B18 003a:
	??_C@_0DK@NPFONKEC@failed?5to?5decode?5a?5message_serve@ (0000)
00281B58 0048:
	??_C@_0EI@MBCELKHN@ignoring?5a?5message_server_game_s@ (0000)
00281BA0 0055:
	??_C@_0FF@MOCCMIII@failed?5to?5handle?5a?5message_serve@ (0000)
00281BF8 003e:
	??_C@_0DO@CFANMJHG@failed?5to?5decode?5a?5message_serve@ (0000)
00281C38 0033:
	??_C@_0DD@BCJHCHJP@network_game_client_game_setting@ (0000)
00281C6C 0017:
	??_C@_0BH@BJKENKMM@source_address?5?$CB?$DN?5NULL?$AA@ (0000)
00281C84 003b:
	??_C@_0DL@LEGDIILJ@c?3?2halo?2SOURCE?2networking?2networ@ (0000)
00281CC0 0045:
	??_C@_0EF@KFKEPLOD@ignoring?5a?5message_server_pregam@ (0000)
00281D08 0052:
	??_C@_0FC@JHBFLLPP@failed?5to?5handle?5a?5message_serve@ (0000)
00281D5C 003b:
	??_C@_0DL@LHJKBMIA@failed?5to?5decode?5a?5message_serve@ (0000)
00281D98 0046:
	??_C@_0EG@IAKPIALP@ignoring?5a?5message_server_pregam@ (0000)
00281DE0 0053:
	??_C@_0FD@ECPEPJNC@failed?5to?5handle?5a?5message_serve@ (0000)
00281E34 003c:
	??_C@_0DM@GMAKBHHC@failed?5to?5decode?5a?5message_serve@ (0000)
00281E70 0047:
	??_C@_0EH@IABGEGJI@ignoring?5a?5message_server_postga@ (0000)
00281EB8 0055:
	??_C@_0FF@PKNMLFIC@failed?5to?5handle?5a?5message_serve@ (0000)
00281F10 003d:
	??_C@_0DN@BIGGNOLB@failed?5to?5decode?5a?5message_serve@ (0000)
00281F50 0046:
	??_C@_0EG@KGCDAEPA@ignoring?5a?5message_server_begin_@ (0000)
00281F98 004c:
	??_C@_0EM@LHDJIHFO@failed?5to?5handle?5a?5message_serve@ (0000)
00281FE4 0034:
	??_C@_0DE@OPOJGBIB@failed?5to?5decode?5a?5message_serve@ (0000)
00282018 002e:
	??_C@_0CO@IDLMDGAP@network_game_client_game_has_sta@ (0000)
00282048 0056:
	??_C@_0FG@NGBIOKLC@ignoring?5a?5message_server_gracef@ (0000)
002820A0 005c:
	??_C@_0FM@DIGPPEBG@failed?5to?5handle?5a?5message_serve@ (0000)
00282100 0044:
	??_C@_0EE@ECCKOGDL@failed?5to?5decode?5a?5message_serve@ (0000)
00282148 0047:
	??_C@_0EH@MEBMJMKF@ignoring?5a?5message_server_game_u@ (0000)
00282190 004a:
	??_C@_0EK@HLKFMGH@failed?5to?5handle?5a?5message_serve@ (0000)
002821DC 0035:
	??_C@_0DF@IIILBLL@failed?5to?5decode?5a?5message_serve@ (0000)
00282214 0030:
	??_C@_0DA@NKCCMGPH@network_game_client_handle_game_@ (0000)
00282248 004d:
	??_C@_0EN@FKBHABAC@ignoring?5a?5message_server_add_pl@ (0000)
00282298 0050:
	??_C@_0FA@NACEIJGI@failed?5to?5handle?5a?5message_serve@ (0000)
002822E8 003b:
	??_C@_0DL@FGDEKFMJ@failed?5to?5decode?5a?5message_serve@ (0000)
00282324 0030:
	??_C@_0DA@ICGCINCO@network_game_client_add_player_t@ (0000)
00282358 0050:
	??_C@_0FA@IBHOBKAI@ignoring?5a?5message_server_remove@ (0000)
002823A8 0053:
	??_C@_0FD@OLBMGIKB@failed?5to?5handle?5a?5message_serve@ (0000)
002823FC 003e:
	??_C@_0DO@GODOOHMN@failed?5to?5decode?5a?5message_serve@ (0000)
0028243C 002b:
	??_C@_0CL@NBDIBGCC@network_game_client_remove_playe@ (0000)
00282468 0045:
	??_C@_0EF@DDKCBEG@ignoring?5a?5message_server_game_o@ (0000)
002824B0 0048:
	??_C@_0EI@BGOBBEDF@failed?5to?5handle?5a?5message_serve@ (0000)
002824F8 0043:
	??_C@_0ED@LKOOJPFP@failed?5to?5decode?5a?5message_serve@ (0000)
00282540 004d:
	??_C@_0EN@IMILJCHD@ignoring?5a?5message_server_switch@ (0000)
00282590 0055:
	??_C@_0FF@LPOEGCEN@failed?5to?5handle?5a?5message_serve@ (0000)
002825E8 002f:
	??_C@_0CP@KPJNEAOB@network_game_client_switch_to_pr@ (0000)
00282618 003b:
	??_C@_0DL@DIFCCPGE@failed?5to?5decode?5a?5message_serve@ (0000)
00282658 0057:
	??_C@_0FH@MFCGNFNN@ignoring?5a?5message_server_gracef@ (0000)
002826B0 005f:
	??_C@_0FP@KCFNLJEN@failed?5to?5handle?5a?5message_serve@ (0000)
00282710 0054:
	??_C@_0FE@LHBDFEJN@failed?5to?5decode?5a?5message_serve@ (0000)
00282764 003a:
	??_C@_0DK@BPCDJE@client?5received?5a?5malformed?1dama@ (0000)
002827A0 0039:
	??_C@_0DJ@ILEOJBLB@client?5received?5low?9level?5error?5@ (0000)
002827DC 0038:
	??_C@_0DI@MKDILEED@client?5received?5a?5bad?5message?5ty@ (0000)
00282814 0037:
	??_C@_0DH@DOCAAFEI@unknown?5packet?5type?5received?5fro@ (0000)
00282850 004f:
	??_C@_0EP@PCPAJAJP@network_game_client_handle_messa@ (0000)
002828A0 0045:
	??_C@_0EF@GBNHBHMJ@network_game_client_handle_messa@ (0000)
002828E8 003d:
	??_C@_0DN@ODDAPCAH@network_game_client_handle_messa@ (0000)
00282928 0048:
	??_C@_0EI@EDFDAGJM@network_game_client_handle_messa@ (0000)
00282970 0045:
	??_C@_0EF@HHBDNBDF@network_game_client_handle_messa@ (0000)
002829B8 003f:
	??_C@_0DP@KPKJEOKA@network_game_client_handle_messa@ (0000)
002829F8 004e:
	??_C@_0EO@BMIPGLHI@network_game_client_handle_messa@ (0000)
00282A48 003e:
	??_C@_0DO@CAKHJPLK@network_game_client_handle_messa@ (0000)
00282A88 0047:
	??_C@_0EH@IEIFIIEF@network_game_client_handle_messa@ (0000)
00282AD0 0046:
	??_C@_0EG@NOAJAKOF@network_game_client_handle_messa@ (0000)
00282B18 0045:
	??_C@_0EF@OEBFMPPP@network_game_client_handle_messa@ (0000)
00282B60 0048:
	??_C@_0EI@JILEDHBD@network_game_client_handle_messa@ (0000)
00282BA8 0044:
	??_C@_0EE@JFCCKCCI@network_game_client_handle_messa@ (0000)
00282BF0 0044:
	??_C@_0EE@DBJLIDDD@network_game_client_handle_messa@ (0000)
00282C34 0038:
	??_C@_0DI@MEGCHKLI@network_game_client_handle_messa@ (0000)
00282C70 0042:
	??_C@_0EC@DCBNODDF@network_game_client_handle_messa@ (0000)
00282CB4 0037:
	??_C@_0DH@OBKILCJH@client?5received?5a?5message?5with?5a@ (0000)
00282CEC 0032:
	??_C@_0DC@OIBJKL@client?5received?5client?5message?5w@ (0000)
00282D20 0054:
	??_C@_0FE@FDBDJMOG@client?5?$CG?$CG?5message?5?$CG?$CG?5?$CImessage_si@ (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "bungie_net/common/message_header.h"
#include "bungie_net/network/transport.h"
#include "bungie_net/network/transport_endpoint_winsock.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "networking/network_client_manager.h"
#include "networking/network_client_message_handler.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_game_protocol.h"
#include "networking/network_messages.h"
#ifdef HALO_GAME_BROWSER
#include "networking/network_connection.h"
#include "map_share.h" /* port: map sharing's messages to the map bot's fetch */
#include "net_monitor.h" /* port: the server monitor (port/linux/game/net_monitor.c) */
#endif
unsigned delta_peer_game_host_number(void); /* port/linux/src/delta_peer_game.c */
int delta_peer_game_host_agreed_mcc_maps(void); /* port/linux/src/delta_peer_game.c */
#include "mcc_identity.h" /* port: the host's MCC content digest in a 43 record */
#include "networking/opence_wire.h" /* port: the OpenCE compatibility wire */

/* port/linux/game/network_distributed.c's */
void network_distributed_handle_message(long machine_index, word const *message, word size);
boolean network_distributed_lobby_message(long machine_index, void const *message, word size, boolean from_stream);
boolean network_distributed_mcc_share_message(long machine_index, void const *message, word size);

/* ---------- constants */

#define NETWORK_CLIENT_MESSAGE_HANDLER_FILE "c:\\halo\\SOURCE\\networking\\network_client_message_handler.c"

enum
{
	/* the native builds' protocol and session limits
	(port/linux/include/halo_port_limits.h) */
	NETWORK_GAME_MESSAGE_VERSION = HALO_PORT_NETWORK_GAME_MESSAGE_VERSION,
	TRANSPORT_NONCE_LENGTH = 8,
	TRANSPORT_ERROR_MESSAGE_TEXT_LENGTH = 0x80,
	MAXIMUM_NETWORK_MACHINE_COUNT = HALO_PORT_MAXIMUM_NETWORK_MACHINES,
	NETWORK_GAME_NAME_LENGTH = 16,
	MAXIMUM_NUMBER_OF_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	JOIN_GAME_TOKEN_LENGTH = 16,
};

#define MINIMUM_TRANSPORT_ERROR_MESSAGE_SIZE (sizeof(word) + TRANSPORT_ERROR_MESSAGE_TEXT_LENGTH + sizeof(byte))

enum
{
	_message_type_error = 1,
	_message_type_data = 2,
};

enum network_game_client_state
{
	_network_game_client_state_searching,
	_network_game_client_state_joining,
	_network_game_client_state_pregame,
	_network_game_client_state_ingame,
	_network_game_client_state_postgame,
	NUMBER_OF_NETWORK_GAME_CLIENT_STATES,
};

enum network_game_packet_class
{
	_network_game_packet_class_advertisement = 1,
	_network_game_packet_class_pregame = 2,
	_network_game_packet_class_ingame = 4,
	_network_game_packet_class_postgame = 6,
};

/* ---------- macros */

/* ---------- structures */

struct network_game_client;

typedef char network_game_players_offset_assert[
	offsetof(struct network_game, players) == HALO_PORT_NETWORK_GAME_PLAYERS_OFFSET ? 1 : -1];
typedef char network_game_size_assert[
	sizeof(struct network_game) == HALO_PORT_NETWORK_GAME_SIZE ? 1 : -1];

/* one piece of the game settings record, which no longer fits one message
(network_server_message_handler.c sends them in order) */
struct message_server_game_settings_update
{
	word total_size;
	word offset;
	word length;
	word pad;
	byte data[HALO_PORT_NETWORK_GAME_SETTINGS_FRAGMENT_SIZE];
};

struct message_server_game_advertise
{
	byte client_nonce[TRANSPORT_NONCE_LENGTH];
	byte nonce[TRANSPORT_NONCE_LENGTH];
	XNKID key_id;
	XNKEY key;
	XNADDR xnaddr;
	word port;
	word version;
	word platform;
	wchar_t game_name[NETWORK_GAME_NAME_LENGTH];
	byte reserved[0x1A];
	struct network_game_map map;
	short engine_type;
	short machine_count;
	short player_count;
	short maximum_player_count;
	short variant_setting;
	word flags;
	byte join_game_token[JOIN_GAME_TOKEN_LENGTH];
};

#ifdef HALO_BIG_ENDIAN
static void message_server_game_advertise_byte_swap(struct message_server_game_advertise *advertisement);
#endif

struct message_server_pong
{
	long timestamp;
};

struct message_server_machine_accepted
{
	long random_seed;
	short machine_index;
	byte padding6[2];
};

struct message_server_machine_rejected
{
	short reason;
};

struct message_server_pregame_countdown
{
	short seconds_remaining;
};

struct message_server_pregame_keep_alive
{
	/* (a short on the Xbox, a long on the wire: network_messages.c) */
	long unused;
};

struct message_server_postgame_keep_alive
{
	short unused;
};

struct message_server_begin_game
{
	/* port: the host's game time, its low 16 bits (in place of an unused
	long). The message carries the first two bytes as a short, which on a
	big-endian machine are a long's high half, so it is a short here */
	short unused;
	short pad;
};

struct message_server_graceful_game_exit_pregame
{
	long unused;
};

struct message_server_game_update
{
	unsigned long update_number;
	long random_seed;
	long game_time;
	byte padding0C[2];
	short local_player_count;
	struct player_action player_actions[MAXIMUM_NUMBER_OF_PLAYERS];
};

struct message_server_remove_player_ingame
{
	struct network_player player;
	long reason;
};

struct message_server_game_over
{
	long unused;
};

struct message_server_switch_to_pregame
{
	long unused;
};

struct message_server_graceful_game_exit_postgame
{
	long unused;
};

/* ---------- prototypes */

#ifdef HALO_XBOX_CONSOLE
/* port: the console's internet play (port/xbox/src/xbox_winsock_hooks.c):
whether a message came through its tunnel, from a peer's virtual address
in 100.64.0.0/10 */
int xbox_trace_enabled(void);

/* (port/xbox/game/xbox_coop.c; interface/ui_widget.c) */
boolean xbox_coop_game(long engine_type);
boolean xbox_coop_variant(long engine_type, wchar_t const *description);
void display_error_text_deferred(wchar_t const *text, short local_player_index);

static boolean network_game_client_from_tunnel(
	struct transport_address const *source_address)
{
	return source_address && source_address->address_length == IPV4_ADDRESS_LENGTH &&
		(source_address->address.long_words[0] & 0xFFC00000UL) == 0x64400000UL;
}
#endif

static boolean network_game_client_handle_message_server_game_advertise(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_pong(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_machine_accepted(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_machine_rejected(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_game_settings_update(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_pregame_countdown(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_pregame_keep_alive(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_postgame_keep_alive(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_begin_game(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_graceful_game_exit_pregame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_game_update(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_add_player_ingame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_remove_player_ingame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_game_over(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_switch_to_pregame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);
static boolean network_game_client_handle_message_server_graceful_game_exit_postgame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address);

/* ---------- globals */

/* ---------- public code */

boolean network_game_client_handle_message(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = TRUE;
	word message_type;
	byte packet_type;

	/* (a header and at least the packet type after it, of the size the
	header says: else the stream is broken) */
	if (message && (message_size < (short)(sizeof(message_header) + sizeof(byte)) ||
		message_size != GET_MESSAGE_SIZE(*message)))
	{
		network_event("client received a message of a bad size (%d)", message_size);
		return FALSE;
	}

	match_assert(
		NETWORK_CLIENT_MESSAGE_HANDLER_FILE,
		0x2F,
		client && message && (message_size == GET_MESSAGE_SIZE(*message)) && source_address);

	message_type = (byte)GET_MESSAGE_TYPE(*message);
#ifdef HALO_GAME_BROWSER
	/* port: the server monitor counts every message read, whatever becomes
	of it (port/linux/game/net_monitor.c) */
	net_monitor_game_message(message_type,
		message_type == _message_type_packet ? ((byte *)message)[message_size - 1] : 0, message_size,
		!network_connection_last_read_was_unreliable());
#endif
	if (GET_MESSAGE_FLAGS(*message))
	{
		network_event("client received client message with invalid flags");
	}
	/* port: a host's page of its roster preview (an OpenCE host's, or one of
	ours), asked for by this client searching (opence_wire.h), taken only
	from the host asked */
	else if (message_type == _message_type_packet && network_connection_last_read_was_unreliable() &&
		((byte *)message)[message_size - 1] == OPENCE_WIRE_PREVIEW_REPLY)
	{
		opence_wire_preview_receive(source_address, message, message_size);
	}
	/* port: the host sends every message of the game over its connection,
	only its advertisement and its answer to a ping in datagrams (and the
	distributed netcode's messages, _message_type_data, which are checked as
	the host's below): a datagram, which anyone can send as the host, is
	taken for nothing else */
	else if (message_type == _message_type_packet && network_connection_last_read_was_unreliable() &&
		((byte *)message)[message_size - 1] != _message_server_game_advertise &&
		((byte *)message)[message_size - 1] != _message_server_pong)
	{
		static unsigned long last_logged_time;
		static boolean logged;
		unsigned long now = system_milliseconds();

		if (!logged || now - last_logged_time >= 1000)
		{
			network_event("ignoring a game message of type %d in a datagram @ %s",
				((byte *)message)[message_size - 1], transport_address_to_string(source_address));
			last_logged_time = now;
			logged = TRUE;
		}
	}
	else
	{
		switch (message_type)
		{
			case _message_type_packet:
				packet_type = ((byte *)message)[message_size - 1];
				switch (packet_type)
				{
					case _message_server_game_advertise:
						result = network_game_client_handle_message_server_game_advertise(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_game_advertise() failed");
						}
						break;

					case _message_server_pong:
						result = network_game_client_handle_message_server_pong(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_pong() failed");
						}
						break;

					case _message_server_machine_accepted:
						result = network_game_client_handle_message_server_machine_accepted(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_machine_accepted() failed");
						}
						break;

					case _message_server_machine_rejected:
						result = network_game_client_handle_message_server_machine_rejected(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_machine_rejected() failed");
						}
						break;

					case _message_server_game_settings_update:
						result = network_game_client_handle_message_server_game_settings_update(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_game_settings_update() failed");
						}
						break;

					case _message_server_pregame_countdown:
						result = network_game_client_handle_message_server_pregame_countdown(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_pregame_countdown() failed");
						}
						break;

					case _message_server_pregame_keep_alive:
						result = network_game_client_handle_message_server_pregame_keep_alive(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_pregame_keep_alive() failed");
						}
						break;

					case _message_server_postgame_keep_alive:
						result = network_game_client_handle_message_server_postgame_keep_alive(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_postgame_keep_alive() failed");
						}
						break;

					case _message_server_begin_game:
						result = network_game_client_handle_message_server_begin_game(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_begin_game() failed");
						}
						break;

					case _message_server_graceful_game_exit_pregame:
						result = network_game_client_handle_message_server_graceful_game_exit_pregame(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_graceful_game_exit_pregame() failed");
						}
						break;

					case _message_server_game_update:
						result = network_game_client_handle_message_server_game_update(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_game_update() failed");
						}
						break;

					case _message_server_add_player_ingame:
						result = network_game_client_handle_message_server_add_player_ingame(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_add_player_ingame() failed");
						}
						break;

					case _message_server_remove_player_ingame:
						result = network_game_client_handle_message_server_remove_player_ingame(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_remove_player_ingame() failed");
						}
						break;

					case _message_server_game_over:
						result = network_game_client_handle_message_server_game_over(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_game_over() failed");
						}
						break;

					case _message_server_switch_to_pregame:
						result = network_game_client_handle_message_server_switch_to_pregame(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_switch_to_pregame() failed");
						}
						break;

					case _message_server_graceful_game_exit_postgame:
						result = network_game_client_handle_message_server_graceful_game_exit_postgame(
							client,
							message,
							message_size,
							source_address);
						if (!result)
						{
							network_event("network_game_client_handle_message_server_graceful_game_exit_postgame() failed");
						}
						break;

					default:
						network_event(
							"unknown packet type received from system @ address: %s",
							transport_address_to_string(source_address));
						break;
				}
				break;

			case _message_type_data:
				/* the distributed netcode's messages (port/linux/NETCODE.md),
				the host's alone: over its connection, or datagrams from its
				address */
				if (network_game_client_address_matches_server(client, source_address))
				{
					/* port: OpenCE's lobby kinds (108 to 112), between rounds:
					its lobby chat and lobby status (network_distributed.h) */
					if (network_distributed_lobby_message(NONE, message, message_size,
						!network_connection_last_read_was_unreliable()))
					{
						break;
					}
#ifdef HALO_GAME_BROWSER
					/* port: map sharing's (83 to 86), to a map fetch alone
					(port/linux/game/map_share_client.c); anything else's
					dropped below, as ever */
					/* (port: OpenCE's MCC package answer, 104, which this
					build never asks for: noted and dropped) */
					HALO2(if (__extension__ ({ boolean h2_emblem_net_lobby_message(long, void const *, long); h2_emblem_net_lobby_message(NONE, message, message_size); })) break; if (__extension__ ({ boolean h2_lobby_info_message(void const *, long); h2_lobby_info_message(message, message_size); })) break;) if (network_distributed_mcc_share_message(NONE, message, message_size))
						break;
					if (!map_share_client_message(message, message_size,
						!network_connection_last_read_was_unreliable()))
#endif
					network_distributed_handle_message(NONE, message, message_size);
				}
				else
				{
					/* (port: once a second at most: anyone can send them,
					one a tick) */
					static unsigned long last_logged_time;
					static boolean logged;
					unsigned long now = system_milliseconds();

					if (!logged || now - last_logged_time >= 1000)
					{
						network_event(
							"ignoring a distributed message from a system that is not the host @ %s",
							transport_address_to_string(source_address));
						last_logged_time = now;
						logged = TRUE;
					}
				}
				break;

			case _message_type_error:
				if (message_size >= MINIMUM_TRANSPORT_ERROR_MESSAGE_SIZE)
				{
					byte *error_message = (byte *)(message + 1);

					/* (port: printable ASCII only, so that it forges no line
					of the log) */
					char text[TRANSPORT_ERROR_MESSAGE_TEXT_LENGTH + 1];
					long index;

					for (index = 0; index < TRANSPORT_ERROR_MESSAGE_TEXT_LENGTH && error_message[index]; index++)
						text[index] = error_message[index] >= 0x20 && error_message[index] < 0x7F ? (char)error_message[index] : '?';
					text[index] = 0;
					network_event(
						"client received low-level error message: error= #%d (%s)",
						error_message[TRANSPORT_ERROR_MESSAGE_TEXT_LENGTH],
						text);
				}
				else
				{
					network_event("client received a malformed/damaged message from a server");
				}
				break;

			default:
				network_event("client received a message with an unknown message type");
				break;
		}
	}

	return result;
}

/* ---------- private code */

static boolean network_game_client_handle_message_server_game_advertise(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	if (network_game_client_get_state(client, NULL) == _network_game_client_state_searching)
	{
		struct message_server_game_advertise advertisement;
		short packet_type = _message_server_game_advertise;
		short packet_version = NETWORK_GAME_MESSAGE_VERSION;

		message_size -= sizeof(word);
		if (decode_network_game_message(
			&advertisement,
			message + 1,
			&message_size,
			&packet_type,
			&packet_version,
			_network_game_packet_class_advertisement))
		{
#ifdef HALO_BIG_ENDIAN
			message_server_game_advertise_byte_swap(&advertisement);
#endif
#ifdef HALO_XBOX_CONSOLE
			/* port: with console.trace (port/xbox/src/xbox_port.c), each
			host's advertisement, a few times then every 10 seconds (the
			console's internet play: port/xbox/src/xbox_winsock_hooks.c
			traces the hops before this) */
			if (xbox_trace_enabled())
			{
				extern void platform_log(char const *format, ...);
				static unsigned long logged_time;
				static long logged;
				unsigned long now = system_milliseconds();

				if (logged < 4 || now - logged_time >= 10000)
				{
					extern char const *log_ethernet(unsigned char const *bytes, char *text, int size);
					byte const *host = (byte const *)&advertisement.xnaddr + 2;
					char tag[24];

					logged++;
					logged_time = now;
					platform_log("tunnel: advertisement from host %s: version %d, %d of %d players, "
						"%d machines, flags 0x%x, network version %d%s",
						log_ethernet(host, tag, sizeof(tag)), (int)advertisement.version,
						(int)advertisement.player_count, (int)advertisement.maximum_player_count,
						(int)advertisement.machine_count, (int)advertisement.flags,
						advertisement.reserved[0] | advertisement.reserved[1] << 8,
						transport_is_nonce(&advertisement, TRANSPORT_NONCE_LENGTH) ? "" :
							network_game_client_from_tunnel(source_address) ?
								" (another machine's search's answer, through the tunnel: taken)" :
								" (no nonce: ignored)");
				}
			}
#endif
			if (transport_is_nonce(&advertisement, TRANSPORT_NONCE_LENGTH)
#ifdef HALO_XBOX_CONSOLE
				/* port: or the advertisement comes through internet play's
				tunnel (a virtual address of 100.64.0.0/10: port/xbox/src/
				xbox_winsock_hooks.c), from a host this machine reached with
				its invite and nothing else could pass for: a host answers
				one search in each quarter second for everyone, and the
				console's searches cross the internet, so the answer it
				gets may be to another machine's search. The invite's host
				is still found by its identifier (network_game_client_join_
				invite_host); a LAN advertisement still needs this machine's
				nonce */
				|| network_game_client_from_tunnel(source_address)
#endif
				)
			{
#ifdef HALO_XBOX_CONSOLE
				/* (its key is the tunnel's: not XNet's to register,
				port/xbox/src/xbox_winsock_hooks.c) */
				if (network_game_client_from_tunnel(source_address))
				{
					extern void xbox_winsock_tunnel_key(void const *key_identifier);

					xbox_winsock_tunnel_key(&advertisement.key_id);
				}
#ifdef HALO_CONSOLE_NETWORK_COOP
#ifdef HALO_CONSOLE_COOP_PLAYERS
				/* port: network co-op on the console, to its most players
				(HALO_CONSOLE_COOP_PLAYERS): a co-op game that has as many
				already is not listed, since this machine's player would be
				one past them (a game between rounds has no engine either,
				and is listed again with its next round's) */
				if (xbox_coop_game(advertisement.engine_type) &&
					advertisement.player_count >= HALO_CONSOLE_COOP_PLAYERS)
				{
					static boolean told = FALSE;

					if (!told)
					{
						told = TRUE;
						network_event("co-op: a host's co-op game of %d players left out of the list (the most this console plays is %d)",
							(int)advertisement.player_count, (int)HALO_CONSOLE_COOP_PLAYERS);
					}
				}
				else
#endif
#else
				/* port: no network co-op on the console (port/xbox/game/
				xbox_coop.c): a co-op game is not listed, so not joined */
				if (xbox_coop_game(advertisement.engine_type))
				{
					static boolean told = FALSE;

					if (!told)
					{
						told = TRUE;
						network_event("co-op: a host's co-op game left out of the list (no network co-op on the original Xbox)");
					}
				}
				else
#endif
#endif
				{
#ifdef HALO_GAME_BROWSER
					/* port: where it came from (Direct IP joins a host behind
					a router by it) */
					network_game_client_note_advertisement_source(source_address);
#endif
					network_game_client_new_advertised_game(client, &advertisement);
				}
			}
		}
		else
		{
			network_event("failed to decode a message_server_game_advertise packet");
		}
	}
	else
	{
		/* port: once a minute at most (every host on the network
		advertises every few seconds, all game long) */
		static unsigned long ignored_time = 0;
		unsigned long now = system_milliseconds();

		if (!ignored_time || now - ignored_time >= 60000)
		{
			ignored_time = now ? now : 1;
			network_event("ignoring an advertised game because we are not looking for new games");
		}
	}

	return TRUE;
}

static boolean network_game_client_handle_message_server_pong(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	if (network_game_client_get_state(client, NULL) == _network_game_client_state_searching)
	{
		struct message_server_pong pong;
		short packet_type = _message_server_pong;
		short packet_version = NETWORK_GAME_MESSAGE_VERSION;

		message_size -= sizeof(word);
		if (decode_network_game_message(
			&pong,
			message + 1,
			&message_size,
			&packet_type,
			&packet_version,
			_network_game_packet_class_advertisement))
		{
			network_game_client_ponged(client, source_address, pong.timestamp);
		}
		else
		{
			network_event("failed to decode a message_server_pong packet");
		}
	}
	else
	{
		network_event("ignoring a pong message because we are not listening for them");
	}

	return TRUE;
}

#ifdef HALO_PORT_CONSOLE_LIMITS
#include "../../port/linux/game/network_game_layout.h"

/* port: the machine indices given to the host's players of no machine past
this build's (a modified host's bots), one game's (network_game_layout.h) */
static struct network_game_layout_machine_map network_game_client_machine_map;
#endif

static boolean network_game_client_handle_message_server_machine_accepted(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = TRUE;

	if (network_game_client_address_matches_server(client, source_address) &&
		network_game_client_get_state(client, NULL) == _network_game_client_state_joining)
	{
		struct message_server_machine_accepted acceptance;
		short packet_type = _message_server_machine_accepted;
		short packet_version = NETWORK_GAME_MESSAGE_VERSION;

		message_size -= sizeof(word);
		if (decode_network_game_message(
			&acceptance,
			message + 1,
			&message_size,
			&packet_type,
			&packet_version,
			_network_game_packet_class_pregame))
		{
#ifdef HALO_PORT_CONSOLE_LIMITS
			/* (a new game: no machine index given yet) */
			network_game_layout_machine_map_reset(&network_game_client_machine_map);
#endif
			network_game_client_accepted_into_game(client, source_address, &acceptance);
		}
		else
		{
			network_event("failed to decode a message_server_machine_accepted packet");
			result = FALSE;
		}
	}
	else
	{
		network_event("ignoring a message_server_machine_accepted message; either a bad machine or we aren't joining");
		/* port: ignored, not failed (anyone may send a searching client a
		datagram, and a failure ends its search) */
		result = TRUE;
	}

	return result;
}

static boolean network_game_client_handle_message_server_machine_rejected(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = TRUE;

	/* (joining, or accepted into a game in progress that filled up before
	its players were added: network_game_server_refuse_late_joiner) */
	if (network_game_client_address_matches_server(client, source_address) &&
		(network_game_client_get_state(client, NULL) == _network_game_client_state_joining ||
			network_game_client_get_state(client, NULL) == _network_game_client_state_pregame))
	{
		struct message_server_machine_rejected rejection;
		short packet_type = _message_server_machine_rejected;
		short packet_version = NETWORK_GAME_MESSAGE_VERSION;

		message_size -= sizeof(word);
		if (decode_network_game_message(
			&rejection,
			message + 1,
			&message_size,
			&packet_type,
			&packet_version,
			_network_game_packet_class_pregame))
		{
			network_game_client_rejected_by_game(client, source_address, rejection.reason);
		}
		else
		{
			network_event("failed to decode a message_server_machine_rejected packet");
			result = FALSE;
		}
	}
	else
	{
		network_event("ignoring a message_server_machine_rejected message; either a bad machine or we aren't joining");
		/* port: ignored, not failed (anyone may send a searching client a
		datagram, and a failure ends its search) */
		result = TRUE;
	}

	return result;
}

/* the game settings record as its pieces arrive; it is applied once the last
piece is in */
#ifdef HALO_PORT_CONSOLE_LIMITS
/* port: the console's limits (halo_port_limits.h). The host's record comes
at the network's slots, the PC builds' 128 and 128, and is folded into this
build's 16 and 16 (port/linux/game/network_game_layout.c); a game with a
machine or player past them is left, as a full game is, never half taken */

/* (room for the record of network version 35 on, 16 bytes longer, and the
most a signed table's layouts may add: network_rules.h's
NETWORK_RULES_SETTINGS_MAXIMUM) */
static byte network_game_client_settings_staging[HALO_PORT_WIRE_NETWORK_GAME_SIZE + 16 + 128];
static struct network_game network_game_client_settings_folded;
/* (the fold's offsets, network_game_layout.h's, against this build's record,
network version 20's: co-op's cooperative_flags in the Xbox's padding byte
at 0x10C, which the fold copies with the header) */
typedef char network_game_layout_header_assert[
	offsetof(struct network_game, cooperative_flags) == 0x10C &&
	offsetof(struct network_game, maximum_players) == 0x10E &&
	offsetof(struct network_game, machine_count) == 0x112 &&
	offsetof(struct network_game, machines) == 0x114 ? 1 : -1];
typedef char network_game_layout_size_assert[
	sizeof(struct network_game) == 0x114 + MAXIMUM_NETWORK_MACHINE_COUNT * 0x44 + 2 +
		MAXIMUM_NUMBER_OF_PLAYERS * 0x20 + 0x2A ? 1 : -1];
typedef char network_game_layout_wire_assert[HALO_PORT_WIRE_NETWORK_GAME_SIZE == 13120 ? 1 : -1];
static boolean network_game_client_settings_told_clamped = FALSE;
#else
/* (and room for the record of network version 35 on, 16 bytes longer, and
the most a signed table's layouts may add: network_rules.h's
NETWORK_RULES_SETTINGS_MAXIMUM) */
static struct
{
	struct network_game game;
	byte further[16 + 128];
} network_game_client_settings_staging;
#endif
static long network_game_client_settings_staging_size = 0;

/* port: OpenCE's network versions 35 on (port/linux/game/network_rules.c):
the gametype's options grow from 0x1C to 0x2C bytes, and the record with
them. A client takes the record's size from the host's advertised version,
or, for a host not known (joined by an invitation), the size its pieces say,
and makes a newer record the older layout before anything reads it; the
further bytes are kept here, sanitized. A version past the ones this build
knows has the layout a signed legacy table's facts give it (network_rules.h,
"layouts"): its options may be longer and bytes may follow the local data,
which this build has no use for. */
int network_rules_settings_size_taken(unsigned version, unsigned total_size);
/* port: halo_port_limits.h's (the number this machine announces as a host) */
int delta_legacy_announce(void);
unsigned network_rules_client_settings_version(unsigned joined, int hosting, unsigned announce);
int network_rules_settings_options_size(unsigned version, unsigned total_size);
void network_rules_settings_fold(unsigned char *record, int total_size, int options_size, unsigned char *extended);
void network_rules_extended_options_default(unsigned char *options);
void network_rules_extended_options_sanitize(unsigned char *options);
int network_rules_extended_options_mode(unsigned char const *options, int slayer, int teams, int *hardcore);
unsigned network_rules_modes_needed(unsigned char const *options, int engine, int teams);
char const *network_rules_modes_unplayed(unsigned needed);
void display_error_text_deferred(wchar_t const *text, short local_player_index);
void display_error_text_when_main_menu_loaded(wchar_t const *text);
/* port: another project's hosts on an OpenCE number (network_rules.h,
"other projects' hosts"): the one whose plain game's record a host of the
version sends, its options' bytes and its games this build does not play */
int network_rules_fork_settings(unsigned version, unsigned total_size);
int network_rules_fork_options_size(int fork);
int network_rules_fork_option_at(int fork);
char const *network_rules_fork_name(int fork);
char const *network_rules_fork_refusal(int fork, long engine, int modded, unsigned flags, int option_value,
	char *text, int size);

enum
{
	/* (network_rules.h's) */
	NETWORK_GAME_CLIENT_SETTINGS_SIZE = 13120,
	NETWORK_GAME_CLIENT_SETTINGS_EXTENDED_SIZE = 13120 + 16,
	NETWORK_GAME_CLIENT_SETTINGS_MAXIMUM = 13120 + 16 + 128,
	NETWORK_GAME_CLIENT_OPTIONS_SIZE = 0x1C,
	NETWORK_GAME_CLIENT_EXTENDED_OPTIONS_VERSION = 35,
};

typedef char network_game_client_settings_size_assert[
	HALO_PORT_WIRE_NETWORK_GAME_SIZE == NETWORK_GAME_CLIENT_SETTINGS_SIZE &&
	sizeof(network_game_client_settings_staging) >= NETWORK_GAME_CLIENT_SETTINGS_MAXIMUM ? 1 : -1];

static byte network_game_client_extended_options[16];
/* port: the project whose plain game the host plays, by its last record
(network_rules.h's NETWORK_RULES_FORK_NONE, -1: none, an OpenCE host's or
ours), and that record's option byte the project's row names (-1: none) */
static int network_game_client_host_fork = -1;
static int network_game_client_host_fork_option = -1;

/* (network_distributed.c's: the kinds such a host sends, dropped quietly) */
int network_game_client_host_fork_get(
	void)
{
	return network_game_client_host_fork;
}

/* port: the host's gametype's further options as this client last read them
(the game modes layer's, source/game/game_modes.c: SWAT, Hardcore) */
byte const *network_game_client_mode_options(
	void)
{
	return network_game_client_extended_options;
}

/* the OpenCE game type the record plays that this build does not (its name
for the player and the log), or NULL: Infection and Gun Game on the Slayer
engine (SWAT and Hardcore are played: source/game/game_modes.c,
NETWORK_RULES_MODES_PLAYED) */
static wchar_t const *network_game_client_unsupported_game_type(
	struct network_game const *game,
	char const **name)
{
	static wchar_t text[96];
	static wchar_t const head[] = L"Uses a game type\r\nChupathingy doesn't have yet:\r\n";
	unsigned needed = network_rules_modes_needed(network_game_client_extended_options,
		game->variant.game_engine_index, game->variant.universal_variant.teams != 0);
	char const *unplayed = network_rules_modes_unplayed(needed);
	long length = 0;
	char const *character;

	if (!unplayed)
		return NULL;
	*name = unplayed;
	for (character = NULL; length < (long)NUMBEROF(head) - 1; length++)
		text[length] = head[length];
	for (character = unplayed; *character && length < (long)NUMBEROF(text) - 2; character++)
		text[length++] = (wchar_t)*character;
	text[length++] = L'.';
	text[length] = 0;
	return text;
}

/* port: a game of one of OpenCE's game types this build does not play is
left, and the player told which, rather than played out of step with its
host (its state, its rules); Slayer, the other game types and co-op play */
static boolean network_game_client_leave_unsupported_game_type(
	struct network_game_client *client,
	struct network_game const *game,
	struct transport_address *source_address)
{
	char const *name = NULL;
	wchar_t const *text;

	/* (another project's game this build doesn't play: Firefight in its
	engine slot, its take on a mode; said in the project's words) */
	if (network_game_client_host_fork >= 0)
	{
		char reason[96];
		static wchar_t wide[96];

		if (network_rules_fork_refusal(network_game_client_host_fork, game->variant.game_engine_index, FALSE, 0,
			network_game_client_host_fork_option, reason, (int)sizeof(reason)))
		{
			long length;

			for (length = 0; reason[length] && length < (long)NUMBEROF(wide) - 1; length++)
				wide[length] = (wchar_t)(unsigned char)reason[length];
			wide[length] = 0;
			network_event("cross-play: leaving the %s host's game (engine %d, option %d): %s",
				network_rules_fork_name(network_game_client_host_fork), (int)game->variant.game_engine_index,
				network_game_client_host_fork_option, reason);
			display_error_text_when_main_menu_loaded(wide);
			network_game_client_rejected_by_game(client, source_address, _rejection_code_game_is_closed);
			return TRUE;
		}
	}
	text = network_game_client_unsupported_game_type(game, &name);
	if (!text)
		return FALSE;
	network_event("cross-play: leaving the host's game: it plays OpenCE's %s, which this build does not", name);
	/* (queued for the main menu the leave goes back to, ahead of the
	rejection's own "closed", which then finds an error queued and stays
	quiet: a deferred error was dropped on the way there, #1243) */
	display_error_text_when_main_menu_loaded(text);
	network_game_client_rejected_by_game(client, source_address, _rejection_code_game_is_closed);
	return TRUE;
}

/* port: the version whose record the host sends: its advertised one, but
for the host's own machine (which joined its game at home, told none) the
number this machine announces, whose record its server writes at every
send: network_rules.h */
static unsigned int network_game_client_settings_version(
	void)
{
	return network_rules_client_settings_version(network_game_client_host_network_version(),
		global_network_game_server_get() != NULL, (unsigned int)delta_legacy_announce());
}

static boolean network_game_client_receive_game_settings_piece(
	struct network_game_client *client,
	struct message_server_game_settings_update const *piece,
	struct transport_address *source_address)
{
	boolean result = TRUE;

	/* port: the record's size by the host's version (13,120 bytes to 34,
	13,136 from 35, a newer version's by the table's layouts), either of the
	first two for a host not known */
	unsigned int host_version = network_game_client_settings_version();
	/* port: or another project's plain game's, by its own layout at the
	version (network_rules.h, "other projects' hosts") */
	int fork = network_rules_settings_size_taken(host_version, piece->total_size) ? -1 :
		network_rules_fork_settings(host_version, piece->total_size);

	if ((fork < 0 && !network_rules_settings_size_taken(host_version, piece->total_size)) ||
		piece->total_size > NETWORK_GAME_CLIENT_SETTINGS_MAXIMUM ||
		piece->length > sizeof(piece->data) ||
		piece->offset + piece->length > piece->total_size)
	{
		network_event("got a message_server_game_settings_update piece for a different game layout (%u bytes, as %u)", (unsigned)piece->total_size, host_version);
		network_game_client_settings_staging_size = 0;
		/* port: the host's own machine, whose server's number changed in the
		lobby (an MCC map's game at the MCC number: delta_legacy_host_game_at), may read
		the last record of the number before; it takes the next. So does a
		client of a Delta host with mcc_maps, whose HOST_NUMBER it follows */
		result = global_network_game_server_get() != NULL || delta_peer_game_host_agreed_mcc_maps();
	}
	else
	{
		/* each record is sent in order from its start, over a stream */
		if (piece->offset == 0)
		{
			network_game_client_settings_staging_size = 0;
		}
		if (piece->offset != network_game_client_settings_staging_size)
		{
			network_event("got a message_server_game_settings_update piece out of order; waiting for the next record");
			network_game_client_settings_staging_size = 0;
		}
		else
		{
			csmemcpy(
				(byte *)&network_game_client_settings_staging + piece->offset,
				piece->data,
				piece->length);
			network_game_client_settings_staging_size += piece->length;
			if (network_game_client_settings_staging_size == piece->total_size)
			{
				int options_size;

				network_game_client_settings_staging_size = 0;
				/* port: the host's MCC content digest, at the end of a 43 record
				or of another project's recognized row (mcc_identity.c) */
				mcc_identity_wire_record((unsigned char const *)&network_game_client_settings_staging,
					(long)piece->total_size, fork >= 0);
				/* port: a record of 35 on made the older layout, its further
				options kept; an older one's are the defaults. A host not
				known that sends the newer is taken for one of 35. */
				options_size = network_rules_settings_options_size(host_version,
					piece->total_size);
				if (fork != network_game_client_host_fork)
				{
					if (fork >= 0)
						network_event("cross-play: the host plays a plain %s game (its record %u bytes, as %u)",
							network_rules_fork_name(fork), (unsigned)piece->total_size, host_version);
					network_game_client_host_fork = fork;
				}
				network_game_client_host_fork_option = -1;
				if (fork >= 0)
				{
					/* (its option byte, read before the fold leaves the
					options this build has) */
					int at = network_rules_fork_option_at(fork);

					options_size = network_rules_fork_options_size(fork);
					if (at >= 0 && at < options_size)
						network_game_client_host_fork_option =
							((byte const *)&network_game_client_settings_staging)[NETWORK_GAME_CLIENT_SETTINGS_SIZE - 4 -
							NETWORK_GAME_CLIENT_OPTIONS_SIZE + at];
				}
				if (options_size > NETWORK_GAME_CLIENT_OPTIONS_SIZE)
				{
					network_rules_settings_fold((byte *)&network_game_client_settings_staging, piece->total_size,
						options_size, network_game_client_extended_options);
					network_rules_extended_options_sanitize(network_game_client_extended_options);
					{
						static byte logged[2] = { 0xFF, 0xFF };

						if (logged[0] != network_game_client_extended_options[0] ||
							logged[1] != network_game_client_extended_options[1])
						{
							logged[0] = network_game_client_extended_options[0];
							logged[1] = network_game_client_extended_options[1];
							network_event("the host's gametype has OpenCE's options: mode %d, hardcore %d",
								(int)logged[0], (int)logged[1]);
						}
					}
					network_game_client_note_host_network_version(NETWORK_GAME_CLIENT_EXTENDED_OPTIONS_VERSION);
				}
				else
				{
					network_rules_extended_options_default(network_game_client_extended_options);
				}
#ifdef HALO_PORT_CONSOLE_LIMITS
				{
					int clamped;
					/* (a player of no machine of the record past this build's,
					as a modified host's bots, is given a free machine index:
					the PCs play with them) */
					int error = network_game_layout_convert_mapped(network_game_client_settings_staging,
						HALO_PORT_WIRE_NETWORK_MACHINES, HALO_PORT_WIRE_NETWORK_PLAYERS,
						(unsigned char *)&network_game_client_settings_folded, MAXIMUM_NETWORK_MACHINE_COUNT,
						MAXIMUM_NUMBER_OF_PLAYERS, &clamped, &network_game_client_machine_map);

					if (error)
					{
						unsigned char entry[5];
						char detail[96];
						int kind = network_game_layout_failing_entry(
							(unsigned char const *)&network_game_client_settings_staging, HALO_PORT_WIRE_NETWORK_MACHINES,
							HALO_PORT_WIRE_NETWORK_PLAYERS, MAXIMUM_NETWORK_MACHINE_COUNT, MAXIMUM_NUMBER_OF_PLAYERS, entry);

						/* (which entry, so that a host's record the fold can't
						take can be told from the console's log) */
						if (kind == 1)
							csprintf(detail, "; machine slot %d is machine #%d", (int)entry[0], (int)(signed char)entry[1]);
						else if (kind == 2)
							csprintf(detail, "; player slot %d names machine #%d, controller %d, team %d, slot %d",
								(int)entry[0], (int)(signed char)entry[1], (int)(signed char)entry[2],
								(int)(signed char)entry[3], (int)(signed char)entry[4]);
						else
							detail[0] = 0;
						network_event("cross-play: leaving the host's game: its settings have %s%s (this build takes %d machines and %d players)",
							network_game_layout_error_string(error), detail, (int)MAXIMUM_NETWORK_MACHINE_COUNT,
							(int)MAXIMUM_NUMBER_OF_PLAYERS);
						network_game_client_rejected_by_game(client, source_address, _rejection_code_game_is_full);
						return TRUE;
					}
#ifdef HALO_BIG_ENDIAN
					/* (folded as the wire has it, little-endian: then in this
					machine's order) */
					network_game_byte_swap(&network_game_client_settings_folded, TRUE);
#endif
					if (clamped && !network_game_client_settings_told_clamped)
					{
						network_game_client_settings_told_clamped = TRUE;
						network_event("cross-play: the host's game takes more players than this build's %d; held to them",
							(int)MAXIMUM_NUMBER_OF_PLAYERS);
					}
				}
				{
					extern void platform_log(char const *format, ...);
					static long folds;

					if (folds++ < 3)
						platform_log("cross-play: the host's settings record folded (%d machines, %d players)",
							(int)network_game_client_settings_folded.machine_count,
							(int)network_game_client_settings_folded.player_count);
				}
				if (network_game_client_leave_unsupported_game_type(client, &network_game_client_settings_folded,
					source_address))
				{
					return TRUE;
				}
#if defined(HALO_XBOX_CONSOLE) && defined(HALO_CONSOLE_NETWORK_COOP)
#ifdef HALO_CONSOLE_COOP_PLAYERS
				/* port: network co-op on the console, to its most players
				(HALO_CONSOLE_COOP_PLAYERS, for its memory): a co-op game with
				more, this machine's among them (it joined one listed with
				fewer, and others came, or a listing missed it), is left, and
				the player told */
				if (xbox_coop_variant(network_game_client_settings_folded.variant.game_engine_index,
					network_game_client_settings_folded.variant.human_readable_game_description) &&
					network_game_client_settings_folded.player_count > HALO_CONSOLE_COOP_PLAYERS)
				{
					network_event("co-op: leaving the host's game: %d players, more than the %d this console plays in co-op",
						(int)network_game_client_settings_folded.player_count, (int)HALO_CONSOLE_COOP_PLAYERS);
					display_error_text_when_main_menu_loaded(L"This co-op game has more\r\nplayers than the original\r\nXbox can play.");
					network_game_client_rejected_by_game(client, source_address, _rejection_code_game_is_closed);
					return TRUE;
				}
#endif
#elif defined(HALO_XBOX_CONSOLE)
				/* port: no network co-op on the console (port/xbox/game/
				xbox_coop.c): a game that turns co-op (its host set it in the
				lobby, or a listing missed it) is left, and the player told */
				if (xbox_coop_variant(network_game_client_settings_folded.variant.game_engine_index,
					network_game_client_settings_folded.variant.human_readable_game_description))
				{
					network_event("co-op: leaving the host's game: it is co-op, which the original Xbox does not play");
					display_error_text_when_main_menu_loaded(L"This game is network co-op,\r\nwhich the original Xbox\r\ndoesn't play yet.");
					network_game_client_rejected_by_game(client, source_address, _rejection_code_game_is_closed);
					return TRUE;
				}
#endif
				result = network_game_client_game_settings_updated(client, &network_game_client_settings_folded);
#else
#ifdef HALO_BIG_ENDIAN
				network_game_byte_swap(&network_game_client_settings_staging.game, TRUE);
#endif
				if (network_game_client_leave_unsupported_game_type(client, &network_game_client_settings_staging.game,
					source_address))
				{
					return TRUE;
				}
				result = network_game_client_game_settings_updated(client, &network_game_client_settings_staging.game);
#endif
				/* (port: OpenCE's optional rules the host turned on for the
				round, said once as they change: opence_wire.h) */
				if (result)
					opence_wire_note_round();
				if (!result)
				{
					network_event("network_game_client_game_settings_updated() failed");
				}
			}
		}
	}

	return result;
}

static boolean network_game_client_handle_message_server_game_settings_update(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = FALSE;

	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x169, client != NULL);
	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x16A, source_address != NULL);

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_pregame)
		{
			struct message_server_game_settings_update piece;
			short packet_type = _message_server_game_settings_update;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (decode_network_game_message(
				&piece,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_pregame))
			{
				result = network_game_client_receive_game_settings_piece(client, &piece, source_address);
			}
			else
			{
				network_event("failed to decode a message_server_game_settings_update packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_game_settings_update message; not in pregame state");
			result = TRUE;
		}
	}
	else
	{
		network_event("ignoring a message_server_game_settings_update; came from a bad machine");
		result = TRUE;
	}

	return result;
}

static boolean network_game_client_handle_message_server_pregame_countdown(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x19B, client != NULL);
	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x19C, source_address != NULL);

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_pregame)
		{
			struct message_server_pregame_countdown countdown;
			short packet_type = _message_server_pregame_countdown;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (decode_network_game_message(
				&countdown,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_pregame))
			{
				network_game_client_countdown_timer_update(client, countdown.seconds_remaining);
			}
			else
			{
				network_event("failed to decode a message_server_pregame_countdown packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_pregame_countdown message; not in pregame state");
		}
	}
	else
	{
		network_event("ignoring a message_server_pregame_countdown; came from a bad machine");
	}

	return TRUE;
}

static boolean network_game_client_handle_message_server_pregame_keep_alive(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x1C4, client != NULL);
	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x1C5, source_address != NULL);

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_pregame)
		{
			struct message_server_pregame_keep_alive keep_alive;
			short packet_type = _message_server_pregame_keep_alive;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (!decode_network_game_message(
				&keep_alive,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_pregame))
			{
				network_event("failed to decode a message_server_pregame_keep_alive packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_pregame_keep_alive message; not in pregame state");
		}
	}
	else
	{
		network_event("ignoring a message_server_pregame_keep_alive; came from a bad machine");
	}

	return TRUE;
}

static boolean network_game_client_handle_message_server_postgame_keep_alive(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x1EE, client != NULL);
	match_assert(NETWORK_CLIENT_MESSAGE_HANDLER_FILE, 0x1EF, source_address != NULL);

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_postgame)
		{
			struct message_server_postgame_keep_alive keep_alive;
			short packet_type = _message_server_postgame_keep_alive;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (!decode_network_game_message(
				&keep_alive,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_postgame))
			{
				network_event("failed to decode a message_server_postgame_keep_alive packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_postgame_keep_alive message; not in postgame state");
		}
	}
	else
	{
		network_event("ignoring a message_server_postgame_keep_alive; came from a bad machine");
	}

	return TRUE;
}

static boolean network_game_client_handle_message_server_begin_game(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = FALSE;

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_pregame)
		{
			struct message_server_begin_game begin_game;
			short packet_type = _message_server_begin_game;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			/* (it decodes a short: the pad stays zero) */
			csmemset(&begin_game, 0, sizeof(begin_game));
			message_size -= sizeof(word);
			if (decode_network_game_message(
				&begin_game,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_pregame))
			{
				/* (a game in progress: the host's time, network_client_manager.c;
				the message carries 16 bits of it: the rest from the first
				game update, network_game_client_handle_game_update) */
				network_game_client_late_join_time = (long)(unsigned short)begin_game.unused;
#ifdef HALO_GAME_BROWSER
				/* port: a map fetch's machine never loads the game: it stays
				in the lobby until it leaves (port/linux/game/map_share_client.c) */
				if (map_share_fetching())
					result = TRUE;
				else
#endif
				result = network_game_client_game_has_started(client);
				if (!result)
				{
					network_event("network_game_client_game_has_started() failed");
				}
			}
			else
			{
				network_event("failed to decode a message_server_begin_game packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_begin_game message; we are not in pregame");
		}
	}
	else
	{
		network_event("ignoring a message_server_begin_game message; came from a bad machine");
		result = TRUE;
	}

	return result;
}

static boolean network_game_client_handle_message_server_graceful_game_exit_pregame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_pregame)
		{
			struct message_server_graceful_game_exit_pregame game_exit;
			short packet_type = _message_server_graceful_game_exit_pregame;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (decode_network_game_message(
				&game_exit,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_pregame))
			{
				HALO2(if (!__extension__ ({ boolean h3_host_migration_host_leaving(void); h3_host_migration_host_leaving(); }))) /* port (Halo 3 mode, network.host_migration: the next host takes the lobby or the scores over, halo2/h3_host_migration.c) */
				network_game_client_game_shutdown(client);
			}
			else
			{
				network_event("failed to decode a message_server_graceful_game_exit_pregame packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_graceful_game_exit_pregame message; we are not in pregame");
		}
	}
	else
	{
		network_event("ignoring a message_server_graceful_game_exit_pregame message; came from a bad machine");
	}

	return TRUE;
}

static boolean network_game_client_handle_message_server_game_update(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = FALSE;

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_ingame)
		{
			struct message_server_game_update game_update;
			short packet_type = _message_server_game_update;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (decode_network_game_message(
				&game_update,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_ingame))
			{
				result = network_game_client_handle_game_update(client, &game_update);
				if (!result)
				{
					network_event("network_game_client_handle_game_update() failed");
				}
			}
			else
			{
				network_event("failed to decode a message_server_game_update packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_game_update message; we are not in game");
			result = TRUE;
		}
	}
	else
	{
		network_event("ignoring a message_server_game_update message; came from a bad machine");
		result = TRUE;
	}

	return result;
}

static boolean network_game_client_handle_message_server_add_player_ingame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = FALSE;

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_ingame)
		{
			struct network_player player;
			short packet_type = _message_server_add_player_ingame;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (decode_network_game_message(
				&player,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_ingame))
			{
#ifdef HALO_PORT_CONSOLE_LIMITS
				/* port: the console's limits (halo_port_limits.h): a player the
				PC host put in a slot past this build's (its datum, which every
				machine shares) would not exist here, an invisible player; the
				game is left as a full one is */
				/* (a player of a machine past this build's, as a host's bots,
				is given a free machine index, as the settings record's fold
				gives it: the one that machine has here already, which its
				entry and its other players hold, counts as free for it) */
				if (!VALID_INDEX(player.machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) && player.machine_index >= 0)
				{
					struct network_game *game = network_game_client_get_game(client);
					unsigned char used[MAXIMUM_NETWORK_MACHINE_COUNT];
					long own = network_game_client_machine_map.machine[(unsigned char)player.machine_index];
					long index;
					int given;

					csmemset(used, 0, sizeof(used));
					for (index = 0; game && index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
					{
						if (VALID_INDEX(game->machines[index].machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
							game->machines[index].machine_index != own)
						{
							used[game->machines[index].machine_index] = TRUE;
						}
					}
					for (index = 0; game && index < MAXIMUM_NUMBER_OF_PLAYERS; index++)
					{
						if (game->players[index].player_list_index != NONE &&
							VALID_INDEX(game->players[index].machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
							game->players[index].machine_index != own)
						{
							used[game->players[index].machine_index] = TRUE;
						}
					}
					given = network_game_layout_machine_map_index(&network_game_client_machine_map,
						(int)player.machine_index, used, (int)MAXIMUM_NETWORK_MACHINE_COUNT);
					if (given >= 0)
						player.machine_index = (char)given;
				}
				if ((player.player_list_index != NONE && !VALID_INDEX(player.player_list_index, MAXIMUM_NUMBER_OF_PLAYERS)) ||
					!VALID_INDEX(player.machine_index, MAXIMUM_NETWORK_MACHINE_COUNT))
				{
					network_event("cross-play: leaving the host's game: a player joined in slot %d from machine #%d, past this build's %d players and %d machines",
						(int)player.player_list_index, (int)player.machine_index, (int)MAXIMUM_NUMBER_OF_PLAYERS,
						(int)MAXIMUM_NETWORK_MACHINE_COUNT);
					network_game_client_rejected_by_game(client, source_address, _rejection_code_game_is_full);
					return TRUE;
				}
#endif
				/* port: its name kept to what draws as one line of text, as
				the names in the host's settings record are
				(network_game_client_game_settings_updated) */
				player_name_clean(player.name, NUMBEROF(player.name));
				/* (the distributed netcode: a player this machine cannot add
				does not end its game) */
				if (!network_game_client_add_player_to_game(client, &player))
				{
					network_event("network_game_client_add_player_to_game() failed");
				}
				result = TRUE;
			}
			else
			{
				network_event("failed to decode a message_server_add_player_ingame packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_add_player_ingame message; we are not in game");
			result = TRUE;
		}
	}
	else
	{
		network_event("ignoring a message_server_add_player_ingame message; came from a bad machine");
		result = TRUE;
	}

	return result;
}

static boolean network_game_client_handle_message_server_remove_player_ingame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = FALSE;

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_ingame)
		{
			struct message_server_remove_player_ingame removal;
			short packet_type = _message_server_remove_player_ingame;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (decode_network_game_message(
				&removal,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_ingame))
			{
				/* (nor one it cannot remove) */
				if (!network_game_client_remove_player(client, &removal.player, removal.reason))
				{
					network_event("network_game_client_remove_player() failed");
				}
				result = TRUE;
			}
			else
			{
				network_event("failed to decode a message_server_remove_player_ingame packet");
			}
		}
		else
		{
			network_event("failed to handle a message_server_remove_player_ingame message; we are not in game");
			result = TRUE;
		}
	}
	else
	{
		network_event("ignoring a message_server_remove_player_ingame message; came from a bad machine");
		result = TRUE;
	}

	return result;
}

static boolean network_game_client_handle_message_server_game_over(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_ingame)
		{
			struct message_server_game_over game_over;
			short packet_type = _message_server_game_over;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (!decode_network_game_message(
				&game_over,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_ingame))
			{
				network_event("failed to decode a message_server_game_over message (not critical)");
			}

			network_game_client_switch_to_postgame(client);
		}
		else
		{
			network_event("failed to handle a message_server_game_over message; we are not in game");
		}
	}
	else
	{
		network_event("ignoring a message_server_game_over message; came from a bad machine");
	}

	return TRUE;
}

static boolean network_game_client_handle_message_server_switch_to_pregame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = FALSE;

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_postgame)
		{
			struct message_server_switch_to_pregame switch_to_pregame;
			short packet_type = _message_server_switch_to_pregame;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (!decode_network_game_message(
				&switch_to_pregame,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_postgame))
			{
				network_event("failed to decode a message_server_switch_to_pregame packet");
			}

			result = network_game_client_switch_to_pregame(client);
			if (!result)
			{
				network_event("network_game_client_switch_to_pregame() failed");
			}
		}
		else
		{
			network_event("failed to handle a message_server_switch_to_pregame message; we are not in post-game");
		}
	}
	else
	{
		network_event("ignoring a message_server_switch_to_pregame message; came from a bad machine");
		result = TRUE;
	}

	return result;
}

static boolean network_game_client_handle_message_server_graceful_game_exit_postgame(
	struct network_game_client *client,
	word *message,
	short message_size,
	struct transport_address *source_address)
{
	boolean result = FALSE;

	if (network_game_client_address_matches_server(client, source_address))
	{
		if (network_game_client_get_state(client, NULL) == _network_game_client_state_postgame)
		{
			struct message_server_graceful_game_exit_postgame game_exit;
			short packet_type = _message_server_graceful_game_exit_postgame;
			short packet_version = NETWORK_GAME_MESSAGE_VERSION;

			message_size -= sizeof(word);
			if (!decode_network_game_message(
				&game_exit,
				message + 1,
				&message_size,
				&packet_type,
				&packet_version,
				_network_game_packet_class_postgame))
			{
				network_event("failed to decode a message_server_graceful_game_exit_postgame packet (not critical)");
			}

			HALO2(if (!__extension__ ({ boolean h3_host_migration_host_leaving(void); h3_host_migration_host_leaving(); }))) /* port (Halo 3 mode, network.host_migration: the next host takes the lobby or the scores over, halo2/h3_host_migration.c) */
			network_game_client_game_shutdown(client);
		}
		else
		{
			network_event("failed to handle a message_server_graceful_game_exit_postgame message; we are not in post-game");
		}
	}
	else
	{
		network_event("ignoring a message_server_graceful_game_exit_postgame message; came from a bad machine");
		result = TRUE;
	}

	return result;
}

#ifdef HALO_BIG_ENDIAN
/* port: a big-endian console: the advertisement is the raw bytes of the
structure (message_server_game_advertise_packet), little-endian as the PCs
and the original Xbox lay it out; between this machine's order and the
wire's, either way. Its nonces, keys and address are bytes (the address and
its port in network order, as the transport has them) */
void distributed_wire_swap(void *data, long count, long size);

static void message_server_game_advertise_byte_swap(
	struct message_server_game_advertise *advertisement)
{
	distributed_wire_swap(&advertisement->port, 3, sizeof(word));
	distributed_wire_swap(advertisement->game_name, NUMBEROF(advertisement->game_name), sizeof(wchar_t));
	distributed_wire_swap(&advertisement->map.version, 1, sizeof(long));
	/* (the engine type, the counts, the variant's setting and the flags) */
	distributed_wire_swap(&advertisement->engine_type, 6, sizeof(short));
}

/* (the numbers turned together are side by side) */
typedef char message_server_game_advertise_wire_assert[
	offsetof(struct message_server_game_advertise, platform) == offsetof(struct message_server_game_advertise, port) + 4 &&
	offsetof(struct message_server_game_advertise, flags) ==
		offsetof(struct message_server_game_advertise, engine_type) + 10 ? 1 : -1];
#endif
