#include "option_test.h"
#include "option_test_logic.h"
#include "config.h"
#include "i18n.h"
#include "log.h"
#include "gui/gamesay.h"
#include "gui/kit.h"
#include "gui/say.h"
#include "video/stream_stats.h"
#include "video/vita.h"

#include <stdio.h>
#include <string.h>

static tried_option asked = TRY_NOTHING, running = TRY_NOTHING;
static option_course course;
static int usual_display;

void option_test_ask(tried_option which) {
  asked = which;
}

tried_option option_test_asked(void) {
  return asked;
}

const char *option_test_name(tried_option which) {
  switch (which) {
    case TRY_SIGNAL: return tr("Decoder's signal");
    case TRY_DIRECT: return tr("Direct display");
    case TRY_LOW_LATENCY: return tr("Lowest latency");
    default: return tr("None");
  }
}

static void turn(tried_option which, bool on) {
  switch (which) {
    case TRY_SIGNAL: vitavideo_use_signal(on); break;
    case TRY_DIRECT: vitavideo_use_direct(on); break;
    case TRY_LOW_LATENCY:
      vitavideo_request_display_mode(on ? DISPLAY_MODE_LOW_LATENCY : DISPLAY_MODE_SMOOTH);
      break;
    default: return;
  }
  if (on)
    trial_begin();
}

/* As the settings have it. */
static void turn_back(tried_option which) {
  switch (which) {
    case TRY_SIGNAL: vitavideo_use_signal(config.decoder_signal); break;
    case TRY_DIRECT: vitavideo_use_direct(config.direct_display); break;
    case TRY_LOW_LATENCY: vitavideo_request_display_mode(usual_display); break;
    default: break;
  }
}

void option_test_drop(void) {
  running = TRY_NOTHING;
}

bool option_test_wants(tried_option which) {
  return asked == which || running == which;
}

void option_test_begin(void) {
  if (running != TRY_NOTHING)
    return;   /* the game was paused: it goes on */
  running = asked;
  if (running == TRY_NOTHING)
    return;
  asked = TRY_NOTHING;   /* once */
  usual_display = config.display_mode;
  course_begin(&course);
  LOGI("test", "test of an option (%d): off, on, off, %d s each", running, OPTION_TEST_PART_MS / 1000);
}

void option_test_tick(void) {
  if (running == TRY_NOTHING)
    return;
  stream_totals now;
  if (!stream_stats_totals(&now))
    return;
  /* the first part is without it, whatever the settings; a stream started again
   * begins with the settings */
  if (course.part < 0 || (course.part < OPTION_TEST_PARTS && now.ms < course.since_ms))
    turn(running, course_on(&course));
  char text[160];
  switch (course_look(&course, &now)) {
    case COURSE_PART:
      turn(running, course_on(&course));
      snprintf(text, sizeof(text), tr("Test of %s: part %d of 3, %s"), option_test_name(running), course.part + 1,
               course_on(&course) ? tr("on") : tr("off"));
      gamesay(text, 4000);
      break;
    case COURSE_OVER:
      turn_back(running);
      snprintf(text, sizeof(text), tr("Test of %s: over. The result comes when you leave the game."), option_test_name(running));
      gamesay(text, 6000);
      break;
    default: break;
  }
}

static const char *verdict_text(option_verdict v) {
  switch (v) {
    case OPTION_QUICKER: return tr("Quicker with it, and as smooth.");
    case OPTION_QUICKER_ROUGHER: return tr("Quicker with it, but less smooth.");
    case OPTION_SLOWER: return tr("Slower with it: better left off.");
    case OPTION_ROUGHER: return tr("Less smooth with it, and no quicker: better left off.");
    case OPTION_SMOOTHER: return tr("Smoother with it, and no slower.");
    default: return tr("No difference beyond what changes by itself.");
  }
}

