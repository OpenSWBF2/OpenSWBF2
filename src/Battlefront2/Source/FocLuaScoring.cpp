#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FocLuaScoring.h"

#include "FocLua.h"
#include "FocLuaApi.h"
#include "FocLuaObjects.h"
#include "FocLuaThreads.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char kFolder[] = "Data\\Scripts\\Miscellaneous\\";
const unsigned int kMaxModule = 64;
const unsigned int kMaxLogKills = 64;
const unsigned int kMaxKillRows = 4096;

enum Function
{
    kFnBaseDefinitions,
    kFnModeStart,
    kFnReset,
    kFnDestroyed,
    kFnStarbase,
    kFnFaction,
    kFnBegin,
    kFnCanceled,
    kFnEnd,
    kFnService,
    kFnStat,
    kFunctions,
    kReadLosses,
    kLogLosses
};

const char* const kapcFunctions[kFunctions] = {
    "Base_Definitions",
    "Game_Mode_Starting_Event",
    "Reset_Tactical_Stats",
    "Galactic_Unit_Destroyed_Event",
    "Galactic_Starbase_Level_Change",
    "Galactic_Planet_Faction_Change",
    "Galactic_Production_Begin_Event",
    "Galactic_Production_Canceled_Event",
    "Galactic_Production_End_Event",
    "GameService",
    "Get_Game_Stat_For_Control_ID",
};

struct Record
{
    unsigned int uCall;
    unsigned int uPlanet;
    FocDatabase::Object uType;
    FocDatabase::Object uOther;
    int iFirst;
    int iSecond;
    unsigned int uBattle;
    FocLuaObjects::Facts kFacts;
};

const unsigned int kQueueRoom = FocLuaScoring::kMaxWaiting + GalacticConflicts::kMaxConflicts;

int siInstance;
Record sakWaiting[kQueueRoom];
unsigned int suFirst;
unsigned int suWaiting;
unsigned int suDropped;
bool sbDraining;
unsigned int suErrors;
char sacScript[sizeof(kFolder) + kMaxModule + 4];
unsigned int suPumps;
unsigned int suBattles;
bool sbBattlePending;
int saiFinalBlow[FocCampaign::kMaxPlanets];

const FocLuaApi& Api()
{
    return FocLua::Api();
}

bool ValidPlayer(int iPlayer)
{
    return GalacticSim::ValidPlayer(iPlayer);
}

bool AuthoredFixed(FocDatabase::Object uObject, const char* pcTag, double* pdValue)
{
    const char* const pcValue = FocDatabase::Get(uObject, pcTag);
    if (!pcValue)
    {
        return false;
    }
    char acText[128];
    FocNumbers::Trim(pcValue, acText, sizeof(acText));
    const char* p = acText;
    if (*p == '+' || *p == '-')
    {
        ++p;
    }
    bool bDigit = false;
    bool bDot = false;
    for (; *p && *p != 'e' && *p != 'E'; ++p)
    {
        if (*p == '.' && !bDot)
        {
            bDot = true;
        }
        else if (*p >= '0' && *p <= '9')
        {
            bDigit = true;
        }
        else
        {
            return false;
        }
    }
    if (!bDigit)
    {
        return false;
    }
    if (*p)
    {
        ++p;
        if (*p == '+' || *p == '-')
        {
            ++p;
        }
        if (!*p)
        {
            return false;
        }
        for (; *p; ++p)
        {
            if (*p < '0' || *p > '9')
            {
                return false;
            }
        }
    }
    const double dScaled = strtod(acText, 0) * 16777216.0;
    double dRaw = floor(dScaled + 0.5);
    if (dRaw - dScaled == 0.5 && fmod(dRaw, 2.0) != 0.0)
    {
        dRaw -= 1.0;
    }
    if (!(fabs(dRaw) < 9223372036854775808.0))
    {
        return false;
    }
    *pdValue = dRaw / 16777216.0;
    return true;
}

double Authored(FocDatabase::Object uObject, const char* pcTag)
{
    double dValue = 0.0;
    return AuthoredFixed(uObject, pcTag, &dValue) ? dValue : 0.0;
}

