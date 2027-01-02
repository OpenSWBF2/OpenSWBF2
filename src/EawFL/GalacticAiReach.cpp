#include "EawFL/GalacticAiReach.h"

#include <math.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiForces.h"
#include "EawFL/GalacticAiPerception.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/JsMath.h"

namespace
{
using JsMath::Fround;

const unsigned int kReuseFrames = 300;
const unsigned int kHeadersPerPlanet = 3;
const unsigned int kNoHeader = 0xFFFFFFFFu;
const float kClosedHop = 1e18f;
const float kShortestHop = 100.0f;
const float kCorruptToll = 100.0f;
const GalacticAiPerception::Params kNoParams = {};

struct List
{
    bool bKnown;
    unsigned int uStamp;
    unsigned int uCount;
};

struct Header
{
    unsigned int uPlanet;
    unsigned int uFrom;
    float fCost;
    float fTotal;
};

enum Visit
{
    kUnseen,
    kOpen,
    kClosed
};

struct Connector
{
    bool bFullLogged;
    unsigned int uHeaders;
    unsigned int uQueued;
    Header akHeaders[kHeadersPerPlanet * FocCampaign::kMaxPlanets];
    unsigned int auQueue[kHeadersPerPlanet * FocCampaign::kMaxPlanets];
    unsigned int auRoots[FocCampaign::kMaxPlanets];
    unsigned int auCounts[FocCampaign::kMaxPlanets];
    float afBest[FocCampaign::kMaxPlanets];
    Visit aeVisit[FocCampaign::kMaxPlanets];
    bool abGoal[FocCampaign::kMaxPlanets];
    bool abChosen[FocCampaign::kMaxPlanets];
};

struct Islands
{
    unsigned int uLargest;
    unsigned int uSecond;
    bool abByForce[FocCampaign::kMaxPlanets];
    bool abLargest[FocCampaign::kMaxPlanets];
};

struct State
{
    unsigned int uPlanets;
    unsigned int uSpaceForce;
    unsigned int uEnemySpace;
    unsigned int uEnemyGround;
    unsigned int auSlot[FocCampaign::kMaxPlayers];
    bool abSeen[FocCampaign::kMaxPlanets];
    unsigned short ausQueue[FocCampaign::kMaxPlanets];
    List* pLists;
    unsigned short* pusSites;
    unsigned short* pusIslands;
    Connector kConnector;
    Islands akIslands[FocCampaign::kMaxPlayers];
};

struct Access
{
    bool bAllied;
    bool bEnter;
    bool bRoot;
    bool bPaid;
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
        double dForce = 0.0;
        bHeld = !GalacticAiPerception::Read(spState->uSpaceForce, 0, kNoParams, iPlayer, (int)uPlanet, &dForce) ||
                dForce != 0.0;
    }
    const bool bOpen = bBypass || !bHeld;
    Access kAccess;
    kAccess.bAllied = bAllied;
    kAccess.bRoot = bAllied && (bDefended || bOpen);
    kAccess.bEnter = GalacticAiReach::Usable(iPlayer, uPlanet) &&
                     (bAllied || bBypass || bAny ? bDefended || bOpen : bBadIfNoForce && bOpen);
    kAccess.bPaid = bHeld && !bDefended;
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

bool Allied(int iPlayer, unsigned int uPlanet)
{
    return GalacticAiForces::Related(iPlayer, GalacticAiForces::kFriendly, GalacticSim::Planet(uPlanet).iOwner);
}

float Squared(unsigned int uA, unsigned int uB)
{
    const float* const pfA = GalacticSim::Start().akPlanets[uA].afPos;
    const float* const pfB = GalacticSim::Start().akPlanets[uB].afPos;
    float fSum = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float fStep = Fround((double)pfA[i] - pfB[i]);
        fSum = Fround((double)fSum + Fround((double)fStep * fStep));
    }
    return fSum;
}

