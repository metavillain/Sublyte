// IconBuilder: draws Sublyte's icon and writes
//   <out>/icon.png        1024 px, the detailed icon (CMake ICON_BIG: the Mac .icns, large Windows sizes)
//   <out>/icon-small.png  128 px, the simple icon   (CMake ICON_SMALL: small Windows sizes)
//   <out>/Sublyte.ico     16..256 px, each size drawn at that size
//   <out>/android/res     Android's adaptive icon: the tile as a background layer
//                         that fills the launcher's shape, the loop as the layer
//                         on top (rules.md "Phones and tablets")
// Run by bin\check.ps1 -Icon; its output is committed.
//
// The look (rules.md "Look" and "App icon"): the night-blue tile of the app,
// a soft lavender glow, and the loop as a ring of moonlight that brightens
// towards a glowing dot, the playhead going round.
//
// Every pixel is computed directly, 4x4 supersampled, so edges stay smooth
// and the ring's glow can fade around the circle (which a path cannot).

#include <juce_graphics/juce_graphics.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

namespace
{
constexpr double pi = 3.14159265358979323846;

struct Rgb { double r = 0, g = 0, b = 0; };
Rgb hex (uint32_t c) { return { ((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0 }; }
Rgb mix (Rgb a, Rgb b, double t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
Rgb add (Rgb a, Rgb b, double k) { return { a.r + b.r * k, a.g + b.g * k, a.b + b.b * k }; }

// The app's own colours (src/plugin/Theme.h).
const Rgb tileTop = hex (0x1d2850), tileBottom = hex (0x0b1020);
const Rgb moonlight = hex (0xa8bdf5), lavender = hex (0xbcaaf2), starlight = hex (0xe3e8f4);

struct Style
{
    double margin, corner, ring, thickness, glow;
    bool stars;
};
const Style detailed { 0.065, 0.225, 0.29, 0.062, 0.30, true };
const Style simple   { 0.02,  0.2,   0.28, 0.12,  0.22, false };

// Signed distance to a rounded square centred at 0.5, 0.5 (negative inside).
double tileDistance (double x, double y, const Style& s)
{
    const double half = 0.5 - s.margin, r = (1.0 - 2.0 * s.margin) * s.corner;
    const double qx = std::abs (x - 0.5) - (half - r), qy = std::abs (y - 0.5) - (half - r);
    const double ox = std::max (qx, 0.0), oy = std::max (qy, 0.0);
    return std::sqrt (ox * ox + oy * oy) + std::min (std::max (qx, qy), 0.0) - r;
}

// One sample: the colour and how much of the tile covers it. x, y in 0..1.
// fullBleed: the tile has no edge (Android's background layer); withLoop: false
// for the tile alone, without the ring and the playhead.
Rgb shade (double x, double y, const Style& s, double& coverage, bool withLoop = true, bool fullBleed = false)
{
    coverage = fullBleed || tileDistance (x, y, s) <= 0.0 ? 1.0 : 0.0;
    const double size = 1.0 - 2.0 * s.margin;           // the tile's width
    const double u = (x - 0.5) / size, v = (y - 0.5) / size;   // -0.5..0.5 across the tile
    Rgb c = mix (tileTop, tileBottom, std::clamp (v + 0.5, 0.0, 1.0));

    // the soft glow behind the loop
    const double r = std::sqrt (u * u + v * v);
    c = add (c, lavender, s.glow * std::exp (-(r * r) / (0.30 * 0.30)));

    if (s.stars)
    {
        struct Star { double u, v, size, light; };
        static const Star stars[] = { { -0.33, -0.36, 0.010, 0.7 }, { 0.30, -0.38, 0.007, 0.5 }, { -0.38, 0.05, 0.006, 0.4 },
                                      { 0.39, 0.30, 0.008, 0.45 }, { -0.12, -0.42, 0.005, 0.35 }, { 0.40, -0.10, 0.005, 0.3 } };
        for (auto& st : stars)
        {
            const double d2 = (u - st.u) * (u - st.u) + (v - st.v) * (v - st.v);
            c = add (c, starlight, st.light * std::exp (-d2 / (st.size * st.size)));
        }
    }

    if (! withLoop) return { std::min (c.r, 1.0), std::min (c.g, 1.0), std::min (c.b, 1.0) };

    // the loop: angle clockwise from 12 o'clock; the playhead at half past one
    const double head = 0.25 * pi;
    double angle = std::atan2 (u, -v);
    if (angle < 0.0) angle += 2.0 * pi;
    double behind = head - angle;
    while (behind < 0.0) behind += 2.0 * pi;
    // 1 at the playhead, fading to 0 all the way round behind it; just ahead
    // of it the light falls off quickly but smoothly (no hard edge).
    const double ahead = 2.0 * pi - behind;
    const double trail = std::max (1.0 - behind / (2.0 * pi), std::exp (-(ahead * ahead) / (0.12 * 0.12)));
    const double light = 0.16 + 0.84 * std::pow (trail, 2.2);
    const Rgb ringColour = trail < 0.6 ? mix (lavender, moonlight, trail / 0.6) : mix (moonlight, starlight, (trail - 0.6) / 0.4);

    const double d = std::abs (r - s.ring);
    if (d <= s.thickness * 0.5)
        c = mix (c, ringColour, light);
    c = add (c, ringColour, 0.35 * light * std::exp (-(d * d) / (s.thickness * s.thickness * 1.4)));

    // the playhead: a bright dot with a halo
    const double hu = s.ring * std::sin (head), hv = -s.ring * std::cos (head);
    const double hd = std::sqrt ((u - hu) * (u - hu) + (v - hv) * (v - hv));
    const double dot = s.thickness * 0.85;
    c = add (c, starlight, 0.45 * std::exp (-(hd * hd) / (dot * dot * 5.0)));
    if (hd <= dot) c = mix (c, { 1.0, 1.0, 1.0 }, 0.97);
    return { std::min (c.r, 1.0), std::min (c.g, 1.0), std::min (c.b, 1.0) };
}

juce::Image render (int px, const Style& s)
{
    juce::Image image (juce::Image::ARGB, px, px, true, juce::SoftwareImageType());
    constexpr int ss = 4;
    for (int y = 0; y < px; ++y)
        for (int x = 0; x < px; ++x)
        {
            Rgb sum;
            double alpha = 0.0;
            for (int j = 0; j < ss; ++j)
                for (int i = 0; i < ss; ++i)
                {
                    double cover = 0.0;
                    const Rgb c = shade ((x + (i + 0.5) / ss) / px, (y + (j + 0.5) / ss) / px, s, cover);
                    sum = add (sum, c, cover);
                    alpha += cover;
                }
            if (alpha <= 0.0) continue;
            auto channel = [] (double v) { return (juce::uint8) juce::jlimit (0, 255, (int) std::lround (v * 255.0)); };
            image.setPixelAt (x, y, juce::Colour (channel (sum.r / alpha), channel (sum.g / alpha), channel (sum.b / alpha),
                                                  channel (alpha / (ss * ss))));
        }
    return image;
}

// Android's adaptive icon, two 108 dp layers of which a launcher shows the middle
// 72 dp, cut to its own shape (a circle, a squircle...). The tile becomes the
// background, filling the shape to its edge; the loop the foreground. The
// foreground's colour and opacity are worked out so that, laid over the
// background, they give exactly the full icon.
void renderAndroidLayers (int px, juce::Image& background, juce::Image& foreground)
{
    Style s = detailed;
    s.margin = (108.0 - 72.0) / 2.0 / 108.0;   // the tile is the 72 dp a launcher shows
    background = juce::Image (juce::Image::RGB, px, px, true, juce::SoftwareImageType());
    foreground = juce::Image (juce::Image::ARGB, px, px, true, juce::SoftwareImageType());
    constexpr int ss = 4;
    auto channel = [] (double v) { return (juce::uint8) juce::jlimit (0, 255, (int) std::lround (v * 255.0)); };
    for (int y = 0; y < px; ++y)
        for (int x = 0; x < px; ++x)
        {
            Rgb tile, full;
            double cover = 0.0;
            for (int j = 0; j < ss; ++j)
                for (int i = 0; i < ss; ++i)
                {
                    const double u = (x + (i + 0.5) / ss) / px, v = (y + (j + 0.5) / ss) / px;
                    tile = add (tile, shade (u, v, s, cover, false, true), 1.0 / (ss * ss));
                    full = add (full, shade (u, v, s, cover, true, true), 1.0 / (ss * ss));
                }
            background.setPixelAt (x, y, juce::Colour (channel (tile.r), channel (tile.g), channel (tile.b)));

            // the least opacity a colour in 0..1 needs to turn the tile into the full icon
            double alpha = 0.0;
            for (auto [b, c] : { std::pair { tile.r, full.r }, std::pair { tile.g, full.g }, std::pair { tile.b, full.b } })
            {
                if (c > b + 1e-9) alpha = std::max (alpha, (c - b) / std::max (1e-9, 1.0 - b));
                if (c < b - 1e-9) alpha = std::max (alpha, (b - c) / std::max (1e-9, b));
            }
            alpha = std::min (alpha, 1.0);
            if (alpha < 0.5 / 255.0) continue;
            auto over = [alpha] (double b, double c) { return std::clamp (b + (c - b) / alpha, 0.0, 1.0); };
            foreground.setPixelAt (x, y, juce::Colour (channel (over (tile.r, full.r)), channel (over (tile.g, full.g)),
                                                       channel (over (tile.b, full.b)), channel (alpha)));
        }
}

juce::MemoryBlock png (const juce::Image& image)
{
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream (image, out);
    return out.getMemoryBlock();
}

bool writeFile (const juce::File& file, const juce::MemoryBlock& data)
{
    file.deleteFile();
    file.getParentDirectory().createDirectory();
    const bool ok = file.replaceWithData (data.getData(), data.getSize());
    std::cout << (ok ? "  wrote " : "  FAILED ") << file.getFullPathName() << " (" << data.getSize() << " bytes)\n";
    return ok;
}

// A classic .ico image: a 32-bit bitmap with alpha, bottom row first, then an
// empty 1-bit mask. Every Windows tool reads these; PNG is used only at 256 px.
juce::MemoryBlock bitmap (const juce::Image& image)
{
    const int w = image.getWidth(), h = image.getHeight();
    const int maskRow = ((w + 31) / 32) * 4;
    juce::MemoryOutputStream out;
    out.writeInt (40);              // BITMAPINFOHEADER size
    out.writeInt (w);
    out.writeInt (h * 2);           // the image and its mask
    out.writeShort (1);             // planes
    out.writeShort (32);            // bits per pixel
    out.writeInt (0);               // no compression
    out.writeInt (w * h * 4 + maskRow * h);
    out.writeInt (0); out.writeInt (0); out.writeInt (0); out.writeInt (0);
    for (int y = h - 1; y >= 0; --y)
        for (int x = 0; x < w; ++x)
        {
            const auto c = image.getPixelAt (x, y);
            out.writeByte ((char) c.getBlue());
            out.writeByte ((char) c.getGreen());
            out.writeByte ((char) c.getRed());
            out.writeByte ((char) c.getAlpha());
        }
    for (int i = 0; i < maskRow * h; ++i) out.writeByte (0);
    return out.getMemoryBlock();
}

juce::MemoryBlock ico (const std::vector<std::pair<int, juce::MemoryBlock>>& images)
{
    juce::MemoryOutputStream out;
    out.writeShort (0);                        // reserved
    out.writeShort (1);                        // 1 = icon
    out.writeShort ((short) images.size());
    int offset = 6 + 16 * (int) images.size();
    for (auto& [size, data] : images)
    {
        out.writeByte ((char) (size >= 256 ? 0 : size));   // width (0 = 256)
        out.writeByte ((char) (size >= 256 ? 0 : size));   // height
        out.writeByte (0);                                 // no palette
        out.writeByte (0);                                 // reserved
        out.writeShort (1);                                // colour planes
        out.writeShort (32);                               // bits per pixel
        out.writeInt ((int) data.getSize());
        out.writeInt (offset);
        offset += (int) data.getSize();
    }
    for (auto& [size, data] : images) out.write (data.getData(), data.getSize());
    return out.getMemoryBlock();
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cout << "usage: IconBuilder <output folder>\n";
        return 100;
    }
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    dir.createDirectory();

    bool ok = writeFile (dir.getChildFile ("icon.png"), png (render (1024, detailed)));
    ok = writeFile (dir.getChildFile ("icon-small.png"), png (render (128, simple))) && ok;

    std::vector<std::pair<int, juce::MemoryBlock>> sizes;
    for (int size : { 16, 20, 24, 32, 40, 48, 64, 128, 256 })
    {
        const auto image = render (size, size <= 64 ? simple : detailed);
        sizes.emplace_back (size, size >= 256 ? png (image) : bitmap (image));
    }
    ok = writeFile (dir.getChildFile ("Sublyte.ico"), ico (sizes)) && ok;

    // Android: the layers at 432 px (108 dp at the highest density), and the
    // icon that puts them together (Android 8+; Android 13+ also tints the loop
    // alone for themed icons). The Projucer's own icon.png stays for Android 7.
    const auto res = dir.getChildFile ("android/res");
    juce::Image background, foreground;
    renderAndroidLayers (432, background, foreground);
    ok = writeFile (res.getChildFile ("drawable-nodpi/sublyte_icon_background.png"), png (background)) && ok;
    ok = writeFile (res.getChildFile ("drawable-nodpi/sublyte_icon_foreground.png"), png (foreground)) && ok;
    auto adaptive = [] (bool themed)
    {
        juce::String xml;
        xml << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
            << "<!-- Written by tools/IconBuilder.cpp -->\n"
            << "<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\">\n"
            << "    <background android:drawable=\"@drawable/sublyte_icon_background\"/>\n"
            << "    <foreground android:drawable=\"@drawable/sublyte_icon_foreground\"/>\n";
        if (themed) xml << "    <monochrome android:drawable=\"@drawable/sublyte_icon_foreground\"/>\n";
        xml << "</adaptive-icon>\n";
        juce::MemoryBlock block;
        block.append (xml.toRawUTF8(), xml.getNumBytesAsUTF8());
        return block;
    };
    // named "icon", as the Projucer's manifest calls the app's icon
    ok = writeFile (res.getChildFile ("drawable-anydpi-v26/icon.xml"), adaptive (false)) && ok;
    ok = writeFile (res.getChildFile ("drawable-anydpi-v33/icon.xml"), adaptive (true)) && ok;
    std::cout << (ok ? "icon: 7 files written" : "icon: FAILED") << "\n";
    return ok ? 0 : 1;
}
