#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticScoring
{
struct Hooks
{
    void (*pfnBattleStart)(unsigned int uPlanet);
    void (*pfnUnitDestroyed)(unsigned int uObject, FocDatabase::Object uType, int iOwner, int iKiller,
                             unsigned int uPlanet);
    void (*pfnStarbaseLevel)(unsigned int uPlanet, FocDatabase::Object uOld, FocDatabase::Object uNew, int iKiller);
    void (*pfnPlanetFaction)(unsigned int uPlanet, int iNew, int iOld);
    void (*pfnProduction)(unsigned int uEvent, unsigned int uPlanet, FocDatabase::Object uType,
                          unsigned int uObject);
    void (*pfnService)();
    unsigned int (*pfnKills)(int iVictimOwner, FocDatabase::Object* puTypes, unsigned int* puCounts,
                             unsigned int uMax);
    bool (*pfnLosses)(unsigned int uBattle);
};

void SetHooks(const Hooks* pHooks);
void BattleStart(unsigned int uPlanet);
void UnitDestroyed(unsigned int uObject, FocDatabase::Object uType, int iOwner, int iKiller, unsigned int uPlanet);
void StarbaseLevelChange(unsigned int uPlanet, FocDatabase::Object uOld, FocDatabase::Object uNew, int iKiller);
void PlanetFactionChange(unsigned int uPlanet, int iNew, int iOld);
void Production(unsigned int uEvent, unsigned int uPlanet, FocDatabase::Object uType, unsigned int uObject);
void Service();
bool LossesReady(unsigned int uBattle);
unsigned int Kills(int iVictimOwner, FocDatabase::Object* puTypes, unsigned int* puCounts, unsigned int uMax);
}
