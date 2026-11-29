#include <windows.h>
#include <stdio.h>

#include "pcProgress.h"

static pcProgress::Block sFallback;
static pcProgress::Block* volatile spBlock;
static HANDLE shMap;

static pcProgress::Block* Shared()
{
    pcProgress::Block* pBlock = spBlock;
    return pBlock != 0 ? pBlock : &sFallback;
}

void pcProgress::FormatName(char* pcOut, unsigned int uiSize, unsigned long ulPid)
{
    if (pcOut == 0 || uiSize == 0)
    {
        return;
    }
    _snprintf(pcOut, uiSize, "Local\\OpenSWBF2Progress.%lu", ulPid);
    pcOut[uiSize - 1] = 0;
}

void pcProgress::Open()
{
    if (spBlock != 0)
    {
        return;
    }
    char acName[64];
    FormatName(acName, sizeof(acName), GetCurrentProcessId());
    HANDLE hMap = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Block), acName);
    if (hMap == 0)
    {
        return;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle(hMap);
        return;
    }
    void* pView = MapViewOfFile(hMap, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(Block));
    if (pView == 0)
    {
        CloseHandle(hMap);
        return;
    }
    shMap = hMap;
    spBlock = (Block*)pView;
}

void pcProgress::Turn()
{
    InterlockedIncrement(&Shared()->lTurns);
    InterlockedIncrement(&Shared()->lMissionTurns);
}

void pcProgress::Step()
{
    InterlockedIncrement(&Shared()->lSteps);
}

void pcProgress::SimTurns(unsigned int uiTurns)
{
    InterlockedExchange(&Shared()->lSimTurns, (LONG)uiTurns);
}

void pcProgress::MissionStart()
{
    InterlockedExchange(&Shared()->lMissionTurns, 0);
    InterlockedExchange(&Shared()->lSimTurns, 0);
}

void pcProgress::NoVictory(bool bSet)
{
    InterlockedExchange(&Shared()->lNoVictory, bSet ? 1 : 0);
}

void pcProgress::Frames(unsigned int uiFrames)
{
    InterlockedExchange(&Shared()->lFrames, (LONG)uiFrames);
}

void pcProgress::Arena(const void* pArena)
{
    InterlockedExchange(&Shared()->lArenaPage, (LONG)((UINT_PTR)pArena >> 16));
}

bool pcProgress::StallRequested()
{
    return Shared()->lStall != 0;
}

bool pcProgress::IsShared()
{
    return spBlock != 0;
}

unsigned int pcProgress::CountedTurns()
{
    return (unsigned int)Shared()->lTurns;
}

unsigned int pcProgress::SimTurnsWritten()
{
    return (unsigned int)Shared()->lSimTurns;
}

unsigned int pcProgress::MissionTurns()
{
    return (unsigned int)Shared()->lMissionTurns;
}
