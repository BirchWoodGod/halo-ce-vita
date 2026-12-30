"""The port's settings screens, which tools/ce_menus.py writes in place of the
PC version's (port/assets/menus/ce): laid out as its are (rows of a label and
a spinner over its row backgrounds, a line of help for the row chosen,
Defaults, OK and Cancel), with what this port has to set instead of what the
PC version had (no connection speed or texture quality: a window or the full
screen, the frame rate, the keyboard's own controls).

A row's spinner sets one of config.toml's settings (setting=, values=), or of
the profile being edited ("profile.<field>": the controller's settings), by
port/linux/game/menu_functions.c: "port setting load" shows its value,
"port settings save" (OK) writes those changed and applies them, "port
settings defaults" shows the defaults. A screen's VIEWS are nested lists in
it, which a row of its list opens. Controls Setup has every device's
controls in one list: the keyboard's keys, the mouse's settings, and the
controller's settings and buttons.
"""

from xml.sax.saxutils import quoteattr

PE = "main_menu/settings_select/player_setup/player_profile_edit"
# update.channel's help line (port/linux/src/update.h's UPDATE_CHANNEL_HELP,
# which the setup screen shows: the two must agree)
UPDATE_CHANNEL_HELP = "Testing gets new features first and may have bugs. Going back waits for the next release."
YES_NO = [("YES", "true"), ("NO", "false")]
ON_OFF = [("ON", "true"), ("OFF", "false")]
# a switch whose OFF draws as the Xbox did (settings_rows.c's xbox_values)
ON_OFF_XBOX = [("ON", "true"), ("OFF (XBOX)", "false")]
# the mouse's: 0.1 to 4 in steps of 0.05 (port/linux/src/settings_rows.c)
SENSITIVITIES = [(f"{step / 20:g}", f"{step / 20:g}") for step in range(2, 81)]
VOLUMES = [(str(step), f"{step / 10:g}") for step in range(11)]
# how fast a zoomed view turns, on top of the zoom's own slowing
# (5% steps, #1422; a value set by hand between them shows as the nearest)
ZOOM_SENSITIVITIES = [(f"{percent}%", f"{percent / 100:g}") for percent in range(25, 205, 5)]
RETICLE_SIZES = [(f"{round(value * 100)}%", f"{value:g}") for value in (0.5, 0.75, 1, 1.25, 1.5, 2)]

# A row that does something rather than set a setting (A runs its function,
# port/linux/game/menu_functions.c's), with a value its function shows in
# place of a spinner: Network Setup's INSTALL UPDATE. It stands in a list of
# rows as a setting's row does, (label, None, function, help, platform, key),
# and menu_functions.c shows or hides it.
class Action(tuple):
    def __new__(cls, label, key, run, help_text, platform):
        return super().__new__(cls, (label, None, run, help_text, platform, key))


# update.h's UPDATER_GAMESCOPE_WHERE names the page: Settings > Network Setup >
# Updates (the two must agree)
INSTALL_UPDATE = Action("INSTALL UPDATE:", "install_update", "port update install",
                        "Download the new version. Chupathingy restarts.", "desktop")

# A row's platform: None for every platform, else the names it is on,
# separated by spaces (port/linux/src/menu_files.c): "desktop", "android",
# "switch", and "console" for the Xbox 360 and the Wii U, which show the
# Chupathingy menus without the desktop's extras. A row the consoles leave
# out (a setting they do not have, or one the console decides) is on
# NOT_CONSOLE. Each platform's rows are packed with no gaps where another's
# would be (_packed_places).
CONSOLE = "console"
NOT_CONSOLE = "desktop android switch"

