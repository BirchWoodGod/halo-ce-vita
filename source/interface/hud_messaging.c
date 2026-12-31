/*
HUD_MESSAGING.C

symbols in this file:
000C3810 0080:
	_render_state_text (0000)
000C3890 0190:
	_render_state_bitmap (0000)
000C3A20 0020:
	_hud_messaging_initialize (0000)
000C3A40 0030:
	_hud_messaging_initialize_for_new_map (0000)
000C3A70 0010:
	_hud_messaging_dispose_from_old_map (0000)
000C3A80 0010:
	_hud_messaging_dispose (0000)
000C3A90 0050:
	_scripted_hud_set_state_message (0000)
000C3AE0 0040:
	_scripted_hud_set_flashing_state (0000)
000C3B20 0040:
	_scripted_hud_restart_flashing (0000)
000C3B60 00a0:
	_scripted_hud_set_objective (0000)
000C3C00 0080:
	_scripted_hud_set_timer_time (0000)
000C3C80 0020:
	_scripted_hud_set_timer_warning_cutoff (0000)
000C3CA0 0060:
	_scripted_hud_set_timer_position (0000)
000C3D00 0020:
	_scripted_hud_show_timer (0000)
000C3D20 0050:
	_scripted_hud_pause_timer (0000)
000C3D70 0050:
	_scripted_hud_get_timer_ticks (0000)
000C3DC0 0030:
	_scripted_hud_time_code_show (0000)
000C3DF0 0040:
	_scripted_hud_time_code_start (0000)
000C3E30 0020:
	_scripted_hud_time_code_reset (0000)
000C3E50 02c0:
	_hud_render_timer (0000)
000C4110 00a0:
	_hud_set_state_message (0000)
000C41B0 0060:
	_hud_set_state_message_icon (0000)
000C4210 0070:
	_hud_set_state_message_text (0000)
000C4280 0070:
	_hud_enable_custom_state_message (0000)
000C42F0 0040:
	_hud_set_state_text (0000)
000C4330 00c0:
	_hud_messaging_get_objective (0000)
000C43F0 0080:
	_find_free_hud_message (0000)
000C4470 0030:
	_compare_messages (0000)
000C44A0 0040:
	_scripted_hud_messages_clear (0000)
000C44E0 0020:
	_hud_get_font_index (0000)
000C4500 0030:
	_hud_get_text_color (0000)
000C4530 0010:
	_hud_messaging_globals_update (0000)
000C4540 0080:
	_hud_print_message (0000)
000C45C0 00a0:
	_hud_add_item_message (0000)
000C4660 0070:
	_hud_broadcast_team_message (0000)
000C46D0 0b70:
	_hud_messaging_update (0000)
0026FEE4 000e:
	??_C@_0O@JAAAMDJP@hud?5messaging?$AA@ (0000)
0026FEF4 003f:
	??_C@_0DP@DEHGFPPE@trying?5to?5restart?5help?5text?5flas@ (0000)
0026FF34 002b:
	??_C@_0CL@KDPBOCMB@objective?5text?5MUST?5only?5be?5text@ (0000)
0026FF60 0008:
	__real@4004000000000000 (0000)
0026FF68 0029:
	??_C@_0CJ@FOFBAHGJ@c?3?2halo?2SOURCE?2interface?2hud_mes@ (0000)
0026FF94 0026:
	??_C@_0CG@FLCOGOLF@element?9?$DOtype?$DN?$DN_hud_message_type@ (0000)
0026FFBC 001a:
	??_C@_0BK@PKALLFKO@message?9?$DOelement_count?$DN?$DN1?$AA@ (0000)
0026FFD8 0022:
	??_C@_1CC@FMBGLMAK@?$AA?$DM?$AAn?$AAo?$AA?5?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?5?$AAi?$AAc?$AAo?$AAn?$AA?$DO?$AA?$AA@ (0000)
0026FFFC 0022:
	??_C@_0CC@OCKONGBA@help?5text?5cannot?5use?5custom?5icon@ (0000)
00270020 0037:
	??_C@_0DH@PPCCMLMB@help?5message?5using?5old?5code?4?5get@ (0000)
00270058 0014:
	??_C@_1BE@ELICABCK@?$AA?$DM?$AAu?$AAn?$AAk?$AAn?$AAo?$AAw?$AAn?$AA?$DO?$AA?$AA@ (0000)
0027006C 0037:
	??_C@_0DH@GJFOKBEC@global_scenario_get?$CI?$CJ?9?$DOcustom_ob@ (0000)
002700A4 0028:
	??_C@_0CI@PMMKILCE@custom_index?$DMNUMBER_OF_HUD_CUSTO@ (0000)
002700CC 0013:
	??_C@_0BD@LPFKFODL@show_state_message?$AA@ (0000)
002700E0 0054:
	??_C@_0FE@EGLPDJAB@hud_messaging_globals?9?$DOobjective@ (0000)
002E4C4C 001c:
	_button_mappings (0000)
	_time_code_time (0010)
	_time_code_stop_time (0014)
00453AB8 0004:
	_hud_messaging_globals (0000)
*/

/* ---------- headers */

#include "mcc_hud_draw.h"
#include "cseries/cseries.h"

#include "cseries/errors.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "cache/texture_cache.h"
#include "cutscene/cinematics.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "input/input_abstraction.h"
#include "interface/hud_draw.h"
#include "bitmaps/bitmap_color_conversion.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "interface/hud_messaging.h"
#include "interface/interface.h"
#include "interface/ui_widget.h"
#include "items/item_definitions.h"
#include "memory/data.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_debug.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "text/text_group.h"
#include "text/unicode.h"
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "shadowrun_mode.h" /* port: port/common/modes/shadowrun/game/shadowrun_mode.c */
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */
#include "stubbs_player.h" /* port: port/common/modes/stubbs/game/stubbs_player.c */
#include "stubbs_functions.h" /* port: port/common/modes/stubbs/game/stubbs_functions.c */
#ifdef HALO_MEDAL_ICONS
#include "../../port/linux/game/medal_hud.h" /* port: display.medals */
#endif
#if defined(HALO_HD_BUTTONS) || defined(HALO_HANDHELD_PROMPT_BUTTONS)
#include "../../port/linux/game/hud_buttons.h" /* port: input.hud_buttons */
#endif

#include <stddef.h>
#ifdef HALO_64BIT
#include "memory/data.h"
#endif

/* port: port/linux/src/port_config.c */
int config_boolean(char const *name);

/* ---------- constants */

enum
{
	hud_message_text_group_tag = 'hmt ',
	hud_number_group_tag = 'hud#',
	NUMBER_OF_HUD_MESSAGING_DATUMS = 4,
	NUMBER_OF_HUD_MESSAGES_PER_DATUM = 4,
	MAXIMUM_HUD_STATE_MESSAGE_TEXT_LENGTH = 256
};

enum hud_corner
{
	_hud_corner_top_left,
	_hud_corner_top_right,
	_hud_corner_bottom_left,
	_hud_corner_bottom_right,
	_hud_corner_center,
	NUMBER_OF_HUD_CORNERS
};

enum hud_number_show_flags
{
	_hud_number_show_all_leading_zeros_bit,
	_hud_number_show_only_when_zoomed_bit,
	_hud_number_show_trailing_m_bit,
	NUMBER_OF_HUD_NUMBER_SHOW_FLAGS
};

enum hud_icon_flags
{
	_hud_icon_use_text_bit,
	_hud_icon_use_color_bit,
	_hud_icon_absolute_width_bit,
	NUMBER_OF_HUD_ICON_FLAGS
};

enum hud_flash_flags
{
	_hud_flash_reverse_colors_bit,
	NUMBER_OF_HUD_FLASH_FLAGS
};

enum text_justification
{
	_text_justification_left,
	_text_justification_right,
	_text_justification_center,
	NUMBER_OF_TEXT_JUSTIFICATIONS
};

enum hud_icon_type
{
	_icon_a_button,
	_icon_b_button,
	_icon_x_button,
	_icon_y_button,
	_icon_black_button,
	_icon_white_button,
	_icon_left_trigger,
	_icon_right_trigger,
	_icon_dpad_up,
	_icon_dpad_down,
	_icon_dpad_left,
	_icon_dpad_right,
	_icon_start_button,
	_icon_back_button,
	_icon_left_thumb,
	_icon_right_thumb,
	_icon_left_stick,
	_icon_right_stick,
	_icon_action,
	_icon_throw_grenade,
	_icon_primary_trigger,
	_icon_integrated_light,
	_icon_jump,
	_icon_use_equipment,
	_icon_rotate_weapons,
	_icon_rotate_grenades,
	_icon_zoom,
	_icon_crouch,
	_icon_accept,
	_icon_back,
	_icon_move,
	_icon_look,
	_icon_custom_1,
	_icon_custom_2,
	_icon_custom_3,
	_icon_custom_4,
	_icon_custom_5,
	_icon_custom_6,
	_icon_custom_7,
	_icon_custom_8,
	NUMBER_OF_ICON_TYPES
};

enum
{
	NUMBER_OF_HUD_CUSTOM_ICONS = _icon_custom_8 - _icon_custom_1 + 1
};

/* ---------- macros */

#define HUD_MESSAGE_TEXT_DEFINITION_GET(index) \
	((struct hud_message_text_definition *)tag_get(hud_message_text_group_tag, (index)))
#define HUD_NUMBER_DEFINITION_GET(index) \
	((struct hud_number_definition *)tag_get(hud_number_group_tag, (index)))

/* ---------- structures */

struct hud_message_definition
{
	long time;
	wchar_t text[63];
	boolean valid;
	boolean magic_number;
	long item_definition_index;
	short quantity;
	char message_offset;
	byte pad8B;
};

struct hud_state_message_definition
{
	char name[32];
	word text_start_index;
	word element_start_index;
	byte element_count;
	byte pad25[3];
	long unused28[6];
};

enum
{
	_hud_message_type_text,
	_hud_message_type_icon,
	NUMBER_OF_HUD_MESSAGE_TYPES
};

struct hud_state_message_element
{
	byte type;
	byte data;
};

struct hud_state_message_text_info_definition
{
	short string_index;
	boolean uses_scenario_names;
	byte reserved3;
};

union hud_state_message_info_definition
{
	struct icon_hud_element_definition const *icon;
	struct hud_state_message_text_info_definition text;
};

struct hud_state_message_runtime_definition
{
	wchar_t message_buffer[MAXIMUM_HUD_STATE_MESSAGE_TEXT_LENGTH];
	byte reserved200[4];
	union hud_state_message_info_definition info[8];
	struct hud_state_message_definition *state_message;
	boolean valid;
	byte is_text_flags;
	byte reserved22A[2];
};

