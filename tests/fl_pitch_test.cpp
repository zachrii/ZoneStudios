// FL import keeps the pitch of 808s (root note, channel pitch, slides, cut), and the Sampler survives a project with no channels
#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#define protected public
#include "MainComponent.h"
#undef private
#undef protected
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }

struct Flp
{
    MemoryOutputStream ev;
    void byte (int id, int v)  { ev.writeByte ((char) id); ev.writeByte ((char) v); }
    void word (int id, int v)  { ev.writeByte ((char) id); ev.writeShort ((short) v); }
    void dword (int id, int v) { ev.writeByte ((char) id); ev.writeInt (v); }
    void data (int id, const MemoryOutputStream& d)
    {
        ev.writeByte ((char) id);
        auto n = (uint32) d.getDataSize();
        while (n >= 128) { ev.writeByte ((char) (n & 127 | 128)); n >>= 7; }
        ev.writeByte ((char) n); ev.write (d.getData(), d.getDataSize());
    }
    void utf16 (int id, const String& s)
    {
        MemoryOutputStream d; for (auto p = s.toUTF16(); ; ++p) { d.writeShort ((short) *p); if (*p == 0) break; }
        data (id, d);
    }
    void save (const File& f)
    {
        MemoryOutputStream o;
        o.write ("FLhd", 4); o.writeInt (6); o.writeShort (0); o.writeShort (1); o.writeShort (96);
        o.write ("FLdt", 4); o.writeInt ((int) ev.getDataSize()); o.write (ev.getData(), ev.getDataSize());
        f.replaceWithData (o.getData(), o.getDataSize());
    }
};
static void addNote (MemoryOutputStream& m, int pos, int len, int key, bool slide)
{
    m.writeInt (pos); m.writeShort ((short) (0x4000 | (slide ? 8 : 0))); m.writeShort (0); m.writeInt (len); m.writeShort ((short) key); m.writeShort (0);
    for (int b : { 120, 0, 64, 0, 64, 100, 128, 128 }) m.writeByte ((char) b);
}
static File makeFlp (const File& dir, const File& wav, int root, int cents, int cut)
{
    Flp f;
    { MemoryOutputStream v; v.write ("21.0.0.0", 9); f.data (199, v); }
    f.word (64, 0); f.byte (21, 0); f.utf16 (196, wav.getFullPathName()); f.utf16 (203, "808 test");
    if (root >= 0) f.dword (135, root);
    f.dword (132, cut | (cut << 16));
    MemoryOutputStream lv; for (int x : { 6400, 10000, cents, 256, 0, 0 }) lv.writeInt (x); f.data (219, lv);
    f.word (65, 1);
    MemoryOutputStream n; addNote (n, 96, 48, 53, true); addNote (n, 96, 48, 60, false); addNote (n, 0, 48, 60, false); f.data (224, n);
    auto out = dir.getChildFile ("t" + String (root) + "_" + String (cents) + ".flp"); f.save (out); return out;
}
static double hz (const std::vector<float>& x, int from, int to, double sr)
{
    int n = 0, first = -1, last = -1;
    for (int i = from + 1; i < to; ++i) if (x[(size_t) i - 1] < 0 && x[(size_t) i] >= 0) { if (first < 0) first = i; else ++n; last = i; }
    return n > 0 ? n * sr / (last - first) : 0;
}

