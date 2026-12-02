#include <math.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <esp_log.h>
#include <esp_random.h>

#include "codec_board.h"
#include "codec_init.h"
#include "sound.h"
#include "settings.h"

#define TAG "sound"

#define SAMPLE_RATE   16000
#define CHUNK_FRAMES  256
#define AMPLITUDE     11000   // peak sample value, out of 32767
#define NOISE         (-1)    // "frequency" meaning white noise
#define SINE_STEPS    256

typedef struct {
    int16_t freq_hz; // 0 = silence, NOISE = white noise
    int16_t ms;
} note_t;

typedef struct {
    const note_t *notes;
    int count;
} sound_t;

static const note_t RATTLE[]  = {{NOISE, 18}};
static const note_t DONE[]    = {{660, 60}, {880, 90}};
static const note_t JOIN[]    = {{740, 55}};
static const note_t FANFARE[] = {{523, 90}, {659, 90}, {784, 90}, {1047, 220}};
static const note_t TICK[]    = {{1000, 35}};
static const note_t CONFIRM[] = {{880, 50}, {660, 80}};
static const note_t ALARM[]   = {{880, 160}, {0, 90}, {880, 160}, {0, 90}, {880, 160}, {0, 90}, {1175, 380}};

#define SOUND(a) {a, (int)(sizeof(a) / sizeof(a[0]))}
static const sound_t SOUNDS[SND_COUNT] = {
    SOUND(RATTLE), SOUND(DONE), SOUND(JOIN), SOUND(FANFARE), SOUND(TICK), SOUND(ALARM), SOUND(CONFIRM),
};

// Recorded clips, embedded by main/CMakeLists.txt. To change a sound, replace
// its .pcm file (raw 16 kHz, mono, 16-bit) and rebuild.
#define CLIP(name) \
    extern const uint8_t name##_start[] asm("_binary_" #name "_pcm_start"); \
    extern const uint8_t name##_end[] asm("_binary_" #name "_pcm_end");
CLIP(rattle) CLIP(done) CLIP(join) CLIP(fanfare) CLIP(tick) CLIP(alarm) CLIP(confirm)

typedef struct {
    const uint8_t *start;
    const uint8_t *end;
} clip_t;

static const clip_t CLIPS[SND_COUNT] = {
    {rattle_start, rattle_end}, {done_start, done_end}, {join_start, join_end}, {fanfare_start, fanfare_end},
    {tick_start, tick_end}, {alarm_start, alarm_end}, {confirm_start, confirm_end},
};

// Which sound is playing now, or -1. Lets a repeating rattle carry on instead
// of restarting from the top on every dice frame.
static volatile int playing = -1;

static esp_codec_dev_handle_t speaker = NULL;
static QueueHandle_t queue = NULL;
static int16_t sine[SINE_STEPS];

// Plays one note. Returns false if a newer sound arrived and this one should stop.
static bool play_note(const note_t *note)
{
    static int16_t buf[CHUNK_FRAMES * 2]; // stereo
    int total = (SAMPLE_RATE * note->ms) / 1000;
    int fade = SAMPLE_RATE / 200; // 5 ms fade in and out to avoid clicks
    if (fade * 2 > total) {
        fade = total / 2;
    }
    uint32_t phase = 0;
    uint32_t step = note->freq_hz > 0 ? (uint32_t)(((uint64_t)note->freq_hz << 32) / SAMPLE_RATE) : 0;

    for (int done = 0; done < total;) {
        int n = total - done < CHUNK_FRAMES ? total - done : CHUNK_FRAMES;
        for (int i = 0; i < n; i++) {
            int32_t v = 0;
            if (note->freq_hz == NOISE) {
                v = (int32_t)(esp_random() & 0xFFFF) - 32768;
            } else if (note->freq_hz > 0) {
                v = sine[phase >> 24];
                phase += step;
            }
            int pos = done + i;
            int gain = AMPLITUDE;
            if (pos < fade) {
                gain = (AMPLITUDE * pos) / fade;
            } else if (pos >= total - fade) {
                gain = (AMPLITUDE * (total - pos)) / fade;
            }
            int16_t s = (int16_t)((v * gain) >> 15);
            buf[i * 2] = s;
            buf[i * 2 + 1] = s;
        }
        esp_codec_dev_write(speaker, buf, n * 2 * sizeof(int16_t));
        done += n;
        if (uxQueueMessagesWaiting(queue) > 0) {
            return false;
        }
    }
    return true;
}

