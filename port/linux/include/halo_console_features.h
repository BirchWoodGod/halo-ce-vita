/*
HALO_CONSOLE_FEATURES.H

What a console build of the shared platform layer and game code asks of
them, as capabilities any console can turn on (included by
halo_port_limits.h, which every build's prefix header reads). The shared
code tests these, never a console's name; a console turns a capability on
by defining it here from its own build's define (the Switch's
HALO_SWITCH_CONSOLE, the original Xbox's HALO_XBOX_CONSOLE, the Xbox 360's
HALO_XBOX360_CONSOLE, the Wii U's HALO_WIIU_CONSOLE), or on its
compile lines (HALO_CONSOLE_PLAYERS, HALO_CONSOLE_DELTA,
HALO_CONSOLE_MEMORY_CLASS, the HALO_CONSOLE_NO_* of a port's prefix header:
docs/building.md, "Console ports").

A console's name stays in the shared code only for what is that console's
alone: the original Xbox's own target (HALO_XBOX_CONSOLE: the game's code
as the Xbox ran it, one frame a tick on its Direct3D and XDK, where the
native builds changed it, and its calls into port/xbox), the Switch's
settings and renderer calls.

HALO_CONSOLE_GPU_RESOURCE_HOOKS
	a renderer whose GPU reads the game's memory after the draw: resources
	report busy and locks wait for the GPU (halo_resource_busy and
	halo_resource_wait, weak in port/linux/src/d3d8_resources.c, defined
	for real by the console's renderer), and a busy dynamic vertex buffer
	gets other storage instead of waiting
HALO_CONSOLE_LIGHT_LIMITS
	the dynamic light limits on by default: of the dynamic lights on the
	screen, the 8 largest light the level and the 2 largest add their
	specular highlights (display.dynamic_light_limit and
	display.specular_light_limit, source/objects/object_lights.c). The
	desktop builds default both to 0, every light lit as before, and opt in
HALO_CONSOLE_MATCH_LIGHT_LIMITS
	the Xbox's rule for what a multiplayer match draws, as retail: no
	dynamic lights with 13 or more players (or 9 or more with two or more
	vehicles), no flashlight beams with 5 or more players or 4 or more
	vehicles, decided at the match's start (port/linux/game/
	match_light_limits.h, game_engine_build_lighting). The dynamic lights
	are a drawing choice only; the flashlight rule itself (the flashlight
	off) plays on every build, as retail. For a GPU of the original Xbox's
	size: the desktop builds draw every dynamic light
HALO_CONSOLE_WIDGET_POOL_SIZE
	the menus' widget memory, in bytes, for a console that shows only the
	Xbox's menus: the desktop's 256 KB is for the PC menus' screens
	(port/assets/menus), which have many more widgets (source/interface/
	ui_widget.c; console.widget_pool_log logs what the menus use)
HALO_CONSOLE_MAP_LIST_ROWS
	the rows of the menus' map list (port/linux/game/ui_map_list.c): the
	original Xbox's 128, every other console's 256; the desktop builds and
	Android leave it undefined and hold 2560, room for a large Custom
	Edition folder beside the whole MCC catalog. A row's map name, names
	and description are held in pools at their own length
HALO_CONSOLE_MAP_LIST_TEXT
	the wide characters of the map list's pooled names and descriptions:
	the original Xbox's 12288 (24 KB for its 128 rows; a row past it keeps
	its names but not its description, and one without room for its names
	is left out, both logged). Without it, room for every row's longest
HALO_CONSOLE_MAP_SWAP_CACHE
	a big-endian console's copies of each map's tags and structure BSPs as
	they were swapped to its byte order, kept on its drive the first time
	the map loads and read in place of the map's on later loads, which then
	swap nothing (port/console/include/map_swap_cache.h, defined by the
	console's port; console.map_swap_cache, off by default). A copy that
	does not match its map, the swap code's version or its own hash is not
	used, and the map is read and swapped as without it
HALO_CONSOLE_NO_GUIDE
	no Guide (port/linux/game/guide.c, over any screen) and no presence
	sent to the site (browser.c, network.share_presence), their settings
	left out of config.toml: every console for now, until the Guide is
	sized to each one's memory and input
HALO_CONSOLE_GUIDE
	a console with the game list (HALO_GAME_BROWSER) that has the Guide
	too: HALO_CONSOLE_NO_GUIDE is not set for it. Its SIGN IN is the
	Guide's own Quick Connect code (without HALO_CONSOLE_NO_DELTA_PROFILE's
	Delta Profile screen, nor its devices' rows); its port gives the
	platform_guide_* input hooks and platform_power_state as sdl_platform.c
	and xinput_sdl.c do, and draws the overlay (ui_overlay.h)
HALO_CONSOLE_OVERLAY_DRAW
	a console with the game list (HALO_GAME_BROWSER) whose own renderer
	draws the overlay (Online Games, the Guide: ui_overlay.c), as the bgfx
	backend does: console_overlay_draw, defined by the port (ui_overlay.h),
	is handed each frame's triangles and the overlay's textures' texels; no
	cellwall (the plain backdrop, as on OpenGL ES 2). HALO_UI_OVERLAY_QUADS
	and HALO_UI_OVERLAY_ATLAS_SIZE may make its buffers smaller than the
	desktop's 16384 quads (about 4.7 MB of vertices) and 2048 square atlas
HALO_CONSOLE_NO_CAPTURE
	no screenshots or clips (port/linux/src/capture.c and capture_clips.c,
	controls.screenshot and controls.clip): every console; the desktop
	builds have them
HALO_CONSOLE_NO_MEDAL_ICONS
	no medal icons (port/assets/medals, ui_overlay_medal): the HUD's medals
	are lines of its messages. The original Xbox sets it (its 64 MB); every
	console is without them anyway for now, as the icons need the game list
	(HALO_GAME_BROWSER), which no console build has
HALO_CONSOLE_NO_DELTA_IDENTITY
	no device key, device certificate or site token (port/linux/src/
	identity.c, browser.c; docs/delta/link.md, "Device identity"), and no
	verified names in games (Delta Peer's identity capability, never
	offered: "Verified names"): every console for now, until their own
	endpoints come; the player key alone, and game names, as before
HALO_CONSOLE_NO_HOST_MAP_DOWNLOADS
	no Custom Edition map downloaded from a game's host, peer to peer
	(network.map_downloads_from_host, port/linux/src/map_download.c "From
	the host"): every console, which has no game list (HALO_GAME_BROWSER)
	anyway; the desktops and Android have it, off until the player turns
	it on
HALO_CONSOLE_NO_STUBBS
	no Stubbs mode (port/linux/game/stubbs_mode.c: game.pack_menus =
	"stubbs" with a maps_stubbs folder): every console, until the mode is
	finished on the desktop and sized to each one's memory
HALO_CONSOLE_SHADOW_MAP_MAXIMUM
	the largest shadow map, in pixels a side (display.shadow_resolution is
	held to it, d3d8_gl.c): the Xbox 360's 512, as its EDRAM holds no
	1024x1024 maps beside the screen; consoles without it take any size
HALO_CONSOLE_NO_WRITE_WATCH
	a console that will not write-protect guest memory, so the renderer's
	write watch cannot see the game write a resource: locks and file reads
	into the window say so themselves (memory_watch_prepare_write)
HALO_CONSOLE_HOST_ART
	a host renderer of its own: read-only accessors for the menus' art
	(menu_files.h), the high-res HUD's PNGs and the text atlas (hud_hires.h,
	text_hires.h), and a map's HUD sheets handed to the host to decode
	(dk_hud_prepare, dk_hud_forget)
HALO_CONSOLE_MAP_LOAD_HOOKS
	a renderer told when a map loads (d3d8_gl_map_loaded, from
	scenario_load) and that compiles its shaders under the loading screen,
	which waits for them (d3d8_gl_map_loading, d3d8_gl_map_progress,
	d3d8_gl_map_waiting, from game_precache_new_map)
HALO_CONSOLE_LOAD_TIMING
	where a map load spends its time, a few lines in the log for each load
	(port/console/game/map_load_timing.c): the copy into the cache file and
	its reads, unpacking and writes, the scenario's load, the game's start,
	the first frame, and the cache file's reads in the first seconds of
	play. Times only. The Xbox 360's
HALO_CONSOLE_COPY_OVERLAP
	a map's copy into its cache file (cache_files_decompress_windows.c)
	reads its map ahead and writes the cache file behind, on threads of
	the platform layer's own (port/linux/src/xbox_files.c), so the drive's
	reads and writes overlap the unpacking; the cleared header is on the
	drive before the new map is written, and the map before its header.
	The Xbox 360's, where the copy's reads, unpacking and writes took turns
HALO_CONSOLE_CACHE_FILES_BY_USE
	a map loaded from its cache file has the file's date set to now
	(cache_files_precache_map_used), so a new map is copied over the cache
	file used longest ago, not the one copied longest ago: a map played
	again and again stays in its cache file. The Xbox 360's
HALO_CONSOLE_STATUS_LINE
	terminal_status_printf: one console line kept on screen and rewritten
	(source/interface/terminal.c)
HALO_CONSOLE_LOG_THROTTLE
	a console whose log writes are slow (debug.txt on a card): the host's
	notices are logged without their blank lines, at most three a second
	(port/linux/game/network_distributed.c)
HALO_CONSOLE_IO_RETRY_FOREVER
	the original Xbox, whose XAPI keeps a cache read or write the system is
	short of resources for (a stalled DVD read) being tried until it goes, as
	the retail game did; elsewhere it gives up after 5 seconds and fails
	(cached_map_issue_async_request, cache_files_decompress_windows.c: #1149)
HALO_CONSOLE_READ_PRIORITY
	the cache file thread starts the read the game is waiting for first,
	then the pending read lowest in the map file
	(cache_file_windows_thread_proc, source/cache/cache_files_windows.c).
	Retail kept the first pending read unless a later one was lower in the
	file and not waited for, so a texture the frame waited on could sit
	behind every predicted read queued before it. Only the order of the
	reads changes. From Lord BirchWood's Vita port
HALO_CONSOLE_LOG_BUFFER
	debug.txt's lines kept in memory and written together, a second after
	the first waits, and at once for an exception, an exit or a crash
	(error_log_flush and error_log_update, source/cseries/errors.c;
	console.log_flush)
HALO_CONSOLE_AI_DEBUG_SHARED
	the AI's debug records as the original Xbox's build keeps them
	(source/ai/ai_debug.h): one record that every actor writes to, made
	when a map's first actor needs it, and no kept paths. They are read
	only by the AI debug displays. One record an actor is 26 KB: 26 MB of
	the game's heap at start-up with this layout's 1024 actors, and the 32
	paths 3.7 MB more
HALO_CONSOLE_WINDOW_LOW
	a console of the 64-bit layout on 32 bits (HALO_64BIT with
	HALO_WINDOW_TRANSLATED: source/cseries/xbox_address.h) with less
	memory than the Xbox 360: the Xbox address its window starts at, in
	place of 0x78000000, a whole megabyte below 0x80000000. The game's heap
	(port/linux/src/xbox_heap.c) is the window below the contiguous memory,
	so it is that much smaller (0x7D000000: 48 MB); a heap that runs out
	says so and stops the game. The port sets it in its own build (its
	compile lines, or its prefix header ahead of xbox_address.h, which
	takes the value)
HALO_CONSOLE_WINDOW_HIGH
	the same console with less memory still: the Xbox address its window
	ends at, in place of 0x88000000, a whole megabyte from 0x84000000 up.
	The contiguous memory (port/linux/src/platform.h) is from 0x80000000
	to there, so that much smaller: the tag cache, the game state and the
	texture cache have to fit below it
HALO_CONSOLE_HALO2_TAG_CACHE_SIZE
	a console whose Halo 2 mode plays multiplayer maps only: the mode's
	tag cache in bytes, in place of 64 MB (port/linux/include/halo2_mode.h;
	the game state follows it). A map whose tags and structure BSP are
	larger is refused as too big for the tag cache
HALO_CONSOLE_WINDOW_MAXIMUM
	a console that puts the Xbox's memory window where it finds room
	(HALO_WINDOW_REBASE, source/cseries/xbox_address.h) and tells the
	platform layer its size before any constructor runs
	(platform_contiguous_base and platform_contiguous_size): the window is
	from a development kit's 128 MB up to this many bytes
	(port/linux/src/platform.h), and the texture cache half of it
	(halo_port_capacity.h)
HALO_CONSOLE_NO_THREAD_LOCAL
	a console whose executables have no thread-local storage (the Wii U's
	RPX: its loader takes no TLS relocations): the platform layer's
	per-thread variables are in blocks the port keeps for each thread
	(platform_thread_local, port/linux/src/platform.h), and a release
	build's skipped-assert flag is shared, as on the original Xbox
	(source/cseries/cseries.h)
HALO_CONSOLE_WIDE_TIME_T
	a 32-bit console whose C library's time_t is 64 bits (newlib's): the
	error log's time() is given a time_t (source/cseries/errors.c)
HALO_CONSOLE_LOG_ECHO
	debug.txt's lines also in the platform's log (platform_log), for a
	console that shows its log on the screen while it has no other way to
	say why it stopped (source/cseries/errors.c)
HALO_CONSOLE_ONLINE_GAMES
	the Multiplayer menu's ONLINE GAMES on a build without the desktop's
	game browser (HALO_GAME_BROWSER): the console's own screen of the game
	list (browser_screen_* and the invite join, defined by the port), with
	the menu's fonts (ui_widget_online_games_font, source/interface/
	ui_widget.c; the original Xbox's port/xbox/game/xbox_browser_screen.c,
	the Xbox 360's port/xbox360/game/x360_browser_screen.c, the Wii U's
	port/wiiu/game/wiiu_browser_screen.c)
HALO_CONSOLE_HTTPS
	HTTPS through port/console/https (Mbed TLS over the port's sockets,
	struct console_https_port, the site's key and GitHub's roots pinned:
	docs/console-https.md), on its compile line: the signed legacy table
	fetched by the console itself (delta_legacy_refresh, port/linux/src/
	delta.c, called on a thread of the port's) and cached beside
	config.toml
HALO_CONSOLE_BROWSER_HTTPS
	a console with the game list (HALO_GAME_BROWSER) without the desktop's
	TLS (port/linux/src/posix_browser.c): the game list's requests
	(browser_http.h) go over port/console/https (HALO_CONSOLE_HTTPS's
	client, its pinned hosts alone) by port/console/https/
	console_browser_http.c, which the port builds; the key files'
	posix_browser_private_key, posix_browser_device_key and
	posix_browser_replace_key are the port's
HALO_CONSOLE_DEBUG_CHANNEL
	a console without a standard error: the platform layer's log lines and
	OutputDebugStringA go to its debug channel (console_debug_print,
	defined by the port), and the game's log lines too (errors.c)
HALO_CONSOLE_HALT_TO_LAUNCHER
	a halt (halt_and_catch_fire, source/main/main.c) logs where it was
	(console_log_backtrace) and returns to the console's launcher
	(console_exit_to_launcher), both defined by the port
HALO_CONSOLE_GL_LAYER
	a console whose OpenGL is a layer of the port's own over another
	graphics API: the stream and index buffers stay small (an orphaned
	buffer is new memory until the GPU is done with it), mip levels are
	copied by blit (no glCopyImageSubData), and the vertex mirror's
	segments are the window's own memory (console_gl_buffer_alias, defined
	by the port: port/linux/src/d3d8_gl.c)
HALO_CONSOLE_PARTICLE_LIMIT
	display.particle_limit's default on a console, as a string ("1024": the
	original Xbox's and the retail game's cap), where the desktop's 4096
	costs a console too many draws (port/linux/src/port_config.c)
HALO_CONSOLE_NATIVE_RENDERER
	a console with a renderer of its own under the Xbox's Direct3D 8 device:
	display.renderer = "native" draws through console_renderer.h, defined
	by the port, instead of the OpenGL layer (port/linux/src/d3d8_console.inl),
	and "gl" as before; the setting's default is "gl", or "native" with
	HALO_CONSOLE_NATIVE_RENDERER_FIRST on the port's compile line
HALO_CONSOLE_STATE_IN_PLACE
	a console whose heap has no room for a second copy of the game state
	(the native builds' 20 MB): a checkpoint revert, a core and a saved
	game are read straight into the game state, as the original Xbox reads
	them, instead of beside it and copied (source/saved games/
	game_state_xbox.c); a file refused once read starts the map over
HALO_CONSOLE_MODEL_PARTS
	a console whose renderer counts its state changes (halo_d3d_state_serial,
	defined by the port: a number that changes whenever a render or texture
	stage state's value does): the models' parts work out what a model's
	parts share once a model (the camera's distance to its centre, the fog's
	colours, the self-illumination's seeded phase), a two-sided part's second
	pass keeps the texture transform its first pass worked out, and a part
	sets the states every part sets alike (the culling, colour writes, blend
	function, alpha reference, the stages' addressing and filters) only when
	another draw may have changed one since the last part (source/rasterizer/
	xbox/rasterizer_xbox_models.c). What is drawn is the same
HALO_CONSOLE_SCREEN_QUAD_RUNS
	a console whose HUD's draws hold its frame: a Halo 3 HUD's quads that
	follow one another with the same texture and blend (a sprite's strips
	along the helmet's curve) are drawn as one run, with the screen quad's
	set-up made once (rasterizer_psuedo_dynamic_screen_quad_run_draw,
	source/rasterizer/xbox/rasterizer_xbox_dynavobgeom.c; h3_hud.c), and a
	point's place through the helmet's curve is kept from frame to frame
	while what it is worked out from stays the same (h3_hud_warp). What is
	drawn, and its order, is the same
HALO_CONSOLE_RENDER_TIMING
	a console that logs where a frame's time goes: the renderer tells it
	when the game enters and leaves the device's draws, clears and present
	(console_render_time, defined by the port: port/linux/src/d3d8_gl.c)
HALO_CONSOLE_XBOX_RENDER_SIZES
	the Xbox's texture cache and the Xbox's structure surfaces and dynamic
	triangles in a frame (halo_port_capacity.h), on a console whose build
	otherwise has the desktop's
HALO_CONSOLE_GLES2
	a console with OpenGL ES 2 only: the renderer's ES path (HALO_GL_ES,
	halo_linux_prefix.h) on an ES 2 context, which console_gles2_layer,
	defined by the port, fills out to the ES 3 it uses (gl_functions.c)
HALO_CONSOLE_AUDIO_OUTPUT
	a console whose sound output SDL does not have: where SDL opens no
	device, console_audio_start, defined by the port, plays the mixer's
	output (dsound_sdl.c)
HALO_CONSOLE_LIGHT_AUDIO
	the cheaper sound by default: linear resampling and no reverb
	(audio.resampling, audio.reverb), on a console with one slow core (the
	Steam Link's, where the sinc resampler and the reverb took two fifths of
	the processor)
HALO_CONSOLE_DECAL_BATCHES
	the environment's decals drawn in batches (rasterizer_xbox_decals.c):
	consecutive decals with the same blend function and bitmap are one
	draw, each vertex's colour in a stream the draw takes input register 9
	from, which the port's device provides (halo_d3d_stream_attribute), and
	a cluster's decals grouped by blend function, bitmap, colour and fade
	before they are drawn. Only the order of overlapping decals of
	different kinds can change: the picture only, never the game. From
	Halo CE Vita 1.1.3 (Lord BirchWood's Vita port)
HALO_CONSOLE_DECODE_IN_MIXER
	the game's Xbox ADPCM stream packets decoded by the mixer, a 64-sample
	block at a time as it plays them, not on the game's thread when it
	queues them (port/linux/src/dsound_sdl.c, voice_packet_decode), with
	IMA ADPCM's step from tables made once: the same samples, so the same
	sound. The packets' memory is the sound cache's, which the game keeps
	until a packet completes. For the consoles on the SDL mixer, not the
	original Xbox, whose DirectSound is its own. The desktop builds decode
	each packet whole as it is queued until they opt in. From Lord
	BirchWood's Vita port
HALO_CONSOLE_STEADY_MIX
	the mixer's default blocks (port/linux/src/dsound_sdl.c, mix_voice)
	whose voice is at its gains, pitch and low pass, with linear
	resampling and no reverb send, mixed in passes of their own: each
	frame's arithmetic is the block mix's, in its order, so the output is
	the same to the bit, without the work a steady block has no use for
	(the low pass's table rows, the ramps' adds of nothing, a mono voice's
	second low pass). HALO_AUDIO_STEADY_MIX=0 mixes as before, and
	HALO_AUDIO_STEADY_MIX_CHECK=1 mixes every voice both ways and counts
	any difference. For a console whose mixer takes a large share of a
	slow core. From Lord BirchWood's Vita port
HALO_CONSOLE_NO_STRUCTURE_CULLING
	the level's surfaces walked as the original game walks them by default
	(debug.structure_culling false, port/linux/game/structure_culling.c):
	on a console whose processor, not its GPU, sets the frame rate, the
	culling's tests of each surface and triangle cost more than the GPU
	work they spare (the Vita's b30 beach: 9 of a frame's 100 ms in the
	visibility walk with them, 4.7 without, the GPU idle either way)
HALO_CONSOLE_FAST_PATHS
	faster forms of the render's hottest math, the same bytes as the game's
	own (console_fast_paths.h): an object's node matrices composed and its
	skinning constants built in NEON (models.c, rasterizer_xbox.c), the
	parts a model draws kept from its first walk of the tag data (models.c,
	forgotten at each new map: render_objects.c), an object's level of
	detail pixels found once a frame where nothing can move it between the
	reads (render_objects.c), and a bitmap's texture cache entry kept for the
	render's next asks of it (xbox_texture_cache.c). Each is off until
	the port's console_fast_paths() turns it on, and can be checked against
	the game's code as it runs. Drawing only
HALO_CONSOLE_HANDHELD_DETAIL
	a handheld's two drawing settings from Halo CE Vita: display.model_detail,
	what a model's size on the screen is multiplied by when its detail level
	is chosen (0.75 is Halo CE Vita's Medium; models the game draws are still
	drawn, a model around the camera keeps the game's level and no region
	loses a transparent part: models.c), and display.object_shadows, the
	objects' shadows on the level (render_objects.c). Drawing only; the port
	declares both settings and their defaults (port_config.c)
HALO_CONSOLE_HANDHELD_BUTTONS
	a handheld's own buttons, a PlayStation Vita's: the overlay's prompts
	name L, R, START and SELECT, and SELECT held with L or R where a pad has
	its triggers (ui_overlay.c), and the Guide's SETTINGS leave out what the
	handheld has not: a key and a Guide button to open it with, rumble, and a
	folder opened in a file manager (settings_rows.c, guide_logs.c). The port
	reads the buttons that way (platform_guide_held)
HALO_CONSOLE_HUD_ON_DEMAND
	the high-res HUD's pictures decoded each when first drawn, as Android's
	are, rather than a map's all at its load (hud_hires.c): about 40 MB less
	at once, on a console with little memory (the Steam Link's 256 MB)
HALO_CONSOLE_PERFORMANCE_MODE
	a console too slow for the full picture: display.performance_mode, and
	console_performance_update, defined by the port, called each pass of
	the event pump (sdl_platform.c), which leaves passes out while it is on
	and switches it on a button of the port's; console_performance_lines,
	the lines the picture is drawn with while it is on (0 for the game's
	480: screen_mode_choose, d3d8_gl.c), and
	console_performance_view_distance, how far the camera sees (0 for as
	far as the level does: render.c fogs and clips the view at it), and
	console_performance_model_detail, what a model's size on the screen is
	multiplied by when its detail is chosen (1 for the game's own: models.c),
	and console_performance_sky, console_performance_object_transparents,
	console_performance_decoration_distance and
	console_performance_hud_frames, what else it leaves out (render_sky.c,
	render_objects.c, hud_draw.c). The objects' transparent parts and the
	plants are see-through cover, so in a network game a port keeps them
	unless display.performance_online_cuts is on (port_config.c)
HALO_CONSOLE_CACHE_SCREEN
	a console whose cache files are slow to make (a FAT32 stick, which writes
	them full of zeros): they are made long a little at a time, and
	console_cache_screen, defined by the port, shows how far they have got
	(source/cache/cache_files_windows.c), and console_cache_screen_done when
	they are made
HALO_CONSOLE_SETUP_SCREENS
	a console with no dialogs or file picker, on a television: the start-up's
	screens are the port's. console_setup_start, right after SDL starts
	(sdl_platform.c), and console_setup_after_data, once the maps are
	checked; platform_offer_game_data is the port's too, with
	platform_import_start and platform_import_poll for the copy. The
	updater asks nothing on its own (updater_start, updater_poll): the
	port calls updater_console_check, which asks with
	console_setup_update_question and shows the download with
	console_setup_screen_open, console_setup_screen_progress and
	console_setup_screen_close, and a failure with console_setup_notice
	(updater.c)
HALO_CONSOLE_MISSING_MAPS_SCREEN
	a console with no setup flow before the game: when ui.map is not found
	the game says so on a plain screen of its own, drawn without any map
	(source/interface/missing_maps_screen.c), with the folder it looked in
	and the maps it needs, until the player quits to the system's menu.
	The menus' error screen is in ui.map itself. Every console
HALO_CONSOLE_MAP_FOLDERS
	the console's own layout of the data folder: maps, maps_ce, maps_<pack>
	and the rest each in the data root, as the game's paths name them,
	never the desktops' assets_<game> folders (port/linux/game/
	game_assets.h), and no move into them at the first start
	(xbox_files.c). Every console
HALO_CONSOLE_APP_CERTIFICATES
	a console whose own certificate authorities are too old for today's
	servers: the app's bundle, which its launch script names in
	SSL_CERT_FILE, trusted ahead of the system's for updates
	(posix_update.c)
HALO_CONSOLE_CONFIG_IN_DATA_ROOT
	config.toml in the data folder the launch script names (HALO_DATA_ROOT),
	as on Android, not beside the executable (port_config.c)
HALO_PORT_UPDATE_PLATFORM
	a console port's own download on the game's releases, on its compile
	line: chupathingyce-<platform>-release.zip, listed in the release's
	updates.json and signed with the release key as the desktop builds'
	are. A release is offered only once its assets have that zip
	(updater.c)
HALO_PORT_UPDATE_API, HALO_PORT_UPDATE_REPOSITORY
	a console port with releases of its own instead, on its compile line:
	the address of its release list, laid out as GitHub's API (and its
	downloads under /releases/download), and its name. Its releases are
	signed with its own key, update_public_keys in the port's
	halo_port_update_keys.h (update_key.h); the game's release key signs
	nothing the port's server sends
HALO_PORT_UPDATE_DOWNLOADS
	with HALO_PORT_UPDATE_API, where the release's files are downloaded
	from, when that is not the API's address and /releases/download (a
	port on GitHub: https://github.com/<owner>/<name>/releases/download)
HALO_CONSOLE_PORT_UPDATER
	a console whose port has an updater of its own, in place of updater.c
	(the Vita's: its port's host/vita_update.c): the port's settings give
	update.auto and update.channel, and it defines what the menus' Updates
	rows ask (update.h's updater_check_now, updater_check_state,
	updater_ready, updater_install_begin, updater_install_status and
	updater_install_amount, and console_updater_check_line, the help
	line of CHECK NOW, a row its menu files add: menu_functions.c). An
	update it has downloaded starts when the game is next started
HALO_CONSOLE_PORT_SCREENS
	a console whose port has screens of its own that the settings open (the
	Vita's YOUR GAMES and COPY OLD SAVES, its first start's screens shown
	again): its menu files add rows named op_port_screen_<screen> that run
	"port console screen" (menu_functions.c), which saves the screen's
	changes and hands the row's name to the port's console_port_screen; 0
	from it is the menus' error sound. Only at the main menu with no
	network game, as the port may start the game again to show its screen
HALO_CONSOLE_GAME_PICKER
	a console whose port's own start-up screens pick the game - Halo: Combat
	Evolved, Halo 2 or Halo 3 - as the desktop's setup screen does
	(launcher.c's Play list), in the Halo 2 / Halo 3 build. The port defines
	launcher_restart_to_setup (the game started again on its picker: nonzero
	once that has begun) and console_game_picker_offered (whether the picker
	has more than one game to offer). With it the Guide lists SWITCH GAME
	(guide_switch.c), Halo 2's main menu and Halo 3's basic front end
	(h2_menu.c, h3_menu_basic.c) go to the picker where they would show this
	engine's own menus, which are another game's there, and both ask the
	port about the levels sent to it: console_level_refused (a level of
	title 2 or 3 by its file's name: nonzero when it cannot be started,
	with why in plain words), console_level_without_map (the levels sent
	whose map is not in the title's files, by index from 0, each with the
	name players know it by: 0 past the last) and
	console_campaign_missing_words (what a campaign with no mission on the
	console says)
HALO_CONSOLE_STAMP_WORDS
	a console build's own words for a Halo 2 / Halo 3 game left because
	the other machine's build stamp differs (h2_net_stamp.c), in place of
	"a newer/older version ... update": a string, for a build that knows
	its Halo 2 and Halo 3 builds and the PCs' differ for now
HALO_CONSOLE_LEVELS_CLOSED
	a console build that leaves some Halo 2 / Halo 3 levels closed (a
	preview without the campaigns, the levels that do not fit the console's
	memory yet). The port defines console_level_closed(title, level,
	campaign, why, why_size): title 2 or 3, the level's file name, campaign
	1 when its scenario is a campaign one (0 not, -1 not known); 0 open, 1
	closed (listed greyed, why in plain words), 2 closed and not listed at
	all. A closed level is never loaded: halo2_mode_refuses_map refuses it
	(cache_files_map_loadable: a map change from the menus, a saved game, a
	game another machine hosts on it, which is left with why said), and
	Halo 3's basic front end leaves the unlisted ones off its map list
HALO_PORT_UPDATE_SCRIPT, HALO_PORT_UPDATE_RESTART_EXIT_CODE
	the launch script an update replaces with the game, and the code the
	game exits with after an update for that script to start the new
	version (updater.c)
HALO_CONSOLE_WAIT_POLL
	a console whose system must be served by the thread that runs the game
	(the Wii U's HOME button): console_wait_poll, defined by the port, is
	called by every wait that thread makes in the platform layer and the
	game's cache files, and console_trace puts a line in the port's log for
	the steps of a cache file's making (cache_files_windows.c)
HALO_CONSOLE_SYSTEM_KEYBOARD
	a console whose system has its own keyboard for typing a line (the
	Vita's IME dialog): the game's on-screen keyboard (a profile's name, a
	search), the menus' text fields (a game's name, a password) and the
	Guide's search open it in place of their own typing, and take back
	what was entered as their Done or A, a cancel as their B
	(console_system_keyboard_open, _poll and _close, defined by the port:
	interface/virtual_keyboard.h). One the system cannot open leaves the
	game's own keyboard, or the field's typing, as they were
HALO_CONSOLE_BRINGUP_LOG
	a console's developer tools (HALO_CONSOLE_DEBUG_TOOLS) for its
	bring-up: the main loop's stages in its profile log
	(console_profile_stage: cseries/frame_profile.h), the loop's pulse
	(console_main_loop_tick) and the structure bsp switches in the log
HALO_CONSOLE_OVERSIZED_MAPS
	a console that copies maps to the Xbox's fixed-size cache files: a map
	larger than its type's (a map pack's multiplayer maps, past retail's
	47 MB) is copied to a campaign map's instead, and a map whose tags do
	not fit the tag cache says so (source/cache/cache_files_windows.c,
	cache_files.c). The retail maps fit their own and are cached as before.
	The desktop builds with map packs (HALO_MAP_LIST) have it too
HALO_CONSOLE_MENU_PLATFORM
	a console that shows the Chupathingy menus without the desktop's
	extras: the menus' elements marked platform="console", or with this
	console's own name ("x360", "wiiu"), in place of the desktop's
	(port/linux/src/menu_files.c; tools/port_settings.py packs the settings
	rows the consoles show), and the menus' button prompts drawn with
	ui.map's own pictures where no overlay draws them
	(chupathingy/prompts.xml)
HALO_CONSOLE_PARTICLE_TICKS
	the particles not attached to an object moved once a 30 Hz tick, as on
	the Xbox, and drawn between their ticks, by default
	(display.particle_ticks, source/effects/particles.c): two in three of
	their collision tests spared at 60 frames a second. The desktop builds
	default to moving them at every frame drawn, smooth at high refresh
	rates, and opt in
HALO_CONSOLE_ANIMATION_FRAMES
	an animation's frame index taken from a real frame index by truncation
	when it is not negative, the same integer as floor's, without the
	library's floor (source/models/model_animations.c): the keyframe
	readers take one for each node of each animation a tick. A negative
	index or a NaN goes through floor as before. From Lord BirchWood's work
HALO_CONSOLE_LEVEL_WALKS
	the clusters in view found with the same results for less: a portal's
	hull made once a traversal instead of along every path that comes to it
	(source/structures/structure_visibility.c), and, on ARM with NEON, a
	hull clipped only by the lines that cross it (convex_hull2d_intersect,
	source/math/geometry.c); and the visible surfaces, whose list is in
	ascending order, taken by the material without a look at each surface in
	each pass (source/structures/structure_render.c)
HALO_CONSOLE_TAG_LOOKUPS
	a tag asked for by its name (tag_loaded, source/cache/cache_files.c:
	the HUD's bitmaps, every frame) found where it was the last time, its
	group and name compared again, without the walk over the map's tags
HALO_CONSOLE_FEWER_WALKS
	fewer walks over a whole array for a few of its entries, with the same
	results: a deleted object's references cleared by visiting only the
	objects of the types that hold any (units and projectiles;
	objects_fix_for_deleted_object, source/objects/objects.c), and an lruv
	cache's allocation finding the blocks in its hole along its block list
	(lruv_block_new, source/memory/lruv_cache.c). And one difference in
	the picture only: a new decal takes the least recently drawn room among
	the 64 decals after the last one made, not among all 2048
	(lruv_set_search_window, rasterizer_xbox_decals.c), so an old decal
	that goes may not be the oldest of all. From Lord BirchWood's Vita port
HALO_CONSOLE_MARKER_LOOKUPS
	the last 128 answers of model_find_marker kept, by model and the
	name's address (source/models/models.c): a marker is looked up by name
	every frame for first-person weapons, the HUD and bots, with a binary
	search of case-insensitive compares. A remembered answer is used only
	when the marker it names bears the name asked for, and they are
	forgotten as a map's tags go (scenario_tags_unload), so the answers
	are the search's own. From Lord BirchWood's work
HALO_CONSOLE_COLLISION_CACHES
	the collision tests' caches (#1559), with the same answers: a
	location's weather and water read from a table by cluster, made once a
	bsp (scenario_get_current, source/scenario/wind.c, #1620); the sound
	obstruction rays stop at the first thing they meet and keep a repeated
	ray's structure test (collision_test_vector_obstructed,
	source/physics/collisions.c, #1624; its memo 21 KB of statics). A
	collision test's walk of a cluster's objects (#1557) takes the
	cluster's list as last read while the lists are as they were (16 lists
	of 256, 16 KB of statics; the original Xbox's 8 of 128, 4 KB:
	cluster_partitions.c), a vector's walk the objects' types from a table
	by cluster (32 tables of 256, 41 KB; the original Xbox's 16 of 128,
	10 KB: collisions.c), and passes over an object of a type the test
	leaves out, or one it would pass over at its first test, without
	reading it again. HALO_COLLISION_CACHES_VERIFY=1 reads each list and
	table found again and logs a difference (debug.txt). The desktop
	builds read the tags, test every ray in full and walk the lists until
	they opt in. From Lord BirchWood's Vita port
HALO_CONSOLE_SAFE_SAVES
	the saves quicker and safer (#1563): crc_checksum_buffer takes
	eight bytes a step through eight tables (slicing-by-8 of the same
	CRC-32, with the same results: source/memory/crc.c, 8 KB of tables),
	for a campaign save's checksum over the whole game state at every
	resume and every Save and Quit (about 5 times faster). And a profile
	written whole or not at all, as on the desktop (HALO_PORT_SAFE_SAVES,
	halo_port_features.h), on a console with the shared file layer (not
	the original Xbox, whose files are the XDK's): where a rename never
	replaces a file (the Vita's), the old file goes first and a stop
	between leaves the new one's whole .tmp, which the profiles' listing
	puts back (port/linux/src/xbox_files.c, saved_game_files.c). And the
	profiles held in memory as last read or written, 8 of them, forgotten
	when the saved game files' list changes or a write fails, with the
	menus' z:\lastprof.txt, lastmpvr.txt and lastmpmp.txt: a look at a
	profile was an open, a read and a close of its file on the game
	thread, behind any other write to the card (source/saved games/
	player_profile.c, saved_game_files.c). The desktop builds keep the
	byte at a time and read the files each time until they opt in. From
	Lord BirchWood's Vita port
HALO_CONSOLE_RENDER_CACHES
	what the renderer made again every frame from a map's own data, kept
	once made, with the same results: a BSP lens flare marker's direction,
	up vector and definition (lens_flare_marker_cache, source/rasterizer/
	rasterizer_lights.c, #1561; 64 KB of statics on 32 bits), forgotten with
	the BSP. The desktop builds make them every frame until they opt in.
	From Lord BirchWood's Vita port
HALO_CONSOLE_FILL_SAVERS
	fewer pixels shaded for the same picture, on a GPU whose fill sets the
	frame rate. The dynamic lights' and the object shadows' passes over the
	structure clipped to the screen rectangle of the volume they can change
	(rasterizer_screen_box, source/rasterizer/xbox/
	rasterizer_xbox_environment.c and rasterizer_xbox_shadows.c, #1556): the
	renderer clips them (halo_d3d_scissor). And the sky drawn right after
	the opaque scene, only on the pixels the scene left uncoloured (a
	stencil bit the game doesn't use marks the ones it colours), so only the
	pixels nothing covers are shaded (render_window, source/render/render.c,
	#1555): the renderer draws it so (halo_d3d_sky_late and
	halo_d3d_sky_late_supported); without it, and in mirrors, the sky is
	drawn first as before. Inside the first-person weapon's screen box (its
	transparent parts, blended over the sky among the opaque scene:
	first_person_weapon_screen_box) the sky is still drawn first (a map
	without compressed vertices: the whole screen while the weapon is
	shown). Both in the OpenGL renderer's port/linux/src/d3d8_gl.c, or the
	port's own. The consoles on the OpenGL layer; the desktop builds draw
	the passes whole and the sky first until they opt in. From Lord
	BirchWood's Vita port
HALO_CONSOLE_XBOX_MAP_SIZES
	a console that plays the Xbox's own maps only (no Custom Edition or
	Halo PC maps): tables the desktop builds size for those maps are sized
	for the Xbox's. The lens flares' occlusion results hold 8,192 rows,
	not 32,768 (source/rasterizer/rasterizer_lights.c; the most markers in
	a retail or Halo CE+ map's BSP is d40's 4,616): 96 KB less. The
	vehicles that respawn where the map put them are 256, not 1,024
	(source/game/game_engine.c; the most a retail or Halo CE+ map places
	is b40's 74): 39 KB less. A map past either limit loses only what is
	past it: the lens flares past it (said once in debug.txt), or those
	vehicles' respawn
HALO_CONSOLE_POINT_LEAF_CELLS
	how many particles, and how many contrail points, have a cell in the
	collision caches' point-leaf cache (source/physics/point_leaf_cache.h,
	HALO_CONSOLE_COLLISION_CACHES): the original Xbox's 256 of each, 16 KB
	of statics, not its whole pools' 1,024 (64 KB). A particle or contrail
	point past them walks the BSP each time, as it would with no cache
HALO_CONSOLE_NO_CE_GEARBOX_MAPS
	no list of the Custom Edition maps made against Halo PC's look
	(port/common/content/game/ce_gearbox_maps.c, about 10 KB of tables): the
	original Xbox, where every Custom Edition map gets the default look.
	The file stays in the build and compiles to nothing, so the build's
	source list needs no change
HALO_CONSOLE_NO_HALOMD_MAPS
	a console that plays Custom Edition maps but not HaloMD's, named in
	the message a HaloMD map gets ("the Xbox"): the menus' map list leaves
	maps_md out (port/linux/game/ui_map_list.c), and a game on a HaloMD
	map says it can't be played here rather than that the map is missing
	(source/cache/cache_files.c)
HALO_CONSOLE_NO_LOADING_PICTURE
	the disc's loading.tga on the loading screen, as the Xbox showed it,
	and no Chupathingy's picture to fall back on (port/linux/game/
	loading_picture.c, display.xbox_loading_picture): the original Xbox,
	whose disc always has the picture and whose memory is short, and the
	Switch. The Xbox 360 and the Wii U have Chupathingy's (about 230 KB):
	the disc's picture when the maps folder has it, else Chupathingy's,
	as the desktop builds do
HALO_CONSOLE_NO_TITLE_CHOICE
	only the classic titles (port/assets/titles, Chupathingy Titles), not
	the second set display.title_font = "cyborg" draws (port/assets/
	titles_cyborg and the menus' ce/port_cyborg, about 2.5 MB of pictures):
	every console, for its memory; the desktop builds and the phones have
	both (HALO_TITLE_CHOICE), and display.title_font = "halo", the titles
	made from the player's own ui.map (port/linux/src/title_tool.c)
HALO_CONSOLE_ANAMORPHIC_SCREEN
	a console that draws 640x480 and can show it on a 16:9 television,
	which stretches the picture to fit (display.widescreen). The port says
	how wide the interface is in the stretched picture (halo_screen_width:
	640, or 852 for 16:9), the present flags that ask for the mode
	(halo_screen_present_flags) and how its units and the 640 pixels
	convert (halo_screen_interface_x, halo_screen_physical_x). The 3D view
	is drawn at the wider aspect in the same 640 pixels (render_cameras.c),
	and the HUD, the menus and their text are laid out as the desktop's
	wide screen lays them out, in the wider units, between
	rasterizer_interface_begin and rasterizer_interface_end (render.c,
	rasterizer_xbox.c), so that they look right once stretched
HALO_CONSOLE_INTERFACE_SPLIT
	a console that draws the 3D picture at a render scale and scales it up
	to its display: the game says where a frame's interface begins
	(render.c render_interface_begin - the HUD, the screen flash, the
	menus, a window without a player), and the console's renderer
	(halo_d3d_interface_begin, the port's own) draws what follows at the
	display's resolution, over the scaled picture. Not the loading screen,
	whose frames are read back out of the back buffer
HALO_CONSOLE_PROMPT_BUTTON_NAMES
	a console whose own controls the player can move the game's buttons
	between: a Halo 2 or Halo 3 prompt that names a bumper in words
	("Press RB to ...", halo2_mode.c halo2_mode_prompt_button_text) asks
	the console for the name of the control the button is on now
	(halo_console_prompt_button_name, the port's own; NULL on none: the
	map's picture is drawn)
HALO_PORT_WIDE_INTERFACE
	(not set by a port) a build whose interface can be wider than 640
	columns: every native build, and a console with
	HALO_CONSOLE_ANAMORPHIC_SCREEN. The HUD's zoomed view and the menus'
	full-screen fades have code for it (hud_draw.c, ui_widget.c)
HALO_CONSOLE_HOST_PLAYERS
	the most players a game this console hosts takes, whatever its network
	tables hold (HALO_CONSOLE_PLAYERS) and whatever Delta says: the original
	Xbox hosts 16 (8 online: HALO_CONSOLE_ONLINE_HOST_PLAYERS) and joins
	games of up to 32 in its builds of 32 (network_server_manager.c's
	hosted maximum; docs/delta/peer.md, "Platform policy"). Its host's
	tables are sized for it too: the hit checks' (network_damage.c), the
	player slots it gives (network_game_manager.c), and its server's and
	own client's queues (network_connection.c). Without it a host takes as
	many as its tables hold
HALO_CONSOLE_HOST_ALONE_TICKS
	the most ticks a frame runs on a host with no other machine in its game
	(its own players and bots: game_time_update, source/game/game_time.c;
	a second's without it, as any host). A console whose tick can cost more
	than its 33 ms gives it (the Vita's Halo 2 and Halo 3 programs: 3): the
	game then slows while that lasts, where a second's ticks a frame made
	every frame take a second. With another machine in the game the host
	keeps the second's: their clocks follow its own
HALO_CONSOLE_CLIENT_GUARD_TICKS
	the most ticks a client's frame runs once the spiral guard is on
	(game_time_client_guard_cap, source/game/game_time.c; 5 without it),
	which is also how far ahead the host's clock may get before the client
	takes it. The original Xbox's is 2: a tick that stays over its 33 ms
	(dead bodies settling, a join into a busy game) runs two a frame and the
	game jumps to the host's clock, instead of five a frame at three frames
	a second. Hosts, local games and films never have the guard
HALO_CONSOLE_CLIENT_RELAX_BUDGET
	the most dead bodies a network client lets settle onto the ground in a
	tick (the limp body's relaxation, biped_update_dead, source/units/
	bipeds.c); the others wait their turn, holding their pose, and settle
	in the next ticks. Each body still takes every step it would have, so
	it ends in the same pose. The original Xbox's is 8: a join into a busy
	game had about 60 bodies settling at once there, most of a 64 ms tick
	(#2012). Hosts, local games and films let every body settle at once, as
	the game does, and so does a client without it
HALO_CONSOLE_NETWORK_COOP
	network co-op on a console without the desktop's game browser: the
	Multiplayer menu's ONLINE CO-OP hosts the campaign (ui_widget.c), Select
	Map listing the campaign's levels alone and the level chosen going
	straight to the lobby, and the console's lists keep co-op games
	(network_client_message_handler.c). The port builds the co-op layer
	(port/linux/game/network_coop.c and the coop_*.c beside it). The
	original Xbox turns it on from its compile line (warthog-xbox's build)
HALO_CONSOLE_HOST_STATUS
	a line from the console port in its host's lobby while the host waits
	for its first player (the Xbox's networked pregame screen's status
	line, which the wait leaves empty: ui_widget_game_data_input_functions.c),
	saying who can join: the port's console_host_status_text, NULL for
	none. The original Xbox turns it on from its compile line, for the
	games it hosts (warthog-xbox's build)
HALO_CONSOLE_ONLINE_HOST_PLAYERS
	the most players a game this console hosts for the internet takes
	(network_server_manager.c), below its hosting limit
	(HALO_CONSOLE_HOST_PLAYERS, which a game for System Link alone keeps).
	The port says whether its games are hosted for the internet
	(console_host_online). The original Xbox's is 8, the host and 7, from
	its compile line (warthog-xbox's build)
HALO_CONSOLE_COOP_PLAYERS
	the most players of a network co-op game this console plays: a game it
	hosts takes no more (network_server_manager.c), and it does not join
	one that has as many already, or stays in one that grows past it
	(network_client_message_handler.c). The original Xbox's is 4, for its
	64 MB. Without it a co-op game takes as many as its host says (16 by
	default)
HALO_CONSOLE_COOP_HEAP
	network co-op's large tables taken from the heap when a co-op game
	first needs them and given back at the next game's start, instead of
	held from the start for everything a map can hold (about 250 KB on the
	original Xbox, which its multiplayer, with no AI and no co-op, keeps for
	joining): the host's device groups and its record of what it last sent
	of each object (network_coop.c), grown to the highest object index the
	level uses, and the AI sync's actors (network_actors.c), grown to as
	many as it drives at once. A co-op game that finds no room plays on
	without what didn't fit, logged
HALO_CONSOLE_TRANSIENT_TABLES
	working tables a console keeps only while they are used instead of
	holding them for good: the map families' list of the files found as a
	folder is listed, from the heap (map_families.c, 16 KB), and the
	distributed netcode's buffers for a message widened or narrowed to the
	game's wire, on the stack of the call that uses them
	(network_distributed.c, 12 KB)
HALO_CONSOLE_NO_COOP_ENEMIES
	no extra enemies for co-op's players on a host of this console
	(coop_enemies.h's answers, without coop_enemies.c): the level's own, as
	the original Xbox, which has no network.coop_enemies_mode, plays them
HALO_CONSOLE_SERVER_CLOSE_GRACE
	the original game's one-second wait when a hosted game ends, before the
	host's transport closes (network_game_server_dispose, source/
	networking/network_server_manager.c): for a console on the XDK's XNet,
	whose sockets need it. The native transports flush before they close
	and need no wait
HALO_CONSOLE_FRAME_RATE
	a console that draws one frame a tick, as the Xbox did, and can draw
	60 frames a second over its 30 Hz ticks instead (display.frame_rate,
	off by default). The port says the refresh rate the device is made for
	(halo_console_frame_rate: 30 or 60, read once, before
	rasterizer_initialize makes it) and whether frames are drawn between
	the ticks (halo_interpolation_enabled, the same answer for the whole
	run). At 60 the frame pacer steps down to 30 while a scene can't hold
	60 and back up when it can (main_update_time's stabilization). The
	port also says the display's refresh rate once the device is made
	(halo_console_refresh_rate: 60, or 50 on a PAL television without
	PAL60). The game's clock counts that display's vertical blanks, and
	its frames are paced to them: at 50 Hz, 60 is a frame every blank (50
	a second) and 30 a frame each tick, on the first blank after it is due
	(main_update_time); the ticks stay 30 a second on every display
HALO_CONSOLE_VIEW_INTERPOLATION
	the frames between ticks move the view only, with no memory of their
	own (port/linux/game/render_interpolation.c): on foot in first person
	the camera turns with the stick every frame and eases into each tick's
	place, and the first-person weapon eases with it; the objects are drawn
	where the tick left them, as the H1 Performance Build drew them. The
	native builds' blend of every object between ticks (about 0.5 MB more
	on a busy map) is not made
HALO_CONSOLE_TICK_OVERLAP
	the game tick on a thread of its own beside the render
	(port/linux/include/tick_overlap.h, port/linux/game/tick_overlap.c):
	main_loop starts the frame's update there just before it draws and joins
	it after the present, so the render draws the state the last update left
	while the next one runs, and a frame takes about the longer of the two
	instead of both. Nothing is copied but each moving object's nodes and
	the clusters' object and light lists; what the tick deletes stays
	readable to the render until the join. The tick computes what it
	computes without the thread (tools/test_determinism.py --tick-overlap).
	The port may give its waits, the tick's core and its clock
	(console_tick_overlap_port_set) and the tick's stack
	(HALO_CONSOLE_TICK_OVERLAP_STACK_SIZE, 8 MB by default).
	HALO_TICK_OVERLAP=0 in the environment keeps the tick on the game's
	thread (a test). It implies HALO_CONSOLE_VIEW_INTERPOLATION and draws
	no frames of its own between ticks' snapshots (no smooth functions,
	shakes or particle streams). configure.py --console-tick-overlap builds
	it on Linux, to test it there; never a build to ship
HALO_CONSOLE_RENDER_VIEW
	with HALO_CONSOLE_TICK_OVERLAP: the render reads the objects the tick
	moves as the last update left them, not live (tick_overlap.h). The
	tick thread copies each moving object's whole datum when its update is
	done (beside the poses it copied already), and render_objects.c's
	object_get and the few getters it calls in objects.c (functions,
	colours, permutations, blocks) give that copy while the next update
	runs, so an object's bounding sphere, level of detail, lighting place,
	flags and children are of the same update as its nodes and the camera.
	Without it those were read as the tick wrote them: two reads of an
	object's level of detail in one frame could differ, and a moving
	object's sphere was a tick ahead of its pose. HALO_RENDER_VIEW=0 in the
	environment reads them live again; _VERIFY=1 counts the reads the tick
	moved and checks the render never writes the copy; _AB=n alternates.
	With no tick beside the render nothing changes. Drawing only
HALO_CONSOLE_FLICKER_FILTER
	a console on a television whose flicker filter is a setting
	(display.flicker_filter): the port gives the level, 0 to 5
	(halo_console_flicker_filter), set once the device is made. The Xbox
	game asked for 5
HALO_CONSOLE_WAITED_VISIBILITY_TESTS
	a console whose Direct3D waits for a visibility test's count, as the
	Xbox's does: a lens flare reads its test from the slot of its index in
	the frame's list, as the Xbox game did. Every other build's counts come
	back frames later, so each flare keeps a slot of its own and reads only
	counts of its own tests (rasterizer_lights.c)
HALO_PORT_FRAMES_BETWEEN_TICKS
	(not set by a port) a build that can draw several frames a tick: every
	native build, and a console with HALO_CONSOLE_FRAME_RATE. What the Xbox
	counted in frames, a frame being a tick there, is counted in ticks
	(the HUD's timers, effects, particles, contrails, lighting refreshes);
	where that would change play or sound at one frame a tick (a held
	button's count, the listener's velocity, the pause lock), the build
	asks halo_port_frames_between_ticks() and keeps the Xbox's counting
	when the answer is no

A big-endian console (HALO_BIG_ENDIAN, its prefix header) reads the maps,
which are the Xbox's, little-endian, through port/console/game's byte swap
of their headers and tags. A 32-bit console whose memory cannot have the
Xbox's addresses builds with the 64-bit builds' pointers over a window
placed wherever it has room (HALO_64BIT with HALO_WINDOW_TRANSLATED, on its
compile lines: source/cseries/xbox_address.h).
*/

