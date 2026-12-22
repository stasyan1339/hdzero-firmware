#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include "ui/page_common.h"
#include "ui/ui_main_menu.h"

extern page_pack_t pp_analog_scan;

bool analog_scan_is_busy(void);
void analog_scan_overlay_start(void);
void page_analog_scan_trigger(void);

#ifdef __cplusplus
}
#endif