double CombatRating(FocDatabase::Object uType)
{
    FocLua::Charge(4 * FocLua::kChargePerTagRead);
    double dPower = Authored(uType, "AI_Combat_Power");
    FocDatabase::Object uFirst = FocDatabase::kNone;
    unsigned int uMembers = 0;
    GalacticTypes::ForEachListItem(uType, "Squadron_Units", [&](const char* pcName) {
        FocLua::Charge(FocLua::kChargePerItemLookedAt);
        if (uMembers++ == 0)
        {
            uFirst = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        }
        return true;
    });
    if (uMembers && uFirst != FocDatabase::kNone && FocDatabase::GetBool(uFirst, "Create_Team", false))
    {
        double dMaximum = 10.0;
        double dSize = 0.0;
        if (AuthoredFixed(uType, "Max_Squad_Size", &dSize) && dSize == floor(dSize))
        {
            dMaximum = dSize;
        }
        double dScale = dMaximum / (double)uMembers;
        dScale = dScale < 0.0 ? 0.0 : dScale > 1.0 ? 1.0 : dScale;
        dPower = dPower * dScale;
    }
    return dPower;
}

bool SelfType(FocLua_State* L, FocDatabase::Object* puType)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kType, &kHandle))
    {
        return false;
    }
    *puType = kHandle.uIndex;
    return true;
}

int TypeTag(FocLua_State* L, const char* pcTag)
{
    FocDatabase::Object uType;
    if (!SelfType(L, &uType))
    {
        return 0;
    }
    Api().charge(L, FocLua::kChargePerTagRead);
    Api().pushnumber(L, (FocLua_Number)Authored(uType, pcTag));
    return 1;
}

int TypeCombat(FocLua_State* L)
{
    FocDatabase::Object uType;
    if (!SelfType(L, &uType))
    {
        return 0;
    }
    Api().pushnumber(L, (FocLua_Number)CombatRating(uType));
    return 1;
}

int TypeScore(FocLua_State* L)
{
    return TypeTag(L, "Score_Cost_Credits");
}

int TypeBuild(FocLua_State* L)
{
    return TypeTag(L, "Build_Cost_Credits");
}

int TypeTactical(FocLua_State* L)
{
    return TypeTag(L, "Tactical_Build_Cost_Multiplayer");
}

int ObjectScoringType(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kObject, &kHandle))
    {
        return 0;
    }
    const FocLuaObjects::Facts* const pFacts = FocLuaObjects::FactsOf(kHandle);
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(kHandle.uIndex);
    const FocDatabase::Object uCarries = pFacts ? pFacts->uCarries : kObject.uCarries;
    FocLuaObjects::PushType(L, uCarries != FocDatabase::kNone ? uCarries : pFacts ? pFacts->uType : kObject.uType);
    return 1;
}

int PlanetFinalBlow(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlanet, &kHandle) || kHandle.uIndex >= FocCampaign::kMaxPlanets)
    {
        return 0;
    }
    FocLuaObjects::PushOwner(L, saiFinalBlow[kHandle.uIndex]);
    return 1;
}

const FocLuaRegistry::Member skaTypeMembers[] = {
    { "Get_Combat_Rating", TypeCombat },
    { "Get_Score_Cost_Credits", TypeScore },
    { "Get_Build_Cost", TypeBuild },
    { "Get_Tactical_Build_Cost", TypeTactical },
};

const FocLuaRegistry::Member skaObjectMembers[] = {
    { "Get_Game_Scoring_Type", ObjectScoringType },
};

const FocLuaRegistry::Member skaPlanetMembers[] = {
    { "Get_Final_Blow_Player", PlanetFinalBlow },
};

struct Args
{
    unsigned int uPlanet;
    unsigned int uObject;
    FocDatabase::Object uType;
    FocDatabase::Object uOther;
    int iFirst;
    int iSecond;
    const char* pcText;
    const char* pcOther;
    unsigned int uSerial;
};

void PushSubject(FocLua_State* L, const Args& kArgs)
{
    const FocLuaObjects::Handle kHandle = { FocLuaObjects::kObject, kArgs.uObject, kArgs.uSerial };
    FocLuaObjects::Push(L, kHandle);
}

