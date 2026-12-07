// Zone Studios - Voice Cloner: learn a voice from songs or vocals, then re-sing any song's vocal in that voice.
// The heavy lifting runs outside the app in its own Python, set up once on first use:
//   uv (astral.sh, MIT) installs Python 3.11; Applio (MIT) trains and converts voices; Demucs (MIT) splits vocals from beats.
// The app talks to Source/voice/zonevoice.py by command line; that script prints PROGRESS / DONE / ERROR lines.
#pragma once
#include "AppState.h"
#if __has_include(<BinaryData.h>)
 #include <BinaryData.h>
 #define ZS_VOICE_EMBEDDED 1
#endif

namespace zs
{
namespace voice
{
constexpr const char* kApplioTag = "3.7.2";
constexpr const char* kUvVersion = "0.13.13";
constexpr int64 kSpaceNeeded = (int64) 8 << 30;    // the install is ~4 GB; leave room for training files

inline File baseDir() { return AppState::appDataDir().getChildFile ("Voice Cloner"); }
inline File voicesDir() { return baseDir().getChildFile ("voices"); }
inline File applioDir() { return baseDir().getChildFile ("applio"); }
inline File scriptFile() { return baseDir().getChildFile ("zonevoice.py"); }
inline File envPython()
{
   #if JUCE_WINDOWS
    return baseDir().getChildFile ("env").getChildFile ("Scripts").getChildFile ("python.exe");
   #else
    return baseDir().getChildFile ("env").getChildFile ("bin").getChildFile ("python");
   #endif
}
inline bool isReady() { return baseDir().getChildFile ("ready.txt").existsAsFile() && envPython().existsAsFile() && applioDir().getChildFile ("core.py").existsAsFile(); }

// the engine script ships inside the app; it is rewritten before every job so a new Zone version brings its new script
inline String script()
{
   #if ZS_VOICE_EMBEDDED
    return String::fromUTF8 (BinaryData::zonevoice_py, BinaryData::zonevoice_pySize);
   #else
    return File (__FILE__).getSiblingFile ("voice").getChildFile ("zonevoice.py").loadFileAsString();
   #endif
}
inline bool writeScript() { baseDir().createDirectory(); return script().isNotEmpty() && scriptFile().replaceWithText (script()); }

struct Voice { String name; File dir; };
inline Array<Voice> list()
{
    Array<Voice> v;
    for (auto& d : voicesDir().findChildFiles (File::findDirectories, false))
        if (d.getChildFile ("voice.pth").existsAsFile()) v.add ({ d.getFileName(), d });
    std::sort (v.begin(), v.end(), [] (const Voice& a, const Voice& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    return v;
}
inline String safeName (const String& s) { return s.retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _-").trim().substring (0, 40); }

// Any file the app can read (WAV, MP3, AIFF, FLAC, OGG, M4A on Mac...) -> 32-bit float WAV at its own rate, so the engine needs no ffmpeg
inline bool toWav (const File& in, const File& out, double maxSeconds = 60.0 * 15)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (in));
    if (r == nullptr || r->lengthInSamples <= 0) return false;
    const int chs = (int) jlimit (1u, 2u, r->numChannels);
    out.deleteFile();
    std::unique_ptr<FileOutputStream> os (out.createOutputStream());
    if (os == nullptr) return false;
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), r->sampleRate, (unsigned) chs, 32, {}, 0));
    if (w == nullptr) return false;
    os.release();
    const int64 total = jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * maxSeconds));
    return w->writeFromAudioReader (*r, 0, total);
}

// one line of engine output
struct EngineLine { enum Kind { Other, Progress, Done, Error } kind = Other; double value = 0; String text; };
inline EngineLine parse (const String& raw)
{
    EngineLine l; const auto s = raw.trim();
    if (s.startsWith ("PROGRESS ")) { l.kind = EngineLine::Progress; auto rest = s.substring (9); l.value = jlimit (0.0, 1.0, rest.upToFirstOccurrenceOf (" ", false, false).getDoubleValue()); l.text = rest.fromFirstOccurrenceOf (" ", false, false); }
    else if (s.startsWith ("DONE ")) { l.kind = EngineLine::Done; l.text = s.substring (5); }
    else if (s.startsWith ("ERROR ")) { l.kind = EngineLine::Error; l.text = s.substring (6); }
    else l.text = s;
    return l;
}

