#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <stdint.h>
#include <string.h>

#include "float_exact.h"
#include "RedEngineFL/Graphics/PC/pcClearClip.h"

namespace
{

struct ViewportT
{
    unsigned long ulX;
    unsigned long ulY;
    unsigned long ulWidth;
    unsigned long ulHeight;
};

struct RationalT
{
    int64_t iNumerator;
    uint64_t uiDenominator;
};

const ViewportT kaViewports[] = { { 0, 0, 64, 64 },    { 8, 12, 40, 32 },    { 0, 0, 640, 480 },
                                  { 0, 0, 1920, 1080 }, { 0, 0, 3840, 2160 }, { 37, 21, 1819, 1017 } };

uint32_t Bits(float fValue)
{
    uint32_t uiBits;
    memcpy(&uiBits, &fValue, sizeof(uiBits));
    return uiBits;
}

float Float(uint32_t uiBits)
{
    float fValue;
    memcpy(&fValue, &uiBits, sizeof(fValue));
    return fValue;
}

uint32_t Exact(int64_t iNumerator, uint64_t uiDenominator)
{
    uint32_t uiBits = 0xFFFFFFFFu;
    REQUIRE(FloatExact::Nearest(iNumerator, uiDenominator, uiBits));
    return uiBits;
}

RationalT Rational(float fValue)
{
    const uint32_t uiBits = Bits(fValue);
    const int iExponentField = (int)((uiBits >> 23) & 0xFF);
    RationalT kValue = { 0, 1 };
    if ((uiBits & 0x7FFFFFFFu) == 0)
    {
        return kValue;
    }
    REQUIRE(iExponentField != 0);
    REQUIRE(iExponentField != 0xFF);
    uint64_t uiSignificand = (uiBits & 0x7FFFFFu) | 0x800000u;
    int iExponent = iExponentField - 150;
    while (iExponent < 0 && (uiSignificand & 1) == 0)
    {
        uiSignificand >>= 1;
        ++iExponent;
    }
    REQUIRE(iExponent > -40);
    REQUIRE(iExponent < 16);
    if (iExponent >= 0)
    {
        uiSignificand <<= iExponent;
    }
    else
    {
        kValue.uiDenominator = 1ull << -iExponent;
    }
    kValue.iNumerator = (uiBits >> 31) ? -(int64_t)uiSignificand : (int64_t)uiSignificand;
    return kValue;
}

float Multiply(float fLeft, float fRight)
{
    const RationalT kLeft = Rational(fLeft);
    const RationalT kRight = Rational(fRight);
    return Float(Exact(kLeft.iNumerator * kRight.iNumerator, kLeft.uiDenominator * kRight.uiDenominator));
}

float Subtract(float fLeft, float fRight)
{
    const RationalT kLeft = Rational(fLeft);
    const RationalT kRight = Rational(fRight);
    const uint64_t uiDenominator =
        kLeft.uiDenominator > kRight.uiDenominator ? kLeft.uiDenominator : kRight.uiDenominator;
    return Float(Exact(kLeft.iNumerator * (int64_t)(uiDenominator / kLeft.uiDenominator) -
                           kRight.iNumerator * (int64_t)(uiDenominator / kRight.uiDenominator),
                       uiDenominator));
}

void Constant(const ViewportT& rViewport, float* pfConstant)
{
    pcClearClip::Constant(rViewport.ulX, rViewport.ulY, rViewport.ulWidth, rViewport.ulHeight, pfConstant);
}

void CheckClip(const ViewportT& rViewport, float fX, float fY, float fClipX, float fClipY)
{
    float afConstant[4];
    float afClip[4];
    const float afScreen[4] = { fX, fY, 0.0f, 1.0f };
    Constant(rViewport, afConstant);
    pcClearClip::ScreenToClip(afConstant, afScreen, afClip);
    CHECK(Bits(afClip[0]) == Bits(fClipX));
    CHECK(Bits(afClip[1]) == Bits(fClipY));
    CHECK(Bits(afClip[2]) == 0x00000000u);
    CHECK(Bits(afClip[3]) == 0x3F800000u);
}

}

TEST_CASE_NAMED(FClearClipTest1, "Unit::ClearClip::constant", "[SmokeFilter]")
{
    for (size_t i = 0; i < sizeof(kaViewports) / sizeof(kaViewports[0]); ++i)
    {
        const ViewportT& rViewport = kaViewports[i];
        CAPTURE(i);
        float afConstant[4];
        Constant(rViewport, afConstant);
        CHECK(Bits(afConstant[0]) == Exact(2, rViewport.ulWidth));
        CHECK(Bits(afConstant[1]) == Exact(2, rViewport.ulHeight));
        CHECK(Bits(afConstant[2]) == Exact((int64_t)rViewport.ulX, 1));
        CHECK(Bits(afConstant[3]) == Exact((int64_t)rViewport.ulY, 1));
    }
    float afConstant[4];
    Constant(kaViewports[0], afConstant);
    CHECK(Bits(afConstant[0]) == 0x3D000000u);
    Constant(kaViewports[1], afConstant);
    CHECK(Bits(afConstant[0]) == 0x3D4CCCCDu);
    CHECK(Bits(afConstant[1]) == 0x3D800000u);
    CHECK(Bits(afConstant[2]) == 0x41000000u);
    CHECK(Bits(afConstant[3]) == 0x41400000u);
}

TEST_CASE_NAMED(FClearClipTest2, "Unit::ClearClip::screen to clip", "[SmokeFilter]")
{
    CheckClip(kaViewports[0], -0.5f, -0.5f, -1.015625f, 1.015625f);
    CheckClip(kaViewports[0], 63.5f, 63.5f, 0.984375f, -0.984375f);
    CheckClip(kaViewports[1], 8.0f, 12.0f, -1.0f, 1.0f);
    CheckClip(kaViewports[1], 48.0f, 44.0f, 1.0f, -1.0f);

    for (size_t i = 2; i < sizeof(kaViewports) / sizeof(kaViewports[0]); ++i)
    {
        const ViewportT& rViewport = kaViewports[i];
        const float fConstantX = Float(Exact(2, rViewport.ulWidth));
        const float fConstantY = Float(Exact(2, rViewport.ulHeight));
        const float fLeft = (float)rViewport.ulX;
        const float fTop = (float)rViewport.ulY;
        for (unsigned int uiCorner = 0; uiCorner < 8; ++uiCorner)
        {
            CAPTURE(i);
            CAPTURE(uiCorner);
            const float fOffset = (uiCorner & 4) ? -0.5f : 0.0f;
            const float fX = (float)(rViewport.ulX + ((uiCorner & 1) ? rViewport.ulWidth : 0)) + fOffset;
            const float fY = (float)(rViewport.ulY + ((uiCorner & 2) ? rViewport.ulHeight : 0)) + fOffset;
            const float fClipX = Subtract(Multiply(Subtract(fX, fLeft), fConstantX), 1.0f);
            const float fClipY = Subtract(1.0f, Multiply(Subtract(fY, fTop), fConstantY));
            CheckClip(rViewport, fX, fY, fClipX, fClipY);
        }
    }
}
