# Zone Studios: feature audit

Status as of 29 Nov 2026 (v3.0). This file tracks the big feature backlog and says honestly what works today.

**Legend**
- ✅ **Done**: implemented and covered by an automated test (see `tests/`), unless noted.
- 🟡 **Partial**: works; the missing part is named.
- ⬜ **Planned**: not built yet. There is no button for it in the app.
- ⛔ **Blocked**: needs a licence, a paid account or a third-party SDK first.

Rule we follow: no button in the app does nothing. If a feature isn't built, it isn't shown.

**How it's tested:**
- 20 test programs in `tests/`, run with `tests/runall.sh`.
- They measure real audio (frequency, level, harmonics, spectra), drive the real UI with simulated clicks and drags, and build the whole app headless.
- The engine-heavy tests also run under AddressSanitizer + UBSan.
- CI builds Mac and Windows on every push.

| Area | Status | What's in it | Test |
|---|---|---|---|
| **808 / Zone Sampler** | ✅ | Volume, pitch and filter envelopes (DAHDSR) with curves. LFO with 5 waves, free or synced. Filter with key tracking. Start, end and loop markers; forward and ping-pong loops with crossfade. Volume envelope works like FL Studio: ON = the sound stops where the note stops, OFF = plays to the end (one-shot); 808s start ON with cut itself, and FL projects bring their envelope and cut settings across. Reverse, polarity, swap L/R, width. Mono, legato and glide; cut itself; 64 voices. Choke groups. Velocity routing. Normalize and trim silence. Copy and paste envelopes. Up to 3 layers per sound | sampler_test, ui_sampler, pads_test, env808_test |
| **Drum kits and browser** | ✅ | Import a folder or a zip (or drop it on the Browser). Auto tags: kick, snare, clap, hat, open hat, 808, perc, rim, cymbal, tom, FX, vocal, loop, melody, bass. Key and BPM read from file names. `key:` / `bpm:` / `oneshot` search, category filter, length cache, recent sounds, favourites, find similar | index_test, ui_browser |
| **Drum pads** | ✅ | F2. 16 pads per bank, keyboard play, velocity by hit height. Layers, choke groups, recording per channel | pads_test |
| **Step sequencer** | ✅ | Swing, 1-8 bars. Per-step graph: velocity, pan, pitch, length, probability, fine pitch, Mod X, Mod Y, shift | pads_test |
| **Piano Roll** | ✅ | Snap to key, chords, voice leading, progressions, tools. Event lanes per note (velocity, pan, fine, Mod X/Y, probability) and drawn over time (mod wheel, pitch bend, expression, plugin parameters) | lanes_test |
| **Playlist** | ✅ | Clips, markers, loop region, slicing, smooth zoom to the mouse | app_test, perf_test |
| **Recording** | ✅ | Loop recording into takes, punch in/out, comping (Takes menu, slicing cuts every take), latency compensation | takes_test, app_test |
| **Mixer and routing** | ✅ | 32 inserts × 10 slots, sends, sidechain, plugin delay compensation, presets | e2e |
| **Effects** | ✅ | 25 built in. New this release: Strike, Zone Gate, De-Esser, Bit Crush, Warm Tape, Zone Vocoder | fx2_test |
| **Synths** | ✅ | Classic shapes plus FM and wavetable engines, 23 presets | synth_test |
| **Automation** | ✅ | Clips, controller lanes, MIDI learn | lanes_test |
| **Shortcuts and command search** | ✅ | Cmd/Ctrl+/ searches every menu item and effect. Every shortcut can be changed; conflicts handled; saved per user; Cmd on Mac = Ctrl on Windows | app_test |
| **Performance and motion** | ✅ | Playlist repaint 35→15 ms on a 900-clip project. Playhead-only repaints. Eased scroll and zoom (can be switched off). Engine uses 13% of one core on a dense 24-channel project | perf_test |
| **Projects** | ✅ | Save/load (with its window layout), FL Studio import, presets, live collaboration. Samples are found again after moving to another computer. Instrument plugins load one at a time with a retry; one that fails is named in the import report and starts again on double-click | e2e, fltest, tests/portable.cpp, plugload_test |
| **Window management** | ✅ | Every window drags freely, overlaps, comes to the front on click, snaps to edges and other windows (hold Alt to move freely), resizes from every edge and corner, and can't be lost off-screen. Double-click a title bar to maximise. Dock left / right / top / bottom (drag to an edge: a preview shows where it lands), drag a docked title or tab out to float it, drag onto a dock to make tabs, drag dividers to split. Minimise to a tray, always on top, pop out to its own OS window (for a second screen). WINDOW menu lists every window; Cmd+` / Shift+Cmd+` cycle them. Workspaces: Production, Beat Making, Recording, Vocal Mixing, Sound Design, Mastering, Minimal, plus your own (save, rename, duplicate, delete, export, import). Layout saved per project and between launches. Animations are cosmetic only and can be turned off | wm_test, app_wm_test |
| Window management: gaps | 🟡 | Browser, Channel Rack, Piano Roll, Mixer, Sampler, Drum Pads, Keyboard, Audio Editor, Loop Starter, Assistant and Live Session are managed windows. The Playlist is the centre that the others dock around (it can't float). Plugin windows stay native OS windows. One instance each of Piano Roll / Mixer (multiple instances not built). Automation and project settings aren't separate windows (automation lives in Playlist clips; project info is a dialog); there is no mastering window yet. Closing a window never loses work, so no close confirmations are shown. Pop-out to another screen can't be tested in headless CI | |
| **Design** | ✅ | Two looks (Options > Look): **Anaconda** (default; the original snake-scale textures, red ZONE STUDIOS logo, serpent eye top right, red caps menus) and **Studio** (clean charcoal). Both run on one design system: charcoal surfaces in 5 levels, one accent colour (Zone red or 4 others), a type scale, radius / spacing / border / shadow / motion tokens in one file (`Theme.h`). Redesigned look-and-feel for buttons, knobs, faders, combo boxes, menus, scrollbars, toggles, tooltips, text fields and dialogs, with hover / press states and keyboard focus rings. The 2.x snake artwork, textures and red tint are gone. Text contrast meets WCAG AA (primary text AAA); text on accent buttons switches to dark on light accents. Interface size 75-150%, Reduce motion | ui_tokens_test |
| **Website and learning center** | ✅ | 20 pages, 15 courses / 30 lessons. Walkthroughs on real app screenshots, progress tracking, search, docs, practice projects. Every lesson has a script, storyboard and captions | website/tools/check.mjs, browser_test.py |
| **Lesson videos** | 🟡 | Scripts, storyboards, captions and intro/outro specs are ready. The videos themselves still need to be screen-recorded on a Mac | - |
| Multi-sample keyboard zones, round robin | ⬜ | | |
| Mastering chain and loudness meter | ⬜ | The lesson is marked planned | |
| CLAP plugins | ⬜ | | |
| Time-signature changes, real-time warp markers | ⬜ | | |
| MP3 export | ⬜ | WAV, FLAC and OGG work | |
| VST2 | ⛔ | Steinberg no longer licenses the VST2 SDK | |
| ASIO (Windows) | ⛔ | Needs Steinberg's ASIO licence agreement; WASAPI works today | |
| Code signing (Windows) / notarization (Mac) | ⛔ | Needs an Apple Developer account ($99/yr) and a Windows signing certificate | |
| Paid licences / checkout | ⛔ | Needs a payment provider account. The pricing page says no checkout is live | |
