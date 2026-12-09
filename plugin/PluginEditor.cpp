#include "PluginEditor.h"
#include "BinaryData.h"

#include <cmath>

using namespace juce;

namespace standel_ui
{
// ---------------------------------------------------------------- palette
namespace col
{
    const Colour gold      { 0xfff4cb66 };   // silkscreen
    const Colour goldDeep  { 0xffb0862f };
    const Colour goldShade { 0xff3a2a08 };
    const Colour brass     { 0xffc9a24a };
}

// ---------------------------------------------------------------- layout (base 1200 x 712 units)
namespace lay
{
    constexpr float trimTop = 76.0f, trimBot = 648.0f;
    const Rectangle<float> tray     { 26.0f, 90.0f, 1148.0f, 262.0f };   // outer lip
    const Rectangle<float> floor    { 54.0f, 113.0f, 1092.0f, 223.0f };  // hammertone floor
    constexpr float knobY = 242.0f, labelY = 158.0f, numR = 67.0f, knobSize = 124.0f;
    const float knobX[] = { 252.0f, 423.0f, 594.0f, 765.0f, 936.0f };
    const char* knobLabel[] = { "VOLUME", "TREBLE", "BASS", "CONTOUR", "HI CUT" };
    const Point<float> jack { 128.0f, 240.0f }, power { 1084.0f, 242.0f };
    const Rectangle<float> plateL { 30.0f, 396.0f, 182.0f, 214.0f }, plateR { 988.0f, 396.0f, 182.0f, 214.0f };
    const Point<float> inKnob { 76.0f, 506.0f }, outKnob { 166.0f, 506.0f };
    const Point<float> loadSw { 1034.0f, 506.0f }, qualKnob { 1124.0f, 506.0f };
    constexpr float rotStart = MathConstants<float>::pi * 7.0f / 6.0f;   // "0" at about 7 o'clock
    constexpr float rotEnd   = MathConstants<float>::pi * 17.0f / 6.0f;  // "10" at about 5 o'clock
}

// ---------------------------------------------------------------- fonts
Fonts& Fonts::get()
{
    static Fonts f = []
    {
        Fonts r;
        r.label = Typeface::createSystemTypefaceFor (BinaryData::ArchivoBlackRegular_ttf, BinaryData::ArchivoBlackRegular_ttfSize);
        r.script = Typeface::createSystemTypefaceFor (BinaryData::YellowtailRegular_ttf, BinaryData::YellowtailRegular_ttfSize);
        return r;
    }();
    return f;
}

static Font labelFont (float h) { return Font (FontOptions (Fonts::get().label).withHeight (h)); }
static Font scriptFont (float h) { return Font (FontOptions (Fonts::get().script).withHeight (h)); }

// ---------------------------------------------------------------- noise
static inline uint32 hash2 (int x, int y, uint32 seed)
{
    uint32 h = (uint32) x * 374761393u + (uint32) y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rnd (int x, int y, uint32 seed) { return (float) (hash2 (x, y, seed) & 0xffffff) / 16777215.0f; }
static inline float vnoise (float x, float y, uint32 seed)
{
    const float fx0 = std::floor (x), fy0 = std::floor (y);
    const int xi = (int) fx0, yi = (int) fy0;
    float fx = x - fx0, fy = y - fy0;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    const float a = rnd (xi, yi, seed), b = rnd (xi + 1, yi, seed);
    const float c = rnd (xi, yi + 1, seed), d = rnd (xi + 1, yi + 1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static inline float sstep (float a, float b, float x)
{
    const float t = jlimit (0.0f, 1.0f, (x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
static inline PixelARGB rgb (float r, float g, float b)
{
    auto c = [] (float v) { return (uint8) jlimit (0, 255, (int) (v + 0.5f)); };
    PixelARGB p; p.setARGB (255, c (r), c (g), c (b)); return p;
}

// Black tolex with dense silver flecks and a soft grain
static PixelARGB tolexAt (float x, float y)
{
    const float grain = 0.6f * vnoise (x * 0.08f, y * 0.08f, 11) + 0.4f * vnoise (x * 0.25f, y * 0.25f, 12);
    const float fleck = vnoise (x * 0.9f, y * 0.9f, 13) * 0.6f + vnoise (x * 1.9f, y * 1.9f, 14) * 0.4f;
    float f = sstep (0.46f, 0.78f, fleck);
    f *= 0.7f + 0.6f * grain;
    const float sparkle = rnd ((int) (x * 1.6f), (int) (y * 1.6f), 15) > 0.992f ? 60.0f : 0.0f;
    const float base = 12.0f + 14.0f * grain;
    const float v = base + f * 165.0f + sparkle;
    return rgb (v, v, v * 1.02f);
}

// Ribbed (fluted) aluminium trim
static PixelARGB trimAt (float x, float y, float top, float bottom)
{
    const float period = 11.0f;
    const float t = std::fmod (y - top + 1000.0f * period, period) / period;
    // each rib: rounded crest, dark groove at the boundary
    const float crest = std::sin (t * MathConstants<float>::pi);
    float v = 60.0f + 145.0f * std::pow (crest, 0.7f);
    v += 50.0f * std::exp (-std::pow ((t - 0.32f) / 0.07f, 2.0f));     // specular line
    v -= 25.0f * std::exp (-std::pow ((t - 0.75f) / 0.12f, 2.0f));     // underside of the rib
    v -= 60.0f * std::exp (-std::pow ((t - 0.0f) / 0.05f, 2.0f));      // groove
    v -= 60.0f * std::exp (-std::pow ((t - 1.0f) / 0.05f, 2.0f));
    v += 18.0f * (vnoise (x * 0.02f, y * 2.0f, 21) - 0.5f);             // brushed streaks
    v += 8.0f * (rnd ((int) (x * 2), (int) (y * 2), 22) - 0.5f);
    const float edge = jmin (y - top, bottom - y);
    if (edge < 3.0f) v *= 0.55f + 0.15f * edge;
    return rgb (v * 0.97f, v, v * 1.03f);
}

// Green hammertone: lit height field of dimples with metallic flecks
static float hammerHeight (float x, float y)
{
    return (0.18f * vnoise (x * 0.2f, y * 0.2f, 30) + 0.50f * vnoise (x * 0.85f, y * 0.85f, 31) + 0.32f * vnoise (x * 1.8f, y * 1.8f, 32)
         + 0.18f * vnoise (x * 2.6f, y * 2.6f, 33)) * (1.0f / 1.18f);
}

// ---------------------------------------------------------------- small drawing helpers
static void drawScrew (Graphics& g, Point<float> c, float r, float slotAngle, bool cupWasher)
{
    if (cupWasher)
    {
        const float R = r * 1.55f;
        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillEllipse (c.x - R + 1.0f, c.y - R + 2.0f, 2 * R, 2 * R);
        ColourGradient cg (Colour (0xffe9edf0), c.x - R, c.y - R, Colour (0xff4a4f55), c.x + R, c.y + R, false);
        cg.addColour (0.5, Colour (0xff9ea5ab));
        g.setGradientFill (cg);
        g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
        ColourGradient in (Colour (0xff3d4247), c.x - R, c.y - R, Colour (0xffd8dde2), c.x + R, c.y + R, false);
        g.setGradientFill (in);
        g.fillEllipse (c.x - R * 0.82f, c.y - R * 0.82f, 2 * R * 0.82f, 2 * R * 0.82f);
    }
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - r + 0.6f, c.y - r + 1.2f, 2 * r, 2 * r);
    ColourGradient hg (Colour (0xfff4f6f8), c.x - r * 0.6f, c.y - r * 0.8f, Colour (0xff60666d), c.x + r, c.y + r, true);
    g.setGradientFill (hg);
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (Colour (0x55000000));
    g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 0.6f);
    // slot
    Path slot;
    slot.addRoundedRectangle (-r * 0.92f, -r * 0.13f, 2 * r * 0.92f, r * 0.26f, r * 0.08f);
    slot.applyTransform (AffineTransform::rotation (slotAngle).translated (c));
    g.setColour (Colour (0xff1c1f22));
    g.fillPath (slot);
    Path slotHi;
    slotHi.addRectangle (-r * 0.9f, r * 0.12f, 2 * r * 0.9f, r * 0.08f);
    slotHi.applyTransform (AffineTransform::rotation (slotAngle).translated (c));
    g.setColour (Colours::white.withAlpha (0.45f));
    g.fillPath (slotHi);
}

static void drawSilk (Graphics& g, const String& s, Rectangle<float> r, Font f, Justification j, float tracking = 0.0f,
                      Colour c = col::gold)
{
    f.setExtraKerningFactor (tracking);
    g.setFont (f);
    // ink sitting on a bumpy surface: a dark under-edge and a soft glow
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawText (s, r.translated (0.5f, 0.9f), j, false);
    g.setColour (c.darker (0.35f));
    g.drawText (s, r.translated (0.0f, 0.3f), j, false);
    g.setColour (c);
    g.drawText (s, r, j, false);
}

static void drawHexNut (Graphics& g, Point<float> c, float r)
{
    Path hex;
    for (int k = 0; k < 6; ++k)
    {
        const float a = MathConstants<float>::pi / 6.0f + (float) k * MathConstants<float>::pi / 3.0f;
        const Point<float> p { c.x + r * std::cos (a), c.y + r * std::sin (a) };
        if (k == 0) hex.startNewSubPath (p); else hex.lineTo (p);
    }
    hex.closeSubPath();
    DropShadow (Colours::black.withAlpha (0.7f), (int) (r * 0.5f), { 2, 4 }).drawForPath (g, hex);
    ColourGradient cg (Colour (0xfffafbfc), c.x - r, c.y - r, Colour (0xff3a3e43), c.x + r, c.y + r, false);
    cg.addColour (0.45, Colour (0xffb9c0c7));
    cg.addColour (0.7, Colour (0xff6d747b));
    g.setGradientFill (cg);
    g.fillPath (hex);
    g.setColour (Colour (0x66000000));
    g.strokePath (hex, PathStrokeType (0.8f));
    // facet edges
    g.setColour (Colours::white.withAlpha (0.25f));
    for (int k = 0; k < 6; ++k)
    {
        const float a = MathConstants<float>::pi / 6.0f + (float) k * MathConstants<float>::pi / 3.0f;
        g.drawLine (c.x + r * 0.72f * std::cos (a), c.y + r * 0.72f * std::sin (a),
                    c.x + r * std::cos (a), c.y + r * std::sin (a), 0.6f);
    }
    // round washer face
    ColourGradient wg (Colour (0xff5a6066), c.x - r, c.y - r, Colour (0xffe8ecef), c.x + r * 0.7f, c.y + r * 0.7f, false);
    g.setGradientFill (wg);
    g.fillEllipse (c.x - r * 0.72f, c.y - r * 0.72f, r * 1.44f, r * 1.44f);
}

// ---------------------------------------------------------------- knob drawing
static Path chickenHeadPath()
{
    // pointing up, centre at origin: long tapered nose, broad rounded tail
    Path p;
    p.startNewSubPath (-3.4f, -41.0f);
    p.quadraticTo (0.0f, -46.0f, 3.4f, -41.0f);
    p.cubicTo (8.0f, -24.0f, 14.5f, -6.0f, 15.5f, 10.0f);
    p.cubicTo (16.0f, 22.0f, 9.0f, 29.0f, 0.0f, 29.0f);
    p.cubicTo (-9.0f, 29.0f, -16.0f, 22.0f, -15.5f, 10.0f);
    p.cubicTo (-14.5f, -6.0f, -8.0f, -24.0f, -3.4f, -41.0f);
    p.closeSubPath();
    return p;
}

static void drawChickenHead (Graphics& g, Point<float> c, float angle, float scale, bool hover)
{
    // Seen from slightly above and in front: heights project upward on screen,
    // so the front (lower) side walls of the skirt and the pointer are visible.
    const float R = 25.0f * scale;
    const float hs = 5.0f * scale;            // skirt height (projected)
    const float hp = 5.5f * scale;            // pointer height above the skirt (projected)
    const Point<float> skirtTop = c.translated (0.0f, -hs);
    const Point<float> top = c.translated (0.0f, -hs - hp);
    const auto rot = AffineTransform::rotation (angle);
    auto bodyAt = [&] (Point<float> centre) { Path p = chickenHeadPath(); p.applyTransform (AffineTransform::scale (scale).rotated (angle).translated (centre)); return p; };

    // contact shadow + long soft shadow (light from the upper left)
    {
        Path sh = bodyAt (c.translated (2.0f * scale, 3.0f * scale));
        sh.addEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
        DropShadow (Colours::black.withAlpha (0.6f), (int) (14 * scale), { (int) (2 * scale), (int) (14 * scale) }).drawForPath (g, sh);
        DropShadow (Colours::black.withAlpha (0.8f), (int) (4 * scale), { (int) (1 * scale), (int) (2 * scale) }).drawForPath (g, sh);
    }

    // skirt: a short glossy cylinder
    {
        Path side;
        side.addEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
        side.addRectangle (c.x - R, skirtTop.y, 2 * R, hs);
        ColourGradient sg (Colour (0xff050505), c.x - R, 0, Colour (0xff050505), c.x + R, 0, false);
        sg.addColour (0.18, Colour (0xff2a2a2c));
        sg.addColour (0.30, Colour (0xff8a8a8e));   // vertical specular stripe on the side wall
        sg.addColour (0.36, Colour (0xff1c1c1e));
        sg.addColour (0.80, Colour (0xff0e0e0f));
        sg.addColour (0.90, Colour (0xff5a4520));   // warm reflection of the gold wall
        g.setGradientFill (sg);
        g.fillPath (side);
        ColourGradient tg (Colour (0xff3a3a3d), skirtTop.x - R * 0.6f, skirtTop.y - R * 0.8f, Colour (0xff030303), skirtTop.x + R * 0.5f, skirtTop.y + R, true);
        g.setGradientFill (tg);
        g.fillEllipse (skirtTop.x - R, skirtTop.y - R, 2 * R, 2 * R);
        // polished bevel on the top edge
        Path rim; rim.addCentredArc (skirtTop.x, skirtTop.y, R - 1.0f * scale, R - 1.0f * scale, 0.0f, -2.6f, -0.2f, true);
        g.setColour (Colours::white.withAlpha (0.45f));
        g.strokePath (rim, PathStrokeType (1.1f * scale, PathStrokeType::curved, PathStrokeType::rounded));
        Path rim2; rim2.addCentredArc (skirtTop.x, skirtTop.y, R - 1.0f * scale, R - 1.0f * scale, 0.0f, 1.7f, 2.9f, true);
        g.setColour (Colour (0xffe0b45a).withAlpha (0.35f));
        g.strokePath (rim2, PathStrokeType (1.0f * scale, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // pointer side walls: stack the outline from the skirt top up to the top face
    {
        const int steps = jmax (4, (int) std::ceil (hp * 1.5f));
        for (int i = 0; i <= steps; ++i)
        {
            const float t = (float) i / (float) steps;
            const Point<float> p = skirtTop.translated (0.0f, -hp * t);
            const float v = 6.0f + 22.0f * t;
            g.setColour (Colour::fromRGB ((uint8) v, (uint8) v, (uint8) (v + 1)));
            g.fillPath (bodyAt (p));
        }
        // a hard specular line where the front wall meets the top face
        Path edge = bodyAt (top.translated (0.0f, 0.8f * scale));
        g.setColour (Colours::white.withAlpha (0.10f));
        g.strokePath (edge, PathStrokeType (1.2f * scale));
    }

    // top face: black bakelite, glossy ridge along the axis
    Path body = bodyAt (top);
    const Point<float> left  = Point<float> (-16.0f, 0.0f).transformedBy (rot) * scale + top;
    const Point<float> right = Point<float> (16.0f, 0.0f).transformedBy (rot) * scale + top;
    ColourGradient bg (Colour (0xff050505), left, Colour (0xff050505), right, false);
    bg.addColour (0.22, Colour (0xff141416));
    bg.addColour (0.44, Colour (0xff2e2e32));
    bg.addColour (0.50, Colour (0xff0c0c0d));
    bg.addColour (0.78, Colour (0xff080809));
    g.setGradientFill (bg);
    g.fillPath (body);

    // broad soft reflection on the left flank, crisp white highlight on its edge
    Path streak;
    streak.startNewSubPath (-2.0f, -40.0f);
    streak.cubicTo (-5.0f, -22.0f, -9.0f, -4.0f, -9.6f, 12.0f);
    streak.cubicTo (-9.6f, 19.0f, -6.5f, 23.0f, -4.2f, 23.0f);
    streak.cubicTo (-4.2f, 8.0f, -2.8f, -18.0f, -2.0f, -40.0f);
    streak.closeSubPath();
    streak.applyTransform (AffineTransform::scale (scale).rotated (angle).translated (top));
    const Point<float> sTop = Point<float> (0.0f, -40.0f).transformedBy (rot) * scale + top;
    const Point<float> sBot = Point<float> (0.0f, 22.0f).transformedBy (rot) * scale + top;
    ColourGradient sg (Colours::white.withAlpha (0.08f), sTop, Colours::white.withAlpha (0.02f), sBot, false);
    sg.addColour (0.45, Colours::white.withAlpha (hover ? 0.46f : 0.34f));
    g.setGradientFill (sg);
    g.fillPath (streak);

    {
        // edge glints: white on the side facing the light, gold on the far side
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (body);
        const Point<float> lightDir (-0.6f, -0.8f);
        Path outline = body;
        ColourGradient eg (Colours::white.withAlpha (0.95f), top + lightDir * (30.0f * scale),
                           Colours::white.withAlpha (0.0f), top - lightDir * (10.0f * scale), false);
        g.setGradientFill (eg);
        g.strokePath (outline, PathStrokeType (1.6f * scale));
        ColourGradient wg (Colour (0xfff0c45e).withAlpha (0.0f), top, Colour (0xfff0c45e).withAlpha (0.8f),
                           top - lightDir * (30.0f * scale), false);
        g.setGradientFill (wg);
        g.strokePath (outline, PathStrokeType (1.8f * scale));
    }

    // fine axis ridge
    Path ridge;
    ridge.startNewSubPath (0.0f, -41.0f);
    ridge.lineTo (0.0f, 24.0f);
    ridge.applyTransform (AffineTransform::scale (scale).rotated (angle).translated (top));
    g.setColour (Colours::white.withAlpha (0.12f));
    g.strokePath (ridge, PathStrokeType (0.8f * scale));

    // centre boss
    const float bR = 6.5f * scale;
    ColourGradient cg (Colour (0xff45454a), top.x - bR, top.y - bR, Colour (0xff030303), top.x + bR, top.y + bR, false);
    g.setGradientFill (cg);
    g.fillEllipse (top.x - bR, top.y - bR, 2 * bR, 2 * bR);
    g.setColour (Colours::white.withAlpha (0.35f));
    Path bossRim; bossRim.addCentredArc (top.x, top.y, bR, bR, 0.0f, -2.4f, -0.6f, true);
    g.strokePath (bossRim, PathStrokeType (0.8f * scale));
}

static void drawSmallChromeKnob (Graphics& g, Point<float> c, float angle, float R, bool hover)
{
    Path body; body.addEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
    DropShadow (Colours::black.withAlpha (0.75f), (int) (R * 0.5f), { 2, 4 }).drawForPath (g, body);
    // knurled skirt
    ColourGradient kg (Colour (0xfff2f4f6), c.x - R, c.y - R, Colour (0xff2d3136), c.x + R, c.y + R, false);
    kg.addColour (0.5, Colour (0xff9aa1a8));
    g.setGradientFill (kg);
    g.fillPath (body);
    g.setColour (Colours::black.withAlpha (0.35f));
    for (int k = 0; k < 48; ++k)
    {
        const float a = angle + (float) k * MathConstants<float>::twoPi / 48.0f;
        g.drawLine (c.x + (R - 2.8f) * std::sin (a), c.y - (R - 2.8f) * std::cos (a),
                    c.x + R * std::sin (a), c.y - R * std::cos (a), 0.7f);
    }
    // polished cap
    const float r = R * 0.74f;
    ColourGradient cg (Colour (0xffffffff), c.x - r * 0.5f, c.y - r * 0.8f, Colour (0xff50565c), c.x + r, c.y + r, true);
    cg.addColour (0.55, Colour (0xffb8bec4));
    g.setGradientFill (cg);
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (Colours::black.withAlpha (0.3f));
    g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 0.7f);
    // pointer line
    g.setColour (Colour (0xff111111));
    const Point<float> a (c.x + r * 0.25f * std::sin (angle), c.y - r * 0.25f * std::cos (angle));
    const Point<float> b (c.x + r * 0.92f * std::sin (angle), c.y - r * 0.92f * std::cos (angle));
    g.drawLine ({ a, b }, 2.2f);
    if (hover)
    {
        g.setColour (Colours::white.withAlpha (0.12f));
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    }
}

static void drawBatToggle (Graphics& g, Point<float> c, bool on, float s)
{
    // thin round lock washer under the nut
    {
        const float wr = 23.0f * s;
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillEllipse (c.x - wr + 1.5f * s, c.y - wr + 3.0f * s, 2 * wr, 2 * wr);
        ColourGradient wg (Colour (0xffe8ecef), c.x - wr, c.y - wr, Colour (0xff3f444a), c.x + wr, c.y + wr, false);
        wg.addColour (0.6, Colour (0xff8d949b));
        g.setGradientFill (wg);
        g.fillEllipse (c.x - wr, c.y - wr, 2 * wr, 2 * wr);
    }
    drawHexNut (g, c, 19.0f * s);
    // threaded bushing
    const float br = 8.5f * s;
    ColourGradient bg (Colour (0xffeef1f4), c.x - br, c.y - br, Colour (0xff4b5157), c.x + br, c.y + br, false);
    g.setGradientFill (bg);
    g.fillEllipse (c.x - br, c.y - br, 2 * br, 2 * br);
    g.setColour (Colours::black.withAlpha (0.35f));
    for (float rr = br * 0.45f; rr < br; rr += 1.6f * s)
        g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.5f);

    // bat lever, seen from the front: up = on
    const float dir = on ? -1.0f : 1.0f;
    const float len = 40.0f * s, w0 = 3.6f * s, w1 = 6.4f * s;
    Path lever;
    lever.startNewSubPath (c.x - w0, c.y);
    lever.lineTo (c.x - w1 * 0.8f, c.y + dir * len * 0.82f);
    lever.quadraticTo (c.x, c.y + dir * (len + w1 * 0.6f), c.x + w1 * 0.8f, c.y + dir * len * 0.82f);
    lever.lineTo (c.x + w0, c.y);
    lever.closeSubPath();
    DropShadow (Colours::black.withAlpha (0.7f), (int) (6 * s), { (int) (5 * s), (int) (6 * s) }).drawForPath (g, lever);
    ColourGradient lg (Colour (0xff3e444a), c.x - w1, c.y, Colour (0xff3e444a), c.x + w1, c.y, false);
    lg.addColour (0.3, Colour (0xfff7f9fb));
    lg.addColour (0.55, Colour (0xffa5acb3));
    lg.addColour (0.8, Colour (0xff60676e));
    g.setGradientFill (lg);
    g.fillPath (lever);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.strokePath (lever, PathStrokeType (0.7f));
    // ball end
    const Point<float> tip (c.x, c.y + dir * len * 0.86f);
    const float tr = w1 * 0.95f;
    ColourGradient tg (Colours::white, tip.x - tr * 0.5f, tip.y - tr * 0.6f, Colour (0xff50565c), tip.x + tr, tip.y + tr, true);
    g.setGradientFill (tg);
    g.fillEllipse (tip.x - tr, tip.y - tr, 2 * tr, 2 * tr);
    // pivot
    g.setColour (Colour (0xff22262a));
    g.fillEllipse (c.x - 3.2f * s, c.y - 3.2f * s, 6.4f * s, 6.4f * s);
}

// ---------------------------------------------------------------- LookAndFeel
PanelLook::PanelLook()
{
    setColour (BubbleComponent::backgroundColourId, Colour (0xf0101010));
    setColour (BubbleComponent::outlineColourId, col::goldDeep);
    setColour (TooltipWindow::textColourId, col::gold);
}

void PanelLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    auto* k = dynamic_cast<Knob*> (&s);
    const Point<float> c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
    const float angle = a0 + pos * (a1 - a0);
    const float scale = (float) jmin (w, h) / 104.0f;
    const bool hover = s.isMouseOverOrDragging();
    if (k == nullptr || k->style == Knob::chickenHead)
        drawChickenHead (g, c, angle, scale, hover);
    else
        drawSmallChromeKnob (g, c, angle, (float) jmin (w, h) * 0.36f, hover);
}

void PanelLook::drawToggleButton (Graphics& g, ToggleButton& b, bool, bool)
{
    auto* t = dynamic_cast<Toggle*> (&b);
    const auto r = b.getLocalBounds().toFloat();
    const float s = r.getWidth() / (t != nullptr && t->isSmall ? 70.0f : 60.0f) * (t != nullptr && t->isSmall ? 0.78f : 1.0f);
    drawBatToggle (g, r.getCentre(), b.getToggleState(), s);
}

void PanelLook::drawBubble (Graphics& g, BubbleComponent&, const Point<float>&, const Rectangle<float>& body)
{
    g.setColour (Colour (0xf2121212));
    g.fillRoundedRectangle (body, 4.0f);
    g.setColour (col::goldDeep);
    g.drawRoundedRectangle (body.reduced (0.5f), 4.0f, 1.0f);
}

Font PanelLook::getSliderPopupFont (Slider&) { return labelFont (13.0f); }
int PanelLook::getSliderPopupPlacement (Slider&) { return BubbleComponent::above; }

String Knob::getTextFromValue (double v)
{
    if (formatter) return formatter (v);
    return String (v, 1);
}

// ---------------------------------------------------------------- background
static void paintTextures (Image& img, float s)
{
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);
    for (int py = 0; py < bd.height; ++py)
    {
        const float y = ((float) py + 0.5f) / s;
        for (int px = 0; px < bd.width; ++px)
        {
            const float x = ((float) px + 0.5f) / s;
            PixelARGB p;
            if (y < lay::trimTop) p = trimAt (x, y, 0.0f, lay::trimTop);
            else if (y >= lay::trimBot) p = trimAt (x, y, lay::trimBot, (float) StandelEditor::baseH);
            else p = tolexAt (x, y);
            bd.setPixelColour (px, py, Colour (p));
        }
    }
}

static Image hammertone (Rectangle<float> area, float s)
{
    const int W = jmax (1, (int) std::ceil (area.getWidth() * s)), H = jmax (1, (int) std::ceil (area.getHeight() * s));
    Image img (Image::RGB, W, H, false);
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);
    const float e = 0.35f;   // base units for the normal estimate
    // light from the upper left, a little in front
    const float lx = -0.15f, ly = -0.60f, lz = 0.78f;   // overhead, slightly left: the room light
    for (int py = 0; py < H; ++py)
    {
        const float y = area.getY() + ((float) py + 0.5f) / s;
        const float vy = (y - area.getY()) / area.getHeight();
        for (int px = 0; px < W; ++px)
        {
            const float x = area.getX() + ((float) px + 0.5f) / s;
            const float vx = (x - area.getX()) / area.getWidth();
            const float h = hammerHeight (x, y);
            const float dx = (hammerHeight (x + e, y) - hammerHeight (x - e, y)) / (2 * e);
            const float dy = (hammerHeight (x, y + e) - hammerHeight (x, y - e)) / (2 * e);
            const float k = 2.4f;
            float nx = -dx * k, ny = -dy * k, nz = 1.0f;
            const float nl = 1.0f / std::sqrt (nx * nx + ny * ny + nz * nz);
            nx *= nl; ny *= nl; nz *= nl;
            const float diff = jmax (0.0f, nx * lx + ny * ly + nz * lz);
            // half-vector specular toward a viewer straight in front
            const float hx = lx, hy = ly, hz = lz + 1.0f;
            const float hn = 1.0f / std::sqrt (hx * hx + hy * hy + hz * hz);
            const float spec = std::pow (jmax (0.0f, (nx * hx + ny * hy + nz * hz) * hn), 40.0f);
            // pigment: deep teal-green with lighter metallic islands
            const float island = sstep (0.46f, 0.70f, h);
            const float sheen = vnoise (x * 0.012f, y * 0.03f, 42);
            const float flake = rnd ((int) (x * 3.0f), (int) (y * 3.0f), 41);
            float r = 16.0f + 34.0f * island, g = 50.0f + 58.0f * island, b = 46.0f + 46.0f * island;
            const float lit = (0.62f + 0.6f * diff) * (0.85f + 0.3f * sheen);
            r *= lit; g *= lit; b *= lit;
            const float sp = 55.0f * spec + (flake > 0.985f ? 45.0f * flake : 0.0f);
            r += sp * 0.9f; g += sp; b += sp * 0.8f;
            // ambient: the gold walls bounce warm light onto the floor near the edges,
            // the centre falls off slightly toward the bottom
            const float edge = jmin (jmin (vx, 1.0f - vx) * 6.0f, jmin (vy * 3.5f, (1.0f - vy) * 5.0f));
            const float warm = std::exp (-edge * 2.2f) * (0.7f + 0.6f * (1.0f - vx));
            r += 30.0f * warm; g += 26.0f * warm; b += 3.0f * warm;
            // room light measured from the photo: the top wall shades the upper floor
            // (dark, olive), the lower floor is brightly lit, the left wall bounces light
            float L = 0.62f + 1.12f * std::pow (vy, 0.75f);
            L *= 1.0f - 0.32f * sstep (0.70f, 1.0f, vx) * (1.0f - vy);
            L *= 1.0f + 0.25f * std::exp (-vx * 9.0f) * (0.4f + vy);
            const float kr = L * (1.30f + 0.45f * (1.0f - vy)), kb = L * (0.60f + 0.28f * vy);
            bd.setPixelColour (px, py, Colour (rgb (r * kr, g * L, b * kb)));
        }
    }
    return img;
}

static void drawTray (Graphics& g, float s)
{
    const auto O = lay::tray, F = lay::floor;
    // recess shadow in the tolex
    {
        Path p; p.addRoundedRectangle (O.expanded (2.0f), 16.0f);
        DropShadow (Colours::black.withAlpha (0.85f), 10, { 0, 3 }).drawForPath (g, p);
    }
    // outer rolled lip (polished brass)
    {
        Path lip; lip.addRoundedRectangle (O, 15.0f);
        ColourGradient lg (Colour (0xfffff2bf), O.getX(), O.getY(), Colour (0xff7a5a1b), O.getX(), O.getBottom(), false);
        lg.addColour (0.08, Colour (0xffd9b25a));
        lg.addColour (0.5, Colour (0xff9e7a2a));
        lg.addColour (0.92, Colour (0xffe8c878));
        g.setGradientFill (lg);
        g.fillPath (lip);
    }
    // inner walls: four bevels between lip and floor
    const auto I = O.reduced (3.0f);
    auto wall = [&] (Point<float> a, Point<float> b, Point<float> c2, Point<float> d, ColourGradient grad)
    {
        Path p; p.startNewSubPath (a); p.lineTo (b); p.lineTo (c2); p.lineTo (d); p.closeSubPath();
        g.setGradientFill (grad);
        g.fillPath (p);
    };
    {
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addRoundedRectangle (I, 13.0f);
        g.reduceClipRegion (clip);
        const Point<float> o1 (I.getX(), I.getY()), o2 (I.getRight(), I.getY()), o3 (I.getRight(), I.getBottom()), o4 (I.getX(), I.getBottom());
        const Point<float> f1 (F.getX(), F.getY()), f2 (F.getRight(), F.getY()), f3 (F.getRight(), F.getBottom()), f4 (F.getX(), F.getBottom());
        // top wall: faces down, catches a bright mirror band
        // top wall faces down: a mirror of the dark room, with a bright edge where it meets the floor
        ColourGradient tg (Colour (0xff6a5020), 0, I.getY(), Colour (0xffd9b45c), 0, F.getY(), false);
        tg.addColour (0.25, Colour (0xff2c2108));
        tg.addColour (0.75, Colour (0xff4a3912));
        tg.addColour (0.92, Colour (0xffb08a38));
        wall (o1, o2, f2, f1, tg);
        // bottom wall: faces up toward the light
        ColourGradient bg (Colour (0xfffff0b8), 0, F.getBottom(), Colour (0xff8f6a1e), 0, I.getBottom(), false);
        bg.addColour (0.5, Colour (0xffd9b35a));
        wall (f4, f3, o3, o4, bg);
        // left wall: strong yellow reflection
        ColourGradient lgr (Colour (0xff8a6418), I.getX(), 0, Colour (0xfffff0a8), F.getX(), 0, false);
        lgr.addColour (0.6, Colour (0xffe9c35c));
        wall (o1, f1, f4, o4, lgr);
        // right wall: darker brass with a highlight
        ColourGradient rg (Colour (0xffe6c06a), F.getRight(), 0, Colour (0xff6b4c14), I.getRight(), 0, false);
        rg.addColour (0.35, Colour (0xfffbe3a0));
        wall (f2, o2, o3, f3, rg);
        // the room light hits the left side of the tray: walls glow there, darken to the right
        {
            ColourGradient lr (Colour (0xfffff3b0).withAlpha (0.45f), I.getX(), 0, Colours::black.withAlpha (0.0f), I.getX() + I.getWidth() * 0.45f, 0, false);
            g.setGradientFill (lr);
            g.fillRect (I);
            ColourGradient dr (Colours::black.withAlpha (0.0f), I.getX() + I.getWidth() * 0.55f, 0, Colour (0xff1a1205).withAlpha (0.45f), I.getRight(), 0, false);
            g.setGradientFill (dr);
            g.fillRect (Rectangle<float> (I.getX(), I.getY(), I.getWidth(), F.getY() - I.getY()));
            // mirror glints on the polished corners
            for (auto gl : { Point<float> (I.getX() + 12, I.getY() + 40), Point<float> (I.getX() + 60, I.getY() + 8),
                             Point<float> (I.getRight() - 14, I.getBottom() - 30) })
            {
                ColourGradient gg (Colours::white.withAlpha (0.7f), gl, Colours::white.withAlpha (0.0f), gl.translated (26, 0), true);
                g.setGradientFill (gg);
                g.fillEllipse (gl.x - 26, gl.y - 26, 52, 52);
            }
        }
        // reflection streaks along the walls
        g.setColour (Colours::white.withAlpha (0.25f));
        g.fillRect (Rectangle<float> (I.getX() + 60, I.getY() + 7, I.getWidth() - 120, 1.4f));
        g.setColour (Colours::white.withAlpha (0.18f));
        g.fillRect (Rectangle<float> (F.getX() + 30, F.getBottom() + 3.0f, F.getWidth() - 60, 1.2f));
    }
    // hammertone floor
    {
        Graphics::ScopedSaveState ss (g);
        Path fp; fp.addRoundedRectangle (F, 6.0f);
        g.reduceClipRegion (fp);
        g.drawImage (hammertone (F, s), F, RectanglePlacement::stretchToFit);
        // walls throw a soft shadow at the top edge, slight vignette
        ColourGradient sh (Colours::black.withAlpha (0.45f), 0, F.getY(), Colours::transparentBlack, 0, F.getY() + 14, false);
        g.setGradientFill (sh);
        g.fillRect (F);
        ColourGradient sl (Colours::black.withAlpha (0.25f), F.getRight(), 0, Colours::transparentBlack, F.getRight() - 30, 0, false);
        g.setGradientFill (sl);
        g.fillRect (F);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (F.expanded (0.3f), 6.0f, 1.0f);
    }
}

static void drawSilkscreen (Graphics& g)
{
    // channel label + knob scales
    for (int k = 0; k < 5; ++k)
    {
        const float cx = lay::knobX[k];
        drawSilk (g, lay::knobLabel[k], { cx - 80, lay::labelY - 12, 160, 24 }, labelFont (19.5f), Justification::centred, 0.10f);
        for (int n = 0; n <= 10; ++n)
        {
            const float a = lay::rotStart + (float) n / 10.0f * (lay::rotEnd - lay::rotStart);
            const float r = lay::numR + (n == 10 ? 3.0f : 0.0f);
            const Point<float> p (cx + r * std::sin (a), lay::knobY - r * std::cos (a));
            drawSilk (g, String (n), { p.x - 16, p.y - 9, 32, 18 }, labelFont (15.0f), Justification::centred);
        }
    }
    drawSilk (g, "INPUT", { lay::jack.x - 60, lay::labelY - 12, 120, 24 }, labelFont (19.5f), Justification::centred, 0.10f);
    drawSilk (g, "POWER", { lay::power.x - 60, lay::labelY - 16, 120, 20 }, labelFont (17.0f), Justification::centred, 0.04f);
    drawSilk (g, "ON", { lay::power.x - 60, lay::labelY + 3, 120, 20 }, labelFont (17.0f), Justification::centred, 0.04f);
    // logo
    drawSilk (g, "Standel", { 66, 290, 200, 52 }, scriptFont (52.0f), Justification::centredLeft);
    drawSilk (g, "25L15", { 214, 308, 110, 26 }, labelFont (19.5f), Justification::centredLeft, 0.06f);
}

static void drawInputJack (Graphics& g)
{
    const auto c = lay::jack;
    drawHexNut (g, c, 25.0f);
    // threaded sleeve and the dark hole
    ColourGradient sg (Colour (0xff2a2e33), c.x - 14, c.y - 14, Colour (0xffe2e6ea), c.x + 14, c.y + 14, false);
    g.setGradientFill (sg);
    g.fillEllipse (c.x - 14, c.y - 14, 28, 28);
    g.setColour (Colours::black.withAlpha (0.35f));
    for (float rr = 10.5f; rr < 14.0f; rr += 1.2f) g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.4f);
    ColourGradient hg (Colour (0xff000000), c.x - 2, c.y - 2, Colour (0xff3a3a3a), c.x + 10, c.y + 10, true);
    g.setGradientFill (hg);
    g.fillEllipse (c.x - 9.5f, c.y - 9.5f, 19, 19);
    g.setColour (Colour (0xffd8a84a).withAlpha (0.35f));
    Path glint; glint.addCentredArc (c.x, c.y, 9.0f, 9.0f, 0.0f, 1.8f, 3.0f, true);
    g.strokePath (glint, PathStrokeType (1.0f));
}

static void strokeChrome (Graphics& g, const Path& p, float w)
{
    // a bent nickel wire: dark body, bright core, offset highlight
    g.setColour (Colour (0xff2c3035));
    g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xff9aa1a8));
    g.strokePath (p, PathStrokeType (w * 0.7f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xffeef1f4));
    g.strokePath (p, PathStrokeType (w * 0.28f, PathStrokeType::curved, PathStrokeType::rounded),
                  AffineTransform::translation (-w * 0.12f, -w * 0.12f));
}

