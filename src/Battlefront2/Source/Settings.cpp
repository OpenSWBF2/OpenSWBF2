#include <stdio.h>
#include <string.h>

#include "Settings.h"
#include "SettingsStore.h"
#include "SettingsVm.h"
#include "LuaCallbacks_LoadSave.h"
#include "LuaHelper.h"
#include "PlayerProfile.h"
#include "LuaFL/include/lauxlib.h"
#include "RedEngineFL/Util/RedLog.h"

namespace Settings
{

namespace
{

Registry sakRegistries[kMaxRegistries];
int siRegistries = 0;
Entry sakEntries[kMaxEntries];
int siEntries = 0;
Option sakOptions[kMaxOptionTotal];
int siOptions = 0;

void Copy(char* pcOut, size_t uCap, const char* pcIn)
{
    _snprintf(pcOut, uCap - 1, "%s", pcIn ? pcIn : "");
    pcOut[uCap - 1] = '\0';
}

const char* TypeName(Type eType)
{
    return eType == kSlider ? "slider" : eType == kChoice ? "choice" : "switch";
}

bool Reject(const Entry& rEntry, const char* pcLocalId, const char* pcWhy)
{
    LOG(LogLua, Warning, "Settings %s.%.63s rejected: %s", rEntry.acOwner, pcLocalId, pcWhy);
    return false;
}

bool Before(int iA, int iB)
{
    const Registry& rA = sakRegistries[iA];
    const Registry& rB = sakRegistries[iB];
    if (rA.fOrder != rB.fOrder)
    {
        return rA.fOrder < rB.fOrder;
    }
    return strcmp(rA.acName, rB.acName) < 0;
}

void Emit(int iParent, int* piOut, int iCap, int& riCount)
{
    int aiKids[kMaxRegistries];
    int iKids = 0;
    for (int i = 0; i < siRegistries; ++i)
    {
        if (sakRegistries[i].iParent != iParent)
        {
            continue;
        }
        int j = iKids++;
        while (j > 0 && Before(i, aiKids[j - 1]))
        {
            aiKids[j] = aiKids[j - 1];
            --j;
        }
        aiKids[j] = i;
    }
    for (int i = 0; i < iKids; ++i)
    {
        if (riCount < iCap)
        {
            piOut[riCount++] = aiKids[i];
        }
        Emit(aiKids[i], piOut, iCap, riCount);
    }
}

}

bool ValidName(const char* pcName, bool bDots)
{
    if (!pcName)
    {
        return false;
    }
    const size_t uLength = strlen(pcName);
    if (uLength < 1 || uLength >= (size_t)kIdChars)
    {
        return false;
    }
    bool bAfterDot = true;
    for (size_t i = 0; i < uLength; ++i)
    {
        const char c = pcName[i];
        if (c == '.')
        {
            if (!bDots || bAfterDot)
            {
                return false;
            }
            bAfterDot = true;
            continue;
        }
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
        {
            return false;
        }
        bAfterDot = false;
    }
    return !bAfterDot;
}

int CreateRegistry(const char* pcOwner, const char* pcName, const char* pcLabel, float fOrder)
{
    if (!ValidName(pcName, true))
    {
        LOG(LogLua, Warning, "Settings registry %.63s from %s refused: the name must be [A-Za-z0-9_] parts joined by dots",
            pcName ? pcName : "(none)", pcOwner);
        return -1;
    }
    const int iTaken = FindRegistry(pcName);
    if (iTaken >= 0)
    {
        LOG(LogLua, Warning, "Settings registry %s already owned by %s, CreateRegistry from %s refused", pcName,
            sakRegistries[iTaken].acOwner, pcOwner);
        return -1;
    }
    int iParent = -1;
    const char* pcDot = strrchr(pcName, '.');
    if (pcDot)
    {
        char acParent[kIdChars];
        Copy(acParent, (size_t)(pcDot - pcName) + 1, pcName);
        iParent = FindRegistry(acParent);
        if (iParent < 0)
        {
            LOG(LogLua, Warning, "Settings registry %s from %s refused: its parent %s does not exist", pcName, pcOwner,
                acParent);
            return -1;
        }
    }
    if (siRegistries == kMaxRegistries)
    {
        LOG(LogLua, Warning, "Settings registry %s from %s refused: more than %d registries", pcName, pcOwner,
            kMaxRegistries);
        return -1;
    }
    Registry& rRegistry = sakRegistries[siRegistries];
    Copy(rRegistry.acName, sizeof(rRegistry.acName), pcName);
    Copy(rRegistry.acOwner, sizeof(rRegistry.acOwner), pcOwner);
    Copy(rRegistry.acLabel, sizeof(rRegistry.acLabel), pcLabel);
    rRegistry.fOrder = fOrder;
    rRegistry.iParent = iParent;
    rRegistry.iDepth = iParent >= 0 ? sakRegistries[iParent].iDepth + 1 : 0;
    return siRegistries++;
}

int FindRegistry(const char* pcName)
{
    if (!pcName)
    {
        return -1;
    }
    for (int i = 0; i < siRegistries; ++i)
    {
        if (strcmp(sakRegistries[i].acName, pcName) == 0)
        {
            return i;
        }
    }
    return -1;
}

int RegistryCount()
{
    return siRegistries;
}

const Registry& RegistryAt(int i)
{
    return sakRegistries[i];
}

int OrderedRegistries(int* piOut, int iCap)
{
    int iCount = 0;
    Emit(-1, piOut, iCap, iCount);
    return iCount;
}

bool AddEntry(const char* pcRegistry, const char* pcLocalId, Entry& rEntry, const Option* pkOptions,
              int iOptionCount)
{
    char acWhy[160];
    if (strlen(rEntry.acOwner) + 1 + strlen(pcLocalId) >= (size_t)kIdChars)
    {
        return Reject(rEntry, pcLocalId, "the id is too long with the owner prefix");
    }
    rEntry.iRegistry = FindRegistry(pcRegistry);
    if (rEntry.iRegistry < 0)
    {
        LOG(LogLua, Warning, "Settings %s.%s skipped: registry %.63s does not exist", rEntry.acOwner, pcLocalId,
            pcRegistry);
        return false;
    }
    char acId[kIdChars];
    _snprintf(acId, sizeof(acId) - 1, "%s.%s", rEntry.acOwner, pcLocalId);
    acId[sizeof(acId) - 1] = '\0';
    if (Find(acId) >= 0)
    {
        return Reject(rEntry, pcLocalId, "the id is already declared");
    }
    rEntry.iBinding = -1;
    rEntry.iModRow = -1;
    rEntry.bConditionLogged = false;
    if (strcmp(rEntry.acOwner, "Core") == 0)
    {
        rEntry.iBinding = SettingsStore::FindBinding(rEntry.eStore, rEntry.acKey);
        if (rEntry.iBinding < 0)
        {
            _snprintf(acWhy, sizeof(acWhy) - 1, "key %s is not a %s key in the retail binding table", rEntry.acKey,
                      rEntry.eStore == kLocal ? "local" : "profile");
            acWhy[sizeof(acWhy) - 1] = '\0';
            return Reject(rEntry, pcLocalId, acWhy);
        }
        const SettingsStore::Binding& rBound = SettingsStore::BindingAt(rEntry.iBinding);
        if (rBound.eType != rEntry.eType)
        {
            _snprintf(acWhy, sizeof(acWhy) - 1, "type %s does not match the binding type %s", TypeName(rEntry.eType),
                      TypeName(rBound.eType));
            acWhy[sizeof(acWhy) - 1] = '\0';
            return Reject(rEntry, pcLocalId, acWhy);
        }
        if (rBound.fMax > rBound.fMin && (rEntry.fMin != rBound.fMin || rEntry.fMax != rBound.fMax))
        {
            _snprintf(acWhy, sizeof(acWhy) - 1, "range %g..%g does not match the engine range %g..%g",
                      (double)rEntry.fMin, (double)rEntry.fMax, (double)rBound.fMin, (double)rBound.fMax);
            acWhy[sizeof(acWhy) - 1] = '\0';
            return Reject(rEntry, pcLocalId, acWhy);
        }
    }
    if (siEntries == kMaxEntries)
    {
        return Reject(rEntry, pcLocalId, "too many settings");
    }
    if (iOptionCount > kMaxOptionTotal - siOptions)
    {
        return Reject(rEntry, pcLocalId, "too many choice options in total");
    }
    if (rEntry.iBinding < 0)
    {
        rEntry.iModRow = SettingsStore::AddModRow(rEntry, siEntries, pkOptions, iOptionCount);
        if (rEntry.iModRow < 0)
        {
            return false;
        }
    }
    Copy(rEntry.acId, sizeof(rEntry.acId), acId);
    rEntry.iFirstOption = siOptions;
    rEntry.iOptionCount = iOptionCount;
    for (int i = 0; i < iOptionCount; ++i)
    {
        sakOptions[siOptions++] = pkOptions[i];
    }
    rEntry.fInitial = rEntry.fDefault;
    rEntry.kState.bVisible = true;
    rEntry.kState.bEnabled = true;
    rEntry.kState.acDisabledReason[0] = '\0';
    rEntry.kState.acHiddenReason[0] = '\0';
    sakEntries[siEntries++] = rEntry;
    return true;
}

int Find(const char* pcId)
{
    if (!pcId)
    {
        return -1;
    }
    for (int i = 0; i < siEntries; ++i)
    {
        if (strcmp(sakEntries[i].acId, pcId) == 0)
        {
            return i;
        }
    }
    return -1;
}

Checkpoint Mark()
{
    Checkpoint kMark = { siRegistries, siEntries, siOptions, SettingsStore::ModRowCount() };
    return kMark;
}

void RollBack(const Checkpoint& rMark)
{
    siRegistries = rMark.iRegistries;
    siEntries = rMark.iEntries;
    siOptions = rMark.iOptions;
    SettingsStore::TruncateModRows(rMark.iRows);
}

int Count()
{
    return siEntries;
}

const Entry& At(int i)
{
    return sakEntries[i];
}

const Option& OptionAt(int i)
{
    return sakOptions[i];
}

bool GetValue(int i, float& fValue)
{
    if (i < 0 || i >= siEntries)
    {
        return false;
    }
    if (sakEntries[i].iBinding < 0)
    {
        if (sakEntries[i].iModRow < 0)
        {
            return false;
        }
        fValue = SettingsStore::ModRowValue(sakEntries[i].iModRow);
        return true;
    }
    const SettingsStore::Binding& rBinding = SettingsStore::BindingAt(sakEntries[i].iBinding);
    if (!rBinding.pfnGet)
    {
        return false;
    }
    fValue = rBinding.pfnGet();
    return true;
}

float GetFloat(int i)
{
    float fValue = 0.0f;
    GetValue(i, fValue);
    return fValue;
}

int GetInt(int i)
{
    return (int)GetFloat(i);
}

bool GetBool(int i)
{
    return GetFloat(i) != 0.0f;
}

namespace
{

float safStaged[kMaxEntries];
bool sabStaged[kMaxEntries];

bool InRegistry(int iEntry, int iRegistry)
{
    for (int i = sakEntries[iEntry].iRegistry; i >= 0; i = sakRegistries[i].iParent)
    {
        if (i == iRegistry)
        {
            return true;
        }
    }
    return false;
}

bool IsCore(int iRegistry)
{
    return strcmp(sakRegistries[iRegistry].acOwner, "Core") == 0;
}

bool IsVideo(int iRegistry)
{
    int iRoot = iRegistry;
    while (sakRegistries[iRoot].iParent >= 0)
    {
        iRoot = sakRegistries[iRoot].iParent;
    }
    return IsCore(iRoot) && strcmp(sakRegistries[iRoot].acName, "Video") == 0;
}

int TrackedRegistry(const char* pcFunc, const char* pcRegistry)
{
    const int iRegistry = FindRegistry(pcRegistry);
    if (iRegistry < 0)
    {
        LOG(LogLua, Warning, "Settings.%s refused: registry %.63s does not exist", pcFunc,
            pcRegistry ? pcRegistry : "(none)");
    }
    return iRegistry;
}

void Snapshot(int iRegistry)
{
    for (int i = 0; i < siEntries; ++i)
    {
        if (InRegistry(i, iRegistry))
        {
            float fValue;
            if (GetValue(i, fValue))
            {
                sakEntries[i].fInitial = fValue;
            }
        }
    }
}

void Evaluate(int iEntry)
{
    Entry& rEntry = sakEntries[iEntry];
    if (rEntry.iEnabledRef == LUA_NOREF && rEntry.iVisibleRef == LUA_NOREF)
    {
        return;
    }
    bool bVisible = true;
    bool bEnabled = true;
    bool bFailed = false;
    const bool bLog = !rEntry.bConditionLogged;
    if (rEntry.iVisibleRef != LUA_NOREF && !SettingsVm::RunCondition(rEntry.iVisibleRef, rEntry.acId, bLog, bVisible))
    {
        bFailed = true;
        bVisible = true;
    }
    if (!bFailed && rEntry.iEnabledRef != LUA_NOREF &&
        !SettingsVm::RunCondition(rEntry.iEnabledRef, rEntry.acId, bLog, bEnabled))
    {
        bFailed = true;
    }
    rEntry.bConditionLogged = rEntry.bConditionLogged || bFailed;
    rEntry.kState.bVisible = bVisible;
    rEntry.kState.bEnabled = bEnabled && !bFailed;
    const char* pcReason = "";
    if (bFailed)
    {
        pcReason = "Unavailable: this setting's script failed. See the log.";
    }
    else if (!bEnabled)
    {
        pcReason = rEntry.acReason[0] ? rEntry.acReason : "Not available right now.";
    }
    Copy(rEntry.kState.acDisabledReason, sizeof(rEntry.kState.acDisabledReason), pcReason);
}

bool DependsOn(const Entry& rEntry, const char* pcId)
{
    for (int i = 0; i < rEntry.iDependsCount; ++i)
    {
        const char* pcDep = rEntry.aacDependsOn[i];
        if (strchr(pcDep, '.'))
        {
            if (strcmp(pcDep, pcId) == 0)
            {
                return true;
            }
            continue;
        }
        const size_t uOwner = strlen(rEntry.acOwner);
        if (strncmp(pcId, rEntry.acOwner, uOwner) == 0 && pcId[uOwner] == '.' && strcmp(pcId + uOwner + 1, pcDep) == 0)
        {
            return true;
        }
    }
    return false;
}

void EvaluateDependants(const Change* pkChanges, int iCount)
{
    for (int i = 0; i < siEntries; ++i)
    {
        for (int j = 0; j < iCount; ++j)
        {
            if (DependsOn(sakEntries[i], sakEntries[pkChanges[j].iEntry].acId))
            {
                Evaluate(i);
                break;
            }
        }
    }
}

void EvaluateRegistry(int iRegistry)
{
    for (int i = 0; i < siEntries; ++i)
    {
        if (InRegistry(i, iRegistry))
        {
            Evaluate(i);
        }
    }
}

void RestoreModRows(int iRegistry)
{
    for (int i = 0; i < siEntries; ++i)
    {
        if (sakEntries[i].iModRow >= 0 && InRegistry(i, iRegistry))
        {
            SettingsStore::SetModRow(sakEntries[i].iModRow, sakEntries[i].fInitial);
        }
    }
}

int ChangedModRows(int iRegistry, int* piRows)
{
    int iCount = 0;
    for (int i = 0; i < siEntries; ++i)
    {
        const Entry& rEntry = sakEntries[i];
        if (rEntry.iModRow >= 0 && InRegistry(i, iRegistry) && SettingsStore::ModRowUnsaved(rEntry.iModRow))
        {
            piRows[iCount++] = rEntry.iModRow;
        }
    }
    return iCount;
}

}

const char* CheckValue(const Entry& rEntry, float fValue)
{
    if (fValue != fValue)
    {
        return "the value is not a number";
    }
    if (rEntry.eType == kSwitch)
    {
        return fValue == 0.0f || fValue == 1.0f ? 0 : "a switch takes true or false";
    }
    if (rEntry.eType == kSlider)
    {
        return fValue >= rEntry.fMin && fValue <= rEntry.fMax ? 0 : "the value is outside min..max";
    }
    if (rEntry.iOptionCount == 0)
    {
        return fValue == (float)(int)fValue ? 0 : "a provider choice takes a whole number";
    }
    for (int i = 0; i < rEntry.iOptionCount; ++i)
    {
        if (sakOptions[rEntry.iFirstOption + i].fValue == fValue)
        {
            return 0;
        }
    }
    return "the value is not one of the options";
}

bool SetBatch(const Change* pkChanges, int iCount, bool bDefaults)
{
    bool abGroups[SettingsStore::kGroupCount];
    memset(abGroups, 0, sizeof(abGroups));
    for (int i = 0; i < iCount; ++i)
    {
        const Entry& rEntry = sakEntries[pkChanges[i].iEntry];
        const char* pcWhy = rEntry.iBinding >= 0 ? 0 : CheckValue(rEntry, pkChanges[i].fValue);
        if (!pcWhy && rEntry.iBinding < 0 && rEntry.iModRow < 0)
        {
            pcWhy = "the setting has no store yet";
        }
        if (!pcWhy && rEntry.iBinding < 0)
        {
            continue;
        }
        const int iGroup = rEntry.iBinding >= 0 ? SettingsStore::BindingAt(rEntry.iBinding).iGroup : 0;
        if (!pcWhy && !SettingsStore::GroupAt(iGroup).pfnCommit)
        {
            pcWhy = "its commit group has no writer yet";
        }
        if (pcWhy)
        {
            LOG(LogLua, Warning, "Settings.Set refused %s: %s", rEntry.acId, pcWhy);
            return false;
        }
        abGroups[iGroup] = true;
        const int iAlso = SettingsStore::GroupAt(iGroup).eAlso;
        if (iAlso != SettingsStore::kGroupNone)
        {
            abGroups[iAlso] = true;
        }
    }
    memset(sabStaged, 0, sizeof(sabStaged));
    for (int i = 0; i < iCount; ++i)
    {
        const int iBinding = sakEntries[pkChanges[i].iEntry].iBinding;
        if (iBinding < 0)
        {
            continue;
        }
        safStaged[iBinding] = pkChanges[i].fValue;
        sabStaged[iBinding] = true;
    }
    bool bOk = true;
    for (int i = 0; i < SettingsStore::kGroupCount; ++i)
    {
        if (abGroups[i])
        {
            bOk = SettingsStore::GroupAt(i).pfnCommit(safStaged, sabStaged, bDefaults) && bOk;
        }
    }
    for (int i = 0; i < iCount; ++i)
    {
        const int iRow = sakEntries[pkChanges[i].iEntry].iModRow;
        if (iRow >= 0)
        {
            SettingsStore::SetModRow(iRow, pkChanges[i].fValue);
        }
    }
    EvaluateDependants(pkChanges, iCount);
    return bOk;
}

void Begin(const char* pcRegistry, bool bModsOnly)
{
    const int iRegistry = TrackedRegistry("Begin", pcRegistry);
    if (iRegistry < 0)
    {
        return;
    }
    if (!bModsOnly && IsCore(iRegistry))
    {
        Lua_Callbacks::MarkProfileForCancel();
        if (IsVideo(iRegistry))
        {
            PlayerProfile::MarkDisplay();
        }
    }
    Snapshot(iRegistry);
    EvaluateRegistry(iRegistry);
}

void Cancel(const char* pcRegistry, bool bModsOnly)
{
    const int iRegistry = TrackedRegistry("Cancel", pcRegistry);
    if (iRegistry < 0)
    {
        return;
    }
    if (!bModsOnly && IsCore(iRegistry))
    {
        Lua_Callbacks::ReloadProfileForCancel();
        if (IsVideo(iRegistry))
        {
            PlayerProfile::RestoreDisplay();
        }
    }
    RestoreModRows(iRegistry);
    EvaluateRegistry(iRegistry);
}

unsigned int Apply(const char* pcRegistry, bool bModsOnly)
{
    const int iRegistry = TrackedRegistry("Apply", pcRegistry);
    if (iRegistry < 0)
    {
        return 0;
    }
    unsigned int uResult = 0;
    if (!bModsOnly && IsCore(iRegistry) && IsVideo(iRegistry))
    {
        uResult = PlayerProfile::SaveDisplay();
    }
    static int saiRows[kMaxEntries];
    const int iRows = ChangedModRows(iRegistry, saiRows);
    if (iRows)
    {
        SettingsStore::SaveModRows(saiRows, iRows);
    }
    Snapshot(iRegistry);
    return uResult;
}

}

