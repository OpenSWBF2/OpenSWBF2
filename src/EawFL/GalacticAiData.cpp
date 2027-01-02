#include "EawFL/GalacticAiData.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticAiEquations.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using namespace GalacticAiData;
using FocDatabase::Node;
using GalacticAutoResolve::Mask;
using GalacticTypes::NodeValue;
using GalacticTypes::SameName;

const unsigned int kMaxFiles = 512;
const unsigned int kKeySize = 260;
const unsigned int kMaxRefs = 262144;
const unsigned int kMaxTextPool = 262144;
const unsigned int kMaxAllForces = 4096;
const unsigned int kMaxTeams = 16384;
const unsigned int kMaxLists = 256;
const unsigned int kMaxTypesPerList = 128;
const unsigned int kMaxExclusions = 64;
const unsigned int kOrderSize = kMaxPlans > kMaxGoals ? kMaxPlans : kMaxGoals;
const unsigned int kTokenSize = 256;
const char kListSeparators[] = ", ";

struct CategoryName
{
    char acName[kNameSize];
    unsigned int uValue;
};

struct CategoryList
{
    Mask uMask;
    Range kTypes;
};

struct Files
{
    unsigned int uCount;
    char aacKeys[kMaxFiles][kKeySize];
};

struct Order
{
    unsigned int auHashes[kOrderSize];
    unsigned int auFirst[kOrderSize];
    unsigned int auSecond[kOrderSize];
    unsigned int auWork[kOrderSize];
    const char* apcNames[kOrderSize];
    char aacNames[kOrderSize][kNameSize];
    unsigned int auKeys[kOrderSize];
};

struct State
{
    unsigned int uCategories;
    unsigned int uGoals;
    unsigned int uSets;
    unsigned int uEntries;
    unsigned int uRows;
    unsigned int uTemplates;
    unsigned int uTypes;
    unsigned int uPlans;
    unsigned int uForces;
    unsigned int uTeams;
    unsigned int uLists;
    unsigned int uRefs;
    unsigned int uText;
    unsigned int uAiPlayers;
    bool bFull;
    double dReservation;
    CategoryName akCategories[kMaxCategories];
    Goal akGoals[kMaxGoals];
    Set akSets[kMaxSets];
    Entry akEntries[kMaxEntries];
    Row akRows[kMaxRows];
    Template akTemplates[kMaxTemplates];
    PlayerType akTypes[kMaxPlayerTypes];
    Plan akPlans[kMaxPlans];
    Plan akSorted[kMaxPlans];
    Force akForces[kMaxAllForces];
    Team akTeams[kMaxTeams];
    CategoryList akLists[kMaxLists];
    unsigned int auRefs[kMaxRefs];
    char acText[kMaxTextPool];
    unsigned int auPlayers[FocCampaign::kMaxPlayers];
    Files kFiles;
    Order kOrder;
};

State* spState;
int siTestSeat = -1;
char sacTestType[kNameSize];
const Row kNoRow = {"", 1.0, 1.0, 1.0, 1.0};
const int kSeatLevel = 1;

bool NameFits(const char* pcWhat, const char* pcName)
{
    if (pcName && pcName[0] && strlen(pcName) < kNameSize)
    {
        return true;
    }
    EawLog("galactic ai: a %s has no usable name", pcWhat);
    return false;
}

bool Room(const char* pcWhat, unsigned int uUsed, unsigned int uMax)
{
    if (uUsed < uMax)
    {
        return true;
    }
    if (!spState->bFull)
    {
        spState->bFull = true;
        EawLog("galactic ai: more than %u %s, the rest is refused", uMax, pcWhat);
    }
    return false;
}

void Push(Range& kRange, unsigned int uValue)
{
    if (Room("list entries", spState->uRefs, kMaxRefs))
    {
        spState->auRefs[spState->uRefs++] = uValue;
        ++kRange.uCount;
    }
}

Range Open()
{
    const Range kRange = {spState->uRefs, 0};
    return kRange;
}

unsigned int AddText(const char* pcText)
{
    const unsigned int uSize = (unsigned int)strlen(pcText) + 1;
    if (!Room("name characters", spState->uText + uSize, kMaxTextPool))
    {
        return kNone;
    }
    const unsigned int uText = spState->uText;
    memcpy(spState->acText + uText, pcText, uSize);
    spState->uText += uSize;
    return uText;
}

template <typename Row_>
unsigned int FindNamed(const Row_* pRows, unsigned int uRows, const char* pcName)
{
    for (unsigned int i = 0; i < uRows; ++i)
    {
        if (SameName(pRows[i].acName, pcName))
        {
            return i;
        }
    }
    return kNone;
}

template <typename Fn>
void ForEachToken(const char* pcText, const char* pcSeparators, Fn fnToken)
{
    char acToken[kTokenSize];
    while ((pcText = FocNumbers::NextToken(pcText, pcSeparators, acToken, sizeof(acToken))) != 0)
    {
        if (acToken[0])
        {
            fnToken(acToken);
        }
    }
}

template <typename Fn>
void ForEachChild(Node uNode, Fn fnChild)
{
    if (uNode == FocDatabase::kNone)
    {
        return;
    }
    for (Node n = FocDatabase::FirstChild(uNode); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        fnChild(n);
    }
}

void ReadName(Node uNode, const char* pcTag, char* acOut)
{
    FocNumbers::Trim(NodeValue(uNode, pcTag), acOut, kNameSize);
}

double Number(Node uNode, const char* pcTag, double dDefault)
{
    double dValue = 0.0;
    return FocNumbers::ParseNumber(NodeValue(uNode, pcTag), &dValue) && JsMath::Finite(dValue) ? dValue : dDefault;
}

void CollectFile(const char* pcKey, size_t, void* pUser)
{
    Files& kFiles = *(Files*)pUser;
    if (kFiles.uCount >= kMaxFiles || strlen(pcKey) >= kKeySize)
    {
        EawLog("galactic ai: %s is refused, the file table holds %u", pcKey, kMaxFiles);
        return;
    }
    strcpy_s(kFiles.aacKeys[kFiles.uCount++], pcKey);
}

