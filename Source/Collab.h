// Zone Studios - live sessions: everyone in a session edits the same project at the same time.
// The project is split into small "sections" (meta, each channel, each pattern, clips per playlist track, track
// headers, each sound, each mixer track). Whenever you change something, only the sections that changed are sent.
// Sounds travel once as compressed FLAC blobs; plugins travel as description + saved state.
#pragma once
#include "AppState.h"
#include "CollabNet.h"
#include "Windows.h"
#include <set>
#include <thread>

namespace zs
{

// ------------------------------------------------------------------------------------------------ the client
class CollabClient : private Timer
{
public:
    explicit CollabClient (AppState& s) : st (s)
    {
        net.onUpdate = [this] (const var& r) { MessageManager::callAsync ([this, r, alive = aliveFlag] { if (*alive) handleUpdate (r); }); };
        net.onSent = [this] (const StringArray& ids, const Array<int64>& seqs)
        { MessageManager::callAsync ([this, ids, seqs, alive = aliveFlag] { if (*alive) acknowledged (ids, seqs); }); };
        net.onError = [this] (const String& e) { MessageManager::callAsync ([this, e, alive = aliveFlag] { if (*alive) { status = e; if (e.contains ("ended") || e.contains ("disconnected")) leave (false); changed(); } }); };
        st.slotPlaceholder = [this] (int t, int s2) -> String
        {
            auto it = placeholders.find (key (t, s2));
            if (it == placeholders.end()) return {};
            if (auto x = parseXML (it->second)) if (auto* pd = x->getChildByName ("PLUGIN")) return pd->getStringAttribute ("name");
            return "plugin";
        };
        st.removeSlotPlaceholder = [this] (int t, int s2) { return removePlaceholder (t, s2); };
        st.onHistoryRestored = [this] (uint32 since) { reapplyRemoteSince (since); };
    }
    ~CollabClient() override { *aliveFlag = false; if (connector.joinable()) connector.join(); leave (false); st.slotPlaceholder = nullptr; st.removeSlotPlaceholder = nullptr; st.onHistoryRestored = nullptr; }

    struct Person { String id, name, colour, activity; };
    std::vector<Person> people;
    struct Chat { String name, colour, text; };
    std::vector<Chat> chat;
    String status = "Not in a session", code, password;
    std::function<void()> onChange, onJoined, onBeforeReplace;

    bool inSession() const { return joined; }
    String myName() const { return net.name; }
    String myColour() const { return net.colour; }
    int latency() const { return net.lastLatencyMs; }
    bool online() const { return net.connected; }

    // ---- host: create a session and share the current project
    void host (const String& server, const String& name, const String& pw) { connectAsync (server, {}, name, pw, true); }
    // ---- join: load the session's project (replaces what's open)
    void join (const String& server, const String& c, const String& name, const String& pw)
    {
        if (c.trim().length() < 4) { status = "Type the session code your collaborator sent you."; changed(); return; }
        connectAsync (server, c, name, pw, false);
    }
    bool busy() const { return connecting; }

    void leave (bool notifyServer = true)
    {
        if (! joined && ! notifyServer) { stopTimer(); return; }
        stopTimer();
        if (notifyServer) net.stop(); else { net.stop(); }
        joined = false; people.clear(); placeholders.clear(); known.clear(); deferred.clear(); remoteLatest.clear();
        inFlight.clear(); inFlightData.clear(); mySeq.clear(); held.clear();
        status = "Not in a session";
        changed();
    }

    // the mixer's "remove" on a slot that only holds a collaborator's plugin you don't have
    bool removePlaceholder (int t, int s)
    {
        if (placeholders.erase (key (t, s)) == 0) return false;
        ++st.changeCounter;
        st.sendChangeMessage();
        return true;
    }

    void sendChat (const String& text)
    {
        if (! joined || text.trim().isEmpty()) return;
        net.sendOps ({}, text.trim());
        chat.push_back ({ net.name, net.colour, text.trim() });
        changed();
    }

private:
    // ============================================================ joining
    // the network part runs in the background (a sleeping free server can take ~a minute to wake up)
    void connectAsync (const String& server, const String& c, const String& name, const String& pw, bool hosting)
    {
        if (connecting) return;
        if (CollabSession::normaliseServer (server).isEmpty()) { status = "Type the server address first (see the README: 'Live sessions')."; changed(); return; }
        if (name.trim().isEmpty()) { status = "Type your name so others know who you are."; changed(); return; }
        leave (joined);
        if (connector.joinable()) connector.join();
        connecting = true;
        status = hosting ? "Creating session... (a sleeping server can take up to a minute to wake up)" : "Connecting... (a sleeping server can take up to a minute to wake up)";
        changed();
        connector = std::thread ([this, server, c, name, pw, hosting, alive = aliveFlag]
        {
            String useCode = c;
            var r;
            if (hosting) useCode = net.createSession (server, pw);
            if (useCode.isNotEmpty()) r = net.join (server, useCode, name.trim(), pw);
            MessageManager::callAsync ([this, r, pw, hosting, alive]
            {
                if (! *alive) return;
                connecting = false;
                if (r.isVoid()) { status = net.error.isNotEmpty() ? net.error : "Couldn't connect."; changed(); return; }
                finishJoin (r, pw, hosting);
            });
        });
    }

    void finishJoin (const var& r, const String& pw, bool hosting)
    {
        code = net.code; password = pw;
        joined = true;
        known.clear(); placeholders.clear();
        const auto* sections = r["sections"].getDynamicObject();
        const bool sessionHasProject = sections != nullptr && sections->getProperties().size() > 0;
        if (! hosting && sessionHasProject) applySnapshot (*sections);
        if (auto* cl = r["clients"].getArray()) readPeople (*cl);
        if (auto* ch = r["chat"].getArray()) for (auto& m : *ch) chat.push_back ({ m["name"].toString(), m["colour"].toString(), m["text"].toString() });
        st.project.name = "Live session " + code;
        net.start();
        diff (true);                 // host: uploads the whole project; guest: nothing new to send
        startTimer (120);
        status = hosting ? "Hosting - send the code to your collaborators" : "Joined session " + code;
        if (onJoined) onJoined();
        if (st.notify) st.notify (hosting ? "Live session started - code " + code + ". Anyone with the code can join and make music with you."
                                          : "You joined live session " + code + ". Everything you change is shared instantly.");
        changed();
    }

    // ============================================================ serialising sections
    static String key (int t, int s) { return String (t) + "/" + String (s); }
    static String str (const XmlElement& x) { return x.toString (XmlElement::TextFormat().singleLine().withoutHeader()); }

    bool automated (AutoTarget::Kind k, int index) const
    {
        for (auto& c : st.project.clips) if (c.kind == Clip::AutomationClip && c.target.kind == k && (k == AutoTarget::Tempo || c.target.index == index)) return true;
        return false;
    }

    String sampleHashFor (const String& path)
    {
        if (path.isEmpty()) return {};
        auto it = pathHash.find (path);
        if (it != pathHash.end()) return it->second;
        File f (path);
        if (! f.existsAsFile() || f.getSize() > 150 * 1024 * 1024) return {};
        MemoryBlock data; f.loadFileAsData (data);
        const auto h = blobHash (data);
        pathHash[path] = h; hashPath[h] = path;
        net.addBlobJob ([this, h, data] { if (! net.hasBlob (h)) net.uploadBlob (h, data); });
        return h;
    }

