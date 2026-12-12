# Changelog

## 0.4.0

### Offline downloads and download manager
- Download a selected episode or queue all remaining episodes with confirmation. Browse while downloads run, and manage queued and saved episodes in the Downloads tab.
- Persistent queue and pause state; pause, resume, retry and cancel individual entries, with progress, byte count and smoothed transfer speed. Episode pages mark queued and saved episodes.
- Independent 480p/720p download quality; 1–9 parallel transfers (four by default), with Normal and Eco CPU modes.
- Resumable finite, unencrypted HLS downloads, including muxed and split audio/video, with compatibility for supported AAC and fMP4 resources. Other supported streams use lossless MP4 remuxing; the fallback does not resume partial MP4 files.
- Packed DL5 storage: one media file for muxed TS streams or one video and one audio file for split TS streams. A dedicated SD writer and bounded RAM buffers reduce file creation, directory operations and SD contention. Byte-range playlists retain playback order and seeking without re-encoding.
- Compact checksummed journal recovers committed packed segments after interruption. Existing file-based caches use a manifest-bound resume index, batched directory checks and bounded-size folders. Old saved MP4 and DL1–DL4 files remain supported.
- Safely verify cached samples when signed stream URLs change; restart an incompatible manifest instead of mixing media.
- Automatic recovery from packed write/close failures: ten-second countdown, up to three retries, and detailed operation/errno logging. HTTP 429 segment responses stop transfers and honor a known Retry-After up to five minutes; otherwise the queue pauses for manual intervention. Site-level 429 errors also pause the queue when reported.
- Download-specific socket tuning, larger socket pool with fallback, and reduced redundant filesystem checks. Actual speeds vary by provider, network and card.
- Continue downloads with the lid closed while Ani3DS stays in the foreground. Both backlights switch off; normal sleep resumes at completion. Optional green notification LED pulses every 2.5 seconds with the lid closed until reopened (one pulse with the lid open). Low battery protection; both options are configurable.
- Offline playback through the same hardware player, including subtitles, saved positions, AniSkip timings, seeking and next consecutive downloaded episode. Saved library sorted by title/language/episode. Downloads pause before playback and resume while browsing.

### Playback and controls
- Improved MVD output ownership and ring-buffer handling; avoid unnecessary frame copies and filter only shrinking display axes to reduce rendering overhead.
- Handle verified trailing zero padding in H.264 Annex B packets after partial decoder consumption; improve decoder startup handling.
- Improve source selection: a mirror with only over-limit video no longer prevents a compatible sibling from being tried.
- New graphical touch player: timeline preview and seek, pause/resume, stop, ten-second jumps, next episode, subtitle toggle/size/position, volume and 400/800-pixel controls.
- Restore saved playback position with resume prompts and prefer unfinished episodes in navigation. Preserve the classic button-driven player.
- Shared system-font UTF-8 subtitle rendering with improved wrapping, region-dependent character coverage and three vertical placements. Unsupported glyphs use a fallback character.
- AniSkip opening/ending markers and optional automatic skipping, using episode-specific MyAnimeList metadata and runtime checks. Preference is saved; skipping is off by default.
- Display actual source resolution, frame rate, buffer status and battery percentage in the graphical player. Keep 480p as the default quality.

### Interface and maintenance
- Home checks once per launch for a newer GitHub release using a low-priority header-only request. No automatic installation.
- Restore the X-button subtitle scan shortcut; downloading is touch-only on the episode page to avoid accidental bulk queueing.
- Additional regression coverage for rendering, H.264 padding, subtitle layout, touch controls, source selection, AniSkip, download storage, rate calculation, power management, recovery and update checks.
- Updated build dependencies, FFmpeg MP4 muxing/AAC bitstream support and documentation.

### Installation and testing
Install the CIA over the existing installation on a New 3DS or New 2DS XL. Existing settings and history are retained. The app must remain in the foreground for closed-lid downloads; HOME suspension or quitting is not background downloading. Packed DL5 downloads require a compatible version of Ani3DS.

Host regression tests and hardware development tests cover real transfers, journal resume, playback and decoder fixes. Automatic SD-error retry has been tested with simulated failures; real automatic recovery and every provider/card combination are not yet verified.
