#include "Heads.h"
#include "../../monitor/dsp/Rooms.h"
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>

namespace openwork::space
{
template <typename T> static T take (const unsigned char*& at) { T v; std::memcpy (&v, at, sizeof (T)); at += sizeof (T); return v; }

std::shared_ptr<const Heads> Heads::at (double rate, const void* data, size_t size)
{
    static std::mutex door;
    static std::map<int, std::weak_ptr<const Heads>> kept;
    const std::lock_guard lock (door);
    auto& slot = kept[(int) rate];
    if (auto h = slot.lock()) return h;
    auto made = std::make_shared<Heads>();
    const auto* p = static_cast<const unsigned char*> (data);
    if (size < 20 || std::memcmp (p, "OWSP", 4) != 0) return made;
    p += 4;
    const auto count = take<uint32_t> (p), length = take<uint32_t> (p), border = take<uint32_t> (p), fade = take<uint32_t> (p);
    if (size != 20 + count * (12 + 4 * (size_t) length)) return made;
    struct One { int azimuth, height; std::array<std::vector<float>, 4> ears; };
    std::vector<One> all;
    for (uint32_t i = 0; i < count; ++i)
    {
        One o;
        o.azimuth = take<int32_t> (p);
        o.height = take<int32_t> (p);
        const float scale = take<float> (p);
        for (size_t e = 0; e < 2; ++e)
        {
            std::vector<float> near (length), far (length);
            for (uint32_t k = 0; k < length; ++k)
            {
                const float v = scale * take<int16_t> (p), keep = k < border ? 1.0f : k >= border + fade ? 0.0f : (float) (0.5 + 0.5 * std::cos (std::numbers::pi * (k - border + 0.5) / fade));
                near[k] = v * keep;
                far[k] = v * (1 - keep);
            }
            near.resize (border + fade + 32);
            o.ears[e] = monitor::turned (near, 48000, rate, true);
            o.ears[2 + e] = monitor::turned (far, 48000, rate, true);
        }
        all.push_back (std::move (o));
    }
    for (size_t i = 0; i < all.size(); ++i)
    {
        const bool twin = i + 1 < all.size() && all[i].azimuth != 0 && all[i + 1].azimuth == -all[i].azimuth && all[i + 1].height == all[i].height;
        const auto both = [&] (size_t part)
        {
            const std::vector<float> none (all[i].ears[part].size());
            return Paths { all[i].ears[part], all[i].ears[part + 1], twin ? all[i + 1].ears[part] : none, twin ? all[i + 1].ears[part + 1] : none };
        };
        made->pairs.push_back ({ (double) all[i].azimuth, (double) all[i].height, twin, std::make_shared<const Kernel> (both (0), both (2)) });
        if (twin) ++i;
    }
    made->length = length / 48000.0;
    slot = made;
    return made;
}

int Heads::find (const Place& p) const
{
    int best = -1;
    double near = 20;
    for (size_t i = 0; i < pairs.size(); ++i)
        if (const double far = std::abs (pairs[i].azimuth - std::abs (p.azimuth)) + std::abs (pairs[i].height - p.height); far < near) { near = far; best = (int) i; }
    return best;
}

void Phones::prepare (double rate, const void* data, size_t size)
{
    heads = Heads::at (rate, data, size);
    if (heads->pairs.empty()) return;
    crowd.fit (*heads->pairs[0].kernel, heads->pairs.size());
    chosen.reserve (heads->pairs.size());
    lanes.reserve (heads->pairs.size());
    subs.reserve (most);
    now.reserve (most);
    now.clear();
    clear();
}

void Phones::clear() { crowd.clear(); }

void Phones::want (const Layout& l)
{
    if (l == now) return;
    now = l;
    lanes.clear();
    subs.clear();
    for (size_t i = 0; i < l.size(); ++i)
    {
        if (l[i].row == lfe) { subs.push_back ((int) i); continue; }
        const int pair = heads->find (l[i]);
        if (pair < 0) continue;
        auto lane = std::find_if (lanes.begin(), lanes.end(), [pair] (const Lane& a) { return a.pair == pair; });
        if (lane == lanes.end()) { lanes.push_back ({ pair }); lane = lanes.end() - 1; }
        (l[i].azimuth < 0 ? lane->right : lane->left) = (int) i;
    }
    chosen.clear();
    for (const auto& a : lanes) chosen.push_back (heads->pairs[(size_t) a.pair].kernel.get());
    crowd.choose (chosen);
}

std::array<double, 2> Phones::next (const double* x, double room, double bass)
{
    for (size_t i = 0; i < lanes.size(); ++i) crowd.put (i, lanes[i].left < 0 ? 0 : x[lanes[i].left], lanes[i].right < 0 ? 0 : x[lanes[i].right]);
    auto [l, r] = crowd.get (room);
    for (int i : subs) { l += bass * x[i]; r += bass * x[i]; }
    return { l, r };
}
}
