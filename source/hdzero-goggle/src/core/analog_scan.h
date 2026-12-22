#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

int analog_scan_find_best(int *best_rssi_pct);
void analog_scan_auto_tune(void);
bool analog_scan_is_busy(void);

#ifdef __cplusplus
}
#endif
