# Trying SPV3

SPV3 is a campaign mod for Halo Custom Edition, made by the SPV3 team. You
can play it in Chupathingy 0.9.2a and newer. Some things are still
missing, and we want your bug reports and logs. Co-op is experimental and
off by default.

## What you need

- Chupathingy for Windows, Mac or Linux, the 64-bit build, or the 64-bit
  Android app. SPV3 mode isn't in the console or 32-bit builds.
- Your Xbox maps, set up as usual ([Getting started](play/getting-started.md)).
- Your own copy of SPV3 3.3.0: its release zip, the folder it unpacked to,
  or an SPV3 install.

We don't include any SPV3 files, and the game never downloads them or
sends them to another player: map sharing never offers a file from SPV3's
folder.

## Install it from the setup screen

1. Open the setup screen (hold **Shift**, or **Back** on a controller, while
   Chupathingy starts).
2. Go to **MAPS** and pick **ADD SPV3**.
3. Pick SPV3 3.3.0's release zip. If you unpacked it, pick `manifest.bin`
   in its `data` folder instead.

The game checks that it's SPV3 3.3.0, then copies what it uses into
`assets_halo/spv3` and `lua/spv3`: the maps, `bitmaps.map`, `sounds.map`,
`loc.map`, the three movies, the Lua scripts, and `initc.txt` and
`spv33.xml` for CONTINUE. It never copies or runs an
`.exe` or `.dll`. You need about 12 GB free.

Press **B** to stop it. Pick **ADD SPV3** again and it carries on where it
stopped. Running it again also puts back a file that's missing. If a file
is there but isn't SPV3 3.3.0's, such as one you copied in from another
version, it's kept, and the game asks before replacing it.

If you only have an SPV3 install and no release zip, copy the files by hand
instead.

## SPV3 UPDATES and SPV3 NEWS

With SPV3 installed, **MAPS** shows two more rows under **ADD SPV3**:

- **SPV3 UPDATES** compares your maps, resource maps and movies with the
  list the SPV3 team publishes for their own launcher. Select it to check
  again, or to open the SPV3 team's release page when files have updates.
  It needs the game to be online (`network.online`); it shows **Off** when
  it isn't.
- **SPV3 NEWS** shows the SPV3 team's news line.

The game reads only that list (`news.json`, set by
`network.spv3_news_url`). It never downloads an SPV3 file.

SPV3 3.4 is out, and this game doesn't support it yet: **ADD SPV3** doesn't
take its zips, and its maps haven't been tested here. Stay on SPV3 3.3.0
for now.

## Install it on Android

1. Copy SPV3 3.3.0's release zip to the phone, for example to Downloads.
2. Hold the app's icon and choose **Import maps, SPV3, Lua**, or open the
   touch controls' **Options** in the game and choose it.
3. Pick the zip.

The app checks it and installs SPV3 the same way the setup screen does,
straight from the zip; it isn't copied first. You need about 12 GB free on
the phone, more if the zip is on the phone too. Pick the zip again to carry
on after a stop or to repair. You can delete the zip after.

Start the app again. With SPV3 installed it asks **Halo** or **SPV3** each
time it starts.

## Copy the files by hand