const char* FileName(const char* pcKey)
{
    const char* const pcSlash = strrchr(pcKey, '\\');
    return pcSlash ? pcSlash + 1 : pcKey;
}

template <typename Fn>
void ForEachFile(const char* pcFolder, const char* const* ppcFirst, unsigned int uFirst, Fn fnFile)
{
    char acPrefix[64];
    sprintf_s(acPrefix, "DATA\\XML\\AI\\%s\\", pcFolder);
    Files& kFiles = spState->kFiles;
    kFiles.uCount = 0;
    FocVfs::ForEach(acPrefix, ".XML", CollectFile, &kFiles);
    unsigned int auOrder[kMaxFiles];
    unsigned int auRank[kMaxFiles];
    for (unsigned int i = 0; i < kFiles.uCount; ++i)
    {
        char acName[kKeySize];
        strcpy_s(acName, FileName(kFiles.aacKeys[i]));
        acName[strlen(acName) - 4] = 0;
        auOrder[i] = i;
        auRank[i] = 0;
        while (auRank[i] < uFirst && !SameName(ppcFirst[auRank[i]], acName))
        {
            ++auRank[i];
        }
    }
    std::sort(auOrder, auOrder + kFiles.uCount, [&](unsigned int uA, unsigned int uB) {
        return auRank[uA] != auRank[uB] ? auRank[uA] < auRank[uB]
                                        : strcmp(kFiles.aacKeys[uA], kFiles.aacKeys[uB]) < 0;
    });
    for (unsigned int i = 0; i < kFiles.uCount; ++i)
    {
        fnFile(kFiles.aacKeys[auOrder[i]]);
    }
}

Node RootOf(const char* pcKey)
{
    const Node uRoot = FocDatabase::FileRoot(pcKey);
    if (uRoot == FocDatabase::kNone)
    {
        EawLog("galactic ai: %s cannot be read", pcKey);
    }
    return uRoot;
}

void ReadCategories()
{
    ForEachChild(RootOf("DATA\\XML\\ENUM\\AIGOALCATEGORYTYPE.XML"), [](Node uNode) {
        const char* const pcName = FocDatabase::NodeTag(uNode);
        int iValue = -1;
        if (!NameFits("goal category", pcName) || !Room("goal categories", spState->uCategories, kMaxCategories) ||
            FindNamed(spState->akCategories, spState->uCategories, pcName) != kNone)
        {
            return;
        }
        if (!FocNumbers::ParseInt(FocDatabase::NodeText(uNode), &iValue) || iValue < 0 ||
            iValue >= (int)kMaxCategories)
        {
            EawLog("galactic ai: the goal category %s has no value from 0 to 63", pcName);
            return;
        }
        CategoryName& kCategory = spState->akCategories[spState->uCategories++];
        strcpy_s(kCategory.acName, pcName);
        kCategory.uValue = (unsigned int)iValue;
    });
}

unsigned int GoalFlags(const char* pcText)
{
    static const char* const kapcFlags[] = {"Friendly", "Enemy", "Neutral", "Global"};
    unsigned int uFlags = 0;
    ForEachToken(pcText, " |", [&](const char* pcFlag) {
        for (unsigned int i = 0; i < _countof(kapcFlags); ++i)
        {
            uFlags |= SameName(pcFlag, kapcFlags[i]) ? 1u << i : 0;
        }
    });
    return uFlags;
}

unsigned int Reachability(const char* pcText)
{
    static const char* const kapcPolicies[] = {"Friendly_Only",    "Friendly_Ignore_Threat",  "Enemy_Destination",
                                               "Enemy_Undefended", "Single_Hop_Disconnected", "Any"};
    unsigned int uPolicy = 0;
    while (uPolicy < _countof(kapcPolicies) && !SameName(pcText, kapcPolicies[uPolicy]))
    {
        ++uPolicy;
    }
    return uPolicy;
}

void ReadGoal(Node uNode)
{
    const char* const pcName = FocDatabase::NodeTag(uNode);
    if (!NameFits("goal", pcName) || FindGoal(pcName) != kNone || !Room("goals", spState->uGoals, kMaxGoals))
    {
        return;
    }
    Goal& kGoal = spState->akGoals[spState->uGoals++];
    char acText[kNameSize];
    strcpy_s(kGoal.acName, pcName);
    ReadName(uNode, "GameMode", acText);
    kGoal.bGalactic = SameName(acText, "Galactic");
    kGoal.uFlags = GoalFlags(NodeValue(uNode, "AIGoalApplicationFlags"));
    ReadName(uNode, "Category", acText);
    kGoal.uCategory = Category(acText);
    ReadName(uNode, "Reachability", acText);
    kGoal.uReach = Reachability(acText);
    if (kGoal.bGalactic && (kGoal.uCategory == kNone || kGoal.uReach == kReachTactical || !kGoal.uFlags))
    {
        EawLog("galactic ai goal %s: an unknown category, reachability or target kind, it gets no proposals", pcName);
    }
    kGoal.dTimeLimit = Number(uNode, "Time_Limit", -1.0);
    kGoal.dDelayTolerance = Number(uNode, "Build_Time_Delay_Tolerance", 2.0);
    kGoal.dTracking = Number(uNode, "Tracking_Duration", 0.0);
    kGoal.dFailureAdjust = Number(uNode, "Per_Failure_Desire_Adjust", 0.0);
    kGoal.dActivationTracking = Number(uNode, "Activation_Tracking_Duration", 0.0);
    kGoal.dActivationFailureAdjust = Number(uNode, "Per_Activation_Failure_Desire_Adjust", 0.0);
}

void PushGoals(Range& kRange, const char* pcText)
{
    ForEachToken(pcText, kListSeparators, [&](const char* pcName) {
        const unsigned int uGoal = FindGoal(pcName);
        if (uGoal != kNone)
        {
            Push(kRange, uGoal);
        }
    });
}

