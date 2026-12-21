/*
 * Canon-style video-only menu, first LVGL camera preview.
 *
 * This is the VIDEO MENU prototype drawn with LVGL: icon tabs, numbered
 * pages, two-column rows, an inline choice list, the outside-border green
 * cursor and the bottom help bar.
 *
 * RAW capture and the Screen tab's live overlays/scopes are wired through
 * ML's menu API.  The remaining rows still carry the React prototype's
 * presentation state; the stock ML menus remain the fallback for real
 * settings that have not been wired here yet.
 */
#include <dryos.h>
#include <menu.h>
#include <property.h>
#ifdef MODULE
#include <module.h>
#endif
#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "lvgl_port.h"
#include "lvgl_font.h"
#include "canon_menu.h"
#include "canon_menu_data.h"
#include "canon_i18n.h"

/* fps-engio.c: base camera shutter and the timer-tick-to-time conversion. */
extern int get_current_shutter_reciprocal_x1000(void);
extern int get_shutter_speed_us_from_timer(int timer);
extern int shutter_finetune_get_adjusted_timer(void);
extern int __recording;
extern int __recording_custom;

/* Core config API: the Video OS SD rows control the real sd_clock module. */
extern int get_config_var(const char *name);
extern int set_config_var(const char *name, int new_value);
extern void config_save(void);

LV_FONT_DECLARE(ml_font_sans_14)
LV_FONT_DECLARE(ml_font_sans_16)
LV_FONT_DECLARE(ml_font_sans_18)
LV_FONT_DECLARE(ml_font_sans_20)
LV_FONT_DECLARE(ml_font_sans_22)
LV_FONT_DECLARE(ml_font_sans_24)
LV_FONT_DECLARE(ml_font_sans_28)

#define C_SCREEN      0x0c0d0e
#define C_TOPBAR      0x121212
#define C_PAGEBAR     0x101112
#define C_ROW         0x0f1112
#define C_ROW_ACTIVE  0x111416
#define C_TEXT        0xe6e6e6
#define C_TEXT_ACTIVE 0xf0f0f0
#define C_DIM         0x8a8a8a
#define C_FAINT       0x666666
#define C_BORDER      0x333638
#define C_LINE        0x292b2d
#define C_ORANGE      0xe76d00
#define C_ORANGE_LIGHT 0xff9d4f
#define C_GREEN       0x01ad01
#define C_PANEL       0x121416
#define C_OPTION      0x131517
#define C_OPTION_ON   0x24272a
#define C_TRACK_OFF   0x222426
#define C_SWITCH_OFF  0x3b3f42

/* FontAwesome angle-right (LV_SYMBOL_RIGHT, U+F054), a plain right chevron. */
#define CHEVRON_RIGHT "\xEF\x81\x94"

#define CANON_TAB_SLOTS      7
#define CANON_PAGE_SLOTS     5
#define CANON_ROW_SLOTS      7
#define CANON_OPTION_SLOTS   6
#define CANON_MAX_Y           1222

/* Camera-test scale: 28px primary text (was 20), 48px rows (was 37).
 * Seven rows fit; longer pages scroll to keep the focused row visible. */
#define TOPBAR_H     52
#define PAGEBAR_Y    52
#define PAGEBAR_H    44
#define ROW_X        0
#define ROW_Y        96
#define ROW_W        720
#define ROW_H        48
#define ROW_LABEL_X  28
#define ROW_LABEL_W  288
#define ROW_VALUE_X  322
#define ROW_VALUE_W  330
#define ROW_ICON_X   680
#define BOTTOM_Y     432
#define ACCORDION_X  298
#define ACCORDION_W  422
#define OPTION_X     (ACCORDION_X + 2)
#define OPTION_W     (720 - OPTION_X - 2)
#define OPTION_H     46
#define OPTION_Y     (ROW_Y + ROW_H + 2)

static const char *const tab_icon[CANON_TAB_SLOTS] =
{
    "\xEF\x80\xBD",  /* FontAwesome video-camera */
    "CP",
    "\xEF\x80\x88",  /* film */
    "\xEF\x80\xA8",  /* volume-up */
    "\xEF\x89\xAC",  /* tv: Screen */
    "\xEF\x9F\x82",  /* sd-card */
    "\xEF\x80\x85",  /* star */
};

static const char *values[CANON_VALUE_COUNT];
static char resbuf[48];
static char shutterbuf[24];
static int shutter_fine_offset;

struct canon_ui
{
    int built;
    int tab;
    int page;
    int focus;                  /* canonical row index */
    int open;                   /* canonical row index, -1 when closed */
    int option_cursor;
    int option_scroll;
    int row_scroll;
    int guide_preview;
    int tab_row;                /* 0: top icon tabs active; 1: numbered pages active */
    int content_active;         /* 0: tab navigation only, no item focus ring yet */
    char note[256];
    int note_warning;

    lv_obj_t *root;
    lv_obj_t *tab_box[CANON_TAB_SLOTS];
    lv_obj_t *tab_text[CANON_TAB_SLOTS];
    lv_obj_t *page_text[CANON_PAGE_SLOTS];
    lv_obj_t *page_line[CANON_PAGE_SLOTS];
    lv_obj_t *title;
    lv_obj_t *close_glyph;

    lv_obj_t *row_box[CANON_ROW_SLOTS];
    lv_obj_t *row_label[CANON_ROW_SLOTS];
    lv_obj_t *row_value[CANON_ROW_SLOTS];
    lv_obj_t *row_meta[CANON_ROW_SLOTS];
    lv_obj_t *row_chevron[CANON_ROW_SLOTS];
    lv_obj_t *row_line[CANON_ROW_SLOTS];
    lv_obj_t *row_track[CANON_ROW_SLOTS];
    lv_obj_t *row_knob[CANON_ROW_SLOTS];

    lv_obj_t *panel;
    lv_obj_t *option_box[CANON_OPTION_SLOTS];
    lv_obj_t *option_label[CANON_OPTION_SLOTS];
    lv_obj_t *option_detail[CANON_OPTION_SLOTS];
    lv_obj_t *option_line[CANON_OPTION_SLOTS];
    lv_obj_t *marker;

    lv_obj_t *hint;
    lv_obj_t *output;

    /* View-only guide preview (not recorded; a static layout test, not a
     * replacement for Canon's live image). */
    lv_obj_t *preview;
    lv_obj_t *g43, *g169, *g239;
    lv_obj_t *g43_label, *g169_label, *g239_label;
};

static struct canon_ui v;
static int home_active = 0;

static lv_color_t canon_colour(uint32_t rgb)
{
    return lv_color_hex(lvgl_port_colour_hex(rgb));
}

static void set_hidden(lv_obj_t *obj, int hidden)
{
    lv_obj_set_hidden(obj, hidden ? 1 : 0);
}

static void set_text(lv_obj_t *label, const char *text)
{
    const char *old = lv_label_get_text(label);
    if (old == NULL || strcmp(old, text) != 0)
        lv_label_set_text(label, text);
}

static void set_text_colour(lv_obj_t *obj, uint32_t rgb)
{
    lv_obj_set_style_text_color(obj, canon_colour(rgb), LV_PART_MAIN);
}

static void set_bg(lv_obj_t *obj, uint32_t rgb)
{
    lv_obj_set_style_bg_color(obj, canon_colour(rgb), LV_PART_MAIN);
}

static lv_obj_t *make_box(lv_obj_t *parent, uint32_t rgb, int x, int y, int w, int h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(obj, canon_colour(rgb), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 0, LV_PART_MAIN);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static lv_obj_t *make_guide_box(lv_obj_t *parent, uint32_t rgb, int x, int y, int w, int h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, canon_colour(rgb), LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 0, LV_PART_MAIN);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, uint32_t rgb,
                            const char *text, int x, int y, int w)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    set_text_colour(label, rgb);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(label, text ? text : "");
    lv_obj_set_pos(label, x, y);
    if (w > 0) lv_obj_set_width(label, w);
    lv_obj_set_style_max_height(label, lv_font_get_line_height(font) + 1, LV_PART_MAIN);
    return label;
}

