#include <math.h>
#include <stdio.h>
#include <string.h>

#include "FocLuaStory.h"

#include "FocLua.h"
#include "FocLuaApi.h"
#include "FocLuaObjects.h"
#include "FocLuaThreads.h"

#include "EawFL/FocVfs.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const size_t kChargePerCall = 16;

struct Tokens
{
    unsigned int uCount;
    unsigned int uSize;
    char acText[GalacticStory::kMaxTokens * GalacticStory::kNameSize];
};

Tokens skTokens;

const FocLuaApi& Api()
{
    return FocLua::Api();
}

bool PlotAlive(const FocLuaObjects::Handle& kHandle)
{
    return GalacticStory::PlotOf(kHandle.uSerial) != 0;
}

bool EventAlive(const FocLuaObjects::Handle& kHandle)
{
    const GalacticStory::Plot* const pPlot = GalacticStory::PlotOf(kHandle.uSerial);
    return pPlot && kHandle.uIndex >= pPlot->uFirst && kHandle.uIndex - pPlot->uFirst < pPlot->uEvents;
}

bool ReadName(FocLua_State* L, int iArg)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, iArg) != FOCLUA_TSTRING)
    {
        return false;
    }
    rApi.charge(L, rApi.strlen(L, iArg) + 1);
    return true;
}

bool SelfPlot(FocLua_State* L, FocLuaObjects::Handle* pHandle)
{
    const bool bLive = FocLuaObjects::Self(L, FocLuaObjects::kStoryPlot, pHandle);
    if (!bLive)
    {
        LOG(LogEaw, Warning, "focstory: %s uses a plot that is gone", FocLua::CurrentScript());
    }
    return bLive && FocLua::Charge(kChargePerCall);
}

bool SelfEvent(FocLua_State* L, FocLuaObjects::Handle* pHandle)
{
    const bool bLive = FocLuaObjects::Self(L, FocLuaObjects::kStoryEvent, pHandle);
    if (!bLive)
    {
        LOG(LogEaw, Warning, "focstory: %s uses an event that is gone", FocLua::CurrentScript());
    }
    return bLive && FocLua::Charge(kChargePerCall);
}

int StoryEvent(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const int iArgs = rApi.gettop(L);
    FocLuaObjects::Handle kObject = {};
    const bool bObject = iArgs == 2 && rApi.type(L, 2) != FOCLUA_TNIL;
    if (iArgs < 1 || iArgs > 2 || !ReadName(L, 1) ||
        (bObject && (!FocLuaObjects::Read(L, 2, &kObject) ||
                     (kObject.uKind != FocLuaObjects::kPlanet && kObject.uKind != FocLuaObjects::kObject))))
    {
        return FocLua::Reject("Story_Event expects a name and an optional game object");
    }
    if (FocLua::Charge(kChargePerCall + GalacticStory::Events()) && !bObject)
    {
        GalacticStory::AiNotice(rApi.tostring(L, 1));
    }
    return 0;
}

int GetStoryPlot(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || !ReadName(L, 1))
    {
        return FocLua::Reject("Get_Story_Plot expects one file name");
    }
    FocLua::Charge(kChargePerCall + GalacticStory::kMaxPlots);
    const GalacticStory::Plot* const pPlot = GalacticStory::PlotNamed(rApi.tostring(L, 1));
    if (!pPlot)
    {
        LOG(LogEaw, Warning, "focstory: %s asks for the plot %.127s, which is not loaded", FocLua::CurrentScript(),
            rApi.tostring(L, 1));
        return 0;
    }
    const FocLuaObjects::Handle kHandle = { FocLuaObjects::kStoryPlot, 0, pPlot->uSerial };
    FocLuaObjects::Push(L, kHandle);
    return 1;
}

int SwitchPlot(FocLua_State* L, bool bActive)
{
    FocLuaObjects::Handle kHandle;
    if (bActive && Api().gettop(L))
    {
        return FocLua::Reject("Activate of a story plot takes no argument");
    }
    if (SelfPlot(L, &kHandle))
    {
        GalacticStory::SwitchPlot(kHandle.uSerial, bActive);
    }
    return 0;
}

int PlotActivate(FocLua_State* L)
{
    return SwitchPlot(L, true);
}

int PlotSuspend(FocLua_State* L)
{
    return SwitchPlot(L, false);
}

