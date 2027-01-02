#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "FocLuaObjects.h"

#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"

namespace
{
const char kHandles[] = "openswbf2.handles";
const char kMetas[] = "openswbf2.handlemetas";
const int kMarker = 0x464F4348;
const unsigned int kMemberLists = 64;
const unsigned int kSweep = 4096;

struct MemberList
{
    unsigned int uKind;
    unsigned int uScripts;
    const FocLuaRegistry::Member* pMembers;
    unsigned int uMembers;
};

struct Shared
{
    char* pcKey;
    size_t uKey;
    unsigned int uHash;
    unsigned char* pValue;
    size_t uValue;
};

struct Buffer
{
    unsigned char* pData;
    size_t uSize;
    size_t uRoom;
    unsigned int uEntries;
    unsigned int uDepth;
};

MemberList sakLists[kMemberLists];
unsigned int suLists;
bool (*sapfnAlive[FocLuaObjects::kHandleKinds])(const FocLuaObjects::Handle& kHandle);
unsigned int sauHandles[FocLua::kMaxInstances];
unsigned int sauSweep[FocLua::kMaxInstances];
Shared sakShared[FocLua::kMaxSharedKeys];
unsigned int suShared;
size_t suSharedBytes;
Buffer skBuffer;
FocLuaObjects::Facts skFacts;

const FocLuaApi& Api()
{
    return FocLua::Api();
}

void PushSubTable(FocLua_State* L, const char* pcKey, unsigned int uKind)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, pcKey);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, -2);
        rApi.newtable(L);
        rApi.pushstring(L, pcKey);
        rApi.pushvalue(L, -2);
        rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    }
    rApi.rawgeti(L, -1, (int)uKind);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, -2);
        rApi.newtable(L);
        rApi.pushvalue(L, -1);
        rApi.rawseti(L, -3, (int)uKind);
    }
    rApi.remove(L, -2);
}

int HandleIndex(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Read(L, 1, &kHandle) || rApi.type(L, 2) != FOCLUA_TSTRING)
    {
        return 0;
    }
    const char* const pcName = rApi.tostring(L, 2);
    const unsigned int uScript = FocLuaObjects::ScriptBit(FocLua::CurrentKind());
    for (unsigned int i = suLists; i-- > 0;)
    {
        const MemberList& kList = sakLists[i];
        if (kList.uKind != kHandle.uKind || (kList.uScripts && !(kList.uScripts & uScript)))
        {
            continue;
        }
        rApi.charge(L, kList.uMembers);
        for (unsigned int m = 0; m < kList.uMembers; ++m)
        {
            if (strcmp(kList.pMembers[m].pcName, pcName) == 0)
            {
                rApi.pushvalue(L, 1);
                rApi.pushcclosure(L, kList.pMembers[m].pfn, 1);
                return 1;
            }
        }
    }
    return 0;
}

int HandleText(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    char acText[64] = "handle";
    if (FocLuaObjects::Read(L, 1, &kHandle))
    {
        _snprintf(acText, sizeof(acText) - 1, "handle %u:%u:%u", kHandle.uKind, kHandle.uIndex, kHandle.uSerial);
    }
    Api().pushstring(L, acText);
    return 1;
}

void PushMeta(FocLua_State* L, unsigned int uKind)
{
    const FocLuaApi& rApi = Api();
    PushSubTable(L, kMetas, uKind);
    rApi.rawgeti(L, -1, 1);
    const bool bMade = rApi.type(L, -1) == FOCLUA_TNUMBER;
    rApi.settop(L, -2);
    if (bMade)
    {
        return;
    }
    rApi.pushstring(L, "__metatable");
    rApi.pushboolean(L, 0);
    rApi.rawset(L, -3);
    rApi.pushstring(L, "__index");
    rApi.pushcclosure(L, HandleIndex, 0);
    rApi.rawset(L, -3);
    rApi.pushstring(L, "__tostring");
    rApi.pushcclosure(L, HandleText, 0);
    rApi.rawset(L, -3);
    rApi.pushnumber(L, kMarker);
    rApi.rawseti(L, -2, 1);
}

void Sweep(FocLua_State* L, int iTable, unsigned int uSlot)
{
    const FocLuaApi& rApi = Api();
    unsigned int uLeft = 0;
    rApi.charge(L, sauHandles[uSlot]);
    rApi.pushnil(L);
    while (rApi.next(L, iTable))
    {
        const int iKey = rApi.gettop(L) - 1;
        FocLuaObjects::Handle kHandle;
        const bool bKeep = FocLuaObjects::Read(L, iKey + 1, &kHandle) && FocLuaObjects::Alive(kHandle);
        rApi.settop(L, iKey);
        if (bKeep)
        {
            ++uLeft;
            continue;
        }
        rApi.pushvalue(L, iKey);
        rApi.pushnil(L);
        rApi.rawset(L, iTable);
    }
    sauHandles[uSlot] = uLeft;
    sauSweep[uSlot] = uLeft * 2 > kSweep ? uLeft * 2 : kSweep;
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

int ReturnTrue(FocLua_State* L)
{
    Api().pushboolean(L, 1);
    return 1;
}

const GalacticSim::SimPlayer* SelfPlayer(FocLua_State* L, unsigned int* puPlayer = 0)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlayer, &kHandle))
    {
        return 0;
    }
    if (puPlayer)
    {
        *puPlayer = kHandle.uIndex;
    }
    return &GalacticSim::Player(kHandle.uIndex);
}