#ifndef __HALO_CONSOLE_FEATURES_H
#define __HALO_CONSOLE_FEATURES_H

#ifdef HALO_SWITCH_CONSOLE
#define HALO_CONSOLE_PARTICLE_TICKS 1
#define HALO_CONSOLE_GPU_RESOURCE_HOOKS 1
#define HALO_CONSOLE_NO_WRITE_WATCH 1
#define HALO_CONSOLE_HOST_ART 1
#define HALO_CONSOLE_MAP_LOAD_HOOKS 1
#define HALO_CONSOLE_STATUS_LINE 1
#define HALO_CONSOLE_LOG_THROTTLE 1
#define HALO_CONSOLE_LIGHT_LIMITS 1
#define HALO_CONSOLE_DECODE_IN_MIXER 1
#define HALO_CONSOLE_RENDER_CACHES 1
#define HALO_CONSOLE_SAFE_SAVES 1
#endif

#ifdef HALO_WIIU_CONSOLE
#define HALO_CONSOLE_PARTICLE_TICKS 1
#define HALO_CONSOLE_READ_PRIORITY 1
#define HALO_CONSOLE_NO_WRITE_WATCH 1
#define HALO_CONSOLE_LOG_THROTTLE 1
#define HALO_CONSOLE_WINDOW_MAXIMUM 0x10000000UL
#define HALO_CONSOLE_NO_THREAD_LOCAL 1
#define HALO_CONSOLE_WIDE_TIME_T 1
#define HALO_CONSOLE_LOG_ECHO 1
#define HALO_CONSOLE_ONLINE_GAMES 1
#define HALO_CONSOLE_WAIT_POLL 1
#define HALO_CONSOLE_GL_LAYER 1
#define HALO_CONSOLE_FILL_SAVERS 1
#define HALO_CONSOLE_LIGHT_LIMITS 1
#define HALO_CONSOLE_OVERSIZED_MAPS 1
#define HALO_CONSOLE_MENU_PLATFORM "wiiu"
#define HALO_CONSOLE_ANIMATION_FRAMES 1
#define HALO_CONSOLE_FEWER_WALKS 1
#define HALO_CONSOLE_MARKER_LOOKUPS 1
#define HALO_CONSOLE_COLLISION_CACHES 1
#define HALO_CONSOLE_DECODE_IN_MIXER 1
#define HALO_CONSOLE_RENDER_CACHES 1
#define HALO_CONSOLE_SAFE_SAVES 1
#endif

