#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>
#include <malloc.h>
#include <new>
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>

#include "testutil.h"
#include "Battlefront2/Source/LuaHandleArg.h"
#include "Battlefront2/Source/Factory.h"
#include "Battlefront2/Source/EventManager.h"
#include "PebbleFL/Common/PblPtrSet.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblRegion.h"
#include "LuaFL/include/lua.h"
#include "LuaFL/include/lauxlib.h"

namespace
{

void CheckHandleRejected(lua_State* L, int iIndex)
{
    int iTop = lua_gettop(L);
    CHECK(LuaHandleArg::Get(L, iIndex) == (const void*)0);
    CHECK(lua_gettop(L) == iTop);
}

int HandleTestCFunction(lua_State*)
{
    return 0;
}

}

TEST_CASE_NAMED(FLuaHandleArgTest1, "Unit::LuaHandleArg::lua handle argument accepts only light userdata", "[EngineFilter]")
{
    lua_State* L = lua_open();
    REQUIRE(L != (lua_State*)0);

    int iLocal = 7;
    lua_pushlightuserdata(L, &iLocal);
    CHECK(LuaHandleArg::Get(L, 1) == (const void*)&iLocal);
    CHECK(lua_gettop(L) == 1);

    lua_settop(L, 0);
    lua_pushlightuserdata(L, 0);
    CHECK(LuaHandleArg::Get(L, 1) == (const void*)0);
    CHECK(lua_gettop(L) == 1);

    lua_settop(L, 0);
    lua_pushnil(L);
    CheckHandleRejected(L, 1);
    CheckHandleRejected(L, 2);
    CheckHandleRejected(L, 8);

    lua_settop(L, 0);
    lua_pushboolean(L, 1);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    lua_pushnumber(L, 42.0);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    lua_pushstring(L, "handle");
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    lua_newtable(L);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    const char acChunk[] = "return 1";
    REQUIRE(luaL_loadbuffer(L, acChunk, sizeof(acChunk) - 1, "chunk") == 0);
    CHECK(lua_type(L, 1) == LUA_TFUNCTION);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    lua_pushcfunction(L, HandleTestCFunction);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    lua_State* pThread = lua_newthread(L);
    REQUIRE(pThread != (lua_State*)0);
    CHECK(lua_type(L, 1) == LUA_TTHREAD);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    void* pData = lua_newuserdata(L, 16);
    REQUIRE(pData != (void*)0);
    memset(pData, 0, 16);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    pData = lua_newuserdata(L, 16);
    REQUIRE(pData != (void*)0);
    memset(pData, 0, 16);
    lua_newtable(L);
    REQUIRE(lua_setmetatable(L, 1) != 0);
    CheckHandleRejected(L, 1);

    lua_settop(L, 0);
    lua_pushlightuserdata(L, &iLocal);
    lua_pushnil(L);
    CHECK(LuaHandleArg::Get(L, -2) == (const void*)&iLocal);
    CHECK(lua_gettop(L) == 2);
    CheckHandleRejected(L, -1);

    lua_close(L);
}

namespace
{

PblPtrSet<16> sTestPtrSet;

const void* FakeAddress(unsigned int uIndex)
{
    return (const void*)(uintptr_t)(0x1000 + uIndex * 0x40);
}

}

