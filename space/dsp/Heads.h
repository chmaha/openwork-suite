#pragma once
#include "Crowd.h"
#include "Places.h"

namespace openwork::space
{

// Loudspeakers in a real studio, as two ears hear them

struct Heads
{
    struct Pair { double azimuth = 0, height = 0; bool twin = true; std::shared_ptr<const Kernel> kernel; };
    std::vector<Pair> pairs;
    double length = 0;
    static std::shared_ptr<const Heads> at (double rate, const void* data, size_t size);
    int find (const Place&) const;
};

class Phones
{
public:
    void prepare (double rate, const void* data, size_t size);
    void clear();
    void want (const Layout&);
    std::array<double, 2> next (const double* channels, double room, double bass);
    int used() const { return (int) lanes.size(); }

private:
    struct Lane { int pair = 0, left = -1, right = -1; };
    std::shared_ptr<const Heads> heads;
    std::vector<Lane> lanes;
    std::vector<int> subs;
    std::vector<const Kernel*> chosen;
    Crowd crowd;
    Layout now;
};
}
