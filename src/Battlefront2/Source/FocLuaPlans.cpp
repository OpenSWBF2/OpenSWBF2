#include <math.h>
#include <stdio.h>
#include <string.h>

#include "FocLuaPlans.h"

#include "FocLua.h"
#include "FocLuaApi.h"
#include "FocLuaFreeStore.h"
#include "FocLuaObjects.h"
#include "FocLuaThreads.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiEquations.h"
#include "EawFL/GalacticAiGoals.h"
#include "EawFL/GalacticAiMoves.h"
#include "EawFL/GalacticAiPerception.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiRoutes.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/InvasionBlockStatus.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using FocLuaObjects::Handle;
using GalacticAiGoals::Goal;

const unsigned int kPlayers = FocCampaign::kMaxPlayers;
const unsigned int kMaxEvaluators = 64;
const unsigned int kMaxBonuses = 256;
const unsigned int kMaxMarkups = 1024;
const unsigned int kMaxMarked = 64;
const unsigned int kMaxStrings = 4096;
const unsigned int kMaxListed = GalacticAiData::kMaxPlans;
const unsigned int kNameSize = GalacticAiData::kNameSize;
const size_t kChargePerCall = 16;
const size_t kChargePerTarget = 64;
const char kPlanFolder[] = "DATA\\SCRIPTS\\AI\\";

enum Handler
{
    kNoHandler,
    kOwnHandler,
    kDefaultHandler
};

const unsigned int kEvents = GalacticAiBuild::kEvents;

struct Live
{
    unsigned int uGoal;
    int iInstance;
    unsigned int uStep;
    unsigned int uBlocks;
    bool bResult;
    unsigned char aucHandlers[GalacticAiData::kMaxForces][kEvents];
};

struct Evaluator
{
    char acName[kNameSize];
    int iPlayer;
    int iInstance;
    unsigned int uStep;
    bool bOff;
    bool bRunning;
    bool bCleanUp;
};

struct Bonus
{
    unsigned int uSerial;
    int iPlayer;
    unsigned int uGoal;
    int iTarget;
    float fBonus;
    long long iExpiry;
};

struct Markup
{
    unsigned int uSerial;
    int iPlayer;
    unsigned int uSlot;
    double dValue;
    unsigned int uTargets;
    unsigned short ausTargets[kMaxMarked];
};

struct State
{
    Live aakLive[kPlayers][FocLuaPlans::kMaxLive];
    FocLuaPlans::Tally akTallies[kPlayers];
    bool abFull[kPlayers];
    FocLuaPlans::Caller akCallers[FocLua::kMaxInstances];
    Evaluator akEvaluators[kMaxEvaluators];
    unsigned int uEvaluators;
    Bonus akBonuses[kMaxBonuses];
    Markup akMarkups[kMaxMarkups];
    unsigned int uSerial;
    char aacListed[kMaxListed][kNameSize];
    unsigned int uListed;
};

State* spState;
FocLuaPlans::Peaks skPeaks;
const FocLuaPlans::Tally skNoTally = {};
const FocLuaPlans::Caller skNoCaller = { -1, 0, false };
FocLuaPlans::Caller skLostCaller;

const FocLuaApi& Api()
{
    return FocLua::Api();
}

const char* Text(FocLua_State* L, int iIndex)
{
    if (Api().type(L, iIndex) != FOCLUA_TSTRING)
    {
        return 0;
    }
    const size_t uLength = Api().strlen(L, iIndex);
    FocLua::Charge(uLength + 1);
    const char* const pcText = Api().tostring(L, iIndex);
    return memchr(pcText, 0, uLength) ? 0 : pcText;
}

bool Number(FocLua_State* L, int iIndex, double* pdOut)
{
    const bool bNumber = Api().type(L, iIndex) == FOCLUA_TNUMBER;
    *pdOut = bNumber ? Api().tonumber(L, iIndex) : 0.0;
    return bNumber && JsMath::Finite(*pdOut) && fabs(*pdOut) <= GalacticAiBudget::kMaxAmount;
}

bool Boolean(FocLua_State* L, int iIndex, bool* pbOut)
{
    *pbOut = Api().toboolean(L, iIndex) != 0;
    return Api().type(L, iIndex) == FOCLUA_TBOOLEAN;
}

bool AiPlayer(FocLua_State* L, int iIndex, int* piPlayer)
{
    Handle kHandle;
    const bool bPlayer = FocLuaObjects::Read(L, iIndex, &kHandle) && kHandle.uKind == FocLuaObjects::kPlayer &&
                         FocLuaObjects::Alive(kHandle);
    *piPlayer = bPlayer ? (int)kHandle.uIndex : -1;
    return bPlayer && GalacticAiData::TypeOf(*piPlayer) != GalacticAiData::kNone;
}

bool ReadTarget(FocLua_State* L, int iIndex, Handle* pHandle, int* piPlanet)
{
    return FocLuaObjects::Read(L, iIndex, pHandle) && FocLuaPlans::PlanetOf(*pHandle, piPlanet);
}

bool ReadPlanet(FocLua_State* L, int iIndex, int* piPlanet)
{
    Handle kHandle;
    return ReadTarget(L, iIndex, &kHandle, piPlanet) && *piPlanet >= 0;
}

void PushTarget(FocLua_State* L, unsigned int uPlanet)
{
    const Handle kHandle = { FocLuaObjects::kAiTarget, uPlanet, 0 };
    FocLuaObjects::Push(L, kHandle);
}

int Answer(FocLua_State* L, bool bValue)
{
    Api().pushboolean(L, bValue ? 1 : 0);
    return 1;
}

int ReturnTrue(FocLua_State* L)
{
    return Answer(L, true);
}

int ReturnFalse(FocLua_State* L)
{
    return Answer(L, false);
}

int NoResult(FocLua_State*)
{
    return 0;
}

bool TargetAlive(const Handle& kHandle)
{
    return kHandle.uIndex == FocLuaPlans::kGlobalTarget || kHandle.uIndex < GalacticSim::Planets();
}

const Goal* FindGoal(unsigned int uSerial)
{
    FocLua::Charge(GalacticAiGoals::kMaxGoals * GalacticAiData::AiPlayers() / 8);
    return GalacticAiGoals::Find(uSerial);
}

void ChargeTasks(const Goal* pGoal, size_t uPasses)
{
    FocLua::Charge(pGoal ? uPasses * GalacticAiBuild::Tasks(pGoal->iPlayer) : 0);
}

bool ForceAlive(const Handle& kHandle)
{
    return FindGoal(kHandle.uSerial) != 0;
}

bool BonusAlive(const Handle& kHandle)
{
    return spState && spState->akBonuses[kHandle.uIndex].uSerial == kHandle.uSerial;
}

bool MarkupAlive(const Handle& kHandle)
{
    return spState && spState->akMarkups[kHandle.uIndex].uSerial == kHandle.uSerial;
}

bool Always(const Handle&)
{
    return true;
}

Live* LiveOf(unsigned int uGoal)
{
    const Goal* const pGoal = spState ? FindGoal(uGoal) : 0;
    for (unsigned int i = 0; pGoal && i < FocLuaPlans::kMaxLive; ++i)
    {
        Live& kLive = spState->aakLive[pGoal->iPlayer][i];
        if (kLive.uGoal == uGoal)
        {
            return &kLive;
        }
    }
    return 0;
}

const Goal* SelfForce(FocLua_State* L, unsigned int* puForce)
{
    Handle kHandle;
    if (!FocLuaObjects::Read(L, foclua_upvalueindex(1), &kHandle) || kHandle.uKind != FocLuaObjects::kTaskForce ||
        !FocLua::Charge(kChargePerCall))
    {
        return 0;
    }
    *puForce = kHandle.uIndex;
    const Goal* const pGoal = FindGoal(kHandle.uSerial);
    return pGoal && pGoal->iPlayer == FocLuaPlans::Calling().iPlayer ? pGoal : 0;
}

int ForceProduce(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    const int iArgs = Api().gettop(L);
    int iStage = -1;
    bool bSynchronized = false;
    if (!pGoal)
    {
        return 0;
    }
    if (iArgs > 2)
    {
        return FocLua::Reject("Produce_Force expects a staging planet and a boolean");
    }
    Handle kHandle;
    if (iArgs > 0 && Api().type(L, 1) != FOCLUA_TNIL &&
        (!ReadTarget(L, 1, &kHandle, &iStage) || iStage < 0 || kHandle.uKind == FocLuaObjects::kObject))
    {
        return FocLua::Reject("Produce_Force expects a live planet to stage at");
    }
    if (iArgs > 1 && !Boolean(L, 2, &bSynchronized))
    {
        return FocLua::Reject("Produce_Force expects a boolean as its second argument");
    }
    const bool bMagic = GalacticAiData::PlanAt(pGoal->uPlan).bMagic;
    if (bMagic && iStage < 0)
    {
        return FocLua::Reject("Produce_Force of a magic plan expects a live planet");
    }
    if (iStage < 0)
    {
        GalacticAiGoals::Set_Test_Target_Contrast(pGoal->uSerial, false);
    }
    ChargeTasks(pGoal, 2);
    if (bMagic)
    {
        GalacticAiBuild::Conjure(pGoal->uSerial, uForce, (unsigned int)iStage);
    }
    else
    {
        GalacticAiBuild::Produce(pGoal->uSerial, uForce, iStage, bSynchronized);
    }
    const Handle kBlock = { FocLuaObjects::kProduceBlock, uForce, pGoal->uSerial };
    FocLuaObjects::Push(L, kBlock);
    return 1;
}

void ChargePath()
{
    size_t uWork = GalacticSim::Planets();
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const GalacticPaths::Link* pLinks = 0;
        uWork += GalacticPaths::Links(i, &pLinks);
    }
    FocLua::Charge(uWork);
}

int MoveForce(FocLua_State* L, const char* pcCall, bool bRaid)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    if (!pGoal)
    {
        return 0;
    }
    Handle kHandle;
    int iTo = -1;
    if (Api().gettop(L) != 1 || !ReadTarget(L, 1, &kHandle, &iTo) || iTo < 0 ||
        kHandle.uKind == FocLuaObjects::kObject)
    {
        return FocLua::Reject("%s expects one planet", pcCall);
    }
    ChargeTasks(pGoal, 3);
    ChargePath();
    if (FocLua::Stopped())
    {
        return 0;
    }
    const int iFleet = GalacticAiBuild::FleetOf(pGoal->uSerial, uForce);
    if (iFleet < 0 || GalacticFleets::At((unsigned int)iFleet).uPlanet >= GalacticSim::Planets())
    {
        return FocLua::Reject("%s: the task force has no fleet in orbit", pcCall);
    }
    FocLua::Charge(bRaid ? GalacticFleets::At((unsigned int)iFleet).uMembers : 0);
    if (bRaid && !GalacticFleets::IsRaidForce((unsigned int)iFleet))
    {
        return FocLua::Reject("%s: the task force is not raid capable", pcCall);
    }
    const GalacticAiData::Reach eReach = (GalacticAiData::Reach)GalacticAiData::GoalAt(pGoal->uGoal).uReach;
    const unsigned int uBlock =
        GalacticAiMoves::Order(pGoal->iPlayer, (unsigned int)iFleet, (unsigned int)iTo, eReach, pGoal->uSerial, uForce,
                               0, bRaid);
    if (!uBlock)
    {
        return 0;
    }
    const Handle kBlock = { FocLuaObjects::kMoveBlock, 0, uBlock };
    FocLuaObjects::Push(L, kBlock);
    return 1;
}

int ForceMove(FocLua_State* L)
{
    return MoveForce(L, "Move_To", false);
}

int Raid(FocLua_State* L)
{
    return MoveForce(L, "Raid", true);
}