    String serialiseMeta()
    {
        auto& p = st.project;
        XmlElement x ("Meta");
        if (! automated (AutoTarget::Tempo, 0)) x.setAttribute ("bpm", p.bpm);
        x.setAttribute ("key", p.key); x.setAttribute ("scale", p.scale); x.setAttribute ("swing", p.swing);
        auto* in = x.createNewChildElement ("Info");
        in->setAttribute ("title", p.info.title); in->setAttribute ("author", p.info.author); in->setAttribute ("genre", p.info.genre);
        in->setAttribute ("description", p.info.description); in->setAttribute ("notes", p.info.notes);
        for (auto& m : p.markers) { auto* e = x.createNewChildElement ("M"); e->setAttribute ("pos", m.pos); e->setAttribute ("name", m.name); }
        for (auto& [k, v] : p.keyLabels) { auto* e = x.createNewChildElement ("K"); e->setAttribute ("p", k); e->setAttribute ("l", v); }
        for (auto& l : p.midiLinks)
        { auto* e = x.createNewChildElement ("L"); e->setAttribute ("cc", l.cc); e->setAttribute ("name", l.name); e->setAttribute ("tk", (int) l.target.kind);
          e->setAttribute ("ti", l.target.index); e->setAttribute ("ts", l.target.slot); e->setAttribute ("tp", l.target.param); }
        return str (x);
    }
    bool refreshStates = false;          // set during a deep diff: re-read plugin settings
    String serialiseChannel (int i)
    {
        const auto& c = st.project.channels[(size_t) i];
        XmlElement e ("Ch");
        e.setAttribute ("name", c.name); e.setAttribute ("type", (int) c.type); e.setAttribute ("drum", (int) c.drum);
        e.setAttribute ("preset", c.synthPreset);
        if (c.type == InstType::Sampler)
        {
            e.setAttribute ("sampleHash", sampleHashFor (c.samplePath)); e.setAttribute ("sampleName", File (c.samplePath).getFileName());
            SampleLayer::write (c.layers, e, [this] (XmlElement& x, const SampleLayer& l) { x.setAttribute ("h", sampleHashFor (l.path)); x.setAttribute ("n", File (l.path).getFileName()); });
        }
        if (! automated (AutoTarget::ChannelVolume, i)) e.setAttribute ("volume", c.volume);
        if (! automated (AutoTarget::ChannelPan, i)) e.setAttribute ("pan", c.pan);
        e.setAttribute ("mute", c.mute); e.setAttribute ("solo", c.solo);
        e.setAttribute ("mixer", c.mixerTrack); e.setAttribute ("root", c.rootNote); e.setAttribute ("colour", c.colour.toString());
        auto& s = c.synth;
        e.setAttribute ("wave", s.wave); e.setAttribute ("a", s.attack); e.setAttribute ("d", s.decay); e.setAttribute ("s", s.sustain);
        e.setAttribute ("r", s.release); if (! automated (AutoTarget::SynthCutoff, i)) e.setAttribute ("cut", s.cutoff);
        e.setAttribute ("res", s.resonance); e.setAttribute ("det", s.detune); e.setAttribute ("oct", s.octave); e.setAttribute ("glide", s.glide);
        s.writeExtra (e);
        c.sampler.writeLegacy (e);
        if (c.type == InstType::Plugin)
        {
            if (auto* pl = c.plugin.get())
            {
                const auto state = pluginState (pl, refreshStates);
                auto ap = appliedInstrument.find (pl);
                std::unique_ptr<XmlElement> x;
                if (ap != appliedInstrument.end()) { x = parseXML (ap->second); if (x != nullptr && x->getStringAttribute ("state") != state) x.reset(); }
                if (x == nullptr)
                {
                    PluginDescription pd; pl->fillInPluginDescription (pd);
                    MemoryBlock mb; mb.fromBase64Encoding (state);
                    x = parseXML (AppState::instrumentXml (pd, mb));
                }
                if (x != nullptr) e.addChildElement (x.release());
            }
            else if (auto x = parseXML (c.missingPlugin)) e.addChildElement (x.release());
        }
        return str (e);
    }
    String serialisePattern (int i)
    {
        const auto& pt = st.project.patterns[(size_t) i];
        XmlElement e ("Pat");
        e.setAttribute ("name", pt.name); e.setAttribute ("length", pt.lengthSteps); e.setAttribute ("colour", pt.colour.toString());
        if (const auto cc = CCLane::encode (pt.lanes); cc.isNotEmpty()) e.setAttribute ("lanes", cc);
        for (int c = 0; c < (int) pt.notes.size(); ++c)
            for (auto& n : pt.notes[(size_t) c])
            {
                auto* ne = e.createNewChildElement ("N");
                ne->setAttribute ("c", c); ne->setAttribute ("p", n.pitch); ne->setAttribute ("s", n.start); ne->setAttribute ("l", n.length); ne->setAttribute ("v", n.velocity);
                if (n.slide) ne->setAttribute ("sl", true); if (n.slideFull) ne->setAttribute ("sf", true);
                if (n.pan != 0) ne->setAttribute ("pn", n.pan);
                if (n.probability < 1) ne->setAttribute ("pr", n.probability);
                if (n.label.isNotEmpty()) ne->setAttribute ("lb", n.label);
                if (n.fine != 0) ne->setAttribute ("fn", n.fine);
                if (n.modX != 0.5f) ne->setAttribute ("mx", n.modX);
                if (n.modY != 0) ne->setAttribute ("my", n.modY);
            }
        return str (e);
    }
    static void writeClip (XmlElement& e, const Clip& c)
    {
        e.setAttribute ("kind", (int) c.kind); e.setAttribute ("start", c.start); e.setAttribute ("length", c.length);
        e.setAttribute ("pattern", c.pattern); e.setAttribute ("asset", c.asset); e.setAttribute ("offset", c.offsetSec); if (c.insert >= 0) e.setAttribute ("insert", c.insert);
        e.setAttribute ("gain", c.gain); e.setAttribute ("pitch", c.pitch); e.setAttribute ("reverse", c.reverse);
        e.setAttribute ("fin", c.fadeIn); e.setAttribute ("fout", c.fadeOut); e.setAttribute ("muted", c.muted);
        e.setAttribute ("name", c.name); e.setAttribute ("colour", (int) c.colour.getARGB());
        if (c.takeGroup > 0) { e.setAttribute ("tg", c.takeGroup); e.setAttribute ("tn", c.take); }
        if (c.kind == Clip::AutomationClip)
        {
            e.setAttribute ("tk", (int) c.target.kind); e.setAttribute ("ti", c.target.index); e.setAttribute ("ts", c.target.slot); e.setAttribute ("tp", c.target.param);
            for (auto& pt : c.points) { auto* pe = e.createNewChildElement ("P"); pe->setAttribute ("x", pt.pos); pe->setAttribute ("y", pt.value); pe->setAttribute ("t", pt.tension); }
        }
    }
    static Clip readClip (const XmlElement& e, int track)
    {
        Clip c; c.kind = (Clip::Kind) e.getIntAttribute ("kind"); c.track = track;
        c.start = e.getDoubleAttribute ("start"); c.length = e.getDoubleAttribute ("length", 16);
        c.pattern = e.getIntAttribute ("pattern"); c.asset = e.getIntAttribute ("asset", -1); c.offsetSec = e.getDoubleAttribute ("offset"); c.insert = e.getIntAttribute ("insert", -1);
        c.gain = (float) e.getDoubleAttribute ("gain", 1.0); c.pitch = (float) e.getDoubleAttribute ("pitch"); c.reverse = e.getBoolAttribute ("reverse");
        c.fadeIn = e.getDoubleAttribute ("fin"); c.fadeOut = e.getDoubleAttribute ("fout"); c.muted = e.getBoolAttribute ("muted");
        c.name = e.getStringAttribute ("name"); c.colour = Colour ((uint32) e.getIntAttribute ("colour"));
        c.takeGroup = e.getIntAttribute ("tg"); c.take = e.getIntAttribute ("tn");
        c.target.kind = (AutoTarget::Kind) e.getIntAttribute ("tk"); c.target.index = e.getIntAttribute ("ti");
        c.target.slot = e.getIntAttribute ("ts"); c.target.param = e.getIntAttribute ("tp");
        for (auto* pe : e.getChildWithTagNameIterator ("P")) c.points.push_back ({ pe->getDoubleAttribute ("x"), (float) pe->getDoubleAttribute ("y"), (float) pe->getDoubleAttribute ("t") });
        return c;
    }
    String serialiseTracks()
    {
        XmlElement x ("Tracks");
        for (auto& t : st.project.tracks)
        {
            auto* e = x.createNewChildElement ("T");
            e->setAttribute ("name", t.name); e->setAttribute ("colour", (int) t.colour.getARGB()); e->setAttribute ("mute", t.mute);
            e->setAttribute ("solo", t.solo); e->setAttribute ("height", t.height); e->setAttribute ("insert", t.insert);
        }
        return str (x);
    }
    String pluginState (AudioPluginInstance* pl, bool refresh)
    {
        auto it = stateCache.find (pl);
        if (it != stateCache.end() && ! refresh) return it->second;
        MemoryBlock mb; pl->getStateInformation (mb);
        auto fresh = mb.toBase64Encoding();
        // some plugins never report exactly the settings they were given: if nothing changed since we applied
        // a collaborator's settings, keep reporting theirs, so two copies don't keep "correcting" each other
        auto b = appliedBaseline.find (pl);
        if (b != appliedBaseline.end())
        {
            if (b->second == fresh && it != stateCache.end()) return it->second;
            appliedBaseline.erase (b);
        }
        return stateCache[pl] = fresh;
    }
    String serialiseMixer (int t, bool refreshPluginStates)
    {
        auto& mt = *st.project.mixer[(size_t) t];
        XmlElement e ("Mix");
        e.setAttribute ("name", mt.name);
        if (! automated (AutoTarget::MixerVolume, t)) e.setAttribute ("volume", mt.volume);
        if (! automated (AutoTarget::MixerPan, t)) e.setAttribute ("pan", mt.pan);
        e.setAttribute ("mute", mt.mute); e.setAttribute ("solo", mt.solo); e.setAttribute ("width", mt.width); e.setAttribute ("invert", mt.invert);
        for (int k = 0; k < 3; ++k) if (mt.eqGain[(size_t) k] != 0) { e.setAttribute ("eqg" + String (k), mt.eqGain[(size_t) k]); e.setAttribute ("eqf" + String (k), mt.eqFreq[(size_t) k]); }
        e.setAttribute ("route", mt.route); e.setAttribute ("colour", (int) mt.colour.getARGB());
        for (int k = 0; k < kMaxSends; ++k)
            if (mt.sends[(size_t) k].level > 0)
            { auto* se = e.createNewChildElement ("Send"); se->setAttribute ("i", k); se->setAttribute ("to", mt.sends[(size_t) k].target); se->setAttribute ("level", mt.sends[(size_t) k].level); se->setAttribute ("pre", mt.sends[(size_t) k].pre); }
        for (int s = 0; s < kSlotsPerTrack; ++s)
        {
            auto* pl = mt.slots[(size_t) s].get();
            if (pl == nullptr)
            {
                auto ph = placeholders.find (key (t, s));
                if (ph != placeholders.end()) if (auto px = parseXML (ph->second)) e.addChildElement (px.release());
                continue;
            }
            placeholders.erase (key (t, s));      // you put your own plugin there
            auto* se = e.createNewChildElement ("Slot");
            se->setAttribute ("slot", s); se->setAttribute ("bypass", mt.bypass[(size_t) s]); se->setAttribute ("mix", mt.slotMix[(size_t) s]);
            PluginDescription pd; pl->fillInPluginDescription (pd);
            auto pdx = pd.createXml();
            pdx->removeAttribute ("lastFileModTime"); pdx->removeAttribute ("lastInfoUpdateTime");
            se->addChildElement (pdx.release());
            se->setAttribute ("state", pluginState (pl, refreshPluginStates));
        }
        return str (e);
    }
    String serialiseAsset (int i)
    {
        auto& a = st.project.assets[(size_t) i];
        auto it = assetHash.find (a.get());
        if (it == assetHash.end())
        {
            if (! encoding.count (a.get()) && a->buffer.getNumSamples() > 0)
            {
                encoding.insert (a.get());
                auto keep = a;     // shared_ptr keeps the audio alive while we encode
                net.addBlobJob ([this, keep, alive = aliveFlag]
                {
                    MemoryBlock flac;
                    encodeFlac (*keep, flac);
                    const auto h = blobHash (flac);
                    if (! net.hasBlob (h)) net.uploadBlob (h, flac);
                    MessageManager::callAsync ([this, keep, h, alive] { if (! *alive) return; assetHash[keep.get()] = h; hashAsset[h] = keep; encoding.erase (keep.get()); diff (false); });
                });
            }
            return {};
        }
        XmlElement e ("Asset");
        e.setAttribute ("name", a->name); e.setAttribute ("hash", it->second); e.setAttribute ("sr", a->sampleRate);
        return str (e);
    }
    static void encodeFlac (const AudioAsset& a, MemoryBlock& out)
    {
        FlacAudioFormat flac;
        auto* mos = new MemoryOutputStream (out, false);
        std::unique_ptr<AudioFormatWriter> w (flac.createWriterFor (mos, a.sampleRate > 0 && a.sampleRate <= 192000 ? a.sampleRate : 44100.0, (unsigned) jmax (1, a.buffer.getNumChannels()), 24, {}, 0));
        if (w == nullptr) { delete mos; return; }
        w->writeFromAudioSampleBuffer (a.buffer, 0, a.buffer.getNumSamples());
    }

