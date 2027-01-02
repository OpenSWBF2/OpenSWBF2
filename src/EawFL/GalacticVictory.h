#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticVictory
{
const unsigned int kKinds = 11;
const unsigned int kMaxConditions = 256;
const unsigned int kMaxWaits = 64;
const unsigned int kMaxDeadLeaders = 64;

enum
{
    kAllPlanets,
    kOpponentNoPlanets,
    kCreditsAccrued,
    kSuperweaponDestruction,
    kPercentageControl,
    kHomeworldAndLeader,
    kSuperweaponLastPlanet,
    kSuperweaponKillsLeader,
    kKillEnemyLeader,
    kNamedPlanets,
    kCyclesElapsed
};

bool Begin();
void End();
bool OwnerChanged(unsigned int uPlanet);
void Fiscal();
void Leader();
void Credits(int iPlayer);
void Superweapon(int iPlayer);
void HeroLost(unsigned int uObject, int iKiller);
void HeroKilled(unsigned int uObject, int iKiller);
void HeroReturned(int iOwner, FocDatabase::Object uType, FocDatabase::Object uGroup);
void Latch(unsigned int uKind, int iPlayer, unsigned int uFrames);
void Wait();
void ReleaseWait(bool bEvaluate);
void Service();
bool Found();
int Winner();
unsigned int Kind();
unsigned int FoundFrame();
bool Pending();
int PendingPlayer();
unsigned int PendingKind();
int PendingLeft();
}