int PlayerNumber(FocLua_State* L)
{
    const GalacticSim::SimPlayer* const pPlayer = SelfPlayer(L);
    if (!pPlayer)
    {
        return 0;
    }
    Api().charge(L, FocDatabase::Count(FocDatabase::Factions));
    Api().pushnumber(L, (FocLua_Number)FocLuaObjects::PlayerId(pPlayer->uFaction));
    return 1;
}

int PlayerDisplayName(FocLua_State* L)
{
    const GalacticSim::SimPlayer* const pPlayer = SelfPlayer(L);
    if (!pPlayer)
    {
        return 0;
    }
    Api().charge(L, FocLua::kChargePerTagRead);
    char acKey[128];
    FocNumbers::Trim(FocDatabase::Get(pPlayer->uFaction, "Text_ID"), acKey, sizeof(acKey));
    unsigned int uLength = 0;
    const wchar_t* const pcText = acKey[0] ? FocText::Find(acKey, &uLength) : 0;
    char acName[256];
    const int iBytes = pcText && uLength ? WideCharToMultiByte(CP_UTF8, 0, pcText, (int)(uLength < 80 ? uLength : 80),
                                                               acName, sizeof(acName), 0, 0)
                                         : 0;
    if (iBytes > 0)
    {
        Api().pushlstring(L, acName, (size_t)iBytes);
    }
    else
    {
        Api().pushstring(L, FocDatabase::Name(pPlayer->uFaction));
    }
    return 1;
}

int PlayerFactionName(FocLua_State* L)
{
    const GalacticSim::SimPlayer* const pPlayer = SelfPlayer(L);
    if (!pPlayer)
    {
        return 0;
    }
    FocLuaObjects::PushUpper(L, FocDatabase::Name(pPlayer->uFaction));
    return 1;
}

int PlayerTech(FocLua_State* L)
{
    const GalacticSim::SimPlayer* const pPlayer = SelfPlayer(L);
    if (!pPlayer)
    {
        return 0;
    }
    Api().pushnumber(L, (FocLua_Number)pPlayer->iTech);
    return 1;
}

int PlayerDifficulty(FocLua_State* L)
{
    unsigned int uPlayer = 0;
    const GalacticSim::SimPlayer* const pPlayer = SelfPlayer(L, &uPlayer);
    if (!pPlayer)
    {
        return 0;
    }
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const bool bAi = GalacticAiData::Plays((int)uPlayer) ||
                     (!pPlayer->bHuman && uPlayer < kStart.uPlayers && kStart.akPlayers[uPlayer].acAi[0]);
    const char* const pcName = bAi && !pPlayer->bHuman && kStart.pcDifficulty ? kStart.pcDifficulty : "Normal";
    Api().pushlstring(L, pcName, strcspn(pcName, "_"));
    return 1;
}

int PlayerHuman(FocLua_State* L)
{
    const GalacticSim::SimPlayer* const pPlayer = SelfPlayer(L);
    if (!pPlayer)
    {
        return 0;
    }
    Api().pushboolean(L, pPlayer->bHuman ? 1 : 0);
    return 1;
}

int PlayerNeutral(FocLua_State* L)
{
    const GalacticSim::SimPlayer* const pPlayer = SelfPlayer(L);
    if (!pPlayer)
    {
        return 0;
    }
    Api().charge(L, FocLua::kChargePerTagRead);
    Api().pushboolean(L, FocDatabase::GetBool(pPlayer->uFaction, "Is_Neutral", false) ? 1 : 0);
    return 1;
}

int PlanetType(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlanet, &kHandle))
    {
        return 0;
    }
    FocLuaObjects::PushType(L, GalacticSim::Planet(kHandle.uIndex).uType);
    return 1;
}

int PlanetSelf(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlanet, &kHandle))
    {
        return 0;
    }
    Api().pushvalue(L, foclua_upvalueindex(1));
    return 1;
}

int PlanetOwner(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlanet, &kHandle))
    {
        return 0;
    }
    const FocLuaObjects::Facts* const pFacts = FocLuaObjects::FactsOf(kHandle);
    FocLuaObjects::PushOwner(L, pFacts ? pFacts->iPlanetOwner : GalacticSim::Planet(kHandle.uIndex).iOwner);
    return 1;
}

