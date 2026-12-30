# Title results: Halo 2 and Halo 3

When a Halo 2 or Halo 3 game ends, its host sends the game's full results:
everything the original game sent to its stats services, so the site can
build any page from it later. The services keep all of it, including
fields that no page reads yet. Halo 1 sends none: its carnage report and
its events batch ([stats.md](stats.md)) and the Legacy wire are unchanged.

The document's versions are in the registry ([registry.md](registry.md#title-results)).

## What the originals sent

Read from the decompilations, and cited by file and function. No code was
copied. Halo 2: Kirk's halo2-decompiled (GPL-3.0 or later). Halo 3: Aaron's
halo-3 `source/` (MIT, amended), its game code only.

**Halo 2** sent three things:

- **Game results.** One record a game, sent by the host when the game ended
  (`src/packed_game_results.cpp` `packed_grs_write`, sent from
  `src/game_results_record_and_updates.cpp` `game_results_finish` by
  `src/online_storage.cpp` `online_result_upload_game_results`). It held:
  - the playlist (hopper), the round's ID, the variant's rules and limits,
    the map, and the start and end times;
  - each of 16 players: their identity, name, appearance, clan, team,
    levels and rating, place and score;
  - each team: its place and score;
  - each player's 45 statistics, 32 medal slots (24 used), and 45 damage
    categories of 7 counts each (kills, deaths, betrayals, suicides, shots
    fired, shots hit, headshots): the per-weapon stats;
  - who killed whom (16 by 16), and each team's 45 statistics;
  - up to 1000 events: kills with the killer's and the victim's positions
    and the weapon, a sample of each objective holder's position about
    once a second, and flag captures, each with its time;
  - the host console's controller settings and its 16 machines, with their
    hardware addresses.
- **Ratings.** An Xbox Live arbitration report from every machine
  (`src/online_session_and_ratings.cpp` `online_round_build_statistics`).
  For each player and playlist it held their rating, level, highest level,
  and games played, completed and won.
- **Campaign completion.** Sent at the end of each campaign level
  (`src/campaign_level_completion.cpp` `campaign_advance_to_next_map`).

**Halo 3** sent:

- **Game results.** The host's multiplayer game result
  (`game/game_lsp_statistics.cpp` `game_lsp_submit_multiplayer_result`).
  It has the same parts as Halo 2's:
  - 51 statistics, 58 medal slots (55 used), 49 achievement flags, and 61
    damage reporting types of 5 counts each;
  - who killed whom;
  - up to 1000 events: kills with both positions, and objective carriers
    (`game/game_results.cpp` `game_results_insert_kill_event`,
    `game_results_insert_carry_event`);
  - TrueSkill and experience points to Xbox Live
    (`networking/logic/network_leaderboard.cpp`
    `network_leaderboard_write_stats`);
  - a campaign result, and a matchmaking quality report.

The full field list, with every statistic's and medal's index, is in the
inventory below each table.

## Who sends, and when

- **Who:** the host of a Halo 2 or Halo 3 game: our dedicated servers,
  matchmaking pool servers, or a player who hosts. It needs
  `network.report_hosted_games` on. The services take it from a server
  with a token (`network.events_token`) or from a game they list.
- **When:** once, a few seconds after the game ends. It is sent again
  later if there is no answer, like an events batch.
