# Zone Studios — Project Handoff

Written 29 Nov 2026, when development moved from Claude chat to Claude Code.
Everything below was checked against the code and the git history on that date. Where something was only discussed or requested and never built, it says so.

Companion files:
- **CLAUDE.md**: the permanent rules for every Claude Code session.
- **FEATURES.md**: the feature-by-feature status table with the test behind each line.

---

## 0. Where things are

| What | Where |
|---|---|
| **Source of truth** | GitHub repo `zachrii/ZoneStudios` (public since 29 Nov 2026), branch `main` |
| Owner's working copy | `~/Downloads/ZoneTune/ZoneStudios` on the owner's Mac Studio M2. This is a **copy, not a git clone**. It has `Source/`, `CMakeLists.txt`, `FEATURES.md`, `README.md`, `server/`, `installer/`, `Resources/`, `build_mac.sh` and `Build Zone Studios.command`. It does **not** have `tests/`, `website/` or `.github/`. It still has an old `Source/Panels.h`, which nothing includes (replaced by `Windows.h`) and which is safe to delete. **First thing in Claude Code: clone the repo and work from the clone.** |
| Parent folder | `~/Downloads/ZoneTune/` is also the owner's **ZoneTune** project, a separate pitch-correction plugin. It shares the downloaded JUCE copy (see `CMakeLists.txt`). Don't mix the two projects. |
| Owner's FL projects used as test data | `~/Downloads/ZoneTune/whitemask 166 , @zzachrii.flp` and `zachrii - tmi (@zzachrii + jke).flp`, plus several `.fst` presets in the same folder |
| Website build | `website/` (static site generator in Node) builds to `website/public/` |
| Website, live | Published as a claude.ai artifact (https://claude.ai/artifact/6WqAqxn1feEddwhr6Eogvj). A ready-to-upload copy is in `~/Downloads/ZoneTune/Zone Studios Website/`. The owner wants it on **its own domain** (Netlify was suggested) **because people don't like that it was made with AI/Claude**. Not done yet. |
| Releases | GitHub Release **v3.0.0** (Mac `.zip`, Windows installer `.exe`), built by CI from the tag. The 3.1 work (see §16) is on `main` but **not released** yet; the version in `CMakeLists.txt` is still `3.0.0`. |
| Collab server | `server/server.js` (Node, WebSocket), deploys to Render (`server/render.yaml`), used by Live Sessions |

### Build

- **Mac (owner):** double-click `Build Zone Studios.command`, or run `bash build_mac.sh`. It builds with CMake, ad-hoc signs, and copies the app to `~/Applications` before opening it. The log goes to `build.log` and the result to `build-result.txt`.
- **CI** (`.github/workflows/build.yml`) builds windows-2022 (MSVC, Inno Setup installer) and macos-latest (universal, ad-hoc signed zip) on every push to `main`. Pushing a tag `v*` publishes a GitHub Release.
  - Note: pushing tags from the cloud chat session was blocked by its proxy, so the owner made the v3.0.0 release in the GitHub web UI.
- **Stack:** JUCE **8.0.4** (FetchContent), C++17, CMake ≥ 3.22. It hosts AU and VST3 plugins; VST2 is impossible (no SDK licence).

### Tests

There are 25 C++ programs in `tests/`: 22 run by `runall.sh`, plus `perf_test` and `portable` (run by hand) and `shots` (website screenshots). They:
- measure real audio;
- drive the real UI with synthetic mouse and key events;
- build the whole `MainComponent` headless.

They were built and run on Linux against pre-compiled JUCE module objects, with `#define private public` so tests can reach internals. How to rebuild that harness is in `tests/README.md`.

**There is no CMake test target yet** (it's the first infrastructure task in §17). CI only builds the app; it doesn't run the tests.

---

## 1. What Zone Studios is (from our discussions)

- The owner's own DAW. It's meant to **work like FL Studio 2026 but better**, with tutorials built in, and to be good for beginners.
- Main uses: **recording vocals, melodies, beats and drums**.
- It must open the owner's **own FL Studio projects and presets** (.flp, .fst, mixer-insert presets). The owner makes music in FL Studio today.
- **Online multiplayer**: live collaboration on the same project from different computers, Mac ↔ Windows, through the small Node server.
- **Mac first; Windows too**. Windows users must be able to join the same live sessions.
- The owner plans to **publish and sell** it, and promotes it on TikTok and Instagram (underground music scene).
  - Public reaction has included "it's just FL" and "AI slop / vibe-coded" comments.
  - Advice given: own the AI part honestly, show real beats made in it, don't make false "first DAW with…" claims, and lean into the Anaconda identity instead of looking like an FL clone.
- **Identity:** the **"Anaconda" look**: red snake-scale textures, the red ZONE STUDIOS logo and the serpent eye in the top right. The owner explicitly asked for it back after a neutral redesign, so it is the **default look**.
- Related project: **ZoneTune**, the owner's own autotune (MetaTune-inspired, red/black snake look). It's a separate plugin.

---

## 2–4. Feature requests and their real status

Legend:
- ✅ built and covered by a test;
- 🟡 partly built (the gap is named);
- ⬜ requested or discussed, **not built**;
- ⛔ blocked by something only the owner can provide.

### 2.1 Earlier backlog ("add these things" → "do everything"), all built in 2.x–3.0

| Request | Status | Notes / test |
|---|---|---|
| Zone Sampler 2: DAHDSR volume/pitch/filter envelopes, LFO, loop + crossfade, mono/legato/glide, choke groups, 3 layers | ✅ | `SamplerEditor.h`, `Instruments.h` · sampler_test, ui_sampler |
| Drum-kit import (folder or zip), auto tags, key/BPM from names, browser filters, recent sounds, favourites | ✅ | `SoundIndex.h`, `Browser.h` · index_test, ui_browser |
| Drum pads (F2), layers, choke, recording per channel | ✅ | `Pads.h` · pads_test |
| Step graph modes (velocity, pan, pitch, length, probability, fine, Mod X/Y, shift) | ✅ | `ChannelRack.h` |
| Piano Roll event lanes (per-note and drawn controller lanes) | ✅ | lanes_test |
| Recording: loop takes, punch in/out, comping | ✅ | `Takes.h` · takes_test |
| 6 more effects (Strike, Zone Gate, De-Esser, Bit Crush, Warm Tape, Zone Vocoder); FM + wavetable synth | ✅ | `FX2.h`, `Instruments.h` · fx2_test, synth_test |
| Customisable shortcuts and command search (Cmd/Ctrl+/) | ✅ | `Commands.h` · app_test |
| Performance work (cached text and pattern thumbnails, playhead-only repaints, eased zoom/scroll) | ✅ | perf_test (not in `runall.sh`; run it by hand) |
| Website + learning centre (20 pages, 15 courses / 30 lessons) | ✅ | `website/` · `tools/check.mjs`, `browser_test.py` |
| Lesson **videos** | 🟡 | Scripts, storyboards and captions exist; the screen recordings were never made |

### 2.2 The 808 overlap request (fixed in 3.0)

The owner couldn't stop 808s overlapping. In FL they use the volume envelope with everything down and Hold all the way up.

- **Cause:** samplers ignored note-off.
- **Now:** the volume envelope works like FL's. ON means the sound stops where the note stops; OFF means it plays to the end (one-shot).
  - New 808 channels start ON with **Cut itself**.
  - FL import carries over each channel's envelope (event 218) and cut groups (event 132).
- **Save format:** the sampler format is now v3. Older projects are migrated so they sound the same.
- **How the owner sets it up by hand:** open the Sampler → VOLUME ENVELOPE tab → switch it ON → Attack ≈ 0, Hold max, Decay 0, Sustain 0, Release ≈ 0.
- **Test:** env808_test.

### 2.3 "First Serum doesn't work after loading an FLP" (fixed in 3.0)

- **Cause:** every plugin started at the same moment, and failures were silently ignored.
- **Now:**
  - instruments load one at a time, with a retry;
  - a plugin that fails is named in the import report and shown with a red "!" on its channel;
  - double-clicking that channel restarts the plugin.
- **Test:** plugload_test.

### 2.4 Window management spec (built in 3.0)

| Requirement | Status |
|---|---|
| Free drag, overlap, bring to front, snapping (Alt = free), resize from every edge and corner, can't get lost off-screen | ✅ |
| Double-click title bar to maximise; min/max/restore/close buttons | ✅ |
| Dock left/right/top/bottom with drop preview, tabs, draggable dividers, undock by dragging a title or tab out | ✅ |
| Minimise to a tray, always-on-top, pop out to its own OS window (for a second screen) | ✅ (pop-out can't be tested headless) |
| Window list (WINDOW menu), Cmd+` / Shift+Cmd+` to cycle | ✅ |
| Workspace presets: Production, Beat Making, Recording, Vocal Mixing, Sound Design, Mastering, Minimal, plus custom (save, rename, duplicate, delete, export, import) | ✅ |
| Layout remembered between launches and saved per project | ✅ |
| Open/close animations, which can be disabled; Reduce motion | ✅ (fade + move only; minimise is a fade, not a genie) |
| Managed windows: Browser, Channel Rack, Piano Roll, Mixer, Sampler, Drum Pads, Keyboard, Audio Editor, Loop Starter, Assistant, Live Session | ✅ |
| **Playlist** as a floating window | ⬜ It's the centre the other windows dock around |
| **Automation editor, recording editor, project settings, mastering** as separate windows | ⬜ None exist. Automation lives in Playlist clips; project info is a dialog; there is no mastering window |
| **Multiple instances** (e.g. two Piano Rolls) | ⬜ |
| "Beginner" and "Arrangement" and "Mixing" workspace presets (named in the newest spec) | ⬜ The existing presets are Production / Beat Making / Recording / Vocal Mixing / Sound Design / Mastering / Minimal |
| "Prevent accidental close" | 🟡 There's a `closeWarning` hook on every window, but nothing uses it, because closing a window never loses work |
| Plugin windows | Native OS windows (`Mixer.h` `PluginWindow`), not managed by `Windows.h` |

### 2.5 Premium UI redesign spec (built in 3.0, then partly reversed at the owner's request)

| Requirement | Status |
|---|---|
| Design tokens: colour, type scale, spacing, radius, borders, shadows, motion (`Theme.h`, `tok::`) | ✅ |
| New LookAndFeel: buttons, combo boxes, knobs, faders, menus, popups, scrollbars, toggles, tooltips, text fields, dialogs, with hover/press/focus states | ✅ |
| Charcoal "Studio" look | ✅ under Options → Look → Studio |
| **Anaconda look restored as default**: textures, red logo, serpent eye top right, red caps menus | ✅ (the owner asked for it back) |
| WCAG contrast (body text AAA, secondary AA); text on accent buttons switches black/white automatically | ✅ ui_tokens_test (checks both looks) |
| Interface size 75–150%, Reduce motion | ✅ |
| Every hand-painted component fully redesigned (Mixer strips, Piano Roll and Playlist polish in detail) | 🟡 They use the tokens, so they follow both looks, but they weren't individually redesigned. Hard-coded colours were mapped onto the tokens automatically by brightness. |
| Consistent icon system | 🟡 One vector icon set (`Art.h` `drawIconVector`), drawn by hand; not a professional icon family |

### 2.6 The latest overhaul spec ("FL Studio feature parity", 22 phases) and the 5 release blockers

The owner pasted a 22-phase spec and asked to fix five release blockers first. **All five were done in 3.1** (§16). The rest of the spec is the roadmap (§17). Phase by phase:

| Phase | Status |
|---|---|
| 1 Full audit | 🟡 FEATURES.md is the audit. A formal bug report per subsystem was not written beyond §5 here |
| 2 FL Studio feature research from Image-Line docs | ⬜ Not done. **No systematic research of the FL Studio 26 manual has been carried out.** Parity so far comes from the owner's requests and general FL knowledge |
| 3 Rendering quality / high-DPI | ✅ for the found causes (§6). Not tested on a real Retina or Windows 125% screen by a person |
| 4 Window management | ✅ see 2.4, with the gaps listed there |
| 5 Scrollbars / navigation | ✅ (§6) |
| 6 Typing keyboard + MIDI controllers | ✅ typing keyboard (§7). 🟡 MIDI controllers: all inputs open automatically; note, velocity, sustain, pitch bend, mod wheel, CC and MIDI learn work. ⬜ No device picker, per-device MIDI channel filter or controller mapping page |
| 7 Piano Roll | ✅ mostly (see FEATURES): draw/select/move/resize/duplicate/delete, snap, velocity/pan/fine/Mod X/Y/probability lanes, ghost notes, scale highlight + key snap, chords, progressions, arpeggiate, strum, flam, chop, flip, humanize, legato, merge, key limiter, riff generator, quantize, MIDI import/export. ⬜ release-velocity lane, multiple named tools beyond draw/select/slide |
| 8 Channel Rack / step sequencer | ✅ mostly. ⬜ channel groups (filter), channel icons, ratchets/rolls as a step parameter (chop exists in the Piano Roll) |
| 9 Playlist | ✅ mostly: pattern/audio/automation clips, split, mute, colour, rename, gain, pitch, reverse, fades, markers, loop, takes. ⬜ clip grouping, consolidate, crossfades between clips, track grouping/collapsing, arrangement templates |
| 10 Mixer | ✅ mostly: 32 inserts + master, 10 slots, 4 sends (pre/post), sidechain, routing, delay compensation, presets. ⬜ routing matrix view, pan-law choice, channel grouping |
| 11 Plugin state / Serum 2 / missing plugins / FLP | ✅ (§8) |
| 12 Browser | ✅ mostly. ⬜ duplicate detection, missing-file finder across the library |
| 13 Sampler / 808 | ✅ mostly. ⬜ multi-sample zones, round robin, transient slicing in the sampler (Zone Edit has slicing) |
| 14 Recording | ✅ mostly: inputs, monitoring, arm, latency compensation, takes, punch, count-in, metronome |
| 15 Automation | ✅ clips with tension curves, controller lanes, MIDI learn. ⬜ automation recording from moving a knob |
| 16 Audio engine / performance | 🟡 Real-time rules are followed (§13). ⬜ No 50-channel stress test, no long-session memory test, no ASIO |
| 17 Beginner / Advanced mode | ⬜ **Not built** (§12) |
| 18 Shortcut editor + command search | ✅ ⬜ Separate Mac/Windows shortcut sets, shortcut import/export, MIDI-controller shortcuts |
| 19 Projects / export | ✅ save, save as, autosave every 2 min, crash recovery, 20 backups, templates, metadata, collect samples, zip export; WAV/FLAC/OGG, stems, loop range, bit depth. ⬜ MP3, dither, normalise-on-export, sample-rate choice on export, explicit tail options |
| 20 Smoothness | ✅ eased zoom/scroll, playhead-only repaint |
| 21 QA / stress project | 🟡 22 tests run automatically (§0); ⬜ the stress-test project (50 tracks, 100+ clips, several Serum instances) |
| 22 Development rules | Adopted; see CLAUDE.md |

### 2.7 Other requests

| Request | Status |
|---|---|
| "How do I expand a pattern from 1 bar to 8 in the Piano Roll" | Answer given: the Channel Rack's length dropdown (1/2/4/8 bars). ⬜ Offered but **not built**: a length control in the Piano Roll toolbar, and auto-extending the pattern when drawing past its end, like FL |
| Website on its own domain, no AI/Claude association | 🟡 A self-contained folder is ready for Netlify; the owner must create the account. After that, set `"url"` in `website/src/site.json` and rebuild so the canonical/OG tags are right |
| Download buttons working | ✅ They point to `releases/download/v3.0.0/...`. **Update them for every new release** (`website/src/site.json` → `downloads`) |
| Short "what is Zone Studios" pitch | Given in chat (text only) |

---

## 5. Known bugs and issues (open)

1. **Serum 2 has not been verified on a real Mac** since the 3.1 plugin-state fix. The tests use a stand-in plugin plus the real Serum 2 state data from `whitemask.flp`. The owner should do the check in §17 P0.
2. **High-DPI fixes were verified by rendering at 1.25–2× in a headless test**, not on a real Retina or 125% Windows display by a person.
3. **The tests don't run on the Mac or in CI**: they need the Linux harness (§0). Fixing this is the first task.
4. **Version and release:** the 3.1 work isn't released, and `CMakeLists.txt` still says 3.0.0. The website's download links point to v3.0.0.
5. **The Mac working folder is not a git repo** and lacks `tests/` and `website/`. It also has a stale `Source/Panels.h`.
6. **Unsigned app:** Mac users get the "unidentified developer" warning (right-click → Open). Fixing it needs an Apple Developer account. Windows has no code-signing certificate either.
7. **ASIO is not available** on Windows (licence); WASAPI works.
8. **MIDI input:** every connected MIDI device is opened automatically. There's no device or channel picker yet.
9. **Pad and typing-keyboard notes are recorded at the audio block start** (about 10 ms resolution). That's fine for playing by hand, but not sample-accurate.
10. **Modal dialogs** (`AlertWindow::showOkCancelBox`, text-input dialogs) still crash if shown with no display. Only `messageBox()` (`Theme.h`) is display-safe. This affects tests only.
11. **`closeWarning` window hook is unused** (see 2.4).
12. **Collab:** live sessions don't sync mixer-slot "missing/kept" placeholders or window layouts (not tested for those).
13. **`perf_test` isn't in `runall.sh`**: it's slow; run it by hand.

---

## 6. UI problems the owner reported, and what was done

| Complaint | What was found | Status |
|---|---|---|
| **Pixelated / blurry** | Four things were drawn at 1× and stretched on Retina or scaled Windows screens: the workspace background (`art::BackdropCache`), the snake-scale textures (`art::tile`), the note previews inside Playlist clips (`patternThumb`), and a bitmap icon cache. Now the background and clip previews render at the screen's real pixel density, the textures are drawn at 3× and scaled down, and icons are vectors | ✅ hidpi_test (proves a native 2× render is sharper than an enlarged 1×) |
| Glitchy / unfinished elements | Title-bar glyphs were drawn stretched (fixed: square glyphs); the menu bar overflowed in the Anaconda look (fixed: it sizes itself) | ✅ for the cases found. Other glitches need the owner's screenshots |
| **Disorganised / overwhelming** | Workspaces and docking help. **No Beginner mode yet** (§12) | 🟡 |
| **No horizontal scrolling** | The Playlist had scrollbars; the **Piano Roll had none**, and the Channel Rack only had a text hint. Now there are real scrollbars in the Playlist, Piano Roll and Channel Rack, and the Mixer already had one. Plus Shift + wheel, middle-drag panning, Cmd + wheel zoom at the mouse, follow-playhead option, Fit song (Cmd+0), Fit notes (Shift+Cmd+0), Jump to playhead (Home). Scrollbars are wider and clearer | ✅ nav_test |
| Window behaviour inconsistent | Window manager rewritten (§2.4) | ✅ wm_test, app_wm_test |

---

## 7. Computer-keyboard MIDI ("Typing keyboard to piano")

- **Before 3.1:** the only computer-key playing was JUCE's built-in mapping on the on-screen Keyboard window (F3), and only while it had focus. There was **no visible toggle**, which is why the owner said it was missing.
- **Now** (`Source/TypingKeyboard.h`, wired in `MainComponent.h`):
  - Toolbar button (the keys icon next to Save/Export) and **Cmd+T** (Ctrl+T on Windows); also Options → "Typing keyboard to piano".
  - FL-style layout: the **Z S X D C V G B H N J M , L . ; /** row starts at the chosen octave (default C3 = MIDI 48), and the **Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P** row is one octave up. **[ ]** change octave. There's a velocity slider and an optional "keep notes in the song's key".
  - It plays the **selected channel**: built-in synth, sampler, drums, or AU/VST3 such as Serum. Notes go through `Engine::padHit` with the channel they started on, so switching instruments while a key is held never sticks a note.
  - A 15 ms poll of `KeyPress::isKeyCurrentlyDown` releases notes even if a key-up event is lost.
  - It records into the current pattern while recording (same path as the drum pads).
  - It steps aside in text boxes. The Playlist and Piano Roll pass note keys through while it's on, and Cmd shortcuts always work. When it's off, letter keys are shortcuts again.
  - On/off, octave and velocity are saved in settings.
- **Test:** typing_test.
- **Not done:** a configurable key layout, sustain on a key, and a different target than the selected channel.

---

## 8. Serum 2 preset and plugin-state restoration

**The problem the owner reported:** Serum 2 didn't reliably reopen with the exact preset and settings.

**What was found (3.0 → 3.1):**
1. Plugins were created concurrently; the first instance could fail silently. Fixed in 3.0 (sequential loading + retry).
2. **Mixer effects were started concurrently and without `findPlugin`.** If one failed, its slot stayed empty and **the next save deleted the effect and its settings**. Fixed: they go through the same one-at-a-time queue, and a failed or missing effect stays in `MixerTrack::missingSlot` with its exact saved XML, which is written back on save.
3. **States could be given to the wrong plugin format.** `findPlugin` falls back to "same name, any format", so an AU state could be handed to the VST3 version, which falls back to the init patch. Fixed in `Source/PluginState.h`:
   - a state only goes to the **same format** it came from;
   - **AU → VST3 is converted exactly** when the AU state contains VST3 `Processor State` / `Controller State` (Serum 2 does);
   - otherwise the plugin opens with defaults, the user is told, and the original is kept (`Channel::keptPlugin` / `MixerTrack::keptSlot`, saved as `<KeptInstrument>` / `<KeptPlugin>`).
4. **Re-preparing a running plugin** (audio device restart, sample-rate change, export) could reset some plugins. `Engine::reprepareKeepingState` reads the state before `prepareToPlay` and puts it back if it changed.
5. The preset name is stored (`preset=` attribute) for reports.

**Load order** (`AppState::loadChannelPlugins` → `loadNextChannelPlugin` → `startChannelPlugin` / `startEffectPlugin`):
1. read project (`ProjectIO::load`, plugins are only queued);
2. for each instrument channel, then each mixer slot, one at a time: `findPlugin`, then `createPlugin` (async, which prepares it);
3. retry once after 400 ms on failure;
4. `pstate::apply`, i.e. `setStateInformation` (format-aware);
5. install under `project.lock` and rebuild instruments / recalculate latency;
6. report missing, failed and converted plugins.

**Verified:** plugin_state_test (40 checks), using a stand-in plugin with presets, parameters and modulation routings that can reset on re-initialisation, **plus the real Serum 2 AU state from whitemask.flp**. In that state, the preset names "pluck - yuki" and "synth - hi-fi" and Serum's processor/controller blobs were read and converted byte-exactly. Projects with two Serums keep separate instances and presets.

**Not verified:** the real Serum 2 binary on a Mac (see §17 P0). Also not built: an explicit "relink to another plugin" UI (the queue retries when the plugin appears), and storing plugin window position per plugin.

---

## 9. FL Studio feature-parity requirements

**Principle (the owner's spec):**
- use FL Studio as a **functional reference**, not something to copy;
- no Image-Line code, art, branding or protected look;
- the Zone Studios identity is the Anaconda look.

**What already mirrors FL workflows:**
- Channel Rack + step sequencer with graph;
- patterns vs song mode (PAT/SONG switch);
- Playlist with pattern/audio/automation clips;
- Piano Roll tools (chop, strum, arp, flam, humanize, legato…);
- Mixer with 10 slots per insert and sends;
- sampler with FL-like volume envelope semantics;
- FL-style typing keyboard;
- F-key windows (F5 Playlist, F6 Rack, F7 Piano Roll, F8 Browser, F9 Mixer, F2 pads, F3 keyboard);
- import of `.flp` projects, `.fst` presets and mixer-insert presets (`FLImport.h`): patterns, notes, playlist, tempo, channels, samples, envelopes, cut groups, plugin states for AU/VST3 wrappers, an import report naming missing plugins and samples, and FL native effects mapped to the closest Zone effect.

**Still to research and decide:** a systematic pass over the FL Studio 26 manual (Phase 2 of the spec) has **not** been done. When it is, write the inventory to `docs/FL_PARITY.md` as: feature / what it does / access / shortcuts / Zone Studios status / work needed.

**Known gaps vs FL:**
- channel groups (filter);
- per-step ratchets;
- clip grouping and consolidate;
- track grouping;
- automation recording;
- Patcher-style routing;
- time-signature changes;
- MP3 export;
- multi-instance Piano Roll;
- a "Fruity Wrapper"-style plugin-wrapper menu (detailed plugin options).

---

## 10. Visual direction

- **Default: Anaconda.** Dark red-black surfaces and snake-scale textures; the red "ZONE STUDIOS" wordmark with the coiled-snake emblem in the top left; **the serpent eye in the top right**; red all-caps menus; red accent. The owner said "the Zone Studios font with the logo on the top right". It was implemented as the original layout (logo left, eye right), and the owner was told it could be moved if they meant the wordmark itself. That hasn't been confirmed.
- **Optional: Studio.** Neutral charcoal, restrained red accent, title-case menus, no textures (Options → Look).
- **Both looks run on the same tokens** (`Theme.h` `tok::applyLook`). Any new UI must use `tok::` / `col::`, never hard-coded colours, so it follows both looks and the 5 accent themes.
- **The newest spec's direction:** serious premium creative software, not game-like, sci-fi or neon; deep charcoal, layered contrast, precise type, professional meters, subtle depth; the anaconda identity "recognisable but restrained". The owner's own choice of the full Anaconda look as default overrides "restrained" until they say otherwise. Ask before toning it down.
- Accessibility: keep the contrast tests (ui_tokens_test) passing in both looks.

---

## 11. Window management

See §2.4 for status. Requirements still open:
- Playlist floating;
- automation / recording / project-settings / mastering windows;
- multiple instances;
- "Beginner", "Arrangement" and "Mixing" workspace presets;
- plugin windows remembering their position.

**Architecture:** `Source/Windows.h`:
- `FloatingPanel` is one window;
- `WindowManager` (owned by `Workspace` in `MainComponent.h`) handles docking (4 sides, tabs, dividers), snapping, the tray, presets and XML save/load;
- the Playlist is `wm.centre`;
- layouts go into `st.layouts` (settings) and into each project as `<Workspace>`.

Animations are cosmetic only: state changes are immediate (`WindowMotion`). They never touch the audio thread.

---

## 12. Beginner and Advanced modes (not built)

The owner's spec asks for:
- **Beginner mode:** clear hierarchy, guided first-launch setup, tutorials for loading instruments and samples, first beat, melody, recording, mixing and export, contextual tooltips, searchable help, helpful empty states, recommended presets, clear errors.
- **Advanced mode:** detailed routing, MIDI, sampler, automation, plugin management and audio settings.
- Switching must be instant, and nothing may be hidden permanently.

**What exists today:**
- the start screen with templates;
- 6 interactive tutorials (`Tutorial.h`) that highlight what to click;
- hover help in the hint bar on almost every control (`setHelp`);
- command search;
- the website's 30 lessons.

**Suggested design** (not started):
- an `AppState::beginnerMode` flag (saved);
- a "Beginner" workspace preset;
- hide advanced pages (Sampler LFO/layers tabs, event lanes, sends, routing) behind "Show advanced" links rather than removing them;
- a first-launch wizard (audio device → load a kit → first beat tutorial).

---

## 13. Audio engine and performance requirements

**Rules (followed and must stay):**
- **The audio thread never** allocates, opens files, takes UI locks or waits on the message thread.
  - The engine renders under `project.lock`, a `CriticalSection` held for the block.
  - UI edits go through `st.edit()`, which takes the same lock briefly.
  - Long work (plugin creation, file loading, state serialisation) happens on the message thread or background threads, outside the lock.
- Plugins are destroyed on the message thread (`releaseLater`).
- Live notes reach the engine through lock-free FIFOs: `padFifo` (pads + typing keyboard), `midiCollector` (MIDI devices), `midiRecFifo` (recording).
- Window animations and smooth scrolling are UI-only.

**Existing measurements:**
- engine ≈ 13% of one core on a dense 24-channel project;
- Playlist repaint 15 ms on 900 clips (perf_test).

**Not done:**
- 50-channel / 100-clip / multi-Serum stress test;
- long-session memory test;
- dropout counter in the UI;
- multithreaded mixer;
- ASIO.

**Plugin delay compensation:** exists (`recalcLatencyLocked`, per-track delay lines); no per-track latency report UI.

---

## 14. Windows and macOS requirements

- **Same features on both.** Cmd on Mac = Ctrl on Windows everywhere (`Commands.h`).
- **macOS:**
  - Core Audio; AU + VST3;
  - universal binary in CI;
  - ad-hoc signed (needs a Developer ID + notarisation to stop the Gatekeeper warning);
  - the owner's machine is a Mac Studio M2.
- **Windows:**
  - WASAPI / DirectSound; VST3;
  - Inno Setup installer (`installer/ZoneStudios.iss`, version string inside it);
  - **ASIO blocked** (Steinberg licence);
  - **MSVC is stricter than clang**: e.g. `SafePointer<T>(this)` inside a nested lambda fails to compile. It broke CI twice; capture a `SafePointer` variable outside the lambda instead.
  - `PlatformWin.cpp` keeps `<windows.h>` away from JUCE headers.
- **Display:** follow the high-DPI rules in CLAUDE.md. Tested at 100/125/150/200% headless only.
- **Live sessions** work across Mac ↔ Windows through the same server.

---

## 15. Architectural decisions and constraints

**Code layout:**
- **Header-only app:** everything in `Source/*.h`, one translation unit (`Main.cpp`). Keep that: CMake lists only `Main.cpp` and `PlatformWin.cpp`.
- **State:** `AppState` (`AppState.h`) owns the `Project` (`Model.h`), the `Engine`, devices, plugin formats, undo history and settings.
- **Edits and undo:** edits go through `st.edit (fn, checkpoint)`, which also feeds undo and live sessions.

**Persistence:**
- **Project file `.zsp`:** XML (`ProjectIO.h`), format v2 at the root.
  - The sampler sub-format is v3.
  - Plugin states are base64 `getStateInformation` blobs inside `<Instrument>` / `<Plugin>`.
  - Unknown or missing plugins are kept verbatim.
  - **Never break old projects**: add attributes with defaults; migrate when reading.
- **Settings:** XML in the app data folder; `st.saveSettings()`.

**UI conventions:**
- **No fake buttons:** a feature that isn't built isn't shown.
- Every control gets `setHelp` text in plain language.
- **Plain, beginner-friendly language** in all UI text and messages.

**Features and tests:**
- **Honesty:** FEATURES.md says exactly what works; every ✅ needs a test.
- **Original content:** all built-in sounds are synthesised (`Packs.h`), all effects and instruments are original code, no third-party assets.

**Infrastructure:**
- **Collab server:** Node + `ws`, stateless relay plus room state; free Render plan.

**Testing hooks:**
- `AppState::createPluginHook` lets tests fake plugin creation;
- `TypingKeyboard::isKeyDown` lets tests fake key state;
- `Glide::enabled`, `WindowMotion::enabled` and `tok::reducedMotion` turn animation off for deterministic tests.

---

## 16. Last changes made (newest first, all pushed to `main`, CI green on Mac + Windows)

| Commit | Change |
|---|---|
| 26a6940 | FEATURES.md: 3.1 status and roadmap |
| 4450de8 | **Project reliability:** `roundtrip_test` (save → quit → reopen → save is identical for a full project and both real FLPs, about 20,000 values, stable over 6 cycles). Built-in effect parameters are now saved with 6 decimals (they drifted in the last float digit). `messageBox()` is safe without a display |
| cd8df8d | **Navigation:** Piano Roll + Channel Rack scrollbars, clearer scrollbar style, middle-mouse panning, follow-playhead option, Fit song / Fit notes / Jump to playhead |
| 424dc2e | **Typing keyboard to piano** (`TypingKeyboard.h`) |
| 8769cf3 | **High-DPI:** backdrop, textures and clip previews at real pixel density; vector icons; square title glyphs |
| 5772c03 | **Plugin state:** one queue for instruments and effects, format-aware restore (`PluginState.h`), state kept across re-prepare, missing effects never dropped |
| 52d233c, f4d5b0c | Website download buttons → v3.0.0 release files; website no longer needs GitHub links or a fixed URL |
| 5a53762 | Version 3.0 (CMake + installer), release notes, website updated |
| 58c2882 | **Anaconda look restored as default**; Studio look optional |
| 90899d9 | Design tokens + redesigned LookAndFeel |
| d39b5af | Window manager (`Windows.h`), Browser and Sampler as windows |
| f9cc4af | Sequential instrument loading with retry |
| 63e4795 | FL-style volume envelope / 808 fix |

New files in 3.1: `Source/PluginState.h`, `Source/TypingKeyboard.h`, and tests `plugin_state_test`, `hidpi_test`, `typing_test`, `nav_test`, `roundtrip_test`.

---

## 17. Next development tasks (exact, in priority order)

### P0: verify on the owner's Mac, then release 3.1

1. **Clone the repo.** Build with `build_mac.sh` and open the app.
2. **Serum 2 check, with the owner:**
   - New project → add Serum 2 (AU) → pick a preset → turn 3 knobs → add an LFO modulation → save → quit → reopen. Confirm the same preset and knobs.
   - Repeat with 2 Serum instances on different presets, and with Serum as VST3.
   - Open `whitemask 166 , @zzachrii.flp` and confirm both Serums play "pluck - yuki" and "synth - hi-fi".
   - **If anything fails:** capture `~/Library/Logs/ZoneTune/zonestudios.log`, and compare the `getStateInformation` bytes before saving and after reopening.
3. **Look at the UI on the Retina display** (Anaconda and Studio, interface size 100% and 125%) and note any remaining blur or glitches with screenshots.
4. **Release 3.1:**
   - bump `CMakeLists.txt` `VERSION` and `installer/ZoneStudios.iss` `AppVersion` to 3.1.0;
   - add a 3.1 entry to `website/src/site.json` `releases`;
   - update `downloads` URLs to `v3.1.0`;
   - rebuild the website (`node website/tools/build.mjs && node website/tools/check.mjs`);
   - tag `v3.1.0` and push the tag (or let the owner create the release in the GitHub UI).

### P1: test infrastructure (so every later change is safe)

5. **Add a CMake test target** (`ZS_BUILD_TESTS=ON`):
   - build each `tests/*_test.cpp` as a JUCE console target with the same module settings as `tests/cfg.h`;
   - make it run with `ctest` on macOS;
   - add a CI job that runs it on macos-latest (headless is fine: tests don't show windows);
   - remove the hard-coded `/home/claude/...` paths in `tests/runall.sh` and the tests (the FLP data path should come from an environment variable, and tests should skip when it's missing).

### P2: owner-facing gaps

6. **Beginner / Advanced mode** (§12).
7. **Piano Roll pattern length**: a length control in the Piano Roll toolbar and auto-extend when drawing past the end (the owner asked how to do this).
8. **MIDI controller settings:** device picker, MIDI channel filter per device, mapping list for MIDI learn, sustain/pitch bend per device.
9. **Website on its own domain:** after the owner sets up Netlify, set `site.json` `url`, rebuild, and keep the download links current.

### P3: parity and polish (one milestone at a time: build → test → push)

10. **Export:** MP3 (LAME isn't bundled with JUCE, so check licensing or use the OS encoder), dither, normalise, sample-rate choice, tail options.
11. **Stress test project:** 50 tracks, 100+ audio clips, several plugin instances; measure CPU, memory, save/load time; add a perf report to FEATURES.md.
12. **FL Studio 26 manual research → `docs/FL_PARITY.md`** (Phase 2), then pick the next features from it.
13. **Playlist:** clip grouping, consolidate, crossfades, track groups/collapse.
14. **Windows:** multi-instance Piano Roll, plugin windows remember position, Beginner/Arrangement/Mixing workspace presets.
15. **Mixer:** routing matrix view, pan-law choice, per-track latency readout.
16. **Sampler:** multi-sample zones, round robin.
17. **Automation recording** from knob moves.

### Blocked on the owner

These need the owner, not code:
- Apple Developer account (notarisation);
- Windows code-signing certificate;
- ASIO licence;
- payment provider for selling;
- Netlify / domain;
- recording the lesson videos.
