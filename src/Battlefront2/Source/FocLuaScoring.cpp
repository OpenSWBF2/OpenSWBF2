#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FocLuaScoring.h"

#include "FocLua.h"
#include "FocLuaApi.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char kFolder[] = "Data\\Scripts\\Miscellaneous\\";
const char kDirectories[] = "Data\\Scripts\\Library\\;Data\\Scripts\\Miscellaneous\\";
const char kCacheKey[] = "openswbf2.scoring";
const char kMainKey[] = "openswbf2.main";
const char kThreadKey[] = "openswbf2.mainthread";
const char kGlobalKey[] = "openswbf2.globalvalue";
const unsigned long long kScoringStream = 0x73636f72696e6721ull;
const unsigned int kMaxModule = 64;
const unsigned int kMaxLogKills = 64;

enum Kind
{
    kPlayers = 1,
    kTypes,
    kObjects,
    kPlanets
};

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
    kFunctions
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

struct Dying
{
    bool bOn;
    unsigned int uObject;
    unsigned int uSerial;
    FocDatabase::Object uType;
    int iOwner;
};

int siInstance;
unsigned int suErrors;
char sacScript[sizeof(kFolder) + kMaxModule + 4];
unsigned long long suSeed;
unsigned int suRandomFrame;
unsigned int suDraws;
bool sbThreadErrorLogged;
unsigned int suPumps;
unsigned int suBattles;
bool sbBattlePending;
Dying skDying;
int saiFinalBlow[FocCampaign::kMaxPlanets];

const FocLuaApi& Api()
{
    return FocLua::Api();
}

unsigned int Up(FocLua_State* L, int i)
{
    return (unsigned int)Api().tonumber(L, foclua_upvalueindex(i));
}

void PushUpper(FocLua_State* L, const char* pcText)
{
    char acText[256];
    size_t u = 0;
    for (; u < sizeof(acText) && pcText[u]; ++u)
    {
        const char ch = pcText[u];
        acText[u] = ch >= 'a' && ch <= 'z' ? (char)(ch - 'a' + 'A') : ch;
    }
    Api().pushlstring(L, acText, u);
}

int Neutral()
{
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (FocDatabase::GetBool(GalacticSim::Player(i).uFaction, "Is_Neutral", false))
        {
            return (int)i;
        }
    }
    return -1;
}

int FactionIndex(FocDatabase::Object uFaction)
{
    for (unsigned int i = 0; i < FocDatabase::Count(FocDatabase::Factions); ++i)
    {
        if (FocDatabase::At(FocDatabase::Factions, i) == uFaction)
        {
            return (int)i;
        }
    }
    return -1;
}

bool ValidPlayer(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players();
}

void PushCache(FocLua_State* L, int iKind)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, kCacheKey);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, -2);
        rApi.newtable(L);
        rApi.pushstring(L, kCacheKey);
        rApi.pushvalue(L, -2);
        rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    }
    rApi.rawgeti(L, -1, iKind);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, -2);
        rApi.newtable(L);
        rApi.pushvalue(L, -1);
        rApi.rawseti(L, -3, iKind);
    }
    rApi.remove(L, -2);
}

void Method(FocLua_State* L, int iTable, const char* pcName, FocLua_CFunction pfn, unsigned int uA, unsigned int uB)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, pcName);
    rApi.pushnumber(L, (FocLua_Number)uA);
    rApi.pushnumber(L, (FocLua_Number)uB);
    rApi.pushcclosure(L, pfn, 2);
    rApi.rawset(L, iTable);
}

typedef void (*Fill)(FocLua_State* L, int iTable, unsigned int uA, unsigned int uB);

void PushWrapper(FocLua_State* L, int iKind, unsigned int uKey, unsigned int uB, Fill pfnFill)
{
    const FocLuaApi& rApi = Api();
    PushCache(L, iKind);
    const int iCache = rApi.gettop(L);
    rApi.pushnumber(L, (FocLua_Number)uKey);
    rApi.rawget(L, iCache);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, iCache);
        rApi.newtable(L);
        const int iWrapper = rApi.gettop(L);
        pfnFill(L, iWrapper, uKey, uB);
        rApi.pushnumber(L, (FocLua_Number)uKey);
        rApi.pushvalue(L, iWrapper);
        rApi.rawset(L, iCache);
    }
    rApi.remove(L, iCache);
}

