#include "EawFL/GalacticStory.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#include <charconv>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocVfs.h"
#include "EawFL/FocXml.h"
#include "EawFL/GalacticClock.h"

#include "pugixml.hpp"

namespace
{
using GalacticStory::Event;
using GalacticStory::kNameSize;
using GalacticStory::kNone;
using GalacticStory::Plot;
using GalacticStory::Slot;
using GalacticStory::Tables;

struct Known
{
    const char* pcName;
    const char* pcOwner;
};

const char* const kpcSound = "phase 89";
const char* const kpcCampaign = "todo 2026-12-31-full-story-campaign-support";

const Known kakEvents[] = {
    {"STORY_TRIGGER", 0},
    {"STORY_ELAPSED", 0},
    {"STORY_FLAG", 0},
    {"STORY_TECH_LEVEL", 0},
    {"STORY_ENTER", 0},
    {"STORY_MOVE", 0},
    {"STORY_LAND_ON", 0},
    {"STORY_DEPLOY", 0},
    {"STORY_CONQUER", 0},
    {"STORY_CONSTRUCT", 0},
    {"STORY_CONSTRUCT_LEVEL", 0},
    {"STORY_ACCUMULATE", 0},
    {"STORY_DESTROY", 0},
    {"STORY_DESTROY_BASE", 0},
    {"STORY_WIN_BATTLES", 0},
    {"STORY_DEFEAT_HERO", 0},
    {"STORY_AI_NOTIFICATION", 0},
    {"STORY_GENERIC", kpcCampaign},
    {"STORY_SPEECH_DONE", kpcSound},
    {"STORY_MOVIE_DONE", kpcSound},
    {"STORY_FLEET_BOUNCED", kpcCampaign},
    {"STORY_INVASION_BOUNCED", kpcCampaign},
    {"STORY_PLANET_DESTROYED", kpcCampaign},
    {"STORY_CONQUER_COUNT", kpcCampaign},
    {"STORY_BEGIN_ERA", kpcCampaign},
    {"STORY_TACTICAL_DESTROY", kpcCampaign},
    {"STORY_LOSE_BATTLES", kpcCampaign},
    {"STORY_RETREAT", kpcCampaign},
    {"STORY_REINFORCE", kpcCampaign},
    {"STORY_CAPTURE_HERO", kpcCampaign},
    {"STORY_GARRISON_UNIT", kpcCampaign},
    {"STORY_ATTACK_HARDPOINT", kpcCampaign},
    {"STORY_SPACE_TACTICAL", kpcCampaign},
    {"STORY_LAND_TACTICAL", kpcCampaign},
    {"STORY_LOAD_TACTICAL_MAP", kpcCampaign},
    {"STORY_VICTORY", kpcCampaign},
    {"STORY_MISSION_LOST", kpcCampaign},
    {"STORY_CORRUPTION_CHANGED", kpcCampaign},
    {"STORY_CORRUPTION_INCREASED", kpcCampaign},
    {"STORY_CORRUPTION_TACTICAL_COMPLETE", kpcCampaign},
    {"STORY_CORRUPTION_TACTICAL_FAILED", kpcCampaign},
    {"STORY_OPEN_CORRUPTION", kpcCampaign},
    {"STORY_BUY_BLACK_MARKET", kpcCampaign},
    {"STORY_GALACTIC_SABOTAGE", kpcCampaign},
    {"STORY_CLICK_GUI", kpcCampaign},
    {"STORY_SELECT_PLANET", kpcCampaign},
    {"STORY_ZOOM_INTO_PLANET", kpcCampaign},
    {"STORY_ZOOM_OUT_PLANET", kpcCampaign},
    {"STORY_SELECT_UNIT", kpcCampaign},
    {"STORY_UNIT_ARRIVED", kpcCampaign},
    {"STORY_FULL_STOP", kpcCampaign},
    {"STORY_COMMAND_UNIT", kpcCampaign},
    {"STORY_GUARD_UNIT", kpcCampaign},
    {"STORY_UNIT_PROXIMITY", kpcCampaign},
    {"STORY_FOG_OBJECT_REVEAL", kpcCampaign},
    {"STORY_FOG_POSITION_REVEAL", kpcCampaign},
    {"STORY_DIFFICULTY_LEVEL", kpcCampaign},
    {"STORY_OBJECTIVE_TIMEOUT", kpcCampaign},
    {"STORY_CHECK_DESTROYED", kpcCampaign},
    {"STORY_CAPTURE_STRUCTURE", kpcCampaign},
};

const Known kakRewards[] = {
    {"TRIGGER_EVENT", 0},
    {"RESET_EVENT", 0},
    {"RESET_BRANCH", 0},
    {"DISABLE_BRANCH", 0},
    {"DISABLE_STORY_EVENT", 0},
    {"SET_FLAG", 0},
    {"INCREMENT_FLAG", 0},
    {"STORY_ELEMENT", 0},
    {"REMOVE_STORY_GOAL", 0},
    {"SPAWN_HERO", 0},
    {"UNIQUE_UNIT", 0},
    {"BUILDABLE_UNIT", 0},
    {"CREDITS", 0},
    {"SET_TECH_LEVEL", 0},
    {"SET_MAX_TECH_LEVEL", 0},
    {"RANDOM_STORY", 0},
    {"STORY_GOAL_COMPLETED", 0},
    {"ADD_OBJECTIVE", 0},
    {"REMOVE_OBJECTIVE", 0},
    {"OBJECTIVE_COMPLETE", 0},
    {"OBJECTIVE_FAILED", 0},
    {"UPDATE_OBJECTIVE", 0},
    {"REMOVE_ALL_OBJECTIVES", 0},
    {"ENABLE_OBJECTIVE_DISPLAY", 0},
    {"SCREEN_TEXT", 0},
    {"TRIGGER_AI", 0},
    {"MULTIMEDIA", kpcSound},
    {"SPEECH", kpcSound},
    {"COMMANDBAR_MOVIE", kpcSound},
    {"STOP_COMMANDBAR_MOVIE", kpcSound},
    {"START_MOVIE", kpcSound},
    {"SFX", kpcSound},
    {"DISABLE_MOVIES", kpcSound},
    {"ENABLE_COMBAT_CINEMATIC", kpcSound},
    {"ENABLE_CAMPAIGN_VICTORY_MOVIE", kpcSound},
    {"START_CINEMATIC_MODE", kpcSound},
    {"STOP_CINEMATIC_MODE", kpcSound},
    {"LOCK_UNIT", kpcCampaign},
    {"DISABLE_BUILDABLE", kpcCampaign},
    {"ENABLE_BUILDABLE", kpcCampaign},
    {"REMOVE_UNIT", kpcCampaign},
    {"DESTROY_OBJECT", kpcCampaign},
    {"SET_HEALTH", kpcCampaign},
    {"CHANGE_OWNER", kpcCampaign},
    {"FORCE_RESPAWN", kpcCampaign},
    {"STATISTIC_CHANGE", kpcCampaign},
    {"GIVE_BLACK_MARKET", kpcCampaign},
    {"NEW_POWER_FOR_ALL", kpcCampaign},
    {"REMOVE_POWER_FROM_ALL", kpcCampaign},
    {"REVEAL_PLANET", kpcCampaign},
    {"REVEAL_ALL_PLANETS", kpcCampaign},
    {"ENABLE_GALACTIC_REVEAL", kpcCampaign},
    {"SET_PLANET_VISIBILITY_LEVEL", kpcCampaign},
    {"PLANET_FACTION", kpcCampaign},
    {"SET_PLANET_RESTRICTED", kpcCampaign},
    {"SET_PLANET_SPAWN", kpcCampaign},
    {"SET_SPAWN", kpcCampaign},
    {"DISABLE_SPAWN", kpcCampaign},
    {"ENABLE_INVASION", kpcCampaign},
    {"RESTRICT_AUTORESOLVE", kpcCampaign},
    {"RESTRICT_CORRUPTION", kpcCampaign},
    {"RESTRICT_SABOTAGE", kpcCampaign},
    {"RESTRICT_BLACK_MARKET", kpcCampaign},
    {"RESTRICT_ALL_ABILITIES", kpcCampaign},
    {"REMOVE_CORRUPTION", kpcCampaign},
    {"SABOTAGE_STRUCTURE", kpcCampaign},
    {"ENABLE_SABOTAGE", kpcCampaign},
    {"ENABLE_FLEET_COMBINE", kpcCampaign},
    {"ENABLE_DIRECT_INVASION", kpcCampaign},
    {"DISABLE_DIRECT_INVASION", kpcCampaign},
    {"ENABLE_BOUNTY_COLLECTION", kpcCampaign},
    {"DISABLE_BOUNTY_COLLECTION", kpcCampaign},
    {"DISABLE_SPECIAL_STRUCTURE", kpcCampaign},
    {"BOMBARD_DELAY", kpcCampaign},
    {"DISABLE_AUTORESOLVE", kpcCampaign},
    {"ENABLE_AUTORESOLVE", kpcCampaign},
    {"ENABLE_OVERWHELMING_ODDS", kpcCampaign},
    {"ENABLE_FOW", kpcCampaign},
    {"MOVE_FLEET", kpcCampaign},
    {"INVADE_PLANET", kpcCampaign},
    {"FORCE_RETREAT", kpcCampaign},
    {"DISABLE_RETREAT", kpcCampaign},
    {"DISABLE_REINFORCEMENTS", kpcCampaign},
    {"LINK_TACTICAL", kpcCampaign},
    {"SET_TACTICAL_MAP", kpcCampaign},
    {"SKIRMISH_RULES", kpcCampaign},
    {"LOAD_CAMPAIGN", kpcCampaign},
    {"VICTORY", kpcCampaign},
    {"ENABLE_VICTORY", kpcCampaign},
    {"ACTIVATE_RETRY_DIALOG", kpcCampaign},
    {"USE_RETRY_DIALOG", kpcCampaign},
    {"FINISHED_TUTORIAL", kpcCampaign},
    {"PICK_PLANET", kpcCampaign},
    {"SET_SANDBOX_OBJECTIVES", kpcCampaign},
    {"FLASH_GUI", kpcCampaign},
    {"FLASH_PLANET_GUI", kpcCampaign},
    {"FLASH_PLANET", kpcCampaign},
    {"FLASH_OBJECT", kpcCampaign},
    {"FLASH_UNIT", kpcCampaign},
    {"FLASH_TERRAIN", kpcCampaign},
    {"FLASH_FLEET_WITH_UNIT", kpcCampaign},
    {"FLASH_PRODUCTION_CHOICE", kpcCampaign},
    {"FLASH_SPECIAL_ABILITY", kpcCampaign},
    {"FLASH_ADVANCED_MAP_OBJECT", kpcCampaign},
    {"DUAL_FLASH", kpcCampaign},
    {"HIGHLIGHT_OBJECT", kpcCampaign},
    {"HIDE_TUTORIAL_CURSOR", kpcCampaign},
    {"HIDE_CURSOR_ON_CLICK", kpcCampaign},
    {"FORCE_CLICK_GUI", kpcCampaign},
    {"POSITION_CAMERA", kpcCampaign},
    {"SCROLL_CAMERA", kpcCampaign},
    {"SCROLL_LOCK", kpcCampaign},
    {"ZOOM_IN", kpcCampaign},
    {"ZOOM_OUT", kpcCampaign},
    {"SELECT_PLANET", kpcCampaign},
    {"LOCK_PLANET_SELECTION", kpcCampaign},
    {"LOCK_CONTROLS", kpcCampaign},
    {"SHOW_COMMAND_BAR", kpcCampaign},
    {"HIDE_AUTORESOLVE", kpcCampaign},
    {"RESET_GALACTIC_FILTERS", kpcCampaign},
    {"SHOW_SPECIAL_SLOT", kpcCampaign},
    {"SHOW_SMUGGLE_SLOT", kpcCampaign},
    {"HIDE_SMUGGLE_SLOT", kpcCampaign},
    {"SHOW_RAID_SLOT", kpcCampaign},
    {"HIDE_RAID_SLOT", kpcCampaign},
    {"SHOW_STEAL_SLOT", kpcCampaign},
    {"HIDE_STEAL_SLOT", kpcCampaign},
    {"ENABLE_GALACTIC_CORRUPTION_HOLOGRAM", kpcCampaign},
    {"TUTORIAL_DIALOG", kpcCampaign},
    {"TUTORIAL_PLAYER", kpcCampaign},
    {"SET_ADVISOR", kpcCampaign},
    {"PAUSE_GAME", kpcCampaign},
    {"PAUSE_GALACTIC", kpcCampaign},
    {"UNPAUSE_GALACTIC", kpcCampaign},
    {"PAUSE_GALACTIC_GAME", kpcCampaign},
    {"SWITCH_SIDES", kpcCampaign},
    {"SWITCH_CONTROL", kpcCampaign},
    {"SET_WEATHER", kpcCampaign},
    {"INFORMATION", kpcCampaign},
    {"ENABLE_EVENT", kpcCampaign},
    {"DISABLE_EVENT", kpcCampaign},
};

const unsigned int kGeneratedText = 10 * kNameSize;
const unsigned int kEventKinds = sizeof(kakEvents) / sizeof(kakEvents[0]);

static_assert(sizeof(kakRewards) / sizeof(kakRewards[0]) == GalacticStory::kRewardKinds, "kRewardKinds is stale");

struct Loader
{
    Tables* pTables;
    const char* pcFile;
    const char* pcEvent;
    bool bGenerated;
    bool abKindLogged[kEventKinds];
};

unsigned int KindOf(const Known* pKnown, unsigned int uKnown, const char* pcName)
{
    for (unsigned int i = 0; i < uKnown; ++i)
    {
        if (strcmp(pKnown[i].pcName, pcName) == 0)
        {
            return i;
        }
    }
    return kNone;
}

bool Refuse(const Loader& kLoader, const char* pcWhat, const char* pcValue)
{
    EawLog("galactic story %s: event %.127s refused, %s '%.127s'", kLoader.pcFile, kLoader.pcEvent, pcWhat, pcValue);
    return false;
}

bool SafeFile(const char* pcFile)
{
    return pcFile[0] && strlen(pcFile) < kNameSize && pcFile[0] != '\\' && pcFile[0] != '/' &&
           !strstr(pcFile, "..") && !strchr(pcFile, ':');
}

const char* ValueOf(const pugi::xml_node& kNode)
{
    for (pugi::xml_node kChild = kNode.first_child(); kChild; kChild = kChild.next_sibling())
    {
        if (kChild.type() == pugi::node_pcdata && !FocNumbers::IsPlaceholder(kChild.value()))
        {
            return kChild.value();
        }
    }
    return "";
}

bool TrimName(const char* pcText, char* acOut)
{
    while (FocNumbers::IsSpace(*pcText))
    {
        ++pcText;
    }
    size_t uLength = strlen(pcText);
    while (uLength && FocNumbers::IsSpace(pcText[uLength - 1]))
    {
        --uLength;
    }
    FocNumbers::Trim(pcText, acOut, kNameSize);
    return uLength < kNameSize;
}

bool AddText(Tables& kTables, const char* pcText, unsigned int* puOut)
{
    const size_t uSize = strlen(pcText) + 1;
    if (uSize > GalacticStory::kTextSize - kTables.uText)
    {
        return false;
    }
    memcpy(kTables.acText + kTables.uText, pcText, uSize);
    *puOut = kTables.uText;
    kTables.uText += (unsigned int)uSize;
    return true;
}

bool MoveToEnd(Tables& kTables, Slot& kSlot)
{
    if (!kSlot.uCount)
    {
        kSlot.uFirst = kTables.uText;
        return true;
    }
    unsigned int uEnd = kSlot.uFirst;
    for (unsigned int i = 0; i < kSlot.uCount; ++i)
    {
        uEnd += (unsigned int)strlen(kTables.acText + uEnd) + 1;
    }
    if (uEnd == kTables.uText)
    {
        return true;
    }
    const unsigned int uSize = uEnd - kSlot.uFirst;
    if (uSize > GalacticStory::kTextSize - kTables.uText)
    {
        return false;
    }
    memcpy(kTables.acText + kTables.uText, kTables.acText + kSlot.uFirst, uSize);
    kSlot.uFirst = kTables.uText;
    kTables.uText += uSize;
    return true;
}

bool AppendTokens(const Loader& kLoader, const pugi::xml_node& kNode, unsigned int uLimit, Slot& kSlot)
{
    Tables& kTables = *kLoader.pTables;
    char acToken[kNameSize];
    const char* p = ValueOf(kNode);
    while ((p = FocNumbers::NextToken(p, " ,", acToken, sizeof(acToken))) != 0)
    {
        if (!acToken[0])
        {
            return Refuse(kLoader, "a value is longer than 127 characters in", kNode.name());
        }
        if (kSlot.uCount >= uLimit)
        {
            return Refuse(kLoader, "too many values in", kNode.name());
        }
        unsigned int uText = 0;
        if (!MoveToEnd(kTables, kSlot) || !AddText(kTables, acToken, &uText))
        {
            return Refuse(kLoader, "the text table is full at", kNode.name());
        }
        ++kSlot.uCount;
    }
    return true;
}

unsigned int Numbered(const char* pcTag, const char* pcPrefix, unsigned int uLimit)
{
    const size_t uPrefix = strlen(pcPrefix);
    if (_strnicmp(pcTag, pcPrefix, uPrefix) != 0)
    {
        return 0;
    }
    const char* const pcEnd = pcTag + strlen(pcTag);
    unsigned int uValue = 0;
    const std::from_chars_result kResult = std::from_chars(pcTag + uPrefix, pcEnd, uValue);
    return kResult.ec == std::errc() && kResult.ptr == pcEnd && uValue <= uLimit ? uValue : 0;
}

bool ReadFrames(const char* pcText, bool bLeading, unsigned int* puOut)
{
    while (FocNumbers::IsSpace(*pcText))
    {
        ++pcText;
    }
    if (*pcText == '+')
    {
        ++pcText;
    }
    double dSeconds = 0.0;
    const std::from_chars_result kResult = std::from_chars(pcText, pcText + strlen(pcText), dSeconds);
    if (kResult.ec != std::errc() || !(dSeconds >= 0.0) || dSeconds > GalacticStory::kMaxSeconds)
    {
        return false;
    }
    const char* p = kResult.ptr;
    while (FocNumbers::IsSpace(*p))
    {
        ++p;
    }
    if (*p && !bLeading)
    {
        return false;
    }
    const double dFrames = dSeconds * GalacticClock::kLogicFps;
    const double dWhole = floor(dFrames + 0.5);
    *puOut = (unsigned int)(fabs(dFrames - dWhole) < 1.0e-6 ? dWhole : ceil(dFrames));
    return true;
}

bool ReadWhole(const char* pcText, int* piOut)
{
    *piOut = 0;
    if (*pcText == '+')
    {
        ++pcText;
    }
    const char* const pcEnd = pcText + strlen(pcText);
    int iValue = 0;
    const std::from_chars_result kResult = std::from_chars(pcText, pcEnd, iValue);
    if (kResult.ec == std::errc::result_out_of_range)
    {
        return false;
    }
    if (kResult.ec == std::errc() && kResult.ptr == pcEnd)
    {
        *piOut = iValue;
    }
    return true;
}

struct Fields
{
    char acType[kNameSize];
    char acReward[kNameSize];
    char acBranch[kNameSize];
    char acDialog[kNameSize];
    char acVariable[kNameSize];
    char acTag[kNameSize];
    char acIncoming[kNameSize];
    char acVoice[kNameSize];
};

bool ReadLine(const Loader& kLoader, const pugi::xml_node& kNode, Event& kEvent)
{
    Slot kLine = {};
    if (!AppendTokens(kLoader, kNode, GalacticStory::kMaxLineNames, kLine))
    {
        return false;
    }
    if (!kLine.uCount)
    {
        return true;
    }
    if (kEvent.uLines >= GalacticStory::kMaxLines)
    {
        return Refuse(kLoader, "too many lines of", kNode.name());
    }
    kEvent.akLines[kEvent.uLines++] = kLine;
    return true;
}

bool ReadField(const Loader& kLoader, const pugi::xml_node& kNode, Fields& kFields, Event& kEvent)
{
    const char* const pcTag = kNode.name();
    const unsigned int uParam = Numbered(pcTag, "Event_Param", GalacticStory::kEventParams);
    if (uParam)
    {
        return AppendTokens(kLoader, kNode, GalacticStory::kMaxTokens, kEvent.akParams[uParam - 1]);
    }
    const unsigned int uReward = Numbered(pcTag, "Reward_Param", GalacticStory::kRewardParams);
    if (uReward)
    {
        return AppendTokens(kLoader, kNode, GalacticStory::kMaxTokens, kEvent.akRewards[uReward - 1]);
    }
    if (_stricmp(pcTag, "Reward_Param_List") == 0)
    {
        return AppendTokens(kLoader, kNode, GalacticStory::kMaxTokens, kEvent.kRewardList);
    }
    if (_stricmp(pcTag, "Reward_Position") == 0)
    {
        return AppendTokens(kLoader, kNode, GalacticStory::kMaxTokens, kEvent.kRewardPosition);
    }
    if (_stricmp(pcTag, "Prereq") == 0)
    {
        return ReadLine(kLoader, kNode, kEvent);
    }
    const char* const pcValue = ValueOf(kNode);
    if (!*pcValue)
    {
        return true;
    }
    const struct
    {
        const char* pcTag;
        char* acOut;
    } akTexts[] = {{"Event_Type", kFields.acType},    {"Reward_Type", kFields.acReward},
                   {"Branch", kFields.acBranch},      {"Story_Dialog", kFields.acDialog},
                   {"Story_Var", kFields.acVariable}, {"Story_Tag", kFields.acTag},
                   {"Story_Incoming", kFields.acIncoming},
                   {kLoader.bGenerated ? "Voice" : "", kFields.acVoice}};
    for (unsigned int i = 0; i < sizeof(akTexts) / sizeof(akTexts[0]); ++i)
    {
        if (_stricmp(pcTag, akTexts[i].pcTag) == 0)
        {
            return TrimName(pcValue, akTexts[i].acOut) ||
                   Refuse(kLoader, "a value is longer than 127 characters in", pcTag);
        }
    }
    const struct
    {
        const char* pcTag;
        bool* pbOut;
    } akBools[] = {{"Perpetual", &kEvent.bPerpetual},
                   {"Multiplayer", &kEvent.bMultiplayer},
                   {"Story_Dialog_Popup", &kEvent.bPopup},
                   {"Story_Dialog_SFX", &kEvent.bSound}};
    for (unsigned int i = 0; i < sizeof(akBools) / sizeof(akBools[0]); ++i)
    {
        if (_stricmp(pcTag, akBools[i].pcTag) == 0)
        {
            *akBools[i].pbOut = FocNumbers::ParseBool(pcValue, *akBools[i].pbOut);
            return true;
        }
    }
    if (_stricmp(pcTag, "Inactive_Delay") == 0)
    {
        return ReadFrames(pcValue, true, &kEvent.uInactiveDelay) || Refuse(kLoader, "Inactive_Delay", pcValue);
    }
    if (_stricmp(pcTag, "Timeout") == 0)
    {
        return ReadFrames(pcValue, true, &kEvent.uTimeout) || Refuse(kLoader, "Timeout", pcValue);
    }
    if (_stricmp(pcTag, "Story_Chapter") == 0)
    {
        FocNumbers::ParseInt(pcValue, &kEvent.iChapter);
        if (kEvent.iChapter < 0 || kEvent.iChapter > GalacticStory::kMaxChapter)
        {
            EawLog("galactic story %s: event %s chapter %d is outside 0..%d", kLoader.pcFile, kLoader.pcEvent,
                   kEvent.iChapter, GalacticStory::kMaxChapter);
            kEvent.iChapter = GalacticStory::kBadChapter;
        }
    }
    return true;
}

bool ReadValues(const Loader& kLoader, Event& kEvent)
{
    const char* const acText = kLoader.pTables->acText;
    const Slot& kFirst = kEvent.akParams[0];
    const Slot& kSecond = kEvent.akParams[1];
    if (kEvent.uKind == GalacticStory::kEventElapsed && kFirst.uCount)
    {
        return ReadFrames(acText + kFirst.uFirst, false, &kEvent.uDuration) ||
               Refuse(kLoader, "seconds", acText + kFirst.uFirst);
    }
    if (kEvent.uKind == GalacticStory::kEventTech && kFirst.uCount)
    {
        return ReadWhole(acText + kFirst.uFirst, &kEvent.iValue) || Refuse(kLoader, "level", acText + kFirst.uFirst);
    }
    if (kEvent.uKind == GalacticStory::kEventFlag && kSecond.uCount)
    {
        return ReadWhole(acText + kSecond.uFirst, &kEvent.iValue) || Refuse(kLoader, "value", acText + kSecond.uFirst);
    }
    return true;
}

bool ReadNumbers(const Loader& kLoader, const Event& kEvent)
{
    const struct
    {
        unsigned int uKind;
        unsigned int uParam;
    } akNumbers[] = {{GalacticStory::kEventEnter, 5},          {GalacticStory::kEventEnter, 6},
                     {GalacticStory::kEventEnter, 7},          {GalacticStory::kEventLandOn, 5},
                     {GalacticStory::kEventLandOn, 6},         {GalacticStory::kEventLandOn, 7},
                     {GalacticStory::kEventConquer, 2},        {GalacticStory::kEventConstruct, 2},
                     {GalacticStory::kEventConstructLevel, 2}, {GalacticStory::kEventAccumulate, 1},
                     {GalacticStory::kEventDestroy, 3},        {GalacticStory::kEventDefeatHero, 2},
                     {GalacticStory::kEventWinBattles, 1}};
    for (unsigned int i = 0; i < sizeof(akNumbers) / sizeof(akNumbers[0]); ++i)
    {
        if (akNumbers[i].uKind != kEvent.uKind)
        {
            continue;
        }
        const Slot& kSlot = kEvent.akParams[akNumbers[i].uParam - 1];
        const char* pcToken = kLoader.pTables->acText + kSlot.uFirst;
        for (unsigned int t = 0; t < kSlot.uCount; ++t, pcToken += strlen(pcToken) + 1)
        {
            int iValue = 0;
            if (!ReadWhole(pcToken, &iValue))
            {
                return Refuse(kLoader, "a number is out of range:", pcToken);
            }
        }
    }
    return true;
}

bool Evaluated(const Loader& kLoader, const Event& kEvent)
{
    const char* const acText = kLoader.pTables->acText;
    if ((kEvent.uKind == GalacticStory::kEventEnter || kEvent.uKind == GalacticStory::kEventLandOn) &&
        kEvent.akParams[0].uCount)
    {
        int iRaid = 0;
        if (kEvent.akParams[6].uCount)
        {
            ReadWhole(acText + kEvent.akParams[6].uFirst, &iRaid);
        }
        if (kEvent.akParams[3].uCount || iRaid)
        {
            return Refuse(kLoader, "not built (todo 2026-12-31-full-story-campaign-support):",
                          kEvent.akParams[3].uCount ? "orbit unit types" : "raid");
        }
    }
    if (kEvent.uKind == GalacticStory::kEventWinBattles)
    {
        const Slot& kSlot = kEvent.akParams[2];
        const char* pcToken = acText + kSlot.uFirst;
        for (unsigned int t = 0; t < kSlot.uCount; ++t, pcToken += strlen(pcToken) + 1)
        {
            if (strncmp(pcToken, "CLASS_", 6) == 0)
            {
                return Refuse(kLoader, "not built (todo 2026-12-31-full-story-campaign-support): ship class", pcToken);
            }
        }
    }
    return true;
}

bool ReadCredits(const Tables& kTables, Event& kEvent)
{
    const Slot& kAmount = kEvent.akRewards[0];
    kEvent.fCredits = 0.0f;
    return FocNumbers::ParseFloat(kAmount.uCount ? kTables.acText + kAmount.uFirst : "", &kEvent.fCredits) &&
           fabsf(kEvent.fCredits) <= GalacticStory::kMaxCredits;
}

bool ReadEvent(Loader& kLoader, const pugi::xml_node& kNode, Event& kEvent)
{
    Tables& kTables = *kLoader.pTables;
    memset(&kEvent, 0, sizeof(kEvent));
    kEvent.bPopup = true;
    kEvent.bSound = true;
    char acName[kNameSize] = "";
    bool bFits = true;
    for (pugi::xml_attribute kAttribute = kNode.first_attribute(); kAttribute; kAttribute = kAttribute.next_attribute())
    {
        if (_stricmp(kAttribute.name(), "Name") == 0)
        {
            bFits = TrimName(kAttribute.value(), acName);
        }
    }
    kLoader.pcEvent = acName;
    if (!bFits)
    {
        return Refuse(kLoader, "its name is longer than 127 characters", acName);
    }
    if (!acName[0])
    {
        return Refuse(kLoader, "it has no name", acName);
    }
    GalacticStory::Upper(acName, acName, sizeof(acName));
    Fields kFields = {};
    for (pugi::xml_node kChild = kNode.first_child(); kChild; kChild = kChild.next_sibling())
    {
        if (kChild.type() == pugi::node_element && !ReadField(kLoader, kChild, kFields, kEvent))
        {
            return false;
        }
    }
    kEvent.uKind = KindOf(kakEvents, kEventKinds, kFields.acType);
    if (kEvent.uKind == kNone)
    {
        return Refuse(kLoader, "unknown event type", kFields.acType);
    }
    if (!ReadValues(kLoader, kEvent) || !ReadNumbers(kLoader, kEvent) || !Evaluated(kLoader, kEvent))
    {
        return false;
    }
    if (kakEvents[kEvent.uKind].pcOwner && !kLoader.abKindLogged[kEvent.uKind])
    {
        kLoader.abKindLogged[kEvent.uKind] = true;
        EawLog("galactic story %s: event type %s never triggers, not built (%s)", kLoader.pcFile,
               kakEvents[kEvent.uKind].pcName, kakEvents[kEvent.uKind].pcOwner);
    }
    kEvent.uReward = kFields.acReward[0] ? KindOf(kakRewards, GalacticStory::kRewardKinds, kFields.acReward) : kNone;
    if (kFields.acReward[0] && kEvent.uReward == kNone)
    {
        EawLog("galactic story %s: event %s has the unknown reward type '%s', no reward", kLoader.pcFile, acName,
               kFields.acReward);
    }
    if (kEvent.uReward == GalacticStory::kRewardCredits)
    {
        if (!ReadCredits(kTables, kEvent))
        {
            EawLog("galactic story %s: event %s credits '%s' refused, no reward", kLoader.pcFile, acName,
                   kEvent.akRewards[0].uCount ? kTables.acText + kEvent.akRewards[0].uFirst : "");
            kEvent.uReward = kNone;
        }
    }
    if (kEvent.uReward == GalacticStory::kRewardScreenText)
    {
        GalacticStory::TextRequest kRequest;
        const char* const pcWhy = GalacticStory::ReadScreenText(kTables.acText, kEvent, &kRequest);
        if (pcWhy)
        {
            EawLog("galactic story %s: event %s screen text refused, %s", kLoader.pcFile, acName, pcWhy);
            kEvent.uReward = kNone;
        }
        else if (kEvent.akRewards[5].uCount && !kRequest.bColour)
        {
            EawLog("galactic story %s: event %s screen text colour ignored, it is not three numbers", kLoader.pcFile,
                   acName);
        }
    }
    bool bShown = false;
    if (kEvent.uReward == GalacticStory::kRewardShowObjectives &&
        !GalacticStory::ReadShown(kTables.acText, kEvent, &bShown))
    {
        EawLog("galactic story %s: event %s objective display refused, its switch is no number", kLoader.pcFile, acName);
        kEvent.uReward = kNone;
    }
    if (kFields.acDialog[0] && !SafeFile(kFields.acDialog))
    {
        EawLog("galactic story %s: event %s dialog name '%s' refused", kLoader.pcFile, acName, kFields.acDialog);
        kFields.acDialog[0] = 0;
    }
    kEvent.bRemoveAfterRead = !kFields.acTag[0];
    kEvent.uKey = GalacticStory::NameKey(acName);
    return (AddText(kTables, acName, &kEvent.uName) && AddText(kTables, kFields.acBranch, &kEvent.uBranch) &&
            AddText(kTables, kFields.acDialog, &kEvent.uDialog) &&
            AddText(kTables, kFields.acVariable, &kEvent.uVariable) &&
            (!kFields.acVoice[0] || AddText(kTables, kFields.acVoice, &kEvent.uVoice)) &&
            AddText(kTables, kFields.acIncoming[0] ? kFields.acIncoming : kFields.acTag, &kEvent.uTag)) ||
           Refuse(kLoader, "the text table is full at", acName);
}

char* ReadFile(const char* pcFolder, const char* pcFile, size_t* puSize)
{
    if (!SafeFile(pcFile))
    {
        EawLog("galactic story: file name '%.127s' refused", pcFile);
        return 0;
    }
    char acKey[2 * kNameSize];
    strcpy_s(acKey, pcFolder);
    strcat_s(acKey, pcFile);
    if (!FocVfs::Exists(acKey))
    {
        EawLog("galactic story %s: the file is missing", pcFile);
        return 0;
    }
    if (FocVfs::Size(acKey) > GalacticStory::kMaxFileSize)
    {
        EawLog("galactic story %s: the file is larger than %u bytes, refused", pcFile, GalacticStory::kMaxFileSize);
        return 0;
    }
    char* const pcData = (char*)FocVfs::Read(acKey, puSize);
    if (!pcData)
    {
        EawLog("galactic story %s: the file cannot be read", pcFile);
    }
    return pcData;
}

enum Operand
{
    kNoOperand,
    kName,
    kNumber,
    kColour
};

struct Word
{
    const char* pcName;
    unsigned int uOperand;
};

const Word kakWords[GalacticStory::kStepKinds] = {
    {"TITLE", kName},         {"TEXT", kName},          {"TEXTCOLOR", kColour},   {"NEWLINE", kNumber},
    {"WAIT", kNumber},        {"IMAGE", kName},         {"CLEARTEXT", kNoOperand}, {"CLEARIMAGE", kNoOperand},
    {"EXTRA_TEXT", kNoOperand}, {"SFX", kName},         {"MUSIC", kName},         {"DIALOG", kName},
    {"MOVIE", kName},         {"MOVIE_ONCE", kName},    {"STOPMOVIE", kNoOperand}, {"LOADCINEMATIC", kName},
    {"ANIM", kNumber},        {"HIDECINEMATIC", kNumber}, {"PAUSE", kNumber},     {"WAIT_SPEECH", kNoOperand},
};

struct Reader
{
    const char* pc;
    const char* pcEnd;
    unsigned int uRow;
    unsigned int uTokenRow;
    char acToken[kNameSize];
    bool bLong;
};

bool NextToken(Reader& kReader)
{
    const char*& pc = kReader.pc;
    for (;;)
    {
        while (pc < kReader.pcEnd && ((unsigned char)*pc <= ' ' || *pc == ']'))
        {
            kReader.uRow += *pc == '\n' ? 1 : 0;
            ++pc;
        }
        if (pc == kReader.pcEnd || *pc != '#')
        {
            break;
        }
        while (pc < kReader.pcEnd && *pc != '\n')
        {
            ++pc;
        }
    }
    unsigned int uLength = 0;
    kReader.uTokenRow = kReader.uRow;
    kReader.bLong = false;
    for (; pc < kReader.pcEnd && (unsigned char)*pc > ' ' && *pc != ']'; ++pc)
    {
        if (uLength + 1 < sizeof(kReader.acToken))
        {
            kReader.acToken[uLength++] = *pc;
        }
        else
        {
            kReader.bLong = true;
        }
    }
    kReader.acToken[uLength] = 0;
    return uLength != 0;
}

bool Number(const char* pcText, int* piOut)
{
    pcText += *pcText == '+' ? 1 : 0;
    const char* const pcEnd = pcText + strlen(pcText);
    *piOut = 0;
    const std::from_chars_result kResult = std::from_chars(pcText, pcEnd, *piOut);
    if (kResult.ec == std::errc::result_out_of_range)
    {
        *piOut = *pcText == '-' ? -INT_MAX : INT_MAX;
    }
    return kResult.ec != std::errc::invalid_argument && kResult.ptr == pcEnd;
}

int ReadNumber(Reader& kReader)
{
    int iValue = 0;
    if (NextToken(kReader))
    {
        Number(kReader.acToken, &iValue);
    }
    return iValue;
}

int Within(int iValue, int iMost)
{
    return iValue < 0 ? 0 : iValue > iMost ? iMost : iValue;
}

unsigned int ReadColour(Reader& kReader)
{
    unsigned int uRgba = 0;
    for (unsigned int i = 0; i < 3; ++i)
    {
        uRgba = (uRgba << 8) | (unsigned int)Within(ReadNumber(kReader), 255);
    }
    const Reader kBefore = kReader;
    int iAlpha = 0;
    if (!NextToken(kReader) || !Number(kReader.acToken, &iAlpha))
    {
        kReader = kBefore;
        iAlpha = 255;
    }
    return (uRgba << 8) | (unsigned int)Within(iAlpha, 255);
}

void ReadName(Reader& kReader, char* acOut)
{
    NextToken(kReader);
    size_t uLength = strlen(kReader.acToken);
    const bool bQuoted = uLength >= 2 && kReader.acToken[0] == '"' && kReader.acToken[uLength - 1] == '"';
    uLength -= bQuoted ? 2 : 0;
    memcpy(acOut, kReader.acToken + (bQuoted ? 1 : 0), uLength);
    acOut[uLength] = 0;
}

bool ReadXml(const char* pcFile, pugi::xml_document& kDoc)
{
    size_t uSize = 0;
    char* const pcData = ReadFile("DATA\\XML\\", pcFile, &uSize);
    if (!pcData)
    {
        return false;
    }
    const FocXml::Result eResult = FocXml::Parse(pcFile, pcData, uSize, kDoc);
    FocVfs::Free(pcData);
    return eResult != FocXml::Refused;
}

void FullOrder(const unsigned int* puKeys, unsigned int uKeys, unsigned int* puOrder)
{
    bool abPlaced[GalacticStory::kMaxPlotEvents] = {};
    unsigned int uOrder = GalacticStory::WalkOrder(puKeys, uKeys, puOrder);
    for (unsigned int i = 0; i < uOrder; ++i)
    {
        abPlaced[puOrder[i]] = true;
    }
    for (unsigned int i = 0; i < uKeys; ++i)
    {
        if (!abPlaced[i])
        {
            puOrder[uOrder++] = i;
        }
    }
}

bool SortEvents(Tables& kTables, unsigned int uFirst, unsigned int uEvents)
{
    if (!uEvents)
    {
        return true;
    }
    Event* const pCopy = (Event*)EawAlloc(uEvents * sizeof(Event));
    if (!pCopy)
    {
        return false;
    }
    memcpy(pCopy, kTables.akEvents + uFirst, uEvents * sizeof(Event));
    unsigned int auKeys[GalacticStory::kMaxPlotEvents];
    unsigned int auOrder[GalacticStory::kMaxPlotEvents];
    for (unsigned int i = 0; i < uEvents; ++i)
    {
        auKeys[i] = pCopy[i].uKey;
    }
    FullOrder(auKeys, uEvents, auOrder);
    for (unsigned int i = 0; i < uEvents; ++i)
    {
        kTables.akEvents[uFirst + i] = pCopy[auOrder[i]];
    }
    EawFree(pCopy);
    return true;
}

bool ResolveLines(const Loader& kLoader, unsigned int uFirst, unsigned int uEvents)
{
    Tables& kTables = *kLoader.pTables;
    for (unsigned int e = uFirst; e < uFirst + uEvents; ++e)
    {
        Event& kEvent = kTables.akEvents[e];
        kEvent.bActive = kEvent.uLines == 0;
        for (unsigned int l = 0; l < kEvent.uLines; ++l)
        {
            const Slot kNames = kEvent.akLines[l];
            Slot& kLine = kEvent.akLines[l];
            kLine.uFirst = kTables.uLinks;
            kLine.uCount = 0;
            const char* pcName = kTables.acText + kNames.uFirst;
            for (unsigned int n = 0; n < kNames.uCount; ++n, pcName += strlen(pcName) + 1)
            {
                const unsigned int uFound = GalacticStory::FindIn(kTables, uFirst, uEvents, pcName);
                if (uFound == kNone)
                {
                    EawLog("galactic story %s: event %s names the unknown prerequisite %s", kLoader.pcFile,
                           kTables.acText + kEvent.uName, pcName);
                    continue;
                }
                if (kTables.uLinks >= GalacticStory::kMaxLinks)
                {
                    return false;
                }
                kTables.auLinks[kTables.uLinks++] = (unsigned short)uFound;
                ++kLine.uCount;
            }
        }
    }
    return true;
}

template <typename Fn>
void ForEachLink(const Tables& kTables, unsigned int uFirst, unsigned int uEvents, Fn fnLink)
{
    unsigned int auSeen[GalacticStory::kMaxPlotEvents] = {};
    for (unsigned int e = uFirst; e < uFirst + uEvents; ++e)
    {
        const Event& kEvent = kTables.akEvents[e];
        for (unsigned int l = 0; l < kEvent.uLines; ++l)
        {
            for (unsigned int n = 0; n < kEvent.akLines[l].uCount; ++n)
            {
                const unsigned int uNeeded = kTables.auLinks[kEvent.akLines[l].uFirst + n];
                if (auSeen[uNeeded - uFirst] != e + 1)
                {
                    auSeen[uNeeded - uFirst] = e + 1;
                    fnLink(uNeeded, e);
                }
            }
        }
    }
}

void LinkDependants(Tables& kTables, unsigned int uFirst, unsigned int uEvents, unsigned int uLinks)
{
    ForEachLink(kTables, uFirst, uEvents,
                [&](unsigned int uNeeded, unsigned int) { ++kTables.akEvents[uNeeded].kDependants.uCount; });
    unsigned int uNext = uLinks;
    for (unsigned int e = uFirst; e < uFirst + uEvents; ++e)
    {
        Slot& kDependants = kTables.akEvents[e].kDependants;
        kDependants.uFirst = uNext;
        uNext += kDependants.uCount;
        kDependants.uCount = 0;
    }
    ForEachLink(kTables, uFirst, uEvents, [&](unsigned int uNeeded, unsigned int uEvent) {
        Slot& kDependants = kTables.akEvents[uNeeded].kDependants;
        kTables.auDependants[kDependants.uFirst + kDependants.uCount++] = (unsigned short)uEvent;
    });
}

unsigned int ReadEvents(Loader& kLoader, const pugi::xml_node& kRoot)
{
    Tables& kTables = *kLoader.pTables;
    const unsigned int uFirst = kTables.uEvents;
    unsigned int uEvents = 0;
    for (pugi::xml_node kNode = kRoot.first_child(); kNode; kNode = kNode.next_sibling())
    {
        if (kNode.type() != pugi::node_element || _stricmp(kNode.name(), "Event") != 0)
        {
            continue;
        }
        Event kEvent;
        const unsigned int uText = kTables.uText;
        if (!ReadEvent(kLoader, kNode, kEvent))
        {
            kTables.uText = uText;
            continue;
        }
        const char* const pcName = kTables.acText + kEvent.uName;
        const unsigned int uSame = GalacticStory::FindIn(kTables, uFirst, uEvents, pcName);
        if (uSame != kNone)
        {
            EawLog("galactic story %s: a later event %s replaces the earlier one", kLoader.pcFile, pcName);
            kTables.akEvents[uSame] = kEvent;
            continue;
        }
        if (uEvents >= GalacticStory::kMaxPlotEvents || uFirst + uEvents >= GalacticStory::kMaxEvents)
        {
            EawLog("galactic story %s: the event table is full (%u per plot, %u in all), event %s and the rest refused",
                   kLoader.pcFile, GalacticStory::kMaxPlotEvents, GalacticStory::kMaxEvents, pcName);
            kTables.uText = uText;
            break;
        }
        kTables.akEvents[uFirst + uEvents++] = kEvent;
    }
    return uEvents;
}

unsigned int BuildEvents(Loader& kLoader, unsigned int uPlot, const pugi::xml_node& kRoot)
{
    Tables& kTables = *kLoader.pTables;
    const unsigned int uFirst = kTables.uEvents;
    const unsigned int uLinks = kTables.uLinks;
    const unsigned int uEvents = ReadEvents(kLoader, kRoot);
    if (!SortEvents(kTables, uFirst, uEvents) || !ResolveLines(kLoader, uFirst, uEvents))
    {
        return kNone;
    }
    LinkDependants(kTables, uFirst, uEvents, uLinks);
    for (unsigned int e = uFirst; e < uFirst + uEvents; ++e)
    {
        kTables.akEvents[e].uPlot = uPlot;
    }
    return uEvents;
}

void LoadSubPlot(Loader& kLoader, int iPlayer, const char* pcFile, bool bActive, const char* pcScript)
{
    Tables& kTables = *kLoader.pTables;
    pugi::xml_document kDoc;
    if (!ReadXml(pcFile, kDoc))
    {
        return;
    }
    kLoader.pcFile = pcFile;
    const unsigned int uFirst = kTables.uEvents;
    const unsigned int uText = kTables.uText;
    const unsigned int uLinks = kTables.uLinks;
    unsigned int uPlot = 0;
    while (uPlot < kTables.uPlots && strcmp(kTables.akPlots[uPlot].acName, pcFile) != 0)
    {
        ++uPlot;
    }
    const unsigned int uEvents = BuildEvents(kLoader, uPlot, kDoc.document_element());
    if (uEvents == kNone)
    {
        EawLog("galactic story %s: no room for its events and prerequisites, the plot is refused", pcFile);
        kTables.uText = uText;
        kTables.uLinks = uLinks;
        return;
    }
    kTables.uEvents += uEvents;
    if (uPlot == kTables.uPlots)
    {
        ++kTables.uPlots;
    }
    else
    {
        EawLog("galactic story %s: loaded again, the later one replaces the earlier", pcFile);
    }
    Plot& kPlot = kTables.akPlots[uPlot];
    strcpy_s(kPlot.acName, pcFile);
    kPlot.iPlayer = iPlayer;
    kPlot.bActive = bActive;
    kPlot.uSerial = ++kTables.uSerial;
    kPlot.uFirst = uFirst;
    kPlot.uEvents = uEvents;
    strcpy_s(kPlot.acScript, pcScript);
    EawLog("galactic story %s: player %d %s events %u", pcFile, iPlayer, bActive ? "active" : "suspended", uEvents);
}

void LoadManifest(Loader& kLoader, int iPlayer, const char* pcFile)
{
    Tables& kTables = *kLoader.pTables;
    pugi::xml_document kDoc;
    if (!ReadXml(pcFile, kDoc))
    {
        return;
    }
    char acScript[kNameSize] = "";
    const pugi::xml_node kRoot = kDoc.document_element();
    for (pugi::xml_node kNode = kRoot.first_child(); kNode; kNode = kNode.next_sibling())
    {
        if (kNode.type() != pugi::node_element)
        {
            continue;
        }
        char acValue[kNameSize];
        const bool bFits = TrimName(ValueOf(kNode), acValue);
        if (_stricmp(kNode.name(), "Lua_Script") == 0)
        {
            if (!bFits)
            {
                EawLog("galactic story %s: a script name is longer than 127 characters, refused", pcFile);
            }
            strcpy_s(acScript, bFits ? acValue : "");
            continue;
        }
        const bool bActive = _stricmp(kNode.name(), "Active_Plot") == 0;
        if (!bActive && _stricmp(kNode.name(), "Suspended_Plot") != 0)
        {
            EawLog("galactic story %s: unexpected key '%.127s'", pcFile, kNode.name());
            continue;
        }
        char acHeld[kNameSize];
        strcpy_s(acHeld, acScript);
        acScript[0] = 0;
        if (!bFits)
        {
            EawLog("galactic story %s: a plot name is longer than 127 characters, refused", pcFile);
            continue;
        }
        if (!acValue[0])
        {
            continue;
        }
        if (kTables.uLoads >= GalacticStory::kMaxPlots)
        {
            EawLog("galactic story %s: more than %u plots, %s and the rest refused", pcFile, GalacticStory::kMaxPlots,
                   acValue);
            return;
        }
        ++kTables.uLoads;
        LoadSubPlot(kLoader, iPlayer, acValue, bActive, acHeld);
    }
}

void Chain(const unsigned int* puHashes, GalacticStory::Before pfnBefore, const void* pUser, unsigned int uEntry,
           unsigned int uBuckets, unsigned int* puChain, unsigned int& uChain)
{
    const unsigned int uMask = uBuckets - 1;
    const unsigned int uBucket = puHashes[uEntry] & uMask;
    unsigned int uAt = 0;
    while (uAt < uChain && (puHashes[puChain[uAt]] & uMask) != uBucket)
    {
        ++uAt;
    }
    while (uAt < uChain && (puHashes[puChain[uAt]] & uMask) == uBucket && pfnBefore(puChain[uAt], uEntry, pUser))
    {
        ++uAt;
    }
    memmove(puChain + uAt + 1, puChain + uAt, (uChain - uAt) * sizeof(puChain[0]));
    puChain[uAt] = uEntry;
    ++uChain;
}

bool KeyBefore(unsigned int uA, unsigned int uB, const void* pUser)
{
    const unsigned int* const puKeys = (const unsigned int*)pUser;
    return puKeys[uA] < puKeys[uB];
}
}