int Is_Raid_Capable(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    ChargeTasks(pGoal, 1);
    const int iFleet = pGoal ? GalacticAiBuild::FleetOf(pGoal->uSerial, uForce) : -1;
    FocLua::Charge(iFleet >= 0 ? GalacticFleets::At((unsigned int)iFleet).uMembers : 0);
    if (FocLua::Stopped())
    {
        return 0;
    }
    return Answer(L, iFleet >= 0 && GalacticFleets::IsRaidForce((unsigned int)iFleet));
}

int Invade(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    ChargeTasks(pGoal, 1);
    const int iFleet = pGoal ? GalacticAiBuild::FleetOf(pGoal->uSerial, uForce) : -1;
    FocLua::Charge(GalacticConflicts::Count() + InvasionBlockStatus::Blocks() + GalacticSim::Objects() / 8);
    FocLua::Charge(iFleet >= 0 ? 4 * GalacticFleets::At((unsigned int)iFleet).uMembers : 0);
    if (!pGoal || FocLua::Stopped())
    {
        return 0;
    }
    if (iFleet < 0)
    {
        EawLog("galactic ai goal %u force %u: no invasion, the task force has no fleet", pGoal->uSerial, uForce);
        return 0;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At((unsigned int)iFleet);
    if (kFleet.bOnLeg || kFleet.uPlanet >= GalacticSim::Planets())
    {
        return FocLua::Reject("Invade: the task force is not in orbit at a planet");
    }
    bool bTransport = false;
    for (unsigned int u = kFleet.uHead; u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
    {
        bTransport = bTransport || GalacticFleets::Transport(u);
    }
    if (!bTransport || !GalacticFleets::SurfaceOpen(kFleet.uPlanet))
    {
        EawLog("galactic ai goal %u force %u: no invasion of %s, %s", pGoal->uSerial, uForce,
               GalacticSim::PlanetName(kFleet.uPlanet), bTransport ? "its surface is closed" : "the fleet has no transports");
        return 0;
    }
    const unsigned int uBlock =
        InvasionBlockStatus::Order(pGoal->iPlayer, (unsigned int)iFleet, pGoal->uSerial, uForce);
    if (!uBlock)
    {
        return 0;
    }
    const Handle kBlock = { FocLuaObjects::kInvasionBlockStatus, 0, uBlock };
    FocLuaObjects::Push(L, kBlock);
    return 1;
}

int PushLandUnitsBlockStatus(FocLua_State* L, int iFleet)
{
    const Handle kBlock = { FocLuaObjects::kLandUnitsBlockStatus,
                            iFleet >= 0 ? (unsigned int)iFleet : GalacticFleets::kNoFleet,
                            iFleet >= 0 ? GalacticFleets::At((unsigned int)iFleet).uSerial : 0 };
    FocLuaObjects::Push(L, kBlock);
    return 1;
}

int Lua_Launch_Units(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    unsigned int auUnits[GalacticAi::kMaxUnits];
    ChargeTasks(pGoal, 1);
    if (!pGoal || FocLua::Stopped())
    {
        return 0;
    }
    const unsigned int uUnits = GalacticAiBuild::Members(pGoal->uSerial, uForce, auUnits, GalacticAi::kMaxUnits);
    for (unsigned int i = 0; i < uUnits; ++i)
    {
        const unsigned int uPlanet = GalacticSim::ObjectAt(auUnits[i]).uPlanet;
        if (GalacticFleets::FleetOf(auUnits[i]) >= 0 || uPlanet >= GalacticSim::Planets())
        {
            continue;
        }
        if (!FocLua::Charge(4 * GalacticFleets::Count() + GalacticSim::Objects() / 8))
        {
            return 0;
        }
        if (GalacticFleets::Is_Planet_Under_Blockade(uPlanet) || GalacticConflicts::Queued(uPlanet))
        {
            EawLog("galactic ai goal %u force %u: no launch from %s, hostile fleets hold its orbit", pGoal->uSerial,
                   uForce, GalacticSim::PlanetName(uPlanet));
            return 0;
        }
        GalacticFleets::Single(pGoal->iPlayer, auUnits[i]);
    }
    return PushLandUnitsBlockStatus(L, -1);
}

int Form_Units(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    ChargeTasks(pGoal, 4);
    FocLua::Charge(GalacticFleets::Alive() + 2 * GalacticSim::Objects());
    if (!pGoal || FocLua::Stopped())
    {
        return 0;
    }
    const int iFleet = GalacticAiBuild::FleetOf(pGoal->uSerial, uForce);
    if (iFleet < 0 || GalacticFleets::At((unsigned int)iFleet).uPlanet >= GalacticSim::Planets())
    {
        return FocLua::Reject("Form_Units: the task force has no fleet in orbit");
    }
    GalacticAiBuild::Form_Units(pGoal->uSerial, uForce);
    return PushLandUnitsBlockStatus(L, iFleet);
}

bool DeployToPlanet(unsigned int uUnit, unsigned int uPlanet)
{
    if (!FocLua::Charge(kChargePerCall + 2 * GalacticSim::Objects() + GalacticSim::Planets() +
                        GalacticFleets::Count() + GalacticMarket::Items() +
                        FocDatabase::Count(FocDatabase::GameObjects)))
    {
        return false;
    }
    GalacticAbilities::OnDeployedToPlanet(uUnit, uPlanet);
    return true;
}

bool StillIn(unsigned int uFleet, unsigned int uSerial, unsigned int uUnit)
{
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    return kFleet.bAlive && kFleet.uSerial == uSerial && uUnit != GalacticFleets::kNoFleet &&
           GalacticSim::Live(uUnit) && GalacticFleets::FleetOf(uUnit) == (int)uFleet;
}

int Activate_Ability(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    const int iArgs = Api().gettop(L);
    ChargeTasks(pGoal, 1);
    if (!pGoal || FocLua::Stopped())
    {
        return 0;
    }
    const int iFleet = GalacticAiBuild::FleetOf(pGoal->uSerial, uForce);
    if (iFleet < 0)
    {
        return 0;
    }
    if (iArgs > 1)
    {
        return FocLua::Reject("Activate_Ability: expected 0 or 1 parameters, got %d", iArgs);
    }
    FocDatabase::Object uOnly = FocDatabase::kNone;
    if (iArgs == 1)
    {
        Handle kType;
        const char* const pcType = Api().type(L, 1) == FOCLUA_TSTRING ? Api().tostring(L, 1) : 0;
        if (FocLuaObjects::Read(L, 1, &kType) && kType.uKind == FocLuaObjects::kType)
        {
            uOnly = kType.uIndex;
        }
        else if (!pcType)
        {
            return FocLua::Reject("Activate_Ability: parameter 1 is not an object type");
        }
        else
        {
            uOnly = FocDatabase::Find(FocDatabase::GameObjects, pcType);
        }
        if (uOnly == FocDatabase::kNone)
        {
            return FocLua::Reject("Activate_Ability: unknown object type %.64s", pcType ? pcType : "?");
        }
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At((unsigned int)iFleet);
    const unsigned int uSerial = kFleet.uSerial;
    const unsigned int uPlanet = kFleet.uPlanet;
    if (kFleet.bOnLeg || uPlanet >= GalacticSim::Planets())
    {
        return FocLua::Reject("Activate_Ability: the task force is not at a planet");
    }
    for (unsigned int uUnit = kFleet.uHead; StillIn((unsigned int)iFleet, uSerial, uUnit);)
    {
        const unsigned int uNext = GalacticFleets::Next(uUnit);
        if ((uOnly == FocDatabase::kNone || GalacticSim::HeldType(GalacticSim::ObjectAt(uUnit)) == uOnly) &&
            !DeployToPlanet(uUnit, uPlanet))
        {
            return 0;
        }
        uUnit = uNext;
    }
    return 0;
}

int Lua_Land_Units(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    ChargeTasks(pGoal, 3);
    FocLua::Charge(GalacticFleets::Alive() + 2 * GalacticSim::Objects());
    if (!pGoal || FocLua::Stopped())
    {
        return 0;
    }
    const int iFleet = GalacticAiBuild::FleetOf(pGoal->uSerial, uForce);
    if (iFleet < 0)
    {
        EawLog("galactic ai goal %u force %u: nothing to land, the task force has no fleet", pGoal->uSerial, uForce);
        return 0;
    }
    PushLandUnitsBlockStatus(L, iFleet);
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At((unsigned int)iFleet);
    const unsigned int uPlanet = kFleet.uPlanet;
    if (kFleet.bOnLeg || uPlanet >= GalacticSim::Planets() || !GalacticFleets::SurfaceOpen(uPlanet))
    {
        return 1;
    }
    const bool bAllied = GalacticFleets::Allied(pGoal->iPlayer, GalacticSim::Planet(uPlanet).iOwner);
    const bool bLands = bAllied && !GalacticConflicts::Queued(uPlanet);
    const unsigned int uSerial = kFleet.uSerial;
    unsigned int uLanded = GalacticFleets::Landed(uPlanet);
    unsigned int uUnit = kFleet.uTail;
    while (StillIn((unsigned int)iFleet, uSerial, uUnit) && uLanded < GalacticFleets::GroundCapacity())
    {
        const unsigned int uPrevious = GalacticSim::ObjectAt(uUnit).uPrevMember;
        if (!bAllied || !GalacticFleets::Transport(uUnit))
        {
            if (!DeployToPlanet(uUnit, uPlanet))
            {
                break;
            }
        }
        else if (bLands)
        {
            uLanded += GalacticFleets::LandObject((unsigned int)iFleet, uUnit, uPlanet) ? 1 : 0;
        }
        uUnit = uPrevious;
    }
    GalacticFleets::Sweep();
    return 1;
}

int ForceStage(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    const unsigned int uStage = pGoal ? pGoal->kEstimate.auStages[uForce] : GalacticAi::kNoStage;
    if (uStage >= GalacticSim::Planets())
    {
        return 0;
    }
    PushTarget(L, uStage);
    return 1;
}

unsigned int ForceMembers(FocLua_State* L, unsigned int* puOut)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    ChargeTasks(pGoal, 1);
    return pGoal ? GalacticAiBuild::Members(pGoal->uSerial, uForce, puOut, GalacticAi::kMaxUnits) : 0;
}

int ForceCount(FocLua_State* L)
{
    unsigned int auUnits[GalacticAi::kMaxUnits];
    Api().pushnumber(L, ForceMembers(L, auUnits));
    return 1;
}

int ForceValid(FocLua_State* L)
{
    unsigned int auUnits[GalacticAi::kMaxUnits];
    return Answer(L, ForceMembers(L, auUnits) != 0);
}

int ForceUnits(FocLua_State* L)
{
    unsigned int auUnits[GalacticAi::kMaxUnits];
    const unsigned int uUnits = ForceMembers(L, auUnits);
    Api().newtable(L);
    for (unsigned int i = 0; i < uUnits; ++i)
    {
        FocLuaObjects::PushObject(L, auUnits[i]);
        Api().rawseti(L, -2, (int)i + 1);
    }
    return 1;
}

int ForceResult(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    bool bResult = false;
    if (Api().gettop(L) != 1 || !Boolean(L, 1, &bResult))
    {
        return FocLua::Reject("Set_Plan_Result expects one boolean");
    }
    Live* const pLive = pGoal ? LiveOf(pGoal->uSerial) : 0;
    if (pLive)
    {
        pLive->bResult = bResult;
    }
    return 0;
}

int ForceRemovable(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    bool bRemovable = false;
    if (!Boolean(L, 1, &bRemovable))
    {
        return FocLua::Reject("Set_As_Goal_System_Removable expects a boolean");
    }
    if (pGoal)
    {
        GalacticAiGoals::SetRemovable(pGoal->uSerial, bRemovable);
    }
    return 0;
}

int Test_Target_Contrast(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    bool bTest = false;
    if (Api().gettop(L) != 1 || !Boolean(L, 1, &bTest))
    {
        return FocLua::Reject("Test_Target_Contrast expects one boolean");
    }
    if (!pGoal)
    {
        LOG(LogEaw, Warning, "Test_Target_Contrast: the task force has no goal");
        return 0;
    }
    GalacticAiGoals::Set_Test_Target_Contrast(pGoal->uSerial, bTest);
    return 0;
}

int ForceGoalName(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    if (!pGoal)
    {
        return 0;
    }
    Api().pushstring(L, GalacticAiData::GoalAt(pGoal->uGoal).acName);
    return 1;
}

int ForceRelease(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    ChargeTasks(pGoal, 1);
    if (pGoal)
    {
        GalacticAiBuild::ReleaseForce(pGoal->uSerial, uForce);
    }
    return 0;
}

int ForceReleaseUnit(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    Handle kHandle;
    if (pGoal && FocLuaObjects::Read(L, 1, &kHandle) && kHandle.uKind == FocLuaObjects::kObject &&
        FocLuaObjects::Alive(kHandle))
    {
        const GalacticAiSelect::Hold& kHold = GalacticAiSelect::HoldOf(kHandle.uIndex);
        if (kHold.uAssigned == pGoal->uSerial && kHold.uForce == uForce)
        {
            ChargeTasks(pGoal, 2);
            GalacticAiBuild::ReleaseUnit(kHandle.uIndex);
        }
    }
    return 0;
}

int ForceFreeStore(FocLua_State* L)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    bool bAll = pGoal != 0;
    FocLua::Charge(pGoal ? pGoal->kEstimate.uUnits : 0);
    for (unsigned int i = 0; pGoal && i < pGoal->kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = pGoal->kEstimate.akUnits[i];
        bAll = bAll && (kUnit.uForce != uForce || kUnit.iObject >= 0);
    }
    return Answer(L, bAll);
}

int SwitchProposals(FocLua_State* L, bool bBlock)
{
    unsigned int uForce = 0;
    const Goal* const pGoal = SelfForce(L, &uForce);
    Live* const pLive = pGoal ? LiveOf(pGoal->uSerial) : 0;
    if (pLive && (bBlock ? pLive->uBlocks < 0xFFFFu : pLive->uBlocks != 0))
    {
        pLive->uBlocks += bBlock ? 1 : -1;
        GalacticAiGoals::BlockProposals(pGoal->iPlayer, bBlock);
    }
    return 0;
}

int ForceBlock(FocLua_State* L)
{
    return SwitchProposals(L, true);
}

int ForceUnblock(FocLua_State* L)
{
    return SwitchProposals(L, false);
}

const char* const kapcHeldCalls[] = {
    "Reinforce", "Withdraw_Units", "Attack_Target", "Guard_Target", "Attack_Move",
};
unsigned int sauHeldCalls[sizeof(kapcHeldCalls) / sizeof(kapcHeldCalls[0])];

template <unsigned int N>
int HeldCall(FocLua_State*)
{
    if (sauHeldCalls[N]++ == 0)
    {
        LOG(LogEaw, Inform, "foclua stub: galactic_ai TaskForce.%s", kapcHeldCalls[N]);
    }
    return 0;
}

const FocLuaRegistry::Member skaForceMembers[] = {
    { "Produce_Force", ForceProduce },
    { "Move_To", ForceMove },
    { "Launch_Units", Lua_Launch_Units },
    { "Form_Units", Form_Units },
    { "Land_Units", Lua_Land_Units },
    { "Activate_Ability", Activate_Ability },
    { "Invade", Invade },
    { "Raid", Raid },
    { "Is_Raid_Capable", Is_Raid_Capable },
    { "Get_Stage", ForceStage },
    { "Get_Force_Count", ForceCount },
    { "Is_Valid", ForceValid },
    { "Get_Unit_Table", ForceUnits },
    { "Set_Plan_Result", ForceResult },
    { "Set_As_Goal_System_Removable", ForceRemovable },
    { "Test_Target_Contrast", Test_Target_Contrast },
    { "Get_Goal_Type_Name", ForceGoalName },
    { "Release_Forces", ForceRelease },
    { "Release_Unit", ForceReleaseUnit },
    { "Are_All_Units_On_Free_Store", ForceFreeStore },
    { "Block_Goal_Proposal", ForceBlock },
    { "Unblock_Goal_Proposal", ForceUnblock },
    { kapcHeldCalls[0], HeldCall<0> },
    { kapcHeldCalls[1], HeldCall<1> },
    { kapcHeldCalls[2], HeldCall<2> },
    { kapcHeldCalls[3], HeldCall<3> },
    { kapcHeldCalls[4], HeldCall<4> },
};

Handle SelfHandle(FocLua_State* L)
{
    Handle kHandle = {};
    FocLuaObjects::Read(L, foclua_upvalueindex(1), &kHandle);
    FocLua::Charge(kChargePerCall);
    return kHandle;
}

int ProduceFinished(FocLua_State* L)
{
    const Handle kBlock = SelfHandle(L);
    const Goal* const pGoal = FindGoal(kBlock.uSerial);
    ChargeTasks(pGoal, 1);
    return Answer(L, !pGoal ||
                         GalacticAiBuild::Produced(kBlock.uSerial, kBlock.uIndex) != GalacticAi::kAnswerLater);
}

int ProduceResult(FocLua_State* L)
{
    const Handle kBlock = SelfHandle(L);
    const Goal* const pGoal = FindGoal(kBlock.uSerial);
    return pGoal ? Answer(L, true) : 0;
}

const FocLuaRegistry::Member skaProduceMembers[] = {
    { "IsFinished", ProduceFinished },
    { "Result", ProduceResult },
};

const GalacticAiMoves::Block* SelfMove(FocLua_State* L)
{
    const Handle kBlock = SelfHandle(L);
    FocLua::Charge(GalacticAiMoves::Blocks());
    return GalacticAiMoves::Find(kBlock.uSerial);
}

int MoveFinished(FocLua_State* L)
{
    const GalacticAiMoves::Block* const pBlock = SelfMove(L);
    return Answer(L, !pBlock || pBlock->bFinished);
}

int MoveResult(FocLua_State* L)
{
    const GalacticAiMoves::Block* const pBlock = SelfMove(L);
    if (!pBlock || !GalacticAiMoves::HasFleet(*pBlock))
    {
        return 0;
    }
    FocLuaObjects::PushObject(L, GalacticFleets::First(pBlock->uFleet));
    return 1;
}

const FocLuaRegistry::Member skaMoveMembers[] = {
    { "IsFinished", MoveFinished },
    { "Result", MoveResult },
};

int LandUnitsBlockStatus_Is_Finished(FocLua_State* L)
{
    return Answer(L, true);
}

int LandUnitsBlockStatus_Result(FocLua_State* L)
{
    const Handle kBlock = SelfHandle(L);
    if (kBlock.uIndex >= GalacticFleets::Count() || !GalacticFleets::At(kBlock.uIndex).bAlive ||
        GalacticFleets::At(kBlock.uIndex).uSerial != kBlock.uSerial)
    {
        return 0;
    }
    FocLuaObjects::PushObject(L, GalacticFleets::First(kBlock.uIndex));
    return 1;
}

const FocLuaRegistry::Member skaLandUnitsMembers[] = {
    { "IsFinished", LandUnitsBlockStatus_Is_Finished },
    { "Result", LandUnitsBlockStatus_Result },
};

const InvasionBlockStatus::Block* SelfInvasion(FocLua_State* L)
{
    const Handle kBlock = SelfHandle(L);
    FocLua::Charge(InvasionBlockStatus::Blocks());
    return InvasionBlockStatus::Find(kBlock.uSerial);
}

int InvasionBlockStatus_Is_Finished(FocLua_State* L)
{
    const InvasionBlockStatus::Block* const pBlock = SelfInvasion(L);
    return Answer(L, !pBlock || pBlock->bFinished);
}

int InvasionBlockStatus_Result(FocLua_State* L)
{
    const InvasionBlockStatus::Block* const pBlock = SelfInvasion(L);
    return Answer(L, pBlock && pBlock->bResult);
}

const FocLuaRegistry::Member skaInvasionMembers[] = {
    { "IsFinished", InvasionBlockStatus_Is_Finished },
    { "Result", InvasionBlockStatus_Result },
};

int StarbaseFinished(FocLua_State* L)
{
    const Handle kBlock = SelfHandle(L);
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(kBlock.uIndex);
    const int iLevel = kPlanet.uStation != FocDatabase::kNone ? kPlanet.iStationLevel : 0;
    return Answer(L, iLevel >= (int)kBlock.uSerial);
}

const FocLuaRegistry::Member skaStarbaseMembers[] = {
    { "IsFinished", StarbaseFinished },
    { "Result", NoResult },
};

int WaitForStarbase(FocLua_State* L)
{
    int iPlanet = -1;
    double dLevel = 0.0;
    if (Api().gettop(L) != 2 || !ReadPlanet(L, 1, &iPlanet) || !Number(L, 2, &dLevel) || dLevel < 0.0 ||
        dLevel > FocCampaign::kMaxStationLevel)
    {
        return FocLua::Reject("WaitForStarbase expects a planet and a level from 0 to %d", FocCampaign::kMaxStationLevel);
    }
    const Handle kBlock = { FocLuaObjects::kStarbaseBlock, (unsigned int)iPlanet, (unsigned int)dLevel };
    FocLuaObjects::Push(L, kBlock);
    return 1;
}

int BonusFinished(FocLua_State* L)
{
    const Handle kBlock = SelfHandle(L);
    const Bonus& kBonus = spState->akBonuses[kBlock.uIndex];
    if (kBonus.uSerial != kBlock.uSerial)
    {
        return Answer(L, true);
    }
    FocLua::Charge(GalacticAiGoals::kMaxGoals);
    return Answer(L, GalacticAiGoals::GiveBonus(kBonus.iPlayer, kBonus.uGoal, kBonus.iTarget, kBonus.fBonus) ||
                         (long long)GalacticClock::SyncFrame() >= kBonus.iExpiry);
}

const FocLuaRegistry::Member skaBonusMembers[] = {
    { "IsFinished", BonusFinished },
    { "Result", NoResult },
};

int GiveDesireBonus(FocLua_State* L)
{
    FocLua::Charge(kChargePerCall + kMaxBonuses + GalacticAiData::Goals());
    int iPlayer = -1;
    int iTarget = -1;
    double dBonus = 0.0;
    double dSeconds = 0.0;
    Handle kHandle;
    const char* const pcGoal = Api().gettop(L) == 5 && AiPlayer(L, 1, &iPlayer) ? Text(L, 2) : 0;
    const unsigned int uGoal = pcGoal ? GalacticAiData::FindGoal(pcGoal) : GalacticAiData::kNone;
    if (uGoal == GalacticAiData::kNone || !ReadTarget(L, 3, &kHandle, &iTarget) || !Number(L, 4, &dBonus) ||
        !Number(L, 5, &dSeconds))
    {
        return FocLua::Reject("GiveDesireBonus expects an AI player, a goal type, a target and two numbers");
    }
    const long long iNow = (long long)GalacticClock::SyncFrame();
    unsigned int uRow = 0;
    while (uRow < kMaxBonuses && spState->akBonuses[uRow].uSerial && spState->akBonuses[uRow].iExpiry > iNow)
    {
        ++uRow;
    }
    if (uRow == kMaxBonuses)
    {
        return FocLua::Reject("GiveDesireBonus: %u bonuses wait already", kMaxBonuses);
    }
    skPeaks.uBonuses = uRow + 1 > skPeaks.uBonuses ? uRow + 1 : skPeaks.uBonuses;
    const double dFrames = JsMath::Fround(JsMath::Fround(dSeconds) * (float)GalacticClock::kLogicFps);
    const Bonus kBonus = { ++spState->uSerial,     iPlayer, uGoal, iTarget, JsMath::Fround(dBonus),
                           iNow + JsMath::ClampedInt(dFrames) };
    spState->akBonuses[uRow] = kBonus;
    const Handle kBlock = { FocLuaObjects::kBonusBlock, uRow, kBonus.uSerial };
    FocLuaObjects::Push(L, kBlock);
    return 1;
}

void DropMarkup(Markup& kMarkup)
{
    for (unsigned int i = 0; kMarkup.uSerial && i < kMarkup.uTargets; ++i)
    {
        GalacticAiPerception::Mark(kMarkup.iPlayer, kMarkup.ausTargets[i], -kMarkup.dValue);
    }
    kMarkup.uSerial = 0;
}

const FocLuaRegistry::Member skaMarkupMembers[] = {
    { "IsFinished", ReturnFalse },
    { "Result", ReturnTrue },
};

bool MarkTarget(FocLua_State* L, int iIndex, Markup& kMarkup)
{
    Handle kHandle;
    int iPlanet = -1;
    if (kMarkup.uTargets == kMaxMarked || !FocLuaObjects::Read(L, iIndex, &kHandle))
    {
        return false;
    }
    if (kHandle.uKind == FocLuaObjects::kPlayer && FocLuaObjects::Alive(kHandle))
    {
        iPlanet = (int)(FocCampaign::kMaxPlanets + kHandle.uIndex);
    }
    else if (!FocLuaPlans::PlanetOf(kHandle, &iPlanet) || iPlanet < 0)
    {
        return false;
    }
    kMarkup.ausTargets[kMarkup.uTargets++] = (unsigned short)iPlanet;
    return true;
}

bool MarkTargets(FocLua_State* L, int iIndex, Markup& kMarkup)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, iIndex) != FOCLUA_TTABLE)
    {
        return MarkTarget(L, iIndex, kMarkup);
    }
    const int iTop = rApi.gettop(L);
    bool bTargets = true;
    rApi.pushnil(L);
    while (bTargets && rApi.next(L, iIndex))
    {
        bTargets = MarkTarget(L, iTop + 2, kMarkup);
        rApi.settop(L, iTop + 1);
    }
    rApi.settop(L, iTop);
    return bTargets;
}

