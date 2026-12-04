#pragma once

#include <stdint.h>

namespace FloatExact
{

inline bool Nearest(int64_t iNumerator, uint64_t uiDenominator, uint32_t& ruiBits)
{
    const uint32_t uiSign = iNumerator < 0 ? 0x80000000u : 0u;
    uint64_t uiNumerator = iNumerator < 0 ? (uint64_t)(-iNumerator) : (uint64_t)iNumerator;
    if (uiDenominator == 0 || uiNumerator > 0xFFFFFFFFFFull || uiDenominator > 0xFFFFFFFFFFull)
    {
        return false;
    }
    if (uiNumerator == 0)
    {
        ruiBits = uiSign;
        return true;
    }

    int iExponent = 0;
    while (uiNumerator >= (uiDenominator << 1))
    {
        uiDenominator <<= 1;
        ++iExponent;
    }
    while (uiNumerator < uiDenominator)
    {
        uiNumerator <<= 1;
        --iExponent;
    }

    uint32_t uiSignificand = 0;
    for (int i = 0; i < 24; ++i)
    {
        uiSignificand <<= 1;
        if (uiNumerator >= uiDenominator)
        {
            uiSignificand |= 1;
            uiNumerator -= uiDenominator;
        }
        uiNumerator <<= 1;
    }
    if (uiNumerator > uiDenominator || (uiNumerator == uiDenominator && (uiSignificand & 1) != 0))
    {
        ++uiSignificand;
    }
    if (uiSignificand == 0x1000000u)
    {
        uiSignificand >>= 1;
        ++iExponent;
    }
    if (iExponent < -126 || iExponent > 127)
    {
        return false;
    }
    ruiBits = uiSign | ((uint32_t)(iExponent + 127) << 23) | (uiSignificand & 0x7FFFFFu);
    return true;
}

}
