#pragma once

#include "EawFL/GalacticAiData.h"

namespace GalacticAiMoves
{
const unsigned int kMaxBlocks = 4096;
const unsigned int kNone = 0xFFFFFFFFu;

struct Block
{
    unsigned int uSerial;
    int iPlayer;
    unsigned int uFleet;
    unsigned int uFleetSerial;
    unsigned int uTo;
    GalacticAiData::Reach eReach;
    unsigned int uGoal;
    unsigned int uForce;
    unsigned int uTask;
    unsigned int uConflict;
    bool bRaid;
    bool bIdle;
    bool bFinished;
    bool bWants;
};

bool Begin();
void End();
unsigned int Order(int iPlayer, unsigned int uFleet, unsigned int uTo, GalacticAiData::Reach eReach, unsigned int uGoal,
                   unsigned int uForce, unsigned int uTask = 0, bool bRaid = false);
unsigned int OrderIdle(int iPlayer, unsigned int uFleet, unsigned int uTo);
bool Tracks(unsigned int uFleet);
const Block* Find(unsigned int uSerial);
bool HasFleet(const Block& kBlock);
unsigned int Blocks();
void Close(unsigned int uGoal);
void Drop(unsigned int uSerial);
void Service(int iPlayer);
void Arrived(unsigned int uFleet);
void Engaged(unsigned int uPlanet);
void Disengaged(unsigned int uPlanet);
void Retreated(unsigned int uFleet);
}
