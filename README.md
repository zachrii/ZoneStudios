# Zone Studios 2.2

A beginner-friendly DAW for Mac in a "Red Anaconda" look, with ZoneTune built into the workflow.

## Build / install
In Terminal:

    bash ~/Downloads/ZoneTune/ZoneStudios/build_mac.sh

The app is copied to ~/Applications and opens when the build finishes.

## What's inside
- **Playlist**: pattern, audio and automation clips (curves with bendable points). Clips have gain, pitch, reverse, fades, colours and mute. The playlist has 60 tracks, plus draw / select / slice / mute / delete tools and loop regions.
- **Channel Rack**: step sequencer with swing, a velocity graph, mini piano-roll previews and per-channel mixer routing. The right-click menu has Replace, Clone, Fill, Shift and Reverse.
- **Piano Roll**: instant chord detection (a chord strip plus a live readout) and chord stamps. Chords can use voice leading (top-down or bottom-up).
  - Progression generator with a bassline mode.
  - Note labels, key labels with presets in folders, a velocity lane, slide/glide notes, quantize and copy/paste.
- **Mixer**: 32 inserts plus master, with routing, 4 sends per track and stereo width. Each track has 10 effect slots (like FL Studio) for built-in effects, ZoneTune or any AU/VST3 plugin. Plugin delay compensation is built in.
- **Built-in effects**:
  - Zone EQ, Zone Comp (with sidechain), Zone Verb, Zone Delay and Zone Limiter.
  - Venom: distortion.
  - Fang Split: transient/sustain splitter. Each part can be routed to its own insert.
  - Coil Time: tempo-synced gate, pump, stutter, tape stop and half-speed.
- **Zone Starter Kit**: drums, 808s and FX, generated on first launch into ~/Music/Zone Studios/Packs.
- **Browser**: project contents, plugin database, presets, packs, Recorded, Rendered, Backup, templates, your Splice and Music folders, and search.
- **Tools**:
  - Loop Starter: genre beat generator.
  - Zone Assistant: type requests like "lower the 808 by 6 dB".
  - Audio Logger: saves the last 60 seconds.
- **Recording**: 16/24/32-bit, MIDI keyboard input and recording, undo/redo, automatic backups on save, and split-stem export.
- **Tutorials**: six guided lessons that highlight what to click.

## Keys
- **Transport**: Space play · R record · L pattern/song
- **Windows**: F5 Playlist · F6 Channel Rack · F7 Piano Roll · F8 Browser · F9 Mixer
- **Project**: Cmd+Z / Shift+Cmd+Z undo / redo · Cmd+S save · Cmd+E export
- **Tools**: Cmd+L Audio Logger · Cmd+K Assistant

## New in 2.1
- **Crash-proof plugin scanning:** each plugin is scanned in a helper process, and crashing or hanging plugins are skipped. The log is at ~/Library/Logs/ZoneTune/zonestudios.log.
- **Safety:** autosave every 2 minutes, crash recovery, and a warning about missing sounds when you open a project.
- **Channel Rack:** volume/pan knobs on every row and solo (right-click the light). Channels can be reordered, randomized and humanized. The step graph edits velocity, pan, pitch, note length or probability.
- **New effects:** Chorus/Flanger/Vibrato, Phaser, Spreader, Multiband compressor, Soft Clipper, Filter + tempo LFO, Auto Pan, Pitch Shifter, Convolver, Spectrum analyser and Tuner. Every effect can save and load presets.
- **Mixer:** a stereo separation knob and polarity invert on every track. Each effect slot has wet/dry and shows its CPU use. Sends can be pre- or post-fader. Meters show RMS, and the master has a clip light. Effect settings can be copied and pasted.
- **Piano Roll tools:** arpeggiate, strum, flam, chop, flip, humanize, velocity shapes, legato, merge, remove overlaps, key limiter and a riff generator, plus MIDI import/export.
- **MIDI:** on-screen and computer-key keyboard (F3), pitch bend, mod wheel, sustain pedal, and MIDI learn (link controller knobs to faders and knobs).
- **Zone Edit (audio editor):** trim, cut, silence, normalize, fades, reverse, amplify, invert, mono, swap, DC removal, noise removal, time-stretch (or stretch to the project tempo) and pitch shift. It also detects BPM and hits, can chop a sample into the Channel Rack, splits rough stems, has a spectrogram view and exports audio.
- **Remix a song:** imports a song, detects its BPM and splits it into rough stems.
- **Playlist:** section markers (Intro, Verse, Chorus...), track solo, and duplicate track.
- **Recording and transport:** count-in, metronome volume, and tap tempo (Alt-click the BPM display).
- **Export:** WAV, FLAC or OGG, the loop region only, the whole song as MIDI, or the project as a zip with all its samples. A tool collects every sample into the project folder, and there's a project info panel.
- **Customize:** 5 colour themes, interface size, a custom background image, saved window layouts, and Browser favorites.