int main()
{
    auto home = File ("/tmp/zs_home_flp"); home.deleteRecursively(); home.createDirectory(); home.getChildFile ("Library").createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    setenv ("CFFIXED_USER_HOME", home.getFullPathName().toRawUTF8(), 1);      // macOS ignores HOME; never touch the owner's real settings
    ScopedJuceInitialiser_GUI init;
    const double sr = 44100;
    auto wav = home.getChildFile ("808 test.wav");
    AudioBuffer<float> buf (1, (int) sr * 3);
    for (int i = 0; i < buf.getNumSamples(); ++i) buf.setSample (0, i, 0.5f * std::sin (MathConstants<float>::twoPi * 110.0f * (float) i / (float) sr));
    { WavAudioFormat w; std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (new FileOutputStream (wav), sr, 1, 24, {}, 0)); wr->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples()); }

    auto play = [&] (const Channel& c, int key) {
        SamplerInstrument s; s.prepare (sr); s.params = c.sampler;
        s.setSample (std::make_shared<AudioBuffer<float>> (buf), sr, c.rootNote);
        s.noteOn (key, 1.0f);
        std::vector<float> out (22050), r (22050); s.render (out.data(), r.data(), 22050);
        return hz (out, 4000, 22050, sr); };

    for (auto [root, cents, want] : { std::tuple<int, int, double> { -1, 0, 110.0 }, { 48, 0, 220.0 }, { -1, -1200, 55.0 }, { -1, 50, 110.0 * std::exp2 (50.0 / 1200.0) } })
    {
        AppState st; fl::Report rep; String err;
        const bool ok = fl::importProject (st, makeFlp (home, wav, root, cents, 0), rep, err) && ! st.project.channels.empty();
        check (ok, "imports (root " + String (root) + ", pitch " + String (cents) + ") " + err);
        if (! ok) continue;
        const double got = play (st.project.channels[0], 60);
        check (std::abs (got - want) < want * 0.01, "FL C5 on an \"808\" file plays " + String (want, 1) + " Hz (got " + String (got, 1) + ")");
        if (root < 0 && cents == 0)
        {
            check (! st.project.channels[0].sampler.cutItself, "cut off in FL stays off");
            const auto& ns = st.project.patterns[0].forChannel (0);
            check (ns.size() == 3 && ! ns[0].slide && ! ns[1].slide && ns[2].slide && ns[2].pitch == 53 && ns[1].start == ns[2].start, "slide notes stay slides, after the note they bend");
        }
    }
    {   AppState st; fl::Report rep; String err; fl::importProject (st, makeFlp (home, wav, -1, 1, 3), rep, err);
        check (! st.project.channels.empty() && st.project.channels[0].sampler.cutItself, "cut itself in FL stays on"); }
    {   // a ringing tail must not steal the slide from the note being held
        SamplerInstrument s; s.prepare (sr); s.params.setFollowNoteLength (true); s.params.volEnv.release = 2.0f; s.setSample (std::make_shared<AudioBuffer<float>> (buf), sr, 60);
        std::vector<float> l (4096), r (4096);
        s.noteOn (72, 1.0f); s.render (l.data(), r.data(), 4096); s.noteOff (72);
        s.noteOn (60, 1.0f); s.render (l.data(), r.data(), 4096); s.noteOn (48, 1.0f, true);
        bool right = false, wrong = false;
        for (auto& v : s.voices) if (v.active) { if (v.released && v.targetNote == 48) wrong = true; if (! v.released && v.targetNote == 48) right = true; }
        check (right && ! wrong, "a slide bends the held note, not an older tail"); }
    check (AppState::makeSampler (wav).rootNote == 36, "an 808 you add yourself keeps Zone's own root");
    {
        AppState st; st.addChannel (AppState::makeSampler (wav));
        SamplerEditor ed (st, (int) st.project.channels.size() - 1);
        Image im (Image::ARGB, 900, 640, true);
        ProjectIO::applyTemplate (st, "Empty");
        { Graphics g (im); ed.paintEntireComponent (g, true); }
        check (st.project.channels.empty(), "Sampler open on an empty project draws without crashing");
        std::vector<Channel>().swap (st.project.channels);
        { Graphics g (im); ed.paintEntireComponent (g, true); }
        check (true, "...also when the list was never filled");
    }
    {   // pattern clips that start partway in, and mixer stereo separation
        Flp f; { MemoryOutputStream v; v.write ("21.0.0.0", 9); f.data (199, v); }
        f.word (64, 0); f.byte (21, 0); f.utf16 (196, wav.getFullPathName()); f.utf16 (203, "808 test");
        f.word (65, 1); MemoryOutputStream n; addNote (n, 0, 48, 60, false); addNote (n, 768, 48, 62, false); f.data (224, n);
        MemoryOutputStream pl;
        for (auto [pos, off] : { std::pair<int, int> { 0, -1 }, { 768, 768 } })
        { pl.writeInt (pos); pl.writeShort (20480); pl.writeShort (20481); pl.writeInt (384); pl.writeShort (499); pl.writeShort (0); pl.writeShort (0); pl.writeShort (0x40); pl.writeInt (0); pl.writeInt (off); pl.writeInt (off < 0 ? -1 : off + 384); for (int i = 0; i < 28; ++i) pl.writeByte (0); }
        f.data (233, pl);
        MemoryOutputStream z; z.writeInt (0); f.data (236, z); f.data (236, z); f.data (236, z);
        MemoryOutputStream m; for (auto [ins, sep] : { std::pair<int, int> { 1, -32 }, { 2, 64 } }) { m.writeInt (0); m.writeByte ((char) 194); m.writeByte (0); m.writeShort ((short) (ins << 6)); m.writeInt (sep); }
        f.data (225, m);
        auto file = home.getChildFile ("clips.flp"); f.save (file);
        AppState st; fl::Report rep; String err; const bool ok = fl::importProject (st, file, rep, err);
        auto& c = st.project.clips;
        check (ok && c.size() == 2 && c[0].offsetSec == 0 && c[1].offsetSec == 32, "a clip that starts 8 beats into its pattern keeps that start " + err);
        if (ok && c.size() == 2)
        {
            st.engine.random.setSeed (1); std::vector<Engine::On> ons;
            st.engine.collectNotes (st.project.patterns[0], c[1].offsetSec, c[1].offsetSec + 1, c[1].start, 0.001, c[1].start + c[1].length, ons);
            check (ons.size() == 1 && ons[0].pitch == 62, "...and plays the notes from there, not from the start");
        }
        check (std::abs (st.project.mixer[1]->width - 1.5f) < 0.001f && st.project.mixer[2]->width == 0.0f, "FL stereo separation: -32 is wider, 64 is mono");
    }
    {   // FL slide: lasts as long as its note, and the held note still ends on its own
        SamplerInstrument s; s.prepare (sr); s.params.setFollowNoteLength (true); s.setSample (std::make_shared<AudioBuffer<float>> (buf), sr, 60);
        std::vector<float> l (22050), r (22050);
        s.nextSlideSec = 0.2f; s.noteOn (72, 1.0f, true); bool any = false; for (auto& v : s.voices) any |= v.active; check (! any, "an FL slide on its own makes no sound");
        s.nextSlideSec = 0; s.noteOn (60, 1.0f); s.nextSlideSec = 0.2f; s.noteOn (72, 1.0f, true); s.nextSlideSec = 0;
        s.render (l.data(), r.data(), (int) (sr * 0.1)); float at = 0; for (auto& v : s.voices) if (v.active) at = v.curNote;
        check (std::abs (at - 66) < 0.1f, "halfway through the slide it is halfway there (" + String (at, 2) + ")");
        s.render (l.data(), r.data(), (int) (sr * 0.11)); for (auto& v : s.voices) if (v.active) at = v.curNote;
        s.noteOff (72); bool held = false; for (auto& v : s.voices) held |= v.active && ! v.released;
        s.noteOff (60); bool rel = true; for (auto& v : s.voices) rel &= ! v.active || v.released;
        check (std::abs (at - 72) < 0.01f && held && rel, "the slide arrives, and the held note's own end stops it");
        Note n; n.slide = n.slideFull = true; AppState st; st.edit ([&] (Project& p) { p.channels.push_back (AppState::makeSampler (wav)); p.patterns[0].forChannel ((int) p.channels.size() - 1) = { n }; });
        const int ch = (int) st.project.channels.size() - 1; auto zsp = home.getChildFile ("s.zsp"); ProjectIO::save (st, zsp); AppState st2; ProjectIO::load (st2, zsp, nullptr);
        auto& b = st2.project.patterns[0].forChannel (ch); check (b.size() == 1 && b[0].slide && b[0].slideFull, "slides survive save and reopen"); }
    {   // Zone EQ 7: real measured cuts
        auto gainAt = [&] (ZoneEQ7& eq, double f, double rate) {
            eq.prepareToPlay (rate, 512); AudioBuffer<float> b (2, 512); MidiBuffer mb; double in = 0, o = 0; int64 t = 0;
            for (int k = 0; k < (int) (rate * 1.5 / 512); ++k)
            {
                const bool on = t >= (int64) rate; for (int i = 0; i < 512; ++i, ++t) { const float v = 0.25f * (float) std::sin (MathConstants<double>::twoPi * f * (double) t / rate); b.setSample (0, i, v); b.setSample (1, i, v); if (on) in += (double) v * v; }
                eq.processBlock (b, mb); if (on) for (int i = 0; i < 512; ++i) o += (double) b.getSample (0, i) * b.getSample (0, i);
            }
            return 10.0 * std::log10 (jmax (1e-14, o) / in); };
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            ZoneEQ7 eq; *eq.bands[0].type = ZoneEQ7::HighPass; *eq.bands[0].freq = 200.0f; *eq.bands[0].slope = ZoneEQ7::Steep48;
            const double oct = gainAt (eq, 100, rate), cut = gainAt (eq, 200, rate), pass = gainAt (eq, 2000, rate);
            check (oct < -46 && oct > -50 && std::abs (cut + 3) < 0.6 && std::abs (pass) < 0.2, "48 steep low cut at " + String (rate) + ": octave below " + String (oct, 1) + " dB, cutoff " + String (cut, 1) + ", highs " + String (pass, 2));
        }
        ZoneEQ7 g; *g.bands[0].type = ZoneEQ7::HighPass; *g.bands[0].freq = 200.0f; *g.bands[0].slope = ZoneEQ7::Gentle48;
        check (std::abs (gainAt (g, 200, sr) + 12) < 0.6, "48 gentle is -12 dB at the cutoff");
        ZoneEQ7 p; *p.bands[3].gain = 6.0f; *p.bands[3].freq = 1000.0f; check (std::abs (gainAt (p, 1000, sr) - 6) < 0.2 && std::abs (p.responseDb (1000) - 6) < 0.1, "a peak boosts by what the knob says, and the curve agrees");
        ZoneEQ7 sh; *sh.bands[0].gain = -12.0f; *sh.bands[0].freq = 300.0f; check (std::abs (gainAt (sh, 30, sr) + 12) < 0.8 && std::abs (gainAt (sh, 5000, sr)) < 0.2, "low shelf");
        ZoneEQ7 flat; check (std::abs (gainAt (flat, 440, sr)) < 0.001, "flat when nothing is set");
        MemoryBlock mb; p.getStateInformation (mb); ZoneEQ7 q; q.setStateInformation (mb.getData(), (int) mb.getSize()); check (std::abs (q.bands[3].gain->get() - 6) < 0.001f && std::abs (q.bands[3].freq->get() - 1000) < 0.1f, "settings save and load");
        // FL Parametric EQ 2 block, values as in a real project: high pass, steep 8
        MemoryOutputStream e; e.writeInt (8);
        for (auto row : { std::array<int, 7> { 395, -184, 0, 0, -520, 50, -950 }, { 20959, 7228, 25486, 32768, 64210, 64613, 64901 }, { 36068, 41796, 25412, 25412, 47712, 7456, 36068 }, { 3, 0, 0, 0, 0, 0, 1 }, { -3, 0, 0, 0, 0, 0, -3 } }) for (int v : row) e.writeInt (v);
        MemoryBlock out; const bool ok = fl::eq2State (e.getMemoryBlock(), out); ZoneEQ7 im; im.setStateInformation (out.getData(), (int) out.getSize());
        check (ok && im.bands[0].type->getIndex() == ZoneEQ7::HighPass && im.bands[0].slope->getIndex() == ZoneEQ7::Steep48 && std::abs (im.bands[0].freq->get() - 182.2f) < 1.0f && im.bands[1].type->getIndex() == ZoneEQ7::Off, "FL EQ 2 settings come across (" + String (im.bands[0].freq->get(), 1) + " Hz)");
        check (gainAt (im, 60, sr) < -60, "...and really remove the lows: " + String (gainAt (im, 60, sr), 1) + " dB at 60 Hz");
        MemoryOutputStream bad; for (int i = 0; i < 40; ++i) bad.writeInt (0x7fffffff); check (! fl::eq2State (bad.getMemoryBlock(), out), "an unknown layout is refused, not guessed");
        std::unique_ptr<AudioProcessorEditor> ed (im.createEditor()); Image pic (Image::ARGB, ed->getWidth(), ed->getHeight(), true); { Graphics gr (pic); ed->paintEntireComponent (gr, true); }
        auto* z0 = dynamic_cast<ZoneEQ7Editor*> (ed.get()); int lit = 0; const double at = 165.0;      // on the slope, away from the dots and the grid
        { const int cx = roundToInt (z0->xFor (at)), cy = roundToInt (z0->yFor (im.responseDb (at))); for (int y = cy - 4; y <= cy + 4; ++y) { auto px = pic.getPixelAt (cx, y); lit += px.getRed() > 200 && px.getRed() > px.getGreen() + 80; } }
        check (lit > 0, "the EQ curve is drawn");
        auto* z = dynamic_cast<ZoneEQ7Editor*> (ed.get()); z->select (6); z->mouseDown (MouseEvent (Desktop::getInstance().getMainMouseSource(), z->dot (3), ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, z, z, Time(), z->dot (3), Time(), 1, false));
        check (z->band == 3 && z->dragging, "clicking a dot selects its band"); im.editorBeingDeleted (ed.get());
        if (auto png = SystemStats::getEnvironmentVariable ("ZS_EQ_PNG", {}); png.isNotEmpty()) { FileOutputStream o { File (png) }; PNGImageFormat().writeImageToStream (pic, o); }
    }
    for (auto& flp : File (SystemStats::getEnvironmentVariable ("ZS_TEST_FLP_DIR", "/nowhere")).findChildFiles (File::findFiles, false, "whitemask*.flp"))
    {
        AppState st; fl::Report rep; String err; fl::importProject (st, flp, rep, err); MessageManager::getInstance()->runDispatchLoopUntil (300);
        int off = 0, slides = 0, wide = 0, eqs = 0; for (auto& c : st.project.clips) off += c.kind == Clip::PatternClip && c.offsetSec > 0;
        for (auto& pt : st.project.patterns) for (auto& v : pt.notes) for (auto& n : v) slides += n.slideFull;
        for (auto& t : st.project.mixer) { wide += t->width > 1.2f; for (auto& s : t->slots) if (auto* q = dynamic_cast<ZoneEQ7*> (s.get())) { ++eqs; if (eqs < 3) std::printf ("      EQ band 1: type %d, %.0f Hz, slope %d\n", q->bands[0].type->getIndex(), q->bands[0].freq->get(), q->bands[0].slope->getIndex()); } }
        check (off >= 6 && slides == 3 && wide == 8 && eqs == 2, "whitemask.flp: " + String (off) + " clips start partway in, " + String (slides) + " slides, " + String (wide) + " wide inserts, " + String (eqs) + " EQs with settings");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
