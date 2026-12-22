#include "page_analog_scan.h"

#include <stdio.h>
#include <unistd.h>
#include <log/log.h>
#include <minIni.h>
#include <lvgl/lvgl.h>

#include "core/app_state.h"
#include "core/common.hh"
#include "core/defines.h"
#include "core/input_device.h"
#include "core/dvr.h"
#include "core/osd.h"
#include "core/settings.h"
#include "driver/beep.h"
#include "driver/hardware.h"
#include "driver/rtc6715.h"
#include "driver/gpadc.h"
#include "lang/language.h"
#include "ui/page_common.h"
#include "ui/ui_main_menu.h"
#include "ui/ui_style.h"

enum {
    ROW_SCAN_NOW = 0,
    ROW_BEEP,
    ROW_WATCH_CHANNEL,
    ROW_BACK,
    ROW_COUNT
};

static const uint16_t freq_table[48] = {
    5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725, // A
    5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866, // B
    5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945, // E
    5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880, // F
    5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917, // R
    5362, 5399, 5436, 5473, 5510, 5547, 5584, 5621  // L
};

static lv_coord_t col_dsc[] = {160, 150, 180, 220, 180, 160, LV_GRID_TEMPLATE_LAST};
static lv_coord_t row_dsc[] = {60, 60, 60, 60, 60, 60, 60, 60, 60, 60, LV_GRID_TEMPLATE_LAST};

static lv_obj_t *progressbar;
static lv_obj_t *status_label;
static lv_obj_t *result_label;
static lv_obj_t *label_items[ROW_COUNT];
static btn_group_t btn_group_beep;

static bool s_is_scanning = false;

bool analog_scan_is_busy(void) {
    return s_is_scanning;
}

