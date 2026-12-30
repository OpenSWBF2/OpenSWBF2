#include <stdio.h>
#include <string.h>

#include "FocLuaApi.h"

#include "FocLua.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/GalacticClock.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
enum Shape
{
    kCall,
    kTable,
    kBoth
};

struct Entry
{
    const char* pcName;
    const char* pcDomain;
    Shape eShape;
    FocLua_CFunction pfn;
};

const char kThreadValues[] = "openswbf2.threadvalues";
int siThread = -1;
bool sbExit = false;

int StringCompare(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    bool bSame = false;
    if (rApi.gettop(L) >= 2 && rApi.type(L, 1) == FOCLUA_TSTRING && rApi.type(L, 2) == FOCLUA_TSTRING)
    {
        const size_t uA = rApi.strlen(L, 1);
        const size_t uB = rApi.strlen(L, 2);
        const char* const pcA = rApi.tostring(L, 1);
        const char* const pcB = rApi.tostring(L, 2);
        rApi.charge(L, uA + uB + 1);
        bSame = uA == uB;
        for (size_t i = 0; bSame && i < uA; ++i)
        {
            const char a = pcA[i] >= 'A' && pcA[i] <= 'Z' ? (char)(pcA[i] - 'A' + 'a') : pcA[i];
            const char b = pcB[i] >= 'A' && pcB[i] <= 'Z' ? (char)(pcB[i] - 'A' + 'a') : pcB[i];
            bSame = a == b;
        }
    }
    FocLua::Api().pushboolean(L, bSame ? 1 : 0);
    return 1;
}

int ThreadId(FocLua_State* L)
{
    FocLua::Api().pushnumber(L, (FocLua_Number)siThread);
    return 1;
}

bool PushSlotValues(FocLua_State* L, bool bCreate)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.pushstring(L, kThreadValues);
    rApi.rawget(L, FOCLUA_REGISTRYINDEX);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, -2);
        if (!bCreate)
        {
            return false;
        }
        rApi.newtable(L);
        rApi.pushstring(L, kThreadValues);
        rApi.pushvalue(L, -2);
        rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    }
    rApi.rawgeti(L, -1, siThread + 1);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, -2);
        if (!bCreate)
        {
            rApi.settop(L, -2);
            return false;
        }
        rApi.newtable(L);
        rApi.pushvalue(L, -1);
        rApi.rawseti(L, -3, siThread + 1);
    }
    rApi.remove(L, -2);
    return true;
}

int ThreadValueGet(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    if (rApi.gettop(L) != 1 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        LOG(LogEaw, Warning, "foclua: ThreadValue expects one string");
        return 0;
    }
    if (siThread < 0 || !PushSlotValues(L, false))
    {
        return 0;
    }
    rApi.pushvalue(L, 1);
    rApi.rawget(L, -2);
    return rApi.type(L, -1) == FOCLUA_TNIL ? 0 : 1;
}

int ThreadValueCall(FocLua_State* L)
{
    FocLua::Api().remove(L, 1);
    return ThreadValueGet(L);
}

int ThreadValueSet(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    if (rApi.gettop(L) != 2 || rApi.type(L, 1) != FOCLUA_TSTRING)
    {
        LOG(LogEaw, Warning, "foclua: ThreadValue.Set expects a string and a value");
        return 0;
    }
    if (siThread < 0)
    {
        return 0;
    }
    PushSlotValues(L, true);
    rApi.pushvalue(L, 1);
    rApi.pushvalue(L, 2);
    rApi.rawset(L, -3);
    return 0;
}

int ThreadValueReset(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.pushstring(L, kThreadValues);
    rApi.pushnil(L);
    rApi.rawset(L, FOCLUA_REGISTRYINDEX);
    return 0;
}

int NoEvent(FocLua_State*)
{
    return 0;
}

int ScriptExit(FocLua_State*)
{
    sbExit = true;
    return 0;
}

int CurrentTime(FocLua_State* L)
{
    FocLua::Api().pushnumber(L, (FocLua_Number)GalacticClock::ModeFrame() / (FocLua_Number)GalacticClock::kLogicFps);
    return 1;
}