Find your data folder, the one that holds `assets_halo`
([where that is](install.md#where-your-files-go)). Copy these from your SPV3
install into it:

1. Make the folder `assets_halo/spv3`. Copy everything in SPV3's
   `maps` folder into it. That's the `.yelo` files, `ui.yelo`, `bitmaps.map`,
   `sounds.map` and `loc.map`.
2. Make the folders `lua/spv3/scripts/global`. Copy SPV3's
   `chimera/lua/global/init.lua` into it.
3. Make the folder `lua/spv3/modules`. Copy everything in SPV3's `lua`
   folder into it: `CMT`, `class`, `halo_classes` and `JSON.lua`.
4. For SPV3's movies, make the folder `assets_halo/spv3/bink`. Copy `attract.bik`,
   `credits.bik` and `credits_xbox.bik` from your SPV3 install into it.
   `attract.bik` plays when the game starts, and the credits play at the end
   of the campaign. Without them, the game's own intro plays instead. To
   skip the movie at start, set `skip_intro = true` under `[display]` in
   `config.toml`.
5. Copy `initc.txt` and `spv33.xml` from your SPV3 install into
   `assets_halo/spv3`. Without them, CONTINUE on SPV3's menu has no mission to
   resume.

When you're done, it looks like this:

```
assets_halo/
  maps/
  spv3/
    ui.yelo
    spv3a10.yelo
    ...
    bitmaps.map
    sounds.map
    loc.map
    initc.txt
    spv33.xml
    bink/
      attract.bik
      credits.bik
      credits_xbox.bik
lua/
  spv3/
    scripts/
      global/
        init.lua
    modules/
      CMT/
      class/
      halo_classes/
      JSON.lua
```

## Lua scripts

SPV3's HUD, skulls and other extras are Lua scripts. In SPV3 mode they run
on their own from `lua/spv3`; you don't need to turn anything on. They get
the same limits as any script: they read and write only their own `data`
folder and load only their own modules.

Only SPV3's own files run this way: the ones the setup screen installs,
unchanged. A file that's been edited, or an extra `.lua` file dropped into
`lua/spv3`, doesn't run unless CHIMERA SCRIPTS (`lua.scripts`) is on.

SPV3's scripts also read and change the game's memory, for things like its
HUD and skulls. That goes through Twiddlings, which translates the Halo PC
addresses they use into this game's. The `lua.twiddlings` setting (on by
default) controls it: turn it off and every read gives 0 and every write is
refused, so those scripts' extras stop working.

CHIMERA SCRIPTS (`lua.scripts` in `config.toml`, on by default) is for
your own scripts and for scripts that come inside a map. See
[chimera-lua.md](chimera-lua.md).

## Play it

1. Start Chupathingy. With `assets_halo/spv3` in place, it opens the setup screen
   and asks how you want to play. Pick **ASK EACH TIME**.
2. Pick **SPV3**.

You get SPV3's own menus. To play Halo again, hold **Shift** (or **Back** on a
controller) while Chupathingy starts, and pick **VANILLA HALO**.

To skip the question, set **START WITH** to **SPV3** on the same
screen.

SPV3 looks best on the default renderer (Metal on a Mac, Direct3D 12 on
Windows, Vulkan on Linux): it draws SPV3's normal maps, specular maps and
directional lightmaps. OpenGL doesn't draw those. If you never picked a
renderer and your game still draws with OpenGL, SPV3 mode starts on the
default renderer instead, for that run only. If you picked OpenGL on the
**RENDERER** row, SPV3 mode keeps it.

## What works and what doesn't yet

All 22 levels and the menu load. SPV3's Lua scripts run.

What works:

- SPV3's own menus. Pick a level and a difficulty and it starts.
- CONTINUE, as SPV3's launcher sets it up: the mission and difficulty of
  your last profile's saved game (Save and Quit), or the first mission on
  Legendary when there's none. SPV3's `initc.txt` runs at start, after
  `init.txt`.
- Its post-processing, on OpenGL and on bgfx. It costs frame rate. Turn it
  off with `display.opensauce_effects = false`.
- Its skies and lighting change when its scripts ask, as on a30, b30 and
  d40.
- All four grenade types, cluster and anti-matter included.
- Enemies transform as SPV3 says, such as the Flood taking over Marines.
- Seats on characters, such as your allies riding with you on d30 Evolved.
- Its movies, at start and in the credits.

Not working yet:

- On bgfx with Vulkan, Direct3D 11 or Direct3D 12 and MSAA on, the effects
  that need depth don't draw. OpenGL and Metal draw them.
- Co-op is experimental. It is off by default (`network.opensauce_coop`).
  In online co-op, players who join see zero of the third and fourth
  grenade types, and keep the old skies and lighting.
- In online co-op Firefight, players who join don't get the loadout.
- OpenGL doesn't draw SPV3's normal maps, specular maps or directional
  lightmaps, so models and lighting look flatter there. The default
  renderer does (Metal on a Mac, Direct3D 12 on Windows, Vulkan on Linux
  and Android). Pick it on the **RENDERER** row of the display settings.

The full list is in
[#1808](https://github.com/ChupathingyCE/chupathingyce/issues/1808).

## Report a bug

1. Post in #bug-reports on the [Discord](https://discord.gg/chupathingy), or
   in #reportes in Spanish.
2. Put "SPV3" in the title.
3. Send your logs. In the Delta Guide's **SETTINGS**, pick **SEND MY LOGS**.
   It sends `debug.txt` to dump.chupathingy.org and gives you a code. Paste
   the code in your post ([Send your logs](play/fixing-problems.md#send-your-logs)).

Say which level you were on and what you did just before it went wrong.