int Is_Corrupted(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kPlanet, &kHandle))
    {
        return 0;
    }
    Api().pushboolean(L, GalacticCorruption::Corrupted(kHandle.uIndex) ? 1 : 0);
    return 1;
}

int ObjectType(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kObject, &kHandle))
    {
        return 0;
    }
    if (const FocLuaObjects::Facts* const pFacts = FocLuaObjects::FactsOf(kHandle))
    {
        FocLuaObjects::PushType(L, pFacts->uCarries != FocDatabase::kNone ? pFacts->uCarries : pFacts->uType);
        return 1;
    }
    FocLuaObjects::PushType(L, GalacticSim::HeldType(GalacticSim::ObjectAt(kHandle.uIndex)));
    return 1;
}

int ObjectOwner(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kObject, &kHandle))
    {
        return 0;
    }
    const FocLuaObjects::Facts* const pFacts = FocLuaObjects::FactsOf(kHandle);
    FocLuaObjects::PushOwner(L, pFacts ? pFacts->iOwner : GalacticSim::ObjectAt(kHandle.uIndex).iOwner);
    return 1;
}

int ObjectPlanet(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kObject, &kHandle))
    {
        return 0;
    }
    const FocLuaObjects::Facts* const pFacts = FocLuaObjects::FactsOf(kHandle);
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(kHandle.uIndex);
    const unsigned int uPlanet = pFacts && kObject.uSerial != kHandle.uSerial ? pFacts->uAt : kObject.uPlanet;
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0;
    }
    FocLuaObjects::PushPlanet(L, uPlanet);
    return 1;
}

int TypeName(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kType, &kHandle))
    {
        return 0;
    }
    FocLuaObjects::PushUpper(L, FocDatabase::Name(kHandle.uIndex));
    return 1;
}

int TypeTech(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Self(L, FocLuaObjects::kType, &kHandle))
    {
        return 0;
    }
    Api().charge(L, FocLua::kChargePerTagRead);
    Api().pushnumber(L, (FocLua_Number)FocDatabase::GetInt(kHandle.uIndex, "Tech_Level", 0));
    return 1;
}

const FocLuaRegistry::Member skaPlayerMembers[] = {
    { "Is_Valid", FocLuaObjects::IsValid },
    { "Get_ID", PlayerNumber },
    { "Get_Name", PlayerDisplayName },
    { "Get_Faction_Name", PlayerFactionName },
    { "Get_Tech_Level", PlayerTech },
    { "Get_Difficulty", PlayerDifficulty },
    { "Is_Human", PlayerHuman },
    { "Is_Neutral", PlayerNeutral },
};

const FocLuaRegistry::Member skaPlanetMembers[] = {
    { "Is_Valid", FocLuaObjects::IsValid },
    { "Get_Type", PlanetType },
    { "Get_Owner", PlanetOwner },
    { "Get_Planet_Location", PlanetSelf },
    { "Is_Corrupted", Is_Corrupted },
};

const FocLuaRegistry::Member skaObjectMembers[] = {
    { "Is_Valid", FocLuaObjects::IsValid },
    { "Get_Type", ObjectType },
    { "Get_Owner", ObjectOwner },
    { "Get_Planet_Location", ObjectPlanet },
};

const FocLuaRegistry::Member skaTypeMembers[] = {
    { "Is_Valid", ReturnTrue },
    { "Get_Name", TypeName },
    { "Get_Tech_Level", TypeTech },
};

bool PlayerAlive(const FocLuaObjects::Handle& kHandle)
{
    return kHandle.uIndex < GalacticSim::Players();
}

bool PlanetAlive(const FocLuaObjects::Handle& kHandle)
{
    return kHandle.uIndex < GalacticSim::Planets();
}

bool ObjectAlive(const FocLuaObjects::Handle& kHandle)
{
    return kHandle.uIndex < GalacticSim::Objects() && GalacticSim::ObjectAt(kHandle.uIndex).bAlive &&
           GalacticSim::ObjectAt(kHandle.uIndex).uSerial == kHandle.uSerial;
}

bool TypeAlive(const FocLuaObjects::Handle& kHandle)
{
    return kHandle.uIndex < FocDatabase::ObjectCount();
}

bool Plain(FocLua_State* L, int iIndex)
{
    const FocLuaApi& rApi = Api();
    const size_t uLength = rApi.strlen(L, iIndex);
    const char* const pcText = rApi.tostring(L, iIndex);
    rApi.charge(L, uLength + 1);
    return uLength && !FocNumbers::IsSpace(pcText[0]) && !FocNumbers::IsSpace(pcText[uLength - 1]) &&
           !memchr(pcText, 0, uLength);
}

int FindObjectType(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("Find_Object_Type expects a name");
    }
    const FocDatabase::Object uType =
        Plain(L, 1) ? FocDatabase::Find(FocDatabase::GameObjects, rApi.tostring(L, 1)) : FocDatabase::kNone;
    if (uType == FocDatabase::kNone)
    {
        return 0;
    }
    FocLuaObjects::PushType(L, uType);
    return 1;
}