int PushNone(FocLua_State*, void*)
{
    return 0;
}

int PushModeStart(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    Api().pushstring(L, kArgs.pcText);
    FocLuaObjects::PushUpper(L, kArgs.pcOther);
    return 2;
}

int PushDestroyed(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    PushSubject(L, kArgs);
    FocLuaObjects::PushOwner(L, kArgs.iFirst);
    return 2;
}

int PushStarbase(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    FocLuaObjects::PushPlanet(L, kArgs.uPlanet);
    FocLuaObjects::PushType(L, kArgs.uType);
    FocLuaObjects::PushType(L, kArgs.uOther);
    return 3;
}

int PushFaction(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    FocLuaObjects::PushPlanet(L, kArgs.uPlanet);
    FocLuaObjects::PushOwner(L, kArgs.iFirst);
    FocLuaObjects::PushOwner(L, kArgs.iSecond);
    return 3;
}

int PushPlanetType(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    FocLuaObjects::PushPlanet(L, kArgs.uPlanet);
    FocLuaObjects::PushType(L, kArgs.uType);
    return 2;
}

int PushProduced(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    FocLuaObjects::PushPlanet(L, kArgs.uPlanet);
    if (kArgs.uObject < GalacticSim::Objects())
    {
        PushSubject(L, kArgs);
    }
    else
    {
        FocLuaObjects::PushType(L, kArgs.uType);
    }
    return 2;
}

void EndScript()
{
    if (!siInstance)
    {
        return;
    }
    LOG(LogEaw, Inform, "focscoring: the scoring script has ended");
    FocLuaScoring::Close();
}

bool Invoke(Function eFunction, int (*pfnPush)(FocLua_State*, void*), void* pUd,
            void (*pfnRead)(FocLua_State*, void*, int) = 0, int iResults = 0)
{
    if (!siInstance)
    {
        return false;
    }
    char acError[512];
    FocLua::Call kCall;
    kCall.pcFunction = kapcFunctions[eFunction];
    kCall.pfnPush = pfnPush;
    kCall.pfnRead = pfnRead;
    kCall.pUd = pUd;
    kCall.iResults = iResults;
    kCall.pcError = acError;
    kCall.uError = sizeof(acError);
    const FocLua::Result kResult = FocLua::CallWith(siInstance, kCall);
    if (kResult.bExit || kResult.bBudget)
    {
        EndScript();
    }
    if (kResult.bMissing)
    {
        return false;
    }
    if (kResult.iStatus == 0)
    {
        return true;
    }
    const unsigned int uBit = 1u << eFunction;
    if (!(suErrors & uBit))
    {
        suErrors |= uBit;
        LOG(LogEaw, Error, "focscoring: %s: %s", kapcFunctions[eFunction],
            acError[0] ? acError : "the call was not run");
    }
    return false;
}

struct KillRead
{
    FocLua_Number dId;
    FocDatabase::Object* puTypes;
    unsigned int* puCounts;
    unsigned int uMax;
    unsigned int uCount;
};

void AddKill(KillRead& rRead, FocDatabase::Object uType, unsigned int uKills)
{
    for (unsigned int i = 0; i < rRead.uCount; ++i)
    {
        if (rRead.puTypes[i] == uType)
        {
            rRead.puCounts[i] += uKills;
            return;
        }
    }
    if (rRead.uCount < rRead.uMax)
    {
        rRead.puTypes[rRead.uCount] = uType;
        rRead.puCounts[rRead.uCount] = uKills;
        ++rRead.uCount;
    }
}

