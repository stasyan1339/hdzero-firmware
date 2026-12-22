#include "page_record.h"

#include <stdio.h>
#include <stdlib.h>

#include <minIni.h>



#include "../core/common.hh"
#include "core/app_state.h"
#include "driver/rtc.h"
#include "lang/language.h"
#include "page_common.h"
#include "ui/ui_style.h"

enum {
    ROW_RECORD_MODE = 0,
    ROW_FORMAT,
    ROW_HIGH_BITRATE,
    ROW_BITRATE_SLIDER,
    ROW_RECORD_OSD,
    ROW_RECORD_AUDIO,
    ROW_AUDIO_SOURCE,
    ROW_FILE_NAMING,
    ROW_BACK,

    ROW_COUNT
};

static btn_group_t btn_group_record_mode;
static btn_group_t btn_group_format;
static btn_group_t btn_group_high_bitrate;
static slider_group_t slider_group_bitrate;
static btn_group_t btn_group_record_osd;
static btn_group_t btn_group_record_audio;
static btn_group_t btn_group_audio_source;
static btn_group_t btn_group_file_naming;

static slider_group_t *selected_slider_group = NULL;

static lv_coord_t col_dsc[] = {160, 200, 200, 160, 120, 120, LV_GRID_TEMPLATE_LAST};
static lv_coord_t row_dsc[] = {55, 55, 55, 55, 55, 55, 55, 55, 55, 55, 55, LV_GRID_TEMPLATE_LAST};

static void update_visibility() {
    slider_show(&slider_group_bitrate, g_setting.record.high_bitrate);
    slider_enable(&slider_group_bitrate, g_setting.record.high_bitrate);
    if (g_setting.record.high_bitrate) {
        lv_obj_add_flag(pp_record.p_arr.panel[ROW_BITRATE_SLIDER], FLAG_SELECTABLE);
    } else {
        lv_obj_clear_flag(pp_record.p_arr.panel[ROW_BITRATE_SLIDER], FLAG_SELECTABLE);
    }

    btn_group_enable(&btn_group_audio_source, btn_group_record_audio.current == 0);
    if (btn_group_record_audio.current == 0) {
        lv_obj_add_flag(pp_record.p_arr.panel[ROW_AUDIO_SOURCE], FLAG_SELECTABLE);
    } else {
        lv_obj_clear_flag(pp_record.p_arr.panel[ROW_AUDIO_SOURCE], FLAG_SELECTABLE);
    }

    btn_group_enable(&btn_group_file_naming, rtc_has_battery() == 0);
    if (rtc_has_battery() == 0) {
        lv_obj_add_flag(pp_record.p_arr.panel[ROW_FILE_NAMING], FLAG_SELECTABLE);
    } else {
        lv_obj_clear_flag(pp_record.p_arr.panel[ROW_FILE_NAMING], FLAG_SELECTABLE);
    }
}

static void page_record_update_bitrate_slider_label(int value) {
    char buf[32];
    if (value <= 24)
        snprintf(buf, sizeof(buf), "%dM (%s)", value, _lang("Stock"));
    else if (value >= 50)
        snprintf(buf, sizeof(buf), "%dM (%s)", value, _lang("Max"));
    else
        snprintf(buf, sizeof(buf), "%dM", value);
    lv_label_set_text(slider_group_bitrate.label, buf);
}

static void page_record_exit_slider() {
    if (selected_slider_group != NULL) {
        lv_obj_add_style(selected_slider_group->slider, &style_silder_main, LV_PART_MAIN);
        app_state_push(APP_STATE_SUBMENU);
        selected_slider_group = NULL;
    }
}

static void page_record_exit() {
    page_record_exit_slider();
}

static void page_record_bitrate_inc() {
    int32_t val = lv_slider_get_value(slider_group_bitrate.slider);
    if (val < 50) {
        val += 2;
        if (val > 50) val = 50;
        lv_slider_set_value(slider_group_bitrate.slider, val, LV_ANIM_OFF);
        page_record_update_bitrate_slider_label(val);
        g_setting.record.bitrate_mbps = (uint16_t)val;
        ini_putl("record", "bitrate_mbps", g_setting.record.bitrate_mbps, SETTING_INI);
    }
}