static int find_value_id(const char *id)
{
    /* Resolution is no longer a visible choice row — its dimensions now
     * live in gray beside Aspect ratio — but the computed value is still
     * stored so the aspect readout can refresh. */
    if (strcmp(id, "resolution") == 0)
        return 21;
    for (int i = 0; i < CANON_ROW_COUNT; i++)
        if (strcmp(canon_rows[i].id, id) == 0)
            return canon_rows[i].value_id;
    return -1;
}

/* Snapshot of PROP_VIDEO_MODE supplied by the module property handler.
 * prop_get_value() is not exported to modules on the 70D. */
static unsigned char movie_mode_cache[32];
static unsigned movie_mode_cache_len;

void canon_menu_video_mode_update(const void *buf, unsigned len)
{
    if (buf && len > 0 && len <= sizeof(movie_mode_cache))
    {
        memcpy(movie_mode_cache, buf, len);
        movie_mode_cache_len = len;
    }
}

#ifdef MODULE
PROP_HANDLER(PROP_VIDEO_MODE)
{
    canon_menu_video_mode_update(buf, len);
}
#endif

/* Canon's movie-mode property: buf[2] is fps on DIGIC V.  Change only that
 * byte, preserving crop/resolution/GOP etc.  This is the same property the
 * camera's own Movie menu writes.  Do not touch it during any recording. */
static int set_movie_fps(int fps)
{
    if (fps != 24 && fps != 30) return 0;
    if (__recording || __recording_custom) return 0;
    if (movie_mode_cache_len < 3) return 0;

    unsigned char buf[32];
    size_t len = movie_mode_cache_len;
    memcpy(buf, movie_mode_cache, len);
    buf[2] = (unsigned char)fps;
    if (!prop_request_change_wait(PROP_VIDEO_MODE, buf, len, 1000)) return 0;
    memcpy(movie_mode_cache, buf, len);
    return 1;
}

static void sync_fps_value_from_camera(void)
{
    int fid = find_value_id("fps");
    if (fid < 0) return;
    if (video_mode_fps == 24) values[fid] = "24p";
    else if (video_mode_fps == 25) values[fid] = "25p";
    else if (video_mode_fps == 30) values[fid] = "30p";
}

static int parse_int_prefix(const char *s)
{
    while (*s == ' ') s++;
    int n = 0;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    return n;
}

static int parse_signed_int(const char *s)
{
    while (*s == ' ') s++;
    int sign = 1;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') s++;
    return sign * parse_int_prefix(s);
}

static int parse_hundredths(const char *s)
{
    int whole = 0, frac = 0, nd = 0;
    while (*s >= '0' && *s <= '9') whole = whole * 10 + (*s++ - '0');
    if (*s == '.')
    {
        s++;
        while (*s >= '0' && *s <= '9' && nd < 2)
        {
            frac = frac * 10 + (*s++ - '0');
            nd++;
        }
        while (nd++ < 2) frac *= 10;
    }
    return whole * 100 + frac;
}

/* Displayed frame = raw width × derived height.  Follow mlv_lite's
 * calc_res_y: floor(w*d/n)+1, clamp to the live vertical max, then align the
 * height for the format (lossless: even; uncompressed: 14→multiple8,
 *12→multiple4,10→even).  The simple path is14-bit lossless open gate3:2. */
static void refresh_resolution_text(void)
{
    int rid = find_value_id("resolution");
    int aid = find_value_id("aspect");
    int qid = find_value_id("dataFormat");
    if (rid < 0 || aid < 0) return;
    int width = parse_int_prefix(values[rid]);
    const char *ratio = values[aid];
    const char *colon = NULL;
    for (const char *p = ratio; *p; p++) if (*p == ':') { colon = p; break; }
    int n = colon ? parse_hundredths(ratio) : 0;
    int d = colon ? parse_hundredths(colon + 1) : 0;
    if (width <= 0 || n <= 0 || d <= 0) return;

    int height = (width * d) / n + 1;
    if (height > CANON_MAX_Y) height = CANON_MAX_Y;

    const char *format = qid >= 0 ? values[qid] : "14-bit lossless";
    if (strstr(format, "lossless"))
    {
        height &= ~1;
    }
    else
    {
        int bpp = parse_int_prefix(format);
        if (bpp <= 0) bpp = 14;
        int remainder = ((width * bpp) / 8) % 8;
        if (remainder == 0) height &= ~1;
        else if (remainder == 4) height &= ~3;
        else height &= ~7;
    }
    snprintf(resbuf, sizeof(resbuf), "%d \xC3\x97 %d", width, height);
    values[rid] = resbuf;
}

/* Apply a real mlv_lite value through ML's supported menu-script API.  The
 * submenu created by menu_add_internal("RAW video", ...) is looked up by
 * that name.  Returns 1 on success; INT_MIN if the menu was not found. */
static int real_raw_set(const char *entry, int value)
{
    return menu_set_value_from_script("RAW video", entry, value);
}

/* One-time base profile required for a sensible open-gate screen on70D:
 * aspect3:2 (index12 in the 18-choice aspect list),14-bit lossless
 * (index3), and Preview=Real-time (actual ML order: Auto0, Real-time1). */
static int apply_real_open_gate_defaults(void)
{
    int ok = 1;
    if (real_raw_set("Aspect ratio", 12) != 1) ok = 0;
    if (real_raw_set("Data format", 3) != 1) ok = 0;
    if (real_raw_set("Preview", 1) != 1) ok = 0;
    return ok;
}

/* -------------------------------------------------------------------------
 * Screen > Overlays / Scopes are real 70D ML settings.
 *
 * The stock 70D build proved these feature callbacks work; the previous
 * Canon-screen version updated only its local mock state.  Keep that mock
 * state as the row's display string, but mirror every change into ML and
 * seed it from ML when the menu is built.  Menu/submenu names and numeric
 * values below come from src/zebra.c, src/histogram.c and
 * src/vectorscope.c.
 * ---------------------------------------------------------------------- */

static char zebra_over_text[16];
static char zebra_under_text[16];
static char focus_peak_thr_text[16];

static const char *const crop_bitmap_names[] =
    { "Academy", "Cinemascope", "Square", "Vertical", "Widescreen" };
static const char *const crop_bitmap_files[] =
    { "Academy.bmp", "Cinemascope.bmp", "Square.bmp", "Vertical.bmp", "Widescreen.bmp" };
static const char *const crop_bitmap_ratios[] = { "1.37:1", "2.39:1", "1:1", "9:16", "16:9" };

static int crop_bitmap_index(const char *name)
{
    for (int i = 0; i < 5; i++)
        if (strcmp(name, crop_bitmap_names[i]) == 0) return i;
    return -1;
}

static void overlay_set_value(const char *id, const char *text)
{
    int vid = find_value_id(id);
    if (vid >= 0) values[vid] = text;
}

static int overlay_toggle_write(const char *id, int on)
{
    const char *menu = "Overlay";
    const char *entry = NULL;
    int value = on ? 1 : 0;

    if (strcmp(id, "zebras") == 0) entry = "Zebras";
    else if (strcmp(id, "focusPeak") == 0) entry = "Focus Peak";
    else if (strcmp(id, "magicZoom") == 0) entry = "Magic Zoom";
    else if (strcmp(id, "ghostImage") == 0) entry = "Ghost image";
    else if (strcmp(id, "levelIndicator") == 0) entry = "Level Indicator";
    else if (strcmp(id, "falseColor") == 0) entry = "False color";
    else if (strcmp(id, "histogram") == 0) entry = "Histogram";
    else if (strcmp(id, "waveform") == 0) entry = "Waveform";
    else if (strcmp(id, "vectorscope") == 0) entry = "Vectorscope";
    else if (strcmp(id, "spotmeter") == 0) entry = "Spotmeter";
    else if (strcmp(id, "cropMarks") == 0) entry = "Cropmarks";
    else if (strcmp(id, "cropPlay") == 0)
    {
        menu = "Cropmarks";
        entry = "Show in PLAY mode";
    }
    else if (strcmp(id, "cropPhoto") == 0)
    {
        /* Stock choices are {"ON","OFF"}; value 0 shows cropmarks in photo. */
        menu = "Cropmarks";
        entry = "Show in photo mode";
        value = on ? 0 : 1;
    }
    else return -1;

    return menu_set_value_from_script(menu, entry, value) == 1 ? 1 : 0;
}

/* Returns 1 when written, 0 when the row is ours but the write failed,
 * and -1 when the row is not one of the Screen choices below. */
