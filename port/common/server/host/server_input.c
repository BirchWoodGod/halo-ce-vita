/*
SERVER_INPUT.C

The dedicated server's controllers (server/README.md), in place of
xinput_sdl.c: no player sits at the machine. As the game's dedicated mode
has under SDL's dummy drivers, the first port holds a controller that never
moves (its state all zeros), and the debug keyboard is there but never types;
no other port has one. Reading the first controller, every frame, is also
when the platform layer pumps its events (server_platform.c), as
xinput_sdl.c does.
*/

#include "platform.h"
#include "sdl_platform.h"

#include <stdio.h>
#include <string.h>

#define PORT_COUNT 4

XPP_DEVICE_TYPE XDEVICE_TYPE_GAMEPAD_TABLE;
XPP_DEVICE_TYPE XDEVICE_TYPE_MEMORY_UNIT_TABLE;
XPP_DEVICE_TYPE XDEVICE_TYPE_DEBUG_KEYBOARD_TABLE;

struct controller
{
	BOOL open;
};

static struct controller controllers[PORT_COUNT];
static struct controller keyboard_device;
static DWORD reported_gamepads;
static BOOL reported_keyboard;

/* ---------- the keyboard and mouse's (none) */

int halo_linux_mouse_look(short gamepad_index, float *yaw, float *pitch)
{
	(void)gamepad_index;
	*yaw = 0.0f;
	*pitch = 0.0f;
	return FALSE;
}

int halo_linux_mouse_aiming(short gamepad_index)
{
	(void)gamepad_index;
	return FALSE;
}

#ifdef HALO_HALO2
/* (Halo 3's loading screen's date egg asks whether both sticks are clicked
in, xinput_sdl.c's on the game: no one is at a server's controllers) */
int halo_stick_clicks_held(void)
{
	return FALSE;
}
#endif

/* the debug camera's mouse and keyboard (director.c): none */
int halo_linux_debug_camera_input(short gamepad_index, int free_camera, int *up, int *down, int *switch_key,
	float *wheel)
{
	(void)gamepad_index;
	(void)free_camera;
	*up = FALSE;
	*down = FALSE;
	*switch_key = FALSE;
	*wheel = 0.0f;
	return FALSE;
}

int platform_input_scheme(void)
{
	return 0;
}

int platform_prompt_scheme(void)
{
	return 0;
}

void platform_text_typing(int typing)
{
	(void)typing;
}

void platform_chat_typing(int typing)
{
	(void)typing;
}

int platform_chat_escape(void)
{
	return 0;
}

void platform_text_field(int typing)
{
	(void)typing;
}

/* (no gamepad of a player's: the menus' screens never open here) */
int platform_gamepad_count(void)
{
	return 0;
}

int platform_gamepad_describe(int index, char *name, size_t size)
{
	(void)index;
	if (size)
		name[0] = 0;
	return -1;
}

/* (player 1's controller, for ADD PLAYERS: the server has no players' own) */
void platform_gamepad_make_first(int port)
{
	(void)port;
}

void platform_gamepad_first_reset(void)
{
}

int halo_input_from_name(const char *name)
{
	(void)name;
	return -1;
}

void halo_input_name(int input, char *name, size_t size)
{
	(void)input;
	if (size)
		name[0] = 0;
}

void halo_input_shown_name(const char *binding, char *shown, size_t size)
{
	if (size)
		snprintf(shown, size, "%s", binding);
}

unsigned long halo_keyboard_actions(short controller_index)
{
	(void)controller_index;
	return 0;
}

/* (the number keys: the server has no keyboard) */
unsigned long halo_keyboard_number_keys(void)
{
	return 0;
}

/* (B and the menus' back keys: the server has no keyboard) */
unsigned long halo_keyboard_game_menu_keys(void)
{
	return 0;
}

/* (the main menu's letters: the server has no keyboard) */
unsigned long halo_keyboard_menu_letters(void)
{
	return 0;
}

int halo_keyboard_prompts(void)
{
	return 0;
}

#ifdef HALO_HALO2
int halo_keyboard_prompts_player(int local_player_index)
{
	(void)local_player_index;
	return 0;
}
#endif

