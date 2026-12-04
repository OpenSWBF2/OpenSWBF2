#pragma once

#include <string.h>

namespace pcShaderFlush
{

enum
{
    COMPARE_GREATER = 5,
    COMPARE_ALWAYS = 8,
    FIRST_CONSTANT = 8,
    NUM_CONSTANTS = 8,
    NUM_STAGES = 4
};

struct AlphaTestT
{
    unsigned long ulDeviceEnable;
    float fReference;
    bool bFunctionKnown;
};

struct StateT
{
    unsigned long ulFogColor;
    unsigned long ulFogEnable;
    bool bFogThenClamp;
    unsigned long ulTextureFactor;
    bool abProjected[NUM_STAGES];
    unsigned long aulBumpMatrix[NUM_STAGES][4];
};

static_assert(sizeof(unsigned long) == sizeof(float), "a texture stage state holds one float");

inline float AlphaReference(unsigned long ulReference)
{
    float fRef = (float)ulReference;
    return (fRef + 0.5f) / 255.0f;
}

inline AlphaTestT AlphaTest(bool bHlsl, unsigned long ulEnable, unsigned long ulReference, unsigned long ulFunction)
{
    AlphaTestT kTest;
    kTest.ulDeviceEnable = ulEnable;
    kTest.fReference = -1.0f;
    kTest.bFunctionKnown = true;
    if (!bHlsl || !ulEnable)
    {
        kTest.ulDeviceEnable = bHlsl ? 0 : ulEnable;
        return kTest;
    }
    if (ulFunction == COMPARE_GREATER)
    {
        kTest.ulDeviceEnable = 0;
        kTest.fReference = AlphaReference(ulReference);
    }
    else if (ulFunction == COMPARE_ALWAYS)
    {
        kTest.ulDeviceEnable = 0;
    }
    else
    {
        kTest.bFunctionKnown = false;
    }
    return kTest;
}

inline void ColorToFloats(unsigned long ulColor, float* pfRgba)
{
    pfRgba[0] = (float)((ulColor >> 16) & 0xFF) / 255.0f;
    pfRgba[1] = (float)((ulColor >> 8) & 0xFF) / 255.0f;
    pfRgba[2] = (float)(ulColor & 0xFF) / 255.0f;
    pfRgba[3] = (float)((ulColor >> 24) & 0xFF) / 255.0f;
}

inline void Constants(const StateT& rState, float fAlphaReference, float (*pafConstants)[4])
{
    ColorToFloats(rState.ulFogColor, pafConstants[0]);
    pafConstants[0][3] = rState.ulFogEnable ? 1.0f : 0.0f;
    pafConstants[1][0] = rState.bFogThenClamp ? 1.0f : 0.0f;
    pafConstants[1][1] = fAlphaReference;
    pafConstants[1][2] = 0.0f;
    pafConstants[1][3] = 0.0f;
    for (unsigned int i = 0; i < NUM_STAGES; ++i)
    {
        pafConstants[2][i] = rState.abProjected[i] ? 1.0f : 0.0f;
        memcpy(pafConstants[3 + i], rState.aulBumpMatrix[i], sizeof(float) * 4);
    }
    ColorToFloats(rState.ulTextureFactor, pafConstants[7]);
}

}
