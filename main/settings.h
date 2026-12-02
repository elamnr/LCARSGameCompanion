// Everything that should survive a power cycle. Apps read and write the
// global `settings` directly; settings_save() writes it to flash only when
// something changed. It is called when switching apps and when the screen dims.
#pragma once

#include <stdint.h>

#define SCORE_PLAYERS_MAX 4

typedef struct {
    uint8_t version;
    uint8_t muted;
    uint8_t dice_side_idx;
    uint8_t dice_count;
    uint8_t timer_duration_idx;
    uint8_t score_players;
    int16_t score_start;
    int16_t scores[SCORE_PLAYERS_MAX];
    // Added in version 2.
    uint8_t volume_level;      // 1..LEVEL_MAX
    uint8_t brightness_level;  // 1..LEVEL_MAX
    uint8_t screen_off_idx;    // index into SCREEN_OFF_MS
    uint8_t reserved;
} settings_t;

#define LEVEL_MAX 5
#define SCREEN_OFF_COUNT 6
extern const uint32_t SCREEN_OFF_MS[SCREEN_OFF_COUNT];     // 0 means never
extern const char *const SCREEN_OFF_NAMES[SCREEN_OFF_COUNT];

static inline int settings_volume_pct(void);
static inline int settings_brightness_pct(void);
// Puts sound, brightness and screen timeout back to how the device ships.
void settings_default_device(void);

extern settings_t settings;

void settings_load(void);
void settings_save(void);

static inline int settings_volume_pct(void)     { return 40 + (settings.volume_level - 1) * 15; }  // 40..100
static inline int settings_brightness_pct(void) { return settings.brightness_level * 20; }          // 20..100