namespace Lua_Callbacks
{

namespace
{

const int kLoggedIds = 64;
unsigned int sauLoggedIds[kLoggedIds];
int siLoggedIds = 0;

void LogOnce(const char* pcFunc, const char* pcId, const char* pcWhy)
{
    unsigned int uHash = 2166136261u;
    for (const char* pc = pcId; *pc; ++pc)
    {
        uHash = (uHash ^ (unsigned char)*pc) * 16777619u;
    }
    for (int i = 0; i < siLoggedIds; ++i)
    {
        if (sauLoggedIds[i] == uHash)
        {
            return;
        }
    }
    if (siLoggedIds < kLoggedIds)
    {
        sauLoggedIds[siLoggedIds++] = uHash;
        LOG(LogLua, Warning, "Settings.%s: %.63s %s", pcFunc, pcId, pcWhy);
    }
}

void PushField(lua_State* L, const char* pcKey, float fValue)
{
    lua_pushstring(L, pcKey);
    lua_pushnumber(L, fValue);
    lua_settable(L, -3);
}

void PushField(lua_State* L, const char* pcKey, const char* pcValue)
{
    lua_pushstring(L, pcKey);
    lua_pushstring(L, pcValue);
    lua_settable(L, -3);
}

void PushFlag(lua_State* L, const char* pcKey, bool bValue)
{
    lua_pushstring(L, pcKey);
    lua_pushboolean(L, bValue);
    lua_settable(L, -3);
}

void PushValue(lua_State* L, const Settings::Entry& rEntry, float fValue)
{
    if (rEntry.eType == Settings::kSwitch)
    {
        lua_pushboolean(L, fValue != 0.0f);
    }
    else
    {
        lua_pushnumber(L, fValue);
    }
}

void PushProvided(void* pContext, int iIndex, const unsigned short* pusLabel, int iData)
{
    lua_State* L = (lua_State*)pContext;
    size_t uLength = 0;
    while (pusLabel && pusLabel[uLength] && uLength < 255)
    {
        ++uLength;
    }
    lua_newtable(L);
    PushField(L, "value", (float)iData);
    lua_pushstring(L, "ulabel");
    lua_pushlstring(L, (const char*)pusLabel, uLength * 2);
    lua_pushlstring(L, "\0\0", 2);
    lua_concat(L, 2);
    lua_settable(L, -3);
    lua_rawseti(L, -2, iIndex);
}

bool ReadChange(lua_State* L, int iId, int iValue, Settings::Change& rChange)
{
    const char* pcId = LuaHelper::CheckedString(L, iId);
    if (!pcId)
    {
        LOG(LogLua, Warning, "Settings.Set refused: the id must be a string");
        return false;
    }
    rChange.iEntry = Settings::Find(pcId);
    if (rChange.iEntry < 0)
    {
        LogOnce("Set", pcId, "is not a setting");
        return false;
    }
    const Settings::Entry& rEntry = Settings::At(rChange.iEntry);
    const int iType = lua_type(L, iValue);
    if (rEntry.eType == Settings::kSwitch ? iType != LUA_TBOOLEAN : iType != LUA_TNUMBER)
    {
        LOG(LogLua, Warning, "Settings.Set refused %s: expected a %s", rEntry.acId,
            rEntry.eType == Settings::kSwitch ? "boolean" : "number");
        return false;
    }
    rChange.fValue = iType == LUA_TBOOLEAN ? (lua_toboolean(L, iValue) ? 1.0f : 0.0f) : (float)lua_tonumber(L, iValue);
    return true;
}

bool ReadDefaults(lua_State* L, int iOpts)
{
    if (lua_type(L, iOpts) != LUA_TTABLE)
    {
        return false;
    }
    lua_pushstring(L, "defaults");
    lua_gettable(L, iOpts);
    const bool bDefaults = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return bDefaults;
}

int Settings_Get(lua_State* L)
{
    const char* pcId = LuaHelper::CheckedString(L, 1);
    const int i = pcId ? Settings::Find(pcId) : -1;
    float fValue;
    if (i < 0 || !Settings::GetValue(i, fValue))
    {
        LogOnce("Get", pcId ? pcId : "(id)", i < 0 ? "is not a setting" : "has no store yet");
        lua_pushnil(L);
        return 1;
    }
    PushValue(L, Settings::At(i), fValue);
    return 1;
}

int Settings_Set(lua_State* L)
{
    static Settings::Change sakChanges[Settings::kMaxEntries];
    int iCount = 0;
    bool bOk = true;
    bool bDefaults = false;
    if (lua_type(L, 1) == LUA_TTABLE)
    {
        bDefaults = ReadDefaults(L, 2);
        lua_pushnil(L);
        while (bOk && lua_next(L, 1) != 0)
        {
            if (iCount == Settings::kMaxEntries)
            {
                LOG(LogLua, Warning, "Settings.Set refused: more than %d values", Settings::kMaxEntries);
                bOk = false;
            }
            else
            {
                const int iTop = lua_gettop(L);
                bOk = ReadChange(L, iTop - 1, iTop, sakChanges[iCount++]);
            }
            lua_pop(L, bOk ? 1 : 2);
        }
    }
    else
    {
        bDefaults = ReadDefaults(L, 3);
        bOk = ReadChange(L, 1, 2, sakChanges[0]);
        iCount = 1;
    }
    lua_pushboolean(L, bOk && Settings::SetBatch(sakChanges, iCount, bDefaults));
    return 1;
}

int Settings_List(lua_State* L)
{
    const char* pcRegistry = LuaHelper::CheckedString(L, 1);
    const int iRegistry = Settings::FindRegistry(pcRegistry);
    if (iRegistry < 0)
    {
        LOG(LogLua, Warning, "Settings.List: registry %.63s does not exist", pcRegistry ? pcRegistry : "(none)");
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    int iRow = 0;
    for (int i = 0; i < Settings::Count(); ++i)
    {
        const Settings::Entry& rEntry = Settings::At(i);
        if (rEntry.iRegistry != iRegistry)
        {
            continue;
        }
        lua_newtable(L);
        PushField(L, "id", rEntry.acId);
        PushField(L, "owner", rEntry.acOwner);
        PushField(L, "label", rEntry.acLabel);
        PushField(L, "type", rEntry.eType == Settings::kSlider   ? "slider"
                             : rEntry.eType == Settings::kChoice ? "choice"
                                                                 : "switch");
        PushField(L, "min", rEntry.fMin);
        PushField(L, "max", rEntry.fMax);
        PushField(L, "step", rEntry.fStep);
        PushField(L, "suffix", rEntry.acSuffix);
        float fValue;
        if (Settings::GetValue(i, fValue))
        {
            lua_pushstring(L, "value");
            PushValue(L, rEntry, fValue);
            lua_settable(L, -3);
        }
        lua_pushstring(L, "default");
        PushValue(L, rEntry, rEntry.fDefault);
        lua_settable(L, -3);
        PushFlag(L, "visible", rEntry.kState.bVisible);
        PushFlag(L, "enabled", rEntry.kState.bEnabled);
        PushField(L, "reason", rEntry.kState.acDisabledReason);
        if (rEntry.acProvider[0])
        {
            PushField(L, "provider", rEntry.acProvider);
            lua_pushstring(L, "poptions");
            lua_newtable(L);
            SettingsStore::ProviderOptions(rEntry.acProvider, PushProvided, L);
            lua_settable(L, -3);
        }
        if (rEntry.iOptionCount)
        {
            lua_pushstring(L, "options");
            lua_newtable(L);
            for (int j = 0; j < rEntry.iOptionCount; ++j)
            {
                const Settings::Option& rOption = Settings::OptionAt(rEntry.iFirstOption + j);
                lua_newtable(L);
                PushField(L, "value", rOption.fValue);
                PushField(L, "label", rOption.acLabel);
                lua_rawseti(L, -2, j + 1);
            }
            lua_settable(L, -3);
        }
        lua_rawseti(L, -2, ++iRow);
    }
    return 1;
}

int Settings_Registries(lua_State* L)
{
    int aiOrder[Settings::kMaxRegistries];
    const int iCount = Settings::OrderedRegistries(aiOrder, Settings::kMaxRegistries);
    lua_newtable(L);
    for (int i = 0; i < iCount; ++i)
    {
        const Settings::Registry& rRegistry = Settings::RegistryAt(aiOrder[i]);
        lua_newtable(L);
        PushField(L, "name", rRegistry.acName);
        PushField(L, "label", rRegistry.acLabel);
        PushField(L, "owner", rRegistry.acOwner);
        PushField(L, "depth", (float)rRegistry.iDepth);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

int Settings_Handle(lua_State* L)
{
    const char* pcId = LuaHelper::CheckedString(L, 1);
    const int i = pcId ? Settings::Find(pcId) : -1;
    if (i < 0)
    {
        LogOnce("Handle", pcId ? pcId : "(id)", "is not a setting");
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, (float)i);
    return 1;
}

int Settings_GetByHandle(lua_State* L)
{
    const int i = lua_type(L, 1) == LUA_TNUMBER ? (int)lua_tonumber(L, 1) : -1;
    float fValue;
    if (i < 0 || i >= Settings::Count() || !Settings::GetValue(i, fValue))
    {
        lua_pushnil(L);
        return 1;
    }
    PushValue(L, Settings::At(i), fValue);
    return 1;
}

int Settings_Begin(lua_State* L)
{
    Settings::Begin(LuaHelper::CheckedString(L, 1), lua_toboolean(L, 2) != 0);
    return 0;
}

int Settings_Cancel(lua_State* L)
{
    Settings::Cancel(LuaHelper::CheckedString(L, 1), lua_toboolean(L, 2) != 0);
    return 0;
}

int Settings_Apply(lua_State* L)
{
    lua_pushnumber(L, (float)Settings::Apply(LuaHelper::CheckedString(L, 1), lua_toboolean(L, 2) != 0));
    return 1;
}

const luaL_reg sakSettingsApi[] =
{
    { "Get", Settings_Get },
    { "Set", Settings_Set },
    { "List", Settings_List },
    { "Registries", Settings_Registries },
    { "Handle", Settings_Handle },
    { "GetByHandle", Settings_GetByHandle },
    { "Begin", Settings_Begin },
    { "Cancel", Settings_Cancel },
    { "Apply", Settings_Apply },
    { 0, 0 },
};

}

void InitSettings()
{
    luaL_openlib(LuaHelper::mState, "Settings", sakSettingsApi, 0);
    lua_pop(LuaHelper::mState, 1);
    for (int i = 0; i < SettingsStore::BindingCount(); ++i)
    {
        const SettingsStore::Binding& rBinding = SettingsStore::BindingAt(i);
        if (!SettingsStore::GroupAt(rBinding.iGroup).pfnCommit)
        {
            LOG(LogLua, Error, "Settings Core.%s has no commit function", rBinding.pcKey);
        }
    }
}

}
