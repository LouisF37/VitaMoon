/* The part of vita2d that src/gui/text_batch.c uses, for its test. */
#pragma once
#include <stddef.h>
typedef struct { float w, h; } vita2d_texture;
typedef struct { float x, y, z, u, v; } vita2d_texture_vertex;
typedef enum { SCE_GXM_PRIMITIVE_TRIANGLES } SceGxmPrimitiveType;
#define vita2d_texture_get_width(t) ((t)->w)
#define vita2d_texture_get_height(t) ((t)->h)
void *vita2d_pool_memalign(unsigned int size, unsigned int alignment);
void vita2d_draw_array_textured(const vita2d_texture *texture, SceGxmPrimitiveType mode, const vita2d_texture_vertex *vertices, size_t count, unsigned int color);