/* (xbox_address.h read first, with the window at its default: the units
would disagree about where the heap starts) */
#if defined(HALO_CONSOLE_WINDOW_LOW) && defined(XBOX_WINDOW_LOW) && XBOX_WINDOW_LOW != HALO_CONSOLE_WINDOW_LOW
#error the prefix header reads halo_console_features.h after xbox_address.h: read it first (HALO_CONSOLE_WINDOW_LOW)
#endif

#ifdef HALO_XBOX_CONSOLE
#define HALO_CONSOLE_PARTICLE_TICKS 1
#define HALO_CONSOLE_READ_PRIORITY 1
#define HALO_CONSOLE_IO_RETRY_FOREVER 1
#define HALO_CONSOLE_LOG_BUFFER 1
/* (the H1 Performance Build's 64 KB; the retail game had 16 KB) */
#define HALO_CONSOLE_WIDGET_POOL_SIZE 0x10000
#define HALO_CONSOLE_ONLINE_GAMES 1
#define HALO_CONSOLE_OVERSIZED_MAPS 1
#define HALO_CONSOLE_LIGHT_LIMITS 1
#define HALO_CONSOLE_XBOX_MAP_SIZES 1
#define HALO_CONSOLE_MATCH_LIGHT_LIMITS 1
#define HALO_CONSOLE_NO_HALOMD_MAPS "the Xbox"
#define HALO_CONSOLE_SERVER_CLOSE_GRACE 1
#define HALO_CONSOLE_HOST_PLAYERS 16
#define HALO_CONSOLE_CLIENT_GUARD_TICKS 2
#define HALO_CONSOLE_CLIENT_RELAX_BUDGET 8
#define HALO_CONSOLE_ANAMORPHIC_SCREEN 1
#define HALO_CONSOLE_FRAME_RATE 1
#define HALO_CONSOLE_VIEW_INTERPOLATION 1
#define HALO_CONSOLE_FLICKER_FILTER 1
#define HALO_CONSOLE_WAITED_VISIBILITY_TESTS 1
#define HALO_CONSOLE_ANIMATION_FRAMES 1
#define HALO_CONSOLE_FEWER_WALKS 1
#define HALO_CONSOLE_MARKER_LOOKUPS 1
#define HALO_CONSOLE_COLLISION_CACHES 1
#define HALO_CONSOLE_POINT_LEAF_CELLS 256
#define HALO_CONSOLE_TRANSIENT_TABLES 1
#define HALO_CONSOLE_NO_CE_GEARBOX_MAPS 1
#define HALO_CONSOLE_RENDER_CACHES 1
#define HALO_CONSOLE_SAFE_SAVES 1
#endif

