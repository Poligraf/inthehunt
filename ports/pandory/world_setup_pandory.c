/* Pandory DX: the first-run step of In the Hunt. Replaces world_setup.c (a Win32 dialog with a file picker).
 *
 * The cabinet has no file picker, so the user's own MAME archive is looked for beside the game: inthunt.zip or
 * inthunt.7z (also inthuntu, kaiteids, inthuntk) in the game folder or its roms/ folder, or the file named by
 * INTHEHUNT_ROM. It is imported once into <game folder>/world by world_import.c (hash-checked, no ROM data is
 * ever shipped); a short status screen is shown meanwhile. `InTheHunt --import-rom <archive>` imports without a
 * window (the PC-side route, and what the tests use). */
#define _GNU_SOURCE 1
#include <SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <sys/stat.h>
#include <windows.h>   /* the shim: UTF-8 <-> wide text */
#include "world_import.h"
#include "world_menu.h"
#include "world_setup.h"

static char root[4096];

static int installation(void)
{
    if (root[0]) return 1;
    ssize_t n = readlink("/proc/self/exe", root, sizeof root - 1);
    if (n <= 0) return 0;
    root[n] = 0;
    char *slash = strrchr(root, '/');
    if (!slash) return 0;
    *slash = 0;
    return 1;
}

const char *world_default_directory(void)
{
    static char path[4200];
    const char *e = getenv("INTHEHUNT_DATA");           /* tests and PC use: another data folder */
    if (e && *e) { snprintf(path, sizeof path, "%s", e); return path; }
    if (!installation()) return NULL;
    snprintf(path, sizeof path, "%s/world", root);
    return path;
}

static int to_wide(const char *text, wchar_t *out, size_t count)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, out, (int)count) > 0;
}

typedef struct {
    wchar_t archive[4096], world[4096], error[512];
    volatile int done, ok;
} Job;

static void *import_thread(void *p)
{
    Job *job = p;
    job->ok = world_import_rom(&world_regions, job->archive, job->world, job->error, sizeof job->error / sizeof job->error[0]);
    __sync_synchronize();
    job->done = 1;
    return NULL;
}

static void narrow(const wchar_t *text, char *out, size_t count)
{
    if (WideCharToMultiByte(CP_UTF8, 0, text, -1, out, (int)count, NULL, NULL) <= 0) snprintf(out, count, "ROM import failed.");
}

/* recomplauncher prepare step: progress lines on stdout, the failure reason on stderr. */
int world_setup_import(const wchar_t *archive)
{
    Job *job = calloc(1, sizeof *job);
    if (!job || !installation()) return 1;
    const char *dir = world_default_directory();
    if (!dir || !to_wide(dir, job->world, 4096) || wcslen(archive) >= 4096) { free(job); return 1; }
    wcscpy(job->archive, archive);
    printf("progress 0.1 Checking and importing In the Hunt ROM chips\n");
    fflush(stdout);
    import_thread(job);
    int ok = job->ok;
    if (ok) { printf("progress 1 Ready to play\n"); fflush(stdout); }
    else {
        char message[2048];
        narrow(job->error[0] ? job->error : L"Could not start the ROM import.", message, sizeof message);
        fprintf(stderr, "%s\n", message);
    }
    free(job);
    return ok ? 0 : 1;
}

static int is_file(const char *path)
{
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode);
}

/* The user's archive: INTHEHUNT_ROM, else the first of the MAME names found in the game folder or its roms/. */
static int find_archive(char *out, size_t size)
{
    const char *e = getenv("INTHEHUNT_ROM");
    if (e && *e) { snprintf(out, size, "%s", e); return is_file(out); }
    static const char *folders[] = { "%s/%s", "%s/roms/%s", "%s/rom/%s" };
    static const char *names[] = { "inthunt.zip", "inthunt.7z", "inthuntu.zip", "inthuntu.7z", "kaiteids.zip",
                                   "kaiteids.7z", "inthuntk.zip", "inthuntk.7z" };
    if (!installation()) return 0;
    for (unsigned f = 0; f < sizeof folders / sizeof folders[0]; ++f)
        for (unsigned n = 0; n < sizeof names / sizeof names[0]; ++n) {
            snprintf(out, size, folders[f], root, names[n]);
            if (is_file(out)) return 1;
        }
    return 0;
}

/* ---- the status screen: 320x240, the game's own 5x7 lettering, whole-number scale ---- */
enum { W = 320, H = 240, COLUMNS = 50 };
static uint32_t canvas[W * H];

