#pragma once

namespace pcProgress
{
    struct Block
    {
        volatile long lTurns;
        volatile long lSteps;
        volatile long lStall;
        volatile long lSimTurns;
        volatile long lNoVictory;
        volatile long lMissionTurns;
        volatile long lFrames;
        volatile long lArenaPage;
    };

    void Open();
    void Turn();
    void Step();
    void SimTurns(unsigned int uiTurns);
    void MissionStart();
    void NoVictory(bool bSet);
    void Frames(unsigned int uiFrames);
    void Arena(const void* pArena);
    bool StallRequested();
    bool IsShared();
    unsigned int CountedTurns();
    unsigned int SimTurnsWritten();
    unsigned int MissionTurns();
    void FormatName(char* pcOut, unsigned int uiSize, unsigned long ulPid);
}