int ReadKills(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    KillRead& rRead = *static_cast<KillRead*>(FocLua::HostData());
    rApi.settop(L, 0);
    rApi.pushstring(L, "TacticalTeamKillStatsTable");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    rApi.pushstring(L, "death_index");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    if (rApi.type(L, 1) != FOCLUA_TTABLE || rApi.type(L, 2) == FOCLUA_TNIL)
    {
        return 0;
    }
    rApi.pushvalue(L, 2);
    rApi.rawget(L, 1);
    if (rApi.type(L, 3) != FOCLUA_TTABLE)
    {
        return 0;
    }
    rApi.pushnumber(L, rRead.dId);
    rApi.rawget(L, 3);
    if (rApi.type(L, 4) != FOCLUA_TTABLE)
    {
        return 0;
    }
    unsigned int uRows = 0;
    rApi.pushnil(L);
    while (rApi.next(L, 4))
    {
        FocLuaObjects::Handle kType;
        if (++uRows > kMaxKillRows)
        {
            return 0;
        }
        if (FocLuaObjects::Read(L, 5, &kType) && kType.uKind == FocLuaObjects::kType && rApi.type(L, 6) == FOCLUA_TTABLE)
        {
            rApi.pushstring(L, "kills");
            rApi.rawget(L, 6);
            if (rApi.type(L, 7) == FOCLUA_TNUMBER)
            {
                const FocLua_Number dKills = rApi.tonumber(L, 7);
                unsigned int uKills = 0;
                if (dKills >= 4294967295.0)
                {
                    uKills = 0xFFFFFFFFu;
                }
                else if (dKills > 0)
                {
                    uKills = (unsigned int)dKills;
                }
                rApi.charge(L, rRead.uCount + 1);
                AddKill(rRead, kType.uIndex, uKills);
            }
        }
        rApi.settop(L, 5);
    }
    return 0;
}

void Append(char* pcLine, size_t uSize, int* piAt, const char* pcFormat, const char* pcText, unsigned int uValue)
{
    if (*piAt < 0 || (size_t)*piAt >= uSize)
    {
        return;
    }
    const int iWrote = pcText ? _snprintf(pcLine + *piAt, uSize - (size_t)*piAt, pcFormat, pcText, uValue)
                              : _snprintf(pcLine + *piAt, uSize - (size_t)*piAt, pcFormat, uValue);
    *piAt = iWrote < 0 ? (int)uSize : *piAt + iWrote;
    pcLine[uSize - 1] = '\0';
}

void LogBattle(unsigned int uBattle)
{
    char acLine[2048];
    int iAt = 0;
    Append(acLine, sizeof(acLine), &iAt, "focscoring battle %u", 0, uBattle);
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        FocDatabase::Object auTypes[kMaxLogKills];
        unsigned int auCounts[kMaxLogKills];
        const unsigned int uKinds = FocLuaScoring::Kills((int)i, auTypes, auCounts, kMaxLogKills);
        if (uKinds)
        {
            Append(acLine, sizeof(acLine), &iAt, " %s losses %u", GalacticSim::PlayerName((int)i), uKinds);
        }
        for (unsigned int k = 0; k < uKinds; ++k)
        {
            Append(acLine, sizeof(acLine), &iAt, " %s %u", FocDatabase::Name(auTypes[k]), auCounts[k]);
        }
    }
    LOG(LogEaw, Inform, "%s", acLine);
}

void RunRecord(const Record& kRecord)
{
    Args kArgs = {};
    kArgs.uPlanet = kRecord.uPlanet;
    kArgs.uObject = kRecord.kFacts.bObject ? kRecord.kFacts.uObject : GalacticSim::kNoMarker;
    kArgs.uSerial = kRecord.kFacts.uSerial;
    kArgs.uType = kRecord.uType;
    kArgs.uOther = kRecord.uOther;
    kArgs.iFirst = kRecord.iFirst;
    kArgs.iSecond = kRecord.iSecond;
    FocLuaObjects::SetFacts(&kRecord.kFacts);
    switch (kRecord.uCall)
    {
        case kFnReset:
            Invoke(kFnReset, PushNone, 0);
            break;
        case kFnDestroyed:
            Invoke(kFnDestroyed, PushDestroyed, &kArgs);
            break;
        case kFnStarbase:
            saiFinalBlow[kRecord.uPlanet] = kRecord.iFirst;
            Invoke(kFnStarbase, PushStarbase, &kArgs);
            break;
        case kFnFaction:
            Invoke(kFnFaction, PushFaction, &kArgs);
            break;
        case kFnBegin:
        case kFnCanceled:
            Invoke((Function)kRecord.uCall, PushPlanetType, &kArgs);
            break;
        case kFnEnd:
            Invoke(kFnEnd, PushProduced, &kArgs);
            break;
        case kReadLosses:
            GalacticConflicts::ReadLosses(kRecord.uBattle);
            break;
        case kLogLosses:
            LogBattle(kRecord.uBattle);
            break;
    }
    FocLuaObjects::SetFacts(0);
}

