#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>
#include <string.h>

#include "Battlefront2/Platform/Pc/pcProgress.h"
#include "testutil.h"

TEST_CASE_NAMED(FProgressTest1, "Unit::Progress::progress section counts turns and steps and reports a stall request", "[SmokeFilter]")
{
    char acName[64];
    pcProgress::FormatName(acName, sizeof(acName), 1234);
    CHECK(strcmp(acName, "Local\\OpenSWBF2Progress.1234") == 0);

    pcProgress::Open();
    pcProgress::FormatName(acName, sizeof(acName), GetCurrentProcessId());
    HANDLE hMap = OpenFileMappingA(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, acName);
    REQUIRE(hMap != (HANDLE)0);
    pcProgress::Block* pView =
        (pcProgress::Block*)MapViewOfFile(hMap, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(pcProgress::Block));
    REQUIRE(pView != (pcProgress::Block*)0);
    CHECK(pcProgress::IsShared());

    const LONG lTurns = pView->lTurns;
    const LONG lSteps = pView->lSteps;
    CHECK(pView->lStall == 0);
    CHECK_FALSE(pcProgress::StallRequested());

    pcProgress::Turn();
    pcProgress::Turn();
    pcProgress::Step();
    pcProgress::Step();
    pcProgress::Step();
    CHECK(pView->lTurns == lTurns + 2);
    CHECK(pView->lSteps == lSteps + 3);
    CHECK(pcProgress::CountedTurns() == (unsigned int)(lTurns + 2));
    const LONG lMissionTurns = pView->lMissionTurns;
    pcProgress::SimTurns(5);
    pcProgress::MissionStart();
    CHECK(pView->lMissionTurns == 0);
    CHECK(pView->lSimTurns == 0);
    CHECK(pView->lTurns == lTurns + 2);
    pcProgress::Turn();
    CHECK(pView->lMissionTurns == 1);
    CHECK(pcProgress::MissionTurns() == 1u);
    CHECK(pView->lTurns == lTurns + 3);
    InterlockedExchange(&pView->lTurns, lTurns + 2);
    InterlockedExchange(&pView->lMissionTurns, lMissionTurns);

    WatchdogHold(true);
    pView->lStall = 1;
    const bool bRequested = pcProgress::StallRequested();
    pView->lStall = 0;
    const bool bCleared = pcProgress::StallRequested();
    WatchdogHold(false);
    CHECK(bRequested);
    CHECK_FALSE(bCleared);

    const LONG lSimTurns = pView->lSimTurns;
    const LONG lNoVictory = pView->lNoVictory;
    pcProgress::SimTurns(7);
    CHECK(pView->lSimTurns == 7);
    CHECK(pcProgress::SimTurnsWritten() == 7u);
    pcProgress::NoVictory(true);
    CHECK(pView->lNoVictory == 1);
    pcProgress::NoVictory(false);
    CHECK(pView->lNoVictory == 0);
    const LONG lFrames = pView->lFrames;
    const LONG lArenaPage = pView->lArenaPage;
    pcProgress::Frames(4012);
    CHECK(pView->lFrames == 4012);
    CHECK(pView->lArenaPage == lArenaPage);
    pcProgress::Arena((const void*)(UINT_PTR)0x80010000u);
    CHECK(pView->lArenaPage == 0x8001);
    CHECK(pView->lFrames == 4012);
    CHECK(pView->lNoVictory == 0);
    InterlockedExchange(&pView->lFrames, lFrames);
    InterlockedExchange(&pView->lArenaPage, lArenaPage);
    CHECK(pView->lTurns == lTurns + 2);
    CHECK(pView->lSteps == lSteps + 3);
    CHECK(pView->lStall == 0);
    pcProgress::SimTurns((unsigned int)lSimTurns);
    pcProgress::NoVictory(lNoVictory != 0);

    pcProgress::Open();
    pcProgress::Turn();
    pcProgress::Step();
    CHECK(pView->lTurns == lTurns + 3);
    CHECK(pView->lSteps == lSteps + 4);

    UnmapViewOfFile((LPCVOID)pView);
    CloseHandle(hMap);
}
