#pragma once
#include "Fft.h"
#include <algorithm>
#include <array>
#include <complex>
#include <memory>
#include <vector>

namespace openwork::space
{

// Many loudspeakers to two ears without delay. One sum for all of them, kept apart for direct sound and room

using Bins = std::vector<std::complex<float>>;
using Paths = std::array<std::vector<float>, 4>;

struct Span { int size, from, to; bool spread; };

inline constexpr int start = 32;
inline constexpr std::array<Span, 4> spans { { { 32, 32, 256, false }, { 128, 256, 2048, true }, { 1024, 2048, 16384, true }, { 8192, 16384, 1 << 30, true } } };

struct Kernel
{
    std::array<Paths, 2> head;
    std::array<std::array<std::vector<Bins>, 2>, spans.size()> parts;

    Kernel (const Paths& direct, const Paths& rest)
    {
        for (size_t g = 0; g < 2; ++g)
        {
            const auto& p = g == 0 ? direct : rest;
            const int length = (int) p[0].size();
            for (size_t i = 0; i < 4; ++i)
            {
                head[g][i].assign ((size_t) start, 0);
                std::copy_n (p[i].begin(), std::min (length, start), head[g][i].begin());
            }
            for (size_t s = 0; s < spans.size(); ++s) cut (p, spans[s], length, parts[s][g]);
        }
    }

private:
    static void cut (const Paths& p, const Span& s, int length, std::vector<Bins>& out)
    {
        const Fft fft (2 * s.size);
        std::vector<Complex> work ((size_t) (2 * s.size));
        for (int at = s.from; at < std::min (s.to, length); at += s.size)
            for (size_t side : { 0, 2 })
            {
                std::fill (work.begin(), work.end(), Complex());
                for (int i = 0; i < std::min (s.size, length - at); ++i) work[(size_t) i] = { p[side][(size_t) (at + i)], p[side + 1][(size_t) (at + i)] };
                fft.forward (work.data());
                Bins b (work.size());
                for (size_t k = 0; k < b.size(); ++k) b[k] = std::complex<float> (work[k]);
                out.push_back (std::move (b));
            }
    }
};

class Stage
{
public:
    void fit (const Span& s, size_t lanes, size_t parts)
    {
        span = s;
        fft = Fft (2 * s.size);
        kept = parts;
        const auto n = (size_t) (2 * s.size);
        in.assign (lanes, std::vector<Complex> (parts ? n : 0));
        now = in;
        past.assign (lanes, std::vector<Bins> (parts, Bins (n)));
        for (auto& b : sum) b.assign (n, {});
        work.assign (n, {});
        for (auto& o : out) o.assign ((size_t) s.size, {});
        for (auto& o : next) o.assign ((size_t) s.size, {});
        clear();
    }

    void clear()
    {
        const auto wipe = [] (auto& v) { std::fill (v.begin(), v.end(), typename std::decay_t<decltype (v)>::value_type()); };
        for (auto* all : { &in, &now }) for (auto& v : *all) wipe (v);
        for (auto& lane : past) for (auto& b : lane) wipe (b);
        for (auto* all : { &out, &next }) for (auto& v : *all) wipe (v);
        at = 0;
        slot = 0;
        step = steps = 0;
    }

    bool idle() const { return kept == 0; }
    void put (size_t lane, double l, double r) { in[lane][(size_t) (span.size + at)] = { l, r }; }
    Complex get (size_t group) const { return out[group][(size_t) at]; }

