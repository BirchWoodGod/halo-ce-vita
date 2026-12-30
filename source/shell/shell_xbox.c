/*
SHELL_XBOX.C

symbols in this file:
00180A00 0060:
	_shell_platform_initialize (0000)
00180A60 0010:
	_shell_platform_verify (0000)
00180A70 0010:
	_shell_platform_dispose (0000)
00180A80 0010:
	_shell_screen_pause (0000)
00180A90 0010:
	_shell_get_command_line (0000)
00180AA0 0010:
	_shell_idle (0000)
00180AB0 00d0:
	_fuck_code_in_the_eye (0000)
00180B80 0090:
	_main (0000)
002A0A78 0007:
	??_C@_06GAOAIMNN@xdemo?5?$AA@ (0000)
002A0A80 0007:
	??_C@_06PFFNFMJI@XDEMOS?$AA@ (0000)
002A0A88 000c:
	_rdata_002a0a88 (0000)
004C08A8 0008:
	_bss_004c08a8 (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries_windows.h"
#include "shell.h"
#include "physical_memory_map.h"
#include "main.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "stubbs_campaign.h" /* port: port/linux/game/stubbs_campaign.c */
#include "spv3_mode.h" /* port: port/linux/game/spv3_mode.c */
#include "shadowrun_mode.h" /* port: port/linux/game/shadowrun_mode.c */
#include "opensauce.h" /* port: port/linux/game/opensauce_map.c */

/* ---------- prototypes */

static void fuck_code_in_the_eye(
	void);

/* ---------- globals */

static char faked_xbox_command_line[8] = { 0 };

/* ---------- public code */

boolean shell_platform_initialize(
	void)
{
	LAUNCH_DATA launch_data;
	DWORD launch_data_type;

	if (!XGetLaunchInfo(&launch_data_type, &launch_data) &&
		launch_data_type == LDT_TITLE &&
		!csstrcmp((const char *)launch_data.Data, "XDEMOS"))
	{
		csstrncat(faked_xbox_command_line, "xdemo ", NUMBEROF(faked_xbox_command_line) - 1);
		faked_xbox_command_line[NUMBEROF(faked_xbox_command_line) - 1] = '\0';
	}

	return TRUE;
}

void
shell_platform_verify(
	void)
{
	physical_memory_verify();

	return;
}

void
shell_platform_dispose(
	void)
{
	return;
}

void
shell_screen_pause(
	boolean paused)
{
	return;
}

const char *shell_get_command_line(
	void)
{
	return faked_xbox_command_line;
}

void
shell_idle(
	void)
{
	return;
}

#ifdef HALO_XBOX_CONSOLE
/* port: the start, step by step, in debug.txt before the game's own log is
up (port/xbox/src/xbox_memory.c) */
void xbox_memory_startup(void);
void xbox_stack_startup(void);
void xbox_boot_log(char const *format, ...);
unsigned long xbox_memory_free(void);
void xbox_memory_log_point(const char *where);
#endif

int main(
	void)
{
#ifdef HALO_XBOX_CONSOLE
	boolean preinitialized;
#endif

	/* port: the modes' hooks in the map code, before anything lists or
	opens a map, on every build: SPV3's, OpenSauce's and Stubbs', asked in
	that order (port/linux/include/map_kind.h) */
	spv3_mode_register();
	opensauce_map_register();
	stubbs_mode_register();
	/* port: Shadowrun's, last */
	shadowrun_mode_register();

#ifdef HALO_XBOX_CONSOLE
	xbox_memory_startup();
	/* (the stack's use, measured from here: port/xbox/src/xbox_stack.c) */
	xbox_stack_startup();
	fuck_code_in_the_eye();
	preinitialized = rasterizer_preinitialize__fill_you_up_with_the_devils_cock();
	xbox_boot_log("direct3d: the first device %s, %lu KB free", preinitialized ? "made and let go" : "FAILED",
		xbox_memory_free() >> 10);
	physical_memory_allocate();
#else
	fuck_code_in_the_eye();
	rasterizer_preinitialize__fill_you_up_with_the_devils_cock();
	physical_memory_allocate();
	/* port: Stubbs mode's, SPV3 mode's and Shadowrun mode's profiles and
	saved games in a folder of their own, before the game opens any of its
	files (port/linux/game/stubbs_campaign.c, spv3_mode.c, shadowrun_mode.c) */
	if (stubbs_mode_active())
		stubbs_campaign_initialize();
	spv3_mode_initialize_saves();
	shadowrun_mode_initialize_saves();
#endif

	__try
	{
		if (shell_initialize())
		{
#ifdef HALO_XBOX_CONSOLE
			xbox_boot_log("started: %lu KB free at the main loop", xbox_memory_free() >> 10);
			xbox_memory_log_point("the main loop");
#endif
			main_loop();
			shell_dispose();
#ifdef HALO_CONSOLE_LOG_BUFFER
			error_log_flush();
#endif
		}
#ifdef HALO_XBOX_CONSOLE
		else
		{
			xbox_boot_log("shell_initialize FAILED (Direct3D or the sound: the lines above), %lu KB free",
				xbox_memory_free() >> 10);
		}
#elif !defined(HALO_SERVER) && !defined(HALO_CONSOLE)
		else
		{
			/* port: the start failed (Direct3D or the sound: debug.txt
			says which): said to the player, and the run ends with a
			failure for what started it, rather than quitting with no
			window and success (sdl_platform.c; the consoles' platforms
			have their own way back) */
			void platform_start_failed(void);

			platform_start_failed();
			return EXIT_FAILURE;
		}
#endif
	}
	__except (generic_exception_filter(GetExceptionCode(), GetExceptionInformation()))
	{
#ifdef HALO_CONSOLE_LOG_BUFFER
		error_log_flush();
#endif
		halt_and_catch_fire();
	}

	return EXIT_SUCCESS;
}

/* ---------- private code */

static void
fuck_code_in_the_eye(
	void)
{
	DWORD flOldProtect;
	PDM_WALK_MODSECT walk_modsect;
	DMN_SECTIONLOAD section_load;
	PDM_WALK_MODULES walk_modules;
	DMN_MODLOAD module_load;

	walk_modsect = NULL;
	walk_modules = NULL;

	while (DmWalkLoadedModules(&walk_modules, &module_load) != XBDM_ENDOFLIST)
	{
		walk_modsect = NULL;

		while (DmWalkModuleSections(&walk_modsect, module_load.Name, &section_load) != XBDM_ENDOFLIST)
		{
			if (fuck_code_in_the_eye > section_load.BaseAddress &&
				fuck_code_in_the_eye < (void *)((char *)section_load.BaseAddress + section_load.Size))
			{
				VirtualProtect(section_load.BaseAddress, section_load.Size, PAGE_READONLY, &flOldProtect);
				DmCloseModuleSections(walk_modsect);

				break;
			}
		}
	}

	return;
}
