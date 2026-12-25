#ifndef QUICKMENU_LOGIC_H
#define QUICKMENU_LOGIC_H

/* The in-game quick menu's state machine: which button does what, kept free
 * of drawing and of Vita calls so that it is tested on a PC
 * (tools/tests/test_quickmenu.c). src/gui/quickmenu.c draws it and carries out
 * the actions.
 *
 * Two pages: what serves to play, and the measuring tools behind one row. */

#include <stdbool.h>
#include <stdint.h>
#include <psp2/ctrl.h>

typedef enum { QM_PAGE_MAIN, QM_PAGE_TOOLS } qm_page;

/* The rows of both pages. */
typedef enum {
  QM_RESUME, QM_DISPLAY, QM_STATS, QM_KEYBOARD, QM_RESTART, QM_TOOLS, QM_PAUSE, QM_QUIT,
  QM_LATENCY, QM_MARK, QM_TRACE
} qm_row;

/* What a button press asks the menu to do. */
typedef enum {
  QM_ACT_NONE,
  QM_ACT_CLOSE,         /* back to the game */
  QM_ACT_NEXT_STATS,    /* statistics on screen: none, light, full (the menu stays) */
  QM_ACT_TOGGLE_DISPLAY,/* display Smooth or Low latency, at once (the menu stays) */
  QM_ACT_KEYBOARD,      /* close, then open the keyboard */
  QM_ACT_RESTART,       /* close, then end this stream and start it again; the game keeps running */
  QM_ACT_LATENCY,       /* close, then start the press-to-picture test (or stop it) */
  QM_ACT_MARK,          /* close, after a marker in the statistics at the moment the menu opened */
  QM_ACT_TRACE,         /* close, then start the frame trace (or end it) */
  QM_ACT_PAUSE,         /* close, then pause the stream (VitaMoon's menus) */
  QM_ACT_QUIT,          /* close, then quit the game on the PC (confirmed) */
} qm_action;

typedef struct {
  bool open;
  bool confirm_quit;    /* "Quit the game" pressed once: the next press quits */
  bool wait_release;    /* closed: the game gets nothing until all is released */
  qm_page page;
  int selected;         /* position in the page */
  uint32_t prev;        /* buttons of the previous sample, for presses */
  bool touch_ready;     /* no finger left from before the menu opened */
  bool touching;        /* a finger is down since touch_ready */
  int touch_x, touch_y; /* where it is, or was lifted */
} qm_state;

/* The front panel, once per sample. */
typedef struct {
  int fingers;
  int x, y;             /* the first finger, in pixels of the screen */
  uint64_t now_us;
} qm_touch;

/* ---- where it is drawn, for the finger ---- */
#define QM_X       16
#define QM_Y       16
#define QM_W       360
#define QM_H       512
#define QM_ROWS_Y  (QM_Y + 70)
#define QM_ROW_H   42
#define QM_STEP    48
#define QM_GAP     8      /* before "Pause", which leaves the game */

/* The rows of a page, top to bottom; returns how many. */
static inline int qm_rows(qm_page page, const qm_row **rows) {
  static const qm_row k_main[] = {QM_RESUME, QM_DISPLAY, QM_STATS, QM_KEYBOARD, QM_RESTART, QM_TOOLS, QM_PAUSE, QM_QUIT};
  static const qm_row k_tools[] = {QM_LATENCY, QM_MARK, QM_TRACE};
  *rows = page == QM_PAGE_TOOLS ? k_tools : k_main;
  return page == QM_PAGE_TOOLS ? (int)(sizeof(k_tools) / sizeof(k_tools[0])) : (int)(sizeof(k_main) / sizeof(k_main[0]));
}

static inline qm_row qm_selected_row(const qm_state *s) {
  const qm_row *rows;
  int n = qm_rows(s->page, &rows);
  return rows[s->selected >= 0 && s->selected < n ? s->selected : 0];
}

/* Top of row i of a page. */
static inline int qm_row_y(qm_page page, int i) {
  return QM_ROWS_Y + i * QM_STEP + (page == QM_PAGE_MAIN && i >= 6 ? QM_GAP : 0);
}

/* The row under a finger: -1 elsewhere in the menu, -2 out of it. */
static inline int qm_row_at(qm_page page, int x, int y) {
  if (x < QM_X || x >= QM_X + QM_W || y < QM_Y || y >= QM_Y + QM_H)
    return -2;
  const qm_row *rows;
  int n = qm_rows(page, &rows);
  for (int i = 0; i < n; i++)
    if (y >= qm_row_y(page, i) && y < qm_row_y(page, i) + QM_STEP)
      return i;
  return -1;
}

/* ---- three fingers on the screen open it too ---- */

#define QM_FINGERS_WITHIN_US 250000   /* all three down this soon after the first */
#define QM_FINGERS_HOLD_US   120000   /* and together for this long */

typedef struct {
  uint64_t first_us, three_us;   /* 0: not yet */
  bool spent;                    /* opened, or too late: until every finger is lifted */
} qm_fingers;

static inline bool qm_three_fingers(qm_fingers *f, const qm_touch *t) {
  if (t->fingers == 0) {
    f->first_us = f->three_us = 0;
    f->spent = false;
    return false;
  }
  if (f->spent)
    return false;
  if (f->first_us == 0)
    f->first_us = t->now_us;
  if (t->fingers < 3) {
    f->three_us = 0;
    if (t->now_us - f->first_us > QM_FINGERS_WITHIN_US)
      f->spent = true;           /* a finger that plays: two more do not count */
    return false;
  }
  if (f->three_us == 0)
    f->three_us = t->now_us;
  if (t->now_us - f->three_us < QM_FINGERS_HOLD_US)
    return false;
  f->spent = true;
  return true;
}

