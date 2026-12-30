/*
DELTA.H

Delta, ChupathingyCE's network family (docs/delta/README.md): what our machines say
to each other and to our services beyond the game protocol OpenCE defines,
which stays OpenCE's byte for byte. This header holds Delta Peer's numbers
(its major, its advertisement flag, the capability registry), the legacy
number's compatibility table, this build's wire, and the signed legacy
table's calls (port/linux/src/delta.c).

The compatibility table documents the legacy numbers; halo_port_limits.h
follows them. Delta Peer's wire
format is port/linux/src/delta_wire.h; its sessions are delta_peer.c.

Plain C89 (no // comments, no stdint.h): Warthog (the Xbox build, MSVC 7.1)
reads this header too.
*/

#ifndef HALO_DELTA_H
#define HALO_DELTA_H

/* ---------- Delta Peer */

/* Delta Peer's major: raised only for a breaking change to its own framing
or handshake. Machines of different majors fall back to the legacy protocol
alone. */
#define DELTA_MAJOR 1

/* A host that speaks Delta Peer says so in its advertisement's 0x1A reserved
bytes with a tagged block at their TAIL (docs/delta/peer.md, "The advertisement"):
OpenCE writes its own fields there from the front (the version, the flags,
since its version 37 the game's kind at byte 3), so the tail stays clear of
them. The block: 'D', 'L', the host's Delta major, the block's layout
version (1), the host's own wire (its number, then its letter), its oldest
compatible wire (number, letter), and a check byte (0xA5 xor the eight before;
the 2026-10-27 console builds read it so).
A reader knows Delta by a valid tag and check, never by a flag bit. Written
only while the host's Delta socket is open and network.protocol is not
"opence" (delta_peer_advertised_wire); OpenCE's machines leave and ignore the
bytes. */
#define DELTA_ADVERTISED_RESERVED_SIZE 0x1A
#define DELTA_ADVERTISED_TAG_SIZE 9
#define DELTA_ADVERTISED_TAG_OFFSET (DELTA_ADVERTISED_RESERVED_SIZE - DELTA_ADVERTISED_TAG_SIZE)
#define DELTA_ADVERTISED_TAG_FIRST 'D'
#define DELTA_ADVERTISED_TAG_SECOND 'L'
#define DELTA_ADVERTISED_TAG_VERSION 1
/* The tag's layout 2 (docs/delta/peer.md, "The tag"): a host of another
project's game code that answers HELLO. Its four bytes after the layout are
the project's number (DELTA_PROJECTS, 2 on: 0 and 1 make no tag), that
project's own version (2, little-endian) and a reserved byte; the check is
layout 1's. Such a host has no wire: a client says HELLO and marks its join,
and joins it by its network number alone (delta_compat_read_project). This
build never writes layout 2. Builds before it read layout 1 alone, so to them
it is no tag. */
#define DELTA_ADVERTISED_TAG_VERSION_PROJECT 2
/* ... and a version word from here on is a Content Evolved modded game,
whose 26 bytes are all its own (docs/delta/registry.md, "Network versions"):
no project tag is read from it */
#define DELTA_ADVERTISED_MODDED_VERSION 0xFF00

/* The projects a layout 2 tag names (docs/delta/registry.md, "Projects"): X(symbol, number, key, name).
1 is ours, which writes layout 1 alone. New numbers come from the
registry. */
#define DELTA_PROJECT_OURS 1
#define DELTA_PROJECTS(X) \
	X(_delta_project_chupathingy, 1, "chupathingy", "Chupathingy") \
	X(_delta_project_content_evolved, 2, "content_evolved", "Content Evolved") \
	X(_delta_project_gulchce, 3, "gulchce", "GulchCE")

/* The old layout, which hosts before the tag wrote (0.7.5a to 0.8.0h, wires
to chupa-38a) and which readers still take when there is no tag, so that a
new client still finds an old Delta host. Released clients read nothing
else, so a host still writes it where it does not clash with OpenCE's
meaning of the bytes (docs/delta/peer.md, "The transition"): OpenCE took the flag
0x04 for a dedicated server (version 39) and byte 3 for the game's kind
(version 37), so a dedicated server alone sets the flag, and writes its
major at byte 3 only in a game whose engine is not Slayer, the one engine
OpenCE names a kind for (DELTA_ADVERTISED_KIND_ENGINE). The flag (in the
port's flags byte, HALO_PORT_ADVERTISED_FLAGS_OFFSET) said Delta... */
#define DELTA_ADVERTISED_FLAGS_OFFSET 2
#define DELTA_ADVERTISED_FLAG 0x04
/* ... and with it, in the bytes after the flags, the host's Delta major (a
byte), then a wire, zero padded: its OLDEST COMPATIBLE wire that a released
client knows (one that checks the bytes for an exact match, as 0.7.5a's
does, then joins). Readers stop at the first zero, so the tag may follow it
in the slot's last three bytes: a host writes the slot's wire only when it
is ended before the tag (delta_compat_advertise_old) */
#define DELTA_ADVERTISED_WIRE_OFFSET 3
#define DELTA_ADVERTISED_WIRE_SIZE 16
/* ... and after the wire, to the end of the reserved bytes, the range: its
layout version (1), the host's own wire (number, letter), its oldest
compatible wire (number, letter), and a check byte (0xA5 xor the five
before). The tag's last six bytes sit where these did, with a check of its
own, so a released client never reads them as range bytes: it takes the old
slot's wire (delta_compat.h). */
#define DELTA_ADVERTISED_RANGE_OFFSET (DELTA_ADVERTISED_WIRE_OFFSET + 1 + DELTA_ADVERTISED_WIRE_SIZE)
#define DELTA_ADVERTISED_RANGE_SIZE 6
#define DELTA_ADVERTISED_RANGE_VERSION 1
/* ... the OpenCE version from which the flag can be OpenCE's (a dedicated
server): an old-layout host announcing it or later is taken for Delta only
with a wire in the old slot */
#define DELTA_ADVERTISED_FLAG_TAKEN_VERSION 39
/* ... the game engine (its stock index, Slayer) of the one game whose kind
byte OpenCE's browsers read (its version 37): a major there names an OpenCE
game type (1, SWAT), so a host writes the old layout's major and slot only
in games of other engines */
#define DELTA_ADVERTISED_KIND_ENGINE 2

/* Delta Peer's UDP port: the game's server port (NETWORK_GAME_SERVER_PORT,
5150) plus this, so 5160. A host listens there; a client sends from any
port. Its own port, so Delta's message numbers never meet OpenCE's. */
#define DELTA_PEER_PORT_OFFSET 10
#define DELTA_PEER_PORT (0x141E + DELTA_PEER_PORT_OFFSET)

