#include "EawFL/GalacticStory.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <charconv>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"

#include "pugixml.hpp"

namespace
{
using GalacticStory::DrawBetween;
using GalacticStory::kMaxTries;
using GalacticStory::kNameSize;
using GalacticStory::Tables;

const int kMaxBaseLevel = 5;
const char* const kpcTriggers = "Random_Story_Triggers";
const char* const kpcRewards = "Random_Story_Rewards";

const char* const kapcTriggers[] = {"STORY_ENTER",        "STORY_LAND_ON",         "STORY_CONQUER",
                                    "STORY_CONSTRUCT",    "STORY_CONSTRUCT_LEVEL", "STORY_DESTROY",
                                    "STORY_DESTROY_BASE", "STORY_DEPLOY",          "STORY_MOVE",
                                    "STORY_ACCUMULATE",   "STORY_DEFEAT_HERO",     "STORY_WIN_BATTLES"};
const char* const kapcRewards[] = {"BUILDABLE_UNIT", "UNIQUE_UNIT", "CREDITS"};

struct Word
{
    char acText[kNameSize];
};

struct Step
{
    Word kType;
    Word akParams[3];
    unsigned int uType;
};

bool Good()
{
    char acGood[kNameSize];
    FocNumbers::Trim(GalacticTypes::Text(FocDatabase::TheConstants(), "Good_Side_Name"), acGood, sizeof(acGood));
    return GalacticTypes::SameName(acGood, GalacticSim::PlayerName(GalacticSim::Local()));
}

Word SideTag(const char* pcBefore, const char* pcAfter)
{
    Word kTag;
    snprintf(kTag.acText, sizeof(kTag.acText), "Random_Story_%s%s_%s", pcBefore, Good() ? "Rebel" : "Empire", pcAfter);
    return kTag;
}

unsigned int Words(const char* pcTag)
{
    unsigned int uWords = 0;
    GalacticTypes::ForEachListItem(FocDatabase::TheConstants(), pcTag, [&](const char*) {
        ++uWords;
        return true;
    });
    return uWords;
}

Word WordAt(const char* pcTag, unsigned int uIndex)
{
    Word kWord = {};
    GalacticTypes::ForEachListItem(FocDatabase::TheConstants(), pcTag, [&](const char* pcItem) {
        if (uIndex)
        {
            --uIndex;
            return true;
        }
        strncpy_s(kWord.acText, pcItem, _TRUNCATE);
        return false;
    });
    return kWord;
}

template <unsigned int uNames>
bool Known(const char* const (&apcNames)[uNames], const char* pcName)
{
    for (const char* pcKnown : apcNames)
    {
        if (GalacticTypes::SameName(pcKnown, pcName))
        {
            return true;
        }
    }
    return false;
}

template <typename Fn>
bool CheckWords(const char* pcTag, Fn fnKnown)
{
    unsigned int uWords = 0;
    bool bKnown = true;
    GalacticTypes::ForEachListItem(FocDatabase::TheConstants(), pcTag, [&](const char* pcItem) {
        ++uWords;
        bKnown = strlen(pcItem) < kNameSize && fnKnown(pcItem);
        if (!bKnown)
        {
            EawLog("galactic story: %s names the unknown '%.127s', no random plots", pcTag, pcItem);
        }
        return bKnown;
    });
    if (bKnown && (!uWords || uWords > GalacticStory::kMaxTokens))
    {
        EawLog("galactic story: %s has %u entries, not 1 to %u, no random plots", pcTag, uWords,
               GalacticStory::kMaxTokens);
        return false;
    }
    return bKnown;
}

int DrawIndex(unsigned int uCount)
{
    const int iIndex = DrawBetween(0, (int)uCount - 1);
    return uCount ? iIndex : -1;
}

Word DrawWord(const char* pcTag)
{
    const int iIndex = DrawIndex(Words(pcTag));
    return iIndex < 0 ? Word{} : WordAt(pcTag, (unsigned int)iIndex);
}

int DrawPlanet(bool bMine)
{
    const int iLocal = GalacticSim::Local();
    const auto fnListed = [&](unsigned int uPlanet) {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
        return !kPlanet.bBackground && (kPlanet.iOwner == iLocal) == bMine &&
               (bMine || GalacticFog::Discovered(uPlanet, iLocal));
    };
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        uCount += fnListed(i) ? 1 : 0;
    }
    int iLeft = DrawIndex(uCount);
    for (unsigned int i = 0; iLeft >= 0 && i < GalacticSim::Planets(); ++i)
    {
        if (fnListed(i) && iLeft-- == 0)
        {
            return (int)i;
        }
    }
    return -1;
}

