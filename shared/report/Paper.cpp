#include "Report.h"
#include <BinaryData.h>
#include <map>
#include <set>

// A small PDF writer: pages, embedded typefaces, lines and filled shapes

namespace
{
struct Face
{
    const juce::uint8* data;
    int size;
    double em = 1000, up = 900, down = -200;
    std::vector<int> wide;
    std::map<juce::juce_wchar, int> glyphs;
    std::map<int, juce::juce_wchar> used;

    Face (const char* d, int n) : data ((const juce::uint8*) d), size (n)
    {
        const int head = table ("head"), across = table ("hhea"), widths = table ("hmtx"), map = table ("cmap"), limits = table ("maxp");
        em = two (head + 18);
        up = near (across + 4) * 1000 / em;
        down = near (across + 6) * 1000 / em;
        const int each = two (across + 34), all = two (limits + 4);
        for (int i = 0; i < all; ++i) wide.push_back (juce::roundToInt (two (widths + 4 * juce::jmin (i, each - 1)) * 1000 / em));
        for (int i = 0; i < two (map + 2); ++i)
        {
            const int at = map + (int) four (map + 8 + 8 * i);
            if (two (at) != 4) continue;
            const int half = two (at + 6) / 2;
            for (int s = 0; s < half; ++s)
            {
                const int last = two (at + 14 + 2 * s), first = two (at + 16 + 2 * half + 2 * s), delta = two (at + 16 + 4 * half + 2 * s), spot = at + 16 + 6 * half + 2 * s, reach = two (spot);
                for (int c = first; c <= last && c != 0xffff; ++c)
                {
                    int g = reach == 0 ? c : two (spot + reach + 2 * (c - first));
                    if (g != 0) g = (g + delta) & 0xffff;
                    if (g != 0) glyphs[(juce::juce_wchar) c] = g;
                }
            }
            break;
        }
    }

    int two (int at) const { return at >= 0 && at + 1 < size ? data[at] << 8 | data[at + 1] : 0; }
    int near (int at) const { return (juce::int16) two (at); }
    juce::uint32 four (int at) const { return (juce::uint32) two (at) << 16 | (juce::uint32) two (at + 2); }
    int table (const char* tag) const
    {
        for (int i = 0; i < two (4); ++i)
            if (std::memcmp (data + 12 + 16 * i, tag, 4) == 0) return (int) four (12 + 16 * i + 8);
        return 0;
    }
    int glyph (juce::juce_wchar c) const
    {
        if (const auto g = glyphs.find (c); g != glyphs.end()) return g->second;
        const auto g = glyphs.find ('?');
        return g != glyphs.end() ? g->second : 0;
    }
    double width (const juce::String& s, double points) const
    {
        double sum = 0;
        for (int i = 0; i < s.length(); ++i) sum += wide[(size_t) glyph (s[i])];
        return sum * points / 1000;
    }
    juce::String hex (const juce::String& s)
    {
        juce::String out;
        for (int i = 0; i < s.length(); ++i)
        {
            const int g = glyph (s[i]);
            used.emplace (g, glyphs.count (s[i]) > 0 ? s[i] : (juce::juce_wchar) '?');
            out += juce::String::toHexString (g).paddedLeft ('0', 4);
        }
        return out;
    }
};

enum Weight { light, medium, bold };

juce::String n (double v) { return juce::String (v, 2); }

juce::String signs (const juce::String& s)
{
    juce::String out;
    for (int i = 0; i < s.length(); ++i) out += juce::String::charToString (s[i] == '-' && juce::CharacterFunctions::isDigit (s[i + 1]) && (i == 0 || s[i - 1] == ' ') ? (juce::juce_wchar) 0x2212 : s[i]);
    return out;
}

class Paper : public Sheet
{
public:
    double wide, high, margin = 46, scale = 1, x0 = 0, y0 = 0;
    std::vector<juce::String> pages;
    std::vector<Face> faces { { BinaryData::FigtreeLight_ttf, BinaryData::FigtreeLight_ttfSize }, { BinaryData::FigtreeMedium_ttf, BinaryData::FigtreeMedium_ttfSize }, { BinaryData::FigtreeSemiBold_ttf, BinaryData::FigtreeSemiBold_ttfSize } };

