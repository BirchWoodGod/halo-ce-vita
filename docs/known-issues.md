# Known issues

Bugs we know about in Chupathingy 0.9.3a, by game. What each game does is in
[What plays where](features.md).

Found something that isn't here? Post it in #bug-reports on the
[Discord](https://discord.gg/chupathingy) (or #reportes in Spanish), and
[send your logs](play/fixing-problems.md#send-your-logs).

## Halo 2

- The campaign is early. Its levels load and play, co-op too, but
  scripts, enemies and checkpoints still have gaps
  ([#3388](https://github.com/ChupathingyCE/chupathingyce/issues/3388)).
- Some effects don't look like the Xbox game yet: the first moments of a
  frag grenade's blast, the needler's glow, the plasma weapons' heat meter
  at rest, and the muzzle smoke of the SMG and battle rifle.
- Physics is early. Crates, fusion coils and Midship's platform move, but
  vehicles and held objects don't feel like Halo 2 yet
  ([#3389](https://github.com/ChupathingyCE/chupathingyce/issues/3389)).
- The glitches people love (super bounces, BXR, BXB, double shot and the
  rest) are a goal, and none of them is checked yet
  ([What plays where](features.md#the-glitches-people-love)).
- Some weapon and vehicle numbers aren't measured against the game yet,
  such as the Warthog's top speed and the sword's lunge
  ([#3382](https://github.com/ChupathingyCE/chupathingyce/issues/3382)).
- Lighting and shadows are still missing pieces: first-person lighting,
  fog, and object and sun shadows
  ([#3384](https://github.com/ChupathingyCE/chupathingyce/issues/3384)).
  Some glass is still drawn with a stand-in
  ([#3383](https://github.com/ChupathingyCE/chupathingyce/issues/3383)).
- Menus and HUD: objective waypoints, some reticle states and a few pause
  menu pages are missing
  ([#3385](https://github.com/ChupathingyCE/chupathingyce/issues/3385)).
- Split screen: the kill feed's text isn't in Halo 2's font, and shadows
  stay on
  ([#3420](https://github.com/ChupathingyCE/chupathingyce/issues/3420)).
- The postgame report keeps kills between players for the first 16 players
  only ([#3409](https://github.com/ChupathingyCE/chupathingyce/issues/3409)).
- On Windows, Halo 2 takes about 1 GB of memory the first time it starts
  ([#3421](https://github.com/ChupathingyCE/chupathingyce/issues/3421)).
- Brightness in Halo 2's settings is kept, but the picture doesn't change
  yet.
- With MCC's Halo `bloodgulch.map` as the only Halo map, the Halo
  dialogue and music Halo 2 and Halo 3 borrow are silent.

## Halo 3

- Halo 3 is a beta: the campaign, multiplayer and its menus all have gaps
  ([#3391](https://github.com/ChupathingyCE/chupathingyce/issues/3391)).
- The menus are stand-ins. With MCC's files they're our own basic screens;
  with the Xbox 360 game's files they're Halo 3's own, but in our font,
  with no animations or sounds.
- With MCC's files, the announcer is silent.
- Co-op: every player is the Chief for now, and after a won mission a
  player who joined goes back to the lobby instead of the next mission
  ([#3856](https://github.com/ChupathingyCE/chupathingyce/issues/3856)).
- With the Xbox 360 files, a few sounds are still Halo CE's
  ([#4258](https://github.com/ChupathingyCE/chupathingyce/issues/4258)).
- A turret torn off its stand is held without its carry pose.
- A Mongoose's rider doesn't sit right on it.
- Round games: there's no round clock or round number on the HUD yet, and
  the round rules (the pause between rounds, One Flag's flag places) are
  stand-ins. Saved game types aren't read yet.
- Sandtrap's flag stands are held on the Elephants by a stand-in rule.
- Spike and firebomb grenade fragments can land differently on each
  machine ([#3408](https://github.com/ChupathingyCE/chupathingyce/issues/3408)).
- Equipment isn't fully networked yet
  ([#3392](https://github.com/ChupathingyCE/chupathingyce/issues/3392)).

## Halo 2 and Halo 3 online

- If the host leaves, the game ends, unless `network.host_migration` is on
  (Halo 3 only, LAN games, off by default: another player's machine takes the
  game, its lobby or its scores screen over, bots included; a host lost while
  a level loads still ends the game). Halo 2 has no host migration yet
  ([#3393](https://github.com/ChupathingyCE/chupathingyce/issues/3393)).
- A game hosted on another version of Chupathingy can leave you at the
  sky without spawning. Play on the same version as the host.

## Halo CE

- A few Custom Edition maps' own pause menus show an empty panel
  ([#1111](https://github.com/ChupathingyCE/chupathingyce/issues/1111)).
- Some maps with their own HD HUD art show artifacts on the meters
  ([#2868](https://github.com/ChupathingyCE/chupathingyce/issues/2868),
  [#2869](https://github.com/ChupathingyCE/chupathingyce/issues/2869)).
- Network co-op: cutscene cameras and level section changes can go wrong
  ([#942](https://github.com/ChupathingyCE/chupathingyce/issues/942)).
- Forge with a controller: rotate mode doesn't turn a held object until
  you've opened the Forge menu once
  ([#2867](https://github.com/ChupathingyCE/chupathingyce/issues/2867)).

## Stubbs the Zombie

- Some of the levels' script functions do nothing yet, so a few scripted
  moments may not happen
  ([#3397](https://github.com/ChupathingyCE/chupathingyce/issues/3397)).
- The HUD is a text stand-in.
- No online play.

## SPV3

- SPV3 3.4 isn't supported yet. Stay on 3.3.0.
- Online co-op is experimental: players who join see zero of the third and
  fourth grenade types, keep the old skies and lighting, and don't get the
  Firefight loadout
  ([#3398](https://github.com/ChupathingyCE/chupathingyce/issues/3398)).
- OpenGL doesn't draw SPV3's normal maps, specular maps or directional
  lightmaps. The default renderer does.

## Windows

- Windows may warn that the app isn't recognized, because the build isn't
  signed yet. Choose More info, then Run anyway.
- Some players' Vulkan stopped starting after 0.9.2c. Direct3D 12 is the
  default now, and if Vulkan closes early once, the next start tries it
  again
  ([#2989](https://github.com/ChupathingyCE/chupathingyce/issues/2989)).
- Direct3D 12 can drop frames in big 16 player games
  ([#2806](https://github.com/ChupathingyCE/chupathingyce/issues/2806)).

## Steam Deck and Android

- Steam Deck: with Steam's menu open, controller presses can still reach
  the game ([#1819](https://github.com/ChupathingyCE/chupathingyce/issues/1819)).
- Android: light glows and lens flares can be missing
  ([#2472](https://github.com/ChupathingyCE/chupathingyce/issues/2472)),
  and some older Adreno 6xx phones crash at launch
  ([#2423](https://github.com/ChupathingyCE/chupathingyce/issues/2423)).
- Android: Halo 2 and Halo 3 haven't been tested on a phone's GPU yet. The
  touch controls are Halo's, and Halo 3 uses more memory the longer a game
  goes. MCC's files are big on a phone: about 2 GB for Halo 2 and 5 GB for
  Halo 3.

## Consoles

The console builds are test builds.

- Original Xbox: frames can drop in big multiplayer games
  ([#2012](https://github.com/ChupathingyCE/chupathingyce/issues/2012)).
  System Link between two Xboxes isn't proven yet
  ([warthog-xbox#241](https://github.com/ChupathingyCE/warthog-xbox/issues/241)).
- Xbox 360: memory is tight at boot
  ([#2877](https://github.com/ChupathingyCE/chupathingyce/issues/2877)).
- Wii U: split screen and the campaign still need a test pass
  ([warthog-wiiu#103](https://github.com/ChupathingyCE/warthog-wiiu/issues/103)).
- Profiles and game types saved on a console read wrong on a computer, and
  the other way round
  ([#3399](https://github.com/ChupathingyCE/chupathingyce/issues/3399)).
- Halo 2, Halo 3, Stubbs, SPV3 and Shadowrun aren't on the consoles yet.
