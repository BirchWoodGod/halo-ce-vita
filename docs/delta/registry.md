# Delta registry

Every number Delta assigns, written down in one place. The same data is in
[registry.json](registry.json), which other projects can read and test
against. Chupathingy's game repository keeps its code in step with the
game's own copy of this registry (`docs/delta/registry.json` and
`registry.md` there), which is kept in step with this one. The test doesn't
read this repository's files yet.

Numbers are assigned by pull request to this repository and approved by the
spec's maintainers ([CONTRIBUTING.md](https://github.com/ChupathingyCE/delta-spec/blob/main/CONTRIBUTING.md#numbers)). Numbers
are never reused. A number stays with what it was given to, even if that
project stops.

## Platforms

A machine's platform number, the first byte of its platform key
([peer.md](peer.md#platform-keys)). The key is the name on the wire and in
the game list; the tag is the short label on a game list row. Its policy row
is in [peer.md](peer.md#platform-policy) and in registry.json's
`platform_policy`.

A number is for a platform, not for a project. Windows is Windows and
Linux is Linux, whoever made the build; a platform has a number of its own
only where it has a build of its own (SteamOS, 5; old Windows, Legacy PC,
18). A fork or another project sends its platform's number and tells
itself apart by its build name (HELLO's build text, the game list's
`build`) and, when it hosts with Delta, its project number
([Projects](#projects)). A web build is a platform like
any other: it gets its number by pull request when someone asks for it.
The First port column names the port a number was first given for.

| Number | Key | Tag | Name | Class | First port | Status |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | `unknown` |  |  |  |  | a machine that doesn't say |
| 1 | `pc_windows` | WIN | Windows | pc | Chupathingy | in use |
| 2 | `pc_macos` | MAC | Mac | pc | Chupathingy | in use |
| 3 | `pc_linux` | LNX | Linux | pc | Chupathingy | in use |
| 4 | `android` | AND | Android | handheld | Chupathingy | in use |
| 5 | `steam_deck` | STEAMOS | SteamOS | handheld | Chupathingy | in use |
| 6 | `xbox` | XBOX | Xbox | console | Chupathingy (warthog-xbox) | in use |
| 7 | `xbox360` | 360 | Xbox 360 | console | Chupathingy (warthog-360) | in use |
| 8 | `wiiu` | WIIU | Wii U | console | Chupathingy (warthog-wiiu) | in use |
| 9 | `switch` | NX | Switch | console | Chupathingy (warthog-switch), port by thelinkin | in use |
| 10 | `psp` | PSP | PSP | handheld | Sheepdog01 | community port |
| 11 | `vita` | VITA | Vita | handheld | Lord BirchWood | community port |
| 12 | `xbox_uwp` | XBS | Xbox Series | console | ReviveMe | community port |
| 13 | `pc_freebsd` | BSD | FreeBSD | pc | Renkoto (port/unix) | in Chupathingy's tree |
| 14 | `ps3` | PS3 | PS3 | console | Mayo's fork | community port |
| 15 | `ps4` | PS4 | PS4 | console | MobSlicer152 | in use |
| 16 | `ps5` | PS5 | PS5 | console |  | reserved, no known port |
| 17 | `n64` | N64 | N64 | console | JackT | community port |
| 18 | `pc_legacy` | LGCY | Legacy PC | pc | JackT | community port |
| 19 | `steamlink` | LINK | Steam Link | console | Steam Link build (port work by JizzyRivers) | in progress |
| 20 | `ios` | IOS | iOS | handheld | JizzyRivers (`port/ios`) | in use (approved 2026-11-04) |
| 21 | `tvos` | ATV | Apple TV | console | JizzyRivers (`port/ios`) | in use (approved 2026-11-04) |
| 22 | `dreamcast` | DC | Dreamcast | console | Jilted Valkyrie and lamb2k (dc-halo) | community port (assigned 2026-11-14) |

### How to ask for a number

If your platform is in the table, use its number. If it isn't, open a
pull request on
[ChupathingyCE/delta-spec](https://github.com/ChupathingyCE/delta-spec)
that adds the next number to this page and to registry.json, with its policy
row: the platform, your port's name and link, roughly how much memory the
game gets there, how many players it handles joining and hosting (0 if it
never hosts), and whether it plays network co-op. An issue first is fine if
you'd rather ask. The number is yours once the spec's maintainers approve
the pull request; each implementation then adds it to its own code and
site. Until then, send 0 (unknown).

## Capability bits

Delta Peer's capability bits ([peer.md](peer.md#capability-registry)). A
bit is never reused. "Ports never send" marks the bits a HELLO or WELCOME
never carries: retired ones, and the game list's own.

| Bit | Name | Status | Ports never send | Note |
| --- | --- | --- | --- | --- |
| 0 | `platform` | in use |  |  |
| 1 | `profile` | in use |  |  |
| 2 | `server_messages` | in use |  |  |
| 3 | `chat` | in use |  |  |
| 4 | `ce_maps` | in use |  |  |
| 5 | `md_maps` | retired | yes |  |
| 6 | `coop` | assigned, not offered yet |  |  |
| 7 | `ai_sync` | assigned, not offered yet |  |  |
| 8 | `vote` | proposal |  | votes (VOTE_STATE, 48; VOTE_CHOICE, 49). Built in Chupathingy, not released |
| 9 | `console_slots` | retired | yes |  |
| 10 | `moderation` | in use |  |  |
| 11 | `bomb` | in use |  |  |
| 12 | `ping` | list only | yes |  |
| 13 | `bomb_movement` | in use |  |  |
| 14 | `bomb_traits` | in use |  |  |
| 15 | `team_change` | in use |  |  |
| 16 | `server_badge` | built, keys not issued |  | BADGE_ASK and BADGE are built and clients offer the bit, but no badge key has been issued yet: no build accepts a certificate, and a host offers the bit only when it has one |
| 17 | `object_sync` | in use |  |  |
| 18 | `host_cheats` | list only | yes |  |
| 19 | `host_rules` | in use |  |  |
| 20 | `identity` | in use |  |  |
| 21 | `party_teams` | in use |  |  |
| 22 | `voice` | in use |  |  |
| 23 | `reports` | in use |  |  |
| 24 | `mcc_maps` | in use |  | a room-wide content gate for MCC maps, plus HOST_NUMBER (39). No map identity on the wire: MAP (17) carries families 0 to 4 only, so an MCC map is never identified by hash over Delta Peer |
| 25 | `game_modes` | in use |  |  |
| 26 | `lobby_ready` | in use |  |  |
| 27 | `grenade_counts` | in use |  |  |
| 28 | `biped_seats` | in use |  | OpenSauce's seats on bipeds; no message of its own. A host lets units take a biped's seat only while every machine in its game has it. Offered by desktop builds with Custom Edition maps since 0.9.2c |
| 29 | `match_ticket` | proposal |  | matchmaking: a client shows its host the network's signed ticket for its place in the match (MATCH_TICKET, 43); a host offers it only in matchmaking mode. Built in Chupathingy, not released |
| 30 | `script_rcon` | proposal |  | the scripts' rcon: a host sends a script's line for one player (SCRIPT_LINE, 44); a client sends its scripts' rcon command (SCRIPT_COMMAND, 45). Offered by builds with Lua once that side's scripts are set; a machine without it gets the line as the server's chat line. Built in Chupathingy, not released |
| 31 | `shadowrun` | proposal |  | the Shadowrun prototype's game type: a host sends its rounds, money and casts (SHADOWRUN_STATE, 46); a client sends its players' purchases and magic (SHADOWRUN_REQUEST, 47). Offered only in Shadowrun mode. Built in Chupathingy, not released |

### The second capability word

The first word's 32 bits are all spoken for. New features take bits 32 to
63, in a second word that rides in new trailing bytes of HELLO, WELCOME
and ROSTER ([peer.md](peer.md#the-second-capability-word)). A machine
before it sends none, read as 0. Every bit here is a proposal: the
numbers are held for these features, and change status when one ships.

| Bit | Name | Status | Ports never send | Note |
| --- | --- | --- | --- | --- |
| 32 | `fire_events` | proposal |  | Halo 1 on Delta: a client sends its shots as fire events and the host decides every hit, instead of hit reports (game #4116). A Legacy machine keeps sending hit reports |
| 33 | `unit_changes` | proposal |  | Halo 1 on Delta: the host sends unit states as the fields that changed (game #4228). The Legacy wire and the game's determinism don't change |
| 34 | `bandwidth` | proposal |  | one bandwidth and relevance module: a machine says the budget it can take, and the host fills each machine's updates by relevance within it (game #4227) |
| 35 | `party_voice` | proposal |  | party voice outside a game (game #4200): members of a Delta party talk to each other peer to peer, each pair straight to each other first and through the relay when it can't (PARTY_VOICE_HELLO, 50; PARTY_VOICE_FRAME, 51; PARTY_VOICE_BYE, 52; [peer.md](peer.md#party-voice), Party voice). A machine without it uses its game's PARTY channel alone. Held: the rules are built in Chupathingy, nothing sends yet |

### Title features

A title's own 32-bit feature field, beside the second word in HELLO and
WELCOME. Its bits mean what the title the game plays ([Titles](#titles))
says, so Halo 2 and Halo 3 features never spend Delta's capability bits.
Halo 1 sends 0. No bit is assigned yet.

## Wire IDs

A wire ID names a revision of Chupathingy's game code
([versioning.md](versioning.md#wire-compatibility-ranges)). The `chupa-*`
wire IDs are Chupathingy's own: they are listed here so others can read
them, but Chupathingy assigns them, not this registry's process. Another
implementation never writes one: its host leaves the tag out, or writes a
layout 2 tag with its project number ([Projects](#projects),
[ports.md](ports.md#if-you-host-games-from-your-port)). The current one
is `chupa-45a`. The console floor, the oldest wire every
newer one must still play with, is `chupa-32a`. The first
wire hosts advertised is `chupa-29a`.

| Wire | Builds | Plays back to | Newest network version |
| --- | --- | --- | --- |
| `chupa-20a` | 0.7.0b |  |  |
| `chupa-23a` | 0.7.1b |  |  |
| `chupa-24a` | 0.7.1c to 0.7.1e |  |  |
| `chupa-26a` | 0.7.2e, 0.7.3e |  |  |
| `chupa-28a` | 0.7.4e, 0.7.5 |  | 28 |
| `chupa-29a` | 0.7.5a and later 0.7.5 builds | `chupa-28a` | 29 |
| `chupa-32a` | 0.8.0 to 0.8.0g, consoles of 2026-10-21 | `chupa-28a` | 33 |
| `chupa-38a` | 0.8.0h | `chupa-28a` | 38 |
| `chupa-39a` | 0.8.1b, 0.8.1c | `chupa-28a` | 39 |
| `chupa-41a` | 0.8.1d to 0.9.0 | `chupa-28a` | 41 |
| `chupa-43a` | development builds before 0.9.1 (no release) | `chupa-28a` | 43 |
| `chupa-44a` | 0.9.1, 0.9.1a | `chupa-28a` | 44 |
| `chupa-44b` | 0.9.2 to 0.9.2c | `chupa-28a` | 44 |
| `chupa-45a` | 0.9.3 (in development) | `chupa-28a` | 44 |

## Projects

Whose game code a host runs, as a Delta tag of layout 2 names it
([peer.md](peer.md#the-tag)). A host of Chupathingy's code writes layout 1,
its wire, and never layout 2; a host of any other project's code that
answers HELLO writes layout 2 with its project's number
([ports.md](ports.md#if-you-host-games-from-your-port)). So a layout 2 tag
names 2 or later, and one that says 0 or 1 is no tag. The two bytes after
the number are that project's own version, which the project defines;
another project's reader shows it and never joins by it.

A number is for a project (its game code), not for a platform: a project's
builds on every platform send the same number, and their platform keys say
the platform. Ask for one the way you ask for a platform number
([How to ask for a number](#how-to-ask-for-a-number)), with your project's
name and link, before your host writes a tag. Until then, host without a
tag.

| Number | Key | Name | For | Status |
| --- | --- | --- | --- | --- |
| 0 | `none` |  |  | never in a tag |
| 1 | `chupathingy` | Chupathingy | Chupathingy | in use: writes layout 1 alone |
| 2 | `content_evolved` | Content Evolved | [Content Evolved (Watanoge)](https://github.com/Watanoge/halo-content-evolved) | in use |
| 3 | `gulchce` | GulchCE | [GulchCE (chester)](https://github.com/chestahh/GulchCE) | in progress |

The tag's layouts:

| Layout | Name | Meaning |
| --- | --- | --- |
| 1 | `wire` | a build of Chupathingy's game code: its wire and its oldest compatible wire ([Wire IDs](#wire-ids)) |
| 2 | `project` | a host of another project's code: its project number, that project's own version (2 bytes, little-endian), a reserved byte (0); joined by its network version alone |

## Platform floors

Each platform's own floor in the signed legacy table (`platform_floors`,
[versioning.md](versioning.md#platform-floors)): the oldest network version a
Delta machine of that platform may say in its HELLO and still play with a
host that reads the section. A table carries at most 64 rows. A platform
without a row has no floor at run time; Chupathingy's consoles then keep the
build-time console floor, `chupa-32a`. A row is added here when a table that
carries it is signed.

| Platform | Floor | Since table | Why |
| --- | --- | --- | --- |

None yet.

## Network versions

The legacy protocol's network version, as hosts announce it
([versioning.md](versioning.md#the-legacy-number)). Chupathingy's clients join
hosts of 11 to 45; 11 is the newest breaking version. Every
version's change is in [versioning.md](versioning.md#legacy-versions).

Numbers seen in the wild:

| Version | Who announces it |
| --- | --- |
| 32 | older Chupathingy and console builds |
| 41 | chupa-41a's builds (0.8.1d to 0.9.0) |
| 42 | ports that play 42's layout; Chupathingy's clients play it by the host's number |
| 43 | OpenCE's 43 hosts; `chupa-43a`'s hosts of MCC maps (development builds, no release) |
| 44 | current: announced when the signed table's row for a wire lists it for hosting (with no row, a desktop build or server hosts 41 and a console 32; the number built into the code is 32). From `chupa-44a`, the number a host plays an MCC map's game at ([peer.md](peer.md), HOST_NUMBER) |
| version with bit 15 set (0x8000) | a GOAT H1 host closed to other builds: closed, never joinable. A Chupathingy host of any title but Halo 1 ([Titles](#titles)) sets it too, and a copy of the same title reads it off |
| 0xFF00 to 0xFFFF | Content Evolved's modded games ([Content Evolved (Watanoge)](https://github.com/Watanoge/halo-content-evolved)): 0xFF00 plus the mod version (0xFF70 is mod version 112). All 26 of the advertisement's reserved bytes are then Content Evolved's ([LAN advertisement](#lan-advertisement)). Bit 15 is set here too: never joinable by another build |

## LAN advertisement

The 26 reserved bytes of a host's game advertisement
([peer.md](peer.md#the-advertisement)). The version word in bytes 0 and 1
says whose layout the rest is.

### Stock layout

A version word below 0xFF00: a network version.

| Bytes | Value | Name | Meaning | For | Status |
| --- | --- | --- | --- | --- | --- |
| 0, 1 |  | `version` | the network version the host announces (little-endian) | the game protocol | in use |
| 2 | 0x01 | `distributed` | the distributed netcode (always set) | the game protocol | in use |
| 2 | 0x02 | `in_progress` | the game is under way | the game protocol | in use |
| 2 | 0x04 | `dedicated` | a dedicated server (version 39 and later); the old Delta layout's flag before that | the game protocol | in use |
| 2 | 0x08 | `mcc` | from OpenCE's network version 45: the host reads the feature bits of a join word (OpenCE's; hosts of wire `chupa-45a` and later set it always). From older GulchCE hosts: the host plays the MCC network protocol's join and settings record ([peer.md](peer.md#mcc-games)) | OpenCE's join features; the MCC network protocol (from GulchCE) | in use: OpenCE 45 hosts and Chupathingy hosts from `chupa-45a` set it; the MCC meaning only from older GulchCE builds |
| 3 |  | `kind` | the game's kind (version 37 and later), 0 before | the game protocol | in use |
| 4 |  | `mcc_version` | with the flag 0x08, the MCC network protocol's version | the MCC network protocol (from GulchCE) | reserved: used by older GulchCE builds; no current build sets them |
| 5 to 15 |  |  | zero, but for the old Delta layout ([peer.md](peer.md#the-old-layout)) |  | reserved |
| 16 |  | `title` | a Chupathingy host of Halo 2 or Halo 3 says its title's number ([Titles](#titles): 2 or 3), which a list believes before anything else; 0 from every other host, Halo 1's included (none said: Halo 1, or the Shadowrun prototype by its engine). Written only past the old Delta layout's wire text (byte 15 zero). OpenCE's machines leave and ignore it | Chupathingy (titles) | in use |
| 17 to 25 |  | `delta_tag` | the Delta tag ([peer.md](peer.md#the-tag)): layout 1 a build of Chupathingy's code and its wire, layout 2 another project's host ([Projects](#projects)) | Delta | in use |

### Content Evolved's modded games

A version word of 0xFF00 to 0xFFFF: a Content Evolved modded game
([peer.md](peer.md#content-evolveds-modded-games)). All 26 bytes are
Content Evolved's ([Content Evolved (Watanoge)](https://github.com/Watanoge/halo-content-evolved)).
Another reader reads none of its own meanings from them (no MCC flag or
version, no kind, no Delta tag) and shows the game as one it can't play.

Content Evolved's layout, for information; it is theirs to change:

| Bytes | Meaning |
| --- | --- |
| 0, 1 | 0xFF00 plus the mod version (little-endian) |
| 2 | flags, among them 0x08 skulls, 0x10 skull drops, 0x20 the randomizer, 0x40 a Tag Injector share |
| 3 to 14 | the randomizer's setup |
| 15 to 22 | the skulls, a bitmask |
| 24, 25 | the host's real network version |

## Platform key flags

The flags byte of a platform key ([peer.md](peer.md#platform-keys)).

| Value | Name | Meaning |
| --- | --- | --- |
| 0x01 | `opted_in` | the player opted in to games above join_players, up to join_players_opt_in |
| 0x02 | `dedicated` | a dedicated server: hosts, and has no players of its own |

## Internet listing

A host's listing on internet play's brokers: the signed record a browser
reads to show a public game and join it by its invite (signed with
`hceu-lobby-1`, [Labels](#labels)). OpenCE's builds publish and read the
same listing, so its flags and stamp are shared with them.

### Listing flags

The listing's flags byte. A browser ignores a flag it doesn't know.

| Value | Name | Meaning | For | Status |
| --- | --- | --- | --- | --- |
| 1 | `open` | the game takes joins now |  | in use |
| 2 | `in_progress` | a game is under way |  | in use |
| 4 | `teams` | a team game |  | in use |
| 8 | `closed` | the host stopped: this listing ends its game (a tombstone) |  | in use |
| 16 | `password` | the invite's token is sealed with a password's key |  | in use |
| 32 | `dedicated_opence` | a dedicated server's game, as OpenCE's network version 39 says it ([versioning.md](versioning.md#legacy-versions)); a dedicated server that announces 39 or later sets it with 128 |  | in use |
| 64 | `modded` | a Content Evolved modded game: stamp byte 1 is its mod version ([LAN advertisement](#content-evolveds-modded-games)). Content Evolved lists it in its listing format 2, which OpenCE's and Chupathingy's builds don't read; a browser that reads it without the same mod version shows it as not playable | Content Evolved (Watanoge) | in use |
| 128 | `dedicated` | a dedicated server's game, nobody playing at the host (Chupathingy's); either 32 or 128 lists a game as dedicated |  | in use |

### Listing stamp

The 8 bytes before the listing's signature. The signature covers them, so
a browser keeps every byte as it came, including the ones it doesn't read.

| Byte | Name | Meaning | For | Status |
| --- | --- | --- | --- | --- |
| 0 | `kind` | the game's kind, from network version 37: an OpenCE game type in the low seven bits and Hardcore in bit 7 ([versioning.md](versioning.md#legacy-versions)). A host that announces an older number, and a closed listing, send 0 | OpenCE | in use |
| 1 | `mod_version` | with flag 64, Content Evolved's mod version, the low byte of its advertisement's version word; 0 otherwise | Content Evolved (Watanoge) | in use |
| 2 | `map_source` | Content Evolved's map source: where the host's map comes from, in Content Evolved's own numbering (its documentation is the reference); 0 from every other host | Content Evolved (Watanoge) | in use |
| 3 to 6 |  | none yet: a host sends 0 |  | reserved |
| 7 | `title` | a Chupathingy host of Halo 2 or Halo 3 says its title's number ([Titles](#titles): 2 or 3), which a browser believes before anything else; 0 from every other host, Halo 1's and OpenCE's included (none said: Halo 1, or the Shadowrun prototype by its engine). OpenCE's browsers keep it as it came and read nothing from it | Chupathingy (titles) | in use |

### How to ask for a flag or a stamp byte

The same way as any number ([CONTRIBUTING.md](https://github.com/ChupathingyCE/delta-spec/blob/main/CONTRIBUTING.md#numbers)): a
pull request that adds it to this page and to registry.json, saying what it
means, who sets it and what a browser that doesn't know it does. Since
OpenCE's builds read the same listing, say too how theirs treat it. Until
the pull request is merged, send 0 there.

## Messages

Delta Peer's message types ([peer.md](peer.md), the message table). A type
is never reused, and a machine ignores a type it doesn't know. The
capability is the one both sides must have agreed to before the message is
sent; none means any Delta session.

| Type | Name | Way | Capability |
| --- | --- | --- | --- |
| 1 | HELLO | client to host | none |
| 2 | WELCOME | host to client | none |
| 3 | LEGACY | host to client | none |
| 4 | ROSTER | host to client | none |
| 5 | BYE | either | none |
| 6 | PROFILE | client to host | `profile` |
| 7 | TABLE | either | none |
| 8 | TABLE_HAVE | either | none |
| 9 | MOD_CHALLENGE | host to client | `moderation` |
| 10 | MOD_PROOF | client to host | `moderation` |
| 11 | MOD_STATE | host to client | `moderation` |
| 12 | MOD_ACTION | client to host | `moderation` |
| 13 | MOD_RESULT | host to client | `moderation` |
| 14 | MOD_NOTICE | host to client | `moderation` |
| 15 | MOD_BIND | host to client | `moderation` |
| 16 | MOD_BIND_ANSWER | client to host | `moderation` |
| 17 | MAP | host to client | `ce_maps` |
| 18 | CHAT_CONFIG | host to client | `chat` or `server_messages` |
| 19 | CHAT_SAY | client to host | `chat` |
| 20 | CHAT_LINE | host to client | `chat` or `server_messages` |
| 21 | CHAT_REFUSED | host to client | `chat` |
| 22 | TRAITS | host to client | `bomb` and `bomb_traits` |
| 23 | TEAM_REQUEST | client to host | `team_change` |
| 24 | TEAM_RESULT | host to client | `team_change` |
| 25 | BADGE_ASK | client to host | `server_badge` |
| 26 | BADGE | host to client | `server_badge` |
| 27 | UNIT_VITALS | host to client | `object_sync` |
| 28 | OBJECT_NAMES | host to client | `object_sync` |
| 29 | HOST_RULES | host to client | `host_rules` |
| 30 | ID_CHALLENGE | host to client | `identity` |
| 31 | ID_PROOF | client to host | `identity` |
| 32 | ID_CARD | host to client | `identity` |
| 33 | PARTY_TAG | client to host | `party_teams` |
| 34 | VOICE_UP | client to host | `voice` |
| 35 | VOICE_DOWN | host to client | `voice` |
| 36 | VOICE_CONFIG | host to client | `voice` |
| 37 | REPORT | client to host | `reports` |
| 38 | REPORT_RESULT | host to client | `reports` |
| 39 | HOST_NUMBER | host to client | `mcc_maps` |
| 40 | LOBBY_READY | client to host | `lobby_ready` |
| 41 | LOBBY_STATE | host to client | `lobby_ready` |
| 42 | GRENADE_COUNTS | host to client | `grenade_counts` |
| 43 | MATCH_TICKET | client to host | `match_ticket` |
| 44 | SCRIPT_LINE | host to client | `script_rcon` |
| 45 | SCRIPT_COMMAND | client to host | `script_rcon` |
| 46 | SHADOWRUN_STATE | host to client | `shadowrun` |
| 47 | SHADOWRUN_REQUEST | client to host | `shadowrun` |
| 48 | VOTE_STATE | host to client | `vote` |
| 49 | VOTE_CHOICE | client to host | `vote` |
| 50 | PARTY_VOICE_HELLO | either | `party_voice` |
| 51 | PARTY_VOICE_FRAME | either | `party_voice` |
| 52 | PARTY_VOICE_BYE | either | `party_voice` |

## Halo 2 and Halo 3 build stamp

A Halo 2 or Halo 3 host tells each joiner its build stamp (`H2_NET_BUILD_STAMP`, `port/linux/game/halo2/h2_net_stamp.c`). A joiner whose stamp is another leaves and says why. Raise it with any change to what the level builders make or to a Halo 2 or Halo 3 message kind's layout or meaning, and take the next number here first.

| Stamp | Change |
|---|---|
| 1 | The first stamp |
| 2 | 0.9.3a: Halo 2's level objects as a 0.9.3a host makes them |
| 3 | The tags a message names go as their keys (`h2_tag_map.c`) |
| 4 | 0.9.3a: a Halo 3 host with no frame pass makes the same effects' sheets as its joiner (`h3_effects.inc`) |
| 5 | Halo 3's equipment message carries the host's grenade detonations and their things' ends (`h3_grenades.c`) |
| 6 | Kept for a cross-set change that needs one; not taken yet |

### Mode kinds

The game's own distributed message kinds that only Halo 2 and Halo 3 games
carry (`port/linux/game/network_distributed.h`, `h2_net_kinds.c`). A copy
not in one of those modes sends none and drops them as kinds it does not
know, so a Halo 1 game is as it was. The numbers are kept whatever the
build; take the next free one here first.

| Kind | Name | Carries |
|---|---|---|
| 50 | `props_states` | Halo 2 levels' physics props |
| 52 | `h2_medals` | Halo 2's medals and post-game counts |
| 53 | `h2_emblems` | Halo 2's emblems |
| 54 | (connection streams) | the lobby's emblems |
| 55 | `h2_dual_wield` | dual wielding |
| 56 | (connection streams) | a dedicated server's playlist |
| 57 | `h2_build_stamp` | the host's build stamp |
| 58 | (connection streams) | the lobby's nameplates |
| 59 | `h2_boot_request` | a client's ask that its host boot a betrayer (`h2_betrayal.c`) |
| 60 | `h3_appearance` | Halo 3's appearances |
| 62 | `h3_equipment` | Halo 3's equipment |
| 63 | `h3_host_migration` | Halo 3's host migration |
| 92 | `h3_forge_edits` | Halo 3's Forge edits |

51 and 61 are free.

### Halo 3 equipment message (kind 62) entry kinds

Byte 0 of each entry (`h3_equipment.c`):

| Kind | Entry |
|---|---|
| 1 | A player's carried equipment |
| 2 | A pickup on the ground |
| 3 | A deployed piece of equipment |
| 4 | A device group a multiplayer level's switches set |
| 5 | A spike's or firebomb's detonation; with flags bit 1, one of its things' ends (`h3_grenades.c`) |
| 6 | A campaign level's text state: titles, the objective line (`h3_campaign_text.c`) |
| 7 | A campaign level's navigation point (`h3_campaign_text.c`) |
| 8 | A sound call the level's scripts play (`h3_campaign.c`) |
| 9 | A campaign level's machines' positions (`h3_campaign_devices.inc`) |
| 10 | A campaign level's named objects' states (`h3_campaign_devices.inc`) |
| 11 | A looping sound the level's scripts keep playing (`h3_campaign.c`) |
| 12 | An item out of the map (`h3_campaign.c`) |

### Nameplate message (kind 58, on the connection streams) directions

The `direction` byte (`h2_nameplate.c`):

| Direction | Message |
|---|---|
| 0 | A joiner's nameplate grant (CPLT), to the host |
| 1 | The host's table of the lobby's nameplates |
| 2 | A joiner's Halo 3 account grant (CGRT) and its issuer's certificate (CISS), to the host (Halo 3 mode alone): version (1, 1), direction (1, 2), local player (1, 0 to 3), title (1, 3), CGRT (112), CISS (112); an all-zero CGRT and CISS take the player's back. The host keeps it for the game and checks it against the player's card ([link.md](link.md#account-grants)) |

## Map families

MAP's family byte ([peer.md](peer.md), Map identity). A new family goes
last. There is no MCC family: `mcc_maps` carries no map identity.

| Number | Family |
| --- | --- |
| 0 | `xbox`: Xbox |
| 1 | `custom_edition`: Custom Edition |
| 2 | `halomd`: HaloMD |
| 3 | `halo_pc`: Halo PC retail |
| 4 | `pack`: an Xbox map pack's map |

## Project Ark map identity

A Project Ark (Halo 2 and Halo 3) host's map identity in the game record
([services.md](services.md#content-checks-for-project-ark)). Halo 1's
record is not changed.

The map version (32 bits):

| Bits | What |
| --- | --- |
| 31 | a custom map: its whole identity follows its name (below) |
| 28 to 30 | the files' kind: 1 the Xbox's (Halo 2), 2 MCC's, 3 the Xbox 360's (Halo 3) |
| 12 to 27 | 16 bits of the map's digest (a custom map's: the first two bytes of its whole digest) |
| 0 to 11 | 12 bits of shared.map's digest |

0 is an older host's: checked for nothing on a stock map, refused on a
custom one.

A custom map's whole identity, in the record's map name, bytes 64 to 127
(the name itself ends before byte 64). Numbers are little-endian:

| Offset | Size | What |
| --- | --- | --- |
| 0 | 2 | "CM" |
| 2 | 1 | layout: 1 |
| 3 | 1 | title: 2 (Halo 2) or 3 (Halo 3) |
| 4 | 8 | the package's Workshop item; 0 for a map with no package |
| 12 | 6 | ModVersion: major, minor, patch, 2 bytes each; 0 with no package |
| 18 | 2 | 0 |
| 20 | 32 | SHA-256 of "MCC custom map 1", the file's size (8 bytes), every byte of the .map file and its package metadata digest (below) |
| 52 | 12 | 0 |

The package metadata digest is SHA-256 of "MCC package metadata 1", then
the package's `ModInfo.json` and the map's own JSON (its `MultiplayerMaps`
entry), sorted by path (lowercase, `/` separators), each as its path, a zero
byte, its length (4 bytes) and its bytes. It is all zeros for a map with no
package.

A new layout takes the next number. A copy that doesn't know a layout
treats it as no custom identity, and refuses the game.

## Host rules flags

HOST_RULES's flags byte ([peer.md](peer.md#host-rules)): what a host lets
its players turn on. A machine ignores a flag it doesn't know.

| Value | Name | Meaning |
| --- | --- | --- |
| 0x01 | `player_names` | names above other players' heads allowed |
| 0x02 | `follow_camera` | a follow camera while waiting to respawn allowed |
| 0x04 | `late_join_hold` | a player who joins a game in progress waits for the next game |
| 0x08 | `joins_locked` | the host takes no new machines now |
| 0x10 | `air_turn_aim` | a shot fired while turned around in mid-air goes where the player aims |
| 0x20 | `delta_only` | the host takes Delta machines only: a Legacy machine is told, then dropped |

## Game modes

The game modes field of HELLO and WELCOME ([peer.md](peer.md#game-modes),
`game_modes`): the modes a machine plays, one bit each.

| Bit | Value | Mode |
| --- | --- | --- |
| 0 | 0x01 | SWAT |
| 1 | 0x02 | Hardcore |
| 2 | 0x04 | Gun Game |
| 3 | 0x08 | Infection |

## Permissions

A role's permission bits, the same on a server, in MOD_STATE and in the
site's role lists ([control.md](control.md)). MOD_STATE carries 0x001 to
0x100.

| Bit | Name | Meaning |
| --- | --- | --- |
| 0x001 | `view` | status, players, bans, log, audit, playlists, settings |
| 0x002 | `warn` | warn |
| 0x004 | `kick` | kick |
| 0x008 | `ban_timed` | ban for no longer than MOD_STATE's ban minutes |
| 0x010 | `ban` | ban for longer, or for ever |
| 0x020 | `unban` | unban |
| 0x040 | `map` | maps, the playlist, the game |
| 0x080 | `settings` | settings, game types |
| 0x100 | `roles` | roles: accounts, moderators, the link |
| 0x200 | `invite` | invite roles below one's own (the server's and the site's role lists; not in MOD_STATE) |
| 0x400 | `console` | the server console's own: tokens, accounts (the server's and the site's role lists; not in MOD_STATE) |

## Device certificates

A device certificate's (CDEV) flags and capabilities ([link.md](link.md#device-identity)).
Unknown bits are ignored.

| Flag | Name | Meaning |
| --- | --- | --- |
| 0x01 | `legacy` | enrolled with a player key |
| 0x02 | `console` | a console |

| Capability | Name | Meaning |
| --- | --- | --- |
| 0x01 | `play` | prove identity in games |
| 0x02 | `stats` | confirm stats lines, send reports |
| 0x04 | `profile` | privacy and clan answers from the game |
| 0x08 | `moderate` | sign in to moderation; the server still checks the role |
| 0x10 | `social` | friends, presence, invites |
| 0x20 | `devices` | approve another device's code, revoke another device of the account |

Account marks: the top byte of the capabilities field, facts the issuing
network vouches for about the account. A mark grants nothing and counts only
for a certificate that chains to the root keys of the network that set it.

| Mark | Name | Meaning |
| --- | --- | --- |
| 0x01000000 | `developer` | a developer of the issuing network's project |
| 0x02000000 | `tester` | a tester of the issuing network's project |
| 0x04000000 | `lead` | the issuing network's project lead |

## Report reasons

REPORT's reason ([peer.md](peer.md#reports)). A host refuses one it doesn't know.

| Number | Name | Meaning |
| --- | --- | --- |
| 1 | `cheating` | cheating |
| 2 | `abuse` | abuse in chat or voice |
| 3 | `griefing` | griefing or betraying |
| 4 | `name` | an offensive name |
| 5 | `other` | something else |

## Moderation actions

MOD_ACTION's action ([peer.md](peer.md)). A host refuses one it doesn't know.

| Number | Name |
| --- | --- |
| 1 | `warn` |
| 2 | `kick` |
| 3 | `ban` |
| 4 | `end_game` |
| 5 | `next_map` |
| 6 | `mute` |
| 7 | `unmute` |
| 8 | `lock` |
| 9 | `unlock` |

## Labels

Text that goes into signatures, hashes and topic names. These are wire
constants: never change, translate or rename one, even where it names a
project, or every signature and hash made with it stops checking. `\n` is a
line feed and part of the label.

| Label | Kind | Used for |
| --- | --- | --- |
| `chupathingy identity issuer v1\n` | signature | the issuer certificate (CISS) ([link.md](link.md)) |
| `chupathingy device cert v1\n` | signature | a device certificate (CDEV) ([link.md](link.md)) |
| `chupathingy device revocations v1\n` | signature | the revocation list (CREV) ([link.md](link.md)) |
| `chupathingy device id\n` | hash | a device ID: the first 16 bytes of SHA-256 of the label and the key ([link.md](link.md)) |
| `chupathingy legacy enroll v1\n` | signature | enrolling a device with a player key ([link.md](link.md)) |
| `chupathingy device refresh v1\n` | signature | refreshing a device certificate ([link.md](link.md)) |
| `chupathingy device token v1\n` | signature | asking for a device token ([link.md](link.md)) |
| `chupathingy device start v1\n` | signature | starting sign-in by code ([link.md](link.md)) |
| `chupathingy device code v1\n` | hash | the code a device shows when signing in by code ([link.md](link.md)) |
| `chupathingy device confirm v1\n` | signature | confirming sign-in by code ([link.md](link.md)) |
| `chupathingy device signout v1\n` | signature | signing a device out |
| `halo-ce-universal player id\n` | hash | a player ID from a player key ([link.md](link.md)) |
| `halo-ce-universal moderator key\n` | hash | a moderator key's seed from a player key ([control.md](control.md)) |
| `delta identity proof v1\n` | signature | ID_PROOF, a player's proof in a game ([peer.md](peer.md)) |
| `delta moderation proof v1\n` | signature | MOD_PROOF ([peer.md](peer.md)) |
| `delta moderation action v1\n` | signature | MOD_ACTION ([peer.md](peer.md)) |
| `delta moderation bind v1\n` | signature | MOD_BIND_ANSWER ([peer.md](peer.md)) |
| `delta control request v1\n` | signature | a server's Delta Control request to the site ([control.md](control.md)) |
| `delta control response v1\n` | hash | the site's Delta Control response (keyed BLAKE2b) ([control.md](control.md)) |
| `chupathingy server badge v1\n` | signature | a server badge certificate |
| `chupathingy server badge proof v2\n` | signature | BADGE's proof ([peer.md](peer.md)) |
| `chupathingy server badge announce v1\n` | signature | the server's signature of its invite and the time in a game list announce |
| `chupathingy console id v1\n` | hash | a console's ID in the console link |
| `chupathingy console link v1\n` | signature | a linked console's requests (followed by confirm, profile or report) |
| `chupathingy console link commit v1\n` | hash | the console link's commitment |
| `chupathingy console link code v1\n` | hash | the console link's code |
| `chupathingy console claim v1\n` | signature | a console's stats claim |
| `chupathingy probe` | signature | PROBE_ANSWER, before joining ([list.md](list.md)) |
| `hceu-lobby-1` | signature | a host's internet listing over the brokers |
| `hceu/2` | hash | a keyed hash (HMAC) in internet play's signalling |
| `hceu/3/` | topic | the MQTT topic prefix of internet play's signalling (probe answers too) ([list.md](list.md)) |
| `doorbell/` | topic | the MQTT topic prefix of the doorbell ([link.md](link.md)) |

## Titles

In the spec: [registry.md](https://github.com/ChupathingyCE/delta-spec/blob/main/registry.md#titles). Which game a copy plays
(`port/linux/include/titles.h`). One Delta profile plays every title; each
title keeps its own lists, games and stats. A request or record that says
no title is Halo 1. Numbers are never reused.

| Number | Key | Game |
| --- | --- | --- |
| 0 | `unknown` | not said: read as `halo1` |
| 1 | `halo1` | Halo: Combat Evolved, every content family (Xbox maps, CE+ Xbox, the packs, Custom Edition, HaloMD, Halo PC, MCC's Halo 1 maps, SPV3) |
| 2 | `halo2` | Project Ark (Halo 2): the `ark` mode |
| 3 | `halo3` | Project Ark (Halo 3): the `halo3` mode |
| 4 | `stubbs` | Stubbs the Zombie: the `stubbs` mode |
| 5 | `shadowrun` | the Shadowrun prototype: the `s` mode, and the Xbox Shadowrun build |
| 6 | `halo3odst` | Project Ark (Halo 3: ODST): the `halo3` mode on ODST's maps, hidden and offline (never listed or reported) |
| 7 | `reserved7` | reserved |

The services that carry titles, and what each title can do on Delta:
[services.md](services.md). No Delta Peer message or capability bit is
added for titles: the title rides in the site's request fields, the closed
bit above, and the number a Halo 2 or Halo 3 host says in its LAN
advertisement (byte 16) and its internet listing (stamp byte 7). A list
believes the title a game says; a game that says none is Halo 1's (or the
Shadowrun prototype's, by its engine), never told by its map's name.

## Title results

In the spec: [registry.md](https://github.com/ChupathingyCE/delta-spec/blob/main/registry.md#title-results). The versions of a Halo 2
or Halo 3 game's full results document, `POST /v1/title_results`
([title-results.md](title-results.md)). A version only adds fields; the
services keep every field, known or not. Halo 1 sends none: its events
batch ([stats.md](stats.md)) and the Legacy wire are unchanged.

| Title | Version | Status | What |
| --- | --- | --- | --- |
| `halo2` | 1 | in use | everything Halo 2 sent its stats services; the services keep it whole |
| `halo3` | 1 | in use | the same document: the shared fields now; Halo 3's own (its 51 statistics, 58 medals, 61 damage types, carry events) are added as Halo 3's collection lands |

## Other numbers

| What | Number |
| --- | --- |
| Delta major | 1 |
| the game's server port (UDP) | 5150 |
| system link search (UDP) | 5151 |
| Delta Peer (UDP) | 5160 |
| map sharing (TCP) | 5153 |
| the original Xbox build's title ID | 0x43480001 (set in warthog-xbox) |
