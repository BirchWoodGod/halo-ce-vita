# The Steam Deck build

**A test build.** The Steam Deck has a build of its own, made from the same
code as the Linux build. From 0.9.3a it's on the release page as
`Chupathingy-<version>-SteamDeck.zip`. The Deck isn't listed as supported
until it has been tested on a real Deck, and the Linux AppImage still runs
there too ([Getting started](play/getting-started.md#steam-deck)).

## What's different from the Linux build

| | The Linux build (AppImage, zip) | The Steam Deck build |
| --- | --- | --- |
| Processor | any x86-64 | the Deck's Zen 2 (`-march=znver2`) |
| Renderer | Vulkan through bgfx, OpenGL one choice away | the same |
| Resolution | the display's own | 1280x800, the Deck's screen, docked too |
| Frame rates in FRAME RATE | 30, 60, 120, 144, Display, Unlimited | 30, 40, 45, 60, 90 (OLED), Display |
| The menus | at the game's frame rate | at 30 frames a second (`tuning.menu_fps`) |
| The wait for a frame | SDL's 1 ms sleeps and a spin at the end | one sleep (`tuning.frame_wait`) |
| Settings page | | **STEAM DECK** in the Guide's SETTINGS |
| Platform it sends | Linux, or SteamOS when Steam says it's a Deck | SteamOS (5) |
| Updates | updates itself | download the next one |
| A network game lost to a sleep | the main menu's error | joined again |

Its settings, maps and logs are in `~/.local/share/chupathingyce`, the same
folder as the AppImage's, so you can switch between them.

The game plays the same: `-march=znver2` changes only how fast the code
runs. The game's sums keep `-ffp-contract=off` and no fast-math, so a
Deck build and a Linux build stay in step in network games and replays.

## Set it up

In Desktop Mode:

1. Unpack the download somewhere in your home folder, for example
   `~/Games/Chupathingy`.
2. Open Steam, then **Games > Add a Non-Steam Game to My Library...**.
   Press **Browse**, set the file type to **All Files**, and pick
   `chupathingy-deck.sh` in that folder. Press **Add Selected Programs**.
3. Start it once from Desktop Mode. The first start asks where your game
   files are, and Game Mode can't show the file picker.
4. Go back to Game Mode and play it from your library.

The script starts `chupathingy` beside it (and makes it executable if the
unpacking dropped that).

## Controls

Keep Steam Input on, with the **Gamepad** layout: the game sees one Xbox
controller and shows the Deck's buttons.

- **Back and Start together** open the Delta Guide. The Steam button is
  Steam's.
- In the menus, any controller opens and moves in the Guide when one person
  plays (#1241).
- With Steam Input off, the game reads the Deck's controls itself. Under
  Game Mode it holds them while Steam's menus are open, and the controller
  no longer stalls a frame every few seconds.

## Sleep

Pressing the power button in a game puts the Deck to sleep, and the game
stops with it. A host waits 15 seconds for a machine it doesn't hear from,
so a longer sleep loses a game you joined. After the wake the game goes
back to the main menu and joins the same game again, the way a join that
left for a missing map does once it's downloaded. That's for games you
joined on the local network or through an invite. A shorter sleep doesn't
lose the game: it catches up with the host and goes on. The log says how
long the Deck slept (`steam deck: woke from a sleep of ...`).

A game you host isn't joined again: it goes on after the wake, but players
who joined it lose it after 15 seconds of the sleep.

## The STEAM DECK page

In the Guide's **SETTINGS**:

| Row | Setting | |
| --- | --- | --- |
| FRAME RATE | `display.max_fps` | 30, 40, 45, 60, 90 (the OLED Deck only), or Display, which follows Steam's refresh slider |
| V-SYNC | `display.vsync` | |
| MENU FRAME RATE | `tuning.menu_fps` | 30 by default. OFF draws the menus at the game's rate |
| FRAME WAIT | `tuning.frame_wait` | SLEEP by default, PRECISE as the other builds |
| PRESET | `display.preset` | Performance turns the costly effects down |
| HDR | `display.hdr` | HDR DISPLAY is on the OLED Deck only, and needs Steam's HDR on |

The LCD Deck's screen is 60 Hz and SDR, so its page doesn't offer 90 or HDR
DISPLAY. A config.toml from an OLED Deck runs at 60 there, with HDR as TONE
MAPPED, and keeps its values for the OLED Deck.

For a lower resolution with FSR, set it in Steam: the game's **Properties >
Game Resolution**, then the Quick Access menu's **Performance > Scaling
Filter > FSR**. Gamescope upscales the picture, so the game draws fewer
pixels.

## Build it

```
python3 tools/ci_build.py steamdeck release
```

That's `configure.py --portable --release --halo2 --steam-deck` and `ninja
linux64`, into `dist/chupathingyce-steamdeck-release`. Like the Linux build,
it's built against Debian 11's glibc 2.31, which is what the Steam Linux
Runtime 3 (sniper) has. The Build workflow's `steamdeck` job checks that its
libraries load in sniper's container. 

## What only a real Deck can test

- Game Mode: the first start, the controls with Steam Input on and off,
  Steam's menus over the game, and the Guide.
- The frame rates under the refresh slider, and the battery against the
  AppImage.
- The OLED Deck: 90 Hz, and HDR through gamescope.
- Sleep and wake, in the menus and in a network game.
