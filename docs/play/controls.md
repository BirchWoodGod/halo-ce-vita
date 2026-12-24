# Controls

A controller plays like the Xbox game. The keyboard and mouse play like Halo PC.

## Keyboard and mouse

| Action | Key |
| --- | --- |
| Move | W, A, S, D |
| Jump | Space |
| Crouch | Left Ctrl or C |
| Fire | Left mouse button |
| Throw grenade | Right mouse button or G |
| Melee | F or mouse button 4 |
| Reload | R |
| Zoom | Z or the middle mouse button |
| Switch weapon | Mouse wheel or 1 |
| Switch grenade | X |
| Action (pick up, enter a vehicle) | E |
| Flashlight | Q |
| Scores | Tab |
| Pause | Escape |
| Chat to everyone / your team | T / Y |
| Recent chat | H |
| Push to talk | V |
| Switch voice channel | B |
| Delta Guide | F3 (backslash `\` on a Mac) |
| Screenshot | F9 |
| Save a clip | F10 (when clips are on) |
| Full screen or a window | F11 |

In the menus, **Enter** selects, **Backspace** or **Escape** goes back, and the arrow keys move. The prompts on screen show the key for each button.

## Controllers

Most controllers work: Xbox, PlayStation, Switch Pro and others. The prompts show your controller's buttons. To pick one style for every controller, change **BUTTON STYLE** in VIDEO SETUP > INTERFACE.

The **Guide** button opens the Delta Guide. If Steam or the Xbox Game Bar takes that button, use **DELTA** in the pause menu instead. You can also turn on **HOLD BACK** on the setup screen's **SETTINGS > ALL** tab: then holding **Back** in the menus opens the Guide.

## Change the controls

From the main menu, pick **SETTINGS**, then **CONTROLS SETUP**.

- Rebind any key, or two keys for one action.
- **BUTTON LAYOUT** picks a controller layout: **DEFAULT**, **SWAP TRIGGERS**, **SWAP A, L TRIGGER**, **SWAP B, L TRIGGER**, **SWAP B, R STICK**, **BUMPER JUMPER** or **CUSTOM**.
- The mouse has **HORIZONTAL SENSITIVITY** and **VERTICAL SENSITIVITY**, **ZOOM SENSITIVITY** and **INVERT VERTICAL AXIS**.
- The controller has **LOOK SENSITIVITY**, **INVERT LOOK**, **STICK LAYOUT** and **VIBRATION**.
- Controllers with a gyroscope have a **GYRO** page: **GYRO AIM** turns it on, all the time or only while zoomed.

The keyboard has no walk key by default. Set **Walk** in CONTROLS SETUP to move at half speed while you hold it.

## Touch (Android)

New installs hide the touch controls while a controller is connected (**TOUCH CONTROLS: AUTO**). If you updated from an older version, they stay as they were: on. Change it on the **TOUCH CONTROLS** row of the settings, or set `touch_controls` under `[input]` in `config.toml` to `"on"`, `"off"` or `"auto"`. The touch controls' **Options** button changes the layout and the look sensitivity. **Guide** at the top opens the Delta Guide, and **Talk** (above the d-pad, while voice chat is push to talk) talks while you hold it.

## The flying camera

You can fly the camera around the map in a game you play alone or host. It isn't available in a game you joined: the host's game would show you everything. The consoles don't have it in a game.

1. Hold **Backspace**. Each second you hold it changes the camera: first person, then flying, then following, then back to first person.
2. On the flying camera, hold the **middle mouse button** to fly. Let go and the camera stops. Your player doesn't move while you fly.

While you fly with the mouse:

| Action | Key |
| --- | --- |
| Move | Your movement keys |
| Look | The mouse |
| Up / down | R / F |
| Faster / slower | Mouse wheel up / down |

On a controller, click the **right stick** to start flying, and click it again to stop. The sticks move and look, the triggers (or R and F) go up and down, and the d-pad's up and down change the speed.

To keep a view, open the developer console (the `` ` `` key) and type `debug_camera_save`. It writes the view to `camera.txt` in your saves folder (the setup screen's **SETTINGS > PATHS** tab shows where it is). `debug_camera_load` puts the camera back there.

### Watching a network game

To watch a network game without playing, host it with **HOST SPECTATES** on (in **HOST RULES**, or `network.host_spectates` in `config.toml`). You never spawn, and the follow camera watches the players. **LB** and **RB** (**Q** and **E** on the keyboard) change who you watch.

## Screenshots and clips

**F9** saves a screenshot. **F10** saves the last 30 seconds as a clip, once **CLIPS** is on in the Delta Guide's **SETTINGS > GAME**. They go in the `screenshots` and `clips` folders in the [data folder](your-maps.md#where-the-folder-is).

Every key is also in `config.toml` under `[controls]` ([settings.md](../settings.md)).