bool GalacticStory::ReadShown(const char* pcTexts, const Event& kEvent, bool* pbOut)
{
    int iShown = 1;
    if (kEvent.akRewards[0].uCount && !Number(pcTexts + kEvent.akRewards[0].uFirst, &iShown))
    {
        return false;
    }
    *pbOut = iShown != 0;
    return true;
}

const char* GalacticStory::ReadScreenText(const char* pcTexts, const Event& kEvent, TextRequest* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    const Slot* const pkParams = kEvent.akRewards;
    if (!pkParams[0].uCount)
    {
        return "it names no text";
    }
    double dSeconds = kTextSeconds;
    if (pkParams[1].uCount)
    {
        const char* pcSeconds = pcTexts + pkParams[1].uFirst;
        pcSeconds += *pcSeconds == '+' ? 1 : 0;
        double dRead = 0.0;
        const std::from_chars_result kResult = std::from_chars(pcSeconds, pcSeconds + strlen(pcSeconds), dRead);
        if (kResult.ec == std::errc::result_out_of_range || !(fabs(dRead) <= kMaxSeconds))
        {
            return "its seconds are out of range";
        }
        dSeconds = kResult.ec == std::errc() ? dRead : 0.0;
    }
    strcpy_s(pOut->acText, pcTexts + pkParams[0].uFirst);
    strcpy_s(pOut->acVariable, pkParams[2].uCount ? pcTexts + pkParams[2].uFirst : "");
    pOut->fSeconds = (float)dSeconds;
    pOut->bStays = dSeconds == -1.0;
    pOut->bRemove = pkParams[3].uCount || (!pOut->bStays && !(pOut->fSeconds > 0.0f));
    double dTeletype = 1.0;
    if (pkParams[4].uCount)
    {
        dTeletype = 0.0;
        FocNumbers::ParseNumber(pcTexts + pkParams[4].uFirst, &dTeletype);
    }
    pOut->bTeletype = fabs(dTeletype) >= 1.0;
    const char* pcColour = pcTexts + pkParams[5].uFirst;
    unsigned int uRead = 0;
    for (; uRead < 3 && uRead < pkParams[5].uCount; ++uRead, pcColour += strlen(pcColour) + 1)
    {
        const char* const pcNumber = pcColour + (*pcColour == '+' ? 1 : 0);
        const char* const pcEnd = pcNumber + strlen(pcNumber);
        double dChannel = 0.0;
        const std::from_chars_result kResult = std::from_chars(pcNumber, pcEnd, dChannel);
        if (kResult.ec != std::errc() || kResult.ptr != pcEnd || !(fabs(dChannel) <= 1.0e9))
        {
            break;
        }
        pOut->uRgba = (pOut->uRgba << 8) | ((unsigned int)(long long)(float)dChannel & 0xFF);
    }
    pOut->bColour = uRead == 3;
    pOut->uRgba = pOut->bColour ? (pOut->uRgba << 8) | 0xFFu : 0;
    const char* const pcStyle = pkParams[6].uCount ? pcTexts + pkParams[6].uFirst : "";
    pOut->uStyle = _stricmp(pcStyle, "HINT") == 0     ? kTextHint
                   : _stricmp(pcStyle, "SYSTEM") == 0 ? kTextSystem
                   : _stricmp(pcStyle, "TASK") == 0   ? kTextTask
                                                      : kTextSpeech;
    return 0;
}

