/**\file
 * Draws an on-screen vectorscope
 */

#include "config.h"
#include "dryos.h"
#include "math.h"
#include "bmp.h"
#include "vram.h"
#include "menu.h"
#include "propvalues.h"

#ifdef FEATURE_VECTORSCOPE

/* runtime-configurable size */
#define vectorscope_width 256
#define vectorscope_height 256
/* 128 is also a good choice, but 256 is max. U and V are using that resolution */
#define VECTORSCOPE_WIDTH_MAX 256
#define VECTORSCOPE_HEIGHT_MAX 256

static CONFIG_INT( "vectorscope.draw", vectorscope_draw, 0);
static CONFIG_INT( "vectorscope.gain", vectorscope_gain, 0);

static uint8_t *vectorscope = NULL;

static void
vectorscope_clear()
{
    if(vectorscope != NULL)
    {
        bzero32(vectorscope, vectorscope_width * vectorscope_height * sizeof(uint8_t));
    }
}

static void
vectorscope_init()
{
    if(vectorscope == NULL)
    {
        vectorscope = malloc(VECTORSCOPE_WIDTH_MAX * VECTORSCOPE_HEIGHT_MAX * sizeof(uint8_t));
        vectorscope_clear();
    }
}

static int vectorscope_coord_uv_to_pos(int U, int V)
{
    /* convert YUV to vectorscope position */
    V *= vectorscope_height;
    V >>= 8;
    V += vectorscope_height >> 1;

    U *= vectorscope_width;
    U >>= 8;
    U += vectorscope_width >> 1;

    int pos = U + V * vectorscope_width;
    
    return pos;
}

void vectorscope_addpixel(uint8_t y, int8_t u, int8_t v)
{
    if(vectorscope == NULL)
    {
        return;
    }
    
    int V = -v << vectorscope_gain;
    int U = u << vectorscope_gain;
    
    int r = U*U + V*V;
    const int r_sqrt = (int)sqrtf(r);
    if (r > 124*124)
    {
        /* almost out of circle, mark it with red */
        for (int R = 124; R < 128; R++)
        {
            int c = U * R / r_sqrt;
            int s = V * R / r_sqrt;
            int pos = vectorscope_coord_uv_to_pos(c, s);
            vectorscope[pos] = 255 - COLOR_RED;
        }
    }
    else
    {
        if (vectorscope_gain)
        {
            /* simulate better resolution */
            U += rand()%2;
            V += rand()%2;
        }
        
        int pos = vectorscope_coord_uv_to_pos(U, V);
        
        /* increase luminance at this position. when reaching 4*0x2A, we are at maximum. */
        if(vectorscope[pos] < (0x2A << 2))
        {
            vectorscope[pos]++;
        }
    }
}

/*
 * Transparent, DaVinci-Resolve-style reference: an orange graticule and six
 * solid color targets.  Untouched LiveView pixels stay visible inside and
 * outside the ring.  A salmon/skin-tone line runs between the R and Y targets
 * so you can see whether the skin trace follows that selection.  Targets go
 * down before the trace (so a hit stays visible); the orange graticule and
 * skin-tone guide go down last.
 */
#define VECTORSCOPE_RING_RADIUS 126

static void vectorscope_overlay_pixel(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin,
    int x, int y, uint8_t colour)
{
    if (x < 0 || y < 0 || x >= vectorscope_width || y >= vectorscope_height)
        return;

#ifdef CONFIG_4_3_SCREEN
    y_origin += EXT_MONITOR_CONNECTED ? y : y * 8 / 9;
#else
    y_origin += y;
#endif
    bvram[BM(x_origin + x, y_origin)] = colour;
}

