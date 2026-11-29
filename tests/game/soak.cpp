#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string>

#include "harness/compare.h"
#include "harness/gamerun.h"
#include "game/standard_case.h"

TEST_CASE_NAMED(FSoakTest1, "Game::Soak::asan-soak", "[ProductFilter][Soak]")
{
    GameRun kRun("asan-soak");
    kRun.AddArg(StandardArgs("asan-soak", "nab2g_c " + StandardTail(false) + " -soakturns 815800"));
    AddStandardTests(kRun);
    kRun.Start();
    kRun.Wait();
    CheckStandardRun(kRun, "asan-soak", 815800);
}