    std::map<String, String> currentSections (bool refresh)
    {
        const ScopedValueSetter<bool> svs (refreshStates, refresh);
        adoptLoadedInstruments();
        std::map<String, String> m;
        auto& p = st.project;
        m["meta"] = serialiseMeta();
        for (int i = 0; i < (int) p.channels.size(); ++i) m["ch/" + String (i)] = serialiseChannel (i);
        for (int i = 0; i < (int) p.patterns.size(); ++i) m["pat/" + String (i)] = serialisePattern (i);
        std::map<int, std::unique_ptr<XmlElement>> perTrack;
        for (auto& c : p.clips)
        {
            auto& x = perTrack[c.track];
            if (x == nullptr) x = std::make_unique<XmlElement> ("Clips");
            writeClip (*x->createNewChildElement ("C"), c);
        }
        for (auto& [t, x] : perTrack) m["clips/" + String (t)] = str (*x);
        m["tracks"] = serialiseTracks();
        for (int i = 0; i < (int) p.assets.size(); ++i) { auto s = serialiseAsset (i); if (s.isNotEmpty()) m["asset/" + String (i)] = s; else if (known.count ("asset/" + String (i))) m["asset/" + String (i)] = known["asset/" + String (i)]; }
        for (int t = 0; t < kNumMixerTracks; ++t) m["mix/" + String (t)] = serialiseMixer (t, refresh);
        return m;
    }

    // send whatever changed since the last time
    void diff (bool force)
    {
        if (! joined) return;
        pruneCaches();
        auto cur = currentSections (force);
        Array<var> ops;
        StringArray what;
        for (auto& [id, data] : cur)
        {
            auto it = known.find (id);
            if (it != known.end() && it->second == data) continue;
            ops.add (jsonObj ({ { "id", id }, { "data", data } }));
            ++inFlight[id]; inFlightData[id] = data;
            known[id] = data;
            what.add (id);
        }
        std::vector<String> gone;
        for (auto& [id, data] : known) if (cur.find (id) == cur.end() && ! id.startsWith ("asset/")) gone.push_back (id);
        for (auto& id : gone) { ops.add (jsonObj ({ { "id", id }, { "data", var() } })); known.erase (id); ++inFlight[id]; inFlightData[id] = var(); }
        if (ops.isEmpty()) return;
        // tell others what we're doing
        String act;
        for (auto& id : what)
        {
            const int i = id.fromFirstOccurrenceOf ("/", false, false).getIntValue();
            if (id.startsWith ("pat/") && isPositiveAndBelow (i, (int) st.project.patterns.size())) act = "editing " + st.project.patterns[(size_t) i].name;
            else if (id.startsWith ("ch/") && isPositiveAndBelow (i, (int) st.project.channels.size())) act = "editing " + st.project.channels[(size_t) i].name;
            else if (id.startsWith ("mix/")) act = "mixing " + (i == 0 ? String ("the Master") : st.project.mixer[(size_t) i]->name);
            else if (id.startsWith ("clips/")) act = "arranging the Playlist";
            else if (id == "meta") act = "changing the song settings";
        }
        net.sendOps (ops, {}, act.isNotEmpty() && ! force ? jsonObj ({ { "activity", act } }) : var());
    }

