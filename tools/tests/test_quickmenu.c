/*
 * In-game quick menu: the state machine of src/gui/quickmenu_logic.h (which
 * buttons and fingers open it, move, act and close it, and when the game gets
 * its buttons back).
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
  qm_blocks(s, 0, 0);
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

/* A finger put down at (x, y), then lifted. */
static qm_action tap(qm_state *s, int x, int y) {
  qm_touch t = {1, x, y, 0};
  qm_action a = qm_touched(s, &t);
  if (a != QM_ACT_NONE)
    return a;
  t.fingers = 0;
  return qm_touched(s, &t);
}

/* Middle of a row of the page shown. */
static int row_x(void) {
  return QM_X + QM_W / 2;
}
static int row_y(const qm_state *s, qm_row row) {
  const qm_row *rows;
  int n = qm_rows(s->page, &rows);
  for (int i = 0; i < n; i++)
    if (rows[i] == row)
      return qm_row_y(s->page, i) + QM_ROW_H / 2;
  return -1;
}

static void test_touch(void) {
  qm_state s = {0};
  qm_touch t = {3, 100, 100, 0};

  qm_open(&s, 0);
  CHECK(qm_touched(&s, &t) == QM_ACT_NONE && !s.touching, "the fingers that opened the menu choose nothing");
  t.fingers = 0;
  CHECK(qm_touched(&s, &t) == QM_ACT_NONE && s.open, "nor when they are lifted");
  CHECK(tap(&s, row_x(), row_y(&s, QM_STATS)) == QM_ACT_NEXT_STATS && s.open && qm_selected_row(&s) == QM_STATS,
        "a finger on Statistics changes them and selects the row");
  CHECK(tap(&s, QM_X + 20, QM_Y + 20) == QM_ACT_NONE && s.open, "the title of the menu is not a row");
  CHECK(tap(&s, row_x(), row_y(&s, QM_QUIT)) == QM_ACT_NONE && s.confirm_quit, "a finger on Quit asks again");
  CHECK(tap(&s, row_x(), row_y(&s, QM_DISPLAY)) == QM_ACT_TOGGLE_DISPLAY && !s.confirm_quit,
        "another row cancels the question");
  tap(&s, row_x(), row_y(&s, QM_QUIT));
  CHECK(tap(&s, row_x(), row_y(&s, QM_QUIT)) == QM_ACT_QUIT && !s.open, "the second touch quits");

  qm_open(&s, 0);
  t = (qm_touch){0, 0, 0, 0};
  qm_touched(&s, &t);
  CHECK(tap(&s, row_x(), row_y(&s, QM_TOOLS)) == QM_ACT_NONE && s.page == QM_PAGE_TOOLS, "a finger opens the tools");
  CHECK(tap(&s, row_x(), row_y(&s, QM_MARK)) == QM_ACT_MARK && !s.open, "and chooses one");

  qm_open(&s, 0);
  qm_touched(&s, &t);
  t = (qm_touch){1, QM_X + QM_W + 100, 300, 0};
  qm_touched(&s, &t);
  CHECK(s.open && qm_blocks(&s, 0, 1), "a finger beside the menu: nothing until it is lifted");
  t.fingers = 0;
  CHECK(qm_touched(&s, &t) == QM_ACT_CLOSE && !s.open, "then it closes");
  CHECK(qm_blocks(&s, 0, 1), "a finger still down does not reach the game");
  CHECK(!qm_blocks(&s, 0, 0), "the next one does");

  /* every row is under the finger where it is drawn */
  const qm_row *rows;
  bool found = true, inside = true;
  for (int page = QM_PAGE_MAIN; page <= QM_PAGE_TOOLS; page++) {
    int n = qm_rows((qm_page)page, &rows);
    for (int i = 0; i < n; i++) {
      found = found && qm_row_at((qm_page)page, row_x(), qm_row_y((qm_page)page, i) + QM_ROW_H / 2) == i;
      inside = inside && qm_row_y((qm_page)page, i) + QM_ROW_H <= QM_Y + QM_H;
    }
  }
  CHECK(found, "each row is found where it is drawn");
  CHECK(inside, "and all of them fit in the menu");
}