unsigned int GalacticStory::NameKey(const char* pcName)
{
    unsigned int uCrc = 0xFFFFFFFFu;
    for (; *pcName; ++pcName)
    {
        uCrc ^= (unsigned char)*pcName;
        for (int iBit = 0; iBit < 8; ++iBit)
        {
            uCrc = (uCrc >> 1) ^ ((uCrc & 1) ? 0xEDB88320u : 0u);
        }
    }
    return ~uCrc;
}

unsigned int GalacticStory::MixHash(unsigned int uValue)
{
    const long long iKey = uValue & 0x7FFFFFFFu;
    long long iValue = 16807 * (iKey % 127773) - 2836 * (iKey / 127773);
    if (iValue < 0)
    {
        iValue += 0x7FFFFFFF;
    }
    return (unsigned int)iValue;
}

void GalacticStory::TableWalk(const unsigned int* puHashes, unsigned int uCount, Before pfnBefore, const void* pUser,
                              unsigned int* puOrder, unsigned int* puWork)
{
    unsigned int uBuckets = 8;
    unsigned int uChain = 0;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (uChain + 1 > uBuckets)
        {
            uBuckets *= uBuckets < 512 ? 8 : 2;
            const unsigned int uOld = uChain;
            memcpy(puWork, puOrder, uOld * sizeof(puWork[0]));
            uChain = 0;
            for (unsigned int j = 0; j < uOld; ++j)
            {
                Chain(puHashes, pfnBefore, pUser, puWork[j], uBuckets, puOrder, uChain);
            }
        }
        Chain(puHashes, pfnBefore, pUser, i, uBuckets, puOrder, uChain);
    }
}