# each screen: its folder below PE, its screen's widget (the name the profile
# menu opens), its header (widget, bitmap), the row spacing, its rows:
# (label, setting, [(shown, value)], help, platform[, key]): key names the
# row's widgets where two rows set one setting (one for each platform), else
# the setting's name does; and its VIEWS, nested lists of more rows:
# (name, the label of the row that opens it, its help, its rows)
SCREENS = {
    "video_settings": {
        "screen": "video_settings_screen",
        "header": ("header_profile_video_settings", f"{PE}/video_settings/header_profile_video_settings"),
        # (24, Controls Setup's, with the help line a little lower than the
        # other screens' for the desktop's main list: its six places and
        # five links end at 341)
        "spacing": 24,
        "help_top": 368,
        # (the help widget a little higher, room for two lines above the
        # bar: the main list ends at 341)
        "help_widget_top": 364,
        # (nested lists of more rows than fit above the help line, which
        # menu_functions.c scrolls: views_scroll)
        "scrolls": ["interface"],
        # (rows in the place of the row before them: Window Size in
        # Resolution's, port/linux/game/menu_functions.c showing the one the
        # display mode chosen uses; Android's resolution and anti-aliasing in
        # the desktop's; the consoles' frame rate in the others')
        "same_place": ["display.window_size", "resolution_android", "anti_aliasing_android", "max_fps_console", "max_fps_android"],
        "rows": [
            ("DISPLAY MODE:", "display.mode",
             [("FULLSCREEN", "fullscreen"), ("BORDERLESS", "borderless"), ("WINDOWED", "windowed")],
             "Fullscreen, borderless or a window. F11 switches.",
             "desktop"),
            # (port/linux/game/menu_tags.c adds the display's resolutions)
            ("RESOLUTION:", "display.resolution", [("NATIVE", "native")],
             "The resolution for fullscreen and borderless.",
             "desktop"),
            # (port/linux/game/menu_tags.c puts the sizes that fit the desktop
            # in place of this one)
            ("WINDOW SIZE:", "display.window_size", [("1280 x 960", "1280x960")],
             "The size of the window.", "desktop"),
            # (the lines Android draws at, no more than the display has:
            # port/linux/src/d3d8_gl.c)
            ("RESOLUTION:", "display.resolution_limit",
             [("480 (XBOX)", "480"), ("720", "720"), ("900", "900"), ("1080", "1080"), ("NATIVE", "native")],
             "Higher is sharper, but uses more battery.",
             "android", "resolution_android"),
            # (display.vsync and tuning.present_mode as one row:
            # port/linux/game/menu_functions.c's setting_text and setting_write,
            # port_config.c's config_vsync_shown; ADAPTIVE, the last, left out
            # where the build has no tuning.present_mode, the Mac's: setting_load)
            ("V-SYNC:", "display.vsync", ON_OFF + [("ADAPTIVE", "adaptive")],
             "Sync frames to the display.", NOT_CONSOLE),
            # (display.vrr: sdl_platform.c's platform_vrr, port/linux/src/vrr.h)
            ("VARIABLE REFRESH:", "display.vrr", [("OFF", "off"), ("ON", "on"), ("AUTO", "auto")],
             "For G-SYNC or FreeSync displays.\nAuto follows the system.",
             "desktop"),
            # (30 draws the game's own frames, the others smooth motion:
            # port_config.c's config_interpolation, with an older file's
            # display.interpolation while display.max_fps isn't set. Instant
            # Aim, display.direct_camera, is in config.toml alone)
            ("FRAME RATE:", "display.max_fps",
             [("30 (XBOX)", "30"), ("60", "60"), ("120", "120"), ("144", "144"), ("DISPLAY", "0"),
              ("UNLIMITED", "-1")],
             "30 is the Xbox's. The others are smoothed.",
             "desktop switch"),
            # (Android's: a handheld's 40 and 45, and the 90 and 120 Hz
            # panels'; the display's refresh rate follows the one chosen,
            # port/android/native64/android64_handheld.c)
            ("FRAME RATE:", "display.max_fps",
             [("30 (XBOX)", "30"), ("40", "40"), ("45", "45"), ("60", "60"), ("90", "90"), ("120", "120"),
              ("144", "144"), ("DISPLAY", "0"), ("UNLIMITED", "-1")],
             "30 is the Xbox's. The others are smoothed.",
             "android", "max_fps_android"),
            # (the Xbox 360 and the Wii U always wait for the TV and have no
            # limiter: there a number above the TV's rate is the same as AUTO,
            # #1675)
            ("FRAME RATE:", "display.max_fps", [("30 (XBOX)", "30"), ("DISPLAY", "0")],
             "30 is the Xbox's. Display is the TV's, smoothed.",
             CONSOLE, "max_fps_console"),
            ("ANTI-ALIASING:", "display.anti_aliasing",
             [("OFF", "off"), ("FXAA", "fxaa"), ("SMAA", "smaa"), ("SSAA 2X", "ssaa2x"), ("MSAA 2X", "msaa2x"),
              ("MSAA 4X", "msaa4x"), ("MSAA 8X", "msaa8x")],
             "Smooth jagged edges.",
             "desktop"),
            ("ANTI-ALIASING:", "display.anti_aliasing",
             [("OFF", "off"), ("FXAA", "fxaa"), ("MSAA 2X", "msaa2x"), ("MSAA 4X", "msaa4x")],
             "Smooth jagged edges.",
             "android", "anti_aliasing_android"),
            # (display.preset: port_config.c's config_presets_apply sets the
            # shadows, lights, HUD, scoreboard and performance rows again;
            # CUSTOM shows once one is the player's own, and choosing it
            # keeps them: menu_functions.c's setting_text and setting_write)
            ("PRESET:", "display.preset",
             [("XBOX", "xbox"), ("CHUPATHINGY", "chupathingy"), ("PERFORMANCE", "performance"), ("CUSTOM", "custom")],
             "Xbox looks like the original game.\nPerformance draws less for a higher frame rate.", None),
            # (display.lighting: port_config.c's config_lighting_apply sets
            # the light effects, the doors, per-pixel lighting and the glow
            # again; CUSTOM shows once one is the player's own, set in
            # config.toml, and choosing it keeps them: menu_functions.c's
            # setting_text and setting_write. The glow's strength,
            # display.glow_intensity, is in config.toml alone)
            ("LIGHTING:", "display.lighting",
             [("XBOX", "xbox"), ("ENHANCED", "enhanced"), ("MAX", "max"), ("CUSTOM", "custom")],
             "Xbox looks like the original.", None),
        ],
        # (rows that open a nested list in the same screen: VIEWS)
        "views": [
            # (the view's own rows, the field of view first: a page of their
            # own, so that the main list and ADVANCED sit 24 apart)
            ("view", "VIEW", "The field of view, the weapon, the legs, the reticle and the follow camera.", [
                ("FIELD OF VIEW:", "display.field_of_view",
                 [(f"{value}" + (" (XBOX)" if value == 70 else ""), f"{value}")
                  for value in (60, 65, 70, 75, 80, 85, 90, 95, 100, 105, 110, 120)],
                 "Adjust the field of view.",
                 None),
                ("VEHICLE FOV:", "display.vehicle_field_of_view",
                 [("SAME", "0")] + [(f"{value}", f"{value}") for value in (60, 65, 70, 75, 80, 85, 90, 95, 100, 105, 110, 120)],
                 "The field of view in vehicles.\nSame keeps it as before.", None),
                ("VIEWMODEL FOV:", "display.viewmodel_field_of_view",
                 [("SAME", "0")] + [(f"{value}", f"{value}") for value in (50, 55, 60, 65, 70, 75, 80, 85, 90)],
                 "How wide your weapon is drawn.\nSame follows the view.", None),
                ("RETICLE FOLLOWS FOV:", "display.reticle_scales_with_fov", ON_OFF,
                 "Size the reticle to the field of view.", None),
                ("RETICLE SIZE:", "display.reticle_scale", RETICLE_SIZES,
                 "The reticle's size. 100% is the Xbox's.", None),
                ("WEAPON MODEL:", "display.first_person_weapon", ON_OFF,
                 "Draw your weapon and arms. Off hides them.", None),
                # (port/linux/game/first_person_body.c: off by default, and
                # off by itself on maps that draw their own, SPV3's)
                ("FIRST-PERSON LEGS:", "display.first_person_legs", ON_OFF,
                 "See your own legs when you look down.\nMaps with their own (SPV3) keep theirs.", None),
                ("FOLLOW CAMERA:", "display.follow_camera",
                 [("OFF", "off"), ("LONG WAITS", "long_waits"), ("ALWAYS", "always")],
                 "While dead, follow a player's view,\nif the host allows it.", None),
            ]),
            ("advanced", "ADVANCED", "Shadows, lighting and detail.", [
                # (out of the main list, so that its rows sit 24 apart as
                # Controls Setup's: a row few change)
                ("RESOLUTION SCALING:", "display.resolution_scaling", [("NATIVE", "native"), ("ORIGINAL", "original")],
                 "Native draws at full resolution. Original draws at\n640x480 and scales it up.", "desktop"),
                ("SHADOW RESOLUTION:", "display.shadow_resolution",
                 [("128", "128"), ("256", "256"), ("512", "512"), ("1024", "1024")],
                 "The detail of object shadows.",
                 None),
                ("SOFT SHADOWS:", "display.shadow_filtering", ON_OFF,
                 "Soften the edges of object shadows.\nOff draws them sharp.", None),
                ("CAMO WEAPON FIX:", "display.camo_weapon_fix", ON_OFF_XBOX,
                 "Walls never cut your camouflaged weapon.", None),
                ("PLASMA SPARKS:", "display.plasma_sparks", ON_OFF_XBOX,
                 "Sparks off a live plasma grenade.", None),
                ("FULL MODEL DETAIL:", "display.full_model_detail", ON_OFF,
                 "Always draw models at their highest detail.", None),
                ("ANISOTROPIC FILTERING:", "display.anisotropic_filtering",
                 [("OFF", "0"), ("2X", "2"), ("4X", "4"), ("8X", "8"), ("16X", "16")],
                 "Sharper textures seen at an angle.", None),
                ("FAR CLIP:", "display.far_clip_distance",
                 [("1024 (XBOX)", "1024"), ("2048", "2048"), ("4096", "4096"), ("8192", "8192"), ("10000", "10000")],
                 "How far the world is drawn.", None),
                # (port/linux/game/ragdolls.c: the builds with Jolt Physics,
                # HALO_PORT_RAGDOLLS)
                ("RAGDOLLS:", "display.ragdolls", ON_OFF_XBOX,
                 "Dead bodies fall limp and come to rest.", "desktop"),
            ]),
            # (the menus, text, buttons, HUD and scoreboard in one list:
            # more rows than fit above the help line, so it scrolls:
            # menu_functions.c's views_scroll, "scrolls" below)
            ("interface", "INTERFACE", "The menus, text, buttons, HUD and scoreboard.", [
                # (read when the game starts: menu_tags.c)
                ("MENU STYLE:", "display.menus",
                 [("CHUPATHINGY", "chupathingy"), ("XBOX", "xbox")],
                 "The menus' look. Takes effect on restart.", NOT_CONSOLE),
                ("TITLE FONT:", "display.title_font", [("CLASSIC", "classic"), ("CYBORG", "cyborg"), ("HALO", "halo")],
                 "Classic looks like Halo's titles. Cyborg matches\nthe text. Halo uses your own Halo files.",
                 # (not on the consoles, the Switch included, which have the
                 # classic titles only: HALO_CONSOLE_NO_TITLE_CHOICE)
                 "desktop android"),
                ("HIGH-RES TEXT:", "display.high_res_text", ON_OFF,
                 "Draw text and titles in high resolution.", NOT_CONSOLE),
                ("HIGH-RES HUD:", "display.high_res_hud", ON_OFF,
                 "Draw the HUD in high resolution.", NOT_CONSOLE),
                # (display.hud_safe_zone: hud_draw.c's hud_safe_zone_bounds;
                # two numbers are in config.toml alone)
                ("SAFE ZONES:", "display.hud_safe_zone",
                 [("ON", "xbox"), ("SINGLE SCREEN", "auto"), ("OFF", "pc")],
                 "Keep the HUD in from the edges, as on the Xbox.\nSingle Screen skips it in split screen.", None),
                # (MCC maps' corners and edge centers in that frame too:
                # mcc_hud_draw.c's mcc_hud_anchor_point; no MCC maps on consoles)
                ("MCC SAFE ZONES:", "display.mcc_hud_safe_zone", ON_OFF,
                 "Keep MCC maps' HUDs inside the safe zones too.", "desktop android"),
                # (the ~ key's console: terminal.c's drop-down one, or the
                # Xbox's lines at the bottom)
                ("CONSOLE:", "display.console_style", [("DROP-DOWN", "dropdown"), ("CLASSIC", "classic")],
                 "Drop-down slides down from the top.\nClassic is the Xbox's.", NOT_CONSOLE),
                # (the prompts' buttons: input.button_style, DKrumpp's HD
                # buttons where the build has them, HALO_HD_BUTTONS. AUTO
                # follows the controller used last; input.keyboard_prompts
                # is in config.toml alone)
                ("BUTTON STYLE:", "input.button_style",
                 [("AUTO", "auto"), ("DUKE", "duke"), ("XBOX", "xbox"), ("XBOX 360", "xbox_360"),
                  ("XBOX SLIM", "xbox_slim"), ("PLAYSTATION", "playstation"), ("SWITCH", "switch")],
                 "The buttons in prompts. Auto follows the controller\nyou use.", "desktop android switch"),
                ("MENU BUTTONS:", "input.button_look", [("GEM", "gem"), ("FLAT", "flat"), ("DARK GEMS", "dark_gems")],
                 "The buttons in menus and the Guide.", "desktop android switch"),
                ("HUD BUTTONS:", "input.hud_buttons", [("CLASSIC", "classic"), ("HD", "hd")],
                 "The buttons in a game's prompts. Classic is\nthe map's own, HD the flat ones.", "desktop android switch"),
                ("PLAYER NAMES:", "display.player_names",
                 [("NONE", "none"), ("ALL", "all"), ("ALLIES", "allies"), ("ENEMIES", "enemies")],
                 "Names above players, where the host allows them.", NOT_CONSOLE),
                ("PLAYER NAME SIZE:", "display.player_name_scale",
                 [(f"{value:g}x", f"{value:g}") for value in (0.5, 0.75, 1, 1.25, 1.5, 2)],
                 "Adjust the size of player names.", NOT_CONSOLE),
                ("SCOREBOARD LAYOUT:", "display.scoreboard_team_layout", [("TEAMS", "teams"), ("BY SCORE", "score")],
                 "Show team games by team, or all players by score.", None),
                ("SCOREBOARD PANEL:", "display.scoreboard_background", ON_OFF,
                 "Draw a panel behind the scoreboard.", None),
                ("SCOREBOARD ICONS:", "display.scoreboard_icons", ON_OFF,
                 "Platform logos and the Delta mark beside names.\nOff shows just names and scores.", None),
                ("POWERUP TIMERS:", "display.powerup_timers", ON_OFF,
                 "Show the time left on your powerups.", None),
                ("MATCH TIMER:", "display.match_timer",
                 [("OFF", "off"), ("REMAINING", "remaining"), ("ELAPSED", "elapsed")],
                 "Show the time left, or the time played, in multiplayer.", None),
            ]),
            ("hdr", "HDR SETUP", "HDR, the HDR display, tone mapping and brightness.", [
                ("HDR:", "display.hdr", ON_OFF,
                 "Keep the light of explosions, plasma and glows past\nwhite, and roll it off instead of clipping.", "desktop"),
                ("HDR DISPLAY:", "display.hdr_output", ON_OFF,
                 "With HDR, on an HDR display, show that light\nbrighter than white. From the next start.", "desktop"),
                ("TONE MAPPING:", "display.hdr_tone_mapping",
                 [("NEUTRAL", "neutral"), ("ACES", "aces"), ("REINHARD", "reinhard")],
                 "Neutral only rolls off the brightest parts.\nACES is filmic, Reinhard softer.", "desktop"),
                ("EXPOSURE:", "display.hdr_exposure",
                 [(f"{value:g}", f"{value:g}") for value in (0.5, 0.75, 1, 1.25, 1.5, 2)],
                 "The view's brightness before tone mapping.", "desktop"),
                ("HDR BRIGHTNESS:", "display.hdr_paper_white",
                 [("AUTO", "0")] + [(f"{value}", f"{value}") for value in (80, 100, 120, 160, 200, 250, 300, 400, 500)],
                 "How bright white is on an HDR display, in nits.\nAuto is the display's own.", "desktop"),
                ("HDR PEAK:", "display.hdr_peak",
                 [("AUTO", "0")] + [(f"{value}", f"{value}") for value in (400, 600, 800, 1000, 1500, 2000, 4000)],
                 "The brightest highlight on an HDR display,\nin nits. Auto asks the display.", "desktop"),
                ("HUD BRIGHTNESS:", "display.hdr_ui_nits",
                 [("SAME", "0")] + [(f"{value}", f"{value}") for value in (80, 100, 120, 160, 200, 250, 300, 400, 500)],
                 "The HUD's and menus' white on an HDR display,\nin nits.", "desktop"),
            ]),
            # (port/linux/src/modern_lighting.c's ray tracing, live, no
            # restart: parked until bgfx draws it, so menu_functions.c hides
            # its row in the main list. Its row shows what is on
            # (VALUED_LINKS, menu_functions.c's lighting_link_show); a GPU
            # without ray tracing, or a renderer not OpenGL, shows NOT
            # SUPPORTED: menu_tags.c's spinner_split)
            # (menu_functions.c names ray tracing in its help where it runs)
            ("lighting", "MODERN LIGHTING", "Glow. Off looks like the Xbox.", [
                ("RAY TRACING:", "display.ray_tracing",
                 [("OFF (XBOX)", "off"), ("SHADOWS", "shadows"), ("SHADOWS + AO", "ao")],
                 "Ray-traced sun shadows of characters and vehicles,\nand AO.", "desktop"),
                ("RT QUALITY:", "display.ray_tracing_quality",
                 [("AUTO", "auto"), ("LOW", "low"), ("MEDIUM", "medium"), ("HIGH", "high")],
                 "Lower is faster and softer.\nAuto is Medium on laptops and handhelds, else High.",
                 "desktop", "rt_quality"),
            ]),
        ],
    },
    "audio_settings": {
        "screen": "audio_settings_screen",
        "header": ("header_profile_audio_settings", f"{PE}/audio_settings/header_profile_audio_settings"),
        # (30, as the Xbox's lists, with the help line a little lower, as
        # Network Setup's)
        "spacing": 30,
        "help_top": 376,
        # (room for two lines of help above the bar: the rows end at 338)
        "help_widget_top": 364,
        "rows": [
            ("MASTER VOLUME:", "audio.volume", VOLUMES, "Adjust the overall volume.", None),
            ("MUSIC VOLUME:", "audio.music_volume", VOLUMES, "Adjust the music volume.", None),
            ("EFFECTS VOLUME:", "audio.effects_volume", VOLUMES,
             "Adjust the effects and speech volume.", None),
            # (port/linux/game/menu_tags.c adds the system's outputs; a name
            # too long for the spinner scrolls while its row has the focus:
            # menu_functions.c's pc_menu_text_marquee)
            ("OUTPUT DEVICE:", "audio.device", [("DEFAULT", "default")],
             "Choose the audio output device.", "desktop"),
            # (read when the game starts: dsound_sdl.c)
            ("SPEAKERS:", "audio.channels", [("AUTO", "auto"), ("STEREO", "stereo"), ("5.1", "5.1"), ("7.1", "7.1")],
             "Stereo or surround. Takes effect on restart.", "desktop"),
            # (audio.spatial: the HRTF and the reverb as one, port_config.c's
            # config_audio_spatial_word, an older file's two while it isn't set;
            # menu_functions.c writes it with config_audio_spatial_choose)
            ("3D AUDIO:", "audio.spatial", [("OFF", "off"), ("REVERB", "reverb"), ("HEADPHONES", "headphones"),
                                       ("AUTO", "auto")],
             "Headphones is the Xbox's 3D sound and echo.\nReverb alone suits speakers.", None),
            ("DOPPLER:", "audio.doppler", ON_OFF,
             "Pitch shift of moving sounds, as on the Xbox.", None),
            ("HIT SOUNDS:", "audio.hit_sounds", ON_OFF,
             "A tone when your shot hits another player.", None),
            # (the mods folder's tag files: port/common/content/game/mods.c, docs/mods.md)
            ("MODS:", "game.mods", ON_OFF,
             "Sound tags from the mods folder replace a map's.\nLocal games only.", None),
        ],
    },
    # (chat.quick_messages, a list of lines, is in config.toml alone. The
    # Delta profile's privacy rows, PR #382's, are its own page:
    # CHUPATHINGY_ONLY)
    "network_setup": {
        "screen": "network_settings_screen",
        "header": ("header_profile_network_settings", f"{PE}/network_setup/header_profile_network_settings"),
        # (30, as the Xbox's lists, with the help line a little lower for its
        # ten rows, JOIN SCREEN among them: the last, PRIVACY, ends at 371,
        # as Privacy's)
        "spacing": 30,
        "help_top": 376,
        # (its help is its own text, which menu_functions.c reads from its
        # help_strings, and sets to how INSTALL UPDATE's install goes)
        "help_text": True,
        "rows": [
            ("INTERNET PLAY:", "network.online", ON_OFF,
             "Host and join games over the internet.", None),
            ("UPNP PORT FORWARDING:", "network.allow_upnp", ON_OFF,
             "Ask the router to forward the game's port.", NOT_CONSOLE),
            ("MAP DOWNLOADS:", "network.map_downloads", [("ASK", "ask"), ("ALWAYS", "always"), ("NEVER", "never")],
             "Download missing maps, for games and playlists.", NOT_CONSOLE),
            # (port/linux/src/map_download.c, "From the host": its help is the
            # disclaimer, the one place besides the download's own question
            # where ALWAYS can be picked)
            ("MAPS FROM HOSTS:", "network.map_downloads_from_host",
             [("OFF", "off"), ("ASK", "ask"), ("ALWAYS", "always")],
             "Maps sent by the host. Not checked.", "desktop android"),
            ("JOIN FROM CLIPBOARD:", "network.join_from_clipboard",
             [("ASK", "ask"), ("ALWAYS", "always"), ("NEVER", "never")],
             "Join a game from an invite link on the clipboard.", NOT_CONSOLE),
            ("COPY INVITE LINK:", "network.copy_to_clipboard", ON_OFF,
             "Copy your game's invite link when you host.", NOT_CONSOLE),
            ("JOIN SCREEN:", "display.join_screen", ON_OFF,
             "Show the loading screen while joining a game.", "desktop android"),
        ],
        "views": [
            # (update.channel's help is update.h's UPDATE_CHANNEL_HELP, as
            # the setup screen shows it, on two lines to fit the help line)
            ("updates", "UPDATES", "Update checks, and which builds you get.", [
                ("CHECK FOR UPDATES:", "update.auto", ON_OFF,
                 "Check for a new version at startup.", NOT_CONSOLE),
                ("CHANNEL:", "update.channel", [("RELEASE", "release"), ("TESTING", "testing"), ("NIGHTLY", "nightly")],
                 UPDATE_CHANNEL_HELP.replace(". ", ".\n", 1), NOT_CONSOLE),
                # (shown once a newer version is found; how the install
                # goes is its value and the help line: menu_functions.c)
                INSTALL_UPDATE,
            ]),
            ("chat", "CHAT", "Text chat and the word filter.", [
                ("CHAT:", "chat.enabled", ON_OFF, "Text chat with other players.", NOT_CONSOLE),
                ("SHOW CHAT:", "chat.show", [("ALL", "all"), ("TEAM", "team"), ("OFF", "off")],
                 "Choose whose chat lines show.", NOT_CONSOLE),
                ("WORD FILTER:", "chat.filter", [("MASK", "mask"), ("HIDE", "hide"), ("SHOW", "show")],
                 "Mask, hide or show blocked words.", NOT_CONSOLE),
                ("STREAMER MODE:", "chat.streamer_mode", ON_OFF,
                 "Show players in chat by team, not by name.", NOT_CONSOLE),
            ]),
            ("privacy", "PRIVACY", "What stats and reports are sent.", [
                ("HOSTED GAME STATS:", "network.report_hosted_games", ON_OFF,
                 "Send stats of games you host to the game list.", NOT_CONSOLE),
                ("DELTA STATS:", "network.report_events", ON_OFF,
                 "Record games you host for Delta match pages.", NOT_CONSOLE),
                ("JOINED GAME STATS:", "network.report_joined_games", ON_OFF,
                 "Add games you join to your game list profile.", NOT_CONSOLE),
                ("CRASH REPORTS:", "crash_reports.upload", [("ASK", "ask"), ("YES", "yes"), ("NO", "no")],
                 "Send crash reports to the developers.", "desktop"),
                ("DISCORD STATUS:", "discord.presence", [("FULL", "full"), ("MINIMAL", "minimal"), ("OFF", "off")],
                 "Choose what your Discord status shows.", "desktop"),
                ("DISCORD SERVER NAME:", "discord.show_server_name", [("SHOW", "true"), ("HIDE", "false")],
                 "Show the game's name on Discord.", "desktop"),
                ("DISCORD INVITES:", "discord.show_join", ON_OFF,
                 "Let Discord friends join your public game.", "desktop"),
            ]),
        ],
    },
}