static void page_record_bitrate_dec() {
    int32_t val = lv_slider_get_value(slider_group_bitrate.slider);
    if (val > 24) {
        val -= 2;
        if (val < 24) val = 24;
        lv_slider_set_value(slider_group_bitrate.slider, val, LV_ANIM_OFF);
        page_record_update_bitrate_slider_label(val);
        g_setting.record.bitrate_mbps = (uint16_t)val;
        ini_putl("record", "bitrate_mbps", g_setting.record.bitrate_mbps, SETTING_INI);
    }
}

static void page_record_on_roller(uint8_t key) {
    if (selected_slider_group == NULL)
        return;

    if (key == DIAL_KEY_UP) {
        page_record_bitrate_dec();
    } else if (key == DIAL_KEY_DOWN) {
        page_record_bitrate_inc();
    }
}

static lv_obj_t *page_record_create(lv_obj_t *parent, panel_arr_t *arr) {
    char buf[256];
    lv_obj_t *page = lv_menu_page_create(parent, NULL);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(page, 1053, 900);
    lv_obj_add_style(page, &style_subpage, LV_PART_MAIN);

    lv_obj_t *section = lv_menu_section_create(page);
    lv_obj_add_style(section, &style_submenu, LV_PART_MAIN);
    lv_obj_set_size(section, 1053, 900);

    snprintf(buf, sizeof(buf), "%s:", _lang("Record Option"));
    create_text(NULL, section, false, buf, LV_MENU_ITEM_BUILDER_VARIANT_2);

    lv_obj_t *cont = lv_obj_create(section);
    lv_obj_set_size(cont, 1053, 900);
    lv_obj_set_pos(cont, 0, 0);
    lv_obj_set_layout(cont, LV_LAYOUT_GRID);
    lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(cont, &style_context, LV_PART_MAIN);

    lv_obj_set_style_grid_column_dsc_array(cont, col_dsc, 0);
    lv_obj_set_style_grid_row_dsc_array(cont, row_dsc, 0);

    create_select_item(arr, cont);

    create_btn_group_item(&btn_group_record_mode, cont, 2, _lang("Record Mode"), _lang("Auto"), _lang("Manual"), "", "", ROW_RECORD_MODE);
    create_btn_group_item(&btn_group_format, cont, 2, _lang("Record Format"), "MP4", "TS", "", "", ROW_FORMAT);
    create_btn_group_item(&btn_group_high_bitrate, cont, 2, _lang("High Bitrate"), _lang("Off"), _lang("On"), "", "", ROW_HIGH_BITRATE);
    create_slider_item(&slider_group_bitrate, cont, _lang("Bitrate"), 50, g_setting.record.bitrate_mbps, ROW_BITRATE_SLIDER);
    lv_slider_set_range(slider_group_bitrate.slider, 24, 50);
    lv_slider_set_value(slider_group_bitrate.slider, g_setting.record.bitrate_mbps, LV_ANIM_OFF);
    page_record_update_bitrate_slider_label(g_setting.record.bitrate_mbps);

    create_btn_group_item(&btn_group_record_osd, cont, 2, _lang("Record OSD"), _lang("Yes"), _lang("No"), "", "", ROW_RECORD_OSD);
    create_btn_group_item(&btn_group_record_audio, cont, 2, _lang("Record Audio"), _lang("Yes"), _lang("No"), "", "", ROW_RECORD_AUDIO);
    create_btn_group_item(&btn_group_audio_source, cont, 3, _lang("Audio Source"), _lang("Mic"), _lang("Line In"), _lang("A/V In"), "", ROW_AUDIO_SOURCE);
    create_btn_group_item(&btn_group_file_naming, cont, 2, _lang("Naming Scheme"), _lang("Digits"), _lang("Date"), "", "", ROW_FILE_NAMING);
    snprintf(buf, sizeof(buf), "< %s", _lang("Back"));
    create_label_item(cont, buf, 1, ROW_BACK, 1);

    btn_group_set_sel(&btn_group_record_mode, g_setting.record.mode_manual ? 1 : 0);
    btn_group_set_sel(&btn_group_format, g_setting.record.format_ts ? 1 : 0);
    btn_group_set_sel(&btn_group_high_bitrate, g_setting.record.high_bitrate ? 1 : 0);
    btn_group_set_sel(&btn_group_record_osd, g_setting.record.osd ? 0 : 1);
    btn_group_set_sel(&btn_group_record_audio, g_setting.record.audio ? 0 : 1);
    btn_group_set_sel(&btn_group_audio_source, g_setting.record.audio_source);
    btn_group_set_sel(&btn_group_file_naming, g_setting.record.naming);

    lv_obj_t *label2 = lv_label_create(cont);
    snprintf(buf, sizeof(buf), "%s.\n%s.",
             _lang("MP4 format requires properly closing files or the files will be corrupt"),
             _lang("TS format is highly recommended"));
    lv_label_set_text(label2, buf);
    lv_obj_set_style_text_font(label2, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_align(label2, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_color(label2, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_pad_top(label2, 12, 0);
    lv_label_set_long_mode(label2, LV_LABEL_LONG_WRAP);
    lv_obj_set_grid_cell(label2, LV_GRID_ALIGN_START, 1, 5,
                         LV_GRID_ALIGN_START, 9, 1);

    update_visibility();

    return page;
}

static void page_record_on_click(uint8_t key, int sel) {
    if (selected_slider_group != NULL) {
        page_record_exit_slider();
        return;
    }

    switch (sel) {
    case ROW_RECORD_MODE:
        btn_group_toggle_sel(&btn_group_record_mode);
        g_setting.record.mode_manual = btn_group_get_sel(&btn_group_record_mode);
        settings_put_bool("record", "mode_manual", g_setting.record.mode_manual);
        break;

    case ROW_FORMAT:
        btn_group_toggle_sel(&btn_group_format);
        g_setting.record.format_ts = btn_group_get_sel(&btn_group_format);
        settings_put_bool("record", "format_ts", g_setting.record.format_ts);
        if (g_setting.record.format_ts)
            ini_puts("record", "type", "ts", REC_CONF);
        else
            ini_puts("record", "type", "mp4", REC_CONF);
        break;

    case ROW_HIGH_BITRATE:
        btn_group_toggle_sel(&btn_group_high_bitrate);
        g_setting.record.high_bitrate = (btn_group_get_sel(&btn_group_high_bitrate) == 1);
        settings_put_bool("record", "high_bitrate", g_setting.record.high_bitrate);
        update_visibility();
        break;

    case ROW_BITRATE_SLIDER:
        if (!g_setting.record.high_bitrate)
            break;
        app_state_push(APP_STATE_SUBMENU_ITEM_FOCUSED);
        lv_obj_add_style(slider_group_bitrate.slider, &style_silder_select, LV_PART_MAIN);
        selected_slider_group = &slider_group_bitrate;
        break;

    case ROW_RECORD_OSD:
        btn_group_toggle_sel(&btn_group_record_osd);
        g_setting.record.osd = !btn_group_get_sel(&btn_group_record_osd);
        settings_put_bool("record", "osd", g_setting.record.osd);
        break;

    case ROW_RECORD_AUDIO:
        btn_group_toggle_sel(&btn_group_record_audio);
        g_setting.record.audio = !btn_group_get_sel(&btn_group_record_audio);
        settings_put_bool("record", "audio", g_setting.record.audio);
        update_visibility();
        break;

    case ROW_AUDIO_SOURCE:
        btn_group_toggle_sel(&btn_group_audio_source);
        g_setting.record.audio_source = btn_group_get_sel(&btn_group_audio_source);
        ini_putl("record", "audio_source", g_setting.record.audio_source, SETTING_INI);
        break;

    case ROW_FILE_NAMING:
        if (rtc_has_battery() == 0) {
            btn_group_toggle_sel(&btn_group_file_naming);
            g_setting.record.naming = btn_group_get_sel(&btn_group_file_naming);
            ini_putl("record", "naming", g_setting.record.naming, SETTING_INI);
        }
        break;

    default:
        break;
    }
}

page_pack_t pp_record = {
    .p_arr = {
        .cur = 0,
        .max = ROW_COUNT,
    },
    .name = "Record Option",
    .create = page_record_create,
    .enter = NULL,
    .exit = page_record_exit,
    .on_created = NULL,
    .on_update = NULL,
    .on_roller = page_record_on_roller,
    .on_click = page_record_on_click,
    .on_right_button = NULL,
};
