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
 * Transparent, Premiere-style vectorscope reference.
 *
 * White outer circle, skin-tone axis, inner hexagon (lines through the six
 * inner target centres), white labels and a small centre reticle.  Each hue
 * gets two hollow, color-matched target boxes (outer and inner); the squares
 * are tilted so their sides follow the radius/tangent at that hue.
 *
 * Untouched LiveView pixels remain visible.  All guides are drawn before the
 * trace so a trace hit stays visible; only the centre reticle is redrawn on
 * top of the trace.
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

static void vectorscope_overlay_glyph(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin,
    int x, int y, const uint8_t glyph[7], uint8_t colour)
{
    /* 2x the old 5x7 bitmap font: a 10x14 px colored letter on the 70D. */
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++)
            if (glyph[row] & (1 << (4 - col)))
                for (int sy = 0; sy < 2; sy++)
                    for (int sx = 0; sx < 2; sx++)
                        vectorscope_overlay_pixel(bvram, x_origin, y_origin,
                            x + col * 2 + sx, y + row * 2 + sy, colour);
}

static int vectorscope_round(float value)
{
    return value >= 0.0f ? (int)(value + 0.5f) : (int)(value - 0.5f);
}

static void vectorscope_overlay_square(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin,
    int cx, int cy, int dx, int dy, float half_side, uint8_t colour)
{
    float length = sqrtf((float)(dx * dx + dy * dy));
    if (length < 1.0f) return;

    /* radial (u) and tangent (t) unit vectors from the hue direction */
    float ux = dx / length;
    float uy = dy / length;
    float tx = -uy;
    float ty = ux;
    int px[4], py[4];

    /* Clockwise corners: +u+t, +u-t, -u-t, -u+t */
    for (int i = 0; i < 4; i++)
    {
        int su = (i == 0 || i == 1) ? 1 : -1;
        int st = (i == 0 || i == 3) ? 1 : -1;
        float fx = (float)cx + half_side * (su * ux + st * tx);
        float fy = (float)cy + half_side * (su * uy + st * ty);
        px[i] = vectorscope_round(fx);
        py[i] = vectorscope_round(fy);
    }
    for (int i = 0; i < 4; i++)
        vectorscope_overlay_line(bvram, x_origin, y_origin,
                                 px[i], py[i], px[(i + 1) % 4], py[(i + 1) % 4],
                                 colour);
}

static void vectorscope_draw_reference(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin)
{
    static const uint8_t glyph_r[7] = { 0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11 };
    static const uint8_t glyph_m[7] = { 0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11 };
    static const uint8_t glyph_b[7] = { 0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e };
    static const uint8_t glyph_c[7] = { 0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e };
    static const uint8_t glyph_g[7] = { 0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0e };
    static const uint8_t glyph_y[7] = { 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04 };
    /* Premiere-style two-box targets. The inner hexagon joins inner centres;
       the large white label sits between the outer and inner boxes. */
    static const struct {
        int8_t inner_x, inner_y;
        int8_t outer_x, outer_y;
        int8_t label_x, label_y;
        uint8_t colour;
        const uint8_t *glyph;
    } targets[6] = {
        { -16, -72, -22, -96,  -4, -88, COLOR_RED, glyph_r },       /* red */
        {  57, -65,  76, -87,  77, -68, COLOR_MAGENTA, glyph_m },   /* magenta */
        {  74,   9,  99,  11,  82,  24, 9, glyph_b },               /* blue */
        {  18,  76,  23, 100,   5,  90, COLOR_CYAN, glyph_c },      /* cyan */
        { -56,  69, -75,  91, -72,  73, COLOR_GREEN2, glyph_g },    /* green */
        { -73,  -5, -98,  -7, -80, -23, COLOR_YELLOW, glyph_y },    /* yellow */
    };
    const int cx = vectorscope_width >> 1;
    const int cy = vectorscope_height >> 1;

    /* White Premiere-style outer circle. */
    vectorscope_overlay_circle(bvram, x_origin, y_origin,
                               cx, cy, VECTORSCOPE_RING_RADIUS, COLOR_WHITE);

    /* Inner hexagon through the centers of the six small color boxes. */
    for (int i = 0; i < 6; i++)
    {
        int j = (i + 1) % 6;
        vectorscope_overlay_line(bvram, x_origin, y_origin,
            cx + targets[i].inner_x, cy + targets[i].inner_y,
            cx + targets[j].inner_x, cy + targets[j].inner_y, COLOR_WHITE);
    }

    /* White skin-tone guide along the -i axis, aimed between R and Y. */
    vectorscope_overlay_line(bvram, x_origin, y_origin,
        cx, cy, cx - 69, cy - 105, COLOR_WHITE);

    for (int i = 0; i < 6; i++)
    {
        /* Larger outer target box, then the smaller inner target box. */
        vectorscope_overlay_square(bvram, x_origin, y_origin,
            cx + targets[i].outer_x, cy + targets[i].outer_y,
            targets[i].outer_x, targets[i].outer_y, 6.5f, targets[i].colour);
        vectorscope_overlay_square(bvram, x_origin, y_origin,
            cx + targets[i].inner_x, cy + targets[i].inner_y,
            targets[i].inner_x, targets[i].inner_y, 4.0f, targets[i].colour);

        vectorscope_overlay_glyph(bvram, x_origin, y_origin,
            cx + targets[i].label_x - 5, cy + targets[i].label_y - 7,
            targets[i].glyph, COLOR_WHITE);
    }
}

static void vectorscope_draw_reticle(
    uint8_t *bvram, uint32_t x_origin, uint32_t y_origin)
{
    const int cx = vectorscope_width >> 1;
    const int cy = vectorscope_height >> 1;

    /* The small plus reticle and bright dot at center. */
    vectorscope_overlay_line(bvram, x_origin, y_origin,
        cx - 6, cy, cx + 6, cy, COLOR_WHITE);
    vectorscope_overlay_line(bvram, x_origin, y_origin,
        cx, cy - 6, cx, cy + 6, COLOR_WHITE);
    for (int y = cy - 1; y <= cy + 1; y++)
        for (int x = cx - 1; x <= cx + 1; x++)
            vectorscope_overlay_pixel(bvram, x_origin, y_origin,
                                      x, y, COLOR_WHITE);
}

/* Render guides first, sampled pixels over them, then the centre reticle. */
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

    vectorscope_draw_reference(bvram, x_origin, y_origin);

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

    vectorscope_draw_reticle(bvram, x_origin, y_origin);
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
