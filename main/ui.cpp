// Bridgeline shapes and the standard screen frame. See ui.h.

#include "ui.h"
#include "apps.h"
#include "sound.h"

typedef struct {
    uint32_t color;
    uint8_t kind;
    bool selected;
    bool centered;
    int16_t arm, bar, outer_r, inner_r, keyline;
} shape_t;

static shape_t *shape_of(lv_obj_t *obj)
{
    return (shape_t *)lv_obj_get_user_data(obj);
}

static uint32_t on_color(uint32_t fill)
{
    return (fill == BL_LILAC || fill == BL_RUST) ? BL_ON_DARK : 0x000000;
}

static bool intersect(lv_area_t *out, const lv_area_t *a, const lv_area_t *b)
{
    out->x1 = LV_MAX(a->x1, b->x1);
    out->y1 = LV_MAX(a->y1, b->y1);
    out->x2 = LV_MIN(a->x2, b->x2);
    out->y2 = LV_MIN(a->y2, b->y2);
    return out->x1 <= out->x2 && out->y1 <= out->y2;
}

// Fills `area` with a rounded rectangle, but only the part inside `clip` is
// drawn. Drawing a larger rounded rectangle through a smaller window is how
// one-sided caps and elbows get a curve on some corners only.
static void fill_clipped(lv_layer_t *layer, const lv_area_t *clip, const lv_area_t *area, int radius, lv_color_t color)
{
    lv_area_t saved = layer->_clip_area;
    lv_area_t window;
    if (!intersect(&window, &saved, clip)) {
        return;
    }
    layer->_clip_area = window;
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = radius;
    lv_draw_rect(layer, &dsc, area);
    layer->_clip_area = saved;
}

static void draw_simple(lv_layer_t *layer, const lv_area_t *bounds, int kind, int inset, lv_color_t color)
{
    lv_area_t a = *bounds;
    a.x1 += inset;
    a.y1 += inset;
    a.x2 -= inset;
    a.y2 -= inset;
    int w = a.x2 - a.x1 + 1;
    int h = a.y2 - a.y1 + 1;
    if (w <= 0 || h <= 0) {
        return;
    }
    lv_area_t full = a;
    int r = 0;
    switch (kind) {
    case BL_PILL:       r = LV_MIN(w, h) / 2; break;
    case BL_CAP_LEFT:   r = LV_MIN(h / 2, w); full.x2 += r + 2; break;
    case BL_CAP_RIGHT:  r = LV_MIN(h / 2, w); full.x1 -= r + 2; break;
    case BL_CAP_TOP:    r = LV_MIN(w / 2, h); full.y2 += r + 2; break;
    case BL_CAP_BOTTOM: r = LV_MIN(w / 2, h); full.y1 -= r + 2; break;
    default: break;
    }
    fill_clipped(layer, &a, &full, r, color);
}

static void draw_elbow(lv_layer_t *layer, const lv_area_t *a, const shape_t *s, lv_color_t color)
{
    bool right = s->kind == BL_ELBOW_TR || s->kind == BL_ELBOW_BR;
    bool bottom = s->kind == BL_ELBOW_BL || s->kind == BL_ELBOW_BR;
    int R = s->outer_r, r = s->inner_r, o = s->keyline;

    // Outer sweep: a rounded rectangle that overhangs the two straight sides.
    lv_area_t outer = *a;
    if (right)  outer.x1 -= R + 2; else outer.x2 += R + 2;
    if (bottom) outer.y1 -= R + 2; else outer.y2 += R + 2;
    fill_clipped(layer, a, &outer, R, color);

    // Keyline: a thin black line set inside the shape, following the curve.
    if (o > 0) {
        lv_area_t saved = layer->_clip_area;
        lv_area_t window;
        if (intersect(&window, &saved, a)) {
            lv_area_t line = outer;
            if (right)  line.x2 -= o; else line.x1 += o;
            if (bottom) line.y2 -= o; else line.y1 += o;
            layer->_clip_area = window;
            lv_draw_rect_dsc_t dsc;
            lv_draw_rect_dsc_init(&dsc);
            dsc.bg_opa = LV_OPA_TRANSP;
            dsc.border_color = lv_color_black();
            dsc.border_opa = LV_OPA_COVER;
            dsc.border_width = 2;
            dsc.radius = LV_MAX(R - o, 0);
            lv_draw_rect(layer, &dsc, &line);
            layer->_clip_area = saved;
        }
    }

    // Inner cut: black, with its own smaller radius, leaving the arm and bar.
    lv_area_t cut = *a;
    if (right)  { cut.x2 -= s->arm; cut.x1 -= r + 2; } else { cut.x1 += s->arm; cut.x2 += r + 2; }
    if (bottom) { cut.y2 -= s->bar; cut.y1 -= r + 2; } else { cut.y1 += s->bar; cut.y2 += r + 2; }
    fill_clipped(layer, a, &cut, r, lv_color_black());
}