# the Controls screen's device settings (CONTROLS_SCREEN): the mouse's
# (config.toml's), and the controller's (the profile's; its button layout is
# the BUTTON LAYOUT row of Controller Buttons' list, CONTROLLER_PRESETS)
MOUSE_ROWS = [
    ("HORIZONTAL SENSITIVITY:", "input.mouse_sensitivity", SENSITIVITIES,
     "Adjust the horizontal look sensitivity.", NOT_CONSOLE),
    ("VERTICAL SENSITIVITY:", "input.mouse_vertical_sensitivity", [("SAME", "0")] + SENSITIVITIES,
     "Adjust the vertical look sensitivity.", NOT_CONSOLE),
    ("INVERT VERTICAL AXIS:", "input.invert_mouse", YES_NO,
     "Moving the mouse forward looks down.", NOT_CONSOLE),
    ("AIM ASSIST:", "input.mouse_aim_assist", ON_OFF,
     "Use controller aim assist with the mouse.", NOT_CONSOLE),
    ("ZOOM SENSITIVITY:", "input.mouse_zoom_sensitivity", ZOOM_SENSITIVITIES,
     "How fast the mouse turns while zoomed in.", NOT_CONSOLE),
]
GAMEPAD_ROWS = [
    ("LOOK SENSITIVITY:", "profile.look_sensitivity", [(str(step), str(step)) for step in range(1, 11)],
     "Adjust the look sensitivity.", None),
    ("ZOOM SENSITIVITY:", "input.stick_zoom_sensitivity", ZOOM_SENSITIVITIES,
     "How fast the stick turns while zoomed in.", None),
    ("INVERT LOOK:", "profile.invert_look", YES_NO, "Pushing the right stick up looks down.", None),
    ("INVERT FLIGHT:", "profile.flight_inversion", YES_NO,
     "Pushing up flies down in flying vehicles.", None),
    ("AUTO-CENTER LOOK:", "profile.autocenter", YES_NO,
     "Level the view while walking.", None),
    ("STICK LAYOUT:", "profile.joystick_preset",
     [("DEFAULT", "0"), ("SOUTHPAW", "1"), ("LEGACY", "2"), ("LEGACY SOUTHPAW", "3")],
     "Change the thumbstick layout.", None),
    ("VIBRATION:", "profile.vibration", ON_OFF, "Rumble the controller.", None),
    ("IN-GAME HELP:", "profile.ingame_help", ON_OFF, "Show control hints during play.", None),
]