static void drawHandle (Graphics& g)
{
    // D-ring brackets: a bent loop held by two cup-washer screws
    for (float bx : { 294.0f, 906.0f })
    {
        Path loop;
        loop.startNewSubPath (bx, 404);
        loop.cubicTo (bx + (bx < 600 ? -16.0f : 16.0f), 430, bx + (bx < 600 ? -16.0f : 16.0f), 560, bx, 586);
        DropShadow (Colours::black.withAlpha (0.75f), 6, { 3, 5 }).drawForPath (g, loop);
        strokeChrome (g, loop, 9.0f);
        drawScrew (g, { bx, 398 }, 9.5f, 0.15f, true);
        drawScrew (g, { bx, 592 }, 9.5f, -0.1f, true);
    }
    // strap: thick black leather, folded through the rings
    const Rectangle<float> strap (232, 450, 736, 84);
    Path sp;
    sp.addRoundedRectangle (strap, 10.0f);
    DropShadow (Colours::black.withAlpha (0.9f), 18, { 4, 12 }).drawForPath (g, sp);
    ColourGradient sg (Colour (0xff303030), 0, strap.getY(), Colour (0xff040404), 0, strap.getBottom(), false);
    sg.addColour (0.12, Colour (0xff3a3a3a));
    sg.addColour (0.40, Colour (0xff161616));
    sg.addColour (0.85, Colour (0xff0b0b0b));
    g.setGradientFill (sg);
    g.fillPath (sp);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (sp);
        Random r (7);
        for (int i = 0; i < 1400; ++i)
        {
            const float x = strap.getX() + r.nextFloat() * strap.getWidth();
            const float y = strap.getY() + r.nextFloat() * strap.getHeight();
            g.setColour (Colours::white.withAlpha (0.012f + 0.02f * r.nextFloat()));
            g.fillEllipse (x, y, 1.8f, 1.2f);
        }
        // broad sheen where the leather bulges
        ColourGradient hl (Colours::white.withAlpha (0.0f), 330, 0, Colours::white.withAlpha (0.0f), 900, 0, false);
        hl.addColour (0.35, Colours::white.withAlpha (0.10f));
        hl.addColour (0.7, Colours::white.withAlpha (0.04f));
        g.setGradientFill (hl);
        g.fillRoundedRectangle (strap.withHeight (26).translated (0, 8), 10.0f);
        // the folded ends (a second layer) and their edges
        for (int side = 0; side < 2; ++side)
        {
            const Rectangle<float> fold = side == 0 ? Rectangle<float> (232, 452, 150, 80) : Rectangle<float> (818, 452, 150, 80);
            ColourGradient fg (Colour (0xff262626), 0, fold.getY(), Colour (0xff060606), 0, fold.getBottom(), false);
            g.setGradientFill (fg);
            g.fillRoundedRectangle (fold, 9.0f);
            const float ex = side == 0 ? fold.getRight() : fold.getX();
            g.setColour (Colours::black.withAlpha (0.8f));
            g.drawLine (ex + (side == 0 ? 1.5f : -1.5f), fold.getY() + 3, ex + (side == 0 ? 1.5f : -1.5f), fold.getBottom() - 3, 3.0f);
            g.setColour (Colours::white.withAlpha (0.10f));
            g.drawLine (ex, fold.getY() + 4, ex, fold.getBottom() - 4, 1.0f);
            // rivet
            const Point<float> rv (side == 0 ? fold.getRight() - 26 : fold.getX() + 26, fold.getCentreY());
            g.setColour (Colours::black);
            g.fillEllipse (rv.x - 4.5f, rv.y - 4.5f, 9, 9);
            ColourGradient rg (Colour (0xffcfd4d9), rv.x - 3, rv.y - 3, Colour (0xff3d4247), rv.x + 3, rv.y + 3, false);
            g.setGradientFill (rg);
            g.fillEllipse (rv.x - 3.2f, rv.y - 3.2f, 6.4f, 6.4f);
        }
        // edge creasing / stitching
        g.setColour (Colours::white.withAlpha (0.07f));
        for (float x = strap.getX() + 12; x < strap.getRight() - 12; x += 7.0f)
        {
            g.fillRect (Rectangle<float> (x, strap.getY() + 6, 3.5f, 1.0f));
            g.fillRect (Rectangle<float> (x, strap.getBottom() - 7, 3.5f, 1.0f));
        }
    }
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (strap.reduced (0.5f), 10.0f, 1.0f);
    // buckles: bent wire frames with a prong
    for (int side = 0; side < 2; ++side)
    {
        const float bx = side == 0 ? 344.0f : 798.0f;
        Path frame;
        frame.addRoundedRectangle (Rectangle<float> (bx, 438, 58, 108), 9.0f);
        DropShadow (Colours::black.withAlpha (0.85f), 6, { 3, 5 }).drawForPath (g, frame);
        Path cross;   // the centre bar the prong pivots on
        const float cx = side == 0 ? bx + 6.0f : bx + 52.0f;
        cross.startNewSubPath (cx, 440); cross.lineTo (cx, 544);
        strokeChrome (g, frame, 7.0f);
        strokeChrome (g, cross, 5.0f);
        Path prong;
        prong.startNewSubPath (cx, 492);
        prong.lineTo (side == 0 ? bx + 66.0f : bx - 8.0f, 491);
        DropShadow (Colours::black.withAlpha (0.7f), 3, { 1, 2 }).drawForPath (g, prong);
        strokeChrome (g, prong, 3.2f);
        // punched holes beyond the buckle
        g.setColour (Colours::black);
        for (int h = 0; h < 2; ++h)
        {
            const float hx = side == 0 ? bx + 92.0f + 22.0f * h : bx - 34.0f - 22.0f * h;
            g.fillEllipse (hx - 3, 489, 6, 6);
            g.setColour (Colours::white.withAlpha (0.12f));
            g.drawEllipse (hx - 3, 489.6f, 6, 6, 0.6f);
            g.setColour (Colours::black);
        }
    }
}