    explicit Paper (bool letter) : wide (letter ? 612 : 595.28), high (letter ? 792 : 841.89) { turn(); }
    double inside() const { return wide - 2 * margin; }
    void turn() { finish(); now << "1 j\n"; }
    void finish() { if (now.getDataSize() > 0) pages.push_back (now.toString()); now.reset(); }

    // Points from the top left corner of the page

    void place (double x, double y, double s) { x0 = x; y0 = y; scale = s; }
    void plain() { place (0, 0, 1); }
    double write (double x, double y, const juce::String& s, double size, Weight w = medium, Ink i = Ink::ink, Side side = left)
    {
        auto& f = faces[(size_t) w];
        const double long_ = f.width (s, size), at = side == left ? x : side == middle ? x - long_ / 2 : x - long_;
        now << "BT " << fill (i) << "/F" << (int) w << " " << n (size) << " Tf " << n (at) << " " << n (high - y) << " Td <" << f.hex (s) << "> Tj ET\n";
        return long_;
    }
    double wrap (double x, double y, double limit, const juce::String& s, double size, double step, Weight w, Ink i)
    {
        juce::String part;
        for (const auto& word : juce::StringArray::fromTokens (s, " ", ""))
        {
            if (part.isNotEmpty() && faces[(size_t) w].width (part + " " + word, size) > limit) { write (x, y, part, size, w, i); y += step; part = {}; }
            part += (part.isEmpty() ? "" : " ") + word;
        }
        if (part.isNotEmpty()) { write (x, y, part, size, w, i); y += step; }
        return y;
    }
    juce::String fit (const juce::String& s, double limit, double size, Weight w) const
    {
        if (faces[(size_t) w].width (s, size) <= limit) return s;
        auto part = s;
        while (part.isNotEmpty() && faces[(size_t) w].width (part + "...", size) > limit) part = part.dropLastCharacters (1);
        return part.trimEnd() + "...";
    }

    void line (double x1, double y1, double x2, double y2, Ink i, double width, bool dashed) override { now << stroke (i) << n (width * scale) << " w " << (dashed ? "[" + n (6 * scale) + " " + n (4 * scale) + "] 0 d " : juce::String()) << at (x1, y1) << "m " << at (x2, y2) << "l S" << (dashed ? " [] 0 d\n" : "\n"); }
    void box (double x, double y, double w, double h, Ink i, double alpha, double round) override
    {
        const double r = juce::jmin (round, w / 2, h / 2), k = r * 0.448;
        begin (alpha);
        now << fill (i);
        if (r <= 0) now << at (x, y) << "m " << at (x + w, y) << "l " << at (x + w, y + h) << "l " << at (x, y + h) << "l h f\n";
        else now << at (x + r, y) << "m " << at (x + w - r, y) << "l " << bend (x + w - k, y, x + w, y + k, x + w, y + r) << at (x + w, y + h - r) << "l " << bend (x + w, y + h - k, x + w - k, y + h, x + w - r, y + h) << at (x + r, y + h) << "l " << bend (x + k, y + h, x, y + h - k, x, y + h - r) << at (x, y + r) << "l " << bend (x, y + k, x + k, y, x + r, y) << "h f\n";
        end (alpha);
    }
    void shape (const Points& p, Ink i, double alpha) override
    {
        if (p.empty()) return;
        begin (alpha);
        now << fill (i);
        trace (p);
        now << "h f\n";
        end (alpha);
    }
    void path (const Points& p, Ink i, double width) override
    {
        if (p.empty()) return;
        now << stroke (i) << n (width * scale) << " w ";
        trace (p);
        now << "S\n";
    }
    void dot (double x, double y, double r, Ink i) override
    {
        for (const auto& [size, tint] : { std::pair { r + 2, Ink::card }, { r, i } })
        {
            const double k = size * 0.5523;
            now << fill (tint) << at (x + size, y) << "m " << bend (x + size, y + k, x + k, y + size, x, y + size) << bend (x - k, y + size, x - size, y + k, x - size, y) << bend (x - size, y - k, x - k, y - size, x, y - size) << bend (x + k, y - size, x + size, y - k, x + size, y) << "f\n";
        }
    }
    void words (double x, double y, const juce::String& s, Ink i, Side side, double size) override
    {
        const double px = x0 + scale * x, py = y0 + scale * y;
        write (px, py, signs (s), size * scale, medium, i, side);
    }
    void lozenge (double x, double y, double r, juce::uint32 rgb) { now << colour (rgb) << "rg " << at (x, y - r) << "m " << at (x + r, y) << "l " << at (x, y + r) << "l " << at (x - r, y) << "l h f\n"; }

