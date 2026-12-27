/*
H3_VITA_MAPS.H - the Vita's level files made on a PC (h3_vita_maps.c)
*/

#ifndef __H3_VITA_MAPS_H
#define __H3_VITA_MAPS_H

/* whether this copy was started as chupathingy --make-vita-maps OUTDIR LEVEL... */
int h3_vita_maps_wanted(void);
/* the levels made (no window: before the platform starts); the process's exit status */
int h3_vita_maps_main(void);
/* (vita_maps_send.c) chupathingy --send-vita-maps FOLDER HOST[:PORT]: a made folder's levels sent to the Vita's FTP
server, only what its card does not have (made_delta.h); the process's exit status */
int vita_maps_send_main(int argc, char const *const *argv);

#endif
