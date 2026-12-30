# Compatibility

What plays where in Chupathingy 0.9.3a: each platform, each set of game
files, and the mods and maps people bring. You need your own copy of every
game. The notes for each game are in [What plays where](features.md), and
the bugs we know about are in [Known issues](known-issues.md).

What the words in the tables mean:

| Word | Meaning |
| --- | --- |
| **Yes** | Plays. |
| **Beta**, **Early**, **Alpha** | Plays, with rough edges and missing pieces. Beta and Alpha are the names the game shows in **PLAY**. |
| **Testing** | In the code, and being tried on real hardware or real files now. |
| **Untested** | Built in, but nobody has played it on that platform yet. |
| **Community** | A port someone else keeps. Ask in its own repository. |
| **No** | Not in that build, or not in the original game. |

## Platforms

| Platform | Halo CE | Halo 2 | Halo 3 | Halo 3: ODST | Halo CE+ Xbox | Stubbs the Zombie | Renderer | Status |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Windows (64-bit) | Yes | Beta | Beta | Alpha | Yes | Beta | Direct3D 12 by default; Vulkan and Direct3D 11; OpenGL as the fallback | Supported |
| macOS (Apple silicon and Intel) | Yes | Beta | Beta | Alpha | Yes | Beta | Metal; OpenGL as the fallback | Supported |
| Linux (AppImage and zip, x86-64) | Yes | Beta | Beta | Alpha | Yes | Beta | Vulkan; OpenGL as the fallback | Supported |
| Steam Deck | Yes | Beta | Beta | Alpha | Yes | Beta | Vulkan | Testing |
| FreeBSD (amd64) | Yes | No | No | No | Yes | Untested | Vulkan; OpenGL as the fallback | Supported |
| Android (64-bit) | Yes | Early | Early | Untested | Yes | Beta | Vulkan; OpenGL ES as the fallback | Supported |
| Original Xbox | Yes | No | No | No | Yes | No | The Xbox's own | Testing |
| Xbox 360 | Yes | No | No | No | Yes | No | OpenGL on Direct3D 9; a native renderer in testing | Testing |
| Wii U | Yes | No | No | No | Yes | No | OpenGL on GX2 | Testing |
| Switch | Yes | No | No | No | Yes | No | deko3d | Testing |
| Xbox Series (UWP) | Community | No | No | No | | No | | Community |
| PS3 | Community | No | No | No | | No | | Community |
| PSP, Vita, PS4, PS5 | Community | No | No | No | | No | | Community |

