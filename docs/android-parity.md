# Android and the desktop builds

The Android app builds the same game as the Windows, Mac and Linux builds:
the same source files, with the same switches. This page lists what the app
still goes without, and why. `tools/test_android_parity.py` holds the app to
it on every pull request: a file, a switch or a setting the desktop builds
have and the app doesn't fails the check until it is in the app or on this
list.

## The same as the desktop

- Halo CE, Halo PC, Custom Edition and HaloMD maps, compressed ones too.
- Halo 2 and Halo 3 modes (early), Halo CE+ Xbox, Stubbs the Zombie, SPV3
  and OpenSauce maps.
- Chimera Lua scripts, art mods and MCC custom maps you copy in.
- Online play, the game list, text chat, voice chat, Delta profiles, the
  Delta Guide, parties and invites, map downloads from a host.
- Movies, the high-res HUD and text, light effects and glow.
- Crash reports, game stats and the updater (the app's own).
- Forge, with a controller.
- Films: Halo 1 games are recorded (`films.record`, `films.keep`), and Halo 2 games too.
- The MCC Workshop, with Steam sign-in by QR code (**OPEN STEAM APP** on the same phone) or **SIGN IN WITH PASSWORD**, and **HALO 2, HALO 3 and HALO CE FROM YOUR MCC** downloads. See [mcc.md](mcc.md).

## Not on Android yet

| What | Why | Next |
| --- | --- | --- |
| Steam's own client for the Workshop (`game.workshop_steam`, **WORKSHOP FOLDER**, **STEAM'S MCC MAPS**) | The phone has no Steam client or library; the app uses the game's own Steam code instead | Not planned |
| Halo PC's disc and Custom Edition's installer as a source of maps | The app's importer reads disc images, map files, folders and zips, not installers | To do |
| Starting with no Halo map at all | Halo 2 and Halo 3 need one `bloodgulch.map` from Halo (Xbox, Custom Edition or MCC's Halo CE files); then the Xbox maps aren't needed | To do |
| **HALO 2 MENUS**, **HALO 3 MENUS** and `halo2.gameplay` | Left as desktop settings when the modes came to Android | To do |
| Halo 2's new lighting and shadows | Off until they are seen drawing right on a phone's GPU | To test |
| Halo 2's **STENCIL SHADOWS** (`halo2.shadows = "stencil"`) | Shadow volumes fill a lot of screen, and a phone's GPU isn't made for that; the row says **NOT SUPPORTED** | Not planned |
| Ragdolls | Built in, never played on a phone | To test |
| **BRIGHTNESS** | Untested on the app's renderers | To test |
| SPV3 online co-op (`network.opensauce_coop`) | Experimental on the desktop, untested on Android | To test |
| A mouse pointer in the menus | The menus take touch, a controller and a keyboard | To do |
| Shadowrun mode | Not offered on Android | Later |

## Different on purpose

| What | On Android |
| --- | --- |
| Setup screen | The app's own start screen, and **ALL** in the Guide's **SETTINGS** |
| Window, display mode, refresh rate | Android's. `display.resolution_limit` and `display.screen_width` are the app's |
| Screenshots and clips | Android's own screenshot and screen recorder |
| Ray tracing, HDR output | Need desktop OpenGL or a desktop swap chain |
| Sound | Stereo, on the device Android picks |
| Discord | No Discord client to talk to |
| Anti-aliasing | Off by default; FXAA and MSAA 2X or 4X to pick |
| Anisotropic filtering, full model detail | Off by default, for the GPU and the battery |
| Halo 2 and Halo 3 levels | Loaded in parts and with smaller limits, for a phone's memory. Halo 2's full-size textures are off |
| HUD pictures | Decoded when first drawn, about 60 MB less held |
| Mods | Keep 96 MB of tags in memory, not 160 MB |
| Light effects, glow, OpenSauce effects | On the default renderer (Vulkan). The OpenGL ES fallback draws none |
| Forge | Needs a controller |
| Updates | The app downloads the new APK and Android installs it |
| Invite links | Android hands `halo://` links to the app |

## For developers

Four lists are checked (`python3 -m pytest -q tools/test_android_parity.py`):

- **Units and defines**: `tools/compile_flags/android64_cc.txt` against the
  Linux, Mac and Windows baselines.
- **Settings**: `port_config.c`'s `_platform_desktop` settings that are not
  `_platform_android`.
- **Gates**: every `#if` that asks `HALO_ANDROID` or `__ANDROID__` in
  `source`, `port/common` and `port/linux`.

`tools/android_parity.txt` has the units, defines and settings the app goes
without, each with its reason. `tools/android_gates_reviewed.txt` has every
gate, marked `platform` (Android's way of doing the same job), `same`
(nothing a player sees) or `gap: why`. After adding a gate, run
`python3 tools/test_android_parity.py --write` and say what the new line
does. A gap also gets a row on this page.
