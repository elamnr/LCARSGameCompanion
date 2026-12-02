// Spinner: put the device in the middle of the table, tap (or shake) and the
// pointer spins and slows to a random direction.

#include <math.h>
#include <esp_log.h>

#include "apps.h"
#include "input.h"
#include "sound.h"

#define TAG "spinner"

// Position inside the frame's content area.
#define CENTER_X    (UI_CONTENT_W / 2)
#define CENTER_Y    176
#define LENGTH      150
#define TIP_SIZE    46
#define SPIN_MS     3600
#define TICK_DEG    30    // a tick sounds each time the pointer passes this many degrees
#define TICK_GAP_MS 45

static lv_obj_t *line;
static lv_obj_t *tip;
static lv_obj_t *hint_label;
static lv_point_precise_t points[2];

// Angles are in tenths of a degree, clockwise from straight up.
static int32_t angle = 0;
static int32_t spin_from;
static int32_t spin_total;
static uint32_t spin_start_ms;
static uint32_t last_tick_ms;
static int32_t last_tick_step;
static bool spinning;
static shake_t shake;

static void draw_pointer(void)
{
    float rad = (float)(angle % 3600) * (float)M_PI / 1800.0f;
    int x = CENTER_X + (int)(sinf(rad) * LENGTH);
    int y = CENTER_Y - (int)(cosf(rad) * LENGTH);
    points[0].x = CENTER_X;
    points[0].y = CENTER_Y;
    points[1].x = x;
    points[1].y = y;
    lv_line_set_points(line, points, 2);
    lv_obj_set_pos(tip, x - TIP_SIZE / 2, y - TIP_SIZE / 2);
}

static void start_spin(void)
{
    if (spinning) {
        return;
    }
    // Several full turns plus a uniformly random final direction.
    spin_from = angle % 3600;
    spin_total = (int32_t)(4 + random_below(3)) * 3600 + (int32_t)random_below(3600);
    spin_start_ms = lv_tick_get();
    last_tick_step = 0;
    spinning = true;
    lv_obj_add_flag(hint_label, LV_OBJ_FLAG_HIDDEN);
}

static void spinner_timer(lv_timer_t *t)
{
    if (input_shake_poll(&shake)) {
        lv_display_trigger_activity(NULL);
        shake.jolts = 0;
        start_spin();
    }
    if (!spinning) {
        return;
    }

    uint32_t now = lv_tick_get();
    uint32_t elapsed = now - spin_start_ms;
    if (elapsed >= SPIN_MS) {
        spinning = false;
        angle = (spin_from + spin_total) % 3600;
        draw_pointer();
        lv_obj_remove_flag(hint_label, LV_OBJ_FLAG_HIDDEN);
        sound_play(SND_FANFARE);
        ESP_LOGI(TAG, "stopped at %d degrees", (int)(angle / 10));
        return;
    }

    // Ease out: fast at first, slowing to a stop (1 - (1 - t)^3).
    int64_t left = 1000 - (int64_t)(elapsed * 1000) / SPIN_MS; // 1000 down to 0
    int64_t progress = 1000000000LL - left * left * left;      // 0 up to 1e9
    int32_t travelled = (int32_t)((spin_total * progress) / 1000000000LL);
    angle = spin_from + travelled;
    draw_pointer();

    int32_t step = travelled / (TICK_DEG * 10);
    if (step != last_tick_step && now - last_tick_ms >= TICK_GAP_MS) {
        last_tick_step = step;
        last_tick_ms = now;
        sound_play(SND_TICK);
    }
}

static void tap_cb(lv_event_t *e)
{
    start_spin();
}

// Stops any spin and points the pointer straight up again.
static void default_cb(lv_event_t *e)
{
    sound_play(SND_CONFIRM);
    spinning = false;
    angle = 0;
    draw_pointer();
    lv_obj_remove_flag(hint_label, LV_OBJ_FLAG_HIDDEN);
}

static void deleted_cb(lv_event_t *e)
{
    lv_timer_delete((lv_timer_t *)lv_event_get_user_data(e));
}

lv_obj_t *spinner_create(void)
{
    spinning = false;
    shake.jolts = 0;
    angle %= 3600;

    lv_obj_t *scr = ui_make_screen();
    static const ui_side_t SIDES[] = {{"DEFAULT", BL_RUST, default_cb, LV_EVENT_CLICKED}};
    lv_obj_t *content = ui_frame(scr, "SPINNER", "36-00", true, SIDES, 1, NULL);
    lv_obj_add_flag(content, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(content, tap_cb, LV_EVENT_CLICKED, NULL);

    line = lv_line_create(content);
    lv_obj_set_pos(line, 0, 0);
    lv_obj_set_style_line_width(line, 14, 0);
    lv_obj_set_style_line_rounded(line, false, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(BL_AMBER), 0);

    lv_obj_t *hub = bl_shape(content, BL_PILL, CENTER_X - 22, CENTER_Y - 22, 44, 44, BL_TAN);
    (void)hub;

    // The tip is the one cyan highlight on the screen.
    tip = bl_shape(content, BL_PILL, 0, 0, TIP_SIZE, TIP_SIZE, BL_SKY);

    hint_label = bl_label(content, "TAP \xE2\x80\xA2 OR SHAKE TO SPIN", &bl_saira_16, BL_AMBER);
    lv_obj_align(hint_label, LV_ALIGN_BOTTOM_MID, 0, -8);

    draw_pointer();

    lv_timer_t *timer = lv_timer_create(spinner_timer, 25, NULL);
    lv_obj_add_event_cb(scr, deleted_cb, LV_EVENT_DELETE, timer);
    return scr;
}
