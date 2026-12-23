# Game modes

This page is about modes inside a game type. The other games Chupathingy
plays from the setup screen's PLAY list have their own pages:
[SPV3](spv3.md), [Stubbs the Zombie](stubbs.md), [Shadowrun](shadowrun.md)
and [Halo 2 and Halo 3](halo2.md).

Game modes are rule sets laid over a game engine: SWAT over Slayer,
Headhunter over King of the Hill, Hardcore over any game type. They are OpenCE's game types, played by the rules of
OpenCE's network version 35 so that a SWAT game means the same thing on
every machine in it, ours or theirs. Our players join their SWAT and
Hardcore games, their players join ours, and the game types sit in our game
type list after Bomb, Grifball and Open Pitch: **SWAT**, **Hardcore**, **HC
CTF**, **HC Oddball**, **HC King**, **Headhunter** and **Team Hunter**.

SWAT, Hardcore, Gun Game and Infection were first made by OpenCE's
contributors. Our code was written from our own description of how the
games behave and what the wire carries (nothing of theirs was read for it),
so the games stay in step across both projects. Thanks to them for the
modes; Gun Game and Infection come next.

Headhunter is Guven's, with fixes by chester, written for OpenCE and
relicensed GPL-3.0 under their grant. Its code (`port/linux/game/headhunter.c`)
is theirs, hooked into our King engine and this layer.

## The modes

| Mode | Runs on | What changes |
| --- | --- | --- |
| SWAT | Slayer | No shields, whatever the variant says. A shot to the head of a player's biped kills: a bullet, a sniper round, plasma, a needle or shotgun pellets, not melee or an explosion. |
| Headhunter | King | A player killed by an enemy drops a skull and every skull they carried; anyone walking over one picks it up, and stepping into the hill delivers them all, a point each. King's time on the hill scores nothing, and its announcer says nothing of the hill. Ten skulls at once earn a Skullamanjaro. A player killed on the hill delivers what they carried. Skulls nobody picks up go after a while. Names over heads show the skulls carried, and the chat tells each player theirs. |
| Hardcore | any game type but Bomb | No motion tracker is drawn. No aim assist of any kind, for any input device: neither the autoaim that bends shots nor the magnetism that pulls the view. A player who kills another (not themselves, not a teammate) is restored: health to full, and shields to full where they were below it, no longer depleted or charging; an overshield past full is kept. |

The host applies the host's rules (SWAT's headshots, Hardcore's restore);
every machine applies its own (SWAT's no shields at the game's start,
Hardcore's tracker and aim), so a client that joins an OpenCE host plays
fair and stays in step.

A mode takes effect only where it belongs: SWAT on the Slayer engine and
Headhunter on King (on any other each plays as the plain game type),
Hardcore on any engine but Bomb,
whose game types keep their own rules ([bomb.md](bomb.md)).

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

OpenCE's Headhunter built-ins play two hills at once. Ours play one, so
that our released builds, which take a King state of one hill only, keep
the scores in a Headhunter game we host. Our clients play an OpenCE host's
two hills.

They appear in the game type list of both menu sets, and the dedicated
server knows them by name in a playlist (`swat`, `hardcore`, `hc_ctf`,
`hc_oddball`, `hc_king`, `headhunter`, `team_headhunter`). A game type file
([the server's docs](../server/docs/playlists.md)) may also give any Slayer
game a `mode` (`none` or `swat`), any King game `king.headhunter = true`,
and any game type but Bomb `hardcore = true`. Headhunter's objectives
setting is `nav_points_in_view`.

## Editing

In the Chupathingy menus' GAME SETUP editor, the general page has **MODE**
(NONE, SWAT) for a Slayer base, **HEADHUNTER** (ON, OFF) for a King base,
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

- **As a client**: our build reads a 35+ host's record and plays SWAT and
  Hardcore. A game of Gun Game or Infection is still left cleanly with a
  message naming the game type, until those modes are built.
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
WELCOME saying which modes a build plays, so a build that gains Gun Game
later needs no new bit. The wire is `chupa-44b`.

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
- `tools/test_headhunter_rules.py`: Headhunter's mode byte on King only,
  its kind byte and name, and no modes bit needed.
