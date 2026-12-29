<p align="center"><img src="docs/logo.png" width="200" alt="Warthog Vita"></p>

<h1 align="center">Warthog for Vita</h1>

<p align="center"><b>Chupathingy on the PlayStation Vita.</b></p>

<p align="center">
<a href="https://github.com/ChupathingyCE/chupathingyce">The game (Chupathingy)</a> ·
<a href="https://stats.chupathingy.org">Games online now</a> ·
<a href="https://chupathingy.org">chupathingy.org</a> ·
<a href="https://discord.gg/chupathingy">Discord</a>
</p>

<p align="center">
<a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-blue" alt="License: GPL-3.0-or-later"></a>
<a href="https://discord.gg/chupathingy"><img src="https://img.shields.io/discord/1555995995555365045?label=discord&color=5865F2" alt="Discord"></a>
</p>

Warthog for Vita is [Chupathingy](https://github.com/ChupathingyCE/chupathingyce)
built for the PlayStation Vita: the Halo: Combat Evolved decompilation, and
Chupathingy's Halo 2 and Halo 3 modes, on the same game code as the Windows,
Mac, Linux and Android builds and the other Warthog ports (the original Xbox,
the Xbox 360, the Wii U and the Switch). It runs as homebrew on a Vita with
HENkaku or Ensō, with no emulator. Its network code is the game's, so it is
built to play with the PCs and the other consoles.

This repository holds the Vita's own code. The game is the `chupathingyce`
submodule, and the shared code's console hooks live there.

**You need your own copies of the games.** No game files are included, and
nothing from Sony's SDK: the port is built with VitaSDK's free tools.

Halo CE Vita, the port this one follows, stays in this repository's history
and releases, up to 1.1.3.

## Status

A public beta, version 0.9.3. One app, **Warthog**, holds three games; a
screen at the start, **CHOOSE A GAME**, picks one.

| Game | What is in the beta | From which of your files |
| --- | --- | --- |
| Halo: Combat Evolved | the campaign and multiplayer, split screen and co-op with paired controllers | the Xbox disc's maps, read on the Vita |
| Halo 2 | multiplayer maps with up to 4 bots; campaign levels start and play, less tested | Xbox files, made into Vita levels on your PC |
| Halo 3 | multiplayer maps with up to 4 bots; slow (see [Known problems](#known-problems)) | Xbox 360 files, made into Vita levels on your PC |

Numbers below are measured on a PS Vita 2000 unless a line says "the
emulator" (Vita3K). What has only been proven in the emulator, or not at all,
is said where it comes up, and listed under [Known problems](#known-problems).

## What you need

- **A PS Vita or PS TV on firmware 3.60 to 3.74 with HENkaku or Ensō, and
  VitaShell.** Warthog is developed and measured on a PS Vita 2000.
- **Not yet tried on a PS TV.** Whether a PS TV needs a whitelist plugin to
  start Warthog is not known. What we can say from the code: the package
  asks for nothing PS TV-specific, and its controls are read the PS TV's way
  too (the first controller is Player 1). If the PS TV says the app is not
  compatible, a whitelist plugin (DolcePolce is the usual one) is the thing
  to try. A PS TV has no touch screen or motion sensor, so the touch buttons
  and gyro aiming are not there.
- **The system's shader compiler on your Vita, `ur0:data/libshacccg.suprx`.**
  It is Sony's file, so Warthog never includes it; most Vitas set up for
  homebrew already have it (many homebrew games need it, and their guides
  show how to copy it out of your own Vita's firmware). What Warthog does
  with it: the shader programs its levels are known to use come compiled
  inside the app (`shaders.pak`), and anything else is compiled on the Vita
  the first time it is drawn and kept in `shaders/` on the card. Without the
  file Warthog still starts, and whatever needs a program that is not in the
  app is simply not drawn. In our emulator runs of the three games the app
  had 1,151 programs and about 30 more were compiled along the way, so
  expect a few things missing without the file. What exactly is missing on
  a real Vita without it has not been looked at; if something is not drawn,
  check `halo.log` for "no libshacccg.suprx".
- **Your own game files.** Warthog never provides maps, disc images or other
  game data, and never links to them. Don't share yours.
  - Halo: Combat Evolved: the original Xbox disc's `maps` folder (`ui.map`,
    `bloodgulch.map`, `a10.map` and the rest), or the disc image.
  - Halo 2: the original Xbox game's files.
  - Halo 3: the Xbox 360 game's files.
  - The PC app also reads Halo: The Master Chief Collection from Steam.
    Levels made from MCC's files have not been tested on a Vita.
- **For Halo 2 and Halo 3: a PC with the Chupathingy desktop app**, Windows
  or Linux (a Mac build exists; setting up a Vita from it is untested). The
  Vita is too small to prepare those games' levels itself, so the PC makes
  them from your files and sends them. Halo: Combat Evolved needs no PC.
- **Room on the memory card.** Measured from the beta's build and our test
  card:

  | What | Size |
  | --- | --- |
  | The app (`warthog.vpk`, three programs) | 53 MB, and the same again while VitaShell installs it |
  | Each update the app downloads | up to 53 MB; it keeps the version before, so allow 110 MB for updates |
  | Halo: Combat Evolved: the disc's maps | 1.8 GB (plus the disc image, if you copy from one, until you delete it) |
  | Halo: Combat Evolved: the maps' cache files, written as you play | about 1 GB after every level; allow 1.5 GB |
  | Halo 2: your own files the Vita reads | 0.3 to 0.8 GB (menus and shared files, plus each map) |
  | Halo 2: each made level | 60 MB a multiplayer map, about 155 MB a campaign level |
  | Halo 3: your own files the Vita reads | about 250 MB of shared files, plus about 100 MB a map |
  | Halo 3: each made level | about 160 MB |

  Halo: Combat Evolved alone fits a 4 GB card with little to spare. For all
  three games use 16 GB or more. Setup on the PC shows the exact size before
  it sends anything.

## Getting started

### 1. Install the app

1. Copy `warthog.vpk` to the Vita and open it in VitaShell. The bubble is
   **Warthog** (title ID `WRTV00001`). It sits next to Halo CE Vita and
   doesn't touch it or its saves.
2. If VitaShell warns that the homebrew has "extended permissions", that is
   the build that can update itself: it may write into its own app folder,
   which is where it keeps a downloaded update. Say yes. A build without the
   warning works the same but is updated by installing a new VPK.

Test builds are a separate app, **Warthog Dev** (`WRTD00001`), with their own
folder, `ux0:data/warthog-vita-dev/`.

If you set your Vita up from the PC first (step 4), the PC puts the install
file on the card for you, in `ux0:data/warthog-vita/install/warthog.vpk`:
open that in VitaShell.

### 2. First start: the Halo: Combat Evolved maps

Put your game files on the memory card, one of these ways:

- your Halo: Combat Evolved disc image for the original Xbox (`.iso` or
  `.xiso`) in `ux0:data/warthog-vita/`, `ux0:data/` or `ux0:`, or
- the disc's `maps` folder copied to `ux0:data/warthog-vita/maps/`.

If Halo CE Vita is installed, its maps work too (`ux0:data/haloce-vita/maps/`,
or Project Ark's `ux0:data/project-ark/maps/`): nothing to copy.

Start Warthog. The first start shows what it found:

- **Copy the maps from** *your image*: Warthog checks it's Halo's Xbox disc
  and that the card has room, then copies the maps folder (about 1.8 GB)
  into `ux0:data/warthog-vita/maps/`. Keep Warthog open while it copies (the
  PS button is off until it's done); Circle cancels, and a cancelled copy
  leaves nothing behind. Afterwards you can delete the disc image.
- **Use Halo CE Vita's maps where they are**: Warthog reads them from there,
  and remembers the choice (`maps_source.txt`). When those are the only maps
  on the card and there's no disc image, Warthog just uses them, without
  asking.

With nothing found, Warthog says where the maps folder goes, which maps it
needs, and where a disc image can go. Triangle looks again.

The first load of each map takes a while: the game writes the map's cache
file to the memory card. Later loads are quicker.

### 3. YOUR GAMES, and your old saves

The first start then shows two more screens, once each. Both have Continue or
Not now, and both are in **Settings > Network Setup** later.

- **YOUR GAMES**: what is ready to play on this Vita. It lists the Halo 2
  and Halo 3 levels it finds, says which need sending again, and shows the
  Vita's Wi-Fi address for the PC. With none yet it gives the steps for the
  PC. Halo: Combat Evolved plays either way.
- **COPY YOUR OLD SAVES?**: shown if Project Ark or Halo CE Vita left
  profiles on the card. Warthog only copies; the old app and its saves stay
  as they are. Names, colours, controls and finished levels come across; a
  level you were in the middle of starts again.
  [docs/vita-first-start.md](docs/vita-first-start.md) lists exactly what is
  and is not copied. This has been tested with made-up folders laid out as
  those apps write them, not yet with a real player's card.

### 4. Halo 2 and Halo 3: make the levels on your PC and send them

1. On the PC, open Chupathingy, then **Maps**, then **Set Up Your Vita**. It
   is a step-by-step guide; you can press Next all the way through.
2. **Your games**: it asks before it looks for Halo: The Master Chief
   Collection in Steam, and finds the Xbox and Xbox 360 files Chupathingy
   already has. Other Options takes a folder or a disc image of your own.
   Your files are only read.
3. **Pick your levels**, then it **makes** them. A multiplayer map takes
   about 10 to 40 seconds on a PC, once.
4. **Find your Vita**, one of three ways. It asks before it looks, and you
   confirm the one it found before anything is written:
   - **USB cable**: in VitaShell press Start, set SELECT button to USB,
     then press Select: the memory card shows up on the PC as a drive.
   - **Card reader**: the Vita's memory card (or the microSD of an SD2Vita)
     in the PC.
   - **Wi-Fi**: in VitaShell press Start, set SELECT button to FTP, then
     press Select: the Vita shows its address. Warthog's YOUR GAMES screen
     shows it too. The PC and the Vita must be on the same network.
5. **Send**. Only what the Vita doesn't have is sent, with sizes and the time
   left. Quitting part way breaks nothing: the next send goes on.
6. On the Vita, start Warthog. The levels are in YOUR GAMES and the game is
   in CHOOSE A GAME.

The PC writes only inside Warthog's own folder on the card
(`ux0:data/warthog-vita/`): the made levels in `vitamaps/`, and the maps of
yours that the Vita reads for them in `maps_halo2_xbox/` and
`maps_halo3_xbox360/`.

After an update of Warthog or of Chupathingy some levels may need making
again. Warthog says which ("Send updated levels from your PC"), and Set Up
Your Vita then opens on **Update**: it remakes what changed and sends only
the changed parts, usually a few MB.

What is tested: levels made on a Linux PC run on a real Vita (put there
with our test tools). The guide itself has only sent to stand-ins for the
card and for VitaShell's file server, on Linux: its own send to a real Vita,
by cable, card or Wi-Fi, is still to be proven. On Windows the guide is
built and its parts are tested, but nobody has yet made a level there.

### 5. Choosing a game

When more than one game can be started, Warthog opens on **CHOOSE A GAME**:
Halo: Combat Evolved, Halo 2, Halo 3. Cross starts the one the bar is on;
Triangle opens YOUR GAMES. A game that can't be started stays in the list,
dimmed, and the screen says why and the one thing to do.

To come back to it: **Settings > Network Setup > SWITCH GAME** in Halo:
Combat Evolved, **OTHER GAMES** on Halo 2's main menu, **Other Games**
(Circle) on Halo 3's first screen. Each game is a program of its own inside
the app, so switching takes a few seconds.

### 6. The movies (optional)

Halo: Combat Evolved's intro, the attract videos of an idle main menu and
the credits are movie files on your disc (its `bink` folder), in a format
the Vita can't play. Without them the game is complete but for those: no
intro, no attract videos, and the campaign ends without the credits movie.

To have them, convert your own copies to H.264 MP4 on a computer and put
them in `ux0:data/warthog-vita/movies/` under the same names (`intro.mp4`,
`credits.mp4`, `attract1.mp4`, `attract2.mp4`, `attract3.mp4`), for example
with [ffmpeg](https://ffmpeg.org):

```
ffmpeg -i intro.bik -c:v libx264 -profile:v baseline -level 3.1 -pix_fmt yuv420p \
       -vf scale=640:-2 -c:a aac -b:a 128k -movflags +faststart intro.mp4
```

Keep the Baseline profile (the Vita shows Main and High profile's B-frames
as white frames) and a picture no larger than 960x544. If Halo CE Vita is
installed and you made its movies, there is nothing to do: Warthog plays
them from `ux0:data/haloce-vita/movies/`. Start or any face button skips a
movie. Movies added or removed are noticed at the next start; a file the
Vita's player can't show is skipped, and `halo.log` says why. With
`skip_intro = true` under `[display]` in `config.toml` the game goes
straight to the main menu with the movies in place.

So far the movies are checked in the emulator only, with test clips: on a
real Vita they are still to be tested.

## Updates

Warthog can update itself, without VitaShell, when its copy was built to (the
last point below).

- **Settings > Network Setup > Updates** has CHECK FOR UPDATES (on or off),
  CHANNEL, CHECK NOW and, when there is one, INSTALL UPDATE.
- With CHECK FOR UPDATES on, Warthog asks once each time it starts, with one
  small request. When it found a newer version, the next start asks before
  the game loads: update now, not now, or stop checking. Nothing is
  downloaded unless you say so. With no Wi-Fi it says nothing.
- An update is about 50 MB (the three programs). Warthog checks the card has
  room first. A download that is cut off goes on from where it stopped. A
  file that did not change since your version is copied on the card, not
  downloaded again (today that is the shader file: the three programs
  change with every version).
- Every file is checked against a signed list before it is used. The new
  version starts the next time you open Warthog. If it fails to start twice,
  Warthog goes back to the version before by itself and tells you.
- **Channels**: STABLE (the default), BETA and NIGHTLY, steadiest first.
  Beta and Nightly get versions sooner and with less testing.
- **To turn checks off**: set CHECK FOR UPDATES to off, or answer "stop
  checking" when asked. CHECK NOW still works.
- An update never touches your maps, your made levels or your saves. When a
  version changes how saves are stored, Warthog first copies `saves/` to a
  dated folder beside it.
- The version on the Vita's LiveArea is the installed VPK's and does not
  change with an update. Warthog's own screens and `halo.log` say the
  version that is running, as "0.9.3 (build 12)".
- A copy that says "This copy of Warthog cannot update itself" was built
  without the permission to write its own folder: install the new VPK with
  VitaShell instead. Your settings, levels and saves stay.

[docs/vita-updater.md](docs/vita-updater.md) has how it works. Proven in the
emulator and in tests on a PC; on a real Vita the updater has not yet
downloaded and started an update.

## The Vita going to sleep

Warthog keeps the Vita awake only while you press buttons, during a cutscene,
while a level loads, and while it copies, sends or downloads. Left alone in a
menu or paused, the Vita dims and sleeps at its own standby setting, as in
any app. Close Warthog when you stop playing: an app left open still uses the
battery. So far this is checked in the emulator (Warthog stops holding the
Vita awake once idle). On a real Vita, sleeping from a menu and waking again,
above all in the middle of a network game, are still to be tested.

## What never ships

No game data is in the app, in an update or in the PC's install file. Every
build lists what its VPK holds and fails if there is anything else
(`tools/vita_vpk_check.py`). The beta's VPK is ten files:

| File | What |
| --- | --- |
| `eboot.bin`, `halo2.bin`, `halo3.bin` | the three programs, built from this repository and the game's |
| `shaders.pak` | compiled shader programs (the renderer's own, generated from render states; no game file) |
| `sce_sys/param.sfo`, `icon0.png`, `pic0.png`, `livearea/contents/bg.png`, `startup.png`, `template.xml` | the bubble and its LiveArea |

No maps, levels, textures, sounds, text or scripts from any Halo game, and no
system module (not `libshacccg.suprx`). The menus' layout files, the HUD
sheets and the fonts built into the programs are Chupathingy's own. Warthog
reads your game files where you put them and writes only to its own folder.

## Saves, and where things are

Everything is in `ux0:data/warthog-vita/`:

| What | Where |
| --- | --- |
| Settings | `config.toml` |
| Halo: Combat Evolved's maps | `maps/` (or Halo CE Vita's, read where they are) |
| Where the maps are read from, when they aren't in `maps/` | `maps_source.txt` (delete it to choose again) |
| Halo 2 and Halo 3 levels made on your PC | `vitamaps/halo2/`, `vitamaps/halo3/` |
| The movies, if you made copies (optional) | `movies/` (or Halo CE Vita's, read where they are); `bink/` holds a 12-byte stand-in for each, made by Warthog |
| Your Halo 2 and Halo 3 maps that the Vita reads for them | `maps_halo2_xbox/`, `maps_halo3_xbox360/` |
| Saves, profiles and the maps' cache files | `saves/` |
| A copy of the saves made before an update that changes them | `saves-backup-<day>-b<build>/` (yours to delete) |
| Your own profiles that an old app's took the place of, when you picked that | `saves-replaced/` |
| Which first-start screens have been shown | `first_start.txt` (delete it to see them again) |
| The game chosen last | `last_game.txt` |
| The game's log | `logs/debug.txt` |
| The Vita side's log | `halo.log` (the run before: `halo-prev.log`) |
| Shader programs compiled on the Vita | `shaders/` |
| The updater's notes | `update/` |
| A downloaded update's files | `ux0:app/WRTV00001/update/` (in the app's own folder) |

Deleting the Warthog bubble removes the app and any downloaded update. It
leaves `ux0:data/warthog-vita/`, so your maps, levels, settings and saves are
there when you install it again.

## Known problems

Honest and current for the beta. Numbers are from a PS Vita 2000.

**Halo 3**
- It is slow. Guardian alone runs at 11 to 38 frames a second depending on
  the view; with 4 bots, 7 to 12. A level takes about 30 seconds to load.
- The campaign is not there: a campaign level loads as an empty level, with
  no enemies, scripts or objectives. CAMPAIGN is dimmed.
- Halo 3's own sounds are not there: the Vita build cannot decode them yet
  and plays stand-in sounds.
- The Xbox 360's main menu is not there: Halo 3 opens on a plain custom
  games screen (HOST GAME with bots works; FIND GAME and ONLINE GAMES have
  not been run on a Vita).
- Missing or different: grass and ferns, spike grenades and firebombs can't
  be carried, the flare doesn't white out the screen, the bubble shield's
  surface, Sandtrap's automatic turrets. Textures are capped at 256 pixels
  and the picture is drawn at 50 to 62 % and scaled up.

**Halo 2**
- Multiplayer maps run at about 34 to 36 frames a second alone and about 28
  with 4 bots (Lockout, Midship). More than 4 bots is not offered.
- Campaign levels run near 28 frames a second (Outskirts and Quarantine
  Zone, the two measured), with little memory to spare. The others load in
  the emulator and have not been played on a Vita.
- The energy sword has no blade. Button prompts on the HUD show the Xbox's
  pictures. Only Slayer has been played.
- Playing with a PC: the PC has to be told to use the Vita's level of detail
  by hand; this is not set up automatically yet.

**Halo: Combat Evolved**
- The Silent Cartographer's landing dips to 24 frames a second; the level
  then runs at 39 to 46, and thick smoke filling the screen drops it to 11
  to 20. The game aims for 30.
- The intro, attract and credits movies play only from MP4 copies you make
  of your own (Getting started, 6); without them they are skipped.
- No Custom Edition or Halo PC maps: the first start says so when a disc
  image or a folder has them.
- Each checkpoint stops the picture for about a second.

**All three**
- Online play through Delta (Online Games, Link Profile, friends, parties)
  is in the build but not tested enough to count on.
- The Delta Guide (Select + D-pad down) opens but has not been seen drawing
  in the emulator on this version; treat it as untested.
- Not proven on a real Vita yet, only in the emulator or on a PC: the
  updater end to end, the three-program package installed with VitaShell,
  sending levels over Wi-Fi, copying old saves from a real card, and the
  Vita sleeping from a menu.
- A PS TV has not been tried at all.

## Troubleshooting

- **"Send it again from your PC" / a level is dimmed.** The level was made
  for another version. On the PC open Chupathingy, Maps, Set Up Your Vita:
  it opens on Update and sends only what changed.
- **"Its original map is not on this Vita."** The made level is there but
  your own map file it reads is not, or is another copy. Send the level
  again with Set Up Your Vita, which sends the map with it.
- **The PC can't find the Vita over Wi-Fi.** VitaShell must be open with its
  file server running (Select), and the Vita awake: it stops when the Vita
  sleeps. Both must be on the same network. Type the address the Vita shows
  if the search finds nothing. A cable or a card reader needs no Wi-Fi.
- **A send stopped half way.** Start it again: it goes on, and a level is
  only used once all of it has arrived.
- **The Vita won't switch on.** A battery run completely flat needs to
  charge for a while (half an hour on its own charger) before the Vita will
  start. Close Warthog when you are done so it can't drain the battery.
- **Something isn't drawn.** See the shader compiler under
  [What you need](#what-you-need).
- **An update keeps failing, or you want the installed version back.**
  Install `warthog.vpk` again with VitaShell. That replaces the app and
  removes any downloaded update; settings, maps, levels and saves stay.
- **Start completely fresh.** Delete `first_start.txt` to see the first
  screens again, `config.toml` to reset the settings. Don't delete `saves/`
  unless you mean to lose your profiles.

## Controls

| Vita | Xbox |
| --- | --- |
| Cross | A |
| Circle | B |
| Square | X |
| Triangle | Y |
| L | Left trigger |
| R | Right trigger |
| Left stick, right stick | The sticks |
| D-pad down | Left stick click (crouch) |
| D-pad up | Right stick click (zoom) |
| D-pad left | Black |
| D-pad right | White |
| Start | Start |
| Select | Back |
| Select + D-pad down | The Delta Guide (opens and closes it) |

In the menus the D-pad moves the selection. Touching the front screen moves it too.

- Touch buttons: Settings, Controls Setup, TOUCH gives the screen's corners
  and edges and the rear pad's halves a button each (all off at first), and
  GYRO turns on aiming by turning the Vita.
- The system keyboard opens for text boxes: names, passwords and searches.
- Split screen and co-op with controllers paired with the Vita: set PAIRED
  CONTROLLERS to OWN PLAYER (Settings, Controls Setup), and the first one is
  Player 2's. Otherwise a paired controller plays as Player 1.
- In Halo 2 and Halo 3, prompts name the Vita's own controls.

## Settings

The settings are in `ux0:data/warthog-vita/config.toml`, the same file and
settings as on the PC and Android builds. The first start writes it with
every setting, commented out at its default. Remove the `# ` in front of
one, change its value and save. The menus' Settings change the same file.

## Reporting problems

1. Right after the problem, copy `logs/debug.txt` and `halo.log` from
   `ux0:data/warthog-vita/` to your computer. After a crash, also copy the
   newest `psp2core-*.psp2dmp` from `ux0:data/`.
2. Tell us in #bug-reports on the
   [Discord](https://discord.gg/chupathingy) what you were doing, which of the
   three games it was, and the version the log's first line says, and attach
   the files.

## Building it yourself

Clone with the game:

```sh
git clone --recursive https://github.com/ChupathingyCE/warthog-vita.git
cd warthog-vita
```

(In a clone you already have: `git submodule update --init`.)

You need [VitaSDK](https://vitasdk.org) with its SDL3 package (in `VITASDK`,
or `--vitasdk DIR`), clang, lld, Python 3 and [ninja](https://ninja-build.org/).
clang compiles the game and VitaSDK's GCC compiles and links the Vita side.
No game files are needed to build.

The whole app, its three programs in one package, is one command:

```sh
python3 tools/vita_package.py                     # build/vita/warthog.vpk
python3 tools/vita_package.py --build-number 12 --unsafe --out release
```

It configures, builds, and checks what is in the VPK. `--build-number N` is
the "build N" the app says it is (and the order of versions for the
updater), `--unsafe` makes the app that may update itself, `--dev` makes the
dev build, and `--out DIR` copies the VPK and its list of contents there.
The same in two steps:

```sh
python3 chupathingyce/configure.py --console-port port/vita --release --vita-all-games [--vitasdk DIR]
ninja vita
```

`--vita-all-games` builds `eboot.bin` (Halo: Combat Evolved) and, in
`build/vita/halo2/` and `build/vita/halo3/`, the Halo 2 and Halo 3 programs
with their own memory layouts, and packs them as `halo2.bin` and `halo3.bin`.
Without it the build is one program: Halo: Combat Evolved alone, or with
`--vita-halo2` and `--vita-halo2-device` or `--vita-halo3-device` a test
version of one of the other two.

`configure.py` is the game's, and `port/vita/build.py` adds the Vita's
targets to it. The game's
[docs/building.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/building.md),
"Console ports", has the layout and the options every console takes.
`--release` makes the release build (`WRTV00001`, `ux0:data/warthog-vita`).
Without it the build is a dev build (`WRTD00001`, `ux0:data/warthog-vita-dev`),
which stops at the first failed assertion and logs it. `--vita-title-id` and
`--vita-data-folder` choose others. The version is the game's `VERSION` and
the build number; both go into the three programs, `param.sfo` and the
update's list from that one configure.

[port/vita/README.md](port/vita/README.md) has the port's own account: the
two compilers, the memory, the renderer and the debug switches;
[docs/vita-updater.md](docs/vita-updater.md) how a release's update files
are made and signed. Changes to the game itself go to
[ChupathingyCE/chupathingyce](https://github.com/ChupathingyCE/chupathingyce).
Until one is merged, the fixed file is kept whole in
[`port/vita/overrides/`](port/vita/overrides/README.md).

## Generative AI

This port was made with heavy use of generative AI tools. A person decides
what to build, reviews every change, tests it on the console and is
responsible for it. The game's
[policy](https://github.com/ChupathingyCE/chupathingyce/blob/main/CONTRIBUTING.md#using-ai-tools)
applies to contributions here.

## License

Warthog for Vita is free software: you can redistribute it and modify it
under the terms of the GNU General Public License as published by the Free
Software Foundation, either version 3 of the License or (at your option) any
later version (`GPL-3.0-or-later`). It comes with no warranty. The full text
is in [LICENSE](LICENSE). The game's console SDK permission
([docs/license.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/license.md#console-sdk-permission))
applies to it too.

- **The Vita port** is BirchWood's work, contributed under
  GPL-3.0-or-later.
- **The game** (`chupathingyce/`) is under its own repository's license,
  with its third-party code, fonts and art under theirs.
- **Third-party code** keeps its own license, beside it: TLSF (BSD) in
  `port/vita/third_party/tlsf`. The build links VitaSDK's newlib, SDL3 and
  the system's stub libraries from your VitaSDK install. None of them is
  included here.
- **No console SDK.** The port is built only with free, legally available
  tools and libraries. Nothing from Sony's SDK is in this repository, and
  none of it may be committed.
- **The icon** is Chupathingy's own (the game's `port/art/icon.svg`).
- **Halo itself is not covered.** The license covers the work of this
  repository's and Chupathingy's authors. It gives no rights in Halo, its
  maps or anything else Microsoft owns.

## Credits

- The decompilation: [punpckhdq/halo](https://github.com/punpckhdq/halo) and
  [bnunu/halo-1](https://github.com/bnunu/halo-1), of the Xbox build 2342.
- The game: [Chupathingy](https://github.com/ChupathingyCE/chupathingyce)
  and its contributors, and OpenCE and its contributors before it.
- Warthog, the consoles' line: [Milenko](https://github.com/MrMilenko) and
  contributors.
- The Vita port: BirchWood ([BirchWoodGod](https://github.com/BirchWoodGod)),
  its maintainer.
- The toolchain and libraries: [VitaSDK](https://vitasdk.org), SDL3, and the
  libraries the game uses, with their licenses in the game's
  `port/third_party`.

## Links

- The game: [ChupathingyCE/chupathingyce](https://github.com/ChupathingyCE/chupathingyce)
- Games online now: [stats.chupathingy.org](https://stats.chupathingy.org)
- Discord: [discord.gg/chupathingy](https://discord.gg/chupathingy)
  (#bug-reports for problems, #dev for development)

Halo is a trademark of Microsoft, and PlayStation Vita a trademark of Sony
Interactive Entertainment. Warthog for Vita is a fan project, not made or
endorsed by Microsoft, Bungie, 343 Industries or Sony, and includes none of
the game's content. The code is released under the GNU GPL, version 3 or
later (see [License](#license)).
