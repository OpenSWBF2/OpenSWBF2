#include "EawFL/GalacticAiReach.h"

#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiForces.h"
#include "EawFL/GalacticAiPerception.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticSim.h"

namespace
{
const unsigned int kReuseFrames = 300;

struct List
{
    bool bKnown;
    unsigned int uStamp;
    unsigned int uCount;
};

struct State
{
    unsigned int uPlanets;
    unsigned int uSpaceForce;
    unsigned int auSlot[FocCampaign::kMaxPlayers];
    bool abSeen[FocCampaign::kMaxPlanets];
    unsigned short ausQueue[FocCampaign::kMaxPlanets];
    List* pLists;
    unsigned short* pusSites;
};

struct Access
{
    bool bAllied;
    bool bEnter;
    bool bRoot;
};

State* spState;

unsigned int Row(int iPlayer, unsigned int uTarget, unsigned int uReach)
{
    return (spState->auSlot[iPlayer] * spState->uPlanets + uTarget) * GalacticAiData::kReachPolicies + uReach;
}

Access AccessOf(int iPlayer, unsigned int uPlanet, GalacticAiData::Reach eReach)
{
    const bool bAny = eReach == GalacticAiData::kReachAny;
    const bool bDefended = bAny || eReach == GalacticAiData::kReachFriendlyIgnoreThreat;
    const bool bBadIfNoForce = eReach >= GalacticAiData::kReachEnemyUndefended;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const bool bAllied = GalacticAiForces::Related(iPlayer, GalacticAiForces::kFriendly, kPlanet.iOwner);
    const bool bBypass = GalacticCorruption::Benefits(iPlayer) && GalacticCorruption::Corrupted(uPlanet);
    bool bHeld = false;
    if (kPlanet.iStationLevel != 0)
    {
        bHeld = !GalacticAiForces::Related(iPlayer, GalacticAiForces::kFriendly, kPlanet.iStationOwner);
    }
    else
    {
        static const GalacticAiPerception::Params kNone = {};
        double dForce = 0.0;
        bHeld = !GalacticAiPerception::Read(spState->uSpaceForce, 0, kNone, iPlayer, (int)uPlanet, &dForce) ||
                dForce != 0.0;
    }
    const bool bOpen = bBypass || !bHeld;
    Access kAccess;
    kAccess.bAllied = bAllied;
    kAccess.bRoot = bAllied && (bDefended || bOpen);
    kAccess.bEnter = GalacticAiReach::Usable(iPlayer, uPlanet) &&
                     (bAllied || bBypass || bAny ? bDefended || bOpen : bBadIfNoForce && bOpen);
    return kAccess;
}

unsigned int Flood(int iPlayer, unsigned int uStart, GalacticAiData::Reach eReach, unsigned short* pusOut)
{
    unsigned int uFound = 0;
    unsigned int uQueued = 1;
    spState->ausQueue[0] = (unsigned short)uStart;
    spState->abSeen[uStart] = true;
    for (unsigned int i = 0; i < uQueued; ++i)
    {
        const unsigned int uPlanet = spState->ausQueue[i];
        if (AccessOf(iPlayer, uPlanet, eReach).bAllied)
        {
            pusOut[uFound++] = (unsigned short)uPlanet;
        }
        const GalacticPaths::Link* pLinks = 0;
        const unsigned int uLinks = GalacticPaths::Links(uPlanet, &pLinks);
        for (unsigned int l = 0; l < uLinks; ++l)
        {
            const unsigned int uTo = pLinks[l].uTo;
            if (!spState->abSeen[uTo])
            {
                spState->abSeen[uTo] = true;
                if (AccessOf(iPlayer, uTo, eReach).bEnter)
                {
                    spState->ausQueue[uQueued++] = (unsigned short)uTo;
                }
            }
        }
    }
    return uFound;
}

unsigned int Search(int iPlayer, unsigned int uTarget, GalacticAiData::Reach eReach, unsigned short* pusOut)
{
    memset(spState->abSeen, 0, sizeof(spState->abSeen));
    const Access kTarget = AccessOf(iPlayer, uTarget, eReach);
    if (eReach < GalacticAiData::kReachEnemyDestination && !kTarget.bAllied)
    {
        return 0;
    }
    if (kTarget.bRoot)
    {
        return Flood(iPlayer, uTarget, eReach, pusOut);
    }
    unsigned int uBest = 0;
    unsigned short ausPart[FocCampaign::kMaxPlanets];
    const GalacticPaths::Link* pLinks = 0;
    const unsigned int uLinks = GalacticPaths::Links(uTarget, &pLinks);
    for (unsigned int l = 0; l < uLinks; ++l)
    {
        const unsigned int uTo = pLinks[l].uTo;
        if (spState->abSeen[uTo])
        {
            continue;
        }
        if (!AccessOf(iPlayer, uTo, eReach).bEnter)
        {
            spState->abSeen[uTo] = true;
            continue;
        }
        const unsigned int uPart = Flood(iPlayer, uTo, eReach, ausPart);
        const bool bUnion = eReach == GalacticAiData::kReachSingleHop;
        if (bUnion || uPart > uBest)
        {
            memcpy(pusOut + (bUnion ? uBest : 0), ausPart, uPart * sizeof(ausPart[0]));
            uBest = bUnion ? uBest + uPart : uPart;
        }
    }
    return uBest;
}
}

