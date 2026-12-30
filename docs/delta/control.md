# Delta Control

Everything that runs a dedicated server: its `sv_` command table, its
console, its control API and control panel (HTTP on the loopback address,
HTTPS beyond it), in-game moderation over Delta Peer, and the optional link
to the site. The operator's guide is `server/docs/moderation.md`. Its rule:
only the command table runs, never a shell; every change is checked against
a role and audited, on the server and (for the site's) on the site.
Player-hosted games keep OpenCE's own kick and ban; Delta Control is the
dedicated server's.

## Roles

Roles, lowest first: none (0), moderator (1), admin (2), owner (3). The
permission bits are the same on the server, in Delta Peer's MOD_STATE and in
the site's role lists:

| Bit | Permission | Roles |
| --- | --- | --- |
| 0x001 | view: status, players, bans, log, audit, playlists, settings | moderator, admin, owner |
| 0x002 | warn | moderator, admin, owner |
| 0x004 | kick | moderator, admin, owner |
| 0x008 | ban for up to 7 days | moderator, admin, owner |
| 0x010 | ban for longer, or for ever | admin, owner |
| 0x020 | unban | admin, owner |
| 0x040 | maps, the playlist, the game | admin, owner |
| 0x080 | settings, game types | admin, owner |
| 0x100 | roles: accounts, moderators, the link | owner |
| 0x200 | invite roles below one's own | admin, owner |
| 0x400 | the console's own (tokens, accounts) | the console |

The console, startup commands and control API tokens act as the owner. A
command's permission is decided by `control_command_permission`,
checked by the control thread before
it queues a request and again by the main thread before it runs it.

## Identity

A moderator is known by a **moderator key**: an Ed25519 key pair whose seed
is SHA-256("halo-ce-universal moderator key\n" || player key), the player
key being the game list's (`game_list_player.key`, never sent to a game
server). The public key (64 hex digits) is the identity. A game proves it
with Delta Peer's `moderation` capability (see Delta Peer, Moderation);
names and hardware ids never give a role. The site derives the same key
whenever a game sends it its player key, and keeps the public key on the
profile.

A key's role is the highest of: the server's `moderators.txt`; a control
panel account bound to the key (the server asks the game over Delta Peer,
its player confirms); the site's role list, when the server is linked,
never above `HALO_DEDICATED_LINK_ROLE` (admin unless set).

A verified player (Delta Peer's `identity`, "Verified names") is also known
by their Delta account, when their proof is bound to the server. A
machine's role is the highest of its key's and its bound, verified
accounts' (those whose certificates have `moderate`). An account's role
comes from `moderators.txt`'s account lines (`<role> <32 hex digits>
[name]`) and from the site's role list by each entry's account, under the
same cap. Bans can name accounts and devices too ("Verified names").

## Accounts and remote access

The control panel has an account for each person: a name, an Argon2id
password hash, a role, an optional TOTP second factor (RFC 6238, SHA-1,
30 s, 6 digits; the owner may require it), an optional bound moderator key.
The first owner is made from a one-time setup code the server prints on its
console; others from invitations (single use, 48 hours, hashes kept). Wrong
passwords and codes back off per account (a minute after five, doubling to
an hour) and per address (counted by a keyed hash, never kept). Sessions are
HttpOnly, SameSite=Strict cookies (Secure over HTTPS) with CSRF tokens.

Beyond the loopback address the panel is HTTPS only (Mbed TLS, TLS 1.2,
ECDHE and AEAD): the server's own ECDSA P-256 certificate, whose SHA-256
fingerprint it prints and the login page shows, or the operator's (PEM,
reloaded on renewal). No ACME client: it needs port 80 and a domain, and
certbot's files are taken as they are.

## The link to the site

Optional and outbound: the server dials the site; no port is opened.

1. `sv_link`: the server makes an Ed25519 key pair and a 32-byte secret,
   and sends the public key and the secret over HTTPS (the site's
   certificate checked): `POST /v1/control/link/start` `{"public_key",
   "secret", "name", "version"}` answers `{"code", "expires", "token"}`.
2. The owner signs in on the site and enters the code at Add a server
   (`https://chupathingy.org/account/servers/add?code=<code>`, the page the
   server prints; another network's server prints `<site>/servers/link`)
   (good 10 minutes, once). The server asks `POST /v1/control/link/status`
   `{"token"}` every 5 s until `{"state": "linked", "server_id", "owner"}`,
   and keeps `delta_link.key` (0600). On a 429 (too many requests from the
   address) the server waits as long as `Retry-After` says (60 s if it says
   none, 600 s at most) before its next link check or poll, and logs it once.
3. Then every few seconds, `POST /v1/control/poll`, signed:
   `{"server_id", "time", "nonce", "payload", "signature"}`, the signature
   Ed25519 over `"delta control request v1\n" + path + "\n" + server_id +
   "\n" + time + "\n" + nonce + "\n" + payload`; the site refuses a time more
   than 300 s off, a nonce seen before, a revoked server. The payload has the
   server's state (name, map, players' names and numbers; never addresses or
   hardware ids) and the results of the commands it ran.
