#pragma once

#include <string.h>

#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"

namespace GalacticTypes
{
const int kNoCorruption = -1;
const int kIntimidation = 0;
const int kPiracy = 1;
const int kKidnapping = 2;
const int kDefaultCorruption = 3;
const int kCorruptMilitia = 4;
const int kBribery = 5;
const int kBlackMarket = 6;
const int kBondedCitizens = 7;
const int kCorruptionTypes = 8;

inline bool SameName(const char* pcA, const char* pcB)
{
    return pcA && pcB && _stricmp(pcA, pcB) == 0;
}

inline const char* Text(FocDatabase::Object uObject, const char* pcTag)
{
    const char* const pcValue = FocDatabase::Get(uObject, pcTag);
    return pcValue ? pcValue : "";
}

inline const char* NodeValue(FocDatabase::Node uNode, const char* pcTag)
{
    const FocDatabase::Node uChild = FocDatabase::NodeChild(uNode, pcTag);
    return uChild != FocDatabase::kNone ? FocDatabase::NodeText(uChild) : 0;
}

inline float NodeFloat(FocDatabase::Node uNode, const char* pcTag, float fDefault)
{
    float fValue = 0.0f;
    if (!FocNumbers::ParseFloat(NodeValue(uNode, pcTag), &fValue) || fValue != fValue || fValue - fValue != 0.0f)
    {
        return fDefault;
    }
    return fValue;
}

template <typename Fn>
void ForEachListItem(FocDatabase::Object uObject, const char* pcTag, Fn fnItem)
{
    const unsigned int uCount = FocDatabase::CountValues(uObject, pcTag);
    char acToken[256];
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const char* p = FocDatabase::Value(uObject, pcTag, i);
        while ((p = FocNumbers::NextToken(p, " ,|", acToken, sizeof(acToken))) != 0)
        {
            if (acToken[0] && !fnItem(acToken))
            {
                return;
            }
        }
    }
}

inline bool Allied(FocDatabase::Object uA, FocDatabase::Object uB)
{
    if (uA == uB)
    {
        return true;
    }
    if (uA == FocDatabase::kNone || uB == FocDatabase::kNone || FocDatabase::GetBool(uA, "Is_Neutral", false) ||
        FocDatabase::GetBool(uB, "Is_Neutral", false))
    {
        return false;
    }
    bool bAlly = false;
    ForEachListItem(uA, "Allies", [&](const char* pcItem) {
        bAlly = SameName(pcItem, FocDatabase::Name(uB));
        return !bAlly;
    });
    bool bEnemy = false;
    ForEachListItem(uA, "Enemies", [&](const char* pcItem) {
        bEnemy = SameName(pcItem, FocDatabase::Name(uB));
        return !bEnemy;
    });
    return bAlly && !bEnemy;
}

inline bool Enemies(FocDatabase::Object uA, FocDatabase::Object uB)
{
    if (uA == uB || uA == FocDatabase::kNone || uB == FocDatabase::kNone ||
        FocDatabase::GetBool(uA, "Is_Neutral", false) || FocDatabase::GetBool(uB, "Is_Neutral", false))
    {
        return false;
    }
    bool bFound = false;
    ForEachListItem(uA, "Enemies", [&](const char* pcItem) {
        bFound = SameName(pcItem, FocDatabase::Name(uB));
        return !bFound;
    });
    return bFound;
}

template <typename Fn>
void ForEachOwnAbility(FocDatabase::Object uType, const char* pcTag, Fn fnAbility)
{
    const unsigned int uSubs = FocDatabase::CountSubs(uType, "Abilities");
    for (unsigned int s = 0; s < uSubs; ++s)
    {
        for (FocDatabase::Node n = FocDatabase::FirstChild(FocDatabase::Sub(uType, "Abilities", s));
             n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
        {
            if (SameName(FocDatabase::NodeTag(n), pcTag))
            {
                fnAbility(n);
            }
        }
    }
}

template <typename Fn>
void ForEachMemberAbility(FocDatabase::Object uType, const char* pcTag, bool bSquadrons, Fn fnAbility)
{
    ForEachOwnAbility(uType, pcTag, fnAbility);
    const auto fnMember = [&](const char* pcName) {
        const FocDatabase::Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        if (uMember != FocDatabase::kNone)
        {
            ForEachOwnAbility(uMember, pcTag, fnAbility);
        }
        return true;
    };
    ForEachListItem(uType, "Company_Units", fnMember);
    if (bSquadrons)
    {
        ForEachListItem(uType, "Squadron_Units", fnMember);
    }
}
}