- Every desktop build is 64-bit. On a 32-bit PC, stay on
  [0.9.3](https://github.com/ChupathingyCE/chupathingyce/releases/tag/v0.9.3):
  its updater offers 0.9.3a, then stops without changing anything. The
  32-bit Linux dedicated server still ships.
- On the Steam Deck, play the Linux AppImage. The Deck has a build of its
  own too, still a test build ([Steam Deck](steamdeck.md)).
- On Android, Halo 2 and Halo 3 are an early look: Halo 2's lighting is
  the classic one and its shadows are off. Gaming handhelds run the same
  app ([Android handhelds](android-handhelds.md)); none has been tested
  by the project yet.
- The renderer can be changed on the setup screen's **RENDERER** row
  ([Settings](settings.md#renderers)).
- The consoles are homebrew test builds, each in its own repository:
  [Xbox](https://github.com/ChupathingyCE/warthog-xbox#readme),
  [Xbox 360](https://github.com/ChupathingyCE/warthog-360#readme),
  [Wii U](https://github.com/ChupathingyCE/warthog-wiiu#readme) and
  [Switch](https://github.com/ChupathingyCE/warthog-switch#readme). The
  Switch port is kept by thelinkin3000.
- The community ports are kept outside this project:
  [Xbox Series](https://github.com/ChupathingyCE/warthog-UWP#readme) and
  [PS3](https://github.com/ChupathingyCE/warthog-ps3). What they play is
  in their own pages.

## Game files and ways to play

Halo 2, Halo 3 and ODST each play from two sets of files: the original
console game's maps, or Halo: The Master Chief Collection's from Steam.
Where each set goes is in [Maps](maps.md#halo-2-and-halo-3-files).

| Game and files | Campaign | Local co-op | Online co-op | Both at once | Split screen multiplayer | Custom games | Matchmaking | Forge | Bots |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Halo CE, Xbox files | Yes | Yes | Yes | Untested | Yes | Yes | Yes | Yes | Yes |
| Halo 2, Xbox files | Early | Up to 4 | Yes | Yes | Yes | Yes | Yes, from the 0.9.3a server update | No | Yes |
| Halo 2, MCC files | Early | Up to 4 | Yes | Yes | Yes | Yes | Yes | No | Yes |
| Halo 3, Xbox 360 files | Early | 2 to 4 | Yes | Yes | Early | Yes | Yes, from the 0.9.3a server update | Early | Yes |
| Halo 3, MCC files | Early | 2 to 4 | Yes | Yes | Early | Yes | Yes | Untested | Yes |
| ODST, MCC files | Alpha | 2 | No | No | No | No | No | No | No |
| ODST, Xbox 360 files | Testing | Testing | No | No | No | No | No | No | No |
| Stubbs the Zombie, Xbox files | Beta | 2 | No | No | No | No | No | No | No |

- **Both at once** is split screen on each computer in an online co-op
  game.
- Halo CE's co-op on one screen is in the Multiplayer menu. Online, it's
  **MULTIPLAYER > ONLINE CO-OP** ([Online](online.md#online-co-op)).
- Halo 2's co-op starts from Halo 2's own sign-in screen, where each
  controller joins. The Xbox had two players. Here it's up to four.
- Halo 3's co-op is split screen for 2 to 4 players, or hosted from the
  campaign lobby. Every co-op player is the Chief for now.
- ODST plays Campaign and Firefight offline. Its Xbox 360 maps can be read,
  and are being tried with real files.
- Halo 2 and Halo 3 each have 4 playlists on MCC's files. On the Xbox and
  Xbox 360 files each gets 7, ranked and social, with 0.9.3a's server
  update. You play with players who have the same set of files.
- Forge is local: a Forge game is played alone. On Halo 3's maps it uses
  Halo 3's own Forge screens. Forge isn't in the console builds.
- Matchmaking servers fill a short match with bots.

## Mods and maps

| Content | Where it goes | Platforms | Online |
| --- | --- | --- | --- |
| Custom Edition maps (Chimera-compressed ones too) | `assets_halo/ce`, with Custom Edition's `bitmaps.map`, `sounds.map` and `loc.map` | Desktop, Android, the original Xbox and Switch | Yes. A map you don't have can come from the host once you allow it |
| Halo PC maps | `assets_halo/pc` | Desktop and Android | Yes |
| HaloMD maps | `assets_halo/md` | Every build | Yes, with the same map file |
| Xbox map packs (Halo CE+ Xbox and others) | `assets_halo/cex`, or a folder named for the pack | Every build, the consoles' too | Yes, with the same pack. Legacy players can't join these games |
| MCC Workshop maps and campaigns (Halo CE and Halo 2), maps (Halo 3). Halo 2 and Halo 3 items play on MCC's files | From the Delta Guide's **WORKSHOP** page | Windows, Mac and Linux | Yes. Joining asks before it downloads |
| MCC custom maps | `assets_halo/mcc` | Desktop and Android | Yes |
| SPV3 3.3.0 | **ADD SPV3** on the setup screen's **MAPS** page | 64-bit desktop builds and Android | Co-op is experimental and off by default |
| OpenSauce maps | `assets_halo/os` | 64-bit desktop builds and Android | Early. A dedicated server can host them for Chupathingy players |
| Chimera Lua scripts | `chimera/lua` beside `assets_halo`, or inside a map | Desktop and Android | Scripts run on your own machine |
| SAPP scripts | On a dedicated server | The server | Yes |
| Art mods (`mods/`: medal icons today) | `mods/<name>/assets/medals` | Desktop and Android | Only you see them |

More on each: [Maps](maps.md), [MCC Workshop](mcc.md), [SPV3](spv3.md),
[Chimera Lua](chimera-lua.md), [Mods](mods.md) and
[Replacing the game's own art](mod-assets.md).

## Playing together

- **Every platform plays in the same Halo CE games.** Computers, phones and
  consoles join each other through the game list, System Link and Direct
  IP.
- **Legacy players, both ways.** Halo CE plays with OpenCE-compatible
  clients, which we call Legacy, on network versions 44, 45 and 46. They
  join our games and we join theirs. The nightly build runs a wire test
  for each ([CI](ci.md#which-tests-run)), and a game against a real OpenCE
  build.
- **Custom Edition players** on Halo PC can join servers that allow them.
- **Halo 2 and Halo 3** play on our own network. Play on the same version
  as the host. Matchmaking on the Xbox and Xbox 360 files needs 0.9.3a.
- **The same files.** A Halo 2 or Halo 3 game is joined by players with the
  host's set of files: MCC, Xbox or Xbox 360. Maps for those games are
  never downloaded from a host.
- **Halo 2 on either set.** On the twelve maps the Xbox shipped with and
  the eleven of its map packs, Xbox and MCC players join the same Halo 2
  game. Each sees their own files. The game plays by the Xbox's rules on
  both. Uplift and District, which only MCC has, still need the host's
  files.
- **Halo 3 on either set.** On Construct, Epitaph, Guardian, High Ground,
  Isolation, Narrows and Valhalla, Xbox 360 and MCC players join the same
  Halo 3 game. Each sees their own files. The Pit, Sandtrap, Snowbound, Last
  Resort and the downloadable maps still need the host's files.
- **Your files carry over.** Saves, profiles and settings stay when you
  update.
