#include <string.h>

#include "FocLuaThreads.h"

#include "FocLua.h"
#include "FocLuaApi.h"
#include "EawFL/GalacticClock.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char kThreads[] = "openswbf2.threads";
const char kStarts[] = "openswbf2.threadstarts";
const char kValues[] = "openswbf2.threadvalues";

struct Event
{
    char acFunction[FocLuaThreads::kMaxName];
    FocLuaThreads::Param akParams[FocLuaThreads::kMaxParams];
    unsigned int uParams;
    bool bGone;
};

struct Slot
{
    char* pcFunction;
    bool bLive;
    bool bStarted;
    Event* pEvents;
    unsigned int uRoom;
    unsigned int uEvent;
    unsigned int uParam;
    unsigned int uTail;
};

struct Table
{
    Slot* pSlots;
    unsigned int uSlots;
    unsigned int uRoom;
};

struct PumpCall
{
    bool bGate;
    bool bDue;
};

Table saTables[FocLua::kMaxInstances];

const FocLuaApi& Api()
{
    return FocLua::Api();
}

Table& Current()
{
    return saTables[FocLua::CurrentSlot()];
}

Slot* CurrentThread()
{
    const int iThread = FocLua::CurrentThread();
    Table& rTable = Current();
    return iThread >= 0 && (unsigned int)iThread < rTable.uSlots && rTable.pSlots[iThread].bLive
               ? &rTable.pSlots[iThread]
               : 0;
}

void FreeEvents(Slot& rSlot)
{
    FocLua::Reallocate(rSlot.pEvents, rSlot.uRoom * sizeof(Event), 0);
    rSlot.pEvents = 0;
    rSlot.uRoom = 0;
    rSlot.uEvent = 0;
    rSlot.uParam = 0;
    rSlot.uTail = 0;
}

void PushTable(FocLua_State* L, const char* pcKey)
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
}

void Forget(FocLua_State* L, const char* pcKey, unsigned int uThread)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, pcKey);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    if (rApi.type(L, -1) == FOCLUA_TTABLE)
    {
        rApi.pushnil(L);
        rApi.rawseti(L, -2, (int)uThread + 1);
    }
    rApi.settop(L, -2);
}

void End(FocLua_State* L, unsigned int uThread)
{
    Slot& rSlot = Current().pSlots[uThread];
    rSlot.bLive = false;
    FreeEvents(rSlot);
    Forget(L, kThreads, uThread);
    Forget(L, kStarts, uThread);
    Forget(L, kValues, uThread);
}

int Add(Table& rTable, const char* pcFunction, size_t uLength)
{
    if (rTable.uSlots == rTable.uRoom)
    {
        const unsigned int uRoom = rTable.uRoom ? rTable.uRoom * 2 : 8;
        Slot* const pSlots = static_cast<Slot*>(
            FocLua::Reallocate(rTable.pSlots, rTable.uRoom * sizeof(Slot), uRoom * sizeof(Slot)));
        if (!pSlots)
        {
            return -1;
        }
        rTable.pSlots = pSlots;
        rTable.uRoom = uRoom;
    }
    char* const pcName = static_cast<char*>(FocLua::Reallocate(0, 0, uLength + 1));
    if (!pcName)
    {
        return -1;
    }
    memcpy(pcName, pcFunction, uLength);
    pcName[uLength] = '\0';
    Slot& rSlot = rTable.pSlots[rTable.uSlots];
    memset(&rSlot, 0, sizeof(rSlot));
    rSlot.pcFunction = pcName;
    rSlot.bLive = true;
    FocLua::Peaks& rPeaks = FocLua::EditPeaks();
    rPeaks.uThreads = rTable.uSlots + 1 > rPeaks.uThreads ? rTable.uSlots + 1 : rPeaks.uThreads;
    return (int)rTable.uSlots++;
}

bool LuaFunction(FocLua_State* L, int iIndex)
{
    return Api().type(L, iIndex) == FOCLUA_TFUNCTION && !Api().iscfunction(L, iIndex);
}