    void reapplyRemoteSince (uint32 since)
    {
        if (! joined) return;
        Array<var> ops;
        for (auto& [id, v] : remoteLatest)
            if (v.epoch > since && ! id.startsWith ("mix/"))       // mixer isn't part of undo
                ops.add (jsonObj ({ { "id", id }, { "data", v.data } }));
        if (! ops.isEmpty()) applyOps (ops, true, false);
        // the sections you undid now differ from what everyone has: the next tick sends them
    }

    void pruneCaches()
    {
        std::set<AudioProcessor*> live;
        for (auto& mt : st.project.mixer) for (auto& sl : mt->slots) if (sl != nullptr) live.insert (sl.get());
        for (auto& c : st.project.channels) if (c.plugin != nullptr) live.insert (c.plugin.get());
        for (auto* m : { &stateCache, &appliedBaseline, &appliedInstrument })
            for (auto it = m->begin(); it != m->end();) it = live.count (it->first) ? std::next (it) : m->erase (it);
    }

    // ============================================================ applying other people's changes
    void applySnapshot (const DynamicObject& sections)
    {
        Array<var> ops;
        for (auto& nv : sections.getProperties()) ops.add (jsonObj ({ { "id", nv.name.toString() }, { "data", nv.value["data"] }, { "byName", "" } }));
        // fresh project: clear what's there, then apply everything
        st.engine.stop();
        if (onBeforeReplace) onBeforeReplace();
        for (int t = 0; t < kNumMixerTracks; ++t)
            for (int sl = 0; sl < kSlotsPerTrack; ++sl)
                if (st.project.mixer[(size_t) t]->slots[(size_t) sl] != nullptr) st.putPlugin (t, sl, nullptr);   // closes their windows safely
        placeholders.clear();
        st.applyRemote ([] (Project& p)
        {
            p.resetMixerAndTracks();
            p.channels.clear(); p.patterns.clear(); p.clips.clear(); p.assets.clear(); p.markers.clear(); p.keyLabels.clear(); p.midiLinks.clear();
            p.patterns.push_back ({});
        }, true);
        applyOps (ops, true);
        st.clearHistory();
    }

    // while you're in the middle of dragging something, other people's edits wait until you let go
    // (so nothing moves under your mouse), then they're applied in order
    static bool gestureInProgress() { return ModifierKeys::currentModifiers.isAnyMouseButtonDown(); }

    void handleUpdate (const var& r)
    {
        if (! joined) return;
        if (auto* cl = r["clients"].getArray()) readPeople (*cl);
        if (gestureInProgress() || ! deferred.empty())
        {
            const bool hasWork = (bool) r["resync"] || (r["ops"].getArray() != nullptr && r["ops"].getArray()->size() > 0);
            if (hasWork) deferred.push_back (r);
            changed();
            return;
        }
        applyUpdate (r);
    }

    // ---- who wins when two people change the same thing at once: the server's order (newest wins).
    // An edit of ours that's still on its way is newer than anything we receive meanwhile unless the server
    // says otherwise, so other people's versions of that section wait until ours is acknowledged.
    std::map<String, int> inFlight;            // section -> edits sent, not yet acknowledged
    std::map<String, var> inFlightData;        // section -> what we sent last
    std::map<String, int64> mySeq;             // section -> server order of our newest edit
    std::vector<var> held;                     // collaborators' edits waiting for our acknowledgement

    void acknowledged (const StringArray& ids, const Array<int64>& seqs)
    {
        for (int i = 0; i < ids.size(); ++i)
        {
            auto& n = inFlight[ids[i]];
            if (--n <= 0) { inFlight.erase (ids[i]); inFlightData.erase (ids[i]); }
            if (seqs[i] > 0) mySeq[ids[i]] = jmax (mySeq[ids[i]], seqs[i]);
        }
        if (held.empty() || ! joined) return;
        Array<var> ready; std::vector<var> still;
        for (auto& o : held)
        {
            const auto id = o["id"].toString();
            if (inFlight.count (id)) still.push_back (o);
            else if ((int64) o["seq"] > mySeq[id]) ready.add (o);       // theirs is newer than ours: it wins
        }
        held.swap (still);
        if (! ready.isEmpty()) applyOps (ready, false);
        changed();
    }

    void applyUpdate (const var& r)
    {
        if ((bool) r["resync"])
        {
            if (auto* secs = r["sections"].getDynamicObject())
            {
                known.clear(); held.clear();
                applySnapshot (*secs);
                // our own edits still on their way will land after the snapshot: keep them
                Array<var> mine;
                for (auto& [id, data] : inFlightData) mine.add (jsonObj ({ { "id", id }, { "data", data } }));
                if (! mine.isEmpty()) applyOps (mine, false, false);
            }
            changed(); return;
        }
        if (auto* ops = r["ops"].getArray())
        {
            Array<var> edits;
            for (auto& o : *ops)
            {
                if (o["id"].toString() == "#chat")
                {
                    auto m = JSON::parse (o["data"].toString());
                    chat.push_back ({ m["name"].toString(), m["colour"].toString(), m["text"].toString() });
                    if (st.notify) st.notify (m["name"].toString() + ": " + m["text"].toString());
                }
                else
                {
                    const auto id = o["id"].toString();
                    if (inFlight.count (id)) held.push_back (o);
                    else if (mySeq.count (id) && (int64) o["seq"] < mySeq[id]) {}          // older than our edit: ours already won
                    else edits.add (o);
                }
            }
            if (! edits.isEmpty()) applyOps (edits, false);
        }
        changed();
    }

