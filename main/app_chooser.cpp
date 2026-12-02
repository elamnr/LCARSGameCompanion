// Chooser: each player touches the screen to drop a ring. The ring stays
// where it was dropped, so players can tap and let go (the touch chip only
// tracks two fingers at once, so not everyone can hold). Once no new player
// has joined for a moment, one ring is picked at random and highlighted.

#include <esp_log.h>

#include "apps.h"
#include "input.h"
#include "sound.h"

#define TAG "chooser"

#define MAX_PLAYERS      8
#define HELD_RADIUS      130    // px: a touch this close to a held ring is the same finger
#define REGRAB_RADIUS    75     // px: touching this close to a dropped ring picks it back up
#define LOST_FRAMES      4      // frames a finger may vanish before it counts as lifted
#define JOIN_WINDOW_MS   3000   // pick happens this long after the last player joined
#define SOLO_TIMEOUT_MS  8000   // a lone ring is cleared after this long
#define REPLAY_GUARD_MS  1500   // taps are ignored this long after the pick
#define RING_SIZE        120
#define WINNER_SIZE      230

static const uint32_t COLORS[MAX_PLAYERS] = {
    BL_TAN, BL_VIOLET, BL_SUNFLOWER, BL_SKY, BL_ROSE, BL_ICE, BL_PEACH, BL_ORCHID,
};

typedef struct {
    bool active;  // ring is on screen
    bool held;    // a finger is on it right now
    int lost;
    int16_t x, y;
    lv_obj_t *ring;
} slot_t;

typedef enum { WAITING, CHOSEN } phase_t;

static slot_t slots[MAX_PLAYERS];
static phase_t phase;
static int winner;
static uint32_t last_join_ms;
static uint32_t chosen_ms;
static int prev_touch_count;
static bool ignore_until_lift;
static lv_obj_t *hint_box;
static lv_obj_t *head_label;  // wide headline
static lv_obj_t *sub_label;   // smaller line under it
static lv_obj_t *chrome;      // frame pieces, hidden while a round is on

// Shows a headline and sub-line at the middle, top or bottom of the screen.
static void show_hint(const char *head, const char *sub, lv_align_t align, int y)
{
    lv_label_set_text(head_label, head);
    lv_label_set_text(sub_label, sub);
    lv_obj_align(hint_box, align, 0, y);
    lv_obj_remove_flag(hint_box, LV_OBJ_FLAG_HIDDEN);
}

static void place_ring(slot_t *s, int size)
{
    lv_obj_set_size(s->ring, size, size);
    lv_obj_set_pos(s->ring, s->x - size / 2, s->y - size / 2);
}

static void style_ring(slot_t *s, uint32_t color, bool filled)
{
    lv_obj_set_style_border_color(s->ring, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(s->ring, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(s->ring, filled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

static int nearest_slot(const touch_point_t *t, bool want_held, int radius, const bool *taken)
{
    int best = -1;
    int32_t best_d2 = (int32_t)radius * radius;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (!slots[i].active || slots[i].held != want_held || taken[i]) {
            continue;
        }
        int32_t dx = t->x - slots[i].x;
        int32_t dy = t->y - slots[i].y;
        int32_t d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

// Matches this frame's touches to rings. A touch follows the ring it is
// already holding, picks up a dropped ring it lands on, or else drops a new
// ring. Returns true if a new player joined.
static bool track_touches(const touch_point_t *touches, int n)
{
    bool joined = false;
    bool taken[MAX_PLAYERS] = {false};

    for (int t = 0; t < n; t++) {
        int idx = nearest_slot(&touches[t], true, HELD_RADIUS, taken);
        if (idx < 0) {
            idx = nearest_slot(&touches[t], false, REGRAB_RADIUS, taken);
        }
        if (idx < 0) {
            for (int i = 0; i < MAX_PLAYERS; i++) {
                if (!slots[i].active) {
                    idx = i;
                    slots[i].active = true;
                    lv_obj_remove_flag(slots[i].ring, LV_OBJ_FLAG_HIDDEN);
                    joined = true;
                    break;
                }
            }
        }
        if (idx >= 0) {
            taken[idx] = true;
            slots[idx].held = true;
            slots[idx].lost = 0;
            slots[idx].x = touches[t].x;
            slots[idx].y = touches[t].y;
        }
    }

    // A finger that lifts leaves its ring where it was.
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (slots[i].held && !taken[i] && ++slots[i].lost > LOST_FRAMES) {
            slots[i].held = false;
        }
    }
    return joined;
}

static void reset_round(void)
{
    phase = WAITING;
    winner = -1;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        slots[i].active = false;
        slots[i].held = false;
        slots[i].lost = 0;
        style_ring(&slots[i], COLORS[i], false);
        lv_obj_add_flag(slots[i].ring, LV_OBJ_FLAG_HIDDEN);
    }
    show_hint("TAP TO JOIN", "EACH PLAYER DROPS A RING", LV_ALIGN_CENTER, 0);
    lv_obj_remove_flag(chrome, LV_OBJ_FLAG_HIDDEN);
}

static void pick_winner(uint32_t now)
{
    int candidates[MAX_PLAYERS];
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (slots[i].active) {
            candidates[n++] = i;
        }
    }
    winner = candidates[random_below(n)];
    phase = CHOSEN;
    chosen_ms = now;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (i != winner) {
            lv_obj_add_flag(slots[i].ring, LV_OBJ_FLAG_HIDDEN);
        }
    }
    style_ring(&slots[winner], COLORS[winner], true);
    place_ring(&slots[winner], WINNER_SIZE);

    // Put the hint at whichever edge is farther from the winner.
    show_hint("SELECTED", "TAP TO PLAY AGAIN", slots[winner].y > 240 ? LV_ALIGN_TOP_MID : LV_ALIGN_BOTTOM_MID,
              slots[winner].y > 240 ? 34 : -34);
    sound_play(SND_FANFARE);
    ESP_LOGI(TAG, "picked 1 of %d players", n);
}

static void chooser_timer(lv_timer_t *t)
{
    uint32_t now = lv_tick_get();
    touch_point_t touches[INPUT_MAX_TOUCHES];
    int n = input_get_touches(touches, INPUT_MAX_TOUCHES);
    bool touch_started = (n > 0 && prev_touch_count == 0);
    prev_touch_count = n;

    if (phase == CHOSEN) {
        if (touch_started && now - chosen_ms > REPLAY_GUARD_MS) {
            reset_round();
            ignore_until_lift = true; // this tap only clears the screen
        }
        return;
    }

    if (ignore_until_lift) {
        if (n == 0) {
            ignore_until_lift = false;
        }
        return;
    }

    if (track_touches(touches, n)) {
        last_join_ms = now;
        sound_play(SND_JOIN);
    }

    int count = 0;
    int first = 0;
    bool any_held = false;
    for (int i = MAX_PLAYERS - 1; i >= 0; i--) {
        if (slots[i].active) {
            count++;
            first = i;
        }
        any_held = any_held || slots[i].held;
    }

    if (count == 0) {
        return;
    }
    lv_obj_add_flag(chrome, LV_OBJ_FLAG_HIDDEN);

    uint32_t waited = now - last_join_ms;
    if (count == 1) {
        if (!any_held && waited > SOLO_TIMEOUT_MS) {
            reset_round();
            return;
        }
        // Keep the hint at whichever edge is farther from the lone ring.
        bool low = slots[first].y > 240;
        show_hint("STANDING BY", "WAITING FOR MORE PLAYERS", low ? LV_ALIGN_TOP_MID : LV_ALIGN_BOTTOM_MID,
                  low ? 34 : -34);
    } else {
        lv_obj_add_flag(hint_box, LV_OBJ_FLAG_HIDDEN);
        if (waited >= JOIN_WINDOW_MS) {
            pick_winner(now);
            return;
        }
    }

    // Rings pulse, faster as the pick gets closer.
    int size = RING_SIZE;
    if (count >= 2) {
        uint32_t period = 500 - (waited * 320) / JOIN_WINDOW_MS; // 500ms down to 180ms
        uint32_t pos = now % period;
        uint32_t tri = pos < period / 2 ? pos : period - pos; // 0..period/2
        size = RING_SIZE - 14 + (int)((tri * 56) / period);
    }
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (slots[i].active) {
            place_ring(&slots[i], size);
        }
    }
}

