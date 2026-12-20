# Video OS LiveView HUD — first native trial

This is the first attempt at a LiveView HUD that belongs to ML, not an LVGL page
inside the ML menu. The `lvgl_ui` renderer remains the settings/menu UI (blue
selection, orange warnings); the LiveView HUD is drawn over the native BMP
overlay.

## What is on screen

In Movie LiveView only, the bottom ML info bar is replaced with four large
cards:

| Card | Meaning |
|---|---|
| `SHUTTER` | current movie shutter angle / exposure reading |
| `APERTURE` | current lens aperture |
| `ISO` | current ISO |
| `WHITE BALANCE` | current WB mode or Kelvin |

The cards use the existing `tv_update`, `av_update`, `iso_update` and
`wb_update` lvinfo callbacks, so the strings are the same camera values as the
standard ML LiveView bar. The ML top info bar is left alone in this trial.

Touch a card to open a centred editor. The editor has two large buttons:

- `-` lowers the value.
- `+` raises the value.

Tap outside the editor to close it. The selected card gets a blue outline. The
editor draws over the image with a transparent outside edge; its area is
cleared with `COLOR_EMPTY` when it closes. It does not enter a menu or take over
the screen.

The value buttons call ML's existing `shutter_toggle`, `aperture_toggle`,
`iso_toggle` and `kelvin_toggle` functions. Changes go to the real camera
settings, not just the HUD.

The blue LVGL settings menu also has a **40 × 40 close X at the top right**.
Touch it to close the ML menu from any menu level (submenus included); Q still
walks back one level. With the X present, six full-name tabs are shown at once.

## Scope and limits

- Movie LiveView only. No photo-mode HUD and no HUD while the ML menu is open.
- Touch is ignored while recording. An open editor closes if recording starts.
- The histogram and centre spotmeter percentage are off by default in this
  build; they stay available as opt-in Overlay menu items.
- Only the four fields above exist in this trial. FPS, resolution, timecode,
  audio/VU and overlays are not added yet.
- Changes are single taps; there is no press-and-hold repeat.
- The normal ML top bar and Canon overlays are unchanged.
- QEMU cannot enter LiveView, so it can only confirm that the firmware still
  boots and the LVGL menu loads. The new HUD itself needs a physical EOS M test
  and a camera screenshot (`Debug → Screenshot - 10s`; the current countdown is
  about 2 seconds).

## Source map

- `src/videoos_hud.c/.h` — card layout, popup editor, touch hit tests and value
  changes.
- `src/lens.c` — `update_lens_display()` gives the bottom redraw to the new HUD
  when Movie LiveView is active; the four lvinfo update callbacks are no longer
  file-local.
- `src/gui-common.c` — calls `videoos_hud_handle_event()` before normal menu key
  handling.
- `platform/EOSM.202/features.h` — `FEATURE_VIDEOOS_HUD`.
- `platform/Makefile` — adds `videoos_hud.o`.

If a physical test exposes a problem, the simplest rollback is the previous
blue LVGL baseline package; this HUD is a core change, not an LVGL module.