int ApplyMarkup(FocLua_State* L)
{
    const int iArgs = Api().gettop(L);
    Markup kMarkup = {};
    FocLua::Charge(kChargePerCall + kMaxMarkups + 2 * kMaxMarked);
    if (iArgs < 3 || iArgs > 4 || !AiPlayer(L, 1, &kMarkup.iPlayer) || !Number(L, 3, &kMarkup.dValue))
    {
        return FocLua::Reject("Apply_Markup expects an AI player, targets, a number and an older markup");
    }
    if (!MarkTargets(L, 2, kMarkup))
    {
        return FocLua::Reject("Apply_Markup: a target is no planet or player, or there are over %u", kMaxMarked);
    }
    kMarkup.dValue = JsMath::Fround(kMarkup.dValue);
    Handle kOld = {};
    const bool bOld = FocLuaObjects::Read(L, 4, &kOld) && kOld.uKind == FocLuaObjects::kMarkup;
    if (bOld && !MarkupAlive(kOld))
    {
        return FocLua::Reject("Apply_Markup: the older markup is gone");
    }
    unsigned int uRow = bOld ? kOld.uIndex : 0;
    while (!bOld && uRow < kMaxMarkups && spState->akMarkups[uRow].uSerial)
    {
        ++uRow;
    }
    if (uRow == kMaxMarkups)
    {
        return FocLua::Reject("Apply_Markup: %u markups are in use", kMaxMarkups);
    }
    skPeaks.uMarkups = uRow + 1 > skPeaks.uMarkups ? uRow + 1 : skPeaks.uMarkups;
    DropMarkup(spState->akMarkups[uRow]);
    kMarkup.uSerial = ++spState->uSerial;
    kMarkup.uSlot = FocLua::CurrentSlot();
    spState->akMarkups[uRow] = kMarkup;
    for (unsigned int i = 0; i < kMarkup.uTargets; ++i)
    {
        GalacticAiPerception::Mark(kMarkup.iPlayer, kMarkup.ausTargets[i], kMarkup.dValue);
    }
    const Handle kHandle = { FocLuaObjects::kMarkup, uRow, kMarkup.uSerial };
    FocLuaObjects::Push(L, kHandle);
    return 1;
}

