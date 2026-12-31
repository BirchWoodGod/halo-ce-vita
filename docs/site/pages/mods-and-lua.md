# Mods and Lua

All of these play next to the Xbox game, so your Xbox maps are still needed. Retail maps and game files are never downloaded or included.

## Chimera Lua scripts

Lua scripts written for [Chimera](https://github.com/SnowyMouse/chimera)'s Lua API run in Chupathingy, the way Halo PC with Chimera runs them. That covers your own scripts and the ones some Custom Edition maps carry inside the map file.

- Put yours in the data folder, the one that holds `assets_halo`, laid out as Chimera lays out its `chimera` folder. You can copy your Halo PC `chimera\lua` folder over as it is.
- `chimera/lua/scripts/global` holds scripts that load with the first map and stay loaded. `chimera/lua/scripts/map/<map>.lua` loads with that map.
- They're on by default. **CHIMERA SCRIPTS** on the **MODS** page of the Delta Guide's **SETTINGS** turns them off. It's `lua.scripts` in `config.toml`.
- Your own script for a map replaces the map's own, as on Chimera.
- `.dll` plugins never load. Scripts can only read and write their own data folder.

On the 64-bit Android app, use **Import maps, SPV3, Lua** (hold the app's icon) or **IMPORT MAPS** in the Guide's **SETTINGS > GAME**, and pick `.lua` files or a `.zip` of a `chimera\lua` folder.

Thanks to the Chimera team (SnowyMouse, Aerocatia, Cambidd), JerryBrick for its Lua scripting, and JerryBrick and Sledmine for its Lua HUD and menu functions.

More: [chimera-lua.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/chimera-lua.md).

## SAPP Lua scripts on a server

A dedicated server runs Lua scripts written for SAPP, the server mod Halo PC and Custom Edition servers use. Your players need nothing: the scripts run on the server alone.

1. Make a `sapp/lua` folder in the server's data folder, the one with its maps.
2. Put the script in it, such as `sapp/lua/my_script.lua`.
3. Load it with `lua_load my_script` on the server's console, or put that line in `sapp/init.txt` to load it at start.

`lua_unload`, `lua_list` and `lua_call` work too. Scripts get SAPP 10.2.1's API on Lua 5.4. Native code never loads. Server scripts and Chimera scripts can talk to each other over rcon.

More: [the server's Lua docs](https://github.com/ChupathingyCE/chupathingyce/blob/main/server/docs/lua.md) and [Hosting and Servers](hosting-and-servers.md).

## The mods folder

The `mods` folder in the data folder, beside `assets_halo`, holds mods made as Halo Editing Kit tag files: music packs, weapon sounds, dialogue packs and high-res HUD pictures. Each mod is a folder (or a `.zip` or `.pk3`) with a `mod.toml` and a `tags` folder. They only change your own game.

**MODS FOLDER** on the Guide's **MODS** page turns them off. The design and most of that code are MrBruh's, with thanks. More: [mods.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/mods.md).

A mod can also replace the medal icons on your HUD and in the **SERVICE RECORD**: put one PNG per medal in `assets/medals/` in the mod, named after the medal's key, such as `mods/my_medals/assets/medals/double_kill.png`. Any size works, and a medal you have no file for stays as it is. `tools/medal_pack.py` turns a folder of SVGs into them. The keys: [mod-assets.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/mod-assets.md).

## SPV3 and OpenSauce

SPV3's own Lua scripts run on their own in SPV3 mode. OpenSauce maps have their own rows on the Guide's **MODS** page, such as **OPENSAUCE EFFECTS** and **MOTION BLUR**. Both are early. See [Games and Modes](games-and-modes.md#spv3-early).

## MCC Workshop

If you own Halo: The Master Chief Collection on Steam, you can get its Workshop items inside the game: Halo CE maps and campaigns, and Halo 2 and Halo 3 multiplayer maps. Halo 2 and Halo 3 Workshop maps play on MCC's files.

1. Open the Delta Guide and go to **WORKSHOP**.
2. Follow the rows at the top of the list. They say what's missing.
3. Pick an item and press **GET**. Its maps join the map lists when it's done.

The game downloads items itself, straight from Steam, on Windows, Mac and Linux. Link your Steam account once with **STEAM ACCOUNT** in the Guide's **SETTINGS**: scan the QR code with the Steam app on your phone, or use **SIGN IN WITH PASSWORD** with Steam Guard's code. The game never keeps your password. Your account needs to own MCC.

When you join a game on a Workshop map you don't have, the game asks before it downloads it. More: [mcc.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/mcc.md).

## Forge

Forge builds your own layouts of the multiplayer maps and campaign missions. You fly the map as a monitor and place, move, turn and delete objects, spawn points, teleporters and flags. A saved layout plays as a normal game of any game type.

- Pick **MULTIPLAYER > FORGE**. It's in the Chupathingy menus, the default.
- It's on by default on computers. **FORGE** in the Guide's **SETTINGS** turns it off.
- On Android, Forge needs a controller.
- Forge is local only. Nothing of it is sent over the network.
- It isn't in the console builds yet.

More: [forge.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/forge.md).
