/* Letters and stars drawn together (src/gui/text_batch.c): the same rectangles
 * as one by one, in the same places, with fewer orders to the chip. */
#include "test.h"
#include "text_batch.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* What was drawn: one rectangle after the other. */
typedef struct { vita2d_texture_vertex a, d; const vita2d_texture *t; unsigned color; } quad;
static quad drawn[2000];
static int count, orders, straight, bad;
static bool pool_full;

void *vita2d_pool_memalign(unsigned int size, unsigned int alignment) {
  static char pool[256 * 1024];
  static unsigned at;
  if (pool_full)
    return NULL;
  at = at + size > sizeof(pool) ? 0 : at;
  void *p = pool + at;
  at += size;
  return p;
}

static bool same(const vita2d_texture_vertex *a, const vita2d_texture_vertex *b) {
  return memcmp(a, b, sizeof(*a)) == 0;
}

void vita2d_draw_array_textured(const vita2d_texture *t, SceGxmPrimitiveType mode, const vita2d_texture_vertex *p, size_t n,
                                unsigned int color) {
  orders++;
  bad += n % 6 != 0;
  for (size_t i = 0; i + 5 < n; i += 6, p += 6) {
    bad += !same(&p[2], &p[3]) || !same(&p[1], &p[4]) || p[0].x != p[2].x || p[1].x != p[5].x || p[0].y != p[1].y ||
           p[2].y != p[5].y;
    drawn[count++] = (quad){p[0], p[5], t, color};
  }
}

void __real_vita2d_draw_texture_tint_part_scale(const vita2d_texture *t, float x, float y, float tx, float ty, float tw,
                                                float th, float sx, float sy, unsigned int color) {
  straight++;
  const float w = t->w, h = t->h;   /* the library's own sums */
  drawn[count++] = (quad){{x, y, 0.5f, tx / w, ty / h}, {x + tw * sx, y + th * sy, 0.5f, (tx + tw) / w, (ty + th) / h}, t, color};
}
void __wrap_vita2d_draw_texture_tint_part_scale(const vita2d_texture *t, float x, float y, float tx, float ty, float tw,
                                                float th, float sx, float sy, unsigned int color);

static void letters(int n, const vita2d_texture *t, const vita2d_texture *t2, unsigned color) {
  srand(3);
  for (int i = 0; i < n; i++)
    __wrap_vita2d_draw_texture_tint_part_scale(i % 50 == 49 ? t2 : t, 10.0f + i * 7.3f, 100.0f - rand() % 9, rand() % 500,
                                               rand() % 500, 1 + rand() % 12, 1 + rand() % 14, 1.0f, 1.0f, color);
}

int main(void) {
  TEST_BEGIN("letters and stars drawn together");
  static const vita2d_texture atlas = {512, 512}, other = {256, 512}, dot = {16, 16};
  static quad one_by_one[2000];
  letters(230, &atlas, &other, 0xFF102030);
  int n = count;
  memcpy(one_by_one, drawn, sizeof(drawn));
  CHECK(straight == 230 && orders == 0, "outside a text: the library's own function");
  count = straight = orders = 0;
  text_batch_begin();
  letters(230, &atlas, &other, 0xFF102030);
  text_batch_end();
  CHECK(count == n && straight == 0 && memcmp(one_by_one, drawn, sizeof(quad) * (size_t)n) == 0,
        "230 letters over two textures: the same places, in the same order, to the last bit");
  printf("    %d orders instead of %d\n", orders, n);
  CHECK(orders < 12 && bad == 0, "a few orders, whole rectangles");
  count = orders = 0;
  text_batch_begin();
  __wrap_vita2d_draw_texture_tint_part_scale(&atlas, 5, 5, 0, 0, 0, 0, 1, 1, 1);
  text_batch_end();
  CHECK(count == 0 && orders == 0, "a space draws nothing");
  letters(3, &atlas, &other, 1);
  CHECK(straight == 3, "after the text: the library's own again");

  count = orders = bad = 0;
  for (int i = 0; i < 148; i++)
    dots_add(i * 6.0f, i * 3.0f, 2.0f + i % 4, 0x00FFFFFFu | (unsigned)(i % 11 + 1) << 24);
  dots_end(&dot);
  CHECK(count == 148 && orders == 11 && bad == 0, "148 stars of 11 brightnesses: 11 orders");
  int seen[148] = {0};
  for (int k = 0; k < count; k++) {
    int i = (int)((drawn[k].a.x + drawn[k].d.x) / 2 / 6.0f + 0.5f);
    if (i >= 0 && i < 148 && drawn[k].color == (0x00FFFFFFu | (unsigned)(i % 11 + 1) << 24) &&
        drawn[k].d.x - drawn[k].a.x == 2 * (2.0f + i % 4))
      seen[i]++;
  }
  int once = 0;
  for (int i = 0; i < 148; i++)
    once += seen[i] == 1;
  CHECK(once == 148, "each at its place, with its size and its light, once");
  count = orders = 0;
  dots_end(&dot);
  CHECK(orders == 0, "nothing kept for the next frame");
  for (int i = 0; i < 1000; i++)
    dots_add(1, 1, 1, 1);
  dots_end(&dot);
  CHECK(count == 256, "too many: the rest is left out");
  pool_full = true;
  dots_add(1, 1, 1, 1);
  count = 0;
  dots_end(&dot);
  CHECK(count == 0, "no memory left for this frame: nothing is drawn, nothing breaks");
  return TEST_END();
}