float ForceAt(int iPlayer, unsigned int uToken, unsigned int uPlanet)
{
    double dForce = 0.0;
    return GalacticAiPerception::Read(uToken, 0, kNoParams, iPlayer, (int)uPlanet, &dForce) ? Fround(dForce) : 0.0f;
}

float HopCost(int iPlayer, unsigned int uFrom, const GalacticPaths::Link& kLink, bool bForce)
{
    if (!GalacticAiReach::Usable(iPlayer, uFrom) || !GalacticAiReach::Usable(iPlayer, kLink.uTo))
    {
        return kClosedHop;
    }
    if (Allied(iPlayer, kLink.uTo) || spState->kConnector.abChosen[kLink.uTo])
    {
        return 0.0f;
    }
    if (!bForce)
    {
        return Fround((double)kLink.fCost + kShortestHop);
    }
    const float fSpace = Fround((double)kLink.fCost + ForceAt(iPlayer, spState->uEnemySpace, kLink.uTo));
    return Fround((double)fSpace + ForceAt(iPlayer, spState->uEnemyGround, kLink.uTo));
}

float Estimate(int iPlayer, unsigned int uPlanet, unsigned int uEnd)
{
    const Connector& k = spState->kConnector;
    if (k.abGoal[uPlanet])
    {
        return 0.0f;
    }
    const float fLeft = Fround((double)Fround(sqrt((double)Squared(uPlanet, uEnd))) / GalacticPaths::MaxFactor());
    return Allied(iPlayer, uPlanet) || k.abChosen[uPlanet] ? Fround((double)fLeft * 0.5) : fLeft;
}

