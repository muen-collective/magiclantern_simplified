/**
 * Host (PC) test for the lvgl_ui module.
 *
 * Builds lvgl_menu.c, lvgl_port.c and LVGL for the host, against
 * small stubs of the ML headers (stub/) and a fake menu.c (below),
 * then drives the renderer through the same calls the real menu.c
 * makes, and saves the 8-bit ML screen buffer as PPM, using the
 * palette from src/bmp.c.
 *
 * This checks layout, palette use and redraw logic without a cam or
 * qemu.  It does not check anything ARM, cam or DryOS specific:
 * module loading, Thumb interworking, speed on a real CPU.
 */

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include <dryos.h>
#include <bmp.h>
#include <menu.h>
#include <module.h>
#include <property.h>
#include "../lvgl_prof.h"
#include "../canon_menu.h"
#include "canon_menu_data.h"
#include "canon_i18n.h"

#define SCREEN_W 720
#define SCREEN_H 480

// Animation timing, keep in sync with lvgl_menu.c
#define HELP_HOLD_MS 2500
#define HIGHLIGHT_MS 120

// Copy of indexed2rgbLUT[] from src/bmp.c, used to write the PPMs
static const uint32_t ml_lut[80] = {
    0x00000000, 0xffebebeb, 0xff000000, 0x00000000, 0xffa33800, // 0
    0xff20bbd9, 0xff009900, 0xff01ad01, 0xffea0001, 0xff0042d4, // 5
    0xffb9bb8c, 0xff1c237e, 0xffc80000, 0xff0000a8, 0xffc9009a, // 10
    0xffd1c000, 0xffe800e8, 0xffd95e4c, 0xff003e4b, 0xffe76d00, // 15
    0xffe800e8, 0xffe800e8, 0xffe800e8, 0xffe800e8, 0xffe800e8, // 20
    0xffe800e8, 0xffe800e8, 0xffe800e8, 0xffe800e8, 0xffe800e8, // 25
    0xffe800e8, 0xffe800e8, 0xffe800e8, 0xffe800e8, 0xffe800e8, // 30
    0xffe800e8, 0xffe800e8, 0xffe800e8, 0xff090909, 0xff121212, // 35
    0xff1b1b1b, 0xff242424, 0xff292929, 0xff2e2e2e, 0xff323232, // 40
    0xff373737, 0xff3b3b3b, 0xff404040, 0xff454545, 0xff494949, // 45
    0xff525252, 0xff5c5c5c, 0xff656565, 0xff6e6e6e, 0xff757575, // 50
    0xff777777, 0xff7c7c7c, 0xff818181, 0xff858585, 0xff8a8a8a, // 55
    0xff8e8e8e, 0xff939393, 0xff989898, 0xff9c9c9c, 0xffa1a1a1, // 60
    0xffa5a5a5, 0xffaaaaaa, 0xffafafaf, 0xffb3b3b3, 0xffb8b8b8, // 65
    0xffbcbcbc, 0xffc1c1c1, 0xffc6c6c6, 0xffcacaca, 0xffcfcfcf, // 70
    0xffd3d3d3, 0xffd8d8d8, 0xffdddddd, 0xffe1e1e1, 0xffe6e6e6  // 75
};

// The ML bitmap buffer: BMPPITCH wide, like the real one
static uint8_t vram[BMPPITCH * SCREEN_H];

// ---- stubs for core functions the module uses ----

// Canon's idle (back) buffer on Digic 4 / 5
static uint8_t vram_idle[BMPPITCH * SCREEN_H];

uint8_t *bmp_vram(void)
{
    return vram;
}

uint8_t *bmp_vram_real(void)
{
    return vram;
}

uint8_t *bmp_vram_idle(void)
{
    return vram_idle;
}

// Font slots as rbf_font.c keeps them: a glyph backend per slot (set
// by lvgl_font.c), widths, and the slot height (the RBF font's).
static const int slot_height[5] = { 12, 20, 23, 28, 32 };
static struct
{
    const struct font_glyph_backend *backend;
    void *data;
    uint8_t width[256];
} slots[5];

int font_set_glyph_backend(uint32_t fontspec, const struct font_glyph_backend *backend,
                           void *data, const uint8_t *widths)
{
    int id = FONT_ID(fontspec);
    if (id >= 5)
        return -1;
    slots[id].backend = backend;
    slots[id].data = data;
    if (widths != NULL)
        memcpy(slots[id].width, widths, 256);
    return 0;
}

// Like rbf_draw_string_simple(): one cell per character, no wrapping.
// Returns the width drawn.
static int draw_text(uint32_t fontspec, int x, int y, const char *s)
{
    int id = FONT_ID(fontspec);
    if (slots[id].backend == NULL)
        return 0;
    int x0 = x;
    for (; *s; s++)
    {
        uint8_t ch = *s;
        slots[id].backend->draw_glyph(slots[id].data, x, y, ch, slots[id].width[ch],
                                      slot_height[id], fontspec);
        x += slots[id].width[ch];
    }
    return x - x0;
}

// HOST_DOUBLE_BUFFERED=1 in the environment: menu.c says the cam
// double buffers (Digic 4 / 5), like DOUBLE_BUFFERING in menu.c
static int host_double_buffered = 0;

// HOST_LOW_RES=1: a ~320x240 LCD cam (CONFIG_LOW_RESOLUTION_DISPLAY,
// 1100D), the module picks a larger font
static int host_low_res = 0;

// >= 0: fake time for get_ms_clock(), to test time based behaviour
static int fake_ms = -1;