struct hud_messaging_datum_definition
{
	struct hud_message_definition messages[NUMBER_OF_HUD_MESSAGES_PER_DATUM];
	struct hud_state_message_runtime_definition state_message;
	short first_message;
	boolean leave_first_line_blank;
	boolean custom_message;
};

struct hud_message_text_definition
{
	struct tag_data text_data;
	struct tag_block elements;
	struct tag_block messages;
	long unused2C[21];
};

struct hud_timer_data_definition
{
	long reference_time;
	short ticks;
	short flash_cutoff;
	point2d position;
	short corner;
	boolean paused;
	boolean enabled;
};

struct hud_objective_runtime_definition
{
	struct hud_state_message_definition *message;
	short uptime;
	short pad6;
};

struct hud_messaging_globals_definition
{
	struct hud_messaging_datum_definition message_data[NUMBER_OF_HUD_MESSAGING_DATUMS];
	long flash_start_time;
	boolean use_flash;
	byte magic_number;
	byte reserved1186[6];
	struct hud_state_message_definition *help_message;
	struct hud_objective_runtime_definition objective;
	struct hud_timer_data_definition timer;
};

struct number_hud_element_definition
{
	struct hud_placement_definition placement;
	struct hud_color_definition colors;
	char digits;
	byte number_flags;
	char fractional_digits;
	byte pad;
	long unused[3];
};

struct hud_number_definition
{
	struct tag_reference number_bitmap;
	char character_width;
	char screen_width;
	char x_offset;
	char y_offset;
	char decimal_point_width;
	char colon_width;
	short pad;
	long unused[19];
};

typedef char hud_timer_data_size_assert[
	sizeof(struct hud_timer_data_definition) == 0x10 ? 1 : -1];
typedef char hud_message_valid_offset_assert[
	offsetof(struct hud_message_definition, valid) == 0x82 ? 1 : -1];
typedef char hud_message_size_assert[
	sizeof(struct hud_message_definition) == 0x8C ? 1 : -1];
typedef char hud_state_message_text_info_size_assert[
	sizeof(struct hud_state_message_text_info_definition) == 4 ? 1 : -1];
#ifndef HALO_64BIT
typedef char hud_state_message_info_size_assert[
	sizeof(union hud_state_message_info_definition) == 4 ? 1 : -1];
typedef char hud_state_message_runtime_size_assert[
	sizeof(struct hud_state_message_runtime_definition) == 0x22C ? 1 : -1];
typedef char hud_state_message_runtime_info_offset_assert[
	offsetof(struct hud_state_message_runtime_definition, info) == 0x204 ? 1 : -1];
typedef char hud_state_message_runtime_state_message_offset_assert[
	offsetof(struct hud_state_message_runtime_definition, state_message) == 0x224 ? 1 : -1];
typedef char hud_state_message_runtime_valid_offset_assert[
	offsetof(struct hud_state_message_runtime_definition, valid) == 0x228 ? 1 : -1];
typedef char hud_state_message_runtime_is_text_flags_offset_assert[
	offsetof(struct hud_state_message_runtime_definition, is_text_flags) == 0x229 ? 1 : -1];
#endif
typedef char hud_messaging_datum_state_message_offset_assert[
	offsetof(struct hud_messaging_datum_definition, state_message) == 0x230 ? 1 : -1];
#ifndef HALO_64BIT
typedef char hud_messaging_datum_leave_first_line_blank_offset_assert[
	offsetof(struct hud_messaging_datum_definition, leave_first_line_blank) == 0x45E ? 1 : -1];
typedef char hud_messaging_datum_custom_message_offset_assert[
	offsetof(struct hud_messaging_datum_definition, custom_message) == 0x45F ? 1 : -1];
typedef char hud_messaging_datum_size_assert[
	sizeof(struct hud_messaging_datum_definition) == 0x460 ? 1 : -1];
typedef char hud_messaging_globals_size_assert[
	sizeof(struct hud_messaging_globals_definition) == 0x11A8 ? 1 : -1];
typedef char hud_messaging_flash_start_time_offset_assert[
	offsetof(struct hud_messaging_globals_definition, flash_start_time) == 0x1180 ? 1 : -1];
typedef char hud_messaging_use_flash_offset_assert[
	offsetof(struct hud_messaging_globals_definition, use_flash) == 0x1184 ? 1 : -1];
typedef char hud_messaging_magic_number_offset_assert[
	offsetof(struct hud_messaging_globals_definition, magic_number) == 0x1185 ? 1 : -1];
typedef char hud_messaging_help_message_offset_assert[
	offsetof(struct hud_messaging_globals_definition, help_message) == 0x118C ? 1 : -1];
typedef char hud_messaging_timer_offset_assert[
	offsetof(struct hud_messaging_globals_definition, timer) == 0x1198 ? 1 : -1];
typedef char hud_messaging_timer_flash_cutoff_offset_assert[
	offsetof(struct hud_messaging_globals_definition, timer.flash_cutoff) == 0x119E ? 1 : -1];
typedef char hud_messaging_timer_enabled_offset_assert[
	offsetof(struct hud_messaging_globals_definition, timer.enabled) == 0x11A7 ? 1 : -1];
#endif
typedef char hud_messaging_parameters_size_assert[
	sizeof(struct hud_messaging_parameters_definition) == 0x120 ? 1 : -1];
typedef char hud_messaging_single_player_font_index_offset_assert[
	offsetof(struct hud_messaging_parameters_definition, single_player_font.index) == 0x54 ? 1 : -1];
typedef char hud_messaging_multi_player_font_index_offset_assert[
	offsetof(struct hud_messaging_parameters_definition, multi_player_font.index) == 0x64 ? 1 : -1];
typedef char hud_messaging_state_color_offset_assert[
	offsetof(struct hud_messaging_parameters_definition, state_color) == 0x70 ? 1 : -1];
typedef char hud_globals_messaging_offset_assert[
	offsetof(struct hud_globals_definition, messaging) == 0 ? 1 : -1];
typedef char hud_absolute_placement_size_assert[
	sizeof(struct hud_absolute_placement_definition) == 0x24 ? 1 : -1];
typedef char hud_placement_size_assert[
	sizeof(struct hud_placement_definition) == 0x24 ? 1 : -1];
typedef char number_hud_element_size_assert[
	sizeof(struct number_hud_element_definition) == 0x54 ? 1 : -1];
typedef char hud_number_size_assert[
	sizeof(struct hud_number_definition) == 0x64 ? 1 : -1];
typedef char hud_globals_timer_definition_offset_assert[
	offsetof(struct hud_globals_definition, timer_definition) == 0x360 ? 1 : -1];

/* ---------- prototypes */

static struct hud_message_definition *find_free_hud_message(
	struct hud_messaging_datum_definition *datum,
	long item_definition_index,
	char message_offset);
static void render_state_text(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	wchar_t const *text,
	boolean custom);
static void render_state_bitmap(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	pixel32 color,
	struct icon_hud_element_definition const *icon);

/* ---------- globals */

static struct hud_messaging_globals_definition *hud_messaging_globals;
struct hud_messaging_parameters_definition *hud_msg_def;
static char button_mappings[_icon_custom_1 - _icon_action] =
{
	2,
	6,
	7,
	5,
	0,
	4,
	3,
	1,
	11, /* port: zoom, then crouch, as retail's tags and table have them */
	10,
	_icon_a_button,
	_icon_b_button,
	_icon_left_stick,
	_icon_right_stick
};
long time_code_time = NONE;
long time_code_stop_time = NONE;
static long split_screen_hud_message_offset = 17;

/* ---------- public code */

/* port: a message's button icon with the same gap to the words on both
sides. The high-res text draws each glyph centred on the font tag's
character's advance, so its letters' ink reaches further or less far than
the tag's: "Hold" ended past the tag's "d" and the icon after it sat against
it, while " to" started after the tag's "t", a wide gap after the icon. The
icon keeps the Xbox's gap to the ink of the words before it, and the words
after it start that same gap after the icon, with either text. */
static short hud_message_icon_shift = 0;
static boolean hud_message_text_ink_valid = FALSE;
static real hud_message_text_ink_x1 = 0.0f;
static boolean hud_message_after_icon = FALSE;
/* port: the HUD globals' button icon render_state_bitmap draws, or NONE
for another picture (input.hud_buttons: hud_buttons.c) */
static short hud_message_button_index = NONE;
static real hud_message_icon_x1 = 0.0f;
static real hud_message_icon_gap = 0.0f; HALO2(/* port: Halo 2's font (h2_font.c) gives back no pixels after a run of text - Halo CE's font's 3 ate its narrow spaces, "Press[E]to enterdriverseat ofGhost" (Ark 1.2.0's hud_message_run_tuck) -, its icons not tucked under the words about them; a Halo 2 vehicle's prompt in Halo 2's words (its seat's enter string after the button, h2_vehicle_seat_prompt), for its message alone */ boolean h2_font_is_halo2(long font_index); long hud_get_font_index(void); static wchar_t const *hud_h2_prompt_tail[MAXIMUM_LOCAL_PLAYERS]; static void const *hud_h2_prompt_message[MAXIMUM_LOCAL_PLAYERS]; void hud_h2_prompt_tail_set(short local_player_index, wchar_t const *tail) { if (local_player_index >= 0 && local_player_index < MAXIMUM_LOCAL_PLAYERS) { hud_h2_prompt_tail[local_player_index] = tail; hud_h2_prompt_message[local_player_index] = tail ? hud_messaging_globals->message_data[local_player_index].state_message.state_message : NULL; } })

/* port: the button a message's icon names: Stubbs's maps give three of
Halo's icons buttons of his own (stubbs_player_hud_message_icon), Stubbs
mode only */
static short hud_message_icon_type(
	short data)
{
	return stubbs_mode_active() ? stubbs_player_hud_message_icon(data) : data;
}

static short hud_message_round(
	real value)
{
	return (short)(value >= 0.0f ? value + 0.5f : value - 0.5f);
}

static void hud_message_spacing_reset(
	void)
{
	hud_message_icon_shift = 0;
	hud_message_text_ink_valid = FALSE;
	hud_message_after_icon = FALSE;

	return;
}

/* port: the text before a button drawn as the keyboard's key, with a stick's
"Click in " at its end made "Press " (a key has nothing to click in): the
text, or buffer holding the new one */
static wchar_t const *hud_message_port_key_verb(
	wchar_t const *text,
	wchar_t *buffer,
	long count)
{
	static wchar_t const click_in[] = L"Click in ";
	static wchar_t const press[] = L"Press ";
	long click_length = NUMBEROF(click_in) - 1;
	long press_length = NUMBEROF(press) - 1;
	long length = 0;
	long index;

	while (text && text[length])
		length++;
	if (length < click_length || length - click_length + press_length >= count ||
		csmemcmp(text + length - click_length, click_in, click_length * sizeof(wchar_t)))
	{
		return text;
	}
	for (index = 0; index < length - click_length; index++)
		buffer[index] = text[index];
	for (index = 0; index <= press_length; index++)
		buffer[length - click_length + index] = press[index];
	return buffer;
}

