#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <stdio.h>
#include <string.h>
#include <string>

#include "harness/compare.h"
#include "harness/gamerun.h"
#include "game/standard_case.h"
#include "testutil.h"

namespace
{

const char* const kStandard = "geo1c_con";

bool IsX64()
{
    return GameRun::Platform() == "Win64";
}

std::string Cap()
{
    char acCap[32];
    _snprintf(acCap, sizeof(acCap) - 1, " -soakturns %u", kStandardTurnCap);
    acCap[sizeof(acCap) - 1] = 0;
    return acCap;
}

std::string CrashArgs(const char* pcKind, const char* pcMission = kStandard, const std::string& sBefore = std::string())
{
    return std::string(pcMission) + " " + GameRunTail(false) + (sBefore.empty() ? "" : " " + sBefore) + " -crashtest " +
           pcKind;
}

void ExpectCrash(GameRun& kRun, int iCode, int iDumps)
{
    kRun.ExpectFatal();
    kRun.ExpectExitCode(iCode);
    kRun.ExpectDumps(iDumps);
    if (iDumps > 0)
    {
        kRun.ExpectDumpMatchesFatal();
    }
}

void ExpectFatalLine(GameRun& kRun, const char* pcRegex)
{
    kRun.AddExpectedMessage(pcRegex, EAutomationExpectedMessageFlags::Contains, 1);
}

void Finish(GameRun& kRun)
{
    kRun.Start();
    kRun.Wait();
}

void RunFault(const char* pcName, const char* pcKind)
{
    GameRun kRun(pcName);
    kRun.AddArg(CrashArgs(pcKind) + Cap());
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: .*\\.dmp");
    Finish(kRun);
}

void RunFatalAtStart(const char* pcName, const char* pcKind)
{
    GameRun kRun(pcName);
    kRun.AddArg(CrashArgs(pcKind) + Cap());
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: exception 0xC0000005 at 0x[0-9A-F]+ \\(BattlefrontII\\.exe\\+0x[0-9A-F]+\\) build [0-9A-F]+ dump .*\\.dmp");
    Finish(kRun);
    const GameRunResult& r = kRun.Result();
    const int iFatal = LineIndex(r, "FATAL:");
    REQUIRE(iFatal >= 0);
    const int iOpened = LineIndex(r, "Opened logfile");
    const int iStart = LineIndex(r, "log start");
    CHECK_MESSAGE((iOpened < 0 || iOpened > iFatal), pcName << ": the log was opened before the fault");
    CHECK_MESSAGE((iStart < 0 || iStart > iFatal), pcName << ": the log started before the fault");
}

}

TEST_CASE_NAMED(FCrashTest1, "Game::Crash::crash-nullderef", "[ProductFilter][Crash]")
{
    if (!IsX64())
    {
        RunFault("crash-nullderef", "nullderef");
        return;
    }
    GameRun kRun("crash-nullderef");
    kRun.AddArg(CrashArgs("nullderef") + " -hogaddrspace" + Cap());
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: exception 0xC0000005 at 0x[0-9A-F]{9,16} \\(BattlefrontII\\.exe\\+0x[0-9A-F]+\\) build [0-9A-F]+ dump .*\\.dmp");
    Finish(kRun);
}

TEST_CASE_NAMED(FCrashTest2, "Game::Crash::crash-divzero", "[ProductFilter][Crash]")
{
    RunFault("crash-divzero", "divzero");
}

TEST_CASE_NAMED(FCrashTest3, "Game::Crash::crash-stackoverflow", "[ProductFilter][Crash]")
{
    RunFault("crash-stackoverflow", "stackoverflow");
}

TEST_CASE_NAMED(FCrashTest4, "Game::Crash::crash-debugbreak", "[ProductFilter][Crash]")
{
    RunFault("crash-debugbreak", "debugbreak");
}

TEST_CASE_NAMED(FCrashTest5, "Game::Crash::crash-abort", "[ProductFilter][Crash]")
{
    RunFault("crash-abort", "abort");
}

TEST_CASE_NAMED(FCrashTest6, "Game::Crash::crash-invalidparam", "[ProductFilter][Crash]")
{
    RunFault("crash-invalidparam", "invalidparam");
}

TEST_CASE_NAMED(FCrashTest7, "Game::Crash::crash-fastfail", "[ProductFilter][Crash]")
{
    GameRun kRun("crash-fastfail");
    kRun.AddArg(CrashArgs("fastfail") + Cap());
    kRun.ExpectExitCode((int)0xC0000409u);
    kRun.ExpectEndsEarly();
    kRun.CollectWerDump();
    kRun.ExpectDumps(GameRun::WerLocalDumps() ? 1 : 0);
    Finish(kRun);
}

TEST_CASE_NAMED(FCrashTest8, "Game::Crash::crash-delayload", "[ProductFilter][Crash]")
{
    GameRun kRun("crash-delayload");
    kRun.AddArg(CrashArgs("delayload") + Cap());
    kRun.OmitDll("steam_api.dll");
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: exception 0xC06D007E at 0x[0-9A-F]+ \\([^)]+\\) dll=steam_api\\.dll build .*\\.dmp");
    kRun.AddExpectedMessage("^Vendor steam off: steam_api\\.dll missing", RedLog::Warning,
                            EAutomationExpectedMessageFlags::Contains, 1);
    Finish(kRun);
}

