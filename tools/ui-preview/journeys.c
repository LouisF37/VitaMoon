/*
 * Journeys: what a user does from the menus to the end of a game, run through
 * the real menus and the real src/connection.c against the PC of fake_pc.c.
 *
 * A journey gives the answers to the screens in the order they come (sections,
 * sheets, start, messages), what happens meanwhile on the other threads
 * (quick menu, stream lost, stream ended by the PC) and what the Vita must have
 * asked the PC, in order. A step missing, a request that should not have been
 * made, a screen nobody expected, a hang or a stream left open is reported on
 * stderr ("journey <name>: ..."), which tools/ui-preview/run.sh collects.
 */
#include "preview.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <Limelight.h>
#include "connection.h"
#include "device.h"
#include "errors.h"
#include "gui/quickmenu.h"
#include "gui/shell.h"
#include "check_host.h"
#include "config.h"
#include "option_test.h"

extern unsigned long long preview_frozen_at;

#define X   SCE_CTRL_CROSS
#define O   SCE_CTRL_CIRCLE
#define TRI SCE_CTRL_TRIANGLE
#define SQ  SCE_CTRL_SQUARE
#define UP  SCE_CTRL_UP
#define DN  SCE_CTRL_DOWN
#define LT  SCE_CTRL_LEFT
#define RT  SCE_CTRL_RIGHT
#define RTR SCE_CTRL_RTRIGGER
#define LTR SCE_CTRL_LTRIGGER
#define W   0x80000000u   /* not a button: a second with nothing pressed */

/* ---------------- what happens on the other threads ---------------- */

typedef enum { AT_PLAYING = 1, AT_PAUSED, AT_RECONNECTING, AT_MENUS } bg_when;
typedef enum {
  DO_PAUSE = 1,   /* quick menu: Pause */
  DO_QUIT,        /* quick menu: Quit the game, twice */
  DO_RESTART,     /* quick menu: Restart the connection; arg: how many connections fail then */
  DO_DISPLAY,     /* quick menu: the other display */
  DO_LOSE_AND_QUIT,   /* the stream is lost just before the user quits the game */
  DO_LOSE,        /* moonlight-common-c ends the stream with an error (Wi-Fi drop) */
  DO_PC_ENDS,     /* the PC ends the stream; arg 1: the game was closed on it */
  DO_CANCEL,      /* the user presses O */
  DO_CLOSE_GAME,  /* the game is closed on the PC while no stream runs */
  DO_LOSE_CLOSED, /* the stream is lost and the game closed on the PC meanwhile */
  DO_FREEZE,      /* the pictures stop, the connection holds */
  DO_WAKE,        /* the PC answers from now on */
} bg_do;

typedef struct {
  bg_when when;
  unsigned after_ms;   /* in that state for this long */
  bg_do what;
  int arg;
  int refuse_after;    /* the PC then refuses this many launch or resume requests */
} bg_event;

/* ---------------- journeys ---------------- */

#define MAX_ITEMS 24
#define MAX_BUTTONS 20

typedef struct {
  const char *kind;            /* "games", "settings", "sheet", "start", "alert", "confirm"... */
  unsigned buttons[MAX_BUTTONS];   /* pressed one after the other, 0 ends the list */
} answer;

typedef struct {
  const char *name;
  preview_pc_t pc;             /* the PC when the journey starts */
  answer answers[MAX_ITEMS];
  bg_event events[8];
  const char *expect[MAX_ITEMS];   /* log lines in order; "text*" matches a start */
  bool away;                   /* the Away connection (config.away) */
  const char *external;        /* the PC's Internet address ("" when none) */
  tried_option tries;          /* a test asked for before; it must be turned on at the end when it lasted */
  bool plain;                  /* the plain layout */
  bool wifi_off;               /* the Vita has no Wi-Fi */
  bool can_wake;               /* its network address is known */
  const char *vita_ip;         /* the Vita is on another network */
  bool no_pc;                  /* the first launch */
  bool bad_key;                /* the pairing files are there and cannot be read */
  int saved_display;           /* the display the settings file must have at the end, 0: not looked at */
  bool asked_before;           /* the start relies on what the PC has just said */
  bool still_paired;           /* the PC must still be in the list, paired, at the end */
} journey;

/* Games opens on the large card: the game last played, 1000 (Final Fantasy
 * IX). The covers under it: 1000, 1001, 1002, 1007, 1006... */
