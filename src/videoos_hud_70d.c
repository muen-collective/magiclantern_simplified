/*
 * Video OS native 70D LiveView header.
 *
 * First proof for the accepted minimal HUD: a compact dark top strip with
 * two real L/R audio meters, STBY/REC + HH:MM:SS:FF, and the white RAW tag.
 * It uses BMP drawing in autoexec, not the LVGL menu renderer.  The stock
 * bottom bar is intentionally left alone for this first on-camera trial.
 */

#include "dryos.h"
#include "bmp.h"
#include "lens.h"
#include "lvinfo.h"
#include "menu.h"
#include "audio.h"
#include "fps.h"
#include "propvalues.h"
#include "config.h"
#include "consts.h"
#include "zebra.h"
#include "videoos_hud_70d.h"

#ifdef FEATURE_VIDEOOS_HUD_70D

#define VO70_W 720
#define VO70_BAR_H 32

#define VO70_VU_COUNT 20
#define VO70_VU_X 24
#define VO70_VU_W 6
#define VO70_VU_GAP 1
#define VO70_VU_H 7
#define VO70_VU_ROW1 9
#define VO70_VU_ROW2 20
#define VO70_VU_TARGET 14
#define VO70_VU_HOLD_MS 1500

/* FULL is the default for this first proof so the meters can be inspected
 * immediately.  RED ONLY follows the accepted automatic-reveal behaviour. */
CONFIG_INT("videoos.hud.vu", videoos_hud_vu_mode, 1);

static int vo70_drawn;
static int vo70_drawn_y;
static int vo70_prev_recording;
static uint32_t vo70_rec_start_ms;
static int vo70_peak_block[2] = { -1, -1 };
static uint32_t vo70_peak_time[2];
static int vo70_peak_hold[2];
static volatile int vo70_write_speed_x100 = -1;
static volatile int vo70_write_speed_fits;

void videoos_hud_70d_write_speed_update(int speed_x100, int fits)
{
    vo70_write_speed_x100 = speed_x100;
    vo70_write_speed_fits = fits;
}

static int vo70_active(void)
{
    return lv && is_movie_mode() && !gui_menu_shown() && get_global_draw();
}

static void vo70_centered_text(uint32_t font, int y, int width, const char *text)
{
    int w = bmp_string_width(font, text);
    bmp_printf(font, (width - w) / 2, y, "%s", text);
}

static void vo70_timecode(char *buf, size_t buf_size)
{
    int fps = video_mode_fps;
    if (fps < 1) fps = 24;

    uint32_t elapsed_ms = 0;
    if (RECORDING && vo70_rec_start_ms)
    {
        uint32_t now = get_ms_clock();
        if (now >= vo70_rec_start_ms) elapsed_ms = now - vo70_rec_start_ms;
    }

    uint32_t frames = elapsed_ms * (uint32_t)fps / 1000;
    uint32_t ff = frames % (uint32_t)fps;
    uint32_t seconds = frames / (uint32_t)fps;

    /* ML's tiny printf path does not render %u; use signed integers. */
    int hh = (int)(seconds / 3600);
    int mm = (int)((seconds / 60) % 60);
    int ss = (int)(seconds % 60);
    int fr = (int)ff;
    snprintf(buf, buf_size, "%02d:%02d:%02d:%02d", hh, mm, ss, fr);
}

static void vo70_update_recording_clock(void)
{
    int recording = RECORDING ? 1 : 0;
    if (recording && !vo70_prev_recording)
        vo70_rec_start_ms = get_ms_clock();
    if (!recording)
        vo70_rec_start_ms = 0;
    vo70_prev_recording = recording;
}

/* Small 5x7 channel glyphs keep the two rows inside the 32 px strip. */
static void vo70_draw_tiny_channel(int x, int y, int right)
{
    static const unsigned char glyph_l[7] = { 16, 16, 16, 16, 16, 16, 31 };
    static const unsigned char glyph_r[7] = { 30, 17, 17, 30, 20, 18, 17 };
    const unsigned char *g = right ? glyph_r : glyph_l;
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++)
            if (g[row] & (16 >> col))
                bmp_fill(COLOR_WHITE, x + col, y + row, 1, 1);
}

static int vo70_db_to_blocks(int db)
{
    if (db < -40) db = -40;
    if (db > 0) db = 0;
    return (db + 40) * VO70_VU_COUNT / 40;
}

static void vo70_draw_vu_row(int channel, int row_y, int blocks, uint32_t now)
{
    int top = blocks - 1;
    if (top > vo70_peak_block[channel])
    {
        vo70_peak_block[channel] = top;
        vo70_peak_time[channel] = now;
        vo70_peak_hold[channel] = top >= 0;
    }
    else if (vo70_peak_hold[channel] &&
             (uint32_t)(now - vo70_peak_time[channel]) >= VO70_VU_HOLD_MS)
    {
        vo70_peak_hold[channel] = 0;
    }
    if (!vo70_peak_hold[channel])
        vo70_peak_block[channel] = top;

    vo70_draw_tiny_channel(11, row_y + 1, channel == 1);
    for (int i = 0; i < VO70_VU_COUNT; i++)
    {
        int x = VO70_VU_X + i * (VO70_VU_W + VO70_VU_GAP);
        int colour = COLOR_GRAY(12);
        if (i < blocks)
            colour = i >= VO70_VU_COUNT - 1 ? COLOR_RED :
                     i >= VO70_VU_TARGET     ? COLOR_YELLOW : COLOR_WHITE;
        if (vo70_peak_hold[channel] && i == vo70_peak_block[channel])
            colour = COLOR_ORANGE;
        bmp_fill(colour, x, row_y, VO70_VU_W, VO70_VU_H);
    }
}

