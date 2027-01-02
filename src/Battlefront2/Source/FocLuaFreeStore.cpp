#include <string.h>

#include "FocLua.h"
#include "FocLuaApi.h"
#include "FocLuaFreeStore.h"
#include "FocLuaObjects.h"
#include "FocLuaPlans.h"
#include "FocLuaThreads.h"

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiMoves.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using FocLuaObjects::Handle;

const unsigned int kPlayers = FocCampaign::kMaxPlayers;
const unsigned int kObjects = GalacticSim::kMaxObjects;

struct Store
{
    int iInstance;
    unsigned int uStep;
    bool bRuns;
    bool bOff;
    unsigned int uHead;
    unsigned int uTail;
    unsigned int uStarting;
    unsigned int uNext;
    unsigned int auAdded[kObjects];
    bool abAdded[kObjects];
    unsigned int auSerial[kObjects];
    FocLuaFreeStore::Tally kTally;
};

Store* spStores;
const FocLuaFreeStore::Tally skNoTally = {};

const FocLuaApi& Api()
{
    return FocLua::Api();
}

int Answer(FocLua_State* L, bool bValue)
{
    Api().pushboolean(L, bValue ? 1 : 0);
    return 1;
}

bool ReadObject(FocLua_State* L, int iIndex, unsigned int* puObject)
{
    Handle kHandle;
    const bool bObject = FocLuaObjects::Read(L, iIndex, &kHandle) && kHandle.uKind == FocLuaObjects::kObject;
    *puObject = bObject && FocLuaObjects::Alive(kHandle) ? kHandle.uIndex : kObjects;
    return bObject;
}

Store* Self(FocLua_State* L)
{
    Handle kHandle;
    const bool bOwn = spStores && FocLuaObjects::Self(L, FocLuaObjects::kFreeStore, &kHandle) &&
                      (int)kHandle.uIndex == FocLuaPlans::Calling().iPlayer;
    return bOwn ? &spStores[kHandle.uIndex] : 0;
}

int MoveObject(FocLua_State* L)
{
    Store* const pStore = Self(L);
    unsigned int uObject = kObjects;
    Handle kTarget;
    if (!pStore || Api().gettop(L) != 2 || !ReadObject(L, 1, &uObject) || !FocLuaObjects::Read(L, 2, &kTarget))
    {
        return FocLua::Reject("Move_Object expects an object and a planet");
    }
    Api().charge(L, 2 * (GalacticSim::Objects() + GalacticFleets::Alive()) + GalacticAiMoves::Blocks() +
                        GalacticSim::Planets());
    int iPlanet = -1;
    const bool bMoved = FocLuaPlans::PlanetOf(kTarget, &iPlanet) && iPlanet >= 0 &&
                        GalacticAiBuild::Redeploy(FocLuaPlans::Calling().iPlayer, uObject, (unsigned int)iPlanet);
    ++(bMoved ? pStore->kTally.uMoved : pStore->kTally.uRefused);
    return Answer(L, bMoved);
}

int ObjectCount(FocLua_State* L)
{
    const Store* const pStore = Self(L);
    const int iArgs = Api().gettop(L);
    if (!pStore || iArgs > 1 || (iArgs == 1 && Api().type(L, 1) != FOCLUA_TBOOLEAN))
    {
        return FocLua::Reject("Get_Object_Count expects at most one boolean");
    }
    const bool bShips = iArgs == 1 && Api().toboolean(L, 1) != 0;
    const int iPlayer = FocLuaPlans::Calling().iPlayer;
    unsigned int uCount = 0;
    Api().charge(L, GalacticSim::Objects());
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (GalacticAiSelect::Pooled(iPlayer, i))
        {
            Api().charge(L, FocLua::kChargePerTagRead);
            uCount += iArgs == 0 || GalacticFleets::Transport(i) != bShips ? 1 : 0;
        }
    }
    Api().pushnumber(L, uCount);
    return 1;
}

int UnitSafe(FocLua_State* L)
{
    unsigned int uObject = kObjects;
    if (!Self(L) || !ReadObject(L, 1, &uObject))
    {
        return FocLua::Reject("Is_Unit_Safe expects an object");
    }
    Api().charge(L, 2 * GalacticSim::Objects() + GalacticAiMoves::Blocks());
    return Answer(L, uObject < kObjects && GalacticAiBuild::Safe(uObject));
}