HALO2(/* port (Halo 3 mode): the seat prompt's verb "Hold" where Halo 3 takes the seat with the button held (hud.c, h3_spec_rules.c's h3_spec_seat_held): the stand-in message's last word before the button, "Press ", made "Hold " */ boolean halo3_mode_active(void); static boolean hud_h3_prompt_hold[MAXIMUM_LOCAL_PLAYERS]; static wchar_t hud_h3_hold_text[128]; void hud_h3_prompt_hold_set(short local_player_index, boolean hold) { if (local_player_index >= 0 && local_player_index < MAXIMUM_LOCAL_PLAYERS && halo3_mode_active()) hud_h3_prompt_hold[local_player_index] = hold; } static wchar_t const *hud_message_h3_hold_verb(short local_player_index, wchar_t const *text) { wchar_t *buffer = hud_h3_hold_text; long count = NUMBEROF(hud_h3_hold_text); static wchar_t const press[] = L"Press "; static wchar_t const hold[] = L"Hold "; long press_length = NUMBEROF(press) - 1, hold_length = NUMBEROF(hold) - 1, length = 0, index; if (!halo3_mode_active() || local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS || !hud_h3_prompt_hold[local_player_index]) return text; while (text && text[length]) length++; if (length < press_length || length - press_length + hold_length >= count || csmemcmp(text + length - press_length, press, press_length * sizeof(wchar_t))) return text; for (index = 0; index < length - press_length; index++) buffer[index] = text[index]; for (index = 0; index <= hold_length; index++) buffer[length - press_length + index] = hold[index]; return buffer; })

/* port: where a message's text breaks its line ("|n", as draw_string reads
it, or a return): the first break's index, and the index just past the last
one (0 with none) */
static void hud_message_text_lines(
	wchar_t const *text,
	long *first_end,
	long *last_start)
{
	long index;

	*first_end = NONE;
	*last_start = 0;
	for (index = 0; text[index]; index++)
	{
		long next = NONE;

		if (text[index] == L'|' && text[index + 1] == L'n')
			next = index + 2;
		else if (text[index] == L'\r' || text[index] == L'\n')
			next = index + 1;
		if (next != NONE)
		{
			if (*first_end == NONE)
				*first_end = index;
			*last_start = next;
		}
	}
	if (*first_end == NONE)
		*first_end = index;

	return;
}

/* port: hud_message_text_place for a text of more than one line ("Vertical
looking is now inverted|n|nPress ", the Pillar of Autumn's look test). Its
first line follows the icon before it and its last line leads to the icon
after it, so those are the lines measured. The whole text's ink (its widest
line, and the lines after the first, which start at the left edge) put the
words and the icons on top of each other. start is where its first line
starts (the cursor's, before the text's layout moved it). */
static void hud_message_text_place_lines(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	wchar_t const *text,
	rectangle2d *text_bounds,
	short start,
	long first_end,
	long last_start)
{
	real ink_x0;
	real ink_x1;
	wchar_t line[128];
	long length = MIN(first_end, (long)NUMBEROF(line) - 1);

	csmemcpy(line, text, length * sizeof(wchar_t));
	line[length] = 0;
	if (hud_message_after_icon && length > 0 &&
		rasterizer_text_ink_span(bounds, line, &ink_x0, &ink_x1))
	{
		short shift = hud_message_round(ink_x0 - (hud_message_icon_x1 + hud_message_icon_gap));

		if (shift != 0 && start - shift >= bounds->x0)
		{
			start -= shift;
			draw_string_set_indents(start - bounds->x0, 0);
			draw_unicode_string_compute_bounds(bounds, text, text_bounds, cursor_bounds);
		}
	}
	/* (the last line from the left edge, where it is drawn) */
	draw_string_set_indents(0, 0);
	if (text[last_start] &&
		rasterizer_text_ink_span(bounds, text + last_start, &ink_x0, &ink_x1))
	{
		rectangle2d line_bounds;
		rectangle2d line_cursor;

		draw_unicode_string_compute_bounds(bounds, text + last_start, &line_bounds, &line_cursor);
		hud_message_icon_shift = hud_message_round(ink_x1 - line_bounds.x1);
		hud_message_text_ink_valid = TRUE;
		hud_message_text_ink_x1 = ink_x1;
	}
	draw_string_set_indents(start - bounds->x0, 0);
	hud_message_after_icon = FALSE;

	return;
}

/* the text's layout from the cursor (draw_unicode_string_compute_bounds),
moved after an icon as above */
static void hud_message_text_place(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	wchar_t const *text,
	rectangle2d *text_bounds)
{
	short start = cursor_bounds->x0;
	real ink_x0;
	real ink_x1;
	long first_end;
	long last_start;

	draw_string_set_indents(start - bounds->x0, 0);
	draw_unicode_string_compute_bounds(bounds, text, text_bounds, cursor_bounds);
	hud_message_icon_shift = 0;
	hud_message_text_ink_valid = FALSE;
	hud_message_text_lines(text, &first_end, &last_start);
	if (last_start != 0)
	{
		hud_message_text_place_lines(bounds, cursor_bounds, text, text_bounds, start, first_end, last_start);
		return;
	}
	if (text_bounds->x1 > text_bounds->x0 &&
		rasterizer_text_ink_span(bounds, text, &ink_x0, &ink_x1))
	{
		if (hud_message_after_icon)
		{
			short shift = hud_message_round(ink_x0 - (hud_message_icon_x1 + hud_message_icon_gap));

			/* (never left of the line's start, as hud_message_text_place_lines:
			a measure gone wrong, 0.9.0d's of a text of more lines, put the
			words past the screen's left edge, "Look" of the Pillar of
			Autumn's move and look prompt on a wide phone, and a negative
			indent halts a debug build in draw_string_set_indents) */
			if (shift != 0 && start - shift >= bounds->x0)
			{
				start -= shift;
				ink_x1 -= shift;
				draw_string_set_indents(start - bounds->x0, 0);
				draw_unicode_string_compute_bounds(bounds, text, text_bounds, cursor_bounds);
			}
		}
		hud_message_icon_shift = hud_message_round(ink_x1 - text_bounds->x1);
		hud_message_text_ink_valid = TRUE;
		hud_message_text_ink_x1 = ink_x1;
	}
	hud_message_after_icon = FALSE;

	return;
}

#ifdef HALO_MEDAL_ICONS
/* port: a kill's medals at the end of its line (display.medals,
port/common/ui/game/medal_hud.c): after the ink of its last line drawn, with a
button icon's gap to it (the ink, not the font tag's advance, as above), as
tall as the text and a little more, centered on it; the icons alone at the
line's start. A line is drawn in one line's bounds: a text of more lines
("|n") shows its first, and the medals follow that one */
static void hud_message_port_medals(
	short local_player_index,
	struct hud_message_definition const *message,
	rectangle2d *bounds,
	long font_index,
	real alpha)
{
	struct font_header *font = font_definition_get(font_index);
	short text_height = font->ascending_height + font->descending_height;
	real size = text_height * 1.2f;
	real gap = text_height * 0.3f;
	real x = bounds->x0;
	real top = bounds->y0 - (size - text_height) * 0.5f;
	wchar_t line[NUMBEROF(message->text)];
	real ink_x0;
	real ink_x1;
	long first_end;
	long last_start;

	if (!medal_hud_line_count(local_player_index, message->time, message->magic_number))
		return;
	hud_message_text_lines(message->text, &first_end, &last_start);
	draw_string_set_indents(0, 0);
	/* (the ink measured before the layout below, which leaves draw_string's
	state at the text's end) */
	if (last_start != 0)
	{
		long length = MIN(first_end, (long)NUMBEROF(line) - 1);

		csmemcpy(line, message->text, length * sizeof(wchar_t));
		line[length] = 0;
		if (line[0] && rasterizer_text_ink_span(bounds, line, &ink_x0, &ink_x1))
			x = ink_x1 + gap;
		if (message->text[last_start] &&
			rasterizer_text_ink_span(bounds, message->text + last_start, &ink_x0, &ink_x1))
		{
			rectangle2d text_bounds;
			rectangle2d cursor;

			/* (its last line, if the bounds show it) */
			draw_unicode_string_compute_bounds(bounds, message->text, &text_bounds, &cursor);
			if (cursor.y0 + text_height <= bounds->y1)
			{
				x = ink_x1 + gap;
				top = cursor.y0 - (size - text_height) * 0.5f;
			}
		}
	}
	else if (message->text[0] && rasterizer_text_ink_span(bounds, message->text, &ink_x0, &ink_x1))
		x = ink_x1 + gap;
	medal_hud_draw_line(local_player_index, message->time, message->magic_number, x, top, size, gap * 0.5f,
		alpha);

	return;
}
#endif

static void render_state_text(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	wchar_t const *text,
	boolean custom)
{
	rectangle2d text_bounds;

	hud_message_text_place(bounds, cursor_bounds, text, &text_bounds);
	cursor_bounds->x0 -= HALO2_ELSE(h2_font_is_halo2(hud_get_font_index()) ? 0 : 3, 3);
	text_bounds.x0 = bounds->x0;
	if (custom && game_engine_running())
		draw_string_and_hack_in_icons(&text_bounds, NULL, NULL, 0, text, TRUE);
	else
		rasterizer_draw_unicode_string(&text_bounds, NULL, NULL, 0, text);
	bounds->y0 = cursor_bounds->y0;

	return;
}

static void render_state_bitmap(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	pixel32 color,
	struct icon_hud_element_definition const *icon)
{
	long bitmap_group_index = hud_globals->messaging.messaging_icons.index;
	long frame_index = 0;
	struct bitmap_data const *bitmap = NULL;
	real_rectangle2d const *clip = NULL;
	real scale;
	/* port: the bitmap's size (its group's high resolution flags, a Custom
	Edition map's: the weapons' pickup icons) */
	real bitmap_scale = 1.0f;
	point2d point;

