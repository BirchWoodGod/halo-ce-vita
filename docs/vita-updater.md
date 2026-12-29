# The Vita app's updater

Warthog for the Vita can look for a new version, download it, check it and
start it, without VitaShell. This page has the formats, the steps of a
release, and what happens when something goes wrong.

Code: `port/vita/update/` (the core, no Vita in it), `port/vita/host/vita_update.c`
(the Vita's files, network and screens), `port/vita/host/vita_update_https.c`
(HTTPS). Tools: `tools/vita_update_sign.py`, `tools/vita_update_feed.py`,
`tools/test_vita_update.py`.

## What the player sees

- **Settings > Network Setup > Updates** has four rows:
  - CHECK FOR UPDATES: on or off (`update.auto`). On: one check each time
    Warthog starts.
  - CHANNEL: STABLE, BETA or NIGHTLY (`update.channel`). Stable is the
    default; the other two are for players who ask for them.
  - CHECK NOW: asks the server now.
  - INSTALL UPDATE: shown when a newer version was found. It downloads in the
    background and shows how far it is. The new version starts the next time
    Warthog is opened.
- When a check found an update, the next start asks before the game loads:
  update now, not now, or stop checking. "Update" downloads it with a progress
  bar and restarts into it. "Not now" is remembered for that version: the
  start does not ask again, and the row in the settings still offers it.
- If a new version does not start, Warthog goes back to the one before and
  says so at the next start.

Nothing is downloaded without the player saying so. With no network, a check
ends quietly.

## Settings (config.toml)

| Setting | Default | What |
| --- | --- | --- |
| `update.auto` | `true` | one check at each start |
| `update.channel` | `"stable"` | `"stable"`, `"beta"` or `"nightly"` |
| `update.repository` | `"ChupathingyCE/halo-ce-vita"` | the GitHub repository, owner/name |
| `update.api` | `"https://api.github.com"` | where the release list is asked for |
| `update.downloads` | `""` | where a release's files are; empty: the repository's releases on GitHub |

Only `https://` addresses are taken. A test build (below) also takes `http://`.

**Where the updates come from is a setting, not part of the build.**
`ChupathingyCE/halo-ce-vita` is only the default, a placeholder until the
beta's repository exists. To point an installed app at another repository,
with no rebuild, either:

- edit `ux0:data/warthog-vita/config.toml` on the card:

  ```toml
  [update]
  repository = "owner/name"
  channel = "beta"
  ```

- or put the same in `ux0:data/warthog-vita/env.txt`, which wins over
  config.toml: `HALO_UPDATE_REPOSITORY=owner/name`, `HALO_UPDATE_CHANNEL=beta`
  (and `HALO_UPDATE_API`, `HALO_UPDATE_DOWNLOADS`, `HALO_UPDATE_AUTO`).

To change the default itself, it is one line: `update.repository` in
`port/vita/overrides/port/linux/src/port_config.c`. Whatever the repository,
an update is taken only when its list is signed with the key the app was built
with.

## Channels and tags

There are three channels, steadiest first:

| Channel | Release tag | On GitHub | Who gets it |
| --- | --- | --- | --- |
| stable | `vita-b<build>` | a release | everyone (the default) |
| beta | `vita-b<build>-beta` | a prerelease | players on beta or nightly |
| nightly | `vita-b<build>-nightly` | a prerelease | players on nightly |

A build on stable never takes a beta or a nightly. Beta takes a beta or a
stable release. Nightly takes any. Whichever channel, only a release with a
higher build than the running program is an update, so going back to a
steadier channel waits for its next release that is newer.

The tag says the channel (its ending) and the build (the number after the last
`b`), so the one answer of the release list decides which release is the
update. The list of files says its channel too (`channel`), and a list that
says a less steady channel than the player's is not taken, whatever its tag.

## The feed

The updater reads GitHub's Releases API:

- stable: `GET <api>/repos/<repository>/releases/latest` (GitHub leaves
  prereleases and drafts out)
- beta, nightly: `GET <api>/repos/<repository>/releases?per_page=8`, the
  newest releases of every kind

From the answer it takes, of the releases that are published (not a draft),
have an asset named `warthog-vita-update.json` and are of the player's channel
or a steadier one (a stable one never a prerelease), the one of the highest
build. It reads the release's `tag_name` and that asset's `id`.

Being light on the server:

- One request per check. A check runs once per launch, plus when the player
  presses CHECK NOW.
- The request carries the last answer's `ETag` (`If-None-Match`). GitHub
  answers `304` when nothing changed.
- The list of files and its signature are fetched only when the release's tag
  or the list asset's id is one the card has not seen: two more small requests,
  once per release.
- `403` or `429`: nothing is asked again before the time the server names
  (`Retry-After`, else `X-RateLimit-Reset`, else one hour; never more than a
  day). CHECK NOW waits too.
- No request is tried again in a loop. A failed check waits for the next
  launch.

## A release's assets

The files of a release, as `tools/vita_update_sign.py make` writes them:

| Asset | What |
| --- | --- |
| `warthog-vita-update.json` | the list of the update's files |
| `warthog-vita-update.json.sig` | the list's signature: 128 hex digits and a line feed |
| `warthog-vita-b<build>-eboot.bin` | the program (Halo: Combat Evolved, and the screens every start shows) |
| `warthog-vita-b<build>-halo2.bin`, `-halo3.bin` | the other two games' programs |
| `warthog-vita-b<build>-shaders.pak` | the shipped shader programs |
| (`warthog.vpk`) | for a first install with VitaShell; the updater does not use it |

Files are downloaded from `<downloads>/<tag>/<asset>`.

### The list

```json
{
  "format": "warthog-vita-update 1",
  "app": "WRTV00001",
  "channel": "stable",
  "version": "0.9.3 (build 13)",
  "build": 13,
  "tag": "vita-b13",
  "minimum_updater": 1,
  "files": [
    {"name": "eboot.bin", "asset": "warthog-vita-b13-eboot.bin", "size": 14495091, "sha256": "<64 hex digits>"},
    {"name": "halo2.bin", "asset": "warthog-vita-b13-halo2.bin", "size": 18996185, "sha256": "<64 hex digits>"},
    {"name": "halo3.bin", "asset": "warthog-vita-b13-halo3.bin", "size": 18995759, "sha256": "<64 hex digits>"},
    {"name": "shaders.pak", "asset": "warthog-vita-b13-shaders.pak", "size": 1038248, "sha256": "<64 hex digits>"}
  ]
}
```

- `app`: the title ID the update is for. Another app's list is refused.
- `channel`: `stable`, `beta` or `nightly`, as the release's tag says.
- `build`: the order of versions. An update is a list whose build is higher
  than the running program's (`configure.py --vita-build-number`). **It must be
  the number every program in the list was built with** (`--vita-all-games`
  gives the three the same one); a program that says another number does not
  find itself in the slot, never passes its trial and is put back.
- `version`: what the player is shown.
- `tag`: the release the files are on.
- `minimum_updater`: the lowest updater version that may install this (now
  1, `VITA_UPDATE_UPDATER_VERSION`). A list asking for more tells the player to
  install the VPK.
- `save_format` (may be left out): the format of the saves the version
  writes. See "Saves" below.
- `files`: each file's name in the app, its asset, its size and its SHA-256.
  A name is letters, digits, `.`, `_` and `-`, with no folder. `eboot.bin` must
  be there. The others are the other games' programs (`halo2.bin`,
  `halo3.bin`) and the app's own data files that a program reads by name
  (`shaders.pak`). A data file a list leaves out is read from the installed
  app; a program it leaves out is not started at all (CHOOSE A GAME shows
  that game as not in the app), since the installed one is another version.