static int overlay_choice_write(const char *id, const char *label, int option_index)
{
    const char *menu = "Overlay";
    const char *entry = NULL;
    int value = option_index;

    if (strcmp(id, "cropBitmap") == 0)
    {
        /* Bitmap is a select/cycle entry. Set it by its displayed BMP name. */
        if (option_index < 0 || option_index >= 5) return 0;
        return menu_set_str_value_from_script("Cropmarks", "Bitmap",
                                              (char *)crop_bitmap_files[option_index], -1) == 1 ? 1 : 0;
    }
    if (strcmp(id, "recNotify") == 0)
    {
        /* Suppress ML's large red standby crossout with OFF; REC/STBY gives
         * only the small stock movie-mode text indicator. */
        if (strcmp(label, "OFF") == 0) value = 0;
        else if (strcmp(label, "Red Crossout") == 0) value = 1;
        else if (strcmp(label, "REC/STBY") == 0) value = 2;
        else return 0;
        return menu_set_value_from_script("Movie", "REC/STBY notify", value) == 1 ? 1 : 0;
    }

    if (strcmp(id, "globalDraw") == 0)
    {
        entry = "Global Draw";
        if (strcmp(label, "OFF") == 0) value = 0;
        else if (strcmp(label, "LiveView") == 0) value = 1;
        else if (strcmp(label, "QuickReview") == 0) value = 2;
        else if (strcmp(label, "ON, all modes") == 0) value = 3;
        else return 0;
    }
    else if (strcmp(id, "zebraOver") == 0)
    {
        menu = "Zebras";
        entry = "Overexposure";
        value = parse_int_prefix(label);
        if (value < 70 || value > 100) return 0;
    }
    else if (strcmp(id, "zebraUnder") == 0)
    {
        menu = "Zebras";
        entry = "Underexposure";
        value = strcmp(label, "OFF") == 0 ? 0 : parse_int_prefix(label);
        if (value < 0 || value > 20) return 0;
    }
    else if (strcmp(id, "zebraColorSpace") == 0)
    {
        menu = "Zebras";
        entry = "Color Space";
        if (strcmp(label, "Luma") == 0) value = 0;
        else if (strcmp(label, "RGB") == 0) value = 1;
        else if (strcmp(label, "Luma Fast") == 0) value = 2;
        else return 0;
    }
    else if (strcmp(id, "zebraWhenRecording") == 0)
    {
        menu = "Zebras";
        entry = "When recording";
        if (strcmp(label, "Hide") == 0) value = 0;
        else if (strcmp(label, "Show") == 0) value = 1;
        else return 0;
    }
    else if (strcmp(id, "focusPeakThreshold") == 0)
    {
        menu = "Focus Peak";
        entry = "Threshold";
        if (strcmp(label, "0.5%") == 0) value = 5;
        else if (strcmp(label, "1.0%") == 0) value = 10;
        else if (strcmp(label, "2.0%") == 0) value = 20;
        else if (strcmp(label, "3.0%") == 0) value = 30;
        else if (strcmp(label, "5.0%") == 0) value = 50;
        else return 0;
    }
    else if (strcmp(id, "histogramType") == 0)
    {
        menu = "Histogram";
        entry = "Histogram type";
        if (option_index < 0 || option_index > 3) return 0;
    }
    else if (strcmp(id, "waveformSize") == 0)
    {
        menu = "Waveform";
        entry = "Waveform Size";
        if (option_index < 0 || option_index > 2) return 0;
    }
    else
    {
        return -1;
    }

    return menu_set_value_from_script(menu, entry, value) == 1 ? 1 : 0;
}

/* Seed our rows from the live ML values so the menu reports the saved
 * configuration rather than the prototype defaults. */
