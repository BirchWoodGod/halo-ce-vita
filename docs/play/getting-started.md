# Getting started

You need two things:

- Chupathingy for your device, from the [Releases page](https://github.com/ChupathingyCE/chupathingyce/releases/latest).
- Your own copy of Halo: Combat Evolved for the original Xbox, as a disc image (`.iso` or `.xiso`). Any region works. Chupathingy doesn't include any game files.

Pick your device:

- [Windows](#windows)
- [Mac](#mac)
- [Linux](#linux)
- [Steam Deck](#steam-deck)
- [Android](#android)
- [FreeBSD](#freebsd)
- [Consoles](#consoles)

## The first start

The first time you start Chupathingy, and any time it can't find your Xbox maps, it opens the **ADD YOUR MAPS** (Welcome) screen. It has four buttons:

- **COPY FROM MY XBOX DISC IMAGE**: pick your disc image. You can also pick a Halo PC CD image or the Custom Edition installer.
- **MAKE THE FOLDERS, I'LL ADD THE FILES**: makes the maps folders for you and opens them. Put the maps in, then press **CHECK AGAIN**.
- **ADD HALO PC OR CUSTOM EDITION TOO**: pick a Halo PC CD image or the Custom Edition installer.
- **I ALREADY HAVE A MAPS FOLDER**: pick the folder that holds your `maps` folder.

To get going:

1. Pick **COPY FROM MY XBOX DISC IMAGE** and choose your disc image (`.iso` or `.xiso`).
2. Wait while it copies the maps. It needs about 2 GB of space.
3. When the Xbox maps are in, the game goes to **PLAY**. Pick **PLAY**.

At the bottom, **CHECK AGAIN** looks for your maps again, **OPEN FOLDER** opens the game's folder and **QUIT** closes the game.

With more than one way to play, such as SPV3 or Stubbs the Zombie, **PLAY** lists each one. **START WITH** picks the one the game starts with next time, or **ASK EACH TIME**.

Next time, the game starts straight away. To get back to the setup screen, hold **Shift** (or **Back** on a controller) while the game starts.

Halo PC and Custom Edition maps go in folders of their own. See [Your maps](your-maps.md).

## Windows

You need Windows 10 or later.

1. Download `Chupathingy-<version>-Windows-x64.zip`.
2. Unzip it into a folder you can write to, such as `Documents\Chupathingy`. Don't use `Program Files`.
3. Start `chupathingy.exe`.
4. If Windows says it protected your PC, choose **More info**, then **Run anyway**.
5. Add your maps ([The first start](#the-first-start)).

On a 32-bit PC, stay on [0.9.3](https://github.com/ChupathingyCE/chupathingyce/releases/tag/v0.9.3) for now: its updater offers 0.9.3a, then stops without changing anything. [Chupathingy32](https://github.com/ChupathingyCE/chupathingy32/releases) will have the 32-bit builds.

## Mac

You need macOS 13 or later. Apple silicon and Intel Macs both work.

1. Download `Chupathingy-<version>-macOS.zip` and open it.
2. Move **ChupathingyCE** to your Applications folder and open it.
3. If macOS won't open it, go to **System Settings > Privacy & Security**, scroll down and choose **Open Anyway**. You only do this once.
4. Add your maps ([The first start](#the-first-start)).

On a Mac, F3 is Mission Control. Press the backslash key (`\`) to open the Delta Guide.

## Linux

You need a 64-bit PC with a 2020 or newer distribution (glibc 2.31 or later, such as Ubuntu 20.04 or Debian 11).

1. Download `Chupathingy-<version>-Linux-x86_64.AppImage`.
2. Make it executable. Right-click it, open **Properties** and allow it to run as a program. Or run `chmod +x Chupathingy-*-Linux-x86_64.AppImage`.
3. Start it.
4. Add your maps ([The first start](#the-first-start)).

The AppImage updates itself. Your maps and settings go in `~/.local/share/chupathingyce`.

There is also a zip, `Chupathingy-<version>-Linux-x86_64.zip`, if you want a folder.

## Steam Deck

The Linux AppImage runs on the Steam Deck. Do the first start in Desktop Mode: Game Mode can't show the file picker.

1. In Desktop Mode, download `Chupathingy-<version>-Linux-x86_64.AppImage`.
2. Right-click it, open **Properties**, then **Permissions**, and check **Is executable**.
3. Copy your disc image to the Deck.
4. Start the AppImage and add your maps ([The first start](#the-first-start)).
5. In Steam, choose **Games > Add a Non-Steam Game to My Library** and pick the AppImage.
6. Go back to Game Mode and play it from your library.

The Steam button opens Steam's menu, not the Delta Guide. Open the Guide from the pause menu's **DELTA** instead.

There is also a test build made for the Deck, `Chupathingy-<version>-SteamDeck.zip`, with the Deck's own defaults and a STEAM DECK page in the Guide. To set it up, see [The Steam Deck build](../steamdeck.md).

When a new version is out, the main menu says so. Install it in **SETTINGS > NETWORK SETUP > UPDATES**. It works in Game Mode.

## Android

You need Android 9 or later on a 64-bit phone, tablet or handheld.

1. Download `Chupathingy-<version>-Android-arm64.apk`.
2. Open it to install it. Your phone may ask you to allow installs from your browser or file manager first.
3. Copy your disc image to the phone.
4. Start Chupathingy, press **Choose disc image** and pick it. With the `.map` files instead, press **Choose maps**.
5. Wait while it copies the maps (about 1.8 GB). Then the game starts. You can delete the disc image afterwards.

If you own Halo: The Master Chief Collection on Steam, you can skip the copying for Halo 2, Halo 3 and Halo CE. Choose **Download from Steam (MCC)** in **Import maps, SPV3, Lua** (or the Guide's **IMPORT MAPS**), link Steam once, and the files for each game you own come straight from Steam. The row says how much space it needs. Halo itself still needs its Xbox maps; see [Android handhelds](../android-handhelds.md) and the [Android app's README](../../port/android/README.md).

Touch controls work, and so does a controller. A new version installs over the old one and keeps your saves. On a gaming handheld, see [Android handhelds](../android-handhelds.md).

## FreeBSD

You need FreeBSD 15 or later, 64-bit (amd64).

1. Install SDL3: `pkg install sdl3`.
2. Download `Chupathingy-<version>-FreeBSD-x86_64.zip` and unzip it.
3. Start `chupathingy`.
4. Add your maps ([The first start](#the-first-start)).

## Consoles

The consoles run Chupathingy as homebrew. These are test builds, so expect rough edges. Each one has its own page with the install steps:

| Console | You need | Page |
| --- | --- | --- |
| Original Xbox | a softmodded or modded console | [warthog-xbox](https://github.com/ChupathingyCE/warthog-xbox#readme) |
| Xbox 360 | an RGH or JTAG console, or a softmod, with a launcher such as Aurora | [warthog-360](https://github.com/ChupathingyCE/warthog-360#readme) |
| Wii U | Aroma | [warthog-wiiu](https://github.com/ChupathingyCE/warthog-wiiu#readme) |
| Switch | Atmosphère | [warthog-switch](https://github.com/ChupathingyCE/warthog-switch#readme) |

Every console needs the `maps` folder from your own Halo disc. Console players join the same online games as everyone else.

## Updates

The game checks for a new version when it starts, and asks before it updates. On a Mac it opens the download page instead.

You pick which builds you get in **SETTINGS > NETWORK SETUP > UPDATES**, or on the setup screen's **UPDATES** tab:

- **Release**: the stable builds. This is the default.
- **Testing**: test builds before a release, and releases.
- **Nightly**: a build of the newest code most days, and everything above.

Switching back to Release keeps the build you have until a newer release comes out.

Next: [Your maps](your-maps.md) or [Playing online](playing-online.md).