    void advance (const std::vector<const Kernel*>& kernels, size_t index)
    {
        ++at;
        if (span.spread)
            for (const int until = (int) ((long long) steps * at / span.size); step < until; ++step) work_on (kernels, index, step);
        if (at < span.size) return;
        at = 0;
        const size_t lanes = kernels.size();
        for (size_t a = 0; a < lanes; ++a)
        {
            std::copy (in[a].begin(), in[a].end(), now[a].begin());
            std::copy (in[a].begin() + span.size, in[a].end(), in[a].begin());
        }
        if (span.spread) for (size_t g = 0; g < 2; ++g) std::swap (out[g], next[g]);
        slot = slot + 2 >= kept ? 0 : slot + 2;
        step = 0;
        steps = (int) (lanes * ((size_t) fft.parts() + 1 + kept) + 2 * ((size_t) fft.parts() + 2));
        if (span.spread) return;
        for (; step < steps; ++step) work_on (kernels, index, step);
        for (size_t g = 0; g < 2; ++g) std::swap (out[g], next[g]);
    }

private:
    void work_on (const std::vector<const Kernel*>& kernels, size_t index, int which)
    {
        const size_t passes = (size_t) fft.parts(), each = passes + 1 + kept, lanes = kernels.size(), w = (size_t) which, n = work.size();
        if (which == 0) for (auto& b : sum) std::fill (b.begin(), b.end(), std::complex<float>());
        if (w < lanes * each)
        {
            const size_t lane = w / each, k = w % each;
            if (k < passes) { fft.part (now[lane].data(), (int) k); return; }
            auto& store = past[lane];
            if (k == passes)
            {
                const auto& f = now[lane];
                auto &l = store[slot], &r = store[slot + 1];
                for (size_t i = 0; i < n; ++i)
                {
                    const auto [x, y] = Fft::split (f[i], f[(n - i) & (n - 1)]);
                    l[i] = std::complex<float> (x);
                    r[i] = std::complex<float> (y);
                }
                return;
            }
            const size_t p = k - passes - 1, back = p & ~(size_t) 1, side = p & 1, from = slot >= back ? slot - back : slot + kept - back;
            for (size_t g = 0; g < 2; ++g)
            {
                const auto& parts = kernels[lane]->parts[index][g];
                if (p >= parts.size()) continue;
                const auto* x = reinterpret_cast<const float*> (store[from + side].data());
                const auto* h = reinterpret_cast<const float*> (parts[p].data());
                auto* s = reinterpret_cast<float*> (sum[g].data());
                for (size_t i = 0; i < 2 * n; i += 2)
                {
                    s[i] += x[i] * h[i] - x[i + 1] * h[i + 1];
                    s[i + 1] += x[i] * h[i + 1] + x[i + 1] * h[i];
                }
            }
            return;
        }
        const size_t rest = w - lanes * each, g = rest / (passes + 2), k = rest % (passes + 2);
        if (k == 0) for (size_t i = 0; i < n; ++i) work[i] = { sum[g][i].imag(), sum[g][i].real() };
        else if (k <= passes) fft.part (work.data(), (int) k - 1);
        else for (size_t i = 0; i < n / 2; ++i) next[g][i] = { work[n / 2 + i].imag() / (double) n, work[n / 2 + i].real() / (double) n };
    }

    Span span {};
    Fft fft;
    size_t kept = 0, slot = 0;
    int at = 0, step = 0, steps = 0;
    std::vector<std::vector<Complex>> in, now;
    std::vector<std::vector<Bins>> past;
    std::array<Bins, 2> sum;
    std::vector<Complex> work;
    std::array<std::vector<Complex>, 2> out, next;
};

class Crowd
{
public:
    void fit (const Kernel& like, size_t lanes)
    {
        for (size_t s = 0; s < spans.size(); ++s) stages[s].fit (spans[s], lanes, std::max (like.parts[s][0].size(), like.parts[s][1].size()));
        lines.assign (lanes, {});
        chosen.reserve (lanes);
        chosen.clear();
        spot = 0;
    }

    void choose (const std::vector<const Kernel*>& k) { chosen = k; clear(); }
    void clear() { for (auto& s : stages) s.clear(); for (auto& l : lines) for (auto& c : l) c.fill (0); spot = 0; }

    void put (size_t lane, double l, double r)
    {
        if (lane == 0) spot = (spot + start - 1) & (start - 1);
        lines[lane][0][(size_t) spot] = lines[lane][0][(size_t) (spot + start)] = (float) l;
        lines[lane][1][(size_t) spot] = lines[lane][1][(size_t) (spot + start)] = (float) r;
        for (auto& s : stages) if (! s.idle()) s.put (lane, l, r);
    }

    std::array<double, 2> get (double room)
    {
        std::array<Complex, 2> y {};
        for (size_t s = 0; s < stages.size(); ++s)
        {
            if (stages[s].idle()) continue;
            for (size_t g = 0; g < 2; ++g) y[g] += stages[s].get (g);
            stages[s].advance (chosen, s);
        }
        float e[2] {};
        for (size_t a = 0; a < chosen.size(); ++a)
        {
            const float *l = lines[a][0].data() + spot, *r = lines[a][1].data() + spot;
            for (size_t ear = 0; ear < 2; ++ear)
            {
                const float *p = chosen[a]->head[0][ear].data(), *q = chosen[a]->head[0][2 + ear].data();
                float s = 0;
                for (int i = 0; i < start; ++i) s += l[i] * p[i] + r[i] * q[i];
                e[ear] += s;
            }
        }
        const Complex all = y[0] + room * y[1];
        return { all.real() + e[0], all.imag() + e[1] };
    }

private:
    std::array<Stage, spans.size()> stages;
    std::vector<std::array<std::array<float, 2 * start>, 2>> lines;
    std::vector<const Kernel*> chosen;
    int spot = 0;
};
}
