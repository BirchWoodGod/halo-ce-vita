# Moderators and the control panel

Delta Control is how a Chupathingy dedicated server is run: its console,
its control API, its web control panel, in-game moderation over Delta Peer,
and, if you want it, a link to the Chupathingy site (stats.chupathingy.org). All of it works without
the site. The control panel is on for this machine alone until you open it
further. Nobody is a moderator until you make them one.

Player hosts (a game hosted from the menus) already have OpenCE's own kick
and ban, from the host's console; Delta Control is the dedicated server's,
and adds roles, accounts, an audit file, the control panel, moderators in
the game and the site link. Kicks and bans go through the same code as the
host's (`bans.txt`, the game's own protocol), so players need nothing new,
and OpenCE players are kicked and banned like anyone else.

## Roles

| | moderator | admin | owner |
| --- | --- | --- | --- |
| Status, players, bans, the log, the audit file, playlists, settings | yes | yes | yes |
| Warn a player (`sv_warn`), see the evidence (`sv_evidence`) | yes | yes | yes |
| Mute a player's chat (`sv_mute`, `sv_unmute`), a server message (`sv_say`) | yes | yes | yes |
| Kick (`sv_kick`), move a player to a team (`sv_team`) | yes | yes | yes |
| Lock and unlock joins (`sv_lock`, `sv_unlock`) | yes | yes | yes |
| Players' reports (`sv_reports`, `sv_report_close`) | yes | yes | yes |
| Ban for up to 7 days (`sv_ban <player> 2h`) | yes | yes | yes |
| Ban for longer, or for ever (`sv_ban`, `sv_ban_account`) | | yes | yes |
| Unban (`sv_unban`) | | yes | yes |
| Ban on every server (`sv_ban_shared`) | | yes | yes |
| Join history (`sv_history`) | | yes | yes |
| Maps and playlists (`sv_map`, `sv_mapcycle_next`, `sv_end_game`, `sv_playlist_*`) | | yes | yes |
| Settings and game types (`sv_name`, `sv_maxplayers`, `sv_set`, `sv_gametype_*`) | | yes | yes |
| Invite moderators to the control panel | | yes | yes |
| Roles: accounts, `sv_mod_*`, invitations of any role, `sv_link` | | | yes |

The server's console, its startup commands and the control API's tokens act
as the owner. The console alone manages tokens (`sv_admin_*`).

Every check is made where the command runs (the main thread), whichever
way it came: the console, the API, the control panel, a moderator's game,
or the site. Every change is written to `control_audit.log` in the data
folder, done or refused: when, who, how (console, api, web, game, site),
their role, what, to whom, why. Never an address. Each person may make 20
changes a minute (10 at once).

## Who a moderator is

The game's player key (`game_list_player.key`, in each copy's save folder)
never leaves the player's machine except to the Chupathingy site. From it the
game makes a second key, an Ed25519 key pair, whose public half is the
player's **moderator key**: 64 hex digits. A server knows a moderator by
that key, and a Chupathingy game proves it holds the key (a signature of
a challenge the server makes for each session, and of each action) when
its player signs in from the game's Moderation screen. Names can be faked
and hardware ids can be claimed; a moderator key cannot be.

A player's game shows only when its player signs in (it is the same key on
every server), so other servers never learn it.

A player can also be known by their **Delta account**. A Chupathingy game
that shares its profile proves who its players are when it joins, with its
device certificate (docs/delta/peer.md, "Verified names"). Only a proof bound to
this server counts here: the player joined through the server's invite, so
their game could check the challenge came from this server. The server
checks it, and the Players page shows each such player's profile. When the
certificate lets the device moderate, the account's role here counts as the
player's: from an account line in the moderators file, or from the site's
role list (by account). A copy with no player key signs in to moderation
with its device key, and its role comes from its account. A player who
joined by address proves a name only, which never gets a role or a ban.

## Setting up moderators without the site

### The moderators file

`moderators.txt` in the data folder, a line a person:

```
# role       moderator key                                                      name (for display)
moderator    72f7b19d4735618403dab4fe9e4c8c0d13e510709552140a17cd9b9ed2a798ec  Odb718
admin        3f2a9c1b5d0e7a64b2c8f19d0e6a5b4c3d2e1f0a9b8c7d6e5f4a3b2c1d0e9f8a7  Mega
moderator    31ea6b25b20006a252c816cd2077ff5b                                  Zatchbot
```