/* a tick beside the render (above): the frames keep no snapshots between
ticks, and make nothing of their own in the game state */
#ifdef HALO_CONSOLE_TICK_OVERLAP
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
#define HALO_CONSOLE_VIEW_INTERPOLATION 1
#endif
#ifndef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
#define HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
#endif
#ifndef HALO_CONSOLE_NO_PARTICLE_STREAMS
#define HALO_CONSOLE_NO_PARTICLE_STREAMS
#endif
#ifndef HALO_CONSOLE_NO_SMOOTH_SHAKE
#define HALO_CONSOLE_NO_SMOOTH_SHAKE
#endif
#endif

#if !defined(HALO_XBOX_CONSOLE) || defined(HALO_CONSOLE_ANAMORPHIC_SCREEN)
#define HALO_PORT_WIDE_INTERFACE 1
#endif

#if !defined(HALO_XBOX_CONSOLE) || defined(HALO_CONSOLE_FRAME_RATE)
#define HALO_PORT_FRAMES_BETWEEN_TICKS 1
#endif
#ifdef HALO_CONSOLE_FRAME_RATE
/* (defined by the port) */
short halo_console_frame_rate(void);
short halo_console_refresh_rate(void);
int halo_interpolation_enabled(void);
/* (a console draws its ticks only, unless its setting asks for more) */
#define halo_port_frames_between_ticks() (halo_interpolation_enabled() != 0)
#else
#define halo_port_frames_between_ticks() 1
#endif
#ifdef HALO_CONSOLE_FLICKER_FILTER
/* (defined by the port) */
long halo_console_flicker_filter(void);
#endif

