/* A finger keeps the zone it was put down in (src/input/touch_zones.h). */
#include <string.h>
#include "test.h"
#include "touch_zones.h"

static touch_zones t;

static uint32_t one(int id, int zone) {
  touch_zones_finger f[1] = {{(uint8_t)id, (int8_t)zone}};
  return touch_zones_update(&t, f, 1);
}

int main(void) {
  TEST_BEGIN("touch zones");
  THAT(one(1, 0) == 1u);
  THAT(one(1, 1) == 1u);                 /* drifts to the next zone: still the first */
  THAT(one(1, -1) == 1u);                /* and out of every zone */
  THAT(touch_zones_update(&t, NULL, 0) == 0);
  THAT(one(1, 1) == 2u);                 /* lifted, then put down again */
  touch_zones_update(&t, NULL, 0);
  THAT(one(2, -1) == 0);                 /* put down out of the zones... */
  THAT(one(2, 3) == 0);                  /* ... it sets nothing off on its way */
  touch_zones_update(&t, NULL, 0);
  touch_zones_finger two[2] = {{5, 0}, {6, 3}};
  THAT(touch_zones_update(&t, two, 2) == 9u);
  touch_zones_finger swapped[2] = {{6, 3}, {5, 1}};   /* the panel may list them in any order */
  THAT(touch_zones_update(&t, swapped, 2) == 9u);
  THAT(one(6, 2) == 8u);                 /* one lifted: the other keeps its own */
  touch_zones_finger many[12];
  memset(many, 0, sizeof(many));
  for (int i = 0; i < 12; i++) many[i].id = (uint8_t)(20 + i);
  touch_zones_update(&t, NULL, 0);
  THAT(touch_zones_update(&t, many, 12) == 1u && t.count == TOUCH_ZONES_FINGERS);
  return TEST_END();
}
