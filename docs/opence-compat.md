# The OpenCE compatibility wire

Chupathingy plays with OpenCE's players as a peer: our clients join their
hosts, and their clients join ours. Until now that support grew piece by
piece: a signed Delta table row widened a build's window, each version's
layout was a special case, and each behavior change got its own code. From
0.9.3 it is one thing, the OpenCE compatibility wire, with one interface:
`source/networking/opence_wire.h`.

Delta-to-Delta play is Delta's ([docs/delta](delta/README.md)). The
compatibility wire is the edge where our machines meet OpenCE's. Nothing new
of ours rides on it: our own features still go over Delta, and what OpenCE's
clients see from our hosts doesn't change unless a host turns on one of
their rules.

## What it owns

| Part | What it is | Where |
| --- | --- | --- |
| Version window | the OpenCE numbers our clients join (minimum to maximum) and our hosts announce | `delta_legacy_minimum`, `_maximum`, `_announce` (`halo_port_limits.h`), widened by the signed table |
| Per-version layouts | what a host of each number sends: record sizes, message kinds a client drops, the join request's tail, header bytes, unit state parts | `port/linux/game/network_rules.h`, built in, plus the table's `layouts` facts |
| Join features | OpenCE 45's negotiation: the advertisement flag 0x08 and the feature bits in the join word | `opence_wire.c` |
| Optional rules | rules an OpenCE host can turn on for a round, which a client must play the same way | `OPENCE_WIRE_RULES` in `opence_wire.h` |
| Admission | which machines a host takes for a round that needs a rule | `opence_wire.c` |

The version window and the layouts already existed and stay where they are.
The compatibility wire's header names them as its parts, and new OpenCE work
goes through it.

## Join features (OpenCE network version 45)

Version 45 changes no message, record or size. It adds a way to offer
optional features:

- A host that reads feature bits sets flag 0x08 in its advertisement's flags
  byte (reserved byte 2). It does this even when it advertises 43 or 44.
- A client sends feature bits in the top two bits of the join request's
  16-bit version word, and only to such a host. Bit 14 (0x4000) is UTF-8 chat
  and bit 15 (0x8000) is enemy vehicle entry. With any bit set, the number is
  exactly 45.
- The host masks the bits off only when the rest is 45. A 43 or 44 with a bit
  set isn't taken.

What this build does:

- **As a client**, it plays enemy vehicle entry and UTF-8 chat. To a host
  whose advertisement has 0x08 it sends `45 | 0xC000` (0xC02D; to a host of
  46, `46 | 0xE000` with lobby status). To any other host it sends the
  host's number alone, as before (`opence_wire_join_word`).
- **As a host**, it always sets 0x08, a player's host and a dedicated
  server alike, while it still announces its own number (44 today). OpenCE's
  clients of 45 then offer their features in a join word of 45, which it
  takes while it announces 43 to 45, and it keeps each machine's features.
  UTF-8 chat (bit 14) decides how the chat bridge sends that machine its
  lines (below); no one is refused for it. Enemy vehicle entry (bit 15) only
  matters in a round the host turns the rule on for, which only a dedicated
  server's operator can do ("Hosting a rule").

### UTF-8 chat

A chat line's 64-byte text field (the round's chat and the lobby's) holds
UTF-8 from OpenCE's version 45, to a machine that takes it: a host takes it
when its chat settings set flag 0x08, and a client when it offered bit 14
in its join. Anyone else gets ASCII, as before.

- Our hosts set the flag, and send each OpenCE machine that offered bit 14
  its lines as UTF-8; the rest get ASCII (`delta_chat_bridge_to_ascii`:
  accents dropped, anything else `?`).
- Our clients offer bit 14, send UTF-8 to a host whose settings set the flag,
  and ASCII to any other.
- Text read from OpenCE is checked as UTF-8 (`delta_chat_bridge_clean_utf8`):
  an invalid byte or sequence, a control and `|` each become `?`, and it is
  cut to 63 bytes where a character ends.

## Lobby and listings (OpenCE network version 46)

Version 46 changes no message, record or size either. Its hosts advertise
44 by default, so OpenCE's clients of 44 and 45 still find and join them.
What it adds is optional:

