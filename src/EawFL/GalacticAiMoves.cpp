#include "EawFL/GalacticAiMoves.h"

#include <algorithm>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiRoutes.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticSim.h"

using GalacticAiMoves::Block;
using GalacticAiMoves::HasFleet;
using GalacticAiMoves::kMaxBlocks;
using GalacticAiMoves::kNone;

namespace
{
struct State
{
    Block akBlocks[kMaxBlocks];
    unsigned int uBlocks;
    unsigned int uSerial;
    bool bFull;
};

struct Way
{
    int iPlayer;
    unsigned int uTo;
    GalacticAiData::Reach eReach;
};

State* spState;

bool HasMembers(const Block& b)
{
    unsigned int uUnit = 0;
    return GalacticAiBuild::Members(b.uGoal, b.uForce, &uUnit, 1) != 0;
}

float Toll(unsigned int uPlanet, void* pUser)
{
    const Way& k = *static_cast<const Way*>(pUser);
    if (uPlanet == k.uTo && k.eReach >= GalacticAiData::kReachEnemyDestination)
    {
        return GalacticAiReach::Usable(k.iPlayer, uPlanet) ? 0.0f : -1.0f;
    }
    return GalacticPaths::Restricted(uPlanet) ? -1.0f : GalacticAiReach::Toll(k.iPlayer, uPlanet, k.eReach);
}

bool Foreign(int iPlayer, unsigned int uPlanet)
{
    const int iOccupier = GalacticFleets::Occupier(uPlanet);
    return iOccupier >= 0 && iOccupier != iPlayer;
}

unsigned int NextHop(const Block& b, unsigned int uFrom, unsigned int* auPath, bool& bBribe)
{
    Way kWay = {b.iPlayer, b.uTo, b.eReach};
    const unsigned int uPath =
        GalacticAiReach::Toll(b.iPlayer, uFrom, b.eReach) < 0.0f
            ? 0
            : GalacticPaths::FindPath(uFrom, b.uTo, 0, Toll, &kWay, auPath, GalacticFleets::kMaxPath);
    if (uPath < 2)
    {
        return 0;
    }
    if (Foreign(b.iPlayer, auPath[1]))
    {
        bBribe = auPath[1] != b.uTo && GalacticCorruption::Benefits(b.iPlayer);
        if (!bBribe && (b.eReach == GalacticAiData::kReachFriendlyOnly ||
                        b.eReach == GalacticAiData::kReachFriendlyIgnoreThreat))
        {
            return 0;
        }
    }
    return 2;
}

unsigned int NextIdleHop(const Block& b, unsigned int uFrom, unsigned int* auPath)
{
    const GalacticAiRoutes::Route kRoute = GalacticAiRoutes::Find(b.iPlayer, uFrom, b.uTo);
    const bool bSafe = kRoute.bFound && kRoute.fThreat <= 0.0f &&
                       GalacticAiRoutes::Path(b.iPlayer, uFrom, b.uTo, auPath, GalacticFleets::kMaxPath) >= 2;
    return bSafe && !Foreign(b.iPlayer, auPath[1]) ? 2 : 0;
}

void Advance(Block& b)
{
    b.bWants = GalacticConflicts::AnyOpen();
    if (!b.bWants && HasFleet(b) && (b.bIdle || b.uTask || HasMembers(b)))
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(b.uFleet);
        unsigned int auPath[GalacticFleets::kMaxPath];
        const bool bReady = kFleet.iOwner == b.iPlayer && !kFleet.bOnLeg && kFleet.uPlanet < GalacticSim::Planets();
        bool bBribe = false;
        const unsigned int uPath = !bReady || kFleet.uPlanet == b.uTo ? 0
                                   : b.bIdle                          ? NextIdleHop(b, kFleet.uPlanet, auPath)
                                                                      : NextHop(b, kFleet.uPlanet, auPath, bBribe);
        if (uPath)
        {
            b.bFinished = !GalacticFleets::MoveAlong(b.iPlayer, b.uFleet, auPath, uPath);
            if (!b.bFinished && bBribe)
            {
                GalacticFleets::Set_Should_AI_Fleet_Pay_Bribe(b.uFleet);
            }
            if (!b.bFinished && b.bRaid)
            {
                GalacticFleets::Set_Raid_Destination_Planet(b.uFleet, b.uTo);
            }
            return;
        }
    }
    b.bFinished = !b.bWants;
    if (!b.bIdle && HasFleet(b))
    {
        GalacticFleets::Recheck(b.uFleet);
    }
}

bool StandsAt(const Block& b, unsigned int uPlanet)
{
    return HasFleet(b) && !GalacticFleets::At(b.uFleet).bOnLeg && GalacticFleets::At(b.uFleet).uPlanet == uPlanet;
}

void TellConflict(const Block& b, GalacticAiBuild::Event eEvent)
{
    if (!b.bIdle && !b.uTask)
    {
        const GalacticAi::Signal kSignal = {b.uGoal, b.uForce, (unsigned int)eEvent, FocDatabase::kNone, -1, -1};
        GalacticAi::Tell(kSignal);
    }
}

template <typename Fn>
void Remove(Fn fnGone)
{
    Block* const pEnd = std::remove_if(spState->akBlocks, spState->akBlocks + spState->uBlocks, fnGone);
    spState->uBlocks = (unsigned int)(pEnd - spState->akBlocks);
}