	if (icon->frame_rate)
		frame_index = game_time_get() / icon->frame_rate;
	hud_retrieve_bitmap_and_bounding_rect(
		bitmap_group_index,
		icon->sequence_index,
		frame_index,
		&bitmap,
		&clip);
	if (bitmap && _texture_cache_bitmap_get_hardware_format(
		(struct bitmap_data *)bitmap, FALSE, TRUE))
	{
		if (mcc_hud_icon_draw(bitmap_group_index, bitmap, clip, cursor_bounds, color, icon, FALSE))
			return;
#ifdef HALO_CUSTOM_EDITION
		extern boolean ce_hud_bitmap_is_xbox_button(void const *bitmap);

		/* (not the Xbox's button icons added to a Custom Edition map's, at
		their own size: ce_hud.c) */
		if (!ce_hud_bitmap_is_xbox_button(bitmap))
			bitmap_scale = hud_bitmap_group_scale(bitmap_group_index);
#endif
		scale = local_player_count() > 1 ? 0.75f : 1.0f;
		point.x = (short)(HALO2_ELSE(h2_font_is_halo2(hud_get_font_index()) && icon->offset.x < 0 ? 0 : icon->offset.x, icon->offset.x) * scale + cursor_bounds->x0 + hud_message_icon_shift);
		point.y = (short)(cursor_bounds->y1 - icon->offset.y * scale);
#if defined(HALO_HD_BUTTONS) || defined(HALO_HANDHELD_PROMPT_BUTTONS)
		/* port: a button in HD where the map's picture goes, at its size
		(input.hud_buttons); the words after it keep their places */
		{
			real drawn_width = (clip ? (clip->x1 - clip->x0) : 1.0f) * bitmap->width * bitmap_scale * scale;
			real drawn_height = (clip ? (clip->y1 - clip->y0) : 1.0f) * bitmap->height * bitmap_scale * scale;
			/* (the message's fade, as a share of the messages' own color's
			alpha: the map's pictures are drawn as bright as at full) */
			real base_alpha = (real)((hud_globals->messaging.color.color >> 24) & 0xFF);
			real fade = base_alpha > 0.0f ? (real)((color >> 24) & 0xFF) / base_alpha : 1.0f;

			if (hud_message_button_index == NONE ||
				!hud_buttons_draw(hud_message_button_index, (real)point.x, (real)point.y - drawn_height, drawn_width,
					drawn_height, MIN(fade, 1.0f)))
			{
				hud_draw_bitmap_direct(
					bitmap,
					_hud_corner_bottom_left,
					&point,
					clip,
					scale * bitmap_scale,
					0.0f,
					TEST_FLAG(icon->flags, _hud_icon_use_color_bit) ? icon->color : color,
					FALSE);
			}
		}
#else
		hud_draw_bitmap_direct(
			bitmap,
			_hud_corner_bottom_left,
			&point,
			clip,
			scale * bitmap_scale,
			0.0f,
			TEST_FLAG(icon->flags, _hud_icon_use_color_bit) ? icon->color : color,
			FALSE);
#endif
		if (TEST_FLAG(icon->flags, _hud_icon_absolute_width_bit))
			cursor_bounds->x0 = (short)(icon->width_offset * scale + point.x);
		else if (clip)
		{
			cursor_bounds->x0 = (short)(
				((clip->x1 - clip->x0) * bitmap->width * bitmap_scale + icon->width_offset) * scale + point.x);
		}
		else
		{
			cursor_bounds->x0 = (short)(
				(bitmap->width * bitmap_scale + icon->width_offset) * scale + point.x);
		}
		/* (the gap the words after it start at) */
		hud_message_after_icon = hud_message_text_ink_valid;
		hud_message_icon_gap = point.x - hud_message_text_ink_x1;
		hud_message_icon_x1 = point.x + (clip ? (clip->x1 - clip->x0) : 1.0f) * bitmap->width * bitmap_scale * scale;
		hud_message_icon_shift = 0;
		hud_message_text_ink_valid = FALSE;
	}

	return;
}

void hud_messaging_initialize(
	void)
{
	hud_messaging_globals = game_state_malloc(
		"hud messaging",
		NULL,
		sizeof(*hud_messaging_globals));
	return;
}

void hud_messaging_initialize_for_new_map(
	void)
{
	hud_msg_def = &hud_globals->messaging;
	csmemset(hud_messaging_globals, 0, sizeof(*hud_messaging_globals));
	return;
}

void hud_messaging_dispose_from_old_map(
	void)
{
	return;
}

void hud_messaging_dispose(
	void)
{
	return;
}

void scripted_hud_set_state_message(
	short message_index)
{
	struct scenario *scenario = global_scenario_get();

	network_coop_note_hud(_coop_hud_help_text, message_index);
	if (hud_scripted_globals->show_hud_help_text &&
		scenario->hud_messages.index != NONE)
	{
		struct hud_message_text_definition *hud_messages = HUD_MESSAGE_TEXT_DEFINITION_GET(
			scenario->hud_messages.index);

		hud_messaging_globals->help_message = TAG_BLOCK_GET_ELEMENT(
			&hud_messages->messages,
			message_index,
			struct hud_state_message_definition);
	}

	return;
}

void scripted_hud_set_flashing_state(
	boolean flash)
{
	long time;

	network_coop_note_hud(_coop_hud_help_flash, flash);
	if (flash && !hud_messaging_globals->use_flash)
	{
		time = game_time_get();
		hud_messaging_globals->flash_start_time = time;
		hud_messaging_globals->use_flash = flash;
		return;
	}
	hud_messaging_globals->use_flash = flash;

	return;
}

void scripted_hud_restart_flashing(
	void)
{
	if (hud_messaging_globals->use_flash)
		hud_messaging_globals->flash_start_time = game_time_get();
	else
		error(
			_error_silent,
			"trying to restart help text flashing when flashing is disabled");

	return;
}

void scripted_hud_set_objective(
	short message_index)
{
	struct scenario *scenario = global_scenario_get();

	network_coop_note_hud(_coop_hud_objective, message_index);
	if (scenario->hud_messages.index != NONE)
	{
		struct hud_message_text_definition *hud_messages =
			HUD_MESSAGE_TEXT_DEFINITION_GET(scenario->hud_messages.index);
		struct hud_state_message_definition *message = TAG_BLOCK_GET_ELEMENT(
			&hud_messages->messages,
			message_index,
			struct hud_state_message_definition);
		struct hud_state_message_element *element = TAG_BLOCK_GET_ELEMENT(
			&hud_messages->elements,
			message->element_start_index,
			struct hud_state_message_element);

		if (message->element_count == 1 && element->type == _hud_message_type_text)
		{
			struct hud_color_definition *objective_color = &hud_globals->messaging.objective_color;

			hud_messaging_globals->objective.message = message;
			hud_messaging_globals->objective.uptime =
				objective_color->custom.objective.up_ticks +
				objective_color->custom.objective.fade_ticks;
		}
		else
		{
			error(
				_error_silent,
				"objective text MUST only be text, no icons");
		}
	}

	return;
}

void scripted_hud_set_timer_time(
	short minutes,
	word seconds)
{
	struct hud_timer_data_definition *timer;
	long time;

	hud_messaging_globals->timer.ticks = 30 * (60 * minutes + seconds);
	timer = &hud_messaging_globals->timer;
	timer->paused = FALSE;
	timer->enabled = TRUE;
	time = game_time_get();
	timer = &hud_messaging_globals->timer;
	timer->reference_time = time;
	timer->corner = PIN(timer->corner, 0, 4);

	return;
}

void scripted_hud_set_timer_warning_cutoff(
	short minutes,
	word seconds)
{
	hud_messaging_globals->timer.flash_cutoff = 30 * (60 * minutes + seconds);
	return;
}

void scripted_hud_set_timer_position(
	short x,
	short y,
	short corner)
{
	struct hud_messaging_globals_definition *globals = hud_messaging_globals;

	globals->timer.position.n[0] = x;
	globals->timer.position.n[1] = y;
	globals->timer.corner = PIN(corner, 0, 4);

	return;
}

void scripted_hud_show_timer(
	boolean show)
{
	hud_messaging_globals->timer.enabled = show;
	return;
}

/* port: the script timer and the scenario's message count, for network
co-op (port/linux/game/network_coop.c) */
void hud_messaging_port_timer_get(
	struct hud_timer_state *state)
{
	struct hud_timer_data_definition const *timer = &hud_messaging_globals->timer;

	state->reference_time = timer->reference_time;
	state->ticks = timer->ticks;
	state->flash_cutoff = timer->flash_cutoff;
	state->x = timer->position.n[0];
	state->y = timer->position.n[1];
	state->corner = timer->corner;
	state->paused = timer->paused;
	state->enabled = timer->enabled;
}

void hud_messaging_port_timer_set(
	struct hud_timer_state const *state)
{
	struct hud_timer_data_definition *timer = &hud_messaging_globals->timer;

	timer->reference_time = state->reference_time;
	timer->ticks = state->ticks;
	timer->flash_cutoff = state->flash_cutoff;
	timer->position.n[0] = state->x;
	timer->position.n[1] = state->y;
	timer->corner = PIN(state->corner, 0, 4);
	timer->paused = state->paused;
	timer->enabled = state->enabled;
}

short hud_messaging_port_message_count(
	void)
{
	struct scenario *scenario = global_scenario_get();

	return scenario->hud_messages.index != NONE ?
		(short)HUD_MESSAGE_TEXT_DEFINITION_GET(scenario->hud_messages.index)->messages.count : 0;
}

void scripted_hud_pause_timer(
	boolean paused)
{
	struct hud_timer_data_definition *timer = &hud_messaging_globals->timer;
	short now;

	timer->paused = paused;
	if (timer->ticks > 0)
	{
		if (paused)
		{
			now = (short)game_time_get();
			timer->ticks += timer->reference_time - now;
			return;
		}

		now = (short)game_time_get();
		timer->ticks += now - timer->reference_time;
	}

	return;
}

short scripted_hud_get_timer_ticks(
	void)
{
	struct hud_timer_data_definition *timer = &hud_messaging_globals->timer;
	short ticks = 0;

	if (timer->enabled)
	{
		if (timer->ticks == NONE)
		{
			ticks = NONE;
		}
		else if (timer->paused)
		{
			ticks = timer->ticks;
		}
		else
		{
			ticks = (short)(timer->ticks + timer->reference_time - game_time_get());
		}
	}

	return ticks;
}

void scripted_hud_time_code_show(
	boolean show)
{
	if (show)
	{
		time_code_time = game_time_get();
		time_code_stop_time = time_code_time;
		return;
	}
	time_code_time = NONE;

	return;
}

void scripted_hud_time_code_start(
	boolean start)
{
	if (start)
	{
		time_code_time += game_time_get() - time_code_stop_time;
		time_code_stop_time = NONE;
		return;
	}
	time_code_stop_time = game_time_get();

	return;
}

void scripted_hud_time_code_reset(
	void)
{
	long time = game_time_get();

	time_code_time = time;
	if (time_code_stop_time != NONE)
		time_code_stop_time = time;

	return;
}

