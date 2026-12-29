/*
 * What each button of the Vita sends to the game, when it is not the usual one.
 * Kept as a text of one letter a button (config.h, game_options.txt): "" is the
 * usual layout. No Vita code: tools/tests/test_buttons.c.
 */
#pragma once

#include <Limelight.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef enum {
  BTN_CROSS, BTN_CIRCLE, BTN_SQUARE, BTN_TRIANGLE, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_L, BTN_R, BTN_SELECT,
  BTN_START, BTN_REAR_TL, BTN_REAR_TR, BTN_REAR_BL, BTN_REAR_BR, BTN_COUNT
} vita_button;

typedef enum {
  SENDS_NOTHING, SENDS_CROSS, SENDS_CIRCLE, SENDS_SQUARE, SENDS_TRIANGLE, SENDS_UP, SENDS_DOWN, SENDS_LEFT, SENDS_RIGHT,
  SENDS_L1, SENDS_R1, SENDS_L2, SENDS_R2, SENDS_L3, SENDS_R3, SENDS_SELECT, SENDS_START, SENDS_HOME, SENDS_PAD,
  SENDS_COUNT
} button_sends;

#define BUTTONS_TEXT (BTN_COUNT + 1)

/* The usual layout; swapped: L and R change places with the top of the rear pad. */
static inline void buttons_usual(uint8_t sends[BTN_COUNT], bool swapped) {
  static const uint8_t k_usual[BTN_COUNT] = {SENDS_CROSS, SENDS_CIRCLE, SENDS_SQUARE, SENDS_TRIANGLE, SENDS_UP, SENDS_DOWN,
    SENDS_LEFT, SENDS_RIGHT, SENDS_L1, SENDS_R1, SENDS_SELECT, SENDS_START, SENDS_L2, SENDS_R2, SENDS_L3, SENDS_R3};
  memcpy(sends, k_usual, sizeof(k_usual));
  if (swapped) {
    sends[BTN_L] = SENDS_L2;
    sends[BTN_R] = SENDS_R2;
    sends[BTN_REAR_TL] = SENDS_L1;
    sends[BTN_REAR_TR] = SENDS_R1;
  }
}

static inline bool buttons_are(const uint8_t sends[BTN_COUNT], bool swapped) {
  uint8_t usual[BTN_COUNT];
  buttons_usual(usual, swapped);
  return memcmp(sends, usual, sizeof(usual)) == 0;
}

/* False, and the usual layout, when the text is not one. */
static inline bool buttons_read(const char *text, uint8_t sends[BTN_COUNT]) {
  buttons_usual(sends, false);
  if (!text || strlen(text) != BTN_COUNT)
    return false;
  for (int i = 0; i < BTN_COUNT; i++)
    if (text[i] < 'a' || text[i] >= 'a' + SENDS_COUNT)
      return false;
  for (int i = 0; i < BTN_COUNT; i++)
    sends[i] = (uint8_t)(text[i] - 'a');
  return true;
}

static inline void buttons_write(const uint8_t sends[BTN_COUNT], char text[BUTTONS_TEXT]) {
  for (int i = 0; i < BTN_COUNT; i++)
    text[i] = (char)('a' + sends[i]);
  text[BTN_COUNT] = 0;
}

/* held: one bit a button of the Vita. What the game's controller then holds. */
static inline void buttons_send(const uint8_t sends[BTN_COUNT], uint32_t held, int *flags, bool *l2, bool *r2) {
  static const int k_flags[SENDS_COUNT] = {
    [SENDS_CROSS] = A_FLAG, [SENDS_CIRCLE] = B_FLAG, [SENDS_SQUARE] = X_FLAG, [SENDS_TRIANGLE] = Y_FLAG,
    [SENDS_UP] = UP_FLAG, [SENDS_DOWN] = DOWN_FLAG, [SENDS_LEFT] = LEFT_FLAG, [SENDS_RIGHT] = RIGHT_FLAG,
    [SENDS_L1] = LB_FLAG, [SENDS_R1] = RB_FLAG, [SENDS_L3] = LS_CLK_FLAG, [SENDS_R3] = RS_CLK_FLAG,
    [SENDS_SELECT] = BACK_FLAG, [SENDS_START] = PLAY_FLAG, [SENDS_HOME] = SPECIAL_FLAG, [SENDS_PAD] = TOUCHPAD_FLAG};
  *flags = 0;
  *l2 = *r2 = false;
  for (int i = 0; i < BTN_COUNT; i++) {
    if (!(held & (1u << i)))
      continue;
    *flags |= k_flags[sends[i]];
    *l2 |= sends[i] == SENDS_L2;
    *r2 |= sends[i] == SENDS_R2;
  }
}
