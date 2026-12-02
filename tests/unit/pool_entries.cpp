#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string>
#include <vector>

#include "testutil.h"
#include "Battlefront2/Source/EntityMine.h"
#include "Battlefront2/Source/StickInfo.h"

namespace
{

const unsigned int kX86PoolBytes = 0x1000000u;
const unsigned int kX86StickListCapacity = 349525u;
const unsigned int kX86MineListCapacity = 24966u;

}

TEST_CASE_NAMED(FPoolEntriesTest2, "Unit::PoolEntries::pool capacities in entries for the stick and mine lists", "[EngineFilter]")
{
    const unsigned int uPlatformBytes = kX86PoolBytes / 4u * (unsigned int)sizeof(void*);
    CHECK(kStickListCapacity >= kX86StickListCapacity);
    CHECK(kMineListCapacity >= kX86MineListCapacity);
    CHECK(kStickListCapacity == uPlatformBytes / (unsigned int)sizeof(StickInfo));
    CHECK(kMineListCapacity == uPlatformBytes / (unsigned int)sizeof(EntityMine));
    CHECK(kStickListCapacity == (sizeof(void*) == 8 ? 524288u : kX86StickListCapacity));
    CHECK(kMineListCapacity == (sizeof(void*) == 8 ? 33288u : kX86MineListCapacity));
}