static void drawUtilityPlate (Graphics& g, Rectangle<float> r, bool left)
{
    Path p; p.addRoundedRectangle (r, 8.0f);
    DropShadow (Colours::black.withAlpha (0.85f), 12, { 2, 6 }).drawForPath (g, p);
    // brushed aluminium
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (p);
        ColourGradient ag (Colour (0xffd8dde1), r.getX(), r.getY(), Colour (0xff8d949a), r.getX(), r.getBottom(), false);
        ag.addColour (0.45, Colour (0xffbfc5ca));
        g.setGradientFill (ag);
        g.fillRect (r);
        Random rnd (left ? 3 : 5);
        for (float y = r.getY(); y < r.getBottom(); y += 0.7f)
        {
            g.setColour ((rnd.nextBool() ? Colours::white : Colours::black).withAlpha (0.03f + 0.05f * rnd.nextFloat()));
            g.fillRect (Rectangle<float> (r.getX(), y, r.getWidth(), 0.5f));
        }
    }
    g.setColour (Colours::white.withAlpha (0.55f));
    g.drawRoundedRectangle (r.reduced (0.8f), 8.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.4f));
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
    for (auto c : { r.getTopLeft() + Point<float> (13, 13), r.getTopRight() + Point<float> (-13, 13),
                    r.getBottomLeft() + Point<float> (13, -13), r.getBottomRight() + Point<float> (-13, -13) })
        drawScrew (g, c, 5.0f, 0.7f, false);

    const Colour ink (0xff1a1a1a);
    auto text = [&] (const String& s, Rectangle<float> tr, float h, float track = 0.08f)
    {
        Font f = labelFont (h); f.setExtraKerningFactor (track);
        g.setFont (f);
        g.setColour (Colours::white.withAlpha (0.5f));
        g.drawText (s, tr.translated (0, 0.8f), Justification::centred, false);
        g.setColour (ink);
        g.drawText (s, tr, Justification::centred, false);
    };
    auto ticks = [&] (Point<float> c, float R, int n, float a0, float a1)
    {
        g.setColour (ink);
        for (int k = 0; k < n; ++k)
        {
            const float a = a0 + (a1 - a0) * (float) k / (float) (n - 1);
            g.drawLine (c.x + R * std::sin (a), c.y - R * std::cos (a), c.x + (R + 4.5f) * std::sin (a), c.y - (R + 4.5f) * std::cos (a), 1.2f);
        }
    };
    if (left)
    {
        text ("LEVEL", { r.getX(), r.getY() + 24, r.getWidth(), 16 }, 13.0f, 0.18f);
        text ("IN", { lay::inKnob.x - 40, lay::inKnob.y - 52, 80, 14 }, 11.0f);
        text ("OUT", { lay::outKnob.x - 40, lay::outKnob.y - 52, 80, 14 }, 11.0f);
        ticks (lay::inKnob, 25.0f, 11, lay::rotStart, lay::rotEnd);
        ticks (lay::outKnob, 25.0f, 11, lay::rotStart, lay::rotEnd);
        text ("-24", { lay::inKnob.x - 42, lay::inKnob.y + 24, 30, 12 }, 9.0f, 0.0f);
        text ("+24", { lay::inKnob.x + 12, lay::inKnob.y + 24, 30, 12 }, 9.0f, 0.0f);
        text ("-36", { lay::outKnob.x - 42, lay::outKnob.y + 24, 30, 12 }, 9.0f, 0.0f);
        text ("+12", { lay::outKnob.x + 12, lay::outKnob.y + 24, 30, 12 }, 9.0f, 0.0f);
        text ("dB", { r.getX(), r.getBottom() - 42, r.getWidth(), 14 }, 10.0f, 0.1f);
    }
    else
    {
        text ("OUTPUT", { r.getX(), r.getY() + 24, r.getWidth(), 16 }, 13.0f, 0.18f);
        text ("LOAD", { lay::loadSw.x - 40, lay::loadSw.y - 52, 80, 14 }, 11.0f);
        text (String::fromUTF8 ("8\xce\xa9"), { lay::loadSw.x - 40, lay::loadSw.y + 38, 80, 12 }, 9.5f, 0.0f);
        text ("D130", { lay::loadSw.x - 40, lay::loadSw.y - 39, 80, 12 }, 9.5f, 0.0f);
        text ("QUALITY", { lay::qualKnob.x - 40, lay::qualKnob.y - 52, 80, 14 }, 11.0f);
        const float qa[] = { -0.9f, 0.0f, 0.9f };
        const char* qn[] = { "1x", "2x", "4x" };
        for (int k = 0; k < 3; ++k)
        {
            const Point<float> c = lay::qualKnob;
            const float R = 31.0f;
            text (qn[k], { c.x + R * std::sin (qa[k]) - 14, c.y - R * std::cos (qa[k]) - 6, 28, 12 }, 9.5f, 0.0f);
        }
        ticks (lay::qualKnob, 20.0f, 3, -0.9f, 0.9f);
    }
}