void LinkGoal(Node uNode, bool* pbLinked)
{
    const unsigned int uGoal = FindGoal(FocDatabase::NodeTag(uNode));
    if (uGoal == kNone || pbLinked[uGoal])
    {
        return;
    }
    pbLinked[uGoal] = true;
    Goal& kGoal = spState->akGoals[uGoal];
    kGoal.kExclusions = Open();
    PushGoals(kGoal.kExclusions, NodeValue(uNode, "Global_Exclusions"));
    kGoal.kLike = Open();
    ForEachChild(uNode, [&](Node uChild) {
        if (SameName(FocDatabase::NodeTag(uChild), "Is_Like"))
        {
            PushGoals(kGoal.kLike, FocDatabase::NodeText(uChild));
        }
    });
}

bool NameBefore(unsigned int uA, unsigned int uB, const void* pUser)
{
    const char* const* const ppcNames = (const char* const*)pUser;
    return strcmp(ppcNames[uA], ppcNames[uB]) < 0;
}

bool KeyBefore(unsigned int uA, unsigned int uB, const void* pUser)
{
    const unsigned int* const puKeys = (const unsigned int*)pUser;
    return puKeys[uA] < puKeys[uB];
}

void OrderName(Order& kOrder, unsigned int uAt, const char* pcName)
{
    char* const acUpper = kOrder.aacNames[uAt];
    GalacticStory::Upper(pcName, acUpper, kNameSize);
    unsigned long long uHash = 0xCBF29CE484222325ull;
    for (const char* p = acUpper; *p; ++p)
    {
        uHash = (uHash ^ (unsigned char)*p) * 0x100000001B3ull;
    }
    kOrder.apcNames[uAt] = acUpper;
    kOrder.auHashes[uAt] = GalacticStory::MixHash((unsigned int)uHash);
}

void TableOrder(Order& kOrder, unsigned int uCount)
{
    GalacticStory::TableWalk(kOrder.auHashes, uCount, NameBefore, kOrder.apcNames, kOrder.auFirst, kOrder.auWork);
}

void ReadSet(const char* pcKey)
{
    char acName[kKeySize];
    strcpy_s(acName, FileName(pcKey));
    acName[strlen(acName) - 4] = 0;
    const Node uRoot = RootOf(pcKey);
    if (uRoot == FocDatabase::kNone || !NameFits("goal set", acName) ||
        FindNamed(spState->akSets, spState->uSets, acName) != kNone || !Room("goal sets", spState->uSets, kMaxSets))
    {
        return;
    }
    Order& kOrder = spState->kOrder;
    unsigned int uCount = 0;
    unsigned int auNodes[kOrderSize];
    ForEachChild(uRoot, [&](Node uNode) {
        const char* const pcName = FocDatabase::NodeTag(uNode);
        if (!NameFits("goal set entry", pcName) || !Room("entries in one goal set", uCount, kOrderSize))
        {
            return;
        }
        OrderName(kOrder, uCount, pcName);
        bool bKnown = false;
        for (unsigned int i = 0; i < uCount && !bKnown; ++i)
        {
            bKnown = strcmp(kOrder.apcNames[i], kOrder.apcNames[uCount]) == 0;
        }
        auNodes[uCount] = uNode;
        uCount += bKnown ? 0 : 1;
    });
    TableOrder(kOrder, uCount);
    Set& kSet = spState->akSets[spState->uSets++];
    strcpy_s(kSet.acName, acName);
    kSet.kEntries.uFirst = spState->uEntries;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Node uNode = auNodes[kOrder.auFirst[i]];
        char acGoal[kNameSize];
        char acFunction[kNameSize] = "";
        ReadName(uNode, "Goal", acGoal);
        ForEachChild(uNode, [&](Node uChild) {
            if (SameName(FocDatabase::NodeTag(uChild), "Function"))
            {
                FocNumbers::Trim(FocDatabase::NodeText(uChild), acFunction, sizeof(acFunction));
            }
        });
        const unsigned int uGoal = FindGoal(acGoal);
        const unsigned int uEquation = GalacticAiEquations::Find(acFunction);
        if (uGoal == kNone || !Room("goal set entries", spState->uEntries, kMaxEntries))
        {
            EawLog("galactic ai set %s: the goal %s is unknown, its entry is skipped", acName, acGoal);
            continue;
        }
        if (uEquation == GalacticAiEquations::kNone && spState->akGoals[uGoal].bGalactic)
        {
            EawLog("galactic ai set %s: the goal %s names the unknown equation %s, its entry is skipped", acName,
                   acGoal, acFunction);
            continue;
        }
        Entry& kEntry = spState->akEntries[spState->uEntries++];
        kEntry.uGoal = uGoal;
        kEntry.uEquation = uEquation;
        ++kSet.kEntries.uCount;
    }
}

void ReadRow(Node uNode)
{
    const char* const pcName = FocDatabase::NodeName(uNode);
    if (!NameFits("difficulty row", pcName) || FindNamed(spState->akRows, spState->uRows, pcName) != kNone ||
        !Room("difficulty rows", spState->uRows, kMaxRows))
    {
        return;
    }
    Row& kRow = spState->akRows[spState->uRows++];
    strcpy_s(kRow.acName, pcName);
    kRow.dContrast = Number(uNode, "Galactic_AI_Contrast_Multiplier", 1.0);
    kRow.dBuildTime = Number(uNode, "Galactic_Build_Time_Multiplier", 1.0);
    kRow.dGoalSleep = Number(uNode, "Galactic_AI_Goal_Cycle_Sleep_Duration", 1.0);
    kRow.dCredits = Number(uNode, "Credit_Multiplier", 1.0);
}

bool ReadTrigger(Node uNode, const char* pcTag, const char* pcTemplate, unsigned int* puOut)
{
    char acName[kNameSize];
    ReadName(uNode, pcTag, acName);
    *puOut = acName[0] ? GalacticAiEquations::Find(acName) : kNone;
    if (acName[0] && *puOut == kNone)
    {
        EawLog("galactic ai template %s: %s names the unknown equation %s, it is rejected", pcTemplate, pcTag, acName);
        return false;
    }
    return true;
}

