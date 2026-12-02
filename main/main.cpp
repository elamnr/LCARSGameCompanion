// Game Companion for the Waveshare ESP32-C6-Touch-AMOLED-2.16.
// A home menu plus small apps, with sound, saved settings and a screen that
// dims and turns off when the device is left alone.

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include <esp_random.h>
#include <bootloader_random.h>

#include "lvgl.h"
#include "lvgl_bsp.h"
#include "power_bsp.h"
#include "input.h"
#include "settings.h"
#include "sound.h"
#include <esp_system.h>
#include "apps.h"

#define TAG "main"

// Brightness and the screen-off time come from settings. The screen dims a
// quarter of the way to turning off (but never sooner than ten seconds).
#define BRIGHTNESS_DIM  10

typedef enum { SCREEN_OFF, SCREEN_DIM, SCREEN_ON } screen_level_t;
static screen_level_t screen_level = SCREEN_ON;

static I2cMasterBus i2c_bus(7, 8, 0); // scl, sda, port
static DisplayPort *display = NULL;

static app_id_t current_app = APP_HOME;
static uint32_t last_switch_ms = 0;

void app_show(app_id_t id)
{
    // Ignore double taps while a switch is still animating.
    uint32_t now = lv_tick_get();
    if (last_switch_ms != 0 && now - last_switch_ms < 300) {
        return;
    }
    last_switch_ms = now ? now : 1;

    lv_obj_t *scr = NULL;
    switch (id) {
    case APP_DICE:    scr = dice_create();    break;
    case APP_CHOOSER: scr = chooser_create(); break;
    case APP_TIMER:   scr = timer_create();   break;
    case APP_SCORE:   scr = score_create();   break;
    case APP_COIN:    scr = coin_create();    break;
    case APP_SPINNER: scr = spinner_create(); break;
    case APP_SETTINGS: scr = settings_create(); break;
    case APP_HOME:
    default:          scr = home_create();    break;
    }
    current_app = id;
    settings_save();
    lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_NONE, 0, 0, true); // screens snap, no fade
    ESP_LOGI(TAG, "showing app %d", (int)id);
}

uint32_t random_below(uint32_t n)
{
    // Rejection sampling so every outcome is exactly equally likely.
    uint32_t limit = UINT32_MAX - (UINT32_MAX % n);
    uint32_t r;
    do {
        r = esp_random();
    } while (r >= limit);
    return r % n;
}

// The BOOT button wakes the screen, or returns to the home menu if it is on.
static void home_button_timer(lv_timer_t *t)
{
    if (!input_home_button_pressed()) {
        return;
    }
    lv_display_trigger_activity(NULL);
    if (screen_level == SCREEN_ON && current_app != APP_HOME) {
        app_show(APP_HOME);
    }
}

// Dims the screen, then turns it off, as the device sits unused. Touching,
// shaking (in apps that use it), the BOOT button or a running turn timer all
// count as use.
static void power_timer(lv_timer_t *t)
{
    if (input_take_wake_request()) {
        lv_display_trigger_activity(NULL);
    }
    uint32_t idle = lv_display_get_inactive_time(NULL);
    uint32_t off_ms = SCREEN_OFF_MS[settings.screen_off_idx];
    uint32_t dim_ms = LV_MAX(off_ms / 4, 10000);
    screen_level_t level = SCREEN_ON;
    if (off_ms != 0) {
        level = idle >= off_ms ? SCREEN_OFF : idle >= dim_ms ? SCREEN_DIM : SCREEN_ON;
    }
    if (level == screen_level) {
        return;
    }
    screen_level = level;
    input_set_screen_off(level == SCREEN_OFF);
    display->Set_Backlight(level == SCREEN_ON ? settings_brightness_pct() : level == SCREEN_DIM ? BRIGHTNESS_DIM : 0);
    if (level != SCREEN_ON) {
        settings_save(); // a good moment: nobody is mid-tap
    }
    ESP_LOGI(TAG, "screen %s", level == SCREEN_ON ? "on" : level == SCREEN_DIM ? "dimmed" : "off");
}

void screen_apply_settings(void)
{
    if (screen_level == SCREEN_ON) {
        display->Set_Backlight(settings_brightness_pct());
    }
}

extern "C" void app_main(void)
{
    // Wi-Fi and Bluetooth are off, so turn on the hardware entropy source
    // to make esp_random() truly random.
    bootloader_random_enable();
    settings_load();

    Custom_PmicPortInit(&i2c_bus, 0x34);
    display = new DisplayPort(i2c_bus, 480, 480);
    display->DisplayPort_TouchInit();
    Lvgl_PortInit(*display);
    sound_init();

    if (Lvgl_lock(-1) == ESP_OK) {
        input_init(*display, i2c_bus);
        display->Set_Backlight(settings_brightness_pct());
        lv_screen_load(home_create());
        lv_timer_create(home_button_timer, 50, NULL);
        lv_timer_create(power_timer, 200, NULL);
        Lvgl_unlock();
    }
    ESP_LOGI(TAG, "ready");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        ESP_LOGI(TAG, "alive, free memory %u bytes (lowest %u)", (unsigned)esp_get_free_heap_size(),
                 (unsigned)esp_get_minimum_free_heap_size());
    }
}