static void screen(SDL_Renderer *r, SDL_Texture *t, const char *title, const char *const *lines, unsigned count)
{
    for (unsigned i = 0; i < W * H; ++i) canvas[i] = 0xff000820u;
    world_menu_draw_text(canvas, W, H, (W - world_menu_text_width(title, 2)) / 2, 24, 2, 0xffffffffu, title);
    int y = 70;
    for (unsigned i = 0; i < count; ++i, y += 12)
        world_menu_draw_text(canvas, W, H, 10, y, 1, 0xffb8d8ffu, lines[i]);
    SDL_UpdateTexture(t, NULL, canvas, W * 4);
    SDL_RenderClear(r);
    SDL_RenderCopy(r, t, NULL, NULL);
    SDL_RenderPresent(r);
}

/* Cut `text` into lines of at most COLUMNS characters. */
static unsigned wrap(const char *text, char lines[][COLUMNS + 1], unsigned max)
{
    unsigned n = 0;
    while (*text && n < max) {
        size_t len = strlen(text);
        if (len > COLUMNS) {
            len = COLUMNS;
            while (len > 10 && text[len] != ' ') --len;
        }
        memcpy(lines[n], text, len);
        lines[n][len] = 0;
        ++n;
        text += len;
        while (*text == ' ') ++text;
    }
    return n;
}

int world_setup_screen(const char *directory)
{
    char archive[4096];
    int found = find_archive(archive, sizeof archive);
    fprintf(stderr, "setup: game data missing in %s; ROM archive %s%s\n", directory, found ? "found: " : "not found",
            found ? archive : "");
    if (SDL_WasInit(SDL_INIT_VIDEO) == 0 && SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) return 0;
    const char *size = getenv("INTHEHUNT_WINDOW");
    int w = 640, h = 480;
    Uint32 flags = SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (size && sscanf(size, "%dx%d", &w, &h) == 2) flags = SDL_WINDOW_SHOWN;
    SDL_Window *win = SDL_CreateWindow("In the Hunt", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, 0) : NULL;
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) {
        if (ren) SDL_DestroyRenderer(ren);
        if (win) SDL_DestroyWindow(win);
        return 0;
    }
    SDL_RenderSetLogicalSize(ren, W, H);
    SDL_RenderSetIntegerScale(ren, SDL_TRUE);
    SDL_ShowCursor(SDL_DISABLE);

    int result = 0;
    if (!found) {
        char l1[COLUMNS + 1][COLUMNS + 1];
        char where[4200];
        snprintf(where, sizeof where, "PUT INTHUNT.ZIP (YOUR MAME ARCHIVE) IN %s", root);
        unsigned n = wrap(where, l1, 4);
        const char *lines[8];
        unsigned c = 0;
        for (unsigned i = 0; i < n; ++i) lines[c++] = l1[i];
        lines[c++] = "";
        lines[c++] = "THEN START THE GAME AGAIN. PRESS ANY KEY TO LEAVE.";
        fprintf(stderr, "setup: put inthunt.zip (your MAME archive) in %s and start again\n", root);
        for (int quit = 0; !quit;) {
            screen(ren, tex, "IN THE HUNT", lines, c);
            SDL_Event e;
            while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT || e.type == SDL_KEYDOWN) quit = 1;
            SDL_Delay(50);
        }
    } else {
        Job *job = calloc(1, sizeof *job);
        pthread_t thread;
        if (job && to_wide(archive, job->archive, 4096) && to_wide(directory, job->world, 4096) &&
            !pthread_create(&thread, NULL, import_thread, job)) {
            const char *lines[] = { "CHECKING AND IMPORTING YOUR ROM.", "THIS TAKES A MOMENT. PLEASE WAIT." };
            unsigned dots = 0;
            while (!job->done) {
                char title[32];
                snprintf(title, sizeof title, "IMPORTING%.*s", (int)(dots++ / 5 % 4), "...");
                screen(ren, tex, title, lines, 2);
                SDL_Event e;
                while (SDL_PollEvent(&e)) {}
                SDL_Delay(100);
            }
            pthread_join(thread, NULL);
            if (job->ok) {
                fprintf(stderr, "setup: ROM imported\n");
                result = 1;
            } else {
                char message[1024], l1[6][COLUMNS + 1];
                narrow(job->error[0] ? job->error : L"Import failed.", message, sizeof message);
                fprintf(stderr, "setup: import failed: %s\n", message);
                unsigned n = wrap(message, l1, 6);
                const char *lines2[8];
                unsigned c = 0;
                for (unsigned i = 0; i < n; ++i) lines2[c++] = l1[i];
                lines2[c++] = "";
                lines2[c++] = "PRESS ANY KEY TO LEAVE.";
                for (int quit = 0; !quit;) {
                    screen(ren, tex, "IMPORT FAILED", lines2, c);
                    SDL_Event e;
                    while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT || e.type == SDL_KEYDOWN) quit = 1;
                    SDL_Delay(50);
                }
            }
        }
        free(job);
    }
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    return result;
}
