/*
OPENSAUCE_INITC.H

OpenSauce's initc.txt (port/common/modes/opensauce/game/opensauce_initc.c): the file of
console commands OpenSauce's game runs at startup in place of init.txt, here
run after init.txt from the OpenSauce maps' own folder.
*/

#ifndef OPENSAUCE_INITC_H
#define OPENSAUCE_INITC_H

/* at startup, after init.txt (console_startup): initc.txt from an OpenSauce
mod's folder when its menus are played (maps_<pack>), else from maps_os, run
as init.txt is. Not in SPV3 mode, whose initc.txt is its own (spv3_initc.c),
and not on a dedicated server, as in OpenSauce */
void opensauce_initc_run(void);

#endif