// ------------------------------------------------------------------------------------------------ background job
// Runs on its own thread; the window reads its progress with a timer. Never touches the UI or the audio engine.
class Job : public Thread
{
public:
    Job (const String& name, std::function<void (Job&)> w) : Thread (name), work (std::move (w)) {}
    ~Job() override { cancel(); stopThread (15000); }

    void run() override { work (*this); finished = true; }

    std::atomic<double> progress { 0 };
    std::atomic<bool> finished { false }, failed { false };
    void setStatus (const String& s) { const ScopedLock l (lock); status = s; }
    String getStatus() const { const ScopedLock l (lock); return status; }
    void fail (const String& why) { setStatus (why); failed = true; }
    String done;                           // the engine's DONE json; read after `finished`
    double startedMs = Time::getMillisecondCounterHiRes();

    // asks the running step to stop: the engine sees the cancel file and stops everything it started
    void cancel()
    {
        signalThreadShouldExit();
        const ScopedLock l (lock);
        if (cancelFile != File()) cancelFile.create();     // the engine stops itself and everything it started
        else if (proc != nullptr) proc->kill();            // other programs (the installer) are stopped directly
    }

    // runs a program, mapping its PROGRESS lines into lo..hi; false on failure (status says why)
    bool runProcess (StringArray cmd, double lo, double hi, const String& label, bool engine = false)
    {
        if (threadShouldExit()) return false;
        File cf;
        if (engine)
        {
            cf = baseDir().getChildFile ("cancel-" + String (Time::currentTimeMillis()));
            cmd.add ("--cancel-file"); cmd.add (cf.getFullPathName());
        }
        setStatus (label); progress = lo;
        ChildProcess p;
        if (! p.start (cmd, ChildProcess::wantStdOut | ChildProcess::wantStdErr)) { fail ("Couldn't start " + File (cmd[0]).getFileName() + "."); return false; }
        { const ScopedLock l (lock); proc = &p; cancelFile = cf; }
        if (threadShouldExit()) cancel();       // STOP pressed while this step was starting
        String pending; StringArray tail; String errorText;
        char buf[4096];
        for (;;)
        {
            const int n = p.readProcessOutput (buf, sizeof (buf));
            if (n <= 0) break;
            pending += String::fromUTF8 (buf, n);
            for (int k; (k = pending.indexOfAnyOf ("\r\n")) >= 0;)
            {
                const auto ln = pending.substring (0, k); pending = pending.substring (k + 1);
                if (ln.trim().isEmpty()) continue;
                tail.add (ln); if (tail.size() > 30) tail.remove (0);
                const auto l = parse (ln);
                if (l.kind == EngineLine::Progress) { progress = lo + (hi - lo) * l.value; if (l.text.isNotEmpty()) setStatus (l.text); }
                else if (l.kind == EngineLine::Done) done = l.text;
                else if (l.kind == EngineLine::Error) errorText = l.text;
            }
        }
        p.waitForProcessToFinish (5000);
        { const ScopedLock l (lock); proc = nullptr; cancelFile = File(); }
        cf.deleteFile();
        const bool ok = ! threadShouldExit() && p.getExitCode() == 0 && errorText.isEmpty();
        if (! ok)
        {
            baseDir().createDirectory();
            baseDir().getChildFile ("last-error.log").replaceWithText (cmd.joinIntoString (" ") + "\n\n" + tail.joinIntoString ("\n"));
            fail (threadShouldExit() ? String ("Stopped.") : (errorText.isNotEmpty() ? errorText : label + " failed. Details are in Voice Cloner/last-error.log."));
            return false;
        }
        progress = hi;
        return true;
    }

    bool download (const String& url, const File& dest, double lo, double hi, const String& what)
    {
        setStatus ("Downloading " + what); progress = lo;
        auto in = URL (url).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress).withConnectionTimeoutMs (20000).withNumRedirectsToFollow (10));
        if (in == nullptr) { fail ("Couldn't download " + what + ". Check your internet connection and try again."); return false; }
        dest.deleteFile();
        FileOutputStream out (dest);
        if (! out.openedOk()) { fail ("Couldn't save " + what + "."); return false; }
        const int64 total = in->getTotalLength();
        HeapBlock<char> b (1 << 16); int64 got = 0;
        while (! in->isExhausted())
        {
            if (threadShouldExit()) { fail ("Stopped."); return false; }
            const int n = in->read (b, 1 << 16);
            if (n <= 0) break;
            out.write (b, (size_t) n); got += n;
            if (total > 0) progress = lo + (hi - lo) * (double) got / (double) total;
        }
        out.flush();
        if (got == 0 || (total > 0 && got < total)) { fail ("The download of " + what + " was cut off. Try again."); return false; }
        return true;
    }

