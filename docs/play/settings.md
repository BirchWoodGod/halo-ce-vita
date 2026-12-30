# Settings

Chupathingy plays like the Xbox game out of the box. Everything extra is a setting you can turn on.

## Where the settings are

There are three places. They change the same settings.

- **In the game:** **SETTINGS** on the main menu. It has **CONTROLS SETUP**, **VIDEO SETUP**, **AUDIO SETUP** and **NETWORK SETUP**. On a computer, **ADVANCED SETUP** restarts the game on the setup screen.
- **In the Delta Guide:** press **F3** (backslash `\` on a Mac) and go to **SETTINGS**. It has pages for **DISPLAY**, **SOUND**, **GAME**, **MODS**, **GUIDE** and **ABOUT**, and works over a game in progress.
- **On the setup screen:** hold **Shift** (or **Back** on a controller) while the game starts, then **SETTINGS**. It has the settings you may want before the game starts, such as the renderer.

![The setup screen's SETTINGS page](../screenshots/setup-settings.png)

The setup screen's **ALL** tab lists every other setting, by section.

## The look

**PRESET** (Video Setup, or the setup screen's DISPLAY tab) sets the whole look at once:

- **XBOX**: the original game's look.
- **CHUPATHINGY**: sharper text and HUD, better shadows and light. This is the default on computers and Android.
- **PERFORMANCE**: turns the heaviest drawing down for a higher frame rate. Try it on an older PC or a slow phone.

Change any single setting afterwards and the row shows **CUSTOM**.

**LIGHTING** (Video Setup) sets just the lighting: **XBOX**, **ENHANCED** (light from shots and muzzle flashes, the default) or **MAX**.

## Picture

All of these are in **VIDEO SETUP**.

| Setting | What it does |
| --- | --- |
| DISPLAY MODE | Full screen, borderless or a window. **F11** switches between full screen and a window. |
| RESOLUTION / WINDOW SIZE | The size of the picture. |
| FRAME RATE | **30 (XBOX)** is the original frame rate. Higher numbers are smoother. **DISPLAY** matches your screen. The game itself still runs at 30 ticks a second, so it plays the same. |
| V-SYNC | Stops tearing. Turn it off for less input lag. |
| ANTI-ALIASING | Smoother edges. |
| HDR SETUP | HDR for an HDR display. |

On the **VIEW** page:

| Setting | What it does |
| --- | --- |
| FIELD OF VIEW | How wide you see. 70 is the Xbox's. |
| VEHICLE FOV | A different field of view in vehicles. |
| VIEWMODEL FOV | How wide your weapon and arms are drawn, apart from the world. |
| RETICLE SIZE | The size of the crosshair. |
| RETICLE FOLLOWS FOV | Keeps the crosshair the same size on screen when you change the field of view. |
| WEAPON MODEL | Hides your weapon and arms. |
| FOLLOW CAMERA | Watch a teammate while you wait to respawn. Only where the host allows it. |
| DEATH CAMERA | **BODY** keeps the camera on your body until you respawn. **XBOX** moves it on to other players after 15 seconds. |

On the **ADVANCED** page: shadows, **RAGDOLLS**, **CAMO WEAPON FIX**, **PLASMA SPARKS**, **FULL MODEL DETAIL** (models stay detailed at any distance) and **FAR CLIP** (draws farther, for big maps).

## HUD, menus and scoreboard

On the **INTERFACE** page of VIDEO SETUP:

| Setting | What it does |
| --- | --- |
| MENU STYLE | **CHUPATHINGY** (the default) or **XBOX**, the original Xbox menus. |
| BUTTON STYLE | Which controller's buttons the prompts show. |
| SAFE ZONES | How far the HUD sits from the edges of the screen. |
| PLAYER NAMES | Names over players' heads. Only where the host allows them. |
| PLAYER NAME SIZE | How big those names are. |
| SCOREBOARD LAYOUT | Team columns, or one list sorted by score. |
| AUTO SCOREBOARD | Shows the scoreboard without holding its button: **WHILE DEAD** or **ALWAYS**. |
| SIMPLE COLORS | In games without teams, every other player is red. |
| POWERUP TIMERS | Shows the seconds left on camo, overshield and other powerups. |
| MATCH TIMER | A clock in multiplayer games. |

DEATH CAMERA, AUTO SCOREBOARD and SIMPLE COLORS are only on the Chupathingy menus' pages. With the Xbox menus, use the setup screen's **ALL** tab.

The Delta Guide's **DISPLAY** page also has **FIELD OF VIEW** and **FRAME RATE**, which change at once in either menu set, **THEME** (the Guide's colors), **CROSSHAIR** (**XBOX** or **LOWERED**, like later Halo games) and **HELMET FLAMES**. Its **GAME** page has **MOUSE SENSITIVITY**. A controller's **LOOK SENSITIVITY** belongs to your profile: it's in the profile's controller settings in both menu sets.

## Renderer

**RENDERER** is on the setup screen's **DISPLAY** tab. The default is **D3D12 (DEFAULT)** on Windows, **METAL (DEFAULT)** on a Mac and **VULKAN (DEFAULT)** on Linux and FreeBSD.  On Android the fallback is **OPENGL ES (FALLBACK)**. If the game crashes or shows a black screen, pick **OPENGL (FALLBACK)**. See [Fixing problems](fixing-problems.md#black-screen-or-a-crash-at-start).

## Sound

In **AUDIO SETUP**, or the setup screen's **SOUND** tab:

| Setting | What it does |
| --- | --- |
| MASTER VOLUME, MUSIC VOLUME, EFFECTS VOLUME | The volumes. |
| OUTPUT | Which speakers or headphones to use. |
| SPEAKERS | Stereo, 5.1 or 7.1. Auto follows your device. |
| 3D AUDIO | **HEADPHONES** is the Xbox's own 3D sound. Pick **REVERB** for speakers. |
| HIT SOUNDS | A short tone when your shot hits a player, as on Halo PC. Off by default. |

The original Xbox mix was quieter than most games. **LOUDNESS** on the setup screen's SOUND tab makes it louder.

Voice chat settings are on the Guide's **SOUND** page too ([Voice chat](playing-online.md#voice-chat)).

## Online and privacy

In **NETWORK SETUP**:

| Setting | What it does |
| --- | --- |
| INTERNET PLAY | Turn it off to play only offline and on your own network. |
| MAP DOWNLOADS | Whether the game asks before it downloads a missing map. |
| UPDATES | Update checks, and which builds you get ([Updates](getting-started.md#updates)). |
| CHAT | Text chat, the word filter and **STREAMER MODE**. |
| PRIVACY | What stats and reports your game sends, and Discord. |

What each privacy row sends is in [privacy.md](../privacy.md).

## Extras

On the Delta Guide's **GAME** page:

- **CLIPS**: press **F10** to save the last 30 seconds of play. Off by default. **CLIP LENGTH** sets how long.
- **FORGE**: the map layout editor ([forge.md](../forge.md)). On by default on computers. Turning it off takes FORGE out of the Multiplayer menu at once.
- **WORKSHOP** rows for MCC Workshop maps ([Mods and custom maps](mods-and-custom-maps.md#mcc-workshop)).

The **MODS** page turns Chimera scripts, the mods folder and OpenSauce effects on and off.

## config.toml

Every setting is also in one text file, `config.toml`. Most people never need to open it. It's in the [data folder](your-maps.md#where-the-folder-is) (on Windows, next to `chupathingy.exe`).

To change a setting there:

1. Close the game.
2. Open `config.toml` in a text editor.
3. Find the setting and remove the `#` in front of it.
4. Change the value and save.
5. Start the game.

Words need quotes (`menus = "xbox"`), and `true` and `false` are lowercase. On Windows, check the file isn't really called `config.toml.txt`.

Every setting, and what each one does, is in [settings.md](../settings.md).
