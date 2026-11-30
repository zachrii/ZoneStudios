// Zone Studios - networking for live sessions (talks to the Zone Studios collab server).
// Pure juce_core: HTTP + JSON + background threads. The app layer (Collab.h) decides what to send/apply.
#pragma once
#include <juce_core/juce_core.h>
#include <juce_cryptography/juce_cryptography.h>
#include <deque>
#include <functional>
#include <mutex>

namespace zs
{
using namespace juce;

struct Http
{
    // returns HTTP status (0 = no connection). 'out' gets the response body.
    static int request (const String& method, const String& url, const MemoryBlock* body, const String& contentType, MemoryBlock& out, int timeoutMs)
    {
        out.reset();
       #if JUCE_LINUX
        if (url.startsWith ("http://")) return rawRequest (method, url, body, contentType, out, timeoutMs);   // JUCE's Linux POST adds a stray blank line
       #endif
        auto u = URL::createWithoutParsing (url);        // a "?x=y" in the address stays there instead of being added to the uploaded bytes
        if (body != nullptr) u = u.withPOSTData (*body);
        int status = 0;
        auto opts = URL::InputStreamOptions (body != nullptr ? URL::ParameterHandling::inPostData : URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (timeoutMs)
                        .withStatusCode (&status)
                        .withHttpRequestCmd (method)
                        .withExtraHeaders (contentType.isNotEmpty() ? "Content-Type: " + contentType : String());
        auto in = u.createInputStream (opts);
        if (in == nullptr) return status;
        if (method != "HEAD") in->readIntoMemoryBlock (out);
        return status;
    }
#if JUCE_LINUX
    // minimal HTTP/1.1 client over a socket (Linux test builds only; macOS uses the system networking)
    static int rawRequest (const String& method, const String& url, const MemoryBlock* body, const String& contentType, MemoryBlock& out, int timeoutMs)
    {
        const auto rest = url.fromFirstOccurrenceOf ("http://", false, false);
        const auto hostPort = rest.upToFirstOccurrenceOf ("/", false, false);
        const auto path = rest.substring (hostPort.length()).isEmpty() ? String ("/") : rest.substring (hostPort.length());
        const auto host = hostPort.upToFirstOccurrenceOf (":", false, false);
        const int port = hostPort.contains (":") ? hostPort.fromFirstOccurrenceOf (":", false, false).getIntValue() : 80;
        StreamingSocket sock;
        if (! sock.connect (host, port, timeoutMs)) return 0;
        MemoryOutputStream req;
        req << method << " " << path << " HTTP/1.1\r\nHost: " << hostPort << "\r\nConnection: close\r\n";
        if (contentType.isNotEmpty()) req << "Content-Type: " << contentType << "\r\n";
        req << "Content-Length: " << String ((int64) (body != nullptr ? body->getSize() : 0)) << "\r\n\r\n";
        if (body != nullptr) req.write (body->getData(), body->getSize());
        if (sock.write (req.getData(), (int) req.getDataSize()) != (int) req.getDataSize()) return 0;
        MemoryBlock all; char buf[65536];
        for (;;)
        {
            if (sock.waitUntilReady (true, timeoutMs) <= 0) break;
            const int n = sock.read (buf, sizeof (buf), false);
            if (n <= 0) break;
            all.append (buf, (size_t) n);
        }
        const auto* bytes = (const char*) all.getData();
        int headerEnd = -1;
        for (size_t i = 0; i + 3 < all.getSize() && i < 16384; ++i)
            if (bytes[i] == '\r' && bytes[i + 1] == '\n' && bytes[i + 2] == '\r' && bytes[i + 3] == '\n') { headerEnd = (int) i; break; }
        if (headerEnd < 0) return 0;
        const auto head = String (CharPointer_ASCII (bytes), (size_t) headerEnd);
        const int status = head.fromFirstOccurrenceOf (" ", false, false).getIntValue();
        if (method != "HEAD") out.append ((const char*) all.getData() + headerEnd + 4, all.getSize() - (size_t) headerEnd - 4);
        return status;
    }
#endif

    static var json (const String& method, const String& url, const var& body, int timeoutMs, int& status)
    {
        MemoryBlock out, b;
        if (! body.isVoid()) { const auto s = JSON::toString (body, true); b.append (s.toRawUTF8(), s.getNumBytesAsUTF8()); }
        status = request (method, url, body.isVoid() ? nullptr : &b, "application/json", out, timeoutMs);
        return JSON::parse (out.toString());
    }
};

inline var jsonObj (std::initializer_list<std::pair<const char*, var>> items)
{
    DynamicObject::Ptr o = new DynamicObject();
    for (auto& [k, v] : items) o->setProperty (k, v);
    return var (o.get());
}

inline String blobHash (const MemoryBlock& data) { return SHA256 (data).toHexString().substring (0, 32); }

// ------------------------------------------------------------------------------------------------ session
class CollabSession
{
public:
    String server, code, clientId, colour, name, error;
    std::atomic<int64> seq { 0 };
    std::atomic<bool> connected { false };
    std::atomic<int> lastLatencyMs { 0 };

