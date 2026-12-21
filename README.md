# Magic Lantern Video OS for Canon EOS 70D

This is a work-in-progress Magic Lantern fork for the **Canon EOS 70D**
(firmware 1.1.2). It adds a Canon-style, seven-tab LVGL settings menu and
connects the monitoring controls to real Magic Lantern settings.

## Why this project exists

**Inspired by the Canon EOS R5 C, this is a “hybrid” camera project.** Stills
stay on **stock Canon firmware**, while video uses **Magic Lantern RAW Video
(MLV)**. It does not replace Canon's still capture or firmware. The Video OS
menu and its focus hierarchy take the **R5 C video menu** as their reference.

The **EOS 70D** was chosen as the first test camera because it was the only
established Magic Lantern RAW-video camera with **phase-detect autofocus
(PDAF / Dual Pixel CMOS AF) during recording** — a strong basis for a compact
hybrid rig. It is not the only ML camera with *any* autofocus in RAW today:
2026 experimental projects add contrast AF to the 5D Mark III and EOS M, but
those are unfinished third-party modules/forks outside this stable baseline.
To work around Magic Lantern RAW's limitations, the readout is **locked to
native 3×3 full-width Open Gate 3:2 at 1832×1222**. **14-bit lossless** is the
recommended production target for **B or C camera** work; the Data format
selector remains available for experiments. Unstable alternative readouts and
resolution experiments are not exposed. **Sustained-recording stability is
not yet verified** — no sufficiently long full-resolution take has been
recorded. The ML menu's green/amber write-speed colour is only a predictive
estimate, not proof of stable recording.

## SD cards tested on the 70D

The project's test camera has been used with these cards:

- **SanDisk Extreme Pro**
- **Lexar Professional 1067X** (UHS) — tested and confirmed working
- **Samsung EVO**
- **Samsung PRO Plus**

This is the card set exercised during on-camera testing, not a guarantee for
every capacity, revision or seller variant. Exact capacities and separate
throughput results are not recorded here yet.

Owner's field note: most UHS cards work, but UHS cards are more expensive.
That is practical guidance from testing, not a compatibility guarantee for
every UHS card.

