#pragma once
#include <array>
#include <memory>
#include <vector>

namespace openwork::monitor
{
enum class Kind { none, mp3, aac, opus };

struct Choice
{
    Kind kind = Kind::none;
    int rate = 0;
    bool operator== (const Choice&) const = default;
};

class Coder
{
public:
    virtual ~Coder() = default;
    virtual void pass (const float* frame, std::vector<float>& out) = 0;
    static constexpr int reach = 32;
    int frame = 0, late = 0, behind = 0;
    double rate = 48000;
    static std::unique_ptr<Coder> make (Choice, double rate);
};

// Any sound rate in, the same rate out, always the same whole number of samples later

class Round
{
public:
    void prepare (double rate, Choice);
    int latency() const { return delay; }
    bool works() const { return coder != nullptr; }
    void next (double& left, double& right);
    static int latency (double rate, Kind);
    static double inner (double rate, Kind);

private:
    class Line
    {
    public:
        void clear (int size);
        void add (float left, float right);
        std::array<double, 2> at (long long middle, const std::vector<float>& weights) const;
        std::array<double, 2> at (long long i) const { if (i < 0 || i >= count) return {}; const auto& v = held[(size_t) i & mask]; return { v[0], v[1] }; }
        long long count = 0;

    private:
        std::vector<std::array<float, 2>> held;
        size_t mask = 0;
    };
    std::unique_ptr<Coder> coder;
    std::vector<float> frame, decoded;
    Line in, out;
    struct Phases
    {
        void make (long long up, long long down);
        std::vector<std::vector<float>> all;
        int wide = 0;
    } entering, leaving;
    long long up = 1, down = 1;
    long long heard = 0, made = 0;
    int filled = 0, delay = 0;
};
}