bool ReadBudget(Node uNode, Template& kTemplate)
{
    bool bValid = true;
    ForEachChild(FocDatabase::NodeChild(uNode, "Budget"), [&](Node uChild) {
        const unsigned int uCategory = Category(FocDatabase::NodeTag(uChild));
        char acName[kNameSize];
        FocNumbers::Trim(FocDatabase::NodeText(uChild), acName, sizeof(acName));
        const unsigned int uEquation = GalacticAiEquations::Find(acName);
        if (uCategory == kNone || uEquation == kNone)
        {
            EawLog("galactic ai template %s: the budget %s names the unknown category or equation %s, it is rejected",
                   kTemplate.acName, FocDatabase::NodeTag(uChild), acName);
            bValid = false;
            return;
        }
        kTemplate.auBudget[uCategory] = uEquation;
    });
    ForEachChild(FocDatabase::NodeChild(uNode, "Tactical_Budget_Allowance"), [&](Node uChild) {
        const unsigned int uCategory = Category(FocDatabase::NodeTag(uChild));
        if (uCategory == kNone)
        {
            EawLog("galactic ai template %s: the allowance %s names an unknown category, it is rejected",
                   kTemplate.acName, FocDatabase::NodeTag(uChild));
            bValid = false;
            return;
        }
        float fValue = 0.0f;
        kTemplate.uAllowances |= 1ull << uCategory;
        kTemplate.adAllowance[uCategory] =
            FocNumbers::ParseFloat(FocDatabase::NodeText(uChild), &fValue) && JsMath::Finite(fValue) ? fValue : 0.0;
    });
    return bValid;
}

unsigned long long ReadCategoryBits(Node uNode, const char* pcTag)
{
    unsigned long long uBits = 0;
    ForEachChild(uNode, [&](Node uChild) {
        char acName[kNameSize];
        FocNumbers::Trim(FocDatabase::NodeText(uChild), acName, sizeof(acName));
        const unsigned int uCategory = Category(acName);
        uBits |= SameName(FocDatabase::NodeTag(uChild), pcTag) && uCategory != kNone ? 1ull << uCategory : 0;
    });
    return uBits;
}

Range ReadNames(Node uNode, const char* pcTag, bool bGoals)
{
    Range kRange = Open();
    ForEachChild(uNode, [&](Node uChild) {
        if (!SameName(FocDatabase::NodeTag(uChild), pcTag))
        {
            return;
        }
        char acName[kNameSize];
        FocNumbers::Trim(FocDatabase::NodeText(uChild), acName, sizeof(acName));
        const unsigned int uValue = bGoals ? FindGoal(acName) : AddText(acName);
        if (uValue != kNone)
        {
            Push(kRange, uValue);
        }
    });
    return kRange;
}

void ReadSwitch(Node uNode, const char* pcTag, Switch& kSwitch)
{
    const Node uSwitch = FocDatabase::NodeChild(uNode, pcTag);
    const Node uGoals = uSwitch != FocDatabase::kNone ? FocDatabase::NodeChild(uSwitch, "Goals") : FocDatabase::kNone;
    const Node uPlans = uSwitch != FocDatabase::kNone ? FocDatabase::NodeChild(uSwitch, "Plans") : FocDatabase::kNone;
    kSwitch.uGoalCategories = ReadCategoryBits(uGoals, "Category");
    kSwitch.uPlanCategories = ReadCategoryBits(uPlans, "Goal_Category");
    kSwitch.kGoals = ReadNames(uGoals, "Goal_Type", true);
    kSwitch.kPlanGoals = ReadNames(uPlans, "Goal_Type", true);
    kSwitch.kPlans = ReadNames(uPlans, "Name", false);
}

void ReadTemplate(Node uNode)
{
    const char* const pcName = FocDatabase::NodeTag(uNode);
    if (!NameFits("template", pcName) || FindNamed(spState->akTemplates, spState->uTemplates, pcName) != kNone ||
        !Room("templates", spState->uTemplates, kMaxTemplates))
    {
        return;
    }
    Template& kTemplate = spState->akTemplates[spState->uTemplates++];
    strcpy_s(kTemplate.acName, pcName);
    memset(kTemplate.auBudget, 0xFF, sizeof(kTemplate.auBudget));
    kTemplate.iPriority = JsMath::ClampedInt(Number(uNode, "Priority", 1.0));
    kTemplate.bRejected = !ReadTrigger(uNode, "Trigger", pcName, &kTemplate.uTrigger) ||
                          !ReadTrigger(uNode, "Un_Trigger", pcName, &kTemplate.uUntrigger) ||
                          !ReadBudget(uNode, kTemplate);
    ReadSwitch(uNode, "Turn_On", kTemplate.kOn);
    ReadSwitch(uNode, "Turn_Off", kTemplate.kOff);
}

void ReadPlayerType(const char* pcKey)
{
    static const char* const kapcLevels[kLevels] = {"Easy", "Normal", "Hard"};
    const Node uRoot = RootOf(pcKey);
    char acName[kNameSize] = "";
    if (uRoot != FocDatabase::kNone)
    {
        ReadName(uRoot, "Name", acName);
    }
    if (uRoot == FocDatabase::kNone || !NameFits("player type", acName) ||
        FindNamed(spState->akTypes, spState->uTypes, acName) != kNone ||
        !Room("player types", spState->uTypes, kMaxPlayerTypes))
    {
        return;
    }
    PlayerType& kType = spState->akTypes[spState->uTypes++];
    strcpy_s(kType.acName, acName);
    ReadName(uRoot, "GalacticFreeStoreScript", kType.acFreeStore);
    kType.iExtension = kDefaultExtension;
    FocNumbers::ParseInt(NodeValue(uRoot, "GoalSetExtensionSize"), &kType.iExtension);
    kType.kSets = Open();
    ForEachToken(NodeValue(uRoot, "GoalProposalFunctionSets"), kListSeparators, [&](const char* pcSet) {
        const unsigned int uSet = FindNamed(spState->akSets, spState->uSets, pcSet);
        if (uSet != kNone)
        {
            Push(kType.kSets, uSet);
            return;
        }
        EawLog("galactic ai player %s: the goal set %s is unknown and skipped", acName, pcSet);
    });
    kType.kTemplates = Open();
    const Node uTemplates = FocDatabase::NodeChild(uRoot, "Templates");
    ForEachToken(uTemplates != FocDatabase::kNone ? NodeValue(uTemplates, "Galactic") : 0, kListSeparators,
                 [&](const char* pcTemplate) {
                     const unsigned int uTemplate = FindNamed(spState->akTemplates, spState->uTemplates, pcTemplate);
                     if (uTemplate == kNone)
                     {
                         EawLog("galactic ai player %s: the template %s is unknown and skipped", acName, pcTemplate);
                     }
                     else if (!spState->akTemplates[uTemplate].bRejected)
                     {
                         Push(kType.kTemplates, uTemplate);
                     }
                 });
    const Node uLevels = FocDatabase::NodeChild(uRoot, "Difficulty_Adjustments");
    for (int i = 0; i < kLevels; ++i)
    {
        char acRow[kNameSize] = "";
        if (uLevels != FocDatabase::kNone)
        {
            ReadName(uLevels, kapcLevels[i], acRow);
        }
        kType.auRows[i] = FindNamed(spState->akRows, spState->uRows, acRow);
    }
}

