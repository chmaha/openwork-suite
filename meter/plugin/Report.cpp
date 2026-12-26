#include "Report.h"
#include <BinaryData.h>

using openwork::meter::ranges;

juce::String decimal (double v, int places)
{
    if (v <= -70) return "--";
    const double part = std::pow (10.0, -places) / 2;
    return juce::String (std::abs (v) < part ? 0.0 : v, places);
}

juce::String clockTime (double seconds, bool fine)
{
    const auto tenths = fine ? juce::roundToInt (seconds * 10) : 10 * juce::roundToInt (seconds);
    const int whole = tenths / 10, hours = whole / 3600, minutes = whole / 60 % 60;
    return (hours > 0 ? juce::String (hours) + ":" + juce::String (minutes).paddedLeft ('0', 2) : juce::String (minutes)) + ":" + juce::String (whole % 60).paddedLeft ('0', 2) + (fine ? "." + juce::String (tenths % 10) : juce::String());
}

juce::String Paperwork::today()
{
    const auto now = juce::Time::getCurrentTime();
    const char* months[] { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
    return juce::String (now.getDayOfMonth()) + " " + months[now.getMonth()] + " " + juce::String (now.getYear());
}

// Words. Facts are measured, views compare with other music

static juce::String many (int n, const juce::String& one, const juce::String& more) { return juce::String (n) + " " + (n == 1 ? one : more); }

float Paperwork::together() const
{
    std::vector<const openwork::Loudness::Tally*> all;
    for (const auto& p : pieces) all.push_back (&p.tally);
    return pieces.size() == 1 ? pieces[0].whole : openwork::Loudness::together (all).whole;
}

Paperwork::Say Paperwork::about (const Piece& p) const
{
    Say say;
    if (p.whole <= -70) return { "Nothing to measure: it is silent or shorter than 0.4 seconds.", {} };
    juce::StringArray facts, views;
    const float off = p.whole < zone.low ? p.whole - zone.low : p.whole > zone.high ? p.whole - zone.high : 0;
    const auto apart = [] (float v) { return juce::String (std::abs (v), 1) + " LU "; };
    if (zone.chosen())
    {
        facts.add (off == 0 ? juce::String ("Loudness meets the goal.") : "Loudness is " + apart (p.whole - zone.middle) + (off < 0 ? "below" : "above") + " the goal.");
        facts.add (p.peak > zone.peak + 0.05f ? "Peaks pass " + decimal (zone.peak, 0) + " dBTP." : "No peak passes " + decimal (zone.peak, 0) + " dBTP.");
    }
    else if (zone.any)
        views.add (off == 0 ? juce::String (zone.mine ? "Loudness is like your recordings." : "Loudness is usual for this music.") : "It is " + apart (off) + (off < 0 ? "quieter" : "louder") + (zone.mine ? " than your recordings." : " than usual for this music."));
    if (p.dynamics > 0)
    {
        const bool suits = p.dynamics >= zone.least && p.dynamics <= zone.most;
        views.add (suits ? (zone.alike ? "Dynamics are like your recordings." : "Dynamics suit this music.") : juce::String (p.dynamics < zone.least ? "It is denser" : "It is livelier") + (zone.alike ? " than your recordings." : " than usual for this music."));
    }
    if (p.picture.ready)
    {
        const double shift = openwork::eq::offset (p.picture.average, target, 100, 8000);
        for (int k = 0; k < 3; ++k)
        {
            double sum = 0, slack = 0;
            int count = 0;
            for (int i = 0; i < openwork::Listen::points; ++i)
                if (const double hz = openwork::Listen::hertz (i); hz >= ranges[(size_t) k].low && hz <= ranges[(size_t) k].high) { sum += p.picture.average[(size_t) i] - shift - target.level[(size_t) i]; slack += target.spread[(size_t) i]; ++count; }
            if (count > 0 && std::abs (sum) > slack) views.add (juce::String (ranges[(size_t) k].name) + (sum > 0 ? ": more than usual." : ": less than usual."));
        }
    }
    say.facts = facts.joinIntoString (" ");
    say.views = views.joinIntoString (" ");
    return say;
}

Paperwork::Say Paperwork::lead() const
{
    if (pieces.size() == 1) return about (pieces[0]);
    std::vector<const Piece*> loud;
    for (const auto& p : pieces) if (p.whole > -70) loud.push_back (&p);
    if (loud.empty()) return { "Nothing to measure.", {} };
    const int all = (int) loud.size(), fits = (int) std::count_if (loud.begin(), loud.end(), [&] (const Piece* p) { return p->whole >= zone.low && p->whole <= zone.high; });
    const auto [quiet, strong] = std::minmax_element (loud.begin(), loud.end(), [] (const Piece* a, const Piece* b) { return a->whole < b->whole; });
    float peak = -100;
    for (const auto* p : loud) peak = juce::jmax (peak, p->peak);
    const juce::String share = fits == all ? "All " + juce::String (all) + " pieces" : fits == 0 ? "None of the " + juce::String (all) + " pieces" : juce::String (fits) + " of " + juce::String (all) + " pieces";
    const juce::String verb = fits < 2 && fits != all ? " meets" : " meet", have = fits < 2 && fits != all ? " has" : " have";
    Say say;
    if (zone.chosen()) say.facts = share + verb + " the goal. ";
    say.facts += "The loudest and the quietest are " + juce::String ((*strong)->whole - (*quiet)->whole, 1) + " LU apart. The highest true peak is " + decimal (peak) + " dBTP.";
    if (zone.any && ! zone.chosen()) say.views = share + have + (zone.mine ? " the loudness of your recordings." : " the usual loudness for " + kind() + ".");
    return say;
}

std::vector<Paperwork::Fact> Paperwork::facts (const Piece& p) const
{
    if (! sounds (p)) return {};
    const auto& t = p.trip;
    std::vector<Fact> all {
        { "Integrated", decimal (p.whole), "LUFS" },
        { "Range", p.range > 0 || p.seconds >= 10 ? decimal (p.range) : "--", "LU" },
        { "Dynamics", p.dynamics > 0 ? decimal (p.dynamics) : "--", "dB" },
        { "True peak", decimal (p.peak), "dBTP at " + clockTime (t.peakAt, true) + (p.loudest.isNotEmpty() ? " in " + p.loudest : juce::String()) },
        { "Sample peak", decimal (juce::Decibels::gainToDecibels (t.sample, -100.0f)), "dBFS" },
        { "Max short-term", decimal (p.recent), "LUFS at " + clockTime (t.recentAt, true) },
        { "Max momentary", decimal (p.momentary), "LUFS at " + clockTime (t.momentaryAt, true) },
        { "Over 0 dBTP", t.overs == 0 ? "none" : juce::String (t.overs), t.overs == 0 ? "" : t.overs == 1 ? "time" : "times" } };
    if (p.picture.ready && p.labels.size() > 1)
    {
        all.push_back ({ "Width", juce::String (juce::roundToInt (100 * p.picture.images[3].width)), "%" });
        all.push_back ({ "Correlation", juce::String (p.picture.images[3].correlation, 2), "" });
        all.push_back ({ "Lost in mono", decimal (juce::jmax (-60.0f, p.picture.images[3].lost)), "dB" });
    }
    return all;
}

juce::StringArray Paperwork::headings() { return { "Piece", "Length", "Integrated", "Range", "Max short", "Max mom.", "True peak", "Dynamics" }; }
juce::StringArray Paperwork::units() { return { "", "", "LUFS", "LU", "LUFS", "LUFS", "dBTP", "dB" }; }

juce::StringArray Paperwork::row (const Piece& p) const
{
    return { p.name, clockTime (p.seconds, true), decimal (p.whole), p.range > 0 || p.seconds >= 10 ? decimal (p.range) : "--", decimal (p.recent), decimal (p.momentary), decimal (p.peak), p.dynamics > 0 ? decimal (p.dynamics) : "--" };
}

juce::StringArray Paperwork::sum() const
{
    double seconds = 0;
    float recent = -100, momentary = -100, peak = -100;
    std::vector<const openwork::Loudness::Tally*> all;
    for (const auto& p : pieces)
    {
        seconds += p.seconds;
        recent = juce::jmax (recent, p.recent);
        momentary = juce::jmax (momentary, p.momentary);
        peak = juce::jmax (peak, p.peak);
        all.push_back (&p.tally);
    }
    const auto both = openwork::Loudness::together (all);
    return { "All together", clockTime (seconds, true), decimal (both.whole), decimal (both.range), decimal (recent), decimal (momentary), decimal (peak), both.whole > -70 ? decimal (peak - both.whole) : "--" };
}

juce::String Paperwork::details() const
{
    double seconds = 0;
    juce::StringArray rates, forms;
    for (const auto& p : pieces)
    {
        seconds += p.seconds;
        rates.addIfNotAlreadyThere (juce::String (p.rate / 1000, std::fmod (p.rate, 1000) > 0 ? 1 : 0) + " kHz");
        forms.addIfNotAlreadyThere (p.labels.size() == 1 ? juce::String ("mono") : p.labels.size() == 2 ? juce::String ("stereo") : juce::String (p.labels.size()) + " speakers");
    }
    return "Loudness report, " + date + ". " + (pieces.size() > 1 ? many ((int) pieces.size(), "piece", "pieces") + ", " : juce::String()) + clockTime (seconds) + ", " + forms.joinIntoString (", ") + ", " + rates.joinIntoString (", ");
}

juce::String Paperwork::notes (bool views) const
{
    if (! views)
        return "Integrated, short-term and momentary loudness after ITU-R BS.1770, the range after EBU Tech 3342. Dynamics is the highest true peak over the integrated loudness. A short-term reading covers the three seconds before its time, a momentary one 0.4 seconds." + (zone.chosen() ? " Goal: " + decimal (zone.low) + " to " + decimal (zone.high) + " LUFS, peaks up to " + decimal (zone.peak, 0) + " dBTP." : juce::String()) + " Made with Openwork Meter.";
    juce::String all;
    if (zone.any && ! zone.chosen()) all = usual() + ": " + decimal (zone.low) + " to " + decimal (zone.high) + " LUFS. ";
    return all + (zone.alike ? juce::String ("Dynamics like your recordings: ") : "Dynamics usual for " + kind() + ": ") + decimal (zone.least) + " to " + decimal (zone.most) + " dB. These are habits, not rules.";
}

// Plain text

static juce::String wrapped (const juce::String& text, int wide, const juce::String& indent = {})
{
    juce::StringArray lines;
    juce::String line;
    for (const auto& word : juce::StringArray::fromTokens (text, " ", ""))
    {
        if (line.isNotEmpty() && line.length() + 1 + word.length() > wide - indent.length()) { lines.add (indent + line); line = {}; }
        line += (line.isEmpty() ? "" : " ") + word;
    }
    if (line.isNotEmpty()) lines.add (indent + line);
    return lines.joinIntoString ("\n") + "\n";
}

juce::String Paperwork::asText() const
{
    int name = 12;
    for (const auto& p : pieces) name = juce::jlimit (name, 40, p.name.length());
    const int wides[] { name + 2, 9, 8, 7, 8, 8, 7, 10 };
    const auto line = [&] (const juce::StringArray& cells)
    {
        juce::String all = cells[0].substring (0, name).paddedRight (' ', wides[0]);
        for (int i = 1; i < cells.size(); ++i) all += cells[i].paddedLeft (' ', wides[i]);
        return all.trimEnd() + "\n";
    };
    int wide = 0;
    for (int w : wides) wide += w;
    const auto rule = juce::String::repeatedString ("-", wide) + "\n";
    const auto say = [&] (const Say& s) { return ((compares ? s.views + " " : juce::String()) + s.facts).trim(); };
    juce::String t = title.toUpperCase() + "\n" + wrapped (details(), wide) + "\n";
    if (const auto words = say (lead()); words.isNotEmpty()) t += wrapped (words, wide) + "\n";
    if (pieces.size() > 1)
    {
        t += line ({ "Piece", "Length", "LUFS-I", "LRA", "Max S", "Max M", "dBTP", "Dynamics" }) + rule;
        for (const auto& p : pieces) t += line (row (p));
        t += rule + line (sum()) + "\n";
    }
    for (const auto& p : pieces)
    {
        if (pieces.size() > 1) t += "\n" + p.name + "\n" + wrapped (say (about (p)), wide, "  ");
        for (const auto& f : facts (p)) t += ("  " + f.name.paddedRight (' ', 17) + f.value.paddedLeft (' ', 6) + " " + f.unit).trimEnd() + "\n";
    }
    t += "\n";
    if (compares) t += wrapped (notes (true), wide);
    return t + wrapped (notes (false), wide);
}

// Web page

namespace
{
constexpr const char* names[(size_t) Ink::inks] { "paper", "card", "line", "ink", "soft", "recent", "momentary", "wave", "goal" };

juce::String safe (const juce::String& s) { return s.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\"", "&quot;"); }
juce::String signs (const juce::String& s)
{
    juce::String out;
    for (int i = 0; i < s.length(); ++i) out += s[i] == '-' && juce::CharacterFunctions::isDigit (s[i + 1]) && (i == 0 || s[i - 1] == ' ') ? juce::String::charToString (0x2212) : juce::String::charToString (s[i]);
    return safe (out);
}

class Svg : public Sheet
{
public:
    juce::MemoryOutputStream out;
    static juce::String n (double v) { return juce::String (v, 1); }
    static juce::String tint (Ink i) { return "var(--" + juce::String (names[(size_t) i]) + ")"; }
    void line (double x1, double y1, double x2, double y2, Ink i, double width, bool dashed) override { out << "<line x1=\"" << n (x1) << "\" y1=\"" << n (y1) << "\" x2=\"" << n (x2) << "\" y2=\"" << n (y2) << "\" style=\"stroke:" << tint (i) << ";stroke-width:" << n (width) << (dashed ? ";stroke-dasharray:6 4" : "") << "\"/>"; }
    void box (double x, double y, double w, double h, Ink i, double alpha, double round) override { out << "<rect x=\"" << n (x) << "\" y=\"" << n (y) << "\" width=\"" << n (w) << "\" height=\"" << n (h) << "\" rx=\"" << n (round) << "\" style=\"fill:" << tint (i) << ";fill-opacity:" << juce::String (alpha, 2) << "\"/>"; }
    void shape (const Points& p, Ink i, double alpha) override { out << "<polygon points=\"" << list (p) << "\" style=\"fill:" << tint (i) << ";fill-opacity:" << juce::String (alpha, 2) << "\"/>"; }
    void path (const Points& p, Ink i, double width) override { out << "<polyline points=\"" << list (p) << "\" style=\"fill:none;stroke:" << tint (i) << ";stroke-width:" << n (width) << ";stroke-linejoin:round\"/>"; }
    void dot (double x, double y, double r, Ink i) override { out << "<circle cx=\"" << n (x) << "\" cy=\"" << n (y) << "\" r=\"" << n (r) << "\" style=\"fill:" << tint (i) << ";stroke:var(--card);stroke-width:2\"/>"; }
    void words (double x, double y, const juce::String& t, Ink i, Side side, double size) override { out << "<text x=\"" << n (x) << "\" y=\"" << n (y) << "\" text-anchor=\"" << (side == left ? "start" : side == middle ? "middle" : "end") << "\" style=\"fill:" << tint (i) << ";font-size:" << n (size) << "px\">" << signs (t) << "</text>"; }
    void view (bool on) override { out << (on ? "<g class=\"view\">" : "</g>"); }

private:
    static juce::String list (const Points& p)
    {
        juce::MemoryOutputStream s;
        for (const auto& q : p) s << n (q.x) << "," << n (q.y) << " ";
        return s.toString().trimEnd();
    }
};

template <typename Draw> juce::String chart (double height, const juce::String& says, const juce::String& more, Draw&& draw)
{
    Svg s;
    const Key key = draw (s);
    juce::MemoryOutputStream all;
    all << "<svg " << more << " viewBox=\"0 0 1000 " << juce::String (height, 0) << "\" role=\"img\" aria-label=\"" << safe (says) << "\">" << s.out.toString() << "<g class=\"tip\"></g></svg><p class=\"key\">";
    const char* kinds[] { "stroke", "thin", "dash", "area", "spot", "pale" };
    for (const auto& m : key) all << "<span" << (m.view ? " class=\"view\"" : "") << "><i class=\"" << kinds[m.kind] << "\" style=\"--c:" << Svg::tint (m.ink) << "\"></i>" << safe (m.name) << "</span>";
    all << "</p>";
    return all.toString();
}

juce::String face (int weight, const char* data, int size) { return "@font-face{font-family:Figtree;font-weight:" + juce::String (weight) + ";src:url(data:font/ttf;base64," + juce::Base64::toBase64 (data, (size_t) size) + ")}"; }

const char* const styles = R"(*{box-sizing:border-box;margin:0}body{font:500 15px/1.5 Figtree,sans-serif;color:var(--ink);background:var(--paper)}svg{display:block;width:100%;font-family:Figtree,sans-serif;font-weight:500}main{max-width:1080px;margin:auto;padding:40px 28px 60px}
header{display:flex;align-items:center;gap:16px}.mark{width:54px;flex:none}header div{flex:1;min-width:0}h1{font-weight:300;font-size:32px;line-height:1.2;overflow-wrap:anywhere}header p,.say,footer{color:var(--soft)}h2{font-weight:600;font-size:20px;margin-bottom:4px;overflow-wrap:anywhere}h3{font-weight:600;font-size:14px;margin:22px 0 10px}
label{display:flex;gap:7px;align-items:center;color:var(--soft);font-size:13.5px;cursor:pointer;white-space:nowrap}input{accent-color:var(--recent);width:16px;height:16px}button{font:inherit;font-size:13.5px;color:#fff;background:#6a3fd1;border:0;border-radius:8px;padding:8px 14px;cursor:pointer;white-space:nowrap}button:hover{background:#7a50df}h1[contenteditable]{border-radius:6px;outline-offset:4px;cursor:text}h1[contenteditable]:hover{outline:1px dashed var(--line)}h1[contenteditable]:focus{outline:2px solid var(--recent)}main:has(#views:not(:checked)) .view{display:none}
.lead{font-size:19px;font-weight:300;margin:22px 0 26px;max-width:46em}section{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:22px 26px;margin-bottom:18px;overflow-x:auto}section>svg{min-width:680px}.course{cursor:crosshair}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums;margin-top:8px}th,td{text-align:right;padding:8px 0 8px 14px;border-bottom:1px solid var(--line)}th{font-weight:500;color:var(--soft);font-size:13.5px;vertical-align:bottom}th small{display:block;font-size:12px}th:first-child,td:first-child{text-align:left;padding-left:0}tbody tr:hover td{background:color-mix(in srgb,var(--ink) 5%,transparent)}.all td{font-weight:600;border:0}td a{color:inherit;text-decoration:none}td a:hover{text-decoration:underline}
dl{display:flex;flex-wrap:wrap;gap:8px 34px;margin:14px 0 18px}dt{color:var(--soft);font-size:13.5px}dd{font-size:24px;font-weight:600;line-height:1.3;margin:0;white-space:nowrap}dd small{font-size:13px;font-weight:500;color:var(--soft)}
.key{display:flex;flex-wrap:wrap;gap:4px 19px;color:var(--soft);font-size:13px;margin-top:10px}.key i{display:inline-block;vertical-align:middle;margin-right:7px;width:20px;height:3px;border-radius:2px;background:var(--c)}.key .thin{height:1.5px}.key .dash{height:0;background:none;border-top:1.5px dashed var(--c)}.key .area{height:12px;opacity:.35}.key .pale{opacity:.4}.key .spot{width:9px;height:9px;border-radius:9px}footer{font-size:13px;margin-top:20px}footer p+p{margin-top:6px}
@media(max-width:600px){main{padding:20px 12px}section{padding:16px}h1{font-size:24px}header{flex-wrap:wrap}}@media print{main{max-width:none;padding:0}section{break-inside:avoid;border:0;padding:0}label,button{display:none}})";