int CurrentTimeCall(FocLua_State* L)
{
    FocLua::Api().remove(L, 1);
    return CurrentTime(L);
}

int CurrentFrame(FocLua_State* L)
{
    FocLua::Api().pushnumber(L, (FocLua_Number)GalacticClock::ModeFrame());
    return 1;
}

const Entry skaEntries[] = {
    { "_CustomScriptMessage", "galactic_story", kCall, 0 },
    { "_FindStageArea", "tactical_object", kCall, 0 },
    { "_MessagePopup", "scoring", kCall, 0 },
    { "_OuputDebug", "galactic_story", kCall, 0 },
    { "_ProduceObject", "galactic_ai", kCall, 0 },
    { "_ScriptMessage", "galactic_story", kCall, 0 },
    { "Add_Objective", "galactic_object", kCall, 0 },
    { "Add_Planet_Highlight", "galactic_story", kCall, 0 },
    { "Add_Radar_Blip", "galactic_story", kCall, 0 },
    { "Allow_Localized_SFX", "galactic_object", kCall, 0 },
    { "Apply_Markup", "galactic_ai", kCall, 0 },
    { "Are_On_Opposite_Sides_Of_Shield", "galactic_ai", kCall, 0 },
    { "Assemble_Fleet", "galactic_ai", kCall, 0 },
    { "BaseForce", "galactic_ai", kTable, 0 },
    { "BomberForce", "galactic_ai", kTable, 0 },
    { "BountyForce", "galactic_ai", kTable, 0 },
    { "Camera_To_Follow", "tactical_object", kCall, 0 },
    { "Cancel_Fast_Forward", "tactical_object", kCall, 0 },
    { "Check_Story_Flag", "tactical_story", kCall, 0 },
    { "Cinematic_Zoom", "tactical_object", kCall, 0 },
    { "Create_Cinematic_Transport", "tactical_object", kCall, 0 },
    { "Create_Generic_Object", "galactic_story", kCall, 0 },
    { "Create_Position", "scoring", kCall, 0 },
    { "Create_Thread", "galactic_story", kBoth, 0 },
    { "DeathStarForce", "galactic_ai", kTable, 0 },
    { "DiscreteDistribution", "galactic_ai", kTable, 0 },
    { "Do_End_Cinematic_Cleanup", "tactical_story", kCall, 0 },
    { "DumpCallStack", "scoring", kCall, 0 },
    { "EmptyForce", "galactic_ai", kTable, 0 },
    { "Enable_Distance_Fog", "tactical_story", kCall, 0 },
    { "Enable_Fog", "galactic_object", kCall, 0 },
    { "End_Cinematic_Camera", "galactic_object", kCall, 0 },
    { "End_Cinematic_Mode", "tactical_object", kCall, 0 },
    { "EscortForce", "galactic_ai", kTable, 0 },
    { "Evaluate_In_Galactic_Context", "galactic_ai", kCall, 0 },
    { "EvaluatePerception", "scoring", kCall, 0 },
    { "EvaluateTypeList", "galactic_object", kCall, 0 },
    { "Fade_Screen_In", "galactic_object", kCall, 0 },
    { "Fade_Screen_Out", "galactic_object", kCall, 0 },
    { "FighterForce", "galactic_ai", kTable, 0 },
    { "Find_All_Objects_Of_Type", "scoring", kCall, 0 },
    { "Find_All_Objects_With_Hint", "galactic_object", kCall, 0 },
    { "Find_Best_Local_Threat_Center", "galactic_story", kCall, 0 },
    { "Find_First_Object", "scoring", kCall, 0 },
    { "Find_Hint", "galactic_object", kCall, 0 },
    { "Find_Marker", "galactic_story", kCall, 0 },
    { "Find_Nearest", "galactic_story", kCall, 0 },
    { "Find_Nearest_Space_Field", "galactic_story", kCall, 0 },
    { "Find_Object_Type", "galactic_story", kCall, 0 },
    { "Find_Path", "galactic_story", kCall, 0 },
    { "Find_Player", "galactic_story", kCall, 0 },
    { "FindDeadlyEnemy", "galactic_story", kCall, 0 },
    { "FindPlanet", "galactic_object", kBoth, 0 },
    { "FindTarget", "galactic_story", kBoth, 0 },
    { "FlankForce", "galactic_ai", kTable, 0 },
    { "FogOfWar", "galactic_story", kTable, 0 },
    { "Force_Weather", "tactical_story", kCall, 0 },
    { "Game_Message", "scoring", kCall, 0 },
    { "GameRandom", "galactic_object", kBoth, 0 },
    { "Get_Game_Mode", "galactic_object", kCall, 0 },
    { "Get_Most_Defended_Position", "galactic_ai", kCall, 0 },
    { "Get_Story_Plot", "scoring", kCall, 0 },
    { "GiveDesireBonus", "galactic_story", kCall, 0 },
    { "GlobalValue", "galactic_story", kTable, 0 },
    { "GroundForce", "galactic_ai", kTable, 0 },
    { "GuardForce", "galactic_ai", kTable, 0 },
    { "GUI_Button_Icon", "scoring", kCall, 0 },
    { "GUI_Component_Flash", "galactic_story", kCall, 0 },
    { "GUI_Component_Text", "scoring", kCall, 0 },
    { "Hide_Object", "galactic_story", kCall, 0 },
    { "Hide_Sub_Object", "galactic_object", kCall, 0 },
    { "Intervention", "tactical_story", kTable, 0 },
    { "Is_Campaign_Game", "galactic_ai", kCall, 0 },
    { "Is_Multiplayer_Mode", "galactic_ai", kCall, 0 },
    { "Letter_Box_In", "galactic_object", kCall, 0 },
    { "Letter_Box_Off", "tactical_story", kCall, 0 },
    { "Letter_Box_Out", "galactic_object", kCall, 0 },
    { "Lock_Controls", "galactic_object", kCall, 0 },
    { "MainForce", "galactic_ai", kTable, 0 },
    { "Master_Volume_Restore", "galactic_story", kCall, 0 },
    { "MessagBox", "galactic_story", kCall, 0 },
    { "Play_Bink_Movie", "galactic_story", kCall, 0 },
    { "Play_Lightning_Effect", "tactical_story", kCall, 0 },
    { "Play_Music", "galactic_story", kCall, 0 },
    { "Point_Camera_At", "galactic_object", kCall, 0 },
    { "Project_By_Unit_Range", "galactic_story", kCall, 0 },
    { "Promote_To_Space_Cinematic_Layer", "tactical_story", kCall, 0 },
    { "Purge_Goals", "galactic_ai", kCall, 0 },
    { "RaidForce", "galactic_ai", kTable, 0 },
    { "Reinforce_Unit", "galactic_story", kCall, 0 },
    { "Remove_All_Text", "galactic_story", kCall, 0 },
    { "Remove_Planet_Highlight", "galactic_story", kCall, 0 },
    { "Remove_Radar_Blip", "galactic_story", kCall, 0 },
    { "ReserveForce", "galactic_ai", kTable, 0 },
    { "Resume_Hyperspace_In", "tactical_story", kCall, 0 },
    { "Resume_Mode_Based_Music", "galactic_story", kCall, 0 },
    { "Rotate_Camera_By", "tactical_story", kCall, 0 },
    { "Script", "galactic_ai", kTable, 0 },
    { "Scroll_Camera_To", "tactical_object", kCall, 0 },
    { "Set_Cinematic_Camera_Key", "galactic_object", kCall, 0 },
    { "Set_Cinematic_Environment", "galactic_story", kCall, 0 },
    { "Set_Cinematic_Target_Key", "galactic_object", kCall, 0 },
    { "SFXManager", "galactic_story", kTable, 0 },
    { "SmugglerForce", "galactic_ai", kTable, 0 },
    { "SpaceForce", "galactic_ai", kTable, 0 },
    { "Spawn_From_Reinforcement_Pool", "galactic_story", kCall, 0 },
    { "Spawn_Special_Weapon", "galactic_story", kCall, 0 },
    { "Spawn_Unit", "galactic_ai", kCall, 0 },
    { "SpyForce", "galactic_ai", kTable, 0 },
    { "Start_Cinematic_Camera", "galactic_object", kCall, 0 },
    { "Start_Cinematic_Mode", "tactical_object", kCall, 0 },
    { "Start_Cinematic_Space_Retreat", "tactical_story", kCall, 0 },
    { "Stop_All_Music", "galactic_story", kCall, 0 },
    { "Stop_All_Speech", "galactic_story", kCall, 0 },
    { "Stop_Bink_Movie", "galactic_story", kCall, 0 },
    { "Story_Event", "scoring", kCall, 0 },
    { "StringCompare", "scoring", kCall, StringCompare },
    { "StructureForce", "galactic_ai", kTable, 0 },
    { "Suspend_AI", "galactic_object", kCall, 0 },
    { "TechForce", "galactic_ai", kTable, 0 },
    { "Thread", "galactic_story", kTable, 0 },
    { "Transition_Cinematic_Camera_Key", "galactic_object", kCall, 0 },
    { "Transition_Cinematic_Target_Key", "galactic_object", kCall, 0 },
    { "Transition_To_Tactical_Camera", "galactic_object", kCall, 0 },
    { "UnitForce", "tactical_story", kTable, 0 },
    { "WaitForStarbase", "galactic_ai", kCall, 0 },
    { "Weather_Audio_Pause", "galactic_object", kCall, 0 },
    { "WeightedTypeList", "galactic_object", kTable, 0 },
    { "Zoom_Camera", "tactical_story", kCall, 0 },
};

