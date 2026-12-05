#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>
#include <string>

#include "testutil.h"
#include "Battlefront2/Source/HUDItem.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Interface/pc/pcGlyphCacheCount.h"
#include "RedEngineFL/Graphics/PC/pcRedBackendNull.h"

namespace
{

struct GlyphShaderProbe
{
    int miId;
};

class HudItemProbe : public HUD::Item
{
public:

    HudItemProbe() : HUD::Item(0, 0, 0) {}

    virtual bool SetProperty(const unsigned int, const void*) { return false; }
    virtual bool GetProperty(const unsigned int, void*) { return false; }
    virtual const char* PropertyTranslateEnum(const unsigned int, const unsigned int) { return 0; }
    virtual bool ReadData(PblConfig&, PblConfig::Data&) { return false; }
    virtual void PostReadSetup() {}
    virtual void WriteData(HUD::File&, unsigned int) {}
};

char sacHudNameArena[0x1000];

struct ScopedHudNameHeap
{
    ScopedHudNameHeap()
        : miPrev(__RedCurrHeap),
          miHeap(RedCreateHeap(sacHudNameArena, sacHudNameArena + sizeof(sacHudNameArena), 0x10, "HudName"))
    {
        if (miHeap >= 0)
        {
            __RedCurrHeap = miHeap;
        }
    }

    ~ScopedHudNameHeap()
    {
        __RedCurrHeap = miPrev;
        if (miHeap >= 0)
        {
            RedDestroyHeap(miHeap);
        }
    }

    int miPrev;
    int miHeap;
};

}

TEST_CASE_NAMED(FArenaHiddenBugsTest1, "Unit::ArenaHiddenBugs::null device outlives an AddRef and Release pair and the Release of the creation reference (renderer-bound device)", "[EngineFilter]")
{
    RedBackendNull kNull;
    REQUIRE(kNull.Create());
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    REQUIRE(kNull.CreateDevice(0, 0, false, &kParams) == RED_OK);
    kNull.AddRef();
    kNull.Release();
    kNull.Release();
    CHECK(kNull.HasDevice());
    CHECK(kNull.HasInterface());
    CHECK(kNull.TestCooperativeLevel() == RED_OK);
}

TEST_CASE_NAMED(FArenaHiddenBugsTest2, "Unit::ArenaHiddenBugs::glyph cache walks stop at the allocated count when the font gains pages", "[EngineFilter]")
{
    GlyphShaderProbe akShader[5] = { { 1 }, { 2 }, { 3 }, { 4 }, { 5 } };
    GlyphShaderProbe* apShader[6] = { &akShader[0], &akShader[1], 0, &akShader[2], &akShader[3], &akShader[4] };
    CHECK(GlyphCacheCount(5u, apShader) == 2u);
    CHECK(GlyphCacheCount(2u, apShader) == 2u);
    CHECK(GlyphCacheCount(1u, apShader) == 1u);
    CHECK(GlyphCacheCount(0u, apShader) == 0u);
    CHECK(GlyphCacheCount(5u, (GlyphShaderProbe* const*)0) == 0u);
}

TEST_CASE_NAMED(FArenaHiddenBugsTest4, "Unit::ArenaHiddenBugs::hud item set name after an aliased name keeps the display name valid", "[EngineFilter]")
{
    char acLong[300];
    memset(acLong, 'b', sizeof(acLong) - 1);
    acLong[sizeof(acLong) - 1] = 0;

    bool bFirstAliased = false;
    bool bSecondAliased = false;
    bool bSecondNameRead = false;
    bool bDisplayRead = false;
    bool bNameKept = false;
    {
        ScopedHudNameHeap heap;
        REQUIRE(heap.miHeap >= 0);
        HudItemProbe item;
        item.SetName("a");
        bFirstAliased = item.GetDisplayName() == item.GetName();
        void* pNeighbour = RedAllocFromHeap(heap.miHeap, 16, 0);
        item.SetName(acLong);
        RedFreeToHeap(heap.miHeap, pNeighbour, 0);
        bSecondAliased = item.GetDisplayName() == item.GetName();
        if (!bSecondAliased)
        {
            item.mNameDisplay = item.mName;
        }
        bSecondNameRead = strcmp(item.GetName(), acLong) == 0;
        item.SetDisplayName("c");
        bDisplayRead = strcmp(item.GetDisplayName(), "c") == 0;
        bNameKept = strcmp(item.GetName(), acLong) == 0;
    }
    CHECK(bFirstAliased);
    CHECK(bSecondAliased);
    CHECK(bSecondNameRead);
    CHECK(bDisplayRead);
    CHECK(bNameKept);
}
