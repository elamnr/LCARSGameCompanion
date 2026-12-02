// Score counter for 2 to 4 players. Tap the right half of a panel to add a
// point, the left half to take one away; hold to keep counting. The "from"
// button picks the starting value (for life totals); holding reset sets every
// score to it. Scores live in settings, so they survive a power cycle.

#include <esp_log.h>

#include "apps.h"
#include "settings.h"
#include "sound.h"

#define TAG "score"

#define MAX_PLAYERS SCORE_PLAYERS_MAX
#define GAP    8
#define CAP_W  84

static const uint32_t COLORS[MAX_PLAYERS] = {BL_TAN, BL_PEACH, BL_VIOLET, BL_SKY};

#define scores       settings.scores
#define player_count settings.score_players

static const int16_t START_VALUES[] = {0, 20, 40, 50};
#define START_COUNT ((int)(sizeof(START_VALUES) / sizeof(START_VALUES[0])))

static lv_obj_t *content;
static lv_obj_t *panels[MAX_PLAYERS];
static lv_obj_t *score_labels[MAX_PLAYERS];
static lv_obj_t *side_blocks[4]; // players, starting value, reset, default

// user_data packs the player and what the touch means: -1, +1, or 0 for
// "decide by which half of the strip was touched".
#define PACK(player, delta) ((void *)(intptr_t)(((player) << 2) | ((delta) + 1)))

static void panel_cb(lv_event_t *e)
{
    int packed = (int)(intptr_t)lv_event_get_user_data(e);
    int player = packed >> 2;
    int delta = (packed & 3) - 1;
    if (delta == 0) {
        lv_indev_t *indev = lv_indev_active();
        if (indev == NULL) {
            return;
        }
        lv_point_t p;
        lv_area_t area;
        lv_indev_get_point(indev, &p);
        lv_obj_get_coords(lv_event_get_current_target_obj(e), &area);
        delta = p.x >= (area.x1 + area.x2) / 2 ? 1 : -1;
    }
    int next = scores[player] + delta;
    if (next < -999 || next > 9999) {
        return;
    }
    scores[player] = (int16_t)next;
    sound_play(SND_JOIN);
    lv_label_set_text_fmt(score_labels[player], "%d", next);
}

static void show_sides(void)
{
    char text[16];
    lv_snprintf(text, sizeof(text), "%d PLAY", player_count);
    bl_button_set_text(side_blocks[0], text);
    lv_snprintf(text, sizeof(text), "FROM %d", (int)settings.score_start);
    bl_button_set_text(side_blocks[1], text);
}

// One strip per player: minus cap, the score in the open black, plus cap.
static void build_panels(void)
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (panels[i]) {
            lv_obj_delete(panels[i]);
            panels[i] = NULL;
        }
    }

    int h = (UI_CONTENT_H - GAP * (player_count - 1)) / player_count;
    const lv_font_t *font = player_count == 2 ? &bl_antonio_120 : &bl_antonio_72;

    for (int i = 0; i < player_count; i++) {
        lv_obj_t *panel = bl_box(content, 0, i * (h + GAP), UI_CONTENT_W, h);
        lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(panel, panel_cb, LV_EVENT_SHORT_CLICKED, PACK(i, 0));
        lv_obj_add_event_cb(panel, panel_cb, LV_EVENT_LONG_PRESSED_REPEAT, PACK(i, 0));
        panels[i] = panel;

        lv_obj_t *minus = bl_button(panel, BL_CAP_LEFT, 0, 0, CAP_W, h, COLORS[i], "-", &bl_antonio_40, true,
                                    panel_cb, LV_EVENT_SHORT_CLICKED, PACK(i, -1));
        lv_obj_add_event_cb(minus, panel_cb, LV_EVENT_LONG_PRESSED_REPEAT, PACK(i, -1));
        lv_obj_t *plus = bl_button(panel, BL_CAP_RIGHT, UI_CONTENT_W - CAP_W, 0, CAP_W, h, COLORS[i], "+",
                                   &bl_antonio_40, true, panel_cb, LV_EVENT_SHORT_CLICKED, PACK(i, 1));
        lv_obj_add_event_cb(plus, panel_cb, LV_EVENT_LONG_PRESSED_REPEAT, PACK(i, 1));

        lv_obj_t *name = bl_label(panel, "", &bl_antonio_16, COLORS[i]);
        lv_label_set_text_fmt(name, "P%d", i + 1);
        lv_obj_set_pos(name, CAP_W + 10, 2);

        lv_obj_t *score = bl_label(panel, "", font, COLORS[i]);
        lv_label_set_text_fmt(score, "%d", scores[i]);
        lv_obj_center(score);
        score_labels[i] = score;
    }
    show_sides();
}

static void players_cb(lv_event_t *e)
{
    player_count = player_count >= MAX_PLAYERS ? 2 : player_count + 1;
    build_panels();
}

// Cycles the starting value. Existing scores are left alone until reset.
static void start_cb(lv_event_t *e)
{
    int idx = 0;
    for (int i = 0; i < START_COUNT; i++) {
        if (START_VALUES[i] == settings.score_start) {
            idx = (i + 1) % START_COUNT;
        }
    }
    settings.score_start = START_VALUES[idx];
    show_sides();
}

// Holding the reset block sets every score back to the starting value.
static void reset_cb(lv_event_t *e)
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        scores[i] = settings.score_start;
    }
    build_panels();
    ESP_LOGI(TAG, "scores reset");
}

// Holding the default block goes back to a fresh two-player game from zero.
static void default_cb(lv_event_t *e)
{
    sound_play(SND_CONFIRM);
    player_count = 2;
    settings.score_start = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        scores[i] = 0;
    }
    build_panels();
    ESP_LOGI(TAG, "scores back to default");
}

lv_obj_t *score_create(void)
{
    lv_obj_t *scr = ui_make_screen();
    for (int i = 0; i < MAX_PLAYERS; i++) {
        panels[i] = NULL; // the previous screen's panels were deleted with it
    }
    static const ui_side_t SIDES[] = {
        {"2 PLAY", BL_PEACH,  players_cb, LV_EVENT_CLICKED},
        {"FROM 0", BL_VIOLET, start_cb,   LV_EVENT_CLICKED},
        {"HOLD\nRESET", BL_AMBER, reset_cb, LV_EVENT_LONG_PRESSED},
        {"HOLD\nDEFAULT", BL_RUST, default_cb, LV_EVENT_LONG_PRESSED},
    };
    content = ui_frame(scr, "SCORES", "03-44", true, SIDES, 4, side_blocks);
    build_panels();
    return scr;
}
