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
static double timePaint (Component& c, int reps)
{
    Image img (Image::ARGB, c.getWidth(), c.getHeight(), true);
    Graphics g (img);
    const auto t0 = Time::getMillisecondCounterHiRes();
    for (int i = 0; i < reps; ++i) c.paintEntireComponent (g, true);
    return (Time::getMillisecondCounterHiRes() - t0) / reps;
}
int main (int argc, char** argv)
{
    auto home = File ("/tmp/zs_home7"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto mc = std::make_unique<MainComponent>();
    mc->setSize (1600, 1000);
    auto& st = mc->st;
    // a heavy project: 24 channels, 40 patterns (dense hats + melodies), 900 clips, 30 audio clips, automation
    st.edit ([] (Project& p)
    {
        p.channels.clear();
        for (int c = 0; c < 24; ++c) { Channel ch; ch.name = "Ch " + String (c); ch.type = c % 3 == 0 ? InstType::Synth : InstType::Drum; ch.colour = col::channelColour (c); p.channels.push_back (ch); }
        p.patterns.clear();
        Random r (1);
        for (int i = 0; i < 40; ++i)
        {
            Pattern pt; pt.name = "P" + String (i); pt.lengthSteps = 64;
            for (int c = 0; c < 24; ++c) for (int s = 0; s < 64; ++s) if (r.nextFloat() < 0.35f) pt.forChannel (c).push_back (mkNote (48 + r.nextInt (24), s + (c % 2 ? 0.5 : 0), 0.5 + r.nextInt (4), 0.8f));
            p.patterns.push_back (pt);
        }
        for (int i = 0; i < 30; ++i) { auto a = std::make_shared<AudioAsset>(); a->name = "A" + String (i); a->buffer.setSize (2, 44100 * 8); a->buffer.clear(); for (int k = 0; k < a->buffer.getNumSamples(); k += 7) a->buffer.setSample (0, k, r.nextFloat() - 0.5f); p.assets.push_back (a); }
        p.clips.clear();
        for (int i = 0; i < 900; ++i) { Clip c; c.kind = Clip::PatternClip; c.track = i % 20; c.start = (i / 20) * 64.0; c.length = 64; c.pattern = i % 40; p.clips.push_back (c); }
        for (int i = 0; i < 30; ++i) { Clip c; c.kind = Clip::AudioClip; c.track = 20 + i % 5; c.start = i * 64.0; c.length = 64; c.asset = i; p.clips.push_back (c); }
        for (int i = 0; i < 10; ++i) { Clip c; c.kind = Clip::AutomationClip; c.track = 26; c.start = i * 256.0; c.length = 256; for (int k = 0; k < 64; ++k) c.points.push_back ({ k * 4.0, r.nextFloat(), 0 }); p.clips.push_back (c); }
    }, true);
    st.engine.currentPattern = 3; st.selectChannel (1);
    MessageManager::getInstance()->runDispatchLoopUntil (100);
    mc->rackPanel.setBounds (40, 40, 1020, 430);
    mc->pianoPanel.setBounds (70, 70, 1150, 600);
    mc->mixerPanel.setBounds (20, 400, 1500, 520);
    struct V { const char* name; Component* c; } views[] = {
        { "Playlist (900 clips, zoomed out)", &mc->playlist }, { "Channel Rack (24 rows)", &mc->rack }, { "Piano Roll (dense)", &mc->piano },
        { "Mixer", &mc->mixer }, { "Browser", &mc->browser } };
    mc->playlist.setZoom (1.0f);
    for (auto& v : views) { v.c->setSize (jmax (600, v.c->getWidth()), jmax (400, v.c->getHeight())); std::printf ("%-36s %7.2f ms / paint  (%dx%d)\n", v.name, timePaint (*v.c, 10), v.c->getWidth(), v.c->getHeight()); }
    mc->playlist.setZoom (8.0f);
    std::printf ("%-36s %7.2f ms / paint\n", "Playlist (zoomed in)", timePaint (mc->playlist, 10));
    std::printf ("%-36s %7.2f ms / paint\n", "Whole window", timePaint (*mc, 3));
    // engine CPU for this project, pattern mode, 512-sample blocks at 48 kHz
    st.engine.sampleRate = 48000; st.engine.blockSize = 512; st.engine.prepareAll();
    st.engine.playing = true;
    AudioBuffer<float> out (2, 512);
    const auto t0 = Time::getMillisecondCounterHiRes();
    for (int b = 0; b < 400; ++b) { out.clear(); float* const o[] = { out.getWritePointer (0), out.getWritePointer (1) }; st.engine.audioDeviceIOCallbackWithContext (nullptr, 0, o, 2, 512, {}); }
    const double ms = (Time::getMillisecondCounterHiRes() - t0) / 400, budget = 512.0 / 48.0;
    std::printf ("%-36s %7.3f ms / block = %.1f%% of one core\n", "Engine (24 channels, dense)", ms, ms / budget * 100);
    ignoreUnused (argc, argv);
    return 0;
}