const unsigned int kEntries = sizeof(skaEntries) / sizeof(skaEntries[0]);
const unsigned int kFields = 512;
const unsigned int kFieldBase = 0x10000;
const unsigned int kFieldOverflow = kFieldBase + kFields;

const char* const skaDomains[] = {
    "galactic_story", "galactic_object", "galactic_ai", "galactic_evaluators", "scoring",
    "tactical_object", "tactical_story", "tactical_plan_space", "tactical_evaluators",
};

struct Field
{
    char acName[96];
    unsigned int uParent;
    unsigned int uCount;
};

unsigned int suaCounts[kEntries];
Field saFields[kFields];
unsigned int suFields;
unsigned int suOverflow;
unsigned int suOverflowCalls;

void Count(unsigned int u)
{
    if (u == kFieldOverflow)
    {
        ++suOverflowCalls;
        return;
    }
    if (u >= kFieldBase)
    {
        Field& rField = saFields[u - kFieldBase];
        if (rField.uCount++ == 0)
        {
            LOG(LogEaw, Inform, "foclua stub: %s %s", skaEntries[rField.uParent].pcDomain, rField.acName);
        }
        return;
    }
    if (suaCounts[u]++ == 0)
    {
        LOG(LogEaw, Inform, "foclua stub: %s %s", skaEntries[u].pcDomain, skaEntries[u].pcName);
    }
}

