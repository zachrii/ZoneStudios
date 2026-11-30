// Zone Studios - procedural "Red Anaconda" artwork: scale textures, serpent backgrounds, logo, eye, icons
#pragma once
#include <unordered_map>
#include "Theme.h"

namespace zs
{

namespace art
{
    // one tile of overlapping serpent scales
    inline Image scaleTile (Colour base, int size = 22)
    {
        const int w = size * 2, h = size * 2;
        Image img (Image::ARGB, w, h, true);
        Graphics g (img);
        g.fillAll (base.darker (0.85f));
        const float r = (float) size;
        // two staggered rows, drawn back-to-front so scales overlap like real skin
        for (int row = -4; row <= 4; ++row)
            for (int colI = -1; colI <= 2; ++colI)
            {
                const float cx = colI * r * 2.0f + ((row & 1) ? r : 0.0f);
                const float cy = row * r * 0.5f;
                Path sc;
                sc.startNewSubPath (cx - r, cy);
                sc.quadraticTo (cx - r * 0.95f, cy + r * 0.9f, cx, cy + r * 1.05f);
                sc.quadraticTo (cx + r * 0.95f, cy + r * 0.9f, cx + r, cy);
                sc.closeSubPath();
                ColourGradient gr (base.brighter (0.25f), cx, cy + r * 0.2f, base.darker (0.75f), cx, cy + r * 1.05f, false);
                g.setGradientFill (gr); g.fillPath (sc);
                g.setColour (Colours::black.withAlpha (0.65f)); g.strokePath (sc, PathStrokeType (1.2f));
                g.setColour (base.brighter (0.9f).withAlpha (0.25f));
                Path hl; hl.addCentredArc (cx, cy + r * 0.25f, r * 0.55f, r * 0.35f, 0, -1.2f, 1.2f, true);
                g.strokePath (hl, PathStrokeType (1.0f));
            }
        return img;
    }

    // scale textures are rendered at 3x and drawn scaled down, so they stay sharp on Retina / 125-200% screens
    constexpr float tileRes = 3.0f;
    inline const Image& tile (int which)
    {
        static Image dark, red, small; static int version = -1;
        if (version != col::themeVersion)
        {
            version = col::themeVersion;
            const Colour base (col::scaleBase);
            dark = scaleTile (base.darker (0.9f), (int) (22 * tileRes)); red = scaleTile (base, (int) (14 * tileRes)); small = scaleTile (base.darker (0.5f), (int) (9 * tileRes));
        }
        return which == 0 ? dark : (which == 1 ? red : small);
    }
    // use instead of setTiledImageFill (tile (n)...)
    inline void tiledFill (Graphics& g, int which, float alpha)
    {
        FillType ft (tile (which), AffineTransform::scale (1.0f / tileRes));
        ft.setOpacity (alpha);
        g.setFillType (ft);
    }

    inline void fillScales (Graphics& g, const Path& p, int which, float alpha)
    {
        g.saveState();
        tiledFill (g, which, alpha);
        g.fillPath (p);
        g.restoreState();
    }

    // a thick serpent body following a smooth centre line
    inline Path serpentBody (const std::vector<Point<float>>& pts, float width)
    {
        Path centre;
        if (pts.size() < 2) return centre;
        centre.startNewSubPath (pts[0]);
        for (size_t i = 1; i + 1 < pts.size(); ++i)
        {
            const auto mid = (pts[i] + pts[i + 1]) * 0.5f;
            centre.quadraticTo (pts[i], mid);
        }
        centre.lineTo (pts.back());
        Path body;
        PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (body, centre);
        return body;
    }