static void test_three_fingers(void) {
  qm_fingers f = {0};
  qm_touch t = {0, 0, 0, 0};
#define AT(ms, n) (t.now_us = 1000000 + (ms) * 1000, t.fingers = (n), qm_three_fingers(&f, &t))
  CHECK(!AT(0, 0) && !AT(10, 1) && !AT(60, 2) && !AT(100, 3), "three fingers: not at once");
  CHECK(!AT(180, 3) && AT(230, 3), "but after 120 ms together");
  CHECK(!AT(300, 3) && !AT(900, 3), "only once while they stay down");
  CHECK(!AT(1000, 2) && !AT(1010, 3) && !AT(1400, 3), "one finger lifted and put back does not open it again");
  CHECK(!AT(1500, 0) && !AT(1600, 3) && AT(1730, 3), "all lifted: it can open again");
  CHECK(!AT(2000, 0) && !AT(2010, 1) && !AT(2500, 1) && !AT(2510, 3) && !AT(3000, 3),
        "a finger that was playing, then two more: nothing");
  CHECK(!AT(4000, 0) && !AT(4010, 3) && !AT(4050, 2) && !AT(4060, 3) && !AT(4150, 3) && AT(4185, 3),
        "a finger that bounces starts the 120 ms again");
  CHECK(!AT(5000, 0) && !AT(5010, 2) && !AT(5400, 2) && !AT(5410, 0) && !f.spent, "two fingers never open it");
#undef AT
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
  CHECK(!qm_blocks(&s, 0, 0), "closed: the game gets its buttons");

  int n = qm_rows(QM_PAGE_MAIN, &rows);
  CHECK(n == 8 && rows[0] == QM_RESUME && rows[n - 1] == QM_QUIT, "eight rows, from Resume to Quit");

  qm_open(&s, COMBO);
  CHECK(s.open && qm_selected_row(&s) == QM_RESUME, "opens on Resume");
  CHECK(qm_input(&s, COMBO, CONFIRM, CANCEL) == QM_ACT_NONE, "the held combination is not a press");
  CHECK(qm_blocks(&s, COMBO, 0), "open: the game gets nothing");
  CHECK(qm_input(&s, 0, CONFIRM, CANCEL) == QM_ACT_NONE, "releasing the combination: nothing");

  press(&s, SCE_CTRL_DOWN);
  CHECK(qm_selected_row(&s) == QM_DISPLAY && press(&s, CONFIRM) == QM_ACT_TOGGLE_DISPLAY && s.open,
        "second row: the display switched, the menu stays");
  press(&s, SCE_CTRL_DOWN);
  CHECK(qm_selected_row(&s) == QM_STATS && press(&s, CONFIRM) == QM_ACT_NEXT_STATS && s.open,
        "statistics: the next kind, the menu stays");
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
  CHECK(qm_blocks(&s, CONFIRM, 0), "closed with the button still held: the game gets nothing");
  CHECK(qm_blocks(&s, CONFIRM | SCE_CTRL_HEADPHONE, 0), "headphones do not count as a held button");
  CHECK(!qm_blocks(&s, SCE_CTRL_HEADPHONE, 0), "all released: the game gets its buttons again");

  open_menu(&s);
  CHECK(press(&s, CANCEL) == QM_ACT_CLOSE && !s.open, "cancel goes back to the game");
  CHECK(!qm_blocks(&s, 0, 0), "and the game gets its buttons");
  open_menu(&s);
  CHECK(press(&s, SCE_CTRL_SELECT) == QM_ACT_CLOSE, "SELECT closes it too");

  /* the rows that close the menu */
  static const struct { qm_row row; qm_action action; const char *what; } k_close[] = {
    {QM_RESUME, QM_ACT_CLOSE, "Resume closes the menu"},
    {QM_KEYBOARD, QM_ACT_KEYBOARD, "the keyboard closes the menu"},
    {QM_RESTART, QM_ACT_RESTART, "Restart the connection closes the menu"},
    {QM_PAUSE, QM_ACT_PAUSE, "pause closes the menu"},
  };
  for (unsigned i = 0; i < sizeof(k_close) / sizeof(k_close[0]); i++) {
    open_menu(&s);
    CHECK(go_to(&s, k_close[i].row) && press(&s, CONFIRM) == k_close[i].action && !s.open, k_close[i].what);
    CHECK(qm_blocks(&s, CONFIRM, 0), "the button that did it does not reach the game");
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
    CHECK(qm_blocks(&s, CONFIRM, 0), "the button that started it does not reach the game");
  }
  open_menu(&s);
  go_to(&s, QM_TOOLS);
  press(&s, CONFIRM);
  CHECK(press(&s, SCE_CTRL_SELECT) == QM_ACT_CLOSE && !s.open, "SELECT closes the menu from the tools too");

  /* swapped X and O: confirm is Circle */
  qm_blocks(&s, 0, 0);
  qm_open(&s, COMBO);
  qm_input(&s, 0, SCE_CTRL_CIRCLE, SCE_CTRL_CROSS);
  CHECK(qm_input(&s, SCE_CTRL_CIRCLE, SCE_CTRL_CIRCLE, SCE_CTRL_CROSS) == QM_ACT_CLOSE,
        "swapped buttons: Circle confirms Resume");

  test_touch();
  test_three_fingers();

  return TEST_END();
}