/* The capability registry: one bit per optional feature. A bit's number is
never reused, a machine ignores the bits it doesn't know, and adding one
doesn't raise DELTA_MAJOR. */
enum delta_capability
{
	/* each player's platform, for the scoreboard's icons */
	_delta_capability_platform = 0,
	/* a player's ID and profile revision (the profile is the site's) */
	_delta_capability_profile = 1,
	/* a host's messages to its players: welcome, notices, the next map */
	_delta_capability_server_messages = 2,
	/* text chat between Delta players */
	_delta_capability_chat = 3,
	/* Halo PC maps' identity (MAP: the game's map's family, file name,
	size and hash), for every family past the Xbox's: Custom Edition,
	HaloMD and Halo PC retail (port/linux/src/delta_maps.c) */
	_delta_capability_ce_maps = 4,
	/* retired before use: ce_maps carries every Halo PC family's identity.
	The bit stays taken and is never set */
	_delta_capability_md_maps = 5,
	/* network co-op beyond OpenCE's */
	_delta_capability_coop = 6,
	/* AI sync beyond OpenCE's */
	_delta_capability_ai_sync = 7,
	/* map and game type votes */
	_delta_capability_vote = 8,
	/* retired before use: a console's slots are its platform key's limits
	(struct delta_platform_key), which every Delta machine sends. The bit
	stays taken and is never set */
	_delta_capability_console_slots = 9,
	/* a dedicated server's moderators: a player signs in with a key made
	from their player key, and kicks and bans from the game
	(docs/delta/peer.md, Moderation) */
	_delta_capability_moderation = 10,
	/* Bomb game types (Bomb, Grifball: docs/bomb.md) and their player traits
	(TRAITS). Room-wide: a host plays a Bomb game type only with machines
	that agreed to it, and drops any other (delta_peer_machine_lacks) */
	_delta_capability_bomb = 11,
	/* a host answers Online Games' pings before joining (p2p_probe.c):
	announced on Delta List only, never offered in a HELLO or WELCOME
	(docs/delta/list.md, Pings before joining) */
	_delta_capability_ping = 12,
	/* TRAITS' movement and melee traits (jump, gravity, melee reach): a
	player has them only while its machine and the host both agreed to it,
	so that each machine moves and strikes as the host has it, and an
	earlier build's players play as they always did */
	_delta_capability_bomb_movement = 13,
	/* TRAITS at its own number (22): Grifball test builds 2 and 3 sent it
	as 18, chat's CHAT_CONFIG. Room-wide with bomb: a host plays a Bomb game
	type only with machines that agreed to both, and drops any other */
	_delta_capability_bomb_traits = 14,
	/* changing teams during a game (docs/delta/peer.md, Team changes): a client
	asks its host (TEAM_REQUEST), the host decides and answers
	(TEAM_RESULT); the change itself reaches every machine, OpenCE's too,
	through the game's own player respawn */
	_delta_capability_team_change = 15,
	/* a dedicated server's badge (docs/server-badges.md): a client asks its
	host (BADGE_ASK) and is answered with the host's certificate and a
	signature of the client's nonce (BADGE). A host offers it only with a
	certificate of its own */
	_delta_capability_server_badge = 16,
	/* what the game's own messages leave out of the host's objects
	(docs/delta/peer.md, Object sync): every unit's shield and health as they
	change (UNIT_VITALS), so that a client's copy of a placed biped or an
	empty vehicle reads as the host's does, and the scenario names of the
	objects the host made (OBJECT_NAMES), so that a client's scripts find
	them by name */
	_delta_capability_object_sync = 17,
	/* not a capability but the host's word on its game: its console and
	cheats may change a public game with others in it (network.host_cheats,
	network_game_host_cheats_refused). Announced on Delta List alone, never
	offered in a HELLO or WELCOME; Online Games shows "Host cheats on" */
	_delta_capability_host_cheats = 18,
	/* the host's rules for its players' extras (docs/delta/peer.md, Host
	rules): HOST_RULES says whether its players may show names above heads,
	watch a follow camera while they wait to respawn, and change teams. A
	client whose host says nothing (OpenCE's, an older build) plays by the
	Xbox's rules */
	_delta_capability_host_rules = 19,
	/* verified names (docs/delta/peer.md, Verified names): the host challenges,
	each local player whose copy has a device certificate proves it
	(ID_PROOF), and the host relays the card (ID_CARD), which every client
	checks itself. Only a verified player shows by their Delta profile; a
	console leaves it out for now (HALO_CONSOLE_NO_DELTA_IDENTITY) */
	_delta_capability_identity = 20,
	/* a party's members ask their host to keep them on one team (docs/
	delta/peer.md, Party teams): each sends its party's tag (PARTY_TAG), and a
	host that honors it puts the party on one team where the teams stay
	within one player of each other. Teams stay the host's call; a host
	that says nothing (OpenCE's, an older build) places them as it always
	did */
	_delta_capability_party_teams = 21,
	/* voice chat (docs/delta/peer.md, Voice): a client says its player's frames
	(VOICE_UP) on a channel, the host decides who hears them by its rules
	(VOICE_CONFIG) and sends them on (VOICE_DOWN), never decoding them; a
	dedicated server relays it without any audio of its own */
	_delta_capability_voice = 22,
	/* players' reports (docs/delta/peer.md, Reports): a client reports another
	player to its host (REPORT), and the host says what it did
	(REPORT_RESULT). A dedicated server takes them for its moderators; a
	host without them does not offer it */
	_delta_capability_reports = 23,
	/* MCC maps (chester's loader, maps_mcc and Steam Workshop items): a
	machine that plays them and their messages in a 43-layout session (port/
	linux/game/mcc_network_messages.h). Room-wide for an MCC map: a host
	playing one drops every Delta machine without it (an older build, a
	console); a machine without Delta (OpenCE's 43) plays by its own MCC
	support */
	_delta_capability_mcc_maps = 24,
	/* the game modes layer (docs/modes.md): OpenCE's game types played by
	their version 35 rules (SWAT, Hardcore, Gun Game, Infection)
	on a Delta machine. Which of them a machine plays rides in its HELLO's
	and WELCOME's modes field (one bit a mode), so one bit serves them all.
	Room-wide for a game of one of them: a host playing one drops every
	Delta machine without the capability or that mode's bit (an older
	build, a console), and every machine without Delta (OpenCE's) when the
	number it announces is older than 35 (such a machine would read a record
	without the mode); an OpenCE machine of 35 or later plays by its own code */
	_delta_capability_game_modes = 25,
	/* the lobby's READY (docs/delta/peer.md, Lobby ready): a client says whether
	each of its players is ready (LOBBY_READY) and the host tells everyone
	who is and whether it started the countdown (LOBBY_STATE). A machine
	without it (OpenCE's, an older build) counts as ready. A player host
	offers it while its lobby is up; a dedicated server never does */
	_delta_capability_lobby_ready = 26,
	/* a game's third and fourth grenade counts (docs/delta/peer.md, Grenade
	counts): an OpenSauce map's globals may list four grenade types (SPV3's
	cluster and anti-matter grenades), and the game's messages carry two
	counts a unit. The host sends every unit's third and fourth counts
	(GRENADE_COUNTS) to each client that agreed to it; a machine without it
	plays as it always did, and its third and fourth counts stay its own */
	_delta_capability_grenade_counts = 27,
	/* OpenSauce's seats on bipeds (docs/delta/peer.md, Biped seats): on an
	OpenSauce map a unit may ride a biped's seat, which the game's seat
	messages name as they name a vehicle's. A machine without it drops such
	a seat entry, so a host lets units take a biped's seat, and sends its AI
	into one, only while every machine in its game has it. No message of
	its own */
	_delta_capability_biped_seats = 28,
	/* matchmaking's tickets (docs/delta/peer.md, Match tickets): a client
	the network matched into a game shows its host the ticket the network
	signed for its machine (MATCH_TICKET), and a host in matchmaking mode
	lets in only machines with a good ticket for its match. A host offers
	it only in matchmaking mode */
	_delta_capability_match_ticket = 29,
	/* the scripts' rcon (server/docs/lua.md, Scripts' rcon): a server's Lua
	scripts (SAPP's API) and its players' Chimera scripts talk as they do on
	Custom Edition, over rcon. The host sends a script's line for a player
	(SAPP's rprint) to that player's machine (SCRIPT_LINE), where its
	scripts' "rcon message" callback reads it; a client sends its scripts'
	rcon command (SCRIPT_COMMAND), which the host's scripts get as
	EVENT_COMMAND. A dedicated server with Lua offers it, and so does a
	player's game with Lua; a machine without it gets the line as the
	server's chat line, as before */
	_delta_capability_script_rcon = 30,
	/* the Shadowrun prototype's game type (port/linux/game/shadowrun_network.c):
	its host's round, money and magic (SHADOWRUN_STATE) and a client's
	purchases and magic selections (SHADOWRUN_REQUEST). Offered only by a
	machine in Shadowrun mode (its handlers set); any other offers nothing
	and its messages are unchanged (docs/delta/registry.md: 31, messages 46
	and 47) */
	_delta_capability_shadowrun = 31,

