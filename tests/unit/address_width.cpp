#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <stdint.h>
#include <string.h>
#include <string>

#include "testutil.h"
#include "Battlefront2/Source/SoldierAnimator.h"
#include "RedEngineFL/Memory/RedAlign.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"

namespace
{

uintptr_t AlignedAt(uintptr_t uAddress, uintptr_t uAlign)
{
    return (uintptr_t)RedAlignUp((const void*)uAddress, uAlign);
}

}

TEST_CASE_NAMED(FAddressWidthTest1, "Unit::AddressWidth::align helper keeps the high address bits", "[SmokeFilter]")
{
    const uintptr_t uHigh = (uintptr_t)1 << (sizeof(void*) * 8 - 4);
    CHECK(AlignedAt(uHigh, 16) == uHigh);
    CHECK(AlignedAt(uHigh + 1, 16) == uHigh + 16);
    CHECK(AlignedAt(uHigh + 15, 16) == uHigh + 16);
    CHECK(AlignedAt(uHigh + 16, 16) == uHigh + 16);
    CHECK(AlignedAt(uHigh + 0x41, 0x40) == uHigh + 0x80);
    CHECK(AlignedAt(uHigh + 0xFFF1, 0x10000) == uHigh + 0x10000);
    CHECK(AlignedAt(uHigh - 1, 0x40) == uHigh);
    CHECK(AlignedAt(uHigh - 0x40, 0x40) == uHigh - 0x40);
}

TEST_CASE_NAMED(FAddressWidthTest5, "Unit::AddressWidth::soldier animator owner keeps its full address", "[EngineFilter]")
{
    alignas(SoldierAnimator) unsigned char acRaw[sizeof(SoldierAnimator)];
    memset(acRaw, 0, sizeof(acRaw));
    SoldierAnimator* pAnimator = reinterpret_cast<SoldierAnimator*>(acRaw);
    const EntitySoldier* pFar = (const EntitySoldier*)(((uintptr_t)1 << (sizeof(void*) * 8 - 4)) + 0x40);
    pAnimator->mOwnerId = pFar;
    CHECK(pAnimator->GetOwner() == pFar);
    const EntitySoldier* pNear = (const EntitySoldier*)(uintptr_t)0x80;
    pAnimator->mOwner = pNear;
    CHECK(pAnimator->GetOwner() == pNear);
}

TEST_CASE_NAMED(FAddressWidthTest6, "Unit::AddressWidth::heap ranges keep their full width", "[EngineFilter]")
{
    const size_t uSpan = ((size_t)1 << (sizeof(size_t) * 8 - 4)) + 0x1000;
    char* pcStart = (char*)(uintptr_t)0x10;
    char* pcEnd = (char*)((uintptr_t)0x10 + uSpan);
    int iFree = -1;
    for (int i = 0; i < kRedHeapSlots && iFree < 0; ++i)
    {
        if (!gRedHeapSlots[i].bLive)
        {
            iFree = i;
        }
    }
    REQUIRE(iFree >= 0);
    CHECK(RedMiCreate(iFree, pcStart, pcEnd, 0x10) == uSpan);
    RedMiDestroy(iFree);

    const int iH = RedCreateHeap(pcStart, pcEnd, 0x10, "T1Width");
    CHECK((iH >= 0) == (uSpan <= 0xFFFFFFFFu));
    if (iH >= 0)
    {
        CHECK(gRedHeapSlots[iH].size == uSpan);
        RedDestroyHeap(iH);
    }
}
