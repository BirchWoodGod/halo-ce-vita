/*
STRINGS.H

POSIX's case-blind comparisons, which Windows' C runtime names _stricmp and
_strnicmp (Halo 2 mode's units, port/linux/game/halo2).
*/

#ifndef __HALO_WINDOWS_STRINGS_H
#define __HALO_WINDOWS_STRINGS_H

#include <string.h>

#ifndef strcasecmp
#define strcasecmp _stricmp
#endif
#ifndef strncasecmp
#define strncasecmp _strnicmp
#endif

#endif
