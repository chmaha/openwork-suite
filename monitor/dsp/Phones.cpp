#include "Phones.h"
#include <locale>
#include <sstream>

namespace openwork::monitor
{
Profile Profile::read (const std::string& text)
{
    Profile p;
    std::istringstream lines (text);
    for (std::string line; std::getline (lines, line);)
    {
        std::replace (line.begin(), line.end(), '\t', ' ');
        std::vector<std::string> words;
        std::istringstream in (line);
        for (std::string w; in >> w;)
        {
            for (auto& c : w) c = (char) std::tolower ((unsigned char) c);
            words.push_back (w);
        }
        const auto after = [&] (const char* name, double fallback)
        {
            for (size_t i = 0; i + 1 < words.size(); ++i)
                if (words[i] == name)
                {
                    std::istringstream n (words[i + 1]);
                    n.imbue (std::locale::classic());
                    double v = fallback;
                    return n >> v && std::isfinite (v) ? v : fallback;
                }
            return fallback;
        };
        if (words.empty()) continue;
        if (words[0].rfind ("preamp", 0) == 0) { p.before = std::clamp (after ("preamp:", 0), -40.0, 20.0); continue; }
        if (words[0].rfind ("filter", 0) != 0 || std::find (words.begin(), words.end(), "on") == words.end() || p.spots.size() == most) continue;
        Spot s;
        bool known = false;
        for (const auto& w : words)
        {
            if (w == "pk" || w == "peq") { s.shape = Shape::bell; known = true; }
            if (w == "lsc" || w == "ls" || w == "lsq") { s.shape = Shape::lowShelf; known = true; }
            if (w == "hsc" || w == "hs" || w == "hsq") { s.shape = Shape::highShelf; known = true; }
        }
        s.hz = after ("fc", 0);
        s.gain = std::clamp (after ("gain", 0), -40.0, 40.0);
        s.q = std::clamp (after ("q", 0.7071), 0.05, 40.0);
        if (known && s.hz >= 5 && s.hz <= 24000) p.spots.push_back (s);
    }
    return p;
}
}