	NUMBER_OF_DELTA_CAPABILITIES
};

/* The second capability word: bits 32 to 63, carried in HELLO's and
WELCOME's trailing bytes and after ROSTER's entries (docs/delta/peer.md,
The second capability word). A value here is the bit's place in the second
word (bit 32 is 0). Every one is a proposal (docs/delta/registry.md): no
build offers them yet */
enum delta_capability_2
{
	/* (32) Halo 1 on Delta: shots as fire events, the host decides every
	hit (#4116) */
	_delta_capability_2_fire_events = 0,
	/* (33) Halo 1 on Delta: unit states as the fields that changed (#4228) */
	_delta_capability_2_unit_changes = 1,
	/* (34) the bandwidth and relevance module's budget (#4227) */
	_delta_capability_2_bandwidth = 2,
	/* (35) party voice outside a game (docs/delta/peer.md, Party voice;
	src/party_voice_rules.h): held, nothing sends it yet */
	_delta_capability_2_party_voice = 3,

	NUMBER_OF_DELTA_CAPABILITIES_2
};

/* The platform registry: one byte in every machine's platform key. A
number is never reused; new platforms are added at the end. */
enum delta_platform
{
	_delta_platform_unknown = 0,
	_delta_platform_pc_windows = 1,
	_delta_platform_pc_macos = 2,
	_delta_platform_pc_linux = 3,
	_delta_platform_android = 4,
	_delta_platform_steam_deck = 5,
	/* the original Xbox (Warthog) */
	_delta_platform_xbox = 6,
	_delta_platform_xbox360 = 7,
	_delta_platform_wiiu = 8,
	_delta_platform_switch = 9,
	/* ports built on ours by others: the PSP (Sheepdog01), the Vita (Lord
	Birchwood), and the Xbox One/Series in developer mode (warthog-uwp) */
	_delta_platform_psp = 10,
	_delta_platform_vita = 11,
	_delta_platform_xbox_uwp = 12,
	/* a PC build for FreeBSD (port/unix) */
	_delta_platform_pc_freebsd = 13,
	/* the PlayStation 3 (Mayo's port, warthog-ps3), and community ports to
	the PlayStation 4 and 5 */
	_delta_platform_ps3 = 14,
	_delta_platform_ps4 = 15,
	_delta_platform_ps5 = 16,
	/* the Nintendo 64 (JackT's port) */
	_delta_platform_n64 = 17,
	/* old PCs: DOS and Windows 9x, with a software renderer (JackT's Legacy
	PC port) */
	_delta_platform_pc_legacy = 18,
	/* the 2015 Steam Link (Jizzy's port: armv7, 256 MB, OpenGL ES 2) */
	_delta_platform_steamlink = 19,
	/* iPhone and iPad, and the Vision Pro, which runs the iPad build
	(Jizzy's iOS port, port/ios); and the Apple TV */
	_delta_platform_ios = 20,
	_delta_platform_tvos = 21,
	/* the Sega Dreamcast (Jilted Valkyrie's and lamb2k's port, dc-halo) */
	_delta_platform_dreamcast = 22,

	NUMBER_OF_DELTA_PLATFORMS
};

