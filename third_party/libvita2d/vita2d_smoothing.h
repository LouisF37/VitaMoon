/*
 * VitaMoon's addition to libvita2d (vita2d.c in this folder; third_party/patches/libvita2d).
 */
#ifndef VITA2D_SMOOTHING_H
#define VITA2D_SMOOTHING_H

/* vita2d_init_advanced_with_msaa() smooths the edges of everything drawn on the
 * screen, for good. This turns the smoothing off, or on again, for the scenes
 * drawn from now on. Call it outside a scene, from the thread that draws. */
void vita2d_set_smoothing(int enable);

/* 1 when the next scene is smoothed. */
int vita2d_get_smoothing(void);

/* 1 when the smoothing can be turned off: the library was started with it, and
 * the second set of GPU programs and surfaces could be made. */
int vita2d_smoothing_optional(void);

#endif
