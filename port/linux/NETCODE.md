# Distributed netcode

The Xbox game plays system link in lockstep: clients send their input to
the host, the host sends every machine every player's input for each 30 Hz
tick, and every machine simulates the whole game from them, waiting for
each tick's update. A client therefore sees its own movement and shots a
full round trip late, and any machine whose simulation differs in the last
bit goes out of sync.

The native builds replace that (they no longer have the lockstep netcode)
with the model of later Halo engines (the "distributed" simulation of the
MonkeyNuts/Ares source)
with ideas from VALORANT's netcode articles, keeping the 30 Hz tick:

- **Every machine ticks on its own clock.** Nobody waits for anybody: a
  client no longer runs only the ticks the host has sent. A client's clock
  starts with the host's first game update and takes the host's time from
  it (at a game's start as at a late join), so every machine reads the
  game's timers alike.
- **Own player predicted.** A client drives its own player (and the
  vehicle it drives) from its local input at once. Remote players are
  driven by the inputs the host relays every tick, the latest one held
  until a newer arrives.
- **Actors driven.** Only the host runs the AI. Each tick it sends its
  clients the control its actors gave their units (how they move, where
  they face, aim and look, their trigger and buttons, their animation
  impulses) with the units' state, those near a client's players every
  tick and others less often; a client drives each unit with the latest
  it has, as it drives a remote player's, until it hears nothing of it for
  two seconds (`port/linux/game/network_actors.c`).
- **Co-op.** A network game on a campaign level with no game engine
  (Create Game's Map screen, its SINGLEPLAYER maps, over LAN and the
  internet) is co-op. Only the host runs the
  level's scripts and spawns players. `network_coop.c` sends the clients
  everything the scripts do that they would otherwise miss:
  - every tick: the cinematic, camera, screen fade, the HUD settings the
    scripts control (what is shown, the mission timer), the skip vote, and
    which teams are allies and friends (the scripts' allegiances, so the
    marines are the players' allies on every machine);
  - once each, numbered so nothing is applied twice: script sounds,
    chapter titles, help and objective text, "Checkpoint" messages, screen
    shake, nav points, custom animations on units and scenery, and units
    opening and closing (dropships' doors);
  - device groups (doors, elevators, switches; a client sets none itself,
    and its player's use of one is relayed to the host), and each device's
    position and power as it changes: a client puts its device where the
    host's is once that stops, or if they drift apart while it moves;
  - which named objects exist, so scripted creates and deletes match.

  Every machine follows the host's structure BSP: a switch is sent at once
  and reliably, and each client's input says which BSP it has loaded.
  Until a client has the host's, the host takes none of its players'
  movement and none of its loading zones, and after any switch no loading
  zone switches again until every machine has the new BSP (ten seconds at
  most). Only the host's crossing of a loading zone switches the BSP, and
  it brings every player to the host, however far behind, so no one
  running ahead or doubling back drags the team through the level (while
  none of the host's players are alive, anyone's crossing does); a client
  standing on a loading zone is told it waits for the host. A player
  outside the loaded BSP for two seconds, falling or standing on nothing
  at all (not on an object, such as an elevator in its shaft), is brought back beside
  the host, else a teammate. A dead
  player watches a living teammate (`coop_spectate.c`) and comes back
  beside one once it is safe. With everyone dead they come back where they
  were at the last checkpoint, without a revert. A mission the scripts fail
  with players still alive reverts to the last checkpoint on the host, as a
  skipped cutscene does (below); a client never reverts on its own. A level
  won ends the round as in multiplayer, and the next round is the
  campaign's next level.

  Cutscenes are skipped by vote: more than half the players must press
  skip. A client's vote says which of its players voted and how many it
  has, in what was the message's padding; an older client sends 0 there and
  counts as one vote, so the change takes no version. The host then reverts as single player does, but keeps its clock
  moving forward (the netcode depends on that) and moves the script
  threads' wake times along with it. The object, device and name syncs
  bring the clients up to date.

  The host's EXTRA ENEMIES (`coop_enemies.c`, `network.coop_enemies_mode`)
  give each squad of enemies a level places more of itself: PER PLAYER, a
  percentage of itself for each player past the first, to 8 times its size
  at most (more filled the clients' objects); STATIC MULTIPLIER,
  that many times itself for any number of players. They stand around its
  starting locations on free ground (the same floor, clear of crates and
  other actors, with room to stand), or where none is left on rings about
  them as before, and never take the actors a level needs for its own (the
  actor pool, `halo_port_capacity.h`, holds 1024). Riders a dropship has no
  seats for are kept, and placed beside its riders once they get out. Only
  the host runs the AI, so the clients see them as the host's other actors.
- **Host authoritative.** The host alone decides damage, deaths, spawns,
  pickups, scores and the game's objects; clients do not decide them but
  apply what the host sends.
- **Corrections.** The host sends each client the authoritative state of
  the players' units and the game's moving objects; a client moves its
  copies toward it, a small error half of the way each tick, a larger one
  at once, drawn gliding from where they were (a player's moved at once
  is on the teleporter it lands on, as a teleporter leaves one it sends,
  so the client's does not send it back). A client's own unit and
  vehicle are only corrected past a tolerance, so prediction does not
  rubber-band: the host tells the client which of the client's ticks it
  has its player at (its prediction come back), and the client compares
  that with where it had the player at that tick, not now, and moves the
  player by the difference, keeping what they did since. The host takes a
  client's player where the client says within a tolerance of its own,
  and no further from an anchor (one it took, a newer once a second) than
  a player moves in the client's ticks since, those no more than its own
  since and a little jitter (so the tolerance and the jitter are not gained
  again each tick); a player on foot moves across and up (and the host
  takes their velocity) no faster than twice as fast as they run and jump,
  or as fast as the host's own ticks sent its copy of them in the last few
  seconds or the flight they began then (an explosion's throw, which the
  client learns of a round trip late), whichever is more; down no faster
  than that and a fall from the highest the host has had them since they
  were on the ground; no more than 2 world units a tick, with a twentieth
  of a world unit a tick more for where they are; and no higher above
  where the host last had them on the ground than a jump takes them (as
  fast up as a jump or a run, the legs drawn up, and a world unit more)
  and a throw its ticks gave them, and in the air no higher than a thing
  thrown up at that speed falls to since (the ticks since the host's copy
  left the ground, less the client's round trip, half a second at most,
  and jitter): past it, the
  host's copy falls as its own ticks have it, so no one hovers, walks on
  air or comes down slowly. What the host's ticks sent its copy is
  its speed less as much as the velocity it took of the client was faster
  than the player goes of their own (and up, what its tick added but a
  jump's), so a client that says it goes faster (a copy said to hover and
  fall, gaining the host's gravity each tick) gains nothing by it. A
  teleporter, which moves the host's own copy too, starts afresh. On a
  moving elevator the host takes only where a client's player is across,
  not how high: the client's elevator follows the host's (co-op's device
  sync), so its player's height reaches the host a round trip behind the
  host's elevator, under its floor going up, where the host's copy would
  fall through it. Each machine's elevator carries its own copy up and
  down, and they meet where it stops.
- **Shooter's hits.** A client reports what its own players hit; the host
  checks the report (the player's, a weapon they carry, fired from within
  its reach, the target where the host had it when the shooter saw it, a
  clear line to it, no faster than weapons fire) and deals the damage.
  What the shooter saw hit, hits.

A host's game advertisement says that it plays this netcode. A client does
not join a host that does not (one of network version 4 built before the
lockstep netcode was removed, set to play it): it tells the player why.

## Versions

The native builds' network code has a version, an unsigned 16-bit number
(`HALO_PORT_NETWORK_VERSION` in `port/linux/include/halo_port_limits.h`),
raised with any change to what the machines send each other. A host puts it
in its game's advertisement (reserved bytes that hosts built before there
was a version send as zeros, so they are version 0). A client does not join
a host of another version: it shows a message box that says which of the
two is newer, with both versions ("update the game" or "ask the host to
update"), and stays in the list of games. Version 1 was the first of this
netcode; version 2 lets a machine join a game in progress; version 3 puts
each player in its slot of the host's player list on every machine;
version 4 plays the European (PAL) maps as the North American ones
(`port/common/content/game/pal_tags.c`); version 5 corrects a client's own player
against where it had them at the tick the host has them at, and checks
what the machines send each other more closely; version 6 sends a unit's
state and a player's input without the parts that are their defaults, fills
each datagram, sends damage and pickups only to the machines they concern,
stamps a hit with the host's tick the client had heard of, and checks hits
and a client's own player's moves more closely; version 7 sends with a
killing blow its killer's score after it, and with a body's state that it
is dead; version 8 is the first whose clients play by the host's rules
(below), so a build without them joins no host of it; version 9 tells
every machine of a player the host dropped for cheating, each client
tells the host its Discord user, and a machine's join request carries its
hardware id; version 10 sends every player's ping for the scoreboard;
version 11 sends with the game's settings its gametype's PC options;
version 12 plays the campaign together (co-op, above), drives the host's
actors on its clients and sends the flinches and deaths the host picked;
version 13 drives up to 1056 of the host's AI units on its clients (co-op's
extra enemies), where 12 drove 288; version 14 sends co-op's device positions
and its units opening and closing; version 15 sends co-op's allegiances with
its presentation, a message of another size; version 16 has a client's input
say which structure BSP it has loaded (co-op); version 17 breaks the host's
glass and destructible scenery on every machine (and takes a client's hits on
scenery), sends the cluster a co-op cutscene keeps active, and leaves a
failed co-op mission's revert to the host; version 18 sends with an object
the bitmap of its shaders it draws with when its actor variant set one (co-op:
the Elite major's and commander's armor); version 19 sends with the game's
settings whether co-op's players collide with each other (Server Setup's PLAYER
COLLISIONS: each machine's players then pass through the others'); version 20
lists a public game with a password with its invite's token sealed with the
password's key (`p2p_lobby.c`), a listing of another layout; version 21
sends each killing blow again reliably and an object come to rest three
times (a client waits for a player's blow before its body dies without one),
and switches co-op's BSP on the host's crossing alone; version 22 names a
Halo Custom Edition map `custom_maps\<name>` in the game's settings, and a
client without the map it names is told which map it misses and where to
put it; version 24 sends the gametype's PC vehicle set, with which every
machine places all of the map's vehicles; version 29 (OpenCE's build-206)
names a Custom Edition map by its own name (`custom_maps\hugeass`) and puts
which version of it the host plays in the game record's map version: the
first 32 bits of the map's whole-file hash (BLAKE2b of a label, the file's
size and its 256 KiB pieces' hashes, `port/linux/src/map_archive.h`), read
big-endian, 1 for 0, where versions 23 to 28 put the map's header checksum.
A client plays its file of that name and version, or one named for its hash
(`hugeass_0e2b3ee4.map`, a download beside another version of the name),
and still takes an older host's header checksum and the hashed level names
(`custom_maps\hugeass_0e2b3ee4`) its map sharing gave
(`port/common/content/game/map_families.c`, `map_family_find_version`). A host hashes
a map once a run, when its game is put on it.

Version 30 carries the riders of an elevator by its node's movement of the
same tick (sampled before the machine updates, applied after its node
matrices are made: they were carried by the tick before, and went the wrong
way on the tick an elevator reversed), takes a stopped elevator the unit
stands on as riding it (the host takes only where the client's player is
across, not how high), and has a client discard the height of the host's
correction on the elevator it was recorded on up to 4.0 world units; version
31 sends the pregame keep-alive as the 4 bytes its field list always had (the
last two 0, not the sender's stack), drops a datagram stamped more than 450
ticks (15 seconds) from the latest taken from its sender (over a sender's
stream any stamp is taken, and a far one moves the latest), takes
client_ready, client_identity and hit reports from a client's stream alone,
and lets a second game on one computer play (a client takes another port if
the client port is in use; the host answers a machine at the port its
datagrams came from); version 32 adds the host's policy on aiming assist for
the mouse and keyboard: message 90 (12 bytes: the header, a 16-bit 0 or 1,
16 bits of 0) to a client when it has loaded and to every client when the
host's `network.block_mouse_aim_assist` changes, which a client honors by
turning the view's magnetism off for a player aiming with the mouse; a
client is blocked until a host of 32 or later speaks, and a host never takes
the message. A client's input entry says in its third byte (padding before)
whether its player plays co-op without friendly fire; this host reads it and
decides friendly fire by its own setting. Messages 87 to 89 are OpenCE's
text chat, which Delta chat bridges (`docs/delta/peer.md`, Chat): a build without
them drops them as unknown, so they take no version of their own.

Versions 33 to 41 are OpenCE's, which this build's clients play by the
version the host advertised (`network_rules_of_version`; a host not known
plays by the older rules). Its hosts announce the built-in 32, or the newest
number the signed legacy table proves for hosting (docs/delta/versioning.md,
"Auto-announce"). Version 33 adds a
second bit to the settings' co-op byte (bit 1: the players' hits do their AI
allies no harm), which only a host acts on. Version 34 changes no message:
scenery and devices that are a shield alone (Rat Race's energy shields, a
Custom Edition map's tripmines) are static targets too, which a client
reports its hits on and applies the host's events to; a client runs the
shields of static targets itself (no host sends them); a client reports no
damage whose owner object is a static target (a tripmine going off, which
the host deals); and a host's event naming an index that is no object on the
client, the host's copy of one made during play, is applied to the client's
nearest static target to the damage's origin, within its bounding sphere and
2.0 world units (and an area effect's cutoff radius). Version 35 grows the
gametype's PC options from 0x1C to 0x2C bytes (OpenCE's SWAT, Infection,
Gun Game and Hardcore), so the settings record is 13,136 bytes at the
network's slots, not 13,120: a client takes the size by the host's version
(either, from a host not known), makes a newer record the older layout
before anything reads it, and sanitizes the 16 further bytes
(`network_rules.c`). A game that plays one of those game types is left, and
the player told which, as this build doesn't play them yet. Version 36 adds
message 91, the host's shield effects (12 bytes: the header, a 16-bit 0 to 5,
16 bits of 0), reliably from the host; a client takes it and draws stock,
the only shield look this build has. Version 37 puts a game's kind (an OpenCE
game type in the low seven bits, Hardcore in bit 7) in a byte that was zero:
the advertisement's fourth reserved byte and the first byte of the internet
listing's stamp. Our readers take any value there (the listing's signature
covers the stamp as sent) and the game list names the game types this build
doesn't play, marking them like a game of a newer build; our own hosts send
a stock game's kind, 0. Version 38 lets message 91 carry 6, each machine's
own look, which this build draws as stock too. Version 39 marks a dedicated
server's game: the advertisement's flag 0x04 and the internet listing's flag
32. Version 40 makes the client's join request 234 bytes longer after the
hardware id; this build sends those bytes as zeros to a host of 40 or later
(`network_rules_join_request_extra`), and the plain request of 0x70 bytes to
an older one. Version 41 adds a refusal 13 (too many machines from one
address), lays out the vote messages 78 and 79 anew, and adds 94 and 95 (map
votes); this build drops all four unread, and its hosts tell an OpenCE player
who votes, the first time in a game, that the host has no votes. Refusals 8 to 13 are said
plainly to the player. Versions 42 to 44 are built in from wire `chupa-43a` (44, OpenCE's
build-355, is 43's layout under a new number: `chupa-44a`), and later ones
are played by a signed table's layout facts, generic ones from
`chupa-43a` (`docs/delta/versioning.md`, "Layouts"): a version word in the join request, more bytes in every
distributed header (a checkpoint epoch, with the host's boundary message
before its objects and at each co-op revert), unit state parts a reader
passes over, and the height of a vehicle's up that throws its riders. A
game whose version's layout has none of them plays as before.

Version 45 (OpenCE 1.0.9) changes no message, record or size: it is 44's
layout and rules. Its hosts set the advertisement's flag 0x08 (also when
they advertise 43 or 44), and only to such a host does an OpenCE client of
45 set feature bits in its join request's version word: bit 14 for UTF-8
chat, bit 15 for enemy vehicle entry. A host of 45 reads the number with
those bits masked off (`HALO_PORT_JOIN_VERSION`) and records the features
for that connection. A plain 43, 44 or 45 offers neither. From wire
`chupa-45a` this build plays enemy vehicle entry, not UTF-8 chat, through the
OpenCE compatibility wire (`source/networking/opence_wire.h`,
`docs/opence-compat.md`): to a host whose advertisement has 0x08 its clients
send `45 | 0x8000`, and to any other host its number alone. When the host
turns the rule on for a round (the network game's `cooperative_flags` bit 4),
a player may take an empty seat of a vehicle an opponent rides in. Its hosts
always set 0x08 and take a word of 45 with feature bits while they announce
43 to 45, so OpenCE's clients of 45 offer their features; UTF-8 chat is
masked off (read as not offered). Only a dedicated server turns the rule on,
and only then does a host advertise 45 and refuse a join without bit 15
(`tools/test_opence_join_features.py`, `tools/test_opence_wire.py`).

A host plays by the number it announces (`delta_legacy_announce()`: the
built-in one, or a legacy table's), which is the number of every OpenCE
machine in its game, as they join only their own. From 34 a host takes
scenery and devices that are a shield alone as static targets (their hits
reported, their damage sent to every machine), finds the nearest of its own
static targets (within its bounding sphere and 1.0 more) for a client's hit
report on an index that names none of its units, weapons, equipment or
static targets (a tripmine each machine made at an index of its own), and
deals a static target's own damage (a tripmine's going off) itself for the
machines whose players no longer report it: OpenCE's of 34 on, and Delta
machines that take 35's record from it; an older build's report is still
taken, so it is never dealt twice. From 35 the game settings record is 16
bytes longer (13,136: the gametype's options 0x2C bytes, OpenCE's own game
types' bytes; this host plays none of them and sends their defaults), and a
machine takes only the size of its version. An OpenCE machine takes the
announced number's; a Delta machine the record of the older of its HELLO's
number (the newest it plays, `DELTA_LEGACY_NEWEST`; builds before 36 said
32 or older there) and the host's. A Delta host that announces 35 or later
therefore holds a joining machine's record until its HELLO comes, or the
handshake's 4 seconds are over (an OpenCE machine); the size is then that
machine's while it is connected; the game does not start while a machine
waits for its record, and a machine joining it in progress is started once
its record has gone. Under 35 every machine gets the older record
at once, as before. From 33 a host sets co-op's second bit from
`network.coop_ally_friendly_fire` (on by default: the players' hits harm
their AI allies, as OpenCE's default) and honors it: with the bit set, a
player's hit on a unit that is no player's does it no harm in network co-op
(`game_engine_friendly_damage`); the AI's own hits on its allies are the
game's, as ever. From 36 a host sends message 91 (shield effects), as it
sends message 90: to a client when it has loaded, and to every client once
each game: stock (0), or from 38 each machine's own look (6), as this build
draws no glow or overshield of its own. From 37 the advertisement's fourth
reserved byte (the game's kind) is 0, and from 39 a dedicated server sets
the advertisement's flag 0x04 and the internet listing's flag 32 (OpenCE's
dedicated flags). A Delta host's own bytes are the Delta tag at the reserved
bytes' tail (docs/delta/peer.md, "The advertisement"). For released clients a
dedicated server that hosts with Delta also sets 0x04 and, in a game that
is not Slayer, writes the old layout's major and slot from byte 3, where
OpenCE names no kind (docs/delta/peer.md, "The transition").

A host never checks a joining client's version: the client reads the
host's from its advertisement and joins only a version it plays with. That
is its own, or one of a range (HALO_PORT_NETWORK_VERSION_MINIMUM to
HALO_PORT_NETWORK_VERSION_MAXIMUM, halo_port_limits.h) of versions that
differ from it only in messages the other machine drops, not knowing them,
or whose rules it plays by the host's version (above). This build has
version 32 built in and joins hosts of 11 to 45: back to version 11, the
newest breaking one, and one past the newest it knows (44), which it
presumes additive. A signed legacy table widens the range without a
release (docs/delta/versioning.md, "The legacy number"). The game browser lists the
range's games.

`port/linux/network_format.txt` records the wire format of the current
version (`tools/network_format.py`): `test_linux_port.py` fails when the
sources' messages, kinds, bits, structs sent whole or the sizes of their
arrays differ from it.

Before matching a new OpenCE build's network version, compare its wire
format with ours: extract that build's source (for example `git archive
<its tag> source port/linux | tar -x -C /tmp/opence`) and run
`python3 tools/network_format.py --compare /tmp/opence`. Their own message
kinds (votes to kick, voice, map sharing) are expected there, as is our
`server_pregame_keep_alive` field list (the same bytes on the wire); match
anything else before taking the number. The tool is OpenCE's (addisonbair,
MrBruh), CC0.

A client plays by its host's rules: in another's game (searching for it,
in its lobby, or playing it) the developer console, the telnet console
and the cheat buttons run only commands that change nothing of the game
(what the machine shows and how its controls feel: `hs_compile_and_evaluate`),
and each frame and tick the game's cheats, speed, autoaim, magnetism and
rider ejection are put back to the host's, and what it draws of the world
to what everyone's draws (no wireframe, debug drawing mode, environment
left out, fog, grass or water off), as set before joining too
(`cheats_network_client_enforce`); its camera stays the player's own
(no flying or following camera). The host keeps its own in a LAN game, a
private or password game, or a game with no one else in it. The host of a
public internet game with other players in it plays by the same rules as
its clients unless `network.host_cheats` is on: its console runs only
commands that change nothing of the game (kick and ban stay), and its
cheats, game speed and drawing are put back each tick
(`network_game_host_cheats_refused`). With it on, the host's listing says
so and Online Games shows "Host cheats on". In any network game, the
objects a host makes from its console are capped per game
(`network.host_console_objects`, 32 unless set, 8 while an original Xbox
plays); a map's own scripts are not counted.

The host also finds a client whose game runs faster than time (a speed
hack, which speeds up the machine's own clock, so that nothing on it can
tell): every two seconds it measures how fast the ticks the client's
messages are stamped with go by against its own clock's time, and how far
ahead of its own time they are. A client's clock starts at the host's and
only ever jumps forward to it when behind, so an honest one is never ahead
while going faster (one that caught up, or a host that stalled, is one or
the other, not both). One more than a tenth faster and half a second ahead
has its players' predictions refused at once (the host's copies go as its
own ticks have them). After ten seconds of it, if a message that came over
its connection's stream was that far ahead too, it is dropped, every
machine is told who, in red on its console and in its `debug.txt`, and its
address is kept out of the host's games while the host runs. A datagram is
known to be the machine's only by the address it came from, which another
machine can send one as, so on its datagrams alone it is not dropped: its
players' predictions stay refused while it goes on, and it is logged once,
as unverified (dropped as above if its stream says so later)
(`distributed_note_client_clock`, `network_game_server_kick_machine`,
`_distributed_message_notice`). The host also adds a line to
`cheaters.txt` beside its `debug.txt`: when, the player's address (an
internet play peer's real one), their Discord user and their players'
names, and why (an unverified one says so). The Discord user is marked
`(self-reported)` there and in `bans.txt`. A client tells the host its Discord user as the Discord
client signed in on its machine says (its id and name, none without one:
not running, or internet play off), once it is in the game and again
when it changes; it says what it likes, so the host keeps of it only digits
in the id and letters, digits, "_", "." and "-" in the name, 23 and 39 of
them at most (`p2p_discord_sanitize`), and names it as the player said.
A joining machine tells the host its hardware id: a keyed hash (HMAC-SHA-256,
16 bytes as hex) of what its machine is known by (Windows' SMBIOS UUID, else
its MachineGuid; Linux's `/etc/machine-id`; Android's `ANDROID_ID`, which the
launcher writes to `hardware_id.txt`: `p2p_hardware_id`), kept by the host
as hex only. A player dropped for cheating (on its stream's word, as
above), and one the host bans with the
console's `ban <player name>` (Tab completes the name; the host's alone), is
added to `bans.txt` beside `debug.txt` (a line each, as in `cheaters.txt`,
with `ip=`, the address as a keyed hash on a computer, and `hwid=`): the
host refuses a machine joining whose address or
hardware id is in it (a line taken out unbans). Both are as the player's
machine tells them: anyone with administrator or root access can change
them, and players behind one address share it. The console's `kick <player
name>` drops a player as `ban` does (every machine told), but adds no line
and keeps no address out: the player may join again at once.

A host keeps each client machine's lobby requests (machine and player
settings, players added and removed) to a budget: a burst of 32, then 16 a
second, enough for four players on one machine holding a menu key.
Requests past it are dropped, and the first drop is logged by machine
number alone. The budget fills again when a machine joins and when it
comes back to the lobby. The host's own machine is never limited, and the
wire is unchanged (`network_rules.c`).

A host can also limit the machines that join from one internet address
(`network.max_machines_per_address`, off by default; a dedicated server's
`max_machines_per_address`, 8 by default). A machine past it is refused
with refusal 13, "too many players from your address". Internet play's
peers are counted by the address their tunnel is heard from; local network
addresses are never limited, and neither are the host's own machine and a
machine taking back its old slot.
A speed hack of less than a tenth is let be: the host's bounds on how far
and how fast a client's player moves and fires hold it to the host's time
anyway.

## Joining a game in progress

A game stays open when it starts (on the Xbox it closed, since every
machine had to simulate it from its first tick), and the game list shows
it. A machine that joins it is accepted as in the
pregame, and its players are added as the game adds a player in game:
every machine in the game spawns them, told by the game's own
`_message_server_add_player_ingame`. Then the host sends that machine alone
the game's settings and its start, with the host's game time (the start
message carries 16 bits of it); the machine loads the game, sets its clock
to that time and the ticks it spent loading, and takes the rest of the time
from the first game update if it is ahead (so that the game's timers read
as the host's). It takes up the host's count of updates where it is. When it has loaded, the distributed netcode
gives it the host's objects (network_objects.c), every player's statistics
and the game type's state, and it plays on as any other client.

The netcode names a player by its datum's index, which must be the same on
every machine, the one that joined too. That machine has not the players
who left (their datums stay until the game ends), nor the order in which
the others added players. So each player's datum is
its slot in the host's player list: every machine makes it there, and the
host gives a player added to the game in progress a slot whose datum is
free (`network_game_manager.c`). A player added to the game in progress
also gets its team and the game type's data, as the players at the start
do (in free for all, a team of its own).

The game is closed to joins while its machines load and after it ends.
A machine must join within 10 seconds of connecting; in a game, the host
drops a machine it has heard nothing from for 15 seconds, and one that
joined the game in progress and has not loaded in two minutes.

Until it has loaded, the machine hears none of the game's messages (which a
machine in the pregame refuses, and which the others no longer need), only
a pregame keep-alive every five seconds from the host
(`network_server_manager.c`, `network_server_message_handler.c`).

## Stages

1. (Done) Decoupled ticks: clients tick on their own clock with local input
   for local players and the latest relayed input for remote ones; the host
   no longer waits for clients; taps are accumulated so a quick button
   press is never lost; out-of-sync checks off. The lockstep netcode is
   gone: the host's per-tick game update carries no actions, and only
   keeps the clients' count of its ticks.
2. (Done) Authority: clients skip damage, deaths, spawns, pickups, item
   spawns, and scoring, and apply the host's state for them
   (`port/linux/game/network_distributed.c`):
   - every tick, every player's unit: which it is, alive or not, the seat
     it rides, shields and health (down, recharging, the damage they show),
     its powerups (camouflage and how long each has left), where it is (a
     client's own player's position is its own, within a tolerance, and the
     host takes it), and when dead who killed it;
   - what a client's players pick up, which the host decides: the client
     shows it (the HUD's message, the sound, a powerup's screen flash);
     only that client is told;
   - every two seconds, each player's ping (unreliable): the round trip
     of its machine's messages to the host and back, as the host smooths
     it, 0 for the host's own players, for the scoreboard;
   - twice a second and with every kill, the players' statistics that
     changed (once a second a few more, round them all, as the message is
     unreliable); when it changes (looked at five times a second, sent at
     most every other look unless the game ended; reliably, so never
     again unchanged), the game type's state (scores, the flags, the balls
     and their carriers, the king's hill, the players' speeds) and whether
     the game is over. A machine that has loaded is sent all of both at
     once. It counts the game type's events (captures, grabs and returns
     of the flags, laps, the balls reset, a ball passed to its carrier's
     killer), and a client announces those it has not had,
     as the host does its own; a client runs the rest of the game type's
     update that only shows the game (waypoints, messages, sounds, a
     carrier's speed).

   The messages are a kind of their own (the game's unused "data" message
   type), unreliable per tick, reliable for what must not be lost.
3. (Done) Object identity (`port/linux/game/network_objects.c`): the
   game's units, vehicles, weapons and equipment are the host's, at the same
   datum index (identifier and all) on every machine, so a message names
   one by its index.
   - The host tells its clients (reliably) of each such object it makes
     (what it is, where, how it looks) and each it deletes; clients make
     and delete theirs to match. A client that has loaded asks for all the
     host's objects and is told when it has them; from then on it deletes
     any such object the host has not told it of, and nothing but the
     host's word deletes the host's. That word deletes a CTF flag or an
     oddball too, which the game itself never deletes (an assertion
     stops a build that is not `--release` there, where a release host
     goes on and tells its clients): the client takes it out of its
     carrier's hands, and the goal its game type shows at it goes with it.
   - The objects placed when the map loads are placed alike everywhere:
     the host's word finds a client's already there. Past loading, a
     client's own objects (projectiles, effects: what only it sees) take
     indices from the upper half of the object array, clear of the host's.
   - Ten times a second, what every unit carries (the host's weapons, slot
     for slot, their ammunition, the weapon in hand, the grenades); a
     client moves the same weapon objects in and out of its units, which
     carry no grenades until the host says (not the unit tag's: a player
     spawned with the button held threw one the host's copy had not). A
     change of weapons or grenades goes to every client at once; one of
     ammunition only to the unit's player's machine at once, and to the
     others as often as they are sent that player. A client takes its own
     players' ammunition and grenade counts from the host only once a
     round trip has passed since it last fired, reloaded or threw (what
     the host says before then is from before). How old what a unit
     carries is travels in 16 bits. A change of weapons or grenades goes
     the tick it happens (not at the next tenth of a second) and once more
     a fifth of a second later, and a client keeps what the host says a
     unit carries when the unit or a weapon in it has not come yet (the
     objects come over the host's stream, what they carry in a datagram,
     read first when both come at once: a spawned player's gun came a
     second after it, at the host's next refresh) and applies it as soon
     as they come.
   - Players take the units the host spawns them with, seats are the
     host's (a client's own player's once it has ridden otherwise for
     longer than a round trip), and the CTF flags and oddballs are the same
     objects everywhere.
4. (Done) Corrections: the host sends each client where its moving objects
   are (vehicles, items, bodies) as often as they are near that client's
   nearest player (every tick within 25 world units, every second within
   60, every third within 120, every fourth further off), to every client
   three times over half a second as an object comes to rest (one lost
   would leave a falling body hanging until its turn round all of them),
   and a few of those at rest, round them all. An object at rest that a
   script moves (objects_attach and objects_detach, object_teleport) stays
   at rest, so the host sends it as a moving one while it moves: Coldsnap's
   Pelicans carry their cargo that way. A client takes the host's
   word on whether each is at rest even when its copy is close enough to
   leave where it is. A body's pose goes with it: one lying limp that the
   host moves stops lying limp (the blast that moved the host's reaches
   only the machines that see the body's player), and one the host has at
   rest is on the ground, so it lies limp again where it stops instead of
   keeping the pose of its fall in the air. A client puts its copies there, and the difference is
   drawn fading over a few ticks (`render_interpolation.c`) instead of a
   jump. A vehicle no player drives is carried between those updates along
   the positions the host sent, a recording's lifepod as well as a Pelican.
   Its physics velocity swings about that path, so the carry steps from
   one of those positions to the next, and a jump further than a step of
   the path is left where the host put it. The host's word that it is at
   rest stops that step, and the step is kept only for the last gap
   between positions, so a late word does not drive it on. A client drives its own player's vehicle and sends where it is,
   which the host takes within a tolerance, as it does its own player's
   unit, and no further from an anchor (one it took, a newer once a
   second) than the vehicle moves in the client's ticks since, those no
   more than its own since and a little jitter (twice the tag's top speed,
   or as fast as the host's own ticks sent its copy in the last few
   seconds beyond the velocity it took of the client, whichever is more;
   since the vehicle's own looping effect last pushed it, a boost, the
   host's ticks alone, which go as fast as the boost takes it,
   no more than 3 world units a tick, and a tenth more a tick, with the
   blend distance; its velocity no faster, without the tenth, so that the
   client's word does not raise it, so a vehicle falls no faster than
   that and a tick's gravity: a long fall's last moves are the host's; a
   teleporter falls back to the tolerance); a vehicle that does not fly,
   float or stay (not a Banshee, a boat or a turret), in the air, no
   higher above where it left the ground than a thing thrown up as fast
   as it went up then, and a tenth of a world unit a tick, falls to since
   (less the client's round trip, half a second at most, and jitter), with
   2 world units more (as a player on foot); a copy at rest that the
   client's word moves wakes, so that it falls and counts its time in the
   air. A vehicle's own looping effect (Extinction's Spectre boosts so)
   pushes and turns it every tick: replayed from the host a round trip
   late, those turns grew until it tipped over. The host marks such a
   push's damage event (`_damage_event_vehicle_push_bit`, bit 4 of its
   kill flags, which an older build reads only on kills), and once its
   host has marked one, the driver's machine gives its vehicle that push
   itself, at once, and leaves out the host's word of each one it gave.
   Its harm stays the host's. No message changes, nor the version. The
   host sends the client its own
   vehicle every third tick, with the client's tick it took the vehicle at
   (`_distributed_object_predicted_bit` and a 16-bit time in the object's
   state); the client compares that with where it had the vehicle at that
   tick, and past 4 world units moves it by the difference, as it does
   its own player's unit.
5. (Done) Hits (`port/linux/game/network_damage.c`):
   - A client deals no damage. What its own players' shots, grenades,
     melee and vehicles hit, it reports to the host (reliably), with the
     host's latest tick it had heard of when it made the report.
   - The host deals a report once it has checked it: from that machine's
     player; damage one of their weapons (a vehicle's a driver's or
     gunner's; now or in the last ten seconds), a grenade the host's own game
     saw them throw in the last ten seconds that has not gone off (each
     throw's explosion is taken once, its other hits and its other damage
     (a frag grenade's shock wave) that tick with it: holding grenades
     deals nothing) or the vehicle they drove (in the
     last ten seconds: its collisions) can deal (its projectiles' impacts
     and detonations, followed through the tags), no harder than it can be
     (all of it, but an airborne melee blow's half again); of the shape the
     game gives that damage: what hits at a point (a projectile's impact,
     or its detonation on what it sticks to, and an explosion) there, its
     origin its epicenter; a melee blow from the striker's head (its
     origin) and body (its epicenter), both within a few world units of
     where the host had the player; a collision from the vehicle (its
     epicenter) within a few world units and the vehicle's size of where
     the host had the vehicle the player drove, the target (where the
     client had it) no further from it than their sizes and the push the
     vehicle gives it; the origin at the target in each (an explosion's and
     a melee blow's within its reach); what hits at a point within its
     reach of where the host had the player (their unit, or the vehicle it
     rode, and its size) since it could have been fired: the projectile's
     range, or its speed for as long as its timer runs, what it sets off
     going off from there, with 6 world units more (the host keeps thirteen
     seconds of where each player was, every third tick, as a rocket flies
     and a grenade outlives its thrower, and looks no further back than
     the client's round trip and a second before the report came; not checked for what the tags do
     not bound: a projectile that sticks, which what it sticks to carries,
     one whose timer starts once it bounces or rests, a weapon's own
     detonation); the target within a few world units of
     where the host had it at the tick the report was made at (a player's
     unit or vehicle: the host keeps a second of where they were) or of
     where it is (more for a fast one; also for one that is no longer a
     player's, a body or a vehicle left); a line of sight to the target
     where the shooter saw it (`network.hit_line_of_sight`; off by default since
     0.9.3, when a hit without one is dealt and logged, not refused):
     for a shot, from where the host had the shooter when the client fired:
     the client fires from its own player, which it drives a round trip
     ahead of the host's copy, so the host rewinds the shooter to the
     report's stamp plus the round trip it measures for that client (to the
     nearest tick; the host keeps it from the client's input messages, the
     same stamp and the same clock), and looks at the ticks around that one
     as far as twice the round trip's jitter and a tick more, never before
     the stamp nor after now, then back for the projectile's flight: where
     its tags say how fast it flies, only the ticks a shot from where the
     host had the shooter then lands within those (its fewest and most
     ticks to the impact at its own speeds, as the game slows it, with the
     shooter's speed carried with or against it, a share and two ticks
     either way; one that homes in, up to its longest flight; one with no
     range, a needle or a plasma bolt, too), else for its longest flight in
     the share of its range
     (their view, their head, or the gun of the vehicle seat they drive or
     gun, each tick of the history and every third of the trail, and the
     host's copy as it is now when the report comes before this tick's is
     noted; a little to either side and above too, where the line from the
     point itself there is clear), to the target's
     center, the impact or the edges of its bounding sphere and a little
     more; for an explosion, from its epicenter to the target's center or
     sphere's edges, or from a point its core reaches (as the game spreads
     an explosion with a core), whoever threw it and from wherever, so a
     grenade around a corner hits what it sees. The test is the game's own
     collision test against what every machine has the same: the map's
     structure and scenery, front faces only; never units, vehicles or
     machines (doors, lifts), which each machine has where it last heard,
     nor glass that breaks. For a shot, surfaces that cannot be seen or are
     two-sided (fences, grates), and any material the projectile goes
     through (overpenetrate in its material responses), do not block it; a
     projectile that homes in is also taken along a path through a point
     beside the middle of the line, as far as it turns over that distance
     (and half that), and one that falls through a point above it, as high
     as its arc at its slowest speed rises. What does not come from the
     shooter's gun has no line looked for: a grenade's hit (it is thrown,
     and bounces), what an explosion fires, a detonation on what a
     projectile stuck to. Melee blows and collisions are at hand and are
     not looked at, nor hits on the map's scenery and devices (a light set
     in a wall). A ricochet around a corner is refused. Each report takes
     a thousand collision tests at most (a refused one a few hundred); one
     the tests run out on is taken, as is one with no point of the
     shooter's kept for those ticks. The host's log counts these refusals
     with the others ("N with no line of sight"); no message changes, and
     a client of any build is checked the same way;
     and no more reports than the weapon that deals them fires (its rate of
     fire and projectiles a shot, with a margin; an explosion's hits count
     as one, when its damage has a reach, and no object is hit twice by
     one, the explosions of each player's reports told apart on their
     own). A report made more than three seconds ago (a burst of them held
     back while the network was out) is refused, as is one stamped with a
     tick from before the game began. A report is paid for
     before the host looks through its history, so a flood of them costs
     the sender its hits. The damage is dealt as a client's own hit can
     be: only the flags such a hit has, area damage as the game deals that
     damage (the report's only for damage dealt both ways), an explosion's
     direction from its epicenter to the target's centre (where the client
     had it) and its scale no more than its fall off over that distance
     gives (unless it does not fall off), any other's direction one long,
     and the host's multiplier and team, not the report's, its owner the
     player's unit (or the vehicle it rides, or a unit of theirs); a
     report with a number that is not finite, or a node, region or
     material the target does not have, is refused. Its own copies of a
     client's projectiles deal nothing (the report does), but once that
     client has left the game they deal what they hit, as its own do (a
     hit the client reported just before it left may so be dealt twice).
   - The host sends its clients the damage it dealt to units, and a client
     replays what it does besides the harm (which the units' states
     bring): the player's screen flash and shake, the unit's flinch, pain
     sound, knockback and stun, the scope it knocks the player out of, and
     who the HUD shows hit them. A killing blow it replays whole, so the
     body falls as the shot had it and the kill is announced with the
     host's killer (and the killer's score after it, as the host's game
     type has it: the game type's state, which brings the scores, may come
     after the blow), and a telefrag's message (a client does not decide a
     telefrag itself: it sees who blocks a teleporter a latency late); an actor's (a biped no player's, alive until then)
     too, counted by no one there (the host's statistics come as they
     are). A killing blow goes to every client; other damage to
     the machines of the unit's player, its riders and the damage's owner,
     and of the clients sent that player this tick (who can see them); a
     player's screen effects to that player's machine alone, but for a
     weapon's own shake of the player firing it (no one's damage), which
     that player's machine shows itself at once. The killing blow is sent
     with the tick's other damage and once more reliably (a client replays
     one blow of a unit only), so every body falls as the host's did: a
     body the host says is dead (the objects' states say so of an actor's,
     the units' states of a player's) that is still alive half a second on
     is killed with nothing to show.
   - A client's own projectiles respond to what they hit as the game has
     them: the host's shields and health, which the client has, say
     whether the shield or the body took the hit, and how much is left of
     it (the host's own copies of a client's projectiles likewise).

## Transport

What reaches the other machines, and how, decides how the game feels over
a real network as much as the model does (compared with Quake III, Source,
Unity's Netcode for Entities, lightyear, netfox and the Ares source):

- **Datagrams carry only what is theirs.** A datagram is known to be a
  machine's only by the address it came from, which anyone can send one
  as. So a client takes from a datagram only what the host sends in one: its
  game's advertisement, its answer to a ping, and the distributed netcode's
  messages (checked as the host's below); the game's own messages (a player
  added or removed, the game begun or over, its settings), which the host
  sends over its connection, are ignored in a datagram
  (`network_client_message_handler.c`). The host takes a client's hits,
  Discord user and readiness only over its connection too, and every
  machine drops a datagram of the netcode stamped with a tick more than 15
  seconds from the latest it had from that machine (one stamped far ahead
  would have the machine's newer ones taken for stale); a message over the
  connection is taken whatever its tick (`network_distributed.c`).
- **Nothing held back.** The game's connections (the reliable messages:
  objects made and deleted, the game type's state, hits, pickups) send each
  write at once (`TCP_NODELAY`, in `xnet.c` for the game's sockets and in
  `p2p.c` for internet play's): with Nagle's algorithm a small write waited
  for the other end's delayed acknowledgement, up to 200 ms on Windows.
- **Input every tick, unreliably, each tick's buttons several times.** A
  client sends the host its players' input after each tick, with the
  buttons of the three ticks before it, and the host sends every client
  every player's input as its tick ran it, the same way. Each tick's
  buttons are taken once, from whichever message brings them first
  (`player_queues_new.c`), so a press is lost only with four datagrams lost
  in a row, and nothing waits for a lost one to be sent again (the game's
  own per-tick update, reliable and so held up by any loss, now carries no
  input). The host's clock still reaches the clients in it, and the game's
  own client update, whose input the host no longer takes, goes ten times
  a second instead of sixty; the host takes its own players' input at
  each of its ticks.
- **As few datagrams a tick as they fill.** The unreliable messages of a
  tick to a machine go together (`_distributed_message_batch`), saving each
  one's headers (internet play's tunnel adds 36 bytes to every datagram: 15
  of its header, 16 of its tag and 5 of its own inside), each message split
  between two where one is full, so none goes out part empty; the machines'
  datagrams go in a turn that starts one further each tick.
- **Stamped with their tick.** Every message carries the sender's tick
  (its header's game time); an unreliable one (the units, the input, the
  objects, the statistics, what units carry, the damage) that arrives after
  a newer of its kind is dropped, so a late datagram never puts anything
  back.
- **Taken at the tick.** The host takes a client's players' and vehicles'
  positions (the latest of each) at its next tick, not as each arrives.
- **Fewer bytes.** Vectors travel in 16 bits a part, shields and health in
  16 bits; a unit's state goes without the parts that are their defaults
  (the vehicle and seat of one that rides nothing, the position of one that
  rides, its up when straight up, the damage its shields and body show,
  powerups and camouflage when it has none, the tick its own client
  predicted it at to any other client), 35 bytes for a player on foot
  instead of 64; a player's input goes with its tick's update once a
  message, and the buttons of the three ticks before only where they
  differ from the tick after (14 to 20 bytes instead of 24); what a unit
  carries is sent when it changes (and once a second); the moving objects
  as often as they are near the client's players, the objects at rest
  round all of them, four a tick; the players' statistics when
  they change (with every kill, twice a second), with sixteen more
  players' once a second round them all; the game type's state when it
  changes, at most two and a half times a second.
- **The players each client needs, when it needs them.** The host sends a
  client every player's unit and input every tick when they are within 25
  world units of the client's own players, every second tick within 60,
  every third within 120, every fourth further off, and every sixth when no
  cluster of the client's players' can see theirs (the map's potentially
  visible set, which errs on the side of seeing: Halo's are coarse, and
  most of a map sees most of it) or they are dead. A client whose players
  are dead is sent the others as from where its players last were alive.
  None is ever left out, but a player who has left the game, whose unit
  goes only when it changes, and a dead player's input, which drives
  nothing. Whatever changes what a client sees goes at once:
  - a player's death, spawn or seat, and a player coming into sight;
  - a player's input every tick while their buttons or weapon choices
    change (the ticks it carries), so no jump, grenade or melee of theirs
    is missed, even out of sight;
  - a player a client's player aims at within 35 degrees at least every
    second tick, and within 20 degrees through a scope every tick, so a
    sniper sees a far player move as smoothly as a near one (as Ares
    raises the priority of what a player zooms onto).

  A client's own players' units go to it every tick, their input never (it
  has its own).
- **The round trip.** A client's input messages tell the host the latest
  host tick the client has had, which gives the host each client's round
  trip (smoothed as TCP smooths its own, once a message). The host keeps a
  second (32 ticks) of where players' units and vehicles were, and checks a
  client's hit against where the target was from the host tick the client
  had last heard of when it made the report (three ticks more), instead of
  against where it is now with a wide margin: however long the report
  took to come (the reliable channel's resending holds it up), that is
  when the shooter saw the target (as far back as the host keeps). A
  report made more than three seconds ago, or stamped with a tick from
  before the game began, is refused.
- **Internet play's streams.** Over the internet a game's connections go
  as KCP streams inside the tunnel (`p2p.c`, `port/third_party/kcp`). The
  round trip an acknowledgement reports is the other machine's to set, so
  it is capped at KCP's longest timeout (60 seconds) before it is used.

## Testing

`debug.network_test` (`port/linux/game/network_test.c`) hosts or joins a
game without the menus (in a team game the joining player takes the other
team), and `debug.test_input` plays controller 1 with a scripted bot (or,
`look:<seed>`, one that stands still, only turning and looking up and
down); each machine logs every player's position, health and shields,
where they aim and face, their animation state and how hard they move,
weapons, grenades, score, kills and deaths every second, with the objects
made and removed and the hits reported, dealt, rejected and replayed, so
two machines' views of one game can be compared. `debug.network_test_kill`,
`debug.network_test_shoot`, `debug.network_test_vehicle` and
`debug.network_test_pickup` script kills, hits, a vehicle ride and a weapon
swap the bots' wandering does not reach (`debug.network_test_pickup_weapon`
picks the weapon: the first whose tag name has it in it, as "sniper"; with
`debug.network_test_shoot_weapon` the test shots use the carried weapon whose
tag name has that in it (the host gives the last player one lying about
while they carry none), and with `debug.network_test_shoot_flight` each
lands as long after it is fired as its projectile takes to fly there, at
the target as it is then, so the host's look back for a projectile's flight
is tested), and `debug.network_test_score`
shortens the game, to test the next (`host:<map>:<variant>,<variant>...`
plays the variants in turn, the next once a game is over, as the host's
button on the scores does). `local:<map>[:<variant>...]` sets up a split
screen game instead, as Multiplayer, Split Screen does: no other machine
joins it. `debug.network_test_elevator` rides a campaign
level's elevator in co-op, each machine logging its riders' heights over its
own floor every tick. `debug.network_latency` and
`debug.network_loss` hold back what a machine receives and drop some of its
datagrams, to test as over the internet. `debug.network_corrupt` damages
that share of the datagrams a machine receives at random (bytes changed,
cut short, stretched to a full datagram, or replaced throughout: `xnet.c`),
and `debug.network_corrupt_stream` that share of its reads of connections
(a damaged connection is closed, so a little goes a long way), from
`debug.network_corrupt_after` seconds after the start (what a host sends its
own client over the loopback is damaged too, so the game is set up and
started first), to test that nothing another machine sends can crash the
game: a host and a client with a third of their datagrams damaged must play
on, their logs noting what they refused.

The host logs to `debug.txt` when a player on another machine presses the
action button where the host has nothing for them to pick up, with where it
has them and the nearest item: a client that sees a pickup the host does
not.
