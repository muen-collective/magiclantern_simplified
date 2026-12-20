/*
 * Video OS LiveView HUD.
 *
 * This is a small native ML overlay, not an LVGL page and not a menu.  It
 * replaces only the ML bottom info bar while Movie LiveView is active.  The
 * four large cards use the existing lvinfo item update callbacks, so their
 * values come from the same camera state as the normal ML HUD.
 */

#include "dryos.h"
#include "bmp.h"
#include "lens.h"
#include "lvinfo.h"
#include "menu.h"
#include "gui-common.h"
#include "videoos_hud.h"

#ifdef FEATURE_VIDEOOS_HUD

#define VO_FIELD_COUNT 4
#define VO_CARD_SIDE 12
#define VO_CARD_GAP 6
#define VO_CARD_W 170
#define VO_CARD_H 76

#define VO_POP_X 140
#define VO_POP_Y 118
#define VO_POP_W 440
#define VO_POP_H 236
#define VO_POP_BTN_Y (VO_POP_Y + 130)
#define VO_POP_BTN_W 188
#define VO_POP_BTN_H 82

enum vo_field
{
    VO_SHUTTER = 0,
    VO_APERTURE,
    VO_ISO,
    VO_WHITE_BALANCE,
};

static const struct
{
    const char *label;
    lvinfo_update_func update;
}
vo_fields[VO_FIELD_COUNT] =
{
    { "SHUTTER",      tv_update  },
    { "APERTURE",     av_update  },
    { "ISO",          iso_update },
    { "WHITE BALANCE", wb_update },
};

static int vo_editor = -1;
static int vo_cards_drawn;
static int vo_editor_drawn;
static int vo_touch_consumed;

static int vo_active(void)
{
    return lv && is_movie_mode() && !gui_menu_shown();
}

static void vo_card_rect(int index, int *x, int *y, int *w, int *h)
{
    *x = VO_CARD_SIDE + index * (VO_CARD_W + VO_CARD_GAP);
    *y = get_ml_bottombar_pos() + 32 - VO_CARD_H - 8;
    *w = VO_CARD_W;
    *h = VO_CARD_H;
}

static void vo_get_value(int index, const char **value, int *color)
{
    struct lvinfo_item item = { 0 };
    item.color_fg = COLOR_WHITE;
    item.color_bg = COLOR_BLACK;
    vo_fields[index].update(&item, 0);
    *value = item.value ? item.value : "";
    *color = item.color_fg ? (unsigned char)item.color_fg : COLOR_WHITE;
}

static void vo_draw_card(int index)
{
    int x, y, w, h;
    vo_card_rect(index, &x, &y, &w, &h);

    int active = (vo_editor == index);
    int border = active ? COLOR_LIGHT_BLUE : COLOR_GRAY(30);

    /* Leave the outer corners transparent so the live image shows through
     * around the chamfered card. */
    bmp_fill(COLOR_BLACK, x + 2, y + 2, w - 4, h - 4);
    bmp_draw_rect_chamfer(border, x, y, w, h, 4, active);

    uint32_t label_font = FONT(FONT_SMALL, COLOR_GRAY(68), COLOR_BLACK);
    bmp_printf(label_font, x + 12, y + 10, "%s", vo_fields[index].label);

    const char *value;
    int color;
    vo_get_value(index, &value, &color);
    uint32_t value_font = FONT(FONT_MED_LARGE, color, COLOR_BLACK);
    bmp_printf(value_font, x + 12, y + 33, "%s", value);
}

static void vo_popup_button_rect(int which, int *x, int *y, int *w, int *h)
{
    *x = VO_POP_X + 24 + which * (VO_POP_BTN_W + 16);
    *y = VO_POP_BTN_Y;
    *w = VO_POP_BTN_W;
    *h = VO_POP_BTN_H;
}

static void vo_draw_popup_button(int which)
{
    int x, y, w, h;
    vo_popup_button_rect(which, &x, &y, &w, &h);
    bmp_fill(COLOR_BLUE, x, y, w, h);
    bmp_draw_rect_chamfer(COLOR_LIGHT_BLUE, x, y, w, h, 4, 1);

    const char *glyph = which ? "+" : "-";
    uint32_t font = FONT(FONT_LARGE, COLOR_WHITE, COLOR_BLUE);
    int tw = bmp_string_width(font, glyph);
    int th = fontspec_font(font)->height;
    bmp_printf(font, x + (w - tw) / 2, y + (h - th) / 2, "%s", glyph);
}

static void vo_draw_popup(void)
{
    if (vo_editor < 0)
        return;

    bmp_fill(COLOR_BLACK, VO_POP_X, VO_POP_Y, VO_POP_W, VO_POP_H);
    bmp_draw_rect_chamfer(COLOR_LIGHT_BLUE, VO_POP_X, VO_POP_Y, VO_POP_W, VO_POP_H, 5, 1);

    uint32_t title_font = FONT(FONT_SMALL, COLOR_GRAY(68), COLOR_BLACK);
    int tw = bmp_string_width(title_font, vo_fields[vo_editor].label);
    bmp_printf(title_font, VO_POP_X + (VO_POP_W - tw) / 2, VO_POP_Y + 20,
               "%s", vo_fields[vo_editor].label);

    const char *value;
    int color;
    vo_get_value(vo_editor, &value, &color);
    uint32_t value_font = FONT(FONT_LARGE, color, COLOR_BLACK);
    int vw = bmp_string_width(value_font, value);
    bmp_printf(value_font, VO_POP_X + (VO_POP_W - vw) / 2, VO_POP_Y + 58,
               "%s", value);

    vo_draw_popup_button(0);
    vo_draw_popup_button(1);
}