    void applyOps (const Array<var>& ops, bool snapshot, bool remember = true)
    {
        if (remember) for (auto& o : ops) remoteLatest[o["id"].toString()] = { o["data"], st.remoteEpoch + 1 };
        bool channelsChanged = false;
        std::vector<std::pair<int, String>> mixers;
        std::vector<std::pair<int, String>> assetsToLoad;
        std::set<String> touched;
        String who;
        // order: meta, tracks, assets, channels, patterns, clips, mixer - so indices exist before they're used
        auto rank = [] (const String& id) { return id == "meta" ? 0 : id == "tracks" ? 1 : id.startsWith ("asset/") ? 2 : id.startsWith ("ch/") ? 3 : id.startsWith ("pat/") ? 4 : id.startsWith ("clips/") ? 5 : 6; };
        std::vector<var> sorted (ops.begin(), ops.end());
        std::stable_sort (sorted.begin(), sorted.end(), [&] (const var& a, const var& b) { return rank (a["id"].toString()) < rank (b["id"].toString()); });
        for (auto& o : sorted) if (o["id"].toString().startsWith ("ch/")) channelsChanged = true;

        st.applyRemote ([&] (Project& p)
        {
            for (auto& o : sorted)
            {
                const auto id = o["id"].toString();
                const bool removed = o["data"].isVoid() || o["data"].isUndefined();
                const auto data = o["data"].toString();
                if (o["byName"].toString().isNotEmpty()) who = o["byName"].toString();
                touched.insert (id);
                const int i = id.fromFirstOccurrenceOf ("/", false, false).getIntValue();
                auto x = removed ? nullptr : parseXML (data);
                if (! removed && x == nullptr) continue;
                if (id == "meta") applyMeta (p, *x);
                else if (id == "tracks") { int k = 0; for (auto* e : x->getChildIterator()) { if (k >= kNumPlaylistTracks) break; auto& t = p.tracks[(size_t) k++];
                                                t.name = e->getStringAttribute ("name"); t.colour = Colour ((uint32) e->getIntAttribute ("colour")); t.mute = e->getBoolAttribute ("mute");
                                                t.solo = e->getBoolAttribute ("solo"); t.height = (float) e->getDoubleAttribute ("height", 1.0); t.insert = e->getIntAttribute ("insert"); } }
                else if (id.startsWith ("ch/"))
                {
                    if (removed) { if (i < (int) p.channels.size()) p.channels.resize ((size_t) i); continue; }
                    if ((int) p.channels.size() <= i) p.channels.resize ((size_t) i + 1);
                    applyChannel (p.channels[(size_t) i], *x, i);
                }
                else if (id.startsWith ("pat/"))
                {
                    if (removed) { if (i < (int) p.patterns.size() && i > 0) p.patterns.resize ((size_t) i); continue; }
                    if ((int) p.patterns.size() <= i) p.patterns.resize ((size_t) i + 1);
                    auto& pt = p.patterns[(size_t) i];
                    pt.name = x->getStringAttribute ("name"); pt.lengthSteps = x->getIntAttribute ("length", 16); pt.colour = Colour::fromString (x->getStringAttribute ("colour", "ffb3122b"));
                    pt.notes.clear();
                    pt.lanes = CCLane::decode (x->getStringAttribute ("lanes"));
                    for (auto* ne : x->getChildWithTagNameIterator ("N"))
                    {
                        Note n; n.pitch = ne->getIntAttribute ("p"); n.start = ne->getDoubleAttribute ("s"); n.length = ne->getDoubleAttribute ("l", 1);
                        n.velocity = (float) ne->getDoubleAttribute ("v", 0.8); n.slide = ne->getBoolAttribute ("sl"); n.slideFull = ne->getBoolAttribute ("sf"); n.label = ne->getStringAttribute ("lb");
                        n.pan = (float) ne->getDoubleAttribute ("pn"); n.probability = (float) ne->getDoubleAttribute ("pr", 1.0);
                        n.fine = (float) ne->getDoubleAttribute ("fn"); n.modX = (float) ne->getDoubleAttribute ("mx", 0.5); n.modY = (float) ne->getDoubleAttribute ("my");
                        pt.forChannel (ne->getIntAttribute ("c")).push_back (n);
                    }
                }
                else if (id.startsWith ("clips/"))
                {
                    p.clips.erase (std::remove_if (p.clips.begin(), p.clips.end(), [i] (const Clip& c) { return c.track == i; }), p.clips.end());
                    if (! removed) for (auto* e : x->getChildIterator()) p.clips.push_back (readClip (*e, i));
                }
                else if (id.startsWith ("asset/"))
                {
                    if (removed) continue;
                    if ((int) p.assets.size() <= i) while ((int) p.assets.size() <= i) p.assets.push_back (std::make_shared<AudioAsset>());
                    const auto h = x->getStringAttribute ("hash");
                    auto cached = hashAsset.find (h);
                    if (cached != hashAsset.end()) p.assets[(size_t) i] = cached->second;
                    else
                    {
                        auto ph = std::make_shared<AudioAsset>();
                        ph->name = x->getStringAttribute ("name") + " (downloading...)"; ph->sampleRate = x->getDoubleAttribute ("sr", 44100);
                        p.assets[(size_t) i] = ph;
                        assetHash[ph.get()] = h;
                        assetsToLoad.push_back ({ i, h });
                    }
                }
                else if (id.startsWith ("mix/") && isPositiveAndBelow (i, kNumMixerTracks))
                {
                    if (removed) continue;
                    applyMixParams (*p.mixer[(size_t) i], *x, i);
                    mixers.push_back ({ i, data });
                }
            }
        }, channelsChanged);

        for (auto& [t, data] : mixers) applyMixPlugins (t, data);
        if (needsInstrumentLoad)
        {
            needsInstrumentLoad = false;
            st.loadChannelPlugins ([this, alive = aliveFlag] (const StringArray& missing)
            {
                if (! *alive) return;
                StringArray fresh; for (auto& m : missing) if (toldMissing.insert (m).second) fresh.add (m);
                if (! fresh.isEmpty() && st.notify) st.notify ("A collaborator uses " + fresh.joinIntoString (", ") + " - not installed on this Mac, so you won't hear it (it stays in the session).");
            });
        }
        for (auto& [i, h] : assetsToLoad) downloadAsset (i, h);
        // what we now hold for these sections = what we'd send, so nothing echoes back
        auto cur = currentSections (false);
        for (auto& id : touched) { auto it = cur.find (id); if (it != cur.end()) known[id] = it->second; else known.erase (id); }
        st.selectedChannel = jlimit (0, jmax (0, (int) st.project.channels.size() - 1), st.selectedChannel);
        if (! snapshot && who.isNotEmpty() && st.notify && Time::getMillisecondCounter() - lastToast > 2500)
        {
            lastToast = Time::getMillisecondCounter();
            String what = "the project";
            for (auto& id : touched)
            {
                const int i = id.fromFirstOccurrenceOf ("/", false, false).getIntValue();
                if (id.startsWith ("pat/") && isPositiveAndBelow (i, (int) st.project.patterns.size())) what = st.project.patterns[(size_t) i].name;
                else if (id.startsWith ("ch/") && isPositiveAndBelow (i, (int) st.project.channels.size())) what = st.project.channels[(size_t) i].name;
                else if (id.startsWith ("mix/")) what = "the mixer";
                else if (id.startsWith ("clips/")) what = "the Playlist";
            }
            st.notify (who + " changed " + what);
        }
    }

    void applyMeta (Project& p, const XmlElement& x)
    {
        if (x.hasAttribute ("bpm")) p.bpm = x.getDoubleAttribute ("bpm", p.bpm);
        p.key = x.getIntAttribute ("key", p.key); p.scale = x.getIntAttribute ("scale", p.scale); p.swing = (float) x.getDoubleAttribute ("swing");
        if (auto* in = x.getChildByName ("Info"))
            p.info = { in->getStringAttribute ("title"), in->getStringAttribute ("author"), in->getStringAttribute ("genre"), in->getStringAttribute ("description"), in->getStringAttribute ("notes"), p.info.artwork };
        p.markers.clear(); p.keyLabels.clear(); p.midiLinks.clear();
        for (auto* e : x.getChildWithTagNameIterator ("M")) p.markers.push_back ({ e->getDoubleAttribute ("pos"), e->getStringAttribute ("name") });
        for (auto* e : x.getChildWithTagNameIterator ("K")) p.keyLabels[e->getIntAttribute ("p")] = e->getStringAttribute ("l");
        for (auto* e : x.getChildWithTagNameIterator ("L"))
        {
            Project::MidiLink l; l.cc = e->getIntAttribute ("cc"); l.name = e->getStringAttribute ("name");
            l.target.kind = (AutoTarget::Kind) e->getIntAttribute ("tk"); l.target.index = e->getIntAttribute ("ti"); l.target.slot = e->getIntAttribute ("ts"); l.target.param = e->getIntAttribute ("tp");
            p.midiLinks.push_back (l);
        }
    }

