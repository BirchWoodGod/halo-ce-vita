#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */
#include "cseries.h"
#include "../../../linux/game/mcc_cache.h"
#include "mcc_environment_shader.h"

void mcc_environment_shader_begin(unsigned short flags)
{
    /* 0x8 is the MCC environment tag's alternate bump attenuation flag.
     * A specular-mask-only texture does not carry a surface normal. */
    mcc_environment_shader_set(mcc_cache_tags_loaded() && (flags&8) && !(flags&2));
}

void mcc_environment_shader_end(void)
{
    mcc_environment_shader_set(0);
}
#endif /* HALO_MCC */