Unknown keys are passed over, so a later list can add to this.

### The signature

`warthog-vita-update.json.sig` is the Ed25519 signature of the list's exact
bytes, by the release key. It is checked by the game's own
`port/linux/src/update_signature.c` (Monocypher), with the keys in
`port/vita/include/halo_port_update_keys.h`. This is the game's convention
for a release's `updates.json` and `updates.json.sig`.

Every file is checked against the list's size and SHA-256 (the game's
`content_sha256.c`) after its download, and again when its slot is first
started.

## Keys

- **The release key** is the maintainer's. Its private half is never in a
  repository. Until its public half is in `halo_port_update_keys.h`, that
  header's release key is all zero, and a build with no key never updates
  itself (Updates says so).
- **The test key** in the same header is compiled only with
  `configure.py --vita-update-test`. `port/vita/build.py` refuses that option
  for the release's title ID (`WRTV00001`). A build made without it does not
  contain the test key at all.

### Making the release key (once)

On the maintainer's own PC, outside any repository:

```sh
python3 tools/vita_update_sign.py keygen ~/keys/warthog-vita-release.pem
```

It refuses to write over a key, and refuses a path inside a repository. It
prints the public half as the lines for `halo_port_update_keys.h`. Put them in
place of the zero bytes under "the release key", and commit the header. Keep
the `.pem` private, with a copy somewhere safe: a lost key means the next
update has to be installed with VitaShell.

