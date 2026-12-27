#pragma once
#include "Smart.h"
#include "Studio.h"

struct Zone
{
    float low = 0, high = 0, least = 0, most = 0, peak = 0, middle = 0;
    bool any = false, mine = false, alike = false, usual = false;
    bool chosen() const { return any && ! mine && ! usual; }
};

// What was measured, what it is compared with, and the three ways to write it down

class Paperwork
{
public:
    enum Kind { pdf, page, text, kinds };
    static constexpr const char* endings[kinds] { ".pdf", ".html", ".txt" };

    juce::String title, date = today();
    std::vector<Piece> pieces;
    Zone zone;
    openwork::eq::Target target;
    juce::String music, tone, maker = "Openwork Loudness and Balance Meter";
    bool compares = true;
    bool letter = juce::SystemStats::getUserRegion() == "US" || juce::SystemStats::getUserRegion() == "CA";

    bool write (Kind, const juce::File&) const;
    juce::MemoryBlock asPdf() const;
    juce::String asPage (bool passing = false) const;
    juce::File pass (const juce::File& folder) const;
    juce::String asText() const;
    static juce::String today();

    // Shared by all three

    struct Say { juce::String facts, views; };
    Say lead() const;
    Say about (const Piece&) const;
    juce::String usual() const { return zone.mine ? "Like your recordings" : "Usual for " + music; }
    juce::String details() const;
    juce::String notes (bool views) const;
    struct Fact { juce::String name, value, unit; };
    std::vector<Fact> facts (const Piece&) const;
    static bool sounds (const Piece& p) { return p.whole > -70; }
    juce::String kind() const { return music.endsWith ("music") || music == "speech" ? music : music + " music"; }
    static juce::StringArray headings();
    static juce::StringArray units();
    juce::StringArray row (const Piece&) const;
    juce::StringArray sum() const;
    float together() const;
};

// Charts are drawn once, 1000 units wide, on a page or on paper

enum class Ink { paper, card, line, ink, soft, recent, momentary, wave, goal, inks };

class Sheet
{
public:
    enum Side { left, middle, right };
    using Points = std::vector<juce::Point<double>>;
    virtual ~Sheet() = default;
    virtual void line (double x1, double y1, double x2, double y2, Ink, double width = 1, bool dashed = false) = 0;
    virtual void box (double x, double y, double w, double h, Ink, double alpha = 1, double round = 0) = 0;
    virtual void shape (const Points&, Ink, double alpha = 1) = 0;
    virtual void path (const Points&, Ink, double width) = 0;
    virtual void dot (double x, double y, double radius, Ink) = 0;
    virtual void words (double x, double y, const juce::String&, Ink = Ink::soft, Side = left, double size = 13) = 0;
    virtual void view (bool) {}
};

struct Mark { enum Kind { stroke, thin, dash, area, spot, pale } kind; Ink ink; juce::String name; bool view = false; };
using Key = std::vector<Mark>;

namespace charts
{
double courseHeight (const Piece&);
double courseFoot (const Piece&);
inline constexpr double left = 48, right = 868, top = -6, bottom = -54;
Key course (Sheet&, const Piece&, const Paperwork&);
double overviewHeight (int pieces);
Key overview (Sheet&, const Paperwork&, size_t from, size_t to);
inline constexpr double balanceHeight = 290;
Key balance (Sheet&, const Piece&, const Paperwork&);
}

juce::String decimal (double v, int places = 1);
juce::String clockTime (double seconds, bool fine = false);
