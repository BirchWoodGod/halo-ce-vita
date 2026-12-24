# What plays where

What each game does in Chupathingy 0.9.3. You need your own copy of every
game: Chupathingy doesn't include their files.

- **Works:** plays start to end. Bugs we know about are in
  [Known issues](known-issues.md).
- **Early:** plays, with rough edges and missing pieces.
- **Stand-ins:** our own screens in place of the game's. They work, but
  they aren't the real thing.
- **Not yet:** not in this release.
- **None:** the original game doesn't have it.

| | Menus | Campaign | Multiplayer | Split screen | Online | Dedicated server | Consoles |
|---|---|---|---|---|---|---|---|
| **Halo CE** | Works | Works | Works | Works | Works | Works | Early |
| **Halo 2** | Works | Early | Works | Early | Works | Early | Not yet |
| **Halo 3** | Stand-ins | Early | Early | Early | Early | Early | Not yet |
| **Stubbs the Zombie** | Works | Early | None | Early | Not yet | Not yet | Not yet |
| **SPV3** | Works | Early | None | Not yet | Early | Not yet | Not yet |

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

## Halo 2

Halo 2 (Beta) in **PLAY**. Bring Halo 2 from MCC on Steam, or the original
Xbox game's maps, and a `bloodgulch.map` from your Halo CE. [How](halo2.md).

- Multiplayer: Halo 2's own menus, maps and HUD, dual wielding, vehicles,
  and seven game types (Slayer, Capture the Flag, Assault, Oddball, King of
  the Hill, Territories and Juggernaut).
- Online: Halo 2 has its own game list. Host
  from Halo 2's menu, or join one. You need the map in your own files; Halo
  2 maps are never downloaded from a host.
- Split screen works, with gaps (the kill feed's font, shadows).
- Dedicated server: our own servers run Halo 2. The server downloads don't
  have it yet; a server built with `configure.py --halo2` does.
- Campaign: off by default. Its levels load and play, but it isn't ready.
  `HALO_H2_CAMPAIGN=1` shows **CAMPAIGN** on Halo 2's main menu.
- The Xbox game's maps play too, not only MCC's. Halo 2 reads their own
  textures and sounds, and MCC's files, if you have them, come second. In our
  tests today, Cairo Station and Metropolis were played to the end on the
  Xbox files.
- Windows, Mac and Linux, 64-bit, and early on the 64-bit Android app
  ([how](halo2.md#on-android)). Not on the 32-bit builds or the consoles.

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

Halo 3 (Beta) in **PLAY**. Bring Halo 3 from MCC on Steam, or the Xbox 360
game's maps. [How](halo2.md#halo-3-beta).

- The menus are stand-ins for now. With MCC's files, the main menu and the
  custom games lobby are our own basic front end, and the pause menu and
  carnage report are our own panels in Halo 3's places. With the Xbox 360
  game's files, the menus, lobbies, pause menu and carnage report are drawn
  from Halo 3's own screens, but in our font, without their animations and
  sounds, and without the roster's and maps' pictures.
- Multiplayer and custom games, with equipment, powerups and turrets.
  Matchmaking and Theater are left off.
- Online: custom games host and join from Halo 3's own game list.
- The campaign opens from Halo 3's own menu. It is early.
- Windows, Mac and Linux, 64-bit, and early on the 64-bit Android app
  ([how](halo2.md#on-android)). Not on the 32-bit builds or the consoles.

## Stubbs the Zombie

Stubbs the Zombie (Beta) in **PLAY**. Bring Stubbs's Xbox maps.
[How](stubbs.md).

- All twelve levels, in order. Some scripted moments don't happen yet.
- Two players on one screen: **TWO PLAYER** on the main menu.
- No online play: a Stubbs game doesn't host or join.
- Windows, Mac and Linux.

## SPV3

The SPV3 team's campaign mod, version 3.3.0. [How](spv3.md).

- All 22 levels and SPV3's own menus load, and its Lua scripts run.
- Online co-op is experimental and off by default
  (`network.opensauce_coop`).
- SPV3 3.4 isn't supported yet.
- Windows, Mac and Linux, 64-bit, and the 64-bit Android app.

## Also

- [Shadowrun](shadowrun.md): FASA's prototype, multiplayer and its
  campaign levels, early. Windows, Mac and Linux.
- Android plays Halo CE, SPV3, and Halo 2 and Halo 3 early. FreeBSD plays
  Halo CE.
