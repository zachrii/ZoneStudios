# CLAUDE.md: Zone Studios

Zone Studios is the owner's own DAW for macOS and Windows: FL Studio-style workflow, beginner-friendly, with live online collaboration, FL Studio project import, and its own "Coil" look. It's built with JUCE 8.0.4 and C++17. The owner (GitHub: zachrii) is a music producer, not a programmer.

**Read `ZONE_STUDIOS_HANDOFF.md` first** for the full history, current status and the prioritised task list. `FEATURES.md` is the honest per-feature status table.

## Talking to the owner
- Use plain language: no jargon, no code in explanations unless asked. Say what changed for them as a music maker.
- Be honest: never call something done, fixed or compatible unless it's built **and** tested. Say clearly what couldn't be tested here (for example, real Serum 2, real Retina screens).
- The owner runs things on a Mac Studio M2. They build by double-clicking `Build Zone Studios.command`.

## Hard rules
1. **Audit before rewriting.** Preserve working systems; don't rewrite something because you'd do it differently.
2. **No fake buttons.** A feature that isn't built isn't shown in the UI. No static mockups standing in for tools.
3. **Never lose project data.**
   - Old `.zsp` projects must open and sound the same: add XML attributes with defaults and migrate when reading.
   - Missing plugins, samples and effects are kept verbatim and written back on save.
4. **Never block the audio thread.** No allocation, file I/O, UI calls or waiting inside the engine callback.
   - Edits go through `st.edit()` (takes `project.lock` briefly).
   - Live notes go through the engine FIFOs (`padHit`, `midiCollector`).
   - Destroy plugins on the message thread.
5. **Every fix and feature gets a test** in `tests/`, and FEATURES.md is updated with honest status.
6. **Small milestones:** build → run tests → fix regressions → commit → push → check CI (Mac + Windows) green.
7. **Original work only.** No Image-Line or other proprietary code, art, branding or presets. FL Studio is a functional reference only.
8. **Both platforms.** Cmd on Mac = Ctrl on Windows. Keep MSVC happy: no `SafePointer<T>(this)` inside nested lambdas; capture a `SafePointer` variable made outside.

## Look and UI conventions
- There are three looks on one token system (`Source/Theme.h`, `tok::Look`):
  - **Coil** is the default since 3.2 (the owner asked for a design that doesn't look like FL Studio): petrol and coral, scale-shaped steps, leaf clips, snake notes, fang fader caps, window buttons down the left, transport at the bottom (`MainComponent::layoutCoil`). Don't tone it down without asking.
  - **Anaconda** is the red snake look from before: snake textures, red logo, serpent eye top right, red caps menus.
  - **Studio** is clean charcoal.
- **Always use `tok::` / `col::` colours and `tok::font`**, never hard-coded colours, so new UI follows every look and the 5 accent colours. Keep `ui_tokens_test` (contrast) passing.
- **High-DPI:** never cache UI as a 1× bitmap and stretch it.
  - Render caches at `g.getInternalContext().getPhysicalPixelScaleFactor()` (see `art::BackdropCache`, `PlaylistView::patternThumb`).
  - Textures use `art::tiledFill`; icons are vectors (`art::drawIcon`).
- Every control gets plain-language hover help: `setHelp (component, "...")`.
- Message boxes use `messageBox()` (`Theme.h`), which is safe without a display.
- Animations are cosmetic only (`WindowMotion`, `Glide`). State changes happen immediately; respect `tok::reducedMotion`.

## Architecture map (`Source/`)
- **Structure:** a header-only app compiled through `Main.cpp`. Add new code as headers and include them where needed; CMake only lists `Main.cpp` and `PlatformWin.cpp`.
- **Model and state:**
  - `Model.h` is the project data.
  - `AppState.h` holds the app state, plugin formats and loading queue, undo and settings.
  - `ProjectIO.h` does `.zsp` save/load, backups and templates.
- **Engine and sound:** `Engine.h` (real-time engine), `Instruments.h` (synth, sampler, drums), `FX.h` / `FX2.h` (built-in effects), `Interp.h` (the windowed-sinc reader every clip, sampler voice and offline resample uses, plus export dither; call `interp::read`, never hand-roll linear/Hermite reads).
- **Voice Cloner:** `VoiceCloner.h` (window, background jobs, one-time setup) drives `Source/voice/zonevoice.py`, which runs outside the app in its own Python (uv + Applio 3.7.2 + Demucs, installed into `<app data>/Voice Cloner`). The script ships inside the app as JUCE binary data and talks back only with `PROGRESS` / `DONE` / `ERROR` lines. Keep the permission tick box and the "(AI voice)" file label: the owner's users must only clone voices they have rights to.
- **Editors and windows:**
  - `MainComponent.h`: main window, menus, commands, toolbar.
  - `Playlist.h`, `ChannelRack.h`, `PianoRoll.h`, `Mixer.h`, `Browser.h`, `SamplerEditor.h`, `Pads.h`, `AudioEditor.h`.
- **Window management:** `Windows.h` (window manager, docking, workspaces).
- **Plugins:**
  - `PluginState.h`: format-aware plugin state restore (Serum 2 AU→VST3, kept states).
  - `Scanner.h`: crash-proof plugin scanning in a helper process.
- **Input:** `TypingKeyboard.h` (computer keyboard → notes); `Commands.h` (shortcuts, command search).
- **Import and collaboration:** `FLImport.h` (.flp / .fst / mixer presets); `Collab.h` + `CollabNet.h` + `server/` (live sessions).
- **Look:** `Theme.h` (design tokens, LookAndFeel); `Art.h` (procedural art, icons).

## Build, test, release
- **Mac:** `bash build_mac.sh`. It builds, ad-hoc signs and copies to `~/Applications`. The log is in `build.log`.
- **CI:** `.github/workflows/build.yml` builds Windows (installer) and macOS (zip) on every push to `main`. A `v*` tag publishes a GitHub Release.
- **Tests:** see `tests/README.md`.
  - They're currently built by a Linux harness against prebuilt JUCE objects, with `#define private public`.
  - **First infrastructure task: a CMake/ctest target so they run on macOS and in CI.**
  - FL test data: the owner's `.flp` files in `~/Downloads/ZoneTune/`.
- **Website:** `node website/tools/build.mjs && node website/tools/check.mjs`. Download links and release notes live in `website/src/site.json`; update them for every release. The owner wants the site on its own domain, not a claude.ai link.
- **Version** lives in `CMakeLists.txt` (`VERSION`, twice) and `installer/ZoneStudios.iss` (`AppVersion`). The About box reads it from the build.
- **Every release tells every user.** The app asks GitHub for the latest Release when it starts (`Source/Updates.h`) and shows a card when it's newer. So each new version must: raise the version, put plain bullet points in `RELEASE_NOTES.md` (they become the Release text and the card's text), and be published by pushing the `v*` tag. Drafts and pre-releases are ignored.
- **Commit and push only after tests pass.** Never commit secrets.

## Where things are
- Repo: `github.com/zachrii/ZoneStudios` (public). Work from a clone.
- `~/Downloads/ZoneTune/ZoneStudios` is the owner's older non-git copy (no `tests/` or `website/`, a stale unused `Source/Panels.h`).
- `~/Downloads/ZoneTune/` itself also holds **ZoneTune**, the owner's separate autotune plugin project. Don't change it while working on Zone Studios.