static int vo_card_at(int x, int y)
{
    for (int i = 0; i < VO_FIELD_COUNT; i++)
    {
        int rx, ry, rw, rh;
        vo_card_rect(i, &rx, &ry, &rw, &rh);
        if (x >= rx && x < rx + rw && y >= ry && y < ry + rh)
            return i;
    }
    return -1;
}

static int vo_popup_button_at(int x, int y)
{
    for (int i = 0; i < 2; i++)
    {
        int rx, ry, rw, rh;
        vo_popup_button_rect(i, &rx, &ry, &rw, &rh);
        if (x >= rx && x < rx + rw && y >= ry && y < ry + rh)
            return i ? 1 : -1;
    }
    return 0;
}

static void vo_adjust(int field, int sign)
{
    switch (field)
    {
        case VO_SHUTTER:
            if (lens_info.raw_shutter)
                shutter_toggle((void *)-1, sign);
            break;
        case VO_APERTURE:
            if (lens_info.lens_exists && lens_info.raw_aperture)
                aperture_toggle((void *)-1, sign);
            break;
        case VO_ISO:
            iso_toggle((void *)-1, sign);
            break;
        case VO_WHITE_BALANCE:
            kelvin_toggle((void *)-1, sign);
            break;
    }
    lens_display_set_dirty();
}

/* Same conservative touch-coordinate extraction used by the EOS M slim GUI.
 * event->obj is a Canon-private pointer; only dereference plausible aligned
 * low-RAM pointers. */
static uint32_t vo_touch_word(void *obj, int index)
{
    uint32_t p = (uint32_t)obj;
    if (!p || (p & 0xF0000000))
        return index == 0 ? p : 0;
    return ((volatile uint32_t *)p)[index];
}

static uint32_t vo_touch_nested_word(uint32_t p, int index)
{
    if (p < 0x00900000 || p >= 0x00A00000 || (p & 3))
        return 0;
    return ((volatile uint32_t *)p)[index];
}

static int vo_touch_xy(struct event *event, int *x, int *y)
{
    uint32_t w1 = vo_touch_word(event->obj, 1);
    uint32_t packed = vo_touch_nested_word(w1, 1);
    *x = packed & 0xFFFF;
    *y = (packed >> 16) & 0xFFFF;
    return *x < 720 && *y < 480;
}

int videoos_hud_handle_event(struct event *event)
{
    if (!vo_active() || RECORDING)
    {
        vo_touch_consumed = 0;
        if (vo_editor >= 0)
            vo_editor = -1;
        return 1;
    }

    switch (event->param)
    {
        case BGMT_TOUCH_1_FINGER:
        {
            int x, y;
            vo_touch_consumed = 0;
            if (!vo_touch_xy(event, &x, &y))
                return 1;

            if (vo_editor >= 0)
            {
                vo_touch_consumed = 1;
                if (x < VO_POP_X || x >= VO_POP_X + VO_POP_W ||
                    y < VO_POP_Y || y >= VO_POP_Y + VO_POP_H)
                {
                    vo_editor = -1;
                    lens_display_set_dirty();
                }
                else
                {
                    int sign = vo_popup_button_at(x, y);
                    if (sign)
                        vo_adjust(vo_editor, sign);
                }
                return 0;
            }

            int field = vo_card_at(x, y);
            if (field >= 0)
            {
                vo_touch_consumed = 1;
                vo_editor = field;
                lens_display_set_dirty();
                return 0;
            }
            return 1;
        }

        case BGMT_UNTOUCH_1_FINGER:
            if (vo_touch_consumed)
            {
                vo_touch_consumed = 0;
                return 0;
            }
            return 1;

        default:
            return 1;
    }
}

int videoos_hud_redraw(void)
{
    if (!vo_active())
    {
        if (vo_cards_drawn)
        {
            for (int i = 0; i < VO_FIELD_COUNT; i++)
            {
                int x, y, w, h;
                vo_card_rect(i, &x, &y, &w, &h);
                bmp_fill(COLOR_EMPTY, x, y, w, h);
            }
            vo_cards_drawn = 0;
        }
        if (vo_editor_drawn)
        {
            bmp_fill(COLOR_EMPTY, VO_POP_X, VO_POP_Y, VO_POP_W, VO_POP_H);
            vo_editor_drawn = 0;
        }
        vo_editor = -1;
        vo_touch_consumed = 0;
        return 0;
    }

    if (RECORDING)
        vo_editor = -1;

    /* The editor is cleared every frame and repainted last.  This also erases
     * the old popup on the frame after it closes. */
    if (vo_editor_drawn || vo_editor >= 0)
    {
        bmp_fill(COLOR_EMPTY, VO_POP_X, VO_POP_Y, VO_POP_W, VO_POP_H);
        vo_editor_drawn = 0;
    }

    for (int i = 0; i < VO_FIELD_COUNT; i++)
        vo_draw_card(i);
    vo_cards_drawn = 1;

    if (vo_editor >= 0)
    {
        vo_draw_popup();
        vo_editor_drawn = 1;
    }
    return 1;
}

#else

int videoos_hud_redraw(void) { return 0; }
int videoos_hud_handle_event(struct event *event) { (void)event; return 1; }

#endif
