#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#include "ProjectIO.h"
using namespace zs;
int main()
{
    setenv ("HOME", "/tmp/zs_home_other", 1);
    ScopedJuceInitialiser_GUI init;
    File src ("/home/claude/zonestudios/website/src/practice"), moved ("/tmp/zs_moved_practice");
    moved.deleteRecursively(); src.copyDirectoryTo (moved);
    File orig = src.getChildFile ("Samples"), hidden = src.getChildFile ("Samples.hidden");
    orig.moveFileTo (hidden);
    AppState st; ProjectIO::load (st, moved.getChildFile ("03 808s and Envelopes - Practice.zsp"), nullptr);
    hidden.moveFileTo (orig);
    for (auto& c : st.project.channels) if (c.type == InstType::Sampler) std::printf ("%s -> %s (%s)\n", c.name.toRawUTF8(), c.samplePath.toRawUTF8(), File (c.samplePath).existsAsFile() ? "found" : "MISSING");
}