template <typename Fn>
void ForEachHero(bool bMine, Fn fnHero)
{
    const int iLocal = GalacticSim::Local();
    const auto fnObject = [&](unsigned int uObject) {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
        const FocDatabase::Object uType = GalacticSim::HeldType(kObject);
        return !kObject.bAlive || (kObject.iOwner == iLocal) != bMine || !GalacticAutoResolve::NamedHero(uType) ||
               fnHero(uType);
    };
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (kObject.uFleet == GalacticFleets::kNoFleet && kObject.uPlanet == p && !fnObject(i))
            {
                return;
            }
        }
    }
    for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
    {
        for (unsigned int u = GalacticFleets::At(f).bAlive ? GalacticFleets::First(f) : GalacticFleets::kNoFleet;
             u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
        {
            if (!fnObject(u))
            {
                return;
            }
        }
    }
}

Word DrawHero(bool bMine)
{
    unsigned int uCount = 0;
    ForEachHero(bMine, [&](FocDatabase::Object) {
        ++uCount;
        return true;
    });
    int iLeft = DrawIndex(uCount);
    Word kHero = {};
    if (iLeft >= 0)
    {
        ForEachHero(bMine, [&](FocDatabase::Object uType) {
            if (iLeft-- == 0)
            {
                strncpy_s(kHero.acText, FocDatabase::Name(uType), _TRUNCATE);
                return false;
            }
            return true;
        });
    }
    return kHero;
}

void SetWord(Word& kWord, const char* pcText)
{
    strncpy_s(kWord.acText, pcText, _TRUNCATE);
}

void SetNumber(Word& kWord, int iValue)
{
    snprintf(kWord.acText, sizeof(kWord.acText), "%d", iValue);
}

bool DrawLevel(Step& kStep)
{
    for (unsigned int i = 0; i < kMaxTries; ++i)
    {
        const int iPlanet = DrawPlanet(true);
        const bool bGround = DrawBetween(0, 1) == 0;
        if (iPlanet < 0)
        {
            continue;
        }
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet((unsigned int)iPlanet);
        const int iSlots = kPlanet.bDestroyed ? 0 : FocDatabase::GetInt(kPlanet.uType, "Special_Structures_Land", 3);
        const int iNow = bGround ? GalacticProduction::GroundBaseLevel((unsigned int)iPlanet, kPlanet.iOwner)
                                 : kPlanet.iStationLevel;
        const int iMost = bGround ? (iSlots < kMaxBaseLevel ? iSlots : kMaxBaseLevel)
                                  : FocDatabase::GetInt(kPlanet.uType, "Max_Space_Base", kMaxBaseLevel);
        if (iNow < iMost)
        {
            SetWord(kStep.akParams[0], GalacticSim::PlanetName((unsigned int)iPlanet));
            SetNumber(kStep.akParams[1], DrawBetween(iNow + 1, iMost));
            SetWord(kStep.akParams[2], bGround ? "GROUND" : "SPACE");
            return true;
        }
    }
    return false;
}