# the controller's GYRO page (gyro aiming: port/common/input/host/gyro_aim.c, the
# input.gyro_* settings), the desktop's and Android's. The Switch's port has
# its own page (its tools/switch_menus.py adds GYRO to CONTROLLER_PAGES and
# its rows), so this one is left out when CONTROLLER_PAGES has GYRO already
GYRO_SENSITIVITIES = [(f"{value:g}", f"{value:g}") for value in
                      (0.25, 0.5, 0.75, 1, 1.25, 1.5, 2, 2.5, 3, 4, 5, 6, 7, 8, 9, 10)]
GYRO_DEADZONES = [("OFF", "0")] + [(f"{value:g}", f"{value:g}") for value in (0.25, 0.5, 0.75, 1, 1.5, 2, 3, 5, 10)]
GYRO_PLATFORMS = "desktop android"
GYRO_ROWS = [
    ("GYRO AIM:", "input.gyro_aim", ON_OFF + [("ONLY ON ZOOM", "zoom")],
     "Turn the view with the gyroscope.", GYRO_PLATFORMS),
    ("HORIZONTAL SENSITIVITY:", "input.gyro_sensitivity_horizontal", GYRO_SENSITIVITIES,
     "How far the view turns left and right.", GYRO_PLATFORMS),
    ("VERTICAL SENSITIVITY:", "input.gyro_sensitivity_vertical", GYRO_SENSITIVITIES,
     "How far the view turns up and down.", GYRO_PLATFORMS),
    ("HORIZONTAL AXIS:", "input.gyro_horizontal_axis", [("YAW", "yaw"), ("ROLL", "roll")],
     "Turn the controller, or tilt it like a wheel.", GYRO_PLATFORMS),
    ("INVERT HORIZONTAL:", "input.gyro_invert_horizontal", YES_NO,
     "Turning it right looks left.", GYRO_PLATFORMS),
    ("INVERT VERTICAL:", "input.gyro_invert_vertical", YES_NO,
     "Tilting it up looks down.", GYRO_PLATFORMS),
    ("DEADZONE:", "input.gyro_deadzone", GYRO_DEADZONES,
     "Ignore motion slower than this, in degrees a second.", GYRO_PLATFORMS),
]

# Controls Setup: the keyboard and mouse's actions, in groups (the order of
# port/linux/game/menu_functions.c's table of them), then the mouse's
# settings (MOUSE_ROWS) in the same list
CONTROL_GROUPS = ["MOVEMENT", "WEAPONS", "ACTIONS", "MOUSE"]
CONTROL_ROWS = 9

# the profile menu's words for what its items now open
STRING_OVERRIDES = {
    f"{PE}/profile_edit_descriptions": [
        "Rename this profile.\\n\\n\\nProfile:",
        "Change the current profile's\\nfree-for-all multiplayer color.\\n\\nProfile:",
        "Change the keyboard, mouse\\nand controller settings.\\n\\nProfile:",
        "Adjust the video and\\ninterface settings.\\n\\nProfile:",
        "Adjust the audio settings.\\n\\n\\nProfile:",
        "Adjust the network, chat\\nand privacy settings.\\n\\nProfile:",
        "About Chupathingy.\\n\\n\\nProfile:",
    ],
}


def attributes(pairs: list) -> str:
    return "".join(f" {key}={quoteattr(str(value))}" for key, value in pairs if value is not None)


def _widget(name: str, pairs: list, inner: list) -> list:
    return [f"\t<widget{attributes([('name', name)] + pairs)}>", *[f"\t\t{line}" for line in inner], "\t</widget>"]


def _strings(name: str, texts: list) -> list:
    return [f"\t<strings{attributes([('name', name)])}>",
            *[f"\t\t<string{attributes([('text', text)])}/>" for text in texts], "\t</strings>"]


def _button(name: str, caption: int, handlers: list) -> list:
    pairs = [("type", "text"), ("width", 128), ("height", 24), ("bitmap", "bitmaps/text_button_background"),
             ("string_list", "strings/common_button_captions"), ("string_index", caption), ("font", "ui\\small_ui"),
             ("color", "#FFFFFFFF"), ("align", "center"), ("text_y", 2)]
    return _widget(name, pairs, handlers + ['<on event="left_mouse" run="mouse emit accept event"/>'])


def _screen(folder: str, spec: dict, rows: list, list_inputs: list, list_handlers: list, extra: list) -> list:
    """a screen: its header, the list of rows (with the help line as its
    description), and the buttons"""
    base = folder if folder.startswith("main_menu/") else f"{PE}/{folder}"
    header, header_bitmap = spec["header"]
    lines = []
    lines += _widget(f"{base}/{spec['screen']}",
                     [("width", 640), ("height", 480), ("flags", "pass_unhandled_to_focused_child pause_game"),
                      ("bitmap", "bitmaps/gradient")],
                     [*_back_handlers(spec),
                      f'<child{attributes([("widget", f"{base}/{header}")])}/>',
                      f'<child{attributes([("widget", f"{base}/options_menu")])}/>'])
    lines += _widget(f"{base}/{header}", [("controller", 1), ("left", 35), ("top", 11), ("width", 605), ("height", 59),
                                          ("bitmap", header_bitmap)], [])
    # (a help of its own text, set by its screen's function: help_text)
    lines += _widget(f"{base}/help", [("type", "text"), ("controller", 1), ("left", 68),
                                      ("top", spec.get("help_widget_top", spec.get("help_top", 350))),
                                      ("width", 482), ("height", 60),
                                      ("string_list", None if spec.get("help_text") else f"{base}/help_strings"),
                                      ("font", "ui\\large_ui"), ("color", "#FFFFFFFF")], [])
    children = [f'<data input="{name}"/>' for name in list_inputs] + list_handlers
    # (each row: its widget, platform, and the place it is in, else the next)
    for index, (row, platform, *place) in enumerate(rows):
        y = 73 + (place[0] if place else index) * spec["spacing"]
        children.append(f'<child{attributes([("widget", row), ("x", 54), ("y", y), ("platform", platform)])}/>')
    children.append(f'<child{attributes([("widget", f"{base}/button_bar"), ("y", 414)])}/>')
    lines += _widget(f"{base}/options_menu",
                     [("type", "column_list"), ("width", 640), ("height", 480),
                      ("flags", "pass_unhandled_to_focused_child up_down_tabs_children"),
                      ("description", f"{base}/help")], children)
    buttons = [f'<child{attributes([("widget", f"{base}/button_defaults"), ("y", 1)])}/>']
    buttons += [f'<child{attributes([("widget", f"{base}/button_ok"), ("x", 380), ("y", 1)])}/>',
                '<child widget="common_button_cancel" x="510" y="1"/>']
    lines += _widget(f"{base}/button_bar",
                     [("type", "column_list"), ("width", 640), ("height", 28),
                      ("flags", "pass_unhandled_to_focused_child left_right_tabs_items")], buttons)
    lines += extra
    return lines


def _back_handlers(spec: dict) -> list:
    """a screen's B and Back: back, or with VIEWS out of the nested list
    first (menu_functions.c's "port settings back")"""
    if spec.get("views"):
        return ['<on event="b" run="port settings back"/>', '<on event="back" run="port settings back"/>']
    return ['<on event="b" back="true"/>', '<on event="back" back="true"/>']


# A screen's VIEWS ("views": (name, label, help, rows)) are nested lists in
# the same screen: a row of its list (op_link_<name>, its label alone) opens
# one, and B goes back out of it (port/linux/game/menu_functions.c's "port
# settings view" and "port settings back"). Each list's rows follow a mark,
# an empty widget named view_<name> (view_main for the screen's own rows);
# rows before any mark are in every list, and a mark of two names
# (view_gamepad_buttons) is in both. menu_functions.c shows the rows of the
# list open, in the places their list gives them, and hides the rest.


def _row_key(row: tuple) -> str:
    label, setting, choices, _, platform, *named = row
    return named[0] if named else setting.split(".", 1)[1]