- **Not sent:** a co-op game, or a game that stops before its end.
- **Bots:** a game with bots in it is sent and marked (`game.bots`, each
  player's `bot`). The boards leave such games out.

It is collected on the host only, like the originals' results. Code:

- `port/linux/game/halo2/title_results_game.c` collects it. Halo 1's
  events code (`game_events.c`) calls it at each blow, shot and death, and
  each frame.
- `title_results.c` writes the document.
- `port/linux/src/event_upload.c` (`event_upload_submit_title_results`)
  sends it.

## The upload

`POST <network.browser_url>/v1/title_results`, sent as JSON, gzipped
(`Content-Type: application/json`, `Content-Encoding: gzip`).

**Who may send:**

- a trusted server, with its events token in
  `Authorization: Bearer <token>`;
- any other host, from the address that lists the game. Its `game.invite`
  says which game.

**Answers:**

- `200 {"ok", "result", "duplicate"}`. The same document sent again is a
  duplicate.
- `400`: a bad field (named).
- `401`: a wrong token.
- `403`: not a game this address lists.
- `409`: a different document of a game already kept.
- `413`: too large (1 MB sent, 4 MB of JSON).
- `415`: not JSON.
- `422`: co-op.
- `429`: too many (one each 10 seconds, 120 an hour, per server).

**Caps:** 128 players, nesting 12 deep, 1024 characters a string, 1024
keys an object, finite numbers only.

**Storage:** the services keep the document whole, with every field they
don't know too. They keep one stored document for each game and one for
each player. The basics get columns of their own for lookups: the title,
map, game type, times and bots, and each player's name, team, score,
kills, deaths, assists, betrayals and suicides. The game is linked to its
carnage report when one came.

## The document (version 1)

```
{"version": 1, "title": "halo2" | "halo3",
 "server": {"name", "build", "platform"},
 "game": {"id" (32 hex, random), "invite"?, "map", "scenario" (tag path),
          "gametype", "playlist"?, "engine", "teams" (0 or 1), "bots",
          "started", "ended" (unix), "end_reason": score|time|other,
          "variant": {setting: value}},
 "teams": [{"team", "place", "score", "kills", "deaths", "assists",
            "betrayals", "suicides"}],
 "machines": [{"machine", "host", "initial_host", "connected", "bot"}],
 "players": [{"slot", "name", "team", "bot", "quit", "machine",
              "home"? (Halo 3), "color"?,
              "place", "score", "kills", "deaths", "assists", "betrayals",
              "suicides", "joined", "left" (seconds since the start; -1
              still in),
              "statistics": {name: count},
              "medals": {key: count},
              "medal_slots"?: {name: count} (Halo 3),
              "weapons": [{"weapon" (tag folder), "kills", "deaths",
                           "betrayals", "suicides", "headshots",
                           "shots_fired", "shots_hit",
                           "damage_type"? (Halo 3)}],
              "versus": {"killed": [by slot], "killed_by": [by slot]}}],
 "weapons": [tag folder, ...],
 "events": [{"t", "kind": "kill", "killer", "victim" (slots, -1 none),
             "weapon" (index into weapons, -1 unknown), "killer_pos"?,
             "victim_pos"?, "headshot"?, "betrayal"?, "suicide"?}
          | {"t", "kind": "holder" | "flag_score", "player",
             "objective": flag|bomb|ball|hill|vip|juggernaut, "pos"}],
 "positions"?: [[t, slot, x, y, z]] (Halo 2, Halo 3),
 "limits": {"events" (4000), "dropped", "positions"? (16000),
            "positions_seconds"?, "positions_dropped"?}}
```

`t` is seconds since the game started. Positions are world units
`[x, y, z]`. Players are their slots in `players`, in the order they joined.
A kill with `killer` -1 is a death no player caused (a fall, a kill volume);
`suicide` is a player's own kill.
Past 4000 events, the rest are dropped and counted. Unlike the originals'
1000-entry ring, nothing is overwritten. `positions` has a room of its own,
so samples never push out an event.

### Each copy's own result

The originals settled a game with a report from every machine, not the
host's alone (Halo 2's Xbox Live arbitration report,
`src/online_session_and_ratings.cpp` `online_round_build_statistics`). Ours
is each copy's own result: the scoreboard as that copy saw it, its own
players marked, for the services to check against the host's document.

```
{"version": 1, "kind": "own", "title": "halo2" | "halo3",
 "game": {"invite"?, "map", "gametype", "playlist"?, "teams", "ended"},
 "reporter": {"slots": [this copy's players' slots]},
 "teams": [{"team", "place", "score"}],
 "players": [{"slot", "name", "team", "bot", "quit", "place", "score",
              "kills", "deaths", "assists", "betrayals", "suicides"}]}
```

Slots and names are the host's document's. No statistics, events, machines
or anything about a player's machine. Written by `title_results.c`
(`title_results_own_json`); each copy sends it signed by its device token
(`Authorization: Delta`), the route coming with the services' agreement
check. Not sent yet.

### Halo 2's statistics, by the original's names

Each player's `statistics` uses Halo 2's own names, in `snake_case`. The
original's index is in parentheses (`src/game_results_record_and_updates.cpp`,
the statistic table).

