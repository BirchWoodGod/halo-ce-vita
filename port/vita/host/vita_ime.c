/*
VITA_IME.C

The system's keyboard (the IME dialog) for the game's text: its on-screen
keyboard (a profile's name, a search), the menus' text fields (a game's
name, a password) and the Guide's search (the game's
HALO_CONSOLE_SYSTEM_KEYBOARD, platform/vita_platform.c's
console_system_keyboard_*), and the fields that still type keys into the
game (the game list's passwords: platform_text_field). From Halo CE Vita's
(where it typed the settings panel's lobby name and password). The dialog
is one of the system's common dialogs, drawn over the game's frames while
vgxm_common_dialog(1) holds (vita_gxm.c) and reading the pad itself; the
platform layer polls it once a frame (vita_ime_poll) and hands the game no
buttons meanwhile. The text goes in and out as UTF-16, the game's wchar_t.

(debug) HALO_IME_TEXT=word: an empty field's keyboard opens with the word in
it, for tests in Vita3K, whose keyboard box a script can't type in.
*/

#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>
#include <psp2/system_param.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_gxm.h"
#include "vita_host.h"

/* (the dialog's text, and its title, as UTF-16) */
#define IME_TEXT_SIZE 64

static SceWChar16 ime_title[SCE_IME_DIALOG_MAX_TITLE_LENGTH];
static SceWChar16 ime_initial[IME_TEXT_SIZE + 1];
static SceWChar16 ime_input[IME_TEXT_SIZE + 1];
/* 0 none, 1 up, 2 put away (sceImeDialogAbort) and not yet ended */
static int ime_state;

static void ime_log(const char *step, int result)
{
	char line[128];

	snprintf(line, sizeof(line), "ime: %s -> 0x%08x", step, (unsigned int)result);
	vita_host_log(line);
}

static void utf16_copy(SceWChar16 *out, int size, const unsigned short *text)
{
	int length = 0;

	while (text && text[length] && length < size - 1)
	{
		out[length] = text[length];
		length++;
	}
	out[length] = 0;
}

/* (a dialog put away: ended once the system has finished with it) */
void vita_ime_service(void)
{
	int status;

	if (ime_state != 2)
		return;
	status = sceImeDialogGetStatus();
	if (status != SCE_COMMON_DIALOG_STATUS_FINISHED && status >= 0)
		return;
	vgxm_common_dialog(0);
	ime_log("sceImeDialogTerm (put away)", sceImeDialogTerm());
	memset(ime_input, 0, sizeof(ime_input));
	ime_state = 0;
}

int vita_ime_open(const unsigned short *title, const unsigned short *text, int maximum_length, int password)
{
	static int configured;
	SceImeDialogParam parameters;
	int result;

	vita_ime_service();
	if (ime_state)
		return -1;
	if (!configured)
	{
		SceCommonDialogConfigParam configuration;
		int value;

		/* (the system's language and confirm button) */
		configured = 1;
		sceCommonDialogConfigParamInit(&configuration);
		if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &value) >= 0)
			configuration.language = (SceSystemParamLang)value;
		if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &value) >= 0)
			configuration.enterButtonAssign = (SceSystemParamEnterButtonAssign)value;
		sceCommonDialogSetConfigParam(&configuration);
	}
	if (maximum_length < 1 || maximum_length > IME_TEXT_SIZE)
		maximum_length = IME_TEXT_SIZE;
	utf16_copy(ime_title, SCE_IME_DIALOG_MAX_TITLE_LENGTH, title);
	utf16_copy(ime_initial, maximum_length + 1, text);
	if (!ime_initial[0] && getenv("HALO_IME_TEXT"))
	{
		const char *word = getenv("HALO_IME_TEXT");
		int index;

		for (index = 0; word[index] && index < maximum_length; index++)
			ime_initial[index] = (unsigned char)word[index];
		ime_initial[index] = 0;
	}
	memset(ime_input, 0, sizeof(ime_input));
	sceImeDialogParamInit(&parameters);
	parameters.supportedLanguages = SCE_IME_LANGUAGE_ENGLISH;
	parameters.languagesForced = SCE_FALSE;
	parameters.type = SCE_IME_TYPE_BASIC_LATIN;
	parameters.option = 0;
	parameters.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
	parameters.textBoxMode = password ? SCE_IME_DIALOG_TEXTBOX_MODE_PASSWORD : SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
	parameters.title = ime_title;
	parameters.maxTextLength = (SceUInt32)maximum_length;
	parameters.initialText = ime_initial;
	parameters.inputTextBuffer = ime_input;
	result = sceImeDialogInit(&parameters);
	ime_log("sceImeDialogInit", result);
	if (result < 0)
		return -1;
	ime_state = 1;
	vgxm_common_dialog(1);
	return 0;
}

int vita_ime_poll(unsigned short *text, int size)
{
	SceImeDialogResult result;
	int status, code, length = 0;

	if (ime_state != 1)
		return -1;
	status = sceImeDialogGetStatus();
	if (status != SCE_COMMON_DIALOG_STATUS_FINISHED && status >= 0)
		return 0;
	vgxm_common_dialog(0);
	memset(&result, 0, sizeof(result));
	code = sceImeDialogGetResult(&result);
	ime_log("sceImeDialogGetResult", code);
	ime_log("sceImeDialogTerm", sceImeDialogTerm());
	ime_state = 0;
	if (status < 0 || code < 0 || result.button != SCE_IME_DIALOG_BUTTON_ENTER)
	{
		memset(ime_input, 0, sizeof(ime_input));
		return -1;
	}
	while (ime_input[length] && length < size - 1 && length < IME_TEXT_SIZE)
	{
		text[length] = ime_input[length];
		length++;
	}
	text[length] = 0;
	/* (what was typed - a password, maybe - kept here no longer) */
	memset(ime_input, 0, sizeof(ime_input));
	return 1;
}

void vita_ime_close(void)
{
	if (ime_state != 1)
		return;
	ime_log("sceImeDialogAbort", sceImeDialogAbort());
	ime_state = 2;
	vita_ime_service();
}