void hud_render_timer(
	void)
{
	struct hud_timer_data_definition *timer = &hud_messaging_globals->timer;

	if (timer->enabled)
	{
		struct hud_absolute_placement_definition placement = { timer->corner };
		struct number_hud_element_definition numbers;
		long current_time = game_time_get();
		short flash = FALSE;
		short digit_advance = 0;
		short timer_ticks = scripted_hud_get_timer_ticks();
		long hud_number_index;

		numbers.digits = 2;
		numbers.fractional_digits = 4;
		numbers.number_flags = FLAG(_hud_number_show_all_leading_zeros_bit);
		numbers.placement.offset = timer->position;
		numbers.placement.multiplayer_scaling_flags = 0;
		numbers.placement.scale.i = 1.0f;
		numbers.placement.scale.j = 1.0f;

		hud_number_index = interface_get_tag_index(_interface_hud_digits);
		if (hud_number_index != NONE)
		{
			struct hud_number_definition *hud_number =
				HUD_NUMBER_DEFINITION_GET(hud_number_index);

			digit_advance = (short)(long)((real)hud_number->screen_width * 2.0f);
		}

		switch (timer->corner)
		{
		case _hud_corner_top_left:
		case _hud_corner_bottom_left:
			break;

		case _hud_corner_top_right:
		case _hud_corner_bottom_right:
			numbers.placement.offset.x += 5 * digit_advance;
			digit_advance = -digit_advance;
			break;

		case _hud_corner_center:
			numbers.placement.offset.x -= 3 * digit_advance;
			break;

		default:
			match_assert(
				"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
				0x1F8,
				!"unreachable");
			break;
		}

		if (timer_ticks > 0)
		{
			numbers.colors = hud_globals->timer_definition.color;
			{
				short flash_cutoff = timer->flash_cutoff;

				if (timer_ticks <= flash_cutoff)
				{
					flash = TRUE;
					if (timer->ticks > flash_cutoff)
					{
						timer->ticks = flash_cutoff;
						timer->reference_time =
							flash_cutoff - timer_ticks + current_time;
					}
				}
			}
		}
		else
		{
			long reference_time = timer->reference_time;

			timer->ticks = NONE;
			numbers.colors = hud_globals->timer_definition.time_up_color;
			flash = TRUE;
			if (reference_time == NONE)
				timer->reference_time = game_time_get();
		}

		{
			short clamped_ticks = MAX(timer_ticks, 0);
			short total_seconds = clamped_ticks / TICKS_PER_SECOND;
			double offset_advance;

			hud_draw_numbers(
				render.local_player_index,
				&placement,
				&numbers,
				total_seconds / SECONDS_PER_MINUTE,
				NONE,
				flash,
				timer->reference_time,
				2.0f);

			offset_advance = (double)digit_advance * 2.5;
			numbers.placement.offset.x = (short)(long)(
				(double)numbers.placement.offset.x + offset_advance);
			hud_draw_numbers(
				render.local_player_index,
				&placement,
				&numbers,
				total_seconds % SECONDS_PER_MINUTE,
				NONE,
				flash,
				timer->reference_time,
				2.0f);

			numbers.placement.offset.x = (short)(long)(
				(double)numbers.placement.offset.x + offset_advance);
			hud_draw_numbers(
				render.local_player_index,
				&placement,
				&numbers,
				100 * (clamped_ticks % TICKS_PER_SECOND) / TICKS_PER_SECOND,
				NONE,
				flash,
				timer->reference_time,
				2.0f);
		}
	}

	/* port: the time code is a tool of Bungie's: some of the campaign's
	cutscene scripts turn it on (time_code_show), and the Xbox's game drew
	no debug text, so the players never saw it. Drawn only with
	debug.time_code */
	if (time_code_time != NONE && config_boolean("debug.time_code"))
	{
		long stop_time = time_code_stop_time;

		if (stop_time == NONE)
			stop_time = game_time_get();
		sprintf(temporary, "%d", stop_time - time_code_time);
		render_debug_string(TRUE, temporary);
	}

	return;
}

#ifdef HALO_GAME_BROWSER
/* port: a game type's numbers in the HUD's own style, the script timer's
(hud_render_timer): its digits, and the HUD globals' timer colors (Bomb's
round, game_engine_bomb.c). Each is placed in pixels from the middle of the
view, as the digits are drawn, so it keeps to the middle at any shape of
screen */

/* the digits' colon (hud_draw.c's _hud_number_colon_index) */
#define HUD_PORT_COLON_INDEX 11
/* (hud_draw.c's _bitmap_group_type_interface_bitmaps) */
#define HUD_PORT_INTERFACE_BITMAPS 4

/* a digit's advance (the digits' screen width), at a scale */
static real hud_port_digit_advance(
	real scale)
{
	long hud_number_index = interface_get_tag_index(_interface_hud_digits);

	if (hud_number_index == NONE)
		return 0.0f;
	return (real)HUD_NUMBER_DEFINITION_GET(hud_number_index)->screen_width * scale;
}

/* a number centered on a point (pixels from the view's middle); a flashing
one in the timer's flash, else in this color */
static void hud_port_draw_number(
	short local_player_index,
	real x,
	real y,
	short value,
	pixel32 color,
	boolean flashing,
	long flash_reference_time,
	real scale,
	boolean two_digits)
{
	struct hud_absolute_placement_definition placement;
	struct number_hud_element_definition numbers;

	csmemset(&placement, 0, sizeof(placement));
	csmemset(&numbers, 0, sizeof(numbers));
	placement.corner = _hud_anchor_center;
	numbers.placement.offset.x = (short)(long)x;
	numbers.placement.offset.y = (short)(long)y;
	numbers.placement.scale.i = 1.0f;
	numbers.placement.scale.j = 1.0f;
	numbers.colors = hud_globals->timer_definition.color;
	numbers.colors.color = color;
	numbers.digits = (char)(two_digits || value > 9 ? 2 : 1);
	numbers.number_flags = FLAG(_hud_number_show_all_leading_zeros_bit);
	hud_draw_numbers(local_player_index, &placement, &numbers, value, NONE,
		(short)(flashing ? FLAG(_hud_draw_flashing_bit) : 0), flash_reference_time, scale);
}

/* the digits' colon, centered on a point */
static void hud_port_draw_colon(
	short local_player_index,
	real x,
	real y,
	pixel32 color,
	real scale)
{
	long hud_number_index = interface_get_tag_index(_interface_hud_digits);
	struct hud_absolute_placement_definition placement;
	struct hud_placement_definition offset;
	struct bitmap_data const *bitmap = NULL;
	real_rectangle2d const *clip = NULL;
	struct hud_number_definition *hud_number;
	point2d point;

	if (hud_number_index == NONE)
		return;
	hud_number = HUD_NUMBER_DEFINITION_GET(hud_number_index);
	csmemset(&placement, 0, sizeof(placement));
	csmemset(&offset, 0, sizeof(offset));
	placement.corner = _hud_anchor_center;
	offset.offset.x = (short)(long)x;
	offset.offset.y = (short)(long)y;
	offset.scale.i = 1.0f;
	offset.scale.j = 1.0f;
	hud_calculate_point(local_player_index, &placement, &offset, NULL, local_player_count() > 1, scale, &point);
	hud_retrieve_bitmap_and_bounding_rect(hud_number->number_bitmap.index, 0, HUD_PORT_COLON_INDEX, &bitmap, &clip);
	if (bitmap && _texture_cache_bitmap_get_hardware_format((struct bitmap_data *)bitmap, FALSE, TRUE))
	{
		hud_draw_bitmap_direct(bitmap, _hud_anchor_center, &point, clip, scale, 0.0f, color,
			bitmap_group_get(hud_number->number_bitmap.index)->type == HUD_PORT_INTERFACE_BITMAPS);
	}
}

/* the view's half height, in the digits' pixels */
static real hud_port_half_height(
	void)
{
	return (real)(render.camera.window_bounds.y1 - render.camera.window_bounds.y0) * 0.5f;
}

