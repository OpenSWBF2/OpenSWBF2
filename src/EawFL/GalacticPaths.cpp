#include "EawFL/GalacticPaths.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using GalacticPaths::Link;
using GalacticPaths::kMaxLinks;

const unsigned int kMaxPlanets = FocCampaign::kMaxPlanets;

struct State
{
    unsigned int uPlanets;
    unsigned int uLinks;
    unsigned int uRefused;
    float fMaxJump;
    float fMaxFactor;
    unsigned int auOffset[kMaxPlanets];
    unsigned int auCount[kMaxPlanets];
    bool abRestricted[kMaxPlanets];
    int aiRouteTo[kMaxPlanets];
    Link akLinks[kMaxLinks];
};

State* spState = 0;

float Distance(const float* afA, const float* afB)
{
    const float fX = afA[0] - afB[0];
    const float fY = afA[1] - afB[1];
    const float fZ = afA[2] - afB[2];
    return sqrtf(fX * fX + fY * fY + fZ * fZ);
}

float TypeFactor(FocDatabase::Object uType)
{
    const float f = FocDatabase::GetFloat(uType, "HS_Speed_Factor", 1.0f);
    return f > 0.0f ? f : 1.0f;
}

void RoutesFrom(const FocCampaign::Start& kStart, unsigned int uPlanet, int* aiRouteTo)
{
    for (unsigned int j = 0; j < kStart.uPlanets; ++j)
    {
        aiRouteTo[j] = -1;
    }
    for (unsigned int r = kStart.uRoutes; r-- > 0;)
    {
        const FocCampaign::Route& kRoute = kStart.akRoutes[r];
        if (kRoute.uA == uPlanet && kRoute.uB < kStart.uPlanets)
        {
            aiRouteTo[kRoute.uB] = (int)r;
        }
        else if (kRoute.uB == uPlanet && kRoute.uA < kStart.uPlanets)
        {
            aiRouteTo[kRoute.uA] = (int)r;
        }
    }
}

template <typename Fn>
void ForEachPair(const FocCampaign::Start& kStart, Fn fnPair)
{
    unsigned int uTaken = 0;
    for (unsigned int i = kStart.uPlanets; i-- > 0;)
    {
        if (kStart.akPlanets[i].bBackground)
        {
            continue;
        }
        RoutesFrom(kStart, i, spState->aiRouteTo);
        for (unsigned int j = i; j-- > 0;)
        {
            if (kStart.akPlanets[j].bBackground)
            {
                continue;
            }
            const int iRoute = spState->aiRouteTo[j];
            const float fDistance = Distance(kStart.akPlanets[j].afPos, kStart.akPlanets[i].afPos);
            if (iRoute < 0 && fDistance > spState->fMaxJump)
            {
                continue;
            }
            if (uTaken + 2 > kMaxLinks)
            {
                ++spState->uRefused;
                continue;
            }
            uTaken += 2;
            const float fCost = iRoute >= 0
                                    ? JsMath::Fround(fDistance / TypeFactor(kStart.akRoutes[iRoute].uType))
                                    : fDistance;
            fnPair(i, j, iRoute, fCost);
        }
    }
}

const char* RouteName(int iRoute)
{
    return iRoute >= 0 ? FocDatabase::Name(GalacticSim::Start().akRoutes[iRoute].uType) : "-";
}

void LogLinks()
{
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        const float* const afPos = GalacticSim::Start().akPlanets[p].afPos;
        EawLog("galactic paths planet %u %s at %.9g %.9g %.9g", p, GalacticSim::PlanetName(p), (double)afPos[0],
               (double)afPos[1], (double)afPos[2]);
        char acLine[1000];
        int iLen = 0;
        for (unsigned int k = 0; k < spState->auCount[p]; ++k)
        {
            const Link& kLink = spState->akLinks[spState->auOffset[p] + k];
            char acItem[160];
            _snprintf(acItem, sizeof(acItem) - 1, " %s/%.9g/%s", GalacticSim::PlanetName(kLink.uTo),
                      (double)kLink.fCost, RouteName(kLink.iRoute));
            acItem[sizeof(acItem) - 1] = 0;
            const int iItem = (int)strlen(acItem);
            if (iLen + iItem >= (int)sizeof(acLine))
            {
                EawLog("galactic links %s:%s", GalacticSim::PlanetName(p), acLine);
                iLen = 0;
            }
            memcpy(acLine + iLen, acItem, (size_t)iItem + 1);
            iLen += iItem;
        }
        if (iLen > 0 || spState->auCount[p] == 0)
        {
            acLine[iLen] = 0;
            EawLog("galactic links %s:%s", GalacticSim::PlanetName(p), acLine);
        }
    }
}

