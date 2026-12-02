// Sound effects through the on-board speaker. Each sound is a recorded clip
// from main/sounds (16 kHz mono, built into the firmware); a sound with no
// clip falls back to a short synthesized tone.
#pragma once

typedef enum {
    SND_RATTLE,   // one short dice rattle
    SND_DONE,     // result is in
    SND_JOIN,     // a player joined the chooser; also the tap sound for every button
    SND_FANFARE,  // a winner was picked
    SND_TICK,     // countdown tick
    SND_ALARM,    // time's up
    SND_CONFIRM,  // back to the menu, a DEFAULT block, a settings change
    SND_COUNT,
} sound_id_t;

void sound_init(void);

// Applies the volume level from settings to the speaker.
void sound_apply_volume(void);

// Safe to call from any task; returns immediately. Does nothing while muted
// or if the speaker failed to start.
void sound_play(sound_id_t id);