    // an instrument loaded from a collaborator's settings: from now on report exactly their description + state
    // until someone actually changes it (so different plugin formats / slightly different state never ping-pong)
    void adoptLoadedInstruments()
    {
        for (int i = 0; i < (int) st.project.channels.size(); ++i)
        {
            auto& c = st.project.channels[(size_t) i];
            auto it = pendingInstrument.find (i);
            if (it == pendingInstrument.end() || c.plugin == nullptr) continue;
            if (! appliedInstrument.count (c.plugin.get()))
            {
                PluginDescription want; MemoryBlock state;
                if (AppState::parseInstrumentXml (it->second, want, state) && c.plugin->getName().isNotEmpty())
                {
                    auto x = parseXML (it->second);
                    appliedInstrument[c.plugin.get()] = it->second;
                    stateCache[c.plugin.get()] = x != nullptr ? x->getStringAttribute ("state") : String();
                    MemoryBlock now; c.plugin->getStateInformation (now); appliedBaseline[c.plugin.get()] = now.toBase64Encoding();
                }
            }
            pendingInstrument.erase (it);
        }
    }
    static bool samePlugin (const PluginDescription& a, const PluginDescription& b)
    {
        return a.createIdentifierString() == b.createIdentifierString() || (a.name == b.name && a.manufacturerName == b.manufacturerName);
    }
    bool needsInstrumentLoad = false;
    std::set<String> toldMissing;

    void applyInstrument (Channel& c, const XmlElement& e, int index)
    {
        auto* ins = e.getChildByName ("Instrument");
        if (ins == nullptr) { c.plugin = nullptr; c.missingPlugin = {}; return; }
        const String xml = ins->toString (XmlElement::TextFormat().singleLine().withoutHeader());
        PluginDescription want; MemoryBlock state;
        if (! AppState::parseInstrumentXml (xml, want, state)) return;
        if (auto* pl = c.plugin.get())
        {
            PluginDescription have; pl->fillInPluginDescription (have);
            if (samePlugin (have, want))
            {
                const auto s64 = ins->getStringAttribute ("state");
                if (stateCache[pl] != s64)
                {
                    pl->setStateInformation (state.getData(), (int) state.getSize());
                    stateCache[pl] = s64;
                    MemoryBlock now; pl->getStateInformation (now); appliedBaseline[pl] = now.toBase64Encoding();
                }
                appliedInstrument[pl] = xml;
                return;
            }
        }
        if (c.plugin == nullptr && c.missingPlugin == xml) return;
        c.plugin = nullptr;                // released after the instruments are rebuilt (never on the audio thread)
        c.missingPlugin = xml;
        pendingInstrument[index] = xml;
        needsInstrumentLoad = true;
    }

    void applyChannel (Channel& c, const XmlElement& e, int index)
    {
        c.name = e.getStringAttribute ("name"); c.type = (InstType) e.getIntAttribute ("type"); c.drum = (DrumKind) e.getIntAttribute ("drum");
        c.synthPreset = e.getIntAttribute ("preset");
        if (e.hasAttribute ("volume")) c.volume = (float) e.getDoubleAttribute ("volume", 0.8);
        if (e.hasAttribute ("pan")) c.pan = (float) e.getDoubleAttribute ("pan");
        c.mute = e.getBoolAttribute ("mute"); c.solo = e.getBoolAttribute ("solo");
        c.mixerTrack = e.getIntAttribute ("mixer", 1); c.rootNote = e.getIntAttribute ("root", 60); c.colour = Colour::fromString (e.getStringAttribute ("colour", "ffd0142f"));
        auto& s = c.synth;
        s.wave = e.getIntAttribute ("wave"); s.attack = (float) e.getDoubleAttribute ("a", 0.005); s.decay = (float) e.getDoubleAttribute ("d", 0.25);
        s.sustain = (float) e.getDoubleAttribute ("s", 0.7); s.release = (float) e.getDoubleAttribute ("r", 0.25);
        if (e.hasAttribute ("cut")) s.cutoff = (float) e.getDoubleAttribute ("cut", 6000);
        s.resonance = (float) e.getDoubleAttribute ("res", 0.2); s.detune = (float) e.getDoubleAttribute ("det", 0.2); s.octave = e.getIntAttribute ("oct"); s.glide = (float) e.getDoubleAttribute ("glide", 0.06);
        s.readExtra (e);
        c.sampler.readLegacy (e);
        if (c.type == InstType::Plugin) applyInstrument (c, e, index);
        else { c.plugin = nullptr; c.missingPlugin = {}; }
        if (c.type == InstType::Sampler)
        {
            c.layers = SampleLayer::read (e);
            int li = 0;
            for (auto* x : e.getChildWithTagNameIterator ("Layer"))
                if (li < (int) c.layers.size()) c.layers[(size_t) li++].path = resolveSample (x->getStringAttribute ("h"), x->getStringAttribute ("n", "layer.wav"), index);
            const auto h = e.getStringAttribute ("sampleHash");
            if (h.isNotEmpty()) c.samplePath = resolveSample (h, e.getStringAttribute ("sampleName", "sample.wav"), index);
        }
        else c.layers.clear();
    }
    // a sound shared in the session: the local copy if we have it, otherwise the cache path (downloaded in the background)
    String resolveSample (const String& h, const String& name, int index)
    {
        if (h.isEmpty()) return {};
        auto known2 = hashPath.find (h);
        if (known2 != hashPath.end() && File (known2->second).existsAsFile()) return known2->second;
        auto f = cacheDir().getChildFile (h).getChildFile (File::createLegalFileName (name));
        pathHash[f.getFullPathName()] = h; hashPath[h] = f.getFullPathName();
        if (! f.existsAsFile()) downloadSample (h, f, index);
        return f.getFullPathName();
    }
    static File cacheDir() { auto d = AppState::homeDir ("Session Sounds"); return d; }

    void downloadSample (const String& h, const File& f, int channel)
    {
        if (downloading.count (h)) return;
        downloading.insert (h);
        net.addBlobJob ([this, h, f, channel, alive = aliveFlag]
        {
            MemoryBlock data;
            const bool ok = net.downloadBlob (h, data);
            if (ok) { f.getParentDirectory().createDirectory(); f.replaceWithData (data.getData(), data.getSize()); }
            MessageManager::callAsync ([this, h, ok, channel, alive] { if (! *alive) return; downloading.erase (h); if (ok) { st.engine.rebuildInstruments(); st.sendChangeMessage(); } ignoreUnused (channel); });
        });
    }
    void downloadAsset (int index, const String& h)
    {
        if (downloading.count (h)) return;
        downloading.insert (h);
        net.addBlobJob ([this, index, h, alive = aliveFlag]
        {
            MemoryBlock data;
            if (! net.downloadBlob (h, data)) { MessageManager::callAsync ([this, h, alive] { if (*alive) downloading.erase (h); }); return; }
            FlacAudioFormat flac;
            auto asset = std::make_shared<AudioAsset>();
            if (std::unique_ptr<AudioFormatReader> r { flac.createReaderFor (new MemoryInputStream (data, true), true) })
            {
                asset->sampleRate = r->sampleRate;
                asset->buffer.setSize (2, (int) r->lengthInSamples);
                r->read (&asset->buffer, 0, (int) r->lengthInSamples, 0, true, true);
            }
            MessageManager::callAsync ([this, index, h, asset, alive]
            {
                if (! *alive) return;
                downloading.erase (h);
                auto& p = st.project;
                if (! isPositiveAndBelow (index, (int) p.assets.size())) return;
                auto it = assetHash.find (p.assets[(size_t) index].get());
                if (it == assetHash.end() || it->second != h) return;          // replaced meanwhile
                asset->name = p.assets[(size_t) index]->name.upToFirstOccurrenceOf (" (downloading...)", false, false);
                assetHash[asset.get()] = h; hashAsset[h] = asset;
                st.applyRemote ([&] (Project& pr) { pr.assets[(size_t) index] = asset; }, false);
                known["asset/" + String (index)] = serialiseAsset (index);
            });
        });
    }