> **Paused WIP snapshot — 2026-12-20.** This is not release-ready.
> The menu works, but LiveView cropmark drawing is still intermittent.
> See [Known bugs](#known-bugs).

Pause tag: `wip-70d-20261220`

Prototype: [muen-dev/magiclantern-video-os-design](https://github.com/muen-dev/magiclantern-video-os-design)

Detailed build notes: [CANON-VIDEO-MENU.md](CANON-VIDEO-MENU.md)

## Screenshots

### Cropmark guides — rendered preview

![Five Video OS cropmark guides](docs/images/cropmarks-preview.png)

Composite of the five actual 720×480 BMPs over a test frame. **This is a
preview, not a camera capture.** Academy, Cinemascope, Square, Vertical and
Widescreen all use a plain 2px red frame plus a 90% safe frame rendered as a
25% red dither.

### Tab-row focus — LVGL host-test render

![Top-level tab row active](docs/images/tab-focus-top.png)

Only one tab row looks active. Changing a top-level tab leaves the page
numbers neutral, keeps a quiet grey underline under the current page, and
makes the active icon an orange pill. Changing a page (shown in the Marker
picker below) makes that number and underline orange and turns the parent
icon into a grey pill. Navigation has three levels: Down moves from the icon
row to the numbered page row, and another Down reveals the orange item
outline on the first setting. Up from the first setting returns to the page
row, and another Up returns to the icon row. Left/Right changes top tabs on
the icon row and pages on the numbered row.

![Item outline revealed by Down](docs/images/row-focus-after-down.png)

### Merged RAW VIDEO page — LVGL host-test render

![Merged RAW page compact layout](docs/images/raw-video-merged-bottom.png)

Recording now has one compact four-row RAW VIDEO page: **RAW video** switch
as row1, then locked **Aspect ratio 3:2 Open Gate** with gray **1832 × 1222**,
**Frame rate** with 24p/30p choices, and **Data format**. The separate Frame,
Resolution, Quality and Sensor Mode rows were removed.

### Media — unwired custom Benchmark rows removed

![Media page with only Playback, SD Frequency and Access Mode](docs/images/media-no-benchmarks.png)

The custom UI's Benchmarks toggle and three actions were removed because they
only changed local state and never launched the benchmark. They did not
remove Magic Lantern's real benchmark module: `ML/modules/bench.mo` is on the
card together with `ML/SETTINGS/bench.en`, and the stock simplified menu's
**Modules** tab can now be reached to check/manage it. Media in the custom
Video OS shows only Playback, SD Frequency and Access Mode.

### Simplified ML menu — every stock tab stays reachable

![Stock Movie tab rendered by the simplified LVGL menu](docs/images/simplified-movie-tab.png)

![Stock Modules tab rendered by the simplified LVGL menu](docs/images/simplified-modules-tab.png)

After Back hands over from Video OS, the simplified menu is fully browsable.
Its Movie, Modules and later tabs remain stock ML instead of snapping back
to Video OS. Close the settings menu and press MENU again to reopen Video OS.
This lets you inspect module load state on the Modules tab.

### Marker picker — LVGL host-test render

![Marker picker](docs/images/marker-picker.png)

`Screen → CROPMARKS → Marker`. The menu shows friendly names and gray ratios,
with no `.bmp` extension. The files behind them are still
`Academy.bmp`, `Cinemascope.bmp`, `Square.bmp`, `Vertical.bmp` and
`Widescreen.bmp`.

### Shutter fine-tuning — LVGL host-test render

![Shutter fine-tuning](docs/images/shutter-fine-tuning.png)

Shutter fine-tuning now sits directly under **Shutter** on the Exposure tab.
Left/Right changes the real ML timer trim; the value shows the resulting
shutter speed instead of a raw offset. The host stub uses the 70D's 1/50
timer at 24p: +2 steps reads 1/49.9 (shown), +3 reads 1/49.8, and about +37
steps reaches 1/48.0 — the shutter the 70D cannot select directly.
**This is a host-test render; camera verification is still pending.**

### Screen overlays — LVGL host-test render

![Overlay controls](docs/images/screen-overlays.png)

The Screen tab exposes real ML overlay switches. Overlays, scopes and
REC/STBY notify are wired to their ML settings; this page is the entry point
for the monitoring stack.

### Vectorscope — accepted design prototype

![Vectorscope design](docs/images/vectorscope-prototype.png)

Premiere-style vectorscope design used by the prototype and
`src/vectorscope.c`: white outer circle and skin-tone axis, six hue targets
with paired outer/inner tilted boxes, white target polygon, labels, and a
centre crosshair. **This image is a prototype render**, not a native
always-on camera HUD capture.

## What this branch adds

- **Canon-style LVGL menu** with seven tabs: Exposure, Look, Recording /
  Media Setup, Audio, Screen, Media & Playback, and My Menu.
- **Two-level tab focus**: the top icon row and the numbered page row never
  both look active. Changing a top-level tab leaves page numbers neutral with
  a grey underline under the current page (orange icon pill); changing a page
  makes the number orange with underline and turns the parent icon grey.
No item focus border appears on open or after changing tab/page. Down moves
  from the icon row to the numbered page row, then again to the first setting;
  that second Down reveals the orange outline around the current row. Up from
  the first setting returns to the page row, and another Up returns to the
  icon row. Left/Right switches top tabs on the icon row and pages on the
  numbered row.
- **Real ML wiring** for:
  - Global Draw;
  - Zebras, over/under thresholds, colour space and when-recording;
  - Focus Peaking + threshold, Magic Zoom, Ghost image, Level Indicator and
    False color;
  - Histogram + type, Waveform + size, Vectorscope and Spotmeter;
  - Shutter fine-tuning under Shutter (real ML timer trim; displays the
    resulting shutter speed, e.g. 1/50.0 → 1/49.9 at +2 steps on 24p);
  - Cropmarks master, Marker choice, Show in photo mode and Show in PLAY mode;
  - REC/STBY notify (`OFF`, Red Crossout, REC/STBY).
- **Five custom cropmark BMPs** in `data/cropmks_videoos/`:
  - `Academy.bmp` — 1.37:1, 527×384
  - `Cinemascope.bmp` — 2.39:1, 720×301
  - `Square.bmp` — 1:1, 384×384
  - `Vertical.bmp` — 9:16, 216×384
  - `Widescreen.bmp` — 16:9, 683×384
- **Cropmark generator**: `tools/make_videoos_cropmarks.py`. The guides are
  plain red rectangles with one 90% safe frame in red 25% dither. They are
  centred in the HUD-safe band y48..431 so the full box stays visible between
  ML's top and bottom strips.
- **Stock ML stock cropmark cleanup**: the five stock photo-oriented BMPs were
  removed from the card and the Marker picker now lists only the five Video
  OS guides.

The cropmark BMPs are display-only. They never burn into recorded video.
Because ML's 8-bit BMP path supports binary transparency only, the 25%
opacity is approximated by a periodic red dither, not real alpha blending.

## Status

### Working / wired to ML

- Screen overlay and scope settings.
- Cropmark engine settings and the custom BMP pack.
- REC/STBY notify setting.
- Shutter fine-tuning timer trim, with resulting-shutter readout.
- Premiere-style vectorscope code and its prototype design.
- Host LVGL menu tests (`modules/lvgl_ui/host_test`), including cropmark
  picker names and settings writes.

### Presentation-only / not yet wired

- Exposure, Look, Audio, Media & Playback and Movie Tools rows outside the
  listed monitoring controls remain prototype/presentation state. Use the
  stock ML menus for those settings.
- Data format makes real MLV Lite writes. Frame rate writes Canon
  `PROP_VIDEO_MODE` for 24p/30p and is host-tested but awaits camera
  verification. Aspect ratio is locked read-only to Open Gate 3:2.

### Not implemented

- **Native always-on 70D HUD.** The new
  `src/videoos_hud_70d.c` is now linked into the candidate autoexec: a real
  top strip with continuous white ML VU bars and an orange/red square peak
  marker, STBY/REC + `HH:MM:SS`, RAW, live EFIC Celsius, and MLV Lite's
  predicted write rate with its green/amber fit colour. The stock bottom bar
  remains; the touch gear and bottom strip are still outstanding. See
  [LIVEVIEW-HUD-70D.md](LIVEVIEW-HUD-70D.md).
- **Customize Menus stays in the LVGL renderer.** Prefs → Customize Menus uses
  the same dark menu with green `My Menu` and red `Hidden` tags instead of
  dropping to the old ML/orange renderer. The card carries only the current
  `sd_clock.mo` overclock module (old `sd_uhs.mo` removed). The Video OS
  Media page's SD Frequency and Access Mode rows write the real module
  settings; restart the camera to apply them. The stock `sd_clock` menu shows
  the frequency applied at boot, restart-pending state, or safe mode.
- **Localization:** English and 日本語 switch at runtime on the Canon-style
  menu. All 73 labels, 73 help lines and 7 tab titles currently have Japanese
  entries; numeric options and proper names stay as-is. The HUD status tokens
  are language-independent symbols/abbreviations.
- External-monitor/HDMI cropmark geometry has not been validated.
- No ready-to-flash installer or release archive is attached to this repo.

## Known bugs

### Current blocker — intermittent LiveView cropmark drawing

Observed on the 70D after the latest install:

- cropmarks sometimes do **not** appear until the shutter is half-pressed
  once;
- sometimes only some lines are painted — the full rectangle or the safe
  frame may be incomplete.

This persisted after the menu lookup fix, boot-time redraw request, thicker
2px dither and HUD-safe inset geometry. It is an intermittent LiveView
draw/refresh problem and the root cause has not yet been isolated. Treat
cropmarks as experimental until this is fixed.

### Fixes already in the tree

- The stock ML cropmark entry renamed itself to `Bitmap (n/N)`, which broke
  the custom menu's name lookup and left the picker stuck on Academy. The
  entry now keeps the stable name `Bitmap`.
- The cropmark task starts with `crop_dirty = 0`; a redraw is now requested
  after the directory scan so the first bitmap can appear at boot.
- Original full-frame guides had their top/bottom lines under ML's HUD
  strips. All guides are now inset into the visible HUD-safe area while
  preserving their ratios.
- The simplified LVGL ML menu's top-right X sent the 70D touch tap through
  Q/BACK into the first row instead of exiting. Q/BACK at its top level now
  calls `gui_stop_menu()`; submenus and help still go back one level.
- Selecting the simplified menu's stock **Movie** or **Modules** tab no
  longer snaps back into Video OS. The home screen is latched only on a
  fresh menu open; Back hands over fully, so benchmark/module settings can
  be inspected. Close and reopen the menu to return to Video OS.
- Conditional child rows (Marker, Zebra tuning, etc.) no longer get an
  extra 16px label indent. All page labels now share the same left edge and
  the value column stays aligned.
- Safe-frame dither was too faint at 1px; it is now 2px wide at the same
  nominal 25% coverage.

### Other limitations

- The five guides are scaled into the HUD-safe band and are therefore not
  the exact full recorded pixel extent. They are framing guides only.
- `crop.enable=1` and Global Draw must be on for cropmarks to draw.
- A half-shutter temporarily clears overlays by design; distinguish that
  from the current "half-press makes it appear" bug.
- Only the 70D.112 target has been built and camera-tested; do not use this
  tree for another camera model without a separate build and validation.
- The working tree includes development-only experiments and stock modules;
  they are not all part of the Video OS menu.

## Repository guide

| Path | Purpose |
|---|---|
| [modules/lvgl_ui/](modules/lvgl_ui/) | Canon-style LVGL menu, menu data, i18n, host tests |
| [src/vectorscope.c](src/vectorscope.c) | Vectorscope renderer |
| [src/cropmarks.c](src/cropmarks.c) | Stock bitmap cropmark engine plus fixes |
| [data/cropmks_videoos/](data/cropmks_videoos/) | Five 720×480 palette-indexed BMP guides |
| [tools/make_videoos_cropmarks.py](tools/make_videoos_cropmarks.py) | Reproducible cropmark generator |
| [CANON-VIDEO-MENU.md](CANON-VIDEO-MENU.md) | Exact wiring, settings keys, addresses and test notes |
| [docs/images/](docs/images/) | Screenshots and previews used above |

## Testing

The LVGL host test renders every menu page to 720×480 PPMs and asserts the
settings writes. Build/run it from the module's `host_test` directory:

```sh
make -j4
./build/host_test out
```

The last host run passed (`PASS`) with no unhandled l8 pixels or unused draws.
That does not cover the LiveView refresh bug above — that requires camera
testing.

On a prepared 70D card the relevant pieces are `autoexec.bin`,
`ML/modules/lvgl_ui.mo`, `ML/modules/70D_112.sym` and the five
`ML/cropmks/*.bmp` files. The card used for the pause test has
`crop.enable=1`, `crop.movieonly=1`, `crop.index=0` (Academy).

## Credit and licence

Magic Lantern is an independent, GPL-licensed open framework that runs
alongside Canon firmware. This fork keeps the original ML authors' notices
and GPL-2.0 licensing. Upstream project: [Magic Lantern](https://magiclantern.fm/).
