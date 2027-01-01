#pragma once

#include <math.h>

namespace JsMath
{
inline float Fround(double d)
{
    return (float)d;
}

inline bool Finite(double d)
{
    return d - d == 0.0;
}

inline double Trunc(double d)
{
    return d < 0.0 ? ceil(d) : floor(d);
}

inline int ClampedInt(double d)
{
    const double dTrunc = Trunc(d);
    if (!(dTrunc == dTrunc))
    {
        return 0;
    }
    if (dTrunc >= 2147483647.0)
    {
        return 2147483647;
    }
    if (dTrunc <= -2147483648.0)
    {
        return -2147483647 - 1;
    }
    return (int)dTrunc;
}

inline double RoundHalfAway(double d)
{
    return d < 0.0 ? -floor(-d + 0.5) : floor(d + 0.5);
}

inline unsigned int Imul(unsigned int uA, unsigned int uB)
{
    return uA * uB;
}
}
