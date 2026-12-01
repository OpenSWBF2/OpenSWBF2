#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <new>
#include <vector>

#include "PebbleFL/pc/pcD3dxMath.h"

#define D3DX_HEADER_FNS D3dxHeaderEngineFns
#define D3DX_HEADER_LAYOUT D3dxHeaderEngineLayout

#include "unit/d3dx_header_fns.h"

const D3dxHeaderFn* D3dxHeaderSdkFns(unsigned int& uCount);
unsigned int D3dxHeaderSdkLayout(unsigned int* puOut, unsigned int uMax);

namespace
{
const unsigned int kSpecials[] = {
    0x00000000u, 0x80000000u, 0x00000001u, 0x80000001u, 0x007FFFFFu, 0x807FFFFFu, 0x00800000u, 0x80800000u,
    0x7F7FFFFFu, 0xFF7FFFFFu, 0x7F800000u, 0xFF800000u, 0x7FC00000u, 0xFFC00000u, 0x7F800001u, 0xFF800001u,
    0x7FBFFFFFu, 0xFFBFFFFFu, 0x7FC00001u, 0xFFC00001u, 0x7FFFFFFFu, 0xFFFFFFFFu, 0x7FA5A5A5u, 0xFFE12345u,
    0x3F800000u, 0xBF800000u, 0x3F000000u, 0x28800000u, 0x287FFFFFu, 0x34000000u, 0x1F800000u, 0x5F800000u,
};

const unsigned int kCases = 65536;
const unsigned int kMaxWords = 32;

unsigned int NextWord(unsigned int& uState)
{
    uState ^= uState << 13;
    uState ^= uState >> 17;
    uState ^= uState << 5;
    return uState;
}

unsigned int InputWord(unsigned int& uState, unsigned int uCase)
{
    const unsigned int uPick = NextWord(uState);
    const unsigned int uRaw = NextWord(uState);
    const unsigned int uSpecialCount = sizeof(kSpecials) / sizeof(kSpecials[0]);
    if (uCase < uSpecialCount * uSpecialCount)
    {
        return kSpecials[(uPick >> 8) % uSpecialCount];
    }
    switch (uPick & 3)
    {
    case 0:
        return kSpecials[(uPick >> 8) % uSpecialCount];
    case 1:
        return (uRaw & 0x807FFFFFu) | (((uPick >> 4) % 32 + 112) << 23);
    default:
        return uRaw;
    }
}
}

TEST_CASE_NAMED(FD3dxHeaderTest1, "Unit::D3dxHeader::engine math header layouts equal the sdk header", "[ProductFilter]")
{
    unsigned int auSdk[256];
    unsigned int auEngine[256];
    const unsigned int uSdk = D3dxHeaderSdkLayout(auSdk, 256);
    const unsigned int uEngine = D3dxHeaderEngineLayout(auEngine, 256);
    REQUIRE(uSdk <= 256);
    REQUIRE(uSdk == uEngine);
    for (unsigned int i = 0; i < uSdk; ++i)
    {
        INFO("layout word " << i << " sdk " << auSdk[i] << " engine " << auEngine[i]);
        CHECK(auSdk[i] == auEngine[i]);
    }
    CHECK(auEngine[0] == 12);
    CHECK(__alignof(D3DXMATRIXA16) == 16);
    CHECK(__alignof(_D3DXMATRIXA16) == 4);
}

