/*
SETTINGS_ROWS_HANDHELD.INC

A handheld's own controls in the Guide's SETTINGS (settings_rows.c includes
this three times: the rows' values, the rows, and their places on the GAME
page): its sticks, a paired controller's layout, and its buttons in the game
being played. Each game has its own buttons, so the other games' rows are
left out (handheld_row_shown). The settings are the port's: a build whose
port_config.c has none of them shows none of the rows (row_shown).
*/

#ifdef SETTINGS_ROWS_HANDHELD_CHOICES

static const char *const handheld_centre_choices[] = { "halo2_3", "auto", "off", NULL };
static const char *const handheld_centre_names[] = { "HALO 2 AND 3", "AUTO", "OFF", NULL };
static const char *const handheld_dead_zone_choices[] = { "small", "medium", "xbox", "5", "10", "15", NULL };
static const char *const handheld_dead_zone_names[] = { "SMALL", "MEDIUM", "XBOX", "XBOX +5%", "XBOX +10%", "XBOX +15%",
	NULL };
static const char *const handheld_sensitivity_choices[] = { "50", "75", "100", "125", "150", "200", NULL };
static const char *const handheld_sensitivity_names[] = { "50%", "75%", "100%", "125%", "150%", "200%", NULL };
static const char *const handheld_crouch_choices[] = { "true", "false", NULL };
static const char *const handheld_crouch_names[] = { "TOGGLE", "HOLD", NULL };
static const char *const handheld_paired_choices[] = { "original", "vita", NULL };
static const char *const handheld_paired_names[] = { "ORIGINAL", "AS THE VITA", NULL };
static const char *const handheld_preset_choices[] = { "vita", "rear_touch", "jumper", NULL };
static const char *const handheld_preset_names[] = { "VITA", "REAR TOUCH", "JUMPER", NULL };
static const char *const handheld_button_choices[] = { "default", "cross", "circle", "square", "triangle", "l", "r", "up",
	"down", "left", "right", "select", "none", NULL };
static const char *const handheld_button_names[] = { "PRESET'S", "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "L", "R",
	"D-PAD UP", "D-PAD DOWN", "D-PAD LEFT", "D-PAD RIGHT", "SELECT", "NONE", NULL };
static const char *const handheld_button_names_halo[] = { "DEFAULT", "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "L", "R",
	"D-PAD UP", "D-PAD DOWN", "D-PAD LEFT", "D-PAD RIGHT", "SELECT", "NONE", NULL };

/* the game whose buttons are in force (controller_layout.c's: 0 Halo, 2 Halo 2, 3 Halo 3) */
static int handheld_game(void)
{
#ifdef HALO_HALO2
	int controller_layout_game(void);

	return controller_layout_game();
#else
	return 0;
#endif
}

/* the buttons' rows of the game being played alone; the paired controller's layout where it has one (not Halo) */
static int handheld_row_shown(const char *key)
{
	int game = handheld_game();
	const char *section = game == 2 ? "vita_buttons_halo2." : game == 3 ? "vita_buttons_halo3." : "vita_buttons_halo.";

	if (!strncmp(key, "vita_buttons_", 13))
		return !strncmp(key, section, strlen(section));
	if (!strcmp(key, "input.paired_layout"))
		return game != 0;
	return 1;
}

/* a game's preset row set back: each of its buttons back to the preset's too */
static void handheld_row_reset(const char *key)
{
	static const char *const actions[] = { "jump", "melee", "action", "switch_weapon", "switch_grenade", "flashlight",
		"equipment", "grenade", "fire", "crouch", "zoom", "scoreboard" };
	size_t length = strlen(key);
	char name[64];
	int index;

	if (strncmp(key, "vita_buttons_", 13) || length < 7 || strcmp(key + length - 7, ".preset"))
		return;
	for (index = 0; index < (int)(sizeof(actions) / sizeof(actions[0])); index++)
	{
		snprintf(name, sizeof(name), "%.*s%s", (int)(length - 6), key, actions[index]);
		if (config_setting_kind(name) >= 0)
			config_reset(name);
	}
}