bool ScoringOpen()
{
    return !FocLua::Running() && FocLua::FrameOpen(FocLua::kShareScoring);
}

void Drain()
{
    if (sbDraining)
    {
        return;
    }
    sbDraining = true;
    while (siInstance && suWaiting && ScoringOpen())
    {
        const Record kRecord = sakWaiting[suFirst];
        suFirst = (suFirst + 1) % kQueueRoom;
        --suWaiting;
        RunRecord(kRecord);
    }
    sbDraining = false;
}

bool Waits(const Record& kRecord)
{
    if (!suWaiting && ScoringOpen())
    {
        return false;
    }
    if (suWaiting >= (kRecord.uCall == kReadLosses ? kQueueRoom : FocLuaScoring::kMaxWaiting))
    {
        if (!suDropped++)
        {
            LOG(LogEaw, Error, "focscoring: %u calls wait, later ones are dropped", suWaiting);
        }
        return true;
    }
    sakWaiting[(suFirst + suWaiting) % kQueueRoom] = kRecord;
    ++suWaiting;
    FocLua::Peaks& rPeaks = FocLua::EditPeaks();
    rPeaks.uScoringCalls = suWaiting > rPeaks.uScoringCalls ? suWaiting : rPeaks.uScoringCalls;
    return true;
}

void Submit(const Record& kRecord)
{
    if (siInstance && !Waits(kRecord))
    {
        RunRecord(kRecord);
    }
}

Record NewRecord(unsigned int uCall, unsigned int uPlanet)
{
    Record kRecord = {};
    kRecord.uCall = uCall;
    kRecord.uPlanet = uPlanet;
    if (uPlanet < GalacticSim::Planets())
    {
        kRecord.kFacts.bPlanet = true;
        kRecord.kFacts.uPlanet = uPlanet;
        kRecord.kFacts.iPlanetOwner = GalacticSim::Planet(uPlanet).iOwner;
    }
    return kRecord;
}

void SetObject(Record& rRecord, unsigned int uObject, FocDatabase::Object uType, int iOwner)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    rRecord.kFacts.bObject = true;
    rRecord.kFacts.uObject = uObject;
    rRecord.kFacts.uSerial = kObject.uSerial;
    rRecord.kFacts.uType = uType;
    rRecord.kFacts.uCarries = kObject.uCarries;
    rRecord.kFacts.iOwner = iOwner;
    rRecord.kFacts.uAt = kObject.uPlanet;
}

void SubmitLog()
{
    if (sbBattlePending)
    {
        sbBattlePending = false;
        Record kRecord = {};
        kRecord.uCall = kLogLosses;
        kRecord.uBattle = suBattles - 1;
        Submit(kRecord);
    }
}

void OnBattleStart(unsigned int uPlanet)
{
    SubmitLog();
    ++suBattles;
    sbBattlePending = true;
    Submit(NewRecord(kFnReset, uPlanet));
}

void OnUnitDestroyed(unsigned int uObject, FocDatabase::Object uType, int iOwner, int iKiller, unsigned int uPlanet)
{
    if (uObject >= GalacticSim::Objects())
    {
        return;
    }
    Record kRecord = NewRecord(kFnDestroyed, uPlanet);
    SetObject(kRecord, uObject, uType, iOwner);
    kRecord.iFirst = iKiller;
    Submit(kRecord);
}

void OnStarbaseLevel(unsigned int uPlanet, FocDatabase::Object uOld, FocDatabase::Object uNew, int iKiller)
{
    if (uOld == uNew || uPlanet >= GalacticSim::Planets() || uPlanet >= FocCampaign::kMaxPlanets)
    {
        return;
    }
    Record kRecord = NewRecord(kFnStarbase, uPlanet);
    kRecord.uType = uOld;
    kRecord.uOther = uNew;
    kRecord.iFirst = iKiller;
    Submit(kRecord);
}