`python3 tools/vita_update_sign.py public KEY.pem` prints the public half
again.

### Signing a release

1. Build the three programs and the package with the next build number:
   `python3 tools/vita_package.py --build-number 13 --unsafe` (which is
   `configure.py --console-port port/vita --release --vita-all-games
   --vita-unsafe --vita-build-number 13`, `ninja vita` and the VPK check).
   `--unsafe` is what lets the app keep an update in its own folder ("What a
   Vita app can replace of itself", below); a build without it is installed
   and updated with VitaShell alone.
2. Make the assets, from the build's own description of itself
   (`build/vita/package.json`: the title ID, the build number, the version,
   the save format and the files, written when the build is configured, so
   none of them is typed a second time):

   ```sh
   python3 tools/vita_update_sign.py make --key ~/keys/warthog-vita-release.pem \
       --out release-b13 --package build/vita/package.json --channel stable
   ```

   (`tools/vita_package.py --key KEY --out DIR` does steps 1 to 3 in one.)
   It names the tag: `vita-b13`. With `--channel beta` or `--channel nightly`
   the tag is `vita-b13-beta` or `vita-b13-nightly`, and the release is
   published as a prerelease.
3. Check them: `python3 tools/vita_update_sign.py verify --public <the key's 64 hex digits> release-b13`.
4. Create the GitHub release with that tag and upload
   everything in `release-b13`, plus `warthog.vpk`. Upload the list last: an
   app that sees the list expects the files to be there.

A list uploaded again to the same release is fetched again (its asset id
changes).

### Built on GitHub

`.github/workflows/vita.yml` does steps 1 to 3 on GitHub's own Linux runners,
from a clean checkout with the public VitaSDK and no game files:

- on a push of a tag that names a release (`vita-b13`, `vita-b13-beta`,
  `vita-b13-nightly`): the build number and the channel are the tag's;
- by hand, on any branch, with a build number and a channel
  (`gh workflow run vita.yml --ref <branch> -f release_build=13 -f release_channel=beta`).

Its `release-files` job builds the three programs with
`tools/vita_package.py --unsafe --build-number N`, which runs
`tools/vita_vpk_check.py` on the VPK (below), then makes and verifies the
assets, and uploads them with `warthog.vpk` and a list of their SHA-256 sums
as the run's `warthog-vita-release-files` artifact. **It publishes nothing**:
it has read access alone, creates no release and no tag, and step 4 stays a
person's. The files are downloaded from the run and uploaded to the release
by hand.

The key: the job signs with the repository secret **`VITA_UPDATE_KEY`**, the
whole text of the release key's `.pem` file (Settings > Secrets and variables
> Actions > New repository secret; the name exactly so). Only the maintainer
adds it; it is never in the tree, and the job writes it to a file outside the
checkout for the one step that signs and deletes it there. Without the secret
the job makes a key for the run, signs with it, says so in the log and in
`release-files.txt`, and throws the key away: the files are then right in
every way but the signature, which no app accepts. A run on a fork, which has
no secrets, is always that.

`tools/vita_vpk_check.py warthog.vpk` lists every file of a VPK with its size
and SHA-256 and fails unless they are exactly the app's programs
(`eboot.bin`, `halo2.bin`, `halo3.bin`), `sce_sys/param.sfo` and the files the
repository keeps under `port/vita/sce_sys` and `port/vita/app0`: no map, made
level, sound, disc image or system module (`libshacccg.suprx` above all), by
name or by how a file starts. A program must be a homebrew program as VitaSDK
makes one (a self-signed application for the Vita's processor with nothing
encrypted, made with the same rights as `eboot.bin`), and with `--package
build/vita/package.json` it must be, byte for byte, the one the build made. Every build
of the workflow runs it before anything is uploaded.

## On the card

Everything the updater writes is in two folders.

Both are on `ux0:` always. A player's game folder may be on another card
(`uma0:`, `imc0:`: docs/vita-first-start.md, GAME FOLDER); the updater's
files do not follow it, as a program can only be started from the app's own
folder on `ux0:`, and its free-space check is `ux0:`'s. The saves it backs up
stay on `ux0:` too.

The update folder, `ux0:data/warthog-vita/update/` (in the app's data folder;
`warthog-vita-dev` for a dev build):