def _layout(spec: dict) -> list:
    """the list's children in order: ("mark", view), ("row", row, key,
    place, label index) or ("link", view, key, place, label index); and the
    labels and helps by label index"""
    entries, labels, helps = [], [], []
    same = spec.get("same_place", ())

    def add(rows: list) -> int:
        place = -1
        for row in rows:
            key = _row_key(row)
            if row[1] not in same and key not in same:
                place += 1
            entries.append(("row", row, key, place, len(labels)))
            labels.append(row[0])
            helps.append(row[3])
        return place

    views = spec.get("views", [])
    if views:
        entries.append(("mark", "main"))
    place = add(spec["rows"])
    for view, label, help_text, _ in views:
        place += 1
        entries.append(("link", view, f"link_{view}", place, len(labels)))
        labels.append(label)
        helps.append(help_text)
    for view, _, _, rows in views:
        entries.append(("mark", view))
        add(rows)
    return entries, labels, helps


def _setting_row(base: str, row: tuple, key: str, label_index: int) -> list:
    """a setting's row: its label and its spinner"""
    label, setting, choices, _, platform, *_ = row
    lines = _widget(f"{base}/op_{key}", [("width", 512), ("height", 28), ("flags", "pass_unhandled_to_focused_child"),
                                         ("bitmap", "bitmaps/option_bkds"), ("color", "#FF2896FF"),
                                         ("platform", platform)],
                    [f'<child{attributes([("widget", f"{base}/{key}_label")])}/>',
                     f'<child{attributes([("widget", f"{base}/{key}_spinner"), ("x", 320), ("y", 1)])}/>'])
    lines += _widget(f"{base}/{key}_label",
                     [("type", "text"), ("controller", 1), ("width", 300), ("height", 22),
                      ("string_list", f"{base}/labels"), ("string_index", label_index), ("font", "ui\\large_ui"),
                      ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 4)], [])
    lines += _widget(f"{base}/{key}_spinner",
                     [("type", "spinner"), ("left", 3), ("top", 2), ("width", 147), ("height", 20),
                      ("flags", "pass_unhandled_to_focused_child left_right_tabs_items"),
                      ("strings", "|".join(shown for shown, _ in choices)), ("setting", setting),
                      ("values", "|".join(value for _, value in choices)), ("font", "ui\\large_ui"),
                      ("color", "#FF2896FF"), ("align", "center"), ("text_y", 1),
                      ("header_bitmap", "bitmaps/arrow_sm_left"), ("footer_bitmap", "bitmaps/arrow_sm_right"),
                      ("header_bounds", "7 -6 19 0"), ("footer_bounds", "7 150 19 156")],
                     ['<on event="created" run="port setting load"/>'])
    return lines


def _action_row(base: str, row: Action, key: str, label_index: int) -> list:
    """an Action's row: its label, and its value (a text of its own, which
    its function sets)"""
    label, _, run, _, platform, *_ = row
    lines = _widget(f"{base}/op_{key}", [("width", 512), ("height", 28), ("flags", "pass_unhandled_to_focused_child"),
                                         ("bitmap", "bitmaps/option_bkds"), ("color", "#FF2896FF"),
                                         ("platform", platform)],
                    [f'<on event="a" run="{run}"/>', f'<on event="start" run="{run}"/>',
                     '<on event="left_mouse" run="mouse emit accept event"/>',
                     f'<child{attributes([("widget", f"{base}/{key}_label")])}/>',
                     f'<child{attributes([("widget", f"{base}/{key}_value"), ("x", 320), ("y", 1)])}/>'])
    lines += _widget(f"{base}/{key}_label",
                     [("type", "text"), ("controller", 1), ("width", 300), ("height", 22),
                      ("string_list", f"{base}/labels"), ("string_index", label_index), ("font", "ui\\large_ui"),
                      ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 4)], [])
    lines += _widget(f"{base}/{key}_value",
                     [("type", "text"), ("controller", 1), ("width", 170), ("height", 22), ("font", "ui\\large_ui"),
                      ("color", "#FF2896FF"), ("align", "center"), ("text_y", 3), ("text_flags", "no_focus_test")], [])
    return lines


# the nested lists whose row shows a value beside its label, what is set in
# it (a text menu_functions.c sets: MODERN LIGHTING's, lighting_link_show)
VALUED_LINKS = {"lighting"}


def _link_row(base: str, key: str, label_index: int, valued: bool = False) -> list:
    """a row that opens a nested list (VIEWS): its label alone, or with
    valued its value too"""
    children = [f'<child{attributes([("widget", f"{base}/{key}_label")])}/>']
    if valued:
        children.append(f'<child{attributes([("widget", f"{base}/{key}_value"), ("x", 320), ("y", 1)])}/>')
    lines = _widget(f"{base}/op_{key}", [("width", 512), ("height", 28), ("flags", "pass_unhandled_to_focused_child"),
                                         ("bitmap", "bitmaps/option_bkds"), ("color", "#FF2896FF")],
                    ['<on event="a" run="port settings view"/>', '<on event="start" run="port settings view"/>',
                     '<on event="left_mouse" run="mouse emit accept event"/>'] + children)
    if valued:
        lines += _widget(f"{base}/{key}_value",
                         [("type", "text"), ("controller", 1), ("width", 170), ("height", 22), ("font", "ui\\large_ui"),
                          ("color", "#FF2896FF"), ("align", "center"), ("text_y", 3), ("text_flags", "no_focus_test")],
                         [])
    lines += _widget(f"{base}/{key}_label",
                     [("type", "text"), ("controller", 1), ("width", 300), ("height", 22),
                      ("string_list", f"{base}/labels"), ("string_index", label_index), ("font", "ui\\large_ui"),
                      ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 4)], [])
    return lines


def _mark(base: str, view: str) -> list:
    return _widget(f"{base}/view_{view}", [("width", 1), ("height", 1)], [])


# the platforms a row's platform names, each packed on its own
# (_packed_places): in the order a widget's children for them are written
PLATFORMS = ("desktop", "android", "switch", CONSOLE)


def _platforms(platform) -> list:
    """the platforms a row is on"""
    return list(PLATFORMS) if platform is None else [name for name in PLATFORMS if name in platform.split()]


def _on_console(platform) -> bool:
    return platform is None or CONSOLE in platform.split()


def _packed_places(rows: list) -> list:
    """a list's children ((widget, platform, place)) with each platform's
    rows packed. A row is in the views its mark names (view_<name>[_<name>],
    the mark before it; before any mark, in every view: menu_functions.c's
    views_show). In the first view a row is in, the places its rows take
    that a platform shows none in are empty there, and a row on that
    platform moves up by those above it, as another child of the same widget
    for the platforms it moves the same for (the first child, the places as
    they were, for the platforms it does not move on). With no row left out
    on any platform, the children are as they were."""
    marks = [row[0].rsplit("/", 1)[-1] for row in rows]
    # (a list without marks is one view)
    every = {view for mark in marks if mark.startswith("view_") for view in mark[5:].split("_")} or {"main"}
    views, mark = [], None
    for name in marks:
        if name.startswith("view_"):
            mark = name[5:].split("_")
        views.append(mark if mark is not None else sorted(every))
    packed = []
    for index, (widget, platform, place) in enumerate(rows):
        if marks[index].startswith("view_") or not views[index]:
            packed.append((widget, platform, place))
            continue
        view = views[index][0]
        part = [row for other, row in enumerate(rows)
                if not marks[other].startswith("view_") and view in views[other]]
        taken = {other_place for _, _, other_place in part}
        moves = {}
        for name in _platforms(platform):
            shown = {other_place for _, other_platform, other_place in part if name in _platforms(other_platform)}
            moves.setdefault(sum(1 for empty in taken - shown if empty < place), []).append(name)
        if list(moves) == [0]:
            packed.append((widget, platform, place))
            continue
        for higher, names in sorted(moves.items()):
            packed.append((widget, " ".join(names), place - higher))
    return packed


def _setting_rows(base: str, spec: dict) -> tuple:
    """a settings screen's list children ((widget, platform, place)) and
    the widgets of its rows, labels and helps"""
    entries, labels, helps = _layout(spec)
    rows, extra = [], []
    # (a row that opens a nested list none of whose rows the consoles show
    # is left out there too)
    views = {view: view_rows for view, _, _, view_rows in spec.get("views", [])}
    for entry in entries:
        if entry[0] == "mark":
            # (a list that scrolls has its mark at the last place whose row
            # ends above the help line: the window's bottom, menu_functions.c's
            # views_scroll; the marks are not drawn)
            place = 0
            if entry[1] in spec.get("scrolls", ()):
                place = (spec.get("help_top", 350) - 28 - 73) // spec["spacing"]
            rows.append((f"{base}/view_{entry[1]}", None, place))
            extra += _mark(base, entry[1])
        elif entry[0] == "link":
            _, view, key, place, label_index = entry
            shown = any(_on_console(row[4]) for row in views[view])
            # (a list every row of which is on the same few platforms opens
            # only there: HDR SETUP on the desktop alone)
            platforms = {row[4] for row in views[view]}
            if None in platforms:
                platform = None if shown else NOT_CONSOLE
            else:
                names = {name for names in platforms for name in names.split()}
                platform = " ".join(name for name in [*NOT_CONSOLE.split(), CONSOLE] if name in names)
            rows.append((f"{base}/op_{key}", platform, place))
            extra += _link_row(base, key, label_index, view in VALUED_LINKS)
        else:
            _, row, key, place, label_index = entry
            rows.append((f"{base}/op_{key}", row[4], place))
            if isinstance(row, Action):
                extra += _action_row(base, row, key, label_index)
            else:
                extra += _setting_row(base, row, key, label_index)
    # (the help of the row whose label is string n is n + 1: the buttons' is 0)
    strings = _strings(f"{base}/labels", labels)
    strings += _strings(f"{base}/help_strings", [""] + [text.replace("\n", "\\n") for text in helps])
    return _packed_places(rows) if spec.get("consoles", True) else rows, extra, strings


def _setting_screen(folder: str, spec: dict) -> list:
    base = folder if folder.startswith("main_menu/") else f"{PE}/{folder}"
    rows, extra, strings = _setting_rows(base, spec)
    extra += _button(f"{base}/button_defaults", 3, ['<on event="a" run="port settings defaults"/>',
                                                    '<on event="start" run="port settings defaults"/>'])
    extra += _button(f"{base}/button_ok", 1, ['<on event="a" run="port settings save" back="true"/>',
                                              '<on event="start" run="port settings save" back="true"/>'])
    handlers = ['<on event="created" run="port settings views init"/>'] if spec.get("views") else []
    return _screen(folder, spec, rows, ["port settings help"], handlers, extra + strings)


