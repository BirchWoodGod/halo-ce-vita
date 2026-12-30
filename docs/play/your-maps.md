# Your maps

Chupathingy plays the game from your own copy of Halo: Combat Evolved for the original Xbox. It never includes or downloads those files. You bring them, and they stay on your device.

The easy way is the setup screen: it copies the maps from your disc image for you ([The first start](getting-started.md#the-first-start)). This page is for when you want to see where things are, or add other kinds of maps.

## Where the folder is

Everything goes in one folder, called `assets_halo`, inside the game's data folder:

| Device | The data folder |
| --- | --- |
| Windows | the folder with `chupathingy.exe` |
| Mac | `~/Library/Application Support/ChupathingyCE` |
| Linux and Steam Deck (the AppImage) | `~/.local/share/chupathingyce` |
| Linux (the zip) and FreeBSD | the folder with the `chupathingy` program |
| Android | `Android/data/dev.horrible.chupathingyce/files` on the phone's storage |

On a computer, the setup screen opens it for you: **MAPS**, pick a kind of map, then **OPEN FOLDER**. The **PATHS** tab under **SETTINGS** shows every folder the game uses.

## What goes where

| Folder | What goes in it |
| --- | --- |
| `assets_halo/maps` | the `maps` folder from your Xbox disc, with `ui.map` |
| `assets_halo/ce` | Custom Edition maps, with Custom Edition's `bitmaps.map`, `sounds.map` and `loc.map` |
| `assets_halo/pc` | the maps from your Halo PC disc, with its `bitmaps.map` and `sounds.map` |
| `assets_halo/md` | HaloMD maps |
| `assets_halo/cex` | the Halo CE+ Xbox map pack |
| `assets_halo/mcc` | MCC custom maps you copy in yourself |
| `assets_halo/spv3` | SPV3 |
| `assets_halo/os` | OpenSauce maps |

The `maps` folder must hold the Xbox maps. Halo PC and Custom Edition maps go in their own folders. If they end up in `maps`, the game opens the setup screen and says what's wrong.

Two other games have folders of their own, beside `assets_halo`:

| Folder | What goes in it |
| --- | --- |
| `assets_stubbs/maps` | your Stubbs the Zombie Xbox maps ([Stubbs](../stubbs.md)) |
| `assets_shadowrun`, `assets_shadowrun_2005`, `assets_shadowrun_r6` | the Shadowrun prototype's maps. **ADD SHADOWRUN MAPS** on the MAPS page copies them in ([Shadowrun](../shadowrun.md)). |

**MAKE THE FOLDERS** on the setup screen's MAPS page makes the empty folders for you.

Older versions (before 0.9.3) used `maps`, `maps_ce`, `maps_pc` and `maps_md` side by side. The first start of 0.9.3 moves them into `assets_halo` for you. Maps you copy into the old folders are still found.

## Check your maps

On the setup screen, **MAPS** shows each kind of map and whether it's ready. Pick one, then **CHECK MY MAPS**. If something is missing, it names the file.

## Halo PC and Custom Edition

The setup screen can copy these too:

- **CUSTOM EDITION**, then **ADD THE CE INSTALLER**: pick your Custom Edition installer.
- **HALO PC**, then **ADD FROM MY CD IMAGE**: pick an image of your Halo PC disc.

Or copy the `.map` files from your own install into `assets_halo/ce` or `assets_halo/pc`.

Most Custom Edition maps don't need to be copied at all. When you join a game on one you don't have, the game offers to download it. See [Mods and custom maps](mods-and-custom-maps.md).

## On Android

The disc image is copied when you first start the app. To add Halo PC or Custom Edition maps:

- With a controller, open the Delta Guide and choose **IMPORT MAPS** on **SETTINGS > GAME**. This is the way in on a handheld, whose front end doesn't show the app's shortcuts.
- Hold the app's icon and choose **Import maps, SPV3, Lua**.
- Open the touch controls' **Options** and choose it there.

Pick `.map` files or a `.zip` of them. The app puts each map in the right folder. New maps show in the map list the next time you open it.

Import also takes Xbox map packs, such as Halo CE+ Xbox. The app recognizes the pack and puts it in a folder of its own, never over your Xbox maps. Then it asks which one to play when it starts.

MCC Workshop maps: open the Delta Guide's **Workshop** tab and press **GET**, as on a computer. Link Steam first (the sign-in window's **OPEN STEAM APP** button, on the phone). See [MCC Workshop](../mcc.md).

Halo 2 and Halo 3 (Beta): choose **A folder** and pick a copy of your MCC `halo2` or `halo3` folder, or pick a Halo 2 or Halo 3 disc image as a file. With MCC on Steam, choose **Download from Steam (MCC)** instead to get your own files straight from Steam on the phone. See [Halo 2 on Android](../halo2.md#on-android).

## On a console

Each console page says where the maps go: [Original Xbox](https://github.com/ChupathingyCE/warthog-xbox#readme), [Xbox 360](https://github.com/ChupathingyCE/warthog-360#readme), [Wii U](https://github.com/ChupathingyCE/warthog-wiiu#readme), [Switch](https://github.com/ChupathingyCE/warthog-switch#readme). The consoles keep the older folder names (`maps`, `maps_ce` and so on).

The full details, with every folder and how the game reads them, are in [maps.md](../maps.md).
