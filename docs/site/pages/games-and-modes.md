# Games and Modes

Pick a game on the setup screen's **PLAY** page. Each one needs your own copy.

The first time you have more than one game, the setup screen asks how you want to play. **ASK EACH TIME** shows the list at every start. **START WITH** picks the game it starts each time. To switch later, hold **Shift** (or **Back** on a controller) while Chupathingy starts and pick another game in **PLAY**.

| Game | State | Where it runs |
| --- | --- | --- |
| Halo: Combat Evolved | Works | Every build, consoles too |
| Halo 2 | Beta | Windows, Mac and Linux, 64-bit, and early on the 64-bit Android app |
| Halo 3 | Beta | Windows, Mac and Linux, 64-bit, and early on the 64-bit Android app |
| Stubbs the Zombie | Beta | Windows, Mac and Linux |
| Shadowrun | Early | Windows, Mac and Linux |
| SPV3 | Early | Windows, Mac and Linux, 64-bit, and the 64-bit Android app |

The full table is in [What plays where](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/features.md).

## Halo: Combat Evolved

The campaign and every multiplayer map from your Xbox disc. This is the default, and it's listed as **Halo** in PLAY.

Custom Edition, Halo PC, HaloMD and MCC maps play beside the Xbox maps, in the same game. A missing Custom Edition map downloads when you join a game on it. See [Maps](maps.md).

## Halo 2 and Halo 3 (beta)

Multiplayer, from MCC on Steam or your Xbox and Xbox 360 maps. Both run through Project Ark, our layer for them that started as Lord BirchWood's work. Setup, online play and what's still grayed out are on [Halo 2 and Halo 3](halo2-and-halo3.md).

## Halo CE+ Xbox

VKMT's Xbox map pack, with its own menus. Copy the contents of the pack's `maps` folder into `assets_halo/cex`, then pick **Halo CE+ Xbox** in PLAY. Get the pack from its own release page.

## Stubbs the Zombie (beta)

Wideload's Stubbs the Zombie (2005) was built on Halo's engine too. It's in PLAY as **Stubbs the Zombie (Beta)**.

1. Find your data folder, the one that holds `assets_halo`.
2. Make the folder `assets_stubbs/maps` in it.
3. Copy your own Stubbs Xbox maps into it, `ui.map` too.
4. Pick **Stubbs the Zombie (Beta)** in PLAY.

What you can play:

- **The campaign.** All twelve levels, each leading to the next. Its profiles and saves are kept apart from Halo's.
- **Brains and the horde.** Eat a human's brains with the action button. Your victims rise as zombies and follow you.
- **The hand.** Throw it with black and possess a human.
- **Flatulence** with A, the **gut grenade** with the left trigger, and his **head** with white.
- **Combo blows, knockouts and limbs.** Tear an arm or a head off a knocked-out human and keep it as a weapon.
- **Two players** on one screen: **TWO PLAYER** on the main menu.

Some script functions do nothing yet, so a few scripted moments may not happen. There's no online play, and it's Windows, Mac and Linux only.

More: [stubbs.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/stubbs.md).

## Shadowrun (early)

FASA's unreleased Shadowrun prototype, which ran on Halo's engine. The 2004, 2005 and RNA Yard R6 builds play as one game. Bring your own copy of the build files; Halo's maps aren't needed.

1. On the setup screen, open **MAPS** and pick **ADD SHADOWRUN MAPS**.
2. Pick the maps folder of a 2004, 2005 or R6 build. The game copies the maps it knows. Do it once for each build you have.
3. Pick **Shadowrun** in PLAY.

What you get:

- **Multiplayer.** RNA and Lineage play rounds. Each round starts with a buy phase: spend money on weapons, tech and magic, or give it to a teammate. Win by wiping out the other team or carrying the artifact to its capture point.
- **Game types:** ShadowRun, Assault and Shadowrun, plus Slayer, Team Slayer and Capture the Flag with the shop.
- **Magic, tech and races:** Teleport, Strangle, Resurrection and more; Smartlink, Grapple and Glider; human, elf, dwarf and troll.
- **Campaign (prototype).** **LOAD CAMPAIGN** plays The Artifact or the 2004 build's mission.
- **Online.** System Link, and Shadowrun games in the game list. A network game plays the host's version and settings.

