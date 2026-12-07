// Voice Cloner: engine line parsing, file conversion, the job runner (with a stand-in engine), voices list and the window's rules
#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#define private public
#define protected public
#include "MainComponent.h"
#undef private
#undef protected
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }

static void waitFor (voice::Job& j, double seconds)
{
    const auto t0 = Time::getMillisecondCounterHiRes();
    while (! j.finished && Time::getMillisecondCounterHiRes() - t0 < seconds * 1000) Thread::sleep (20);
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    using namespace voice;

    // ---- engine output lines
    {
        auto p = parse ("PROGRESS 0.425 Training: round 5 of 20");
        check (p.kind == EngineLine::Progress && std::abs (p.value - 0.425) < 1e-9 && p.text == "Training: round 5 of 20", "PROGRESS lines give the fraction and the text");
        auto d = parse ("DONE {\"vocal\": \"/a/b.wav\"}");
        check (d.kind == EngineLine::Done && JSON::parse (d.text)["vocal"].toString() == "/a/b.wav", "DONE lines carry the files the job made");
        check (parse ("ERROR That voice has no model file.").kind == EngineLine::Error, "ERROR lines are recognised");
        check (parse ("100%|####| 3/3").kind == EngineLine::Other && parse ("PROGRESS 7 x").value == 1.0, "other lines are ignored and progress is clamped");
    }
    // ---- the engine script ships with the app and has every job
    {
        const auto s = script();
        check (s.contains ("def train(") && s.contains ("def convert(") && s.contains ("def warm(") && s.contains ("--cancel-file"), "engine script is bundled with train, convert, warm and cancel");
        check (s.contains ("(AI voice)"), "converted vocals are labelled as AI voice in their file name");
    }
    // ---- any readable audio becomes a WAV the engine can read, at its own rate
    const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("zs_voice"); dir.deleteRecursively(); dir.createDirectory();
    {
        const File aiff = dir.getChildFile ("in.aiff");
        { AiffAudioFormat f; std::unique_ptr<FileOutputStream> os (aiff.createOutputStream()); std::unique_ptr<AudioFormatWriter> w (f.createWriterFor (os.get(), 44100, 1, 24, {}, 0)); os.release();
          AudioBuffer<float> b (1, 44100); for (int i = 0; i < 44100; ++i) b.setSample (0, i, 0.5f * (float) std::sin (i * 0.05)); w->writeFromAudioSampleBuffer (b, 0, 44100); }
        const File wav = dir.getChildFile ("out.wav");
        check (toWav (aiff, wav), "an AIFF converts to WAV");
        AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (wav));
        check (r != nullptr && r->sampleRate == 44100 && r->lengthInSamples == 44100 && r->numChannels == 1 && r->usesFloatingPointData, "...keeping its length, rate and channels, as 32-bit float");
        check (! toWav (dir.getChildFile ("missing.mp3"), dir.getChildFile ("x.wav")), "a missing file reports failure instead of a silent WAV");
    }
    // ---- the job runner: progress, results, failures and STOP (with a stand-in engine)
    {
        Job ok ("ok", [] (Job& j) { j.runProcess ({ "/bin/sh", "-c", "echo 'PROGRESS 0.5 Halfway'; echo noise; echo 'DONE {\"vocal\":\"v.wav\"}'" }, 0.2, 0.8, "Working"); });
        ok.startThread(); waitFor (ok, 10);
        check (ok.finished && ! ok.failed && JSON::parse (ok.done)["vocal"].toString() == "v.wav" && std::abs (ok.progress - 0.8) < 1e-9, "a job reports its result and finishes at the top of its range");
        Job bad ("bad", [] (Job& j) { j.runProcess ({ "/bin/sh", "-c", "echo 'ERROR Add at least one audio file of the voice.'; exit 1" }, 0, 1, "Training"); });
        bad.startThread(); waitFor (bad, 10);
        check (bad.failed && bad.getStatus() == "Add at least one audio file of the voice.", "an engine error is shown to the user in plain words");
        Job crash ("crash", [] (Job& j) { j.runProcess ({ "/bin/sh", "-c", "echo boom; exit 3" }, 0, 1, "Converting"); });
        crash.startThread(); waitFor (crash, 10);
        check (crash.failed && crash.getStatus().contains ("last-error.log") && baseDir().getChildFile ("last-error.log").loadFileAsString().contains ("boom"), "a crash keeps the engine's last lines in a log");
        Job slow ("slow", [] (Job& j) { j.runProcess ({ "/bin/sh", "-c", "echo 'PROGRESS 0.1 Training'; exec sleep 30" }, 0, 1, "Training"); });
        slow.startThread(); Thread::sleep (300);
        const auto t0 = Time::getMillisecondCounterHiRes();
        slow.cancel(); waitFor (slow, 10);
        check (slow.finished && slow.failed && slow.getStatus() == "Stopped." && Time::getMillisecondCounterHiRes() - t0 < 5000, "STOP ends a running step within seconds");
    }
    // ---- voices on disk
    {
        voicesDir().deleteRecursively();
        voicesDir().getChildFile ("zed").createDirectory(); voicesDir().getChildFile ("zed").getChildFile ("voice.pth").create();
        voicesDir().getChildFile ("Amy").createDirectory(); voicesDir().getChildFile ("Amy").getChildFile ("voice.pth").create();
        voicesDir().getChildFile ("half trained").createDirectory();
        auto v = list();
        check (v.size() == 2 && v[0].name == "Amy" && v[1].name == "zed", "voices list only finished voices, sorted by name");
        check (safeName ("  my/voice:v2!  ") == "myvoicev2", "voice names are made safe for folders");
    }
    // ---- the window: no fake buttons, permission required, setup first
    {
        AppState st;
        baseDir().getChildFile ("ready.txt").deleteFile();
        VoiceCloner vc (st); vc.setSize (620, 520); vc.refresh();
        check (vc.setupB.isVisible() && ! vc.trainB.isVisible() && ! vc.convertB.isVisible(), "before setup only the setup button shows");
        // pretend the engine is installed
        baseDir().getChildFile ("ready.txt").create(); envPython().create(); applioDir().getChildFile ("core.py").create();
        vc.refreshVoices(); vc.refresh();
        check (! vc.setupB.isVisible() && vc.trainB.isVisible() && vc.convertB.isVisible(), "after setup the train and convert controls show");
        vc.nameE.setText ("my voice", sendNotification);
        check (! vc.trainB.isEnabled(), "training stays off until the permission box is ticked");
        vc.permission.setToggleState (true, sendNotification);
        check (vc.trainB.isEnabled(), "...and turns on once it is");
        check (vc.voiceBox.getNumItems() == 2 && vc.convertB.isEnabled(), "trained voices can be picked to convert a song");
        voicesDir().deleteRecursively(); vc.refreshVoices(); vc.refresh();
        check (! vc.convertB.isEnabled() && ! vc.deleteB.isEnabled(), "with no voices, convert and delete are off");
        Image img (Image::ARGB, 620, 520, true); Graphics g (img); vc.paintEntireComponent (g, false);
        bool inside = true; for (auto* c : vc.getChildren()) if (c->isVisible() && ! vc.getLocalBounds().contains (c->getBounds())) inside = false;
        check (inside, "every control fits in the window");
        bool helped = true; for (auto* c : vc.getChildren()) if (c->isVisible() && dynamic_cast<Button*> (c) && ! c->getProperties().contains ("zsHelp")) helped = false;
        check (helped, "every button has hover help");
        baseDir().deleteRecursively();
    }
    // ---- the app: Tools menu opens it, results land on new tracks
    {
        auto mcp = std::make_unique<MainComponent>(); auto& mc = *mcp; mc.setSize (1400, 860); auto& st = mc.st;
        check (mc.getMenuForIndex (0, "TOOLS").containsAnyActiveItems(), "Tools menu is there");
        auto tools = mc.getMenuForIndex (0, "TOOLS");
        bool listed = false; for (PopupMenu::MenuItemIterator it (tools); it.next();) if (it.getItem().itemID == 58) listed = true;
        check (listed, "Tools menu lists the Voice Cloner");
        mc.menuItemSelected (58, 0);
        check (mc.voicePanel.isVisible(), "the Voice Cloner window opens from the Tools menu");
        const File beat = dir.getChildFile ("song - instrumental.wav"), vocal = dir.getChildFile ("song - me vocal (AI voice).wav");
        for (auto& f : { beat, vocal }) { WavAudioFormat w; std::unique_ptr<FileOutputStream> os (f.createOutputStream()); std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (os.get(), 48000, 2, 24, {}, 0)); os.release();
            AudioBuffer<float> b (2, 48000); b.clear(); wr->writeFromAudioSampleBuffer (b, 0, 48000); }
        const size_t clips0 = st.project.clips.size();
        mc.addVoiceResult (vocal, beat);
        check (st.project.clips.size() == clips0 + 2 && st.project.clips.back().track != st.project.clips[st.project.clips.size() - 2].track, "the new vocal and the beat land on two new tracks");
    }
    dir.deleteRecursively();
    std::printf (fails ? "%d FAILED\n" : "ALL PASS\n", fails);
    return fails;
}