private:
    std::function<void (Job&)> work;
    CriticalSection lock; String status; ChildProcess* proc = nullptr; File cancelFile;
};

// One-time setup: uv -> Python 3.11 -> Applio + Demucs -> base models. Safe to run again after a failure (it redoes the missing parts).
inline void setup (Job& j)
{
    const File base = baseDir(); base.createDirectory();
    if (base.getBytesFreeOnVolume() < kSpaceNeeded) { j.fail ("The Voice Cloner needs about 8 GB of free disk space. Free some up and try again."); return; }
    const File tmp = base.getChildFile ("download"); tmp.createDirectory();

    // 1. uv (a self-contained Python installer)
   #if JUCE_WINDOWS
    const String uvName = "uv.exe", uvArchive = "uv-x86_64-pc-windows-msvc.zip";
   #elif JUCE_MAC
    const String uvName = "uv";
   #if JUCE_ARM
    const String uvArchive = "uv-aarch64-apple-darwin.tar.gz";
   #else
    const String uvArchive = "uv-x86_64-apple-darwin.tar.gz";
   #endif
   #else
    const String uvName = "uv", uvArchive = "uv-x86_64-unknown-linux-gnu.tar.gz";
   #endif
    const File uvDir = base.getChildFile ("uv");
    auto findUv = [&] { auto f = uvDir.findChildFiles (File::findFiles, true, uvName); return f.isEmpty() ? File() : f[0]; };
    if (findUv() == File())
    {
        const File a = tmp.getChildFile (uvArchive);
        if (! j.download ("https://github.com/astral-sh/uv/releases/download/" + String (kUvVersion) + "/" + uvArchive, a, 0.0, 0.04, "the Python installer")) return;
        uvDir.deleteRecursively(); uvDir.createDirectory();
        if (uvArchive.endsWith (".zip")) { if (ZipFile (a).uncompressTo (uvDir).failed()) { j.fail ("Couldn't unpack the Python installer."); return; } }
        else if (! j.runProcess ({ "/usr/bin/tar", "-xzf", a.getFullPathName(), "-C", uvDir.getFullPathName() }, 0.04, 0.05, "Unpacking the Python installer")) return;
        if (findUv() == File()) { j.fail ("The Python installer download was incomplete. Try again."); return; }
       #if ! JUCE_WINDOWS
        findUv().setExecutePermission (true);
       #endif
    }
    const String uv = findUv().getFullPathName();

    // 2. Python 3.11 + a private environment
    const File pyDir = base.getChildFile ("python");
    if (! envPython().existsAsFile())
    {
        if (! j.runProcess ({ uv, "python", "install", "3.11", "--install-dir", pyDir.getFullPathName(), "--no-cache" }, 0.05, 0.1, "Installing Python")) return;
       #if JUCE_WINDOWS
        auto found = pyDir.findChildFiles (File::findFiles, true, "python.exe");
       #else
        auto found = pyDir.findChildFiles (File::findFiles, true, "python3.11");
       #endif
        if (found.isEmpty()) { j.fail ("Python didn't install. Try again."); return; }
        if (! j.runProcess ({ uv, "venv", base.getChildFile ("env").getFullPathName(), "--python", found[0].getFullPathName(), "--no-cache" }, 0.1, 0.12, "Making the Voice Cloner's own Python")) return;
    }

    // 3. Applio (pinned release)
    if (! applioDir().getChildFile ("core.py").existsAsFile())
    {
        const File a = tmp.getChildFile ("applio.zip");
        if (! j.download ("https://codeload.github.com/IAHispano/Applio/zip/refs/tags/" + String (kApplioTag), a, 0.12, 0.16, "the voice engine (Applio)")) return;
        const File un = tmp.getChildFile ("applio"); un.deleteRecursively();
        if (ZipFile (a).uncompressTo (un).failed()) { j.fail ("Couldn't unpack the voice engine."); return; }
        auto top = un.findChildFiles (File::findDirectories, false);
        if (top.isEmpty() || ! top[0].getChildFile ("core.py").existsAsFile()) { j.fail ("The voice engine download looks wrong. Try again."); return; }
        applioDir().deleteRecursively();
        top[0].moveFileTo (applioDir());
    }

    // 4. the libraries (PyTorch and friends: the big download)
    if (! base.getChildFile ("libs-ok.txt").existsAsFile())
    {
        StringArray cmd { uv, "pip", "install", "--python", envPython().getFullPathName(), "--no-cache",
                          "-r", applioDir().getChildFile ("requirements-engine.txt").getFullPathName(), "demucs==4.0.1" };
       #if JUCE_WINDOWS
        cmd.addArray ({ "--extra-index-url", "https://download.pytorch.org/whl/cu128", "--index-strategy", "unsafe-best-match" });   // NVIDIA GPU builds
       #endif
        if (! j.runProcess (cmd, 0.16, 0.7, "Installing the AI libraries (about 2 GB, the longest step)")) return;
        base.getChildFile ("libs-ok.txt").create();
    }

    // 5. base models: Applio's pretrained voice and pitch models, then the vocal splitter
    if (! writeScript()) { j.fail ("Couldn't write the engine script."); return; }
    const String py = envPython().getFullPathName();
    if (! j.runProcess ({ py, scriptFile().getFullPathName(), "warm", "--applio", applioDir().getFullPathName() }, 0.7, 0.99, "Downloading the base voice models", true)) return;
    tmp.deleteRecursively();
    base.getChildFile ("ready.txt").replaceWithText (String ("Applio ") + kApplioTag + "\n");
    j.setStatus ("Voice Cloner is ready."); j.progress = 1.0;
}

