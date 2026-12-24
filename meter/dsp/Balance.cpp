#include "Balance.h"

namespace openwork::meter
{
void Balance::Look::prepare (int size)
{
    length = size;
    fft = Fft (length);
    window.resize ((size_t) length);
    double sum = 0;
    for (int i = 0; i < length; ++i) sum += window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * (i + 0.5) / length);
    for (auto& w : window) w *= 2 / sum;
    mid.assign ((size_t) length, 0);
    side = mid;
    work.resize ((size_t) length);
    filled = 0;
}

bool Balance::Look::add (float m, float s, Powers& to)
{
    mid[(size_t) filled] = m;
    side[(size_t) filled] = s;
    if (++filled < length) return false;
    for (size_t i = 0; i < (size_t) length; ++i) work[i] = { mid[i] * window[i], side[i] * window[i] };
    fft.forward (work.data());
    for (int i = 1; i < length / 2; ++i)
    {
        const auto k = (size_t) i;
        const auto [a, b] = Fft::split (work[k], work[(size_t) (length - i)]);
        to.mid[k] = std::norm (a);
        to.side[k] = std::norm (b);
        to.all[k] = to.mid[k] + to.side[k];
        to.cross[k] = 2 * std::real (a * std::conj (b));
    }
    filled = length - length / 4;
    std::copy (mid.begin() + length / 4, mid.end(), mid.begin());
    std::copy (side.begin() + length / 4, side.end(), side.begin());
    return true;
}

void Balance::prepare (double r)
{
    rate = r;
    const int times = rate > 100000 ? 4 : rate > 50000 ? 2 : 1;
    slow.prepare (32768 * times);
    fast.prepare (8192 * times);
    reset();
}

void Balance::reset()
{
    const auto n = (size_t) slow.length / 2 + 1, m = (size_t) fast.length / 2 + 1;
    one.clear (n);
    total.clear (n);
    brief.clear (m);
    glide.clear (m);
    heard = 0;
    peaked = false;
    slow.filled = fast.filled = 0;
    const int number = now.number + 1;
    now = {};
    now.number = number;
}

void Balance::add (const float* mid, const float* side, int count, bool counts)
{
    for (int i = 0; i < count; ++i)
    {
        if (fast.add (mid[i], side[i], brief))
        {
            quick();
            if (counts && now.sounding)
            {
                for (size_t k = 0; k < now.peak.size(); ++k) now.peak[k] = peaked ? std::max (now.peak[k], now.live[k]) : now.live[k];
                peaked = true;
            }
        }
        if (slow.add (mid[i], side[i], one) && counts) whole();
    }
}

void Balance::quick()
{
    const double step = 1 - std::exp (-(fast.length / 4) / (0.15 * rate));
    double sum = 0;
    for (size_t i = 0; i < glide.all.size(); ++i)
    {
        glide.all[i] += (brief.all[i] - glide.all[i]) * step;
        sum += brief.all[i];
    }
    now.sounding = sum > 1e-7;
    now.live = Listen::smooth (glide.all, 1, rate / fast.length);
    const float same = (float) (10 * std::log10 ((double) fast.length / slow.length));
    for (auto& v : now.live) v += same;
    ++now.number;
}

void Balance::whole()
{
    double sum = 0;
    for (double v : one.all) sum += v;
    if (sum < 1e-7) return;
    ++heard;
    for (auto [to, from] : { std::pair { &total.all, &one.all }, { &total.mid, &one.mid }, { &total.side, &one.side }, { &total.cross, &one.cross } })
        for (size_t i = 0; i < to->size(); ++i) (*to)[i] += (*from)[i];
    const double spacing = rate / slow.length;
    now.average = Listen::smooth (total.all, heard, spacing);
    const auto middle = Listen::smooth (total.mid, heard, spacing);
    for (size_t i = 0; i < now.lost.size(); ++i) now.lost[i] = std::clamp (middle[i] - now.average[i], -60.0f, 0.0f);
    for (size_t r = 0; r < ranges.size(); ++r)
    {
        double m = 0, s = 0, x = 0;
        for (size_t i = (size_t) std::ceil (ranges[r].low / spacing); i < std::min (total.all.size(), (size_t) (ranges[r].high / spacing)); ++i)
        {
            m += total.mid[i];
            s += total.side[i];
            x += total.cross[i];
        }
        const double all = m + s, apart = std::sqrt (std::max (0.0, all * all - x * x));
        auto& to = now.images[r];
        to.width = all > 0 ? (float) (std::sqrt (s) / (std::sqrt (m) + std::sqrt (s))) : 0;
        to.correlation = apart > all * 1e-6 ? (float) std::clamp ((m - s) / apart, -1.0, 1.0) : 0;
        to.lost = all > 0 ? (float) std::max (-60.0, 10 * std::log10 (m / all + 1e-9)) : 0;
    }
    now.seconds = heard * (slow.length / 4) / rate;
    now.ready = heard >= 8;
    ++now.number;
}
}
