# Maps

Chupathingy plays the Xbox maps from your disc, Halo PC and Custom Edition maps, HaloMD maps and community Xbox map packs. Each kind has its own folder.

## The data folder

Each game has one folder in the data folder, and each kind of map has a folder in it:

```
assets_halo/
  maps/        the Xbox maps from your disc, with ui.map
  ce/          Custom Edition maps, with its bitmaps.map, sounds.map and loc.map
  pc/          the maps from your Halo PC disc
  md/          HaloMD maps
  cex/         Halo CE+ Xbox (each map pack has a folder of its own here)
  spv3/        SPV3
  mcc/         Halo MCC custom maps and Workshop items
  os/          OpenSauce maps
  bink/        the movies from your disc
assets_stubbs/
  maps/        Stubbs the Zombie's Xbox maps
assets_shadowrun/  Shadowrun's maps (also assets_shadowrun_2005 and assets_shadowrun_r6)
maps_halo2_mcc/      Halo 2 (MCC): MCC's halo2/h2_maps_win64_dx11
maps_halo2_xbox/     Halo 2 (Xbox): the Xbox game's maps
maps_halo3_mcc/      Halo 3 (MCC): MCC's halo3/maps, with its info folder
maps_halo3_xbox360/  Halo 3 (Xbox 360): the Xbox 360 game's maps
maps_ark/      the retired --ark test build of Project Ark (left where it is)
```