// ------------------------------------------------------------------------------------------------ the window
class VoiceCloner : public Component, private Timer
{
public:
    // called on the message thread when a conversion finishes: the new vocal, and the beat (may be File() if the input was vocals only)
    std::function<void (const File& vocal, const File& beat)> onConverted;

    explicit VoiceCloner (AppState& s) : st (s)
    {
        for (auto* c : std::initializer_list<Component*> { &setupB, &nameE, &vocalsOnly, &quality, &permission, &trainB, &voiceBox, &pitch, &convertB, &deleteB, &cancelB, &logB })
            addAndMakeVisible (c);
        for (auto* b : { &setupB, &trainB, &convertB }) b->setToggleState (true, dontSendNotification);    // drawn as main (accent) buttons
        setupB.setButtonText ("SET UP VOICE CLONER");
        setupB.onClick = [this] { start ("setup", [] (Job& j) { setup (j); }); };
        setHelp (setupB, "One-time setup: downloads the free voice engine (about 4 GB) into Zone Studios' own folder. Needs internet; takes 10-30 minutes.");

        nameE.setTextToShowWhenEmpty ("Voice name (e.g. my voice)", col::dim);
        nameE.onTextChange = [this] { refresh(); };
        setHelp (nameE, "What to call the new voice");
        vocalsOnly.setButtonText ("These files are vocals only (no beat)");
        setHelp (vocalsOnly, "Tick if your files are a cappella vocals. Untick for full songs: Zone pulls the vocal out of each one first.");
        quality.addItem ("Quick: 20 training rounds", 1); quality.addItem ("Best: 100 training rounds", 2); quality.setSelectedId (2, dontSendNotification);
        setHelp (quality, "More rounds sound closer to the real voice but take longer. On an M2 Max with 15 minutes of vocals one round takes about 2 minutes.");
        permission.setButtonText ("This is my voice, or the singer gave me permission");
        permission.onClick = [this] { refresh(); };
        setHelp (permission, "Only clone voices you have the right to use. Songs made with someone else's voice without permission get taken down.");
        trainB.setButtonText ("ADD FILES AND TRAIN...");
        trainB.onClick = [this] { chooseTrainingFiles(); };
        setHelp (trainB, "Pick songs or vocals of the voice (10-20 minutes of clear singing or rapping works best), then Zone trains the voice on this computer.");

        voiceBox.onChange = [this] { refresh(); };
        setHelp (voiceBox, "The voice to sing in");
        pitch.setSliderStyle (Slider::LinearHorizontal); pitch.setRange (-12, 12, 1); pitch.setValue (0, dontSendNotification);
        pitch.setTextBoxStyle (Slider::TextBoxRight, false, 52, 22); pitch.setTextValueSuffix (" st");
        setHelp (pitch, "Moves the new vocal up or down in semitones. Try +12 or -12 when the voices are far apart (e.g. a deep voice singing a high song).");
        convertB.setButtonText ("CHOOSE A SONG AND CONVERT...");
        convertB.onClick = [this] { chooseSong(); };
        setHelp (convertB, "Pick any song (MP3, WAV, AIFF, FLAC...). Zone splits the vocal from the beat, re-sings the vocal in the chosen voice and puts both on new tracks.");
        deleteB.setButtonText ("Delete voice");
        deleteB.onClick = [this] { deleteVoice(); };
        setHelp (deleteB, "Deletes the selected voice model from this computer");
        cancelB.setButtonText ("STOP");
        cancelB.onClick = [this] { if (job) { job->cancel(); cancelB.setEnabled (false); } };
        setHelp (cancelB, "Stops what the Voice Cloner is doing");
        logB.setButtonText ("Show details");
        logB.onClick = [] { baseDir().getChildFile ("last-error.log").revealToUser(); };
        setHelp (logB, "Shows the file with the engine's last messages (useful when something went wrong)");
        refreshVoices();
        refresh();
    }
    ~VoiceCloner() override { job.reset(); }

