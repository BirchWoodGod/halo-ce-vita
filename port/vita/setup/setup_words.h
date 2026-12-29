/*
SETUP_WORDS.H

The words of the first start's YOUR GAMES and old saves screens
(setup_first.c) and of CHOOSE A GAME (setup_pick.c), in one place so they can be kept in step with the desktop
Setup's Vita page, which the player is sent to. Everyday words only: the
screens never name a protocol, a drive, a package or a file format. Every
failure says what happened and the one thing to do.

A %s or %d is filled by the screen; the comment says with what.
*/

#ifndef WARTHOG_VITA_SETUP_WORDS_H
#define WARTHOG_VITA_SETUP_WORDS_H

/* ---------- where things are on the PC and in Warthog's menus */

/* the desktop app, and the way to its Vita page */
#define WORDS_PC_APP "Chupathingy"
#define WORDS_PC_STEP_1 "On your PC, open " WORDS_PC_APP "."
#define WORDS_PC_STEP_2 "Choose Maps, then Set Up Your Vita."
#define WORDS_PC_STEP_3 "Follow the steps on the PC's screen."
#define WORDS_PC_SHORT "on your PC open " WORDS_PC_APP ", then Maps, then Set Up Your Vita"
/* where these screens are later (tools/vita_menus.py's rows) */
#define WORDS_SETTINGS_GAMES "Settings, Network Setup, Your Games"
#define WORDS_SETTINGS_FOLDER "Settings, Network Setup, Game Folder"
#define WORDS_SETTINGS_SAVES "Settings, Network Setup, Copy Old Saves"

/* ---------- YOUR GAMES */

#define WORDS_GAMES_TITLE "YOUR GAMES"
#define WORDS_GAMES_UNDER "What is ready to play on this Vita."
#define WORDS_GAME_HALO "Halo: Combat Evolved"
#define WORDS_GAME_HALO2 "Halo 2"
#define WORDS_GAME_HALO3 "Halo 3"
#define WORDS_GAME_READY "Ready to play"
#define WORDS_GAME_HALO_MISSING "Its maps were not found"
#define WORDS_GAME_NO_LEVELS "No levels on this Vita yet"
#define WORDS_GAME_NOT_IN_VERSION "Not in this version of Warthog yet"
/* a game's levels counted: "3 levels ready", "1 level ready" ... */
#define WORDS_COUNT_READY "%d %s ready"
#define WORDS_COUNT_SEND_AGAIN "%d to send again"
#define WORDS_COUNT_NO_MAP "%d without the original map"
#define WORDS_LEVEL "level"
#define WORDS_LEVELS "levels"
/* a level's row */
#define WORDS_LEVEL_READY "Ready"
#define WORDS_LEVEL_SEND_AGAIN "Send it again from your PC"
#define WORDS_LEVEL_NO_MAP "Its original map is not on this Vita"
/* under the list, when a level is not ready */
#define WORDS_SEND_AGAIN_WHY "Some levels were made for another version of Warthog."
#define WORDS_NO_MAP_WHY "A level needs the map it was made from. Send your levels again and the map comes with them."
#define WORDS_SEND_HOW "To send levels: " WORDS_PC_SHORT "."
#define WORDS_ADD_HOW "To add more levels: " WORDS_PC_SHORT "."
/* no Halo 2 or Halo 3 level at all */
#define WORDS_NONE_LEAD "Halo 2 and Halo 3 levels are made on your PC from your own copies of the games, then sent to this Vita."
/* Wi-Fi up (%s: the address, 192.168.1.23) and down */
#define WORDS_WIFI_UP "If the PC asks for this Vita's Wi-Fi address, it is %s"
#define WORDS_WIFI_DOWN "This Vita is not on Wi-Fi. To send over Wi-Fi, first connect it in the Vita's own Settings, under Network."
#define WORDS_WIFI_CARD "To send by memory card you do not need Wi-Fi."
/* the last line */
#define WORDS_GAMES_LATER_HALO "Halo: Combat Evolved is ready now. This screen is always under " WORDS_SETTINGS_GAMES "."
#define WORDS_GAMES_LATER "This screen is always under " WORDS_SETTINGS_GAMES "."
#define WORDS_BUTTON_CONTINUE "Continue"
#define WORDS_BUTTON_LOOK_AGAIN "Look again"
#define WORDS_MORE_ABOVE "MORE ABOVE"
#define WORDS_MORE_BELOW "MORE BELOW"

/* ---------- CHOOSE A GAME (setup_pick.c), and what the games' own menus say
of a level that cannot be started (host/vita_setup.c's answers to the game) */