An older `maps_halo2` or `maps_halo3` folder is moved into the right one of
these at start, by what is in it, and a link is left at its old name. More in
[Halo 2 and Halo 3 files](#halo-2-and-halo-3-files) below.

Stubbs and Shadowrun have pages of their own: [stubbs.md](stubbs.md) and
[shadowrun.md](shadowrun.md). How Halo 2 and Halo 3 play is on [halo2.md](halo2.md).

Before 0.9.3 each of these was a folder of its own next to the others: `maps`, `maps_ce`, `maps_pc`, `maps_md`,
`maps_cex` (or another `maps_<pack>`), `maps_spv3`, `maps_mcc`, `maps_os`, `maps_stubbs` and `bink`. The first start of
0.9.3 moves them into their new places, and leaves a link at each old name (`maps` is a link to `assets_halo/maps`,
`maps_ce` to `assets_halo/ce`, `maps_stubbs` to `assets_stubbs/maps`). Older builds (0.9.2c and before), OpenCE and
older servers that share the folder keep finding everything by the old names. A later release (about 0.9.4) takes
those links away again.

Each folder is moved whole, or as a link if it is one (a relative link gets its target fixed for its new place).
Nothing is copied or deleted. If the new folder is already there, the old one's files go into it only when none of
them is there already; otherwise the old folder stays where it is. The game logs each move, and lists them in
`data/assets_moved.txt`; once that file is there, the move is done.

What stays where it is, and plays from there:

- **A folder that isn't clearly Chupathingy's.** The move only happens in a data folder Chupathingy has used before
  (it has Chupathingy's `logs` folder from an earlier start, or it is Chupathingy's own folder, such as
  `~/Library/Application Support/ChupathingyCE` on a Mac) whose `maps/ui.map` is an Xbox map. A folder that only
  OpenCE has used is left as it is for good, and `data/assets_moved.txt` says so.
- **A Halo PC or Custom Edition install.** A folder with `haloce.exe`, `halo.exe`, `Strings.dll` or a `controls`
  folder is never moved, whatever else is in it.
- **Where no link can be made.** On a file system without links, on Android's shared storage, or on Windows
  without the right to make links (Developer Mode), nothing moves. On Windows a folder that is a link or a junction
  stays where it is.
- **A link that leads nowhere.** It stays, and is read again if its target comes back.
- `maps_ark` (Project Ark).

The old folders still play for now: a map you copy into `maps_ce` by an older guide is found.

**A data folder OpenCE uses too.** The move never touches OpenCE's files. If the data folder has OpenCE's
`custom_maps` or `mcc_maps` folder, or the `debug.txt` log OpenCE writes there, `maps` and `bink` stay where they are,
and the game keeps reading them there. Only Chupathingy's own folders (`maps_ce`, `maps_md` and the rest) move. The log
says so in one line.

**A source checkout.** A data folder named `assets` with a `.git` folder beside it is never moved.

**A dedicated server** never moves its data folder, which several servers and older versions may share. It reads
the old folders where they are, and the new ones too.

The move is the only thing that makes these folders, besides **MAKE THE FOLDERS** and an import or download that
saves into one. Starting the game with no maps leaves the data folder as it was.

The consoles keep their own folders: `maps`, `maps_ce` and the rest, as before.

## Halo 2 and Halo 3 files

Halo 2 (Beta) and Halo 3 (Beta) have a Play pick for each set of files, and
each pick has its own folder in the data folder, beside `assets_halo`:

| Pick | Folder | What goes in it |
| --- | --- | --- |
| Halo 2 (MCC) | `maps_halo2_mcc` | the files of MCC's `halo2/h2_maps_win64_dx11` folder: `shared.map`, `textures.dat`, the sound banks and the maps |
| Halo 2 (Xbox) | `maps_halo2_xbox` | the files of the Halo 2 Xbox disc's `maps` folder, with `shared.map` and `mainmenu.map`, and the map packs' maps from your Xbox's hard drive |
| Halo 3 (MCC) | `maps_halo3_mcc` | the files of MCC's `halo3/maps` folder, with its `info` folder |
| Halo 3 (Xbox 360) | `maps_halo3_xbox360` | the files of the Halo 3 Xbox 360 disc's `maps` folder, with `shared.map` and `mainmenu.map` |

Halo is unchanged: its maps stay in `assets_halo/maps` and its other folders in `assets_halo`.

The Xbox's last download of Tombstone is named `highplains2.map`. Name it
`highplains.map` in `maps_halo2_xbox`. The older `highplains.map` of 2007
plays differently from MCC's, so Xbox and MCC players can't share a game on it.

- **From your disc image.** On the setup screen's MAPS page, ADD MAPS FROM A
  FILE takes a Halo 2 Xbox or Halo 3 Xbox 360 disc image (`.iso`, a whole
  disc's or its game partition's) as well as Halo's. The game is told by the
  image's `maps` folder, and that folder is copied whole, with the folders
  in it (Halo 3's `info`, `images` and `fonts`), into `maps_halo2_xbox` or
  `maps_halo3_xbox360`. The image is read where it is. A folder that already
  has files is left as it is: move them aside first. Halo 3's maps are about
  6 GB, and the copy needs that much free space. The pick shows Ready when
  it's done.

- **A `maps` folder inside works too.** Copy the disc's or MCC's `maps`
  folder whole into the pick's folder (`maps_halo3_xbox360/maps/shared.map`)
  and it's found.
- **So does a whole disc, one folder down.** A disc extracted to a folder of
  its own name, put inside the pick's folder, is found too:
  `maps_halo3_xbox360/Halo 3/maps/shared.map`, with `default.xex` beside
  `maps`. Only one folder down, and only the one holding that game's files.
- **What isn't found, the row says.** A pick's folder that holds an `.iso`
  (add it with ADD MAPS FROM A FILE instead), a Games on Demand package
  (its `00007000` folder or `Data0000` files: unpack it first), MCC's files,
  or a `shared.map` with none of Halo 3's levels is passed over, and the
  pick's help line in PLAY says what was found there.
- **Inside `assets_halo` works too.** The game also looks for the same
  folders in `assets_halo` (`assets_halo/maps_halo2_xbox`), and for
  `assets_halo/halo2` or `assets_halo/halo3`.
- **Each pick plays its own files.** A folder counts when its `shared.map`
  is that game's. A Halo 3 folder also needs one of Halo 3's own levels,
  such as `guardian.map`. A folder that holds the other set (MCC's files in
  `maps_halo2_xbox`) is passed over, and the log says so.
- **MCC on Steam.** With Halo 2 or Halo 3 installed in MCC, the MCC picks
  read its files where they are, and nothing is copied. The Xbox and Xbox
  360 picks never read MCC's install.
- **Older folders.** A `maps_halo2` or `maps_halo3` folder from before is
  moved at start into the folder for its set (MCC, Xbox or Xbox 360), told
  by its `shared.map`, and a link is left at its old name. The same goes for
  `halo2`, `halo3`, `maps_halo2` and `maps_halo3` inside `assets_halo`. A
  folder isn't moved when its new folder is already there (both are read),
  when it's a link, where no link can be made, or on a dedicated server.

### What they need of Halo's maps

Both games need one file of Halo's: `bloodgulch.map`. Its effects and
sounds are the kit both games use. The Xbox map in `assets_halo/maps` is
taken first, then Custom Edition's in `assets_halo/ce` (with its `bitmaps.map`, `sounds.map`
and `loc.map` beside it), then MCC's own Halo map.
Nothing else of Halo's is needed. The setup screen opens without Halo's
Xbox maps, and the picks say what they're missing.

Halo 3 doesn't need Halo's `ui.map`. Without it, the game loads another map
as the engine's main menu level, under Halo 3's own menus: the Xbox
`bloodgulch.map`, else one of Halo 3's smaller multiplayer levels. It's
never seen or played.

### GET FROM YOUR MCC

With MCC on Steam, the setup screen's MAPS page has GET HALO CE FROM YOUR
MCC, GET HALO 2 FROM YOUR MCC and GET HALO 3 FROM YOUR MCC. Each gets only
that game's files from your own copy of MCC, through Steam. Only the games
that play here have a row. The row's value says where it is:

| Value | What it means |
| --- | --- |
| a size (About 5.3 GB) | Press to download. We never host these files. |
| Link Steam first | Play, open the Guide, then SETTINGS > STEAM ACCOUNT > LINK. |
| In Steam | Steam gets it: in Steam, MCC > Properties > DLC, tick that game's multiplayer. |
| Not owned | This Steam account doesn't own MCC. Press to open its store page. |
| a percentage | Getting it. Press again to stop. |
| Stopped | Press to go on from where it stopped. |
| Failed | Press to try again. |
| Ready | The files are in. The pick is in PLAY. |

Without the Steam client (a Mac, or Linux without it), steamcmd gets the
files into the data folder's `steam` folder, where the MCC picks find them.

### The picks in PLAY

Each pick's row in PLAY says what it has:

| Row says | What it means |
| --- | --- |
| Not installed | No files for this pick. Its help line names the folder: "Put the Xbox 360 maps folder's files in maps_halo3_xbox360, beside assets_halo. Or add your disc image in MAPS." When the folder is there but its files aren't the pick's, it says what it found: "Looked in maps_halo3_xbox360: none of Halo 3's own levels. It needs the Xbox 360 maps folder's files." |
| bloodgulch.map needed | The files are here, but not Halo's `bloodgulch.map` (the Xbox's, Custom Edition's or MCC's): "Halo 2 needs Halo's bloodgulch.map: from your Xbox maps in assets_halo/maps, or Custom Edition's, or MCC's." |
| Ready | It plays. A help line may say what the files lack, below. |

