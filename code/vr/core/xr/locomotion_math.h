#pragma once
#include <float.h>
#include <math.h>

namespace gx_loco
{
inline bool finite(double x)
{
    return _finite(x) != 0;
}
inline double clamp(double x, double lo, double hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}
inline double wrap(double x)
{
    const double pi = 3.14159265358979323846;
    return x - 2 * pi * floor((x + pi) / (2 * pi));
}
}
