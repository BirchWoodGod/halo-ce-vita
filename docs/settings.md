# Settings (config.toml)

Most settings are in the game's menus. Everything else is in one file,
`config.toml`. The game writes it the first time it starts. Every setting is
in it, commented out at its default, with a line or two about what it does.

On a computer, the setup screen's Settings has the rest too: ALL lists, by
section, every setting its other tabs don't have. No setting shows twice on
the setup screen, in the menus or in the Delta Guide. ALL leaves
out text (addresses, file names, colors), keys, the settings LIGHTING and
the Steam Link's PRESET set, the game's own records, the older settings a
newer one took over, and the `debug` and `console` settings.

On Android, which has no setup screen, the Delta Guide's SETTINGS has ALL
in its place: every setting the Guide's other pages don't have, the rows of
the menus' settings pages among them, by section.

To change a setting:

1. Close the game.
2. Open `config.toml` in a text editor.
3. Find the setting and remove the `#` in front of it.
4. Change the value and save the file.
5. Start the game.

On a computer or Android you can also do it from the console (the `~`
key), while the game runs:

- `setting display.vsync` shows a setting and its default.
- `setting display.vsync false` sets it and writes it into `config.toml`.
  It takes the same values the file does, and a value it can't take is
  refused with a line that says what it takes.
- `setting display.` lists every setting whose name starts that way, and
  `setting` alone lists them all.

A network game still holds what it always holds (see Tuning below), and the
console says so when you set one of those. Some settings only change at the
next start, as they do from the file.

A line that starts with `#` does nothing. Words need quotes
(`menus = "xbox"`, not `menus = xbox`), and true and false are lowercase.

If a change seems to do nothing, look in `logs/debug.txt` for lines that
start with `config.toml` or `settings:`. They name the line the game
skipped and why. On Windows, check that the file isn't really called
`config.toml.txt`.

| Platform | config.toml is |
| --- | --- |
| Windows | next to `chupathingy.exe` |
| Mac | `~/Library/Application Support/ChupathingyCE/config.toml` |
| Linux | next to the `chupathingy` program; with the AppImage or a packaged install, `~/.local/share/chupathingyce/config.toml` |
| Steam Deck | `~/.local/share/chupathingyce/config.toml` (the AppImage) |
| FreeBSD | next to the `chupathingy` program |
| Android | in the game's data folder, `/sdcard/Android/data/dev.horrible.chupathingyce/files` |

A few people look for most:

