#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string>

#include "harness/compare.h"
#include "harness/gamerun.h"
#include "testutil.h"

namespace
{

const char* const kStandardMission = "geo1c_con";

bool IsX64()
{
    return GameRun::Platform() == "Win64";
}

void AddBootTests(GameRun& kRun)
{
    kRun.CheckHeapHeadroom();
    kRun.CheckHeapCaps(RecordedHeapCaps(IsX64()));
    kRun.AddInGameTest("Game.Memory.MiOptions");
    if (IsX64())
    {
        kRun.AddInGameTest("Boot.AddrSpace");
    }
}

void RunBootMission(const char* pcMission)
{
    GameRun kRun((std::string("boot-") + pcMission).c_str());
    kRun.AddArg(std::string(pcMission) + " " + GameRunTail(false) + " -hogaddrspace -soakturns 1501");
    AddBootTests(kRun);
    kRun.AddInGameTest("Game.Memory.PoolSizes");
    if (GameRun::HasInGameTests())
    {
        kRun.AddInGameTest("Boot.HeapCaps", RecordedHeapCaps(IsX64()));
    }
    kRun.Start();
    kRun.Wait();
    CHECK(kRun.Result().ProgressTurns >= 1501u);
}

}

TEST_CASE_NAMED(FBootTest1, "Game::Boot::boot-shell", "[ProductFilter][Boot]")
{
    GameRun kRun("boot-shell");
    kRun.AddArg(GameRunTail(false) + (IsX64() ? " -hogaddrspace" : "") + " -soakturns 300");
    AddBootTests(kRun);
    kRun.Start();
    kRun.Wait();
    CHECK(kRun.Result().ProgressSteps >= 300u);
    CHECK(kRun.Result().ProgressTurns == 0u);
}

TEST_CASE_NAMED(FBootTest2, "Game::Boot::boot-sound-on", "[ProductFilter][Boot]")
{
    GameRun kRun("boot-sound-on");
    kRun.AddArg(std::string(kStandardMission) + " " + GameRunTail(true) + (IsX64() ? " -hogaddrspace" : "") +
                " -soakturns 300");
    AddBootTests(kRun);
    kRun.Start();
    kRun.Wait();
    CHECK(kRun.Result().ProgressTurns >= 300u);
}

TEST_CASE_NAMED(FBootTest3, "Game::Boot::boot-hot1g_con", "[ProductFilter][Boot]")
{
    RunBootMission("hot1g_con");
}

TEST_CASE_NAMED(FBootTest4, "Game::Boot::boot-tat2g_eli", "[ProductFilter][Boot]")
{
    RunBootMission("tat2g_eli");
}

TEST_CASE_NAMED(FBootTest5, "Game::Boot::boot-nab2g_c", "[ProductFilter][Boot]")
{
    RunBootMission("nab2g_c");
}
