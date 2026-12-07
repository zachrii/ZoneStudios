// Zone Studios website build: node tools/build.mjs  ->  website/public/
// Pages are plain functions below that share one layout (head, header, footer). Course + docs data comes from src/data.
// Also writes: lesson data for the learning center, video production packages (script, storyboard, VTT + SRT captions),
// sitemap.xml and robots.txt.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { courses, docs, levels } from '../src/data/courses.mjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const SRC = path.join(ROOT, 'src'), OUT = path.join(ROOT, 'public');
const site = JSON.parse(fs.readFileSync(path.join(SRC, 'site.json'), 'utf8'));
const esc = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

// ---------------------------------------------------------------- helpers
const pngSize = f => { const b = fs.readFileSync(f); return { w: b.readUInt32BE(16), h: b.readUInt32BE(20) }; };
const imgDir = path.join(SRC, 'assets/img');
const shots = Object.fromEntries(fs.readdirSync(imgDir).filter(f => f.endsWith('.png')).map(f => [f.replace('.png', ''), pngSize(path.join(imgDir, f))]));
const icon = (id, cls = 'ico') => `<svg class="${cls}" aria-hidden="true"><use href="{{root}}assets/img/icons.svg#${id}"/></svg>`;
const shot = (name, alt, cls = '') => `<figure class="shot ${cls}" style="margin:0"><img src="{{root}}assets/img/${name}.png" width="${shots[name].w}" height="${shots[name].h}" alt="${esc(alt)}" loading="lazy" decoding="async"></figure>`;
const ticks = items => `<ul class="ticks">${items.map(i => `<li>${i}</li>`).join('')}</ul>`;
const fmt = sec => `${Math.floor(sec / 60)}:${String(Math.floor(sec % 60)).padStart(2, '0')}`;
const lessonCount = courses.reduce((n, c) => n + c.lessons.filter(l => l.status !== 'planned').length, 0);

const productNav = [
  ['instruments', 'Instruments', 'Synths, drum synths, sampler'], ['effects', 'Effects', '31 built-in effects'],
  ['drum-machine', 'Drum Machine', 'Steps, pads, layers'], ['808-sampler', '808 Sampler', 'Envelopes, glide, choke'],
  ['piano-roll', 'Piano Roll', 'Chords, lanes, snap to key'], ['mixer', 'Mixer', '32 inserts, sends, sidechain'],
  ['playlist', 'Playlist', 'Arrange, record, comp'], ['features', 'All features', 'Everything in 3.3']];

function layout ({ file, title, description, body, active = '', extraScripts = '' })
{
  const depth = file.split('/').length - 1, root = '../'.repeat(depth);
  const base = (site.url || '').replace(/\/$/, ''), url = base ? base + '/' + file.replace(/index\.html$/, '') : '';
  const navLink = (href, text, key) => `<a href="${root}${href}"${active === key ? ' aria-current="page"' : ''}>${text}</a>`;
  const html = `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${esc(title)}</title>
<meta name="description" content="${esc(description)}">
${url ? `<link rel="canonical" href="${esc(url)}">` : ''}
<meta property="og:type" content="website"><meta property="og:site_name" content="Zone Studios">
<meta property="og:title" content="${esc(title)}"><meta property="og:description" content="${esc(description)}">
${base ? `<meta property="og:image" content="${esc(base)}/assets/img/app-overview.png">` : ''}
<meta name="twitter:card" content="summary_large_image">
<meta name="theme-color" content="#071014">
<link rel="icon" href="${root}assets/img/favicon.svg" type="image/svg+xml">
<link rel="preconnect" href="https://fonts.googleapis.com"><link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Inter:wght@400;600;700;800&family=Saira+Condensed:ital,wght@1,700;1,800&display=swap" rel="stylesheet">
<link rel="stylesheet" href="${root}assets/css/site.css">
</head>
<body>
<a class="skip" href="#main">Skip to content</a>
<header class="top"><div class="wrap">
  <a class="brand" href="${root}index.html" aria-label="Zone Studios home"><svg aria-hidden="true"><use href="${root}assets/img/icons.svg#logo"/></svg><span><b>ZONE</b> STUDIOS</span></a>
  <button class="menu-toggle" aria-expanded="false" aria-controls="nav" aria-label="Menu">&#9776;</button>
  <nav class="nav" id="nav" aria-label="Main">
    <div class="drop"><button class="navbtn" aria-expanded="false" aria-haspopup="true">Product &#9662;</button>
      <div class="menu">${productNav.map(([h, t, s]) => `<a href="${root}${h}.html"${active === h ? ' aria-current="page"' : ''}>${t}<small>${s}</small></a>`).join('')}</div></div>
    ${navLink('learn/index.html', 'Learn', 'learn')}${navLink('docs.html', 'Docs', 'docs')}${navLink('updates.html', 'Updates', 'updates')}${navLink('pricing.html', 'Pricing', 'pricing')}${navLink('support.html', 'Support', 'support')}
    <a class="btn red" href="${root}download.html">Download</a>
  </nav>
</div></header>
<main id="main">
${body}
</main>
<footer class="foot"><div class="wrap">
  <div class="cols">
    <div><a class="brand" href="${root}index.html"><svg aria-hidden="true"><use href="${root}assets/img/icons.svg#logo"/></svg><span><b>ZONE</b> STUDIOS</span></a><p style="margin-top:12px">A music studio for beats, melodies and vocals. Version ${esc(site.version)}.</p></div>
    <div><h4>Product</h4>${productNav.slice(0, 4).map(([h, t]) => `<a href="${root}${h}.html">${t}</a>`).join('')}</div>
    <div><h4>More</h4>${productNav.slice(4).map(([h, t]) => `<a href="${root}${h}.html">${t}</a>`).join('')}</div>
    <div><h4>Learn</h4><a href="${root}learn/index.html">Learning center</a><a href="${root}docs.html">Documentation</a><a href="${root}faq.html">FAQ</a><a href="${root}updates.html">Updates</a></div>
    <div><h4>Company</h4><a href="${root}download.html">Download</a><a href="${root}pricing.html">Pricing</a><a href="${root}support.html">Support</a><a href="${root}privacy.html">Privacy</a><a href="${root}terms.html">Terms</a></div>
  </div>
  <p style="margin:28px 0 0">&copy; ${new Date().getFullYear()} Zone Studios. VST is a trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc. FL Studio is a trademark of Image-Line Software; Zone Studios is not affiliated with Image-Line.</p>
</div></footer>
<script src="${root}assets/js/site.js" defer></script>
${extraScripts}
</body>
</html>
`;
  return html.replaceAll('{{root}}', root);
}

