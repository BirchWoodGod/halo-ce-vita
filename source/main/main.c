/*
MAIN.C

symbols in this file:
000EF6F0 0010:
	_main_get_seconds_elapsed (0000)
000EF700 0080:
	_gamepad_button_is_down (0000)
000EF780 0010:
	_game_connection_set (0000)
000EF790 0010:
	_game_connection (0000)
000EF7A0 0010:
	_main_disallow_persistent_storage (0000)
000EF7B0 0060:
	_main_set_map_name (0000)
000EF810 0010:
	_main_defer_map_map_change (0000)
000EF820 0030:
	_main_set_multiplayer_map_name (0000)
000EF850 0010:
	_main_get_map_name (0000)
000EF860 0010:
	_main_get_multiplayer_map_name (0000)
000EF870 0020:
	_main_set_difficulty (0000)
000EF890 0010:
	_main_get_difficulty (0000)
000EF8A0 0040:
	_sort_desired_local_player_controllers (0000)
000EF8E0 01d0:
	_code_000ef8e0 (0000)
000EFAB0 0020:
	_main_reset_map (0000)
000EFAD0 0020:
	_main_revert_map (0000)
000EFAF0 0020:
	_main_skip_cinematic (0000)
000EFB10 0010:
	_main_save_map_nonsafe (0000)
000EFB20 0010:
	_main_saving_map (0000)
000EFB30 0010:
	_main_save_cancel (0000)
000EFB40 0040:
	_main_save_map_safe (0000)
000EFB80 0010:
	_main_won_map (0000)
000EFB90 0010:
	_main_lost_map (0000)
000EFBA0 0020:
	_main_respawn (0000)
000EFBC0 0020:
	_main_save_core (0000)
000EFBE0 0050:
	_main_save_core_name (0000)
000EFC30 0020:
	_main_load_core (0000)
000EFC50 0020:
	_main_load_core_at_startup (0000)
000EFC70 0050:
	_main_load_core_name (0000)
000EFCC0 0050:
	_main_load_core_name_at_startup (0000)
000EFD10 0060:
	_main_switch_structure_bsp (0000)
000EFD70 0030:
	_main_skip (0000)
000EFDA0 0040:
	_main_queue_map_name (0000)
000EFDE0 0050:
	_code_000efde0 (0000)
000EFE30 0020:
	_main_goto_main_menu (0000)
000EFE50 0050:
	_main_menu_precache_resources (0000)
000EFEA0 0020:
	_main_menu_unload (0000)
000EFEC0 0010:
	_main_menu_ensure_player_queues_exist (0000)
000EFED0 0010:
	_main_menu_fade_active (0000)
000EFEE0 0010:
	_main_menu_switch_to_single_player (0000)
000EFEF0 0010:
	_main_set_game_connection_to_film_playback (0000)
000EFF00 0170:
	_main_get_solo_level_from_name (0000)
000F0070 0010:
	_main_get_current_solo_level (0000)
000F0080 0020:
	_main_get_solo_level_name (0000)
000F00A0 0010:
	_main_run_demos (0000)
000F00B0 0070:
	_code_000f00b0 (0000)
000F0120 01f0:
	_compute_window_bounds (0000)
000F0310 0040:
	_main_get_window_count (0000)
000F0350 00d0:
	_code_000f0350 (0000)
000F0420 0180:
	_code_000f0420 (0000)
000F05A0 0020:
	_code_000f05a0 (0000)
000F05C0 0030:
	_code_000f05c0 (0000)
000F05F0 00b0:
	_code_000f05f0 (0000)
000F06A0 0020:
	_code_000f06a0 (0000)
000F06C0 00e0:
	_code_000f06c0 (0000)
000F07A0 0030:
	_code_000f07a0 (0000)
000F07D0 0040:
	_code_000f07d0 (0000)
000F0810 0040:
	_code_000f0810 (0000)
000F0850 0060:
	_code_000f0850 (0000)
000F08B0 0020:
	_code_000f08b0 (0000)
000F08D0 0020:
	_code_000f08d0 (0000)
000F08F0 0040:
	_code_000f08f0 (0000)
000F0930 0010:
	_code_000f0930 (0000)
000F0940 0220:
	_code_000f0940 (0000)
000F0B60 0050:
	_code_000f0b60 (0000)
000F0BB0 0030:
	_code_000f0bb0 (0000)
000F0BE0 0010:
	_main_framerate_throttle_enabled (0000)
000F0BF0 05a0:
	_code_000f0bf0 (0000)
000F1190 0210:
	_main_rasterizer_throttle (0000)
000F13A0 0020:
	_code_000f13a0 (0000)
000F13C0 0020:
	_main_taking_screenshot (0000)
000F13E0 00b0:
	_main_movie_start (0000)
000F1490 0020:
	_main_movie_stop (0000)
000F14B0 0010:
	_main_stop_time (0000)
000F14C0 0010:
	_main_start_time (0000)
000F14D0 0010:
	_main_crash (0000)
000F14E0 0010:
	_main_print_version (0000)
000F14F0 00c0:
	_main_vertical_blank_interrupt_handler (0000)
000F15B0 0070:
	_main_save_current_solo_map (0000)
000F1620 00c0:
	_main_load_last_solo_map (0000)
000F16E0 0040:
	_main_save_map_no_timeout (0000)
000F1720 00e0:
	_main_load_ui_scenario (0000)
000F1800 0090:
	_main_menu_load (0000)
000F1890 0020:
	_main_roll_credits (0000)
000F18B0 0130:
	_main_pregame_render (0000)
000F19E0 01b0:
	_set_window_camera_values (0000)
000F1B90 0090:
	_main_present_frame (0000)
000F1C20 00c0:
	_code_000f1c20 (0000)
000F1CE0 0050:
	_code_000f1ce0 (0000)
000F1D30 01f0:
	_code_000f1d30 (0000)
000F1F20 02a0:
	_main_framerate_render (0000)
000F21C0 02a0:
	_halt_and_catch_fire (0000)
000F2460 0040:
	_main_loop_of_death (0000)
000F24A0 01c0:
	_code_000f24a0 (0000)
000F2660 0670:
	_main_loop (0000)
002795A8 003a:
	??_C@_0DK@GMPCKHNN@button_index?$DO?$DN0?5?$CG?$CG?5button_index?$DM@ (0000)
002795E4 001b:
	??_C@_0BL@EKABHJPH@c?3?2halo?2SOURCE?2main?2main?4c?$AA@ (0000)
00279600 0037:
	??_C@_0DH@DGKBOONK@?$CIgamepad_index?$DO?$DN0?$CJ?5?$CG?$CG?5?$CIgamepad_i@ (0000)
00279638 0013:
	??_C@_0BD@OOOKAGFE@j?$DMMAXIMUM_GAMEPADS?$AA@ (0000)
00279650 0049:
	??_C@_0EJ@DIAKEACK@?$CIdesired_controllers?$FLi?$FN?$DO?$DN0?$CJ?5?$CG?$CG?5?$CI@ (0000)
0027969C 002c:
	??_C@_0CM@EOEJOPGF@game_connection?$CI?$CJ?5?$DN?$DN?5_game_conne@ (0000)
002796C8 0009:
	??_C@_08FLLKDKH@core?4bin?$AA@ (0000)
002796D4 003b:
	??_C@_0DL@LKJEADLD@warning?0?5core?5file?5name?5will?5be?5@ (0000)
00279710 002c:
	??_C@_0CM@BPJFOCNH@tried?5to?5switch?5to?5invalid?5struc@ (0000)
0027973C 002c:
	??_C@_0CM@IOHNOMHF@tried?5to?5switch?5to?5current?5struc@ (0000)
00279768 0030:
	??_C@_0DA@FGIPPFOE@cannot?5skip?5more?5than?515?5frames?5@ (0000)
00279798 0029:
	??_C@_0CJ@GNBMIDNC@scenario?9?$DOtype?$DN?$DN_scenario_type_m@ (0000)
002797C4 000e:
	??_C@_0O@OJNPMJKK@num_players?$DO0?$AA@ (0000)
002797D4 0039:
	??_C@_0DJ@LGIIGICN@horizontal_index?$DO?$DN0?5?$CG?$CG?5horizonta@ (0000)
00279810 0033:
	??_C@_0DD@NNOBFMAG@vertical_index?$DO?$DN0?5?$CG?$CG?5vertical_in@ (0000)
00279844 0019:
	??_C@_0BJ@LDIFOEOI@player_index?$DMnum_players?$AA@ (0000)
00279860 0017:
	??_C@_0BH@PGKHPIFN@main_new_map?$CI?$CJ?5failed?4?$AA@ (0000)
00279878 0014:
	??_C@_0BE@HPJEDLPC@game_load?$CI?$CJ?5failed?4?$AA@ (0000)
00279890 0041:
	??_C@_0EB@NLDLOJCN@manual?5skipping?5doesn?8t?5work?5out@ (0000)
002798D4 000c:
	??_C@_0M@NBLPJHAH@unsafe?5save?$AA@ (0000)
002798E0 0017:
	??_C@_0BH@JAFGAFKC@gave?5up?5trying?5to?5save?$AA@ (0000)
002798F8 001f:
	??_C@_0BP@JOHDPJOL@?$DLcore_load_name_at_startup?5?$CFs?6?$AA@ (0000)
00279918 0004:
	??_C@_03CCGKKFHG@a?$CLt?$AA@ (0000)
0027991C 000d:
	??_C@_0N@HMFDKLFI@map_name?5?$CFs?6?$AA@ (0000)
0027992C 0003:
	??_C@_02BKFDOEMK@wt?$AA@ (0000)
00279930 000f:
	??_C@_0P@JFNDGJMB@d?3?2?$CFs_init?4txt?$AA@ (0000)
00279940 001e:
	??_C@_0BO@EFIKKGLE@?$CFs_slow_?$CFd_?$CFd_?$CFd_?$CFd_?$CFd_?$CFd?4bin?$AA@ (0000)
00279960 0008:
	__real@3fa26e978d4fdf3c (0000)
00279968 0013:
	??_C@_0BD@BANPCAEP@?5des?5?$CFd?5targ?$CF6I64d?$AA@ (0000)
0027997C 000d:
	??_C@_0N@ONKBMNKN@?5MAINTAIN?5?$CFd?$AA@ (0000)
0027998C 000d:
	??_C@_0N@MLBLHBF@?5RESTORE?5?5?$CFd?$AA@ (0000)
0027999C 000d:
	??_C@_0N@KHJNGILI@?5FAILDOWN?5?$CFd?$AA@ (0000)
002799AC 000d:
	??_C@_0N@KAJPDIPB@?$CI?$CFs?$CF2d?1?$CF2d?$CJ?5?$AA@ (0000)
002799BC 0003:
	??_C@_02LEBOADDI@dn?$AA@ (0000)
002799C0 000c:
	??_C@_0M@FONKJGHM@?$CIok?5?5?5?$CF2d?$CJ?5?$AA@ (0000)
002799CC 0006:
	??_C@_05MPKPLMMK@ignor?$AA@ (0000)
002799D4 0009:
	??_C@_08NGBFCLJE@?$CI?$CFs?$CF2d?$CJ?5?$AA@ (0000)
002799E0 0006:
	??_C@_05KGKFECIJ@fail?5?$AA@ (0000)
002799E8 003a:
	??_C@_0DK@KGLGNIMB@last?$CF6I64d?5init?$CF6I64d?5achv?$CF6I64d@ (0000)
00279A24 0019:
	??_C@_0BJ@GBFFHJIM@?$CF6I64d?$CItarg?$CF6I64d?5?$CFs?$CF2d?$CJ?$AA@ (0000)
00279A40 0009:
	??_C@_08EEAEDAMO@LAPSED?5?5?$AA@ (0000)
00279A4C 0009:
	??_C@_08KMBEHCPI@SYNCED?5?5?$AA@ (0000)
00279A58 0009:
	??_C@_08PLAGFMEO@THROTTLE?$AA@ (0000)
00279A68 004a:
	??_C@_0EK@OBDHCGCK@stuck?5waiting?5for?5VBLANK?5callbac@ (0000)
00279AB4 0006:
	??_C@_05PAONDCEJ@movie?$AA@ (0000)
00279ABC 0019:
	??_C@_0BJ@MFOKCFOP@main_globals?4movie?$DN?$DNNULL?$AA@ (0000)
00279AD8 002a:
	??_C@_0CK@IJIKLLCA@chucky?5was?5here?$CB?5?5NULL?5belongs?5t@ (0000)
00279B04 0031:
	??_C@_0DB@HPIOCFDH@halobeta?5xbox?501?401?414?42342?5Jan?5@ (0000)
00279B38 0038:
	??_C@_0DI@IKBOMHNJ@Couldn?8t?5create?5a?5file?5to?5write?5@ (0000)
00279B70 0011:
	??_C@_0BB@HAHOOKLD@z?3?2last_solo?4txt?$AA@ (0000)
00279B84 0028:
	??_C@_0CI@KPDFMEMF@?$CBmain_globals?4main_menu_scenario@ (0000)
00279BAC 000d:
	??_C@_0N@CBIELCEF@levels?2ui?2ui?$AA@ (0000)
00279BBC 0023:
	??_C@_0CD@IMDNHNHI@congratulations?0?5you?5won?5the?5gam@ (0000)
00279BE0 0014:
	??_C@_0BE@BDDOCJAN@movie?2frame?$CF06d?4tga?$AA@ (0000)
00279BF4 0019:
	??_C@_0BJ@CKCGDFO@error?5opening?5saved?5film?$AA@ (0000)
00279C10 0015:
	??_C@_0BF@LPIHHLNO@?$CFdscreenshot?$CFd?$CFd?4tif?$AA@ (0000)
00279C28 003b:
	??_C@_0DL@LMMABMNB@halobeta?5xbox?501?401?414?42342?5buil@ (0000)
00279C64 001f:
	??_C@_0BP@HEAODFIJ@old?5tags?2internal?5system?5plain?$AA@ (0000)
00279C84 0012:
	??_C@_0BC@FLAPBDJB@end?5of?5saved?5film?$AA@ (0000)
00279C98 0018:
	??_C@_0BI@HBMJOOEK@the?5game?5host?5went?5down?$AA@ (0000)
00307818 0034:
	_global_difficulty_level (0000)
	_player_spawn_count (0004)
	_global_frame_rate_throttle (0006)
	_global_screenshot_size (0008)
00455750 0a63:
	_bss_00455750 (0000)
	_debug_force_frame_rate_update (06d0)
	_debug_no_drawing (06d1)
	_debug_game_save (06d2)
	_debug_frame_rate (06d3)
	_display_framerate (06d4)
	_display_vblank_deltas (06d5)
	_display_precache_progress (06d6)
	_global_screenshot_count (06d8)
*/

/* ---------- headers */

#include "cseries.h"
#include "errors.h"
#include "cseries/profile.h"
#include "cseries/cseries_windows.h"
#include "main.h"
#include "mcc_skulls.h" /* port: MCC's skulls on MCC maps */
#include "real_math.h"
#include "game.h"
#include "game_engine.h"
#include "camera/camera_scripting.h"
#include "game/cheats.h"
#include "game/player_control_runtime.h"
#include "game/players.h"
#include "game/local_players.h"
#include "game/player_queues_new.h"
#include "integer_math.h"
#include "input.h"
#include "input/input_abstraction.h"
#include "shell.h"
#include "event_manager.h"
#include "telnet_console.h"
#include "ui_widget.h"
#include "editor_stubs.h"
#include "console.h"
#include "debug_keys.h"
#include "scenario.h"
#include "scenario/scenario_definitions.h"
#include "cache/cache_files.h"
#include "cache/predicted_resources.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/tiff_file.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "interface/attract_mode.h"
#include "interface/interface.h"
#include "interface/marketing_and_strategic_business_development.h"
#include "opensauce.h" /* port: port/linux/game/opensauce_map.c */
#include "interface/player_ui.h"
#include "interface/terminal.h"
#include "saved games/player_profile.h"
#include "saved games/game_state.h"
#include "sound/sound_manager.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "bink/bink_playback.h"
#include "main/d3d_intimacy.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h" /* port: a co-op game's level won */
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "coop_progress.h" /* port: port/linux/game/coop_progress.c */
#include "camera/director.h"
#include "units/units.h" /* port: the vehicle field of view */
#include "units/unit_definitions.h" /* port: a zoomed view's width */
#include "items/weapons.h" /* port: a zoomed view's width */
#include "camera/observer.h"
#include "cutscene/cinematics.h"
#include "effects/player_effects.h"
#include "physics/collision_usage.h"
#include "physics/collision_debug.h"
#include "hs/hs.h"
#include "render/render.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "tag_files/files.h"
#ifdef HALO_64BIT
#include "input/input_abstraction.h"
#include "interface/player_ui.h"
#include "interface/marketing_and_strategic_business_development.h"
#endif
#include "halo_perf_log.h" /* port: console.perf_log */
#include "plasma_lighting.h" /* port: port/linux/game/plasma_lighting.c */
#include "mcc_cache.h"
#include "mcc_main.h"
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "stubbs_campaign.h" /* port: port/linux/game/stubbs_campaign.c */
#include "spv3_mode.h" /* port: port/linux/game/spv3_mode.c */
#include "halt_facts.h" /* port: the halt screen's facts */
#include "lua_scripting.h" /* port: Chimera scripts' "precamera" (port/linux/game/lua_scripting.c) */
#include "script_rcon.h" /* port: the scripts' rcon (port/linux/game/script_rcon.c) */
#ifdef HALO_GUIDE
#include "halt_screen.h" /* port: port/linux/game/halt_screen.c */
#endif
#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)
#include "ce_session.h" /* port: a Custom Edition server's game (port/linux/game/ce_session.c) */
#define MAIN_CE_SESSION_ACTIVE() ce_session_active()
#else
#define MAIN_CE_SESSION_ACTIVE() FALSE
#endif

/* port: the main loop's stage, for the console's bring-up watchdog
(port/xbox/src/xbox_port.c); nothing elsewhere */
#ifdef HALO_XBOX_CONSOLE
extern char const *volatile xbox_main_stage;
#define MAIN_STAGE(name) (xbox_main_stage = (name))
#elif defined(HALO_CONSOLE_BRINGUP_LOG)
/* (the console's profile log: cseries/frame_profile.h) */
#include "cseries/frame_profile.h"
#define MAIN_STAGE(name) FRAME_STAGE(name)
#else
#define MAIN_STAGE(name) ((void)0)
#endif
#ifdef HALO_CONSOLE_LOAD_TIMING
#include "map_load_timing.h" /* port: port/console/game/map_load_timing.c */
#endif

/* ---------- constants */

enum
{
	_bitmap_format_x8r8g8b8 = 10,
};

enum
{
	_text_justification_left = 0,
	_text_justification_right,
};

/* port: a network game's frame this long or longer is noted in debug.txt
(milliseconds; a client's connection times out after 15 seconds of silence) */
enum
{
	LONG_NETWORK_FRAME_MILLISECONDS = 2000,
};

/* ---------- macros */

/* ---------- structures */

/*
struct _main_globals
{
	long long last_time_clocks; // 0x0
	unsigned long last_time_msec; // 0x8
	long long last_render_clocks; // 0x10
	long long last_vblank_index; // 0x18
	long long last_initial_vblank_index; // 0x20
	long long last_achievable_vblank_index; // 0x28
	long long last_present_vblank_index; // 0x30
	unsigned char did_time_overflow_occur; // 0x38
	float seconds_elapsed; // 0x3C
	short connection; // 0x40
	unsigned short screenshot_identifier; // 0x42
	bitmap_data *movie; // 0x44
	long recording_start_tick; // 0x48
	long recording_stop_tick; // 0x4C
	long recording_frame_index; // 0x50
	float recording_dt; // 0x54
	unsigned char reset_map; // 0x58
	unsigned char rename_map; // 0x59
	unsigned char revert_map; // 0x5A
	unsigned char skip_cinematic; // 0x5B
	unsigned char save_map; // 0x5C
	unsigned char save_map_safely; // 0x5D
	unsigned char save_map_timeout; // 0x5E
	unsigned char saving_map; // 0x5F
	long ticks_until_next_save_check; // 0x60
	long ticks_unable_to_save; // 0x64
	unsigned long map_change_load_timer; // 0x68
	short safe_intervals; // 0x6C
	unsigned char won_map; // 0x6E
	unsigned char lost_map; // 0x6F
	unsigned char respawn; // 0x70
	unsigned char save_core; // 0x71
	unsigned char load_core; // 0x72
	unsigned char load_core_at_startup; // 0x73
	short switch_to_structure_bsp_index; // 0x74
	unsigned char main_menu_scenario_loaded; // 0x76
	unsigned char want_to_be_at_main_menu; // 0x77
	unsigned char run_xdemos; // 0x78
	unsigned char fade_to_dashboard; // 0x79
	unsigned char exit_to_dashboard; // 0x7A
	unsigned char want_to_exit; // 0x7B
	long idle_timeout; // 0x7C
	long idle_last_interesting; // 0x80
	long idle_last_activity; // 0x84
	unsigned char playback_last_recording; // 0x88
	unsigned char halt_time_scale; // 0x89
	unsigned char restart_time; // 0x8A
	unsigned char load_last_solo_level; // 0x8B
	unsigned char cutscene_skip; // 0x8C
	short skip_ticks; // 0x8E
	short loss_timer; // 0x90
	short respawn_timer; // 0x92
	unsigned char queue_map; // 0x94
	unsigned char pad0[3]; // 0x95
	unsigned char solo_try_and_load_from_persistent_storage; // 0x98
	char soloplayer_map_name[256]; // 0x99
	char multiplayer_map_name[256]; // 0x199
	char queued_map_name[256]; // 0x299
	unsigned char want_to_connect; // 0x399
	char connect_address[32]; // 0x39A
	char connect_password[9]; // 0x3BA
	short vblank_interval_current; // 0x3C4
	short vblank_interval_minimum; // 0x3C6
	unsigned char vblank_interval_held; // 0x3C8
	short vblank_failure_count[6]; // 0x3CA
	long long vblank_last_failure_time[6]; // 0x3D8
	unsigned long *vblank_flip_counter; // 0x408
	short vblank_flip_delta_next_index; // 0x40C
	short vblank_flip_deltas[15]; // 0x40E
};
*/