    double key (double y, const Key& marks)
    {
        double x = margin;
        plain();
        for (const auto& m : marks)
        {
            const double room = m.kind == Mark::spot ? 9 : 16, long_ = room + faces[medium].width (m.name, 7.5) + 11;
            if (x > margin && x + long_ - 11 > wide - margin) { x = margin; y += 11; }
            const double c = y - 2.6;
            if (m.kind == Mark::spot) dot (x + 2.5, c, 2.4, m.ink);
            else if (m.kind == Mark::area) box (x, c - 3, 12, 6, m.ink, 0.35, 1);
            else if (m.kind == Mark::pale) box (x, c - 1, 12, 2, m.ink, 0.4, 1);
            else if (m.kind == Mark::dash) { now << "[2.5 2] 0 d "; line (x, c, x + 12, c, m.ink, 0.9, false); now << "[] 0 d\n"; }
            else line (x, c, x + 12, c, m.ink, m.kind == Mark::thin ? 0.8 : 1.6, false);
            write (x + room, y, m.name, 7.5, medium, Ink::soft);
            x += long_;
        }
        return y + 11;
    }

    juce::MemoryBlock file (const juce::String& title, const juce::String& maker);

private:
    static constexpr double alphas[] { 0.14, 0.16, 0.35, 0.4, 0.8 };
    juce::MemoryOutputStream now;

