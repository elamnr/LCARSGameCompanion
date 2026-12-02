// Home menu: one capsule half per app, plus the Settings block in the arm.

#include "apps.h"

#define TILE_W   ((UI_CONTENT_W - BL_SEAM) / 2)
#define TILE_H   120
#define TILE_GAP 14

typedef struct {
    const char *name;
    uint32_t color;
    app_id_t app;
} tile_t;

static const tile_t TILES[] = {
    {"DICE",    BL_TAN,    APP_DICE},
    {"CHOOSER", BL_AMBER,  APP_CHOOSER},
    {"TIMER",   BL_PEACH,  APP_TIMER},
    {"SCORES",  BL_VIOLET, APP_SCORE},
    {"COIN",    BL_AMBER,  APP_COIN},
    {"SPINNER", BL_TAN,    APP_SPINNER},
};

static void tile_cb(lv_event_t *e)
{
    app_show((app_id_t)(intptr_t)lv_event_get_user_data(e));
}

static void settings_cb(lv_event_t *e)
{
    app_show(APP_SETTINGS);
}

lv_obj_t *home_create(void)
{
    lv_obj_t *scr = ui_make_screen();

    // A tall block in the arm opens Settings (sound, screen, battery).
    static const ui_side_t ARM_BLOCKS[] = {{"SETTINGS", BL_PEACH, settings_cb, LV_EVENT_CLICKED, 132}};
    lv_obj_t *content = ui_frame(scr, "COMPANION", "47-06", false, ARM_BLOCKS, 1, NULL);

    int count = (int)(sizeof(TILES) / sizeof(TILES[0]));
    for (int i = 0; i < count; i++) {
        const tile_t *t = &TILES[i];
        bool left = (i % 2) == 0;
        bl_button(content, left ? BL_CAP_LEFT : BL_CAP_RIGHT,
                  left ? 0 : TILE_W + BL_SEAM, (i / 2) * (TILE_H + TILE_GAP), TILE_W, TILE_H,
                  t->color, t->name, &bl_antonio_28, false,
                  tile_cb, LV_EVENT_CLICKED, (void *)(intptr_t)t->app);
    }
    return scr;
}
