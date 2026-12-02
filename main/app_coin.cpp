// Coin flip: tap the coin or shake the device. Keeps a running tally until
// the device is powered off.

#include <esp_log.h>

#include "apps.h"
#include "input.h"
#include "sound.h"

#define TAG "coin"

#define COIN_SIZE     230
#define FLIP_MS       900
#define HALF_TURNS    6     // times the coin goes edge-on during a flip
#define HEADS_COLOR   BL_TAN
#define TAILS_COLOR   BL_VIOLET

static lv_obj_t *coin;
static lv_obj_t *face_label;
static lv_obj_t *heads_pill;
static lv_obj_t *total_pill;
static lv_obj_t *tails_pill;

static bool heads = true;   // face currently showing
static bool result;
static bool flipping;
static uint32_t flip_start_ms;
static int heads_total;
static int tails_total;
static shake_t shake;

static void show_face(bool is_heads)
{
    lv_obj_set_style_bg_color(coin, lv_color_hex(is_heads ? HEADS_COLOR : TAILS_COLOR), 0);
    lv_label_set_text(face_label, is_heads ? "HEADS" : "TAILS");
}

static void show_tally(void)
{
    char text[20];
    lv_snprintf(text, sizeof(text), "HEADS %02d", heads_total);
    bl_button_set_text(heads_pill, text);
    lv_snprintf(text, sizeof(text), "%03d", heads_total + tails_total);
    bl_button_set_text(total_pill, text);
    lv_snprintf(text, sizeof(text), "TAILS %02d", tails_total);
    bl_button_set_text(tails_pill, text);
}

static void start_flip(void)
{
    if (flipping) {
        return;
    }
    result = random_below(2) == 0;
    flipping = true;
    flip_start_ms = lv_tick_get();
    sound_play(SND_JOIN);
}

static void coin_timer(lv_timer_t *t)
{
    if (input_shake_poll(&shake)) {
        lv_display_trigger_activity(NULL);
        shake.jolts = 0;
        start_flip();
    }
    if (!flipping) {
        return;
    }

    uint32_t elapsed = lv_tick_get() - flip_start_ms;
    if (elapsed >= FLIP_MS) {
        flipping = false;
        heads = result;
        show_face(heads);
        lv_obj_set_width(coin, COIN_SIZE);
        if (heads) {
            heads_total++;
        } else {
            tails_total++;
        }
        show_tally();
        sound_play(SND_DONE);
        ESP_LOGI(TAG, "%s", heads ? "heads" : "tails");
        return;
    }

    // The coin narrows to edge-on and widens again HALF_TURNS times. The face
    // swaps each time it is edge-on, and the last swap shows the real result.
    uint32_t pos = (elapsed * HALF_TURNS * 1000) / FLIP_MS; // thousandths of a half turn
    uint32_t frac = pos % 1000;
    uint32_t swaps = (pos + 500) / 1000;
    int width = (int)((COIN_SIZE * (frac < 500 ? 500 - frac : frac - 500)) / 500);
    if (width < 6) {
        width = 6;
    }
    bool face = swaps >= HALF_TURNS ? result : ((swaps % 2) ? !heads : heads);
    show_face(face);
    lv_obj_set_width(coin, width);
}

static void tap_cb(lv_event_t *e)
{
    start_flip();
}

// Clears the tally and puts the coin back heads up.
static void default_cb(lv_event_t *e)
{
    sound_play(SND_CONFIRM);
    flipping = false;
    heads = true;
    heads_total = 0;
    tails_total = 0;
    lv_obj_set_width(coin, COIN_SIZE);
    show_face(heads);
    show_tally();
}

static void deleted_cb(lv_event_t *e)
{
    lv_timer_delete((lv_timer_t *)lv_event_get_user_data(e));
}

lv_obj_t *coin_create(void)
{
    flipping = false;
    shake.jolts = 0;

    lv_obj_t *scr = ui_make_screen();
    static const ui_side_t SIDES[] = {{"DEFAULT", BL_RUST, default_cb, LV_EVENT_CLICKED}};
    lv_obj_t *content = ui_frame(scr, "COIN", "50-50", true, SIDES, 1, NULL);

    // Tap target stays full size while the coin itself squashes during a flip.
    lv_obj_t *target = bl_box(content, (UI_CONTENT_W - COIN_SIZE - 40) / 2, 0, COIN_SIZE + 40, COIN_SIZE + 40);
    lv_obj_add_flag(target, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(target, tap_cb, LV_EVENT_CLICKED, NULL);

    coin = bl_box(target, 0, 0, COIN_SIZE, COIN_SIZE);
    lv_obj_center(coin);
    lv_obj_set_style_radius(coin, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(coin, LV_OPA_COVER, 0);

    face_label = bl_label(coin, "", &bl_antonio_40, 0x000000);
    lv_obj_center(face_label);

    // Tally as a pill readout: heads, flips so far, tails.
    int y = 286;
    heads_pill = bl_button(content, BL_CAP_LEFT, 0, y, 152, 40, BL_TAN, "", &bl_antonio_20, false,
                           NULL, LV_EVENT_CLICKED, NULL);
    total_pill = bl_button(content, BL_BLOCK, 156, y, 80, 40, BL_LILAC, "", &bl_antonio_20, false,
                           NULL, LV_EVENT_CLICKED, NULL);
    tails_pill = bl_button(content, BL_CAP_RIGHT, 240, y, 152, 40, BL_VIOLET, "", &bl_antonio_20, false,
                           NULL, LV_EVENT_CLICKED, NULL);

    lv_obj_t *hint = bl_label(content, "TAP THE COIN \xE2\x80\xA2 OR SHAKE", &bl_saira_16, BL_AMBER);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -16);

    show_face(heads);
    show_tally();
    lv_timer_t *timer = lv_timer_create(coin_timer, 20, NULL);
    lv_obj_add_event_cb(scr, deleted_cb, LV_EVENT_DELETE, timer);
    return scr;
}
