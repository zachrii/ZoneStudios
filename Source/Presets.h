// Zone Studios - your own presets:
//   Channel presets (.zch)      a whole channel: instrument, sound settings, sample (copied next to the preset)
//   Mixer chain presets (.zmx)  every effect on a mixer track with their settings (+ the track's level, pan, width)
//   Plugin presets (.zpp)       one effect/plugin's settings, kept per plugin - works for any AU / VST3 too
//   Project templates (.zsp)    any project saved as a starting point (start screen + Browser)
// Everything lives in Music/Zone Studios/Presets so it's easy to back up or share.
#pragma once
#include "AppState.h"

namespace zs
{

struct Presets
{
    static File root()           { return AppState::homeDir ("Presets"); }
    static File channelsDir()    { auto d = root().getChildFile ("Channels"); d.createDirectory(); return d; }
    static File mixerDir()       { auto d = root().getChildFile ("Mixer chains"); d.createDirectory(); return d; }
    static File pluginsDir()     { auto d = root().getChildFile ("Plugins"); d.createDirectory(); return d; }
    static File templatesDir()   { return AppState::homeDir ("Templates"); }
    static File pluginDir (const String& pluginName) { auto d = pluginsDir().getChildFile (File::createLegalFileName (pluginName)); d.createDirectory(); return d; }

    static Array<File> list (const File& dir, const String& pattern)
    {
        auto fs = dir.findChildFiles (File::findFiles, false, pattern);
        fs.sort();
        return fs;
    }
    static File uniqueFile (const File& dir, const String& name, const String& ext)
    {
        auto base = File::createLegalFileName (name.trim().isEmpty() ? String ("My preset") : name.trim());
        return dir.getChildFile (base + ext);
    }

    // ============================================================ channel
    static std::unique_ptr<XmlElement> channelToXml (const Channel& c)
    {
        auto e = std::make_unique<XmlElement> ("ZoneChannelPreset");
        e->setAttribute ("version", 1);
        e->setAttribute ("name", c.name); e->setAttribute ("type", (int) c.type); e->setAttribute ("drum", (int) c.drum);
        e->setAttribute ("preset", c.synthPreset); e->setAttribute ("sample", c.samplePath);
        SampleLayer::write (c.layers, *e);
        e->setAttribute ("volume", c.volume); e->setAttribute ("pan", c.pan);
        e->setAttribute ("root", c.rootNote); e->setAttribute ("colour", c.colour.toString());
        auto& s = c.synth;
        e->setAttribute ("wave", s.wave); e->setAttribute ("a", s.attack); e->setAttribute ("d", s.decay); e->setAttribute ("s", s.sustain);
        e->setAttribute ("r", s.release); e->setAttribute ("cut", s.cutoff); e->setAttribute ("res", s.resonance);
        e->setAttribute ("det", s.detune); e->setAttribute ("oct", s.octave); e->setAttribute ("glide", s.glide);
        s.writeExtra (*e);
        c.sampler.writeLegacy (*e);
        if (c.type == InstType::Plugin)
            if (auto x = parseXML (c.plugin != nullptr ? AppState::instrumentXml (*c.plugin) : c.missingPlugin)) e->addChildElement (x.release());
        return e;
    }
    // keeps the channel's mixer routing, mute and solo; everything about the sound comes from the preset
    static bool applyChannelXml (Channel& c, const XmlElement& e, const File& presetFile)
    {
        if (! e.hasTagName ("ZoneChannelPreset")) return false;
        c.name = e.getStringAttribute ("name", c.name); c.type = (InstType) jlimit (0, 2, e.getIntAttribute ("type"));
        c.drum = (DrumKind) jlimit (0, (int) DrumKind::NumKinds - 1, e.getIntAttribute ("drum")); c.synthPreset = e.getIntAttribute ("preset");
        c.samplePath = e.getStringAttribute ("sample");
        // a sample copied next to the preset wins (the preset still works after you move or share the folder)
        auto local = presetFile.getSiblingFile (presetFile.getFileNameWithoutExtension() + " - " + File (c.samplePath).getFileName());
        if (c.samplePath.isNotEmpty() && local.existsAsFile()) c.samplePath = local.getFullPathName();
        c.layers = SampleLayer::read (e);
        for (auto& l : c.layers)
        {
            auto ll = presetFile.getSiblingFile (presetFile.getFileNameWithoutExtension() + " - " + File (l.path).getFileName());
            if (ll.existsAsFile()) l.path = ll.getFullPathName();
        }
        c.volume = (float) e.getDoubleAttribute ("volume", 0.8); c.pan = (float) e.getDoubleAttribute ("pan");
        c.rootNote = e.getIntAttribute ("root", 60); c.colour = Colour::fromString (e.getStringAttribute ("colour", "ffd0142f"));
        auto& s = c.synth;
        s.wave = e.getIntAttribute ("wave"); s.attack = (float) e.getDoubleAttribute ("a", 0.005); s.decay = (float) e.getDoubleAttribute ("d", 0.25);
        s.sustain = (float) e.getDoubleAttribute ("s", 0.7); s.release = (float) e.getDoubleAttribute ("r", 0.25); s.cutoff = (float) e.getDoubleAttribute ("cut", 6000);
        s.resonance = (float) e.getDoubleAttribute ("res", 0.2); s.detune = (float) e.getDoubleAttribute ("det", 0.2);
        s.octave = e.getIntAttribute ("oct"); s.glide = (float) e.getDoubleAttribute ("glide", 0.06);
        s.readExtra (e);
        c.sampler.readLegacy (e);
        c.plugin = nullptr; c.missingPlugin = {};
        if (c.type == InstType::Plugin)
            if (auto* ins = e.getChildByName ("Instrument")) c.missingPlugin = ins->toString (XmlElement::TextFormat().singleLine().withoutHeader());   // caller runs loadChannelPlugins()
        return true;
    }
    static File saveChannel (const Channel& c, const String& name)
    {
        auto f = uniqueFile (channelsDir(), name, ".zch");
        auto x = channelToXml (c);
        if (c.type == InstType::Sampler && File (c.samplePath).existsAsFile())
        {
            auto copy = f.getSiblingFile (f.getFileNameWithoutExtension() + " - " + File (c.samplePath).getFileName());
            if (copy != File (c.samplePath)) File (c.samplePath).copyFileTo (copy);
            for (auto& l : c.layers)
            {
                auto lc = f.getSiblingFile (f.getFileNameWithoutExtension() + " - " + File (l.path).getFileName());
                if (File (l.path).existsAsFile() && lc != File (l.path)) File (l.path).copyFileTo (lc);
            }
        }
        return x->writeTo (f) ? f : File();
    }
    static bool loadChannel (const File& f, Channel& into)
    {
        auto x = XmlDocument::parse (f);
        return x != nullptr && applyChannelXml (into, *x, f);
    }

