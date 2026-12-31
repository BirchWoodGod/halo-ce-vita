# Android

The Android app is the native 64-bit build (`ninja android64_apk`). It
builds the game as native 64-bit code (LP64) for 64-bit ARM Android
(arm64-v8a), as the Linux x86-64, Windows x64 and macOS builds do
(`HALO_64BIT`, `tools/lp64_build.py`). The game and the platform layer are
in `libmain.so`, which calls SDL3 and its renderer directly (bgfx on Vulkan
by default, OpenGL ES 3 as the fallback: refer to "Graphics: OpenGL ES and
Vulkan"). `port/android/native64/android64_main.c` is its entry point
(`SDL_main`). The touch controls (`host/host_touch.c`), the OpenGL ES
helpers (`host/host_gl.c`) and the Vulkan renderer (`host/host_vk*.c`) are
in `port/android/host`.

It plays sound through SDL3 (AAudio). It accepts input from game
controllers, for example a PlayStation 5 DualSense on Bluetooth, and from
the touchscreen (refer to "Controls"). The app needs Android 9 (API 28) or
later. It operates on 64-bit-only devices, for example the Pixel 9 Pro XL.

The Android build uses the platform layer of the Linux build
(`port/linux/src`). Refer to [port/linux/README.md](../linux/README.md).

## Requirements

You do not need the Xbox SDK. You need the tools of the Linux build (Python,
ninja) and these items:

- The Android NDK. `configure.py` looks for it in `ANDROID_NDK_HOME`, then
  in `$ANDROID_HOME/ndk`, `~/Android/Sdk/ndk` and `/opt/android-sdk/ndk`.
  The option `--android-ndk` selects a different NDK.
- CMake, and a JDK 17 or later for Gradle.
- A network connection for the first build. `configure.py` downloads SDL
  3.4.16, glslang and libadrenotools to `build/android/third_party`.
  Gradle downloads the Android Gradle Plugin.

<a id="the-native-64-bit-build"></a>
<a id="the-native-64-bit-build-experimental"></a>

## Build and install the app

1. Go to the root folder of the repository.
2. Enter `python configure.py`.
3. Enter `ninja android64_apk`.
4. Connect the device with adb.
5. Enter `adb install -r port/android/app/build-native64/outputs/apk/debug/app-debug.apk`.

`ninja android64` builds only the native libraries and the assets. The APK
is the Gradle module in `port/android/app`.

The app is `dev.horrible.chupathingyce`, and its name on the device is
Chupathingy. Refer to "App ID, signing and versions". From 0.9.3a a release
has the signed APK itself, `Chupathingy-<version>-Android-arm64.apk`, and the
app's updater installs it (kind `apk` in `updates.json`). Builds before
0.9.3a update from `chupathingyce-android64-release.zip`, the APK in a zip,
which is on the release's `-debug` pre-release from 0.9.3a.

The game does not use fixed addresses. Its Xbox address space (4 GB,
`source/cseries/xbox_address.h`) is reserved wherever the process has room,
aligned to 4 GB (`port/linux/src/xbox_memory.c`). The log shows the address,
for example `Xbox address space at 0x7200000000`. If the reservation fails,
the game shows a message and writes the process's mappings to the log.

The app has the memory window and texture cache of the desktop builds, and
it plays Halo PC maps as they do. Kernels with 16 KB pages (Android 15 and
later) are supported.

Releases and nightlies write a crash report as the Linux build does (refer
to "Crash reports" in [port/linux/README.md](../linux/README.md#crash-reports)),
and Android's own tombstone is still made. A crash report gives addresses in
`libmain.so`. To get the names, enter `llvm-symbolizer --obj=build/android64/symbols/arm64-v8a/libmain.so 0x<offset>`
(the library as linked; the app's copy in `build/android64/jniLibs` is stripped of its debug information, which makes the
APK about 36 MB smaller and the installed app about 115 MB smaller).

## Game data

The game needs the `maps` folder from an Xbox disc image (`.xiso` or
`.iso`) of any version of the game. The app extracts it into `assets_halo/maps`
from the disc image, and the Bink movies that `assets_halo/bink` lacks, which the game
plays. The app keeps the data in
`/sdcard/Android/data/dev.horrible.chupathingyce/files`.

To install the data with the app:

1. Copy the disc image to the phone.
2. Start the app.
3. Push **Choose disc image**. The file picker of the system opens.
4. Select the disc image.
5. Wait while the app extracts the data (approximately 1.8 GB). Then the
   game starts.
6. You can delete the disc image.

If you have the `maps` folder itself (from a console or a computer), push
**Choose maps** instead and pick its `.map` files, or a `.zip` of them.
The app copies them into `assets_halo/maps`; the game starts once `ui.map`
is there. It also starts with only Halo 2's or Halo 3's files and a
`bloodgulch.map` for their kit (MCC's will do): **Play** then lists Halo as
needing its Xbox maps (`LauncherActivity.canStart`, `android64_main.c`'s
`mode_has_files`).

To install the data from a computer:

1. Start the app one time. The app makes its folders.
2. Enter `adb push <folder>/. /sdcard/Android/data/dev.horrible.chupathingyce/files/`.

| Item | Location in `/sdcard/Android/data/dev.horrible.chupathingyce/files` |
| --- | --- |
| Saved games (`z:\` and `u:\`) | `save` |
| Halo PC (Custom Edition) maps, with `bitmaps.map`, `sounds.map` and `loc.map` | `assets_halo/ce` |
| HaloMD maps | `assets_halo/md` |
| Halo PC (retail) maps | `assets_halo/pc` |
| SPV3 (the 64-bit app) | `assets_halo/spv3` and `lua/spv3` |
| Chimera Lua scripts (the 64-bit app) | `chimera/lua/scripts/global`, `chimera/lua/scripts/map`, `chimera/lua/modules` |
| Log | `logs/debug.txt` (`debug.txt` until 0.8.0) |
| Settings | `config.toml` |

To make a copy of the saved games, enter
`adb pull /sdcard/Android/data/dev.horrible.chupathingyce/files/save`.

The app plays Halo PC (Custom Edition, HaloMD and retail) maps as the other
builds do: refer to "Halo PC maps" in
[docs/maps.md](../../docs/maps.md#halo-pc-maps).

To add maps on the device, use **Import maps, SPV3, Lua**: hold the app's
icon and choose it, or, in the game, open the touch controls' Options and
choose it. With a controller, use **IMPORT MAPS** on the Delta Guide's
**SETTINGS > GAME** page instead (a handheld's front end shows no app
shortcuts, and a controller can't reach the touch controls' Options; the
Guide calls `HaloActivity.chooseMapFiles` through
`host_choose_map_files`, `host/host_touch.c`). Android's own file picker opens (no
storage permission is asked for). Pick one or more `.map` files, or `.zip`
archives of them, and the app copies each into its folder by its header
(`port/android/app/src/main/java/com/halo/decomp/MapImporter.java`): a
Custom Edition map (cache version 609), and `bitmaps.map`, `sounds.map` and
`loc.map`, into `assets_halo/ce`; a Halo PC 1.0 map (version 7) into `assets_halo/md`
when it is named as HaloMD's are (`<name>_<number>.map`), else into
`assets_halo/pc`. An Xbox map (version 5) goes into `assets_halo/maps`. A map
replaces a file of the same name in its folder. From a zip, only the
`.map` files are taken, by their names alone (never a folder from the
archive). This is the way in on recent Android versions, where file
managers cannot open the app's folder.

The same picker takes two more kinds of file in the 64-bit app. SPV3's
release zip is installed into `assets_halo/spv3` and `lua/spv3`, read where it
is (refer to "Install it on Android" in [docs/spv3.md](../../docs/spv3.md));
with SPV3 installed, the app asks Halo or SPV3 when it starts. Chimera Lua
scripts (`.lua` files, or a `.zip` of a `chimera\lua` folder) go into
`chimera/lua` (refer to "On Android" in
[docs/chimera-lua.md](../../docs/chimera-lua.md)). They run sandboxed, as on a
computer, while CHIMERA SCRIPTS is on, on the MODS page of the Guide's
SETTINGS.

MCC's Steam Workshop items download on the phone as on a computer: the
Delta Guide's **Workshop** tab lists them, **GET** downloads one straight
from Steam, and a join on a Workshop map you don't have offers it (refer to
[docs/mcc.md](../../docs/mcc.md)). Link Steam once with the sign-in window's
**OPEN STEAM APP** (the Steam app on the same phone approves it), by
scanning its code with the Steam app on another device, or with **SIGN IN
WITH PASSWORD** and Steam Guard's code.
The items go in `steam/steamapps/workshop/content/976730` of the data
folder. The import's **Download from Steam (MCC)** opens the same tab for
the player's own Halo 2, Halo 3 and Halo CE files from MCC: Steam is asked
first whether the account owns each (its depot key) and how much is to
come, and the files go where the import puts them (`maps_halo2_mcc`,
`h2_fonts`, `maps_halo3_mcc`; Halo CE's in MCC's install in
`steam/steamapps/common`), only those the game reads
(`steam_bridge_android_keeps`, `steam_bridge_pipe.c`), with 256 MB of the
storage left free. The sign-in's token is sealed with a key in the Android Keystore
and kept in the app's private storage (`SteamSecret.java`,
`native64/android64_steam_secret.c`), never in the data folder.

Or copy the files from a computer, for example
`adb push <folder>/. /sdcard/Android/data/dev.horrible.chupathingyce/files/assets_halo/ce/`.
The older `maps/ce` and `md_maps` of earlier versions are moved into
`assets_halo/ce` and `assets_halo/md` when the game starts (unless
`game.move_old_map_folders` is `"no"`).
Refer to "Limits".

## Controls

The game reads controllers through the gamepad functions of SDL3. All the
controllers that Android knows operate. The first controller is player 1.
The other controllers are players 2 to 4 (split screen). The buttons agree
with the positions on the Xbox controller:

| DualSense | Xbox | Function in the game |
| --- | --- | --- |
| left stick, right stick | left stick, right stick | move, look |
| R2 | right trigger | fire |
| L2 | left trigger | throw a grenade |
| Cross | A | jump, accept |
| Circle | B | melee, back |
| Square | X | action, reload |
| Triangle | Y | change the weapon |
| L1 | white | flashlight |
| R1 | black | change the grenade |
| L3, R3 | left and right stick clicks | crouch, zoom |
| D-pad | D-pad | |
| Options | start | pause menu |
| Create | back | |

The controller gets the rumble. The back gesture of Android is the B
button. A Bluetooth or USB keyboard operates as on Linux.

The touchscreen operates the menus: tap an item to select it (on a
setting with values, tap its left or right half), tap a button of the key
at the bottom of a screen (for example "B = Back") to push it, and drag to
scroll a list (down or right steps back, up or left steps forward). A drag
stops at the first and the last item, and it does not change a setting's
value. Touches that start in the edge-gesture zones of Android do not tap
or scroll at the sides, and do not scroll at the top and bottom, because the
first swipe from an edge in full screen only shows the system bars.

A tap during a cinematic that can be skipped skips it, as A does. On the
on-screen keyboard, tap a key to press it, "B =BACK" to cancel and
"A =ENTER" to accept the name.

In Online Games, tap a game to select it and tap the selected game to
join it. Drag to scroll the list, tap the left or right half of "PAGE 1 OF
2" to turn the page, and tap a button at the bottom (for example
"Y =CREATE GAME") to push it. Link Profile's buttons take taps too.

### Touch controls

In a game, the app shows touch controls over the picture. They are a
controller for player 1:

| Control | Function in the game |
| --- | --- |
| stick (lower left) | move |
| swipe on the screen away from the buttons | look |
| Fire | right trigger |
| Grenade | left trigger |
| A / Jump, B / Melee, X / Reload, Y / Weapon | A, B, X, Y |
| Crouch, Zoom | left and right stick clicks |
| Light, Gren. type | white, black |
| Pause, Back | start, back |
| Up, Down, Left, Right | D-pad |
| Guide | opens and closes the Delta Guide, as a controller's Guide button |
| Talk | push to talk while held, as a controller's D-pad right; shown only while voice chat is push to talk (`audio.voice_chat`) |

A finger that holds a button can also swipe to look, so you can fire and
aim with one thumb. A short tap reaches the game even when it is shorter
than one frame. Swipes that start in the edge-gesture zones of Android do
not turn the view. The view does not use the mouse settings: the swipe
keeps the aim assist of the controller.

The touch controls show only in a game. In the menus and during
cinematics they hide, and the touchscreen operates the menus as described
above. They also show when a controller is connected: push "Hide" to play
with the controller. A device without a touchscreen (a TV) never shows
them. The setting `input.touch_controls` changes this (refer to
"Settings").

The buttons at the top of the screen:

- "Hide" removes the controls, and the "Options" button with them, until
  you push "Touch".
- "Options" opens these items:
  - "General": the phone's vibration (on by default; it follows the
    vibration setting of the game's profile), aiming with the phone's
    gyroscope (off by default; its motion goes through the same filter as
    a controller's gyro aim, `port/common/input/host/gyro_aim.c`, with the
    default deadzone of 0.75 degrees a second, and turns the view by
    `input.gyro_sensitivity_*` and `input.gyro_invert_*` as a controller's
    does; `input.gyro_aim`, `input.gyro_horizontal_axis` and
    `input.gyro_deadzone` are the controllers' only), "Hide or add
    buttons" (hide a button, add a copy of a button) and "Edit buttons
    size".
  - "Edit buttons layout": drag the controls to new positions, then push
    "Save and exit". "Export" and "Import" write and read a layout file
    with the file picker of the system.
  - "Look sensitivity": the swipe's. The gyroscope has its own
    (`input.gyro_sensitivity_*`).

The app keeps the layout in its own preferences, not in `config.toml`.
Removing the app's data or the app removes the layout.

A controller's gyroscope aims as on the desktop (`input.gyro_aim`, Controls
Setup's GYRO page). SDL reads a controller's gyroscope through Android's
own sensors for input devices, which Android 12 and later have: a
DualSense or DualShock 4 over Bluetooth or USB, with no extra permission.
On Android 9 to 11, or with a controller Android gives no sensors for, the
log says `gyro aim: <controller> has no gyroscope SDL can read`.

## Settings

Most settings are in the game: the menus' Settings, and the Delta Guide's
SETTINGS, whose ALL page lists every setting its other pages don't have
(text, keys and the `debug` settings aside).

When the app has more than Halo to play (SPV3, Halo CE+ Xbox, another map
pack with its own menus, or Stubbs the Zombie), it asks which one at each
start.

The settings are also in `config.toml` in the data folder of the app. To
change them there:

1. Enter `adb pull /sdcard/Android/data/dev.horrible.chupathingyce/files/config.toml`.
2. Change the file.
3. Enter `adb push config.toml /sdcard/Android/data/dev.horrible.chupathingyce/files/`.

At the first start, the game writes the file with the default values. To
get the default values again, delete the file.

The settings are the settings of Linux, without the window, the mouse and
the paths. Refer to [port/linux/README.md](../linux/README.md#settings).
These settings are only for Android:

| Setting | Function |
| --- | --- |
| `input.touch_controls` | The touch controls in a game. `"auto"` (the default for a new install): shown on a touchscreen only while no controller is connected. `"on"`: shown also with a controller connected; a config.toml from an older version keeps it. `"off"`: never shown. The TOUCH CONTROLS row of the settings sets it. A device without a touchscreen never shows them. The menus take taps with each value. |
| `input.raw_hid` | `false` (the default): controllers come through Android. `true`: the game reads USB controllers itself, through SDL's HIDAPI drivers, at the controller's own rate instead of after Android's input system. Android asks each time a controller is plugged in, and the game holds it while it runs. Bluetooth controllers don't change. Read at start. |
| `display.screen_width` | The number of columns of the 480-line picture. `0` (the default): the shape of the display (1068 on a 20:9 phone). `640`: the 4:3 shape of the Xbox. |
| `display.resolution_limit` | The lines the game draws at, scaled up to the display. `"480"` (the default): the game's own. `"720"`, `"900"`, `"1080"` (or any number between): sharper, but more work for the GPU and the battery. `"native"`: the display's own. Never more than the display has. Video Setup's Resolution sets it, and a change applies at once. |
| `display.stats_log` | `false` (the default): `true` writes a line a second to the log with the frame rate, the mode, the map, the renderer and the size of the 3D view, for a bug report or to compare two builds. |
| `display.texture_decode` | Where the compressed (DXT) textures of the maps are unpacked. `"auto"` (the default): by the game on Adreno graphics (Snapdragon), whose driver draws them with dark speckles, and by the driver on other graphics. `"gpu"`: by the driver. `"cpu"`: by the game, as they load (more memory, as on Mali). |

## Internet play

Internet play operates as on Linux, but without Discord. With
`network.copy_to_clipboard` set to `true`, when the game hosts a system link
game, it puts the invite link on the clipboard and shows a notice.

To join a game, do one of these steps:

- Open the link. The app is the handler of `halo://join/...` links, and of
  a party's `halo://party/...` and a player key's `halo://key/...` links, as
  the desktop builds are. If the game does not operate, the app starts it.
  The app writes the link to `files/join_link.txt`, and the game reads it.
- Copy the link and select PASTE LINK in Join Game's Direct Link (or set
  `network.join_from_clipboard` to `"ask"` and go to the game).

On the local network:

- The game uses the address of the Wi-Fi (or of the hotspot of the
  phone), not the address of the mobile data.
- The app holds a Wi-Fi multicast lock while the game operates. Some
  phones otherwise drop the broadcasts that find system link games.

Keep the game in the front during a network game. When the app goes to the
background, Android stops the game. After 15 seconds the other machines
drop it, and when it hosts, its players leave.

## Updates

The app from GitHub Actions can update itself, as on Linux (refer to
"Updates" in [port/linux/README.md](../linux/README.md#updates)). When you
select "Yes":

1. The app downloads the new version.
2. The package installer of Android opens. At the first update, Android asks
   you to let Chupathingy install apps. Allow it.
3. Select "Update". Android replaces the app.
4. Select "Open" to start the new version.

To install over the previous version, each build must have the same
signature. The release workflows sign each build with ChupathingyCE's key.
If you installed a build that has a different signature (for example a
pull request's build from GitHub Actions), remove that build before you
install a new build. Removing the app deletes its data folder: first make a
copy of `assets_halo` and `save/`.

## App ID, signing and versions

### App ID

The app ID is `dev.horrible.chupathingyce`. Release 0.6.2b and the builds
before it were `com.halo.decomp`, the app ID of upstream. Android sees the two as
different apps: the new app does not install over the old app, and it does
not see the data of the old app. To move to the new app:

1. Install the new app, start it one time, and install the game data.
2. Copy the saved games and the settings from the old app:
   `adb pull /sdcard/Android/data/com.halo.decomp/files/save`, then
   `adb push save /sdcard/Android/data/dev.horrible.chupathingyce/files/`
   (and `config.toml` the same way).
3. Uninstall the old app.

The Java package (`com.halo.decomp`, the `namespace` in `app/build.gradle`)
does not change. The JNI functions of the native code have its name
(`Java_com_halo_decomp_*`), and the changes of upstream merge without
changes. Only `applicationId` is ChupathingyCE's. A variant that installs
beside the app adds a suffix, for example
`dev.horrible.chupathingyce.native64`. The update provider of the app
(`UpdateProvider`) has the authority `<app ID>.update`.

### Signing

The build signs the app with the key in `port/android/keystore.properties`,
as Butter and Jelly does. Git ignores this file. Never commit it, or the
key:

```properties
storeFile=/Users/you/ChupathingyCE-keys/android.keystore
storePassword=...
keyAlias=halo
keyPassword=...
```

`storeFile` is an absolute path, or a path relative to `port/android`. Keep
the key outside the repository.

| `keystore.properties` | Debug build (`app-debug.apk`) | Release build |
| --- | --- | --- |
| present | the key of the file | the key of the file (`app-release.apk`) |
| absent | the debug key of the computer | unsigned (`app-release-unsigned.apk`) |

With the file, the debug build and the release build install over each
other and over the builds of the release workflows. A release build is
never signed with a debug key.

Where each build gets its signature:

- Your computer: `ninja android64_apk` and `tools/ci_build.py android64`
  use `keystore.properties` if it is present.
- Pull requests (`.github/workflows/build.yml` of this repository): there
  is no key, because forks have no secrets. The artifacts are
  `chupathingyce-android-debug-testkey.apk` (the debug key of the runner)
  and `chupathingyce-android-release-unsigned.apk`. A build with the debug
  key of the runner does not install over a build with ChupathingyCE's key.
- Nightly builds and releases (the workflows of ChupathingyCE/command):
  the "Build" workflow of this repository builds the commit with its
  version, as above (no key). The command workflow then signs both APKs
  again with ChupathingyCE's key (`zipalign`, then `apksigner sign`),
  checks the certificate, the app ID and the version, and publishes them.
  The key never leaves the private repository. To get a signed build of a
  pull request, start the "Build" workflow of ChupathingyCE/command with
  the commit of the pull request.

### Versions

`versionCode` is `major * 10000 + minor * 100 + patch` of the version
(`VERSION`, or `HALO_VERSION` from the workflows): 0.6.2b is 602. The text
after the three numbers (the `b` of each version, `-nightly.N`, `-dev`)
does not change the code. A release, its nightly builds and the builds of
developers of one `VERSION` have the same code, and Android installs a build
over a build with the same code. The code increases when `VERSION`
increases, and it never decreases. The minor number and the patch number
must be less than 100: the build stops if they are not. `versionName` is
the full version, for example `0.6.2b-nightly.3`.

### Halo 2 and Halo 3

The app has both modes, early. Their files come in through the same import
(**A folder** takes a copy of MCC's `halo2` or `halo3` folder), into
`maps_halo2_mcc`, `maps_halo2_xbox`, `maps_halo3_mcc` or `maps_halo3_xbox360`
beside `assets_halo`. With one of them there, the app asks what to play
when it starts. They need Halo's own maps first, `bloodgulch.map` among
them. Refer to "On Android" in [docs/halo2.md](../../docs/halo2.md#on-android)
for the steps and the sizes.

## Handhelds

The app runs on Android gaming handhelds as it does on a phone. Nothing in
it is written for one maker's device: it uses what Android gives every
app. [docs/android-handhelds.md](../../docs/android-handhelds.md) is the
page for players, with the devices and what is known of each.

- **The built-in controls** are a game controller to Android, and to the
  game. The touch controls stay hidden while a controller with a stick or
  a D-pad is there (`input.touch_controls = "auto"`,
  `TouchControls.isController`), a built-in one too.
- **The screen's shape.** The picture is 480 lines in the display's shape,
  from 640 columns (4:3) to 1600. A display narrower than 4:3 (a square
  one, or 1240x1080) gets the 4:3 picture with black bars above and below.
  Nothing is stretched. `display.screen_width = 640` keeps 4:3 on a wide
  display.
- **Sharpness.** RESOLUTION in VIDEO SETUP is `480 (XBOX)` by default;
  720, 900, 1080 and NATIVE draw more lines (`display.resolution_limit`).
- **Battery and heat.** FRAME RATE caps the frames (30 is the Xbox's). The
  app asks for the display's fastest refresh rate at the display's own
  resolution (`HaloActivity.preferHighestRefreshRate`); it does not ask
  Android for a sustained performance mode, and it does not touch a
  maker's fan or performance profiles, which are not open to apps.
- **Front ends.** A front end that starts the app by its package name
  (`dev.horrible.chupathingyce`) gets the same start as the icon. The
  import is on the Guide's **SETTINGS > GAME** page, for a controller.
- **A second screen** shows nothing of the game yet.
- **Vulkan drivers.** On Adreno GPUs `vk_driver = "auto"` uses Turnip
  where the app has one for the GPU ([VULKAN.md](VULKAN.md)); on Mali and
  other GPUs the device's own driver is used, and OpenGL ES 3 is the
  fallback.

Checked on the Android 15 emulator only, at 1920x1080, 1280x960 and
720x720: no handheld has been tested by the project yet.

## Graphics: OpenGL ES and Vulkan

The 64-bit app draws with bgfx, the desktop's renderer, on the phone's
Vulkan driver by default (since 0.9.3). It runs on the same driver as the
Vulkan renderer below (`vk_driver`, Turnip included, with the same check
that the driver asked for is the one that loaded and the same start note),
and falls back to OpenGL ES with a question if it can't start.
`renderer = "gl"` picks OpenGL ES for good. A player who picked a renderer
before 0.9.3 keeps it. `logs/debug.txt` names the renderer asked for and,
in a `renderer=` line, the one that drew (`bgfx-vulkan`, or `gl` after a
fallback).

Android's own Vulkan renderer is there to test: in `config.toml`, in the
`[display]` section, set `renderer = "vulkan"` and start the game again. If
Vulkan cannot start, the game uses OpenGL ES, and the log says why. On a
phone with a Qualcomm Adreno GPU, `vk_driver = "auto"` also uses Turnip,
the open-source Vulkan driver, which the launcher downloads once into the
game's data folder. [VULKAN.md](VULKAN.md) has the settings, what is not
drawn with it yet, and how it is built. The renderer is thelinkin3000's
(PR #152).

## Widescreen

The game shows 480 lines in the shape of the display, not the 640x480 of
the Xbox:

- The 3D view is wider. The camera keeps the vertical field of view.
- The HUD stays at the edges of the screen.
- The menus, the loading bar and the screens after a game have 640
  columns, at the center of the screen.
- Black bars and fades cover all of the screen, and so do the menus' dims
  and backgrounds (the pause menu's dim, dialogs, the menus' gradient).

The changes are in `#ifdef HALO_ANDROID` in `rasterizer_xbox.c`, `render.c`,
`ui_widget.c`, `cinematics.c`, `main.c` and
`rasterizer_xbox_screen_effect.c`.

## How the port operates

### OpenGL ES

The renderer (`port/linux/src/d3d8_gl.c`) uses OpenGL ES 3.0, and some
functions of OpenGL ES 3.2 if they are available:

- The vertex shaders flip y and change the depth range from 0..1. The front
  face winding is inverted.
- BGRA textures go to the GPU as RGBA with a swizzle. If the driver has no
  S3TC (Mali GPUs), the CPU decodes the DXT textures.
- The pixel shaders apply the LOD bias of the sampler.
- The upload changes the byte order of `D3DCOLOR` vertex attributes.
- Dynamic vertex and index data goes into a ring of three buffers, one for
  each frame. On Mali, other methods used too much memory.
- On OpenGL ES 3.2, indexed draws use a base vertex. Before 3.2, the CPU
  changes the indices.
- On OpenGL ES 3.1 and later, the visibility tests (lens flares) count
  samples with an atomic counter, as the NV2A did. OpenGL ES 3.0 tells only
  if a sample is visible. The GPU copies the counters at the end of each
  frame, and the CPU reads the copy two frames later, when the frame's fence
  has passed: a result is the latest count the GPU has finished, as with
  the query buffer of desktop OpenGL. A read of the counters themselves
  waits for the GPU, which halved the frame rate on Turnip (Zink).

### The Switch port's guest

The older Android build ran the game as ILP32 AArch64 code (32-bit
pointers) in a guest image under a small host loader. It is no longer built
here, but the Switch port still builds that guest from this repository:
`port/android/guest` (its runtime, its musl architecture and linker
script), `port/android/host_imports.list`,
`include/halo_android_variadic_prototypes.h`, the guest flags and musl lists
in `tools/android_build.py` and the stub and assembly generators
`tools/android_asm_convert.py`, `android_gl_stubs.py`, `android_imports.py`
and `android_posix_stubs.py`. Change them with the Switch port's build in
mind.

## Find problems

- Enter `adb logcat -s chupathingyce` to see the log of the port and the errors of
  the game. `files/logs/debug.txt` is the log of the game.
- Set `gl_debug = true` in `[debug]` of `config.toml`. The log then shows
  the OpenGL ES errors.

## Limits

- Against the desktop builds: no screenshot or clip buttons (Android's own
  are there), stereo sound only, no HDR output or ray tracing, no mouse
  pointer in the menus, and Halo 2's lighting and shadows as in "Halo 2
  and Halo 3". Halo 2 and Halo 3 levels load with smaller limits, for a
  phone's memory.
- Bink video is decoded with FFmpeg behind the Bink calls the game makes
  (`port/linux/src/bink_ffmpeg.c`, as on Linux and macOS), built by
  `tools/ffmpeg_build.py`. A missing or unreadable movie is skipped.
- The size of the touch controls follows the height of the screen. On a
  tablet they are larger than on a phone.
