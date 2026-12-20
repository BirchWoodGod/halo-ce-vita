# Android

The Android download is the native 64-bit build: see "The native 64-bit
build" below (`ninja android64_apk`). The rest of this page starts with the
older build, which is no longer released.

`ninja android` builds the game for 64-bit ARM Android (arm64-v8a).
`ninja android_apk` makes an app from it:
`port/android/app/build/outputs/apk/debug/app-debug.apk`.

The older build shows its graphics with OpenGL ES 3. (The 64-bit app draws
with bgfx on Vulkan by default: refer to "Graphics: OpenGL ES and Vulkan".)
It plays sound through SDL3 (AAudio). It accepts input from game controllers, for example a PlayStation
5 DualSense on Bluetooth, and from the touchscreen (refer to "Controls"). The app needs Android 9 (API 28) or later. It
operates on 64-bit-only devices, for example the Pixel 9 Pro XL.

The Android build uses the platform layer of the Linux build
(`port/linux/src`). Refer to [port/linux/README.md](../linux/README.md).

## Requirements

You do not need the Xbox SDK. You need the tools of the Linux build (Python,
ninja) and these items:

- A clang with the `arm64_32` target, for example the clang of the system.
  The option `--android-guest-cc` of `configure.py` selects a different
  compiler.
- The Android NDK. `configure.py` looks for it in `ANDROID_NDK_HOME`, then
  in `$ANDROID_HOME/ndk`, `~/Android/Sdk/ndk` and `/opt/android-sdk/ndk`.
  The option `--android-ndk` selects a different NDK.
- CMake, and a JDK 17 or later for Gradle.
- A network connection for the first build. `configure.py` downloads musl
  1.2.5 and SDL 3.4.16 to `build/android/third_party`. Gradle downloads the
  Android Gradle Plugin.

## Build and install the app

1. Go to the root folder of the repository.
2. Enter `python configure.py`.
3. Enter `ninja android_apk`.
4. Connect the device with adb.
5. Enter `adb install -r port/android/app/build/outputs/apk/debug/app-debug.apk`.

`ninja android` builds only the game image and the native libraries.

The app is `dev.horrible.chupathingyce`, and its name on the device is
Chupathingy. Refer to "App ID, signing and versions".

<a id="the-native-64-bit-build-experimental"></a>

## The native 64-bit build

`ninja android64` builds the game as native 64-bit code (LP64), as the
Linux x86-64, Windows x64 and macOS builds do (`HALO_64BIT`,
`tools/lp64_build.py`). It has no guest image and no host loader: the game
and the platform layer are in `libmain.so`, which calls SDL3 and its
renderer directly (bgfx on Vulkan by default, OpenGL ES 3 as the fallback). `port/android/native64/android64_main.c` is its entry point
(`SDL_main`) and does the work of `host_main.c`. The touch controls
(`host/host_touch.c`) and the OpenGL ES helpers (`host/host_gl.c`) are
shared with the usual build.

`ninja android64_apk` makes the app:
`port/android/app/build-native64/outputs/apk/debug/app-debug.apk`. It is
the same Gradle module built with `-Pnative64`, so the two builds' APKs
sit side by side. It is the same app: the same ID
(`dev.horrible.chupathingyce`), name, key and version code. Either build
installs over the other and keeps the data folder and the saves. Its
updates come from the release asset `chupathingyce-android64-<config>.zip`.
Since 0.9.0a the 64-bit app is the only Android download. CI no longer builds
the usual build's `chupathingyce-android-<config>.zip`; its code stays here
(refer to "Updates").

The game does not use fixed addresses. Its Xbox address space (4 GB,
`source/cseries/xbox_address.h`) is reserved wherever the process has room,
aligned to 4 GB (`port/linux/src/xbox_memory.c`). ART's spaces cannot be
in the way, as they can be at `0x80000000` for the usual build (refer to
"The fixed addresses"). The log shows the address, for example `Xbox
address space at 0x7200000000`. If the reservation fails, the game shows a
message and writes the process's mappings to the log.