unsigned int Add(const Block& kBlock)
{
    if (spState->uBlocks == kMaxBlocks)
    {
        if (!spState->bFull)
        {
            EawLog("galactic ai: over %u moves wait, more are refused", kMaxBlocks);
        }
        spState->bFull = true;
        return 0;
    }
    Block& b = spState->akBlocks[spState->uBlocks++];
    b = kBlock;
    b.uSerial = ++spState->uSerial;
    b.uFleetSerial = GalacticFleets::At(b.uFleet).uSerial;
    Advance(b);
    return b.uSerial;
}
}

bool GalacticAiMoves::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (spState)
    {
        memset(spState, 0, sizeof(State));
    }
    return spState != 0;
}

void GalacticAiMoves::End()
{
    EawFree(spState);
    spState = 0;
}

unsigned int GalacticAiMoves::Order(int iPlayer, unsigned int uFleet, unsigned int uTo, GalacticAiData::Reach eReach,
                                    unsigned int uGoal, unsigned int uForce, unsigned int uTask, bool bRaid)
{
    if (!spState || uFleet >= GalacticFleets::Count() || uTo >= GalacticSim::Planets())
    {
        return 0;
    }
    Block kBlock = {};
    kBlock.uConflict = kNone;
    Remove([&](const Block& b) {
        const bool bOld = !b.bIdle && b.uGoal == uGoal && b.uForce == uForce && b.uTask == uTask;
        kBlock.uConflict = bOld ? b.uConflict : kBlock.uConflict;
        return bOld;
    });
    kBlock.iPlayer = iPlayer;
    kBlock.uFleet = uFleet;
    kBlock.uTo = uTo;
    kBlock.eReach = eReach;
    kBlock.uGoal = uGoal;
    kBlock.uForce = uForce;
    kBlock.uTask = uTask;
    kBlock.bRaid = bRaid;
    return Add(kBlock);
}

unsigned int GalacticAiMoves::OrderIdle(int iPlayer, unsigned int uFleet, unsigned int uTo)
{
    if (!spState || uFleet >= GalacticFleets::Count() || uTo >= GalacticSim::Planets())
    {
        return 0;
    }
    Block kBlock = {};
    kBlock.iPlayer = iPlayer;
    kBlock.uFleet = uFleet;
    kBlock.uTo = uTo;
    kBlock.bIdle = true;
    kBlock.uConflict = kNone;
    return Add(kBlock);
}

bool GalacticAiMoves::Tracks(unsigned int uFleet)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        const Block& b = spState->akBlocks[i];
        if (b.bIdle && b.uFleet == uFleet && HasFleet(b))
        {
            return true;
        }
    }
    return false;
}

const Block* GalacticAiMoves::Find(unsigned int uSerial)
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

bool GalacticAiMoves::HasFleet(const Block& kBlock)
{
    return kBlock.uFleet < GalacticFleets::Count() && GalacticFleets::At(kBlock.uFleet).bAlive &&
           GalacticFleets::At(kBlock.uFleet).uSerial == kBlock.uFleetSerial;
}

unsigned int GalacticAiMoves::Blocks()
{
    return spState ? spState->uBlocks : 0;
}

void GalacticAiMoves::Close(unsigned int uGoal)
{
    if (spState)
    {
        Remove([&](const Block& b) { return !b.bIdle && b.uGoal == uGoal; });
    }
}

void GalacticAiMoves::Drop(unsigned int uSerial)
{
    if (spState && uSerial)
    {
        Remove([&](const Block& b) { return b.uSerial == uSerial; });
    }
}

void GalacticAiMoves::Service(int iPlayer)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        Block& b = spState->akBlocks[i];
        if (b.iPlayer == iPlayer && (b.bWants || (!b.bFinished && !HasFleet(b))))
        {
            Advance(b);
        }
    }
    if (spState)
    {
        Remove([&](const Block& b) { return b.iPlayer == iPlayer && b.bIdle && b.bFinished; });
    }
}

void GalacticAiMoves::Arrived(unsigned int uFleet)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        Block& b = spState->akBlocks[i];
        b.bWants = b.bWants || (b.uFleet == uFleet && HasFleet(b) && (b.bIdle || !b.bFinished));
    }
}

void GalacticAiMoves::Engaged(unsigned int uPlanet)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        Block& b = spState->akBlocks[i];
        if (b.uConflict != uPlanet && StandsAt(b, uPlanet))
        {
            b.uConflict = uPlanet;
            b.bFinished = false;
            b.bWants = false;
            TellConflict(b, GalacticAiBuild::kSpaceConflictBegin);
        }
    }
}

void GalacticAiMoves::Disengaged(unsigned int uPlanet)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        Block& b = spState->akBlocks[i];
        if (b.uConflict == uPlanet)
        {
            b.uConflict = kNone;
            b.bWants = StandsAt(b, uPlanet);
            b.bFinished = !b.bWants;
            TellConflict(b, GalacticAiBuild::kSpaceConflictEnd);
        }
    }
}

void GalacticAiMoves::Retreated(unsigned int uFleet)
{
    for (unsigned int i = 0; spState && i < spState->uBlocks; ++i)
    {
        Block& b = spState->akBlocks[i];
        if (b.uFleet == uFleet && HasFleet(b))
        {
            b.uFleet = GalacticFleets::kNoFleet;
            b.bFinished = true;
            b.bWants = false;
        }
    }
}