    inline void drawSerpent (Graphics& g, const std::vector<Point<float>>& pts, float width, float alpha, bool withHead = true)
    {
        auto body = serpentBody (pts, width);
        fillScales (g, body, 0, alpha);
        // shading: dark belly edge + glossy back line
        g.setColour (Colours::black.withAlpha (0.35f * alpha / 0.4f));
        g.strokePath (body, PathStrokeType (width * 0.12f));
        if (withHead && pts.size() >= 2)
        {
            const auto end = pts.back(), dir = (pts.back() - pts[pts.size() - 2]);
            const float ang = std::atan2 (dir.y, dir.x);
            Path head;
            head.startNewSubPath (-width * 0.2f, -width * 0.55f);
            head.quadraticTo (width * 0.9f, -width * 0.6f, width * 1.25f, 0);
            head.quadraticTo (width * 0.9f, width * 0.6f, -width * 0.2f, width * 0.55f);
            head.closeSubPath();
            head.applyTransform (AffineTransform::rotation (ang).translated (end));
            fillScales (g, head, 0, alpha * 1.2f);
            // eye
            const auto eyePos = Point<float> (width * 0.7f, -width * 0.25f).transformedBy (AffineTransform::rotation (ang).translated (end));
            const float er = width * 0.12f;
            g.setColour (col::accent.withAlpha (jmin (1.0f, alpha * 2.2f)));
            g.fillEllipse (eyePos.x - er * 1.4f, eyePos.y - er, er * 2.8f, er * 2.0f);
            g.setColour (Colours::black.withAlpha (jmin (1.0f, alpha * 2.2f)));
            g.fillEllipse (eyePos.x - er * 0.25f, eyePos.y - er * 0.9f, er * 0.5f, er * 1.8f);
        }
    }

    // the big glowing serpent eye
    // ---- Anaconda look (the original snake artwork)
    // the big glowing serpent eye
    inline void drawEyeAnaconda (Graphics& g, Rectangle<float> r, float glow = 1.0f)
    {
        const auto c = r.getCentre();
        DropShadow (col::accent.withAlpha (0.6f * glow), (int) (r.getWidth() * 0.35f), {}).drawForRectangle (g, r.reduced (r.getWidth() * 0.25f).toNearestInt());
        Path eye;
        eye.startNewSubPath (r.getX(), c.y);
        eye.quadraticTo (c.x, r.getY() - r.getHeight() * 0.25f, r.getRight(), c.y);
        eye.quadraticTo (c.x, r.getBottom() + r.getHeight() * 0.25f, r.getX(), c.y);
        eye.closeSubPath();
        ColourGradient iris (Colour (0xffffb347), c.x, c.y, Colour (0xff7a0010), r.getRight(), c.y, true);
        iris.addColour (0.45, Colour (0xffff2a1a));
        g.setGradientFill (iris); g.fillPath (eye);
        // fibres
        g.setColour (Colour (0x33000000));
        for (int i = 0; i < 28; ++i)
        {
            const float a = i / 28.0f * MathConstants<float>::twoPi;
            g.drawLine (c.x + std::cos (a) * r.getWidth() * 0.12f, c.y + std::sin (a) * r.getHeight() * 0.12f,
                        c.x + std::cos (a) * r.getWidth() * 0.48f, c.y + std::sin (a) * r.getHeight() * 0.48f, 0.8f);
        }
        Path slit;
        const float sw = r.getWidth() * 0.07f, sh = r.getHeight() * 0.48f;
        slit.startNewSubPath (c.x, c.y - sh);
        slit.quadraticTo (c.x + sw, c.y, c.x, c.y + sh);
        slit.quadraticTo (c.x - sw, c.y, c.x, c.y - sh);
        g.setColour (Colours::black); g.fillPath (slit);
        g.setColour (Colours::white.withAlpha (0.55f));
        g.fillEllipse (c.x - r.getWidth() * 0.2f, c.y - r.getHeight() * 0.28f, r.getWidth() * 0.08f, r.getHeight() * 0.1f);
        g.setColour (Colours::black.withAlpha (0.8f)); g.strokePath (eye, PathStrokeType (2.0f));
    }

    // "ZONE STUDIOS" wordmark
    inline void drawLogoAnaconda (Graphics& g, Rectangle<float> r, bool small = false)
    {
        GlyphArrangement ga;
        Font f (FontOptions (r.getHeight() * (small ? 0.7f : 0.78f), Font::bold | Font::italic));
        ga.addFittedText (f, "ZONE STUDIOS", r.getX(), r.getY(), r.getWidth(), r.getHeight(), Justification::centredLeft, 1);
        Path p; ga.createPath (p);
        DropShadow (col::accent.withAlpha (0.55f), small ? 6 : 12, {}).drawForPath (g, p);
        ColourGradient gr (Colour (0xffff4a4a), 0, r.getY(), Colour (0xff8a0010), 0, r.getBottom(), false);
        gr.addColour (0.5, Colour (0xffe0101e));
        g.setGradientFill (gr); g.fillPath (p);
        g.setColour (Colours::black.withAlpha (0.7f)); g.strokePath (p, PathStrokeType (small ? 0.8f : 1.4f));
        if (! small)
        {
            g.saveState(); g.reduceClipRegion (p);
            tiledFill (g, 2, 0.25f); g.fillRect (r);
            g.restoreState();
        }
    }