struct Search
{
    float afG[kMaxPlanets];
    float afF[kMaxPlanets];
    int aiPrev[kMaxPlanets];
    unsigned char auState[kMaxPlanets];
    int aiSlot[kMaxPlanets];
    unsigned int auHeap[kMaxPlanets];
    unsigned int uSize;
    float afGoal[3];
    float fFactor;

    float H(unsigned int i) const
    {
        return JsMath::Fround(Distance(GalacticSim::Start().akPlanets[i].afPos, afGoal) / fFactor);
    }

    void Put(unsigned int k, unsigned int i)
    {
        auHeap[k] = i;
        aiSlot[i] = (int)k;
    }

    void Up(unsigned int k)
    {
        const unsigned int i = auHeap[k];
        while (k > 0)
        {
            const unsigned int uParent = (k - 1) >> 1;
            if (!(afF[i] < afF[auHeap[uParent]]))
            {
                break;
            }
            Put(k, auHeap[uParent]);
            k = uParent;
        }
        Put(k, i);
    }

    void Down(unsigned int k)
    {
        const unsigned int i = auHeap[k];
        for (;;)
        {
            unsigned int c = 2 * k + 1;
            if (c >= uSize)
            {
                break;
            }
            if (c + 1 < uSize && afF[auHeap[c + 1]] < afF[auHeap[c]])
            {
                ++c;
            }
            if (!(afF[auHeap[c]] < afF[i]))
            {
                break;
            }
            Put(k, auHeap[c]);
            k = c;
        }
        Put(k, i);
    }
};
}

bool GalacticPaths::Build()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic paths: out of memory for the link table (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    const FocCampaign::Start& kStart = GalacticSim::Start();
    spState->uPlanets = kStart.uPlanets;
    spState->fMaxJump = FocCampaign::MoveRange();
    spState->fMaxFactor = 1.0f;
    ForEachPair(kStart, [&](unsigned int i, unsigned int j, int, float) {
        ++spState->auCount[i];
        ++spState->auCount[j];
    });
    unsigned int uOffset = 0;
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        spState->auOffset[p] = uOffset;
        uOffset += spState->auCount[p];
        spState->auCount[p] = 0;
    }
    if (spState->uRefused > 0)
    {
        EawLog("galactic paths: the link table is full (%u)", spState->uRefused);
    }
    spState->uRefused = 0;
    ForEachPair(kStart, [&](unsigned int i, unsigned int j, int iRoute, float fCost) {
        const Link kToJ = {j, iRoute, fCost};
        const Link kToI = {i, iRoute, fCost};
        spState->akLinks[spState->auOffset[i] + spState->auCount[i]++] = kToJ;
        spState->akLinks[spState->auOffset[j] + spState->auCount[j]++] = kToI;
        spState->uLinks += 2;
        if (iRoute >= 0)
        {
            const float fFactor = TypeFactor(kStart.akRoutes[iRoute].uType);
            spState->fMaxFactor = fFactor > spState->fMaxFactor ? fFactor : spState->fMaxFactor;
        }
    });
    EawLog("galactic paths: links %u/%u", spState->uLinks, kMaxLinks);
    if (GalacticSim::Verbose())
    {
        LogLinks();
    }
    return true;
}

void GalacticPaths::End()
{
    if (spState)
    {
        EawFree(spState);
        spState = 0;
    }
}

