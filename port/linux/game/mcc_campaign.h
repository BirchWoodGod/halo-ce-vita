#ifndef MCC_CAMPAIGN_H
#define MCC_CAMPAIGN_H
#include "cseries.h"
struct hs_function_definition;
#define MCC_CAMPAIGN_SNAPSHOT_V1_BYTES 752u
#define MCC_CAMPAIGN_SNAPSHOT_V4_BYTES 764u
#define MCC_CAMPAIGN_SNAPSHOT_V5_BYTES 768u
#define MCC_CAMPAIGN_SNAPSHOT_V6_BYTES 772u
#define MCC_CAMPAIGN_SNAPSHOT_BYTES 776u
#define MCC_HS_CAMPAIGN_FIRST 0x7010
struct hs_function_definition *mcc_campaign_function(short index);
short mcc_campaign_find(char const *name);
void mcc_campaign_begin(void);
void mcc_campaign_dispose(void);
void mcc_campaign_reset_model_lighting(void);
boolean mcc_campaign_fade_active(void);
void mcc_campaign_render(short local_player);
void mcc_campaign_snapshot(void *out);
real mcc_campaign_effects_gain(void);
boolean mcc_campaign_unlimited_ammo(void);
real mcc_campaign_mix_gain(boolean music);
int mcc_campaign_validate(void const *in, unsigned long bytes);
int mcc_campaign_restore(void const *in, unsigned long bytes);
/* Implemented beside the native interpreter's private stack declarations. */
void mcc_sleep_forever_evaluate(short function, long thread, boolean initialize);
void mcc_script_finished_evaluate(short function, long thread, boolean initialize);
#if defined(HALO_MCC) && !HALO_MCC
/* no MCC maps in this build (HALO_MCC, halo_port_features.h): the hooks
the shared code calls do nothing, their arguments unevaluated */
#define mcc_campaign_fade_active() ((boolean)0)
#define mcc_campaign_mix_gain(a0) ((void)sizeof(a0), (real)1)
#define mcc_campaign_render(a0) ((void)sizeof(a0), (void)0)
#define mcc_campaign_reset_model_lighting() ((void)0)
#define mcc_campaign_unlimited_ammo() ((boolean)0)
#endif

#endif