# Controls Setup (CONTROLS_SCREEN): every device's controls in one list,
# chosen by its first row (DEVICE), as Halo PC's Controls Setup chose a
# device. The keyboard and mouse: SHOW chooses a group of the keys
# (menu_functions.c's controls[]) or the mouse's settings (MOUSE_ROWS). The
# controller: SHOW chooses its settings (the button layout, then
# GAMEPAD_ROWS) or its buttons: each action's button, which A sets
# ("controller begin binding": the next button pressed, swapped with the
# action that had it, confirmed with A), making the layout Custom
# (config.toml's controls.controller_layout). Its rows are VIEWS' marks'
# lists, by the two SHOWs (menu_functions.c's "port controls update", which
# writes the help line too, by the controller's own names for its buttons).
CONTROLS_SCREEN = "controls_setup"
CONTROLS_DEVICES = ["KEYBOARD/MOUSE", "GAMEPAD"]
CONTROLLER_PAGES = ["SETTINGS", "BUTTONS"]
CONTROLLER_PRESETS = ["DEFAULT", "SWAP TRIGGERS", "SWAP A, L TRIGGER", "SWAP B, L TRIGGER", "SWAP B, R STICK",
                      "BUMPER JUMPER", "CUSTOM"]
# (port/linux/game/menu_functions.c's button_row_actions, in order)
CONTROLLER_ACTIONS = ["FIRE:", "GRENADE:", "MELEE:", "JUMP:", "ACTION / RELOAD:", "SWITCH WEAPON:",
                      "SWITCH GRENADE:", "FLASHLIGHT:", "CROUCH:", "ZOOM:"]
CONTROLS_SPEC = {"screen": "controls_settings_screen", "spacing": 24, "help_top": 368, "help_text": True,
                 "header": ("header_profile_controls_settings",
                            f"{PE}/controls_setup/header_profile_controls_settings")}


def _chooser(base: str, key: str, label: str, values: list) -> list:
    """a row of a label and a wide spinner of no setting (DEVICE, SHOW)"""
    lines = _widget(f"{base}/op_{key}", [("width", 512), ("height", 28), ("flags", "pass_unhandled_to_focused_child"),
                                         ("bitmap", "bitmaps/option_bkds"), ("color", "#FF2896FF")],
                    [f'<child{attributes([("widget", f"{base}/{key}_label")])}/>',
                     f'<child{attributes([("widget", f"{base}/{key}_spinner"), ("x", 200), ("y", 1)])}/>'])
    lines += _widget(f"{base}/{key}_label",
                     [("type", "text"), ("controller", 1), ("width", 200), ("height", 22), ("text", label),
                      ("font", "ui\\large_ui"), ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 4)], [])
    lines += _widget(f"{base}/{key}_spinner",
                     [("type", "spinner"), ("left", 3), ("top", 2), ("width", 297), ("height", 20),
                      ("flags", "pass_unhandled_to_focused_child left_right_tabs_items"),
                      ("strings", "|".join(values)), ("font", "ui\\large_ui"), ("color", "#FF2896FF"),
                      ("align", "center"), ("text_y", 1), ("header_bitmap", "bitmaps/arrow_sm_left"),
                      ("footer_bitmap", "bitmaps/arrow_sm_right"), ("header_bounds", "7 -6 19 0"),
                      ("footer_bounds", "7 300 19 306")], [])
    return lines


def _controls_rows() -> tuple:
    """Controls Setup's list children ((widget, platform, place)) and the
    widgets of its rows"""
    base = f"{PE}/{CONTROLS_SCREEN}"
    rows, extra, labels, helps = [], [], [], []

    def mark(view: str):
        nonlocal extra
        rows.append((f"{base}/view_{view}", None, 0))
        extra += _mark(base, view)

    def settings(setting_rows: list, first: int):
        nonlocal extra
        for place, row in enumerate(setting_rows, first):
            key = _row_key(row)
            rows.append((f"{base}/op_{key}", row[4], place))
            extra += _setting_row(base, row, key, len(labels))
            labels.append(row[0])
            helps.append(row[3])

    # (the consoles have the controller's settings alone: no keyboard or
    # mouse, and no buttons page, which HALO_CONSOLE_NO_CONTROLS leaves out;
    # menu_functions.c shows the controller's settings when the list has no
    # DEVICE. They keep BUTTON LAYOUT, the profile's presets without Custom,
    # as the Xbox's Controller Settings had: a spinner of their own,
    # layout_console_spinner, which menu_functions.c's console_layout_* read
    # and set)
    rows.append((f"{base}/op_device", NOT_CONSOLE, 0))
    extra += _chooser(base, "device", "DEVICE:", CONTROLS_DEVICES)
    # the keyboard and mouse's
    mark("keyboard_mouse")
    rows.append((f"{base}/op_group", NOT_CONSOLE, 1))
    extra += _chooser(base, "group", "SHOW:", CONTROL_GROUPS)
    mark("keyboard")
    for index in range(CONTROL_ROWS):
        row = f"{base}/op_command_{index + 1}"
        rows.append((row, NOT_CONSOLE, index + 2))
        extra += _widget(row, [("width", 512), ("height", 28), ("flags", "pass_unhandled_to_focused_child"),
                               ("bitmap", "bitmaps/option_bkds"), ("color", "#FF2896FF")],
                         ['<on event="a" run="controls begin binding"/>',
                          '<on event="start" run="controls begin binding"/>',
                          '<on event="left right stick_left stick_right white black" run="controls binding slot"/>',
                          f'<child{attributes([("widget", f"{base}/command_label")])}/>',
                          f'<child{attributes([("widget", f"{base}/command_binding"), ("x", 200)])}/>',
                          f'<child{attributes([("widget", f"{base}/command_binding"), ("x", 356)])}/>'])
    extra += _widget(f"{base}/command_label",
                     [("type", "text"), ("controller", 1), ("width", 200), ("height", 22), ("font", "ui\\large_ui"),
                      ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 4)], [])
    extra += _widget(f"{base}/command_binding",
                     [("type", "text"), ("controller", 1), ("width", 152), ("height", 22), ("font", "ui\\small_ui"),
                      ("color", "#FF2896FF"), ("align", "center"), ("text_y", 5), ("text_flags", "no_focus_test")],
                     [])
    mark("mouse")
    settings(MOUSE_ROWS, 2)
    # the controller's (GYRO_ROWS' page too, unless the Switch's own is
    # added: GYRO_PLATFORMS)
    gyro = "GYRO" not in CONTROLLER_PAGES
    mark("gamepad_buttons_gyro" if gyro else "gamepad_buttons")
    rows.append((f"{base}/op_page", NOT_CONSOLE, 1))
    extra += _chooser(base, "page", "SHOW:", [*CONTROLLER_PAGES, "GYRO"] if gyro else CONTROLLER_PAGES)
    mark("gamepad")
    rows.append((f"{base}/op_layout", None, 2))
    extra += _widget(f"{base}/op_layout", [("width", 512), ("height", 28), ("flags", "pass_unhandled_to_focused_child"),
                                           ("bitmap", "bitmaps/option_bkds"), ("color", "#FF2896FF")],
                     [f'<child{attributes([("widget", f"{base}/layout_label")])}/>',
                      f'<child{attributes([("widget", f"{base}/layout_spinner"), ("x", 320), ("y", 1), ("platform", NOT_CONSOLE)])}/>',
                      f'<child{attributes([("widget", f"{base}/layout_console_spinner"), ("x", 320), ("y", 1), ("platform", CONSOLE)])}/>'])
    extra += _widget(f"{base}/layout_label",
                     [("type", "text"), ("controller", 1), ("width", 300), ("height", 22), ("text", "BUTTON LAYOUT:"),
                      ("font", "ui\\large_ui"), ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 4)], [])
    for name, presets in (("layout_spinner", CONTROLLER_PRESETS), ("layout_console_spinner", CONTROLLER_PRESETS[:-1])):
        extra += _widget(f"{base}/{name}",
                         [("type", "spinner"), ("left", 3), ("top", 2), ("width", 147), ("height", 20),
                          ("flags", "pass_unhandled_to_focused_child left_right_tabs_items"),
                          ("strings", "|".join(presets)), ("font", "ui\\large_ui"), ("color", "#FF2896FF"),
                          ("align", "center"), ("text_y", 1), ("header_bitmap", "bitmaps/arrow_sm_left"),
                          ("footer_bitmap", "bitmaps/arrow_sm_right"), ("header_bounds", "7 -6 19 0"),
                          ("footer_bounds", "7 150 19 156")], [])
    settings(GAMEPAD_ROWS, 3)
    mark("buttons")
    for index, label in enumerate(CONTROLLER_ACTIONS):
        rows.append((f"{base}/op_button_{index + 1}", NOT_CONSOLE, index + 2))
        extra += _widget(f"{base}/op_button_{index + 1}",
                         [("width", 512), ("height", 28), ("flags", "pass_unhandled_to_focused_child"),
                          ("bitmap", "bitmaps/option_bkds"), ("color", "#FF2896FF")],
                         ['<on event="a" run="controller begin binding"/>',
                          '<on event="start" run="controller begin binding"/>',
                          f'<child{attributes([("widget", f"{base}/button_label_{index + 1}")])}/>',
                          f'<child{attributes([("widget", f"{base}/button_value"), ("x", 323), ("y", 1)])}/>'])
        extra += _widget(f"{base}/button_label_{index + 1}",
                         [("type", "text"), ("controller", 1), ("width", 300), ("height", 22), ("text", label),
                          ("font", "ui\\large_ui"), ("color", "#FF2896FF"), ("text_x", 13), ("text_y", 4)], [])
    extra += _widget(f"{base}/button_value",
                     [("type", "text"), ("controller", 1), ("width", 147), ("height", 22), ("font", "ui\\large_ui"),
                      ("color", "#FF2896FF"), ("align", "center"), ("text_y", 3), ("text_flags", "no_focus_test")], [])
    if gyro:
        mark("gyro")
        settings(GYRO_ROWS, 2)
    # (the settings' labels and helps, by label as the settings screens';
    # the other rows' helps are menu_functions.c's own)
    extra += _strings(f"{base}/labels", labels)
    extra += _strings(f"{base}/help_strings", [""] + helps)
    return _packed_places(rows), extra


