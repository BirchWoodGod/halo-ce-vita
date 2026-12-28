/*
VITA_WIZARD_TEXT.C

Every sentence Setup's Vita page shows (vita_wizard.h), in one table, so
that they can be read through as a player would and held against the words
the page never uses (vw_text_never: a test reads the whole table).

Written for someone who has never copied a file to a Vita: everyday words,
one thing asked at a time, and for anything that goes wrong what happened
and the one thing to do about it. A sentence's %s and %d are filled in by
vita_wizard_flow.c, in the order its note says.
*/

#include "vita_wizard.h"

#if defined(HALO_HALO2) || defined(VITA_WIZARD_TEST)

#include <stddef.h>

/* (the Vita's own words for its drives and file kinds, and the names of the ways files travel: a player is told
"memory card" and "Wi-Fi", never these) */
const char *const vw_text_never[] = { "ftp", "ux0", "vpk", "module", "delta", "homebrew", "henkaku", "directory", "manifest",
	"index", "patch", "mount", "port ", "ip address", "subnet", "xiso", "cache", NULL };

static const char *const texts[VW_TEXT_COUNT] =
{
	[VW_TEXT_HEADING] = "VITA SETUP",
	/* (the step, of how many, its name) */
	[VW_TEXT_STEP] = "STEP %d OF %d: %s",
	[VW_TEXT_STEP_GAMES] = "YOUR GAMES",
	[VW_TEXT_STEP_LEVELS] = "PICK YOUR LEVELS",
	[VW_TEXT_STEP_MAKE] = "MAKE THE LEVELS",
	[VW_TEXT_STEP_FIND] = "FIND YOUR VITA",
	[VW_TEXT_STEP_SEND] = "SEND",
	[VW_TEXT_STEP_DONE] = "DONE",
	[VW_TEXT_NEXT] = "NEXT",
	[VW_TEXT_BACK] = "BACK",
	[VW_TEXT_OTHER_OPTIONS] = "OTHER OPTIONS",
	[VW_TEXT_OTHER_OPTIONS_HELP] = "Other ways to do this step.",
	[VW_TEXT_TRY_AGAIN] = "TRY AGAIN",
	[VW_TEXT_STOP] = "STOP",
	[VW_TEXT_YES_LOOK] = "YES, LOOK FOR IT",

	/* step 1 */
	[VW_TEXT_GAMES_ASK] = "Warthog plays the Halo games you already own. Setup makes their levels ready for your Vita, here on "
		"this PC.\n\nMay Setup look for Halo: The Master Chief Collection in the Steam folders on this PC?",
	[VW_TEXT_GAMES_ASK_OWN_FIRST] = "Warthog plays the Halo games you already own. Setup makes their levels ready for your Vita, "
		"here on this Mac.\n\nWhere are your Halo games?",
	[VW_TEXT_GAMES_YES_HELP] = "Setup only reads your Steam folders. It changes nothing in them and sends nothing anywhere.",
	[VW_TEXT_GAMES_NO] = "NO, I'LL SHOW SETUP MY FILES",
	[VW_TEXT_GAMES_NO_HELP] = "For games copied from your own Xbox or Xbox 360 discs, or a Master Chief Collection folder you "
		"want to pick yourself.",
	[VW_TEXT_GAMES_FOUND] = "Setup found these games. If one looks wrong, pick it to change where it is read from. Then press "
		"NEXT.",
	[VW_TEXT_GAMES_FOUND_NONE] = "Setup didn't find any Halo games yet.\n\nPick OTHER OPTIONS to show Setup where your games "
		"are.",
	[VW_TEXT_GAMES_NEXT_HELP] = "Setup only reads your games' files. Nothing is copied anywhere except onto your own Vita.",
	[VW_TEXT_GAMES_NEXT_NONE_HELP] = "Setup needs at least one game first. Pick OTHER OPTIONS.",
	[VW_TEXT_GAME_FROM_STEAM] = "From Steam",
	[VW_TEXT_GAME_FROM_APP] = "Your Xbox files",
	[VW_TEXT_GAME_FROM_PICKED] = "The folder you picked",
	[VW_TEXT_GAME_NOT_FOUND] = "Not found",
	/* (how many levels, the folder) */
	[VW_TEXT_GAME_HELP] = "%d levels, read from %s.",
	[VW_TEXT_GAME_HELP_SWITCH] = " You have this game in more than one place: left and right switch between them.",
	/* (the files missing, the folder) */
	[VW_TEXT_GAME_HELP_MISSING] = "This copy can't be used: %s is missing from %s. Copy the whole maps folder from your disc "
		"again, or pick another copy.",
	[VW_TEXT_GAME_HELP_NONE] = "Not found on this PC. If you own it, pick OTHER OPTIONS to show Setup where it is. You can go "
		"on without it.",
	[VW_TEXT_GAMES_ODST] = "Halo 3: ODST is in your Steam folder too. Warthog on the Vita doesn't play it yet.",
	[VW_TEXT_OTHER_GAMES] = "Show Setup where your games are. You can add more than one, one at a time.",
	[VW_TEXT_PICK_XBOX] = "PICK A FOLDER OF XBOX FILES",
	[VW_TEXT_PICK_XBOX_HELP] = "The maps folder copied from your own Halo, Halo 2 (Xbox) or Halo 3 (Xbox 360) disc.",
	[VW_TEXT_PICK_IMAGE] = "PICK A DISC IMAGE",
	[VW_TEXT_PICK_IMAGE_HELP] = "One file that holds a whole copy of your own Halo, Halo 2 or Halo 3 disc (its name ends in "
		".iso). Setup unpacks its maps into Chupathingy's folder first; that needs a few GB free on this PC.",
	[VW_TEXT_PICK_MCC] = "PICK A MASTER CHIEF COLLECTION FOLDER",
	[VW_TEXT_PICK_MCC_HELP] = "For a copy of the collection that Steam on this PC doesn't list, such as one copied from another "
		"PC. Pick the folder named Halo The Master Chief Collection.",
	[VW_TEXT_LOOK_STEAM] = "LOOK IN STEAM",
	[VW_TEXT_LOOK_STEAM_HELP] = "Looks for Halo: The Master Chief Collection in the Steam folders on this PC. Setup only reads "
		"them.",
	[VW_TEXT_PICK_XBOX_DIALOG] = "Pick the maps folder copied from your Halo disc.",
	[VW_TEXT_PICK_IMAGE_DIALOG] = "Pick the disc image file of your Halo disc.",
	[VW_TEXT_PICK_MCC_DIALOG] = "Pick the folder named Halo The Master Chief Collection.",
	/* (the games found there) */
	[VW_TEXT_PICKED_ADDED] = "Added: %s.",
	[VW_TEXT_PICKED_NOTHING] = "Setup found no Halo games in that folder. Pick the folder that has the .map files in it, or the "
		"one just above it.",

	/* step 2 */
	[VW_TEXT_LEVELS] = "Which levels do you want on your Vita? The multiplayer levels are ticked for you. Pick a level to tick "
		"or untick it, then press NEXT.",
	/* (how many levels, their size) */
	[VW_TEXT_LEVELS_NEXT_VALUE] = "%d ticked, %s",
	/* (the time making takes) */
	[VW_TEXT_LEVELS_NEXT_HELP] = "Making the ticked levels takes %s on this PC. You can come back and add more later.",
	[VW_TEXT_LEVELS_NONE] = "Tick at least one level first.",
	[VW_TEXT_LEVELS_ALL] = "TICK EVERY LEVEL",
	[VW_TEXT_LEVELS_NO_MISSIONS] = "UNTICK EVERY LEVEL",
	[VW_TEXT_LEVELS_ALL_HELP] = "Every level takes a lot of room on the Vita's memory card. You can also tick them one by one.",
	/* (the game, the level's size on this PC) */
	[VW_TEXT_LEVEL_HELP] = "%s, multiplayer. %s on this PC. Press to tick or untick it.",
	[VW_TEXT_LEVEL_MISSION_HELP] = "%s, a story mission. %s on this PC. Press to tick or untick it.",
	[VW_TEXT_HALO1_ROW] = "HALO: COMBAT EVOLVED, ALL OF IT",
	/* (its size) */
	[VW_TEXT_HALO1_HELP] = "The whole first game, %s. Halo 2 and Halo 3 on the Vita need it too, so leave it ticked unless "
		"it's already on your Vita.",

	/* step 3 */
	[VW_TEXT_MAKE] = "Making your levels ready for the Vita. This PC does the heavy work so your Vita doesn't have to. You can "
		"leave it running.",
	/* (which, of how many, its name) */
	[VW_TEXT_MAKE_NOW] = "Level %d of %d: %s",
	/* (the time left) */
	[VW_TEXT_MAKE_LEFT] = "%s left",
	[VW_TEXT_MAKE_STOP_HELP] = "Stops here. The levels already made are kept, and Setup carries on from this point next time.",
	/* (how many, their names and reasons) */
	[VW_TEXT_MAKE_FAILED] = "%d of your levels could not be made:\n%s",
	[VW_TEXT_MAKE_FAILED_DO] = "Press TRY AGAIN. If the same levels fail again, go on without them: the others are ready.",
	[VW_TEXT_MAKE_SKIP] = "GO ON WITHOUT THEM",
	[VW_TEXT_MAKE_SKIP_HELP] = "Sends the levels that were made. You can try the others again another day.",
	[VW_TEXT_MAKE_NO_START] = "Setup could not start making the levels.",
	[VW_TEXT_MAKE_NO_START_DO] = "Close Chupathingy, open it again and come back to this page. Your choices are remembered.",
	[VW_TEXT_KIT_MISSING] = "Halo 2 and Halo 3 levels are built with a few parts of the first Halo, and it isn't in Chupathingy on "
		"this PC yet.",
	[VW_TEXT_KIT_MISSING_DO] = "Leave this page, pick ADD MAPS FROM A FILE on the MAPS page and add your Halo: Combat Evolved "
		"Xbox disc image (or copy its maps into Chupathingy's maps folder). Then come back here: your choices are remembered.",

	/* step 4 */
	[VW_TEXT_WAY] = "How do you want to send the levels to your Vita?",
	[VW_TEXT_WAY_CARD] = "MEMORY CARD",
	[VW_TEXT_WAY_CARD_HELP] = "Fastest. The Vita's memory card goes in this PC's card reader, or the Vita is plugged in with "
		"its USB cable.",
	[VW_TEXT_WAY_WIFI] = "WI-FI",
	[VW_TEXT_WAY_WIFI_HELP] = "No cables. Your Vita and this PC need to be on the same Wi-Fi. Slower: about a minute for "
		"each 90 MB.",
	[VW_TEXT_CARD_ASK] = "Put your Vita's memory card in this PC's card reader now.\n\nNo card reader? Plug the Vita in with "
		"its USB cable, open VitaShell on the Vita, press START and set SELECT BUTTON to USB, then press SELECT.\n\nMay Setup "
		"look for the card among this PC's drives?",
	[VW_TEXT_CARD_YES_HELP] = "Setup only looks at drives you can unplug, and writes nothing until you say which card is yours.",
	/* (the card's name, its free room, its size, whether Warthog is on it) */
	[VW_TEXT_CARD_FOUND] = "Is this your Vita's memory card?\n\n%s: %s free of %s. %s\n\nSetup writes only to Warthog's own "
		"folder on it. Your other games and saves on the card are not touched.",
	[VW_TEXT_CARD_FOUND_MANY] = "Setup found more than one Vita memory card. Which one is yours?\n\nSetup writes only to "
		"Warthog's own folder on it. Your other games and saves on the card are not touched.",
	/* (the card's name) */
	[VW_TEXT_CARD_USE] = "YES, USE %s",
	/* (its free room, its size, whether Warthog is on it) */
	[VW_TEXT_CARD_USE_HELP] = "%s free of %s. %s",
	[VW_TEXT_CARD_HAS_APP] = "Warthog is already on it.",
	[VW_TEXT_CARD_NO_APP] = "Warthog isn't on it yet: Setup will put its install file there too.",
	[VW_TEXT_LOOK_AGAIN] = "LOOK AGAIN",
	[VW_TEXT_CARD_NONE] = "Setup didn't find a Vita memory card on this PC.",
	[VW_TEXT_CARD_NONE_DO] = "Put the card in the card reader (or plug the Vita in and press SELECT in VitaShell), wait until "
		"this PC shows it as a drive, then press TRY AGAIN.",
	[VW_TEXT_OTHER_CARD] = "Other ways to find your Vita.",
	[VW_TEXT_CARD_PICK] = "PICK THE CARD MYSELF",
	[VW_TEXT_CARD_PICK_HELP] = "Pick the memory card's drive in a file window. For a card this PC shows but Setup didn't "
		"recognise.",
	[VW_TEXT_CARD_PICK_DIALOG] = "Pick your Vita's memory card (the drive itself, not a folder inside it).",
	[VW_TEXT_CARD_PICK_WRONG] = "That doesn't look like a Vita memory card: a Vita's card has folders named app and data on it.",
	[VW_TEXT_CARD_PICK_WRONG_DO] = "Press TRY AGAIN and pick the card's drive itself, not a folder inside it. If the card is "
		"new, start any game on the Vita once first.",
	[VW_TEXT_USE_WIFI] = "USE WI-FI INSTEAD",
	[VW_TEXT_USE_WIFI_HELP] = "Sends over your Wi-Fi, with no card reader or cable.",
	[VW_TEXT_USE_CARD] = "USE THE MEMORY CARD INSTEAD",
	[VW_TEXT_USE_CARD_HELP] = "Sends to the card in this PC's card reader, or to the Vita on its USB cable.",
	[VW_TEXT_WIFI_ASK] = "On your Vita: open VitaShell and press SELECT. A box with an address appears, four numbers such as "
		"192.168.1.20. Leave the box open.\n\n(If SELECT asks for a USB cable instead: press START in VitaShell, change SELECT "
		"BUTTON to the other choice, and press SELECT again.)\n\nMay Setup look for your Vita on your Wi-Fi?",
	[VW_TEXT_WIFI_YES_HELP] = "Setup asks the devices on your home Wi-Fi whether they are a Vita. Nothing leaves your home.",
	[VW_TEXT_WIFI_TYPE_ROW] = "TYPE THE ADDRESS MYSELF",
	[VW_TEXT_WIFI_TYPE_ROW_HELP] = "Type the four numbers your Vita shows.",
	[VW_TEXT_WIFI_LOOKING] = "Looking for your Vita on your Wi-Fi. This takes a few seconds.",
	/* (the address, whether Warthog is on it) */
	[VW_TEXT_WIFI_FOUND] = "Setup found a Vita at %s. Is that the address your Vita shows?\n\n%s\n\nSetup writes only to "
		"Warthog's own folder on it. Your other games and saves are not touched.",
	/* (the address) */
	[VW_TEXT_WIFI_USE] = "YES, USE %s",
	[VW_TEXT_WIFI_USE_HELP] = "Setup remembers this address for next time.",
	[VW_TEXT_WIFI_NONE] = "Setup didn't find a Vita on your Wi-Fi.",
	[VW_TEXT_WIFI_NONE_DO] = "On the Vita, check that VitaShell's box with the address is still open, then press TRY AGAIN. "
		"If it's open and Setup still can't find it, pick OTHER OPTIONS and type the address.",
	[VW_TEXT_WIFI_TYPE] = "Type the address your Vita shows: four numbers with dots between them, such as 192.168.1.20. Leave "
		"out anything after the last number.",
	[VW_TEXT_WIFI_ADDRESS] = "ADDRESS",
	[VW_TEXT_WIFI_ADDRESS_HELP] = "Type with the keyboard; Backspace rubs out. With a controller, left and right change the last "
		"number.",
	[VW_TEXT_WIFI_CONNECT] = "NEXT",
	/* (the address) */
	[VW_TEXT_WIFI_NO_ANSWER] = "No Vita answered at %s.",
	[VW_TEXT_WIFI_NO_ANSWER_DO] = "Check the numbers against the ones on your Vita's screen, and that the box in VitaShell is "
		"still open. Then press TRY AGAIN.",
	[VW_TEXT_OTHER_WIFI] = "Other ways to find your Vita.",
	[VW_TEXT_CHECKING] = "Checking what your Vita already has. Nothing is written yet.",

	/* step 5 */
	/* (the levels new, the levels changed, the size to send, the time) */
	[VW_TEXT_PLAN] = "Ready to send to your Vita: %s.\n\nSize: %s. Time: %s.\n\nOnly Warthog's own folder is written. You can "
		"stop at any time; nothing is left half done.",
	[VW_TEXT_PLAN_UPDATE] = "Your Vita has most of this already. Only what changed is sent: %s.\n\nSize: %s. Time: %s.",
	[VW_TEXT_PLAN_NOTHING] = "Your Vita already has everything. There is nothing to send.",
	[VW_TEXT_PLAN_SEND] = "SEND NOW",
	[VW_TEXT_PLAN_SEND_HELP] = "Starts sending. Keep the card in (or the Vita on, with VitaShell's box open) until it says done.",
	[VW_TEXT_PLAN_NEW] = "New",
	[VW_TEXT_PLAN_CHANGED] = "Changed",
	[VW_TEXT_PLAN_APP] = "WARTHOG'S INSTALL FILE",
	[VW_TEXT_PLAN_APP_HELP] = "Warthog itself, for the first install. The last screen says how to install it on the Vita.",
	/* (the game) */
	[VW_TEXT_PLAN_GAME_FILES] = "YOUR %s FILES",
	[VW_TEXT_PLAN_GAME_FILES_HELP] = "The files of your own game that the Vita reads, for the levels you ticked. Sent once.",
	/* (the level's size on the Vita) */
	[VW_TEXT_PLAN_LEVEL_HELP] = "Takes %s on the Vita's memory card.",
	/* (the room needed, the room free) */
	[VW_TEXT_PLAN_NO_ROOM] = "The memory card doesn't have enough room: this needs %s and the card has %s free.",
	[VW_TEXT_PLAN_NO_ROOM_DO] = "Press BACK until you reach PICK YOUR LEVELS and untick some levels, or free some room on the "
		"card. Then come back here.",
	[VW_TEXT_PLAN_FAILED] = "Setup could not check what your Vita already has.",
	[VW_TEXT_PLAN_FAILED_DO_CARD] = "Check that the memory card is still in this PC (or the Vita still plugged in), then press "
		"TRY AGAIN.",
	[VW_TEXT_PLAN_FAILED_DO_WIFI] = "Check that the Vita is on and VitaShell's box with the address is still open, then press "
		"TRY AGAIN.",
	/* (what is being sent now) */
	[VW_TEXT_SEND] = "Sending to your Vita. Now: %s.",
	/* (sent, of all, the time left) */
	[VW_TEXT_SEND_LEFT] = "%s of %s, %s left",
	[VW_TEXT_SEND_STOP_HELP] = "Stops here. What is already sent stays, and nothing is left half done. Next time only the rest "
		"is sent.",
	[VW_TEXT_SEND_STOPPED] = "Stopped. What was already sent is safe on your Vita.",
	[VW_TEXT_SEND_STOPPED_DO] = "Press TRY AGAIN to send the rest.",
	[VW_TEXT_SEND_FAILED_CARD] = "The send to the memory card stopped part way. Nothing on the card was damaged.",
	[VW_TEXT_SEND_FAILED_CARD_DO] = "Check that the card is still in this PC and has room, then press TRY AGAIN. Only the rest "
		"is sent.",
	[VW_TEXT_SEND_FAILED_WIFI] = "The connection to your Vita was lost part way. Nothing on the Vita was damaged.",
	[VW_TEXT_SEND_FAILED_WIFI_DO] = "On the Vita, check that VitaShell's box with the address is still open (the Vita may have "
		"gone to sleep), then press TRY AGAIN. Only the rest is sent.",

	/* step 6 */
	[VW_TEXT_DONE] = "All sent. Now, on your Vita:",
	[VW_TEXT_DONE_CARD_1] = "Eject the card on this PC, then put it back in your Vita (or press Circle in VitaShell and "
		"unplug the cable).",
	[VW_TEXT_DONE_WIFI_1] = "Press Circle on the Vita to close VitaShell's box with the address.",
	/* (the folder's name) */
	[VW_TEXT_DONE_INSTALL] = "First time only: in VitaShell, open the first line of its list, then data, then %s, then "
		"install. Press Cross on warthog and say yes. Warthog appears on the Vita's home screen.",
	[VW_TEXT_DONE_PLAY] = "Start Warthog from the home screen. Your levels are in its menus, ready to play.",
	[VW_TEXT_DONE_NO_PACKAGE] = "Warthog itself is not on this Vita yet, and Setup has no install file for it. Get Warthog's "
		"install file from where you got Chupathingy and install it with VitaShell; your levels are already in place.",
	[VW_TEXT_DONE_ROW] = "FINISH",
	[VW_TEXT_DONE_ROW_HELP] = "Next time, this page opens on UPDATE and sends only what changed.",

	/* later runs */
	[VW_TEXT_UPDATE] = "Update your Vita. Setup sends only what changed since last time.",
	/* (how many levels, the time) */
	[VW_TEXT_UPDATE_REMAKE] = "Since last time, %d of your levels need making again (%s). Press UPDATE MY VITA and Setup does "
		"the rest.",
	[VW_TEXT_UPDATE_NOTHING] = "Nothing changed on this PC since last time. Press UPDATE MY VITA to check that your Vita has "
		"everything.",
	[VW_TEXT_UPDATE_ROW] = "UPDATE MY VITA",
	[VW_TEXT_UPDATE_ROW_HELP] = "Makes what needs making, finds your Vita the way you chose last time, and sends only what "
		"changed.",
	[VW_TEXT_UPDATE_CHANGE] = "ADD OR REMOVE LEVELS",
	[VW_TEXT_UPDATE_CHANGE_HELP] = "Tick more levels, or untick some. Levels already on your Vita stay there.",
	[VW_TEXT_UPDATE_RESTART] = "START FROM THE BEGINNING",
	[VW_TEXT_UPDATE_RESTART_HELP] = "Goes through every step again: where your games are, which levels, card or Wi-Fi. Nothing "
		"is deleted.",
	[VW_TEXT_ERROR_HEADING] = "SOMETHING NEEDS YOUR ATTENTION",
};

const char *vw_text(int id)
{
	return id >= 0 && id < VW_TEXT_COUNT && texts[id] ? texts[id] : "";
}

#endif