unsigned int GalacticStory::WalkOrder(const unsigned int* puKeys, unsigned int uKeys, unsigned int* puOrder)
{
    unsigned int auEntries[kMaxPlotEvents];
    unsigned int auKeys[kMaxPlotEvents];
    unsigned int auHashes[kMaxPlotEvents];
    unsigned int auWork[kMaxPlotEvents];
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < uKeys && uCount < kMaxPlotEvents; ++i)
    {
        bool bKnown = false;
        for (unsigned int j = 0; j < uCount && !bKnown; ++j)
        {
            bKnown = auKeys[j] == puKeys[i];
        }
        if (!bKnown)
        {
            auEntries[uCount] = i;
            auKeys[uCount] = puKeys[i];
            auHashes[uCount++] = MixHash(puKeys[i] ^ 0xDEADBEEFu);
        }
    }
    TableWalk(auHashes, uCount, KeyBefore, auKeys, puOrder, auWork);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        puOrder[i] = auEntries[puOrder[i]];
    }
    return uCount;
}

void GalacticStory::Upper(const char* pcIn, char* acOut, size_t uSize)
{
    size_t i = 0;
    for (; pcIn[i] && i + 1 < uSize; ++i)
    {
        acOut[i] = pcIn[i] >= 'a' && pcIn[i] <= 'z' ? (char)(pcIn[i] - 'a' + 'A') : pcIn[i];
    }
    acOut[i] = 0;
}

