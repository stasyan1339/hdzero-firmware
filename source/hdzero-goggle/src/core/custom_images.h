#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    CUSTOM_IMG_BOOT_SPLASH = 0,
    CUSTOM_IMG_LOCKED_LOGO,
    CUSTOM_IMG_NOSIGNAL_BG,
    CUSTOM_IMG_COUNT
} custom_image_type_t;

bool custom_image_find(custom_image_type_t type, char *out_lvgl_path, size_t max_len);

bool custom_image_exists(custom_image_type_t type, char *out_display_name, size_t max_len);
void custom_images_boot_splash_prepare(void);
void custom_images_reload(void);
bool custom_images_need_reload(void);
void custom_images_clear_reload(void);

#ifdef __cplusplus
}
#endif
