/* Differential test: the run-based scanline drawing in src/world_video.c against the original per-pixel code
 * (src/world_video.c of upstream v0.9.23, compiled a second time with every exported name renamed to ref_*).
 * Random tile memory, graphics, sprites, registers, wing mirror modes, widths and left edges; output compared word for word. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "world_video.h"
#include "world_shadow.h"
#include "world_view.h"

void ref_world_video_scanline(uint16_t *output, unsigned y, const uint8_t *tiles, const uint8_t *gfx1, const uint8_t *gfx2,
                              const uint8_t *sprite_buffer, const WorldVideoLayer layers[3], uint16_t video_control,
                              unsigned width, int left);

const uint8_t *world_tile_shadow_page[4];
const int16_t *world_tile_shadow_tags[4];
const uint8_t *world_tile_shadow_rows[4];
int world_tile_shadow_clip, world_tile_shadow_static;

static uint64_t rng = 88172645463325252ull;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 16); }

int main(int argc, char **argv)
{
    int cases = argc > 1 ? atoi(argv[1]) : 40000;
    static uint8_t tiles[65536], gfx1[0x200000], gfx2[0x400000], sprites[2048];
    static uint8_t shadow_pages[4][64 * WORLD_SHADOW_COLUMNS * 4], shadow_rows[4][64];
    static int16_t shadow_tags[4][64 * WORLD_SHADOW_COLUMNS];
    /* sparse bits: about one pen in three is transparent, so both the opaque and the transparent paths run */
    for (size_t i = 0; i < sizeof gfx1; ++i) gfx1[i] = (uint8_t)(rnd() & rnd() | (rnd() & 0x11));
    for (size_t i = 0; i < sizeof gfx2; ++i) gfx2[i] = (uint8_t)(rnd() & rnd() | (rnd() & 0x11));
    /* rows with all four planes zero: a whole transparent 8-pixel row (and 16-pixel half row of a sprite) */
    for (size_t r = 0; r < 0x80000; ++r) if (rnd() % 4 == 0) for (int p = 0; p < 4; ++p) gfx1[r + p * 0x80000] = 0;
    for (size_t r = 0; r < 0x100000; ++r) if (rnd() % 4 == 0) for (int p = 0; p < 4; ++p) gfx2[r + p * 0x100000] = 0;
    for (int i = 0; i < 4; ++i) {
        for (size_t j = 0; j < sizeof shadow_pages[i]; ++j) shadow_pages[i][j] = (uint8_t)rnd();
        for (int j = 0; j < 64; ++j) shadow_rows[i][j] = (uint8_t)(rnd() % 3);
    }
    static const struct { unsigned width; int left; } shapes[] = { {320, 0}, {428, -54}, {568, -124}, {100, 30}, {320, -20}, {576, -100}, {7, 317} };
    unsigned long bad = 0, total = 0;
    uint16_t a[WORLD_VIDEO_MAX_WIDTH + 64], b[WORLD_VIDEO_MAX_WIDTH + 64];
    for (int c = 0; c < cases; ++c) {
        if (c % 64 == 0) {
            for (size_t i = 0; i < sizeof tiles; ++i) tiles[i] = (uint8_t)rnd();
            if (c % 128 == 0) for (size_t i = 0; i + 3 < sizeof tiles; i += 4) if (rnd() % 7 == 0) { tiles[i] = tiles[i + 1] = 0; tiles[i + 2] = 0x10; tiles[i + 3] = 0; }
            for (int i = 0; i < 2048; ++i) sprites[i] = (uint8_t)rnd();
            for (int p = 0; p < 4; ++p) {
                int on = rnd() % 3 == 0;
                world_tile_shadow_page[p] = on ? shadow_pages[p] : 0;
                world_tile_shadow_rows[p] = shadow_rows[p];
                for (size_t j = 0; j < 64 * WORLD_SHADOW_COLUMNS; ++j) shadow_tags[p][j] = (int16_t)(rnd() & 1 ? rnd() : (j % WORLD_SHADOW_COLUMNS) | ((rnd() & 7) << 7));
                world_tile_shadow_tags[p] = shadow_tags[p];
            }
            world_tile_shadow_clip = rnd() & 1;
            world_tile_shadow_static = rnd() & 1;
            world_view_set_wing_mirror((int)(rnd() % 5));
        }
        WorldVideoLayer layers[3];
        for (int l = 0; l < 3; ++l) {
            layers[l].master = (uint16_t)rnd();
            if (rnd() % 4) layers[l].master &= (uint16_t)~0x10;
            layers[l].scroll_x = (uint16_t)rnd();
            layers[l].scroll_y = (uint16_t)rnd();
        }
        uint16_t control = (uint16_t)rnd();
        if (rnd() % 8) control &= (uint16_t)~0x80;
        unsigned y = rnd() % 240;
        unsigned s = rnd() % (sizeof shapes / sizeof shapes[0]);
        unsigned width = shapes[s].width; int left = shapes[s].left;
        memset(a, 0xa5, sizeof a); memset(b, 0xa5, sizeof b);
        ref_world_video_scanline(a, y, tiles, gfx1, gfx2, sprites, layers, control, width, left);
        world_video_scanline(b, y, tiles, gfx1, gfx2, sprites, layers, control, width, left);
        ++total;
        if (memcmp(a, b, sizeof a)) {
            if (bad++ < 5) {
                unsigned x = 0; while (x < width + 64 && a[x] == b[x]) ++x;
                printf("FAIL case %d: width %u left %d y %u mirror %d, first difference at column %u: ref %04x new %04x\n",
                       c, width, left, y, world_view_wing_mirror(), x, a[x], b[x]);
            }
        }
    }
    /* speed on this PC (relative only) */
    WorldVideoLayer L[3] = { {0x0001, 100, 1000}, {0x0002, 50, 700}, {0x0000, 20, 300} };
    for (size_t i = 0; i < sizeof tiles; ++i) tiles[i] = (uint8_t)rnd();
    world_tile_shadow_page[0] = world_tile_shadow_page[1] = world_tile_shadow_page[2] = world_tile_shadow_page[3] = 0;
    world_view_set_wing_mirror(0);
    clock_t t0 = clock();
    for (int i = 0; i < 20; ++i) for (unsigned y = 0; y < 240; ++y) ref_world_video_scanline(a, y, tiles, gfx1, gfx2, sprites, L, 0, 320, 0);
    clock_t t1 = clock();
    for (int i = 0; i < 20; ++i) for (unsigned y = 0; y < 240; ++y) world_video_scanline(b, y, tiles, gfx1, gfx2, sprites, L, 0, 320, 0);
    clock_t t2 = clock();
    printf("%lu cases, %lu mismatches; 20 frames: reference %.0f ms, new %.0f ms\n", total, bad,
           (t1 - t0) * 1000.0 / CLOCKS_PER_SEC, (t2 - t1) * 1000.0 / CLOCKS_PER_SEC);
    return bad ? 1 : 0;
}
