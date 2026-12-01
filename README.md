# ani3ds

ani-cli for the **New 3DS**: search anime, pick an episode and stream it, with subtitles, entirely on the console (no PC or server needed). Video is decoded by the New 3DS hardware decoder (MVD) and scaled to the screen by the GPU, audio is decoded by ffmpeg on the CPU and played through the DSP.

Uses the same source as ani-cli 5.2 (miruro).

Since 0.3 it has a graphical interface that works like visiting miruro.cx: the site's home page sections, search, and a page per anime with its episodes, with covers and backdrops on both screens. The classic text interface is still there (Settings → Interface).

## Graphical interface
- **Home** like the site's: Continue watching (your history), Spotlight, New episodes (sub and dub), Airing now, Upcoming, as rows of covers
- **Top screen** shows the focused show: backdrop, cover, title, type, season, episodes, studio, score, status, sub/dub counts, genres and synopsis (the site's lists only carry all of that for Spotlight; for the others the show's page is fetched in the background once you stay on an entry for a moment, which also makes opening it instant)
- 800 px mode (Settings: Top screen) applies to the interface too: twice the detail across, the same layout
- **Search** with the system keyboard, results as a cover grid; like on the site, more results load as you scroll down (24 per page)
- **Anime page**: header with details, synopsis or the selected episode (still picture, title, length, air date, filler, description), episode grid (last watched marked, fillers in orange, ranges of 100 for long shows), sub/dub switch, play button
- After an episode you are back on its page with the next one selected
- **History** tab (remove entries) and **Settings** tab (everything from the classic touch settings, plus cover pictures on/off and the interface)
- Touch: tap to select, tap again to open, drag to scroll; or buttons only
- Lightweight: pages load in the background while the screens stay usable; pictures are fetched in the size they are shown (AniList's small covers, about 10 KB each) and decoded on the New 3DS's extra core; before a video plays all of it is freed, so the player has the same video memory as before
- Covers for history entries from older versions are looked up once in the background

## Features
- Search, episode lists, watch history ("continue")
- Sub / dub, subtitles (VTT/SRT/ASS) drawn on the video, size adjustable from 75 to 200 % (smoothed when enlarged)
- HLS streaming up to 720p (pick 480p or 720p as the maximum, cinema-wide 720p like 1690x720 included), also with a separate audio track
- Clean picture: the GPU scales the video to the screen with smoothing (no line patterns in dark scenes)
- 720p is shrunk to half size by the hardware decoder and then scaled by the GPU, so even busy 3D CG shows play at full frame rate
- Picture and sound stay in sync: if the decoder can't keep up, it leaves out single frames that nothing else depends on instead of falling behind
- Survives short Wi-Fi drops: downloads wait for the connection and resume where they broke off
- Seeking lands on the keyframe at or just before the target (up to a few seconds early), so the picture starts at once
- Checks the servers of an episode and plays one that has a stream up to the chosen maximum; if it fails, the next one (continuing at the same spot)
- Closing the lid pauses playback (buttons are ignored while it is closed); press A to continue after opening. If the console sleeps, playback reopens at the same spot after waking up
- Uses the free RAM as buffer (about 65 MB: minutes of read-ahead, and jumps back or forward inside it play without downloading again)
- Settings by touch on the bottom screen: sub/dub, subtitles, subtitle language (English or Spanish), subtitle source (stream provider or SubDL), max quality, top screen 400 or 800 px wide (default 800), subtitle size reset, configurable miruro-compatible server (select **Server** and tap **Edit** or press A to enter its URL with the 3DS keyboard; it is saved in `config.txt`). SubDL requires a personal API key ([get one from SubDL](https://subdl.com/panel/api)), entered on the console in the **SubDL API key** setting; it is stored unencrypted in `config.txt` on the SD card.
- 800 px mode: the New 3DS wide mode, twice the pixels across
- Episode menu after playback: next, replay, previous, choose episode
- Bottom screen: playback status and a frame counter (frames drawn / new pictures / decoded per second)

## Controls
**Graphical interface:** D-pad / Circle Pad move, A open, B back, L / R switch tabs, X search, Y refresh (Home) / remove (History), START exit; touch works everywhere

**Anime page:** A play the selected episode, Y synopsis / episode, L / R previous / next 100 episodes, tap SUB / DUB to switch

**Classic interface (home):** A continue, X search (scroll past the last result for more), Y remove from history; settings: tap them on the bottom screen

**Playback:** A pause, B stop, Left/Right 10 s, L/R 1 min (presses add up and jump together 1 s after the last one), START go to a minute (number keyboard), Y subtitles, D-pad up/down subtitle size, X next episode, ZL/ZR volume (25 % steps up to 400 % for quiet videos, remembered), SELECT bottom screen off / on (back on when you return to the menus); tap subtitles / screen width (reopens at the same spot)

**Everywhere else:** SELECT switches between the graphical and the classic interface

## Requirements
- New 3DS / New 2DS XL (the MVD hardware decoder does not exist on the old models)
- Install as **CIA** (a .3dsx cannot use the `mvd:STD` service)
- Wi-Fi with roughly 2-3 Mbit/s for 720p
- 480p and 720p play smoothly, also heavy 3D CG shows, in 400 and 800 px mode

## Install with FBI
In FBI, open **Remote Install → Scan QR Code** and scan this code. It always installs the CIA from the latest release.

<img src="3ds/fbi-qr.png" alt="QR code: latest ani3ds.cia" width="200">

Or download `ani3ds.cia` from [Releases](https://github.com/affemitwaffe091/ani3ds/releases/latest) and install it manually.

## Limits
- 1080p-only streams cannot play (the MVD system module crashes on 1080p); servers that only have 1080p are skipped
- The app refuses streams larger than 1920x720

## Files on the SD card (`sdmc:/3ds/ani3ds/`)
- `history.txt` (keyed on AniList ids like ani-cli; entries from 0.1.x are converted when you open them), `covers.txt` (the history's cover pictures, kept apart so `history.txt` keeps its format), `config.txt` (mode, subtitles, `sublang=en|es`, `subsource=stream|subdl`, `subdl_key=`, `maxq=`, `wide=`, `subsize=`, `server=`, `ui=gui|text`, `pics=`, `vol=`), `log.txt` (links in it are shortened to host and file name, so a shared log contains no working stream link)
- `debug` (empty file): verbose player log (decode times, A/V sync, network) with full links, for testing
- `nol2` (empty file): run with the New 3DS L2 cache off

## Building
Needs devkitARM + libctru, citro2d/citro3d, the 3DS portlibs (curl, mbedtls, zlib, libjpeg-turbo, libpng), makerom (Project_CTR), bannertool and a CA bundle; the paths are set at the top of the `Makefile`.

ffmpeg 5.1 for the 3DS: copy `deps/ffmpeg/pbnet.c` into `libavformat/` of the ffmpeg source and run `deps/build-ffmpeg.sh` (adjust its paths). It adds a curl-backed http/https protocol (`pbnet`).

```
make            # build/ani3ds.cia and build/ani3ds.3dsx
make linux-test # host builds of the scraper tests (build/t, build/th: home page and show details, build/ts: search pages)
```

## Layout
- `src/` app: `main3ds.c` (settings, history, playback, classic interface), `gui.c` (graphical interface), `gx.c` (drawing, system font), `img.c` (picture downloads and decoding), scraper, network, subtitles, overlay; `js.c` reads the data miruro's pages embed
- `vp/` video player (ffmpeg demux, MVD video, GPU display with citro2d, NDSP audio, A/V sync)
- `3ds/` RSF, icon, banner
- `test/` test and measurement scripts (fingerprint comparison against a PC decode)
- `dev/patches/` the scripted edits made during development (history only)

## Credits
- [ani-cli](https://github.com/pystardust/ani-cli) for the scraping flow
- [FourthTube](https://github.com/erievs/FourthTube) for the MVD setup and RSF
- [Video player for 3DS](https://github.com/Core-2-Extreme/Video_player_for_3DS) (Core-2-Extreme) for the MVD output handling that makes H.264 with B-frames play smoothly, and the GPU display (full-size decode, scaled by the GPU)

## Disclaimer
Content comes from external sites that ani3ds is not affiliated with; use it at your own risk and according to your local laws. See the full [Disclaimer](./disclaimer.md).

## License
ani3ds is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. See [LICENSE](LICENSE).

It builds on GPL-3.0 projects (ani-cli, FourthTube, Video player for 3DS), so changed versions and forks have to stay under the GPL too, with their source available.

The CIA includes these libraries under their own licenses:
- [FFmpeg](https://ffmpeg.org) 5.1 (LGPL 2.1 or later), built without GPL-only parts; `deps/` has the build script and the added `pbnet` protocol
- [libctru](https://github.com/devkitPro/libctru), [citro3d](https://github.com/devkitPro/citro3d), [citro2d](https://github.com/devkitPro/citro2d) (zlib License)
- [libjpeg-turbo](https://libjpeg-turbo.org) (IJG License, BSD-3-Clause, zlib License)
- [libpng](http://www.libpng.org/pub/png/libpng.html) (PNG Reference Library License v2)
- [curl](https://curl.se) (curl License)
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (Apache 2.0)
- [zlib](https://zlib.net) (zlib License)
- the CA certificate bundle from [NetSurf](https://www.netsurf-browser.org), based on Mozilla's CA list (MPL 2.0)
