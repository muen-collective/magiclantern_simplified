# Canon-style video menu — LVGL camera preview

Branch: `video-os-canon-menu` (based on `video-os-ui` at `e112954af`).

**Concept.** Inspired by the Canon EOS R5 C's hybrid split, this project keeps
stills on **stock Canon firmware** and uses **Magic Lantern RAW Video** for
movie capture. The R5 C's video menu is the interaction and visual reference.
The EOS 70D is the first test camera because it was the only
established Magic Lantern RAW-video camera with built-in phase-detect
autofocus (PDAF / Dual Pixel CMOS AF) during recording. ML RAW's limitations
are handled deliberately: the readout is locked to native 3×3 full-width
**Open Gate 3:2 at 1832×1222**. **14-bit lossless** is the recommended
production target for B/C camera work; Data format remains selectable for
experiments. Alternative readouts and unstable resolution experiments are
not exposed. **Sustained stability is not yet verified:** no sufficiently long
full-resolution take has been recorded, and ML's green/amber write-speed
indicator only predicts fit from measured throughput and compression
estimates. It is not a recording endurance test.

**SD cards used on the test 70D:** SanDisk Extreme Pro, Lexar Professional
1067X (UHS; tested and confirmed working), Samsung EVO and Samsung PRO Plus. These are the owner-tested cards for
the project; exact capacities/model suffixes and separate throughput results
are not recorded yet. This is not a universal compatibility guarantee.
Owner's field note: most UHS cards work, but UHS cards are more expensive;
this is guidance from testing, not a guarantee for every UHS card.

**Autofocus uniqueness check (2026-12-20).** EOSHD's 2015 70D report confirms
Dual Pixel CMOS AF works during RAW recording, and its 2017 RAW camera survey
calls the 70D the only one with Dual Pixel AF. That remains the distinction:
built-in *phase-detect* AF in the established ML RAW path. It is not literally
the only ML camera with autofocus in RAW now: a 2026 experimental EOS M
Crop-mood fork drives contrast AF (including during RAW recording), and a
separate experimental 5D Mark III autofocus module runs during RAW video.
Both are unfinished third-party work, not stock ML or part of this project's
baseline.

**Pause state — 2026-12-20.** This branch is committed as a work-in-progress
snapshot, not release-ready. The 70D menu and cropmark engine work, but the
last camera trial still showed intermittent cropmark presentation: a
half-press is sometimes needed before the first complete draw, and sometimes
not all rectangle/safe-frame lines are painted. Do not continue UI polish
until that display-layer issue is isolated.

This branch draws the VIDEO MENU React design with LVGL so it can be tried on
the 70D. The camera build has **7 tabs**, including the restored Screen tab:
Exposure, Look, Recording / Media Setup, Audio, Screen, Media & Playback and
My Menu.

RAW capture, shutter fine-tuning and the Screen tab's **Overlays** and
**Scopes** pages now write real ML settings. The remaining rows (exposure,
look, audio, media and Movie Tools) still carry the React prototype's
presentation state. Use the stock ML menus for those unwired settings.

## Simplified RAW + Screen cropmarks

**Recording → RAW VIDEO** is now a compact four-row page in this order:
**RAW video** enable/disable, **Aspect ratio** (read-only: white `3:2 Open
Gate` with gray `1832 × 1222`), **Frame rate** (select 24p or 30p), and
**Data format**. The separate Frame, Resolution, Quality and Sensor Mode
rows are gone. The readout uses ML's height formula
and data-format alignment. There is no separate ADVANCED RAW page. Recording
has four pages: RAW VIDEO, AUX, MLV Advanced and Movie Tools.

![RAW video as row1; 3:2 Open Gate with gray dimensions as the focused second row](docs/images/open-gate-focus.png)

**Screen** (monitor icon; previously titled Monitoring) has three pages.
Page1 is **CROPMARKS** and mirrors stock ML: a **Cropmarks** master toggle,
then **Marker** with our five guides shown by friendly name only — **Academy**,
**Cinemascope**, **Square**, **Vertical**, **Widescreen** — with the ratio in gray beside
each name instead of a `.bmp` filename, **Show in photo mode** and
**Show in PLAY mode**.
The child rows appear only while Cropmarks is ON.