int TargetObject(FocLua_State* L)
{
    const Handle kHandle = SelfHandle(L);
    if (kHandle.uIndex >= GalacticSim::Planets())
    {
        return 0;
    }
    FocLuaObjects::PushPlanet(L, kHandle.uIndex);
    return 1;
}

const FocLuaRegistry::Member skaTargetMembers[] = {
    { "Is_Valid", FocLuaObjects::IsValid },
    { "Get_Game_Object", TargetObject },
};

int FlushCategory(FocLua_State* L)
{
    FocLua::Charge(kChargePerCall + GalacticAiData::kMaxCategories);
    const char* const pcName = Api().gettop(L) == 1 ? Text(L, 1) : 0;
    const unsigned int uCategory = pcName ? GalacticAiData::Category(pcName) : GalacticAiData::kNone;
    if (uCategory == GalacticAiData::kNone)
    {
        return FocLua::Reject("Flush_Category expects the name of a goal category");
    }
    GalacticAiBudget::Flush(FocLuaPlans::Calling().iPlayer, uCategory);
    return 0;
}

const FocLuaRegistry::Member skaBudgetMembers[] = {
    { "Flush_Category", FlushCategory },
};

int GetCredits(FocLua_State* L)
{
    Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlayer, &kHandle))
    {
        return 0;
    }
    Api().pushnumber(L, GalacticSim::Player(kHandle.uIndex).fCredits);
    return 1;
}

int GiveMoney(FocLua_State* L)
{
    Handle kHandle;
    double dAmount = 0.0;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlayer, &kHandle))
    {
        return 0;
    }
    if (Api().gettop(L) != 1 || !Number(L, 1, &dAmount))
    {
        return FocLua::Reject("Give_Money expects one finite number");
    }
    if ((int)kHandle.uIndex != FocLuaPlans::Calling().iPlayer)
    {
        return FocLua::Reject("Give_Money reaches the player of the script only");
    }
    FocLua::Charge(kChargePerCall + GalacticSim::Planets());
    if (dAmount != 0.0)
    {
        GalacticEconomy::AdjustCredits((int)kHandle.uIndex, JsMath::Fround(dAmount));
    }
    return 0;
}

const FocLuaRegistry::Member skaPlayerMembers[] = {
    { "Get_Credits", GetCredits },
    { "Give_Money", GiveMoney },
};

GalacticAiEquations::Value Measure(unsigned int uEquation, int iPlayer, int iTarget)
{
    FocLua::Charge(GalacticAiEquations::Expanded(uEquation) + kChargePerCall);
    const GalacticAiEquations::Value kValue = GalacticAiEquations::Evaluate(uEquation, iPlayer, iTarget);
    FocLua::Charge(kValue.uWork);
    return kValue;
}

int EvaluatePerception(FocLua_State* L)
{
    const int iArgs = Api().gettop(L);
    int iPlayer = -1;
    int iTarget = -1;
    Handle kHandle;
    const char* const pcName = iArgs == 2 || iArgs == 3 ? Text(L, 1) : 0;
    if (!pcName || !AiPlayer(L, 2, &iPlayer) || (iArgs == 3 && !ReadTarget(L, 3, &kHandle, &iTarget)))
    {
        return FocLua::Reject("EvaluatePerception expects a name, an AI player and a live target");
    }
    if (FocLuaPlans::Calling().bStarting && iPlayer == FocLuaPlans::Calling().iPlayer)
    {
        return 0;
    }
    const unsigned int uEquation = GalacticAiEquations::Find(pcName);
    if (uEquation == GalacticAiEquations::kNone)
    {
        return FocLua::Reject("EvaluatePerception: %.64s is unknown", pcName);
    }
    const GalacticAiEquations::Value kValue = Measure(uEquation, iPlayer, iTarget);
    if (kValue.eAnswer != GalacticAi::kAnswerDone)
    {
        return FocLua::Reject("EvaluatePerception: %.64s has no value", pcName);
    }
    Api().pushnumber(L, kValue.dValue);
    return 1;
}

const float kNever = 1.0e18f;
const float kStrict = 0.0001f;

struct Policy
{
    const char* pcName;
    float fTolerance;
    bool bPrefix;
};

const Policy skaPolicies[] = {
    { "Friendly_Only", kStrict, false },          { "Friendly_Ignore_Threat", kNever, false },
    { "Enemy_Destination", kStrict, false },      { "Enemy_Undefended", kStrict, false },
    { "Single_Hop_Disconnected", kStrict, true }, { "Any", kNever, false },
    { "No_Threat", kStrict, false },              { "Low_Threat", 1000.0f, false },
    { "Medium_Threat", 3000.0f, false },          { "High_Threat", 5000.0f, false },
    { "Any_Threat", kNever, false },
};

bool SameWord(const char* pcWord, size_t uWord, const char* pcName)
{
    return strlen(pcName) == uWord && _strnicmp(pcWord, pcName, uWord) == 0;
}

size_t Trim(const char** ppc, size_t uWord)
{
    while (uWord && strchr(" \t\r\n", **ppc))
    {
        ++*ppc;
        --uWord;
    }
    while (uWord && strchr(" \t\r\n", (*ppc)[uWord - 1]))
    {
        --uWord;
    }
    return uWord;
}

const Policy* FindPolicy(const char* pcText)
{
    const size_t uWord = pcText ? Trim(&pcText, strlen(pcText)) : 0;
    for (const Policy& kPolicy : skaPolicies)
    {
        if (uWord && SameWord(pcText, uWord, kPolicy.pcName))
        {
            return &kPolicy;
        }
    }
    return 0;
}

bool ReadApplications(const char* pcText, unsigned int* puFlags)
{
    struct Application
    {
        const char* pcName;
        unsigned int uFlag;
    };
    static const Application skaApplications[] = {
        { "Friendly", GalacticAiData::kFriendly },
        { "Enemy", GalacticAiData::kEnemy },
        { "Neutral", GalacticAiData::kNeutral },
        { "Tactical_Location", 0 },
        { "Enemy_Unit", 0 },
        { "Friendly_Unit", 0 },
        { "Enemy_Structure", 0 },
        { "Friendly_Structure", 0 },
        { "Enemy_Build_Pad", 0 },
        { "Friendly_Build_Pad", 0 },
        { "Enemy_Reinforcement_Point", 0 },
        { "Friendly_Reinforcement_Point", 0 },
    };
    *puFlags = 0;
    for (;;)
    {
        const size_t uLength = strcspn(pcText, "|");
        const char* pcWord = pcText;
        const size_t uWord = Trim(&pcWord, uLength);
        bool bKnown = false;
        for (const Application& kApplication : skaApplications)
        {
            const bool bSame = SameWord(pcWord, uWord, kApplication.pcName);
            bKnown = bKnown || bSame;
            *puFlags |= bSame ? kApplication.uFlag : 0;
        }
        if (!bKnown || !pcText[uLength])
        {
            return bKnown;
        }
        pcText += uLength + 1;
    }
}

