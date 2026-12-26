#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace openwork::analyser
{
inline constexpr const char* kinds[] { "loud", "true", "k", "vu", "needle", "bit", "spec", "gram", "tune", "gonio", "phase", "check", "corr", "wheel", "field", "osc", "sight" };
inline constexpr int modules = 17;
enum Kind { loud, truePeak, kMeter, vu, needle, bits, spectrum, spectrogram, tuner, gonio, phase, mixCheck, correlation, wheel, field, scope, sight };

struct Box
{
    double x = 0, y = 0, w = 0, h = 0;
    bool holds (double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// How the modules share the window: rows and columns inside each other, with no gaps and no overlaps

class Plan
{
public:
    enum Side { left, right, top, bottom };
    struct Cell { int module; Box box; };
    struct Bar { Box box; bool across; std::vector<int> path; int index; double full; };
    struct Look { std::vector<Cell> cells; std::vector<Bar> bars; };

    static Plan read (const std::string& text)
    {
        Plan p;
        size_t at = 0;
        std::vector<int> seen;
        Node n;
        if (parse (text, at, n, seen, 0)) p.root = n;
        tidy (p.root);
        return p;
    }

    std::string text() const { return empty() ? "" : write (root); }
    bool empty() const { return root.module < 0 && root.parts.empty(); }
    std::vector<int> all() const { std::vector<int> v; collect (root, v); return v; }
    bool has (int m) const { const auto v = all(); return std::find (v.begin(), v.end(), m) != v.end(); }
    bool operator== (const Plan& o) const { return text() == o.text(); }

    void hide (int m)
    {
        cut (root, m);
        tidy (root);
    }

    void put (int m, int beside, Side s)
    {
        if (m == beside || m < 0 || m >= modules) return;
        if (has (m)) hide (m);
        if (empty()) { root = {}; root.module = m; return; }
        insert (root, m, beside, s);
        tidy (root);
    }

    void trade (int a, int b) { swap (root, a, b); }

    void add (int m, const Look& now)
    {
        if (has (m)) return;
        const Cell* widest = nullptr;
        for (const auto& c : now.cells)
            if (has (c.module) && (widest == nullptr || c.box.w * c.box.h > widest->box.w * widest->box.h)) widest = &c;
        const auto v = all();
        put (m, widest != nullptr ? widest->module : v.empty() ? -1 : v[0], widest != nullptr && widest->box.w > widest->box.h * 1.2 ? right : bottom);
    }

    Look lay (Box area, double gap) const
    {
        Look l;
        std::vector<int> path;
        if (! empty()) place (root, area, gap, path, l);
        return l;
    }

    void drag (const Bar& b, double by, double least)
    {
        Node* n = &root;
        for (int i : b.path)
        {
            if (i >= (int) n->parts.size()) return;
            n = &n->parts[(size_t) i];
        }
        if (b.index + 1 >= (int) n->parts.size() || b.full <= 0) return;
        auto &one = n->parts[(size_t) b.index].share, &two = n->parts[(size_t) b.index + 1].share;
        const double small = std::min (least / b.full, (one + two) / 2), to = std::clamp (one + by / b.full, small, one + two - small);
        two = one + two - to;
        one = to;
    }

private:
    struct Node { int module = -1; bool across = true; double share = 1; std::vector<Node> parts; };
    Node root;

    static bool parse (const std::string& t, size_t& at, Node& n, std::vector<int>& seen, int depth)
    {
        if (at >= t.size() || depth > 12) return false;
        bool good = false;
        if ((t[at] == 'h' || t[at] == 'v') && at + 1 < t.size() && t[at + 1] == '(')
        {
            n.across = t[at] == 'h';
            at += 2;
            while (at < t.size() && t[at] != ')')
            {
                Node part;
                const size_t from = at;
                if (parse (t, at, part, seen, depth + 1)) n.parts.push_back (part);
                if (at < t.size() && t[at] == ',') ++at;
                if (at == from) return false;
            }
            if (at < t.size()) ++at;
            good = ! n.parts.empty();
        }
        else
        {
            const size_t from = at;
            while (at < t.size() && t[at] >= 'a' && t[at] <= 'z') ++at;
            const auto name = t.substr (from, at - from);
            for (int i = 0; i < modules; ++i)
                if (name == kinds[i] && std::find (seen.begin(), seen.end(), i) == seen.end()) { n.module = i; seen.push_back (i); good = true; }
        }
        if (at < t.size() && t[at] == ':')
        {
            char* end = nullptr;
            const double s = std::strtol (t.c_str() + at + 1, &end, 10) / 1000.0;
            n.share = std::clamp (s, 0.01, 1.0);
            at = (size_t) (end - t.c_str());
        }
        return good;
    }

    static std::string write (const Node& n)
    {
        std::string s;
        if (n.module >= 0) s = kinds[n.module];
        else
        {
            s = n.across ? "h(" : "v(";
            for (size_t i = 0; i < n.parts.size(); ++i) s += (i > 0 ? "," : "") + write (n.parts[i]);
            s += ")";
        }
        return s + ":" + std::to_string ((int) std::lround (n.share * 1000));
    }

    static void collect (const Node& n, std::vector<int>& v)
    {
        if (n.module >= 0) v.push_back (n.module);
        for (const auto& p : n.parts) collect (p, v);
    }

    static bool cut (Node& n, int m)
    {
        if (n.module == m) { n = {}; return true; }
        for (size_t i = 0; i < n.parts.size(); ++i)
            if (cut (n.parts[i], m)) return true;
        return false;
    }

    static void insert (Node& n, int m, int beside, Side s)
    {
        if (n.module == beside)
        {
            Node a, b;
            a.module = beside;
            b.module = m;
            a.share = b.share = 0.5;
            n.module = -1;
            n.across = s == left || s == right;
            n.parts = s == left || s == top ? std::vector<Node> { b, a } : std::vector<Node> { a, b };
            return;
        }
        for (auto& p : n.parts) insert (p, m, beside, s);
    }

    static void swap (Node& n, int a, int b)
    {
        if (n.module == a || n.module == b) n.module = n.module == a ? b : a;
        for (auto& p : n.parts) swap (p, a, b);
    }

    static void tidy (Node& n)
    {
        for (auto& p : n.parts) tidy (p);
        std::vector<Node> kept;
        double sum = 0;
        for (const auto& p : n.parts)
        {
            if (p.module < 0 && p.parts.empty()) continue;
            if (p.module < 0 && p.across == n.across)
                for (auto q : p.parts) { q.share *= p.share; kept.push_back (q); }
            else kept.push_back (p);
        }
        for (const auto& p : kept) sum += p.share;
        for (auto& p : kept) p.share /= sum;
        n.parts = kept;
        if (n.parts.size() != 1) return;
        const double share = n.share;
        const Node only = n.parts[0];
        n = only;
        n.share = share;
    }

    static void place (const Node& n, Box a, double gap, std::vector<int>& path, Look& l)
    {
        if (n.module >= 0) { l.cells.push_back ({ n.module, a }); return; }
        const double full = (n.across ? a.w : a.h) - gap * (double) (n.parts.size() - 1);
        double at = n.across ? a.x : a.y;
        for (size_t i = 0; i < n.parts.size(); ++i)
        {
            const double size = full * n.parts[i].share;
            path.push_back ((int) i);
            place (n.parts[i], n.across ? Box { at, a.y, size, a.h } : Box { a.x, at, a.w, size }, gap, path, l);
            path.pop_back();
            at += size;
            if (i + 1 < n.parts.size()) l.bars.push_back ({ n.across ? Box { at, a.y, gap, a.h } : Box { a.x, at, a.w, gap }, n.across, path, (int) i, full });
            at += gap;
        }
    }
};
}
