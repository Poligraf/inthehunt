/* Unit test of pandory_keys.h (no SDL). Prints FAIL lines; exit code 0 only if all passed. */
#include <stdio.h>
#include <string.h>
#include "../pandory_keys.h"

static int failures, checks;
#define CHECK(cond, ...) do { ++checks; if (!(cond)) { ++failures; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static unsigned game_held(PandoryKeys *k, uint32_t t) { uint16_t h, b; pandory_keys_game(k, t, &h, &b); return h; }
static unsigned game_buttons(PandoryKeys *k, uint32_t t) { uint16_t h, b; pandory_keys_game(k, t, &h, &b); return b; }

static void one_button(int sc, unsigned held_bit, const char *name)
{
    PandoryKeys k; memset(&k, 0, sizeof k);
    pandory_keys_event(&k, sc, 1, 1000);
    CHECK(game_held(&k, 1000) == held_bit, "%s down: held %04x, wanted %04x", name, game_held(&k, 1000), held_bit);
    CHECK(game_buttons(&k, 1000) == 0, "%s down: system buttons %x, wanted 0", name, game_buttons(&k, 1000));
    pandory_keys_event(&k, sc, 0, 1100);
    CHECK(game_held(&k, 1100) == 0, "%s up: still held %04x", name, game_held(&k, 1100));
}

