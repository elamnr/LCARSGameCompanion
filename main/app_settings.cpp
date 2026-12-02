// Settings: three pages chosen from the left arm. SOUND turns effects on or
// off and sets the volume, SCREEN sets brightness and how long the screen
// stays on, and POWER shows the battery. Holding DEFAULT puts sound and screen
// settings back to how the device ships; game data is left alone.

#include <esp_log.h>
#include <esp_timer.h>

#include "apps.h"
#include "power_bsp.h"
#include "settings.h"
#include "sound.h"

#define TAG "settings_ui"

typedef enum { PAGE_SOUND, PAGE_SCREEN, PAGE_POWER, PAGE_COUNT } page_t;

static page_t page = PAGE_SOUND; // remembered while the device stays on
static lv_obj_t *content;
static lv_obj_t *tabs[4];        // the three pages, then DEFAULT

// Widgets of whichever page is showing; NULL when it is not.
static lv_obj_t *sound_on, *sound_off;
static lv_obj_t *meter[LEVEL_MAX];
static lv_obj_t *off_label;
static lv_obj_t *batt_number, *batt_unit, *batt_status, *batt_volts, *batt_usb, *batt_uptime;

static void build_page(void);

// Headline in wide light type with a smaller line under it.
static void add_heading(const char *head, const char *sub)
{
    lv_obj_t *h = bl_label(content, head, &bl_saira_28, BL_PEACH);
    lv_obj_set_pos(h, 0, 2);
    lv_obj_t *s = bl_label(content, sub, &bl_saira_16, BL_AMBER);
    lv_obj_set_pos(s, 0, 34);
}

static void add_caption(const char *text, int y)
{
    lv_obj_t *c = bl_label(content, text, &bl_antonio_20, BL_TAN);
    lv_obj_set_pos(c, 0, y);
}

// Minus cap, five level blocks, plus cap.
#define STEP_W   72
#define ROW_H    56
#define METER_W  44

static void show_meter(int level)
{
    for (int i = 0; i < LEVEL_MAX; i++) {
        bl_shape_set_color(meter[i], i < level ? BL_PEACH : BL_RUST);
    }
}

