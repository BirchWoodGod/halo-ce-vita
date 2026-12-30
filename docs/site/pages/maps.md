# Maps

Chupathingy plays from your own copy of each game, and the files stay on your device. The first start copies Halo's maps from your disc image ([Getting Started](getting-started.md#the-first-start)).

## Halo's folders

Everything for Halo goes in a folder called `assets_halo`, inside the data folder ([where that is](getting-started.md#where-your-files-go)).

| Folder | What goes in it |
| --- | --- |
| `assets_halo/maps` | The `maps` folder from your Xbox disc, with `ui.map` |
| `assets_halo/ce` | Custom Edition maps, with Custom Edition's `bitmaps.map`, `sounds.map` and `loc.map` |
| `assets_halo/pc` | The maps from your Halo PC disc, with its `bitmaps.map` and `sounds.map` |
| `assets_halo/md` | HaloMD maps |
| `assets_halo/cex` | The Halo CE+ Xbox map pack |
| `assets_halo/mcc` | MCC custom maps you copy in yourself |
| `assets_halo/spv3` | SPV3 ([Games and Modes](games-and-modes.md)) |
| `assets_halo/os` | OpenSauce maps (`.yelo`) |

The `maps` folder must hold the Xbox maps. Halo PC and Custom Edition maps go in their own folders. If they end up in `maps`, the setup screen opens and says what's wrong.

On the setup screen's **MAPS** page:

- **MAKE THE FOLDERS** makes the empty folders for you.
- Pick a kind of map, then **OPEN FOLDER** to open its folder.
- **CHECK MY MAPS** says whether it's ready, and names any missing file.

## Other games' folders

Other games have folders of their own, beside `assets_halo`:

| Folder | What goes in it |
| --- | --- |
| `assets_stubbs/maps` | Your Stubbs the Zombie Xbox maps |
| `assets_shadowrun`, `assets_shadowrun_2005`, `assets_shadowrun_r6` | The Shadowrun prototype's maps. **ADD SHADOWRUN MAPS** on the MAPS page copies them in. |
| `maps_halo2_mcc` | Halo 2 from MCC: the files of MCC's `halo2/h2_maps_win64_dx11` folder |
| `maps_halo2_xbox` | Halo 2 for the Xbox: the files of the disc's `maps` folder |
| `maps_halo3_mcc` | Halo 3 from MCC: the files of MCC's `halo3/maps` folder, with its `info` folder |
| `maps_halo3_xbox360` | Halo 3 for the Xbox 360: the files of the disc's `maps` folder |

## Halo 2 and Halo 3 files

There are three ways to add them:

- **MCC on Steam.** With Halo 2 or Halo 3 installed in MCC, Chupathingy reads the files where they are. Nothing is copied. The setup screen's MAPS page also has **GET HALO 2 FROM YOUR MCC** and **GET HALO 3 FROM YOUR MCC**.
- **A disc image.** On the MAPS page, **ADD MAPS FROM A FILE** takes a Halo 2 Xbox or Halo 3 Xbox 360 disc image (`.iso`). It copies the disc's `maps` folder into `maps_halo2_xbox` or `maps_halo3_xbox360`. Halo 3's maps are about 6 GB, so you need that much free space.
- **By hand.** Copy the files into the folder from the table above. A whole `maps` folder copied inside works too.

Halo 2 and Halo 3 also need `bloodgulch.map` from your Halo Xbox maps, in `assets_halo/maps`. That's all they need of Halo's. If it's missing, their picks on **PLAY** say so.

Each pick plays its own files: the Xbox pick never reads MCC's install. How to play them: [Halo 2 and Halo 3](halo2-and-halo3.md). Every detail: [maps.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/maps.md#halo-2-and-halo-3-files).

## Folders from before 0.9.3

Before 0.9.3 the folders were `maps`, `maps_ce`, `maps_pc`, `maps_md` and so on, side by side. The first start of 0.9.3 moves them into `assets_halo` (and `maps_stubbs` into `assets_stubbs/maps`). Nothing is copied or deleted, and each old name is left as a link, so older versions still find your maps. An older `maps_halo2` or `maps_halo3` folder is moved into the right Halo 2 or Halo 3 folder.

If old folders are left, the MAPS page has **MOVE TO THE NEW FOLDERS**. Maps you copy into the old folders are still found.

The consoles keep the older folder names (`maps`, `maps_ce` and so on).

## Halo PC and Custom Edition

On the setup screen's MAPS page:

- **CUSTOM EDITION**, then **ADD THE CE INSTALLER**: pick your Custom Edition installer.
- **HALO PC**, then **ADD FROM MY CD IMAGE**: pick an image of your Halo PC disc.

Or copy the `.map` files from your own install into `assets_halo/ce` or `assets_halo/pc`.

## Map packs

Xbox map packs go in a folder of their own. Halo CE+ Xbox goes in `assets_halo/cex`: copy the contents of the pack's `maps` folder there. Pick the pack on the **PLAY** page to play it with its own menus.

## Map downloads

Join a game on a Custom Edition map you don't have, and the game offers to download it from the community map sites. It checks the map before it uses it. **MAP DOWNLOADS** in **NETWORK SETUP** sets whether it asks first.

A few maps can't download:

- Halo PC's own maps. Copy them from your own Halo PC into `assets_halo/pc` or `assets_halo/ce`.
- HaloMD maps. Get them from HaloMD yourself and put them in `assets_halo/md`.
- Halo 2 and Halo 3 maps. You join a game only on a map your own files have.

### Maps from other players

The game can also get a map straight from the game's host. The first time, it asks: **Allow maps from other players?** It remembers your answer. Those maps come from other players and aren't checked by us. **MAPS FROM HOSTS** on the setup screen's **NETWORK** tab changes your answer.

## Android

The disc image is copied when you first start the app. To add more maps:

- With a controller, open the Delta Guide and choose **IMPORT MAPS** on **SETTINGS > GAME**.
- Or hold the app's icon and choose **Import maps, SPV3, Lua**.

Pick `.map` files or a `.zip`. The app puts each map in the right folder. Xbox map packs, such as Halo CE+ Xbox, go in a folder of their own, never over your Xbox maps.

## Consoles

Each console's page says where the maps go. See [Consoles](consoles.md).

All the details: [maps.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/maps.md) and [Your maps](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/play/your-maps.md).