    // called on a background thread with each poll reply; the app forwards it to the message thread
    std::function<void (const var&)> onUpdate;
    std::function<void (const String&)> onError;
    // called on a background thread when a batch of ops reached the server: their ids and the order numbers it gave them
    std::function<void (const StringArray& ids, const Array<int64>& seqs)> onSent;

    ~CollabSession() { stop(); }

    static String normaliseServer (String s)
    {
        s = s.trim();
        if (s.isEmpty()) return s;
        if (! s.startsWithIgnoreCase ("http://") && ! s.startsWithIgnoreCase ("https://")) s = "https://" + s;
        while (s.endsWithChar ('/')) s = s.dropLastCharacters (1);
        return s;
    }

    // ---- blocking calls (use from a background thread or briefly from the UI)
    String createSession (const String& serverUrl, const String& password)
    {
        int status = 0;
        auto r = Http::json ("POST", normaliseServer (serverUrl) + "/api/session", jsonObj ({ { "password", password } }), 75000, status);
        if (status != 200) { error = status == 0 ? "Couldn't reach the server. Check the address and your internet." : r["error"].toString(); return {}; }
        return r["code"].toString();
    }
    var join (const String& serverUrl, const String& sessionCode, const String& yourName, const String& password)
    {
        server = normaliseServer (serverUrl); code = sessionCode.trim().toUpperCase(); name = yourName;
        DynamicObject::Ptr o = new DynamicObject();
        o->setProperty ("name", yourName); o->setProperty ("password", password);
        if (clientId.isNotEmpty()) o->setProperty ("clientId", clientId);
        int status = 0;
        auto r = Http::json ("POST", base() + "/join", var (o.get()), 75000, status);
        if (status != 200) { error = status == 0 ? "Couldn't reach the server. Check the address and your internet." : r["error"].toString(); return {}; }
        clientId = r["clientId"].toString(); colour = r["colour"].toString();
        seq = (int64) r["seq"];
        connected = true;
        return r;
    }
    void start()
    {
        stopFlag = false;
        poller = std::make_unique<Worker> ("zone collab poll", [this] { pollLoop(); });
        sender = std::make_unique<Worker> ("zone collab send", [this] { sendLoop(); });
        blobs = std::make_unique<Worker> ("zone collab sounds", [this] { blobLoop(); });
    }
    void stop()
    {
        stopFlag = true;
        cv.notify_all();
        if (connected && clientId.isNotEmpty())
        {
            int st = 0;
            Http::json ("POST", base() + "/leave", jsonObj ({ { "clientId", clientId } }), 3000, st);
        }
        connected = false;
        poller.reset(); sender.reset(); blobs.reset();
        const std::lock_guard<std::mutex> l (m);
        outbox.clear(); blobJobs.clear();
    }

    // ---- queued (non-blocking); delivered in order
    void sendOps (const Array<var>& ops, const String& chat = {}, const var& presence = {})
    {
        DynamicObject::Ptr o = new DynamicObject();
        o->setProperty ("clientId", clientId);
        o->setProperty ("ops", ops);
        if (chat.isNotEmpty()) o->setProperty ("chat", chat);
        if (! presence.isVoid()) o->setProperty ("presence", presence);
        { const std::lock_guard<std::mutex> l (m); outbox.push_back (var (o.get())); }
        cv.notify_all();
    }
    // background job for sounds (upload / download), run in order on the sounds thread
    void addBlobJob (std::function<void()> job) { { const std::lock_guard<std::mutex> l (m); blobJobs.push_back (std::move (job)); } cv.notify_all(); }
    int pendingSends() { const std::lock_guard<std::mutex> l (m); return (int) outbox.size(); }
    int pendingSounds() { const std::lock_guard<std::mutex> l (m); return (int) blobJobs.size(); }