unsigned int GalacticPaths::Links(unsigned int uPlanet, const Link** ppOut)
{
    if (!spState || uPlanet >= spState->uPlanets)
    {
        *ppOut = 0;
        return 0;
    }
    *ppOut = spState->akLinks + spState->auOffset[uPlanet];
    return spState->auCount[uPlanet];
}

float GalacticPaths::MaxFactor()
{
    return spState ? spState->fMaxFactor : 1.0f;
}

float GalacticPaths::RouteFactor(int iRoute)
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    return iRoute >= 0 && (unsigned int)iRoute < kStart.uRoutes ? TypeFactor(kStart.akRoutes[iRoute].uType) : 1.0f;
}

unsigned int GalacticPaths::FindPath(unsigned int uFrom, unsigned int uTo, CanEnter pfnEnter, Penalty pfnPenalty,
                                     void* pUser, unsigned int* puOut, unsigned int uMax)
{
    if (!spState || uFrom >= spState->uPlanets || uTo >= spState->uPlanets || uMax == 0)
    {
        return 0;
    }
    if (uFrom == uTo)
    {
        puOut[0] = uFrom;
        return 1;
    }
    static Search skSearch;
    Search& s = skSearch;
    const unsigned int n = spState->uPlanets;
    for (unsigned int i = 0; i < n; ++i)
    {
        s.afG[i] = HUGE_VALF;
        s.afF[i] = 0.0f;
        s.aiPrev[i] = -1;
        s.auState[i] = 0;
        s.aiSlot[i] = -1;
    }
    s.uSize = 0;
    memcpy(s.afGoal, GalacticSim::Start().akPlanets[uTo].afPos, sizeof(s.afGoal));
    s.fFactor = spState->fMaxFactor;
    s.afG[uFrom] = 0.0f;
    s.afF[uFrom] = s.H(uFrom);
    s.auState[uFrom] = 1;
    s.auHeap[s.uSize++] = uFrom;
    s.aiSlot[uFrom] = 0;
    while (s.uSize > 0)
    {
        const unsigned int u = s.auHeap[0];
        const unsigned int uLast = s.auHeap[--s.uSize];
        if (s.uSize > 0)
        {
            s.auHeap[0] = uLast;
            s.aiSlot[uLast] = 0;
            s.Down(0);
        }
        s.auState[u] = 2;
        if (u == uTo)
        {
            unsigned int uHops = 1;
            for (unsigned int i = uTo; i != uFrom; i = (unsigned int)s.aiPrev[i])
            {
                ++uHops;
            }
            if (uHops > uMax)
            {
                EawLog("galactic paths: path of %u planets over the limit %u", uHops, uMax);
                return 0;
            }
            unsigned int k = uHops;
            for (unsigned int i = uTo; i != uFrom; i = (unsigned int)s.aiPrev[i])
            {
                puOut[--k] = i;
            }
            puOut[0] = uFrom;
            return uHops;
        }
        const Link* const pLinks = spState->akLinks + spState->auOffset[u];
        for (unsigned int k = 0; k < spState->auCount[u]; ++k)
        {
            const Link& l = pLinks[k];
            const unsigned int v = l.uTo;
            if (s.auState[v] == 2)
            {
                if (s.afG[u] + l.fCost < s.afG[v])
                {
                    EawLog("galactic paths: closed node %u reopen skipped", v);
                }
                continue;
            }
            if (pfnEnter && !pfnEnter(v, pUser))
            {
                continue;
            }
            const float fExtra = pfnPenalty ? pfnPenalty(v, pUser) : 0.0f;
            if (fExtra < 0.0f)
            {
                continue;
            }
            const float fCost = s.afG[u] + l.fCost + fExtra;
            if (!(fCost < s.afG[v]))
            {
                continue;
            }
            s.afG[v] = fCost;
            s.afF[v] = fCost + s.H(v);
            s.aiPrev[v] = (int)u;
            if (s.auState[v] == 1)
            {
                s.Up((unsigned int)s.aiSlot[v]);
            }
            else
            {
                s.auState[v] = 1;
                s.auHeap[s.uSize++] = v;
                s.Up(s.uSize - 1);
            }
        }
    }
    return 0;
}