void BindPlayers(const FocCampaign::Start& kStart)
{
    for (unsigned int i = 0; i < FocCampaign::kMaxPlayers; ++i)
    {
        spState->auPlayers[i] = kNone;
        const bool bSeat = (int)i == siTestSeat;
        const char* const pcAi = bSeat ? sacTestType : kStart.akPlayers[i].acAi;
        if (i >= kStart.uPlayers || !pcAi[0] || SameName(pcAi, "None") || (kStart.akPlayers[i].bHuman && !bSeat))
        {
            continue;
        }
        const unsigned int uType = FindNamed(spState->akTypes, spState->uTypes, pcAi);
        spState->auPlayers[i] = uType;
        spState->uAiPlayers += uType != kNone ? 1 : 0;
        if (uType == kNone)
        {
            EawLog("galactic ai: the player type %s is unknown, its player gets no AI", pcAi);
        }
    }
}

void CountReady(unsigned int* puReady, unsigned int* puGoals)
{
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        if (spState->auPlayers[p] == kNone)
        {
            continue;
        }
        const Range& kSets = spState->akTypes[spState->auPlayers[p]].kSets;
        for (unsigned int s = 0; s < kSets.uCount; ++s)
        {
            const Range& kEntries = spState->akSets[GalacticAiData::RefAt(kSets.uFirst + s)].kEntries;
            for (unsigned int e = 0; e < kEntries.uCount; ++e)
            {
                const Entry& kEntry = spState->akEntries[kEntries.uFirst + e];
                if (spState->akGoals[kEntry.uGoal].bGalactic)
                {
                    ++*puGoals;
                    *puReady += GalacticAiEquations::Ready(kEntry.uEquation) ? 1 : 0;
                }
            }
        }
    }
}

struct Right
{
    int iMin;
    int iMax;
    int iPercent;
    bool bPercent;
};

int Whole(const char* pcText)
{
    double dValue = 0.0;
    return FocNumbers::ParseNumber(pcText, &dValue) ? JsMath::ClampedInt(dValue) : 0;
}

Right ReadRight(const char* pcText)
{
    Right kRight = {0, 0, 0, false};
    char acText[kTokenSize];
    FocNumbers::Trim(pcText, acText, sizeof(acText));
    const size_t uLength = strlen(acText);
    if (uLength && acText[uLength - 1] == '%')
    {
        acText[uLength - 1] = 0;
        kRight.iPercent = Whole(acText);
        kRight.bPercent = true;
        return kRight;
    }
    char* const pcComma = strchr(acText, ',');
    if (pcComma)
    {
        *pcComma = 0;
    }
    kRight.iMin = Whole(acText);
    kRight.iMax = pcComma ? Whole(pcComma + 1) : kRight.iMin;
    kRight.iMax = kRight.iMax ? kRight.iMax : kRight.iMin;
    return kRight;
}

bool ReadKeyword(const char* pcLeft, const Right& kRight, Force& kForce)
{
    const struct
    {
        const char* pcName;
        bool* pbOut;
    } kakFlags[] = {{"EscortForce", &kForce.bEscort},
                    {"TaskForceRequired", &kForce.bRequired},
                    {"DenySpecialWeaponAttach", &kForce.bDenySpecialWeapons},
                    {"DenyHeroAttach", &kForce.bDenyHeroes},
                    {"RequireUniqueStage", &kForce.bUniqueStage},
                    {"RequireMatchingStage", &kForce.bMatchingStage}};
    for (const auto& kFlag : kakFlags)
    {
        if (SameName(pcLeft, kFlag.pcName))
        {
            *kFlag.pbOut = true;
            return true;
        }
    }
    if (SameName(pcLeft, "MinimumTotalSize"))
    {
        kForce.iMinSize = kRight.iMin;
        return true;
    }
    if (SameName(pcLeft, "MinimumTotalForce"))
    {
        kForce.fMinForce = JsMath::Fround((double)kRight.iMin);
        return true;
    }
    return false;
}

Range TypesOf(Mask uMask)
{
    for (unsigned int i = 0; i < spState->uLists; ++i)
    {
        if (spState->akLists[i].uMask == uMask)
        {
            return spState->akLists[i].kTypes;
        }
    }
    Range kTypes = Open();
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uTypes; ++i)
    {
        const FocDatabase::Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        if ((GalacticAutoResolve::TypeMask(uType) & uMask) != 0 &&
            !GalacticAutoResolve::Behaves(uType, "SQUADRON_MEMBER") &&
            !GalacticAutoResolve::Behaves(uType, "DUMMY_STAR_BASE"))
        {
            Push(kTypes, uType);
        }
    }
    if (spState->uLists < kMaxLists)
    {
        spState->akLists[spState->uLists].uMask = uMask;
        spState->akLists[spState->uLists++].kTypes = kTypes;
    }
    return kTypes;
}