int get_ms_clock(void)
{
    if (fake_ms >= 0)
        return fake_ms;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

#ifdef LVGL_UI_PROFILE
// lvgl_prof.c's view of other tasks: there are none here
#include <tskmon.h>
int tskmon_update_loads(taskload_t *task_loads)
{
    memset(task_loads, 0, TSKMON_MAX_TASKS * sizeof(*task_loads));
    return 0;
}

int get_current_task_id(void)
{
    return 1;
}

const char *get_task_name_from_id(int id)
{
    return "?";
}
#endif

uint64_t get_us_clock(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

// The module's stats log goes to <out dir>/LVGL_UI.LOG
static const char *out_dir = ".";

FILE *FIO_CreateFileOrAppend(const char *name)
{
    char path[512];
    const char *base = strrchr(name, '/');
    snprintf(path, sizeof(path), "%s/%s", out_dir, base ? base + 1 : name);
    return fopen(path, "ab");
}

int FIO_WriteFile(FILE *stream, const void *ptr, size_t count)
{
    return fwrite(ptr, 1, count, stream);
}

void FIO_CloseFile(FILE *stream)
{
    fclose(stream);
}

struct semaphore { int count; };
static struct semaphore host_sem;

struct semaphore *create_named_semaphore(const char *name, int initial)
{
    (void)name;
    host_sem.count = initial;
    return &host_sem;
}

int take_semaphore(struct semaphore *sem, int timeout)
{
    (void)timeout;
    if (sem->count != 1)
    {
        printf("FAIL: semaphore taken twice\n");
        exit(1);
    }
    sem->count = 0;
    return 0;
}

int give_semaphore(struct semaphore *sem)
{
    sem->count = 1;
    return 0;
}

static int asserts_seen = 0;

void DryosDebugMsg(int class, int level, const char *fmt, ...)
{
    (void)class;
    (void)level;
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    if (strstr(fmt, "assert"))
        asserts_seen++;
}

// ---- fake menu.c ----

// What a real update() callback would put in menu_display_info
struct fake_info
{
    const char *value;
    int enabled;
    int warning_level;
    const char *warning;
    const char *rinfo;
    int custom_drawing;
    const struct menu_text_page *page; // with CUSTOM_DRAW_THIS_MENU
    int choice;          // current index into entry->choices
};

static struct menu_renderer *renderer = NULL;
static struct menu_view_state view;
static int gui_stop_menu_calls;
int video_mode_fps = 24;
int __recording = 0;
int __recording_custom = 0;
static unsigned char host_video_mode[20] = { 0, 0, 24 };
void canon_menu_video_mode_update(const void *buf, unsigned len);

int prop_request_change_wait(unsigned property, const void *addr, size_t len, int timeout)
{
    if (property != PROP_VIDEO_MODE || addr == NULL || len < 3 || len > sizeof(host_video_mode))
        return 0;
    memcpy(host_video_mode, addr, len);
    video_mode_fps = host_video_mode[2];
    canon_menu_video_mode_update(host_video_mode, sizeof(host_video_mode));
    return 1;
}

void gui_stop_menu(void)
{
    gui_stop_menu_calls++;
}

int menu_renderer_register(struct menu_renderer *r)
{
    renderer = r;
    return 0;
}

void menu_renderer_unregister(struct menu_renderer *r)
{
    if (renderer == r)
        renderer = NULL;
}

static void press_key_n(enum menu_renderer_key key, int n)
{
    for (int i = 0; i < n; i++)
        renderer->key(key);
}

/*
 * From the freshly opened top-icon row on Recording page 1:
 * Down -> numbered page row, Right x page, Down -> first setting row.
 */
static void canon_focus_page_from_top(int page)
{
    renderer->key(MENU_RENDERER_KEY_DOWN);
    press_key_n(MENU_RENDERER_KEY_RIGHT, page);
    renderer->key(MENU_RENDERER_KEY_DOWN);
}

static void canon_focus_row_from_top(int page, int row_offset)
{
    canon_focus_page_from_top(page);
    press_key_n(MENU_RENDERER_KEY_DOWN, row_offset);
}

void menu_get_view_state(struct menu_view_state *state)
{
    *state = view;
}

int menu_entry_is_visible(struct menu_entry *entry)
{
    return !entry->shidden;
}

void menu_get_entry_display_info(struct menu_entry *entry,
                                 struct menu_display_info *info)
{
    // Like menu.c: static buffers, overwritten by the next call
    static char name[MENU_MAX_NAME_LEN];
    static char value[MENU_MAX_VALUE_LEN];
    static char help[MENU_MAX_HELP_LEN];
    static char warning[MENU_MAX_WARNING_LEN];
    static char rinfo[MENU_MAX_RINFO_LEN];
    struct fake_info *f = entry->priv;

    memset(info, 0, sizeof(*info));
    info->name = name;
    info->value = value;
    info->help = help;
    info->warning = warning;
    info->rinfo = rinfo;
    snprintf(rinfo, sizeof(rinfo), "%s", f && f->rinfo ? f->rinfo : "");
    snprintf(name, sizeof(name), "%s", entry->name);
    snprintf(value, sizeof(value), "%s", f && f->value ? f->value : "");
    help[0] = '\0'; // only MENU_SET_HELP() fills this
    snprintf(warning, sizeof(warning), "%s", f && f->warning ? f->warning : "");
    info->enabled = f ? f->enabled : 0;
    info->warning_level = f ? f->warning_level : MENU_WARN_NONE;
    info->custom_drawing = f ? f->custom_drawing : CUSTOM_DRAW_DISABLE;
    info->page = f ? f->page : NULL;
}

// Simplified: the real one also picks per-choice lines and lists
// choices, which needs more of menu.c than we fake here.
void menu_get_entry_help(struct menu_entry *entry,
                         struct menu_display_info *info,
                         char *help1, char *help2)
{
    snprintf(help1, MENU_MAX_HELP_LEN, "%s", entry->help ? entry->help : "");
    snprintf(help2, MENU_MAX_HELP_LEN, "%s", entry->help2 ? entry->help2 : "");
}

// Simplified: only entries with a choices[] list
int menu_get_entry_choices(struct menu_entry *entry, int *selected)
{
    struct fake_info *f = entry->priv;
    if (entry->choices == NULL || f == NULL)
        return 0;
    *selected = f->choice;
    return entry->max - entry->min + 1;
}

void menu_get_choice_string(struct menu_entry *entry, int index, char *buf, int len)
{
    snprintf(buf, len, "%s", entry->choices[index]);
}

// ---- a menu tree that looks like ML's ----

#define MAX_ENTRIES 24

struct fake_menu
{
    struct menu menu;
    struct menu_entry entries[MAX_ENTRIES];
    struct fake_info infos[MAX_ENTRIES];
    int n;
};

static struct fake_menu menus[16];
static int n_menus = 0;

static struct fake_menu *add_menu(const char *name, int submenu)
{
    struct fake_menu *m = &menus[n_menus++];
    m->menu.name = name;
    m->menu.icon = submenu ? ICON_ML_SUBMENU : 0;
    if (!submenu)
    {
        // link top level menus, like menu_add() does
        for (int i = n_menus - 2; i >= 0; i--)
        {
            if (menus[i].menu.icon != ICON_ML_SUBMENU)
            {
                menus[i].menu.next = &m->menu;
                m->menu.prev = &menus[i].menu;
                break;
            }
        }
    }
    return m;
}

static struct menu_entry *add_entry(struct fake_menu *m, const char *name,
                                    const char *value, int enabled,
                                    const char *help)
{
    int i = m->n++;
    struct menu_entry *e = &m->entries[i];
    e->name = name;
    e->help = help;
    e->priv = &m->infos[i];
    e->parent_menu = &m->menu;
    m->infos[i].value = value;
    m->infos[i].enabled = enabled;
    if (i == 0)
        m->menu.children = e;
    else
    {
        m->entries[i - 1].next = e;
        e->prev = &m->entries[i - 1];
    }
    return e;
}

static void select_entry(struct fake_menu *m, int index)
{
    for (int i = 0; i < m->n; i++)
        m->entries[i].selected = (i == index);
}

static struct fake_menu *m_audio, *m_expo, *m_overlay, *m_movie, *m_shoot;
static struct fake_menu *m_focus, *m_display, *m_prefs, *m_debug, *m_modules;
static struct fake_menu *m_help, *m_empty, *m_sub_zebras, *m_file_man;
static struct fake_menu *m_sub_about;

// Like a module's About page (module.c): longer than the screen
static const struct menu_text_page about_page = {
    .title = "Dual ISO",
    .body = "Dynamic range improvement by using two ISOs in one picture. "
            "Half of the sensor lines are read at one ISO, the other half "
            "at another one, so the bright parts of the scene come from "
            "the low ISO lines and the dark ones from the high ISO lines.\n\n"
            "The pictures must be post-processed on a computer: the lines "
            "are interpolated and blended back into one image, with a "
            "wider dynamic range than either ISO alone gives.  Fine detail "
            "and aliasing suffer a little, mostly in the highlights and "
            "deep shadows, where only half of the lines carry information.\n\n"
            "Works for photos and for raw video.  Set the second ISO in "
            "the submenu; the difference between the two decides the "
            "extra range.  Two stops are a safe start, more needs care "
            "with the transition between the two exposures.\n\n"
            "For video, use a fast card and check that the raw buffer is "
            "filling steadily before recording a long take.  Start with "
            "14-bit lossless, then compare against 12-bit if the card or "
            "buffer complains; this extra paragraph keeps the About page "
            "scroll test meaningful with the condensed UI font.",
    .footer = "Author: example\nLicense: GPL\n"
              "Built on 2026-11-30 by host_test.",
};

static void build_menus(void)
{
    m_audio = add_menu("Audio", 0);
    add_entry(m_audio, "Analog Gain", "0 dB", 0, "Gain applied to both inputs in analog domain.");
    add_entry(m_audio, "Headphone Mon.", "OFF", 0, "Monitoring via A/V connector.");

    m_expo = add_menu("Expo", 0);
    add_entry(m_expo, "WhiteBalance", "Auto", 0, "Adjust Kelvin white balance and GM/BA WBShift.");
    add_entry(m_expo, "ISO", "Auto", 0, "Adjust and fine-tune ISO.");
    add_entry(m_expo, "Shutter", "1/50, 216 deg", 1,
              "Length of each frame, no gaps. The LCD shows the composite after every frame.");
    m_expo->entries[2].help2 = "ISO and aperture: set them on the camera (Movie M); they stay fixed.";
    m_expo->infos[2].rinfo = "ISO 100 f/5.6"; // seen wrapping on a cam
    add_entry(m_expo, "Aperture", "f/2.8", 1, "Adjust aperture.");
    m_expo->infos[3].rinfo = "Av3.0";

    m_overlay = add_menu("Overlay", 0);
    struct menu_entry *e;
    e = add_entry(m_overlay, "Global Draw", "Allow, cfg 1", 1, "Enable/disable ML overlay graphics.");
    e->help2 = "Press INFO to switch between overlay presets.";
    e = add_entry(m_overlay, "Zebras", "Luma, 5..95%", 1, "Zebra stripes: show overexposed or underexposed areas.");
    e->children = (struct menu_entry *)1; // has a submenu
    e = add_entry(m_overlay, "Focus Peak", "OFF", 0, "Show which parts of the image are in focus.");
    e->children = (struct menu_entry *)1;
    e = add_entry(m_overlay, "Magic Zoom", "", 0, "Zoom box for checking focus.");
    e->children = (struct menu_entry *)1;
    e = add_entry(m_overlay, "Cropmarks", "OFF", 0, "Cropmarks or custom grids for framing.");
    m_overlay->infos[4].warning_level = MENU_WARN_ADVICE;
    m_overlay->infos[4].warning = "No cropmarks found on card: ML/CROPMKS";
    e = add_entry(m_overlay, "Ghost image", "OFF", 0, "Shows a transparent overlay of a previous image.");
    e = add_entry(m_overlay, "Spotmeter", "45" SYM_DEGREE " 12" SYM_MICRO "s " SYM_TIMES "2 " SYM_WARNING, 1, "Exposure aid: display brightness from a small spot.");
    e = add_entry(m_overlay, "False color", "OFF", 0, "Exposure aid: each brightness level is color-coded.");
    m_overlay->infos[7].warning_level = MENU_WARN_NOT_WORKING;
    m_overlay->infos[7].warning = "This feature only works in LiveView.";
    e = add_entry(m_overlay, "Histogram", "RAW RGB, Log", 1, "Exposure aid: shows the distribution of brightness levels.");
    e = add_entry(m_overlay, "Waveform", "OFF", 0, "Exposure aid: useful for checking overall brightness.");
    e = add_entry(m_overlay, "Vectorscope", "OFF", 0, "Shows color distribution as U-V plot.");
    (void)e;

    m_movie = add_menu("Movie", 0);
    add_entry(m_movie, "RAW video", "ON, 1920x1080", 1, "Record 14-bit RAW video.");
    add_entry(m_movie, "Bit Rate", "CBR 1.0x", 0, "Change H.264 bitrate.");
    add_entry(m_movie, "FPS override", "OFF", 0, "Changes FPS.");

    m_shoot = add_menu("Shoot", 0);
    add_entry(m_shoot, "Advanced Bracket", "OFF", 0, "Exposure bracketing.");
    add_entry(m_shoot, "Intervalometer", "OFF", 0, "Take pictures at fixed intervals.");

    m_focus = add_menu("Focus", 0);
    add_entry(m_focus, "Trap Focus", "OFF", 0, "Takes a picture when the subject comes into focus.");

    m_display = add_menu("Display", 0);
    add_entry(m_display, "LV brightness", "Normal", 0, "LiveView display brightness.");

    m_prefs = add_menu("Prefs", 0);
    add_entry(m_prefs, "Config files", "", 0, "Config auto save, manual save, restore defaults...");

    m_debug = add_menu("Debug", 0);
    static char names[20][32];
    static char values[20][16];
    for (int i = 0; i < 20; i++)
    {
        snprintf(names[i], sizeof(names[i]), "Debug option %d", i + 1);
        snprintf(values[i], sizeof(values[i]), "%d", i * 37);
        add_entry(m_debug, names[i], values[i], i % 3 == 0, "A long list, to check scrolling.");
    }
    // a long choices list, to check the pick list window
    static char fps_names[25][8];
    static const char *fps_choices[25];
    for (int i = 0; i < 25; i++)
    {
        snprintf(fps_names[i], sizeof(fps_names[i]), "%d fps", i + 1);
        fps_choices[i] = fps_names[i];
    }
    m_debug->entries[4].choices = fps_choices;
    m_debug->entries[4].max = 24;
    m_debug->infos[4].choice = 17;
    m_debug->infos[4].value = "18 fps";

    m_modules = add_menu("Modules", 0);
    add_entry(m_modules, "mlv_lite", "Loaded", 1, "Module mlv_lite: 14-bit RAW video recorder.");

    m_help = add_menu("Help", 0);
    add_entry(m_help, "About Magic Lantern", "", 0, "Version info.");

    // empty top level menu: must not appear as a tab
    m_empty = add_menu("Empty", 0);
    e = add_entry(m_empty, "hidden", "", 0, "");
    e->shidden = 1;

    m_sub_zebras = add_menu("Zebras", 1);
    e = add_entry(m_sub_zebras, "Color space", "Luma", 0, "Luma: zebras are computed from Y channel only.");
    static const char *zebra_spaces[] = { "Luma", "RGB", "Luma Fast" };
    e->choices = zebra_spaces;
    e->max = 2;
    add_entry(m_sub_zebras, "Underexposure", "5%", 1, "Underexposure threshold.");
    add_entry(m_sub_zebras, "Overexposure", "95%", 1, "Overexposure threshold.");
    add_entry(m_sub_zebras, "When recording", "Show", 0, "You can hide zebras when recording.");

    m_sub_about = add_menu("Module", 1); // as in module.c
    add_entry(m_sub_about, "Module info", "", 0, "");
    m_sub_about->infos[0].custom_drawing = CUSTOM_DRAW_THIS_MENU;
    m_sub_about->infos[0].page = &about_page;

    m_file_man = add_menu("File Manager", 0);
    add_entry(m_file_man, "A:/DCIM", "", 0, "");
    m_file_man->infos[0].custom_drawing = CUSTOM_DRAW_THIS_MENU;

    for (int i = 0; i < n_menus; i++)
        select_entry(&menus[i], 0);
}

static void set_view(struct fake_menu *selected, struct fake_menu *submenu,
                     int edit_mode)
{
    for (int i = 0; i < n_menus; i++)
        menus[i].menu.selected = (&menus[i] == selected);
    memset(&view, 0, sizeof(view));
    view.double_buffered = host_double_buffered;
    view.low_res_display = host_low_res;
    view.root = &menus[0].menu;
    view.selected_menu = &selected->menu;
    view.submenu = submenu ? &submenu->menu : NULL;
    view.submenu_level = submenu ? 1 : 0;
    view.edit_mode = edit_mode;
}

// The real menu.c uses this when the renderer opens and lands on the
// Movie top-level menu for the Canon-style screen.
void select_menu_by_name(char *name, const char *entry_name)
{
    (void)entry_name;
    for (int i = 0; i < n_menus; i++)
    {
        int selected = (strcmp(menus[i].menu.name, name) == 0);
        menus[i].menu.selected = selected;
        if (selected)
        {
            view.selected_menu = &menus[i].menu;
            view.submenu = NULL;
            view.submenu_level = 0;
            view.edit_mode = 0;
        }
    }
}

/* Host-only stand-ins for menu.c's script value API.  They record the real
 * RAW and Overlay settings our Canon UI pushes through the supported API. */
static int host_real_aspect = -1, host_real_format = -1, host_real_preview = -1, host_real_raw = -1;
static int host_overlay_global_draw = 3, host_overlay_zebras = 0;
static int host_overlay_zebra_over = 99, host_overlay_zebra_under = 0;
static int host_overlay_zebra_space = 0, host_overlay_zebra_rec = 0;
static int host_overlay_focus_peak = 0, host_overlay_focus_threshold = 5;
static int host_overlay_magic_zoom = 0, host_overlay_ghost = 0, host_overlay_level = 0;
static int host_overlay_false_color = 0, host_overlay_histogram = 0, host_overlay_histogram_type = 0;
static int host_overlay_waveform = 0, host_overlay_waveform_size = 0;
static int host_overlay_vectorscope = 0, host_overlay_spotmeter = 0;
static int host_crop_enabled = 0, host_crop_photo = 0, host_crop_play = 0;
static int host_crop_bitmap = 0;
static int host_rec_notify = 1;
static int host_shutter_finetune = 0;
static int host_sd_overclock = 1;       /* persisted sd_clock setting: 160 MHz */
static int host_sd_access_mode = 1;      /* SDR104 */
static int host_config_saves = 0;

int get_config_var(const char *name)
{
    if (strcmp(name, "sd.sd_overclock") == 0) return host_sd_overclock;
    if (strcmp(name, "sd.sd_access_mode") == 0) return host_sd_access_mode;
    return 0;
}

int set_config_var(const char *name, int value)
{
    if (strcmp(name, "sd.sd_overclock") == 0 && value >= 0 && value <= 3)
    {
        host_sd_overclock = value;
        return 1;
    }
    if (strcmp(name, "sd.sd_access_mode") == 0 && value >= 0 && value <= 1)
    {
        host_sd_access_mode = value;
        return 1;
    }
    return 0;
}

void config_save(void)
{
    host_config_saves++;
}

int menu_set_value_from_script(const char *menu, const char *entry, int value)
{
    if (strcmp(menu, "RAW video") == 0 && strcmp(entry, "Aspect ratio") == 0) host_real_aspect = value;
    else if (strcmp(menu, "RAW video") == 0 && strcmp(entry, "Data format") == 0) host_real_format = value;
    else if (strcmp(menu, "RAW video") == 0 && strcmp(entry, "Preview") == 0) host_real_preview = value;
    else if (strcmp(menu, "Movie") == 0 && strcmp(entry, "RAW video") == 0) host_real_raw = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Global Draw") == 0) host_overlay_global_draw = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Zebras") == 0) host_overlay_zebras = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Focus Peak") == 0) host_overlay_focus_peak = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Magic Zoom") == 0) host_overlay_magic_zoom = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Ghost image") == 0) host_overlay_ghost = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Level Indicator") == 0) host_overlay_level = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "False color") == 0) host_overlay_false_color = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Histogram") == 0) host_overlay_histogram = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Waveform") == 0) host_overlay_waveform = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Vectorscope") == 0) host_overlay_vectorscope = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Spotmeter") == 0) host_overlay_spotmeter = value;
    else if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "Overexposure") == 0) host_overlay_zebra_over = value;
    else if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "Underexposure") == 0) host_overlay_zebra_under = value;
    else if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "Color Space") == 0) host_overlay_zebra_space = value;
    else if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "When recording") == 0) host_overlay_zebra_rec = value;
    else if (strcmp(menu, "Focus Peak") == 0 && strcmp(entry, "Threshold") == 0) host_overlay_focus_threshold = value;
    else if (strcmp(menu, "Histogram") == 0 && strcmp(entry, "Histogram type") == 0) host_overlay_histogram_type = value;
    else if (strcmp(menu, "Waveform") == 0 && strcmp(entry, "Waveform Size") == 0) host_overlay_waveform_size = value;
    else if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Cropmarks") == 0) host_crop_enabled = value;
    else if (strcmp(menu, "Cropmarks") == 0 && strcmp(entry, "Show in photo mode") == 0) host_crop_photo = value;
    else if (strcmp(menu, "Cropmarks") == 0 && strcmp(entry, "Show in PLAY mode") == 0) host_crop_play = value;
    else if (strcmp(menu, "Movie") == 0 && strcmp(entry, "REC/STBY notify") == 0) host_rec_notify = value;
    else if (strcmp(menu, "Image Fine-tuning") == 0 && strcmp(entry, "Shutter fine-tuning") == 0) host_shutter_finetune = value;
    printf("  real menu.set(%s -> %s) = %d\n", menu, entry, value);
    return 1;
}

