#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#include "AppState.h"
#include "Browser.h"
#undef private
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
static String dump (TreeViewItem* it, int depth = 0)
{
    String s; if (it == nullptr) return s;
    for (int i = 0; i < it->getNumSubItems(); ++i)
    {
        auto* c = it->getSubItem (i);
        String t = c->getUniqueName();
        if (auto* f = dynamic_cast<Browser::FileItem*> (c)) t = f->file.getFileName() + " [" + f->info + "]";
        if (auto* k = dynamic_cast<Browser::KitItem*> (c)) t = k->text;
        s << String::repeatedString ("  ", depth) << t << "\n";
        if (c->isOpen()) s << dump (c, depth + 1);
    }
    return s;
}
int main()
{
    auto home = File ("/tmp/zs_home"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto src = home.getChildFile ("Downloads/Trap Kit 2026");
    auto wr = [] (const File& f, double secs) { f.getParentDirectory().createDirectory(); AudioBuffer<float> b (1, (int) (44100 * secs)); b.clear(); b.setSample (0, 5, 0.5f);
        WavAudioFormat w; std::unique_ptr<AudioFormatWriter> x (w.createWriterFor (new FileOutputStream (f), 44100, 1, 16, {}, 0)); x->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); };
    for (auto n : { "Kicks/Kick Punchy.wav", "Kicks/Kick Dusty.wav", "808s/808 Mafia C#.wav", "Hats/Hat 1.wav", "Open Hats/OH Wide.wav", "Melodies/Night 140bpm Ebm.wav" })
        { src.getChildFile ("Kicks").createDirectory(); src.getChildFile (n).getParentDirectory().createDirectory(); wr (src.getChildFile (n), String (n).contains ("Melod") ? 4.0 : 0.3); }
    auto zf = home.getChildFile ("Downloads/Trap Kit 2026.zip");
    { ZipFile::Builder zb; for (auto& f : src.findChildFiles (File::findFiles, true)) zb.addFile (f, 5, "Trap Kit 2026/" + f.getRelativePathFrom (src)); FileOutputStream o (zf); zb.writeToStream (o, nullptr); }
    src.deleteRecursively();
    // a second kit linked in place
    auto linked = home.getChildFile ("Splice-free/Lofi Drums");
    wr (linked.getChildFile ("snare_lofi.wav"), 0.2); wr (linked.getChildFile ("clap tape.wav"), 0.2);

    auto* st = new AppState();
    StringArray toasts; st->notify = [&] (const String& s) { toasts.add (s); };
    {
        Browser b (*st);
        b.setBounds (0, 0, 280, 800);
        auto waitIndex = [&] { for (int i = 0; i < 300 && ! b.indexReady; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20); MessageManager::getInstance()->runDispatchLoopUntil (50); };
        waitIndex();
        b.importKit (zf);
        waitIndex();
        check (Packs::root().getChildFile ("Trap Kit 2026/808s/808 Mafia C#.wav").existsAsFile(), "zip unpacked into Packs/Trap Kit 2026");
        b.filesDropped ({ linked.getFullPathName() }, 0, 0);
        waitIndex();
        check (st->kitFolders.contains (linked.getFullPathName()), "dropped folder linked as a kit");
        check (toasts.joinIntoString ("|").contains ("Imported \"Trap Kit 2026\": 6 sounds"), "import toast: " + toasts.joinIntoString (" | "));
        b.rebuild();
        auto* root = b.tree.getRootItem();
        Browser::KitItem* trap = nullptr; Browser::KitItem* lofi = nullptr;
        for (int i = 0; i < root->getNumSubItems(); ++i) if (root->getSubItem (i)->getUniqueName() == "Drum kits")
            for (int j = 0; j < root->getSubItem (i)->getNumSubItems(); ++j)
                if (auto* k = dynamic_cast<Browser::KitItem*> (root->getSubItem (i)->getSubItem (j))) { if (k->kitName == "Trap Kit 2026") trap = k; if (k->kitName == "Lofi Drums") lofi = k; }
        check (trap != nullptr && trap->sounds.size() == 6, "Drum kits section lists Trap Kit 2026 (6)");
        check (lofi != nullptr && lofi->sounds.size() == 2, "and the linked Lofi Drums kit (2)");
        if (trap) { trap->getParentItem()->setOpen (true); trap->setOpen (true); for (int i = 0; i < trap->getNumSubItems(); ++i) trap->getSubItem (i)->setOpen (true); }
        auto d = dump (root);
        check (d.contains ("808 Mafia C#.wav [808  C#]") && d.contains ("Night 140bpm Ebm.wav [Melody  Ebm  140]") && d.contains ("OH Wide.wav [Open hat]"), "kit opens into categories with tags/key/bpm");
        // filter
        b.filterBox.setSelectedId ((int) SoundTag::Kick + 1, sendNotificationSync);
        d = dump (b.tree.getRootItem());
        check (d.contains ("Kick Punchy") && d.contains ("Kick Dusty") && ! d.contains ("Hat 1"), "Kicks filter");
        b.filterBox.setSelectedId (1, sendNotificationSync);
        b.search.setText ("key:ebm", false); b.rebuild();
        d = dump (b.tree.getRootItem());
        check (d.contains ("1 sounds") && d.contains ("Night 140bpm"), "key: search");
        b.search.setText ("lofi snare", false); b.rebuild();
        d = dump (b.tree.getRootItem());
        check (d.contains ("snare_lofi.wav"), "folder words searchable");
        b.search.setText ("", false); b.rebuild();
        // recent sounds
        st->useSound (Packs::root().getChildFile ("Trap Kit 2026/Kicks/Kick Dusty.wav"));
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        b.changeListenerCallback (st);
        d = dump (b.tree.getRootItem());
        check (d.contains ("Recent sounds"), "recent section");
        bool found = false; auto* r2 = b.tree.getRootItem();
        for (int i = 0; i < r2->getNumSubItems(); ++i) if (r2->getSubItem (i)->getUniqueName() == "Recent sounds") { r2->getSubItem (i)->setOpen (true); found = dump (r2).contains ("Kick Dusty.wav [Kick]"); }
        check (found, "used sound appears in Recent sounds with its tag");
        // removing a linked kit
        b.removeKit ("Lofi Drums"); waitIndex();
        check (! st->kitFolders.contains (linked.getFullPathName()) && linked.getChildFile ("clap tape.wav").existsAsFile(), "remove linked kit keeps the files");
        auto img = b.createComponentSnapshot (b.getLocalBounds()); 
        b.tree.getRootItem()->getSubItem (0)->setOpen (true);
        for (int i = 0; i < b.tree.getRootItem()->getNumSubItems(); ++i) if (b.tree.getRootItem()->getSubItem (i)->getUniqueName() == "Drum kits") b.tree.getRootItem()->getSubItem (i)->setOpen (true);
        if (auto* k = dynamic_cast<Browser::KitItem*> (b.tree.getRootItem()->getSubItem (0)->getSubItem (1))) { k->setOpen (true); for (int i = 0; i < k->getNumSubItems(); ++i) k->getSubItem (i)->setOpen (true); }
        img = b.createComponentSnapshot (b.getLocalBounds());
        File f ("/tmp/browser.png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o);
    }
    delete st;
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