/* The platforms' names: one row a platform, in the registry's order, the
one table every place that names a platform reads (a new platform gets its
row here): its number, its key on the wire and the list (never changed),
its short tag on an Online Games row, its name in Online Games' details, and
its name in the PC menus' capitals. The unknown platform's tag and names are
empty. The rows follow the registry. */
#define DELTA_PLATFORM_NAMES(X) \
	X(_delta_platform_unknown, "unknown", "", "", "") \
	X(_delta_platform_pc_windows, "pc_windows", "WIN", "Windows", "WINDOWS") \
	X(_delta_platform_pc_macos, "pc_macos", "MAC", "Mac", "MAC") \
	X(_delta_platform_pc_linux, "pc_linux", "LNX", "Linux", "LINUX") \
	X(_delta_platform_android, "android", "AND", "Android", "ANDROID") \
	X(_delta_platform_steam_deck, "steam_deck", "STEAMOS", "SteamOS", "STEAMOS") \
	X(_delta_platform_xbox, "xbox", "XBOX", "Xbox", "XBOX") \
	X(_delta_platform_xbox360, "xbox360", "360", "Xbox 360", "XBOX 360") \
	X(_delta_platform_wiiu, "wiiu", "WIIU", "Wii U", "WII U") \
	X(_delta_platform_switch, "switch", "NX", "Switch", "SWITCH") \
	X(_delta_platform_psp, "psp", "PSP", "PSP", "PSP") \
	X(_delta_platform_vita, "vita", "VITA", "Vita", "VITA") \
	X(_delta_platform_xbox_uwp, "xbox_uwp", "XBS", "Xbox Series", "XBOX SERIES") \
	X(_delta_platform_pc_freebsd, "pc_freebsd", "BSD", "FreeBSD", "FREEBSD") \
	X(_delta_platform_ps3, "ps3", "PS3", "PS3", "PS3") \
	X(_delta_platform_ps4, "ps4", "PS4", "PS4", "PS4") \
	X(_delta_platform_ps5, "ps5", "PS5", "PS5", "PS5") \
	X(_delta_platform_n64, "n64", "N64", "N64", "N64") \
	X(_delta_platform_pc_legacy, "pc_legacy", "LGCY", "Legacy PC", "LEGACY PC") \
	X(_delta_platform_steamlink, "steamlink", "LINK", "Steam Link", "STEAM LINK") \
	X(_delta_platform_ios, "ios", "IOS", "iOS", "IOS") \
	X(_delta_platform_tvos, "tvos", "ATV", "Apple TV", "APPLE TV") \
	X(_delta_platform_dreamcast, "dreamcast", "DC", "Dreamcast", "DREAMCAST")

/* A machine's platform key: its platform and what it can take, 8 bytes on
the wire in this order (delta_wire.c). Claims, never trusted for game state,
but what a host uses to protect weaker machines: a host keeps its game's
players at or under every Delta machine's limit (delta_peer_room_limit). */
#define DELTA_PLATFORM_KEY_SIZE 8
/* the limits' layout; a machine reads the fields it knows of a newer one */
#define DELTA_PLATFORM_KEY_VERSION 1
/* ... the player opted in to games above join_players, up to
join_players_opt_in (a console's setting; off by default) */
#define DELTA_PLATFORM_KEY_OPTED_IN 0x01
/* ... a dedicated server: hosts, and has no players of its own */
#define DELTA_PLATFORM_KEY_DEDICATED 0x02

struct delta_platform_key
{
	/* enum delta_platform */
	unsigned char platform;
	/* DELTA_PLATFORM_KEY_VERSION */
	unsigned char version;
	/* DELTA_PLATFORM_KEY_* */
	unsigned char flags;
	/* the most players a game this machine hosts can have (0: it does not
	host) */
	unsigned char host_players;
	/* the most players of a game it joins, by default; and with its
	player's opt-in (at least join_players) */
	unsigned char join_players;
	unsigned char join_players_opt_in;
	/* its memory, as log2 of megabytes: 6 for 64 MB (the Xbox), 7 128 MB,
	8 256 MB, 9 512 MB, 10 1 GB, 11 2 GB, 12 4 GB...; 0 unknown */
	unsigned char memory_class;
	unsigned char reserved;
};

/* The platform policy: Delta's caveats, by platform, the defaults every
machine's key starts from and every host applies to protect the weakest
machine of its game (delta_peer.c): the most players it hosts, the most of
a game it joins (unless its player opted in: network.platform_limits =
"off"), the most it joins opted in, its memory class (log2 of megabytes),
and whether it plays network co-op (a host offers no co-op while a machine
that does not is in its game: delta_peer_room_coop). One row a platform, in
the registry's order. The consoles' rows are placeholders until their ports
play (the original Xbox's: it hosts 16 and joins 32, and plays network co-op
of up to 4 players, which its own build holds to: HALO_CONSOLE_COOP_PLAYERS;
a stock build of 16 players claims 16 in its key; the Xbox 360's and
the Wii U's hold 32, as their builds do), as are the
other ports' (docs/delta/peer.md, "Platform numbers"); the signed
legacy table's "platform_policy" section is to tune them without a release
(delta_peer_platform_policy, delta_peer_game.c). */
#define DELTA_PLATFORM_POLICY(X) \
	X(_delta_platform_unknown, 128, 128, 128, 0, 1) \
	X(_delta_platform_pc_windows, 128, 128, 128, 12, 1) \
	X(_delta_platform_pc_macos, 128, 128, 128, 12, 1) \
	X(_delta_platform_pc_linux, 128, 128, 128, 12, 1) \
	X(_delta_platform_android, 128, 128, 128, 11, 1) \
	X(_delta_platform_steam_deck, 128, 128, 128, 14, 1) \
	X(_delta_platform_xbox, 16, 32, 128, 6, 1) \
	X(_delta_platform_xbox360, 32, 32, 128, 9, 1) \
	X(_delta_platform_wiiu, 32, 32, 128, 10, 1) \
	X(_delta_platform_switch, 16, 16, 128, 12, 1) \
	X(_delta_platform_psp, 16, 16, 128, 6, 0) \
	X(_delta_platform_vita, 16, 16, 128, 9, 0) \
	X(_delta_platform_xbox_uwp, 128, 128, 128, 12, 1) \
	X(_delta_platform_pc_freebsd, 128, 128, 128, 12, 1) \
	X(_delta_platform_ps3, 16, 16, 128, 8, 0) \
	X(_delta_platform_ps4, 16, 16, 128, 12, 1) \
	X(_delta_platform_ps5, 16, 16, 128, 13, 1) \
	X(_delta_platform_n64, 0, 8, 16, 3, 0) \
	X(_delta_platform_pc_legacy, 16, 16, 128, 7, 0) \
	X(_delta_platform_steamlink, 0, 16, 128, 8, 0) \
	X(_delta_platform_ios, 128, 128, 128, 11, 1) \
	X(_delta_platform_tvos, 128, 128, 128, 11, 1) \
	X(_delta_platform_dreamcast, 0, 8, 16, 4, 0)

/* ---------- the legacy number */

