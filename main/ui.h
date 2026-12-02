// Bridgeline look for the device: flat colour blocks on black, elbows,
// capsules, condensed capitals. Values come from the design system's default
// theme (tokens.json). Rules that matter here:
//   - only three shapes: square, full round, and the elbow
//   - every neighbouring block is separated by a 4 px black seam
//   - text is always upper case; labels sit bottom-right inside a block
//   - orange and gold are for title text, red is for alerts
//   - no gradients, shadows, transparency or animated transitions
#pragma once

#include <stdint.h>
#include "lvgl.h"

// Palette (default theme). Names are the design system's slot names.
#define BL_TAN        0x9AC6C4  // sea-glass teal
#define BL_AMBER      0x2E6E95  // steel blue
#define BL_LILAC      0x0F3A55  // deep navy
#define BL_PEACH      0x4FB3BF  // lagoon
#define BL_VIOLET     0x37A6D1  // blue
#define BL_SKY        0x66E0F0  // cyan highlight
#define BL_SUNFLOWER  0xFFC14D  // gold: title text, caution
#define BL_ORCHID     0xF7A541  // orange: title text
#define BL_RUST       0x1C3C55
#define BL_ICE        0xD2D5DF
#define BL_ROSE       0xFF6753
#define BL_RED        0xE7442A  // alert only
#define BL_BONE       0xF3F4F7  // selected fill
#define BL_ON_DARK    0x99CCFF  // text on navy and rust fills

#define BL_SEAM 4

// Antonio 500 (condensed): titles, labels, numerals.
LV_FONT_DECLARE(bl_antonio_16);
LV_FONT_DECLARE(bl_antonio_20);
LV_FONT_DECLARE(bl_antonio_28);
LV_FONT_DECLARE(bl_antonio_40);   // capitals, digits and punctuation only
LV_FONT_DECLARE(bl_antonio_72);   // capitals, digits and punctuation only
LV_FONT_DECLARE(bl_antonio_120);  // digits and + , - . / : only
// Saira 300 (wide, light): message headlines and small info lines.
LV_FONT_DECLARE(bl_saira_16);
LV_FONT_DECLARE(bl_saira_28);     // capitals, digits and punctuation only

typedef enum {
    BL_BLOCK,       // square
    BL_PILL,        // capsule
    BL_CAP_LEFT,    // rounded left end, square right
    BL_CAP_RIGHT,
    BL_CAP_TOP,
    BL_CAP_BOTTOM,
    BL_ELBOW_TL,    // corner sweep; the name says which corner is rounded
    BL_ELBOW_TR,
    BL_ELBOW_BL,
    BL_ELBOW_BR,
} bl_kind_t;

// A flat shape. Not clickable.
lv_obj_t *bl_shape(lv_obj_t *parent, bl_kind_t kind, int x, int y, int w, int h, uint32_t color);
// For elbows: arm is the width of the vertical leg, bar the thickness of the
// horizontal one. keyline is the inset of the thin black line, or 0 for none.
void bl_shape_set_elbow(lv_obj_t *shape, int arm, int bar, int outer_radius, int inner_radius, int keyline);
void bl_shape_set_color(lv_obj_t *shape, uint32_t color);
// Selected: bone fill with a red ring.
void bl_shape_set_selected(lv_obj_t *shape, bool selected);

// A shape with a label that responds to touch. The label sits bottom-right,
// or in the middle if centered. Pressing darkens it with no animation.
lv_obj_t *bl_button(lv_obj_t *parent, bl_kind_t kind, int x, int y, int w, int h, uint32_t color,
                    const char *text, const lv_font_t *font, bool centered,
                    lv_event_cb_t cb, lv_event_code_t code, void *user_data);
void bl_button_set_text(lv_obj_t *button, const char *text);

lv_obj_t *bl_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);
// An invisible, non-clickable box for laying things out.
lv_obj_t *bl_box(lv_obj_t *parent, int x, int y, int w, int h);

// Size of the content area ui_frame() returns.
#define UI_CONTENT_W 392
#define UI_CONTENT_H 388

// One block in the frame's left arm.
typedef struct {
    const char *label;
    uint32_t color;
    lv_event_cb_t cb;
    lv_event_code_t code;
    int16_t height;  // 0 for the standard height
} ui_side_t;

// Draws the standard frame on a screen: top-left elbow, header bar with the
// title cut in at the right, a left arm holding MENU (if menu) and up to four
// app blocks, and a bottom elbow and bar. Returns the content area. If
// side_out is given it receives the app blocks, for changing their labels.
lv_obj_t *ui_frame(lv_obj_t *scr, const char *title, const char *code, bool menu,
                   const ui_side_t *sides, int side_count, lv_obj_t **side_out);

lv_obj_t *ui_make_screen(void);  // black, non-scrolling screen
