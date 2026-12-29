/* The end of the sound's decoding (src/audio/sound_out.h): the same samples as
 * the Opus library, and louder without being cut flat. */
#include "test.h"
#include "neon_shim.h"
#define SOUND_OUT_NEON
#include "sound_out.h"

#include <stdlib.h>
#include <string.h>

/* What opus_multistream_decode() does of each sample (FLOAT2INT16). */
static short as_opus(float x) {
  x = x * 32768.0f;
  x = x > -32768.0f ? x : -32768.0f;
  x = x < 32767.0f ? x : 32767.0f;
  return (short)lrintf(x);
}

static float seconds_of_noise[96000];

int main(void) {
  TEST_BEGIN("end of the sound's decoding");
  static float in[200000];
  static short out[200000];
  int bad = 0;
  /* every value and a half around it, where the rounding matters */
  int n = 0;
  for (int v = -33000; v <= 33000; v++) {
    in[n++] = v / 32768.0f;
    in[n++] = (v + 0.5f) / 32768.0f;
    in[n++] = (v + 0.4999f) / 32768.0f;
  }
  sound_to_short(in, out, n);
  for (int i = 0; i < n; i++)
    bad += out[i] != as_opus(in[i]);
  CHECK(bad == 0, "198,003 values: the same as the library, halves and limits included");
  srand(7);
  for (int i = 0; i < 200000; i++)
    in[i] = (rand() / (float)RAND_MAX - 0.5f) * 2.4f;
  bad = 0;
  sound_to_short(in, out, 199997);   /* a count that is no multiple of 8 */
  for (int i = 0; i < 199997; i++)
    bad += out[i] != as_opus(in[i]);
  CHECK(bad == 0, "200,000 others at random, some too loud: the same");

  /* quiet: exactly so much louder */
  sound_loud l;
  memset(&l, 0, sizeof(l));
  float quiet[960];
  for (int i = 0; i < 960; i++)
    quiet[i] = 0.3f * sinf(i * 0.05f);
  float was = quiet[333];
  sound_louder(&l, quiet, 480, 1.5f);
  CHECK(fabsf(quiet[333] - 1.5f * was) < 1e-6f, "a quiet sound: 1.5 times louder, nothing else");

  /* music with loud moments: over the top for 1 ms at most, never quieter */
  memset(&l, 0, sizeof(l));
  int over = 0, quieter = 0, longest = 0, run = 0;
  float jump = 0, gain_before = 1.5f;
  for (int b = 0; b < 200; b++) {
    float *pcm = seconds_of_noise + b * 480, before[480];
    float level = b % 40 < 30 ? 0.25f : 0.95f;
    for (int i = 0; i < 240; i++)
      pcm[2 * i] = pcm[2 * i + 1] = level * sinf((b * 240 + i) * 0.0576f);
    memcpy(before, pcm, sizeof(before));
    sound_louder(&l, pcm, 240, 1.5f);
    for (int i = 0; i < 240; i++) {
      float a = fabsf(pcm[2 * i]);
      run = a > 1.0f ? run + 1 : 0;
      over += a > 1.0f;
      longest = run > longest ? run : longest;
      quieter += a + 1e-6f < fabsf(before[2 * i]);
    }
    float d = fabsf(l.gain - gain_before);
    jump = d > jump ? d : jump;
    gain_before = l.gain;
  }
  printf("    over the top: %d of 48000 samples, %d in a row at most\n", over, longest);
  CHECK(longest <= LOUD_DOWN && over < 200, "a loud moment: held back within 1 ms");
  CHECK(quieter == 0, "never quieter than what the PC sends");
  CHECK(l.gain >= 1.0f && l.gain <= 1.5f, "the gain stays between 1 and 1.5");

  /* the PC's sound already at its loudest */
  memset(&l, 0, sizeof(l));
  for (int k = 0; k < 20; k++) {
    float full[960];
    for (int i = 0; i < 480; i++)
      full[2 * i] = full[2 * i + 1] = sinf((k * 480 + i) * 0.02f);
    sound_louder(&l, full, 480, 1.25f);
  }
  CHECK(l.gain == 1.0f, "a sound already at its loudest is left as it is");
  return TEST_END();
}
