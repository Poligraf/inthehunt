#include "world_video.h"
#include "world_shadow.h"
#include "world_view.h"

static uint16_t word(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static uint8_t planar_pen(const uint8_t *row, unsigned plane_size, unsigned x)
{
    unsigned shift = 7 - (x & 7);
    unsigned pen = 0;
    for (unsigned plane = 0; plane < 4; ++plane)
        pen |= ((row[plane * plane_size] >> shift) & 1u) << plane;
    return (uint8_t)pen;
}

uint8_t world_video_tile_pen(const uint8_t *gfx1, unsigned code, unsigned x, unsigned y)
{
    unsigned row = (code & 0xffff) * 8 + (y & 7);
    return planar_pen(gfx1 + row, 0x80000, x);
}

uint8_t world_video_sprite_pen(const uint8_t *gfx2, unsigned code, unsigned x, unsigned y)
{
    unsigned row = (code & 0x7fff) * 32 + (y & 15) + ((x & 8) << 1);
    return planar_pen(gfx2 + row, 0x100000, x);
}

WorldVideoPixel world_video_playfields(const uint8_t *tiles, const uint8_t *gfx1,
                                      const WorldVideoLayer layers[3], uint16_t video_control,
                                      int x, unsigned y)
{
    WorldVideoPixel pixel = { 0, 0 };
    for (int layer = 2; layer >= 0; --layer) {
        unsigned master = layers[layer].master;
        if (master & 0x10) continue;

        unsigned sy = (y + 136 + layers[layer].scroll_y) & 511;
        unsigned scroll = layers[layer].scroll_x;
        if (master & 0x40)
            scroll = word(tiles + 0xf400 + layer * 0x400 + sy * 2);
        unsigned wide = master & 4;
        int xs = x, mirror = world_view_wing_mirror();
        if (mirror && ((x < 0 && mirror != 4) || (x >= WORLD_VIEW_ARCADE_WIDTH && mirror != 3))) {
            if (layer == 0) { if (mirror == 2) continue; }
            else xs = world_view_mirror_x(x, 80 + (int)scroll - 2 * layer + (wide ? 256 : 0));
        }
        /* Wraps modulo 2^32 on the ultrawide left wing; every tile period
           divides it, so column selection is unaffected. */
        unsigned sx = (unsigned)(xs + 80 + (int)scroll - 2 * layer + (wide ? 256 : 0));
        const uint8_t *tile = world_tile_entry(tiles, master, sx, sy);
        /* A background cell the game never wrote (tile 0, palette 16) lies in a
           wing the arcade never shows: take the mirrored picture edge instead. */
        if (layer == 2 && tile && (x < 0 || x >= WORLD_VIEW_ARCADE_WIDTH) && word(tile) == 0 && word(tile + 2) == 0x0010) {
            int k = 80 + (int)scroll - 2 * layer + (wide ? 256 : 0);
            sx = (unsigned)(world_view_mirror_x(x, k) + k);
            tile = world_tile_entry(tiles, master, sx, sy);
        }
        if (!tile) continue;
        unsigned attr = word(tile + 2);
        unsigned pen = world_video_tile_pen(gfx1, word(tile),
            (attr & 0x200) ? ~sx : sx, (attr & 0x400) ? ~sy : sy);
        if (!pen && layer != 2) continue;

        unsigned bank = (attr & 0x7f) | ((video_control >> 7) & 0x180);
        /* A background cell the map never wrote (tile 0, palette 16) shows a
           flat grey backdrop; only a wing can reach one. Keep it black. */
        if (layer == 2 && (x < 0 || x >= 320) && word(tile) == 0 && attr == 0x0010) { pixel.palette_index = 0; pixel.sprite_priority = 0; continue; }
        pixel.palette_index = (uint16_t)(bank * 16 + pen);
        if (pen && ((attr & 0x100) || ((attr & 0x80) && pen >= 8)))
            pixel.sprite_priority = 1;
    }
    return pixel;
}

/* Eight pens from four plane bytes at once: nibble p of the result is the pen of the p-th pixel of the 8-pixel row.
 * spread_msb puts the byte's bit 7 in nibble 0 (a row drawn as stored), spread_lsb its bit 0 (a mirrored row). */
static uint32_t spread_msb[256], spread_lsb[256];
static void build_spread(void)
{
    if (spread_msb[255]) return;
    for (unsigned b = 0; b < 256; ++b) {
        uint32_t m = 0, l = 0;
        for (unsigned p = 0; p < 8; ++p) {
            m |= ((b >> (7 - p)) & 1u) << (4 * p);
            l |= ((b >> p) & 1u) << (4 * p);
        }
        spread_msb[b] = m;
        spread_lsb[b] = l;
    }
}

/* Playfield columns inside the arcade picture (picture x in [xa, xb), written to output[x - left]): the same result as
 * world_video_playfields for each of them, but the tile cell and its four plane bytes are read once for every run of up
 * to 8 columns instead of once per pixel. Wing mirroring only touches columns outside 0..319, so it cannot apply here. */
static void playfield_runs(uint16_t *output, uint8_t *priority, int left, int xa, int xb,
                           const uint8_t *tiles, const uint8_t *gfx1,
                           const WorldVideoLayer layers[3], uint16_t video_control, unsigned y)
{
    build_spread();
    for (int x = xa; x < xb; ++x) { output[x - left] = 0; priority[x - left] = 0; }
    for (int layer = 2; layer >= 0; --layer) {
        unsigned master = layers[layer].master;
        if (master & 0x10) continue;
        unsigned sy = (y + 136 + layers[layer].scroll_y) & 511;
        unsigned scroll = layers[layer].scroll_x;
        if (master & 0x40) scroll = word(tiles + 0xf400 + layer * 0x400 + sy * 2);
        int offset = 80 + (int)scroll - 2 * layer + ((master & 4) ? 256 : 0);
        for (int x = xa; x < xb; ) {
            unsigned sx = (unsigned)(x + offset);
            int run = 8 - (int)(sx & 7);
            if (run > xb - x) run = xb - x;
            const uint8_t *tile = world_tile_entry(tiles, master, sx, sy);
            if (tile) {
                unsigned attr = word(tile + 2);
                unsigned pen_y = (attr & 0x400) ? ~sy : sy;
                const uint8_t *row = gfx1 + (word(tile) & 0xffffu) * 8 + (pen_y & 7);
                int flip = (attr & 0x200) != 0, behind_sprites = (attr & 0x100) != 0, half = (attr & 0x80) != 0;
                const uint32_t *spread = flip ? spread_lsb : spread_msb;
                uint32_t pens = spread[row[0]] | spread[row[0x80000]] << 1 | spread[row[0x100000]] << 2 | spread[row[0x180000]] << 3;
                if (!pens && layer != 2) { x += run; continue; }          /* a transparent row of an upper layer */
                unsigned bank = ((attr & 0x7f) | ((video_control >> 7) & 0x180)) * 16;
                unsigned first = sx & 7;
                for (int k = 0; k < run; ++k) {
                    unsigned pen = (pens >> (4 * (first + (unsigned)k))) & 15u;
                    if (!pen && layer != 2) continue;
                    output[x + k - left] = (uint16_t)(bank + pen);
                    if (pen && (behind_sprites || (half && pen >= 8))) priority[x + k - left] = 1;
                }
            }
            x += run;
        }
    }
}

static void sprite_row(uint16_t *output, uint8_t *priority, const uint8_t *gfx2,
                       unsigned code, unsigned local_y, int left, int flip_x,
                       unsigned bank, int behind, int clip_left, int clip_right)
{
    /* The eight pens of each 8-pixel half of the row, read once (the same bits world_video_sprite_pen picks). */
    uint32_t half_pens[2];
    build_spread();
    for (unsigned half = 0; half < 2; ++half) {
        const uint8_t *row = gfx2 + (code & 0x7fff) * 32 + (local_y & 15) + half * 16;
        half_pens[half] = spread_msb[row[0]] | spread_msb[row[0x100000]] << 1 | spread_msb[row[0x200000]] << 2 | spread_msb[row[0x300000]] << 3;
    }
    if (!half_pens[0] && !half_pens[1]) return;                  /* fully transparent row */
    for (int col = 0; col < 16; ++col) {
        int x = left + col;
        if (x < clip_left || x >= clip_right) continue;
        unsigned slot = (unsigned)(x - clip_left);
        if (priority[slot] == 2) continue;
        unsigned px = (unsigned)(flip_x ? 15 - col : col);
        unsigned pen = (half_pens[(px >> 3) & 1] >> (4 * (px & 7))) & 15u;
        if (!pen) continue;
        if (!behind || !priority[slot]) output[slot] = (uint16_t)(bank * 16 + pen);
        /* The first opaque sprite pixel owns this position, even behind a tile. */
        priority[slot] = 2;
    }
}

void world_video_scanline(uint16_t *output, unsigned y, const uint8_t *tiles,
                          const uint8_t *gfx1, const uint8_t *gfx2, const uint8_t *sprite_buffer,
                          const WorldVideoLayer layers[3], uint16_t video_control,
                          unsigned width, int left)
{
    uint8_t priority[WORLD_VIDEO_MAX_WIDTH];
    int right = left + (int)width;
    int fast_a = left > 0 ? left : 0, fast_b = right < WORLD_VIEW_ARCADE_WIDTH ? right : WORLD_VIEW_ARCADE_WIDTH;
    if (fast_b <= fast_a) fast_a = fast_b = left;
    for (int x = left; x < fast_a; ++x) {            /* wing columns: the general per-pixel path */
        WorldVideoPixel pixel = world_video_playfields(tiles, gfx1, layers, video_control, x, y);
        output[x - left] = pixel.palette_index;
        priority[x - left] = pixel.sprite_priority;
    }
    if (fast_b > fast_a) playfield_runs(output, priority, left, fast_a, fast_b, tiles, gfx1, layers, video_control, y);
    for (int x = fast_b > fast_a ? fast_b : fast_a; x < right; ++x) {
        WorldVideoPixel pixel = world_video_playfields(tiles, gfx1, layers, video_control, x, y);
        output[x - left] = pixel.palette_index;
        priority[x - left] = pixel.sprite_priority;
    }
    if (video_control & 0x80) return;

    int independent_priority = (video_control & 0x2000) != 0;
    for (unsigned offset = 0; offset < 2048; ) {
        const uint8_t *entry = sprite_buffer + offset;
        unsigned geometry = word(entry);
        unsigned columns = 1u << ((geometry >> 11) & 3);
        unsigned rows = 1u << ((geometry >> 9) & 3);
        offset += 8 * columns;

        int top = 360 - (int)(geometry & 511) - 16 * (int)(rows - 1);
        int local_y = (int)y - top;
        if (local_y < 0 || (unsigned)local_y >= rows * 16) continue;
        unsigned attr = word(entry + 4);
        int flip_x = (attr & 0x100) != 0;
        if (attr & 0x200) local_y = (int)(rows * 16) - 1 - local_y;
        unsigned code = word(entry + 2) + (unsigned)local_y / 16;
        unsigned bank = (attr & (independent_priority ? 0x7f : 0xff)) |
                        ((video_control & 0x8000) ? 0x100 : 0);
        int behind = !independent_priority || !(attr & 0x80);
        /* An ultrawide picture is wider than the 512-pixel sprite X period;
           gameplay sprites arrive culled in signed X (build_sprites). */
        int sprite_left = width > 512 ? (int16_t)word(entry + 6) - 96
                                      : (int)((word(entry + 6) - 16u) & 511) - 80;
        for (unsigned i = 0; i < columns; ++i) {
            unsigned display_col = flip_x ? columns - 1 - i : i;
            int xpos = sprite_left + (int)display_col * 16;
            if (xpos < right && xpos > left - 16)
                sprite_row(output, priority, gfx2, code, local_y, xpos, flip_x, bank, behind, left, right);
            if (width <= 512 && xpos - 512 > left - 16 && xpos - 512 < right)
                sprite_row(output, priority, gfx2, code, local_y, xpos - 512, flip_x, bank, behind, left, right);
            code += 8;
        }
    }
}

uint32_t world_video_rgb(uint16_t palette_word)
{
    unsigned r = palette_word & 31, g = (palette_word >> 5) & 31, b = (palette_word >> 10) & 31;
    r = r << 3 | r >> 2;
    g = g << 3 | g >> 2;
    b = b << 3 | b >> 2;
    return 0xff000000u | r << 16 | g << 8 | b;
}
