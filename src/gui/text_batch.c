#include "text_batch.h"

#include <stdbool.h>
#include <string.h>

/* The points of `count` rectangles, given to the chip with one order. */
static void draw_quads(const vita2d_texture *texture, const vita2d_texture_vertex *points, int count, unsigned int color) {
  size_t size = (size_t)count * 6 * sizeof(*points);
  vita2d_texture_vertex *in_pool = vita2d_pool_memalign(size, sizeof(*points));
  if (!in_pool)
    return;
  memcpy(in_pool, points, size);
  vita2d_draw_array_textured(texture, SCE_GXM_PRIMITIVE_TRIANGLES, in_pool, (size_t)count * 6, color);
}

/* ---- letters ---- */

#define LETTERS 96

static struct {
  bool on;
  const vita2d_texture *texture;
  unsigned int color;
  int count;
  vita2d_texture_vertex point[LETTERS * 6];
} text;

static void text_flush(void) {
  if (text.count)
    draw_quads(text.texture, text.point, text.count, text.color);
  text.count = 0;
}

void text_batch_begin(void) {
  text.count = 0;
  text.on = true;
}

void text_batch_end(void) {
  text_flush();
  text.on = false;
}

void __real_vita2d_draw_texture_tint_part_scale(const vita2d_texture *texture, float x, float y, float tex_x, float tex_y,
                                                float tex_w, float tex_h, float x_scale, float y_scale, unsigned int color);

/* The library's font code calls this one for each letter. */
void __wrap_vita2d_draw_texture_tint_part_scale(const vita2d_texture *texture, float x, float y, float tex_x, float tex_y,
                                                float tex_w, float tex_h, float x_scale, float y_scale, unsigned int color) {
  if (!text.on) {
    __real_vita2d_draw_texture_tint_part_scale(texture, x, y, tex_x, tex_y, tex_w, tex_h, x_scale, y_scale, color);
    return;
  }
  if (tex_w <= 0 || tex_h <= 0)
    return;   /* a space */
  if (text.count && (text.count == LETTERS || text.texture != texture || text.color != color))
    text_flush();
  text.texture = texture;
  text.color = color;
  const float w = vita2d_texture_get_width(texture), h = vita2d_texture_get_height(texture);
  batch_quad(&text.point[6 * text.count++], x, y, tex_w * x_scale, tex_h * y_scale, tex_x / w, tex_y / h,
             (tex_x + tex_w) / w, (tex_y + tex_h) / h);
}

/* ---- dots ---- */

#define DOTS 256

static struct {
  int count;
  struct { float x, y, half; unsigned int color; } dot[DOTS];
  vita2d_texture_vertex point[DOTS * 6];
} dots;

void dots_add(float x, float y, float half, unsigned int color) {
  if (dots.count == DOTS)
    return;
  dots.dot[dots.count].x = x;
  dots.dot[dots.count].y = y;
  dots.dot[dots.count].half = half;
  dots.dot[dots.count++].color = color;
}

void dots_end(const vita2d_texture *dot) {
  static bool done[DOTS];
  memset(done, 0, sizeof(done));
  for (int i = 0; i < dots.count; i++) {
    if (done[i])
      continue;
    int n = 0;
    for (int k = i; k < dots.count; k++) {
      if (done[k] || dots.dot[k].color != dots.dot[i].color)
        continue;
      done[k] = true;
      const float half = dots.dot[k].half;
      batch_quad(&dots.point[6 * n++], dots.dot[k].x - half, dots.dot[k].y - half, 2 * half, 2 * half, 0, 0, 1, 1);
    }
    draw_quads(dot, dots.point, n, dots.dot[i].color);
  }
  dots.count = 0;
}