bool InReach(int iPlayer, unsigned int uSource, unsigned int uTarget, const Policy& kPolicy)
{
    const GalacticAiRoutes::Route kRoute = GalacticAiRoutes::Find(iPlayer, uSource, uTarget);
    return uSource == uTarget || (kPolicy.bPrefix ? kRoute.fPrefix : kRoute.fThreat) <= kPolicy.fTolerance;
}

float Square(const float* pfA, unsigned int uB)
{
    const float* const pfB = GalacticSim::Start().akPlanets[uB].afPos;
    const float fX = JsMath::Fround((double)pfA[0] - pfB[0]);
    const float fY = JsMath::Fround((double)pfA[1] - pfB[1]);
    const float fZ = JsMath::Fround((double)pfA[2] - pfB[2]);
    const float fPlane = JsMath::Fround((double)JsMath::Fround((double)fX * fX) + JsMath::Fround((double)fY * fY));
    return JsMath::Fround((double)fPlane + JsMath::Fround((double)fZ * fZ));
}

void ForcePosition(const Goal& kGoal, unsigned int uForce, float* pfOut)
{
    ChargeTasks(&kGoal, 1);
    FocLua::Charge(GalacticAi::kMaxUnits);
    unsigned int auUnits[GalacticAi::kMaxUnits];
    const unsigned int uUnits = GalacticAiBuild::Members(kGoal.uSerial, uForce, auUnits, GalacticAi::kMaxUnits);
    double adSum[3] = {};
    unsigned int uPlaced = 0;
    for (unsigned int i = 0; i < uUnits; ++i)
    {
        const int iFleet = GalacticFleets::FleetOf(auUnits[i]);
        const unsigned int uPlanet = GalacticSim::ObjectAt(auUnits[i]).uPlanet;
        const float* const pfAt = iFleet >= 0 ? GalacticFleets::At((unsigned int)iFleet).afPos
                                  : uPlanet < GalacticSim::Planets() ? GalacticSim::Start().akPlanets[uPlanet].afPos
                                                                     : 0;
        for (unsigned int k = 0; pfAt && k < 3; ++k)
        {
            adSum[k] += pfAt[k];
        }
        uPlaced += pfAt ? 1 : 0;
    }
    for (unsigned int k = 0; k < 3; ++k)
    {
        pfOut[k] = uPlaced ? JsMath::Fround(adSum[k] / uPlaced) : 0.0f;
    }
}

struct Choice
{
    unsigned int uCount;
    unsigned short ausPlanets[FocCampaign::kMaxPlanets + 1];
    float afWeights[FocCampaign::kMaxPlanets + 1];
};

void Add(Choice& kChoice, int iPlanet, double dWeight)
{
    if (dWeight > 0.0)
    {
        kChoice.ausPlanets[kChoice.uCount] = (unsigned short)iPlanet;
        kChoice.afWeights[kChoice.uCount++] = JsMath::Fround(dWeight);
    }
}

int Draw(Choice& kChoice, int iBest, float fRatio)
{
    if (iBest < 0 || !kChoice.uCount || fRatio == 0.0f)
    {
        return iBest;
    }
    float fTotal = 0.0f;
    for (unsigned int i = 0; i < kChoice.uCount; ++i)
    {
        fTotal = JsMath::Fround((double)fTotal + kChoice.afWeights[i]);
    }
    const float fBest = JsMath::Fround((double)fTotal / fRatio);
    Add(kChoice, iBest, fBest);
    const float fDraw = GalacticRandom::Float(0.0f, JsMath::Fround((double)fTotal + fBest));
    float fRunning = 0.0f;
    for (unsigned int i = 0; i < kChoice.uCount; ++i)
    {
        fRunning = JsMath::Fround((double)fRunning + kChoice.afWeights[i]);
        if (fDraw < fRunning)
        {
            return kChoice.ausPlanets[i];
        }
    }
    return iBest;
}

int FindBest(FocLua_State* L, bool bReachable)
{
    const int iArgs = Api().gettop(L);
    const int iChance = bReachable ? 5 : 4;
    const int iRange = bReachable ? 7 : 5;
    const bool bSource = bReachable && iArgs >= 6;
    int iPlayer = -1;
    Handle kHandle;
    float afForce[3] = {};
    if (iArgs < 4 || iArgs > iRange)
    {
        return FocLua::Reject("FindTarget has a wrong number of arguments");
    }
    if (!bReachable && FocLuaObjects::Read(L, 1, &kHandle) && kHandle.uKind == FocLuaObjects::kTaskForce)
    {
        const Goal* const pGoal = FindGoal(kHandle.uSerial);
        iPlayer = pGoal ? pGoal->iPlayer : -1;
        if (pGoal)
        {
            ForcePosition(*pGoal, kHandle.uIndex, afForce);
        }
    }
    if (bReachable ? !AiPlayer(L, 1, &iPlayer) : iPlayer < 0)
    {
        return FocLua::Reject("FindTarget expects %s first", bReachable ? "an AI player" : "a live task force");
    }
    const char* const pcFunction = Text(L, 2);
    const char* const pcFlags = Text(L, 3);
    const unsigned int uEquation = pcFunction ? GalacticAiEquations::Find(pcFunction) : GalacticAiEquations::kNone;
    unsigned int uFlags = 0;
    if (uEquation == GalacticAiEquations::kNone || !pcFlags || !ReadApplications(pcFlags, &uFlags))
    {
        return FocLua::Reject("FindTarget: an unknown perception or kind of target");
    }
    const Policy* const pPolicy = bReachable ? FindPolicy(Text(L, 4)) : 0;
    double dChance = 1.0;
    double dRange = 0.0;
    int iSource = -1;
    if ((bReachable && !pPolicy) ||
        (iArgs >= iChance && (!Number(L, iChance, &dChance) || !(dChance > 0.0) || dChance > 1.0)) ||
        (bSource && !ReadTarget(L, 6, &kHandle, &iSource)) || (iArgs >= iRange && !Number(L, iRange, &dRange)))
    {
        return FocLua::Reject("FindTarget: a bad reach, chance, source or distance");
    }
    const float fRange = JsMath::Fround((double)JsMath::Fround(dRange) * JsMath::Fround(dRange));
    const float fRatio = JsMath::Fround((double)JsMath::Fround(1.0 / JsMath::Fround(dChance)) - 1.0);
    const float* const pfFrom = !bReachable ? afForce
                                : iSource >= 0 ? GalacticSim::Start().akPlanets[iSource].afPos
                                               : 0;
    Choice kChoice;
    kChoice.uCount = 0;
    int iBest = -1;
    double dBest = 0.0;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        FocLua::Charge(kChargePerTarget);
        if (GalacticSim::Planet(i).bBackground || !GalacticAiGoals::Matches(iPlayer, uFlags, (int)i) ||
            (iSource >= 0 && !InReach(iPlayer, (unsigned int)iSource, i, *pPolicy)) ||
            (!bReachable && fRange != 0.0f && fRange < Square(pfFrom, i)))
        {
            continue;
        }
        const GalacticAiEquations::Value kValue = Measure(uEquation, iPlayer, (int)i);
        if (FocLua::Stopped())
        {
            return 0;
        }
        if (kValue.eAnswer != GalacticAi::kAnswerDone)
        {
            continue;
        }
        if (fRange != 0.0f && !pfFrom)
        {
            return FocLua::Reject("FindTarget: a distance needs a source with a place");
        }
        if (fRange != 0.0f && fRange < Square(pfFrom, i))
        {
            continue;
        }
        const bool bBetter = kValue.dValue > dBest;
        Add(kChoice, bBetter ? iBest : (int)i, bBetter ? dBest : kValue.dValue);
        iBest = bBetter ? (int)i : iBest;
        dBest = bBetter ? kValue.dValue : dBest;
    }
    const int iAnswer = Draw(kChoice, iBest, fRatio);
    if (iAnswer < 0)
    {
        return 0;
    }
    if (bReachable)
    {
        PushTarget(L, (unsigned int)iAnswer);
    }
    else
    {
        FocLuaObjects::PushPlanet(L, (unsigned int)iAnswer);
    }
    return 1;
}

int FindTarget(FocLua_State* L)
{
    Api().remove(L, 1);
    return FindBest(L, false);
}

int ReachableTarget(FocLua_State* L)
{
    return FindBest(L, true);
}

const FocLuaRegistry::Member skaFindMembers[] = {
    { "Reachable_Target", ReachableTarget },
};

int FindPath(FocLua_State* L)
{
    int iPlayer = -1;
    int iFrom = -1;
    int iTo = -1;
    if (Api().gettop(L) != 3 || !AiPlayer(L, 1, &iPlayer) || !ReadPlanet(L, 2, &iFrom) || !ReadPlanet(L, 3, &iTo))
    {
        return FocLua::Reject("Find_Path expects an AI player and two planets");
    }
    FocLua::Charge(kChargePerCall + 2 * GalacticSim::Planets());
    unsigned int auPath[FocCampaign::kMaxPlanets] = { (unsigned int)iFrom, (unsigned int)iFrom };
    const unsigned int uPath = iFrom == iTo ? 2
                                            : GalacticAiRoutes::Path(iPlayer, (unsigned int)iFrom, (unsigned int)iTo,
                                                                     auPath, FocCampaign::kMaxPlanets);
    if (!uPath)
    {
        return 0;
    }
    Api().newtable(L);
    for (unsigned int i = 0; i < uPath; ++i)
    {
        FocLuaObjects::PushPlanet(L, auPath[i]);
        Api().rawseti(L, -2, (int)i + 1);
    }
    return 1;
}

int FindStageArea(FocLua_State* L)
{
    int iPlayer = -1;
    int iTarget = -1;
    Handle kTarget;
    Handle kForce;
    FocLua::Charge(kChargePerCall + 4 * GalacticSim::Planets());
    if (Api().gettop(L) != 3 || !AiPlayer(L, 1, &iPlayer) || !ReadTarget(L, 2, &kTarget, &iTarget) || iTarget < 0)
    {
        return FocLua::Reject("_FindStageArea expects an AI player, a planet and a task force");
    }
    unsigned int uReach = GalacticAiData::kReachFriendlyOnly;
    if (FocLuaObjects::Read(L, 3, &kForce) && kForce.uKind == FocLuaObjects::kTaskForce)
    {
        const Goal* const pGoal = FindGoal(kForce.uSerial);
        if (!pGoal || pGoal->iPlayer != iPlayer)
        {
            return FocLua::Reject("_FindStageArea: the task force is gone or not of this player");
        }
        uReach = GalacticAiData::GoalAt(pGoal->uGoal).uReach;
    }
    unsigned int uStage = (unsigned int)iTarget;
    if (uReach != GalacticAiData::kReachSingleHop)
    {
        const unsigned short* pusSites = 0;
        if (uReach >= GalacticAiData::kReachPolicies ||
            !GalacticAiReach::Sites(iPlayer, uStage, (GalacticAiData::Reach)uReach, &pusSites))
        {
            return 0;
        }
        uStage = pusSites[0];
    }
    if (kTarget.uKind == FocLuaObjects::kAiTarget)
    {
        PushTarget(L, uStage);
    }
    else
    {
        FocLuaObjects::PushPlanet(L, uStage);
    }
    return 1;
}

int PurgeGoals(FocLua_State* L)
{
    Handle kHandle;
    if (Api().gettop(L) != 1 || !FocLuaObjects::Read(L, 1, &kHandle) || kHandle.uKind != FocLuaObjects::kPlayer)
    {
        return FocLua::Reject("Purge_Goals expects a player");
    }
    FocLua::Charge(GalacticAiGoals::kMaxGoals);
    GalacticAiGoals::Purge(FocLuaPlans::Calling().iPlayer, FocLuaPlans::Calling().uGoal);
    return 0;
}