static void drawTrimScrews (Graphics& g)
{
    drawScrew (g, { 288, 39 }, 10.0f, 0.05f, true);
    drawScrew (g, { 936, 39 }, 10.0f, -0.08f, true);
    drawScrew (g, { 312, 681 }, 10.0f, 0.12f, true);
    drawScrew (g, { 924, 681 }, 10.0f, 0.0f, true);
    // tray mounting screws on the gold walls
    for (float x : { 345.0f, 612.0f, 876.0f }) drawScrew (g, { x, 101.0f }, 6.5f, 0.0f, true);
    for (float x : { 228.0f, 606.0f, 978.0f }) drawScrew (g, { x, 344.0f }, 6.5f, 0.0f, true);
    drawScrew (g, { 40.0f, 224.0f }, 6.5f, 1.57f, true);
    drawScrew (g, { 1160.0f, 224.0f }, 6.5f, 1.57f, true);
}

static void drawTrimShadows (Graphics& g)
{
    // the trim strips sit proud of the tolex
    ColourGradient a (Colours::black.withAlpha (0.75f), 0, lay::trimTop, Colours::transparentBlack, 0, lay::trimTop + 12, false);
    g.setGradientFill (a);
    g.fillRect (Rectangle<float> (0, lay::trimTop, (float) StandelEditor::baseW, 12));
    ColourGradient b (Colours::transparentBlack, 0, lay::trimBot - 8, Colours::black.withAlpha (0.6f), 0, lay::trimBot, false);
    g.setGradientFill (b);
    g.fillRect (Rectangle<float> (0, lay::trimBot - 8, (float) StandelEditor::baseW, 8));
}