Page2 **OVERLAYS** puts each advanced row directly under its master and
visible only while the master toggle is ON. All row labels share the same
left edge as top-level rows (no extra child indent): Zebras → Zebra overexposure,
Zebra underexposure, Zebra Color Space, When recording; Focus peaking →
Peaking threshold. Magic Zoom, Ghost image and Level Indicator follow.
Page3 **SCOPES** does the same: Histogram → Histogram type, Waveform → Waveform
size, plus False color, Vectorscope and Spotmeter. The old separate Detail
Tuning page is gone.

Conditional child rows (Marker and the overlay/scope tuning rows included) use
the same left alignment as every top-level label; only their visibility is
conditional. This keeps labels and value columns consistent across pages.

The legacy synthetic 4:3 / 16:9 / 2.39:1 guide rows and menu-only preview were
removed from the camera. Cropmarks now use ML's real bitmap overlay
implementation. On70D set
`RAW video → Preview → Real-time` (not Auto/Framing) for open gate3:2: Auto
selects ML's slow Framing preview because `res_x*9 < res_y*16`.

### Screen returned: working overlays and scopes

The official **Magic Lantern 2025-06-20 70D.112 dev** build was tested on this
camera with its stock menu; zebras, Focus Peak, histogram, waveform,
vectorscope, level, Magic Zoom and the other Overlay entries drew correctly.
That ruled out a 70D feature-callback problem. Our earlier Screen rows only
changed RAM, which is why they did nothing.

Screen is back as the fifth tab. Its **Overlays** and **Scopes** rows now:

- write the stock callback with `menu_set_value_from_script(...)` on every
  toggle/choice change;
- seed the displayed ON/OFF or value from `menu_get_value_from_script(...)`
  when the Canon menu is built, so saved ML settings are what you see;
- report an amber note and keep the old value if a write fails.

The real menu paths are `Overlay` (Global Draw, Cropmarks, Zebras, Focus Peak,
Magic Zoom, Ghost image, Level Indicator, False color, Histogram, Waveform,
Vectorscope, Spotmeter), `Zebras` / `Focus Peak` / `Histogram` / `Waveform` /
`Cropmarks` for their children. The mappings account for the camera's actual enums rather
than assuming the prototype order:

- Global Draw UI list is `ON, all modes / LiveView / QuickReview / OFF`; ML's
  integer enum is `OFF=0 / LiveView=1 / QuickReview=2 / all modes=3`.
- Zebra overexposure uses the real 70–100 integers (including ML's default
  99%); underexposure is 0 (OFF) or 5–20%.
- Focus Peak's Threshold is stored in tenths of a percent: ML values
  5/10/20/30/50 display as 0.5/1.0/2.0/3.0/5.0%.
- Histogram type and Waveform size use the stock choice indices. Other real
  toggle values (`Magic Zoom`, `Ghost image`, `Level Indicator`, `False
  color`, `Spotmeter`, `Vectorscope`) are all driven by the same switch path.

**Stock cropmarks are bitmap overlays, not procedural guides.** `cropmarks.c`
scans `ML/CROPMKS/` for up to nine `.bmp` / `.BMP` files (`720×480` 8-bit
Windows BMPs in the stock build), sorts their names, and draws the selected
bitmap into the BMP mirror whenever `crop.enable=1`, Global Draw allows it,
and **Overlay → Cropmarks** is on. The five ML stock files
(`CineSco2.bmp`, `CrssMtr2.bmp`, `Passport.bmp`, `PhiPhoto.bmp`, `PhiVideo.bmp`)
were removed from the card and Marker picker as not useful for video.
Our custom guides are `Academy.bmp`, `Cinemascope.bmp`,
`Square.bmp`, `Vertical.bmp` and `Widescreen.bmp`; their palette-indexed 720×480 BMPs are generated by
`tools/make_videoos_cropmarks.py` and checked in at
`data/cropmks_videoos/`. The old mock 4:3 / 16:9 / 2.39:1 rows never called this code, so
they could not draw on LiveView. The new rows call:

- `Overlay → Cropmarks` for the master (`crop.enable`, 0/1);
- `Cropmarks → Bitmap` in stock ML, labelled **Marker** in our UI, selects the
  corresponding BMP filename (cycles `crop.index`);
- `Cropmarks → Show in photo mode` (stock choices ON/OFF; stored value 1 = OFF,
  so the UI inverts this one);
- `Cropmarks → Show in PLAY mode`.

The stock Bitmap menu entry now keeps the stable name `Bitmap`; it no longer
renames itself to `Bitmap (n/N)`. The Canon-screen Marker row addresses it via
`menu_get_str_value_from_script` / `menu_set_str_value_from_script`, which use
exact name lookup. With the old dynamic name that lookup failed, so on the 70D
the picker stayed on Academy even after choosing another guide.

`find_cropmarks()` now requests a redraw (`crop_set_dirty(10)`) after scanning
the directory. `crop_dirty` starts at zero, so without that request the first
bitmap did not appear after boot until a half-shutter/lens event changed the
overlay state.

The card now contains only our five guides and is preconfigured with
`crop.enable=1` and `crop.index=0` (Academy). The selected filename plus the
two display options persist in ML settings. A custom cropped `.bmp` can be
dropped into `ML/CROPMKS/`; the camera loads at most nine files and only names
ending `.bmp` / `.BMP` (not leading dot/underscore).

**Our five Video OS cropmarks** are transparent guides, not opaque bars:

- `Academy.bmp` — **Academy 1.37:1**, 527×384 at the centre (x96..622, y48..431);
- `Cinemascope.bmp` — **2.39:1**, 720×301 at the centre (y90..390), full width;
- `Square.bmp` — **1:1**, 384×384 at the centre (x168..551, y48..431);
- `Vertical.bmp` — **9:16 portrait**, 216×384 at the centre (x252..467, y48..431), for
  TikTok / social phone vertical video;
- `Widescreen.bmp` — **HD widescreen 16:9 / 1.78:1**, 683×384 (x18..700, y48..431).

The guides were originally full-frame but their top/bottom lines landed behind
ML's top status strip and bottom info strip on the 70D LCD. All five are now
fitted inside the centred HUD-safe band **y48..431**, keeping their ratios so
the complete red rectangle and its 90% safe frame remain visible. These are
display-only framing guides, not the actual recorded pixel extent.

Each BMP is now a plain pro-monitor guide: a solid red 2px rectangle for the
active picture frame, with no centre crosshair, edge nubs or baked-in text.
Inside it is the standard 90% action-safe frame. It uses ML palette index 8
(`COLOR_RED`) like the picture frame.

ML's 8-bit BMP path has binary transparency only; it cannot actually
alpha-blend a palette colour. The safe frames therefore approximate **25%
opacity** with a two-pixel-wide periodic dither: one red pixel in four along
each axis. The ratio name and value remain in the camera menu only.
In the camera menu the **Marker** row and picker use the same presentation:
`Academy 1.37:1`, `Cinemascope 2.39:1`, `Square 1:1`, `Vertical 9:16`,
`Widescreen 16:9`,
with the ratio in the dim gray column and no `.bmp` text. Internally the
picker still selects the corresponding `Academy.bmp` / `Cinemascope.bmp` /
`Square.bmp` / `Vertical.bmp` / `Widescreen.bmp` files.
`MAX_CROP_NAME_LEN` was raised from 15 to 24 so `Cinemascope.bmp` fits the
stock `cropmark_names` buffer without truncation. The default selected guide
is now `Academy.bmp` (listed first by the stock sorted directory order).

**REC/STBY notify replaces the old mock row.** The card's restored settings had
`rec.notify = 1`, which is stock ML's large white-on-red **Red Crossout**
“NOT RECORDING” frame in LiveView. That overlay is for STBY only; it is not a
recording tally. The Recording → Movie Tools (and My Menu) row now reads and
writes the real `Movie → REC/STBY notify` choice:

- `OFF` → 0, no standby frame or extra text;
- `Red Crossout` → 1, the large box + slash in standby;
- `REC/STBY` → 2, only ML's small stock REC/STBY text.