int CreateThread(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("Create_Thread expects a function name");
    }
    const char* const pcName = rApi.tostring(L, 1);
    const size_t uLength = rApi.strlen(L, 1);
    rApi.charge(L, uLength + 1);
    rApi.pushvalue(L, 1);
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    if (memchr(pcName, 0, uLength) || !LuaFunction(L, -1))
    {
        return FocLua::Reject("Create_Thread: %.64s is not a script function", pcName);
    }
    rApi.settop(L, -2);
    Table& rTable = Current();
    if (rTable.uSlots >= FocLua::kMaxThreads)
    {
        return FocLua::Reject("Create_Thread: the script has made %u threads", FocLua::kMaxThreads);
    }
    const unsigned int uThread = rTable.uSlots;
    if (rApi.gettop(L) >= 2)
    {
        PushTable(L, kStarts);
        rApi.pushvalue(L, 2);
        rApi.rawseti(L, -2, (int)uThread + 1);
    }
    if (Add(rTable, pcName, uLength) < 0)
    {
        return FocLua::Reject("Create_Thread: out of memory");
    }
    rApi.pushnumber(L, (FocLua_Number)uThread);
    return 1;
}

int CreateThreadCall(FocLua_State* L)
{
    Api().remove(L, 1);
    return CreateThread(L);
}

int Kill(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    Table& rTable = Current();
    if (rApi.type(L, 1) != FOCLUA_TNUMBER)
    {
        return 0;
    }
    const FocLua_Number dId = rApi.tonumber(L, 1);
    if (!(dId >= 0 && dId < (FocLua_Number)rTable.uSlots))
    {
        return 0;
    }
    const unsigned int uThread = (unsigned int)dId;
    if ((FocLua_Number)uThread == dId && (int)uThread != FocLua::CurrentThread() && rTable.pSlots[uThread].bLive)
    {
        End(L, uThread);
    }
    return 0;
}

int KillAll(FocLua_State* L)
{
    Table& rTable = Current();
    Api().charge(L, rTable.uSlots);
    for (unsigned int i = 0; i < rTable.uSlots; ++i)
    {
        if ((int)i != FocLua::CurrentThread() && rTable.pSlots[i].bLive)
        {
            End(L, i);
        }
    }
    return 0;
}

bool KnownThread(FocLua_Number dId)
{
    return dId > -1 && dId < (FocLua_Number)Current().uSlots && Current().uSlots;
}

int IsThreadActive(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || rApi.type(L, 1) != FOCLUA_TNUMBER)
    {
        return FocLua::Reject("Is_Thread_Active expects one thread id");
    }
    rApi.pushboolean(L, KnownThread(rApi.tonumber(L, 1)) ? 1 : 0);
    return 1;
}

int GetName(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, 1) != FOCLUA_TNUMBER)
    {
        return FocLua::Reject("Get_Name expects a thread id");
    }
    const FocLua_Number dId = rApi.tonumber(L, 1);
    const Slot* const pSlot = KnownThread(dId) ? &Current().pSlots[(int)dId] : 0;
    rApi.pushstring(L, pSlot && pSlot->bLive ? pSlot->pcFunction : "");
    return 1;
}

int ThreadId(FocLua_State* L)
{
    Api().pushnumber(L, (FocLua_Number)FocLua::CurrentThread());
    return 1;
}

int GetEvent(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    Slot* const pSlot = CurrentThread();
    while (pSlot && pSlot->uEvent != pSlot->uTail)
    {
        Event& rEvent = pSlot->pEvents[pSlot->uEvent++ % pSlot->uRoom];
        rApi.pushstring(L, rEvent.acFunction);
        rApi.rawget(L, FOCLUA_GLOBALSINDEX);
        if (rApi.type(L, -1) == FOCLUA_TFUNCTION)
        {
            return 1;
        }
        rApi.settop(L, -2);
        rEvent.bGone = true;
        rApi.charge(L, 1);
    }
    return 0;
}

void PushParam(FocLua_State* L, const FocLuaThreads::Param& kParam)
{
    const FocLuaApi& rApi = Api();
    if (kParam.iType == FOCLUA_TNUMBER)
    {
        rApi.pushnumber(L, kParam.dValue);
    }
    else if (kParam.iType == FOCLUA_TBOOLEAN)
    {
        rApi.pushboolean(L, kParam.dValue != 0);
    }
    else if (kParam.iType == FOCLUA_TUSERDATA)
    {
        FocLuaObjects::Push(L, kParam.kHandle);
    }
    else
    {
        rApi.pushnil(L);
    }
}

int GetEventParams(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    Slot* const pSlot = CurrentThread();
    while (pSlot && pSlot->uParam != pSlot->uTail)
    {
        rApi.charge(L, FocLua::kChargePerItemLookedAt);
        const Event kEvent = pSlot->pEvents[pSlot->uParam++ % pSlot->uRoom];
        if (kEvent.bGone)
        {
            continue;
        }
        if (!kEvent.uParams)
        {
            return 0;
        }
        rApi.newtable(L);
        for (unsigned int i = 0; i < kEvent.uParams; ++i)
        {
            PushParam(L, kEvent.akParams[i]);
            rApi.rawseti(L, -2, (int)i + 1);
        }
        return 1;
    }
    return 0;
}