#define WORDS_PICK_TITLE "CHOOSE A GAME"
#define WORDS_PICK_UNDER "Which game do you want to play?"
#define WORDS_PICK_SETTINGS "Settings, Network Setup, Switch Game"
/* a game's line when it cannot be started here */
#define WORDS_PICK_NOT_IN_APP "Not in this test version of Warthog"
/* under the list, for the game the bar is on (%s: Halo 2, Halo 3): what is
the matter, then the one thing to do */
#define WORDS_PICK_WHY_NO_LEVELS "%s has no levels on this Vita yet."
#define WORDS_PICK_WHY_NONE_READY "No %s level on this Vita is ready to play."
#define WORDS_PICK_WHY_NOT_IN_APP "This test version of Warthog cannot start %s."
#define WORDS_PICK_DO_SEND "To send levels: " WORDS_PC_SHORT "."
#define WORDS_PICK_DO_SEND_AGAIN "Send your levels again: " WORDS_PC_SHORT "."
#define WORDS_PICK_DO_FULL_APP "Install the full Warthog to play it."
#define WORDS_PICK_WHY_HALO_MISSING "Halo: Combat Evolved's maps were not found."
#define WORDS_PICK_DO_HALO_MISSING "Close Warthog and put the maps back, then open it again."
/* the line under a game that can be started, and the last line */
#define WORDS_PICK_READY_HINT "Press the button below to start it."
#define WORDS_PICK_LATER "To come back here: in Halo, " WORDS_PICK_SETTINGS ". In Halo 2 and Halo 3, Other Games."
#define WORDS_BUTTON_PLAY "Play"
#define WORDS_BUTTON_YOUR_GAMES "Your Games"
/* the other game's program did not start (%s: the game) */
#define WORDS_PICK_FAILED "%s could not be started."
#define WORDS_PICK_FAILED_DO "Choose it again. If it still does not start, install Warthog again."

/* a level in a game's own list, dimmed, and a campaign with no mission here */
#define WORDS_LEVEL_WHY_SEND_AGAIN "This level was made for another version of Warthog. Send it again from your PC: " \
	WORDS_PC_APP ", Maps, Set Up Your Vita."
#define WORDS_LEVEL_WHY_NO_MAP "This level's original map is not on this Vita. Send the level again from your PC and " \
	"the map comes with it."
#define WORDS_LEVEL_WHY_NOT_MADE "This level is not made for this Vita yet. Make and send it from your PC: " \
	WORDS_PC_APP ", Maps, Set Up Your Vita."
#define WORDS_CAMPAIGN_MISSING "Not on this Vita yet. Make and send it from your PC: " WORDS_PC_APP ", Maps, Set Up Your Vita."

/* ---------- the old apps' saves */

/* the apps, as the player knows them */
#define WORDS_APP_ARK "Project Ark"
#define WORDS_APP_HALOCE "Halo CE Vita"
#define WORDS_APP_DEV "Warthog Dev"

#define WORDS_SAVES_TITLE "COPY YOUR OLD SAVES?"
#define WORDS_SAVES_UNDER "Warthog found profiles from another Halo app on this Vita:"
/* a row: the profile's name, then where it is from */
#define WORDS_SAVES_FROM "from %s"
#define WORDS_SAVES_CLASH "Warthog already has a profile with this name. Tick it to use this one instead."
#define WORDS_SAVES_TWICE "Another app has a profile with this name too. Only one can be copied."
#define WORDS_SAVES_UNREADABLE "This profile is damaged and cannot be copied."
#define WORDS_SAVES_NOTE_1 "This only copies. The old app and its saves stay as they are."
#define WORDS_SAVES_NOTE_2 "Finished levels come across. A level you were in the middle of starts again."
#define WORDS_BUTTON_COPY "Copy these to Warthog"
#define WORDS_BUTTON_NOT_NOW "Not now"
#define WORDS_BUTTON_TICK "Tick or untick"
#define WORDS_SAVES_NONE_TICKED "Nothing is ticked. Tick a profile, or choose Not now."

#define WORDS_COPYING_TITLE "COPYING YOUR SAVES"
#define WORDS_COPYING_KEEP "Keep Warthog open. This takes a few seconds."

#define WORDS_COPIED_TITLE "SAVES COPIED"
/* %s: the names, "Chief, Bob" */
#define WORDS_COPIED_NAMES "Copied to Warthog: %s."
#define WORDS_COPIED_REPLACED "Warthog's own %s was put in a backup folder, not deleted."
#define WORDS_COPIED_SKIPPED "Left as they were in Warthog: %s."
#define WORDS_COPIED_SETTINGS "%d of your old settings were brought across."
#define WORDS_COPIED_MIDDLE "A level you were in the middle of starts again from its beginning."
#define WORDS_NOT_CARRIED "Not carried over:"
#define WORDS_NOT_CARRIED_FORGE "%d Forge %s made with a newer Project Ark that Warthog cannot open yet"
#define WORDS_FORGE_MAP "map"
#define WORDS_FORGE_MAPS "maps"
#define WORDS_NOT_CARRIED_BUTTONS "your changed buttons (set them again in Settings, Controls Setup)"
#define WORDS_NOT_CARRIED_SETTINGS "the old app's other settings (Warthog starts with its own)"