void OnPlanetFaction(unsigned int uPlanet, int iNew, int iOld)
{
    if (iNew == iOld)
    {
        return;
    }
    Record kRecord = NewRecord(kFnFaction, uPlanet);
    kRecord.iFirst = iNew;
    kRecord.iSecond = iOld;
    Submit(kRecord);
}

void OnProduction(unsigned int uEvent, unsigned int uPlanet, FocDatabase::Object uType, unsigned int uObject)
{
    const unsigned int uCall = uEvent == GalacticProduction::kEventBuild    ? kFnBegin
                               : uEvent == GalacticProduction::kEventCancel ? kFnCanceled
                               : uEvent == GalacticProduction::kEventComplete ||
                                       uEvent == GalacticProduction::kEventStation
                                   ? kFnEnd
                                   : kFunctions;
    if (uCall == kFunctions)
    {
        return;
    }
    Record kRecord = NewRecord(uCall, uPlanet);
    kRecord.uType = uType;
    if (uCall == kFnEnd && uObject < GalacticSim::Objects())
    {
        SetObject(kRecord, uObject, GalacticSim::ObjectAt(uObject).uType, GalacticSim::ObjectAt(uObject).iOwner);
    }
    Submit(kRecord);
}

bool OnLosses(unsigned int uBattle)
{
    Record kRecord = {};
    kRecord.uCall = kReadLosses;
    kRecord.uBattle = uBattle;
    return !siInstance || !Waits(kRecord);
}

void OnService()
{
    SubmitLog();
    Drain();
    if (!siInstance || suWaiting)
    {
        return;
    }
    const FocLuaThreads::Pumped ePumped = FocLuaThreads::Service(siInstance);
    suPumps += ePumped == FocLuaThreads::kRan || ePumped == FocLuaThreads::kEnded ? 1 : 0;
    if (ePumped == FocLuaThreads::kEnded)
    {
        EndScript();
    }
}

const GalacticScoring::Hooks skHooks = {
    OnBattleStart, OnUnitDestroyed, OnStarbaseLevel,       OnPlanetFaction,
    OnProduction,  OnService,       FocLuaScoring::Kills, OnLosses,
};

int ReadCampaign(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, "CampaignGame");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    *static_cast<bool*>(FocLua::HostData()) = rApi.toboolean(L, -1) != 0;
    return 0;
}

int Nothing(FocLua_State*)
{
    return 0;
}

int Refuse(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    char acMessage[96];
    _snprintf(acMessage, sizeof(acMessage) - 1, "the scoring host does not provide %s",
              rApi.tostring(L, foclua_upvalueindex(1)));
    acMessage[sizeof(acMessage) - 1] = '\0';
    return rApi.error_str(L, acMessage);
}

int BindEnvironment(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const unsigned int uScoring = FocLuaObjects::ScriptBit(FocLua::kKindScoring);
    FocLuaObjects::AddMembers(FocLuaObjects::kType, uScoring, skaTypeMembers,
                              sizeof(skaTypeMembers) / sizeof(skaTypeMembers[0]));
    FocLuaObjects::AddMembers(FocLuaObjects::kObject, uScoring, skaObjectMembers,
                              sizeof(skaObjectMembers) / sizeof(skaObjectMembers[0]));
    FocLuaObjects::AddMembers(FocLuaObjects::kPlanet, uScoring, skaPlanetMembers,
                              sizeof(skaPlanetMembers) / sizeof(skaPlanetMembers[0]));
    const char* const apcNothing[] = { "GUI_Component_Enable", "GUI_Component_Visibility", "_ScriptMessage",
                                       "_OuputDebug" };
    for (unsigned int i = 0; i < sizeof(apcNothing) / sizeof(apcNothing[0]); ++i)
    {
        FocLuaRegistry::SetObject(L, apcNothing[i], Nothing, 0, 0);
    }
    const char* const apcRefused[] = { "Find_First_Object", "Find_All_Objects_Of_Type" };
    for (unsigned int i = 0; i < sizeof(apcRefused) / sizeof(apcRefused[0]); ++i)
    {
        rApi.pushstring(L, apcRefused[i]);
        rApi.pushstring(L, apcRefused[i]);
        rApi.pushcclosure(L, Refuse, 1);
        rApi.settable(L, FOCLUA_GLOBALSINDEX);
    }
    return 0;
}