4. The site answers `{"payload", "mac"}`, the MAC BLAKE2b-256 keyed with the
   secret over `"delta control response v1\n" + nonce + "\n" + payload`; the
   server takes nothing from an answer whose MAC is wrong. The payload has
   the commands the site's accounts sent (`sv_warn`, `sv_kick`, `sv_ban`,
   `sv_unban`, `sv_map`, `sv_mapcycle_next`, `sv_end_game`, `sv_name`,
   `sv_maxplayers`, with a reason) and, when it changed, the role list
   (handles, roles, their profiles' moderator keys).
5. Each command is authorized on both sides: the site by the account's role
   on that server, the server by its copy of the role list, its own
   permission table and its cap. Both audit it.
6. Unlinking: `sv_unlink` deletes the credential at once and tells the site
   (`POST /v1/control/unlink`); unlinked on the site, the next poll's MAC'd
   answer says so and the server deletes it. `HALO_DEDICATED_LINK=false`
   turns the link off for good.

7. Newer servers add to the poll (an older site ignores them, an older
   server sends none, and the site's answer keeps its fields):
   - `status.locked` and `status.late_join_hold` (booleans);
   - `reports`: the reports taken since the last poll the site
     acknowledged, at most 20 a poll, each `{"ref", "time", "reason",
     "target": {"name", "handle", "account"}, "reporter": {"name",
     "handle", "account"}, "map", "game_type", "clip", "evidence"}`. `ref`
     is 32 hex digits, `clip` the clip token (32 hex digits) or null,
     `handle` and `account` null for a player who proved no one,
     `evidence` the refusal counts (`{"movement", "vehicle", "hits",
     "clock"}`). Never a report about an OpenCE player. The answer's
     `reports_taken` lists the refs the site kept and `reports_refused`
     those it never will; the rest go again.
   - `bans`: when the server shares its bans, `{"digest",
     "entries"}` with every ban in bans.txt that names an account or a
     device, each `{"ref", "accounts", "device", "handles", "reason",
     "time", "until"}` (`until` 0 for ever). Never an address or hardware
     ID. It's sent only when its digest isn't the answer's last
     `bans_digest`; `{"digest": "", "entries": []}` withdraws them. The
     answer's `bans_sharing` says whether the owner shares that server's
     bans on the site.
   - `shared_bans_version`: the version of the subscribed lists the server
     holds. When the site's isn't that, its answer has `shared_bans`:
     `{"version", "entries"}`, each entry `{"list", "list_name", "ref",
     "accounts", "device", "handles", "reason", "time", "until",
     "source"}` (`source`: the name of the server that banned).

8. Matchmaking (a proposal, off unless both sides turn it on: see
   [Matchmaking](#matchmaking)): `status.match` and the answer's `match`,
   `match_cancel` and `match_done`.

HTTPS requests in the server go one at a time across its threads (Mbed TLS
is built without locks), so polls are short; long polling waits for a build
of Mbed TLS with its threading on.

## Shared ban lists

A linked server's owner may share its bans and take other servers'. Both
are off until the owner turns them on, and both only go by Delta account
and device, never by address or hardware ID.

- **Sharing.** `ban_share` (`sv_set ban_share 1`, or "Share my bans" for
  each server on the site's My servers) sends the server's bans that name
  an account or device ("Verified names") to the site. They go into the
  owner's own list. The owner picks who may subscribe to it: servers they
  name, or every server, once a site admin marks the list trusted.
- **Subscribing.** On My servers, an owner picks which lists each of their
  servers takes: their own, those shared with that server, and the trusted
  ones. The site sends the entries with the server's poll. The server keeps
  them in `shared_bans.cache` (with the link secret's MAC, as the role
  cache) and checks each machine whose players prove an account or device
  against them, as it checks bans.txt. A match is kicked with "Banned on
  <list name>".
- **The server decides.** `sv_banlist` and the panel's Bans show the
  shared entries beside bans.txt's, with their list and the server that
  banned. `sv_unban` on one makes an exception on this server alone
  (`shared_unbans.txt`); the list keeps it. Taking a ban out of bans.txt on
  the server that made it takes it out of its list with the next poll.
  `sv_ban_lists` shows the lists the server takes and when they came.
- **Bans from the site.** `sv_ban_account <account> [duration] [reason]`
  bans a Delta account that isn't in the game (a bans.txt line with only
  `account=`), so a moderator can act on a report after the player left.

## Matchmaking

A proposal: the site runs it only with `--matchmaking`, a server only with
`HALO_DEDICATED_MATCHMAKING` (the playlists it plays, `team_slayer,ffa`).
Such a server is on no list and plays only the site's matches, but it is in
the site's pool only once the site's admins put it there: a server can't
put itself in, and the site leaves alone a linked server in matchmaking mode
that isn't in its pool. Everything is additive: an older site never sends a match, and an
older server never shows `status.match`, so it never gets one.

- **The server's status** adds `"match": {"state", "playlists", "files"?, "stamp"?, "bots"?, "veto"?,
  "id"?, "places"?, "invite"?, "arrived"?, "refused"?, "result"?}`. `places` is
  how many of the match's places (the answer's `players`) the server holds
  (below, Later searchers). `files` is a Halo 2
  or Halo 3 server's set of files (`mcc`, `xbox` or `xbox360`): the site
  gives it no playlist that needs another set. `stamp` is a Halo 2 or Halo 3
  server's build stamp (a number), which every machine that plays there must
  share: a copy says its own on each matchmaking ask, and the site gives the
  server only a match of players of that stamp. A server or copy that says
  none is taken as 0.9.3a's (4). `bots` is `true`
  when the server adds bots to a match that asks for them (below). `state` is `idle` (free),
  `reserved` (took the match, setting up), `waiting` (its fresh invite made,
  players joining), `playing` or `done`. `invite` is the private invite the
  server made for this match (never listed). `arrived` is the accounts whose
  machines showed a good ticket. `refused` is `{"id", "reason"}` for a match
  it could not take (a map it doesn't have, a playlist it doesn't play).
- **The site's answer** adds `"match": {"id", "playlist", "map",
  "game_type", "teams", "min_players", "bots"?, "loadout"?, "expires", "now", "ticket_key",
  "players": [{"account", "slot", "team", "players", "kind"}]}` to an idle
  server, again each poll until the status shows that `id`. `now` is the
  site's clock (Unix seconds): the server checks the tickets' times by it.
  `kind` is `profile` or `guest`: a profile's slot takes only a machine
  verified as that account (an older site sends neither: guest rules). `match_cancel` (an `id`) calls off a
  match that hasn't started. `match_done` (an `id`) says the site has the
  result, and the server goes idle.
- **Tickets.** The site signs a ticket (CMTK) for each matched machine with
  its ticket key and hands it to that machine with the invite. The server
  lets in only machines with a good one ([peer.md](peer.md#match-tickets)),
  within 10 seconds of joining (3 while the game is played, 5 while it is
  full with reserved places open; 2 for a machine dropped before in the
  match for no ticket or no proof; none when the game is full and
  ticketless machines would push out a reserved player), and
  puts their players on the ticket's team. A profile's ticket counts only
  once its machine proves that account, within 30 seconds (12 for a machine
  dropped before); a machine still waiting for its proof is dropped once
  another takes its slot. A good ticket always lets its
  machine in, whatever happened before. While
  the match is on, the site makes a player's ticket again on their polls,
  so one who drops can come back.
- **Bots.** When too few search for a while (the playlist's wait, 25
  seconds unless it says), the site starts the match with whoever is
  searching and names `bots` (at most 16): the server adds that many
  multiplayer bots once the match starts, never more than 3 for each of
  the match's people in the game and never into a reserved player's place.
  A player who leaves takes their bots with them. The site sends such a
  match only to a server whose status says `"bots": true`, so an older
  server never gets one. Bots need no ticket and are never in the result.
  `HALO_DEDICATED_MATCHMAKING_BOTS=false` turns them off on a server.
- **Veto.** A playlist with a veto (Halo 3's hopper `veto_enabled`) adds
  `"veto": {"vetoes", "seconds"?, "percent"?, "picks": [{"map",
  "game_type"}]}` to the match: 1 to 3 vetoes (no more than the picks),
  10 seconds and 51% (more than half) unless it says. Once the match's
  players are in, the server shows the pick and holds the countdown while
  they vote with `!veto` or their lobby's veto (peer.md, Votes). A passed
  veto plays the next pick the server can play, offered again while
  vetoes are left; then the countdown runs. The result adds `"map"`,
  `"game_type"` and `"vetoed"` (the vetoes that passed) when a veto
  changed the game. The site sends a veto only to a server whose status
  says `"veto": true`; an older server would play the first pick. A
  playlist that copies Halo 2's original sends none: Halo 2's matchmaking
  had no veto.
- **Loadout.** `"loadout": "br"` (Halo 2, Halo 3): the battle rifle
  start. Each new body has the battle rifle in hand and keeps the game
  type's other weapon. On Halo 2's maps, which start most game types with
  the SMG alone, the SMG goes beside it: the BR and SMG start of Halo 2's
  matchmaking. On Halo 3's maps, which start with the assault rifle
  alone, the battle rifle is alone too, as Halo 3's own variants with a
  battle rifle primary left it. A Halo 3 role
  with weapons of its own (a zombie's sword, a VIP's magnum) keeps them.
  Left out, the game type's own weapons. An older server doesn't read it
  and plays the game type's own; a Halo 1 game never has it.
- **Later searchers** (chupathingyce #4128). The site may send the match
  taken again, the same `id`, with more `players` at the end: players who
  searched after it formed, filling its open places. The server takes them
  while the match waits or plays, if the playlist, map, game type, loadout
  and teams are the same, every player it holds is still there as it was, there are
  at most 16 places, and their players fit the game. Bots make room: they
  never take a reserved place, so each later player in the game replaces
  one. The status's `places` then says the new count, and the site stops
  sending it. Otherwise the server keeps the match it has and logs it. An
  older server ignores the match sent again, and its status has no
  `places`, so the site knows not to grow it.
- **Starting.** Once every reserved machine is in, or after 45 seconds with
  at least `min_players`. Fewer, and the match ends unplayed: its `result`
  says `"completed": false, "reason": "no_players"`, and the site puts its
  players back in the queue.
- **The result**: `{"id", "completed", "reason"?, "seconds", "team_scores"
  (or null), "players": [{"account", "slot", "team", "score", "kills",
  "deaths", "quit"}, or for one who never came {"account", "slot", "team",
  "arrived": false, "no_show"?: true}]}`. `no_show` only when the server
  waited the whole 45 seconds for that player, and never for one whose
  place stayed open while the game was full (not crowded) for 15 seconds
  in all: that player may have found no room.
  Each player's numbers are
  kept with the slot their machine was let in to. It stays in the status
  until `match_done`.
- **No addresses**: the site learns accounts and an invite, never where a
  player or the server is.

### Donated servers

An invite-only pilot: a community host runs one of our dedicated servers in
matchmaking mode on their own machine and gives it to a network's pool. The
network keeps everything players see and every record that counts: the
playlists, the bans, the results. The site runs it only with
`--donated-servers DOMAIN` (and `--matchmaking`); a server only with
`HALO_DEDICATED_DONATE` (that domain), `HALO_DEDICATED_DONATE_HANDLE` and
`HALO_DEDICATED_DONATE_INVITE` set (`server/docs/settings.md`),
beside `HALO_DEDICATED_MATCHMAKING`. Without them nothing below happens.

- **The server's status** adds `"donate": {"network", "handle", "invite",
  "build", "maps": {name: sha256 or "missing"}, "hashing", "game"?}`.
  `build` is its version, as `--version` prints it. `maps` holds the
  maps the site asked about (`want`), hashed a few megabytes a frame while
  the server is idle. `game` is its idle game's invite while it is not yet
  approved, for the site's reachability check; never once it is approved.
- **The site's answer** adds `"donate": {"state", "line"?, "want",
  "problems"}`. `state` is `pending` (every check passed, waiting for
  staff), `approved` (in the pool), `suspended`, `rejected` (a check
  failed: `problems` says which), `invite` (no good invite) or
  `wrong_network`. `line` is the one line each Chupathingy player is shown
  as they join, sent only while approved and only once staff approved the
  donor's handle. `want` names the maps of its playlists.
- **The checks**: the network named is the site's own; the invite is good
  and bound to this server (one server an invite, for good); the build is
  one the network takes; it is in matchmaking mode with playlists of one
  game, not only ranked ones; Halo 2's and Halo 3's set of files is its
  playlists'; it has every map, and each map's SHA-256 is the network's
  reference for that set; and the site's probe reaches its game (how long
  the host took to answer is kept beside it). An approved server that stops
  passing them is suspended at once.
- **What it takes**: only matches of the playlists it names that are not
  ranked; a server not approved takes none. Its matches are kept as any pool
  server's, marked as played on a donated server so that they can be left
  out of ranked and records.
- **Bans**: an approved donated server is sent the network's open play,
  matchmaking and lock bans for its game with its shared bans
  (`shared_bans`, list `network`), and the site refuses those players'
  searches as it does for every pool server.
- **On the server**: its welcome (`welcome`, `HALO_DEDICATED_WELCOME`,
  `sv_welcome`) is the network's line alone, and players' addresses in its
  join history, combat log and (with `HALO_LOG_ADDRESSES`) its log are
  masked to their last part (`203.0.113.x`).

Left for later: donating to a network other than the one that gave the
invite, players' signed reports of a match, the public roster of the
network's servers, and donors' own pages.