/* The sixteen buttons. The other bits of a sample are states, not presses
 * (headphones plugged in, input taken by the system...): they are ignored. */
#define QM_BUTTONS 0x0000FFFFu

/* L + R + SELECT, without START (START + L + R pauses the stream). The Vita's
 * shoulder buttons read as L1 / R1 with the Ext2 calls of the input thread,
 * as L / R triggers otherwise: either counts. */
static inline bool qm_combo(uint32_t buttons) {
  bool l = buttons & (SCE_CTRL_L1 | SCE_CTRL_LTRIGGER);
  bool r = buttons & (SCE_CTRL_R1 | SCE_CTRL_RTRIGGER);
  return l && r && (buttons & SCE_CTRL_SELECT) && !(buttons & SCE_CTRL_START);
}

/* Opens the menu on its first row; the buttons held now are not presses. */
static inline void qm_open(qm_state *s, uint32_t held) {
  s->open = true;
  s->confirm_quit = false;
  s->wait_release = false;
  s->page = QM_PAGE_MAIN;
  s->selected = 0;
  s->prev = held & QM_BUTTONS;
  s->touch_ready = s->touching = false;
}

static inline void qm_close(qm_state *s) {
  s->open = false;
  s->confirm_quit = false;
  s->wait_release = true;
}

/* From the tools back to the row that opened them. */
static inline void qm_leave_tools(qm_state *s) {
  const qm_row *rows;
  int n = qm_rows(QM_PAGE_MAIN, &rows);
  s->page = QM_PAGE_MAIN;
  for (int i = 0; i < n; i++)
    if (rows[i] == QM_TOOLS)
      s->selected = i;
}

/* Confirm on the selected row. */
static inline qm_action qm_confirm(qm_state *s) {
  qm_action action;
  switch (qm_selected_row(s)) {
    case QM_STATS:
      return QM_ACT_NEXT_STATS;
    case QM_DISPLAY:
      return QM_ACT_TOGGLE_DISPLAY;
    case QM_TOOLS:
      s->page = QM_PAGE_TOOLS;
      s->selected = 0;
      return QM_ACT_NONE;
    case QM_QUIT:
      if (!s->confirm_quit) {
        s->confirm_quit = true;
        return QM_ACT_NONE;
      }
      action = QM_ACT_QUIT;
      break;
    case QM_KEYBOARD: action = QM_ACT_KEYBOARD; break;
    case QM_RESTART: action = QM_ACT_RESTART; break;
    case QM_LATENCY: action = QM_ACT_LATENCY; break;
    case QM_MARK: action = QM_ACT_MARK; break;
    case QM_TRACE: action = QM_ACT_TRACE; break;
    case QM_PAUSE: action = QM_ACT_PAUSE; break;
    default: action = QM_ACT_CLOSE; break;
  }
  qm_close(s);
  return action;
}

/* One sample of the buttons while the menu is open; confirm and cancel are the
 * buttons of the "Swap X & O" setting. Returns the action to carry out. */
static inline qm_action qm_input(qm_state *s, uint32_t buttons, uint32_t confirm, uint32_t cancel) {
  buttons &= QM_BUTTONS;
  uint32_t pressed = buttons & ~s->prev;
  s->prev = buttons;
  if (!s->open || !pressed)
    return QM_ACT_NONE;
  const qm_row *rows;
  int count = qm_rows(s->page, &rows);
  if (pressed & (SCE_CTRL_UP | SCE_CTRL_DOWN)) {
    s->selected = (s->selected + ((pressed & SCE_CTRL_UP) ? count - 1 : 1)) % count;
    s->confirm_quit = false;
    return QM_ACT_NONE;
  }
  if ((pressed & cancel) && s->page == QM_PAGE_TOOLS) {
    qm_leave_tools(s);
    return QM_ACT_NONE;
  }
  if (pressed & (cancel | SCE_CTRL_SELECT)) {
    qm_close(s);
    return QM_ACT_CLOSE;
  }
  return (pressed & confirm) ? qm_confirm(s) : QM_ACT_NONE;
}

/* One sample of the front panel while the menu is open: a finger lifted on a
 * row chooses it, out of the menu closes it. */
static inline qm_action qm_touched(qm_state *s, const qm_touch *t) {
  if (!s->open)
    return QM_ACT_NONE;
  if (t->fingers > 0) {
    if (s->touch_ready) {
      s->touching = true;
      s->touch_x = t->x;
      s->touch_y = t->y;
    }
    return QM_ACT_NONE;
  }
  s->touch_ready = true;
  if (!s->touching)
    return QM_ACT_NONE;
  s->touching = false;
  int row = qm_row_at(s->page, s->touch_x, s->touch_y);
  if (row == -2) {
    qm_close(s);
    return QM_ACT_CLOSE;
  }
  if (row < 0)
    return QM_ACT_NONE;
  if (row != s->selected)
    s->confirm_quit = false;
  s->selected = row;
  return qm_confirm(s);
}

/* True while the game must receive nothing: the menu is open, or it closed and
 * a button or a finger is still down (what closed it must not reach the game). */
static inline bool qm_blocks(qm_state *s, uint32_t buttons, int fingers) {
  if (s->open)
    return true;
  if (s->wait_release) {
    if ((buttons & QM_BUTTONS) || fingers > 0)
      return true;
    s->wait_release = false;
  }
  return false;
}

#endif // QUICKMENU_LOGIC_H
