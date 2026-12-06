#pragma once

#include <string.h>

namespace
{
unsigned int FloatBits(float f)
{
    unsigned int uBits;
    memcpy(&uBits, &f, sizeof(uBits));
    return uBits;
}

float BitsFloat(unsigned int uBits)
{
    float f;
    memcpy(&f, &uBits, sizeof(f));
    return f;
}

bool IsNaN(float f)
{
    return (FloatBits(f) & 0x7FFFFFFFu) > 0x7F800000u;
}

float Quiet(float f)
{
    if (IsNaN(f))
    {
        return BitsFloat(FloatBits(f) | 0x00400000u);
    }
    return f;
}
}
