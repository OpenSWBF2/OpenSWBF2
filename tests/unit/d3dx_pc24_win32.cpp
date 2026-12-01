#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "unit/d3dx_corpus.h"

#include <float.h>

#include "testutil.h"

TEST_CASE_NAMED(FD3dxPc24Test1, "Unit::D3dxPort::d3dx port equals the x86 d3dx9 dll at 24-bit precision", "[ProductFilter]")
{
    WatchdogArm("d3dx dll corpus pc24");
    unsigned int uBefore = 0;
    REQUIRE(_controlfp_s(&uBefore, 0, 0) == 0);
    CHECK((uBefore & _MCW_PC) == _PC_53);
    D3dxCompareWithReference("d3dx dll pc24", D3dxCompareBlockPc24, false);
    unsigned int uAfter = 0;
    REQUIRE(_controlfp_s(&uAfter, 0, 0) == 0);
    CHECK(uAfter == uBefore);
}

TEST_CASE_NAMED(FD3dxPc24Test2, "Unit::D3dxPort::d3dx port matches cpu pins at 24-bit precision", "[ProductFilter]")
{
    WatchdogArm("d3dx cpu pins pc24");
    unsigned int uBefore = 0;
    REQUIRE(_controlfp_s(&uBefore, 0, 0) == 0);
    std::vector<D3dxCpuPin> vPins;
    std::string sWhy;
    if (!D3dxReadCpuPins(vPins, sWhy))
    {
        FAIL(sWhy);
    }
    const std::string sSuffix = D3DX_PC24_SUFFIX;
    unsigned int uRows = 0;
    for (size_t i = 0; i < vPins.size(); ++i)
    {
        const std::string& sName = vPins[i].sName;
        if (sName.size() <= sSuffix.size() || sName.compare(sName.size() - sSuffix.size(), sSuffix.size(), sSuffix) != 0)
        {
            continue;
        }
        INFO(sName);
        const D3dxCorpusFn* pFn = D3dxCorpusFind(sName.substr(0, sName.size() - sSuffix.size()).c_str());
        REQUIRE(pFn != nullptr);
        REQUIRE(pFn->pfnPort != nullptr);
        CHECK(vPins[i].uCases == D3DX_CORPUS_CASES);
        unsigned int uHash = 0;
        if (!D3dxCorpusHashBlocks(*pFn, pFn->pfnPort, D3dxEvalBlockPc24, uHash, sWhy))
        {
            FAIL(sWhy);
        }
        printf("d3dx cpu pin %s port=%08X pin=%08X\n", sName.c_str(), uHash, vPins[i].uHash);
        CHECK(uHash == vPins[i].uHash);
        ++uRows;
    }
    CHECK(uRows == 2);
    unsigned int uAfter = 0;
    REQUIRE(_controlfp_s(&uAfter, 0, 0) == 0);
    CHECK(uAfter == uBefore);
}