int FindPlayer(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("Find_Player expects one faction name");
    }
    const char* const pcName = rApi.tostring(L, 1);
    const bool bPlain = Plain(L, 1);
    int iPlayer = -1;
    if (bPlain && _stricmp(pcName, "LOCAL") == 0)
    {
        iPlayer = GalacticSim::Local();
    }
    else
    {
        const FocDatabase::Object uFaction =
            bPlain ? FocDatabase::Find(FocDatabase::Factions, pcName) : FocDatabase::kNone;
        if (uFaction == FocDatabase::kNone)
        {
            return FocLua::Reject("Find_Player: there is no faction %.64s", pcName);
        }
        rApi.charge(L, GalacticSim::Players());
        for (unsigned int i = 0; i < GalacticSim::Players() && iPlayer < 0; ++i)
        {
            iPlayer = GalacticSim::Player(i).uFaction == uFaction ? (int)i : -1;
        }
    }
    if (!GalacticSim::ValidPlayer(iPlayer))
    {
        return 0;
    }
    FocLuaObjects::PushPlayer(L, iPlayer);
    return 1;
}

int FindPlanet(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.remove(L, 1);
    if (rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("FindPlanet expects a name");
    }
    if (!Plain(L, 1))
    {
        return 0;
    }
    const char* const pcName = rApi.tostring(L, 1);
    rApi.charge(L, GalacticSim::Planets());
    for (unsigned int i = GalacticSim::Planets(); i-- > 0;)
    {
        if (_stricmp(GalacticSim::PlanetName(i), pcName) == 0)
        {
            FocLuaObjects::PushPlanet(L, i);
            return 1;
        }
    }
    return 0;
}

int AllPlanets(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const unsigned int uPlanets = GalacticSim::Planets();
    rApi.charge(L, uPlanets);
    rApi.newtable(L);
    for (unsigned int i = 0; i < uPlanets; ++i)
    {
        FocLuaObjects::PushPlanet(L, uPlanets - 1 - i);
        rApi.rawseti(L, -2, (int)i + 1);
    }
    return 1;
}

int GameMode(FocLua_State* L)
{
    Api().pushstring(L, "Galactic");
    return 1;
}

double Truncated(FocLua_Number dValue)
{
    return dValue > -2147483649.0 && dValue < 2147483648.0 ? (double)(int)dValue : -2147483648.0;
}

int RandomInteger(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const int iArgs = rApi.gettop(L);
    const bool bFirst = iArgs >= 1 && rApi.type(L, 1) == FOCLUA_TNUMBER;
    const bool bSecond = bFirst && iArgs >= 2 && rApi.type(L, 2) == FOCLUA_TNUMBER;
    if ((iArgs >= 1 && !bFirst) || (iArgs >= 2 && !bSecond))
    {
        FocLua::Reject("GameRandom expects numbers");
    }
    double dLow = 0;
    double dHigh = 32766;
    if (bSecond)
    {
        dLow = Truncated(rApi.tonumber(L, 1));
        dHigh = Truncated(rApi.tonumber(L, 2));
    }
    else if (bFirst)
    {
        dHigh = Truncated(rApi.tonumber(L, 1));
    }
    rApi.pushnumber(L, (FocLua_Number)GalacticRandom::Integer(dLow, dHigh));
    return 1;
}

int RandomCall(FocLua_State* L)
{
    Api().remove(L, 1);
    return RandomInteger(L);
}

int RandomFloat(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const int iArgs = rApi.gettop(L);
    if (iArgs > 2)
    {
        return FocLua::Reject("GameRandom.Get_Float expects at most two numbers");
    }
    const bool bFirst = iArgs >= 1 && rApi.type(L, 1) == FOCLUA_TNUMBER;
    const bool bSecond = bFirst && iArgs == 2 && rApi.type(L, 2) == FOCLUA_TNUMBER;
    const bool bRejected = (iArgs >= 1 && !bFirst) || (iArgs == 2 && !bSecond);
    if (bRejected)
    {
        FocLua::Reject("GameRandom.Get_Float expects numbers");
    }
    FocLua_Number dLow = bSecond ? rApi.tonumber(L, 1) : 0;
    FocLua_Number dHigh = bSecond ? rApi.tonumber(L, 2) : bFirst ? rApi.tonumber(L, 1) : 1;
    if (dHigh < dLow)
    {
        const FocLua_Number dSwap = dLow;
        dLow = dHigh;
        dHigh = dSwap;
    }
    const bool bDraw = bRejected || dLow != dHigh;
    rApi.pushnumber(L, bDraw ? dLow + (dHigh - dLow) * (FocLua_Number)GalacticRandom::Next() / 32767.0 : dLow);
    return 1;
}

