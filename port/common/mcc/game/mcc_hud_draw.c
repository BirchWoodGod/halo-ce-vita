/* The MCC canvas is 960p, while native UI/HUD coordinates are 480p.
 * Keep full-resolution texture samples and convert only screen geometry. */
#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */
#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "game/players.h"
#include "game/game.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "interface/hud_draw.h"
#include "interface/weapon_hud_interface_definition.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "../../../linux/game/mcc_cache.h"
#include "../../../linux/game/mcc_hud_draw.h"
#include "../../../linux/game/hud_button_layout.h"
#include "../../../linux/game/hud_buttons.h"
/* port: GulchCE's controller glyphs (controller_glyphs.c) are not ours yet:
MCC prompts draw the stock style (2) and no controller glyphs */
#define controller_glyph_style() 2
#define controller_glyph_draw(style, entry, icon, cursor, color, unbind) FALSE
#include <string.h>

long halo_screen_width(void);
int config_boolean(char const *name);
long hud_hires_asset_count(void);
long hud_hires_mcc_asset(void const *bitmap);
char const *hud_hires_asset_tag(long asset);
/* port: GulchCE's high-res HUD registers these buttons as placeholders,
which ours does not do yet: MCC maps keep their own button art here */
static void hud_hires_register_placeholder(long asset, unsigned long const *texture)
{
    (void)asset; (void)texture;
}
void xgpu_mcc_texture_unbind(unsigned long const *resource);

static struct {
    struct bitmap_data *bitmap;
    long asset;
    boolean attempted;
} mcc_buttons[14];
static short mcc_buttons_style;
static short mcc_weapon_frame=NONE;

/* The outermost populated parent owns the inherited layout. A weapon can
 * replace its ammunition artwork without relocating that parent's counter.
 * Empty/crosshair-only parents cannot override an authored child layout.
 * Scope the choice to this draw, never to the shared tag or another player. */
void mcc_hud_weapon_frame_begin(long hud_index)
{
    struct weapon_hud_interface_definition const *hud;
    short depth,frame=FALSE,corner=NONE;
    mcc_weapon_frame=NONE;
    if (!mcc_cache_tags_loaded()) return;
    mcc_weapon_frame=FALSE;
    for (depth=0;hud_index!=NONE && depth<16;depth++) {
        hud=tag_get('wphi',hud_index);
        if (!mcc_cache_contains(hud,sizeof(*hud))) return;
        if (hud->statics.count || hud->meters.count || hud->numbers.count || hud->overlays.count) {
            /* A hierarchy spanning distinct authored anchors keeps the MCC
             * frame; only a common inherited corner uses stock safe margins. */
            if (corner!=NONE && corner!=hud->absolute_placement.corner) return;
            corner=hud->absolute_placement.corner;
            frame=hud->absolute_placement.pad==MCC_HUD_NATIVE_FRAME;
        }
        hud_index=hud->parent_hud.index;
    }
    if (hud_index==NONE) mcc_weapon_frame=frame;
}

void mcc_hud_weapon_frame_end(void)
{
    mcc_weapon_frame=NONE;
}

/* Whether a meter's sheet is point sampled: an MCC map's own sheet (not one
 * the high-res HUD stands in for, hud_hires_mcc_asset). A meter's fill order
 * is in its texels' color; filtered, a texel at the edge of one of its rows
 * mixes in the row next to it or the gap between them, and the fill there
 * runs on past the meter's value as a thin line (Crash Site's minigun: a
 * line along the top of its third ammunition bar, #2494). Its edges are a
 * little rougher point sampled, as the Xbox's were drawn larger. */
boolean mcc_hud_meter_point_sampled(struct bitmap_data const *bitmap)
{
    return mcc_cache_tags_loaded() && bitmap && hud_hires_mcc_asset(bitmap) == NONE;
}

void mcc_hud_glyphs_dispose(void)
{
    long i;
    for (i=0;i<14;i++) if (mcc_buttons[i].bitmap) {
        hud_hires_register_placeholder(mcc_buttons[i].asset,NULL);
        xgpu_mcc_texture_unbind(xbox_pointer(mcc_buttons[i].bitmap->hardware_format));
        bitmap_delete(mcc_buttons[i].bitmap);
    }
    memset(mcc_buttons,0,sizeof(mcc_buttons));
}

/* Identify the controller entry, not its sequence: custom weapon/pickup
 * icons can use the same sequence numbers and must retain their artwork. */