static void sync_overlay_values_from_camera(void)
{
    static const char *const global_draw_text[] =
        { "OFF", "LiveView", "QuickReview", "ON, all modes" };
    static const char *const zebra_colorspace_text[] = { "Luma", "RGB", "Luma Fast" };
    static const char *const histogram_type_text[] =
        { "YUV-based, Luma", "YUV-based, RGB", "RAW-based (RGB)", "RAW HistoBar (MAX)" };
    static const char *const waveform_size_text[] = { "Small", "Large", "FullScreen" };
    int n;

    n = menu_get_value_from_script("Overlay", "Global Draw");
    if (n >= 0 && n <= 3) overlay_set_value("globalDraw", global_draw_text[n]);

    n = menu_get_value_from_script("Overlay", "Zebras");
    if (n == 0 || n == 1) overlay_set_value("zebras", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Zebras", "Overexposure");
    if (n >= 0)
    {
        if (n == 0 || n > 100)
            snprintf(zebra_over_text, sizeof(zebra_over_text), "%s", "Disabled");
        else
            snprintf(zebra_over_text, sizeof(zebra_over_text), "%d%%", n);
        overlay_set_value("zebraOver", zebra_over_text);
    }
    n = menu_get_value_from_script("Zebras", "Underexposure");
    if (n >= 0)
    {
        if (n == 0)
            snprintf(zebra_under_text, sizeof(zebra_under_text), "%s", "OFF");
        else
            snprintf(zebra_under_text, sizeof(zebra_under_text), "%d%%", n);
        overlay_set_value("zebraUnder", zebra_under_text);
    }
    n = menu_get_value_from_script("Zebras", "Color Space");
    if (n >= 0 && n <= 2) overlay_set_value("zebraColorSpace", zebra_colorspace_text[n]);
    n = menu_get_value_from_script("Zebras", "When recording");
    if (n == 0 || n == 1) overlay_set_value("zebraWhenRecording", n ? "Show" : "Hide");

    n = menu_get_value_from_script("Overlay", "Focus Peak");
    if (n == 0 || n == 1) overlay_set_value("focusPeak", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Focus Peak", "Threshold");
    if (n >= 0 && n <= 50)
    {
        snprintf(focus_peak_thr_text, sizeof(focus_peak_thr_text), "%d.%d%%", n / 10, n % 10);
        overlay_set_value("focusPeakThreshold", focus_peak_thr_text);
    }
    n = menu_get_value_from_script("Overlay", "Magic Zoom");
    if (n == 0 || n == 1) overlay_set_value("magicZoom", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Overlay", "Ghost image");
    if (n == 0 || n == 1) overlay_set_value("ghostImage", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Overlay", "Level Indicator");
    if (n == 0 || n == 1) overlay_set_value("levelIndicator", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Overlay", "False color");
    if (n == 0 || n == 1) overlay_set_value("falseColor", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Overlay", "Histogram");
    if (n == 0 || n == 1) overlay_set_value("histogram", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Histogram", "Histogram type");
    if (n >= 0 && n <= 3) overlay_set_value("histogramType", histogram_type_text[n]);
    n = menu_get_value_from_script("Overlay", "Waveform");
    if (n == 0 || n == 1) overlay_set_value("waveform", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Waveform", "Waveform Size");
    if (n >= 0 && n <= 2) overlay_set_value("waveformSize", waveform_size_text[n]);
    n = menu_get_value_from_script("Overlay", "Vectorscope");
    if (n == 0 || n == 1) overlay_set_value("vectorscope", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Overlay", "Spotmeter");
    if (n == 0 || n == 1) overlay_set_value("spotmeter", n ? "ON" : "OFF");

    n = menu_get_value_from_script("Overlay", "Cropmarks");
    if (n == 0 || n == 1) overlay_set_value("cropMarks", n ? "ON" : "OFF");
    n = menu_get_value_from_script("Cropmarks", "Bitmap");
    if (n >= 0 && n < 5) overlay_set_value("cropBitmap", crop_bitmap_names[n]);
    n = menu_get_value_from_script("Cropmarks", "Show in photo mode");
    if (n == 0 || n == 1) overlay_set_value("cropPhoto", n == 0 ? "ON" : "OFF");
    n = menu_get_value_from_script("Cropmarks", "Show in PLAY mode");
    if (n == 0 || n == 1) overlay_set_value("cropPlay", n ? "ON" : "OFF");

    static const char *const rec_notify_text[] = { "OFF", "Red Crossout", "REC/STBY" };
    n = menu_get_value_from_script("Movie", "REC/STBY notify");
    if (n >= 0 && n <= 2) overlay_set_value("recNotify", rec_notify_text[n]);

    n = menu_get_value_from_script("Image Fine-tuning", "Shutter fine-tuning");
    if (n >= -500 && n <= 500) shutter_fine_offset = n;

    static const char *const sd_frequency_text[] = { "OFF", "160MHz", "192MHz", "240MHz" };
    n = get_config_var("sd.sd_overclock");
    if (n >= 0 && n <= 3) overlay_set_value("sdFrequency", sd_frequency_text[n]);
    n = get_config_var("sd.sd_access_mode");
    if (n == 0 || n == 1) overlay_set_value("accessMode", n ? "SDR104" : "SDR50");
}

static int row_visible(int row_index)
{
    const canon_row_t *row = &canon_rows[row_index];
    if (row->show_if == 0xffff) return 1;
    return strcmp(values[row->show_if], "ON") == 0;
}

static int visible_row_count(const canon_page_t *page)
{
    int n = 0;
    for (int i = 0; i < page->row_count; i++)
        n += row_visible(page->row_start + i);
    return n;
}

static int nth_visible_row(const canon_page_t *page, int nth)
{
    for (int i = 0; i < page->row_count; i++)
    {
        int ri = page->row_start + i;
        if (!row_visible(ri)) continue;
        if (nth-- == 0) return ri;
    }
    return page->row_start;
}

static int next_visible_row(const canon_page_t *page, int from, int delta)
{
    int idx[CANON_ROW_COUNT];
    int n = 0;
    for (int i = 0; i < page->row_count; i++)
    {
        int ri = page->row_start + i;
        if (row_visible(ri)) idx[n++] = ri;
    }
    if (n == 0) return page->row_start;
    int at = 0;
    for (int i = 0; i < n; i++)
        if (idx[i] == from) { at = i; break; }
    at = (at + delta + n) % n;
    return idx[at];
}

static void ensure_focus_visible(const canon_page_t *page)
{
    int n = 0, index = 0;
    for (int i = 0; i < page->row_count; i++)
    {
        int ri = page->row_start + i;
        if (!row_visible(ri)) continue;
        if (ri == v.focus) index = n;
        n++;
    }
    if (n <= CANON_ROW_SLOTS) { v.row_scroll = 0; return; }
    if (index < v.row_scroll) v.row_scroll = index;
    if (index >= v.row_scroll + CANON_ROW_SLOTS) v.row_scroll = index - CANON_ROW_SLOTS + 1;
    int max_scroll = n - CANON_ROW_SLOTS;
    if (v.row_scroll < 0) v.row_scroll = 0;
    if (v.row_scroll > max_scroll) v.row_scroll = max_scroll;
}

static int option_applied(const canon_row_t *row, const canon_option_t *option)
{
    if (strcmp(row->id, "resolution") == 0)
        return parse_int_prefix(option->label) == parse_int_prefix(values[row->value_id]);
    return strcmp(option->label, values[row->value_id]) == 0;
}

static void set_option_cursor(int cursor)
{
    const canon_row_t *row = &canon_rows[v.open];
    int count = row->option_count;
    if (count <= 0) return;
    if (cursor < 0) cursor = 0;
    if (cursor >= count) cursor = count - 1;
    v.option_cursor = cursor;

    int n = CANON_OPTION_SLOTS;
    if (count < n) n = count;
    if (cursor < v.option_scroll) v.option_scroll = cursor;
    if (cursor >= v.option_scroll + n) v.option_scroll = cursor - n + 1;
    if (v.option_scroll < 0) v.option_scroll = 0;
    if (v.option_scroll > count - n) v.option_scroll = count - n;
    if (v.option_scroll < 0) v.option_scroll = 0;
}

static void open_selected_row(void)
{
    const canon_row_t *row = &canon_rows[v.focus];
    if (row->kind != CANON_KIND_CHOICE) return;
    int applied = 0;
    for (int i = 0; i < row->option_count; i++)
        if (option_applied(row, &canon_options[row->option_start + i]))
        {
            applied = i;
            break;
        }
    v.open = v.focus;
    v.option_cursor = applied;
    v.option_scroll = 0;
    v.note[0] = 0;
    v.note_warning = 0;
    set_option_cursor(applied);
}

static void close_options(void)
{
    v.open = -1;
    v.note[0] = 0;
    v.note_warning = 0;
}

static void apply_option(const canon_option_t *option)
{
    const canon_row_t *row = &canon_rows[v.open];
    if (option->locked)
    {
        snprintf(v.note, sizeof(v.note), canon_i18n("Not verified in this build - %s"),
                 canon_i18n(option->detail[0] ? option->detail : "requires crop_new"));
        v.note_warning = 1;
        return;
    }
    const char *previous_value = values[row->value_id];
    values[row->value_id] = option->label;
    int option_index = (int)(option - &canon_options[0]) - row->option_start;
    const char *apply_warning = NULL;
    char overlay_warning[128];
    if (strcmp(row->id, "aspect") == 0)
    {
        if (real_raw_set("Aspect ratio", option_index) != 1)
            apply_warning = "Could not apply Aspect ratio to the camera.";
    }
    else if (strcmp(row->id, "dataFormat") == 0)
    {
        if (real_raw_set("Data format", option_index) != 1)
            apply_warning = "Could not apply Data format to the camera.";
    }
    else if (strcmp(row->id, "preview") == 0)
    {
        int actual = strcmp(option->label, "Auto") == 0 ? 0 :
                     strcmp(option->label, "Real-time") == 0 ? 1 :
                     strcmp(option->label, "Framing") == 0 ? 2 : 3;
        if (real_raw_set("Preview", actual) != 1)
            apply_warning = "Could not apply Preview mode to the camera.";
    }
    else if (strcmp(row->id, "fps") == 0)
    {
        if (!set_movie_fps(parse_int_prefix(option->label)))
        {
            values[row->value_id] = previous_value;
            apply_warning = "Could not change Canon movie frame rate. Stop recording and try again.";
        }
    }
    else if (strcmp(row->id, "sdFrequency") == 0 || strcmp(row->id, "accessMode") == 0)
    {
        const char *key = strcmp(row->id, "sdFrequency") == 0
                        ? "sd.sd_overclock" : "sd.sd_access_mode";
        int value = option_index;
        if (get_config_var(key) == value)
        {
            close_options();
            v.focus = (int)(row - canon_rows);
            snprintf(v.note, sizeof(v.note),
                     "Already selected. A restart is required for an applied change.");
            return;
        }
        if (!set_config_var(key, value))
        {
            values[row->value_id] = previous_value;
            apply_warning = "Could not save the SD setting. Is sd_clock.mo enabled?";
        }
        else
        {
            config_save();
            close_options();
            v.focus = (int)(row - canon_rows);
            snprintf(v.note, sizeof(v.note),
                     "Saved %s. Restart the camera to apply it.", option->label);
            v.note_warning = 0;
            return;
        }
    }
    else
    {
        int overlay_result = overlay_choice_write(row->id, option->label, option_index);
        if (overlay_result == 0)
        {
            values[row->value_id] = previous_value;
            snprintf(overlay_warning, sizeof(overlay_warning),
                     "Could not apply %s to the camera.", row->label);
            apply_warning = overlay_warning;
        }
    }
    if (strcmp(row->id, "resolution") == 0 || strcmp(row->id, "aspect") == 0)
        refresh_resolution_text();
    if (strcmp(row->id, "language") == 0)
    {
        canon_i18n_set_language(option->label);
        close_options();
        v.focus = (int)(row - canon_rows);
        if (!canon_i18n_supported(option->label))
        {
            snprintf(v.note, sizeof(v.note), "%s",
                     "Translation not loaded for this language - showing English.");
            v.note_warning = 1;
        }
        return;
    }
    close_options();
    v.focus = (int)(row - canon_rows);
    if (apply_warning)
    {
        snprintf(v.note, sizeof(v.note), "%s", apply_warning);
        v.note_warning = 1;
    }
}

static int is_aspect_guide(const canon_row_t *row)
{
    return strcmp(row->id, "guide43") == 0 ||
           strcmp(row->id, "guide169") == 0 ||
           strcmp(row->id, "guide239") == 0;
}

static uint32_t guide_colour(const char *value)
{
    if (strcmp(value, "Red") == 0) return 0xff5147;
    if (strcmp(value, "Yellow") == 0) return 0xffd60a;
    if (strcmp(value, "Green") == 0) return 0x35d65a;
    if (strcmp(value, "Blue") == 0) return 0x42a5ff;
    return 0;
}

/*
 * The 70D has no exact 1/48 shutter at 24p (1/50 is the nearest Canon step).
 * Stock ML fine-tuning offsets FRAME_SHUTTER_TIMER in timer ticks.  Follow
 * stock's timer-based readout: shutter_finetune_get_adjusted_timer() returns
 * the timer actually applied to the sensor; get_shutter_speed_us_from_timer()
 * converts it.  Do NOT use get_current_shutter_reciprocal_x1000() here on
 * 70D: its fallback path ignores the fine-tune timer (and rounds the APEX
 * estimate).
 */
static const char *shutter_finetune_display(void)
{
    int us = get_shutter_speed_us_from_timer(shutter_finetune_get_adjusted_timer());
    int reciprocal_x1000 = us > 0
        ? (int)((1000000000LL + us / 2) / us)
        : get_current_shutter_reciprocal_x1000();
    if (reciprocal_x1000 <= 0)
    {
        snprintf(shutterbuf, sizeof(shutterbuf), "N/A");
    }
    else if (reciprocal_x1000 > 24000)
    {
        int tenths = (reciprocal_x1000 + 50) / 100;
        snprintf(shutterbuf, sizeof(shutterbuf), "1/%d.%d", tenths / 10, tenths % 10);
    }
    else
    {
        int rounded = (reciprocal_x1000 + 500) / 1000;
        snprintf(shutterbuf, sizeof(shutterbuf), "1/%d", rounded);
    }
    return shutterbuf;
}

/* Fill one widget row slot.  */
static void fill_row(int slot, int row_index, int y, int focused)
{
    const canon_row_t *row = &canon_rows[row_index];
    const char *value = values[row->value_id];
    lv_obj_t *box = v.row_box[slot];

    set_hidden(box, 0);
    lv_obj_set_pos(box, ROW_X, y);
    set_bg(box, focused ? C_ROW_ACTIVE : C_ROW);
    lv_obj_set_style_border_width(box, focused ? 2 : 0, LV_PART_MAIN);
    lv_obj_set_style_border_color(box, canon_colour(C_ORANGE), LV_PART_MAIN);
    set_hidden(v.row_line[slot], focused ? 1 : 0);

    /* 28px is the camera-test scale.  Only the three long ML card-benchmark
     * labels fall to 22px so the settings keep their real names. */
    lv_obj_set_style_text_font(v.row_label[slot],
                               strlen(row->label) > 24 ? &ml_font_sans_22 : &ml_font_sans_28,
                               LV_PART_MAIN);
    int child = row->show_if != 0xffff;
    /* Condition rows (Marker, Zebra tuning, etc.) keep the same left edge as
     * top-level rows; only their visibility depends on the parent. */
    lv_obj_set_pos(v.row_label[slot], ROW_LABEL_X, 7);
    lv_obj_set_width(v.row_label[slot], ROW_LABEL_W);
    set_text(v.row_label[slot], canon_i18n(row->label));
    set_text_colour(v.row_label[slot], focused ? C_TEXT_ACTIVE : (child ? 0xb9b9b9 : C_TEXT));

    int on = row->kind == CANON_KIND_TOGGLE && strcmp(value, "ON") == 0;
    const char *shown_value = value ? value : "";
    char shutter_display[32];
    if (strcmp(row->id, "aspect") == 0)
        shown_value = "3:2 Open Gate";
    if (row->kind == CANON_KIND_STEPPER)
    {
        if (strcmp(row->id, "shutterFineTune") == 0)
        {
            shown_value = shutter_finetune_display();
        }
        else
        {
            int n = parse_signed_int(value);
            if (n == 0)
            {
                shown_value = "OFF";
            }
            else
            {
                snprintf(shutter_display, sizeof(shutter_display), "%s%d units", n > 0 ? "+" : "-", n < 0 ? -n : n);
                shown_value = shutter_display;
            }
        }
    }
    set_text(v.row_value[slot], canon_i18n(shown_value));
    uint32_t value_colour = on ? C_GREEN : C_TEXT;
    if (is_aspect_guide(row) && !focused)
    {
        uint32_t gc = guide_colour(value);
        if (gc) value_colour = gc;
    }
    set_text_colour(v.row_value[slot], value_colour);

    lv_obj_set_pos(v.row_meta[slot], 510, 14);
    lv_obj_set_width(v.row_meta[slot], 170);
    if (strcmp(row->id, "aspect") == 0)
    {
        /* Locked Open Gate 3:2: readout mode is part of the white value;
         * only the resulting raster remains in the gray hint. */
        int rid = find_value_id("resolution");
        if (rid >= 0)
        {
            char meta[80];
            snprintf(meta, sizeof(meta), "%s", values[rid]);
            set_text(v.row_meta[slot], meta);
            set_text_colour(v.row_meta[slot], C_DIM);
            set_hidden(v.row_meta[slot], 0);
        }
    }
    else if (strcmp(row->id, "cropBitmap") == 0)
    {
        int bitmap = crop_bitmap_index(value);
        if (bitmap >= 0)
        {
            set_text(v.row_meta[slot], crop_bitmap_ratios[bitmap]);
            set_text_colour(v.row_meta[slot], C_DIM);
            set_hidden(v.row_meta[slot], 0);
        }
        else
        {
            set_hidden(v.row_meta[slot], 1);
        }
    }
    else if (strcmp(row->id, "sensor") == 0)
    {
        /* FULL WIDTH reads the sensor in 3x3 binning mode.  Keep the
         * mode name as the white value and show its readout in gray. */
        set_text(v.row_meta[slot], "3\xC3\x97" "3");
        set_text_colour(v.row_meta[slot], C_DIM);
        set_hidden(v.row_meta[slot], 0);
    }
    else
    {
        set_hidden(v.row_meta[slot], 1);
    }

    set_hidden(v.row_chevron[slot], row->kind != CANON_KIND_CHOICE && row->kind != CANON_KIND_ACTION);
    set_text(v.row_chevron[slot], CHEVRON_RIGHT);
    set_text_colour(v.row_chevron[slot], C_FAINT);

    set_hidden(v.row_track[slot], row->kind != CANON_KIND_TOGGLE);
    set_hidden(v.row_knob[slot], row->kind != CANON_KIND_TOGGLE);
    if (row->kind == CANON_KIND_TOGGLE)
    {
        /* Hand-rolled shadcn-style switch: a filled rounded track with a
         * large round thumb that slides across.  Off = muted track + light
         * thumb; on = green track + dark thumb and the green ON value. */
        lv_obj_set_style_bg_opa(v.row_track[slot], LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(v.row_track[slot], 0, LV_PART_MAIN);
        set_bg(v.row_track[slot], on ? C_GREEN : C_SWITCH_OFF);
        lv_obj_set_pos(v.row_knob[slot], on ? 20 : 2, 2);
        set_bg(v.row_knob[slot], on ? C_SCREEN : C_TEXT);
    }
}

static void update_standard_page(void)
{
    const canon_tab_t *tab = &canon_tabs[v.tab];
    const canon_page_t *page = &canon_pages[tab->page_start + v.page];

    /* tabs */
    for (int i = 0; i < CANON_TAB_SLOTS; i++)
    {
        int active = i == v.tab;
        int top_row = v.tab_row == 0;
        set_bg(v.tab_box[i], active ? (top_row ? C_ORANGE : C_SWITCH_OFF) : C_TOPBAR);
        set_text_colour(v.tab_text[i], active ? (top_row ? 0x111111 : C_TEXT) : 0xa6a6a6);
    }

    /* Page numbers + title.  Orange belongs only to the active tab row:
     * top icon active -> current page keeps a quiet grey underline;
     * numbered row active -> current page text/underline is orange. */
    for (int i = 0; i < CANON_PAGE_SLOTS; i++)
    {
        int exists = i < tab->page_count;
        int current = exists && i == v.page;
        set_hidden(v.page_text[i], !exists);
        set_hidden(v.page_line[i], !current);
        if (current)
            set_bg(v.page_line[i], v.tab_row == 1 ? C_ORANGE : C_DIM);
        if (exists)
        {
            set_text_colour(v.page_text[i],
                            v.tab_row == 1 ? (i == v.page ? C_ORANGE_LIGHT : C_DIM)
                                           : C_DIM);
        }
    }
    set_text(v.title, canon_i18n(tab->title));

    set_hidden(v.panel, 1);
    set_hidden(v.marker, 1);
    for (int i = 0; i < CANON_OPTION_SLOTS; i++)
    {
        set_hidden(v.option_box[i], 1);
        set_hidden(v.option_label[i], 1);
        set_hidden(v.option_detail[i], 1);
        set_hidden(v.option_line[i], 1);
    }

    ensure_focus_visible(page);
    int n = visible_row_count(page);
    int shown = n < CANON_ROW_SLOTS ? n : CANON_ROW_SLOTS;
    for (int i = 0; i < CANON_ROW_SLOTS; i++)
    {
        if (i >= shown || v.row_scroll + i >= n)
        {
            set_hidden(v.row_box[i], 1);
            continue;
        }
        int ri = nth_visible_row(page, v.row_scroll + i);
        fill_row(i, ri, ROW_Y + i * ROW_H, v.content_active && ri == v.focus);
    }
}

static void update_open_choice(void)
{
    const canon_row_t *row = &canon_rows[v.open];
    const canon_tab_t *tab = &canon_tabs[v.tab];
    const canon_page_t *page = &canon_pages[tab->page_start + v.page];
    const canon_option_t *options = &canon_options[row->option_start];

    set_text(v.title, canon_i18n(tab->title));

    fill_row(0, v.open, ROW_Y, 1);
    for (int i = 1; i < CANON_ROW_SLOTS; i++)
        set_hidden(v.row_box[i], 1);

    int count = row->option_count;
    int shown = count < CANON_OPTION_SLOTS ? count : CANON_OPTION_SLOTS;
    lv_obj_set_size(v.panel, ACCORDION_W, 4 + shown * OPTION_H);
    lv_obj_set_style_border_width(v.panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(v.panel, canon_colour(C_ORANGE), LV_PART_MAIN);
    set_hidden(v.panel, 0);

    for (int i = 0; i < CANON_OPTION_SLOTS; i++)
    {
        int visible = i < shown;
        set_hidden(v.option_box[i], !visible);
        set_hidden(v.option_label[i], !visible);
        set_hidden(v.option_detail[i], 1);
        set_hidden(v.option_line[i], !visible);
        if (!visible) continue;

        int oi = v.option_scroll + i;
        if (oi >= count)
        {
            set_hidden(v.option_box[i], 1);
            set_hidden(v.option_label[i], 1);
            set_hidden(v.option_line[i], 1);
            continue;
        }
        const canon_option_t *option = &options[oi];
        int cursor = oi == v.option_cursor;
        int oy = OPTION_Y + i * OPTION_H;
        lv_obj_set_pos(v.option_box[i], OPTION_X, oy);
        set_bg(v.option_box[i], cursor ? C_OPTION_ON : C_OPTION);
        set_text(v.option_label[i], canon_i18n(option->label));
        lv_obj_set_pos(v.option_label[i], 24, 6);
        set_text_colour(v.option_label[i], option->locked ? C_FAINT : (cursor ? 0xffffff : C_TEXT));
        if (!option->locked && is_aspect_guide(row))
        {
            uint32_t gc = guide_colour(option->label);
            if (gc) set_text_colour(v.option_label[i], gc);
        }

        if (option->detail[0])
        {
            lv_obj_update_layout(v.option_label[i]);
            int label_w = lv_obj_get_width(v.option_label[i]);
            set_text(v.option_detail[i], canon_i18n(option->detail));
            set_text_colour(v.option_detail[i], option->locked ? C_FAINT : C_DIM);
            int detail_x = 24 + label_w + 10;
            int detail_w = OPTION_W - detail_x - 8;
            lv_obj_set_width(v.option_detail[i], detail_w > 20 ? detail_w : 20);
            lv_obj_set_pos(v.option_detail[i], detail_x, 13);
            set_hidden(v.option_detail[i], 0);
        }
        else
        {
            set_text(v.option_detail[i], "");
            set_hidden(v.option_detail[i], 1);
        }
    }

    set_hidden(v.marker, 1);
    if (v.option_cursor >= v.option_scroll)
    {
        int slot = v.option_cursor - v.option_scroll;
        lv_obj_set_pos(v.marker, ACCORDION_X - 11, OPTION_Y + slot * OPTION_H + 11);
        set_hidden(v.marker, 0);
    }

    (void)page;
}

static void update_text_and_help(void)
{
    const canon_tab_t *tab = &canon_tabs[v.tab];
    const canon_page_t *page = &canon_pages[tab->page_start + v.page];
    const char *help = "";
    if (v.note[0]) help = v.note;
    else if (v.open >= 0) help = canon_rows[v.open].help;
    else if (v.focus >= page->row_start && v.focus < page->row_start + page->row_count)
        help = canon_rows[v.focus].help;
    else help = tab->title;
    set_text(v.hint, canon_i18n(help));
    set_text_colour(v.hint, v.note_warning ? C_ORANGE : 0xa3a3a3);

    int rid = find_value_id("resolution");
    int fid = find_value_id("fps");
    if (rid >= 0 && fid >= 0)
    {
        char buf[80];
        snprintf(buf, sizeof(buf), "%s \xC2\xB7 %s", values[rid], values[fid]);
        set_text(v.output, buf);
    }
}

static void update_guide_preview(void)
{
    int id43 = find_value_id("guide43");
    int id169 = find_value_id("guide169");
    int id239 = find_value_id("guide239");
    const char *v43 = id43 >= 0 ? values[id43] : "OFF";
    const char *v169 = id169 >= 0 ? values[id169] : "OFF";
    const char *v239 = id239 >= 0 ? values[id239] : "OFF";
    uint32_t c43 = guide_colour(v43);
    uint32_t c169 = guide_colour(v169);
    uint32_t c239 = guide_colour(v239);

    set_hidden(v.g43, !c43);
    set_hidden(v.g169, !c169);
    set_hidden(v.g239, !c239);
    set_hidden(v.g43_label, !c43);
    set_hidden(v.g169_label, !c169);
    set_hidden(v.g239_label, !c239);
    if (c43)
    {
        lv_obj_set_style_border_color(v.g43, canon_colour(c43), LV_PART_MAIN);
        set_text_colour(v.g43_label, c43);
    }
    if (c169)
    {
        lv_obj_set_style_border_color(v.g169, canon_colour(c169), LV_PART_MAIN);
        set_text_colour(v.g169_label, c169);
    }
    if (c239)
    {
        lv_obj_set_style_border_color(v.g239, canon_colour(c239), LV_PART_MAIN);
        set_text_colour(v.g239_label, c239);
    }
    set_hidden(v.preview, 0);
}

/* Transparent guide-overlay mode.  Index0 is the BMP overlay's transparent
 * colour, so LiveView shows through everywhere except the guide lines and
 * footer.  This uses LVGL's existing transparent-overlay path, not the slow
 * raw_rec_update_preview() replacement renderer.  Menu chrome is hidden
 * while active; SET/BACK restores the normal opaque Canon menu. */
static void set_guide_preview_mode(int on)
{
    v.guide_preview = on ? 1 : 0;
    if (!v.built || v.preview == NULL) return;

    uint32_t n = lv_obj_get_child_count(v.root);
    if (on)
    {
        for (uint32_t i = 0; i < n; i++)
        {
            lv_obj_t *ch = lv_obj_get_child(v.root, (int32_t)i);
            if (ch != v.preview) set_hidden(ch, 1);
        }
        /* gray(0) => palette index0 = transparent in the BMP overlay. */
        lv_obj_set_style_bg_color(v.root, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(v.root, LV_OPA_COVER, LV_PART_MAIN);
        update_guide_preview();
    }
    else
    {
        for (uint32_t i = 0; i < n; i++)
            set_hidden(lv_obj_get_child(v.root, (int32_t)i), 0);
        set_hidden(v.preview, 1);
        set_bg(v.root, C_SCREEN);
    }
}

void canon_menu_build(lv_obj_t *screen)
{
    if (v.built) return;
    memset(&v, 0, sizeof(v));
    v.open = -1;
    v.tab = 2;  /* Recording / Media Setup */
    v.page = 0;
    v.tab_row = 0;
    for (int i = 0; i < CANON_VALUE_COUNT; i++) values[i] = canon_value_initial[i];
    sync_fps_value_from_camera();
    refresh_resolution_text();
    apply_real_open_gate_defaults();
    sync_overlay_values_from_camera();
    int sid = find_value_id("shutterFineTune");
    if (sid >= 0)
    {
        snprintf(shutterbuf, sizeof(shutterbuf), "%d", shutter_fine_offset);
        values[sid] = shutterbuf;
    }

    const lv_font_t *f20 = &ml_font_sans_20;
    const lv_font_t *f18 = &ml_font_sans_18;

    v.root = make_box(screen, C_SCREEN, 0, 0, 720, 480);
    make_box(v.root, C_TOPBAR, 0, 0, 720, TOPBAR_H);
    make_box(v.root, C_PAGEBAR, 0, PAGEBAR_Y, 720, PAGEBAR_H);
    make_box(v.root, C_TOPBAR, 0, ROW_Y - 1, 720, 1);

    for (int i = 0; i < CANON_TAB_SLOTS; i++)
    {
        v.tab_box[i] = make_box(v.root, C_TOPBAR, 8 + i * 54, 5, 50, 40);
        v.tab_text[i] = make_label(v.tab_box[i], &ml_font_sans_28, 0xa6a6a6, tab_icon[i], 0, 4, 50);
        lv_obj_set_style_text_align(v.tab_text[i], LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }

    for (int i = 0; i < CANON_PAGE_SLOTS; i++)
    {
        char num[3] = { (char)('1' + i), 0, 0 };
        v.page_text[i] = make_label(v.root, &ml_font_sans_28, 0xa4a4a4, num, 12 + i * 44, 58, 36);
        lv_obj_set_style_text_align(v.page_text[i], LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        v.page_line[i] = make_box(v.root, C_DIM, 12 + i * 44, 91, 36, 4);
    }

    v.title = make_label(v.root, &ml_font_sans_28, 0xb6b6b6, "", 300, 58, 400);
    lv_obj_set_style_text_align(v.title, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);

    v.close_glyph = make_label(v.root, &ml_font_sans_28, 0xd0d0d0, "\xC3\x97", 674, 10, 28);
    lv_obj_set_style_text_align(v.close_glyph, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

    for (int i = 0; i < CANON_ROW_SLOTS; i++)
    {
        lv_obj_t *row = v.row_box[i] = make_box(v.root, C_ROW, 0, ROW_Y + i * ROW_H, ROW_W, ROW_H);
        v.row_line[i] = make_box(row, C_LINE, 0, ROW_H - 2, ROW_W, 1);
        v.row_label[i] = make_label(row, &ml_font_sans_28, C_TEXT, "", ROW_LABEL_X, 7, ROW_LABEL_W);
        v.row_value[i] = make_label(row, &ml_font_sans_28, C_TEXT, "", ROW_VALUE_X, 7, ROW_VALUE_W);
        v.row_meta[i] = make_label(row, f18, C_DIM, "", 510, 14, 170);
        v.row_chevron[i] = make_label(row, f20, C_FAINT, CHEVRON_RIGHT, ROW_ICON_X, 13, 24);
        lv_obj_set_style_text_align(v.row_chevron[i], LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        /* shadcn switch geometry scaled for the 70D's larger Canon rows:
         * 44x26 track, 22px thumb, 2px inset.  The checked thumb is
         * translated to the far right (20px), unchecked stays at 2px. */
        v.row_track[i] = make_box(row, C_TRACK_OFF, 660, 11, 44, 26);
        lv_obj_set_style_bg_opa(v.row_track[i], LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(v.row_track[i], 13, LV_PART_MAIN);
        lv_obj_set_style_border_width(v.row_track[i], 0, LV_PART_MAIN);
        v.row_knob[i] = make_box(v.row_track[i], C_TEXT, 2, 2, 22, 22);
        lv_obj_set_style_radius(v.row_knob[i], 11, LV_PART_MAIN);
        set_hidden(v.row_track[i], 1);
        set_hidden(v.row_knob[i], 1);
    }

    make_box(v.root, C_TOPBAR, 0, BOTTOM_Y, 720, 1);
    v.hint = make_label(v.root, f18, 0xa3a3a3, "", 19, 437, 482);
    lv_label_set_long_mode(v.hint, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_max_height(v.hint, 42, LV_PART_MAIN);
    v.output = make_label(v.root, f20, 0xd2d2d2, "", 510, 443, 190);
    lv_obj_set_style_text_align(v.output, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);

    v.panel = make_box(v.root, C_PANEL, ACCORDION_X, ROW_Y + ROW_H, ACCORDION_W, 4 + OPTION_H);
    lv_obj_set_style_border_width(v.panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(v.panel, canon_colour(C_ORANGE), LV_PART_MAIN);
    for (int i = 0; i < CANON_OPTION_SLOTS; i++)
    {
        lv_obj_t *option = v.option_box[i] = make_box(v.root, C_OPTION, OPTION_X, OPTION_Y + i * OPTION_H, OPTION_W, OPTION_H);
        v.option_line[i] = make_box(option, C_LINE, 0, OPTION_H - 1, OPTION_W, 1);
        v.option_label[i] = make_label(option, &ml_font_sans_28, C_TEXT, "", 24, 6, 0);
        v.option_detail[i] = make_label(option, f18, C_DIM, "", 0, 12, 0);
        set_hidden(option, 1);
        set_hidden(v.option_label[i], 1);
        set_hidden(v.option_detail[i], 1);
    }
    v.marker = make_box(v.root, C_GREEN, ACCORDION_X - 11, OPTION_Y + 11, 5, 24);
    lv_obj_set_style_radius(v.marker, 2, LV_PART_MAIN);
    set_hidden(v.marker, 1);
    set_hidden(v.panel, 1);

    /* Guide preview. It is a static view-only layout check (dark backing,
     * not a camera image), with the same boxes shown in the React study. */
    v.preview = make_box(v.root, C_SCREEN, 0, 0, 720, 480);
    lv_obj_set_style_bg_opa(v.preview, LV_OPA_TRANSP, LV_PART_MAIN);
    v.g43 = make_guide_box(v.preview, 0xff5147, 41, 1, 638, 478);
    v.g169 = make_guide_box(v.preview, 0xffd60a, 1, 38, 718, 404);
    v.g239 = make_guide_box(v.preview, 0x35d65a, 1, 90, 718, 300);
    v.g43_label = make_label(v.preview, f18, C_TEXT, "4:3", 49, 2, 80);
    v.g169_label = make_label(v.preview, f18, C_TEXT, "16:9", 9, 39, 80);
    v.g239_label = make_label(v.preview, f18, C_TEXT, "2.39:1", 9, 92, 90);
    make_box(v.preview, C_TOPBAR, 0, 438, 720, 1);
    make_label(v.preview, f18, 0xc8c8c8, "Cropmarks preview", 16, 450, 145);
    make_label(v.preview, f18, 0xa3a3a3, "Screen only - never recorded", 170, 450, 300);
    make_label(v.preview, f18, 0xd2d2d2, "SET / BACK to return", 530, 450, 180);
    set_hidden(v.g43, 1);
    set_hidden(v.g169, 1);
    set_hidden(v.g239, 1);
    set_hidden(v.g43_label, 1);
    set_hidden(v.g169_label, 1);
    set_hidden(v.g239_label, 1);
    set_hidden(v.preview, 1);

    v.focus = canon_pages[canon_tabs[v.tab].page_start].row_start;
    v.built = 1;
    set_hidden(v.root, 1);
}

int canon_menu_is_active(const struct menu_view_state *state)
{
    if (!home_active)
        return 0;
    if (state == NULL || state->selected_menu == NULL || state->submenu != NULL)
        return 0;
    if (state->edit_mode || state->help_active || state->page != NULL)
        return 0;
    return strcmp(state->selected_menu->name, "Movie") == 0;
}

void canon_menu_enter_home(void)
{
    home_active = 1;
}

void canon_menu_set_visible(int visible)
{
    if (!v.built) return;
    set_hidden(v.root, !visible);
}

void canon_menu_close(void)
{
    home_active = 0;
    v.open = -1;
    if (v.guide_preview) set_guide_preview_mode(0);
    v.guide_preview = 0;
    v.note[0] = 0;
    v.note_warning = 0;
    /* Each camera-side menu open starts on Recording / Format, like the
     * prototype's default.  Values are kept for the module lifetime. */
    v.tab = 2;
    v.page = 0;
    v.tab_row = 0;
    v.content_active = 0;
    v.row_scroll = 0;
    v.focus = canon_pages[canon_tabs[2].page_start].row_start;
}

void canon_menu_redraw(const struct menu_view_state *state)
{
    (void)state;
    if (!v.built) return;

    if (v.guide_preview)
    {
        update_guide_preview();
        return;
    }

    /* Tabs are only the left bar; page bar text and title vary by page. */
    for (int i = 0; i < CANON_PAGE_SLOTS; i++)
    {
        int exists = i < canon_tabs[v.tab].page_count;
        set_hidden(v.page_text[i], !exists);
        set_hidden(v.page_line[i], !exists || i != v.page);
        if (exists) set_text_colour(v.page_text[i], i == v.page ? 0xffffff : 0xa4a4a4);
    }

    if (v.open >= 0) update_open_choice();
    else update_standard_page();
    update_text_and_help();
}

int canon_menu_key(enum menu_renderer_key key)
{
    if (!v.built) return 0;
    if (key == MENU_RENDERER_KEY_NONE) return 0;

    if (v.guide_preview)
    {
        if (key == MENU_RENDERER_KEY_SET || key == MENU_RENDERER_KEY_BACK)
            set_guide_preview_mode(0);
        return 1;
    }

    const canon_tab_t *tab = &canon_tabs[v.tab];
    const canon_page_t *page = &canon_pages[tab->page_start + v.page];

    if (v.open >= 0)
    {
        const canon_row_t *row = &canon_rows[v.open];
        if (key == MENU_RENDERER_KEY_UP || key == MENU_RENDERER_KEY_LEFT)
        {
            set_option_cursor(v.option_cursor - 1);
            v.note[0] = 0;
            v.note_warning = 0;
        }
        else if (key == MENU_RENDERER_KEY_DOWN || key == MENU_RENDERER_KEY_RIGHT)
        {
            set_option_cursor(v.option_cursor + 1);
            v.note[0] = 0;
            v.note_warning = 0;
        }
        else if (key == MENU_RENDERER_KEY_SET)
        {
            apply_option(&canon_options[row->option_start + v.option_cursor]);
        }
        else if (key == MENU_RENDERER_KEY_BACK)
        {
            close_options();
        }
        return 1;
    }

    switch (key)
    {
        case MENU_RENDERER_KEY_UP:
        case MENU_RENDERER_KEY_DOWN:
            if (!v.content_active)
            {
                if (key == MENU_RENDERER_KEY_DOWN)
                {
                    if (v.tab_row == 0)
                    {
                        v.tab_row = 1;       /* icon row -> numbered pages */
                    }
                    else
                    {
                        v.content_active = 1;
                        v.focus = nth_visible_row(page, 0);
                        v.row_scroll = 0;
                    }
                }
                else if (v.tab_row == 1)
                {
                    v.tab_row = 0;           /* numbered pages -> icon row */
                }
                v.note[0] = 0;
                v.note_warning = 0;
                return 1;
            }
            /* The first setting's Up leaves the list and activates the page
             * row, just like R5 C's orange selection frame returning to tabs. */
            if (key == MENU_RENDERER_KEY_UP && v.focus == nth_visible_row(page, 0))
            {
                v.content_active = 0;
                v.tab_row = 1;
                v.note[0] = 0;
                v.note_warning = 0;
                return 1;
            }
            v.focus = next_visible_row(page, v.focus,
                                       key == MENU_RENDERER_KEY_DOWN ? 1 : -1);
            v.note[0] = 0;
            v.note_warning = 0;
            return 1;

        case MENU_RENDERER_KEY_LEFT:
        case MENU_RENDERER_KEY_RIGHT:
        {
            const canon_row_t *focused_row = &canon_rows[v.focus];
            if (v.content_active && focused_row->kind == CANON_KIND_STEPPER)
            {
                int old_value = shutter_fine_offset;
                int value = old_value + (key == MENU_RENDERER_KEY_RIGHT ? 1 : -1);
                if (value < -500) value = -500;
                if (value > 500) value = 500;
                if (value != old_value &&
                    menu_set_value_from_script("Image Fine-tuning", "Shutter fine-tuning", value) != 1)
                {
                    snprintf(v.note, sizeof(v.note), "%s", "Could not apply Shutter fine-tuning to the camera.");
                    v.note_warning = 1;
                    return 1;
                }
                shutter_fine_offset = value;
                snprintf(shutterbuf, sizeof(shutterbuf), "%d", value);
                values[focused_row->value_id] = shutterbuf;
                v.note[0] = 0;
                v.note_warning = 0;
                return 1;
            }
            int step = key == MENU_RENDERER_KEY_RIGHT ? 1 : -1;
            /* At the icon row Left/Right changes the top-level tab. */
            if (!v.content_active && v.tab_row == 0)
            {
                v.tab = (v.tab + step + CANON_TAB_COUNT) % CANON_TAB_COUNT;
                tab = &canon_tabs[v.tab];
                v.page = 0;
            }
            else
            {
                /* Page row (or a non-stepper setting row) changes pages
                 * inside the current tab; Up returns to the icon row to
                 * switch tabs. */
                v.page = (v.page + step + tab->page_count) % tab->page_count;
                v.tab_row = 1;
            }
            v.content_active = 0;
            page = &canon_pages[tab->page_start + v.page];
            v.focus = nth_visible_row(page, 0);
            v.row_scroll = 0;
            v.note[0] = 0;
            v.note_warning = 0;
            return 1;
        }

        case MENU_RENDERER_KEY_SET:
        {
            v.content_active = 1;
            const canon_row_t *row = &canon_rows[v.focus];
            if (row->kind == CANON_KIND_TOGGLE)
            {
                int was_on = strcmp(values[row->value_id], "ON") == 0;
                values[row->value_id] = strcmp(values[row->value_id], "ON") == 0 ? "OFF" : "ON";
                v.note[0] = 0;
                v.note_warning = 0;
                if (strcmp(row->id, "rawVideo") == 0)
                {
                    int on = strcmp(values[row->value_id], "ON") == 0;
                    if (menu_set_value_from_script("Movie", "RAW video", on ? 1 : 0) != 1)
                    {
                        snprintf(v.note, sizeof(v.note), "%s", "Could not change RAW video on the camera.");
                        v.note_warning = 1;
                    }
                }
                else
                {
                    int overlay_result = overlay_toggle_write(row->id, !was_on);
                    if (overlay_result == 0)
                    {
                        values[row->value_id] = was_on ? "ON" : "OFF";
                        snprintf(v.note, sizeof(v.note), "%s%s%s",
                                 "Could not apply ", row->label, " to the camera.");
                        v.note_warning = 1;
                    }
                }
            }
            else if (row->kind == CANON_KIND_CHOICE)
            {
                open_selected_row();
            }
            else if (row->kind == CANON_KIND_ACTION)
            {
                if (strcmp(row->id, "previewGuides") == 0)
                {
                    v.note[0] = 0;
                    v.note_warning = 0;
                    set_guide_preview_mode(1);
                    return 1;
                }
                snprintf(v.note, sizeof(v.note), "%s",
                         canon_i18n("LVGL preview - action is not wired to the camera yet."));
                v.note_warning = 1;
            }
            return 1;
        }

        case MENU_RENDERER_KEY_BACK:
            /* Hand the screen back to ML's own menu.  Selecting Expo makes
             * canon_menu_is_active() false, so the stock LVGL/ML settings are
             * drawn; the real RAW Video rows there carry ML's crop-factor
             * readout (e.g. 1.60x).  Drop the home latch too: selecting the
             * stock Movie or Modules tab must stay in the simplified menu,
             * not snap back to Video OS. */
            close_options();
            home_active = 0;
            select_menu_by_name("Expo", NULL);
            return 1;

        default:
            return 1;
    }
}

#ifdef MODULE
MODULE_PROPHANDLERS_START()
    MODULE_PROPHANDLER(PROP_VIDEO_MODE)
MODULE_PROPHANDLERS_END()
#endif
