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

Most of the server's other files ([settings.md](settings.md#the-files-it-writes))
keep a keyed hash of an address. The combat log keeps it as it is, and so
does `join_history.txt` when `join_history` is on, so keep the logs folder
and that file private, out of public backups.

## The files

`combat.log` holds the current day's lines (UTC). When a day ends, the
file is renamed to `combat-YYYY-MM-DD.log` and a new one begins. A day
whose file passes 32 MB goes on in `combat-YYYY-MM-DD.1.log`,
`combat-YYYY-MM-DD.2.log` and so on (up to 64 files a day; past that, the
day's further lines are dropped). A file left from before a restart is renamed by
the day it was last written.

Each line is one JSON object, written as it happens (`jq` reads them:
`jq -c 'select(.event == "suspect")' logs/combat-*.log logs/combat.log`).
New keys may be added to a line; none is renamed or removed.

## The lines

Every line begins with:

| Key | What it is |
| --- | --- |
| `event` | `game`, `join`, `rename`, `leave`, `kill`, `minute`, `reports`, `no_sight`, `refused`, `evidence`, `score` or `suspect` |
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

### suspect

A [flag](#flags) fired: `rule`, `player`, `evidence` (what the server saw,
in words), `more` (the times the rule fired again for the player since the
last line: a rule writes a line at most once every 10 seconds a player),
and `action` (`none`, `kick` or `ban`).

## Flags

The server looks for play that no weapon could make, and writes a
`suspect` line when it sees some. It writes the same to `cheaters.txt`,
marked `suspect (rule, not dropped)`. A flag does nothing more unless you
give its rule an action. Bots are never flagged.

The flags are on by default, and every action is `0` (none). Each rule's
threshold is a setting; `0` turns the rule off. `combat_flags = false`
turns all of them off.

| Rule | Setting | Default | It fires when |
| --- | --- | --- | --- |
| `fire_rate` | `flag_fire_rate` | `150` | A player pulls a trigger faster than the weapon's rate allows, this percent of it, in one second (at least 3 pulls); or hits players with more projectiles than they fired (one projectile's hits on a vehicle's riders count once) |
| `damage` | `flag_damage` | `300` | One hit does more than this percent of the most the damage's tag says it can do in one hit (a headshot that kills outright is never counted; a fair 16-bot game showed hits of up to twice the tag's figure) |
| `no_shots` | `flag_no_shots` | `true` | A bullet or projectile hits with no shot from the player in the 3 seconds before |
| `distance` | `flag_distance` | `125` | A kill comes from past this percent of the projectile's range (2 units allowed) |
| `fast_kills` | `flag_fast_kills` | `50` | A kill is faster than this percent of the `least_time` the weapon needs for it, `flag_fast_kills_count` times (`3`) in `flag_fast_kills_minutes` (`5`) |
| `aim_snap` | `flag_aim_snap` | `90` | A headshot kill comes just after the aim turned this many degrees in one tick, onto the victim |
| `headshot_share` | `flag_headshot_share`, `flag_headshot_share_hits` | `80`, `20` | More than this percent of a machine's reported hits in a minute are headshots, over at least that many hits |
| `refused_share` | `flag_refused_share` | `30` | More than this percent of a machine's hit reports in 20 seconds are refused (at least 10 reports) |
| `no_sight` | `flag_no_sight` | `30` | A reported hit with no line of sight comes from farther than this many world units |
| `kills_per_minute` | `flag_kills_per_minute` | `15` | A player makes more kills than this in a minute |

Each rule's action is `flag_<rule>_action`: `0` nothing, `1` kick, `2`
ban. A ban goes through the server's own bans (`sv_ban`, with the
player's hardware ID) for `flag_ban_minutes` minutes (`0`, the default:
for good). An action is recorded in `control_audit.log` as the
`combat flags`.

A rule's threshold leaves room for lag, a lost packet and the game's own
rounding. A flag is evidence to look at, not proof: read the player's
`kill` and `minute` lines around it before acting on it.

## Stricter checks of hit reports

A Legacy or Chupathingy client tells the server what its player hit, and
the server checks each report before it deals the damage (the `refused`
reasons in the `reports` line). These settings make the checks stricter.
Each is off by default, so the server checks reports as it always has.
Turn them on after a trial on your own server, and watch the refusals in
`combat.log`. Nothing about them changes what goes over the network.

