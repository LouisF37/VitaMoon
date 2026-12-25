#pragma once
#include <stdbool.h>

/* Wakes a PC up: sends the Wake-on-LAN signal to its network at once, then once
 * a second in the background (WOL_REPEAT_S, wake_logic.h). mac: its network
 * address; ip: its address at home. False when the signal could not be sent. */
bool wake_pc_start(const char *mac, const char *ip);

/* No more signals (a stream starts: the network is for it). */
void wake_pc_stop(void);