TEST_CASE_NAMED(FCrashTest9, "Game::Crash::crash-delayload-x64", "[ProductFilter][Crash]")
{
    GameRun kRun("crash-delayload-x64");
    kRun.AddArg(CrashArgs("delayload") + Cap());
    kRun.OmitDll("steam_api64.dll");
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: exception 0xC06D007E at 0x[0-9A-F]+ \\([^)]+\\) dll=steam_api64\\.dll build .*\\.dmp");
    kRun.AddExpectedMessage("^Vendor steam off: steam_api64\\.dll missing", RedLog::Warning,
                            EAutomationExpectedMessageFlags::Contains, 1);
    Finish(kRun);
}

TEST_CASE_NAMED(FCrashTest10, "Game::Crash::crash-early", "[ProductFilter][Crash]")
{
    RunFatalAtStart("crash-early", "early");
}

TEST_CASE_NAMED(FCrashTest11, "Game::Crash::crash-heapinit", "[ProductFilter][Crash]")
{
    RunFatalAtStart("crash-heapinit", "heapinit");
}

TEST_CASE_NAMED(FCrashTest17, "Game::Crash::crash-capexhaust", "[ProductFilter][Crash]")
{
    const char* const pcLine = "^alloc failure heap Runtime \\(\\d+\\) size 1048576 .* cap 536870912 ";
    GameRun kRun("crash-capexhaust");
    kRun.AddArg(CrashArgs("capexhaust", kStandard, "-heapcap Runtime=512M") + Cap());
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: ");
    kRun.AddExpectedError(pcLine, EAutomationExpectedMessageFlags::Contains, 1);
    Finish(kRun);
    CHECK(LineCount(kRun.Result(), "LogMemory", RedLog::Error, pcLine) == 1);
}

TEST_CASE_NAMED(FCrashTest18, "Game::Crash::crash-midoublefree", "[ProductFilter][Crash]")
{
    GameRun kRun("crash-midoublefree");
    kRun.AddArg(CrashArgs("midoublefree") + Cap());
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: ");
    kRun.AddExpectedError("^Mimalloc error err=11$", EAutomationExpectedMessageFlags::Contains, 1);
    Finish(kRun);
    CHECK(LineCount(kRun.Result(), "LogMemory", RedLog::Error, "^Mimalloc error err=11$") == 1);
}

TEST_CASE_NAMED(FCrashTest27, "Game::Crash::crash-hang", "[ProductFilter][Crash]")
{
    std::string sTail = GameRunTail(false);
    sTail.erase(sTail.find(" -hangtimeout 0"), 15);
    GameRun kRun("crash-hang");
    kRun.AddArg(std::string(kStandard) + " " + sTail + " -crashtest hang -hangtimeout 5" + Cap());
    ExpectCrash(kRun, 5, 1);
    ExpectFatalLine(kRun, "^FATAL: hang");
    Finish(kRun);
}

TEST_CASE_NAMED(FCrashTest28, "Game::Crash::crash-stall", "[ProductFilter][Crash]")
{
    GameRun kRun("crash-stall");
    kRun.AddArg(CrashArgs("hang") + Cap());
    ExpectCrash(kRun, 5, 1);
    ExpectFatalLine(kRun, "^FATAL: hang \\(supervisor saw no progress");
    Finish(kRun);
    CHECK_MESSAGE(kRun.Result().Stalled, "the runner did not flag the stall");
}

TEST_CASE_NAMED(FCrashTest29, "Game::Crash::crash-check", "[ProductFilter][Crash]")
{
    GameRun kRun("crash-check");
    kRun.AddArg(CrashArgs("check") + Cap());
    ExpectCrash(kRun, 3, 1);
    ExpectFatalLine(kRun, "^FATAL: check failed");
    kRun.AddExpectedMessage("^ensure summary: 1 failures at 1 sites$", EAutomationExpectedMessageFlags::Contains, 1);
    kRun.AddExpectedError("^ensure failed: false$", EAutomationExpectedMessageFlags::Contains, 1);
    Finish(kRun);
    CHECK(LineCount(kRun.Result(), "LogCore", RedLog::Error, "^ensure failed: false$") == 1);
}

TEST_CASE_NAMED(FCrashTest34, "Game::Crash::crash-resetfatal", "[ProductFilter][Crash]")
{
    GameRun kRun("crash-resetfatal");
    kRun.AddArg(CrashArgs("resetfatal") + Cap());
    ExpectCrash(kRun, 1, 1);
    ExpectFatalLine(kRun, "^FATAL: device reset failed hr=0x8876086C");
    kRun.AddExpectedMessage("^Reset reverting asked=\\d+x\\d+ windowed=\\d used=\\d+x\\d+ windowed=\\d",
                            RedLog::Warning, EAutomationExpectedMessageFlags::Contains, 1);
    kRun.AddExpectedError("^device reset failed$", EAutomationExpectedMessageFlags::Contains, 1);
    Finish(kRun);
    const GameRunResult& r = kRun.Result();
    CHECK(LineCount(r, "LogRender", RedLog::Fatal, "^device reset failed$") == 1);
    const int iRevert = LineIndex(r, "Reset reverting asked=");
    const int iFatal = LineIndex(r, "FATAL: device reset failed");
    CHECK_MESSAGE((iRevert >= 0 && iRevert < iFatal), "the reset reverted before the fatal reset failure");
    int iFatalLines = 0;
    for (size_t i = 0; i < r.Lines.size(); ++i)
    {
        iFatalLines += r.Lines[i].sText.find("FATAL:") != std::string::npos ? 1 : 0;
    }
    CHECK(iFatalLines == 1);
}