/* (the desktop builds copy maps to the Xbox's cache files too: a map pack's
larger maps take a campaign map's there as well) */
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_PLAYERS) && !defined(HALO_CONSOLE_OVERSIZED_MAPS)
#define HALO_CONSOLE_OVERSIZED_MAPS 1
#endif

#ifdef HALO_XBOX360_CONSOLE
#define HALO_CONSOLE_PARTICLE_TICKS 1
#define HALO_CONSOLE_READ_PRIORITY 1
#define HALO_CONSOLE_NO_WRITE_WATCH 1
#define HALO_CONSOLE_GPU_RESOURCE_HOOKS 1
#define HALO_CONSOLE_DEBUG_CHANNEL 1
#define HALO_CONSOLE_HALT_TO_LAUNCHER 1
#define HALO_CONSOLE_GL_LAYER 1
#define HALO_CONSOLE_FILL_SAVERS 1
#define HALO_CONSOLE_XBOX_RENDER_SIZES 1
#define HALO_CONSOLE_RENDER_TIMING 1
#define HALO_CONSOLE_NATIVE_RENDERER 1
#define HALO_CONSOLE_PARTICLE_LIMIT "1024"
#define HALO_CONSOLE_ONLINE_GAMES 1
#define HALO_CONSOLE_LIGHT_LIMITS 1
#define HALO_CONSOLE_OVERSIZED_MAPS 1
#define HALO_CONSOLE_MENU_PLATFORM "x360"
#define HALO_CONSOLE_ANIMATION_FRAMES 1
#define HALO_CONSOLE_FEWER_WALKS 1
#define HALO_CONSOLE_MARKER_LOOKUPS 1
#define HALO_CONSOLE_COLLISION_CACHES 1
#define HALO_CONSOLE_DECODE_IN_MIXER 1
#define HALO_CONSOLE_RENDER_CACHES 1
#define HALO_CONSOLE_SAFE_SAVES 1
#define HALO_CONSOLE_MAP_SWAP_CACHE 1
#define HALO_CONSOLE_LOAD_TIMING 1
#define HALO_CONSOLE_COPY_OVERLAP 1
#define HALO_CONSOLE_CACHE_FILES_BY_USE 1
/* (its shadow maps: 512x512 at most, beside the screen in its 10 MB of EDRAM;
d3d8_gl.c) */
#define HALO_CONSOLE_SHADOW_MAP_MAXIMUM 512
#ifdef HALO_CONSOLE_DEBUG_TOOLS
#define HALO_CONSOLE_BRINGUP_LOG 1
#endif
#endif

