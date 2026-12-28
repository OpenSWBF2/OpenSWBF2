#include <stdio.h>
#include <string.h>

#include "FocLuaApi.h"

#include "FocLua.h"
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

const Entry skaEntries[] = {
    { "_CustomScriptMessage", "galactic_story", kCall, 0 },
    { "_FindStageArea", "tactical_object", kCall, 0 },
    { "_MessagePopup", "scoring", kCall, 0 },
    { "_OuputDebug", "galactic_story", kCall, 0 },
    { "_ProduceObject", "galactic_ai", kCall, 0 },
    { "_ScriptExit", "galactic_story", kCall, 0 },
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
    { "GetCurrentTime", "galactic_ai", kBoth, 0 },
    { "GetEvent", "galactic_story", kBoth, 0 },
    { "GetThreadID", "galactic_story", kCall, 0 },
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
    { "StringCompare", "scoring", kCall, 0 },
    { "StructureForce", "galactic_ai", kTable, 0 },
    { "Suspend_AI", "galactic_object", kCall, 0 },
    { "TechForce", "galactic_ai", kTable, 0 },
    { "Thread", "galactic_story", kTable, 0 },
    { "ThreadValue", "galactic_story", kBoth, 0 },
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
