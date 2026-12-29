#ifndef MCC_MAIN_H
#define MCC_MAIN_H
boolean mcc_main_load_failed(char const *name);
boolean mcc_main_network_load_failed(char const *name);
boolean mcc_main_map_completed(void);
boolean mcc_main_campaign_won(void);
#if defined(HALO_MCC) && !HALO_MCC
/* no MCC maps in this build (HALO_MCC, halo_port_features.h): the hooks
the shared code calls do nothing, their arguments unevaluated */
#define mcc_main_campaign_won() ((boolean)0)
#define mcc_main_load_failed(a0) ((void)sizeof(a0), (boolean)0)
#if defined(HALO_CONSOLE_LEVELS_CLOSED) && defined(HALO_HALO2)
/* (but a game hosted on a level the console's build keeps closed: left
with why said, halo2_mode.c) */
boolean halo2_mode_closed_level_join_failed(char const *map_name);
#define mcc_main_network_load_failed(a0) halo2_mode_closed_level_join_failed(a0)
#else
#define mcc_main_network_load_failed(a0) ((void)sizeof(a0), (boolean)0)
#endif
#define mcc_main_map_completed() ((boolean)0)
#endif

#endif