    static juce::String colour (juce::uint32 c) { return n ((c >> 16 & 255) / 255.0) + " " + n ((c >> 8 & 255) / 255.0) + " " + n ((c & 255) / 255.0) + " "; }
    static juce::String tint (Ink i)
    {
        constexpr juce::uint32 all[(size_t) Ink::inks] { 0xffffff, 0xffffff, 0xdfe0ea, 0x191b2b, 0x575b78, 0x6a3fd1, 0xc4760f, 0xa9adc6, 0x0f8f62 };
        return colour (all[(size_t) i]);
    }
    static juce::String fill (Ink i) { return tint (i) + "rg "; }
    static juce::String stroke (Ink i) { return tint (i) + "RG "; }
    juce::String at (double x, double y) const { return n (x0 + scale * x) + " " + n (high - y0 - scale * y) + " "; }
    juce::String bend (double a, double b, double c, double d, double e, double f) const { return at (a, b) + at (c, d) + at (e, f) + "c "; }
    void trace (const Points& p) { for (size_t i = 0; i < p.size(); ++i) now << at (p[i].x, p[i].y) << (i == 0 ? "m " : "l "); }
    void begin (double alpha)
    {
        if (alpha >= 1) return;
        int k = 0;
        for (int i = 0; i < (int) std::size (alphas); ++i) if (std::abs (alphas[i] - alpha) < std::abs (alphas[k] - alpha)) k = i;
        now << "q /G" << k << " gs ";
    }
    void end (double alpha) { if (alpha < 1) now << "Q\n"; }
};

juce::String unicode (const juce::String& s)
{
    juce::String out;
    const auto text = s.toUTF16();
    for (auto* p = text.getAddress(); *p != 0; ++p) out += juce::String::toHexString ((int) (juce::uint16) *p).paddedLeft ('0', 4);
    return out;
}

juce::MemoryBlock Paper::file (const juce::String& title, const juce::String& maker)
{
    juce::MemoryOutputStream out;
    std::vector<juce::int64> places;
    const auto open = [&] { places.push_back (out.getPosition()); out << (int) places.size() << " 0 obj\n"; return (int) places.size(); };
    const auto stream = [&] (const void* data, size_t size, const juce::String& more = {})
    {
        juce::MemoryOutputStream tight;
        { juce::GZIPCompressorOutputStream zip (tight, 9); zip.write (data, size); }
        const int id = open();
        out << "<</Length " << (juce::int64) tight.getDataSize() << "/Filter/FlateDecode" << more << ">>\nstream\n";
        out.write (tight.getData(), tight.getDataSize());
        out << "\nendstream\nendobj\n";
        return id;
    };
    const auto text = [&] (const juce::String& s) { return stream (s.toRawUTF8(), s.getNumBytesAsUTF8()); };
    out << "%PDF-1.7\n%\xe2\xe3\xcf\xd3\n";
    std::array<int, 3> fonts {};
    const char* called[] { "Figtree-Light", "Figtree-Medium", "Figtree-SemiBold" };
    for (size_t k = 0; k < faces.size(); ++k)
    {
        auto& f = faces[k];
        const int data = stream (f.data, (size_t) f.size, "/Length1 " + juce::String (f.size));
        const int about = open();
        out << "<</Type/FontDescriptor/FontName/" << called[k] << "/Flags 4/FontBBox[-300 -300 1300 1100]/ItalicAngle 0/Ascent " << n (f.up) << "/Descent " << n (f.down) << "/CapHeight 700/StemV 80/FontFile2 " << data << " 0 R>>\nendobj\n";
        const int inner = open();
        out << "<</Type/Font/Subtype/CIDFontType2/BaseFont/" << called[k] << "/CIDSystemInfo<</Registry(Adobe)/Ordering(Identity)/Supplement 0>>/FontDescriptor " << about << " 0 R/CIDToGIDMap/Identity/W[0[";
        for (int w : f.wide) out << w << " ";
        out << "]]>>\nendobj\n";
        juce::String map = "/CIDInit /ProcSet findresource begin 12 dict begin begincmap /CIDSystemInfo <</Registry(Adobe)/Ordering(UCS)/Supplement 0>> def /CMapName /U def /CMapType 2 def 1 begincodespacerange <0000> <FFFF> endcodespacerange\n";
        std::vector<std::pair<int, juce::juce_wchar>> list (f.used.begin(), f.used.end());
        for (size_t i = 0; i < list.size(); i += 100)
        {
            const size_t end = std::min (list.size(), i + 100);
            map << (int) (end - i) << " beginbfchar\n";
            for (size_t j = i; j < end; ++j) map << "<" << juce::String::toHexString (list[j].first).paddedLeft ('0', 4) << "> <" << unicode (juce::String::charToString (list[j].second)) << ">\n";
            map << "endbfchar\n";
        }
        const int back = text (map + "endcmap CMapName currentdict /CMap defineresource pop end end");
        fonts[k] = open();
        out << "<</Type/Font/Subtype/Type0/BaseFont/" << called[k] << "/Encoding/Identity-H/DescendantFonts[" << inner << " 0 R]/ToUnicode " << back << " 0 R>>\nendobj\n";
    }
    std::vector<int> contents;
    for (const auto& p : pages) contents.push_back (text (p));
    const int tree = (int) (places.size() + contents.size()) + 1;
    juce::String kids;
    for (int c : contents)
    {
        kids << open() << " 0 R ";
        out << "<</Type/Page/Parent " << tree << " 0 R/MediaBox[0 0 " << n (wide) << " " << n (high) << "]/Contents " << c << " 0 R/Resources<</Font<<";
        for (int k = 0; k < 3; ++k) out << "/F" << k << " " << fonts[(size_t) k] << " 0 R";
        out << ">>/ExtGState<<";
        for (int k = 0; k < (int) std::size (alphas); ++k) out << "/G" << k << "<</ca " << n (alphas[k]) << ">>";
        out << ">>>>>>\nendobj\n";
    }
    open();
    out << "<</Type/Pages/Count " << (int) contents.size() << "/Kids[" << kids << "]>>\nendobj\n";
    const int root = open();
    out << "<</Type/Catalog/Pages " << tree << " 0 R/Lang(en)/ViewerPreferences<</DisplayDocTitle true>>>>\nendobj\n";
    const int info = open();
    out << "<</Title<FEFF" << unicode (title) << ">/Creator(" << maker << ")/CreationDate(D:" << juce::Time::getCurrentTime().formatted ("%Y%m%d%H%M%S") << ")>>\nendobj\n";
    const auto table = out.getPosition();
    out << "xref\n0 " << (int) places.size() + 1 << "\n0000000000 65535 f \n";
    for (auto p : places) out << juce::String (p).paddedLeft ('0', 10) << " 00000 n \n";
    out << "trailer\n<</Size " << (int) places.size() + 1 << "/Root " << root << " 0 R/Info " << info << " 0 R>>\nstartxref\n" << table << "\n%%EOF\n";
    return out.getMemoryBlock();
}
}

