// Dice roller: pick a die size and how many, then shake the device (or tap
// the result) to roll.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <esp_log.h>

#include "apps.h"
#include "input.h"
#include "settings.h"
#include "sound.h"

#define TAG "dice"

#define MAX_DICE          10
#define SETTLE_MS         350    // dice keep tumbling this long after the last jolt
#define TAP_TUMBLE_MS     600
#define TUMBLE_FRAME_MS   60

static const int SIDES[] = {4, 6, 8, 10, 12, 20, 100};
#define SIDE_COUNT ((int)(sizeof(SIDES) / sizeof(SIDES[0])))

static lv_obj_t *side_buttons[7];
static lv_obj_t *count_label;
static lv_obj_t *total_label;
static lv_obj_t *detail_label;

// The chosen die and count live in settings so they survive a power cycle.
#define side_idx   settings.dice_side_idx
#define dice_count settings.dice_count
static shake_t shake;
static uint32_t tumble_until_ms;
static uint32_t last_frame_ms;
static bool tumbling;

static int roll_all(int *out)
{
    int total = 0;
    for (int i = 0; i < dice_count; i++) {
        out[i] = (int)random_below(SIDES[side_idx]) + 1;
        total += out[i];
    }
    return total;
}

static void show_prompt(void)
{
    for (int i = 0; i < SIDE_COUNT; i++) {
        bl_shape_set_selected(side_buttons[i], i == side_idx);
    }
    lv_label_set_text_fmt(count_label, "%dD%d", dice_count, SIDES[side_idx]);
    lv_label_set_text(total_label, "--");
    lv_obj_set_style_text_color(total_label, lv_color_hex(BL_AMBER), 0);
    lv_label_set_text(detail_label, "READY");
}

static void show_tumble_frame(void)
{
    int rolls[MAX_DICE];
    lv_label_set_text_fmt(total_label, "%d", roll_all(rolls));
    lv_obj_set_style_text_color(total_label, lv_color_hex(BL_AMBER), 0);
    lv_label_set_text(detail_label, "ROLLING");
    sound_play(SND_RATTLE);
}

static void show_final_roll(void)
{
    int rolls[MAX_DICE];
    int total = roll_all(rolls);
    int sides = SIDES[side_idx];

    lv_label_set_text_fmt(total_label, "%d", total);

    // Highlight the best and worst possible totals.
    uint32_t color = BL_PEACH;
    if (total == dice_count * sides) {
        color = BL_SUNFLOWER;
    } else if (total == dice_count) {
        color = BL_RED;
    }
    lv_obj_set_style_text_color(total_label, lv_color_hex(color), 0);

    char detail[96];
    int len = snprintf(detail, sizeof(detail), "%dD%d", dice_count, sides);
    if (dice_count > 1) {
        len += snprintf(detail + len, sizeof(detail) - len, ":  ");
        for (int i = 0; i < dice_count && len < (int)sizeof(detail); i++) {
            len += snprintf(detail + len, sizeof(detail) - len, i ? " + %d" : "%d", rolls[i]);
        }
    }
    lv_label_set_text(detail_label, detail);
    sound_play(SND_DONE);
    ESP_LOGI(TAG, "rolled %s = %d", detail, total);
}

static void dice_timer(lv_timer_t *t)
{
    uint32_t now = lv_tick_get();

    if (input_shake_poll(&shake)) {
        tumble_until_ms = now + SETTLE_MS;
        lv_display_trigger_activity(NULL); // shaking counts as using the device
    }

    if ((int32_t)(tumble_until_ms - now) > 0) {
        tumbling = true;
        if (now - last_frame_ms >= TUMBLE_FRAME_MS) {
            last_frame_ms = now;
            show_tumble_frame();
        }
    } else if (tumbling) {
        tumbling = false;
        shake.jolts = 0;
        show_final_roll();
    }
}

static void sides_cb(lv_event_t *e)
{
    side_idx = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    show_prompt();
}