    bool busy() const { return job != nullptr && ! job->finished; }

    void paint (Graphics& g) override
    {
        g.fillAll (tok::surface0);
        g.setColour (col::accent); g.setFont (zfont (18.0f, true));
        g.drawText ("VOICE CLONER", 14, 8, 300, 26, Justification::centredLeft);
        g.setColour (col::dim); g.setFont (zfont (12.5f));
        g.drawFittedText ("Teach Zone a voice from songs or vocals, then have that voice sing any song. Everything runs on this computer.",
                          Rectangle<int> (14, 32, getWidth() - 28, 32), Justification::topLeft, 2);
        paintMorph (g, hero);
        auto card = [&] (Rectangle<int> r)
        {
            if (r.isEmpty()) return;
            g.setColour (tok::surface1); g.fillRoundedRectangle (r.toFloat(), 8.0f);
            g.setColour (tok::border); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        };
        if (! isReady())
        {
            card (cardA);
            g.setColour (col::bone); g.setFont (zfont (12.5f));
            const StringArray facts { "One-time download of about 3.5 GB (the free, open-source engines Applio and Demucs)",
                                      "Takes 5-30 minutes depending on your internet",
                                      "Your songs and voices never leave this computer",
                                      "A graphics chip makes it fast: Apple Silicon Macs, or NVIDIA cards on Windows" };
            auto r = cardA.reduced (16, 12).withTrimmedTop (setupB.getBottom() - cardA.getY());
            for (auto& f : facts)
            {
                auto row = r.removeFromTop (24);
                g.setColour (col::accent); g.fillEllipse (row.getX() + 1.0f, row.getCentreY() - 3.0f, 6.0f, 6.0f);
                g.setColour (col::bone); g.drawFittedText (f, row.withTrimmedLeft (16), Justification::centredLeft, 1);
            }
        }
        else
        {
            card (cardA); card (cardB);
            g.setFont (zfont (13.0f, true));
            auto head = [&] (Rectangle<int> r, const String& num, const String& t)
            {
                g.setColour (col::accent); g.fillEllipse (r.getX() + 0.0f, r.getCentreY() - 10.0f, 20.0f, 20.0f);
                g.setColour (tok::onAccent()); g.drawText (num, r.getX(), r.getCentreY() - 10, 20, 20, Justification::centred);
                g.setColour (col::bone); g.drawText (t, r.withTrimmedLeft (28), Justification::centredLeft);
            };
            head (headA, "1", "ADD A VOICE");
            head (headB, "2", "SING A SONG IN THAT VOICE");
            g.setFont (zfont (12.0f)); g.setColour (col::dim);
            g.drawText ("Key", pitchLabel, Justification::centredLeft);
        }
        // progress
        if (job != nullptr)
        {
            auto r = barArea.toFloat();
            g.setColour (tok::surface2); g.fillRoundedRectangle (r, 4.0f);
            const double p = job->progress.load();
            g.setColour (job->failed ? tok::danger : col::accent);
            g.fillRoundedRectangle (r.withWidth ((float) (r.getWidth() * jlimit (0.0, 1.0, p))), 4.0f);
            g.setColour (col::bone); g.setFont (zfont (12.5f));
            String s = job->getStatus();
            if (! job->finished && p > 0.02 && p < 0.99)
            {
                const double el = (Time::getMillisecondCounterHiRes() - job->startedMs) / 1000.0, left = el / p * (1 - p);
                s << "   (about " << (left > 5400 ? String (roundToInt (left / 3600)) + " h" : String (jmax (1, roundToInt (left / 60))) + " min") << " left)";
            }
            g.drawFittedText (s, statusArea, Justification::topLeft, 2);
        }
    }