int True(FocLua_State* L)
{
    Api().pushboolean(L, 1);
    return 1;
}

int PlayerId(FocLua_State* L)
{
    const int iPlayer = (int)Up(L, 1);
    if (!ValidPlayer(iPlayer))
    {
        return 0;
    }
    Api().pushnumber(L, (FocLua_Number)FactionIndex(GalacticSim::Player(iPlayer).uFaction));
    return 1;
}

int PlayerName(FocLua_State* L)
{
    const int iPlayer = (int)Up(L, 1);
    PushUpper(L, ValidPlayer(iPlayer) ? FocDatabase::Name(GalacticSim::Player(iPlayer).uFaction) : "NEUTRAL");
    return 1;
}

void FillPlayer(FocLua_State* L, int iTable, unsigned int uPlayer, unsigned int)
{
    Method(L, iTable, "Is_Valid", True, uPlayer, 0);
    Method(L, iTable, "Get_ID", PlayerId, uPlayer, 0);
    Method(L, iTable, "Get_Name", PlayerName, uPlayer, 0);
    Method(L, iTable, "Get_Faction_Name", PlayerName, uPlayer, 0);
}

void PushPlayer(FocLua_State* L, int iPlayer)
{
    if (!ValidPlayer(iPlayer))
    {
        Api().pushnil(L);
        return;
    }
    PushWrapper(L, kPlayers, (unsigned int)iPlayer, 0, FillPlayer);
}

void PushOwner(FocLua_State* L, int iOwner)
{
    PushPlayer(L, iOwner < 0 ? Neutral() : iOwner);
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
    double dPower = Authored(uType, "AI_Combat_Power");
    FocDatabase::Object uFirst = FocDatabase::kNone;
    unsigned int uMembers = 0;
    GalacticTypes::ForEachListItem(uType, "Squadron_Units", [&](const char* pcName) {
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

int TypeName(FocLua_State* L)
{
    Api().pushstring(L, FocDatabase::Name(Up(L, 1)));
    return 1;
}

int TypeCombat(FocLua_State* L)
{
    Api().pushnumber(L, (FocLua_Number)CombatRating(Up(L, 1)));
    return 1;
}

int TypeScore(FocLua_State* L)
{
    Api().pushnumber(L, (FocLua_Number)Authored(Up(L, 1), "Score_Cost_Credits"));
    return 1;
}

int TypeBuild(FocLua_State* L)
{
    Api().pushnumber(L, (FocLua_Number)Authored(Up(L, 1), "Build_Cost_Credits"));
    return 1;
}

int TypeTactical(FocLua_State* L)
{
    Api().pushnumber(L, (FocLua_Number)Authored(Up(L, 1), "Tactical_Build_Cost_Multiplayer"));
    return 1;
}

void FillType(FocLua_State* L, int iTable, unsigned int uType, unsigned int)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, "__type");
    rApi.pushnumber(L, (FocLua_Number)uType);
    rApi.rawset(L, iTable);
    Method(L, iTable, "Is_Valid", True, uType, 0);
    Method(L, iTable, "Get_Name", TypeName, uType, 0);
    Method(L, iTable, "Get_Combat_Rating", TypeCombat, uType, 0);
    Method(L, iTable, "Get_Score_Cost_Credits", TypeScore, uType, 0);
    Method(L, iTable, "Get_Build_Cost", TypeBuild, uType, 0);
    Method(L, iTable, "Get_Tactical_Build_Cost", TypeTactical, uType, 0);
}

void PushType(FocLua_State* L, FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone || uType >= FocDatabase::ObjectCount())
    {
        Api().pushnil(L);
        return;
    }
    PushWrapper(L, kTypes, uType, 0, FillType);
}