int StubCall(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    Count((unsigned int)rApi.tonumber(L, foclua_upvalueindex(1)));
    return 0;
}

unsigned int FindField(unsigned int uParent, const char* pcField, size_t uField)
{
    char acName[sizeof(saFields[0].acName)];
    const int iLen = _snprintf(acName, sizeof(acName), "%s.%s", skaEntries[uParent].pcName, pcField);
    if (memchr(pcField, 0, uField) || iLen < 0 || (size_t)iLen >= sizeof(acName))
    {
        ++suOverflow;
        return kFieldOverflow;
    }
    for (unsigned int i = 0; i < suFields; ++i)
    {
        if (saFields[i].uParent == uParent && strcmp(saFields[i].acName, acName) == 0)
        {
            return kFieldBase + i;
        }
    }
    if (suFields == kFields)
    {
        ++suOverflow;
        return kFieldOverflow;
    }
    Field& rField = saFields[suFields];
    strcpy(rField.acName, acName);
    rField.uParent = uParent;
    rField.uCount = 0;
    return kFieldBase + suFields++;
}

int StubIndex(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    if (rApi.type(L, 1) != FOCLUA_TTABLE || rApi.type(L, 2) != FOCLUA_TSTRING)
    {
        rApi.pushnil(L);
        return 1;
    }
    const size_t uField = rApi.strlen(L, 2);
    rApi.charge(L, suFields + uField);
    const unsigned int uParent = (unsigned int)rApi.tonumber(L, foclua_upvalueindex(1));
    rApi.pushvalue(L, 2);
    rApi.pushnumber(L, (FocLua_Number)FindField(uParent, rApi.tostring(L, 2), uField));
    rApi.pushcclosure(L, StubCall, 1);
    rApi.pushvalue(L, -1);
    rApi.insert(L, -3);
    rApi.rawset(L, 1);
    return 1;
}