static void vectorscope_overlay_line(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin,
    int x0, int y0, int x1, int y1, uint8_t colour)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;)
    {
        vectorscope_overlay_pixel(bvram, x_origin, y_origin, x0, y0, colour);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void vectorscope_overlay_circle(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin,
    int cx, int cy, int radius, uint8_t colour)
{
    int x = radius;
    int y = 0;
    int err = 1 - radius;

    while (x >= y)
    {
        int px[8] = { cx + x, cx + y, cx - y, cx - x,
                      cx - x, cx - y, cx + y, cx + x };
        int py[8] = { cy + y, cy + x, cy + x, cy + y,
                      cy - y, cy - x, cy - x, cy - y };
        for (int i = 0; i < 8; i++)
            vectorscope_overlay_pixel(bvram, x_origin, y_origin,
                                      px[i], py[i], colour);
        y++;
        if (err < 0)
        {
            err += 2 * y + 1;
        }
        else
        {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

static void vectorscope_overlay_square(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin,
    int cx, int cy, uint8_t colour)
{
    const int half = 6; /* 13x13 px: readable color references on the 70D LCD */
    for (int y = cy - half; y <= cy + half; y++)
        for (int x = cx - half; x <= cx + half; x++)
            vectorscope_overlay_pixel(bvram, x_origin, y_origin, x, y, colour);
}

static void vectorscope_draw_targets(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin)
{
    /* Same palette indices the stock 70D scope used for its color blocks. */
    static const struct { int8_t x, y; uint8_t colour; } targets[6] = {
        { -19, -79, COLOR_RED },       /* red */
        { -38,  65, COLOR_GREEN2 },    /* green */
        {  55,  12, 9 },               /* blue */
        {  18,  78, COLOR_CYAN },      /* cyan */
        {  37, -66, COLOR_MAGENTA },   /* magenta */
        { -56, -13, COLOR_YELLOW },    /* yellow */
    };
    const int cx = vectorscope_width >> 1;
    const int cy = vectorscope_height >> 1;

    for (int i = 0; i < 6; i++)
        vectorscope_overlay_square(bvram, x_origin, y_origin,
                                   cx + targets[i].x, cy + targets[i].y,
                                   targets[i].colour);
}

static void vectorscope_draw_graticule(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin)
{
    static const int16_t tick_x[12] =
        { 126, 109, 63, 0, -63, -109, -126, -109, -63, 0, 63, 109 };
    static const int16_t tick_y[12] =
        { 0, 63, 109, 126, 109, 63, 0, -63, -109, -126, -109, -63 };
    const int cx = vectorscope_width >> 1;
    const int cy = vectorscope_height >> 1;

    vectorscope_overlay_circle(bvram, x_origin, y_origin,
                               cx, cy, VECTORSCOPE_RING_RADIUS, COLOR_ORANGE);

    /* Fine degree ticks, with longer cardinal marks. */
    for (int i = 0; i < 12; i++)
    {
        int inner = (i % 3 == 0) ? 118 : 121;
        vectorscope_overlay_line(bvram, x_origin, y_origin,
            cx + tick_x[i], cy + tick_y[i],
            cx + tick_x[i] * inner / VECTORSCOPE_RING_RADIUS,
            cy + tick_y[i] * inner / VECTORSCOPE_RING_RADIUS,
            COLOR_ORANGE);
    }

    /* Centered orange graticule.  No skin-tone line. */
    vectorscope_overlay_line(bvram, x_origin, y_origin,
        cx - VECTORSCOPE_RING_RADIUS, cy,
        cx + VECTORSCOPE_RING_RADIUS, cy, COLOR_ORANGE);
    vectorscope_overlay_line(bvram, x_origin, y_origin,
        cx, cy - VECTORSCOPE_RING_RADIUS,
        cx, cy + VECTORSCOPE_RING_RADIUS, COLOR_ORANGE);

    /* Warm skin-tone guide: midway in angle between the R and Y targets. */
    vectorscope_overlay_line(bvram, x_origin, y_origin,
        cx, cy, cx - 89, cy - 89, 0x11);
}

/* Render targets first, sampled pixels over them, then the orange graticule. */
static void
vectorscope_draw_image(uint32_t x_origin, uint32_t y_origin)
{    
    if(vectorscope == NULL)
    {
        return;
    }

    uint8_t * const bvram = bmp_vram();
    if (!bvram)
    {
        return;
    }

    vectorscope_draw_targets(bvram, x_origin, y_origin);

    for(uint32_t y = 0; y < vectorscope_height; y++)
    {
        #ifdef CONFIG_4_3_SCREEN
        uint8_t *bmp_buf = &(bvram[BM(x_origin, y_origin + (EXT_MONITOR_CONNECTED ? y : y*8/9))]);
        #else
        uint8_t *bmp_buf = &(bvram[BM(x_origin, y_origin+y)]);
        #endif

        for(uint32_t x = 0; x < vectorscope_width; x++)
        {
            uint8_t brightness = vectorscope[x + y*vectorscope_width];
            if (brightness == 0)
            {
                continue; /* leave LiveView untouched: transparent scope */
            }
            else if (brightness > (0x2A << 2))
            {
                /* Out-of-gamut marker: addpixel stored 255 - COLOR_RED. */
                bmp_buf[x] = 255 - brightness;
            }
            else if (brightness <= (0x29 << 2))
            {
                /* 0x26 is palette black plus max 0x29 until white. */
                bmp_buf[x] = 0x26 + (brightness >> 2);
            }
            else
            {
                bmp_buf[x] = COLOR_YELLOW;
            }
        }
    }

    vectorscope_draw_graticule(bvram, x_origin, y_origin);
}

static MENU_UPDATE_FUNC(vectorscope_update)
{
    if (vectorscope_draw && vectorscope_gain)
        MENU_SET_VALUE("ON, 2x");
}

int vectorscope_should_draw()
{
    return vectorscope_draw;
}

void vectorscope_request_draw(int flag)
{
    vectorscope_draw = flag;
}

void vectorscope_start()
{
    vectorscope_init();
    vectorscope_clear();
}

void vectorscope_redraw()
{
    if(vectorscope_draw)
    {
        /* make sure memory address of bvram will be 4 byte aligned */
        BMP_LOCK( vectorscope_draw_image(os.x0 + 32, 64); )
    }

}

static struct menu_entry vectorscope_menus[] = {
    #ifdef FEATURE_VECTORSCOPE
    {
        .name = "Vectorscope",
        .priv       = &vectorscope_draw,
        .max = 1,
        .update = vectorscope_update,
        .help = "Shows color distribution as U-V plot. For grading & WB.",
        .depends_on = DEP_GLOBAL_DRAW | DEP_EXPSIM,
        .children =  (struct menu_entry[]) {
            {
                .name = "UV scaling",
                .priv = &vectorscope_gain, 
                .max = 1,
                .choices = (const char *[]) {"OFF", "2x", "4x"},
                .help = "Scaling for input signal (useful with flat picture styles).",
            },
            MENU_EOL
        },
    },
    #endif
};

static void vectorscope_feature_init()
{
    menu_add( "Overlay", vectorscope_menus, COUNT(vectorscope_menus) );
}

INIT_FUNC(__FILE__, vectorscope_feature_init);

#endif // FEATURE_VECTORSCOPE