const pageHead = (h1, lead, extra = '') => `<section class="pagehead"><div class="wrap"><h1>${h1}</h1><p class="lead">${lead}</p>${extra}</div></section>`;
const courseLink = (id, text) => `<a class="btn ghost" href="{{root}}learn/index.html#${id}">${icon('learn', 'ico" style="width:20px;height:20px;margin:0')} ${text}</a>`;
const product = ({ eyebrowIcon, h1, lead, img, alt, sections, course }) => `
${pageHead(h1, lead, `<div style="display:flex;gap:10px;flex-wrap:wrap;margin-top:18px"><a class="btn red" href="{{root}}download.html">Download Zone Studios</a>${course ? courseLink(course[0], course[1]) : ''}</div>`)}
<section class="band" style="padding-top:12px"><div class="wrap">${shot(img, alt)}</div></section>
${sections.map((s, i) => `<section class="band ${i % 2 ? '' : 'alt'}"><div class="wrap ${s.img ? `split ${i % 2 ? 'flip' : ''}` : ''}">
  <div class="reveal">${icon(s.icon || eyebrowIcon)}<h2>${s.h}</h2>${s.p ? `<p class="lead">${s.p}</p>` : ''}${s.list ? ticks(s.list) : ''}${s.extra || ''}</div>
  ${s.img ? `<div class="reveal">${shot(s.img, s.alt || s.h)}</div>` : ''}</div></section>`).join('')}`;

// ---------------------------------------------------------------- pages
const fxList = [
  ['Zone EQ 7', '7 bands on a curve you drag'], ['Zone Comp 2', 'Compressor with soft knee types'], ['Zone Max', '3-band maximizer'], ['Zone Delay 2', 'Echo in steps, panned, ping-pong'],
  ['Zone Stereo', 'Width, left / right delay, polarity'], ['Zone Flange', 'Slow flange: dry, wet, crossfeed'],
  ['Zone EQ', 'Shape the tone'], ['Zone Comp', 'Compressor with sidechain'], ['Zone Multiband', '3-band compressor'], ['Zone Limiter', 'Loudness and safety limiter'],
  ['Soft Clipper', 'Smooth peak clipping'], ['Zone Gate', 'Noise gate'], ['Strike', 'Transient shaper'], ['De-Esser', 'Tames harsh S sounds'],
  ['Zone Filter', 'Resonant filter with tempo LFO'], ['Venom', 'Distortion'], ['Warm Tape', 'Tape saturation with wow and flutter'], ['Bit Crush', 'Lo-fi bits and sample rate'],
  ['Zone Verb', 'Reverb'], ['Zone Convolver', 'Impulse-response reverb'], ['Zone Delay', 'Tempo-synced delay'], ['Zone Chorus', 'Chorus, flanger, vibrato'],
  ['Zone Phaser', 'Phaser'], ['Auto Pan', 'Auto-pan and tremolo'], ['Spreader', 'Stereo width'], ['Coil Time', 'Gate, pump, stutter, tape stop'],
  ['Fang Split', 'Transient / sustain splitter'], ['Pitch Shifter', 'Shift pitch, keep timing'], ['Zone Vocoder', 'Robot voice, any insert as carrier'],
  ['Zone Spectrum', 'Frequency analyser'], ['Zone Tuner', 'Tuner']];

