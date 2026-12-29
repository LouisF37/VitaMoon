/*
 * A line of text in one order to the graphics chip instead of one a letter, and
 * the stars by brightness instead of one by one. The letters are caught at the
 * library's own function (CMakeLists.txt: --wrap). The thread that draws.
 */
#pragma once

#include <vita2d.h>

/* Six points for a rectangle of a texture: the two triangles of the strip that
 * the library draws, in the same places to the last bit. */
static inline void batch_quad(vita2d_texture_vertex *p, float x, float y, float w, float h, float u0, float v0, float u1,
                              float v1) {
  const vita2d_texture_vertex a = {x, y, 0.5f, u0, v0}, b = {x + w, y, 0.5f, u1, v0}, c = {x, y + h, 0.5f, u0, v1},
                              d = {x + w, y + h, 0.5f, u1, v1};
  p[0] = a;
  p[1] = b;
  p[2] = c;
  p[3] = c;
  p[4] = b;
  p[5] = d;
}

/* Between the two, the letters drawn by vita2d_font_draw_text() are kept, then
 * drawn together. Nothing else may be drawn in between. */
void text_batch_begin(void);
void text_batch_end(void);

/* A soft dot of `half` px around (x, y): kept, and drawn with the others of the
 * same colour by dots_end(). */
void dots_add(float x, float y, float half, unsigned int color);
void dots_end(const vita2d_texture *dot);