int menu_set_str_value_from_script(const char *menu, const char *entry, char *value, int value_int)
{
    static const char *const files[5] =
        { "Academy.bmp", "Cinemascope.bmp", "Square.bmp", "Vertical.bmp", "Widescreen.bmp" };
    if (strcmp(menu, "Cropmarks") == 0 && strcmp(entry, "Bitmap") == 0)
    {
        for (int i = 0; i < 5; i++)
            if (strcmp(value, files[i]) == 0)
            {
                host_crop_bitmap = i;
                printf("  real menu.set(Cropmarks -> Bitmap) = %s\n", value);
                return 1;
            }
        return 0;
    }
    (void)value_int;
    return 0;
}

int menu_get_value_from_script(const char *menu, const char *entry)
{
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Global Draw") == 0) return host_overlay_global_draw;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Zebras") == 0) return host_overlay_zebras;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Focus Peak") == 0) return host_overlay_focus_peak;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Magic Zoom") == 0) return host_overlay_magic_zoom;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Ghost image") == 0) return host_overlay_ghost;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Level Indicator") == 0) return host_overlay_level;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "False color") == 0) return host_overlay_false_color;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Histogram") == 0) return host_overlay_histogram;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Waveform") == 0) return host_overlay_waveform;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Vectorscope") == 0) return host_overlay_vectorscope;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Spotmeter") == 0) return host_overlay_spotmeter;
    if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "Overexposure") == 0) return host_overlay_zebra_over;
    if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "Underexposure") == 0) return host_overlay_zebra_under;
    if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "Color Space") == 0) return host_overlay_zebra_space;
    if (strcmp(menu, "Zebras") == 0 && strcmp(entry, "When recording") == 0) return host_overlay_zebra_rec;
    if (strcmp(menu, "Focus Peak") == 0 && strcmp(entry, "Threshold") == 0) return host_overlay_focus_threshold;
    if (strcmp(menu, "Histogram") == 0 && strcmp(entry, "Histogram type") == 0) return host_overlay_histogram_type;
    if (strcmp(menu, "Waveform") == 0 && strcmp(entry, "Waveform Size") == 0) return host_overlay_waveform_size;
    if (strcmp(menu, "Overlay") == 0 && strcmp(entry, "Cropmarks") == 0) return host_crop_enabled;
    if (strcmp(menu, "Cropmarks") == 0 && strcmp(entry, "Bitmap") == 0) return host_crop_bitmap;
    if (strcmp(menu, "Cropmarks") == 0 && strcmp(entry, "Show in photo mode") == 0) return host_crop_photo;
    if (strcmp(menu, "Cropmarks") == 0 && strcmp(entry, "Show in PLAY mode") == 0) return host_crop_play;
    if (strcmp(menu, "Movie") == 0 && strcmp(entry, "REC/STBY notify") == 0) return host_rec_notify;
    if (strcmp(menu, "Image Fine-tuning") == 0 && strcmp(entry, "Shutter fine-tuning") == 0) return host_shutter_finetune;
    return -1;
}