TEST_CASE_NAMED(FLuaHandleArgTest2, "Unit::LuaHandleArg::pbl ptr set tracks membership by address", "[EngineFilter]")
{
    sTestPtrSet.Clear();
    CHECK(sTestPtrSet.GetCount() == 0);

    int iA = 1;
    int iB = 2;
    CHECK(sTestPtrSet.Insert(&iA));
    CHECK(sTestPtrSet.Contains(&iA));
    CHECK(!sTestPtrSet.Contains(&iB));
    CHECK(sTestPtrSet.Insert(&iA));
    CHECK(sTestPtrSet.GetCount() == 1);
    CHECK(sTestPtrSet.Remove(&iA));
    CHECK(!sTestPtrSet.Contains(&iA));
    CHECK(!sTestPtrSet.Remove(&iA));
    CHECK(sTestPtrSet.GetCount() == 0);

    CHECK(!sTestPtrSet.Insert(0));
    CHECK(!sTestPtrSet.Contains(0));
    CHECK(!sTestPtrSet.Remove(0));

    int* pFreed = new int(3);
    delete pFreed;
    CHECK(!sTestPtrSet.Contains((const void*)0x10));
    CHECK(!sTestPtrSet.Contains((const void*)(uintptr_t)0xFFFFFFF0));
    CHECK(!sTestPtrSet.Contains(pFreed));

    for (unsigned int i = 0; i < 15; ++i)
    {
        INFO(i);
        CHECK(sTestPtrSet.Insert(FakeAddress(i)));
    }
    CHECK(sTestPtrSet.GetCount() == 15);
    CHECK(!sTestPtrSet.Insert(FakeAddress(15)));
    CHECK(sTestPtrSet.GetCount() == 15);
    for (unsigned int i = 0; i < 15; ++i)
    {
        INFO(i);
        CHECK(sTestPtrSet.Contains(FakeAddress(i)));
    }
    CHECK(!sTestPtrSet.Contains(FakeAddress(15)));
    CHECK(!sTestPtrSet.Contains((const void*)0x10));

    const unsigned int auOrder[15] = { 7, 2, 11, 0, 14, 5, 9, 3, 12, 1, 8, 13, 4, 10, 6 };
    bool abAlive[15];
    for (unsigned int i = 0; i < 15; ++i)
    {
        abAlive[i] = true;
    }
    for (unsigned int uStep = 0; uStep < 15; ++uStep)
    {
        INFO(uStep);
        CHECK(sTestPtrSet.Remove(FakeAddress(auOrder[uStep])));
        abAlive[auOrder[uStep]] = false;
        CHECK(sTestPtrSet.GetCount() == 14 - uStep);
        for (unsigned int i = 0; i < 15; ++i)
        {
            INFO(i);
            CHECK(sTestPtrSet.Contains(FakeAddress(i)) == abAlive[i]);
        }
    }

    CHECK(sTestPtrSet.Insert(&iA));
    CHECK(sTestPtrSet.Insert(&iB));
    sTestPtrSet.Clear();
    CHECK(sTestPtrSet.GetCount() == 0);
    CHECK(!sTestPtrSet.Contains(&iA));
    CHECK(!sTestPtrSet.Contains(&iB));
}

namespace
{

PblHashTable<int, 8> sTestHashTable;

}

TEST_CASE_NAMED(FLuaHandleArgTest3, "Unit::LuaHandleArg::pbl hash table finds values by address", "[EngineFilter]")
{
    sTestHashTable.Clear();
    int iA = 1;
    int iB = 2;
    REQUIRE(HashStoreNew(sTestHashTable, 0x1234u, &iA));
    REQUIRE(HashStoreNew(sTestHashTable, 0x5678u, &iB));
    CHECK(sTestHashTable.HasValue(&iA));
    CHECK(sTestHashTable.HasValue(&iB));
    CHECK(!sTestHashTable.HasValue(0));
    CHECK(!sTestHashTable.HasValue((const int*)(uintptr_t)0x10));
    CHECK(!sTestHashTable.HasValue((const int*)(uintptr_t)0xFFFFFFF0));

    REQUIRE(HashRemoveOld(sTestHashTable, 0x1234u));
    static_assert(sizeof(sTestHashTable) == sizeof(uintptr_t) + 16 * sizeof(uintptr_t), "hash table layout");
    const uintptr_t* puSlots =
        reinterpret_cast<const uintptr_t*>(reinterpret_cast<const char*>(&sTestHashTable) + sizeof(uintptr_t));
    bool bStaleValue = false;
    for (int i = 0; i < 8; ++i)
    {
        bStaleValue = bStaleValue || (const int*)puSlots[8 + i] == &iA;
    }
    CHECK(bStaleValue);
    CHECK(!sTestHashTable.HasValue(&iA));
    CHECK(sTestHashTable.HasValue(&iB));
    sTestHashTable.Clear();
}

