# The combat log

A dedicated server writes what happens in each fight to `combat.log` in
its logs folder (`logs/` in the data folder, or `HALO_LOG_ROOT`): who
joined and left, each kill, each player's minute, each machine's hit
reports and what the server refused of them, and each game's scoreboard.
It is a private file for the people who run the server. It shows how a
player plays, so a report of a cheat can be checked against what the
server saw.

The log only watches. It never changes the game: the same game plays the
same with it on or off. It is on by default; `combat_log = false` in
`admin/settings.toml` (or `HALO_DEDICATED_COMBAT_LOG=false`) turns it off.

## What it records, and for how long

Each line names the players in it: their slot, name, machine, team, the
kind of client (`delta`, `legacy`, `custom_edition` or `bot`), their
hardware ID (`hwid`), and their internet address without the port. The
address and hardware ID are there to tell one person's names apart and to
link a new name to an old one, and so a report of abuse to a network can
name the address.

- The files are made readable by the server's user only (mode 0600). On
  Windows a file has its folder's access: keep the logs folder to the
  server's account.
- Each day's file is kept for 90 days, then removed:
  `combat_log_days` sets the days (0 keeps them for ever).
- Nothing in it is shown anywhere: not in the game, the chat, the control
  panel, the game list or the site. Don't paste its addresses into a public
  post, issue or chat.

Where the server's other files ([settings.md](settings.md#the-files-it-writes))
keep an address, they keep a keyed hash of it. The combat log keeps it as
it is, so keep the logs folder private, out of public backups.

## The files