int UnitInTransit(FocLua_State* L)
{
    unsigned int uObject = kObjects;
    if (!Self(L) || !ReadObject(L, 1, &uObject))
    {
        return FocLua::Reject("Is_Unit_In_Transit expects an object");
    }
    Api().charge(L, GalacticAiMoves::Blocks());
    return Answer(L, uObject < kObjects && GalacticAiBuild::InTransit(uObject));
}

int IsTransport(FocLua_State* L)
{
    Handle kHandle;
    Api().charge(L, FocLua::kChargePerTagRead);
    return Answer(L, FocLuaObjects::Self(L, FocLuaObjects::kObject, &kHandle) &&
                         GalacticFleets::Transport(kHandle.uIndex));
}

int CanLand(FocLua_State* L)
{
    Handle kSelf;
    Handle kPlanet;
    if (Api().gettop(L) != 1 || !FocLuaObjects::Read(L, 1, &kPlanet) ||
        !FocLuaObjects::Self(L, FocLuaObjects::kObject, &kSelf))
    {
        return FocLua::Reject("Can_Land_On_Planet expects one game object");
    }
    Api().charge(L, GalacticSim::Objects() + 4 * FocLua::kChargePerTagRead);
    return Answer(L, kPlanet.uKind == FocLuaObjects::kPlanet && FocLuaObjects::Alive(kPlanet) &&
                         GalacticFleets::Transport(kSelf.uIndex) && GalacticFleets::SurfaceOpen(kPlanet.uIndex) &&
                         !GalacticProduction::PlanetRestricts(
                             kPlanet.uIndex, GalacticSim::HeldType(GalacticSim::ObjectAt(kSelf.uIndex))) &&
                         GalacticFleets::Landed(kPlanet.uIndex) < GalacticFleets::GroundCapacity());
}

int PlanetUsable(FocLua_State* L)
{
    Handle kHandle;
    Api().charge(L, GalacticSim::Players());
    return Answer(L, FocLuaObjects::Self(L, FocLuaObjects::kPlanet, &kHandle) &&
                         GalacticAiReach::Usable(FocLuaPlans::Calling().iPlayer, kHandle.uIndex));
}

int TypeIsHero(FocLua_State* L)
{
    Handle kHandle;
    Api().charge(L, 2 * FocLua::kChargePerTagRead);
    return Answer(L, FocLuaObjects::Self(L, FocLuaObjects::kType, &kHandle) &&
                         (FocDatabase::GetBool(kHandle.uIndex, "Is_Named_Hero", false) ||
                          FocDatabase::GetBool(kHandle.uIndex, "Is_Generic_Hero", false)));
}

int FindFirstObject(FocLua_State* L)
{
    if (Api().gettop(L) != 1 || Api().type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("Find_First_Object expects a type name");
    }
    Api().charge(L, Api().strlen(L, 1) + 1 + GalacticSim::Objects());
    const FocDatabase::Object uType = FocDatabase::Find(FocDatabase::GameObjects, Api().tostring(L, 1));
    for (unsigned int i = GalacticSim::Objects(); uType != FocDatabase::kNone && i > 0; --i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i - 1);
        if (kObject.bAlive && GalacticSim::HeldType(kObject) == uType)
        {
            FocLuaObjects::PushObject(L, i - 1);
            return 1;
        }
    }
    return 0;
}

const FocLuaRegistry::Member skaStoreMembers[] = {
    { "Move_Object", MoveObject },
    { "Get_Object_Count", ObjectCount },
    { "Is_Unit_Safe", UnitSafe },
    { "Is_Unit_In_Transit", UnitInTransit },
};

const FocLuaRegistry::Member skaObjectMembers[] = {
    { "Is_Transport", IsTransport },
    { "Can_Land_On_Planet", CanLand },
};

const FocLuaRegistry::Member skaPlanetMembers[] = {
    { "Get_Is_Planet_AI_Usable", PlanetUsable },
};

const FocLuaRegistry::Member skaTypeMembers[] = {
    { "Is_Hero", TypeIsHero },
};

bool PlayerAlive(const Handle& kHandle)
{
    return kHandle.uIndex < GalacticSim::Players();
}

int BindStore(FocLua_State* L)
{
    const unsigned int uPlayer = (unsigned int)FocLuaPlans::Calling().iPlayer;
    Api().settop(L, 0);
    FocLuaPlans::SetGlobal(L, "FreeStore", FocLuaObjects::kFreeStore, uPlayer);
    FocLuaPlans::SetGlobal(L, "PlayerObject", FocLuaObjects::kPlayer, uPlayer);
    Api().pushstring(L, "LastService");
    Api().pushnumber(L, 0.0);
    Api().rawset(L, FOCLUA_GLOBALSINDEX);
    Api().pushstring(L, "LastUnitService");
    Api().pushnumber(L, 0.0);
    Api().rawset(L, FOCLUA_GLOBALSINDEX);
    return 0;
}