static void deleted_cb(lv_event_t *e)
{
    lv_timer_delete((lv_timer_t *)lv_event_get_user_data(e));
}

static void menu_cb(lv_event_t *e)
{
    sound_play(SND_CONFIRM);
    app_show(APP_HOME);
}

lv_obj_t *chooser_create(void)
{
    lv_obj_t *scr = ui_make_screen();

    // The whole screen is the play area, so the frame is cut down to two
    // corner elbows, and it disappears while a round is on.
    chrome = bl_box(scr, 0, 0, 480, 480);
    lv_obj_t *menu = bl_button(chrome, BL_ELBOW_TL, 6, 6, 190, 84, BL_AMBER, "MENU", &bl_antonio_20, false,
                               menu_cb, LV_EVENT_CLICKED, NULL);
    bl_shape_set_elbow(menu, 84, 16, 56, 14, 0);
    lv_obj_align(lv_obj_get_child(menu, 0), LV_ALIGN_BOTTOM_LEFT, 38, -4);
    bl_shape(chrome, BL_BLOCK, 200, 6, 20, 16, BL_TAN);
    lv_obj_t *title = bl_label(chrome, "CHOOSER", &bl_antonio_40, BL_ORCHID);
    lv_obj_set_pos(title, 230, 2);
    lv_obj_t *corner = bl_shape(chrome, BL_ELBOW_BR, 284, 400, 190, 74, BL_LILAC);
    bl_shape_set_elbow(corner, 30, 16, 48, 20, 0);
    bl_shape(chrome, BL_BLOCK, 224, 458, 56, 16, BL_TAN);

    hint_box = bl_box(scr, 0, 0, 440, 62);
    head_label = bl_label(hint_box, "", &bl_saira_28, BL_PEACH);
    lv_obj_align(head_label, LV_ALIGN_TOP_MID, 0, 0);
    sub_label = bl_label(hint_box, "", &bl_saira_16, BL_AMBER);
    lv_obj_align(sub_label, LV_ALIGN_BOTTOM_MID, 0, 0);

    for (int i = 0; i < MAX_PLAYERS; i++) {
        lv_obj_t *ring = bl_box(scr, 0, 0, RING_SIZE, RING_SIZE);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(ring, 12, 0);
        lv_obj_set_style_border_opa(ring, LV_OPA_COVER, 0);
        slots[i].ring = ring;
    }

    reset_round();
    last_join_ms = lv_tick_get();
    prev_touch_count = 0;
    // The tap that opened this app is still down; don't count it as a player.
    ignore_until_lift = true;

    lv_timer_t *timer = lv_timer_create(chooser_timer, 30, NULL);
    lv_obj_add_event_cb(scr, deleted_cb, LV_EVENT_DELETE, timer);
    return scr;
}