const char* const keeper = R"((()=>{const kept=document.documentElement.cloneNode(true),h=document.querySelector('h1'),was=h.textContent,name=()=>h.textContent.replace(/\s+/g,' ').trim()||was
h.onkeydown=e=>{if(e.key==='Enter'||e.key==='Escape'){e.preventDefault();h.blur()}}
h.onblur=()=>{h.textContent=document.title=name()}
document.querySelector('#save').onclick=()=>{const all=kept.cloneNode(true),t=name(),top=all.querySelector('h1'),v=document.querySelector('#views')
all.querySelectorAll('.once').forEach(e=>e.remove())
for(const a of ['contenteditable','spellcheck','title'])top.removeAttribute(a)
top.textContent=all.querySelector('title').textContent=t
if(v)all.querySelector('#views').toggleAttribute('checked',v.checked)
const a=document.createElement('a');a.href=URL.createObjectURL(new Blob(['<!DOCTYPE html>\n'+all.outerHTML+'\n'],{type:'text/html'}));a.download=t.replace(/[\\/:*?"<>|]/g,' ').replace(/\s+/g,' ').trim()+'.html'
document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(a.href),60000)}})())";

const char* const script = R"(const N='http://www.w3.org/2000/svg',f=v=>v<=-70?'silent':v.toFixed(1).replace('-','\u2212')
const add=(g,n,a,t)=>{const e=document.createElementNS(N,n);for(const k in a)e.setAttribute(k,a[k]);if(t)e.textContent=t;g.append(e)}
for(const c of document.querySelectorAll('.course')){const d=D[c.dataset.n],g=c.querySelector('.tip'),B=d.b,A=B-264,y=v=>A+264*(-6-Math.max(-54,Math.min(-6,v)))/48
c.onpointerleave=()=>g.replaceChildren()
c.onpointermove=e=>{const r=c.getBoundingClientRect(),x=(e.clientX-r.left)/r.width*1000;g.replaceChildren();if(x<X0||x>X1||!d.m.length)return
const i=Math.min(d.m.length-1,Math.max(0,Math.round((x-X0)/(X1-X0)*d.l/d.e)-1)),s=Math.min(d.l,(i+1)*d.e),p=X0+(X1-X0)*s/d.l,w=Math.round(s*10)/10,h=Math.floor(w/3600),m=Math.floor(w/60)%60
add(g,'line',{x1:p,x2:p,y1:8,y2:B,style:'stroke:var(--ink);stroke-opacity:.6'})
for(const[k,q]of[['m','momentary'],['s','recent']])if(d[k][i]>-70)add(g,'circle',{cx:p,cy:y(d[k][i]),r:4.5,style:`fill:var(--${q});stroke:var(--card);stroke-width:2`})
const b=p>X1-190?p-176:p+12;add(g,'rect',{x:b,y:B-110,width:164,height:98,rx:8,style:'fill:var(--paper);stroke:var(--line)'})
;[['Time',(h?h+':'+String(m).padStart(2,'0'):m)+':'+(w%60).toFixed(1).padStart(4,'0')],['Sample peak',f(d.k[i])],['Momentary',f(d.m[i])],['Short-term',f(d.s[i])]].forEach(([a,t],n)=>{add(g,'text',{x:b+12,y:B-88+n*21,style:'fill:var(--soft);font-size:13px'},a);add(g,'text',{x:b+152,y:B-88+n*21,'text-anchor':'end',style:'fill:var(--ink);font-size:13px;font-weight:600'},t)})}})";
}

