/* What the buttons send, and the dead zone of the sticks (src/input). */
#include "test.h"
#include "buttons.h"
#include "dead_zone.h"

int main(void) {
  TEST_BEGIN("buttons and dead zone");
  uint8_t s[BTN_COUNT], r[BTN_COUNT];
  char text[BUTTONS_TEXT];
  int flags;
  bool l2, r2;
  buttons_usual(s, false);
  THAT(buttons_are(s, false) && !buttons_are(s, true));
  buttons_send(s, 1u << BTN_TRIANGLE, &flags, &l2, &r2);
  THAT(flags == Y_FLAG && !l2 && !r2);
  buttons_send(s, (1u << BTN_COUNT) - 1, &flags, &l2, &r2);
  THAT(flags == (0xFFFF & ~SPECIAL_FLAG & ~0x0800) && l2 && r2);
  buttons_send(s, 0, &flags, &l2, &r2);
  THAT(flags == 0 && !l2 && !r2);
  buttons_usual(s, true);
  buttons_send(s, 1u << BTN_L | 1u << BTN_REAR_TR, &flags, &l2, &r2);
  THAT(flags == RB_FLAG && l2 && !r2);
  /* two buttons that send the same: held until both are lifted */
  buttons_usual(s, false);
  s[BTN_SQUARE] = SENDS_CROSS;
  s[BTN_REAR_BL] = SENDS_NOTHING;
  s[BTN_SELECT] = SENDS_PAD;
  buttons_send(s, 1u << BTN_SQUARE | 1u << BTN_CROSS | 1u << BTN_REAR_BL, &flags, &l2, &r2);
  THAT(flags == A_FLAG);
  buttons_send(s, 1u << BTN_SELECT, &flags, &l2, &r2);
  THAT(flags == TOUCHPAD_FLAG);
  /* written and read */
  buttons_write(s, text);
  THAT(strlen(text) == BTN_COUNT && buttons_read(text, r) && memcmp(s, r, sizeof(s)) == 0);
  THAT(!buttons_read("", r) && buttons_are(r, false));
  THAT(!buttons_read(NULL, r) && !buttons_read("abc", r) && !buttons_read("zzzzzzzzzzzzzzzz", r) && buttons_are(r, false));

  short x = 1200, y = -900;
  stick_dead_zone(&x, &y, 0);
  THAT(x == 1200 && y == -900);
  stick_dead_zone(&x, &y, 10);
  THAT(x == 0 && y == 0);
  x = 32640; y = 0;
  stick_dead_zone(&x, &y, 20);
  THAT(x > 32500 && y == 0);
  x = -32640; y = 32640;   /* a corner */
  stick_dead_zone(&x, &y, 20);
  THAT(x < -32000 && y > 32000);
  /* just outside: starts from nothing, no jump; then always further */
  int before = -1, bad = 0;
  for (int i = 0; i <= 32640; i += 128) {
    x = (short)i; y = 0;
    stick_dead_zone(&x, &y, 15);
    bad += x < before || (before == 0 && x > 200);
    before = x;
  }
  THAT(bad == 0);
  /* the direction is kept */
  x = 12000; y = 9000;
  stick_dead_zone(&x, &y, 25);
  THAT(x * 3 - y * 4 < 8 && y * 4 - x * 3 < 8);
  return TEST_END();
}