TEST_CASE_NAMED(FLuaHandleArgTest4, "Unit::LuaHandleArg::pbl region list membership by address", "[EngineFilter]")
{
    PblRegion kRegion;
    void* pBlock = _aligned_malloc(sizeof(PblRegion), 16);
    REQUIRE(pBlock != (void*)0);
    PblRegion* pHeap = new (pBlock) PblRegion();
    CHECK(PblRegion::Contains(&kRegion));
    CHECK(PblRegion::Contains(pHeap));
    CHECK(!PblRegion::Contains((const PblRegion*)((const char*)&kRegion + 1)));
    CHECK(!PblRegion::Contains((const PblRegion*)(uintptr_t)0x10));
    CHECK(!PblRegion::Contains(0));
    const PblRegion* pDeleted = pHeap;
    pHeap->~PblRegion();
    _aligned_free(pBlock);
    CHECK(!PblRegion::Contains(pDeleted));
    CHECK(PblRegion::Contains(&kRegion));
}

namespace
{

struct TestObj
{
    int miValue;
};

struct TestDesc
{
    int miValue;
};

class TestClass : public Factory<TestObj, TestClass, TestDesc>
{
public:
    explicit TestClass(unsigned int uHash) : Factory<TestObj, TestClass, TestDesc>(uHash)
    {
    }

    virtual TestClass* Derive(unsigned int)
    {
        return 0;
    }

    virtual TestObj* Build(const TestDesc&)
    {
        return 0;
    }
};

}

TEST_CASE_NAMED(FLuaHandleArgTest5, "Unit::LuaHandleArg::factory list membership by address", "[EngineFilter]")
{
    TestClass* pA = new TestClass(0x11u);
    TestClass* pB = new TestClass(0x22u);
    TestClass* pC = new TestClass(0x33u);
    CHECK(TestClass::Contains(pA));
    CHECK(TestClass::Contains(pB));
    CHECK(TestClass::Contains(pC));
    const TestClass* pDeleted = pC;
    delete pC;
    CHECK(!TestClass::Contains(pDeleted));
    CHECK(TestClass::Contains(pA));
    CHECK(TestClass::Contains(pB));
    CHECK(!TestClass::Contains((const TestClass*)(uintptr_t)0x10));
    CHECK(!TestClass::Contains((const TestClass*)((const char*)pA + 4)));
    CHECK(!TestClass::Contains(0));
    delete pA;
    delete pB;
}

TEST_CASE_NAMED(FLuaHandleArgTest6, "Unit::LuaHandleArg::event node tree membership", "[EngineFilter]")
{
    EventManager::Node kRoot;
    EventManager::Node kFilter;
    EventManager::Node kCallback;
    EventManager::Node kSecond;
    EventManager::Node kDetached;

    kRoot.mChild = &kFilter;
    kFilter.mParent = &kRoot;
    kFilter.mChild = &kCallback;
    kCallback.mParent = &kFilter;
    kFilter.mSibling = &kSecond;
    kSecond.mParent = &kRoot;

    CHECK(kRoot.Contains(&kFilter));
    CHECK(kRoot.Contains(&kCallback));
    CHECK(kRoot.Contains(&kSecond));
    CHECK(!kRoot.Contains(&kRoot));
    CHECK(!kRoot.Contains(&kDetached));
    CHECK(!kRoot.Contains((const EventManager::Node*)(uintptr_t)0x10));
    CHECK(!kRoot.Contains(0));
    CHECK(kFilter.mChild != (EventManager::Node*)0);
    CHECK(kCallback.mChild == (EventManager::Node*)0);
    CHECK(kSecond.mChild == (EventManager::Node*)0);

    kRoot.mChild = 0;
    kFilter.mChild = 0;
    kFilter.mSibling = 0;
}

namespace
{

void SplitLines(const std::string& sText, std::vector<std::string>& vOut)
{
    size_t uStart = 0;
    while (uStart <= sText.size())
    {
        size_t uEnd = sText.find('\n', uStart);
        if (uEnd == std::string::npos)
        {
            uEnd = sText.size();
        }
        std::string sLine = sText.substr(uStart, uEnd - uStart);
        if (!sLine.empty() && sLine[sLine.size() - 1] == '\r')
        {
            sLine.erase(sLine.size() - 1);
        }
        size_t uFirst = sLine.find_first_not_of(" \t");
        vOut.push_back(uFirst == std::string::npos ? std::string() : sLine.substr(uFirst));
        uStart = uEnd + 1;
    }
}

}