bool Append(const void* pData, size_t uSize)
{
    const size_t uNeed = skBuffer.uSize + uSize;
    if (uNeed > FocLua::kMaxSharedBytes)
    {
        return false;
    }
    if (uNeed > skBuffer.uRoom)
    {
        size_t uRoom = skBuffer.uRoom ? skBuffer.uRoom : 256;
        while (uRoom < uNeed)
        {
            uRoom *= 2;
        }
        unsigned char* const pRoom =
            static_cast<unsigned char*>(FocLua::Reallocate(skBuffer.pData, skBuffer.uRoom, uRoom));
        if (!pRoom)
        {
            return false;
        }
        skBuffer.pData = pRoom;
        skBuffer.uRoom = uRoom;
    }
    if (uSize)
    {
        memcpy(skBuffer.pData + skBuffer.uSize, pData, uSize);
    }
    skBuffer.uSize = uNeed;
    return true;
}

bool AppendTagged(char chTag, const void* pData, size_t uSize)
{
    return Append(&chTag, 1) && Append(pData, uSize);
}

const char* StoreValue(FocLua_State* L, int iValue, int iSeen, unsigned int uDepth)
{
    const FocLuaApi& rApi = Api();
    const char* const pcFull = "the value is too large";
    rApi.charge(L, 1);
    switch (rApi.type(L, iValue))
    {
        case FOCLUA_TBOOLEAN:
        {
            const char chValue = rApi.toboolean(L, iValue) ? 1 : 0;
            return AppendTagged('b', &chValue, 1) ? 0 : pcFull;
        }
        case FOCLUA_TNUMBER:
        {
            const FocLua_Number dValue = rApi.tonumber(L, iValue);
            return AppendTagged('n', &dValue, sizeof(dValue)) ? 0 : pcFull;
        }
        case FOCLUA_TSTRING:
        {
            const unsigned int uLength = (unsigned int)rApi.strlen(L, iValue);
            rApi.charge(L, uLength);
            const bool bFits = AppendTagged('s', &uLength, sizeof(uLength)) && Append(rApi.tostring(L, iValue), uLength);
            return bFits ? 0 : pcFull;
        }
        case FOCLUA_TUSERDATA:
        {
            FocLuaObjects::Handle kHandle;
            if (!FocLuaObjects::Read(L, iValue, &kHandle))
            {
                return "a host function cannot be stored";
            }
            return AppendTagged('h', &kHandle, sizeof(kHandle)) ? 0 : pcFull;
        }
        case FOCLUA_TTABLE:
            break;
        default:
            return "functions and threads cannot be stored";
    }
    if (uDepth > FocLua::kMaxSharedDepth)
    {
        return "its tables are nested too deeply";
    }
    skBuffer.uDepth = uDepth > skBuffer.uDepth ? uDepth : skBuffer.uDepth;
    rApi.pushvalue(L, iValue);
    rApi.rawget(L, iSeen);
    const bool bSeen = rApi.toboolean(L, -1) != 0;
    rApi.settop(L, -2);
    unsigned int uCount = 0;
    if (!AppendTagged('t', &uCount, sizeof(uCount)))
    {
        return pcFull;
    }
    if (bSeen)
    {
        return 0;
    }
    const size_t uAt = skBuffer.uSize - sizeof(uCount);
    rApi.pushvalue(L, iValue);
    rApi.pushboolean(L, 1);
    rApi.rawset(L, iSeen);
    rApi.pushnil(L);
    while (rApi.next(L, iValue))
    {
        if (++skBuffer.uEntries > FocLua::kMaxSharedEntries)
        {
            return "it has too many entries";
        }
        ++uCount;
        const char* const pcWhy = StoreValue(L, rApi.gettop(L), iSeen, uDepth + 1);
        if (pcWhy)
        {
            return pcWhy;
        }
        rApi.settop(L, -2);
    }
    memcpy(skBuffer.pData + uAt, &uCount, sizeof(uCount));
    return 0;
}

const unsigned char* LoadValue(FocLua_State* L, const unsigned char* p)
{
    const FocLuaApi& rApi = Api();
    const char chTag = (char)*p++;
    rApi.charge(L, 1);
    if (chTag == 'b')
    {
        rApi.pushboolean(L, *p);
        return p + 1;
    }
    if (chTag == 'n')
    {
        FocLua_Number dValue;
        memcpy(&dValue, p, sizeof(dValue));
        rApi.pushnumber(L, dValue);
        return p + sizeof(dValue);
    }
    if (chTag == 'h')
    {
        FocLuaObjects::Handle kHandle;
        memcpy(&kHandle, p, sizeof(kHandle));
        FocLuaObjects::Push(L, kHandle);
        return p + sizeof(kHandle);
    }
    unsigned int uCount;
    memcpy(&uCount, p, sizeof(uCount));
    p += sizeof(uCount);
    if (chTag == 's')
    {
        rApi.charge(L, uCount);
        rApi.pushlstring(L, reinterpret_cast<const char*>(p), uCount);
        return p + uCount;
    }
    rApi.newtable(L);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        p = LoadValue(L, p);
        rApi.rawseti(L, -2, (int)i + 1);
    }
    return p;
}

