# Canon-style video menu — LVGL camera preview

Branch: `video-os-canon-menu` (based on `video-os-ui` at `e112954af`).

This branch draws the VIDEO MENU React design with LVGL so it can be tried on
the 70D. It is a **presentation / interaction prototype**, not yet wired to
the camera's real settings:

- the camera build exposes **6 tabs** after removing the unusable Screen/overlay tab — the Recording tab now has a
  simplified RAW page plus ADVANCED RAW, Screen has a CROPMARKS page (page1), White
  Balance includes Auto, and My Menu has a Language row; the 3 card benchmark
  actions appear once Benchmarks is ON;
- values and choices are the React prototype's mock state, kept in RAM for
  the module session;
- toggling a row, moving the choice cursor, applying a choice and the
  Benchmarks gate all work visually;
- nothing here changes resolution, sensor mode, exposure or any other actual
  ML setting. Use the stock ML menus for real camera tests.

## Simplified RAW + Screen Cropmarks (latest iteration)

**Recording → RAW VIDEO** is four rows: RAW video toggle; **Frame rate**
24p/25p/30p; read-only **Frame = Open gate 3:2** with the dimensions
`1832 × 1222 px` in gray to its right; read-only **Quality =14-bit lossless**.
The pixel readout is computed with ML's height formula and data-format
alignment. **ADVANCED RAW** (page2) keeps the old Sensor Mode, Resolution,
Aspect ratio and Data format controls as mock overrides. The rest of the
Recording tab is unchanged: AUX, MLV Advanced, Movie Tools.

**Screen** (monitor icon; previously titled Monitoring) has three pages.
Page1 is **CROPMARKS**:4:3 cropmark,16:9 cropmark,2.39:1 cropmark each have
`OFF / Red / Yellow / Green / Blue`; **3×3 grid** is an ON/OFF toggle. The
selected colour names are tinted in the list and option picker. **Preview
cropmarks** opens a full-screen, dark-backing layout preview of the rectangles,
labels and3×3 grid; SET or BACK returns.

Page2 **OVERLAYS** puts each advanced row directly under its master, indented
and visible only while the master toggle is ON: Zebras → Zebra overexposure,
Zebra underexposure, Zebra Color Space, When recording; Focus peaking →
Peaking threshold. Magic Zoom, Ghost image and Level Indicator follow.
Page3 **SCOPES** does the same: Histogram → Histogram type, Waveform → Waveform
size, plus False color, Vectorscope and Spotmeter. The old separate Detail
Tuning page is gone.

The legacy generic `Cropmarks` toggle has been removed from Scopes; this page is now the single Cropmarks control. The cropmark preview is a **static layout preview**, not a live image and not an
actual camera overlay yet. It proves the controls and colours. It intentionally
does not touch the slow `raw_rec_update_preview` path. Real camera-side guides
still need a separate cached overlay implementation/validation; the external
monitor's own OSD remains the zero-camera-cost solution. Also, on70D set
`RAW video → Preview → Real-time` (not Auto/Framing) for open gate3:2: Auto
selects ML's slow Framing preview because `res_x*9 < res_y*16`.

### Latest camera-build trim

The **Screen tab and its overlays were removed from the camera menu**: the
Zebra/peaking/scope toggles were only updating our mock state, not real ML
settings, and the cropmark preview depended on the menu being open. The React
prototype keeps those screens for future monitor/HDMI work. The dormant screen
rows remain in `canon_menu_data.c`, unreachable from the six-tab camera UI.

The remaining camera tabs are Exposure, Look, Recording / Media Setup, Audio,
Media & Playback, and My Menu. My Menu no longer carries a Global Draw
shortcut. Host test frames after38 (the old Screen/Guide checks) were removed;
RAW/30p/WB/language checks still pass.

**Half-shutter fix (mlv_lite.mo):** `raw_rec_should_preview()` previously made
`Preview=Real-time` return to ML Framing preview whenever a long half-shutter
press was detected. That is the slow redraw seen while acquiring focus. In the
70D branch the `PREVIEW_CANON` branch now always returns0: Real-time stays
Canon LiveView through half-shutter/autofocus. This is a source change to
`modules/raw_video/mlv_lite/mlv_lite.c`; rebuild `mlv_lite.mo` as well as
`lvgl_ui.mo`. It requires on-camera confirmation.

The Exposure → HDR VIDEO ISO choices are named **HDR ISO A/B**, shown only
while HDR video is ON. They are the two alternating per-frame exposures of
ML's `hdr.c`, not Dual ISO. Dual ISO is the separate `dual_iso` module
(`Dual ISO`, `Recovery ISO`), which alternates ISO by sensor scanline and is a
stills/CR2 processing workflow.

### Remove the wired-remote controls

Removed from **Recording → Movie Tools**: **REC key**, **Require long press**
and **Allowed actions** (the wired-remote half-shutter trigger). The My Menu
shortcut for REC key was also removed. Movie Tools now has six rows: Movie
Restart, REC/STBY notify, Force LiveView, Shutter Lock, Movie Logging and
Time Indicator.