| Setting | What it does |
| --- | --- |
| `display.mode` | `"fullscreen"`, `"borderless"` or `"windowed"`. F11 switches between a window and the whole screen. Empty is borderless (a window on a Mac). An older file's `display.fullscreen` still counts while it is empty (`true` is borderless, `false` a window); new files don't have it. |
| `display.window_size` | The window's size, like `"1920x1080"`. Empty is 1280x960. An older file's `display.window_scale` (a multiple of 640x480) still counts while it is empty; new files don't have it. |
| `display.refresh_rate` | Fullscreen's refresh rate in Hz, the nearest the display has. 0 (the default) keeps the display's own. It only works on Windows and X11. Wayland, gamescope and the Mac keep their own rate. config.toml only for now. |
| `display.vsync`, `display.max_fps` | Vertical sync, and the frame rate: 30 is the Xbox's own frames, any other draws the frames between the game's 30 ticks a second, smoothed, up to that many (0 for the display's refresh rate with V-Sync and twice it without, -1 for no limit). FRAME RATE in Video Setup: 30 (Xbox), 60, 120, 144, Display (0) and Unlimited (-1). V-SYNC there is Off, On, or Adaptive (`tuning.present_mode = "adaptive"`) where the build has it. With V-Sync on, a cap under the display's refresh rate holds too (60 at 120 Hz): OpenGL shows each frame for a whole number of refreshes where the cap divides the refresh rate, and the clock holds it elsewhere and on bgfx; a cap at or over the refresh rate is the display's rate. On the Steam Deck in Game Mode (under gamescope), a cap at the display's refresh rate or a whole fraction of it (60 at 60 Hz, or 30) keeps the frames in step with the display, so they don't judder. Everywhere else a cap with V-Sync off works as before. |
| `display.vrr` | For a variable refresh display (G-SYNC, FreeSync): `"on"` shows the frames with V-Sync and holds them 3 a second under the refresh rate (117 at 120 Hz, or `display.max_fps` where that is lower), so each frame shows as soon as it is ready, with no tearing and no V-Sync lag. `"auto"` turns it on only where the system says VRR is active (gamescope, or a Linux desktop whose display has it on); on Windows and the Mac it stays off, so choose `"on"` there. `"off"` (the default) changes nothing. VARIABLE REFRESH in the display settings. Based on work by goatbutt and the OpenH1 team. Desktop only. |
| `display.renderer` | What draws the game: `"bgfx"` (Vulkan, or Metal on a Mac; the default on the 64-bit Mac, Linux and FreeBSD builds since 0.9.3), `"gl"` (OpenGL, the fallback, and the 32-bit builds' default) or, on Windows, `"d3d12"` (Direct3D 12, the 64-bit Windows default since 0.9.3) or `"d3d11"` (Direct3D 11); there `"bgfx"` is Vulkan. On Windows and Linux, `"bgfx-gl"` draws with bgfx's own OpenGL, for testing. The RENDERER row in the display settings changes it after a restart. See [Renderers](#renderers). On Android it's `"bgfx"` (Vulkan, the default), `"gl"` (OpenGL ES, the fallback) or `"vulkan"` (Android's own Vulkan renderer) to test: see [Graphics](../port/android/README.md#graphics-opengl-es-and-vulkan). |
| `display.light_effects` | Light from shots, muzzle flashes and glowing things, blocked by walls: `"auto"` (the default), `"high"`, `"low"` or `"off"` (the Xbox's own lighting). Set by LIGHTING (see Lighting below); config.toml only. Based on chestahh's dynamic lighting in GulchCE. Desktop, and Android with the bgfx renderer (not its OpenGL ES fallback). |
| `display.prepare_shaders` | `true` (the default) makes a map's shaders while its loading screen is up, so the game doesn't stutter the first time it draws something. `false` makes each one when it's first needed; the map's list is still kept for when it's on. |
| `display.medals` | `true` shows your medals in the kill feed as you earn them. Off by default, as Halo shows none. Your service record counts them either way. |
| `display.interpolation` | Retired: smooth motion follows `display.max_fps` (30 is the game's own frames). An older file's `false` still keeps the game's own 30 frames a second while `display.max_fps` isn't set, and `HALO_INTERPOLATION` still works over both; new files don't have it. A file with both a frame rate other than 30 and `interpolation = false` is asked once, with the new defaults: Keep mine writes FRAME RATE 30 (`max_fps = 30`), the new settings draw that rate smooth. The dedicated server still reads it. |
| `display.direct_camera` | Instant aim: the view turns the frame the mouse, stick or touch moves it. On by default; config.toml only. |
| `display.menus` | `"chupathingy"` (the default: the Xbox's look with Halo PC's settings, profiles and more) or `"xbox"` (as close to the console as can be). The Gearbox menus were retired as a menu set: a file that says `"gearbox"` (or the older `"pc"`) gets the Xbox menus, with a one-time notice, and is then written as `"xbox"` (on a build without the Guide, written so at the first start, and said in the log). |
| `display.menus_engine` | What draws the Chupathingy menus' Video Setup, Audio Setup, Network Setup and Delta Privacy pages, SETTINGS (EDIT PROFILE SETTINGS, and its saving question), CHANGE NAME, CHANGE COLOR, CONTROLS SETUP, DIRECT IP, the main menu, PROFILES (SELECT PROFILE, with its questions and its creating notice), DELTA PROFILE, GAME SETUP and the game type editor, and the QUIT question: `"overlay"` (NEW on the row, the default since 0.9.3: the Delta Guide's, drawn sharp at the window's own resolution, with the same rows, values and help as the Guide) or `"widgets"` (CLASSIC: Halo's menu engine, the older pages). The rest of the Chupathingy menus move over next (#1935). A file from before 0.9.3 is asked once, with the other new defaults; Keep mine writes `"widgets"`. A file that names the Xbox menus isn't asked, since they never show these pages. The consoles show the Xbox menus and keep `"widgets"`. A change shows the next time one of those pages opens. MENUS ENGINE in the Delta Guide's DISPLAY > MENUS. |
| `chat.quick_messages` | The controller's quick chat lines, separated by a vertical bar (`"Nice shot\|Need backup\|On my way\|Thanks\|Good game\|Sorry"` by default). D-pad up picks the next one and D-pad down says it. Empty for none. config.toml only. |
| `chat.colors` | `true` (the default) draws the color codes Chimera players write in names and chat lines (`^1` red, `^2` green, through `^9`, and Chimera's other codes; `^;` back to the line's color, `^^` a `^`). The lobby's player list shows the colors too. `false` draws them in the usual colors. The codes are hidden either way, also in the scoreboard and the kill feed, and the line you're typing shows them as typed. The codes and their colors are Chimera's, by SnowyMouse and Aerocatia. |
| `chat.quick_all_button` | A controller button that sends a quick line to everyone in a team game when it's held as D-pad down sends it: `"back"`, `"white"` or `"black"`. `"off"` (the default) sends it to your team. Back shows the scores while it's held, and White and Black still do their own jobs. config.toml only. |
| `chat.filter_file` | A file of your own blocked words in the save folder (`"chat_filter.txt"` by default), one per line. `whole <word>` blocks only the whole word, and lines that start with `#` are comments. config.toml only. |
| `game.mcc_skulls` | The MCC skulls that are on when an MCC map starts, as names separated by commas: `fog`, `black_eye`, `mythic`, `iron`, `famine`, `catch`, `anger`, `thunderstorm`, `thats_just_wrong`, `assassins`, `bandanna`, `boom`, `eye_patch`, `recession`, `blind`, `ghost`, `sputnik`. Empty (the default) for none. A map's own scripts may turn skulls on and off after that. Xbox and Custom Edition maps are never affected. config.toml only. |
| `game.mcc_nav_points` | `true` shows MCC's improved nav points on MCC maps that have them: the trail of markers to each objective. `false` (the default) leaves them off, as MCC ships them; a map may still turn them on. Xbox and Custom Edition maps are never affected. config.toml only. |
| `display.scoreboard_background_color` | The color of the panel behind the scoreboard (`display.scoreboard_background`), as `"red, green, blue, alpha"`, each 0 to 255 (`"16, 16, 16, 150"` by default). config.toml only. |
| `display.server_message_text_color`, `display.server_message_border_color`, `display.server_message_background_color` | The colors of the banner for a Delta server's warnings and notices (`display.server_messages`), each as `"#RRGGBB"` or `"#RRGGBBAA"`. Empty (the default) keeps the banner's own. config.toml only. |
| `display.duct_tape_logo` | `true` puts duct tape over the Chupathingy menus' main menu logo. Off by default. The Konami code on the main menu (Up, Up, Down, Down, Left, Right, Left, Right, B, A) turns it on or off and writes it here. |
| `display.theme` | The colors of the Delta Guide and the setup screen: `"blue"` (Halo Blue, the default), `"green"` (Dashboard Green), `"orange"` (Visor Orange), `"live"` (Live Orange) or `"red"` (Chupathingy Red). Change it in the setup screen's Display tab or in the Delta Guide's SETTINGS, where it shows at once. |
| `delta.guide_background` | What the Delta Guide draws behind its panel: `"auto"` (the default: the Xbox dashboard's cellwall with Dashboard Green, a plain dark shade with the other themes), `"cellwall"` or `"plain"`. BACKGROUND in the Delta Guide's SETTINGS. |
| `display.high_res_text` | `true` draws the game's text (menus and HUD) with sharp fonts at your resolution; `false` uses the maps' original bitmap fonts. The Server Browser and the moderation overlays use the system's fonts either way. For a blocky look overall, also set `display.resolution_scaling = "original"`. |
| `display.high_res_text_fields` | With `display.high_res_text`: `true` (the default) draws each letter from a distance field, made once and sharp at any size and any resolution, on the OpenGL, bgfx and Vulkan renderers; `false` draws the letters as pictures made for the window's size, as before 0.9.3. Nothing on the original Xbox, which draws the maps' own fonts, or on a console's own renderer. Based on work by goatbutt and the OpenH1 team. |
| `display.title_font` | The font of the menus' titles: `"classic"` (the default, looks like Halo's own titles), `"cyborg"` (the same font as the menu text) or `"halo"` (the titles of Halo's own screens in Halo's own lettering, made from your own `ui.map`; nothing is saved or shared. Our screens, such as SETTINGS and DELTA PROFILE, keep the classic titles). A change shows at once. The consoles have `"classic"` only. |
| `display.high_res_font`, `display.high_res_font_large` | Your own font file for the sharp text and Online Games, in place of the built-in fonts: put it in `data/fonts` beside `assets_halo` and give its name (`high_res_font = "MyFont.ttf"`), or a full path. `_large` sets one for the large text only. Empty uses the built-in fonts; a file that can't be read is noted in `logs/debug.txt` and the built-in font is used. The font is yours: Chupathingy ships none but its own free ones, and never sends yours anywhere. |
| `display.field_of_view` | How wide the first-person view is, in degrees: 70 (the Xbox's) by default, 50 to 120. |
| `display.reticle_scale` | The reticle's size, `0.5` to `2.0`; `1.0` (the default) is the Xbox's. Video Setup, View: Reticle Size. |
| `display.hud_scale` | Halo 2 mode's HUD size, `0.5` to `2.0`; `1.0` (the default) is Halo 2's own. Set by the HUD size choice in Halo 2's video settings: large (`1.2`), medium (`1.0`) or small (`0.8`). Changes at once. Halo 2 builds only; Halo and Halo 3 don't use it. |
| `display.brightness` | Halo 2 mode's Brightness choice in its video settings, `1` to `10`; `5` (the default) is the picture as drawn. It's saved and the menu shows it, but it doesn't change the picture yet. Halo 2 builds only. |
| `display.crosshair_position` | Where the crosshair and your aim sit: `"retail"` (the default, as on the Xbox) or `"lowered"` (a tenth of the view's height below the middle, as later Halo games do). The view moves with it, so shots still go where the crosshair is. While you're zoomed, the view snaps back to centered and the scope sits in the middle, by design (Halo 3 does the same). Halo 3 levels keep Halo 3's own reticle, a little below the middle, with either choice. The Guide and the setup screen: Crosshair. |
| `display.custom_edition_far_clip` | `true` (the default) draws Custom Edition and HaloMD maps to 2250, as Chimera does, so big maps don't cut off in the distance. `false` keeps 1024, as Halo PC did. The Xbox's maps keep theirs. Drawing only. config.toml only. |
| `display.hud_safe_zone` | How far the HUD sits from the screen's edges: `"xbox"` (48 in from the sides and 36 from the top and bottom of a 640x480 screen, as on the Xbox), `"pc"` (8 in, as Halo PC), `"auto"` (the default on PCs, Macs and Android: the Xbox's in a game alone, Halo PC's in split screen) or two numbers, `"24 18"` (8 to 48 from the sides, 8 to 36 from the top and bottom). Other than `"xbox"`, each split screen view is laid out in its own middle: its HUD sits the same distance in from all four of its edges, and its crosshair, aim, weapon and timer are in the view's middle, so every view looks the same. On the Xbox they sit a little off each view's middle, toward the screen's center, and `"xbox"` keeps that. This replaces `display.crosshair_position = "centered"`: a settings file with it is changed to `"retail"` (and `"xbox"` here to `"auto"`), and the log says so. Only what is drawn changes. Like Chimera's `chimera_safe_zones`. The consoles (the original Xbox, the Xbox 360, the Wii U, the Switch) keep `"xbox"` as their default: they play on TVs that overscan, where tighter margins can push the HUD off the picture. SAFE ZONES in Video Setup's INTERFACE: ON (`"xbox"`), SINGLE SCREEN (`"auto"`) or OFF (`"pc"`). |
| `display.mcc_hud_safe_zone` | `true` keeps an MCC map's HUD in `display.hud_safe_zone`'s frame, corners and edge centers alike, as a stock map's; `false` (the default) keeps MCC's own frame, nearer the edges. Desktop and Android. MCC SAFE ZONES in Video Setup's INTERFACE. |
| `display.first_person_weapon` | `false` hides your weapon and arms in first person; `true` (the default) draws them. Video Setup, View: Weapon Model. |
| `display.first_person_legs` | `true` shows your own body when you look down in first person: the legs and lower torso of your own character, with its colors and the same animations everyone else sees (standing, walking and running, strafing, crouching, jumping, melee). Your chest, arms and head are left out, and so is anything that would come right up against your view (crouched and looking down, the raised knee and thigh), so it never fills the screen. It's hidden in a vehicle's seat, zoomed in, in cutscenes, while dead, as the Forge monitor and in third-person views. In split screen each player sees only their own. It casts your shadow like everyone else's. `false` (the default) leaves it out, as on the Xbox. It turns itself off on maps that draw their own first-person legs: SPV3, and any map whose scripts pose objects that way. Two gaps: on such a map the check only kicks in once a script first poses something, so your legs can show for a moment at the start; and a map that builds legs into its first-person model without a script isn't detected, so there you'll see two pairs (turn the setting off for that map). Drawing only: the game, saved games and the network are the same either way. Video Setup, View: First-Person Legs, and the Guide. Not on the original Xbox, which draws first person as the retail game did. |
| `display.camo_weapon_fix` | `false` (the default) lets a wall close by cut away your camouflaged first-person weapon, as on the Xbox. `true` draws it in front of walls. Drawing only. Video Setup, Advanced: Camo Weapon Fix. Based on work by goatbutt and the OpenH1 team. |
| `display.plasma_sparks` | `false` (the default) leaves out the blue sparks off a live plasma grenade, as on the Xbox, which never drew them. `true` draws them, at any frame rate. Drawing only. Video Setup, Advanced: Plasma Sparks. Thanks to ugoboom for the idea. |
| `display.ray_tracing` | Ray-traced lighting, opt-in: `"off"` (the default) draws as the Xbox does; `"shadows"` the sun's shadows of characters, vehicles and props, in place of their projected ones; `"ao"` (SHADOWS + AO) and ambient occlusion and reflections. Traced with Vulkan ray queries beside the OpenGL renderer, on the same GPU, against the level's and the objects' own render meshes as they are drawn (animated); the lightmaps keep the level's own shadows. It needs the OpenGL renderer, 64-bit Linux and a GPU with `VK_KHR_ray_query` (AMD RDNA2 and later, NVIDIA RTX, Intel Arc). While bgfx draws, the setting keeps its value. In a network game no player, vehicle or projectile is made darker than `display.lighting_unit_floor` (0.8 by default). Live, no restart. config.toml only for now: its rows are parked until bgfx draws it. Drawing only: the game, its saves, replays and the network are as before. |
| `display.ray_tracing_quality` | What `display.ray_tracing` costs (RT QUALITY): `"high"` traces every pixel, four rays toward the sun and four of occlusion; `"medium"` one pixel of each 2x2 block a frame at 1280x800 (a different one each frame, brought up to full size by depth and normal after the accumulation over frames), two and two, and the reflected rays for half of those, only where the surface shines; the blocks are wider in a larger view (3x3 at 1920x1080), so that the cost does not grow with the pixels; `"low"` one pixel of each 3x3 block (4x4 at 1920x1080), one and one. The ambient occlusion fades out with distance sooner where the traced blocks are coarse (from about 20 world units at medium, 15 at low, 40 at high), so that far cliffs and ledges don't flicker. `"auto"` (the default) is medium on an integrated GPU (an APU) and high on others. Live, drawing only. |
| `display.gamma` | BRIGHTNESS: the picture on its way to the screen, raised to 1/gamma. `1.0` (the default) shows it as drawn, as on the Xbox; higher values lift the dark areas, up to `2.0`, and lower ones deepen them, down to `0.5` (values outside are clamped). The menu offers 1.0 to 2.0. The HUD changes with it, and so does a screenshot with bgfx. Desktop, the bgfx and OpenGL renderers; on the Xbox 360, its own present. Live, drawing only. |
| `display.glow`, `display.glow_intensity` | A bloom, opt-in: `"on"` gives lights, self-lit surfaces, plasma and muzzle flashes a soft glow; `"off"` (the default) draws as the Xbox does. `display.glow_intensity` is its strength, 0 to 4 (0.45 by default, a subtle glow; values outside are clamped; config.toml only). `"shafts"` (the sky's light streaked toward the sun, OpenGL) was retired in v0.9.3: where it was drawn (OpenGL on Windows, Linux and FreeBSD, 32-bit and 64-bit), a file that has it is asked once whether to use `"on"`; elsewhere it drew as `"on"` and the file is written so. On a map that draws its own OpenSauce post-processing (`display.opensauce_post_processing`), the glow is off there and the map's own bloom is drawn instead: OpenGL and bgfx (bgfx draws `"shafts"` as `"on"`). LIGHTING's Max turns it on (64-bit Windows and Linux, and 64-bit Android with the bgfx renderer). Live, drawing only. |
| `display.lighting_unit_floor` | `0.8` (0.5 to 1.0): the online brightness floor. In a network game `display.ray_tracing` never makes a player, a vehicle or a projectile darker than this, so nobody hides in a shadow only some machines draw. config.toml only. |
| `display.hdr`, `display.hdr_output` | One HDR row in Video Setup and the setup screen: OFF (the default), TONE MAPPED (`hdr = true`: the light past white is kept and rolled off, not clipped) or HDR DISPLAY (`hdr = true` and `hdr_output = true`: it is shown brighter than white on an HDR display, from the next start). The row reads the two settings, which stay in config.toml as they are. `hdr_output` without `hdr` does nothing, and the row shows OFF. TONE MAPPING and EXPOSURE show with HDR on; HDR BRIGHTNESS, HDR PEAK and HUD BRIGHTNESS with HDR DISPLAY. Desktop only. |
| `display.ragdolls` | `false` (the default) lays a dead body down with its death animation, as on the Xbox. `true`: a character killed plays its death animation and falls limp partway through it, as in Halo 2 and Halo 3: the ragdoll takes over from the animated pose as the body falls or meets a wall or the ground, and follows the animation for a moment so there is no pop. A body an explosion, a melee blow or a vehicle's hit throws into the air plays its airborne death animation as it flies, and goes limp when it hits the ground or a wall; one left on its feet goes limp at once. It comes to rest where it lands (rigid body ragdolls on Jolt Physics, made from each character's own model). Drawing only: the body, its hit boxes, saved games and the network are as before, and each machine simulates its own. Four fall at once at most, twelve are kept. If the physics runs out of memory, the bodies are laid down as on the Xbox and ragdolls stay off until the setting is turned off and on again; the game goes on. Video Setup, Advanced: Ragdolls, and the Guide. Desktop only (Linux, Windows, macOS, FreeBSD). The idea is from jojoxdk's Halo 1 MCC Box3D Physics Mod. |
| `display.opensauce_effects` | `true` (the default) draws the look an OpenSauce map carries, as SPV3's levels and menu do. Its post-processing: their tone mapping, visor, lens dirt, film grain, ambient occlusion, depth of field, reflections, motion blur, light shafts and bloom, as the map's own settings turn them on (OpenGL and bgfx). Its model shaders' normal maps, detail normal maps, specular maps and specular lighting, lit for each pixel, and its BSPs' directional lightmaps (bgfx; OpenGL draws them without). Only maps that carry them change; every other map draws as before. `false` draws them without, for performance: on a heavy level the post-processing can cost as much as the rest of the frame. OPENSAUCE EFFECTS on the MODS page of the Guide's SETTINGS and the setup screen's Settings. On the 64-bit Android app, bgfx (Vulkan) draws them too; OpenGL ES draws neither. It took the place of `display.opensauce_post_processing` and `display.opensauce_shaders` (until v0.9.3). While it isn't set, an older file with either of them `false` draws without the effects; nothing is written for it. |
| `display.developer_flames` | `true` (the default) shows a flame on the helmets of verified Chupathingy players in games on Delta, as Halo 2 did for Bungie's staff: blue for testers, red for developers, white for the project lead (one with more than one role shows the highest). It's made from the map's own flame sprite, lights what's around it a little in its color, and only shows on a player whose Delta name this game checked (bound to the game's host) and shows. Never in your own first-person view, on a camouflaged player or on a body. `false` hides them. Drawing only: nothing about the game changes, and nothing is sent. A player can turn their own off on their profile's Badges panel on the site. The Guide and the setup screen: Helmet Flames. Desktop and Android; the consoles don't show verified names yet. |
| `display.doors_block_light` | `true` (the default) stops a light behind a closed door from lighting your side of it, such as a plasma bolt in the next room. `false` lets it through, as on the Xbox. Drawing only. Set by LIGHTING (see Lighting below); config.toml only. |
| `display.lod_by_distance` | Models pick their level of detail by how far they are (on by default), so detail doesn't change, and small scenery doesn't show and hide, as you turn in place. `false`: as on the Xbox, by their depth on screen. Halo CE+ Xbox and Stubbs always draw as the Xbox. Drawing only. |
| `display.far_clip_distance` | How far the world is drawn: 1024 (the Xbox's) by default, up to 10000, for large maps that cut off in the distance. Drawing only. |
| `display.match_timer` | A multiplayer game's clock: `"off"` (the default), `"remaining"` (the time left, or the time played when there is no time limit) or `"elapsed"` (the time played). An older `true` still works as `"remaining"`. |
| `display.match_timer_position` | Where the clock goes: `"top"` (the default) or `"bottom_right"`, like later Halo games. |
| `display.player_names` | Names over players' heads: `"all"`, `"allies"`, `"enemies"` or `"none"` (the default, as on the Xbox). Only where the host allows them (`network.allow_player_names`). |
| `display.follow_camera` | After you die, watch a living player's view: `"off"` (the default, as on the Xbox), `"long_waits"` (only during a long respawn wait) or `"always"`. LB and RB, or Q and E, switch players. Only where the host allows it (`network.allow_follow_camera`). |
| `display.death_camera` | After you die in multiplayer: `"xbox"` (the default) moves the camera on to other players after 15 seconds, as on the Xbox; `"body"` keeps it on your body until you respawn. Only your own view. |
| `display.coop_scoreboard_stats` | `true` shows each player's kills and deaths on the network co-op scoreboard: the host counts the enemies each player kills, and a revert to a checkpoint keeps the counts. Off by default, since neither the Xbox nor Halo PC had a co-op scoreboard. A multiplayer game's scoreboard has kills, assists and deaths on Custom Edition, Halo PC and MCC maps, as Halo PC's does, with no setting; Xbox maps keep the Xbox's score and ping. CO-OP KILLS AND DEATHS in Video Setup's interface page. Based on OpenCE #956 and #966 by Guven and chester. |
| `display.auto_scoreboard` | Show the multiplayer scoreboard without holding its button: `"dead"` while you wait to respawn, `"always"` all game long. `"off"` (the default) shows it only while the button is held, as on the Xbox. |
| `display.kill_feed` | `true` (the default) shows every player's death in your HUD's messages, as Halo PC does: "Guven was killed by Chester", "Guven was killed by a vehicle", "Guven was killed by the guardians" (an AI enemy). Your own kills say whom you killed, with a multi-kill or a spree's line after it. `false` shows only your own kills and deaths. On Xbox maps (the Xbox's own, a pack's, Stubbs) it's off, as on the Xbox. In a network game the host can turn it off for everyone (`network.kill_feed`, OpenCE's message 114). KILL FEED in Video Setup's interface page and the Delta Guide's DISPLAY. Based on OpenCE #958 by Guven and chester. |
| `display.simple_colors` | In multiplayer games without teams, draw every other player red. Your own color and team games stay as they are. Off by default. Only your own view. |
| `display.join_screen` | While a game is joined or its map downloads, the loading screen with what is going on and B to cancel (on by default). `false`: a small panel over the game list. JOIN SCREEN in Network Setup. |
| `display.lobby` | The game lobby of the Chupathingy menus (on by default): the players with their teams and READY, the map and the host's menu, for a game you host or joined, for dedicated servers and for split screen, and a preview of a game under way before you join it. `false`: the Xbox's System Link and split screen screens, as the Xbox menus have them. |
| `display.xbox_loading_picture` | `true` (the default) shows the Xbox's own loading picture, `xbox_loading.tga` in your maps folder, and Chupathingy's when that file isn't there. `false` always shows Chupathingy's. On the Xbox 360 and the Wii U too; not on the original Xbox. |
| `game.unlock_all_levels` | `true` gives new profiles every campaign level. By default a new profile starts at The Pillar of Autumn, as on the Xbox. Profiles made by earlier versions had every level open; `profile_reset_campaign` in the console starts one over. |
| `game.weapon_tracking_fix` | `true` starts a new weapon with no tracked object. By default (`false`) a new weapon is tied to whatever object sits in the first object slot until one of its tracking triggers finishes, as on the Xbox. No stock weapon has a tracking trigger, so this only matters to maps that add one. |
| `game.h2_subtitles` | Halo 2 mode's Subtitles choice: `"auto"` (the default, Automatic), `"on"` or `"off"`. Cutscene lines show only when it's `"on"`. Set by the Subtitles screen in Halo 2's settings. Halo 2 builds only. |
| `game.h2_skulls` | Halo 2 mode's chosen skulls, from the EXTRAS on the Campaign screen, as one number: add `1` Envy, `2` Grunt Birthday Party, `4` Assassins, `8` Thunderstorm, `16` Famine, `32` IWHBYD, `64` Blind, `128` Ghost, `256` Black Eye, `512` Catch, `1024` Sputnik, `2048` Iron, `4096` Mythic, `8192` Anger and `16384` Whuppopotamus (`32767` is all of them). `0` (the default) is none. They play in campaign levels only. Halo 2 builds only. |
| `game.h2_blue_windshield` | `true` draws a Halo 2 vehicle's glass as earlier versions did, a blue sheet with the reflection added, in place of Halo 2's tinted glass. `false` (the default) is Halo 2's. From the next level. Halo 2 builds only. |
| `game.forge` | `true` (the default on the computers) turns on Forge, the layout editor of the multiplayer maps and the campaign missions (their AI characters): FORGE in the Multiplayer menu (the Chupathingy menus) opens its lobby, where you build a layout of a map or play a saved one as a game. Also the console's `forge` commands. Local games only. `false` leaves Forge out (the consoles' default). FORGE in the Delta Guide's SETTINGS; the Multiplayer menu's row comes and goes at once. See [forge.md](forge.md). |
| `game.forge_objects` | `512` (the default): the most objects and markers a Forge layout holds, 64 to 512. A layout of more places what fits and says how many it left out. A build with the console's limits (`--console-limits`) has `256`, at most 256. See [forge.md](forge.md). |
| `game.forge_ai` | `128` (the default): the most AI characters alive at once in Forge, 8 to 128. Past it, a character that should come back waits for room. A build with the console's limits has `32`, at most 32. See [forge.md](forge.md). |
| `game.forge_hold_to_delete` | How Forge's monitor deletes. `"off"` (the default) deletes at a press of Y or the delete key. `"controller"` deletes when the controller's Y is held half a second, with a bar over the crosshair that fills as it's held; the keyboard's key still deletes at a press. `"all"` holds both. Any other value is `"off"`. DELETE in the Forge menu's OPTIONS. See [forge.md](forge.md). |
| `game.forge_grab_range` | How far Forge's crosshair reaches to grab, copy or delete an object or marker: `"near"` (20 world units, about 60 m), `"medium"` (35 world units, about 105 m) or `"far"` (60 world units, about 180 m: the default). Walls and the ground still stop it nearer. Any other value is `"far"`. GRAB RANGE in the Forge menu's OPTIONS. See [forge.md](forge.md). |
| `game.forge_held_facing` | What Forge's monitor holds. `"keep"` (the default) keeps the facing it was grabbed with while the camera turns around it. `"view"` turns it with the camera (its yaw only), so it keeps facing the same way from you, until you turn it by hand (rotate mode, its angles in PROPERTIES, upright); then it keeps its own facing until you let go. Any other value is `"keep"`. HELD FACING in the Forge menu's OPTIONS. See [forge.md](forge.md). |
| `game.forge_full_list` | Forge's full object list (default `false`). On, the Forge menu lists every object the map's tags have (DEVICES and BIPEDS too), and OTHER MAPS brings vehicles, weapons, scenery and the rest in from the other maps in your maps folder (a Banshee on a campaign mission, a door from The Pillar of Autumn on Hang 'Em High). FULL OBJECT LIST in the Forge menu's OPTIONS. See [forge.md](forge.md). |
| `game.mods` | `true` (the default) plays the mods in the `mods` folder beside `assets_halo` (tag files over a map's sounds, as a resource pack; see [mods.md](mods.md)). Nothing happens while the folder is empty. Local games only. MODS FOLDER in Audio Setup and on the MODS page of the Delta Guide's SETTINGS. |
| `lua.scripts` | CHIMERA SCRIPTS on the MODS page. `true` (the default) runs Lua scripts made for Chimera: yours, from `chimera/lua` in the data folder (laid out as Chimera's, so a Halo PC `chimera\lua` folder can be copied over) or `lua`, and a map's own script (Bigass has one). They run sandboxed; `.dll` plugins never load. `false` runs none, except SPV3 mode's own. An older file that had it off is asked once. See [chimera-lua.md](chimera-lua.md). Desktop and the 64-bit Android app. |
| `lua.twiddlings` | `true` (the default) lets those scripts read and change the game's memory, translated from Halo PC's addresses. `false` makes every read 0 and refuses every write. Desktop and the 64-bit Android app. |
| `audio.volume`, `audio.music_volume`, `audio.effects_volume` | Volumes, from 0.0 to 1.0. |
| `audio.loudness` | `"xbox"` (the default) plays sound at the original Xbox's level, half of the mix; `"louder"` plays it 6 dB louder, as before 0.9.2. An older settings file is asked once. Audio Setup and the Delta Guide's SETTINGS: Loudness. |
| `audio.device` | The output the sound plays on, by name (Audio Setup lists them); `"default"` follows the system's default output. |
| `audio.channels` | `"auto"` follows your output (5.1 on a 6-channel device, 7.1 on 8, else stereo); `"stereo"`, `"5.1"` or `"7.1"` set it. Desktop only; read at start. |
| `audio.spatial` | 3D sound. `"headphones"` (the default): the Xbox's own, its HRTF as measured on an Xbox (a sound behind or above you is told from one ahead) and its reverb, on headphones or TV stereo. `"reverb"`: the reverb, with 3D sounds panned left and right, for speakers. `"auto"`: headphones when the output's name says headphones, else reverb. `"off"`: neither. `"hrtf"`: the HRTF without the reverb. Surround output has the reverb alone. An older file's `audio.hrtf` and `audio.reverb` count while it isn't set; picking 3D AUDIO comments them out. |
| `audio.voice_chat` | Voice chat: `"push_to_talk"` (the default: hold V, or the D-pad right), `"open_mic"` or `"off"`, which also hears nobody. The microphone opens only when you first talk. Voice goes through the game's host and is never recorded. Push to talk is the default since 0.9.3 on computers and Android; an older file is asked once. The consoles have no voice chat. VOICE CHAT on the SOUND page of the Delta Guide's SETTINGS. |
| `audio.voice_channel` | The channel you talk on: `"party"`, `"team"` (the default), `"proximity"` (players near you, who hear you from where you stand) or `"everyone"` (only where the host allows it). B, or the D-pad left, switches it. |
| `audio.voice_volume`, `audio.voice_volume_party`, `_team`, `_proximity`, `_everyone` | Voices' volume, and each channel's, from 0.0 to 2.0. A channel at 0 is off: the host sends you none of it. |
| `audio.voice_input_device`, `audio.voice_open_mic_level`, `audio.voice_positional` | The microphone, by its system name (empty for the system's; the setup screen's Audio tab lists them as MICROPHONE), how loud you must be for open mic to send, and whether proximity voices use the game's 3D sound (else a plain pan and fade). |
| `display.voice_speakers` | Show who is talking in voice chat, small, at the top right (on by default). Your own channel shows there while you talk either way. |
| `audio.hit_sounds` | `true`: a short tone when your shot hits another player in multiplayer, as Halo PC had. `false` (the default) is the Xbox's: none. The tone is the map's own "ting"; on maps without one (the Xbox's), the ting from your own Custom Edition `sounds.map` in `assets_halo/ce`, else Halo PC's own `sounds.map` in `assets_halo/pc`, else `audio.hit_sound_file`, else none. Audio Setup: Hit Sounds. |
| `audio.hit_sound_file` | A sound file (WAV 16-bit PCM, or Ogg Vorbis, any length; its first 2 seconds play) for hit sounds on maps without a ting, when neither Custom Edition's `sounds.map` (in `assets_halo/ce`) nor Halo PC's (in `assets_halo/pc`) is there. A name alone means a file in `data/sounds` next to the maps folder. Empty (the default): none. |
| `audio.doppler` | Moving sounds shift in pitch as on the Xbox (on by default). |
| `input.mouse_sensitivity`, `input.invert_mouse` | Mouse aim. |
| `input.keyboard_prompts` | Button prompts follow the device you used last: keys after the keyboard or mouse, as Halo PC did, and buttons after a controller. This setting is no longer in the menus; `false` keeps the controller's buttons everywhere. |
| `input.button_style` | The buttons prompts show: `"auto"` (the default: the controller you use), or one style for every controller: `"duke"` (the original Xbox controller's), `"xbox"`, `"xbox_360"` (the Xbox 360 controller's), `"xbox_slim"` (the original Xbox's Controller S: the 360's face buttons with its own white and black buttons, Start and Back), `"playstation"` or `"switch"`. The 360 and Slim buttons are chester's redraws. The keyboard shows its keys. The Xbox menus show their own. BUTTON STYLE in Video Setup's INTERFACE and the Delta Guide's SETTINGS. |
| `input.button_look` | The menus' and the Guide's buttons: `"gem"` (the default), `"flat"` or `"dark_gems"` (the Duke's face buttons as the menus' own A, B, X and Y). MENU BUTTONS in Video Setup's INTERFACE and the Delta Guide's SETTINGS. |
| `input.hud_buttons` | The buttons in a game's prompts ("Hold X to pick up"): `"classic"` (the default: the map's own) or `"hd"` (the style's flat buttons). HUD BUTTONS, beside MENU BUTTONS. |
| `input.raw_hid` | Android only. `false` (the default): controllers come through Android, as in any other app. `true`: the game reads USB controllers itself, straight over USB through SDL's own drivers, at the controller's own rate instead of after Android's input system. Android asks each time a controller is plugged in, and while the game runs it holds that controller, so other apps don't see it. Off by default because of that prompt and hold. Xbox, PlayStation, Switch Pro and 8BitDo controllers, and other Xbox-style pads. Bluetooth controllers don't change. config.toml only; read at start. |
| `controls.*` | Every key: `controls.jump = "Space"`, or two at once, such as `"F, Mouse 4"`. |
| `controls.walk` | A walk key for the keyboard: held, you move at half speed, as a stick pushed halfway. Empty (the default) is none. Controls Setup: Walk. |
| `controls.delta`, `controls.delta_button` | The key that opens the Delta Guide: `"F3"` (on a Mac, F3 or the backslash key). OPEN KEY in the Delta Guide's SETTINGS. A controller's Guide button opens it too, unless Steam or the Xbox Game Bar takes that button. In the Halo 2 / Halo 3 build, holding **Back and Start** together for a second opens it too, in a game or the menus (neither button reaches the game while both are held, so Start never pauses; `HALO_DELTA_BACK_START=0` turns it off). |
| `controls.push_to_talk`, `controls.voice_channel` | Hold `"V"` to talk in voice chat, and press `"B"` to switch the voice channel. |
| `controls.screenshot` | The screenshot key: `"F9"` by default, and Print Screen always works too. Screenshots go to `screenshots/` beside `assets_halo`, named after the map and the time. Desktop only. |
| `controls.capture_buttons` | `true` lets a controller take screenshots and clips too: its Share button, or Back and the right stick together, takes a screenshot, and Back and the left stick saves a clip. Off by default. |
| `clips.enabled`, `clips.seconds`, `controls.clip` | `clips.enabled = true` keeps the last `clips.seconds` (30 by default, 5 to 120) of the game, picture and sound, in memory, and `controls.clip` (`"F10"`) saves them as an MP4 in `clips/` beside `assets_halo`. Off by default; when off it costs nothing. Read at start. Desktop only. CLIPS and CLIP LENGTH under Settings > GAME (the Guide's and the setup screen's) change the first two. On Linux, clips are H.264 where the GPU's driver has an encoder through VAAPI (Intel's and AMD's have one, with libva installed); without one they are encoded in software as MPEG-4, which Discord and browsers don't play. |
| `films.record`, `films.keep` | `true` (the default): each Halo 1 game this computer runs alone (split screen, or one you host with bots and no other machine in it) is recorded as a film in the save folder's `films/`. The `films.keep` (25) newest are kept, the oldest deleted first. A game you joined is the host's and is not recorded here. `false` records nothing. The recorder only reads the game: it plays the same with films on or off. Read at start. See [films.md](films.md). |
| `controls.forge_*` | Forge's monitor's keys, used only while you fly as the monitor (so they can share keys with the game's): `forge_up` (`"Space"`), `forge_down` (`"Left Ctrl, C"`), `forge_fast` (`"Left Shift"`), `forge_grab` (`"Mouse Left"`), `forge_rotate` (`"Mouse Right"`, held), `forge_nearer` and `forge_farther` (`"Wheel Down"`, `"Wheel Up"`), `forge_copy` (`"F"`), `forge_delete` (`"Delete, X"`), `forge_upright` (`"U"`), `forge_speed` (`"Q"`), `forge_nudge` (`"N"`), `forge_menu` (`"E"`) and `forge_monitor` (`"M"`, monitor or Spartan). The movement keys fly and the mouse looks. Desktop only. See [forge.md](forge.md). |
| `network.browser_url` | The game list Online Games shows (stats.chupathingy.org). |
| `network.networks_trust`, `network.networks_block` | Other networks whose players show as verified, as `Name:domain` (in a narrow column, the name and a `:`). By default a game checks the names of its own network (chupathingy.org) and the networks in the signed list of networks. The signed list isn't out yet, so for now that's chupathingy.org alone, plus any networks you add here. `networks_trust` adds networks of your own, for private or test networks: each a domain and 1 to 4 root keys of 64 hex digits, separated by spaces, and networks separated by commas (`"example.org <key> <key>"`), 16 at most. `networks_block` takes domains you don't want checked, separated by commas; your own network can't be removed. Both empty by default. config.toml only. Desktop, Android and the dedicated server. |
| `network.copy_to_clipboard` | `false` (the default) leaves the clipboard alone; `true` puts the invite link of a game you host on it. The log shows only the start of the link (a dedicated server's log shows all of it). COPY INVITE LINK in Network Setup. |
| `network.host_public` | Whether games you host are listed for everyone (true, the default) or only joinable by invite (false). Anyone with a game's invite can find the host's internet address, and a listed game's invite is public: see [privacy.md](privacy.md#your-internet-address). |
| `network.direct_ip_host` | `false` (the default): games you host answer game searches from your local network and internet play only. `true`: they also answer searches from internet addresses, no more than four answers a second, so a player who joins by your address (DIRECT IP, `connect`) finds your game at once. Off, that player still joins, after about 5 seconds. DIRECT IP HOST in the setup screen's Network settings. |
| `network.keep_parties_together` | In team games you host, put a party's players on one team when the teams stay even. On by default. |
| `delta.follow_leader` | When your party's leader goes to a game: `"ask"` (the default) gives you a few seconds to stay and then follows, but in a game you stay unless you press join; `"always"` follows when the seconds run out, in a game too; `"never"` doesn't offer it. Also FOLLOW LEADER in the Delta Guide's PARTY. |
| `network.allow_player_names`, `network.allow_follow_camera` | In games you host, let players turn on names above heads and the follow camera. Both off by default, as on the Xbox. |
| `network.late_join_hold` | In games you host, players who join a game in progress watch through the follow camera until the next game starts. Off by default: they spawn at once, as Halo does. |
| `network.host_migration` | Halo 3 games a player hosts: when the host leaves or is lost, another player's machine takes the game over and it goes on, with the same players, scores, clock and objects. On by default; off, the game ends when the host leaves. A host with it on tells its players each other's addresses, and a player with it on can become the host. The host's bots go to the new host, and the lobby and the scores screen move the same way. LAN games only for now. In the settings menu as HOST MIGRATION. |
| `network.item_respawn` | In games you host (and games you play alone), the seconds between weapon and powerup respawns, from 1 to 600. `0` (the default) keeps each map's own times, as on the Xbox. Only the host places items, so every player gets it, whatever game they play on. |
| `network.host_spectates` | In network games you host, your players watch through the follow camera and never spawn: a neutral host without a dedicated server. Off by default. Nothing is sent, so every player can join as usual. |
| `network.air_turn_aim` | In games you host (and games you play alone), a shot fired while turned around in mid-air goes where you aim: the "180 glitch" fixed. Off by default: the shot leaves at an angle, as on the Xbox. Players who join your game play by your setting, not their own. It also lifts aim holding on the ground (during some animations). Only players on a Chupathingy build that knows the rule get the fix; OpenCE, Custom Edition, console and older players fire as on the Xbox, though your game draws their turned shots as fixed (hits still follow their own game). |
| `network.voice`, `network.voice_team`, `_proximity`, `_everyone`, `_party`, `_lobby`, `network.voice_range`, `network.voice_kbps` | Voice chat in games you host: relayed at all (on), the channels players may talk on (team, proximity and party on, everyone off), everyone heard in the lobby (on), how near is near (15 world units) and the quality (24 kbps). Higher quality uses more of your upload. |
| `mpbots.count` | Computer players (bots) in a split screen game, or a system link game you host: `0` (the default, none) to `15` join its lobby with you, as far as the game has room. In a game you host, the bots fill the slots that are left, so `15` fills a 16 player game. A full game takes no one else, so set fewer bots to leave room for people. As people leave, bots come back. BOTS in GAME SETUP and the lobby of a game you host, the Delta Guide's GAME page and the setup screen's NETWORK tab. Players on other machines see the bots as ordinary players; Chupathingy players whose game agreed to Delta's `platform` with yours see them marked BOT. A game with bots counts for nothing: Delta Stats and the game list leave it out. Desktop and Android, and the original Xbox in a build with the bots: a host's only, on a 128 MB console. A 64 MB console says "Bots need a 128 MB console" in its lobby and plays without them. |
| `mpbots.public` | Bots in the public internet games you host too (the ones anyone may join from the game list). Off by default: bots stay in split screen, system link and private games. |
| `mpbots.dedicated` | Bots on a dedicated server too: `mpbots.count` of them wait in its lobby and play, a slot kept free for the next person, one leaving as each person joins. The game list and the server's status count people alone, and a server with only bots waits as an empty one does. Off by default. Never on a matchmaking server. |
| `mpbots.skill`, `mpbots.teams`, `mpbots.vehicles`, `mpbots.routes` | How the bots play. Skill: `"easy"`, `"normal"` (the default), `"heroic"` or `"legendary"`, scaled as Halo CE's difficulty scales its AI. Teams, in a split screen team game: `"even"` (the default) evens the teams, `"against"` puts every bot on the other team. Vehicles: `true` (the default) lets them drive and ride the map's vehicles. Routes: `"direct"` (the default), `"lanes"` (attackers flank down the side lanes) or `"mixed"`. |
| `network.team_change` | Team changes in team games you host: `"off"` (the default: players keep their team, as on the Xbox), `"balanced"` (a change is allowed while no team ends up more than `network.team_change_margin` players ahead, 1 by default) or `"allow"`. |
| `network.coop_enemies_mode` | Extra enemies in online co-op you host: `"none"` (the default: as many as the Xbox had, the same as alone), `"per_player"` or `"multiplier"`. A file an older version wrote, with this line left commented out (it followed `"per_player"` then), gets `coop_enemies_mode = "per_player"` written once at the first start, with no question, so your co-op stays as it was. A file that names a value keeps it. The dedicated server is left as it is. |
| `halo2.gameplay` | Halo 2 mode's multiplayer numbers: `"xbox"` (the default) plays the Xbox's last title update's (the battle rifle's spread, the grenades' fuses and blasts, melee, magnum, SMG and brute shot damage, the stationary gun's size, Beaver Creek's teleporter exits) on Xbox and MCC maps alike. MCC's multiplayer maps have those numbers already; an Xbox map gets them as it loads, as the update did. `"disc"` plays the Xbox disc's numbers, from before any update, on both. The campaign is the disc's either way, as it was on the Xbox. From the next map. Set it as the host has it. The map files are never changed. Aim assist on a Halo 2 level is the Xbox's either way, with no setting: it picks its target as Halo 2 does (vehicles and their riders too, and a character's head and body targets) and, on foot, bends the shot toward it without Halo 1's limit; `HALO_H2_SPEC_AIM_SEARCH=0` and `HALO_H2_SPEC_AIM_BEND=0` bring back the earlier, Halo 1 style aim assist for testing. Halo 2 builds only. |
| `halo2.menus` | Which of your Halo 2 files the **Halo 2** row on PLAY plays, when both sets are here: `"xbox"` (the default) or `"mcc"`. With one set here, that one plays and the setting isn't shown. HALO 2 MENUS in Settings. At the next start. Halo 2 builds only. |
| `halo3.menus` | The same for **Halo 3**: `"xbox360"` (the default) or `"mcc"`. HALO 3 MENUS in Settings. Halo 2 builds only. |
| `halo3.front_end` | **Halo 3**'s menus: `"auto"` (the default) shows Halo 3's own front end where your files have the Xbox 360's mainmenu.map, else Chupathingy's own (MCC's files have none); `"chupathingy"` shows Chupathingy's own with any files; `"basic"` the earlier plain menus. MENU STYLE in Halo 3's Settings. At the next start. Halo 2 builds only. |
| `halo3.menu_background` | Behind Chupathingy's own Halo 3 menus: `"level"` (the default) a live multiplayer level of your files, loaded as the menus' map, the camera turning slowly over it, and after a game the views it showed, so the menus are back at once; `"live"` the level every time (made again at each return to the menus); `"still"` the level held still; `"plain"` no level. `halo3.menu_background_map` names the level (a map file's name, as `"guardian"`); empty, the open-air level last played, else the first in your files. Halo 2 builds only. |
| `halo3.films_record` | `true` (the default): each Halo 3 and ODST game this computer runs (one you host, or a local one) is recorded as a film, as Halo 3 did, in the save folder's `halo3/films/recent` (`halo3odst/` for ODST). The 25 newest are kept. A game you joined is the host's and is not recorded here. `false` records nothing. A film plays only on a version with the same game rules: one recorded before 0.9.3b, or before a later change to how Halo 3 plays, shows in the Theater as recorded by another version of the game. Halo 2 builds only. |
| `halo3.film_play` | A film to play back, by its path: the game it recorded is hosted again with its players, and each tick plays the film's actions. For tests until Theater can play films. Halo 2 builds only. |
| `halo3.film_verify` | With `halo3.film_play`: the game quits at the film's end, with exit code 0 when it stayed in sync with the film and 3 when it did not. `false` (the default). Halo 2 builds only. |
| `halo2.materials` | How a Halo 2 level's materials are drawn: `"full"` (the default, as Halo 2 draws them) or `"cheap"`. Changes at once. Halo 2 builds only. |
| `halo2.shadows` | Objects' shadows on a Halo 2 level: `"full"` (cast from the level's sun, as Halo 2's are), `"cheap"` (as the Xbox draws Halo's), `"stencil"` (full's shadows drawn as hard stencil shadow volumes: STENCIL SHADOWS in Settings; computers, not on the OpenGL renderer) or `"off"`. Empty (the default) is `"full"` on computers and `"off"` on Android and the Vita. Changes at once. Halo 2 builds only. |
| `halo2.physics` | Whether a Halo 2 level's crates and other loose objects move: `"full"`, `"reduced"` (fewer at once) or `"off"` (each stays where the level puts it). Empty (the default) is `"full"`, `"reduced"` on the Vita. Changes at once. Halo 2 builds only. |
| `halo2.physics_engine` | A test of Rukus, our physics module, in Halo 2: `"rukus"` puts the hulls of the Warthogs, the Scorpion, the Ghost, the Spectre and the Wraith on it, under Halo 2's own handling. `"classic"` (the default) plays them as before. In a game you join, the host's choice is used. From the next map. Halo 2 builds only. |
| `halo2.player_models` | `true` turns on the player models found in the maps folder. `false` (the default) plays every player as the Spartan. From the next start. Halo 2 builds only. |
| `network.hit_line_of_sight` | Hits through walls are checked and logged; refused only when this is `true`. `false` (the default): in games you host, a hit that looks like it went through a wall still counts, and the host writes one line about it to its log. `true`: those hits are refused. The shot or the explosion needs a clear line to its target. The check still misjudges some good shots, so it stays off until it is reworked. |
| `network.late_join_wait` | `5` (the default): in games you host, how many seconds a machine that joins a game in progress waits after its first player is in, so the players on its other controllers can join too (split screen). 0 to 30; it starts sooner when the machine has four players, or as many as it said it has (a Chupathingy machine with one controller starts at once), and at once for an OpenCE machine or a Custom Edition player, who have no split screen partners to wait for. `0` starts it at once. |
| `network.lobby_start` | In the game lobby of a game you host: `"button"` (the default) holds the countdown until you choose START GAME; `"auto"` lets it run by itself once enough players are in, as the Xbox's lobby does. |
| `network.lobby_timeout` | `30` (the default): in games you host, how many seconds a player in the lobby who has the map may go silent (their game frozen, or their network gone) before they're dropped, so they don't hold a place or the countdown. A player still getting the map ready, or loading once the countdown is over, isn't dropped for it. `0` never drops them. |
| `network.pregame_load_timeout` | `90` (the default): in games you host, how many seconds after the lobby's countdown ends the game waits for a player whose map hasn't loaded. Then that player is dropped and the game starts without them, so one stuck machine can't hold the lobby. `0` waits for ever. |
| `network.ce_servers` | `false` (the default). Experimental: `true` lets the console's `ce_connect <address>[:port]` join a Halo Custom Edition 1.0.10 server (port 2302 if none), and `ce_disconnect` leave it. Not finished: no menu yet, and so far you see the map, chat and the message of the day; the rest of the game comes in later steps. Desktop only. |
| `network.map_share`, `network.map_share_upload` | `true` (the default): a player who joins without your Custom Edition map and asks gets it from you, the map file alone, over TCP port 5153, at most `network.map_share_upload` KB a second (`1024`; a game you host from the menus sends 256 unless you set it). A dedicated server's game and a game you host from the menus alike. The first time a game you host from the menus would share, it asks once (Share maps / Don't share); "Don't share" sets it to `false`. A `config.toml` that sets it keeps its value. `false`: your game doesn't hand out its map. Refer to "Map sharing" in [port/linux/README.md](../port/linux/README.md#map-sharing). |
| `network.map_downloads` | A missing Custom Edition map from the community map repositories when you join, and a playlist's missing maps from its verified map set: `"ask"` (the default), `"always"` or `"never"`. MAP DOWNLOADS in the network settings. An older file's `network.playlist_downloads` still counts for playlists while this isn't set, and the stricter of the two while both are, until MAP DOWNLOADS is chosen again; new files don't have it. See [docs/maps.md](maps.md) and [docs/playlist-maps.md](playlist-maps.md). |
| `network.map_downloads_from_host`, `network.map_downloads_from_host_limit` | `"ask"` (the default): the first time a missing Custom Edition map would come from the game's host, the game asks once, Allow or Don't allow, and writes `"always"` or `"off"`. Set to `"ask"` in `config.toml`, it asks each time. `"always"` doesn't ask; `"off"` never takes a map from a host. A file that already names `"off"` keeps it. Maps from hosts come straight from them, not from us, and we haven't checked them. The host comes after HaloNet and Chupathingy maps. The file waits in `assets_halo/quarantine` until it passes quick checks and the blacklist. The limit is the largest map taken from a host, in MB (`512`, 16 to 768). No map comes from a host until the blacklist is loaded. Refer to "From the host" in [docs/maps.md](maps.md). Desktop and Android. |
| `network.host_cheats` | `false` (the default): while others are in a public internet game you host, your console can't change the game (no cheats, objects or game speed; kick, ban and display commands still work) and cheats set earlier are turned off. `true` allows them, and Online Games shows "Host cheats on" for your game. LAN, private and password games always allow them. |
| `network.host_console_objects` | How many objects your console and cheats can make in each network game you host (`cheat_all_vehicles`, `object_create` and the like). Past it they're refused. 32 by default, 8 while an original Xbox is in the game; `0` means no limit. Objects the map's own scripts make don't count. |
| `network.hit_line_of_sight_halo2` | `true` (the default): in Halo 2 games you host, hits through walls are refused, whatever `network.hit_line_of_sight` says. `false`: Halo 2 games follow `network.hit_line_of_sight`. Halo 1 and Halo 3 games don't read it. |
| `network.max_machines_per_address` | In games you host, the most machines that may join from one internet address (1 to 16). `0`, the default, means no limit. A machine past it is told there are too many players from its address. Players on your local network are never limited. Dedicated servers have their own setting, 8 by default. |
| `network.tunnel_port` | The UDP port for games you host, to forward on your router: 2302 by default (the next free one up to 2306 if 2302 is taken). A port you set here is used as is, also when you join; if the system won't give it (another program has it, or it's under 1024, which Linux keeps for administrators), the log says why and the game picks a port for that run. `0` picks a new port each run, as versions before 0.8.1b did. |
| `network.public_address` | A host setting, empty by default. For a host whose players come in through a relay or tunnel: the address they reach it at, as `host` or `host:port` (the port defaults to `network.tunnel_port`). Games you host advertise it in place of the address STUN finds. Joining someone else's game works as usual. |
| `network.announce` | The OpenCE network version your hosted games announce. `"latest"` (the default) follows the newest the signed table proves, so OpenCE's newest players see your games. A number pins it. |
| `update.auto` | Whether the game looks for updates when it starts. |
| `update.channel` | Which builds the game updates to: `"release"` (the default), `"testing"` or `"nightly"`. See [Update channels](install.md#update-channels). |
| `update.offer_64bit` | 32-bit Windows build: whether to offer the 64-bit build on 64-bit Windows. "Keep 32-bit" turns it off. |
| `paths.data`, `paths.saves` | Where the maps and the saves are, if not the usual place. |
| `paths.logs`, `paths.cache` | Where the logs and the cache go, if not the usual place ([Where your files go](install.md#where-your-files-go)). |
| `paths.steam_api` | A `steam_api` library for the MCC Workshop's Steam app link to use. Empty uses MCC's own on Windows. Signed Mac builds ignore it: the Steam app link is off there, and subscribing opens the item's page in Steam. |

More settings with a row in the menus. The row is named first.

| Row | Setting | What it does |
| --- | --- | --- |
| VEHICLE FOV | `display.vehicle_field_of_view` | The field of view in a vehicle's seat, 50 to 120. `0` (the default) keeps the game's own. Video Setup's VIEW. |
| VIEWMODEL FOV | `display.viewmodel_field_of_view` | The weapon's field of view, 50 to 120. `0` (the default) uses `display.field_of_view`. Video Setup's VIEW. |
| RETICLE FOLLOWS FOV | `display.reticle_scales_with_fov` | Sizes the reticle to the field of view, so it matches the weapon's spread. On by default. Video Setup's VIEW. |
| SOFT SHADOWS | `display.shadow_filtering` | Soft object shadow edges, as on the Xbox (on by default). Off draws them sharp. Video Setup's ADVANCED. |
| CONSOLE | `display.console_style` | The console (the ~ key): `"dropdown"` (the default), a panel that slides down, or `"classic"`, the Xbox's lines at the bottom. Video Setup's INTERFACE. |
| PLAYER NAME SIZE | `display.player_name_scale` | The size of names over heads, 0.25 to 4 (1 by default). |
| SCOREBOARD LAYOUT | `display.scoreboard_team_layout` | A team game's scoreboard: `"teams"` (the default, a column each) or `"score"` (everyone in order of score). |
| SCOREBOARD ICONS | `display.scoreboard_icons` | Platform logos and the Delta mark on the scoreboard (on by default). Off shows names and scores only. |
| POWERUP TIMERS | `display.powerup_timers` | The seconds left on your camouflage, overshield and full spectrum vision. Off by default. |
| PING METER | `display.ping_meter` | Your ping at the top right in a network game. Off by default. |
| NET INFO | `display.net_info` | Under the ping in a network game: the host's updates lost, your game traffic up and down, and your NAT type. Off by default. |
| HDR SETUP's rows | `display.hdr_tone_mapping`, `display.hdr_exposure`, `display.hdr_paper_white`, `display.hdr_peak`, `display.hdr_ui_nits` | TONE MAPPING (`"neutral"` by default), EXPOSURE, and for an HDR display HDR BRIGHTNESS, HDR PEAK and HUD BRIGHTNESS in nits (0, AUTO, asks the display). Desktop only. |
| METAL HUD | `display.metal_hud` | Apple's Metal Performance HUD over the game, with the Metal renderer. Off by default. Mac only; read at start. |
| RESOLUTION | `display.resolution`, `display.resolution_limit` | The fullscreen resolution on a computer (`"native"` by default). On Android, `resolution_limit` is how many lines the game draws (`"480"` by default). |
| TOUCH CONTROLS | `input.touch_controls` | Android only: `"auto"` (the default) shows them when no controller is connected, or `"on"` and `"off"`. |
| SPEAKERS, BUFFER SIZE, RESAMPLING | `audio.channels`, `audio.buffer_frames`, `audio.resampling` | Audio Setup on the setup screen. The buffer is in sample frames (512 by default on computers); raise it if the sound cuts out. Resampling is `"xbox"` by default, or `"sinc"` or `"linear"`. |
| INTERNET PLAY | `network.online` | Host and join games over the internet. On by default. Network Setup. |
| ONLINE SERVICE | `network.service` | Where the online services come from: `"delta"` (the default) or `"ogh_live"`, for the games OGH.Live covers. OGH.Live isn't available yet, so the row shows only with `debug.service_choice` on. Halo always uses Delta. See [delta/services.md](delta/services.md#online-service-providers). Network Setup. |
| UPNP PORT FORWARDING | `network.allow_upnp` | Ask your router to forward the internet play port. On by default. |
| JOIN FROM CLIPBOARD | `network.join_from_clipboard` | An invite link on the clipboard when the game comes to the front: `"never"` (the default), `"ask"` or `"always"`. Network Setup. |
| PROTOCOL | `network.protocol` | `"auto"` (the default) uses Delta where it can and OpenCE otherwise; `"opence"` uses OpenCE only. Setup screen. |
| CHAT, SHOW CHAT, WORD FILTER, STREAMER MODE | `chat.enabled`, `chat.show`, `chat.filter`, `chat.streamer_mode` | Text chat (on by default; T talks to everyone, Y to your team), whose lines you see (`"all"`, `"team"` or `"off"`), blocked words (`"mask"` stars them out, the default, `"hide"` or `"show"`) and streamer mode (others shown by their team's name; off by default). Network Setup's CHAT. |
| DISCORD, DISCORD SERVER NAME, DISCORD INVITES | `discord.presence`, `discord.show_server_name`, `discord.show_join` | What Discord shows (`"full"`, `"minimal"` or `"off"`), the game's name there, and Join for Discord friends. All on by default. Network Setup's PRIVACY. Desktop only. |
| STEAM ACCOUNT, WORKSHOP FOLDER, WORKSHOP MAPS, MAPS WHEN JOINING | `game.workshop_steam`, `paths.steam_downloads`, `game.workshop_maps`, `network.workshop_downloads` | The MCC Workshop: the Steam link (off by default), where its items go (`steam/` in the data folder), listing the maps Steam itself installed (off by default), and a joined game's missing Workshop map (`"ask"`). The Delta Guide's GAME page. Desktop only; the Android app signs in to Steam with the game's own client and has no such setting. See [mcc.md](mcc.md). |
| MISSION ORDER | `game.mcc_campaigns` | MCC campaign manifests for mission order. Off by default. The Delta Guide's GAME page. |
| MOTION BLUR, BLUR AMOUNT, WEAPON FORWARD, WEAPON RIGHT, WEAPON UP | `display.opensauce_motion_blur`, `_motion_blur_amount`, `_weapon_forward`, `_weapon_right`, `_weapon_up` | OpenSauce maps only: motion blur (off by default; amount 0 to 5) and where your weapon sits (-1 to 1 world units; 0 is the map's own). The MODS page of the Delta Guide's SETTINGS. |
| CONFIRM BUTTON, RUMBLE | `delta.confirm_button`, `delta.rumble` | The Guide's pick button, `"bottom"` (A, the default) or `"right"` (as on Nintendo's pads), and a buzz when a press does nothing (off by default). The Guide's GUIDE page. |
| SHOW IN MENUS | `delta.menu_item` | DELTA on the main menu and the Multiplayer menu. On by default on Android, off elsewhere. |
| NOTIFICATIONS IN GAME, FRIEND ONLINE ALERTS | `delta.notify_in_game`, `delta.notify_online` | The Guide's notifications during a game, and when a friend comes online. Both off by default. |
| SHOW WHEN I'M PLAYING | `network.share_presence` | See [privacy.md](privacy.md#showing-that-youre-playing). On by default. |
| SHARE MY PROFILE | (the site's) | Your profile page on chupathingy.org is public: the site's "Public service record" switch, on unless you turn it off. In games a signed-in player always shows by their verified name, plate and unlocks. Delta Profile > Privacy. Until 0.9.3b this was `network.share_profile`, which an older `config.toml` loses on its next start. See [privacy.md](privacy.md#your-verified-name-in-games). |

Settings you leave at their default follow each new version's default, so
leaving the file alone is always safe. When a new version changes a default
you were using, the game asks you once whether to take the new one or keep
yours. Every setting can also be given as an
environment variable for one run (the file lists each one's name), which
overrides the file.

Every setting, with its environment variable and default, is in [port/linux/README.md](../port/linux/README.md#settings).

## Kept on the site

Some rows of Delta Profile's PRIVACY are your Delta profile's, not
`config.toml`'s. They show once your copy is linked, and a change goes to
the site, so it follows you to every device. The FRIENDS page has these:

| Row | Values | What it does |
|---|---|---|
| APPEAR OFFLINE | NO (the default), YES | Show as offline to your friends. |
| FRIEND REQUESTS FROM | EVERYONE (the default), FRIENDS+ (your friends' friends too), NOBODY | Who can send you friend requests. |
| WHO CAN JOIN ME | FRIENDS (the default), ANYONE, INVITE ONLY | Who can join your game from Delta. |
| SHOW MY STATUS TO | FRIENDS, FRIENDS+CLAN (the default) | Who sees when you're on and what you play. |
| MY GAME ON MY PAGE | FRIENDS (the default), EVERYONE | Who sees your game on your profile page on the site. With FRIENDS, people who aren't your friends see nothing about what you play. The site's privacy panel has the same choice. Nothing the game sends changes: the site decides who sees it. |

## Shadowrun

These are on the SHADOWRUN page of the Delta Guide's SETTINGS, which shows
while Shadowrun is loaded. Desktop only. In a network game the host's
setting is played where it changes the game. See [shadowrun.md](shadowrun.md).

| Row | Setting | Default | What it does |
| --- | --- | --- | --- |
| VERSION | `shadowrun.version` | `"complete"` | Which Shadowrun: COMPLETE (the builds' content in one game), or one build as it was: 2004, 2005 or R6. |
| HUD | `shadowrun.hud` | `"2005"` | The HUD: `"2004"` or `"2005"`. |
| WHEEL | `shadowrun.wheel` | `"2004"` | The item wheel: `"2004"` (names), `"2005"` (the pentagon of icons), or one of the 2005 build's assignment schemes. |
| BUY MENU | `shadowrun.buy_menu` | `"2005"` | The buy menu: `"2004"` or `"2005"` (with its race page). |
| MENUS | `shadowrun.menus` | `"r6"` | Whose menus: `"2004"`, `"2005"` or `"r6"`. |
| OBJECTIVE MARKER | `shadowrun.objective_marker` | `true` | A marker over the artifact, its carrier and the delivery point. |
| WEAPON SLOTS | `shadowrun.weapon_slots` | `2` | How many weapons a player carries, 1 to 4. With every slot full, a weapon picked up or bought takes the place of the one in hand. |
| CAMPAIGN LOADOUT | `shadowrun.campaign_loadout` | `0` | What the 2005 campaign starts with: E3 DEMO, three other loadouts, or EVERYTHING. |
| SUMMON | `shadowrun.summon_elemental` | `0` | What Summon Elemental brings on the 2005 maps: ELEMENTAL or SPIRIT BEAR. |
| TREE OF LIFE | `shadowrun.tree_of_life` | `0` | How Tree of Life is cast: THROWN or PLANTED. |
| DYNAMIC DIFFICULTY | `shadowrun.dynamic_difficulty` | `true` | The 2005 campaign's dynamic difficulty, as FASA shipped it. |
| UNUSED ENEMIES | `shadowrun.unused_enemies` | `false` | Enemies the maps have but never place. |
| GUN MELEE | `shadowrun.gun_melee` | `true` | A tap of melee swings any weapon, and holding it opens the item wheel. FASA's builds had no melee with guns: close combat was the katana's and the razorclaws' job. Turn it off to play it that way. |
| CAMPAIGN | `shadowrun.campaign` | `"artifact"` | The level LOAD CAMPAIGN plays: THE ARTIFACT or the 2004 MISSION. |
| AI DROPS | `shadowrun.ai_drops` | `0` | In a campaign, what every enemy drops: OFF, TELEPORT or HEALTH PACK. |

## Preset

`display.preset` sets how the game looks and what it costs to draw, all at
once. Video Setup's PRESET row, the setup screen's Display tab and the Delta
Guide's settings change it.

- `"xbox"` is the original game's look: the settings in the first table
  below go back to the Xbox's.
- `"chupathingy"` is the best this port draws: every setting at its own
  default.
- `"performance"` turns the heaviest drawing down for a higher frame rate:
  the knobs in the second table below (Tuning), on top of the build's own
  look.

A preset fills in only the settings you haven't set yourself, so you can
still change any of them on top of it, and yours wins. The PRESET row then
shows CUSTOM. Choosing a preset in a menu sets its settings again (yours
go back to following it); CUSTOM in Video Setup keeps them as they are. It
changes only what you see, never how the game plays, and no preset hides
anything about play.

The original Xbox, the Xbox 360 and the Wii U start at `"xbox"`; the
Steam Link starts at `"performance"`; the computers, Android and the Switch
start at `"chupathingy"`. A Steam Link that ran an older version without
choosing is asked once ("Use the new settings" or "Keep mine"). The log says the
preset's look and its settings when the game starts and at each map
(`look: at=boot`, `look: at=map`), and each change (`look: change`); the
Performance knobs are on the `tuning:` lines. The table is made from the
code by `tools/look_table.py` (`tools/test_look_table.py` checks it).

Until v0.9.3 this was two settings, `display.look` and `tuning.preset`. A
settings file that has them is changed once, and the log says so:
`look = "xbox"` becomes `preset = "xbox"`; `tuning.preset = "potato"`
becomes `preset = "performance"` (over the look).
`"lan-party"` and `"retail"` are taken out and the look's preset stays.
Every setting stays what the two gave: where the new preset would change
one, it is written as your own (CUSTOM). That is the Xbox look's settings
Performance doesn't set when a file had `look = "xbox"` with `"potato"`,
the Chupathingy look's on the original Xbox, the Xbox 360 and the Wii U
when it had `look = "chupathingy"` with `"potato"`, and Performance mode
on the Steam Link (no look's until v0.9.3) when it had `look = "xbox"`.
Settings you set yourself stay set. `HALO_LOOK` and `HALO_TUNING_PRESET`
still work for one run, the same way, when `HALO_PRESET` isn't set:
`HALO_TUNING_PRESET` only for `"potato"` (Performance); its other words
change nothing.

<!-- look table: made by tools/look_table.py, don't edit by hand -->

| Setting | Builds | Default | Chupathingy sets | Xbox sets | What the Xbox preset shows |
| --- | --- | --- | --- | --- | --- |
| `display.shadow_resolution` | desktop, Android | `256` | the default | `128` | Objects' shadows drawn into the Xbox's 128-pixel maps, with their soft, stepped edges. |
| `display.anisotropic_filtering` | desktop, Android | `16` | the default | `0` | Textures sampled as the Xbox did, blurrier on floors and walls seen at a slant. |
| `display.full_model_detail` | desktop, Android | `true` | the default | `false` | Models drawn simpler in the distance, as on the Xbox. |
| `display.lighting` | desktop, Android | `enhanced` | the default | `xbox` | The Xbox's lighting (the table below). |
| `display.scoreboard_background` | desktop, Android, original Xbox | `true` | the default | `false` | No panel behind the scoreboard's text, as on the Xbox. |
| `display.high_res_hud` | desktop, Android | `true` | the default | `false` | The HUD drawn from the maps' own pictures. |
| `display.shield_look` | desktop, Android | `classic` | the default | the default | The player shield as the Xbox drew it: no arcs and no recharge flare. |
| `display.high_res_text` | desktop, Android | `true` | the default | `false` | The menus' and the HUD's text in the maps' own bitmap fonts. |
| `display.hud_safe_zone` | desktop, Android, original Xbox | `auto` | the default | `xbox` | The HUD 48 and 36 in from the screen's edges in split screen too. |
| `display.performance_mode` | Steam Link (HALO_CONSOLE_PERFORMANCE_MODE) | `true` | the default | `false` | Everything drawn: no performance mode at the start. |

<!-- end of look table -->

A preset only sets what a build has and draws. On the consoles that start
at `"xbox"`, the Xbox preset's look is:

- Original Xbox: no panel behind the scoreboard. Its shadows, lighting and
  text are the Xbox's already, and its HUD margins are the Xbox's by
  default.
- Xbox 360: shadows at 128 (256 before), light through closed doors, no
  panel behind the scoreboard, and the maps' own fonts for the text. It has
  no Light effects and no high-res HUD pictures, so those stay as they are,
  and its HUD margins are the Xbox's by default.
- Wii U: shadows at 128 (256 before), light through closed doors and no
  panel behind the scoreboard. It draws the maps' own text and HUD and has
  no Light effects, so those stay as they are, and its HUD margins are the
  Xbox's by default.

Left out of the Xbox look on purpose: the resolution, anti-aliasing,
filtering, the frame rate and smooth motion change how sharp and smooth the
picture is, not what it looks like, and the menus have their own setting
(`display.menus`).

The Steam Link (`HALO_CONSOLE_PERFORMANCE_MODE`) also has
`display.performance_mode`: the Xbox preset starts with it off, the
others keep its default, on. A file with both `look = "xbox"` and
`tuning.preset = "potato"` keeps it on, as it was.

## Lighting

`display.lighting` (LIGHTING in Video Setup, the setup screen and the
Guide's DISPLAY page) sets how the game is lit in one row:

- `"xbox"` is the original game's lighting.
- `"enhanced"` (the default) adds light from shots, muzzle flashes and
  glowing things, and closed doors stop light. It is today's defaults, so
  nothing changes for anyone by default.
- `"max"` is Enhanced with per-pixel lighting and, on 64-bit Windows and
  Linux and on Android with bgfx, the glow.

On a Halo 2 level, `"max"` also casts darker, softer shadows from the
sun, in Halo 2's own direction. With the bgfx renderer it also lights the
level's bump maps again for each pixel from the lightmap's direction, so
walls, rocks and sand show their relief. It also draws a larger, softer
bloom and shades corners from the depth buffer (in a network game never
darker than `display.lighting_unit_floor`). With bgfx, in one view (not
split screen), vehicles, characters and scenery also cast real shadows from
the level's sun, in a shadow map, onto the level and onto themselves, in
place of their projected shadows near the camera. Only light from the sun
is taken away, so a shade the lightmap already has is not darkened again.
In a network game no player or vehicle is shaded below
`display.lighting_unit_floor`. `HALO_H2_MAX_SUN_SHADOWS=0` turns them off.
A Halo 3 level keeps its own look.

The settings it sets stay in config.toml for hand tuning, with no rows of
their own. One you set yourself keeps your value, and LIGHTING then shows
CUSTOM. Choosing a level sets its settings again. The presets set it too:
Xbox sets `"xbox"`; Chupathingy and Performance leave `"enhanced"`, and
Performance turns the light effects off on top (LIGHTING shows CUSTOM
then). A level you choose comes before Performance's light effects. The
glow's strength, `display.glow_intensity`, is config.toml only. The
log says the level and its settings when the game starts and at each map
(`lighting: at=boot`, `lighting: at=map`), and each change
(`lighting: change`). The table is made from the code by
`tools/look_table.py`.

A settings file from before `display.lighting` with some of its settings
set by hand keeps them, and nothing is written for the level: LIGHTING
shows the level they make, else CUSTOM, and the presets go on setting the
rest as before. A file
with `look = "xbox"` and `tuning.preset = "potato"` keeps the Xbox look's
lighting under Performance: light through closed doors is written as set
by hand, and LIGHTING shows XBOX. Ray
tracing's rows are parked until bgfx draws it (`display.ray_tracing` in
config.toml still works with the OpenGL renderer).

<!-- lighting table: made by tools/look_table.py, don't edit by hand -->

| Setting | Builds | Default | Xbox sets | Enhanced sets | Max sets |
| --- | --- | --- | --- | --- | --- |
| `display.light_effects` | desktop, Android | `auto` | `off` | the default | the default |
| `display.doors_block_light` | desktop, Android | `true` | `false` | the default | the default |
| `display.per_pixel_lighting` | desktop, Android | `false` | the default | the default | `true` |
| `display.glow` | 64-bit Windows and Linux (HALO_PORT_MODERN_LIGHTING), 64-bit Android and macOS with bgfx | `off` | the default | the default | `on` |

<!-- end of lighting table -->

## Tuning

The `[tuning]` section is for players who want more frames and don't mind
the game looking a bit plainer. Nothing in it changes how the game plays:
only what is drawn. Leave it alone and nothing changes.

`display.preset = "performance"` (see Preset) sets the costliest knobs at
once: 8 lights, 2 with shine, 1024 particles moved once a tick, smaller
shadows, no anti-aliasing, the Xbox's own lighting and the picture drawn at
640x480. It never raises a build's own limit. The original Xbox has its
own Performance values: see below.

| Setting | What it does |
| --- | --- |
| `tuning.present_mode` | With V-Sync on: `"vblank"` (the default) waits for the display before every frame. `"adaptive"` shows a frame that missed the display at once, with a tear, rather than a whole refresh later. OpenGL and Vulkan (bgfx's, and the Android Vulkan renderer's FIFO_RELAXED) on Windows, Linux and Android, and the original Xbox. Direct3D 11 waits, and the log says so. Not in the Mac's config.toml: neither OpenGL nor Metal there can. Read at start. V-SYNC's ADAPTIVE in the menus. |
| `tuning.particle_thinning` | Draws one in this many of the loose particles in the world (sparks, debris, dust, the puffs of explosions), from 1 to 4. `1` (the default) draws every one. Particles on a weapon, player or vehicle are always drawn, and every particle still moves as before. |
| `tuning.effects` | `"full"` (the default) draws every pass. `"reduced"` leaves out the shine of lights, metal and water, the reflections and mirrors, and the grass on the ground. `"minimal"` also leaves out decals, rain and snow. Lens flares (like a charging plasma pistol's glow) and contrails (like an overcharged bolt's trail) are always drawn. |
| `tuning.shadow_pixels` | How big an object must look on screen, in pixels across, to cast a shadow, from 30 to 400. `30` (the default) is the Xbox's. Higher keeps only the shadows of near objects. |
| `tuning.object_cull_pixels` | Leaves out objects that look smaller than this, in pixels across, before they're lit, from 0 to 16. `0` (the default) draws every one. Players, AI, vehicles, shots and grenades, and an object with something attached (a flag), are always drawn. |
| `tuning.texture_cache` | Original Xbox only: the texture cache's size in MB, like `"20"`, or `"auto"` (the default) for the console's own. It's held between 19 MB and what the console's memory has room for. Read at start. |

Performance fills in the settings it names only where you haven't set them
yourself. The limits stay where they always were (`display.dynamic_light_limit`,
`display.specular_light_limit`, `display.particle_limit` and the rest), so a
value you set there wins over the preset.

A value out of range is held in range, and a word the game doesn't know
falls back to the default. Either way `logs/debug.txt` says so in a line
starting `tuning:`. That file also says what every knob was at start
(`tuning: at=boot`), at each map (`tuning: at=map`) and whenever one
changes (`tuning: change`). A crash report and Send my logs carry the same
line.

In a network game nobody sees less of the other players than the Xbox would
show them:

- Particles: nobody sees fewer than the Xbox kept (1024). Smoke and dust can
  hide players, and a lower limit would take them away. `particle_thinning`
  only thins past 1024 loose particles in view, and never the mist, steam
  and smoke of the level's particle systems.
- Lights: `display.dynamic_light_limit` never goes under 8 and
  `display.specular_light_limit` never under 2, the consoles' defaults.
  Another player's muzzle flash, plasma or flashlight on the walls can tell
  you where they are. (0, no limit, stays no limit.)
- `effects`: the grass, rain and snow are always drawn. They can hide a
  player. Lens flares and contrails are drawn in every game.
- `object_cull_pixels` leaves out only debris. Weapons, power-ups and other
  pickups, players, vehicles, projectiles and anything that could be cover
  are always drawn.
- Your own decals, shine, reflections and shadow size stay your choice
  online. They are cosmetic, drawn only on your screen and never sent.

The log says once when a knob is held (`tuning: effects=minimal draws the
grass and weather in a network game`).

Every 10 seconds of play (300 frames), while a knob or limit leaves
something out, the log says what it left out, as an average a frame:
`tuning: did lights=-2.1 shine=-1.0 sprites=-35.2 shadows=-3.0
passes=-shine,-reflections (a frame, over 300 frames)`. `lights` are the
dynamic lights let go and `shine` those lit without it, `particles` the
particles let go or not made, `sprites` the loose particles thinned,
`shadows` and `objects` those left out, and `passes` what `effects` left
out. Lines from a network game end with `a network game`; a line never
mixes the menus' frames with a game's.

Thanks to Bruno Santana and Lord BirchWood: the particle thinning, the
effects levels, the shadow size and leaving small objects out early follow
the ideas in Bruno Santana's modified build of BirchWood's Vita port. Our
versions are written from scratch.

### Every knob, and what Performance does on the original Xbox

No knob changes the simulation: the game tick costs the same whatever they
say. They change only the drawing, the waiting for the display, or memory.

The original Xbox's own limits are already where the PC's Performance
would put them, so it has values of its own, set below its own drawing:

- `performance`: `effects = "minimal"` (no shine, reflections or decals;
  outside a network game also no grass, rain and snow), shadows from 120
  pixels, objects under 8 pixels left out (debris only in a network game),
  and outside a network game 2 lights, 1 with shine, and 512 particles with
  every other loose one drawn. A network game keeps 8 lights, 2 with shine,
  and 1024 particles. Frames still wait for the TV (`present_mode` stays
  `"vblank"`): with `"adaptive"` the Xbox held frames in Present for
  seconds in online games.
- In big games (more than about 24 players) the original Xbox is held back
  by the game tick, not the drawing. Performance takes the drawing's share of
  the frame down, so it helps there too, but it can't make the tick itself
  faster.
- `display.particle_limit` is the original Xbox's setting too: 1024, its
  most, by default. Lower counts only outside a network game.
- `display.particle_ticks`, the shadow size, anti-aliasing, filtering,
  per-pixel lighting, the Light effects and the resolution aren't the
  console's settings. It already moves particles once a tick and draws the
  Xbox's own way, so they would change nothing there, and its table leaves
  them out.

The table is made from the code by `tools/tuning_table.py`.

<!-- tuning table: made by tools/tuning_table.py, don't edit by hand -->

| Setting | performance sets | On the original Xbox | Xbox default and range | performance on the Xbox | What it costs or saves |
| --- | --- | --- | --- | --- | --- |
| `display.dynamic_light_limit` | `8` | yes | `8`; 0 to 128 (0: no limit) | `2` | Drawing. Each dynamic light redraws the level it reaches twice; in a big firefight most of the GPU's time. Never under 8 in a network game, so on the consoles (whose default is 8) it cuts only outside one. |
| `display.specular_light_limit` | `2` | yes | `2`; 0 to 128 (0: no limit) | `1` | Drawing. The shine pass of near lights, the costliest pass in a firefight. Never under 2 in a network game. |
| `display.particle_limit` | `1024` | yes | `1024`; 0 to 1024 (0: no limit) | `512` | CPU and drawing: each particle alive is moved, tested against the level and drawn. Never under 1024 in a network game, so on the original Xbox (whose most is 1024) it cuts only outside one. |
| `display.particle_ticks` | `true` | no | | | CPU a frame: moving loose particles once a tick saves two in three of their collision tests at 60 fps. |
| `display.shadow_resolution` | `128` | no | | | Drawing and video memory: bigger shadow maps. |
| `display.anisotropic_filtering` | `0` | no | | | Drawing: texture sampling on the GPU. |
| `display.full_model_detail` | `false` | no | | | Drawing: every model's most detailed geometry at any distance. |
| `display.anti_aliasing` | `off` | no | | | Drawing and video memory: extra samples or a filter pass. |
| `display.per_pixel_lighting` | `false` | no | | | Drawing: lighting work for each pixel instead of each vertex. |
| `display.light_effects` | `off` | no | | | Drawing: the projectile, muzzle and emitter lights, and their wall tests. |
| `display.resolution_scaling` | `original` | no | | | Drawing: "original" fills 640x480 instead of the window. |
| `tuning.present_mode` | nothing | yes | `vblank`; `vblank` or `adaptive` | nothing | Waiting, not work: "adaptive" shows a late frame at once, with a tear, instead of a refresh later. |
| `tuning.particle_thinning` | nothing | yes | `1`; 1 to 4 | `2` | Drawing: fewer sprites of loose particles; each is still moved and counted as before. In a network game only past the Xbox's 1024. |
| `tuning.effects` | nothing | yes | `full`; `full` or `reduced` or `minimal` | `minimal` | Drawing: "reduced" skips the shine, reflection and grass passes; "minimal" also decals and weather. Lens flares and contrails are always drawn; a network game keeps the grass and weather too. |
| `tuning.shadow_pixels` | nothing | yes | `30`; 30 to 400 | `120` | Drawing: each object's shadow redraws the level under it; an object too small for one is not lit for it either. |
| `tuning.object_cull_pixels` | nothing | yes | `0`; 0 to 16 | `8` | Drawing, and CPU a frame: small objects are neither lit nor drawn. Never units or projectiles; in a network game only debris. |
| `tuning.texture_cache` | nothing | yes | `auto`; "auto", or 19 to 512 MB (and what memory has room for) | nothing | Memory: a bigger cache loads fewer textures from the disc, and leaves less free. |

<!-- end of tuning table -->

More knobs (explosion particles, decal distance, tire tracks) come once
testers' `console.perf_log` lines show what they'd save.

<a id="a-new-renderer-to-test"></a>

## Renderers

bgfx draws the game by default on the 64-bit Windows, Mac, Linux, FreeBSD
and Android builds. It uses Direct3D 12 on Windows, Metal on a Mac and
Vulkan everywhere else. On Windows you can also pick Vulkan or Direct3D 11.
OpenGL (OpenGL ES on Android) is the fallback, one setting away. If you
updated from an older version and never picked a renderer, the game asks
once whether to use the new one or keep OpenGL. If you picked one, you keep
it, Vulkan on Windows included.

To switch:

1. Open the display settings (in the game, or on the setup screen's
   DISPLAY tab).
2. Pick OPENGL, D3D12, VULKAN, METAL or D3D11 on the RENDERER row.
3. Restart the game.

Or set `renderer` under `[display]` in `config.toml` to `"gl"`, `"bgfx"`
(Vulkan on Windows), `"d3d11"` or `"d3d12"`. For one run only, start the game
with the environment variable `HALO_RENDERER=bgfx`.

On Windows and Linux, `"bgfx-gl"` tries bgfx with its own OpenGL backend
instead of Vulkan. It needs OpenGL 4.3. On the RENDERER row it's
OPENGL (BGFX, TESTING).

If bgfx can't start, the game tries the next renderer and says so in
`logs/debug.txt`. On Windows the order is Direct3D 12, Vulkan, Direct3D 11,
starting from the one you picked, then bgfx's own OpenGL, then the OpenGL
renderer. On Linux it's Vulkan, then bgfx's own OpenGL, then OpenGL. The line
`bgfx: display.renderer ... trying` lists the order for that start. The line `renderer=` in `debug.txt` says what drew the
game, and the line starting `bgfx:` names the backend and the graphics card.
Your setting stays as it is, so the next start tries bgfx again.

If the game closed or hung the last time a renderer started, before its
first map was drawn, the next start skips it and uses the next one in the
order. The start after that tries it again. If it closes or hangs early a
second time in a row, it stays skipped, and each start asks whether to
switch to the one in its place for good or to try it again. The setting only
changes if you say so.

Some Vulkan drivers start but run badly on older computers, so the game
skips them and uses OpenGL. Right now that's nouveau's Vulkan (NVK) on a
GeForce older than the 20 series, NVIDIA drivers older than 470, Mesa's
Vulkan for Intel Ivy Bridge, Haswell and Bay Trail graphics, and software
Vulkan. `debug.txt` has a `bgfx: Vulkan GPU` line for each card with the
reason. To try Vulkan anyway, set `vulkan_blocklist = false` under
`[display]`.

On Windows, Direct3D 12 is the default since 0.9.3. Direct3D 11 draws the
world black on some graphics cards, so it comes last. When Vulkan can't
start, is skipped, or closed or hung the last time before its first map was
drawn, the game tries Direct3D 12 for that start, then Direct3D 11, then
bgfx's OpenGL, then OpenGL.

On NVIDIA cards, Direct3D 12 flashed whole frames white in 0.9.3a, so since
0.9.3b they start on Direct3D 11 while `renderer` follows the default. To
use Direct3D 12 there anyway, set `renderer = "d3d12"` under `[display]`.
`vulkan_blocklist = false` turns this off too.

If the game shows a blank screen or closes right away on bgfx, go back to
OpenGL. See [Help](play/fixing-problems.md#black-screen-or-a-crash-at-start).

What we know is different from OpenGL:

- The CRT filter (`display.crt_filter`) is bgfx only.
- Dithering (`display.dithering`, off by default) is bgfx only. It hides the
  steps in skies, fog and glows in a fine, still grain. DITHERING in ALL.
- With SPV3 on Vulkan, Direct3D 11 or Direct3D 12 and MSAA on, its effects
  that need depth don't draw. See [SPV3](spv3.md#what-works-and-what-doesnt-yet).
- The 32-bit builds and the consoles don't have it. FreeBSD has it on
  Vulkan, as Linux does. On Android it runs on the phone's Vulkan driver,
  with OpenGL ES as the fallback, and `renderer = "vulkan"` picks Android's
  own Vulkan renderer to test. See
  [Graphics](../port/android/README.md#graphics-opengl-es-and-vulkan).

If OpenGL crashes or stutters on Linux with Mesa drivers, try
`gl_buffer_ring = true` under `[display]` (`HALO_GL_BUFFER_RING=true` for one
run). It reuses three buffers for each frame's vertices instead of asking
the driver for a new one every frame. It's off by default while we test it.

Tell us how it runs. Post in the Discord with your system and graphics card,
and what looks wrong or slow next to OpenGL. Send your logs too: see
[Help](play/fixing-problems.md#send-your-logs). The line starting `bgfx:` in `debug.txt`
names the backend and the graphics card. Screenshots of the same spot with
each renderer help a lot.