juce::String Paperwork::asPage (bool passing) const
{
    const juce::String dark = "--paper:#0a0b13;--card:#141624;--line:#262a42;--ink:#fbf4e6;--soft:#a3a6c0;--recent:#9a72f5;--momentary:#d08a2a;--wave:#4b5078;--goal:#35d49a",
                       light = "--paper:#fff;--card:#fff;--line:#dfe0ea;--ink:#191b2b;--soft:#575b78;--recent:#6a3fd1;--momentary:#c4760f;--wave:#a9adc6;--goal:#0f8f62";
    juce::MemoryOutputStream o;
    o << "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>" << safe (title) << "</title><style>"
      << face (300, BinaryData::FigtreeLight_ttf, BinaryData::FigtreeLight_ttfSize) << face (500, BinaryData::FigtreeMedium_ttf, BinaryData::FigtreeMedium_ttfSize) << face (600, BinaryData::FigtreeSemiBold_ttf, BinaryData::FigtreeSemiBold_ttfSize)
      << ":root{color-scheme:light dark;" << light << "}@media screen and (prefers-color-scheme:dark){:root{" << dark << "}}" << styles << "</style></head><body><main><header><svg class=\"mark\" viewBox=\"-20 -20 40 40\" aria-hidden=\"true\">";
    const char* panes[] { "#f4b13f", "#f2587f", "#a574ff", "#4c9dff" };
    for (int i = 0; i < 4; ++i) o << "<rect x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" rx=\"1.6\" fill=\"" << panes[i] << "\" transform=\"rotate(" << 90 * i << ") translate(0 -9.4) rotate(45)\"/>";
    o << "</svg><div><h1" << (passing ? " contenteditable=\"true\" spellcheck=\"false\" title=\"Click to change the title\"" : "") << ">" << safe (title) << "</h1><p>" << safe (details()) << "</p></div>";
    if (compares) o << "<label><input type=\"checkbox\" id=\"views\" checked>Comparisons with other music</label>";
    if (passing) o << "<button type=\"button\" class=\"once\" id=\"save\">Save this page</button>";
    o << "</header><p class=\"lead\">";
    const auto say = [&] (const Say& s) { return (compares && s.views.isNotEmpty() ? "<span class=\"view\">" + signs (s.views) + " </span>" : juce::String()) + signs (s.facts); };
    o << say (lead()) << "</p>";
    if (pieces.size() > 1)
    {
        o << "<section><h2>All pieces</h2><table><thead><tr>";
        for (int i = 0; i < headings().size(); ++i) o << "<th>" << headings()[i] << "<small>" << units()[i] << "</small></th>";
        o << "</tr></thead><tbody>";
        for (size_t k = 0; k < pieces.size(); ++k)
        {
            const auto cells = row (pieces[k]);
            o << "<tr><td><a href=\"#p" << (int) k << "\">" << safe (cells[0]) << "</a></td>";
            for (int i = 1; i < cells.size(); ++i) o << "<td>" << signs (cells[i]) << "</td>";
            o << "</tr>";
        }
        o << "<tr class=\"all\">";
        for (const auto& c : sum()) o << "<td>" << signs (c) << "</td>";
        o << "</tr></tbody></table><h3>Side by side, in LUFS</h3>" << chart (charts::overviewHeight ((int) pieces.size()), "Loudness of all pieces", {}, [&] (Sheet& s) { return charts::overview (s, *this, 0, pieces.size()); }) << "</section>";
    }
    juce::MemoryOutputStream data;
    for (size_t k = 0; k < pieces.size(); ++k)
    {
        const auto& p = pieces[k];
        o << "<section id=\"p" << (int) k << "\"><h2>" << safe (p.name) << "</h2>";
        if (pieces.size() > 1) o << "<p class=\"say\">" << say (about (p)) << "</p>";
        if (sounds (p)) o << "<dl>";
        for (const auto& f : facts (p)) o << "<div><dt>" << safe (f.name) << "</dt><dd>" << signs (f.value) << " <small>" << safe (f.unit) << "</small></dd></div>";
        if (sounds (p)) o << "</dl>" << chart (charts::courseHeight (p), "Loudness of " + p.name + " over time", "class=\"course\" data-n=\"" + juce::String ((int) k) + "\"", [&] (Sheet& s) { return charts::course (s, p, *this); });
        if (p.picture.ready) o << "<h3>Balance</h3>" << chart (charts::balanceHeight, "Balance of " + p.name, {}, [&] (Sheet& s) { return charts::balance (s, p, *this); });
        o << "</section>";
        const auto list = [&] (const char* name, auto&& of) { data << name << ":["; for (size_t i = 0; i < p.trip.columns.size(); ++i) data << (i > 0 ? "," : "") << juce::String (of (p.trip.columns[i]), 1); data << "],"; };
        data << "{l:" << juce::String (juce::jmax (0.1, p.seconds), 3) << ",e:" << juce::String (p.trip.each, 1) << ",b:" << juce::String (charts::courseFoot (p), 1) << ",";
        list ("m", [] (const auto& c) { return c.momentary; });
        list ("s", [] (const auto& c) { return c.recent; });
        list ("k", [] (const auto& c) { float top = 0; for (const auto& [low, high] : c.reach) top = juce::jmax (top, -low, high); return juce::Decibels::gainToDecibels (top, -100.0f); });
        data << "},";
    }
    o << "<footer>";
    if (compares) o << "<p class=\"view\">" << signs (notes (true)) << "</p>";
    o << "<p>" << signs (notes (false)) << "</p></footer></main>" << (passing ? "<script class=\"once\">" + juce::String (keeper) + "</script>" : juce::String()) << "<script>const X0=" << (int) charts::left << ",X1=" << (int) charts::right << ",D=[" << data.toString() << "]\n" << script << "</script></body></html>\n";
    return o.toString();
}

juce::File Paperwork::pass (const juce::File& folder) const
{
    const auto file = folder.getNonexistentChildFile ("openwork-report", ".html", false);
    return file.replaceWithText (asPage (true), false, false, "\n") ? file : juce::File();
}

bool Paperwork::write (Kind kind, const juce::File& file) const
{
    if (kind == pdf) { const auto all = asPdf(); return file.replaceWithData (all.getData(), all.getSize()); }
    return file.replaceWithText (kind == page ? asPage() : asText(), false, false, "\n");
}