    // coiled snake emblem (logo icon)
    inline void drawEmblemAnaconda (Graphics& g, Rectangle<float> r)
    {
        const auto c = r.getCentre(); const float s = jmin (r.getWidth(), r.getHeight());
        std::vector<Point<float>> pts;
        for (int i = 0; i <= 40; ++i)
        {
            const float t = i / 40.0f, a = t * MathConstants<float>::twoPi * 1.6f + 1.2f, rad = s * (0.42f - 0.28f * t);
            pts.push_back (c + Point<float> (std::cos (a) * rad, std::sin (a) * rad * 0.85f));
        }
        auto body = serpentBody (pts, s * 0.16f);
        ColourGradient gr (Colour (0xffff3344), c.x, r.getY(), Colour (0xff6a000c), c.x, r.getBottom(), false);
        g.setGradientFill (gr); g.fillPath (body);
        fillScales (g, body, 2, 0.5f);
        g.setColour (Colours::black.withAlpha (0.7f)); g.strokePath (body, PathStrokeType (1.0f));
        drawSerpent (g, { pts[pts.size() - 4], pts.back() }, s * 0.16f, 0.0f, true);
    }

    // full app background: deep red gradient + a giant faint serpent coiling through it
    inline void paintBackdropAnaconda (Graphics& g, Rectangle<float> r, float strength = 1.0f)
    {
        ColourGradient bg (Colour (0xff1a0306), r.getCentreX(), r.getCentreY(), Colour (0xff050102), r.getX(), r.getY(), true);
        g.setGradientFill (bg); g.fillRect (r);
        const float w = r.getWidth(), h = r.getHeight();
        std::vector<Point<float>> coil {
            { r.getX() - w * 0.05f, r.getY() + h * 0.95f }, { r.getX() + w * 0.18f, r.getY() + h * 0.55f }, { r.getX() + w * 0.38f, r.getY() + h * 0.85f },
            { r.getX() + w * 0.55f, r.getY() + h * 0.40f }, { r.getX() + w * 0.42f, r.getY() + h * 0.18f }, { r.getX() + w * 0.62f, r.getY() + h * 0.12f },
            { r.getX() + w * 0.80f, r.getY() + h * 0.30f }, { r.getX() + w * 0.70f, r.getY() + h * 0.48f } };
        drawSerpent (g, coil, jmin (w, h) * 0.16f, 0.22f * strength, true);
        // vignette
        ColourGradient vg (Colours::transparentBlack, r.getCentreX(), r.getCentreY(), Colours::black.withAlpha (0.75f), r.getX(), r.getY(), true);
        g.setGradientFill (vg); g.fillRect (r);
    }

    // the serpent eye only belongs to the Anaconda look
    inline void drawEye (Graphics& g, Rectangle<float> r, float glow = 1.0f) { if (tok::anaconda) drawEyeAnaconda (g, r, glow); }

    // "ZONE STUDIOS" wordmark: plain, letter-spaced, neutral (the accent is kept for the mark)
    inline void drawLogo (Graphics& g, Rectangle<float> r, bool small = false)
    {
        if (tok::anaconda) { drawLogoAnaconda (g, r, small); return; }
        if (tok::coil)
        {
            const float ch = r.getHeight() * (small ? 0.52f : 0.5f); AttributedString z;
            z.append ("ZONE", tok::font (ch, true).withExtraKerningFactor (0.02f), tok::bone); z.append ("  STUDIOS", tok::font (ch * 0.6f).withExtraKerningFactor (0.34f), col::accent);
            z.setJustification (Justification::centredLeft); z.setWordWrap (AttributedString::none); z.draw (g, r); return;
        }
        const float h = r.getHeight() * (small ? 0.46f : 0.42f);
        AttributedString a;
        a.append ("ZONE ", Font (FontOptions (h, Font::bold)).withExtraKerningFactor (0.08f), tok::text);
        a.append ("STUDIOS", Font (FontOptions (h, Font::plain)).withExtraKerningFactor (0.08f), tok::textMuted);
        a.setJustification (Justification::centredLeft);
        a.draw (g, r);
    }

