#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <stdint.h>
#include <string.h>

#include "float_exact.h"
#include "RedEngineFL/Graphics/PC/pcShaderFlush.h"

namespace
{

const unsigned long kulNever = 1;
const unsigned long kulGreater = 5;
const unsigned long kulGreaterEqual = 7;
const unsigned long kulAlways = 8;

uint32_t Bits(float fValue)
{
    uint32_t uiBits;
    memcpy(&uiBits, &fValue, sizeof(uiBits));
    return uiBits;
}

uint32_t Exact(int64_t iNumerator, uint64_t uiDenominator)
{
    uint32_t uiBits = 0xFFFFFFFFu;
    REQUIRE(FloatExact::Nearest(iNumerator, uiDenominator, uiBits));
    return uiBits;
}

}

TEST_CASE_NAMED(FShaderFlushTest1, "Unit::ShaderFlush::exact rationals round to the nearest float", "[SmokeFilter]")
{
    CHECK(Exact(0, 7) == 0x00000000u);
    CHECK(Exact(1, 1) == 0x3F800000u);
    CHECK(Exact(-1, 1) == 0xBF800000u);
    CHECK(Exact(1, 3) == 0x3EAAAAABu);
    CHECK(Exact(2, 3) == 0x3F2AAAABu);
    CHECK(Exact(1, 10) == 0x3DCCCCCDu);
    CHECK(Exact(16777217, 1) == 0x4B800000u);
    CHECK(Exact(16777219, 1) == 0x4B800002u);
    CHECK(Exact(33554431, 1) == 0x4C000000u);
    CHECK(Exact(1, 510) == 0x3B008081u);
    CHECK(Exact(255, 510) == 0x3F000000u);
    CHECK(Exact(511, 510) == 0x3F804040u);
    uint32_t uiBits = 0;
    CHECK_FALSE(FloatExact::Nearest(1, 0, uiBits));
    CHECK(Exact(0x100000000ll, 1) == 0x4F800000u);
    CHECK(Exact(0xFFFFFFFFFFll, 1) == 0x53800000u);
    CHECK(Exact(0x5555555555ll, 0xFFFFFFFFFFull) == 0x3EAAAAABu);
    CHECK(Exact(-0x5555555555ll, 0xFFFFFFFFFFull) == 0xBEAAAAABu);
    CHECK_FALSE(FloatExact::Nearest(0x10000000000ll, 1, uiBits));
    CHECK_FALSE(FloatExact::Nearest(1, 0x10000000000ull, uiBits));
}

