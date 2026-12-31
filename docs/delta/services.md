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
| 3 | `halo3` | Project Ark (Halo 3) | yes (its own list) | yes |
| 4 | `stubbs` | Stubbs the Zombie | no | yes |
| 5 | `shadowrun` | the Shadowrun prototype | yes (its own list) | yes |

Numbers are kept forever and never reused (the registry's `titles`).

## The services

| # | Key | Service | Today | Next |
| --- | --- | --- | --- | --- |
| 1 | `titles` | Titles: numbers, names, what each can do | live | |
| 2 | `identity` | Identity: one profile, a 64-bit player ID, the Delta Tag as the gamertag, split screen guests | live; Halo 1 colors and Halo 2 and Halo 3 looks kept on the profile ([appearance sync](#appearance-sync)) | Halo 1 colors in the Delta Guide |
| 3 | `sessions` | Sessions and the game list: a game's record (title, slots, privacy), its join link | live: announce, list, join; another title's game is closed to other titles | matchmade sessions |
| 4 | `content` | Content checks before a join | live for Halo 2 and Halo 3 (the host's map files against yours); Halo CE checks its maps as before | map sets per playlist |
| 5 | `presence` | Presence: the title, what you're doing, the game if it can be joined | live with a game's invite; another title's says its title; Halo 1, Halo 2 and Halo 3 say what you're doing (`activity`: menus, campaign, custom, matchmaking, split screen, and Halo 3's `forge` and `theater`), Halo 3 its detail too (`stage`, `difficulty`, `coop`, `game_type`, `map`: keys only), Halo 2 its `difficulty` and `stage` with `debug.presence_detail`; a friend's row says a detail's difficulty, co-op and game type in words | presence without a game ("Halo 2 · Campaign") |
| 6 | `social` | Friends, requests, blocks, invites, parties | live; invites and a party's go name the title; a friend in another title reads "Playing <title>"; joining a friend from Halo 2's FRIENDS goes through the invite join; Halo 2's squad is a party (`delta_party.h`): a party keeps its leader's title, friends' rows show a friend's party, and members follow the leader's lobby through Halo 2's invite join | Halo 3's lobby as a party |
| 7 | `config_files` | Game files: signed per title, language and version (news, tips, network settings, playlists, ban texts) | live in the game: it reads a signed set when the site has one (none yet), its message of the day and tips on the main menu (Halo CE on the Guide's toast, Halo 2 in its own style; Halo 3 in its headquarters tab and its matchmaking search screen); Halo CE and Halo 2 read the [JSON kinds](#the-json-kinds): playlists' names, the event settings, Halo 2's search tuning | Halo 3's readers; staff publishing |
| 8 | `playlists` | Playlists | live: FIND GAME's Halo CE playlists, and Halo 2's in OptiMatch, each with its players (those in its games, the site's `playing`, and those searching it) when the site says them, else how many search it; a dedicated server's playlist in its lobby | playlists v2 (types, parties, guests, skill range, vetoes, game sets) |
| 9 | `stats` | Stats and carnage reports | live: Halo CE's reports; Halo 2's and Halo 3's say their title and carry their own carnage report on each line (their medals; Halo 2's best spree, head shots and time alive); each title keeps its own service record | per playlist records |
| 10 | `ratings` | Ranks and ratings | Halo 2's level rules in the game, the original's (`h2_level_rules.h`): levels 1 to 50 from a rating's thresholds, the matching table, a party's levels and search range, required levels; this copy's own level per playlist from the ratings service (`GET /v2/ratings/players/{account_id}`), shown in OPTIMATCH | the ratings service: ratings kept per playlist from matchmade games, other players' levels, the lobby's rank icons, Halo 3's skill and EXP |
| 11 | `bans` | Network-wide matchmaking bans, with reason texts | not yet (servers keep their own bans) | |
| 12 | `inbox` | Messages, clans in the menus, mutes on the profile, reviews as reports | messages: friend requests, game invites, party invites and clan recruits in one list with an unread count (Halo 2's MESSAGES on XBOX LIVE); text only. Clans (`delta_clans.h`): the roster with ranks, create, recruit, promote, demote, kick, hand over and leave (Halo 2's CLAN on XBOX LIVE), and the tag before a verified player's name in Halo 2's lobby | mutes on the profile, Halo 3's clan screens, clan playlists (no voice messages) |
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
| `halo2_core_stubs.c` | a native Halo 2 core (not wired) | each of its 94 XOnline and 11 XNet calls mapped to one service and how it answers |
| `halo3_core_stubs.c` | a native Halo 3 core (started, not wired) | its user, session, friends, Guide, voice, content and achievement calls, mapped the same way |

The stub tables are a plan for native cores, and nothing in the game calls
them yet: no native Halo 2 or Halo 3 core exists. Halo 2 and Halo 3 modes
run on the Halo 1 engine and reach the services through Project Ark's
adapters and the engine's own calls. The services' tests read the tables
to check that each row names a real service. They hold call names and the
answer each gets, nothing more: the services are our own, written against
what the games ask for.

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
nothing on a stock map, and older copies ignore it.

A custom map (a Workshop item's, or any map that isn't the title's own) is
checked in full: the host sends its Workshop item, its ModVersion and a
SHA-256 over the whole map file and the package's metadata, after the map's
name in the record (`delta_content_custom_check`; the layout is in
[registry.md](registry.md#project-ark-map-identity)). A joining copy is
told which differs: another item, another version ("This server has version
1.0.1 of Coldsnap. Yours is 1.0.0."), another copy, or a stock map of the
same name on one side. A game on a custom map whose host sends no custom
identity, an older build's, is never joined: "This server's custom map
can't be checked. The host needs a newer version of the game." An older
copy sees a custom map's identity as other files and stays out too.

Halo 2's Xbox and MCC files are let into one game on the maps measured to
play the same (`delta_content_other_set_playable`: the twelve the Xbox
shipped with and the eleven of its map packs). The game's messages then name tags by group and name, not
by index (`port/linux/game/halo2/h2_tag_map.c`), and the host sends a digest
of what its level plays by with its build stamp. A joiner whose digest
differs leaves with one line ("This server's map plays differently from
your files.").

Halo 3's Xbox 360 and MCC files join the same way, on seven of the eleven
maps on the 360's disc. Its digest also takes the level's placed objects in
the order the level makes them (messages name them by index), the weapons it
hands out and the globals' player movement and grenades. The objects Halo 3's
level makers number in the order they meet them are named on the wire by
their shape (their bounds, collision and graph), since that order differs
between the two sets. On The Pit, Sandtrap, Snowbound and Last Resort the
pieces themselves are made in another order, so those maps keep the
exact-files check.

## Online service providers

The services can come from another provider for the games it covers:
`network.service` in config.toml, `"delta"` (the default) or `"ogh_live"`.
`port/linux/include/network_service.h` holds the providers, the titles each
covers and the services each serves.

| Provider | `network.service` | Titles | Serves |
| --- | --- | --- | --- |
| Delta | `"delta"` | every title | every service |
| OGH.Live | `"ogh_live"` | Halo 2, Halo 3, ODST | nothing yet: its adapter isn't written |

- A title the chosen provider doesn't cover uses Delta. Halo 1 always does,
  so Halo 1's play with older releases and with Legacy never depends on it.
- A service the chosen provider doesn't serve is not available. Nothing is
  asked of any site for it, and the menus show their empty or off state.
  The game list says "OGH.Live isn't available yet."
- Only the services change hands: sign-in and the profile, presence, friends
  and invites, the game list, matchmaking, stats, title storage and
  messages. The game's own traffic between players is its title's protocol
  either way. Updates, crash reports, clips, the chat filter's names and
  Delta's signed tables stay ours.
- In the code, every request to Delta's site goes through one URL builder
  that knows each path's service (`network_service_of_path`), and the game
  list's thread runs each service only while it is served. Project Ark's
  menus get an empty backend, whose sign-in reads "cannot access the
  service".
- Network Settings shows ONLINE SERVICE with `debug.service_choice` on, or
  once something other than Delta is picked. It's hidden otherwise, because
  only Delta serves anything yet.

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

## Service status

A network may say how its services are doing, for people rather than
games: a page at `/status` and the same data at `GET /status.json`.
Chupathingy's network has both built, checked once a minute, and puts
them up with its new site.

```json
{"version": 1, "updated": 1798416000, "overall": "normal",
 "days": ["2026-12-26", "2026-12-27"],
 "groups": [{"name": "Matchmaking", "state": "up", "uptime": [null, 99.9],
             "services": [{"name": "Halo 2 matchmaking", "state": "up", "uptime": [null, 99.9]}]}],
 "outages": [{"service": "Halo 2 matchmaking", "group": "Matchmaking",
              "start": 1798400000, "end": 1798400300, "minutes": 5}],
 "maintenance": [{"what": "Server updates", "start": 1798480000, "end": 1798487200, "state": "upcoming"}],
 "imported": [{"day": "2026-12-26", "source": "analytics"}]}
```

- Times are Unix seconds. `days` holds up to 90 of the network's own
  calendar days (Chupathingy's are US Eastern), oldest first, and every
  `uptime` row has one number per day: the percent of that day's checked
  minutes the service was up, or `null` for a day with no data.
- `state` is `up`, `down`, `maintenance` or `not watched`. A group takes
  its worst service's state. `overall` is `down` if any group is down,
  `maintenance` if any group or window is, else `normal`.
- An outage's `end` is `null` while it lasts. A maintenance window is
  `upcoming`, `ongoing` or `done`.
- `imported` names days whose numbers came from records kept before the
  checks began, and where from (`analytics`: Chupathingy's game list and
  game reports, before 2026-12-27). Other days are from the checks.
- Names are public names only. A status file never carries a host name,
  an address, a port or anything else about where a service runs.
- `version` changes only if the shape does. Readers skip members they
  don't know. Chupathingy's is cached for 30 seconds.

## Appearance sync

Each title's look is kept on the Delta profile, so it comes back on any
device the profile signs in on (delta_services/delta_appearance.c, and
game/appearance_sync.c: Halo 1's color in every build, Halo 2 and Halo 3
with the Halo 2 mode).

- **On the device** it stays where it is: the profile's `titles.txt`
  (Halo 2's `appearance`, Halo 3's `model`, `armor`, `colors` and
  `emblem`), plus `synced <serial>` and `edited 1` per title. Halo 1's
  `color` is the profile's own armor color (an index, 0-17); `titles.txt`
  keeps the one last seen, so a color picked in Halo 1's screens counts as
  an edit. A random color isn't a look and doesn't go up.
- **On the site** one look per profile and title, with a serial:
  `POST /v1/game/appearance` with the copy's key or device token. `{}`
  reads every title's `{"title", "serial", "look"}`; `{"title",
  "base_serial", "look"}` saves one, taken only on the site's current
  serial (409 with the newer look otherwise, which wins).
- An edit is kept at once and goes up a few seconds later. Looks are read
  again every few minutes in the menus, and one that arrives while a menu
  is open shows there at once. No profile, no Delta profile or internet
  play off: nothing is sent, and the edits wait.
- Looks are public, like a gamercard (`/v1/profiles/<id>`'s `looks`).
- Nothing changes on any wire: in a match the host still decides, and
  Halo 1's Legacy wire and its other requests are as they were.

## Game files

The format nodes serve and the game reads (port/linux/src/game_files.c
checks it; delta_services/delta_config_files.c fetches and caches it on
the game list's thread). It follows the signed
legacy table: one signed document, checked against the network's keys,
a serial that only goes up.

Per title and language, a manifest, its signature and its files:

    GET /v1/files/<title>/<language>/manifest.json
    GET /v1/files/<title>/<language>/manifest.json.sig
    GET /v1/files/<title>/<language>/<name>

`<title>` is the title key (`halo1`, `halo2`, `halo3`); `<language>` a
two-letter code, `en` always present (a copy asks for its own and falls
back to `en`). The manifest:

```json
{"version": 1, "title": "halo2", "language": "en", "serial": 42,
 "files": [{"kind": "motd", "name": "motd.txt", "size": 812,
            "sha256": "<64 lowercase hex digits>"}]}
```

- **Signature.** `manifest.json.sig` is the legacy table's `.sig` format:
  the Ed25519 signature as 128 lowercase hexadecimal digits and a line
  feed. The signed message is `chupathingy-game-files 1\n` followed by the
  manifest's exact bytes (a prefix of its own, as playlist map sets have,
  so a signature for one kind of document is never taken for another).
  The keys are the legacy table's: primary and recovery.
- **Serial and epochs.** `serial` is a whole number that goes up with
  every change; a copy keeps the last manifest it verified and takes a new
  one only with a higher serial. Its top byte is the epoch, with the
  table's rule ([versioning.md](versioning.md#epochs)): each key signs
  epochs up to its own last one, the primary key's 0 and the recovery
  key's 255; a manifest past its key's last epoch is dropped whole.
- **Names.** Each kind has one name: `motd` is `motd.txt` (the message of
  the day, first line its title), `tips` is `tips.txt` (a tip a line),
  `network` is `network.json` (network settings), `playlists` is
  `playlists.json`, `playlist_descriptions` is
  `playlist_descriptions.json`, `game_sets` is `game_sets.json`,
  `ban_texts` is `ban_texts.json` (reason number to text). A kind a copy
  doesn't know is skipped. The JSON kinds' contents are below.
- **Text.** Every file and the manifest are UTF-8, lines ending in a line
  feed, no byte order mark.
- **Limits.** The manifest at most 16 KiB, at most 32 files, a file at
  most 256 KiB, a set (one title and language) at most 1 MiB in all.
  Anything past a limit is refused, not cut.
- **Checks.** The files themselves aren't signed: each is checked against
  its `size` and `sha256` in the verified manifest. Signatures and digests
  are checked over the bytes as fetched; nothing is parsed and written
  out again before it is checked.
- **Falling back.** A file missing or not matching, or no verified
  manifest at all: the copy uses the last verified files it has, else its
  built-in defaults. Nothing it can't verify is ever used.
- **The test channel.** Testers get a title's next set before everyone:
  a copy with `network.game_files_test` on asks first for

      GET /v2/files/<title>/<language>/manifest?channel=test
      GET /v2/files/<title>/<language>/manifest.sig?channel=test
      GET /v2/files/<title>/<language>/<name>?channel=test

  with its device token (`Authorization: Delta`). A node answers them
  only for a device whose profile has the testers' grant: 401 or 403 for
  any other, 404 when there is no test set; then the copy takes the main
  set, as everyone does. A test set is signed like any other and its
  manifest says `"channel": "test"` (in the signed bytes; a main set says
  no channel), so neither is ever taken for the other. Its serials are its
  own: each channel's set is measured against that channel's last, so a
  copy going back to the main set is never a rollback. A copy keeps each
  channel's set in its own cache.
- The per-player and per-machine standing files are not in the manifest:
  they need the player's sign-in and come with the bans service.

A node that doesn't serve these answers 501 at `/v1/files`, as above.

### The JSON kinds

Each JSON kind is an object with `"version": 1` and its own members
(port/linux/src/game_files_readers.h reads them). A file reads whole or
not at all: one that doesn't read (another version, a known value out of
its range, a name or text with a control character, an ID named twice,
past a limit) is as if it weren't there, and the copy keeps its built-in
values. A member a reader doesn't know is passed over. Text past ASCII is
written as UTF-8, never as `\u` escapes. IDs are 1 to 39 of `a-z`, `0-9`
and `_`, the playlists service's.

- **`network.json`**: network settings, the title's and a playlist's
  over them while it is played. Each value is a whole number in its
  setting's range; a setting a title doesn't have is passed over.

  ```json
  {"version": 1,
   "settings": {"events_positions": 2},
   "playlists": {"team_slayer": {"base_search_time": 120000}}}
  ```

  | Setting | Titles | Built in | Range | What reads it |
  | --- | --- | --- | --- | --- |
  | `events_positions` | Halo CE, Halo 2 | 2 | 0 to 60 | seconds between the events' position samples, when the player or the server's operator hasn't set `network.events_positions` |
  | `events_limit` | Halo CE, Halo 2 | 40000 | 64 to 200000 | the most events kept for a game, likewise for `network.events_limit` |
  | `extra_gather_time`, `base_search_time`, `extra_search_time` | Halo 2 | 60000, 240000, 60000 | 0 to 3600000 (ms) | Halo 2's search tuning, the original's values (`network_tuning_defaults.cpp`: `network_configuration_set_defaults`), for the searches to come |
  | `maximum_search_result_count` | Halo 2 | 150 | 1 to 1000 | likewise |
  | `initial_search_score`, `final_search_score` | Halo 2 | 200, 100 | 0 to 10000 | likewise |
  | `rewarded_level_gap`, `equal_level_bonus`, `level_bonus_baseline`, `exact_fit_bonus` | Halo 2 | 4, 100, 25, 50 | 0 to 100 (the gap), 0 to 10000 | likewise, with ranks |
  | `partial_results_wait_time`, `missing_player_wait_time` | Halo 2 | 5000, 10000 | 0 to 600000 (ms) | likewise |
  | `maximum_wait_bonus`, `party_team_bonus`, `rating_gap_penalty` | Halo 2 | 100, 100, 50 | 0 to 10000 | likewise |

- **`playlists.json`**: the playlists' names (1 to 47 bytes) and a line
  each (up to 255 bytes) in the set's language. FIND GAME and Halo 2's
  OptiMatch show the file's name over the site's; a playlist it doesn't
  name keeps the site's. At most 64.

  ```json
  {"version": 1,
   "playlists": [{"id": "team_slayer", "name": "Team Slayer", "description": "Four on four."}]}
  ```

- **`game_sets.json`**: what a playlist plays, by game set ID: each entry
  a map by its file name (no extension) and a game variant by name, with
  a weight from 1 to 1000 (1 when left out). Never a map's or a variant's
  bytes. At most 64 sets of 32 entries. Read for playlists v2.

  ```json
  {"version": 1,
   "game_sets": [{"id": "team_slayer",
                  "entries": [{"map": "lockout", "variant": "Team Slayer", "weight": 3}]}]}
  ```

- **`ban_texts.json`**: what a title shows when the network keeps a
  player out, by a ban's reason number (1 to 65535), up to 159 bytes each.
  At most 256. Read for the bans service.

  ```json
  {"version": 1, "texts": {"1": "Cheating.", "2": "Quitting games early."}}
  ```

Halo 3's readers (its network configuration, hoppers and descriptions) are
the Halo 3 port's, in these forms where they fit.

## On the wire

Everything here is additive. No new Delta Peer messages and no new
capability bits: the title rides in fields older readers already skip
(`title` on presence, invites and party go in the site's requests; the
closed bit on another title's advertised network version, which every
Halo build already reads as "not joinable"; and a Halo 2 or Halo 3 host's
title's number in a byte its LAN advertisement and its internet listing
left zero, which OpenCE's machines ignore). A list believes the title a
game says, and a game that says none is Halo 1's. A Halo CE request is byte
for byte what it was. Presence says `activity` with or without a game, and
Halo 3 adds its detail after it: `stage` (`lobby`, `searching`, `playing`),
a campaign's `difficulty` (`easy` .. `legendary`) and `"coop": true`, a
custom game's `game_type` (`slayer`, `ctf`, `oddball`, `koth`,
`juggernaut`, `infection`, `vip`, `territories`, `assault`), a Forge game's
`map` (the level's file name). Each is a key (`[a-z0-9_]`, at most 31),
never words a player typed.

The spec has these: [services.md](https://github.com/ChupathingyCE/delta-spec/blob/main/services.md)
and the registry's [titles](https://github.com/ChupathingyCE/delta-spec/blob/main/registry.md#titles).
This page adds where Chupathingy's code does each part.