bool ReadTeam(const PlanText& kText, const char* pcLeft, const Right& kRight, const Force& kForce, Team& kTeam)
{
    Mask uMask = 0;
    bool bCategories = true;
    ForEachToken(pcLeft, "|", [&](const char* pcToken) {
        char acName[kTokenSize];
        FocNumbers::Trim(pcToken, acName, sizeof(acName));
        const Mask uNamed = acName[0] ? GalacticAutoResolve::CategoryMask(acName) : 0;
        bCategories = bCategories && (uNamed || !acName[0]);
        uMask |= uNamed;
    });
    kTeam.iMin = kRight.iMin;
    kTeam.iMax = kRight.iMax;
    kTeam.iPercent = kRight.iPercent;
    kTeam.bPercent = kRight.bPercent;
    if (bCategories && uMask)
    {
        kTeam.kTypes = TypesOf(uMask);
        return true;
    }
    kTeam.kTypes = Open();
    bool bFits = true;
    ForEachToken(pcLeft, "|", [&](const char* pcToken) {
        char acName[kTokenSize];
        FocNumbers::Trim(pcToken, acName, sizeof(acName));
        const FocDatabase::Object uType =
            acName[0] ? FocDatabase::Find(FocDatabase::GameObjects, acName) : FocDatabase::kNone;
        if (acName[0] && uType == FocDatabase::kNone)
        {
            EawLog("galactic ai plan %s: %s names the unknown type %s, the name is skipped", kText.pcName,
                   kForce.acName, acName);
        }
        else if (acName[0] && !GalacticAutoResolve::Behaves(uType, "SQUADRON_MEMBER"))
        {
            bFits = bFits && kTeam.kTypes.uCount < kMaxTypesPerList;
            if (bFits)
            {
                Push(kTeam.kTypes, uType);
            }
        }
    });
    if (!bFits)
    {
        EawLog("galactic ai plan %s: %s lists more than %u types", kText.pcName, kForce.acName, kMaxTypesPerList);
    }
    return bFits;
}

void Exclude(Force& kForce, const FocDatabase::Object* puExclusions, unsigned int uExclusions)
{
    for (unsigned int t = 0; uExclusions && t < kForce.kTeams.uCount; ++t)
    {
        Range& kTypes = spState->akTeams[kForce.kTeams.uFirst + t].kTypes;
        const Range kAll = kTypes;
        kTypes = Open();
        for (unsigned int i = 0; i < kAll.uCount; ++i)
        {
            const unsigned int uType = spState->auRefs[kAll.uFirst + i];
            if (std::find(puExclusions, puExclusions + uExclusions, uType) == puExclusions + uExclusions)
            {
                Push(kTypes, uType);
            }
        }
    }
}

bool ReadForce(const PlanText& kText, const ForceText& kSource)
{
    if (!NameFits("task force", kSource.pcName) || !Room("task forces", spState->uForces, kMaxAllForces))
    {
        return false;
    }
    Force& kForce = spState->akForces[spState->uForces++];
    memset(&kForce, 0, sizeof(kForce));
    strcpy_s(kForce.acName, kSource.pcName);
    kForce.kTeams.uFirst = spState->uTeams;
    FocDatabase::Object auExclusions[kMaxExclusions];
    unsigned int uExclusions = 0;
    for (unsigned int i = 0; i < kSource.uEntries; ++i)
    {
        char acEntry[1024];
        if (!kSource.ppcEntries[i] || strlen(kSource.ppcEntries[i]) >= sizeof(acEntry))
        {
            EawLog("galactic ai plan %s: %s has an entry that cannot be read", kText.pcName, kForce.acName);
            return false;
        }
        strcpy_s(acEntry, kSource.ppcEntries[i]);
        char* const pcEquals = strchr(acEntry, '=');
        if (pcEquals)
        {
            *pcEquals = 0;
        }
        const Right kRight = ReadRight(pcEquals ? pcEquals + 1 : "");
        char acLeft[sizeof(acEntry)];
        FocNumbers::Trim(acEntry, acLeft, sizeof(acLeft));
        if (acLeft[0] == '-')
        {
            char acType[kTokenSize];
            FocNumbers::Trim(acLeft + 1, acType, sizeof(acType));
            const FocDatabase::Object uType = FocDatabase::Find(FocDatabase::GameObjects, acType);
            if (uType == FocDatabase::kNone || uExclusions == kMaxExclusions)
            {
                EawLog("galactic ai plan %s: %s excludes the unknown type %s, the exclusion is skipped", kText.pcName,
                       kForce.acName, acType);
                continue;
            }
            auExclusions[uExclusions++] = uType;
            continue;
        }
        if (ReadKeyword(acLeft, kRight, kForce))
        {
            continue;
        }
        if (!Room("teams", spState->uTeams, kMaxTeams))
        {
            return false;
        }
        Team& kTeam = spState->akTeams[spState->uTeams];
        if (!ReadTeam(kText, acLeft, kRight, kForce, kTeam))
        {
            return false;
        }
        spState->uTeams += kTeam.kTypes.uCount ? 1 : 0;
        kForce.kTeams.uCount = spState->uTeams - kForce.kTeams.uFirst;
    }
    Exclude(kForce, auExclusions, uExclusions);
    return true;
}

void ReadRequired(const PlanText& kText, Plan& kPlan)
{
    for (unsigned int i = 0; i < kText.uRequired; ++i)
    {
        Mask uMask = 0;
        bool bKnown = kText.ppcRequired[i] != 0;
        ForEachToken(kText.ppcRequired[i], "| ,", [&](const char* pcName) {
            const Mask uNamed = GalacticAutoResolve::CategoryMask(pcName);
            bKnown = bKnown && uNamed;
            uMask |= uNamed;
        });
        if (!bKnown || kPlan.uRequired == kMaxRequired)
        {
            EawLog("galactic ai plan %s: a required category is unknown or one too many, the entry is skipped",
                   kPlan.acName);
            continue;
        }
        kPlan.auRequired[kPlan.uRequired++] = uMask;
    }
}

