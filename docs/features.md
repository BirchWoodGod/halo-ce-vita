# What plays where

What each game does in Chupathingy 0.9.3. You need your own copy of every
game: Chupathingy doesn't include their files.

- **Works:** plays start to end. Bugs we know about are in
  [Known issues](known-issues.md).
- **Early:** plays, with rough edges and missing pieces.
- **Not yet:** not in this release.
- **None:** the original game doesn't have it.

| | Campaign | Multiplayer | Split screen | Online | Dedicated server | Consoles |
|---|---|---|---|---|---|---|
| **Halo CE** | Works | Works | Works | Works | Works | Early |
| **Halo 2** | Early | Works | Early | Works | Early | Not yet |
| **Halo 3** | Early | Early | Early | Early | Early | Not yet |
| **Stubbs the Zombie** | Early | None | Early | Not yet | Not yet | Not yet |
| **SPV3** | Early | None | Not yet | Early | Not yet | Not yet |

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
- Online: Halo 2 games are in the same game list as everything else. Host
  from Halo 2's menu, or join one. You need the map in your own files; Halo
  2 maps are never downloaded from a host.
- Split screen works, with gaps (the kill feed's font, shadows).
- Dedicated server: our own servers run Halo 2. The server downloads don't
  have it yet; a server built with `configure.py --halo2` does.
- Campaign: off by default. Its levels load and play, but it isn't ready.
  `HALO_H2_CAMPAIGN=1` shows **CAMPAIGN** on Halo 2's main menu.
- Windows, Mac and Linux, 64-bit. Not on Android, the 32-bit builds or the
  consoles.

## Halo 3

Halo 3 (Beta) in **PLAY**. Bring Halo 3 from MCC on Steam, or the Xbox 360
game's maps. [How](halo2.md#halo-3-beta).

- Multiplayer and custom games, with equipment, powerups and turrets.
  Matchmaking and Theater are left off.
- Online: custom games host and join from the same game list.
- The campaign opens from Halo 3's own menu. It is early.
- Windows, Mac and Linux, 64-bit. Not on Android, the 32-bit builds or the
  consoles.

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
- Android plays Halo CE and SPV3. FreeBSD plays Halo CE.