int UnitsDue(FocLua_State* L)
{
    Api().settop(L, 0);
    Api().pushstring(L, "UnitServiceRate");
    Api().rawget(L, FOCLUA_GLOBALSINDEX);
    Api().pushstring(L, "LastUnitService");
    Api().rawget(L, FOCLUA_GLOBALSINDEX);
    const double dNow = FocLuaThreads::Seconds();
    const bool bDue = Api().type(L, 1) == FOCLUA_TNUMBER &&
                      (Api().type(L, 2) != FOCLUA_TNUMBER || Api().tonumber(L, 1) < dNow - Api().tonumber(L, 2));
    if (bDue)
    {
        Api().pushstring(L, "LastUnitService");
        Api().pushnumber(L, dNow);
        Api().rawset(L, FOCLUA_GLOBALSINDEX);
        *static_cast<bool*>(FocLua::HostData()) = true;
    }
    return 0;
}

int PushUnit(FocLua_State* L, void* pUd)
{
    FocLuaObjects::PushObject(L, *static_cast<const unsigned int*>(pUd));
    return 1;
}

bool ShareOpen()
{
    return !FocLua::Running() && FocLua::FrameOpen(FocLua::kShareAi);
}

void TurnOff(Store& kStore, int iPlayer, const char* pcWhy)
{
    LOG(LogEaw, Warning, "focfreestore: the free store script of %s %s and stays off", GalacticSim::PlayerName(iPlayer),
        pcWhy);
    kStore.kTally.uErrors = FocLua::Errors(kStore.iInstance);
    FocLua::CloseInstance(kStore.iInstance);
    kStore.iInstance = 0;
    kStore.bOff = true;
}

void CallUnit(Store& kStore, int iPlayer, const char* pcFunction, unsigned int uObject)
{
    FocLua::Call kCall = {};
    kCall.pcFunction = pcFunction;
    kCall.pfnPush = PushUnit;
    kCall.pUd = &uObject;
    const FocLua::Result kResult = FocLua::CallWith(kStore.iInstance, kCall);
    if (kResult.bBudget || kResult.bExit)
    {
        TurnOff(kStore, iPlayer, kResult.bBudget ? "used up a budget" : "ended");
    }
}

bool Ready(Store& kStore, int iPlayer)
{
    if (kStore.bOff || kStore.bRuns)
    {
        return kStore.bRuns && !kStore.bOff;
    }
    const char* const pcScript = GalacticAiData::PlayerTypeAt(GalacticAiData::TypeOf(iPlayer)).acFreeStore;
    if (!pcScript[0])
    {
        kStore.bOff = true;
        return false;
    }
    const GalacticAi::Answer eAnswer =
        FocLuaPlans::Prepare(pcScript, FocLua::kKindFreeStore, iPlayer, 0, &kStore.iInstance, &kStore.uStep);
    if (eAnswer == GalacticAi::kAnswerLater || (eAnswer == GalacticAi::kAnswerDone && !ShareOpen()))
    {
        return false;
    }
    if (eAnswer == GalacticAi::kAnswerFailed ||
        FocLua::CallHost(kStore.iInstance, "free store environment", BindStore, 0).iStatus != 0)
    {
        TurnOff(kStore, iPlayer, "failed to load");
        return false;
    }
    FocLuaThreads::Create(kStore.iInstance, "main");
    kStore.uStarting = kStore.uTail;
    kStore.bRuns = true;
    return true;
}

void ServiceAdded(Store& kStore, int iPlayer)
{
    while (!kStore.bOff && kStore.uHead != kStore.uTail && ShareOpen())
    {
        const unsigned int uObject = kStore.auAdded[kStore.uHead % kObjects];
        FocLuaPlans::CallerOf(kStore.iInstance).bStarting = kStore.uHead < kStore.uStarting;
        ++kStore.uHead;
        kStore.abAdded[uObject] = false;
        if (kStore.auSerial[uObject] == GalacticSim::ObjectAt(uObject).uSerial &&
            GalacticAiSelect::Pooled(iPlayer, uObject))
        {
            ++kStore.kTally.uAdded;
            CallUnit(kStore, iPlayer, "On_Unit_Added", uObject);
        }
    }
    FocLuaPlans::CallerOf(kStore.iInstance).bStarting = false;
}