const FocLuaRegistry::Member skaScriptMembers[] = {
    { "Debug_Should_Issue_Event_Alert", ReturnFalse },
};

int BindEnvironment(FocLua_State* L)
{
    Api().settop(L, 0);
    FocLuaRegistry::SetObject(L, "FindTarget", FindTarget, skaFindMembers, 1);
    FocLuaRegistry::SetObject(L, "Script", 0, skaScriptMembers, 1);
    FocLuaRegistry::SetObject(L, "EvaluatePerception", EvaluatePerception, 0, 0);
    FocLuaRegistry::SetObject(L, "Find_Path", FindPath, 0, 0);
    FocLuaRegistry::SetObject(L, "_FindStageArea", FindStageArea, 0, 0);
    FocLuaRegistry::SetObject(L, "Apply_Markup", ApplyMarkup, 0, 0);
    FocLuaRegistry::SetObject(L, "GiveDesireBonus", GiveDesireBonus, 0, 0);
    FocLuaRegistry::SetObject(L, "WaitForStarbase", WaitForStarbase, 0, 0);
    FocLuaRegistry::SetObject(L, "Purge_Goals", PurgeGoals, 0, 0);
    FocLuaRegistry::SetObject(L, "Is_Campaign_Game", ReturnTrue, 0, 0);
    FocLuaRegistry::SetObject(L, "Is_Multiplayer_Mode", ReturnFalse, 0, 0);
    FocLuaFreeStore::Bind(L);
    return 0;
}

template <unsigned int N>
void AddGroup(unsigned int uKind, const FocLuaRegistry::Member (&kaMembers)[N], bool (*pfnAlive)(const Handle&))
{
    const unsigned int uScripts = FocLuaObjects::ScriptBit(FocLua::kKindPlan) |
                                  FocLuaObjects::ScriptBit(FocLua::kKindEvaluator) |
                                  FocLuaObjects::ScriptBit(FocLua::kKindFreeStore);
    FocLuaObjects::AddMembers(uKind, uScripts, kaMembers, N, pfnAlive);
}

bool Failed(const FocLua::Result& kResult)
{
    return kResult.iStatus != 0 || kResult.bExit;
}

bool ShareOpen()
{
    return !FocLua::Running() && FocLua::FrameOpen(FocLua::kShareAi);
}

int PushName(FocLua_State* L, const char* pcName)
{
    Api().pushstring(L, pcName);
    Api().rawget(L, FOCLUA_GLOBALSINDEX);
    return Api().type(L, -1);
}

bool ReadFlag(FocLua_State* L, const char* pcName, bool bDefault)
{
    const bool bValue = PushName(L, pcName) == FOCLUA_TBOOLEAN ? Api().toboolean(L, -1) != 0 : bDefault;
    Api().settop(L, -2);
    return bValue;
}

double ReadNumber(FocLua_State* L, const char* pcName)
{
    const double dValue = PushName(L, pcName) == FOCLUA_TNUMBER ? Api().tonumber(L, -1) : 0.0;
    Api().settop(L, -2);
    return dValue;
}

const char* ReadNames(FocLua_State* L, int iIndex, size_t uRows)
{
    if (Api().type(L, iIndex) != FOCLUA_TSTRING)
    {
        return 0;
    }
    const char* const pcText = Api().tostring(L, iIndex);
    Api().charge(L, Api().strlen(L, iIndex) + uRows);
    for (const char* p = strpbrk(pcText, "| ,"); p; p = strpbrk(p + 1, "| ,"))
    {
        Api().charge(L, uRows);
    }
    return pcText;
}

int TypeAt(FocLua_State* L, int iTable, int iKey, const char** ppcText)
{
    Api().charge(L, FocLua::kChargePerItemLookedAt);
    Api().rawgeti(L, iTable, iKey);
    const int iType = Api().type(L, -1);
    *ppcText = ReadNames(L, -1, GalacticAiData::kMaxCategories);
    Api().settop(L, -2);
    return iType;
}

struct Definition
{
    const char* pcName;
    const char* pcWhy;
    bool bAdded;
};

struct Strings
{
    const char* apcTexts[kMaxStrings];
    unsigned int uCount;
};

bool ReadStrings(FocLua_State* L, int iTable, int iFirst, Strings& kStrings, unsigned int* puCount)
{
    const char* pcText = 0;
    *puCount = 0;
    for (int i = iFirst; TypeAt(L, iTable, i, &pcText) != FOCLUA_TNIL; ++i)
    {
        if (pcText && kStrings.uCount == kMaxStrings)
        {
            return false;
        }
        if (pcText)
        {
            kStrings.apcTexts[kStrings.uCount++] = pcText;
            ++*puCount;
        }
    }
    return true;
}

const char* ReadForces(FocLua_State* L, int iTable, Strings& kStrings, GalacticAiData::ForceText* pForces,
                       unsigned int* puForces)
{
    const char* pcText = 0;
    for (int i = 1;; ++i)
    {
        const int iType = TypeAt(L, iTable, i, &pcText);
        if (iType == FOCLUA_TNIL)
        {
            return 0;
        }
        if (iType != FOCLUA_TTABLE)
        {
            continue;
        }
        Api().rawgeti(L, iTable, i);
        const int iForce = Api().gettop(L);
        TypeAt(L, iForce, 1, &pcText);
        if (pcText && *puForces == GalacticAiData::kMaxForces)
        {
            return "it has too many task forces";
        }
        if (pcText)
        {
            GalacticAiData::ForceText& kForce = pForces[(*puForces)++];
            kForce.pcName = pcText;
            kForce.ppcEntries = kStrings.apcTexts + kStrings.uCount;
            if (!ReadStrings(L, iForce, 2, kStrings, &kForce.uEntries))
            {
                return "its task forces have too many entries";
            }
        }
        Api().settop(L, iForce - 1);
    }
}

int ReadDefinition(FocLua_State* L)
{
    Definition& kDefinition = *static_cast<Definition*>(FocLua::HostData());
    static Strings skStrings;
    GalacticAiData::ForceText akForces[GalacticAiData::kMaxForces];
    GalacticAiData::PlanText kText = {};
    skStrings.uCount = 0;
    Api().settop(L, 0);
    kText.pcName = kDefinition.pcName;
    PushName(L, "Category");
    kText.pcCategory = ReadNames(L, 1, GalacticAiData::Goals());
    kText.pForces = akForces;
    const bool bForces = PushName(L, "TaskForce") == FOCLUA_TTABLE;
    const bool bRequired = PushName(L, "RequiredCategories") == FOCLUA_TTABLE;
    kDefinition.pcWhy = !kText.pcCategory ? "it has no Category"
                        : !bForces        ? "it has no TaskForce"
                                          : ReadForces(L, 2, skStrings, akForces, &kText.uForces);
    kText.ppcRequired = skStrings.apcTexts + skStrings.uCount;
    if (!kDefinition.pcWhy && bRequired && !ReadStrings(L, 3, 1, skStrings, &kText.uRequired))
    {
        kDefinition.pcWhy = "it requires too many categories";
    }
    kText.bIgnoreTarget = ReadFlag(L, "IgnoreTarget", false);
    kText.bMagic = ReadFlag(L, "MagicPlan", false);
    kText.bFreeStoreUnits = ReadFlag(L, "AllowFreeStoreUnits", true);
    kText.bEngagedUnits = ReadFlag(L, "AllowEngagedUnits", true);
    kText.dFailureAdjust = ReadNumber(L, "PerFailureContrastAdjust");
    kText.dMinContrast = ReadNumber(L, "MinContrastScale");
    kText.dMaxContrast = ReadNumber(L, "MaxContrastScale");
    kText.dAdditionalCost = ReadNumber(L, "AdditionalCost");
    kText.dMinimumCost = ReadNumber(L, "MinimumCost");
    kDefinition.bAdded = !kDefinition.pcWhy && GalacticAiData::AddPlan(kText);
    return 0;
}

void ListPlan(const char* pcKey, size_t, void*)
{
    const size_t uFolder = sizeof(kPlanFolder) - 1;
    const char* const pcName = strlen(pcKey) > uFolder ? pcKey + uFolder : "";
    const char* const pcEnd = strrchr(pcName, '.');
    const size_t uName = pcEnd ? (size_t)(pcEnd - pcName) : 0;
    if (strpbrk(pcName, "\\/") || !uName)
    {
        return;
    }
    if (spState->uListed == kMaxListed || uName >= kNameSize)
    {
        LOG(LogEaw, Warning, "focplans: %.127s is refused, %s", pcName,
            uName >= kNameSize ? "its name is too long" : "there are too many plan files");
        return;
    }
    memcpy(spState->aacListed[spState->uListed], pcName, uName);
    spState->aacListed[spState->uListed++][uName] = '\0';
}

void LoadPlans()
{
    FocVfs::ForEach(kPlanFolder, ".lua", ListPlan, 0);
    for (unsigned int i = 0; i < spState->uListed; ++i)
    {
        Definition kDefinition = { spState->aacListed[i], "its script failed", false };
        int iInstance = 0;
        unsigned int uStep = 0;
        if (FocLuaPlans::Prepare(kDefinition.pcName, FocLua::kKindPlan, -1, 0, &iInstance, &uStep) ==
                GalacticAi::kAnswerDone &&
            Failed(FocLua::ReadHost(iInstance, "plan definition", ReadDefinition, &kDefinition)))
        {
            kDefinition.pcWhy = "its definition cannot be read";
        }
        FocLua::CloseInstance(iInstance);
        if (kDefinition.pcWhy)
        {
            LOG(LogEaw, Warning, "focplans: %s is refused, %s", kDefinition.pcName, kDefinition.pcWhy);
        }
    }
    GalacticAiData::OrderPlans();
    LOG(LogEaw, Inform, "focplans: %u of %u plan files declare a plan", GalacticAiData::Plans(), spState->uListed);
}

bool HasFunction(FocLua_State* L, const char* pcForce, const char* pcEvent)
{
    char acName[kNameSize + 32];
    sprintf(acName, "%s_%s", pcForce, pcEvent);
    const bool bFunction = PushName(L, acName) == FOCLUA_TFUNCTION;
    Api().settop(L, -2);
    return bFunction;
}

struct Attachment
{
    const Goal* pGoal;
    Live* pLive;
    bool abForces[GalacticAiData::kMaxForces];
    bool bAny;
};

bool HasUnits(const Goal& kGoal, unsigned int uForce)
{
    for (unsigned int i = 0; i < kGoal.kEstimate.uUnits; ++i)
    {
        if (kGoal.kEstimate.akUnits[i].uForce == uForce)
        {
            return true;
        }
    }
    return false;
}

int AttachPlan(FocLua_State* L)
{
    Attachment& kAttachment = *static_cast<Attachment*>(FocLua::HostData());
    const Goal& kGoal = *kAttachment.pGoal;
    const GalacticAiData::Plan& kPlan = GalacticAiData::PlanAt(kGoal.uPlan);
    Api().settop(L, 0);
    if (kGoal.iTarget >= 0)
    {
        FocLuaPlans::SetGlobal(L, "Target", FocLuaObjects::kPlanet, (unsigned int)kGoal.iTarget);
    }
    FocLuaPlans::SetGlobal(L, "AITarget", FocLuaObjects::kAiTarget, (unsigned int)kGoal.iTarget);
    for (unsigned int f = 0; f < kPlan.kForces.uCount; ++f)
    {
        const GalacticAiData::Force& kForce = GalacticAiData::ForceAt(kPlan.kForces.uFirst + f);
        if ((!kForce.bRequired && !HasUnits(kGoal, f)) || !HasFunction(L, kForce.acName, "Thread"))
        {
            continue;
        }
        kAttachment.abForces[f] = true;
        kAttachment.bAny = true;
        for (unsigned int e = 0; e < kEvents; ++e)
        {
            kAttachment.pLive->aucHandlers[f][e] =
                (unsigned char)(HasFunction(L, kForce.acName, GalacticAiBuild::EventName(e)) ? kOwnHandler
                                : HasFunction(L, "Default", GalacticAiBuild::EventName(e))   ? kDefaultHandler
                                                                             : kNoHandler);
        }
        FocLuaPlans::SetGlobal(L, kForce.acName, FocLuaObjects::kTaskForce, f, kGoal.uSerial);
    }
    FocLuaPlans::SetGlobal(L, "PlayerObject", FocLuaObjects::kPlayer, (unsigned int)kGoal.iPlayer);
    FocLuaPlans::SetGlobal(L, "Budget", FocLuaObjects::kBudget, (unsigned int)kGoal.iPlayer);
    return 0;
}

