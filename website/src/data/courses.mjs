// Zone Studios learning center: every course, lesson, step, shortcut and video scene lives here.
// The build turns it into the lesson pages, the search index, storyboards, scripts and caption files.
// RULE: teach only what the current app does. Anything not built yet gets status "planned".
//
// Scene fields: s = screenshot (assets/img/<s>.png), box = [x, y, w, h] in that screenshot's pixels (the control to highlight),
// label = on-screen label, shot = what to screen-record, vo = voiceover, dur = seconds.

export const levels = ["Beginner", "Intermediate", "Advanced"];

export const courses = [
{
  id: "getting-started", title: "Getting Started With Zone Studios", level: "Beginner",
  blurb: "Install, open your first template and play your first beat in five minutes.",
  lessons: [
  {
    id: "first-beat", title: "Your first beat in five minutes", minutes: 5, practice: "01 Getting Started - Trap Beat.zsp",
    summary: "Open a template, press play, change a few steps and save your project.",
    steps: [
      "Open Zone Studios. On the start screen, click Trap (140 BPM).",
      "Press Space to play. Press Space again to stop.",
      "Press F6 to open the Channel Rack. Click any grey box in the Kick row to add a kick on that step; click a lit box to remove it.",
      "Press Cmd+S (Ctrl+S on Windows), name the project and save it.",
    ],
    shortcuts: [["Play / stop", "Space"], ["Channel Rack", "F6"], ["Save", "Cmd+S"]],
    scenes: [
      { s: "app-playlist", box: [0, 0, 300, 90], label: "Zone Studios", shot: "Launch the app from the Dock / Start menu so the start screen appears.", vo: "Welcome to Zone Studios. In the next five minutes you'll make a beat, change it, and save it.", dur: 7 },
      { s: "app-playlist", box: [775, 5, 95, 36], label: "Play: Space", shot: "Pick the Trap template, then press Space. Leave the beat playing for two bars.", vo: "Start from the Trap template. It loads drums, an 808 and a melody at 140 BPM. Press the space bar to hear it.", dur: 10 },
      { s: "app-overview", box: [525, 195, 725, 165], label: "Steps = 16th notes", shot: "Press F6. Click three empty kick steps, then click one lit step to remove it.", vo: "Press F6 for the Channel Rack. Each row is a sound and each box is a sixteenth note. Click a box to add a hit, click it again to remove it.", dur: 14 },
      { s: "app-playlist", box: [300, 10, 60, 25], label: "File > Save: Cmd+S", shot: "Press Cmd+S, type a name, press Enter.", vo: "When it sounds good, press Command S, or Control S on Windows, and give your project a name. That's your first beat.", dur: 9 },
    ],
  },
  {
    id: "start-screen", title: "Templates, Loop Starter and the built-in tutorial", minutes: 4,
    summary: "The six templates, rolling a beat with Loop Starter, and the step-by-step tutorial inside the app.",
    steps: [
      "On the start screen pick a genre template: Trap, Drill, Underground, Pop, R&B or Empty.",
      "Click LOOP STARTER - ROLL A BEAT, choose a genre and roll until you like what you hear.",
      "Click NEW HERE? START THE TUTORIAL. It highlights each button and waits until you've done the step.",
      "Later you can reach all of these from the FILE and HELP menus.",
    ],
    shortcuts: [["Zone Assistant", "Cmd+K"]],
    scenes: [
      { s: "app-playlist", box: [300, 10, 420, 25], label: "FILE > New from template", shot: "Show the start screen, hover each template card.", vo: "Every project can start from a template. Trap, Drill and Underground are built for dark, hard-hitting beats; Pop and R&B are smoother; Empty is a blank page.", dur: 12 },
      { s: "app-playlist", box: [840, 52, 410, 34], label: "Loop Starter", shot: "Open Loop Starter, pick Drill, press roll three times.", vo: "Loop Starter writes drums, an 808 and a melody in your key using sounds from your packs. Roll it until something sparks an idea.", dur: 11 },
      { s: "app-playlist", box: [1180, 52, 30, 34], label: "Help + tutorial", shot: "Start the built-in tutorial and complete its first step.", vo: "If you're brand new, start the built-in tutorial. It points at each control and waits for you, so you learn by doing.", dur: 9 },
    ],
  },
  ]
},
{
  id: "interface", title: "Understanding the Interface", level: "Beginner",
  blurb: "The five main windows, the browser, the hint bar and how to find any command.",
  lessons: [
  {
    id: "windows", title: "The five main windows", minutes: 6,
    summary: "Playlist, Channel Rack, Piano Roll, Mixer and Browser, and the keys that open them.",
    steps: [
      "F5 Playlist: where you arrange your song.",
      "F6 Channel Rack: your sounds and their step patterns.",
      "F7 Piano Roll: melodies, chords and 808 lines.",
      "F9 Mixer: levels, effects and routing. F8 shows or hides the Browser.",
      "F2 opens the Drum Pads and F3 the on-screen piano keyboard.",
      "Hover over anything: the hint bar at the top right explains what it does.",
    ],
    shortcuts: [["Playlist", "F5"], ["Channel Rack", "F6"], ["Piano Roll", "F7"], ["Browser", "F8"], ["Mixer", "F9"], ["Drum Pads", "F2"], ["Keyboard", "F3"]],
    scenes: [
      { s: "app-playlist", box: [235, 95, 1355, 875], label: "Playlist (F5)", shot: "Press F5. Scroll the arrangement slowly.", vo: "The Playlist is your song from left to right. Patterns, audio and automation clips sit on tracks.", dur: 8 },
      { s: "app-overview", box: [270, 133, 1020, 430], label: "Channel Rack (F6)", shot: "Press F6 to open the Channel Rack.", vo: "The Channel Rack holds your sounds. Each row has volume, pan, its mixer insert and a row of steps.", dur: 9 },
      { s: "piano-roll", box: [70, 100, 1068, 370], label: "Piano Roll (F7)", shot: "Select the melody channel and press F7.", vo: "The Piano Roll is for anything with notes: melodies, chords and 808s. Higher rows are higher notes.", dur: 8 },
      { s: "mixer", box: [0, 0, 1075, 480], label: "Mixer (F9)", shot: "Press F9 and move one fader.", vo: "The Mixer is where every sound gets its level and its effects. You'll spend a whole course here later.", dur: 8 },
      { s: "app-playlist", box: [1260, 50, 330, 38], label: "Hint bar", shot: "Hover the cursor over three different buttons; zoom on the hint bar.", vo: "Not sure what something does? Hover over it and read the hint bar in the top right corner.", dur: 8 },
    ],
  },
  {
    id: "find-anything", title: "Find any command and set your own shortcuts", minutes: 4,
    summary: "The command search (Cmd+/) and the shortcut editor.",
    steps: [
      "Press Cmd+/ (Ctrl+/ on Windows). Type a few letters, like 'exp stem' or 'vocoder'.",
      "Use the arrow keys to pick a result and Enter to run it. Esc closes the search.",
      "Open HELP > Keyboard shortcuts (customize). Click a shortcut, press the new keys.",
      "If those keys were already used, the old command loses them and you're told which one. Right-click to reset; RESET ALL restores everything.",
    ],
    shortcuts: [["Command search", "Cmd+/"]],
    scenes: [
      { s: "command-search", box: [30, 30, 680, 50], label: "Cmd+/", shot: "Press Cmd+/ and type 'add'.", vo: "Press Command slash to search every command in Zone Studios: every menu item, every effect, every window.", dur: 9 },
      { s: "command-search", box: [40, 80, 660, 34], label: "Enter runs it", shot: "Arrow down twice and press Enter.", vo: "Arrow keys move, Enter runs it. Commands you use often float to the top.", dur: 7 },
      { s: "shortcuts", box: [510, 90, 190, 140], label: "Click to change", shot: "Open HELP > Keyboard shortcuts, click the Record shortcut and press a new key.", vo: "Want different keys? Open the shortcut editor, click a shortcut and press the keys you want. Command on a Mac becomes Control on Windows automatically.", dur: 12 },
    ],
  },
  ]
},
{
  id: "kits", title: "Importing Drum Kits and Samples", level: "Beginner",
  blurb: "Bring in your kits (folders or zips), search by type, key and BPM, and keep favourites.",
  lessons: [
  {
    id: "import-kit", title: "Import a drum kit", minutes: 4,
    summary: "Import a kit folder or .zip, and see it tagged by sound type.",
    steps: [
      "In the Browser, click + KIT and choose a kit folder or a .zip file. Or drag the folder or zip onto the Browser.",
      "A folder stays where it is; a zip is unpacked into your Packs folder.",
      "Open Drum kits > your kit. Sounds are grouped as Kicks, Snares, Hi-hats, 808s, Loops and more.",
      "Right-click a kit to show it in Finder / Explorer, or remove a linked folder from the library (the files are kept).",
    ],
    shortcuts: [["Show / hide Browser", "F8"]],
    scenes: [
      { s: "app-playlist", box: [172, 123, 50, 22], label: "+ KIT", shot: "Click + KIT and choose a kit zip from Downloads.", vo: "Got a drum kit? Click plus kit and choose the folder or the zip. You can also just drag it onto the Browser.", dur: 9 },
      { s: "browser-kits", box: [0, 60, 300, 400], label: "Tagged automatically", shot: "Open Drum kits and expand the imported kit.", vo: "Zone Studios reads the file and folder names and sorts every sound: kicks, snares, hats, 808s, loops. Keys and tempos in the names are read too.", dur: 11 },
    ],
  },
  {
    id: "search", title: "Search by type, key and tempo", minutes: 4,
    summary: "The category filter, multi-word search and the key: and bpm: filters.",
    steps: [
      "Pick a type in the filter under the search box (for example 808s).",
      "Type several words, like 'dark glide'. Every word must match.",
      "Add key:Cm or bpm:140 or bpm:130-150 to narrow loops and melodies. Type oneshot to hide loops.",
      "Click a sound to hear it; drag it into the Channel Rack, the Playlist or onto a drum pad.",
      "Right-click a sound: Add to favorites, or Find similar sounds.",
    ],
    shortcuts: [],
    scenes: [
      { s: "app-playlist", box: [5, 150, 218, 24], label: "Filter by type", shot: "Choose 808s in the filter, click three sounds to preview.", vo: "Choose a type to see only those sounds. Click any sound to hear it.", dur: 7 },
      { s: "app-playlist", box: [5, 122, 162, 24], label: "key:  bpm:", shot: "Type 'key:cm bpm:140' in the search box.", vo: "Searching for a loop in C minor around 140? Type key colon C m and bpm colon 140. Ranges work too: bpm 130 to 150.", dur: 10 },
    ],
  },
  ]
},
{
  id: "drums", title: "Building Drum Patterns", level: "Beginner",
  blurb: "Steps, swing, the per-step graph, drum pads and recording your own groove.",
  lessons: [
  {
    id: "steps", title: "Steps, swing and pattern length", minutes: 6, practice: "02 Drum Patterns - Practice.zsp",
    summary: "Program kicks, claps and hats; set the length; add swing.",
    steps: [
      "Open the practice project. Press F6.",
      "Click steps to place kicks on 1 and the 'and' of 2; claps on 2 and 4 (steps 5 and 13).",
      "Fill the hi-hat row; then turn the SWING knob up a little to loosen the groove.",
      "Change the pattern length with the bars box (1, 2, 4 or 8 bars).",
      "Press F4 for a new pattern, so you can build a variation.",
    ],
    shortcuts: [["New pattern", "F4"], ["Channel Rack", "F6"]],
    scenes: [
      { s: "channel-rack", box: [250, 32, 735, 30], label: "Kick row", shot: "Program a four-on-the-floor kick, then remove two hits.", vo: "Each box is a sixteenth note. Four boxes make a beat. Program the kick first, it anchors everything.", dur: 9 },
      { s: "channel-rack", box: [785, 2, 70, 26], label: "Swing", shot: "Turn the swing knob slowly while the pattern plays.", vo: "Swing delays every second sixteenth. A little swing makes programmed drums feel played.", dur: 8 },
      { s: "channel-rack", box: [135, 1, 90, 26], label: "Length", shot: "Change the length from 2 bars to 4 bars.", vo: "Use the length box to make the pattern one, two, four or eight bars long.", dur: 6 },
    ],
  },
  {
    id: "step-graph", title: "Velocity, pan, pitch and timing per step", minutes: 5,
    summary: "The step graph: velocity, pan, pitch, length, probability, fine pitch, Mod X/Y and shift.",
    steps: [
      "Select a row (click its name), then click the graph button at the top right of the Channel Rack.",
      "Pick what to edit: Velocity, Pan, Pitch, Note length, Probability, Fine pitch, Mod X (cutoff), Mod Y (resonance) or Shift (timing).",
      "Drag across the bars to draw values. Right-click a bar to reset it.",
      "Probability makes a step play only sometimes; Shift plays it a little late for a lazier groove.",
    ],
    shortcuts: [],
    scenes: [
      { s: "step-graph", box: [981, 0, 34, 28], label: "Graph", shot: "Click the graph button with the hi-hat row selected.", vo: "Select a row and open the graph. Now every step has more than on and off.", dur: 8 },
      { s: "step-graph", box: [255, 290, 760, 110], label: "Drag to draw", shot: "Set the graph to Velocity and draw a falling ramp across the hats.", vo: "Drag across the bars to draw. Velocity makes hats breathe; Shift delays individual steps; Mod X opens and closes a filter per step.", dur: 12 },
    ],
  },
  {
    id: "pads", title: "Play and record on the drum pads", minutes: 5,
    summary: "F2 pads, keyboard keys, layers, choke groups and recording.",
    steps: [
      "Press F2. Your drum and sampler channels appear as pads, pad 1 at the bottom left.",
      "Play with the mouse (hit higher on a pad to play louder) or with the keys Z X C V, A S D F, Q W E R and 1 2 3 4.",
      "Drop a sound on an empty pad to make a new one. Hold Shift while dropping to add it as a layer (up to 3 per pad).",
      "Right-click a pad: Layers (level, tuning, pan), the sampler editor, or a choke group so an open hat is cut by a closed hat.",
      "Press R to arm recording and Space to play: what you play is written into the pattern for each pad's channel.",
    ],
    shortcuts: [["Drum pads", "F2"], ["Record", "R"]],
    scenes: [
      { s: "drum-pads", box: [8, 36, 544, 476], label: "Pads (F2)", shot: "Press F2 and play a simple groove with Z, X and C.", vo: "Press F2 for the drum pads. Pad one is bottom left, like on hardware. Your keyboard plays them too.", dur: 9 },
      { s: "drum-pads", box: [148, 400, 130, 108], label: "Shift + drop = layer", shot: "Shift-drag a clap from the Browser onto the snare pad.", vo: "Hold shift and drop a sound on a pad to layer it. Right-click, Layers, to balance them.", dur: 9 },
    ],
  },
  ]
},
{
  id: "808s", title: "Working With 808s and ADSR Envelopes", level: "Intermediate",
  blurb: "The Zone Sampler: envelopes, pitch drops, glide, loops and choke groups.",
  lessons: [
  {
    id: "sampler-basics", title: "Load an 808 and shape it", minutes: 7, practice: "03 808s and Envelopes - Practice.zsp",
    summary: "Open the sampler, set start and end, normalize, trim silence and set the root note.",
    steps: [
      "Click the 808 channel's name in the Channel Rack to open the sampler.",
      "Drag the S and E markers on the waveform to set where the sound starts and ends.",
      "NORMALIZE sets the gain so the peak hits 0 dB; TRIM SILENCE skips quiet bits at both ends. Neither changes the file.",
      "Set ROOT to the note the 808 was tuned to (the starter kit 808s are C1, shown as C2 here).",
    ],
    shortcuts: [],
    scenes: [
      { s: "sampler-808", box: [14, 60, 872, 112], label: "Start / end", shot: "Drag the S marker right a little, then back.", vo: "Click the channel name to open the Zone Sampler. Drag S and E on the waveform to trim where the sound starts and ends.", dur: 10 },
      { s: "sampler-808", box: [436, 8, 196, 30], label: "Normalize / trim", shot: "Click NORMALIZE, then TRIM SILENCE; read the message at the top.", vo: "Normalize brings the peak up to zero dB; trim silence skips the quiet parts. Your file is never changed.", dur: 9 },
    ],
  },
  {
    id: "envelopes", title: "Volume and pitch envelopes (the 808 drop)", minutes: 8,
    summary: "DAHDSR envelopes, curves, and the pitch envelope that gives 808s their punch.",
    steps: [
      "VOLUME ENVELOPE: drag the points or turn Delay, Attack, Hold, Decay, Sustain and Release. Shift-drag for fine moves.",
      "Curves: A CURVE, D CURVE and R CURVE bend each stage, from fast to slow.",
      "PITCH ENVELOPE: switch it ON, set AMOUNT to +12 and DECAY around 0.1 s for the classic punch at the start of the 808.",
      "COPY and PASTE move an envelope between channels.",
    ],
    shortcuts: [],
    scenes: [
      { s: "sampler-808", box: [14, 206, 499, 28], label: "Envelope tabs", shot: "Click through VOLUME, PITCH, FILTER and LFO.", vo: "Four pages shape the sound over time: volume, pitch, filter and an LFO.", dur: 7 },
      { s: "sampler-808", box: [14, 236, 872, 132], label: "Drag the points", shot: "Drag the decay point of the pitch envelope left and right while a note repeats.", vo: "On the pitch page, a short drop of twelve semitones gives the 808 that knock at the start. Drag the points and listen.", dur: 11 },
      { s: "sampler-808", box: [705, 206, 181, 28], label: "ON  COPY  PASTE", shot: "Click COPY, open another 808 channel, click PASTE.", vo: "Copy an envelope here, paste it on another channel. Double-click the graph to switch a page on or off.", dur: 8 },
    ],
  },
  {
    id: "glide", title: "Glide, legato and choke groups", minutes: 6,
    summary: "Sliding 808s, one note at a time, and cutting sounds off.",
    steps: [
      "Set the voice mode to Legato (glide) and turn GLIDE s up: overlapping notes now slide.",
      "In the Piano Roll, Alt-click a note to make it a slide note: it glides from the note before.",
      "CUT ITSELF stops the previous 808 when a new one starts.",
      "CHOKE GRP: channels with the same number cut each other (closed hat stops open hat).",
    ],
    shortcuts: [["Toggle slide on a note", "Alt+click"]],
    scenes: [
      { s: "sampler-808", box: [762, 8, 118, 30], label: "Legato (glide)", shot: "Choose Legato, play two overlapping notes in the Piano Roll.", vo: "Switch to legato and overlapping notes slide into each other. Glide sets how long the slide takes.", dur: 9 },
      { s: "piano-roll", box: [70, 340, 500, 30], label: "Alt-click = slide", shot: "Alt-click a note so it slides from the previous one.", vo: "In the piano roll, alt-click a note to make it a slide note, the classic trap 808 glide.", dur: 8 },
    ],
  },
  ]
},
{
  id: "piano-roll", title: "Using the Piano Roll", level: "Beginner",
  blurb: "Draw, select and edit notes, snap to your key, quantize and use the event lanes.",
  lessons: [
  {
    id: "notes", title: "Drawing and editing notes", minutes: 6,
    summary: "Draw, select, move, resize, delete, and snap to the key.",
    steps: [
      "Press F7. Choose the sound in the box at the top left.",
      "Draw tool: click to add a note, drag its end to resize it. Right-click deletes.",
      "Select tool (or hold Cmd): drag a box to select; drag selected notes to move them.",
      "Set your song's key and scale and leave SNAP TO KEY on: every note you draw lands in key.",
      "QUANTIZE (Cmd+Q) lines notes up with the grid; the grid size is the snap box.",
    ],
    shortcuts: [["Piano Roll", "F7"], ["Quantize", "Cmd+Q"], ["Select all", "Cmd+A"], ["Duplicate", "Cmd+D"]],
    scenes: [
      { s: "piano-roll", box: [4, 2, 95, 28], label: "Draw / select / slide", shot: "Draw four notes, then switch to the select tool and move two.", vo: "Three tools: draw, select, and slide. Draw a note with a click, drag its end to make it longer.", dur: 9 },
      { s: "piano-roll", box: [286, 2, 330, 28], label: "Key + snap", shot: "Set the key to A minor with SNAP TO KEY on, draw a fast run.", vo: "Tell it your key. With snap to key on, you physically can't play a wrong note.", dur: 8 },
    ],
  },
  {
    id: "lanes", title: "Event lanes: velocity, pan and controllers", minutes: 6,
    summary: "Per-note values and controllers you draw over time.",
    steps: [
      "The lane at the bottom edits velocity by default. Pick another from its menu.",
      "Per note: Velocity, Pan, Fine pitch, Mod X, Mod Y, Probability. Drag across notes to draw; right-click resets.",
      "Controllers drawn over time: Mod wheel, Pitch bend, Expression, and every parameter of a plugin instrument.",
      "Lanes with drawing in them are marked with *. CLEAR removes the lane.",
    ],
    shortcuts: [],
    scenes: [
      { s: "piano-roll", box: [4, 472, 210, 20], label: "Lane menu", shot: "Open the lane menu and choose Pitch bend.", vo: "The bottom lane edits more than velocity. Pick a lane from its menu.", dur: 7 },
      { s: "piano-roll", box: [70, 495, 1070, 76], label: "Draw over time", shot: "Draw a pitch bend dip at the end of the phrase; play it back.", vo: "Controllers like pitch bend and mod wheel are drawn over time and play back with the pattern. Right-drag erases.", dur: 10 },
    ],
  },
  ]
},
{
  id: "melodies", title: "Creating Melodies and Chords", level: "Intermediate",
  blurb: "Chord stamps, voice leading, progressions and the built-in synth engines.",
  lessons: [
  {
    id: "chords", title: "Chords and progressions", minutes: 7, practice: "04 Melodies and Chords - Practice.zsp",
    summary: "Stamp chords, voice-lead them and write a whole progression.",
    steps: [
      "Pick a chord in the Chord box (or In-key triad / 7th): every click places a whole chord.",
      "Choose Voice lead: top-down or bottom-up so each chord moves smoothly to the next.",
      "PROGRESSION... writes a full progression in your key, with an optional bassline.",
      "TOOLS has arpeggiate, strum, flam, chop, humanize and a riff generator.",
    ],
    shortcuts: [],
    scenes: [
      { s: "piano-roll", box: [70, 35, 160, 26], label: "Chord stamp", shot: "Choose In-key triad and click four times along the bar.", vo: "Chord stamp places a whole chord with one click. In-key triad picks the right chord for each note of your scale.", dur: 9 },
      { s: "piano-roll", box: [412, 35, 120, 26], label: "PROGRESSION...", shot: "Open PROGRESSION, pick a minor progression with a bassline.", vo: "Short on ideas? The progression tool writes a whole progression in your key, with a bassline if you want one.", dur: 9 },
    ],
  },
  {
    id: "synths", title: "Built-in synths: classic, FM and wavetable", minutes: 7,
    summary: "Presets and the three engines of the Zone synth.",
    steps: [
      "ADD > Synth lists every preset: plucks, leads, pads, bass and keys.",
      "Click the synth channel's name to open its settings. The shape box picks the engine.",
      "FM: FM RATIO (1 = warm, 3.5 = bell), FM AMOUNT, FM DECAY (how fast the brightness fades) and FEEDBACK (grit).",
      "Wavetable: WT POSITION morphs from sine to saw, square, vowel and digital shapes; the WT LFO sweeps it.",
      "Try FM E-Piano, FM Bell, Morph Pad and Vowel Lead.",
    ],
    shortcuts: [],
    scenes: [
      { s: "app-playlist", box: [395, 10, 40, 25], label: "ADD > Synth", shot: "Open ADD > Synth > FM Bell.", vo: "Add a synth from the add menu. The FM and wavetable presets are a quick way to hear the new engines.", dur: 8 },
    ],
  },
  ]
},
{
  id: "arranging", title: "Arranging Songs in the Playlist", level: "Intermediate",
  blurb: "Place patterns, use markers and the loop region, slice and duplicate.",
  lessons: [
  {
    id: "arrange", title: "From loop to song", minutes: 8, practice: "05 Arranging - Practice.zsp",
    summary: "Place patterns, add markers, loop a section and duplicate.",
    steps: [
      "Pick a pattern in the pattern box, then click on a Playlist track to place it (draw tool, P).",
      "Right-click the ruler > Add marker: Intro, Verse, Hook... Click a marker flag to jump there.",
      "Shift-drag on the ruler to set a loop region; right-click the ruler to clear it.",
      "Select clips (E) and press Cmd+D to duplicate; slice a clip with C.",
      "Press L to switch between pattern mode and song mode.",
    ],
    shortcuts: [["Draw / select / slice / mute / delete", "P / E / C / T / D"], ["Duplicate", "Cmd+D"], ["Pattern / song", "L"], ["Zoom", "Cmd+wheel"]],
    scenes: [
      { s: "app-playlist", box: [385, 147, 1205, 58], label: "Patterns on tracks", shot: "Place the Intro pattern, then the Verse twice.", vo: "Pick a pattern and click on a track to place it. Build the song from left to right.", dur: 8 },
      { s: "app-playlist", box: [385, 125, 1205, 20], label: "Markers + loop", shot: "Add Intro, Verse and Hook markers; shift-drag a loop over the hook.", vo: "Markers name your sections. Shift-drag the ruler to loop just the hook while you work on it.", dur: 9 },
      { s: "app-playlist", box: [238, 98, 150, 26], label: "P  E  C  T  D", shot: "Switch tools with the keys, slice one clip.", vo: "Five tools: draw, select, slice, mute and delete. Command scroll zooms smoothly towards your mouse.", dur: 8 },
    ],
  },
  ]
},
{
  id: "recording", title: "Recording Vocals", level: "Intermediate",
  blurb: "Arm a track, count-in, monitoring, loop takes, punch in/out and comping.",
  lessons: [
  {
    id: "record", title: "Record your first take", minutes: 7,
    summary: "Set up the mic, arm a track, count in and record.",
    steps: [
      "OPTIONS > Audio settings: choose your microphone input and headphones.",
      "Click the round REC dot on a Playlist track to arm it (Vocals is armed by default when you record).",
      "OPTIONS > Count-in before recording: 1 or 2 bars. The mic button turns monitoring on.",
      "Press R to start recording, R or Space to stop. The take appears on the track and is also saved in Browser > Recorded.",
      "OPTIONS > Recording format: 16-bit, 24-bit or 32-bit float.",
    ],
    shortcuts: [["Record", "R"], ["Play / stop", "Space"]],
    scenes: [
      { s: "app-playlist", box: [237, 208, 145, 54], label: "Arm the track", shot: "Click the REC dot on the Vocals track.", vo: "Click the record dot on the track you want to sing on.", dur: 6 },
      { s: "app-playlist", box: [838, 5, 34, 36], label: "Record: R", shot: "Press R, sing two bars, press R again.", vo: "Press R to record. When you stop, the take lands on the track, lined up with the beat even after your interface's latency.", dur: 9 },
    ],
  },
  {
    id: "takes", title: "Loop takes, punch in/out and comping", minutes: 8,
    summary: "Record several takes over a loop, punch in on one bar, and build the best take.",
    steps: [
      "Set a loop region over the part (shift-drag the ruler) and record: every pass becomes its own take. The newest one plays.",
      "Right-click a take > Takes to choose which take plays.",
      "Slice a take with C: every take is cut at the same spot, so each section can use a different take.",
      "Punch in: right-click the ruler > Punch in here / Punch out here. Only that range is kept; recording starts a bar early so you hear the lead-in.",
      "Keep only this take here removes the other takes in that section.",
    ],
    shortcuts: [["Slice", "C"]],
    scenes: [
      { s: "app-playlist", box: [614, 208, 460, 54], label: "TAKE 3/3", shot: "Record three passes over a 4-bar loop; show the take badge.", vo: "With a loop region set, every pass becomes a new take. The newest one plays; the others wait underneath.", dur: 10 },
      { s: "app-playlist", box: [385, 125, 600, 20], label: "Punch range", shot: "Right-click the ruler, Punch in here, then Punch out here two bars later.", vo: "To fix just one line, set a punch range. Only those bars are kept, and recording starts a bar early so you can feel the lead-in.", dur: 11 },
    ],
  },
  ]
},
{
  id: "mixing-vocals", title: "Mixing Vocals", level: "Intermediate",
  blurb: "A clean vocal chain with the built-in effects.",
  lessons: [
  {
    id: "vocal-chain", title: "A simple vocal chain", minutes: 9,
    summary: "Gate, de-ess, compress, EQ and space on the vocal insert.",
    steps: [
      "Open the Mixer (F9) and select the Vocals insert.",
      "Slot 1: Zone Gate to quiet the room between phrases (lower Threshold until breaths stay but hiss goes).",
      "Slot 2: De-Esser at 5-8 kHz. Use Listen: Hear the S's to find the harsh frequency.",
      "Slot 3: Zone Comp, ratio 3-4, until the loudest words come down 3-6 dB.",
      "Slot 4: Zone EQ: a gentle low cut and a little air on top. Then Zone Verb or Zone Delay to taste.",
      "Pitch correction: TOOLS > Arm vocals + add ZoneTune, if ZoneTune is installed (it is a separate plugin).",
    ],
    shortcuts: [["Mixer", "F9"]],
    scenes: [
      { s: "mixer", box: [155, 5, 64, 470], label: "Vocals insert", shot: "Press F9 and click the Vocals strip.", vo: "Each sound has its own insert. Select the vocals to see its ten effect slots on the right.", dur: 8 },
      { s: "mixer", box: [1088, 55, 230, 75], label: "Effect slots", shot: "Click an empty slot and add De-Esser, then Zone Comp.", vo: "Add effects top to bottom: gate, de-esser, compressor, EQ, then reverb or delay. Order matters, the signal flows down.", dur: 10 },
    ],
  },
  ]
},
{
  id: "mixer", title: "Understanding the Mixer", level: "Intermediate",
  blurb: "Faders, routing, sends and sidechain.",
  lessons: [
  {
    id: "mixer-basics", title: "Levels, routing and sends", minutes: 8, practice: "06 Mixing - Practice.zsp",
    summary: "Faders, mute/solo, output routing, sends and organizing the mixer.",
    steps: [
      "Each channel plays through the insert shown in its rack row. TOOLS > Organize mixer gives every sound its own named insert.",
      "M mutes, S solos; the fader sets the level; the knobs set pan and width; the ø button flips polarity.",
      "OUTPUT routes the insert to the Master or to another insert (a drum bus).",
      "SENDS: send some of a track to a reverb insert. PRE sends before the fader.",
    ],
    shortcuts: [["Mixer", "F9"]],
    scenes: [
      { s: "mixer", box: [225, 5, 64, 470], label: "Fader, M, S", shot: "Solo the kick, then bring its fader down a little.", vo: "Mute, solo, pan, and the fader. Start every mix with levels before effects.", dur: 8 },
      { s: "mixer", box: [1088, 318, 230, 150], label: "Output + sends", shot: "Route the hats to insert 10 and add a send to a reverb insert.", vo: "Output routes a track to the master or to a bus. Sends share one reverb between many sounds.", dur: 9 },
    ],
  },
  {
    id: "sidechain", title: "Sidechain: make the 808 duck under the kick", minutes: 5,
    summary: "Zone Comp's SIDECHAIN input.",
    steps: [
      "Put Zone Comp on the 808 insert.",
      "Set SIDECHAIN to the kick's insert.",
      "Lower Threshold until the 808 dips each time the kick hits; adjust Release so it comes back in time with the groove.",
    ],
    shortcuts: [],
    scenes: [
      { s: "mixer", box: [431, 5, 64, 470], label: "808 insert", shot: "Add Zone Comp to the 808 insert, set SIDECHAIN to the kick.", vo: "Add a compressor to the 808 and set its sidechain to the kick. The 808 now ducks every time the kick hits, so they stop fighting.", dur: 11 },
    ],
  },
  ]
},
{
  id: "effects", title: "Using Effects and Plugins", level: "Intermediate",
  blurb: "The 25 built-in effects, your own AU / VST3 plugins, and presets.",
  lessons: [
  {
    id: "builtin-fx", title: "The built-in effects", minutes: 8,
    summary: "What each built-in effect is for.",
    steps: [
      "Dynamics: Zone Comp, Zone Multiband, Zone Limiter, Soft Clipper, Zone Gate, Strike (transient shaper), De-Esser.",
      "Tone and colour: Zone EQ, Zone Filter, Venom (distortion), Warm Tape, Bit Crush.",
      "Space and movement: Zone Verb, Zone Convolver, Zone Delay, Zone Chorus, Zone Phaser, Auto Pan, Spreader.",
      "Creative: Coil Time (gate, pump, stutter, tape stop), Fang Split, Pitch Shifter, Zone Vocoder.",
      "Tools: Zone Spectrum and Zone Tuner. Right-click an effect slot to save or load presets.",
    ],
    shortcuts: [["Command search", "Cmd+/"]],
    scenes: [
      { s: "fx-vocoder", box: [0, 0, 520, 316], label: "Zone Vocoder", shot: "Put Zone Vocoder on a vocal, set Carrier to the insert of a pad synth.", vo: "Every built-in effect has the same simple panel. The vocoder turns your voice into a synth: choose the built-in buzz, or any insert as the carrier.", dur: 11 },
      { s: "command-search", box: [30, 30, 680, 50], label: "Add any effect", shot: "Cmd+/, type 'tape', Enter.", vo: "The fastest way to add an effect: command slash, type its name, enter.", dur: 7 },
    ],
  },
  {
    id: "plugins", title: "Your own plugins (AU and VST3)", minutes: 5,
    summary: "Scanning, adding instruments and effects, and missing plugins.",
    steps: [
      "OPTIONS > Plugin manager: scan your plugins. A plugin that crashes during the scan is skipped, not the app.",
      "Instruments appear in the Browser under Plugin database; double-click to add one as a channel.",
      "Effects go in a mixer slot: click the slot > My plugins.",
      "If a project uses a plugin this computer doesn't have, its settings are kept, so it comes back when you install it.",
    ],
    shortcuts: [],
    scenes: [
      { s: "app-playlist", box: [5, 285, 220, 22], label: "Plugin database", shot: "Open Plugin database > Installed plugins, double-click an instrument.", vo: "Scan once, and your instruments show up in the browser. VST3 works on Mac and Windows, Audio Units on Mac.", dur: 9 },
    ],
  },
  ]
},
{
  id: "automation", title: "Automation", level: "Intermediate",
  blurb: "Automation clips, controller lanes and MIDI controller links.",
  lessons: [
  {
    id: "clips", title: "Automation clips", minutes: 6,
    summary: "Automate volume, tempo, filters and plugin knobs.",
    steps: [
      "ADD > Automation clip: master volume, tempo, a mixer track's volume, a channel's brightness, or any plugin parameter.",
      "The clip appears on its own track. Double-click inside it to add points, drag points to shape it, and drag between two points to bend the curve.",
      "Slice and duplicate automation clips like any other clip.",
      "For a moving controller inside one pattern, use the Piano Roll's controller lanes instead.",
    ],
    shortcuts: [],
    scenes: [
      { s: "app-playlist", box: [385, 266, 230, 54], label: "Automation clip", shot: "ADD > Automation clip: master volume; draw a fade-in.", vo: "Automation clips move a setting over time. A fade-in on the master is a good first one.", dur: 8 },
    ],
  },
  {
    id: "midi-links", title: "Link a MIDI controller knob", minutes: 4,
    summary: "MIDI learn.",
    steps: [
      "Right-click a channel in the Channel Rack > Link to MIDI controller (learn) > Volume, Pan or Brightness. On the Mixer, right-click a track for its volume or pan.",
      "Move a knob on your controller: it's linked. OPTIONS > MIDI controller links lists and removes them.",
    ],
    shortcuts: [],
    scenes: [
      { s: "channel-rack", box: [112, 134, 128, 30], label: "Right-click > Link to MIDI", shot: "Right-click the 808 channel, Link to MIDI controller, Volume; turn a hardware knob.", vo: "Right-click a channel, choose link to MIDI controller, and move a knob on your controller. They're linked.", dur: 8 },
    ],
  },
  ]
},
{
  id: "export", title: "Exporting Songs and Stems", level: "Beginner",
  blurb: "WAV, FLAC and OGG, stems, MIDI and sharing the whole project.",
  lessons: [
  {
    id: "export-song", title: "Export your song and stems", minutes: 6,
    summary: "The export dialog, formats and stems.",
    steps: [
      "Press Cmd+E (FILE > Export song / stems...).",
      "Choose WAV, FLAC or OGG and the bit depth.",
      "Under Render choose Master + split stems to get one file per mixer track as well as the full mix.",
      "FILE > Export whole song as MIDI, or Export project as a zip (with all samples) to send it to someone.",
      "Missed a great take while just playing around? Cmd+L saves the last 60 seconds of audio (Audio Logger).",
    ],
    shortcuts: [["Export", "Cmd+E"], ["Audio Logger", "Cmd+L"]],
    scenes: [
      { s: "app-playlist", box: [300, 10, 40, 25], label: "Cmd+E", shot: "Press Cmd+E and export WAV + stems.", vo: "Command E exports your song. Tick stems and you also get one file per mixer track, ready for a mix engineer.", dur: 9 },
    ],
  },
  ]
},
{
  id: "advanced", title: "Advanced Production Techniques", level: "Advanced",
  blurb: "Layering, tempo-synced movement, collaboration and FL Studio projects.",
  lessons: [
  {
    id: "layering", title: "Layered drums and per-step movement", minutes: 8,
    summary: "Pads with layers, choke groups, Mod X per step and Strike.",
    steps: [
      "Layer a punchy kick with a sub on one pad (Shift-drop), then balance them in Layers.",
      "Put open and closed hats in the same choke group.",
      "Draw Mod X on the hats in the step graph so the filter opens and closes across the bar.",
      "Put Strike on the drum bus: more Attack for snap, less Sustain for a tighter room.",
    ],
    shortcuts: [],
    scenes: [
      { s: "drum-pads", box: [8, 400, 140, 110], label: "Layered kick", shot: "Shift-drop a sub onto the kick pad, open Layers, lower it 4 dB.", vo: "Layering two sounds on one pad gives you the click of one kick and the weight of another.", dur: 9 },
    ],
  },
  {
    id: "collab", title: "Make music together online", minutes: 6,
    summary: "Live Session: host, join and edit together.",
    steps: [
      "VIEW > Live Session. Host a session (with a password) and share the code.",
      "Your collaborator joins with the code. Notes, patterns, the Playlist, mixer moves and effects sync live.",
      "Undo only undoes your own edits. A plugin your collaborator has but you don't is kept as a placeholder.",
    ],
    shortcuts: [],
    scenes: [
      { s: "app-playlist", box: [1150, 52, 34, 34], label: "Live Session", shot: "Host a session and join from a second computer.", vo: "Live session lets two people work on the same project at the same time, from anywhere.", dur: 8 },
    ],
  },
  {
    id: "fl-import", title: "Open FL Studio projects and presets", minutes: 5,
    summary: "Import .flp projects and .fst presets.",
    steps: [
      "FILE > Import FL Studio project (.flp): channels, patterns, the playlist, mixer levels and plugin states come across.",
      "FILE > Load FL Studio preset (.fst) for a channel or a mixer insert.",
      "Third-party plugins must be installed on this computer; FL's own built-in plugins are not available in Zone Studios.",
    ],
    shortcuts: [],
    scenes: [
      { s: "app-playlist", box: [300, 10, 40, 25], label: "FILE > Import .flp", shot: "Import an .flp and play it.", vo: "Moving from FL Studio? Import your projects: patterns, playlist, mixer and your third-party plugins' settings come with them.", dur: 9 },
    ],
  },
  {
    id: "mastering", title: "Mastering inside Zone Studios", minutes: 0, status: "planned",
    summary: "Planned: a dedicated mastering chain and loudness meter. Until then use Zone EQ, Zone Multiband and Zone Limiter on the Master insert.",
    steps: ["This lesson is planned and will be published when the mastering tools ship."],
    shortcuts: [], scenes: [],
  },
  ]
},
];

