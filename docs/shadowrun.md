# Shadowrun

Shadowrun is FASA's unreleased prototype, built on Halo's engine.
Chupathingy plays it as a game of its own, picked on the setup screen. It
plays the 2004, 2005 and RNA Yard R6 builds as one game. It's early: expect
missing effects and rough edges, and send us your bug reports.

![Shadowrun in Chupathingy](screenshots/game-shadowrun.jpg)

## What you need

- Chupathingy for Windows, Mac or Linux. Shadowrun isn't in the console
  builds yet.
- Your own copy of the maps folder of a Shadowrun build: 2004, 2005 or
  RNA Yard R6. You can add more than one.

We don't include any Shadowrun files, and the game never downloads them.
You don't need Halo's maps to play it.

## Set it up

1. Open the setup screen (hold **Shift**, or **Back** on a controller, while
   Chupathingy starts).
2. Go to **MAPS** and pick **ADD SHADOWRUN MAPS**.
3. Pick the maps folder of a 2004, 2005 or R6 build.

The game checks each map against the ones it knows, and copies those into
that build's folder: `assets_shadowrun/maps` (2004),
`assets_shadowrun_2005/maps` or `assets_shadowrun_r6/maps`. Nothing else is
read or changed. Do it once for each build you have.

Then pick **Shadowrun** in **PLAY**. The first time you have more than one
game, the setup screen asks how you want to play: **ASK EACH TIME** shows
the list at every start. **START WITH** picks the game it starts each time.

## What you can play

- **Multiplayer.** Two teams, RNA and Lineage, play rounds. Each round
  starts with a buy phase: spend your money on weapons, tech and magic, or
  give it to a teammate. Win a round by wiping out the other team or by
  carrying the artifact to its capture point. The defenders can also win by
  holding out until time runs out.
- **Game types:** ShadowRun, Assault and Shadowrun (Assault with the ends
  swapped), plus Slayer, Team Slayer and Capture the Flag with the shop.
- **Maps:** the builds' arenas, such as Dig Site, Warehouse and Beaver
  Creek, and The Artifact's level as an arena with Halo Classic Hub's
  layouts.
- **Magic:** Teleport, Gust, Tree of Life, Resurrection, Strangle, Summon
  Elemental, Spirit Animal and Ghost. Anti-magic grenades too.
- **Tech:** Enhanced Vision, Smartlink, Grapple and Glider.
- **Races:** human, elf, dwarf and troll, on the 2005 buy menu's race page.
- **Campaign (prototype).** LOAD CAMPAIGN plays The Artifact (the 2005
  build's level) or the 2004 build's mission on Longest. Enemies teleport,
  strangle, raise the dead and summon.
- **Online:** System Link, and Shadowrun games in the game list. A network
  game plays the host's version and settings.

## Settings

Start a Shadowrun game, open the Delta Guide and go to **SETTINGS**. The
**SHADOWRUN** page shows only while Shadowrun is running.

| Row | Choices | What it does |
|---|---|---|
| VERSION | COMPLETE (the default), 2004, 2005, R6 | COMPLETE plays all three builds as one game. The others play that build as it was. From the next map. |
| HUD | 2004, 2005 (the default) | Which build's HUD you see. |
| WHEEL | 2004 (the default), 2005, and the 2005 build's other wheel layouts | Which build's item wheel you use. |
| BUY MENU | 2004, 2005 (the default) | Which build's buy menu you use. The 2005 one has the race page. |
| MENUS | 2004, 2005, R6 (the default) | Whose menus you get. From the next start. |
| OBJECTIVE MARKER | On (the default) | A marker over the artifact, its carrier and the capture point. |
| WEAPON SLOTS | 1 to 4 (2 by default) | How many weapons you carry. |
| GUN MELEE | On (the default) | A tap of melee swings any weapon. Turn it off to play as FASA's builds did. |
| CAMPAIGN | THE ARTIFACT (the default), 2004 MISSION | The level LOAD CAMPAIGN plays. |
| CAMPAIGN LOADOUT | E3 DEMO (the default), and the 2005 build's four other loadouts | What the 2005 campaign starts you with. |
| DYNAMIC DIFFICULTY | On (the default) | The 2005 campaign's difficulty, as FASA shipped it. Enemies hit harder while you don't die, and softer after you do. |
| SUMMON | ELEMENTAL (the default), SPIRIT BEAR | What Summon Elemental brings on the 2005 maps. |
| TREE OF LIFE | THROWN (the default), PLANTED | THROWN is the 2005 build's. PLANTED is the 2004 build's. |
| UNUSED ENEMIES | Off (the default) | Adds the enemies the maps have but never place. |
| AI DROPS | OFF (the default), TELEPORT, HEALTH PACK | What every enemy drops in a campaign. |

In a network game you play the host's VERSION, WEAPON SLOTS and GUN MELEE.
Each row is also a `shadowrun.*` setting in `config.toml`
([settings.md](settings.md)).

## What doesn't work yet

- Some effects are missing.
- The Grapple's hook has no model yet.
- Shadowrun isn't on the consoles.

## Report a bug

Post in #bug-reports on the [Discord](https://discord.gg/chupathingy). Put
"Shadowrun" in the title, say which build and map you were on, and send your
logs ([Send your logs](play/fixing-problems.md#send-your-logs)).

## Thanks

Thanks to Halo Classic Hub (Punny88) for the 16 player lobby, the arena
layouts and the RNA Yard R6 build, ported with their permission. FASA is
credited in the mode.
