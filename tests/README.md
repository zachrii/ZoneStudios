# Zone Studios tests

30 C++ programs. Each one prints `PASS` / `FAIL` lines and ends with `ALL PASS` or `N FAILED` (the exit code is the number of failures).

| Kind | Files |
|---|---|
| Run by `runall.sh` (27) | sampler_test e2e fltest ui_sampler ui_browser index_test pads_test lanes_test takes_test app_test fx2_test synth_test env808_test plugload_test wm_test app_wm_test ui_tokens_test plugin_state_test hidpi_test typing_test nav_test roundtrip_test fl_pitch_test vocal_test safety_test quality_test voice_test |
| Run by hand | `perf_test` (slow, timing), `portable` (moves the practice projects to another folder and reopens them), `voice_engine_test.py` (the Voice Cloner engine script; run it with the Voice Cloner's own Python) |
| Not a test | `shots.cpp`: renders the app screenshots used on the website into `website/src/assets/img` |

`e2e` and the collab parts of `app_test` expect the live-session server running on port 8790; `runall.sh` starts it from `server/`.

## Building them on a Mac (how 3.3 was tested)

1. Compile each JUCE module once (as Objective-C++) into `obj/`, with a `cfg.h` that is `tests/cfg.h` plus `JUCE_PLUGINHOST_VST3 1` and `JUCE_PLUGINHOST_AU 1` (the app hosts both). Also compile `juce_graphics_Harfbuzz.cpp`, `juce_graphics_Sheenbidi.c`, `juce_core_CompilationTime.cpp`, `juce_audio_processors_ara.cpp` and `juce_audio_processors_lv2_libs.cpp`.
2. Build a test: `clang++ -O1 -std=c++17 -I<cfg dir> -I<JUCE>/modules -I<JUCE>/modules/juce_audio_processors/format_types/VST3_SDK -I Source -I tests -include cfg.h tests/X.cpp obj/*.o` plus the Mac frameworks (CoreAudio, CoreMIDI, AudioToolbox, AudioUnit, CoreAudioKit, Accelerate, Cocoa, Foundation, IOKit, Security, QuartzCore, Metal, MetalKit, CoreVideo, WebKit, DiscRecording, UniformTypeIdentifiers).
3. Run each test with `HOME` pointing at a throwaway folder, inside `sandbox-exec` with writes to `/Users` denied, so nothing touches real settings.
4. AddressSanitizer doesn't start on macOS 27 (even a two-line program aborts in `asan_init`), so the sanitizer runs are Linux-only for now.

## How they were built before (Linux harness)

The tests were developed in a Linux container, not with CMake.

1. **JUCE 8.0.4 modules** are checked out at `/tmp/juce/modules`.
2. **Each JUCE module is compiled once** into an object file, with `tests/cfg.h` force-included. That gives a headless, no-VST3 config: no ALSA/JACK/X extensions, `JUCE_MODAL_LOOPS_PERMITTED 1`. For example, `obj/juce_core.cpp` is:

       #include "cfg.h"
       #include <juce_core/juce_core.cpp>

   That's done for juce_core, juce_events, juce_data_structures, juce_graphics (+ `juce_graphics_Harfbuzz.cpp`), juce_gui_basics, juce_gui_extra, juce_audio_basics, juce_audio_devices, juce_audio_formats, juce_audio_processors, juce_audio_utils, juce_dsp and juce_cryptography (+ `juce_core_CompilationTime.cpp`). Each is compiled with:

       g++ -O2 -std=c++17 -I/tmp/juce/modules -I. -DNDEBUG -c X.cpp -o X.o

   An AddressSanitizer + UBSan copy is built the same way with `-fsanitize=address,undefined` into `asan/`.
3. **Each test is compiled** against those objects with `-I Source -include cfg.h` (most also start with `#include "cfg.h"`), linked with `freetype2 fontconfig pthread dl rt`. Tests use `#define private public` before including app headers, so they can check internals.
4. **`runall.sh`** builds 3 at a time (more ran out of memory) and runs them.

Hard-coded paths to fix when moving this to CMake: `/home/claude/e2e`, `/home/claude/zonestudios`, `/tmp/juce`, and the owner's FL projects at `/mnt/user-data/uploads/Downloads--ZoneTune` (on the Mac: `~/Downloads/ZoneTune`). Tests that use the FLPs check them only if the files exist.

## To do: a CMake / ctest target

Add an option `ZS_BUILD_TESTS` in `CMakeLists.txt` that:
- builds each test with `juce_add_console_app` (or a plain executable linking the JUCE modules) and the same defines as `cfg.h`;
- registers each with `add_test`;
- reads the FLP folder from an environment variable (`ZS_TEST_FLP_DIR`).

Then run them with `ctest` on macOS and add a test job to CI. The tests are headless (they render components to images and never open windows), so they run on CI machines.
