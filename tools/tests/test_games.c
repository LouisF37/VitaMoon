/* The games the Vita remembers (src/gui/games_logic.h): the file, the order
 * shown, the settings kept for one game. */
#include "test.h"
#include "games_logic.h"

static games_list g, h;

static bool feed(games_list *out, const char *text) {
  char copy[2048];
  memset(out, 0, sizeof(*out));
  snprintf(copy, sizeof(copy), "%s", text);
  bool first = true;
  for (char *line = strtok(copy, "\n"); line; line = strtok(NULL, "\n")) {
    char one[512];
    snprintf(one, sizeof(one), "%s\r\n", line);
    if (!games_parse_line(out, one, first))
      return false;
    first = false;
  }
  return !first;
}

int main(void) {
  TEST_BEGIN("games");
  THAT(feed(&g, GAMES_HEADER "\ncovers\tux0:data/x\ngame\t10\tDesktop\ngame\t11\tSteam\ngame\t12\tFinal Fantasy IX\n"
                             "unknown\tline\ngame\tbroken\ngame\t0\tNo number\n"));
  THAT(g.count == 3 && !strcmp(g.covers, "ux0:data/x") && !strcmp(g.game[2].name, "Final Fantasy IX"));
  THAT(!feed(&h, "something else\ngame\t10\tDesktop\n"));
  THAT(!feed(&h, ""));
  /* the file of versions 1.1 to 1.7 */
  THAT(feed(&h, GAMES_OLD_HEADER "\ncovers\tux0:data/x\nopened\t2026-12-01 10:00\ntotal\t8\n"
                                 "shelf\t12\t1\t2026-12-01 09:00\tFinal Fantasy IX\nrecent\t12\t2026-12-01 09:00\tFinal Fantasy IX\n"));
  THAT(h.count == 1 && h.game[0].id == 12);

  /* the PC's order until something is played */
  games_sort(&g);
  THAT(g.order[0] == 0 && g.order[1] == 1 && g.order[2] == 2);
  THAT(games_latest(&g) == NULL);
  g.game[1].when = "2026-12-20 10:00";
  g.game[2].when = "2026-12-24 10:00";
  games_sort(&g);
  THAT(g.order[0] == 2 && g.order[1] == 1 && g.order[2] == 0);
  THAT(games_latest(&g)->id == 12);
  /* a favourite comes first, the game to go on with stays the last played */
  g.game[0].favourite = true;
  games_sort(&g);
  THAT(g.order[0] == 0 && g.order[1] == 2 && g.order[2] == 1);
  THAT(games_latest(&g)->id == 12);

  /* a hidden game leaves the list, favourite or not, and is not gone on with */
  THAT(g.shown == 3);
  g.game[2].hidden = true;
  games_sort(&g);
  THAT(g.shown == 2 && g.order[0] == 0 && g.order[1] == 1 && g.order[2] == 2);
  THAT(games_latest(&g)->id == 11);
  g.game[0].hidden = g.game[1].hidden = true;
  games_sort(&g);
  THAT(g.shown == 0 && games_latest(&g) == NULL && g.order[0] == 0);
  g.game[0].hidden = g.game[1].hidden = g.game[2].hidden = false;
  games_sort(&g);
  THAT(g.shown == 3 && games_latest(&g)->id == 12);

  h = g;
  THAT(games_same(&g, &h));
  h.game[1].favourite = true;
  THAT(games_same(&g, &h));
  snprintf(h.game[1].name, sizeof(h.game[1].name), "Steam Big Picture");
  THAT(!games_same(&g, &h));
  h = g;
  h.count--;
  THAT(!games_same(&g, &h));

  /* never more than there is room for */
  memset(&h, 0, sizeof(h));
  for (int i = 1; i <= GAMES_MAX + 10; i++)
    games_add(&h, i, "x");
  THAT(h.count == GAMES_MAX);
  games_sort(&h);
  THAT(h.order[GAMES_MAX - 1] == GAMES_MAX - 1);

  game_options o;
  THAT(game_options_parse("12\t2\t6000\n", &o) && o.id == 12 && o.display == 2 && o.kbps == 6000);
  THAT(game_options_parse("12\t0\t6000", &o) && o.display == 0);
  THAT(!game_options_parse("12\t0\t0", &o));
  THAT(!game_options_parse("12\t9\t1", &o));
  THAT(!game_options_parse("junk", &o));
  return TEST_END();
}