// Room light measured from the reference photo: a warm overhead source. The
// top wall and lip shade the upper part of the recessed tray (dark, olive),
// the lower floor is brightly lit, the tolex catches light at the edges.
static void applyLighting (Image& img, float s)
{
    Image::BitmapData bd (img, Image::BitmapData::readWrite);
    const auto F = lay::floor, O = lay::tray;
    for (int py = 0; py < bd.height; ++py)
    {
        const float y = ((float) py + 0.5f) / s;
        for (int px = 0; px < bd.width; ++px)
        {
            const float x = ((float) px + 0.5f) / s;
            float kr, kg, kb;
            if (F.contains (x, y))
            {
                // ink, jack and screws on the floor: neutral, mild (the paint itself is lit in hammertone())
                const float vy = (y - F.getY()) / F.getHeight();
                kr = kg = kb = 0.97f + 0.08f * vy;
            }
            else if (O.contains (x, y))
            {
                kr = 1.06f; kg = 1.0f; kb = 0.82f;
            }
            else if (lay::plateL.contains (x, y) || lay::plateR.contains (x, y))
            {
                kr = 0.92f; kg = 0.86f; kb = 0.72f;   // aluminium under the warm room light
            }
            else if (y < lay::trimTop || y >= lay::trimBot)
            {
                kr = 1.14f; kg = 1.08f; kb = 0.95f;
            }
            else
            {
                const float edgeL = std::exp (-x / 45.0f), edgeR = std::exp (-((float) StandelEditor::baseW - x) / 45.0f);
                const float L = 0.95f + 1.2f * edgeL + 0.4f * edgeR;
                kr = L * 1.06f; kg = L * 1.01f; kb = L * 0.90f;
            }
            const auto c = bd.getPixelColour (px, py);
            bd.setPixelColour (px, py, Colour (rgb (c.getRed() * kr, c.getGreen() * kg, c.getBlue() * kb)));
        }
    }
}

} // namespace standel_ui

