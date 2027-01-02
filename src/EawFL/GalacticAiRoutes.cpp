#include "EawFL/GalacticAiRoutes.h"

#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiForces.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/JsMath.h"

namespace
{
typedef unsigned long long Cost;

const Cost kMissing = ~0ull;
const double kForceUnit = 100.0;
const double kDistanceUnit = 10.0;
const double kMaxForce = 1.0e9;

struct Table
{
    unsigned int uDue;
    Cost* puCosts;
    unsigned short* pusPrevious;
};

struct State
{
    unsigned int uPlanets;
    Table akTables[FocCampaign::kMaxPlayers];
};

State* spState;

Table* Of(int iPlayer)
{
    return spState && iPlayer >= 0 && iPlayer < (int)FocCampaign::kMaxPlayers && spState->akTables[iPlayer].puCosts
               ? &spState->akTables[iPlayer]
               : 0;
}

bool Known(unsigned int uPlanet)
{
    return uPlanet < spState->uPlanets && !GalacticSim::Planet(uPlanet).bBackground;
}

bool Entering(int iPlayer, unsigned int uPlanet, Cost* puOut)
{
    double dForce = 0.0;
    if (!Known(uPlanet) || !GalacticAiReach::Usable(iPlayer, uPlanet) ||
        !GalacticAiForces::PlanetTotal(iPlayer, GalacticAiForces::kEnemy, GalacticAiForces::kSpace, uPlanet, ~0ull,
                                       &dForce))
    {
        return false;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.uStation != FocDatabase::kNone &&
        !GalacticAiForces::Related(iPlayer, GalacticAiForces::kFriendly, kPlanet.iOwner))
    {
        dForce += GalacticAutoResolve::StrategicPower(kPlanet.uStation);
    }
    if (!(dForce >= 0.0) || dForce > kMaxForce)
    {
        return false;
    }
    *puOut = (Cost)(dForce / kForceUnit) << 32;
    return true;
}

void Build(int iPlayer, Table& kTable)
{
    const unsigned int n = spState->uPlanets;
    static Cost sauEntering[FocCampaign::kMaxPlanets];
    static bool sabOpen[FocCampaign::kMaxPlanets];
    for (unsigned int i = 0; i < n; ++i)
    {
        sabOpen[i] = Entering(iPlayer, i, &sauEntering[i]);
    }
    memset(kTable.puCosts, 0xFF, n * n * sizeof(Cost));
    memset(kTable.pusPrevious, 0xFF, n * n * sizeof(unsigned short));
    for (unsigned int i = 0; i < n; ++i)
    {
        kTable.puCosts[i * n + i] = 0;
        const GalacticPaths::Link* pLinks = 0;
        const unsigned int uLinks = sabOpen[i] ? GalacticPaths::Links(i, &pLinks) : 0;
        for (unsigned int l = 0; l < uLinks; ++l)
        {
            const unsigned int uTo = pLinks[l].uTo;
            if (sabOpen[uTo])
            {
                const float fScaled = JsMath::Fround((double)pLinks[l].fCost * kDistanceUnit);
                kTable.puCosts[i * n + uTo] = sauEntering[uTo] | (Cost)fScaled;
                kTable.pusPrevious[i * n + uTo] = (unsigned short)i;
            }
        }
    }
    for (unsigned int k = 0; k < n; ++k)
    {
        const Cost* const puFrom = kTable.puCosts + k * n;
        for (unsigned int i = 0; sabOpen[k] && i < n; ++i)
        {
            Cost* const puRow = kTable.puCosts + i * n;
            const Cost uInto = puRow[k];
            if (i == k || uInto == kMissing)
            {
                continue;
            }
            for (unsigned int j = 0; j < n; ++j)
            {
                if (puFrom[j] != kMissing && uInto + puFrom[j] < puRow[j])
                {
                    puRow[j] = uInto + puFrom[j];
                    kTable.pusPrevious[i * n + j] = kTable.pusPrevious[k * n + j];
                }
            }
        }
    }
}

float Threat(Cost uCost)
{
    return JsMath::Fround((double)(uCost >> 32) * kForceUnit);
}
}

