#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "FocLua.h"
#include "FocLuaApi.h"

#include "GameMemory.h"
#include "pcCrash.h"
#include "EawFL/FocVfs.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Util/RedLog.h"

namespace FocLua
{

namespace
{

const int kInstances = 64;
const size_t kKeyMax = 260;
const unsigned int kEntryLines = 100;

struct Instance
{
    FocLua_State* L;
    unsigned int uGen;
    char acScript[kKeyMax];
};

struct Entry
{
    const char* pcName;
    const void* pData;
    size_t uSize;
    const char* pcFunction;
    Result kResult;
};

struct Chunk
{
    const char* pData;
    size_t uSize;
};

HMODULE shDll = 0;
FocLuaApi sApi;
char sacCause[160];
bool sbOpen = false;
Instance saInstances[kInstances];
unsigned int suGen = 0;
const Instance* spCurrent = 0;
bool sbInEntry = false;
unsigned int suEntryLines = 0;
unsigned int suEntrySuppressed = 0;
size_t suBudgetPeak = 0;
bool sbBudget = false;
char sacTraceback[2048];
char* spcScripts = 0;
unsigned int suScripts = 0;
unsigned int suScriptsCap = 0;

void* Realloc(void* pBlock, size_t uOld, size_t uNew)
{
    if (uNew == 0)
    {
        if (pBlock)
        {
            RedFreeToHeap(GameMemory::FocLuaHeap, pBlock, 0);
        }
        return 0;
    }
    return pBlock ? RedTryReallocInHeap(GameMemory::FocLuaHeap, pBlock, uOld, uNew)
                  : RedTryAllocFromHeap(GameMemory::FocLuaHeap, uNew);
}

void SetCause(const char* pcFormat, ...)
{
    va_list kArgs;
    va_start(kArgs, pcFormat);
    _vsnprintf(sacCause, sizeof(sacCause) - 1, pcFormat, kArgs);
    va_end(kArgs);
    sacCause[sizeof(sacCause) - 1] = 0;
}

bool TakeScriptLine()
{
    if (!sbInEntry)
    {
        return true;
    }
    if (suEntryLines < kEntryLines)
    {
        ++suEntryLines;
        return true;
    }
    ++suEntrySuppressed;
    return false;
}

void HostLog(const char* pcText)
{
    if (TakeScriptLine())
    {
        LOG(LogEaw, Inform, "foclua: %s", pcText);
    }
}

int Panic(FocLua_State* L)
{
    static char sacMessage[300];
    const char* pcMessage = sApi.type(L, -1) == FOCLUA_TSTRING ? sApi.tostring(L, -1) : 0;
    _snprintf(sacMessage, sizeof(sacMessage) - 1, "FoC Lua panic in %s: %.200s",
              spCurrent ? spCurrent->acScript : "setup", pcMessage ? pcMessage : "no message");
    sacMessage[sizeof(sacMessage) - 1] = '\0';
    LOG(LogEaw, Error, "%s", sacMessage);
    pcCrash::FatalMessageExit(sacMessage);
    return 0;
}

int ErrorFunc(FocLua_State* L)
{
    if (sacTraceback[0] == '\0')
    {
        sApi.traceback(L, 1, sacTraceback, sizeof(sacTraceback));
    }
    return 1;
}

const char* ReadChunk(FocLua_State*, void* pUd, size_t* puSize)
{
    Chunk* pChunk = static_cast<Chunk*>(pUd);
    *puSize = pChunk->uSize;
    pChunk->uSize = 0;
    return *puSize ? pChunk->pData : 0;
}

const char* Refusal(const char* pcName, const void* pData, size_t uSize)
{
    if (uSize > kMaxChunk)
    {
        if (TakeScriptLine())
        {
            LOG(LogEaw, Warning, "foclua: %s refused, %u bytes is over the %u byte chunk cap", pcName,
                (unsigned int)uSize, (unsigned int)kMaxChunk);
        }
        return "chunk is over the 64 MiB cap";
    }
    if (pData && uSize && static_cast<const unsigned char*>(pData)[0] == 0x1B)
    {
        if (TakeScriptLine())
        {
            LOG(LogEaw, Warning, "foclua: %s refused, binary chunks are not accepted", pcName);
        }
        return "binary chunks are not accepted";
    }
    return 0;
}

int Load(FocLua_State* L, const char* pcName, const void* pData, size_t uSize)
{
    char acChunk[kKeyMax + 2];
    _snprintf(acChunk, sizeof(acChunk) - 1, "@%s", pcName);
    acChunk[sizeof(acChunk) - 1] = '\0';
    Chunk kChunk;
    kChunk.pData = static_cast<const char*>(pData);
    kChunk.uSize = uSize;
    return sApi.load(L, ReadChunk, &kChunk, acChunk);
}

bool ScriptPath(const char* pcKey, char* acOut)
{
    const char* pcRel = 0;
    for (const char* p = pcKey; *p && !pcRel; ++p)
    {
        if (_strnicmp(p, "\\SCRIPTS\\", 9) == 0)
        {
            pcRel = p + 9;
        }
    }
    if (!pcRel)
    {
        return false;
    }
    size_t uLen = strlen(pcRel);
    if (uLen >= 4 && _stricmp(pcRel + uLen - 4, ".LUA") == 0)
    {
        uLen -= 4;
    }
    if (uLen == 0 || uLen >= kKeyMax)
    {
        return false;
    }
    for (size_t i = 0; i < uLen; ++i)
    {
        const char c = pcRel[i];
        acOut[i] = c == '\\' ? '/' : (c >= 'a' && c <= 'z' ? (char)(c - 32) : c);
    }
    acOut[uLen] = '\0';
    return true;
}

bool ModuleKey(const char* pcName, char* acOut)
{
    size_t uLen = strlen(pcName);
    if (uLen >= 4 && _stricmp(pcName + uLen - 4, ".lua") == 0)
    {
        uLen -= 4;
    }
    if (uLen == 0 || uLen >= kKeyMax)
    {
        return false;
    }
    for (size_t i = 0; i < uLen; ++i)
    {
        const char c = pcName[i];
        acOut[i] = c == '\\' || c == '.' ? '/' : (c >= 'a' && c <= 'z' ? (char)(c - 32) : c);
    }
    acOut[uLen] = '\0';
    return true;
}

struct IndexPass
{
    int iLibrary;
};

bool IsLibrary(const char* pcKey)
{
    return strstr(pcKey, "\\LIBRARY\\") != 0;
}

void CountScript(const char* pcKey, size_t, void* pUser)
{
    if (strlen(pcKey) < kKeyMax)
    {
        ++*static_cast<unsigned int*>(pUser);
    }
}

void AddScript(const char* pcKey, size_t, void* pUser)
{
    const IndexPass* pPass = static_cast<const IndexPass*>(pUser);
    if (strlen(pcKey) >= kKeyMax || suScripts >= suScriptsCap || (IsLibrary(pcKey) ? 1 : 0) != pPass->iLibrary)
    {
        return;
    }
    strcpy(spcScripts + suScripts * kKeyMax, pcKey);
    ++suScripts;
}

bool BuildIndex()
{
    unsigned int uCount = 0;
    FocVfs::ForEach("Data\\Scripts\\", ".LUA", CountScript, &uCount);
    suScripts = 0;
    suScriptsCap = uCount;
    if (uCount == 0)
    {
        return true;
    }
    spcScripts = static_cast<char*>(RedTryAllocFromHeap(GameMemory::FocLuaHeap, uCount * kKeyMax));
    if (!spcScripts)
    {
        suScriptsCap = 0;
        return false;
    }
    IndexPass kPass;
    kPass.iLibrary = 1;
    FocVfs::ForEach("Data\\Scripts\\", ".LUA", AddScript, &kPass);
    kPass.iLibrary = 0;
    FocVfs::ForEach("Data\\Scripts\\", ".LUA", AddScript, &kPass);
    return true;
}

const char* FindScript(FocLua_State* L, const char* pcModule)
{
    const size_t uModule = strlen(pcModule);
    const char* pcFound = 0;
    size_t uScanned = 0;
    for (unsigned int i = 0; i < suScripts && !pcFound; ++i)
    {
        const char* pcKey = spcScripts + i * kKeyMax;
        uScanned += strlen(pcKey);
        char acRel[kKeyMax];
        if (!ScriptPath(pcKey, acRel))
        {
            continue;
        }
        const size_t uRel = strlen(acRel);
        if (uRel >= uModule && strcmp(acRel + uRel - uModule, pcModule) == 0 &&
            (uRel == uModule || acRel[uRel - uModule - 1] == '/'))
        {
            pcFound = pcKey;
        }
    }
    sApi.charge(L, uScanned);
    return pcFound;
}

int RaiseFormatted(FocLua_State* L, const char* pcFormat, const char* pcA, const char* pcB)
{
    char acMessage[512];
    _snprintf(acMessage, sizeof(acMessage) - 1, pcFormat, pcA, pcB ? pcB : "");
    acMessage[sizeof(acMessage) - 1] = '\0';
    return sApi.error_str(L, acMessage);
}

int LoadKey(FocLua_State* L, const char* pcKey, const char** ppcRefusal)
{
    if (!FocVfs::ValidKey(pcKey))
    {
        return -1;
    }
    *ppcRefusal = Refusal(pcKey, 0, FocVfs::Size(pcKey));
    if (*ppcRefusal)
    {
        return -2;
    }
    size_t uSize = 0;
    void* pData = FocVfs::Read(pcKey, &uSize);
    if (!pData)
    {
        return -1;
    }
    *ppcRefusal = Refusal(pcKey, pData, uSize);
    if (*ppcRefusal)
    {
        FocVfs::Free(pData);
        sApi.charge(L, uSize);
        return -2;
    }
    const int iStatus = Load(L, pcKey, pData, uSize);
    FocVfs::Free(pData);
    return iStatus;
}

bool NameArg(FocLua_State* L, const char* pcFunction, char* acName)
{
    const int iType = sApi.type(L, 1);
    if (iType != FOCLUA_TSTRING && iType != FOCLUA_TNUMBER)
    {
        RaiseFormatted(L, "bad argument #1 to `%s' (string expected, got %s)", pcFunction, sApi.typename_(L, iType));
    }
    const char* pcName = sApi.tostring(L, 1);
    const size_t uLen = sApi.strlen(L, 1);
    if (uLen >= kKeyMax)
    {
        return false;
    }
    sApi.charge(L, uLen);
    if (memchr(pcName, 0, uLen))
    {
        return false;
    }
    memcpy(acName, pcName, uLen + 1);
    return true;
}

int Require(FocLua_State* L)
{
    char acName[kKeyMax];
    char acKey[kKeyMax];
    if (!NameArg(L, "require", acName) || !ModuleKey(acName, acKey))
    {
        return RaiseFormatted(L, "module '%.255s' not found", sApi.tostring(L, 1), 0);
    }
    sApi.settop(L, 1);
    sApi.pushstring(L, "_LOADED");
    sApi.gettable(L, FOCLUA_GLOBALSINDEX);
    if (sApi.type(L, 2) != FOCLUA_TTABLE)
    {
        return sApi.error_str(L, "`_LOADED' is not a table");
    }
    sApi.pushstring(L, acKey);
    sApi.rawget(L, 2);
    if (sApi.toboolean(L, 3))
    {
        return 1;
    }
    sApi.settop(L, 2);
    const char* pcPath = FindScript(L, acKey);
    const char* pcRefusal = 0;
    const int iStatus = pcPath ? LoadKey(L, pcPath, &pcRefusal) : -1;
    if (iStatus == -1)
    {
        return RaiseFormatted(L, "module '%s' not found", acName, 0);
    }
    if (iStatus == -2)
    {
        return RaiseFormatted(L, "error loading package `%s' (%s)", acName, pcRefusal);
    }
    if (iStatus != 0)
    {
        char acError[384];
        const char* pcError = sApi.tostring(L, -1);
        strncpy(acError, pcError ? pcError : "?", sizeof(acError) - 1);
        acError[sizeof(acError) - 1] = '\0';
        return RaiseFormatted(L, "error loading package `%s' (%s)", acName, acError);
    }
    sApi.pushstring(L, "_REQUIREDNAME");
    sApi.gettable(L, FOCLUA_GLOBALSINDEX);
    sApi.insert(L, 3);
    sApi.pushstring(L, "_REQUIREDNAME");
    sApi.pushvalue(L, 1);
    sApi.settable(L, FOCLUA_GLOBALSINDEX);
    sApi.call(L, 0, 1);
    sApi.pushstring(L, "_REQUIREDNAME");
    sApi.pushvalue(L, 3);
    sApi.settable(L, FOCLUA_GLOBALSINDEX);
    if (sApi.type(L, 4) == FOCLUA_TNIL)
    {
        sApi.settop(L, 3);
        sApi.pushboolean(L, 1);
    }
    sApi.pushstring(L, acKey);
    sApi.pushvalue(L, 4);
    sApi.rawset(L, 2);
    sApi.settop(L, 4);
    return 1;
}

int LoadFile(FocLua_State* L)
{
    char acName[kKeyMax];
    const bool bName = NameArg(L, "loadfile", acName);
    sApi.settop(L, 1);
    const char* pcRefusal = 0;
    const int iStatus = bName ? LoadKey(L, acName, &pcRefusal) : -1;
    if (iStatus == 0)
    {
        return 1;
    }
    sApi.pushnil(L);
    if (iStatus < 0)
    {
        char acMessage[kKeyMax + 64];
        if (iStatus == -1)
        {
            _snprintf(acMessage, sizeof(acMessage) - 1, "cannot read %.255s", sApi.tostring(L, 1));
        }
        else
        {
            _snprintf(acMessage, sizeof(acMessage) - 1, "%s: %s", acName, pcRefusal);
        }
        acMessage[sizeof(acMessage) - 1] = '\0';
        sApi.pushstring(L, acMessage);
    }
    else
    {
        sApi.insert(L, -2);
    }
    return 2;
}

int DoFile(FocLua_State* L)
{
    char acName[kKeyMax];
    const bool bName = NameArg(L, "dofile", acName);
    sApi.settop(L, 1);
    const char* pcRefusal = 0;
    const int iStatus = bName ? LoadKey(L, acName, &pcRefusal) : -1;
    if (iStatus == -1)
    {
        return RaiseFormatted(L, "cannot read %.255s%s", sApi.tostring(L, 1), 0);
    }
    if (iStatus == -2)
    {
        return RaiseFormatted(L, "%s: %s", acName, pcRefusal);
    }
    if (iStatus != 0)
    {
        return sApi.error(L);
    }
    sApi.call(L, 0, FOCLUA_MULTRET);
    return sApi.gettop(L) - 1;
}

void SetGlobal(FocLua_State* L, const char* pcName, FocLua_CFunction pfn)
{
    sApi.pushstring(L, pcName);
    sApi.pushcclosure(L, pfn, 0);
    sApi.settable(L, FOCLUA_GLOBALSINDEX);
}

int SetupInstance(FocLua_State* L)
{
    sApi.openlibs(L);
    SetGlobal(L, "require", Require);
    SetGlobal(L, "loadfile", LoadFile);
    SetGlobal(L, "dofile", DoFile);
    FocLuaRegistry::Register(L);
    sApi.settop(L, 0);
    return 0;
}

Instance* Find(int iInstance)
{
    const int iSlot = iInstance & 0xFF;
    if (iInstance <= 0 || iSlot >= kInstances)
    {
        return 0;
    }
    Instance& rInstance = saInstances[iSlot];
    return rInstance.L && rInstance.uGen == ((unsigned int)iInstance >> 8) ? &rInstance : 0;
}

void LogFailure(const Instance& rInstance, const char* pcFunction, int iStatus, const char* pcMessage)
{
    if (sbBudget)
    {
        LOG(LogEaw, Warning, "foclua budget: %s %s", rInstance.acScript, pcFunction);
        return;
    }
    LOG(LogEaw, Error, "foclua error: %s %s status %d: %s%s", rInstance.acScript, pcFunction, iStatus,
        pcMessage ? pcMessage : "(no message)", sacTraceback);
}

int RunEntry(FocLua_State* L)
{
    Entry* pEntry = static_cast<Entry*>(sApi.touserdata(L, 1));
    sApi.settop(L, 0);
    sApi.pushcclosure(L, ErrorFunc, 0);
    sbBudget = false;
    sacTraceback[0] = '\0';
    int iStatus = 0;
    if (pEntry->pcFunction)
    {
        sApi.pushstring(L, pEntry->pcFunction);
        sApi.rawget(L, FOCLUA_GLOBALSINDEX);
        if (sApi.type(L, -1) != FOCLUA_TFUNCTION)
        {
            pEntry->kResult.bMissing = true;
            sApi.settop(L, 0);
            return 0;
        }
    }
    else
    {
        iStatus = Load(L, pEntry->pcName, pEntry->pData, pEntry->uSize);
    }
    if (iStatus == 0)
    {
        pEntry->kResult.bCompiled = true;
        sApi.setbudget(L, kBudget);
        iStatus = sApi.pcall(L, 0, 0, 1);
        int iStopped = 0;
        const size_t uUsed = sApi.budget(L, &iStopped);
        sApi.setbudget(L, 0);
        sbBudget = iStopped != 0;
        pEntry->kResult.bBudget = sbBudget;
        if (uUsed > suBudgetPeak)
        {
            suBudgetPeak = uUsed;
        }
    }
    pEntry->kResult.iStatus = iStatus;
    if (iStatus != 0)
    {
        LogFailure(*spCurrent, pEntry->pcFunction ? pEntry->pcFunction : "main chunk", iStatus,
                   sApi.type(L, -1) == FOCLUA_TSTRING ? sApi.tostring(L, -1) : 0);
    }
    sApi.settop(L, 0);
    if (iStatus == FOCLUA_ERRMEM)
    {
        sApi.setgcthreshold(L, 0);
    }
    return 0;
}

Result Run(int iInstance, Entry& rEntry)
{
    rEntry.kResult.iStatus = 0;
    rEntry.kResult.bBudget = false;
    rEntry.kResult.bMissing = false;
    rEntry.kResult.bRefused = false;
    rEntry.kResult.bCompiled = false;
    const char* const pcWhat = rEntry.pcFunction ? rEntry.pcFunction : "main chunk";
    if (sbInEntry)
    {
        LOG(LogEaw, Error, "foclua: %s refused, an entry of %s is running", pcWhat, spCurrent->acScript);
        rEntry.kResult.iStatus = FOCLUA_ERRRUN;
        return rEntry.kResult;
    }
    Instance* pInstance = Find(iInstance);
    if (!pInstance)
    {
        LOG(LogEaw, Error, "foclua: instance %d is not live", iInstance);
        rEntry.kResult.iStatus = FOCLUA_ERRRUN;
        return rEntry.kResult;
    }
    spCurrent = pInstance;
    sbInEntry = true;
    suEntryLines = 0;
    suEntrySuppressed = 0;
    const int iStatus = sApi.cpcall(pInstance->L, RunEntry, &rEntry);
    sbInEntry = false;
    if (iStatus != 0)
    {
        LOG(LogEaw, Error, "foclua error: %s host entry status %d", pInstance->acScript, iStatus);
        rEntry.kResult.iStatus = iStatus;
        sApi.settop(pInstance->L, 0);
    }
    if (suEntrySuppressed)
    {
        LOG(LogEaw, Warning, "foclua: %s %s: %u further script lines suppressed", pInstance->acScript, pcWhat,
            suEntrySuppressed);
    }
    spCurrent = 0;
    return rEntry.kResult;
}

void Teardown(bool bReport)
{
    for (int i = 0; i < kInstances; ++i)
    {
        if (saInstances[i].L)
        {
            sApi.close(saInstances[i].L);
            saInstances[i].L = 0;
            saInstances[i].uGen = 0;
        }
    }
    if (spcScripts)
    {
        RedFreeToHeap(GameMemory::FocLuaHeap, spcScripts, 0);
        spcScripts = 0;
    }
    suScripts = 0;
    suScriptsCap = 0;
    GameMemory::DestroyFocLuaHeap(bReport);
    if (shDll)
    {
        FreeLibrary(shDll);
        shDll = 0;
    }
    sbOpen = false;
}

}

bool Open()
{
    if (sbOpen)
    {
        return true;
    }
    sacCause[0] = 0;
    const char* const pcDll = "openswbf2-foclua.dll";
    shDll = LoadLibraryExW(L"openswbf2-foclua.dll", 0, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!shDll)
    {
        SetCause("%s could not be loaded from the exe folder (error %u)", pcDll, (unsigned int)GetLastError());
        return false;
    }
    FocLuaGetApiFn pfnGet = reinterpret_cast<FocLuaGetApiFn>(GetProcAddress(shDll, "FocLuaGetApi"));
    FocLuaHost kHost;
    kHost.pfnRealloc = Realloc;
    kHost.pfnLog = HostLog;
    const FocLuaApi* pApi = pfnGet ? pfnGet(FOCLUA_API_VERSION, &kHost) : 0;
    if (!pApi || pApi->uVersion != FOCLUA_API_VERSION || pApi->uSize < sizeof(FocLuaApi))
    {
        SetCause("%s has no FocLuaGetApi for version %u", pcDll, FOCLUA_API_VERSION);
        Teardown(false);
        return false;
    }
    if (!GameMemory::CreateFocLuaHeap())
    {
        SetCause("the FocLua heap could not be created");
        Teardown(false);
        return false;
    }
    sApi = *pApi;
    FocLuaRegistry::Reset();
    suBudgetPeak = 0;
    sbOpen = true;
    if (!BuildIndex())
    {
        SetCause("out of memory for the script index");
        Teardown(false);
        return false;
    }
    RedHeapStats kStats = {};
    RedGetHeapStats(GameMemory::FocLuaHeap, &kStats);
    LOG(LogEaw, Inform, "foclua: open, %u scripts indexed, heap cap %u KB, libs base coroutine string table",
        suScripts, kStats.uCap / 1024);
    return true;
}

void Close()
{
    if (!sbOpen)
    {
        return;
    }
    if (sbInEntry)
    {
        LOG(LogEaw, Error, "foclua: close refused, an entry of %s is running", spCurrent->acScript);
        return;
    }
    FocLuaRegistry::LogCounts("close");
    LOG(LogEaw, Inform, "foclua: close, budget peak %u of %u units per entry", (unsigned int)suBudgetPeak,
        (unsigned int)kBudget);
    Teardown(true);
}

const char* Cause()
{
    return sacCause;
}

bool IsOpen()
{
    return sbOpen;
}

const FocLuaApi& Api()
{
    return sApi;
}

int NewInstance(const char* pcScript)
{
    if (!sbOpen)
    {
        return 0;
    }
    int iSlot = -1;
    for (int i = 0; i < kInstances && iSlot < 0; ++i)
    {
        if (!saInstances[i].L)
        {
            iSlot = i;
        }
    }
    if (iSlot < 0)
    {
        LOG(LogEaw, Error, "foclua: no free instance for %s", pcScript);
        return 0;
    }
    Instance& rInstance = saInstances[iSlot];
    strncpy(rInstance.acScript, pcScript, sizeof(rInstance.acScript) - 1);
    rInstance.acScript[sizeof(rInstance.acScript) - 1] = '\0';
    const Instance* const pOuter = spCurrent;
    spCurrent = &rInstance;
    FocLua_State* L = sApi.open();
    if (!L)
    {
        LOG(LogEaw, Error, "foclua: no memory for a state for %s", pcScript);
        spCurrent = pOuter;
        return 0;
    }
    sApi.atpanic(L, Panic);
    if (sApi.cpcall(L, SetupInstance, 0) != 0)
    {
        LOG(LogEaw, Error, "foclua: the libraries for %s could not be opened", pcScript);
        sApi.close(L);
        spCurrent = pOuter;
        return 0;
    }
    spCurrent = pOuter;
    suGen = (suGen + 1) & 0x7FFFFFu;
    if (suGen == 0)
    {
        suGen = 1;
    }
    rInstance.uGen = suGen;
    rInstance.L = L;
    return (int)((suGen << 8) | (unsigned int)iSlot);
}

void CloseInstance(int iInstance)
{
    Instance* pInstance = Find(iInstance);
    if (pInstance && sbInEntry && pInstance == spCurrent)
    {
        LOG(LogEaw, Error, "foclua: close of %s refused, its entry is running", pInstance->acScript);
        return;
    }
    if (pInstance)
    {
        sApi.close(pInstance->L);
        pInstance->L = 0;
        pInstance->uGen = 0;
    }
}

FocLua_State* State(int iInstance)
{
    Instance* pInstance = Find(iInstance);
    return pInstance ? pInstance->L : 0;
}

Result RunChunk(int iInstance, const char* pcName, const void* pData, size_t uSize)
{
    Entry kEntry;
    kEntry.pcName = pcName;
    kEntry.pData = pData;
    kEntry.uSize = uSize;
    kEntry.pcFunction = 0;
    if (Refusal(pcName, pData, uSize))
    {
        kEntry.kResult.iStatus = FOCLUA_ERRSYNTAX;
        kEntry.kResult.bBudget = false;
        kEntry.kResult.bMissing = false;
        kEntry.kResult.bRefused = true;
        kEntry.kResult.bCompiled = false;
        return kEntry.kResult;
    }
    return Run(iInstance, kEntry);
}

Result CallGlobal(int iInstance, const char* pcFunction)
{
    Entry kEntry;
    kEntry.pcName = pcFunction;
    kEntry.pData = 0;
    kEntry.uSize = 0;
    kEntry.pcFunction = pcFunction;
    return Run(iInstance, kEntry);
}

}
