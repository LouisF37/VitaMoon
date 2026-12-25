/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Reads a VPK (a zip) and writes its files out, each checked against the sum it
 * carries. Plain C and zlib: tools/tests/test_update.c.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define VPK_FILES 128
#define VPK_NAME  96

typedef struct {
  char name[VPK_NAME];       /* "sce_sys/param.sfo" */
  uint32_t at, packed, size, sum;
  bool deflated;
} vpk_file;

typedef struct {
  FILE *f;
  int count;
  vpk_file file[VPK_FILES];
  uint32_t total;            /* bytes once unpacked */
} vpk;

/* False when it is not a VPK, is damaged, or holds a name that would be
 * written outside of its folder. */
bool vpk_open(vpk *v, const char *path);
void vpk_close(vpk *v);
/* Place of a file, -1 when it is not there. */
int vpk_find(const vpk *v, const char *name);
/* Unpacks a file to a path (NULL: only reads and checks it). moved: called with
 * the bytes unpacked since the last call; NULL: nobody. */
bool vpk_unpack(vpk *v, int i, const char *to, void (*moved)(uint32_t bytes));
/* The title ID of the app in it ("VMOON0001"). */
bool vpk_title(vpk *v, char out[16]);