bool GalacticAiReach::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->uPlanets = GalacticSim::Planets();
    spState->uSpaceForce = GalacticAiPerception::Find("VARIABLE_TARGET.ENEMYFORCE.HASSPACEFORCE");
    unsigned int uSlots = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        spState->auSlot[i] = GalacticAiData::TypeOf((int)i) != GalacticAiData::kNone ? uSlots++ : GalacticAiData::kNone;
    }
    const unsigned int uRows = uSlots * spState->uPlanets * GalacticAiData::kReachPolicies + 1;
    spState->pLists = (List*)EawAlloc(uRows * sizeof(List));
    spState->pusSites = (unsigned short*)EawAlloc(uRows * spState->uPlanets * sizeof(unsigned short));
    if (!spState->pLists || !spState->pusSites)
    {
        return false;
    }
    memset(spState->pLists, 0, uRows * sizeof(List));
    return true;
}

void GalacticAiReach::End()
{
    if (spState)
    {
        EawFree(spState->pusSites);
        EawFree(spState->pLists);
    }
    EawFree(spState);
    spState = 0;
}

bool GalacticAiReach::Usable(int iPlayer, unsigned int uPlanet)
{
    if (GalacticAiData::TypeOf(iPlayer) == GalacticAiData::kNone || GalacticFog::AutoReveals(uPlanet))
    {
        return true;
    }
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (GalacticSim::Player(i).bHuman)
        {
            return GalacticFog::Discovered(uPlanet, (int)i);
        }
    }
    return false;
}

void GalacticAiReach::Refresh(int iPlayer)
{
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        for (unsigned int r = 0; r < GalacticAiData::kReachPolicies; ++r)
        {
            const unsigned short* pusSites = 0;
            if (GalacticAiData::TypeOf(iPlayer) != GalacticAiData::kNone)
            {
                spState->pLists[Row(iPlayer, p, r)].bKnown = false;
                Sites(iPlayer, p, (GalacticAiData::Reach)r, &pusSites);
            }
        }
    }
}

unsigned int GalacticAiReach::Sites(int iPlayer, unsigned int uTarget, GalacticAiData::Reach eReach,
                                    const unsigned short** ppOut)
{
    *ppOut = 0;
    if (GalacticAiData::TypeOf(iPlayer) == GalacticAiData::kNone || uTarget >= spState->uPlanets ||
        GalacticSim::Planet(uTarget).bBackground || eReach >= GalacticAiData::kReachPolicies)
    {
        return 0;
    }
    const unsigned int uRow = Row(iPlayer, uTarget, eReach);
    List& kList = spState->pLists[uRow];
    unsigned short* const pusSites = spState->pusSites + uRow * spState->uPlanets;
    const unsigned int uFrame = GalacticClock::SyncFrame();
    if (!kList.bKnown || uFrame > kList.uStamp + kReuseFrames)
    {
        kList.bKnown = true;
        kList.uStamp = uFrame;
        kList.uCount = Search(iPlayer, uTarget, eReach, pusSites);
    }
    *ppOut = pusSites;
    return kList.uCount;
}
