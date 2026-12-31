# Android handhelds

Chupathingy's Android app runs on Android gaming handhelds: the same APK as
on a phone ([Getting started](play/getting-started.md#android)). You need
Android 9 or later on a 64-bit device.

**Nobody on the project has played it on a handheld yet.** The table says
what to expect from each device's parts. If you play on one, tell us how it
went in an [issue](https://github.com/ChupathingyCE/chupathingyce/issues/new/choose)
and we'll mark it.

## What works the same everywhere

- **Built-in controls.** The game sees them as a controller, so the touch
  buttons stay hidden. Connect a second controller for split screen.
- **Any screen shape.** A wide screen gets a wider view. A 4:3 screen is
  filled. A square or nearly square screen gets the 4:3 picture with black
  bars above and below. Nothing is stretched.
- **Adding maps with a controller.** Open the Guide, then **SETTINGS >
  GAME > IMPORT MAPS**. A front end doesn't show the app icon's shortcut.
- **Starting from a front end.** Add the app as an Android app. It starts
  the same way as from its icon.

## Settings worth changing

| Setting | Where | Why |
| --- | --- | --- |
| **RESOLUTION** | SETTINGS > VIDEO SETUP | It starts at `480 (XBOX)`. `720`, `1080` or `NATIVE` is sharper and uses more battery |
| **FRAME RATE** | SETTINGS > VIDEO SETUP | `DISPLAY` follows the screen, up to 120 or more. `30` or `60` runs cooler and longer |
| **ANTI-ALIASING** | SETTINGS > VIDEO SETUP | Off by default |

Fan and performance profiles are the device's own: set them in its quick
settings. The app can't change them.

## Devices

"Expected" means the parts meet what the app needs and nobody has tried it.
"Unknown" means we can't tell without a test.

| Device | GPU | Screen | Halo CE | Halo 2 and Halo 3 (early) |
| --- | --- | --- | --- | --- |
| AYN Odin 2, Odin 2 Mini, Odin 2 Portal | Adreno 740 | 16:9 | Expected | Expected |
| AYN Odin 3 | Adreno 830 | 16:9 | Expected | Expected |
| AYN Thor | Adreno 740 | 16:9, and a second screen below | Expected, on the top screen | Expected |
| Retroid Pocket 5, Pocket Flip 2 | Adreno 650 | 16:9 | Expected | Unknown |
| Retroid Pocket Mini V2 | Adreno 650 | 1240x1080 | Expected, with black bars | Unknown |
| Retroid Pocket 6 | Adreno 740 | 16:9 | Expected | Expected |
| AYANEO Pocket S, Pocket EVO | Adreno A32 | 16:9 | Expected | Expected |
| Anbernic RG556 | Mali-G57 | 16:9 | Unknown | Unknown |
| Anbernic RG406H | Mali-G57 | 4:3 | Unknown | Unknown |
| Anbernic RG Cube | Mali-G57 | 1:1 | Unknown, with black bars | Unknown |
| Anbernic RG477M, RG557 | Mali-G615 | 4:3, 16:9 | Unknown | Unknown |

What the columns go by:

- **Adreno GPUs** draw with Vulkan, the app's default. On many of them the
  app can use Turnip, the open-source driver, in place of the device's own
  (`vk_driver` in `config.toml`, [VULKAN.md](../port/android/VULKAN.md)).
- **Mali GPUs** use the device's own driver. If Vulkan can't start, the
  app asks to fall back to OpenGL ES 3, which draws Halo CE without the
  newer light effects and Halo 2 and Halo 3 without their own effects.
- **Halo 2 and Halo 3** take about 0.5 GB to 1 GB of memory for a level
  and several GB of storage. A device with little memory may not run
  them.
- **A second screen** shows nothing of the game yet.

Tested by the project: the Android 15 emulator only, at 1920x1080, 1280x960
and 720x720.

## Where this comes from

The app uses only what Android gives every app. It has no code or files
from a handheld's maker. Controllers are read through
[SDL](https://www.libsdl.org/) (zlib license) and its controller list, and
Turnip is loaded with
[libadrenotools](https://github.com/bylaws/libadrenotools) (BSD 2-Clause).
The device details in the table are from the makers' public pages and
press coverage as of December 2026.
