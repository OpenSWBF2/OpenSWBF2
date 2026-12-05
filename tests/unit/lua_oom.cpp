#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>

#include "testutil.h"
#include "nettest.h"
#include "Battlefront2/Source/LuaMemory.h"
#include "Battlefront2/Source/GameMemory.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "LuaFL/include/lua.h"
#include "lobject.h"

namespace
{

struct FillGuard
{
    FillGuard(int iHeap, unsigned int uiLeave) : miHeap(iHeap), mpFiller(0)
    {
        unsigned int uiLow = 0;
        unsigned int uiHigh = 0x7FFFFFFFu;
        while (uiLow < uiHigh)
        {
            unsigned int uiMid = uiLow + (uiHigh - uiLow + 1) / 2;
            void* pProbe = RedAllocFromHeap(iHeap, uiMid, 0);
            if (pProbe)
            {
                RedFreeToHeap(iHeap, pProbe, 0);
                uiLow = uiMid;
            }
            else
            {
                uiHigh = uiMid - 1;
            }
        }
        if (uiLow > uiLeave)
        {
            mpFiller = RedAllocFromHeap(iHeap, uiLow - uiLeave, 0);
        }
    }

    ~FillGuard()
    {
        if (mpFiller)
        {
            RedFreeToHeap(miHeap, mpFiller, 0);
        }
    }

    int miHeap;
    void* mpFiller;
};

int AllocHuge(lua_State* L)
{
    lua_newuserdata(L, 0x200000);
    return 0;
}

int AllocSmall(lua_State* L)
{
    lua_newuserdata(L, 16);
    return 0;
}

alignas(16) char sacLuaMiRange[0x10000];
class MiLuaHeap
{
public:
    MiLuaHeap() : miSavedHeap(GameMemory::LuaHeap)
    {
        miHeap = RedCreateHeap(sacLuaMiRange, sacLuaMiRange + sizeof(sacLuaMiRange), 4, "T1LuaMi");
        gRedHeapSlots[miHeap].cap = 0x1000000;
        GameMemory::LuaHeap = miHeap;
        LuaMemory::CreatePools(true);
    }

    ~MiLuaHeap()
    {
        LuaMemory::Reset();
        GameMemory::LuaHeap = miSavedHeap;
        RedDestroyHeap(miHeap);
    }

    int miSavedHeap;
    int miHeap;
};

#ifdef OPENSWBF2_TEST
class PerturbScope
{
public:
    PerturbScope(unsigned int uSeed, unsigned int uModes)
    {
        RedPerturbSet(uSeed, uModes);
    }

    ~PerturbScope()
    {
        RedPerturbSet(0, 0);
    }
};

#endif

}

TEST_CASE_NAMED(FLuaOomTest1, "Unit::LuaOom::lua oom is raised as LUA_ERRMEM", "[EngineFilter]")
{
    AddExpectedError("Lua out of memory");
    lua_State* L = lua_open();
    REQUIRE(L);
    {
        LogCapture capture;
        FillGuard guard(GameMemory::LuaHeap, 0x100000);
        CHECK(lua_cpcall(L, AllocHuge, 0) == LUA_ERRMEM);
        CHECK(capture.Contains("Lua out of memory"));
    }
    CHECK(lua_cpcall(L, AllocSmall, 0) == 0);
    lua_close(L);
}

TEST_CASE_NAMED(FLuaOomTest3, "Unit::LuaOom::lua failed shrink keeps the old block", "[EngineFilter]")
{
    AddExpectedError("Lua out of memory");
    void* pBlock = Lua_Red_realloc(0, 0, 100);
    REQUIRE(pBlock);
    {
        FillGuard guard(GameMemory::LuaHeap, 0);
        const unsigned int uiFull = RedGetHeapFree(GameMemory::LuaHeap);
        CHECK(!Lua_Red_realloc(pBlock, 100, 50));
        CHECK(RedGetHeapFree(GameMemory::LuaHeap) == uiFull);
    }
    const unsigned int uiFree = RedGetHeapFree(GameMemory::LuaHeap);
    Lua_Red_Free(pBlock, 100);
    CHECK(RedGetHeapFree(GameMemory::LuaHeap) > uiFree);
}

#ifdef OPENSWBF2_TEST
#endif

#ifdef OPENSWBF2_TEST
extern MemPoolInfo gGamePoolInfo[48];
extern MemPoolInfo gShellPoolInfo[48];

#endif