static void turn_on_for_good(tried_option which) {
  switch (which) {
    case TRY_SIGNAL: config.decoder_signal = true; break;
    case TRY_DIRECT: config.direct_display = true; break;
    case TRY_LOW_LATENCY: config.display_mode = DISPLAY_MODE_LOW_LATENCY; break;
    default: return;
  }
  config_save(config_path, &config);
}

void option_test_end(void) {
  tried_option which = running;
  running = TRY_NOTHING;
  if (which == TRY_NOTHING)
    return;
  char title[96], text[400];
  snprintf(title, sizeof(title), tr("Test of %s"), option_test_name(which));
  if (course.part < OPTION_TEST_PARTS) {
    kit_error(title, "%s", tr("It was cut short: it takes ten minutes of the same game. Ask for it again in Settings, Advanced."));
    return;
  }
  if ((which == TRY_SIGNAL && vitavideo_signal_refused()) || (which == TRY_DIRECT && vitavideo_direct_refused())) {
    kit_error(title, "%s", tr("The Vita refused it: it stays off."));
    return;
  }
  option_result r = option_judge(course.done);
  LOGI("test", "off %.1f ms %.1f fps, on %.1f ms %.1f fps, changes by itself %.1f ms %.1f fps: verdict %d",
       r.off.delay_ms, r.off.fps, r.on.delay_ms, r.on.fps, r.delay_noise, r.fps_noise, r.verdict);
  if (r.verdict == OPTION_CUT_SHORT) {
    kit_error(title, "%s", tr("Too few pictures were measured to say anything."));
    return;
  }
  char off_ms[16], off_fps[16], on_ms[16], on_fps[16];
  say_tenths((int)(r.off.delay_ms * 10 + 0.5f), off_ms, sizeof(off_ms));
  say_tenths((int)(r.off.fps * 10 + 0.5f), off_fps, sizeof(off_fps));
  say_tenths((int)(r.on.delay_ms * 10 + 0.5f), on_ms, sizeof(on_ms));
  say_tenths((int)(r.on.fps * 10 + 0.5f), on_fps, sizeof(on_fps));
  snprintf(text, sizeof(text), tr("On the Vita: %s ms without it, %s with it. Pictures a second: %s, then %s. %s"), off_ms,
           on_ms, off_fps, on_fps, verdict_text(r.verdict));
  bool good = r.verdict == OPTION_QUICKER || r.verdict == OPTION_SMOOTHER;
  const char *const buttons[] = {tr("Leave it off"), tr("Turn it on")};
  if (kit_message(MSG_INFO, title, text, buttons, 2, good ? 1 : 0) == 1)
    turn_on_for_good(which);
}

/* ---------------- the net under the options on trial ---------------- */

#define TRIAL_HELD_MS 60000

static bool marked = false;
static unsigned seen_ms;      /* pictures have come for so long since the mark */

static void mark_path(char *out, size_t n) {
  size_t l = strlen(config.key_dir);
  snprintf(out, n, "%s%strial.txt", config.key_dir, l && config.key_dir[l - 1] == '/' ? "" : "/");
}

void trial_begin(void) {
  if (!config.decoder_signal && !config.direct_display && running == TRY_NOTHING)
    return;
  char path[600];
  mark_path(path, sizeof(path));
  FILE *f = fopen(path, "w");
  if (!f)
    return;
  fclose(f);
  marked = true;
  seen_ms = 0;
}

void trial_seen(unsigned ms) {
  if (marked && (seen_ms += ms) >= TRIAL_HELD_MS)
    trial_held();
}

void trial_held(void) {
  if (!marked)
    return;
  char path[600];
  mark_path(path, sizeof(path));
  remove(path);
  marked = false;
}

bool trial_failed(void) {
  char path[600];
  mark_path(path, sizeof(path));
  if (remove(path) != 0)
    return false;
  LOGW("test", "the last game ended badly with an option on trial: they are turned off");
  config.decoder_signal = config.direct_display = false;
  config_save(config_path, &config);
  return true;
}
