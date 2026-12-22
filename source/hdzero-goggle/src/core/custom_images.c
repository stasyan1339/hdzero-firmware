#include "custom_images.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <log/log.h>
#include <lvgl/lvgl.h>

#include "core/common.hh"
#include "core/settings.h"

static bool g_custom_images_reload = false;

static const char *boot_candidates[] = {
    "/mnt/extsd/boot_4_3.bmp",
    "/mnt/extsd/boot_4_3.png",
    "/mnt/extsd/boot.bmp",
    "/mnt/extsd/boot.png",
    "/mnt/extsd/images/boot_4_3.bmp",
    "/mnt/extsd/images/boot_4_3.png",
    "/mnt/extsd/images/boot.bmp",
    "/mnt/extsd/images/boot.png",
    "/mnt/app/images/boot_4_3.bmp",
};

static const char *logo_candidates[] = {
    "/mnt/extsd/logo_4_3.bmp",
    "/mnt/extsd/logo_4_3.png",
    "/mnt/extsd/logo.bmp",
    "/mnt/extsd/logo.png",
    "/mnt/extsd/images/logo_4_3.bmp",
    "/mnt/extsd/images/logo_4_3.png",
    "/mnt/extsd/images/logo.bmp",
    "/mnt/extsd/images/logo.png",
    "/mnt/app/images/logo_4_3.bmp",
};

static const char *nosignal_candidates[] = {
    "/mnt/extsd/nosignal_4_3.bmp",
    "/mnt/extsd/nosignal_4_3.png",
    "/mnt/extsd/nosignal.bmp",
    "/mnt/extsd/nosignal.png",
    "/mnt/extsd/images/nosignal_4_3.bmp",
    "/mnt/extsd/images/nosignal_4_3.png",
    "/mnt/extsd/images/nosignal.bmp",
    "/mnt/extsd/images/nosignal.png",
    "/mnt/app/images/nosignal_4_3.bmp",
};

bool custom_image_find(custom_image_type_t type, char *out_lvgl_path, size_t max_len) {
    const char **list = NULL;
    size_t count = 0;

    switch (type) {
    case CUSTOM_IMG_BOOT_SPLASH:
        list = boot_candidates;
        count = sizeof(boot_candidates) / sizeof(boot_candidates[0]);
        break;
    case CUSTOM_IMG_LOCKED_LOGO:
        list = logo_candidates;
        count = sizeof(logo_candidates) / sizeof(logo_candidates[0]);
        break;
    case CUSTOM_IMG_NOSIGNAL_BG:
        list = nosignal_candidates;
        count = sizeof(nosignal_candidates) / sizeof(nosignal_candidates[0]);
        break;
    default:
        return false;
    }

    for (size_t i = 0; i < count; i++) {
        if (access(list[i], R_OK) != 0)
            continue;

        int length = snprintf(out_lvgl_path, max_len, "A:%s", list[i]);
        if (length < 0 || (size_t)length >= max_len)
            continue;

        if (type == CUSTOM_IMG_LOCKED_LOGO) {
            struct stat file;
            bool is_bmp = strcmp(lv_fs_get_ext(out_lvgl_path), "bmp") == 0;
            if (stat(list[i], &file) != 0 || !S_ISREG(file.st_mode) ||
                file.st_size < (is_bmp ? 54 : 33))
                continue;

            lv_img_decoder_dsc_t decoded;
            if (lv_img_decoder_open(&decoded, out_lvgl_path, lv_color_black(), 0) != LV_RES_OK)
                continue;
            lv_img_decoder_close(&decoded);
        }

        return true;
    }
    return false;
}

bool custom_image_exists(custom_image_type_t type, char *out_display_name, size_t max_len) {
    char path[256];
    if (!custom_image_find(type, path, sizeof(path))) {
        snprintf(out_display_name, max_len, "None");
        return false;
    }

    const char *name = strrchr(path, '/');
    snprintf(out_display_name, max_len, "%s", name ? name + 1 : path + 2);
    return true;
}

void custom_images_reload(void) {
    g_custom_images_reload = true;
}

bool custom_images_need_reload(void) {
    return g_custom_images_reload;
}

void custom_images_clear_reload(void) {
    g_custom_images_reload = false;
}

static void boot_splash_finish(lv_timer_t *timer) {
    lv_obj_del(timer->user_data);
    lv_timer_del(timer);
}

static void boot_splash_start_timer(lv_timer_t *timer) {
    if (g_init_done != 1)
        return;

    lv_timer_set_cb(timer, boot_splash_finish);
    lv_timer_set_period(timer, 2500);
    lv_timer_reset(timer);
}

static void boot_splash_create(void) {
    if (!g_setting.images.boot_splash)
        return;

    char path[256];
    lv_img_header_t header;
    if (!custom_image_find(CUSTOM_IMG_BOOT_SPLASH, path, sizeof(path)) ||
        lv_img_decoder_get_info(path, &header) != LV_RES_OK || !header.w || !header.h)
        return;

    // Include the splash in the normal first frame, before the OLED switches to the UI.
    lv_obj_t *splash = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(splash);
    lv_obj_set_size(splash, LV_PCT(100), LV_PCT(100));
    lv_obj_center(splash);
    lv_obj_clear_flag(splash, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(splash, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(splash, LV_OPA_COVER, 0);

    lv_obj_t *img = lv_img_create(splash);
    lv_img_set_src(img, path);
    lv_obj_center(img);

    if (lv_timer_create(boot_splash_start_timer, 10, splash))
        LOGI("Prepared custom boot splash: %s", path);
    else
        lv_obj_del(splash);
}

#if defined(HDZGOGGLE)
static void boot_splash_after_startup(lv_timer_t *timer) {
    if (g_init_done != 1)
        return;

    lv_timer_del(timer);
    boot_splash_create();
}
#endif

void custom_images_boot_splash_prepare(void) {
#if defined(HDZGOGGLE)
    if (g_setting.images.boot_splash)
        lv_timer_create(boot_splash_after_startup, 10, NULL);
#else
    boot_splash_create();
#endif
}
