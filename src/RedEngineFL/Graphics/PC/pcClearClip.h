#pragma once

namespace pcClearClip
{

enum
{
    REGISTER = 96
};

inline void Constant(unsigned long ulX, unsigned long ulY, unsigned long ulWidth, unsigned long ulHeight,
                     float* pfConstant)
{
    const float fWidth = (float)ulWidth;
    const float fHeight = (float)ulHeight;
    pfConstant[0] = 2.0f / fWidth;
    pfConstant[1] = 2.0f / fHeight;
    pfConstant[2] = (float)ulX;
    pfConstant[3] = (float)ulY;
}

inline void ScreenToClip(const float* pfConstant, const float* pfScreen, float* pfClip)
{
    const float fW = 1.0f / pfScreen[3];
    const float fDx = pfScreen[0] - pfConstant[2];
    const float fSx = fDx * pfConstant[0];
    const float fNx = fSx - 1.0f;
    const float fDy = pfScreen[1] - pfConstant[3];
    const float fSy = fDy * pfConstant[1];
    const float fNy = 1.0f - fSy;
    pfClip[0] = fNx * fW;
    pfClip[1] = fNy * fW;
    pfClip[2] = pfScreen[2] * fW;
    pfClip[3] = fW;
}

}