int PlotReset(FocLua_State* L)
{
    FocLuaObjects::Handle kHandle;
    if (Api().gettop(L))
    {
        return FocLua::Reject("Reset of a story plot takes no argument");
    }
    if (SelfPlot(L, &kHandle) && FocLua::Charge(GalacticStory::PlotOf(kHandle.uSerial)->uEvents))
    {
        GalacticStory::ResetPlot(kHandle.uSerial);
    }
    return 0;
}

int PlotEvent(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || !ReadName(L, 1))
    {
        return FocLua::Reject("Get_Event expects one event name");
    }
    FocLuaObjects::Handle kHandle;
    if (!SelfPlot(L, &kHandle))
    {
        return 0;
    }
    rApi.charge(L, GalacticStory::PlotOf(kHandle.uSerial)->uEvents);
    char acName[GalacticStory::kNameSize];
    GalacticStory::Upper(rApi.tostring(L, 1), acName, sizeof(acName));
    const unsigned int uEvent = rApi.strlen(L, 1) < sizeof(acName)
                                    ? GalacticStory::FindEvent(*GalacticStory::PlotOf(kHandle.uSerial), acName)
                                    : GalacticStory::kNone;
    if (uEvent == GalacticStory::kNone)
    {
        return FocLua::Reject("Get_Event: the plot has no event named %.127s", rApi.tostring(L, 1));
    }
    const FocLuaObjects::Handle kEvent = { FocLuaObjects::kStoryEvent, uEvent, kHandle.uSerial };
    FocLuaObjects::Push(L, kEvent);
    return 1;
}

bool WholeNumber(double dValue, int* piOut)
{
    if (!(fabs(dValue) < 2147483000.0))
    {
        return false;
    }
    *piOut = (int)(dValue + 0.5);
    return true;
}

bool AddToken(const char* pcText, size_t uLength)
{
    if (skTokens.uCount == GalacticStory::kMaxTokens || uLength >= GalacticStory::kNameSize ||
        memchr(pcText, 0, uLength))
    {
        return false;
    }
    memcpy(skTokens.acText + skTokens.uSize, pcText, uLength + 1);
    skTokens.uSize += (unsigned int)uLength + 1;
    ++skTokens.uCount;
    return true;
}

bool ReadToken(FocLua_State* L, int iArg)
{
    const FocLuaApi& rApi = Api();
    if (rApi.type(L, iArg) == FOCLUA_TSTRING)
    {
        return AddToken(rApi.tostring(L, iArg), rApi.strlen(L, iArg));
    }
    char acText[GalacticStory::kNameSize];
    if (rApi.type(L, iArg) == FOCLUA_TNUMBER)
    {
        int iValue = 0;
        if (!WholeNumber(rApi.tonumber(L, iArg), &iValue))
        {
            return false;
        }
        sprintf_s(acText, "%d", iValue);
        return AddToken(acText, strlen(acText));
    }
    FocLuaObjects::Handle kHandle;
    if (!FocLuaObjects::Read(L, iArg, &kHandle) || !FocLuaObjects::Alive(kHandle) ||
        (kHandle.uKind != FocLuaObjects::kType && kHandle.uKind != FocLuaObjects::kPlanet))
    {
        return false;
    }
    const char* const pcName = kHandle.uKind == FocLuaObjects::kType ? FocDatabase::Name(kHandle.uIndex)
                                                                     : GalacticSim::PlanetName(kHandle.uIndex);
    if (strlen(pcName) >= sizeof(acText))
    {
        return false;
    }
    GalacticStory::Upper(pcName, acText, sizeof(acText));
    return AddToken(acText, strlen(acText));
}