#define WORDS_NOT_NOW_TITLE "NOT NOW"
#define WORDS_NOT_NOW_FIRST "Nothing was copied. Your old saves stay where they are."
#define WORDS_NOT_NOW_SECOND "You can copy them any time: " WORDS_SETTINGS_SAVES "."

#define WORDS_SAVES_NONE_TITLE "NO OLD SAVES"
#define WORDS_SAVES_NONE_FIRST "Warthog found no profiles from " WORDS_APP_ARK " or " WORDS_APP_HALOCE " on this Vita."
#define WORDS_SAVES_NONE_SECOND "There is nothing to copy."

/* the failures: what happened, then the one thing to do */
#define WORDS_FAILED_TITLE "SAVES NOT COPIED"
#define WORDS_FAILED_SPACE "The memory card is full, so nothing was copied."
#define WORDS_FAILED_SPACE_DO "Free some space on the card, then try again: " WORDS_SETTINGS_SAVES "."
#define WORDS_FAILED_READ "An old save could not be read, so nothing was copied."
#define WORDS_FAILED_WRITE "The saves could not be written to the memory card, so nothing was copied."
#define WORDS_FAILED_CHECK "A copied save did not match the old one, so nothing was kept."
#define WORDS_FAILED_DO "Try again: " WORDS_SETTINGS_SAVES ". Your old saves are untouched."

/* ---------- GAME FOLDER (setup_folder.c). This screen is about the Vita's
cards, so it names them as the Vita's file managers do (ux0:, uma0:, imc0:) */

#define WORDS_FOLDER_TITLE "GAME FOLDER"
#define WORDS_FOLDER_UNDER "Where Warthog looks for your maps and levels."
#define WORDS_FOLDER_AUTO "Automatic"
#define WORDS_FOLDER_UX0 "Memory card (ux0:)"
#define WORDS_FOLDER_UMA0 "SD2Vita (uma0:)"
#define WORDS_FOLDER_IMC0 "Internal storage (imc0:)"
#define WORDS_FOLDER_CHOSEN "CHOSEN"
/* the card Automatic uses now ("ux0:") */
#define WORDS_FOLDER_AUTO_NOW "The first that has your games: now %s"
#define WORDS_FOLDER_NOT_THERE "Not found on this Vita"
#define WORDS_FOLDER_HAS_FILES "Has game files"
#define WORDS_FOLDER_NO_FILES "No game files yet"
/* after either: the card's free space ("12,345 MB") */
#define WORDS_FOLDER_FREE "  -  %s free"
/* the folder ("uma0:data/warthog-vita") */
#define WORDS_FOLDER_WILL "Choose this, and Warthog looks for its game files in %s."
#define WORDS_FOLDER_WILL_AUTO "Warthog looks on each card for its game files. Now it would use %s."
#define WORDS_FOLDER_DONE "Warthog now looks for its game files in %s."
/* the card ("uma0:") */
#define WORDS_FOLDER_WHY_NOT_THERE "%s was not found on this Vita, so it cannot be chosen. If it is a card, put it in, then open " \
	"this screen again: " WORDS_SETTINGS_FOLDER "."
#define WORDS_FOLDER_NOTHING_MOVED "Nothing is moved or deleted. Copy the maps folder there yourself, and the levels from your PC " \
	"(vitamaps and the maps_halo folders)."
#define WORDS_FOLDER_SAVES_STAY "Your saves and settings stay on the memory card whichever you choose."
#define WORDS_FOLDER_NOT_KEPT "The choice could not be saved to the memory card, so Warthog looks where it did before."
#define WORDS_FOLDER_NOT_KEPT_DO "Free some space on the memory card, then try again: " WORDS_SETTINGS_FOLDER "."
/* at a start without the chosen card: the card ("uma0:"), the folder used this time */
#define WORDS_FOLDER_CARD_GONE "%s was not found, so this time Warthog looks for its game files in %s."
#define WORDS_FOLDER_CARD_GONE_DO "Your choice is kept: put the card in and start Warthog again. To change it: " \
	WORDS_SETTINGS_FOLDER "."
#define WORDS_BUTTON_CHOOSE "Choose"
#define WORDS_BUTTON_BACK "Back"

#endif
