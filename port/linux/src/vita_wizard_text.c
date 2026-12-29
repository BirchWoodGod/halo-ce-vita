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

/* (no Setup on Android or iOS, launcher.h: nothing there asks for the page) */
#if (defined(HALO_HALO2) && !defined(HALO_ANDROID)) || defined(VITA_WIZARD_TEST)

#include <stddef.h>

/* (the Vita's own words for its drives and file kinds, and the names of the ways files travel: a player is told
"memory card" and "Wi-Fi", never these) */
const char *const vw_text_never[] = { "ftp", "ux0", "vpk", "module", "delta", "homebrew", "henkaku", "directory", "manifest",
	"index", "patch", "mount", "port ", "ip address", "subnet", "xiso", "cache", NULL };

static const char *const texts[VW_TEXT_COUNT] =
{
	[VW_TEXT_HEADING] = "VITA SETUP",
	/* (the step, of how many, its name) */
	[VW_TEXT_STEP] = "VITA GUIDE, STEP %d OF %d: %s",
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
	[VW_TEXT_TRY_AGAIN_HELP] = "Tries the same thing again.",
	[VW_TEXT_STOP] = "STOP",
	[VW_TEXT_WORKING] = "WORKING",
	[VW_TEXT_WORKING_HELP] = "Nothing to press: Setup moves on by itself when this is done.",
	[VW_TEXT_YES_LOOK] = "YES, LOOK FOR IT",

	/* step 1 */
	[VW_TEXT_GAMES_ASK] = "This guide puts the Halo games you already own on your Vita, to play in Warthog. You will need "
		"your Vita with VitaShell on it, and its USB cable or your Wi-Fi.\n\nFirst, your games. May Setup"
		" look for Halo: The Master Chief Collection in the Steam folders on this PC?",
	[VW_TEXT_GAMES_ASK_OWN_FIRST] = "This guide puts the Halo games you already own on your Vita, to play in Warthog. You will need "
		"your Vita with VitaShell on it, and its USB cable or your Wi-Fi.\n\nFirst, your games. Where are"
		" they?",
	[VW_TEXT_GAMES_YES_HELP] = "Setup only reads your Steam folders. It changes nothing in them and sends nothing anywhere.",
	[VW_TEXT_GAMES_NO] = "NO, I'LL SHOW SETUP MY FILES",
	[VW_TEXT_GAMES_NO_HELP] = "For games you copied from your own Xbox or Xbox 360 discs, or a Master Chief Collection folder "
		"you want to pick yourself.",
	[VW_TEXT_GAMES_FOUND] = "Setup will use these copies of your games. Press NEXT.",
	[VW_TEXT_GAMES_FOUND_NONE] = "Setup didn't find any Halo games yet.\n\nPick OTHER OPTIONS to show Setup where your games "
		"are.",
	[VW_TEXT_GAMES_NEXT_HELP] = "Your games' files are never changed. The levels Setup makes from them are kept in Chupathingy's "
		"folder on this PC and sent only to your own Vita.",
	[VW_TEXT_GAMES_NEXT_NONE_HELP] = "Setup needs at least one game first. Pick OTHER OPTIONS.",
	[VW_TEXT_GAME_FROM_STEAM] = "From Steam",
	[VW_TEXT_GAME_FROM_APP] = "Already in Chupathingy",
	[VW_TEXT_GAME_FROM_PICKED] = "The copy you picked",
	[VW_TEXT_GAME_NOT_FOUND] = "Not found",
	/* (how many levels, the folder) */
	[VW_TEXT_GAME_HELP] = "%d levels. Its folder on this PC: %s",
	[VW_TEXT_GAME_HELP_SWITCH] = "You have this game in more than one place: left and right choose which copy is used. ",
	/* (the files missing, the folder) */
	[VW_TEXT_GAME_HELP_MISSING] = "This copy can't be used: %s is missing from %s. Copy the whole folder named maps from your disc "
		"again, or pick another copy.",
	[VW_TEXT_GAME_HELP_NONE] = "Not found on this PC. If you own it, pick OTHER OPTIONS to show Setup where it is. You can go on"
		" without it.",
	[VW_TEXT_GAME_HELP_NONE_HALO1] = "Not found on this PC. Halo 2 and Halo 3 on the Vita need the first Halo too: pick OTHER OPTIONS "
		"to show Setup where it is.",
	[VW_TEXT_GAMES_ODST] = "Halo 3: ODST is in your Steam folder too. Warthog on the Vita doesn't play it yet, nor the "
		"collection's other games.",
	[VW_TEXT_OTHER_GAMES] = "Show Setup where your games are. You can add more than one, one at a time.",
	[VW_TEXT_PICK_XBOX] = "MY DISC COPY IS A FOLDER",
	[VW_TEXT_PICK_XBOX_HELP] = "Pick the folder named maps from the copy of your own Halo, Halo 2 (Xbox) or Halo 3 (Xbox 360) "
		"disc.",
	[VW_TEXT_PICK_IMAGE] = "MY DISC COPY IS ONE BIG FILE",
	[VW_TEXT_PICK_IMAGE_HELP] = "One file that holds the whole disc (its name usually ends in .iso). Setup copies the levels out "
		"of it into Chupathingy's folder first; that needs up to 7 GB free on this PC.",
	[VW_TEXT_PICK_MCC] = "PICK A MASTER CHIEF COLLECTION FOLDER",
	[VW_TEXT_PICK_MCC_HELP] = "For a copy of the collection that Steam on this PC doesn't list, such as one copied from another "
		"PC. Pick the folder named Halo The Master Chief Collection.",
	[VW_TEXT_LOOK_STEAM] = "LOOK IN STEAM",
	[VW_TEXT_LOOK_STEAM_HELP] = "Looks for Halo: The Master Chief Collection in the Steam folders on this PC. Setup only reads "
		"them.",
	[VW_TEXT_PICK_XBOX_DIALOG] = "Pick the folder named maps from your Halo disc copy.",
	[VW_TEXT_PICK_IMAGE_DIALOG] = "Pick the one big file that is your Halo disc copy.",
	[VW_TEXT_PICK_MCC_DIALOG] = "Pick the folder named Halo The Master Chief Collection.",
	/* (the games found there) */
	[VW_TEXT_PICKED_ADDED] = "Added: %s.",
	[VW_TEXT_PICKED_NOTHING] = "No Halo levels in that folder. Pick the folder named maps from your disc copy, or the folder "
		"that contains it.",

	/* step 2 */
	[VW_TEXT_LEVELS] = "Which levels do you want on your Vita? The multiplayer levels are ticked for you. Pick a level "
		"to tick or untick it. When you are happy, press NEXT (the first row).",
	/* (how many levels, their size) */
	[VW_TEXT_LEVELS_NEXT_VALUE] = "%d ticked, %s",
	/* (the time making takes) */
	[VW_TEXT_LEVELS_NEXT_HELP] = "Making the ticked levels takes %s on this PC. On the Vita's memory card a level takes nearly "
		"twice the size shown here. You can come back and add more later.",
	[VW_TEXT_LEVELS_NONE] = "Tick at least one level first.",
	[VW_TEXT_LEVELS_ALL] = "TICK EVERY LEVEL",
	[VW_TEXT_LEVELS_NO_MISSIONS] = "UNTICK EVERY LEVEL",
	[VW_TEXT_LEVELS_ALL_HELP] = "Every level takes a lot of room on the Vita's memory card. You can also tick them one by one.",
	/* (the game, the level's size on this PC) */
	[VW_TEXT_LEVEL_HELP] = "%s, multiplayer. %s on this PC. Press to tick or untick it.",
	[VW_TEXT_LEVEL_MISSION_HELP] = "%s, a story mission. %s on this PC. Press to tick or untick it.",
	[VW_TEXT_HALO1_ROW] = "HALO: COMBAT EVOLVED, ALL OF IT",
	/* (its size) */
	[VW_TEXT_HALO1_HELP] = "The whole first game, %s. Leave it ticked: Halo 2 and Halo 3 on the Vita need it too.",

	/* step 3 */
	[VW_TEXT_MAKE] = "Making your levels ready for the Vita. This PC does the heavy work so your Vita doesn't have "
		"to.\n\nYou can use your PC for other things meanwhile. Setup moves on by itself when the levels "
		"are made.",
	/* (which, of how many, its name) */
	[VW_TEXT_MAKE_NOW] = "Level %d of %d: %s",
	/* (the time left) */
	[VW_TEXT_MAKE_LEFT] = "Time left: %s",
	[VW_TEXT_MAKE_STOP_HELP] = "Stops the making. The levels already made are kept, and Setup carries on from this point next "
		"time.",
	/* (how many, their names and reasons) */
	[VW_TEXT_MAKE_FAILED] = "%d of your levels could not be made: %s.",
	[VW_TEXT_MAKE_FAILED_DO] = "Press TRY AGAIN once. If the same levels fail again, your copy of them on this PC may be "
		"damaged: press GO ON WITHOUT THEM, and the levels that were made are sent.",
	[VW_TEXT_MAKE_SKIP] = "GO ON WITHOUT THEM",
	[VW_TEXT_MAKE_SKIP_HELP] = "Sends the levels that were made. You can try the others again another day.",
	[VW_TEXT_MAKE_NO_START] = "Setup could not start making the levels.",
	[VW_TEXT_MAKE_NO_START_DO] = "Close Chupathingy, open it again and come back to this page. Your choices are remembered.",
	[VW_TEXT_KIT_MISSING] = "Halo 2 and Halo 3 levels are built with a few parts of the first Halo, and it isn't in "
		"Chupathingy on this PC yet.",
	[VW_TEXT_KIT_MISSING_DO] = "Press BACK until you are out of this guide. On the same MAPS page, pick ADD MAPS FROM A FILE and"
		" choose your Halo: Combat Evolved Xbox disc copy. Then open SET UP YOUR VITA again: your choices"
		" are remembered.",

	/* step 4 */
	[VW_TEXT_WAY] = "How will you connect your Vita to this PC?",
	[VW_TEXT_WAY_CARD] = "MEMORY CARD IN A CARD READER",
	[VW_TEXT_WAY_CARD_HELP] = "For a memory card you can take out of the Vita and put in this PC's card reader (most often a "
		"microSD card in an adapter).",
	[VW_TEXT_WAY_CABLE] = "USB CABLE",
	[VW_TEXT_WAY_CABLE_HELP] = "The Vita plugged into this PC with its own cable. Fast, and works with every Vita.",
	[VW_TEXT_WAY_WIFI] = "WI-FI",
	[VW_TEXT_WAY_WIFI_HELP] = "No cables. Your Vita and this PC need to be on the same Wi-Fi. Slower: about a minute for each "
		"90 MB.",
	[VW_TEXT_CARD_ASK] = "Take the memory card out of your Vita and put it in this PC's card reader now. Wait a few "
		"seconds.\n\nMay Setup look for the card on this PC?",
	[VW_TEXT_CABLE_ASK] = "1. Plug your Vita into this PC with its USB cable.\n2. On the Vita, open VitaShell and press "
		"START. Set SELECT BUTTON to USB, then close that menu.\n3. Press SELECT on the Vita. It says the"
		" cable is connected. Wait a few seconds.\n\nMay Setup look for your Vita on this PC?",
	[VW_TEXT_CARD_YES_HELP] = "Setup only looks at things you can unplug from this PC, and writes nothing until you say which "
		"one is yours.",
	/* (the card's name, its free room, its size, whether Warthog is on it) */
	[VW_TEXT_CARD_FOUND] = "Is this your Vita's memory card?\n\nThe card named %s: %s free of %s. %s\n\nSetup writes only to"
		" Warthog's own folder on it. Your other games and saves on the card are not touched.",
	[VW_TEXT_CARD_FOUND_MANY] = "Setup found more than one Vita memory card. Which one is yours?\n\nSetup writes only to "
		"Warthog's own folder on it. Your other games and saves on the card are not touched.",
	/* (the card's name) */
	[VW_TEXT_CARD_USE] = "YES, USE %s",
	[VW_TEXT_CARD_USE_ONE] = "YES, USE THIS CARD",
	[VW_TEXT_CARD_USE_ONE_HELP] = "Setup checks what the card already has. Nothing is written until you press SEND NOW on the next "
		"screen.",
	/* (its free room, its size, whether Warthog is on it) */
	[VW_TEXT_CARD_USE_HELP] = "%s free of %s. %s",
	[VW_TEXT_CARD_HAS_APP] = "Warthog is already on it.",
	[VW_TEXT_CARD_NO_APP] = "Warthog isn't on it yet: Setup will put its install file there too.",
	[VW_TEXT_LOOK_AGAIN] = "LOOK AGAIN",
	[VW_TEXT_CARD_NONE] = "Setup didn't find a Vita memory card on this PC.",
	[VW_TEXT_CARD_NONE_DO] = "Check the card is in the card reader, or the Vita's cable is plugged in and its screen says it "
		"is connected (if SELECT showed an address instead: press START in VitaShell and set SELECT "
		"BUTTON to USB). Wait a few seconds, then press TRY AGAIN.",
	[VW_TEXT_OTHER_CARD] = "Other ways to find your Vita.",
	[VW_TEXT_CARD_PICK] = "PICK THE CARD MYSELF",
	[VW_TEXT_CARD_PICK_HELP] = "Pick the memory card yourself in a file window. For a card this PC shows but Setup didn't "
		"recognise.",
	[VW_TEXT_CARD_PICK_DIALOG] = "Pick your Vita's memory card itself, not a folder inside it.",
	[VW_TEXT_CARD_PICK_WRONG] = "That doesn't look like a Vita memory card: a Vita's card has folders named app and data on it.",
	[VW_TEXT_CARD_PICK_WRONG_DO] = "Press TRY AGAIN and pick the card itself, not a folder inside it. If the card is new, start any "
		"game on the Vita once first.",
	[VW_TEXT_USE_WIFI] = "USE WI-FI INSTEAD",
	[VW_TEXT_USE_WIFI_HELP] = "Sends over your Wi-Fi, with no card reader or cable.",
	[VW_TEXT_USE_CARD] = "USE A CABLE OR CARD READER INSTEAD",
	[VW_TEXT_USE_CARD_HELP] = "Sends to the Vita on its USB cable, or to its memory card in this PC's card reader.",
	[VW_TEXT_WIFI_ASK] = "1. On your Vita, open VitaShell and press SELECT.\n2. A box with an address appears: four "
		"numbers such as 192.168.1.20. Leave the box open.\n\nMay Setup look for your Vita on your Wi-Fi?",
	[VW_TEXT_WIFI_YES_HELP] = "Setup asks the devices on your home Wi-Fi whether they are a Vita. Nothing leaves your home. If "
		"SELECT asked for a USB cable instead: press START in VitaShell, change SELECT BUTTON to the "
		"other choice, and press SELECT again.",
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
	[VW_TEXT_WIFI_NONE_DO] = "Check that the Vita and this PC are on the same Wi-Fi and that VitaShell's box with the address "
		"is still open, then press TRY AGAIN. If Setup still can't find it, pick OTHER OPTIONS and type "
		"the address yourself.",
	[VW_TEXT_WIFI_TYPE] = "Type the four numbers your Vita shows, with the dots between them, such as 192.168.1.20. Ignore "
		"any letters in front of them, and the colon and number after them.",
	[VW_TEXT_WIFI_ADDRESS] = "ADDRESS",
	[VW_TEXT_WIFI_ADDRESS_HELP] = "Type with the keyboard; Backspace deletes. With a controller, left and right change the last "
		"number. Press Enter when it matches your Vita.",
	[VW_TEXT_WIFI_CONNECT] = "NEXT",
	/* (the address) */
	[VW_TEXT_WIFI_NO_ANSWER] = "No Vita answered at %s.",
	[VW_TEXT_WIFI_NO_ANSWER_DO] = "Press TRY AGAIN to go back to the numbers. Check them against your Vita's screen, and that the "
		"box in VitaShell is still open.",
	[VW_TEXT_OTHER_WIFI] = "Other ways to find your Vita.",
	[VW_TEXT_CHECKING] = "Checking what your Vita already has. Nothing is written yet.",

	/* step 5 */
	/* (the levels new, the levels changed, the size to send, the time) */
	[VW_TEXT_PLAN] = "Ready to send to your Vita: %s.\n\nSize: %s. Time: %s.%s\n\nOnly Warthog's own folder is "
		"written. If you stop, or the card or cable comes out part way, nothing is damaged: only the rest"
		" is sent next time.",
	[VW_TEXT_PLAN_UPDATE] = "Your Vita has most of this already. Only what changed is sent: %s.\n\nSize: %s. Time: %s.%s",
	/* (the card's free room) */
	[VW_TEXT_PLAN_ROOM] = " Your card has %s free: enough.",
	[VW_TEXT_PLAN_NOTHING] = "Your Vita already has everything. There is nothing to send.",
	[VW_TEXT_PLAN_SEND] = "SEND NOW",
	[VW_TEXT_PLAN_SEND_HELP] = "Starts sending. Keep the card in, or the cable plugged, until Setup says it is done.",
	[VW_TEXT_PLAN_SEND_HELP_WIFI] = "Starts sending. Keep the Vita awake with VitaShell's address box open until Setup says it is "
		"done: press a direction on it now and then.",
	[VW_TEXT_PLAN_NEW] = "New",
	[VW_TEXT_PLAN_CHANGED] = "Changed",
	[VW_TEXT_PLAN_APP] = "WARTHOG'S INSTALL FILE",
	[VW_TEXT_PLAN_APP_HELP] = "Warthog itself, for the first install. The last screen says how to install it on the Vita. (This"
		" line is only a list: there is nothing to press.)",
	/* (the game) */
	[VW_TEXT_PLAN_GAME_FILES] = "YOUR %s FILES",
	[VW_TEXT_PLAN_GAME_FILES_HELP] = "Shared files of your own game that every one of its levels needs on the Vita. Sent once. (This "
		"line is only a list: there is nothing to press.)",
	/* (the level's size on the Vita) */
	[VW_TEXT_PLAN_LEVEL_HELP] = "Takes %s on the Vita's memory card. (This line is only a list: there is nothing to press.)",
	[VW_TEXT_PLAN_SOUNDS] = "HALO 3 SOUNDS",
	/* (their size on the Vita) */
	[VW_TEXT_PLAN_SOUNDS_HELP] = "The sounds that all your Halo 3 levels share, made from your own game. Sent once for all of "
		"them; a new level adds only its own. Takes %s on the Vita's memory card. (This line is only a list: there is nothing "
		"to press.)",
	/* (in the plan's sentence and while sending) */
	[VW_TEXT_PLAN_SOUNDS_WORDS] = "Halo 3's sounds",
	/* (the room needed, the room free) */
	[VW_TEXT_PLAN_NO_ROOM] = "The memory card doesn't have enough room: this needs %s and the card has %s free.",
	[VW_TEXT_PLAN_NO_ROOM_DO] = "Press BACK until you reach PICK YOUR LEVELS and untick some levels, or make room on the card. "
		"Then come back here.",
	[VW_TEXT_PLAN_FAILED] = "Setup could not check what your Vita already has.",
	[VW_TEXT_PLAN_FAILED_DO_CARD] = "Check that the memory card is still in this PC (or the Vita still plugged in), then press "
		"TRY AGAIN.",
	[VW_TEXT_PLAN_FAILED_DO_WIFI] = "Check that the Vita is on and VitaShell's box with the address is still open, then press "
		"TRY AGAIN.",
	/* (what is being sent now) */
	[VW_TEXT_SEND] = "Sending to your Vita. Now: %s.",
	/* (sent, of all, the time left) */
	[VW_TEXT_SEND_LEFT] = "%s of %s. Time left: %s",
	[VW_TEXT_SEND_STOP_HELP] = "Stops the sending. What is already sent stays, and nothing is left half done. Next time only the"
		" rest is sent.",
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
	[VW_TEXT_DONE_NOTHING] = "Your Vita is up to date: nothing needed sending.",
	[VW_TEXT_DONE_CARD_1] = "Tell this PC you are taking the card out (in your file manager, \"eject\" or \"safely remove\" "
		"it), then put it back in your Vita. With a cable: press Circle on the Vita, then unplug.",
	[VW_TEXT_DONE_WIFI_1] = "Press Circle on the Vita to close VitaShell's box with the address.",
	/* (the folder's name) */
	[VW_TEXT_DONE_INSTALL] = "First time only: on the Vita, open VitaShell. In its list, open the line for the memory card "
		"(the one whose name starts with the letters u and x), then data, then %s, then install. Press "
		"Cross on warthog and answer yes to each question. Warthog appears on the Vita's home screen.",
	[VW_TEXT_DONE_PLAY] = "Start Warthog from the home screen. Your levels are in its menus, ready to play. Something "
		"missing? Open this guide again and press UPDATE MY VITA.",
	[VW_TEXT_DONE_NO_PACKAGE] = "Warthog itself is not on this Vita yet, and Setup has no install file for it. Get Warthog's "
		"install file from where you got Chupathingy and install it with VitaShell; your levels are already in place.",
	[VW_TEXT_DONE_ROW] = "FINISH",
	[VW_TEXT_DONE_ROW_HELP] = "Next time, this page opens on UPDATE and sends only what changed.",

	/* later runs */
	[VW_TEXT_UPDATE] = "Update your Vita. Setup sends only what changed since last time.",
	/* (how many levels, the time) */
	[VW_TEXT_UPDATE_REMAKE] = "Chupathingy was updated since last time, so %d of your levels need making again (%s). Press "
		"UPDATE MY VITA and Setup does the rest.",
	[VW_TEXT_UPDATE_NOTHING] = "Nothing changed on this PC since last time. Press UPDATE MY VITA to check that your Vita has "
		"everything.",
	[VW_TEXT_UPDATE_ROW] = "UPDATE MY VITA",
	[VW_TEXT_UPDATE_ROW_HELP] = "Makes what needs making, finds your Vita the way you chose last time, and sends only what "
		"changed.",
	[VW_TEXT_UPDATE_CHANGE] = "ADD LEVELS",
	[VW_TEXT_UPDATE_CHANGE_HELP] = "Tick more levels to make and send. Levels already on your Vita stay there.",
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
