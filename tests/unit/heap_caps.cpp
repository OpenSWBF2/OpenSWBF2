#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"
#include "RedEngineFL/Memory/RedScriptLimits.h"
#include "mimalloc/include/mimalloc.h"
#include "testutil.h"

namespace
{

alignas(16) char sacCapsArena[0x10000];
alignas(16) char sacCapsSecond[0x1000];
__declspec(align(64)) char sacCapsExact[0x2000];
alignas(16) char sacCapsAgn16[0x10000];
alignas(16) char sacCapsAgn4[0x10000];

int siFailHeap;
unsigned int suFailSize;
int siFailCalls;

void CaptureFailure(int heap, unsigned int size)
{
    siFailHeap = heap;
    suFailSize = size;
    ++siFailCalls;
}

class FailureCapture
{
public:
    FailureCapture() : mpSaved(OnFailure)
    {
        siFailHeap = -1;
        suFailSize = 0;
        siFailCalls = 0;
        OnFailure = CaptureFailure;
    }

    ~FailureCapture()
    {
        OnFailure = mpSaved;
    }

private:
    void (*mpSaved)(int heap, unsigned int size);
};

class ScratchHeap
{
public:
    ScratchHeap(char* pStart, char* pEnd, unsigned int uAlign, const char* pcName)
        : miHeap(RedCreateHeap(pStart, pEnd, uAlign, pcName))
    {
    }

    ~ScratchHeap()
    {
        if (miHeap >= 0)
        {
            RedDestroyHeap(miHeap);
        }
    }

    int miHeap;
};

RedHeapStats CapsStats(int iHeap)
{
    RedHeapStats kStats;
    memset(&kStats, 0, sizeof(kStats));
    REQUIRE(RedGetHeapStats(iHeap, &kStats));
    return kStats;
}

class HeapCapScope
{
public:
    ~HeapCapScope()
    {
        for (int k = 0; k < 8; ++k)
        {
            RedNoteHeapCap(k, 0);
        }
        RedHeapCapCloseWindow();
    }
};

}

TEST_CASE_NAMED(FHeapCapsTest4, "Unit::HeapCaps::wrapping heap request fails", "[EngineFilter]")
{
    ScratchHeap kScratch(sacCapsArena, sacCapsArena + sizeof(sacCapsArena), 0x10, "CapsWrap");
    const int iH = kScratch.miHeap;
    REQUIRE(iH >= 0);
    FailureCapture kCapture;
    const unsigned int uAllocs = CapsStats(iH).uAllocs;
    int iExpectFails = 3;
    if (sizeof(size_t) > sizeof(unsigned int))
    {
        const size_t uPastUint = (size_t)UINT_MAX + 1;
        CHECK(!RedAllocFromHeap(iH, uPastUint, false));
        CHECK(!RedAllocFromHeap(iH, uPastUint + 0x10, false));
        iExpectFails += 2;
    }
    CHECK(!RedAllocFromHeap(iH, (size_t)~0u - (0xF + 0x10) + 1, false));
    CHECK(!RedAllocFromHeap(iH, 0xFFFFFFF0u, false));
    CHECK(!RedAllocFromHeap(iH, SIZE_MAX, true));
    CHECK(!RedAllocFromHeap(iH, 0xFFFFFFFFu, true));
    CHECK(CapsStats(iH).uAllocs == uAllocs);
    CHECK(siFailCalls == iExpectFails + 1);
    CHECK(siFailHeap == iH);
    CHECK(suFailSize == 0xFFFFFFFFu);
}
