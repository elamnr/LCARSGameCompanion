// Turn timer: pick a turn length, tap the dial to start or pause, and tap
// "Next turn" to restart the countdown for the next player. The countdown
// keeps running if you switch to another app.

#include <esp_log.h>

#include "apps.h"
#include "settings.h"
#include "sound.h"

#define TAG "timer"

#define WARN_MS   10000  // dial turns gold for the last ten seconds
#define FLASH_MS  4500   // dial blinks this long when time runs out
#define BLINK_MS  450    // half of the design system's 900 ms alert blink

static const int DURATIONS_S[] = {15, 30, 45, 60, 90, 120, 180, 300, 600};
#define DURATION_COUNT ((int)(sizeof(DURATIONS_S) / sizeof(DURATIONS_S[0])))

// State lives outside the screen so it survives switching apps.
#define duration_idx settings.timer_duration_idx
static bool running;
static bool done;
static int32_t remaining_ms = -1; // -1 until the app is first opened
static int last_tick_secs;
static bool engine_started;
static bool screen_open;
static uint32_t end_ms;
static uint32_t done_ms;

static lv_obj_t *arc;
static lv_obj_t *time_label;
static lv_obj_t *hint_label;
// Last values drawn, so the screen is only touched when something changes.
static int shown_secs;
static int shown_arc;
static int shown_state;
static int shown_flash;

static int32_t duration_ms(void)
{
    return DURATIONS_S[duration_idx] * 1000;
}

