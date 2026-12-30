# Halo 2 and Halo 3 (beta)

Halo 2 and Halo 3 run through Project Ark, our layer for them that started as [Lord BirchWood](https://github.com/BirchWoodGod)'s work. Physics run on Rukus, our own physics module, built on Jolt Physics.

Both are betas, so expect missing effects and rough edges.

## What you need

Each game has one row in **PLAY**. It plays one set of files at a time:

| Set of files | Your files | Folder in the data folder |
| --- | --- | --- |
| MCC | Halo: The Master Chief Collection on Steam, or a copy of its `halo2/h2_maps_win64_dx11` folder | `maps_halo2_mcc` |
| Xbox | The `maps` folder of the Halo 2 Xbox disc | `maps_halo2_xbox` |
| MCC | MCC on Steam, or a copy of its `halo3/maps` folder, with its `info` folder | `maps_halo3_mcc` |
| Xbox 360 | The `maps` folder of the Halo 3 Xbox 360 disc | `maps_halo3_xbox360` |

The folders go beside `assets_halo`, not inside it. Copying a whole `maps` folder into one works too.

Both games also need one file from Halo: `bloodgulch.map`, in `assets_halo/maps`. That's all they need of Halo's. Without it, their picks in **PLAY** say so.

- MCC's Halo 2 needs `shared.map`, `textures.dat` and the sound banks beside the maps.
- MCC's Halo 3 has no `mainmenu.map`, so it gets our own basic menus.
- Each pick plays its own files. MCC files in the Xbox folder are passed over, and the log says so.
- An older `maps_halo2` or `maps_halo3` folder is moved into the right one at start.

## Getting the files in

**MCC on Steam.** If Halo 2 or Halo 3 is installed in MCC, Chupathingy finds it and reads the files where they are. Nothing is copied. The setup screen's **MAPS** page also has **GET HALO 2 FROM YOUR MCC** and **GET HALO 3 FROM YOUR MCC**.

**A disc image.** On the setup screen's **MAPS** page, pick **ADD MAPS FROM A FILE** and choose your Halo 2 Xbox or Halo 3 Xbox 360 disc image (`.iso`). The game copies the image's `maps` folder into the right folder. Halo 3's maps are about 6 GB, so you need that much free space. If the folder already has files, it's left alone: move them aside first.

**By hand.** Copy the files into the folders in the table above.

### Halo 3 from an Xbox 360 disc

Put the disc's files in `maps_halo3_xbox360`, beside `assets_halo`. Any of these works:

- the files of the disc's `maps` folder, loose: `maps_halo3_xbox360/shared.map`
- the disc's `maps` folder whole: `maps_halo3_xbox360/maps/shared.map`
- the whole extracted disc, in a folder of its own: `maps_halo3_xbox360/Halo 3/maps/shared.map`, with `default.xex` beside `maps`

The folder needs `shared.map` and at least one Halo 3 level, like `guardian.map`. Keep `mainmenu.map` and the `info` folder for Halo 3's own menus.

An `.iso` doesn't go in the folder: add it with **ADD MAPS FROM A FILE**. A Games on Demand copy from a 360's hard drive has to be unpacked to plain files first. If the folder is there but the files aren't right, the **Halo 3** row in **PLAY** says what it found.

**CHECK MY MAPS** tells you which game a folder of maps belongs to.

## Playing

1. Open the setup screen.
2. Go to **PLAY** and pick **Halo 2** or **Halo 3**. A game without its files is grayed out, and its help line says where they go. With both a game's Xbox (or Xbox 360) files and its MCC files, it plays the Xbox's; **HALO 2 MENUS** or **HALO 3 MENUS** in Settings switches it.
3. The game's own menus open.

**QUIT** on Halo 2's main menu takes you back to **PLAY**, so you can pick another game.

### Halo 2

- Halo 2's own title, full main menu, lobby and pause menu, read from your files.
- Campaign co-op for up to four players in split screen, from Halo 2's sign-in screen, or over the network.
- Matchmaking from **XBOX LIVE**, with Quick Match and OptiMatch.
- Mouse, keyboard and controller all work. On the keyboard, Left Shift dual wields.
- Maps: Lockout, Midship, Zanzibar, Ascension, Coagulation, Beaver Creek and the rest.
- Game types: Slayer, Capture the Flag, Assault, Oddball, King of the Hill, Territories and Juggernaut.
- Dual wielding, the sword lunge, vehicles and turrets, Halo 2's HUD, motion sensor, medals and postgame report.
- Play as a Spartan or an Elite, with your emblem.
- Crates, fusion coils and Zanzibar's crane get knocked around, and Midship's platform dips when you hit it.

### Halo 3

- Maps such as Guardian, Valhalla, The Pit, Snowbound, Sandtrap, Sandbox, Longshore, Edge and Icebox, with equipment, powerups and turrets.
- Custom games: host one on your local network (System Link), find one there, or join a Halo 3 game from the game list.
- Matchmaking, in the menus of both sets of files.
- Dual wielding, and campaign co-op for 2 to 4 players in split screen or over the network.
- The menus are stand-ins for now. With MCC's files you get our own basic screens. With the Xbox 360 files you get Halo 3's own screens, in our font.
- The campaign: **CAMPAIGN** on the main screen with MCC's files (Sierra 117 on, each mission from its start, on Normal), or Halo 3's own menus with the Xbox 360 files. It's early.

### Halo 3: ODST (Alpha)

With ODST's files from MCC (or its maps in `maps_halo3odst`, beside `assets_halo`), **Halo 3: ODST (Alpha)** shows in PLAY. Its menu has **CAMPAIGN** and **FIREFIGHT**, offline, with two players in split screen if you like. It's early. Expect rough edges.

## Playing online

Each game has its own list. Halo's **ONLINE GAMES** shows only Halo games, and Halo 2 and Halo 3 games show only in their own game's list.

- **Halo 2:** pick **XBOX LIVE** on Halo 2's main menu. It lists the Halo 2 games online. The first time, it asks for your Halo 2 name.
- **Halo 3:** with MCC's files, **ONLINE GAMES** on the custom games screen lists the Halo 3 games online. **HOST GAME** and **FIND GAME** are for your local network.
- **Friends:** in Halo 2, join a friend from **FRIENDS**.

Each listed game shows which files its host plays: **MCC**, **Xbox** or **360**. You can only join a host with the same set. If you have that set too, joining starts the game again in that pick. If you don't, the row says you can't join, and which pick plays it.

Halo 2 maps are never downloaded from a host. You join games on maps your own files have.

To run a Halo 2 or Halo 3 server, see [Hosting and Servers](hosting-and-servers.md#halo-2-and-halo-3-servers).

## Not there yet

- **Halo 2:** a few settings rows the engine sets elsewhere, such as resolution and the Xbox Live profile, are grayed out.
- **Halo 3:** **THEATER** isn't there yet.
- **Co-op:** in Halo 3, every player is the Chief for now.
- Both: some effects and sounds are missing. Dialogue and music kept in MCC's sound banks are silent.

## Platforms

The 64-bit Windows, Mac and Linux builds, and early on the 64-bit Android app. Not on the consoles yet.

## More

- [Halo 2 and Halo 3 in the repo](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/halo2.md)
- [Halo 2 and Halo 3 files](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/maps.md#halo-2-and-halo-3-files)
- [Known issues](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/known-issues.md)

Thanks to Lord BirchWood for Project Ark. Many of Halo 2's rules were written with the help of [kirklandsig](https://github.com/kirklandsig)'s [Halo 2 decompilation](https://github.com/kirklandsig/halo2-decompiled).