### Later camera trims: Shutter fine-tuning stepper, remove proxy/dolly

- **Look → Shutter fine-tuning** is a numeric stepper, not a toggle. Left/Right
  changes the value in ±1 unit steps over −500…+500;0 displays OFF. Each press
  calls `menu_set_value_from_script("Image Fine-tuning", "Shutter fine-tuning",
  value)` so the real ML shutter-timing trim moves. The help text tells the
  shooter to trim until the shutter reads180°. This is timer fine-tuning, not
  an angle readout: check the shutter speed on the Canon HUD while adjusting.
- **H.264 proxy** and **Digital dolly** were removed from Recording → AUX.
  Proxy is mainly a dual-card workflow (70D has one SD slot); Digital Dolly's
  joystick-window control is not part of the simple open-gate flow. AUX is now
  Preview, Pre-record, Rec trigger.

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

The host test now drives the redesigned Canon screen: frames20–27 cover RAW
VIDEO, the24p/25p/30p picker, selected30p, ADVANCED RAW, AUX, MLV Advanced and
scrolling Movie Tools; frames28–34 cover the retained Media benchmark and
White Balance Auto flows;35–38 cover Japanese/fallback. Frames39–43 cover the
CROPMARKS page, colour options, Red/Yellow/Green selection, full-screen cropmark
preview and return. Frames44–49 cover the grouped Overlays/Scopes pages and
verify Zebras/Zebra thresholds, Focus peaking/Peaking threshold, Histogram/type
and Waveform/size appear directly beneath each parent while it is ON. It passes
(`PASS`) with `l8 unhandled 0, unused draws 0`;
the LVGL heap peak is about79.8 kB on the64-bit host. The70D build uses a96 kB
LVGL pool. The70D ARM build completes.

## Functional wiring + transparent cropmark overlay (latest iteration)

The RAW video choices are no longer all mock:

- On first Canon-screen build the module calls ML's supported
  `menu_set_value_from_script("RAW video", ...)` to set `Aspect ratio = 12`
  (3:2), `Data format = 3` (14-bit lossless), and `Preview = 1` (Real-time).
- Changing **Aspect ratio / Data format / Preview** in the ADVANCED RAW or AUX
  page makes the same real call, mapped to actual ML option indices.
- Toggling **RAW video** calls `menu_set_value_from_script("Movie", "RAW video",
  1/0)`.
- Resolution/fine-tune remains whatever the camera already has (on this card:
  preset 1920 with fine −88 = 1832). Sensor mode is still mock. **Frame rate is
  still chosen by Canon's camera movie mode**; the 24/25/30 selector does not
  change Canon's FPS.
- The card's saved `ML/SETTINGS/mlv_lite.cfg` was backed up and now contains
  `raw.aspect.ratio = 12`, `raw.preview = 1`, `raw.output_format = 3`
  (alongside the existing enabled=1, fine=−88). This fixes the old 2.67:1
  wide live-view frame immediately at boot.

**Transparent cropmark preview:** Entering Preview cropmarks now hides the
menu chrome and sets the LVGL root background to palette index0 (transparent)
while drawing only the cropmark rectangles/labels,3×3 grid and footer. It uses
the existing LVGL BMP-overlay/transparent path, **not**
`raw_rec_update_preview()`. The host test confirms the frame uses transparent
index0; on-camera persistence while shooting still needs verification. This is
a transparent preview mode inside the open ML menu, not yet a background
overlay after the menu closes.

## Japanese localization framework

My Menu → Language offers the languages that currently have both a
translation table and glyphs: **English** and **日本語**. Selecting 日本語
immediately re-renders the whole Canon screen in Japanese at runtime. An
unsupported language (if added to the picker later) falls back to English.

- `canon_i18n.c/h` — English-keyed table with binary lookup + `canon_i18n()`;
  English is the fallback. The table is sorted and must stay sorted.
- `canon_menu.c` translates at display time only; the mock state and choice
  matching stay in English.
- `fonts/japanese-chars.txt` + `fonts/NotoSansJP-subset.ttf` — only the 362
  glyphs used by the Japanese table, generated into the 18/22/28px fonts
  (the sizes the Canon menu uses). Font is Noto Sans JP, OFL; see
  `fonts/NotoSansJP-OFL.txt`.
- Japanese strings are a **provisional machine translation** with common
  camera terms hand-corrected; native review is still worthwhile.
- The other 23 stock 70D language names aren't shown in the picker yet:
  each needs its own reviewed table and script-specific font subset. The
  framework itself is language-agnostic.

The new RAW and guide labels have Japanese entries; `Open gate 3:2` stays in
English in the Japanese UI so its width doesn't overlap the gray dimensions.
Host test frames35–38 cover My Menu → Language → 日本語 and the English fallback.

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