int SetParameter(FocLua_State* L, bool bReward)
{
    const FocLuaApi& rApi = Api();
    const char* const pcCall = bReward ? "Set_Reward_Parameter" : "Set_Event_Parameter";
    const int iArgs = rApi.gettop(L);
    const double dParam = rApi.type(L, 1) == FOCLUA_TNUMBER ? floor(rApi.tonumber(L, 1) + 0.5) : -1.0;
    if (iArgs < 2 || !(dParam >= 0.0) ||
        !(dParam < (bReward ? GalacticStory::kRewardParams : GalacticStory::kEventParams)))
    {
        return FocLua::Reject("%s expects the index of a parameter and a value", pcCall);
    }
    FocLuaObjects::Handle kHandle;
    if (!SelfEvent(L, &kHandle))
    {
        return 0;
    }
    skTokens.uCount = 0;
    skTokens.uSize = 0;
    for (int i = 2; i <= iArgs; ++i)
    {
        if ((bReward || rApi.type(L, i) != FOCLUA_TNIL) && !ReadToken(L, i))
        {
            return FocLua::Reject("%s: value %d is no name, number in range, type or planet", pcCall, i - 1);
        }
    }
    if (!skTokens.uCount)
    {
        skTokens.acText[skTokens.uSize++] = 0;
    }
    if (!FocLua::Charge(skTokens.uSize))
    {
        return 0;
    }
    const char* const pcWhy = GalacticStory::SetParameter(kHandle.uIndex, bReward, (unsigned int)dParam,
                                                          skTokens.acText, skTokens.uCount, skTokens.uSize);
    return pcWhy ? FocLua::Reject("%s: %s", pcCall, pcWhy) : 0;
}

int SetEventParameter(FocLua_State* L)
{
    return SetParameter(L, false);
}

int SetRewardParameter(FocLua_State* L)
{
    return SetParameter(L, true);
}

int SetRewardType(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    if (rApi.gettop(L) != 1 || !ReadName(L, 1))
    {
        return FocLua::Reject("Set_Reward_Type expects one name");
    }
    FocLuaObjects::Handle kHandle;
    if (SelfEvent(L, &kHandle) && FocLua::Charge(GalacticStory::kRewardKinds) &&
        !GalacticStory::SetReward(kHandle.uIndex, rApi.tostring(L, 1)))
    {
        LOG(LogEaw, Warning, "focstory: %s sets the unknown reward type %.127s, no reward", FocLua::CurrentScript(),
            rApi.tostring(L, 1));
    }
    return 0;
}

int CheckStoryFlag(FocLua_State* L)
{
    const FocLuaApi& rApi = Api();
    const int iArgs = rApi.gettop(L);
    FocLuaObjects::Handle kPlayer = {};
    FocLuaObjects::Handle kPlanet = {};
    const bool bPlayer = iArgs >= 1 && rApi.type(L, 1) != FOCLUA_TNIL;
    const bool bPlanet = iArgs >= 3 && rApi.type(L, 3) != FOCLUA_TNIL;
    if (iArgs < 2 || iArgs > 4 || !ReadName(L, 2) ||
        (bPlayer && !FocLuaObjects::Read(L, 1, &kPlayer)) ||
        (bPlanet && (!FocLuaObjects::Read(L, 3, &kPlanet) || kPlanet.uKind == FocLuaObjects::kType ||
                     kPlanet.uKind == FocLuaObjects::kPlayer)) ||
        (iArgs == 4 && rApi.type(L, 4) != FOCLUA_TNIL && rApi.type(L, 4) != FOCLUA_TBOOLEAN))
    {
        return FocLua::Reject("Check_Story_Flag expects a player, a name, an optional planet and an optional switch");
    }
    FocLua::Charge(kChargePerCall + GalacticStory::kMaxAiFlags);
    const bool bSet = kPlayer.uKind == FocLuaObjects::kPlayer &&
                      (!bPlanet || kPlanet.uKind == FocLuaObjects::kPlanet) &&
                      GalacticStory::TakeAiFlag((int)kPlayer.uIndex, bPlanet ? (int)kPlanet.uIndex : -1,
                                                rApi.tostring(L, 2), iArgs == 4 && rApi.toboolean(L, 4));
    rApi.pushboolean(L, bSet ? 1 : 0);
    return 1;
}

const FocLuaRegistry::Member skaPlotMembers[] = {
    { "Is_Valid", FocLuaObjects::IsValid },
    { "Activate", PlotActivate },
    { "Suspend", PlotSuspend },
    { "Reset", PlotReset },
    { "Get_Event", PlotEvent },
};

const FocLuaRegistry::Member skaEventMembers[] = {
    { "Is_Valid", FocLuaObjects::IsValid },
    { "Set_Event_Parameter", SetEventParameter },
    { "Set_Reward_Parameter", SetRewardParameter },
    { "Set_Reward_Type", SetRewardType },
};