    // the banner: a plain waveform on the left turns into the cloned voice on the right, through a coil
    void paintMorph (Graphics& g, Rectangle<int> area)
    {
        if (area.isEmpty()) return;
        auto r = area.toFloat();
        g.setColour (tok::surface1); g.fillRoundedRectangle (r, 8.0f);
        const float midY = r.getCentreY() + 7.0f, h = r.getHeight() * 0.3f;   // below the two labels
        const int bars = 56;
        const float bw = (r.getWidth() - 24.0f) / bars;
        const double t = job != nullptr && ! job->finished && ! tok::reducedMotion ? Time::getMillisecondCounterHiRes() / 900.0 : 0.0;
        for (int i = 0; i < bars; ++i)
        {
            const float x = r.getX() + 12.0f + i * bw, u = (float) i / (bars - 1);
            // a fixed, hand-shaped "voice" envelope; the right half gets richer harmonics
            const float env = 0.35f + 0.65f * std::abs (std::sin (i * 0.37f) * std::cos (i * 0.11f + 0.6f));
            const float rich = 0.75f + 0.25f * (float) std::sin (i * 1.7 + t);
            const float a = h * env * (u < 0.5f ? 0.8f : rich);
            const Colour c = col::dim.interpolatedWith (col::accent, jlimit (0.0f, 1.0f, (u - 0.38f) / 0.24f));
            g.setColour (c.withAlpha (0.9f));
            g.fillRoundedRectangle (x, midY - a, jmax (1.5f, bw * 0.55f), a * 2.0f, 1.5f);
        }
        // the coil in the middle
        Path coilPath; const float cx = r.getCentreX(), cw = 34.0f;
        for (int k = 0; k <= 60; ++k)
        {
            const float u = k / 60.0f, x = cx - cw + 2 * cw * u, y = midY + h * 1.15f * (float) std::sin (u * MathConstants<float>::twoPi * 2.5f);
            if (k == 0) coilPath.startNewSubPath (x, y); else coilPath.lineTo (x, y);
        }
        g.setColour (tok::surface1); g.fillRect (cx - cw - 4, r.getY() + 4, 2 * cw + 8, r.getHeight() - 8);
        g.setColour (col::accent); g.strokePath (coilPath, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setFont (zfont (10.5f, true));
        g.setColour (col::dim); g.drawText ("ANY SONG", r.withWidth (90).withTrimmedLeft (12).withHeight (16).withY (r.getY() + 4), Justification::centredLeft);
        g.setColour (col::accent); g.drawText ("YOUR VOICE", r.withTrimmedLeft (r.getWidth() - 102).withWidth (90).withHeight (16).withY (r.getY() + 4), Justification::centredRight);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14).withTrimmedTop (56);
        hero = r.removeFromTop (64); r.removeFromTop (10);
        auto bottom = r.removeFromBottom (54);
        barArea = bottom.removeFromTop (10);
        bottom.removeFromTop (6);
        auto br = bottom;
        cancelB.setBounds (br.removeFromRight (70).withHeight (26)); br.removeFromRight (6);
        logB.setBounds (br.removeFromRight (110).withHeight (26)); br.removeFromRight (6);
        statusArea = br;
        r.removeFromBottom (8);
        if (! isReady())
        {
            cardA = r.withHeight (jmin (r.getHeight(), 170)); cardB = {};
            setupB.setBounds (cardA.reduced (16, 14).removeFromTop (40).withWidth (jmin (300, cardA.getWidth() - 32)));
            return;
        }
        const int gap = 10, hA = 160;
        cardA = r.removeFromTop (hA); r.removeFromTop (gap); cardB = r.withHeight (jmin (r.getHeight(), 130));
        auto a = cardA.reduced (14, 10);
        headA = a.removeFromTop (24); a.removeFromTop (4);
        auto row = a.removeFromTop (28);
        nameE.setBounds (row.removeFromLeft (jmin (240, row.getWidth() / 2)).reduced (0, 2)); row.removeFromLeft (8);
        quality.setBounds (row.reduced (0, 2));
        vocalsOnly.setBounds (a.removeFromTop (24));
        permission.setBounds (a.removeFromTop (24));
        a.removeFromTop (4);
        trainB.setBounds (a.removeFromTop (34).withWidth (jmin (300, a.getWidth())));
        auto b = cardB.reduced (14, 10);
        headB = b.removeFromTop (24); b.removeFromTop (4);
        row = b.removeFromTop (28);
        deleteB.setBounds (row.removeFromRight (100).reduced (0, 2)); row.removeFromRight (8);
        voiceBox.setBounds (row.reduced (0, 2));
        row = b.removeFromTop (28);
        pitchLabel = row.removeFromLeft (36);
        pitch.setBounds (row.reduced (0, 2));
        b.removeFromTop (4);
        convertB.setBounds (b.removeFromTop (34).withWidth (jmin (300, b.getWidth())));
    }