const GalacticSim::SimObject* Live(unsigned int uSerial, unsigned int uObject)
{
    if (uObject >= GalacticSim::Objects())
    {
        return 0;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    return kObject.uSerial == uSerial ? &kObject : 0;
}

bool IsDying(unsigned int uSerial, unsigned int uObject)
{
    return skDying.bOn && skDying.uSerial == uSerial && skDying.uObject == uObject;
}

int ObjectValid(FocLua_State* L)
{
    const unsigned int uSerial = Up(L, 1);
    const unsigned int uObject = Up(L, 2);
    const GalacticSim::SimObject* pObject = Live(uSerial, uObject);
    Api().pushboolean(L, IsDying(uSerial, uObject) || (pObject && pObject->bAlive) ? 1 : 0);
    return 1;
}

int ObjectType(FocLua_State* L)
{
    const unsigned int uSerial = Up(L, 1);
    const unsigned int uObject = Up(L, 2);
    const GalacticSim::SimObject* pObject = Live(uSerial, uObject);
    PushType(L, IsDying(uSerial, uObject) ? skDying.uType : pObject ? pObject->uType : FocDatabase::kNone);
    return 1;
}

int ObjectScoringType(FocLua_State* L)
{
    const unsigned int uSerial = Up(L, 1);
    const unsigned int uObject = Up(L, 2);
    const GalacticSim::SimObject* pObject = Live(uSerial, uObject);
    FocDatabase::Object uType = FocDatabase::kNone;
    if (IsDying(uSerial, uObject))
    {
        uType = skDying.uType;
    }
    else if (pObject)
    {
        uType = pObject->uType;
    }
    if (pObject && pObject->uCarries != FocDatabase::kNone)
    {
        uType = pObject->uCarries;
    }
    PushType(L, uType);
    return 1;
}

int ObjectOwner(FocLua_State* L)
{
    const unsigned int uSerial = Up(L, 1);
    const unsigned int uObject = Up(L, 2);
    const GalacticSim::SimObject* pObject = Live(uSerial, uObject);
    if (IsDying(uSerial, uObject))
    {
        PushOwner(L, skDying.iOwner);
    }
    else if (pObject)
    {
        PushOwner(L, pObject->iOwner);
    }
    else
    {
        Api().pushnil(L);
    }
    return 1;
}

void FillObject(FocLua_State* L, int iTable, unsigned int uSerial, unsigned int uObject)
{
    Method(L, iTable, "Is_Valid", ObjectValid, uSerial, uObject);
    Method(L, iTable, "Get_Type", ObjectType, uSerial, uObject);
    Method(L, iTable, "Get_Game_Scoring_Type", ObjectScoringType, uSerial, uObject);
    Method(L, iTable, "Get_Owner", ObjectOwner, uSerial, uObject);
}

void PushObject(FocLua_State* L, unsigned int uObject)
{
    if (uObject >= GalacticSim::Objects())
    {
        Api().pushnil(L);
        return;
    }
    PushWrapper(L, kObjects, GalacticSim::ObjectAt(uObject).uSerial, uObject, FillObject);
}

int PlanetType(FocLua_State* L)
{
    const unsigned int uPlanet = Up(L, 1);
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0;
    }
    PushType(L, GalacticSim::Planet(uPlanet).uType);
    return 1;
}

int PlanetOwner(FocLua_State* L)
{
    const unsigned int uPlanet = Up(L, 1);
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0;
    }
    PushOwner(L, GalacticSim::Planet(uPlanet).iOwner);
    return 1;
}

int PlanetFinalBlow(FocLua_State* L)
{
    const unsigned int uPlanet = Up(L, 1);
    if (uPlanet >= GalacticSim::Planets() || uPlanet >= FocCampaign::kMaxPlanets)
    {
        return 0;
    }
    PushOwner(L, saiFinalBlow[uPlanet]);
    return 1;
}

void FillPlanet(FocLua_State* L, int iTable, unsigned int uPlanet, unsigned int)
{
    Method(L, iTable, "Get_Type", PlanetType, uPlanet, 0);
    Method(L, iTable, "Get_Owner", PlanetOwner, uPlanet, 0);
    Method(L, iTable, "Get_Final_Blow_Player", PlanetFinalBlow, uPlanet, 0);
}

void PushPlanet(FocLua_State* L, unsigned int uPlanet)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        Api().pushnil(L);
        return;
    }
    PushWrapper(L, kPlanets, uPlanet, 0, FillPlanet);
}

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
};

int PushNone(FocLua_State*, void*)
{
    return 0;
}

int PushModeStart(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    Api().pushstring(L, kArgs.pcText);
    PushUpper(L, kArgs.pcOther);
    return 2;
}

int PushDestroyed(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    PushObject(L, kArgs.uObject);
    PushOwner(L, kArgs.iFirst);
    return 2;
}

int PushStarbase(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    PushPlanet(L, kArgs.uPlanet);
    PushType(L, kArgs.uType);
    PushType(L, kArgs.uOther);
    return 3;
}