unsigned int GalacticStory::FindIn(const Tables& kTables, unsigned int uFirst, unsigned int uEvents, const char* pcName)
{
    char acName[kNameSize];
    Upper(pcName, acName, sizeof(acName));
    const unsigned int uKey = NameKey(acName);
    for (unsigned int e = uFirst; e < uFirst + uEvents; ++e)
    {
        const Event& kEvent = kTables.akEvents[e];
        if (kEvent.uKey == uKey && strcmp(kTables.acText + kEvent.uName, acName) == 0)
        {
            return e;
        }
    }
    return kNone;
}

const char* GalacticStory::RewardName(unsigned int uReward)
{
    return uReward < kRewardKinds ? kakRewards[uReward].pcName : "";
}

const char* GalacticStory::RewardOwner(unsigned int uReward)
{
    return uReward < kRewardKinds && kakRewards[uReward].pcOwner ? kakRewards[uReward].pcOwner : "";
}

void GalacticStory::OrderPlots(Tables& kTables)
{
    unsigned int auLive[kMaxPlots];
    unsigned int auKeys[kMaxPlots];
    unsigned int uLive = 0;
    for (unsigned int i = 0; i < kTables.uPlots; ++i)
    {
        const Plot& kPlot = kTables.akPlots[i];
        if (!kPlot.uSerial)
        {
            continue;
        }
        unsigned int uAt = uLive++;
        while (uAt && kPlot.bGenerated && kTables.akPlots[auLive[uAt - 1]].bGenerated &&
               kTables.akPlots[auLive[uAt - 1]].uSerial > kPlot.uSerial)
        {
            auLive[uAt] = auLive[uAt - 1];
            --uAt;
        }
        auLive[uAt] = i;
    }
    memset(kTables.auHeard, 0, sizeof(kTables.auHeard));
    for (unsigned int i = 0; i < uLive; ++i)
    {
        const Plot& kPlot = kTables.akPlots[auLive[i]];
        auKeys[i] = NameKey(kPlot.acName);
        for (unsigned int e = kPlot.uFirst; e < kPlot.uFirst + kPlot.uEvents; ++e)
        {
            if (kTables.akEvents[e].uKind < kEventsBuilt)
            {
                ++kTables.auHeard[kTables.akEvents[e].uKind];
            }
        }
    }
    FullOrder(auKeys, uLive, kTables.auWalk);
    for (unsigned int i = 0; i < uLive; ++i)
    {
        kTables.auWalk[i] = auLive[kTables.auWalk[i]];
    }
    kTables.uWalk = uLive;
}

