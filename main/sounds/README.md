# Sound clips

Each sound can be a recorded clip: raw 16 kHz, mono, 16-bit little-endian
audio, named `rattle.pcm`, `done.pcm`, `join.pcm`, `fanfare.pcm`, `tick.pcm`,
`alarm.pcm` and `confirm.pcm`.

The clips are not in this repository. If a file is missing, the build creates
an empty placeholder and the firmware plays a synthesized tone for that sound.

To convert a WAV on macOS:

    afconvert -f WAVE -d LEI16@16000 -c 1 in.wav out.wav

then strip the WAV header (keep only the `data` chunk) and save it as `.pcm`.