/* This build's wire: the revision of the game protocol it speaks. A signed
legacy table (port/linux/src/delta.c; docs/delta/versioning.md, "The signed
table") has a row of OpenCE numbers for each wire, which CI adds to only
after a cross-play test of that wire; a build reads its own wire's row alone.
Give each release that changes what the machines send a new one, and each
build that learns a legacy layout or behavior (a newer DELTA_LEGACY_NEWEST):
a row widens every build of its wire, so a wire's builds must all play the
same OpenCE versions (docs/delta/versioning.md, "When the wire changes"). chupa-38a:
0.8.0e and the Xbox build of 2026-10-21 said chupa-32a and play 32 (33's one
bit is the host's), 0.8.0f and 0.8.0g said it too and play to 38. chupa-39a:
the tagged advertisement (a Delta host's block at the reserved bytes' tail,
no longer OpenCE's flag 0x04 and byte 3), hosts' message 91, co-op's ally
switch honored, and 39's dedicated flag on dedicated servers that announce
it. chupa-41a: the join request 234 bytes longer to hosts of 40 and later
(network_rules_join_request_extra), the refusals 8 to 13 said plainly, and
41's vote messages (78, 79, 94, 95) dropped quietly. chupa-43a: OpenCE's 42 and 43
built in (network_rules.h, "chupa-43a's facts": the join request's version
word, the distributed header's further bytes and checkpoint epoch with its
boundary message, a unit state's further parts, the riders' ejection), which
a table's layouts can also say for later versions; the game as chupa-41a's
with every older number. chupa-44a: OpenCE's 44 built in (44 is 43's layout
and rules under a new number, their build-355), an MCC map's game hosted at
the newest MCC-capable number the build or a table proves rather than a
number in the code, and a host's answer to OpenCE's MCC package request
(103): declined (104, "off"), as this build shares no MCC packages (its
joiners get the Workshop); the game as chupa-43a's otherwise. Map
sharing's messages (83 to 86) carry the layout's further header bytes from
here on, as OpenCE's do; chupa-43a's builds send and read them with the old
8-byte header at any version, so a chupa-44a machine reads both forms (by
their sizes: network_rules_share_header_size), answers a chupa-43a machine
in its form, and asks a host again in it when the longer form goes
unanswered. chupa-44b: the game modes layer (docs/modes.md): SWAT and
Hardcore played by OpenCE's version 35 rules, as a client of their hosts
and as a host (its real mode bytes in a 35+ record, the kind byte when
announcing 37 or later), the game_modes capability (25) and the HELLO's and
WELCOME's modes field; the game's messages as chupa-44a's. A mode game is
content an older wire cannot play, so its machines are refused with a
notice (network_game_server_delta_refusals) rather than desynced. chupa-45a:
the OpenCE compatibility wire (source/networking/opence_wire.h,
docs/opence-compat.md): a client offers OpenCE's join features it plays
(enemy vehicle entry, 45 | 0x8000) to a host whose advertisement carries the
flag 0x08, and plays enemy vehicle entry when such a host turns it on for a
round (the network game's cooperative_flags bit 4); no host of ours turns it
on, so the game's messages are chupa-44b's with every older wire. */
#define DELTA_WIRE "chupa-45a"

/* Wire compatibility ranges: the oldest wire each one plays the game with,
without a desync and without losing what the older wire has (a feature the
older wire lacks is dropped or unused with it; one it cannot play ends the
join cleanly). One row for a wire that plays with older ones; a wire with no
row plays with itself alone. A wire's row is added when the release is made
and is not changed afterward: an older build cannot learn of a newer row, so
a host also tells its newer clients its range in the advertisement. The first
wire a build advertised is DELTA_WIRE_FIRST_ADVERTISED: what a host of the
old layout put in the advertisement's old wire slot was its oldest compatible
wire from there on, as released clients compare it for an exact match
(delta_compat.h). Every row from DELTA_WIRE_CONSOLE_FLOOR on reaches back to
it: the oldest wire a console build in
the wild plays, so that every Chupathingy platform stays in one pool
(docs/delta/versioning.md, "The console floor"). Raise it only when every console port
has shipped a newer wire. */
#define DELTA_WIRE_CONSOLE_FLOOR "chupa-32a"
#define DELTA_WIRE_FIRST_ADVERTISED "chupa-29a"
#define DELTA_WIRE_COMPATIBILITY(X) \
	X("chupa-29a", "chupa-28a") /* maps by their own names: 29 also takes 28's hashed names and checksums */ \
	X("chupa-32a", "chupa-28a") /* 30 to 32 are additive; a host of 32 plays with 28 to 31 (docs/delta/versioning.md) */ \
	X("chupa-38a", "chupa-28a") /* 33 to 38 played by the host's number; a host announcing 32 plays as chupa-32a's */ \
	X("chupa-39a", "chupa-28a") /* the tagged advertisement and 39's dedicated flag; the game's messages as chupa-38a's, a host announcing 32 plays as chupa-32a's */ \
	X("chupa-41a", "chupa-28a") /* the longer join request to hosts of 40 on; the game's messages as chupa-39a's */ \
	X("chupa-43a", "chupa-28a") /* chupa-43a's facts, used only with a host of a version a table's layout gives them; the game's messages as chupa-41a's */ \
	X("chupa-44a", "chupa-28a") /* OpenCE's 44 built in (43's layout), MCC games at the newest proven number, 103 declined; the game's messages as chupa-43a's */ \
	X("chupa-44b", "chupa-28a") /* the game modes layer (SWAT, Hardcore): a mode game refuses older wires with a notice; the game's messages as chupa-44a's */ \
	X("chupa-45a", "chupa-28a") /* the OpenCE compatibility wire: OpenCE's join features offered to their hosts that read them, enemy vehicle entry played when their host turns it on; our hosts turn it on for no one, so the game's messages as chupa-44b's */

/* Each wire's newest OpenCE network version that every build of it plays by
its own rules (DELTA_LEGACY_NEWEST when it was made): the most a signed
table's row may widen that wire's builds to safely, without layouts. A row is
added with the wire and never changed (the released
ones stay as they were); DELTA_WIRE's is DELTA_LEGACY_NEWEST, so a build that learns a newer
version's rules has a new wire. */
#define DELTA_WIRE_LEGACY_NEWEST(X) \
	X("chupa-28a", 28) \
	X("chupa-29a", 29) \
	X("chupa-32a", 33) \
	X("chupa-38a", 38) \
	X("chupa-39a", 39) \
	X("chupa-41a", 41) \
	X("chupa-43a", 43) \
	X("chupa-44a", 44) \
	X("chupa-44b", 44) \
	X("chupa-45a", 44)

/* the oldest network version a build that reads the tagged advertisement
says in its HELLO: chupa-39a's row above, the first such wire. A host whose
advertisement carries the tag alone hears none older; one that also carries
the old layout may (released builds before the tag said 32 or older). */
#define DELTA_TAG_OLDEST_LEGACY 39