/* port: the middle of the text line's capitals, which GulchCE's draw_string
measures (draw_unicode_string_capital_middle); here the middle of the line's
bounds, near enough for a button drawn beside the text */
static real mcc_hud_capital_middle(rectangle2d const *cursor)
{
    return ((real)cursor->y0+(real)cursor->y1)*0.5f;
}

/* the HUD globals' button icon (0 A .. 17) the icon is, or NONE */
static short mcc_hud_button_entry(struct icon_hud_element_definition const *icon)
{
    short i;
    struct icon_hud_element_definition const *buttons;
    if (!hud_globals) return NONE;
    buttons=xbox_pointer(hud_globals->messaging.button_icons.address);
    if (!buttons) return NONE;
    for (i=0;i<18 && i<hud_globals->messaging.button_icons.count;i++)
        if (icon==buttons+i) return i;
    return NONE;
}

static short mcc_hud_button_index(struct icon_hud_element_definition const *icon)
{
    short i=mcc_hud_button_entry(icon);
    if (i==NONE) return NONE;
    return i<6 ? i : config_boolean("display.high_res_hud") ? hud_button_control_slot(i,
        icon->frame_rate>0 ? game_time_get()/icon->frame_rate : 0) : NONE;
}

static struct bitmap_data const *mcc_hud_button_bitmap(short index)
{
    /* port: (until our high-res HUD takes placeholders: hud_hires_register_placeholder) */
    (void)index;
    return NULL;
}

/* Menu artwork has straight alpha; the gameplay HUD's multiply-add blend
 * would expose RGB stored under transparent pixels around the button. */
static void mcc_hud_button_draw(struct bitmap_data const *bitmap, real x, real bottom,
    real scale, pixel32 color, short index)
{
    struct rasterizer_dynamic_screen_geometry_parameters parameters;
    struct dynamic_screen_vertex vertices[4];
    short i;
    real y=bottom-26.0f*scale;
    real width=21.0f*scale, height=26.0f*scale;
    real u=21.0f/32.0f,v=26.0f/32.0f;
    if (index>=6) {
        width=(index<8 ? 44.0f : 32.0f)*scale;
        height=(index<8 ? 33.0f : 34.0f)*scale;
        y=bottom-13.0f*scale-height*0.5f;
        u=(index<8 ? 50.0f : 36.0f)/64.0f;v=(index<8 ? 35.0f : 40.0f)/64.0f;
        hud_button_control_bounds(index,&x,&y,&width,&height);
    }
    if (config_boolean("display.high_res_hud"))
        hud_button_face_bounds(mcc_buttons_style,index,&x,&y,&width,&height);
    memset(&parameters,0,sizeof(parameters));
    parameters.map[0]=(struct bitmap_data *)bitmap;
    parameters.map_texture_scale[0].i=parameters.map_texture_scale[0].j=1.0f;
    parameters.map_scale[0].i=parameters.map_scale[0].j=1.0f;
    parameters.framebuffer_blend_function=index>=6 ? 7 : 0; /* HUD blend for sticks/triggers */
    for (i=0;i<4;i++) {
        boolean right=((i+1)&2)!=0, bottom=i>1;
        vertices[i].position.x=x+(right ? width : 0.0f);
        vertices[i].position.y=y+(bottom ? height : 0.0f);
        vertices[i].texture_coordinates.x=right ? u : 0.0f;
        vertices[i].texture_coordinates.y=bottom ? v : 0.0f;
        vertices[i].color=index>=6 ? color : (color&0xFF000000UL)|0xFFFFFFUL;
    }
    rasterizer_psuedo_dynamic_screen_quad_draw(&parameters,vertices);
}

/* MCC child anchors are 0=inherited, 1..9=the nine absolute anchors.
 * The field occupies offset 6 in a weapon HUD element header (native pad).
 * Resolve into caller-owned storage, never into the shared parent tag. */
struct hud_absolute_placement_definition const *mcc_hud_child_placement(
    struct hud_absolute_placement_definition const *parent, void const *element,
    struct hud_absolute_placement_definition *storage)
{
    unsigned short child;
    if (!mcc_cache_tags_loaded()) return parent;
    memcpy(&child,(unsigned char const *)element+6,sizeof(child));
    if (!child || child>9) return parent;
    *storage=*parent;
    storage->corner=(short)(child-1);
    return storage;
}

real mcc_hud_canvas_scale(void)
{
    return mcc_cache_tags_loaded() ? 0.5f : 1.0f;
}

real mcc_hud_bitmap_scale(long bitmap_group_index)
{
    struct bitmap_group const *group;
    if (!mcc_cache_tags_loaded() || bitmap_group_index==NONE) return 1.0f;
    group=bitmap_group_get(bitmap_group_index);
    return group->flags&(0x10|0x80) ? 0.25f : 0.5f;
}

