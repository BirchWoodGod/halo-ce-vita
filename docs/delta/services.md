# Delta services

Delta is one network for every game this engine plays. Each online feature
is one Delta **service**, and each game reaches it through a thin
**adapter**. A player's one Delta profile is their account in every game:
no game asks for an account of its own.

Every record a service keeps or sends (a listed game, an invite, presence, a
party's go, a report) carries the game's **title**. A record that says no
title is Halo CE's, so every older build and every older record keeps
working as it did: an old protocol is never dropped.

The code is in `port/linux/src/delta_services/`: one header per service, and
`adapters/` for the games. A service that exists today reads the real thing;
one that doesn't yet answers "not yet" with a line a player can read, so a
menu shows nothing rather than something made up.

## Titles

| Number | Key | Game | Plays online now | Shown |
| --- | --- | --- | --- | --- |
| 0 | `unknown` | not said: read as Halo CE | | |
| 1 | `halo1` | Halo: Combat Evolved (every content family) | yes | yes |
| 2 | `halo2` | Project Ark (Halo 2) | yes (its own list) | yes |
| 3 | `halo3` | Project Ark (Halo 3) | System Link | yes |
| 4 | `stubbs` | Stubbs the Zombie | no | yes |
| 5 | `shadowrun` | the Shadowrun prototype | yes (its own list) | yes |
| 6 | `odst` | Halo 3: ODST | no | hidden |
| 7 | `reach` | Halo: Reach | no | hidden |

Numbers are kept forever and never reused (the registry's `titles`).
Hidden titles are reserved: no list shows them and no mode plays them yet.

## The services

| # | Key | Service | Today | Next |
| --- | --- | --- | --- | --- |
| 1 | `titles` | Titles: numbers, names, what each can do | live | |
| 2 | `identity` | Identity: one profile, a 64-bit player ID, the Delta Tag as the gamertag, split screen guests | live | per-title settings on the profile |
| 3 | `sessions` | Sessions and the game list: a game's record (title, slots, privacy), its join link | live: announce, list, join; another title's game is closed to other titles | matchmade sessions |
| 4 | `content` | Content checks before a join | live for Halo 2 and Halo 3 (the host's map files against yours); Halo CE checks its maps as before | map sets per playlist |
| 5 | `presence` | Presence: the title, what you're doing, the game if it can be joined | live with a game's invite; another title's says its title (no activity sent yet) | presence without a game ("Halo 2 · Campaign") |
| 6 | `social` | Friends, requests, blocks, invites, parties | live; invites and a party's go name the title | friends' rows by title, messages |
| 7 | `config_files` | Game files: signed per title, language and version (news, tips, network settings, playlists, ban texts) | not yet | |
| 8 | `playlists` | Playlists | live: FIND GAME's Halo CE playlists; a dedicated server's playlist in its lobby | playlists v2 (types, parties, guests, skill range, vetoes, game sets) |
| 9 | `stats` | Stats and carnage reports | live: Halo CE's reports; Project Ark's say their title | per title and playlist records |
| 10 | `ratings` | Ranks and ratings | not yet | |
| 11 | `bans` | Network-wide matchmaking bans, with reason texts | not yet (servers keep their own bans) | |
| 12 | `inbox` | Messages, clans in the menus, mutes on the profile, reviews as reports | not yet | |
| 13 | `file_share` | File share: slots and quota for films, clips, screenshots, variants, Forge layouts | not yet | |
| 14 | `achievements` | Achievements as per-title badges | not yet | |

Not planned: arbitration (hosts report), a separate NAT service (Delta's
tunnel reaches every peer), host migration for dedicated servers.

## Adapters

| Adapter | Game | How it reaches the services |
| --- | --- | --- |
| `halo_ce.c` | Halo CE | today's calls (the game list, the friends state, the site's playlists); Halo CE plays exactly as before |
| `ark_halo2.c` | Project Ark (Halo 2) | its menus ask directly: the player's name (the Delta Tag when signed in), friends, the playlist, ranks |
| `ark_halo3.c` | Project Ark (Halo 3) | the same providers with Halo 3's title; Halo 3's front end shows them |
| `halo2_core_stubs.c` | a native Halo 2 core | each of its 94 XOnline and 11 XNet calls mapped to one service and how it answers |
| `halo3_core_stubs.c` | a native Halo 3 core (started) | its user, session, friends, Guide, voice, content and achievement calls, mapped the same way |

The stub tables hold call names and the answer each gets, nothing more:
the services are our own, written against what the games ask for.

### Identity for the games

- **Player ID:** the first 8 bytes of the copy's public player ID (its top
  two bits clear): the same in every game and every run.
- **Gamertag:** the profile's Delta Tag, cut to the game's 15 characters, in
  characters its menus can draw. A copy with no profile shows its game
  profile's name.
- **Guests:** the other players on one machine. Guest 1 to 3 has the
  owner's ID with its number in the top two bits, and keeps their own name.

### Content checks for Project Ark

A Project Ark host sends its map's identity in the game record's map
version: which files it has (the Xbox's, MCC's or the Xbox 360's) and a
digest of the map and of shared.map. A joining copy with other files is
told before the game starts, in one line ("This server uses MCC's Halo 2
files. Yours are the Xbox files."). A host that sends none is checked for
nothing, and older copies ignore it.

## The services list

A node says which services it runs at `GET /v1/services`:

```json
{"version": 1,
 "services": [{"number": 1, "key": "titles", "name": "Titles", "status": "live", "paths": []},
              {"number": 8, "key": "playlists", "name": "Playlists", "status": "planned",
               "paths": ["/v1/playlists"], "not_yet": "Matchmaking playlists are coming."}]}
```

`number` and `key` are the table above; `status` is `live`, `partial` or
`planned`; `not_yet` is there only for a service that isn't live. A path
of a planned service (and anything under it) answers 501 with
`{"error": "<the not_yet line>", "reason": "not_yet", "service": "<key>"}`;
an unknown path still answers 404. `version` changes only if the shape
does; new members may be added and readers skip what they don't know.

## Game files (proposed)

The game files service is not built in the game or on any node yet. This
is the format the game will read, written down so a node can serve it
first. It follows the signed legacy table: one signed document, checked
against the network's published keys, a serial that only goes up.

Per title and language, a manifest and its signature:

    GET /v1/files/<title>/<language>/manifest.json
    GET /v1/files/<title>/<language>/manifest.json.sig
    GET /v1/files/<title>/<language>/<name>

`<title>` is the title key (`halo1`, `halo2`, `halo3`); `<language>` a
two-letter code, `en` always present (a copy asks for its own and falls
back to `en`). The manifest:

```json
{"version": 1, "title": "halo2", "language": "en", "serial": 42,
 "files": [{"kind": "motd", "name": "motd.txt", "size": 812,
            "sha256": "<64 hex digits>"}]}
```

- `serial`: a whole number, higher with every change; a copy keeps the
  last manifest it verified and takes a new one only with a higher serial.
- `manifest.json.sig`: the Ed25519 signature (64 bytes, raw) of the
  manifest's exact bytes, by the network's primary or recovery key (the
  keys the legacy table is signed with). The files themselves aren't
  signed: each is checked against its `size` and `sha256` in the verified
  manifest.
- `kind`: `motd` (the message of the day, plain UTF-8 text, first line its
  title), `tips` (UTF-8 text, a tip a line), `network` (network settings,
  JSON), `playlists` (JSON), `playlist_descriptions` (JSON),
  `game_sets` (JSON), `ban_texts` (JSON: reason number to text). A kind a
  copy doesn't know is skipped. The JSON kinds' contents are each
  title's own and are written down when that title's reader is built.
- A file missing, a size or digest that doesn't match, or no verified
  manifest at all: the copy uses what it had (the last verified files),
  else its built-in defaults. Nothing it can't verify is ever used.
- The per-player and per-machine standing files are not in the manifest:
  they need the player's sign-in and come with the bans service.

Until a node serves these, `/v1/files` answers 501 as above.

## On the wire

Everything here is additive. No new Delta Peer messages and no new
capability bits: the title rides in fields older readers already skip
(`title` on presence, invites and party go in the site's requests; the
closed bit on another title's advertised network version, which every
Halo build already reads as "not joinable"). A Halo CE request is byte
for byte what it was. The game doesn't send `activity` yet: the site takes
it, and the presence service can make it, but presence without a game
comes later.

These are internal until the Delta specification takes them up: the
registry here carries the title numbers.