int PushFaction(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    PushPlanet(L, kArgs.uPlanet);
    PushOwner(L, kArgs.iFirst);
    PushOwner(L, kArgs.iSecond);
    return 3;
}

int PushPlanetType(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    PushPlanet(L, kArgs.uPlanet);
    PushType(L, kArgs.uType);
    return 2;
}

int PushProduced(FocLua_State* L, void* pUd)
{
    const Args& kArgs = *static_cast<const Args*>(pUd);
    PushPlanet(L, kArgs.uPlanet);
    if (kArgs.uObject < GalacticSim::Objects())
    {
        PushObject(L, kArgs.uObject);
    }
    else
    {
        PushType(L, kArgs.uType);
    }
    return 2;
}

void EndScript()
{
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
    if (FocLuaRegistry::ExitRequested())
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
    rApi.pushnil(L);
    while (rApi.next(L, 4))
    {
        if (rApi.type(L, 5) == FOCLUA_TTABLE && rApi.type(L, 6) == FOCLUA_TTABLE)
        {
            rApi.pushstring(L, "__type");
            rApi.rawget(L, 5);
            rApi.pushstring(L, "kills");
            rApi.rawget(L, 6);
            if (rApi.type(L, 7) == FOCLUA_TNUMBER && rApi.type(L, 8) == FOCLUA_TNUMBER)
            {
                const FocLua_Number dKills = rApi.tonumber(L, 8);
                unsigned int uKills = 0;
                if (dKills >= 4294967295.0)
                {
                    uKills = 0xFFFFFFFFu;
                }
                else if (dKills > 0)
                {
                    uKills = (unsigned int)dKills;
                }
                AddKill(rRead, (FocDatabase::Object)rApi.tonumber(L, 7), uKills);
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

void LogBattle()
{
    sbBattlePending = false;
    char acLine[2048];
    int iAt = 0;
    Append(acLine, sizeof(acLine), &iAt, "focscoring battle %u", 0, suBattles - 1);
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

void OnBattleStart(unsigned int)
{
    if (sbBattlePending)
    {
        LogBattle();
    }
    ++suBattles;
    sbBattlePending = true;
    Invoke(kFnReset, PushNone, 0);
}

void OnUnitDestroyed(unsigned int uObject, FocDatabase::Object uType, int iOwner, int iKiller, unsigned int)
{
    if (uObject >= GalacticSim::Objects())
    {
        return;
    }
    Args kArgs = {};
    kArgs.uObject = uObject;
    kArgs.iFirst = iKiller;
    skDying.bOn = true;
    skDying.uObject = uObject;
    skDying.uSerial = GalacticSim::ObjectAt(uObject).uSerial;
    skDying.uType = uType;
    skDying.iOwner = iOwner;
    Invoke(kFnDestroyed, PushDestroyed, &kArgs);
    skDying.bOn = false;
}

void OnStarbaseLevel(unsigned int uPlanet, FocDatabase::Object uOld, FocDatabase::Object uNew, int iKiller)
{
    if (uOld == uNew || uPlanet >= GalacticSim::Planets() || uPlanet >= FocCampaign::kMaxPlanets)
    {
        return;
    }
    saiFinalBlow[uPlanet] = iKiller;
    Args kArgs = {};
    kArgs.uPlanet = uPlanet;
    kArgs.uType = uOld;
    kArgs.uOther = uNew;
    Invoke(kFnStarbase, PushStarbase, &kArgs);
}

void OnPlanetFaction(unsigned int uPlanet, int iNew, int iOld)
{
    if (iNew == iOld)
    {
        return;
    }
    Args kArgs = {};
    kArgs.uPlanet = uPlanet;
    kArgs.iFirst = iNew;
    kArgs.iSecond = iOld;
    Invoke(kFnFaction, PushFaction, &kArgs);
}

void OnProduction(unsigned int uEvent, unsigned int uPlanet, FocDatabase::Object uType, unsigned int uObject)
{
    Args kArgs = {};
    kArgs.uPlanet = uPlanet;
    kArgs.uType = uType;
    kArgs.uObject = uObject;
    if (uEvent == GalacticProduction::kEventBuild)
    {
        Invoke(kFnBegin, PushPlanetType, &kArgs);
    }
    else if (uEvent == GalacticProduction::kEventCancel)
    {
        Invoke(kFnCanceled, PushPlanetType, &kArgs);
    }
    else if (uEvent == GalacticProduction::kEventComplete || uEvent == GalacticProduction::kEventStation)
    {
        Invoke(kFnEnd, PushProduced, &kArgs);
    }
}

double ModeSeconds(unsigned int uFrame)
{
    const float fSeconds = (float)uFrame * (1.0f / 30.0f);
    return (double)fSeconds;
}

void EndMain(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, kMainKey);
    rApi.pushnil(L);
    rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    rApi.pushstring(L, kThreadKey);
    rApi.pushnil(L);
    rApi.rawset(L, FOCLUA_REGISTRYINDEX);
}

void PushCoroutine(FocLua_State* L, const char* pcField)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, "coroutine");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    rApi.pushstring(L, pcField);
    rApi.rawget(L, -2);
    rApi.remove(L, -2);
}

void ResumeMain(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, kThreadKey);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    if (rApi.type(L, -1) != FOCLUA_TTHREAD)
    {
        rApi.settop(L, -2);
        PushCoroutine(L, "create");
        rApi.pushstring(L, kMainKey);
        rApi.rawget(L, FOCLUA_REGISTRYINDEX);
        rApi.call(L, 1, 1);
        rApi.pushstring(L, kThreadKey);
        rApi.pushvalue(L, -2);
        rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    }
    const int iThread = rApi.gettop(L);
    PushCoroutine(L, "resume");
    rApi.pushvalue(L, iThread);
    FocLuaRegistry::SetThread(0);
    rApi.call(L, 1, FOCLUA_MULTRET);
    FocLuaRegistry::SetThread(-1);
    const int iTop = rApi.gettop(L);
    if (!rApi.toboolean(L, iThread + 1))
    {
        if (!sbThreadErrorLogged)
        {
            sbThreadErrorLogged = true;
            LOG(LogEaw, Error, "focscoring: thread 0: %s",
                rApi.type(L, iThread + 2) == FOCLUA_TSTRING ? rApi.tostring(L, iThread + 2) : "(no message)");
        }
        EndMain(L);
        return;
    }
    const bool bLive = iTop >= iThread + 2 && rApi.type(L, iTop) == FOCLUA_TBOOLEAN && rApi.toboolean(L, iTop);
    if (!bLive)
    {
        EndMain(L);
        return;
    }
    PushCoroutine(L, "status");
    rApi.pushvalue(L, iThread);
    rApi.call(L, 1, 1);
    const char* const pcStatus = rApi.type(L, -1) == FOCLUA_TSTRING ? rApi.tostring(L, -1) : "";
    if (strcmp(pcStatus, "dead") == 0)
    {
        rApi.pushstring(L, kThreadKey);
        rApi.pushnil(L);
        rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    }
}

int Pump(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, kMainKey);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    const bool bLive = rApi.type(L, -1) == FOCLUA_TFUNCTION;
    rApi.settop(L, 0);
    if (!bLive)
    {
        return 0;
    }
    rApi.pushstring(L, "ServiceRate");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    rApi.pushstring(L, "LastService");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    const double dNow = ModeSeconds(GalacticClock::ModeFrame());
    const bool bRate = rApi.type(L, 1) == FOCLUA_TNUMBER;
    const bool bStamp = rApi.type(L, 2) == FOCLUA_TNUMBER;
    const bool bDue = bRate && (!bStamp || rApi.tonumber(L, 1) < dNow - rApi.tonumber(L, 2));
    rApi.settop(L, 0);
    if (!bDue)
    {
        return 0;
    }
    ++suPumps;
    ResumeMain(L);
    if (FocLuaRegistry::ExitRequested())
    {
        return 0;
    }
    rApi.settop(L, 0);
    rApi.pushstring(L, "LastService");
    rApi.pushnumber(L, (FocLua_Number)dNow);
    rApi.rawset(L, FOCLUA_GLOBALSINDEX);
    return 0;
}