The card was set to `rec.notify = 0` (OFF) after this build. Choose `REC/STBY`
if you still want ML's small text indicator, but not the crossout frame.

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

- **Exposure → Shutter fine-tuning** is the numeric stepper directly under
  Shutter, not a Look (CP) row and not a toggle. Left/Right changes the value
  in ±1 unit steps over −500…+500. Each press calls
  `menu_set_value_from_script("Image Fine-tuning", "Shutter fine-tuning",
  value)` so the real ML shutter-timing trim moves. The row value is the
  resulting shutter speed (for example 1/50.0 at rest on the 70D at 24p);
  it is not the raw offset. The readout uses stock ML's adjusted
  `FRAME_SHUTTER_TIMER` and `get_shutter_speed_us_from_timer()` path: at24p
  timer A is699, giving a ~45.78 MHz shutter timebase (one fine-tune unit is
  ~21.84 µs). +1 step reads1/49.9; +3 reads1/49.8; about +37–38 steps reaches
  1/48.0. This exists because the 70D has no exact1/48 shutter at24p.
  Stock ML's 70D `get_current_shutter_reciprocal_x1000()` fallback ignores
  this timer, so the custom row deliberately reads the active timer instead.

**Stock ML shutter source audit (2026-12-20):**

- `src/lv-img-engio.c` → `shutter_finetune_step()` (movie mode): saves the
  camera's `FRAME_SHUTTER_TIMER`, writes `orig + shutter_finetune` back to it,
  clamped to `MIN_SHUTTER_TIMER..65535`; `shutter_finetune_get_adjusted_timer()`
  returns that adjusted timer when the trim is nonzero, otherwise the current
  `FRAME_SHUTTER_TIMER`.
- `src/fps-engio.c` → `get_shutter_speed_us_from_timer(timer)` converts timer
  ticks to microseconds with `TG_FREQ_SHUTTER / timer`. For 70D 24p, timer A is
  `0x2bb` (699) per the stock comment, giving ~45.78 MHz and ~21.84 µs per
  fine-tune unit — not a fixed 1 ms step.
- Stock `shutter_finetune_display()` shows the signed millisecond delta and
  tries to show original → adjusted shutter through
  `get_current_shutter_reciprocal_x1000()`. On 70D that function's timer branch
  is explicitly disabled (`#elif defined(FRAME_SHUTTER_TIMER) && !defined(CONFIG_70D)`);
  its APEX fallback reads `lens_info.raw_shutter` and does **not** include the
  fine-tune timer. So the custom row reads `shutter_finetune_get_adjusted_timer()`
  + `get_shutter_speed_us_from_timer()` directly, matching how stock's timer
  path computes a shutter.
- At the stock 24p timer value for a 1/50 shutter (timer 916), the readout is
  1/50.0. +1 gives 1/49.9, +3 gives 1/49.8, and about +37–38 reaches 1/48.0.
  These numeric examples are from stock's integer timer math; the final real
  timer value still needs a camera reading.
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
changes. The obsolete hidden `benchmark*` rows were removed from both because
that custom toggle/actions only changed local state and were never wired to
the benchmark. This does not remove ML's real module: `ML/modules/bench.mo`
is on the card with `ML/SETTINGS/bench.en`; use the stock simplified menu's
Modules tab and its own benchmark menus. The custom Media page shows only
Playback, SD Frequency and Access Mode.

## Interaction on the 70D

- **Menu button** opens ML and lands on Recording / Format.
- **Up / Down, three-level R5 C navigation**: the menu opens with the **top
  icon row** active. Down moves to the **numbered page row**, and Down again
  enters the first setting row with the orange item outline. Up from the first
  setting returns to the page row, and Up again returns to the icon row.
  Inside an open choice, Up / Down moves the single D-pad cursor (option
  background + outside green bar move together).
- **SET**: open the choice, apply the cursor option, toggle a switch, run an
  action note. Locked prototype modes show an amber note and do not apply.