/* the Guide (port/linux/game/guide.c, port/linux/src/social.c) and the
presence it tells the site (browser.c): desktop and Android first; each
console gets them sized to its limits later */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_NO_GUIDE) && \
	!(defined(HALO_CONSOLE_GUIDE) && defined(HALO_GAME_BROWSER))
#define HALO_CONSOLE_NO_GUIDE 1
#endif
/* (the Guide's builds: the game list's, not the consoles' nor the dedicated
server's, which has no player) */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_GUIDE) && !defined(HALO_SERVER)
#define HALO_GUIDE 1
#endif

/* the Xbox's 22 MB tag cache only (source/cache/physical_memory_map.h,
TAG_CACHE_MAXIMUM_SIZE): every console, where the Japanese release's 288 KB
more is a decision per console; a map of that build is refused, plainly
(cache_files.c, cache_file_header_verify). The desktops and Android reserve
the larger one */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_XBOX_TAG_CACHE)
#define HALO_CONSOLE_XBOX_TAG_CACHE 1
#endif

/* the data folder's own layout (game_assets.h): every console; the desktops,
Android and the dedicated server keep their files in assets_<game> */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_MAP_FOLDERS)
#define HALO_CONSOLE_MAP_FOLDERS 1
#endif

/* the plain missing maps screen (missing_maps_screen.c): every console; the
desktops check the maps before the game starts (sdl_platform.c) */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_MISSING_MAPS_SCREEN)
#define HALO_CONSOLE_MISSING_MAPS_SCREEN 1
#endif