- **Advertisement flag 0x10** (preview): the host answers a roster preview
  of a game in progress (datagrams 126 and 127) and reads bit 13 (0x2000) of
  the join word, lobby status (distributed messages 111 and 112). A client of
  46 sends `46` with bits 13 to 15 only to a host that sets 0x08 and 0x10, or
  0x08 and advertises 46. To 0x08 alone it sends `45` with bits 14 and 15, as
  a client of 45 does.
- **The public listing's stamp** (the 8 bytes after the game type's text):
  byte 1 is the population's format (1: the players byte counts people and
  byte 2 the bots), byte 3 the map's format (0 not said, 1 Xbox, 2 Custom
  Edition, 3 MCC). Written whatever number the host advertises, never in a
  tombstone. OpenCE's 46 browsers turn away a listing whose people and bots
  are more than its most players, or whose most is 0 or over 128.

What this build does:

- **As a host**, it sets 0x08, and 0x10 in the lobby (lobby status,
  below) and while a game it accepts late joins to is under way (roster
  previews, below). Its listing says its bots apart (the multiplayer
  bots' and a dedicated server's, the machines Delta's roster marks with 0x08)
  and its map's format, when people and bots fit; otherwise the stamp stays
  as before (`p2p_set_game_population`).
- **As a client**, it offers `45 | 0x8000` to a host with 0x08, and
  `46 | 0x8000 | 0x2000` to one with 0x10 as well (lobby status, below). The browser reads the stamp: a listing that says its bots
  is shown with people and bots together, its bots on the game's details; a
  count that doesn't fit is kept, its bots unknown.
- A host advertising 46 is joined by the signed table's row (maximum 47,
  layout `"46"` = `"44"`).

### Lobby chat and lobby status

OpenCE's builds chat in the lobby between rounds (from their build of
2026-12-14, whatever the network version), and their 46 hosts send lobby
status. Both are distributed messages of one entry, sent reliably over the
sender's stream with a header of no tick and no checkpoint (the header's 4
further bytes, the epoch, 0). Our side of each is in the compatibility layer:
the chat in the chat bridge (`delta_chat_bridge.h`, `chat.c`), the status in
the wire (`opence_wire.h`), both reached through
`network_distributed_lobby_message`.