#endif

#ifdef SETTINGS_ROWS_HANDHELD_ROWS

#define HANDHELD_BUTTON_ROWS(section, names, light_label, light) \
	{ _in_guide, "JUMP BUTTON", section ".jump", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "MELEE BUTTON", section ".melee", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "ACTION / RELOAD BUTTON", section ".action", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "SWITCH WEAPON BUTTON", section ".switch_weapon", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "THROW GRENADE BUTTON", section ".grenade", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "FIRE BUTTON", section ".fire", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "ZOOM BUTTON", section ".zoom", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "CROUCH BUTTON", section ".crouch", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "GRENADE TYPE BUTTON", section ".switch_grenade", _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, light_label, section "." light, _kind_choices, handheld_button_choices, names, 0, 0 }, \
	{ _in_guide, "SCOREBOARD BUTTON", section ".scoreboard", _kind_choices, handheld_button_choices, names, 0, 0 },

	{ _in_guide, "HALO 2 BUTTONS", "vita_buttons_halo2.preset", _kind_choices, handheld_preset_choices,
		handheld_preset_names, 0, 0 },
	HANDHELD_BUTTON_ROWS("vita_buttons_halo2", handheld_button_names, "FLASHLIGHT BUTTON", "flashlight")
	{ _in_guide, "HALO 3 BUTTONS", "vita_buttons_halo3.preset", _kind_choices, handheld_preset_choices,
		handheld_preset_names, 0, 0 },
	HANDHELD_BUTTON_ROWS("vita_buttons_halo3", handheld_button_names, "EQUIPMENT BUTTON", "equipment")
	HANDHELD_BUTTON_ROWS("vita_buttons_halo", handheld_button_names_halo, "FLASHLIGHT BUTTON", "flashlight")
	{ _in_guide, "PAIRED CONTROLLER", "input.paired_layout", _kind_choices, handheld_paired_choices,
		handheld_paired_names, 0, 0 },
	{ _in_guide, "CROUCH", "input.crouch_toggle", _kind_choices, handheld_crouch_choices, handheld_crouch_names, 0, 0 },
	{ _in_guide, "STICK SENSITIVITY", "input.look_sensitivity", _kind_choices, handheld_sensitivity_choices,
		handheld_sensitivity_names, 0, 0 },
	{ _in_guide, "INVERT LOOK STICK", "input.invert_look", _kind_toggle, NULL, NULL, 0, 0 },
	{ _in_guide, "STICK DEAD ZONE", "input.stick_dead_zone", _kind_choices, handheld_dead_zone_choices,
		handheld_dead_zone_names, 0, 0 },
	{ _in_guide, "STICK CENTRE", "input.stick_centre", _kind_choices, handheld_centre_choices, handheld_centre_names, 0, 0 },
#undef HANDHELD_BUTTON_ROWS

#endif

#ifdef SETTINGS_ROWS_HANDHELD_LINES

#define HANDHELD_BUTTON_LINES(section, light) \
	section ".jump", section ".melee", section ".action", section ".switch_weapon", section ".grenade", section ".fire", \
	section ".zoom", section ".crouch", section ".switch_grenade", section "." light, section ".scoreboard",

	"#BUTTONS", "vita_buttons_halo2.preset", "vita_buttons_halo3.preset",
	HANDHELD_BUTTON_LINES("vita_buttons_halo2", "flashlight")
	HANDHELD_BUTTON_LINES("vita_buttons_halo3", "equipment")
	HANDHELD_BUTTON_LINES("vita_buttons_halo", "flashlight")
	"input.crouch_toggle", "input.paired_layout",
	"#STICKS", "input.look_sensitivity", "input.invert_look", "input.stick_dead_zone", "input.stick_centre",
	"#GAME",
#undef HANDHELD_BUTTON_LINES

#endif
