/* The bitrate remembered for each Wi-Fi (src/wifi_rate_logic.h). */
#include "test.h"
#include "wifi_rate_logic.h"

int main(void) {
  TEST_BEGIN("bitrate of each Wi-Fi");
  wifi_rates l;
  memset(&l, 0, sizeof(l));
  uint32_t hotel = wifi_number("Hotel Wi-Fi"), phone = wifi_number("Phone"), cafe = wifi_number("Caf\xC3\xA9");
  THAT(hotel != phone && phone != cafe && hotel == wifi_number("Hotel Wi-Fi"));
  THAT(wifi_number("") != 0 && wifi_number(NULL) != 0);
  THAT(wifi_rates_find(&l, hotel) == NULL);
  THAT(wifi_rates_keep(&l, hotel, 0) && !wifi_rates_keep(&l, hotel, 0));
  THAT(wifi_rates_keep(&l, phone, 4000) && l.count == 2 && l.rate[0].wifi == phone);
  THAT(wifi_rates_find(&l, hotel)->kbps == 0 && wifi_rates_find(&l, phone)->kbps == 4000);
  THAT(wifi_rates_keep(&l, hotel, 10000) && l.count == 2 && l.rate[0].wifi == hotel && l.rate[1].wifi == phone);
  THAT(!wifi_rates_keep(&l, 0, 5000) && l.count == 2);
  /* full: the one not used for longest goes */
  for (uint32_t i = 1; i <= WIFI_RATES - 1; i++)
    wifi_rates_keep(&l, i, 1000 + (int)i);
  THAT(l.count == WIFI_RATES && !wifi_rates_find(&l, phone) && wifi_rates_find(&l, hotel)->kbps == 10000);
  /* written and read */
  wifi_rates r;
  memset(&r, 0, sizeof(r));
  char line[64];
  THAT(!wifi_rates_line(&r, WIFI_RATES_HEADER "\n"));
  snprintf(line, sizeof(line), "%08x\t%d\n", (unsigned)hotel, 6000);
  THAT(wifi_rates_line(&r, line) && wifi_rates_find(&r, hotel)->kbps == 6000);
  THAT(!wifi_rates_line(&r, "") && !wifi_rates_line(&r, "12ab") && !wifi_rates_line(&r, "0\t6000"));
  THAT(!wifi_rates_line(&r, "12ab\t99") && !wifi_rates_line(&r, "12ab\t900000") && wifi_rates_line(&r, "12ab\t0"));
  THAT(r.count == 2);
  for (int i = 0; i < 100; i++)
    wifi_rates_line(&r, "77\t5000");
  THAT(r.count == WIFI_RATES);
  return TEST_END();
}