    void applyMixParams (MixerTrack& mt, const XmlElement& x, int t)
    {
        mt.name = x.getStringAttribute ("name");
        if (x.hasAttribute ("volume")) mt.volume = (float) x.getDoubleAttribute ("volume", 0.8);
        if (x.hasAttribute ("pan")) mt.pan = (float) x.getDoubleAttribute ("pan");
        mt.mute = x.getBoolAttribute ("mute"); mt.solo = x.getBoolAttribute ("solo"); mt.width = (float) x.getDoubleAttribute ("width", 1.0);
        for (int q = 0; q < 3; ++q) { mt.eqGain[(size_t) q] = (float) x.getDoubleAttribute ("eqg" + String (q)); mt.eqFreq[(size_t) q] = (float) x.getDoubleAttribute ("eqf" + String (q), mt.eqFreq[(size_t) q]); }
        mt.invert = x.getBoolAttribute ("invert"); mt.route = x.getIntAttribute ("route", t == 0 ? -1 : 0); mt.colour = Colour ((uint32) x.getIntAttribute ("colour"));
        for (auto& sd : mt.sends) sd = {};
        for (auto* se : x.getChildWithTagNameIterator ("Send"))
        {
            const int k = se->getIntAttribute ("i");
            if (isPositiveAndBelow (k, kMaxSends)) mt.sends[(size_t) k] = { se->getIntAttribute ("to"), (float) se->getDoubleAttribute ("level"), se->getBoolAttribute ("pre") };
        }
        for (auto* se : x.getChildWithTagNameIterator ("Slot"))
        {
            const int s = se->getIntAttribute ("slot");
            if (! isPositiveAndBelow (s, kSlotsPerTrack)) continue;
            mt.bypass[(size_t) s] = se->getBoolAttribute ("bypass"); mt.slotMix[(size_t) s] = (float) se->getDoubleAttribute ("mix", 1.0);
        }
    }

    // plugins: same plugin -> just restore its state; different -> load it (async); missing on this Mac -> keep a placeholder
    void applyMixPlugins (int t, const String& data)
    {
        auto x = parseXML (data);
        if (x == nullptr) return;
        std::array<XmlElement*, kSlotsPerTrack> remote {};
        for (auto* se : x->getChildWithTagNameIterator ("Slot")) { const int s = se->getIntAttribute ("slot"); if (isPositiveAndBelow (s, kSlotsPerTrack)) remote[(size_t) s] = se; }
        auto& mt = *st.project.mixer[(size_t) t];
        for (int s = 0; s < kSlotsPerTrack; ++s)
        {
            auto* r = remote[(size_t) s];
            auto* local = mt.slots[(size_t) s].get();
            if (r == nullptr)
            {
                placeholders.erase (key (t, s));
                if (local != nullptr) st.putPlugin (t, s, nullptr);
                continue;
            }
            PluginDescription pd;
            if (auto* pdx = r->getChildByName ("PLUGIN")) pd.loadFromXml (*pdx);
            const auto state = r->getStringAttribute ("state");
            if (local != nullptr)
            {
                PluginDescription lpd; local->fillInPluginDescription (lpd);
                if (lpd.createIdentifierString() == pd.createIdentifierString() || (lpd.name == pd.name && lpd.pluginFormatName == pd.pluginFormatName))
                {
                    if (stateCache[local] != state)
                    {
                        MemoryBlock mb; mb.fromBase64Encoding (state);
                        { const ScopedLock sl (st.project.lock); local->setStateInformation (mb.getData(), (int) mb.getSize()); }
                        stateCache[local] = state;
                        MemoryBlock now; local->getStateInformation (now); appliedBaseline[local] = now.toBase64Encoding();
                    }
                    continue;
                }
            }
            // need a different plugin here
            placeholders[key (t, s)] = str (*r);
            const PluginDescription* use = nullptr;
            PluginDescription found;
            if (pd.pluginFormatName == "Zone") { found = pd; use = &found; }
            else
            {
                for (auto& d : st.knownPlugins.getTypes())
                    if (d.createIdentifierString() == pd.createIdentifierString() || (d.name == pd.name && d.manufacturerName == pd.manufacturerName && d.pluginFormatName == pd.pluginFormatName))
                    { found = d; use = &found; break; }
                if (use == nullptr)
                    for (auto& d : st.knownPlugins.getTypes())
                        if (d.name == pd.name && d.manufacturerName == pd.manufacturerName) { found = d; use = &found; break; }     // AU <-> VST3 of the same plugin
            }
            if (use == nullptr)
            {
                if (local != nullptr) st.putPlugin (t, s, nullptr);
                if (st.notify) st.notify ("A collaborator used " + pd.name + " (" + pd.manufacturerName + ") on " + mt.name + " - it isn't installed on this Mac, so you won't hear it (it stays in the session).");
                continue;
            }
            const bool byp = r->getBoolAttribute ("bypass");
            st.createPlugin (*use, [this, t, s, state, byp, alive = aliveFlag] (std::unique_ptr<AudioPluginInstance> inst, const String&)
            {
                if (! *alive || inst == nullptr) return;
                MemoryBlock mb; mb.fromBase64Encoding (state);
                inst->setStateInformation (mb.getData(), (int) mb.getSize());
                stateCache[inst.get()] = state;
                { MemoryBlock now; inst->getStateInformation (now); appliedBaseline[inst.get()] = now.toBase64Encoding(); }
                const ScopedValueSetter<bool> svs (applyingPlugin, true);
                st.putPlugin (t, s, std::move (inst));
                { const ScopedLock sl (st.project.lock); st.project.mixer[(size_t) t]->bypass[(size_t) s] = byp; }
                placeholders.erase (key (t, s));
                known["mix/" + String (t)] = serialiseMixer (t, false);
            });
        }
    }

    void readPeople (const Array<var>& cl)
    {
        people.clear();
        for (auto& c : cl) people.push_back ({ c["id"].toString(), c["name"].toString(), c["colour"].toString(), c["activity"].toString() });
    }

    void timerCallback() override
    {
        if (! joined) return;
        if (! deferred.empty() && ! gestureInProgress())
        {
            auto q = std::move (deferred);
            deferred.clear();
            diff (false);                   // send what you just did first
            for (auto& r : q) applyUpdate (r);
        }
        const bool deep = ++ticks % 25 == 0;               // every ~3 s: also check plugin settings changed inside plugin windows
        if (st.changeCounter != lastCounter || deep)
        {
            lastCounter = st.changeCounter;
            diff (deep);
        }
        if (ticks % 8 == 0) changed();
    }
    void changed() { if (onChange) onChange(); }

