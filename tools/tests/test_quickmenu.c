/*
 * In-game quick menu: the state machine of src/gui/quickmenu_logic.h (which
 * buttons open it, move, act and close it, and when the game gets its buttons
 * back).
 */
#include "test.h"
#include "quickmenu_logic.h"

#define CONFIRM SCE_CTRL_CROSS
#define CANCEL  SCE_CTRL_CIRCLE
#define COMBO   (SCE_CTRL_SELECT | SCE_CTRL_L1 | SCE_CTRL_R1)

/* One press of a button: down, then up. */
static qm_action press(qm_state *s, uint32_t button) {
  qm_action a = qm_input(s, button, CONFIRM, CANCEL);
  if (a == QM_ACT_NONE)
    a = qm_input(s, 0, CONFIRM, CANCEL);
  else
    qm_input(s, 0, CONFIRM, CANCEL);
  return a;
}

/* Opens the menu, as the combination does, and lets it go. */
static void open_menu(qm_state *s) {
  qm_blocks(s, 0);
  qm_open(s, COMBO);
  qm_input(s, 0, CONFIRM, CANCEL);
}

/* Down until the row is selected; false when the page does not have it. */
static bool go_to(qm_state *s, qm_row row) {
  const qm_row *rows;
  int n = qm_rows(s->page, &rows);
  for (int i = 0; i < n && qm_selected_row(s) != row; i++)
    press(s, SCE_CTRL_DOWN);
  return qm_selected_row(s) == row;
}

