#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "SettingsVm.h"
#include "GameMemory.h"
#include "Mods.h"
#include "Settings.h"
#include "SettingsStore.h"
#include "pcCrash.h"
#include "LuaFL/include/lualib.h"
#include "LuaFL/include/lauxlib.h"
#include "LuaFL/src/lmem.h"
#include "LuaFL/src/lstate.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Util/RedLog.h"

namespace SettingsVm
{

namespace
{

const unsigned int kSettingsVmBudget = 0x90000u;
const unsigned int kChunkCap = 0x40000;

bool sbOpening = false;
global_State* sVmGlobal = 0;
lua_State* sState = 0;
unsigned int suUsed = 0;
const char* spcOwner = 0;
int siRejected = 0;

int Panic(lua_State* L)
{
    static char sacMessage[260];
    const char* pcMessage = lua_gettop(L) >= 1 && lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : 0;
    _snprintf(sacMessage, sizeof(sacMessage) - 1, "Settings VM panic: %.200s", pcMessage ? pcMessage : "no message");
    sacMessage[sizeof(sacMessage) - 1] = '\0';
    LOG(LogLua, Error, "%s", sacMessage);
    pcCrash::FatalMessageExit(sacMessage);
    return 0;
}

int Field(lua_State* L, const char* pcKey)
{
    lua_pushstring(L, pcKey);
    lua_rawget(L, 1);
    return lua_type(L, -1);
}

const char* ReadString(lua_State* L, const char* pcKey, char* pcOut, size_t uCap, bool bRequired)
{
    pcOut[0] = '\0';
    const int iType = Field(L, pcKey);
    const char* pcWhy = 0;
    if (iType == LUA_TNIL)
    {
        pcWhy = bRequired ? "is missing" : 0;
    }
    else if (iType != LUA_TSTRING)
    {
        pcWhy = "must be a string";
    }
    else
    {
        const char* pcValue = lua_tostring(L, -1);
        const size_t uLength = lua_strlen(L, -1);
        if (!pcValue || strlen(pcValue) != uLength)
        {
            pcWhy = "contains a NUL byte";
        }
        else if (uLength >= uCap)
        {
            pcWhy = "is too long";
        }
        else
        {
            memcpy(pcOut, pcValue, uLength + 1);
        }
    }
    lua_pop(L, 1);
    return pcWhy;
}

const char* ReadNumber(lua_State* L, const char* pcKey, float& rfOut, bool bRequired, float fDefault)
{
    rfOut = fDefault;
    const int iType = Field(L, pcKey);
    const char* pcWhy = 0;
    if (iType == LUA_TNIL)
    {
        pcWhy = bRequired ? "is missing" : 0;
    }
    else if (iType == LUA_TBOOLEAN && strcmp(pcKey, "default") == 0)
    {
        rfOut = lua_toboolean(L, -1) ? 1.0f : 0.0f;
    }
    else if (iType != LUA_TNUMBER)
    {
        pcWhy = "must be a number";
    }
    else
    {
        const float fValue = (float)lua_tonumber(L, -1);
        if (fValue != fValue || fValue > 3.0e38f || fValue < -3.0e38f)
        {
            pcWhy = "must be a finite number";
        }
        else
        {
            rfOut = fValue;
        }
    }
    lua_pop(L, 1);
    return pcWhy;
}

bool Refuse(const char* pcId, const char* pcField, const char* pcWhy)
{
    LOG(LogLua, Warning, "Settings %s.%.63s rejected: %s %s", spcOwner, pcId, pcField, pcWhy);
    ++siRejected;
    return false;
}

bool ReadOptions(lua_State* L, const char* pcId, Settings::Entry& rEntry, Settings::Option* pkOptions,
                 int& riCount)
{
    riCount = 0;
    const int iType = Field(L, "options");
    bool bOk = true;
    if (iType == LUA_TSTRING)
    {
        lua_pop(L, 1);
        const char* pcWhy = ReadString(L, "options", rEntry.acProvider, sizeof(rEntry.acProvider), true);
        if (pcWhy)
        {
            return Refuse(pcId, "options", pcWhy);
        }
        if (!SettingsStore::ProviderExists(rEntry.acProvider))
        {
            return Refuse(pcId, "options", "names an unknown provider");
        }
        return true;
    }
    if (iType != LUA_TTABLE)
    {
        lua_pop(L, 1);
        return Refuse(pcId, "options", iType == LUA_TNIL ? "is missing" : "must be a provider name or a list");
    }
    const int iList = lua_gettop(L);
    for (int i = 1; bOk; ++i)
    {
        lua_rawgeti(L, iList, i);
        const int iItem = lua_type(L, -1);
        if (iItem == LUA_TNIL)
        {
            lua_pop(L, 1);
            break;
        }
        if (iItem != LUA_TTABLE || riCount == Settings::kMaxOptions)
        {
            bOk = Refuse(pcId, "options", iItem != LUA_TTABLE ? "items must be { value, label } tables"
                                                              : "has too many items");
            lua_pop(L, 1);
            break;
        }
        Settings::Option& rOption = pkOptions[riCount];
        lua_pushstring(L, "value");
        lua_rawget(L, -2);
        const bool bNumber = lua_type(L, -1) == LUA_TNUMBER;
        rOption.fValue = bNumber ? (float)lua_tonumber(L, -1) : 0.0f;
        lua_pop(L, 1);
        lua_pushstring(L, "label");
        lua_rawget(L, -2);
        const char* pcLabel = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : 0;
        const size_t uLength = pcLabel ? lua_strlen(L, -1) : 0;
        if (!bNumber || rOption.fValue != rOption.fValue || !pcLabel || strlen(pcLabel) != uLength ||
            uLength >= sizeof(rOption.acLabel))
        {
            bOk = Refuse(pcId, "options", "items need a number value and a short label");
        }
        else
        {
            memcpy(rOption.acLabel, pcLabel, uLength + 1);
            ++riCount;
        }
        lua_pop(L, 2);
    }
    lua_pop(L, 1);
    if (bOk && riCount == 0)
    {
        bOk = Refuse(pcId, "options", "is empty");
    }
    return bOk;
}

bool ReadDepends(lua_State* L, const char* pcId, Settings::Entry& rEntry)
{
    rEntry.iDependsCount = 0;
    const int iType = Field(L, "dependsOn");
    bool bOk = true;
    if (iType == LUA_TTABLE)
    {
        const int iList = lua_gettop(L);
        for (int i = 1; bOk; ++i)
        {
            lua_rawgeti(L, iList, i);
            if (lua_isnil(L, -1))
            {
                lua_pop(L, 1);
                break;
            }
            const char* pcDep = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : 0;
            if (!pcDep || strlen(pcDep) != lua_strlen(L, -1) || !Settings::ValidName(pcDep, true) ||
                rEntry.iDependsCount == Settings::kMaxDepends)
            {
                bOk = Refuse(pcId, "dependsOn", "must list at most 4 setting ids");
            }
            else
            {
                memcpy(rEntry.aacDependsOn[rEntry.iDependsCount++], pcDep, strlen(pcDep) + 1);
            }
            lua_pop(L, 1);
        }
    }
    else if (iType != LUA_TNIL)
    {
        bOk = Refuse(pcId, "dependsOn", "must be a list of setting ids");
    }
    lua_pop(L, 1);
    return bOk;
}

int ReadCondition(lua_State* L, const char* pcKey, const char* pcId, bool& rbOk)
{
    const int iType = Field(L, pcKey);
    if (iType == LUA_TFUNCTION)
    {
        return luaL_ref(L, LUA_REGISTRYINDEX);
    }
    if (iType != LUA_TNIL)
    {
        rbOk = Refuse(pcId, pcKey, "must be a function");
    }
    lua_pop(L, 1);
    return LUA_NOREF;
}

int AddSetting(lua_State* L, Settings::Type eType)
{
    if (!spcOwner)
    {
        LOG(LogLua, Warning, "Settings declarations are only accepted while a package loads");
        return 0;
    }
    if (lua_gettop(L) != 1 || lua_type(L, 1) != LUA_TTABLE)
    {
        Refuse("?", "declaration", "must be one table");
        return 0;
    }
    char acLocal[Settings::kIdChars];
    const char* pcWhy = ReadString(L, "id", acLocal, sizeof(acLocal), true);
    if (pcWhy)
    {
        Refuse("?", "id", pcWhy);
        return 0;
    }
    if (strchr(acLocal, '.'))
    {
        Refuse(acLocal, "id", "may not contain a dot");
        return 0;
    }
    if (!Settings::ValidName(acLocal, false))
    {
        Refuse(acLocal, "id", "must be [A-Za-z0-9_]");
        return 0;
    }

    Settings::Entry rEntry;
    Settings::Option akOptions[Settings::kMaxOptions];
    memset(&rEntry, 0, sizeof(rEntry));
    _snprintf(rEntry.acOwner, sizeof(rEntry.acOwner) - 1, "%s", spcOwner);
    rEntry.eType = eType;
    rEntry.iEnabledRef = LUA_NOREF;
    rEntry.iVisibleRef = LUA_NOREF;

    char acRegistry[Settings::kIdChars];
    char acStore[16];
    if ((pcWhy = ReadString(L, "registry", acRegistry, sizeof(acRegistry), true)) != 0)
    {
        Refuse(acLocal, "registry", pcWhy);
        return 0;
    }
    if ((pcWhy = ReadString(L, "label", rEntry.acLabel, sizeof(rEntry.acLabel), true)) != 0)
    {
        Refuse(acLocal, "label", pcWhy);
        return 0;
    }
    if ((pcWhy = ReadString(L, "store", acStore, sizeof(acStore), true)) != 0)
    {
        Refuse(acLocal, "store", pcWhy);
        return 0;
    }
    if (strcmp(acStore, "local") == 0)
    {
        rEntry.eStore = Settings::kLocal;
    }
    else if (strcmp(acStore, "profile") == 0)
    {
        rEntry.eStore = Settings::kProfile;
    }
    else
    {
        Refuse(acLocal, "store", "must be \"local\" or \"profile\"");
        return 0;
    }
    if ((pcWhy = ReadString(L, "key", rEntry.acKey, sizeof(rEntry.acKey), true)) != 0)
    {
        Refuse(acLocal, "key", pcWhy);
        return 0;
    }
    if (!Settings::ValidName(rEntry.acKey, false))
    {
        Refuse(acLocal, "key", "must be [A-Za-z0-9_]");
        return 0;
    }
    if ((pcWhy = ReadString(L, "suffix", rEntry.acSuffix, sizeof(rEntry.acSuffix), false)) != 0)
    {
        Refuse(acLocal, "suffix", pcWhy);
        return 0;
    }
    if ((pcWhy = ReadString(L, "disabledReason", rEntry.acReason, sizeof(rEntry.acReason), false)) != 0)
    {
        Refuse(acLocal, "disabledReason", pcWhy);
        return 0;
    }
    if ((pcWhy = ReadNumber(L, "default", rEntry.fDefault, true, 0.0f)) != 0)
    {
        Refuse(acLocal, "default", pcWhy);
        return 0;
    }
    const bool bSlider = eType == Settings::kSlider;
    if ((pcWhy = ReadNumber(L, "min", rEntry.fMin, bSlider, 0.0f)) != 0)
    {
        Refuse(acLocal, "min", pcWhy);
        return 0;
    }
    if ((pcWhy = ReadNumber(L, "max", rEntry.fMax, bSlider, eType == Settings::kSwitch ? 1.0f : 0.0f)) != 0)
    {
        Refuse(acLocal, "max", pcWhy);
        return 0;
    }
    if ((pcWhy = ReadNumber(L, "step", rEntry.fStep, false, 0.0f)) != 0)
    {
        Refuse(acLocal, "step", pcWhy);
        return 0;
    }
    if (bSlider && (!(rEntry.fMin < rEntry.fMax) || rEntry.fDefault < rEntry.fMin || rEntry.fDefault > rEntry.fMax ||
                    rEntry.fStep < 0.0f))
    {
        Refuse(acLocal, "range", "needs min < max, min <= default <= max and step >= 0");
        return 0;
    }
    if (eType == Settings::kSwitch && rEntry.fDefault != 0.0f && rEntry.fDefault != 1.0f)
    {
        Refuse(acLocal, "default", "must be 0, 1 or a boolean");
        return 0;
    }
    int iOptions = 0;
    if (eType == Settings::kChoice)
    {
        if (!ReadOptions(L, acLocal, rEntry, akOptions, iOptions))
        {
            return 0;
        }
        bool bFound = iOptions == 0;
        for (int i = 0; i < iOptions; ++i)
        {
            bFound = bFound || akOptions[i].fValue == rEntry.fDefault;
        }
        if (!bFound)
        {
            Refuse(acLocal, "default", "is not one of the option values");
            return 0;
        }
    }
    if (!ReadDepends(L, acLocal, rEntry))
    {
        return 0;
    }
    bool bOk = true;
    rEntry.iEnabledRef = ReadCondition(L, "enabledWhen", acLocal, bOk);
    rEntry.iVisibleRef = ReadCondition(L, "visibleWhen", acLocal, bOk);
    if (bOk && !Settings::AddEntry(acRegistry, acLocal, rEntry, akOptions, iOptions))
    {
        ++siRejected;
        bOk = false;
    }
    if (!bOk)
    {
        luaL_unref(L, LUA_REGISTRYINDEX, rEntry.iEnabledRef);
        luaL_unref(L, LUA_REGISTRYINDEX, rEntry.iVisibleRef);
        return 0;
    }
    lua_pushstring(L, rEntry.acId);
    return 1;
}

int CreateRegistry(lua_State* L)
{
    if (!spcOwner)
    {
        LOG(LogLua, Warning, "Settings declarations are only accepted while a package loads");
        return 0;
    }
    char acName[Settings::kIdChars];
    char acLabel[Settings::kLabelChars];
    float fOrder = 0.0f;
    const char* pcWhy = "must be one table";
    const char* pcField = "declaration";
    if (lua_gettop(L) == 1 && lua_type(L, 1) == LUA_TTABLE)
    {
        pcField = "name";
        pcWhy = ReadString(L, "name", acName, sizeof(acName), true);
        if (!pcWhy)
        {
            pcField = "label";
            pcWhy = ReadString(L, "label", acLabel, sizeof(acLabel), true);
        }
        if (!pcWhy)
        {
            pcField = "order";
            pcWhy = ReadNumber(L, "order", fOrder, false, 0.0f);
        }
    }
    if (pcWhy)
    {
        LOG(LogLua, Warning, "Settings registry from %s refused: %s %s", spcOwner, pcField, pcWhy);
        ++siRejected;
        return 0;
    }
    if (Settings::CreateRegistry(spcOwner, acName, acLabel, fOrder) < 0)
    {
        ++siRejected;
        return 0;
    }
    lua_pushstring(L, acName);
    return 1;
}

int AddSlider(lua_State* L)
{
    return AddSetting(L, Settings::kSlider);
}

int AddChoice(lua_State* L)
{
    return AddSetting(L, Settings::kChoice);
}

int AddSwitch(lua_State* L)
{
    return AddSetting(L, Settings::kSwitch);
}

const luaL_reg sakApi[] =
{
    { "CreateRegistry", CreateRegistry },
    { "AddSlider", AddSlider },
    { "AddChoice", AddChoice },
    { "AddSwitch", AddSwitch },
    { 0, 0 },
};

int OpenLibs(lua_State* L)
{
    luaopen_base(L);
    luaopen_table(L);
    luaopen_string(L);
    luaopen_math(L);
    const char* const apcRemoved[] = { "dofile", "loadfile", "loadstring", "require", "_LOADED", "coroutine",
                                       "newproxy", "gcinfo", "collectgarbage", "pcall", "xpcall" };
    for (unsigned int i = 0; i < sizeof(apcRemoved) / sizeof(apcRemoved[0]); ++i)
    {
        lua_pushnil(L);
        lua_setglobal(L, apcRemoved[i]);
    }
    const char* const apcPatterns[] = { "find", "gsub", "gfind" };
    lua_getglobal(L, "string");
    for (unsigned int i = 0; i < sizeof(apcPatterns) / sizeof(apcPatterns[0]); ++i)
    {
        lua_pushstring(L, apcPatterns[i]);
        lua_pushnil(L);
        lua_settable(L, -3);
    }
    lua_pop(L, 1);
    luaL_openlib(L, "Settings", sakApi, 0);
    return 0;
}

const int kHookEvery = 1000;
const int kChunkHooks = 1000;
const int kConditionHooks = 100;
int siHooks = 0;
int siHookLimit = 0;
const char* spcLimitMessage = "";

void CountHook(lua_State* L, lua_Debug*)
{
    if (++siHooks >= siHookLimit)
    {
        luaL_error(L, "%s", spcLimitMessage);
    }
}

void StartCount(int iLimit, const char* pcMessage)
{
    siHooks = 0;
    siHookLimit = iLimit;
    spcLimitMessage = pcMessage;
    lua_sethook(sState, CountHook, LUA_MASKCOUNT, kHookEvery);
}

void StopCount()
{
    lua_sethook(sState, 0, 0, 0);
}

bool LoadChunk(const char* pcOwner, const char* pcChunk, const char* pcBuf, size_t uSize, bool bMod)
{
    lua_State* L = sState;
    const char* pcError = 0;
    char acError[256];
    char acLimit[128];
    if (!pcBuf || uSize > kChunkCap)
    {
        pcError = "chunk is missing or too large";
    }
    else if (uSize && pcBuf[0] == '\033')
    {
        pcError = "binary chunk";
    }
    else
    {
        const int iTop = lua_gettop(L);
        spcOwner = pcOwner;
        int iResult = luaL_loadbuffer(L, pcBuf, uSize, pcChunk);
        if (iResult == 0)
        {
            if (bMod)
            {
                _snprintf(acLimit, sizeof(acLimit) - 1, "settings.lua of %s ran too long", pcOwner);
                acLimit[sizeof(acLimit) - 1] = '\0';
                StartCount(kChunkHooks, acLimit);
            }
            iResult = lua_pcall(L, 0, 0, 0);
            if (bMod)
            {
                StopCount();
            }
        }
        spcOwner = 0;
        if (iResult != 0)
        {
            const char* pcMessage = lua_tostring(L, -1);
            _snprintf(acError, sizeof(acError) - 1, "%.240s", pcMessage ? pcMessage : "error object is not a string");
            acError[sizeof(acError) - 1] = '\0';
            pcError = acError;
        }
        lua_settop(L, iTop);
    }
    if (pcError)
    {
        if (bMod)
        {
            LOG(LogLoad, Warning, "Settings %s of mod %s failed: %s", pcChunk, pcOwner, pcError);
        }
        else
        {
            LOG(LogLua, Error, "Settings %s of %s failed: %s", pcChunk, pcOwner, pcError);
        }
        return false;
    }
    return true;
}

char sacModChunk[kChunkCap];

int UnrefFrom(lua_State* L)
{
    for (int i = (int)(size_t)lua_touserdata(L, 1); i < Settings::Count(); ++i)
    {
        luaL_unref(L, LUA_REGISTRYINDEX, Settings::At(i).iEnabledRef);
        luaL_unref(L, LUA_REGISTRYINDEX, Settings::At(i).iVisibleRef);
    }
    return 0;
}

void LoadMod(const char* pcName, const wchar_t* pcFolder)
{
    wchar_t acPath[MAX_PATH];
    if (_snwprintf(acPath, MAX_PATH, L"%ls\\settings.lua", pcFolder) < 0)
    {
        LOG(LogLoad, Warning, "Settings of mod %s skipped: path is too long", pcName);
        return;
    }
    acPath[MAX_PATH - 1] = L'\0';
    HANDLE hFile = CreateFileW(acPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return;
    }
    LARGE_INTEGER kSize;
    DWORD uRead = 0;
    const char* pcWhy = 0;
    if (!GetFileSizeEx(hFile, &kSize))
    {
        pcWhy = "its size could not be read";
    }
    else if (kSize.QuadPart > (LONGLONG)kChunkCap)
    {
        pcWhy = "it is larger than 256 KiB";
    }
    else if (!ReadFile(hFile, sacModChunk, (DWORD)kSize.QuadPart, &uRead, 0) || uRead != (DWORD)kSize.QuadPart)
    {
        pcWhy = "it could not be read";
    }
    CloseHandle(hFile);
    if (pcWhy)
    {
        LOG(LogLoad, Warning, "Settings of mod %s refused: %s", pcName, pcWhy);
        return;
    }
    char acChunk[Settings::kIdChars + 16];
    _snprintf(acChunk, sizeof(acChunk) - 1, "=%s/settings", pcName);
    acChunk[sizeof(acChunk) - 1] = '\0';
    const DWORD uBom = uRead >= 3 && memcmp(sacModChunk, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0;
    siRejected = 0;
    const Settings::Checkpoint kMark = Settings::Mark();
    const bool bOk = LoadChunk(pcName, acChunk, sacModChunk + uBom, uRead - uBom, true);
    if (!bOk)
    {
        const int iEntries = Settings::Count() - kMark.iEntries;
        lua_cpcall(sState, UnrefFrom, (void*)(size_t)kMark.iEntries);
        Settings::RollBack(kMark);
        LOG(LogLoad, Warning, "Settings of mod %s dropped: %d settings it declared before the failure were removed",
            pcName, iEntries);
    }
    else if (siRejected == 0)
    {
        LOG(LogLoad, Inform, "Settings of mod %s loaded", pcName);
    }
    else if (bOk)
    {
        LOG(LogLoad, Warning, "Settings of mod %s loaded with %d rejected declarations", pcName, siRejected);
    }
}

void LoadMods()
{
    for (int i = 1; i < Mods::Count(); ++i)
    {
        const char* pcName = Mods::Name(i);
        const wchar_t* pcFolder = Mods::Folder(i);
        if (pcName && pcFolder)
        {
            LoadMod(pcName, pcFolder);
        }
    }
}

int siGetRef = LUA_NOREF;

int ConditionGet(lua_State* L)
{
    const char* pcId = lua_type(L, 1) == LUA_TSTRING ? lua_tostring(L, 1) : 0;
    const int i = pcId && strlen(pcId) == lua_strlen(L, 1) ? Settings::Find(pcId) : -1;
    float fValue;
    if (i < 0 || !Settings::GetValue(i, fValue))
    {
        lua_pushnil(L);
    }
    else if (Settings::At(i).eType == Settings::kSwitch)
    {
        lua_pushboolean(L, fValue != 0.0f);
    }
    else
    {
        lua_pushnumber(L, fValue);
    }
    return 1;
}

int RefConditionGet(lua_State* L)
{
    lua_pushcfunction(L, ConditionGet);
    siGetRef = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}

int CollectAll(lua_State* L)
{
    lua_setgcthreshold(L, 0);
    return 0;
}

bool LoadCore()
{
    const struct
    {
        const wchar_t* pcResource;
        const char* pcChunk;
    } akCore[] = {
        { L"CORE_GENERAL", "=Core/general" },
        { L"CORE_VIDEO", "=Core/video" },
        { L"CORE_SOUND", "=Core/sound" },
        { L"CORE_CONTROLS", "=Core/controls" },
        { L"CORE_MULTIPLAYER", "=Core/multiplayer" },
    };
    siRejected = 0;
    for (unsigned int i = 0; i < sizeof(akCore) / sizeof(akCore[0]); ++i)
    {
        HRSRC hResource = FindResourceW(0, akCore[i].pcResource, MAKEINTRESOURCEW(10));
        HGLOBAL hData = hResource ? LoadResource(0, hResource) : 0;
        const char* pcData = hData ? (const char*)LockResource(hData) : 0;
        const DWORD uSize = hResource ? SizeofResource(0, hResource) : 0;
        if (!pcData)
        {
            LOG(LogLua, Error, "Settings resource %ls is missing from the exe", akCore[i].pcResource);
            return false;
        }
        if (!LoadChunk("Core", akCore[i].pcChunk, pcData, uSize, false))
        {
            return false;
        }
    }
    if (siRejected)
    {
        LOG(LogLua, Error, "Settings Core package rejected %d declarations", siRejected);
        return false;
    }
    return true;
}

}

bool Owns(lua_State* L)
{
    return sbOpening || (L && sVmGlobal && G(L) == sVmGlobal);
}

void* Realloc(void* pBlock, size_t uOld, size_t uNew)
{
    if (uNew == 0)
    {
        if (pBlock)
        {
            RedFreeToHeap(GameMemory::ApplicationHeap, pBlock, 1);
            suUsed -= (unsigned int)uOld;
        }
        return 0;
    }
    const unsigned int uAfter = suUsed - (unsigned int)uOld + (unsigned int)uNew;
    if (uNew > uOld && (uNew > kSettingsVmBudget || uAfter > kSettingsVmBudget))
    {
        LOG(LogLua, Error, "Settings VM over budget: requested %u, used %u, budget %u", (unsigned int)uNew, suUsed,
            kSettingsVmBudget);
        return 0;
    }
    void* pNew = pBlock ? RedReallocInHeap(GameMemory::ApplicationHeap, pBlock, uOld, uNew)
                        : RedAllocFromHeap(GameMemory::ApplicationHeap, uNew, false);
    if (pNew)
    {
        suUsed = uAfter;
    }
    return pNew;
}

bool Start()
{
    if (sState)
    {
        return true;
    }
    luaM_ownsstate = Owns;
    luaM_ownedrealloc = Realloc;
    sbOpening = true;
    lua_State* L = lua_open();
    sbOpening = false;
    if (!L)
    {
        LOG(LogLua, Error, "Settings VM could not be opened");
        return false;
    }
    sVmGlobal = G(L);
    sVmGlobal->GClimit = kSettingsVmBudget;
    sState = L;
    lua_atpanic(L, Panic);
    if (lua_cpcall(L, OpenLibs, 0) != 0)
    {
        LOG(LogLua, Error, "Settings VM libraries could not be opened");
        return false;
    }
    Mods::Scan();
    if (!LoadCore())
    {
        return false;
    }
    LOG(LogLua, Inform, "Settings VM core loaded bytes=%u budget=%u", UsedBytes(), kSettingsVmBudget);
    if (lua_cpcall(L, RefConditionGet, 0) != 0)
    {
        LOG(LogLua, Error, "Settings VM condition getter could not be registered");
        return false;
    }
    LoadMods();
    if (lua_cpcall(L, CollectAll, 0) != 0)
    {
        LOG(LogLua, Error, "Settings VM collection after the mods failed");
        return false;
    }
    SettingsStore::LoadLocalRows();
    LOG(LogLua, Inform, "Settings VM mods loaded bytes=%u budget=%u", UsedBytes(), kSettingsVmBudget);
    return true;
}

bool RunCondition(int iRef, const char* pcId, bool bLog, bool& rbResult)
{
    lua_State* L = sState;
    if (!L || iRef == LUA_NOREF || iRef == LUA_REFNIL)
    {
        return false;
    }
    const int iTop = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, iRef);
    lua_rawgeti(L, LUA_REGISTRYINDEX, siGetRef);
    StartCount(kConditionHooks, "condition ran too long");
    const int iResult = lua_pcall(L, 1, 1, 0);
    StopCount();
    bool bOk = iResult == 0;
    if (bOk)
    {
        rbResult = lua_toboolean(L, -1) != 0;
    }
    else if (bLog)
    {
        const char* pcMessage = lua_tostring(L, -1);
        LOG(LogLua, Warning, "Settings condition of %s failed: %.200s", pcId,
            pcMessage ? pcMessage : "error object is not a string");
    }
    lua_settop(L, iTop);
    return bOk;
}

lua_State* State()
{
    return sState;
}

unsigned int UsedBytes()
{
    return sVmGlobal ? (unsigned int)sVmGlobal->nblocks : 0;
}

}