namespace
{
struct Route
{
    unsigned int uTo;
    int iOwner;
    bool bBenefits;
    bool bStealth;
};

FocDatabase::Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players() ? GalacticSim::Player((unsigned int)iPlayer).uFaction
                                                                          : FocDatabase::kNone;
}

bool AlliedPlayers(int iA, int iB)
{
    return GalacticTypes::Allied(FactionOf(iA), FactionOf(iB));
}

int Controller(const GalacticSim::SimPlanet& kPlanet)
{
    return kPlanet.iControlPlayer >= 0 ? kPlanet.iControlPlayer : kPlanet.iOwner;
}

bool Benefits(FocDatabase::Object uFaction)
{
    return uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false);
}

bool Corrupted(unsigned int uPlanet)
{
    return GalacticSim::Start().akPlanets[uPlanet].iCorruption != -1;
}

float Strength(const GalacticSim::SimPlanet& kPlanet)
{
    const FocDatabase::Object uFaction = FactionOf(Controller(kPlanet));
    return uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Is_Neutral", false) ? 0.0f
                                                                                                : kPlanet.fControl;
}

bool FleetPresenceKnown(unsigned int uPlanet, int iViewer)
{
    const FocDatabase::Object uViewer = FactionOf(iViewer);
    const char* const pcViewer = uViewer != FocDatabase::kNone ? FocDatabase::Name(uViewer) : "";
    if (GalacticTypes::SameName(pcViewer, "Rebel") || GalacticTypes::SameName(pcViewer, "Underworld"))
    {
        return true;
    }
    if (Corrupted(uPlanet) && Benefits(uViewer))
    {
        return true;
    }
    const FocDatabase::Object uTarget = FactionOf(Controller(GalacticSim::Planet(uPlanet)));
    return uTarget != FocDatabase::kNone && uTarget == uViewer;
}

float HumanRoute(unsigned int uPlanet, void* pUser)
{
    const Route& k = *(const Route*)pUser;
    const FocCampaign::Start& kStart = GalacticSim::Start();
    if (k.iOwner < 0 || (unsigned int)k.iOwner >= kStart.uPlayers || uPlanet >= kStart.uPlanets ||
        !kStart.akPlayers[k.iOwner].abDiscovered[uPlanet])
    {
        return -1.0f;
    }
    if (uPlanet == k.uTo || k.bStealth || !GalacticPaths::HostilePresence(uPlanet, k.iOwner))
    {
        return 0.0f;
    }
    return k.bBenefits && Corrupted(uPlanet) ? 100.0f : -1.0f;
}

bool MakeRoute(unsigned int uFleet, unsigned int uTo, Route* pRoute)
{
    if (!spState || uFleet >= GalacticFleets::Count() || !GalacticFleets::At(uFleet).bAlive)
    {
        return false;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    pRoute->uTo = uTo;
    pRoute->iOwner = kFleet.iOwner;
    pRoute->bBenefits = Benefits(FactionOf(kFleet.iOwner));
    pRoute->bStealth = GalacticPaths::AllStealth(uFleet);
    return true;
}

bool SourceHeld(const Route& k, unsigned int uFrom)
{
    return !k.bStealth && GalacticPaths::HostilePresence(uFrom, k.iOwner) && !(k.bBenefits && Corrupted(uFrom));
}

unsigned int Reach(Route& kRoute, unsigned int uFrom, bool* pbOut, unsigned int uMax)
{
    if (uFrom >= spState->uPlanets || uMax < spState->uPlanets)
    {
        return 0;
    }
    const unsigned int n = spState->uPlanets;
    static bool sabSeen[kMaxPlanets];
    static unsigned int sauQueue[kMaxPlanets];
    for (unsigned int i = 0; i < n; ++i)
    {
        sabSeen[i] = false;
        pbOut[i] = false;
    }
    pbOut[uFrom] = true;
    if (SourceHeld(kRoute, uFrom))
    {
        return 1;
    }
    sabSeen[uFrom] = true;
    unsigned int uQueue = 0;
    sauQueue[uQueue++] = uFrom;
    unsigned int uReach = 0;
    for (unsigned int q = 0; q < uQueue; ++q)
    {
        const GalacticPaths::Link* pLinks = 0;
        const unsigned int uLinks = GalacticPaths::Links(sauQueue[q], &pLinks);
        for (unsigned int k = 0; k < uLinks; ++k)
        {
            const unsigned int v = pLinks[k].uTo;
            if (sabSeen[v])
            {
                continue;
            }
            kRoute.uTo = v;
            if (HumanRoute(v, &kRoute) < 0.0f)
            {
                continue;
            }
            sabSeen[v] = true;
            pbOut[v] = true;
            ++uReach;
            kRoute.uTo = GalacticFleets::kNoPlanet;
            if (HumanRoute(v, &kRoute) >= 0.0f)
            {
                sauQueue[uQueue++] = v;
            }
        }
    }
    return uReach + 1;
}
}