# (the list's: its rows filled in and the help written each frame; on its
# way out, the profile it began editing, if it did, let go of)
CONTROLS_LIST_INPUTS = ["port controls update"]
CONTROLS_LIST_HANDLERS = ['<on event="created" run="port controls init"/>',
                          '<on event="deleted" run="port controls closed"/>']


def _controls_screen() -> list:
    base = f"{PE}/{CONTROLS_SCREEN}"
    rows, extra = _controls_rows()
    extra += _button(f"{base}/button_defaults", 3, ['<on event="a" run="port controls defaults"/>',
                                                    '<on event="start" run="port controls defaults"/>'])
    extra += _button(f"{base}/button_ok", 1, ['<on event="a" run="port controls accept" back="true"/>',
                                              '<on event="start" run="port controls accept" back="true"/>'])
    return _screen(CONTROLS_SCREEN, CONTROLS_SPEC, rows, CONTROLS_LIST_INPUTS, CONTROLS_LIST_HANDLERS, extra)


# the profile menu's rows (the PC style's) that open DISPLAY's and ONLINE's
# screens, laid out as the profile menu is: each the row's string of
# profile_edit_options, its top, and the screen's folder (CONTROLS' row is
# the PC version's own: WIDGET_PATCHES)
PROFILE_ROWS = {
    "display": (13, 177, "video_settings"),
    "online": (15, 243, "network_setup"),
}


def _profile_row(name: str) -> list:
    string_index, top, folder = PROFILE_ROWS[name]
    screen = f"{PE}/{folder}/{SCREENS[folder]['screen']}"
    return _widget(f"{PE}/{name}_profile_item",
                   [("type", "text"), ("left", 51), ("top", top), ("width", 232), ("height", 32),
                    ("bitmap", "bitmaps/list_item_bkd"), ("string_list", f"{PE}/profile_edit_options"),
                    ("string_index", string_index), ("font", "ui\\large_ui"), ("color", "#FF2896FF"),
                    ("text_x", 13), ("text_y", 5)],
                   [f'<on event="a" open="{screen}"/>', f'<on event="start" open="{screen}"/>',
                    '<on event="left_mouse" run="mouse emit accept event"/>'])


def settings_files() -> dict:
    """the files of the port's screens, by their names in ce/"""
    files = {}
    for folder, spec in SCREENS.items():
        files[f"{PE}/{folder}".replace("/", ".") + ".xml"] = _setting_screen(folder, spec)
    for name, (_, _, folder) in PROFILE_ROWS.items():
        files[f"{PE}/{folder}".replace("/", ".") + ".xml"] += _profile_row(name)
    files[f"{PE}/{CONTROLS_SCREEN}".replace("/", ".") + ".xml"] = _controls_screen()
    return {name: ['<?xml version="1.0" encoding="UTF-8"?>',
                   "<!-- The port's settings screen, in the PC version's style (tools/port_settings.py) -->",
                   "<menus>", *lines, "</menus>", ""] for name, lines in files.items()}


# ---------- the Chupathingy menus' settings pages

# (display.menus "chupathingy": port/assets/menus/chupathingy) the same rows
# and help as the screens above, laid out as the Xbox's ADVANCED CONTROLS:
# no button bar, the Xbox's prompts instead (B cancels, A accepts, Y shows the
# defaults; Controls Setup's A changes a key or button, so X accepts there)
CHUPATHINGY = "chupathingy/settings"
# (every page SCREENS has, so that a page added there is here too)
CHUPATHINGY_PAGES = [CONTROLS_SCREEN, *SCREENS]


# the Chupathingy menus' own pages, which the PC version's menus have not:
# Delta Profile's PRIVACY (chupathingy/delta_profile.xml opens it;
# port/linux/game/profile_screen.c has the same rows for the other menus).
# A "site." row is the profile's own setting on the site, which
# menu_functions.c reads from and writes to it. The stats sent and Discord's
# status are Network Setup's PRIVACY's: a setting has one row in the menus
# (tools/test_port_config.py's test_menus_one_home)
DELTA_PRIVACY = "delta_privacy_setup"
CHUPATHINGY_ONLY = {
    DELTA_PRIVACY: {
        "screen": "delta_privacy_settings_screen",
        # (not on the consoles, HALO_CONSOLE_NO_DELTA_PROFILE: its rows are
        # not packed for them)
        "consoles": False,
        "header": ("header_privacy", "chupathingy/delta_profile/header_privacy"),
        "spacing": 30,
        # (the help line where Network Setup's is, under its rows)
        "help_top": 376,
        "rows": [
            ("SHARE MY PROFILE:", "network.share_profile", ON_OFF,
             "Show your verified Delta name to Chupathingy players.", None),
            ("HIDE MY RECORD:", "site.hide_stats", [("NO", "false"), ("YES", "true")],
             "Hide your record from other players.", None),
            ("HIDE MY HEATMAPS:", "site.hide_heatmaps", [("NO", "false"), ("YES", "true")],
             "Hide your heatmaps from other players.", None),
            ("SHOW CLAN TAG:", "site.show_clan_tag", ON_OFF,
             "Show your clan tag to Chupathingy players.", None),
            ("SHOW PROFILE NAMES:", "display.profile_names", ON_OFF,
             "Show players by their Delta names.", None),
        ],
        # (the friends' privacy, the site's friends.py: a list of its own,
        # so every row keeps the page's spacing)
        "views": [
            ("friends", "FRIENDS", "Who can reach you and see you on Delta.", [
                ("APPEAR OFFLINE:", "site.appear_offline", [("NO", "false"), ("YES", "true")],
                 "Show as offline to your friends.", None),
                ("FRIEND REQUESTS FROM:", "site.friend_requests",
                 [("EVERYONE", "everyone"), ("FRIENDS+", "friends_of_friends"), ("NOBODY", "nobody")],
                 "FRIENDS+ means your friends' friends too.", None),
                ("WHO CAN JOIN ME:", "site.who_can_join",
                 [("FRIENDS", "friends"), ("ANYONE", "anyone"), ("INVITE ONLY", "invite")],
                 "Who can join your game from Delta.", None),
                ("SHOW MY STATUS TO:", "site.clan_presence",
                 [("FRIENDS", "friends"), ("FRIENDS+CLAN", "friends_and_clan")],
                 "Who sees when you're on and what you play.", None),
                ("MY GAME ON MY PAGE:", "site.page_presence",
                 [("FRIENDS", "friends"), ("EVERYONE", "everyone")],
                 "Who sees your game on your profile page.", None),
            ]),
        ],
    },
}


def _xbox_prompt(button: str, x: int, word: str, platform=None) -> list:
    """a prompt laid out as the Xbox's: its button, then its word (the
    menus' own, chupathingy/prompts.xml, which a game's map has too)"""
    return [f'<child{attributes([("widget", f"chupathingy/prompts/{button}"), ("x", x), ("y", 414), ("platform", platform)])}/>',
            f'<child{attributes([("widget", f"chupathingy/prompts/{word}"), ("x", x + 22), ("y", 414), ("platform", platform)])}/>']


def chupathingy_settings_pages() -> list:
    """the pages' file (chupathingy/settings_pages.xml)"""
    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             "<!-- The Chupathingy menus' settings pages, in the Xbox's look (tools/port_settings.py) -->",
             "<menus>"]
    for folder in [*CHUPATHINGY_PAGES, *CHUPATHINGY_ONLY]:
        base = f"{PE}/{folder}"
        back = ['<on event="b" back="true"/>', '<on event="back" back="true"/>']
        if folder == CONTROLS_SCREEN:
            spec = CONTROLS_SPEC
            rows, _ = _controls_rows()
            inputs = CONTROLS_LIST_INPUTS
            handlers = [*CONTROLS_LIST_HANDLERS, '<on event="x" run="port controls accept" back="true"/>',
                        '<on event="y" run="port controls defaults"/>']
            prompts = (_xbox_prompt("y", 60, "defaults") + _xbox_prompt("x", 215, "accept") +
                       _xbox_prompt("b", 350, "cancel") +
                       # (the consoles change no key or button here)
                       _xbox_prompt("a", 490, "change", NOT_CONSOLE))
        else:
            spec = SCREENS.get(folder) or CHUPATHINGY_ONLY[folder]
            rows, _, _ = _setting_rows(base, spec)
            inputs = ["port settings help"]
            prompts = _xbox_prompt("y", 60, "defaults") + _xbox_prompt("a", 490, "accept")
            if spec.get("views"):
                # (A on a row that opens a nested list opens it, else
                # accepts; B goes back out of a nested list, BACK shown
                # there in CANCEL's place: menu_functions.c)
                handlers = ['<on event="created" run="port settings views init"/>',
                            '<on event="a" run="port settings accept"/>',
                            '<on event="y" run="port settings defaults"/>']
                back = _back_handlers(spec)
                prompts += _xbox_prompt("b", 360, "cancel") + _xbox_prompt("b", 360, "back")[1:]
            else:
                handlers = ['<on event="a" run="port settings save" back="true"/>',
                            '<on event="y" run="port settings defaults"/>']
                prompts += _xbox_prompt("b", 360, "cancel")
        header = spec["header"][0]
        lines += _widget(f"{CHUPATHINGY}/{folder}_screen",
                         [("width", 640), ("height", 480), ("flags", "pass_unhandled_to_focused_child pause_game"),
                          ("bitmap", "bitmaps/gradient")],
                         [*back,
                          f'<child{attributes([("widget", f"{base}/{header}")])}/>',
                          f'<child{attributes([("widget", f"{CHUPATHINGY}/{folder}_list")])}/>', *prompts])
        children = [f'<data input="{name}"/>' for name in inputs] + handlers
        for row, platform, place in rows:
            children.append(f'<child{attributes([("widget", row), ("x", 54), ("y", 73 + place * spec["spacing"]), ("platform", platform)])}/>')
        lines += _widget(f"{CHUPATHINGY}/{folder}_list",
                         [("type", "column_list"), ("width", 640), ("height", 480),
                          ("flags", "pass_unhandled_to_focused_child up_down_tabs_children"),
                          ("description", f"{base}/help")], children)
    # (the rows, labels and help of the pages the PC version's menus have not)
    for folder, spec in CHUPATHINGY_ONLY.items():
        lines += _setting_screen(folder, spec)
    return lines + ["</menus>", ""]


