# ani3ds

ani-cli for the **New 3DS**: search anime, stream or download episodes with subtitles, entirely on the console (no PC or server needed). Video is decoded by the New 3DS hardware decoder (MVD) and scaled to the screen by the GPU, audio is decoded by ffmpeg on the CPU and played through the DSP.

Uses the same source as ani-cli 5.2 (miruro).

Since 0.3 it has a graphical interface that works like visiting a website: the site's home page sections, search, and a page per anime with its episodes, with covers and backdrops on both screens. The classic text interface is still there (Settings → Interface).

## Graphical interface
- **Home** like the site's: Continue watching (your history), Spotlight, New episodes (sub and dub), Airing now, Upcoming, as rows of covers
- Home shows **Update available** and the version when a newer [GitHub release](https://github.com/affemitwaffe091/ani3ds/releases/latest) exists. After Home loads, the app requests only the response headers once per launch. It stays silent offline and never installs updates automatically.
- **Top screen** shows the focused show: backdrop, cover, title, type, season, episodes, studio, score, status, sub/dub counts, genres and synopsis (the site's lists only carry all of that for Spotlight; for the others the show's page is fetched in the background once you stay on an entry for a moment, which also makes opening it instant)
- 800 px mode (Settings: Top screen) applies to the interface too: twice the detail across, the same layout
- **Search** with the system keyboard, results as a cover grid; like on the site, more results load as you scroll down (24 per page)
- **Anime page**: header with details, synopsis or the selected episode (still picture, title, length, air date, filler, description), episode grid (last watched marked, fillers in orange, ranges of 100 for long shows), sub/dub switch, play button
- Stopping a video selects the unfinished episode and shows its saved time. Finishing an episode selects the next one.
- **History** tab (remove entries) and **Settings** tab (everything from the classic touch settings, plus cover pictures on/off and the interface)
- Touch: tap to select, tap again to open, drag to scroll; or buttons only
- Lightweight: pages load in the background while the screens stay usable; pictures are fetched in the size they are shown (AniList's small covers, about 10 KB each) and decoded on the New 3DS's extra core; before a video plays all of it is freed, so the player has the same video memory as before
- Covers for history entries from older versions are looked up once in the background

## Features
- Search, episode lists, watch history ("continue")
- Sub / dub with UTF-8 subtitles (VTT/SRT/ASS). The shared 3DS font supports different characters by region. Missing glyphs appear as question marks. Subtitle size ranges from 75 to 200%.
- HLS streaming up to 720p (480p by default, optional 720p, including cinema-wide 720p), also with a separate audio track
- Clean picture: the GPU scales the video to the screen with smoothing (no line patterns in dark scenes)
- 720p is shrunk to half size by the hardware decoder and then scaled by the GPU, so even busy 3D CG shows play at full frame rate
- Picture and sound stay in sync: if the decoder can't keep up, it leaves out single frames that nothing else depends on instead of falling behind
- Downloads wait for Wi-Fi to return and reuse committed HLS segments.
- Seeking lands on the keyframe at or just before the target (up to a few seconds early), so the picture starts at once
- Max quality sets the preferred upper limit. Lower-resolution streams can still play when available. The playback panel shows the actual height.
- If a server fails, the next one can continue at the saved position.
- Closing the lid pauses playback (buttons are ignored while it is closed); press A to continue after opening. If the console sleeps, playback reopens at the same spot after waking up
- Uses the free RAM as buffer (about 65 MB: minutes of read-ahead, and jumps back or forward inside it play without downloading again)
- Settings by touch on the bottom screen: sub/dub, subtitles, max quality, top screen 400 or 800 px wide (default 800), subtitle size reset
- 800 px mode: the New 3DS wide mode, twice the pixels across
- Episode menu after playback: next, replay, previous, choose episode
- The graphical player shows the battery, source resolution, display frame rate and buffered seconds. The classic player retains its detailed status view.

## Offline downloads

### Downloading with the lid closed

Start a download and wait for **You can close the lid** on the Downloads tab.
Keep Ani3DS running in the foreground. With the lid closed the app turns off
both backlights and stops drawing, while Wi-Fi and the CPU stay awake.
This uses more battery than sleep. Pressing HOME or quitting suspends or
stops the app. Playback retains the usual sleep behavior.

When the entire queue finishes successfully the notification LED gives one
green pulse with the lid open, or repeats approximately every 2.5 seconds
with the lid closed until you reopen it. The MCU handles the pattern while
the system returns to normal sleep; the app does not keep the CPU awake.
A pause, cancellation, disconnected Wi-Fi or failed queue does not trigger
a success flash. At one battery bar or less without an adapter the app
allows sleep and skips the alert. **Closed-lid downloads** and
**Completion LED** can be turned off separately in Settings.

### Packed downloads (DL5)

New finite, unencrypted MPEG-TS HLS downloads use a single media file for
muxed streams or one video and one audio file for split streams. Network
workers keep downloading concurrently, but a dedicated writer serializes
SD writes. Each worker uses a bounded 2 MiB buffer; unusually large segments
spill to a temporary file. The compact, checksummed journal records verified
segment offsets and sizes; local HLS byte ranges retain playback and seeking.
Existing DL1–DL4 files and partials remain supported, and fMP4/AAC-resource
playlists retain the existing file-based path. The app never re-encodes the video.
The journal is flushed in batches of 16 and on pause/exit. After an interrupted
write, unjournaled tail data is overwritten on resumption.

### Queue and playback

Packed SD write or close failures automatically retry up to three times after a 10-second delay, retaining committed segments. The countdown is cancellable and downloads can continue with the lid closed. HLS segment HTTP 429 responses stop the workers; a known Retry-After of up to five minutes is respected, otherwise manual retry is required and the queue pauses rather than moving to the next episode.

Partial HLS downloads use a compact manifest-bound resume index. On resumption, Ani3DS reads directory entries in batches and matches saved sizes; missing, changed-size or unindexed files are checked or fetched again. The index is saved after the transfer workers stop, so an interrupted index write cannot make an incomplete file appear complete. Renewed CDN URLs still require the existing media sample checks.

- Tap **Download** on the episode page to choose one episode or all remaining episodes (with confirmation). **X** scans subtitle availability and **Y** opens episode details, as before.
- Browse while downloads run. The **Downloads** tab shows the queue, completed episodes, progress, size and current transfer speed. Press A to play a saved episode or retry a failed entry; Y deletes/cancels with confirmation. X or the Pause/Resume button pauses or resumes the queue.
- Set download quality independently to 480p (default) or 720p. Select 1–9 simultaneous transfers (default 4) and Normal or Eco power. Older 360p preferences and pending requests move to 480p. Saved video files keep their original resolution. Normal spreads transfers over the application core and the additional New 3DS core; Eco uses the application core.
- The queue and your pause choice survive a restart. Downloads pause before playback, resume when browsing again, and wait without Wi-Fi. On restart, completed HLS resources are reused when the manifest matches. Renewed CDN URLs are compared against a canonical playlist identity and cached samples; a changed manifest restarts safely rather than mixing encodings.
- Finite unencrypted HLS with muxed or separate audio/video is stored locally (MPEG-TS, supported AAC and whole fMP4 resources). Other formats, including unsupported playlist tags, use the existing lossless MP4 remux fallback. That fallback restarts an unfinished episode instead of resuming individual segments.
- Green dots identify downloaded episodes; orange dots identify queued episodes. New downloads save available subtitles and AniSkip timestamps. Offline playback reads both from the SD card. Older files without timestamps still play.
- Saved episodes are grouped by title and language, then sorted by episode number. The top screen shows the last saved position for an unfinished episode. Press **X** during offline playback or tap **Next** to play the next consecutive numbered episode in the same language and audio mode. If it is missing, the current video continues.
- HLS downloads that cannot use packed TS storage use the file-based cache; grouped caches keep at most 32 resources per folder. Older flat caches remain readable and resumable. The library validates saved media and indexes before playback. Temporary playlist request failures preserve completed segments for retry.
- Saved files and the queue live in `sdmc:/3ds/ani3ds/downloads/`. Legacy saved MP4 episodes remain supported. The library/queue limit is 256 entries and the per-episode safety limit is about 2 GiB.

The download manager retains 48 KiB TCP receive buffers (32 KiB fallback), 32 KiB send buffers and a 4 MiB socket-service pool (2 MiB fallback). The existing MP4 fallback retains its tested HLS prefetch policy. Download-specific socket settings do not change the streaming player.

Feature reference: [Miruro3DS](https://github.com/anon-uk/Miruro3DS) by anon-uk. Ani3DS implements its own queue, playlist cache, media validation and graphical controls. Socket tuning was inspired by [SpeedyFTP](https://github.com/Octoblimp/SpeedyFTP).

## Touch player

In the graphical interface, tap the timeline or drag to preview a time. Release to seek once. Playback restarts near a keyframe. The five buttons below the timeline stop playback, skip back 10 seconds, pause or resume, skip forward 10 seconds and play the next episode.

- Tap **CC** to toggle soft subtitles. The adjacent button cycles through **Low**, **Lift** and **Top**. Use **Lift** to clear captions embedded in the video.
- Tap **−** or **+** to adjust subtitle size and volume. Tap the value to reset it to 100%.
- Tap **400 px** or **800 px** to change the top screen width and reopen near the same position.
- Press **SELECT** to switch off the lower screen. The first tap wakes it without activating a control.

### AniSkip

The graphical player marks the opening (**OP**, gold) and ending (**ED**, blue) on the timeline. Tap **Skip OFF** at the top right to turn on automatic skipping. Tap **Skip ON** to turn it off. This preference starts off and is saved when playback closes. Markers stay visible in both modes.

The player looks up the MyAnimeList ID and episode number on [AniSkip](https://aniskip.com/) while it finds stream servers, even with automatic skipping off. Missing timings, unavailable service, non-integer episodes and incompatible runtimes leave playback unchanged. A skipped section can be replayed by rewinding. Like manual seeks, jumps can land a few seconds early on a keyframe. Credits that end before a final scene use the end of the marked section as the target.

## Controls
**Graphical interface:** D-pad / Circle Pad move, A open, B back, L / R switch tabs, X search, Y refresh (Home) / remove (History), START exit; touch works everywhere

**Anime page:** A play the selected episode, X scan subtitles, Y synopsis / episode, L / R previous / next 100 episodes, tap SUB / DUB to switch, tap Download to queue episodes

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
- `history.txt` holds watch history keyed by AniList ID, `covers.txt` holds cover URLs, and `config.txt` holds app preferences.
- **Settings → Debug logging** is off by default. Turning it on writes decode timings, A/V sync, network details, storage errors, and stream URLs to `log.txt`. Logs may contain temporary signed URLs; redact them before sharing. A new log starts each time logging is enabled or the app starts with logging on.
- `nol2` (empty file): run with the New 3DS L2 cache off

## Building

Before publishing a release, set `VERSION` in `src/app.h` to the release number and use the matching GitHub tag. Increment the CIA RemasterVersion in `3ds/ani3ds.rsf` for upgrades. The Home notice compares numeric versions against GitHub’s latest release.

Needs devkitARM + libctru, citro2d/citro3d, the 3DS portlibs (curl, mbedtls, zlib, libjpeg-turbo, libpng), makerom (Project_CTR), bannertool and a CA bundle; the paths are set at the top of the `Makefile`.

ffmpeg 5.1 for the 3DS: copy `deps/ffmpeg/pbnet.c` into `libavformat/` of the ffmpeg source and run `deps/build-ffmpeg.sh` (adjust its paths). It adds a curl-backed http/https protocol (`pbnet`). Rebuild older FFmpeg libraries to enable the MP4 muxer and AAC bitstream filter required for the download fallback.

```
make            # build/ani3ds.cia and build/ani3ds.3dsx
make linux-test # host regression tests and scraper test executables
```

### GitHub Actions

The build workflow compiles host tests and cross-compiles the player with devkitPro's Linux container, FFmpeg pinned to commit `aea5ffd1d2d6d67f2557e38e9e7746b850f8f4bc` with the repository's custom HTTP protocol, makerom and bannertool. Open **Actions → Ani3DS build and tests**, select a successful run, and download the `ani3ds-<commit SHA>` artifact. It includes the CIA file, its checksum and toolchain package versions. The CIA is required for hardware video decoding.

The workflow uses the container's Mozilla-based CA certificate bundle instead of a local NetSurf checkout. The container tag tracks devkitPro updates; build package versions are recorded for diagnostics. A successful build does not replace hardware testing.

## Layout
- `src/` app: `main3ds.c` (settings, history, playback, classic interface), `gui.c` (graphical interface), `gx.c` (drawing, system font), `img.c` (picture downloads and decoding), scraper, network, subtitles, overlay; `js.c` reads the data miruro's pages embed
- `vp/` video player (ffmpeg demux, MVD video, GPU display with citro2d, NDSP audio, A/V sync)
- `3ds/` RSF, icon, banner
- `test/` test and measurement scripts (fingerprint comparison against a PC decode)
- `dev/patches/` the scripted edits made during development (history only)

## Credits

- [SpeedyFTP](https://github.com/Octoblimp/SpeedyFTP) (Octoblimp) inspired the 3DS socket-buffer and socket-pool tuning.

- [Miruro3DS](https://github.com/anon-uk/Miruro3DS) inspired the touch controls, resume display and subtitle improvements.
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
