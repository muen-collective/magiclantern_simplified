# Video OS settings redesign

**Base:** `anibarro/magiclantern_simplified`, branch `lvgl_ui`, commit `2bc9651`
(LVGL renderer over Magic Lantern's existing menu model).

**This branch:** `muen-collective/magiclantern_simplified`, `video-os-ui`.

The goal is a friendlier settings surface for video shooters without replacing
Magic Lantern's menu model, controller or recording path. The LVGL renderer is
the view; `src/menu.c` still owns navigation and every feature callback.

## First visual pass (this branch)

The upstream look uses orange for both the selection accent and unused warning
text. This branch separates those roles:

| Token | Before | After | Role |
|---|---|---|---|
| `THEME_ACCENT` | orange `#e76d00` | light blue `#0042d4` | active tab / editing value / links |
| `THEME_WARN` | yellow `#d1c000` | orange `#e76d00` | advice and unavailable/risk text |
| `MENU_WARN_NOT_WORKING` | `THEME_ACCENT` | `THEME_WARN` | keeps risk warm instead of blue |

These are fixed ML palette entries, so they survive Canon's runtime palette
changes and HDMI output. The rest of the theme (grey rows, green on/off marks,
layout) is unchanged for now.

Validated both in the host renderer and in qemu-eos v4.2.1 with the EOS M model.
The blue active tab, blue editable value, and orange "only works in LiveView"
message render correctly at 720 × 480.

## Top-bar close button

The LVGL menu now has a **40 × 40 px close button at the top right** at every
menu level, including submenus. It is a dark rounded square with a large `×`
(the 28 px Montserrat face) and a blue-neutral surrounding header. Tabs use
664 px of the header, so six full-name tabs fit at the 22 px line height.

Touching the button calls `gui_stop_menu()` and closes the ML menu; it does not
walk back one level. Other single-finger touches keep ML's existing `Q`/back
behaviour. The renderer gets this through the new optional
`menu_renderer.touch(x, y)` callback; the classic menu is unchanged.

## Video OS overlay defaults

Two ML LiveView exposures aids are **off by default in this tree** and remain
available in the Overlay menu as opt-in:

- `hist.draw = 0` — no histogram on start.
- `spotmeter.draw = 0` — no centre spotmeter square / percentage on start.

These are the compiled defaults in `src/histogram.c` and `src/zebra.c`. A
`magic.cfg` saved on a card before this change can still supply the old values;
turn the two items off once (or clear that saved setting) after installing.

## Typography

The UI primary face is now **Roboto Condensed Medium** (Apache 2.0, notice at
`modules/lvgl_ui/fonts/Roboto-NOTICE.txt`).  `modules/lvgl_ui/Makefile` and the
host-test Makefile generate the 20/24/28px fonts from that TTF.  The existing
`lvgl_font.c` glyph backend maps these into ML's `FONT_SANS_23/28/32` slots, so
the LVGL menu and the core `bmp_printf` LiveView HUD both use the condensed face.
The former Montserrat Medium source is no longer the primary face.

## LiveView HUD trial (native BMP overlay)

The `lvgl_ui` branch only renders ML menus. A first native LiveView HUD is now
being tried separately in `src/videoos_hud.c`: four large bottom cards for
SHUTTER, APERTURE, ISO and WHITE BALANCE, with a centered −/+ touch editor.
It replaces the ML bottom info bar only in Movie LiveView; the top bar and the
LVGL menu are untouched. See [LIVEVIEW-HUD-M1.md](LIVEVIEW-HUD-M1.md).

## Next design work

1. **Information architecture.** The upstream menu shows many ML tabs (Audio,
   Expo, Overlay, Movie, Shoot, Focus, Display, Prefs, …). Map the useful video
   settings into the five Video OS sections from Prototype 02: RECORD, MONITOR,
   AUDIO, MEDIA, SETUP. Keep the ML menu entries and callbacks; change only how
   they are grouped/named. This is the main work—do not just recolour.
2. **Settings language.** Plain labels and short consequences instead of ML
   jargon where the meaning is unambiguous; keep genuine warnings explicit.
3. **Touch density and hierarchy.** Check the 720 × 480 frame at 1×; larger
   touch targets and clearer grouping where LVGL allows it.
4. **Capture-oriented defaults.** Surface capture preset, frame rate, bit depth,
   audio and SD state before exotic debug entries; keep debug/module pages out
   of the primary surface.
5. Host-test and QEMU captures before any physical-camera test.

## Guardrails

- Keep the renderer/menu split. Do not replace the recorder, crop engine,
  preview path or recording screen in this pass.
- Preserve upstream GPL-2.0 and attribution: Magic Lantern, anibarro and the
  LVGL (MIT) / Montserrat font (OFL) licences.
- Verify every visual change in both `modules/lvgl_ui/host_test` and the EOS M
  QEMU build. A palette change that is not rendered at 720 × 480 is not done.
- No camera ROM dumps or SFDATA in this repository.