const char* TargetName(const Goal& kGoal)
{
    return kGoal.iTarget >= 0 ? GalacticSim::PlanetName((unsigned int)kGoal.iTarget) : "-";
}

void CloseScript(int iPlayer, int iInstance)
{
    spState->akTallies[iPlayer].uErrors += FocLua::Errors(iInstance);
    FocLua::CloseInstance(iInstance);
}

void Forget(int iPlayer, Live& kLive)
{
    CloseScript(iPlayer, kLive.iInstance);
    memset(&kLive, 0, sizeof(kLive));
}

void ForgetClosed(int iPlayer)
{
    for (Live& kLive : spState->aakLive[iPlayer])
    {
        if (kLive.uGoal && !GalacticAiGoals::Find(kLive.uGoal))
        {
            Forget(iPlayer, kLive);
        }
    }
}

void ServiceStore(int iPlayer)
{
    ForgetClosed(iPlayer);
    FocLuaFreeStore::Service(iPlayer);
}

Live* NewLive(const Goal& kGoal)
{
    ForgetClosed(kGoal.iPlayer);
    Live* pFree = 0;
    unsigned int uLive = 1;
    for (Live& kLive : spState->aakLive[kGoal.iPlayer])
    {
        uLive += kLive.uGoal ? 1 : 0;
        pFree = !pFree && !kLive.uGoal ? &kLive : pFree;
    }
    bool& bFull = spState->abFull[kGoal.iPlayer];
    if (!pFree && !bFull)
    {
        LOG(LogEaw, Warning, "focplans: %s runs %u plans, more are refused", GalacticSim::PlayerName(kGoal.iPlayer),
            FocLuaPlans::kMaxLive);
    }
    bFull = !pFree;
    if (pFree)
    {
        skPeaks.uLive = uLive > skPeaks.uLive ? uLive : skPeaks.uLive;
        pFree->uGoal = kGoal.uSerial;
    }
    return pFree;
}

GalacticAi::Answer Attach(Attachment& kAttachment, const char* pcPlan)
{
    Live& kLive = *kAttachment.pLive;
    const GalacticAi::Answer eAnswer =
        FocLuaPlans::Prepare(pcPlan, FocLua::kKindPlan, kAttachment.pGoal->iPlayer, kLive.uGoal, &kLive.iInstance,
                             &kLive.uStep);
    if (eAnswer != GalacticAi::kAnswerDone)
    {
        return eAnswer;
    }
    if (!ShareOpen())
    {
        return GalacticAi::kAnswerLater;
    }
    const FocLua::Result kResult = FocLua::CallHost(kLive.iInstance, "plan environment", AttachPlan, &kAttachment);
    return Failed(kResult) || !kAttachment.bAny ? GalacticAi::kAnswerFailed : GalacticAi::kAnswerDone;
}

GalacticAi::Answer StartPlan(unsigned int uGoal)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    if (!pGoal || !ShareOpen())
    {
        return pGoal ? GalacticAi::kAnswerLater : GalacticAi::kAnswerFailed;
    }
    FocLuaPlans::Tally& kTally = spState->akTallies[pGoal->iPlayer];
    const GalacticAiData::Plan& kPlan = GalacticAiData::PlanAt(pGoal->uPlan);
    const char* const pcPlayer = GalacticSim::PlayerName(pGoal->iPlayer);
    Live* pLive = LiveOf(uGoal);
    pLive = pLive ? pLive : NewLive(*pGoal);
    if (!pLive)
    {
        ++kTally.uRefused;
        return GalacticAi::kAnswerFailed;
    }
    Attachment kAttachment = { pGoal, pLive };
    const GalacticAi::Answer eAnswer = Attach(kAttachment, kPlan.acName);
    if (eAnswer == GalacticAi::kAnswerFailed)
    {
        LOG(LogEaw, Warning, "focplans: %s cannot start %s at %s", pcPlayer, kPlan.acName, TargetName(*pGoal));
        ++kTally.uRefused;
        Forget(pGoal->iPlayer, *pLive);
    }
    if (eAnswer != GalacticAi::kAnswerDone)
    {
        return eAnswer;
    }
    for (unsigned int f = 0; f < kPlan.kForces.uCount; ++f)
    {
        if (kAttachment.abForces[f])
        {
            char acThread[kNameSize + 16];
            sprintf(acThread, "%s_Thread", GalacticAiData::ForceAt(kPlan.kForces.uFirst + f).acName);
            FocLuaThreads::Create(pLive->iInstance, acThread);
        }
    }
    ++kTally.uStarted;
    LOG(LogEaw, Inform, "focplans: frame %u %s starts %s at %s, goal %u %s desire %.4g cost %.6g",
        GalacticClock::SyncFrame(), pcPlayer, kPlan.acName, TargetName(*pGoal), uGoal,
        GalacticAiData::GoalAt(pGoal->uGoal).acName, pGoal->fDesire, pGoal->kEstimate.fCost);
    return eAnswer;
}

void PumpPlan(unsigned int uGoal)
{
    Live* const pLive = LiveOf(uGoal);
    bool bBudget = false;
    const FocLuaThreads::Pumped ePumped = pLive ? FocLuaThreads::Pump(pLive->iInstance, &bBudget) : FocLuaThreads::kEnded;
    bool bRuns = ePumped == FocLuaThreads::kWaits;
    for (unsigned int i = 0; ePumped == FocLuaThreads::kRan && i < FocLuaThreads::Threads(pLive->iInstance); ++i)
    {
        bRuns = bRuns || FocLuaThreads::Live(pLive->iInstance, i);
    }
    if (!bRuns)
    {
        spState->akTallies[GalacticAiGoals::Find(uGoal)->iPlayer].uStopped += bBudget ? 1 : 0;
        GalacticAiGoals::Exit(uGoal, pLive && pLive->bResult && !bBudget);
    }
}

void ClosePlan(unsigned int uGoal)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    Live* const pLive = LiveOf(uGoal);
    if (!pLive)
    {
        return;
    }
    for (; pLive->uBlocks; --pLive->uBlocks)
    {
        GalacticAiGoals::BlockProposals(pGoal->iPlayer, false);
    }
    FocLuaPlans::Tally& kTally = spState->akTallies[pGoal->iPlayer];
    ++(pGoal->bResult ? kTally.uSucceeded : kTally.uFailed);
    LOG(LogEaw, Inform, "focplans: frame %u %s ends %s at %s, goal %u %s", GalacticClock::SyncFrame(),
        GalacticSim::PlayerName(pGoal->iPlayer), GalacticAiData::PlanAt(pGoal->uPlan).acName, TargetName(*pGoal), uGoal,
        pGoal->bResult ? "succeeds" : pGoal->bExited ? "fails" : "is dropped");
    Forget(pGoal->iPlayer, *pLive);
}

const Live* FindHandler(unsigned int uGoal, unsigned int uForce, unsigned int uEvent, char* pcName)
{
    const Live* const pLive = LiveOf(uGoal);
    const unsigned char ucHandler = pLive && uForce < GalacticAiData::kMaxForces && uEvent < kEvents
                                        ? pLive->aucHandlers[uForce][uEvent]
                                        : (unsigned char)kNoHandler;
    if (ucHandler == kNoHandler)
    {
        return 0;
    }
    const GalacticAiData::Plan& kPlan = GalacticAiData::PlanAt(GalacticAiGoals::Find(uGoal)->uPlan);
    sprintf(pcName, "%s_%s",
            ucHandler == kOwnHandler ? GalacticAiData::ForceAt(kPlan.kForces.uFirst + uForce).acName : "Default",
            GalacticAiBuild::EventName(uEvent));
    return pLive;
}

int PushSignal(FocLua_State* L, void* pUd)
{
    const GalacticAi::Signal& kSignal = *static_cast<const GalacticAi::Signal*>(pUd);
    const Handle kForce = { FocLuaObjects::kTaskForce, kSignal.uForce, kSignal.uGoal };
    FocLuaObjects::Push(L, kForce);
    if (kSignal.uEvent == GalacticAiBuild::kProductionFailed)
    {
        const Handle kType = { FocLuaObjects::kType, kSignal.uType, 0 };
        FocLuaObjects::Push(L, kType);
        return 2;
    }
    if (kSignal.uEvent != GalacticAiBuild::kTargetOwnerChanged)
    {
        return 1;
    }
    const int aiPlayers[] = { kSignal.iFrom, kSignal.iTo };
    for (int iPlayer : aiPlayers)
    {
        if (iPlayer < 0)
        {
            Api().pushnil(L);
            continue;
        }
        const Handle kPlayer = { FocLuaObjects::kPlayer, (unsigned int)iPlayer, 0 };
        FocLuaObjects::Push(L, kPlayer);
    }
    return 3;
}

bool Tell(const GalacticAi::Signal& kSignal)
{
    char acName[kNameSize + 32];
    const Live* const pLive = FindHandler(kSignal.uGoal, kSignal.uForce, kSignal.uEvent, acName);
    if (!pLive)
    {
        return true;
    }
    GalacticAi::Signal kPushed = kSignal;
    const FocLua::Call kCall = { acName, PushSignal, 0, &kPushed, 0 };
    const FocLua::Result kResult = FocLua::CallWith(pLive->iInstance, kCall);
    if (kResult.bWaits)
    {
        return false;
    }
    if (kResult.bExit || kResult.bBudget)
    {
        spState->akTallies[GalacticAiGoals::Find(kSignal.uGoal)->iPlayer].uStopped += kResult.bBudget ? 1 : 0;
        GalacticAiGoals::Exit(kSignal.uGoal, pLive->bResult && !kResult.bBudget);
    }
    return true;
}

struct Question
{
    int iPlayer;
    int iTarget;
    const char* pcParameter;
    double dAnswer;
    bool bAnswer;
};

int PushQuestion(FocLua_State* L, void* pUd)
{
    const Question& kQuestion = *static_cast<const Question*>(pUd);
    FocLuaPlans::SetGlobal(L, "PlayerObject", FocLuaObjects::kPlayer, (unsigned int)kQuestion.iPlayer);
    if (kQuestion.iTarget >= 0)
    {
        FocLuaPlans::SetGlobal(L, "Target", FocLuaObjects::kAiTarget, (unsigned int)kQuestion.iTarget);
    }
    if (!kQuestion.pcParameter[0])
    {
        return 0;
    }
    Api().pushstring(L, kQuestion.pcParameter);
    return 1;
}

void ReadAnswer(FocLua_State* L, void* pUd, int)
{
    Question& kQuestion = *static_cast<Question*>(pUd);
    kQuestion.bAnswer = Api().type(L, -1) == FOCLUA_TNUMBER;
    kQuestion.dAnswer = kQuestion.bAnswer ? JsMath::Fround(Api().tonumber(L, -1)) : 0.0;
    kQuestion.bAnswer = kQuestion.bAnswer && JsMath::Finite(kQuestion.dAnswer);
}