int StartMain(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, "main");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    if (rApi.type(L, -1) != FOCLUA_TFUNCTION)
    {
        return rApi.error_str(L, "start thread main: main is not a function");
    }
    rApi.pushstring(L, kMainKey);
    rApi.insert(L, -2);
    rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    return 0;
}

void OnService()
{
    if (sbBattlePending)
    {
        LogBattle();
    }
    if (!siInstance)
    {
        return;
    }
    FocLua::CallHost(siInstance, "main", Pump, 0);
    if (FocLuaRegistry::ExitRequested())
    {
        EndScript();
    }
}

const GalacticScoring::Hooks skHooks = {
    OnBattleStart, OnUnitDestroyed, OnStarbaseLevel, OnPlanetFaction, OnProduction, OnService, FocLuaScoring::Kills,
};

int ReadCampaign(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, "CampaignGame");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    *static_cast<bool*>(FocLua::HostData()) = rApi.toboolean(L, -1) != 0;
    return 0;
}

unsigned long long Mix(unsigned long long uValue)
{
    uValue = (uValue ^ (uValue >> 30)) * 0xBF58476D1CE4E5B9ull;
    uValue = (uValue ^ (uValue >> 27)) * 0x94D049BB133111EBull;
    return uValue ^ (uValue >> 31);
}

