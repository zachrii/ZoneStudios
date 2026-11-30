#include "cfg.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>
#define private public
#define protected public
#include "MainComponent.h"
#undef private
#undef protected
#include <cstdio>
using namespace zs;
static int fails = 0;
static void check (bool ok, const String& w) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", w.toRawUTF8()); if (! ok) ++fails; }
// average edge strength: real high-resolution rendering has crisp edges, an enlarged low-res image doesn't
static double sharpness (const Image& im)
{
    double s = 0; int n = 0;
    for (int y = 1; y < im.getHeight(); y += 2) for (int x = 1; x < im.getWidth(); x += 2)
    {
        auto a = im.getPixelAt (x, y), b = im.getPixelAt (x - 1, y), c = im.getPixelAt (x, y - 1);
        s += std::abs (a.getBrightness() - b.getBrightness()) + std::abs (a.getBrightness() - c.getBrightness()); ++n;
    }
    return s / jmax (1, n);
}
static Image upscale (const Image& im, float f)
{
    Image out (Image::ARGB, (int) (im.getWidth() * f), (int) (im.getHeight() * f), true);
    Graphics g (out); g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
    g.drawImage (im, out.getBounds().toFloat(), RectanglePlacement::stretchToFit);
    return out;
}
int main()
{
    auto home = File ("/tmp/zs_home_dpi"); home.deleteRecursively(); home.createDirectory();
    setenv ("HOME", home.getFullPathName().toRawUTF8(), 1);
    ScopedJuceInitialiser_GUI init;
    auto mc = std::make_unique<MainComponent>();
    mc->setSize (1400, 900); MessageManager::getInstance()->runDispatchLoopUntil (300);
    mc->start.setVisible (false);
    mc->rackPanel.showAt (mc->defaultRect (0)); mc->mixerPanel.showAt (mc->defaultRect (2));
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    // ---- the caches follow the screen's pixel density
    for (float sc : { 1.0f, 1.25f, 1.5f, 2.0f })
    {
        art::BackdropCache bc;
        Image target (Image::ARGB, (int) (400 * sc), (int) (300 * sc), true);
        { Graphics g (target); g.addTransform (AffineTransform::scale (sc)); bc.draw (g, { 0, 0, 400, 300 }); }
        check (bc.img.getWidth() == (int) std::ceil (400 * sc), "backdrop at " + String (sc * 100, 0) + "%: drawn with " + String (bc.img.getWidth()) + " px for 400 pt");
        auto* thumb = mc->playlist.patternThumb (0, 120, 40, Colours::white, sc);
        check (thumb != nullptr && thumb->getWidth() == (int) std::ceil (120 * sc), "pattern clip preview at " + String (sc * 100, 0) + "%: " + String (thumb ? thumb->getWidth() : 0) + " px for 120 pt");
    }
    check (art::tile (0).getWidth() >= (int) (44 * art::tileRes) - 1, "scale textures are rendered at " + String (art::tileRes, 0) + "x");
    // ---- the whole window rendered at 2x is genuinely sharper than an enlarged 1x render (no hidden low-res bitmaps)
    for (int look : { (int) tok::CoilLook, (int) tok::AnacondaLook, (int) tok::StudioLook })
    {
        mc->setLook (look); MessageManager::getInstance()->runDispatchLoopUntil (100);
        auto r = Rectangle<int> (0, 0, 700, 300);
        auto one = mc->createComponentSnapshot (r, true, 1.0f);
        for (float sc : { 1.25f, 1.5f, 2.0f })
        {
            auto real = mc->createComponentSnapshot (r, true, sc);
            const double sr = sharpness (real), su = sharpness (upscale (one, sc));
            check (real.getWidth() == (int) (700 * sc) && sr > su * (sc < 1.9f ? 1.06 : 1.5), String (look == tok::CoilLook ? "Coil" : look == tok::AnacondaLook ? "Anaconda" : "Studio") + " look at " + String (sc * 100, 0) + "%: native render sharper than enlarged 1x (" + String (sr, 4) + " vs " + String (su, 4) + ")");
            if (sc == 2.0f) PNGImageFormat().writeImageToStream (real, *File ("/tmp/zs_2x_" + String (look) + ".png").createOutputStream());
        }
    }
    // ---- interface size (75%-150%): the window lays out without overlap at every size
    for (float ui : { 0.75f, 1.0f, 1.25f, 1.5f })
    {
        mc->setTransform (AffineTransform::scale (ui));
        mc->setBounds (0, 0, (int) (1400 / ui), (int) (900 / ui));
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (mc->menuBar.getRight() <= mc->getWidth() && mc->workspace.getHeight() > 200, "interface size " + String (ui * 100, 0) + "%: menus fit and the workspace is usable");
    }
    mc->setTransform ({});
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASS\n", fails);
    return fails;
}