- **Lobby chat** (108 a line up, 109 a line down, 110 the host's settings):
  the round's chat entries (68 and 4 bytes), a line's player its place in
  the network game's list. The host sends its settings to every client every
  3 seconds; the settings' flag 0x04 says the byte after them is the machine
  running the game, and a line's flag 0x08 marks its speaker as playing
  there. Their clients say nothing before the settings come.
  - A host of ours sends its OpenCE machines its settings in the lobby and
    the lobby's lines as 109, and takes their 108 with the same checks as a
    round's line (the player one of that machine's, budget, mute, text, the
    host's mode and filter). Delta machines hear the lines over Delta.
  - A client of ours with an OpenCE host takes 110 and 109, shows the lines
    in the lobby, and says its own as 108 once the settings allow it.
- **Lobby status** (111 the host's, 112 the answer), only on a connection
  whose join word set bit 13: once a second the host sends its sample time,
  each machine's round trip in milliseconds (128 of them, -1 not known, at
  most 999) and its co-op extra enemies (a percent a player, 25 to 200, or a
  multiplier, 2 to 32); the client echoes the sample time.
  - A host of ours sets 0x10 in the lobby and while it answers roster
    previews (below), takes `46 | 0x2000` with features as 45's features and the
    lobby bit, sends the status to those machines and times their answers.
  - A client of ours offers `46 | 0x8000 | 0x2000` to a host with 0x08 and
    0x10 (or 0x08 and 46 advertised), answers the status, and shows each
    machine's round trip under its name in the lobby.
  - Our READY (Delta's lobby state) has no counterpart in their status: an
    OpenCE player still counts as ready, as before.

### The shield look permission (OpenCE 1.1.0c)

OpenCE's 1.1.0c (build-640, still network version 46) adds one optional
message and nothing else on the wire: distributed message 113, the host's
permission for each player's own shield look. Their players choose Classic
(the stock look, the default) or Enhanced; in a network game a client draws
Classic until its host allows otherwise. Co-op and games that aren't network
games always allow it. It has nothing to do with message 91's glow, light
show and overshield.

- **The message**: host to client, reliably over the stream, never a
  datagram, sent to a machine when it reports ready and to everyone when it
  changes. 12 bytes like 90 and 91: the header of one entry, a 16-bit value
  (1 allowed, 0 not) and 16 bits of 0. Any other value is dropped.
- Their hosts send it to every client, ours included, whatever the join word
  said. A host that never sends it allows none.
- **A client of ours** reads it (`network_rules_shield_look_read`), keeps the
  value for the game (`opence_wire_shield_look_allowed`: back to "not
  allowed" at each new game) and logs it when it changes. Builds before
  0.9.3a drop it as a kind they don't know, with one log line a run, which
  does no harm. A player who picks Enhanced (`display.shield_look`) sees it
  only where the host allows it.
- **A host of ours** sends it too (`network_rules_shield_look_write`, the
  same 12 bytes): when a client reports ready, to everyone when it changes,
  and again at each new game. It goes only to machines that joined with the
  lobby bit (0x2000 in the join word: OpenCE 46 and our own clients), so a
  Legacy 44 client never sees a kind it doesn't know. The value is
  `network.allow_shield_look` on a player's host and `allow_shield_look` on a
  dedicated server, both off by default: Classic, the Xbox's look, for
  everyone until the host says otherwise.
- No wire ID and no table change: a machine that reads it and one that drops
  it play the same game.

### OpenCE 1.1.0d to 1.1.1a (build-642 to build-695)

Still network version 46, hosts still advertising 44. Every change on the
wire is optional and needs no new wire ID or table row:

- **Kill feed policy** (1.1.1): distributed message 114, host to client,
  shaped like 113 (1 lets each player's own setting show a feed of
  everyone's kills, 0 turns it off). Our kill feed (`display.kill_feed`)
  honors it: a client of ours takes 114 from its host alone, reliably and
  whole (`network_rules_kill_feed_read`), and goes by its own setting until
  the host says, or when the host never does. Our hosts send it as they
  send 113, when a client has loaded and when it changes, and only to the
  machines that joined with the lobby bit (`network.kill_feed`, a dedicated
  server's `kill_feed`, both on by default). Builds of ours before it drop
  114 unread and unlogged.
- **Killed by an AI enemy** (1.1.1): a dead player's state sets bit 4 (a
  living player's shield-depleted bit) when no player's biped killed them,
  and the killing blow sets flag 3 of its kill flags, for the bystander
  feed. Ours reads and sets both the same way (`_distributed_unit_killed_by_biped_bit`,
  `_damage_event_killed_by_biped_bit`). A build before ignores them: it reads
  a dead player's state without bit 4 and a blow's flags 0 to 2 only. The
  bits change no message's size or layout; a death no AI dealt sends the
  same bytes as before.
- **Vehicle boost pushes** (1.1.1): the host marks bit 4 of a damage
  aftermath event's kill flags so their driver's client predicts the push.
  Our clients read kill flags only on killing blows and static targets.
- **Looping sound stops** (co-op): their host may send a stop again under a
  fresh event number. Our clients take it as any other event.
- **Custom Edition maps with punctuation** in their file names: their
  clients now take names like `custom_maps\bob's map`. Ours already did
  (`network_game_client_map_name_is_valid`), both ways.
- Map sharing's Community Maps choice, MCC Custom Edition resource maps and
  the rest are on the joiner's machine or inside the map sharing exchange
  as before.

### Headhunter, Multi-Hill King and starting grenades

- **More than one hill.** An OpenCE host playing King of the Hill with more
  than one hill at once (its Multi-Hill King, and 46's Headhunter, mode 4 on
  the King engine, with two hills) sends its King state with 20 more bytes
  after the plain state: the number of hills past the first (4 bytes, 0 to
  4), then 4 hill ids (4 bytes each, unused ones 0), little-endian. A client
  of ours takes the state at the plain size or the plain size plus 20
  (`opence_wire_king_state_plain`), reads the plain part as before (scores,
  the hill, the game's end), and finds each hill in the block by its id as
  it finds the first: it draws each one, marks it as a goal, and counts a
  player in it as on the hill. Before this, such a state was refused whole,
  so the host's King scores and its game over never came through it. Our
  hosts never send the block, so this is no new wire.
- **Headhunter** (mode 4 on King, [modes.md](modes.md)) is played: our
  machines read each player's skulls from the bytes of who is on the hill,
  show the hill's skull marker in view only (goal radar 3), and show
  skulls as the score. Our host plays one hill, so released Chupathingy
  builds, which refuse the block, keep the scores.
- **Starting grenades** (bytes 39 and 40 of the 44-byte gametype options:
  0 for the game's usual count, else the count plus one) are the host's
  alone: it gives them at a spawn, and the counts reach clients with the
  unit's state. A client of ours folds those bytes out of the record and
  clears them in its own copy of the further options (bytes past the ones
  it knows are always cleared). Our hosts send them as 0.

## Enemy vehicle entry

OpenCE 1.0.9's gametype rule "ENEMY VEHICLE ENTRY" (off by default): with it
on, a player may take an empty seat of a vehicle an opponent rides in.

- Every seat kind alike: driver, gunner, passenger.
- An occupied seat stays refused, whoever is in it, friend or foe.
- Only vehicles. A unit that isn't a vehicle keeps the stock rule.
- Only a player's unit entering is affected. AI entering is as stock, and
  pressing action at an AI's seat still tries the stock eviction. Nothing
  ejects a player.
- In free for all, everyone else is an opponent, so any empty seat of a
  vehicle may be taken.
- Never in the campaign or co-op, the editor or a film, or with no game
  engine running.
- In a network game, every machine plays the host's decision for the round:
  bit 4 (0x10) of the network game's `cooperative_flags`, which the host
  rewrites as each round starts. A client never goes by its own gametype.
- In a local game, the gametype's universal flag bit 7 decides (0x80 of the
  byte at 0x20 of the 0x68-byte game variant, as a gametype saved by
  OpenCE's build has it; bit 6 is their vehicle riding, kept but not
  played).
- OpenSauce maps get no exception of their own: their seat rules decide, as
  before.

In code it is one exception in `unit_can_enter_seat` (`source/units/units.c`):
the refusal for "an enemy sits in this unit" is skipped when the rule is in
play and the target is a vehicle. The host and the client run the same check,
so the action prompt and the host's answer agree.

Why it matters: an OpenCE 45 host with the rule on refuses every client that
doesn't offer bit 15, with "version too old". Before this, our players were
turned away from those games and no update could help them.

### Hosting a rule

Only a dedicated server hosts the rule. A player's host never does, whatever
its gametype's flag says: its rounds play stock (it still sets 0x08, as every
host of ours does, and never refuses anyone for a rule).
The operator turns it on with a game type's `vehicles.enemy_vehicle_entry`,
or with the server's `enemy_vehicle_entry_override_gametype` and
`enemy_vehicle_entry` settings (both off by default), which take the place of
the game types' rule from the next map. A host with the rule:

1. Decides the rule as each round starts, before the first settings go out:
   the override's value if set, else the gametype's flag; never in co-op.
   It writes bit 4 and keeps it for the round, late joiners too.
2. While the rule is needed now (in the lobby, the next round's decision;
   loading or playing, the round's bit), advertises 45 (with flag 0x08, as
   always), whatever it announces otherwise.
3. Takes a join word of 45, with or without feature bits, while it announces
   43 to 45, and keeps each machine's features (as every host of ours does).
4. Refuses a join without bit 15 while the rule is needed now ("version too
   old", OpenCE's refusal 0), direct joins and late joins alike.
5. As a round with the rule starts, drops every joined remote machine that
   didn't offer bit 15, and waits up to 2 seconds for them to go before
   sending the round's settings. The host's own players stay.
6. With the rule off, it advertises its own number and admits as any host
   of ours does.

This drops older Chupathingy builds and our consoles too, as OpenCE drops
their own older clients. A Delta notice for them would be nicer; for now
they get "version too old".

## Adding a new OpenCE version

Follow [the bump playbook](delta/versioning.md#the-legacy-number) and
classify the change first. A clean-room spec comes before any code; the
implementer never reads their source.

- **Data** (a new number, a longer record, a message kind we can drop, a
  join tail): a signed table row. Widen the wire's `maximum`, and add a
  `layouts` fact if the layout moved. No game release, no console builds.
- **A new join feature or optional rule** (behavior): a row in
  `OPENCE_WIRE_RULES` (its join bit, round bit, gametype bit and first
  version), its game code behind `opence_wire_rule_in_play`, the feature in
  `HALO_PORT_JOIN_FEATURES`, and a new `DELTA_WIRE` with a
  `DELTA_WIRE_COMPATIBILITY` row so older wires still play. Then a release
  and console builds.
- **A breaking change** (an existing message changes): code in
  `network_rules.c` keyed by the version, a new wire, a release.

Offer only features we really play. OpenCE's host takes bit 15 as a promise
to play the rule.

## The signed Delta table

The table is how data changes reach released builds without a release
([versioning.md](delta/versioning.md#the-signed-table)). It holds one row per
wire. A new wire starts with no row, and without one its hosts announce
`DELTA_BUILT_IN_HOSTING` (41). So publish the new wire's row (announce,
minimum, maximum, requires, layouts) before the release goes out. Join
features don't depend on the table: they're keyed by the advertisement's
flag, not a number.

## Consoles

Consoles compile all of `source/`, so the compatibility wire comes to them
with no build list change. `opence_wire.c` and `opence_wire_game.c` use only
the game's own headers and `halo_port_limits.h`. A console that reads
advertisements (Delta on) sends the feature bits to a 0x08 host. One that
doesn't keeps sending the plain number. Either way it plays enemy vehicle
entry when its host turns it on. Console builds of the new wire need a
release, as any wire change does. Older console builds keep playing with
every host of ours while the rule is off: they read no advertisement flag
and send the plain number, which every host of ours takes.

### Roster previews

A client of 46 looking at a game under way whose host sets 0x08, 0x10 and
0x02 (in progress) asks the host for its players before joining. The
datagrams are 254 bytes with the packet type last, from the client's port
(5151) to the host's (5150); every number little-endian:

- **126, the request**: the host's advertised nonce (8 bytes, the host
  answers only its own), the client's challenge (8 bytes, echoed), and the
  first row wanted at byte 244.
- **127, the reply**: the nonce and challenge, the minutes played, 8 rows of
  28 bytes (the name, 12 UTF-16 units ending in 0; the ping, -1 not known;
  whether the player is on Blue; whether they speak), then the first row,
  the total, how many are on Red, the host's row (8 for none on the page),
  co-op's difficulty, friendly fire and extra enemies, the version (46) and
  the type. Red's players come first, then Blue's.

Their client asks again each second, a page at a time 200 milliseconds
apart, and gives up after 3 seconds without an answer.

- A host of ours (player host or dedicated server) answers 126 while it
  accepts late joins to the game under way, at most once every 200
  milliseconds a sender, with the host's own player marked and each
  machine's round trip. An OpenCE client's game lobby then lists our
  players by team before joining, as it does an OpenCE host's.
- A client of ours asks a host of 46 (or ours) the same way for the game the
  lobby previews, and lists the host's players and teams, the host marked,
  over the totals the listing gave. The answer is taken only from the host
  asked, with the nonce and challenge sent, and its rows checked as their
  client checks them.

### Chat at the carnage report

OpenCE's carnage report is the round's postgame (the game still in
progress, the screens joined), and their clients chat there with the
round's chat (87 up, 88 down, 89 the settings). A host of ours takes a line
up from a loaded machine at the postgame, with the round's checks, as their
hosts do, and sends its lines down as in the round. A client of ours with
an OpenCE host already chats there both ways.

A line's sender is the player who said it, also from a split screen: the
second player's line goes up under their own place in the network game's
list, in the lobby, the round and the postgame, rather than the machine's
first player's.

## Tests

The Legacy wire's tests run on every pull request, in their own step
(`.github/actions/linux-tests`, "Legacy wire"): a change that breaks Halo 1
with OpenCE's 44, 45 or 46 fails its pull request.

- `tools/test_legacy_wire.py`: a game with each Legacy number, both ways
  (this build joining their host of 44, 45 and 46, with the built-in
  maximum and the published table's, and their client of each joining this
  build): the join request and its version word, the host's answer, 44's
  settings record in its pieces, a game update each way, a chat line each
  way (UTF-8 where the join offered it), the client's and the host's leave.
  Each message is the game's codec's, sent over a UDP socket on 127.0.0.1
  and read back at the other end (`tools/tests/legacy_wire_loopback.c`).
  The Legacy side is written from this page, not from their code. It also
  runs `tools/test_network_messages.py`: every message's bytes against
  upstream's table. It doesn't play the connection layer, a map or a real
  OpenCE build: the cross-play gate does that (the command repository's
  `crossplay.yml` with `tools/crossplay_test.py`, on the Linux test box).
- `tools/test_opence_wire.py`: the rules alone (join word both ways,
  admission, the seat rule, the rules table), the
  join request's bytes on the wire, and checks that the client and `units.c`
  go through the wire, that every host advertises 0x08 (and 45 only while a
  rule is needed), that only the dedicated server and the network test turn
  hosting on, and
  that the round bit is written before a round's settings go out.
- `tools/test_opence_wire.py` also checks the King state's sizes (the
  plain state, and the plain state and a block of hills; nothing else), and
  `tools/test_host_fuzz.py`'s `king_state` target fuzzes them.
- `tools/test_opence_wire.py` also builds the roster preview's bytes,
  round trips them, turns away bad requests and replies (rows past the
  total, a wrong team, a name without its end, control characters) and
  checks that hosts answer 126 and advertise 0x10 while they do.
- `debug.network_test_preview` (`HALO_NETWORK_TEST_PREVIEW`): a joining
  network test looks at the game under way for that many seconds first and
  writes the host's roster preview to the log.
- `tools/test_opence_wire.py` also reads the shield look permission (113:
  allowed, not allowed, and each malformed form dropped) and checks that a
  host's 113 reaches its reader before the unknown-kind path, and that our
  own 113 is the same bytes as OpenCE's.
- `tools/test_shield_look.py`: Classic by default, the host's permission,
  113 only to machines with the lobby bit, the recharge flare's timing and
  the stock noise's hashes.
- `tools/test_opence_join_features.py`: the join word to hosts of 42 to 46
  without the flag, 45 and 46 played by 44's layout.
- Cross-play matrix, black box, on our Linux test box in network namespaces
  (loopback only; nothing touches a live server), against OpenCE's 45 build:

| Host | Client | Expected |
| --- | --- | --- |
| OpenCE 45 dedicated, enemy vehicle entry on | this build | joins and plays, takes an empty seat of an enemy's vehicle |
| OpenCE 45 dedicated, enemy vehicle entry on | 0.9.2c | refused, "version too old" (known; fixed by updating) |
| OpenCE 45 dedicated, rule off | this build | joins and plays |
| OpenCE 45 player host | this build, 0.9.2c | joins and plays |
| this build | OpenCE 45 | joins and plays (it offers its features to our 0x08) |
| this build's dedicated server | OpenCE 45 and this build | both join and play |
| this build's dedicated server, the rule on | OpenCE 45, this build | both join (they offer bit 15) and play |
| this build's dedicated server, the rule on | 0.9.2c | refused, "version too old" |
| this build | 0.9.2c, and 0.9.2c hosting this build | joins and plays (old protocol kept) |

## Answered questions

These came back from a clean-room reading of their testing branch, no code:

- The gametype flag is universal flag bit 7, as above.
- A host found through an invite or Direct IP, with no advertisement, gets
  the plain number, as from OpenCE's own clients. If it has the rule on, it
  refuses with "version too old", and nothing retries.
- OpenSauce maps get no exception.

## Credits

Enemy vehicle entry was first made by biu788 for OpenCE, and the feature
negotiation by chester. Roster previews, lobby chat and the carnage report's
chat are based on work by chester and Guven (OpenCE), read under their grant
of 2026-12-05. Their defines in `halo_port_limits.h` come under
chester's grant. Everything else here was written from our own description
of OpenCE's behavior, without reading their code. Thanks to both!