bool DrawJourney(Step& kStep, bool bMove)
{
    const FocDatabase::Object uOwn = GalacticSim::Player((unsigned int)GalacticSim::Local()).uFaction;
    unsigned int uEnemy = 0;
    while (uEnemy < GalacticSim::Players() && !GalacticTypes::Enemies(uOwn, GalacticSim::Player(uEnemy).uFaction))
    {
        ++uEnemy;
    }
    kStep.akParams[0] = DrawHero(true);
    int iPlanet = -1;
    unsigned int uTries = 0;
    do
    {
        ++uTries;
        iPlanet = DrawPlanet(false);
    } while (uTries < kMaxTries &&
             !(bMove || (iPlanet >= 0 && GalacticSim::Planet((unsigned int)iPlanet).iOwner == (int)uEnemy)));
    if (uTries == kMaxTries || iPlanet < 0)
    {
        return false;
    }
    SetWord(kStep.akParams[1], GalacticSim::PlanetName((unsigned int)iPlanet));
    return true;
}

bool DrawStep(Step& kStep)
{
    memset(&kStep, 0, sizeof(kStep));
    kStep.uType = (unsigned int)DrawIndex(Words(kpcTriggers));
    GalacticStory::Upper(WordAt(kpcTriggers, kStep.uType).acText, kStep.kType.acText, sizeof(kStep.kType.acText));
    const char* const pcType = kStep.kType.acText;
    Word* const pkParams = kStep.akParams;
    if (strcmp(pcType, "STORY_CONSTRUCT") == 0)
    {
        pkParams[0] = DrawWord(SideTag("", "Construction").acText);
    }
    else if (strcmp(pcType, "STORY_CONSTRUCT_LEVEL") == 0)
    {
        return DrawLevel(kStep);
    }
    else if (strcmp(pcType, "STORY_DESTROY") == 0)
    {
        pkParams[0] = DrawWord(SideTag("", "Destroy").acText);
        SetNumber(pkParams[1], DrawBetween(1, 3));
    }
    else if (strcmp(pcType, "STORY_DESTROY_BASE") == 0)
    {
        SetWord(pkParams[1], DrawBetween(0, 1) == 0 ? "GROUND" : "SPACE");
    }
    else if (strcmp(pcType, "STORY_DEPLOY") == 0 || strcmp(pcType, "STORY_MOVE") == 0)
    {
        return DrawJourney(kStep, strcmp(pcType, "STORY_MOVE") == 0);
    }
    else if (strcmp(pcType, "STORY_ACCUMULATE") == 0)
    {
        const int iThousands = DrawBetween(10, 30);
        const float fCredits = GalacticSim::Player((unsigned int)GalacticSim::Local()).fCredits;
        SetNumber(pkParams[0], std::min(GalacticStory::WholeCredits(fCredits), 2147000000) + iThousands * 1000);
    }
    else if (strcmp(pcType, "STORY_DEFEAT_HERO") == 0)
    {
        pkParams[0] = DrawHero(false);
    }
    else if (strcmp(pcType, "STORY_WIN_BATTLES") == 0)
    {
        SetNumber(pkParams[0], DrawBetween(1, 3));
        SetWord(pkParams[1], DrawBetween(0, 1) == 0 ? "GROUND" : "SPACE");
    }
    else
    {
        const int iPlanet = DrawPlanet(false);
        SetWord(pkParams[0], iPlanet < 0 ? "" : GalacticSim::PlanetName((unsigned int)iPlanet));
    }
    return true;
}

bool DrawReward(Tables& kTables, unsigned int uSteps, Word& kReward, Word& kFirst, Word& kSecond)
{
    const Word kTag = SideTag("Reward_", "Buildable");
    const unsigned int uTypes = Words(kTag.acText);
    bool bLeft = false;
    for (unsigned int i = 0; i < uTypes; ++i)
    {
        bLeft = bLeft || !kTables.abRandomUsed[i];
    }
    unsigned int uTries = 0;
    do
    {
        if (++uTries > kMaxTries)
        {
            return false;
        }
        GalacticStory::Upper(DrawWord(kpcRewards).acText, kReward.acText, sizeof(kReward.acText));
    } while (!bLeft && strcmp(kReward.acText, "BUILDABLE_UNIT") == 0);
    if (strcmp(kReward.acText, "CREDITS") == 0)
    {
        SetNumber(kFirst, (int)uSteps * 10000);
        return true;
    }
    if (strcmp(kReward.acText, "UNIQUE_UNIT") == 0)
    {
        kFirst = DrawWord(SideTag("Reward_", "Unit").acText);
        const int iPlanet = DrawPlanet(true);
        SetWord(kSecond, iPlanet < 0 ? "" : GalacticSim::PlanetName((unsigned int)iPlanet));
        return true;
    }
    int iType = 0;
    do
    {
        if (++uTries > kMaxTries)
        {
            return false;
        }
        iType = DrawIndex(uTypes);
    } while (kTables.abRandomUsed[iType]);
    kTables.abRandomUsed[iType] = true;
    kFirst = WordAt(kTag.acText, (unsigned int)iType);
    return true;
}