bool ModuleName(char* acModule, size_t uSize)
{
    const char* const pcValue = FocDatabase::Get(FocDatabase::TheConstants(), "Game_Scoring_Script_Name");
    FocNumbers::Trim(pcValue ? pcValue : "", acModule, uSize);
    for (const char* p = acModule; *p; ++p)
    {
        const char ch = *p;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_'))
        {
            LOG(LogEaw, Error, "focscoring: Game_Scoring_Script_Name %s is not a module name", acModule);
            return false;
        }
    }
    if (!acModule[0])
    {
        LOG(LogEaw, Inform, "focscoring: no Game_Scoring_Script_Name, no scoring");
        return false;
    }
    return true;
}

struct StatOut
{
    double* pdValue;
    char* pcText;
    unsigned int uText;
    bool bOk;
};

struct StatCall
{
    int iPlayer;
    const char* pcControl;
    StatOut* pOut;
};

int PushStat(FocLua_State* L, void* pUd)
{
    const StatCall& kCall = *static_cast<const StatCall*>(pUd);
    FocLuaObjects::PushOwner(L, kCall.iPlayer);
    Api().pushstring(L, kCall.pcControl);
    Api().pushboolean(L, 0);
    return 3;
}

void ReadStat(FocLua_State* L, void* pUd, int)
{
    const FocLuaApi& rApi = Api();
    StatOut& rOut = *static_cast<StatCall*>(pUd)->pOut;
    if (rApi.type(L, -1) == FOCLUA_TNUMBER)
    {
        *rOut.pdValue = rApi.tonumber(L, -1);
        rOut.bOk = true;
    }
    else if (rApi.type(L, -1) == FOCLUA_TSTRING && rOut.uText)
    {
        strncpy(rOut.pcText, rApi.tostring(L, -1), rOut.uText - 1);
        rOut.pcText[rOut.uText - 1] = '\0';
        rOut.bOk = true;
    }
}
}

bool FocLuaScoring::Open(const char* pcCampaign)
{
    Close();
    char acModule[256];
    if (!ModuleName(acModule, sizeof(acModule)))
    {
        return false;
    }
    if (strlen(acModule) > kMaxModule)
    {
        LOG(LogEaw, Error, "focscoring: Game_Scoring_Script_Name %s is over %u characters", acModule, kMaxModule);
        return false;
    }
    _snprintf(sacScript, sizeof(sacScript) - 1, "%s%s.lua", kFolder, acModule);
    sacScript[sizeof(sacScript) - 1] = '\0';
    if (!FocVfs::Exists(sacScript))
    {
        LOG(LogEaw, Inform, "focscoring: %s was not found, no scoring", sacScript);
        return false;
    }
    siInstance = FocLua::NewInstance(sacScript, FocLua::kKindScoring);
    if (!siInstance)
    {
        LOG(LogEaw, Error, "focscoring: no FoC Lua instance for %s", sacScript);
        return false;
    }
    const FocLua::Result kBind = FocLua::CallHost(siInstance, "scoring environment", BindEnvironment, 0);
    char acAdapter[kMaxModule + 16];
    _snprintf(acAdapter, sizeof(acAdapter) - 1, "require(\"%s\")", acModule);
    acAdapter[sizeof(acAdapter) - 1] = '\0';
    const FocLua::Result kRun =
        kBind.iStatus == 0 ? FocLua::RunChunk(siInstance, sacScript, acAdapter, strlen(acAdapter)) : kBind;
    if (!kRun.bCompiled || kRun.iStatus != 0 || kRun.bExit)
    {
        LOG(LogEaw, Error, "focscoring: main chunk: %s did not run (status %d%s%s)", sacScript, kRun.iStatus,
            kRun.bRefused ? ", refused" : "", kRun.bBudget ? ", budget" : "");
        Close();
        return false;
    }
    suErrors = 0;
    Invoke(kFnBaseDefinitions, PushNone, 0);
    Args kArgs = {};
    kArgs.pcText = "Galactic";
    kArgs.pcOther = pcCampaign ? pcCampaign : "";
    const bool bStarted = Invoke(kFnModeStart, PushModeStart, &kArgs);
    if (!siInstance)
    {
        return false;
    }
    FocLuaThreads::Create(siInstance, "main");
    bool bCampaign = false;
    FocLua::CallHost(siInstance, "CampaignGame", ReadCampaign, &bCampaign);
    for (unsigned int i = 0; i < FocCampaign::kMaxPlanets; ++i)
    {
        saiFinalBlow[i] = -1;
    }
    GalacticScoring::SetHooks(&skHooks);
    FocLua::SetIdle(Drain);
    LOG(LogEaw, Inform, "focscoring: open %s", sacScript);
    LOG(LogEaw, Inform, "focscoring: Game_Mode_Starting_Event Galactic %s %s, CampaignGame %d", kArgs.pcOther,
        bStarted ? "called" : "not called", bCampaign ? 1 : 0);
    return true;
}

