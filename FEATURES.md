# Zone Studios: feature audit

Status as of 29 Nov 2026 (v3.1). This file tracks the big feature backlog and says honestly what works today.

**Legend**
- ✅ **Done**: implemented and covered by an automated test (see `tests/`), unless noted.
- 🟡 **Partial**: works; the missing part is named.
- ⬜ **Planned**: not built yet. There is no button for it in the app.
- ⛔ **Blocked**: needs a licence, a paid account or a third-party SDK first.

Rule we follow: no button in the app does nothing. If a feature isn't built, it isn't shown.

**How it's tested:**
- 25 programs in `tests/`: 22 run by `tests/runall.sh`, plus `perf_test` and `portable` (run by hand) and `shots` (website screenshots). See `tests/README.md`.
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
| **Projects** | ✅ | Save/load (with its window layout), FL Studio import, presets, live collaboration. Samples are found again after moving to another computer. Save -> quit -> reopen -> save gives an identical file (about 2,200 settings in a full test project, 6,700 and 11,000 in two real FL beats), with no drift over six cycles. Autosave every 2 minutes, crash recovery that saves back to the original file, 20 automatic backups per project | e2e, fltest, tests/portable.cpp, roundtrip_test |
| **Plugin state (Serum 2 etc.)** | ✅ | The full saved state of every AU / VST3 instrument and effect is restored after the plugin is created and prepared. Plugins start one at a time with a retry. A state only goes to the plugin format it came from; a Serum 2 saved as the Audio Unit opens exactly in the VST3 when that's all that's installed (Serum keeps the VST3 states inside its AU state). Other plugins that can't be converted open with defaults, the user is told, and the original settings stay in the project. Re-preparing a running plugin (device restart, sample-rate change) can't reset its sound. Missing effects keep their slot and settings (the old version dropped them on the next save). The preset name is stored and shown | plugin_state_test (40 checks, incl. both Serum 2 patches from whitemask.flp), plugload_test |
| Plugin state: what can't be tested here | 🟡 | Serum 2 itself can't run in the Linux test machine. The tests use a stand-in plugin that behaves like it (presets, parameters, modulation routings, resets on re-init) plus the real Serum 2 data from your FLP. Please confirm on the Mac: load Serum, pick a preset, change knobs and modulation, save, quit, reopen | |
| **Typing keyboard to piano** | ✅ | Toolbar button and Cmd+T. Z-M row and Q-P row (FL layout, 2 octaves), [ ] = octave, velocity slider, optional snap to the song's key. Plays the selected instrument (built-in, sampler, drums, AU / VST3), records into the pattern while recording, no stuck notes when switching instruments, steps aside when you type in a text box, letter shortcuts come back when it's off. On-screen keyboard lights up | typing_test |
| **Navigation** | ✅ | Real scrollbars in the Playlist (both ways), Piano Roll (both ways, new), Channel Rack (long patterns and many channels, new) and Mixer. Shift + wheel scrolls sideways, middle-mouse drag pans, Cmd + wheel zooms around the mouse, follow-playhead option, Fit song (Cmd+0), Fit notes (Shift+Cmd+0), Jump to playhead (Home). Scrollbars are easier to see and grab | nav_test |
| **High-DPI / Retina** | ✅ | The app background, snake textures and pattern previews in clips are drawn at the screen's real pixel density (they were drawn at 1x and stretched, which made them blurry on Retina and 125-200% Windows scaling). Icons are vectors. Tested at 100 / 125 / 150 / 200% and interface sizes 75-150% | hidpi_test |
| **Window management** | ✅ | Every window drags freely, overlaps, comes to the front on click, snaps to edges and other windows (hold Alt to move freely), resizes from every edge and corner, and can't be lost off-screen. Double-click a title bar to maximise. Dock left / right / top / bottom (drag to an edge: a preview shows where it lands), drag a docked title or tab out to float it, drag onto a dock to make tabs, drag dividers to split. Minimise to a tray, always on top, pop out to its own OS window (for a second screen). WINDOW menu lists every window; Cmd+` / Shift+Cmd+` cycle them. Workspaces: Production, Beat Making, Recording, Vocal Mixing, Sound Design, Mastering, Minimal, plus your own (save, rename, duplicate, delete, export, import). Layout saved per project and between launches. Animations are cosmetic only and can be turned off | wm_test, app_wm_test |
| Window management: gaps | 🟡 | Browser, Channel Rack, Piano Roll, Mixer, Sampler, Drum Pads, Keyboard, Audio Editor, Loop Starter, Assistant and Live Session are managed windows. The Playlist is the centre that the others dock around (it can't float). Plugin windows stay native OS windows. One instance each of Piano Roll / Mixer (multiple instances not built). Automation and project settings aren't separate windows (automation lives in Playlist clips; project info is a dialog); there is no mastering window yet. Closing a window never loses work, so no close confirmations are shown. Pop-out to another screen can't be tested in headless CI | |
| **Design** | ✅ | Two looks (Options > Look): **Anaconda** (default; the original snake-scale textures, red ZONE STUDIOS logo, serpent eye top right, red caps menus) and **Studio** (clean charcoal). Both run on one design system: charcoal surfaces in 5 levels, one accent colour (Zone red or 4 others), a type scale, radius / spacing / border / shadow / motion tokens in one file (`Theme.h`). Redesigned look-and-feel for buttons, knobs, faders, combo boxes, menus, scrollbars, toggles, tooltips, text fields and dialogs, with hover / press states and keyboard focus rings. In the Studio look the snake artwork and red tint are off. Text contrast meets WCAG AA (primary text AAA); text on accent buttons switches to dark on light accents. Interface size 75-150%, Reduce motion | ui_tokens_test |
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


## Roadmap (from the full overhaul list)

Done in 3.1: the five release blockers above (plugin state, high-DPI, typing keyboard, navigation, project reliability).

Next, in this order (each one built, tested and pushed on its own):
1. **Beginner / Advanced mode** - a switch that hides advanced routing, lanes and sampler pages until you want them; first-launch setup.
2. **MIDI controllers** - device and channel choice, sustain / pitch bend / mod already work; add per-device mapping and a MIDI-learn list.
3. **Piano Roll pattern length** - a length control in the Piano Roll toolbar, and the pattern grows when you draw past its end (the Piano Roll already has arpeggiate, strum, flam, chop, flip, humanize, legato, riffs, quantize, chords and progressions in its tools menu).
4. **Export** - MP3, dither, normalize, tail handling options (WAV / FLAC / OGG, stems and loop range exist).
5. **Mixer** - plugin delay compensation report per track, routing matrix view, channel presets.
6. **Stress test** - a 50-track, 100-clip project with several plugin instances; measure CPU, memory and save / load time.
7. **Multi-instance windows** - more than one Piano Roll open at once.

Needs things only you can do: code signing / notarization (Apple Developer account), ASIO (Steinberg licence), testing Serum 2 on your Mac.
