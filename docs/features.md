# What plays where

What each game does in Chupathingy 0.9.3a. You need your own copy of every
game: Chupathingy doesn't include their files. The tables for every
platform, every set of files and every kind of mod are on
[Compatibility](compatibility.md).

- **Works:** plays start to end. Bugs we know about are in
  [Known issues](known-issues.md).
- **Early:** plays, with rough edges and missing pieces.
- **Stand-ins:** our own screens in place of the game's. They work, but
  they aren't the real thing.
- **Not yet:** not in this release.
- **None:** the original game doesn't have it.

| | Menus | Campaign | Multiplayer | Split screen | Online | Dedicated server | Consoles |
|---|---|---|---|---|---|---|---|
| **Halo 2** | Works | Early | Works | Early | Works | Early | Not yet |
| **Halo 3** | Early | Early | Early | Early | Early | Early | Not yet |
| **Halo 3: ODST** | Early | Early | None | Early | Not yet | Not yet | Not yet |
| **Halo CE** | Works | Works | Works | Works | Works | Works | Early |
| **Stubbs the Zombie** | Works | Early | None | Early | Not yet | Not yet | Not yet |
| **SPV3** | Works | Early | None | Not yet | Early | Not yet | Not yet |

## Halo 2

Halo 2 (Beta) in **PLAY**. Bring the original Xbox game's maps, or Halo 2
from MCC on Steam, and a `bloodgulch.map` from your Halo CE.
[How](halo2.md).

- The full main menu, on both sets of files: **CAMPAIGN**, **XBOX LIVE**,
  **SPLIT SCREEN**, **SYSTEM LINK** and **SETTINGS** (MCC's files name two
  of them **LIVE** and **NETWORK**).
- Multiplayer: Halo 2's own menus, maps and HUD, dual wielding, vehicles,
  and seven game types (Slayer, Capture the Flag, Assault, Oddball, King of
  the Hill, Territories and Juggernaut).
- Campaign co-op: up to four players in split screen, from Halo 2's own
  sign-in screen, or over the network, with split screen on each computer.
- Online: Halo 2 has its own game list, and matchmaking with Quick Match
  and OptiMatch. Matchmaking games start with the battle rifle, as the
  original's BR playlists did (Oddball keeps its own weapons). Host from Halo 2's menu, or join one. You need the map in
  your own files; Halo 2 maps are never downloaded from a host.
- Delta in Halo 2's own screens: friends, invites, parties, messages,
  clans and voice chat.
- Dedicated server: our own servers run Halo 2. The server downloads don't
  have it yet; a server built with `configure.py --halo2` does.
- The campaign's levels load and play, with gaps.
- MCC Workshop maps and campaign levels, on MCC's files: in the menus, played
  in place, and downloaded when you join ([MCC Workshop](mcc.md)).
- Windows, Mac and Linux, and early on the Android app
  ([how](halo2.md#on-android)). Not on the consoles.

### The glitches people love

We want Halo 2 to keep its famous glitches, not fix them away: super
bounces, the button combos (BXR, BXB, double shot, double melee), quick
camo, sword flying and the rest. Halo 2's physics runs on Rukus, our own
physics module, built on Jolt Physics, and it aims to do what the Xbox game
did, quirks included. The button combos come from the game's own weapon
timing.

That's the goal. None of them is checked yet. Rukus doesn't reproduce a
super bounce yet, and the button combos wait on the weapon timing work.

Have a clip of one on the Xbox? Post it in the
[Discord](https://discord.gg/chupathingy) with the map and the spot. Each
clip becomes something we test against.

## Halo 3

Halo 3 (Beta) in **PLAY**. Bring the Xbox 360 game's maps, or Halo 3 from
MCC on Steam. [How](halo2.md#halo-3-beta).

- With the Xbox 360 game's files, the menus, lobbies, pause menu and
  carnage report are drawn from Halo 3's own screens, but in our font,
  without their animations and sounds. With MCC's files, the main menu and
  lobbies are our own basic front end.
- Multiplayer and custom games, with equipment, powerups, turrets and dual
  wielding. Theater isn't there yet.
- Campaign co-op: 2 to 4 players in split screen, or hosted from the
  campaign lobby.
- Online: custom games host and join from Halo 3's own game list, with
  Direct IP. Matchmaking is in the menus of both sets; its games start
  with the battle rifle (Oddball keeps its own weapons).
- Host migration for LAN games, off by default (**HOST MIGRATION** in the
  settings).
- MCC Workshop maps, on MCC's files: in the menus, played in place, and
  downloaded when you join ([MCC Workshop](mcc.md)).
- Windows, Mac and Linux, and early on the Android app
  ([how](halo2.md#on-android)). Not on the consoles.

## Halo 3: ODST

Halo 3: ODST (Alpha) in **PLAY**, with MCC's ODST files. Campaign and
Firefight, offline, with two players in split screen. ODST's Xbox 360 maps
can be read and are being tried with real files.

## Halo CE

The Xbox game's campaign and multiplayer, Halo PC and Custom Edition maps,
MCC Workshop maps, and Halo CE+ Xbox.

- Campaign co-op works on one screen and online.
- Online: the game list, System Link, Direct IP, friends and parties.
  Custom Edition players can join too.
- Dedicated servers for Linux and Windows: see the
  [server guide](../server/README.md).
- Consoles are test builds: the original Xbox, Xbox 360, Wii U and Switch.
  The Xbox 360 joins and hosts online games with the computers.

## Stubbs the Zombie

Stubbs the Zombie (Beta) in **PLAY**. Bring Stubbs's Xbox maps.
[How](stubbs.md).

- All twelve levels, in order. Some scripted moments don't happen yet.
- Two players on one screen: **TWO PLAYER** on the main menu.
- No online play: a Stubbs game doesn't host or join.
- Windows, Mac, Linux and Android.

## SPV3

The SPV3 team's campaign mod, version 3.3.0. [How](spv3.md).

- All 22 levels and SPV3's own menus load, and its Lua scripts run.
- Online co-op is experimental and off by default
  (`network.opensauce_coop`).
- SPV3 3.4 isn't supported yet.
- Windows, Mac and Linux, and the Android app.

## Also

- [Shadowrun](shadowrun.md): FASA's prototype, multiplayer and its
  campaign levels, early. Windows, Mac and Linux.
- Android plays Halo CE, SPV3, Stubbs, and Halo 2 and Halo 3 early.
  FreeBSD plays Halo CE.