void PushClosure(FocLua_State* L, FocLua_CFunction pfn, unsigned int u)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.pushnumber(L, (FocLua_Number)u);
    rApi.pushcclosure(L, pfn, 1);
}

bool IsSpaceChar(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f';
}

void AddWeighted(FocLua_State* L, int iObject, int iName, int iWeight)
{
    const FocLuaApi& rApi = FocLua::Api();
    const int iNameType = rApi.type(L, iName);
    if (iNameType != FOCLUA_TSTRING && iNameType != FOCLUA_TNUMBER)
    {
        return;
    }
    FocLua_Number dWeight = rApi.type(L, iWeight) == FOCLUA_TNONE ? 0 : rApi.tonumber(L, iWeight);
    if (!(dWeight == dWeight))
    {
        dWeight = 0;
    }
    rApi.pushvalue(L, iName);
    const char* const pcName = rApi.tostring(L, -1);
    const bool bType = FocDatabase::Find(FocDatabase::GameObjects, pcName) != FocDatabase::kNone;
    const int iCopy = rApi.gettop(L);
    rApi.pushstring(L, bType ? "types" : "kinds");
    rApi.rawget(L, iObject);
    if (rApi.type(L, -1) != FOCLUA_TTABLE)
    {
        rApi.settop(L, iCopy - 1);
        return;
    }
    const int iList = rApi.gettop(L);
    int n = 0;
    for (;;)
    {
        rApi.rawgeti(L, iList, n + 1);
        const bool bEnd = rApi.type(L, -1) == FOCLUA_TNIL;
        rApi.settop(L, iList);
        if (bEnd)
        {
            break;
        }
        ++n;
    }
    rApi.charge(L, (size_t)n + 1);
    rApi.newtable(L);
    rApi.pushvalue(L, iCopy);
    rApi.rawseti(L, -2, 1);
    rApi.pushnumber(L, dWeight);
    rApi.rawseti(L, -2, 2);
    rApi.rawseti(L, iList, n + 1);
    rApi.settop(L, iCopy - 1);
}