const pages = {
'index.html': () => ({ title: 'Zone Studios - make beats, melodies and vocals', description: 'Zone Studios is a music studio for Mac and Windows: step sequencer, 808 sampler, piano roll, mixer with 31 effects, vocal recording with takes, and live collaboration.', body: `
<section class="hero"><canvas class="snake" aria-hidden="true"></canvas><div class="wrap">
  <div>
    <h1>Make it in the <em>Zone</em>.</h1>
    <p class="lead">A complete music studio for Mac and Windows. Program drums, bend 808s, write chords in key, record vocals take after take, and mix with 31 built-in effects. Then finish the song together with a friend, live.</p>
    <div class="cta"><a class="btn red" href="download.html">Download for Mac &amp; Windows</a><a class="btn ghost" href="learn/index.html">Start learning free</a></div>
    <p class="meta">Version ${esc(site.version)} &middot; ${lessonCount} lessons &middot; Opens FL Studio projects</p>
  </div>
  <div>${shot('app-overview', 'Zone Studios with the Channel Rack open over the Playlist', 'tilt').replace('loading="lazy" ', '')}<p class="caption">The real app: Playlist, Channel Rack and Browser.</p></div>
</div></section>

<section class="band"><div class="wrap">
  <h2 class="reveal">Everything you need to finish a song</h2>
  <p class="lead reveal">One window, the tools producers actually use, and help built into every button: hover anything and the hint bar tells you what it does.</p>
  <div class="grid g4" style="margin-top:28px">
    ${[['drum-machine', 'pads', 'Drum Machine', 'Step sequencer, per-step graph, 16 pads with layers and choke groups.'], ['808-sampler', 'sampler', '808 Sampler', 'Pitch, volume and filter envelopes, glide, legato and an LFO.'],
       ['piano-roll', 'piano', 'Piano Roll', 'Snap to key, chord stamps, progressions and controller lanes.'], ['playlist', 'playlist', 'Playlist', 'Arrange, record loop takes, punch in and comp the best one.'],
       ['mixer', 'mixer', 'Mixer', '32 inserts, 10 slots each, sends, sidechain and routing.'], ['effects', 'fx', 'Effects', '31 effects from EQ and compression to tape and a vocoder.'],
       ['instruments', 'synth', 'Instruments', 'Classic, FM and wavetable synth, drum synths, AU and VST3.'], ['features', 'collab', 'Live Session', 'Make music together online: every edit syncs live.']]
      .map(([h, i, t, p]) => `<a class="card reveal" href="${h}.html">${icon(i)}<h3>${t}</h3><p>${p}</p></a>`).join('')}
  </div>
</div></section>

<section class="band alt"><div class="wrap split">
  <div class="reveal"><h2>Try it right here</h2><p class="lead">This is how beats start in Zone Studios: a row per sound, a box per sixteenth note. Click boxes, press play, change the tempo.</p>
    ${ticks(['Same layout as the Channel Rack (F6)', 'In the app every step also has velocity, pan, pitch, shift and filter values', 'Sounds here are synthesized in your browser'])}</div>
  <div class="reveal"><div class="seq" aria-label="Playable step sequencer">
    <div class="bar"><button class="btn red play" aria-pressed="false">Play</button><button class="btn ghost clear">Clear</button>
      <label class="bpm" style="display:flex;align-items:center;gap:10px">Tempo <b>140</b><input type="range" min="70" max="180" value="140" aria-label="Tempo in BPM"></label></div>
    <div class="rows"></div></div></div>
</div></section>

<section class="band"><div class="wrap split">
  <div class="reveal">${icon('sampler')}<h2>808s that knock and slide</h2><p class="lead">The Zone Sampler gives every sound volume, pitch and filter envelopes you can drag by hand, plus legato glide, cut-itself and choke groups.</p>
    ${ticks(['DAHDSR envelopes with curve shapes', 'Pitch drop for the classic 808 punch', 'Loop with crossfade, reverse, normalize, trim silence', 'Copy an envelope from one channel to another'])}<a class="btn ghost" href="808-sampler.html">Explore the sampler</a></div>
  <div class="reveal">${shot('sampler-808', 'The Zone Sampler editing an 808 pitch envelope')}</div>
</div></section>

<section class="band alt"><div class="wrap split flip">
  <div class="reveal">${icon('record')}<h2>Record vocals the way you work</h2><p class="lead">Loop a section and keep singing: every pass becomes a take. Punch in on a single line. Slice and pick the best take for each part.</p>
    ${ticks(['Takes per loop pass, newest on top', 'Punch in / out with a bar of lead-in', 'De-Esser, Gate, Comp, EQ, Tape and Vocoder built in', 'Latency is compensated automatically'])}<a class="btn ghost" href="playlist.html">See the Playlist</a></div>
  <div class="reveal">${shot('mixer', 'The Mixer with a vocal chain: De-Esser, Zone Comp, Zone Verb')}</div>
</div></section>

<section class="band"><div class="wrap split">
  <div class="reveal">${icon('learn')}<h2>Learn it in an afternoon</h2><p class="lead">${courses.length} courses and ${lessonCount} lessons, from your first beat to mixing vocals. Each one has a walkthrough on real screenshots, step-by-step instructions, shortcuts and a practice project.</p>
    <a class="btn red" href="learn/index.html">Open the learning center</a></div>
  <div class="reveal grid g2">${courses.slice(0, 4).map(c => `<a class="card" href="learn/index.html#${c.id}"><span class="pill">${c.level}</span><h3 style="margin-top:10px">${esc(c.title)}</h3><p>${esc(c.blurb)}</p></a>`).join('')}</div>
</div></section>

<section class="band alt" style="text-align:center"><div class="wrap">
  <h2 class="reveal">Your next song starts here</h2><p class="lead reveal" style="margin:0 auto 24px">Download Zone Studios for Mac or Windows.</p>
  <a class="btn red reveal" href="download.html">Download</a>
</div></section>` }),

'features.html': () => ({ active: 'features', title: 'Features - Zone Studios', description: 'Everything in Zone Studios 3.3: voice cloner, drum pads, 808 sampler, piano roll lanes, loop recording and comping, 31 effects, FM and wavetable synths, command search and live collaboration.', body: `
${pageHead('Everything in Zone Studios', `Version ${esc(site.version)}. Every feature on this page is in the app today; what's still planned is listed separately.`)}
<section class="band" style="padding-top:12px"><div class="wrap grid g3">
${[['Making beats', 'pads', ['Channel Rack with swing and 1-8 bar patterns', 'Per-step velocity, pan, pitch, length, probability, fine pitch, Mod X, Mod Y and shift', 'Drum Pads (F2): 16 pads, keyboard play, layers, choke groups, recording', 'Drum synths: kick, snare, clap, hats, 808, rim, perc']],
   ['Sounds', 'sampler', ['Zone Sampler: envelopes, LFO, filter, loop, glide, 64 voices', 'Zone synth: saw, square, sine, supersaw, triangle, FM and wavetable', 'Drum kit import from folders or zips', 'Sound search by type, key, BPM; favourites, recents']],
   ['Notes', 'piano', ['Piano Roll with snap to key and scale highlight', 'Chord stamps, voice leading, progressions', 'Arpeggiate, strum, flam, chop, humanize, riff generator', 'Event lanes: velocity, pan, fine, Mod X/Y, probability, mod wheel, pitch bend, expression, plugin parameters']],
   ['Arranging', 'playlist', ['Pattern, audio and automation clips', 'Markers, loop region, smooth zoom to the mouse', 'Slice, duplicate, mute, colour', 'Audio editor: trim, fades, normalize, reverse, stretch, chop']],
   ['Recording', 'record', ['Loop recording: one take per pass', 'Punch in / out', 'Comping with Takes and slicing', 'Count-in, monitoring, 16/24/32-bit, latency compensation']],
   ['Mixing', 'mixer', ['32 inserts, 10 effect slots with dry/wet', '4 sends per insert, routing, sidechain', 'Plugin delay compensation', '31 built-in effects, AU and VST3 plugins']],
   ['Workflow', 'keys', ['Command search on Cmd+/ (Ctrl+/ on Windows)', 'Customizable keyboard shortcuts', 'Hint bar on every control, built-in tutorial, Zone Assistant', 'Templates, Loop Starter, channel and effect presets']],
   ['Sharing', 'collab', ['Live Session: make music together online', 'Import FL Studio projects (.flp) and presets (.fst)', 'Export WAV, FLAC, OGG, stems, MIDI, project zip', 'Audio Logger: save the last 60 seconds']],
   ['Voice Cloner', 'record', ['Train a voice from songs or vocals, on your own computer', 'Have that voice sing any song: the vocal and the beat land on their own tracks', 'Works with WAV, MP3, AIFF, FLAC and more; key shift for far-apart voices', 'Only for your own voice or singers who gave permission; vocals are labelled AI voice']],
   ['Coming next', 'learn', ['Mastering chain and loudness meter', 'CLAP plugin support', 'ASIO on Windows', 'Code-signed installers']]]
  .map(([h, i, l], n) => `<article class="card reveal">${icon(i)}<h3>${h}</h3>${n === 9 ? '<p style="margin-bottom:10px"><span class="pill plan">Planned</span></p>' : ''}${ticks(l)}</article>`).join('')}
</div></section>` }),

'instruments.html': () => ({ active: 'instruments', title: 'Instruments - Zone Studios', description: 'The Zone synth with classic, FM and wavetable engines, drum synths, the Zone Sampler, and your own AU and VST3 instruments.', body: product({
  eyebrowIcon: 'synth', h1: 'Instruments', lead: 'A synth with three engines, eight drum synths, a deep sampler, and room for every plugin you own.', img: 'app-overview', alt: 'Channel Rack with drums, an 808 and a pluck synth', course: ['melodies', 'Course: Melodies and Chords'],
  sections: [
    { h: 'Zone synth', p: 'Classic shapes for leads, pads and basses, plus two new engines.', list: ['Saw, square, sine, supersaw and triangle with filter, ADSR, octave and glide', 'FM: ratio, amount, decay and feedback for e-pianos, bells and growls', 'Wavetable: morph through eight shapes with a built-in LFO', `${23} presets including FM E-Piano, FM Bell, Morph Pad and Vowel Lead`] },
    { h: 'Drum synths', p: 'Kick, snare, clap, hi-hat, open hat, 808, rim and perc, generated in the app. The Zone Starter Kit is made the same way, royalty-free.', list: ['Every drum synth is a channel with its own steps', 'Swap the sound from its settings at any time'] },
    { h: 'Zone Sampler', icon: 'sampler', img: 'sampler-808', alt: 'Zone Sampler', list: ['Load any WAV, AIFF, FLAC, MP3 or OGG', 'Volume, pitch and filter envelopes plus an LFO', 'Up to 3 layers per sound for drums'], extra: '<a class="btn ghost" href="808-sampler.html">More about the sampler</a>' },
    { h: 'Your plugins', icon: 'fx', p: 'Scan your Audio Units (Mac) and VST3 instruments (Mac and Windows). A plugin that crashes during the scan is skipped instead of taking the app down, and a project that uses a plugin you don\'t have keeps its settings until you install it.' }] }) }),

'effects.html': () => ({ active: 'effects', title: 'Effects - Zone Studios', description: '31 built-in effects in Zone Studios: EQ, compression, multiband, limiter, gate, transient shaper, de-esser, reverb, delay, tape, bit crush, vocoder and more.', body: `
${pageHead('31 built-in effects', 'From the first EQ cut to the final limiter. Every effect has the same simple panel, presets and a dry/wet control in its mixer slot.', `<div style="margin-top:18px">${courseLink('effects', 'Course: Using Effects and Plugins')}</div>`)}
<section class="band" style="padding-top:12px"><div class="wrap split">
  <div class="grid g2">${fxList.map(([n, b]) => `<div class="card reveal" style="padding:16px"><h3 style="font-size:21px;margin:0">${n}</h3><p>${b}</p></div>`).join('')}</div>
  <div class="reveal" style="position:sticky;top:90px">${shot('fx-vocoder', 'The Zone Vocoder panel')}<p class="caption">Zone Vocoder: 16 bands, built-in buzz or any mixer insert as the carrier.</p>${shot('command-search', 'Command search listing effects')}<p class="caption">Add any effect with Cmd+/ and its name.</p></div>
</div></section>` }),

'drum-machine.html': () => ({ active: 'drum-machine', title: 'Drum Machine - Zone Studios', description: 'Program drums in the Channel Rack with per-step graphs, play and record on 16 drum pads, layer sounds and set choke groups.', body: product({
  eyebrowIcon: 'pads', h1: 'Drum machine', lead: 'Program it, play it, or both. The Channel Rack and the Drum Pads share the same sounds.', img: 'channel-rack', alt: 'The Channel Rack', course: ['drums', 'Course: Building Drum Patterns'],
  sections: [
    { h: 'Steps with a graph for every value', img: 'step-graph', alt: 'The step graph editing Mod X', list: ['Velocity, pan, pitch and note length', 'Probability: a step plays only sometimes', 'Fine pitch, Mod X (cutoff) and Mod Y (resonance) per step', 'Shift: nudge a step late for a lazier groove'] },
    { h: '16 pads, keyboard ready', img: 'drum-pads', alt: 'The Drum Pads', list: ['Pad 1 bottom left, keys Z-V, A-F, Q-R, 1-4', 'Hit higher on a pad to play louder', 'Shift-drop a sound to layer it, up to 3 per pad', 'Choke groups: the closed hat stops the open hat', 'REC + PLAY records every pad to its own channel'] },
    { h: 'Your kits, organised', img: 'browser-kits', alt: 'Drum kits in the Browser', list: ['Import a kit folder or a zip with + KIT', 'Sounds are sorted into kicks, snares, hats, 808s and more', 'Search by key and BPM: key:Cm bpm:140'] }] }) }),

'808-sampler.html': () => ({ active: '808-sampler', title: '808 Sampler - Zone Studios', description: 'The Zone Sampler: DAHDSR volume, pitch and filter envelopes, LFO, legato glide, choke groups, loops with crossfade and 64 voices.', body: product({
  eyebrowIcon: 'sampler', h1: 'The 808 Sampler', lead: 'Drag the envelope, hear the knock. A sampler built around 808s that works for every sound.', img: 'sampler-808', alt: 'The Zone Sampler', course: ['808s', 'Course: 808s and ADSR Envelopes'],
  sections: [
    { h: 'Envelopes you can see', list: ['Delay, attack, hold, decay, sustain, release', 'Curve each stage from fast to slow', 'Volume, pitch (up to 48 semitones) and filter envelopes', 'Copy and paste envelopes between channels'] },
    { h: 'Glide and choke', list: ['Poly, mono and legato voice modes', 'Glide time and slide notes from the Piano Roll', 'Cut itself so 808s never pile up', 'Choke groups 1-16, sample-accurate'] },
    { h: 'Every playback option', list: ['Start, end and loop markers on the waveform', 'Forward and ping-pong loops with crossfade', 'Reverse, one-shot, polarity, swap L/R, stereo width', 'Low-pass, high-pass and band-pass filter with key tracking', 'LFO: five waves, free or tempo-synced, to pitch, filter, volume or pan', 'Normalize and trim silence without touching the file'] }] }) }),

'piano-roll.html': () => ({ active: 'piano-roll', title: 'Piano Roll - Zone Studios', description: 'The Zone Studios Piano Roll: snap to key, chord stamps, voice leading, progressions, quantize and controller lanes for mod wheel, pitch bend and plugin parameters.', body: product({
  eyebrowIcon: 'piano', h1: 'Piano Roll', lead: "Write in key without thinking about it. Chords in one click, and lanes for everything that moves.", img: 'piano-roll', alt: 'The Piano Roll', course: ['piano-roll', 'Course: Using the Piano Roll'],
  sections: [
    { h: 'Never a wrong note', list: ['Key and scale highlight with snap to key', 'Chord stamps, in-key triads and sevenths', 'Voice leading so chords flow', 'Progression tool with an optional bassline'] },
    { h: 'Lanes for everything', list: ['Per note: velocity, pan, fine pitch, Mod X, Mod Y, probability', 'Drawn over time: mod wheel, pitch bend, expression', 'Every parameter of a plugin instrument', 'Plays back with the pattern, in song or pattern mode'] },
    { h: 'Tools', list: ['Quantize (Cmd+Q), duplicate, select all', 'Arpeggiate, strum, flam, chop, flip, humanize, legato', 'Riff generator, MIDI import and export', 'Slide notes for 808 glides (Alt-click)'] }] }) }),

'mixer.html': () => ({ active: 'mixer', title: 'Mixer - Zone Studios', description: 'The Zone Studios mixer: 32 inserts with 10 effect slots each, sends, routing, sidechain and plugin delay compensation.', body: product({
  eyebrowIcon: 'mixer', h1: 'Mixer', lead: 'A proper mixer that stays simple: one insert per sound, effects top to bottom, sends and routing when you need them.', img: 'mixer', alt: 'The Mixer', course: ['mixer', 'Course: Understanding the Mixer'],
  sections: [
    { h: 'Inserts', list: ['32 inserts plus master', '10 effect slots each with dry/wet', 'Mute, solo, pan, width, polarity', 'Organize mixer: one named insert per sound in one click'] },
    { h: 'Routing', list: ['Route any insert to another (drum and vocal buses)', '3 sends per insert, pre or post fader', 'Sidechain any compressor from any insert', 'Plugin delay compensation keeps everything in time'] },
    { h: 'Presets', list: ['Save an effect chain and load it on any track', 'Load FL Studio mixer presets (.fst)', 'Save and load presets for every effect'] }] }) }),

'playlist.html': () => ({ active: 'playlist', title: 'Playlist - Zone Studios', description: 'Arrange songs in the Zone Studios Playlist: pattern, audio and automation clips, markers, loop recording with takes, punch in/out and comping.', body: product({
  eyebrowIcon: 'playlist', h1: 'Playlist', lead: 'Where loops become songs, and where vocals get recorded, comped and arranged.', img: 'app-playlist', alt: 'The Playlist', course: ['arranging', 'Course: Arranging Songs'],
  sections: [
    { h: 'Arrange', list: ['Pattern, audio and automation clips on any track', 'Markers for your sections, loop region on the ruler', 'Draw, select, slice, mute and delete tools (P E C T D)', 'Smooth zoom that follows your mouse'] },
    { h: 'Record and comp', icon: 'record', list: ['Arm a track with its REC dot, count-in, monitoring', 'Every loop pass becomes a take; the newest plays', 'Punch in and out on any range', 'Slice once and pick a take for each section'] },
    { h: 'Edit audio', list: ['Zone Edit: trim, fades, normalize, reverse, stretch, chop', 'Clip gain, pitch and fades right on the clip', 'Make clips the same loudness'] }] }) }),

'docs.html': () => ({ active: 'docs', title: 'Documentation - Zone Studios', description: 'Searchable Zone Studios documentation: windows, browser, Channel Rack, drum pads, sampler, piano roll, playlist, recording, mixer, effects and export.', body: `
${pageHead('Documentation', 'Short, searchable reference for every part of Zone Studios. For step-by-step help, see the <a href="learn/index.html">learning center</a>.',
  `<div class="learnbar"><label class="sr" for="dq">Search the documentation</label><input type="search" id="dq" placeholder="Search: punch, sidechain, wavetable, shortcuts..."></div>`)}
<section class="band" style="padding-top:12px"><div class="wrap grid g2" id="docs"></div></section>`, extraScripts: '<script src="assets/data/docs.js"></script><script src="assets/js/learn.js" defer></script>' }),

'pricing.html': () => ({ active: 'pricing', title: 'Pricing - Zone Studios', description: 'Zone Studios pricing and licences.', body: `
${pageHead('Pricing', esc(site.pricing.lead))}
<section class="band" style="padding-top:12px"><div class="wrap grid g2">
  ${site.pricing.plans.map(p => `<article class="card reveal"><h3>${esc(p.name)}</h3><p style="font:italic 800 42px var(--display);color:var(--ink);margin:8px 0">${esc(p.price)}</p><p>${esc(p.blurb)}</p>${ticks(p.includes.map(esc))}
    ${p.cta.href ? `<a class="btn ${p.primary ? 'red' : 'ghost'}" href="${esc(p.cta.href)}">${esc(p.cta.text)}</a>` : `<span class="pill">${esc(p.cta.text)}</span>`}</article>`).join('')}
</div><div class="wrap"><p class="note" style="margin-top:24px">${esc(site.pricing.note)}</p></div></section>` }),

'download.html': () => ({ title: 'Download Zone Studios for Mac and Windows', description: 'Download Zone Studios for macOS and Windows. System requirements and first-launch instructions.', body: `
${pageHead('Download Zone Studios', `Version ${esc(site.version)} for macOS and Windows.`)}
<section class="band" style="padding-top:12px"><div class="wrap grid g2">
  <article class="card"><h3>macOS</h3><p>macOS 12 or newer, Apple silicon or Intel.</p><p style="margin:16px 0"><a class="btn red" href="${esc(site.downloads.mac)}">Download for Mac</a></p>
    <p class="note">${esc(site.downloads.macNote)}</p></article>
  <article class="card"><h3>Windows</h3><p>Windows 10 or 11, 64-bit.</p><p style="margin:16px 0"><a class="btn red" href="${esc(site.downloads.win)}">Download for Windows</a></p>
    <p class="note">${esc(site.downloads.winNote)}</p></article>
</div>
<div class="wrap" style="margin-top:28px"><h2>Practice projects</h2><p>Used by the courses. Open them with FILE &gt; Open.</p>
  <ul class="ticks">${fs.readdirSync(path.join(SRC, 'practice')).filter(f => f.endsWith('.zsp')).sort().map(f => `<li><a href="practice/${encodeURI(f)}">${esc(f.replace('.zsp', ''))}</a></li>`).join('')}</ul>
  <h2 style="margin-top:28px">System requirements</h2>
  <table><tbody><tr><th>Memory</th><td>8 GB recommended</td></tr><tr><th>Audio</th><td>Core Audio on Mac. WASAPI on Windows (ASIO is planned).</td></tr><tr><th>Plugins</th><td>Audio Units (Mac) and VST3 (Mac and Windows)</td></tr><tr><th>Display</th><td>1280 x 800 or larger</td></tr></tbody></table>
</div></section>` }),

'updates.html': () => ({ active: 'updates', title: 'Updates - Zone Studios', description: "What's new in Zone Studios: release notes for every version.", body: `
${pageHead("What's new", 'Release notes. Everything listed here is in the app.')}
<section class="band" style="padding-top:12px"><div class="wrap" style="display:grid;gap:18px">${site.releases.map(r => `<article class="card reveal"><h3>${esc(r.version)} <span class="pill">${esc(r.date)}</span></h3>${ticks(r.items.map(esc))}</article>`).join('')}</div></section>` }),

'support.html': () => ({ active: 'support', title: 'Support - Zone Studios', description: 'Get help with Zone Studios: lessons, documentation, FAQ, in-app help and how to report a problem.', body: `
${pageHead('Support', 'Most answers are one click away. If something is broken, here is how to tell us so we can fix it fast.')}
<section class="band" style="padding-top:12px"><div class="wrap grid g3">
  <a class="card" href="learn/index.html">${icon('learn')}<h3>Learning center</h3><p>${lessonCount} lessons with walkthroughs and practice projects.</p></a>
  <a class="card" href="docs.html">${icon('search')}<h3>Documentation</h3><p>Searchable reference for every window and tool.</p></a>
  <a class="card" href="faq.html">${icon('keys')}<h3>FAQ</h3><p>Installing, plugins, audio settings, FL Studio projects.</p></a>
</div>
<div class="wrap" style="margin-top:32px"><h2>Help inside the app</h2>${ticks(['Hover over any control: the hint bar (top right) explains it', 'HELP > Tutorials walks you through the basics step by step', 'Cmd+K opens the Zone Assistant; Cmd+/ searches every command'])}
  <h2 style="margin-top:28px">Report a problem</h2><ol class="steps"><li>Note your version (HELP &gt; About) and your Mac or Windows version.</li><li>Write down the steps that cause the problem.</li><li>If it's about sound, press Cmd+L right after it happens: the Audio Logger saves the last 60 seconds.</li><li>Send it to us${site.contactEmail ? ` at <b>${esc(site.contactEmail)}</b> (<a href="mailto:${esc(site.contactEmail)}">email</a>)` : ' using the contact details on this page (support email opens at launch)'}.</li></ol>
</div></section>` }),

'faq.html': () => ({ active: 'faq', title: 'FAQ - Zone Studios', description: 'Frequently asked questions about Zone Studios.', body: `
${pageHead('Frequently asked questions', '')}
<section class="band" style="padding-top:0"><div class="wrap" style="display:grid;gap:12px;max-width:900px">${site.faq.map(([q, a]) => `<details class="card"><summary style="cursor:pointer;font-weight:700;font-size:18px">${esc(q)}</summary><p style="margin-top:12px">${esc(a)}</p></details>`).join('')}</div></section>` }),

'privacy.html': () => ({ title: 'Privacy - Zone Studios', description: 'Zone Studios privacy policy.', body: `${pageHead('Privacy', 'Short version: this website does not track you.')}
<section class="band" style="padding-top:0"><div class="wrap" style="max-width:860px">
<h3>This website</h3><p>No analytics, no advertising cookies, no account. Your lesson progress (which lessons you completed) is stored only in your browser's local storage and never sent anywhere; clearing your browser data removes it. Fonts are loaded from Google Fonts, which receives your IP address when the fonts load.</p>
<h3>The app</h3><p>Zone Studios works offline. It does not send usage data. Your projects, recordings and settings stay on your computer. If you use Live Session, the notes, patterns, mixer settings and the audio files you use in that session are sent through the session server to the people in your session, and the server keeps them only for the session.</p>
<h3>Changes</h3><p>If this changes, this page will say so, with the date.</p><p class="caption">Last updated ${esc(site.updated)}.</p></div></section>` }),

'terms.html': () => ({ title: 'Terms - Zone Studios', description: 'Zone Studios terms of use.', body: `${pageHead('Terms of use', 'Plain-language terms for using Zone Studios and this website.')}
<section class="band" style="padding-top:0"><div class="wrap" style="max-width:860px">
<h3>Your music is yours</h3><p>Everything you make with Zone Studios belongs to you. The sounds in the Zone Starter Kit are generated by the app and are yours to use in your music, including commercially. Kits you import remain under their own licences.</p>
<h3>Using the app</h3><p>You may install Zone Studios on computers you use. You may not resell or redistribute the app itself, or reverse engineer it beyond what the law allows.</p>
<h3>No warranty</h3><p>Zone Studios is provided as is. Keep backups of your projects (the app saves automatic backups in its Backup folder).</p>
<h3>Third-party plugins and formats</h3><p>Plugins you load are their makers' software under their licences. Opening FL Studio files does not include any Image-Line software.</p>
<p class="caption">Last updated ${esc(site.updated)}. ${esc(site.termsNote || '')}</p></div></section>` }),

'404.html': () => ({ title: 'Page not found - Zone Studios', description: 'This page does not exist.', body: `${pageHead('Lost in the zone', 'That page does not exist. Try the <a href="index.html">home page</a> or the <a href="learn/index.html">learning center</a>.')}` }),

'learn/index.html': () => ({ active: 'learn', title: 'Learning Center - Zone Studios', description: `${courses.length} free courses and ${lessonCount} lessons for Zone Studios: drums, 808s, piano roll, recording vocals, mixing, effects, automation and exporting.`, body: `
${pageHead('Learning center', `${courses.length} courses, ${lessonCount} lessons. Each lesson has a narrated walkthrough on real screenshots, written steps, shortcuts and, for many, a practice project. Your progress is saved in this browser.`,
  `<p style="margin-top:16px"><a class="btn red" id="resume" href="lesson.html">Start learning</a></p>`)}
<section class="band" style="padding-top:12px"><div class="wrap">
  <div class="learnbar"><label class="sr" for="q">Search lessons</label><input type="search" id="q" placeholder="Search lessons: 808, sidechain, punch in, chords...">
    <div class="chips" role="group" aria-label="Level">${['All', ...levels].map((l, i) => `<button class="chip" data-level="${l}" aria-pressed="${i === 0}">${l}</button>`).join('')}</div>
    <small id="count" style="color:var(--mute)"></small></div>
  <div id="catalog"></div>
  <h2 style="margin-top:40px">Keyboard shortcut reference</h2>
  <table class="stack"><thead><tr><th>Action</th><th>Mac</th><th>Windows</th></tr></thead><tbody>
  ${[['Play / stop', 'Space', 'Space'], ['Record', 'R', 'R'], ['Pattern / song', 'L', 'L'], ['Command search', 'Cmd+/', 'Ctrl+/'], ['Save', 'Cmd+S', 'Ctrl+S'], ['Save as', 'Shift+Cmd+S', 'Shift+Ctrl+S'], ['Open', 'Cmd+O', 'Ctrl+O'], ['Export', 'Cmd+E', 'Ctrl+E'], ['Undo / redo', 'Cmd+Z / Shift+Cmd+Z', 'Ctrl+Z / Shift+Ctrl+Z'], ['Audio Logger', 'Cmd+L', 'Ctrl+L'], ['Zone Assistant', 'Cmd+K', 'Ctrl+K'], ['Drum Pads / Keyboard', 'F2 / F3', 'F2 / F3'], ['New pattern', 'F4', 'F4'], ['Playlist / Rack / Piano Roll', 'F5 / F6 / F7', 'F5 / F6 / F7'], ['Browser / Mixer', 'F8 / F9', 'F8 / F9'], ['Quantize (Piano Roll)', 'Cmd+Q', 'Ctrl+Q'], ['Duplicate', 'Cmd+D', 'Ctrl+D'], ['Playlist tools', 'P E C T D', 'P E C T D']].map(r => `<tr>${r.map(c => `<td>${esc(c)}</td>`).join('')}</tr>`).join('')}
  </tbody></table><p class="caption">Every shortcut can be changed in HELP &gt; Keyboard shortcuts.</p>
</div></section>`, extraScripts: '<script src="../assets/data/courses.js"></script><script src="../assets/js/learn.js" defer></script>' }),

'learn/lesson.html': () => ({ active: 'learn', title: 'Lesson - Zone Studios Learn', description: 'A Zone Studios lesson with a narrated walkthrough, steps, shortcuts and a practice project.', body: `
<section class="band" style="padding-top:28px"><div class="wrap lesson">
  <nav class="chapters" id="chapters" aria-label="All lessons"></nav>
  <article id="lesson"><div id="body"></div></article>
</div></section>`, extraScripts: '<script src="../assets/data/courses.js"></script><script src="../assets/js/learn.js" defer></script>' }),
};

// ---------------------------------------------------------------- lesson data with timing + image sizes
const courseData = { levels, courses: courses.map(c => ({ ...c, lessons: c.lessons.map(l => {
  let t = 3;                                   // the intro card
  const scenes = l.scenes.map(s => {
    if (!shots[s.s]) throw new Error(`lesson ${c.id}/${l.id}: no screenshot "${s.s}"`);
    const out = { ...s, t, img: `../assets/img/${s.s}.png`, w: shots[s.s].w, h: shots[s.s].h }; t += s.dur; return out; });
  return { ...l, status: l.status || 'ready', scenes, duration: t + 3 };
}) })) };

// ---------------------------------------------------------------- production packages (one per lesson)
const vttTime = s => { const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, sec = s % 60; return `${String(h).padStart(2, '0')}:${String(m).padStart(2, '0')}:${sec.toFixed(3).padStart(6, '0')}`; };
function captions (scenes)
{
  // split each scene's narration into sentence cues spread across the scene
  const cues = [];
  for (const s of scenes)
  {
    const parts = s.vo.match(/[^.!?]+[.!?]+/g) || [s.vo];
    const total = parts.reduce((n, p) => n + p.length, 0);
    let at = s.t;
    for (const p of parts) { const d = s.dur * p.length / total; cues.push([at, at + d - 0.05, p.trim()]); at += d; }
  }
  return cues;
}
function production (c, l)
{
  const cues = captions(l.scenes);
  const vtt = 'WEBVTT\n\n' + cues.map(([a, b, t], i) => `${i + 1}\n${vttTime(a)} --> ${vttTime(b)}\n${t}\n`).join('\n');
  const srt = cues.map(([a, b, t], i) => `${i + 1}\n${vttTime(a).replace('.', ',')} --> ${vttTime(b).replace('.', ',')}\n${t}\n`).join('\n');
  const md = `# ${l.title}
Course: ${c.title} (${c.level})  |  Length: about ${fmt(l.duration)}  |  Practice project: ${l.practice || 'none'}

${l.summary}

## Chapter timestamps (for the video description)
${['0:00 Intro', ...l.scenes.map(s => `${fmt(s.t)} ${s.label}`), `${fmt(l.duration - 3)} Outro`].join('\n')}

## Recording setup
- Zone Studios ${site.version}, window at 1600 x 1000, theme: default, interface size 100%, smooth scrolling on.
- Start from ${l.practice ? `the practice project "${l.practice}"` : 'a new project from the Trap template'}.
- Hide the dock / taskbar. Record at 60 fps. Cursor highlight on, keystroke overlay on (shortcuts must be visible).
- Audio: record the app's output at 48 kHz; keep peaks under -6 dBFS so narration sits on top.

## Intro (3 s)
Standard Zone Studios intro (see production/README.md): the serpent coils into the logo, title card "${l.title}", course name below.

## Storyboard and script
| # | Time | Duration | Screen (what to record) | Highlight (control) | On-screen label | Voiceover |
|---|------|----------|-------------------------|---------------------|-----------------|-----------|
${l.scenes.map((s, i) => `| ${i + 1} | ${fmt(s.t)} | ${s.dur} s | ${s.shot} | ${s.label} - box ${s.box.join(', ')} on ${s.s}.png | ${s.label} | ${s.vo} |`).join('\n')}

## Full narration
${l.scenes.map(s => s.vo).join(' ')}

## Written steps (lesson page and video description)
${l.steps.map((s, i) => `${i + 1}. ${s}`).join('\n')}

${l.shortcuts.length ? `## Shortcuts shown on screen\n${l.shortcuts.map(([a, k]) => `- ${a}: ${k}${/Cmd/.test(k) ? ` (${k.replace(/Cmd/g, 'Ctrl')} on Windows)` : ''}`).join('\n')}\n` : ''}
## Outro (3 s)
Standard outro: the serpent uncoils across the frame, "Next: <next lesson title>", zonestudios learning center URL.

## Captions
${l.id}.vtt and ${l.id}.srt in this folder (generated from the narration and scene timing).
`;
  return { md, vtt, srt };
}

// ---------------------------------------------------------------- write everything
fs.rmSync(OUT, { recursive: true, force: true });
const copy = (from, to) => { fs.mkdirSync(path.dirname(to), { recursive: true }); fs.cpSync(from, to, { recursive: true }); };
copy(path.join(SRC, 'assets'), path.join(OUT, 'assets'));
copy(path.join(SRC, 'practice'), path.join(OUT, 'practice'));
if (fs.existsSync(path.join(SRC, 'downloads'))) copy(path.join(SRC, 'downloads'), path.join(OUT, 'downloads'));   // the installers, served by the site itself
fs.mkdirSync(path.join(OUT, 'assets/data'), { recursive: true });
fs.writeFileSync(path.join(OUT, 'assets/data/courses.js'), `// generated by tools/build.mjs from src/data/courses.mjs\nwindow.ZS_COURSES = ${JSON.stringify(courseData)};\n`);
fs.writeFileSync(path.join(OUT, 'assets/data/docs.js'), `// generated by tools/build.mjs\nwindow.ZS_DOCS = ${JSON.stringify(docs)};\n`);
fs.writeFileSync(path.join(OUT, 'assets/img/favicon.svg'), fs.readFileSync(path.join(SRC, 'assets/img/icons.svg'), 'utf8').replace(/<symbol id="logo" viewBox="0 0 64 64">([\s\S]*?)<\/symbol>[\s\S]*/, '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">$1</svg>').replace(/^<svg xmlns="http:\/\/www.w3.org\/2000\/svg">\s*/, ''));

for (const [file, make] of Object.entries(pages))
{
  const p = make();
  const out = path.join(OUT, file);
  fs.mkdirSync(path.dirname(out), { recursive: true });
  fs.writeFileSync(out, layout({ file, ...p }));
}
let nProd = 0;
for (const c of courseData.courses)
  for (const l of c.lessons)
  {
    if (l.status === 'planned') continue;
    const dir = path.join(OUT, 'learn/production', c.id);
    fs.mkdirSync(dir, { recursive: true });
    const p = production(c, l);
    fs.writeFileSync(path.join(dir, `${l.id}.md`), p.md);
    fs.writeFileSync(path.join(dir, `${l.id}.vtt`), p.vtt);
    fs.writeFileSync(path.join(dir, `${l.id}.srt`), p.srt);
    ++nProd;
  }
fs.copyFileSync(path.join(SRC, 'production-README.md'), path.join(OUT, 'learn/production/README.md'));
const base = (site.url || '').replace(/\/$/, '');
if (base) fs.writeFileSync(path.join(OUT, 'sitemap.xml'), `<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n${Object.keys(pages).filter(f => f !== '404.html').map(f => `  <url><loc>${base}/${f.replace(/index\.html$/, '')}</loc></url>`).join('\n')}\n</urlset>\n`);
fs.writeFileSync(path.join(OUT, 'robots.txt'), base ? `User-agent: *\nAllow: /\nSitemap: ${base}/sitemap.xml\n` : `User-agent: *\nAllow: /\n`);
console.log(`built ${Object.keys(pages).length} pages, ${nProd} lesson production packages -> ${path.relative(process.cwd(), OUT)}`);
