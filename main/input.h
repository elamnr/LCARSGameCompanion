// Input layer: multi-finger touch, the motion sensor, and the BOOT button.
#pragma once

#include "lvgl.h"
#include "display_bsp.h"

// The touch chip on this board tracks at most two fingers at once.
#define INPUT_MAX_TOUCHES 2

typedef struct {
    int16_t x;
    int16_t y;
} touch_point_t;

// Call once with the LVGL lock held, after Lvgl_PortInit().
void input_init(DisplayPort &display, I2cMasterBus &bus);

// Fingers currently on the screen, in screen coordinates. Returns the count.
// Only call from LVGL context (event callbacks and lv_timers).
int input_get_touches(touch_point_t *out, int max);

// Highest number of simultaneous fingers the touch chip has reported so far.
int input_max_touches_seen(void);

// Acceleration in m/s^2. Returns false if the sensor is missing or the read failed.
bool input_read_accel(float *x, float *y, float *z);

// Shake detection. Keep one shake_t per app and call input_shake_poll()
// about every 20 ms; it returns true on each sample where the device is
// being shaken (several hard jolts in quick succession).
typedef struct {
    int jolts;
    uint32_t last_jolt_ms;
} shake_t;
bool input_shake_poll(shake_t *s);

// True while the BOOT button is held down.
bool input_home_button_pressed(void);

// While the screen is off, touches are not passed to the UI. The first touch
// only asks for a wake-up, and is ignored until that finger lifts.
void input_set_screen_off(bool off);
bool input_take_wake_request(void);