bool GalacticPaths::AllStealth(unsigned int uFleet)
{
    if (uFleet >= GalacticFleets::Count() || !GalacticFleets::At(uFleet).bAlive)
    {
        return false;
    }
    unsigned int uMembers = 0;
    for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        ++uMembers;
        if (!GalacticProduction::IsStealth(kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType))
        {
            return false;
        }
    }
    return uMembers > 0;
}

bool GalacticPaths::HostilePresence(unsigned int uPlanet, int iOwner)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iController = Controller(kPlanet);
    if (kPlanet.iStationLevel > 0)
    {
        return !(iController >= 0 && AlliedPlayers(iOwner, iController) && Strength(kPlanet) > 0.0f);
    }
    if (!FleetPresenceKnown(uPlanet, iOwner))
    {
        return false;
    }
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (kFleet.bAlive && kFleet.uPlanet == uPlanet && !kFleet.bOnLeg && kFleet.uMembers > 0 &&
            !AlliedPlayers(iOwner, kFleet.iOwner))
        {
            return true;
        }
    }
    return false;
}

unsigned int GalacticPaths::HumanPath(unsigned int uFleet, unsigned int uTo, unsigned int* puOut, unsigned int uMax)
{
    Route kRoute;
    if (!MakeRoute(uFleet, uTo, &kRoute))
    {
        return 0;
    }
    const unsigned int uFrom = GalacticFleets::At(uFleet).uPlanet;
    if (uFrom == GalacticFleets::kNoPlanet || SourceHeld(kRoute, uFrom))
    {
        return 0;
    }
    return FindPath(uFrom, uTo, 0, HumanRoute, &kRoute, puOut, uMax);
}

unsigned int GalacticPaths::HumanReach(unsigned int uFleet, bool* pbOut, unsigned int uMax)
{
    Route kRoute;
    if (!MakeRoute(uFleet, GalacticFleets::kNoPlanet, &kRoute))
    {
        return 0;
    }
    return Reach(kRoute, GalacticFleets::At(uFleet).uPlanet, pbOut, uMax);
}

unsigned int GalacticPaths::HumanReachFrom(int iOwner, unsigned int uFrom, bool bStealth, bool* pbOut, unsigned int uMax)
{
    if (!spState)
    {
        return 0;
    }
    Route kRoute;
    kRoute.uTo = GalacticFleets::kNoPlanet;
    kRoute.iOwner = iOwner;
    kRoute.bBenefits = Benefits(FactionOf(iOwner));
    kRoute.bStealth = bStealth;
    return Reach(kRoute, uFrom, pbOut, uMax);
}

bool GalacticPaths::Barred(unsigned int uFleet, unsigned int uTo)
{
    if (!spState || uTo >= spState->uPlanets || !spState->abRestricted[uTo] || uFleet >= GalacticFleets::Count())
    {
        return false;
    }
    const int iOwner = GalacticFleets::At(uFleet).iOwner;
    if (iOwner < 0 || (unsigned int)iOwner >= GalacticSim::Players())
    {
        return false;
    }
    const bool bStoryEntry = false;
    return GalacticSim::Player((unsigned int)iOwner).bHuman && !bStoryEntry;
}
