#include "buttons_sheet.h"
#include "kit.h"
#include "../config.h"
#include "../i18n.h"
#include "../input/buttons.h"
#include "../log.h"

#include <stdio.h>
#include <stdlib.h>

static const char *const k_buttons[BTN_COUNT] = {
  N_("Cross"), N_("Circle"), N_("Square"), N_("Triangle"), N_("Up"), N_("Down"), N_("Left"), N_("Right"), "L", "R", "SELECT",
  "START", N_("Rear, top left"), N_("Rear, top right"), N_("Rear, bottom left"), N_("Rear, bottom right")};

/* The names of the controller the PC sees. */
static const char *sends_name(int sends) {
  static const char *const k_playstation[SENDS_COUNT] = {N_("Nothing"), N_("Cross"), N_("Circle"), N_("Square"),
    N_("Triangle"), N_("Up"), N_("Down"), N_("Left"), N_("Right"), "L1", "R1", "L2", "R2", "L3", "R3", "SHARE", "OPTIONS",
    N_("Home button"), N_("Touch pad click")};
  static const char *const k_xbox[SENDS_COUNT] = {
    [SENDS_CROSS] = "A", [SENDS_CIRCLE] = "B", [SENDS_SQUARE] = "X", [SENDS_TRIANGLE] = "Y", [SENDS_L1] = "LB",
    [SENDS_R1] = "RB", [SENDS_L2] = "LT", [SENDS_R2] = "RT", [SENDS_L3] = "LS", [SENDS_R3] = "RS", [SENDS_SELECT] = "Back",
    [SENDS_START] = "Start"};
  if (config.controller_type == 1 && k_xbox[sends])
    return k_xbox[sends];
  return tr(k_playstation[sends]);
}

static void pick(int button, uint8_t sends[BTN_COUNT]) {
  kit_choice choices[SENDS_COUNT];
  uint8_t usual[BTN_COUNT];
  buttons_usual(usual, false);
  int n = config.controller_type == 1 ? SENDS_PAD : SENDS_COUNT;   /* an Xbox controller has no touch pad */
  for (int i = 0; i < n; i++)
    choices[i] = (kit_choice){sends_name(i), NULL, false};
  int chosen = kit_pick(tr(k_buttons[button]), tr("What this button sends to the game"), choices, n, sends[button]);
  if (chosen >= 0)
    sends[button] = (uint8_t)chosen;
}

/* True when something was changed. */
static bool choose_buttons(const char *title, const char *sub, uint8_t sends[BTN_COUNT]) {
  enum { ROW_USUAL = BTN_COUNT + 1, ROW_SWAP };
  bool changed = false, again = false;
  int at = 0;
  for (;;) {
    sheet_row rows[BTN_COUNT + 3];
    int n = 0;
    memset(rows, 0, sizeof(rows));
    for (int i = 0; i < BTN_COUNT; i++) {
      rows[n] = (sheet_row){.id = i + 1, .kind = SHEET_VALUE, .label = tr(k_buttons[i])};
      snprintf(rows[n++].value, sizeof(rows[0].value), "%s", sends_name(sends[i]));
    }
    rows[n++] = (sheet_row){.kind = SHEET_GAP};
    rows[n++] = (sheet_row){.id = ROW_SWAP, .label = tr("Swap L and R with the rear pad")};
    rows[n++] = (sheet_row){.id = ROW_USUAL, .label = tr("Back to the usual layout")};
    at = kit_sheet(title, sub, rows, n, at, again);
    again = true;
    if (at <= 0)
      return changed;
    uint8_t before[BTN_COUNT];
    memcpy(before, sends, sizeof(before));
    if (at == ROW_USUAL)
      buttons_usual(sends, false);
    else if (at == ROW_SWAP)
      buttons_usual(sends, true);
    else
      pick(at - 1, sends);
    changed |= memcmp(before, sends, sizeof(before)) != 0;
  }
}

void buttons_sheet(const char *title, const char *sub, char *text, size_t n) {
  uint8_t sends[BTN_COUNT];
  char out[BUTTONS_TEXT];
  if (!buttons_read(text, sends) && !buttons_read(config.buttons, sends))
    buttons_usual(sends, config.swap_shoulder_buttons);
  choose_buttons(title, sub, sends);
  buttons_write(sends, out);
  snprintf(text, n, "%s", out);
}

void buttons_sheet_all(void) {
  uint8_t sends[BTN_COUNT];
  if (!buttons_read(config.buttons, sends))
    buttons_usual(sends, config.swap_shoulder_buttons);
  if (!choose_buttons(tr("Buttons"), tr("For all the games"), sends))
    return;
  free(config.mapping);   /* the file of buttons: one or the other */
  config.mapping = NULL;
  /* the usual layouts are kept as before: the versions before read them */
  config.swap_shoulder_buttons = buttons_are(sends, true);
  config.buttons[0] = 0;
  if (!buttons_are(sends, true) && !buttons_are(sends, false)) {
    char text[BUTTONS_TEXT];
    buttons_write(sends, text);
    snprintf(config.buttons, sizeof(config.buttons), "%s", text);
  }
  LOGI("input", "buttons: %s", config.buttons[0] ? config.buttons : config.swap_shoulder_buttons ? "L and R swapped" : "usual");
}

const char *buttons_all_name(void) {
  return config.buttons[0] ? tr("Chosen") : config.mapping ? tr("From a file")
         : config.swap_shoulder_buttons ? tr("L and R swapped") : tr("Usual");
}

const char *buttons_swapped_text(void) {
  static char text[BUTTONS_TEXT];
  uint8_t sends[BTN_COUNT];
  buttons_usual(sends, true);
  buttons_write(sends, text);
  return text;
}
