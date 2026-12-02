# LCARS Game Companion

A pocket tabletop-game companion for the Waveshare ESP32-C6-Touch-AMOLED-2.16
(480 x 480 AMOLED, touch, speaker, motion sensor, battery).

## Apps

- **Dice** - d4 to d100, one to ten dice; shake or tap to roll
- **Chooser** - each player taps to drop a ring; one is picked at random
- **Timer** - turn countdown that keeps running in other apps
- **Scores** - two to four players, with a starting value for life totals
- **Coin** - tap or shake to flip, with a running tally
- **Spinner** - a pointer that spins to a random direction
- **Settings** - sound, volume, brightness, screen-off time, battery status

The interface follows a console-display style: flat colour blocks on black,
corner elbows, capsule buttons and condensed capitals (see `main/ui.h`).

## Build and flash

Needs ESP-IDF v5.5.

    idf.py set-target esp32c6
    idf.py build
    idf.py -p <port> flash

Sounds are synthesized tones unless you add your own clips; see
`main/sounds/README.md`.

## Third-party material

- `components/` - board support code from Waveshare's demo for this board,
  including XPowersLib (MIT) for the power chip.
- `main/fonts/` and `fonts-src/` - Antonio and Saira from Google Fonts, both
  under the SIL Open Font License.
- LVGL and the other libraries are fetched by the ESP-IDF component manager.
