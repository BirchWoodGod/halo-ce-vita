# MCC Workshop

Chupathingy can play Halo CE, Halo 2 and Halo 3 maps from the Steam Workshop of
Halo: The Master Chief Collection (MCC). You need to own MCC on Steam. The
files come from your own Steam account and stay in your own folders. The
game reads them where they are and never copies them.

Open the Delta Guide and go to **Workshop**.

The list is Steam's own public Workshop list of MCC's items for the game
you're playing: Halo CE, or Halo 2 or Halo 3 multiplayer. It works before
anything is set up. The **GAME** row switches between them. Halo 2
Anniversary multiplayer, ODST and MCC's other games never show.

An author who doesn't want an item played outside MCC can ask in the issue tracker to put its Workshop id on the map blacklist: it then never shows, can't be downloaded, and copies already downloaded don't load.

## Setting up

The game downloads Workshop items itself, straight from Steam, on Windows,
Mac, Linux and the Android app. It needs no Steam client and no steamcmd.

1. **Link Steam.** While Steam isn't linked, a **STEAM** row (NOT LINKED)
   sits at the top of the list. Pick it, or press **GET** on an item, or
   choose **STEAM ACCOUNT** in the Guide's **Settings**. A QR code shows.
   Open the Steam app on your phone, go to **Steam Guard**, scan it and
   approve. The code's link shows under it: **COPY LINK** puts it on the
   clipboard, so you can open it on a phone that can't scan.
   No way to scan? **SIGN IN WITH PASSWORD** takes your account name and
   password, then the code from the Steam app's Steam Guard or the one
   Steam emails you. The password is encrypted with Steam's own key and
   sent only to Steam. The game doesn't keep it: it keeps the same sign-in
   token as the QR code.
2. **Own MCC.** Your Steam account needs Halo: The Master Chief
   Collection. If it doesn't have it, an item's page says **Needs MCC** and
   offers **STORE**.

The game keeps the sign-in in the macOS Keychain (Windows: a file sealed to
your Windows account; Linux: your desktop's keyring, else a private file in
the data folder, which is not encrypted; Android: a file in the app's
private storage, sealed by a key that stays in the Android Keystore, never
in the data folder). Choose **STEAM ACCOUNT** again and
**UNLINK** to forget it: the game also tells Steam to revoke it.

Your running Steam app stays signed in while the game downloads.