/* how many OpenCE numbers past the newest this build knows (the table
below, and the one announced, the newest this build or the signed table has
proven as a host) are presumed additive: a client joins their hosts from the
day OpenCE raises, before a table follows. The built-in maximum
(HALO_PORT_NETWORK_VERSION_MAXIMUM) is at least the table's newest version
plus this, and a signed table's row at least its
announce plus this, and never below the built-in maximum (delta.c). Such a host's game is played as an additive
raise is: what the client does not know it drops, and content it can't
match (a map of another version) ends its join rather than playing on. A
raise that changes an existing message is breaking: a release follows it
(docs/delta/versioning.md, "The legacy number"). */
#define DELTA_LEGACY_PRESUMED 1

/* the newest OpenCE network version whose rules this build plays as a
client (DELTA_LEGACY_VERSIONS' newest row). A Delta
client says it in its HELLO, and a host goes by it, with the number it
announces, for what that client reads: the game settings record of 35's
layout, and whether it reports a static target's own damage
(network_rules_host_settings_size). Builds before it said their
HALO_PORT_NETWORK_VERSION there, 32 or older. */
#define DELTA_LEGACY_NEWEST 44

/* OpenCE's network versions (HALO_PORT_NETWORK_VERSION in its builds), the
first of its releases with each, and whether the version's change is one the
version before plays multiplayer with as it is (additive: messages a machine
of the older version drops) or not (breaking). A change this build plays
both sides of, by the host's number (35's longer settings record), is
additive here, and its row says what a machine of the older version can't
read. OpenCE's clients join only hosts of their exact version; ours join
every version back to the newest breaking one
(HALO_PORT_NETWORK_VERSION_MINIMUM), and our hosts announce the newest they
play as OpenCE's hosts do (HALO_PORT_NETWORK_VERSION, which may be older
than the newest row: a client plays by its host's version,
network_rules_of_version, before our hosts do). One row a version, oldest
first; the command repository's watch adds a row when it follows OpenCE's raise
(tools/follow.py there). Versions 1 to 9 each changed the wire format
(port/linux/NETCODE.md, "Versions"). */
#define DELTA_LEGACY_VERSIONS(X) \
	X(10, "build-73", additive) /* players' pings for the scoreboard */ \
	X(11, "build-76", breaking) /* the gametype's PC options in the settings record */ \
	X(12, "build-118", additive) /* network co-op */ \
	X(13, "build-119", additive) /* co-op's extra enemies */ \
	X(14, "build-123", additive) /* co-op devices' positions, units opening and closing */ \
	X(15, "build-124", additive) /* co-op allegiances, loading zones, falling players */ \
	X(16, "build-125", additive) /* co-op: every machine stays on the host's BSP */ \
	X(17, "build-128", additive) /* followed from OpenCE: additive */ \
	X(18, "build-129", additive) /* followed from OpenCE: additive */ \
	X(19, "build-132", additive) /* co-op's player collisions switch, in a padding byte of the game settings */ \
	X(20, "build-133", additive) /* password games' internet listings (another listing layout); game messages as 19 */ \
	X(21, "build-141", additive) /* killing blows and resting bodies resent, co-op BSP switches by the host's crossing */ \
	X(22, "build-145", additive) /* a Custom Edition map named custom_maps\\<name> in the game's settings */ \
	X(23, "build-147", additive) /* a Custom Edition map's blocks past the Xbox tools' limits kept, its version in the game's settings; Xbox maps as 22 */ \
	X(24, "build-149", additive) /* the gametype's PC vehicle set: every vehicle the map places */ \
	X(25, "build-169", additive) /* units' integrated lights in the object states; a banned machine told so */ \
	X(26, "build-184", additive) /* internet play's signalling, version 4 (WebRTC, for browsers; p2p_signal.c reads 3 and 4); game messages as 25 */ \
	X(27, "build-189", additive) /* Custom Edition map sharing's messages (a machine of 26 drops them); game messages as 25 */ \
	X(28, "build-201", additive) /* no message changed: a script's switch_bsp keeps a multiplayer game's first, the flashlight past the Xbox limits, a second weapon readied while firing (wire chupa-28a) */ \
	X(29, "build-206", additive) /* a Custom Edition map by its own name, its hash's first 32 bits its version in the game record (a client of 29 also takes 28's hashed names and header checksums; wire chupa-29a) */ \
	X(30, "build-206", additive) /* elevator riders carried by the tick's own movement, a host takes only the across of a client's word on a unit riding an elevator (moving, or stood on at rest), a client discards the height of a correction on its elevator up to 4.0 */ \
	X(31, "build-206", additive) /* the pregame keep-alive's fourth byte pair sent as zero and the packet table's field lists on their own messages, datagrams stamped more than 450 ticks from the sender's latest dropped, client_ready, client_identity and hit reports taken from a stream alone, a second game on one computer (its own port) */ \
	X(32, "build-244", additive) /* the host's policy on aiming assist for the mouse and keyboard (message 90), a client's input saying whether its player plays co-op without friendly fire (wire chupa-32a) */ \
	X(33, "build-266", additive) /* co-op's second switch in the settings' co-op byte (bit 1: the players' hits spare their AI allies), the host's to act on; in no release of OpenCE's, its testing builds alone */ \
	X(34, "build-266", additive) /* no message changed: scenery and devices that are a shield alone are static targets too, every machine runs static targets' shields, a client reports no damage a static target deals, a static target's copy made during play found by the nearest; in no release */ \
	X(35, "build-266", additive) /* OpenCE's own game types (SWAT, Infection, Gun Game, Hardcore): the gametype's options 0x2C bytes, the settings record 16 bytes longer, which a machine of 34 cannot read; this build reads both, by the host's number, and leaves a game of one it does not play; in no release */ \
	X(36, "build-266", additive) /* the host's shield effects, a new message (91) a machine of 35 drops */ \
	X(37, "build-268", additive) /* a listed game's kind (an OpenCE game type and Hardcore) in a byte that was zero: the advertisement's fourth reserved byte and the internet listing's stamp; this build shows the name in the list and marks the games it does not play; no message or record changed */ \
	X(38, "build-268", additive) /* the shield effects message takes a seventh value, 6, for each machine's own look; this build draws stock for it, as for the others */ \
	X(39, "build-294", additive) /* a dedicated server's game: the advertisement's flag 0x04 and the internet listing's flag 32; no message or record changed (first build: the oldest published release whose commit has the change, by git ancestry, 2026-10-27; older releases were removed, so an earlier one may have had it) */ \
	X(40, "build-334", additive) /* the join request 234 bytes longer (a pass and a proof for OpenCE's own servers, sent as zeros), which a host of 40 needs and an older one ignores; a dedicated server's refusals 8 to 12; in no release of OpenCE's alone */ \
	X(41, "build-334", additive) /* a refusal 13 (too many machines from one address), messages 78 and 79 laid out anew and 94 and 95 (map votes) new, all dropped by this build; co-op's flags bit 2 (a dedicated host) ignored */ \
	X(42, "build-344", additive) /* in no release: the join request's version word, the distributed header 12 bytes (a checkpoint epoch, the host's boundary message 96), a unit state's scripted pose (bit 6), the settings record 64 bytes longer, MCC-only messages; this build plays both sides of it by the host's number (network_rules.h, "chupa-43a's facts") */ \
	X(43, "build-344", additive) /* a unit state's deck part (bit 7) and 107 (riding, dropped), riders thrown from a vehicle on its side; with 42's changes, played by the host's number: a host of ours announces it only for a game it is asked to (delta_legacy_host_game_at) */ \
	X(44, "build-355", additive) /* no message, record or size changed: the number alone (their MCC package sharing offers more and leaves stock resources out, which this build neither sends nor requests: a request of theirs is declined); 43's layout and rules */