- **Left / Right**: on the icon row this previous/next **top-level tab**
  (wrapping through all seven, always landing on page1). On the numbered page
  row it changes the page within the current tab (wrapping inside that tab).
  On a setting row it also changes page, except on a stepper (Shutter
  fine-tuning uses Left/Right to adjust its value).
- **Active tab row**: the two navigation rows never both look selected.
  When an arrow changes the top-level tab, the icon row is active: that icon
  is an orange pill and all page numbers are neutral; the current page keeps
  a quiet grey underline as position cue, not as a selected state.
  When an arrow changes only the page within the current tab, the numbered
  row is active: the current page number and underline are orange and the
  parent icon keeps a muted grey pill instead of orange. Opening the menu
  starts with the top-level row active.
  On open, and after changing tab/page, **no item has a focus border yet**.
  The first Down activates the page row; the next Down reveals the R5 C-style
  orange outline on the current item. Subsequent Up/Down moves it. Pressing
  Set on a row also activates its outline. ON states remain green.
- **Q / Back** closes an open choice; with no choice open it hands the screen
  back to the simplified LVGL ML menu (Expo tab). That menu is now fully
  browsable: selecting its **Movie**, **Modules** or any later top-level tab
  stays in the simplified menu instead of snapping back to Video OS. To
  return to Video OS, close the menu with Back/Q and press the camera's
  MENU button again. The stock RAW video rows carry ML's real crop-factor
  readout (e.g. `1.60x`) and actual camera settings.
  On the **simplified LVGL ML menu**, Q / Back at a top-level page now closes
  the whole menu.  The 70D touchscreen still sends a tap through the legacy
  Q mapping (renderer coordinate hit-testing is EOS-M-only), so the
  simplified menu's top-right X now exits instead of opening the first row.
  Submenu, pick-list and help BACK presses keep ML's normal one-level-back
  behaviour. The Video OS home entry is latched only for a fresh menu open;
  after Back hands over to the simplified menu, the latch is cleared so its
  Movie and Modules tabs remain reachable.
- **Prefs → Customize Menus** stays in this LVGL renderer. The selected tab
  turns orange for customization mode; each row shows a green `My Menu` tag
  for a starred entry or a red `Hidden` tag for a hidden one. SET advances
  normal → starred → hidden → normal exactly as in classic ML. The bottom help
  bar carries the customization instruction. Other explicitly unsupported
  modes (Junkie, the bitmap help browser, upside-down/external-monitor copy)
  still use the classic renderer.
- Rows: 28px primary type (was 20), 48px tall, 7 visible at a time. Pages with
  more than seven visible rows (My Menu, expanded overlay tuning) scroll
  vertically to keep the focused row visible. Long labels fall to 22px so the
  full names fit; details are 18px.
  Help text is 18px and wraps to two lines in the 48px help bar.
- Options per picker: 6 visible at once (46px rows), scrolled to keep the
  cursor visible.  The 28px labels align with the value column; detail text
  is clipped/ellipsized to the picker width.

![Customize Menus in the LVGL renderer: green My Menu tag and red Hidden tag](docs/images/customize-menus.png)

## SD overclock controls and diagnostics

The card previously carried both `sd_uhs.mo` (old, enabled by `sd_uhs.en`) and
`sd_clock.mo` (new). Both patch the same SD clock registers, so only one may
be installed. The card now has only `sd_clock.mo`, enabled by `sd_clock.en`
with an empty `ML/SETTINGS/sd_clock.en`. Its new `ML/SETTINGS/sd_clock.cfg`
uses the same persisted key as before, `sd.sd_overclock = 1`, which maps to
the 70D's working 160MHz setting. The old module and its `.en/.cfg` are kept
in `backups/card-before-sdclock-customize-20261221-0105/`.

The custom Media page's **SD Frequency** and **Access Mode** rows now call
the core config API to write `sd.sd_overclock` / `sd.sd_access_mode` in the
real module config and save immediately. Previously they only changed local
display state, so the module kept using the last boot-time `.cfg` value.
Both rows display a confirmation that a camera restart is required; values
also refresh from the module config whenever the menu opens.

![SD Frequency really saved as 240MHz; restart notice shown](docs/images/media-sd240-saved.png)