int WeightedParse(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.settop(L, 2);
    rApi.pushvalue(L, foclua_upvalueindex(1));
    const int iObject = rApi.gettop(L);
    const bool bWeights = rApi.type(L, 2) == FOCLUA_TTABLE;
    if (rApi.type(L, 1) == FOCLUA_TTABLE)
    {
        for (int i = 1;; ++i)
        {
            rApi.rawgeti(L, 1, i);
            if (rApi.type(L, -1) == FOCLUA_TNIL)
            {
                break;
            }
            if (bWeights)
            {
                rApi.rawgeti(L, 2, i);
            }
            else
            {
                rApi.pushvalue(L, 2);
            }
            AddWeighted(L, iObject, iObject + 1, iObject + 2);
            rApi.settop(L, iObject);
        }
        return 0;
    }
    const int iNames = rApi.type(L, 1);
    const char* pcText = "";
    if (iNames == FOCLUA_TSTRING || iNames == FOCLUA_TNUMBER)
    {
        rApi.pushvalue(L, 1);
        pcText = rApi.tostring(L, -1);
    }
    const int iBase = rApi.gettop(L);
    const char* p = pcText;
    for (;;)
    {
        const char* pcEnd = strchr(p, ',');
        const char* pcStop = pcEnd ? pcEnd : p + strlen(p);
        const char* a = p;
        while (a < pcStop && IsSpaceChar(*a))
        {
            ++a;
        }
        const char* b = pcStop;
        while (b > a && IsSpaceChar(b[-1]))
        {
            --b;
        }
        rApi.charge(L, (size_t)(b - a) + 1);
        rApi.pushlstring(L, a, (size_t)(b - a));
        if (!pcEnd)
        {
            break;
        }
        p = pcEnd + 1;
    }
    const int iParts = rApi.gettop(L) - iBase;
    if (bWeights)
    {
        for (int i = 0; i < iParts; ++i)
        {
            rApi.rawgeti(L, 2, i + 1);
            AddWeighted(L, iObject, iBase + 1 + i, rApi.gettop(L));
            rApi.settop(L, iBase + iParts);
        }
    }
    else
    {
        for (int i = 0; i + 1 < iParts; i += 2)
        {
            AddWeighted(L, iObject, iBase + 1 + i, iBase + 2 + i);
        }
    }
    return 0;
}

int WeightedCreate(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.newtable(L);
    rApi.pushstring(L, "types");
    rApi.newtable(L);
    rApi.rawset(L, -3);
    rApi.pushstring(L, "kinds");
    rApi.newtable(L);
    rApi.rawset(L, -3);
    rApi.pushstring(L, "Parse");
    rApi.pushvalue(L, -2);
    rApi.pushcclosure(L, WeightedParse, 1);
    rApi.rawset(L, -3);
    return 1;
}

struct Binding
{
    const char* pcTable;
    const char* pcField;
    FocLua_CFunction pfn;
};

const Binding skaBindings[] = {
    { "WeightedTypeList", "Create", WeightedCreate },
};

const FocLuaRegistry::Member skaEventMembers[] = {
    { "Params", NoEvent },
    { "Reset", NoEvent },
};

const FocLuaRegistry::Member skaThreadValueMembers[] = {
    { "Get", ThreadValueGet },
    { "Set", ThreadValueSet },
    { "Reset", ThreadValueReset },
};

const FocLuaRegistry::Member skaTimeMembers[] = {
    { "Frame", CurrentFrame },
    { "Galactic_Time", CurrentTime },
};
}

