#pragma once

namespace InvasionBlockStatus
{
const unsigned int kMaxBlocks = 1024;

enum Signal
{
    kGroundConflictBegin,
    kGroundConflictEnd,
    kActionCompleted
};

struct Block
{
    unsigned int uSerial;
    unsigned int uPlanet;
    unsigned int uGoal;
    unsigned int uForce;
    bool bFinished;
    bool bResult;
};

bool Begin();
void End();
unsigned int Order(int iPlayer, unsigned int uFleet, unsigned int uGoal, unsigned int uForce);
const Block* Find(unsigned int uSerial);
unsigned int Blocks();
void Close(unsigned int uGoal);
void Receive_Signal(unsigned int uPlanet, Signal eSignal, bool bWon = false);
}