| Path | What |
| --- | --- |
| `journal.a`, `journal.b` | the journal, written in turn |
| `feed.txt` | the last answer's ETag, the release seen, a wait the server asked for, a declined build |
| `offer.json`, `offer.json.sig` | the newest release's list, as downloaded |
| `boot.log` | the last hand-over's lines (the log is opened by the program handed over to) |

The slot folder, `ux0:app/<title ID>/update/` (in the app's own folder, the
only place the system starts a program from):

| Path | What |
| --- | --- |
| `a/`, `b/` | the two slots: an update's files (the three programs and `shaders.pak`); `<name>.part` while one downloads |

The installed app's own files (the three programs, `shaders.pak`, `sce_sys/`)
are never written. They are read: by name alone, through `app0:`, when an
update's file may be the same as the installed one (below). Neither is anything else: the core builds every path from one
of the two folders, a slot's letter and a name with no folder in it
(`update_path`), and the Vita's file functions refuse any path outside the two
folders a second time (`inside`). The maps, the made levels (`vitamaps`) and
the saves cannot be named.

Deleting both `update` folders puts the app back to what the VPK installed. A
VPK installed with VitaShell replaces the app's folder, the slot folder with
it; the journal then names files that are gone, and the installed program
simply goes on.

## Size, and files that did not change

An update is the three programs and `shaders.pak`: about 53 MB. Before a
download the card's free space is checked against what is still missing and
4 MB more, and a download that stops goes on from where it stopped, file by
file (`Range`); a file already whole in the slot is not asked for again.

A file of the update that the card already has is copied, not downloaded:

- from the other slot (the version that runs, or the one before), when the
  journal says that slot holds a file of that name, size and SHA-256;
- else from the installed app, when its file of that name has that size and,
  read through once, that SHA-256. Nothing is written before that is known:
  the next build's program is often the same size as the installed one, and a
  download's `.part` file must stay for the download to go on from.

The copy is hashed as it is written and kept only if it matches the list's
SHA-256, exactly as a download is; one that does not match is dropped and the
file is downloaded. So a slot always holds every file of its version, checked,
and going back to it needs nothing from anywhere else.

**What this saves today: `shaders.pak` (1 MB), when it did not change.** Each
program has the build number compiled in (it is how a program knows it is the
slot's), so the three programs differ in every release even when their code
did not change, and all three are downloaded. Making an unchanged program's
bytes the same from one build to the next (the build number kept beside the
program, not in it) is the step that would make a Halo 3-only release a
19 MB download; it is not built.

## Saves

The updater never writes, moves or deletes anything under `saves/`, as it
never does under the maps' or the made levels' folders: it has no way to name
them.

One step reads the saves. When a version changes a save format, its build is
made with a higher `configure.py --vita-save-format N` and its list says
`"save_format": N` (`vita_update_sign.py make --save-format N`). Before such
a version is started for the first time, the installed program copies the
whole `saves/` folder to a new folder beside it:

    ux0:data/warthog-vita/saves-backup-YYYYMMDD-b<the build that wrote them>/

- The copy is made before the journal write that makes the new version the
  one that starts.
- It never writes into a folder that exists: a second copy on the same day
  from the same build is `...-2`, up to `-9`.
- The card's free space is checked first (the saves' size and 4 MB).
- Every file is read back and compared with the one it was copied from.
- If the copy cannot be made, the update is not installed. The player is
  told why ("The memory card is full: a copy of your saves needs N MB
  free..."), the old version goes on, and the update can be taken again from
  the Updates rows once there is room.

The migration path: the new version reads and converts `saves/` as it finds
it; the saves as the old version wrote them stay in the backup folder,
untouched by every later version. If the new version is put back, nothing is
restored by itself (the old version may or may not read what the new one
wrote): the notice says where the backup is, and copying its contents over
`saves/` with VitaShell brings the old saves back. A backup folder is the
player's to delete.

`saves/` also holds the maps' cache files, so the copy can be large.

## How a version starts

The installed `eboot.bin` always starts first. Before anything else it reads
the journal (`vita_update_boot`):

1. A slot that is downloaded and checked ("ready"), with a higher build than
   this program: every file is hashed again, and one journal write makes it
   the slot that starts, on trial. This is the swap: nothing is moved or
   written over.
2. The slot that starts, if its build is higher than this program's: its
   `eboot.bin` is started in this program's place (`sceAppMgrLoadExec`).
3. Otherwise this program goes on.

The slot's program reads the same journal, sees it is the one that starts, and
goes on. It reads its own files (`shaders.pak`) from its slot, and starts the
other games' programs from its slot (`halo2.bin`, `halo3.bin`: CHOOSE A
GAME), each of which finds itself in the slot the same way. When a game's
menus ask for a screen of the start again (SWITCH GAME, YOUR GAMES), the
program started is this version's own `eboot.bin`, the slot's: not the
installed one, which would count one more start of a version on trial.