/* A prompt's button in HD (input.hud_buttons "hd": hud_buttons.c) in the
 * box the map's picture would take, as Xbox and Custom Edition maps have it;
 * FALSE where it isn't (classic, or a button with no HD picture), and the
 * map's picture is drawn. The words after it keep their places. */
static boolean mcc_hud_hd_button(struct icon_hud_element_definition const *icon,
    struct bitmap_data const *bitmap, real_rectangle2d const *clip, point2d const *point,
    real pixel_scale, pixel32 color)
{
#ifdef HALO_HD_BUTTONS
    short entry=mcc_hud_button_entry(icon);
    real width, height, base_alpha, fade;
    if (entry==NONE) return FALSE;
    width=(clip ? clip->x1-clip->x0 : 1.0f)*bitmap->width*pixel_scale;
    height=(clip ? clip->y1-clip->y0 : 1.0f)*bitmap->height*pixel_scale;
    /* (the message's fade, as a share of the messages' own color's alpha) */
    base_alpha=(real)((hud_globals->messaging.color.color>>24)&0xFF);
    fade=base_alpha>0.0f ? (real)((color>>24)&0xFF)/base_alpha : 1.0f;
    return hud_buttons_draw(entry,(real)point->x,(real)point->y-height,width,height,MIN(fade,1.0f));
#else
    (void)icon;(void)bitmap;(void)clip;(void)point;(void)pixel_scale;(void)color;
    return FALSE;
#endif
}

boolean mcc_hud_icon_draw(long bitmap_group_index, struct bitmap_data const *bitmap,
    real_rectangle2d const *clip, rectangle2d *cursor, pixel32 color,
    struct icon_hud_element_definition const *icon, boolean menu)
{
    real viewport_scale, pixel_scale, offset_scale, advance;
    point2d point;
    if (!mcc_cache_tags_loaded()) return FALSE;
    viewport_scale=!menu && local_player_count()>1 ? 0.75f : 1.0f;
    if (!menu) {
        short button_index;
        struct bitmap_data const *button;
        /* MCC identifies its own entries; authored pickup/weapon icons retain
         * their map artwork. The optional glyph service owns only new styles. */
        if (config_boolean("display.high_res_hud") && hud_globals &&
            hud_globals->messaging.button_icons.address) {
            short entry;
            struct icon_hud_element_definition const *buttons=xbox_pointer(hud_globals->messaging.button_icons.address);
            for (entry=0;entry<18 && entry<hud_globals->messaging.button_icons.count;entry++)
                if (icon==buttons+entry && controller_glyph_draw(controller_glyph_style(),entry,icon,cursor,color,xgpu_mcc_texture_unbind))
                    return TRUE;
        }
        button_index=mcc_hud_button_index(icon);
        button=mcc_hud_button_bitmap(button_index);
        if (button) {
            /* Match the native High-Res HUD's 21x26 face, capital center
             * and text advance. Low-res MCC retains its existing geometry. */
            boolean high_res=config_boolean("display.high_res_hud");
            real button_scale=viewport_scale*(high_res ? 1.0f : 20.0f/26.0f);
            real x=cursor->x0+(high_res ? 4.0f : 2.0f)*viewport_scale;
            real bottom=mcc_hud_capital_middle(cursor)+
                (high_res ? 13.0f : 10.0f)*viewport_scale;
            if (!high_res) {x=(short)x;bottom=(short)bottom;}
            /* Preserve the icon opacity override used by the bitmap path. */
            mcc_hud_button_draw(button,x,bottom,button_scale,icon->flags&2 ? icon->color : color,button_index);
            if (high_res)
                cursor->x0+=(short)((button_index<4 ? 22.0f : button_index<6 ? 20.0f :
                    button_index<8 ? 45.0f : 33.0f)*viewport_scale);
            else
                cursor->x0=(short)(x+21.0f*button_scale-3.0f*viewport_scale);
            return TRUE;
        }
    }
    pixel_scale=viewport_scale*mcc_hud_bitmap_scale(bitmap_group_index);
    /* Native gameplay icons use bitmap units for offsets and text advance,
     * truncating each scaled offset before adding it to the text cursor. */
    offset_scale=menu ? viewport_scale : pixel_scale;
    if (menu) {
        point.x=(short)(cursor->x0+icon->offset.x*offset_scale+1.0f);
        point.y=(short)(cursor->y1-icon->offset.y*offset_scale-2.0f);
    } else {
        point.x=cursor->x0+(short)(icon->offset.x*offset_scale);
        point.y=cursor->y1-(short)(icon->offset.y*offset_scale);
    }
    if (menu) {
        /* A map's HUD icon baseline may be custom-authored for its messages.
         * Native pause labels use the selected UI font instead. Align their
         * glyphs to its capitals, without resizing or changing the font. The
         * empty string measures this same line without introducing wrapping. */
        real height=(clip ? clip->y1-clip->y0 : 1.0f)*bitmap->height*pixel_scale;
        point.y=(short)(mcc_hud_capital_middle(cursor)+height*0.5f);
    }
    if (menu || !mcc_hud_hd_button(icon,bitmap,clip,&point,pixel_scale,color))
        hud_draw_bitmap_direct(bitmap,_hud_anchor_bottom_left,&point,clip,pixel_scale,0.0f,
            icon->flags&2 ? icon->color : color,FALSE);
    advance=icon->width_offset*offset_scale;
    if (!(icon->flags&4)) {
        real width=(clip ? clip->x1-clip->x0 : 1.0f)*bitmap->width;
        advance=menu ? advance+width*pixel_scale : (width+icon->width_offset)*pixel_scale;
    }
    cursor->x0=(short)(point.x+advance);
    return TRUE;
}

