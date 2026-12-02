#include <string.h>
#include <esp_log.h>
#include <nvs.h>
#include <nvs_flash.h>

#include "settings.h"

#define TAG "settings"
#define SETTINGS_VERSION 2
#define V1_SIZE 16 // size of the version 1 record, which version 2 extends
#define NVS_NAMESPACE "gamecomp"
#define NVS_KEY "settings"

settings_t settings;
static settings_t saved;

const uint32_t SCREEN_OFF_MS[SCREEN_OFF_COUNT] = {30000, 60000, 180000, 300000, 600000, 0};
const char *const SCREEN_OFF_NAMES[SCREEN_OFF_COUNT] = {"30 SEC", "1 MIN", "3 MIN", "5 MIN", "10 MIN", "NEVER"};

void settings_default_device(void)
{
    settings.muted = 0;
    settings.volume_level = 3;
    settings.brightness_level = 4;
    settings.screen_off_idx = 2; // 3 minutes
}

static void set_defaults(void)
{
    memset(&settings, 0, sizeof(settings));
    settings.version = SETTINGS_VERSION;
    settings.dice_side_idx = 1;      // d6
    settings.dice_count = 1;
    settings.timer_duration_idx = 3; // 1:00
    settings.score_players = 2;
    settings_default_device();
}

void settings_load(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    set_defaults();

    nvs_handle_t nvs;
    if (err == ESP_OK && nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        settings_t stored;
        size_t len = sizeof(stored);
        esp_err_t got = nvs_get_blob(nvs, NVS_KEY, &stored, &len);
        if (got == ESP_OK && len == sizeof(stored) && stored.version == SETTINGS_VERSION) {
            settings = stored;
            ESP_LOGI(TAG, "loaded saved settings");
        } else if (got == ESP_OK && len == V1_SIZE && stored.version == 1) {
            // Keep scores and choices from before the Settings screen existed.
            memcpy(&settings, &stored, V1_SIZE);
            settings.version = SETTINGS_VERSION;
            ESP_LOGI(TAG, "upgraded saved settings");
        }
        nvs_close(nvs);
    }

    // Never trust stored values blindly: an out-of-range index would crash an app.
    if (settings.dice_side_idx > 6) settings.dice_side_idx = 1;
    if (settings.dice_count < 1 || settings.dice_count > 10) settings.dice_count = 1;
    if (settings.timer_duration_idx > 8) settings.timer_duration_idx = 3;
    if (settings.score_players < 2 || settings.score_players > SCORE_PLAYERS_MAX) settings.score_players = 2;
    settings.muted = settings.muted ? 1 : 0;
    if (settings.volume_level < 1 || settings.volume_level > LEVEL_MAX) settings.volume_level = 3;
    if (settings.brightness_level < 1 || settings.brightness_level > LEVEL_MAX) settings.brightness_level = 4;
    if (settings.screen_off_idx >= SCREEN_OFF_COUNT) settings.screen_off_idx = 2;
    saved = settings;
}

void settings_save(void)
{
    if (memcmp(&settings, &saved, sizeof(settings)) == 0) {
        return;
    }
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        ESP_LOGE(TAG, "could not open storage");
        return;
    }
    if (nvs_set_blob(nvs, NVS_KEY, &settings, sizeof(settings)) == ESP_OK && nvs_commit(nvs) == ESP_OK) {
        saved = settings;
        ESP_LOGI(TAG, "saved");
    } else {
        ESP_LOGE(TAG, "save failed");
    }
    nvs_close(nvs);
}
