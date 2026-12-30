# What's new

What changed between releases, in short. The full notes for each release
are in [release-notes](release-notes/), and what's next is in
[What's coming](roadmap.md).

## 0.9.3a (December 29)

Halo 2 co-op and the full main menu, Halo 3 co-op and dual wielding,
matchmaking on the Xbox and Xbox 360 files, and Gun Game and Infection for
Halo CE.

### Halo 2

The full main menu is back on both the Xbox and MCC files: CAMPAIGN, SPLIT
SCREEN, SYSTEM LINK and the rest.

You can play the campaign in co-op over the network, or with up to four
players in split screen. The Xbox had two. Co-op starts from Halo 2's own
sign-in screen, goes back to the last checkpoint when everyone is dead, and
moves on to the next level.

Halo 2 plays closer to the Xbox now: spawn protection, the sword's hold
after a lunge, the melee lunge's reach, a jump just off a ledge, crouch, and
active camouflage. Shadows fall the way Halo 2 casts them, and the bloom
works on bgfx. Turf's doors open and its trucks blow up.

Friends, invites, parties, messages, clans and voice chat all work in Halo
2's own screens. Armor colors can be picked and are worn in game.

### Halo 3

Campaign co-op for 2 to 4 players, in split screen or online, and dual
wielding, both by Lord BirchWood. ODST gets split screen too.

Matchmaking is in the Halo 3 menus. Direct IP and hosting a listed game
work in both front ends, and joining asks for a password when a game has
one. Large levels like Icebox and Edge load whole. LAN games can keep going
when the host leaves, if you turn on HOST MIGRATION.

### Matchmaking

Halo 2 on the Xbox files gets 7 playlists, ranked and social, like it had
on Xbox Live. Halo 3 on the Xbox 360 files gets 7 too. They go live with
Tuesday's server update. MCC's files keep their playlists. Short matches
fill with bots, and the bots play.

### Halo CE

Gun Game and Infection. Chimera's color codes show in names and chat.
BRIGHTNESS is in the video settings, at the Xbox's 1.0. With light
effects on, plasma bolts and flares light the players around them. Game
types from Halo PC, Custom Edition and the Mac can go straight into the
game types folder.

Map sharing is on by default and asks once before it first shares.

### Mods

A mod can replace the medal icons
([Replacing the game's own art](mod-assets.md)).

### Platforms

- Windows and Linux are 64-bit only from 0.9.3a.
- Linux's main download is the AppImage. The zip stays.
- Android gets a signed APK, and the updater installs it.
- The updater shows what's new before you update.
- RecompLauncher can install and run Chupathingy.
- The setup screen's Play list shows every game, with one row each for
  Halo 2 and Halo 3.
- Steam Deck: SWITCH GAME works after the Delta Guide, and a second
  controller opens the Guide.
- The original Xbox has internet play on by default and hosts 8 players
  online.

### Servers

The control panel has a Game types tab and nine tabs instead of thirteen.
The first-run setup finishes without a browser and has recovery codes. The
Linux download has a start script.

### Compatibility

- Halo CE plays with Legacy players (OpenCE-compatible clients) in both
  directions, on Legacy networks 44, 45 and 46. The nightly build runs a wire
  test for each, and a game against a real OpenCE build.
- Matchmaking on the Xbox and Xbox 360 files needs 0.9.3a. For other Halo
  2 and Halo 3 games, play on the same version as the host.
- On a 32-bit system, stay on 0.9.3. The updater tells you.
- Your saves, profiles and settings carry over.

All the platforms, files and mods are on [Compatibility](compatibility.md).
The full list goes in the release notes on release day.

## 0.9.3 (December 24)

Halo 2 and Halo 3 online on the computers and Android, Headhunter,
matchmaking, Shadowrun, bots that fight, a new renderer by default, and
Halo 3: ODST as an Alpha. The full list is in
[the 0.9.3 notes](release-notes/0.9.3.md).