def replaced(folder: str) -> bool:
    """whether the PC version's folder of widgets is replaced by ours (and
    those below it: the controls' advanced screen, the video test). Mouse
    Setup's and Gamepads' are Controls Setup's now"""
    return any(folder == path or folder.startswith(f"{path}/")
               for path in (f"{PE}/{name}" for name in [*SCREENS, CONTROLS_SCREEN, "mouse_settings", "gamepad_setup"]))


# ---------- multiplayer (PLAN.md section 11)

MT = "main_menu/multiplayer_type_select"

# strings added to the PC version's lists: (at, strings) of each list
STRING_INSERTS = {
    f"{PE}/profile_edit_options": [(10, ["PRIVACY", "INTERFACE", "CONTROLS SETUP", "VIDEO SETUP", "AUDIO SETUP", "NETWORK SETUP"])],
}


STRING_OVERRIDES.update({
    # (DIRECT IP: a game joined by its address, port/linux/game/
    # direct_join.c. The PC version's PASSWORD row is RECENT, the addresses
    # joined before: a system link join has no password)
    f"{MT}/direct_ip/cap_direct_ip_options": ["Enter the host's address or name.", "Pick a server you joined before."],
    f"{MT}/direct_ip/direct_ip_options": ["SERVER ADDRESS", "RECENT"],
})

# changes to the PC version's widgets (by our names): attributes set, all
# their handlers replaced, children added, game data inputs added
WIDGET_PATCHES = {
    # DIRECT IP's JOIN GAME (the PC version's said START GAME), and its
    # PASSWORD row as RECENT (menu_functions.c's direct_ip_*)
    f"{MT}/direct_ip/direct_ip_button_join": {"set": {"text": "JOIN GAME", "string_list": None,
                                                         "string_index": None}},
    f"{MT}/direct_ip/server_password_label": {"set": {"string_list": f"{MT}/direct_ip/direct_ip_options",
                                                        "string_index": 1}},
    # (the help line: menu_functions.c's direct_ip_update writes it, the
    # strings' first line or how the join goes)
    f"{MT}/direct_ip/direct_ip_help_text": {"set": {"string_list": None, "text_flags": "no_focus_test"}},
    # (the values drawn as Server Setup's are: menu_functions.c sets them)
    f"{MT}/direct_ip/server_address_value_label": {"set": {"controller": 1, "text_flags": "no_focus_test"}},
    f"{MT}/direct_ip/server_password_value_label": {"set": {"font": "ui\\small_ui", "controller": 1,
                                                              "text_flags": "no_focus_test"}},
    # (the rows take A themselves: the PC version's value labels had it, which
    # never have the focus here)
    **{f"{MT}/direct_ip/op_{row}": {"handlers": [
        '<on event="a" run="direct ip edit field"/>',
        '<on event="start" run="direct ip edit field"/>',
        '<on event="left_mouse" run="mouse emit accept event"/>',
    ]} for row in ("server_address", "server_password")},
    # (the rows in the order Change Name, Change Color, Controls, Display,
    # Audio, Online, About, 33 apart as the PC version's: each in the place
    # of the PC version's row before it ("swap"; Controls Setup's row is
    # CONTROLS, Audio Setup's AUDIO, and DISPLAY and ONLINE are
    # PROFILE_ROWS'),
    # the last two places left out; offsets from the tops each row has)
    f"{PE}/profile_edit_select_list": {
        "swap": {f"{PE}/controller_setup_profile_item": f"{PE}/color_profile_item",
                 f"{PE}/gamepads_profile_item": f"{PE}/controller_setup_profile_item",
                 f"{PE}/mouse_settings_profile_item": f"{PE}/display_profile_item",
                 f"{PE}/video_settings_profile_item": f"{PE}/online_profile_item",
                 f"{PE}/network_settings_profile_item": f"{PE}/about_item"},
        "leave_out": [f"{PE}/color_profile_item", f"{PE}/about_item"],
        "offsets": {f"{PE}/controller_setup_profile_item": (0, -166), f"{PE}/gamepads_profile_item": (0, 33),
                    f"{PE}/network_settings_profile_item": (0, -34)},
    },
    # (SETUP beside OK and CANCEL: the way back to the setup screen, its
    # widget port/assets/menus/chupathingy/setup_entry.xml's)
    f"{PE}/profile_edit_button_bar": {"insert_before": {
        f"{PE}/profile_edit_button_ok": ['<child widget="gearbox/setup_entry" x="250" y="1"/>'],
    }},
    f"{PE}/controller_setup_profile_item": {"set": {"string_index": 12}, "handlers": [
        f'<on event="a" open="{PE}/{CONTROLS_SCREEN}/{CONTROLS_SPEC["screen"]}"/>',
        f'<on event="start" open="{PE}/{CONTROLS_SCREEN}/{CONTROLS_SPEC["screen"]}"/>',
        '<on event="left_mouse" run="mouse emit accept event"/>',
    ]},
    # (ABOUT: the About screen, in the Guide: menu_functions.c's about_open)
    f"{PE}/about_item": {"handlers": [
        '<on event="a" run="port about open"/>',
        '<on event="start" run="port about open"/>',
        '<on event="left_mouse" run="mouse emit accept event"/>',
    ]},
    f"{PE}/audio_settings_profile_item": {"set": {"string_index": 14}},
    # (the profile settings' picture: on CONTROLS' row, the profile's
    # button settings, BITMAP_FRAMES; menu_functions.c's
    # profile_gamepad_layout)
    f"{PE}/profile_edit_extended_desc_pic": {"inputs": ["port gamepad layout preview"]},
}

# frames added after a PC bitmap's (by our names): (the Xbox map's bitmap,
# its frame, the size drawn at, where in the widget). The profile settings'
# picture gets the Xbox's Controller Setup's pictures of its five button
# settings (its first four frames are the thumbstick settings'), which show
# 512 by 235 of their 512 by 512: drawn at 279 wide, in the middle of the
# picture's 279 by 202
XBOX_CONTROLLER_PICTURES = f"ui\\shell\\{PE.replace('/', chr(92))}\\controller_edit\\config_controller"
# the frames of a PC bitmap in another order (by our names): the frame (as
# the PC version numbers them) for each place. The profile settings' picture
# numbers its frames as the list its rows (CONTROLS shows Gamepads' picture,
# the controller; DISPLAY Video Setup's, ONLINE Network Setup's)
FRAME_ORDERS = {
    f"{PE}/profile_options": [0, 7, 2, 5, 4, 6, 8],
}
BITMAP_FRAMES = {
    f"{PE}/profile_options": [(XBOX_CONTROLLER_PICTURES, 4 + preset, 279, 279, 0, 34) for preset in range(5)],
}

# the titles this port has that the PC version has not, set as its headers
# are (port/assets/menus/port_svg): bitmap name, text
TITLES = {
    # (the Chupathingy menus' GAME SETUP and game type editor:
    # port/assets/menus/chupathingy/host_setup.xml)
    f"{MT}/host_setup/header_game_setup": "GAME SETUP",
    f"{MT}/host_setup/header_edit_game_type": "EDIT GAME TYPE",
}

# the titles of the Chupathingy menus' own screens, which their files name
# (port/assets/menus/chupathingy/delta_profile.xml): drawn as TITLES are
CHUPATHINGY_TITLES = {
    "chupathingy/delta_profile/header_delta_profile": "DELTA PROFILE",
    "chupathingy/delta_profile/header_privacy": "PRIVACY",
    # (GAME SETUP's HOST RULES: port/assets/menus/chupathingy/host_setup.xml)
    "chupathingy/host/header_host_rules": "HOST RULES",
    "chupathingy/host/header_bots": "BOTS",
}


def title_backdrop(width: float) -> str:
    """a header's dark backdrop, as the PC headers' redraws have it, for text
    width units wide (the text is set over it in Cyborg Interface Gothic:
    ce_menus.py)"""
    return "\n".join([
        '<svg xmlns="http://www.w3.org/2000/svg" width="512" height="64" viewBox="0 0 512 64">',
        "  <defs>",
        '    <filter id="soft" filterUnits="userSpaceOnUse" x="-60" y="-60" width="632" height="184">',
        '      <feGaussianBlur stdDeviation="14.23 13.06"/>', "    </filter>",
        '    <mask id="cut" maskUnits="userSpaceOnUse" x="0" y="0" width="512" height="64">',
        '      <rect width="512" height="59" fill="#fff"/>', "    </mask>", "  </defs>",
        '  <g mask="url(#cut)">',
        f'    <rect x="29.08" y="28.05" width="{width + 28:.2f}" height="40.95" fill="#021931" fill-opacity="0.893" '
        'filter="url(#soft)"/>',
        "  </g>", "</svg>", ""])


# where the PC headers' text is (units of their 512x64), and its colour
TITLE_LEFT, TITLE_TOP, TITLE_CAP = 30.68, 33.5, 21.5
TITLE_COLOR = (0x29, 0x95, 0xFD, 255)


def generated_files() -> dict:
    """every file the rows here make, by its path in port/assets/menus, as
    tools/ce_menus.py --settings writes it (the committed ones are the same)"""
    files = {f"ce/{name}": "\n".join(lines) for name, lines in settings_files().items()}
    files["chupathingy/settings_pages.xml"] = "\n".join(chupathingy_settings_pages())
    return files