    // the Zone mark: a rounded square in the accent colour with a geometric Z
    inline void drawEmblem (Graphics& g, Rectangle<float> r)
    {
        if (tok::anaconda) { drawEmblemAnaconda (g, r); return; }
        if (tok::coil)
        {
            // a snake coiled on itself: two and a quarter turns, thickening to a head with a slit eye
            const float sz = jmin (r.getWidth(), r.getHeight()), cx = r.getCentreX(), cy = r.getCentreY(); const int n = 90; std::vector<Point<float>> in; Path body;
            const float turns = MathConstants<float>::twoPi * 2.2f;
            for (int i = 0; i <= n; ++i)
            {
                const float t = (float) i / n, a = -0.6f + turns * t, rad = sz * (0.07f + 0.34f * t), half = sz * (0.018f + 0.052f * t);
                const Point<float> o (cx + (rad + half) * std::sin (a), cy - (rad + half) * std::cos (a)); if (i == 0) body.startNewSubPath (o); else body.lineTo (o);
                in.push_back ({ cx + (rad - half) * std::sin (a), cy - (rad - half) * std::cos (a) });
            }
            for (size_t i = in.size(); i-- > 0;) body.lineTo (in[i]);
            body.closeSubPath();
            ColourGradient gr (col::ember, cx, cy, col::accent, cx + sz * 0.4f, cy, true); g.setGradientFill (gr); g.fillPath (body);
            const float a = -0.6f + turns, hx = cx + sz * 0.41f * std::sin (a), hy = cy - sz * 0.41f * std::cos (a), hr = sz * 0.1f;
            g.setColour (col::accent.brighter (0.2f)); g.fillEllipse (hx - hr, hy - hr, hr * 2, hr * 2);
            Path slit; slit.addEllipse (-hr * 0.2f, -hr * 0.65f, hr * 0.4f, hr * 1.3f); g.setColour (tok::surface0); g.fillPath (slit, AffineTransform::rotation (a).translated (hx, hy));
            return;
        }
        auto sq = r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight())).reduced (1.0f);
        g.setColour (col::accent); g.fillRoundedRectangle (sq, sq.getWidth() * 0.22f);
        auto z = sq.reduced (sq.getWidth() * 0.27f);
        Path p;
        p.startNewSubPath (z.getX(), z.getY()); p.lineTo (z.getRight(), z.getY()); p.lineTo (z.getX(), z.getBottom()); p.lineTo (z.getRight(), z.getBottom());
        g.setColour (tok::onAccent()); g.strokePath (p, PathStrokeType (jmax (1.5f, sq.getWidth() * 0.11f), PathStrokeType::mitered, PathStrokeType::square));
    }

    // app background: flat charcoal with a very soft top light (no artwork behind the work)
    inline void paintBackdrop (Graphics& g, Rectangle<float> r, float strength = 1.0f)
    {
        if (tok::anaconda) { paintBackdropAnaconda (g, r, strength); return; }
        if (tok::coil)
        {
            g.setColour (tok::surface0); g.fillRect (r);
            // rows of scales that fade towards the top, like skin catching light from below
            const float w = 46, h = 40; const Colour base (col::scaleBase);
            for (int row = 0; row * h * 0.62f < r.getHeight() + h; ++row)
                for (float x = r.getX() - w + (row & 1 ? w * 0.5f : 0); x < r.getRight(); x += w)
                {
                    const float y = r.getBottom() - h * 0.4f - (float) row * h * 0.62f, depth = jlimit (0.0f, 1.0f, (y - r.getY()) / r.getHeight());
                    auto sc = coil::scale ({ x + 1, y - h * 0.4f, w - 2, h });
                    g.setColour (base.withAlpha (strength * (0.02f + 0.16f * depth * depth))); g.fillPath (sc);
                    g.setColour (base.brighter (0.8f).withAlpha (strength * (0.015f + 0.10f * depth * depth))); g.strokePath (sc, PathStrokeType (1.0f));
                }
            ColourGradient glow (col::accent.withAlpha (0.07f * strength), r.getRight(), r.getBottom(), Colours::transparentBlack, r.getRight() - r.getWidth() * 0.55f, r.getY() + r.getHeight() * 0.2f, true);
            g.setGradientFill (glow); g.fillRect (r);
            return;
        }
        ignoreUnused (strength);
        ColourGradient bg (tok::surface1, r.getCentreX(), r.getY(), tok::surface0, r.getCentreX(), r.getY() + r.getHeight() * 0.6f, false);
        g.setGradientFill (bg); g.fillRect (r);
    }

    // cached backdrop image for a given size
    struct BackdropCache
    {
        Image img; int w = 0, h = 0, version = -1, look = -1; float scale = 0;
        // rendered at the screen's real pixel density (2x on Retina, 1.25-2x on scaled Windows screens)
        const Image& get (int width, int height, float strength = 1.0f, float pixelScale = 1.0f)
        {
            pixelScale = jlimit (1.0f, 4.0f, pixelScale);
            if (width != w || height != h || ! img.isValid() || version != col::themeVersion || look != tok::lookVersion || std::abs (pixelScale - scale) > 0.01f)
            {
                w = width; h = height; version = col::themeVersion; look = tok::lookVersion; scale = pixelScale;
                img = Image (Image::RGB, jmax (1, (int) std::ceil (w * scale)), jmax (1, (int) std::ceil (h * scale)), false);
                Graphics g (img);
                g.addTransform (AffineTransform::scale (scale));
                paintBackdrop (g, Rectangle<float> (0, 0, (float) w, (float) h), strength);
            }
            return img;
        }
        void draw (Graphics& g, Rectangle<int> area, float strength = 1.0f)
        {
            const auto& im = get (area.getWidth(), area.getHeight(), strength, g.getInternalContext().getPhysicalPixelScaleFactor());
            g.drawImage (im, area.toFloat(), RectanglePlacement::stretchToFit);
        }
    };

    // ------------------------------------------------------------ icons
    enum Icon { Playlist = 0, PianoRoll, ChannelRack, Mixer, Browser, Plugins, Assistant, Logger, LoopStarter, Metronome,
                Record, Play, Pause, Stop, Undo, Redo, Magnet, Pencil, Select, Slice, Mute, Delete, Zoom, Help, Gear, Mic, Plus, Scissors, Wave, Automation, Chord, People };

    inline void drawIconVector (Graphics& g, int icon, Rectangle<float> r, Colour c);
    // icons are small and drawn many times per frame (every clip, button, browser row): draw each size / colour once, then blit it
    // icons are drawn as vectors every time: the old bitmap cache got resampled at fractional sizes and scales
    // (125% Windows, Retina with interface size) and that made icons blurry. Vector icons are crisp everywhere.
    inline void drawIcon (Graphics& g, int icon, Rectangle<float> r, Colour c)
    {
        if (r.getWidth() <= 0.5f || r.getHeight() <= 0.5f) return;
        if (! g.getClipBounds().toFloat().intersects (r)) return;
        drawIconVector (g, icon, r, c);
    }
    inline void drawIconVector (Graphics& g, int icon, Rectangle<float> r, Colour c)
    {
        r = r.reduced (r.getWidth() * 0.18f);
        const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
        g.setColour (c);
        const PathStrokeType st (jmax (1.3f, w * 0.09f), PathStrokeType::curved, PathStrokeType::rounded);
        Path p;
        switch (icon)
        {
            case Playlist: for (int i = 0; i < 3; ++i) { g.fillRoundedRectangle (x + (i == 1 ? w * 0.25f : 0), y + i * h * 0.36f, w * (i == 1 ? 0.75f : 0.6f), h * 0.24f, 1.5f); } return;
            case PianoRoll:
                g.drawRect (r, 1.2f);
                for (int i = 1; i < 4; ++i) g.fillRect (x, y + i * h / 4 - 1, w * 0.3f, 2.0f);
                g.fillRect (x + w * 0.4f, y + h * 0.2f, w * 0.3f, h * 0.14f); g.fillRect (x + w * 0.6f, y + h * 0.55f, w * 0.35f, h * 0.14f); return;
            case ChannelRack: for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) g.fillRoundedRectangle (x + i * w / 4 + 1, y + j * h / 3 + 1, w / 4 - 2, h / 3 - 2, 1.5f); return;
            case Mixer: for (int i = 0; i < 3; ++i) { const float cx = x + w * (0.17f + i * 0.33f); g.fillRect (cx - 0.8f, y, 1.6f, h); g.fillRoundedRectangle (cx - w * 0.12f, y + h * (0.25f + 0.25f * (i % 2)), w * 0.24f, h * 0.16f, 1.5f); } return;
            case Browser: p.startNewSubPath (x, y + h * 0.2f); p.lineTo (x + w * 0.4f, y + h * 0.2f); p.lineTo (x + w * 0.5f, y + h * 0.33f); p.lineTo (x + w, y + h * 0.33f); p.lineTo (x + w, y + h); p.lineTo (x, y + h); p.closeSubPath(); g.strokePath (p, st); return;
            case Plugins: g.fillRoundedRectangle (x + w * 0.2f, y + h * 0.3f, w * 0.6f, h * 0.45f, 2); g.fillRect (x + w * 0.32f, y, w * 0.1f, h * 0.3f); g.fillRect (x + w * 0.58f, y, w * 0.1f, h * 0.3f); g.fillRect (x + w * 0.45f, y + h * 0.75f, w * 0.1f, h * 0.25f); return;
            case Assistant: p.addRoundedRectangle (x, y, w, h * 0.72f, 4); p.startNewSubPath (x + w * 0.25f, y + h * 0.7f); p.lineTo (x + w * 0.2f, y + h); p.lineTo (x + w * 0.5f, y + h * 0.7f); g.strokePath (p, st);
                g.fillEllipse (x + w * 0.22f, y + h * 0.3f, w * 0.12f, w * 0.12f); g.fillEllipse (x + w * 0.44f, y + h * 0.3f, w * 0.12f, w * 0.12f); g.fillEllipse (x + w * 0.66f, y + h * 0.3f, w * 0.12f, w * 0.12f); return;
            case Logger: p.addCentredArc (x + w * 0.5f, y + h * 0.5f, w * 0.45f, h * 0.45f, 0, 0.6f, MathConstants<float>::twoPi - 0.2f, true); g.strokePath (p, st);
                p.clear(); p.addTriangle (x + w * 0.78f, y, x + w, y + h * 0.3f, x + w * 0.6f, y + h * 0.28f); g.fillPath (p);
                g.drawLine (x + w * 0.5f, y + h * 0.5f, x + w * 0.5f, y + h * 0.22f, 1.6f); g.drawLine (x + w * 0.5f, y + h * 0.5f, x + w * 0.7f, y + h * 0.6f, 1.6f); return;
            case LoopStarter: g.drawRoundedRectangle (r, 3, 1.5f); for (auto d : { Point<float> (0.28f, 0.28f), Point<float> (0.72f, 0.72f), Point<float> (0.5f, 0.5f), Point<float> (0.72f, 0.28f), Point<float> (0.28f, 0.72f) }) g.fillEllipse (x + d.x * w - w * 0.07f, y + d.y * h - w * 0.07f, w * 0.14f, w * 0.14f); return;
            case Metronome: p.addTriangle (x + w * 0.5f, y, x + w * 0.1f, y + h, x + w * 0.9f, y + h); g.strokePath (p, st); g.drawLine (x + w * 0.5f, y + h * 0.85f, x + w * 0.8f, y + h * 0.15f, 1.6f); return;
            case Record: g.fillEllipse (r.reduced (w * 0.12f)); return;
            case Play: p.addTriangle (x + w * 0.15f, y, x + w * 0.15f, y + h, x + w, y + h * 0.5f); g.fillPath (p); return;
            case Pause: g.fillRect (x + w * 0.15f, y, w * 0.25f, h); g.fillRect (x + w * 0.6f, y, w * 0.25f, h); return;
            case Stop: g.fillRect (r.reduced (w * 0.1f)); return;
            case Undo: case Redo:
                p.addCentredArc (x + w * 0.5f, y + h * 0.6f, w * 0.38f, h * 0.32f, 0, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, true);
                if (icon == Undo) p.applyTransform (AffineTransform::scale (-1, 1, x + w * 0.5f, 0));
                g.strokePath (p, st); p.clear();
                if (icon == Undo) p.addTriangle (x + w * 0.1f, y + h * 0.28f, x + w * 0.45f, y + h * 0.08f, x + w * 0.45f, y + h * 0.48f);
                else p.addTriangle (x + w * 0.9f, y + h * 0.28f, x + w * 0.55f, y + h * 0.08f, x + w * 0.55f, y + h * 0.48f);
                g.fillPath (p); return;
            case Magnet: p.addCentredArc (x + w * 0.5f, y + h * 0.45f, w * 0.38f, h * 0.38f, 0, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, true); p.applyTransform (AffineTransform::rotation (MathConstants<float>::pi, x + w * 0.5f, y + h * 0.45f)); g.strokePath (p, PathStrokeType (w * 0.2f)); return;
            case Pencil: p.startNewSubPath (x + w * 0.85f, y); p.lineTo (x + w, y + h * 0.15f); p.lineTo (x + w * 0.25f, y + h * 0.9f); p.lineTo (x, y + h); p.lineTo (x + w * 0.1f, y + h * 0.75f); p.closeSubPath(); g.fillPath (p); return;
            case Select: p.addRectangle (r); g.strokePath (p, PathStrokeType (1.2f, PathStrokeType::mitered, PathStrokeType::butt)); return;
            case Slice: case Scissors: g.drawLine (x, y + h, x + w, y, 2.0f); g.fillEllipse (x, y + h * 0.7f, w * 0.3f, h * 0.3f); return;
            case Mute: g.drawEllipse (r, 1.6f); g.drawLine (x + w * 0.15f, y + h * 0.85f, x + w * 0.85f, y + h * 0.15f, 1.6f); return;
            case Delete: g.drawLine (x, y, x + w, y + h, 2.0f); g.drawLine (x + w, y, x, y + h, 2.0f); return;
            case Zoom: g.drawEllipse (x, y, w * 0.7f, h * 0.7f, 1.8f); g.drawLine (x + w * 0.6f, y + h * 0.6f, x + w, y + h, 2.4f); return;
            case Help: g.setFont (zfont (h * 1.2f, true)); g.drawText ("?", r.expanded (2).toNearestInt(), Justification::centred); return;
            case Gear: g.drawEllipse (r.reduced (w * 0.22f), 2.0f); for (int i = 0; i < 8; ++i) { const float a = i * MathConstants<float>::pi / 4; g.drawLine (x + w * 0.5f + std::cos (a) * w * 0.32f, y + h * 0.5f + std::sin (a) * h * 0.32f, x + w * 0.5f + std::cos (a) * w * 0.5f, y + h * 0.5f + std::sin (a) * h * 0.5f, 2.0f); } return;
            case Mic: g.fillRoundedRectangle (x + w * 0.32f, y, w * 0.36f, h * 0.6f, w * 0.18f); p.addCentredArc (x + w * 0.5f, y + h * 0.42f, w * 0.32f, h * 0.3f, 0, MathConstants<float>::halfPi, MathConstants<float>::pi * 1.5f, true); g.strokePath (p, st); g.drawLine (x + w * 0.5f, y + h * 0.75f, x + w * 0.5f, y + h, 1.6f); return;
            case Plus: g.fillRect (x + w * 0.42f, y, w * 0.16f, h); g.fillRect (x, y + h * 0.42f, w, h * 0.16f); return;
            case Wave: p.startNewSubPath (x, y + h * 0.5f); for (int i = 1; i <= 20; ++i) p.lineTo (x + w * i / 20.0f, y + h * 0.5f + std::sin (i * 1.3f) * h * 0.4f * (1 - std::abs (i - 10) / 11.0f)); g.strokePath (p, st); return;
            case Automation: p.startNewSubPath (x, y + h); p.cubicTo (x + w * 0.4f, y + h, x + w * 0.3f, y, x + w * 0.6f, y); p.lineTo (x + w, y + h * 0.4f); g.strokePath (p, st); g.fillEllipse (x + w * 0.52f, y - 2, 5, 5); return;
            case Chord: for (int i = 0; i < 3; ++i) g.fillRoundedRectangle (x + w * 0.15f, y + h * (0.1f + i * 0.3f), w * 0.7f, h * 0.2f, 2); return;
            case People:
                g.fillEllipse (x + w * 0.08f, y + h * 0.12f, w * 0.34f, w * 0.34f); g.fillEllipse (x + w * 0.58f, y + h * 0.12f, w * 0.34f, w * 0.34f);
                g.fillRoundedRectangle (x, y + h * 0.56f, w * 0.48f, h * 0.44f, w * 0.18f); g.fillRoundedRectangle (x + w * 0.52f, y + h * 0.56f, w * 0.48f, h * 0.44f, w * 0.18f); return;
            default: return;
        }
    }
}

