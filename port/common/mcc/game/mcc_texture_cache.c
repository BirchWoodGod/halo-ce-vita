/* MCC-only hardware descriptors over immutable converted pixel allocations.
 * Neither the Xbox/CE bitmap descriptors nor their LRU state are rewritten. */
#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */
#include "cseries.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "rasterizer/rasterizer_swizzle.h"
#include "../../../linux/game/mcc_cache.h"
#include "../../../linux/game/mcc_texture_cache.h"
#include "../../../linux/game/content_bitmap_format.h"
#include "../../../linux/src/mcc_texture_bridge.h"
#include <xtl.h>

/* port: the bitmap's pixels for the CPU's lighting samples, where its 32-bit
base address can name them: a 64-bit build's (cseries/xbox_address.h) are
host memory, so its CPU lighting of MCC maps goes without them */
long bitmap_format_to_d3d_format(short format, word flags);
long bitmap_format_to_d3d_linear_format(short format, word flags);

static void mcc_texture_base(struct bitmap_data const *bitmap,void const *pixels)
{
#ifdef HALO_ADDRESS_TRANSLATED
    (void)bitmap; (void)pixels;
#else
    ((struct bitmap_data *)bitmap)->base_address=(void *)pixels;
#endif
}

void *mcc_texture_cache_get(struct bitmap_data const *bitmap,boolean load)
{
    unsigned long format,size=0,bytes,pitch;
    boolean linear;
    int coverage;
    void const *pixels;
    void *registered;
    if (!bitmap || !mcc_cache_tags_loaded()) return NULL;
    registered=mcc_texture_bridge_find(bitmap);
    if (registered) {
        /* CPU object lighting samples the same packed pixels after asking
         * the hardware cache whether the lightmap/diffuse map is ready. */
        if (!bitmap->base_address) {
            pixels=mcc_cache_bitmap_pixels(bitmap,&bytes,NULL);
            if (!pixels) return NULL;
            mcc_texture_base(bitmap,pixels);
        }
        return registered;
    }
    if (!load) return NULL;
    pixels=mcc_cache_bitmap_pixels(bitmap,&bytes,&coverage);
    linear=(bitmap->flags&(1<<4))!=0;
    if (!pixels || !content_bitmap_format_d3d(bitmap->format,linear)) return NULL;
    /* port: the Xbox texture cache's own Direct3D format table
    (xbox_texture_cache.c), with the v16u16 bit left out: MCC's bitmaps were
    never drawn as V16U16 */
    format=((unsigned long)(linear ? bitmap_format_to_d3d_linear_format(bitmap->format,(word)(bitmap->flags&~(1<<5))) :
        bitmap_format_to_d3d_format(bitmap->format,(word)(bitmap->flags&~(1<<5))))<<D3DFORMAT_FORMAT_SHIFT)|
        D3DFORMAT_BORDERSOURCE_COLOR|D3DFORMAT_DMACHANNEL_A;
    if (linear) {
        pitch=(unsigned long)bitmap_mipmap_get_row_pitch((struct bitmap_data *)bitmap,0);
        if (bitmap->width>4096 || bitmap->height>4096 || pitch>16384) {
            format|=(1<<D3DFORMAT_MIPMAP_SHIFT)|(2<<D3DFORMAT_DIMENSION_SHIFT);
            registered=mcc_texture_bridge_register_linear(bitmap,format,bitmap->width,bitmap->height,
                (pitch+63)&~63UL,pixels,bytes);
            if (registered && coverage) mcc_texture_bridge_meter(bitmap);
            if (registered) mcc_texture_base(bitmap,pixels);
            return registered;
        }
        pitch=(pitch+D3DTEXTURE_PITCH_ALIGNMENT-1)/D3DTEXTURE_PITCH_ALIGNMENT;
        if (!pitch || pitch>(D3DSIZE_PITCH_MASK>>D3DSIZE_PITCH_SHIFT)+1) return NULL;
        format|=(1<<D3DFORMAT_MIPMAP_SHIFT)|(2<<D3DFORMAT_DIMENSION_SHIFT);
        size=((pitch-1)<<D3DSIZE_PITCH_SHIFT)|
            ((bitmap->height-1)<<D3DSIZE_HEIGHT_SHIFT)|(bitmap->width-1);
    } else {
        format|=(floor_log2(bitmap->depth)<<D3DFORMAT_PSIZE_SHIFT)|
            (floor_log2(bitmap->height)<<D3DFORMAT_VSIZE_SHIFT)|
            (floor_log2(bitmap->width)<<D3DFORMAT_USIZE_SHIFT)|
            ((bitmap->type==1 ? 3 : 2)<<D3DFORMAT_DIMENSION_SHIFT)|
            ((rasterizer_xbox_bitmap_get_max_mipmap_count((struct bitmap_data *)bitmap)+1)<<D3DFORMAT_MIPMAP_SHIFT)|
            (bitmap->type==2 ? D3DFORMAT_CUBEMAP : 0);
    }
    registered=mcc_texture_bridge_register(bitmap,format,size,pixels,bytes);
    if (registered && coverage) mcc_texture_bridge_meter(bitmap);
    if (registered) mcc_texture_base(bitmap,pixels);
    return registered;
}

void mcc_texture_cache_dispose(void) {mcc_texture_bridge_dispose();}
#endif /* HALO_MCC */
