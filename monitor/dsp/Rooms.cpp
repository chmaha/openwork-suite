#include "Rooms.h"
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <numbers>
#include <numeric>

namespace openwork::monitor
{
std::vector<float> turned (const std::vector<float>& x, double from, double to, bool response)
{
    if (from == to) return x;
    const auto common = std::gcd ((long long) std::llround (from), (long long) std::llround (to)), down = std::llround (from) / common, up = std::llround (to) / common;
    const double cut = 0.97 * std::min (1.0, to / from), pi = std::numbers::pi;
    const int wide = (int) std::ceil (32 / cut);
    std::vector<float> table ((size_t) up * (size_t) (2 * wide));
    for (long long p = 0; p < up; ++p)
        for (int i = 0; i < 2 * wide; ++i)
        {
            const double t = pi * cut * (i - wide + 1 - (double) p / (double) up), w = t / 32;
            if (std::abs (w) < pi) table[(size_t) (p * 2 * wide + i)] = (float) (cut * (response ? from / to : 1) * (0.42 + 0.5 * std::cos (w) + 0.08 * std::cos (2 * w)) * (std::abs (t) < 1e-9 ? 1 : std::sin (t) / t));
        }
    std::vector<float> in (x.size() + (size_t) (2 * wide), 0.0f), y ((size_t) (((long long) x.size() * up + down - 1) / down));
    std::copy (x.begin(), x.end(), in.begin() + wide - 1);
    for (size_t n = 0; n < y.size(); ++n)
    {
        const long long at = (long long) n * down;
        const float *h = table.data() + at % up * 2 * wide, *v = in.data() + at / up;
        float sum = 0;
        for (int i = 0; i < 2 * wide; ++i) sum += v[i] * h[i];
        y[n] = sum;
    }
    return y;
}

static std::vector<float> curve (const Paths& p, double rate)
{
    int n = 1024;
    while (n < 4 * (int) p[0].size()) n *= 2;
    const Fft fft (n);
    std::vector<double> power ((size_t) (n / 2 + 1), 0.0);
    for (const auto& path : p)
    {
        std::vector<Complex> x ((size_t) n);
        for (size_t i = 0; i < path.size(); ++i) x[i] = path[i];
        fft.forward (x.data());
        for (size_t k = 0; k < power.size(); ++k) power[k] += std::norm (x[k]) / 2;
    }
    std::vector<double> sum (power.size() + 1, 0.0);
    for (size_t k = 0; k < power.size(); ++k) sum[k + 1] = sum[k] + power[k];
    std::vector<float> out ((size_t) Rooms::points);
    for (int i = 0; i < Rooms::points; ++i)
    {
        const double hz = Rooms::point (i), a = hz / std::pow (2, 1.0 / 12), b = hz * std::pow (2, 1.0 / 12);
        const auto low = (size_t) std::clamp (a / rate * n, 1.0, n / 2.0), high = std::max (low + 1, (size_t) std::clamp (b / rate * n + 1, 1.0, n / 2.0 + 1));
        out[(size_t) i] = (float) (10 * std::log10 ((sum[high] - sum[low]) / (double) (high - low) + 1e-12));
    }
    return out;
}

static std::shared_ptr<const Rooms> made (double rate, const void* data, size_t size)
{
    auto all = std::make_shared<Rooms>();
    const auto* bytes = static_cast<const unsigned char*> (data);
    size_t at = 4;
    const auto number = [&]
    {
        std::uint32_t v = 0;
        if (at + 4 <= size) for (int i = 0; i < 4; ++i) v |= (std::uint32_t) bytes[at + (size_t) i] << (8 * i);
        at += 4;
        return v;
    };
    if (size < 8 || std::memcmp (bytes, "OWRM", 4) != 0) return all;
    const auto count = number();
    for (std::uint32_t s = 0; s < count; ++s)
    {
        Seat seat;
        seat.room = (int) number();
        seat.place = (int) number();
        const size_t frames = number(), border = number(), fade = number();
        const auto bits = number();
        float scale = 0;
        std::memcpy (&scale, &bits, 4);
        if (frames == 0 || frames > 200000 || border + fade > frames || at + frames * 8 > size) break;
        Paths direct, rest, whole;
        for (size_t p = 0; p < 4; ++p)
        {
            whole[p].resize (frames);
            direct[p].assign (border + fade, 0);
            rest[p].resize (frames);
            for (size_t i = 0; i < frames; ++i, at += 2)
            {
                const auto v = (float) (std::int16_t) (std::uint16_t) (bytes[at] | bytes[at + 1] << 8) * scale;
                const double w = i < border ? 1 : i >= border + fade ? 0 : 0.5 + 0.5 * std::cos (std::numbers::pi * (double) (i - border) / (double) fade);
                if (i < direct[p].size()) direct[p][i] = (float) (w * v);
                rest[p][i] = (float) ((1 - w) * v);
            }
            direct[p] = turned (direct[p], 48000, rate, true);
            rest[p] = turned (rest[p], 48000, rate, true);
            whole[p] = rest[p];
            for (size_t i = 0; i < direct[p].size() && i < whole[p].size(); ++i) whole[p][i] += direct[p][i];
        }
        seat.direct = std::make_unique<Kernel> (direct);
        seat.rest = std::make_unique<Kernel> (rest);
        seat.level = curve (whole, rate);
        all->seats.push_back (std::move (seat));
    }
    return all;
}

std::shared_ptr<const Rooms> Rooms::at (double rate, const void* data, size_t size)
{
    static std::mutex lock;
    static std::map<double, std::weak_ptr<const Rooms>> kept;
    const std::lock_guard<std::mutex> hold (lock);
    auto& known = kept[rate];
    if (auto r = known.lock()) return r;
    auto r = made (rate, data, size);
    known = r;
    return r;
}

const Seat* Rooms::find (int room, int place) const
{
    const Seat* found = nullptr;
    for (const auto& s : seats) if (s.room == room && (found == nullptr || s.place == place)) found = &s;
    return found;
}

int Rooms::places (int room) const { int n = 0; for (const auto& s : seats) n += s.room == room; return n; }
}