bool Queue(unsigned int uPlanet, unsigned int uFrom, float fCost, float fEstimate)
{
    Connector& k = spState->kConnector;
    if (k.uHeaders == kHeadersPerPlanet * spState->uPlanets)
    {
        if (!k.bFullLogged)
        {
            k.bFullLogged = true;
            EawLog("galactic ai: the connector of two islands needs more than %u steps, it is refused", k.uHeaders);
        }
        return false;
    }
    const unsigned int uHeader = k.uHeaders++;
    const Header kHeader = {uPlanet, uFrom, fCost, Fround((double)fCost + fEstimate)};
    k.akHeaders[uHeader] = kHeader;
    k.afBest[uPlanet] = fCost;
    k.aeVisit[uPlanet] = kOpen;
    unsigned int i = k.uQueued++;
    while (i && kHeader.fTotal < k.akHeaders[k.auQueue[(i - 1) / 2]].fTotal)
    {
        k.auQueue[i] = k.auQueue[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    k.auQueue[i] = uHeader;
    return true;
}

unsigned int NextHeader()
{
    Connector& k = spState->kConnector;
    const unsigned int uTop = k.auQueue[0];
    const unsigned int uMoved = k.auQueue[--k.uQueued];
    unsigned int i = 0;
    for (;;)
    {
        unsigned int uBest = uMoved;
        unsigned int uSlot = i;
        for (unsigned int c = 2 * i + 1; c <= 2 * i + 2 && c < k.uQueued; ++c)
        {
            if (k.akHeaders[k.auQueue[c]].fTotal < k.akHeaders[uBest].fTotal)
            {
                uBest = k.auQueue[c];
                uSlot = c;
            }
        }
        k.auQueue[i] = uBest;
        if (uSlot == i)
        {
            return uTop;
        }
        i = uSlot;
    }
}

void ConnectPair(int iPlayer, unsigned int uStart, unsigned int uTarget, unsigned int uEnd, bool bForce)
{
    Connector& k = spState->kConnector;
    k.uHeaders = 0;
    k.uQueued = 0;
    memset(k.aeVisit, 0, sizeof(k.aeVisit));
    memset(k.abGoal, 0, sizeof(k.abGoal));
    const unsigned int uRow = Row(iPlayer, uTarget, GalacticAiData::kReachFriendlyOnly);
    for (unsigned int i = 0; spState->pLists[uRow].bKnown && i < spState->pLists[uRow].uCount; ++i)
    {
        k.abGoal[spState->pusSites[uRow * spState->uPlanets + i]] = true;
    }
    k.abGoal[uTarget] = true;
    Queue(uStart, kNoHeader, 0.0f, 0.0f);
    while (k.uQueued)
    {
        const unsigned int uHeader = NextHeader();
        const Header kHeader = k.akHeaders[uHeader];
        if (k.abGoal[kHeader.uPlanet])
        {
            for (unsigned int h = uHeader; h != kNoHeader; h = k.akHeaders[h].uFrom)
            {
                const unsigned int uPlanet = k.akHeaders[h].uPlanet;
                k.abChosen[uPlanet] = k.abChosen[uPlanet] || !Allied(iPlayer, uPlanet);
            }
            return;
        }
        k.aeVisit[kHeader.uPlanet] = kClosed;
        const GalacticPaths::Link* pLinks = 0;
        const unsigned int uLinks = GalacticPaths::Links(kHeader.uPlanet, &pLinks);
        for (unsigned int l = 0; l < uLinks; ++l)
        {
            const unsigned int uTo = pLinks[l].uTo;
            if (k.aeVisit[uTo] == kClosed)
            {
                continue;
            }
            const float fCost = Fround((double)kHeader.fCost + HopCost(iPlayer, kHeader.uPlanet, pLinks[l], bForce));
            if (k.aeVisit[uTo] == kOpen && !(fCost < k.afBest[uTo]))
            {
                continue;
            }
            if (!Queue(uTo, uHeader, fCost, Estimate(iPlayer, uTo, uEnd)))
            {
                return;
            }
        }
    }
}

unsigned int FindRoots(int iPlayer)
{
    Connector& k = spState->kConnector;
    bool abHeld[FocCampaign::kMaxPlanets] = {};
    unsigned int uRoots = 0;
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.bBackground || kPlanet.iOwner != iPlayer || abHeld[p])
        {
            continue;
        }
        unsigned short* const pusIsland = spState->pusIslands + uRoots * spState->uPlanets;
        k.auRoots[uRoots] = p;
        k.auCounts[uRoots] = Search(iPlayer, p, GalacticAiData::kReachFriendlyIgnoreThreat, pusIsland);
        for (unsigned int i = 0; i < k.auCounts[uRoots]; ++i)
        {
            abHeld[pusIsland[i]] = true;
        }
        ++uRoots;
    }
    return uRoots;
}

unsigned int NearestRoot(unsigned int uRoot, unsigned int uRoots)
{
    const Connector& k = spState->kConnector;
    unsigned int uNearest = uRoot ? 0 : 1;
    for (unsigned int r = uNearest + 1; r < uRoots; ++r)
    {
        if (r != uRoot && Squared(k.auRoots[r], k.auRoots[uRoot]) < Squared(k.auRoots[uNearest], k.auRoots[uRoot]))
        {
            uNearest = r;
        }
    }
    return uNearest;
}

void MarkChosen(bool* pbFlags)
{
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        pbFlags[p] = pbFlags[p] || spState->kConnector.abChosen[p];
    }
    memset(spState->kConnector.abChosen, 0, sizeof(spState->kConnector.abChosen));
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
    spState->uEnemySpace = GalacticAiPerception::Find("VARIABLE_TARGET.ENEMYFORCE.SPACETOTALUNNORMALIZED");
    spState->uEnemyGround = GalacticAiPerception::Find("VARIABLE_TARGET.ENEMYFORCE.GROUNDTOTALUNNORMALIZED");
    unsigned int uSlots = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        spState->auSlot[i] = GalacticAiData::TypeOf((int)i) != GalacticAiData::kNone ? uSlots++ : GalacticAiData::kNone;
    }
    const unsigned int uRows = uSlots * spState->uPlanets * GalacticAiData::kReachPolicies + 1;
    spState->pLists = (List*)EawAlloc(uRows * sizeof(List));
    spState->pusSites = (unsigned short*)EawAlloc(uRows * spState->uPlanets * sizeof(unsigned short));
    spState->pusIslands = (unsigned short*)EawAlloc((spState->uPlanets * spState->uPlanets + 1) * sizeof(unsigned short));
    if (!spState->pLists || !spState->pusSites || !spState->pusIslands)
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
        EawFree(spState->pusIslands);
        EawFree(spState->pusSites);
        EawFree(spState->pLists);
    }
    EawFree(spState);
    spState = 0;
}