`combat.log` holds the current day's lines (UTC). When a day ends, the
file is renamed to `combat-YYYY-MM-DD.log` and a new one begins. A day
whose file passes 32 MB goes on in `combat-YYYY-MM-DD.1.log`,
`combat-YYYY-MM-DD.2.log` and so on (up to 64 files a day; past that, the
day's further lines are dropped). A file left from before a restart is renamed by
the day it was last written.

Each line is one JSON object, written as it happens (`jq` reads them:
`jq -c 'select(.event == "kill")' logs/combat-*.log logs/combat.log`).
New keys may be added to a line; none is renamed or removed.

## The lines

Every line begins with:

| Key | What it is |
| --- | --- |
| `event` | `game`, `join`, `rename`, `leave`, `kill`, `minute`, `reports`, `no_sight`, `refused`, `evidence` or `score` |
| `time` | UTC, to the second (`2026-12-18T21:04:55Z`) |
| `game` | The game's number since the server started |
| `tick` | The game's tick (30 a second) |

A player is an object, or `null` for none:

```json
{"slot": 3, "id": "6763a1f0-12", "name": "Sarge", "machine": 4, "team": 0,
 "client": "delta", "hwid": "9f2c...", "address": "198.51.100.7"}
```

`id` is the player's for this run of the server: given at their join, the
same in every line and every game until their machine leaves (or its
address or hardware ID changes, or it is gone five minutes). Follow a
player by it across renames. `slot` is `null` for a player in no game at
the time. `hwid` and `address` are `null` when the server doesn't know
them (a bot, a Legacy game that tells no hardware ID).

### game

A game began: `map`, `game_type`.

### join, rename, leave

A machine's player was first seen (`join`: in the game when it starts, or
the moment they join a game in progress), changed their name (`rename`,
with `old_name`), or left a game in progress (`leave`, with their hit
reports' totals, as in `reports`).

### kill

A player died. Times are seconds; distances are world units (about 3 feet,
or 0.9 m, each).

| Key | What it is |
| --- | --- |
| `killer`, `victim` | The players (`killer` is `null` for a fall, the world, or a suicide) |
| `weapon` | The weapon the killer held, by its tag (`weapons\pistol\pistol`), or `null` |
| `damage` | The killing blow's damage tag |
| `kind` | `bullet`, `projectile`, `melee`, `grenade`, `explosion`, `vehicle`, `fall` or `other` |
| `area` | The blow was an area's (an explosion's): `true` or `false` |
| `headshot` | The killing blow was a headshot |
| `reported` | The killing blow was the killer's client's own report of its hit (Delta), not a shot the server simulated |
| `distance` | From the killer to the victim at the killing blow |
| `time_to_kill` | From the killer's first hit on the victim to the kill |
| `since_first_shot` | From the first shot of the killer's run of fire that led to the kill |
| `shots`, `hits`, `headshots` | The killer's shots (trigger pulls) in that run, and the hits and headshots on the victim |
| `damage_dealt` | The killer's damage to the victim in that life, in the game's damage points (a Cyborg's shield and body are 75 each) |
| `weapon_rate` | The weapon's fastest rate of fire, shots a second, from its tag |
| `least_time` | The least time the weapon needs to fire as many shots as the kill took (`null` when unknown) |
| `aim` | `largest_turn`: the killer's biggest turn in one tick in the last 5 ticks before the kill (degrees); `turn`: their total turn over those ticks; `error`: the angle between their aim and the victim at the kill |
| `friendly`, `suicide` | A teammate's kill; the victim's own |

A missing value is `null`.

### minute

Each player who did anything in the last minute:

| Key | What it is |
| --- | --- |
| `player` | The player |
| `kills`, `deaths` | In that minute |
| `shots`, `projectiles` | Trigger pulls, and the projectiles they fired (a shotgun's pellets) |
| `hits`, `accuracy` | Hits on players, and hits per projectile |
| `headshot_kills`, `headshot_ratio` | Kills by headshot, and their share of the kills |
| `time_to_kill` | The average `time_to_kill` of the kills |
| `fire_rate` | The player's fastest second of fire against the weapon's rate (1.0 is the weapon's own rate) |
| `fire_rate_weapon` | The weapon of that second |

### reports

The hit reports a machine's game sent (a client's word for its own hits,
which the server checks and then deals), for each player each minute
(`span`: `minute`) and for the game at its end (`game`):

| Key | What it is |
| --- | --- |
| `reports`, `accepted`, `refused` | The reports, and those taken and refused |
| `reasons` | The refused, by the check that refused them: `player`, `target`, `numbers`, `stamp`, `weapon` (damage the player could not deal), `shape`, `scale`, `origin`, `grenade`, `rate` (more than the weapon fires), `melee`, `collision`, `reach`, `target_position`, `line_of_sight` |
| `hits`, `headshots`, `headshot_share` | Reported hits dealt to players, and the headshots of them |
| `no_sight_taken`, `no_sight_refused` | Reports with no line of sight to the target: taken (the check only logs, by default) and refused |

### no_sight

A reported hit with no line of sight from the shooter to the target, at
most a line a second a player: `player`, `machine`, `target`, `damage`,
`distance`, `verdict` (`taken` or `refused`) and `more` (those since the
last line).

### evidence

What the server refused of a machine in a game, by kind (the
[evidence](moderation.md#evidence) `sv_evidence` shows, and
`line_of_sight_taken`: hits taken with no line of sight), at the game's
end and when the machine leaves: `machine`, `player`, `why` (`game_end` or
`leave`), `counts`, `total`.

### score

The scoreboard at each game's end, a line for each player in the game
then, the bots too: `map`, `game_type`, `player`, `kills`, `deaths`,
`assists`, `betrayals`, `suicides`.

### refused

The server refused hits a client reported, or other messages from it
(the [evidence](moderation.md#evidence) the server already counts), at most
once a second for a machine: `machine`, `player` (its first player),
`kind` (what was refused) and `count` (how many since the last line).

## Settings

Set in `admin/settings.toml` or by `sv_set` (each takes effect at once),
or in the environment (which wins):

| Setting | Variable | Default |
| --- | --- | --- |
| `combat_log` | `HALO_DEDICATED_COMBAT_LOG` | `true` |
| `combat_log_days` | `HALO_DEDICATED_COMBAT_LOG_DAYS` | `90` (0 to 3650; 0: kept for ever) |

## Its cost

The log keeps a few small rings a player (about 3 KB each) and writes a
line a kill and a line a player a minute. In a 16-player game it costs
the server well under a percent of a tick.