unsigned int KeyHash(const char* pcKey, size_t uKey)
{
    unsigned int uHash = 2166136261u;
    for (size_t i = 0; i < uKey; ++i)
    {
        uHash = (uHash ^ (unsigned char)pcKey[i]) * 16777619u;
    }
    return uHash;
}

unsigned int FindShared(FocLua_State* L, const char* pcKey, size_t uKey)
{
    Api().charge(L, suShared / 8 + uKey + 1);
    const unsigned int uHash = KeyHash(pcKey, uKey);
    for (unsigned int i = 0; i < suShared; ++i)
    {
        if (sakShared[i].uHash != uHash || sakShared[i].uKey != uKey)
        {
            continue;
        }
        Api().charge(L, uKey);
        if (memcmp(sakShared[i].pcKey, pcKey, uKey) == 0)
        {
            return i;
        }
    }
    return suShared;
}

void DropShared(unsigned int u)
{
    Shared& rShared = sakShared[u];
    suSharedBytes -= rShared.uKey + rShared.uValue;
    FocLua::Reallocate(rShared.pcKey, rShared.uKey + 1, 0);
    FocLua::Reallocate(rShared.pValue, rShared.uValue, 0);
    rShared = sakShared[--suShared];
    memset(&sakShared[suShared], 0, sizeof(Shared));
}

int GlobalGet(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return 0;
    }
    const unsigned int u = FindShared(L, rApi.tostring(L, 1), rApi.strlen(L, 1));
    if (u == suShared)
    {
        return 0;
    }
    rApi.checkstack(L, 64);
    LoadValue(L, sakShared[u].pValue);
    return 1;
}

int GlobalSet(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 2 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("GlobalValue.Set expects a name and a value");
    }
    const char* const pcKey = rApi.tostring(L, 1);
    const size_t uKey = rApi.strlen(L, 1);
    const int iType = rApi.type(L, 2);
    const unsigned int u = FindShared(L, pcKey, uKey);
    if (iType == FOCLUA_TNIL)
    {
        if (u < suShared)
        {
            DropShared(u);
        }
        return 0;
    }
    if (iType == FOCLUA_TUSERDATA)
    {
        return FocLua::Reject("GlobalValue.Set %.64s: an engine object is not a value", pcKey);
    }
    if (u == FocLua::kMaxSharedKeys)
    {
        return FocLua::Reject("GlobalValue.Set %.64s: there are %u names already", pcKey, FocLua::kMaxSharedKeys);
    }
    skBuffer.uSize = 0;
    skBuffer.uEntries = 0;
    skBuffer.uDepth = 0;
    rApi.checkstack(L, 64);
    rApi.newtable(L);
    const char* const pcWhy = StoreValue(L, 2, 3, 1);
    if (pcWhy)
    {
        return FocLua::Reject("GlobalValue.Set %.64s: %s", pcKey, pcWhy);
    }
    const size_t uOld = u < suShared ? sakShared[u].uKey + sakShared[u].uValue : 0;
    if (suSharedBytes - uOld + uKey + skBuffer.uSize > FocLua::kMaxSharedBytes)
    {
        return FocLua::Reject("GlobalValue.Set %.64s: the shared values are full", pcKey);
    }
    rApi.charge(L, 2 * uKey + skBuffer.uSize);
    char* const pcCopy = static_cast<char*>(FocLua::Reallocate(0, 0, uKey + 1));
    unsigned char* const pValue = static_cast<unsigned char*>(FocLua::Reallocate(0, 0, skBuffer.uSize));
    if (!pcCopy || !pValue)
    {
        FocLua::Reallocate(pcCopy, uKey + 1, 0);
        FocLua::Reallocate(pValue, skBuffer.uSize, 0);
        return FocLua::Reject("GlobalValue.Set %.64s: out of memory", pcKey);
    }
    memcpy(pcCopy, pcKey, uKey + 1);
    memcpy(pValue, skBuffer.pData, skBuffer.uSize);
    if (u < suShared)
    {
        DropShared(u);
    }
    const Shared kShared = { pcCopy, uKey, KeyHash(pcKey, uKey), pValue, skBuffer.uSize };
    sakShared[suShared++] = kShared;
    suSharedBytes += uKey + skBuffer.uSize;
    FocLua::Peaks& rPeaks = FocLua::EditPeaks();
    rPeaks.uSharedKeys = suShared > rPeaks.uSharedKeys ? suShared : rPeaks.uSharedKeys;
    rPeaks.uSharedDepth = skBuffer.uDepth > rPeaks.uSharedDepth ? skBuffer.uDepth : rPeaks.uSharedDepth;
    rPeaks.uSharedEntries = skBuffer.uEntries > rPeaks.uSharedEntries ? skBuffer.uEntries : rPeaks.uSharedEntries;
    rPeaks.uSharedBytes = suSharedBytes > rPeaks.uSharedBytes ? suSharedBytes : rPeaks.uSharedBytes;
    return 0;
}

