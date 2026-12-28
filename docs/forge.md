# Forge

Forge is a layout editor for the multiplayer maps and the campaign missions. You fly the map as a monitor, place, move, turn and delete objects, put down your own spawn points, teleporters and game type objects (CTF flags, hill points, oddball spawns, race checkpoints), place AI characters (from your own campaign maps), and save the result as a layout. A saved layout can then be played as a normal game of any game type.

It's on by default on the computers. Turn it off or on with FORGE in the Delta Guide's SETTINGS, or `game.forge` in `config.toml` (`HALO_FORGE=1`). The Multiplayer menu shows or hides FORGE at once. Forge is local only: a Forge game is a game you play alone, and a layout is played as a local game. Nothing of it is sent over the network. The exception is Halo 3 mode, where a hosted game can be edited together ([Halo 3 Forge with more than one machine](#halo-3-forge-with-more-than-one-machine)).

Forge isn't in the console builds yet.

On Android, Forge needs a controller: FORGE shows in the Guide's SETTINGS and in the Multiplayer menu while one is in use. The touch controls don't have Forge's buttons yet.

## Starting from the menus

1. Main menu > MULTIPLAYER > FORGE. FORGE is in the Chupathingy menus (`display.menus = "chupathingy"`, the default). The Xbox menus have no FORGE row, by design: their Multiplayer menu stays as the Xbox has it. To use Forge with the Xbox menus, switch to the Chupathingy menus, or type `forge start <map>` in the console ([From the console](#from-the-console)).

   ![The Multiplayer menu with FORGE](screenshots/forge-multiplayer.jpg)

2. The Forge lobby lists the multiplayer maps you have, then the campaign missions you have. Pick one with up and down, then A (or right) to go to its rows:
   - on FORGE: NEW LAYOUT, or one of the map's saved layouts to carry on with it;
   - on PLAY: GAME TYPE (left and right: slayer, team slayer, capture the flag, king of the hill, oddball, race), then a layout to play.

   LB and RB (Q and E on the keyboard) switch between FORGE and PLAY. Y (Tab) on a layout deletes it; press it twice. B (Esc) goes back.

   ![The Forge lobby](screenshots/forge-lobby.jpg)

   ![Playing a layout as capture the flag](screenshots/forge-play.jpg)

## Building

You start as the monitor, above where you spawned, looking toward the middle of the map. The prompts at the bottom of the screen say what the buttons do right now. They show your controller's buttons (`input.button_style`, and `input.hud_buttons = "hd"` for the HD buttons) or, after you use the keyboard, its keys.

![The monitor holding a Warthog](screenshots/forge-monitor.jpg)

| Controller | Keyboard and mouse | Does |
|---|---|---|
| Left stick | Movement keys | Fly |
| Right stick | Mouse | Look |
| A / left stick click | Space / Left Ctrl, C | Fly up / down |
| Left trigger (nothing held) | Left Shift | Fly faster |
| Right trigger | Left mouse button | Grab what the crosshair is on, or let go of what you hold |
| Left trigger held (holding) | Right mouse button held | Rotate mode: the right stick (the mouse) turns it; with the right trigger held too, it rolls. The left stick pushes it away and pulls it in |
| — | Wheel | Push away / pull in what you hold |
| Right stick click (rotate mode) | N | Nudge mode: small steps instead |
| B | F | Copy what you hold or aim at |
| Y | Delete, X | Delete what you hold or aim at (held for half a second instead, with a bar that fills over the crosshair, when OPTIONS > DELETE is HOLD) |
| RB (Black) | U | Set it upright |
| LB (White) | Q | Flying speed; in rotate mode, the rotation snap (off, 15, 45, 90 degrees) |
| X | E | The Forge menu; on an object or marker of your layout, its PROPERTIES |
| D-pad up (or Back + right stick click) | M | Switch between the monitor and playing as the Spartan, as in Halo 3 and Reach |

In a Forge game the d-pad's up is only this switch, on the Forge player's controller: as the Spartan it doesn't walk you forward and doesn't open the quick chat lines. While the Forge menu or the Delta Guide is open it moves through their lists instead. Outside Forge, and for the other players in split screen, it does what it always did.

Spawn points, teleporters and game type objects show as markers on the ground only while you're the monitor. Players don't see them, as a map's own teleporters have no marker: place a Teleporter or Teleporter Base from SCENERY where you want players to see one.

The keyboard's keys are `controls.forge_*` in `config.toml` (see [settings.md](settings.md)). The Forge menu's OPTIONS > CONTROLS lists them as they are set.

## The Forge menu

X (E) opens the Forge menu: a narrow panel at the right of the screen, so the map stays in view. Its title and the budget are at the top, then the tabs, the list, a box about the row chosen, and the prompts at its foot. It works like the Delta Guide: LB and RB (Q and E) change the tab, the d-pad (arrows or WASD) moves, A (Enter) chooses, B (Esc) goes back, and the mouse can click rows and prompts. X closes it.

- OBJECTS: the categories (VEHICLES, WEAPONS, EQUIPMENT, SCENERY, AI, TELEPORTERS, OBJECTIVES, SPAWNING, AI ROUTES, VOLUMES, EFFECTS, DECALS) with how many objects each has. A opens a category, and A on an object places it in your hands. The count at the top right is the budget: 512 objects and markers (`game.forge_objects`, 64 to 512; 256 before).

  ![OBJECTS](screenshots/forge-objects.jpg)

- PROPERTIES: what you hold, if you placed it, or with nothing held what the crosshair is on when you press X (an object or marker of your layout; the map's own objects open OBJECTS). It opens here then. Left and right change a value: team, respawn time, placed at start, yaw, pitch and roll, reset rotation, and physics (normal, fixed: never moves, phased: no collision, shots pass through). An AI character has its AI TEAM, AI (on or off), RESPAWN (never, or 10, 30, 60 or 120 seconds after it dies), placed at start and yaw. A spawn point has its team, game type, kind and facing; a teleporter its channel; a game type object its index (a CTF flag's team, a hill's number).

  ![PROPERTIES](screenshots/forge-properties.jpg)

- LAYOUTS: SAVE saves the layout under its title ("Blood Gulch Layout" for a new one). SAVE AS NEW saves a copy under a new title ("Blood Gulch Layout 2"). Below them are the map's saved layouts: A loads one in place of this one (press it twice, since what isn't saved is lost), Y deletes one (twice). CURRENT marks the one you're editing. To rename a layout, use the console: `forge save <title>`.

  ![LAYOUTS](screenshots/forge-layouts.jpg)

- SKY AND FOG: the layout's sky and fog (below).

- OPTIONS: SNAP (a grid, and turns in steps), MOVE SPEED, ROTATION SNAP, DELETE (PRESS deletes at a press, the default; HOLD: CONTROLLER deletes when Y is held half a second, the keyboard's key still at a press; HOLD: ALL holds both; `game.forge_hold_to_delete`), GRAB RANGE (how far the crosshair reaches to grab, copy or delete: NEAR 20 world units (about 60 m), MEDIUM 35 world units (about 105 m), FAR 60 world units (about 180 m), the default; `game.forge_grab_range`), HELD FACING (KEEP: what you hold keeps the facing you grabbed it with, the default; FOLLOW VIEW: it turns with the camera, so it keeps facing the same way from you, until you turn it by hand; `game.forge_held_facing`), MULTI-SELECT and MAGNETS (with MAGNET MARKS; [below](#multi-select-and-magnets)), UNDO and REDO, NEW ROUND (the map starts over with the layout placed again), CLEAR DEAD AI, CLEAR ALL AI (press it twice), PLAY AS SPARTAN and CONTROLS.

  ![OPTIONS](screenshots/forge-options.jpg)

The map's own objects (its vehicles, weapons, scenery and the rest) can be moved and deleted too, and the layout keeps that. One you delete is gone when the layout is loaded or played. One you grab or turn becomes one of the layout's objects: it counts in the budget, its properties can be set, and it is placed where you let it go. The map's file is never changed: the layout lists which of the map's objects it takes away.

## Sky and fog

SKY AND FOG, a tab of its own in the Forge menu, sets how the layout's outdoors looks, saved with the layout (left and right, or A, step a row):

- SKY: MAP'S, or another sky the map has. The stock multiplayer maps have one sky each, so this only changes something on maps that carry more than one.
- FOG: MAP'S or CUSTOM. FOG COLOR (grey, white, blue, teal, green, sand, orange, red, purple, black), FOG DENSITY (10 to 100 percent), FOG START and FOG END (where the fog begins and where it reaches its density) set the custom fog. Changing any of them turns the custom fog on.

The custom fog replaces the map's outdoor fog. Indoors, and the map's own fog planes, stay as they are. Every player of the Forge game, or of the layout played, sees the same sky and fog. Nothing of the map file changes, and other games draw the map's own.

## Volumes

VOLUMES places zones that act on whoever is in them:

- KILL VOLUME: kills a unit at once, the way the game kills a unit that falls out of the world.
- DAMAGE VOLUME: takes a share of full health a second (5, 10, 25, 50 or 100 percent), shields first, then health.
- GRAVITY VOLUME: scales gravity (0, 25, 50, 75, 150 or 200 percent) for what is in the air inside it: a jump, a falling vehicle, a dropped weapon.
- GARBAGE VOLUME: removes loose objects left inside it. It acts on things, not on players: vehicles nobody is in, weapons, grenades and equipment nobody carries, dropped flags, balls and bombs, and dead bodies. Each kind has its own row (REMOVED or KEPT; at least one stays on), and REMOVES AFTER says how long a thing must lie still in the volume first: AT ONCE, 3 S (the default), 5 S or 10 S. An object the layout placed is left alone while it is where the layout put it (within 0.75 world units), so a weapon on its spawn stays; one that was dropped, thrown or driven into the volume goes. What a unit holds or rides is never taken, and a player's body is left until that player has spawned again. The volume reaches half a world unit under its floor, so things lying on the ground it stands on are in it. What it removes comes back as it would after any loss: a layout's object respawns on its own timer, a flag goes home.

A volume is a box (width, length and height, from its floor up) or a sphere (its radius, resting on its floor), turned by its yaw. TARGET picks what it acts on: everyone (every unit, AI too), players, red players or blue players. Its PROPERTIES rows are TARGET, TYPE, the amount, YAW, SHAPE, WIDTH (a sphere's RADIUS), LENGTH and HEIGHT. A garbage volume has its kinds' rows in place of TARGET and REMOVES AFTER as its amount. A layout holds up to 32 volumes, within the markers' budget.

Only the monitor sees volumes: each is drawn as a wireframe in its type's color (kill red, damage orange, gravity blue, garbage green) with its marker on the floor, where the crosshair grabs it. The Spartan and anyone playing the layout see nothing. They act the same in a Forge game (as the Spartan) and in a layout played, a game tick at a time, from the layout alone. The monitor's own hidden body is left alone.

## Effects and decals

EFFECTS lists the loaded map's effects (smoke, sparks, explosions, a Banshee's glow...) and DECALS its decals (scorch marks, blood, Forerunner symbols...). On a multiplayer map, the effects and decals of what Forge brings in from the campaign maps (AI characters, campaign vehicles and objects) are listed too, but only those of a mission the layout already has a character, vehicle or object from, so a saved layout never names an effect that isn't there when it's played without them. A choice is placed like a marker: carried, let go, turned, deleted, its PROPERTIES opened from it.

- An effect plays where it stands. REPEAT is LOOP (it starts again as soon as it ends) or a number of seconds between starts (1 to 60). Placed effects never hurt anyone: an explosion's effect shows and sounds, and deals no damage.
- A decal is laid on the ground under it. SIZE scales it (30 to 400 percent).

Everyone sees them, in a Forge game and in a layout played; the monitor also sees a small marker where each stands. A layout holds up to 16 effects and 32 decals, within the markers' budget, so what they cost stays small. One effect plays at a time per marker. A layout made on one map names its effects and decals by path; a layout's effect that another copy of the map lacks is skipped.

A layout's spawn points replace the map's own for the players they fit (the game type, the team). A game type object replaces the map's own of that type (a CTF flag: that team's). Any type the layout has none of keeps the map's.

## AI characters

A multiplayer map has no AI characters in its files. Forge brings them in from your own campaign maps, and a campaign mission has its own.

![AI on Blood Gulch](screenshots/forge-ai-fight.jpg)

- **On a multiplayer map.** As a Forge game (or a layout played) of a multiplayer map starts, Forge reads the characters from the campaign maps in your maps folder: the Covenant from The Silent Cartographer (or Truth and Reconciliation, Assault on the Control Room, Keyes), the Marines from Halo (or Assault on the Control Room, The Silent Cartographer), the Flood and the Sentinels from The Library (or Keyes, 343 Guilty Spark, The Maw). Nothing is copied off your machine and nothing is kept: it takes a couple of seconds each time, and the pixels and sounds go in a file in the cache folder that is deleted when the map ends. A faction with none of its maps there isn't offered: the AI category says which are missing. Only the Xbox's map files are read.

  ![The AI category on Blood Gulch, with the Flood's and the Sentinels' campaign maps missing](screenshots/forge-ai-sources.jpg)
- **Campaign vehicles and objects.** On a multiplayer map, the same reading brings the CAMPAIGN VEHICLES category (the Banshee, the Wraith, the Shade, the campaign's Ghost and Scorpion, the Pelican and the Covenant dropship, from Assault on the Control Room and The Silent Cartographer) and the CAMPAIGN OBJECTS category (Covenant crates, shield generators and uplinks, Forerunner lights, holo displays and doors, crashed Pelicans and dropships, metal barricades, trees, from 343 Guilty Spark and The Silent Cartographer). Each item's box says its group and the mission it came from, and a group whose maps are missing is listed as such. The vehicles drive and fire as in the campaign (the Wraith's driver's seat takes the Scorpion driver's animations, since a player's unit has none of an Elite's). In a Forge game the Pelican and the dropship can be flown, on a multiplayer map and on a campaign mission that has its own (Halo and Truth and Reconciliation have both): walk up to the Pelican's nose or the gun under the dropship's nose and press action (hold it to get out). Throttle with the stick, steer with the aim, jump to climb and crouch to come down; with neither, the craft holds its height. Up to ten players ride the Pelican and eight the dropship's pods. The dropship flies unarmed: its gun is its AI gunner's, which isn't brought in.

  ![The Pelican flown over Blood Gulch](screenshots/forge-pelican-flying.jpg)

  ![CAMPAIGN VEHICLES on Blood Gulch](screenshots/forge-campaign-vehicles.jpg)

- **On a campaign mission.** The missions are in the Forge lobby after the multiplayer maps.
- **The mission stays out.** A Forge game, or a layout played, on a campaign mission is the same local game as on a multiplayer map. The mission's scripts don't run and its encounters aren't created, so there is no cinematic and none of its own characters. You start at the mission's own starting point unless the layout has spawn points, with the part of the level it's in loaded (Assault on the Control Room and Two Betrayals don't start in their first part). The mission's scripts are what switch between a level's parts as you go, so the part loaded stays the start's: flying or walking into another part of the level shows nothing there. There is no announcer (a mission has none).
- **What a character is.** The AI category lists the mission's actor variants that have a body: grunts, jackals, elites, hunters, marines, the Flood and so on, each with the weapon the mission gives it (`Elite Major Plasma Rifle`). A vehicle's crew (a dropship's gunner) is not offered. A placed character gets its variant's weapon, grenades and camouflage and fights as the mission's own do.
- **AI TEAM.** DEFAULT is the character's own side. PLAYER, HUMAN, COVENANT, FLOOD and SENTINEL put it on that side. Marines are on your side, as in the campaign.
- **AI.** OFF makes it stand where you put it, facing the way you turned it. It can still be shot.
- **RESPAWN.** NEVER, or the time after its death before it comes back where you put it.
- **The counts.** The HUD shows `AI 6/128, 3 dead`. At most 128 characters are alive at once (`game.forge_ai`, 8 to 128). Past that, a character that should come back (a respawn, a new round, a layout loaded) waits until one alive dies, and the HUD says how many wait. A dead character doesn't count against the budget, but it stays in the layout: the next round brings it back and a save keeps it. Its body goes after 45 seconds, or sooner when more than 32 bodies lie around.
- **Clearing.** OPTIONS > CLEAR DEAD AI takes the dead characters out of the layout. CLEAR ALL AI takes every character out (press it twice). Neither can be undone.

  ![OPTIONS with CLEAR DEAD AI and CLEAR ALL AI](screenshots/forge-ai-options.jpg)

AI characters are saved in the layout with their AI team, AI and respawn (layout versions 2 and 3, which were already part of the format), and their BEHAVIOR, ROUTE and VEHICLES, the routes' points and areas, and a vehicle's AI ROUTE (version 12). A layout's characters are placed when the map has them or Forge brought them in. Any other is skipped, and the log says so.

## The full object list and other maps' objects

FULL OBJECT LIST in the Forge menu's OPTIONS (`game.forge_full_list = true`, `HALO_FORGE_FULL_LIST=1`; off by default) lists every object the map's tags have, and lets the monitor bring objects in from the other maps in your maps folder. Off, the Forge menu is as described above.

- **This map's objects.** Two more categories: DEVICES (the map's machines, controls and light fixtures: doors, lifts, switches, lights; SCENERY then holds only scenery) and BIPEDS (the map's bipeds, each a body that stands where you put it, with no AI). A campaign mission's cinematic objects are listed too. What Forge never offers stays out: a vehicle's gun, the flag, the ball, a character's own weapon, the unfinished gravity rifle and flamethrower.
- **OTHER MAPS.** Its rows are the other maps in your maps folder. A on one lists that map's vehicles, weapons, equipment, scenery, machines, controls, light fixtures and bipeds that this map doesn't have; B (or left) goes back to the maps. A on an object brings it in from that map's file, with everything it needs (its model, collision, shaders, bitmaps, sounds, effects, projectiles), and puts it in your hands. It then shows in its group's category too, marked "Other map". The first object from a map takes a second or two (a campaign map's tags are read whole and checked as the game checks a map's); nothing is copied off your machine, and its pixels and sounds go in a file in the cache folder that is deleted when the map ends. It works on the multiplayer maps and on the campaign missions, as a Forge game and as a layout played. Only the Xbox's map files are read.
- **Layouts.** A layout with objects from other maps names those maps (its packs, see Layout files). When it is loaded or played with FULL OBJECT LIST on, those objects are brought in from the maps again before it is placed. With it off, or a map missing, they are skipped and the log says so. A build without this reads such a layout as before and skips only those objects.
- **Limits.** At most 64 objects from other maps a game (each is read from its map on its own), within 64 MB of tags and 512 MB of pixels and sounds. Like the rest of Forge it is local: nothing of it is sent over the network.

## Prefabs

A prefab is a group of objects saved to be placed again, on the same map or another one. Halo 3's Forge has none; nothing changes until you save one.

- **Saving.** With multi-select on, select the objects, then LAYOUTS > SAVE PREFAB (or `forge prefab save <title>`). Without a selection, the object held or under the crosshair is saved alone. The prefab keeps each object's kind, its place relative to the group, its turn and its properties (team, respawn, physics, Halo 3's spare clips and symmetry). Markers, AI characters and objects brought from other maps are not part of a prefab. At most 64 objects, none more than 250 world units from the group's base.
- **Placing.** LAYOUTS lists the prefabs after the map's layouts, on every map. A on one places it where the crosshair meets the map, as one step: one UNDO takes all of it back, and with multi-select on the placed objects are the selection, ready to be moved together. `forge prefab place <title or file>` does the same.
- **On another map.** A prefab names its objects by their tag paths, as layouts do. An object the map doesn't have is skipped, and the screen and the log say how many were (`3 placed, 1 skipped`). If what remains doesn't fit the budget, nothing is placed.
- **Files.** `forge/prefabs/<name>.hmv` in the save root: a layout file with its prefab flag set (version 18, see Layout files). It goes through the same validator, and a damaged one is refused whole with the reason. Y on a prefab's row, then Y again, deletes it (`forge prefab delete`); `forge prefab list` logs them. A prefab is never listed as a layout and can't be started as one.
- **With more than one machine.** A joined player's prefab is read from that player's own folder and placed by the host as one request: all of it or none.

## Layout options

Two rows in LAYOUTS set things about the layout as a whole. Both are saved with it and both are off until set, so a layout without them is as before.

- **MAP BARRIERS** (ON by default; `forge option barriers on|off`). OFF switches off the map's own kill barriers for this layout, in a Forge game and when it is played. On a Halo 3 map those are the scenario's kill trigger volumes (Guardian's drop, High Ground's shoreline). Falling out of the world still kills. A kill volume of the layout's own still works, so a layout can replace the map's barriers with its own.
- **LOBBY CAMERA** (NONE by default; A sets it from the monitor's view, Y clears it; `forge option camera set|clear`). Before a player's first spawn in a game of the layout, that player sees the map from the camera. On a Halo 3 map, setting it also takes a picture of that view (the game's own frame, without the monitor's HUD and menus), and saving the layout keeps the picture beside it as `<layout>.hmv.png`. With the Xbox 360's files, the Forge lobby (where END GAME in a Forge game goes back to) shows it: X (OPTIONS) there has a LAYOUT row with the map's saved layouts, and with one chosen the lobby draws that layout's picture in place of the map's and START FORGE starts from the layout. A layout without a camera shows the map's picture. With the Collection's files this build draws its own front end, which has no Forge lobby screen, so the picture isn't shown there.

`forge option list` logs both. In a game with more than one machine they are the host's: a joined player's change is asked of it and it tells everyone.

## Multi-select and magnets

Neither is in Halo 3's Forge, so both are off by default and Forge holds one object at a time, as Halo 3's does. They work on every map, Halo 3's and the Xbox's.

- **Multi-select** (MULTI-SELECT in the Forge menu's OPTIONS, `game.forge_multi_select`, `HALO_FORGE_MULTI_SELECT`). The monitor holds Back and presses A to select or deselect the object under the crosshair (or the one held), X to select every object of its kind, Y to deselect its kind, RB to select everything within 5 world units of it, B to invert the selection and LB to clear it. The selection is outlined, and only the monitor sees the outline. Grabbing one of the selection carries all of it, each object staying where it was from the one held and turning with it. Copying one copies all of them, in place, and you hold the copies; if the budget (the object count, or a Halo 3 map's money and each kind's most) can't take every copy, none is made and the screen says why. Deleting one deletes all of them. Undo and redo take each of these as one step. Up to 48 objects are selected at once. In a network game, a joined player's selection is that player's own: each object is asked of the host, and the host keeps the group as one step of its history.
- **Magnets** (MAGNETS in OPTIONS: OFF, WEAK, MEDIUM or STRONG; `game.forge_magnets`, `game.forge_magnet_strength`). While you hold an object, its snap points are compared with those of the objects near it, and the closest pair within the strength (0.2, 0.4 or 0.8 world units) is marked (MAGNET MARKS, `game.forge_magnets_shown`). Let go, and the held object moves so that the two points meet: blocks line up edge to edge without nudging. An object's snap points are the corners and the middles of the edges and faces of the box round its own collision model, from your map files; an object with no collision model uses the cube inside its bounding sphere. A carried selection snaps by all of its objects' points and moves as one.

## AI movement

A character placed holds where you put it and fights from there, as before. Its PROPERTIES can send it moving instead. Characters find their way with the map's AI navigation (the multiplayer bots' knowledge of a map, as its own module): the walkable ground with its ramps, and the jumps and drops between areas the ground alone doesn't join. The engine's own path search and actor movement do the walking, so they steer, avoid each other and take cover as they do in the campaign.

- **BEHAVIOR.** HOLD (the default) stays put. PATROL walks its ROUTE: the route's AI GO HERE points in the order you placed them, round and round, stopping where a point says; with only a PATROL AREA on the route, it walks to spots inside the area. With no route it wanders near where you put it. It leaves its route or area to fight an enemy it knows of nearby, then goes back. PURSUE goes after the nearest enemy it has seen or heard, anywhere on the map; with none known, it heads for the nearest enemy (a search). With no enemy left it walks back to where you put it.
- **ROUTE.** NONE or 1 to 16.
- **VEHICLES.** ON: the character boards a free vehicle within 30 world units (the AI's own vehicle entering, as the campaign's scripts send characters to vehicles) and drives it to its goals, or takes its gunner's seat when it already has a driver. A vehicle whose tag has the AI's driving (the Ghost) is driven by the engine's own AI driving. The engine has no AI driving for the Warthog (the campaign drives it on recorded paths), so a character drives a vehicle like that as the bots do: along the way the path search finds, facing its next step with the throttle on. A character only takes a seat its body has animations for.
- **AI ROUTES category.** AI GO HERE is a route's point. Its properties: ROUTE (1 to 16), STOP (NONE, WAIT 5 S, WAIT 15 S, LAND) and its yaw. PATROL AREA is a circle a route's characters patrol inside, with SIZE (3 to 20 world units). The monitor sees each route as a line joining its points, last to first, and each area as a ring.
- **A flown route.** Give a Pelican or Covenant dropship an AI ROUTE and it flies itself: it lifts off, flies to each point of the route at a height over it, sets down at a point whose STOP is LAND, lets its riders out, and goes on. Characters with VEHICLES on standing within 16 world units of it when it is placed or the round starts are its riders, in the seats their bodies have animations for (Marines in the Pelican; the Covenant have no animations for the riders' seats, which are set up for players). It is flown as the campaign flies its dropships on recorded paths: the craft's own controls set each tick, its own flight physics doing the flying. A player who takes the pilot's seat takes over.

![A patrol route and a patrol area on Blood Gulch](screenshots/forge-ai-routes.jpg)

What doesn't work yet: a character boards a Banshee but doesn't take off in it. Characters don't take teleporters (the game sends only players through them) or climb ladders. On Hang 'Em High a character going from the ground floor up to the walkways stops below them. Movement is local, as Forge is: nothing of it is sent over the network.

## Halo 3 maps

In Halo 3 mode (`--mode halo3`, the Xbox 360 disc's maps or the Master Chief Collection's), Forge edits Halo 3's multiplayer maps instead of the Xbox's: Construct, Narrows, The Pit, High Ground, Guardian, Isolation, Valhalla, Epitaph, Sandtrap, Snowbound and Last Resort, and of the map packs the ones your maps folder has: Foundry, Rat's Nest, Standoff, Avalanche, Blackout, Ghost Town, Cold Storage, Assembly, Orbital, Sandbox, Citadel, Heretic, Longshore, and the Collection's Edge, Icebox and Waterfall. The Forge lobby lists the ones installed, and `forge start construct`, `forge play construct <layout> ctf` and the layouts work as on any map (the short names are the map files': `warehouse` is Foundry, `riverworld` Valhalla, `shrine` Sandtrap). Outside Halo 3 mode they aren't offered, and in it the Xbox's maps aren't. With the Collection's files, where this build draws its own front end, the main menu has a FORGE row: pick a map and the Forge game starts.

- **Halo 3's own menus:** X opens the map's own Forge screens, not this build's panel: the object creation menu (LB and RB, or left and right, go through Halo 3's seven categories, WEAPONS to GOALS; each object with how many more may be placed and its price; A places, B closes), X there the budget summary (what each category has spent), and with an object held its properties menu. Y goes to this build's LAYOUTS, SKY AND FOG and OPTIONS, which Halo 3's screens don't have. The monitor's HUD is Halo 3's as well: its reticle (on an object, holding one) and the budget meter with the money left (this build's map title and budget lines then aren't drawn). `game.forge_halo3_menus = false` (FORGE HALO 3 MENUS in the settings, `HALO_FORGE_HALO3_MENUS`) brings back this build's panel, prompt bar and lines everywhere; `HALO_H3_FORGE_UI=0` does it for the screens alone.
- **Item properties:** the properties menu lists Halo 3's rows in Halo 3's order, with the words the map gives them and their values: Respawn Rate, Team, Teleporter Channel, On Map at Start, Spare Clips, Symmetry, Spawn Order and the shapes, each with the map's line about it under ITEM PROPERTIES.
  - **Spare Clips** (a weapon's): 0 to 2, the map's own range. The weapon is placed with a full magazine and that many more, as Halo 3 gives it (never more than it can carry). Until it is set, a weapon keeps its own ammunition.
  - **Symmetry** (an object's, and a spawn point's, teleporter's or flag's): Symmetric and Asymmetric, besides the default (both). When the layout is played, an object for symmetric games only is left out of an asymmetric game (One Flag, One Bomb, Infection, Juggernaut, a one-sided VIP game, timed single-flag CTF), and the other way round.
  - **Shape** (a hill's): Cylinder or Box, with Radius (or Width), Depth, Top and Bottom in the map's half-unit steps. A shaped hill is its own hill with that boundary; each of its sizes is kept. **Spawn Order** (a hill's, 0 to 10) is the order the hills are played in, as Halo 3 sorts them.
  - All of them are saved in the layout (version 17) and in the `.mvar`, and a joined player's changes are asked of the host as the other rows are. A map variant laid over the map orders its hills by their spawn order too (`HALO_H3_HILL_ORDER=0`: the map's order). A map variant laid over the map keeps them too: in a game that isn't Forge, a weapon of the variant is made with its spare clips (a full magazine and that many more, up to what the weapon carries), and an object for symmetric games only isn't made in an asymmetric game, nor the other way round; the map's own objects follow their symmetry the same way. This holds for vehicles, weapons and equipment; scenery and crates are made in every game. In Forge everything is made, as in Halo 3. `HALO_H3_PLACEMENT_RULES=0` plays every object with its own ammunition; `HALO_H3_PLACEMENT_LOG=1` logs each object left out and each weapon's rounds. This build's own rows (Yaw, Pitch, Roll, Reset Rotation, Physics, the AI's) follow Halo 3's. `HALO_H3_FORGE_PROPERTY_ROWS=0`: this build's rows and words.
- **Start** opens Halo 3's start menu on its FORGE pane, as the monitor or as the Spartan (GO TO PLAYER MODE, or GO TO EDIT MODE, SAVE CHANGES, SAVE AS NEW MAP..., START NEW ROUND, CHANGE GAME TYPE, CHANGE TEAMS, LEAVE GAME, END GAME, then the layouts). LB or RB goes to its SETTINGS tab and back; B or Start closes it. In a Forge game the SETTINGS tab has Halo 3's CAMERA SETTINGS under GAME CONTROLS: CAMERA PANNING (HOLD or TOGGLE: the right stick's click keeps the monitor flying level along the ground while held, or until clicked again), CAMERA SPEED (SLOW, NORMAL, FAST, VERY FAST: Halo 3's 0.3, 0.8, 1.5 and 2) and CAMERA THRUST (SLOW, NORMAL, FAST: how much the left trigger speeds it). Left and right, or A, change a row; they're kept in `game.forge_camera_panning`, `game.forge_camera_speed` and `game.forge_camera_thrust` and count only on Halo 3 maps.
- **The monitor's hints** run along the bottom in Halo 3's font with Halo 3's button pictures and words (Pick Up, Drop, Item Menu, and the d-pad's up for Player Mode and Edit Mode); with the keyboard, its keys in brackets. With the Collection's files, which have no font package, the words are in this build's font and the button pictures are the Collection's own, from `halo3/maps/fonts/font_package_icon.bin`.
- **The palette is the map's own:** the vehicles, weapons, equipment, scenery and teleporters of the map's Halo 3 Forge palette, under Halo 3's names as the map's own strings give them (Fusion Coil, Bubble Shield, Crate, Single...). A kind the map's palette names that no placement of the map makes is made for Forge when the map loads (with Forge on). The Collection's later kinds its palettes name are offered too: the Automag, the Golf Club and, on Sandbox, Foundry and Avalanche, the anti-air Wraith. A kind this build can't make yet isn't offered, and the log says which (the powerups, the wrecked Warthog turret, the rocket launcher ammunition, the invisibility equipment). The four grenades are offered: frag and plasma, and Halo 3's spike and firebomb grenades, which on a Halo 3 multiplayer map are the third and fourth grenade types (picked up as the map's own are, chosen with the switch grenade button, each thrown with its own model and Halo 3's explosion).
- **The budget is Halo 3's:** each kind costs its price, and the layout's kinds together may cost no more than the map's budget (Construct's is $500). The Forge menu's header and the HUD show it (`Objects 4/512, Budget $18 / $500`), and a kind's box shows its price and how many of it the map allows (`$10 each, 1 of 2 placed`). Past either, the choice is refused and the screen says why. The object count (`game.forge_objects`) holds as well.
- **Equipment** placed is a pickup as the map's own are: walk over it to carry it, the flashlight's button deploys it. One taken doesn't come back by itself.
- **No AI characters** on a Halo 3 map: the campaign maps Forge brings characters from are the Xbox's Halo CE missions. The AI, CAMPAIGN VEHICLES and CAMPAIGN OBJECTS categories are empty.
- **Teleporters:** the Halo 3 pads (Sender Node, Receiver Node, Two-Way Node in TELEPORTERS) take players: the first sender to the first receiver, the second to the second, and two-way nodes in pairs, both ways. Halo 3's own channel setting isn't there yet, so pairs follow the order they were placed in.

## Halo 3 map variants

Halo 3's own map variants, the files Halo 3's Forge saved (`.mvar`: the Collection ships them in `halo3/map_variants` and `halo3/hopper_map_variants`, beside `halo3/maps`), can be played. A variant says which of the map's objects were moved, changed or removed and which objects were added, each with its place, its team, its spawn time, the game types it is for and, for a hill or a territory, its boundary. When a variant is selected and a game starts on its map, the level is made with the variant's objects in place of the map's. The map file is never changed.

- Select one with `HALO_H3_MAP_VARIANT=<name>` or, in the console, `forge variant <name>`: a file's name in those folders (`h3_hardcoreGuardian`, with or without `.mvar`), a full path to a file, or the variant's title. `forge variant none` plays the maps as they are again, and `forge variant` says which is selected. It holds for every game started after it on the variant's map: other maps are played as they are.
- The log says what was done: `h3 map variant: guardian: "<title>" (<file>) laid over the scenario: of its 238 objects, 40 of the map's moved or changed, 20 removed, 47 added, 0 of kinds not placed`.
- A variant saved on another version of the map (its count of the map's objects differs, or an object isn't the kind the map places there) is refused, and the map is played as it is. So is a file of a version this build doesn't read. The log says which.
- A Forge game on the variant's map starts with the variant's objects as the map's own: they can be moved and deleted as the map's objects can, and a layout saved there lists what it takes away from them.
- The budget is the variant's: its own budget (MLG Onslaught's $700 on Foundry, whose map gives $3000) and what it spends, each kind it holds at the most it reserves times its price, as Halo 3 counts it. Placing more of a kind counts against the same numbers.
- **Saving a map variant:** SAVE on a Halo 3 map writes the layout twice: this build's `.hmv`, and beside it a `.mvar` of the same name in Halo 3's own format (`<save folder>/forge/<map>/<name>.mvar`). It is made from the variant the game was played on, or, with none, from the map's own default variant in the Collection's folders. The map's objects you deleted or moved are taken out of it, and the objects you placed are added, each at its place with its team and respawn time. The kinds of the map's palette are written; Forge's own markers, volumes, effects and AI aren't, so the `.hmv` stays the full layout. `forge variant <name>` then plays it like any of Halo 3's variants. `HALO_H3_FORGE_SAVE_MVAR=0` writes only the `.hmv`.
- In a network game the host's variant is played: the host sends its variant file to each player who joins, before that player loads the map ([below](#halo-3-forge-with-more-than-one-machine)). Only the host chooses it: the XBOX 360 MAP row on a joined machine is refused and says so, and the host's choice holds from its next game. Importing and exporting are each machine's own files and work on any machine.

### Your own files from an Xbox 360

The game variants and Forge maps you saved on an Xbox 360 can be brought in. Copy them to `<save folder>/forge/from_xbox360` and choose IMPORT XBOX 360 FILES in the Forge menu's LAYOUTS (in Halo 3's own start menu: the FORGE pane, after the map's layouts); every file there is read and the screen says how many map variants and game types came in and how many were refused. `forge import` in the console does the same, `forge import <file>` one file by its path, and `HALO_H3_IMPORT_FOLDER` names another folder to read. The file can be the saved file itself or the Xbox 360 content package the console keeps it in, as copied off its drive or a USB stick. Nothing is sent anywhere.

- **The file is checked whole first.** Its chunks must all lie inside it and its end chunk must say its true size (and, where it has one, its CRC-32 must match); it must be a game variant or a map variant as the Xbox 360 writes them; and every value must be one the original takes: counts, places inside the variant's bounds, directions, boundaries, quotas, trait choices, times and scores. A file that fails any check is refused whole and the console and log say why (`forge import: refused: object 12 lies outside the variant's bounds`). So are the Collection's own files (they need no import: select them as they are), saved films, screenshots, files signed for Xbox LIVE and anything else.
- **A content package is read through its own tables.** The package's header, its hash tables and every block of its file list and of the file are checked against their SHA-1 hashes, and the file's blocks are followed wherever the package keeps them, in order or not, across its hash tables. Only a Halo 3 (or ODST) saved-game package a console made is read; the saved file inside it then goes through the checks above. A package that is cut short or damaged, one made by Xbox LIVE, another game's, or anything but a saved game is refused whole, with the reason (`forge import: refused: it is an Xbox 360 content package that doesn't read: block 7 of its file sandbox.map doesn't match its hash: the package is damaged`). The console's signature isn't checked: this engine has no console keys.
- **Where it goes:** a map variant to `<save folder>/forge/imported/<name>.mvar`, a game variant to `<save folder>/gametypes/halo3/<name>.mpvr`, under a name made from its title (lower-case letters, digits and `_`). The file is kept as it is. Importing the same file again finds the one already there.
- **A Forge map** is then selected like any map variant: the XBOX 360 MAP row under IMPORT XBOX 360 FILES steps through the imported maps of the map being played (A: the next one, then NONE; Y twice: start the Forge game again on the one shown), or `forge variant <name>` (or its title; `forge variant next`, `forge variant load` and `forge variant list` are the row's steps), and it plays in Forge and in games on its map, on the Xbox 360's map files or the Collection's. Halo 3 numbers a map's objects by that map file, and the 360's and the Collection's files number them differently, so the variant's objects are matched to the map's own palette: by their numbers when the variant was saved on this very map file (its checksum is the one in the map's header), otherwise in the order Halo 3 makes a variant's list in, laid on the map's palette so that the most kinds fit (their most allowed and price; the Collection's later kinds are passed over), never in a palette its objects' types rule out. The log says which: `(an Xbox 360 file, saved on another copy of the map ...: its 87 quotas laid on map 340's palettes in order, 87 of them fitting ...)`. A variant whose list doesn't fit the map (fewer than half of its kinds fit) is not used, and the map is played as it is.
- **A game variant** is played by its file's name with `.mpvr` (`low_grav_rockets.mpvr`; a bare name stays a stock game type's, so a file titled "Slayer" never takes Slayer's place) as a game type, on the game engine its file names (Slayer, Capture the Flag, Oddball, King of the Hill, Assault, Infection, Territories, Juggernaut, VIP): its rounds, respawn times, lives, scores, friendly fire, weapon and vehicle sets and every trait set (the players', the respawned player's, each role's) are the file's, played as the level's own built-in variants are. A Forge (editor) game type has nothing to play and is refused.

### Taking your files to an Xbox 360

A layout you made in Forge, or a game type, can be written as the Xbox 360's own file. EXPORT FOR XBOX 360, the row after XBOX 360 MAP (`forge export` in the console), writes the saved layout to `<save folder>/forge/for_xbox360` as `<layout>.mvar` and as the content package `<layout>.pkg`, and every game type to its `gametypes` folder: the imported ones as they came and the level's built-in ones as `<type>_<name>.mpvr`. Save the layout first; with no saved layout only the game types are written. The console's `forge export ...` writes one file where you say:

- `forge export map [<layout>] <file>` writes a layout of the map loaded (by its name or title, or the chosen one) as an Xbox 360 map variant file. Halo 3 numbers a map's objects by that map file, so the file gets the Xbox 360 map's own numbers and its checksum, never the Collection's: on the 360's map files they are the map's; on the Collection's they come from your 360 copy of the map (a folder `maps_halo3_x360` in the data folder, beside `maps_halo3`, holding your 360 maps; `HALO_H3_X360_MAPS` names another folder there: the kinds are matched by their tags' names, else in Halo 3's order) or, without it, from an Xbox 360 file of that map you imported (matched in Halo 3's order). Objects of kinds the 360 map hasn't (the Collection added some) are left out, and the log says how many. With neither the 360 map nor an imported 360 file of it, the export is refused and says so.
- `forge export gametype <type> <name> <file>` writes one of the level's built-in game types (`slayer rockets`), `forge export gametype <name>.mpvr <file>` an imported one, as an Xbox 360 game variant file.
- `forge export package <file> <package>` puts such a file in an Xbox 360 content package, under the name Halo 3 gives its kind (`sandbox.map`, `variant.slayer`...) and with its title. The package is not signed: an Xbox 360 takes it once your own tools have signed it for your console. This engine has no keys and never signs anything, for a console or for Xbox LIVE.

## Halo 3 Forge with more than one machine

In Halo 3 mode, a multiplayer game you host for others can be a Forge game that everyone edits together. Turn on `game.forge_hosted` (`HALO_FORGE_HOSTED=1`, FORGE HOSTED GAMES in SETTINGS) on the machine that hosts, a player's copy or a dedicated server. Then every Halo 3 multiplayer map it hosts is a Forge game. Players who join get the monitor too, without changing anything on their side.

- **The host keeps the layout.** What a joined player places, moves or deletes is asked of the host. The host does it within its own budget, then tells every machine. A placed object goes into the hands of the player who asked for it once the host has made it. A move is sent once, when the object is let go and has come to rest, not while it is carried. While a joined player carries an object, the host keeps it still where it was and lets nobody else pick it up, and the host's updates of it are not taken on that player's machine, so a carried vehicle or weapon neither falls on the host nor shakes for its holder; the others see it move when it is let go. A marker a joined player asks for goes into that player's hands too. A copy keeps the original's properties (team, respawn, physics, spare clips, symmetry). A group - a copied selection or a prefab - is placed whole or not at all: if the host can't place one of its objects, it takes back the ones it had placed. If the host refuses something, for example because the budget is spent, that player's screen says so.
- **Everyone sees the same layout:** placed objects, moved ones, deleted ones, the map's own objects moved or deleted, the markers (spawn points, teleporters, game type objects, volumes, AI routes and areas) and the budget meter. A player who joins in the middle is sent the layout as it stands.
- **Joined players edit everything but effects.** Undo and redo, PROPERTIES, placing, moving and deleting markers, and SAVE work on a joined machine too: each is asked of the host, which does it and tells everyone, and what the host says about it (`Undone: Crate`, a refusal, `Saved`) shows on the screen of the player who asked. Undo and redo take back the game's last edit, whoever made it, since the history is the host's. SAVE saves the layout in the host's folder, with what everyone placed. A dedicated server, which has no monitor, also saves from its console with `forge save <name>`. Effects and decals, NEW ROUND and DELETE ALL stay with the host for now; on a joined machine they say so on the screen.
- **The map variant is the host's.** Before a joining machine loads the map, the host sends it the map variant file its game is played on, and that machine plays it in place of its own choice for as long as it is in that game. The file is kept in `forge/network/` in the save root, under the host's file name. A host playing no variant tells joiners so, and they play the map as it is. This works for any Halo 3 network game, Forge or not, so the players no longer need to pick the same variant.
- **A hosted game can start from a saved layout.** Set `game.forge_hosted_layout` (`HALO_FORGE_HOSTED_LAYOUT`) on the host to the name of a layout saved on that map (in `forge/<map>/` in its save root; `.hmv` may be left out). The hosted Forge game starts with the layout placed, and every joining machine gets it, including the map's own objects the layout takes away. On a network host those are taken away once the map has made them, not skipped as it loads, so every machine makes the same objects at the same places.
- With `game.forge_hosted` off, hosted games play as before. Halo CE and Halo 2 games send none of this.

## From the console

- `forge start bloodgulch` starts a Forge game of Blood Gulch (any of the Xbox multiplayer maps or the campaign missions, by its short name: `beavercreek`, `hangemhigh`, `longest`, `a30`, `b30`...).
- `forge start bloodgulch my_layout` starts it with a saved layout placed.
- `forge play bloodgulch my_layout ctf` plays a saved layout as `slayer` (the default), `teamslayer`, `ctf`, `king`, `oddball` or `race`.
- `forge layouts` lists the saved layouts (a damaged one is listed as such, never read).

## Layout files

Layouts are saved in `forge/<map>/<name>.hmv` in the save root. The name is made from the title: lower-case letters, digits and `_`, with a number when another layout has it. Names Windows keeps for devices (`con`, `prn`, `aux`, `nul`, `com1` to `com9`, `lpt1` to `lpt9`) are never used: a layout titled `CON` is saved as `con_1.hmv`, and a file or map folder with one of those names is never opened. The format is small and fixed, so layouts can be shared as files:

- a 64-byte header: `HFRG`, version, header size, flags, the map's short name, the map's checksum, the counts, the payload's size and its CRC-32;
- the packs: the other maps the layout's objects were brought in from (recipe `omap`, the map's short name);
- the tag paths the records place (never tag indices);
- 48-byte records: kind, path index, team, position, yaw, pitch and roll, respawn time, game types, flags;
- the map's own objects the layout takes away (version 11): each by its category and its index in the map's list;
- the title, author, description and date, as UTF-8.

All little-endian. Versions 1 to 7 and 11 to 21 are read. Each version adds what a layout may hold (AI settings, spawn points, teleporters, game type objects, physics, the map's own objects taken away, AI movement; version 13: more than 256 records, up to 512; version 14: volumes; version 15: the sky and fog; version 16: effects and decals; version 17: Halo 3's spare clips, symmetry and a hill's shape; version 18: a prefab; version 19: a garbage volume; version 20: the map's barriers off; version 21: a lobby camera), and a layout is written as the lowest version that holds it, so a layout without the newer things stays readable by older builds, and a build from before the bigger budget reads a layout of more than 256 as one from a newer build. Versions 8 to 10 are kept for the layouts of the Vita build (game modes, boundaries, a lobby camera) and aren't read here; version 11 is the number the Halo CE Vita build uses for the same list of the map's own objects. `port/linux/game/forge_files.h` describes every byte.

Every file goes through the validator before anything is read from it, whether you made it or it came from somewhere else. It checks the size, the header, the version, the map, the counts against the limits, the payload size and CRC-32, every path (characters, length, groups Forge places), every record (kind, path index, every field in range, finite floats inside the world, no unknown flags) and the texts (terminated UTF-8). A file that fails any check is refused whole and the log says why. When a layout is placed, a record whose tag the map doesn't have is skipped, and the budget and the map's bounds are checked again.

## Console commands

Besides `start`, `play` and `layouts`: `forge import [<file>]` (Halo 3: [your own files from an Xbox 360](#your-own-files-from-an-xbox-360)), `forge export [map|gametype|package ...]` (Halo 3: [taking your files to an Xbox 360](#taking-your-files-to-an-xbox-360)), `forge` (switch monitor and Spartan), `forge save <title>`, `forge spawn <name>`, `forge marker respawn|initial|sender|receiver|flag|hill|oddball|race|route|area|kill|damage|gravity|garbage`, `forge effect <name>`, `forge decal <name>`, `forge grab [#id]`, `forge drop`, `forge delete [#id]`, `forge turn <degrees>`, `forge property <name> [-]` (Halo 3's too: `spareclips`, `symmetry`, `shape`, `shapewidth`, `shapedepth`, `shapetop`, `shapebottom`), `forge select aim|kind|unkind|radius|invert|clear|grab|copy|delete|list`, `forge prefab save|place|delete|list`, `forge option barriers|camera|list`, `forge magnets [beside <gap>]`, `forge distance <world units>`, `forge environment sky|fog|color|density|start|end [-]`, `forge nudge <direction>`, `forge snap [on|off]`, `forge undo`, `forge redo`, `forge deleteall <category>`, `forge clearai dead|all`, `forge round`, `forge camera x y z yaw pitch`, `forge list [category]`, and `forge where`, `budget`, `objects`, `spawns`, `netflags`, `map [category]` (the map's own objects, and the ones the layout takes away), `ai` (and `ai move`, the characters' movement and the flown routes) to log the state. The tests' controller: `forge press`, `forge stick`, `forge look`, `forge menu open|close`, `forge shot`, `forge kill #id` (an AI character).