| Setting | Off | On, it |
| --- | --- | --- |
| `hit_region_check` | `false` | Checks a headshot (or a hit on any part that takes more damage than the body) against the server's own copy of the target, along the shot's line through the impact. A report that says head where the impact was the chest becomes a body shot. Other hits keep the part the client reports |
| `hit_shot_check` | `false` | Refuses a shot's hit (not a grenade's, an explosion's, a melee blow's or a vehicle's) unless the server saw that player fire a shot for it: each projectile pays for two hits, and one impact's damage to a vehicle and its riders counts once. A hit that comes before its shot waits a third of a second for it (refused `shot`) |
| `hit_report_rate_percent` | `200` | Lets a player's hits come at this percent of their weapon's fastest rate of fire, 100 to 400 (refused `rate`) |
| `hit_report_burst_ms` | `3000` | Lets that many milliseconds of fire come in one burst, 250 to 3000 |
| `hit_aim_cone` | `0` | Refuses a shot's hit whose impact is more than this many degrees off where the server had the player aiming since the shot, 1 to 90 (1.5 world units always allowed). Grenades, homing and lobbed projectiles are not checked (refused `aim`). Nor is any hit in a Halo 3 game: the server fires the shot at the client's impact itself, as Halo 3's host does |
| `hit_explosion_check` | `false` | Refuses an explosion's hit unless it went off on the path of a projectile (a rocket, a grenade) the server had of that player's, or within two ticks of flight of where the player was firing from (refused `explosion`) |
| `hit_melee_check` | `false` | Judges a melee blow from behind (an instant kill) from where the server has the striker, not where the client says they were |

The server writes a line in `debug.txt` when it puts a hit's part or a
melee blow right, or refuses a hit no shot paid for, and a count every 30
seconds.

With every check on or off, one impact's damage to a vehicle and its
riders pays the hit rate once, and the same impact reported again on an
object it already hit is refused (`rate`).

In fair 16-bot test games with every check on, `hit_aim_cone = 20` and
`hit_report_rate_percent = 150` refused no hits, with `hit_report_burst_ms
= 2000` in free-for-all and `3000` in games with tanks. A rate of `100`
with a one-second burst refused some fair hits. Together the checks cost
the server under 10 microseconds a tick.

## Settings

Set in `admin/settings.toml` or by `sv_set` (each takes effect at once),
or in the environment (which wins):

| Setting | Variable | Default |
| --- | --- | --- |
| `combat_log` | `HALO_DEDICATED_COMBAT_LOG` | `true` |
| `combat_log_days` | `HALO_DEDICATED_COMBAT_LOG_DAYS` | `90` (0 to 3650; 0: kept for ever) |
| `combat_flags` | `HALO_DEDICATED_COMBAT_FLAGS` | `true` |
| `flag_fire_rate`, `flag_damage`, `flag_distance` | `HALO_DEDICATED_FLAG_FIRE_RATE`, `_DAMAGE`, `_DISTANCE` | `150`, `300`, `125` (percent, 0 to 1000) |
| `flag_no_shots` | `HALO_DEDICATED_FLAG_NO_SHOTS` | `true` |
| `flag_fast_kills`, `flag_fast_kills_count`, `flag_fast_kills_minutes` | `HALO_DEDICATED_FLAG_FAST_KILLS`, `_COUNT`, `_MINUTES` | `50` (percent, 0 to 100), `3` (1 to 32), `5` (minutes, 1 to 60) |
| `flag_aim_snap` | `HALO_DEDICATED_FLAG_AIM_SNAP` | `90` (degrees, 0 to 180) |
| `flag_headshot_share`, `flag_headshot_share_hits` | `HALO_DEDICATED_FLAG_HEADSHOT_SHARE`, `_HITS` | `80` (percent, 0 to 100), `20` (1 to 1000) |
| `flag_refused_share` | `HALO_DEDICATED_FLAG_REFUSED_SHARE` | `30` (percent, 0 to 100) |
| `flag_no_sight` | `HALO_DEDICATED_FLAG_NO_SIGHT` | `30` (world units, 0 to 1000) |
| `flag_kills_per_minute` | `HALO_DEDICATED_FLAG_KILLS_PER_MINUTE` | `15` (0 to 200) |
| `flag_<rule>_action` | `HALO_DEDICATED_FLAG_<RULE>_ACTION` | `0` (0 nothing, 1 kick, 2 ban) |
| `flag_ban_minutes` | `HALO_DEDICATED_FLAG_BAN_MINUTES` | `0` (for good; up to 525600, a year) |
| `hit_region_check`, `hit_shot_check`, `hit_explosion_check`, `hit_melee_check` | `HALO_DEDICATED_HIT_REGION_CHECK`, `_SHOT_CHECK`, `_EXPLOSION_CHECK`, `_MELEE_CHECK` | `false` |
| `hit_report_rate_percent`, `hit_report_burst_ms` | `HALO_DEDICATED_HIT_REPORT_RATE_PERCENT`, `_BURST_MS` | `200`, `3000` |
| `hit_aim_cone` | `HALO_DEDICATED_HIT_AIM_CONE` | `0` (off; degrees, 1 to 90) |

## Its cost

The log keeps a few small rings a player (about 3 KB each) and writes a
line a kill and a line a player a minute. In a 16-player game it costs
the server well under a percent of a tick.