bool FillPlan(const PlanText& kText, Plan& kPlan)
{
    strcpy_s(kPlan.acName, kText.pcName);
    kPlan.kGoals = Open();
    ForEachToken(kText.pcCategory, "|", [&](const char* pcToken) {
        char acName[kTokenSize];
        FocNumbers::Trim(pcToken, acName, sizeof(acName));
        const unsigned int uGoal = FindGoal(acName);
        if (uGoal != kNone)
        {
            Push(kPlan.kGoals, uGoal);
        }
    });
    if (!kPlan.kGoals.uCount)
    {
        EawLog("galactic ai plan %s: refused, it names no known goal", kPlan.acName);
        return false;
    }
    if (!kText.uForces || kText.uForces > kMaxForces)
    {
        EawLog("galactic ai plan %s: refused, it has %u task forces of 1 to %u", kPlan.acName, kText.uForces,
               kMaxForces);
        return false;
    }
    if (!JsMath::Finite(kText.dFailureAdjust) || !JsMath::Finite(kText.dMinContrast) ||
        !JsMath::Finite(kText.dMaxContrast) || !JsMath::Finite(JsMath::Fround(kText.dAdditionalCost)) ||
        !JsMath::Finite(JsMath::Fround(kText.dMinimumCost)))
    {
        EawLog("galactic ai plan %s: refused, a contrast or cost number is not finite", kPlan.acName);
        return false;
    }
    kPlan.kForces.uFirst = spState->uForces;
    for (unsigned int i = 0; i < kText.uForces; ++i)
    {
        if (!ReadForce(kText, kText.pForces[i]))
        {
            EawLog("galactic ai plan %s: refused, a task force cannot be read", kPlan.acName);
            return false;
        }
        const Force& kForce = spState->akForces[spState->uForces - 1];
        kPlan.bHeroes = kPlan.bHeroes || (kForce.kTeams.uCount && !kForce.bDenyHeroes);
        kPlan.bSpecialWeapons = kPlan.bSpecialWeapons || (kForce.kTeams.uCount && !kForce.bDenySpecialWeapons);
        ++kPlan.kForces.uCount;
    }
    kPlan.bIgnoreTarget = kText.bIgnoreTarget;
    kPlan.bMagic = kText.bMagic;
    kPlan.bFreeStoreUnits = kText.bFreeStoreUnits;
    kPlan.bEngagedUnits = kText.bEngagedUnits;
    kPlan.fFailureAdjust = JsMath::Fround(kText.dFailureAdjust);
    kPlan.fMinContrast = JsMath::Fround(kText.dMinContrast);
    kPlan.fMaxContrast = JsMath::Fround(kText.dMaxContrast);
    kPlan.fAdditionalCost = JsMath::Fround(kText.dAdditionalCost);
    kPlan.fMinimumCost = JsMath::Fround(kText.dMinimumCost);
    ReadRequired(kText, kPlan);
    return true;
}
}

bool GalacticAiData::Begin(const FocCampaign::Start& kStart)
{
    static const char* const kapcEquations[] = {"BASICGALACTICEQUATIONS",
                                                "OFFENSIVEGALATICEQUATIONS",
                                                "DEFENSIVEGALACTICEQUATIONS",
                                                "INFRASTRUCTUREGALACTICEQUATIONS",
                                                "INFORMATIONGALACTICEQUATIONS",
                                                "BUDGETINGEQUATIONS",
                                                "HEROEQUATIONS",
                                                "AI_EQUATIONS_UNDERWORLD_GALACTIC",
                                                "AI_EQUATIONS_UNDERWORLD_BUDGETING",
                                                "AI_EQUATIONS_EXPANSIONGENERIC_GALACTIC"};
    static const char* const kapcGoals[] = {"SYSTEMGOALS",
                                            "OFFENSIVEGALACTICGOALS",
                                            "DEFENSIVEGALACTICGOALS",
                                            "INFRASTRUCTUREGALACTICGOALS",
                                            "INFORMATIONGALACTICGOALS",
                                            "AI_GOALS_UNDERWORLD_GALACTIC",
                                            "AI_GOALS_EXPANSIONGENERIC_GALACTIC"};
    static const char* const kapcSets[] = {"SYSTEMFUNCTIONS",
                                           "BASICOFFENSIVEGALACTICSET",
                                           "BASICDEFENSIVEGALACTICSET",
                                           "BASICINFRASTRUCTUREGALACTICSET",
                                           "BASICINFORMATIONGALACTICSET",
                                           "AI_GOALSET_UNDERWORLD_GALACTIC",
                                           "AI_GOALSET_EXPANSIONGENERIC_GALACTIC"};
    static const char* const kapcTemplates[] = {"BASICGENERICTEMPLATES", "BASICEMPIRETEMPLATES", "BASICREBELTEMPLATES",
                                                "AI_TEMPLATES_UNDERWORLD"};
    static const char* const kapcTypes[] = {"BASICEMPIREPLAYER",      "BASICREBELPLAYER",
                                            "AI_PLAYER_UNDERWORLD",   "BASICEMPIRENOGALACTICAI",
                                            "BASICREBELNOGALACTICAI", "AI_PLAYER_UNDERWORLDSTORYOPPONENT"};
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->dReservation = FocDatabase::GetFloat(FocDatabase::TheConstants(), "AI_BuildTaskReservationSeconds", 15.0f);
    ReadCategories();
    ForEachFile("PERCEPTUALEQUATIONS", kapcEquations, _countof(kapcEquations), GalacticAiEquations::LoadFile);
    if (!GalacticAiEquations::Finish())
    {
        return false;
    }
    ForEachFile("GOALS", kapcGoals, _countof(kapcGoals), [](const char* pcKey) { ForEachChild(RootOf(pcKey), ReadGoal); });
    bool abLinked[kMaxGoals] = {};
    ForEachFile("GOALS", kapcGoals, _countof(kapcGoals), [&](const char* pcKey) {
        ForEachChild(FocDatabase::FileRoot(pcKey), [&](Node uNode) { LinkGoal(uNode, abLinked); });
    });
    ForEachFile("GOALFUNCTIONS", kapcSets, _countof(kapcSets), ReadSet);
    ForEachChild(RootOf("DATA\\XML\\DIFFICULTYADJUSTMENTS.XML"), ReadRow);
    ForEachFile("TEMPLATES", kapcTemplates, _countof(kapcTemplates),
                [](const char* pcKey) { ForEachChild(RootOf(pcKey), ReadTemplate); });
    ForEachFile("PLAYERS", kapcTypes, _countof(kapcTypes), ReadPlayerType);
    BindPlayers(kStart);
    unsigned int uReady = 0;
    unsigned int uProposed = 0;
    CountReady(&uReady, &uProposed);
    EawLog("galactic ai data: equations %u goals %u sets %u templates %u player types %u ai players %u, "
           "goal equations ready %u of %u",
           GalacticAiEquations::Count(), spState->uGoals, spState->uSets, spState->uTemplates, spState->uTypes,
           spState->uAiPlayers, uReady, uProposed);
    return true;
}

