# Game modes

This page is about modes inside a game type. The other games Chupathingy
plays from the setup screen's PLAY list have their own pages:
[SPV3](spv3.md), [Stubbs the Zombie](stubbs.md), [Shadowrun](shadowrun.md)
and [Halo 2 and Halo 3](halo2.md).

Game modes are rule sets laid over a game engine: SWAT, Gun Game and
Infection over Slayer, Headhunter over King of the Hill, Hardcore over any
game type. They are OpenCE's game types, played by the rules of
OpenCE's network version 35 so that a SWAT game means the same thing on
every machine in it, ours or theirs. Our players join their SWAT, Gun Game,
Infection and Hardcore games, their players join ours, and the game types
sit in our game type list after Bomb, Grifball and Open Pitch: **SWAT**,
**Hardcore**, **HC CTF**, **HC Oddball**, **HC King**, **Headhunter**,
**Team Hunter**, **Gun Game** and **Infection**.

SWAT, Hardcore, Gun Game and Infection were first made by OpenCE's
contributors. Our code was written from our own description of how the
games behave and what the wire carries (nothing of theirs was read for it),
so the games stay in step across both projects. Thanks to them for the
modes. Lord BirchWood's Infection (Team Slayer where the dead join the
zombies) was the reference named when this one was planned; credit to him
for it.

Headhunter is Guven's, with fixes by chester, written for OpenCE and
relicensed GPL-3.0 under their grant. Its code (`port/linux/game/headhunter.c`)
is theirs, hooked into our King engine and this layer.

## The modes

| Mode | Runs on | What changes |
| --- | --- | --- |
| SWAT | Slayer | No shields, whatever the variant says. A shot to the head of a player's biped kills: a bullet, a sniper round, plasma, a needle or shotgun pellets, not melee or an explosion. |
| Gun Game | free for all Slayer | A player's score is their level, and the level's weapon is all they hold: the map's weapons of the eight a loadout names, strongest first (rocket launcher, shotgun, sniper rifle, plasma rifle, assault rifle, needler, plasma pistol, pistol), weakest first, or shuffled by the host each game. A kill gives the next weapon; a kill with the last one wins, so the score to win is the list's length on that map. Nobody picks anything up. A weapon that runs dry is replaced with a full one. A melee kill takes the victim back one weapon (an option), and no score goes below 0. |
| Infection | team Slayer | The red team is the humans, the blue team the zombies. Once two players are alive the host counts down, then picks the first zombies at random (never everyone). A zombie holds a skull (the map's Oddball ball) and nothing else, moves faster, and may lose its shields; it takes no weapons, grenades, powerups or seats, and does not let go of the skull. Its melee with the skull hits harder, and hits a human riding a vehicle, not the vehicle (a hidden seat still shields them). A human killed by a zombie, by themselves or by the world comes back a zombie; a kill of the other side scores 1. The zombies win when no human is left, the humans when no zombie is left or the time limit has passed since the round began. Nobody changes teams by hand. |
| Headhunter | King | A player killed by an enemy drops a skull and every skull they carried; anyone walking over one picks it up, and stepping into the hill delivers them all, a point each. King's time on the hill scores nothing, and its announcer says nothing of the hill. Ten skulls at once earn a Skullamanjaro. A player killed on the hill delivers what they carried. Skulls nobody picks up go after a while. Names over heads show the skulls carried, and the chat tells each player theirs. |
| Hardcore | any game type but Bomb | No motion tracker is drawn. No aim assist of any kind, for any input device: neither the autoaim that bends shots nor the magnetism that pulls the view. A player who kills another (not themselves, not a teammate) is restored: health to full, and shields to full where they were below it, no longer depleted or charging; an overshield past full is kept. |

The host applies the host's rules (SWAT's headshots, Hardcore's restore,
Gun Game's weapons and demotion, Infection's round, skulls and melee);
every machine applies its own (SWAT's no shields at the game's start,
Hardcore's tracker and aim, Gun Game's score to win and no pickups for its
own player, Infection's teams, speed, colors, shields and what a zombie may
not do), so a client that joins an OpenCE host plays fair and stays in step.

Infection's round is the host's, told to every machine in a state of its
own that takes the place of Slayer's (1,556 bytes: the game's number, a
revision, the phase and when it began, the winner, and 128 entries of a
player's identity, score and role). A client takes a state whole or not at
all: one of the wrong size, of another game, older than the last, or with
any field out of range changes nothing. An entry is a player's only when it
carries that player's identity (a hash of the name, machine, controller and
place in the list), so a slot a newcomer took is never read as the player
who left it. Slayer's scores, the clock and the winner all come from that
state. The game ends with the round, never because one team is left, and
never at a score.