| Key | Original | How it's known here |
| --- | --- | --- |
| `games_played` | (0) | 1 for every player in the game |
| `games_quit` | (1) | the player left before the end |
| `games_completed` | (3) | in the game at its end |
| `games_won` | (4) | first place, and not everyone tied |
| `games_tied` | (5) | first place, shared |
| `kills`, `assists`, `deaths`, `betrayals`, `suicides` | (7-11) | the game's own counts |
| `most_kills_in_a_row` | (12) | the longest spree (Halo 2's medal record's, if longer) |
| `seconds_alive` | (13) | counted each tick alive |
| `ctf_flag_scores`, `ctf_flag_grabs`, `ctf_flag_returns` | (14, 15, 17) | CTF's statistics |
| `ctf_flag_carrier_kills` | (16) | the Flag Carrier Kill medals |
| `ctf_bomb_plants`, `ctf_bomb_carrier_kills` | (19, 20) | Assault's medals |
| `oddball_time_with_ball`, `oddball_ball_carrier_kills`, `oddball_kills_as_carrier` | (23, 26, 25) | Oddball's statistics |
| `king_kills_on_hill`, `king_kills_from_hill` | (28, 27) | the original's King slots hold these kills, not times |
| `king_time_on_hill` | (none) | this engine's time on the hill, added |
| `juggernaut_kills`, `juggernaut_kills_as_juggernaut`, `juggernaut_total_control_time` | (38-40) | Juggernaut: Oddball's engine with its juggernaut ball type |
| `head_shots` | (damage category headshots, summed) | Halo 2's medal record |
| `shots_fired`, `shots_hit` | (damage categories, summed) | the game's own counts |
| `race_laps`, `race_best_lap_time` | (none) | this engine's Race, added |

Times are whole seconds, as the original's were.

These are not sent:

- **Never written by the original:** `games_disconnected` (2), and the
  unused slots (24, 29-37, 41-42).
- **Not counted by this engine yet:** `rounds_won` (6), `ctf_bomb_scores`,
  `ctf_bomb_grabs` and `ctf_bomb_returns` (18, 21, 22), and
  `territories_taken` / `territories_lost` (43, 44, except on King).

### Halo 2's medals

Halo 2's 24 medals use the carnage report's keys (`multiple_kill_2` ...
`bomb_defused`, `h2_medals_protocol.h`), in the original's order
(`include/game_results_queries.h` `e_game_medal`). Two medals are always 0,
as in the original: `killed_vehicle` (10) and `bomb_defused` (23).

### Our extra medals in Halo 2's spare slots

Halo 2's record has 32 medal slots, and the last eight (78 to 85 in the
statistic table, `unused1` to `unused8`) are never written by the original.
Our own extra medals use them, so they go in the same `medals` map with no
new format. They are counted on the host for the report only. Halo 2's HUD
and its postgame report never show them.

