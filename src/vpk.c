/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Reads a VPK; see vpk.h.
 */
#include "vpk.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint32_t le16(const uint8_t *p) {
  return p[0] | (uint32_t)p[1] << 8;
}

static uint32_t le32(const uint8_t *p) {
  return le16(p) | le16(p + 2) << 16;
}

static bool read_at(FILE *f, long at, void *out, size_t n) {
  return fseek(f, at, SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

/* A plain path inside the app's folder. */
static bool name_is_safe(const char *name) {
  if (!name[0] || name[0] == '/' || strstr(name, "..") || strchr(name, '\\') || strchr(name, ':'))
    return false;
  for (const char *p = name; *p; p++)
    if ((unsigned char)*p < 0x20 || (p[0] == '/' && p[1] == '/'))
      return false;
  return true;
}

bool vpk_open(vpk *v, const char *path) {
  memset(v, 0, sizeof(*v));
  v->f = fopen(path, "rb");
  if (!v->f)
    return false;
  uint8_t *tail = NULL, *list = NULL;
  bool ok = false;
  long size = fseek(v->f, 0, SEEK_END) == 0 ? ftell(v->f) : -1;
  /* the end of a zip says where its list of files is; a comment may follow it */
  long look = size < 22 + 1024 ? size : 22 + 1024;
  if (size < 22 || !(tail = malloc((size_t)look)) || !read_at(v->f, size - look, tail, (size_t)look))
    goto done;
  long end = look - 22;
  while (end >= 0 && le32(tail + end) != 0x06054b50)
    end--;
  if (end < 0)
    goto done;
  uint32_t count = le16(tail + end + 10), bytes = le32(tail + end + 12), at = le32(tail + end + 16);
  if (count == 0 || count > VPK_FILES * 2 || bytes > 256 * 1024 || (unsigned long)at + bytes > (unsigned long)size)
    goto done;
  if (!(list = malloc(bytes + 1)) || !read_at(v->f, (long)at, list, bytes))
    goto done;
  uint32_t p = 0;
  for (uint32_t i = 0; i < count; i++) {
    if (p + 46 > bytes || le32(list + p) != 0x02014b50)
      goto done;
    uint32_t flags = le16(list + p + 8), method = le16(list + p + 10), name = le16(list + p + 28);
    uint32_t next = p + 46 + name + le16(list + p + 30) + le16(list + p + 32);
    if (next > bytes || name == 0 || name >= VPK_NAME || (flags & 1) || (method != 0 && method != 8))
      goto done;
    vpk_file one;
    memset(&one, 0, sizeof(one));
    memcpy(one.name, list + p + 46, name);
    one.sum = le32(list + p + 16);
    one.packed = le32(list + p + 20);
    one.size = le32(list + p + 24);
    one.deflated = method == 8;
    uint8_t local[30];
    uint32_t header = le32(list + p + 42);
    p = next;
    if (one.name[name - 1] == '/')
      continue;   /* a folder: made for the files in it */
    if (v->count == VPK_FILES || strlen(one.name) != name || !name_is_safe(one.name) || one.size > 64u * 1024 * 1024 ||
        !read_at(v->f, (long)header, local, sizeof(local)) || le32(local) != 0x04034b50)
      goto done;
    one.at = header + 30 + le16(local + 26) + le16(local + 28);
    if ((unsigned long)one.at + one.packed > (unsigned long)size || (!one.deflated && one.packed != one.size))
      goto done;
    v->total += one.size;
    v->file[v->count++] = one;
  }
  ok = v->count > 0;
done:
  free(tail);
  free(list);
  if (!ok)
    vpk_close(v);
  return ok;
}

void vpk_close(vpk *v) {
  if (v->f)
    fclose(v->f);
  v->f = NULL;
  v->count = 0;
}

int vpk_find(const vpk *v, const char *name) {
  for (int i = 0; i < v->count; i++)
    if (!strcmp(v->file[i].name, name))
      return i;
  return -1;
}

/* Where what is unpacked goes: a file, memory, or nowhere. */
typedef struct {
  FILE *file;
  uint8_t *memory;
  uint32_t size, sum;
  void (*moved)(uint32_t bytes);
} sink;

static bool pour(sink *s, const uint8_t *data, uint32_t n, uint32_t most) {
  if (s->size + n > most)
    return false;
  if (s->file && fwrite(data, 1, n, s->file) != n)
    return false;
  if (s->memory)
    memcpy(s->memory + s->size, data, n);
  s->sum = (uint32_t)crc32(s->sum, data, n);
  s->size += n;
  if (s->moved)
    s->moved(n);
  return true;
}

#define ROOM (64 * 1024)

static bool unpack(vpk *v, const vpk_file *f, sink *s) {
  uint8_t *in = malloc(ROOM), *out = malloc(ROOM);
  uint32_t left = f->packed;
  bool ok = in && out && fseek(v->f, (long)f->at, SEEK_SET) == 0;
  s->sum = (uint32_t)crc32(0, NULL, 0);
  if (ok && !f->deflated) {
    while (ok && left) {
      uint32_t n = left < ROOM ? left : ROOM;
      ok = fread(in, 1, n, v->f) == n && pour(s, in, n, f->size);
      left -= n;
    }
  } else if (ok) {
    z_stream z;
    memset(&z, 0, sizeof(z));
    ok = inflateInit2(&z, -MAX_WBITS) == Z_OK;
    int ret = Z_OK;
    while (ok && ret != Z_STREAM_END) {
      /* Nothing left to read is not the end: zlib may still have content to
       * give. It answers Z_BUF_ERROR when it has none and wants more. (Up to
       * 2.0.0-rc.2 such a file was called damaged: some of a little more than
       * a multiple of 64 KB, very repetitive at their end.) */
      if (z.avail_in == 0 && left) {
        uint32_t n = left < ROOM ? left : ROOM;
        ok = fread(in, 1, n, v->f) == n;
        z.next_in = in;
        z.avail_in = n;
        left -= n;
      }
      z.next_out = out;
      z.avail_out = ROOM;
      if (ok) {
        ret = inflate(&z, Z_NO_FLUSH);
        ok = (ret == Z_OK || ret == Z_STREAM_END) && pour(s, out, ROOM - z.avail_out, f->size);
      }
    }
    inflateEnd(&z);
  }
  free(in);
  free(out);
  return ok && s->size == f->size && s->sum == f->sum;
}

bool vpk_unpack(vpk *v, int i, const char *to, void (*moved)(uint32_t bytes)) {
  sink s;
  memset(&s, 0, sizeof(s));
  s.moved = moved;
  if (i < 0 || i >= v->count || (to && !(s.file = fopen(to, "wb"))))
    return false;
  bool ok = unpack(v, &v->file[i], &s);
  if (s.file && fclose(s.file) != 0)   /* a full card is sometimes only said here */
    ok = false;
  if (to && !ok)
    remove(to);
  return ok;
}

bool vpk_title(vpk *v, char out[16]) {
  int i = vpk_find(v, "sce_sys/param.sfo");
  if (i < 0 || v->file[i].size < 20 || v->file[i].size > 64 * 1024)
    return false;
  uint32_t size = v->file[i].size;
  uint8_t *sfo = calloc(1, size + 1);
  sink s;
  memset(&s, 0, sizeof(s));
  s.memory = sfo;
  bool found = false;
  if (sfo && unpack(v, &v->file[i], &s) && le32(sfo) == 0x46535000) {   /* "\0PSF" */
    uint32_t keys = le32(sfo + 8), values = le32(sfo + 12), count = le32(sfo + 16);
    for (uint32_t k = 0; k < count && k < 64 && 20 + (k + 1) * 16 <= size && !found; k++) {
      const uint8_t *entry = sfo + 20 + k * 16;
      uint32_t key = keys + le16(entry), value = values + le32(entry + 12);
      if (key >= size || value >= size || strcmp((const char *)sfo + key, "TITLE_ID") != 0)
        continue;
      snprintf(out, 16, "%.15s", (const char *)sfo + value);
      found = true;
    }
  }
  free(sfo);
  return found;
}
