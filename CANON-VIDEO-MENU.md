# Canon-style video menu — LVGL camera preview

Branch: `video-os-canon-menu` (based on `video-os-ui` at `e112954af`).

This branch draws the VIDEO MENU React design with LVGL so it can be tried on
the 70D. It is a **presentation / interaction prototype**, not yet wired to
the camera's real settings:

- all 7 tabs, 14 pages and 84 rows are present — White Balance includes Auto and
  My Menu has a Language row; the 3 card benchmark actions appear once
  Benchmarks is ON;
- values and choices are the React prototype's mock state, kept in RAM for
  the module session;
- toggling a row, moving the choice cursor, applying a choice and the
  Benchmarks gate all work visually;
- nothing here changes resolution, sensor mode, exposure or any other actual
  ML setting. Use the stock ML menus for real camera tests.

## Files

| File | Role |
|---|---|
| `modules/lvgl_ui/canon_menu.c` | page, row, picker and help-bar widgets; key state machine |
| `modules/lvgl_ui/canon_menu_data.[ch]` | C table generated from the React prototype |
| `modules/lvgl_ui/lvgl_menu.c` | activates the Canon screen when the menu is open on the `Movie` top-level menu; hides the old LVGL page |
| `src/menu.c`, `src/menu.h` | optional renderer `key()` callback; menu.c offers arrows / SET / BACK before its own navigation |
| `modules/lvgl_ui/fonts/ttf_font.py` | adds 14px + 16px cuts, middle dot, FontAwesome tab icons (video, film, volume, tv, SD, star) |

`canon_menu_data.c/h` are generated from the VIDEO MENU React prototype
(`video-ui/prototype`) — regenerate rather than hand-editing when the design
changes. The prototype's `?experimental=1` mode and the hidden `benchmark*`
actions were folded in during generation.

## Interaction on the 70D

- **Menu button** opens ML and lands on Recording / Format.
- **Up / Down**: move the orange row focus; inside an open choice, move the
  single D-pad cursor (option background + outside-border green bar move
  together).
- **SET**: open the choice, apply the cursor option, toggle a switch, run an
  action note. Locked prototype modes show an amber note and do not apply.
- **Left / Right**: previous / next page. At the first/last page of a tab it
  wraps to the previous/next tab (so all 7 tabs are reachable without touch).
- **Q / Back** closes an open choice; with no choice open it hands the screen
  back to the stock ML menu (Expo tab). Navigate to the Movie top-level tab
  to come back to the Canon screen. The stock RAW video rows carry ML's real
  crop-factor readout (e.g. `1.60x`) and actual camera settings.
- Rows: 28px primary type (was 20), 48px tall, 7 visible at a time.  Nine-row
  pages (Movie Tools) scroll vertically to keep the focused row visible.
  Long benchmark labels fall to 22px so the full names fit; details are 18px.
  Help text is 18px and wraps to two lines in the 48px help bar.
- Options per picker: 6 visible at once (46px rows), scrolled to keep the
  cursor visible.  The 28px labels align with the value column; detail text
  is clipped/ellipsized to the picker width.

## Build / verification

```
# in the Linux ARM toolchain container
make -C platform/70D.112 -j$(nproc)     # autoexec.bin + 70D_112.sym + zip
make -C modules/lvgl_ui -j$(nproc)      # build/lvgl_ui.mo
make -C modules/lvgl_ui/host_test && modules/lvgl_ui/host_test/build/host_test out
```

The host test now adds frames 20–28 for the Canon screen: default Record page,
Sensor Mode row focus/open, the D-pad cursor on the locked 1:1 choice, applied
choice, AUX page, Media Benchmarks OFF -> ON and its action note. It also
checks the enlarged seven-row window scrolling on the 9-row Movie Tools page
(frames 29–30). It passes with `l8 unhandled 0, unused draws 0`, and the LVGL
heap peak is about 77.6 kB on the 64-bit host. The 70D build uses a 96 kB
LVGL pool. The 70D ARM build also completes.

## Japanese localization framework

My Menu → Language offers the languages that currently have both a
translation table and glyphs: **English** and **日本語**. Selecting 日本語
immediately re-renders the whole Canon screen in Japanese at runtime. An
unsupported language (if added to the picker later) falls back to English.

- `canon_i18n.c/h` — English-keyed table with binary lookup + `canon_i18n()`;
  English is the fallback. The table is sorted and must stay sorted.
- `canon_menu.c` translates at display time only; the mock state and choice
  matching stay in English.
- `fonts/japanese-chars.txt` + `fonts/NotoSansJP-subset.ttf` — only the 351
  glyphs used by the Japanese table, generated into the 18/22/28px fonts
  (the sizes the Canon menu uses). Font is Noto Sans JP, OFL; see
  `fonts/NotoSansJP-OFL.txt`.
- Japanese strings are a **provisional machine translation** with common
  camera terms hand-corrected; native review is still worthwhile.
- The other 23 stock 70D language names aren't shown in the picker yet:
  each needs its own reviewed table and script-specific font subset. The
  framework itself is language-agnostic.

Host test frames 35–38 cover My Menu → Language → 日本語 and the English
fallback. They pass (`PASS`) alongside the existing frames.

## Known limits

Mock settings only, no real callbacks; no touch hit-testing for the Canon rows
yet (only the existing close-X touch remains); rows/options
that exceed their width ellipsize.  Closed-choice and action rows use the
right-chevron glyph (FontAwesome angle-right, already in the ML symbol font).
Toggle rows use a hand-rolled shadcn-style switch: a filled 44×26 rounded
track with a 22px round thumb inset 2px. OFF is the muted track with the
thumb on the left; ON slides the thumb right (20px) and makes the track +
value label green. This is native LVGL geometry following shadcn's
track/thumb model, not an import of shadcn's React component.
