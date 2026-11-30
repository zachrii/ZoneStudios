// Zone Studios - save / open projects (.zsp, format v2), automatic backups and beginner templates
#pragma once
#include "AppState.h"

namespace zs
{

struct ProjectIO
{
    // ------------------------------------------------------------ save
    static bool save (AppState& st, const File& file, bool autosave = false)
    {
        auto& p = st.project;
        if (st.captureWorkspace) p.workspaceXml = st.captureWorkspace();
        XmlElement root ("ZoneStudiosProject");
        root.setAttribute ("version", 2);
        root.setAttribute ("swing", p.swing);
        root.setAttribute ("name", file.getFileNameWithoutExtension());
        root.setAttribute ("bpm", p.bpm);
        root.setAttribute ("key", p.key);
        root.setAttribute ("scale", p.scale);

        auto* chans = root.createNewChildElement ("Channels");
        for (auto& c : p.channels)
        {
            auto* e = chans->createNewChildElement ("Channel");
            e->setAttribute ("name", c.name); e->setAttribute ("type", (int) c.type); e->setAttribute ("drum", (int) c.drum);
            e->setAttribute ("preset", c.synthPreset); e->setAttribute ("sample", c.samplePath);
            SampleLayer::write (c.layers, *e);
            e->setAttribute ("volume", c.volume); e->setAttribute ("pan", c.pan); e->setAttribute ("mute", c.mute);
            e->setAttribute ("mixer", c.mixerTrack); e->setAttribute ("root", c.rootNote); e->setAttribute ("colour", c.colour.toString());
            auto& s = c.synth;
            e->setAttribute ("wave", s.wave); e->setAttribute ("a", s.attack); e->setAttribute ("d", s.decay); e->setAttribute ("s", s.sustain);
            e->setAttribute ("r", s.release); e->setAttribute ("cut", s.cutoff); e->setAttribute ("res", s.resonance);
            e->setAttribute ("det", s.detune); e->setAttribute ("oct", s.octave); e->setAttribute ("glide", s.glide);
            s.writeExtra (*e);
            c.sampler.writeLegacy (*e); e->setAttribute ("solo", c.solo);
            if (c.type == InstType::Plugin)
            {
                const String ix = c.plugin != nullptr ? AppState::instrumentXml (*c.plugin) : c.missingPlugin;
                if (auto x = parseXML (ix)) e->addChildElement (x.release());
                // settings that couldn't be applied on this computer travel with the project untouched
                if (c.keptPlugin.isNotEmpty()) if (auto k = parseXML (c.keptPlugin)) { k->setTagName ("KeptInstrument"); e->addChildElement (k.release()); }
            }
        }
        auto* pats = root.createNewChildElement ("Patterns");
        for (auto& pt : p.patterns)
        {
            auto* e = pats->createNewChildElement ("Pattern");
            e->setAttribute ("name", pt.name); e->setAttribute ("length", pt.lengthSteps); e->setAttribute ("colour", pt.colour.toString());
            if (const auto cc = CCLane::encode (pt.lanes); cc.isNotEmpty()) e->setAttribute ("lanes", cc);
            for (int c = 0; c < (int) pt.notes.size(); ++c)
                for (auto& n : pt.notes[(size_t) c])
                {
                    auto* ne = e->createNewChildElement ("N");
                    ne->setAttribute ("c", c); ne->setAttribute ("p", n.pitch); ne->setAttribute ("s", n.start);
                    ne->setAttribute ("l", n.length); ne->setAttribute ("v", n.velocity);
                    if (n.slide) ne->setAttribute ("sl", true); if (n.slideFull) ne->setAttribute ("sf", true);
                    if (n.pan != 0) ne->setAttribute ("pn", n.pan);
                    if (n.probability < 1) ne->setAttribute ("pr", n.probability);
                    if (n.label.isNotEmpty()) ne->setAttribute ("lb", n.label);
                    if (n.fine != 0) ne->setAttribute ("fn", n.fine);
                    if (n.modX != 0.5f) ne->setAttribute ("mx", n.modX);
                    if (n.modY != 0) ne->setAttribute ("my", n.modY);
                }
        }
        // audio: written as WAV files in "<project> Audio"
        auto audioDir = file.getSiblingFile (file.getFileNameWithoutExtension() + " Audio");
        auto* assets = root.createNewChildElement ("Assets");
        for (int i = 0; i < (int) p.assets.size(); ++i)
        {
            auto& a = *p.assets[(size_t) i];
            audioDir.createDirectory();
            if (a.buffer.getNumSamples() == 0 && a.file != File())
            {
                // the audio file couldn't be found when this was opened: keep pointing at it, so it comes back when the file does
                auto* e = assets->createNewChildElement ("Asset");
                e->setAttribute ("name", a.name); e->setAttribute ("file", a.file.getFileName());
                continue;
            }
            // the file name carries a fingerprint of the audio, so an edited recording is never confused with the old file
            auto f = audioDir.getChildFile (File::createLegalFileName (String (i + 1) + " " + a.name) + " " + fingerprint (a.buffer) + ".wav");
            if (! f.existsAsFile())
            {
                // 32-bit float keeps every sample exactly (24-bit clipped anything above 0 dB). Written beside it first, so a
                // full disk can't leave half a recording under the final name, and then the old project file stays as it was.
                TemporaryFile temp (f);
                bool written = false;
                WavAudioFormat wav;
                if (auto stream = std::unique_ptr<FileOutputStream> (temp.getFile().createOutputStream()))
                    if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (stream.get(), a.sampleRate, (unsigned int) a.buffer.getNumChannels(), 32, {}, 0)))
                    { stream.release(); written = w->writeFromAudioSampleBuffer (a.buffer, 0, a.buffer.getNumSamples()); }
                const auto bytes = (int64) a.buffer.getNumSamples() * a.buffer.getNumChannels() * 4;
                if (! written || temp.getFile().getSize() < bytes || ! temp.overwriteTargetFileWithTemporary()) return false;
            }
            auto* e = assets->createNewChildElement ("Asset");
            e->setAttribute ("name", a.name); e->setAttribute ("file", f.getFileName());
        }
        auto* clips = root.createNewChildElement ("Clips");
        for (auto& c : p.clips)
        {
            auto* e = clips->createNewChildElement ("Clip");
            e->setAttribute ("kind", (int) c.kind); e->setAttribute ("track", c.track); e->setAttribute ("start", c.start);
            e->setAttribute ("length", c.length); e->setAttribute ("pattern", c.pattern); e->setAttribute ("asset", c.asset);
            e->setAttribute ("offset", c.offsetSec); if (c.insert >= 0) e->setAttribute ("insert", c.insert);
            e->setAttribute ("gain", c.gain); e->setAttribute ("pitch", c.pitch); e->setAttribute ("reverse", c.reverse);
            e->setAttribute ("fin", c.fadeIn); e->setAttribute ("fout", c.fadeOut); e->setAttribute ("muted", c.muted);
            e->setAttribute ("name", c.name); e->setAttribute ("colour", (int) c.colour.getARGB());
            if (c.takeGroup > 0) { e->setAttribute ("tg", c.takeGroup); e->setAttribute ("tn", c.take); }
            if (c.kind == Clip::AutomationClip)
            {
                e->setAttribute ("tk", (int) c.target.kind); e->setAttribute ("ti", c.target.index); e->setAttribute ("ts", c.target.slot); e->setAttribute ("tp", c.target.param);
                for (auto& pt : c.points) { auto* pe = e->createNewChildElement ("P"); pe->setAttribute ("x", pt.pos); pe->setAttribute ("y", pt.value); pe->setAttribute ("t", pt.tension); }
            }
        }
        auto* tracks = root.createNewChildElement ("Tracks");
        for (auto& t : p.tracks)
        {
            auto* e = tracks->createNewChildElement ("T");
            e->setAttribute ("name", t.name); e->setAttribute ("colour", (int) t.colour.getARGB()); e->setAttribute ("mute", t.mute);
            e->setAttribute ("height", t.height); e->setAttribute ("insert", t.insert); e->setAttribute ("solo", t.solo);
        }
        auto* marks = root.createNewChildElement ("Markers");
        for (auto& m : p.markers) { auto* e = marks->createNewChildElement ("M"); e->setAttribute ("pos", m.pos); e->setAttribute ("name", m.name); }
        auto* info = root.createNewChildElement ("Info");
        info->setAttribute ("title", p.info.title); info->setAttribute ("author", p.info.author); info->setAttribute ("genre", p.info.genre);
        info->setAttribute ("description", p.info.description); info->setAttribute ("notes", p.info.notes); info->setAttribute ("artwork", p.info.artwork);
        if (p.workspaceXml.isNotEmpty()) if (auto w = parseXML (p.workspaceXml)) { w->setTagName ("Workspace"); root.addChildElement (w.release()); }
        auto* links = root.createNewChildElement ("MidiLinks");
        for (auto& l : p.midiLinks)
        {
            auto* e = links->createNewChildElement ("L");
            e->setAttribute ("cc", l.cc); e->setAttribute ("name", l.name); e->setAttribute ("tk", (int) l.target.kind);
            e->setAttribute ("ti", l.target.index); e->setAttribute ("ts", l.target.slot); e->setAttribute ("tp", l.target.param);
        }
        auto* labels = root.createNewChildElement ("KeyLabels");
        for (auto& [k, v] : p.keyLabels) { auto* e = labels->createNewChildElement ("K"); e->setAttribute ("p", k); e->setAttribute ("l", v); }
        auto* mix = root.createNewChildElement ("Mixer");
        for (auto& mt : p.mixer)
        {
            auto* e = mix->createNewChildElement ("Track");
            e->setAttribute ("name", mt->name); e->setAttribute ("volume", mt->volume); e->setAttribute ("pan", mt->pan);
            e->setAttribute ("mute", mt->mute); e->setAttribute ("solo", mt->solo);
            e->setAttribute ("width", mt->width); e->setAttribute ("route", mt->route); e->setAttribute ("colour", (int) mt->colour.getARGB());
            e->setAttribute ("invert", mt->invert);
            for (int k = 0; k < 3; ++k) if (mt->eqGain[(size_t) k] != 0) { e->setAttribute ("eqg" + String (k), mt->eqGain[(size_t) k]); e->setAttribute ("eqf" + String (k), mt->eqFreq[(size_t) k]); }
            String mixes; for (auto v : mt->slotMix) mixes << String (v, 3) << " ";
            e->setAttribute ("slotMix", mixes.trim());
            for (auto& sd : mt->sends) if (sd.level > 0) { auto* se = e->createNewChildElement ("Send"); se->setAttribute ("to", sd.target); se->setAttribute ("level", sd.level); se->setAttribute ("pre", sd.pre); }
            for (int s = 0; s < kSlotsPerTrack; ++s)
            {
                auto* pl = mt->slots[(size_t) s].get();
                if (pl == nullptr)
                {
                    // an effect that isn't installed / didn't start here: write back exactly what was loaded
                    if (mt->missingSlot[(size_t) s].isNotEmpty()) if (auto x = parseXML (mt->missingSlot[(size_t) s])) { x->setAttribute ("slot", s); e->addChildElement (x.release()); }
                    continue;
                }
                if (mt->keptSlot[(size_t) s].isNotEmpty())   // opened with defaults here; the original settings are kept too
                    if (auto x = parseXML (mt->keptSlot[(size_t) s])) { x->setTagName ("KeptPlugin"); x->setAttribute ("slot", s); e->addChildElement (x.release()); }
                auto* se = e->createNewChildElement ("Plugin");
                se->setAttribute ("slot", s); se->setAttribute ("bypass", mt->bypass[(size_t) s]);
                PluginDescription pd; pl->fillInPluginDescription (pd);
                se->addChildElement (pd.createXml().release());
                MemoryBlock mb; pl->getStateInformation (mb);
                se->setAttribute ("state", mb.toBase64Encoding());
            }
        }
        if (autosave) root.setAttribute ("originalFile", p.file.getFullPathName());
        const bool ok = root.writeTo (file);
        if (ok && autosave) return true;
        if (ok)
        {
            p.file = file; p.name = file.getFileNameWithoutExtension(); st.dirty = false;
            st.addRecent (file);
            // automatic local backup (keeps the last 20 per project)
            auto bdir = AppState::backupDir().getChildFile (File::createLegalFileName (p.name));
            bdir.createDirectory();
            file.copyFileTo (bdir.getChildFile (p.name + " " + Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".zsp"));
            auto olds = bdir.findChildFiles (File::findFiles, false, "*.zsp");
            olds.sort();
            for (int i = 0; i < olds.size() - 20; ++i) olds.getReference (i).deleteFile();
        }
        return ok;
    }

    static String fingerprint (const AudioBuffer<float>& b)
    {
        uint64 h = 1469598103934665603ull ^ (uint64) b.getNumSamples() ^ ((uint64) b.getNumChannels() << 40);
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            const float* d = b.getReadPointer (c);
            for (int i = 0; i < b.getNumSamples(); i += 3)
            {
                uint32 v; std::memcpy (&v, d + i, 4);
                h = (h ^ v) * 1099511628211ull;
            }
        }
        return String::toHexString ((int64) h).paddedLeft ('0', 16).substring (0, 8);
    }

    // a project saved as a starting point: no link back to the file it came from
    static bool saveTemplate (AppState& st, const File& f)
    {
        if (! save (st, f, true)) return false;
        auto x = XmlDocument::parse (f);
        if (x == nullptr) return false;
        x->removeAttribute ("originalFile");
        x->setAttribute ("name", f.getFileNameWithoutExtension());
        return x->writeTo (f);
    }

    // a sample saved on another computer (or moved): look next to the project, in its "Audio" folder,
    // and in this computer's Packs folder (the Zone Starter Kit is the same everywhere)
    static String resolveSample (const String& saved, const File& projectFile)
    {
        if (saved.isEmpty() || (File::isAbsolutePath (saved) && File (saved).existsAsFile())) return saved;
        const String norm = saved.replaceCharacter ('\\', '/');
        const String name = norm.fromLastOccurrenceOf ("/", false, false);
        const File audioDir = projectFile.getSiblingFile (projectFile.getFileNameWithoutExtension() + " Audio");
        for (auto& f : { audioDir.getChildFile (name), projectFile.getSiblingFile (name), projectFile.getParentDirectory().getChildFile ("Samples").getChildFile (name) })
            if (f.existsAsFile()) return f.getFullPathName();
        if (norm.containsIgnoreCase ("/Packs/"))
        {
            const File f = Packs::root().getChildFile (norm.fromLastOccurrenceOf ("/Packs/", false, true));
            if (f.existsAsFile()) return f.getFullPathName();
        }
        return saved;
    }

    // ------------------------------------------------------------ open
    // plugins are re-created asynchronously; onPlugin is called for each (track, slot, desc, state)
    using PluginLoader = std::function<void (int, int, const PluginDescription&, const MemoryBlock&, bool)>;

    static bool load (AppState& st, const File& file, PluginLoader loadPlugin)
    {
        auto xml = XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("ZoneStudiosProject")) return false;
        std::vector<std::shared_ptr<AudioAsset>> assets;
        auto audioDir = file.getSiblingFile (file.getFileNameWithoutExtension() + " Audio");
        AudioFormatManager fm; fm.registerBasicFormats();
        if (auto* a = xml->getChildByName ("Assets"))
            for (auto* e : a->getChildIterator())
            {
                auto asset = std::make_shared<AudioAsset>();
                asset->name = e->getStringAttribute ("name");
                asset->file = audioDir.getChildFile (e->getStringAttribute ("file"));
                if (auto r = std::unique_ptr<AudioFormatReader> (fm.createReaderFor (asset->file)))
                {
                    asset->buffer.setSize (2, (int) r->lengthInSamples);
                    r->read (&asset->buffer, 0, (int) r->lengthInSamples, 0, true, true);
                    asset->sampleRate = r->sampleRate;
                }
                assets.push_back (asset);
            }

        st.edit ([&] (Project& p)
        {
            p.resetMixerAndTracks();
            p.channels.clear(); p.patterns.clear(); p.clips.clear(); p.assets = assets; p.keyLabels.clear();
            p.swing = (float) xml->getDoubleAttribute ("swing");
            p.bpm = xml->getDoubleAttribute ("bpm", 140.0);
            p.key = xml->getIntAttribute ("key", 11); p.scale = xml->getIntAttribute ("scale", 1);
            p.name = file.getFileNameWithoutExtension(); p.file = file;
            if (xml->hasAttribute ("originalFile"))
            {
                p.file = File (xml->getStringAttribute ("originalFile"));
                p.name = p.file != File() ? p.file.getFileNameWithoutExtension() : String ("Recovered project");
            }
            if (auto* chans = xml->getChildByName ("Channels"))
                for (auto* e : chans->getChildIterator())
                {
                    Channel c;
                    c.name = e->getStringAttribute ("name"); c.type = (InstType) e->getIntAttribute ("type");
                    c.drum = (DrumKind) e->getIntAttribute ("drum"); c.synthPreset = e->getIntAttribute ("preset");
                    c.samplePath = resolveSample (e->getStringAttribute ("sample"), file);
                    c.layers = SampleLayer::read (*e);
                    for (auto& ly : c.layers) ly.path = resolveSample (ly.path, file);
                    c.volume = (float) e->getDoubleAttribute ("volume", 0.8); c.pan = (float) e->getDoubleAttribute ("pan");
                    c.mute = e->getBoolAttribute ("mute"); c.mixerTrack = e->getIntAttribute ("mixer", 1);
                    c.rootNote = e->getIntAttribute ("root", 60); c.colour = Colour::fromString (e->getStringAttribute ("colour", "ffd0142f"));
                    auto& s = c.synth;
                    s.wave = e->getIntAttribute ("wave"); s.attack = (float) e->getDoubleAttribute ("a", 0.005);
                    s.decay = (float) e->getDoubleAttribute ("d", 0.25); s.sustain = (float) e->getDoubleAttribute ("s", 0.7);
                    s.release = (float) e->getDoubleAttribute ("r", 0.25); s.cutoff = (float) e->getDoubleAttribute ("cut", 6000);
                    s.resonance = (float) e->getDoubleAttribute ("res", 0.2); s.detune = (float) e->getDoubleAttribute ("det", 0.2);
                    s.octave = e->getIntAttribute ("oct"); s.glide = (float) e->getDoubleAttribute ("glide", 0.06);
                    s.readExtra (*e);
                    c.sampler.readLegacy (*e);
                    c.solo = e->getBoolAttribute ("solo");
                    if (c.type == InstType::Plugin)
                    {
                        if (auto* ins = e->getChildByName ("Instrument")) c.missingPlugin = ins->toString (XmlElement::TextFormat().singleLine().withoutHeader());   // loaded right after
                        if (auto* kept = e->getChildByName ("KeptInstrument")) { XmlElement k (*kept); k.setTagName ("Instrument"); c.keptPlugin = k.toString (XmlElement::TextFormat().singleLine().withoutHeader()); }
                    }
                    p.channels.push_back (c);
                }
            if (auto* pats = xml->getChildByName ("Patterns"))
                for (auto* e : pats->getChildIterator())
                {
                    Pattern pt; pt.name = e->getStringAttribute ("name"); pt.lengthSteps = e->getIntAttribute ("length", 16);
                    if (e->hasAttribute ("colour")) pt.colour = Colour::fromString (e->getStringAttribute ("colour"));
                    pt.lanes = CCLane::decode (e->getStringAttribute ("lanes"));
                    for (auto* ne : e->getChildWithTagNameIterator ("N"))
                    {
                        Note n; n.pitch = ne->getIntAttribute ("p"); n.start = ne->getDoubleAttribute ("s"); n.length = ne->getDoubleAttribute ("l", 1);
                        n.velocity = (float) ne->getDoubleAttribute ("v", 0.8); n.slide = ne->getBoolAttribute ("sl"); n.slideFull = ne->getBoolAttribute ("sf"); n.label = ne->getStringAttribute ("lb");
                        n.pan = (float) ne->getDoubleAttribute ("pn"); n.probability = (float) ne->getDoubleAttribute ("pr", 1.0);
                        n.fine = (float) ne->getDoubleAttribute ("fn"); n.modX = (float) ne->getDoubleAttribute ("mx", 0.5); n.modY = (float) ne->getDoubleAttribute ("my");
                        pt.forChannel (ne->getIntAttribute ("c")).push_back (n);
                    }
                    p.patterns.push_back (pt);
                }
            if (p.patterns.empty()) p.patterns.push_back ({});
            if (auto* clips = xml->getChildByName ("Clips"))
                for (auto* e : clips->getChildIterator())
                {
                    Clip c; c.kind = (Clip::Kind) e->getIntAttribute ("kind"); c.track = e->getIntAttribute ("track");
                    c.start = e->getDoubleAttribute ("start"); c.length = e->getDoubleAttribute ("length", 16);
                    c.pattern = e->getIntAttribute ("pattern"); c.asset = e->getIntAttribute ("asset", -1);
                    c.offsetSec = e->getDoubleAttribute ("offset"); c.insert = e->getIntAttribute ("insert", -1);
                    c.gain = (float) e->getDoubleAttribute ("gain", 1.0); c.pitch = (float) e->getDoubleAttribute ("pitch"); c.reverse = e->getBoolAttribute ("reverse");
                    c.fadeIn = e->getDoubleAttribute ("fin"); c.fadeOut = e->getDoubleAttribute ("fout"); c.muted = e->getBoolAttribute ("muted");
                    c.name = e->getStringAttribute ("name"); c.colour = Colour ((uint32) e->getIntAttribute ("colour"));
                    c.takeGroup = e->getIntAttribute ("tg"); c.take = e->getIntAttribute ("tn");
                    c.target.kind = (AutoTarget::Kind) e->getIntAttribute ("tk"); c.target.index = e->getIntAttribute ("ti");
                    c.target.slot = e->getIntAttribute ("ts"); c.target.param = e->getIntAttribute ("tp");
                    for (auto* pe : e->getChildWithTagNameIterator ("P")) c.points.push_back ({ pe->getDoubleAttribute ("x"), (float) pe->getDoubleAttribute ("y"), (float) pe->getDoubleAttribute ("t") });
                    p.clips.push_back (c);
                }
            if (auto* tr = xml->getChildByName ("Tracks"))
            {
                int i = 0;
                for (auto* e : tr->getChildIterator())
                {
                    if (i >= kNumPlaylistTracks) break;
                    auto& t = p.tracks[(size_t) i++];
                    t.name = e->getStringAttribute ("name"); t.colour = Colour ((uint32) e->getIntAttribute ("colour"));
                    t.mute = e->getBoolAttribute ("mute"); t.height = (float) e->getDoubleAttribute ("height", 1.0);
                    if (e->hasAttribute ("insert")) t.insert = e->getIntAttribute ("insert");
                    t.solo = e->getBoolAttribute ("solo");
                }
            }
            p.markers.clear();
            if (auto* mk = xml->getChildByName ("Markers")) for (auto* e : mk->getChildIterator()) p.markers.push_back ({ e->getDoubleAttribute ("pos"), e->getStringAttribute ("name") });
            p.info = {};
            if (auto* in = xml->getChildByName ("Info"))
                p.info = { in->getStringAttribute ("title"), in->getStringAttribute ("author"), in->getStringAttribute ("genre"),
                           in->getStringAttribute ("description"), in->getStringAttribute ("notes"), in->getStringAttribute ("artwork") };
            p.workspaceXml = {};
            if (auto* ws = xml->getChildByName ("Workspace")) p.workspaceXml = ws->toString (XmlElement::TextFormat().singleLine().withoutHeader());
            p.midiLinks.clear();
            if (auto* ml = xml->getChildByName ("MidiLinks"))
                for (auto* e : ml->getChildIterator())
                {
                    Project::MidiLink l; l.cc = e->getIntAttribute ("cc"); l.name = e->getStringAttribute ("name");
                    l.target.kind = (AutoTarget::Kind) e->getIntAttribute ("tk"); l.target.index = e->getIntAttribute ("ti");
                    l.target.slot = e->getIntAttribute ("ts"); l.target.param = e->getIntAttribute ("tp");
                    p.midiLinks.push_back (l);
                }
            if (auto* kl = xml->getChildByName ("KeyLabels"))
                for (auto* e : kl->getChildIterator()) p.keyLabels[e->getIntAttribute ("p")] = e->getStringAttribute ("l");
            if (auto* mix = xml->getChildByName ("Mixer"))
            {
                int t = 0;
                for (auto* e : mix->getChildIterator())
                {
                    if (t >= kNumMixerTracks) break;
                    auto& mt = *p.mixer[(size_t) t];
                    mt.name = e->getStringAttribute ("name"); mt.volume = (float) e->getDoubleAttribute ("volume", 0.8);
                    mt.pan = (float) e->getDoubleAttribute ("pan"); mt.mute = e->getBoolAttribute ("mute"); mt.solo = e->getBoolAttribute ("solo");
                    mt.width = (float) e->getDoubleAttribute ("width", 1.0); mt.route = e->getIntAttribute ("route", t == 0 ? -1 : 0);
                    mt.colour = Colour ((uint32) e->getIntAttribute ("colour"));
                    int k = 0;
                    for (auto* se : e->getChildWithTagNameIterator ("Send")) if (k < kMaxSends) mt.sends[(size_t) k++] = { se->getIntAttribute ("to"), (float) se->getDoubleAttribute ("level"), se->getBoolAttribute ("pre") };
                    mt.invert = e->getBoolAttribute ("invert");
                    for (int q = 0; q < 3; ++q) { mt.eqGain[(size_t) q] = (float) e->getDoubleAttribute ("eqg" + String (q)); mt.eqFreq[(size_t) q] = (float) e->getDoubleAttribute ("eqf" + String (q), mt.eqFreq[(size_t) q]); }
                    auto mixes = StringArray::fromTokens (e->getStringAttribute ("slotMix"), " ", "");
                    for (int q = 0; q < kSlotsPerTrack; ++q) mt.slotMix[(size_t) q] = q < mixes.size() ? mixes[q].getFloatValue() : 1.0f;
                    ++t;
                }
            }
        }, true);

        st.engine.currentPattern = 0;
        st.selectedChannel = 0;
        // report sounds that couldn't be found (moved / deleted / on another computer)
        StringArray missing;
        for (auto& c : st.project.channels) if (c.type == InstType::Sampler && c.samplePath.isNotEmpty() && ! File (c.samplePath).existsAsFile()) missing.add (c.name + "  (" + c.samplePath + ")");
        for (auto& a2 : st.project.assets) if (a2->buffer.getNumSamples() == 0) missing.add (a2->name + "  (audio clip)");
        if (! missing.isEmpty())
            messageBox (MessageBoxIconType::WarningIcon, "Missing sounds",
                "These sounds couldn't be found - they may have been moved or deleted. Right-click the channel > Replace with to pick them again:\n\n"
                + [&] { StringArray b; for (int i = 0; i < jmin (20, missing.size()); ++i) b.add (missing[i]); if (missing.size() > 20) b.add ("... and " + String (missing.size() - 20) + " more"); return b.joinIntoString ("\n"); }());
        // plugins
        if (auto* mix = xml->getChildByName ("Mixer"))
        {
            int t = 0;
            for (auto* e : mix->getChildIterator())
            {
                for (auto* pe : e->getChildWithTagNameIterator ("Plugin"))
                {
                    PluginDescription d;
                    if (auto* de = pe->getFirstChildElement()) d.loadFromXml (*de);
                    MemoryBlock mb; mb.fromBase64Encoding (pe->getStringAttribute ("state"));
                    const int slot = pe->getIntAttribute ("slot");
                    if (loadPlugin) loadPlugin (t, slot, d, mb, pe->getBoolAttribute ("bypass"));
                    // otherwise it's queued: AppState::loadChannelPlugins() starts effects one at a time and keeps the
                    // saved element until the plugin is running, so a missing effect is never dropped from the project
                    else if (isPositiveAndBelow (slot, kSlotsPerTrack) && t < (int) st.project.mixer.size())
                        st.project.mixer[(size_t) t]->missingSlot[(size_t) slot] = pe->toString (XmlElement::TextFormat().singleLine().withoutHeader());
                }
                for (auto* ke : e->getChildWithTagNameIterator ("KeptPlugin"))
                {
                    const int slot = ke->getIntAttribute ("slot");
                    if (isPositiveAndBelow (slot, kSlotsPerTrack) && t < (int) st.project.mixer.size())
                    { XmlElement k (*ke); k.setTagName ("Plugin"); st.project.mixer[(size_t) t]->keptSlot[(size_t) slot] = k.toString (XmlElement::TextFormat().singleLine().withoutHeader()); }
                }
                ++t;
            }
        }
        st.dirty = false;
        st.clearHistory();
        st.addRecent (file);
        st.sendChangeMessage();
        return true;
    }

    // ------------------------------------------------------------ templates (original starter beats)
    static void applyTemplate (AppState& st, const String& name)
    {
        auto drum = [] (DrumKind k) { return AppState::makeDrum (k); };
        st.edit ([&] (Project& p)
        {
            p.resetMixerAndTracks();
            p.channels.clear(); p.patterns.clear(); p.clips.clear(); p.assets.clear(); p.keyLabels.clear(); p.swing = 0;
            p.markers.clear(); p.midiLinks.clear(); p.info = {};
            p.name = "Untitled"; p.file = File();
            p.tracks[0].name = "Beat"; p.tracks[1].name = "Vocals"; p.tracks[1].colour = col::ember;
            Pattern pt; pt.name = "Pattern 1";
            if (name == "Empty") { p.patterns.push_back (pt); return; }

            auto add = [&] (Channel c, int mixer)
            {
                c.mixerTrack = mixer; c.colour = col::channelColour ((int) p.channels.size());
                p.mixer[(size_t) mixer]->name = c.name;
                p.channels.push_back (c);
                return (int) p.channels.size() - 1;
            };
            auto steps = [&] (int ch, std::initializer_list<int> s, int pitch, double len = 1.0, float vel = 0.85f)
            {
                for (int x : s) pt.forChannel (ch).push_back (mkNote (pitch, (double) x, len, vel));
            };
            // vocals live on mixer insert 2 (playlist "Vocals" track = mixer 2)
            p.mixer[2]->name = "Vocals";
            const int kick = add (drum (DrumKind::Kick), 3), snare = add (drum (DrumKind::Clap), 4);
            const int hat = add (drum (DrumKind::HiHat), 5), bass = add (drum (DrumKind::Bass808), 6);
            int lead = -1;

            if (name == "Trap" || name == "Underground")
            {
                p.bpm = name == "Trap" ? 140 : 150; p.key = name == "Trap" ? 9 : 4; p.scale = 2;   // A minor / E minor
                pt.lengthSteps = 32;
                steps (kick, { 0, 10, 16, 22, 26 }, 60);
                steps (snare, { 8, 24 }, 60);
                for (int s = 0; s < 32; s += 2) steps (hat, { s }, 60, 1.0, s % 4 ? 0.55f : 0.8f);
                steps (hat, { 13, 15, 29, 30, 31 }, 60, 0.5, 0.5f);
                const int root = name == "Trap" ? 33 : 28;
                steps (bass, { 0, 10, 16 }, root, 6.0); steps (bass, { 22 }, root + 3, 4.0); steps (bass, { 26 }, root - 2, 6.0);
                lead = add (AppState::makeSynth (name == "Trap" ? 0 : 7), 7);
                const int r = name == "Trap" ? 69 : 64;
                for (auto [s, d] : std::vector<std::pair<int,int>> { { 0, 0 }, { 3, 3 }, { 6, 7 }, { 8, 5 }, { 16, 0 }, { 19, 3 }, { 22, 10 }, { 24, 7 } })
                    pt.forChannel (lead).push_back (mkNote (r + d, (double) s, 2.0, 0.75f));
                if (name == "Underground") { p.channels[(size_t) lead].synth.cutoff = 1400; p.channels[(size_t) bass].volume = 0.9f; }
            }
            else if (name == "Drill")
            {
                p.bpm = 142; p.key = 1; p.scale = 2;    // C# minor
                pt.lengthSteps = 32;
                steps (kick, { 0, 22 }, 60);
                steps (snare, { 12, 28 }, 60);
                steps (hat, { 0, 3, 6, 8, 11, 14, 16, 19, 22, 24, 27, 30 }, 60, 1.0, 0.65f);
                steps (bass, { 0 }, 37, 5.0); steps (bass, { 6 }, 40, 3.0); steps (bass, { 10 }, 37, 6.0); steps (bass, { 22 }, 35, 8.0);
                lead = add (AppState::makeSynth (2), 7);
                for (auto [s, d] : std::vector<std::pair<int,int>> { { 0, 0 }, { 4, 3 }, { 8, 7 }, { 12, 8 }, { 16, 7 }, { 20, 3 }, { 24, 2 }, { 28, 0 } })
                    pt.forChannel (lead).push_back (mkNote (61 + d, (double) s, 3.0, 0.7f));
            }
            else    // Pop / R&B
            {
                const bool rnb = name == "R&B";
                p.bpm = rnb ? 90 : 105; p.key = rnb ? 3 : 0; p.scale = 1;   // D# major / C major
                pt.lengthSteps = 16;
                steps (kick, { 0, 7, 10 }, 60);
                steps (snare, { 4, 12 }, 60);
                for (int s = 0; s < 16; s += 2) steps (hat, { s }, 60, 1.0, 0.6f);
                const int root = rnb ? 39 : 36;
                steps (bass, { 0 }, root, 6.0); steps (bass, { 8 }, root + 5, 6.0);
                lead = add (AppState::makeSynth (rnb ? 6 : 11), 7);
                for (int ch : { 0, 8 })
                    for (int d : { 0, 4, 7 }) pt.forChannel (lead).push_back (mkNote ((rnb ? 63 : 60) + d + (ch ? 5 : 0), (double) ch, 8.0, 0.6f));
            }
            p.patterns.push_back (pt);
            Pattern second; second.name = "Pattern 2"; second.lengthSteps = pt.lengthSteps;
            p.patterns.push_back (second);
            // a starter arrangement: 4 loops of the beat on the Beat track
            for (int i = 0; i < 4; ++i)
            {
                Clip c; c.kind = Clip::PatternClip; c.track = 0; c.pattern = 0; c.length = pt.lengthSteps; c.start = i * pt.lengthSteps;
                p.clips.push_back (c);
            }
        }, true);
        st.engine.currentPattern = 0;
        st.selectedChannel = 0;
        st.selectedMixer = 1;
        st.dirty = false;
        st.clearHistory();
        st.sendChangeMessage();
    }
};

} // namespace zs