TEST_CASE_NAMED(FShaderFlushTest2, "Unit::ShaderFlush::alpha test", "[SmokeFilter]")
{
    using pcShaderFlush::AlphaTest;
    CHECK(pcShaderFlush::COMPARE_GREATER == kulGreater);
    CHECK(pcShaderFlush::COMPARE_ALWAYS == kulAlways);

    pcShaderFlush::AlphaTestT kTest = AlphaTest(false, 1, 0x7F, kulGreater);
    CHECK(kTest.ulDeviceEnable == 1);
    CHECK(Bits(kTest.fReference) == 0xBF800000u);
    CHECK(kTest.bFunctionKnown);
    kTest = AlphaTest(false, 0, 0x7F, kulNever);
    CHECK(kTest.ulDeviceEnable == 0);
    CHECK(Bits(kTest.fReference) == 0xBF800000u);
    CHECK(kTest.bFunctionKnown);

    kTest = AlphaTest(true, 0, 0x7F, kulGreater);
    CHECK(kTest.ulDeviceEnable == 0);
    CHECK(Bits(kTest.fReference) == 0xBF800000u);
    CHECK(kTest.bFunctionKnown);
    kTest = AlphaTest(true, 0, 0x7F, kulNever);
    CHECK(kTest.ulDeviceEnable == 0);
    CHECK(kTest.bFunctionKnown);

    kTest = AlphaTest(true, 1, 0x7F, kulAlways);
    CHECK(kTest.ulDeviceEnable == 0);
    CHECK(Bits(kTest.fReference) == 0xBF800000u);
    CHECK(kTest.bFunctionKnown);

    kTest = AlphaTest(true, 1, 0x7F, kulGreaterEqual);
    CHECK(kTest.ulDeviceEnable == 1);
    CHECK(Bits(kTest.fReference) == 0xBF800000u);
    CHECK_FALSE(kTest.bFunctionKnown);
    kTest = AlphaTest(true, 1, 0x7F, 0);
    CHECK(kTest.ulDeviceEnable == 1);
    CHECK(Bits(kTest.fReference) == 0xBF800000u);
    CHECK_FALSE(kTest.bFunctionKnown);

    CHECK(Bits(AlphaTest(true, 1, 0, kulGreater).fReference) == 0x3B008081u);
    CHECK(Bits(AlphaTest(true, 1, 0x7F, kulGreater).fReference) == 0x3F000000u);
    CHECK(Bits(AlphaTest(true, 1, 255, kulGreater).fReference) == 0x3F804040u);
    for (unsigned long ulReference = 0; ulReference <= 255; ++ulReference)
    {
        CAPTURE(ulReference);
        const uint32_t uiExpected = Exact(2 * (int64_t)ulReference + 1, 510);
        kTest = AlphaTest(true, 1, ulReference, kulGreater);
        CHECK(kTest.ulDeviceEnable == 0);
        CHECK(kTest.bFunctionKnown);
        CHECK(Bits(kTest.fReference) == uiExpected);
        CHECK(Bits(pcShaderFlush::AlphaReference(ulReference)) == uiExpected);
    }
}

TEST_CASE_NAMED(FShaderFlushTest3, "Unit::ShaderFlush::state becomes pixel constants c8 to c15", "[SmokeFilter]")
{
    pcShaderFlush::StateT kState;
    memset(&kState, 0, sizeof(kState));
    kState.ulFogColor = 0x12406080;
    kState.ulFogEnable = 1;
    kState.bFogThenClamp = true;
    kState.ulTextureFactor = 0x80FF4020;
    kState.abProjected[1] = true;
    kState.abProjected[3] = true;
    const float afBump[4] = { 0.25f, -0.5f, 0.75f, 2.0f };
    memcpy(kState.aulBumpMatrix[2], afBump, sizeof(afBump));

    float afConstants[pcShaderFlush::NUM_CONSTANTS][4];
    memset(afConstants, 0xFF, sizeof(afConstants));
    pcShaderFlush::Constants(kState, 0.5f, afConstants);
    const uint32_t auiExpected[pcShaderFlush::NUM_CONSTANTS][4] = {
        { Exact(64, 255), Exact(96, 255), Exact(128, 255), 0x3F800000u },
        { 0x3F800000u, 0x3F000000u, 0, 0 },
        { 0, 0x3F800000u, 0, 0x3F800000u },
        { 0, 0, 0, 0 },
        { 0, 0, 0, 0 },
        { 0x3E800000u, 0xBF000000u, 0x3F400000u, 0x40000000u },
        { 0, 0, 0, 0 },
        { 0x3F800000u, Exact(64, 255), Exact(32, 255), Exact(128, 255) }
    };
    for (unsigned int i = 0; i < pcShaderFlush::NUM_CONSTANTS; ++i)
    {
        for (unsigned int k = 0; k < 4; ++k)
        {
            CAPTURE(i);
            CAPTURE(k);
            CHECK(Bits(afConstants[i][k]) == auiExpected[i][k]);
        }
    }

    kState.ulFogEnable = 0;
    kState.bFogThenClamp = false;
    pcShaderFlush::Constants(kState, -1.0f, afConstants);
    CHECK(Bits(afConstants[0][3]) == 0);
    CHECK(Bits(afConstants[1][0]) == 0);
    CHECK(Bits(afConstants[1][1]) == 0xBF800000u);
    CHECK(pcShaderFlush::FIRST_CONSTANT == 8);
}