/* a missing Custom Edition map downloaded from the game's host, peer to
peer, when the player allows it (network.map_downloads_from_host,
port/linux/src/map_download.c "From the host", map_share_client.c): the
game list's builds with a player (the desktops and Android), not the
consoles nor the dedicated server, which downloads nothing */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_NO_HOST_MAP_DOWNLOADS)
#define HALO_CONSOLE_NO_HOST_MAP_DOWNLOADS 1
#endif
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_HOST_MAP_DOWNLOADS) && !defined(HALO_SERVER)
#define HALO_HOST_MAP_DOWNLOADS 1
#endif

/* the menus' map list's rows (ui_map_list.c): a console's own size. The
original Xbox's: its 13, Custom Edition+ and a Custom Edition folder, and a
pack or two of about 30 maps each (Halo: Not Halo Edition has 29), with room
to spare; 40 left a pack listed last out (warthog-xbox #145) */
#if defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_MAP_LIST_ROWS)
#define HALO_CONSOLE_MAP_LIST_ROWS 128
#endif
/* (and their names' and descriptions' wide characters, pooled: 24 KB, about
100 a row. The Xbox's own rows keep theirs in ui.map, and the maps without
a description share one) */
#if defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_MAP_LIST_TEXT)
#define HALO_CONSOLE_MAP_LIST_TEXT 12288
#endif
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_MAP_LIST_ROWS)
#define HALO_CONSOLE_MAP_LIST_ROWS 256
#endif