What a pick's help line can say about its own files (after what it needs
of Halo's, when it needs something):

- **Missing mainmenu.map: Halo 3 uses its basic menu.** The game's own menus
  come from `mainmenu.map`. MCC's Halo 3 has none, so it always gets our
  basic menus.
- **Missing textures.dat: levels draw without their textures.** MCC's Halo 2
  keeps its levels' textures in `textures.dat`. The Xbox maps carry their own.
- **Missing info folder: the map list is read from the map files.** Halo 3's
  `info` folder has its maps' names and pictures for the menus.

If you start a pick whose files aren't here (`--mode halo3_xbox360`, or a
saved `launcher.mode`), the setup screen opens and says where it looked.
It never starts Halo in its place.

`--mode halo2_mcc`, `halo2_xbox`, `halo3_mcc` and `halo3_xbox360` start one
pick. A bare `--mode halo2` or `halo3` plays the set in the data folder,
MCC's first. A dedicated server picks a set with `HALO_FILES_SET=mcc`,
`xbox` or `xbox360`.

### Online

Each game in the game list shows the files its host plays: MCC, Xbox or 360.
You join hosts with the same files. If you have the host's set too, joining
starts the game again in that pick. If not, the row says Can't join, and
which pick plays it.

### Halo 2 and Halo 3 maps in Halo's folders

Halo 2 or Halo 3 maps put in one of Halo's folders (`assets_halo/h3`, say)
aren't counted as broken Halo maps. The MAPS page shows them in amber ("25
Halo 3 maps"), each map says "Halo 3 map: play it in Halo 3 (Beta)", and
CHECK MY MAPS says the same and which folder they go in. A `maps_halo2` or
`maps_halo3` folder shows as HALO 2 MAPS or HALO 3 MAPS, and its maps count
as good.

## Importing at first start

The first-start screen takes your Xbox disc image. It also accepts your Halo PC retail CD image (`.iso`), which fills
`assets_halo/pc`, and the Halo Custom Edition installer (`halocesetup_en_1.00.exe`),
which fills `assets_halo/ce` (not on Android yet, where **Import maps, SPV3, Lua** takes
loose `.map` files or a `.zip` of them).

The first-start screen has four choices:

- **COPY FROM MY XBOX DISC IMAGE** fills `assets_halo/maps` from your disc image.
- **MAKE THE FOLDERS, I'LL ADD THE FILES** makes empty `assets_halo/maps`, `assets_halo/ce`, `assets_halo/pc` and
  `assets_halo/md` folders, each with a `What goes here.txt`, and you copy the files in yourself.
- **ADD HALO PC OR CUSTOM EDITION TOO** takes the Halo PC CD image or the Custom Edition installer.
- **I ALREADY HAVE A MAPS FOLDER** lets you pick a maps folder you already have somewhere else.

Making the folders also makes `assets_halo/cex` (Halo CE+ Xbox), `assets_halo/spv3` (SPV3), `assets_halo/mcc`
(Halo MCC custom maps) and `assets_halo/os` (OpenSauce maps), each with a short `README.txt` that says what goes
there. It never replaces a `README.txt` that is already there, and it doesn't make `assets_halo/cex` next to
`maps_ceplus` or `maps_ce+`, or `assets_halo/mcc` next to `mcc_maps`.

The folders it makes, and what goes in each, are below.

## The setup screen

On Windows, Mac and Linux the first-start screen is part of a setup screen that runs before the game.
It opens by itself when your Xbox maps are missing. To open it any other time:

- hold **Shift** (or **Back**/**View** on a controller) while the game starts,
- pick **ADVANCED SETUP** in the game's settings (**SETUP** in the Xbox menus), or
- start the game with `--setup`.

In Steam Deck Game Mode it only opens when you ask for it.

It has five sections: **PLAY**, **MAPS**, **SETTINGS**, **LOGS & HELP** and **ABOUT**.

**PLAY** lists the ways you can play, each with its state (Ready, or which maps it still needs):

- Halo.
- Each map pack that has its own menus (an `assets_halo/<pack>` folder with its `ui.map`, such as Halo CE+ Xbox in
  `assets_halo/cex`).
- SPV3, and OpenSauce mods with their own menus, on the 64-bit desktop builds.
- Stubbs the Zombie (Beta), if you put your own Stubbs Xbox maps in `assets_stubbs/maps`.
- Shadowrun, if you add your own Shadowrun maps.
- Halo 2 and Halo 3, from their Xbox (Xbox 360) files or MCC's, on the 64-bit Windows, Mac and Linux builds
  and the Android app ([below](#halo-2-and-halo-3-files)).

Once you have more than one, the game asks once whether to pick each time or always play the one you have.
**START WITH** changes that later (ASK EACH TIME, or one of them), and X (**MAKE DEFAULT**) makes the selected one the
default. `--play` starts the default without asking, and `--mode cex` (or `--mode vanilla`) starts that one.

**MAPS** lists every kind of map you have, with its state: Ready, how many maps, or what's missing. Pick one to open
its folder (**OPEN FOLDER**), check its maps (**CHECK MY MAPS**), or add maps from a disc image or installer. Below
the list are **ADD MAPS FROM A FILE**, **ADD SPV3** (64-bit desktop builds), **ADD SHADOWRUN MAPS**, **MAKE THE
FOLDERS** and **OPEN GAME FOLDER**. While older map folders are still in the data folder, **MOVE TO THE NEW FOLDERS**
is there too. You can also drop a disc image on the window.

**SETTINGS** has the settings you may want before the game starts, such as the renderer and the update channel.

**LOGS & HELP** has **SEND MY LOGS**, **OPEN LOGS FOLDER**, **LAST CRASH** (after a crash), **COPY VERSION INFO** and
**GET HELP ON DISCORD**. SEND MY LOGS sends your logs to dump.chupathingy.org. It asks each time whether to send
your settings (`config.toml`) too. Your computer's account name and network addresses are taken out first. You get
a short code to paste in Discord with your report.

`launcher.show_at_start = "always"` in `config.toml` opens it every time. `launcher.hold_to_open = false` turns the held key off.

## Halo PC maps

Every Chupathingy build also plays Halo PC multiplayer maps: Windows, Mac,
Linux, FreeBSD, Android and the dedicated server. The original Xbox test builds play Custom Edition maps too,
and their map browser (MAP BROWSER under ONLINE GAMES) downloads them. Each kind has a folder of its own in
`assets_halo`, beside the Xbox maps:

| Folder | What goes in it | Played online as |
| --- | --- | --- |
| `assets_halo/ce` | Halo PC Custom Edition maps, with Custom Edition's `bitmaps.map`, `sounds.map` and `loc.map` | `<name>@ce` |
| `assets_halo/md` | HaloMD maps (below); they read Custom Edition's resource maps from `assets_halo/ce` | `<name>@md` |
| `assets_halo/pc` | the maps of your own Halo PC (retail) disc, with its `bitmaps.map` and `sounds.map` | `<name>@pc` |

Where the data folder is (the one that holds `assets_halo`):

| Platform | The data folder |
| --- | --- |
| Mac | `~/Library/Application Support/ChupathingyCE/` |
| Linux | next to the `chupathingy` program; for the AppImage, `~/.local/share/chupathingyce/` |
| Windows | next to `chupathingy.exe` |
| Android | `/sdcard/Android/data/dev.horrible.chupathingyce/files` |

Copy the `.map` files from your own Halo PC install. On Android, Import
maps (hold the app's icon, or the touch controls' Options in the game)
picks `.map` files or `.zip` archives with Android's own file picker and
puts each in its folder. Include `bitmaps.map`,
`sounds.map` and `loc.map` from Custom Edition in `assets_halo/ce`: every Halo PC
map reads them. Halo PC's own `ui.map` there adds its map names and
pictures. The maps appear in the multiplayer map list after the Xbox maps,
marked [CE], [MD] or [PC]. In ONLINE GAMES, a game on a Halo PC map is
badged, and it can be joined only by players who have that map: the game
says which file is missing and where it goes. The Xbox maps from your disc
image are still needed. Chupathingy doesn't come with any of these files.

**Custom Edition maps on a 64 MB Xbox.** A stock 64 MB Xbox loads a
Custom Edition map's large textures at half size (a 2048x2048 lightmap at a
quarter), so a Halo 2 map's frame fits its texture memory, as the Xbox's own
maps were made to. The HUD and the menus keep theirs. `console.ce_reduce_bitmaps
= false` in the Xbox's `config.toml` loads every texture whole, which can halt a
large map. A console with 128 MB or more always loads them whole.

**HD HUDs on Custom Edition maps.** Custom Edition maps can draw their HUD in
high resolution. For the HD HUD on every map that uses Custom Edition's shared
HUD, use the `bitmaps.map`, `sounds.map` and `loc.map` from Aerocatia's
[halopc-restored](https://github.com/Aerocatia/halopc-restored/releases/tag/r220)
release r220 (the "custom edition full shared" package) in `assets_halo/ce` instead of
the stock ones; keep a copy of yours. Maps with their own HUD use theirs.
HUD meters made in the Xbox's channel order, such as halopc-restored's Xbox
order meters or a custom HUD whose meters are flagged "use Xbox shading", draw
that way. A weapon HUD element placed from its own anchor (MCC's field, which
Chimera reads too), such as halopc-restored's sniper scope ticks and range
numbers, is drawn from it: a corner or the middle of the screen.

**Playing with OpenCE players.** OpenCE plays Custom Edition maps from
a `custom_maps` folder. A game on a Custom Edition map is named the same way
for both, so their players with the map join our games and we join theirs.
HaloMD and Halo PC retail games are Chupathingy's only: a player on
OpenCE is told the map is missing. Between Chupathingy players,
the map's identity (its name and a hash of its file) is checked, so a
player with a different file of the same name is told so.

**Compressed maps.** On Windows, Mac, Linux and the dedicated server, a map
compressed with Chimera's `chimera-compress` plays like any other: put it in
its folder as it is. The first time the game needs it, it unpacks a copy
into the save folder's cache (`z/cache_compressed_<name>_....map`) and
plays that copy from then on. A new version of the map gets a new copy, and
the old one is deleted. Online, the map counts as the uncompressed file, so
players with either file play together. Downloaded maps that come
compressed are unpacked before they go in `assets_halo/ce`. Android and the
consoles don't read compressed maps yet.

**Downloading a missing map.** When a game you join is on a Custom Edition
map you don't have, the game offers to download it from the community map
repositories (the public map repositories Halo PC players have used for
years, as Chimera downloads from them: maps.halonet.net, then its mirrors
maps2 and maps1, over HTTPS): "Download <name>.map from the community map
repository?", with YES, NO and a DON'T ASK AGAIN FOR MAPS box. HaloNet's locator only
finds files whose names are all lowercase, so when it doesn't have the map
the game also asks for `maps/<name>.zip` by each spelling HaloNet's own
listing has (`BattleCraft.zip` for a host playing `battlecraft`). The
download shows its progress and can be cancelled. Every download is written
into `assets_halo/quarantine` (beside `assets_halo/ce`) and stays there until it passes.
Before the map goes in `assets_halo/ce`, the game checks it: the quick checks a map
from a host gets (its tag data's offsets and tables), and no more than 1 GB, downloaded and unpacked; only `<name>.map`
taken from the archive, never a path from it; its size and CRC-32 as the
archive states them; a Custom Edition multiplayer map whose header names the
map asked for; and the host's version of it (the checksum in its header,
which the host advertises with its game). It never replaces a file that is
there. Then the game joins, and the map's own checks run as for any map. A
downloaded map is listed in `assets_halo/ce/downloaded_maps.txt`: its scripts are
held to a downloaded map's tighter rules. `network.map_downloads` in
`config.toml` (MAP DOWNLOADS in SETTINGS > NETWORK SETUP) says `"ask"` (the
default), `"always"` or `"never"`. `"never"` means no map is ever
downloaded, but the game still fetches Chupathingy maps' small signed index
for its blacklist (below) and checks your maps against it. Desktop and Android builds download maps;
the dedicated server doesn't. HaloMD and Halo PC retail maps aren't
downloaded, and neither are Halo PC's own maps and files (Blood Gulch, Putput,
the campaign's levels, `ui`, `bitmaps` and the rest, also under a hashed
name), though the repositories have copies: they're Microsoft's and
Gearbox's, so the game asks you to copy them from your own Halo PC or Custom
Edition install instead ("Install this map yourself").

**Chupathingy maps.** If the community repositories don't have the map (or
not the host's version of it), the game asks Chupathingy maps
(maps.chupathingy.org) next. It's our own map repository, for the maps HaloNet
doesn't have. When its list has the map, the question says so: "Download
<name>.map from HaloNet or Chupathingy maps?", and the download says where
it's coming from. The game downloads from the repository only when its list
of maps and its list of mirrors are signed with its key and not expired. It refetches
them about once an hour and never goes back to an older list. It finds the map
by its name and the host's version, and downloads it from the first working
mirror. The file must have the list's size and SHA-256, or the next mirror is
asked. Then the same checks run as for a map from HaloNet.

When a download fails, the screen says what it failed on in a word or two:
Not found, Blocked (on the blacklist), Doesn't match (another version of the
map, or not the file the signed list names), Damaged (it fails the checks)
or Failed (no answer). The full reason is in `logs/debug.txt`.

**From the host.** Some maps aren't on HaloNet or Chupathingy maps. The game
can get those from the game's host instead, peer to peer, if you allow it.
`network.map_downloads_from_host` in `config.toml` (MAPS FROM HOSTS in
NETWORK SETUP, and in the setup screen's NETWORK tab) is `"ask"` by
default. Left at the default, the first time a map would come from a host
the game says "The map sites don't have <name>.map." and asks "Allow maps
from other players?", with "Maps can come from other players, not from us.
We don't check them. You can change this in Settings." under it. ALLOW
writes `"always"` and downloads the map; DON'T ALLOW writes `"off"`. A `config.toml` that already names `"off"` keeps it.
With `"ask"` written in the file, the game asks each time: "Download
<name>.map from the host?", with this under it:

> This map comes straight from the host, not from us,
> and we haven't checked it.

YES downloads it. DON'T ASK AGAIN with YES switches the setting to
`"always"`, and with NO to `"off"`. `"always"` downloads from the host
without asking. Either way the host comes last: HaloNet first, then
Chupathingy maps, then the host. The host isn't asked when the blacklist
refused the map, when you cancelled, or when `network.map_downloads` is
`"never"`. No map comes from a host until the game has loaded the
blacklist from Chupathingy maps; without it (the site not reached yet, or
`network.maps_url` set to `""`), the game says so and doesn't download.

The game joins the host's game without a player, asks for the map file
alone and downloads it from the host alone, over the host's TCP port 5153.
Before any of it comes, the map's hash is checked against the blacklist.
Each 256 KiB piece is checked against its hash, and the whole file against
the hash the host offered. The file goes into `assets_halo/quarantine` (beside
`assets_halo/ce`), never straight into `assets_halo/ce`; anything a stopped run left there is
deleted when the game starts. Once it's whole, the game runs
quick checks that take a few milliseconds: a sane file name, no larger
than `network.map_downloads_from_host_limit` (512 MB by default, 16 to
768), a Custom Edition multiplayer map's header with the map's own name,
and its tag data's offsets and tables inside the file. It must be the
host's version, and neither of its hashes may be on the blacklist. A file
that fails any of these is deleted, never changed. A file that passes is
moved into `assets_halo/ce` as a downloaded map, and the game joins again. The
game's own checks still read all of it before it's played. The download
shows its progress and B cancels it. Nothing about the host's address goes
in the log. Desktop and Android only; the consoles and the dedicated server
don't download from hosts.

The game logs the map's name, size and hashes after a download from a
host. It doesn't send them to Chupathingy maps yet: the site has no way to
take them from the game. Until it does, its map bot finds the same maps on
the hosts it sees.

**The blacklist.** Chupathingy maps also keeps a list of maps that crash
games or break the engine, by their hashes. A map on it isn't downloaded from
anywhere, HaloNet included ("<name>.map is blocked by Chupathingy maps", and
the reason). If you already have it, Chupathingy won't play it in network
games: you can't join someone else's game on it or host one on it, and the
game tells you why when you pick it. A dedicated server skips it in its
playlist and refuses it for `sv_map`, with the reason in its log. You can
still play it by yourself or in split screen. The game fetches the list when
it starts and about once an hour after that, whatever `network.map_downloads`
says: the list is a public file, and the request carries nothing about you.
With `"never"` (and on the dedicated server) only that list is fetched, not
the mirror list. Switch back to `"ask"` or `"always"` and the mirror list is
fetched the next time the game checks, not an hour later. The game keeps the last list it took in its save folder
and reads it back when it starts, so the blacklist holds before the first
fetch and while the site can't be reached. A kept list that has expired
still blocks its maps until a newer one comes, but nothing is downloaded on
its word. The game never takes a list older than one it has taken, nor a
different one with the same number. If the site can't be reached, the game
writes one line in its log and tries again later (5 minutes, then longer,
up to an hour); you see nothing and nothing waits on it. A dedicated server
waits for the list a few seconds at most as it starts. If Chupathingy maps
ever has to stop all downloads at once, the game takes nothing from it
until it's back. `network.maps_url` in `config.toml` says where the lists
come from. Set it to `""` to turn Chupathingy maps off: nothing is fetched
from it, and no map is blocked. With `network.online` off the game asks it
nothing either, and holds maps to the blacklist it kept last time.

**When the host changes map.** If a game you're in moves on to a Custom
Edition map you don't have (a dedicated server's playlist going to its next
map, say), the game leaves it, offers the map the same way over the main
menu (or downloads it at once, with `"always"`), and then joins the same host
again, in its next lobby or the game in progress. The game's protocol gives a
machine about a minute to load a map before the host drops it, too short for
most downloads, so the player leaves and comes back rather than holding the
game up. If the map isn't downloaded (you say no, cancel it, or it fails),
the main menu says the map is missing, as it does with `"never"`.

**Maps named with a hash.** Hosts on OpenCE name a shared Custom
Edition map `<name>_<8 hex digits>` (a game on `Sneak_af352483`, say), the
digits the start of a hash of the whole map file. Chupathingy plays such a
game from your `<name>.map` (`sneak.map`) when its hash matches, and the
downloader fetches `<name>.map` for it, checking the hash too. If your
`<name>.map` is another version, the download is kept beside it as
`<name>_<digits>.map`.

**Older folders.** Chupathingy 0.6 and 0.7.0b kept Custom Edition maps
in `maps/ce/` and HaloMD maps in `md_maps/`, and OpenCE keeps its Custom
Edition maps in `custom_maps/`. The game still plays the maps in all three.
At its first start it offers to move `assets_halo/maps/ce/` to `assets_halo/ce` and `md_maps/`
to `assets_halo/md` (each folder is moved whole: nothing is copied or deleted, and
a folder that can't be moved stays where it is). `custom_maps/` is OpenCE's
and stays where it is. `game.move_old_map_folders` in `config.toml` says
`"ask"`, `"yes"` or `"no"`; Android moves them without asking. A map file
named `<name>@ce.map` (`@md`, `@pc`), as OpenCE names them, is
found in its folder or in `assets_halo/maps` itself.

**Common mistake:** don't point `assets_halo/maps` itself at a Halo PC maps folder, or copy
Halo PC maps straight into it. The game can't start with Halo PC's `ui.map`
in place of the Xbox one, and Halo PC maps in `assets_halo/maps` itself don't play. Keep
the Xbox maps in `assets_halo/maps` and the Halo PC maps in `assets_halo/ce`, `assets_halo/md` or
`assets_halo/pc`.

On Android, two limits apply. The maps need a fixed 23 MB of the app's
memory, which Android's Java runtime takes on some devices with a very large
Java heap (more than about 700 MB, such as some gaming handhelds). There
the Halo PC maps are not listed, and the log says `cannot reserve Custom
Edition maps' tag cache`. And the phone's texture cache is smaller than a
computer's, so on the heaviest maps (Foundation) some surfaces can show the
wrong textures in their busiest views. See [port/android/README.md](../port/android/README.md).

Where the game keeps its logs, cache and your own fonts: [docs/install.md](install.md#where-your-files-go).

### Map scripts

Some Custom Edition maps carry a Lua script made for Chimera inside the map
(Bigass is one). It runs by default, sandboxed, like your own Chimera
scripts. CHIMERA SCRIPTS (`lua.scripts`) turns them all off. See
[chimera-lua.md](chimera-lua.md).

## HaloMD maps

Chupathingy also plays HaloMD's multiplayer maps (the Mac Halo community's
maps, made for Halo PC 1.0), in every build. Bring your own: download
the maps you want from HaloMD's mod list, and put their `.map` files in
`assets_halo/md`, beside the Xbox maps.

They need Custom Edition's `bitmaps.map`, `sounds.map` and `loc.map` in
`assets_halo/ce` too: a HaloMD map keeps Halo's own textures and sounds in those
shared files, and the game reads them from Custom Edition's copies.

HaloMD maps were made for Halo PC's own `bitmaps.map` and `sounds.map`,
which hold more than Custom Edition's (the campaign's textures and sounds,
which many HaloMD maps use). Copy those two files from your Halo PC (retail)
install into `assets_halo/pc`, and the game reads each map's stock textures and
sounds from them, as Halo PC did. Without them, those textures are stand-ins
and those sounds are silent, and the game says on screen which file to add.
Chupathingy never ships or downloads these files: they are yours.

The maps appear in the multiplayer map list after the Halo PC maps, marked
[MD], with their names from HaloMD's list. Online, a HaloMD map is played as
`<name>@md` (`bgplus_5@md`), badged HALOMD in ONLINE GAMES, and joined only by
players who have the same map file.

HaloMD's plug-ins aren't part of Chupathingy. A few maps were made for one:
the visible-object and bigger-BSP limits they raised are already raised here,
and the widescreen view is the game's own, but the maps made for gameplay
plug-ins (3rd Person, Rocket Surfing, Spartan) play without them, as plain
Halo.

## Xbox map packs

Chupathingy also plays community packs of Xbox maps, such as Halo CE+ X
(Original Xbox) by VKMT, on every build, the original Xbox's too. Such a pack
is a set of Xbox-format maps, usually saved under the Xbox's own maps' file
names (CE+'s Abyss is its `bloodgulch.map`), so each pack gets a folder of
its own in `assets_halo`, named for the pack, and its maps never replace or get
confused with the retail ones:

| Folder | Pack | Played online as |
| --- | --- | --- |
| `assets_halo/cex` (also `assets_halo/ceplus`, and the older `maps_ce+`) | Halo CE+ Xbox | `<name>@cex` (`bloodgulch@cex`) |
| `assets_halo/<name>` | any other pack | `<file>@<name>` |

To install a pack, copy the contents of the pack's `maps` folder, its
`maplist.txt` included, into its folder: for Halo CE+ Xbox, into `assets_halo/cex`. Leave
your retail maps in `assets_halo/maps`. On Android, pick the pack's `.zip` (or its map files
and `maplist.txt` together) in **Import maps, SPV3, Lua**: a pack the game
knows goes in its own folder (`assets_halo/cex`), and another pack's maps
go in a folder named for its `.zip` when it has a `maplist.txt`, not over
your retail maps. Chupathingy doesn't host or ship pack files: get
the pack from its release page. A pack isn't its folder's name: a map the
library knows is its pack's in any pack folder, so players whose folders
are called differently still play together.

The pack's maps appear in the multiplayer map lists after the others, marked
with the pack's tag ([CE+X]) and named by the library of known packs
([port/assets/maps](../port/assets/maps/README.md)), by the pack's `maplist.txt`, or by their file names.
Online they show as "Abyss" with a CE+X badge, and a player joins only with
the same version of the pack's map: one without it is told which pack and
folder it needs ("This game uses Halo CE+ Xbox's Abyss (bloodgulch.map in
assets_halo/cex)"). OpenCE and older Chupathingy builds can't join these games.

Some packs' maps were built by another build of the Xbox's tools than the
retail maps (Halo 1: NHE's say 01.10.12.2300). They play online all the same,
since every player must have the same file. A game on one is played only
between Chupathingy players: an OpenCE player who joins is let go, and the
others are told why.

The pack's own `ui.map` isn't used: the game's menus stay the game's. To play
with the pack's own menus instead, pick it in the setup screen's PLAY section
(or set `launcher.mode = "cex"` in `config.toml`). On a build without the setup
screen, set `game.pack_menus = "cex"` and restart. With the pack's menus, the game plays the pack's
own movies too: put them in a `bink` folder beside its `ui.map`
(`assets_halo/cex/bink/intro.bik`, `credits.bik`, `attract1.bik` and so on).

For each movie, the game looks in this order and plays the first it finds:

1. The pack's `bink` folder, the movie in your language (`intro_de.bik`).
2. The pack's `bink` folder, the movie without a language (`intro.bik`).
3. The game's own `bink` folder, as without a pack.

So a pack can bring only the movies it changes and use the game's for the
rest. A movie that's in none of them is skipped. SPV3 works the same way, from
`assets_halo/spv3/bink` ([docs/spv3.md](spv3.md)). A pack folder
needs a name of 1 to 8 letters and digits, other than `ce`, `md`, `pc`, `de`,
`fr`, `es` and `it`.

## MCC maps

Halo 1 MCC custom maps go in `assets_halo/mcc`: a map's `.map` file, or a Steam Workshop
item's whole folder. The details are on
[docs/mcc_maps.md](mcc_maps.md), and the Workshop is on [docs/mcc.md](mcc.md).

## SPV3

SPV3's maps go in `assets_halo/spv3`. It has its
own page: [docs/spv3.md](spv3.md).

## OpenSauce maps

Maps built with OpenSauce (`.yelo` files, and `.map` files built with its
tools) go in `assets_halo/os`. They play with the bitmaps.map,
sounds.map and loc.map in `assets_halo/ce`. It's early, on the 64-bit desktop
builds and the 64-bit Android app (its Import maps, SPV3, Lua puts them there):

- campaigns show in Load Level with the Custom Edition maps, and play
  alone or over system link; they aren't listed online yet;
- a multiplayer map that asks for OpenSauce's memory upgrades plays alone
  and over system link. Online, a dedicated server hosts it with
  `opensauce_maps` on ([server settings](../server/docs/settings.md)),
  for Chupathingy players with the server's copy of that map only: a
  player without Chupathingy is told "This map needs Chupathingy", and a
  player with another copy "You need <map> (this exact version)";
- a map named like one in `assets_halo/ce` is played from `assets_halo/ce`;
- a map that asks for OpenSauce's mod data files (its own bitmaps, sounds
  and loc files) plays with the ones in `assets_halo/ce` when everything it uses is
  in them, as maps whose files are a renamed copy of the stock ones are;
  otherwise it's refused with "This map needs its <set> data files." The
  game doesn't read a set's own files yet;
- a map that asks for OpenSauce's protection or game state upgrades is
  refused, and the log says why;
- a mod with its own menus (its `ui.yelo`) goes in its own folder,
  `assets_halo/<name>`, with its maps and resource maps, and shows in
  the setup screen's PLAY list, like a map pack. Its menus' scripts may do no more than any map's;
- an `initc.txt` in `assets_halo/os` (or in a mod's own folder, when you play
  that mod) runs at startup right after `init.txt`, the way OpenSauce runs it.
  It's your own file, like `init.txt`: no download or import ever writes one.

SPV3 goes in `assets_halo/spv3` (above). Bring your own copies, and report what
breaks with your debug.txt.
