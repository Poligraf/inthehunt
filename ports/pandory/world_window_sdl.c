/* Pandory DX: the window, picture, keys and display refresh of In the Hunt on SDL2 (the device's SDL 2.0.7).
 * Replaces world_window.c (Win32/GDI/XInput/Direct3D 12). The interface is world_window.h; the game loop is untouched.
 *
 * Picture: the game hands over an ARGB frame (k times source_w x 240). It goes into one streaming texture at its
 * own size and the GPU scales it (CLAUDE.md section 5): a whole-number factor where that fills at least 60% of the
 * screen height, otherwise the largest aspect-correct fit. Nothing is scaled on the CPU.
 *
 * Keys: the cabinet's (arrows, A-F, 1/2, I/9; player 2 PageUp/PageDown/Home/End, K-P). pandory_keys.h holds the
 * mapping as pure functions that tests/keys_test.c checks. */
#define _GNU_SOURCE 1
#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include "pandory_keys.h"
#include "world_window.h"

enum { HEIGHT = 240, WIDE_WIDTH = 428, MAX_WIDTH = 568, MAX_K = 4 };

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static int tex_w, tex_h, tex_linear = -1;
static int out_w = 640, out_h = 480;
static int view_scaling;                     /* 0 auto (integer, else fit), 1 fit 4:3, 2 stretch */
static int env_scaling = -1;                 /* INTHEHUNT_SCALE overrides the menu */
static int focused = 1;
static int quit_requested;
static unsigned source_w = 320;
static int frame_k = 1;
static unsigned frames_shown;
static char last_display[160];

static PandoryKeys keys;
static void test_script_open(void);
static void test_script_step(void);
static void test_log(unsigned held, unsigned buttons);
static int button_activity;

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

/* ---- display refresh: the kernel's vblank wait (works beside SDL, needs no DRM master; see the neogeo port) ---- */
typedef union {
    struct { unsigned type, sequence; unsigned long signal; } request;
    struct { unsigned type, sequence; long sec, usec; } reply;
} DrmVblank;
static int drm_fd = -1, drm_tried;
static double refresh_ms;                    /* measured, 0 until known */
static double last_wait_ms;

static int drm_wait(unsigned ahead, double *at)
{
    DrmVblank v;
    int r;
    if (drm_fd < 0) return 0;
    do {
        memset(&v, 0, sizeof v);
        v.request.type = 1;                  /* relative */
        v.request.sequence = ahead;
        r = ioctl(drm_fd, _IOWR('d', 0x3a, DrmVblank), &v);
    } while (r < 0 && (errno == EINTR || errno == EAGAIN));
    if (r < 0) {
        fprintf(stderr, "display: waiting for the refresh failed (%s), the timer paces\n", strerror(errno));
        close(drm_fd);
        drm_fd = -1;
        return 0;
    }
    if (at) *at = v.reply.sec * 1000.0 + v.reply.usec / 1000.0;
    return 1;
}

static void drm_open(void)
{
    if (drm_tried) return;
    drm_tried = 1;
    const char *e = getenv("INTHEHUNT_VBLANK");
    if (e && *e == '0') { fprintf(stderr, "display: INTHEHUNT_VBLANK=0, the timer paces\n"); return; }
    drm_fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (drm_fd < 0) { fprintf(stderr, "display: /dev/dri/card0: %s, the timer paces\n", strerror(errno)); return; }
    double a = 0, b = 0;
    if (!drm_wait(1, &a) || !drm_wait(12, &b)) return;
    double p = (b - a) / 12.0;
    if (p < 8.0 || p > 40.0) {
        fprintf(stderr, "display: refresh every %.3f ms is not believable, the timer paces\n", p);
        close(drm_fd);
        drm_fd = -1;
        return;
    }
    refresh_ms = p;
    fprintf(stderr, "display: %.2f Hz, the game follows its refresh\n", 1000.0 / p);
}

double world_window_refresh_hz(void)
{
    drm_open();
    return refresh_ms > 0 ? 1000.0 / refresh_ms : 0.0;
}

