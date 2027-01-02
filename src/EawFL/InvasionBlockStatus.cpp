#include "EawFL/InvasionBlockStatus.h"

#include <algorithm>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAi.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"

using InvasionBlockStatus::Block;
using InvasionBlockStatus::kMaxBlocks;

namespace
{
struct State
{
    Block akBlocks[kMaxBlocks];
    unsigned int uBlocks;
    unsigned int uSerial;
};

State* spState;

template <typename Fn>
void Remove(Fn fnGone)
{
    Block* const pEnd = std::remove_if(spState->akBlocks, spState->akBlocks + spState->uBlocks, fnGone);
    spState->uBlocks = (unsigned int)(pEnd - spState->akBlocks);
}

bool Listed(unsigned int uPlanet, unsigned int uFleet)
{
    for (unsigned int i = 0; i < GalacticConflicts::Count(); ++i)
    {
        const GalacticConflicts::Conflict& kConflict = GalacticConflicts::At(i);
        if (kConflict.bLive && kConflict.uLayer == GalacticConflicts::kLand && kConflict.uPlanet == uPlanet &&
            kConflict.uFleet == uFleet && kConflict.uFleetSerial == GalacticFleets::At(uFleet).uSerial)
        {
            return true;
        }
    }
    return false;
}
}

bool InvasionBlockStatus::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (spState)
    {
        memset(spState, 0, sizeof(State));
    }
    return spState != 0;
}

void InvasionBlockStatus::End()
{
    EawFree(spState);
    spState = 0;
}

unsigned int InvasionBlockStatus::Order(int iPlayer, unsigned int uFleet, unsigned int uGoal, unsigned int uForce)
{
    if (!spState || uFleet >= GalacticFleets::Count() || !GalacticFleets::At(uFleet).bAlive ||
        GalacticFleets::At(uFleet).bOnLeg || GalacticFleets::At(uFleet).uPlanet >= GalacticSim::Planets())
    {
        return 0;
    }
    Remove([&](const Block& b) { return b.uGoal == uGoal && b.uForce == uForce; });
    if (spState->uBlocks == kMaxBlocks)
    {
        EawLog("galactic ai: over %u invasions wait, more are refused", kMaxBlocks);
        return 0;
    }
    const unsigned int uPlanet = GalacticFleets::At(uFleet).uPlanet;
    Block& b = spState->akBlocks[spState->uBlocks++];
    memset(&b, 0, sizeof(b));
    b.uSerial = ++spState->uSerial;
    b.uPlanet = uPlanet;
    b.uGoal = uGoal;
    b.uForce = uForce;
    if (GalacticFleets::Allied(iPlayer, GalacticConflicts::DefendingPlayer(uPlanet)))
    {
        EawLog("galactic ai goal %u force %u: no invasion of %s, it is the force's own", uGoal, uForce,
               GalacticSim::PlanetName(uPlanet));
    }
    else if (!Listed(uPlanet, uFleet))
    {
        b.bFinished = !GalacticConflicts::Admit(uPlanet, GalacticConflicts::kLand, GalacticConflicts::kPlan, iPlayer, uFleet);
        if (!b.bFinished)
        {
            GalacticStory::LandingOrdered(uFleet, uPlanet);
        }
    }
    return b.uSerial;
}

const Block* InvasionBlockStatus::Find(unsigned int uSerial)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        if (spState->akBlocks[i].uSerial == uSerial)
        {
            return &spState->akBlocks[i];
        }
    }
    return 0;
}

unsigned int InvasionBlockStatus::Blocks()
{
    return spState ? spState->uBlocks : 0;
}

void InvasionBlockStatus::Close(unsigned int uGoal)
{
    if (spState)
    {
        Remove([&](const Block& b) { return b.uGoal == uGoal; });
    }
}

void InvasionBlockStatus::Receive_Signal(unsigned int uPlanet, Signal eSignal, bool bWon)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        Block& b = spState->akBlocks[i];
        if (b.uPlanet != uPlanet || b.bFinished)
        {
            continue;
        }
        if (eSignal == kActionCompleted)
        {
            b.bResult = bWon;
            b.bFinished = true;
            continue;
        }
        const unsigned int uEvent = eSignal == kGroundConflictBegin ? GalacticAiBuild::kGroundConflictBegin
                                                                    : GalacticAiBuild::kGroundConflictEnd;
        const GalacticAi::Signal kSignal = {b.uGoal, b.uForce, uEvent, FocDatabase::kNone, -1, -1};
        GalacticAi::Tell(kSignal);
    }
}