bool GalacticAiRoutes::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->uPlanets = GalacticSim::Planets();
    const unsigned int uCells = spState->uPlanets * spState->uPlanets;
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        Table& kTable = spState->akTables[p];
        if (GalacticAiData::TypeOf((int)p) == GalacticAiData::kNone)
        {
            continue;
        }
        kTable.puCosts = (Cost*)EawAlloc(uCells * sizeof(Cost) + 1);
        kTable.pusPrevious = (unsigned short*)EawAlloc(uCells * sizeof(unsigned short) + 1);
        if (!kTable.puCosts || !kTable.pusPrevious)
        {
            return false;
        }
        memset(kTable.puCosts, 0xFF, uCells * sizeof(Cost));
        memset(kTable.pusPrevious, 0xFF, uCells * sizeof(unsigned short));
    }
    return true;
}

void GalacticAiRoutes::End()
{
    for (unsigned int p = 0; spState && p < FocCampaign::kMaxPlayers; ++p)
    {
        EawFree(spState->akTables[p].puCosts);
        EawFree(spState->akTables[p].pusPrevious);
    }
    EawFree(spState);
    spState = 0;
}

void GalacticAiRoutes::Start(int iPlayer)
{
    Table* const pTable = Of(iPlayer);
    if (!pTable)
    {
        return;
    }
    unsigned int uNonhuman = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        uNonhuman += GalacticAiData::HumanSeat((int)i) ? 0 : 1;
    }
    const float fShare = JsMath::Fround((double)kRefreshFrames / (uNonhuman ? uNonhuman : 1));
    pTable->uDue = GalacticClock::ModeFrame() +
                   (uNonhuman < 2 ? kRefreshFrames
                                  : (unsigned int)JsMath::Fround(JsMath::Fround((double)fShare * iPlayer) + 0.5));
    Build(iPlayer, *pTable);
}

void GalacticAiRoutes::Service(int iPlayer)
{
    Table* const pTable = Of(iPlayer);
    const unsigned int uNow = GalacticClock::ModeFrame();
    if (pTable && pTable->uDue <= uNow)
    {
        pTable->uDue = uNow + kRefreshFrames;
        Build(iPlayer, *pTable);
    }
}

GalacticAiRoutes::Route GalacticAiRoutes::Find(int iPlayer, unsigned int uFrom, unsigned int uTo)
{
    Route kRoute = {false, kMissingThreat, kMissingThreat, JsMath::Fround(65535.0 / kDistanceUnit)};
    const Table* const pTable = Of(iPlayer);
    if (!pTable || !Known(uFrom) || !Known(uTo))
    {
        return kRoute;
    }
    const unsigned int uCell = uFrom * spState->uPlanets + uTo;
    const Cost uCost = pTable->puCosts[uCell];
    if (uCost != kMissing)
    {
        const unsigned int uPrevious = pTable->pusPrevious[uCell];
        kRoute.bFound = true;
        kRoute.fThreat = Threat(uCost);
        kRoute.fPrefix = uFrom == uTo ? 0.0f : Threat(pTable->puCosts[uFrom * spState->uPlanets + uPrevious]);
        kRoute.fDistance = JsMath::Fround((double)(uCost & 0xFFFFFFFFu) / kDistanceUnit);
    }
    return kRoute;
}

unsigned int GalacticAiRoutes::Path(int iPlayer, unsigned int uFrom, unsigned int uTo, unsigned int* puOut,
                                    unsigned int uMax)
{
    const Table* const pTable = Of(iPlayer);
    if (!pTable || !Known(uFrom) || !Known(uTo) || uFrom == uTo ||
        pTable->puCosts[uFrom * spState->uPlanets + uTo] == kMissing)
    {
        return 0;
    }
    const unsigned short* const pusRow = pTable->pusPrevious + uFrom * spState->uPlanets;
    unsigned int uCount = 1;
    for (unsigned int i = uTo; i != uFrom; i = pusRow[i])
    {
        ++uCount;
    }
    if (uCount > uMax)
    {
        return 0;
    }
    unsigned int k = uCount;
    for (unsigned int i = uTo; i != uFrom; i = pusRow[i])
    {
        puOut[--k] = i;
    }
    puOut[0] = uFrom;
    return uCount;
}