void world_window_wait_vblank(void)
{
    drm_open();
    if (drm_fd >= 0) { drm_wait(1, NULL); return; }
    /* No kernel refresh (a PC, or the ioctl failed): hold the 60 Hz the game is built for. */
    double now = now_ms(), period = 1000.0 / 60.0;
    if (last_wait_ms && now - last_wait_ms < period) {
        double ms = period - (now - last_wait_ms);
        SDL_Delay((Uint32)ms);
    }
    last_wait_ms = now_ms();
}

/* ---- picture ---- */
static void make_texture(int w, int h, int linear)
{
    if (texture && tex_w == w && tex_h == h && tex_linear == linear) return;
    if (texture) SDL_DestroyTexture(texture);
    /* SDL 2.0.7 has no per-texture filter: the hint is read when the texture is created. */
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, linear ? "1" : "0");
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    tex_w = w; tex_h = h; tex_linear = linear;
    if (!texture) fprintf(stderr, "display: SDL_CreateTexture: %s\n", SDL_GetError());
}

/* The picture's rectangle on the screen: returns 1 for a whole-number scale (nearest), 0 for a fit (linear). */
static int place(int src_w, int src_h, int *dx, int *dy, int *dw, int *dh, char *how, size_t how_size)
{
    int unit_w = src_w / frame_k;
    int scale = out_w / unit_w < out_h / HEIGHT ? out_w / unit_w : out_h / HEIGHT;
    int mode = env_scaling >= 0 ? env_scaling : view_scaling;
    /* The stock CRT mode (384x224) is shorter than the game's 240 lines: no whole-number scale exists, and on the
       4:3 tube the whole raster is the whole screen (its pixels are not square), so the picture fills it, filtered. */
    if (out_h < HEIGHT && env_scaling < 0 && mode == 0) mode = 3;
    if (mode == 3) {
        *dw = out_w; *dh = out_h;
        /* A 16:9 widescreen picture keeps its shape on the 4:3 tube: full width, bars above and below. */
        if (src_w * 3 > src_h * 4) *dh = out_h * 4 * src_h / (3 * src_w);
        snprintf(how, how_size, "CRT raster %dx%d, picture %dx%d (game %dx%d, filtered)", out_w, out_h, *dw, *dh, unit_w, HEIGHT);
        *dx = 0; *dy = (out_h - *dh) / 2;
        return 0;
    }
    if (mode == 2) {
        *dw = out_w; *dh = out_h;
        snprintf(how, how_size, "stretch");
    } else if (mode == 0 && scale >= 1 && scale * HEIGHT * 100 >= out_h * 60) {
        *dw = unit_w * scale; *dh = HEIGHT * scale;
        snprintf(how, how_size, "integer %dx (%dx%d)", scale, *dw, *dh);
    } else {
        *dh = out_h;
        *dw = *dh * src_w / src_h;
        if (*dw > out_w) { *dw = out_w; *dh = *dw * src_h / src_w; }
        snprintf(how, how_size, "fit %.2fx (%dx%d)", (double)*dw / unit_w, *dw, *dh);
        *dx = (out_w - *dw) / 2; *dy = (out_h - *dh) / 2;
        return 0;
    }
    *dx = (out_w - *dw) / 2; *dy = (out_h - *dh) / 2;
    return mode != 2;
}

void world_window_present(const uint32_t *pixels, int k, unsigned src_width)
{
    if (!window || !pixels) return;
    if (k < 1 || k > MAX_K) k = 1;
    source_w = src_width;
    frame_k = k;
    /* A widescreen source shows its 16:9 aperture: 2/3 of a raster column of overscan each side, rounded per k. */
    int crop = source_w == (unsigned)WIDE_WIDTH ? (2 * k + 1) / 3 : 0;
    int full_w = (int)source_w * k, src_w = full_w - 2 * crop, src_h = HEIGHT * k;
    SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
    int dx, dy, dw, dh;
    char how[64];
    int integer = place(src_w, src_h, &dx, &dy, &dw, &dh, how, sizeof how);
    make_texture(full_w, src_h, !integer);
    if (!texture) return;
    SDL_UpdateTexture(texture, NULL, pixels, full_w * 4);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_Rect src = { crop, 0, src_w, src_h }, dst = { dx, dy, dw, dh };
    SDL_RenderCopy(renderer, texture, &src, &dst);
#ifdef INTHEHUNT_PANDORY_SCALING_TEST
    /* Host test only (never on the device: reading pixels back is slow and wrong there). */
    const char *shot = getenv("INTHEHUNT_SHOT");
    if (shot && frames_shown == (unsigned)(getenv("INTHEHUNT_SHOT_FRAME") ? atoi(getenv("INTHEHUNT_SHOT_FRAME")) : 30)) {
        SDL_RenderSetLogicalSize(renderer, 0, 0);
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, out_w, out_h, 32, SDL_PIXELFORMAT_ARGB8888);
        if (s && !SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch)) SDL_SaveBMP(s, shot);
        if (s) SDL_FreeSurface(s);
        fprintf(stderr, "shot: %dx%d picture at %d,%d size %dx%d\n", out_w, out_h, dx, dy, dw, dh);
    }