    void refreshVoices()
    {
        const auto keep = voiceBox.getText();
        voiceBox.clear (dontSendNotification);
        voices = list();
        for (int i = 0; i < voices.size(); ++i) voiceBox.addItem (voices[i].name, i + 1);
        for (int i = 0; i < voices.size(); ++i) if (voices[i].name == keep) voiceBox.setSelectedId (i + 1, dontSendNotification);
        if (voiceBox.getSelectedId() == 0 && ! voices.isEmpty()) voiceBox.setSelectedId (1, dontSendNotification);
    }

    void refresh()
    {
        const bool ready = isReady(), idle = ! busy();
        setupB.setVisible (! ready); setupB.setEnabled (idle);
        for (auto* c : std::initializer_list<Component*> { &nameE, &vocalsOnly, &quality, &permission, &trainB, &voiceBox, &pitch, &convertB, &deleteB }) c->setVisible (ready);
        trainB.setEnabled (idle && permission.getToggleState() && safeName (nameE.getText()).isNotEmpty());
        convertB.setEnabled (idle && voiceBox.getSelectedId() > 0);
        deleteB.setEnabled (idle && voiceBox.getSelectedId() > 0);
        cancelB.setVisible (job != nullptr && ! job->finished); cancelB.setEnabled (true);
        logB.setVisible (job != nullptr && job->failed && baseDir().getChildFile ("last-error.log").existsAsFile());
        resized(); repaint();
    }

    // starts a job (one at a time)
    void start (const String& kind, std::function<void (Job&)> work)
    {
        if (busy()) return;
        jobKind = kind;
        job = std::make_unique<Job> ("Voice Cloner " + kind, std::move (work));
        job->startThread();
        startTimerHz (4);
        refresh();
    }

private:
    void timerCallback() override
    {
        if (job == nullptr) { stopTimer(); return; }
        repaint (barArea.getUnion (statusArea).expanded (2)); repaint (hero);
        if (! job->finished) return;
        stopTimer();
        if (! job->failed)
        {
            if (jobKind == "train") { refreshVoices(); if (st.notify) st.notify ("New voice ready: " + voiceBox.getText() + ". Pick a song to sing in it."); }
            if (jobKind == "convert" && onConverted)
            {
                auto v = JSON::parse (job->done);
                onConverted (File (v["vocal"].toString()), v.hasProperty ("instrumental") ? File (v["instrumental"].toString()) : File());
            }
        }
        refresh();
    }

    static String wavCopies (const Array<File>& files, const File& dir, Array<File>& out)
    {
        dir.deleteRecursively(); dir.createDirectory();
        for (int i = 0; i < files.size(); ++i)
        {
            const File w = dir.getChildFile (String (i).paddedLeft ('0', 3) + " " + File::createLegalFileName (files[i].getFileNameWithoutExtension()) + ".wav");
            if (! toWav (files[i], w)) return files[i].getFileName();
            out.add (w);
        }
        return {};
    }

