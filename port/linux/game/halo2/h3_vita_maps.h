/*
H3_VITA_MAPS.H - the Vita's level files made on a PC (h3_vita_maps.c)
*/

#ifndef __H3_VITA_MAPS_H
#define __H3_VITA_MAPS_H

/* whether this copy was started as chupathingy --make-vita-maps OUTDIR LEVEL... */
int h3_vita_maps_wanted(void);
/* the levels made (no window: before the platform starts); the process's exit status */
int h3_vita_maps_main(void);

#endif