/* Stubbs mode (port/linux/game/stubbs_mode.c), an early look: the desktop
builds alone for now, not the consoles */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_NO_STUBBS)
#define HALO_CONSOLE_NO_STUBBS 1
#endif

/* Stubbs mode's counts past Halo's, in the builds that have Stubbs mode (the
desktop's): 35 material types where Halo has 33 (source/game/game_globals.h),
12 campaign teams where Halo has 10 (source/game/game.h).
Halo's maps are still checked against Halo's own counts, so they play as
before; a console keeps Halo's counts and builds as before */
#if !defined(HALO_CONSOLE_NO_STUBBS) && !defined(HALO_STUBBS_LIMITS)
#define HALO_STUBBS_LIMITS 1
#endif

/* the medals' icons (port/assets/medals, tools/medal_assets.py: the site's
medals), in the kill feed (display.medals) and DELTA's SERVICE RECORD: the
game list's builds with a player (HALO_GAME_BROWSER: the desktops and the
phones), so no console build and not the dedicated server. Those keep the
HUD's text lines. (The 32-pixel atlas is there for a console that draws
them one day; the builds embed the 64-pixel one) */
#if defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_NO_MEDAL_ICONS)
#define HALO_CONSOLE_NO_MEDAL_ICONS 1
#endif
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_MEDAL_ICONS) && !defined(HALO_SERVER)
#define HALO_MEDAL_ICONS 1
#endif

/* DKrumpp's HD buttons (port/assets/buttons_hd: the Duke's, PlayStation's
and Switch's, gem and flat), the prompts' input.button_style and
input.hud_buttons: the builds with the overlay's prompts (HALO_GAME_BROWSER)
but the dedicated server's. Not on an OpenGL ES 2 console, whose icons are
one texture of them stacked, 40 of them past its texture size; those keep
the prompts they have */
#if defined(HALO_CONSOLE_GLES2) && !defined(HALO_CONSOLE_NO_HD_BUTTONS)
#define HALO_CONSOLE_NO_HD_BUTTONS 1
#endif
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_HD_BUTTONS) && !defined(HALO_SERVER)
#define HALO_HD_BUTTONS 1
#endif
/* a handheld whose buttons are its own (HALO_CONSOLE_HANDHELD_BUTTONS) and that has the overlay: every prompt's button -
the menus' legends, the HUD's messages, Halo 3's texts' button characters - is drawn by the overlay as that handheld's
button (its prompt scheme's glyphs: no art of DKrumpp's, no setting), never as the Xbox's picture from the player's
files, and where those files have no picture at all (a PC ui.map's legends) */
#if defined(HALO_CONSOLE_HANDHELD_BUTTONS) && defined(HALO_GAME_BROWSER) && !defined(HALO_HD_BUTTONS)
#define HALO_HANDHELD_PROMPT_BUTTONS 1
#endif

/* screenshots and clips (port/linux/src/capture.c): the desktop builds'
alone, with DELTA's toasts; not the consoles, the phones or the
dedicated server */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_NO_CAPTURE)
#define HALO_CONSOLE_NO_CAPTURE 1
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CAPTURE) && !defined(HALO_ANDROID) && !defined(HALO_IOS)
#define HALO_CAPTURE 1
#endif

/* Delta's device identity (port/linux/src/identity.c, browser.c): desktop and
Android; consoles get it with their own endpoints later */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_NO_DELTA_IDENTITY)
#define HALO_CONSOLE_NO_DELTA_IDENTITY 1
#endif
/* (its builds: the game list's, not the consoles' nor the dedicated
server's, which has no player) */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_IDENTITY) && !defined(HALO_SERVER)
#define HALO_DELTA_IDENTITY 1
#endif
/* verified names in games (Delta Peer's identity capability: delta_peer.c,
delta_peer_game.c): the game list's builds, and the dedicated server, which
checks its players' proofs and keeps the revocation list; the consoles
leave it out with the rest of HALO_CONSOLE_NO_DELTA_IDENTITY */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_IDENTITY)
#define HALO_DELTA_PEER_IDENTITY 1
#endif
/* the flame on a verified tester's, developer's or project lead's helmet
(port/linux/game/developer_flames.c, display.developer_flames): the builds that check verified names in games and
draw them. The consoles don't offer verified names yet, so they have no card
to draw one from, and leave it out with HALO_CONSOLE_NO_DELTA_IDENTITY; the
dedicated server draws nothing */
#if defined(HALO_DELTA_PEER_IDENTITY) && !defined(HALO_SERVER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE) && \
	!defined(HALO_CONSOLE_NO_DEVELOPER_FLAMES)
#define HALO_DEVELOPER_FLAMES 1
#endif

/* (the Xbox 360 and the Wii U, whose maps folders often lack loading.tga,
have Chupathingy's picture to fall back on) */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_XBOX_CONSOLE)) && \
	!defined(HALO_WIIU_CONSOLE) && !defined(HALO_XBOX360_CONSOLE) && !defined(HALO_CONSOLE_NO_LOADING_PICTURE)
#define HALO_CONSOLE_NO_LOADING_PICTURE 1
#endif

/* the titles' second set, display.title_font = "cyborg" (the generated
hud_hires_assets.c's titles and menus' files, hud_hires.c, menu_files.c):
not on the consoles, HALO_CONSOLE_NO_TITLE_CHOICE */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_NO_TITLE_CHOICE)
#define HALO_CONSOLE_NO_TITLE_CHOICE 1
#endif
#if !defined(HALO_CONSOLE_NO_TITLE_CHOICE) && !defined(HALO_SERVER)
#define HALO_TITLE_CHOICE 1
#endif

/* a script that has waited 2 minutes or more in one sleep_until, said once
in the log (source/hs/hs_runtime.c): on a console a level whose script never
goes on looks like a hang, and its log is all there is. Not on the original
Xbox, which keeps retail's. */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_NO_SCRIPT_WAIT_LOG)
#define HALO_CONSOLE_SCRIPT_WAIT_LOG 1
#endif

/* a map's shaders made while its loading screen is up, from its shader key
list (port/linux/src/d3d8_shader_prep.inl, xgpu_shader_keys.c;
display.prepare_shaders): the OpenGL and bgfx renderers of the desktop
builds and Android. A console's renderer can take it later (the Switch's
has its own, HALO_CONSOLE_MAP_LOAD_HOOKS); HALO_CONSOLE_NO_SHADER_PREP
leaves it out */
#if (defined(HALO_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || defined(HALO_WIIU_CONSOLE) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_XBOX360_CONSOLE)) && !defined(HALO_CONSOLE_NO_SHADER_PREP) && \
	!defined(HALO_CONSOLE_SHADER_PREP)
#define HALO_CONSOLE_NO_SHADER_PREP 1
#endif
#if !defined(HALO_CONSOLE_NO_SHADER_PREP) && !defined(HALO_SERVER)
#define HALO_SHADER_PREP 1
#endif
/* (the game's calls into a renderer as a map loads: d3d8_gl_map_loading,
d3d8_gl_map_progress, d3d8_gl_map_waiting, d3d8_gl_map_loaded) */
#if defined(HALO_SHADER_PREP) || defined(HALO_CONSOLE_MAP_LOAD_HOOKS)
#define HALO_MAP_LOAD_HOOKS 1
#endif

#ifdef HALO_CONSOLE_WAIT_POLL
/* (defined by the port) */
void console_wait_poll(void);
void console_trace(const char *format, ...);
#endif

#endif