A version on trial is kept once one of its programs has drawn 300 frames
(`vita_update_boot_ok`). The three programs are one version: they are
downloaded, checked, started, kept and put back together. A slot with one
program missing, or one that fails its SHA-256, is never the one that starts.
Each start on trial is counted first. After two starts in a row that never got
that far, the installed program marks the build as bad, goes back to the slot
before (or to itself), and tells the player. A bad build is remembered and not
offered again by itself; CHECK NOW can.

### A crash report for a version that was put back (not built)

The game already has a crash dump service: `HALO_DUMP_URL`, the address the
desktop's `port/linux/src/posix_crash.c` posts a report to when
`crash_reports.upload` allows it. The Vita's build leaves that unit out and
has no uploader. When a version is put back, the installed program knows the
build that failed (`rolled_back_build`), and the failed run's log is still on
the card (`halo-prev.log`, and `stabbed.txt` when the game halted). An opt-in
report would be: on the notice that the version was put back, a second
question ("Send a report about it?"), and on yes one POST of those two files
and the build number to the dump service, over the consoles' HTTPS client
(`console_https_request`, to a host that client pins). That needs the dump
service to take a report from a console (its form, its host among the pinned
ones) and a setting for the choice, so it is a follow-up, not part of this.

The next update goes into the other slot, so the version before stays to go
back to. A VPK installed over the app with a build as high as the slot's
makes the slots unused.

### The journal

Two files, each a full copy of the state with a sequence number and a SHA-256
sum, written in turn. A reader takes the newer one that is whole. A write cut
off by a power loss leaves a file that fails its sum, and the other file is
the state before the step.

State: the slot that starts (and whether it is confirmed, and its trial
starts), the slot to go back to, the slot being filled (and whether it is
ready, and which list it is filled from), a bad build, the build that last
started well, and each slot's build, version and files (name, size, SHA-256).

### What happens when the power or the Wi-Fi goes

| When | What is on the card | What the next start does |
| --- | --- | --- |
| during a check | nothing new, or `feed.txt`/`offer.json` half written | the old program starts; a half-written offer fails its signature and is fetched again |
| during a download | the slot's `.part` file up to the cut | the old program starts; the next download asks for the rest (`Range`), and the whole file is hashed before it counts |
| after the last file, before "ready" is written | the slot's files, journal says "filling" | the old program starts; the next download finds every file there, checks them, writes "ready" |
| "ready" written | a whole, checked slot | the swap, as above |
| during the swap's hashing, before its journal write | as before | the old program starts next time and does the swap again |
| during the copy of the saves (a version with a new save format) | part of a `saves-backup-...` folder; the journal as before | the old program starts next time and makes the copy again, in a folder of the next name; the part copy stays until the player deletes it |
| during the swap's journal write | one journal file torn, the other says "ready" | as the line above |
| after the swap's journal write (the commit) | journal says the slot starts, on trial | the new program starts, counted as a trial start |
| the new program dies before it has drawn 300 frames | trial starts 1, then 2 | started again once; then put back, marked bad |
| during the journal write that puts a version back | one file torn, the other says "on trial, 2 starts" | put back again |
| a slot's file lost or changed in size later | - | the installed program sees it before it hands over, and goes back |
| both journal files lost | the slots' files, no journal | the installed program starts; an update can be taken again |

In every row the app that starts is whole: the installed one, or a slot whose
every file matched its signed list.

## What a Vita app can replace of itself

- A homebrew app runs from `ux0:app/<title ID>/`, which it sees as `app0:`,
  read-only. To write there it uses the card's own name for the folder
  (`ux0:app/<title ID>/...`), which the system allows only to an app whose
  eboot.bin is not made "safe". **Warthog's eboot.bin is made safe today
  (`vita-make-fself -s`). A build that updates itself has to be made with
  `configure.py --vita-unsafe`**; VitaShell then asks before it installs the
  VPK ("this homebrew has extended permissions"). A safe build finds it cannot
  make the slot folder and says "This copy of Warthog cannot update itself.
  Install the new VPK with VitaShell."