int GetEventReset(FocLua_State* L)
{
    Table& rTable = Current();
    Api().charge(L, rTable.uSlots);
    for (unsigned int i = 0; i < rTable.uSlots; ++i)
    {
        FreeEvents(rTable.pSlots[i]);
    }
    return 0;
}

bool ReadValues(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, kValues);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        return false;
    }
    rApi.rawgeti(L, -1, FocLua::CurrentThread() + 1);
    return rApi.type(L, -1) == FOCLUA_TTABLE;
}

int ThreadValueGet(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("ThreadValue expects one string");
    }
    if (!CurrentThread() || !ReadValues(L))
    {
        return 0;
    }
    rApi.pushvalue(L, 1);
    rApi.rawget(L, -2);
    return rApi.type(L, -1) == FOCLUA_TNIL ? 0 : 1;
}

int ThreadValueCall(FocLua_State* L)
{
    Api().remove(L, 1);
    return ThreadValueGet(L);
}

int ThreadValueSet(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 2 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        return FocLua::Reject("ThreadValue.Set expects a string and a value");
    }
    if (!CurrentThread())
    {
        return 0;
    }
    if (!ReadValues(L))
    {
        rApi.settop(L, 2);
        PushTable(L, kValues);
        rApi.newtable(L);
        rApi.pushvalue(L, -1);
        rApi.rawseti(L, -3, FocLua::CurrentThread() + 1);
    }
    rApi.pushvalue(L, 1);
    rApi.pushvalue(L, 2);
    rApi.rawset(L, -3);
    return 0;
}

int ThreadValueReset(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    rApi.pushstring(L, kValues);
    rApi.pushnil(L);
    rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    return 0;
}

void Resume(FocLua_State* L, unsigned int uThread)
{
    const FocLuaApi& rApi = Api();
    const int iTop = rApi.gettop(L);
    PushTable(L, kThreads);
    rApi.rawgeti(L, -1, (int)uThread + 1);
    FocLua_State* pThread = rApi.tothread(L, -1);
    if (!pThread)
    {
        rApi.settop(L, -2);
        pThread = rApi.newthread(L);
        rApi.pushvalue(L, -1);
        rApi.rawseti(L, -3, (int)uThread + 1);
    }
    const char* const pcFunction = Current().pSlots[uThread].pcFunction;
    FocLua::SetThread((int)uThread);
    int iStatus = 0;
    int iArgs = 0;
    bool bCallable = true;
    if (rApi.finished(pThread))
    {
        rApi.settop(pThread, 0);
        rApi.pushcclosure(L, FocLua::TracebackHandler, 0);
        rApi.pushstring(L, pcFunction);
        rApi.rawget(L, FOCLUA_GLOBALSINDEX);
        bCallable = LuaFunction(L, -1);
        iArgs = 0;
        if (!Current().pSlots[uThread].bStarted)
        {
            PushTable(L, kStarts);
            rApi.rawgeti(L, -1, (int)uThread + 1);
            rApi.remove(L, -2);
            iArgs = rApi.type(L, -1) == FOCLUA_TNIL ? 0 : 1;
            rApi.settop(L, iArgs ? -1 : -2);
            Forget(L, kStarts, uThread);
            Current().pSlots[uThread].bStarted = true;
        }
        rApi.xmove(L, pThread, 2 + iArgs);
    }
    bool bKeep = false;
    if (bCallable)
    {
        iStatus = rApi.resume(pThread, L, iArgs, 1);
        const int iLeft = rApi.gettop(pThread);
        bKeep = iStatus == 0 && iLeft > (rApi.finished(pThread) ? 1 : 0) &&
                rApi.type(pThread, -1) == FOCLUA_TBOOLEAN && rApi.toboolean(pThread, -1);
    }
    if (FocLua::Stopped())
    {
        FocLua::SetThread(-1);
        rApi.charge(L, 1);
        return;
    }
    if (!bCallable)
    {
        FocLua::LogThreadError(pcFunction, "it is no longer a script function");
    }
    else if (iStatus != 0)
    {
        FocLua::LogThreadError(pcFunction, rApi.type(pThread, -1) == FOCLUA_TSTRING ? rApi.tostring(pThread, -1)
                                                                                     : "(no message)");
    }
    FocLua::SetThread(-1);
    if (bKeep)
    {
        rApi.settop(pThread, 0);
    }
    else
    {
        End(L, uThread);
    }
    rApi.settop(L, iTop);
}