struct _main_globals
{
	unsigned long frame_start_milliseconds;
	byte reserved04[4];
	union
	{
		__int64 rasterizer_target_index;
		struct
		{
			unsigned long rasterizer_frame_index;
			unsigned long rasterizer_vertical_blank_index;
		};
	};
	__int64 rasterizer_initial_index;
	__int64 rasterizer_throttle_start_index;
	__int64 rasterizer_throttle_end_index;
	real seconds_elapsed;
	short connection;
	unsigned short screenshot_identifier;
	struct bitmap_data *movie;
	long recording_start_tick;
	long recording_stop_tick;
	long recording_frame_index;
	real recording_dt;
	boolean reset_map;
	boolean defer_map_change;
	boolean revert_map;
	boolean skip_cinematic;
	boolean saving_map;
	boolean save_map_safely;
	boolean save_map_timeout;
	boolean save_map_completed;
	long ticks_until_next_save_check;
	long ticks_unable_to_save;
	unsigned long map_change_load_timer;
	short safe_intervals;
	boolean won_map;
	boolean lost_map;
	boolean respawn;
	boolean save_core;
	boolean load_core;
	boolean load_core_at_startup;
	short switch_to_structure_bsp_index;
	boolean main_menu_scenario_loaded;
	boolean want_to_be_at_main_menu;
	boolean run_xdemos;
	boolean playback_last_recording;
	boolean halt_time_scale;
	boolean restart_time;
	boolean load_last_solo_level;
	boolean skip;
	short skip_ticks;
	short loss_timer;
	short respawn_timer;
	boolean queue_map;
	byte __unknown121[0x3];
	boolean allow_persistent_storage;
	char soloplayer_map_name[256];
	char multiplayer_map_name[256];
	char queued_map_name[256];
	char core_name[64];
	byte reserved3B5;
	short vblank_interval_current;
	short vblank_interval_requested;
	boolean vblank_interval_held;
	byte reserved3BB;
	short vblank_failure_counts[6];
	__int64 vblank_last_failure_indices[6];
	volatile unsigned int *d3d_flip_count;
	short vblank_flip_delta_index;
	short vblank_flip_deltas[15];
	char vblank_debug_string[0x200];
	byte reserved61C[4];
};

typedef char main_hud_globals_font_tag_index_offset_assert[
	offsetof(struct hud_globals_definition, messaging.single_player_font.index) == 0x54 ? 1 : -1];

#ifndef HALO_64BIT
typedef char main_globals_size_assert[
	sizeof(struct _main_globals) == 0x620 ? 1 : -1];
#endif
typedef char main_globals_frame_start_milliseconds_offset_assert[
	offsetof(struct _main_globals, frame_start_milliseconds) == 0x00 ? 1 : -1];
typedef char main_globals_rasterizer_target_index_offset_assert[
	offsetof(struct _main_globals, rasterizer_target_index) == 0x08 ? 1 : -1];
typedef char main_globals_rasterizer_initial_index_offset_assert[
	offsetof(struct _main_globals, rasterizer_initial_index) == 0x10 ? 1 : -1];
typedef char main_globals_rasterizer_throttle_start_index_offset_assert[
	offsetof(struct _main_globals, rasterizer_throttle_start_index) == 0x18 ? 1 : -1];
typedef char main_globals_rasterizer_throttle_end_index_offset_assert[
	offsetof(struct _main_globals, rasterizer_throttle_end_index) == 0x20 ? 1 : -1];
typedef char main_globals_seconds_elapsed_offset_assert[
	offsetof(struct _main_globals, seconds_elapsed) == 0x28 ? 1 : -1];
typedef char main_globals_connection_offset_assert[
	offsetof(struct _main_globals, connection) == 0x2C ? 1 : -1];
typedef char main_globals_movie_offset_assert[
	offsetof(struct _main_globals, movie) == 0x30 ? 1 : -1];
#ifndef HALO_64BIT
typedef char main_globals_defer_map_change_offset_assert[
	offsetof(struct _main_globals, defer_map_change) == 0x45 ? 1 : -1];
typedef char main_globals_reset_map_offset_assert[
	offsetof(struct _main_globals, reset_map) == 0x44 ? 1 : -1];
typedef char main_globals_revert_map_offset_assert[
	offsetof(struct _main_globals, revert_map) == 0x46 ? 1 : -1];
typedef char main_globals_skip_cinematic_offset_assert[
	offsetof(struct _main_globals, skip_cinematic) == 0x47 ? 1 : -1];
typedef char main_globals_saving_map_offset_assert[
	offsetof(struct _main_globals, saving_map) == 0x48 ? 1 : -1];
typedef char main_globals_save_map_safely_offset_assert[
	offsetof(struct _main_globals, save_map_safely) == 0x49 ? 1 : -1];
typedef char main_globals_won_map_offset_assert[
	offsetof(struct _main_globals, won_map) == 0x5A ? 1 : -1];
typedef char main_globals_halt_time_scale_offset_assert[
	offsetof(struct _main_globals, halt_time_scale) == 0x66 ? 1 : -1];
typedef char main_globals_respawn_timer_offset_assert[
	offsetof(struct _main_globals, respawn_timer) == 0x6E ? 1 : -1];
typedef char main_globals_loss_timer_offset_assert[
	offsetof(struct _main_globals, loss_timer) == 0x6C ? 1 : -1];
typedef char main_globals_allow_persistent_storage_offset_assert[
	offsetof(struct _main_globals, allow_persistent_storage) == 0x74 ? 1 : -1];
typedef char main_globals_soloplayer_map_name_offset_assert[
	offsetof(struct _main_globals, soloplayer_map_name) == 0x75 ? 1 : -1];
typedef char main_globals_multiplayer_map_name_offset_assert[
	offsetof(struct _main_globals, multiplayer_map_name) == 0x175 ? 1 : -1];
typedef char main_globals_core_name_offset_assert[
	offsetof(struct _main_globals, core_name) == 0x375 ? 1 : -1];
typedef char main_globals_vblank_interval_current_offset_assert[
	offsetof(struct _main_globals, vblank_interval_current) == 0x3B6 ? 1 : -1];
typedef char main_globals_vblank_interval_requested_offset_assert[
	offsetof(struct _main_globals, vblank_interval_requested) == 0x3B8 ? 1 : -1];
typedef char main_globals_vblank_interval_held_offset_assert[
	offsetof(struct _main_globals, vblank_interval_held) == 0x3BA ? 1 : -1];
typedef char main_globals_vblank_failure_counts_offset_assert[
	offsetof(struct _main_globals, vblank_failure_counts) == 0x3BC ? 1 : -1];
typedef char main_globals_vblank_last_failure_indices_offset_assert[
	offsetof(struct _main_globals, vblank_last_failure_indices) == 0x3C8 ? 1 : -1];
typedef char main_globals_d3d_flip_count_offset_assert[
	offsetof(struct _main_globals, d3d_flip_count) == 0x3F8 ? 1 : -1];
typedef char main_globals_vblank_flip_delta_index_offset_assert[
	offsetof(struct _main_globals, vblank_flip_delta_index) == 0x3FC ? 1 : -1];
typedef char main_globals_vblank_flip_deltas_offset_assert[
	offsetof(struct _main_globals, vblank_flip_deltas) == 0x3FE ? 1 : -1];
typedef char main_globals_vblank_debug_string_offset_assert[
	offsetof(struct _main_globals, vblank_debug_string) == 0x41C ? 1 : -1];

#endif
struct game_options
{
	unsigned long flags;
	short code_version;
	short difficulty;
	unsigned long random_seed;
	char map_name[256];
};

typedef char game_options_size_assert[
	sizeof(struct game_options) == 0x10C ? 1 : -1];

/* port: packed (retail's layout, 0x38B bytes) on the original Xbox only.
Packed, the structure and its global had no alignment, and the windows'
cameras' floats sat at odd addresses: PowerPC takes an exception on a
misaligned float store (the Wii U's main menu with two local players). The
other builds give it its natural alignment; the fields are where they were,
only the end is padded. */
#ifdef HALO_XBOX_CONSOLE
#pragma pack(push, 1)
#endif
struct _screenshot_and_framerate_globals
{
	short count;
	byte reserved002[6];
	struct render_window windows[MAXIMUM_WINDOWS + 1];
	real framerate_samples[8];
	word framerate_flags;
	char framerate_sample_index;
	boolean framerate_active;
	char framerate_counter;
	boolean framerate_reset;
	boolean halt_recursion_lock;
};
#ifdef HALO_XBOX_CONSOLE
#pragma pack(pop)

typedef char screenshot_and_framerate_globals_size_assert[
	sizeof(struct _screenshot_and_framerate_globals) == 0x38B ? 1 : -1];
#else
typedef char screenshot_and_framerate_globals_windows_offset_assert[
	offsetof(struct _screenshot_and_framerate_globals, windows) == 8 ? 1 : -1];
typedef char screenshot_and_framerate_globals_framerate_samples_offset_assert[
	offsetof(struct _screenshot_and_framerate_globals, framerate_samples) ==
		8 + sizeof(struct render_window) * (MAXIMUM_WINDOWS + 1) ? 1 : -1];
#endif

#ifndef HALO_XBOX_CONSOLE
void network_test_update(boolean main_menu_loaded, real seconds);
void audio_probe_update(unsigned char main_menu_loaded, float seconds);
void team_change_update(void);
void shadowrun_network_register(void);
void shadowrun_network_frame(void);
#endif
#if HALO_MPBOTS
/* port/linux/game/mpbots_lobby.c */
void mpbots_lobby_update(void);
#endif
#ifdef HALO_GAME_BROWSER
void host_rules_update(void);
void party_teams_update(void);
void map_share_update(void);
#ifdef HALO_HOST_MAP_DOWNLOADS
void browser_screen_host_download_update(void);
#endif
#endif
#ifdef HALO_PORT_CHAT
void chat_update(void);
#endif
#ifdef HALO_CUSTOM_EDITION
void ce_resources_update(void);
#endif
#ifdef HALO_PORT_VOICE
void voice_game_update(void);
#endif

/* ---------- prototypes */

static long sort_desired_local_player_controllers(
	short const *a,
	short const *b);
static void main_setup_connection(
	void);
static void main_initialize_time(
	void);
static void main_skip_private(
	void);
static void main_update_time(
	void);
static void main_frame_rate_debug(
	void);

static void main_new_map(
	struct game_options *options);
static void main_game_render(
	double time_delta_since_tick_sec);

/* ---------- globals */

short global_difficulty_level = 1;
short player_spawn_count = 1;
boolean global_frame_rate_throttle = TRUE;
short global_screenshot_size = 1;

static char const *scenario_paths[10] =
{
	"levels\\a10\\a10",
	"levels\\a30\\a30",
	"levels\\a50\\a50",
	"levels\\b30\\b30",
	"levels\\b40\\b40",
	"levels\\c10\\c10",
	"levels\\c20\\c20",
	"levels\\c40\\c40",
	"levels\\d20\\d20",
	"levels\\d40\\d40"
};

static struct _main_globals main_globals = { 0 };
/* Keep the original globals layout; these clocks belong to pending requests. */
static long main_loss_last_tick;
static long main_respawn_last_tick;
static long main_save_last_tick;
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
/* port: a test build's trace of a checkpoint's wait, into the log
(--console-checkpoint-trace, warthog-xbox #84): when it starts, each change
in which safety check stops it (game_safe_to_save), and how it ends, with
the ticks waited and the checks that said no */
static struct
{
	boolean waiting;
	long ticks;
	long checks;
	long unsafe_checks;
	long lines;
	char const *check;
} main_save_trace;

static void main_save_trace_check(
	boolean safe)
{
	char const *check = safe ? NULL : game_save_unsafe_check;

	if (!main_save_trace.waiting)
	{
		csmemset(&main_save_trace, 0, sizeof(main_save_trace));
		main_save_trace.waiting = TRUE;
		error(_error_silent, "checkpoint: waiting for a safe moment (tick %ld)", (long)game_time_get());
	}
	main_save_trace.checks++;
	if (!safe)
		main_save_trace.unsafe_checks++;
	/* (a few lines a checkpoint: a check that keeps changing is counted) */
	if (check != main_save_trace.check && main_save_trace.lines < 16)
	{
		main_save_trace.lines++;
		if (check)
			error(_error_silent, "checkpoint: not safe: %s (%ld ticks in)", check, main_save_trace.ticks);
		else
			error(_error_silent, "checkpoint: safe again after %s (%ld ticks in)", main_save_trace.check,
				main_save_trace.ticks);
	}
	main_save_trace.check = check;
}

static void main_save_trace_end(
	char const *how)
{
	if (main_save_trace.waiting)
	{
		error(_error_silent, "checkpoint: %s after %ld ticks (%ld of %ld checks not safe%s%s)", how,
			main_save_trace.ticks, main_save_trace.unsafe_checks, main_save_trace.checks,
			main_save_trace.check ? ", the last: " : "", main_save_trace.check ? main_save_trace.check : "");
	}
	main_save_trace.waiting = FALSE;
}
#endif
boolean debug_force_frame_rate_update = FALSE;
boolean debug_no_drawing = FALSE;
boolean debug_game_save = FALSE;
boolean debug_frame_rate = FALSE;
boolean display_framerate = FALSE;
/* port: the frame rate counter's second line, the GPU memory the renderer
reports (bgfx: port/linux/src/d3d8_bgfx.inl); empty where it reports none */
char main_framerate_memory[32];
boolean display_vblank_deltas = FALSE;
boolean display_precache_progress = FALSE;
/* (packed, so placed anywhere: the render windows in it are read with the instructions that need
a 4-byte aligned address, which a 32-bit ARM kernel without an alignment trap does not forgive) */
#ifdef HALO_ANDROID32
__attribute__((aligned(4)))
#endif
struct _screenshot_and_framerate_globals global_screenshot_count = { 0 };
boolean debug_render_freeze;

/* ---------- public code */

real main_get_seconds_elapsed(
	void)
{
	return main_globals.seconds_elapsed;
}

boolean gamepad_button_is_down(
	short button_index)
{
	short gamepad_index;
	boolean result = FALSE;

	match_assert("c:\\halo\\SOURCE\\main\\main.c", 245,
		button_index>=0 && button_index<NUMBER_OF_GAMEPAD_BUTTONS);
	gamepad_index = 0;

	do
	{
		if (input_has_gamepad(gamepad_index))
			break;

		gamepad_index++;
	}
	while (gamepad_index < MAXIMUM_GAMEPADS);

	if (gamepad_index < MAXIMUM_GAMEPADS)
	{
		struct gamepad_state const *gamepad = input_get_gamepad_state(gamepad_index);

		result = gamepad->buttons[button_index] > 0;
	}

	return result;
}

static void create_local_players(
	void)
{
	short used_controllers[MAXIMUM_GAMEPADS];
	short default_controllers[MAXIMUM_GAMEPADS];
	short desired_controllers[MAXIMUM_GAMEPADS];
	long i;
	long j;
	long player;
	short gamepad_index;

	if (main_globals.main_menu_scenario_loaded)
	{
		player = player_new(0, NONE, 0, NULL);
		local_player_set_player_index(
			0,
			player);
	}
	else
	{
		csmemset(used_controllers, NONE, sizeof(used_controllers));
		csmemset(desired_controllers, NONE, sizeof(desired_controllers));
		default_controllers[0] = 0;
		default_controllers[1] = 1;
		default_controllers[2] = 2;
		default_controllers[3] = 3;

		match_assert(
			"c:\\halo\\SOURCE\\main\\main.c",
			741,
			game_connection() == _game_connection_local);
		for (i = 0; i < player_spawn_count; i++)
		{
			gamepad_index =
				player_ui_get_single_player_local_player_controller(i);
			desired_controllers[i] = gamepad_index;
			if (desired_controllers[i] == NONE)
				desired_controllers[i] = default_controllers[i];
			match_assert(
				"c:\\halo\\SOURCE\\main\\main.c",
				755,
				(desired_controllers[i]>=0) && (desired_controllers[i]<MAXIMUM_GAMEPADS));

			if (used_controllers[desired_controllers[i]] != NONE)
			{
				for (j = 0; j < MAXIMUM_GAMEPADS; j++)
				{
					if (used_controllers[j] == NONE)
					{
						desired_controllers[i] = (short)j;
						used_controllers[(short)j] = (short)j;
						break;
					}
				}
				match_assert(
					"c:\\halo\\SOURCE\\main\\main.c",
					768,
					j<MAXIMUM_GAMEPADS);
			}
			else
			{
				used_controllers[desired_controllers[i]] = desired_controllers[i];
			}
		}

		qsort(
			desired_controllers,
			MAXIMUM_GAMEPADS,
			sizeof(*desired_controllers),
			(int (__cdecl *)(void const *, void const *))sort_desired_local_player_controllers);
		for (i = 0; i < player_spawn_count; i++)
		{
			gamepad_index = desired_controllers[i];
			match_assert(
				"c:\\halo\\SOURCE\\main\\main.c",
				784,
				(gamepad_index>=0) && (gamepad_index<MAXIMUM_GAMEPADS));
			player = player_new(0, NONE, gamepad_index, NULL);
			local_player_set_player_index(
				gamepad_index,
				player);
		}
	}

	return;
}

void game_connection_set(
	short connection)
{
	main_globals.connection = connection;
	return;
}

short game_connection(
	void)
{
	return main_globals.connection;
}

void main_disallow_persistent_storage(
	void)
{
	main_globals.allow_persistent_storage = FALSE;
	return;
}

void main_defer_map_map_change(
	void)
{
	main_globals.defer_map_change = FALSE;
	return;
}

char *main_get_map_name(
	void)
{
	return main_globals.soloplayer_map_name;
}

char *main_get_multiplayer_map_name(
	void)
{
	return main_globals.multiplayer_map_name;
}

short main_get_difficulty(
	void)
{
	return global_difficulty_level;
}

boolean main_saving_map(
	void)
{
	/* port: a save held by a skippable cutscene (main_save_map_private)
	isn't one the scripts wait on: one that waits on game_saving before its
	cinematic_skip_stop would wait forever */
	return main_globals.saving_map && !cinematic_port_skip_holds_saves();
}

void main_save_cancel(
	void)
{
	main_globals.saving_map = FALSE;
	return;
}

void main_won_map(
	void)
{
	main_globals.saving_map = FALSE;
	main_globals.won_map = TRUE;
	return;
}

void main_lost_map(
	void)
{
	if (!main_globals.lost_map)
	{
		main_globals.loss_timer = 0;
		main_loss_last_tick = game_time_get();
	}
	main_globals.saving_map = FALSE;
	main_globals.lost_map = TRUE;
	return;
}

void main_stop_time(
	void)
{
	main_globals.halt_time_scale = FALSE;
	main_globals.restart_time = FALSE;
	return;
}

void main_start_time(
	void)
{
	main_globals.restart_time = TRUE;
	return;
}

void main_reset_map(
	void)
{
	main_globals.switch_to_structure_bsp_index = NONE;
	main_globals.saving_map = FALSE;
	main_globals.reset_map = TRUE;
	main_globals.lost_map = FALSE;
	return;
}

void main_revert_map(
	void)
{
	main_globals.switch_to_structure_bsp_index = NONE;
	main_globals.saving_map = FALSE;
	main_globals.revert_map = TRUE;
	main_globals.lost_map = FALSE;
	return;
}

/* port: the network co-op host's RESTART LEVEL (the pause menu), done from
the main loop rather than from the menu's event (main_coop_restart_private) */
static boolean main_coop_restart_requested;

void main_coop_restart_level(
	void)
{
	main_coop_restart_requested = TRUE;
}

void main_skip_cinematic(
	void)
{
	main_globals.switch_to_structure_bsp_index = NONE;
	main_globals.saving_map = FALSE;
	main_globals.skip_cinematic = TRUE;
	return;
}

void main_save_map_nonsafe(
	void)
{
	main_globals.saving_map = TRUE;
	main_globals.save_map_safely = FALSE;
	return;
}

void main_respawn(
	boolean in_multiplayer)
{
	if (!main_globals.respawn)
	{
		main_globals.respawn_timer = 0;
		main_respawn_last_tick = game_time_get();
	}
	main_globals.respawn = TRUE;
	if (in_multiplayer)
		main_globals.respawn_timer = 92;
	return;
}

void main_save_core(
	void)
{
	main_globals.save_core = TRUE;
	csstrcpy(main_globals.core_name, "core.bin");
	return;
}

void main_save_core_name(
	char const *core_name)
{
	match_vwarn("c:\\halo\\SOURCE\\main\\main.c", 0x3a5, csstrlen(core_name) < 64, "warning, core file name will be truncated to 63 characters");
	csstrncpy(main_globals.core_name, core_name, 63);
	main_globals.save_core = TRUE;
	return;
}