int GalacticStory::AddPlot(Tables& kTables, const char* pcName, int iPlayer, const pugi::xml_node& kRoot,
                           unsigned int uEvents)
{
    unsigned int uPlot = kTables.uFilePlots;
    while (uPlot < kTables.uPlots && kTables.akPlots[uPlot].uSerial)
    {
        ++uPlot;
    }
    const unsigned int uBlock = uPlot - kTables.uFilePlots + 1;
    const unsigned int uBlockEvents = 2 * kTables.uRandomSteps + 1;
    const unsigned int uEventsAway = uBlock * uBlockEvents;
    const unsigned int uLinksAway = uBlock * (uBlockEvents - 1);
    const unsigned int uTextAway = uBlock * uBlockEvents * kGeneratedText;
    if (uPlot >= kMaxPlots || uEventsAway > kMaxEvents - kTables.uEvents || uLinksAway > kMaxLinks - kTables.uLinks ||
        uTextAway > kTextSize - kTables.uText)
    {
        EawLog("galactic story: no room for the random plot %s, %u plots run", pcName, kTables.uWalk);
        return -1;
    }
    const unsigned int uHeldEvents = kTables.uEvents;
    const unsigned int uHeldLinks = kTables.uLinks;
    const unsigned int uHeldText = kTables.uText;
    const unsigned int uFirst = kMaxEvents - uEventsAway;
    kTables.uEvents = uFirst;
    kTables.uLinks = kMaxLinks - uLinksAway;
    kTables.uText = kTextSize - uTextAway;
    Loader kLoader = {};
    kLoader.pTables = &kTables;
    kLoader.pcFile = pcName;
    kLoader.bGenerated = true;
    const unsigned int uBuilt = BuildEvents(kLoader, uPlot, kRoot);
    kTables.uEvents = uHeldEvents;
    kTables.uLinks = uHeldLinks;
    kTables.uText = uHeldText;
    if (uBuilt != uEvents)
    {
        EawLog("galactic story: the random plot %s is not whole, dropped", pcName);
        return -1;
    }
    kTables.uPlots = uPlot == kTables.uPlots ? uPlot + 1 : kTables.uPlots;
    Plot& kPlot = kTables.akPlots[uPlot];
    strcpy_s(kPlot.acName, pcName);
    kPlot.iPlayer = iPlayer;
    kPlot.bActive = true;
    kPlot.bGenerated = true;
    kPlot.uSerial = ++kTables.uSerial;
    kPlot.uFirst = uFirst;
    kPlot.uEvents = uBuilt;
    OrderPlots(kTables);
    return (int)uPlot;
}