#define PC_IDLE    {.answers = true, .paired = true, .pair_result = GS_OK}
#define PC_RUNNING {.answers = true, .paired = true, .running = 1000, .pair_result = GS_OK}
#define PC_OFF     {.answers = false, .paired = true, .pair_result = GS_OK}

static const journey k_journeys[] = {
  {"j_play", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 5000, DO_PC_ENDS, 1}},
   {"games", "start", "open 192.168.1.24:47989", "launch 1000", "bitrate 8000", "connect", "stop", "games"}},

  {"j_play_another", PC_IDLE,
   {{"games", {DN, RT, RT, X}}},
   {{AT_PLAYING, 5000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1002", "connect", "stop", "games"}},

  /* a bad session lowers the bitrate of its game with one button; the others keep theirs */
  {"j_lower_bitrate", PC_IDLE,
   {{"games", {O, DN, DN, X}}, {"sessions", {DN, DN, DN, DN, SQ, X}}, {"sessions", {UP, UP, UP, X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "sessions", "start", "launch 1007", "bitrate 6000", "connect", "stop", "sessions",
    "start", "launch 1000", "bitrate 8000", "connect", "stop", "sessions"}},

  /* a hidden game is no longer the one offered first */
  {"j_hide_game", PC_IDLE,
   {{"games", {TRI, UP, X, W, X}}, {"sheet"}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1001", "connect", "stop", "games"}},

  /* Help, About: a new version is offered, downloaded, installed, started */
  {"j_update", PC_IDLE,
   {{"games", {O, DN, DN, DN, DN, X}}, {"help", {DN, DN, DN, DN, DN, X}}, {"update", {W, W, W, W, W, W, X}}, {"alert", {X}}},
   {{0}},
   {"games", "help", "update 1", "update", "update 4", "update 6", "restart", "alert: The new version is installed"}},

  /* ... "Later": nothing is downloaded; and not while a game is paused */
  {"j_update_later", PC_IDLE,
   {{"games", {O, DN, DN, DN, DN, X}}, {"help", {DN, DN, DN, DN, DN, X}}, {"update", {W, W, W, W, W, W, LT, X}}},
   {{0}},
   {"games", "help", "update 1", "update"}},
  {"j_update_paused", PC_IDLE,
   {{"games", {X}}, {"games", {O, DN, DN, DN, DN, X}}, {"help", {DN, DN, DN, DN, DN, X}},
    {"update", {W, W, W, W, W, W, X}}, {"alert", {X, O}}},
   {{AT_PLAYING, 3000, DO_PAUSE}},
   {"games", "start", "launch 1000", "connect", "games", "help", "update 1", "update", "alert: A game is paused"}},

  {"j_pause_resume_quit", PC_IDLE,
   {{"games", {X}}, {"games", {X}}, {"games", {TRI, UP, X}}, {"sheet"}, {"confirm", {RT, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PAUSE}},
   {"games", "start", "launch 1000", "connect", "games", "games", "confirm: Quit Final Fantasy IX?", "stop", "quit 1000"}},

  {"j_quit_declined", PC_IDLE,
   {{"games", {X}}, {"games", {TRI, UP, X}}, {"sheet"}, {"confirm", {X, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "confirm: Quit *", "stop", "games"}},

  {"j_ingame_menu_quit", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 3000, DO_QUIT}},
   {"games", "start", "launch 1000", "connect", "stop", "quit 1000", "games"}},

  {"j_ingame_menu_restart", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 3000, DO_RESTART}, {AT_PLAYING, 3000, DO_RESTART}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "start", "stop", "resume 1000", "connect", "start", "stop", "resume 1000",
    "connect", "stop", "games"}},

  /* the restart fails: "Try again" does */
  {"j_restart_fails_then_works", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 3000, DO_RESTART, 1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "start", "stop", "resume 1000", "connect failed",
    "alert: The stream could not start", "start", "resume 1000", "connect", "stop", "games"}},

  {"j_restart_fails_given_up", PC_IDLE,
   {{"games", {X}}, {"alert", {O}}, {"games", {X}}},
   {{AT_PLAYING, 3000, DO_RESTART, 1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "start", "stop", "resume 1000", "connect failed",
    "alert: The stream could not start", "games", "start", "resume 1000", "connect", "stop", "games"}},

  /* quit asked for as the connection drops: the game is closed, not connected again */
  {"j_lost_while_quitting", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 30000, DO_LOSE_AND_QUIT}},
   {"games", "start", "launch 1000", "connect", "stop", "quit 1000", "games"}},

  {"j_start_cancelled", PC_IDLE,
   {{"games", {X}}, {"start", {O}}},
   {{0}},
   {"games", "start", "games"}},

  {"j_lost_reconnect", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 30000, DO_LOSE, -1}, {AT_PLAYING, 5000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "stop", "resume 1000", "connect", "stop", "games"}},

  {"j_lost_cancel", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 30000, DO_LOSE, -1}, {AT_RECONNECTING, 300, DO_CANCEL}},
   {"games", "start", "launch 1000", "connect", "stop", "games"}},

  {"j_lost_gives_up", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 30000, DO_LOSE, -1, 1000}},
   {"games", "start", "launch 1000", "connect", "stop", "resume 1000 refused", "alert: The connection did not come back",
    "games"}},

  {"j_lost_quickly_three_times", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 2000, DO_LOSE, -1}, {AT_PLAYING, 2000, DO_LOSE, -1}, {AT_PLAYING, 2000, DO_LOSE, -1}},
   {"games", "start", "launch 1000", "connect", "stop", "resume 1000", "connect", "stop", "resume 1000", "connect", "stop",
    "alert: The connection keeps dropping", "games"}},

  /* the connection holds without a picture: one is asked for, then it is started
   * again; a PC that goes on sending nothing does not make it go round */
  {"j_frozen", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 30000, DO_FREEZE}, {AT_PLAYING, 12000, DO_FREEZE}, {AT_PLAYING, 30000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "whole picture", "stop", "resume 1000", "connect", "whole picture", "stop",
    "games"}},

  /* the menus have just asked the PC: a game started then does not ask again */
  {"j_just_answered", PC_IDLE,
   {{"games", {W, W, W, X}}},
   {{AT_PLAYING, 5000, DO_PC_ENDS, 1}},
   {"games", "open 192.168.1.24:47989", "start", "launch 1000", "connect", "stop", "games"}, .asked_before = true},

  /* the test of an option: its result comes with the menus, and turns it on */
  {"j_option_test", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 600000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "stop", "alert: Test of Decoder's signal", "games"}, .tries = TRY_SIGNAL},

  {"j_option_test_cut_short", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 300000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "stop", "alert: Test of Decoder's signal", "games"}, .tries = TRY_SIGNAL},

  /* the test goes on after a pause */
  {"j_option_test_paused", PC_IDLE,
   {{"games", {X}}, {"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 100000, DO_PAUSE}, {AT_PLAYING, 520000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "stop", "alert: Test of Decoder's signal", "games"}, .tries = TRY_SIGNAL},

  /* a paused game is quit, another one is started at once: it must not be told
   * that the first one is still open */
  {"j_quit_paused_then_another", PC_IDLE,
   {{"games", {X}}, {"games", {W, W, W, TRI}}, {"sheet", {UP, X}}, {"confirm", {RT, X, DN, RT, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "sheet", "confirm: Quit Final Fantasy IX?", "stop", "quit 1000",
    "start", "launch 1001", "connect", "stop", "games"}},

  {"j_lost_and_game_closed_meanwhile", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 30000, DO_LOSE_CLOSED, -1}},
   {"games", "start", "launch 1000", "connect", "stop", "resume 1000 refused", "alert: The game is closed", "games"}},

  {"j_switch_game", PC_RUNNING,
   {{"games", {DN, RT, X}}, {"confirm", {RT, X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "confirm: Final Fantasy IX is open on the PC", "quit 1000", "start", "launch 1001", "connect", "stop",
    "games"}},

  {"j_switch_game_declined", PC_RUNNING,
   {{"games", {DN, RT, X}}, {"confirm", {X}}, {"games", {LT, X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "confirm: *", "games", "start", "resume 1000", "connect", "stop", "games"}},

  {"j_switch_from_a_paused_game", PC_IDLE,
   {{"games", {X}}, {"games", {DN, RT, X}}, {"confirm", {RT, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "confirm: *", "stop", "quit 1000", "start", "launch 1001",
    "connect", "stop", "games"}},

  {"j_resume_running_game", PC_RUNNING,
   {{"games", {X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "resume 1000", "connect", "stop", "games"}},

  {"j_quit_running_game", PC_RUNNING,
   {{"games", {W, W, W, TRI, UP, X}}, {"sheet"}, {"confirm", {RT, X}}},
   {{0}},
   {"games", "confirm: *", "quit 1000"}},

  /* the settings changed during a pause need a new stream (here the low-latency sound): offered */
  {"j_settings_during_pause_restart", PC_IDLE,
   {{"games", {X}}, {"games", {O, DN, DN, DN, X, LTR, X, O, UP, UP, UP, X, X}}, {"confirm", {X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "games", "confirm: Some settings need a new stream", "start", "stop",
    "resume 1000", "connect", "stop", "games"}},

  {"j_settings_during_pause_no_restart", PC_IDLE,
   {{"games", {X}}, {"games", {O, DN, DN, DN, X, LTR, X, O, UP, UP, UP, X, X}}, {"confirm", {LT, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "games", "confirm: *", "stop", "games"}},

  /* another display, Smooth or Lowest latency: it follows in the same stream, nothing is asked */
  {"j_display_during_pause", PC_IDLE,
   {{"games", {X}}, {"games", {O, DN, DN, DN, X, RTR, X, DN, X, O, UP, UP, UP, X, X}}, {"pick"}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "games", "display 1", "stop", "games"}},

  {"j_display_in_game_then_pause", PC_IDLE,
   {{"games", {X}}, {"games", {X}}},
   {{AT_PLAYING, 3000, DO_DISPLAY}, {AT_PLAYING, 3000, DO_PAUSE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "display 1", "games", "stop", "games"}},

  /* the display of one game is not the one of all, even when the connection is changed as it starts */
  {"j_own_display_not_saved_for_all", PC_OFF,
   {{"games", {TRI, DN, DN, X, DN, DN, X, O, X}}, {"sheet"}, {"pick"}, {"alert", {LT, X}}, {"alert", {O}}},
   {{0}},
   {"games", "start", "alert: MINI-PC does not answer", "start", "alert: MINI-PC does not answer over the Internet", "games"},
   .external = "203.0.113.7", .saved_display = DISPLAY_MODE_SMOOTH},

  /* a bitrate for one game only, the others keep theirs */
  {"j_own_bitrate", PC_IDLE,
   {{"games", {TRI, DN, DN, DN, X, DN, X, O, X}}, {"sheet"}, {"pick"}, {"games", {DN, RT, X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "bitrate 3000", "connect", "stop", "games", "start", "launch 1001", "bitrate 8000",
    "connect", "stop", "games"}},

  {"j_connect_fails_then_works", {.answers = true, .paired = true, .fail_connect = 1},
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect failed", "alert: The stream could not start", "start", "resume 1000", "connect",
    "stop", "games"}},

  {"j_pc_refuses_then_works", {.answers = true, .paired = true, .refuse_start = 1},
   {{"games", {X}}, {"alert", {X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000 refused", "alert: The PC could not start the game", "start", "launch 1000", "connect",
    "stop", "games"}},

  {"j_pc_ends_then_again", PC_IDLE,
   {{"games", {X}}, {"games", {X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "stop", "games", "start", "launch 1000", "connect", "stop", "games"}},

  {"j_stream_ends_without_quitting_the_game", PC_IDLE,
   {{"games", {X}}, {"games", {X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 0}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "stop", "games", "start", "resume 1000", "connect", "stop", "games"}},

  {"j_pause_then_pc_ends", PC_IDLE,
   {{"games", {X}}, {"games", {W, W, W, W, W, W, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PAUSED, 2000, DO_PC_ENDS, 1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "stop", "start", "launch 1000", "connect", "stop", "games"}},

  {"j_lost_during_pause", PC_IDLE,
   {{"games", {X}}, {"games", {W, W, W, W, W, W, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}, {AT_PAUSED, 2000, DO_LOSE, -1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "games", "stop", "start", "resume 1000", "connect", "stop", "games"}},

  {"j_pc_forgot_the_vita", {.answers = true, .paired = false, .pair_result = GS_OK},
   {{"games", {X}}, {"confirm", {X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "confirm: MINI-PC no longer knows this Vita", "pair", "start", "launch 1000", "connect", "stop", "games"}},

  {"j_pairing_cancelled", {.answers = true, .paired = false, .pair_result = GS_CANCELLED},
   {{"games", {X}}, {"confirm", {X}}},
   {{0}},
   {"games", "start", "confirm: *", "pair", "games"}},

  {"j_pairing_request_pending_on_the_pc", {.answers = true, .paired = false, .pair_result = GS_ERROR, .pair_status = 409},
   {{"games", {X}}, {"confirm", {X}}, {"alert", {O}}},
   {{0}},
   {"games", "start", "confirm: *", "pair", "alert: Pairing did not work", "games"}},

  {"j_game_closed_on_the_pc_while_in_the_menus", PC_RUNNING,
   {{"games", {W, W, W, W, X}}},
   {{AT_MENUS, 1000, DO_CLOSE_GAME}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "stop", "games"}},

  /* At home, no answer, nothing to wake it up with. */
  {"j_pc_does_not_answer", PC_OFF,
   {{"games", {X}}, {"alert", {LT, X}}},
   {{0}},
   {"games", "start", "open 192.168.1.24:47989", "alert: MINI-PC does not answer", "games"}},

  /* The pairing cannot be read: said at once, neither replaced nor taken for a PC asleep. */
  {"j_pairing_unreadable", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{0}},
   {"games", "start", "alert: The pairing with MINI-PC cannot be read", "games"}, .can_wake = true, .bad_key = true},

  /* Asleep: woken up, waited for, then the game starts by itself. */
  {"j_pc_asleep", PC_OFF,
   {{"games", {X}}},
   {{AT_MENUS, 25000, DO_WAKE}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "open 192.168.1.24:47989", "launch 1000", "connect", "stop", "games"}, .can_wake = true},

  {"j_pc_asleep_for_good", PC_OFF,
   {{"games", {X}}, {"alert", {O}}},
   {{0}},
   {"games", "start", "open 192.168.1.24:47989", "alert: MINI-PC does not answer", "games"}, .can_wake = true},

  {"j_pc_asleep_cancelled", PC_OFF,
   {{"games", {X}}},
   {{AT_MENUS, 12000, DO_CANCEL}, {AT_MENUS, 1000, DO_WAKE}},
   {"games", "start", "open 192.168.1.24:47989", "games"}, .can_wake = true},

  /* Away from home without having said so: nothing to wake up on this network, said at once. */
  {"j_pc_silent_from_another_network", PC_OFF,
   {{"games", {X}}, {"alert", {O}}},
   {{AT_MENUS, 25000, DO_WAKE}},
   {"games", "start", "open 192.168.1.24:47989", "alert: MINI-PC does not answer", "games"},
   .can_wake = true, .vita_ip = "10.20.30.40"},

  /* The plain layout: the same things, reached by L and R. */
  {"j_plain_play", PC_IDLE,
   {{"games", {X}}, {"games", {W, RT, X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}, {AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "launch 1000", "connect", "stop", "games", "start", "launch 1001", "connect", "stop", "games"},
   .plain = true},

  {"j_plain_sessions", PC_IDLE,
   {{"games", {RTR, RTR}}, {"sessions", {DN, X}}, {"sessions", {LTR, LTR}}, {"games", {LT, UP, W}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "pc", "sessions", "start", "launch 1001", "connect", "stop", "sessions", "pc", "games"}, .plain = true},

  {"j_plain_quit_paused", PC_IDLE,
   {{"games", {X}}, {"games", {W, O}}, {"confirm", {X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}},
   {"games", "start", "launch 1000", "connect", "games", "confirm: Quit VitaMoon?", "stop"}, .plain = true},

  /* What is known of the silence is said: no Wi-Fi, then Sunshine stopped. */
  {"j_no_wifi", PC_IDLE,
   {{"games", {X}}, {"alert", {O}}},
   {{0}},
   {"games", "start", "alert: The Vita is not connected", "games"}, .wifi_off = true},

  {"j_sunshine_stopped", {.answers = false, .paired = true, .pair_result = GS_OK, .failure = 1},
   {{"games", {X}}, {"alert", {O}}},
   {{0}},
   {"games", "start", "open 192.168.1.24:47989", "alert: Sunshine does not answer on MINI-PC", "games"}},

  /* The game left open refuses to come back: quit from the message, then started anew. */
  {"j_open_game_in_the_way", {.answers = true, .paired = true, .running = 1000, .pair_result = GS_OK, .refuse_start = 1},
   {{"games", {X}}, {"alert", {LT, X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"games", "start", "resume 1000 refused", "alert: The PC could not start the game", "quit 1000", "start", "launch 1000",
    "connect", "stop", "games"}},

  /* No answer at home, an Internet address known: "I am away" tries it at once. */
  {"j_pc_does_not_answer_switch_away", PC_OFF,
   {{"games", {X}}, {"alert", {LT, X}}, {"alert", {O}}},
   {{0}},
   {"games", "start", "open 192.168.1.24:47989", "alert: MINI-PC does not answer", "start", "open 203.0.113.7:47989",
    "alert: MINI-PC does not answer over the Internet", "games"}, .external = "203.0.113.7"},

  /* Away: the PC is opened at its Internet address only, with its own bitrate. */
  {"j_away_play", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 5000, DO_PC_ENDS, 1}},
   {"games", "start", "open 203.0.113.7:47989", "launch 1000", "bitrate 8000", "connect", "stop", "games"}, .away = true,
    .external = "203.0.113.7"},

  /* Away with a name (DynDNS): looked up, then opened at its IP. */
  {"j_away_name", PC_IDLE,
   {{"games", {X}}},
   {{AT_PLAYING, 5000, DO_PC_ENDS, 1}},
   {"games", "start", "open 203.0.113.7:47989", "launch 1000", "connect", "stop", "games"}, .away = true,
    .external = "example.duckdns.org"},

  {"j_away_no_address", PC_IDLE,
   {{"games", {X}}, {"alert", {X}}},
   {{0}},
   {"games", "start", "alert: The Internet address of MINI-PC is not known", "games"}, .away = true},

  /* The first launch: found, paired, tested, then its first game. */
  {"j_first_launch", {.answers = true, .paired = false, .pair_result = GS_OK},
   {{"find", {X}}, {"test", {W, W, W, X}}, {"games", {W, X}}},
   {{AT_PLAYING, 3000, DO_PC_ENDS, 1}},
   {"find", "open 192.168.1.24:47989", "pair", "test", "games", "start", "launch 1000", "connect", "stop", "games"},
   .no_pc = true},

  /* A PC of the list added again, which no longer knows this Vita, then given up: it stays as it was. */
  {"j_known_pc_added_again_given_up", {.answers = true, .paired = false, .pair_result = GS_CANCELLED},
   {{"games", {O, DN, X, DN, X}}, {"find", {X}}, {"find", {O}}},
   {{0}},
   {"games", "find", "pair", "find"}, .still_paired = true},

  /* VitaMoon closes on a paused game: the stream ends, the game stays open. */
  {"j_quit_vitamoon_while_paused", PC_IDLE,
   {{"games", {X}}, {"games", {O, DN, DN, DN, DN, DN, X}}},
   {{AT_PLAYING, 3000, DO_PAUSE}},
   {"games", "start", "launch 1000", "connect", "games", "stop"}},
};
#define JOURNEY_COUNT ((int)(sizeof(k_journeys) / sizeof(k_journeys[0])))

/* ---------------- running one ---------------- */

static const journey *cur = NULL;
static int answer_next = 0;
static int event_next = 0;
static SceUInt64 state_since = 0;   /* when the next event's state began, 0: not in it */

static bool in_state(bg_when when) {
  int status = connection_get_status();
  switch (when) {
    case AT_PLAYING: return status == LI_CONNECTED;
    case AT_PAUSED: return status == LI_MINIMIZED;
    case AT_RECONNECTING: return status != LI_CONNECTED && status != LI_MINIMIZED && connection_was_lost();
    case AT_MENUS: return status == LI_DISCONNECTED && !connection_was_lost();
  }
  return false;
}

static void quickmenu_keys(const unsigned *keys, int n) {
  const quickmenu_touch none = {0, 0, 0};
  quickmenu_reset();
  for (int i = 0; i < n; i++) {
    quickmenu_handle_input(keys[i], none);
    quickmenu_handle_input(0, none);
  }
}

static void fire(const bg_event *e) {
  static const unsigned combo = SCE_CTRL_SELECT | SCE_CTRL_L1 | SCE_CTRL_R1;
  switch (e->what) {
    /* Counted from the bottom of the menu (Pause, then Quit), so that rows
     * added above them do not move these. */
    case DO_PAUSE: {
      const unsigned keys[] = {combo, UP, UP, X};
      quickmenu_keys(keys, 4);
      break;
    }
    case DO_DISPLAY: {
      const unsigned keys[] = {combo, DN, X, O};
      quickmenu_keys(keys, 4);
      break;
    }
    case DO_LOSE_AND_QUIT: {
      const unsigned keys[] = {combo, UP, X, X};
      connection_callbacks.connectionTerminated(-1);
      quickmenu_keys(keys, 4);
      break;
    }
    case DO_RESTART: {
      preview_pc.fail_connect = e->arg;
      const unsigned keys[] = {combo, UP, UP, UP, UP, X};
      quickmenu_keys(keys, 6);
      break;
    }
    case DO_QUIT: {
      const unsigned keys[] = {combo, UP, X, X};
      quickmenu_keys(keys, 4);
      break;
    }
    case DO_LOSE:
      preview_pc.refuse_start = e->refuse_after;
      connection_callbacks.connectionTerminated(e->arg);
      break;
    case DO_FREEZE:
      preview_frozen_at = sceKernelGetProcessTimeWide();
      break;
    case DO_PC_ENDS:
      if (e->arg)
        preview_pc.running = 0;
      connection_callbacks.connectionTerminated(ML_ERROR_GRACEFUL_TERMINATION);
      break;
    case DO_CANCEL:
      preview_inject(O);
      break;
    case DO_CLOSE_GAME:
      preview_pc.running = 0;
      break;
    case DO_WAKE:
      preview_pc.answers = true;
      break;
    case DO_LOSE_CLOSED:
      preview_pc.running = 0;
      connection_callbacks.connectionTerminated(e->arg);
      break;
  }
}

void preview_background(void) {
  if (!cur || event_next >= 8 || !cur->events[event_next].what)
    return;
  const bg_event *e = &cur->events[event_next];
  if (!in_state(e->when)) {
    state_since = 0;
    return;
  }
  SceUInt64 now = sceKernelGetProcessTimeWide();
  if (state_since == 0) {
    state_since = now ? now : 1;
    return;
  }
  if (now - state_since < (SceUInt64)e->after_ms * 1000)
    return;
  event_next++;
  state_since = 0;
  fire(e);
}

/* must: a message, which waits for its answer; the sections and sheets on the
 * way are passed when the journey has nothing to do there. */
static void answer_screen(const char *kind, bool must) {
  const answer *a = answer_next < MAX_ITEMS ? &cur->answers[answer_next] : NULL;
  if (!a || !a->kind || strcmp(a->kind, kind) != 0) {
    if (must)
      preview_record("unexpected %s", kind);
    return;
  }
  answer_next++;
  for (int i = 0; i < MAX_BUTTONS && a->buttons[i]; i++) {
    if (a->buttons[i] == W) {
      for (int f = 0; f < 30; f++)
        preview_inject(0);
    } else {
      preview_inject(a->buttons[i]);
    }
  }
}

void preview_on_screen(const char *name) {
  if (!cur)
    return;
  if (strcmp(name, "pair") != 0)   /* fake_pc.c says when the PC is asked to pair */
    preview_record("%s", name);
  answer_screen(name, false);
}

void preview_on_dialog(const char *kind, const char *text) {
  if (!cur)
    return;
  preview_record("%s: %s", kind, text ? text : "");
  if (!strcmp(kind, "alert") || !strcmp(kind, "confirm"))
    answer_screen(kind, true);
}

static bool line_matches(const char *line, const char *want) {
  size_t n = strlen(want);
  if (n && want[n - 1] == '*')
    return strncmp(line, want, n - 1) == 0;
  return strcmp(line, want) == 0;
}

/* Lines that are a fault unless the journey expects them: what the Vita asks
 * the PC, the screens and questions shown, and the faults noted on the way.
 * Flashed messages and notices are left out. */
static bool line_counts(const char *line) {
  static const char *kinds[] = {"launch", "resume", "quit", "connect", "stop", "pair", "games", "start", "find", "test",
                                "alert", "confirm", "unexpected", "stream left open", "interrupt"};
  for (unsigned i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
    if (!strncmp(line, kinds[i], strlen(kinds[i])))
      return true;
  return false;
}

static const char *const k_pairing[] = {PREVIEW_KEY_DIR "/MINI-PC/client.pem", PREVIEW_KEY_DIR "/MINI-PC/key.pem"};

/* Pairing files that cannot be read, or none (made anew by the first opening). */
static void bad_key(bool wanted) {
  for (int i = 0; i < 2; i++) {
    remove(k_pairing[i]);
    FILE *f = wanted ? fopen(k_pairing[i], "w") : NULL;
    if (f) {
      fputs("unreadable", f);
      fclose(f);
    }
  }
}

static bool bad_key_untouched(void) {
  for (int i = 0; i < 2; i++) {
    char text[32] = "";
    FILE *f = fopen(k_pairing[i], "r");
    if (f) {
      text[fread(text, 1, sizeof(text) - 1, f)] = 0;
      fclose(f);
    }
    if (strcmp(text, "unreadable") != 0)
      return false;
  }
  return true;
}

static void check(void) {
  if (!cur)
    return;
  if (cur->bad_key) {
    if (!bad_key_untouched())
      preview_record("pairing files written over");
    bad_key(false);
  }
  if (cur->saved_display) {
    static CONFIGURATION saved;
    config_file_parse(config_path, &saved);
    if (saved.display_mode != cur->saved_display)
      preview_record("unexpected display %d in the settings file", saved.display_mode);
    remove(config_path);
  }
  if (cur->tries && config.decoder_signal != !strstr(cur->name, "cut_short"))
    preview_record("unexpected: signal %d", config.decoder_signal);
  if (cur->still_paired && (known_devices.count != 1 || !known_devices.devices[0].paired))
    preview_record("unexpected: the PC is no longer in the list");
  if (preview_stream_open() && connection_get_status() != LI_MINIMIZED)
    preview_record("stream left open");
  int n = preview_log_count(), want = 0;
  for (int at = 0, in_start = 0; cur->asked_before && at < n; at++) {
    const char *line = preview_log_line(at);
    in_start = !strcmp(line, "start") ? 1 : !strncmp(line, "launch", 6) ? 0 : in_start;
    if (in_start && !strncmp(line, "open", 4)) {
      preview_record("unexpected: asked again");
      n = preview_log_count();
      break;
    }
  }
  const char *last = NULL;   /* the line matched last: its repeats are retries */
  char why[512] = "";
  for (int at = 0; at < n && !why[0]; at++) {
    const char *line = preview_log_line(at);
    if (cur->expect[want] && line_matches(line, cur->expect[want])) {
      last = line;
      want++;
    } else if (last && !strcmp(line, last)) {
      /* a retry of the step just seen */
    } else if (line_counts(line)) {
      snprintf(why, sizeof(why), "'%s' where '%s' was expected", line,
               cur->expect[want] ? cur->expect[want] : "(the end)");
    }
  }
  if (!why[0] && want < MAX_ITEMS && cur->expect[want])
    snprintf(why, sizeof(why), "'%s' never came", cur->expect[want]);
  bool ok = !why[0];
  if (getenv("PREVIEW_JOURNEY_LOG") || !ok) {
    fprintf(stderr, "journey %s: %s%s\n  log:", cur->name, ok ? "ok" : "FAILED: ", why);
    for (int i = 0; i < n; i++)
      fprintf(stderr, " %s%s", preview_log_line(i), i + 1 < n ? " |" : "");
    fprintf(stderr, "\n");
  }
}

bool journey_run(const char *name) {
  if (!strcmp(name, "journeys")) {   /* the list, for run.sh */
    for (int i = 0; i < JOURNEY_COUNT; i++)
      printf("%s\n", k_journeys[i].name);
    exit(0);
  }
  for (int i = 0; i < JOURNEY_COUNT; i++) {
    if (strcmp(name, k_journeys[i].name) != 0)
      continue;
    cur = &k_journeys[i];
    preview_pc = cur->pc;
    atexit(check);
    /* The journey ends on its own, in a few thousand frames at most; past this
     * it is waiting on a screen nobody answers, which check() reports. */
    preview_idle_tail(8000);

    /* the Vita knows one PC, seen by the scan as it is */
    if (!cur->no_pc) {
      device_info_t *d = &known_devices.devices[0];
      memset(d, 0, sizeof(*d));
      snprintf(d->name, sizeof(d->name), "MINI-PC");
      snprintf(d->internal, sizeof(d->internal), "192.168.1.24");
      snprintf(d->external, sizeof(d->external), "%s", cur->external ? cur->external : "");
      if (cur->vita_ip)
        preview_vita_ip = cur->vita_ip;
      if (cur->can_wake)
        snprintf(d->mac, sizeof(d->mac), "AA:BB:CC:DD:EE:FF");
      d->port = 47989;
      d->paired = true;
      known_devices.count = 1;
      preview_fake_games();
    }
    preview_wifi_off = cur->wifi_off;
    config.menu_layout = cur->plain ? MENU_PLAIN : MENU_CLASSIC;
    option_test_ask(cur->tries);
    bad_key(cur->bad_key);
    if (cur->saved_display) {
      static char path[] = PREVIEW_KEY_DIR "/vitamoon.conf";
      config_path = path;
    }
    config.away = cur->away;
    config_apply_auto_bitrate(&config);
    g_host_status[0].status = cur->pc.answers ? HOST_ONLINE : HOST_OFFLINE;
    shell_run();   /* ends with the preview (the idle tail), or when VitaMoon is quit */
    exit(0);
  }
  return false;
}