## New in 2.2
### Live sessions (make music together online)
Open **VIEW > Live Session** (or the two-people button in the top bar, or "Join / host a live session" on the start screen).
- **Host:** type the server address and your name, then press **HOST A NEW SESSION** and send the 6-letter code to your collaborator. A password is optional.
- **Join:** type the same server address, the code and your name, then press **JOIN**. Joining replaces the project you have open, so save it first.
- **What syncs live:** everything. That includes notes, patterns, the Channel Rack, the Playlist, tempo/key, mixer levels/routing/sends, effects and their settings (turn a knob inside a plugin and it reaches the others), instruments (Serum, Spire...), recordings and samples. Sounds are sent once, compressed, and are checked so they arrive intact.
- **Who's here:** coloured dots in the top bar show who is connected. The Live Session window shows what each person is doing ("editing Hook", "mixing 808"), and there's a chat.
- **When two people change the same thing at the same moment,** the server decides the order, so everyone ends up with exactly the same project.
- **While you're dragging something,** other people's changes wait until you let go, so nothing moves under your mouse.
- **Undo** only takes back your own changes. Your collaborator's work stays.
- **If someone uses a plugin you don't have,** you see it greyed out in the mixer slot. It stays in the session for them, and you can remove it for everyone.

**Setting up the server (once, free).** The `server` folder is a tiny Node.js server with no dependencies.
1. Make a free account on github.com. Create a new repository called `zone-studios-collab`. Use **Add file > Upload files** to upload `server.js`, `package.json` and `render.yaml` from the `server` folder.
2. Make a free account on render.com. Choose **New > Blueprint**, pick that repository, and press **Apply**.
3. Render gives you an address like `zone-studios-collab.onrender.com`. Put it in the "Server address" box and share it with your collaborators.

On Render's free plan the server sleeps after about 15 minutes without use. The first person to connect waits up to a minute while it wakes up (Zone Studios tells you). You can also run it on any computer with Node 18+: `node server.js` (port 8080, or set PORT).

### Presets
- **Channel presets:** right-click a channel > **Save as channel preset**. This saves the instrument and all its settings, and the sample is copied next to the preset. Load one with right-click > **Load channel preset**, or double-click it in Browser > My presets.
- **Effect chains:** right-click a mixer track > **Save effect chain as preset** saves every effect on the track with its settings. Load a chain onto any track from the same menu.
- **Plugin presets:** any effect, including AU/VST3 ones, can be saved and loaded from its slot menu (right-click the slot).
- **Templates:** **FILE > Save as template** saves the whole project as a starting point. Your templates show up on the start screen ("My templates"), in FILE > New from template and in the Browser.

### AU / VST3 instruments
**+ ADD SOUND > My instruments** adds Serum, Spire, Kontakt and other instruments as channels. Double-click a channel's name to open the plugin window. Instruments are saved with the project, can be cloned and saved as channel presets, and sync in live sessions.

### Import from FL Studio
- **FILE > Import FL Studio project (.flp)** brings across:
  - tempo, title and artist
  - channels: samplers, and AU/VST3 instruments with their exact settings
  - patterns and notes
  - the Playlist (pattern and audio clips, track names)
  - mixer inserts: names, colours, volume, pan, routing, and every effect with its settings, bypass and wet/dry
- Sample paths are found again even when FL saved them with `%ILSharedData%` or the files have moved: Zone Studios searches the project folder, FL's folders, Downloads, Desktop and Music.
- **FL Studio presets (.fst):** FILE > Load FL Studio preset, or double-click one in the Browser.
  - **Mixer-insert presets** load as an effect chain on the selected mixer track.
  - **Plugin presets** (e.g. a Serum/Hive .fst) add a new instrument channel, or load into a matching effect slot.
- FL Studio's own plugins (Fruity ..., FL Keys, Sytrus...) only exist inside FL, so they're replaced by the closest Zone Studios effect or synth. After each import, a report lists what was replaced, what isn't installed and which sounds weren't found.
- **Plugin settings:**
  - VST3 and Audio Unit settings carry over exactly when the same plugin format is installed.
  - If FL used the AU version but only the VST3 is scanned (or the other way round), the plugin loads with its default sound. Scan both formats in the plugin manager to avoid this.
