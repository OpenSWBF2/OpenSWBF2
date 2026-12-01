#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "unit/d3dx_corpus.h"

#include "testutil.h"

TEST_CASE_NAMED(FD3dxPortTest1, "Unit::D3dxPort::d3dx port matches pinned x86 bits", "[ProductFilter]")
{
    WatchdogArm("d3dx pinned corpus");
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    unsigned int uPinned = 0;
    for (unsigned int f = 0; f < uCount; ++f)
    {
        const D3dxCorpusFn& kFn = pFns[f];
        if (!kFn.bPinned)
        {
            continue;
        }
        INFO(kFn.pcName);
        REQUIRE(kFn.pfnPort != nullptr);
        ++uPinned;
        unsigned int uCases = 0;
        unsigned int uPin = 0;
        REQUIRE(D3dxReadPin(kFn.pcName, uCases, uPin));
        CHECK(uCases == D3DX_CORPUS_CASES);
        const unsigned int uHash = D3dxCorpusHash(kFn, kFn.pfnPort);
        printf("d3dx pin %s port=%08X pin=%08X\n", kFn.pcName, uHash, uPin);
        CHECK(uHash == uPin);
    }
    CHECK(uPinned == 5);
}

namespace
{
std::string Hex(const unsigned int* puWords, unsigned int uCount)
{
    std::string s;
    char acWord[12];
    for (unsigned int i = 0; i < uCount; ++i)
    {
        _snprintf(acWord, sizeof(acWord), i ? " %08X" : "%08X", puWords[i]);
        acWord[sizeof(acWord) - 1] = 0;
        s += acWord;
    }
    return s;
}

struct ReferenceScope
{
    ~ReferenceScope()
    {
        D3dxReferenceClose();
    }
};
}

bool D3dxCompareBlock(unsigned int uFunction, unsigned int uBlock, std::vector<unsigned int>& vIn,
                      std::vector<unsigned int>& vRef, std::vector<unsigned int>& vPort, std::string& sWhy)
{
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    if (uFunction >= uCount || !D3dxReferenceBlock(uFunction, uBlock, vRef, sWhy))
    {
        return false;
    }
    const D3dxCorpusFn& kFn = pFns[uFunction];
    const unsigned int uFirst = uBlock * D3DX_CORPUS_BLOCK;
    vIn.resize((size_t)D3DX_CORPUS_BLOCK * kFn.uInWords);
    D3dxCorpusInputs(kFn, uFirst, D3DX_CORPUS_BLOCK, &vIn[0]);
    D3dxEvalBlock(kFn, kFn.pfnPort, uFirst, vIn, vPort);
    return true;
}

void D3dxCompareWithReference(const char* pcLabel, D3dxCompareBlockFn pfnBlock, bool bCheckPins)
{
    ReferenceScope kScope;
    std::string sWhy;
    if (!D3dxReferenceOpen(sWhy))
    {
        FAIL(sWhy);
    }
    printf("d3dx reference %s\n", D3dxReferenceSource().c_str());
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    unsigned int uCompared = 0;
    for (unsigned int f = 0; f < uCount; ++f)
    {
        const D3dxCorpusFn& kFn = pFns[f];
        INFO(kFn.pcName);
        if (!kFn.pfnPort)
        {
            FAIL_CHECK(std::string("no port evaluator for ") + kFn.pcName);
            continue;
        }
        WatchdogArm(kFn.pcName);
        ++uCompared;
        std::vector<unsigned int> in;
        std::vector<unsigned int> outRef;
        std::vector<unsigned int> outPort;
        unsigned int uDiffs = 0;
        unsigned int uRefHash = 2166136261u;
        std::string sFirst;
        for (unsigned int uFirst = 0; uFirst < D3DX_CORPUS_CASES; uFirst += D3DX_CORPUS_BLOCK)
        {
            if (!pfnBlock(f, uFirst / D3DX_CORPUS_BLOCK, in, outRef, outPort, sWhy))
            {
                FAIL(sWhy);
            }
            for (unsigned int c = 0; c < D3DX_CORPUS_BLOCK; ++c)
            {
                const unsigned int* puIn = &in[(size_t)c * kFn.uInWords];
                const unsigned int* puRef = &outRef[(size_t)c * kFn.uOutWords];
                const unsigned int* puPort = &outPort[(size_t)c * kFn.uOutWords];
                const unsigned int uVariant = D3dxCorpusVariant(kFn, uFirst + c);
                uRefHash = D3dxFnv1a(uRefHash, puRef, kFn.uOutWords);
                if (memcmp(puPort, puRef, kFn.uOutWords * sizeof(unsigned int)) != 0)
                {
                    if (uDiffs == 0)
                    {
                        char acHead[64];
                        _snprintf(acHead, sizeof(acHead), "case %u variant %u in ", uFirst + c, uVariant);
                        acHead[sizeof(acHead) - 1] = 0;
                        sFirst = std::string(acHead) + Hex(puIn, kFn.uInWords) + " dll " +
                                 Hex(puRef, kFn.uOutWords) + " port " + Hex(puPort, kFn.uOutWords);
                    }
                    ++uDiffs;
                }
            }
        }
        printf("%s %s diffs=%u\n", pcLabel, kFn.pcName, uDiffs);
        INFO(sFirst);
        CHECK(uDiffs == 0);
        if (bCheckPins && kFn.bPinned)
        {
            unsigned int uCases = 0;
            unsigned int uPin = 0;
            REQUIRE(D3dxReadPin(kFn.pcName, uCases, uPin));
            CHECK(uCases == D3DX_CORPUS_CASES);
            CHECK(uRefHash == uPin);
        }
    }
    CHECK(uCompared == 13);
}

TEST_CASE_NAMED(FD3dxPortTest2, "Unit::D3dxPort::d3dx port equals the x86 d3dx9 dll", "[ProductFilter]")
{
    WatchdogArm("d3dx dll corpus");
    D3dxCompareWithReference("d3dx dll", D3dxCompareBlock, true);
}