juce::MemoryBlock Paperwork::asPdf() const
{
    Paper p (letter);
    const double left = p.margin, right = p.wide - p.margin, scale = p.inside() / 1000, foot = p.high - 52;
    const auto say = [&] (double y, const Say& s, double size, double step, Weight w, Ink i) { return p.wrap (left, y, p.inside(), signs ((compares && s.views.isNotEmpty() ? s.views + " " : juce::String()) + s.facts), size, step, w, i); };

    // Heading

    const juce::uint32 panes[] { 0xf4b13f, 0xf2587f, 0xa574ff, 0x4c9dff };
    for (int k = 0; k < 4; ++k) p.lozenge (left + 17 + 8.6 * std::sin (k * juce::MathConstants<double>::halfPi), p.margin + 17 - 8.6 * std::cos (k * juce::MathConstants<double>::halfPi), 6.6, panes[k]);
    p.write (left + 46, p.margin + 19, p.fit (title, p.inside() - 46, 22, light), 22, light);
    p.write (left + 46, p.margin + 33, details(), 8.5, medium, Ink::soft);
    double y = say (p.margin + 62, lead(), 12, 17, light, Ink::ink) + 14;

    if (pieces.size() > 1)
    {
        const double ends[] { 0, 0.42, 0.53, 0.61, 0.71, 0.81, 0.91, 1 };
        const auto head = [&]
        {
            for (int i = 0; i < headings().size(); ++i)
            {
                const double x = i == 0 ? left : left + p.inside() * ends[i];
                p.write (x, y, headings()[i], 8, medium, Ink::soft, i == 0 ? Sheet::left : Sheet::right);
                p.write (x, y + 9.5, units()[i], 7, medium, Ink::soft, i == 0 ? Sheet::left : Sheet::right);
            }
            p.line (left, y + 15, right, y + 15, Ink::line, 0.6, false);
            y += 28;
        };
        const auto cells = [&] (const juce::StringArray& c, Weight w)
        {
            p.write (left, y, p.fit (c[0], p.inside() * 0.33, 9.5, w), 9.5, w);
            for (int i = 1; i < c.size(); ++i) p.write (left + p.inside() * ends[i], y, signs (c[i]), 9.5, w, Ink::ink, Sheet::right);
        };
        p.write (left, y, "All pieces", 13, bold);
        y += 20;
        head();
        for (const auto& piece : pieces)
        {
            if (y > foot - 24) { p.turn(); y = p.margin + 10; head(); }
            cells (row (piece), medium);
            p.line (left, y + 6, right, y + 6, Ink::line, 0.6, false);
            y += 18;
        }
        cells (sum(), bold);
        y += 34;
        for (size_t from = 0; from < pieces.size();)
        {
            const auto room = [&] { return (int) ((foot - y - 60) / (30 * scale)); };
            const int rest = (int) (pieces.size() - from);
            if (room() < juce::jmin (rest, 4)) { p.turn(); y = p.margin + 10; }
            const size_t to = from + (size_t) juce::jlimit (1, rest, room());
            p.write (left, y, "Side by side, in LUFS", 9.5, bold);
            y += 12;
            p.place (left, y, scale);
            const auto key = charts::overview (p, *this, from, to);
            y = p.key (y + scale * charts::overviewHeight ((int) (to - from)) + 8, key) + 20;
            from = to;
        }
    }

    // One page for each piece

    for (const auto& piece : pieces)
    {
        const bool alone = pieces.size() == 1;
        if (! alone)
        {
            p.turn();
            y = p.margin + 14;
            p.write (left, y, p.fit (piece.name, p.inside(), 16, bold), 16, bold);
            y = say (y + 16, about (piece), 9.5, 13, medium, Ink::soft) + 8;
        }
        if (! sounds (piece)) continue;
        double x = left;
        for (const auto& f : facts (piece))
        {
            const auto value = signs (f.value);
            const double number = p.faces[bold].width (value, 14), wide = juce::jmax (p.faces[medium].width (f.name, 8), number + 3 + p.faces[medium].width (f.unit, 7.5));
            if (x > left && x + wide > right) { x = left; y += 34; }
            p.write (x, y, f.name, 8, medium, Ink::soft);
            p.write (x, y + 15, value, 14, bold);
            p.write (x + number + 3, y + 15, f.unit, 7.5, medium, Ink::soft);
            x += wide + 18;
        }
        y += 30;
        const auto draw = [&] (double height, auto&& chart)
        {
            if (y + scale * height + 20 > foot) { p.turn(); y = p.margin + 10; }
            p.place (left, y, scale);
            const auto key = chart();
            y = p.key (y + scale * height + 8, key) + 16;
        };
        draw (charts::courseHeight (piece), [&] { return charts::course (p, piece, *this); });
        if (! piece.picture.ready) continue;
        if (y + scale * charts::balanceHeight + 44 > foot) { p.turn(); y = p.margin + 10; }
        p.write (left, y, "Balance", 11, bold);
        y += 10;
        draw (charts::balanceHeight, [&] { return charts::balance (p, piece, *this); });
    }
    if (y + 50 > foot) { p.turn(); y = p.margin + 10; }
    p.plain();
    if (compares) y = p.wrap (left, y, p.inside(), signs (notes (true)), 7.5, 10.5, medium, Ink::soft) + 3;
    p.wrap (left, y, p.inside(), signs (notes (false)), 7.5, 10.5, medium, Ink::soft);
    p.finish();

    // Page numbers

    const int count = (int) p.pages.size();
    auto pages = std::exchange (p.pages, {});
    for (int k = 0; k < count; ++k)
    {
        p.write (left, p.high - 28, p.fit (title, p.inside() - 60, 7.5, medium), 7.5, medium, Ink::soft);
        p.write (right, p.high - 28, juce::String (k + 1) + " of " + juce::String (count), 7.5, medium, Ink::soft, Sheet::right);
        p.finish();
        pages[(size_t) k] += std::exchange (p.pages, {}).front();
    }
    p.pages = std::move (pages);
    return p.file (title, maker);
}