The actual `sd_clock` module's stock **Prefs → SD Overclock** parent now shows
the frequency applied at boot, `… > restart` when the saved choice differs,
and `… SAFE MODE` when Canon has fallen back to 48 MHz. It does not claim that
a faster benchmark is guaranteed: 70D's 160/192/240 presets change bus-clock
registers, but a card or benchmark path may already be the limiting factor.
Source comparison shows the old `sd_uhs` and newer `sd_clock` use the same
70D `sdr_160MHz2` values and hooks.

## Build / verification

```
# in the Linux ARM toolchain container
make -C platform/70D.112 -j$(nproc)     # autoexec.bin + 70D_112.sym + zip
make -C modules/lvgl_ui -j$(nproc)      # build/lvgl_ui.mo
make -C modules/lvgl_ui/host_test && modules/lvgl_ui/host_test/build/host_test out
```

The host test drives the Canon screen: frames20,20a,20b cover icon-row ->
page-row -> first-item focus;21–22b cover the24p/30p picker, selected30p
and the compact four-row RAW page;23–26 cover AUX, MLV Advanced and
Movie Tools. Frame28/28b cover Media with Benchmarks removed;31 covers Back to
the stock simplified menu,32/32b verify its Movie and Modules tabs stay
stock, and33–34 cover White Balance Auto;35–38 cover Japanese/fallback;39–42 cover Shutter
fine-tuning. Frames43–54 cover Screen Scopes/Overlays, Global Draw enum
round-trip, Zebras plus its thresholds/colour/record choice, Focus Peak plus
threshold, Magic Zoom/Ghost/Level, Histogram/type and Waveform/size expansion
and Vectorscope/Spotmeter toggles. Frames55–59 cover Cropmarks ON, the
five custom bitmap choices, the inverted `Show in photo mode` value and
`Show in PLAY mode`; frames60–62 cover REC/STBY notify reading Red Crossout
and writing OFF / REC/STBY. The host stub asserts that those rows reached the
real menu paths with the right integer values or BMP name. It passes (`PASS`) with
`l8 unhandled 0, unused draws 0`; the LVGL heap peak is about79.8 kB on the
64-bit host. The70D build uses a96 kB LVGL pool.

## Functional RAW and overlay wiring

The RAW video choices are no longer all mock:

- On first Canon-screen build the module calls ML's supported
  `menu_set_value_from_script("RAW video", ...)` to set `Aspect ratio = 12`
  (3:2), `Data format = 3` (14-bit lossless), and `Preview = 1` (Real-time).
- Changing **Aspect ratio / Data format / Preview** on the merged RAW page or AUX
  page makes the same real call, mapped to actual ML option indices.
- Toggling **RAW video** calls `menu_set_value_from_script("Movie", "RAW video",
  1/0)`.
- Resolution/fine-tune remains whatever the camera already has (on this card:
  preset 1920 with fine −88 = 1832). Sensor mode and aspect are fixed at the
  locked Open Gate values. The **Frame rate** choice writes `PROP_VIDEO_MODE`
  byte 2 through `prop_request_change_wait`, for 24p or 30p only and only
  while no recording is active. Host tests verify the property bytes; real
  camera switching is still pending.
- The card's saved `ML/SETTINGS/mlv_lite.cfg` was backed up and now contains
  `raw.aspect.ratio = 12`, `raw.preview = 1`, `raw.output_format = 3`
  (alongside the existing enabled=1, fine=−88). This fixes the old 2.67:1
  wide live-view frame immediately at boot.

### Vectorscope: transparent Premiere-style reference

`src/vectorscope.c` draws a transparent, Premiere-style reference instead of
the old opaque white-filled disc. Untouched frame pixels stay visible; only
white guides, hollow color boxes, white labels, sampled pixels and the small
centre reticle are written:

- a white outer circle and a white skin-tone axis from the centre toward the
  gap between the R and Y targets;
- two hollow colored boxes per hue (red, magenta, blue, cyan, green, yellow):
  a large outer target and a smaller inner target. Both squares are tilted so
  their sides follow the radial/tangent directions at their hue angle;