/* ---------- the legacy table (port/linux/src/delta.c)

The numbers in use (delta_legacy_announce, _minimum and _maximum, in
halo_port_limits.h) are the built-in ones, widened by the newest signed
legacy table this machine has (or set by a local, unsigned override). */

/* at start-up, on the game's thread: loads the cached table, and fetches a
newer one in the background (never holding anything up) */
void delta_legacy_start(void);
/* a console with HTTPS (HALO_CONSOLE_HTTPS): one round of fetching the
signed table (the site, else GitHub), blocking, on a thread of the port's
(with CONSOLE_HTTPS_STACK_SIZE + DELTA_REFRESH_STACK_SIZE of stack to
spare: the document is read on it); 1 if a valid table came
(taken, or no newer than the one in use), 0 if none could be had */
int delta_legacy_refresh(void);
/* the serial of the signed table in use; 0 for none (or a local override,
which is never passed on) */
unsigned int delta_legacy_serial(void);
/* the signed table in use as it travels between machines (the signature's
128 hex digits, a line feed, the document) into buffer: its size, or 0 for
none or when it does not fit (DELTA_LEGACY_SIGNED_SIZE always does) */
int delta_legacy_signed(char *buffer, int size);
/* a signed table from elsewhere (another machine): checked, and used if it
is newer than the one in use and widens no less than the built-in numbers;
1 if it was taken */
int delta_legacy_offer(const char *signed_table, int size);
/* whether the table in use turns a capability off (its kill switch) */
int delta_capability_disabled(int capability);
/* what the build follows, for its log and status: "Following OpenCE
build-145 (table 2)" (the table's row names the OpenCE build the cross-play
gate proved it with), "Following OpenCE network version 20 (built in)" */
#define DELTA_FOLLOWS_SIZE 32
void delta_legacy_following(char *text, int size);

/* ---------- auto-announce: the number a host announces

A host announces the newest OpenCE version the table in use proves for
hosting: its row's announce, or a newer one its optional "hosting" list
names (versions the cross-play gate proved with our host and their clients
alone; docs/delta/versioning.md, "Auto-announce"). Older builds skip the list and go by
announce. network.announce pins a number instead ("latest", the default,
follows the table). A new number is taken at once, except while a game this
machine hosts is under way (delta_legacy_hold): then at its end, so that one
game is played by one number. */
#define DELTA_HOSTING_MAXIMUM 8
/* the newest number a desktop build (or a dedicated server: HALO_GAME_BROWSER)
hosts with no table row for its wire: chupa-41a's announce, 41 (0.8.1d to
0.9.0's number), so that a new wire plays at it until a signed table's row
for it says otherwise; a console's build without the list keeps
HALO_PORT_NETWORK_VERSION */
#define DELTA_BUILT_IN_HOSTING 41
/* the newest version the table in use proves for hosting (its announce, or
its hosting list's newest) */
int delta_legacy_hosting_newest(void);
/* (the game) a game this machine hosts is under way (1) or not (0): while
it is, the number announced stays as it was */
void delta_legacy_hold(int hold);
/* whether network.announce pins the number announced (and the pin in use, or
0 when it is not one this machine may announce) */
int delta_legacy_pinned(void);
/* the number the next games this machine hosts announce, whatever the table
in use and network.announce say: delta_legacy_mcc_version's for a game on an
MCC map (the MCC helper asks it before hosting), so that OpenCE's MCC
machines join it; 0 goes back to the usual number. Taken at once in the lobby, and at a game's
end while one is under way (delta_legacy_hold). A version this build does
not play (past the newest it knows, by its rules or the table's layouts, or
outside the numbers it joins) is refused: 0, else 1. A host of a version
with a version word (42 on) refuses a join request without it */
int delta_legacy_host_game_at(int version);
/* the number a game on an MCC map is hosted at: the newest this build may
host whose layout carries MCC's record and messages (42 on,
DELTA_LEGACY_MCC_FIRST): the newest the table in use proves for hosting when
that is past the build's own rules (a later version's layout, from the
table), else the newest built in (DELTA_LEGACY_NEWEST), within the numbers
the build joins; 0 when none is (a local table that narrows below 43: 42
was in no release of OpenCE's, so no one would join). From chupa-44a:
before, 43 was in the code, so a raise of OpenCE's number was a release */
int delta_legacy_mcc_version(void);
#define DELTA_LEGACY_MCC_FIRST 42
#define DELTA_LEGACY_MCC_RELEASED 43

/* ---------- host protections: what a host enforces for its clients

The cross-play gate proves that games stay in agreement, not that our host
enforces what OpenCE's clients of a number count on their host to enforce.
A row may say what it takes: "requires": ["<name>", ...], the protections a
host must have to announce any number the row proves past the build's own
(HALO_PORT_NETWORK_VERSION). A build lacking one, or not knowing its name,
announces its own number instead, whatever the row's announce and hosting
list say, and logs which protection is missing; it still joins the row's
range as a client. A row without "requires" is followed as before.
(docs/delta/versioning.md, "Host protections".)

The names, and whether this build has each (1) or not (0). A name is never
renamed or reused: an older build reads the names it was made with. Add one
with 0 when a row needs to name it before any build has it, and set it to 1
in the build that enforces it, as a host and a dedicated server alike.
tools/delta_table.py refuses a row that requires a name not listed here. */
#define DELTA_HOST_PROTECTIONS(X) \
	X(hit_report_checks, 1) /* each client's hit report checked before the host deals it (network_damage.c): the reporter's own player, damage of a weapon they hold or lately held, a grenade the host saw them throw or the vehicle they drive, the target near where the host had it when the shooter saw it (a second back at most), within the weapon's reach, no more hits than the weapon fires */ \
	X(hit_line_of_sight, 1) /* each reported hit checked for a line between shooter and target (network_damage.c): from 0.9.0. Until the check's rewrite (#2022) it is checked and logged; refused only when network.hit_line_of_sight enforces (off by default). Counted as had either way, so hosts announce what the table proves as before */ \
	X(address_machine_limit, 0) /* a limit on the machines joined from one address (OpenCE's refusal 13): 0.9.0 has it (network.max_machines_per_address), off by default on a player's host, so 0 until hosts and dedicated servers alike enforce it */ \
	X(map_votes, 0) /* the host runs OpenCE's map votes (messages 94 and 95): in no build yet */