    // ============================================================ plugin (any slot)
    static std::unique_ptr<XmlElement> pluginToXml (AudioPluginInstance& pl, bool bypass, float mix, int slot)
    {
        auto e = std::make_unique<XmlElement> ("Slot");
        e->setAttribute ("slot", slot); e->setAttribute ("bypass", bypass); e->setAttribute ("mix", mix);
        PluginDescription pd; pl.fillInPluginDescription (pd);
        e->addChildElement (pd.createXml().release());
        MemoryBlock mb; pl.getStateInformation (mb);
        e->setAttribute ("state", mb.toBase64Encoding());
        return e;
    }
    static File savePlugin (AudioPluginInstance& pl, const String& name)
    {
        XmlElement root ("ZonePluginPreset");
        root.setAttribute ("version", 1); root.setAttribute ("plugin", pl.getName());
        root.addChildElement (pluginToXml (pl, false, 1.0f, 0).release());
        auto f = uniqueFile (pluginDir (pl.getName()), name, ".zpp");
        return root.writeTo (f) ? f : File();
    }
    // loads settings into the same plugin; false if the preset is for a different plugin
    static bool loadPlugin (const File& f, AudioPluginInstance& pl, String& error)
    {
        auto x = XmlDocument::parse (f);
        auto* slot = x != nullptr ? x->getChildByName ("Slot") : nullptr;
        if (slot == nullptr) { error = "That file isn't a Zone Studios plugin preset."; return false; }
        PluginDescription want, have;
        if (auto* pd = slot->getChildByName ("PLUGIN")) want.loadFromXml (*pd);
        pl.fillInPluginDescription (have);
        if (want.name.isNotEmpty() && want.name != have.name) { error = "That preset is for " + want.name + ", not " + have.name + "."; return false; }
        MemoryBlock mb; mb.fromBase64Encoding (slot->getStringAttribute ("state"));
        pl.setStateInformation (mb.getData(), (int) mb.getSize());
        return true;
    }
    static Array<File> pluginPresets (const String& pluginName) { return list (pluginDir (pluginName), "*.zpp;*.fst"); }