void main_load_core(
	void)
{
	main_globals.load_core = TRUE;
	csstrcpy(main_globals.core_name, "core.bin");
	return;
}

void main_load_core_at_startup(
	void)
{
	main_globals.load_core_at_startup = TRUE;
	csstrcpy(main_globals.core_name, "core.bin");
	return;
}

void main_load_core_name(
	char const *core_name)
{
	match_vwarn("c:\\halo\\SOURCE\\main\\main.c", 0x3c9, csstrlen(core_name) < 64, "warning, core file name will be truncated to 63 characters");
	csstrncpy(main_globals.core_name, core_name, 63);
	main_globals.load_core = TRUE;
	return;
}

void main_load_core_name_at_startup(
	char const *core_name)
{
	match_vwarn("c:\\halo\\SOURCE\\main\\main.c", 0x3d7, csstrlen(core_name) < 64, "warning, core file name will be truncated to 63 characters");
	csstrncpy(main_globals.core_name, core_name, 63);
	main_globals.load_core_at_startup = TRUE;
	return;
}

void main_switch_structure_bsp(
	short structure_bsp_index)
{
	struct scenario *scenario = global_scenario_get();
	if (structure_bsp_index < 0 || structure_bsp_index >= scenario->structure_bsp_references.count)
	{
		console_warning("tried to switch to invalid structure-bsp %d", structure_bsp_index);
		return;
	}
	if (structure_bsp_index == global_structure_bsp_index)
	{
		console_warning("tried to switch to current structure-bsp %d", structure_bsp_index);
		return;
	}
	main_globals.switch_to_structure_bsp_index = structure_bsp_index;
	hud_load(TRUE);
	return;
}

void main_goto_main_menu(
	void)
{
	main_globals.switch_to_structure_bsp_index = NONE;
	main_globals.saving_map = FALSE;
	main_globals.want_to_be_at_main_menu = TRUE;
	return;
}

static void main_queue_map_private(
	void)
{
	real progress;
	if (cache_files_precache_in_progress() && cache_files_precache_map_status(&progress) == 1)
		cache_files_precache_map_end();
	if (!cache_files_precache_in_progress())
	{
		cache_files_precache_map_begin(main_globals.queued_map_name, FALSE);
		main_globals.queue_map = FALSE;
	}
	return;
}

void main_menu_precache_resources(
	void)
{
	struct scenario *scenario = global_scenario_get();
	if (scenario)
	{
		match_assert("c:\\halo\\SOURCE\\main\\main.c", 0x46d, scenario->type==_scenario_type_main_menu);
		predicted_resources_precache(&scenario->predicted_ui_resources);
	}
	return;
}

void main_menu_unload(
	void)
{
	ui_stop_main_menu_music();
	main_menu_active(FALSE);
	main_globals.main_menu_scenario_loaded = FALSE;
	return;
}

void main_menu_load(
	void)
{
	if (!main_globals.main_menu_scenario_loaded)
		main_load_ui_scenario(FALSE);
	main_screen_shell_load();
	main_menu_precache_resources();
	update_server_delete();
	update_server_new();
	update_server_start();
	game_time_dispose_from_old_map();
	game_time_initialize_for_new_map();
	game_time_start();
	hs_runtime_dispose_from_old_map();
	hs_runtime_initialize_for_new_map();
	main_globals.want_to_be_at_main_menu = FALSE;

	return;
}

static void screenshot_record(
	struct bitmap_data *screen,
	struct file_reference *file)
{
	char const *error_message = tiff_export(file, screen);

	if (error_message)
		error(_error_silent, error_message);
	return;
}

/* port_config.c's */
double config_real(const char *name);
unsigned long config_changes(void);

/* port: display.field_of_view, the first-person view's width in degrees
(the Xbox's 70, 50 to 120), as the scale of the tangent of the camera's half
angle. A zoomed view is drawn at the Xbox's own width
(local_view_zoom_weight). Only what is drawn changes; the observer, aim and
the game's state keep the original angles. */
static real first_person_field_of_view_scale(
	void)
{
	static unsigned long read_at = (unsigned long)-1;
	static real scale = 1.0f;

	if (read_at != config_changes())
	{
		real degrees = (real)config_real("display.field_of_view");

		read_at = config_changes();
		/* (a build without the setting, a console's, reads 0: the original 70) */
		if (!valid_real(degrees) || degrees <= 0.0f || degrees == 70.0f)
			scale = 1.0f;
		else
		{
			degrees = PIN(degrees, 50.0f, 120.0f);
			scale = tangent(DEGREES_TO_RADIANS(degrees) * 0.5f) / tangent(DEGREES_TO_RADIANS(70.0f) * 0.5f);
		}
	}

	return scale;
}

/* port: display.vehicle_field_of_view, the view's width in degrees in a
vehicle's seat, driver, gunner or passenger, first or third person, as the
tangent scale first_person_field_of_view_scale gives: 50 to 120; 0 (the
default) as before, a first-person seat at display.field_of_view and a
third-person one at the game's own. On foot the third-person views (death,
the neutral one) keep the game's, as before. */
static real vehicle_field_of_view_scale(
	short perspective)
{
	static unsigned long read_at = (unsigned long)-1;
	static real scale = 0.f;

	if (read_at != config_changes())
	{
		real degrees = (real)config_real("display.vehicle_field_of_view");

		read_at = config_changes();
		if (!valid_real(degrees) || degrees <= 0.0f)
			scale = 0.f;
		else
		{
			degrees = PIN(degrees, 50.0f, 120.0f);
			scale = tangent(DEGREES_TO_RADIANS(degrees) * 0.5f) / tangent(DEGREES_TO_RADIANS(70.0f) * 0.5f);
		}
	}

	if (scale > 0.f)
		return scale;
	return perspective == _director_perspective_first_person ? first_person_field_of_view_scale() : 1.f;
}

/* port: whether the local player's unit sits in a vehicle's seat */
static boolean local_player_seated(
	short local_player_index)
{
	long player_index = local_player_get_player_index(local_player_index);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct unit_datum *unit = player && player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;

	return unit && unit->object.parent_object_index != NONE && unit->unit.parent_seat_index != NONE;
}

