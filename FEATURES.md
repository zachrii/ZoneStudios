# Zone Studios: feature audit

Status as of 29 Nov 2026 (v2.3 in progress). This file tracks the big feature backlog and says honestly what works today.

**Legend**
- ✅ **Done**: implemented and covered by tests or verified by hand.
- 🟡 **Partial**: works, but parts of the backlog item are missing (listed).
- ⬜ **Planned**: not built yet. There is no button for it in the app.
- ⛔ **Blocked**: needs a licence, a paid account or a third-party SDK first.

Rule we follow: no button in the app does nothing. If a feature isn't built, it isn't shown.

---

## 1. 808 / Zone Sampler (stage 1, done)
| Feature | Status | Notes |
|---|---|---|
| Volume DAHDSR envelope with curves | ✅ | Draggable graph plus knobs; Shift for fine drags; double-click toggles it on or off |
| Pitch envelope (808 glide-down) | ✅ | ±48 semitones |
| Filter envelope | ✅ | ±8 octaves on the cutoff |
| LFO (sine, triangle, square, saw, random) | ✅ | Free-running in Hz, or synced from 4 bars down to 1/16 dotted; delay, fade-in and retrigger; goes to pitch, filter, volume or pan |
| Low-pass, high-pass and band-pass filter with resonance and key tracking | ✅ | |
| Start/end markers, loop (forward and ping-pong), loop crossfade | ✅ | Drag the markers on the waveform |
| Reverse, one-shot, polarity, swap L/R, stereo width | ✅ | |
| Mono, Legato and glide; Cut Itself; voice limit (1-64) | ✅ | |
| Choke groups (1-16) | ✅ | Sample-accurate, including across channels |
| Velocity to volume, filter and pitch; pitch-bend range | ✅ | |
| Normalize, Trim Silence | ✅ | Non-destructive: they set the gain and the markers, never touch the file |
| Copy and paste envelopes or the LFO between channels | ✅ | |
| Drag a sound onto the editor to load it | ✅ | |
| Old projects, presets and live sessions still load | ✅ | Legacy attributes are still written, so older versions read them too |
| Sampler presets (save, recall) | 🟡 | Saved inside channel presets; a dedicated "808 preset" browser is planned |
| Multi-sample zones, round robin | ⬜ | Planned with the drum machine |

## 2. Browser and drum kits
| Feature | Status | Notes |
|---|---|---|
| File browser, packs, recorded and rendered folders | ✅ | |
| Click to preview; drag to the rack, playlist or piano roll | ✅ | |
| Import a drum-kit folder with indexing and search | ⬜ | **Next stage** |
| Auto-tag sounds (kick, snare, 808…) and detect key/BPM | ⬜ | Next stage |
| Favourites and recent sounds | ⬜ | |

## 3. Drum machine and pads
| Feature | Status | Notes |
|---|---|---|
| Built-in drum synths (kick, snare, clap, hat, open hat, 808, rim, perc) | ✅ | |
| Pad grid with layers and choke groups | 🟡 | Choke groups are done (see §1). The pad view and layers are planned |

## 4. Channel Rack and step sequencer
| Feature | Status | Notes |
|---|---|---|
| Steps, swing, pattern length, velocity graph | ✅ | |
| Per-step graph editor (pan, pitch, filter per step) | ⬜ | Planned |
| Channel settings, rename, colour, routing to the mixer | ✅ | |

## 5. Sample editing and audio clips
| Feature | Status | Notes |
|---|---|---|
| Audio editor: trim, fade, normalize, reverse, slice | ✅ | AudioEditor.h |
| Time-stretch and pitch-shift | 🟡 | Offline stretching works; real-time warp markers are planned |
| Slicing to the rack or to pads | 🟡 | Slicing works; sending slices to pads arrives with the pads |

## 6. Playlist and arrangement
| Feature | Status | Notes |
|---|---|---|
| Pattern, audio and automation clips; tracks; snapping | ✅ | |
| Markers, loop region, time signatures | 🟡 | Markers and the loop region work; time-signature changes are planned |

## 7. Piano Roll
| Feature | Status | Notes |
|---|---|---|
| Notes, velocity, ghost notes, quantize, scale highlight, slides | ✅ | |
| CC lanes (mod wheel, pitch-bend and plugin parameters per note) | ⬜ | Planned |
| Chord and arpeggio tools | 🟡 | Basic tools exist (Tools.h); more presets are planned |

