// App framework: each app builds one LVGL screen. To add an app, write an
// xxx_create() function, add it to app_id_t and app_show(), and give it a
// tile in app_home.cpp.
#pragma once

#include <stdint.h>
#include "lvgl.h"
#include "ui.h"

typedef enum {
    APP_HOME,
    APP_DICE,
    APP_CHOOSER,
    APP_TIMER,
    APP_SCORE,
    APP_COIN,
    APP_SPINNER,
    APP_SETTINGS,
} app_id_t;

// Switches to an app; the previous screen is deleted automatically.
void app_show(app_id_t id);

lv_obj_t *home_create(void);
lv_obj_t *dice_create(void);
lv_obj_t *chooser_create(void);
lv_obj_t *timer_create(void);
lv_obj_t *score_create(void);
lv_obj_t *coin_create(void);
lv_obj_t *spinner_create(void);
lv_obj_t *settings_create(void);

// Applies the brightness from settings to the screen straight away.
void screen_apply_settings(void);

// Unbiased random integer in [0, n).
uint32_t random_below(uint32_t n);