int main(void)
{
    /* Every button in the game. */
    one_button(PK_RIGHT, 0x0001, "P1 right"); one_button(PK_LEFT, 0x0002, "P1 left");
    one_button(PK_DOWN, 0x0004, "P1 down");   one_button(PK_UP, 0x0008, "P1 up");
    one_button(PK_A, 0x0080, "P1 button 1 (A)"); one_button(PK_B, 0x0040, "P1 button 2 (B)");
    one_button(PK_END, 0x0100, "P2 right (End)"); one_button(PK_HOME, 0x0200, "P2 left (Home)");
    one_button(PK_PAGEDOWN, 0x0400, "P2 down (PageDown)"); one_button(PK_PAGEUP, 0x0800, "P2 up (PageUp)");
    one_button(PK_K, 0x8000, "P2 button 1 (K)"); one_button(PK_L, 0x4000, "P2 button 2 (L)");
    /* Unmapped buttons do nothing in the game. */
    int unmapped[] = { PK_C, PK_D, PK_E, PK_F, PK_M, PK_N, PK_O, PK_P, PK_I, PK_9 };
    for (unsigned i = 0; i < sizeof unmapped / sizeof unmapped[0]; ++i) {
        PandoryKeys k; memset(&k, 0, sizeof k);
        pandory_keys_event(&k, unmapped[i], 1, 500);
        CHECK(game_held(&k, 500) == 0 && game_buttons(&k, 700) == 0 && !k.quit, "scancode %d must do nothing in the game", unmapped[i]);
    }

    /* Start: held back, then coin, gap, Start. Every press length from 1 to 30 frames (16.7 ms). */
    for (int p = 0; p < 2; ++p)
        for (int frames = 1; frames <= 30; ++frames) {
            PandoryKeys k; memset(&k, 0, sizeof k);
            int sc = p ? PK_2 : PK_1;
            uint32_t t0 = 5000, up = t0 + (uint32_t)(frames * 1000 / 60);
            pandory_keys_event(&k, sc, 1, t0);
            int saw_coin = 0, saw_start = 0, both = 0, start_before_coin = 0, early = 0;
            int released = 0;
            for (uint32_t t = t0; t < t0 + 800; ++t) {
                if (!released && t >= up) { pandory_keys_event(&k, sc, 0, t); released = 1; }
                unsigned b = game_buttons(&k, t);
                unsigned coin = b & (4u << p), start = b & (1u << p);
                if (t < t0 + 100 && b) early = 1;   /* literal: the spec says 100 ms */
                if (coin && start) both = 1;
                if (start && !saw_coin) start_before_coin = 1;
                if (coin) saw_coin = 1;
                if (start) saw_start = 1;
            }
            CHECK(saw_coin && saw_start, "P%d press of %d frames: coin %d start %d", p + 1, frames, saw_coin, saw_start);
            CHECK(!both && !start_before_coin && !early, "P%d press of %d frames: coin+start together %d, start first %d, early %d", p + 1, frames, both, start_before_coin, early);
        }
    {   /* A long press keeps Start until the key is let go. */
        PandoryKeys k; memset(&k, 0, sizeof k);
        pandory_keys_event(&k, PK_1, 1, 0);
        CHECK(game_buttons(&k, 3000) == 1, "long press: Start still held at 3 s, got %x", game_buttons(&k, 3000));
        pandory_keys_event(&k, PK_1, 0, 3001);
        CHECK(game_buttons(&k, 3300) == 0, "long press: Start off after release");
    }

    /* The 1+2 chord: the keys 3 frames apart give nothing to the game, the menu toggles once, presses work afterwards. */
    {
        PandoryKeys k; memset(&k, 0, sizeof k);
        unsigned toggle = 0, seen_toggle = 0, any = 0;
        pandory_keys_event(&k, PK_1, 1, 1000);
        pandory_keys_event(&k, PK_2, 1, 1050);
        for (uint32_t t = 1000; t < 2500; ++t) {
            any |= game_buttons(&k, t);
            pandory_keys_menu(&k, t, &toggle);
            if (toggle & 1) seen_toggle = 1;
        }
        CHECK(any == 0, "chord leaked %x to the game", any);
        CHECK(seen_toggle, "chord did not toggle the menu");
        pandory_keys_menu(&k, 2500, &toggle);
        CHECK(!(toggle & 1), "chord toggle level stuck");
        pandory_keys_event(&k, PK_2, 0, 2600);          /* one key let go, the other still held: stays dead */
        for (uint32_t t = 2600; t < 3400; ++t) any |= game_buttons(&k, t);
        CHECK(any == 0, "the held key of a chord must stay dead");
        pandory_keys_event(&k, PK_1, 0, 3500);
        pandory_keys_event(&k, PK_1, 1, 4000);
        unsigned got = 0;
        for (uint32_t t = 4000; t < 4500; ++t) got |= game_buttons(&k, t);
        CHECK((got & 1) && (got & 4), "after the chord a press must work again (got %x)", got);
        /* a second chord toggles again (the latch cleared) */
        pandory_keys_event(&k, PK_1, 0, 4600);
        pandory_keys_event(&k, PK_1, 1, 5000); pandory_keys_event(&k, PK_2, 1, 5020);
        unsigned again = 0;
        for (uint32_t t = 5020; t < 5100; ++t) { pandory_keys_menu(&k, t, &toggle); again |= toggle & 1; }
        CHECK(again, "second chord did not toggle");
    }

    /* Quit: Start held + button 4 (D), from either Start; D alone does not quit. */
    {
        PandoryKeys k; memset(&k, 0, sizeof k);
        pandory_keys_event(&k, PK_D, 1, 100); pandory_keys_event(&k, PK_D, 0, 200);
        CHECK(!k.quit, "D alone must not quit");
        pandory_keys_event(&k, PK_1, 1, 300); pandory_keys_event(&k, PK_D, 1, 400);
        CHECK(k.quit, "Start 1 + D must quit");
        PandoryKeys q; memset(&q, 0, sizeof q);
        pandory_keys_event(&q, PK_2, 1, 300); pandory_keys_event(&q, PK_D, 1, 400);
        CHECK(q.quit, "Start 2 + D must quit");
    }

    /* Menu levels and Select. */
    {
        struct { int sc; unsigned level; const char *name; } m[] = {
            { PK_UP, 1, "up" }, { PK_PAGEUP, 1, "P2 up" }, { PK_DOWN, 2, "down" }, { PK_PAGEDOWN, 2, "P2 down" },
            { PK_LEFT, 4, "left" }, { PK_HOME, 4, "P2 left" }, { PK_RIGHT, 8, "right" }, { PK_END, 8, "P2 right" },
            { PK_A, 16, "accept A" }, { PK_K, 16, "accept K" }, { PK_B, 32, "back B" }, { PK_L, 32, "back L" },
            { PK_C, 64, "page back C" }, { PK_M, 64, "page back M" }, { PK_D, 128, "page on D" }, { PK_N, 128, "page on N" },
            { PK_E, 256, "preview E" }, { PK_O, 256, "preview O" } };
        for (unsigned i = 0; i < sizeof m / sizeof m[0]; ++i) {
            PandoryKeys k; memset(&k, 0, sizeof k);
            unsigned t = 0;
            pandory_keys_event(&k, m[i].sc, 1, 10);
            unsigned got = pandory_keys_menu(&k, 10, &t);
            CHECK(got == m[i].level && t == 0, "menu %s: level %u toggle %u, wanted %u", m[i].name, got, t, m[i].level);
        }
        for (int sc = 0; sc < 2; ++sc) {
            PandoryKeys k; memset(&k, 0, sizeof k);
            unsigned t = 0;
            pandory_keys_event(&k, sc ? PK_9 : PK_I, 1, 10);
            pandory_keys_menu(&k, 10, &t);
            CHECK(t == 2, "Select %d: toggle %u, wanted 2", sc, t);
        }
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