static void shape_event(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_current_target_obj(e);
    shape_t *s = shape_of(obj);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_DRAW_MAIN: {
        lv_layer_t *layer = lv_event_get_layer(e);
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        lv_color_t color = lv_color_hex(s->selected ? BL_BONE : s->color);
        if (lv_obj_has_state(obj, LV_STATE_PRESSED)) {
            color = lv_color_darken(color, LV_OPA_20); // press = brightness 0.8
        }
        if (s->kind >= BL_ELBOW_TL) {
            draw_elbow(layer, &a, s, color);
        } else if (s->selected) {
            draw_simple(layer, &a, s->kind, 2, lv_color_hex(BL_RED));
            draw_simple(layer, &a, s->kind, 4, color);
        } else {
            draw_simple(layer, &a, s->kind, 0, color);
        }
        break;
    }
    case LV_EVENT_PRESSED:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        lv_obj_invalidate(obj); // states snap: redraw at once
        break;
    case LV_EVENT_DELETE:
        lv_free(s);
        break;
    default:
        break;
    }
}

lv_obj_t *bl_shape(lv_obj_t *parent, bl_kind_t kind, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);

    shape_t *s = (shape_t *)lv_malloc(sizeof(shape_t));
    lv_memzero(s, sizeof(shape_t));
    s->color = color;
    s->kind = (uint8_t)kind;
    s->arm = (int16_t)(w / 2);
    s->bar = (int16_t)(h / 2);
    s->outer_r = (int16_t)LV_MIN(w / 2, h / 2);
    s->inner_r = (int16_t)(h / 4);
    lv_obj_set_user_data(obj, s);
    lv_obj_add_event_cb(obj, shape_event, LV_EVENT_ALL, NULL);
    return obj;
}

void bl_shape_set_elbow(lv_obj_t *shape, int arm, int bar, int outer_radius, int inner_radius, int keyline)
{
    shape_t *s = shape_of(shape);
    s->arm = (int16_t)arm;
    s->bar = (int16_t)bar;
    s->outer_r = (int16_t)outer_radius;
    s->inner_r = (int16_t)inner_radius;
    s->keyline = (int16_t)keyline;
    lv_obj_invalidate(shape);
}

static void recolor_label(lv_obj_t *shape)
{
    shape_t *s = shape_of(shape);
    lv_obj_t *label = lv_obj_get_child(shape, 0);
    if (label) {
        lv_obj_set_style_text_color(label, lv_color_hex(s->selected ? 0x000000 : on_color(s->color)), 0);
    }
}

void bl_shape_set_color(lv_obj_t *shape, uint32_t color)
{
    shape_of(shape)->color = color;
    recolor_label(shape);
    lv_obj_invalidate(shape);
}

void bl_shape_set_selected(lv_obj_t *shape, bool selected)
{
    shape_t *s = shape_of(shape);
    if (s->selected == selected) {
        return;
    }
    s->selected = selected;
    recolor_label(shape);
    lv_obj_invalidate(shape);
}

lv_obj_t *bl_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

lv_obj_t *bl_box(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, w, h);
    return box;
}

// Every button makes the short tap sound. It is registered before the
// button's own action, so an action with its own sound replaces it.
static void tap_sound_cb(lv_event_t *e)
{
    sound_play(SND_JOIN);
}

static void place_button_label(lv_obj_t *button)
{
    shape_t *s = shape_of(button);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (s->centered) {
        lv_obj_center(label);
        return;
    }
    int w = lv_obj_get_width(button);
    int h = lv_obj_get_height(button);
    int pad = 10;
    if (s->kind == BL_PILL || s->kind == BL_CAP_RIGHT) {
        pad = (LV_MIN(h / 2, w) * 7) / 10;
    }
    lv_obj_align(label, LV_ALIGN_BOTTOM_RIGHT, -pad, -(h / 16));
}

lv_obj_t *bl_button(lv_obj_t *parent, bl_kind_t kind, int x, int y, int w, int h, uint32_t color,
                    const char *text, const lv_font_t *font, bool centered,
                    lv_event_cb_t cb, lv_event_code_t code, void *user_data)
{
    lv_obj_t *button = bl_shape(parent, kind, x, y, w, h, color);
    shape_of(button)->centered = centered;
    bl_label(button, text, font, on_color(color));
    lv_obj_update_layout(button);
    place_button_label(button);
    if (cb) {
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, tap_sound_cb, code, NULL);
        lv_obj_add_event_cb(button, cb, code, user_data);
    }
    return button;
}