Start a Shadowrun game, open the Delta Guide and go to **SETTINGS**. The **SHADOWRUN** page shows there. **VERSION** picks COMPLETE (the default) or one build as it was. **HUD**, **WHEEL**, **BUY MENU** and **MENUS** pick each build's look. **WEAPON SLOTS** goes from 1 to 4.

Windows, Mac and Linux only. Expect missing effects and rough edges.

Thanks to Halo Classic Hub (Punny88) for the 16 player lobby, the arena layouts and the RNA Yard R6 build, ported with their permission. FASA is credited in the mode. More: [shadowrun.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/shadowrun.md).

## SPV3 (early)

The SPV3 team's campaign mod for Custom Edition. You need your own copy of SPV3 **3.3.0**. SPV3 3.4 isn't supported yet, so stay on 3.3.0.

1. On the setup screen, open **MAPS** and pick **ADD SPV3**.
2. Pick SPV3 3.3.0's release zip. You need about 12 GB free.
3. Pick **SPV3** in PLAY. You get SPV3's own menus.

On Android, hold the app's icon, choose **Import maps, SPV3, Lua** and pick the zip.

All 22 levels and the menu load, and SPV3's own Lua scripts run. With SPV3 installed, MAPS also shows **SPV3 UPDATES** and **SPV3 NEWS**, read from the SPV3 team's own list. Nothing is downloaded. Online co-op is experimental and off by default.

It runs on the 64-bit Windows, Mac and Linux builds and the 64-bit Android app. Not on the consoles or the 32-bit builds. More: [spv3.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/spv3.md).

## OpenSauce maps (early)

Maps built with OpenSauce (`.yelo` files) go in `assets_halo/os`. They use the Custom Edition `bitmaps.map`, `sounds.map` and `loc.map` in `assets_halo/ce`.

- Campaigns show in Load Level with the Custom Edition maps, and play alone or over System Link.
- A dedicated server can host an OpenSauce multiplayer map with `opensauce_maps` on.
- **OPENSAUCE EFFECTS** on the Delta Guide's **SETTINGS > MODS** page turns their post-processing on or off.

The 64-bit desktop builds and the 64-bit Android app. More: [OpenSauce maps](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/maps.md#opensauce-maps).

## MCC Workshop maps

Own Halo: The Master Chief Collection on Steam? Its Halo CE Workshop maps play here. Open the Delta Guide, go to **WORKSHOP**, pick an item and press **GET**. See [Mods and Lua](mods-and-lua.md#mcc-workshop).

## Game types

Besides Halo's own game types, both menu sets list extra built-in ones: **Bomb**, **Grifball**, **Open Pitch**, **SWAT**, **Hardcore**, **HC CTF**, **HC Oddball**, **HC King**, **Headhunter**, **Team Hunter**, **Gun Game** and **Infection**.

- **SWAT:** no shields, and a shot to the head kills.
- **Hardcore:** no motion tracker and no aim assist. A kill restores your health and shields.
- **Gun Game:** free for all. Every kill gives you the next weapon, and a kill with the last one wins. A melee kill takes the victim back one weapon.
- **Infection:** humans against zombies. A zombie carries a skull, runs faster and hits harder, and every human it kills comes back a zombie. The zombies win when no human is left. The humans win by lasting the time limit.
- **Headhunter:** a player killed by an enemy drops skulls. Carry them into the hill to score. Ten at once is a Skullamanjaro. Team Hunter is the team version, and any King game type can turn it on in GAME SETUP. Based on work by GuvenHuso and chester.

SWAT and Hardcore games play with Legacy players too. More: [modes.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/modes.md) and [bomb.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/bomb.md).

## Bots

BirchWood's multiplayer bots fight, pick up weapons and powerups, drive vehicles, use teleporters and play as a team. Add them with the lobby's **BOTS** row, in split screen and in the System Link games you host. Bots show **BOT** in the scoreboard's ping column.

## Forge

Forge builds your own layouts of the multiplayer maps and campaign missions. See [Mods and Lua](mods-and-lua.md#forge).
