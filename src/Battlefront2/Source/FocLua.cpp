#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "FocLua.h"
#include "FocLuaApi.h"
#include "FocLuaObjects.h"
#include "FocLuaPlans.h"
#include "FocLuaThreads.h"

#include "GameMemory.h"
#include "pcCrash.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticClock.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Util/RedLog.h"

namespace FocLua
{

namespace
{

const unsigned int kNoSlot = 0xFFFFFFFFu;
const size_t kKeyMax = 260;
const unsigned int kEntryLines = 100;

struct Instance
{
    FocLua_State* L;
    unsigned int uGen;
    Kind eKind;
    unsigned int uEntries;
    unsigned int uRefusals;
    unsigned int uErrors;
    bool bEnded;
    char acScript[kKeyMax];
    char acDirectories[kKeyMax];
};

struct Entry
{
    const char* pcName;
    const void* pData;
    size_t uSize;
    const char* pcFunction;
    const Call* pCall;
    FocLua_CFunction pfnHost;
    void* pHostUd;
    bool bReadOnly;
    size_t uBudget;
    size_t uUsed;
    Result kResult;
};

struct Frame
{
    Instance* pInstance;
    bool bStopped;
    bool bExit;
    int iThread;
    unsigned int uLines;
    unsigned int uSuppressed;
    size_t uBudget;
    void* pHostUd;
    char acTraceback[2048];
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
Instance saInstances[kMaxInstances];
unsigned int suGen = 0;
Frame skFrame;
unsigned int suDepth = 0;
Peaks skPeaks;
size_t sauShare[kShares];
size_t suLoad = 0;
unsigned int suShareFrame = 0;
bool sbLoadRefused = false;
void (*spfnIdle)() = 0;
const char kDefaultDirectories[] = "Data\\Scripts\\Library\\;Data\\Scripts\\GameObject\\;Data\\Scripts\\FreeStore\\;"
                                   "Data\\Scripts\\Miscellaneous\\;Data\\Scripts\\Story\\";
const char* const kapcFolders[kKinds] = {
    0,
    "Data\\Scripts\\Miscellaneous\\",
    "Data\\Scripts\\Story\\",
    "Data\\Scripts\\AI\\",
    "Data\\Scripts\\Evaluators\\",
    "Data\\Scripts\\FreeStore\\",
};
const Share kaeShares[kKinds] = { kShareNone, kShareScoring, kShareStory, kShareAi, kShareAi, kShareAi };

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
    void* const pNew = pBlock ? RedTryReallocInHeap(GameMemory::FocLuaHeap, pBlock, uOld, uNew)
                              : RedTryAllocFromHeap(GameMemory::FocLuaHeap, uNew);
    return !pNew && uNew <= uOld ? pBlock : pNew;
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
    if (!suDepth)
    {
        return true;
    }
    if (skFrame.uLines < kEntryLines)
    {
        ++skFrame.uLines;
        return true;
    }
    ++skFrame.uSuppressed;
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
              skFrame.pInstance ? skFrame.pInstance->acScript : "setup", pcMessage ? pcMessage : "no message");
    sacMessage[sizeof(sacMessage) - 1] = '\0';
    LOG(LogEaw, Error, "%s", sacMessage);
    pcCrash::FatalMessageExit(sacMessage);
    return 0;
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

bool NameArg(FocLua_State* L, const char* pcFunction, char* acName, bool bStrict)
{
    const int iType = sApi.type(L, 1);
    if (iType != FOCLUA_TSTRING && (bStrict || iType != FOCLUA_TNUMBER))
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

int FindFile(FocLua_State* L, const char* pcName, const char* pcSuffix, const char** ppcRefusal)
{
    if (!BareName(pcName))
    {
        return -1;
    }
    const char* pcDirectories = skFrame.pInstance ? skFrame.pInstance->acDirectories : kDefaultDirectories;
    const size_t uName = strlen(pcName);
    const size_t uSuffix = strlen(pcSuffix);
    for (const char* p = pcDirectories; *p;)
    {
        const char* pcEnd = strchr(p, ';');
        const size_t uDirectory = pcEnd ? (size_t)(pcEnd - p) : strlen(p);
        char acKey[kKeyMax];
        sApi.charge(L, uDirectory + uName + uSuffix);
        if (uDirectory + uName + uSuffix < sizeof(acKey))
        {
            memcpy(acKey, p, uDirectory);
            memcpy(acKey + uDirectory, pcName, uName);
            memcpy(acKey + uDirectory + uName, pcSuffix, uSuffix + 1);
            const int iStatus = LoadKey(L, acKey, ppcRefusal);
            if (iStatus != -1)
            {
                return iStatus;
            }
        }
        p += uDirectory;
        if (*p == ';')
        {
            ++p;
        }
    }
    return -1;
}

int Require(FocLua_State* L)
{
    char acName[kKeyMax];
    if (!NameArg(L, "require", acName, true))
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
    sApi.pushvalue(L, 1);
    sApi.rawget(L, 2);
    if (sApi.toboolean(L, 3))
    {
        return 1;
    }
    sApi.settop(L, 2);
    const char* pcRefusal = 0;
    const int iStatus = FindFile(L, acName, ".lua", &pcRefusal);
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
    sApi.pushvalue(L, 1);
    sApi.pushvalue(L, 4);
    sApi.rawset(L, 2);
    sApi.settop(L, 4);
    return 1;
}

int LoadFile(FocLua_State* L)
{
    char acName[kKeyMax];
    const bool bName = NameArg(L, "loadfile", acName, false);
    sApi.settop(L, 1);
    const char* pcRefusal = 0;
    const int iStatus = bName ? FindFile(L, acName, "", &pcRefusal) : -1;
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
    const bool bName = NameArg(L, "dofile", acName, false);
    sApi.settop(L, 1);
    const char* pcRefusal = 0;
    const int iStatus = bName ? FindFile(L, acName, "", &pcRefusal) : -1;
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
    const Instance& rInstance = *static_cast<const Instance*>(sApi.touserdata(L, 1));
    sApi.openlibs(L);
    SetGlobal(L, "require", Require);
    SetGlobal(L, "loadfile", LoadFile);
    SetGlobal(L, "dofile", DoFile);
    FocLuaRegistry::Register(L);
    FocLuaThreads::Bind(L);
    if (rInstance.eKind != kKindLibrary)
    {
        FocLuaObjects::Bind(L);
    }
    sApi.settop(L, 0);
    return 0;
}

Instance* Find(int iInstance)
{
    const unsigned int uSlot = (unsigned int)iInstance & 0xFF;
    if (iInstance <= 0 || uSlot >= kMaxInstances)
    {
        return 0;
    }
    Instance& rInstance = saInstances[uSlot];
    return rInstance.L && rInstance.uGen == ((unsigned int)iInstance >> 8) ? &rInstance : 0;
}

void LogFailure(Instance& rInstance, const char* pcFunction, int iStatus, const char* pcMessage)
{
    if (skFrame.bStopped)
    {
        LOG(LogEaw, Warning, "foclua budget: %s %s", rInstance.acScript, pcFunction);
        return;
    }
    ++rInstance.uErrors;
    LOG(LogEaw, Error, "foclua error: %s %s status %d: %.1023s%s", rInstance.acScript, pcFunction, iStatus,
        pcMessage ? pcMessage : "(no message)", skFrame.acTraceback);
}

void StartBudget(FocLua_State* L, const Entry& rEntry)
{
    skFrame.uBudget = rEntry.uBudget;
    sApi.setbudget(L, rEntry.uBudget);
}

void StopBudget(FocLua_State* L, Entry& rEntry)
{
    int iStopped = 0;
    const size_t uUsed = sApi.budget(L, &iStopped);
    sApi.setbudget(L, 0);
    rEntry.uUsed += uUsed;
    skFrame.bStopped = skFrame.bStopped || iStopped != 0;
    rEntry.kResult.bBudget = skFrame.bStopped;
    skPeaks.uEntry = rEntry.uUsed > skPeaks.uEntry ? rEntry.uUsed : skPeaks.uEntry;
}

int RunEntry(FocLua_State* L)
{
    Entry* pEntry = static_cast<Entry*>(sApi.touserdata(L, 1));
    sApi.settop(L, 0);
    sApi.pushcclosure(L, TracebackHandler, 0);
    int iStatus = 0;
    const bool bChunk = !pEntry->pfnHost && !pEntry->pcFunction;
    if (pEntry->pfnHost)
    {
        skFrame.pHostUd = pEntry->pHostUd;
        sApi.pushcclosure(L, pEntry->pfnHost, 0);
    }
    else if (pEntry->pcFunction)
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
        StartBudget(L, *pEntry);
        iStatus = Load(L, pEntry->pcName, pEntry->pData, pEntry->uSize);
    }
    const Call* const pCall = pEntry->pCall;
    const int iArgs = iStatus == 0 && pCall && pCall->pfnPush ? pCall->pfnPush(L, pCall->pUd) : 0;
    const int iResults = pCall ? pCall->iResults : 0;
    if (iStatus == 0)
    {
        pEntry->kResult.bCompiled = true;
        if (!bChunk)
        {
            StartBudget(L, *pEntry);
        }
        iStatus = sApi.pcall(L, iArgs, iResults, 1);
    }
    StopBudget(L, *pEntry);
    if (skFrame.bStopped && iStatus == 0)
    {
        iStatus = FOCLUA_ERRRUN;
    }
    pEntry->kResult.iStatus = iStatus;
    if (iStatus == 0 && pCall && pCall->pfnRead)
    {
        pCall->pfnRead(L, pCall->pUd, iResults);
    }
    if (iStatus != 0 && pCall && pCall->pcError && pCall->uError)
    {
        const char* const pcMessage = skFrame.bStopped                     ? "budget"
                                      : sApi.type(L, -1) == FOCLUA_TSTRING ? sApi.tostring(L, -1)
                                                                            : "(no message)";
        _snprintf(pCall->pcError, pCall->uError - 1, "%.1023s%s", pcMessage, skFrame.acTraceback);
        pCall->pcError[pCall->uError - 1] = '\0';
    }
    else if (iStatus != 0)
    {
        LogFailure(*skFrame.pInstance, pEntry->pcFunction || pEntry->pfnHost ? pEntry->pcName : "main chunk", iStatus,
                   sApi.type(L, -1) == FOCLUA_TSTRING ? sApi.tostring(L, -1) : 0);
    }
    skFrame.pHostUd = 0;
    sApi.settop(L, 0);
    if (iStatus == FOCLUA_ERRMEM)
    {
        sApi.setgcthreshold(L, 0);
    }
    return 0;
}

void SyncShares()
{
    const unsigned int uFrame = GalacticClock::SyncFrame();
    if (uFrame == suShareFrame)
    {
        return;
    }
    suShareFrame = uFrame;
    memset(sauShare, 0, sizeof(sauShare));
    if (uFrame == 0)
    {
        suLoad = 0;
        sbLoadRefused = false;
    }
}

size_t OuterRoom()
{
    int iStopped = 0;
    const size_t uUsed = sApi.budget(skFrame.pInstance->L, &iStopped);
    return iStopped || uUsed >= skFrame.uBudget ? 0 : skFrame.uBudget - uUsed;
}

void AddUsed(Share eShare, size_t uUsed)
{
    if (eShare == kShareNone)
    {
        return;
    }
    size_t& rUsed = suShareFrame == 0 ? suLoad : sauShare[eShare];
    size_t& rPeak = suShareFrame == 0 ? skPeaks.uLoad : skPeaks.auShare[eShare];
    rUsed += uUsed;
    rPeak = rUsed > rPeak ? rUsed : rPeak;
}

bool ShareRefused(const Instance& rInstance, const char* pcWhat)
{
    const Share eShare = kaeShares[rInstance.eKind];
    if (FrameOpen(eShare))
    {
        return false;
    }
    if (suShareFrame != 0)
    {
        LOG(LogEaw, Error, "foclua: %s of %s refused, its share of frame %u is used up (%u units)", pcWhat,
            rInstance.acScript, suShareFrame, (unsigned int)sauShare[eShare]);
    }
    else if (!sbLoadRefused)
    {
        sbLoadRefused = true;
        LOG(LogEaw, Error, "foclua: %s of %s and every later script refused, loading has used %u of %u units", pcWhat,
            rInstance.acScript, (unsigned int)suLoad, (unsigned int)kLoadBudget);
    }
    return true;
}

Result Run(int iInstance, Entry& rEntry)
{
    memset(&rEntry.kResult, 0, sizeof(rEntry.kResult));
    rEntry.uUsed = 0;
    const char* const pcWhat = rEntry.pcFunction || rEntry.pfnHost ? rEntry.pcName : "main chunk";
    Instance* const pInstance = Find(iInstance);
    if (!pInstance)
    {
        LOG(LogEaw, Error, "foclua: instance %d is not live", iInstance);
        rEntry.kResult.iStatus = FOCLUA_ERRRUN;
        return rEntry.kResult;
    }
    if (pInstance->bEnded && !rEntry.bReadOnly)
    {
        rEntry.kResult.iStatus = FOCLUA_ERRRUN;
        rEntry.kResult.bExit = true;
        return rEntry.kResult;
    }
    const bool bNested = suDepth != 0;
    const size_t uRoom = bNested ? OuterRoom() : kBudget;
    if (bNested && (suDepth >= kMaxNested || pInstance->eKind != kKindEvaluator || pInstance->uEntries || !uRoom))
    {
        if (TakeScriptLine())
        {
            LOG(LogEaw, Error, "foclua: %s refused, an entry of %s is running", pcWhat, skFrame.pInstance->acScript);
        }
        rEntry.kResult.iStatus = FOCLUA_ERRRUN;
        return rEntry.kResult;
    }
    if (!bNested && !rEntry.bReadOnly && ShareRefused(*pInstance, pcWhat))
    {
        rEntry.kResult.iStatus = FOCLUA_ERRRUN;
        rEntry.kResult.bWaits = true;
        return rEntry.kResult;
    }
    const Frame kOuter = skFrame;
    memset(&skFrame, 0, sizeof(skFrame));
    skFrame.pInstance = pInstance;
    skFrame.iThread = -1;
    skFrame.uLines = bNested ? kOuter.uLines : 0;
    rEntry.uBudget = uRoom;
    ++pInstance->uEntries;
    ++suDepth;
    skPeaks.uNested = suDepth > skPeaks.uNested ? suDepth : skPeaks.uNested;
    const int iStatus = sApi.cpcall(pInstance->L, RunEntry, &rEntry);
    --suDepth;
    --pInstance->uEntries;
    if (iStatus != 0)
    {
        LOG(LogEaw, Error, "foclua error: %s host entry status %d", pInstance->acScript, iStatus);
        rEntry.kResult.iStatus = iStatus;
        StopBudget(pInstance->L, rEntry);
        sApi.settop(pInstance->L, 0);
    }
    if (skFrame.uSuppressed)
    {
        LOG(LogEaw, Warning, "foclua: %s %s: %u further script lines suppressed", pInstance->acScript, pcWhat,
            skFrame.uSuppressed);
    }
    rEntry.kResult.bExit = skFrame.bExit;
    pInstance->bEnded =
        pInstance->bEnded || (pInstance->eKind != kKindLibrary && (skFrame.bExit || skFrame.bStopped));
    const unsigned int uLines = skFrame.uLines;
    skFrame = kOuter;
    if (bNested)
    {
        skFrame.uLines = uLines;
        Charge(rEntry.uUsed);
        return rEntry.kResult;
    }
    if (!rEntry.bReadOnly)
    {
        AddUsed(kaeShares[pInstance->eKind], rEntry.uUsed);
    }
    if (spfnIdle)
    {
        spfnIdle();
    }
    return rEntry.kResult;
}

Entry HostEntry(const char* pcWhat, FocLua_CFunction pfnHost, void* pUd, bool bReadOnly)
{
    Entry kEntry = {};
    kEntry.pcName = pcWhat;
    kEntry.pfnHost = pfnHost;
    kEntry.pHostUd = pUd;
    kEntry.bReadOnly = bReadOnly;
    return kEntry;
}

void Teardown(bool bReport)
{
    for (unsigned int i = 0; i < kMaxInstances; ++i)
    {
        if (saInstances[i].L)
        {
            sApi.close(saInstances[i].L);
            saInstances[i].L = 0;
            saInstances[i].uGen = 0;
        }
        FocLuaThreads::Release(i);
    }
    FocLuaObjects::Reset();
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
    memset(&skPeaks, 0, sizeof(skPeaks));
    memset(&skFrame, 0, sizeof(skFrame));
    skFrame.iThread = -1;
    memset(sauShare, 0, sizeof(sauShare));
    suLoad = 0;
    suShareFrame = GalacticClock::SyncFrame();
    sbLoadRefused = false;
    spfnIdle = 0;
    sbOpen = true;
    RedHeapStats kStats = {};
    RedGetHeapStats(GameMemory::FocLuaHeap, &kStats);
    LOG(LogEaw, Inform, "foclua: open, heap cap %u KB, libs base coroutine string table", kStats.uCap / 1024);
    return true;
}

void Close()
{
    if (!sbOpen)
    {
        return;
    }
    if (suDepth)
    {
        LOG(LogEaw, Error, "foclua: close refused, an entry of %s is running", skFrame.pInstance->acScript);
        return;
    }
    FocLuaRegistry::LogCounts("close");
    LOG(LogEaw, Inform, "foclua: close, budget peak %u of %u units per entry", (unsigned int)skPeaks.uEntry,
        (unsigned int)kBudget);
    LOG(LogEaw, Inform,
        "foclua peaks: frame scoring %u story %u ai %u of %u, loading %u of %u, instances %u, nested %u, threads %u, "
        "events %u, handles %u",
        (unsigned int)skPeaks.auShare[kShareScoring], (unsigned int)skPeaks.auShare[kShareStory],
        (unsigned int)skPeaks.auShare[kShareAi], (unsigned int)kShareBudget, (unsigned int)skPeaks.uLoad,
        (unsigned int)kLoadBudget, skPeaks.uInstances, skPeaks.uNested, skPeaks.uThreads, skPeaks.uEvents,
        skPeaks.uHandles);
    LOG(LogEaw, Inform, "foclua peaks: shared keys %u depth %u entries %u bytes %u, waiting scoring calls %u",
        skPeaks.uSharedKeys, skPeaks.uSharedDepth, skPeaks.uSharedEntries, (unsigned int)skPeaks.uSharedBytes,
        skPeaks.uScoringCalls);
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

void* Reallocate(void* pBlock, size_t uOld, size_t uNew)
{
    return Realloc(pBlock, uOld, uNew);
}

bool BareName(const char* pcName)
{
    return pcName[0] && !strpbrk(pcName, "\\/:") && !strstr(pcName, "..");
}

bool ScriptKey(Kind eKind, const char* pcName, char* acKey, size_t uSize)
{
    const char* const pcFolder = kapcFolders[eKind];
    if (!pcFolder || !BareName(pcName) || strlen(pcFolder) + strlen(pcName) + 5 > uSize)
    {
        return false;
    }
    sprintf(acKey, "%s%s.lua", pcFolder, pcName);
    return FocVfs::ValidKey(acKey) && FocVfs::Exists(acKey);
}

int NewInstance(const char* pcScript, Kind eKind, const char* pcDirectories)
{
    if (!sbOpen)
    {
        return 0;
    }
    unsigned int uSlot = kNoSlot;
    unsigned int uLive = 1;
    for (unsigned int i = 0; i < kMaxInstances; ++i)
    {
        if (saInstances[i].L)
        {
            ++uLive;
        }
        else if (uSlot == kNoSlot)
        {
            uSlot = i;
        }
    }
    if (uSlot == kNoSlot)
    {
        LOG(LogEaw, Error, "foclua: no free instance for %s", pcScript);
        return 0;
    }
    Instance& rInstance = saInstances[uSlot];
    rInstance.eKind = eKind;
    rInstance.uEntries = 0;
    rInstance.uRefusals = 0;
    rInstance.uErrors = 0;
    rInstance.bEnded = false;
    strncpy(rInstance.acScript, pcScript, sizeof(rInstance.acScript) - 1);
    rInstance.acScript[sizeof(rInstance.acScript) - 1] = '\0';
    if (!pcDirectories && kapcFolders[eKind])
    {
        _snprintf(rInstance.acDirectories, sizeof(rInstance.acDirectories) - 1, "Data\\Scripts\\Library\\;%s",
                  kapcFolders[eKind]);
    }
    else
    {
        strncpy(rInstance.acDirectories, pcDirectories ? pcDirectories : kDefaultDirectories,
                sizeof(rInstance.acDirectories) - 1);
    }
    rInstance.acDirectories[sizeof(rInstance.acDirectories) - 1] = '\0';
    Instance* const pOuter = skFrame.pInstance;
    skFrame.pInstance = &rInstance;
    FocLua_State* L = sApi.open();
    if (!L)
    {
        LOG(LogEaw, Error, "foclua: no memory for a state for %s", pcScript);
        skFrame.pInstance = pOuter;
        return 0;
    }
    sApi.atpanic(L, Panic);
    if (sApi.cpcall(L, SetupInstance, &rInstance) != 0)
    {
        LOG(LogEaw, Error, "foclua: the libraries for %s could not be opened", pcScript);
        sApi.close(L);
        skFrame.pInstance = pOuter;
        return 0;
    }
    skFrame.pInstance = pOuter;
    suGen = (suGen + 1) & 0x7FFFFFu;
    if (suGen == 0)
    {
        suGen = 1;
    }
    rInstance.uGen = suGen;
    rInstance.L = L;
    skPeaks.uInstances = uLive > skPeaks.uInstances ? uLive : skPeaks.uInstances;
    return (int)((suGen << 8) | uSlot);
}

void CloseInstance(int iInstance)
{
    Instance* pInstance = Find(iInstance);
    if (pInstance && pInstance->uEntries)
    {
        LOG(LogEaw, Error, "foclua: close of %s refused, its entry is running", pInstance->acScript);
        return;
    }
    if (pInstance)
    {
        sApi.close(pInstance->L);
        pInstance->L = 0;
        FocLuaThreads::Release((unsigned int)(pInstance - saInstances));
        FocLuaObjects::Release((unsigned int)(pInstance - saInstances));
        FocLuaPlans::Release((unsigned int)(pInstance - saInstances));
    }
}

FocLua_State* State(int iInstance)
{
    Instance* pInstance = Find(iInstance);
    return pInstance ? pInstance->L : 0;
}

const char* ScriptName(int iInstance)
{
    const Instance* const pInstance = Find(iInstance);
    return pInstance ? pInstance->acScript : "";
}

unsigned int SlotOf(int iInstance)
{
    const Instance* const pInstance = Find(iInstance);
    return pInstance ? (unsigned int)(pInstance - saInstances) : kNoSlot;
}

Share ShareOf(int iInstance)
{
    const Instance* const pInstance = Find(iInstance);
    return pInstance ? kaeShares[pInstance->eKind] : kShareNone;
}

size_t FrameUsed(Share eShare)
{
    SyncShares();
    return eShare == kShareNone ? 0 : suShareFrame == 0 ? suLoad : sauShare[eShare];
}

bool FrameOpen(Share eShare)
{
    SyncShares();
    if (eShare == kShareNone)
    {
        return true;
    }
    return suShareFrame == 0 ? suLoad + kBudget <= kLoadBudget : sauShare[eShare] + kBudget <= kShareBudget;
}

bool Running()
{
    return suDepth != 0;
}

void SetIdle(void (*pfnIdle)())
{
    spfnIdle = pfnIdle;
}

Result RunChunk(int iInstance, const char* pcName, const void* pData, size_t uSize)
{
    Entry kEntry = {};
    kEntry.pcName = pcName;
    kEntry.pData = pData;
    kEntry.uSize = uSize;
    if (Refusal(pcName, pData, uSize))
    {
        kEntry.kResult.iStatus = FOCLUA_ERRSYNTAX;
        kEntry.kResult.bRefused = true;
        return kEntry.kResult;
    }
    return Run(iInstance, kEntry);
}

Result CallGlobal(int iInstance, const char* pcFunction)
{
    Entry kEntry = {};
    kEntry.pcName = pcFunction;
    kEntry.pcFunction = pcFunction;
    return Run(iInstance, kEntry);
}

Result CallWith(int iInstance, const Call& kCall)
{
    Entry kEntry = {};
    kEntry.pcName = kCall.pcFunction;
    kEntry.pcFunction = kCall.pcFunction;
    kEntry.pCall = &kCall;
    if (kCall.pcError && kCall.uError)
    {
        kCall.pcError[0] = '\0';
    }
    return Run(iInstance, kEntry);
}

Result CallHost(int iInstance, const char* pcWhat, FocLua_CFunction pfnHost, void* pUd)
{
    Entry kEntry = HostEntry(pcWhat, pfnHost, pUd, false);
    return Run(iInstance, kEntry);
}

Result ReadHost(int iInstance, const char* pcWhat, FocLua_CFunction pfnHost, void* pUd)
{
    Entry kEntry = HostEntry(pcWhat, pfnHost, pUd, true);
    return Run(iInstance, kEntry);
}

void* HostData()
{
    return skFrame.pHostUd;
}

unsigned int CurrentSlot()
{
    return skFrame.pInstance ? (unsigned int)(skFrame.pInstance - saInstances) : kNoSlot;
}

Kind CurrentKind()
{
    return skFrame.pInstance ? skFrame.pInstance->eKind : kKindLibrary;
}

const char* CurrentScript()
{
    return skFrame.pInstance ? skFrame.pInstance->acScript : "";
}

int CurrentThread()
{
    return skFrame.iThread;
}

void SetThread(int iThread)
{
    skFrame.iThread = iThread;
    skFrame.acTraceback[0] = '\0';
}

void RequestExit()
{
    skFrame.bExit = true;
}

bool ExitRequested()
{
    return skFrame.bExit;
}

bool Charge(size_t uUnits)
{
    return !suDepth || sApi.chargequiet(skFrame.pInstance->L, uUnits) != 0;
}

bool Stopped()
{
    return !Charge(0);
}

bool FirstRefusal(unsigned int uSlot, unsigned int uRefusal)
{
    if (uSlot >= kMaxInstances || (saInstances[uSlot].uRefusals & uRefusal))
    {
        return false;
    }
    saInstances[uSlot].uRefusals |= uRefusal;
    return true;
}

int Reject(const char* pcFormat, ...)
{
    RequestExit();
    ++skFrame.pInstance->uErrors;
    if (FirstRefusal(CurrentSlot(), kRefusedCall))
    {
        char acText[256];
        va_list kArgs;
        va_start(kArgs, pcFormat);
        _vsnprintf(acText, sizeof(acText) - 1, pcFormat, kArgs);
        va_end(kArgs);
        acText[sizeof(acText) - 1] = '\0';
        LOG(LogEaw, Error, "foclua: %s ends, a call was rejected: %s", skFrame.pInstance->acScript, acText);
    }
    return 0;
}

int TracebackHandler(FocLua_State* L)
{
    if (skFrame.acTraceback[0] == '\0')
    {
        sApi.traceback(L, 1, skFrame.acTraceback, sizeof(skFrame.acTraceback));
    }
    return 1;
}

void LogThreadError(const char* pcFunction, const char* pcMessage)
{
    ++skFrame.pInstance->uErrors;
    if (TakeScriptLine())
    {
        LOG(LogEaw, Error, "foclua error: %s thread %d %s: %.1023s%s", skFrame.pInstance->acScript, skFrame.iThread,
            pcFunction, pcMessage, skFrame.acTraceback);
    }
}

unsigned int Errors(int iInstance)
{
    const unsigned int uSlot = (unsigned int)iInstance & 0xFF;
    return iInstance > 0 && uSlot < kMaxInstances && saInstances[uSlot].uGen == ((unsigned int)iInstance >> 8)
               ? saInstances[uSlot].uErrors
               : 0;
}

Peaks& EditPeaks()
{
    return skPeaks;
}

const Peaks& GetPeaks()
{
    return skPeaks;
}

}