Evaluator* EvaluatorOf(const char* pcModule, int iPlayer)
{
    for (unsigned int i = 0; i < spState->uEvaluators; ++i)
    {
        Evaluator& kEvaluator = spState->akEvaluators[i];
        if (kEvaluator.iPlayer == iPlayer && _stricmp(kEvaluator.acName, pcModule) == 0)
        {
            return &kEvaluator;
        }
    }
    if (spState->uEvaluators == kMaxEvaluators || strlen(pcModule) >= kNameSize)
    {
        return 0;
    }
    Evaluator& kEvaluator = spState->akEvaluators[spState->uEvaluators++];
    strcpy(kEvaluator.acName, pcModule);
    kEvaluator.iPlayer = iPlayer;
    skPeaks.uEvaluators = spState->uEvaluators;
    return &kEvaluator;
}

bool CleanUp(Evaluator& kEvaluator, bool bNested, bool* pbOff)
{
    kEvaluator.bCleanUp = false;
    const FocLua::Result kResult = FocLua::CallGlobal(kEvaluator.iInstance, "Evaluator_Clean_Up");
    *pbOff = kResult.bBudget && !bNested;
    return kResult.bMissing || !Failed(kResult);
}

GalacticAi::Answer Ask(Evaluator& kEvaluator, Question& kQuestion, bool* pbOff)
{
    const bool bNested = FocLua::Running();
    const GalacticAi::Answer eReady =
        FocLuaPlans::Prepare(kEvaluator.acName, FocLua::kKindEvaluator, kEvaluator.iPlayer, 0, &kEvaluator.iInstance,
                             &kEvaluator.uStep, pbOff);
    if (eReady != GalacticAi::kAnswerDone)
    {
        return eReady;
    }
    if (kEvaluator.bCleanUp && (bNested || ShareOpen()) && !CleanUp(kEvaluator, bNested, pbOff))
    {
        return GalacticAi::kAnswerFailed;
    }
    if (!bNested && !ShareOpen())
    {
        return GalacticAi::kAnswerLater;
    }
    FocLua::Call kCall = {};
    kCall.pcFunction = "Evaluate";
    kCall.pfnPush = PushQuestion;
    kCall.pfnRead = ReadAnswer;
    kCall.pUd = &kQuestion;
    kCall.iResults = 1;
    const FocLua::Result kResult = FocLua::CallWith(kEvaluator.iInstance, kCall);
    *pbOff = kResult.bBudget && !bNested;
    if (Failed(kResult) || !kQuestion.bAnswer)
    {
        return GalacticAi::kAnswerFailed;
    }
    kEvaluator.bCleanUp = true;
    const bool bClean = (!bNested && !ShareOpen()) || CleanUp(kEvaluator, bNested, pbOff);
    return bClean ? GalacticAi::kAnswerDone : GalacticAi::kAnswerFailed;
}

GalacticAi::Answer Evaluate(const char* pcModule, int iPlayer, int iTarget, const char* pcParameter, double* pdOut)
{
    Evaluator* const pEvaluator = EvaluatorOf(pcModule, iPlayer);
    if (!pEvaluator || pEvaluator->bOff || pEvaluator->bRunning)
    {
        return GalacticAi::kAnswerFailed;
    }
    Question kQuestion = { iPlayer, iTarget, pcParameter, 0.0, false };
    bool bOff = false;
    pEvaluator->bRunning = true;
    const GalacticAi::Answer eAnswer = Ask(*pEvaluator, kQuestion, &bOff);
    pEvaluator->bRunning = false;
    *pdOut = kQuestion.dAnswer;
    if (eAnswer == GalacticAi::kAnswerFailed)
    {
        CloseScript(iPlayer, pEvaluator->iInstance);
        pEvaluator->iInstance = 0;
        pEvaluator->uStep = 0;
        pEvaluator->bCleanUp = false;
        pEvaluator->bOff = bOff;
        if (pEvaluator->bOff)
        {
            LOG(LogEaw, Warning, "focplans: the evaluator %s of %s used up a budget or did not compile and stays off",
                pcModule, GalacticSim::PlayerName(iPlayer));
        }
    }
    return eAnswer;
}

const GalacticAi::Hooks skHooks = { StartPlan, PumpPlan, ClosePlan, FocLuaFreeStore::Added, ServiceStore,
                                     Evaluate,  ShareOpen, Tell };
}

GalacticAi::Answer FocLuaPlans::Prepare(const char* pcName, FocLua::Kind eKind, int iPlayer, unsigned int uGoal,
                                        int* piInstance, unsigned int* puStep, bool* pbOff)
{
    const bool bNested = FocLua::Running();
    bool bNoOff = false;
    bool& bOff = pbOff ? *pbOff : bNoOff;
    if (*puStep == 0)
    {
        if (!bNested && !ShareOpen())
        {
            return GalacticAi::kAnswerLater;
        }
        char acKey[256];
        size_t uSize = 0;
        void* const pText = FocLua::ScriptKey(eKind, pcName, acKey, sizeof(acKey)) ? FocVfs::Read(acKey, &uSize) : 0;
        *piInstance = pText ? FocLua::NewInstance(pcName, eKind) : 0;
        const Caller kCaller = { iPlayer, uGoal, false };
        CallerOf(*piInstance) = kCaller;
        bool bRuns = *piInstance && Api().cpcall(FocLua::State(*piInstance), BindEnvironment, 0) == 0;
        if (bRuns)
        {
            const FocLua::Result kResult = FocLua::RunChunk(*piInstance, pcName, pText, uSize);
            bRuns = !Failed(kResult);
            bOff = (kResult.bBudget && !bNested) || (kResult.iStatus == FOCLUA_ERRSYNTAX && !kResult.bCompiled);
        }
        FocVfs::Free(pText);
        if (!bRuns)
        {
            return GalacticAi::kAnswerFailed;
        }
        *puStep = 1;
    }
    if (*puStep == 1)
    {
        if (!bNested && !ShareOpen())
        {
            return GalacticAi::kAnswerLater;
        }
        const FocLua::Result kResult = FocLua::CallGlobal(*piInstance, "Base_Definitions");
        bOff = kResult.bBudget && !bNested;
        if (!kResult.bMissing && Failed(kResult))
        {
            return GalacticAi::kAnswerFailed;
        }
        *puStep = 2;
    }
    return GalacticAi::kAnswerDone;
}

void FocLuaPlans::Release(unsigned int uSlot)
{
    for (unsigned int i = 0; spState && i < kMaxMarkups; ++i)
    {
        if (spState->akMarkups[i].uSerial && spState->akMarkups[i].uSlot == uSlot)
        {
            DropMarkup(spState->akMarkups[i]);
        }
    }
}

FocLuaPlans::Caller& FocLuaPlans::CallerOf(int iInstance)
{
    const unsigned int uSlot = FocLua::SlotOf(iInstance);
    return spState && uSlot < FocLua::kMaxInstances ? spState->akCallers[uSlot] : skLostCaller;
}

const FocLuaPlans::Caller& FocLuaPlans::Calling()
{
    const unsigned int uSlot = FocLua::CurrentSlot();
    return spState && uSlot < FocLua::kMaxInstances ? spState->akCallers[uSlot] : skNoCaller;
}

void FocLuaPlans::SetGlobal(FocLua_State* L, const char* pcName, unsigned int uKind, unsigned int uIndex,
                            unsigned int uSerial)
{
    const Handle kHandle = { uKind, uIndex, uSerial };
    Api().pushstring(L, pcName);
    FocLuaObjects::Push(L, kHandle);
    Api().rawset(L, FOCLUA_GLOBALSINDEX);
}

bool FocLuaPlans::PlanetOf(const Handle& kHandle, int* piPlanet)
{
    const bool bObject = kHandle.uKind == FocLuaObjects::kObject;
    if ((!bObject && kHandle.uKind != FocLuaObjects::kPlanet && kHandle.uKind != FocLuaObjects::kAiTarget) ||
        !FocLuaObjects::Alive(kHandle))
    {
        return false;
    }
    const unsigned int uPlanet = bObject ? GalacticSim::ObjectAt(kHandle.uIndex).uPlanet : kHandle.uIndex;
    *piPlanet = uPlanet < GalacticSim::Planets() ? (int)uPlanet : -1;
    return true;
}

bool FocLuaPlans::Open(const FocCampaign::Start* pStart)
{
    if (!FocLua::IsOpen() || spState || !GalacticAi::Load(pStart))
    {
        return false;
    }
    spState = static_cast<State*>(EawAlloc(sizeof(State)));
    if (!spState || !FocLuaFreeStore::Open())
    {
        EawFree(spState);
        spState = 0;
        LOG(LogEaw, Error, "focplans: out of memory, the AI stays off");
        return false;
    }
    memset(spState, 0, sizeof(State));
    memset(&skPeaks, 0, sizeof(skPeaks));
    memset(sauHeldCalls, 0, sizeof(sauHeldCalls));
    AddGroup(FocLuaObjects::kAiTarget, skaTargetMembers, TargetAlive);
    AddGroup(FocLuaObjects::kTaskForce, skaForceMembers, ForceAlive);
    AddGroup(FocLuaObjects::kProduceBlock, skaProduceMembers, ForceAlive);
    AddGroup(FocLuaObjects::kMoveBlock, skaMoveMembers, Always);
    AddGroup(FocLuaObjects::kLandUnitsBlockStatus, skaLandUnitsMembers, Always);
    AddGroup(FocLuaObjects::kInvasionBlockStatus, skaInvasionMembers, Always);
    AddGroup(FocLuaObjects::kStarbaseBlock, skaStarbaseMembers, Always);
    AddGroup(FocLuaObjects::kBonusBlock, skaBonusMembers, BonusAlive);
    AddGroup(FocLuaObjects::kMarkup, skaMarkupMembers, MarkupAlive);
    AddGroup(FocLuaObjects::kBudget, skaBudgetMembers, Always);
    AddGroup(FocLuaObjects::kPlayer, skaPlayerMembers, 0);
    LoadPlans();
    GalacticAi::SetHooks(&skHooks);
    return true;
}

void FocLuaPlans::Close()
{
    GalacticAi::SetHooks(0);
    if (!spState)
    {
        return;
    }
    FocLuaFreeStore::Close();
    for (unsigned int i = 0; i < spState->uEvaluators; ++i)
    {
        CloseScript(spState->akEvaluators[i].iPlayer, spState->akEvaluators[i].iInstance);
    }
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        for (Live& kLive : spState->aakLive[p])
        {
            CloseScript((int)p, kLive.iInstance);
        }
        const Tally& kTally = spState->akTallies[p];
        if (GalacticAiData::TypeOf((int)p) != GalacticAiData::kNone)
        {
            LOG(LogEaw, Inform, "focplans: %s started %u plans, %u succeeded, %u failed, %u refused, %u over budget, "
                "%u script errors",
                GalacticSim::PlayerName((int)p), kTally.uStarted, kTally.uSucceeded, kTally.uFailed, kTally.uRefused,
                kTally.uStopped, kTally.uErrors);
        }
    }
    LOG(LogEaw, Inform, "focplans peaks: plans per player %u, evaluators %u, bonuses %u, markups %u", skPeaks.uLive,
        skPeaks.uEvaluators, skPeaks.uBonuses, skPeaks.uMarkups);
    EawFree(spState);
    spState = 0;
}

const FocLuaPlans::Tally& FocLuaPlans::TallyOf(int iPlayer)
{
    return spState && iPlayer >= 0 && iPlayer < (int)kPlayers ? spState->akTallies[iPlayer] : skNoTally;
}

const FocLuaPlans::Peaks& FocLuaPlans::GetPeaks()
{
    return skPeaks;
}