void ServiceUnits(Store& kStore, int iPlayer)
{
    bool bDue = false;
    if (!kStore.bOff && kStore.uNext == kObjects && ShareOpen())
    {
        FocLua::CallHost(kStore.iInstance, "free store unit rate", UnitsDue, &bDue);
        kStore.uNext = bDue ? 0 : kObjects;
    }
    for (; !kStore.bOff && kStore.uNext < GalacticSim::Objects() && ShareOpen(); ++kStore.uNext)
    {
        if (GalacticAiSelect::Pooled(iPlayer, kStore.uNext) &&
            GalacticAiSelect::HoldOf(kStore.uNext).uReserved == GalacticAiSelect::kNoGoal)
        {
            CallUnit(kStore, iPlayer, "On_Unit_Service", kStore.uNext);
        }
    }
    kStore.uNext = kStore.uNext >= GalacticSim::Objects() ? kObjects : kStore.uNext;
}

template <unsigned int N>
void AddGroup(unsigned int uKind, const FocLuaRegistry::Member (&kaMembers)[N], bool (*pfnAlive)(const Handle&) = 0)
{
    const unsigned int uScripts = FocLuaObjects::ScriptBit(FocLua::kKindPlan) |
                                  FocLuaObjects::ScriptBit(FocLua::kKindEvaluator) |
                                  FocLuaObjects::ScriptBit(FocLua::kKindFreeStore);
    FocLuaObjects::AddMembers(uKind, uScripts, kaMembers, N, pfnAlive);
}
}

bool FocLuaFreeStore::Open()
{
    spStores = static_cast<Store*>(EawAlloc(sizeof(Store) * kPlayers));
    if (!spStores)
    {
        return false;
    }
    memset(spStores, 0, sizeof(Store) * kPlayers);
    for (unsigned int p = 0; p < kPlayers; ++p)
    {
        spStores[p].uNext = kObjects;
    }
    AddGroup(FocLuaObjects::kFreeStore, skaStoreMembers, PlayerAlive);
    AddGroup(FocLuaObjects::kObject, skaObjectMembers);
    AddGroup(FocLuaObjects::kPlanet, skaPlanetMembers);
    AddGroup(FocLuaObjects::kType, skaTypeMembers);
    return true;
}

void FocLuaFreeStore::Close()
{
    for (unsigned int p = 0; spStores && p < kPlayers; ++p)
    {
        FocLua::CloseInstance(spStores[p].iInstance);
        if (spStores[p].uTail)
        {
            const Tally& kTally = spStores[p].kTally;
            LOG(LogEaw, Inform, "focfreestore: %s had %u units added, %u moves, %u refused, %u script errors",
                GalacticSim::PlayerName((int)p), kTally.uAdded, kTally.uMoved, kTally.uRefused, kTally.uErrors);
        }
    }
    EawFree(spStores);
    spStores = 0;
}

void FocLuaFreeStore::Added(int iPlayer, unsigned int uObject)
{
    Store& kStore = spStores[iPlayer];
    kStore.auSerial[uObject] = GalacticSim::ObjectAt(uObject).uSerial;
    if (!kStore.bOff && !kStore.abAdded[uObject])
    {
        kStore.abAdded[uObject] = true;
        kStore.auAdded[kStore.uTail++ % kObjects] = uObject;
    }
}

void FocLuaFreeStore::Service(int iPlayer)
{
    Store& kStore = spStores[iPlayer];
    if (!Ready(kStore, iPlayer))
    {
        return;
    }
    ServiceAdded(kStore, iPlayer);
    bool bBudget = false;
    const FocLuaThreads::Pumped ePumped =
        kStore.bOff ? FocLuaThreads::kNotDue : FocLuaThreads::Service(kStore.iInstance, &bBudget);
    if (bBudget || ePumped == FocLuaThreads::kEnded)
    {
        TurnOff(kStore, iPlayer, bBudget ? "used up a budget" : "ended");
    }
    ServiceUnits(kStore, iPlayer);
    kStore.kTally.uErrors = kStore.bOff ? kStore.kTally.uErrors : FocLua::Errors(kStore.iInstance);
}

const FocLuaFreeStore::Tally& FocLuaFreeStore::TallyOf(int iPlayer)
{
    return spStores && iPlayer >= 0 && iPlayer < (int)kPlayers ? spStores[iPlayer].kTally : skNoTally;
}

void FocLuaFreeStore::Bind(FocLua_State* L)
{
    FocLuaRegistry::SetObject(L, "Find_First_Object", FindFirstObject, 0, 0);
}
