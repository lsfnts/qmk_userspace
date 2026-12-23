// Asymmetric per-column debounce for the Dactyl Manuform 5x6.
//
// Key down: reported at once, then the column is ignored for DEBOUNCE ms.
// Key up:   reported once the column has been stable for DEBOUNCE ms, so a
//           switch that briefly loses contact while held is not typed twice.
//
// The keys of a column are pressed by the same finger, so a key down in a column
// that is waiting to report a key up means the finger has moved on: the key up is
// reported right away and the key down on the next scan, in that order.
//
// The thumb cluster is wired to the same columns as the finger keys, so it forms
// a group of its own. Otherwise T would delay R, and A would delay Space.
//
//   matrix row (per hand)   col 0  1  2  3  4  5
//   0-3  finger rows            F  F  F  F  F  F
//   4    bottom row             T  T  F  F  T  T    left uses 2-5, right uses 0-3
//   5    thumb cluster          T  T  T  T  T  T

#include "debounce.h"
#include "timer.h"
#include "util.h"

#ifndef DEBOUNCE
#    define DEBOUNCE 5
#endif

#if DEBOUNCE < 1 || DEBOUNCE > 255
#    error "asym_eager_defer_pc.c needs DEBOUNCE between 1 and 255"
#endif

_Static_assert(MATRIX_ROWS_PER_HAND == 6 && MATRIX_COLS == 6, "asym_eager_defer_pc.c only supports the 5x6 matrix");

// A set of groups is a bitmask: bits 0-5 are the finger columns, bit 6 the thumb.
#define GROUP_COUNT 7
#define THUMB_GROUP (1 << 6)
#define ALL_COLS 0x3F

// Columns of each row that belong to a finger; the rest belong to the thumb.
static const uint8_t finger_cols[MATRIX_ROWS_PER_HAND] = {0x3F, 0x3F, 0x3F, 0x3F, 0x0C, 0x00};

static uint8_t      timers[GROUP_COUNT];        // ms left for each group, 0 = idle
static uint8_t      running;                    // groups whose timer is not zero
static uint8_t      releasing;                  // groups whose timer is for a key up
static bool         recheck;                    // look at the matrix again even if it did not change
static matrix_row_t last_raw[MATRIX_ROWS_PER_HAND];

void debounce_init(void) {}

// Groups that the given keys of a row belong to.
static uint8_t groups_of(uint8_t row, uint8_t keys) {
    return (keys & finger_cols[row]) | ((keys & ~finger_cols[row]) ? THUMB_GROUP : 0);
}

// Keys of a row that belong to the given groups.
static uint8_t keys_of(uint8_t row, uint8_t groups) {
    return (groups & finger_cols[row]) | ((groups & THUMB_GROUP) ? (ALL_COLS & ~finger_cols[row]) : 0);
}

bool debounce(matrix_row_t raw[], matrix_row_t cooked[], bool changed) {
    // Nothing pending: skip the work, which is the case on nearly every scan.
    if (!changed && !recheck && !running) return false;

    static fast_timer_t last_time;

    fast_timer_t now     = timer_read_fast();
    uint8_t      elapsed = MIN(TIMER_DIFF_FAST(now, last_time), UINT8_MAX);
    last_time            = now;

    uint8_t touched = 0; // groups with a raw change in this scan
    if (changed) {
        for (uint8_t row = 0; row < MATRIX_ROWS_PER_HAND; row++) {
            touched |= groups_of(row, raw[row] ^ last_raw[row]);
            last_raw[row] = raw[row];
        }
    }

    uint8_t idle    = 0; // groups that can react to a change
    uint8_t settled = 0; // groups whose key up has been stable for long enough
    for (uint8_t i = 0; i < GROUP_COUNT; i++) {
        uint8_t group = 1 << i;

        if (timers[i] != 0) {
            if (releasing & touched & group) {
                timers[i] = 0; // not stable: start over
            } else if (timers[i] <= elapsed) {
                timers[i] = 0;
                recheck   = true;
                settled |= releasing & group;
            } else {
                timers[i] -= elapsed;
                continue;
            }
            releasing &= ~group;
            running &= ~group;
        }
        idle |= group;
    }

    if (!changed && !recheck) return false;
    recheck = false;

    uint8_t pressed  = 0;
    uint8_t released = 0;
    for (uint8_t row = 0; row < MATRIX_ROWS_PER_HAND; row++) {
        pressed |= groups_of(row, raw[row] & ~cooked[row]);
        released |= groups_of(row, cooked[row] & ~raw[row]);
    }
    pressed &= idle;
    released &= idle;

    uint8_t moved = pressed & released; // the finger went from one key to another
    uint8_t down  = pressed & ~moved;
    uint8_t up    = released & (moved | settled);
    uint8_t wait  = released & ~up;

    if (moved) recheck = true; // report the key down on the next scan

    for (uint8_t row = 0; row < MATRIX_ROWS_PER_HAND; row++) {
        uint8_t delta = raw[row] ^ cooked[row];
        cooked[row] ^= delta & ((raw[row] & keys_of(row, down)) | (~raw[row] & keys_of(row, up)));
    }

    for (uint8_t i = 0; i < GROUP_COUNT; i++) {
        if ((down | wait) & (1 << i)) timers[i] = DEBOUNCE;
    }
    releasing |= wait;
    running |= down | wait;

    return down || up;
}