/* The four edge-center anchors are H1A additions (5..8). Keep them in
 * MCC tags and handle them here instead of changing the native enum. */
static boolean mcc_hud_edge(short anchor)
{
    return mcc_cache_tags_loaded() && anchor>=5 && anchor<=8;
}

static short mcc_hud_frame_inset(short gap,long maximum)
{
    return gap>4 ? (short)MIN(gap-gap/3,maximum) : 0;
}

boolean mcc_hud_anchor_point(short anchor, struct hud_placement_definition const *placement,
    struct bitmap_data const *bitmap, real scale, rectangle2d const *window,
    rectangle2d const *viewport, point2d *point)
{
    real x,y;
    rectangle2d frame;
    long horizontal_inset;
    if (!mcc_cache_tags_loaded() || anchor<0 || anchor>8 || anchor==4) return FALSE;
    if (anchor<4 && (mcc_weapon_frame!=NONE ? mcc_weapon_frame :
        placement->pad==MCC_HUD_NATIVE_FRAME)) return FALSE;
    horizontal_inset=halo_screen_width()/20;
    /* MCC's 2.5% title-safe frame versus the Xbox's 7.5%. Derive each
     * player's frame from its viewport; leave the small split-screen seam
     * inset alone. Cap the correction at 5% of the 480p screen so zoom
     * layouts retain their extra inset. Centre anchors use the native path. */
    /* With display.mcc_hud_safe_zone (off by default), the corners and edge
     * centers sit in display.hud_safe_zone's frame instead, as a stock map's
     * corners do (hud_safe_zone_bounds). */
    if (config_boolean("display.mcc_hud_safe_zone")) {
        hud_safe_zone_bounds(&frame);
    } else {
        frame=*window;
        frame.x0-=mcc_hud_frame_inset(window->x0-viewport->x0,horizontal_inset);
        frame.x1+=mcc_hud_frame_inset(viewport->x1-window->x1,horizontal_inset);
        frame.y0-=mcc_hud_frame_inset(window->y0-viewport->y0,24);
        frame.y1+=mcc_hud_frame_inset(viewport->y1-window->y1,24);
    }
    if (anchor<4) {
        x=(anchor&1 ? frame.x1 : frame.x0)+placement->offset.x*scale*(anchor&1 ? -1 : 1);
        y=(anchor&2 ? frame.y1 : frame.y0)+placement->offset.y*scale*(anchor&2 ? -1 : 1);
    } else {
        x=(anchor==7 ? frame.x0 : anchor==8 ? frame.x1 : (frame.x0+frame.x1)*0.5f);
        y=(anchor==5 ? frame.y0 : anchor==6 ? frame.y1 : (frame.y0+frame.y1)*0.5f);
        x+=placement->offset.x*scale*(anchor==8 ? -1.0f : 1.0f);
        y+=placement->offset.y*scale*(anchor==6 ? -1.0f : 1.0f);
    }
    x-=viewport->x0;y-=viewport->y0;
    if (bitmap) {
        if (anchor<4) {
            x+=(bitmap->registration_point.x-(anchor&1 ? bitmap->width : 0))*scale;
            y+=(bitmap->registration_point.y-(anchor&2 ? bitmap->height : 0))*scale;
        } else {
            x+=(bitmap->registration_point.x-(anchor==8 ? bitmap->width : anchor<=6 ? bitmap->width*0.5f : 0))*scale;
            y+=(bitmap->registration_point.y-(anchor==6 ? bitmap->height : anchor>=7 ? bitmap->height*0.5f : 0))*scale;
        }
    }
    point->x=(short)x;point->y=(short)y;
    return TRUE;
}

