#include "page_images.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <minIni.h>
#include <log/log.h>

#include "core/common.hh"
#include "core/custom_images.h"
#include "core/settings.h"
#include "lang/language.h"
#include "ui/page_common.h"
#include "ui/ui_style.h"
#include "../conf/ui.h"

static btn_group_t btn_group_boot;
static btn_group_t btn_group_logo;
static btn_group_t btn_group_nosignal;
static lv_obj_t *status_label = NULL;

static lv_coord_t col_dsc[] = {LV_GRID_FR(1), LV_GRID_FR(3), LV_GRID_FR(3), LV_GRID_FR(2), LV_GRID_FR(2), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
static lv_coord_t row_dsc[] = {60, 60, 60, 60, 60, 60, 60, 60, 60, 60, LV_GRID_TEMPLATE_LAST};

enum {
    ROW_BOOT_SPLASH = 0,
    ROW_LOCKED_LOGO,
    ROW_NOSIGNAL_BG,
    ROW_BACK,
    ROW_STATUS,
    ROW_MAX
};

static void update_status_text(void) {
    if (!status_label) return;

    char boot_name[64] = "None";
    char logo_name[64] = "None";
    char nosignal_name[64] = "None";

    bool boot_ok = custom_image_exists(CUSTOM_IMG_BOOT_SPLASH, boot_name, sizeof(boot_name));
    bool logo_ok = custom_image_exists(CUSTOM_IMG_LOCKED_LOGO, logo_name, sizeof(logo_name));
    bool nosignal_ok = custom_image_exists(CUSTOM_IMG_NOSIGNAL_BG, nosignal_name, sizeof(nosignal_name));

    char buf[512];
    snprintf(buf, sizeof(buf),
             "SD Card Status:\n"
             " - Boot Splash (4:3) : %s (%s)\n"
             " - Lock Logo 4:3     : %s (%s)\n"
             " - No Signal 4:3     : %s (%s)\n\n"
             "Put BMP or PNG in SD root or /images folder:\n"
             "boot_4_3.bmp, logo_4_3.bmp, nosignal_4_3.bmp",
             boot_ok ? "#00FF00 [Found]#" : "#FFFF00 [Missing]#", boot_name,
             logo_ok ? "#00FF00 [Found]#" : "#FFFF00 [Missing]#", logo_name,
             nosignal_ok ? "#00FF00 [Found]#" : "#FFFF00 [Missing]#", nosignal_name);

    lv_label_set_text(status_label, buf);
}

static lv_obj_t *page_images_create(lv_obj_t *parent, panel_arr_t *arr) {
    char buf[128];
    lv_obj_t *page = lv_menu_page_create(parent, NULL);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(page, UI_PAGE_VIEW_SIZE);
    lv_obj_add_style(page, &style_subpage, LV_PART_MAIN);
    lv_obj_set_style_pad_top(page, 94, 0);

    lv_obj_t *section = lv_menu_section_create(page);
    lv_obj_add_style(section, &style_submenu, LV_PART_MAIN);
    lv_obj_set_size(section, UI_PAGE_VIEW_SIZE);

    snprintf(buf, sizeof(buf), "%s:", _lang("Images"));
    create_text(NULL, section, false, buf, LV_MENU_ITEM_BUILDER_VARIANT_2);

    lv_obj_t *cont = lv_obj_create(section);
    lv_obj_set_size(cont, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_pos(cont, 0, 0);
    lv_obj_set_layout(cont, LV_LAYOUT_GRID);
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(cont, &style_context, LV_PART_MAIN);

    lv_obj_set_style_grid_column_dsc_array(cont, col_dsc, 0);
    lv_obj_set_style_grid_row_dsc_array(cont, row_dsc, 0);

    create_select_item(arr, cont);

    create_btn_group_item(&btn_group_boot, cont, 2, "Boot Splash", _lang("On"), _lang("Off"), "", "", ROW_BOOT_SPLASH);
    create_btn_group_item(&btn_group_logo, cont, 2, "Lock Logo 4:3", _lang("On"), _lang("Off"), "", "", ROW_LOCKED_LOGO);
    create_btn_group_item(&btn_group_nosignal, cont, 2, "No Signal 4:3", _lang("On"), _lang("Off"), "", "", ROW_NOSIGNAL_BG);

    snprintf(buf, sizeof(buf), "< %s", _lang("Back"));
    create_label_item(cont, buf, 1, ROW_BACK, 1);

    status_label = lv_label_create(cont);
    lv_label_set_recolor(status_label, true);
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_align(status_label, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_color(status_label, lv_color_make(255, 255, 255), 0);
    lv_obj_set_style_pad_top(status_label, 10, 0);
    lv_label_set_long_mode(status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(status_label, LV_GRID_ALIGN_START, 1, 4,
                         LV_GRID_ALIGN_START, ROW_STATUS, 3);

    btn_group_set_sel(&btn_group_boot, g_setting.images.boot_splash ? 0 : 1);
    btn_group_set_sel(&btn_group_logo, g_setting.images.locked_logo ? 0 : 1);
    btn_group_set_sel(&btn_group_nosignal, g_setting.images.nosignal_bg ? 0 : 1);

    update_status_text();

    pp_images.p_arr.max = ROW_BACK + 1;
    return page;
}

static void page_images_enter(void) {
    update_status_text();
}

static void page_images_on_click(uint8_t key, int sel) {
    (void)key;
    switch (sel) {
    case ROW_BOOT_SPLASH:
        btn_group_toggle_sel(&btn_group_boot);
        g_setting.images.boot_splash = (btn_group_get_sel(&btn_group_boot) == 0);
        ini_putl("images", "boot_splash", g_setting.images.boot_splash, SETTING_INI);
        update_status_text();
        break;

    case ROW_LOCKED_LOGO:
        btn_group_toggle_sel(&btn_group_logo);
        g_setting.images.locked_logo = (btn_group_get_sel(&btn_group_logo) == 0);
        ini_putl("images", "locked_logo", g_setting.images.locked_logo, SETTING_INI);
        custom_images_reload();
        update_status_text();
        break;

    case ROW_NOSIGNAL_BG:
        btn_group_toggle_sel(&btn_group_nosignal);
        g_setting.images.nosignal_bg = (btn_group_get_sel(&btn_group_nosignal) == 0);
        ini_putl("images", "nosignal_bg", g_setting.images.nosignal_bg, SETTING_INI);
        custom_images_reload();
        update_status_text();
        break;

    default:
        break;
    }
}

page_pack_t pp_images = {
    .p_arr = {
        .cur = 0,
        .max = 4,
    },
    .name = "Images",
    .create = page_images_create,
    .enter = page_images_enter,
    .exit = NULL,
    .on_created = NULL,
    .on_update = NULL,
    .on_roller = NULL,
    .on_click = page_images_on_click,
    .on_right_button = NULL,
};
