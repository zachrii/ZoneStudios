// Zone Studios - crash-proof plugin scanning: every plugin is examined in a separate helper process, so a
// plugin that crashes or hangs while being scanned can't take Zone Studios down (it's just marked as failed).
// Also: the app log + crash handler.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <condition_variable>
#include <mutex>
#include <queue>

namespace zs
{
using namespace juce;

constexpr const char* kScanProcessUID = "zonestudiosscan";

// ------------------------------------------------------------------------------------------------ log
inline File logFile()
{
   #if JUCE_MAC
    auto d = File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Logs/ZoneTune");
   #else
    auto d = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Zone Studios").getChildFile ("Logs");
   #endif
    d.createDirectory();
    return d.getChildFile ("zonestudios.log");
}
inline void zlog (const String& s)
{
    static CriticalSection lock;
    const ScopedLock sl (lock);
    auto f = logFile();
    if (f.getSize() > 2 * 1024 * 1024) f.deleteFile();
    f.appendText (Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S  ") + s + "\n");
}
inline void installCrashHandler()
{
    SystemStats::setApplicationCrashHandler ([] (void*)
    {
        zlog ("!!! CRASH\n" + SystemStats::getStackBacktrace());
    });
}

// ------------------------------------------------------------------------------------------------ child side
class PluginScanWorker final : private ChildProcessWorker, private AsyncUpdater
{
public:
    PluginScanWorker() { formats.addDefaultFormats(); }
    using ChildProcessWorker::initialiseFromCommandLine;

private:
    void handleMessageFromCoordinator (const MemoryBlock& mb) override
    {
        if (mb.isEmpty()) return;
        const std::lock_guard<std::mutex> lock (mutex);
        if (const auto results = doScan (mb); ! results.isEmpty()) sendResults (results);
        else { pending.emplace (mb); triggerAsyncUpdate(); }        // needs the message thread
    }
    void handleConnectionLost() override { JUCEApplicationBase::quit(); }
    void handleAsyncUpdate() override
    {
        for (;;)
        {
            const std::lock_guard<std::mutex> lock (mutex);
            if (pending.empty()) return;
            sendResults (doScan (pending.front()));
            pending.pop();
        }
    }
    OwnedArray<PluginDescription> doScan (const MemoryBlock& block)
    {
        MemoryInputStream stream { block, false };
        const auto formatName = stream.readString();
        const auto identifier = stream.readString();
        PluginDescription pd; pd.fileOrIdentifier = identifier; pd.uniqueId = pd.deprecatedUid = 0;
        AudioPluginFormat* fmt = nullptr;
        for (auto* f : formats.getFormats()) if (f->getName() == formatName) fmt = f;
        OwnedArray<PluginDescription> results;
        if (fmt != nullptr && (MessageManager::getInstance()->isThisTheMessageThread() || fmt->requiresUnblockedMessageThreadDuringCreation (pd)))
            fmt->findAllTypesForFile (results, identifier);
        return results;
    }
    void sendResults (const OwnedArray<PluginDescription>& results)
    {
        XmlElement xml ("LIST");
        for (auto* d : results) xml.addChildElement (d->createXml().release());
        const auto str = xml.toString();
        sendMessageToCoordinator ({ str.toRawUTF8(), str.getNumBytesAsUTF8() });
    }
    std::mutex mutex;
    std::queue<MemoryBlock> pending;
    AudioPluginFormatManager formats;
};

// ------------------------------------------------------------------------------------------------ host side
class PluginScanHost final : private ChildProcessCoordinator
{
public:
    PluginScanHost() { ok = launchWorkerProcess (File::getSpecialLocation (File::currentExecutableFile), kScanProcessUID, 0, 0); }
    bool ok = false;
    enum class State { timeout, gotResult, connectionLost };
    struct Response { State state; std::unique_ptr<XmlElement> xml; };
    Response getResponse()
    {
        std::unique_lock<std::mutex> lock { mutex };
        if (! cv.wait_for (lock, std::chrono::milliseconds { 50 }, [&] { return gotResult || lost; })) return { State::timeout, nullptr };
        const auto s = lost ? State::connectionLost : State::gotResult;
        lost = gotResult = false;
        return { s, std::move (xml) };
    }
    using ChildProcessCoordinator::sendMessageToWorker;
private:
    void handleMessageFromWorker (const MemoryBlock& mb) override { const std::lock_guard<std::mutex> l { mutex }; xml = parseXML (mb.toString()); gotResult = true; cv.notify_one(); }
    void handleConnectionLost() override { const std::lock_guard<std::mutex> l { mutex }; lost = true; cv.notify_one(); }
    std::mutex mutex; std::condition_variable cv;
    std::unique_ptr<XmlElement> xml; bool lost = false, gotResult = false;
};

class SafePluginScanner final : public KnownPluginList::CustomScanner
{
public:
    std::atomic<int> scanned { 0 }, failed { 0 };

    bool findPluginTypesFor (AudioPluginFormat& format, OwnedArray<PluginDescription>& result, const String& id) override
    {
        zlog ("scan " + format.getName() + ": " + id);
        if (host == nullptr) host = std::make_unique<PluginScanHost>();
        if (! host->ok) { host.reset(); zlog ("  could not start the scan helper - scanning in-process"); format.findAllTypesForFile (result, id); return true; }
        MemoryBlock block;
        { MemoryOutputStream s { block, true }; s.writeString (format.getName()); s.writeString (id); }
        if (! host->sendMessageToWorker (block)) { host.reset(); ++failed; zlog ("  helper not responding"); return false; }
        const auto started = Time::getMillisecondCounter();
        // shells (Waves) hold hundreds of plugins and check licences: give them much longer
        const bool isShell = id.containsIgnoreCase ("WaveShell") || id.containsIgnoreCase ("Shell");
        const uint32 limitMs = isShell ? 600000u : 90000u;
        if (isShell) zlog ("  (plugin shell - this one can take a few minutes)");
        for (;;)
        {
            if (shouldExit()) return true;
            auto r = host->getResponse();
            if (r.state == PluginScanHost::State::timeout)
            {
                if (Time::getMillisecondCounter() - started > limitMs) { host.reset(); ++failed; zlog ("  TIMED OUT (plugin hung) - skipped"); return false; }
                continue;
            }
            if (r.xml != nullptr)
                for (auto* item : r.xml->getChildIterator())
                {
                    auto d = std::make_unique<PluginDescription>();
                    if (d->loadFromXml (*item)) result.add (std::move (d));
                }
            if (r.state == PluginScanHost::State::gotResult) { ++scanned; zlog ("  ok: " + String (result.size()) + " plugin(s)"); return true; }
            host.reset(); ++failed; zlog ("  CRASHED while scanning - skipped");
            return false;
        }
    }
    void scanFinished() override { host.reset(); zlog ("scan finished"); }
private:
    std::unique_ptr<PluginScanHost> host;
};

} // namespace zs