void GalacticStory::RemovePlot(Tables& kTables, unsigned int uPlot)
{
    memset(&kTables.akPlots[uPlot], 0, sizeof(Plot));
    OrderPlots(kTables);
}

const char* GalacticStory::EditParameter(Tables& kTables, unsigned int uEvent, bool bReward, unsigned int uParam,
                                         const char* pcTokens, unsigned int uTokens, unsigned int uSize)
{
    const unsigned int uGenerated =
        (kTables.uPlots - kTables.uFilePlots) * (2 * kTables.uRandomSteps + 1) * kGeneratedText;
    const unsigned int uFree = kTextSize - kTables.uText - uGenerated;
    unsigned int uRoom = 32;
    while (uRoom < uSize)
    {
        uRoom *= 2;
    }
    if (uTokens > kMaxTokens || uRoom > uFree)
    {
        return uTokens > kMaxTokens ? "it has too many values" : "the text table is full";
    }
    Event kNew = kTables.akEvents[uEvent];
    Slot& kSlot = bReward ? kNew.akRewards[uParam] : kNew.akParams[uParam];
    const unsigned int uOld = kSlot.uFirst;
    char* const pcScratch = kTables.acText + kTables.uText;
    memcpy(pcScratch, pcTokens, uSize);
    kSlot.uFirst = kTables.uText;
    kSlot.uCount = (unsigned short)uTokens;
    if (!bReward)
    {
        Loader kLoader = {};
        kLoader.pTables = &kTables;
        kLoader.pcFile = "";
        kLoader.pcEvent = "";
        kNew.iValue = 0;
        kNew.uDuration = 0;
        kNew.bCounted = false;
        const bool bMuted = EawMuteLog(true);
        const bool bFits = ReadValues(kLoader, kNew) && ReadNumbers(kLoader, kNew) && Evaluated(kLoader, kNew);
        EawMuteLog(bMuted);
        if (!bFits)
        {
            return "the event type cannot take it";
        }
    }
    else if (!uParam && kNew.uReward == kRewardCredits && !ReadCredits(kTables, kNew))
    {
        return "the credits are no number in range";
    }
    if (uSize <= kSlot.uRoom)
    {
        memcpy(kTables.acText + uOld, pcScratch, uSize);
        kSlot.uFirst = uOld;
    }
    else
    {
        kSlot.uRoom = (unsigned short)uRoom;
        kTables.uText += uRoom;
    }
    kTables.akEvents[uEvent] = kNew;
    return 0;
}

