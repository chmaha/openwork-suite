#pragma once
#include <cstdlib>

inline double patience()
{
    const char* s = std::getenv ("OPENWORK_PATIENCE");
    const double v = s != nullptr ? std::atof (s) : 1;
    return v > 1 ? v : 1;
}
