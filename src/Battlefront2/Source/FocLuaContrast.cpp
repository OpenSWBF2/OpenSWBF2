#include "FocLuaContrast.h"

#include "FocLua.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticAutoResolve.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char kScript[] = "Data\\Scripts\\Library\\PGAICommands.lua";

const size_t kChargePerName = GalacticAutoResolve::kMaxContrast + GalacticAutoResolve::kMaxCategories;

struct Reading
{
    bool bEnemyList;
};

int SetDefinitionLoad(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.pushstring(L, "PlanDefinitionLoad");
    rApi.pushboolean(L, 1);
    rApi.settable(L, FOCLUA_GLOBALSINDEX);
    return 0;
}

bool ArrayLength(FocLua_State* L, int iTable, int* piLength)
{
    const FocLuaApi& rApi = FocLua::Api();
    int iKeys = 0;
    bool bNumbers = true;
    rApi.pushnil(L);
    while (rApi.next(L, iTable))
    {
        bNumbers = bNumbers && rApi.type(L, -2) == FOCLUA_TNUMBER;
        ++iKeys;
        rApi.settop(L, -2);
    }
    if (!bNumbers)
    {
        return false;
    }
    rApi.charge(L, (size_t)iKeys);
    for (int i = 1; i <= iKeys; ++i)
    {
        rApi.rawgeti(L, iTable, i);
        const bool bHole = rApi.type(L, -1) == FOCLUA_TNIL;
        rApi.settop(L, -2);
        if (bHole)
        {
            return false;
        }
    }
    *piLength = iKeys;
    return true;
}

bool IsText(FocLua_State* L, int iIndex)
{
    const FocLuaApi& rApi = FocLua::Api();
    const int iType = rApi.type(L, iIndex);
    rApi.charge(L, iType == FOCLUA_TSTRING ? rApi.strlen(L, iIndex) + kChargePerName : kChargePerName);
    return iType == FOCLUA_TSTRING || iType == FOCLUA_TNUMBER;
}

void ReadNames(FocLua_State* L, const char* pcEnemy, int iList, const char* pcField, bool bType)
{
    const FocLuaApi& rApi = FocLua::Api();
    const int iTop = rApi.gettop(L);
    rApi.pushstring(L, pcField);
    rApi.rawget(L, iList);
    const int iNames = rApi.gettop(L);
    for (int i = 1; rApi.type(L, iNames) == FOCLUA_TTABLE; ++i)
    {
        rApi.rawgeti(L, iNames, i);
        const int iEntry = rApi.gettop(L);
        if (rApi.type(L, iEntry) != FOCLUA_TTABLE)
        {
            break;
        }
        rApi.rawgeti(L, iEntry, 1);
        rApi.rawgeti(L, iEntry, 2);
        if (IsText(L, iEntry + 1))
        {
            const FocLua_Number dWeight = rApi.type(L, iEntry + 2) == FOCLUA_TNUMBER ? rApi.tonumber(L, iEntry + 2) : 0;
            GalacticAutoResolve::AddContrast(pcEnemy, bType, rApi.tostring(L, iEntry + 1), dWeight);
        }
        rApi.settop(L, iNames);
    }
    rApi.settop(L, iTop);
}

int ReadContrast(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    Reading& rReading = *static_cast<Reading*>(FocLua::HostData());
    rApi.settop(L, 0);
    rApi.pushstring(L, "EnemyContrastTypes");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    rApi.pushstring(L, "FriendlyContrastTypes");
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    int iEnemies = 0;
    if (rApi.type(L, 1) == FOCLUA_TNIL || (rApi.type(L, 1) == FOCLUA_TBOOLEAN && !rApi.toboolean(L, 1)))
    {
        rReading.bEnemyList = true;
        return 0;
    }
    if (rApi.type(L, 1) != FOCLUA_TTABLE || !ArrayLength(L, 1, &iEnemies))
    {
        return 0;
    }
    rReading.bEnemyList = true;
    const bool bFriends = rApi.type(L, 2) == FOCLUA_TTABLE;
    for (int i = 1; i <= iEnemies && bFriends; ++i)
    {
        rApi.rawgeti(L, 1, i);
        rApi.rawgeti(L, 2, i);
        const bool bList = rApi.type(L, 4) != FOCLUA_TNIL && !(rApi.type(L, 4) == FOCLUA_TBOOLEAN && !rApi.toboolean(L, 4));
        if (IsText(L, 3) && bList)
        {
            const char* const pcEnemy = rApi.tostring(L, 3);
            if (GalacticAutoResolve::AddContrast(pcEnemy, false, 0, 0.0) && rApi.type(L, 4) == FOCLUA_TTABLE)
            {
                ReadNames(L, pcEnemy, 4, "types", true);
                ReadNames(L, pcEnemy, 4, "kinds", false);
            }
        }
        rApi.settop(L, 2);
    }
    return 0;
}

void Finish()
{
    GalacticAutoResolve::FreezeContrast();
    GalacticAutoResolve::LogContrast();
}
}

bool FocLuaContrast::Load()
{
    GalacticAutoResolve::BeginContrast();
    size_t uSize = 0;
    void* const pData = FocVfs::Read(kScript, &uSize);
    if (!pData)
    {
        LOG(LogEaw, Error, "galactic contrast: %s was not found", kScript);
        Finish();
        return false;
    }
    const int iInstance = FocLua::NewInstance(kScript, FocLua::kKindLibrary, "Data\\Scripts\\Library\\");
    if (!iInstance)
    {
        FocVfs::Free(pData);
        LOG(LogEaw, Error, "galactic contrast: no FoC Lua instance for %s", kScript);
        Finish();
        return false;
    }
    const FocLua::Result kRun = FocLua::RunChunk(iInstance, kScript, pData, uSize);
    FocVfs::Free(pData);
    bool bOk = kRun.bCompiled && kRun.iStatus == 0;
    if (!bOk)
    {
        LOG(LogEaw, Error, "galactic contrast: %s did not run (status %d%s%s)", kScript, kRun.iStatus,
            kRun.bRefused ? ", refused" : "", kRun.bBudget ? ", budget" : "");
    }
    FocLua_State* const L = FocLua::State(iInstance);
    if (bOk && FocLua::Api().cpcall(L, SetDefinitionLoad, 0) != 0)
    {
        LOG(LogEaw, Error, "galactic contrast: PlanDefinitionLoad could not be set");
        bOk = false;
    }
    if (bOk)
    {
        const FocLua::Result kDefs = FocLua::CallGlobal(iInstance, "Base_Definitions");
        bOk = !kDefs.bMissing && kDefs.iStatus == 0;
        if (!bOk)
        {
            LOG(LogEaw, Error, "galactic contrast: Base_Definitions %s (status %d%s)",
                kDefs.bMissing ? "is missing" : "failed", kDefs.iStatus, kDefs.bBudget ? ", budget" : "");
        }
    }
    Reading kReading = {};
    if (bOk)
    {
        const int iStatus = FocLua::ReadHost(iInstance, "contrast lists", ReadContrast, &kReading).iStatus;
        if (iStatus != 0 || !kReading.bEnemyList)
        {
            LOG(LogEaw, Error, "galactic contrast: EnemyContrastTypes is not a list (status %d)", iStatus);
            bOk = false;
        }
    }
    FocLua::CloseInstance(iInstance);
    Finish();
    return bOk;
}