void analog_scan_overlay_start(void) {
    if (s_is_scanning || g_scanning) {
        LOGW("Analog scan already in progress");
        return;
    }

    if (g_app_state != APP_STATE_VIDEO) {
        LOGW("Not in video mode, falling back to menu page");
        app_switch_to_menu();
        main_menu_select_page(&pp_analog_scan);
        return;
    }

    s_is_scanning = true;
    g_scanning = true;
    exit_tune_channel();

    // If currently on HDZero or HDMI, switch to Analog
    if (g_source_info.source != SOURCE_ANALOG) {
        g_setting.source.analog_module = SETTING_SOURCES_ANALOG_MODULE_INTERNAL;
        app_switch_to_analog();
        g_source_info.source = SOURCE_ANALOG;
        dvr_select_audio_source(g_setting.record.audio_source);
        dvr_enable_line_out(true);
    }

    // Stop DVR recording if active to prevent corrupted file
    dvr_cmd(DVR_STOP);

    // Mute analog audio during scan to prevent loud static bursts
    RTC6715_Open(1, 0);

    // Create compact overlay popup directly on top of live video
    lv_obj_t *popup = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(popup, 500, 160);
    lv_obj_center(popup);

    lv_obj_set_style_bg_color(popup, lv_color_make(18, 20, 26), 0);
    lv_obj_set_style_bg_opa(popup, LV_OPA_90, 0);
    lv_obj_set_style_border_color(popup, lv_color_make(255, 160, 0), 0);
    lv_obj_set_style_border_width(popup, 2, 0);
    lv_obj_set_style_radius(popup, 12, 0);
    lv_obj_set_style_pad_all(popup, 10, 0);

    lv_obj_t *title = lv_label_create(popup);
    lv_label_set_text(title, _lang("Analog Search"));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(title, lv_color_make(255, 170, 0), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t *status_lbl = lv_label_create(popup);
    lv_label_set_recolor(status_lbl, true);
    lv_label_set_text(status_lbl, _lang("Scanning..."));
    lv_obj_set_style_text_font(status_lbl, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(status_lbl, lv_color_make(220, 220, 220), 0);
    lv_obj_align(status_lbl, LV_ALIGN_TOP_MID, 0, 30);

    lv_obj_t *pbar = lv_bar_create(popup);
    lv_obj_set_size(pbar, 420, 16);
    lv_obj_align(pbar, LV_ALIGN_CENTER, 0, 10);
    lv_bar_set_range(pbar, 0, 48);
    lv_bar_set_value(pbar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(pbar, lv_color_make(45, 50, 60), LV_PART_MAIN);
    lv_obj_set_style_radius(pbar, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_color(pbar, lv_color_make(0, 200, 100), LV_PART_INDICATOR);
    lv_obj_set_style_radius(pbar, 6, LV_PART_INDICATOR);

    lv_obj_t *info_lbl = lv_label_create(popup);
    lv_label_set_recolor(info_lbl, true);
    lv_label_set_text(info_lbl, "Best: --");
    lv_obj_set_style_text_font(info_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(info_lbl, lv_color_make(180, 180, 180), 0);
    lv_obj_align(info_lbl, LV_ALIGN_BOTTOM_MID, 0, -2);

    lv_timer_handler();

    if (g_setting.analog_scan.beep) {
        beep_dur(BEEP_SHORT);
        usleep(80000);
        beep_dur(BEEP_SHORT);
    }

    int best_ch = g_setting.source.analog_channel;
    if (best_ch < 1 || best_ch > 48) best_ch = 33;
    int max_rssi = -1;
    int best_pct = 0;

    int min_val = g_setting.analog_rssi.calib_min;
    int max_val = g_setting.analog_rssi.calib_max;
    if (min_val >= max_val || max_val <= 0) {
        min_val = 1600;
        max_val = 2100;
    }

    for (int ch = 0; ch < 48; ch++) {
        RTC6715_SetCH(ch);
        // 25ms PLL lock and RC filter settling time
        usleep(25000);

        // Read RSSI (dual sample max for noise immunity)
        int s1 = RTC6715_GetRssi();
        usleep(5000);
        int s2 = RTC6715_GetRssi();
        int cur_rssi = (s1 > s2) ? s1 : s2;

        int cur_pct = 0;
        if (cur_rssi > min_val) {
            cur_pct = (cur_rssi - min_val) * 100 / (max_val - min_val);
            if (cur_pct > 100) cur_pct = 100;
        }

        if (cur_rssi > max_rssi) {
            max_rssi = cur_rssi;
            best_ch = ch + 1;
            best_pct = cur_pct;
        }

        lv_bar_set_value(pbar, ch + 1, LV_ANIM_OFF);
        char buf[64];
        snprintf(buf, sizeof(buf), "Scanning: %s (%d MHz)  %d%%",
                 channel2str(0, 0, ch + 1), freq_table[ch], cur_pct);
        lv_label_set_text(status_lbl, buf);

        snprintf(buf, sizeof(buf), "Best: %s (%d MHz)",
                 channel2str(0, 0, best_ch), freq_table[best_ch - 1]);
        lv_label_set_text(info_lbl, buf);

        lv_timer_handler();
    }

    if (best_pct >= 5 || max_rssi >= min_val + 50) {
        // Valid drone VTX signal found: lock and save
        g_setting.source.analog_channel = best_ch;
        ini_putl("source", "analog_channel", g_setting.source.analog_channel, SETTING_INI);

        RTC6715_SetCH(best_ch - 1);
        RTC6715_Open(1, g_setting.record.audio_source == SETTING_RECORD_AUDIO_SOURCE_AV_IN);

        char res_buf[64];
        snprintf(res_buf, sizeof(res_buf), "#00FF00 Locked: %s (%d MHz) - %d%%#",
                 channel2str(0, 0, best_ch), freq_table[best_ch - 1], best_pct);
        lv_label_set_text(status_lbl, res_buf);
        lv_label_set_text(info_lbl, "#FFFF00 Active channel updated#");
        lv_bar_set_value(pbar, 48, LV_ANIM_OFF);
        lv_timer_handler();

        if (g_setting.analog_scan.beep) {
            beep_dur(BEEP_SHORT);
            usleep(70000);
            beep_dur(BEEP_SHORT);
            usleep(70000);
            beep_dur(BEEP_SHORT);
        }
    } else {
        // Weak or no signal found, restore original channel
        RTC6715_SetCH(g_setting.source.analog_channel - 1);
        RTC6715_Open(1, g_setting.record.audio_source == SETTING_RECORD_AUDIO_SOURCE_AV_IN);

        lv_label_set_text(status_lbl, "#FF3333 No Signal Found#");
        lv_label_set_text(info_lbl, "Restored previous channel");
        lv_bar_set_value(pbar, 48, LV_ANIM_OFF);
        lv_timer_handler();

        if (g_setting.analog_scan.beep) {
            beep_dur(BEEP_LONG);
        }
    }

    // Keep result visible for 1.2s while updating LVGL
    for (int i = 0; i < 12; i++) {
        usleep(100000);
        lv_timer_handler();
    }

    lv_obj_del(popup);
    channel_osd_mode = CHANNEL_SHOWTIME;
    lv_timer_handler();

    s_is_scanning = false;
    g_scanning = false;
}

void page_analog_scan_trigger(void) {
    if (g_app_state == APP_STATE_VIDEO) {
        analog_scan_overlay_start();
    } else {
        app_switch_to_menu();
        main_menu_select_page(&pp_analog_scan);
    }
}

static void run_menu_scan(void) {
    char buf[128];
    int max_rssi = -1;
    int best_ch = g_setting.source.analog_channel;
    if (best_ch < 1 || best_ch > 48) best_ch = 33;

    s_is_scanning = true;
    g_scanning = true;

    lv_label_set_text(status_label, _lang("Scanning..."));
    lv_bar_set_value(progressbar, 0, LV_ANIM_OFF);
    lv_timer_handler();

    if (g_setting.analog_scan.beep) {
        beep_dur(BEEP_SHORT);
        usleep(80000);
        beep_dur(BEEP_SHORT);
    }

    gpadc_init();
    gpadc_on(1);
    RTC6715_Open(1, 0);
    usleep(30000);

    int min_val = g_setting.analog_rssi.calib_min;
    int max_val = g_setting.analog_rssi.calib_max;
    if (min_val >= max_val || max_val <= 0) {
        min_val = 1600;
        max_val = 2100;
    }

    for (int ch = 0; ch < 48; ch++) {
        RTC6715_SetCH(ch);
        // 25ms settling time
        usleep(25000);

        int s1 = RTC6715_GetRssi();
        usleep(5000);
        int s2 = RTC6715_GetRssi();
        int cur_rssi = (s1 > s2) ? s1 : s2;

        int cur_pct = 0;
        if (cur_rssi > min_val) {
            cur_pct = (cur_rssi - min_val) * 100 / (max_val - min_val);
            if (cur_pct > 100) cur_pct = 100;
        }

        if (cur_rssi > max_rssi) {
            max_rssi = cur_rssi;
            best_ch = ch + 1;
        }

        snprintf(buf, sizeof(buf), "Scanning: %s (%d MHz)  RSSI: %d%%",
                 channel2str(0, 0, ch + 1), freq_table[ch], cur_pct);
        lv_label_set_text(status_label, buf);

        snprintf(buf, sizeof(buf), "Best: %s (%d MHz)",
                 channel2str(0, 0, best_ch), freq_table[best_ch - 1]);
        lv_label_set_text(result_label, buf);

        lv_bar_set_value(progressbar, ch + 1, LV_ANIM_OFF);
        lv_timer_handler();
    }

    int best_pct = 0;
    if (max_rssi > min_val) {
        best_pct = (max_rssi - min_val) * 100 / (max_val - min_val);
        if (best_pct > 100) best_pct = 100;
    }

    if (best_pct >= 5 || max_rssi >= min_val + 50) {
        g_setting.source.analog_channel = best_ch;
        ini_putl("source", "analog_channel", g_setting.source.analog_channel, SETTING_INI);

        RTC6715_Open(1, g_setting.record.audio_source == SETTING_RECORD_AUDIO_SOURCE_AV_IN);
        RTC6715_SetCH(best_ch - 1);

        snprintf(buf, sizeof(buf), "Locked: %s (%d MHz) - %d%%",
                 channel2str(0, 0, best_ch), freq_table[best_ch - 1], best_pct);
        lv_label_set_text(status_label, buf);

        if (g_setting.analog_scan.beep) {
            beep_dur(BEEP_SHORT);
            usleep(70000);
            beep_dur(BEEP_SHORT);
            usleep(70000);
            beep_dur(BEEP_SHORT);
        }
    } else {
        RTC6715_Open(1, g_setting.record.audio_source == SETTING_RECORD_AUDIO_SOURCE_AV_IN);
        RTC6715_SetCH(g_setting.source.analog_channel - 1);

        lv_label_set_text(status_label, _lang("No Signal Found"));

        if (g_setting.analog_scan.beep) {
            beep_dur(BEEP_LONG);
        }
    }

    snprintf(buf, sizeof(buf), "Channel: %s (%d MHz)",
             channel2str(0, 0, g_setting.source.analog_channel),
             freq_table[g_setting.source.analog_channel - 1]);
    lv_label_set_text(result_label, buf);

    snprintf(buf, sizeof(buf), "%s: %s (%d MHz)", _lang("Watch Channel"),
             channel2str(0, 0, g_setting.source.analog_channel),
             freq_table[g_setting.source.analog_channel - 1]);
    lv_label_set_text(label_items[ROW_WATCH_CHANNEL], buf);
    lv_timer_handler();

    s_is_scanning = false;
    g_scanning = false;
}

static lv_obj_t *page_analog_scan_create(lv_obj_t *parent, panel_arr_t *arr) {
    char buf[128];
    lv_obj_t *page = lv_menu_page_create(parent, NULL);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(page, 1053, 900);
    lv_obj_add_style(page, &style_subpage, LV_PART_MAIN);
    lv_obj_set_style_pad_top(page, 94, 0);

    lv_obj_t *section = lv_menu_section_create(page);
    lv_obj_add_style(section, &style_submenu, LV_PART_MAIN);
    lv_obj_set_size(section, 1053, 894);

    snprintf(buf, sizeof(buf), "%s:", _lang("Analog Search"));
    create_text(NULL, section, false, buf, LV_MENU_ITEM_BUILDER_VARIANT_2);

    lv_obj_t *cont = lv_obj_create(section);
    lv_obj_set_size(cont, 960, 600);
    lv_obj_set_pos(cont, 0, 0);
    lv_obj_set_layout(cont, LV_LAYOUT_GRID);
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(cont, &style_context, LV_PART_MAIN);

    lv_obj_set_style_grid_column_dsc_array(cont, col_dsc, 0);
    lv_obj_set_style_grid_row_dsc_array(cont, row_dsc, 0);

    create_select_item(arr, cont);

    label_items[ROW_SCAN_NOW] = create_label_item(cont, _lang("Scan Now"), 1, ROW_SCAN_NOW, 3);
    create_btn_group_item(&btn_group_beep, cont, 2, _lang("Sound FX"), _lang("On"), _lang("Off"), "", "", ROW_BEEP);
    btn_group_set_sel(&btn_group_beep, g_setting.analog_scan.beep ? 0 : 1);

    uint8_t cur_ch = g_setting.source.analog_channel;
    if (cur_ch < 1 || cur_ch > 48) cur_ch = 1;
    snprintf(buf, sizeof(buf), "%s: %s (%d MHz)", _lang("Watch Channel"),
             channel2str(0, 0, cur_ch), freq_table[cur_ch - 1]);
    label_items[ROW_WATCH_CHANNEL] = create_label_item(cont, buf, 1, ROW_WATCH_CHANNEL, 3);

    snprintf(buf, sizeof(buf), "< %s", _lang("Back"));
    label_items[ROW_BACK] = create_label_item(cont, buf, 1, ROW_BACK, 3);

    progressbar = lv_bar_create(cont);
    lv_obj_set_size(progressbar, 450, 24);
    lv_bar_set_range(progressbar, 0, 48);
    lv_bar_set_value(progressbar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(progressbar, lv_color_make(0x40, 0x40, 0x40), LV_PART_MAIN);
    lv_obj_set_style_radius(progressbar, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(progressbar, lv_color_make(0, 0xC0, 0), LV_PART_INDICATOR);
    lv_obj_set_style_radius(progressbar, 4, LV_PART_INDICATOR);
    lv_obj_set_grid_cell(progressbar, LV_GRID_ALIGN_START, 1, 4, LV_GRID_ALIGN_CENTER, 4, 1);

    status_label = lv_label_create(cont);
    lv_label_set_text(status_label, _lang("Press Scan to begin..."));
    lv_obj_set_style_text_font(status_label, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(status_label, lv_color_make(255, 255, 255), 0);
    lv_obj_set_grid_cell(status_label, LV_GRID_ALIGN_START, 1, 4, LV_GRID_ALIGN_CENTER, 5, 1);

    result_label = lv_label_create(cont);
    snprintf(buf, sizeof(buf), "Current: %s (%d MHz)",
             channel2str(0, 0, cur_ch), freq_table[cur_ch - 1]);
    lv_label_set_text(result_label, buf);
    lv_obj_set_style_text_font(result_label, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(result_label, lv_color_make(0, 0xFF, 0xFF), 0);
    lv_obj_set_grid_cell(result_label, LV_GRID_ALIGN_START, 1, 4, LV_GRID_ALIGN_CENTER, 6, 1);

    pp_analog_scan.p_arr.max = ROW_COUNT;
    return page;
}

static void on_enter(void) {
    char buf[128];
    btn_group_set_sel(&btn_group_beep, g_setting.analog_scan.beep ? 0 : 1);
    uint8_t cur_ch = g_setting.source.analog_channel;
    if (cur_ch < 1 || cur_ch > 48) cur_ch = 1;
    snprintf(buf, sizeof(buf), "%s: %s (%d MHz)", _lang("Watch Channel"),
             channel2str(0, 0, cur_ch), freq_table[cur_ch - 1]);
    lv_label_set_text(label_items[ROW_WATCH_CHANNEL], buf);
}

static void on_exit(void) {
    if (g_source_info.source != SOURCE_ANALOG) {
        RTC6715_Open(0, 0);
    }
}

static void on_click(uint8_t key, int sel) {
    (void)key;
    if (sel == ROW_SCAN_NOW) {
        run_menu_scan();
    } else if (sel == ROW_BEEP) {
        btn_group_toggle_sel(&btn_group_beep);
        g_setting.analog_scan.beep = (btn_group_get_sel(&btn_group_beep) == 0);
        settings_put_bool("analog_scan", "beep", g_setting.analog_scan.beep);
    } else if (sel == ROW_WATCH_CHANNEL) {
        app_state_push(APP_STATE_VIDEO);
        g_setting.source.analog_module = SETTING_SOURCES_ANALOG_MODULE_INTERNAL;
        app_switch_to_analog();
        g_source_info.source = SOURCE_ANALOG;
        dvr_select_audio_source(g_setting.record.audio_source);
        dvr_enable_line_out(true);
        channel_osd_mode = CHANNEL_SHOWTIME;
    } else if (sel == ROW_BACK) {
        submenu_exit();
    }
}

page_pack_t pp_analog_scan = {
    .p_arr = {
        .cur = 0,
        .max = ROW_COUNT,
    },
    .name = "Analog Search",
    .create = page_analog_scan_create,
    .enter = on_enter,
    .exit = on_exit,
    .on_created = NULL,
    .on_update = NULL,
    .on_roller = NULL,
    .on_click = on_click,
    .on_right_button = NULL,
};