// toolbar icon button: flat, neutral icon; hover lifts the surface, "on" tints it with the accent
class IconButton : public Button
{
public:
    IconButton (int iconId, const String& help) : Button (help), icon (iconId) { setHelp (*this, help); setMouseCursor (MouseCursor::PointingHandCursor); }
    int icon;
    void paintButton (Graphics& g, bool over, bool down) override
    {
        if (tok::anaconda) { paintAnaconda (g, over, down); return; }
        if (tok::coil)
        {
            auto rc = getLocalBounds().toFloat().reduced (1.5f); const bool lit = getToggleState(); auto shape = coil::leaf (rc, jmin (rc.getWidth(), rc.getHeight()) * 0.36f);
            if (lit) { g.setColour (col::accent); g.fillPath (shape); }
            else if (over || down) { g.setColour (down ? tok::surface3 : tok::surface4); g.fillPath (shape); }
            if (hasKeyboardFocus (false)) { g.setColour (col::accent); g.strokePath (shape, PathStrokeType (tok::focusRing)); }
            const float sc = jmin (rc.getWidth(), rc.getHeight()) * 0.66f;
            art::drawIcon (g, icon, rc.withSizeKeepingCentre (sc, sc), lit ? tok::onAccent() : (over ? tok::bone : tok::textMuted));
            return;
        }
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();
        if (on) { g.setColour (tok::accentSoft()); g.fillRoundedRectangle (r, tok::radiusSm); g.setColour (col::accent.withAlpha (0.55f)); g.drawRoundedRectangle (r.reduced (0.5f), tok::radiusSm, 1.0f); }
        else if (over || down) { g.setColour (down ? tok::surface3 : tok::surface4); g.fillRoundedRectangle (r, tok::radiusSm); }
        if (hasKeyboardFocus (false)) { g.setColour (col::accent); g.drawRoundedRectangle (r.reduced (0.5f), tok::radiusSm, tok::focusRing); }
        const float s = jmin (r.getWidth(), r.getHeight()) * 0.72f;
        art::drawIcon (g, icon, r.withSizeKeepingCentre (s, s), on ? col::accent : (over ? tok::text : tok::textMuted));
    }
    void paintAnaconda (Graphics& g, bool over, bool down)
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();
        ColourGradient gr (on ? Colour (0xff5a0812) : Colour (0xff1e0709), 0, r.getY(), on ? Colour (0xff2a0308) : Colour (0xff0c0304), 0, r.getBottom(), false);
        g.setGradientFill (gr); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? col::accent.withAlpha (0.9f) : (over ? col::accent.withAlpha (0.5f) : Colour (0xff3a1016)));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        if (on) { g.setColour (col::accent.withAlpha (0.25f)); g.fillRoundedRectangle (r.reduced (2), 3.0f); }
        art::drawIcon (g, icon, r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight())),
                       down ? col::bone : (on ? Colour (0xffff5060) : (over ? Colour (0xffff3348) : Colour (0xffc8141f))));
        if (hasKeyboardFocus (false)) { g.setColour (col::accent); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, tok::focusRing); }
    }
};

} // namespace zs
