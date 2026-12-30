# Setting up a Vita from Setup

Setup's MAPS page has SET UP YOUR VITA: a step-by-step guide that takes the
Halo games on this computer and puts their levels on a Vita running Warthog,
ready to play. This page says what it does, where things go, and what is
tested on which system. The screens themselves are written for players and
need none of this.

Code: `port/linux/src/vita_wizard*.c` (the header, `vita_wizard.h`, has the
map of the parts), `port/windows/src/win32_vita_wizard.c`,
`port/macos/src/macos_vita_wizard.c`. Test: `tools/test_vita_wizard.py`.

## The steps

1. **Your games.** Setup asks before it looks in Steam's folders, then finds
   Halo: The Master Chief Collection there (the app's own finder, plus each
   system's usual Steam folders). The sets of files already in the data folder
   (MAPS' own) are found without asking. Behind OTHER OPTIONS: a folder of Xbox
   or Xbox 360 files, a disc image (taken in as ADD MAPS FROM A FILE does), or
   an MCC folder Steam doesn't list. Each game shows where it is read from; a
   game found in two places switches between them with left and right.
2. **Pick your levels.** The multiplayer levels are ticked; missions and Halo:
   Combat Evolved (the whole game) are rows of their own.
3. **Make the levels.** `chupathingy --make-vita-maps`, one copy per game, only
   the levels that are not made yet by this build from this map.
4. **Find your Vita.** Three ways: its USB cable (VitaShell's USB mode shows
   the memory card as a drive), the memory card in a card reader, or Wi-Fi.
   For the first two Setup asks, then looks at this computer's removable
   drives only, and offers only a drive with a Vita's own folders. For Wi-Fi it
   asks, then searches this computer's own local network for VitaShell's file
   server; the address can be typed instead. Either way the player says "yes,
   this one" before anything is written.
5. **Send.** Only what the Vita does not have, with sizes and the time left.
6. **Done.** What to do on the Vita.

The headings count the steps (`STEPS_FIRST`, `STEPS_UPDATE` in
`vita_wizard_flow.c`); a step added later goes there and into `heading()`.

After a first run the page opens on UPDATE: it makes again what a new build
changed, finds the Vita the way it was found last time (and still asks), and
sends only the changed parts.

## What is written, and where

On this computer: the made levels in `warthog-vita-maps` and what the page
remembers in `vita-setup.txt`, both in the data folder. The games' files are
only read.

On the Vita, only below Warthog's own data folder (`ux0:data/warthog-vita`;
`ux0:data/warthog-vita-dev` when the card has the test build alone):

| What | Where |
| --- | --- |
| Made levels | `vitamaps/<title>/<level>/` |
| The player's own maps the Vita reads for the ticked levels | `maps/`, `maps_halo2_xbox/`, `maps_halo3_xbox360/` (`maps_halo2_mcc/`, `maps_halo3_mcc/` for MCC's files) |
| The install file, when Warthog isn't installed yet | `install/warthog.vpk` |
| The list of what was sent whole | `pc-setup-files.txt` |

Nothing else on the card is opened for writing. Over Wi-Fi one file outside
that folder is read: `ux0:app/<title id>/sce_sys/param.sfo`, to know whether
Warthog is installed.

### Installing Warthog the first time

The first install still needs VitaShell. The page puts `warthog.vpk` in
`install/` of Warthog's data folder (by card or by Wi-Fi) and its last screen
tells the player to open that file in VitaShell and confirm: one press, no
second transfer. After that Warthog's own updater keeps it current. The page
takes the install file from `vita/warthog.vpk` or `warthog.vpk` in the data
folder, or from beside the program; it does not download it.

## Stopping part way

- A make that is stopped keeps the levels already made; the next run makes
  the rest.
- A level goes as `made_delta.h` describes: the files the Vita lacks, as
  patches or whole, and the target list last. Until that list is there the
  Vita uses the level it had. A memory card is settled by this computer with
  `made_delta_settle`, the function the Vita runs, so the card holds the same
  bytes a Vita holds after the same send over Wi-Fi, and a card pulled out
  part way is in a state the Vita finishes or ignores.
- The other files are written under a name ending `.part` and renamed when
  whole, and listed in `pc-setup-files.txt` only then.

## The systems

| | Linux | Windows | macOS |
| --- | --- | --- | --- |
| The screens, the plan, the send | tested | built in CI, not run | built in CI, not run |
| Removable drives | `/proc/mounts` + `/sys/block/*/removable`, `/run/media`, `/media` | `GetDriveType` (run under Wine) | `/Volumes` + Disk Arbitration (not run) |
| Steam | the app's finder + the home folder's (Flatpak and Snap too) | the registry + Program Files | `~/Library/Application Support/Steam`, CrossOver's and Whisky's bottles |
| The make | tested with the games | built; the maker tested in CI with a stand-in for the game, never run with a game | built; as Windows |

On a Mac the first screen offers the player's own files first: Steam there has
no Master Chief Collection.

The maker (`chupathingy --make-vita-maps`, `port/linux/game/halo2/h3_vita_maps.c`)
runs a copy of the program for each level through `posix.h`'s
`posix_process_*`: `port/linux/src/posix_process.c` on Linux, macOS and
FreeBSD, `port/windows/src/win32_process.c` on Windows. A copy never outlives
its maker, so a make stopped from the page leaves nothing writing into the
folder the next make uses: Linux's kernel ends the copy with its parent,
Windows ends it with the job object the maker holds, and on the other
systems a small fork of the maker runs the copy and ends it when the maker
is gone. `tools/test_vita_maps_maker.py` runs the maker on the three systems
with a stand-in for the copy (`.github/workflows/vita-maker-tests.yml`).
What it cannot show is a level made from a game's files on Windows or macOS
being the bytes a Linux make gives: that needs the games, which no CI has.
On Windows the maker's and the copy's paths are in the system's own code
page, as the game's other files' are: a folder with characters outside it
is not found.

## For tests

- `HALO_VITA_WIZARD_DRIVES`: folders, `;` between, looked at instead of the
  system's drives.
- `HALO_VITA_WIZARD_FIND`: `address:port,...` asked instead of the local
  network.
- `HALO_FILES_FOLDER_HALO2`, `HALO_FILES_FOLDER_HALO3`: the folder a run reads
  a game's files from (how the page points the maker at the chosen source).
- `debug.launcher_test` steps for the page: `row:<start of a row's label>`,
  `screen:<number>` (waits for that screen), `type:<text>`.
- `python3 tools/test_vita_wizard.py serve ROOT PORT` runs the stand-in for the
  Vita's file server by itself.