bool GalacticStory::EditReward(Tables& kTables, unsigned int uEvent, const char* pcReward)
{
    Event& kEvent = kTables.akEvents[uEvent];
    kEvent.uReward = KindOf(kakRewards, kRewardKinds, pcReward);
    if (kEvent.uReward == kRewardCredits && !ReadCredits(kTables, kEvent))
    {
        kEvent.fCredits = 0.0f;
    }
    return kEvent.uReward != kNone;
}

void GalacticStory::LoadPlots(Tables& kTables, const FocCampaign::Start& kStart)
{
    kTables.uText = 1;
    Loader kLoader = {};
    kLoader.pTables = &kTables;
    for (unsigned int i = 0; i < kStart.uStories; ++i)
    {
        LoadManifest(kLoader, (int)kStart.akStories[i].uPlayer, kStart.akStories[i].acFile);
    }
    kTables.uFilePlots = kTables.uPlots;
    OrderPlots(kTables);
}

const char* GalacticStory::StepName(unsigned int uKind)
{
    return uKind < kStepKinds ? kakWords[uKind].pcName : "";
}

bool GalacticStory::ParseDialog(const char* pcFile, const char* pcText, size_t uSize, int iChapter, Chapter* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    Reader kReader = {pcText, pcText + uSize, 1};
    if (uSize >= 3 && memcmp(pcText, "\xEF\xBB\xBF", 3) == 0)
    {
        kReader.pc += 3;
    }
    unsigned int uChapters = 0;
    bool bInside = false;
    bool bLimitLogged = false;
    while (NextToken(kReader))
    {
        char acWord[kNameSize];
        Upper(kReader.acToken, acWord, sizeof(acWord));
        if (strcmp(acWord, "[CHAPTER") == 0)
        {
            const int iNumber = ReadNumber(kReader);
            bInside = ++uChapters <= kMaxChapters && iNumber >= 0 && iNumber <= kMaxChapter && iNumber == iChapter &&
                      !pOut->bFound;
            pOut->bFound = pOut->bFound || bInside;
            if (uChapters == kMaxChapters + 1)
            {
                EawLog("galactic story %s: more than %u chapters, the rest is refused", pcFile, kMaxChapters);
            }
            else if (iNumber < 0 || iNumber > kMaxChapter)
            {
                EawLog("galactic story %s: chapter %d in row %u refused", pcFile, iNumber, kReader.uTokenRow);
            }
            continue;
        }
        unsigned int uKind = 0;
        while (uKind < kStepKinds && (kReader.bLong || strcmp(acWord, kakWords[uKind].pcName) != 0))
        {
            ++uKind;
        }
        if (uKind == kStepKinds)
        {
            EawLog("galactic story %s: unknown word %s in row %u, the whole script fails", pcFile, kReader.acToken,
                   kReader.uTokenRow);
            memset(pOut, 0, sizeof(*pOut));
            pOut->bFailed = true;
            return false;
        }
        DialogStep kStep = {uKind};
        kReader.bLong = false;
        if (kakWords[uKind].uOperand == kName)
        {
            ReadName(kReader, kStep.acName);
        }
        else if (kakWords[uKind].uOperand == kNumber)
        {
            kStep.iValue = Within(ReadNumber(kReader), uKind == kStepNewline ? kMaxBlankLines
                                                       : uKind == kStepWait  ? kMaxWait
                                                                             : INT_MAX);
        }
        else if (kakWords[uKind].uOperand == kColour)
        {
            kStep.uRgba = ReadColour(kReader);
        }
        if (!bInside)
        {
            continue;
        }
        if (kReader.bLong)
        {
            EawLog("galactic story %s: the name in row %u is too long, refused", pcFile, kReader.uTokenRow);
        }
        else if (pOut->uSteps < kMaxSteps)
        {
            pOut->akSteps[pOut->uSteps++] = kStep;
        }
        else if (!bLimitLogged)
        {
            bLimitLogged = true;
            EawLog("galactic story %s: chapter %d has more than %u steps, the rest is refused", pcFile, iChapter,
                   kMaxSteps);
        }
    }
    if (!pOut->bFound)
    {
        EawLog("galactic story %s: chapter %d is missing", pcFile, iChapter);
    }
    return pOut->bFound;
}

bool GalacticStory::LoadDialog(const char* pcDialog, int iChapter, Chapter* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    char acFile[kNameSize + 4];
    strcpy_s(acFile, pcDialog);
    const size_t uLength = strlen(acFile);
    if (uLength < 4 || _stricmp(acFile + uLength - 4, ".txt") != 0)
    {
        strcat_s(acFile, ".txt");
    }
    size_t uSize = 0;
    char* const pcData = ReadFile("DATA\\SCRIPTS\\STORY\\", acFile, &uSize);
    if (!pcData)
    {
        pOut->bFailed = true;
        return false;
    }
    const bool bFound = ParseDialog(acFile, pcData, uSize, iChapter, pOut);
    FocVfs::Free(pcData);
    return bFound;
}

const char* GalacticStory::GoalLine(const Goal& kGoal, const Chapter& kChapter)
{
    for (unsigned int i = 0; i < kChapter.uSteps; ++i)
    {
        if (kChapter.akSteps[i].uKind == kStepText)
        {
            return kChapter.akSteps[i].acName;
        }
    }
    return kGoal.acTag;
}