    // blocking sound transfer (call from a blob job)
    bool hasBlob (const String& hash) { MemoryBlock out; return Http::request ("HEAD", base() + "/blob/" + hash + "?client=" + clientId, nullptr, {}, out, 15000) == 200; }
    bool uploadBlob (const String& hash, const MemoryBlock& data)
    {
        MemoryBlock out;
        for (int attempt = 0; attempt < 4 && ! stopFlag; ++attempt)
        {
            if (Http::request ("POST", base() + "/blob/" + hash + "?client=" + clientId, &data, "application/octet-stream", out, 120000) == 200) return true;
            Thread::sleep (1000 * (attempt + 1));
        }
        return false;
    }
    bool downloadBlob (const String& hash, MemoryBlock& data)
    {
        for (int attempt = 0; attempt < 120 && ! stopFlag; ++attempt)       // the sender may still be uploading: keep trying for ~4 min
        {
            const int st = Http::request ("GET", base() + "/blob/" + hash + "?client=" + clientId, nullptr, {}, data, 120000);
            if (st == 200 && blobHash (data) == hash) return true;
            Thread::sleep (2000);
        }
        return false;
    }
    bool stopping() const { return stopFlag; }

private:
    struct Worker : public Thread
    {
        Worker (const String& n, std::function<void()> f) : Thread (n), fn (std::move (f)) { startThread(); }
        ~Worker() override { signalThreadShouldExit(); stopThread (4000); }
        void run() override { fn(); }
        std::function<void()> fn;
    };

    String base() const { return server + "/api/s/" + code; }

    void pollLoop()
    {
        String people = "-";
        int failures = 0;
        while (! stopFlag && ! Thread::currentThreadShouldExit())
        {
            int status = 0;
            const auto t0 = Time::getMillisecondCounter();
            auto r = Http::json ("GET", base() + "/poll?client=" + clientId + "&since=" + String (seq.load()) + "&people=" + people, {}, 40000, status);
            if (stopFlag) break;
            if (status == 200 && r.isObject())
            {
                failures = 0; connected = true;
                lastLatencyMs = (int) (Time::getMillisecondCounter() - t0);
                seq = (int64) r["seq"];
                people = r["people"].toString();
                if (onUpdate) onUpdate (r);
                continue;
            }
            if (status == 401 || status == 404)
            {
                connected = false;
                if (onError) onError (status == 404 ? "The session ended (the server restarted or it expired)." : "You were disconnected from the session.");
                break;
            }
            connected = false;
            if (++failures == 3 && onError) onError ("Connection problems - retrying...");
            waitFor (jmin (10000, 500 * failures));
        }
    }
    void sendLoop()
    {
        while (! stopFlag && ! Thread::currentThreadShouldExit())
        {
            var item;
            {
                std::unique_lock<std::mutex> l (m);
                cv.wait_for (l, std::chrono::milliseconds (500), [this] { return stopFlag || ! outbox.empty(); });
                if (stopFlag) return;
                if (outbox.empty()) continue;
                item = outbox.front();
            }
            int status = 0;
            auto reply = Http::json ("POST", base() + "/ops", item, 30000, status);
            auto report = [&] (bool delivered)
            {
                StringArray ids; Array<int64> seqs;
                if (auto* ops = item["ops"].getArray())
                    for (int i = 0; i < ops->size(); ++i)
                    {
                        ids.add ((*ops)[i]["id"].toString());
                        const auto* s = reply["seqs"].getArray();
                        seqs.add (delivered && s != nullptr && i < s->size() ? (int64) (*s)[i] : (int64) 0);
                    }
                if (onSent && ! ids.isEmpty()) onSent (ids, seqs);
            };
            if (status == 200) { { const std::lock_guard<std::mutex> l (m); if (! outbox.empty()) outbox.pop_front(); } report (true); continue; }
            if (status == 401 || status == 404) { if (onError) onError ("You were disconnected from the session."); return; }
            if (status == 413) { { const std::lock_guard<std::mutex> l (m); if (! outbox.empty()) outbox.pop_front(); } report (false); if (onError) onError ("An edit was too big to send and was skipped."); continue; }
            waitFor (1500);                      // keep it and retry, in order
        }
    }
    void blobLoop()
    {
        while (! stopFlag && ! Thread::currentThreadShouldExit())
        {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> l (m);
                cv.wait_for (l, std::chrono::milliseconds (500), [this] { return stopFlag || ! blobJobs.empty(); });
                if (stopFlag) return;
                if (blobJobs.empty()) continue;
                job = std::move (blobJobs.front()); blobJobs.pop_front();
            }
            job();
        }
    }
    void waitFor (int ms) { std::unique_lock<std::mutex> l (m); cv.wait_for (l, std::chrono::milliseconds (ms), [this] { return stopFlag.load(); }); }

    std::atomic<bool> stopFlag { false };
    std::mutex m; std::condition_variable cv;
    std::deque<var> outbox;
    std::deque<std::function<void()>> blobJobs;
    std::unique_ptr<Worker> poller, sender, blobs;
};

} // namespace zs