| Key | Slot | Earned by |
| --- | --- | --- |
| `killjoy` | 78 (`unused1`) | killing an enemy on a spree of 5 or more (Halo 2's own "spree ended" moment) |
| `kill_from_the_grave` | 79 (`unused2`) | a kill made while the killer is dead |

Slots 80 to 85 are free. A service that doesn't know a key leaves it out.

### Weapons

The original kept its 45 damage categories (`src/game_results_recording.cpp`
`game_results_category_from_damage_type`). This document keys them by the
weapon's tag folder instead, the way Halo 1's events name weapons. It
gives the same seven counts.

A Halo 2 or Halo 3 level names its tags flat, and its weapon's damage
after the weapon: `h2\weapons\smg bullet damage` and `h2\weapons\smg
melee` count for `h2\weapons\smg`. Damage of no weapon (a fall, a kill
volume) is `globals`.

### Halo 2's events and positions

The original kept three kinds of event in its game results, each with the
time and where it happened (`src/game_results_recording.cpp`):

- **A kill** (`game_results_record_kill`, from
  `src/multiplayer_score_tracking.cpp` `game_engine_score_unit_death`): the
  killer, the victim, both positions and the damage category. Only an
  enemy's kill was kept, and only when both positions were known.
- **An objective holder** (`game_results_record_objective_holder`): a
  flag's or the bomb's carrier, the ball's, or a player on the hill, with
  their position, at most once a second across all players.
- **A flag score** (`game_results_record_flag_score`): the scorer's
  position and the flag.

A position was the player's unit's, or their dead body's
(`src/game_results_record_and_updates.cpp` `player_get_body_position`).
This document sends the same events, and the deaths the original left
out too (betrayals, suicides, falls), with whatever positions are known.

The original sent no position samples. For heatmaps, a Halo 2 game also
sends `positions`, as Halo 3's below: each living player's position every
`network.events_positions` seconds, Halo 1's rows, with the same 16000-row
room and the same thinning.

### What the originals sent that this does not

- **Hardware addresses of the machines.** Never sent: no hardware ID leaves
  a copy ([stats.md](stats.md#players)).
- **XUIDs.** A player's profile is confirmed by their own copy's claim
  (`/v1/claim`), never by the host's word.
- **Clan, levels and rating.** The services keep these
  (clans, matchmaking), not the host.
- **Appearance.** Delta's appearance sync has it. The document carries the
  armor color.
- **The host's controller settings.** They describe the host console, not
  the game.
- **Ratings and Live leaderboards.** The services work them out from these
  results.
- **Campaign results.** Co-op and campaign games are never recorded
  ([stats.md](stats.md#who-records)).

### Halo 3

A Halo 3 game sends the same document, with:

- the game, variant, teams and machines;
- every player's counts, weapons and versus;
- kill events with positions;
- Halo 3's medals by the map's names (`h3_medals.c`);
- Halo 3's statistics by the original's names, its medals by the original's
  slots, each weapon's damage reporting type, and its carriers as holder
  events (`h3_results.c`, filled by the Halo 3 game types).

#### Halo 3's statistics, by the original's names

Each player's `statistics` uses Halo 3's own names, in `snake_case`. The
original's index is in parentheses (`game/game_results.cpp`, the statistic
table; its writers are the game engines' calls to
`game_results_statistic_increment`). Each is sent in the game types it
belongs to. Times are whole seconds.

| Key | Original | How it's known here |
| --- | --- | --- |
| `games_played`, `games_completed`, `games_won` | (0-2) | as Halo 2's |
| `rounds_completed` | (4) | each round's end, for every player in the game; the game's end is its last round's |
| `rounds_won` | (5) | the round's winners: a team game's side with the most points that round, else the player with the most; nobody on a tie |
| `in_round_score`, `in_game_total_score` | (6, 7) | the last round's points; the game's |
| `kills`, `assists`, `deaths`, `betrayals`, `suicides`, `most_kills_in_a_row`, `seconds_alive` | (8-14) | as Halo 2's |
| `ctf_flag_scores`, `ctf_flag_grabs`, `ctf_flag_returns` | (15, 16, 18) | CTF's statistics |
| `ctf_flag_carrier_kills` | (17) | a kill of a player holding a flag |
| `assault_bomb_arms`, `assault_bomb_grabs`, `assault_bomb_detonations` | (19, 20, 22) | Assault's bomb planted, picked up, gone off; sent once Halo 3 levels play Assault (today this engine plays Halo 3's Assault as CTF, so its game sends CTF's keys) |
| `oddball_time_with_ball` | (23) | Oddball's statistic |
| `oddball_kills_as_carrier`, `oddball_ball_carrier_kills` | (25, 26) | a kill made carrying the ball; a kill of its carrier |
| `king_time_on_hill` | (29) | the seconds on the hill; the original keeps them in its slot 29, "king-unused" |
| `king_total_control_time` | (30) | the seconds on a hill no other side is on; the original keeps them in its slot 30 |
| `king_kills_on_hill`, `king_kills_from_hill` | (28, 27) | as Halo 2's: the original's slots 28 and 27 hold these kills, not times |
| `vip_takedowns`, `vip_kills_as_vip` | (34, 35) | a kill of the other team's VIP; any kill made as the VIP |
| `vip_guard_time`, `vip_time_as_vip` | (36, 37) | the seconds near a teammate's living VIP (a stand-in radius of 5 world units: the variant's influence radius is not read); the seconds alive as the VIP |
| `vip_lives_as_vip` | (38) | a body spawned as the VIP |
| `juggernaut_kills`, `juggernaut_kills_as_juggernaut` | (39, 40) | as Halo 2's |
| `juggernaut_total_control_time` | (41) | the seconds as the juggernaut |
| `territories_owned` | (44) | the territories the player's side holds at the end (the original keeps it for teams only) |
| `territories_captures`, `territories_ousts`, `territories_time_in_territory` | (45-47) | a territory taken; a kill of a player inside a territory the killer's side holds; the seconds inside a territory |
| `infection_zombie_kills`, `infection_infections`, `infection_time_as_human` | (48-50) | a human's kill of a zombie; a zombie's kill of a human; the seconds a human while a round's sides are set |

These are not sent:

- **Never written by the original:** `games_tied` (3; the Halo 2 key is
  still sent), and the unused slots (24, 31-33, 42-43).
- **Not in this engine's Assault:** `assault_bomb_disarms` (21): it has no
  disarming. On Halo 3's Assault the CTF keys are not sent, and on Halo 3's
  Territories King's `king_time_on_hill` is not.

#### Halo 3's medal slots

Each player's `medal_slots` counts the original's 58 medal slots by their
names (`game/game_results.cpp`, the medal table, in `snake_case` without
its `medeal-`): `extermination`, `perfection`, `multiple_kill_2` ...
`multiple_kill_10`, `5_kills_in_a_row` ... `30_kills_in_a_row`, and so on to
`infection_survive`. The original counts a medal under its time message's
number (`game/game_engine_util.cpp` `game_engine_handle_time_messages`),
which is the number of the flavor event in the map's event lists; each
flavor event `h3_medals.c` raises is counted under it. A kill made by the
ball's carrier counts as Oddball's medal (`oddball_carrier_kill_player`),
and a kill of the bomb's carrier as Assault's (`assault_player_kill_carrier`),
not as the flag's; a kill of the ball's carrier and one made by the bomb's
carrier count no medal, as in the original. Only slots above 0
are sent, and the member is left out when none is.

#### Halo 3's damage reporting types

A Halo 3 game's `weapons[]` entry has `"damage_type"`: the
`e_damage_reporting_type` (0-60, `objects/damage_reporting_types.h`) of the
weapon's tag, or of the projectile's of that name, read from the player's
map. It is left out when the tag has none.

#### Halo 3's holder events

Halo 3's carriers are sampled as Halo 2's holders, but at most one every
2 seconds across all players, as the original took its carry events
(`game/game_results.cpp` `game_results_insert_carry_event`, called by the
CTF, Assault, Oddball and King engines): the flag's (`flag`), Assault's
bomb's (`bomb`), the ball's and the hill's, and two the original did not
keep, the VIP (`vip`) and the juggernaut (`juggernaut`). A flag scored is a
`flag_score` event with the scorer's position, as the original's score
event (`game/game_engine_ctf.cpp` `game_engine_ctf_insert_score_event`).

#### Halo 3's home networks

A Halo 3 player's `home` is the domain of the network that vouches for
them (`"chupathingy.org"`): the one whose root key signed the issuer
certificate (CISS) of the card the host checked for them at the join
(Delta Peer's verified names, [peer.md](peer.md#verified-names);
[federation.md](federation.md)). With their account it names them across
networks, and a mixed game's results can go to each player's home network.
A player with no checked card (a bot, a guest without a certificate, an
older build, a game not played over Delta Peer) has no `home`: the host's
word is never taken for it.

#### Halo 3's positions

For heatmaps, `positions` holds each living player's position every
`network.events_positions` seconds (2; 0 for none), the rows Halo 1's events
batch has ([stats.md](stats.md#the-batch)): `[t, slot, x, y, z]`. Each
player's first sample comes up to a second after they are first seen
alive, so the players' samples spread out; a dead player has none. Past
16000 rows, every other one of each player's is dropped and the interval
doubles, so a long game stays covered from its start to its end;
`limits.positions_seconds` is the interval at the end and
`limits.positions_dropped` counts the rows dropped. The member is left out
when there is no row.

The original sent no such samples. Its heatmaps came from the events it
kept in its game result (`game/game_results.cpp`): kills with the killer's
and the victim's positions (`game_results_insert_kill_event`), and an
objective carrier's position with its carry type, CTF, Assault, Oddball or
King, at most one every 2 seconds across all players
(`game_results_insert_carry_event`). This document sends those as its kill
and holder events.