void FocLuaScoring::Close()
{
    GalacticScoring::SetHooks(0);
    if (sbBattlePending && siInstance && !suWaiting)
    {
        LogBattle(suBattles - 1);
    }
    for (; suWaiting; --suWaiting, suFirst = (suFirst + 1) % kQueueRoom)
    {
        if (sakWaiting[suFirst].uCall == kReadLosses)
        {
            GalacticConflicts::ReadLosses(sakWaiting[suFirst].uBattle);
        }
    }
    suFirst = 0;
    if (suDropped)
    {
        LOG(LogEaw, Error, "focscoring: %u calls were dropped", suDropped);
    }
    suDropped = 0;
    if (siInstance)
    {
        FocLua::SetIdle(0);
        FocLua::CloseInstance(siInstance);
        LOG(LogEaw, Inform, "focscoring: close after %u battles, %u pumps of main", suBattles, suPumps);
    }
    siInstance = 0;
    suErrors = 0;
    suPumps = 0;
    suBattles = 0;
    sbBattlePending = false;
}

FocLuaScoring::Stat FocLuaScoring::StatForControl(int iPlayer, const char* pcControl, double* pdValue, char* pcText,
                                                  unsigned int uText)
{
    *pdValue = 0;
    if (uText)
    {
        pcText[0] = '\0';
    }
    if (siInstance && (suWaiting || !ScoringOpen()))
    {
        return kStatLater;
    }
    StatOut kOut = {pdValue, pcText, uText, false};
    StatCall kCall = {iPlayer, pcControl, &kOut};
    return Invoke(kFnStat, PushStat, &kCall, ReadStat, 1) && kOut.bOk ? kStatOk : kStatFailed;
}

unsigned int FocLuaScoring::Kills(int iVictimOwner, FocDatabase::Object* puTypes, unsigned int* puCounts,
                                  unsigned int uMax)
{
    if (!siInstance || !ValidPlayer(iVictimOwner))
    {
        return 0;
    }
    KillRead kRead;
    kRead.dId = (FocLua_Number)FocLuaObjects::PlayerId(GalacticSim::Player(iVictimOwner).uFaction);
    kRead.puTypes = puTypes;
    kRead.puCounts = puCounts;
    kRead.uMax = uMax;
    kRead.uCount = 0;
    if (FocLua::ReadHost(siInstance, "kills", ReadKills, &kRead).iStatus != 0)
    {
        return 0;
    }
    for (unsigned int i = 1; i < kRead.uCount; ++i)
    {
        for (unsigned int j = i; j > 0 && puTypes[j - 1] > puTypes[j]; --j)
        {
            const FocDatabase::Object uType = puTypes[j];
            puTypes[j] = puTypes[j - 1];
            puTypes[j - 1] = uType;
            const unsigned int uCount = puCounts[j];
            puCounts[j] = puCounts[j - 1];
            puCounts[j - 1] = uCount;
        }
    }
    return kRead.uCount;
}
