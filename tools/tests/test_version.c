/* Which version is the later one (src/version_logic.h). */
#include "test.h"
#include "version_logic.h"

static int order(const char *a, const char *b) {
  version x, y;
  if (!version_parse(a, &x) || !version_parse(b, &y))
    return 99;
  int c = version_compare(&x, &y);
  return c < 0 ? -1 : c > 0;
}

int main(void) {
  TEST_BEGIN("versions");
  THAT(order("v2.0.0", "2.0.0") == 0);
  THAT(order("2.0.0-beta.2", "2.0.0-beta.10") == -1);
  THAT(order("2.0.0-beta.9", "2.0.0-rc.1") == -1);
  THAT(order("2.0.0-rc.1", "2.0.0") == -1);
  THAT(order("2.0.0", "2.0.1-beta.1") == -1);
  THAT(order("2.10.0", "2.9.9") == 1);
  version v;
  THAT(!version_parse("build-main", &v) && !version_parse("2.0", &v) && !version_parse("2.0.0-alpha", &v));
  THAT(!version_parse("2.0.0-beta.1x", &v) && !version_parse("", &v) && !version_parse(NULL, &v));
  char out[32];
  THAT(version_from_answer("{\"url\":\"x\",\"tag_name\":\"v2.1.0\",\"name\":\"VitaMoon\"}", out, sizeof(out)) &&
       !strcmp(out, "2.1.0"));
  THAT(version_from_answer("{\"tag_name\": \"v2.1.0\"}", out, sizeof(out)));
  THAT(!version_from_answer("{\"message\":\"Not Found\"}", out, sizeof(out)));
  THAT(!version_from_answer("{\"tag_name\":\"sdk-export\"}", out, sizeof(out)));
  THAT(!version_from_answer("{\"tag_name\":\"", out, sizeof(out)) && !version_from_answer(NULL, out, sizeof(out)));
  return TEST_END();
}
