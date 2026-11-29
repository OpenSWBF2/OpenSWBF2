#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <algorithm>
#include <string.h>
#include <string>
#include <utility>
#include <vector>

#include "testutil.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "RedEngineFL/Memory/RedScriptLimits.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Battlefront2/Source/GameMemory.h"
#include "Battlefront2/Source/LuaMemory.h"

TEST_CASE_NAMED(FMemoryPoolTest1, "Unit::MemoryPool::memory pool tracks peak and grown chunks", "[EngineFilter]")
{
    MemoryPool kPool("t1peak", 16);
    kPool.Create(2, 16, 0);
    void* apBlock[3];
    for (int i = 0; i < 3; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    kPool.Free(apBlock[2]);
    kPool.Free(apBlock[1]);
    CHECK(kPool.GetPeak() == 3);
    CHECK(kPool.GetGrown() == 1);
    CHECK(kPool.mUsed == 1);
    kPool.Free(apBlock[0]);
    CHECK(kPool.mUsed == 0);
    CHECK(kPool.GetPeak() == 3);
}

TEST_CASE_NAMED(FMemoryPoolTest2, "Unit::MemoryPool::memory pool set copies stats", "[EngineFilter]")
{
    MemoryPool kSource("t1setsrc", 16);
    kSource.Create(2, 16, 0);
    void* apBlock[3];
    for (int i = 0; i < 3; ++i)
    {
        apBlock[i] = kSource.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    kSource.mFullReported = true;
    kSource.mFullReportedStrict = true;
    MemoryPool kAlias("t1setdst", 16);
    REQUIRE(!kAlias.mCountGiven);
    kAlias.Set(kSource);
    CHECK(kAlias.GetPeak() == 3);
    CHECK(kAlias.GetGrown() == 1);
    CHECK(kAlias.mFullReported);
    CHECK(kAlias.mFullReportedStrict);
    CHECK(kAlias.mCountGiven);
    for (int i = 0; i < 3; ++i)
    {
        kSource.Free(apBlock[i]);
    }
}

TEST_CASE_NAMED(FMemoryPoolTest3, "Unit::MemoryPool::memory pool stats survive reset and destroy for the exit report", "[EngineFilter]")
{
    MemoryPool kPool("t1destroy", 16);
    kPool.Create(2, 16, 0);
    void* apBlock[3];
    for (int i = 0; i < 3; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    kPool.mFullReported = true;
    for (int i = 0; i < 3; ++i)
    {
        kPool.Free(apBlock[i]);
    }
    kPool.Destroy();
    CHECK(kPool.GetPeak() == 3);
    CHECK(kPool.GetGrown() == 1);
    CHECK(kPool.mFullReported);
    kPool.Reset();
    CHECK(kPool.GetPeak() == 3);
    CHECK(kPool.GetGrown() == 1);
    CHECK(kPool.mFullReported);
    kPool.ClearStats();
    CHECK(kPool.GetPeak() == 0);
    CHECK(kPool.GetGrown() == 0);
    CHECK(!kPool.mFullReported);
}

namespace
{

void DestroyAllOf(MemoryPool& rPool)
{
    PblList<MemoryPool>* pList = GetMemoryPoolList();
    std::vector<MemoryPool*> vOthers;
    for (PblList<MemoryPool>::Itor itor(*pList); itor; ++itor)
    {
        if ((MemoryPool*)itor != &rPool)
        {
            vOthers.push_back(itor);
        }
    }
    for (size_t i = 0; i < vOthers.size(); ++i)
    {
        pList->Remove(&vOthers[i]->mNode);
    }
    REQUIRE(pList->GetCount() == 1);
    const bool bOldExpansion = MemoryPool::sErrorOnExpansion;
    const bool bOldPostLoad = MemoryPool::sErrorOnExpansionPostLoad;
    MemoryPool::DestroyAll();
    MemoryPool::sErrorOnExpansion = bOldExpansion;
    MemoryPool::sErrorOnExpansionPostLoad = bOldPostLoad;
    for (size_t i = 0; i < vOthers.size(); ++i)
    {
        pList->AddLast(&vOthers[i]->mNode, vOthers[i]);
    }
}

}

TEST_CASE_NAMED(FMemoryPoolTest4, "Unit::MemoryPool::memory pool stats reset on destroy all", "[EngineFilter]")
{
    MemoryPool kPool("t1destroyall", 16);
    kPool.mPeak = 5;
    kPool.mGrown = 2;
    kPool.mFullReported = true;
    REQUIRE(!kPool.mPool);
    DestroyAllOf(kPool);
    CHECK(kPool.GetPeak() == 0);
    CHECK(kPool.GetGrown() == 0);
    CHECK(!kPool.mFullReported);
}

TEST_CASE_NAMED(FMemoryPoolTest5, "Unit::MemoryPool::memory pool full line logs once on growth", "[EngineFilter]")
{
    MemoryPool kPool("t1full", 16);
    kPool.Create(2, 16, 0);
    LogCapture capture;
    void* apBlock[4];
    for (int i = 0; i < 4; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    CHECK(capture.Count("Memory pool \"t1full\" is full; raise count to at least 3") == 1);
    CHECK(capture.Count("t1full\" is full") == 1);
    for (int i = 0; i < 4; ++i)
    {
        kPool.Free(apBlock[i]);
    }
}

TEST_CASE_NAMED(FMemoryPoolTest6, "Unit::MemoryPool::memory pool full line logs once when gated", "[EngineFilter]")
{
    MemoryPool kPool("t1gated", 16);
    kPool.Create(2, 16, 0);
    void* apBlock[2];
    {
        LogCapture capture;
        for (int i = 0; i < 2; ++i)
        {
            apBlock[i] = kPool.Allocate(16);
            REQUIRE(apBlock[i]);
        }
        CHECK(kPool.IsFull());
        CHECK(kPool.IsFull());
        CHECK(kPool.IsFull());
        CHECK(!kPool.IsSufficientSpace(1));
        CHECK(capture.Count("t1gated\" is full") == 1);
        CHECK(capture.Count("Memory pool \"t1gated\" is full; raise count to at least 3") == 1);
        for (int i = 0; i < 2; ++i)
        {
            kPool.Free(apBlock[i]);
        }
    }
    kPool.Destroy();
    kPool.ClearStats();
    kPool.Create(2, 16, 0);
    {
        LogCapture capture;
        for (int i = 0; i < 2; ++i)
        {
            apBlock[i] = kPool.Allocate(16);
            REQUIRE(apBlock[i]);
        }
        CHECK(kPool.IsFull());
        CHECK(capture.Count("t1gated\" is full") == 1);
        for (int i = 0; i < 2; ++i)
        {
            kPool.Free(apBlock[i]);
        }
    }
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest7, "Unit::MemoryPool::memory pool full line is error when strict", "[EngineFilter]")
{
    MemoryPool kPool("t1strict", 16);
    kPool.Create(2, 16, 0);
    void* apBlock[3];
    {
        AddExpectedError("Memory pool \"t1strict\" is full; raise count to at least 3");
        MemoryPool::sErrorOnExpansionPostLoad = true;
        for (int i = 0; i < 3; ++i)
        {
            apBlock[i] = kPool.Allocate(16);
            REQUIRE(apBlock[i]);
        }
        MemoryPool::sErrorOnExpansionPostLoad = false;
    }
    for (int i = 0; i < 3; ++i)
    {
        kPool.Free(apBlock[i]);
    }
}

TEST_CASE_NAMED(FMemoryPoolTest8, "Unit::MemoryPool::memory pool full line escalates once when strict arms after a load report", "[EngineFilter]")
{
    MemoryPool kPool("t1escalate", 16);
    kPool.Create(2, 16, 0);
    void* apBlock[2];
    for (int i = 0; i < 2; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    {
        LogCapture capture;
        CHECK(kPool.IsFull());
        CHECK(capture.Count("t1escalate\" is full") == 1);
    }
    {
        LogCapture capture;
        AddExpectedError("Memory pool \"t1escalate\" is full; raise count to at least 3");
        MemoryPool::sErrorOnExpansionPostLoad = true;
        CHECK(kPool.IsFull());
        CHECK(kPool.IsFull());
        CHECK(!kPool.IsSufficientSpace(1));
        MemoryPool::sErrorOnExpansionPostLoad = false;
        CHECK(capture.Count("t1escalate\" is full") == 1);
    }
    for (int i = 0; i < 2; ++i)
    {
        kPool.Free(apBlock[i]);
    }
    kPool.Destroy();
}

namespace
{

alignas(16) char sacHeapArena[0x2000];

RedHeapStats GetStats(int iHeap)
{
    RedHeapStats kStats;
    memset(&kStats, 0, sizeof(kStats));
    REQUIRE(RedGetHeapStats(iHeap, &kStats));
    return kStats;
}

void CreateAdjacentHeaps(int& iLow, int& iHigh)
{
    iLow = RedCreateHeap(sacHeapArena, sacHeapArena + 0x1000, 0x10, "T1Low");
    iHigh = RedCreateHeap(sacHeapArena + 0x1000, sacHeapArena + 0x2000, 0x10, "T1High");
    REQUIRE(iLow >= 0);
    REQUIRE(iHigh == iLow + 1);
}

}

TEST_CASE_NAMED(FMemoryPoolTest9, "Unit::MemoryPool::heap stats count used peak allocs and failures", "[EngineFilter]")
{
    const int iHeap = RedCreateHeap(sacHeapArena, sacHeapArena + sizeof(sacHeapArena), 0x10, "T1Stats");
    REQUIRE(iHeap >= 0);
    RedHeapStats kStats = GetStats(iHeap);
    CHECK(kStats.uUsed == 0);
    CHECK(kStats.uAllocs == 0);
    CHECK(kStats.uFailed == 0);
    CHECK(kStats.uCap == RedGetHeapSize(iHeap));
    void* p1 = RedAllocFromHeap(iHeap, 100, false);
    void* p2 = RedAllocFromHeap(iHeap, 200, false);
    void* p3 = RedAllocFromHeap(iHeap, 300, true);
    REQUIRE(p1);
    REQUIRE(p2);
    REQUIRE(p3);
    const unsigned int uPeakUsed = GetStats(iHeap).uUsed;
    RedFreeToHeap(iHeap, p2, 0);
    kStats = GetStats(iHeap);
    CHECK(kStats.uPeak == uPeakUsed);
    CHECK(kStats.uPeak >= kStats.uUsed);
    CHECK(kStats.uAllocs == 3);
    CHECK(kStats.uFailed == 0);
    CHECK(!RedAllocFromHeap(iHeap, sizeof(sacHeapArena) * 2, false));
    kStats = GetStats(iHeap);
    CHECK(kStats.uFailed == 1);
    CHECK(kStats.uAllocs == 3);
    RedFreeToHeap(iHeap, p1, 0);
    RedFreeToHeap(iHeap, p3, 0);
    kStats = GetStats(iHeap);
    CHECK(kStats.uUsed == 0);
    RedDestroyHeap(iHeap);
    CHECK(!RedGetHeapStats(iHeap, &kStats));
    CHECK(!RedGetHeapStats(-1, &kStats));
    CHECK(!RedGetHeapStats(64, &kStats));
}

TEST_CASE_NAMED(FMemoryPoolTest10, "Unit::MemoryPool::heap stats survive move heap end", "[EngineFilter]")
{
    int iLow = -1;
    int iHigh = -1;
    CreateAdjacentHeaps(iLow, iHigh);
    void* pLow = RedAllocFromHeap(iLow, 100, false);
    void* pHigh = RedAllocFromHeap(iHigh, 100, true);
    REQUIRE(pLow);
    REQUIRE(pHigh);
    const RedHeapStats kLowBefore = GetStats(iLow);
    const RedHeapStats kHighBefore = GetStats(iHigh);
    RedMoveHeapEnd(iLow, 64);
    CHECK(RedGetHeapSize(iLow) == 0x1040);
    CHECK(RedGetHeapSize(iHigh) == 0xFC0);
    RedMoveHeapEnd(iLow, -64);
    CHECK(RedGetHeapSize(iLow) == 0x1000);
    CHECK(RedGetHeapSize(iHigh) == 0x1000);
    const RedHeapStats kLowAfter = GetStats(iLow);
    const RedHeapStats kHighAfter = GetStats(iHigh);
    CHECK(kLowAfter.uUsed == kLowBefore.uUsed);
    CHECK(kHighAfter.uUsed == kHighBefore.uUsed);
    CHECK(kLowAfter.uAllocs == kLowBefore.uAllocs);
    CHECK(kHighAfter.uAllocs == kHighBefore.uAllocs);
    CHECK(kLowAfter.uPeak == kLowBefore.uPeak);
    CHECK(kHighAfter.uPeak == kHighBefore.uPeak);
    RedFreeToHeap(iLow, pLow, 0);
    RedFreeToHeap(iHigh, pHigh, 0);
    CHECK(GetStats(iLow).uUsed == 0);
    CHECK(GetStats(iHigh).uUsed == 0);
    RedDestroyHeap(iHigh);
    RedDestroyHeap(iLow);
}

TEST_CASE_NAMED(FMemoryPoolTest11, "Unit::MemoryPool::move heap end refuses a failed allocation", "[EngineFilter]")
{
    int iLow = -1;
    int iHigh = -1;
    CreateAdjacentHeaps(iLow, iHigh);
    void* pFill = RedAllocFromHeap(iHigh, RedGetHeapFree(iHigh) - 0x10, false);
    REQUIRE(pFill);
    REQUIRE(RedGetHeapFree(iHigh) == 0);
    void* pFillLow = RedAllocFromHeap(iLow, RedGetHeapFree(iLow) - 0x10, false);
    REQUIRE(pFillLow);
    REQUIRE(RedGetHeapFree(iLow) == 0);
    const unsigned int uLowSize = RedGetHeapSize(iLow);
    const unsigned int uHighSize = RedGetHeapSize(iHigh);
    RedMoveHeapEnd(iLow, 0);
    RedMoveHeapEnd(iLow, 16);
    RedMoveHeapEnd(iLow, 64);
    CHECK(RedGetHeapSize(iLow) == uLowSize);
    RedMoveHeapEnd(iLow, -16);
    RedMoveHeapEnd(iLow, -64);
    CHECK(RedGetHeapSize(iLow) == uLowSize);
    CHECK(RedGetHeapSize(iHigh) == uHighSize);
    RedFreeToHeap(iLow, pFillLow, 0);
    RedFreeToHeap(iHigh, pFill, 0);
    RedDestroyHeap(iHigh);
    RedDestroyHeap(iLow);
}

TEST_CASE_NAMED(FMemoryPoolTest12, "Unit::MemoryPool::move heap end moves only the aligned block it transfers", "[EngineFilter]")
{
    int iLow = -1;
    int iHigh = -1;
    CreateAdjacentHeaps(iLow, iHigh);
    RedMoveHeapEnd(iLow, 40);
    CHECK(RedGetHeapSize(iLow) == 0x1020);
    CHECK(RedGetHeapSize(iHigh) == 0xFE0);
    CHECK(RedGetHeapFree(iLow) == RedGetHeapSize(iLow));
    CHECK(RedGetHeapFree(iHigh) == RedGetHeapSize(iHigh));
    RedMoveHeapEnd(iLow, -40);
    CHECK(RedGetHeapSize(iLow) == 0x1000);
    CHECK(RedGetHeapSize(iHigh) == 0x1000);
    CHECK(RedGetHeapFree(iLow) == RedGetHeapSize(iLow));
    CHECK(RedGetHeapFree(iHigh) == RedGetHeapSize(iHigh));
    void* pLow = RedAllocFromHeap(iLow, RedGetHeapFree(iLow) - 0x10, false);
    REQUIRE(pLow);
    RedFreeToHeap(iLow, pLow, 0);
    CHECK(RedGetHeapFree(iLow) == RedGetHeapSize(iLow));
    RedDestroyHeap(iHigh);
    RedDestroyHeap(iLow);
}

TEST_CASE_NAMED(FMemoryPoolTest13, "Unit::MemoryPool::memory pool refuses a request larger than its block", "[EngineFilter]")
{
    MemoryPool kPool("t1refuse", 24);
    kPool.Create(8, 24, 0);
    REQUIRE(kPool.GetSize() == 24);
    {
        LogCapture capture;
        CHECK(kPool.Allocate(32) == (void*)0);
        CHECK(kPool.mUsed == 0);
        CHECK(capture.Count("Memory pool \"t1refuse\" refused size 32 block 24") == 1);
    }
    void* pFull = kPool.Allocate(24);
    void* pSmall = kPool.Allocate(16);
    REQUIRE(pFull);
    REQUIRE(pSmall);
    CHECK(kPool.mUsed == 2);
    kPool.Free(pSmall);
    kPool.Free(pFull);
    {
        LogCapture capture;
        CHECK(kPool.AllocateAt(kPool.mFree, 25) == (void*)0);
        CHECK(kPool.AllocateRun(2, 48) == (void*)0);
        CHECK(kPool.mUsed == 0);
        CHECK(capture.Count("Memory pool \"t1refuse\" refused size 25 block 24") == 1);
        CHECK(capture.Count("Memory pool \"t1refuse\" refused size 48 block 24") == 1);
    }
    void* pAt = kPool.AllocateAt(kPool.mFree, 24);
    REQUIRE(pAt);
    void* pRun = kPool.AllocateRun(2, 24);
    REQUIRE(pRun);
    CHECK(kPool.mUsed == 3);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest14, "Unit::MemoryPool::memory pool create refuses overflowing count", "[EngineFilter]")
{
    MemoryPool kPool("t1ovf", 16);
    {
        LogCapture capture;
        kPool.Create(0x40000001, 16, 0);
        CHECK(!kPool.mPool);
        CHECK(!kPool.mFree);
        CHECK(kPool.mCount == 0);
        CHECK(capture.Count("Memory pool \"t1ovf\" refused count 1073741825 size 16") == 1);
    }
    CHECK(kPool.GetGrow() == 4);
    kPool.SetCount(0x40000001);
    {
        LogCapture capture;
        void* pFirst = kPool.Allocate(16);
        void* pSecond = kPool.Allocate(16);
        REQUIRE(pFirst);
        REQUIRE(pSecond);
        CHECK(kPool.mPool == pFirst);
        CHECK(kPool.mCount == kPool.GetGrow());
        CHECK(kPool.mUsed == 2);
        CHECK(!kPool.IsPresent((char*)kPool.mPool + kPool.GetGrow() * 16));
        CHECK(capture.Count("Memory pool \"t1ovf\" refused count 1073741825 size 16") == 1);
        CHECK(capture.Count("t1ovf\" refused growth") == 0);
        kPool.Free(pSecond);
        kPool.Free(pFirst);
    }
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest15, "Unit::MemoryPool::memory pool create refuses count over ceiling", "[EngineFilter]")
{
    const unsigned int uOver = RedScriptLimits::kPoolEntryBytesMax / 16 + 1;
    MemoryPool kPool("t1ceil", 16);
    {
        LogCapture capture;
        kPool.Create(uOver, 16, 0);
        CHECK(!kPool.mPool);
        CHECK(!kPool.mFree);
        CHECK(capture.Count((std::string("Memory pool \"t1ceil\" refused count ") + std::to_string(uOver) + " size 16").c_str()) == 1);
    }
    {
        LogCapture capture;
        kPool.Create(RedScriptLimits::kPoolBytesMax / 16 / 1024, 16, 0);
        REQUIRE(kPool.mPool);
        CHECK(kPool.mCount == 1024);
        CHECK(capture.Count("t1ceil\" refused") == 0);
        void* pBlock = kPool.Allocate(16);
        CHECK(pBlock == kPool.mPool);
        kPool.Free(pBlock);
    }
    kPool.Destroy();
}

namespace
{

char sacTinyHeap[0x1000];
int siNoChunkLines;

void __cdecl CountNoChunk(int iSeverity, int iCategory, char const* pcLine)
{
    if (strstr(pcLine, "Memory pool \"t1nochunk\" chunk of 16000 bytes not allocated"))
    {
        ++siNoChunkLines;
    }
    TestLogObserver(iSeverity, iCategory, pcLine);
}

}

TEST_CASE_NAMED(FMemoryPoolTest16, "Unit::MemoryPool::memory pool create survives failed heap block", "[EngineFilter]")
{
    const int iHeap = RedCreateHeap(sacTinyHeap, sacTinyHeap + sizeof(sacTinyHeap), 0x10, "T1Tiny");
    REQUIRE(iHeap >= 0);
    MemoryPool kPool("t1nochunk", 16);
    siNoChunkLines = 0;
    RedLog::Observer pOldObserver = RedLog::gObserver;
    RedLog::gObserver = CountNoChunk;
    const int iOldHeap = RedSetCurrentHeap(iHeap);
    kPool.Create(1000, 16, 0);
    RedSetCurrentHeap(iOldHeap);
    RedLog::gObserver = pOldObserver;
    CHECK(!kPool.mPool);
    CHECK(!kPool.mFree);
    CHECK(kPool.mCount == 0);
    CHECK(siNoChunkLines == 1);
    void* pBlock = kPool.Allocate(16);
    REQUIRE(pBlock);
    REQUIRE(kPool.mPool == pBlock);
    CHECK(siNoChunkLines == 1);
    CHECK(kPool.mCount == kPool.GetGrow());
    const char* pcChunk = (const char*)kPool.mPool;
    CHECK(kPool.IsPresent((void*)(pcChunk + (kPool.GetGrow() - 1) * 16)));
    CHECK(!kPool.IsPresent((void*)(pcChunk + kPool.GetGrow() * 16)));
    CHECK(!kPool.IsPresent((void*)(pcChunk + 999 * 16)));
    kPool.Free(pBlock);
    kPool.Destroy();
    RedDestroyHeap(iHeap);
}

TEST_CASE_NAMED(FMemoryPoolTest17, "Unit::MemoryPool::memory pool growth refuses overflowing grow", "[EngineFilter]")
{
    MemoryPool kPool("t1grow", 16);
    kPool.Create(1, 16, 0x10000001);
    void* pBlock = kPool.Allocate(16);
    REQUIRE(pBlock);
    {
        LogCapture capture;
        CHECK(!kPool.Allocate(16));
        CHECK(capture.Count("Memory pool \"t1grow\" refused growth 268435457 size 16") == 1);
    }
    CHECK(kPool.mCount == 1);
    CHECK(kPool.mUsed == 1);
    kPool.Free(pBlock);
    kPool.Destroy();
}

namespace
{

alignas(16) char sacChunkArena[0x8000];
alignas(16) char sacChunkOther[0x2000];

class ChunkHeap
{
public:
    explicit ChunkHeap(const char* pcName)
    {
        miHeap = RedCreateHeap(sacChunkArena, sacChunkArena + sizeof(sacChunkArena), 0x10, pcName);
        REQUIRE(miHeap >= 0);
        miOldHeap = RedSetCurrentHeap(miHeap);
    }

    ~ChunkHeap()
    {
        RedSetCurrentHeap(miOldHeap);
        RedDestroyHeap(miHeap);
    }

    int miHeap;
    int miOldHeap;
};

unsigned int ChunkNeed(unsigned int uBytes)
{
    const unsigned int uHdr = (0x10 + kRedTagBytes - 1) & ~0xFu;
    return (uBytes + 0x10 - 1 + uHdr) & ~0xFu;
}

void GrowTwice(MemoryPool& rPool, void** apBlock)
{
    rPool.Create(2, 16, 2);
    for (int i = 0; i < 6; ++i)
    {
        apBlock[i] = rPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    REQUIRE(rPool.GetGrown() == 2);
}

void CheckEveryChunkPresent(const MemoryPool& rPool, void* pOwnerPool, unsigned int uFirst)
{
    for (unsigned int i = 0; i < uFirst; ++i)
    {
        CHECK(rPool.IsPresent((char*)pOwnerPool + i * rPool.GetSize()));
    }
    CHECK(!rPool.IsPresent((char*)pOwnerPool + uFirst * rPool.GetSize()));
    for (const MemoryPool::GrowthChunk* pNode = rPool.mChunks; pNode != 0; pNode = pNode->pNext)
    {
        for (unsigned int i = 0; i < pNode->uCount; ++i)
        {
            CHECK(rPool.IsPresent((char*)pNode->pChunk + i * rPool.GetSize()));
        }
        CHECK(!rPool.IsPresent((char*)pNode->pChunk + pNode->uCount * rPool.GetSize()));
    }
}

}

TEST_CASE_NAMED(FMemoryPoolTest18, "Unit::MemoryPool::memory pool destroy frees every growth chunk", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkDestroy");
    const unsigned int uBefore = GetStats(kHeap.miHeap).uUsed;
    MemoryPool kPool("t1chunkdestroy", 16);
    void* apBlock[6];
    GrowTwice(kPool, apBlock);
    CHECK(GetStats(kHeap.miHeap).uUsed > uBefore);
    kPool.Destroy();
    CHECK(GetStats(kHeap.miHeap).uUsed == uBefore);
    CHECK(!kPool.mPool);
    CHECK(!kPool.mChunks);
}

TEST_CASE_NAMED(FMemoryPoolTest19, "Unit::MemoryPool::memory pool destructor frees every growth chunk", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkDtor");
    const unsigned int uBefore = GetStats(kHeap.miHeap).uUsed;
    {
        MemoryPool kPool("t1chunkdtor", 16);
        void* apBlock[6];
        GrowTwice(kPool, apBlock);
        CHECK(GetStats(kHeap.miHeap).uUsed > uBefore);
    }
    CHECK(GetStats(kHeap.miHeap).uUsed == uBefore);
}

TEST_CASE_NAMED(FMemoryPoolTest20, "Unit::MemoryPool::memory pool destroy all frees every growth chunk", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkAll");
    const unsigned int uBefore = GetStats(kHeap.miHeap).uUsed;
    MemoryPool kPool("t1chunkall", 16);
    void* apBlock[6];
    GrowTwice(kPool, apBlock);
    DestroyAllOf(kPool);
    CHECK(GetStats(kHeap.miHeap).uUsed == uBefore);
}

TEST_CASE_NAMED(FMemoryPoolTest21, "Unit::MemoryPool::memory pool is present covers every chunk and nothing else", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkPresent");
    void* pOther = RedAllocFromHeap(kHeap.miHeap, 16, 0);
    REQUIRE(pOther);
    MemoryPool kPool("t1chunkpresent", 16);
    void* apBlock[6];
    GrowTwice(kPool, apBlock);
    for (int j = 0; j < 6; ++j)
    {
        CHECK(kPool.IsPresent(apBlock[j]));
    }
    REQUIRE(kPool.mChunks);
    REQUIRE(kPool.mChunks->pNext);
    CHECK(!kPool.mChunks->pNext->pNext);
    CheckEveryChunkPresent(kPool, kPool.mPool, 2);
    CHECK(!kPool.IsPresent(pOther));
    kPool.Destroy();
    RedFreeToHeap(kHeap.miHeap, pOther, 0);
}

TEST_CASE_NAMED(FMemoryPoolTest22, "Unit::MemoryPool::memory pool first chunk keeps its own extent", "[EngineFilter]")
{
    MemoryPool kPool("t1chunkfirst", 16);
    kPool.Create(2, 16, 8);
    void* apBlock[3];
    for (int i = 0; i < 3; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    CHECK(kPool.mCount == 10);
    CHECK(kPool.mFirstCount == 2);
    CHECK(!kPool.IsPresent((char*)kPool.mPool + 2 * 16));
    CHECK(kPool.IsPresent((char*)kPool.mPool + 16));
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest23, "Unit::MemoryPool::memory pool view sees its chunks and frees nothing", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkView");
    const unsigned int uBefore = GetStats(kHeap.miHeap).uUsed;
    MemoryPool kOwner("t1chunkowner", 16);
    void* apBlock[6];
    GrowTwice(kOwner, apBlock);
    const unsigned int uGrown = GetStats(kHeap.miHeap).uUsed;
    MemoryPool::GrowthChunk* pOwnerHead = kOwner.mChunks;
    {
        MemoryPool kView("t1chunkview", 16);
        kView.Set(kOwner);
        for (int j = 0; j < 6; ++j)
        {
            CHECK(kView.IsPresent(apBlock[j]));
        }
        CheckEveryChunkPresent(kView, kOwner.mPool, 2);
        kView.Destroy();
        CHECK(GetStats(kHeap.miHeap).uUsed == uGrown);
    }
    CHECK(GetStats(kHeap.miHeap).uUsed == uGrown);
    CHECK(kOwner.mChunks == pOwnerHead);
    {
        MemoryPool kGrowing("t1chunkgrowing", 16);
        kGrowing.Set(kOwner);
        REQUIRE(!kGrowing.mFree);
        void* pViewBlock = kGrowing.Allocate(16);
        REQUIRE(pViewBlock);
        MemoryPool::GrowthChunk* pViewNode = kGrowing.mChunks;
        REQUIRE(pViewNode);
        CHECK(pViewNode != pOwnerHead);
        CHECK(pViewNode->pNext == pOwnerHead);
        CHECK(kOwner.mChunks == pOwnerHead);
        CHECK(kGrowing.IsPresent(pViewBlock));
        CHECK(!kOwner.IsPresent(pViewBlock));
        RedFreeToHeap(kHeap.miHeap, pViewNode->pChunk, 0);
        pViewNode->pNext = 0;
        kGrowing.mPoolOwner = true;
        kGrowing.Reset();
    }
    kOwner.Destroy();
    CHECK(GetStats(kHeap.miHeap).uUsed == uBefore);
}

TEST_CASE_NAMED(FMemoryPoolTest24, "Unit::MemoryPool::memory pool chunk charges reconcile with the heap", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkCharge");
    const unsigned int uBefore = GetStats(kHeap.miHeap).uUsed;
    MemoryPool kPool("t1chunkcharge", 16);
    void* apBlock[6];
    GrowTwice(kPool, apBlock);
    CHECK(GetStats(kHeap.miHeap).uUsed - uBefore == ChunkNeed(2 * 16) + ChunkNeed(2 * 16) + ChunkNeed(2 * 16));
    CHECK(kPool.GetCount() * kPool.GetSize() == 6 * 16);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest25, "Unit::MemoryPool::memory pool growth charges the pool's heap and not the current heap", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkOwnHeap");
    const int iOther = RedCreateHeap(sacChunkOther, sacChunkOther + sizeof(sacChunkOther), 0x10, "T1ChunkOther");
    REQUIRE(iOther >= 0);
    MemoryPool kPool("t1chunkownheap", 16);
    kPool.Create(2, 16, 2);
    REQUIRE(kPool.Allocate(16));
    REQUIRE(kPool.Allocate(16));
    const unsigned int uOwnBefore = GetStats(kHeap.miHeap).uUsed;
    const unsigned int uOtherBefore = GetStats(iOther).uUsed;
    RedSetCurrentHeap(iOther);
    void* pGrown = kPool.Allocate(16);
    RedSetCurrentHeap(kHeap.miHeap);
    CHECK(pGrown);
    CHECK(GetStats(kHeap.miHeap).uUsed - uOwnBefore == ChunkNeed(2 * 16));
    CHECK(GetStats(iOther).uUsed == uOtherBefore);
    kPool.Destroy();
    RedDestroyHeap(iOther);
}

TEST_CASE_NAMED(FMemoryPoolTest26, "Unit::MemoryPool::lua free routes a growth chunk block to its pool", "[EngineFilter]")
{
    const unsigned int uiSize = 13;
    LuaMemory::CreatePools(true);
    MemoryPool* pPool = LuaMemory::LocatePool(uiSize, 0);
    REQUIRE(pPool);
    std::vector<void*> vBlocks;
    while (pPool->mUsed < pPool->mCount)
    {
        void* pBlock = pPool->Allocate(uiSize);
        REQUIRE(pBlock);
        vBlocks.push_back(pBlock);
    }
    void* pGrown = pPool->Allocate(uiSize);
    REQUIRE(pGrown);
    REQUIRE(pPool->GetGrown() == 1);
    REQUIRE(pPool->mChunks);
    CHECK(LuaMemory::LocatePool(uiSize, pGrown) == pPool);
    const unsigned int uUsed = pPool->mUsed;
    Lua_Red_Free(pGrown, uiSize);
    CHECK(pPool->mUsed == uUsed - 1);
    void* pHeapBlock = RedAllocFromHeap(GameMemory::LuaHeap, uiSize, 0);
    REQUIRE(pHeapBlock);
    const unsigned int uHeapUsed = GetStats(GameMemory::LuaHeap).uUsed;
    CHECK(!LuaMemory::LocatePool(uiSize, pHeapBlock));
    Lua_Red_Free(pHeapBlock, uiSize);
    CHECK(pPool->mUsed == uUsed - 1);
    CHECK(GetStats(GameMemory::LuaHeap).uUsed < uHeapUsed);
    for (size_t i = 0; i < vBlocks.size(); ++i)
    {
        Lua_Red_Free(vBlocks[i], uiSize);
    }
    LuaMemory::Reset();
}

TEST_CASE_NAMED(FMemoryPoolTest27, "Unit::MemoryPool::memory pool destroy then re-create starts with no old chunks", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkAgain");
    const unsigned int uBefore = GetStats(kHeap.miHeap).uUsed;
    MemoryPool kPool("t1chunkagain", 16);
    kPool.Create(2, 16, 4);
    void* apBlock[3];
    for (int j = 0; j < 3; ++j)
    {
        apBlock[j] = kPool.Allocate(16);
        REQUIRE(apBlock[j]);
    }
    REQUIRE(kPool.mChunks);
    kPool.Destroy();
    kPool.Create(2, 16, 4);
    CHECK(!kPool.mChunks);
    CHECK(!kPool.IsPresent(apBlock[2]));
    kPool.Destroy();
    CHECK(GetStats(kHeap.miHeap).uUsed == uBefore);
}

TEST_CASE_NAMED(FMemoryPoolTest28, "Unit::MemoryPool::memory pool first growth of an empty pool is its first chunk", "[EngineFilter]")
{
    MemoryPool kPool("t1chunkempty", 16);
    kPool.Create(0, 16, 4);
    REQUIRE(!kPool.mPool);
    void* apBlock[5];
    {
        LogCapture capture;
        apBlock[0] = kPool.Allocate(16);
        REQUIRE(apBlock[0]);
        CHECK(capture.Count("t1chunkempty\" is full") == 0);
    }
    CHECK(kPool.mPool == apBlock[0]);
    CHECK(!kPool.mChunks);
    for (unsigned int i = 0; i < 4; ++i)
    {
        CHECK(kPool.IsPresent((char*)kPool.mPool + i * 16));
    }
    CHECK(!kPool.IsPresent((char*)kPool.mPool + 4 * 16));
    for (int i = 1; i < 4; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    {
        LogCapture capture;
        MemoryPool::PoolErrorPostLoad();
        apBlock[4] = kPool.Allocate(16);
        MemoryPool::sErrorOnExpansionPostLoad = false;
        REQUIRE(apBlock[4]);
        CHECK(kPool.mChunks);
        CHECK(capture.Count("t1chunkempty\" is full") == 0);
    }
    for (int i = 0; i < 5; ++i)
    {
        kPool.Free(apBlock[i]);
    }
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest41, "Unit::MemoryPool::memory pool given a count of 0 by script warns when it grows", "[EngineFilter]")
{
    MemoryPool kPool("t1script0", 16);
    kPool.SetCount(0);
    kPool.Create(0, 16, 4);
    REQUIRE(!kPool.mPool);
    LogCapture capture;
    void* pBlock = kPool.Allocate(16);
    REQUIRE(pBlock);
    CHECK(capture.Count("Memory pool \"t1script0\" is full; raise count to at least 1") == 1);
    CHECK(capture.Count("t1script0\" is full") == 1);
    kPool.Free(pBlock);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest42, "Unit::MemoryPool::memory pool never given a count still reports a refusal", "[EngineFilter]")
{
    MemoryPool kPool("t1refuse", 16);
    kPool.Create(0, 16, 4);
    REQUIRE(!kPool.mCountGiven);
    LogCapture capture;
    CHECK(kPool.IsFull());
    CHECK(capture.Count("Memory pool \"t1refuse\" is full; raise count to at least 1") == 1);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest29, "Unit::MemoryPool::memory pool reset of an owner clears its records and keeps the chunks charged", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkReset");
    MemoryPool kPool("t1chunkreset", 16);
    void* apBlock[6];
    GrowTwice(kPool, apBlock);
    const unsigned int uUsed = GetStats(kHeap.miHeap).uUsed;
    kPool.Reset();
    CHECK(GetStats(kHeap.miHeap).uUsed == uUsed);
    CHECK(!kPool.mChunks);
    CHECK(!kPool.mFirstCount);
    for (int j = 0; j < 6; ++j)
    {
        CHECK(!kPool.IsPresent(apBlock[j]));
    }
}

TEST_CASE_NAMED(FMemoryPoolTest30, "Unit::MemoryPool::memory pool reset of a view leaves the owner's records", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkResetV");
    const unsigned int uBefore = GetStats(kHeap.miHeap).uUsed;
    MemoryPool kOwner("t1chunkresetown", 16);
    void* apBlock[6];
    GrowTwice(kOwner, apBlock);
    MemoryPool kView("t1chunkresetview", 16);
    kView.Set(kOwner);
    kView.Reset();
    CHECK(!kView.mChunks);
    for (int j = 0; j < 6; ++j)
    {
        CHECK(kOwner.IsPresent(apBlock[j]));
    }
    CheckEveryChunkPresent(kOwner, kOwner.mPool, 2);
    kOwner.Destroy();
    CHECK(GetStats(kHeap.miHeap).uUsed == uBefore);
}

TEST_CASE_NAMED(FMemoryPoolTest31, "Unit::MemoryPool::memory pool destroy all frees the chunk records of swapped views", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkSwap");
    MemoryPool kOwner("t1chunkswapown", 16);
    void* apBlock[6];
    GrowTwice(kOwner, apBlock);
    REQUIRE(MemoryPool::sChunkRecords);
    MemoryPool kHost("t1chunkswaphost", 16);
    kHost.Set(kOwner);
    kOwner.Set(kHost);
    REQUIRE(!kOwner.mPoolOwner);
    MemoryPool::DestroyAll();
    CHECK(!MemoryPool::sChunkRecords);
    CHECK(!kOwner.mChunks);
    CHECK(!kHost.mChunks);
}

TEST_CASE_NAMED(FMemoryPoolTest32, "Unit::MemoryPool::memory pool chunk record list drops an owner's records", "[EngineFilter]")
{
    ChunkHeap kHeap("T1ChunkForget");
    MemoryPool kKeep("t1chunkkeep", 16);
    MemoryPool kDrop("t1chunkdrop", 16);
    void* apBlock[6];
    GrowTwice(kKeep, apBlock);
    GrowTwice(kDrop, apBlock);
    REQUIRE(MemoryPool::sChunkRecords == kDrop.mChunks);
    kDrop.Destroy();
    CHECK(MemoryPool::sChunkRecords == kKeep.mChunks);
    kKeep.Destroy();
    CHECK(!MemoryPool::sChunkRecords);
}

TEST_CASE_NAMED(FMemoryPoolTest33, "Unit::MemoryPool::memory pool reset frees chunk records only for an owner (source pin)", "[EngineFilter]")
{
    std::string sSource;
    REQUIRE(ReadRepoText("src\\RedEngineFL\\Memory\\RedMemoryPool.cpp", sSource));
    const size_t uStart = sSource.find("void MemoryPool::Reset()");
    REQUIRE(uStart != std::string::npos);
    const size_t uEnd = sSource.find("void MemoryPool::ClearStats()", uStart);
    REQUIRE(uEnd != std::string::npos);
    const std::string sBody = sSource.substr(uStart, uEnd - uStart);
    const size_t uOwner = sBody.find("if (mPoolOwner)");
    const size_t uFree = sBody.find("PblCrtFree(pNode);");
    REQUIRE(uOwner != std::string::npos);
    REQUIRE(uFree != std::string::npos);
    CHECK(uOwner < uFree);
}

namespace
{

int RunIndexAfterFrees(const int* aiFree, int iFreeCount, unsigned int uRun)
{
    MemoryPool kPool("t1runset", 16);
    kPool.Create(8, 16, 0);
    for (int i = 0; i < 8; ++i)
    {
        REQUIRE(kPool.Allocate(16) == (char*)kPool.mPool + i * 16);
    }
    for (int i = 0; i < iFreeCount; ++i)
    {
        kPool.Free((char*)kPool.mPool + aiFree[i] * 16);
    }
    char* pcRun = (char*)kPool.AllocateRun(uRun, 16);
    const int iIndex = pcRun ? (int)(pcRun - (char*)kPool.mPool) / 16 : -1;
    kPool.Destroy();
    return iIndex;
}

void CheckRunResult(const int* aiFree, int iFreeCount, unsigned int uRun, int iExpected)
{
    std::vector<int> vOrder(aiFree, aiFree + iFreeCount);
    CHECK(RunIndexAfterFrees(&vOrder[0], iFreeCount, uRun) == iExpected);
    std::reverse(vOrder.begin(), vOrder.end());
    CHECK(RunIndexAfterFrees(&vOrder[0], iFreeCount, uRun) == iExpected);
    for (int i = 0; i < iFreeCount; ++i)
    {
        std::swap(vOrder[i], vOrder[(i * 5 + 3) % iFreeCount]);
    }
    CHECK(RunIndexAfterFrees(&vOrder[0], iFreeCount, uRun) == iExpected);
}

}

TEST_CASE_NAMED(FMemoryPoolTest34, "Unit::MemoryPool::memory pool free pushes front and allocate pops the head", "[EngineFilter]")
{
    MemoryPool kPool("t1pushfront", 16);
    kPool.Create(8, 16, 0);
    void* apBlock[8];
    for (int i = 0; i < 8; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
    }
    kPool.Free(apBlock[2]);
    kPool.Free(apBlock[5]);
    kPool.Free(apBlock[0]);
    CHECK(kPool.mUsed == 5);
    CHECK(kPool.Allocate(16) == apBlock[0]);
    CHECK(kPool.Allocate(16) == apBlock[5]);
    CHECK(kPool.Allocate(16) == apBlock[2]);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest35, "Unit::MemoryPool::memory pool run search depends only on the free set", "[EngineFilter]")
{
    const int aiMixed[] = { 0, 1, 3, 4, 5, 7 };
    CheckRunResult(aiMixed, 6, 1, 0);
    CheckRunResult(aiMixed, 6, 2, 0);
    CheckRunResult(aiMixed, 6, 3, 3);
    CheckRunResult(aiMixed, 6, 4, -1);
    const int aiGaps[] = { 0, 2, 4, 6 };
    CheckRunResult(aiGaps, 4, 1, 0);
    CheckRunResult(aiGaps, 4, 2, -1);
    CheckRunResult(aiGaps, 4, 3, -1);
}

TEST_CASE_NAMED(FMemoryPoolTest36, "Unit::MemoryPool::memory pool run search sees an inversion after a satisfying run", "[EngineFilter]")
{
    MemoryPool kPool("t1runinvert", 16);
    kPool.Create(11, 16, 0);
    for (int i = 0; i < 11; ++i)
    {
        REQUIRE(kPool.Allocate(16));
    }
    char* pcPool = (char*)kPool.mPool;
    for (int i = 3; i >= 0; --i)
    {
        kPool.Free(pcPool + i * 16);
    }
    kPool.Free(pcPool + 10 * 16);
    CHECK(kPool.AllocateRun(1, 16) == pcPool);
    CHECK(kPool.mUsed == 7);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest37, "Unit::MemoryPool::memory pool run search leaves the free set unchanged apart from the run", "[EngineFilter]")
{
    MemoryPool kPool("t1runfreeset", 16);
    kPool.Create(8, 16, 0);
    for (int i = 0; i < 8; ++i)
    {
        REQUIRE(kPool.Allocate(16));
    }
    char* pcPool = (char*)kPool.mPool;
    const int aiFree[] = { 6, 1, 4, 0, 7, 3 };
    for (int i = 0; i < 6; ++i)
    {
        kPool.Free(pcPool + aiFree[i] * 16);
    }
    CHECK(kPool.AllocateRun(2, 16) == pcPool);
    CHECK(kPool.mUsed == 4);
    unsigned int uDrained = 0;
    for (int i = 0; i < 4; ++i)
    {
        char* pcBlock = (char*)kPool.Allocate(16);
        REQUIRE(pcBlock);
        uDrained |= 1u << ((pcBlock - pcPool) / 16);
    }
    CHECK(uDrained == ((1u << 3) | (1u << 4) | (1u << 6) | (1u << 7)));
    CHECK(kPool.mUsed == 8);
    CHECK(!kPool.mFree);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest38, "Unit::MemoryPool::memory pool fullness and growth rule are count based", "[EngineFilter]")
{
    MemoryPool kPool("t1gates", 16);
    kPool.Create(3, 16, 0);
    CHECK(kPool.GetGrow() == 4);
    void* apBlock[4];
    for (int i = 0; i < 2; ++i)
    {
        apBlock[i] = kPool.Allocate(16);
        REQUIRE(apBlock[i]);
        CHECK(!kPool.IsFull());
    }
    CHECK(kPool.IsSufficientSpace(1));
    CHECK(!kPool.IsSufficientSpace(2));
    apBlock[2] = kPool.Allocate(16);
    REQUIRE(apBlock[2]);
    CHECK(kPool.IsFull());
    CHECK(kPool.IsSufficientSpace(0));
    apBlock[3] = kPool.Allocate(16);
    REQUIRE(apBlock[3]);
    CHECK(kPool.mCount == 7);
    CHECK(kPool.GetGrown() == 1);
    CHECK(!kPool.IsFull());
    kPool.Destroy();
    kPool.Create(1, 100, 0);
    CHECK(kPool.GetGrow() == 1);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest39, "Unit::MemoryPool::memory pool of 1-byte blocks survives alloc and free", "[EngineFilter]")
{
    MemoryPool kPool("t1onebyte", 1);
    CHECK(kPool.GetSize() == sizeof(void*));
    kPool.Create(16, 1, 0);
    REQUIRE(kPool.GetSize() == sizeof(void*));
    unsigned char* apBlock[16];
    for (int i = 0; i < 16; ++i)
    {
        apBlock[i] = (unsigned char*)kPool.Allocate(1);
        REQUIRE(apBlock[i] != (unsigned char*)0);
        *apBlock[i] = (unsigned char)(0x40 + i);
    }
    CHECK(kPool.mUsed == 16);
    kPool.Free(apBlock[5]);
    CHECK(kPool.mUsed == 15);
    for (int i = 0; i < 16; ++i)
    {
        if (i != 5)
        {
            CHECK(*apBlock[i] == (unsigned char)(0x40 + i));
        }
    }
    unsigned char* pAgain = (unsigned char*)kPool.Allocate(1);
    CHECK(pAgain == apBlock[5]);
    *pAgain = 0x7F;
    for (int i = 0; i < 16; ++i)
    {
        if (i != 5)
        {
            CHECK(*apBlock[i] == (unsigned char)(0x40 + i));
        }
    }
    CHECK(kPool.mUsed == 16);
    kPool.Destroy();
}

TEST_CASE_NAMED(FMemoryPoolTest40, "Unit::MemoryPool::lua 4-byte bin survives alloc and free", "[EngineFilter]")
{
    const int kBlocks = 32;
    LuaMemory::CreatePools(true);
    MemoryPool* pPool = LuaMemory::LocatePool(4, 0);
    REQUIRE(pPool);
    CHECK(pPool->GetSize() >= sizeof(void*));
    const unsigned int uUsed0 = pPool->mUsed;
    unsigned char* apBlock[kBlocks];
    unsigned int auSize[kBlocks];
    for (int i = 0; i < kBlocks; ++i)
    {
        auSize[i] = (unsigned int)(i % 4) + 1;
        apBlock[i] = (unsigned char*)Lua_Red_realloc(0, 0, auSize[i]);
        REQUIRE(apBlock[i] != (unsigned char*)0);
        CHECK(LuaMemory::LocatePool(auSize[i], apBlock[i]) == pPool);
        memset(apBlock[i], 0x40 + i, auSize[i]);
    }
    CHECK(pPool->mUsed == uUsed0 + kBlocks);
    for (int i = 0; i < kBlocks; i += 2)
    {
        Lua_Red_Free(apBlock[i], auSize[i]);
    }
    CHECK(pPool->mUsed == uUsed0 + kBlocks / 2);
    for (int i = 1; i < kBlocks; i += 2)
    {
        for (unsigned int b = 0; b < auSize[i]; ++b)
        {
            CHECK(apBlock[i][b] == (unsigned char)(0x40 + i));
        }
    }
    for (int i = 0; i < kBlocks; i += 2)
    {
        apBlock[i] = (unsigned char*)Lua_Red_realloc(0, 0, auSize[i]);
        REQUIRE(apBlock[i] != (unsigned char*)0);
        memset(apBlock[i], 0x20 + i, auSize[i]);
    }
    for (int i = 0; i < kBlocks; ++i)
    {
        const unsigned char ucStamp = (unsigned char)((i % 2 != 0 ? 0x40 : 0x20) + i);
        for (unsigned int b = 0; b < auSize[i]; ++b)
        {
            CHECK(apBlock[i][b] == ucStamp);
        }
    }
    for (int i = 0; i < kBlocks; ++i)
    {
        Lua_Red_Free(apBlock[i], auSize[i]);
    }
    CHECK(pPool->mUsed == uUsed0);
    LuaMemory::Reset();
}
