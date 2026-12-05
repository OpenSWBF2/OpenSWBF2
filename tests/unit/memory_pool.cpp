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

namespace
{

}

namespace
{

alignas(16) char sacHeapArena[0x2000];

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

}

namespace
{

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