void Put(pugi::xml_node& kEvent, const char* pcTag, const char* pcValue)
{
    if (pcValue[0])
    {
        kEvent.append_child(pcTag).text().set(pcValue);
    }
}

pugi::xml_node PutEvent(pugi::xml_node& kRoot, unsigned int uStep, const char* pcSuffix, const char* pcType, int iAfter)
{
    char acName[kNameSize];
    snprintf(acName, sizeof(acName), "RANDOM_TRIGGER_%u%s", uStep, pcSuffix);
    pugi::xml_node kEvent = kRoot.append_child("Event");
    kEvent.append_attribute("Name").set_value(acName);
    Put(kEvent, "Event_Type", pcType);
    if (iAfter >= 0)
    {
        snprintf(acName, sizeof(acName), "RANDOM_TRIGGER_%d", iAfter);
        Put(kEvent, "Prereq", acName);
    }
    return kEvent;
}

Word TagOf(const char* pcPlot, unsigned int uStep)
{
    Word kTag;
    snprintf(kTag.acText, sizeof(kTag.acText), "%sRANDOM_TRIGGER_%u", pcPlot, uStep);
    return kTag;
}

void PutDialog(pugi::xml_node& kEvent, const char* pcPlot, unsigned int uStep)
{
    Put(kEvent, "Story_Dialog", pcPlot);
    Put(kEvent, "Story_Tag", TagOf(pcPlot, uStep).acText);
    Put(kEvent, "Story_Dialog_Popup", "No");
    kEvent.append_child("Story_Chapter").text().set(uStep);
}
}

int GalacticStory::DrawBetween(int iLow, int iHigh)
{
    if (iLow >= iHigh)
    {
        GalacticRandom::Next();
        return iLow;
    }
    return GalacticRandom::Integer(iLow, iHigh);
}

bool GalacticStory::LoadGoal(const Goal& kGoal, Chapter* pOut)
{
    if (!kGoal.bGenerated)
    {
        return LoadDialog(kGoal.acDialog, kGoal.iChapter, pOut);
    }
    const bool bGood = Good();
    const char* const pcText = bGood ? "TEXT_STORY_TRANSMISSION_17" : "TEXT_STORY_TRANSMISSION_18";
    char acScript[4 * kNameSize];
    const int iSize = snprintf(acScript, sizeof(acScript), "[CHAPTER %d]\nTITLE %s\nIMAGE %s\n%s%s\nTEXT %s\n",
                               kGoal.iChapter, pcText, bGood ? "Mon_Mothma.tga" : "Tarkin.tga",
                               kGoal.acVoice[0] ? "DIALOG " : "", kGoal.acVoice, pcText);
    return ParseDialog(kGoal.acDialog, acScript, (size_t)iSize, kGoal.iChapter, pOut);
}