static void vo70_draw_vu(int bar_y)
{
    if (!sound_recording_enabled())
        return;

    struct audio_level *levels = get_audio_levels();
    int db[2] =
    {
        audio_level_to_db(levels[0].peak_fast),
        audio_level_to_db(levels[1].peak_fast),
    };

    if (videoos_hud_vu_mode == 0 && db[0] < -3 && db[1] < -3)
        return;

    uint32_t now = get_ms_clock();
    int blocks[2] = { vo70_db_to_blocks(db[0]), vo70_db_to_blocks(db[1]) };

    /* No tiny scale text: it was unreadable and touched the top edge on
     * the camera.  The green line is the -12 dB target. */
    int target_x = VO70_VU_X + VO70_VU_TARGET * (VO70_VU_W + VO70_VU_GAP) - 1;

    vo70_draw_vu_row(0, bar_y + VO70_VU_ROW1, blocks[0], now);
    vo70_draw_vu_row(1, bar_y + VO70_VU_ROW2, blocks[1], now);
    bmp_fill(COLOR_GREEN1, target_x, bar_y + VO70_VU_ROW1,
             1, VO70_VU_ROW2 + VO70_VU_H - VO70_VU_ROW1);
}

static void vo70_draw_status(int bar_y)
{
    char tc[16];
    vo70_timecode(tc, sizeof(tc));

    uint32_t state_font = FONT(FONT_MED, RECORDING ? COLOR_RED : COLOR_GREEN1, COLOR_BLACK);
    uint32_t tc_font = FONT(FONT_MED, COLOR_WHITE, COLOR_BLACK);
    const char *state = RECORDING ? "REC" : "STBY";
    int state_w = bmp_string_width(state_font, state);
    int tc_w = bmp_string_width(tc_font, tc);
    int gap = 8;
    int dot_w = RECORDING ? 12 : 0;
    int total = dot_w + state_w + gap + tc_w;
    int x = (VO70_W - total) / 2;
    int y = bar_y + (VO70_BAR_H - fontspec_font(state_font)->height) / 2;

    if (RECORDING)
    {
        fill_circle(x + 3, bar_y + VO70_BAR_H / 2, 3, COLOR_RED);
        x += dot_w;
    }
    bmp_printf(state_font, x, y, "%s", state);
    x += state_w + gap;
    bmp_printf(tc_font, x, y, "%s", tc);
}

static void vo70_draw_top(void)
{
    int y = get_ml_topbar_pos();
    if (vo70_drawn && y != vo70_drawn_y)
        bmp_fill(COLOR_EMPTY, 0, vo70_drawn_y, VO70_W, VO70_BAR_H);

    vo70_update_recording_clock();
    bmp_fill(COLOR_BLACK, 0, y, VO70_W, VO70_BAR_H);
    vo70_draw_vu(y);
    vo70_draw_status(y);

    uint32_t raw_font = FONT(FONT_MED_LARGE, COLOR_WHITE, COLOR_BLACK);
    int raw_w = bmp_string_width(raw_font, "RAW");
    int raw_x = VO70_W - 12 - raw_w;
    int raw_y = y + (VO70_BAR_H - fontspec_font(raw_font)->height) / 2;
    bmp_printf(raw_font, raw_x, raw_y, "RAW");

    int info_x = raw_x - 12;
    #ifdef EFIC_CELSIUS
    int temp = EFIC_CELSIUS;
    /* Always show the live EFIC temperature left of RAW.  It is useful for
     * monitoring heat even below the original 50 C warning threshold. */
    char tbuf[8];
    snprintf(tbuf, sizeof(tbuf), "%d"SYM_DEGREE"C", temp);
    uint32_t tf = FONT(FONT_MED,
                       temp >= 60 ? COLOR_RED :
                       temp >= 50 ? COLOR_ORANGE : COLOR_WHITE,
                       COLOR_BLACK);
    int tw = bmp_string_width(tf, tbuf);
    info_x -= tw;
    bmp_printf(tf, info_x,
               y + (VO70_BAR_H - fontspec_font(tf)->height) / 2,
               "%s", tbuf);
    info_x -= 12;
    #endif

    if (vo70_write_speed_x100 >= 0)
    {
        int speed = vo70_write_speed_x100;
        char sbuf[20];
        snprintf(sbuf, sizeof(sbuf), "%d.%dMB/s", speed / 100, (speed / 10) % 10);
        uint32_t sf = FONT(FONT_MED,
                           vo70_write_speed_fits ? COLOR_GREEN1 : COLOR_ORANGE,
                           COLOR_BLACK);
        info_x -= bmp_string_width(sf, sbuf);
        bmp_printf(sf, info_x,
                   y + (VO70_BAR_H - fontspec_font(sf)->height) / 2,
                   "%s", sbuf);
    }

    vo70_drawn = 1;
    vo70_drawn_y = y;
}

int videoos_hud_70d_redraw(int top, int bottom)
{
    if (!top || bottom)
        return 0;

    if (vo70_active())
    {
        vo70_draw_top();
        return 1;
    }

    if (vo70_drawn)
    {
        bmp_fill(COLOR_EMPTY, 0, vo70_drawn_y, VO70_W, VO70_BAR_H);
        vo70_drawn = 0;
    }
    if (!RECORDING)
    {
        vo70_prev_recording = 0;
        vo70_rec_start_ms = 0;
    }
    return 0;
}

#else

int videoos_hud_70d_redraw(int top, int bottom)
{
    (void)top;
    (void)bottom;
    return 0;
}

void videoos_hud_70d_write_speed_update(int speed_x100, int fits)
{
    (void)speed_x100;
    (void)fits;
}

#endif
