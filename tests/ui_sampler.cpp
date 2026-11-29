#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#define private public
#include "AppState.h"
#include "SamplerEditor.h"
#include "ProjectIO.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static void drag (Component& c, Point<float> a, Point<float> b, bool shift = false)
{
    auto src = Desktop::getInstance().getMainMouseSource();
    auto mods = shift ? ModifierKeys (ModifierKeys::shiftModifier | ModifierKeys::leftButtonModifier) : ModifierKeys (ModifierKeys::leftButtonModifier);
    auto t = Time::getCurrentTime();
    MouseEvent d (src, a, mods, 1, 0, 0, 0, 0, &c, &c, t, a, t, 1, false);
    c.mouseDown (d);
    for (int i = 1; i <= 8; ++i) { auto p = a + (b - a) * (i / 8.0f); MouseEvent m (src, p, mods, 1, 0,0,0,0, &c, &c, t, a, t, 1, false); c.mouseDrag (m); }
    MouseEvent u (src, b, ModifierKeys(), 1, 0,0,0,0, &c, &c, t, a, t, 1, false); c.mouseUp (u);
}
int main()
{
    ScopedJuceInitialiser_GUI init;
    auto wav = File::getSpecialLocation (File::tempDirectory).getChildFile ("zs_ui_808.wav");
    {   // 0.2 s silence, 1 s 55 Hz at 0.25, 0.3 s silence
        const int sr = 44100; AudioBuffer<float> buf (2, (int) (1.5 * sr)); buf.clear();
        for (int i = 0; i < sr; ++i) { float v = 0.25f * std::sin (2 * MathConstants<float>::pi * 55 * i / sr); buf.setSample (0, i + sr / 5, v); buf.setSample (1, i + sr / 5, v); }
        WavAudioFormat w; wav.deleteFile();
        std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (new FileOutputStream (wav), sr, 2, 24, {}, 0));
        wr->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
    }
    auto* st = new AppState();
    StringArray toasts; st->notify = [&] (const String& s) { toasts.add (s); };
    st->addChannel (AppState::makeSampler (wav));
    const int ch = (int) st->project.channels.size() - 1;
    auto& P = [&] () -> SamplerParams& { return st->project.channels[(size_t) ch].sampler; }();
    ignoreUnused (P);
    auto sp = [&] () -> SamplerParams& { return st->project.channels[(size_t) ch].sampler; };
    {
        SamplerEditor ed (*st, ch);
        ed.setBounds (0, 0, 900, 640);
        check (ed.wave.hasSample(), "waveform loaded");
        check (ed.mainKnobs.size() == 18, "18 main knobs (" + String (ed.mainKnobs.size()) + ")");
        check (ed.tabKnobs.size() == 10, "volume page has 10 knobs");
        // all child components inside the editor and non-overlapping knobs
        bool inside = true; for (auto* c : ed.getChildren()) if (c->isVisible() && ! ed.getLocalBounds().contains (c->getBounds())) { inside = false; std::printf ("  outside: %s %s\n", typeid(*c).name(), c->getBounds().toString().toRawUTF8()); }
        check (inside, "every visible control fits in the window");
        auto snap = [&] (const char* n) { auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f); File f ("/tmp/" + String (n) + ".png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o); };
        snap ("se_vol");
        // marker drag: start marker from x=0 to 20%
        auto& w = ed.wave; const float W = (float) w.getWidth();
        drag (w, { 1, 10 }, { W * 0.2f, 10 });
        check (std::abs (sp().start - 0.2f) < 0.02f, "dragging S marker moves sample start (" + String (sp().start) + ")");
        drag (w, { W - 1, 10 }, { W * 0.8f, 10 });
        check (std::abs (sp().end - 0.8f) < 0.02f, "dragging E marker moves sample end");
        // undo
        st->undo();
        check (sp().end > 0.99f, "undo restores end marker");
        // loop markers only when loop on
        ed.loopBox.setSelectedId (2, sendNotificationSync);
        check (sp().loop == SamplerParams::LoopForward, "loop combo -> loop forward");
        // envelope graph: drag decay/sustain point down to 30%
        auto& g = ed.graph; auto pts = g.points (sp().volEnv, g.totalTime (sp().volEnv)); auto a = g.plotArea();
        drag (g, pts[3], { pts[3].x + 30, a.getBottom() - 0.3f * a.getHeight() });
        check (std::abs (sp().volEnv.sustain - 0.3f) < 0.02f, "dragging sustain point sets sustain (" + String (sp().volEnv.sustain) + ")");
        ed.refreshValues();
        check (ed.tabKnobs[4]->value->getText().getFloatValue() > 0.28f && ed.tabKnobs[4]->value->getText().getFloatValue() < 0.32f, "SUSTAIN knob follows the graph");
        // knob -> param
        ed.tabKnobs[1]->k->setValue (0.25, sendNotificationSync);
        check (std::abs (sp().volEnv.attack - 0.25f) < 1e-4f, "ATTACK knob sets volume attack");
        // pitch tab
        ed.tabPitch.setToggleState (true, sendNotificationSync); ed.tabPitch.onClick();
        check (ed.tab == 1 && ed.tabKnobs.size() == 10, "pitch tab");
        ed.onB.setToggleState (true, sendNotificationSync); ed.onB.onClick();
        check (sp().pitchEnv.on && ! sp().filterEnv.on, "ON toggles only the pitch envelope");
        ed.tabKnobs[6]->k->setValue (24, sendNotificationSync);
        check (std::abs (sp().pitchEnv.amount - 24) < 1e-3f, "pitch amount knob");
        snap ("se_pitch");
        // copy pitch env -> paste on filter
        ed.copyB.onClick();
        ed.tabFilt.setToggleState (true, sendNotificationSync); ed.tabFilt.onClick();
        ed.pasteB.onClick();
        check (sp().filterEnv == sp().pitchEnv, "copy / paste envelope between pages");
        // LFO
        ed.tabLfo.setToggleState (true, sendNotificationSync); ed.tabLfo.onClick();
        check (ed.tab == 3 && ed.lfoView.isVisible() && ! ed.graph.isVisible() && ed.tabKnobs.size() == 4, "LFO page");
        ed.waveBox.setSelectedId (3, sendNotificationSync); ed.syncBox.setSelectedId (5, sendNotificationSync); ed.destBox.setSelectedId (2, sendNotificationSync);
        check (sp().lfo.wave == LfoParams::Square && sp().lfo.sync == 4 && sp().lfo.dest == LfoParams::ToFilter, "LFO wave/sync/dest combos");
        snap ("se_lfo");
        // main knobs: find by label
        auto knob = [&] (const String& n) -> MiniKnob* { for (auto* c : ed.mainKnobs) if (c->name->getText() == n) return c->k; return nullptr; };
        knob ("CHOKE GRP")->setValue (3, sendNotificationSync); check (sp().chokeGroup == 3, "choke group knob");
        knob ("PITCH st")->setValue (-5, sendNotificationSync); check (sp().pitch == -5, "pitch knob");
        knob ("VOLUME")->setValue (0.6, sendNotificationSync); check (std::abs (st->project.channels[(size_t) ch].volume - 0.6f) < 1e-4f, "channel volume knob");
        knob ("ROOT")->setValue (40, sendNotificationSync); check (st->project.channels[(size_t) ch].rootNote == 40, "root note knob");
        // typed value
        auto* cell = ed.mainKnobs[2]; cell->value->setText ("6.5 dB", sendNotificationSync);
        check (std::abs (sp().gainDb - 6.5f) < 0.11f, "typing a value into GAIN (" + String (sp().gainDb) + ")");
        // toggles
        ed.cutB.setToggleState (false, sendNotificationSync); ed.cutB.onClick(); check (! sp().cutItself, "CUT ITSELF toggle");
        ed.revB.setToggleState (true, sendNotificationSync); ed.revB.onClick(); check (sp().reverse, "REVERSE toggle");
        // trim + normalize
        st->edit ([&] (Project& p) { auto& s2 = p.channels[(size_t) ch].sampler; s2.start = 0; s2.end = 1; });
        ed.trimSilence();
        check (std::abs (sp().start - 0.2f / 1.5f) < 0.01f && std::abs (sp().end - 1.2f / 1.5f) < 0.01f, "TRIM SILENCE finds the sound (" + String (sp().start, 3) + " .. " + String (sp().end, 3) + ")");
        ed.normalize();
        check (std::abs (sp().gainDb - 12.04f) < 0.2f, "NORMALIZE: -12 dB peak -> +12 dB gain (" + String (sp().gainDb, 2) + ")");
        // the engine receives it
        st->engine.updateSynthParams (ch);
        // save / load keeps everything
        auto before = sp();
        File pf ("/tmp/zs_ui_test.zsp"); ProjectIO::save (*st, pf);
        AppState st2; ProjectIO::load (st2, pf, nullptr);
        auto& q = st2.project;
        check (q.channels[(size_t) ch].sampler.volEnv == before.volEnv && q.channels[(size_t) ch].sampler.lfo.sync == 4 && q.channels[(size_t) ch].sampler.chokeGroup == 3, "edited settings survive save / load");
        // undo across editor tracks
        ed.timerCallback();
        check (ed.loopBox.getSelectedId() == 2, "editor follows the project");
        std::printf ("toasts: %s\n", toasts.joinIntoString (" | ").toRawUTF8());
    }
    delete st;
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails ? 1 : 0;
}