In Gun Game the host waits while a player throws a grenade before it changes
their weapon, and counts a plasma weapon as dry only once the one it gave is
a second old (OpenCE's version 39 rule). The shuffle of a random game comes
from a source of the host's own, never the simulation's shared one, so no
other machine knows the order: only the list's length counts there.

A mode takes effect only where it belongs: SWAT on the Slayer engine, Gun
Game on free for all Slayer, Infection on team Slayer, and
Headhunter on King (on any other each plays as the plain game type),
Hardcore on any engine but Bomb,
whose game types keep their own rules ([bomb.md](bomb.md)).

## The layer

The modes and the Bomb game types share one set of rules in
`source/game/game_modes.c`, and the engine's code asks only these:

| Shared rule | What it decides | Who uses it |
| --- | --- | --- |
| Loadouts | what a player's unit starts with, over the game type's custom loadout | Bomb's melee-only sword |
| Host-given weapons | the host takes a unit's weapons and puts one in its hands, at spawn and as the game goes on | Gun Game's level weapon, Infection's skull |
| Pickups | whether a unit may take a weapon, grenades, equipment or a seat, and let go of what it holds, on every machine | Gun Game, Infection's zombies |
| Traits | a player's speed, shields, damage, jump, gravity and melee reach by what they are in the game | Bomb's traits, Infection's zombies |
| Kill rules | what a kill changes, by its damage (melee, a shot) | Hardcore's restore, Gun Game's demotion, Infection's turning |
| The game's state, scores, clock and end | a mode's own state in its engine's place, and who won | Infection's round |
| Team change | whether CHANGE TEAMS waits for the next respawn or round, and whether it is offered | Bomb's rounds, Infection's roles |

The Bomb game types keep their engine and their Delta capabilities
([bomb.md](bomb.md)). Their traits are set as before (a client takes its
host's TRAITS), and the game asks for them through the layer. With no mode and no Bomb game type every
one of these does nothing, and a stock game plays as it always did:
`tools/test_determinism.py --variant` replays a recorded Slayer, CTF, Bomb,
Grifball and Open Pitch game from before the layer tick for tick.

## The built-in game types

| Game type | Base | Settings |
| --- | --- | --- |
| SWAT | team Slayer | no shields, no grenades, no vehicles, a 5-second respawn, nobody on the motion tracker, goals by nav point, each player spawns with a pistol and an assault rifle, no weapons on the map |
| Hardcore | team Slayer | friendly fire on, nobody on the motion tracker |
| HC CTF | CTF | friendly fire on, nobody on the motion tracker |
| HC Oddball | team Oddball | friendly fire on, nobody on the motion tracker |
| HC King | team King | friendly fire on, nobody on the motion tracker |
| Headhunter | King | 25 skulls to win, the moving hill, its skull marker shown in view only, a 5-second respawn, each player spawns with an assault rifle and a pistol, a 10-minute time limit |
| Team Hunter | team King | as Headhunter, 50 skulls to win |
| Gun Game | Slayer | free for all, no grenades, no vehicles, a 3-second respawn, no suicide penalty, no weapons on the map |
| Infection | team Slayer | no vehicles, a 5-second respawn, no suicide penalty, a 5-minute time limit, friendly fire off; 1 first zombie, zombies at 150% speed with their shields, skull melee at 200%, a 10-second countdown |

OpenCE's Headhunter built-ins play two hills at once. Ours play one, so
that our released builds, which take a King state of one hill only, keep
the scores in a Headhunter game we host. Our clients play an OpenCE host's
two hills.

They appear in the game type list of both menu sets, and the dedicated
server knows them by name in a playlist (`swat`, `hardcore`, `hc_ctf`,
`hc_oddball`, `hc_king`, `headhunter`, `team_headhunter`, `gun_game`,
`infection`). A game type file ([the server's docs](../server/docs/playlists.md))
may also give any Slayer game a `mode` (`none`, `swat`, `infection` or
`gun_game`, with `gun_game.weapon_order` `strongest`, `weakest` or `random`
and `gun_game.melee_demotes`, and Infection's `infection.first_zombies`,
`zombie_speed`, `skull_damage`, `zombie_respawn`, `countdown` and
`zombie_shields`), any King game `king.headhunter = true`,
and any game type but Bomb `hardcore = true`. Headhunter's objectives
setting is `nav_points_in_view`. In Halo 3 mode the name `infection` is
Halo 3's own Infection ([halo2.md](halo2.md)), not this one.

## Editing

In the Chupathingy menus' GAME SETUP editor, the general page has **MODE**
(NONE, SWAT, INFECTION, GUN GAME) for a Slayer base, with **WEAPON ORDER**
and **MELEE DEMOTES** under it for Gun Game and **FIRST ZOMBIES**, **ZOMBIE
SPEED**, **SKULL DAMAGE**, **ZOMBIE RESPAWN**, **COUNTDOWN** and **ZOMBIE
SHIELDS** for Infection, **HEADHUNTER** (ON, OFF) for a King base,
and **HARDCORE** (ON, OFF) for every base but Bomb. The game type editor's Slayer rules screen has MODE and its player
options screen has HARDCORE. A saved game type keeps them: its options block
is version 2 (`GPVO`, 0x2C bytes); a version 1 file is read with none.

## On the wire

Everything a mode needs travels in the game settings record that every
machine already reads: the gametype's PC options grew from 0x1C to 0x2C
bytes in OpenCE's version 35, and the 16 further bytes carry the mode (byte
0x1C: 0 none, 1 SWAT, 2 Infection, 3 Gun Game, 4 Headhunter), Hardcore
(0x1D), and each mode's own options (0x1E to 0x25), then the starting
grenades (0x27 and 0x28: FRAG GRENADES and PLASMA GRENADES, the count plus
one, 0 the game's own; the host alone reads them; the rest reserved). Every
machine sanitizes them the same way: an out-of-range byte becomes its default,
never clamped. `port/linux/game/network_rules.c` holds the rules.

- **As a client**: our build reads a 35+ host's record and plays SWAT,
  Gun Game, Infection and Hardcore. A build without one of them (an older
  one, a console's) leaves such a game cleanly with a message naming the
  game type.
- **As a host**: our 35+ record carries the real bytes of the game. A host
  announcing 37 or later also puts the game's kind (the mode in the low 7
  bits, Hardcore in bit 7) in the advertisement's byte 3 and the internet
  listing's stamp, where OpenCE's browsers read it. A host never sends a
  mode it does not play.

Headhunter sends nothing new. The skulls are the host's objects (the
map's Oddball ball). A delivery is King's score, a second of it a skull.
Each player's skulls carried ride in the bytes of King's state that say
who is on the hill, by player, which no client reads otherwise. Its goal
radar is 3, the hill's marker in view only. Its kind byte is 4 (0x84
with Hardcore). These are OpenCE's numbers, so their machines and ours
see the same game.

## Who can play

An OpenCE client joins only a host of exactly its own number, so OpenCE
players meet our mode games on a host announcing 35 or later. Delta
machines play them on any host that has the mode. The rest is the host's
refusal, like a Bomb game's ([peer.md](delta/peer.md#game-modes), "Game modes"):

| Machine | Host announces 35 or later | Host announces under 35 |
| --- | --- | --- |
| Delta, has the mode | plays | plays (its record comes by its HELLO's number) |
| Delta, without it (an older build, a console) | refused, with a notice | refused, with a notice |
| OpenCE (no Delta) | plays by its own code | refused: it would read a record without the mode |

Headhunter needs no modes bit: a build that does not know it plays the
game as King, with the score shown as time and no skulls on the HUD.

The capability is `game_modes` (bit 25), with a modes field in HELLO and
WELCOME saying which modes a build plays, so a build that gains a mode
needs no new bit and no new wire: a build from before Gun Game says so in
its modes field and is refused from a Gun Game with the notice, and plays
everything else; the same for Infection. The layer's wire is `chupa-44b`.

## Consoles

The layer is shared code, so the console builds take it with their next
releases. Until a console ships a build with the modes, its machines are
refused from mode games with the notice and play everything else as before.

## Tests

- `tools/test_determinism.py`: a stock Slayer game recorded before the
  layer replays identically on a build with it, which is the proof that the
  layer is inert when no mode is on.
- `tools/crossplay_test.py` (`swat` and `hardcore` directions): our host
  with an OpenCE client and their host with our client, both playing to a
  score with the mode's own facts in the logs.
- `tools/test_gun_game_rules.py`: Gun Game's weapon list from a map's
  weapons in each order, the shuffle, levels by score, when a weapon is
  spent, demotion and the score floor, its option bytes and kind byte, and
  who is refused.
- `tools/test_gun_game_match.py`: a hosted Gun Game on a stock map climbs
  the whole list in order and ends at its length; with `--join` a second
  copy joins on loopback and sees the weapons the host gave.
- `tools/test_infection_rules.py`: Infection's identity hash and state
  bytes against the specification's examples, every state a client must
  drop, the teams' scores and the clock, the host's round from waiting to
  each way it ends, its option bytes and kind byte, and who is refused.
- `tools/test_infection_match.py`: a hosted Infection game plays its round
  to a winner with every player's team, speed, skull, shields and scores as
  the rules say; with `--join` a second copy joins on loopback and must show
  the same round from the host's state alone.
- `tools/test_headhunter_rules.py`: Headhunter's mode byte on King only,
  its kind byte and name, and no modes bit needed.