int BindEnvironment(FocLua_State* L)
{
    FocLuaRegistry::SetObject(L, "Story_Event", StoryEvent, 0, 0);
    FocLuaRegistry::SetObject(L, "Get_Story_Plot", GetStoryPlot, 0, 0);
    FocLuaRegistry::SetObject(L, "Check_Story_Flag", CheckStoryFlag, 0, 0);
    return 0;
}

bool Failed(const FocLua::Result& kResult)
{
    return kResult.iStatus != 0 || kResult.bExit;
}

int Attach(const char* pcPlot, const char* pcScript)
{
    if (FocLua::Running() || !FocLua::FrameOpen(FocLua::kShareStory))
    {
        return 0;
    }
    char acKey[256];
    if (!FocLua::ScriptKey(FocLua::kKindStory, pcScript, acKey, sizeof(acKey)))
    {
        LOG(LogEaw, Warning, "focstory: %s runs without its script %s, no such story script", pcPlot, pcScript);
        return -1;
    }
    size_t uSize = 0;
    void* const pText = FocVfs::Read(acKey, &uSize);
    const int iScript = pText ? FocLua::NewInstance(pcScript, FocLua::kKindStory) : 0;
    bool bRuns = iScript && !Failed(FocLua::CallHost(iScript, "story environment", BindEnvironment, 0)) &&
                 !Failed(FocLua::RunChunk(iScript, pcScript, pText, uSize));
    FocVfs::Free(pText);
    if (bRuns)
    {
        const FocLua::Result kResult = FocLua::CallGlobal(iScript, "Base_Definitions");
        bRuns = kResult.bMissing || !Failed(kResult);
    }
    if (!bRuns)
    {
        LOG(LogEaw, Warning, "focstory: %s runs without its script %s, it did not start", pcPlot, pcScript);
        FocLua::CloseInstance(iScript);
        return -1;
    }
    FocLuaThreads::Create(iScript, "main");
    LOG(LogEaw, Inform, "focstory: %s runs the script %s", pcPlot, pcScript);
    return iScript;
}

GalacticStory::ScriptAnswer Pump(int iScript)
{
    const FocLuaThreads::Pumped ePumped = FocLuaThreads::Service(iScript);
    return ePumped == FocLuaThreads::kEnded ? GalacticStory::kScriptEnded : GalacticStory::kScriptDone;
}

int PushEventName(FocLua_State* L, void* pUd)
{
    Api().pushstring(L, static_cast<const char*>(pUd));
    return 1;
}

GalacticStory::ScriptAnswer Trigger(int iScript, const char* pcEvent)
{
    if (FocLua::Running() || !FocLua::FrameOpen(FocLua::kShareStory))
    {
        return GalacticStory::kScriptWaits;
    }
    FocLua::Call kCall = {};
    kCall.pcFunction = "Story_Event_Trigger";
    kCall.pfnPush = PushEventName;
    kCall.pUd = const_cast<char*>(pcEvent);
    const FocLua::Result kResult = FocLua::CallWith(iScript, kCall);
    if (kResult.bExit || kResult.bBudget)
    {
        LOG(LogEaw, Inform, "focstory: the script %s has ended at %s", FocLua::ScriptName(iScript), pcEvent);
        FocLua::CloseInstance(iScript);
        return GalacticStory::kScriptEnded;
    }
    return GalacticStory::kScriptDone;
}

const GalacticStory::ScriptHooks skHooks = { Attach, FocLua::CloseInstance, Pump, Trigger };
}

void FocLuaStory::Open()
{
    if (!FocLua::IsOpen())
    {
        return;
    }
    const unsigned int uStory = FocLuaObjects::ScriptBit(FocLua::kKindStory);
    FocLuaObjects::AddMembers(FocLuaObjects::kStoryPlot, uStory, skaPlotMembers,
                              sizeof(skaPlotMembers) / sizeof(skaPlotMembers[0]), PlotAlive);
    FocLuaObjects::AddMembers(FocLuaObjects::kStoryEvent, uStory, skaEventMembers,
                              sizeof(skaEventMembers) / sizeof(skaEventMembers[0]), EventAlive);
    GalacticStory::SetScripts(&skHooks);
}

void FocLuaStory::Close()
{
    GalacticStory::SetScripts(0);
}
