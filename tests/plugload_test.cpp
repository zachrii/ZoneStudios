#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "MainComponent.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static void pump (int ms) { auto end = Time::getMillisecondCounter() + (uint32) ms; while (Time::getMillisecondCounter() < end) MessageManager::getInstance()->runDispatchLoopUntil (10); }
static PluginDescription fakeSynth (const String& name)
{
    PluginDescription d; d.name = name; d.pluginFormatName = "Zone"; d.fileOrIdentifier = "zone:eq"; d.isInstrument = true; return d;
}
int main()
{
    auto home = File ("/tmp/zs_home_pl"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto* st = new AppState();
    st->engine.sampleRate = 48000; st->engine.blockSize = 512;
    // like an FL beat: two Serums with their own settings + a third plugin
    auto setup = [&]
    {
        st->project.channels.clear();
        MemoryBlock a ("aaaa", 4), b ("bbbb", 4);
        st->addChannel (AppState::makePluginChannel (fakeSynth ("Serum 2"), a));
        st->addChannel (AppState::makePluginChannel (fakeSynth ("Serum 2"), b));
        st->project.channels[1].name = "Serum 2 #2";
        st->addChannel (AppState::makePluginChannel (fakeSynth ("Spire"), {}));
    };
    int calls = 0, inFlight = 0, maxInFlight = 0, failFirstN = 1;
    st->createPluginHook = [&] (const PluginDescription& d, std::function<void (std::unique_ptr<AudioPluginInstance>, const String&)> cb)
    {
        ++calls; ++inFlight; maxInFlight = jmax (maxInFlight, inFlight);
        const bool fail = calls <= failFirstN;
        MessageManager::callAsync ([&, d, cb, fail]
        {
            --inFlight;
            if (st == nullptr) { cb (nullptr, "closed"); return; }
            if (fail) { cb (nullptr, "Serum 2 couldn't be created"); return; }
            st->createPlugin (d, cb);
        });
    };
    // 1. the very first plugin fails to start once (what the user saw): it's retried and every channel ends up working
    setup();
    StringArray reported; int doneCalls = 0;
    st->loadChannelPlugins ([&] (const StringArray& m) { reported = m; ++doneCalls; });
    st->loadChannelPlugins ([&] (const StringArray&) { ++doneCalls; });          // a second load while busy (e.g. the rack) is folded in
    pump (1500);
    check (maxInFlight == 1, "plugins start one at a time (" + String (maxInFlight) + " at once)");
    check (st->project.channels[0].plugin != nullptr && st->project.channels[1].plugin != nullptr && st->project.channels[2].plugin != nullptr, "first Serum failed once, was retried: all 3 instruments loaded");
    check (st->project.channels[0].plugin != st->project.channels[1].plugin, "the two Serums are separate instances");
    check (doneCalls == 2 && reported.isEmpty(), "both callers told when loading finished, nothing reported missing");
    check (! st->isLoadingPlugins(), "loader idle afterwards");
    // 2. a plugin that never starts: the channel says why, and the import report / notification gets a line
    setup(); calls = 0; failFirstN = 2; maxInFlight = 0;
    reported.clear();
    st->loadChannelPlugins ([&] (const StringArray& m) { reported = m; });
    pump (1500);
    check (st->project.channels[0].plugin == nullptr && st->project.channels[0].pluginError.contains ("couldn't be created"), "a plugin that fails twice keeps the reason on its channel");
    check (st->project.channels[1].plugin != nullptr && st->project.channels[2].plugin != nullptr, "the others still load");
    check (reported.size() == 1 && reported[0].contains ("didn't start") && reported[0].contains ("Double-click"), "the failure is reported: " + reported[0]);
    // 3. double-clicking the dead channel starts it again and opens it
    {
        int opened = -1; StringArray toasts;
        ChannelRack rack (*st); rack.setBounds (0, 0, 1000, 500);
        rack.onOpenInstrument = [&] (int c) { opened = c; };
        st->notify = [&] (const String& m) { toasts.add (m); };
        rack.openSettings (0);
        pump (1200);
        check (st->project.channels[0].plugin != nullptr && st->project.channels[0].pluginError.isEmpty(), "double-click on the dead channel started it");
        check (opened == 0, "and opened its window once it was ready");
        check (toasts.joinIntoString ("|").contains ("again"), "user is told it's starting again");
        st->notify = nullptr;
    }
    // 4. not installed: say so instead of doing nothing
    {
        st->project.channels.clear();
        PluginDescription d; d.name = "Nexus"; d.pluginFormatName = "VST3"; d.fileOrIdentifier = "/x/Nexus.vst3";
        st->addChannel (AppState::makePluginChannel (d, {}));
        StringArray m2; st->loadChannelPlugins ([&] (const StringArray& m) { m2 = m; }); pump (200);
        check (m2.size() == 1 && m2[0].startsWith ("Nexus") && ! m2[0].contains ("didn't start"), "an uninstalled plugin is listed as not installed");
        StringArray toasts; st->notify = [&] (const String& m) { toasts.add (m); };
        ChannelRack rack (*st); rack.setBounds (0, 0, 1000, 500); rack.openSettings (0);
        check (toasts.size() == 1 && toasts[0].contains ("isn't installed"), "double-click explains it isn't installed");
        st->notify = nullptr;
    }
    // 5. deleting the app state while a plugin is starting doesn't crash
    setup(); failFirstN = 0; calls = 0;
    st->loadChannelPlugins();
    delete st; st = nullptr;
    pump (600);
    check (true, "no crash when the project closes mid-load");
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