static void count_cb(lv_event_t *e)
{
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    int next = dice_count + delta;
    if (next >= 1 && next <= MAX_DICE) {
        dice_count = (uint8_t)next;
        show_prompt();
    }
}

static void tap_roll_cb(lv_event_t *e)
{
    tumble_until_ms = lv_tick_get() + TAP_TUMBLE_MS;
}

// Back to the most common roll: one six-sided die.
static void default_cb(lv_event_t *e)
{
    sound_play(SND_CONFIRM);
    side_idx = 1;
    dice_count = 1;
    tumble_until_ms = 0;
    tumbling = false;
    shake.jolts = 0;
    show_prompt();
}

static void deleted_cb(lv_event_t *e)
{
    lv_timer_delete((lv_timer_t *)lv_event_get_user_data(e));
}

lv_obj_t *dice_create(void)
{
    shake.jolts = 0;
    tumbling = false;
    tumble_until_ms = 0;
    last_frame_ms = 0;

    lv_obj_t *scr = ui_make_screen();
    static const ui_side_t ARM_BLOCKS[] = {{"DEFAULT", BL_RUST, default_cb, LV_EVENT_CLICKED}};
    lv_obj_t *content = ui_frame(scr, "DICE", "22-01", true, ARM_BLOCKS, 1, NULL);

    // Die size: a run of four blocks and a run of three, one selected.
    static const char *NAMES[] = {"D4", "D6", "D8", "D10", "D12", "D20", "D100"};
    for (int i = 0; i < SIDE_COUNT; i++) {
        bool top = i < 4;
        int n = top ? 4 : 3;
        int col = top ? i : i - 4;
        int w = (UI_CONTENT_W - BL_SEAM * (n - 1)) / n;
        bl_kind_t kind = col == 0 ? BL_CAP_LEFT : col == n - 1 ? BL_CAP_RIGHT : BL_BLOCK;
        side_buttons[i] = bl_button(content, kind, col * (w + BL_SEAM), top ? 0 : 50, w, 46,
                                    top ? BL_TAN : BL_PEACH, NAMES[i], &bl_antonio_20, false,
                                    sides_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    // Number of dice: minus, what will be rolled, plus.
    bl_button(content, BL_CAP_LEFT, 0, 110, 96, 52, BL_AMBER, "-", &bl_antonio_28, true,
              count_cb, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    bl_button(content, BL_CAP_RIGHT, UI_CONTENT_W - 96, 110, 96, 52, BL_AMBER, "+", &bl_antonio_28, true,
              count_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    count_label = bl_label(content, "", &bl_antonio_40, BL_TAN);
    lv_obj_align(count_label, LV_ALIGN_TOP_MID, 0, 114);

    // Result area; tapping it rolls too.
    lv_obj_t *result = bl_box(content, 0, 172, UI_CONTENT_W, UI_CONTENT_H - 172);
    lv_obj_add_flag(result, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(result, tap_roll_cb, LV_EVENT_CLICKED, NULL);

    total_label = bl_label(result, "", &bl_antonio_120, BL_PEACH);
    lv_obj_align(total_label, LV_ALIGN_TOP_MID, 0, 0);

    detail_label = bl_label(result, "", &bl_antonio_20, BL_VIOLET);
    lv_obj_set_width(detail_label, UI_CONTENT_W - 16);
    lv_obj_set_style_text_align(detail_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(detail_label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(detail_label, LV_ALIGN_TOP_MID, 0, 132);

    lv_obj_t *hint = bl_label(result, "SHAKE \xE2\x80\xA2 OR TAP HERE TO ROLL", &bl_saira_16, BL_AMBER);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);

    show_prompt();
    lv_timer_t *timer = lv_timer_create(dice_timer, 20, NULL);
    lv_obj_add_event_cb(scr, deleted_cb, LV_EVENT_DELETE, timer);
    return scr;
}
