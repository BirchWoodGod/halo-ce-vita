# Mods and custom maps

Chupathingy plays twenty years of community maps and mods next to the Xbox game. Your Xbox maps are still needed for all of them. Retail maps and game files are never downloaded or included: you bring your own.

Each kind of map has its own folder in `assets_halo` ([Your maps](your-maps.md#what-goes-where)). In the map lists, they show after the Xbox maps (**XBX**) with a tag: **HCE** for Custom Edition, **HMD** for HaloMD, **GBX** for Halo PC, **MCC**, or the map pack's own, such as **CE+X**.

The map lists have rows at the top to search, show one kind of map, and sort.

## Maps that download themselves

Join a game on a Custom Edition map you don't have, and the game offers to download it from the community map sites. It checks the map before it uses it. **MAP DOWNLOADS** in NETWORK SETUP sets whether it asks first.

A few maps can't download:

- Halo PC's own maps (Blood Gulch, Timberland and the rest). Copy them from your own Halo PC into `assets_halo/pc` or `assets_halo/ce`.
- HaloMD maps. Download them from HaloMD yourself and put them in `assets_halo/md`. The game says which file it needs.

The game can also get a map from the game's host, if you allow it. The first time, it asks: Allow or Don't allow. It remembers your answer, and you can change it with **MAPS FROM HOSTS** on the setup screen's NETWORK tab. Those maps come from other players and aren't checked by us.

## Custom Edition maps

Copy `.map` files into `assets_halo/ce`. Custom Edition's `bitmaps.map`, `sounds.map` and `loc.map` must be there too: the setup screen's **CUSTOM EDITION > ADD THE CE INSTALLER** copies them from your installer.

Maps compressed for Chimera work as they are on Windows, Mac and Linux.

## Xbox map packs

Packs of Xbox maps, such as Halo CE+ Xbox, go in a folder of their own: Halo CE+ Xbox goes in `assets_halo/cex`. Copy the contents of the pack's `maps` folder there. Get the pack from its own release page.

To play with the pack's own menus, pick it on the setup screen's **PLAY** page.

On Android, pick the pack's `.zip` with **Import maps, SPV3, Lua** ([Your maps](your-maps.md#on-android)). The app puts it in its own folder and asks which to play when it starts.

## MCC Workshop

If you own Halo: The Master Chief Collection on Steam, you can get Halo CE, Halo 2 and Halo 3 maps from its Workshop inside the game. Halo 2 and Halo 3 Workshop maps play on MCC's files, show in the map menus, and download when you join a game on one.

1. Open the Delta Guide and go to **WORKSHOP**.
2. Follow the rows at the top of the list. They say what's missing.
3. Pick an item and press **GET**. Its maps join the map lists when it's done.

On a Mac or Linux, or without the Steam app, the game downloads items itself. Link your Steam account once with **STEAM ACCOUNT** in the Guide's **SETTINGS > GAME**: scan the QR code with the Steam app on your phone, or use **SIGN IN WITH PASSWORD** with Steam Guard's code. The game never keeps your password.

When you join a game on a Workshop map you don't have, the game asks before it downloads it.

More in [mcc.md](../mcc.md).

## Chimera Lua scripts

Lua scripts written for Chimera run in Chupathingy, yours and a map's own. Put yours in `chimera/lua` in the data folder, laid out as Chimera's. You can copy over Halo PC's `chimera\lua` folder as it is.

They're on by default. **CHIMERA SCRIPTS** on the Delta Guide's **SETTINGS > MODS** page turns them off. `.dll` plugins never load.

More in [chimera-lua.md](../chimera-lua.md).

## OpenSauce maps

Maps made with OpenSauce (`.yelo` files) go in `assets_halo/os`. This is early, and only on the 64-bit Windows, Mac and Linux builds. Campaigns play alone or over LAN. **OPENSAUCE EFFECTS** on the Guide's **MODS** page turns their post-processing looks on or off.

More in [maps.md](../maps.md#opensauce-maps).

## SPV3

You can try the SPV3 campaign mod on the 64-bit Windows, Mac and Linux builds and on Android. Co-op is experimental. You need your own copy of SPV3 3.3.0.

1. Open the setup screen (hold **Shift**, or **Back** on a controller, while the game starts).
2. Go to **MAPS** and pick **ADD SPV3**.
3. Pick SPV3's release zip. It needs about 12 GB free.

Then pick SPV3 on the **PLAY** page. On Android, pick the zip with **Import maps, SPV3, Lua** instead. More in [spv3.md](../spv3.md).

## The mods folder

The `mods` folder in the data folder holds sound mods: music packs, weapon sounds and more, made as Halo Editing Kit tag files. They only change your own game. **MODS FOLDER** on the Guide's **MODS** page turns them off. See [mods.md](../mods.md).

## Forge

Forge lets you build your own layouts of the multiplayer maps and campaign missions. It's on by default on computers: **FORGE** in the Delta Guide's **SETTINGS > GAME** turns it off. Forge games are local only. See [forge.md](../forge.md).

## Other games

Two more games run on the same engine. You need your own copy of each, and both are off until you pick them on the setup screen's **PLAY** page.

- **Stubbs the Zombie**: Beta. Put your Stubbs Xbox maps in `assets_stubbs/maps`. See [stubbs.md](../stubbs.md).
- **Shadowrun**: FASA's unreleased prototype. Add your maps with **ADD SHADOWRUN MAPS** on the setup screen's **MAPS** page. See [shadowrun.md](../shadowrun.md).
