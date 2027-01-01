#include "EawFL/GalacticScoring.h"

namespace
{
const GalacticScoring::Hooks* spHooks;
}

void GalacticScoring::SetHooks(const Hooks* pHooks)
{
    spHooks = pHooks;
}

void GalacticScoring::BattleStart(unsigned int uPlanet)
{
    if (spHooks && spHooks->pfnBattleStart)
    {
        spHooks->pfnBattleStart(uPlanet);
    }
}

void GalacticScoring::UnitDestroyed(unsigned int uObject, FocDatabase::Object uType, int iOwner, int iKiller,
                                    unsigned int uPlanet)
{
    if (spHooks && spHooks->pfnUnitDestroyed)
    {
        spHooks->pfnUnitDestroyed(uObject, uType, iOwner, iKiller, uPlanet);
    }
}

void GalacticScoring::StarbaseLevelChange(unsigned int uPlanet, FocDatabase::Object uOld, FocDatabase::Object uNew,
                                          int iKiller)
{
    if (spHooks && spHooks->pfnStarbaseLevel)
    {
        spHooks->pfnStarbaseLevel(uPlanet, uOld, uNew, iKiller);
    }
}

void GalacticScoring::PlanetFactionChange(unsigned int uPlanet, int iNew, int iOld)
{
    if (spHooks && spHooks->pfnPlanetFaction)
    {
        spHooks->pfnPlanetFaction(uPlanet, iNew, iOld);
    }
}

void GalacticScoring::Production(unsigned int uEvent, unsigned int uPlanet, FocDatabase::Object uType,
                                 unsigned int uObject)
{
    if (spHooks && spHooks->pfnProduction)
    {
        spHooks->pfnProduction(uEvent, uPlanet, uType, uObject);
    }
}

void GalacticScoring::Service()
{
    if (spHooks && spHooks->pfnService)
    {
        spHooks->pfnService();
    }
}

bool GalacticScoring::LossesReady(unsigned int uBattle)
{
    return !spHooks || !spHooks->pfnLosses || spHooks->pfnLosses(uBattle);
}

unsigned int GalacticScoring::Kills(int iVictimOwner, FocDatabase::Object* puTypes, unsigned int* puCounts,
                                    unsigned int uMax)
{
    return spHooks && spHooks->pfnKills ? spHooks->pfnKills(iVictimOwner, puTypes, puCounts, uMax) : 0;
}