unsigned int RandomStep()
{
    const unsigned int uFrame = GalacticClock::ModeFrame();
    if (uFrame != suRandomFrame)
    {
        suRandomFrame = uFrame;
        suDraws = 0;
    }
    unsigned long long uState = Mix(suSeed ^ 0x6A09E667F3BCC909ull);
    uState = Mix(uState + (unsigned long long)uFrame * 0x9E3779B97F4A7C15ull);
    uState = Mix(uState ^ (1ull * 0xD1B54A32D192ED03ull));
    const unsigned long long uWord = Mix(uState + (unsigned long long)suDraws++ * 0xABC98388FB8FAC03ull);
    return (unsigned int)(uWord >> 49);
}

long long SpanDraw(long long iSpan)
{
    unsigned int uMask = 1;
    while (uMask < (unsigned long long)iSpan)
    {
        uMask = (uMask << 1) | 1u;
    }
    for (;;)
    {
        const unsigned int uCandidate = RandomStep() & uMask;
        if (uCandidate <= (unsigned long long)iSpan)
        {
            return uCandidate;
        }
    }
}

long long Truncated(FocLua_Number dValue)
{
    if (!(dValue > -2147483649.0 && dValue < 2147483648.0))
    {
        return -2147483647ll - 1;
    }
    return (long long)(int)dValue;
}

int RandomDraw(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const int iArgs = rApi.gettop(L);
    long long iValue = 0;
    if (iArgs == 0)
    {
        iValue = SpanDraw(32766);
    }
    else if (rApi.type(L, 1) != FOCLUA_TNUMBER)
    {
        LOG(LogEaw, Warning, "focscoring: GameRandom expects numbers; the first argument is not a number");
        iValue = SpanDraw(32766);
    }
    else
    {
        const bool bSecond = iArgs >= 2 && rApi.type(L, 2) == FOCLUA_TNUMBER;
        if (iArgs >= 2 && !bSecond)
        {
            LOG(LogEaw, Warning, "focscoring: GameRandom expects numbers; the second argument is not a number");
        }
        long long iLow = bSecond ? Truncated(rApi.tonumber(L, 1)) : 0;
        long long iHigh = bSecond ? Truncated(rApi.tonumber(L, 2)) : Truncated(rApi.tonumber(L, 1));
        if (iHigh < iLow)
        {
            const long long iSwap = iLow;
            iLow = iHigh;
            iHigh = iSwap;
        }
        iValue = iLow;
        if (iLow != iHigh)
        {
            long long iSpan = iHigh - iLow;
            if (iSpan > 32766)
            {
                LOG(LogEaw, Warning, "focscoring: GameRandom range exceeds 32766 steps; clamped");
                iSpan = 32766;
            }
            iValue = iLow + SpanDraw(iSpan);
        }
    }
    rApi.pushnumber(L, (FocLua_Number)iValue);
    return 1;
}

int RandomCall(FocLua_State* L)
{
    Api().remove(L, 1);
    return RandomDraw(L);
}