static void add_meter(int y, lv_event_cb_t cb, int level)
{
    bl_button(content, BL_CAP_LEFT, 0, y, STEP_W, ROW_H, BL_AMBER, "-", &bl_antonio_28, true,
              cb, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    bl_button(content, BL_CAP_RIGHT, UI_CONTENT_W - STEP_W, y, STEP_W, ROW_H, BL_AMBER, "+", &bl_antonio_28, true,
              cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    int x = STEP_W + BL_SEAM + 2;
    for (int i = 0; i < LEVEL_MAX; i++) {
        meter[i] = bl_shape(content, BL_BLOCK, x + i * (METER_W + BL_SEAM), y, METER_W, ROW_H, BL_RUST);
    }
    show_meter(level);
}

// ---- Sound ----

static void show_sound_switch(void)
{
    bl_shape_set_selected(sound_on, !settings.muted);
    bl_shape_set_selected(sound_off, settings.muted);
}

static void sound_switch_cb(lv_event_t *e)
{
    settings.muted = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    show_sound_switch();
    sound_play(SND_CONFIRM); // confirms sound is on; silent when muting
}

static void volume_cb(lv_event_t *e)
{
    int next = settings.volume_level + (int)(intptr_t)lv_event_get_user_data(e);
    if (next < 1 || next > LEVEL_MAX) {
        return;
    }
    settings.volume_level = (uint8_t)next;
    sound_apply_volume();
    show_meter(next);
    sound_play(SND_DONE); // so the new level can be heard
}

static void test_cb(lv_event_t *e)
{
    sound_play(SND_FANFARE);
}

static void build_sound(void)
{
    add_heading("AUDIO", "EFFECTS \xE2\x80\xA2 VOLUME");

    add_caption("EFFECTS", 74);
    int half = (UI_CONTENT_W - BL_SEAM) / 2;
    sound_on = bl_button(content, BL_CAP_LEFT, 0, 102, half, ROW_H, BL_TAN, "ON", &bl_antonio_28, false,
                         sound_switch_cb, LV_EVENT_CLICKED, (void *)(intptr_t)0);
    sound_off = bl_button(content, BL_CAP_RIGHT, half + BL_SEAM, 102, half, ROW_H, BL_TAN, "OFF", &bl_antonio_28,
                          false, sound_switch_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    show_sound_switch();

    add_caption("VOLUME", 180);
    add_meter(208, volume_cb, settings.volume_level);

    bl_button(content, BL_PILL, 0, 300, 200, ROW_H, BL_VIOLET, "TEST SOUND", &bl_antonio_28, false,
              test_cb, LV_EVENT_CLICKED, NULL);
}

// ---- Screen ----

static void brightness_cb(lv_event_t *e)
{
    int next = settings.brightness_level + (int)(intptr_t)lv_event_get_user_data(e);
    if (next < 1 || next > LEVEL_MAX) {
        return;
    }
    settings.brightness_level = (uint8_t)next;
    screen_apply_settings();
    show_meter(next);
}

static void off_cb(lv_event_t *e)
{
    int next = settings.screen_off_idx + (int)(intptr_t)lv_event_get_user_data(e);
    if (next < 0 || next >= SCREEN_OFF_COUNT) {
        return;
    }
    settings.screen_off_idx = (uint8_t)next;
    lv_label_set_text(off_label, SCREEN_OFF_NAMES[next]);
}

static void build_screen(void)
{
    add_heading("DISPLAY", "BRIGHTNESS \xE2\x80\xA2 SLEEP");

    add_caption("BRIGHTNESS", 74);
    add_meter(102, brightness_cb, settings.brightness_level);

    add_caption("SCREEN OFF AFTER", 180);
    bl_button(content, BL_CAP_LEFT, 0, 208, STEP_W, ROW_H, BL_AMBER, "-", &bl_antonio_28, true,
              off_cb, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    bl_button(content, BL_CAP_RIGHT, UI_CONTENT_W - STEP_W, 208, STEP_W, ROW_H, BL_AMBER, "+", &bl_antonio_28, true,
              off_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    off_label = bl_label(content, SCREEN_OFF_NAMES[settings.screen_off_idx], &bl_antonio_40, BL_PEACH);
    lv_obj_align(off_label, LV_ALIGN_TOP_MID, 0, 214);

    lv_obj_t *note = bl_label(content, "DIMS FIRST \xE2\x80\xA2 TOUCH TO WAKE", &bl_saira_16, BL_AMBER);
    lv_obj_set_pos(note, 0, 290);
}

// ---- Power ----

static void show_power(void)
{
    battery_info_t b;
    Pmic_ReadBattery(&b);

    if (!b.present || b.percent < 0) {
        lv_label_set_text(batt_number, "--");
        lv_obj_set_style_text_color(batt_number, lv_color_hex(BL_AMBER), 0);
        lv_label_set_text(batt_status, "NO BATTERY");
    } else {
        bool low = b.percent <= 15 && !b.charging;
        lv_label_set_text_fmt(batt_number, "%d", b.percent);
        lv_obj_set_style_text_color(batt_number, lv_color_hex(low ? BL_RED : BL_PEACH), 0);
        lv_label_set_text(batt_status, b.full ? "FULLY CHARGED" : b.charging ? "CHARGING" :
                                       low ? "BATTERY LOW" : "ON BATTERY");
    }
    lv_obj_update_layout(batt_number);
    lv_obj_align_to(batt_unit, batt_number, LV_ALIGN_OUT_RIGHT_BOTTOM, 10, -22);

    char text[20];
    lv_snprintf(text, sizeof(text), "%d.%02d V", b.millivolts / 1000, (b.millivolts % 1000) / 10);
    bl_button_set_text(batt_volts, b.present ? text : "-- V");
    bl_button_set_text(batt_usb, b.usb ? "USB IN" : "NO USB");

    uint32_t minutes = (uint32_t)(esp_timer_get_time() / 60000000LL);
    lv_snprintf(text, sizeof(text), "UP %02u:%02u", (unsigned)(minutes / 60), (unsigned)(minutes % 60));
    bl_button_set_text(batt_uptime, text);
}

static void build_power(void)
{
    add_heading("POWER", "BATTERY \xE2\x80\xA2 CHARGING");

    batt_number = bl_label(content, "--", &bl_antonio_120, BL_PEACH);
    lv_obj_set_pos(batt_number, 0, 62);
    batt_unit = bl_label(content, "PERCENT", &bl_antonio_28, BL_VIOLET);

    batt_status = bl_label(content, "", &bl_antonio_40, BL_TAN);
    lv_obj_set_pos(batt_status, 0, 196);

    // Readout: battery voltage, USB power, time since switch-on.
    int y = 270;
    batt_volts = bl_button(content, BL_CAP_LEFT, 0, y, 124, 40, BL_TAN, "", &bl_antonio_20, false,
                           NULL, LV_EVENT_CLICKED, NULL);
    batt_usb = bl_button(content, BL_BLOCK, 128, y, 124, 40, BL_LILAC, "", &bl_antonio_20, false,
                         NULL, LV_EVENT_CLICKED, NULL);
    batt_uptime = bl_button(content, BL_CAP_RIGHT, 256, y, 136, 40, BL_VIOLET, "", &bl_antonio_20, false,
                            NULL, LV_EVENT_CLICKED, NULL);
    show_power();
}

// ---- Shell ----

static void build_page(void)
{
    lv_obj_clean(content);
    sound_on = sound_off = off_label = NULL;
    batt_number = NULL;
    for (int i = 0; i < LEVEL_MAX; i++) {
        meter[i] = NULL;
    }
    for (int i = 0; i < PAGE_COUNT; i++) {
        bl_shape_set_selected(tabs[i], i == (int)page);
    }
    switch (page) {
    case PAGE_SCREEN: build_screen(); break;
    case PAGE_POWER:  build_power();  break;
    default:          build_sound();  break;
    }
}

static void tab_sound_cb(lv_event_t *e)  { page = PAGE_SOUND;  build_page(); }
static void tab_screen_cb(lv_event_t *e) { page = PAGE_SCREEN; build_page(); }
static void tab_power_cb(lv_event_t *e)  { page = PAGE_POWER;  build_page(); }

static void default_cb(lv_event_t *e)
{
    settings_default_device();
    sound_apply_volume();
    screen_apply_settings();
    build_page();
    sound_play(SND_CONFIRM);
    ESP_LOGI(TAG, "device settings back to default");
}

static void refresh_timer(lv_timer_t *t)
{
    if (page == PAGE_POWER && batt_number) {
        show_power();
    }
}

static void deleted_cb(lv_event_t *e)
{
    lv_timer_delete((lv_timer_t *)lv_event_get_user_data(e));
}

lv_obj_t *settings_create(void)
{
    lv_obj_t *scr = ui_make_screen();
    static const ui_side_t ARM_BLOCKS[] = {
        {"SOUND",  BL_PEACH,  tab_sound_cb,  LV_EVENT_CLICKED, 0},
        {"SCREEN", BL_PEACH,  tab_screen_cb, LV_EVENT_CLICKED, 0},
        {"POWER",  BL_PEACH,  tab_power_cb,  LV_EVENT_CLICKED, 0},
        {"HOLD\nDEFAULT", BL_RUST, default_cb, LV_EVENT_LONG_PRESSED, 0},
    };
    content = ui_frame(scr, "SETTINGS", "07-12", true, ARM_BLOCKS, 4, tabs);
    build_page();

    lv_timer_t *timer = lv_timer_create(refresh_timer, 2000, NULL);
    lv_obj_add_event_cb(scr, deleted_cb, LV_EVENT_DELETE, timer);
    return scr;
}
