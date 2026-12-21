Magic Lantern
=============

> **EOS 70D Video OS fork — branch `video-os-canon-menu`**
>
> This is a work-in-progress Magic Lantern fork for the Canon EOS 70D. It adds
> the seven-tab Canon-style LVGL menu and wires the overlays, scopes, cropmark
> engine and REC/STBY notify to real ML settings. It also includes the five
> Video OS cropmark BMPs and their generator. See
> [CANON-VIDEO-MENU.md](CANON-VIDEO-MENU.md) for the full build/status notes.
>
> **Paused 2026-12-20 (not release-ready).** The installed cropmark build still
> has an intermittent LiveView presentation problem: a half-press is sometimes
> needed before the first draw, and occasionally not all rectangle/safe-frame
> lines are painted. The menu wiring and pixels are otherwise in place; this
> needs a follow-up display-layer fix before calling it stable.

Magic Lantern (ML) is a software enhancement that offers increased
functionality to the excellent Canon DSLR cameras.
  
It's an open framework, licensed under GPL, for developing extensions to the
official firmware.

Magic Lantern is not a *hack*, or a modified firmware, **it is an
independent program that runs alongside Canon's own software**. 
Each time you start your camera, Magic Lantern is loaded from your memory
card. Our only modification was to enable the ability to run software
from the memory card.

ML is being developed by photo and video enthusiasts, adding
functionality such as: HDR images and video, timelapse, motion
detection, focus assist tools, manual audio controls much more.

For more details on Magic Lantern please see [http://www.magiclantern.fm/](http://www.magiclantern.fm/)

There is a sibling repo for our patched version of Qemu that adds support
for emulating camera ROMs. This allows testing without access to a physical
camera, and automating tests across a suite of cameras.  
https://github.com/reticulatedpines/qemu-eos  
https://github.com/reticulatedpines/qemu-eos/tree/qemu-eos-v4.2.1 (current ML team supported branch)
