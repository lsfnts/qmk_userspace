#pragma once
#include "tapdance.c"

enum combos {
    BG_QU, // B + G -> Q_U tap dance
    COMBO_LENGTH
};
uint16_t COMBO_LEN = COMBO_LENGTH;
;
const uint16_t PROGMEM BG_QU_combo[] = {KC_B, KC_G, COMBO_END};

combo_t key_combos[] = {
    [BG_QU] = COMBO(BG_QU_combo, TD(Q_U)),
};