int PumpEntry(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    PumpCall& rCall = *static_cast<PumpCall*>(FocLua::HostData());
    const double dNow = FocLuaThreads::Seconds();
    if (rCall.bGate)
    {
        rApi.pushstring(L, "ServiceRate");
        rApi.rawget(L, FOCLUA_GLOBALSINDEX);
        rApi.pushstring(L, "LastService");
        rApi.rawget(L, FOCLUA_GLOBALSINDEX);
        rCall.bDue = rApi.type(L, 1) == FOCLUA_TNUMBER &&
                     (rApi.type(L, 2) != FOCLUA_TNUMBER || rApi.tonumber(L, 1) < dNow - rApi.tonumber(L, 2));
        rApi.settop(L, 0);
        if (!rCall.bDue)
        {
            return 0;
        }
    }
    for (unsigned int i = 0; i < Current().uSlots && !FocLua::ExitRequested(); ++i)
    {
        rApi.charge(L, 1);
        if (Current().pSlots[i].bLive)
        {
            Resume(L, i);
        }
    }
    if (rCall.bGate && !FocLua::ExitRequested())
    {
        rApi.pushstring(L, "LastService");
        rApi.pushnumber(L, (FocLua_Number)dNow);
        rApi.rawset(L, FOCLUA_GLOBALSINDEX);
    }
    return 0;
}

FocLuaThreads::Pumped Run(int iInstance, bool bGate, bool* pbBudget)
{
    if (!FocLua::State(iInstance))
    {
        return FocLuaThreads::kEnded;
    }
    if (FocLua::Running() || !FocLua::FrameOpen(FocLua::ShareOf(iInstance)))
    {
        return FocLuaThreads::kWaits;
    }
    PumpCall kCall = { bGate, true };
    const FocLua::Result kResult = FocLua::CallHost(iInstance, "pump", PumpEntry, &kCall);
    if (pbBudget)
    {
        *pbBudget = kResult.bBudget;
    }
    if (kResult.iStatus != 0 || kResult.bExit)
    {
        LOG(LogEaw, Inform, "foclua: %s has ended%s", FocLua::ScriptName(iInstance),
            kResult.bBudget ? ", a pass used up its budget" : kResult.iStatus ? ", its pump failed" : "");
        FocLua::CloseInstance(iInstance);
        return FocLuaThreads::kEnded;
    }
    return kCall.bDue ? FocLuaThreads::kRan : FocLuaThreads::kNotDue;
}

const FocLuaRegistry::Member skaThreadMembers[] = {
    { "Create", CreateThread },
    { "Kill", Kill },
    { "Kill_All", KillAll },
    { "Is_Thread_Active", IsThreadActive },
    { "Get_Name", GetName },
    { "Get_Current_ID", ThreadId },
};

const FocLuaRegistry::Member skaEventMembers[] = {
    { "Params", GetEventParams },
    { "Reset", GetEventReset },
};

const FocLuaRegistry::Member skaValueMembers[] = {
    { "Get", ThreadValueGet },
    { "Set", ThreadValueSet },
    { "Reset", ThreadValueReset },
};
}

void FocLuaThreads::Bind(FocLua_State* L)
{
    const unsigned int uMembers = sizeof(skaThreadMembers) / sizeof(skaThreadMembers[0]);
    FocLuaRegistry::SetObject(L, "Create_Thread", CreateThreadCall, skaThreadMembers, uMembers);
    FocLuaRegistry::SetObject(L, "Thread", 0, skaThreadMembers, uMembers);
    FocLuaRegistry::SetObject(L, "GetThreadID", ThreadId, 0, 0);
    FocLuaRegistry::SetObject(L, "GetEvent", GetEvent, skaEventMembers,
                              sizeof(skaEventMembers) / sizeof(skaEventMembers[0]));
    FocLuaRegistry::SetObject(L, "ThreadValue", ThreadValueCall, skaValueMembers,
                              sizeof(skaValueMembers) / sizeof(skaValueMembers[0]));
}

void FocLuaThreads::Release(unsigned int uSlot)
{
    Table& rTable = saTables[uSlot];
    for (unsigned int i = 0; i < rTable.uSlots; ++i)
    {
        Slot& rSlot = rTable.pSlots[i];
        FreeEvents(rSlot);
        FocLua::Reallocate(rSlot.pcFunction, strlen(rSlot.pcFunction) + 1, 0);
    }
    FocLua::Reallocate(rTable.pSlots, rTable.uRoom * sizeof(Slot), 0);
    memset(&rTable, 0, sizeof(rTable));
}