- white lines connect the inner target centres as a hexagon, and large white
  R/M/B/C/G/Y bitmap labels sit between the outer and inner boxes;
- a white centre reticle (short plus and bright dot). The trace is drawn over
  all guides so a hit stays visible; the reticle is redrawn on top;
- sample density remains palette black-to-white, with the existing out-of-gamut
  red ring still visible.

The accepted **CAMERA 1:1 / MlNativeHud** React view uses the same design. Its
`ML OVERLAY → VECTORSCOPE` preview toggle shows a transparent 256×256 scope
at the native overlay position (32,64), with no `VEC` label. The older concept
LiveView is left unchanged. This is built; exact line weight and legibility on
the 70D LCD still need an on-camera look.

## Japanese localization framework

My Menu → Language offers the languages that currently have both a
translation table and glyphs: **English** and **日本語**. Selecting 日本語
immediately re-renders the whole Canon screen in Japanese at runtime. An
unsupported language (if added to the picker later) falls back to English.

- `canon_i18n.c/h` — English-keyed table with binary lookup + `canon_i18n()`;
  English is the fallback. The table is sorted and must stay sorted.
- `canon_menu.c` translates at display time only; the mock state and choice
  matching stay in English.
- `fonts/japanese-chars.txt` + `fonts/MPLUSRounded1c-Medium-subset.ttf` — only the 363
  glyphs used by the Japanese table, generated into the 18/22/28px fonts
  (the sizes the Canon menu uses). Font is M PLUS Rounded 1c Medium, OFL; see
  `fonts/MPLUSRounded1c-OFL.txt`.
- The previous font was the variable Noto Sans JP subset at its default
  **Thin (wght 100)** instance, which made Japanese look much lighter than
  the medium-weight Latin text. It was replaced with the static M PLUS
  Rounded 1c Medium face; the glyph repertoire stays the same. Check the
  refreshed `japanese-mymenu.png` / `japanese-record.png` renders in host tests.
- Japanese strings are a **provisional machine translation** with common
  camera terms hand-corrected; native review is still worthwhile.
- The other 23 stock 70D language names aren't shown in the picker yet:
  each needs its own reviewed table and script-specific font subset. The
  framework itself is language-agnostic.

Localization progress (2026-12-21): the sorted table now has **329 entries**.
All **73 menu labels, 73 help lines and 7 tab titles** have Japanese entries,
as do the shared option names. Added in this pass: the current 24p/30p help,
locked Open Gate 3:2 help, HDR ISO entries, REC/STBY help, shutter
fine-tuning help, and the Customize Menus tags/instruction (`My Menu` →
`マイメニュー`, `Hidden` → `非表示`). The translations use only glyphs already
in the 363-character M PLUS Rounded 1c subset, so no new font would be missing on
camera. Numeric choices/angles/ranges, aspect ratios, card guide proper names
and language names remain untranslated by design; `3:2 Open Gate` stays
English so it fits beside its gray dimensions. Japanese is still a provisional
machine translation; all other 23 stock 70D languages remain future work.
The HUD itself is not localized — `STBY`, `REC`, `RAW`, `MB/s` and `°C` are
abbreviations/symbols shared by both languages.
Host test frames35–38 cover My Menu → Language → 日本語 and the English fallback;
the test also asserts the new `Hidden` and shutter-help translations.

![Japanese My Menu with translated tabs, labels and help](docs/images/japanese-mymenu.png)

![Japanese RAW VIDEO page](docs/images/japanese-record.png)

## Known limits

Exposure, Look, Audio, Media and Movie Tools rows remain mock; no
touch hit-testing for the Canon rows yet (only the existing close-X touch
remains); rows/options
that exceed their width ellipsize.  Closed-choice and action rows use the
right-chevron glyph (FontAwesome angle-right, already in the ML symbol font).
Toggle rows use a hand-rolled shadcn-style switch: a filled 44×26 rounded
track with a 22px round thumb inset 2px. OFF is the muted track with the
thumb on the left; ON slides the thumb right (20px) and makes the track +
value label green. This is native LVGL geometry following shadcn's
track/thumb model, not an import of shadcn's React component.
