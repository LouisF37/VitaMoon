/* The sounds of the menus (src/gui/sound_synth.h): silent at both ends, never
 * loud. With a folder: writes them there as .wav files, to listen to. */
#include "test.h"
#include "sound_synth.h"
#include <stdlib.h>
#include <string.h>

static int16_t s[SOUND_MAX];

static void write_wav(const char *folder, const char *name, int n) {
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.wav", folder, name);
  FILE *f = fopen(path, "wb");
  if (!f)
    return;
  uint32_t bytes = (uint32_t)n * 2, riff = bytes + 36, sixteen = 16, rate = SOUND_RATE, second = SOUND_RATE * 2;
  uint16_t pcm = 1, mono = 1, block = 2, bits = 16;
  fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sixteen, 4, 1, f);
  fwrite(&pcm, 2, 1, f); fwrite(&mono, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&second, 4, 1, f);
  fwrite(&block, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
  fwrite(s, 2, (size_t)n, f);
  fclose(f);
}

int main(int argc, char **argv) {
  static const char *const names[SOUND_COUNT] = {"move", "open", "back", "warn", "done"};
  TEST_BEGIN("sounds of the menus");
  for (int k = 0; k < SOUND_COUNT; k++) {
    int n = sound_synth((ui_sound_kind)k, s), top = 0, jump = 0;
    for (int i = 0; i < n; i++) {
      if (abs(s[i]) > top) top = abs(s[i]);
      if (i && abs(s[i] - s[i - 1]) > jump) jump = abs(s[i] - s[i - 1]);
    }
    char what[160];
    snprintf(what, sizeof(what), "%s: %d ms, %.1f dB at its loudest", names[k], n * 1000 / SOUND_RATE, 20 * log10(top / 32767.0));
    CHECK(n > 0 && n <= SOUND_MAX && (int)(k_sound_defs[k].length_ms * SOUND_RATE / 1000) <= SOUND_MAX, what);
    CHECK(s[0] == 0 && abs(s[n - 1]) < 8, "it starts and ends in silence");
    CHECK(top > 700 && top < 4200, "heard, and never loud");
    CHECK(jump < 900, "no click");
    if (argc > 1)
      write_wav(argv[1], names[k], n);
  }
  return TEST_END();
}