static void refresh(uint32_t now)
{
    int secs = (int)((remaining_ms + 999) / 1000);
    if (secs != shown_secs) {
        shown_secs = secs;
        lv_label_set_text_fmt(time_label, "%d:%02d", secs / 60, secs % 60);
    }

    int arc_value = (int)(((int64_t)remaining_ms * 360) / duration_ms());
    if (arc_value != shown_arc) {
        shown_arc = arc_value;
        lv_arc_set_value(arc, arc_value);
    }

    // 0 idle, 1 running, 2 running and nearly out, 3 paused, 4 done
    int state = 0;
    if (done) {
        state = 4;
    } else if (running) {
        state = remaining_ms <= WARN_MS ? 2 : 1;
    } else if (remaining_ms < duration_ms()) {
        state = 3;
    }
    if (state != shown_state) {
        shown_state = state;
        static const char *HINTS[] = {
            "TAP TO START", "TAP TO PAUSE", "TAP TO PAUSE", "PAUSED", "TIME EXPIRED",
        };
        // Lagoon while counting, gold as a caution, red only for the alert.
        static const uint32_t DIAL_COLORS[] = {BL_PEACH, BL_PEACH, BL_SUNFLOWER, BL_AMBER, BL_RED};
        lv_label_set_text(hint_label, HINTS[state]);
        lv_obj_set_style_arc_color(arc, lv_color_hex(DIAL_COLORS[state]), LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(arc, lv_color_hex(state == 4 ? BL_RED : BL_RUST), LV_PART_MAIN);
        lv_obj_set_style_text_color(time_label, lv_color_hex(DIAL_COLORS[state]), 0);
    }

    int flash = 0;
    if (done && now - done_ms < FLASH_MS) {
        flash = ((now - done_ms) / BLINK_MS) % 2 == 1 ? 1 : 0;
    }
    if (flash != shown_flash) {
        shown_flash = flash;
        // Blink the dial off and on; it snaps, with no fade.
        if (flash) {
            lv_obj_add_flag(arc, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(arc, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

// Runs for the life of the device once the app has been opened, so the
// countdown and its alarm keep working while another app is on screen.
static void engine_tick(lv_timer_t *t)
{
    if (!running) {
        return;
    }
    uint32_t now = lv_tick_get();
    lv_display_trigger_activity(NULL); // keep the screen on while counting
    remaining_ms = (int32_t)(end_ms - now);
    if (remaining_ms <= 0) {
        remaining_ms = 0;
        running = false;
        done = true;
        done_ms = now;
        sound_play(SND_ALARM);
        ESP_LOGI(TAG, "time's up");
        return;
    }
    // Tick on each of the last three seconds.
    int secs = (int)((remaining_ms + 999) / 1000);
    if (secs != last_tick_secs) {
        last_tick_secs = secs;
        if (secs <= 3) {
            sound_play(SND_TICK);
        }
    }
}

static void timer_tick(lv_timer_t *t)
{
    engine_tick(NULL);
    refresh(lv_tick_get());
}

static void start_fresh(bool run)
{
    uint32_t now = lv_tick_get();
    remaining_ms = duration_ms();
    end_ms = now + remaining_ms;
    running = run;
    done = false;
    last_tick_secs = -1;
    refresh(now);
}

static void dial_cb(lv_event_t *e)
{
    sound_play(SND_JOIN);
    uint32_t now = lv_tick_get();
    if (done) {
        start_fresh(false);
    } else if (running) {
        running = false; // pause; remaining_ms holds the time left
    } else {
        end_ms = now + remaining_ms;
        running = true;
    }
    refresh(now);
}

static void next_turn_cb(lv_event_t *e)
{
    start_fresh(true);
}

static void step_cb(lv_event_t *e)
{
    int next = duration_idx + (int)(intptr_t)lv_event_get_user_data(e);
    if (next >= 0 && next < DURATION_COUNT) {
        duration_idx = (uint8_t)next;
        start_fresh(false);
    }
}

// Back to a one-minute turn, stopped and full.
static void default_cb(lv_event_t *e)
{
    sound_play(SND_CONFIRM);
    duration_idx = 3;
    start_fresh(false);
}

static void deleted_cb(lv_event_t *e)
{
    lv_timer_delete((lv_timer_t *)lv_event_get_user_data(e));
    screen_open = false;
}

static void background_tick(lv_timer_t *t)
{
    if (!screen_open) {
        engine_tick(NULL);
    }
}

lv_obj_t *timer_create(void)
{
    shown_secs = shown_arc = shown_state = shown_flash = -1;
    if (remaining_ms < 0) {
        remaining_ms = duration_ms();
    }
    if (!engine_started) {
        engine_started = true;
        lv_timer_create(background_tick, 100, NULL);
    }
    screen_open = true;

    lv_obj_t *scr = ui_make_screen();
    static const ui_side_t SIDES[] = {{"DEFAULT", BL_RUST, default_cb, LV_EVENT_CLICKED}};
    lv_obj_t *content = ui_frame(scr, "TURN TIMER", "15-90", true, SIDES, 1, NULL);

    // The dial drains as time runs out. Flat, square-ended, no knob.
    arc = lv_arc_create(content);
    lv_obj_remove_style_all(arc);
    lv_obj_set_size(arc, 300, 300);
    lv_obj_align(arc, LV_ALIGN_TOP_MID, 0, 8);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_range(arc, 0, 360);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(arc, 18, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 18, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, false, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, false, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(BL_RUST), LV_PART_MAIN);

    // Invisible tap target covering the dial.
    lv_obj_t *dial = bl_box(content, 0, 0, 250, 250);
    lv_obj_align(dial, LV_ALIGN_TOP_MID, 0, 33);
    lv_obj_add_flag(dial, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(dial, dial_cb, LV_EVENT_CLICKED, NULL);

    time_label = bl_label(dial, "", &bl_antonio_72, BL_PEACH);
    lv_obj_align(time_label, LV_ALIGN_CENTER, 0, -14);

    hint_label = bl_label(dial, "", &bl_saira_16, BL_AMBER);
    lv_obj_align(hint_label, LV_ALIGN_CENTER, 0, 44);

    // Shorter, restart for the next player, longer.
    int y = UI_CONTENT_H - 56;
    bl_button(content, BL_CAP_LEFT, 0, y, 80, 56, BL_AMBER, "-", &bl_antonio_28, true,
              step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    bl_button(content, BL_BLOCK, 84, y, 224, 56, BL_TAN, "NEXT TURN", &bl_antonio_28, false,
              next_turn_cb, LV_EVENT_CLICKED, NULL);
    bl_button(content, BL_CAP_RIGHT, 312, y, 80, 56, BL_AMBER, "+", &bl_antonio_28, true,
              step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);

    timer_tick(NULL);
    lv_timer_t *timer = lv_timer_create(timer_tick, 50, NULL);
    lv_obj_add_event_cb(scr, deleted_cb, LV_EVENT_DELETE, timer);
    return scr;
}