bool GalacticAiReach::Usable(int iPlayer, unsigned int uPlanet)
{
    if (!GalacticAiData::Is_AI_Player(iPlayer))
    {
        return true;
    }
    if (GalacticPaths::Restricted(uPlanet))
    {
        return false;
    }
    if (GalacticFog::AutoReveals(uPlanet))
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

float GalacticAiReach::Toll(int iPlayer, unsigned int uPlanet, GalacticAiData::Reach eReach)
{
    const bool bQuiet = eReach == GalacticAiData::kReachFriendlyIgnoreThreat;
    const Access kAccess = AccessOf(iPlayer, uPlanet, bQuiet ? GalacticAiData::kReachFriendlyOnly : eReach);
    return !kAccess.bEnter ? -1.0f : kAccess.bPaid ? kCorruptToll : 0.0f;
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

void GalacticAiReach::Connect(int iPlayer)
{
    if (!GalacticAiData::Plays(iPlayer))
    {
        return;
    }
    Islands& kIslands = spState->akIslands[iPlayer];
    Connector& k = spState->kConnector;
    kIslands.uLargest = 0;
    kIslands.uSecond = 0;
    const unsigned int uRoots = FindRoots(iPlayer);
    if (uRoots < 2)
    {
        return;
    }
    unsigned int uLargest = 0;
    unsigned int uSecond = 0;
    for (unsigned int r = 0; r < uRoots; ++r)
    {
        const unsigned int uRow = Row(iPlayer, k.auRoots[r], GalacticAiData::kReachFriendlyIgnoreThreat);
        const List kList = {true, GalacticClock::SyncFrame(), k.auCounts[r]};
        spState->pLists[uRow] = kList;
        memcpy(spState->pusSites + uRow * spState->uPlanets, spState->pusIslands + r * spState->uPlanets,
               k.auCounts[r] * sizeof(unsigned short));
        if (k.auCounts[r] > kIslands.uLargest)
        {
            kIslands.uSecond = kIslands.uLargest;
            uSecond = uLargest;
            kIslands.uLargest = k.auCounts[r];
            uLargest = r;
        }
        else if (k.auCounts[r] > kIslands.uSecond)
        {
            kIslands.uSecond = k.auCounts[r];
            uSecond = r;
        }
    }
    const unsigned int uEnd = k.auRoots[uRoots - 1];
    for (unsigned int r = 0; r < uRoots; ++r)
    {
        ConnectPair(iPlayer, k.auRoots[NearestRoot(r, uRoots)], k.auRoots[r], uEnd, true);
    }
    MarkChosen(kIslands.abByForce);
    if (kIslands.uSecond)
    {
        ConnectPair(iPlayer, k.auRoots[uSecond], k.auRoots[uLargest], uEnd, false);
    }
    MarkChosen(kIslands.abLargest);
}

double GalacticAiReach::IslandShare(int iPlayer)
{
    const Islands& kIslands = spState->akIslands[iPlayer];
    return kIslands.uSecond ? (double)kIslands.uSecond / kIslands.uLargest : 0.0;
}

bool GalacticAiReach::Connects(int iPlayer, unsigned int uPlanet, bool bLargest)
{
    const Islands& kIslands = spState->akIslands[iPlayer];
    return (bLargest ? kIslands.abLargest : kIslands.abByForce)[uPlanet];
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
