#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */
#include "../../../linux/game/mcc_errors.h"
#include <stdio.h>
#include <string.h>

char const *mcc_status_explanation(enum mcc_cache_status status)
{
    switch (status) {
    case MCC_CACHE_OK: return "";
    case MCC_CACHE_WRONG_VERSION:
        return "It isn't an MCC map of Halo: Combat Evolved.";
    case MCC_CACHE_OTHER_GAME:
        return "It is a map of another Halo game, not a Halo 1 MCC map.";
    case MCC_CACHE_NO_MEMORY:
        return "Not enough memory for this map.";
    case MCC_CACHE_READ_FAILED:
        return "Its file can't be read.";
    case MCC_CACHE_BAD_FILE_SIZE:
        return "Its file is incomplete. Install it again.";
    default:
        return "It is damaged or unsupported.";
    }
}

/* What the dialog says: the map by its whole name (the dialog breaks lines
 * at spaces), then the reason's sentences that fit. The log's lines have the
 * failing check; a reason's pointer to the log is left out. */
void mcc_error_message(char const *name, char const *reason, char *out, size_t size)
{
    size_t i;
    size_t length;
    size_t end;
    char const *tail;
    char summary[161];
    if (!out || !size) return;
    if (name && !strncmp(name, "mcc_maps", 8) && (name[8] == '/' || name[8] == '\\')) name += 9;
    if (!reason) reason="It is damaged or unsupported.";
    length=strlen(reason);
    tail=strstr(reason,"See debug.txt");
    if (tail) length=(size_t)(tail-reason);
    while (length && reason[length-1]==' ') --length;
    if (length>=sizeof(summary)) length=sizeof(summary)-1;
    /* (whole sentences only, past the first) */
    for (end=0,i=0;i<length;i++)
        if (reason[i]=='.' && (i+1==length || reason[i+1]==' ') && (!end || i<120)) end=i+1;
    if (end) length=end;
    snprintf(summary,sizeof(summary),"%.*s",(int)length,reason);
    if (!summary[0]) snprintf(summary,sizeof(summary),"It is damaged or unsupported.");
    if (name && name[0]) snprintf(out, size, "%s can't be played. %s",name,summary);
    else snprintf(out, size, "%s",summary);
    for (i = 0; out[i]; i++)
        if ((unsigned char)out[i] < 32 || (unsigned char)out[i] >= 127) out[i] = '?';
}

void mcc_error_text(char const *name, char const *reason, wchar_t *out, size_t size)
{
    char message[512];
    size_t i;
    if (!out || !size) return;
    mcc_error_message(name, reason, message, sizeof(message));
    for (i = 0; message[i] && i < size - 1; i++) out[i] = (unsigned char)message[i];
    out[i] = 0;
}
#endif /* HALO_MCC */
