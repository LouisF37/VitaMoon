/*
 * The bitrate of the Away connection follows the Wi-Fi the Vita is on: what was
 * chosen at the hotel is not what suits the phone. Kept in
 * <data folder>/wifi.txt, without the names (wifi_rate_logic.h). Menu thread.
 */
#pragma once

/* The Away bitrate becomes the one of the Wi-Fi in use; one never met takes the
 * bitrate of the moment for its own. Nothing at home, nor without Wi-Fi. */
void wifi_rate_follow(void);
/* The Away bitrate has just been chosen: it is this Wi-Fi's from now on. */
void wifi_rate_keep(void);