#endif
    SDL_RenderPresent(renderer);
    ++frames_shown;
    char line[160];
    snprintf(line, sizeof line, "display: %dx%d, game %ux%d, %s", out_w, out_h, source_w, HEIGHT, how);
    if (strcmp(line, last_display)) { fprintf(stderr, "%s\n", line); memcpy(last_display, line, sizeof line); }
}

int world_window_scale(void)
{
    if (!window) return 1;
    int unit_w = (int)source_w;
    int scale = out_w / unit_w < out_h / HEIGHT ? out_w / unit_w : out_h / HEIGHT;
    return scale < 1 ? 1 : scale;
}

/* ---- window ---- */
int world_window_open(void)
{
    if (window) return 1;
    if (SDL_WasInit(SDL_INIT_VIDEO) == 0 && SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "display: SDL_Init: %s\n", SDL_GetError());
        return 0;
    }
    const char *size = getenv("INTHEHUNT_WINDOW");     /* host tests: a window of an exact size, e.g. 1280x720 */
    int w = 0, h = 0;
    Uint32 flags = SDL_WINDOW_SHOWN;
    if (size && sscanf(size, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
        /* windowed at the exact size */
    } else {
        w = 640; h = 480;
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    window = SDL_CreateWindow("In the Hunt", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
    if (!window) { fprintf(stderr, "display: SDL_CreateWindow: %s\n", SDL_GetError()); return 0; }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, 0);
    if (!renderer) { fprintf(stderr, "display: SDL_CreateRenderer: %s\n", SDL_GetError()); SDL_DestroyWindow(window); window = NULL; return 0; }
    SDL_RendererInfo info;
    if (!SDL_GetRendererInfo(renderer, &info)) fprintf(stderr, "Renderer: %s%s\n", info.name,
        (info.flags & SDL_RENDERER_ACCELERATED) ? " (accelerated)" : "");
    SDL_GetRendererOutputSize(renderer, &out_w, &out_h);
    SDL_ShowCursor(SDL_DISABLE);
    const char *scale = getenv("INTHEHUNT_SCALE");
    if (scale) env_scaling = !strcmp(scale, "fit") ? 1 : !strcmp(scale, "stretch") ? 2 : !strcmp(scale, "integer") ? 0 : -1;
    memset(&keys, 0, sizeof keys);
    test_script_open();
    return 1;
}

void world_window_close(void)
{
    if (texture) { SDL_DestroyTexture(texture); texture = NULL; }
    if (renderer) { SDL_DestroyRenderer(renderer); renderer = NULL; }
    if (window) { SDL_DestroyWindow(window); window = NULL; }
    if (drm_fd >= 0) { close(drm_fd); drm_fd = -1; }
    tex_w = tex_h = 0; tex_linear = -1;
}

void world_window_set_view(int scaling, int vsync)
{
    (void)vsync;
    view_scaling = scaling;
}

/* The display is the cabinet's: fullscreen at its own size, whatever the settings say. */
void world_window_set_display(int fullscreen, unsigned scale, unsigned session_width)
{
    (void)fullscreen; (void)scale; (void)session_width;
}

int world_window_focused(void) { return window != NULL; }
int world_window_gpu(void) { return 0; }
void world_window_set_source_time(double time) { (void)time; }
void world_window_rumble(unsigned strength, unsigned milliseconds) { (void)strength; (void)milliseconds; }

/* No shader view on the cabinet (the Mali-400 has no Direct3D, and the CRT presets need it). */
int world_window_set_crt(const char *preset, int beam, int flip, char *error, size_t error_size)
{
    (void)beam; (void)flip;
    if (preset && preset[0]) {
        if (error && error_size) snprintf(error, error_size, "CRT shaders are not available on the Pandory DX");
        return 0;
    }
    return 1;
}

int world_window_compose_bmp(const uint32_t *pixels, unsigned src_width, int width, int height, const char *path)
{
    (void)pixels; (void)src_width; (void)width; (void)height; (void)path;
    return 0;
}

/* ---- keys ---- */
int world_window_button_activity(void) { return button_activity; }

#ifdef INTHEHUNT_PANDORY_TEST
/* Host button test (never built for the device). INTHEHUNT_TEST_KEYS="ms:scancode:d;ms:scancode:u;..." pushes real
 * SDL_KEYDOWN/SDL_KEYUP events with cabinet scancodes at those times; INTHEHUNT_TEST_LOG=1 prints what the game's
 * input poll computed whenever it changes. */
typedef struct { unsigned ms; int scancode, down; } TestKey;
static TestKey script[512];
static unsigned script_count, script_next;
static Uint32 script_start;
static int script_on, log_on;
static unsigned last_held = ~0u, last_buttons = ~0u;

static void test_script_open(void)
{
    const char *text = getenv("INTHEHUNT_TEST_KEYS");
    log_on = getenv("INTHEHUNT_TEST_LOG") != NULL;
    script_on = text != NULL;
    script_start = SDL_GetTicks();
    while (text && *text && script_count < 512) {
        unsigned ms; int sc; char d;
        int n = 0;
        if (sscanf(text, "%u:%d:%c%n", &ms, &sc, &d, &n) != 3) break;
        script[script_count++] = (TestKey){ ms, sc, d == 'd' };
        text += n;
        while (*text == ';' || *text == ' ') ++text;
    }
}

static void test_script_step(void)
{
    if (!script_on) return;
    Uint32 t = SDL_GetTicks() - script_start;
    while (script_next < script_count && script[script_next].ms <= t) {
        SDL_Event e;
        memset(&e, 0, sizeof e);
        e.type = script[script_next].down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.state = script[script_next].down ? SDL_PRESSED : SDL_RELEASED;
        e.key.keysym.scancode = (SDL_Scancode)script[script_next].scancode;
        SDL_PushEvent(&e);
        ++script_next;
    }
}

static void test_log(unsigned held, unsigned buttons)
{
    if (!log_on || (held == last_held && buttons == last_buttons)) return;
    last_held = held; last_buttons = buttons;
    fprintf(stderr, "input: t=%u held=%04x buttons=%x\n", (unsigned)(SDL_GetTicks() - script_start), held, buttons);
}
#else
static void test_script_open(void) {}
static void test_script_step(void) {}
static void test_log(unsigned held, unsigned buttons) { (void)held; (void)buttons; }
#endif

static void handle_event(const SDL_Event *e)
{
    switch (e->type) {
    case SDL_QUIT: quit_requested = 1; break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (e->key.repeat) break;
        pandory_keys_event(&keys, (int)e->key.keysym.scancode, e->type == SDL_KEYDOWN, SDL_GetTicks());
        if (e->type == SDL_KEYDOWN) button_activity = 1;
        break;
    default: break;
    }
}

int world_window_poll(uint16_t *pads, uint16_t *system)
{
    button_activity = 0;
    *pads = *system = 0xffff;
    if (!window) return 0;
    test_script_step();
    SDL_Event e;
    while (SDL_PollEvent(&e)) handle_event(&e);
    if (quit_requested || keys.quit) { world_window_close(); return 0; }
    uint16_t held, buttons;
    pandory_keys_game(&keys, SDL_GetTicks(), &held, &buttons);
    *pads = (uint16_t)~held;
    *system = (uint16_t)~buttons;
    test_log(held, buttons);
    return 1;
}

unsigned world_window_menu_buttons(unsigned *toggle, int *gamepad)
{
    unsigned t = 0;
    unsigned held = pandory_keys_menu(&keys, SDL_GetTicks(), &t);
    if (toggle) *toggle = t;
    if (gamepad) *gamepad = 0;
    return held;
}