    // ============================================================ mixer chain
    static File saveMixerChain (const MixerTrack& mt, const String& name)
    {
        XmlElement root ("ZoneMixerChain");
        root.setAttribute ("version", 1);
        root.setAttribute ("volume", mt.volume); root.setAttribute ("pan", mt.pan); root.setAttribute ("width", mt.width);
        for (int s = 0; s < kSlotsPerTrack; ++s)
            if (auto* pl = mt.slots[(size_t) s].get())
                root.addChildElement (pluginToXml (*pl, mt.bypass[(size_t) s], mt.slotMix[(size_t) s], s).release());
        auto f = uniqueFile (mixerDir(), name, ".zmx");
        return root.writeTo (f) ? f : File();
    }
    struct ChainSlot { int slot; PluginDescription desc; MemoryBlock state; bool bypass; float mix; };
    struct Chain { float volume = 0.8f, pan = 0, width = 1; std::vector<ChainSlot> slots; };
    static bool readMixerChain (const File& f, Chain& out)
    {
        auto x = XmlDocument::parse (f);
        if (x == nullptr || ! x->hasTagName ("ZoneMixerChain")) return false;
        out.volume = (float) x->getDoubleAttribute ("volume", 0.8); out.pan = (float) x->getDoubleAttribute ("pan"); out.width = (float) x->getDoubleAttribute ("width", 1.0);
        for (auto* se : x->getChildWithTagNameIterator ("Slot"))
        {
            ChainSlot cs; cs.slot = se->getIntAttribute ("slot");
            if (! isPositiveAndBelow (cs.slot, kSlotsPerTrack)) continue;
            if (auto* pd = se->getChildByName ("PLUGIN")) cs.desc.loadFromXml (*pd);
            cs.state.fromBase64Encoding (se->getStringAttribute ("state"));
            cs.bypass = se->getBoolAttribute ("bypass"); cs.mix = (float) se->getDoubleAttribute ("mix", 1.0);
            out.slots.push_back (std::move (cs));
        }
        return true;
    }
    // find a plugin from a saved description on this Mac (exact, then same name + maker in another format)
    static bool findPlugin (AppState& st, const PluginDescription& want, PluginDescription& found) { return st.findPlugin (want, found); }
    // replaces the effects on mixer track t with the chain (async for AU / VST3); reports anything missing
    static void applyMixerChain (AppState& st, int t, const Chain& chain, bool levels)
    {
        if (! isPositiveAndBelow (t, kNumMixerTracks)) return;
        for (int s = 0; s < kSlotsPerTrack; ++s) if (st.project.mixer[(size_t) t]->slots[(size_t) s] != nullptr) st.putPlugin (t, s, nullptr);
        st.edit ([&] (Project& p)
        {
            auto& mt = *p.mixer[(size_t) t];
            if (levels) { mt.volume = chain.volume; mt.pan = chain.pan; mt.width = chain.width; }
            for (auto& m : mt.slotMix) m = 1.0f;
            for (auto& cs : chain.slots) mt.slotMix[(size_t) cs.slot] = cs.mix;
        });
        StringArray missing;
        for (auto& cs : chain.slots)
        {
            PluginDescription d;
            if (! findPlugin (st, cs.desc, d)) { missing.add (cs.desc.name); continue; }
            auto state = cs.state; const int slot = cs.slot; const bool byp = cs.bypass;
            st.createPlugin (d, [&st, t, slot, state, byp] (std::unique_ptr<AudioPluginInstance> inst, const String&)
            {
                if (inst == nullptr) return;
                if (state.getSize() > 0) inst->setStateInformation (state.getData(), (int) state.getSize());
                st.putPlugin (t, slot, std::move (inst));
                const ScopedLock sl (st.project.lock);
                st.project.mixer[(size_t) t]->bypass[(size_t) slot] = byp;
            });
        }
        if (! missing.isEmpty() && st.notify) st.notify ("Not installed on this Mac: " + missing.joinIntoString (", ") + " - the rest of the chain was loaded.");
    }

    // ============================================================ UI helpers
    static void askName (const String& title, const String& message, const String& initial, std::function<void (const String&)> done)
    {
        auto* aw = new AlertWindow (title, message, MessageBoxIconType::NoIcon);
        aw->addTextEditor ("n", initial);
        aw->addButton ("Save", 1, KeyPress (KeyPress::returnKey)); aw->addButton ("Cancel", 0);
        aw->enterModalState (true, ModalCallbackFunction::create ([aw, done] (int r)
        {
            const auto n = aw->getTextEditorContents ("n").trim();
            if (r == 1 && n.isNotEmpty()) done (n);
        }), true);
    }
    // ask before replacing an existing preset file
    static void saveWithOverwriteCheck (const File& target, std::function<void()> save)
    {
        if (! target.existsAsFile()) { save(); return; }
        AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Replace preset?", "\"" + target.getFileNameWithoutExtension() + "\" already exists. Replace it?",
                                      "Replace", "Cancel", nullptr, ModalCallbackFunction::create ([save] (int r) { if (r == 1) save(); }));
    }

    // ============================================================ templates
    static Array<File> templates() { return list (templatesDir(), "*.zsp"); }
};

} // namespace zs