/* port: the view's tangent scale for each local player this frame
(local_view_field_of_view_update): what set_window_camera_values widens
the view by and the reticle is sized by, so both are the same frame's */
static real local_view_scales[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] = { 1.f, 1.f, 1.f, 1.f };
/* how much of the widening each keeps this frame (local_view_zoom_weight) */
static real local_view_zoom_weights[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] = { 1.f, 1.f, 1.f, 1.f };
/* how far each is into a vehicle's view, 0 on foot to 1 seated, and when */
static real local_view_vehicle_weights[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
static unsigned long local_view_times[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

/* the time getting in or out eases the view between the two widths over */
#define VEHICLE_VIEW_EASE_MILLISECONDS 500

#ifdef HALO_XBOX_CONSOLE
/* the original Xbox: the share of the widening each view keeps as a zoom
eases it (local_view_zoom_ease), and the time a whole zoom in or out takes.
At 30 frames a second the game's own zoom angle gets there in a frame or
two, so without it a wide view snaps to the Xbox's width (#2129); the PC's
frames between ticks smooth it on their own */
static real local_view_zoom_eased[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] = { 1.f, 1.f, 1.f, 1.f };
#define ZOOM_VIEW_EASE_MILLISECONDS 200

/* the zoom weight (local_view_zoom_weight) eased toward its value over
ZOOM_VIEW_EASE_MILLISECONDS, by the frame's time; any other view puts it
at the unit's own width at once */
static real local_view_zoom_ease(
	short local_player_index,
	real weight,
	unsigned long milliseconds)
{
	real most = (real)milliseconds / (real)ZOOM_VIEW_EASE_MILLISECONDS;
	real eased = local_view_zoom_eased[local_player_index];

	most = PIN(most, 0.f, 1.f);
	eased = weight > eased ? MIN(weight, eased + most) : MAX(weight, eased - most);
	return local_view_zoom_eased[local_player_index] = eased;
}
#endif

/* port: how much of display.field_of_view's widening a first-person view
on foot keeps at the observer's field of view: all of it at the unit's own
width, none at the weapon's first zoom level or closer, and in between while
the zoom eases in or out. A zoomed view is drawn at the Xbox's width: the
scope's mask, its reticle and its ticks are drawn at the Xbox's size, and
the world inside them has to be too, or the reticle no longer covers what
it did and its marks don't line up with the target (#1666). In a seat, or
without a weapon that zooms, all of it, as before. */
static real local_view_zoom_weight(
	short local_player_index,
	real field_of_view)
{
	long unit_index = player_control_get_unit_index(local_player_index);
	struct unit_datum *unit;
	long weapon_index;
	real unit_field_of_view;
	real zoomed;

	if (unit_index == NONE || local_player_seated(local_player_index))
		return 1.f;
	unit = unit_get(unit_index);
	weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
	if (weapon_index == NONE)
		return 1.f;
	/* (a zoom level's view is the unit's angle over its magnification:
	weapon_get_field_of_view) */
	zoomed = 1.f / weapon_get_zoom_magnification(weapon_index, 0);
	unit_field_of_view = unit_definition_get(unit->definition_index)->unit.camera_field_of_view;
	if (!(zoomed < 1.f) || !(unit_field_of_view > 0.f) || !valid_real(field_of_view))
		return 1.f;
	return PIN((field_of_view / unit_field_of_view - zoomed) / (1.f - zoomed), 0.f, 1.f);
}

/* port: the local player's view scale, once a frame: in first person
display.field_of_view's; in a vehicle's seat display.vehicle_field_of_view's,
eased between the two over half a second (smoothstep) as the unit gets in
or out, turning back from where it is if that reverses; the game's own
in any other view (a scripted camera, death), which also ends an ease, so
a respawn starts at the view on foot at once */
static real local_view_field_of_view_update(
	short local_player_index,
	real field_of_view)
{
	short perspective;
	unsigned long now = system_milliseconds();
	real step, weight, on_foot;
#ifdef HALO_XBOX_CONSOLE
	unsigned long elapsed;
	boolean zoom_eased;
#endif

	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return 1.f;
	perspective = director_get_perspective(local_player_index);
	step = (real)(now - local_view_times[local_player_index]) / (real)VEHICLE_VIEW_EASE_MILLISECONDS;
#ifdef HALO_XBOX_CONSOLE
	elapsed = now - local_view_times[local_player_index];
	/* (the zoom's ease starts again from the unit's own width wherever the
	view isn't first person on foot or seated: set below where it is) */
	zoom_eased = FALSE;
#endif
	local_view_times[local_player_index] = now;
	if (perspective != _director_perspective_first_person && perspective != _director_perspective_third_person)
	{
		local_view_vehicle_weights[local_player_index] = 0.f;
#ifdef HALO_XBOX_CONSOLE
		local_view_zoom_eased[local_player_index] = 1.f;
#endif
		return local_view_scales[local_player_index] = 1.f;
	}
	if (!local_player_seated(local_player_index))
	{
		if (perspective != _director_perspective_first_person)
		{
			/* (third person on foot: death's view) */
			local_view_vehicle_weights[local_player_index] = 0.f;
#ifdef HALO_XBOX_CONSOLE
			local_view_zoom_eased[local_player_index] = 1.f;
#endif
			return local_view_scales[local_player_index] = 1.f;
		}
		step = -step;
	}
	weight = PIN(local_view_vehicle_weights[local_player_index] + PIN(step, -1.f, 1.f), 0.f, 1.f);
	local_view_vehicle_weights[local_player_index] = weight;
	weight = weight * weight * (3.f - 2.f * weight);
	/* (the view on foot that a vehicle's eases from: first person's; a seat
	that the game shows in third person starts at the game's own) */
	on_foot = perspective == _director_perspective_first_person ? first_person_field_of_view_scale() : 1.f;
	local_view_scales[local_player_index] = on_foot + (vehicle_field_of_view_scale(perspective) - on_foot) * weight;
	/* (zoomed: the Xbox's width; at the Xbox's 70 nothing to take back) */
	local_view_zoom_weights[local_player_index] = 1.f;
	if (local_view_scales[local_player_index] != 1.f && perspective == _director_perspective_first_person)
	{
		weight = local_view_zoom_weight(local_player_index, field_of_view);
#ifdef HALO_XBOX_CONSOLE
		weight = local_view_zoom_ease(local_player_index, weight, elapsed);
		zoom_eased = TRUE;
#endif
		local_view_zoom_weights[local_player_index] = weight;
		local_view_scales[local_player_index] = 1.f + (local_view_scales[local_player_index] - 1.f) * weight;
	}
#ifdef HALO_XBOX_CONSOLE
	if (!zoom_eased)
		local_view_zoom_eased[local_player_index] = 1.f;
#endif

	return local_view_scales[local_player_index];
}

/* port: display.viewmodel_field_of_view, the first-person weapon's and
arms' own view width in degrees across a 4:3 picture (0, the default: the
view's, display.field_of_view; else 50 to 120), as what the first-person
weapon's projection is scaled by: the weapon is drawn as at that width
whatever the view's, so a wide view does not stretch it. Zoom still applies
to it as before. Only what is drawn changes. */
real first_person_weapon_projection_scale(
	void)
{
	static unsigned long read_at = (unsigned long)-1;
	static real weapon_scale = 0.0f;

	if (read_at != config_changes())
	{
		real degrees = (real)config_real("display.viewmodel_field_of_view");

		read_at = config_changes();
		if (!valid_real(degrees) || degrees <= 0.0f)
			weapon_scale = 0.0f;
		else
		{
			degrees = PIN(degrees, 50.0f, 120.0f);
			weapon_scale = tangent(DEGREES_TO_RADIANS(degrees) * 0.5f) / tangent(DEGREES_TO_RADIANS(70.0f) * 0.5f);
		}
	}

	if (weapon_scale > 0.0f)
	{
		real view_scale = first_person_field_of_view_scale();

		/* (the world's frustum it is drawn in is narrowed back as far
		while a zoom eases out: local_view_zoom_weight) */
		if (render.local_player_index >= 0 && render.local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
			view_scale = 1.0f + (view_scale - 1.0f) * local_view_zoom_weights[render.local_player_index];
		return view_scale / weapon_scale;
	}
	return 1.0f;
}

/* port: display.crosshair_position (#508), how far down (in the window's
units, a HUD pixel) a local player's aim point is drawn, and the crosshair
with it, from the middle of its window, where the Xbox draws both ("retail",
0). "lowered" puts them a tenth of the view's height below its middle, as
later Halo games do. (A split screen view's window is put in the view's
middle by display.hud_safe_zone: compute_window_bounds. "centered", which
did that here, is retired: port_config.c's config_retire_centered_crosshair.) The view itself moves (render_player_frame moves
its frustum's bounds, as a tiled screenshot's are), so the aim stays under
the crosshair: what is seen and where shots go are the same, only framed
higher or lower. Not while zoomed (the scope's picture is drawn in the
middle), nor in a cutscene or a view without the player's aim. 0 on the
original Xbox */
real first_person_aim_offset(
	short local_player_index,
	rectangle2d const *viewport_bounds,
	rectangle2d const *window_bounds)
{
#ifndef HALO_XBOX_CONSOLE
	extern int config_text(const char *name, char *text, size_t size);
	static unsigned long read_at = (unsigned long)-1;
	static short position = 0;
	short perspective;
	real viewport_middle;
	real window_middle;

	if (read_at != config_changes())
	{
		char text[32];

		read_at = config_changes();
		position = 0;
		if (config_text("display.crosshair_position", text, sizeof(text)))
		{
			if (!strcmp(text, "lowered"))
				position = 2;
		}
	}
	if (!position ||
		local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ||
		cinematic_in_progress() ||
		player_control_get_zoom_level(local_player_index) != NONE)
	{
		return 0.0f;
	}
	perspective = director_get_perspective(local_player_index);
	if (perspective != _director_perspective_first_person && perspective != _director_perspective_third_person)
		return 0.0f;

	viewport_middle = (viewport_bounds->y0 + viewport_bounds->y1) * 0.5f;
	window_middle = (window_bounds->y0 + window_bounds->y1) * 0.5f;
	if (position == 2)
		viewport_middle += (viewport_bounds->y1 - viewport_bounds->y0) * 0.1f;
	return (real)fast_ftol(viewport_middle - window_middle);
#else
	(void)local_player_index;
	(void)viewport_bounds;
	(void)window_bounds;
	return 0.0f;
#endif
}

/* port: display.reticle_scales_with_fov, what the reticle's size (and its
items' offsets from the middle) is scaled by in the local player's
first-person view: the inverse of the field of view's tangent scale, as the
world's image is (the screen's aspect and the zoom scale both alike), so the
reticle still covers the weapon's spread. 1 at 70, the Xbox's, in any other
view, or with the setting off. Times display.reticle_scale, the size the
player picked (1 the Xbox's), in first person. */
real first_person_reticle_scale(
	short local_player_index)
{
	extern int config_boolean(char const *name);
	extern double config_real(char const *name);
	static unsigned long read_at = (unsigned long)-1;
	static boolean enabled = FALSE;
	static real size = 1.0f;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("display.reticle_scales_with_fov") != 0;
#ifndef HALO_XBOX_CONSOLE
		/* (the Xbox's config.toml has no such key: 1 there, as retail) */
		size = PIN((real)config_real("display.reticle_scale"), 0.5f, 2.0f);
#endif
	}
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ||
		director_get_perspective(local_player_index) != _director_perspective_first_person)
	{
		return 1.0f;
	}
	if (!enabled)
		return size;

	/* (this frame's view's: local_view_field_of_view_update) */
	return size / local_view_scales[local_player_index];
}

/* port: TRUE when display.field_of_view has the first-person view at
other than the stock 70 degrees (the screen fog's canopy redraw,
rasterizer_xbox_environment_fog.c) */
boolean first_person_field_of_view_widened(
	short local_player_index)
{
	return local_player_index >= 0 && local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
		director_get_perspective(local_player_index) == _director_perspective_first_person &&
		local_view_scales[local_player_index] != 1.0f;
}

/* port: display.far_clip_distance, how far the world is drawn (1024 as on
the Xbox, to 10000). It is a floor under the camera's far clip, applied each
frame: the map's own value, a script or init.txt can raise the clip beyond it
but not lower it below it, and it holds across map loads and joins. Render
only; the game's state never reads it. The near clip stays as it was, and the
fog (which can end the view sooner) still applies after this. */
static real far_clip_distance_floor(
	void)
{
	static unsigned long read_at = (unsigned long)-1;
	static real distance = 1024.0f;
#ifdef HALO_CUSTOM_EDITION
	/* port: display.custom_edition_far_clip: a Custom Edition or HaloMD
	map drawn to Chimera's far clip, 1026 * 1.34^5 / 1.97 (about 2250),
	which it gives every map (Chimera's fix/extend_limits.cpp, SnowyMouse;
	GPL-3.0). On by default; off keeps Halo PC's 1024. The Xbox's maps
	keep theirs */
	static real const chimera_far_clip_distance = 1026.0f * 1.34f * 1.34f * 1.34f * 1.34f * 1.34f / 1.97f;
	static boolean custom_edition_far_clip = TRUE;
	static boolean logged = FALSE;
	extern int config_boolean(char const *name);
#endif

	if (read_at != config_changes())
	{
		real value = (real)config_real("display.far_clip_distance");

		read_at = config_changes();
		distance = valid_real(value) ? PIN(value, 1024.0f, 10000.0f) : 1024.0f;
#ifdef HALO_CUSTOM_EDITION
		custom_edition_far_clip = config_boolean("display.custom_edition_far_clip") != 0;
		logged = FALSE;
#endif
	}
#ifdef HALO_CUSTOM_EDITION
	if (custom_edition_far_clip && cache_file_tags_are_ce() && distance < chimera_far_clip_distance)
	{
		if (!logged)
		{
			logged = TRUE;
			error(_error_silent, "Custom Edition map: drawn to %.2f world units (display.custom_edition_far_clip)",
				chimera_far_clip_distance);
		}
		return chimera_far_clip_distance;
	}
#endif

	return distance;
}

#ifndef HALO_XBOX_CONSOLE
/* port: display.shadow_filtering, the object shadows' blur (the
rasterizer_shadows_convolution console global, on as on the Xbox): set to
the setting when it changes, so the console global still overrides it
until the setting itself changes again. The original Xbox keeps its own. */
static void shadow_filtering_apply(
	void)
{
	extern int config_boolean(char const *name);
	static unsigned long read_at = (unsigned long)-1;
	static int applied = -1;

	if (read_at != config_changes())
	{
		int value = config_boolean("display.shadow_filtering") != 0;

		read_at = config_changes();
		/* (only when the setting itself changes: a change of another
		leaves the console global as it was set) */
		if (value != applied)
		{
			applied = value;
			rasterizer_debug_options.shadow_convolution_enabled = (boolean)value;
		}
	}
}
#endif

void set_window_camera_values(
	struct render_window *window,
	struct observer_result const *observer)
{
#ifndef HALO_XBOX_CONSOLE
	shadow_filtering_apply();
#endif
	if (observer)
	{
		real field_of_view_tangent = render_camera_get_adjusted_field_of_view_tangent(observer->field_of_view);

		/* port: display.field_of_view, in first person, and
		display.vehicle_field_of_view in a vehicle's seat */
		if (window->local_player_index != NONE)
			field_of_view_tangent *= local_view_field_of_view_update(window->local_player_index, observer->field_of_view);
		window->rasterizer_camera.position = observer->position;
		window->rasterizer_camera.forward = observer->forward;
		window->rasterizer_camera.up = observer->up;
		window->rasterizer_camera.vertical_field_of_view =
			2.0f * arctangent(0.75f * field_of_view_tangent, 1.0f);

		if (window->local_player_index != NONE &&
			!console_is_active() &&
			!game_time_get_paused() &&
			director_get_perspective(window->local_player_index) !=
				_director_perspective_neutral)
		{
			real_matrix4x3 effect_matrix;
			real_matrix4x3 view_matrix;

			player_effect_get_camera_effect_matrix(
				window->local_player_index,
				&effect_matrix);
			matrix4x3_from_point_and_vectors(
				&view_matrix,
				&observer->position,
				&observer->forward,
				&observer->up);
			matrix4x3_multiply(&view_matrix, &effect_matrix, &view_matrix);
			matrix4x3_to_point_and_vectors(
				&view_matrix,
				&window->rasterizer_camera.position,
				&window->rasterizer_camera.forward,
				&window->rasterizer_camera.up);
		}
	}
	else
	{
		window->rasterizer_camera.position = *global_origin3d;
		window->rasterizer_camera.forward = *global_forward3d;
		window->rasterizer_camera.up = *global_up3d;
		window->rasterizer_camera.vertical_field_of_view =
			2.0f * arctangent(
				0.75f * render_camera_get_adjusted_field_of_view_tangent(
					DEGREES_TO_RADIANS(80.0f)),
				1.0f);
	}

	window->rasterizer_camera.mirrored = FALSE;
	window->rasterizer_camera.z_near = rasterizer_globals.near_clip_distance;
	window->rasterizer_camera.z_far = MAX(rasterizer_globals.far_clip_distance, far_clip_distance_floor());
	/* port: clip distances that are not numbers (the globals not read yet)
	are the Xbox game's */
	if (!(window->rasterizer_camera.z_near >= 0.0f) ||
		!(window->rasterizer_camera.z_far > window->rasterizer_camera.z_near) ||
		window->rasterizer_camera.z_far - window->rasterizer_camera.z_far != 0.0f)
	{
		window->rasterizer_camera.z_near = 0.0625f;
		window->rasterizer_camera.z_far = 1024.0f;
	}
	if (!debug_render_freeze)
		window->render_camera = window->rasterizer_camera;

	return;
}

void main_present_frame(
	void)
{
	struct file_reference reference;
	char path[512];

#ifdef HALO_CONSOLE_LOAD_TIMING
	map_load_timing_frame();
#endif
	render_frame_present(NULL, main_globals.movie);
	if (global_screenshot_count.count <= 0 && main_globals.movie)
	{
		_snprintf(
			path,
			NUMBEROF(path),
			"movie\\frame%06d.tga",
			main_globals.recording_frame_index++);
		file_reference_create_from_path(&reference, path, FALSE);
		screenshot_record(main_globals.movie, &reference);
	}

	return;
}

void main_menu_ensure_player_queues_exist(
	void)
{
	update_server_delete();
	update_server_new();
	update_server_start();
	return;
}

boolean main_menu_fade_active(
	void)
{
	return main_globals.map_change_load_timer != 0;
}

void main_menu_switch_to_single_player(
	void)
{
	main_globals.defer_map_change = TRUE;
	return;
}

void main_set_game_connection_to_film_playback(
	void)
{
	main_globals.playback_last_recording = TRUE;
	return;
}

short main_get_solo_level_from_name(
	char const *name)
{
	char lower_name[128] = { 0 };
	short level;

	/* port: Stubbs mode's levels, and only those (a pack's map's name has
	@stubbs: port/linux/game/stubbs_campaign.c) */
	if (stubbs_mode_active())
		return stubbs_campaign_level_from_name(name, NONE);
	if (mcc_level_name(name))
		return NONE;

	/* port: a Halo PC map (name@ce, @pc or @md) is never one of the
	campaign's levels, whatever its name holds (OpenCE's build-145 found
	this of its Custom Edition maps) */
	if (strchr(name, '@'))
		return NONE;
	csstrncpy(lower_name, name, NUMBEROF(lower_name) - 1);
	lower_name[NUMBEROF(lower_name) - 1] = 0;
	strlwr(lower_name);

	if (strstr(lower_name, "a10"))
		level = 0;
	else if (strstr(lower_name, "a30"))
		level = 1;
	else if (strstr(lower_name, "a50"))
		level = 2;
	else if (strstr(lower_name, "b30"))
		level = 3;
	else if (strstr(lower_name, "b40"))
		level = 4;
	else if (strstr(lower_name, "c10"))
		level = 5;
	else if (strstr(lower_name, "c20"))
		level = 6;
	else if (strstr(lower_name, "c40"))
		level = 7;
	else if (strstr(lower_name, "d20"))
		level = 8;
	else
		level = strstr(lower_name, "d40") ? 9 : NONE;

	return level;
}

short main_get_current_solo_level(
	void)
{
	return main_get_solo_level_from_name(main_globals.soloplayer_map_name);
}

/* port: whether the map being played is a campaign's, whose checkpoint
"save and quit" keeps in the profile: one of the campaign's levels, or an
OpenSauce map whose scenario is a solo one (an SPV3 mission), as Halo PC
keeps every solo map's checkpoint in the profile's savegame.bin. Other
Halo PC maps stay as they were; a multiplayer map played alone has none. */
boolean main_current_map_is_campaign(
	void)
{
	if (main_get_current_solo_level() != NONE)
		return TRUE;
#ifdef HALO_CUSTOM_EDITION
	{
		struct scenario *scenario;

		if (stubbs_mode_active() || !opensauce_map_active())
			return FALSE;
		scenario = global_scenario_try_and_get();
		return scenario && scenario->type == _scenario_type_solo;
	}
#else
	/* (OpenSauce maps are Custom Edition maps: a build without them has none) */
	return FALSE;
#endif
}

char const *main_get_solo_level_name(
	short level)
{
	char const *result = NULL;

	if (level >= 0 && level < NUMBEROF(scenario_paths))
		result = scenario_paths[level];
	/* port: Stubbs mode's levels (port/linux/game/stubbs_campaign.c) */
	if (stubbs_mode_active())
		result = stubbs_campaign_level_name(level, result);

	return result;
}

void main_run_demos(
	void)
{
	main_globals.run_xdemos = TRUE;
	return;
}

static void compute_subframe_counts(
	long num_players,
	long *horizontal_count,
	long *vertical_count)
{
	long horizontal = 1;
	long vertical = 1;
	boolean split_horizontally = TRUE;

	match_assert(
		"c:\\halo\\SOURCE\\main\\main.c",
		1308,
		num_players>0);
	while (horizontal*vertical<num_players)
	{
		boolean add_column = split_horizontally ? horizontal<vertical : horizontal<=vertical;

		if (add_column)
		{
			horizontal++;
		}
		else
		{
			horizontal = 1;
			vertical++;
		}
	}

	*horizontal_count = horizontal;
	*vertical_count = vertical;
	return;
}

/* port: display.hud_safe_zone (hud_draw.c) */
boolean hud_safe_zone_centers_windows(void);

void compute_window_bounds(
	long player_index,
	long num_players,
	rectangle2d *pixel_bounds,
	rectangle2d *safe_frame_bounds)
{
	long vertical_count;
	long horizontal_count;
	long horizontal_index;
	long vertical_index;
	long subframe_width;
	long subframe_height;
	short safe_frame_inset;
	boolean first_player_spans_two_columns;

	match_assert(
		"c:\\halo\\SOURCE\\main\\main.c",
		1359,
		player_index<num_players);
	safe_frame_inset = num_players>1 ? 4 : 0;
	first_player_spans_two_columns = FALSE;
	compute_subframe_counts(
		num_players,
		&horizontal_count,
		&vertical_count);

	if (horizontal_count*vertical_count>num_players)
	{
		if (!player_index)
			first_player_spans_two_columns = TRUE;
		else
			player_index++;
	}

	vertical_index = player_index/horizontal_count;
	horizontal_index = player_index-vertical_index*horizontal_count;
	match_assert(
		"c:\\halo\\SOURCE\\main\\main.c",
		1390,
		vertical_index>=0 && vertical_index<vertical_count);
	match_assert(
		"c:\\halo\\SOURCE\\main\\main.c",
		1391,
		horizontal_index>=0 && horizontal_index<horizontal_count);

	subframe_height =
		(rasterizer_globals.reserved04.frame_bounds.y1-
			rasterizer_globals.reserved04.frame_bounds.y0)/vertical_count;
	subframe_width =
		(rasterizer_globals.reserved04.frame_bounds.x1-
			rasterizer_globals.reserved04.frame_bounds.x0)/horizontal_count;
	subframe_width *= first_player_spans_two_columns ? 2 : 1;

	safe_frame_bounds->x0 =
		subframe_width*horizontal_index+
		rasterizer_globals.reserved04.frame_bounds.x0;
	safe_frame_bounds->x1 =
		subframe_width*(horizontal_index+1)+
		rasterizer_globals.reserved04.frame_bounds.x0;
	safe_frame_bounds->y0 =
		subframe_height*vertical_index+
		rasterizer_globals.reserved04.frame_bounds.y0;
	safe_frame_bounds->y1 =
		subframe_height*(vertical_index+1)+
		rasterizer_globals.reserved04.frame_bounds.y0;
	*pixel_bounds = *safe_frame_bounds;

	safe_frame_bounds->x0 += horizontal_index*safe_frame_inset;
	safe_frame_bounds->x1 -= (horizontal_index==0)*safe_frame_inset;
	safe_frame_bounds->y0 += vertical_index*safe_frame_inset;
	safe_frame_bounds->y1 -= (vertical_index==0)*safe_frame_inset;

	if (!horizontal_index)
		pixel_bounds->x0 = rasterizer_globals.reserved04.screen_bounds.x0;
	if ((first_player_spans_two_columns!=FALSE)+horizontal_index+1==horizontal_count)
		pixel_bounds->x1 = rasterizer_globals.reserved04.screen_bounds.x1;
	if (!vertical_index)
		pixel_bounds->y0 = rasterizer_globals.reserved04.screen_bounds.y0;
	if (vertical_index+1==vertical_count)
		pixel_bounds->y1 = rasterizer_globals.reserved04.screen_bounds.y1;

	/* port: display.hud_safe_zone other than the Xbox's margins ("pc", or
	"auto" in split screen): the window, its size kept, in the middle of
	its view, where the Xbox's sits off it (the frame's share, 4 pixels from
	the lines between views). Its crosshair, aim, weapon and HUD are in the
	view's middle, and every view alike. Drawing only: the window is the
	view's projection's, not the game's (hud_draw.c) */
	if (num_players>1 && hud_safe_zone_centers_windows())
	{
		short dx = (short)(((pixel_bounds->x0+pixel_bounds->x1)-
			(safe_frame_bounds->x0+safe_frame_bounds->x1))/2);
		short dy = (short)(((pixel_bounds->y0+pixel_bounds->y1)-
			(safe_frame_bounds->y0+safe_frame_bounds->y1))/2);

		safe_frame_bounds->x0 += dx;
		safe_frame_bounds->x1 += dx;
		safe_frame_bounds->y0 += dy;
		safe_frame_bounds->y1 += dy;
	}

	return;
}

short main_get_window_count(
	void)
{
	boolean single_window = game_engine_force_single_screen() || cinematic_in_progress();

	return single_window ? 1 : PIN(local_player_count(), 1, MAXIMUM_WINDOWS);
}

static void main_map_change_failed(char const *map_name, char const *reason); /* port: (below) */

static void main_new_map(
	struct game_options *options)
{
	input_flush();
	if (game_load(options))
	{
		game_initialize_for_new_map();
	}
	else
	{
		if (mcc_main_load_failed(options->map_name))
			return;
		/* port: a map that doesn't load (its tags damaged) goes back to the
		main menu with its reason, where the Xbox stopped for good
		(_error_immediate: halt_and_catch_fire); the main menu's own map
		failing is as it was. Based on work by goatbutt and the OpenH1 team */
		if (!main_globals.main_menu_scenario_loaded)
		{
			error(_error_silent, "game_load() failed.");
			main_map_change_failed(options->map_name, NULL);
			errors_clear();
			main_goto_main_menu();
			main_menu_load();
			return;
		}
#ifdef HALO_GAME_BROWSER
		/* port: the menus' own map that doesn't load (a pack's maps the game
		can't read, as Stubbs maps a tool unpacked) goes back to the setup
		screen, which says why, where it stopped on a blue screen. A run
		nobody watches stops as before */
		{
			extern boolean pc_menu_setup_after_failed_menus(char const *map_name);

			if (pc_menu_setup_after_failed_menus(options->map_name))
				return;
		}
#endif
		error(_error_immediate, "game_load() failed.");
	}

	if (!errors_handle())
	{
		create_local_players();
		game_time_start();
	}
	else
	{
		error(_error_immediate, "main_new_map() failed.");
	}
	game_initial_pulse();

	main_globals.reset_map = FALSE;
	main_globals.defer_map_change = FALSE;
	main_globals.revert_map = FALSE;
	main_globals.skip_cinematic = FALSE;
	main_globals.saving_map = FALSE;
	main_globals.won_map = FALSE;
	main_globals.lost_map = FALSE;
	main_globals.respawn = FALSE;
	main_globals.save_core = FALSE;
	main_globals.switch_to_structure_bsp_index = NONE;
	main_globals.load_core = main_globals.load_core_at_startup;
	main_globals.load_core_at_startup = FALSE;

	if (main_globals.allow_persistent_storage)
		game_state_try_and_load_from_persistent_storage();
	ui_widgets_disable_pause_game(30);
#ifdef HALO_CONSOLE_LOAD_TIMING
	map_load_timing_step("started");
#endif

	return;
}

/* port: the solo map's name before map_name changed it (main_set_map_name),
for a change that is refused (main_map_change_failed) */
static char main_map_name_before_change[NUMBEROF(main_globals.soloplayer_map_name)];
/* (and whether it was: a change that came another way keeps the name) */
static boolean main_map_name_before_change_captured;

/* port: a map that can't be loaded (a name typed wrong at the console or in
init.txt, a map file missing or damaged) is refused before the game it would
end is left: the reason goes to debug.txt and the console, and to the menus'
error dialog, and the game stays as it was. The Xbox's precache took a
missing map for a damaged disc, whose error stopped the game for good
(display_error_damaged_media, main_loop_of_death). Based on work by goatbutt
and the OpenH1 team */
static void main_map_change_failed(
	char const *map_name,
	char const *reason)
{
	static wchar_t text[320];
	char message[320];
	short index;

	error(_error_silent, "can't load map '%s'", map_name);
	console_warning("can't load map '%s' (debug.txt says why)", map_name);
	if (reason && reason[0])
		snprintf(message, sizeof(message), "%s", reason);
	else
	{
		char const *file_name = strrchr(map_name, '\\') ? strrchr(map_name, '\\') + 1 : map_name;

		/* (the map's own name: a level's path doesn't fit the dialog) */
		snprintf(message, sizeof(message),
			"Couldn't load the map \"%.63s\". It's missing from the maps folder or damaged.", file_name);
	}
	for (index = 0; message[index] && index < NUMBEROF(text) - 1; index++)
		text[index] = (wchar_t)(unsigned char)message[index];
	text[index] = 0;
	if (main_globals.main_menu_scenario_loaded)
		display_error_text_deferred(text, NONE);
	else
		display_error_text_when_main_menu_loaded(text);
	if (main_map_name_before_change_captured)
	{
		csstrncpy(main_globals.soloplayer_map_name, main_map_name_before_change,
			NUMBEROF(main_globals.soloplayer_map_name) - 1);
		main_globals.soloplayer_map_name[NUMBEROF(main_globals.soloplayer_map_name) - 1] = 0;
		main_map_name_before_change_captured = FALSE;
	}
	main_globals.defer_map_change = FALSE;
	main_globals.map_change_load_timer = 0;

	return;
}

static boolean main_map_change_refused(
	char const *map_name)
{
	char reason[320];

	if (cache_files_map_loadable(map_name, reason, sizeof(reason)))
		return FALSE;
	main_map_change_failed(map_name, reason);

	return TRUE;
}

static void main_change_map_name(
	void)
{
	/* port: an MCC level that isn't there (map_name, a stale list's Load
	Level), asked for from the menus, never leaves them: its reason is in
	debug.txt and on the main menu, as for a missing map (#1149) */
	if (main_globals.main_menu_scenario_loaded == TRUE &&
		!main_globals.map_change_load_timer &&
		main_globals.connection == _game_connection_local &&
		mcc_level_name(main_globals.soloplayer_map_name) &&
		!mcc_cache_require(main_globals.soloplayer_map_name, 0))
	{
		main_globals.defer_map_change = FALSE;
		main_goto_main_menu();
		return;
	}
	/* port: (a map that can't be loaded refused, the game as it was) */
	if (!main_globals.map_change_load_timer && main_map_change_refused(main_globals.soloplayer_map_name))
		return;
	if (main_globals.main_menu_scenario_loaded == TRUE)
	{
		if (!main_globals.map_change_load_timer)
		{
			if (ui_main_menu_music_active() == TRUE)
			{
				main_globals.map_change_load_timer =
					main_globals.frame_start_milliseconds + 1000;
				main_screen_shell_begin_fade(1000);
				ui_widgets_inhibit_processing(TRUE);
				ui_widgets_set_fade_value(0.0f);
			}
		}
		else
		{
			unsigned long remaining_milliseconds =
				main_globals.map_change_load_timer - main_globals.frame_start_milliseconds;

			ui_widgets_set_fade_value(
				1.0f - (real)remaining_milliseconds * 0.001f);
		}
	}
	else
	{
		main_globals.map_change_load_timer = 0;
	}

	if (main_globals.frame_start_milliseconds >= main_globals.map_change_load_timer)
	{
		/* port: a movie still playing is stopped before the map under it is
		let go, without going back to the main menu (the map being loaded is
		where the player goes). The menus stop the attract movie with any
		button, but a map_name typed at the console during it changed the map
		under the movie: the map was unloaded while the movie played
		(scenario_unload's assert), and the next map's load found the texture
		cache's memory still the movie's. A map that has to be copied into the
		cache first stopped it already (game_precache_new_map); one that was
		there, or an MCC map, did not (#1284) */
		if (bink_playback_stop_for_texture_cache())
			error(_error_silent, "map change: stopped the movie that was playing");
		/* port: the map copied into the cache before anything of this game
		is left, as the main menu's map is (main_load_ui_scenario): a map
		whose copy fails (its file cut short or damaged) is refused and the
		game stays. The menus the copy's loading screen closed are opened
		again. (An MCC level has its own checks: #1149) */
		if (game_in_progress() && main_globals.connection == _game_connection_local &&
			!mcc_level_name(main_globals.soloplayer_map_name) &&
			!game_precache_new_map_refusable(main_globals.soloplayer_map_name))
		{
			ui_widgets_set_fade_value(-1.0f);
			ui_widgets_inhibit_processing(FALSE);
			if (main_globals.main_menu_scenario_loaded)
				main_screen_shell_load();
			main_map_change_failed(main_globals.soloplayer_map_name, NULL);
			return;
		}
		ui_widgets_set_fade_value(-1.0f);
		ui_stop_main_menu_music();
		main_menu_active(FALSE);
		main_globals.main_menu_scenario_loaded = FALSE;
		ui_widgets_inhibit_processing(FALSE);

		if (game_in_progress() && main_globals.connection == _game_connection_local)
		{
			struct game_options options;
			short local_player_index;

			game_options_new(&options);
			csstrncpy(
				options.map_name,
				main_globals.soloplayer_map_name,
				NUMBEROF(options.map_name) - 1);
			options.map_name[NUMBEROF(options.map_name) - 1] = 0;
			options.difficulty = global_difficulty_level;
			game_dispose_from_old_map();
			/* port: an MCC level that isn't there goes back to the menus
			with its reason, as one that fails to load does (#1149) */
			if (!game_precache_new_map(options.map_name, TRUE) && mcc_main_load_failed(options.map_name))
			{
				main_globals.map_change_load_timer = 0;
				return;
			}
			game_unload();
			main_new_map(&options);

			/* port: (Stubbs mode's last two levels are past the ten of Halo's
			profile) */
			for (local_player_index = 0;
				local_player_index < player_spawn_count &&
					(!stubbs_mode_active() || main_get_current_solo_level() < NUMBER_OF_SINGLE_PLAYER_LEVELS);
				local_player_index++)
			{
				player_profile_save_last_level_played(local_player_index);
			}
		}

		main_globals.map_change_load_timer = 0;
	}

	return;
}

void main_set_multiplayer_map_name(
	char const *map_name)
{
	csstrncpy(main_globals.multiplayer_map_name, map_name, NUMBEROF(main_globals.multiplayer_map_name) - 1);
	main_globals.multiplayer_map_name[NUMBEROF(main_globals.multiplayer_map_name) - 1] = 0;
	cache_files_give_time_to_precache(main_globals.multiplayer_map_name);
	return;
}

void main_set_difficulty(
	short difficulty)
{
	if (difficulty >= _game_difficulty_level_easy && difficulty < NUMBER_OF_GAME_DIFFICULTY_LEVELS)
		global_difficulty_level = difficulty;
	return;
}

static long sort_desired_local_player_controllers(
	short const *a,
	short const *b)
{
	short value_a = *a;
	short value_b = *b;
	if (value_a == NONE && value_b != value_a)
		return 1;
	if (value_a != NONE && value_b == NONE)
		return -1;
	if (value_a > value_b)
		return 1;
	return (value_a >= value_b) - 1;
}

void main_save_map_safe(
	void)
{
	if (!main_globals.saving_map || main_globals.save_map_timeout)
	{
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
		main_save_trace_end("asked again");
#endif
		main_globals.saving_map = TRUE;
		main_globals.save_map_safely = TRUE;
		main_globals.save_map_timeout = TRUE;
		main_globals.ticks_until_next_save_check = 0;
		main_globals.ticks_unable_to_save = 0;
		main_globals.safe_intervals = 0;
		/* (the tick before: the first check is at once) */
		main_save_last_tick = game_time_get()-1;
	}
	return;
}

void main_save_map_no_timeout(
	void)
{
	if (!main_globals.saving_map || main_globals.save_map_timeout)
	{
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
		main_save_trace_end("asked again");
#endif
		main_globals.saving_map = TRUE;
		main_globals.save_map_safely = TRUE;
		main_globals.ticks_until_next_save_check = 0;
		main_globals.ticks_unable_to_save = 0;
		main_globals.safe_intervals = 0;
		/* (the tick before: the first check is at once) */
		main_save_last_tick = game_time_get()-1;
	}
	main_globals.save_map_timeout = FALSE;
	return;
}

void main_skip(
	short ticks)
{
	if (ticks <= 15)
	{
		main_globals.skip_ticks = ticks;
		main_globals.skip = TRUE;
	}
	else
	{
		error(_error_silent, "cannot skip more than 15 frames (half a second)");
	}
	return;
}

void main_queue_map_name(
	char const *map_name)
{
	if (map_name)
	{
		csstrncpy(main_globals.queued_map_name, map_name, NUMBEROF(main_globals.queued_map_name) - 1);
		main_globals.queue_map = TRUE;
	}
	else
	{
		main_globals.queued_map_name[0] = 0;
		main_globals.queue_map = FALSE;
	}
	return;
}

boolean main_taking_screenshot(
	void)
{
	return global_screenshot_count.count > 0 || main_globals.movie != NULL;
}

void main_movie_start(
	real frames_per_second)
{
	match_assert("c:\\halo\\SOURCE\\main\\main.c", 2715, main_globals.movie==NULL);

	main_globals.movie = bitmap_2d_new(640, 480, 0, 10);
	if (main_globals.movie)
	{
		directory_create_or_delete_contents("movie");
		main_globals.recording_frame_index = 0;
		if (frames_per_second > 0.0001f)
			main_globals.recording_dt = 1.0f / frames_per_second;
		else
			main_globals.recording_dt = 1.0f / 30.0f;
		game_time_set_speed(1.0f);
	}

	return;
}

void main_movie_stop(
	void)
{
	if (main_globals.movie)
	{
		bitmap_delete(main_globals.movie);
		main_globals.movie = NULL;
	}
	return;
}

void main_crash(
	char const *str)
{
	/* BUG (original, deliberate): the "crash" script command ("crashes (for debugging).")
	 * faults on purpose by storing this literal through the null pointer; the August and
	 * September 2001 builds (debug and retail) and January all emit this one store. */
	/* port: "crash halt" stops the game as a failed assert does, for testing
	the halt screen (halt_and_catch_fire); any other string faults as before */
	if (str && !csstrcmp(str, "halt"))
	{
		display_assert("crash halt: a halt asked for at the console", "c:\\halo\\SOURCE\\main\\main.c", __LINE__, TRUE);
		halt_and_catch_fire();
		return;
	}
	*(char **)NULL = "chucky was here!  NULL belongs to me!!!!!";
	return;
}

/* port: the native build's identity (port/linux/src/build_identity.c), for
the halt screen */
static char const *port_build_identity(
	void)
{
	extern char const *build_identity(void);

	return build_identity();
}

void main_print_version(
	void)
{
	/* port: the native build's identity (port/linux/src/build_identity.c),
	then the Xbox build the game's code is */
	extern char const *build_identity(void);

	console_printf(FALSE, "%s", build_identity());
	console_printf(FALSE, "from halobeta xbox 01.01.14.2342 Jan 14 2002 12:49:20");
	return;
}

void main_vertical_blank_interrupt_handler(
	unsigned long context)
{
	rasterizer_globals.frame_and_vertical_blank_index++;
	if (!main_globals.d3d_flip_count)
	{
		rasterizer_globals.previous_frame_and_vertical_blank_index =
			rasterizer_globals.frame_and_vertical_blank_index;
	}
	else if (*main_globals.d3d_flip_count != rasterizer_globals.d3d_flip_count)
	{
		main_globals.vblank_flip_deltas[main_globals.vblank_flip_delta_index] =
			(short)((short)rasterizer_globals.frame_and_vertical_blank_index -
				(short)rasterizer_globals.previous_frame_and_vertical_blank_index);
		main_globals.vblank_flip_delta_index =
			(short)((main_globals.vblank_flip_delta_index + 1) % 15);
		rasterizer_globals.previous_frame_and_vertical_blank_index =
			rasterizer_globals.frame_and_vertical_blank_index;
		rasterizer_globals.d3d_flip_count = *main_globals.d3d_flip_count;
	}

	input_vertical_blank_interrupt();
	return;
}

void main_save_current_solo_map(
	char const *map_name)
{
	FILE *file;

	if ((short)main_get_solo_level_from_name(map_name) != NONE)
	{
		file = fopen("z:\\last_solo.txt", "w");
		if (file)
		{
			fwrite(map_name, 1, csstrlen(map_name) + 1, file);
			fclose(file);
		}
		else
		{
			error(_error_silent, "Couldn't create a file to write the current solo map to");
		}
	}

	return;
}

void main_load_last_solo_map(
	void)
{
	char map_name[256];
	boolean valid_map_name = FALSE;

	if (main_globals.load_last_solo_level && !bink_playback_active())
	{
		FILE *file;

		file = fopen("z:\\last_solo.txt", "r");

		if (file)
		{
			long character_count;

			character_count = fread(map_name, 1, 255, file);
			fclose(file);
			map_name[MIN(character_count, 255)] = 0;
			valid_map_name = main_get_solo_level_from_name(map_name) != NONE;
		}

		if (valid_map_name)
			main_set_map_name(map_name);
		else
			main_set_map_name(scenario_paths[0]);
		main_globals.defer_map_change = FALSE;
		main_globals.load_last_solo_level = FALSE;
	}

	return;
}

void main_load_ui_scenario(
	boolean precache_resources)
{
	struct game_options options;

#ifdef HALO_GAME_BROWSER
	/* port: a menus' map that can't be copied into the cache (a pack's maps
	the game can't read, as Stubbs maps a tool unpacked: no zlib stream)
	goes back to the setup screen (main_new_map), where the copy's assert
	stopped the game on a blue screen. Loaded, it is as before */
	if (!game_precache_new_map_refusable("levels\\ui\\ui"))
	{
		extern boolean pc_menu_setup_after_failed_menus(char const *map_name);

		pc_menu_setup_after_failed_menus("levels\\ui\\ui");
	}
#endif
	game_precache_new_map("levels\\ui\\ui", TRUE);
	match_assert("c:\\halo\\SOURCE\\main\\main.c", 1092,
		!main_globals.main_menu_scenario_loaded);
	game_options_new(&options);
	csstrncpy(options.map_name, "levels\\ui\\ui", NUMBEROF(options.map_name) - 1);
	options.map_name[NUMBEROF(options.map_name) - 1] = 0;
	game_precache_new_map(options.map_name, TRUE);
	game_dispose_from_old_map();
	game_unload();
	game_engine_dispose();
	game_set_game_variant(NULL);
	main_globals.main_menu_scenario_loaded = TRUE;
	main_new_map(&options);
	director_script_camera(TRUE);
	scripted_camera_set(0, 0, NONE);
	main_menu_active(TRUE);
	main_globals.load_last_solo_level = TRUE;
	if (precache_resources)
		main_menu_precache_resources();

	return;
}

void main_roll_credits(
	void)
{
	/* port: standalone MCC scenarios finish through their own menu transition. */
	if (mcc_main_map_completed())
		return;
	error(_error_silent, "congratulations, you won the game!");
	main_menu_load();
	game_end_credits_start();
	return;
}

void main_pregame_render(
	void)
{
	/* Name, type and function scope from the 2003 PC demo PDB and the HCEX PDB (static local
	   struct render_window window of main_pregame_render). Neither PDB records the block: placing it
	   at the top of the function is unattested. January corroborates: .bss +0, the 0xAC-byte window
	   padded to 0xB0 before main_globals, referenced only by this function. */
	static struct render_window window;

	collision_log_continue_period(TRUE);
	sound_render();
	{
		real_point3d position = { 0.0f, 0.0f, 0.0f };
		real_vector3d forward = { 0.0f, 0.0f, 1.0f };
		real_vector3d up = { 0.0f, 1.0f, 0.0f };

		window.local_player_index = NONE;
		window.console_window = TRUE;
		window.rasterizer_camera.position = position;
		window.rasterizer_camera.forward = forward;
		window.rasterizer_camera.up = up;
		window.rasterizer_camera.mirrored = FALSE;
		window.rasterizer_camera.vertical_field_of_view =
			2.0f * arctangent(
				0.75f * render_camera_get_adjusted_field_of_view_tangent(
					DEGREES_TO_RADIANS(80.0f)),
				1.0f);
		compute_window_bounds(
			0,
			1,
			&window.rasterizer_camera.viewport_bounds,
			&window.rasterizer_camera.window_bounds);
		window.rasterizer_camera.z_near = 0.01f;
		window.rasterizer_camera.z_far = 1.0f;
		window.render_camera = window.rasterizer_camera;
		render_frame_pregame(
			&window,
			main_globals.movie);
	}
	collision_log_end_period();

	return;
}

/* port: a network co-op host reverts to its last saved state with its
clock kept going forward, and the clients follow through the co-op syncs
(network_coop.c). FALSE without a saved state, which would reset the map
on the host alone. */
static boolean main_coop_host_revert(
	void)
{
	long now = game_time_get();

	if (!game_state_port_saved_game_valid())
		return FALSE;
	game_state_revert();
	network_coop_reverted(now);
	ui_widgets_disable_pause_game(30);
	return TRUE;
}

static boolean main_coop_host(
	void)
{
	return game_connection() == _game_connection_network_server && network_coop_active();
}

static void main_revert_map_private(
	void)
{
	/* (a network client never reverts on its own: its game is the host's) */
	if (main_coop_host())
	{
		/* (no saved state to go back to while everyone is dead: the respawn
		the loss would have given them, whose timer main_revert_map stopped) */
		if (!main_coop_host_revert() && players_are_all_dead())
			players_respawn_at_checkpoint();
	}
	else if (game_connection() != _game_connection_network_client)
	{
		game_state_revert();
		ui_widgets_disable_pause_game(30);
	}
	main_globals.revert_map = FALSE;
	return;
}

static void main_skip_cinematic_private(
	void)
{
	/* port: only a local game or a network co-op host reverts to skip; a
	network game's other machines would be left out of step */
	boolean skippable = cinematic_can_be_skipped();
	boolean skipped = FALSE;

	if (skippable && main_coop_host())
	{
		skipped = main_coop_host_revert();
		if (skipped)
			network_coop_skip_done();
	}
	else if (skippable && game_connection() == _game_connection_local)
	{
		game_state_revert();
		ui_widgets_disable_pause_game(30);
		skipped = TRUE;
	}
	if (skipped)
		main_globals.revert_map = FALSE;
	else if (main_coop_host())
	{
		error(_error_silent, "co-op: cutscene not skipped (skippable %d, saved state %d)",
			skippable, game_state_port_saved_game_valid());
	}
	main_globals.skip_cinematic = FALSE;
	return;
}

static void main_skip_private(
	void)
{
	if (main_globals.skip_ticks && cinematic_in_progress())
	{
		real saved_speed = game_time_get_speed();

		game_time_set_speed(1.0f);
		while (main_globals.skip_ticks-- > 0)
			game_time_update(1.0f / TICKS_PER_SECOND);
		game_time_set_speed(saved_speed);
	}
	else
	{
		error(
			_error_silent,
			"manual skipping doesn't work outside of cinemtatic start/stop...");
	}

	main_globals.skip_ticks = 0;
	main_globals.skip = FALSE;

	return;
}

static void main_saving_map_private(
	void)
{
	game_state_save();
	hud_autosave(FALSE);
	main_globals.save_map_completed = FALSE;
	return;
}

static void main_save_map_private(
	void)
{
	if (!game_time_get_paused())
	{
		boolean save_map_safely = main_globals.save_map_safely;
		boolean save_map = FALSE;

		/* port: held while a skippable cutscene's checkpoint exists
		(cinematics.c): a timed save counts the held ticks as unable to save
		and gives up when one never safe would; game_save_totally_unsafe
		gives up at once; game_save_no_timeout waits for the cutscene to end,
		and a skip lets go of it as it did */
		if (cinematic_port_skip_holds_saves())
		{
			long current_tick = game_time_get();
			long ticks = current_tick-main_save_last_tick;

			if (current_tick < main_save_last_tick)
				ticks = 0;
			main_save_last_tick = current_tick;
			if (!save_map_safely ||
				(main_globals.save_map_timeout && (main_globals.ticks_unable_to_save += ticks) > 240))
			{
				if (debug_game_save)
					console_printf(FALSE, "gave up trying to save (a skippable cutscene's checkpoint)");
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
				main_save_trace_end("gave up");
#endif
				main_globals.saving_map = FALSE;
			}
			return;
		}

		if (save_map_safely)
		{
			/* port: the counts below are of game ticks, as on the Xbox, whose
			loop ran once a tick (30 a second). This loop runs once a frame, and
			at 60 frames a second or more a checkpoint gave up in a few seconds,
			before the fight it waited on was over: few checkpoints came */
			long current_tick = game_time_get();
			long ticks = current_tick-main_save_last_tick;

			if (current_tick < main_save_last_tick)
				ticks = 0;
			main_save_last_tick = current_tick;

			while (ticks-- > 0 && !save_map)
			{
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
				main_save_trace.ticks++;
#endif
				if (main_globals.ticks_unable_to_save++ >= 240 &&
					main_globals.save_map_timeout)
				{
					if (debug_game_save)
						console_printf(FALSE, "gave up trying to save");
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
					main_save_trace_end("gave up");
#endif
					main_globals.saving_map = FALSE;
					return;
				}
				else if (main_globals.ticks_until_next_save_check-- <= 0)
				{
					/* port: the network co-op host saves once one player is
					safe (players_coop_safe_to_save); the retail game had no
					network co-op, so its rule stays for everything else */
					boolean safe = players_coop_checkpoint_rule() ?
						players_coop_safe_to_save() : game_safe_to_save();

#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
					main_save_trace_check(safe);
#endif
					if (safe)
					{
						if (main_globals.safe_intervals++ >= 3)
							save_map = TRUE;
					}
					else
					{
						main_globals.safe_intervals = 0;
					}
					main_globals.ticks_until_next_save_check = 10;
				}
			}
		}
		else
		{
			if (debug_game_save)
				console_printf(FALSE, "unsafe save");
			save_map = TRUE;
		}

		if (save_map)
		{
#ifdef HALO_CONSOLE_CHECKPOINT_TRACE
			if (save_map_safely)
				main_save_trace_end("saved");
#endif
			/* port: remember where the players are, for network co-op respawns */
			players_note_checkpoint();
			/* port: (a skippable cutscene's checkpoint, cinematics.c) */
			cinematic_port_skip_note_saved();
			hud_autosave(TRUE);
			main_globals.save_map_completed = TRUE;
			main_globals.saving_map = FALSE;
		}
	}

	return;
}

static void main_switch_to_structure_bsp_private(
	void)
{
	scenario_switch_structure_bsp(main_globals.switch_to_structure_bsp_index);
	main_globals.switch_to_structure_bsp_index = NONE;
	hud_load(0);
	return;
}

/* The original post-increment test expires on its 92nd 30 Hz update.
   Render-only frames must not advance it. Saturate so blocked co-op
   respawns can retry indefinitely without overflowing the short counter. */
static boolean main_death_timer_expired(
	short *timer,
	long *last_tick,
	boolean advance)
{
	long current_tick = game_time_get();
	unsigned long elapsed_ticks = 0;

	if (current_tick < *last_tick)
	{
		/* A checkpoint/core load can move the simulation clock backwards. */
		*timer = 0;
	}
	else
	{
		elapsed_ticks = (unsigned long)current_tick - (unsigned long)*last_tick;
	}
	*last_tick = current_tick;

	if (!advance)
		return FALSE;

	*timer = (short)MIN(92, (unsigned long)*timer + elapsed_ticks);
	return *timer >= 92;
}

static void main_lost_map_private(
	void)
{
	if (main_death_timer_expired(
		&main_globals.loss_timer, &main_loss_last_tick,
		!game_time_get_paused()))
	{
		main_globals.lost_map = FALSE;
		main_globals.loss_timer = 0;
		/* port: in network co-op, everyone dying respawns the players where
		they were at the last checkpoint, without a revert. A mission the
		scripts failed (game_lost, with players still alive: d40's timer,
		a50's Keyes) does revert, or its failure cutscene would never end. */
		/* port: MCC's Iron skull: a dead solo player's level restarts (mcc_skulls.c) */
		if (mcc_skulls_restart_on_death())
			main_reset_map();
		else if (game_connection() != _game_connection_network_server)
			game_state_revert();
		else if (players_are_all_dead() || !main_coop_host_revert())
			players_respawn_at_checkpoint();
	}
	return;
}

static void main_respawn_private(
	void)
{
	if (main_death_timer_expired(
		&main_globals.respawn_timer, &main_respawn_last_tick,
		!game_time_get_paused() && !cinematic_in_progress()) &&
		players_respawn_coop())
	{
		main_globals.respawn = FALSE;
		main_globals.respawn_timer = 0;
	}
	return;
}

static void main_load_core_private(
	void)
{
	game_state_load_core(main_globals.core_name);
	main_globals.load_core = FALSE;
	return;
}

static void main_save_core_private(
	void)
{
	game_state_save_core(main_globals.core_name);
	main_globals.save_core = FALSE;
	return;
}

static void main_run_demos_private(
	void)
{
	main_globals.run_xdemos = FALSE;
	xbox_demos_launch();
	return;
}

static void main_frame_rate_debug(
	void)
{
	char sample_index;

	if (global_screenshot_count.framerate_reset)
	{
		if (debug_frame_rate)
		{
			sample_index = global_screenshot_count.framerate_sample_index;
		}
		else
		{
			global_screenshot_count.framerate_reset = FALSE;
			csmemset(
				global_screenshot_count.framerate_samples,
				0,
				sizeof(global_screenshot_count.framerate_samples));
			sample_index = 0;
			global_screenshot_count.framerate_flags = 0;
			global_screenshot_count.framerate_sample_index = sample_index;
			global_screenshot_count.framerate_active = FALSE;
			global_screenshot_count.framerate_counter = 0;
			global_screenshot_count.framerate_reset = FALSE;
		}
	}
	else
	{
		sample_index = global_screenshot_count.framerate_sample_index;
	}

	if (debug_frame_rate)
	{
		global_screenshot_count.framerate_samples[sample_index] =
			main_globals.seconds_elapsed;
		SET_FLAG(
			global_screenshot_count.framerate_flags,
			sample_index,
			main_globals.seconds_elapsed > 1.08/TICKS_PER_SECOND);

		sample_index++;
		sample_index = (char)(sample_index % (long)NUMBEROF(global_screenshot_count.framerate_samples));
		global_screenshot_count.framerate_sample_index = sample_index;
		global_screenshot_count.framerate_reset = TRUE;

		if (global_screenshot_count.framerate_active)
		{
			if (global_screenshot_count.framerate_sample_index == 0)
			{
				if (global_screenshot_count.framerate_flags == 0)
				{
					if (++global_screenshot_count.framerate_counter >= 60)
					{
						global_screenshot_count.framerate_counter = 0;
						global_screenshot_count.framerate_active = FALSE;
						return;
					}
				}
				else
				{
					global_screenshot_count.framerate_counter = 0;
					return;
				}
			}
		}
		else if (global_screenshot_count.framerate_flags == 0xFF)
		{
			SYSTEMTIME system_time;
			char core_name[256];
			char init_file_name[260];
			char const *scenario_name =
				tag_name_strip_path(tag_get_name(global_scenario_index));
			FILE *file;

			GetSystemTime(&system_time);
			/* port: snprintf, here and below (a map's tag's name may be any
			length) */
			snprintf(
				core_name,
				sizeof(core_name),
				"%s_slow_%d_%d_%d_%d_%d_%d.bin",
				scenario_name,
				system_time.wMonth,
				system_time.wDay,
				system_time.wYear,
				system_time.wHour,
				system_time.wMinute,
				system_time.wSecond);
			game_state_save_core(core_name);
			snprintf(init_file_name, sizeof(init_file_name), "d:\\%s_init.txt", scenario_name);

			file = fopen(init_file_name, "r");
			if (!file)
			{
				file = fopen(init_file_name, "wt");
				fprintf(file, "map_name %s\n", scenario_name);
			}
			else
			{
				fclose(file);
				file = fopen(init_file_name, "a+t");
			}

			fprintf(file, ";core_load_name_at_startup %s\n", core_name);
			fflush(file);
			fclose(file);
			global_screenshot_count.framerate_active = TRUE;
		}
	}

	return;
}

static void main_won_map_private(
	void)
{
	short level;
	short local_player_index;

	/* port: explicit MCC campaigns own their mission order and host decision.
	 * The Xbox/CE level table below cannot represent package mission identities. */
	if (mcc_main_campaign_won())
	{
		main_globals.won_map = FALSE;
		return;
	}

	/* port: when a network co-op level is won, the round ends for everyone as
	in multiplayer, back to the lobby, and the next round is the campaign's
	next level (The Maw's: The Pillar of Autumn). A level not in the campaign
	repeats. */
	if (game_connection() == _game_connection_network_server && network_coop_active())
	{
		struct network_game *game = network_game_get_game();

		main_globals.won_map = FALSE;
		level = game ? main_get_solo_level_from_name(game->map.name) : NONE;
		/* port: the level from the network game's map, on its difficulty, in
		every local player's profile (coop_progress.c). The solo map name
		player_profile_save_level_completed reads is never set by a network
		game: it recorded nothing, or a level played alone before. An
		original Xbox build without network co-op has no coop_progress.c:
		as before there */
#if defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_NETWORK_COOP)
		player_profile_save_level_completed(0);
#else
		coop_progress_host_won(level, game ? game->difficulty : NONE);
#endif
		network_game_server_port_cooperative_won(level != NONE ?
			main_get_solo_level_name((level + 1) % NUMBER_OF_SINGLE_PLAYER_LEVELS) : NULL);
		return;
	}
	main_globals.want_to_be_at_main_menu = TRUE;
	main_globals.won_map = FALSE;
	/* port: Stubbs mode's next level, its twelve in its order, each
	profile's finished levels its own (port/linux/game/stubbs_campaign.c);
	after the last, the main menu */
	if (stubbs_mode_active())
	{
		char const *next;

		/* (the profile's own flags too, for the menus' Load Level list:
		Halo's ten places hold a10_plaza to c30_lab) */
		for (local_player_index = 0; local_player_index < player_spawn_count; local_player_index++)
			player_profile_save_level_completed(local_player_index);
		next = stubbs_campaign_level_won(main_globals.soloplayer_map_name, player_spawn_count);

		if (next)
		{
			main_set_map_name(next);
			main_disallow_persistent_storage();
		}
		else
			main_goto_main_menu();
		return;
	}
	level = main_get_solo_level_from_name(main_globals.soloplayer_map_name);
	/* port: a level not in the campaign (a Halo PC map's) has no next one,
	rather than the first */
	level = level == NONE ? NONE : level + 1;
	if (level >= 10)
		level = NONE;
	for (local_player_index = 0; local_player_index < player_spawn_count; local_player_index++)
		player_profile_save_level_completed(local_player_index);
	ui_set_next_level(level);
	return;
}

void main_set_map_name(
	char const *map_name)
{
#ifdef HALO_MAP_LIST
	/* port: with a map pack's own menus (game.pack_menus), a level only the
	pack has is the pack's: its menus name cex_museum, which is
	cex_museum@cex here (port/linux/game/map_packs.c) */
	void map_pack_menus_map_name(char const *map_name, char *name, long size);
	char pack_map_name[NUMBEROF(main_globals.soloplayer_map_name)];

	map_pack_menus_map_name(map_name, pack_map_name, sizeof(pack_map_name));
	map_name = pack_map_name;
	/* (a level SPV3's menus start is played as player 1's profile:
	player_ui.c. Other packs' menus pick one as the Xbox's do) */
	if (spv3_mode_active() && _stricmp(map_name, "ui"))
		player_ui_assign_player1_profile();
#endif
	main_globals.want_to_be_at_main_menu = FALSE;
	/* port: (the name a refused change goes back to: main_map_change_failed) */
	if (!main_globals.defer_map_change)
	{
		csstrncpy(main_map_name_before_change, main_globals.soloplayer_map_name,
			NUMBEROF(main_map_name_before_change) - 1);
		main_map_name_before_change[NUMBEROF(main_map_name_before_change) - 1] = 0;
		main_map_name_before_change_captured = TRUE;
	}
	csstrncpy(main_globals.soloplayer_map_name, map_name, NUMBEROF(main_globals.soloplayer_map_name) - 1);
	main_globals.soloplayer_map_name[NUMBEROF(main_globals.soloplayer_map_name) - 1] = 0;
	main_globals.allow_persistent_storage = TRUE;
	if ((game_in_editor() || game_in_progress()) && main_globals.connection == _game_connection_local)
		main_globals.defer_map_change = TRUE;
	return;
}

static void main_exit(
	void)
{
	switch (main_globals.connection)
	{
	case _game_connection_network_server:
		dispose_global_network_game_client();
		dispose_global_network_game_server();
		break;
	case _game_connection_network_client:
		dispose_global_network_game_client();
		break;
	}

	game_dispose_from_old_map();
	game_dispose();
	debug_keys_dispose();
	console_dispose();

	return;
}

static void main_reset_time(
	void)
{
	main_globals.frame_start_milliseconds = system_milliseconds();
	main_globals.rasterizer_target_index = rasterizer_globals.vertical_blank_index;
	return;
}

static boolean main_framerate_throttle_enabled(
	void)
{
	return rasterizer_globals.framerate_throttle;
}

#ifndef HALO_XBOX_CONSOLE
/* The native ports draw a frame whenever the display can show one, paced
by vsync, and frames fall between the 30 Hz ticks
(port/linux/game/render_interpolation.c): no vertical blank throttle, and
the frame is timed with the performance counter. */
static void main_update_time_unthrottled(
	void)
{
	static LARGE_INTEGER previous_counter;
	LARGE_INTEGER counter;
	LARGE_INTEGER frequency;
	real seconds_elapsed = 0.0f;

	QueryPerformanceCounter(&counter);
	QueryPerformanceFrequency(&frequency);
	if (previous_counter.QuadPart && frequency.QuadPart)
	{
		seconds_elapsed = (real)((double)(counter.QuadPart - previous_counter.QuadPart) /
			(double)frequency.QuadPart);
	}
	previous_counter = counter;

	if (main_globals.movie)
	{
		seconds_elapsed = main_globals.recording_dt;
	}
	else
	{
		seconds_elapsed = PIN(seconds_elapsed, 0.0f, 1.0f);
		if (main_globals.connection == _game_connection_local)
		{
			if (debug_force_frame_rate_update)
				seconds_elapsed = CEILING(seconds_elapsed, 0.03333333507180214f);
			else
				seconds_elapsed = CEILING(seconds_elapsed, 0.06666667014360428f);
		}
	}

	main_globals.frame_start_milliseconds = system_milliseconds();
	main_globals.seconds_elapsed = seconds_elapsed;
	profile_seconds_elapsed(seconds_elapsed);
	main_globals.rasterizer_initial_index =
		rasterizer_globals.frame_and_vertical_blank_index;
}

#endif
#ifdef HALO_CONSOLE_FRAME_RATE
/* port: the vertical blanks a frame waits on a console whose display does
not refresh at 60 Hz (halo_console_refresh_rate: a PAL television without
PAL60 is 50 Hz). The game counted 60 blanks a second; at 50 its interval of
2 drew 25 frames a second and its clock ran a sixth slow. A frame every
blank is every blank at any rate. A frame a tick (30) can't be a whole
number of 50 Hz blanks: the frame waits for the first blank at or after the
next tick is due, 2, 2 and 1 blanks in turn, so that each frame draws one
tick, as at 60. With no tick to wait for (a menu, a pause, a held clock) the
same 2, 2, 1 by count */
static short main_console_vblank_interval(
	short refresh_rate,
	short frames_per_second)
{
	static short cadence_index;
	short longest;
	short interval;
	real fraction;
	real speed;

	if (frames_per_second <= 0 || frames_per_second >= refresh_rate)
		return 1;
	if (refresh_rate % frames_per_second == 0)
		return (short)(refresh_rate / frames_per_second);
	longest = (short)((refresh_rate + frames_per_second - 1) / frames_per_second);
	fraction = game_time_get_tick_fraction();
	speed = game_time_get_speed();
	if (frames_per_second == TICKS_PER_SECOND && fraction < 1.0f && speed > 0.0f)
	{
		/* (the fewest blanks that surely reach the tick, the longest
		always does: a slack the other way let a frame stop just short of
		it once the clock's rounding had built up, and that frame drew no
		tick) */
		real ticks_per_blank = speed * (real)TICKS_PER_SECOND / (real)refresh_rate;

		interval = 1;
		while (interval < longest && fraction + (real)interval * ticks_per_blank < 1.0001f)
			interval++;
	}
	else
	{
		interval = (short)(((cadence_index + 1) * refresh_rate + frames_per_second - 1) / frames_per_second -
			(cadence_index * refresh_rate + frames_per_second - 1) / frames_per_second);
		cadence_index = (short)((cadence_index + 1) % frames_per_second);
	}
	return interval < 1 ? 1 : interval;
}

#endif
static void main_update_time(
	void)
{
	unsigned long end_milliseconds;
	long milliseconds_elapsed;
	short requested_rate;
	short requested_interval;
	short elapsed_game_ticks;
	short slot;
	boolean framerate_throttle;
	__int64 target_index;
	__int64 minimum_target_index;
	short short_target_index;
	real seconds_elapsed;

#ifndef HALO_XBOX_CONSOLE
	if (halo_interpolation_enabled())
	{
		main_update_time_unthrottled();
		return;
	}
#endif
	end_milliseconds = system_milliseconds();
	minimum_target_index = MAX(
		main_globals.rasterizer_target_index,
		main_globals.rasterizer_throttle_end_index);
	target_index = minimum_target_index;
	framerate_throttle = main_framerate_throttle_enabled();

	if (framerate_throttle)
	{
		csstrcpy(main_globals.vblank_debug_string, "");
		if (global_frame_rate_throttle && rasterizer_globals.framerate_throttle_target >= 0)
		{
			requested_interval = (short)(
				60 / (rasterizer_globals.framerate_throttle_target ? rasterizer_globals.framerate_throttle_target : 30));
#ifdef HALO_CONSOLE_FRAME_RATE
			if (halo_console_refresh_rate() != 60)
			{
				requested_interval = main_console_vblank_interval(halo_console_refresh_rate(),
					rasterizer_globals.framerate_throttle_target ? rasterizer_globals.framerate_throttle_target : 30);
			}
#endif
			main_globals.vblank_interval_requested = requested_interval;

			if (rasterizer_globals.framerate_throttle_debug)
			{
				short best_interval;
				short current_interval;

				elapsed_game_ticks = game_time_get_elapsed();

				_snprintf(
					main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
					sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
					"last%6I64d init%6I64d achv%6I64d pres%6I64d g%d cur%d... ",
					main_globals.rasterizer_target_index,
					main_globals.rasterizer_initial_index,
					main_globals.rasterizer_throttle_start_index,
					main_globals.rasterizer_throttle_end_index,
					elapsed_game_ticks,
					main_globals.vblank_interval_current);

				best_interval = 5;
				short_target_index = (short)minimum_target_index;
				for (slot = 5; slot > 0; slot--)
				{
					short displayed_failure_count;
					short target_age;
					short slot_bucket;
					boolean ignore_failure;
					char const *label;
					__int64 last_failure_index;
					__int64 target_age_raw;

					ignore_failure = FALSE;
					displayed_failure_count = main_globals.vblank_failure_counts[slot];
					if (displayed_failure_count >= 99)
						displayed_failure_count = 99;

					last_failure_index = main_globals.vblank_last_failure_indices[slot];
					target_age_raw = short_target_index - last_failure_index;
					if (target_age_raw < 99)
						target_age = (short)target_age_raw;
					else
						target_age = 99;

					slot_bucket = (short)((slot + 1) / 2);
					current_interval = main_globals.vblank_interval_current;
					if ((short)((current_interval + 1) / 2) > slot_bucket &&
						(short)(current_interval / 2) <= slot_bucket &&
						elapsed_game_ticks > slot_bucket)
					{
						ignore_failure = TRUE;
					}

					if (main_globals.rasterizer_throttle_start_index >
						main_globals.rasterizer_initial_index + slot)
					{
						if (!ignore_failure)
						{
							long failure_count;

							failure_count = main_globals.vblank_failure_counts[slot];
							main_globals.vblank_failure_counts[slot] =
								(short)(failure_count + 1);
							main_globals.vblank_last_failure_indices[slot] = minimum_target_index;
						}

						_snprintf(
							main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
							sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
							"(%s%2d) ",
							ignore_failure ? "ignor" : "fail ",
							displayed_failure_count);
					}
					else
					{
						if (minimum_target_index >= last_failure_index + 15)
						{
							main_globals.vblank_failure_counts[slot] = 0;
							_snprintf(
								main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
								sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
								"(ok   %2d) ",
								target_age);
						}
						else
						{
							label = main_globals.vblank_failure_counts[slot] >= 4 ? "dn" : "wt";
							_snprintf(
								main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
								sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
								"(%s%2d/%2d) ",
								label,
								displayed_failure_count,
								target_age);
						}
					}

					if (slot >= main_globals.vblank_interval_requested &&
						main_globals.vblank_failure_counts[slot] < 4)
					{
						best_interval = slot;
					}
				}

				if (best_interval == 0)
					requested_rate = 999;
				else
					requested_rate = (short)(60 / best_interval);

				if (main_globals.vblank_interval_current < best_interval)
				{
					_snprintf(
						main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
						sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
						" FAILDOWN %d",
						requested_rate);
				}
				else if (best_interval < main_globals.vblank_interval_current)
				{
					_snprintf(
						main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
						sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
						" RESTORE  %d",
						requested_rate);
				}
				else
				{
					_snprintf(
						main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
						sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
						" MAINTAIN %d",
						requested_rate);
				}

				_snprintf(
					main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
					sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
					" des %d targ%6I64d",
					best_interval,
					minimum_target_index + best_interval);
				main_globals.vblank_interval_current = best_interval;
			}
			else
			{
				main_globals.vblank_interval_current = requested_interval;
			}

			target_index += main_globals.vblank_interval_current;
		}
	}
	else
	{
		milliseconds_elapsed = (long)(real)(
			(long)end_milliseconds - (long)main_globals.frame_start_milliseconds);
		main_globals.vblank_interval_held = FALSE;
		if (milliseconds_elapsed < 33)
		{
			profile_idle_start();
			if (global_frame_rate_throttle)
				Sleep(33 - milliseconds_elapsed);
			profile_idle_end();
		}
		else
		{
			profile_lapsed_msec(milliseconds_elapsed - 33);
		}
	}

	end_milliseconds = system_milliseconds();
	if ((__int64)rasterizer_globals.frame_and_vertical_blank_index > target_index)
		target_index = (__int64)rasterizer_globals.frame_and_vertical_blank_index;

	if (framerate_throttle)
	{
#ifdef HALO_CONSOLE_FRAME_RATE
		/* port: the display's own blanks (counted as 60 a second, a 50 Hz
		console's clock ran a sixth slow, and fell behind everyone else's
		in a network game). A blank's length is rounded up, as the game's
		1/60 is: rounded down, a one-blank frame meant to reach the next
		tick fell a hair short of it and drew no tick */
		if (halo_console_refresh_rate() != 60)
		{
			real seconds_per_blank = 1.0f / (real)halo_console_refresh_rate();

			seconds_per_blank += seconds_per_blank * 0.00000025f;
			seconds_elapsed =
				(real)(target_index - (__int64)main_globals.rasterizer_target_index) *
				seconds_per_blank;
		}
		else
#endif
		seconds_elapsed =
			(real)(target_index - (__int64)main_globals.rasterizer_target_index) *
			0.01666666753590107f;
	}
	else
	{
		seconds_elapsed =
			(real)(end_milliseconds - main_globals.frame_start_milliseconds) *
			0.001000000047497451f;
	}

	if (main_globals.movie)
	{
		seconds_elapsed = main_globals.recording_dt;
	}
	else
	{
		seconds_elapsed = PIN(seconds_elapsed, 0.0f, 1.0f);
		if (main_globals.connection == _game_connection_local)
		{
			if (debug_force_frame_rate_update)
				seconds_elapsed = CEILING(seconds_elapsed, 0.03333333507180214f);
			else
				seconds_elapsed = CEILING(seconds_elapsed, 0.06666667014360428f);
		}
	}

	main_globals.frame_start_milliseconds = end_milliseconds;
	main_globals.rasterizer_target_index = target_index;
	main_globals.seconds_elapsed = seconds_elapsed;
	profile_seconds_elapsed(seconds_elapsed);
	main_globals.rasterizer_initial_index =
		rasterizer_globals.frame_and_vertical_blank_index;

	return;
}

void main_rasterizer_throttle(
	void)
{
	__int64 entry_index;
	__int64 target_index;
	__int64 end_index;
	__int64 index_delta;
	__int64 elapsed_index;
	unsigned long start_milliseconds;
	short lapsed_frames;
	boolean did_throttle;
	boolean precache_in_progress;
	boolean synchronized;
	char const *description;

	entry_index = rasterizer_globals.frame_and_vertical_blank_index;
	did_throttle = FALSE;
	main_globals.rasterizer_throttle_start_index =
		rasterizer_globals.frame_and_vertical_blank_index + 1;
#ifndef HALO_XBOX_CONSOLE
	if (rasterizer_globals.framerate_throttle && !halo_interpolation_enabled())
#else
	if (rasterizer_globals.framerate_throttle)
#endif
	{
		target_index = main_globals.rasterizer_target_index;
		target_index--;
		if ((__int64)rasterizer_globals.frame_and_vertical_blank_index < target_index)
		{
			start_milliseconds = system_milliseconds();
			precache_in_progress = cache_files_precache_in_progress();
			did_throttle = TRUE;
			profile_idle_start();
			while ((__int64)rasterizer_globals.frame_and_vertical_blank_index < target_index)
			{
				/* the native builds sleep between looks: the Xbox spun here,
				and on a port each look at the clock is a system call, so a
				game held at 30 frames a second (display.interpolation off)
				spent half its game thread asking the time. A millisecond is
				well inside a 33 ms frame (Windows sets its timer to 1 ms:
				win32_posix.c) */
				(void)precache_in_progress;
				Sleep(1);
				if (system_milliseconds() > start_milliseconds + 1000)
				{
					console_warning(
						"stuck waiting for VBLANK callback! disabling rasterizer framerate control");
					rasterizer_globals.framerate_throttle = FALSE;
					break;
				}
			}
			profile_idle_end();
		}
	}

	end_index = rasterizer_globals.frame_and_vertical_blank_index + 1;
	synchronized =
		main_globals.vblank_interval_current == main_globals.vblank_interval_requested;
	main_globals.rasterizer_throttle_end_index = end_index;
	index_delta = end_index - main_globals.rasterizer_target_index;
	lapsed_frames = (short)PIN(index_delta, 0, 0x7FFF);

	if (did_throttle)
	{
		elapsed_index = rasterizer_globals.frame_and_vertical_blank_index - entry_index;
		description = "THROTTLE";
	}
	else
	{
		elapsed_index = lapsed_frames;
		description = lapsed_frames == 0 ? "SYNCED  " : "LAPSED  ";
	}

	_snprintf(
		main_globals.vblank_debug_string + csstrlen(main_globals.vblank_debug_string),
		sizeof(main_globals.vblank_debug_string) - csstrlen(main_globals.vblank_debug_string),
		"%6I64d(targ%6I64d %s%2d)",
		entry_index,
		main_globals.rasterizer_target_index,
		description,
		/* port: %2d takes an int; a 64-bit one in its place printed its high
		half on a 32-bit big-endian console */
		(int)elapsed_index);
	main_globals.vblank_interval_held =
		main_globals.vblank_interval_current > 0 && lapsed_frames == 0;
	profile_lapsed_frames(
		lapsed_frames,
		synchronized,
		main_globals.vblank_debug_string);

	return;
}

static void main_setup_connection(
	void)
{
	struct game_options options;

	if (main_globals.playback_last_recording)
		main_globals.want_to_be_at_main_menu = FALSE;

	if (main_globals.want_to_be_at_main_menu)
	{
		main_menu_load();
		return;
	}

	if (main_globals.playback_last_recording)
	{
		main_globals.connection = _game_connection_film_playback;
		error(_error_silent, "error opening saved film");
		main_globals.want_to_be_at_main_menu = TRUE;
		main_menu_load();
	}
	/* port: init.txt's map_name naming a map that can't be loaded: refused,
	and the main menu loaded in its place (main_map_change_refused) */
	else if (main_map_change_refused(main_globals.soloplayer_map_name))
	{
		main_globals.want_to_be_at_main_menu = TRUE;
		main_menu_load();
	}
	else
	{
		main_globals.connection = _game_connection_local;
		game_options_new(&options);
		csstrncpy(
			options.map_name,
			main_globals.soloplayer_map_name,
			NUMBEROF(options.map_name) - 1);
		options.map_name[NUMBEROF(options.map_name) - 1] = 0;
		options.difficulty = global_difficulty_level;
		/* port: (as main_change_map_name's, #1149) */
		if (mcc_level_name(options.map_name))
		{
			if (!game_precache_new_map(options.map_name, TRUE) && mcc_main_load_failed(options.map_name))
				return;
		}
		/* port: (and one whose copy fails: game_precache_new_map_refusable) */
		else if (!game_precache_new_map_refusable(options.map_name))
		{
			main_map_change_failed(options.map_name, NULL);
			main_globals.want_to_be_at_main_menu = TRUE;
			main_menu_load();
			return;
		}
		game_dispose_from_old_map();
		main_new_map(&options);
	}

	return;
}

static void main_initialize_time(
	void)
{
	main_globals.frame_start_milliseconds = system_milliseconds();
	main_globals.rasterizer_target_index = 0;
	rasterizer_set_vblank_callback(main_vertical_blank_interrupt_handler);
	main_globals.vblank_flip_delta_index = 0;
	csmemset(main_globals.vblank_flip_deltas, 0, sizeof(main_globals.vblank_flip_deltas));
	main_globals.d3d_flip_count = d3d_find_flipcount();
	return;
}

static void main_reset_map_private(
	void)
{
	if (!game_time_get_paused())
	{
#ifndef HALO_CONSOLE_NO_FORGE
		/* (port: a Forge game's layout taken while its objects are there,
		placed again once the reset map's player has spawned:
		port/linux/game/forge.c, the Forge panel's NEW ROUND) */
		void forge_map_resetting(void);
		void forge_map_reset(void);

		forge_map_resetting();
#endif
		scenario_switch_structure_bsp(0);
		game_dispose_from_old_map();
		input_flush();
		game_initialize_for_new_map();
		create_local_players();
#ifndef HALO_CONSOLE_NO_FORGE
		forge_map_reset();
#endif
		game_time_start();
		game_initial_pulse();
		ui_widgets_disable_pause_game(30);

		main_globals.reset_map = FALSE;
	}

	return;
}

static void screenshot_render(
	struct render_window *windows)
{
	char path[512];
	struct file_reference reference;
	point2d screenshot_page_index;
	point2d screenshot_index;
	struct bitmap_data *bitmap;
	long screenshot_width;
	long screenshot_height;

	global_screenshot_size = PIN(global_screenshot_size, 1, 3);
	screenshot_width =
		rasterizer_globals.reserved04.screen_bounds.x1 -
		rasterizer_globals.reserved04.screen_bounds.x0;
	screenshot_height =
		rasterizer_globals.reserved04.screen_bounds.y1 -
		rasterizer_globals.reserved04.screen_bounds.y0;
	bitmap = bitmap_2d_new(
		global_screenshot_size * screenshot_width,
		global_screenshot_size * screenshot_height,
		0,
		_bitmap_format_x8r8g8b8);

	if (bitmap && bitmap->base_address)
	{
		console_printf(TRUE, "");
		console_close();

		for (screenshot_page_index.y = 0;
			screenshot_page_index.y < global_screenshot_count.count;
			screenshot_page_index.y++)
		{
			for (screenshot_page_index.x = 0;
				screenshot_page_index.x < global_screenshot_count.count;
				screenshot_page_index.x++)
			{
				for (screenshot_index.y = 0;
					screenshot_index.y < global_screenshot_size;
					screenshot_index.y++)
				{
					for (screenshot_index.x = 0;
						screenshot_index.x < global_screenshot_size;
						screenshot_index.x++)
					{
						if (global_screenshot_count.count > 1 ||
							global_screenshot_size > 1)
						{
							render_frame(
								windows,
								1,
								&screenshot_page_index,
								&screenshot_index,
								bitmap,
								0.0f);
							render_frame_present(&screenshot_index, bitmap);
						}
						else
						{
							render_frame(windows, 1, NULL, NULL, bitmap, 0.0f);
							render_frame_present(NULL, bitmap);
						}
					}
				}

				sprintf(
					path,
					"%dscreenshot%d%d.tif",
					main_globals.screenshot_identifier,
					screenshot_page_index.y,
					screenshot_page_index.x);
				file_reference_create_from_path(&reference, path, FALSE);
				screenshot_record(bitmap, &reference);
			}
		}

		main_globals.screenshot_identifier++;
		bitmap_delete(bitmap);
	}

	global_screenshot_count.count = 0;
	return;
}

/* port: the frame (render.frame_index) in which the main menu's build
number box (set_textbox_to_build_number, empty) was last drawn: the main
menu's screen is up in a frame that draws it, and the menus are drawn before
the version (interface_draw_fullscreen_overlays) */
static long main_version_box_frame = NONE;

void main_version_box_drawn(
	void)
{
	main_version_box_frame = render.frame_index;
}

/* port: this build's version (build_identity_watermark), small and faint
in the bottom right corner, where the Xbox's build number was, clear of the
HUD: on the main menu's own screen (none of the screens it leads to, whose
button prompts are there), and in a game with display.version_watermark
while no menu is up */
static void main_version_watermark_render(
	void)
{
	extern char const *build_identity_watermark(void);
	extern int config_boolean(char const *name);
	extern boolean main_menu_is_active(void);
	/* (light grey, faint) */
	real_argb_color color = { 0.4f, 0.8f, 0.8f, 0.8f };
	long font_tag_index;
	rectangle2d bounds;
	boolean shown;

	if (main_menu_is_active())
		shown = main_version_box_frame == render.frame_index;
	else
		shown = config_boolean("display.version_watermark") && !ui_widgets_active();
	/* (port: not over the Shadowrun prototype's menus, which are its own:
	port/linux/game/shadowrun_mode.c) */
	{
		extern boolean shadowrun_mode_active(void);

		if (shadowrun_mode_active())
			shown = FALSE;
	}
#ifdef HALO_GUIDE
	{
		/* (the Delta Guide over it: hidden, not peeking out under its panel) */
		extern boolean guide_active(void);

		if (guide_active())
			shown = FALSE;
	}
#endif
	if (!shown)
		return;
	font_tag_index = tag_loaded(FONT_GROUP_TAG, "ui\\small_ui");
	if (font_tag_index == NONE)
		font_tag_index = hud_globals->messaging.single_player_font.index;
	if (font_tag_index == NONE)
		return;
	bounds = render.camera.window_bounds;
	bounds.x1 = (short)(bounds.x1 - 8);
	bounds.y0 = (short)(bounds.y1 - 22);
	bounds.y1 = (short)(bounds.y1 - 4);
	draw_string_set_format(NONE, _text_justification_right, 0);
	draw_string_set_color(&color);
	draw_string_set_font(font_tag_index);
	rasterizer_draw_string(&bounds, NULL, NULL, 0, build_identity_watermark());
}

void main_framerate_render(
	void)
{
	main_version_watermark_render();

	if (display_framerate)
	{
		long font_tag_index;

		font_tag_index = hud_globals->messaging.single_player_font.index;
		if (font_tag_index != NONE)
		{
			real frame_seconds;
			real frame_rate_real;
			long frame_rate;
			rectangle2d bounds;
#ifndef HALO_XBOX_CONSOLE
			/* room for three digits under C99 snprintf, which (unlike MSVC's
			_snprintf) keeps a byte of the count for the terminator */
			char frame_rate_string[8];
#else
			char frame_rate_string[4];
#endif

			bounds = render.camera.window_bounds;
#ifndef HALO_XBOX_CONSOLE
			/* The native ports draw at the display's refresh rate, up to
			hundreds of frames a second: show frames per second averaged over
			half a second, counting each frame once (split screen draws this
			once per view), with no 100 cap. */
			{
				static unsigned long counted_frame_start = 0;
				static real window_seconds = 0.0f;
				static long window_frames = 0;
				static long average_frame_rate = 0;

				if (main_globals.frame_start_milliseconds != counted_frame_start)
				{
					counted_frame_start = main_globals.frame_start_milliseconds;
					window_seconds += main_globals.seconds_elapsed;
					window_frames++;
					if (window_seconds >= 0.5f)
					{
						average_frame_rate = fast_ftol(window_frames / window_seconds);
						window_seconds = 0.0f;
						window_frames = 0;
					}
				}
				frame_rate = PIN(average_frame_rate, 0, 999);
				(void)frame_seconds;
				(void)frame_rate_real;
			}
#else
			frame_seconds = MAX(main_globals.seconds_elapsed, 0.01f);
			frame_rate_real = 1.0f / frame_seconds;
			frame_rate = fast_ftol(frame_rate_real);
			if (main_globals.vblank_interval_held)
				frame_rate = 60 / main_globals.vblank_interval_current;
#endif

			_snprintf(
				frame_rate_string,
				NUMBEROF(frame_rate_string) - 1,
				"%d",
				(short)frame_rate);
			frame_rate_string[NUMBEROF(frame_rate_string) - 1] = 0;
			bounds.x0 = (short)(bounds.x1 - 50);
			bounds.y0 = (short)(bounds.y1 - 50);
			draw_string_set_format(NONE, _text_justification_left, 0);
			draw_string_set_color(
				(short)frame_rate >= 30 ? global_real_argb_green : global_real_argb_red);
			draw_string_set_font(font_tag_index);
			rasterizer_draw_string(&bounds, NULL, NULL, 0, frame_rate_string);
#ifndef HALO_XBOX_CONSOLE
			/* port: the GPU memory under it, where the renderer reports it */
			if (main_framerate_memory[0])
			{
				bounds = render.camera.window_bounds;
				bounds.x0 = (short)(bounds.x1 - 160);
				bounds.x1 = (short)(bounds.x1 - 8);
				bounds.y0 = (short)(bounds.y1 - 34);
				draw_string_set_format(NONE, _text_justification_right, 0);
				draw_string_set_color(global_real_argb_white);
				rasterizer_draw_string(&bounds, NULL, NULL, 0, main_framerate_memory);
			}
#endif
		}
	}

	if (display_vblank_deltas)
	{
		long font_tag_index;

		font_tag_index = hud_globals->messaging.single_player_font.index;
		if (font_tag_index != NONE)
		{
			short index;
			rectangle2d bounds;
			char delta_string[4];

			bounds = render.camera.window_bounds;
			bounds.x0 = (short)(bounds.x1 - 50);
			bounds.y0 = (short)(bounds.y1 - 50);
			index = (short)((main_globals.vblank_flip_delta_index + 14) % 15);
			while (index != main_globals.vblank_flip_delta_index)
			{
				bounds.y0 -= 20;
				bounds.y1 -= 20;
				_snprintf(
					delta_string,
					NUMBEROF(delta_string) - 1,
					"%d",
					main_globals.vblank_flip_deltas[index]);
				delta_string[NUMBEROF(delta_string) - 1] = 0;
				draw_string_set_format(NONE, _text_justification_right, 0);
				draw_string_set_font(font_tag_index);
				draw_string_set_color(
					main_globals.vblank_flip_deltas[index] == 2
						? global_real_argb_white
						: global_real_argb_red);
				rasterizer_draw_string(&bounds, NULL, NULL, 0, delta_string);
				index = (short)((index + 14) % 15);
			}
		}
	}

	if (display_precache_progress && cache_files_precache_in_progress())
	{
		long font_tag_index;

		font_tag_index = hud_globals->messaging.single_player_font.index;
		if (font_tag_index != NONE)
		{
			real progress;
			long progress_percent;
			rectangle2d bounds;
			char progress_string[4];

			if (cache_files_precache_map_status(&progress) == 0)
			{
				real progress_percent_real;

				bounds = render.camera.window_bounds;
				progress_percent_real = progress * 100.0f;
				progress_percent = fast_ftol(progress_percent_real);
				_snprintf(
					progress_string,
					NUMBEROF(progress_string) - 1,
					"%d",
					(short)progress_percent);
				progress_string[NUMBEROF(progress_string) - 1] = 0;
				bounds.x0 = (short)(bounds.x1 - 50);
				bounds.y0 = (short)(bounds.y1 - 100);
				draw_string_set_format(NONE, _text_justification_left, 0);
				draw_string_set_color(global_real_argb_purple);
				draw_string_set_font(font_tag_index);
				rasterizer_draw_string(&bounds, NULL, NULL, 0, progress_string);
			}
		}
	}

	return;
}

/* port: the halt screen's facts (halt_facts.h), gathered once as the game
stops: no tag lookup, no allocation */
static struct halt_facts halt_screen_facts;
/* (the log's end read into it) */
static char halt_screen_log[8192];

static void halt_screen_gather(
	void)
{
	struct halt_facts *facts = &halt_screen_facts;
	char const *reason;
	char const *file;
	long line;
	FILE *log;

	csmemset(facts, 0, sizeof(*facts));
	reason = error_halt_place(&file, &line);
	csstrncpy(facts->reason, reason[0] ? reason : "No reason given.", sizeof(facts->reason) - 1);
	halt_facts_place(facts->place, (int)sizeof(facts->place), file, line);
	halt_facts_map(facts->map, (int)sizeof(facts->map), cache_file_loaded_map_name());
	if (stubbs_mode_active())
	{
		facts->mode = "Stubbs";
	}
	else if (mcc_cache_tags_loaded())
	{
		facts->mode = "MCC map";
	}
	else if (facts->map[0] && CACHE_FILE_TAGS_ARE_CE())
	{
		facts->mode = "Custom Edition map";
	}
	else
	{
		facts->mode = "Xbox map";
	}
	facts->build = port_build_identity();

	/* the log's end, as debug.txt has it (its addresses and home folder
	already taken out as the lines were written) */
	log = fopen(error_log_path(), "rb");
	if (log)
	{
		long size;
		long length = 0;

		fseek(log, 0, SEEK_END);
		size = ftell(log);
		if (size > 0)
		{
			fseek(log, size > (long)sizeof(halt_screen_log) ? size - (long)sizeof(halt_screen_log) : 0, SEEK_SET);
			length = (long)fread(halt_screen_log, 1, sizeof(halt_screen_log), log);
		}
		fclose(log);
		halt_facts_log_lines(facts, halt_screen_log, (int)length);
	}

	return;
}

/* the facts as text, for the game's terminal font (the screen without the
overlay) */
static char halt_screen_text[4096];

static void halt_screen_text_build(
	void)
{
	struct halt_facts const *facts = &halt_screen_facts;
	long length;
	long index;

	length = snprintf(halt_screen_text, sizeof(halt_screen_text),
		"The game stopped\r\n\r\n%s\r\n%s%sMap: %s%s%s%s\r\nBuild: %s\r\n\r\n",
		facts->reason, facts->place, facts->place[0] ? "\r\n" : "", facts->map[0] ? facts->map : "none",
		facts->map[0] ? " (" : "", facts->map[0] ? facts->mode : "", facts->map[0] ? ")" : "", facts->build);
	for (index = 0; index < facts->line_count && length > 0 && length < (long)sizeof(halt_screen_text); index++)
	{
		length += snprintf(halt_screen_text + length, sizeof(halt_screen_text) - (size_t)length, "%s\r\n",
			facts->lines[index]);
	}

	return;
}

/* port: a halt nobody sees (a run nobody watches, the dedicated server, a
halt on a thread that cannot draw): its facts in the log, and the game
ends with a failure, for what runs it to see. immediately: at once, once
the log has it, without exit()'s handlers (a halt off the window's thread,
where they could wait on locks the other threads hold) */
static void halt_screen_exit(
	boolean immediately)
{
	struct halt_facts const *facts = &halt_screen_facts;
	char line[600];

	snprintf(line, sizeof(line), "halt: %s%s%s (map %s, %s); exiting\r\n", facts->reason,
		facts->place[0] ? " at " : "", facts->place, facts->map[0] ? facts->map : "none", facts->mode);
	write_to_error_file(line, TRUE);
#ifdef HALO_CONSOLE_LOG_BUFFER
	error_log_flush();
#endif
	if (immediately)
	{
		/* (unistd.h's, and the C library's on Windows: this file is C89) */
		void _exit(int status);

		_exit(EXIT_FAILURE);
	}
	exit(EXIT_FAILURE);
}

void halt_and_catch_fire(
	void)
{
	short gamepad_index;
	long font_tag_index;
	struct scenario *scenario;
	struct rasterizer_frame_begin_parameters frame_parameters;
	struct rasterizer_window_begin_parameters window_parameters;
	boolean overlay_shown = FALSE;

#ifdef HALO_CONSOLE_HALT_TO_LAUNCHER
	{
		/* port: no screen to show the error on yet; the log has it
		(errors.c), and the console goes back to its launcher instead of
		stopping (the port's console_exit_to_launcher) */
		void console_log_backtrace(const char *why);
		void console_exit_to_launcher(void);

		console_log_backtrace("halted");
		console_exit_to_launcher();
	}
#endif
	if (!global_screenshot_count.halt_recursion_lock)
	{
		scenario = global_scenario_try_and_get();
		global_screenshot_count.halt_recursion_lock = TRUE;
		for (gamepad_index = 0; gamepad_index < MAXIMUM_GAMEPADS; gamepad_index++)
		{
			if (input_has_gamepad(gamepad_index))
			{
				input_set_gamepad_rumbler_state(
					gamepad_index,
					0,
					0);
			}
		}

		/* port: what stopped the game, for the screen */
		halt_screen_gather();
		halt_screen_text_build();
		{
			short choice = 0;
			boolean exit_immediately = FALSE;

#ifdef HALO_SERVER
			/* port: the dedicated server stops, so that what runs it sees
			the failure */
			choice = 2;
#endif
#ifdef HALO_GUIDE
			/* port: the menus' look and the ways out, when someone watches
			from the window's own thread (halt_screen.c); else the game
			ends */
			int platform_on_event_thread(void);

			switch (halt_screen_choose())
			{
			case HALT_SCREEN_SHOWN:
				choice = 1;
				break;
			case HALT_SCREEN_EXIT:
				choice = 2;
				exit_immediately = !platform_on_event_thread();
				break;
			default:
				break;
			}
#endif
			overlay_shown = choice == 1;
			if (choice == 2)
			{
				halt_screen_exit(exit_immediately);
			}
		}

		font_tag_index = NONE;
		if (!overlay_shown)
		{
			if (scenario)
			{
				font_tag_index = interface_get_tag_index(_interface_font_terminal);
			}
			if (!scenario || font_tag_index == NONE)
			{
				font_tag_index = tag_loaded(
					FONT_GROUP_TAG,
					"old tags\\internal system plain");
			}
		}

		while (TRUE)
		{
			rasterizer_reset_state();
			csmemset(&frame_parameters, 0, sizeof(frame_parameters));
			rasterizer_frame_begin(&frame_parameters);
			rasterizer_windows_begin();

			csmemset(&window_parameters, 0, sizeof(window_parameters));
			window_parameters.camera.position = *global_origin3d;
			window_parameters.camera.forward = *global_forward3d;
			window_parameters.camera.up = *global_up3d;
			window_parameters.camera.mirrored = FALSE;
			window_parameters.camera.vertical_field_of_view =
				2.0f * arctangent(
					0.75f * render_camera_get_adjusted_field_of_view_tangent(
						DEGREES_TO_RADIANS(80.0f)),
					1.0f);
			window_parameters.camera.z_near = rasterizer_globals.near_clip_distance;
			window_parameters.camera.viewport_bounds.x0 = 0;
#ifndef HALO_XBOX_CONSOLE
			window_parameters.camera.viewport_bounds.x1 = (short)halo_screen_width();
#else
			window_parameters.camera.viewport_bounds.x1 = 640;
#endif
			window_parameters.camera.viewport_bounds.y0 = 0;
			window_parameters.camera.viewport_bounds.y1 = 480;
			window_parameters.camera.z_far = rasterizer_globals.far_clip_distance;
			render_camera_build_frustum(
				&window_parameters.camera,
				NULL,
				&window_parameters.frustum,
				TRUE);
			window_parameters.rasterizer_target = 0;
			/* port: dark, as the menus' backdrop, rather than the Xbox's blue */
			window_parameters.fog.atmospheric_color = *global_real_rgb_black;
			window_parameters.fog.atmospheric_maximum_distance = 0.0f;
			window_parameters.fog.atmospheric_minimum_distance = 0.0f;
			window_parameters.fog.planar_mode = 0;
			render.camera = window_parameters.camera;
			rasterizer_window_begin(&window_parameters);

			if (!overlay_shown && font_tag_index != NONE)
			{
				point2d cursor = { 0, 0 };
				rectangle2d bounds = rasterizer_globals.reserved04.frame_bounds;

				/* (inset from the screen's edges, as a television may cut
				them) */
				bounds.x0 += 24;
				bounds.y0 += 24;
				draw_string_set_draw_mode(
					font_tag_index,
					NONE,
					0,
					0,
					global_real_argb_white);
				draw_string_set_tab_stops(NULL, 0);
				draw_string_set_color(global_real_argb_white);
				rasterizer_draw_string(
					&bounds,
					NULL,
					&cursor,
					-4,
					halt_screen_text);
			}
#ifdef HALO_GUIDE
			if (overlay_shown)
			{
				halt_screen_frame(&halt_screen_facts);
			}
#endif

			rasterizer_transparent_geometry_draw(TRUE);
			rasterizer_transparent_geometry_draw(FALSE);
			rasterizer_debug_draw();
			rasterizer_window_end();
			rasterizer_windows_end();
			rasterizer_frame_end();
			rasterizer_present(NULL, NULL);
			/* port: the controllers read too, for the overlay's ways out */
			if (overlay_shown)
			{
				input_frame_begin();
			}
			input_update();
			if (overlay_shown)
			{
				input_frame_end();
			}
		}
	}

	exit(0);
	return;
}

void main_loop_of_death(
	void)
{
	while (TRUE)
	{
		input_frame_begin();
		input_update();
		shell_idle();
		event_manager_update();
		telnet_console_process();
		process_ui_widgets();
		main_pregame_render();
		main_rasterizer_throttle();
		main_present_frame();
		input_frame_end();
	}

	return;
}

static void main_game_render(
	double time_delta_since_tick_sec)
{
	boolean force_single_screen;
	long window_index;
	struct render_window *window;
	struct observer_result const *observer;
	long player_window_count;
	long window_count;
	short last_local_player_index;

	MAIN_STAGE("render: lock_global_random_seed");
	lock_global_random_seed();
	MAIN_STAGE("render: collision_log_continue_period");
	collision_log_continue_period(TRUE);
	MAIN_STAGE("render: sound_render");
	HALO_PERF_BEGIN(_halo_perf_sound);
	HALO_PERF_BEGIN(_halo_perf_render_sound);
	sound_render();
	HALO_PERF_END(_halo_perf_render_sound);
	HALO_PERF_END(_halo_perf_sound);
	force_single_screen = game_engine_force_single_screen();
	last_local_player_index = NONE;

	window_count = PIN(local_player_count(), 1, MAXIMUM_LOCAL_PLAYERS);
	player_window_count = window_count;
	if (force_single_screen || cinematic_in_progress())
	{
		window_count = 1;
		player_window_count = 1;
	}

	for (window_index = 0; window_index < player_window_count; window_index++)
	{
		window = &global_screenshot_count.windows[window_index];
		observer = NULL;

		MAIN_STAGE("render: compute_window_bounds");
		compute_window_bounds(
			window_index,
			player_window_count,
			&window->rasterizer_camera.viewport_bounds,
			&window->rasterizer_camera.window_bounds);
		if (force_single_screen)
		{
			window->local_player_index = NONE;
		}
		else if (window_index < window_count)
		{
			if (!rasterizer_debug_options.force_all_player_views_to_default_player ||
				last_local_player_index == NONE)
			{
				if (game_connection() == _game_connection_film_playback)
				{
					last_local_player_index = 0;
				}
				else
				{
					MAIN_STAGE("render: local_player_get_next");
					last_local_player_index = local_player_get_next(last_local_player_index);
				}
			}

			window->local_player_index = last_local_player_index;
			MAIN_STAGE("render: observer_get_camera");
			observer = observer_get_camera(window->local_player_index);
			MAIN_STAGE("render: render_interpolation_camera");
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
			observer = render_interpolation_camera(window->local_player_index, observer);
#endif
			/* port: Chimera scripts' "precamera" (lua_scripting.h), the
			first view's camera, as Chimera has one: a copy, as they change
			it, drawn this frame alone */
			if (window_index == 0 && observer && lua_scripting_precamera_wanted())
			{
				static struct observer_result lua_camera;

				lua_camera = *observer;
				lua_scripting_precamera(&lua_camera.position.x, &lua_camera.field_of_view, &lua_camera.forward.i,
					&lua_camera.up.i);
				observer = &lua_camera;
			}
		}
		else
		{
			window->local_player_index = NONE;
		}

		MAIN_STAGE("render: set_window_camera_values");
		set_window_camera_values(window, observer);
		window->console_window = FALSE;
	}

	window = &global_screenshot_count.windows[player_window_count];
	MAIN_STAGE("render: compute_window_bounds");
	compute_window_bounds(
		0,
		1,
		&window->rasterizer_camera.viewport_bounds,
		&window->rasterizer_camera.window_bounds);
	window->local_player_index = NONE;
	window->console_window = TRUE;
	MAIN_STAGE("render: set_window_camera_values");
	set_window_camera_values(window, NULL);

	if (global_screenshot_count.count <= 0)
	{
		MAIN_STAGE("render: render_frame");
		render_frame(
			global_screenshot_count.windows,
			player_window_count + 1,
			NULL,
			NULL,
			main_globals.movie,
			(real)time_delta_since_tick_sec);
	}
	else
	{
		MAIN_STAGE("render: screenshot_render");
		screenshot_render(global_screenshot_count.windows);
	}

	MAIN_STAGE("render: collision_log_end_period");
	collision_log_end_period();
	MAIN_STAGE("render: unlock_global_random_seed");
	unlock_global_random_seed();
	return;
}

void main_loop(
	void)
{
	boolean render_frame;
	long connection;

	if (!game_in_editor())
	{
		MAIN_STAGE("csstrncpy");
		csstrncpy(main_globals.soloplayer_map_name, "levels\\b30\\b30", NUMBEROF(main_globals.soloplayer_map_name)-1);
		main_globals.soloplayer_map_name[NUMBEROF(main_globals.soloplayer_map_name)-1] = '\0';
	}

	main_globals.want_to_be_at_main_menu = !game_in_editor();
	main_globals.switch_to_structure_bsp_index = NONE;
	main_globals.halt_time_scale = TRUE;

	MAIN_STAGE("console_initialize");
	console_initialize();
	MAIN_STAGE("debug_keys_initialize");
	debug_keys_initialize();
	MAIN_STAGE("game_initialize");
	game_initialize();
	MAIN_STAGE("console_startup");
	console_startup();
	MAIN_STAGE("main_setup_connection");
	main_setup_connection();
	MAIN_STAGE("main_initialize_time");
	main_initialize_time();

	while (TRUE)
	{
#ifdef HALO_CONSOLE_BRINGUP_LOG
		/* port: the loop's pulse in the port's log (the console developer
		tools) */
		{
			extern void console_main_loop_tick(void);

			MAIN_STAGE("console_main_loop_tick (the port's log)");
			console_main_loop_tick();
		}
#endif
#ifdef HALO_XBOX_CONSOLE
		/* port: the loop counted for the bring-up watchdog (port/xbox/src/xbox_port.c);
		the game list fetched once at the start, on a thread of its own, and
		logged when it comes (port/xbox/src/xbox_game_list.c) */
		{
			extern volatile unsigned long xbox_main_loops;
			extern void xbox_watchdog_start(void);
			extern void xbox_game_list_request(void);
			extern void xbox_game_list_update(void);

			if (!xbox_main_loops)
			{
				xbox_watchdog_start();
				xbox_game_list_request();
			}
			xbox_main_loops++;
			xbox_game_list_update();
			{
				/* (a memory class message, once the main menu is up:
				port/xbox/src/xbox_memory.c) */
				extern void xbox_memory_update(void);
				/* (and the stack's deepest: port/xbox/src/xbox_stack.c) */
				extern void xbox_stack_update(void);

				xbox_memory_update();
				xbox_stack_update();
			}
			{
				/* (other threads' lines into debug.txt: internet play's) */
				extern void xbox_log_flush(void);

				xbox_log_flush();
			}
		}
#endif
#ifdef HALO_CONSOLE_LOG_BUFFER
		/* port: debug.txt's waiting lines, once a second (errors.c) */
		error_log_update();
#endif
		if (!game_in_editor())
		{
			if (main_globals.switch_to_structure_bsp_index!=NONE)
			{
				MAIN_STAGE("main_switch_to_structure_bsp_private");
				main_switch_to_structure_bsp_private();
			}

			if (main_globals.lost_map)
			{
				MAIN_STAGE("main_lost_map_private");
				main_lost_map_private();
			}

			if (main_globals.won_map)
			{
				MAIN_STAGE("main_won_map_private");
				main_won_map_private();
			}

			/* port: the co-op host's RESTART LEVEL: everyone back to the lobby
			on the same level (network_server_manager.c) */
			if (main_coop_restart_requested)
			{
				main_coop_restart_requested = FALSE;
				if (main_coop_host())
					network_game_server_port_cooperative_restart();
			}

			if (main_globals.respawn)
			{
				MAIN_STAGE("main_respawn_private");
				main_respawn_private();
			}

			if (main_globals.save_map_completed)
			{
				MAIN_STAGE("main_saving_map_private");
				main_saving_map_private();
			}

			if (main_globals.defer_map_change)
			{
				MAIN_STAGE("main_change_map_name");
				main_change_map_name();
			}

			if (main_globals.revert_map)
			{
				MAIN_STAGE("main_revert_map_private");
				main_revert_map_private();
			}

			if (main_globals.skip_cinematic)
			{
				MAIN_STAGE("main_skip_cinematic_private");
				main_skip_cinematic_private();
			}

			if (main_globals.reset_map)
			{
				MAIN_STAGE("main_reset_map_private");
				main_reset_map_private();
			}

			if (main_globals.save_core)
			{
				MAIN_STAGE("main_save_core_private");
				main_save_core_private();
			}

			if (main_globals.load_core)
			{
				MAIN_STAGE("main_load_core_private");
				main_load_core_private();
			}

			if (main_globals.want_to_be_at_main_menu)
			{
				MAIN_STAGE("main_menu_load");
				main_menu_load();
			}

			if (main_globals.load_last_solo_level)
			{
				MAIN_STAGE("main_load_last_solo_map");
				main_load_last_solo_map();
			}

			if (main_globals.run_xdemos)
			{
				MAIN_STAGE("main_run_demos_private");
				main_run_demos_private();
			}

			if (main_globals.skip)
			{
				MAIN_STAGE("main_skip_private");
				main_skip_private();
			}

			if (main_globals.queue_map)
			{
				MAIN_STAGE("main_queue_map_private");
				main_queue_map_private();
			}
		}
		else if (main_globals.reset_map)
		{
			MAIN_STAGE("main_reset_map_private");
			main_reset_map_private();
		}

		MAIN_STAGE("profile_frame_start");
		profile_frame_start();
		MAIN_STAGE("input_frame_begin");
		input_frame_begin();
		MAIN_STAGE("input_update");
		input_update();
#ifndef HALO_XBOX_CONSOLE
		/* port: the console's controller B and Back, and the controllers
		left alone while it is open (console.c) */
		console_input_update();
#endif
		MAIN_STAGE("input_abstraction_update");
		input_abstraction_update();
		MAIN_STAGE("shell_idle");
		shell_idle();
		MAIN_STAGE("event_manager_update");
		event_manager_update();
		MAIN_STAGE("telnet_console_process");
		telnet_console_process();

		if (!shell_application_is_paused())
		{
			render_frame = TRUE;

#ifndef HALO_XBOX_CONSOLE
			/* automated system link tests (port/linux/game/network_test.c) */
			MAIN_STAGE("network_test_update");
			network_test_update(main_globals.main_menu_scenario_loaded, main_globals.seconds_elapsed);
			/* changing teams during a game (port/linux/game/team_change.c) */
			team_change_update(); SERVER_BOTS(server_bots_frame();)
			/* port: the Shadowrun game type's Delta Peer messages, once, in
			Shadowrun mode only (port/linux/game/shadowrun_network.c) */
			shadowrun_network_register();
			shadowrun_network_frame();
#endif
#if HALO_MPBOTS
			/* the multiplayer bots joining and leaving a split screen game's
			lobby (port/linux/game/mpbots_lobby.c) */
			MAIN_STAGE("mpbots_lobby_update");
			mpbots_lobby_update();
#endif
#ifdef HALO_GAME_BROWSER
			/* the host's rules for its players' extras (port/linux/game/host_rules.c) */
			host_rules_update();
			/* a party kept on one team in games this machine hosts
			(port/linux/game/party_teams.c) */
			party_teams_update();
			/* map sharing's host (port/linux/game/map_share_host.c) */
			MAIN_STAGE("map_share_update");
			map_share_update();
#endif
#ifdef HALO_HOST_MAP_DOWNLOADS
			/* a player's download of a map from the host, whatever screen is
			up (port/linux/game/browser_screen.c) */
			MAIN_STAGE("browser_screen_host_download_update");
			browser_screen_host_download_update();
#endif
#ifdef HALO_CUSTOM_EDITION
			/* what a Custom Edition or HaloMD map's loading left to tell the
			player (port/linux/game/ce_resources.c) */
			MAIN_STAGE("ce_resources_update");
			ce_resources_update();
#endif
#ifdef HALO_PORT_CHAT
			/* text chat (port/linux/game/chat.c; on a console, its client's
			part) */
			MAIN_STAGE("chat_update");
			chat_update();
#endif
#if defined(HALO_LUA) && !defined(HALO_SERVER)
			/* the scripts' rcon: the host's lines to the Chimera scripts
			(port/linux/game/script_rcon.c; a dedicated server's, from its
			scripts' frame) */
			MAIN_STAGE("script_rcon_update");
			script_rcon_update();
#endif
#ifdef HALO_PORT_VOICE
			/* voice chat (port/linux/game/voice_game.c; a dedicated server
			relays it) */
			MAIN_STAGE("voice_update");
			voice_game_update();
#endif
			/* the audio probe's scripted recording (port/linux/game/audio_probe.c),
			on the consoles too */
			MAIN_STAGE("audio_probe_update");
			audio_probe_update(main_globals.main_menu_scenario_loaded, main_globals.seconds_elapsed);
			/* port: a frame of a network game that took seconds (a hitch,
			a stall of the renderer) noted in debug.txt, nothing having been
			sent or read meanwhile: why a machine timed out of a game, or
			another lost it, can then be read */
			{
				static unsigned long previous_network_frame_milliseconds;
				unsigned long now = system_milliseconds();

				if ((main_globals.connection==_game_connection_network_client ||
					main_globals.connection==_game_connection_network_server) && game_in_progress() &&
					previous_network_frame_milliseconds &&
					now-previous_network_frame_milliseconds>=LONG_NETWORK_FRAME_MILLISECONDS)
				{
					error(_error_silent, "a frame of %lu ms in a network game (nothing sent or read meanwhile)",
						now-previous_network_frame_milliseconds);
				}
				previous_network_frame_milliseconds = now;
			}
			HALO_PERF_BEGIN(_halo_perf_network);
			/* port: a Custom Edition server's game (ce_session.c, off unless
			network.ce_servers): its own connection, pumped here; the game's
			own network client sits it out (it would take the connection back) */
#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)
			ce_session_update();
#endif
			connection = main_globals.connection;
			if (MAIN_CE_SESSION_ACTIVE())
			{
			}
			else if (connection==_game_connection_network_client)
			{
				if (!network_game_client_start_frame())
				{
					display_error_when_main_menu_loaded(6);
					error(_error_silent, "the game host went down");
					MAIN_STAGE("network_game_abort");
					network_game_abort();
				}
			}
			else if (connection==_game_connection_network_server)
			{
				if (!network_game_client_start_frame())
				{
					display_error_when_main_menu_loaded(1);
					error(_error_silent, "the game host went down");
					MAIN_STAGE("network_game_abort");
					network_game_abort();
				}
				else if (!network_game_server_start_frame())
				{
					display_error_when_main_menu_loaded(1);
					error(_error_silent, "the game host went down");
					MAIN_STAGE("network_game_abort");
					network_game_abort();
				}
			}
			else if (connection==_game_connection_film_playback)
			{
				break;
			}
			HALO_PERF_END(_halo_perf_network);

			MAIN_STAGE("main_update_time");
			main_update_time();
			MAIN_STAGE("process_ui_widgets");
			process_ui_widgets();
#ifdef HALO_GAME_BROWSER
			{
				/* the dedicated server's director (port/linux/host/dedicated.c); the
				game list's probe (port/linux/host/probe.c); the game list's confirmed
				players (port/linux/game/game_list_claims.c) and statistics
				recorder (port/linux/game/game_stats.c); the game on Discord
				(port/linux/game/discord_game.c) */
				void dedicated_server_update(void);
				void probe_update(void);
				void game_list_claims_update(void);
				void discord_game_update(void);

				MAIN_STAGE("dedicated_server_update");
				dedicated_server_update();
				MAIN_STAGE("probe_update");
				probe_update();
				MAIN_STAGE("game_list_claims_update");
				game_list_claims_update();
				discord_game_update();
			}
#endif
#ifdef HALO_PORT_GAME_REPORTS
			{
				/* the statistics recorder and a joined game's report
				(port/linux/game/game_stats.c): the desktop builds' game
				list, or a console's reports (port/console/reports) */
				void game_stats_update(void);

				MAIN_STAGE("game_stats_update");
				game_stats_update();
			}
#endif
			MAIN_STAGE("bink_playback_update");
			bink_playback_update();

			/* port: not End or Escape, the Xbox devkit keyboard's way out of a
			game: here the keys reach the game only through the console and text
			fields, where they are keys of their own (Escape closes the console),
			and a map reset from them took down the main menu or froze a game */
			if (editor_should_exit())
			{
				MAIN_STAGE("main_movie_stop");
				main_movie_stop();

				if (!game_engine_running())
				{
					MAIN_STAGE("main_reset_map");
					main_reset_map();
				}
			}

			if (game_in_progress())
			{
				MAIN_STAGE("terminal_update");
				terminal_update();

				if (!console_update() || main_globals.connection!=_game_connection_local)
				{
					MAIN_STAGE("debug_keys_update");
					/* port: not on SPV3's maps (F6 erases every actor; cheats.c's
					cheats_refused_on_map) */
					if (!cheats_refused_on_map())
						debug_keys_update();
					MAIN_STAGE("cheats_update");
					cheats_update();
					MAIN_STAGE("player_control_update");
					player_control_update((real)main_globals.halt_time_scale*main_globals.seconds_elapsed);

					HALO_PERF_BEGIN(_halo_perf_network);
					connection = main_globals.connection;
					if (connection>_game_connection_local && connection<=_game_connection_network_server && !MAIN_CE_SESSION_ACTIVE() &&
						!network_game_client_end_frame())
					{
						display_error_when_main_menu_loaded(1);
						MAIN_STAGE("network_game_abort");
						network_game_abort();
					}
					HALO_PERF_END(_halo_perf_network);

					MAIN_STAGE("game_time_update");
					game_time_update((real)main_globals.halt_time_scale*main_globals.seconds_elapsed);

					render_frame = main_globals.main_menu_scenario_loaded ||
						(main_globals.halt_time_scale &&
							(game_time_get_paused() || game_time_get_elapsed()>0 || game_time_get_speed()<1.0f));
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
					/* frames between ticks too (render_interpolation.c) */
					if (halo_interpolation_enabled())
						render_frame = main_globals.main_menu_scenario_loaded || main_globals.halt_time_scale;
#endif
					render_frame &= !game_engine_running() || game_time_get()>=3;

					/* port: a structure bsp switch that failed left no bsp and
					the main menu on its way (scenario_switch_structure_bsp):
					nothing is drawn, and the camera and Forge's monitor don't
					move, in a bsp that isn't there (game_time_update runs no
					tick either) */
					if (!global_structure_bsp_try_and_get())
						render_frame = FALSE;

					MAIN_STAGE("collision_log_continue_period");
					collision_log_continue_period(1);
					if (global_structure_bsp_try_and_get())
					{
					MAIN_STAGE("director_update");
					director_update((real)main_globals.halt_time_scale*main_globals.seconds_elapsed);
					MAIN_STAGE("observer_update");
					observer_update((real)main_globals.halt_time_scale*main_globals.seconds_elapsed);
#ifndef HALO_CONSOLE_NO_FORGE
					/* (port: Forge's monitor: what it holds goes where the
					camera just went, before the tick starts;
					port/linux/game/forge.c) */
					{
						void forge_update(void);

						forge_update();
					}
#endif
					}
					MAIN_STAGE("collision_log_end_period");
					collision_log_end_period();
					MAIN_STAGE("game_engine_update_non_deterministic");
					game_engine_update_non_deterministic((real)main_globals.halt_time_scale*main_globals.seconds_elapsed);
				}

				if (main_globals.saving_map)
				{
					MAIN_STAGE("main_save_map_private");
					main_save_map_private();
				}

				if (render_frame && !debug_no_drawing)
				{
					MAIN_STAGE("profile_render_start");
					profile_render_start();
					MAIN_STAGE("render_interpolation_frame_begin");
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
					render_interpolation_frame_begin();
					MAIN_STAGE("main_game_render");
					HALO_PERF_BEGIN(_halo_perf_render);
					main_game_render((double)main_globals.seconds_elapsed);
					HALO_PERF_END(_halo_perf_render);
					MAIN_STAGE("render_interpolation_frame_end");
					render_interpolation_frame_end();
					MAIN_STAGE("profile_render_end");
#else
					HALO_PERF_BEGIN(_halo_perf_render);
					main_game_render((double)main_globals.seconds_elapsed);
					HALO_PERF_END(_halo_perf_render);
#endif
					/* port: the lights the Light effects changed for the
					frame put back before the next tick reads them
					(port/linux/game/plasma_lighting.c) */
					plasma_lighting_frame_end();
					profile_render_end();
				}
			}
			else
			{
				MAIN_STAGE("profile_render_start");
				profile_render_start();
				MAIN_STAGE("main_pregame_render");
				HALO_PERF_BEGIN(_halo_perf_render);
				main_pregame_render();
				HALO_PERF_END(_halo_perf_render);
				MAIN_STAGE("profile_render_end");
				profile_render_end();
			}

			MAIN_STAGE("main_rasterizer_throttle");
			HALO_PERF_BEGIN(_halo_perf_vsync_wait);
			main_rasterizer_throttle();
			HALO_PERF_END(_halo_perf_vsync_wait);

			if (render_frame && !debug_no_drawing)
			{
				MAIN_STAGE("main_present_frame");
				HALO_PERF_BEGIN(_halo_perf_present);
				main_present_frame();
				HALO_PERF_END(_halo_perf_present);
			}
		}

		MAIN_STAGE("input_frame_end");
		input_frame_end();
		MAIN_STAGE("profile_frame_end");
		profile_frame_end();
		HALO_PERF_FRAME();
		MAIN_STAGE("main_frame_rate_debug");
		main_frame_rate_debug();

		if (main_globals.restart_time)
		{
			main_globals.restart_time = FALSE;
			MAIN_STAGE("main_reset_time");
			main_reset_time();
			main_globals.halt_time_scale = TRUE;
		}
	}

	error(_error_silent, "end of saved film");
	MAIN_STAGE("main_exit");
	main_exit();

	return;
}

/* ---------- private code */