    void chooseTrainingFiles()
    {
        chooser = std::make_unique<FileChooser> ("Pick songs or vocals of the voice", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg;*.m4a");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this] (const FileChooser& fc)
        {
            auto files = fc.getResults();
            if (files.isEmpty()) return;
            const String name = safeName (nameE.getText());
            const bool vocals = vocalsOnly.getToggleState();
            const int epochs = quality.getSelectedId() == 1 ? 20 : 100;
            auto go = [this, files, name, vocals, epochs] { train (files, name, vocals, epochs); };
            if (! voicesDir().getChildFile (name).getChildFile ("voice.pth").existsAsFile()) { go(); return; }
            AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Replace voice?", "There's already a voice called \"" + name + "\". Train it again from these files?", "Replace", "Cancel", nullptr,
                                          ModalCallbackFunction::create ([go] (int r) { if (r == 1) go(); }));
        });
    }

    void train (const Array<File>& files, const String& name, bool vocals, int epochs)
    {
            start ("train", [files, name, vocals, epochs] (Job& j)
            {
                j.setStatus ("Reading your files");
                Array<File> wavs;
                const File work = baseDir().getChildFile ("work");
                if (auto bad = wavCopies (files, work, wavs); bad.isNotEmpty()) { j.fail ("Couldn't read " + bad + "."); return; }
                if (! writeScript()) { j.fail ("Couldn't write the engine script."); return; }
                StringArray cmd { envPython().getFullPathName(), scriptFile().getFullPathName(), "train", "--applio", applioDir().getFullPathName(),
                                  "--voices", voicesDir().getFullPathName(), "--name", name, "--epochs", String (epochs) };
                if (vocals) cmd.add ("--already-vocals");
                for (auto& w : wavs) cmd.add (w.getFullPathName());
                const bool ok = j.runProcess (cmd, 0.02, 1.0, "Training", true);
                work.deleteRecursively();
                if (ok)
                {
                    voicesDir().getChildFile (name).getChildFile ("about.txt").replaceWithText (
                        "Voice \"" + name + "\" trained " + Time::getCurrentTime().toString (true, true) + " from " + String (files.size()) + " file(s).\n"
                        "Confirmed in Zone Studios: \"This is my voice, or the singer gave me permission\".\n");
                    j.setStatus ("Voice \"" + name + "\" is ready.");
                }
            });
    }

    void chooseSong()
    {
        const int idx = voiceBox.getSelectedId() - 1;
        if (! isPositiveAndBelow (idx, voices.size())) return;
        const Voice v = voices[idx];
        chooser = std::make_unique<FileChooser> ("Choose a song for " + v.name + " to sing", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg;*.m4a");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, v] (const FileChooser& fc)
        {
            const File song = fc.getResult();
            if (! song.existsAsFile()) return;
            const int semis = (int) pitch.getValue();
            const File outDir = AppState::homeDir ("Voice Cloner");
            start ("convert", [song, v, semis, outDir] (Job& j)
            {
                j.setStatus ("Reading " + song.getFileName());
                Array<File> wavs;
                const File work = baseDir().getChildFile ("work");
                if (auto bad = [&] { work.deleteRecursively(); work.createDirectory(); const File w = work.getChildFile (File::createLegalFileName (song.getFileNameWithoutExtension()) + ".wav");
                                     if (! toWav (song, w)) return song.getFileName(); wavs.add (w); return String(); }(); bad.isNotEmpty())
                { j.fail ("Couldn't read " + bad + ". Try a WAV or MP3."); return; }
                if (! writeScript()) { j.fail ("Couldn't write the engine script."); return; }
                outDir.createDirectory();
                const bool ok = j.runProcess ({ envPython().getFullPathName(), scriptFile().getFullPathName(), "convert", "--applio", applioDir().getFullPathName(),
                                                "--voice", v.dir.getFullPathName(), "--out", outDir.getFullPathName(), "--pitch", String (semis), wavs[0].getFullPathName() },
                                              0.02, 1.0, "Converting", true);
                work.deleteRecursively();
                if (ok) j.setStatus ("Done: " + v.name + " sang " + song.getFileNameWithoutExtension() + ". It's on new tracks in your playlist.");
            });
        });
    }

    void deleteVoice()
    {
        const int idx = voiceBox.getSelectedId() - 1;
        if (! isPositiveAndBelow (idx, voices.size())) return;
        const Voice v = voices[idx];
        Component::SafePointer<VoiceCloner> safe (this);
        AlertWindow::showOkCancelBox (MessageBoxIconType::WarningIcon, "Delete voice?", "Delete the voice \"" + v.name + "\" from this computer? You'd have to train it again to get it back.", "Delete", "Cancel", nullptr,
                                      ModalCallbackFunction::create ([safe, v] (int r)
        {
            if (r != 1 || safe == nullptr) return;
            if (! v.dir.moveToTrash()) v.dir.deleteRecursively();
            safe->refreshVoices(); safe->refresh();
        }));
    }

    AppState& st;
    std::unique_ptr<Job> job; String jobKind;
    Array<Voice> voices;
    std::unique_ptr<FileChooser> chooser;
    TextButton setupB, trainB, convertB, deleteB, cancelB, logB;
    TextEditor nameE; ToggleButton vocalsOnly, permission; ComboBox quality, voiceBox; Slider pitch;
    Rectangle<int> hero, cardA, cardB, headA, headB, pitchLabel, barArea, statusArea;
};
}
using voice::VoiceCloner;
}