// ================================================================ editor
using namespace standel_ui;

StandelEditor::StandelEditor (StandelProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);

    auto setupKnob = [this] (Knob& k, const String& id, const String& name)
    {
        k.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k.setRotaryParameters (lay::rotStart, lay::rotEnd, true);
        k.setPopupDisplayEnabled (true, false, this);
        k.setMouseDragSensitivity (220);
        k.setVelocityBasedMode (false);
        k.setScrollWheelEnabled (true);
        k.setTitle (name);
        k.setName (name);
        k.setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (k);
        sliderAtt.push_back (std::make_unique<SA> (proc.apvts, id, k));
        if (auto* prm = proc.apvts.getParameter (id))
            k.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    };
    setupKnob (volume, "volume1", "Volume");
    setupKnob (treble, "treble", "Treble");
    setupKnob (bass, "bass", "Bass");
    setupKnob (contour, "contour", "Contour");
    setupKnob (hiCut, "hiCut", "Hi Cut");
    setupKnob (inGain, "inGain", "Input level");
    setupKnob (outGain, "outGain", "Output level");
    setupKnob (quality, "quality", "Oversampling");
    for (auto* k : { &volume, &treble, &bass, &contour, &hiCut })
        k->formatter = [] (double v) { return String (v, 1); };
    for (auto* k : { &inGain, &outGain })
        k->formatter = [] (double v) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; };
    quality.setRotaryParameters (MathConstants<float>::twoPi - 0.9f, MathConstants<float>::twoPi + 0.9f, true);
    quality.setMouseDragSensitivity (80);
    quality.formatter = [] (double v) { const int q = (int) std::round (v); return String (1 << q) + "x oversampling"; };

    auto setupToggle = [this] (Toggle& t, const String& id, const String& name)
    {
        t.setTitle (name);
        t.setButtonText (name);
        t.setClickingTogglesState (true);
        t.setMouseCursor (MouseCursor::PointingHandCursor);
        addAndMakeVisible (t);
        buttonAtt.push_back (std::make_unique<BA> (proc.apvts, id, t));
    };
    setupToggle (power, "power", "Power");
    setupToggle (load, "load", "Load: D130 (up) / 8 ohm (down)");
    power.setTooltip ("Power: off bypasses the amp");

    setResizable (true, true);
    const double ratio = (double) baseW / (double) baseH;
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (ratio);
        c->setSizeLimits (600, (int) (600 / ratio), 1800, (int) (1800 / ratio));
    }
    setSize (960, (int) std::round (960 / ratio));
}