    AppState& st;
    CollabSession net;
    bool joined = false, applyingPlugin = false, connecting = false;
    std::thread connector;
    std::vector<var> deferred;
    struct RemoteVersion { var data; uint32 epoch; };
    std::map<String, RemoteVersion> remoteLatest;      // the newest version of each section a collaborator sent
    std::map<AudioProcessor*, String> appliedBaseline;
    std::map<AudioProcessor*, String> appliedInstrument;     // instrument description + state exactly as a collaborator sent it
    std::map<int, String> pendingInstrument;                 // channel -> instrument being loaded from a collaborator   // what a plugin reports right after we loaded someone else's settings into it
    std::map<String, String> known;                 // section id -> what everyone has
    std::map<String, String> placeholders;          // "track/slot" -> slot XML of a plugin we couldn't load
    std::map<String, String> pathHash, hashPath;    // local sample file <-> content hash
    std::map<const AudioAsset*, String> assetHash;
    std::map<String, std::shared_ptr<AudioAsset>> hashAsset;
    std::map<AudioProcessor*, String> stateCache;
    std::set<const AudioAsset*> encoding;
    std::set<String> downloading;
    uint32 lastCounter = 0, lastToast = 0;
    int ticks = 0;
    std::shared_ptr<bool> aliveFlag = std::make_shared<bool> (true);
};

// ------------------------------------------------------------------------------------------------ top-bar: who's in the session
class PeopleDots : public Component, private Timer
{
public:
    explicit PeopleDots (CollabClient& c) : collab (c) { setHelp (*this, "Live session: who's here right now. Click to open the Live Session window."); startTimerHz (2); }
    std::function<void()> onClick;
    void paint (Graphics& g) override
    {
        if (! collab.inSession()) return;
        auto r = getLocalBounds().toFloat().reduced (2, 6);
        float x = r.getX();
        for (auto& p : collab.people)
        {
            if (x + 18 > r.getRight() - 40) break;
            const auto c = Colour::fromString ("ff" + p.colour.fromFirstOccurrenceOf ("#", false, false));
            g.setColour (c); g.fillEllipse (x, r.getCentreY() - 8, 16, 16);
            g.setColour (Colours::black.withAlpha (0.75f)); g.setFont (zfont (9.5f, true));
            g.drawText (p.name.substring (0, 1).toUpperCase(), Rectangle<float> (x, r.getCentreY() - 8, 16, 16), Justification::centred);
            x += 19;
        }
        g.setColour (collab.online() ? col::good : col::ember); g.setFont (zfont (10.0f, true));
        g.drawText (collab.online() ? "LIVE" : "...", Rectangle<float> (x + 2, r.getY(), 40, r.getHeight()), Justification::centredLeft);
    }
    void mouseUp (const MouseEvent&) override { if (onClick) onClick(); }
private:
    void timerCallback() override
    {
        const auto sig = String ((int) collab.people.size()) + (collab.online() ? "1" : "0") + (collab.inSession() ? "1" : "0");
        if (sig != last) { last = sig; if (auto* p = getParentComponent()) p->resized(); repaint(); }
    }
    CollabClient& collab; String last;
};

// ------------------------------------------------------------------------------------------------ the Live Session window
class CollabPanel : public Component, private Timer
{
public:
    explicit CollabPanel (AppState& s, CollabClient& c) : st (s), collab (c)
    {
        auto field = [this] (TextEditor& t, const String& hint) { addAndMakeVisible (t); t.setTextToShowWhenEmpty (hint, col::dim); };
        field (server, "Server address (e.g. zone-studios-collab.onrender.com)");
        field (name, "Your name");
        field (pw, "Password (optional)");
        field (codeIn, "Session code");
        field (chatIn, "Message your collaborators...  (Enter to send)");
        server.setText (st.collabServer, false);
        name.setText (st.collabName.isNotEmpty() ? st.collabName : SystemStats::getFullUserName(), false);
        pw.setPasswordCharacter ((juce_wchar) 0x2022);
        codeIn.setInputRestrictions (6, "ABCDEFGHJKLMNPQRSTUVWXYZ23456789abcdefghjkmnpqrstuvwxyz");
        for (auto* b : { &hostB, &joinB, &leaveB, &copyB }) addAndMakeVisible (b);
        hostB.setButtonText ("HOST A NEW SESSION"); joinB.setButtonText ("JOIN"); leaveB.setButtonText ("LEAVE SESSION"); copyB.setButtonText ("COPY CODE");
        setHelp (hostB, "Start a live session with the project you have open. Share the code so others can join.");
        setHelp (joinB, "Join a session with a code (this replaces the project you have open - save it first if needed)");
        hostB.onClick = [this] { if (collab.busy()) return; remember(); collab.host (server.getText(), name.getText(), pw.getText()); };
        joinB.onClick = [this]
        {
            remember();
            auto go = [this] { collab.join (server.getText(), codeIn.getText(), name.getText(), pw.getText()); };
            if (st.dirty)
                AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Join session?", "Joining replaces the project you have open with the session's project. Unsaved changes will be lost.",
                                              "Join", "Cancel", nullptr, ModalCallbackFunction::create ([go] (int r) { if (r == 1) go(); }));
            else go();
        };
        leaveB.onClick = [this] { collab.leave(); };
        copyB.onClick = [this] { SystemClipboard::copyTextToClipboard (collab.code); if (st.notify) st.notify ("Session code " + collab.code + " copied - send it to your collaborators."); };
        addAndMakeVisible (log);
        log.setMultiLine (true); log.setReadOnly (true); log.setScrollbarsShown (true);
        log.setColour (TextEditor::backgroundColourId, tok::surface0);
        chatIn.onReturnKey = [this] { collab.sendChat (chatIn.getText()); chatIn.clear(); };
        collab.onChange = [this] { refresh(); };
        server.onReturnKey = [this] { remember(); };
        codeIn.onReturnKey = [this] { joinB.triggerClick(); };
        refresh();
        startTimerHz (2);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (tok::surface0);
        g.setColour (col::accent); g.setFont (zfont (16.0f, true));
        g.drawText ("LIVE SESSION", 12, 8, 300, 22, Justification::centredLeft);
        g.setColour (collab.inSession() ? (collab.online() ? col::good : col::ember) : col::dim); g.setFont (zfont (12.0f));
        g.drawText (collab.status + (collab.inSession() ? (collab.online() ? String ("   |   connected") : String ("   |   reconnecting...")) : String()), 130, 8, getWidth() - 140, 22, Justification::centredLeft);
        if (collab.inSession())
        {
            g.setColour (col::text); g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 30.0f, Font::bold)));
            g.drawText (collab.code, 12, 36, 200, 40, Justification::centredLeft);
            int y = peopleY();
            g.setColour (col::dim); g.setFont (zfont (10.5f, true)); g.drawText ("IN THIS SESSION", 12, y - 18, 200, 14, Justification::centredLeft);
            for (auto& p : collab.people)
            {
                g.setColour (Colour::fromString ("ff" + p.colour.fromFirstOccurrenceOf ("#", false, false))); g.fillEllipse (12.0f, (float) y + 3, 14, 14);
                g.setColour (col::text); g.setFont (zfont (13.0f, true)); g.drawText (p.name + (p.name == collab.myName() ? "  (you)" : String()), 34, y, 180, 20, Justification::centredLeft);
                g.setColour (col::dim); g.setFont (zfont (12.0f)); g.drawText (p.activity, 210, y, getWidth() - 220, 20, Justification::centredLeft);
                y += 22;
            }
        }
        else
        {
            g.setColour (col::dim); g.setFont (zfont (12.0f));
            g.drawFittedText ("Make music together in real time. Everyone hears their own copy; notes, patterns, the Playlist, mixer moves and effects sync live. "
                              "Sounds and recordings are shared automatically.", Rectangle<int> (12, 200, getWidth() - 24, 40), Justification::topLeft, 3);
        }
    }
    ~CollabPanel() override { collab.onChange = nullptr; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12).withTrimmedTop (30);
        if (! collab.inSession())
        {
            server.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            auto row = r.removeFromTop (28); name.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3)); row.removeFromLeft (6); pw.setBounds (row);
            r.removeFromTop (10);
            hostB.setBounds (r.removeFromTop (34)); r.removeFromTop (10);
            row = r.removeFromTop (30); joinB.setBounds (row.removeFromRight (90)); row.removeFromRight (6); codeIn.setBounds (row);
            r.removeFromTop (54);
        }
        else
        {
            copyB.setBounds (220, 44, 110, 26); leaveB.setBounds (getWidth() - 152, 44, 140, 26);
            r.removeFromTop (peopleY() - 30 + (int) collab.people.size() * 22);
        }
        chatIn.setBounds (r.removeFromBottom (30)); r.removeFromBottom (6);
        log.setBounds (r);
        for (auto* c : std::initializer_list<Component*> { &server, &name, &pw, &hostB, &codeIn, &joinB }) c->setVisible (! collab.inSession());
        for (auto* c : std::initializer_list<Component*> { &leaveB, &copyB, &chatIn, &log }) c->setVisible (collab.inSession());
    }

private:
    int peopleY() const { return 104; }
    void remember() { st.collabServer = server.getText().trim(); st.collabName = name.getText().trim(); st.saveSettings(); }
    void refresh()
    {
        String t;
        for (auto& c : collab.chat) t << c.name << ":  " << c.text << "\n";
        if (t != lastLog) { lastLog = t; log.setText (t, false); log.moveCaretToEnd(); }
        resized(); repaint();
    }
    void timerCallback() override { repaint(); }

    AppState& st; CollabClient& collab;
    TextEditor server, name, pw, codeIn, chatIn, log;
    TextButton hostB, joinB, leaveB, copyB;
    String lastLog;
};

} // namespace zs
