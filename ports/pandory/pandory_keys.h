/* Pandory DX cabinet keys for In the Hunt: pure functions of key events and a millisecond clock, no SDL needed
 * (tests/keys_test.c). Scancodes are SDL's: A-F = 4-9, I = 12, K-P = 14-19, 1/2 = 30/31, 9 = 38,
 * PageUp 75, Home 74, PageDown 78, End 77, Right 79, Left 80, Down 81, Up 82.
 *
 * Game (what world_window_poll returns, active high here, the caller inverts):
 *   held bits: 1 right, 2 left, 4 down, 8 up, 0x40 button 2, 0x80 button 1; player 2 the same << 8.
 *   buttons:   1 start 1, 2 start 2, 4 coin 1, 8 coin 2.
 * Player 1: arrows, A = button 1 (the game's Z), B = button 2 (the game's X).
 * Player 2: PageUp up, PageDown down, Home left, End right, K = button 1, L = button 2.
 * Start (1 / 2) is also the coin (the cabinet has no coin key): the press is held back 100 ms, then a coin for 67 ms,
 * a gap of 33 ms, then Start for at least 83 ms and as long as the key is held. A quick tap still gets through.
 * 1 and 2 together open and close the menu (chord): both filters are cancelled, nothing reaches the game.
 * Start held + D (button 4) quits. Select (I / 9) opens the menu, as the game's Esc does.
 * Buttons C, D, E, F do nothing in the game; in menus C/D page back/on and E previews (the game's Q/E/P).
 *
 * Menu levels (world_window_menu_buttons): 1 up, 2 down, 4 left, 8 right, 16 accept (A, K), 32 back (B, L),
 * 64 page back (C, M), 128 page on (D, N), 256 preview (E, O). Toggle: bit 0 = the 1+2 chord, bit 1 = Select. */
#ifndef PANDORY_KEYS_H
#define PANDORY_KEYS_H

#include <stdint.h>

enum {
    PK_A = 4, PK_B = 5, PK_C = 6, PK_D = 7, PK_E = 8, PK_F = 9, PK_I = 12, PK_K = 14, PK_L = 15, PK_M = 16, PK_N = 17,
    PK_O = 18, PK_P = 19, PK_1 = 30, PK_2 = 31, PK_9 = 38, PK_HOME = 74, PK_PAGEUP = 75, PK_END = 77, PK_PAGEDOWN = 78,
    PK_RIGHT = 79, PK_LEFT = 80, PK_DOWN = 81, PK_UP = 82, PK_KEYS = 128,
    PK_HOLD_MS = 100, PK_COIN_MS = 67, PK_GAP_MS = 33, PK_START_MS = 83, PK_TOGGLE_MS = 150
};

typedef struct {
    uint8_t down[PK_KEYS];
    /* Start filter, per player: press time of the running sequence, whether one runs, whether the key is dead
       until it is let go (a cancelled chord). */
    uint32_t start_at[2];
    uint8_t seq[2], dead[2], chord_latch;
    uint32_t toggle_until;
    int quit;
} PandoryKeys;

static inline int pk_is_start(int sc) { return sc == PK_1 || sc == PK_2; }

/* A key went down or up at time `now` (ms). Map at key-down; the filter keeps its own record until key-up. */
static inline void pandory_keys_event(PandoryKeys *k, int sc, int down, uint32_t now)
{
    if (sc < 0 || sc >= PK_KEYS) return;
    int was = k->down[sc];
    k->down[sc] = (uint8_t)(down != 0);
    if (down && !was) {
        if (pk_is_start(sc)) {
            int p = sc == PK_2, other = !p;
            if (k->down[other ? PK_2 : PK_1]) {          /* chord: cancel both, open or close the menu once */
                k->seq[0] = k->seq[1] = 0;
                k->dead[0] = k->dead[1] = 1;
                if (!k->chord_latch) { k->toggle_until = now + PK_TOGGLE_MS; k->chord_latch = 1; }
            } else if (!k->dead[p]) {
                k->start_at[p] = now;
                k->seq[p] = 1;
            }
        } else if (sc == PK_D && (k->down[PK_1] || k->down[PK_2])) k->quit = 1;
    }
    if (!down && pk_is_start(sc)) {
        int p = sc == PK_2;
        k->dead[p] = 0;                                   /* the key is let go: presses work again */
        if (!k->down[PK_1] && !k->down[PK_2]) k->chord_latch = 0;
    }
}

static inline unsigned pk_age(uint32_t now, uint32_t at) { return now - at; }

/* The coin and Start levels of one player's running sequence. */
static inline void pk_sequence(PandoryKeys *k, int p, uint32_t now, int *coin, int *start)
{
    *coin = *start = 0;
    if (!k->seq[p]) return;
    unsigned age = pk_age(now, k->start_at[p]);
    int held = k->down[p ? PK_2 : PK_1];
    if (age < PK_HOLD_MS) return;
    if (age < PK_HOLD_MS + PK_COIN_MS) { *coin = 1; return; }
    if (age < PK_HOLD_MS + PK_COIN_MS + PK_GAP_MS) return;
    if (held || age < PK_HOLD_MS + PK_COIN_MS + PK_GAP_MS + PK_START_MS) { *start = 1; return; }
    k->seq[p] = 0;                                         /* the sequence is over */
}

static inline void pandory_keys_game(PandoryKeys *k, uint32_t now, uint16_t *held, uint16_t *buttons)
{
    unsigned h = 0, b = 0;
    h |= (unsigned)(k->down[PK_RIGHT] | k->down[PK_LEFT] << 1 | k->down[PK_DOWN] << 2 | k->down[PK_UP] << 3 |
                    k->down[PK_B] << 6 | k->down[PK_A] << 7);
    h |= (unsigned)(k->down[PK_END] | k->down[PK_HOME] << 1 | k->down[PK_PAGEDOWN] << 2 | k->down[PK_PAGEUP] << 3 |
                    k->down[PK_L] << 6 | k->down[PK_K] << 7) << 8;
    for (int p = 0; p < 2; ++p) {
        int coin, start;
        pk_sequence(k, p, now, &coin, &start);
        if (start) b |= 1u << p;
        if (coin) b |= 4u << p;
    }
    *held = (uint16_t)h;
    *buttons = (uint16_t)b;
}

static inline unsigned pandory_keys_menu(const PandoryKeys *k, uint32_t now, unsigned *toggle)
{
    unsigned m = 0;
    m |= (k->down[PK_UP] | k->down[PK_PAGEUP]) ? 1u : 0;
    m |= (k->down[PK_DOWN] | k->down[PK_PAGEDOWN]) ? 2u : 0;
    m |= (k->down[PK_LEFT] | k->down[PK_HOME]) ? 4u : 0;
    m |= (k->down[PK_RIGHT] | k->down[PK_END]) ? 8u : 0;
    m |= (k->down[PK_A] | k->down[PK_K]) ? 16u : 0;
    m |= (k->down[PK_B] | k->down[PK_L]) ? 32u : 0;
    m |= (k->down[PK_C] | k->down[PK_M]) ? 64u : 0;
    m |= (k->down[PK_D] | k->down[PK_N]) ? 128u : 0;
    m |= (k->down[PK_E] | k->down[PK_O]) ? 256u : 0;
    unsigned t = (int32_t)(k->toggle_until - now) > 0 ? 1u : 0;
    t |= (k->down[PK_I] | k->down[PK_9]) ? 2u : 0;
    if (toggle) *toggle = t;
    return m;
}

#endif