TEST_CASE_NAMED(FD3dxHeaderTest2, "Unit::D3dxHeader::engine math header inline bodies give the sdk bits", "[ProductFilter]")
{
    unsigned int uSdkCount = 0;
    unsigned int uEngineCount = 0;
    const D3dxHeaderFn* pSdk = D3dxHeaderSdkFns(uSdkCount);
    const D3dxHeaderFn* pEngine = D3dxHeaderEngineFns(uEngineCount);
    REQUIRE(uSdkCount == uEngineCount);
    REQUIRE(uEngineCount == 22);
    for (unsigned int uFn = 0; uFn < uEngineCount; ++uFn)
    {
        const D3dxHeaderFn& kSdk = pSdk[uFn];
        const D3dxHeaderFn& kEngine = pEngine[uFn];
        REQUIRE(strcmp(kSdk.pcName, kEngine.pcName) == 0);
        REQUIRE(kEngine.uInWords <= kMaxWords);
        REQUIRE(kEngine.uOutWords <= kMaxWords);
        unsigned int uState = 0x9E3779B9u ^ (uFn * 0x85EBCA6Bu);
        unsigned int uDiffs = 0;
        unsigned int auIn[kMaxWords];
        unsigned int auOutSdk[kMaxWords];
        unsigned int auOutEngine[kMaxWords];
        char acFirst[512] = "";
        for (unsigned int uCase = 0; uCase < kCases; ++uCase)
        {
            for (unsigned int i = 0; i < kEngine.uInWords; ++i)
            {
                auIn[i] = InputWord(uState, uCase);
            }
            const unsigned int uVariant = uCase % kEngine.uVariants;
            memset(auOutSdk, 0x5A, sizeof(auOutSdk));
            memset(auOutEngine, 0x5A, sizeof(auOutEngine));
            kSdk.pfnEval(auIn, uVariant, auOutSdk);
            kEngine.pfnEval(auIn, uVariant, auOutEngine);
            if (memcmp(auOutSdk, auOutEngine, kEngine.uOutWords * sizeof(unsigned int)) != 0)
            {
                if (uDiffs == 0)
                {
                    int iAt = _snprintf(acFirst, sizeof(acFirst), "case %u variant %u in", uCase, uVariant);
                    for (unsigned int i = 0; i < kEngine.uInWords && i < 10 && iAt > 0; ++i)
                    {
                        iAt += _snprintf(acFirst + iAt, sizeof(acFirst) - iAt, " %08X", auIn[i]);
                    }
                    for (unsigned int i = 0; i < kEngine.uOutWords && i < 4 && iAt > 0; ++i)
                    {
                        iAt += _snprintf(acFirst + iAt, sizeof(acFirst) - iAt, " sdk %08X engine %08X", auOutSdk[i],
                                         auOutEngine[i]);
                    }
                    acFirst[sizeof(acFirst) - 1] = 0;
                }
                ++uDiffs;
            }
        }
        MESSAGE("d3dx header " << kEngine.pcName << " diffs=" << uDiffs);
        INFO(kEngine.pcName << " " << acFirst);
        CHECK(uDiffs == 0);
    }
}

TEST_CASE_NAMED(FD3dxHeaderTest3, "Unit::D3dxHeader::engine aligned matrix arrays are 16-aligned", "[ProductFilter]")
{
    unsigned int uSdkCount = 0;
    unsigned int uEngineCount = 0;
    const D3dxHeaderFn* pSdk = D3dxHeaderSdkFns(uSdkCount);
    const D3dxHeaderFn* pEngine = D3dxHeaderEngineFns(uEngineCount);
    REQUIRE(uEngineCount > 0);
    const D3dxHeaderFn& kSdk = pSdk[uSdkCount - 1];
    const D3dxHeaderFn& kEngine = pEngine[uEngineCount - 1];
    REQUIRE(strcmp(kEngine.pcName, "MatrixA16New") == 0);
    for (unsigned int uCase = 0; uCase < 64; ++uCase)
    {
        const unsigned int uIn = uCase;
        unsigned int auSdk[2];
        unsigned int auEngine[2];
        kSdk.pfnEval(&uIn, 0, auSdk);
        kEngine.pfnEval(&uIn, 0, auEngine);
        INFO("case " << uCase);
        CHECK(auSdk[0] == 0);
        CHECK(auSdk[1] == 1);
        CHECK(auEngine[0] == 0);
        CHECK(auEngine[1] == 1);
    }
}