int main(void) {
  TEST_BEGIN("quick menu");
  qm_state s = {0};
  const qm_row *rows;

  CHECK(qm_combo(COMBO), "L + R + SELECT opens it");
  CHECK(qm_combo(SCE_CTRL_SELECT | SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER), "L / R read as triggers count too");
  CHECK(qm_combo(COMBO | SCE_CTRL_HEADPHONE), "headphones plugged in do not matter");
  CHECK(!qm_combo(COMBO | SCE_CTRL_START), "with START it is the pause, not the menu");
  CHECK(!qm_combo(SCE_CTRL_SELECT | SCE_CTRL_L1), "L + SELECT alone: nothing");
  CHECK(!qm_blocks(&s, 0), "closed: the game gets its buttons");

  int n = qm_rows(QM_PAGE_MAIN, &rows);
  CHECK(n == 8 && rows[0] == QM_RESUME && rows[n - 1] == QM_QUIT, "eight rows, from Back to the game to Quit");

  qm_open(&s, COMBO);
  CHECK(s.open && qm_selected_row(&s) == QM_RESUME, "opens on Back to the game");
  CHECK(qm_input(&s, COMBO, CONFIRM, CANCEL) == QM_ACT_NONE, "the held combination is not a press");
  CHECK(qm_blocks(&s, COMBO), "open: the game gets nothing");
  CHECK(qm_input(&s, 0, CONFIRM, CANCEL) == QM_ACT_NONE, "releasing the combination: nothing");

  press(&s, SCE_CTRL_DOWN);
  CHECK(qm_selected_row(&s) == QM_DISPLAY && press(&s, CONFIRM) == QM_ACT_TOGGLE_DISPLAY && s.open,
        "second row: the display switched, the menu stays");
  press(&s, SCE_CTRL_DOWN);
  CHECK(qm_selected_row(&s) == QM_STATS && press(&s, CONFIRM) == QM_ACT_TOGGLE_STATS && s.open,
        "statistics toggled, the menu stays");
  press(&s, SCE_CTRL_UP);
  press(&s, SCE_CTRL_UP);
  press(&s, SCE_CTRL_UP);
  CHECK(qm_selected_row(&s) == QM_QUIT, "up from the top wraps to Quit");
  CHECK(press(&s, CONFIRM) == QM_ACT_NONE && s.confirm_quit && s.open, "first press on Quit asks again");
  press(&s, SCE_CTRL_DOWN);
  CHECK(!s.confirm_quit && qm_selected_row(&s) == QM_RESUME, "moving away cancels the question");
  press(&s, SCE_CTRL_UP);
  press(&s, CONFIRM);
  CHECK(qm_input(&s, CONFIRM, CONFIRM, CANCEL) == QM_ACT_QUIT && !s.open, "second press quits and closes");
  CHECK(qm_blocks(&s, CONFIRM), "closed with the button still held: the game gets nothing");
  CHECK(qm_blocks(&s, CONFIRM | SCE_CTRL_HEADPHONE), "headphones do not count as a held button");
  CHECK(!qm_blocks(&s, SCE_CTRL_HEADPHONE), "all released: the game gets its buttons again");

  open_menu(&s);
  CHECK(press(&s, CANCEL) == QM_ACT_CLOSE && !s.open, "cancel goes back to the game");
  CHECK(!qm_blocks(&s, 0), "and the game gets its buttons");
  open_menu(&s);
  CHECK(press(&s, SCE_CTRL_SELECT) == QM_ACT_CLOSE, "SELECT closes it too");

  /* the rows that close the menu */
  static const struct { qm_row row; qm_action action; const char *what; } k_close[] = {
    {QM_RESUME, QM_ACT_CLOSE, "Back to the game closes the menu"},
    {QM_KEYBOARD, QM_ACT_KEYBOARD, "the keyboard closes the menu"},
    {QM_RESTART, QM_ACT_RESTART, "Restart the connection closes the menu"},
    {QM_PAUSE, QM_ACT_PAUSE, "pause closes the menu"},
  };
  for (unsigned i = 0; i < sizeof(k_close) / sizeof(k_close[0]); i++) {
    open_menu(&s);
    CHECK(go_to(&s, k_close[i].row) && press(&s, CONFIRM) == k_close[i].action && !s.open, k_close[i].what);
    CHECK(qm_blocks(&s, CONFIRM), "the button that did it does not reach the game");
  }

  /* the measuring tools: a page of their own */
  open_menu(&s);
  CHECK(go_to(&s, QM_TOOLS) && press(&s, CONFIRM) == QM_ACT_NONE && s.open && s.page == QM_PAGE_TOOLS,
        "the tools open in the menu");
  CHECK(qm_selected_row(&s) == QM_LATENCY, "on the delay test");
  CHECK(press(&s, CANCEL) == QM_ACT_NONE && s.open && s.page == QM_PAGE_MAIN && qm_selected_row(&s) == QM_TOOLS,
        "cancel goes back to the row that opened them");
  static const struct { qm_row row; qm_action action; const char *what; } k_tools[] = {
    {QM_LATENCY, QM_ACT_LATENCY, "the delay test closes the menu"},
    {QM_MARK, QM_ACT_MARK, "the marker closes the menu"},
    {QM_TRACE, QM_ACT_TRACE, "the frame trace closes the menu"},
  };
  for (unsigned i = 0; i < sizeof(k_tools) / sizeof(k_tools[0]); i++) {
    open_menu(&s);
    CHECK(s.page == QM_PAGE_MAIN, "the menu always opens on its first page");
    go_to(&s, QM_TOOLS);
    press(&s, CONFIRM);
    CHECK(go_to(&s, k_tools[i].row) && press(&s, CONFIRM) == k_tools[i].action && !s.open, k_tools[i].what);
    CHECK(qm_blocks(&s, CONFIRM), "the button that started it does not reach the game");
  }
  open_menu(&s);
  go_to(&s, QM_TOOLS);
  press(&s, CONFIRM);
  CHECK(press(&s, SCE_CTRL_SELECT) == QM_ACT_CLOSE && !s.open, "SELECT closes the menu from the tools too");

  /* swapped X and O: confirm is Circle */
  qm_blocks(&s, 0);
  qm_open(&s, COMBO);
  qm_input(&s, 0, SCE_CTRL_CIRCLE, SCE_CTRL_CROSS);
  CHECK(qm_input(&s, SCE_CTRL_CIRCLE, SCE_CTRL_CIRCLE, SCE_CTRL_CROSS) == QM_ACT_CLOSE,
        "swapped buttons: Circle confirms Back to the game");

  return TEST_END();
}