namespace FocLuaRegistry
{
void Reset()
{
    memset(suaCounts, 0, sizeof(suaCounts));
    suFields = 0;
    suOverflow = 0;
    suOverflowCalls = 0;
}

void Register(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    for (unsigned int i = 0; i < kEntries; ++i)
    {
        const Entry& rEntry = skaEntries[i];
        rApi.pushstring(L, rEntry.pcName);
        if (rEntry.pfn)
        {
            rApi.pushcclosure(L, rEntry.pfn, 0);
        }
        else if (rEntry.eShape == kCall)
        {
            PushClosure(L, StubCall, i);
        }
        else
        {
            rApi.newtable(L);
            rApi.newtable(L);
            rApi.pushstring(L, "__metatable");
            rApi.pushboolean(L, 0);
            rApi.rawset(L, -3);
            rApi.pushstring(L, "__index");
            PushClosure(L, StubIndex, i);
            rApi.rawset(L, -3);
            if (rEntry.eShape == kBoth)
            {
                rApi.pushstring(L, "__call");
                PushClosure(L, StubCall, i);
                rApi.rawset(L, -3);
            }
            rApi.setmetatable(L, -2);
        }
        rApi.settable(L, FOCLUA_GLOBALSINDEX);
    }
    for (unsigned int i = 0; i < sizeof(skaBindings) / sizeof(skaBindings[0]); ++i)
    {
        rApi.pushstring(L, skaBindings[i].pcTable);
        rApi.rawget(L, FOCLUA_GLOBALSINDEX);
        if (rApi.type(L, -1) != FOCLUA_TTABLE)
        {
            rApi.settop(L, -2);
            continue;
        }
        rApi.pushstring(L, skaBindings[i].pcField);
        rApi.pushcclosure(L, skaBindings[i].pfn, 0);
        rApi.rawset(L, -3);
        rApi.settop(L, -2);
    }
    SetObject(L, "GetThreadID", ThreadId, 0, 0);
    SetObject(L, "GetEvent", NoEvent, skaEventMembers, sizeof(skaEventMembers) / sizeof(skaEventMembers[0]));
    SetObject(L, "ThreadValue", ThreadValueCall, skaThreadValueMembers,
              sizeof(skaThreadValueMembers) / sizeof(skaThreadValueMembers[0]));
    SetObject(L, "_ScriptExit", ScriptExit, 0, 0);
    SetObject(L, "GetCurrentTime", CurrentTimeCall, skaTimeMembers, sizeof(skaTimeMembers) / sizeof(skaTimeMembers[0]));
}

void SetObject(FocLua_State* L, const char* pcName, FocLua_CFunction pfnCall, const Member* pMembers,
               unsigned int uMembers)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.pushstring(L, pcName);
    if (!uMembers)
    {
        rApi.pushcclosure(L, pfnCall, 0);
        rApi.settable(L, FOCLUA_GLOBALSINDEX);
        return;
    }
    rApi.newuserdata(L, 0);
    rApi.newtable(L);
    if (pfnCall)
    {
        rApi.pushstring(L, "__call");
        rApi.pushcclosure(L, pfnCall, 0);
        rApi.rawset(L, -3);
    }
    rApi.pushstring(L, "__metatable");
    rApi.pushboolean(L, 0);
    rApi.rawset(L, -3);
    rApi.pushstring(L, "__index");
    rApi.newtable(L);
    for (unsigned int i = 0; i < uMembers; ++i)
    {
        rApi.pushstring(L, pMembers[i].pcName);
        rApi.pushcclosure(L, pMembers[i].pfn, 0);
        rApi.rawset(L, -3);
    }
    rApi.rawset(L, -3);
    rApi.setmetatable(L, -2);
    rApi.settable(L, FOCLUA_GLOBALSINDEX);
}

void SetThread(int iThread)
{
    siThread = iThread;
}

void ClearExit()
{
    sbExit = false;
}

bool ExitRequested()
{
    return sbExit;
}

void LogCounts(const char* pcTag)
{
    unsigned int uTotalCalls = 0;
    unsigned int uTotalNames = 0;
    unsigned int uTotalFields = 0;
    for (unsigned int d = 0; d < sizeof(skaDomains) / sizeof(skaDomains[0]); ++d)
    {
        unsigned int uEntries = 0;
        unsigned int uCalls = 0;
        unsigned int uNames = 0;
        unsigned int uFieldNames = 0;
        for (unsigned int i = 0; i < kEntries; ++i)
        {
            if (strcmp(skaEntries[i].pcDomain, skaDomains[d]) == 0)
            {
                ++uEntries;
                uCalls += suaCounts[i];
                uNames += suaCounts[i] ? 1 : 0;
            }
        }
        for (unsigned int i = 0; i < suFields; ++i)
        {
            if (strcmp(skaEntries[saFields[i].uParent].pcDomain, skaDomains[d]) == 0 && saFields[i].uCount)
            {
                uCalls += saFields[i].uCount;
                ++uFieldNames;
            }
        }
        if (uEntries)
        {
            LOG(LogEaw, Inform, "foclua stubs %s: %s calls %u names %u fields %u", pcTag, skaDomains[d], uCalls,
                uNames, uFieldNames);
        }
        uTotalCalls += uCalls;
        uTotalNames += uNames;
        uTotalFields += uFieldNames;
    }
    LOG(LogEaw, Inform,
        "foclua stubs %s: total calls %u, names %u of %u registered, fields %u, overflow fields %u calls %u", pcTag,
        uTotalCalls, uTotalNames, kEntries, uTotalFields, suOverflow, suOverflowCalls);
}
}