void GalacticAiData::SeatForTests(int iPlayer, const char* pcType)
{
    siTestSeat = iPlayer;
    strcpy_s(sacTestType, pcType);
}

void GalacticAiData::End()
{
    if (spState)
    {
        siTestSeat = -1;
    }
    EawFree(spState);
    spState = 0;
}

unsigned int GalacticAiData::AiPlayers()
{
    return spState ? spState->uAiPlayers : 0;
}

unsigned int GalacticAiData::TypeOf(int iPlayer)
{
    return spState && iPlayer >= 0 && iPlayer < (int)FocCampaign::kMaxPlayers ? spState->auPlayers[iPlayer] : kNone;
}

bool GalacticAiData::Plays(int iPlayer)
{
    return TypeOf(iPlayer) != kNone;
}

bool GalacticAiData::HumanSeat(int iPlayer)
{
    return GalacticSim::ValidPlayer(iPlayer) && GalacticSim::Player((unsigned int)iPlayer).bHuman;
}

bool GalacticAiData::Is_AI_Player(int iPlayer)
{
    return Plays(iPlayer) && !HumanSeat(iPlayer);
}

unsigned int GalacticAiData::PlayerTypes()
{
    return spState ? spState->uTypes : 0;
}

const PlayerType& GalacticAiData::PlayerTypeAt(unsigned int uType)
{
    return spState->akTypes[uType];
}

unsigned int GalacticAiData::Goals()
{
    return spState ? spState->uGoals : 0;
}

const Goal& GalacticAiData::GoalAt(unsigned int uGoal)
{
    return spState->akGoals[uGoal];
}

unsigned int GalacticAiData::FindGoal(const char* pcName)
{
    return spState ? FindNamed(spState->akGoals, spState->uGoals, pcName) : kNone;
}

unsigned int GalacticAiData::Sets()
{
    return spState ? spState->uSets : 0;
}

const Set& GalacticAiData::SetAt(unsigned int uSet)
{
    return spState->akSets[uSet];
}

const Entry& GalacticAiData::EntryAt(unsigned int uEntry)
{
    return spState->akEntries[uEntry];
}

unsigned int GalacticAiData::Templates()
{
    return spState ? spState->uTemplates : 0;
}

const Template& GalacticAiData::TemplateAt(unsigned int uTemplate)
{
    return spState->akTemplates[uTemplate];
}

unsigned int GalacticAiData::RefAt(unsigned int uRef)
{
    return spState->auRefs[uRef];
}

const char* GalacticAiData::Text(unsigned int uText)
{
    return spState->acText + uText;
}

const Row& GalacticAiData::Get_Difficulty_Adjustment(int iPlayer)
{
    if (!Plays(iPlayer))
    {
        return kNoRow;
    }
    const int iLevel = HumanSeat(iPlayer) ? kSeatLevel : GalacticSim::Start().iDifficulty;
    const unsigned int uRow = spState->akTypes[TypeOf(iPlayer)].auRows[iLevel];
    return uRow != kNone ? spState->akRows[uRow] : kNoRow;
}

unsigned int GalacticAiData::Category(const char* pcName)
{
    const unsigned int uRow = spState ? FindNamed(spState->akCategories, spState->uCategories, pcName) : kNone;
    return uRow != kNone ? spState->akCategories[uRow].uValue : kNone;
}

double GalacticAiData::ReservationSeconds()
{
    return spState ? spState->dReservation : 0.0;
}

bool GalacticAiData::AddPlan(const PlanText& kText)
{
    if (!spState || !NameFits("plan", kText.pcName))
    {
        return false;
    }
    if (FindNamed(spState->akPlans, spState->uPlans, kText.pcName) != kNone ||
        !Room("plans", spState->uPlans, kMaxPlans))
    {
        EawLog("galactic ai plan %s: refused, the name is taken or the table is full", kText.pcName);
        return false;
    }
    const unsigned int uForces = spState->uForces;
    const unsigned int uTeams = spState->uTeams;
    Plan& kPlan = spState->akPlans[spState->uPlans];
    memset(&kPlan, 0, sizeof(kPlan));
    if (!FillPlan(kText, kPlan))
    {
        spState->uForces = uForces;
        spState->uTeams = uTeams;
        return false;
    }
    ++spState->uPlans;
    return true;
}

bool GalacticAiData::OrderPlans()
{
    if (!spState)
    {
        return false;
    }
    Order& kOrder = spState->kOrder;
    for (unsigned int i = 0; i < spState->uPlans; ++i)
    {
        OrderName(kOrder, i, spState->akPlans[i].acName);
    }
    TableOrder(kOrder, spState->uPlans);
    for (unsigned int i = 0; i < spState->uPlans; ++i)
    {
        kOrder.auKeys[i] = GalacticStory::NameKey(kOrder.apcNames[kOrder.auFirst[i]]);
        kOrder.auHashes[i] = kOrder.auKeys[i] ^ 0xDEADBEEFu;
    }
    GalacticStory::TableWalk(kOrder.auHashes, spState->uPlans, KeyBefore, kOrder.auKeys, kOrder.auSecond, kOrder.auWork);
    for (unsigned int i = 0; i < spState->uPlans; ++i)
    {
        spState->akSorted[i] = spState->akPlans[kOrder.auFirst[kOrder.auSecond[i]]];
    }
    memcpy(spState->akPlans, spState->akSorted, spState->uPlans * sizeof(Plan));
    return true;
}

unsigned int GalacticAiData::Plans()
{
    return spState ? spState->uPlans : 0;
}

const Plan& GalacticAiData::PlanAt(unsigned int uPlan)
{
    return spState->akPlans[uPlan];
}

const Force& GalacticAiData::ForceAt(unsigned int uForce)
{
    return spState->akForces[uForce];
}

const Team& GalacticAiData::TeamAt(unsigned int uTeam)
{
    return spState->akTeams[uTeam];
}