int halo_keyboard_action_shown(int action, char *shown, unsigned long size)
{
	(void)action;
	if (size)
		shown[0] = 0;
	return 0;
}

/* Forge's monitor's keys (port/common/modes/forge/game/forge.c, which the server builds
with the rest of port/linux/game): a server has no keyboard */
unsigned long halo_forge_keys(void)
{
	return 0;
}

int halo_forge_key_shown(int key, char *shown, unsigned long size)
{
	(void)key;
	if (size)
		shown[0] = 0;
	return 0;
}

void test_input_hold_action(int hold)
{
	(void)hold;
}

void test_input_hold_melee(int hold)
{
	(void)hold;
}

void test_input_hold_fire(int hold)
{
	(void)hold;
}

/* ---------- XAPI */

VOID WINAPI XInitDevices(DWORD preallocation_type_count, PXDEVICE_PREALLOC_TYPE preallocation_types)
{
	(void)preallocation_type_count;
	(void)preallocation_types;
	platform_sdl_initialize();
}

BOOL WINAPI XGetDeviceChanges(PXPP_DEVICE_TYPE device_type, PDWORD insertions, PDWORD removals)
{
	*insertions = 0;
	*removals = 0;
	if (device_type == XDEVICE_TYPE_GAMEPAD)
	{
		*insertions = XDEVICE_PORT0_MASK & ~reported_gamepads;
		reported_gamepads = XDEVICE_PORT0_MASK;
	}
	else if (device_type == XDEVICE_TYPE_DEBUG_KEYBOARD && !reported_keyboard)
	{
		*insertions = 1;
		reported_keyboard = TRUE;
	}
	return *insertions || *removals;
}

HANDLE WINAPI XInputOpen(PXPP_DEVICE_TYPE device_type, DWORD port, DWORD slot,
	PXINPUT_POLLING_PARAMETERS polling_parameters)
{
	(void)slot;
	(void)polling_parameters;
	if (device_type == XDEVICE_TYPE_GAMEPAD && port < PORT_COUNT)
	{
		controllers[port].open = TRUE;
		return (HANDLE)&controllers[port];
	}
	if (device_type == XDEVICE_TYPE_DEBUG_KEYBOARD && port == 0)
	{
		keyboard_device.open = TRUE;
		return (HANDLE)&keyboard_device;
	}
	SetLastError(ERROR_DEVICE_NOT_CONNECTED);
	return NULL;
}

VOID WINAPI XInputClose(HANDLE device)
{
	struct controller *controller = (struct controller *)device;

	if (controller)
		controller->open = FALSE;
}

DWORD WINAPI XInputGetState(HANDLE device, PXINPUT_STATE state)
{
	memset(state, 0, sizeof(*state));
	if (device != (HANDLE)&controllers[0] || !controllers[0].open)
	{
		int port;

		for (port = 1; port < PORT_COUNT; port++)
		{
			if (device == (HANDLE)&controllers[port] && controllers[port].open)
				return ERROR_SUCCESS;
		}
		return ERROR_DEVICE_NOT_CONNECTED;
	}
	platform_pump_events();
	return ERROR_SUCCESS;
}

DWORD WINAPI XInputSetState(HANDLE device, PXINPUT_FEEDBACK feedback)
{
	(void)device;
	if (!feedback)
		return ERROR_INVALID_PARAMETER;
	feedback->Header.dwStatus = ERROR_SUCCESS;
	return ERROR_SUCCESS;
}

DWORD WINAPI XInputDebugInitKeyboardQueue(PXINPUT_DEBUG_KEYQUEUE_PARAMETERS parameters)
{
	(void)parameters;
	return ERROR_SUCCESS;
}

DWORD WINAPI XInputDebugGetKeystroke(PXINPUT_DEBUG_KEYSTROKE keystroke)
{
	memset(keystroke, 0, sizeof(*keystroke));
	return ERROR_HANDLE_EOF;
}

/* the mouse wheel for the console's scrollback (xinput_sdl.c's): none */
int halo_console_wheel_steps(void)
{
	return 0;
}

/* the keyboard's bindings (xinput_sdl.c's): the server has none */
int halo_keyboard_action_bound(int action)
{
	(void)action;
	return 0;
}