void bl_button_set_text(lv_obj_t *button, const char *text)
{
    lv_label_set_text(lv_obj_get_child(button, 0), text);
}

lv_obj_t *ui_make_screen(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(scr, lv_color_hex(BL_TAN), 0);
    lv_obj_set_style_text_font(scr, &bl_antonio_20, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

static void menu_cb(lv_event_t *e)
{
    sound_play(SND_CONFIRM);
    app_show(APP_HOME);
}

// Frame geometry on the 480 x 480 screen.
#define EDGE      6     // kept clear of the glass edge
#define ARM       64    // left arm width
#define HEAD      40    // header bar thickness
#define FOOT      16    // bottom bar thickness
#define SIDE_H    54    // height of each block in the arm
#define CONTENT_X (EDGE + ARM + 12)
#define CONTENT_Y (EDGE + HEAD + 12)

lv_obj_t *ui_frame(lv_obj_t *scr, const char *title, const char *code, bool menu,
                   const ui_side_t *sides, int side_count, lv_obj_t **side_out)
{
    // Top-left elbow, with a code in the arm like a console panel number.
    lv_obj_t *top = bl_shape(scr, BL_ELBOW_TL, EDGE, EDGE, 150, 92, BL_AMBER);
    bl_shape_set_elbow(top, ARM, HEAD, 56, 24, 12);
    lv_obj_t *code_label = bl_label(top, code, &bl_antonio_16, 0x000000);
    lv_obj_set_width(code_label, ARM - 20);
    lv_obj_set_style_text_align(code_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(code_label, 14, 92 - 22);

    // Header: short block, bar, then the title cut into the black, then a cap.
    lv_obj_t *title_label = bl_label(scr, title, &bl_antonio_40, BL_ORCHID);
    lv_obj_update_layout(title_label);
    int title_w = lv_obj_get_width(title_label);
    int title_x = 442 - title_w;
    lv_obj_set_pos(title_label, title_x, EDGE - 1);
    bl_shape(scr, BL_BLOCK, 160, EDGE, 20, HEAD, BL_TAN);
    if (title_x - 8 - 184 >= 8) {
        bl_shape(scr, BL_BLOCK, 184, EDGE, title_x - 8 - 184, HEAD, BL_AMBER);
    }
    bl_shape(scr, BL_CAP_RIGHT, 450, EDGE, 24, HEAD, BL_LILAC);

    // Left arm: MENU, the app's own blocks, then a filler down to the elbow.
    int y = EDGE + 92 + BL_SEAM;
    int arm_end = 480 - EDGE - 74 - BL_SEAM;
    if (menu) {
        bl_button(scr, BL_BLOCK, EDGE, y, ARM, SIDE_H, BL_TAN, "MENU", &bl_antonio_20, false,
                  menu_cb, LV_EVENT_CLICKED, NULL);
        y += SIDE_H + BL_SEAM;
    }
    for (int i = 0; i < side_count; i++) {
        int h = sides[i].height ? sides[i].height : SIDE_H;
        lv_obj_t *block = bl_button(scr, BL_BLOCK, EDGE, y, ARM, h, sides[i].color, sides[i].label,
                                    &bl_antonio_16, false, sides[i].cb, sides[i].code, NULL);
        if (side_out) {
            side_out[i] = block;
        }
        y += h + BL_SEAM;
    }
    if (arm_end - y >= 12) {
        bl_shape(scr, BL_BLOCK, EDGE, y, ARM, arm_end - y, BL_LILAC);
    }

    // Bottom elbow and a thin bar in three pieces.
    lv_obj_t *bottom = bl_shape(scr, BL_ELBOW_BL, EDGE, 480 - EDGE - 74, 150, 74, BL_TAN);
    bl_shape_set_elbow(bottom, ARM, FOOT, 48, 14, 0);
    int foot_y = 480 - EDGE - FOOT;
    bl_shape(scr, BL_BLOCK, 160, foot_y, 56, FOOT, BL_PEACH);
    bl_shape(scr, BL_BLOCK, 220, foot_y, 196, FOOT, BL_AMBER);
    bl_shape(scr, BL_CAP_RIGHT, 420, foot_y, 54, FOOT, BL_LILAC);

    return bl_box(scr, CONTENT_X, CONTENT_Y, UI_CONTENT_W, UI_CONTENT_H);
}
