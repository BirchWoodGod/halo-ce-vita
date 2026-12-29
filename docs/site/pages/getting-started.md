# Getting Started

You need two things:

- Chupathingy for your device, from the [Releases page](https://github.com/ChupathingyCE/chupathingyce/releases/latest).
- Your own copy of Halo: Combat Evolved for the original Xbox, as a disc image (`.iso` or `.xiso`). Any region works.

## Downloads

| Device | Download | You need |
| --- | --- | --- |
| Windows | `Chupathingy-<version>-Windows-x64.zip` | Windows 10 or later, 64-bit |
| Mac | `Chupathingy-<version>-macOS.zip` | macOS 13 or later, Apple silicon or Intel |
| Linux | `Chupathingy-<version>-Linux-x86_64.AppImage` (or the `.zip`) | 64-bit, glibc 2.31 or later (Ubuntu 20.04, Debian 11 or newer) |
| Steam Deck | `Chupathingy-<version>-Linux-x86_64.AppImage` | |
| Android | `Chupathingy-<version>-Android-arm64.apk` | Android 9 or later, 64-bit |
| FreeBSD | `Chupathingy-<version>-FreeBSD-x86_64.zip` | FreeBSD 15 or later, amd64 |
| Consoles | see [Consoles](consoles.md) | |

On a 32-bit PC, stay on [0.9.3](https://github.com/ChupathingyCE/chupathingyce/releases/tag/v0.9.3) for now: its updater offers 0.9.3a, then stops without changing anything. [Chupathingy32](https://github.com/ChupathingyCE/chupathingy32/releases) will have the 32-bit builds.

## Install it

**Windows.** Unzip it into a folder you can write to, such as `Documents\Chupathingy`. Don't use `Program Files`. Start `chupathingy.exe`. If Windows says it protected your PC, choose **More info**, then **Run anyway**.

**Mac.** Open the zip, move **ChupathingyCE** to your Applications folder and open it. If macOS won't open it, go to **System Settings > Privacy & Security**, scroll down and choose **Open Anyway**. You only do this once. On a Mac, F3 is Mission Control, so press the backslash key (`\`) to open the Delta Guide.

**Linux.** Make the AppImage executable: right-click it, open **Properties** and allow it to run as a program, or run `chmod +x` on it. Then start it. The AppImage updates itself.

**Steam Deck.** Do the first start in Desktop Mode, because Game Mode can't show the file picker.

1. Make the AppImage executable (**Properties > Permissions > Is executable**).
2. Copy your disc image to the Deck, start the AppImage and add your maps.
3. In Steam, choose **Games > Add a Non-Steam Game to My Library** and pick the AppImage.
4. Go back to Game Mode and play it from your library.

The Steam button opens Steam's menu, not the Delta Guide. Use **DELTA** in the pause menu instead.

**Android.** Unzip the download and install the `.apk` inside. Your phone may ask you to allow installs from your browser or file manager first. Copy your disc image to the phone, start Chupathingy and pick the disc image. A new version installs over the old one and keeps your saves.

**FreeBSD.** Run `pkg install sdl3`, unzip the download and start `chupathingy`.

Every step is in [Getting started](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/play/getting-started.md) and [install.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/install.md).

## The first start

The first time, Chupathingy has no maps yet, so it opens a welcome screen.

1. Pick **COPY FROM MY XBOX DISC IMAGE** and choose your disc image. You can also drop the disc image on the window.
2. Wait while it copies the maps. It needs about 2 GB of space.
3. When your maps are in, the setup screen opens. Go to **PLAY** and pick **Halo**.

Already have a `maps` folder? Pick **I ALREADY HAVE A MAPS FOLDER**. Want to copy the files yourself? Pick **MAKE THE FOLDERS, I'LL ADD THE FILES**. Later, the same disc import is on the setup screen's **MAPS** page: **XBOX MAPS**, then **ADD FROM MY DISC IMAGE**.

Next time the game starts straight away. To get back to the setup screen, hold **Shift** (or **Back** on a controller) while the game starts.

If you have more than one game set up, such as Halo 2, Stubbs the Zombie or SPV3, **PLAY** lists each one. **START WITH** picks the one the game starts with next time, or **ASK EACH TIME**. See [Games and Modes](games-and-modes.md).

## Where your files go

Your maps, settings (`config.toml`) and logs go in one folder, the data folder. Your saves go in another. On most systems they are the same folder.

| Device | Maps, settings and logs | Saves |
| --- | --- | --- |
| Windows | next to `chupathingy.exe` | `%APPDATA%\ChupathingyCE` |
| Mac | `~/Library/Application Support/ChupathingyCE` | the same folder |
| Linux, the AppImage, and Steam Deck | `~/.local/share/chupathingyce` | the same folder |
| Linux, the zip | next to the `chupathingy` program | `~/.local/share/chupathingyce` |
| FreeBSD | next to the `chupathingy` program | `~/.local/share/chupathingyce` |
| Android | `Android/data/dev.horrible.chupathingyce/files` on the phone's storage | the same folder |

The setup screen's **SETTINGS > PATHS** tab shows every folder the game uses.

## Updates

The game checks for a new version when it starts, and asks before it updates. On a Mac it opens the download page instead.

Pick which builds you get in **SETTINGS > NETWORK SETUP > UPDATES**, or on the setup screen's **UPDATES** tab:

- **Release**: the stable builds. This is the default.
- **Testing**: test builds before a release, and releases.
- **Nightly**: a build of the newest code most days, and everything above.

Switching back to Release keeps the build you have until a newer release comes out.

Next: [Maps](maps.md).