void hud_render_round(
	short local_player_index,
	long ticks,
	long warning_ticks,
	long red_score,
	pixel32 red_color,
	long blue_score,
	pixel32 blue_color)
{
	real advance = hud_port_digit_advance(1.0f);
	real y = -hud_port_half_height() + 2.0f * advance;
	real half_width = 0.0f;

	if (advance <= 0.0f)
		return;
	/* the clock: minutes and seconds, as the timer has them */
	if (ticks != NONE)
	{
		long seconds = (MAX(ticks, 0) + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
		short minutes = (short)MIN(seconds / 60, 99);
		real minute_digits = minutes > 9 ? 2.0f : 1.0f;
		boolean flashing = ticks <= warning_ticks;
		pixel32 color = ticks > 0 ? hud_globals->timer_definition.color.color :
			hud_globals->timer_definition.time_up_color.color;
		real x;

		half_width = (minute_digits + 3.0f) * advance * 0.5f;
		x = -half_width;
		hud_port_draw_number(local_player_index, x + minute_digits * advance * 0.5f, y, minutes, color,
			flashing && ticks > 0, 0, 1.0f, FALSE);
		x += minute_digits * advance;
		hud_port_draw_colon(local_player_index, x + advance * 0.5f, y, color, 1.0f);
		x += advance;
		hud_port_draw_number(local_player_index, x + advance, y, (short)(seconds % 60), color,
			flashing && ticks > 0, 0, 1.0f, TRUE);
	}
	/* each team's score beside it, red's left and blue's right */
	if (red_score != NONE)
	{
		hud_port_draw_number(local_player_index, -(half_width + 2.5f * advance), y, (short)MIN(red_score, 99),
			red_color, FALSE, 0, 1.0f, FALSE);
	}
	if (blue_score != NONE)
	{
		hud_port_draw_number(local_player_index, half_width + 2.5f * advance, y, (short)MIN(blue_score, 99),
			blue_color, FALSE, 0, 1.0f, FALSE);
	}
}

void hud_render_large_count(
	short local_player_index,
	long value)
{
	/* (four times the digits, in the upper half of the view, flashing as
	the timer does near its end) */
	real advance = hud_port_digit_advance(1.0f);

	if (advance <= 0.0f || value < 0)
		return;
	hud_port_draw_number(local_player_index, 0.0f, -hud_port_half_height() * 0.4f, (short)MIN(value, 99),
		hud_globals->timer_definition.color.color, TRUE, 0, 4.0f, FALSE);
}
#endif

void hud_set_state_message(
	short local_player_index,
	short message_index)
{
	if (!hud_scripted_globals->show_hud_help_text)
	{
		long hud_messages_index = hud_globals->messaging.hud_messages.index;

		if (hud_messages_index != NONE)
		{
			struct hud_messaging_globals_definition *globals = hud_messaging_globals;
			struct hud_messaging_datum_definition *datum =
				&globals->message_data[local_player_index];

			if (message_index != NONE)
			{
				struct hud_message_text_definition *hud_messages =
					HUD_MESSAGE_TEXT_DEFINITION_GET(hud_messages_index);

				if (message_index < hud_messages->messages.count)
				{
					datum->state_message.state_message = TAG_BLOCK_GET_ELEMENT(
						&hud_messages->messages,
						message_index,
						struct hud_state_message_definition);
					datum->state_message.is_text_flags = 0;
				}
				else
				{
					message_index = NONE;
				}
			}

			datum->state_message.valid = message_index != NONE;
		}
	}

	return;
}

void
hud_set_state_message_icon(
	short local_player_index,
	short custom_icon_index,
	struct icon_hud_element_definition const *icon)
{
	struct hud_messaging_datum_definition *datum =
		&hud_messaging_globals->message_data[local_player_index];

	if (datum->state_message.valid &&
		!hud_scripted_globals->show_hud_help_text &&
		datum->state_message.state_message)
	{
		datum->state_message.info[custom_icon_index].icon = icon;
		datum->state_message.is_text_flags &= ~(1 << custom_icon_index);
	}

	return;
}

void
hud_set_state_message_text(
	short local_player_index,
	short custom_icon_index,
	short icon_string_index,
	boolean uses_scenario_names)
{
	struct hud_messaging_datum_definition *datum =
		&hud_messaging_globals->message_data[local_player_index];

	if (datum->state_message.valid &&
		!hud_scripted_globals->show_hud_help_text &&
		datum->state_message.state_message)
	{
		datum->state_message.info[custom_icon_index].text.string_index = icon_string_index;
		datum->state_message.info[custom_icon_index].text.uses_scenario_names = uses_scenario_names;
		datum->state_message.is_text_flags |= 1 << custom_icon_index;
	}

	return;
}

void
hud_enable_custom_state_message(
	short local_player_index,
	boolean enabled)
{
	struct hud_messaging_datum_definition *datum =
		&hud_messaging_globals->message_data[local_player_index];

	datum->leave_first_line_blank |= datum->state_message.valid != enabled;
	datum->state_message.valid = enabled;
	datum->state_message.state_message = NULL;
	if (enabled)
	{
		datum->state_message.state_message = NULL;
		ustrncpy(
			datum->state_message.message_buffer,
			L"",
			MAXIMUM_HUD_STATE_MESSAGE_TEXT_LENGTH - 1);
	}
	datum->custom_message = enabled;

	return;
}

void hud_set_state_text(
	short local_player_index,
	wchar_t const *message)
{
	struct hud_messaging_datum_definition *datum =
		&hud_messaging_globals->message_data[local_player_index];

	ustrncpy(
		datum->state_message.message_buffer,
		message,
		MAXIMUM_HUD_STATE_MESSAGE_TEXT_LENGTH - 1);
	datum->state_message.message_buffer[MAXIMUM_HUD_STATE_MESSAGE_TEXT_LENGTH - 1] = L'\0';

	return;
}

wchar_t *hud_messaging_get_objective(
	void)
{
	wchar_t *result = NULL;

	if (hud_messaging_globals->objective.message)
	{
		struct scenario *scenario = global_scenario_get();
		struct hud_message_text_definition *hud_messages =
			HUD_MESSAGE_TEXT_DEFINITION_GET(scenario->hud_messages.index);
		struct hud_state_message_definition *message =
			hud_messaging_globals->objective.message;
		struct hud_state_message_element *element = TAG_BLOCK_GET_ELEMENT(
			&hud_messages->elements,
			message->element_start_index,
			struct hud_state_message_element);

		match_vassert(
			"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
			0x2A2,
			message->element_count == 1,
			"message->element_count==1");
		match_vassert(
			"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
			0x2A3,
			element->type == _hud_message_type_text,
			"element->type==_hud_message_type_text");

		result = tag_data_get_pointer(
			&hud_messages->text_data,
			message->text_start_index * sizeof(wchar_t),
			element->data * sizeof(wchar_t));
	}

	return result;
}

void scripted_hud_messages_clear(
	void)
{
	struct hud_messaging_datum_definition *datum = hud_messaging_globals->message_data;
	long datum_count = NUMBER_OF_HUD_MESSAGING_DATUMS;

	network_coop_note_hud(_coop_hud_messages_clear, 0);
	do
	{
		struct hud_message_definition *message = datum->messages;
		long message_count = NUMBER_OF_HUD_MESSAGES_PER_DATUM;

		do
		{
			message->valid = FALSE;
			message++;
		}
		while (--message_count);

		datum++;
	}
	while (--datum_count);

	return;
}

long hud_get_font_index(
	void)
{
	if (local_player_count() > 1 &&
		hud_msg_def->multi_player_font.index != NONE)
	{
		return hud_msg_def->multi_player_font.index;
	}

	return hud_msg_def->single_player_font.index;
}

/* port: the HUD's smaller font (its split screen's), for text set beside
the Shadowrun prototype's slot boxes (port/common/modes/shadowrun/game/shadowrun_buy_menu.c) */
long hud_get_small_font_index(
	void)
{
	if (hud_msg_def->multi_player_font.index != NONE)
		return hud_msg_def->multi_player_font.index;
	return hud_msg_def->single_player_font.index;
}

real_argb_color *hud_get_text_color(
	real_argb_color *result)
{
	*result = hud_msg_def->state_color;

	return result;
}

void hud_messaging_globals_update(
	void)
{
	hud_messaging_globals->magic_number = 0;
	return;
}

#ifdef HALO_PORT_CHAT
/* port (#2974): whether a line has a Quake color code (a kill feed name's) */
static boolean hud_message_port_has_codes(
	wchar_t const *text)
{
	for (; text && *text; text++)
	{
		if (text[0] == L'^' && text[1])
			return TRUE;
	}
	return FALSE;
}
#endif

void hud_print_message(
	short local_player_index,
	wchar_t const *message_text)
{
	if (local_player_index != NONE)
	{
		struct hud_messaging_datum_definition *datum =
			&hud_messaging_globals->message_data[local_player_index];
		struct hud_message_definition *message = find_free_hud_message(
			datum,
			NONE,
			0);

		ustrncpy(message->text, message_text, NUMBEROF(message->text));
		message->item_definition_index = NONE;
		message->time = game_time_get();
		message->valid = TRUE;
		message->magic_number = hud_messaging_globals->magic_number++;
		datum->leave_first_line_blank = FALSE;
#ifdef HALO_MEDAL_ICONS
		/* port: the medals of the kill this line tells of (display.medals) */
		medal_hud_printed(local_player_index, message->time, message->magic_number);
#endif
	}

	return;
}

/* port: a bystander's kill feed line (game_engine.c's kill feed) only in a
free line: it never takes the place of a pickup or the player's own
messages, which still take the oldest's. From OpenCE #958 by chester */
void hud_print_kill_feed_message(
	short local_player_index,
	wchar_t const *message_text)
{
	if (local_player_index != NONE)
	{
		struct hud_messaging_datum_definition *datum =
			&hud_messaging_globals->message_data[local_player_index];

		if (!find_free_hud_message(datum, NONE, 0)->valid)
			hud_print_message(local_player_index, message_text);
	}

	return;
}

void hud_add_item_message(
	short local_player_index,
	long item_definition_index,
	short quantity,
	char message_offset)
{
	if (local_player_index != NONE)
	{
		struct hud_messaging_datum_definition *datum =
			&hud_messaging_globals->message_data[local_player_index];
		struct hud_message_definition *message = find_free_hud_message(
			datum,
			item_definition_index,
			message_offset);

		if (!message->valid)
			message->quantity = 0;
		message->quantity += quantity;
		message->item_definition_index = item_definition_index;
		message->message_offset = message_offset;
		message->time = game_time_get();
		message->valid = TRUE;
		message->magic_number = hud_messaging_globals->magic_number++;
		datum->leave_first_line_blank = FALSE;
	}

	return;
}

void hud_broadcast_team_message(
	long victim_player_index,
	wchar_t const *message)
{
	if (game_engine_running())
	{
		short local_player_index;

		for (local_player_index = 0;
			local_player_index < MAXIMUM_LOCAL_PLAYERS;
			local_player_index++)
		{
			long player_index = local_player_get_player_index(local_player_index);

			if (player_index != NONE &&
				player_get(player_index)->team_index == player_get(victim_player_index)->team_index)
			{
				hud_print_message(local_player_index, message);
			}
		}
	}

	return;
}

/* ---------- private code */

static struct hud_message_definition *find_free_hud_message(
	struct hud_messaging_datum_definition *datum,
	long item_definition_index,
	char message_offset)
{
	struct hud_message_definition *result = NULL;
	long oldest_time = LONG_MAX;
	short oldest_message_index = 0;
	short message_index = 0;

	do
	{
		struct hud_message_definition *message = &datum->messages[message_index];

		if ((item_definition_index != NONE &&
			item_definition_index == message->item_definition_index &&
			message_offset == message->message_offset) || !message->valid)
		{
			result = message;
			if (item_definition_index == NONE ||
				item_definition_index == message->item_definition_index)
			{
				break;
			}
		}
		else if (oldest_time > message->time)
		{
			oldest_time = message->time;
			oldest_message_index = message_index;
		}

		message_index++;
	}
	while ((word)message_index < NUMBER_OF_HUD_MESSAGES_PER_DATUM);

	if (!result)
		result = &datum->messages[oldest_message_index];

	return result;
}

static long compare_messages(
	struct hud_message_definition const *message_a,
	struct hud_message_definition const *message_b)
{
	long difference = message_b->time - message_a->time;

	if (!difference)
	{
		difference = message_b->item_definition_index - message_a->item_definition_index;
		if (!difference)
			difference = message_b->magic_number - message_a->magic_number;
	}

	return difference;
}

void hud_messaging_update(
	short local_player_index)
{
	if (!cinematic_in_progress() &&
		local_player_index != NONE &&
		game_engine_hud_draw_messages(local_player_get_player_index(local_player_index)))
	{
		long font_index = hud_get_font_index();
		boolean split_screen = local_player_count() > 1;
		point2d screen_point;
		struct font_header *font;
		short line_top;
		short line_height;
		short first_line_height;
		struct hud_messaging_datum_definition *datum;
		short maximum_message_count;
		boolean objective_active;
		boolean help_active;
		boolean state_active;
		short message_index;
		HALO2(struct hud_messaging_parameters_definition *h2_saved_style = NULL;)

#ifdef HALO_MEDAL_ICONS
		/* port: medals no kill's line took, a line of their own */
		medal_hud_flush(local_player_index);
#endif
		hud_calculate_point(
			local_player_index,
			&hud_msg_def->absolute_placement,
			&hud_msg_def->placement,
			NULL,
			local_player_count() > 1,
			0.0f,
			&screen_point);
		line_top = screen_point.y;
		font = font_definition_get(font_index);
		if (split_screen)
		{
			line_height = font->leading_height + font->ascending_height;
			line_top -= split_screen_hud_message_offset;
		}
		else
		{
			line_height = font->leading_height +
				font->descending_height +
				font->ascending_height;
			/* port: Shadowrun mode's HUD has its top left where these start:
			under it (port/common/modes/shadowrun/game/shadowrun_mode.c) */
			line_top = shadowrun_mode_hud_messages_top(line_top);
		}
		first_line_height = line_height;
		HALO2({ /* port: a Halo 2 level's lines as Halo 2 writes them (h2_hud.c h2_hud_messages_style: its HUD's top left, 60 of its pixels down; its HUD globals' colour, times and spacing) */ boolean h2_hud_messages_style(short local_player_index, struct hud_messaging_parameters_definition *style, point2d *point); static struct hud_messaging_parameters_definition h2_style; h2_style = *hud_msg_def; if (h2_hud_messages_style(local_player_index, &h2_style, &screen_point)) { h2_saved_style = hud_msg_def; hud_msg_def = &h2_style; line_top = screen_point.y; } })
		datum = &hud_messaging_globals->message_data[render.local_player_index];
		maximum_message_count = 4 - (local_player_count() > 1);
		objective_active = hud_messaging_globals->objective.message &&
			hud_messaging_globals->objective.uptime;
		help_active = hud_scripted_globals->show_hud_help_text &&
			hud_messaging_globals->help_message;
		/* port: Stubbs mode only: its scripts show the help text to one
		player of two (show_hud_help_text_for_player,
		port/common/modes/stubbs/game/stubbs_functions.c) */
		if (help_active && stubbs_mode_active() && stubbs_functions_help_text_hidden_from(render.local_player_index))
		{
			help_active = FALSE;
		}
		state_active = datum->state_message.valid &&
			(datum->state_message.state_message || datum->state_message.message_buffer[0]);

		if (objective_active || help_active || state_active)
		{
			struct hud_state_message_runtime_definition *state_message = &datum->state_message;
			struct game_input_preferences preferences;
			real_argb_color state_color;
			pixel32 pixel_color;
			rectangle2d line_bounds;
			rectangle2d line_cursor;

			input_abstraction_get_local_player_preferences(
				local_player_index,
				&preferences);
			if (objective_active)
			{
				struct hud_color_definition *objective_color =
					&hud_globals->messaging.objective_color;
				long objective_start_time = game_time_get() +
					hud_messaging_globals->objective.uptime -
					objective_color->custom.objective.up_ticks -
					objective_color->custom.objective.fade_ticks;

				pixel32_to_real_argb_color(
					get_flash_color(objective_color, objective_start_time),
					&state_color);
				state_color.alpha *= MIN(
					(real)hud_messaging_globals->objective.uptime /
						objective_color->custom.objective.fade_ticks,
					1.0f);
				pixel_color = real_argb_color_to_pixel32(&state_color);
			}
			else if (help_active)
			{
				if (hud_messaging_globals->use_flash)
				{
					pixel_color = get_flash_color(
						&hud_globals->messaging.color,
						hud_messaging_globals->flash_start_time);
				}
				else if (!TEST_FLAG(
					hud_globals->messaging.color.flash_flags,
					_hud_flash_reverse_colors_bit))
				{
					pixel_color = hud_globals->messaging.color.color;
				}
				else
				{
					pixel_color = hud_globals->messaging.color.flash_color;
				}
				pixel32_to_real_argb_color(pixel_color, &state_color);
			}
			else
			{
				state_color = hud_msg_def->state_color;
				pixel_color = real_argb_color_to_pixel32(&state_color);
			}

			/* port: to display.hud_safe_zone's right edge ("xbox": the
			window's) */
			hud_safe_zone_bounds(&line_bounds);
			line_bounds.x0 = screen_point.x;
			line_bounds.x1 = line_bounds.x1 -
				render.camera.viewport_bounds.x0;
			line_bounds.y0 = line_top;
			line_bounds.y1 = line_top + 5 * line_height;
			line_cursor = line_bounds;
			hud_message_spacing_reset();
			draw_string_set_draw_mode(
				font_index,
				NONE,
				_text_justification_left,
				0,
				&state_color);

			if (!objective_active && !help_active &&
				!datum->state_message.state_message)
			{
				if (datum->state_message.message_buffer[0])
				{
					render_state_text(
						&line_bounds,
						&line_cursor,
						datum->state_message.message_buffer,
						TRUE);
				}
			}
			else
			{
				struct hud_message_text_definition *hud_messages;
				struct hud_state_message_definition *message;
				word text_position;
				short element_index;

				if (objective_active)
				{
					struct scenario *scenario;

					match_vassert(
						"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
						0x420,
						hud_messaging_globals->objective.message &&
							hud_messaging_globals->objective.uptime,
						"hud_messaging_globals->objective.message && hud_messaging_globals->objective.uptime");
					hud_messaging_globals->objective.uptime = MAX(
						hud_messaging_globals->objective.uptime - game_time_get_elapsed(),
						0);
					scenario = global_scenario_get();
					hud_messages = HUD_MESSAGE_TEXT_DEFINITION_GET(
						scenario->hud_messages.index);
					message = hud_messaging_globals->objective.message;
				}
				else if (help_active)
				{
					struct scenario *scenario = global_scenario_get();

					hud_messages = HUD_MESSAGE_TEXT_DEFINITION_GET(
						scenario->hud_messages.index);
					message = hud_messaging_globals->help_message;
				}
				else
				{
					match_vassert(
						"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
						0x42C,
						state_active,
						"show_state_message");
					hud_messages = HUD_MESSAGE_TEXT_DEFINITION_GET(
						hud_globals->messaging.hud_messages.index);
					message = datum->state_message.state_message;
				}

				text_position = message->text_start_index;
				for (element_index = 0;
					element_index < message->element_count;
					element_index++)
				{
					struct hud_state_message_element *element = TAG_BLOCK_GET_ELEMENT(
						&hud_messages->elements,
						message->element_start_index + element_index,
						struct hud_state_message_element); HALO2(if (state_active && !objective_active && !help_active && hud_h2_prompt_tail[local_player_index] && hud_h2_prompt_message[local_player_index] == (void const *)message && element_index > 0 && TAG_BLOCK_GET_ELEMENT(&hud_messages->elements, message->element_start_index + element_index - 1, struct hud_state_message_element)->type == _hud_message_type_icon) { render_state_text(&line_bounds, &line_cursor, hud_h2_prompt_tail[local_player_index], FALSE); break; })

					switch (element->type)
					{
					case _hud_message_type_text:
						{
							wchar_t const *text = tag_data_get_pointer(
								&hud_messages->text_data,
								text_position * sizeof(wchar_t),
								element->data * sizeof(wchar_t));
							rectangle2d text_bounds;
							wchar_t pressed_text[128];

							/* port: a stick clicked in ("Click in [R] to zoom the
							sniper rifle") is a key pressed where the next icon
							is drawn as the keyboard's key */
							if (element_index + 1 < message->element_count)
							{
								struct hud_state_message_element *next = TAG_BLOCK_GET_ELEMENT(
									&hud_messages->elements,
									message->element_start_index + element_index + 1,
									struct hud_state_message_element);
								wchar_t key_text[48];

								if (next->type == _hud_message_type_icon &&
									hud_message_icon_type(next->data) <= _icon_look &&
									input_abstraction_port_icon_key(
										local_player_index,
										hud_message_icon_type(next->data),
										FALSE,
										key_text,
										NUMBEROF(key_text)))
								{
									text = hud_message_port_key_verb(text, pressed_text, NUMBEROF(pressed_text));
								}
							}
							HALO2(if (halo3_mode_active() && state_active && !objective_active && !help_active && hud_h2_prompt_tail[local_player_index] && hud_h2_prompt_message[local_player_index] == (void const *)message) text = hud_message_h3_hold_verb(local_player_index, text);)
							hud_message_text_place(&line_bounds, &line_cursor, text, &text_bounds);
							line_cursor.x0 -= HALO2_ELSE(h2_font_is_halo2(hud_get_font_index()) ? 0 : 3, 3);
							text_bounds.x0 = line_bounds.x0;
							rasterizer_draw_unicode_string(
								&text_bounds,
								NULL,
								NULL,
								0,
								text);
							line_bounds.y0 = line_cursor.y0;
							text_position += element->data;
						}
						break;

					case _hud_message_type_icon:
						{
							short icon_index = NONE;
							short icon_type = hud_message_icon_type(element->data);
							wchar_t key_text[48];

							/* port: the keyboard's key, "[E]", in place of the
							controller's button while the keyboard or mouse was
							used last (input_abstraction_port_icon_key) */
							if (icon_type <= _icon_look &&
								input_abstraction_port_icon_key(
									local_player_index,
									icon_type,
									FALSE,
									key_text,
									NUMBEROF(key_text)))
							{
								render_state_text(&line_bounds, &line_cursor, key_text, FALSE);
								break;
							}

							if (icon_type > _icon_right_stick)
							{
								if (icon_type <= _icon_look)
								{
									if (icon_type <= _icon_accept)
									{
										icon_index = preferences.game_control_to_xbox_buttons[
											button_mappings[icon_type - _icon_action]]; HALO2({ wchar_t const *halo2_button = HALO2_PROMPT_BUTTON_TEXT(icon_index); if (halo2_button) { render_state_text(&line_bounds, &line_cursor, halo2_button, FALSE); break; } })
									}
									else
									{
										icon_index = button_mappings[icon_type - _icon_action];
									}
								}
								else if (!hud_scripted_globals->show_hud_help_text)
								{
									short custom_index = icon_type - _icon_custom_1;

									match_vassert(
										"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
										0x457,
										custom_index < NUMBER_OF_HUD_CUSTOM_ICONS,
										"custom_index<NUMBER_OF_HUD_CUSTOM_ICONS");
									/* port: the icon is the map's (a message element's
									data, retail up to custom 2) and indexes the message's
									8 custom icons: one past them is not drawn, said once */
									if (custom_index >= NUMBER_OF_HUD_CUSTOM_ICONS)
									{
										static boolean bad_custom_icon_reported = FALSE;

										if (!bad_custom_icon_reported)
										{
											bad_custom_icon_reported = TRUE;
											error(
												_error_silent,
												"hud message uses custom icon %d (of %d)",
												custom_index,
												NUMBER_OF_HUD_CUSTOM_ICONS);
										}
										break;
									}
									if (TEST_FLAG(state_message->is_text_flags, custom_index))
									{
										short string_index = state_message->info[custom_index].text.string_index;

										if (string_index == HUD_STATE_TEXT_GENERIC_VEHICLE)
										{
											render_state_text(
												&line_bounds,
												&line_cursor,
												L"vehicle",
												FALSE);
										}
										else if (string_index != NONE)
										{
											if (state_message->info[custom_index].text.uses_scenario_names)
											{
												match_vassert(
													"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
													0x460,
													global_scenario_get()->custom_object_names.index != NONE,
													"global_scenario_get()->custom_object_names.index!=NONE");
												render_state_text(
													&line_bounds,
													&line_cursor,
													unicode_string_list_get_string(
														global_scenario_get()->custom_object_names.index,
														string_index),
													FALSE);
											}
											else
											{
												render_state_text(
													&line_bounds,
													&line_cursor,
													unicode_string_list_get_string(
														hud_globals->messaging.alternate_icon_text.index,
														string_index),
													FALSE);
											}
										}
										else
										{
											render_state_text(
												&line_bounds,
												&line_cursor,
												L"<unknown>",
												FALSE);
										}
									}
									else
									{
										struct icon_hud_element_definition const *icon =
											state_message->info[custom_index].icon;

										if (icon)
										{
											HALO2(if (__extension__ ({ boolean h3_hud_prompt_weapon_draw(short local_player_index, void const *icon, rectangle2d const *line_bounds, rectangle2d *cursor_bounds, pixel32 color); /* port: a Halo 3 weapon's own picture, the HUD font's character its prompt names (h3_hud_messages.c) */ h3_hud_prompt_weapon_draw(local_player_index, icon, &line_bounds, &line_cursor, pixel_color); })) { } else)
											render_state_bitmap(
												&line_bounds,
												&line_cursor,
												pixel_color,
												icon);
										}
										else
										{
											error(
												_error_silent,
												"help message using old code. get latest code and tags.");
										}
									}
									break;
								}
								else
								{
									/* Help text has no custom icons. Leave this one out.
									The button icon list is the wrong list, and its index
									is still NONE. */
									static boolean help_custom_icon_reported = FALSE;

									if (!help_custom_icon_reported)
									{
										help_custom_icon_reported = TRUE;
										error(_error_silent, "help text cannot use custom icons");
									}
									break;
								}
							}
							else
							{
								icon_index = icon_type;
							}

							if (icon_index >= 0 && icon_index < hud_globals->messaging.button_icons.count)
							{
								struct icon_hud_element_definition const *icon;

								icon_index = remap_sticks_for_local_player(
									icon_index,
									local_player_index);
								icon = TAG_BLOCK_GET_ELEMENT(
									&hud_globals->messaging.button_icons,
									icon_index,
									struct icon_hud_element_definition);
								if (TEST_FLAG(icon->flags, _hud_icon_use_text_bit))
								{
									real_argb_color text_color;
									wchar_t const *icon_text;
									rectangle2d text_bounds;

									if (TEST_FLAG(icon->flags, _hud_icon_use_color_bit))
									{
										pixel32_to_real_argb_color(pixel_color, &text_color);
										draw_string_set_draw_mode(
											font_index,
											NONE,
											_text_justification_left,
											0,
											&text_color);
									}
									icon_text = unicode_string_list_get_string(
										hud_globals->messaging.alternate_icon_text.index,
										icon->text_index);
									draw_string_set_indents(line_cursor.x0 - line_bounds.x0, 0);
									draw_unicode_string_compute_bounds(
										&line_bounds,
										icon_text,
										&text_bounds,
										&line_cursor);
									line_cursor.x0 -= HALO2_ELSE(h2_font_is_halo2(hud_get_font_index()) ? 0 : 3, 3);
									text_bounds.x0 = line_bounds.x0;
									rasterizer_draw_unicode_string(
										&text_bounds,
										NULL,
										NULL,
										0,
										icon_text);
									line_bounds.y0 = line_cursor.y0;
									draw_string_set_draw_mode(
										font_index,
										NONE,
										_text_justification_left,
										0,
										&state_color);
								}
								else
								{
									/* port: which button it is (input.hud_buttons) */
									hud_message_button_index = icon_index;
									render_state_bitmap(
										&line_bounds,
										&line_cursor,
										pixel_color,
										icon);
									hud_message_button_index = NONE;
								}
							}
							else
							{
								rectangle2d text_bounds;

								draw_string_set_indents(line_cursor.x0 - line_bounds.x0, 0);
								draw_unicode_string_compute_bounds(
									&line_bounds,
									L"<no button icon>",
									&text_bounds,
									&line_cursor);
								line_cursor.x0 -= HALO2_ELSE(h2_font_is_halo2(hud_get_font_index()) ? 0 : 3, 3);
								text_bounds.x0 = line_bounds.x0;
								rasterizer_draw_unicode_string(
									&text_bounds,
									NULL,
									NULL,
									0,
									L"<no button icon>");
								line_bounds.y0 = line_cursor.y0;
							}
						}
						break;

					default:
						match_assert(
							"c:\\halo\\SOURCE\\interface\\hud_messaging.c",
							0x4A7,
							!"unreachable");
						break;
					}
				}
			}

			draw_string_set_indents(0, 0);
			line_height = first_line_height;
			line_top = line_cursor.y1;
		}

		if (!objective_active && !help_active &&
			(datum->state_message.valid || datum->leave_first_line_blank))
		{
			if (split_screen)
			{
				line_top = (short)(
					screen_point.y - split_screen_hud_message_offset +
					hud_msg_def->spacing * line_height);
			}
			else
			{
				line_top = (short)(
					screen_point.y + hud_msg_def->spacing * line_height);
			}
			maximum_message_count--;
		}

		qsort(
			datum->messages,
			NUMBEROF(datum->messages),
			sizeof(datum->messages[0]),
			(int (__cdecl *)(void const *, void const *))compare_messages);
		for (message_index = 0;
			message_index < maximum_message_count;
			message_index++)
		{
			struct hud_message_definition *message = &datum->messages[message_index];
			long now;
			long elapsed;
			real_argb_color text_color;
			rectangle2d message_bounds;

			if (!message->valid)
				break;
			now = game_time_get();
			text_color = hud_msg_def->text_color;
			elapsed = now - message->time;
			if ((real)elapsed > hud_msg_def->up_time * TICKS_PER_SECOND)
			{
				real fade = PIN(
					1.0f -
						((real)elapsed - hud_msg_def->up_time * TICKS_PER_SECOND) /
						(hud_msg_def->fade_time * TICKS_PER_SECOND),
					0.0f,
					1.0f);

				text_color.alpha *= (real)pow((double)fade, 1.9f);
			}

			/* port: to display.hud_safe_zone's right edge ("xbox": the
			window's) */
			hud_safe_zone_bounds(&message_bounds);
			message_bounds.x0 = screen_point.x;
			message_bounds.x1 = message_bounds.x1 -
				render.camera.viewport_bounds.x0;
			message_bounds.y0 = line_top;
			message_bounds.y1 = line_top + line_height;
			line_top = (short)(hud_msg_def->spacing * line_height + line_top);
			draw_string_set_draw_mode(
				font_index,
				NONE,
				_text_justification_left,
				0,
				&text_color);

			if (message->item_definition_index != NONE)
			{
				char message_offset;
				struct item_definition *item;
				short string_index;
				wchar_t const *item_text;

				if (message->message_offset == NONE)
					message_offset = message->quantity > 1;
				else
					message_offset = message->message_offset;
				item = item_definition_get(message->item_definition_index);
				string_index = item->item.hud_message_index + message_offset;
				item_text = hud_get_item_string(string_index); HALO2({ /* port: a Halo 2 weapon's "Picked up" line its own name, not its stand-in's (h2_hud.c) */ int h2_hud_weapon_pickup_text(long definition_index, long count, int ammunition, wchar_t *out, long out_count); static wchar_t h2_item_text[128]; if (h2_hud_weapon_pickup_text(message->item_definition_index, message->quantity / MAX(item->item.hud_message_value_scale, 1), message->quantity != 0, h2_item_text, NUMBEROF(h2_item_text))) { item_text = h2_item_text; message_offset = 0; } })
				if ((message->message_offset == NONE && message_offset) ||
					message->quantity)
				{
					wchar_t formatted[256];
					short value_scale = MAX(item->item.hud_message_value_scale, 1);

					/* port: the item's text (the map's) is the format: as
					one only if it takes the count alone, and bounded */
					if (item_text && ustring_format_takes(item_text, "d"))
					{
						usnprintf(formatted, NUMBEROF(formatted), item_text, message->quantity / value_scale);
						formatted[NUMBEROF(formatted) - 1] = 0;
					}
					else
						ustrncpy_terminated(formatted, item_text, NUMBEROF(formatted));
					rasterizer_draw_unicode_string(
						&message_bounds,
						NULL,
						NULL,
						0,
						formatted);
				}
				else
				{
					rasterizer_draw_unicode_string(
						&message_bounds,
						NULL,
						NULL,
						0,
						item_text);
				}
			}
			else
			{
				wchar_t const *words = message->text;

				HALO2({ /* port: a Halo 2 line's picture at its start (its medal's: h2_hud.c), the words after it */ short h2_hud_message_picture(wchar_t c, long font_index, short x, short top, short line_height, real alpha); short across = h2_hud_message_picture(words[0], font_index, message_bounds.x0, message_bounds.y0, line_height, text_color.alpha); if (across) { words++; if (across > 0) message_bounds.x0 += across; } })
#ifdef HALO_PORT_CHAT
				/* port (#2974): a kill feed line's names with color codes
				(game_engine.c's multiplayer_message) drawn in their colors,
				as chat draws them; with chat.colors off, without the codes */
				if (hud_message_port_has_codes(words))
				{
					void chat_draw_name(rectangle2d const *bounds, long font_index, real_argb_color const *color,
						wchar_t const *name, boolean centered);

					chat_draw_name(&message_bounds, font_index, &text_color, words, FALSE);
				}
				else
#endif
				rasterizer_draw_unicode_string(
					&message_bounds,
					NULL,
					NULL,
					0,
					words);
#ifdef HALO_MEDAL_ICONS
				/* (the line's fade, not the text color's own translucence) */
				hud_message_port_medals(local_player_index, message, &message_bounds, font_index,
					hud_msg_def->text_color.alpha > 0.0f ? text_color.alpha / hud_msg_def->text_color.alpha : 0.0f);
#endif
			}
			message->valid = (real)(now - message->time) <
				(hud_msg_def->fade_time + hud_msg_def->up_time) * TICKS_PER_SECOND;
			if (!message->valid)
				message->time = NONE;
		}
		HALO2(if (h2_saved_style) { /* port: where a Halo 2 level's lines may reach - its four, from their top -, so its objective line is drawn under them (h2_script_text.c) */ void h2_script_text_messages_bottom(short local_player_index, short bottom); h2_script_text_messages_bottom(local_player_index, (short)MAX(line_top, screen_point.y + 4 * hud_msg_def->spacing * first_line_height)); })
		HALO2(if (h2_saved_style) hud_msg_def = h2_saved_style;)
	}

	return;
}
