#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <limits.h>
#include <string>

#include "testutil.h"
#include "Battlefront2/Source/AIDifficultyLevel.h"

namespace
{

}

TEST_CASE_NAMED(FAiDifficultyLevelTest1, "Unit::AiDifficultyLevel::ai difficulty level is clamped to the table range", "[EngineFilter]")
{
    CHECK(ClampDifficultyLevel(1) == 1);
    CHECK(ClampDifficultyLevel(2) == 2);
    CHECK(ClampDifficultyLevel(3) == 3);
    CHECK(ClampDifficultyLevel(0) == 1);
    CHECK(ClampDifficultyLevel(-1) == 1);
    CHECK(ClampDifficultyLevel(INT_MIN) == 1);
    CHECK(ClampDifficultyLevel(4) == 3);
    CHECK(ClampDifficultyLevel(100) == 3);
    CHECK(ClampDifficultyLevel(INT_MAX) == 3);
}
