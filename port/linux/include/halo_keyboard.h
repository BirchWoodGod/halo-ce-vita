/*
HALO_KEYBOARD.H

The keyboard and mouse's own controls (port/common/input/host/xinput_sdl.c): in the
game they do not drive the first controller, as they do in the menus, but
the player's actions themselves, by the bindings in config.toml's
[controls] (Settings > Controls Setup changes them). The game takes them
with the first controller's (source/input/input_abstraction.c), so the
profile's button layout is the controller's alone, and reloading has a key
of its own (source/game/player_control.c).
*/

#ifndef HALO_KEYBOARD_H
#define HALO_KEYBOARD_H

enum halo_keyboard_action
{
	HALO_KEYBOARD_MOVE_FORWARD,
	HALO_KEYBOARD_MOVE_BACKWARD,
	HALO_KEYBOARD_STRAFE_LEFT,
	HALO_KEYBOARD_STRAFE_RIGHT,
	HALO_KEYBOARD_JUMP,
	HALO_KEYBOARD_CROUCH,
	HALO_KEYBOARD_FIRE,
	HALO_KEYBOARD_THROW_GRENADE,
	HALO_KEYBOARD_MELEE,
	HALO_KEYBOARD_RELOAD,
	HALO_KEYBOARD_ZOOM,
	HALO_KEYBOARD_SWITCH_WEAPON,
	HALO_KEYBOARD_SWITCH_GRENADE,
	HALO_KEYBOARD_ACTION,
	HALO_KEYBOARD_FLASHLIGHT,
	/* (these two press the controller's Back and Start, which the menus
	read from it) */
	HALO_KEYBOARD_SCOREBOARD,
	HALO_KEYBOARD_PAUSE,
	/* text chat's (port/linux/game/chat.c reads them; the game does not):
	a line to everyone, to the team, and the recent lines */
	HALO_KEYBOARD_CHAT_ALL,
	HALO_KEYBOARD_CHAT_TEAM,
	HALO_KEYBOARD_CHAT_LOG,
	/* voice chat's (port/linux/game/voice_game.c reads them): talk while
	held, and the next channel */
	HALO_KEYBOARD_PUSH_TO_TALK,
	HALO_KEYBOARD_VOICE_CHANNEL,
	/* a vehicle's secondary fire (source/input/input_abstraction.c): in a
	vehicle's seat, when it has a key, it is the grenade control's in place
	of the grenade key's (with none, the grenade key's, as retail) */
	HALO_KEYBOARD_VEHICLE_SECONDARY_FIRE,
	/* walk (source/input/input_abstraction.c): while held, the keyboard
	moves at half speed, as a stick pushed halfway does (with no key, the
	keyboard runs, as retail) */
	HALO_KEYBOARD_WALK,
#ifdef HALO_HALO2
	/* Halo 2 and Halo 3 modes' own actions, none of them Halo's: config.toml's
	[controls_halo2] and [controls_halo3] name their keys, and the mode gives
	them to the game's controls in one place (halo2_mode.c's
	halo2_mode_controls_keyboard). The left hand's weapon: held over a weapon
	it takes it, pressed it drops the one held (it never switches weapons, as
	the switch weapon key held does); the left weapon's trigger, in place of
	the grenade key's while two weapons are held (with no key, the grenade
	key's, as before); Halo 3's equipment, with the flashlight key's; the left
	weapon's reload, which when it has a key leaves the reload key the right
	weapon's alone while two are held (with no key, the reload key reloads
	both, as before) */
	HALO_KEYBOARD_DUAL_WIELD,
	HALO_KEYBOARD_FIRE_LEFT,
	HALO_KEYBOARD_EQUIPMENT,
	HALO_KEYBOARD_RELOAD_LEFT,
#endif
	NUMBER_OF_HALO_KEYBOARD_ACTIONS
};

/* the actions the keyboard and mouse hold for the player on the controller
(a bit for each halo_keyboard_action): theirs is the first's; none while a
menu or the console is up */
unsigned long halo_keyboard_actions(short controller_index);

/* the number keys (1 to 9) down while the game has the keyboard, as the
actions are, bit 0 for 1: whatever they are bound to (the Shadowrun
mode's item slots read 1 and 2, shadowrun_buy_menu.c) */
unsigned long halo_keyboard_number_keys(void);

/* the keys an in-game menu of the port's reads while the game has the
keyboard, whatever they are bound to (the Shadowrun mode's buy menu,
shadowrun_buy_menu.c): B, its open and close key, and the menus' back keys,
Escape and Backspace (Escape is also the pause key's) */
#define HALO_KEYBOARD_GAME_MENU_B 0x1UL
#define HALO_KEYBOARD_GAME_MENU_BACK 0x2UL
unsigned long halo_keyboard_game_menu_keys(void);

/* the letter keys (A to Z) down while the menus have the keyboard, bit 0
for A to bit 25 for Z: none while the console, text chat, the Guide or a
text box takes it (the main menu's Konami code, menu_functions.c) */
unsigned long halo_keyboard_menu_letters(void);

/* whether an action has a key or button bound to it */
int halo_keyboard_action_bound(int action);

/* the game's button prompts show the keyboard's keys, not the
controller's buttons (the keyboard or mouse used last, unless
input.keyboard_prompts is false: platform_prompt_scheme), and the key of an action as the menus name it ("E", "Space", "Mouse
Left"): 0 for one with none (xinput_sdl.c) */
int halo_keyboard_prompts(void);
#ifdef HALO_HALO2
/* (Halo 2 and Halo 3 modes) the same for one player of a split screen game:
the first player's by his own devices, the others' never the keys */
int halo_keyboard_prompts_player(int local_player_index);
#endif
int halo_keyboard_action_shown(int action, char *shown, unsigned long size);

/* Forge's monitor's keys (port/common/modes/forge/game/forge.c): config.toml's
controls.forge_*, each up to two keys, mouse buttons or wheel turns named as
the actions' are, read with them. Only Forge reads them, and only while its
player is the monitor, so they may share keys with the actions (Space flies
up and jumps). Held while the game has the keyboard, as the actions are;
the monitor flies with the movement keys (controls.move_*) and looks with
the mouse */
enum halo_forge_key
{
	HALO_FORGE_KEY_UP,
	HALO_FORGE_KEY_DOWN,
	HALO_FORGE_KEY_FAST,
	HALO_FORGE_KEY_GRAB,
	HALO_FORGE_KEY_ROTATE,
	HALO_FORGE_KEY_NEARER,
	HALO_FORGE_KEY_FARTHER,
	HALO_FORGE_KEY_COPY,
	HALO_FORGE_KEY_DELETE,
	HALO_FORGE_KEY_UPRIGHT,
	HALO_FORGE_KEY_SPEED,
	HALO_FORGE_KEY_NUDGE,
	HALO_FORGE_KEY_MENU,
	HALO_FORGE_KEY_MONITOR,
	NUMBER_OF_HALO_FORGE_KEYS
};

/* the Forge keys held (a bit for each halo_forge_key), and a key's first
binding as the prompts show it ("Mouse Left", "E"; 0 for none) */
unsigned long halo_forge_keys(void);
int halo_forge_key_shown(int key, char *shown, unsigned long size);

/* text chat's line is being typed, or its log is open (chat.c): the
keyboard's keys go to it alone, as with the console (none drives the
player or the menus) */
void platform_chat_typing(int typing);

/* escape was pressed while text chat's line or log was up (once for each
press): it closes them even if its keystroke never reaches the chat */
int platform_chat_escape(void);

#endif