StandelEditor::~StandelEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void StandelEditor::timerCallback()
{
    stopTimer();
    needsRender = true;
    repaint();
}

void StandelEditor::paint (Graphics& g)
{
    const float physical = g.getInternalContext().getPhysicalPixelScaleFactor();
    const float s = (float) getWidth() / (float) baseW * physical;
    const bool sizeChanged = std::abs (s - backgroundScale) > 0.001f;
    if (background.isNull() || (needsRender && sizeChanged))
    {
        const int W = jmax (1, (int) std::round ((float) baseW * s)), H = jmax (1, (int) std::round ((float) baseH * s));
        Image img (Image::RGB, W, H, true);
        paintTextures (img, s);
        {
        Graphics bg (img);
        bg.addTransform (AffineTransform::scale (s));
        drawTrimShadows (bg);
        drawTray (bg, s);
        drawSilkscreen (bg);
        drawInputJack (bg);
        drawTrimScrews (bg);
        drawHandle (bg);
        drawUtilityPlate (bg, lay::plateL, true);
        drawUtilityPlate (bg, lay::plateR, false);
        }
        applyLighting (img, s);
        background = img;
        backgroundScale = s;
    }
    else if (sizeChanged && ! isTimerRunning())
    {
        startTimer (150);   // re-render at full resolution once resizing settles
    }
    needsRender = false;
    g.drawImage (background, getLocalBounds().toFloat(), RectanglePlacement::stretchToFit);
}

void StandelEditor::resized()
{
    const float k = (float) getWidth() / (float) baseW;
    auto place = [k] (Component& c, Point<float> centre, float size)
    {
        c.setBounds (Rectangle<float> (size * k, size * k).withCentre (centre * k).toNearestInt());
    };
    for (int i = 0; i < 5; ++i)
    {
        Knob* knobs[] = { &volume, &treble, &bass, &contour, &hiCut };
        place (*knobs[i], { lay::knobX[i], lay::knobY }, lay::knobSize);
    }
    place (power, lay::power + Point<float> (0, 4), 78.0f);
    place (inGain, lay::inKnob, 56.0f);
    place (outGain, lay::outKnob, 56.0f);
    place (quality, lay::qualKnob, 46.0f);
    place (load, lay::loadSw, 70.0f);
    if (background.isValid()) startTimer (150);
}