## 8. Recording and vocals
| Feature | Status | Notes |
|---|---|---|
| Audio recording, metronome, input monitoring | ✅ | |
| Punch in/out, loop recording with takes and comping | ⬜ | Planned |
| Pitch correction | 🟡 | A separate project (ZoneTune) is planned as the built-in pitch correction |

## 9. Mixer and routing
| Feature | Status | Notes |
|---|---|---|
| 32 inserts, 10 effect slots per track with wet/dry, routing | ✅ | |
| Sends (pre/post), sidechain, plugin delay compensation | ✅ | |
| Mixer presets, FL mixer-preset import | ✅ | |

## 10. Effects (native)
| Status | Notes |
|---|---|
| ✅ Done (12) | Zone EQ, Comp, Multiband, Limiter, Delay, Verb, Convolver, Chorus, Phaser, Filter, Spectrum, Tuner |
| ⬜ Planned | Saturator/clipper, transient shaper, stereo imager, gate, vocoder, pitch shifter, bitcrusher |

## 11. Instruments (built-in)
| Status | Notes |
|---|---|
| ✅ Done | Zone synth (with presets), drum synths, Zone Sampler 2 |
| ⬜ Planned | Wavetable synth, FM synth, multi-sample keys/rompler |

## 12. Automation and modulation
| Feature | Status | Notes |
|---|---|---|
| Automation clips for mixer and channel volume/pan, synth cutoff, tempo and plugin parameters; MIDI learn | ✅ | |
| Automating every sampler parameter, and LFO-to-anything | ⬜ | Planned. The sampler has its own LFO already |

## 13. Plugins
| Feature | Status | Notes |
|---|---|---|
| AU (Mac) and VST3 (Mac and Windows) scanning and hosting; crash-safe scanning | ✅ | |
| Missing-plugin placeholders that keep their state | ✅ | |
| VST2 | ⛔ | Steinberg no longer licenses the VST2 SDK |
| CLAP | ⬜ | Possible later (MIT-licensed SDK) |

## 14. Project, import and export
| Feature | Status | Notes |
|---|---|---|
| Save, autosave, templates, undo/redo | ✅ | |
| FL Studio .flp import (channels, patterns, playlist, mixer, plugin states), .fst presets | ✅ | Independent reader; no FL code is used |
| Export WAV and stems | ✅ | |
| MP3 export | 🟡 | Depends on the encoder licence. WAV and FLAC are safe |
| Live collaboration (rooms, passwords, conflict handling) | ✅ | Tested end to end |

## 15. Shortcuts and command search
| Feature | Status | Notes |
|---|---|---|
| Built-in shortcuts with Win/Mac mappings | ✅ | Cmd on Mac, Ctrl on Windows |
| Customizable shortcut editor, Cmd+/ command search | ⬜ | Planned |

## 16. Feel, visuals and performance
| Feature | Status | Notes |
|---|---|---|
| Themes, animated meters, spectrum | ✅ | |
| Smooth scrolling and zoom animation pass | ⬜ | Planned |
| CPU meter | ✅ | Sampler: 64 voices with every module on use about 13.5% of one core |

## 17. Distribution, website and learning center
| Item | Status | Notes |
|---|---|---|
| Mac build, Windows build, installer, CI on GitHub | ✅ | |
| Code signing (Windows) and notarization (Mac) | ⛔ | Needs an Apple Developer account ($99/yr) and a Windows signing certificate |
| ASIO on Windows | ⛔ | The SDK needs Steinberg's licence agreement. WASAPI works today |
| Official website and learning center with course scripts | ⬜ | A separate deliverable, planned after the core features |
| Paid licensing / activation | ⬜ | JUCE Starter is free up to $20k revenue/yr; above that a JUCE licence is needed |

---

## Build order (from the backlog's priority list)
1. ✅ Zone Sampler 2 (808s)
2. ⬜ Drum-kit import with an indexed, searchable browser
3. ⬜ Pads, layers and the per-step graph editor
4. ⬜ Piano Roll CC lanes
5. ⬜ Recording: punch, takes, comping
6. ⬜ New effects and synths
7. ⬜ Shortcut editor and command search
8. ⬜ Animation and performance pass
9. ⬜ Website and learning center
