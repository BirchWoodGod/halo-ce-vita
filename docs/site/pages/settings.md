# Settings

## Where they are

Three places, all changing the same settings.

- **In the game:** **SETTINGS** on the main menu. It has **CONTROLS SETUP**, **VIDEO SETUP**, **AUDIO SETUP** and **NETWORK SETUP**. On a computer, **ADVANCED SETUP** restarts the game on the setup screen.
- **In the Delta Guide:** press **F3** (backslash `\` on a Mac), then go to **SETTINGS**. It works over a game in progress.
- **On the setup screen:** hold **Shift** (or **Back** on a controller) while the game starts, then go to **SETTINGS**. It has the settings you may want before the game starts, such as the renderer. Its **ALL** tab lists every other setting.

## The look

**PRESET** sets the whole look at once. It's in **VIDEO SETUP** and on the setup screen's **DISPLAY** tab.

- **XBOX**: the original game's look.
- **CHUPATHINGY**: sharper text and HUD, better shadows and light. The default on computers and Android.
- **PERFORMANCE**: turns the heaviest drawing down for a higher frame rate. Try it on an older PC or a slow phone.

Change any single look setting after that and the row shows **CUSTOM**.

**LIGHTING** in **VIDEO SETUP** sets just the lighting: **XBOX**, **ENHANCED** (the default) or **MAX**.

## The main ones

| Setting | Where | What it does |
| --- | --- | --- |
| DISPLAY MODE | Video Setup | Full screen, borderless or a window. **F11** switches between full screen and a window. |
| FRAME RATE | Video Setup | **30 (XBOX)** is the original frame rate. Higher numbers are smoother. **DISPLAY** matches your screen. The game still runs at 30 ticks a second, so it plays the same. |
| V-SYNC | Video Setup | Stops tearing. Turn it off for less input lag. |
| FIELD OF VIEW | Video Setup > View | How wide you see. **70 (XBOX)** is the Xbox's. |
| MENU STYLE | Video Setup > Interface | **CHUPATHINGY** (the default) or **XBOX** menus. |
| BUTTON STYLE | Video Setup > Interface | Which buttons the prompts show. |
| RENDERER | Setup screen, DISPLAY tab | Direct3D 12 on Windows, Metal on a Mac, Vulkan on Linux, FreeBSD and Android. **OPENGL (FALLBACK)** if those fail. |
| MASTER, MUSIC and EFFECTS VOLUME | Audio Setup | The volumes. |
| OUTPUT | Audio Setup | Which speakers or headphones play the sound. |
| LOUDNESS | Setup screen, SOUND tab, or the Guide | **XBOX** plays at the original Xbox's level, which is quiet. **LOUDER** plays it 6 dB louder. |
| INTERNET PLAY | Network Setup | Off plays offline and on your own network only. |
| MAP DOWNLOADS | Network Setup | Whether the game asks before it downloads a missing map. |
| UPDATES | Network Setup | Update checks, and which builds you get. |
| PRIVACY | Network Setup | What stats and reports your game sends. |

## config.toml

Every setting is also in `config.toml`, in your data folder ([where that is](getting-started.md#where-your-files-go)). Most people never open it.

1. Close the game.
2. Open `config.toml` in a text editor.
3. Find the setting and remove the `#` in front of it. Then change the value.
4. Save it and start the game.

A line that starts with `#` does nothing. Words need quotes, like `menus = "xbox"`. On Windows, make sure the file isn't called `config.toml.txt`.

Every setting and what it does: [settings.md](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/settings.md) and the [settings player guide](https://github.com/ChupathingyCE/chupathingyce/blob/main/docs/play/settings.md).