int RandomFloat(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const int iArgs = rApi.gettop(L);
    if (iArgs > 2)
    {
        return rApi.error_str(L, "GameRandom.Get_Float expects zero, one or two numbers");
    }
    FocLua_Number dLow = 0;
    FocLua_Number dHigh = 1;
    bool bInvalid = false;
    for (int i = 1; i <= iArgs; ++i)
    {
        const bool bNumber = rApi.type(L, i) == FOCLUA_TNUMBER;
        if (!bNumber)
        {
            LOG(LogEaw, Warning, "focscoring: GameRandom.Get_Float expects numbers");
            bInvalid = true;
        }
        const FocLua_Number dBound = bNumber ? rApi.tonumber(L, i) : 0;
        if (iArgs == 2 && i == 1)
        {
            dLow = dBound;
        }
        else
        {
            dHigh = dBound;
        }
    }
    if (iArgs && rApi.type(L, 1) != FOCLUA_TNUMBER)
    {
        dLow = 0;
        dHigh = 1;
    }
    if (dHigh < dLow)
    {
        const FocLua_Number dSwap = dLow;
        dLow = dHigh;
        dHigh = dSwap;
    }
    if (dLow == dHigh && !bInvalid)
    {
        rApi.pushnumber(L, dLow);
        return 1;
    }
    rApi.pushnumber(L, dLow + (dHigh - dLow) * (FocLua_Number)RandomStep() / (FocLua_Number)32767);
    return 1;
}

void PushGlobalValues(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, kGlobalKey);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, -2);
        rApi.newtable(L);
        rApi.pushstring(L, kGlobalKey);
        rApi.pushvalue(L, -2);
        rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    }
}

int GlobalGet(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) < 1 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return 0;
    }
    PushGlobalValues(L);
    rApi.pushvalue(L, 1);
    rApi.rawget(L, -2);
    return rApi.type(L, -1) == FOCLUA_TNIL ? 0 : 1;
}

int GlobalSet(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 2 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return rApi.error_str(L, "GlobalValue.Set expects a name and a value");
    }
    const int iType = rApi.type(L, 2);
    if (iType == FOCLUA_TTABLE)
    {
        return rApi.error_str(L, "GlobalValue.Set: tables and engine objects are not supported");
    }
    if (iType != FOCLUA_TNIL && iType != FOCLUA_TBOOLEAN && iType != FOCLUA_TNUMBER && iType != FOCLUA_TSTRING)
    {
        return rApi.error_str(L, "GlobalValue.Set: the value does not cross the binding boundary");
    }
    PushGlobalValues(L);
    rApi.pushvalue(L, 1);
    rApi.pushvalue(L, 2);
    rApi.rawset(L, -3);
    return 0;
}

int GameMode(FocLua_State* L)
{
    Api().pushstring(L, "Galactic");
    return 1;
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

bool Untrimmed(FocLua_State* L, int iIndex)
{
    const FocLuaApi& rApi = Api();
    const size_t uLen = rApi.strlen(L, iIndex);
    const char* const pcText = rApi.tostring(L, iIndex);
    return uLen == 0 || (!FocNumbers::IsSpace(pcText[0]) && !FocNumbers::IsSpace(pcText[uLen - 1]) &&
                         !memchr(pcText, 0, uLen));
}

int FindObjectType(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return rApi.error_str(L, "Find_Object_Type expects a name");
    }
    if (!Untrimmed(L, 1))
    {
        return 0;
    }
    const FocDatabase::Object uType = FocDatabase::Find(FocDatabase::GameObjects, rApi.tostring(L, 1));
    if (uType == FocDatabase::kNone)
    {
        return 0;
    }
    PushType(L, uType);
    return 1;
}

int FindPlayer(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return rApi.error_str(L, "Find_Player expects a faction name");
    }
    const char* const pcName = rApi.tostring(L, 1);
    if (memchr(pcName, 0, rApi.strlen(L, 1)))
    {
        return 0;
    }
    if (_stricmp(pcName, "LOCAL") == 0)
    {
        if (!ValidPlayer(GalacticSim::Local()))
        {
            return 0;
        }
        PushPlayer(L, GalacticSim::Local());
        return 1;
    }
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (_stricmp(FocDatabase::Name(GalacticSim::Player(i).uFaction), pcName) == 0)
        {
            PushPlayer(L, (int)i);
            return 1;
        }
    }
    return 0;
}

const FocLuaRegistry::Member skaGlobalMembers[] = {
    { "Get", GlobalGet },
    { "Set", GlobalSet },
};

const FocLuaRegistry::Member skaRandomMembers[] = {
    { "Get_Float", RandomFloat },
    { "Free_Random", RandomDraw },
};