**Your own MCC files on Android.** The Workshop tab's **HALO 2 FROM YOUR
MCC**, **HALO 3 FROM YOUR MCC** and **HALO CE FROM YOUR MCC** rows work on
the phone too (the import's **Download from Steam (MCC)** opens them). There
the game first asks Steam whether your account owns the game and shows the
size, then **GET** downloads only the files the game reads: Halo 2's maps
into `maps_halo2_mcc` and its fonts into `h2_fonts`, Halo 3's into
`maps_halo3_mcc`, beside `assets_halo`, and Halo CE's into the game's own
Steam library. See [Halo 2 on Android](halo2.md#on-android).

**On Android.** The phone can't scan its own screen, so the sign-in window
has **OPEN STEAM APP** in place of **COPY LINK**. It opens the code's link
in the Steam app on the same phone. Approve the sign-in there, then switch
back to the game: the window says **Approve in the Steam app, then come
back** while it waits. Or scan the code with the Steam app on another phone
or tablet signed in to the same account, or use **SIGN IN WITH PASSWORD**
(the phone's own keyboard types it). The downloads go in the app's own data folder; there is no
**WORKSHOP FOLDER** setting and no **STEAM'S MCC MAPS**, as the phone has
no Steam library of its own.

Items already downloaded never need the link: after you unlink, with Steam
closed and no internet, they still show as **Installed** and in the map
lists, and they load, host and join as before.

## Getting items

Pick an item and press **GET**. It shows its progress, then **Installed**,
and its maps join the map lists. While it downloads, **STOP** pauses it;
**RESUME** goes on and **DELETE** throws the part away. If it fails,
**RETRY** tries again. An installed item offers **PLAY**, **UPDATE** when
Steam has a newer version, and **REMOVE**. Halo 2 and Halo 3 items have no
**PLAY** yet.

Above the items are rows you step with left and right:

- **GAME**: HALO CE, HALO 2 or HALO 3. It starts on the game you're playing.
- **SEARCH**: type to search Steam's list.
- **SHOW**: ALL, MULTIPLAYER, CAMPAIGN (Halo CE only) or INSTALLED.
- **SORT**: POPULAR, NEW, TOP RATED, UPDATED or A-Z.

The list is Steam's, a page at a time. The **PAGE** row at the end shows
which page you're on. LT and RT (Page Up and Page Down) turn the page from
anywhere.

![Filters and sorts](screenshots/mcc-setup-find.jpg)

**Items Steam already installed.** If you subscribed to items in Steam
itself, they show as Installed too, with **OPEN IN STEAM** in place of
REMOVE: the game never deletes Steam's files. Their maps join the map
lists only with **STEAM'S MCC MAPS** on (`game.workshop_maps`, off by
default). Until then, their page offers that row in place of PLAY.

## Joining a game with a Workshop map

When you join a game whose MCC map you don't have, the game first asks
Steam about the item. Only an MCC Halo CE item is offered, under Steam's
own name for it and its size, never the name the host gives: "Get <name>
from the Steam Workshop?", with **YES**, **ALWAYS** and **NO**. YES
downloads it, then you join again. ALWAYS does the same and stops asking
from then on. Nothing is downloaded unless you say yes. **MAPS WHEN JOINING**
in Settings (`network.workshop_downloads`) is ASK (the default), ALWAYS or
NEVER. Even with ALWAYS, an item over 1 GB asks first
(`network.workshop_downloads_limit_mb`). After the download, an item
whose own files don't say Halo CE is not loaded.

The game's own download refuses an item over 8 GB, a file over 4 GB, and an
item the disk has no room for (`game.workshop_item_limit_mb`,
`game.workshop_file_limit_mb`).

OpenCE players host MCC maps too. Their public listing names the map by its
file alone (`portent`), as it names a Custom Edition map. When you have an
MCC map by that name and no Custom Edition map by it, ONLINE GAMES shows the
game as your MCC map, with the MCC tag and its Workshop picture, and you can
join it. A Halo PC map, or one that can be downloaded, is offered as
always. Otherwise, if you have neither kind, the list can't tell which it
is: it shows no tag and says "Map not installed."
The host's own name for the map then decides. A Custom Edition map you
can't get stops there, before anything loads. For an MCC map, the game
offers its Workshop item, because OpenCE's hosts name the map's folder by
its item id. Either way, the join
checks the host's content fingerprint, as it does on our own hosts.

When Steam can't give you the item, the game says why in plain words and
offers the place that fixes it, your choice: **Not owned** (Halo: The
Master Chief Collection isn't on the Steam account) offers **GET IT**, the
Delta Guide's Workshop page with the store link; **Link Steam first** offers
**LINK STEAM**, the Guide's Steam setting with the code to scan; **BACK**
leaves it. A host whose MCC map isn't a Workshop
item at all is told as that: there is nothing to fetch, you need the same
package in `assets_halo/mcc`.

Maps never come from the host. OpenCE's hosts offer their MCC map package
over the game's connection (their messages 103 and 104, from their network
44 on without a setting); ours never do, and our players never ask for one:
the Workshop is the way. When an OpenCE player who lacks our MCC map asks
our host for the package, the host declines at once ("sharing off" in their
protocol), so they hear it right away instead of waiting on silence; what
they do next is their game's business. Any package answer that reaches one
of our players is dropped unread.

OpenCE players join our MCC games too. Before an OpenCE client loads an MCC
map it checks its own copy against the host's, and asks the host to keep it
in the game while it does (their message 105, an "admission hold"). Our host
answers a hold for its own game's identity alone and keeps the machine, as
it keeps one downloading a Custom Edition map, for up to two minutes (20
seconds without a word from it), then 15 seconds once the client says it's
ready. The game's start doesn't wait for it; the player joins the game in
progress. The check compares two digests in the game settings: the map's
content, and the package's metadata. The metadata digest is SHA-256 over
the text `MCC package metadata 1` and then, sorted by path (lowercase, `/`
separators), `ModInfo.json`, `CampaignInfo.json` when the package has a
campaign, and the one multiplayer map JSON whose `ScenarioFile` is the
level, each as its path, a zero byte, its length (4 bytes, little-endian)
and its bytes. It is all zero for a map outside a package folder, and for a
campaign level, which our host doesn't plan yet.

## Halo 2 and Halo 3 custom maps

Halo 2 and Halo 3 Workshop items are custom maps for those modes. They're
listed in the Workshop tab, and their maps join the modes' map menus.

A custom map is never taken for a stock map. Some reuse a stock map's
header name or scenario path: Coldsnap's header says `snowbound` and its
scenario is `levels\multi\snowbound\snowbound`, and Permafrost's says
`hugetowers`. The game tells maps apart by the map file's package and its
file name, never by those:

- **Package:** a `.map` file in a `maps` folder whose parent has a
  `ModInfo.json` for the title's engine (`Halo2` or `Halo3`), which is a
  Workshop item's layout. Links are followed, so a link in the mode's maps
  folder to an item's map counts as the item's. The game reads the item's
  Workshop id (`HostedModIds.SteamWorkshopId`, else the folder's name),
  its `ModVersion`, and the map's own JSON: the `MultiplayerMaps` entry whose
  `ScenarioFile` names the file. `ScenarioFile` is either a file name
  (`coldsnap`) or a path (`levels/mod_levels/koi_r9_walk/koi_swamp`); both
  come to the same name.
- **Custom:** any map with a package, and any map whose file name isn't one
  of the title's stock maps. A stock map's file name with no package is the
  stock map.

A custom map shows its own name and description (the map JSON's `Title`
and `Description`, in your language where the JSON has it, else
`Neutral`, else the item's title). It never gets a stock map's name, menu
pictures, title-table entry or map fixes. A map listed in its item's
`MultiplayerMaps` is a multiplayer map wherever its scenario sits.

### Playing a Halo 2 Workshop map in place

A Halo 2 Workshop map plays straight from its item folder in your Steam
library (`steamapps/workshop/content/976730/<id>/`, the game's own library
included). Nothing is copied. Its level is named `<file>@<item id>`, for
example `megacoag@3115799164`. A long file name is cut short to fit 31
letters, and the item's one map that the name starts is the one played.
The `.map` file can be anywhere up to three folders deep in the item
(`maps`, `Maps`, `halo2`, ...).

A Workshop map plays on Halo 2's MCC files. Its shared files come from the
files the item has, not from `ModInfo.json`:

- **The item ships `shared.map`** (its own changed one, or a stock copy):
  that folder is used for `shared.map`, `textures.dat`, `mainmenu.map` and
  the sounds, but only for that item's own maps. The game looks in
  `halo2/h2_maps_win64_dx11/`, then `h2_maps_win64_dx11/`, then `maps/`.
  Any file the item doesn't ship comes from MCC's folder.
- **The item ships `textures.dat` only:** that `textures.dat`, with MCC's
  for the rest.
- **Anything else** (most items): MCC's files.

The map file is read as its header says. A map stored whole (its header's
size is the file's size) is read as it is, even when it still carries a
chunk table from the map it was made from. A compressed map is read chunk
by chunk, including chunks whose zlib stream has no end. A map stored
whole may keep its bitmaps inside itself instead of in `textures.dat`. The
game checks where the first bitmaps' pixels are and reads them from there.

These maps are refused with one plain line, before anything is drawn:

- the author asked for the map to stay in MCC (the map blocklist's
  Workshop ids);
- the item isn't installed, has no map of that name, or has two;
- Halo 2's files aren't MCC's;
- the file isn't a Halo 2 MCC map, or its header matches neither layout;
- its tags that live in `shared.map` don't match the `shared.map` it plays
  with (same index, group, handle and name), so it was made for another one;
- its bitmaps aren't in the `textures.dat` it plays with (made for an older
  one);
- its bitmaps are inside a compressed map. These aren't read yet. Halo 2
  XL's larger campaign levels are like this.

A Workshop campaign level plays as the stock level it replaces (its
scripts, co-op and its next level). The next level is the item's own when
the item has one.

### Playing a Halo 3 Workshop map in place

A Halo 3 Workshop map plays from its item folder the same way, named
`<file>@<item id>` (for example `shrine@3810044919`). Nothing is copied. It
plays on Halo 3's MCC files. Its pages that live in shared files come from:

- **The item ships `shared.map`** (in `halo3/maps/` or `maps/`): that
  `shared.map`, and the item's `campaign.map` when it has one, but only for
  that item's own maps. Any file the item doesn't ship comes from MCC's
  folder. An item's maps never mix its `shared.map` with MCC's.
- **Anything else** (most items): MCC's `shared.map` and `campaign.map`.

Before the level is made, the game reads a sample of up to 64 of the map's
pages in shared files, spread evenly. A compressed page must inflate. A
stored page (codec -1, its two sizes equal) must lie inside its file. In a
`shared.map` whose section table is all zero (an item's own, as Joust
ships), a stored page's offset counts from the end of the file's header.

An item's FMOD sound banks (`.fsb`) aren't read. Its maps play without
their own sounds, and the log says so once per item.

The HUD, medals, Forge lines and sound tags come from the item's own map,
even when MCC has a stock map with the same file name (Joust's `sandbox`).

These maps are refused with one plain line, before anything is drawn:

- the author asked for the map to stay in MCC (the map blocklist's
  Workshop ids);
- the item isn't installed, has no map of that name, or has two;
- Halo 3's files aren't MCC's;
- the file isn't a Halo 3 MCC map;
- the item ships a changed `halo3.dll`, which this game can't use;
- reads of its pages in shared files fail, so it was made for a different
  `shared.map` (older items made before an MCC update are like this);
- its stored pages point into a `shared.map` with sections, which means the
  item expects a `shared.map` it doesn't ship.

### Joining a game on a custom map

A custom map is checked in full before a join. The host sends its Workshop
item, its `ModVersion` and a digest of the whole map: SHA-256 over the text
`MCC custom map 1`, the file's size (8 bytes, little-endian), every byte of
the `.map` file, then the package's metadata digest. The metadata digest is
made the way Halo 1's MCC maps' is (`MCC package metadata 1`, above), over
`ModInfo.json` and the map's own JSON; it is all zeros for a map with no
package. A joining player with another item, another version or another
copy of the map is told which, and doesn't join. So is one whose map of
that name is stock while the host's is custom, or the reverse.

A game on a custom map whose host sends no custom identity (an older
build) is never joined. Games on stock maps from older builds still join.
The layout is in [delta/registry.md](delta/registry.md#project-ark-map-identity).

The host and the joining player each read the whole map once and keep its
digest while the file's size and first and last 64 KB stay the same.

### Joining a game on a Workshop map you don't have

When you join a Halo 2 or Halo 3 game on an MCC Workshop map you don't
have, the game asks Steam about the item first. The item is the one the
host's game names: the Workshop item in its custom map identity, or the
`<item id>` in its level's name (`<file>@<item id>`). Only an MCC item
tagged for the game you're playing is offered, under Steam's own title and
size: "Get <title> from the Steam Workshop?", with **YES**, **ALWAYS** and
**NO**, in Halo 2's own choice dialog or Halo 3's own dialog. It follows
**MAPS WHEN JOINING** (`network.workshop_downloads`) as Halo 1's offer
does: ASK asks, ALWAYS gets it at once (an item over
`network.workshop_downloads_limit_mb` still asks), NEVER says where to get
it instead.

YES downloads the item with the game's own Steam download, into the game's
data folder, and the dialog shows how far it has got. **CANCEL** stops it.
Once the item is in place, the game joins the same game again, by its
invite when you joined by one, else by its address. The full custom map
check above then runs before the join goes ahead, so a copy of another
version than the host's is refused with the version line.

The bytes only ever come from Steam. A host never sends map files, and the
game never asks a host for one.

You get one plain line instead of the question when:

- the item's author asked that it be played only in MCC (the map
  blocklist's opt-out list): the item is never offered;
- your Halo 2 or Halo 3 files aren't MCC's, which Workshop maps play on;
- the game's Steam download isn't signed in (or steamcmd, or the Steam
  client, where one of those does the downloading): sign in in the Delta
  Guide's Workshop first;
- Steam says the item isn't one of the game's, or that it is private or
  removed.

### Dedicated servers and Workshop maps

A dedicated server has no Steam sign-in, so it doesn't download Workshop
items. For now, operators copy each item in by hand:

1. Get the item on a computer with MCC, with Steam or the game's Delta
   Guide Workshop.
2. Copy the item's whole folder, named by its id, to the server's data
   folder as `steam/steamapps/workshop/content/976730/<item id>/` (with
   `paths.steam_downloads` set, that folder in place of `steam/`). Keep the
   folder as it is:
   `ModInfo.json` and the maps where the item has them.
3. Name its map in the playlist by its level name, `<file>@<item id>`, for
   example `megacoag@3115799164 slayer`.

Players who join get the item from Steam themselves, as above. Leave out
an item whose author asked that it stay in MCC: players are never offered
it, so they can't join.

## Where the files are

- Installed by Steam itself: Steam's own Workshop folder,
  `steamapps/workshop/content/976730/<item>` in the Steam library that has
  MCC (listed with STEAM'S MCC MAPS on).
- Downloaded by the game: the `steam` folder inside the game's data folder,
  `steam/steamapps/workshop/content/976730/<item>`, the same layout as
  Steam's. Set `paths.steam_downloads` in `config.toml` (Settings shows it
  as **WORKSHOP FOLDER**) to put it on another drive.
- Your own copies: `assets_halo/mcc`, a map's `.map` file or a Workshop
  item's whole folder. See [mcc_maps.md](mcc_maps.md). A download in
  progress sits in `steam/steamapps/workshop/downloads/976730/<item>` and
  moves into place when every file is checked.

**REMOVE** deletes the game's own copy, never anything in Steam's folders.

## What the game sends

The list and item details come from Steam's public Workshop pages, without
a Steam key or sign-in. Item pictures come from Steam's picture server, only
for the item you look at, and are kept in the cache folder. Nothing about
you is sent with them.

A download talks to Steam only: it signs in with your linked account and
fetches the item from Steam's content servers. Your Steam name is shown in
Settings on this computer and is never sent to Delta, game servers, logs or
crash reports. ONLINE GAMES shows an MCC game's map picture from our site's
copy of it, else from Steam's picture server, before you download the map.