- Replacing `eboot.bin` in place has no safe order: the Vita's file system
  has no rename onto an existing file, so there is a moment with no eboot.bin,
  and a power cut then leaves an app that cannot start. So the installed files
  are never replaced. The update is written beside them, in the slot folder,
  and the installed eboot.bin hands over to the slot's with
  `sceAppMgrLoadExec("app0:update/<slot>/eboot.bin")`, the call RetroArch's
  Vita port uses to start its cores from its own folder. The system starts
  programs only from the app's folder: a slot in the data folder is refused
  (Vita3K answers `0x8080201e`, SCE_APPMGR_ERROR_INVALID_SELF_PATH, and so,
  as far as is known, does a Vita).
- `sce_sys` (the bubble's icon, the LiveArea, `param.sfo`) is not updated: the
  system reads it from the installed app, and only a VPK install changes it.
  The version the LiveArea shows stays the installed VPK's.
- Each start through a slot loads two programs (the installed one, then the
  slot's), so it takes one eboot's load time longer. Installing the newest
  VPK now and then brings that back.

**Proven in Vita3K:** the hand-over (`sceAppMgrLoadExec` of
`app0:update/<slot>/eboot.bin`, and back to `app0:eboot.bin`), the slot's own
`shaders.pak` read from its slot, every step in the table above, and the
question, progress and notice screens. With the app of three programs,
installed from its VPK by the emulator's own installer: an update of the
three found and taken, and CHOOSE A GAME then starting Halo 3, Halo 2 and
Halo: Combat Evolved each from the slot's program, a level of each played, in
one sitting; `shaders.pak` copied from the installed app and from the other
slot, and a program the installed app has copied from it (19 MB, not asked of
the server); a download cut in the second program going on from its byte; a
bad hash on `halo3.bin` refusing the update, with nothing of it started at the
next start; a version that never said it started well put back after two
starts, the three programs of the version before running again. The card's
maps, made levels and saves were hashed around each of these: no byte of them
changed but what the games themselves save.
**Only a real Vita can prove:** that an unsafe build may write
`ux0:app/<title ID>/update/` and a safe one may not (Vita3K lets both); that
the system starts the slot's eboot.bin, and the slot's `halo2.bin` and
`halo3.bin` from it (the same call, on the device); that the system reads
`app0:` files of the size of a program while the app runs (the copy of an
unchanged file); how long the second load takes; that `sceIoSyncByFd` puts the journal on the card
before the next step; the real network (the TLS handshake with GitHub's
hosts, their redirects, the download's speed, `Range` from GitHub's file
host).

## Tests

- `python3 -m pytest tools/test_vita_update.py`: the core as 64-bit and
  32-bit programs on a PC, against `tools/vita_update_feed.py` on 127.0.0.1.
  It makes its own key for the run. Every test hashes the card's map, made
  level and save folders and the installed app's files before and after, and
  checks that no path the core handed its port was outside the update folder
  and the slot folder (the installed app's files are asked for by name). The
  tests of an app of three programs: taken and each program started from the
  slot; a program that did not change copied from the installed app and from
  the other slot; a cut in the second program gone on with, the first not
  asked for again; a bad hash on `halo3.bin` refusing the whole update; a
  slot without one of its programs never started; the three going back
  together; the card's room.
- `tools/vita_update_feed.py DIR [PORT]` stands in for the Releases API and
  the downloads, with switches (`DIR/state.json`) to cut a download, change a
  byte, break the signature, answer 403, ignore `Range`, redirect, answer
  chunked, or not answer at all; `"only": "halo3.bin"` keeps a cut or a
  changed byte to the files of that name. It logs every request.
- A Vita test build: `configure.py ... --vita-update-test --vita-build-number N`.
  It takes the test key and `http://` addresses, and env.txt's
  `HALO_UPDATE_API`, `HALO_UPDATE_REPOSITORY`, `HALO_UPDATE_TEST_DIE=<step>[:n]`
  (ends the app at a step: `boot-before-commit`, `boot-after-commit`,
  `download-before-file`, `download-after-file`, `download-before-ready`),
  `HALO_UPDATE_TEST_NO_OK=1`, `HALO_UPDATE_TEST_ANSWER=yes|no|never|later`,
  `HALO_UPDATE_TEST_INSTALL=1`, `HALO_UPDATE_TEST_MANUAL=1` and
  `HALO_UPDATE_TEST_FREE_MB`.
- The tests' own hashes cover `saves/` with the maps and the made levels; the
  saves' copy is checked byte for byte against `saves/`, and every path it
  writes must be inside its own `saves-backup-...` folder.

No test asks github.com.