/*
 * 70D 24p sample from stock fps-engio.c: timer A = 0x2bb -> TG_FREQ_SHUTTER
 * = 45,779,685 Hz.  A 1/50 shutter is timer 916 (20,009 us in stock's integer
 * conversion).  Fine-tuning adds the offset to that FRAME_SHUTTER_TIMER.
 */
int get_current_shutter_reciprocal_x1000(void)
{
    return 48194; /* stock 70D APEX fallback for raw_shutter 101 (1/50) */
}

int shutter_finetune_get_adjusted_timer(void)
{
    return 916 + host_shutter_finetune;
}

int get_shutter_speed_us_from_timer(int timer)
{
    return timer * 1000000 / 45779;
}

// ---- checks and output ----

static int failures = 0;

static void save_ppm(const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (f == NULL)
    {
        printf("FAIL: can't write %s\n", path);
        failures++;
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    for (int y = 0; y < SCREEN_H; y++)
    {
        for (int x = 0; x < SCREEN_W; x++)
        {
            uint8_t i = vram[y * BMPPITCH + x];
            uint32_t c = i < COUNT(ml_lut) ? ml_lut[i] : 0xffe800e8;
            fputc((c >> 16) & 0xff, f);
            fputc((c >> 8) & 0xff, f);
            fputc(c & 0xff, f);
        }
    }
    fclose(f);
}

// Every pixel must be an index that is stable on all cams; see
// ml_palette[] in lvgl_port.c for which those are.
// allow_transparent: index 0 (LiveView showing through) is fine too
static void check_palette_ex(const char *name, int allow_transparent)
{
    int bad = 0;
    int first_bad = -1;
    for (int y = 0; y < SCREEN_H; y++)
    {
        for (int x = 0; x < SCREEN_W; x++)
        {
            uint8_t i = vram[y * BMPPITCH + x];
            int ok = (i == 1 || i == 2 || (i >= 4 && i <= 0x13 && i != 0x10)
                      || (i >= 0x26 && i <= 0x4f) || (allow_transparent && i == 0));
            if (!ok)
            {
                if (first_bad < 0)
                    first_bad = i;
                bad++;
            }
        }
    }
    if (bad)
    {
        printf("FAIL: %s: %d pixels with unstable palette index (first 0x%02x)\n",
               name, bad, first_bad);
        failures++;
    }
    // the area beyond 720 in each line must never be touched
    for (int y = 0; y < SCREEN_H; y++)
    {
        for (int x = SCREEN_W; x < BMPPITCH; x++)
        {
            if (vram[y * BMPPITCH + x] != 0xee)
            {
                printf("FAIL: %s: wrote outside 720 px at %d,%d\n", name, x, y);
                failures++;
                return;
            }
        }
    }
}

static void check_palette(const char *name)
{
    check_palette_ex(name, 0);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static uint8_t prev_vram[sizeof(vram)];

// One frame, as menu_redraw_do() would ask for it.  Returns the
// renderer's return value: 0 = drawn by LVGL, non-zero = classic.
static int frame(const char *dir, const char *name, int full_redraw,
                 int expect_rc)
{
    memcpy(prev_vram, vram, sizeof(vram));
    double t0 = now_ms();
    int rc = renderer->redraw(full_redraw);
    double t1 = now_ms();

    int changed = 0;
    for (size_t i = 0; i < sizeof(vram); i++)
        changed += (vram[i] != prev_vram[i]);

    printf("%-22s rc=%d full=%d  %7.3f ms  %6d px changed\n",
           name, rc, full_redraw, t1 - t0, changed);
    if (rc != expect_rc)
    {
        printf("FAIL: %s: rc %d, expected %d\n", name, rc, expect_rc);
        failures++;
    }
    if (rc == 0)
    {
        // transparent: only with LiveView behind the menu
        check_palette_ex(name, view.lv_transparent_mode);
        save_ppm(dir, name);
    }
    return rc;
}

// An animation frame, as menu_redraw_task calls it when the wait
// from frame_delay() runs out with no redraw pending
// What LVGL marks for redrawing (lv_inv_area(), wrapped by the
// Makefile), and how much it renders, to see what invalidates more than
// what changes.  trace_inv: print each area; inv_px: their total.
static int trace_inv = 0;
static long inv_px = 0;
struct inv_area { int32_t x1, y1, x2, y2; }; // lv_area_t
void __real_lv_inv_area(void *disp, const struct inv_area *area);
void __wrap_lv_inv_area(void *disp, const struct inv_area *area)
{
    if (area != NULL)
    {
        int w = area->x2 - area->x1 + 1;
        int h = area->y2 - area->y1 + 1;
        inv_px += (long)w * h;
        if (trace_inv)
            printf("    inv %3d,%3d %3dx%3d\n", (int)area->x1, (int)area->y1, w, h);
    }
    __real_lv_inv_area(disp, area);
}

static void anim_frame(const char *dir, const char *name)
{
    memcpy(prev_vram, vram, sizeof(vram));
    double t0 = now_ms();
    int next = renderer->animate();
    double t1 = now_ms();
    int changed = 0;
    for (size_t i = 0; i < sizeof(vram); i++)
        changed += (vram[i] != prev_vram[i]);
    printf("%-22s anim, next %4d ms  %7.3f ms  %6d px changed\n",
           name, next, t1 - t0, changed);
    check_palette(name);
    save_ppm(dir, name);
}

extern host_module_info_t host_module_info;

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    out_dir = dir;
    const char *db = getenv("HOST_DOUBLE_BUFFERED");
    host_double_buffered = (db != NULL && db[0] == '1');
    const char *lr = getenv("HOST_LOW_RES");
    host_low_res = (lr != NULL && lr[0] == '1');

    // 0xee marks "never written"; it's not a valid index for us
    memset(vram, 0xee, sizeof(vram));

    canon_menu_video_mode_update(host_video_mode, sizeof(host_video_mode));
    build_menus();
    if (host_module_info.init() != 0 || renderer == NULL)
    {
        printf("FAIL: module init\n");
        return 1;
    }

    // menu_open(): open, then the first frame is a full redraw
    renderer->open();

    set_view(m_overlay, NULL, 0);
    frame(dir, "01_overlay", 1, 0);
    if (renderer->touch == NULL ||
        !renderer->touch(720 - 20, 22) ||
        gui_stop_menu_calls != 1 ||
        renderer->touch(300, 22) ||
        gui_stop_menu_calls != 1)
    {
        printf("FAIL: close button touch hit test\n");
        failures++;
    }

    // On 70D a tap reaches the renderer as Q/BACK. At the top level of the
    // simplified LVGL ML menu, BACK must close the whole settings UI.
    set_view(m_expo, NULL, 0);
    {
        int stops = gui_stop_menu_calls;
        if (!renderer->key(MENU_RENDERER_KEY_BACK) ||
            gui_stop_menu_calls != stops + 1)
        {
            printf("FAIL: top-level simplified ML menu BACK did not close\n");
            failures++;
        }
    }
    set_view(m_overlay, NULL, 0);
#ifdef LVGL_UI_PROFILE
    // what a full redraw costs (every menu open), without the first
    // time setup
    {
        char prof_buf[600];
        lvgl_prof_format(prof_buf, sizeof(prof_buf)); // clears
        double t0 = now_ms();
        for (int i = 0; i < 50; i++)
            renderer->redraw(1);
        double t1 = now_ms();
        lvgl_prof_format(prof_buf, sizeof(prof_buf));
        printf("full redraw x50: %.3f ms\n%s\n", t1 - t0, prof_buf);
    }
#endif
    // same state again: nothing should change
    frame(dir, "02_overlay_again", 0, 0);

    select_entry(m_overlay, 1);
    frame(dir, "03_overlay_down", 0, 0);

    select_entry(m_overlay, 4);
    frame(dir, "04_overlay_advice", 0, 0);

    select_entry(m_overlay, 7);
    frame(dir, "05_overlay_not_working", 0, 0);

    // audio meters cover the bottom: warning moves to line 1
    view.audio_meters = 1;
    frame(dir, "05b_audio_meters", 0, 0);
    view.audio_meters = 0;

    select_entry(m_overlay, 2);
    set_view(m_overlay, NULL, 1);
    frame(dir, "06_overlay_edit", 0, 0);

    set_view(m_overlay, m_sub_zebras, 0);
    select_entry(m_sub_zebras, 1);
    frame(dir, "07_submenu", 0, 0);

    set_view(m_overlay, m_sub_zebras, 1);
    frame(dir, "08_submenu_edit", 0, 0);

    set_view(m_debug, NULL, 0);
    select_entry(m_debug, 0);
    frame(dir, "09_debug_top", 0, 0);
    select_entry(m_debug, 12);
    frame(dir, "10_debug_scrolled", 0, 0);
    select_entry(m_debug, 19);
    frame(dir, "11_debug_bottom", 0, 0);

    set_view(m_help, NULL, 0);
    frame(dir, "12_last_tab", 0, 0);

    set_view(m_audio, NULL, 0);
    frame(dir, "13_first_tab", 0, 0);

    // long help (wraps to 2 lines) + help2, long rinfo; seen on a cam
    set_view(m_expo, NULL, 0);
    select_entry(m_expo, 2);
    frame(dir, "13b_long_help_rinfo", 0, 0);
    view.audio_meters = 1;
    frame(dir, "13c_long_help_meters", 0, 0);
    view.audio_meters = 0;

    // help scrolling: the help + help2 above don't fit in 3 lines
    // once there's a warning too; check the scroll position over time
    m_expo->infos[2].warning_level = MENU_WARN_NOT_WORKING;
    m_expo->infos[2].warning =
        "Shutter speed is automatic; cannot be adjusted manually in Movie mode. Choose a fixed shutter.";
    fake_ms = 100000;
    frame(dir, "13d_help_scroll_0s", 0, 0);     // text changed: top
    if (renderer->frame_delay() <= 0)
    {
        printf("FAIL: help scroll: no animation frame requested\n");
        failures++;
    }
    fake_ms += HELP_HOLD_MS + 500;
    anim_frame(dir, "13e_help_scroll_mid");     // part way down
    fake_ms += 10000;
    anim_frame(dir, "13f_help_scroll_bottom");  // held at the bottom
    m_expo->infos[2].warning_level = MENU_WARN_NONE;
    m_expo->infos[2].warning = NULL;

    // selection bar slides between rows, then animations stop
    select_entry(m_expo, 0);
    frame(dir, "13f2_fits_again", 0, 0);
    select_entry(m_expo, 1);
    frame(dir, "13f3_slide_start", 0, 0);
    fake_ms += HIGHLIGHT_MS / 2;
    anim_frame(dir, "13f4_slide_mid");
    fake_ms += HIGHLIGHT_MS;
    anim_frame(dir, "13f5_slide_end");
    if (renderer->frame_delay() > 0)
    {
        printf("FAIL: still asking for frames with nothing animating\n");
        failures++;
    }
    fake_ms = -1;
    select_entry(m_expo, 0);

    // pick lists in edit mode: short one, and a long one (windowed)
    set_view(m_overlay, m_sub_zebras, 1);
    select_entry(m_sub_zebras, 0);
    frame(dir, "13g_pick_short", 0, 0);
    set_view(m_debug, NULL, 1);
    select_entry(m_debug, 4);
    frame(dir, "13h_pick_long", 0, 0);
    set_view(m_debug, NULL, 0);
    frame(dir, "13i_pick_closed", 0, 0);
    select_entry(m_debug, 0);
    select_entry(m_sub_zebras, 1);

    // custom drawn menu: must hand the frame to classic
    set_view(m_file_man, NULL, 0);
    frame(dir, "14_file_man", 0, 1);

    // a page of text (module About page): drawn by us, the body scrolls
    // like the help, the footer stays at the bottom
    set_view(m_modules, m_sub_about, 0);
    fake_ms = 200000;
    frame(dir, "14b_about_page", 0, 0);
    if (renderer->frame_delay() <= 0)
    {
        printf("FAIL: about page: the long body doesn't scroll\n");
        failures++;
    }
    fake_ms += HELP_HOLD_MS + 4000;
    anim_frame(dir, "14c_about_scrolled");
    set_view(m_modules, NULL, 0);
    frame(dir, "14d_page_closed", 0, 0);
    if (renderer->frame_delay() > 0)
    {
        printf("FAIL: page closed, but still asking for frames\n");
        failures++;
    }
#ifdef LVGL_UI_PROFILE
    // what one scroll step of the page costs (1 px steps at 25 px/s)
    {
        set_view(m_modules, m_sub_about, 0);
        fake_ms = 400000;
        renderer->redraw(0);
        fake_ms += HELP_HOLD_MS + 200;
        renderer->animate();
        char prof_buf[600];
        lvgl_prof_format(prof_buf, sizeof(prof_buf)); // clears
        inv_px = 0;
        double t0 = now_ms();
        for (int i = 0; i < 20; i++)
        {
            fake_ms += 40;
            renderer->animate();
        }
        double t1 = now_ms();
        lvgl_prof_format(prof_buf, sizeof(prof_buf));
        printf("about page scroll, 20 frames: %.3f ms, %ld px invalidated\n%s\n",
               t1 - t0, inv_px, prof_buf);
        set_view(m_modules, NULL, 0);
        renderer->redraw(0);
    }
#endif
    fake_ms = -1;

    // LiveView transparent mode (ISO, WB...): only the selected entry,
    // as a card; the rest is transparent and left to others (zebras,
    // the histogram, ML's bars)
    set_view(m_expo, NULL, 0);
    select_entry(m_expo, 1);
    view.lv_transparent_mode = 1;
    frame(dir, "14e_lv_transparent", 0, 0);
    {
        // the card: rows with something drawn in the middle column
        int card_top = -1, card_bottom = -1, drawn = 0;
        for (int y = 0; y < SCREEN_H; y++)
        {
            for (int x = 0; x < SCREEN_W; x++)
                drawn += vram[y * BMPPITCH + x] != 0;
            if (vram[y * BMPPITCH + SCREEN_W / 2] != 0)
            {
                if (card_top < 0)
                    card_top = y;
                card_bottom = y;
            }
        }
        if (card_top < 0 || drawn > SCREEN_W * 2 * 40)
        {
            printf("FAIL: lv transparent: %d px drawn, card %d..%d\n",
                   drawn, card_top, card_bottom);
            failures++;
        }
        else
        {
            // others draw: zebras elsewhere must stay, scribbles over
            // the card must be undone
            static uint8_t card[sizeof(vram)];
            memcpy(card, vram, sizeof(vram));
            int zebra_y = card_bottom + 100;
            for (int y = zebra_y; y < zebra_y + 10; y++)
                memset(vram + y * BMPPITCH, 0x05, SCREEN_W);
            memcpy(card + zebra_y * BMPPITCH, vram + zebra_y * BMPPITCH, 10 * BMPPITCH);
            for (int y = card_top; y <= card_bottom; y++)
                memset(vram + y * BMPPITCH + 20, 0x05, SCREEN_W - 40);
            renderer->redraw(0);
            if (memcmp(card, vram, sizeof(vram)) != 0)
            {
                printf("FAIL: lv transparent: others' drawing wiped, or the card not restored\n");
                failures++;
            }
        }
    }
    m_expo->infos[1].warning_level = MENU_WARN_ADVICE;
    m_expo->infos[1].warning = "Auto ISO in movie mode: set a maximum in Canon menu.";
    frame(dir, "14f_lv_warning", 0, 0);
    m_expo->infos[1].warning_level = MENU_WARN_NONE;
    m_expo->infos[1].warning = NULL;
    view.lv_transparent_mode = 0;
    select_entry(m_expo, 0);
    frame(dir, "14g_lv_closed", 0, 0);
    for (int y = 0; y < SCREEN_H; y++)
    {
        if (memchr(vram + y * BMPPITCH, 0, SCREEN_W) != NULL)
        {
            printf("FAIL: lv transparent closed, still transparent at y %d\n", y);
            failures++;
            break;
        }
    }

    // The first-run warning: a page over the whole screen, no tabs; the
    // first key dismisses it and the menu comes back as it was
    {
        static uint8_t menu_vram[sizeof(vram)];
        memcpy(menu_vram, vram, sizeof(vram));
        static const struct menu_text_page first_run = {
            "Magic Lantern",
            "This is a development snapshot for testing purposes.\n\n"
            "Please report all bugs at www.magiclantern.fm.\n\n"
            "Be careful using it for production work.\n\n"
            "Enjoy!\n\n"
            "(Press any camera button to enter ML settings)",
            "Magic Lantern version: host_test\nGit commit: 0000000\n"
            "Built on 2026-11-30 by host_test.",
        };
        view.page = &first_run;
        frame(dir, "14h_first_run", 0, 0);
        if (memcmp(vram, menu_vram, 40 * BMPPITCH) == 0)
        {
            printf("FAIL: first run page: the tabs are still there\n");
            failures++;
        }
        view.page = NULL;
        frame(dir, "14i_first_run_dismissed", 0, 0);
        if (memcmp(vram, menu_vram, sizeof(vram)) != 0)
        {
            printf("FAIL: first run page dismissed: the menu isn't as before\n");
            failures++;
        }
    }

    // classic drew in between, so core asks for a full redraw
    memset(vram, 0x26, SCREEN_W); // scribble, like classic would
    set_view(m_expo, NULL, 0);
    frame(dir, "15_after_classic", 1, 0);

    // Others draw on the screen behind our back (ML's audio meters, other
    // code drawing while the menu is open).  A menu redraw must notice
    // and restore our frame, even with nothing changed in the menu:
    // double buffered by copying it again, otherwise by redrawing it.
    {
        memcpy(prev_vram, vram, sizeof(vram));
        for (int y = 456; y < 480; y++)
            memset(vram + y * BMPPITCH, 0x05, SCREEN_W); // "meters"
        for (int y = 100; y < 150; y++)
            memset(vram + y * BMPPITCH, 0x02, SCREEN_W); // "clear"
        renderer->redraw(0);
        if (memcmp(prev_vram, vram, sizeof(vram)) != 0)
        {
            printf("FAIL: pixels drawn over the menu not wiped by a redraw\n");
            failures++;
        }

        // Audio meters: their rows are theirs while shown (not wiped),
        // and ours again, redrawn, once they go
        view.audio_meters = 1;
        renderer->redraw(0); // layout changes for the meters
        memcpy(prev_vram, vram, sizeof(vram));
        for (int y = 456; y < 480; y++)
            memset(vram + y * BMPPITCH, 0x05, SCREEN_W);
        renderer->redraw(0);
        if (vram[470 * BMPPITCH + 100] != 0x05)
        {
            printf("FAIL: audio meters wiped while shown\n");
            failures++;
        }
        view.audio_meters = 0;
        renderer->redraw(0);
        if (vram[470 * BMPPITCH + 100] == 0x05)
        {
            printf("FAIL: audio meter rows not redrawn after the meters went\n");
            failures++;
        }
    }

    // help and junkie modes are not handled yet
    view.help_active = 1;
    frame(dir, "16_help", 0, 1);
    view.help_active = 0;

    // Timing: one step down, the most common redraw
    double t0 = now_ms();
    int n = 200;
    for (int i = 0; i < n; i++)
    {
        select_entry(m_overlay, i % 9);
        set_view(m_overlay, NULL, 0);
        renderer->redraw(0);
    }
    double t_step = (now_ms() - t0) / n;
    t0 = now_ms();
    for (int i = 0; i < n; i++)
        renderer->redraw(1);
    double t_full = (now_ms() - t0) / n;
    printf("host timing: step %.3f ms, full redraw %.3f ms\n", t_step, t_full);

    // What one key press invalidates, once nothing animates any more
    {
        set_view(m_overlay, NULL, 0);
        select_entry(m_overlay, 0);
        fake_ms = 300000;
        renderer->redraw(0);
        for (int i = 0; i < 20; i++)
        {
            fake_ms += 100;
            renderer->animate();
        }
        printf("invalidated by one step down:\n");
        trace_inv = 1;
        inv_px = 0;
        select_entry(m_overlay, 1);
        renderer->redraw(0);
        printf("  redraw: %ld px invalidated\n", inv_px);
        for (int i = 0; i < 8 && renderer->frame_delay() > 0; i++)
        {
            inv_px = 0;
            fake_ms += 30;
            renderer->animate();
            printf("  anim frame %d: %ld px invalidated\n", i, inv_px);
        }
        trace_inv = 0;
        fake_ms = -1;
        select_entry(m_overlay, 0);
    }

    // close / reopen, like leaving and entering the ML menu
    renderer->close();
    renderer->open();
    set_view(m_overlay, NULL, 0);
    frame(dir, "17_reopened", 1, 0);
    renderer->close();

    // ---- Canon-style video menu: redesigned RAW + Screen guides ----
    // Recording has one merged RAW page; the unwired custom Benchmark rows
    // are gone. The real bench.mo is managed from stock ML's Modules tab.
    if (canon_tabs[2].page_count != 4 || canon_pages[4].row_count != 4)
    {
        printf("FAIL: Recording RAW pages were not merged\n");
        failures++;
    }
    for (int i = 0; i < CANON_ROW_COUNT; i++)
    {
        if (strstr(canon_rows[i].id, "benchmark") != NULL)
        {
            printf("FAIL: unavailable benchmark row remains: %s\n", canon_rows[i].id);
            failures++;
            break;
        }
    }
    // open() lands on the Movie top-level menu, which activates Canon UI.
    renderer->open();
    set_view(m_movie, NULL, 0);
    frame(dir, "20_canon_raw_simple", 1, 0);
    if (host_real_aspect != 12 || host_real_format != 3 || host_real_preview != 1)
    {
        printf("FAIL: open-gate defaults not sent to real ML menus (aspect=%d format=%d preview=%d)\n",
               host_real_aspect, host_real_format, host_real_preview);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);          // icon row -> numbered page row
    frame(dir, "20a_canon_page_row_focus", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);          // page row -> RAW video row focus
    frame(dir, "20b_canon_row_focus", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);          // RAW video -> locked 3:2 Open Gate
    frame(dir, "20c_canon_open_gate_focus", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);          // locked 3:2 -> Frame rate
    renderer->key(MENU_RENDERER_KEY_SET);            // open 24p/30p
    frame(dir, "21_canon_fps_choices", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);          // 24p -> 30p
    renderer->key(MENU_RENDERER_KEY_SET);            // apply 30p
    frame(dir, "22_canon_raw_30p", 0, 0);
    if (video_mode_fps != 30 || host_video_mode[2] != 30)
    {
        printf("FAIL: selecting 30p did not write PROP_VIDEO_MODE (fps=%d byte=%d)\n",
               video_mode_fps, host_video_mode[2]);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);          // Frame rate -> Data format
    frame(dir, "22b_canon_raw_merged_bottom", 0, 0);
    renderer->key(MENU_RENDERER_KEY_UP);            // Data format -> Frame rate
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_UP);            // 30p -> 24p
    renderer->key(MENU_RENDERER_KEY_SET);
    if (video_mode_fps != 24 || host_video_mode[2] != 24)
    {
        printf("FAIL: selecting 24p did not write PROP_VIDEO_MODE (fps=%d byte=%d)\n",
               video_mode_fps, host_video_mode[2]);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);          // Frame rate -> Data format
    renderer->key(MENU_RENDERER_KEY_SET);           // current: 14-bit lossless (index 3)
    renderer->key(MENU_RENDERER_KEY_DOWN);          // -> 12-bit lossless (index 4)
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_real_format != 4)
    {
        printf("FAIL: Data format 12-bit lossless wrote index %d, expected 4\n", host_real_format);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_UP);            // back to 14-bit lossless
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_real_format != 3)
    {
        printf("FAIL: Data format 14-bit lossless wrote index %d, expected 3\n", host_real_format);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_RIGHT);          // page 1: AUX
    frame(dir, "23_canon_aux_page", 0, 0);
    renderer->key(MENU_RENDERER_KEY_RIGHT);          // page 2: MLV ADVANCED
    frame(dir, "24_canon_mlv_advanced", 0, 0);
    renderer->key(MENU_RENDERER_KEY_RIGHT);          // page 3: MOVIE TOOLS
    frame(dir, "25_canon_movie_tools_top", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);          // page row -> first Movie Tools row
    press_key_n(MENU_RENDERER_KEY_DOWN, 5);          // Time Indicator
    frame(dir, "26_canon_movie_tools_time_indicator", 0, 0);
    renderer->close();

    // The Media page no longer exposes the Benchmarks toggle: that module is
    // neither shipped nor wired to an action in this build.
    renderer->open();
    set_view(m_movie, NULL, 0);
    press_key_n(MENU_RENDERER_KEY_RIGHT, 3);       // Audio -> Screen -> Media
    frame(dir, "28_canon_media", 0, 0);
    canon_focus_row_from_top(0, 2);                // Access Mode is now the last row
    frame(dir, "28b_canon_media_last_row", 0, 0);
    // The SD rows must write the real sd_clock module config, not just repaint.
    renderer->key(MENU_RENDERER_KEY_UP);           // SD Frequency (saved: 160MHz)
    renderer->key(MENU_RENDERER_KEY_SET);
    press_key_n(MENU_RENDERER_KEY_DOWN, 2);         // 160 -> 192 -> 240MHz
    int saves_before_sd = host_config_saves;
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_sd_overclock != 3 || host_config_saves != saves_before_sd + 1)
    {
        printf("FAIL: SD Frequency did not persist 240MHz (got %d, saves %d)\n",
               host_sd_overclock, host_config_saves - saves_before_sd);
        failures++;
    }
    frame(dir, "28c_canon_media_sd240_saved", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Access Mode (saved: SDR104)
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_UP);           // SDR104 -> SDR50
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_sd_access_mode != 0 || host_config_saves != saves_before_sd + 2)
    {
        printf("FAIL: Access Mode did not persist SDR50 (got %d, saves %d)\n",
               host_sd_access_mode, host_config_saves - saves_before_sd);
        failures++;
    }
    frame(dir, "28d_canon_media_sdr50_saved", 0, 0);
    renderer->key(MENU_RENDERER_KEY_BACK);          // leave Canon -> stock ML (Expo)
    if (canon_menu_is_active(&view))
    {
        printf("FAIL: Back did not leave the Video OS home screen\n");
        failures++;
    }
    frame(dir, "31_stock_ml_menu", 0, 0);
    // The simplified menu must stay browsable through every stock tab,
    // including Movie and the Modules tab needed to manage benchmark modules.
    select_menu_by_name("Movie", NULL);
    if (canon_menu_is_active(&view))
    {
        printf("FAIL: simplified Movie tab snapped back to Video OS\n");
        failures++;
    }
    frame(dir, "32_simplified_movie_tab", 1, 0);
    select_menu_by_name("Modules", NULL);
    if (canon_menu_is_active(&view))
    {
        printf("FAIL: simplified Modules tab opened Video OS\n");
        failures++;
    }
    frame(dir, "32b_simplified_modules_tab", 0, 0);
    renderer->close();
    renderer->open();
    set_view(m_movie, NULL, 0);
    if (!canon_menu_is_active(&view))
    {
        printf("FAIL: reopening the menu did not return to Video OS home\n");
        failures++;
    }
    renderer->close();

    // White Balance: Auto must be the first item, before 5600 K and presets.
    if (canon_rows[0].option_count != 7
        || strcmp(canon_options[canon_rows[0].option_start].label, "Auto") != 0
        || strcmp(canon_options[canon_rows[0].option_start + 1].label, "5600 K") != 0)
    {
        printf("FAIL: White Balance choices do not start with Auto\n");
        failures++;
    }
    renderer->open();
    set_view(m_movie, NULL, 0);
    press_key_n(MENU_RENDERER_KEY_LEFT, 2);         // Recording -> Look -> Exposure
    canon_focus_page_from_top(0);                   // top icon row -> page row -> first setting
    renderer->key(MENU_RENDERER_KEY_SET);          // open White Balance
    frame(dir, "33_canon_white_balance", 0, 0);
    renderer->key(MENU_RENDERER_KEY_UP);           // 5600 K -> Auto
    renderer->key(MENU_RENDERER_KEY_SET);          // apply Auto
    frame(dir, "34_canon_wb_auto", 0, 0);
    renderer->close();

    // Japanese localization: My Menu -> Language -> 日本語.
    if (strcmp(canon_i18n("Resolution"), "Resolution") != 0)
    {
        printf("FAIL: English should be the default/fallback\n");
        failures++;
    }
    renderer->open();
    set_view(m_movie, NULL, 0);
    press_key_n(MENU_RENDERER_KEY_RIGHT, 4);        // Audio, Screen, Media, My Menu
    canon_focus_row_from_top(0, 6);                 // Language row
    frame(dir, "35_canon_language_focus", 0, 0);
    renderer->key(MENU_RENDERER_KEY_SET);          // open language list (English current)
    for (int i = 0; i < 24; i++) renderer->key(MENU_RENDERER_KEY_DOWN); // 日本語 is last
    frame(dir, "36_canon_language_list_jp", 0, 0);
    renderer->key(MENU_RENDERER_KEY_SET);          // apply 日本語
    frame(dir, "37_canon_japanese_mymenu", 0, 0);
    if (strcmp(canon_i18n("Resolution"), "解像度") != 0
        || strcmp(canon_i18n("Aspect ratio"), "アスペクト比") != 0
        || strcmp(canon_i18n("Hidden"), "非表示") != 0
        || strcmp(canon_i18n("Use Left/Right to trim shutter timing in ±1 steps (range -500...+500). 0 is OFF. Adjust until the shutter reads 180°."),
                  "L/R キーでシャッタータイミングを ±1 ステップで調整します（範囲 -500...+500）。0 は OFF。シャッターが 180° になるまで調整します。") != 0)
    {
        printf("FAIL: Japanese lookup\n");
        failures++;
    }
    renderer->close();
    renderer->open();
    set_view(m_movie, NULL, 0);
    frame(dir, "38_canon_japanese_record", 1, 0);
    canon_i18n_set_language("Deutsch");             // unsupported -> English fallback
    if (strcmp(canon_i18n("Resolution"), "Resolution") != 0)
    {
        printf("FAIL: English fallback for an untranslated language\n");
        failures++;
    }
    canon_i18n_set_language("English");
    renderer->close();

    // Shutter fine-tuning lives directly under Shutter on the Exposure tab.
    // D-pad Left/Right trims the real ML shutter timer; the row shows the
    // resulting shutter speed rather than the raw offset.
    renderer->open();
    set_view(m_movie, NULL, 0);
    press_key_n(MENU_RENDERER_KEY_LEFT, 2);         // Recording -> Look -> Exposure
    canon_focus_row_from_top(0, 3);                 // Shutter fine-tuning
    frame(dir, "39_canon_shutter_finetune_off", 0, 0);
    if (host_shutter_finetune != 0)
    {
        printf("FAIL: shutter fine-tune starts at %d, expected 0\n", host_shutter_finetune);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_RIGHT);        // 0 -> +1
    frame(dir, "40_canon_shutter_finetune_plus1", 0, 0);
    if (host_shutter_finetune != 1)
    {
        printf("FAIL: shutter fine-tune step +1 stored %d, expected 1\n", host_shutter_finetune);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_RIGHT);        // +1 -> +2
    frame(dir, "41_canon_shutter_finetune_plus2", 0, 0);
    if (host_shutter_finetune != 2)
    {
        printf("FAIL: shutter fine-tune step +2 stored %d, expected 2\n", host_shutter_finetune);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_LEFT);         // +2 -> +1
    renderer->key(MENU_RENDERER_KEY_LEFT);          // +1 -> 0 (OFF)
    frame(dir, "42_canon_shutter_finetune_back_off", 0, 0);
    if (host_shutter_finetune != 0)
    {
        printf("FAIL: shutter fine-tune did not return to 0 (got %d)\n", host_shutter_finetune);
        failures++;
    }
    renderer->close();

    // Screen is back as the 7th tab.  Its Overlay and Scope rows drive the
    // real stock ML menu entries rather than only changing local mock text.
    renderer->open();
    set_view(m_movie, NULL, 0);
    press_key_n(MENU_RENDERER_KEY_RIGHT, 2);        // Audio, Screen
    renderer->key(MENU_RENDERER_KEY_DOWN);          // icon row -> numbered page row
    press_key_n(MENU_RENDERER_KEY_RIGHT, 2);        // Cropmarks -> Overlays -> Scopes
    renderer->key(MENU_RENDERER_KEY_DOWN);          // page row -> first setting row
    frame(dir, "43_canon_screen_scopes", 0, 0);
    renderer->key(MENU_RENDERER_KEY_LEFT);         // Overlays
    frame(dir, "44_canon_screen_overlays", 0, 0);
    renderer->key(MENU_RENDERER_KEY_LEFT);         // Cropmarks
    frame(dir, "45_canon_screen_cropmarks", 0, 0);
    renderer->key(MENU_RENDERER_KEY_RIGHT);        // back to Overlays

    // The prototype lists Global Draw as ON/LV/QR/OFF; ML's own enum is
    // OFF/LV/QR/all-modes.  Check both directions of the mapping.
    renderer->key(MENU_RENDERER_KEY_SET);          // open Global Draw
    renderer->key(MENU_RENDERER_KEY_DOWN);         // ON, all modes -> LiveView
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "46_canon_global_draw_liveview", 0, 0);
    if (host_overlay_global_draw != 1)
    {
        printf("FAIL: Global Draw LiveView mapped to %d, expected real enum 1\n",
               host_overlay_global_draw);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_SET);          // open again (LiveView current)
    renderer->key(MENU_RENDERER_KEY_UP);           // back to ON, all modes
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_global_draw != 3)
    {
        printf("FAIL: Global Draw all-modes mapped to %d, expected real enum 3\n",
               host_overlay_global_draw);
        failures++;
    }

    renderer->key(MENU_RENDERER_KEY_DOWN);         // Zebras
    renderer->key(MENU_RENDERER_KEY_SET);          // turn ON
    frame(dir, "47_canon_zebras_expanded", 0, 0);
    if (host_overlay_zebras != 1)
    {
        printf("FAIL: Zebras toggle did not drive the real Overlay/Zebras value\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Zebra overexposure (ML default 99%)
    renderer->key(MENU_RENDERER_KEY_SET);          // open (99% is selected)
    renderer->key(MENU_RENDERER_KEY_UP);           // 99% -> 95%
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "48_canon_zebra_over_95", 0, 0);
    if (host_overlay_zebra_over != 95)
    {
        printf("FAIL: Zebra overexposure stored %d, expected 95\n", host_overlay_zebra_over);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Zebra underexposure
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // OFF -> 5%
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_zebra_under != 5)
    {
        printf("FAIL: Zebra underexposure stored %d, expected 5\n", host_overlay_zebra_under);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Zebra Color Space
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Luma -> RGB
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_zebra_space != 1)
    {
        printf("FAIL: Zebra Color Space stored %d, expected RGB index 1\n",
               host_overlay_zebra_space);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // When recording
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Hide -> Show
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_zebra_rec != 1)
    {
        printf("FAIL: Zebra when recording stored %d, expected Show index 1\n",
               host_overlay_zebra_rec);
        failures++;
    }

    renderer->key(MENU_RENDERER_KEY_DOWN);         // Focus peaking
    renderer->key(MENU_RENDERER_KEY_SET);          // ON -> threshold appears below
    frame(dir, "49_canon_peaking_expanded", 0, 0);
    if (host_overlay_focus_peak != 1)
    {
        printf("FAIL: Focus Peak toggle did not drive the real Overlay/Focus Peak value\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Peaking threshold (ML 0.5%)
    renderer->key(MENU_RENDERER_KEY_SET);          // open choice
    renderer->key(MENU_RENDERER_KEY_DOWN);         // 0.5% -> 1.0%
    renderer->key(MENU_RENDERER_KEY_DOWN);         // 1.0% -> 2.0%
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "50_canon_peaking_threshold_2pct", 0, 0);
    if (host_overlay_focus_threshold != 20)
    {
        printf("FAIL: Focus Peak threshold stored %d, expected 2.0%% (ML unit 20)\n",
               host_overlay_focus_threshold);
        failures++;
    }

    renderer->key(MENU_RENDERER_KEY_DOWN);         // Magic Zoom
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_magic_zoom != 1)
    {
        printf("FAIL: Magic Zoom toggle did not drive the real Overlay/Magic Zoom value\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Ghost image
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_ghost != 1)
    {
        printf("FAIL: Ghost image toggle did not drive the real Overlay/Ghost image value\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Level Indicator
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_level != 1)
    {
        printf("FAIL: Level Indicator toggle did not drive the real Overlay/Level Indicator value\n");
        failures++;
    }

    renderer->key(MENU_RENDERER_KEY_RIGHT);        // Screen page3: Scopes
    frame(dir, "51_canon_scopes_initial", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // reveal first row, do not move yet
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Histogram
    renderer->key(MENU_RENDERER_KEY_SET);          // ON -> type appears below
    frame(dir, "52_canon_histogram_expanded", 0, 0);
    if (host_overlay_histogram != 1)
    {
        printf("FAIL: Histogram toggle did not drive the real Overlay/Histogram value\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Histogram type
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Luma -> RGB
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "53_canon_histogram_type_rgb", 0, 0);
    if (host_overlay_histogram_type != 1)
    {
        printf("FAIL: Histogram type stored %d, expected RGB index 1\n",
               host_overlay_histogram_type);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Waveform
    renderer->key(MENU_RENDERER_KEY_SET);          // ON -> size appears below
    if (host_overlay_waveform != 1)
    {
        printf("FAIL: Waveform toggle did not drive the real Overlay/Waveform value\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Waveform size
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Small -> Large
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_waveform_size != 1)
    {
        printf("FAIL: Waveform size stored %d, expected Large index 1\n",
               host_overlay_waveform_size);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Vectorscope
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "54_canon_vectorscope_on", 0, 0);
    if (host_overlay_vectorscope != 1)
    {
        printf("FAIL: Vectorscope toggle did not drive the real Overlay/Vectorscope value\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Spotmeter
    renderer->key(MENU_RENDERER_KEY_SET);
    if (host_overlay_spotmeter != 1)
    {
        printf("FAIL: Spotmeter toggle did not drive the real Overlay/Spotmeter value\n");
        failures++;
    }
    renderer->close();

    // Screen > Cropmarks: stock bitmap cropmarks in ML/CROPMKS.
    renderer->open();
    set_view(m_movie, NULL, 0);
    press_key_n(MENU_RENDERER_KEY_RIGHT, 2);        // Audio, Screen (Cropmarks page)
    frame(dir, "55_canon_cropmarks_off", 0, 0);
    if (host_crop_enabled != 0)
    {
        printf("FAIL: host cropmarks unexpectedly started enabled\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_SET);          // Cropmarks ON
    frame(dir, "56_canon_cropmarks_on", 0, 0);
    if (host_crop_enabled != 1)
    {
        printf("FAIL: Cropmarks toggle did not drive Overlay/Cropmarks\n");
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Bitmap
    renderer->key(MENU_RENDERER_KEY_SET);          // open four-guide list
    frame(dir, "57_canon_cropmark_bitmap_choices", 0, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Academy -> Cinemascope
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "58_canon_cropmark_cinemascope", 0, 0);
    if (host_crop_bitmap != 1)
    {
        printf("FAIL: cropmark Bitmap stored %d, expected Cinemascope index 1\n",
               host_crop_bitmap);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Show in photo mode
    renderer->key(MENU_RENDERER_KEY_SET);          // ON -> OFF (stock value 1)
    if (host_crop_photo != 1)
    {
        printf("FAIL: Show in photo mode stored %d, expected stock OFF index 1\n",
               host_crop_photo);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Show in PLAY mode
    renderer->key(MENU_RENDERER_KEY_SET);          // OFF -> ON
    frame(dir, "59_canon_cropmarks_stock_options", 0, 0);
    if (host_crop_play != 1)
    {
        printf("FAIL: Show in PLAY mode did not drive Cropmarks/Show in PLAY mode\n");
        failures++;
    }
    renderer->close();

    // REC/STBY notify: the stale Red Crossout setting must be visible and
    // switchable to OFF without the large red "NOT RECORDING" standby frame.
    renderer->open();
    set_view(m_movie, NULL, 0);
    renderer->key(MENU_RENDERER_KEY_DOWN);          // icon row -> page row
    press_key_n(MENU_RENDERER_KEY_RIGHT, 3);        // RAW -> AUX -> MLV Advanced -> Movie Tools
    renderer->key(MENU_RENDERER_KEY_DOWN);          // page row -> Movie Restart
    renderer->key(MENU_RENDERER_KEY_DOWN);         // REC/STBY notify
    frame(dir, "60_canon_recnotify_red_crossout", 0, 0);
    renderer->key(MENU_RENDERER_KEY_SET);          // open OFF / Red Crossout / REC/STBY
    renderer->key(MENU_RENDERER_KEY_UP);           // Red Crossout -> OFF
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "61_canon_recnotify_off", 0, 0);
    if (host_rec_notify != 0)
    {
        printf("FAIL: REC/STBY notify OFF stored %d, expected 0\n", host_rec_notify);
        failures++;
    }
    renderer->key(MENU_RENDERER_KEY_SET);
    renderer->key(MENU_RENDERER_KEY_DOWN);         // OFF -> Red Crossout
    renderer->key(MENU_RENDERER_KEY_DOWN);         // Red Crossout -> REC/STBY
    renderer->key(MENU_RENDERER_KEY_SET);
    frame(dir, "62_canon_recnotify_recstby", 0, 0);
    if (host_rec_notify != 2)
    {
        printf("FAIL: REC/STBY notify REC/STBY stored %d, expected 2\n", host_rec_notify);
        failures++;
    }
    renderer->close();

    // close() appends one stats line per menu session
    char log_path[512];
    snprintf(log_path, sizeof(log_path), "%s/LVGL_UI.LOG", dir);
    FILE *log = fopen(log_path, "r");
    if (log == NULL)
    {
        printf("FAIL: no stats log written\n");
        failures++;
    }
    else
    {
        char line[1200];
        while (fgets(line, sizeof(line), log))
        {
            printf("log: %s", line);
            // the draw types cut out of the module (lvgl_trim.c) and
            // blends outside palette space must never be needed
            if (!strstr(line, "unused draws 0,") || !strstr(line, "l8 unhandled 0,"))
            {
                printf("FAIL: a cut draw type or an unhandled blend was used\n");
                failures++;
            }
        }
        fclose(log);
    }

    if (asserts_seen)
    {
        printf("FAIL: %d LVGL asserts\n", asserts_seen);
        failures++;
    }
    // ML's own text through the LVGL font backend (lvgl_font.c): the
    // three proportional slots, plain / no background / shadow, over a
    // gray background and over "LiveView" (transparent, index 0)
    for (int i = 2; i <= 4; i++)
    {
        if (slots[i].backend == NULL)
        {
            printf("FAIL: font slot %d not drawn by the LVGL backend\n", i);
            failures++;
        }
    }
    for (int yy = 0; yy < SCREEN_H; yy++)       // gray, then "LiveView"
        memset(vram + yy * BMPPITCH, yy < 300 ? 0x30 : 0x00, SCREEN_W);
    const char *sample = "1/50 f/2.8 12" SYM_DEGREE " 5" SYM_MICRO "s " SYM_PLUSMINUS "1 "
                         SYM_INFTY " 2" SYM_TIMES " " SYM_COPYRIGHT " " SYM_THIN_FBOX " " SYM_WARNING;
    int y = 10;
    int widths[5] = { 0 };
    for (int i = 2; i <= 4; i++)
    {
        uint32_t fs = FONT_DYN(i, COLOR_WHITE, COLOR_BLACK);
        widths[i] = draw_text(fs, 10, y, sample);
        y += slot_height[i] + 6;
        draw_text(FONT_DYN(i, 0x0F, NO_BG_ERASE), 10, y, "No background: yellow, gjpqy");
        y += slot_height[i] + 6;
    }
    y = 310;
    for (int i = 2; i <= 4; i++)
    {
        draw_text(SHADOW_FONT(FONT_DYN(i, COLOR_WHITE, COLOR_BLACK)), 10, y, "Shadow over LiveView: 1/50 ISO 800");
        y += slot_height[i] + 8;
    }
    printf("ml text widths: %d / %d / %d px\n", widths[2], widths[3], widths[4]);
    if (!(widths[2] < widths[3] && widths[3] < widths[4]))
    {
        printf("FAIL: font slots should grow with their size\n");
        failures++;
    }
    check_palette_ex("18_ml_text", 1);
    save_ppm(dir, "18_ml_text");

    // Customize Menus now stays in the LVGL renderer.  The fake menu mirrors
    // core's visible-but-marked hidden/starred entries; star wins like classic.
    renderer->open();
    set_view(m_debug, NULL, 0);
    view.customize_mode = 1;
    m_debug->entries[0].starred = 1;
    m_debug->entries[1].hidden = 1;
    frame(dir, "19_canon_customize_menus", 1, 0);
    m_debug->entries[0].starred = 0;
    m_debug->entries[1].hidden = 0;
    view.customize_mode = 0;
    renderer->close();

    host_module_info.deinit();
    if (renderer != NULL)
    {
        printf("FAIL: renderer still registered after deinit\n");
        failures++;
    }
    if (slots[2].backend != NULL)
    {
        printf("FAIL: font backend still installed after deinit\n");
        failures++;
    }

    printf(failures ? "FAILED (%d)\n" : "PASS\n", failures);
    return failures ? 1 : 0;
}