The native build has the memory window and texture cache of the desktop
builds, and it plays Halo PC maps as they do. Kernels with 16 KB pages
(Android 15 and later) are supported.

To build and install it:

1. Enter `ninja android64_apk`.
2. Enter `adb install -r port/android/app/build-native64/outputs/apk/debug/app-debug.apk`.

Releases and nightlies write a crash report as the Linux build does (refer
to "Crash reports" in [port/linux/README.md](../linux/README.md#crash-reports)),
and Android's own tombstone is still made. A crash report gives addresses in
`libmain.so`. To get the names, enter `llvm-symbolizer --obj=build/android64/jniLibs/arm64-v8a/libmain.so 0x<offset>`.

## Game data

The game needs the `maps` folder from an Xbox disc image (`.xiso` or
`.iso`) of any version of the game. The app extracts it into `assets_halo/maps`
from the disc image, and the Bink movies that `assets_halo/bink` lacks, which the game
plays. The app keeps the data in
`/sdcard/Android/data/dev.horrible.chupathingyce/files`.

To install the data with the app:

1. Copy the disc image to the phone.
2. Start the app.
3. Push the button. The file picker of the system opens.
4. Select the disc image.
5. Wait while the app extracts the data (approximately 1.8 GB). Then the
   game starts.
6. You can delete the disc image.

If you have the `maps` folder itself (from a console or a computer), push
"Choose map files" instead and pick its `.map` files, or a `.zip` of them.
The app copies them into `assets_halo/maps`; the game starts once `ui.map`
is there.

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
    a controller's gyro aim, `port/linux/src/gyro_aim.c`, with the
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
| `debug.sample_seconds` | Refer to "Find problems". |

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

- Your computer: `ninja android_apk` and `tools/ci_build.py android` use
  `keystore.properties` if it is present.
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

### ILP32 code

The data of the game contains 32-bit pointers. The cache files have the
layout of the Xbox memory. The saved games are copies of the memory.
Direct3D resources contain 32-bit physical addresses. Current Android
devices cannot execute 32-bit ARM code. 64-bit pointers change the layout of
the structures that the game reads from its files.

Thus the game is ILP32 AArch64 code: 64-bit ARM instructions with 32-bit
`int`, `long` and pointers, in a 64-bit app.

### The guest image

The guest is the game, the platform layer and a small runtime:

1. clang compiles the guest for `arm64_32-apple-watchos`, the only ILP32
   AArch64 target of clang. The options `-U__APPLE__` and
   `-fno-define-target-os-macros` hide the Darwin environment.
2. `tools/android_asm_convert.py` changes the Mach-O assembly to ELF
   assembly. It renames symbols, but keeps string literals (`.ascii`,
   `.asciz`) byte for byte: they hold tables as well as text.
3. The AArch64 assembler makes the objects.
4. `ld.lld` links the objects with `guest/guest.ld` to a static image,
   `build/android/halo_guest.elf`, at a fixed address above the Xbox memory
   (`include/halo_android_abi.h`).

The APK contains the image as an asset.

The C library of the guest is a part of musl for a new `arm64_32`
architecture (`guest/libc/arch/arm64_32`). It has ILP32 types and a 32-bit
`time_t`, as in the MSVC runtime of the game. Its system calls go to the
host (`syscall_arch.h`). `guest/runtime/guest_thread.c` makes the threads
and supplies the thread pointer and TLS.

### The host library

`libmain.so` is an arm64 NDK library. The activity of SDL3 starts it
(`app/.../HaloActivity.java`). The host library:

- Reserves the address space of the guest below 4 GB: the Xbox memory at
  `0x80000000`, the image, and pools for the memory of the guest
  (`host/host_memory.c`). Refer to "The fixed addresses".
- Loads the image and fills its import table (`host/host_loader.c`).
- Starts the `main` of the game and each guest thread on a stack in guest
  memory, because ILP32 code keeps stack addresses in 32-bit registers
  (`host/host_thread.c`).
- Gives the audio callback of SDL to a thread with a guest stack
  (`host/host_sdl.c`).
- Does the calls of the guest: system calls (`host/host_syscall.c`), SDL
  (`host/host_sdl.c`), OpenGL ES (`host/host_gl.c`), and the file and socket
  functions of `port/linux/src/posix_*.c`.

The guest calls the host through stubs (`tools/android_imports.py`). The
two ABIs use the same registers for 32-bit integers, floats and pointers.
`tools/android_gl_stubs.py` makes the OpenGL ES stubs from
`port/linux/src/gl.h`. `tools/android_posix_stubs.py` makes the stubs of the
`posix_*` functions, which copy the `errno` of the host.

### The fixed addresses

The guest needs the Xbox memory at `0x80000000` to `0x88000000` and the
image above it, to `0x8c000000`. The cache files contain pointers to these
addresses. The Java runtime of Android (ART) also reserves its spaces below
4 GB. On some devices, for example handhelds with a large Java heap (the
AYN Thor, the Retroid Pocket), ART's large object space covers
`0x80000000`. ART fills that space from its bottom, so the part at
`0x80000000` is usually empty.

Thus:

1. The game operates in a process of its own (`:game`), with a fresh Java
   heap. The launcher, the import of a disc image and an earlier game do
   not leave objects there.
2. At the start of that process, `HaloApplication` loads `libmain.so`. Its
   `JNI_OnLoad` reserves the fixed addresses before the Java side
   allocates large objects.
3. If ART's large object space is in the way, the host takes back only the
   part that covers the fixed addresses, and only if no page of it is in
   use (`/proc/self/pagemap`, or `mincore` and the swap of that part if
   the device refuses `pagemap`). The host never takes the other spaces of
   ART. Kernels older than 4.17 (for example the Galaxy S10 on Android 12)
   take `MAP_FIXED_NOREPLACE` as a hint, and the host then also tries this
   step. Older ART (Android 9) backs the space with ashmem
   (`/dev/ashmem/dalvik-free list large object space`); then only `mincore`
   decides, because it sees the pages of the ashmem file.

If the addresses are not available, the game shows a message, and writes
the mappings below 4 GB to `memory_map.txt` in the data folder and to the
log. At the next start, while that file is there, the app offers the native
64-bit build of the same version (refer to "The native 64-bit build"), which
needs no fixed address: a release build downloads it from the release and
installs it over this one, and other builds open the release page. "Try
again" starts the game as usual. A start that works removes the file.

The Halo PC maps contain pointers to their own tag cache, at `0x40440000`
to `0x41b40000`. The host also reserves this range at the start, in the
same way, but the game can start without it. It also reserves the 4.75 MB
above it, to `0x42000000`, if that is free, for the converted models and
level of the largest maps (`port/linux/src/platform.h`); without it, those
maps are refused. ART's main space starts at
`0x12c00000` and is as large as the Java heap of the device
(`dalvik.vm.heapsize`). If that heap is larger than about 700 MB, the main
space covers the range, and the host does not take it. Then the game does
not list or load Halo PC maps, and the log shows `cannot reserve Custom
Edition maps' tag cache`.

To test the reclaim on any device, set a system property before you start
the game. The app then puts a stand-in for ART's large object space over
the fixed addresses:

- `adb shell setprop debug.halo.art_overlap idle`: the stand-in is empty
  at `0x80000000`. The log shows `reclaimed idle ART range`, and the game
  starts.
- `adb shell setprop debug.halo.art_overlap busy`: a page at `0x80100000`
  is in use. The game shows the message and writes `memory_map.txt`.
- Add `-nopagemap` to either value (`idle-nopagemap`) to test as on a
  device that refuses `/proc/self/pagemap`. Add `-swapped`
  (`idle-nopagemap-swapped`) to also move the objects of the stand-in to
  swap; with `busy`, the page in the fixed addresses too.
- `adb shell setprop debug.halo.art_overlap ""`: normal operation.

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

### Calling conventions

Some files of the game declare a function differently from its definition,
or call a function without a prototype. On 32-bit x86, this has no effect.
The guest ABI passes floating-point arguments in their own registers and
variadic arguments on the stack. Thus such a call gives incorrect values.

`tools/android_abi_check.py` compares each declaration with its definition
in the LLVM IR. The problems are repaired:

- `hs.c` declared the red component of the script fades as `long`.
- Some files call `error`, `console_printf` or `terminal_printf` without a
  prototype. `include/halo_android_variadic_prototypes.h` gives the
  prototypes.

`guest/runtime/guest_misc.c` supplies the Darwin library functions that the
target calls (`__sincos_stret`, `__exp10f`). The guest compiles without
floating-point contraction, as on x86.

### Game source changes

The x86 inline assembly is replaced by C (refer to
[port/linux/README.md](../linux/README.md#game-source-changes)).
These changes are in `#ifdef HALO_ANDROID`:

- Seven `#pragma bss_seg(".bss")` lines are removed. The Darwin target does
  not accept them.
- A stack walker follows the AArch64 frame records. Thus the log of an
  assertion (`debug.txt`) shows the call sites.

The musl of the guest uses its C math, not the AArch64 assembly. The only
assembly of the port is necessary:

- The import stubs. A 32-bit guest cannot keep or go to a 64-bit host
  address.
- The symbol aliases in `guest/libc/src_include/features.h`. The Darwin
  target does not accept alias attributes.

## Find problems

- Enter `adb logcat -s chupathingyce` to see the log of the port and the errors of
  the game. `files/logs/debug.txt` is the log of the game.
- If the guest code stops, the log shows the registers and the frame chain.
  To find the functions, enter
  `llvm-symbolizer --obj=build/android/halo_guest.elf <address>`.
- Set `sample_seconds = <seconds>` in `[debug]` of `config.toml`. The log
  then shows the program counter and the frame chain of each guest thread
  at this interval. This finds hangs on devices without root access.
- Set `gl_debug = true` in `[debug]` of `config.toml`. The log then shows
  the OpenGL ES errors.

## Limits

The limits of memory, fixed addresses and page size are the usual build's.
The native 64-bit build has the desktop's memory and needs no fixed
address (refer to "The native 64-bit build").

- Bink video is decoded with FFmpeg behind the Bink calls the game makes
  (`port/linux/src/bink_ffmpeg.c`, as on Linux and macOS), built for the
  guest (`tools/android_ffmpeg.py`) and for the 64-bit app
  (`tools/ffmpeg_build.py`). A missing or unreadable movie is skipped.
- The Xbox memory is the 128 MB of a development kit, not the 512 MB of the
  computer builds. Thus the texture cache is 44 MB, not 256 MB
  (`port/linux/include/halo_port_capacity.h`). This is sufficient for the
  Xbox maps and for most Halo PC maps (Portent draws 23 MB of textures in
  a frame). Foundation draws up to 66 MB in a frame: some surfaces then
  show incorrect textures. A larger Xbox memory needs a different address
  for the guest image, which more devices could refuse.
- Halo PC maps need the range at `0x40440000` (refer to "The fixed
  addresses"). Devices with a Java heap larger than about 700 MB do not
  play them.
- The device must let the app reserve the fixed guest addresses, from
  `0x80000000` to `0x8c000000`. If ART uses them, the app shows a message
  (refer to "The fixed addresses").
- The size of the touch controls follows the height of the screen. On a
  tablet they are larger than on a phone.
- Kernels with 16 KB pages (a developer option of Android 15) do not
  operate with this build. The Xbox memory uses 4 KB pages. The native
  64-bit build supports them.