/* the most names a row's "requires" may give */
#define DELTA_REQUIRES_MAXIMUM 16

/* ---------- platform floors: the oldest build of each platform our hosts play

The table's "platform_floors" (docs/delta/versioning.md, "Platform floors"):
by a platform's key, the oldest network version a Delta machine of that
platform may say in its HELLO and still play with a host of ours:
{"dreamcast": {"network": 42}}. Each platform's floor is its own, so a slow
port's moves no other platform's, nor our consoles'. A table without the
section, or without a platform's row, leaves that platform as before: no
floor at run time, every number from 11 on played (our consoles keep the
build-time floor, DELTA_WIRE_CONSOLE_FLOOR, as ever). A host drops a Delta
machine of a platform with a floor whose HELLO says an older number, with a
notice (network_game_server_delta_refusals); a client under its own
platform's floor joins no Delta host and says why. A machine without Delta,
or one that names the unknown platform (0), is never judged by a floor.
Builds before 0.9.2 skip the section as an unknown key. */
/* the most rows a table's "platform_floors" may have (a table with more is
dropped whole) */
#define DELTA_PLATFORM_FLOORS_MAXIMUM 64
/* the platform's floor in the table in use: the oldest network version its
Delta machines play our hosts at, 0 for none */
int delta_platform_floor(int platform);
/* the rule host and client apply: whether a Delta machine of the platform
whose HELLO says legacy_version is under its platform's floor (1), or plays
(0: no floor, or at or past it) */
int delta_platform_floor_refuses(int platform, int legacy_version);

/* whether a local, unsigned table (network.legacy_table) is in use */
int delta_legacy_override(void);
/* whether this machine relays signed tables (Delta Peer: takes them from
and sends them to other machines): not with a local table in use, nor
without a key to check one with */
int delta_legacy_relay(void);

/* ---------- layouts: the table's facts about newer OpenCE versions

A wire from chupa-38a on reads "layouts" in its row: for a network version,
the facts a host of it sends that this build reads by data, not code (the
game settings record's size, the gametype's options' length, the distributed
messages a machine that does not know them drops, the shield effects
message's largest value, from chupa-41a the join request's length past
0x70 and its fill, and from chupa-43a where the join request carries the
version, the distributed header's further bytes and checkpoint epoch, a
unit state's further parts and the riders' ejection; docs/delta/versioning.md,
"Layouts"). A fact holds for its
version and every later one until the next fact, and is used only for
versions past DELTA_LEGACY_NEWEST (the build's own rules are the built-in
facts) and only within the limits network_rules.c sets (port/linux/game/
network_rules.h): a fact past them is not taken. Plain numbers, 0 for a fact
not said. */
#define DELTA_LAYOUT_FACTS 16
#define DELTA_LAYOUT_KIND_BYTES 32
struct delta_layout_fact
{
	unsigned short version;
	/* the game settings record's bytes at the network's 128 machines and
	128 players, and the gametype's options' bytes in it */
	unsigned short settings_size;
	unsigned short options_size;
	/* the largest value the shield effects message (91) takes */
	unsigned short shield_effects_maximum;
	/* the distributed message kinds a host of the version sends that a
	machine that does not know them drops: a bit a kind (kind 8 is bit 0 of
	byte 1) */
	unsigned char dropped[DELTA_LAYOUT_KIND_BYTES];
	/* (chupa-41a on) the bytes a client's join request carries after its
	first 0x70 (the Xbox's and the hardware id) to a host of the version,
	and how they are filled: join_request_said when the fact says it (0 is
	a length too: none), join_request_fill DELTA_LAYOUT_FILL_ZEROS, the
	only fill this build writes, or DELTA_LAYOUT_FILL_UNKNOWN for another
	the fact names, whose length is then not taken */
	unsigned short join_request_extra;
	unsigned char join_request_said;
	unsigned char join_request_fill;
	/* (chupa-43a on) where in those bytes the client writes its network
	version (the host's number), 16 bits big-endian (the packet codec's):
	join_request_version_said when the fact says it */
	unsigned short join_request_version_at;
	unsigned char join_request_version_said;
	/* (chupa-43a on) the bytes every distributed message's header has after
	its first 8 (in a batch, each message's too), 0 for not said; and the
	kind of the host's checkpoint boundary when the first 4 of them are a
	checkpoint epoch, 0 for none */
	unsigned char header_extra;
	unsigned char epoch_kind;
	/* (chupa-43a on) a unit state's parts this build does not write, by
	bit: their size (0 none) and where they are (DELTA_LAYOUT_PART_...),
	which a reader passes over */
	unsigned char unit_part_size[8];
	unsigned char unit_part_at[8];
	/* (chupa-43a on) riders leave a vehicle on the ground whose up's height
	is below this, in thousandths (0: not said; the built-in rule is upside
	down, below 0) */
	unsigned short rider_ejection_up;
};
#define DELTA_LAYOUT_FILL_ZEROS 0
#define DELTA_LAYOUT_FILL_UNKNOWN 1
/* where a unit state's further part is: after its up (alive and placed
alone), or last (alive alone) */
#define DELTA_LAYOUT_PART_AFTER_UP 1
#define DELTA_LAYOUT_PART_LAST 2

/* the table in use's facts for this build's wire (its own row's, or the
local override's), oldest first, into facts (at most count): how many */
int delta_legacy_layouts(struct delta_layout_fact *facts, int count);

/* the largest document, and signed table. 64 KB from this build; builds
before it read 16 KB, so tables are published at 16 KB or less
(tools/delta_table.py's PUBLISH_SIZE) until those builds are gone */
#define DELTA_LEGACY_DOCUMENT_SIZE 65536
#define DELTA_LEGACY_SIGNED_SIZE (128 + 1 + DELTA_LEGACY_DOCUMENT_SIZE)
/* the stack delta_legacy_refresh needs beyond the HTTPS client's (the
document, its answer's headers and the signature's) */
#define DELTA_REFRESH_STACK_SIZE (DELTA_LEGACY_DOCUMENT_SIZE + 6 * 1024)

#endif