boolean mcc_hud_anchor_bounds(short anchor, real width, real height, real_rectangle2d *bounds)
{
    if (!mcc_hud_edge(anchor)) return FALSE;
    bounds->x0=anchor==8 ? -width : anchor<=6 ? -width*0.5f : 0;
    bounds->y0=anchor==6 ? -height : anchor>=7 ? -height*0.5f : 0;
    bounds->x1=bounds->x0+width;bounds->y1=bounds->y0+height;
    return TRUE;
}

boolean mcc_hud_anchor_number(short anchor, real width, real origin, short *cursor)
{
    if (!mcc_hud_edge(anchor)) return FALSE;
    *cursor=(short)(origin+(anchor<=6 ? width*0.5f : anchor==7 ? width : 0));
    return TRUE;
}

/* Warthog Rally authors centered, non-wrapping titles in a 160-unit box,
 * including trophy messages wider than that box. Keep the authored anchor
 * but give these lines room to reach the screen edge. Wrapping titles keep
 * their authored layout (text flag bit 0); only temporary draw bounds change. */
void mcc_hud_title_bounds(rectangle2d *bounds, short justification, unsigned long flags)
{
    long width, margin;
    if (!mcc_cache_tags_loaded() || (flags&1)) return;
    width=MIN(halo_screen_width(),SHORT_MAX);
    if (bounds->x0<0 || bounds->x1>width || bounds->x0>=bounds->x1) return;
    switch (justification) {
    case 0: bounds->x1=(short)width; break;
    case 1: bounds->x0=0; break;
    case 2:
        margin=MIN(bounds->x0,width-bounds->x1);
        bounds->x0-=(short)margin;
        bounds->x1+=(short)margin;
        break;
    }
}

/* An MCC title's text as MCC lays it out: a line break that follows
 * another, with nothing between them, starts no new line. Workshop
 * campaigns break their titles' lines with "\r\n\r\n" (Lumoria, Crash
 * Site, Combat Revolved), and make a blank line with a space between two
 * breaks; read as one line each, their text ran past its box and the
 * bottom of the screen. Each run of breaks ('\r', '\n' or "|n") is one
 * '\r' here. Any other map's text is given back as it is. */
wchar_t const *mcc_hud_title_text(wchar_t const *text)
{
    static wchar_t collapsed[4096];
    long in, out = 0;
    boolean breaking = FALSE;
    if (!mcc_cache_tags_loaded() || !text) return text;
    for (in = 0; text[in]; in++) {
        boolean line_break = text[in] == L'\r' || text[in] == L'\n' || (text[in] == L'|' && text[in + 1] == L'n');
        if (out >= (long)NUMBEROF(collapsed) - 1) return text;
        if (line_break) {
            if (text[in] == L'|') in++;
            if (!breaking) collapsed[out++] = L'\r';
            breaking = TRUE;
            continue;
        }
        breaking = FALSE;
        collapsed[out++] = text[in];
    }
    collapsed[out] = 0;
    return collapsed;
}
/* An MCC title whose last line would fall past the bottom of the 480-line
 * interface is moved up until it fits (never above the top): Crash Site
 * places its opening text lower than the screen holds, and its last lines
 * were cut off. Titles that fit stay where their map puts them. text is
 * the title's as drawn (mcc_hud_title_text); the title's draw mode set
 * first, as draw_string measures with it. Matching MCC's own placement is
 * still open (#1309). */
void mcc_hud_title_fit(rectangle2d *bounds, wchar_t const *text)
{
    rectangle2d layout, text_bounds, cursor_bounds;
    long overflow;
    if (!mcc_cache_tags_loaded() || !bounds || !text) return;
    layout = *bounds;
    layout.y1 = SHORT_MAX;
    draw_unicode_string_compute_bounds(&layout, text, &text_bounds, &cursor_bounds);
    overflow = (long)text_bounds.y1 - 480;
    if (overflow <= 0) return;
    if (overflow > bounds->y0) overflow = bounds->y0;
    if (overflow <= 0) return;
    bounds->y0 = (short)(bounds->y0 - overflow);
    bounds->y1 = (short)(bounds->y1 - overflow);
}
#endif /* HALO_MCC */