void GalacticStory::CheckRandom(Tables& kTables)
{
    if (!GalacticSim::ValidPlayer(GalacticSim::Local()))
    {
        return;
    }
    const auto fnType = [](const char* pcName) {
        return FocDatabase::Find(FocDatabase::GameObjects, pcName) != FocDatabase::kNone;
    };
    char acMost[kNameSize];
    FocNumbers::Trim(GalacticTypes::Text(FocDatabase::TheConstants(), "Random_Story_Max_Triggers"), acMost,
                     sizeof(acMost));
    const char* const pcEnd = acMost + strlen(acMost);
    unsigned int uMost = acMost[0] ? 0 : 3;
    if (std::from_chars(acMost, pcEnd, uMost).ptr != pcEnd || uMost < 1 || uMost > kMaxRandomSteps)
    {
        EawLog("galactic story: Random_Story_Max_Triggers '%s' is not 1 to %u, no random plots", acMost,
               kMaxRandomSteps);
        return;
    }
    kTables.uRandomSteps = uMost;
    kTables.bRandom = CheckWords(kpcTriggers, [](const char* pcName) { return Known(kapcTriggers, pcName); }) &&
                      CheckWords(kpcRewards, [](const char* pcName) { return Known(kapcRewards, pcName); }) &&
                      CheckWords(SideTag("", "Construction").acText, fnType) &&
                      CheckWords(SideTag("", "Destroy").acText, fnType) &&
                      CheckWords(SideTag("Reward_", "Buildable").acText, fnType) &&
                      CheckWords(SideTag("Reward_", "Unit").acText, fnType);
}

int GalacticStory::MakeRandomPlot(Tables& kTables)
{
    if (!kTables.bRandom)
    {
        EawLog("galactic story: no random plot, its constants were refused");
        return -1;
    }
    char acPlot[kNameSize];
    snprintf(acPlot, sizeof(acPlot), "Random_Plot_%u", kTables.uRandomPlots++);
    pugi::xml_document kDoc;
    pugi::xml_node kRoot = kDoc.append_child("Story");
    const unsigned int uSteps = (unsigned int)DrawBetween(1, (int)kTables.uRandomSteps);
    const unsigned int uTriggers = Words(kpcTriggers);
    const bool bGood = Good();
    for (unsigned int i = 0; i < uSteps; ++i)
    {
        Step kStep;
        unsigned int uTries = 1;
        while (!DrawStep(kStep))
        {
            if (++uTries > kMaxTries)
            {
                EawLog("galactic story random plot %s: no step %u in %u tries, dropped", acPlot, i, kMaxTries);
                return -1;
            }
        }
        char acVoice[kNameSize];
        snprintf(acVoice, sizeof(acVoice), "%s%02u_%s%02u0%d", bGood ? "RC0" : "EC0",
                 kStep.uType + 1 + (i ? uTriggers : 0), bGood ? "MON" : "TAR", kStep.uType + 1, DrawBetween(1, 3));
        pugi::xml_node kEvent = PutEvent(kRoot, i, "", kStep.kType.acText, (int)i - 1);
        Put(kEvent, "Event_Param1", kStep.akParams[0].acText);
        Put(kEvent, "Event_Param2", kStep.akParams[1].acText);
        Put(kEvent, "Event_Param3", kStep.akParams[2].acText);
        Put(kEvent, "Voice", acVoice);
        PutDialog(kEvent, acPlot, i);
        pugi::xml_node kAfter = PutEvent(kRoot, i, "a", "STORY_TRIGGER", (int)i);
        Put(kAfter, "Reward_Type", "REMOVE_STORY_GOAL");
        Put(kAfter, "Reward_Param1", TagOf(acPlot, i).acText);
    }
    Word kReward = {};
    Word kFirst = {};
    Word kSecond = {};
    if (!DrawReward(kTables, uSteps, kReward, kFirst, kSecond))
    {
        EawLog("galactic story random plot %s: no reward in %u tries, dropped", acPlot, kMaxTries);
        return -1;
    }
    pugi::xml_node kLast = PutEvent(kRoot, uSteps, "", "STORY_TRIGGER", (int)uSteps - 1);
    Put(kLast, "Reward_Type", kReward.acText);
    Put(kLast, "Reward_Param1", kFirst.acText);
    Put(kLast, "Reward_Param2", kSecond.acText);
    PutDialog(kLast, acPlot, uSteps);
    EawLog("galactic story random plot %s steps %u reward %s %s %s", acPlot, uSteps, kReward.acText, kFirst.acText,
           kSecond.acText);
    return AddPlot(kTables, acPlot, GalacticSim::Local(), kRoot, 2 * uSteps + 1);
}