A key is 64 hex digits. 32 hex digits are a Delta account instead (a
verified player's: `sv_mod_add` on a player in the game writes it for you).

Roles: `moderator`, `admin`, `owner`. Lines beginning with `#` are
comments. Edits by hand take effect within a second; a line the server
cannot read is left out, and the commands below refuse to rewrite the file
until it is fixed.

### The console's commands

| Command | What it does |
| --- | --- |
| `sv_mod_list` | Everyone with a role here and where it comes from: the moderators file, the panel's accounts (bound to a game or not) and the site's profiles, with the site's cap and whether its list is live, cached or expired ([below](#who-can-moderate)). |
| `sv_mod_add <player> <role> [name]` | Gives a player in the game a role, by the key their game proved (they sign in from the game's Moderation screen first: `sv_players` shows their key). |
| `sv_mod_add <moderator key> <role> [name]` | The same, with the key itself (a moderator can read theirs on the Moderation screen). |
| `sv_mod_add <account> <role> [name]` | The same, for a Delta account (32 hex digits). A player in the game whose game proved their profile but no key gets their account this way too. |
| `sv_mod_remove <key or name>` | Takes a moderator out (the key's first 8 or more digits will do). |
| `sv_warn <player> <reason>` | A warning in the player's game (a Chupathingy game shows it; any warning is in the audit file). |
| `sv_mute <player> [minutes]`, `sv_unmute <player>` | A player's chat lines not passed on (until they leave, or for a while), and on again. |
| `sv_say <text>` | A server message in every Chupathingy player's chat. |
| `sv_kick <player> [reason]`, `sv_ban <player> [duration] [reason]` | As before, with a reason. A Chupathingy player sees it as their game drops them. A ban also names the Delta accounts and device the player's game proved bound to this server, and a machine that proves a banned account or device later is dropped. This only reaches players who share their profile; address and hardware id bans reach everyone. |
| `sv_team <player> <red\|blue>` | Moves a player to a team (a team game); the control panel's To Red and To Blue. |

### In the game

A moderator in a Chupathingy game opens the Moderation screen (Y on a
controller, or M, from the pause menu) on a server that offers it, signs in
(A), and picks a player and an action: warn, mute chat (until they leave, or 10
minutes), unmute chat, kick, ban for an hour, a day, 7 days, 30 days, or
forever, end game, next map (the control panel's
actions, by the same names). Only the actions their role allows are shown,
and the server checks each again. Once signed in, the screen shows their
role and where it comes from (this server's moderators file, their panel
account, or their site profile, cached or not): the server tells it to
their game alone, as a notice, when they sign in and when it changes. OpenCE games cannot
sign in (they cannot prove a key); they can be warned (in the audit file
only), kicked and banned like anyone.

### OPs

An OP is a player the owner trusts to moderate from the chat, in any game:
a Chupathingy one or an OpenCE one, with no moderator key. Nobody is an OP
until the owner makes one.

1. While they play, `sv_op <player>` from the control panel or its API (not
   the console, whose answers are logged). The answer gives their code, ten
   letters and digits, once. Give it to them.
2. After joining, they say `!op <code>` in the chat. Nobody hears it, and no
   log keeps it. A wrong code is refused, and that machine's next one isn't
   heard for 5 seconds.
3. Until they leave the server, their chat runs `!kick`, `!ban`, `!mute`
   and `!unmute` (with the player and anything else the command takes:
   `!ban 3 1d spawn camping`). They run with a moderator's role, so a ban is
   as long as a moderator's may be, and each one is in the audit file as
   theirs ("Player1 (OP)", via chat). The answer comes back to them as a
   notice.
4. Their other lines show `[OP]` before the text. A line from anyone else
   that starts with `[OP]` is not sent.

`ops.txt` in the data folder keeps each OP's name and the SHA-256 of their
code, never the code, and is written so that only the account the server
runs as can read it (on Windows, keep its folder to that account). `sv_op` on an OP gives them a new code; `sv_deop`
takes them out. Making OPs and taking them out needs the roles permission,
as `sv_mod_add` does.

Based on work by Guven and chester (OpenCE).

### Evidence

The server checks what each player's game tells it, and refuses what does
not add up: a position further than the player could have moved, a vehicle
where it cannot be, a hit with a weapon they do not carry or out of reach, a
game whose clock runs fast. `sv_evidence`, and the Refused column of the
panel's Players (moderators and up), count those refusals for each player's
machine in the game being played. The counts start over with each game and
when a player's machine leaves; they are not sent to the site, not written
to any file, and show no address. OpenCE players in games this server hosts
are counted the same way: it is the server's own checks.

The counts are evidence, never a verdict, and nothing bans or kicks on them.
A bad connection makes refusals too (a game frozen for a few seconds and
catching up counts as a fast clock once; an original Xbox on a PAL TV runs
its game 1.2 times as fast as time, which the server allows it), so look
for a pattern: one player
with hundreds of refusals while everyone else has a few is worth a look,
a few on a laggy player are not. The clock check already drops a game that
keeps running fast by its own rule, as it always has.

### Reports

A Chupathingy player can report another from the Guide's PLAYERS HERE (A on
a player, then REPORT), or by opening the Guide over the scoreboard. They pick a
reason (cheating, abuse in chat or voice, griefing or betraying, an
offensive name, something else) and may attach a clip. The server takes 3
reports a minute and 10 a game from one machine, and one report of each
player a game.

`sv_reports` (and Reports in the panel's Moderation tab) lists the open ones, newest
first: who reported whom, why, the map, and the server's refusals of the
reported player's machine when the report came (`sv_evidence`'s counts).
Players show by their game name, and by their Delta handle when they
proved one. From the panel a moderator can warn, kick or ban the player if
they're still in the game, ban their account if they left
(`sv_ban_account`), or close the report (`sv_report_close`). Each report is
a line of `reports.log` in the data folder. Never an address.

The server keeps the last 200 reports. When it's full, a closed report
makes room first, then the oldest one the site already took (it's still on
the site and in `reports.log`). If every report is open and none is on the
site yet, new reports are refused until a moderator closes some. Players
who haven't verified are limited together by their address as well as one
by one (3 a minute and 10 a game), so leaving and joining again doesn't let
anyone flood the queue. The address is only compared in memory during the
game. It's never logged, kept with a report or sent anywhere.

OpenCE players can be reported by their game name. Those reports stay on
this server.

A linked server also sends its reports to the site, where its owner and
role holders see them on My servers. A clip goes only to the site: the
reporter's game uploads it there when this server is linked, and only this
server's moderators and the site's admins can watch it. It's deleted after
14 days. A server that isn't linked takes the report without the clip.

### Locking joins

`sv_lock` stops anyone new from joining (the lobby or the game in
progress, Custom Edition players too) until `sv_unlock`. Players already
in stay; one who drops can't come back while it's locked. The game list
shows the server as Locked. Moderators can lock from the panel's Status
tab, the game's Moderation screen, or the site. The lock ends by itself
once the server has been empty for 10 seconds (an empty server can't be
locked), and a restart unlocks.

### Late joiners

With `late_join_hold` on (`sv_set late_join_hold 1`), a player who joins a
game in progress doesn't spawn until the next game. They watch a living
player through the follow camera, with "Waiting for the next game" on
screen (an OpenCE player gets a line in their chat). In a team game they
only watch their own team, even when none of it is alive. The wait is never
longer than 5 minutes, and a player who drops and comes back isn't held.
Off by default: Halo spawns them at once.

### Shared ban lists

A linked server can share its bans with other servers and take theirs.
Both are off until you turn them on, and both go only by Delta account and
device (the bans that name one: "Verified names" in docs/delta/peer.md), never
by address or hardware ID.

- **Share:** `sv_set ban_share 1` here, and "Share my bans" for this
  server on the site's My servers. Your bans then go into your list on the
  site, and you choose which servers may take it. A site admin can mark a
  list trusted, so any server may take it.
- **Take:** on My servers, pick the lists each of your servers takes. They
  come with the server's poll and are kept in `shared_bans.cache`, so a
  restart while the site is down keeps them. `sv_ban_lists` shows them.
- **Here:** `sv_banlist` (and the panel's Bans) shows the shared entries
  as S and the first 8 hex digits of each one's ref (S3f9a01c2), with
  their list and the server that banned. A player whose proven account or
  device is on one is kicked with "Banned on <list>". `sv_unban S3f9a01c2`
  lets that player in on this server alone (`shared_unbans.txt`); the list
  keeps the ban. Unlinking drops the lists. A shared ban's ref is made with
  this server's own key (`shared_bans.key`), so it says nothing about the
  bans.txt line it came from.

Shared bans only catch players who prove a verified Delta account or a
device bound to this server. That's on purpose: nothing else about a
player is safe to send to other servers. A player who proves neither (an
OpenCE player, or a Chupathingy player who hasn't verified) isn't matched
by any shared list. Your own `bans.txt` still bans them here by hardware ID
or address, as always.

### Delta players only

Players on Delta (Chupathingy) prove who they are: their account, their
device, their moderator key. Legacy players (OpenCE and other games without
Delta) can't, so a cheater among them only needs a new name. A server can
take Delta players alone: `delta_only` (`HALO_DEDICATED_DELTA_ONLY=true`, or
`sv_set delta_only true`, which applies at once). It's off unless set, and
while it's off nothing changes for anyone.

When it's on, a machine that has no Delta session once Delta's handshake is
over (a few seconds after it joins) is told, in its chat:

> Delta players only here. Get Chupathingy: chupathingy.org

and is dropped a few seconds later, the way a closed game drops a player.
Every client knows that refusal, so a Legacy game never breaks. In a game
the line comes once their player has spawned. In the lobby it comes only
while OpenCE's chat is bridged (`chat_legacy`); otherwise they wait for the
game to start, and after 90 seconds they're dropped without the line.

Delta players, the server's own bots and anyone still in the handshake are
never touched. Custom Edition players are decided by `ce_joins` alone. A
server set to OpenCE's protocol alone (`HALO_NET_PROTOCOL=opence`) has no Delta at all, so
`delta_only` lets everyone in there. The log says which machine was told and
dropped, never who or from where.

While it's on, the server's game list entry says so (`delta_only=1` in its
announcement), so the list can show the game as Delta only before a Legacy
player tries to join, and Chupathingy players are told in the host's rules.

### One ban list for all your servers

If you run several servers, a cheater banned on one can just join the
next. Point them all at one shared bans file and a ban made on any of them
keeps the machine out of all of them. This is separate from the site's
shared ban lists above: it needs no site link, it bans by hardware ID and
address too, and it's only for servers that can all reach the same folder
(several on one machine, or a network share).

- **Set it up:** give every server the same folder,
  `HALO_DEDICATED_SHARED_BANS=/shared` (or a file in it). The first server to
  start makes `shared_bans.txt` in it, and `shared_bans.txt.key` beside it.
  Every server reads the file at every join, after its own `bans.txt`.
- **Ban everywhere:** `sv_ban_shared <player> [duration] [reason]` bans as
  `sv_ban` does, here in `bans.txt`, and adds the machine to the shared file
  (its hardware ID, address and Delta proofs). In the panel, an admin's Ban
  dialog has "On every server sharing the bans file". Admins and up,
  whatever the length.
- **Name rules everywhere:** a `name=` line in the shared file (written by
  hand, as in `bans.txt`) works on every server. A machine it catches is
  banned in the shared file too.
- **See and lift:** `sv_banlist` (and the panel's Bans) lists the file's
  bans as G and 8 hex digits (`G3f9a01c2`), with the server that banned.
  `sv_unban G3f9a01c2` lifts it on every server reading the file. Bans made
  only with `sv_ban` stay in that server's `bans.txt`.

The file only ever grows: a ban adds a line and lifting one adds a `lift`
line, so servers writing at the same moment never undo each other. Each
server takes the file's lock for the moment it reads or writes, so nobody
reads a half-written line. Addresses are kept as a keyed hash (`ip=b2:...`)
made with the shared key, so the file names no one's address. A line you
write by hand works as in `bans.txt`: `ip=` (a plain address too), `hwid=`,
`account=`, `device=`, `name=`, `until=`, `reason=`, and `#` comments. Keep
the folder private: every server must be able to write it, and nobody
else should read it.

#### Several servers on one machine

Each server is its own container with its own data folder. Make one
shared folder on the host, owned by the user the servers run as (1000 in
our image), and mount it into every container at the same place:

```sh
sudo mkdir -p /opt/halo-dedicated/shared-bans
sudo chown 1000:1000 /opt/halo-dedicated/shared-bans
sudo chmod 700 /opt/halo-dedicated/shared-bans
```

With Docker Compose, in each server's `docker-compose.yml`:

```yaml
    volumes:
      - ./data:/data
      - /opt/halo-dedicated/shared-bans:/shared
    environment:
      HALO_DEDICATED_SHARED_BANS: /shared
```

With the `halo-dedicated@` services ([docker.md](docker.md#more-servers-on-the-same-host)),
add `-v /opt/halo-dedicated/shared-bans:/shared` to `docker run` in the
service file (and in `halo-dedicated.service` for the first server), and
`HALO_DEDICATED_SHARED_BANS=/shared` to each server's `.env`. Restart each
server once. Its log says `shared bans: /shared/shared_bans.txt (N in
force)`; if the folder can't be written, it says so and the server keeps
its own bans alone.

### Join history

Players who cheat often come back under a new name, from the same machine.
With `join_history` on (`HALO_DEDICATED_JOIN_HISTORY=true`, or
`sv_set join_history true`), the server keeps a line for each player who
joins, or changes their name, in `join_history.txt` in the data folder:
when, the name, the machine's hardware ID and address, the client (Delta,
with the account it proved, Legacy, or Custom Edition) and its version.
Computer players aren't kept. It's off unless you turn it on.

The file is readable by the server's account alone, and keeps each line for
`join_history_days` (90 unless set, up to 365). Older lines are dropped when
the server starts, and every few hours after that while nobody is playing.

`sv_history` (admins and up; Join history in the panel's Moderation tab) answers two
questions at once:

- **Every name this machine used:** `sv_history 3` (a player's number from
  `sv_players`) or `sv_history <hardware id>`.
- **Every machine this name was used from:** `sv_history ifty`, the whole
  name in any case.

A machine is matched by its hardware ID, or by an address it came from, so
a machine with no hardware ID (a Mac) is found too, and so is a second
machine that came from the same address. Each machine shows its names, how
many times each joined, when, and with which client. Addresses show only as
a tag (`addr#3f2a9c`): the same for the same address until the server
restarts, never the address. `sv_history addr#3f2a9c` lists everyone who
came from it. The address itself stays in the file, for whoever runs the
server: keep the file private, as you keep `bans.txt`.

Players sharing an address (a household, a dorm, a carrier NAT) show up
together. Treat a shared address as a lead, and the hardware ID as the
stronger match.

### The combat log

The server writes each kill and each player's minute to `logs/combat.log`:
the weapon, the distance, the time to kill, the shots and hits, the aim
just before. When a player is reported for cheating, their lines show what
the server saw. The server also flags play no weapon could make (a fire
rate past the weapon's, a hit past what it can do, a kill with no shot) in
the same file and in `cheaters.txt`. A flag only writes a line unless you
give its rule an action. [combat.md](combat.md) has the lines, the flags
and their settings.

### Betrayal, team damage and AFK limits

Three limits a server can turn on, all off unless set (Halo's own rules
have none of them):

- `betrayal_kick` (`HALO_DEDICATED_BETRAYAL_KICK`): a player who kills
  this many teammates in one game is kicked. One short of it, their game is
  warned: a Chupathingy game shows it as a server warning, an OpenCE game
  as the host's notice in its chat (while its chat is bridged:
  `chat_legacy`). The count starts over with each game. A second such kick
  of the same player within 24 hours is a 30-minute ban instead, a line in
  `bans.txt` as `sv_ban 30m` would make, by their machine's hardware id
  (their moderator key, or their address, if their game told none). The
  server keeps those 24 hours in memory: a restart forgets them.
- `team_damage_kick` (`HALO_DEDICATED_TEAM_DAMAGE_KICK`): a player who
  hits teammates this many times in one team game is kicked, warned one
  short of it, and banned for 30 minutes for a second such kick within 24
  hours, as `betrayal_kick` does. Each hit that hurts a teammate counts
  once (a grenade that hurts two counts two); hurting yourself never
  counts. It catches the player who shoots teammates without killing
  them, which `betrayal_kick` never sees.
- `afk_kick_minutes` (`HALO_DEDICATED_AFK_KICK_MINUTES`): a player whose
  game sends no input (no button, no turn, no move) for this many minutes
  while a game is played is warned 30 seconds before and then kicked. Time
  in the lobby, while loading and on the carnage report never counts; dead
  or waiting to respawn counts only if they press nothing. Moderators (a
  game that proved a key with a role here) are never kicked for it. An AFK
  kick never leads to a ban.

Every warning, kick and ban either limit makes is in the log and the audit
file, by "betrayal limit", "team damage limit" or "afk limit", with the
player's name and why; no address. `sv_set betrayal_kick 3`,
`sv_set team_damage_kick 20` and `sv_set afk_kick_minutes 5` (or the
panel's Settings) change them at once.

### Chat votes

Players can vote to kick a player, shuffle the teams or end the game, each
kind off unless the server turns it on (Halo's own games had none):

- `!kick <player>` (`vote_kick`), `!shuffle` (`vote_shuffle`, team games
  only) and `!endgame` (`vote_end_game`) start a vote. The player who
  starts it votes yes; everyone else says `!yes` or `!no`. Everyone sees
  the vote start, a reminder 10 seconds before the end, and how it ended.
- It passes once `vote_percent` of the players said yes (60 unless set,
  rounded up), and fails when `vote_seconds` are up (30) or it can no
  longer pass. The player a kick is about can't vote and isn't counted.
- A vote needs `vote_minimum_players` Chupathingy players (3), one vote
  runs at a time, and a player waits `vote_cooldown` seconds (60) before
  starting another.
- Only Chupathingy players start a vote or vote. Players on other builds
  (OpenCE's, Custom Edition's) can be voted out, but their chat can't be
  told from someone else's, so they don't vote.
- A kick that passes runs as `sv_kick <player> "Voted out"`, or as
  `sv_ban <player> <minutes>m "Voted out"` while `vote_kick_ban_minutes`
  is above 0 (5 unless set), so the player can't walk straight back in. An
  end game runs `sv_end_game`; a shuffle evens the teams out at random and
  tells each player their team. Each start and each pass is in the log and
  the audit file, by "vote".
- An OP's `!kick` is still their own command: it kicks at once.

`sv_set vote_kick true` (or the panel's Settings) turns a kind on at once.

### Reserved names

A player can't take a name that passes for the server's own. It is on by
default on a dedicated server, and `reserved_names = false`
(`HALO_DEDICATED_RESERVED_NAMES`) turns it off. A game a player hosts from
the menus never checks names this way. A name is reserved when:

- it has BOT, BOTS or SERVER as a word of its own (`BOT_SLAYER`,
  `[bot] Sarge`, `B0T`, `The Server`; never `Robot`, `Abbott` or
  `Observer`);
- it is a bot's: a bot in the game, and on a server built with the Red vs
  Blue bots, any of their names (Sarge, Grif, Simmons, Church, Tucker,
  Caboose, Tex and the rest);
- it is the server's own name; or
- it is in `reserved_names.txt` in the data folder, a name a line (`#`
  starts a comment), read as the server starts and again when the setting
  is turned on.

A whole name matches as a `bans.txt` name rule does: case, spaces and
look-alike letters aside. A player with a reserved name is told "That name
is kept for the server and its bots. Pick another and rejoin." (a
Chupathingy game shows it as a server warning, an OpenCE game in its chat,
a Custom Edition game in its chat too), then kicked three seconds later as
the name filter kicks. They may rejoin under another name. The log names
the player's slot and the rule that matched; the audit file names them, as
"reserved names".

### Who can moderate

A key's role is the highest of three places: the moderators file, a
control panel account bound to that game, and the site's roles while the
server is linked (each profile's role, with the keys of every game linked
to the profile, never above `HALO_DEDICATED_LINK_ROLE`). `sv_mod_list`, and
"Who can moderate" in the panel's People, list all of them in one place.

The site's list is kept in `delta_roles.cache` in the data folder (beside
`delta_link.key`, private, with a MAC of the link's secret, so an edited
file is refused), and read at start: a restart while the site cannot be
reached keeps its roles. They hold `HALO_DEDICATED_LINK_ROLE_HOURS` (24 by
default, 72 at most) after the site last answered, cached or not; then they are dropped
until it answers again, and the moderators file's and the accounts' roles
stay. When it answers, its list (with any role taken away meanwhile) is
taken at once, and each role it takes away is logged and in the audit file.

## The control panel

The web page on the control API's port: status, players (warn, kick, ban,
with reasons), maps, playlists and game types, bans, the log, the audit
file, settings, the people who run the server, and one's own account. Each
role sees what it may do.

### Turning it on

The panel is on by default at `127.0.0.1:8080`: this machine only (from
elsewhere, use an SSH tunnel). Our Docker image keeps it off until you set
it. If the port is taken, the server logs one line and keeps hosting
without the panel.

```sh
HALO_DEDICATED_CONTROL=9090            # 127.0.0.1:9090: another port, this machine only
HALO_DEDICATED_CONTROL=0.0.0.0:8443    # every address: HTTPS (below)
HALO_DEDICATED_CONTROL=off             # no panel
```

### The first owner

The first time the panel is on, with no owner yet, the server prints a
setup link, once, on its console (never in `debug.txt`). On Windows it also
opens the link in your browser, when the panel is on this machine and the
server runs in a console window (not as a service):

```
ChupathingyCE Dedicated Server: the control panel has no owner yet. Open

    https://<this server's address>:8443/#setup=set_4f0c...

and make the owner's account: a name and a password. The link works once, until
the account is made, and is also in control_setup_code.txt in the data folder.
```

When the panel is on this machine only (the default), the server prints
the SSH tunnel's command under the link, for a server you reach over SSH:
run it on your own computer, then open the link there.

Can't see the console (a container, a service)? The same code and link are
in `control_setup_code.txt` in the data folder, readable by the server's
user alone. The server deletes the file once the account is made. There is
never a default password.

Open the link, choose a name and a password (8 characters or more), and
you are logged in. No file to edit.

**A second factor** is there if you want one, and worth having on a panel
you open to the internet. In My account, tick **Authenticator app**, scan
the QR code with any authenticator app, and enter the code it shows. The
page then shows eight recovery codes, once: keep them somewhere safe. Each
logs you in one time in a code's place if your phone is gone, and turns the
second factor off with your password. To turn it off, clear the box and
give your password and a code. Lost the phone and the recovery codes? An
owner makes you a reset link in People, or on the console
`sv_account_reset <name>`.

### First-run setup, no console needed

Start a server with no playlist (`HALO_DEDICATED` not set), and it starts
for the setup instead of exiting (the panel is on by default):

```sh
./chupathingyce-server
```

It waits, not hosting, until you finish the setup in the panel. Make the
owner's account (above), then pick the server's name, most players, one of
the included playlists, and whether it shows in the Server Browser. Press
"Start the server" and it hosts. Then you can link it to your Chupathingy
account (the [Host a server](https://stats.chupathingy.org/host) page on
the site explains linking), or skip that for now.

Everything you pick is saved like any other setting and can be changed
later in Settings and Maps. A setting fixed in the server's
environment (`HALO_DEDICATED_NAME`, say) is shown but not changed here.
A server that already has an owner, or one started with `HALO_DEDICATED`,
starts as before.

No browser? `sv_setup_start` ends the wait too, with the settings the
server has: on its console, or from another shell in the data folder:

```sh
chupathingyce-server cmd sv_setup_start
```

**Locked out?** If the owner's password is lost and nobody else is an
owner, stop the server, delete `control_accounts.txt` in the data folder,
and start it again. With no accounts left, it prints a new setup link (and
writes it to `control_setup_code.txt`). Whoever can delete that file
already runs the server, so nothing is given away. Bans, moderators and
settings are in other files and stay.

Join passwords are not a setting: Halo's join request has no password
field, so one would break every other build that joins.

### Accounts and invitations

Each person has their own login. An owner (or an admin, for moderators)
makes an invitation in People; it is a link, good once, for 48 hours.
Send it privately; the person opens it, chooses their name and password,
and sets up their second factor. From People an owner changes roles, takes
accounts out (their sessions end at once), makes a reset link for someone
who lost their password or authenticator (it sets a new password and turns
the second factor off), and may require a second factor of everyone (an
account without one can then do nothing but set it up).

On the console: `sv_account_list`, `sv_account_invite <role>`,
`sv_account_role <name> <role>`, `sv_account_remove <name>`,
`sv_account_reset <name>`, `sv_account_setup`.

The accounts are `control_accounts.txt` in the data folder (readable by its
owner alone): passwords as salted Argon2id hashes, and the second factors'
secrets. To seal those secrets, so that a copy of the accounts file (a
backup, say) gives no one a second factor's codes, set
`HALO_DEDICATED_CONTROL_TOTP_KEY_FILE` to a key file kept elsewhere (a
secrets mount, say; make that key yourself, `openssl rand -hex 32`). A
server that made a `control_totp.key` in its data folder before 0.9.3a
keeps using it. If
the key is missing while the accounts file has sealed secrets, or where
that setting points, the server makes no new key: it says so, leaves out
the accounts with a second factor, and refuses account changes until the
key is back. With a key, secrets an accounts file has in clear are
sealed at the next start. Back up both, and keep the backups private.
Recovery codes are kept as hashes, on a line under their account.

### One person in the panel and in the game

In My account, an account can be bound to its person's game: join the
server, find your number in Players, and "Ask my game"; your game asks you
to confirm (A), and proves your moderator key over Delta Peer. From then on
your game has your account's role on this server.

### Remote access, safely

On 127.0.0.1 (the default) the panel is plain HTTP for this machine alone:
reach it through an SSH tunnel (`ssh -N -L 8080:127.0.0.1:8080
you@server`), or a TLS reverse proxy ([admin.md](admin.md)).

On a private address (your LAN's, such as `192.168.1.20:8080`, or
Tailscale's) the panel is plain HTTP too, for that network alone, as most
home servers' panels are.

On a public address, and when it listens on every address (`0.0.0.0`), the
panel is HTTPS only:

- **The server's own certificate** (the default): made once, ECDSA P-256,
  kept as `control_tls.crt` and `control_tls.key` (readable by its owner
  alone) in the data folder. No authority vouches for it, so the browser
  warns once; the server prints the certificate's SHA-256 fingerprint at
  start and in its log, and the login page shows the one the browser got.
  Compare them (the browser's padlock, then the certificate's details)
  before typing a password, then accept it.
- **Your own certificate** (Let's Encrypt's, from certbot, or any):
  `HALO_DEDICATED_CONTROL_CERT=/etc/letsencrypt/live/example.org/fullchain.pem`
  and `HALO_DEDICATED_CONTROL_KEY=.../privkey.pem` (readable by the server's
  user). A renewal is taken within a minute, without a restart. The server
  does not run ACME itself: it would need port 80 open and a domain name,
  and certbot does it well.

`HALO_DEDICATED_CONTROL_TLS`: `auto` (the default: HTTPS on a public
address and on every address, plain HTTP on this machine and on a private
address), `on` (always), `off` (never: refused on a public address and on
every address).

The panel speaks TLS 1.2 with ECDHE and AEAD suites only.

## The link to the Chupathingy site (optional)

Link the server to your account on the site, and you can give other
people on the site a role on it there, and run it from the site's Servers
page. The server dials out to the site: no port to open, and it works
behind any router.

1. On the server's console (or the panel's Settings, as owner): `sv_link`.
   The server prints a link, `https://chupathingy.org/account/servers/add?code=<code>`
   (the panel shows it too, with a button to copy it).
2. Open it, signed in to the site, and confirm (the code is good once, for
   30 minutes, as the console says; it can also be typed in at Add a server, in
   your account). The panel
   shows "Linked" by itself.
3. On the server's page on the site, give other accounts a role: moderator
   or admin. Their games' moderator keys (from Link Profile) come with the
   role, so they are moderators in the game too.

`sv_link_status` tells whether it is linked, to whom, and when the site was
last heard from. While linking, the code is shown only to those who may
link the server (the owner, the console): whoever enters it first owns the
link. It is not written to the log. `sv_unlink` (or Unlink on the site) unlinks it: the
server's credential (`delta_link.key` in the data folder) is deleted at
once, and the site is told.

What the site may do: the commands of the table below, as its accounts'
roles allow, checked by the site and again by the server, and never more
than an admin's (`HALO_DEDICATED_LINK_ROLE`: `admin`, or `moderator` to
allow less). The site cannot change roles on the server, its files,
accounts or tokens. Every command from the site is in both the site's
audit log and the server's audit file.

| From the site | |
| --- | --- |
| `sv_warn`, `sv_kick`, `sv_ban`, `sv_unban`, `sv_ban_account` | with a reason |
| `sv_lock`, `sv_unlock` | |
| `sv_map`, `sv_mapcycle_next`, `sv_end_game` | |
| `sv_name`, `sv_maxplayers` | saved, as from the console |

`HALO_DEDICATED_LINK=false` turns the link off for good: `sv_link` refuses,
and the server never asks the site. `HALO_DEDICATED_LINK_URL` points it at
another site (HTTPS only).

## Security notes

**What is exposed.** With nothing set: the control panel and its API on one
TCP port, 127.0.0.1:8080, this machine only (`off` in our Docker image).
`HALO_DEDICATED_CONTROL` moves it, or `off` turns it off; beyond this machine
it is HTTPS. With Delta Peer (on by default, the
game's own UDP 5160 beside 5150): signed moderation messages from games
already in the server's game. With the link: outbound HTTPS to the site.

**What it defends against.**

- Guessing passwords and codes: Argon2id (19 MiB, 2 passes) for every check,
  at most 30 checks a minute for everyone, a few of them kept for
  addresses with no wrong tries lately; five wrong from an address and it
  waits five minutes; five wrong for an account from one address and the
  account is locked for that address a minute, doubling to an hour, and
  forgotten after 15 quiet minutes (from anywhere else it still logs in,
  and a locked login reads as a wrong password). A session's own password
  asked again (to change it, or turn the second factor off) counts the
  same, so a stolen session guesses no faster. Behind a reverse proxy,
  `HALO_DEDICATED_CONTROL_TRUSTED_PROXY` lets these count each client
  ([admin.md](admin.md)). Addresses are counted by a keyed hash, never
  kept. The setup code and invitations are 128-bit and single use, and
  invitations expire.
- A second factor, once on, is replaced only by turning it off first,
  which takes the password and a current code (or a recovery code).
- Stolen sessions: HttpOnly, SameSite=Strict cookies (Secure over HTTPS),
  12 hours idle, 7 days at most, a CSRF token on every change, the
  page's origin checked, a strict Content-Security-Policy.
- A leaked password: a second factor (TOTP, each code once; eight
  recovery codes, each once, counted against the same limits), which the
  owner can require of everyone.
- A modified game claiming to be a moderator: it must sign with the
  moderator key; names and hardware ids are never trusted for roles. A
  server relaying another server's challenge is refused by the game
  (the challenge carries the server's invite).
- A compromised site: it can do no more than its accounts' roles allow,
  capped at admin, and only the commands above; it can send 10 bans at
  once, then one a minute (the rest are refused); a role it took away holds
  no more than 72 hours while it cannot be reached; the server's owner
  unlinks it with one command.
- Spam: each person's changes are limited, and Delta Peer limits each
  game's messages.

**What it does not defend against.** Someone with a shell on the server, or
the data folder's files (they hold the accounts' hashes, their second
factors' secrets unless a key kept elsewhere seals them, the link's
credential and the TLS key). A moderator acting badly
within their role (the audit file shows it). A LAN game is not encrypted;
internet play goes through the invite tunnel, which is.

**Defaults.** The panel and API on, at the loopback address only
(`127.0.0.1:8080`, this machine; `HALO_DEDICATED_CONTROL=off` turns them
off); no default password; no moderators; no link. On a machine others
log in to, anyone on it can reach the panel: until the owner account is
made, the setup code (printed at start, and in `control_setup_code.txt`,
readable by the server's user only) is what makes it.
