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
- Two real audio VU rows using **ML's stock `draw_meter()` and `draw_ticks()`**
  unchanged in geometry and ballistics: `LEFT` / `RIGHT` labels, numeric dB,
  `peak_fast` bar, decayed `peak` marker and tick marks. The Video OS entry
  point only forces the stock bar and peak palette entries to white.
- Centre state: green `STBY` in standby, or red dot + `REC` while recording.
- White `HH:MM:SS` timecode. It derives whole seconds from the real
  `RECORDING` transition and `get_ms_clock()`; the earlier frame field was
  removed because it was only an approximation, not the MLV frame counter.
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
3. Make sound at the mic. Confirm the continuous rows follow ML's normal VU
   attack/decay, turn yellow at −12 dB / red at −3 dB, and show ML's orange
   peak marker.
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
At this revision the centre clock was still `HH:MM:SS:FF`; revision 5 below
removes the unreliable frame field and uses `HH:MM:SS`.

## Revision 5 — ML VU renderer and HH:MM:SS

The bespoke 20-block meter and its separate 1.5-second hold timer are gone.
`audio-common.c` now exposes `audio_draw_hud_meter()`, which uses the same
`peak_fast` continuous bar and decaying `peak` marker as ML's classic
`draw_meter()`. It is moved up into the 32 px header (10 px rows, 2 px gap,
5 px top margin) with no block gaps, so the top cannot be clipped. The only
new part is the palette: green below −12 dB, yellow from −12 dB, red from
−3 dB, orange peak marker.

The same renderer also removed the visible flicker. The first HUD cleared the
whole 720 × 32 strip and painted all fields on every 100 ms redraw. Revision 5
paints the background only on first entry, layout change, or return from the
menu; temperature and write-rate strings use fixed-width opaque fields; the
STBY/REC rectangle is cleared only when that state changes. The audio task
now calls `videoos_hud_70d_audio_tick()` every 50 ms while its real meter is
active, matching the classic ML meter cadence instead of quantising a second
animation at 10 Hz.

The centre clock is `HH:MM:SS` (`%02d:%02d:%02d`) only. It no longer displays
frames, because this HUD does not have the MLV frame counter; the prior FF
field was derived from a coarse timer and was not trustworthy.

## Revision 6 — white bars and square peak marker

The bars are now plain white rather than a level-dependent palette. The peak
marker is an **8×8 px square** centred vertically in each 10 px row instead
of the stock 16 px-wide rectangle. It is orange normally and turns red when
`peak` is above −12 dB. At the −40 dB floor it is not drawn, and it is clamped
inside the right edge so it cannot disappear at full scale. Removed the small
hand-drawn L/R glyphs, including the stray mark visible at the start of row 1.
Bar length and peak movement remain ML's real `peak_fast` / `peak` values.

## Revision 7 — stable peak-square colour and visibility

The orange/red peak square now has per-channel hysteresis. It turns red when
the ML peak passes −12 dB and stays red until the peak falls below −15 dB,
so a noisy peak hovering around the boundary no longer alternates colour every
refresh. It appears once the peak rises above −38 dB and is hidden only when
it reaches the −40 dB floor, preventing the square from blinking at the floor.
Bar length and peak position still come directly from ML's `peak_fast` and
`peak` values at the normal 50 ms cadence.

## Revision 8 — Canon-style simplified segmented meter

Revision 7 still had the continuous bar and moved the square with ML's noisy
`peak` value; on the camera the marker still visibly flickered. The HUD now
uses a simpler layout matching the Canon HUD reference: readable `L` / `R`
mono-font labels at the left, twelve small white blocks with a 4 px gap in
each 12 px row, and one solid 8×8 square marker after the lit blocks.

Bar length uses ML `peak_fast`, quantised to twelve segments. The marker has
its own one-second peak hold on that quantised value: it only rises to a new
segment, then after the hold drops directly to the current level. It is not
driven by the fast-moving ML `peak` value, so it does not jitter or blink.
The square is orange normally and red once the held peak reaches −12 dB,
with colour hysteresis before returning to orange. Drawing compares each
32-bit framebuffer word with its desired colour and writes only differences;
unchanged segments and gaps are left untouched on the single-buffered LCD.

## Revision 9 — revert to stock ML meter, white only

The segmented meter and custom one-second hold were still not right on the
camera. They are removed. `audio_draw_hud_meters()` now calls ML's existing
`draw_meter()` twice and `draw_ticks()` between them; `draw_meter` gained one
palette argument so its normal `draw_meters()` path keeps its original colors
while the HUD passes white for both bar and peak. Labels, numeric dB, width
160 px, 10 px rows, 2 px ticks and the stock peak/peak_fast handling are all
the existing ML implementation, at x=4 / y=header+4. No custom hold timer,
hysteresis, quantisation or pixel diff code remains. The 50 ms audio tick,
partial top-strip repaint and `HH:MM:SS` from revisions 5/7 remain.

## Source map

- `src/videoos_hud_70d.c/.h` — new native top strip and level/time logic.
- `src/lens.c` — `update_lens_display()` gives the top redraw to the HUD.
- `platform/70D.112/features.h` — `FEATURE_VIDEOOS_HUD_70D`.
- `platform/Makefile` — adds `videoos_hud_70d.o`.
