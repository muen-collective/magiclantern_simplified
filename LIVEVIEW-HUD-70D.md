# Video OS native 70D HUD — first top-header proof

This is the first native implementation of the accepted minimal HUD in
`autoexec.bin`. It is **not** the old EOS M four-card HUD in
`src/videoos_hud.c`; that implementation remains EOS-M-only and is not enabled
for the 70D.

## What is implemented

- Native BMP drawing in autoexec (`src/videoos_hud_70d.c`), enabled only on the
  70D by `FEATURE_VIDEOOS_HUD_70D`.
- A dark 720 × 32 top strip replacing the stock ML top bar in Movie LiveView.
  It respects Global Draw and menu state: the stock bar remains in the ML menu.
- Two real audio VU rows from `get_audio_levels()` / `audio_level_to_db()`:
  20 blocks per channel, −40…0 dB mapping, white up to −12 dB, yellow above
  −12 dB, red at 0 dB, and the fixed green −12 dB target line.
- Orange peak-hold on the highest block reached, for 1500 ms.
- Centre state: green `STBY` in standby, or red dot + `REC` while recording.
- White `HH:MM:SS:FF` timecode. This first proof derives it from the real
  `RECORDING` transition, `video_mode_fps` and `get_ms_clock()`; it is not read
  back from the MLV file's frame counter.
- White `RAW` at top right, with live EFIC temperature immediately to its left:
  white normally, orange at 50 °C, red at 60 °C. Revision 3 makes it always
  visible for heat monitoring instead of only appearing at the warning level.
- Persisted config value `videoos.hud.vu`: `1` = FULL (default for this first
  proof so the meters can be inspected), `0` = RED ONLY / quiet-hide.

## Deliberately not in this first proof

- The stock ML bottom bar is unchanged. The accepted bottom strip (gear,
  lens/aperture/ISO/WB/distance/AF/battery) is the next increment.
- No touch gear yet. EOS M's `gui_touch_get_xy()` event layout is not trusted on
  the 70D; touching an unverified hitbox would risk intercepting Canon Q.
- No on-camera screenshot or performance measurement yet. The code builds
  cleanly for the 70D, but a physical camera test is required.
- VU mode has no menu row yet; change `videoos.hud.vu` in `ML/SETTINGS/magic.cfg`.

## Test checklist

1. Boot with the new `autoexec.bin` and matching `70D_112.sym`; confirm the ML
   menu still opens and closes and Canon LiveView remains live.
2. In Movie LiveView, confirm the top strip is dark and shows L/R meters,
   STBY/timecode and RAW; the stock bottom bar should remain below it.
3. Make sound at the mic. Confirm the rows follow real level, the green target
   line stays at −12 dB, and the highest reached block stays orange for about
   1.5 s.
4. Press REC. Confirm STBY changes to a red dot + REC and the timecode advances.
   Stop; confirm it returns to STBY and resets.
5. Open and close the ML menu while in Movie LiveView. Confirm the top strip
   restores cleanly and the bottom bar/menu is not corrupted.
6. If the HUD is wrong or freezes the display, restore the previous core files
   from `backups/card-before-nativehud-20261221-0530/`.

## First-camera feedback — revision 2

The first camera photo showed two rendering defects:

- The small VU scale text touched/crossed the top edge and looked cut off.
  Revision 2 removes that text entirely; the green line remains the −12 dB
  target. The two rows are taller (7 px), slightly wider (6 px blocks), start
  lower in the strip, and use darker unlit blocks so lit segments stand out.
- The timecode read `u:u:u:u`. ML's tiny printf implementation does not render
  `%u`; revision 2 formats HH:MM:SS:FF with `%02d` signed integers instead.

The bars were visibly responding, but the first screenshot did not let us
judge attack/decay against stock ML or Canon meters. They still use ML's real
`get_audio_levels()` `peak_fast` / `audio_level_to_db()` path. The bottom bar
is still the stock ML bar; the accepted custom bottom rail is not in this
revision. A second camera screenshot is needed to judge whether the 20-block
quantisation and 10 Hz header refresh are responsive enough.

## Revision 3 — always-visible temperature

The live `EFIC_CELSIUS` reading now sits directly left of `RAW` at all times.
It is white below 50 °C, orange from 50 °C and red from 60 °C. This is the
same temperature source the stock ML temperature item uses; it is deliberately
not a mock value or a fixed warning token.

## Revision 4 — live write-speed estimate beside temperature

The header adds MLV Lite's live **required write rate**, e.g. `53.7MB/s`,
immediately left of the temperature. `mlv_lite` publishes its existing
estimate from the real current width, height, bits per pixel, FPS and its
estimated compression ratio. The colour follows the same fit test as MLV
Lite's RAW-video menu: **green** when the estimate is below the measured card
write speed (`raw.write.speed`) and **amber** when it is not. This is the
predictive write-load estimate, not an SD benchmark result. `raw.write.speed`
is in hundredths of a MB/s; the HUD updates it whenever `mlv_lite` polls.
The centre timecode uses `%02d:%02d:%02d:%02d`, so hours, minutes, seconds and
frames are each always exactly two digits with leading zeroes.

## Source map

- `src/videoos_hud_70d.c/.h` — new native top strip and level/time logic.
- `src/lens.c` — `update_lens_display()` gives the top redraw to the HUD.
- `platform/70D.112/features.h` — `FEATURE_VIDEOOS_HUD_70D`.
- `platform/Makefile` — adds `videoos_hud_70d.o`.