const FocLuaRegistry::Member skaGlobalMembers[] = {
    { "Get", GlobalGet },
    { "Set", GlobalSet },
};

const FocLuaRegistry::Member skaRandomMembers[] = {
    { "Get_Float", RandomFloat },
    { "Free_Random", RandomInteger },
};

const FocLuaRegistry::Member skaPlanetFinders[] = {
    { "Get_All_Planets", AllPlanets },
};
}

void FocLuaObjects::Bind(FocLua_State* L)
{
    AddMembers(kPlayer, 0, skaPlayerMembers, sizeof(skaPlayerMembers) / sizeof(skaPlayerMembers[0]), PlayerAlive);
    AddMembers(kPlanet, 0, skaPlanetMembers, sizeof(skaPlanetMembers) / sizeof(skaPlanetMembers[0]), PlanetAlive);
    AddMembers(kObject, 0, skaObjectMembers, sizeof(skaObjectMembers) / sizeof(skaObjectMembers[0]), ObjectAlive);
    AddMembers(kType, 0, skaTypeMembers, sizeof(skaTypeMembers) / sizeof(skaTypeMembers[0]), TypeAlive);
    FocLuaRegistry::SetObject(L, "GlobalValue", 0, skaGlobalMembers,
                              sizeof(skaGlobalMembers) / sizeof(skaGlobalMembers[0]));
    FocLuaRegistry::SetObject(L, "GameRandom", RandomCall, skaRandomMembers,
                              sizeof(skaRandomMembers) / sizeof(skaRandomMembers[0]));
    FocLuaRegistry::SetObject(L, "FindPlanet", FindPlanet, skaPlanetFinders,
                              sizeof(skaPlanetFinders) / sizeof(skaPlanetFinders[0]));
    FocLuaRegistry::SetObject(L, "Find_Object_Type", FindObjectType, 0, 0);
    FocLuaRegistry::SetObject(L, "Find_Player", FindPlayer, 0, 0);
    FocLuaRegistry::SetObject(L, "Get_Game_Mode", GameMode, 0, 0);
}

void FocLuaObjects::Reset()
{
    while (suShared)
    {
        DropShared(suShared - 1);
    }
    FocLua::Reallocate(skBuffer.pData, skBuffer.uRoom, 0);
    memset(&skBuffer, 0, sizeof(skBuffer));
    memset(&skFacts, 0, sizeof(skFacts));
    memset(sauHandles, 0, sizeof(sauHandles));
    memset(sauSweep, 0, sizeof(sauSweep));
    memset(sapfnAlive, 0, sizeof(sapfnAlive));
    suLists = 0;
}

void FocLuaObjects::Release(unsigned int uSlot)
{
    sauHandles[uSlot] = 0;
    sauSweep[uSlot] = 0;
}

unsigned int FocLuaObjects::ScriptBit(FocLua::Kind eKind)
{
    return 1u << eKind;
}

bool FocLuaObjects::AddMembers(unsigned int uKind, unsigned int uScripts, const FocLuaRegistry::Member* pMembers,
                               unsigned int uMembers, bool (*pfnAlive)(const Handle& kHandle))
{
    for (unsigned int i = 0; i < suLists; ++i)
    {
        if (sakLists[i].uKind == uKind && sakLists[i].pMembers == pMembers)
        {
            return true;
        }
    }
    if (suLists == kMemberLists || uKind >= kHandleKinds)
    {
        return false;
    }
    const MemberList kList = { uKind, uScripts, pMembers, uMembers };
    sakLists[suLists++] = kList;
    sapfnAlive[uKind] = pfnAlive ? pfnAlive : sapfnAlive[uKind];
    return true;
}

void FocLuaObjects::Push(FocLua_State* L, const Handle& kHandle)
{
    const FocLuaApi& rApi = Api();
    const unsigned int uSlot = FocLua::CurrentSlot();
    rApi.charge(L, 1);
    PushSubTable(L, kHandles, 1);
    const int iTable = rApi.gettop(L);
    if (sauHandles[uSlot] >= (sauSweep[uSlot] ? sauSweep[uSlot] : kSweep))
    {
        Sweep(L, iTable, uSlot);
    }
    rApi.pushlstring(L, reinterpret_cast<const char*>(&kHandle), sizeof(kHandle));
    rApi.rawget(L, iTable);
    if (rApi.type(L, -1) != FOCLUA_TUSERDATA)
    {
        rApi.settop(L, iTable);
        Handle* const pHandle = static_cast<Handle*>(rApi.newuserdata(L, sizeof(Handle)));
        *pHandle = kHandle;
        PushMeta(L, kHandle.uKind);
        rApi.setmetatable(L, -2);
        rApi.pushlstring(L, reinterpret_cast<const char*>(&kHandle), sizeof(kHandle));
        rApi.pushvalue(L, -2);
        rApi.rawset(L, iTable);
        FocLua::Peaks& rPeaks = FocLua::EditPeaks();
        ++sauHandles[uSlot];
        rPeaks.uHandles = sauHandles[uSlot] > rPeaks.uHandles ? sauHandles[uSlot] : rPeaks.uHandles;
    }
    rApi.remove(L, iTable);
}