// Plays a recorded clip. If a newer sound arrives it fades out over a few
// milliseconds, so the cut does not click, and returns.
static void play_clip(const clip_t *clip)
{
    static int16_t buf[CHUNK_FRAMES * 2]; // stereo
    const int16_t *samples = (const int16_t *)clip->start;
    int total = (int)((clip->end - clip->start) / 2);

    for (int done = 0; done < total;) {
        bool cut = uxQueueMessagesWaiting(queue) > 0;
        int n = total - done < CHUNK_FRAMES ? total - done : CHUNK_FRAMES;
        if (cut && n > 96) {
            n = 96; // 6 ms fade
        }
        for (int i = 0; i < n; i++) {
            int32_t v = samples[done + i];
            if (cut) {
                v = (v * (n - i)) / n;
            }
            buf[i * 2] = (int16_t)v;
            buf[i * 2 + 1] = (int16_t)v;
        }
        esp_codec_dev_write(speaker, buf, n * 2 * sizeof(int16_t));
        done += n;
        if (cut) {
            return;
        }
    }
}

static void sound_task(void *arg)
{
    sound_id_t id;
    while (true) {
        if (xQueueReceive(queue, &id, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        playing = id;
        if (CLIPS[id].end - CLIPS[id].start >= 64) {
            play_clip(&CLIPS[id]);
        } else {
            const sound_t *s = &SOUNDS[id];
            for (int i = 0; i < s->count; i++) {
                if (!play_note(&s->notes[i])) {
                    break;
                }
            }
        }
        if (uxQueueMessagesWaiting(queue) == 0) {
            playing = -1;
        }
    }
}

void sound_init(void)
{
    for (int i = 0; i < SINE_STEPS; i++) {
        sine[i] = (int16_t)(32767.0f * sinf((2.0f * (float)M_PI * i) / SINE_STEPS));
    }

    set_codec_board_type("C6_AMOLED_2_16");
    codec_init_cfg_t cfg = {};
    cfg.in_mode = CODEC_I2S_MODE_TDM;
    cfg.out_mode = CODEC_I2S_MODE_TDM;
    cfg.in_use_tdm = false;
    cfg.reuse_dev = false;
    if (init_codec(&cfg) != 0) {
        ESP_LOGE(TAG, "audio codec failed to start; sound disabled");
        return;
    }
    esp_codec_dev_handle_t out = get_playback_handle();
    esp_codec_dev_sample_info_t fs = {};
    fs.sample_rate = SAMPLE_RATE;
    fs.channel = 2;
    fs.bits_per_sample = 16;
    if (out == NULL || esp_codec_dev_open(out, &fs) != ESP_CODEC_DEV_OK) {
        ESP_LOGE(TAG, "speaker failed to open; sound disabled");
        return;
    }
    esp_codec_dev_set_out_vol(out, settings_volume_pct());

    queue = xQueueCreate(4, sizeof(sound_id_t));
    speaker = out;
    xTaskCreate(sound_task, "sound", 4096, NULL, 4, NULL);
    ESP_LOGI(TAG, "speaker ready");
}

void sound_apply_volume(void)
{
    if (speaker) {
        esp_codec_dev_set_out_vol(speaker, settings_volume_pct());
    }
}

void sound_play(sound_id_t id)
{
    if (speaker == NULL || settings.muted || id >= SND_COUNT) {
        return;
    }
    // The same sound asked for twice by one touch plays once.
    static int last_id = -1;
    static TickType_t last_tick = 0;
    TickType_t now = xTaskGetTickCount();
    if ((int)id == last_id && now - last_tick < pdMS_TO_TICKS(30)) {
        return;
    }
    last_id = id;
    last_tick = now;
    if (id == SND_RATTLE && playing == SND_RATTLE) {
        return; // already rattling; let the clip run on
    }
    xQueueSend(queue, &id, 0); // dropped if the queue is full
}