int FocLuaThreads::Create(int iInstance, const char* pcFunction)
{
    const unsigned int uSlot = FocLua::SlotOf(iInstance);
    if (uSlot >= FocLua::kMaxInstances || saTables[uSlot].uSlots >= FocLua::kMaxThreads)
    {
        return -1;
    }
    return Add(saTables[uSlot], pcFunction, strlen(pcFunction));
}

FocLuaThreads::Pumped FocLuaThreads::Pump(int iInstance, bool* pbBudget)
{
    return Run(iInstance, false, pbBudget);
}

FocLuaThreads::Pumped FocLuaThreads::Service(int iInstance, bool* pbBudget)
{
    return Run(iInstance, true, pbBudget);
}

bool FocLuaThreads::Signal(int iInstance, const char* pcFunction, const Param* pParams, unsigned int uParams)
{
    const unsigned int uSlot = FocLua::SlotOf(iInstance);
    if (uSlot >= FocLua::kMaxInstances || uParams > kMaxParams || strlen(pcFunction) >= kMaxName)
    {
        return false;
    }
    Table& rTable = saTables[uSlot];
    bool bAll = true;
    for (unsigned int i = 0; i < rTable.uSlots; ++i)
    {
        Slot& rSlot = rTable.pSlots[i];
        if (!rSlot.bLive)
        {
            continue;
        }
        const unsigned int uOldest = rSlot.uTail - rSlot.uEvent > rSlot.uTail - rSlot.uParam ? rSlot.uEvent : rSlot.uParam;
        const unsigned int uQueued = rSlot.uTail - uOldest;
        if (uQueued == rSlot.uRoom && uQueued < FocLua::kMaxEvents)
        {
            const unsigned int uRoom = uQueued ? uQueued * 2 : 8;
            Event* const pEvents = static_cast<Event*>(FocLua::Reallocate(0, 0, uRoom * sizeof(Event)));
            if (pEvents)
            {
                for (unsigned int u = 0; u < uQueued; ++u)
                {
                    pEvents[u] = rSlot.pEvents[(uOldest + u) % rSlot.uRoom];
                }
                FocLua::Reallocate(rSlot.pEvents, rSlot.uRoom * sizeof(Event), 0);
                rSlot.pEvents = pEvents;
                rSlot.uRoom = uRoom;
                rSlot.uEvent -= uOldest;
                rSlot.uParam -= uOldest;
                rSlot.uTail -= uOldest;
            }
        }
        if (uQueued >= rSlot.uRoom)
        {
            bAll = false;
            if (FocLua::FirstRefusal(uSlot, FocLua::kRefusedEvent))
            {
                LOG(LogEaw, Warning, "foclua: %s thread %u has %u unread events, later ones are dropped",
                    FocLua::ScriptName(iInstance), i, uQueued);
            }
            continue;
        }
        Event& rEvent = rSlot.pEvents[rSlot.uTail++ % rSlot.uRoom];
        memset(&rEvent, 0, sizeof(rEvent));
        strcpy(rEvent.acFunction, pcFunction);
        if (uParams)
        {
            memcpy(rEvent.akParams, pParams, uParams * sizeof(Param));
        }
        rEvent.uParams = uParams;
        FocLua::Peaks& rPeaks = FocLua::EditPeaks();
        rPeaks.uEvents = uQueued + 1 > rPeaks.uEvents ? uQueued + 1 : rPeaks.uEvents;
    }
    return bAll;
}

unsigned int FocLuaThreads::Threads(int iInstance)
{
    const unsigned int uSlot = FocLua::SlotOf(iInstance);
    return uSlot < FocLua::kMaxInstances ? saTables[uSlot].uSlots : 0;
}

bool FocLuaThreads::Live(int iInstance, unsigned int uThread)
{
    const unsigned int uSlot = FocLua::SlotOf(iInstance);
    return uSlot < FocLua::kMaxInstances && uThread < saTables[uSlot].uSlots && saTables[uSlot].pSlots[uThread].bLive;
}

double FocLuaThreads::Seconds()
{
    const unsigned int uFrame =
        FocLua::CurrentKind() == FocLua::kKindStory ? GalacticClock::SyncFrame() : GalacticClock::ModeFrame();
    const float fSeconds = (float)uFrame * (1.0f / 30.0f);
    return (double)fSeconds;
}
