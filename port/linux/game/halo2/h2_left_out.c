/*
H2_LEFT_OUT.C

(port) What Halo 2 mode's units call of its own copy of a Custom Edition map
loader, which this tree leaves out: the game has its own loader
(port/linux/game/ark/ark_left_out.c did the same for the --ark build). The
CRC the sound code took from it is the game's own (memory/crc.c), and the
header question the kit asked is content_map_probe's (content_map_header.h).
*/

#include "cseries.h"
#include "cache_file_formats.h"

/* (the left-out loader converted MCC's sounds as it loaded a map: nothing
to point at) */
void custom_edition_cache_convert_mcc_sounds(
	struct mcc_sound_source const *source)
{
	(void)source;
}