int BindEnvironment(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    FocLuaRegistry::SetObject(L, "GlobalValue", 0, skaGlobalMembers,
                              sizeof(skaGlobalMembers) / sizeof(skaGlobalMembers[0]));
    FocLuaRegistry::SetObject(L, "Find_Object_Type", FindObjectType, 0, 0);
    FocLuaRegistry::SetObject(L, "Find_Player", FindPlayer, 0, 0);
    FocLuaRegistry::SetObject(L, "Get_Game_Mode", GameMode, 0, 0);
    FocLuaRegistry::SetObject(L, "GameRandom", RandomCall, skaRandomMembers,
                              sizeof(skaRandomMembers) / sizeof(skaRandomMembers[0]));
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
    PushOwner(L, kCall.iPlayer);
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

bool FocLuaScoring::Open(const char* pcCampaign, unsigned int uSeed)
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
    siInstance = FocLua::NewInstance(sacScript, kDirectories);
    if (!siInstance)
    {
        LOG(LogEaw, Error, "focscoring: no FoC Lua instance for %s", sacScript);
        return false;
    }
    suSeed = (unsigned long long)uSeed ^ kScoringStream;
    suRandomFrame = 0;
    suDraws = 0;
    sbThreadErrorLogged = false;
    const FocLua::Result kBind = FocLua::CallHost(siInstance, "scoring environment", BindEnvironment, 0);
    char acAdapter[kMaxModule + 16];
    _snprintf(acAdapter, sizeof(acAdapter) - 1, "require(\"%s\")", acModule);
    acAdapter[sizeof(acAdapter) - 1] = '\0';
    const FocLua::Result kRun =
        kBind.iStatus == 0 ? FocLua::RunChunk(siInstance, sacScript, acAdapter, strlen(acAdapter)) : kBind;
    if (!kRun.bCompiled || kRun.iStatus != 0 || FocLuaRegistry::ExitRequested())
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
    if (siInstance)
    {
        FocLua::CallHost(siInstance, "start thread main", StartMain, 0);
    }
    if (!siInstance)
    {
        return false;
    }
    bool bCampaign = false;
    FocLua::CallHost(siInstance, "CampaignGame", ReadCampaign, &bCampaign);
    for (unsigned int i = 0; i < FocCampaign::kMaxPlanets; ++i)
    {
        saiFinalBlow[i] = -1;
    }
    GalacticScoring::SetHooks(&skHooks);
    LOG(LogEaw, Inform, "focscoring: open %s", sacScript);
    LOG(LogEaw, Inform, "focscoring: Game_Mode_Starting_Event Galactic %s %s, CampaignGame %d", kArgs.pcOther,
        bStarted ? "called" : "not called", bCampaign ? 1 : 0);
    return true;
}

void FocLuaScoring::Close()
{
    GalacticScoring::SetHooks(0);
    if (sbBattlePending && siInstance)
    {
        LogBattle();
    }
    if (siInstance)
    {
        FocLua::CloseInstance(siInstance);
        LOG(LogEaw, Inform, "focscoring: close after %u battles, %u pumps of main", suBattles, suPumps);
    }
    siInstance = 0;
    suErrors = 0;
    suPumps = 0;
    suBattles = 0;
    sbBattlePending = false;
    skDying.bOn = false;
}

bool FocLuaScoring::StatForControl(int iPlayer, const char* pcControl, double* pdValue, char* pcText,
                                   unsigned int uText)
{
    *pdValue = 0;
    if (uText)
    {
        pcText[0] = '\0';
    }
    StatOut kOut = {pdValue, pcText, uText, false};
    StatCall kCall = {iPlayer, pcControl, &kOut};
    return Invoke(kFnStat, PushStat, &kCall, ReadStat, 1) && kOut.bOk;
}

unsigned int FocLuaScoring::Kills(int iVictimOwner, FocDatabase::Object* puTypes, unsigned int* puCounts,
                                  unsigned int uMax)
{
    if (!siInstance || !ValidPlayer(iVictimOwner))
    {
        return 0;
    }
    KillRead kRead;
    kRead.dId = (FocLua_Number)FactionIndex(GalacticSim::Player(iVictimOwner).uFaction);
    kRead.puTypes = puTypes;
    kRead.puCounts = puCounts;
    kRead.uMax = uMax;
    kRead.uCount = 0;
    if (FocLua::CallHost(siInstance, "kills", ReadKills, &kRead).iStatus != 0)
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
