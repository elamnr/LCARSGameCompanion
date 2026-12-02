#include <math.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_lcd_panel_io.h>

#include "input.h"
#include "qmi8658.h"

#define TAG "input"

// Touch chip (CST9217/CST9220) report layout, as used by Waveshare's driver:
// point 0 at bytes 0..4, finger count at byte 5, ACK at byte 6,
// point 1 at bytes 7..11, closing ACK at byte 12.
// Measured on this board: the chip never reports more than two fingers, even
// with more on the glass, so the report is a fixed two-point frame.
#define TOUCH_DATA_REG_HI   0xD0
#define TOUCH_DATA_REG_LO   0x00
#define TOUCH_ACK           0xAB
#define TOUCH_STATUS_DOWN   0x06
#define TOUCH_DATA_LEN      (INPUT_MAX_TOUCHES * 5 + 5)
#define TOUCH_MISS_LIMIT    3

#define SCREEN_W 480
#define SCREEN_H 480
#define HOME_BUTTON_GPIO GPIO_NUM_9

static esp_lcd_panel_io_handle_t touch_io = NULL;
static volatile bool touch_irq = false;
static touch_point_t touches[INPUT_MAX_TOUCHES];
static int touch_count = 0;
static int touch_misses = 0;
static int max_seen = 0;

static bool screen_off = false;
static bool swallow_touch = false;
static bool wake_request = false;

#define GRAVITY          9.81f
#define SHAKE_THRESHOLD  6.0f  // m/s^2 away from resting gravity counts as a jolt
#define SHAKE_JOLTS      3     // jolts needed before a shake counts
#define SHAKE_WINDOW_MS  400   // jolts must come at least this often

static qmi8658_dev_t imu;
static bool imu_ok = false;

static void IRAM_ATTR touch_isr(void *arg)
{
    touch_irq = true;
}

// Reads every finger from the chip. Returns false if the chip did not answer
// with a valid report (it stops answering shortly after the last finger lifts).
static bool touch_read_raw(touch_point_t *out, int *count)
{
    uint8_t reg_lo = TOUCH_DATA_REG_LO;
    uint8_t data[TOUCH_DATA_LEN] = {0};

    if (esp_lcd_panel_io_tx_param(touch_io, TOUCH_DATA_REG_HI, &reg_lo, 1) != ESP_OK) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(2));
    if (esp_lcd_panel_io_rx_param(touch_io, -1, data, sizeof(data)) != ESP_OK) {
        return false;
    }
    if (data[6] != TOUCH_ACK) {
        return false;
    }

    int reported = data[5] & 0x7F;
    if (reported > INPUT_MAX_TOUCHES) {
        reported = INPUT_MAX_TOUCHES;
    }
    int n = 0;
    for (int i = 0; i < reported; i++) {
        const uint8_t *p = &data[i * 5 + (i ? 2 : 0)];
        if ((p[0] & 0x0F) != TOUCH_STATUS_DOWN) {
            continue;
        }
        int raw_x = (p[1] << 4) | (p[3] >> 4);
        int raw_y = (p[2] << 4) | (p[3] & 0x0F);
        // Panel is mounted rotated: mirror Y, then swap the axes.
        int x = SCREEN_W - raw_y;
        int y = raw_x;
        if (x < 0) x = 0;
        if (x > SCREEN_W - 1) x = SCREEN_W - 1;
        if (y < 0) y = 0;
        if (y > SCREEN_H - 1) y = SCREEN_H - 1;
        out[n].x = (int16_t)x;
        out[n].y = (int16_t)y;
        n++;
    }
    *count = n;
    return true;
}

static void indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    // Only talk to the chip when it signalled new data or fingers are still down.
    if (touch_irq || touch_count > 0) {
        touch_irq = false;
        touch_point_t fresh[INPUT_MAX_TOUCHES];
        int n = 0;
        if (touch_read_raw(fresh, &n)) {
            memcpy(touches, fresh, sizeof(touch_point_t) * n);
            touch_count = n;
            touch_misses = 0;
            if (n > max_seen) {
                max_seen = n;
                ESP_LOGI(TAG, "touch chip reported %d fingers at once", n);
            }
        } else if (++touch_misses >= TOUCH_MISS_LIMIT) {
            touch_count = 0;
        }
    }

    // A touch on a dark screen wakes it but must not press whatever is there.
    if (screen_off && touch_count > 0) {
        wake_request = true;
        swallow_touch = true;
    }
    if (swallow_touch && touch_count == 0) {
        swallow_touch = false;
    }

    if (touch_count > 0 && !swallow_touch) {
        data->point.x = touches[0].x;
        data->point.y = touches[0].y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

void input_init(DisplayPort &display, I2cMasterBus &bus)
{
    touch_io = display.Get_TouchIoHandle();
    gpio_num_t int_pin = (gpio_num_t)display.Get_TouchIntPin();

    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "gpio isr service failed: %d", err);
    }
    gpio_set_intr_type(int_pin, GPIO_INTR_NEGEDGE);
    gpio_isr_handler_add(int_pin, touch_isr, NULL);
    gpio_intr_enable(int_pin);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, indev_read_cb);

    gpio_config_t btn = {};
    btn.pin_bit_mask = BIT64(HOME_BUTTON_GPIO);
    btn.mode = GPIO_MODE_INPUT;
    btn.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&btn);

    if (qmi8658_init(&imu, bus.Get_I2cBusHandle(), QMI8658_ADDRESS_HIGH) == ESP_OK) {
        qmi8658_set_accel_range(&imu, QMI8658_ACCEL_RANGE_8G);
        qmi8658_set_accel_odr(&imu, QMI8658_ACCEL_ODR_125HZ);
        qmi8658_set_accel_unit_mps2(&imu, true);
        imu_ok = true;
        ESP_LOGI(TAG, "motion sensor ready");
    } else {
        ESP_LOGE(TAG, "motion sensor not found; shake-to-roll disabled");
    }
}

int input_get_touches(touch_point_t *out, int max)
{
    if (swallow_touch) {
        return 0;
    }
    int n = touch_count < max ? touch_count : max;
    memcpy(out, touches, sizeof(touch_point_t) * n);
    return n;
}

int input_max_touches_seen(void)
{
    return max_seen;
}

bool input_read_accel(float *x, float *y, float *z)
{
    if (!imu_ok) {
        return false;
    }
    return qmi8658_read_accel(&imu, x, y, z) == ESP_OK;
}

bool input_home_button_pressed(void)
{
    return gpio_get_level(HOME_BUTTON_GPIO) == 0;
}

bool input_shake_poll(shake_t *s)
{
    float x, y, z;
    if (!input_read_accel(&x, &y, &z)) {
        return false;
    }
    float jolt = fabsf(sqrtf(x * x + y * y + z * z) - GRAVITY);
    if (jolt <= SHAKE_THRESHOLD) {
        return false;
    }
    uint32_t now = lv_tick_get();
    if (now - s->last_jolt_ms > SHAKE_WINDOW_MS) {
        s->jolts = 0;
    }
    s->jolts++;
    s->last_jolt_ms = now;
    return s->jolts >= SHAKE_JOLTS;
}

void input_set_screen_off(bool off)
{
    screen_off = off;
}

bool input_take_wake_request(void)
{
    bool requested = wake_request;
    wake_request = false;
    return requested;
}