// documentation sections (searchable) - short reference pages that match the app
export const docs = [
  { id: "windows", title: "Windows and shortcuts", body: "Playlist F5, Channel Rack F6, Piano Roll F7, Browser F8, Mixer F9, Drum Pads F2, Keyboard F3, new pattern F4. Space plays and stops, R records, L switches pattern and song mode. Cmd+/ searches every command. HELP > Keyboard shortcuts lets you change any of them; Cmd on Mac is Ctrl on Windows." },
  { id: "browser", title: "Browser and sound library", body: "Search all your sounds. Filter by type (kicks, snares, hats, 808s, loops...). key:Cm, bpm:140, bpm:130-150 and oneshot narrow results. + KIT imports a folder or a .zip; drop folders or zips on the Browser. Recent sounds, favourites, Find similar sounds." },
  { id: "channel-rack", title: "Channel Rack", body: "Rows of sounds with volume, pan, mixer insert and steps. Swing, pattern length 1-8 bars, step graph: velocity, pan, pitch, note length, probability, fine pitch, Mod X, Mod Y, shift." },
  { id: "pads", title: "Drum Pads", body: "F2. 16 pads per bank, pad 1 bottom left. Keys Z X C V / A S D F / Q W E R / 1 2 3 4. Drop to load; Shift-drop to layer (3 layers); choke groups; recording with REC + PLAY writes notes for each pad." },
  { id: "sampler", title: "Zone Sampler", body: "Start/end and loop markers, forward and ping-pong loops with crossfade, reverse, one-shot, DAHDSR volume, pitch and filter envelopes with curves, LFO (sine, triangle, square, saw, random; free or tempo-synced), low/high/band-pass filter, mono, legato and glide, cut itself, choke groups, 64 voices, velocity to volume, filter and pitch, normalize, trim silence." },
  { id: "piano-roll", title: "Piano Roll", body: "Draw, select and slide tools, key and scale with snap to key, grid size, chord stamp and voice leading, progressions, quantize, tools (arpeggiate, strum, flam, chop, flip, humanize, legato, riff generator, MIDI import/export), event lanes (velocity, pan, fine pitch, Mod X, Mod Y, probability, mod wheel, pitch bend, expression, plugin parameters)." },
  { id: "playlist", title: "Playlist", body: "Pattern, audio and automation clips. Tools: draw P, select E, slice C, mute T, delete D. Markers and loop region on the ruler. Punch in/out range. Takes and comping. Smooth Cmd+scroll zoom towards the mouse (OPTIONS > Smooth scrolling)." },
  { id: "recording", title: "Recording", body: "Arm a track with its REC dot, count-in 1-2 bars, input monitoring, 16/24/32-bit. Loop recording makes one take per pass; punch in/out keeps only the punch range; comp with Takes and slicing. Raw recordings are kept in Browser > Recorded." },
  { id: "mixer", title: "Mixer", body: "32 inserts, 10 effect slots each with dry/wet, mute, solo, pan, width, polarity, output routing, 3 sends (pre or post fader), sidechain, plugin delay compensation, mixer presets and FL mixer presets." },
  { id: "effects", title: "Built-in effects", body: "Zone EQ, Zone Comp, Zone Verb, Zone Delay, Zone Limiter, Venom, Fang Split, Coil Time, Zone Chorus, Zone Phaser, Spreader, Zone Multiband, Soft Clipper, Zone Filter, Auto Pan, Pitch Shifter, Zone Convolver, Strike, Zone Gate, De-Esser, Bit Crush, Warm Tape, Zone Vocoder, Zone Spectrum, Zone Tuner." },
  { id: "synths", title: "Built-in instruments", body: "Drum synths (kick, snare, clap, hat, open hat, 808, rim, perc), the Zone synth (saw, square, sine, supersaw, triangle, FM and wavetable engines) with presets, and the Zone Sampler. AU and VST3 instruments." },
  { id: "export", title: "Export", body: "Cmd+E: WAV, FLAC or OGG, bit depth, stems per insert. Export as MIDI, export project as zip with samples, Audio Logger (Cmd+L) saves the last 60 seconds." },
  { id: "collab", title: "Live Session", body: "Host or join with a code and password; edits sync live; undo is per person; missing plugins are kept as placeholders." },
  { id: "import", title: "FL Studio import", body: "Import .flp projects (channels, patterns, playlist, mixer, plugin states) and .fst presets. Third-party plugins must be installed." },
  { id: "system", title: "System requirements", body: "macOS 12 or newer (Apple silicon or Intel) or Windows 10/11 64-bit. 8 GB RAM recommended. Audio: Core Audio on Mac, WASAPI on Windows (ASIO is not supported yet)." },
];