void FocLuaObjects::PushPlayer(FocLua_State* L, int iPlayer)
{
    if (!GalacticSim::ValidPlayer(iPlayer))
    {
        Api().pushnil(L);
        return;
    }
    const Handle kHandle = { kPlayer, (unsigned int)iPlayer, 0 };
    Push(L, kHandle);
}

void FocLuaObjects::PushOwner(FocLua_State* L, int iOwner)
{
    if (iOwner < 0)
    {
        Api().charge(L, FocLua::kChargePerTagRead * GalacticSim::Players());
        iOwner = Neutral();
    }
    PushPlayer(L, iOwner);
}

void FocLuaObjects::PushPlanet(FocLua_State* L, unsigned int uPlanet)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        Api().pushnil(L);
        return;
    }
    const Handle kHandle = { kPlanet, uPlanet, 0 };
    Push(L, kHandle);
}

void FocLuaObjects::PushObject(FocLua_State* L, unsigned int uObject)
{
    if (uObject >= GalacticSim::Objects())
    {
        Api().pushnil(L);
        return;
    }
    const Handle kHandle = { kObject, uObject, GalacticSim::ObjectAt(uObject).uSerial };
    Push(L, kHandle);
}

void FocLuaObjects::PushType(FocLua_State* L, FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone || uType >= FocDatabase::ObjectCount())
    {
        Api().pushnil(L);
        return;
    }
    const Handle kHandle = { kType, uType, 0 };
    Push(L, kHandle);
}

void FocLuaObjects::PushUpper(FocLua_State* L, const char* pcText)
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

bool FocLuaObjects::Read(FocLua_State* L, int iIndex, Handle* pHandle)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, iIndex) != FOCLUA_TUSERDATA || !rApi.getmetatable(L, iIndex))
    {
        return false;
    }
    rApi.rawgeti(L, -1, 1);
    const bool bHandle = rApi.type(L, -1) == FOCLUA_TNUMBER && rApi.tonumber(L, -1) == kMarker;
    rApi.settop(L, -3);
    if (bHandle)
    {
        *pHandle = *static_cast<const Handle*>(rApi.touserdata(L, iIndex));
    }
    return bHandle;
}

bool FocLuaObjects::Alive(const Handle& kHandle)
{
    return kHandle.uKind < kHandleKinds && sapfnAlive[kHandle.uKind] && sapfnAlive[kHandle.uKind](kHandle);
}

bool FocLuaObjects::Self(FocLua_State* L, unsigned int uKind, Handle* pHandle)
{
    return Read(L, foclua_upvalueindex(1), pHandle) && pHandle->uKind == uKind &&
           (Alive(*pHandle) || FactsOf(*pHandle));
}

void FocLuaObjects::SetFacts(const Facts* pFacts)
{
    if (pFacts)
    {
        skFacts = *pFacts;
    }
    else
    {
        memset(&skFacts, 0, sizeof(skFacts));
    }
}

const FocLuaObjects::Facts* FocLuaObjects::FactsOf(const Handle& kHandle)
{
    const bool bObject = kHandle.uKind == kObject && skFacts.bObject && skFacts.uObject == kHandle.uIndex &&
                         skFacts.uSerial == kHandle.uSerial && kHandle.uIndex < GalacticSim::Objects();
    const bool bPlanet = kHandle.uKind == kPlanet && skFacts.bPlanet && skFacts.uPlanet == kHandle.uIndex;
    return bObject || bPlanet ? &skFacts : 0;
}

int FocLuaObjects::IsValid(FocLua_State* L)
{
    Handle kHandle;
    const bool bHandle = Read(L, foclua_upvalueindex(1), &kHandle);
    Api().pushboolean(L, bHandle && (FactsOf(kHandle) || Alive(kHandle)) ? 1 : 0);
    return 1;
}

int FocLuaObjects::PlayerId(FocDatabase::Object uFaction)
{
    for (unsigned int i = 0; i < FocDatabase::Count(FocDatabase::Factions); ++i)
    {
        if (FocDatabase::At(FocDatabase::Factions, i) == uFaction)
        {
            return (int)i + 1;
        }
    }
    return 0;
}
