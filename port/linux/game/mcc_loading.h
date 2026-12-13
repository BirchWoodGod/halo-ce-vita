/* Loading feedback is local presentation; it never advances game or network state. */
#ifndef MCC_LOADING_H
#define MCC_LOADING_H

enum mcc_loading_stage {
    MCC_LOADING_RESOURCES,
    MCC_LOADING_TAGS,
    MCC_LOADING_SCRIPTS,
    MCC_LOADING_GEOMETRY,
    MCC_LOADING_AUDIO,
    MCC_LOADING_BITMAPS,
    MCC_LOADING_VALIDATION,
    MCC_LOADING_SCENARIO,
    MCC_LOADING_STAGES
};

/* The next MCC load's screen stays up at least this long (display.loading_screen's
 * seconds, game.c): it stands in for the timed loading screen rather than following it. */
void mcc_loading_hold(unsigned long milliseconds);
/* Returns ownership: only the caller that starts feedback may end it. */
int mcc_loading_begin(char const *name);
void mcc_loading_stage(enum mcc_loading_stage stage);
void mcc_loading_update(enum mcc_loading_stage stage, unsigned long done, unsigned long total);
void mcc_loading_pulse(void);
void mcc_loading_end(int success);

#if defined(HALO_MCC) && !HALO_MCC
/* no MCC maps in this build (HALO_MCC, halo_port_features.h): the hooks
the shared code calls do nothing, their arguments unevaluated */
#define mcc_loading_begin(a0) ((void)sizeof(a0), (int)0)
#define mcc_loading_end(a0) ((void)sizeof(a0), (void)0)
#define mcc_loading_hold(a0) ((void)sizeof(a0), (void)0)
#endif

#endif
