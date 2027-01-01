#include "EawFL/GalacticAutoResolve.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/JsMath.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"

namespace
{
using GalacticAutoResolve::Mask;
using GalacticAutoResolve::kMaxCategories;
using GalacticAutoResolve::kMaxContrast;
using GalacticAutoResolve::kMaxContrastNames;

const unsigned int kNameBytes = 64;
const unsigned int kMaxDepth = 16;
const char kCategoryFile[] = "DATA\\XML\\ENUM\\GAMEOBJECTCATEGORYTYPE.XML";
const char kTerrainFile[] = "DATA\\XML\\AITERRAINEFFECTIVENESS.XML";

struct Category
{
    char acName[kNameBytes];
    Mask uMask;
};

struct Weight
{
    char acName[kNameBytes];
    bool bType;
    FocDatabase::Object uType;
    Mask uMask;
    double dWeight;
};

struct Row
{
    char acEnemy[kNameBytes];
    Mask uMask;
    bool bGround;
    Weight akNames[kMaxContrastNames];
    unsigned int uNames;
};

struct State
{
    Category akCategories[kMaxCategories];
    unsigned int uCategories;
    unsigned int uCategoriesRefused;
    Row akRows[kMaxContrast];
    unsigned int uRows;
    unsigned int auOrder[kMaxContrast];
    unsigned int uOrder;
    unsigned int uRefused;
    unsigned int uNamesPeak;
    unsigned int uCombatantPeak;
    unsigned int uCombatantRefused;
    unsigned int uSpawnPeak;
    unsigned int uSpawnRefused;
    unsigned int uDrawPeak;
    unsigned int uDrawRefused;
    bool bFull;
    bool bFrozen;
    FocDatabase::Node uTerrain;
    unsigned int auOrbit[GalacticFleets::kMaxFleets];
};

State* spState = 0;

bool Fits(const char* pcText)
{
    return pcText && strlen(pcText) < kNameBytes;
}

Mask Lookup(const char* pcName)
{
    for (unsigned int i = 0; spState && i < spState->uCategories; ++i)
    {
        if (_stricmp(spState->akCategories[i].acName, pcName) == 0)
        {
            return spState->akCategories[i].uMask;
        }
    }
    return 0;
}

bool ParseMask(const char* pcText, Mask* puMask)
{
    char acText[kNameBytes];
    FocNumbers::Trim(pcText, acText, sizeof(acText));
    if (!acText[0])
    {
        return false;
    }
    char* pcEnd = 0;
    const bool bHex = acText[0] == '0' && (acText[1] == 'x' || acText[1] == 'X');
    *puMask = _strtoui64(bHex ? acText + 2 : acText, &pcEnd, bHex ? 16 : 10);
    return pcEnd && *pcEnd == 0 && pcEnd != (bHex ? acText + 2 : acText);
}

void LoadCategories()
{
    const FocDatabase::Node uRoot = FocDatabase::FileRoot(kCategoryFile);
    if (uRoot == FocDatabase::kNone)
    {
        EawLog("galactic contrast: %s is missing, no category masks", kCategoryFile);
        return;
    }
    for (FocDatabase::Node n = FocDatabase::FirstChild(uRoot); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        const char* const pcTag = FocDatabase::NodeTag(n);
        Mask uMask = 0;
        if (!Fits(pcTag) || !ParseMask(FocDatabase::NodeText(n), &uMask))
        {
            EawLog("galactic contrast: category %s has no valid value", pcTag);
            ++spState->uCategoriesRefused;
            continue;
        }
        unsigned int i = 0;
        while (i < spState->uCategories && _stricmp(spState->akCategories[i].acName, pcTag) != 0)
        {
            ++i;
        }
        if (i == kMaxCategories)
        {
            ++spState->uCategoriesRefused;
            continue;
        }
        if (i == spState->uCategories)
        {
            strcpy(spState->akCategories[i].acName, pcTag);
            ++spState->uCategories;
        }
        spState->akCategories[i].uMask = uMask;
    }
    if (spState->uCategoriesRefused)
    {
        EawLog("galactic contrast: %u categories refused, the table holds %u", spState->uCategoriesRefused,
               kMaxCategories);
    }
}

bool Known(const char* pcName, Mask* puMask)
{
    for (unsigned int i = 0; spState && i < spState->uCategories; ++i)
    {
        if (_stricmp(spState->akCategories[i].acName, pcName) == 0)
        {
            *puMask = spState->akCategories[i].uMask;
            return true;
        }
    }
    return false;
}

struct Fold
{
    float fPower;
    Mask uMask;
    bool bKnown;
    bool bValid;
};

Fold OwnFold(FocDatabase::Object uType)
{
    Fold kFold = {0.0f, 0, true, true};
    const float fOwn = FocDatabase::GetFloat(uType, "AI_Combat_Power", 0.0f);
    kFold.fPower = fOwn > 0.0f ? fOwn : 0.0f;
    GalacticTypes::ForEachListItem(uType, "CategoryMask", [&](const char* pcName) {
        Mask uName = 0;
        kFold.bKnown = Known(pcName, &uName);
        kFold.uMask |= uName;
        return kFold.bKnown;
    });
    return kFold;
}

bool Listed(FocDatabase::Object uType, const char* pcTag)
{
    bool bAny = false;
    GalacticTypes::ForEachListItem(uType, pcTag, [&](const char*) {
        bAny = true;
        return false;
    });
    return bAny;
}

Fold FoldType(FocDatabase::Object uType, FocDatabase::Object* auSeen, unsigned int uDepth)
{
    Fold kFold = {0.0f, 0, true, false};
    for (unsigned int i = 0; i < uDepth; ++i)
    {
        if (auSeen[i] == uType)
        {
            return kFold;
        }
    }
    if (uDepth == kMaxDepth)
    {
        return kFold;
    }
    auSeen[uDepth] = uType;
    kFold = OwnFold(uType);
    static const char* const kapcLists[] = {"Company_Units", "Squadron_Units"};
    for (unsigned int l = 0; l < sizeof(kapcLists) / sizeof(kapcLists[0]); ++l)
    {
        if (!Listed(uType, kapcLists[l]))
        {
            continue;
        }
        float fSum = 0.0f;
        Mask uMask = 0;
        bool bKnown = true;
        GalacticTypes::ForEachListItem(uType, kapcLists[l], [&](const char* pcName) {
            char acName[256];
            FocNumbers::Trim(pcName, acName, sizeof(acName));
            const FocDatabase::Object uMember =
                acName[0] ? FocDatabase::Find(FocDatabase::GameObjects, acName) : FocDatabase::kNone;
            const Fold kMember =
                uMember != FocDatabase::kNone ? FoldType(uMember, auSeen, uDepth + 1) : Fold{0.0f, 0, true, false};
            if (!kMember.bValid)
            {
                kFold.bValid = false;
                return true;
            }
            fSum = JsMath::Fround((double)fSum + kMember.fPower);
            uMask |= kMember.uMask;
            bKnown = bKnown && kMember.bKnown;
            return true;
        });
        kFold.fPower = kFold.bValid ? fSum : 0.0f;
        kFold.uMask = uMask;
        kFold.bKnown = bKnown;
    }
    return kFold;
}

Fold TypeFold(FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone)
    {
        return Fold{0.0f, 0, true, false};
    }
    FocDatabase::Object auSeen[kMaxDepth];
    return FoldType(uType, auSeen, 0);
}

Mask Value(unsigned int uRow)
{
    return spState->akRows[uRow].uMask;
}

bool GroundCategory(Mask uMask)
{
    static const char* const kapcGround[] = {"INFANTRY", "VEHICLE", "AIR", "STRUCTURE", "LANDHERO"};
    for (unsigned int i = 0; i < spState->uCategories; ++i)
    {
        if (spState->akCategories[i].uMask != uMask)
        {
            continue;
        }
        for (unsigned int g = 0; g < sizeof(kapcGround) / sizeof(kapcGround[0]); ++g)
        {
            if (_stricmp(spState->akCategories[i].acName, kapcGround[g]) == 0)
            {
                return true;
            }
        }
        return false;
    }
    return false;
}

Row* FindRow(const char* pcEnemy)
{
    for (unsigned int i = 0; i < spState->uRows; ++i)
    {
        if (_stricmp(spState->akRows[i].acEnemy, pcEnemy) == 0)
        {
            return &spState->akRows[i];
        }
    }
    return 0;
}

void Refuse(unsigned int uLimit)
{
    ++spState->uRefused;
    if (!spState->bFull)
    {
        spState->bFull = true;
        EawLog("galactic contrast: the table is full (%u)", uLimit);
    }
}

const Row* OrderedRow(unsigned int uRow)
{
    return spState && spState->bFrozen && uRow < spState->uOrder ? &spState->akRows[spState->auOrder[uRow]] : 0;
}
}

void GalacticAutoResolve::BeginContrast()
{
    EndContrast();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic contrast: out of memory for the contrast table (%u bytes)", (unsigned int)sizeof(State));
        return;
    }
    memset(spState, 0, sizeof(State));
    LoadCategories();
    spState->uTerrain = FocDatabase::FileRoot(kTerrainFile);
    if (spState->uTerrain == FocDatabase::kNone)
    {
        EawLog("galactic contrast: %s is missing, terrain effectiveness is 1", kTerrainFile);
    }
}

void GalacticAutoResolve::EndContrast()
{
    EawFree(spState);
    spState = 0;
}

bool GalacticAutoResolve::AddContrast(const char* pcEnemy, bool bType, const char* pcName, double dWeight)
{
    if (!spState || spState->bFrozen || !pcEnemy)
    {
        return false;
    }
    if (!Fits(pcEnemy) || (pcName && !Fits(pcName)))
    {
        EawLog("galactic contrast: name over %u bytes refused (%s)", kNameBytes - 1, pcName ? "friendly" : "enemy");
        ++spState->uRefused;
        return false;
    }
    Row* pRow = FindRow(pcEnemy);
    if (!pcName)
    {
        if (pRow)
        {
            return true;
        }
        if (spState->uRows == kMaxContrast)
        {
            Refuse(kMaxContrast);
            return false;
        }
        pRow = &spState->akRows[spState->uRows++];
        strcpy(pRow->acEnemy, pcEnemy);
        return true;
    }
    if (!pRow)
    {
        return false;
    }
    if (!(dWeight - dWeight == 0.0))
    {
        EawLog("galactic contrast: %s %s weight is not finite, read as 0", pcEnemy, pcName);
        dWeight = 0.0;
    }
    const FocDatabase::Object uType = bType ? FocDatabase::Find(FocDatabase::GameObjects, pcName) : FocDatabase::kNone;
    if (pRow->uNames == kMaxContrastNames)
    {
        Refuse(kMaxContrastNames);
        return false;
    }
    Weight& rName = pRow->akNames[pRow->uNames++];
    strcpy(rName.acName, pcName);
    rName.bType = bType;
    rName.uType = uType;
    rName.uMask = bType ? 0 : CategoryMask(pcName);
    rName.dWeight = dWeight;
    if (pRow->uNames > spState->uNamesPeak)
    {
        spState->uNamesPeak = pRow->uNames;
    }
    return true;
}

bool GalacticAutoResolve::FreezeContrast()
{
    if (!spState || spState->bFrozen)
    {
        return false;
    }
    for (unsigned int r = 0; r < spState->uRows; ++r)
    {
        Row& rRow = spState->akRows[r];
        rRow.uMask = 0;
        if (!Known(rRow.acEnemy, &rRow.uMask))
        {
            EawLog("galactic contrast: enemy %s is not a category, its row is skipped", rRow.acEnemy);
            continue;
        }
        rRow.bGround = GroundCategory(rRow.uMask);
        unsigned int uSame = spState->uOrder;
        for (unsigned int i = 0; i < spState->uOrder && uSame == spState->uOrder; ++i)
        {
            uSame = Value(spState->auOrder[i]) == rRow.uMask ? i : uSame;
        }
        if (uSame == spState->uOrder)
        {
            spState->auOrder[spState->uOrder++] = r;
            continue;
        }
        Row& rFirst = spState->akRows[spState->auOrder[uSame]];
        for (unsigned int n = 0; n < rRow.uNames; ++n)
        {
            if (rFirst.uNames == kMaxContrastNames)
            {
                Refuse(kMaxContrastNames);
                break;
            }
            rFirst.akNames[rFirst.uNames++] = rRow.akNames[n];
        }
        if (rFirst.uNames > spState->uNamesPeak)
        {
            spState->uNamesPeak = rFirst.uNames;
        }
    }
    spState->bFrozen = true;
    return true;
}

unsigned int GalacticAutoResolve::Contrasts()
{
    return spState && spState->bFrozen ? spState->uOrder : 0;
}

const char* GalacticAutoResolve::ContrastName(unsigned int uRow)
{
    const Row* const pRow = OrderedRow(uRow);
    return pRow ? pRow->acEnemy : "";
}

Mask GalacticAutoResolve::ContrastMask(unsigned int uRow)
{
    const Row* const pRow = OrderedRow(uRow);
    return pRow ? pRow->uMask : 0;
}

Mask GalacticAutoResolve::TypeMask(FocDatabase::Object uType)
{
    const Fold kFold = TypeFold(uType);
    return kFold.bKnown ? kFold.uMask : 0;
}

namespace
{
using GalacticAutoResolve::TypeMask;

bool Matches(FocDatabase::Object uType, Mask uMask)
{
    return (TypeMask(uType) & uMask) != 0;
}
}

double GalacticAutoResolve::ContrastWeight(FocDatabase::Object uType, unsigned int uRow)
{
    const Row* const pRow = OrderedRow(uRow);
    if (!pRow)
    {
        return 0.0;
    }
    for (unsigned int i = 0; i < pRow->uNames; ++i)
    {
        if (pRow->akNames[i].bType && pRow->akNames[i].uType == uType)
        {
            return pRow->akNames[i].dWeight;
        }
    }
    const Mask uTypeMask = TypeMask(uType);
    double dSum = 0.0;
    unsigned int uCount = 0;
    bool bMatched = false;
    for (unsigned int i = 0; i < pRow->uNames; ++i)
    {
        const Weight& rName = pRow->akNames[i];
        if (!rName.bType && (uTypeMask & rName.uMask) != 0)
        {
            bMatched = true;
            if (rName.dWeight != 1.0)
            {
                dSum += rName.dWeight;
                ++uCount;
            }
        }
    }
    return uCount ? dSum / uCount : (bMatched ? 1.0 : 0.0);
}

namespace
{
bool ContrastGround(unsigned int uRow)
{
    const Row* const pRow = OrderedRow(uRow);
    return pRow && pRow->bGround;
}
}

Mask GalacticAutoResolve::CategoryMask(const char* pcList)
{
    Mask uMask = 0;
    char acToken[256];
    const char* p = pcList;
    while (p && (p = FocNumbers::NextToken(p, " ,|", acToken, sizeof(acToken))) != 0)
    {
        uMask |= Lookup(acToken);
    }
    return uMask;
}

Mask GalacticAutoResolve::CategoriesNamed(const char* pcPart)
{
    Mask uMask = 0;
    for (unsigned int i = 0; spState && pcPart && i < spState->uCategories; ++i)
    {
        char acUpper[kNameBytes];
        unsigned int c = 0;
        for (; spState->akCategories[i].acName[c] && c + 1 < kNameBytes; ++c)
        {
            acUpper[c] = (char)toupper((unsigned char)spState->akCategories[i].acName[c]);
        }
        acUpper[c] = 0;
        uMask |= strstr(acUpper, pcPart) ? spState->akCategories[i].uMask : 0;
    }
    return uMask;
}

double GalacticAutoResolve::TerrainFactor(FocDatabase::Object uType, unsigned int uPlanet)
{
    if (!spState || spState->uTerrain == FocDatabase::kNone || uPlanet >= GalacticSim::Planets() ||
        uType == FocDatabase::kNone)
    {
        return 1.0;
    }
    char acTerrain[kNameBytes];
    FocNumbers::Trim(GalacticTypes::Text(GalacticSim::Planet(uPlanet).uType, "Terrain"), acTerrain, sizeof(acTerrain));
    FocDatabase::Node uGroup = FocDatabase::kNone;
    for (FocDatabase::Node n = FocDatabase::FirstChild(spState->uTerrain); n != FocDatabase::kNone;
         n = FocDatabase::NextSibling(n))
    {
        if (_stricmp(FocDatabase::NodeTag(n), acTerrain) == 0)
        {
            uGroup = n;
        }
    }
    if (uGroup == FocDatabase::kNone)
    {
        return 1.0;
    }
    FocDatabase::Object uMember = FocDatabase::kNone;
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
        uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        return false;
    });
    char acMovement[kNameBytes];
    FocNumbers::Trim(GalacticTypes::Text(uMember != FocDatabase::kNone ? uMember : uType, "MovementClass"), acMovement,
                     sizeof(acMovement));
    double dFactor = 1.0;
    for (FocDatabase::Node n = FocDatabase::FirstChild(uGroup); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        double dValue = 0.0;
        if (_stricmp(FocDatabase::NodeTag(n), acMovement) == 0 && FocNumbers::ParseNumber(FocDatabase::NodeText(n), &dValue) &&
            dValue == dValue && dValue - dValue == 0.0)
        {
            dFactor = dValue;
        }
    }
    return dFactor;
}

void GalacticAutoResolve::LogContrast()
{
    if (!spState)
    {
        return;
    }
    for (unsigned int r = 0; r < Contrasts(); ++r)
    {
        const Row& rRow = *OrderedRow(r);
        EawLog("galactic contrast %u %s mask 0x%08llx%s", r, rRow.acEnemy, rRow.uMask, rRow.bGround ? " ground" : "");
        for (unsigned int i = 0; i < rRow.uNames; ++i)
        {
            EawLog("galactic contrast %u %s %s %.9g%s", r, rRow.acEnemy, rRow.akNames[i].acName,
                   rRow.akNames[i].dWeight, rRow.akNames[i].bType ? " type" : "");
        }
    }
    EawLog("galactic contrast: rows %u/%u from %u read, names peak %u/%u, categories %u/%u, refused %u",
           Contrasts(), kMaxContrast, spState->uRows, spState->uNamesPeak, kMaxContrastNames, spState->uCategories,
           kMaxCategories, spState->uRefused);
}

namespace
{
using GalacticAutoResolve::Battle;
using GalacticAutoResolve::ContrastWeight;
using GalacticAutoResolve::TerrainFactor;
using GalacticAutoResolve::Combatant;
using GalacticAutoResolve::Spawn;
using GalacticAutoResolve::kFirstCategory;
using GalacticAutoResolve::kGroundTotal;
using GalacticAutoResolve::kMaxCombatants;
using GalacticAutoResolve::kMaxSpawns;
using GalacticAutoResolve::kSides;
using GalacticAutoResolve::kSpaceTotal;

const unsigned int kMaxSeen = 64;
const unsigned int kMaxTech = 5;

FocDatabase::Object TypeNamed(const char* pcName)
{
    char acName[256];
    FocNumbers::Trim(pcName, acName, sizeof(acName));
    return acName[0] ? FocDatabase::Find(FocDatabase::GameObjects, acName) : FocDatabase::kNone;
}

bool Hero(FocDatabase::Object uType, FocDatabase::Object* auSeen, unsigned int& uSeen)
{
    for (unsigned int i = 0; i < uSeen; ++i)
    {
        if (auSeen[i] == uType)
        {
            return false;
        }
    }
    if (uSeen == kMaxSeen)
    {
        return false;
    }
    auSeen[uSeen++] = uType;
    if (FocDatabase::GetBool(uType, "Is_Named_Hero", false))
    {
        return true;
    }
    bool bHero = false;
    const auto fnMember = [&](const char* pcName) {
        const FocDatabase::Object uMember = TypeNamed(pcName);
        bHero = uMember != FocDatabase::kNone && Hero(uMember, auSeen, uSeen);
        return !bHero;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    if (!bHero)
    {
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    }
    return bHero;
}

template <typename Fn>
void ForEachChild(FocDatabase::Object uType, Fn fnChild)
{
    bool bGoing = true;
    const auto fnName = [&](const char* pcName) {
        const FocDatabase::Object uChild = TypeNamed(pcName);
        if (uChild != FocDatabase::kNone)
        {
            bGoing = fnChild(uChild);
        }
        return bGoing;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnName);
    if (bGoing)
    {
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnName);
    }
}

FocDatabase::Object FirstListed(FocDatabase::Object uType, const char* pcTag)
{
    FocDatabase::Object uFirst = FocDatabase::kNone;
    GalacticTypes::ForEachListItem(uType, pcTag, [&](const char* pcName) {
        uFirst = TypeNamed(pcName);
        return false;
    });
    return uFirst;
}

FocDatabase::Object HeroType(FocDatabase::Object uType)
{
    FocDatabase::Object uHero = FirstListed(uType, "Company_Units");
    if (uHero == FocDatabase::kNone)
    {
        uHero = FirstListed(uType, "Squadron_Units");
    }
    return uHero != FocDatabase::kNone ? uHero : uType;
}

bool StrengthAbilities(FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone)
    {
        return false;
    }
    const unsigned int uSubs = FocDatabase::CountSubs(uType, "Abilities");
    for (unsigned int s = 0; s < uSubs; ++s)
    {
        for (FocDatabase::Node n = FocDatabase::FirstChild(FocDatabase::Sub(uType, "Abilities", s));
             n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
        {
            const char* const pcTag = FocDatabase::NodeTag(n);
            if (pcTag && (_stricmp(pcTag, "Combat_Bonus_Ability") == 0 || _stricmp(pcTag, "Enhance_Defense_Ability") == 0))
            {
                return true;
            }
        }
    }
    return false;
}

FocDatabase::Object Container(FocDatabase::Object uType, bool bSpace)
{
    return TypeNamed(GalacticTypes::Text(uType, bSpace ? "Unique_Space_Unit" : "Unique_Ground_Unit"));
}

FocDatabase::Object ResolveType(FocDatabase::Object uOriginal, FocDatabase::Object uCurrent, bool bSpace,
                                FocDatabase::Object* puBefore)
{
    FocDatabase::Object uChosen = uOriginal;
    GalacticTypes::ForEachListItem(uOriginal, "Company_Units", [&](const char* pcName) {
        const FocDatabase::Object uMember = TypeNamed(pcName);
        const FocDatabase::Object uUnique = uMember != FocDatabase::kNone ? Container(uMember, bSpace) : FocDatabase::kNone;
        if (uUnique == FocDatabase::kNone)
        {
            return true;
        }
        uChosen = uUnique;
        return false;
    });
    if (uCurrent != uChosen &&
        GalacticAutoResolve::StrategicPower(uCurrent) > GalacticAutoResolve::StrategicPower(uChosen))
    {
        uChosen = uCurrent;
    }
    *puBefore = uChosen;
    const FocDatabase::Object uUnique = Container(uChosen, bSpace);
    return uUnique != FocDatabase::kNone ? uUnique : uChosen;
}

}

bool GalacticAutoResolve::Behaves(FocDatabase::Object uType, const char* pcFlag)
{
    static const char* const kapcTags[] = {"Behavior", "SpaceBehavior", "LandBehavior"};
    bool bFound = false;
    for (unsigned int t = 0; t < sizeof(kapcTags) / sizeof(kapcTags[0]) && !bFound; ++t)
    {
        GalacticTypes::ForEachListItem(uType, kapcTags[t], [&](const char* pcItem) {
            bFound = GalacticTypes::SameName(pcItem, pcFlag);
            return !bFound;
        });
    }
    return bFound;
}

namespace
{
using GalacticAutoResolve::Behaves;

bool GroundAttack(FocDatabase::Object uType)
{
    return Behaves(uType, "DUMMY_GROUND_COMPANY") || Behaves(uType, "DUMMY_GROUND_BASE");
}

void AddBucket(const Battle& kBattle, FocDatabase::Object uType, double dPower, double* pdOut)
{
    for (unsigned int r = 0; r < kBattle.uRows; ++r)
    {
        if (Matches(uType, GalacticAutoResolve::ContrastMask(r)))
        {
            pdOut[kFirstCategory + r] += dPower;
            pdOut[kBattle.bSpace ? kSpaceTotal : kGroundTotal] += dPower;
            return;
        }
    }
}
}

unsigned int GalacticAutoResolve::StartingSpawns(FocDatabase::Object uType, int iTech, Spawn* pOut, unsigned int uMax,
                                                 int* piRow)
{
    if (uType == FocDatabase::kNone || iTech < 0 || iTech > (int)kMaxTech)
    {
        return 0;
    }
    for (int i = iTech; i >= 0; --i)
    {
        char acTag[64];
        sprintf(acTag, "Starting_Spawned_Units_Tech_%d", i);
        unsigned int uFound = 0;
        bool bRow = false;
        bool bName = false;
        char acName[256];
        GalacticTypes::ForEachListItem(uType, acTag, [&](const char* pcItem) {
            if (!bName)
            {
                strncpy(acName, pcItem, sizeof(acName) - 1);
                acName[sizeof(acName) - 1] = 0;
                bName = true;
                return true;
            }
            bName = false;
            bRow = true;
            const FocDatabase::Object uSpawn = TypeNamed(acName);
            if (uSpawn == FocDatabase::kNone)
            {
                return true;
            }
            double dCount = 0.0;
            int iCount = FocNumbers::ParseNumber(pcItem, &dCount) ? JsMath::ClampedInt(dCount) : 0;
            for (unsigned int k = 0; k < uFound && k < uMax; ++k)
            {
                if (pOut[k].uType == uSpawn)
                {
                    iCount = (int)pOut[k].uCount;
                    break;
                }
            }
            if (uFound < uMax)
            {
                pOut[uFound].uType = uSpawn;
                pOut[uFound].uCount = iCount > 0 ? (unsigned int)iCount : 0;
            }
            ++uFound;
            return true;
        });
        if (bRow)
        {
            if (piRow)
            {
                *piRow = i;
            }
            return uFound;
        }
    }
    return 0;
}

float GalacticAutoResolve::StrategicPower(FocDatabase::Object uType)
{
    return TypeFold(uType).fPower;
}

bool GalacticAutoResolve::NamedHero(FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone)
    {
        return false;
    }
    FocDatabase::Object auSeen[kMaxSeen];
    unsigned int uSeen = 0;
    return Hero(uType, auSeen, uSeen);
}

bool GalacticAutoResolve::AutoCombatant(Battle& kBattle, unsigned int uSide, unsigned int uObject,
                                        FocDatabase::Object uType, FocDatabase::Object uCurrent, int iOwner,
                                        bool bStation, bool bTransport, bool bSpace, int iTech)
{
    if (uSide >= kSides || uType == FocDatabase::kNone)
    {
        return false;
    }
    if (kBattle.uCount >= kMaxCombatants)
    {
        if (spState)
        {
            ++spState->uCombatantRefused;
        }
        if (kBattle.uRefused++ == 0)
        {
            EawLog("galactic autoresolve: the combatant table is full (%u)", kMaxCombatants);
        }
        return false;
    }
    Combatant& kCombatant = kBattle.akAll[kBattle.uCount++];
    memset(&kCombatant, 0, sizeof(kCombatant));
    if (kBattle.uFirstSide == kNoSide)
    {
        kBattle.uFirstSide = uSide;
    }
    FocDatabase::Object uBefore = uType;
    const FocDatabase::Object uResolved =
        ResolveType(uType, uCurrent != FocDatabase::kNone ? uCurrent : uType, bSpace, &uBefore);
    const bool bHero = NamedHero(uType);
    kCombatant.uObject = uObject;
    kCombatant.uSide = uSide;
    kCombatant.uType = uResolved;
    kCombatant.uOriginal = uType;
    kCombatant.iOwner = iOwner;
    kCombatant.bStation = bStation;
    kCombatant.bTransport = bTransport;
    kCombatant.uHero = bHero ? uType : FocDatabase::kNone;
    kCombatant.uBonus = StrengthAbilities(uType) || StrengthAbilities(FirstListed(uType, "Company_Units"))
                            ? HeroType(uBefore)
                            : FocDatabase::kNone;
    const bool bAttacks = !bTransport || bHero;
    if (bAttacks)
    {
        kCombatant.auParts[kCombatant.uParts++] = uResolved;
    }
    if (bAttacks && iTech >= 0)
    {
        Spawn akFound[kMaxSpawns];
        const unsigned int uFound = GalacticAutoResolve::StartingSpawns(uResolved, iTech, akFound, kMaxSpawns, 0);
        for (unsigned int i = 0; i < uFound && i < kMaxSpawns; ++i)
        {
            if (akFound[i].uCount > 0)
            {
                kCombatant.akSpawns[kCombatant.uSpawns++] = akFound[i];
            }
        }
        if (uFound > kMaxSpawns)
        {
            if (spState)
            {
                ++spState->uSpawnRefused;
            }
            EawLog("galactic autoresolve: the combatant table is full (%u)", kMaxSpawns);
        }
        if (spState && uFound > spState->uSpawnPeak)
        {
            spState->uSpawnPeak = uFound;
        }
    }
    for (unsigned int i = 0; i < kCombatant.uSpawns; ++i)
    {
        kCombatant.dSpawnPower +=
            JsMath::Fround((double)StrategicPower(kCombatant.akSpawns[i].uType) * kCombatant.akSpawns[i].uCount);
    }
    kCombatant.fPower = StrategicPower(uResolved);
    FocDatabase::Object uFirst = FocDatabase::kNone;
    ForEachChild(uType, [&](FocDatabase::Object uChild) {
        if (uFirst == FocDatabase::kNone)
        {
            uFirst = uChild;
        }
        kCombatant.bKiller = kCombatant.bKiller || FocDatabase::GetBool(uChild, "Is_Super_Weapon_Killer", false);
        return true;
    });
    kCombatant.bSuper = Matches(uFirst != FocDatabase::kNone ? uFirst : uType, CategoryMask("SUPER"));
    if (spState && kBattle.uCount > spState->uCombatantPeak)
    {
        spState->uCombatantPeak = kBattle.uCount;
    }
    return true;
}

void GalacticAutoResolve::Buckets(const Battle& kBattle, unsigned int uSide, double* pdOut)
{
    for (unsigned int r = 0; r < kFirstCategory + kBattle.uRows; ++r)
    {
        pdOut[r] = 0.0;
    }
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        const Combatant& kCombatant = kBattle.akAll[i];
        if (kCombatant.uSide != uSide)
        {
            continue;
        }
        for (unsigned int p = 0; p < kCombatant.uParts; ++p)
        {
            AddBucket(kBattle, kCombatant.auParts[p], StrategicPower(kCombatant.auParts[p]), pdOut);
        }
        for (unsigned int s = 0; s < kCombatant.uSpawns; ++s)
        {
            const Spawn& kSpawn = kCombatant.akSpawns[s];
            AddBucket(kBattle, kSpawn.uType, JsMath::Fround((double)StrategicPower(kSpawn.uType) * kSpawn.uCount),
                      pdOut);
        }
    }
}

namespace
{
FocDatabase::Object FirstStrike(const Combatant& kCombatant)
{
    for (unsigned int s = 0; s < kCombatant.uSpawns; ++s)
    {
        if (kCombatant.akSpawns[s].uCount > 0 && GalacticAutoResolve::StrategicPower(kCombatant.akSpawns[s].uType) > 0.0f)
        {
            return kCombatant.akSpawns[s].uType;
        }
    }
    for (unsigned int p = 0; p < kCombatant.uParts; ++p)
    {
        if (GalacticAutoResolve::StrategicPower(kCombatant.auParts[p]) > 0.0f)
        {
            return kCombatant.auParts[p];
        }
    }
    return FocDatabase::kNone;
}
}

void GalacticAutoResolve::LogPeak()
{
    if (!spState)
    {
        return;
    }
    EawLog("galactic autoresolve: combatants peak %u/%u refused %u, spawns peak %u/%u refused %u, draws peak %u/%u "
           "refused %u",
           spState->uCombatantPeak, kMaxCombatants, spState->uCombatantRefused, spState->uSpawnPeak, kMaxSpawns,
           spState->uSpawnRefused, spState->uDrawPeak, kMaxDraws, spState->uDrawRefused);
}

namespace
{
using GalacticAutoResolve::Outcome;

const unsigned int kBonusBits = 32;
const unsigned int kNoRow = 0xFFFFFFFFu;

bool SameTag(const char* pcA, const char* pcB)
{
    return pcA && _stricmp(pcA, pcB) == 0;
}

double Percent(FocDatabase::Node uAbility, const char* pcTag)
{
    const FocDatabase::Node uNode = FocDatabase::NodeChild(uAbility, pcTag);
    double dValue = 0.0;
    if (uNode == FocDatabase::kNone || !FocNumbers::ParseNumber(FocDatabase::NodeText(uNode), &dValue))
    {
        return 0.0;
    }
    if (!(dValue - dValue == 0.0))
    {
        EawLog("galactic autoresolve: %s %s is not finite, read as 0", FocDatabase::NodeName(uAbility), pcTag);
        return 0.0;
    }
    return dValue;
}

void AddBonuses(const Combatant& kCombatant, float* pfTable)
{
    const FocDatabase::Object uHero = kCombatant.uBonus;
    if (uHero == FocDatabase::kNone)
    {
        return;
    }
    const unsigned int uSubs = FocDatabase::CountSubs(uHero, "Abilities");
    for (unsigned int s = 0; s < uSubs; ++s)
    {
        for (FocDatabase::Node n = FocDatabase::FirstChild(FocDatabase::Sub(uHero, "Abilities", s));
             n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
        {
            const char* const pcTag = FocDatabase::NodeTag(n);
            double dFactor = 0.0;
            if (SameTag(pcTag, "Combat_Bonus_Ability"))
            {
                dFactor = 1.0 + Percent(n, "Health_Bonus_Percentage") + Percent(n, "Damage_Bonus_Percentage");
            }
            else if (SameTag(pcTag, "Enhance_Defense_Ability"))
            {
                dFactor = 1.0 + Percent(n, "Enhancement_Percentage");
            }
            else
            {
                continue;
            }
            const FocDatabase::Node uCategory = FocDatabase::NodeChild(n, "Unit_Strength_Category");
            const Mask uMask =
                uCategory != FocDatabase::kNone ? GalacticAutoResolve::CategoryMask(FocDatabase::NodeText(uCategory)) : 0;
            const float fBonus = JsMath::Fround(dFactor - 1.0);
            for (unsigned int i = 0; i < kBonusBits; ++i)
            {
                if ((uMask & (1ull << i)) != 0 && fBonus > pfTable[i])
                {
                    pfTable[i] = fBonus;
                }
            }
        }
    }
}

float Factor(const float* pfTable, FocDatabase::Object uType)
{
    const Mask uMask = TypeMask(uType);
    float fBest = 0.0f;
    for (unsigned int i = 0; i < kBonusBits; ++i)
    {
        if ((uMask & (1ull << i)) != 0 && pfTable[i] > fBest)
        {
            fBest = pfTable[i];
        }
    }
    return fBest > 0.0f ? JsMath::Fround((double)fBest + 1.0) : 1.0f;
}

void Attack(const Battle& kBattle, FocDatabase::Object uType, const float* pfTable, float fScale, double* pdOut)
{
    if (uType == FocDatabase::kNone)
    {
        return;
    }
    const float fOriginal = JsMath::Fround((double)GalacticAutoResolve::StrategicPower(uType) * fScale);
    const double dEffectiveness = TerrainFactor(uType, kBattle.uPlanet);
    if (!(fOriginal > 0.0f))
    {
        return;
    }
    const float fPower = JsMath::Fround((double)fOriginal * Factor(pfTable, uType));
    unsigned int uChosen = kNoRow;
    double dBest = 0.0;
    float fWeight = 0.0f;
    for (unsigned int j = 0; j < kBattle.uRows; ++j)
    {
        if (!(pdOut[kFirstCategory + j] > 0.0))
        {
            continue;
        }
        const double dContrast = ContrastWeight(uType, j);
        const double dEffective = dContrast * dEffectiveness;
        if (!(dEffective > 0.0))
        {
            continue;
        }
        const double dPotential = fOriginal * dEffective;
        const double dTarget = pdOut[kFirstCategory + j];
        const double dRatio = (dTarget - dPotential) / (dTarget > dPotential ? dTarget : dPotential);
        const double dFit = 1.0 - dRatio * dRatio;
        const double dScore = dEffective * (dFit > 0.0 ? dFit : 0.0);
        if (dScore > dBest)
        {
            dBest = dScore;
            uChosen = j;
            fWeight = ContrastGround(j)
                          ? JsMath::Fround((double)JsMath::Fround(dContrast) * JsMath::Fround(dEffectiveness))
                          : JsMath::Fround(dContrast);
        }
    }
    if (uChosen == kNoRow)
    {
        pdOut[GroundAttack(uType) ? kGroundTotal : kSpaceTotal] -= fPower;
        return;
    }
    const float fHit = JsMath::Fround((double)fPower * fWeight);
    const float fTarget = JsMath::Fround(pdOut[kFirstCategory + uChosen]);
    const double dDamage = fTarget < fHit ? fTarget : fHit;
    const float fLeft = JsMath::Fround((double)JsMath::Fround(1.0 - JsMath::Fround(dDamage / fHit)) * fOriginal);
    pdOut[kFirstCategory + uChosen] -= dDamage;
    pdOut[ContrastGround(uChosen) ? kGroundTotal : kSpaceTotal] -= JsMath::Fround(dDamage + fLeft);
}

FocDatabase::Object Cargo(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != FocDatabase::kNone && kObject.uCarries != kObject.uType ? kObject.uCarries
                                                                                        : FocDatabase::kNone;
}

bool CarriesHero(const GalacticSim::SimObject& kObject)
{
    const FocDatabase::Object uCargo = Cargo(kObject);
    return GalacticAutoResolve::NamedHero(kObject.uType) ||
           (uCargo != FocDatabase::kNone && GalacticAutoResolve::NamedHero(uCargo));
}

bool LandHero(const GalacticSim::SimObject& kObject)
{
    const FocDatabase::Object uCargo = Cargo(kObject);
    return uCargo != FocDatabase::kNone && GalacticAutoResolve::NamedHero(uCargo) && GalacticAutoResolve::StrategicPower(uCargo) > 0.0f &&
           !FocDatabase::GetBool(kObject.uType, "Stays_In_Transport", false) &&
           !FocDatabase::GetBool(uCargo, "Stays_In_Transport", false);
}

unsigned int OwnerSide(const Battle& kBattle, int iOwner)
{
    for (unsigned int s = 0; s < kSides; ++s)
    {
        if (iOwner >= 0 && kBattle.aiOwner[s] == iOwner)
        {
            return s;
        }
    }
    return GalacticAutoResolve::kNoSide;
}

void OverrunFacts(const Battle& kBattle, float* pfPower, bool* pbHero)
{
    for (unsigned int s = 0; s < kSides; ++s)
    {
        pfPower[s] = 0.0f;
        pbHero[s] = false;
    }
    const unsigned int uFleets =
        spState ? GalacticFleets::OrbitOrder(kBattle.uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets) : 0;
    for (unsigned int o = 0; o < uFleets; ++o)
    {
        const unsigned int f = spState->auOrbit[o];
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(f);
        const unsigned int uSide = OwnerSide(kBattle, kFleet.iOwner);
        if (uSide == GalacticAutoResolve::kNoSide || (!kBattle.bSpace && uSide != 0))
        {
            continue;
        }
        for (unsigned int u = GalacticFleets::First(f); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            if (!kObject.bAlive)
            {
                continue;
            }
            pfPower[uSide] = JsMath::Fround((double)pfPower[uSide] + GalacticAutoResolve::StrategicPower(kObject.uType));
            pbHero[uSide] = pbHero[uSide] || (kBattle.bSpace ? CarriesHero(kObject) : LandHero(kObject));
        }
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(kBattle.uPlanet);
    if (kBattle.bSpace)
    {
        if (kPlanet.iStationLevel != 0 && kPlanet.uStation != FocDatabase::kNone)
        {
            pfPower[1] = JsMath::Fround((double)pfPower[1] + GalacticAutoResolve::StrategicPower(kPlanet.uStation));
        }
        return;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        const unsigned int uSide = OwnerSide(kBattle, kObject.iOwner);
        if (!kObject.bAlive || kObject.uPlanet != kBattle.uPlanet || kObject.uFleet != GalacticFleets::kNoFleet ||
            kObject.uKind != FocCampaign::kForceGarrison || uSide == GalacticAutoResolve::kNoSide)
        {
            continue;
        }
        const FocDatabase::Object uCargo = Cargo(kObject);
        pfPower[uSide] =
            JsMath::Fround((double)pfPower[uSide] + GalacticAutoResolve::StrategicPower(uCargo != FocDatabase::kNone ? uCargo : kObject.uType));
        pbHero[uSide] = pbHero[uSide] || CarriesHero(kObject);
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == kBattle.uPlanet && kObject.uFleet == GalacticFleets::kNoFleet &&
            kObject.uKind == FocCampaign::kForceGroundStructure)
        {
            pfPower[1] = JsMath::Fround((double)pfPower[1] + GalacticAutoResolve::StrategicPower(kObject.uType));
        }
    }
}

void SideFacts(const Battle& kBattle, bool* abPlayable, bool* abSuper, bool* abKiller, unsigned int* auCount);

bool TacticalForced()
{
    const FocDatabase::Object uCampaign = GalacticSim::Start().uCampaign;
    return uCampaign != FocDatabase::kNone && FocDatabase::Has(uCampaign, "Is_Autoresolve_Allowed") &&
           !FocDatabase::GetBool(uCampaign, "Is_Autoresolve_Allowed", true);
}

bool Human(int iOwner)
{
    return iOwner < 0 || (unsigned int)iOwner >= GalacticSim::Players() || GalacticSim::Player((unsigned int)iOwner).bHuman;
}

bool Playable(const Battle& kBattle, unsigned int uSide)
{
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        const Combatant& kCombatant = kBattle.akAll[i];
        if (kCombatant.uSide != uSide)
        {
            continue;
        }
        const int iOwner = kCombatant.iOwner;
        return iOwner >= 0 && (unsigned int)iOwner < GalacticSim::Players() &&
               FocDatabase::GetBool(GalacticSim::Player((unsigned int)iOwner).uFaction, "Is_Playable", false);
    }
    return false;
}

FocDatabase::Object MemberType(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != FocDatabase::kNone && kObject.uCarries != kObject.uType ? kObject.uCarries
                                                                                        : kObject.uType;
}

unsigned int RowOf(FocDatabase::Object uType)
{
    for (unsigned int r = 0; r < GalacticAutoResolve::Contrasts(); ++r)
    {
        if (Matches(uType, GalacticAutoResolve::ContrastMask(r)))
        {
            return r;
        }
    }
    return GalacticAutoResolve::kNoSide;
}

void SubtractForces(const Battle& kBattle, unsigned int uAttackSide, const double* pdInitial,
                    FocDatabase::Object uSupport, float fScale, double* pdOut)
{
    for (unsigned int r = 0; r < kFirstCategory + kBattle.uRows; ++r)
    {
        pdOut[r] = pdInitial[r];
    }
    float afTable[kBonusBits] = {};
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        if (kBattle.akAll[i].uSide == uAttackSide)
        {
            AddBonuses(kBattle.akAll[i], afTable);
        }
    }
    if (uSupport != FocDatabase::kNone && GalacticAutoResolve::StrategicPower(uSupport) > 0.0f)
    {
        Attack(kBattle, uSupport, afTable, fScale, pdOut);
    }
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        if (kBattle.akAll[i].uSide == uAttackSide)
        {
            Attack(kBattle, FirstStrike(kBattle.akAll[i]), afTable, fScale, pdOut);
        }
    }
}

int OverrunSide(const Battle& kBattle)
{
    const float fMultiple =
        JsMath::Fround(FocDatabase::GetFloat(FocDatabase::TheConstants(), "Overrun_Auto_Resolve_Multiple", 0.0f));
    if (!(fMultiple > 0.0f) || TacticalForced())
    {
        return -1;
    }
    float afPower[kSides];
    bool abHero[kSides];
    OverrunFacts(kBattle, afPower, abHero);
    const float fAttack = afPower[0];
    const float fDefense = afPower[1];
    const unsigned int uWeak = fAttack < fDefense ? 0 : 1;
    const float fLow = fAttack < fDefense ? fAttack : fDefense;
    const float fHigh = fAttack < fDefense ? fDefense : fAttack;
    if (JsMath::Fround((double)fLow * fMultiple) >= fHigh)
    {
        return -1;
    }
    return abHero[uWeak] ? -1 : (int)uWeak;
}

int BattleWinner(const double aadRemaining[kSides][GalacticAutoResolve::kMaxForce], const bool abPlayable[kSides],
                 bool bHumanBattle, unsigned int uFirstSide)
{
    double adScores[kSides] = {};
    for (unsigned int s = 0; s < kSides; ++s)
    {
        for (unsigned int r = 0; r < GalacticAutoResolve::kMaxForce; ++r)
        {
            adScores[s] += aadRemaining[s][r] > 0.0 ? aadRemaining[s][r] : 0.0;
        }
    }
    const unsigned int uA = uFirstSide < kSides ? uFirstSide : 1;
    if (!adScores[0] && !adScores[1])
    {
        return 0;
    }
    if (adScores[0] && adScores[1] && !bHumanBattle)
    {
        if (!abPlayable[uA])
        {
            return (int)(1 - uA);
        }
        if (!abPlayable[1 - uA])
        {
            return (int)uA;
        }
    }
    return adScores[uA] > adScores[1 - uA] ? (int)uA : (int)(1 - uA);
}

void Rounds(const Battle& kBattle, bool bHumanBattle, FocDatabase::Object uSupport, Outcome& kOut)
{
    memset(&kOut, 0, sizeof(kOut));
    kOut.iOverrun = -1;
    kOut.uFirstSide = kBattle.uFirstSide < kSides ? kBattle.uFirstSide : 1;
    SubtractForces(kBattle, 1, kBattle.aadInitial[0], FocDatabase::kNone, 1.0f, kOut.aadRemaining[0]);
    SubtractForces(kBattle, 0, kBattle.aadInitial[1], kBattle.bSpace ? FocDatabase::kNone : uSupport, 1.0f,
                   kOut.aadRemaining[1]);
    bool abPlayable[kSides];
    bool abSuper[kSides];
    bool abKiller[kSides];
    unsigned int auCount[kSides];
    SideFacts(kBattle, abPlayable, abSuper, abKiller, auCount);
    if (kBattle.bSpace && kBattle.aadInitial[0][kSpaceTotal] <= 0.0 && kBattle.aadInitial[1][kSpaceTotal] <= 0.0 && !abSuper[0] &&
        !abSuper[1])
    {
        kOut.iWinner = auCount[0] > auCount[1] ? 0 : 1;
        kOut.bShortcut = true;
        kOut.bRetreat = true;
        return;
    }
    kOut.iOverrun = OverrunSide(kBattle);
    const unsigned int uA = kOut.uFirstSide;
    int iRetreating = kOut.iOverrun;
    if (iRetreating < 0 && abSuper[uA] && !abKiller[1 - uA])
    {
        iRetreating = (int)(1 - uA);
    }
    else if (iRetreating < 0 && abSuper[1 - uA] && !abKiller[uA])
    {
        iRetreating = (int)uA;
    }
    kOut.iWinner = iRetreating >= 0 ? 1 - iRetreating
                                    : BattleWinner(kOut.aadRemaining, abPlayable, bHumanBattle, kOut.uFirstSide);
    kOut.bRetreat = iRetreating >= 0;
}
}

bool GalacticAutoResolve::HumanBattle(const Battle& kBattle)
{
    return Human(kBattle.aiOwner[0]) || Human(kBattle.aiOwner[1]);
}

void GalacticAutoResolve::LogHeroBonuses()
{
    for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
    {
        if (!GalacticFleets::At(f).bAlive)
        {
            continue;
        }
        for (unsigned int u = GalacticFleets::First(f); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
        {
            if (!GalacticSim::ObjectAt(u).bAlive)
            {
                continue;
            }
            Combatant kHero;
            memset(&kHero, 0, sizeof(kHero));
            kHero.uOriginal = MemberType(GalacticSim::ObjectAt(u));
            kHero.uBonus = StrengthAbilities(kHero.uOriginal) ||
                                   StrengthAbilities(FirstListed(kHero.uOriginal, "Company_Units"))
                               ? HeroType(kHero.uOriginal)
                               : FocDatabase::kNone;
            float afTable[kBonusBits] = {};
            AddBonuses(kHero, afTable);
            bool bAny = false;
            for (unsigned int i = 0; i < kBonusBits; ++i)
            {
                bAny = bAny || afTable[i] > 0.0f;
            }
            for (unsigned int r = 0; bAny && r < Contrasts(); ++r)
            {
                FocDatabase::Object uTarget = FocDatabase::kNone;
                for (unsigned int g = 0; uTarget == FocDatabase::kNone && g < GalacticFleets::Count(); ++g)
                {
                    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(g);
                    if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.iOwner != GalacticFleets::At(f).iOwner ||
                        kFleet.uPlanet != GalacticFleets::At(f).uPlanet)
                    {
                        continue;
                    }
                    for (unsigned int v = GalacticFleets::First(g);
                         v != GalacticFleets::kNoFleet && uTarget == FocDatabase::kNone; v = GalacticFleets::Next(v))
                    {
                        const FocDatabase::Object uType = MemberType(GalacticSim::ObjectAt(v));
                        if (GalacticSim::ObjectAt(v).bAlive && RowOf(uType) == r)
                        {
                            uTarget = uType;
                        }
                    }
                }
                if (uTarget != FocDatabase::kNone)
                {
                    EawLog("galactic herobonus %s %s row %u factor %.9g", FocDatabase::Name(kHero.uOriginal),
                           FocDatabase::Name(uTarget), r, Factor(afTable, uTarget));
                }
            }
        }
    }
}

namespace
{
using GalacticAutoResolve::Casualty;
using GalacticAutoResolve::Result;
using GalacticAutoResolve::SideResult;
using GalacticAutoResolve::kMaxDraws;

const unsigned int kMaxDowngrades = 256;

void SideFacts(const Battle& kBattle, bool* abPlayable, bool* abSuper, bool* abKiller, unsigned int* auCount)
{
    for (unsigned int s = 0; s < kSides; ++s)
    {
        abPlayable[s] = Playable(kBattle, s);
        abSuper[s] = false;
        abKiller[s] = false;
        auCount[s] = 0;
    }
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        const Combatant& kCombatant = kBattle.akAll[i];
        if (kCombatant.uSide < kSides)
        {
            abSuper[kCombatant.uSide] = abSuper[kCombatant.uSide] || kCombatant.bSuper;
            abKiller[kCombatant.uSide] = abKiller[kCombatant.uSide] || kCombatant.bKiller;
            ++auCount[kCombatant.uSide];
        }
    }
}

FocDatabase::Object Downgrade(FocDatabase::Object uType, double dBudget, float fAllowance)
{
    const float fBudget = JsMath::Fround(dBudget);
    FocDatabase::Object auSeen[kMaxDowngrades];
    unsigned int uSeen = 0;
    while (uType != FocDatabase::kNone &&
           JsMath::Fround((double)GalacticAutoResolve::StrategicPower(uType) * fAllowance) > fBudget)
    {
        for (unsigned int i = 0; i < uSeen; ++i)
        {
            if (auSeen[i] == uType)
            {
                return FocDatabase::kNone;
            }
        }
        if (uSeen == kMaxDowngrades)
        {
            return FocDatabase::kNone;
        }
        auSeen[uSeen++] = uType;
        char acName[256];
        const char* const pcName = FocDatabase::Name(uType);
        const size_t uLength = pcName ? strlen(pcName) : 0;
        if (uLength == 0 || uLength >= sizeof(acName))
        {
            return FocDatabase::kNone;
        }
        memcpy(acName, pcName, uLength + 1);
        acName[uLength - 1] = (char)(acName[uLength - 1] - 1);
        uType = acName[uLength - 1] ? FocDatabase::Find(FocDatabase::GameObjects, acName) : FocDatabase::kNone;
    }
    return uType;
}

void AddDraw(Result& kOut, unsigned int uStream, unsigned int uCount, unsigned int uPick, unsigned int uObject)
{
    if (kOut.uDraws < kMaxDraws)
    {
        GalacticAutoResolve::Draw& kDraw = kOut.akDraws[kOut.uDraws++];
        kDraw.uStream = uStream;
        kDraw.uCount = uCount;
        kDraw.uPick = uPick;
        kDraw.uObject = uObject;
        if (spState && kOut.uDraws > spState->uDrawPeak)
        {
            spState->uDrawPeak = kOut.uDraws;
        }
        return;
    }
    if (spState)
    {
        ++spState->uDrawRefused;
    }
    if (kOut.uDrawsRefused++ == 0)
    {
        EawLog("galactic autoresolve: the draw table is full (%u)", kMaxDraws);
    }
}

void Push(SideResult& kSide, const Casualty& kCasualty)
{
    if (kSide.uCount < kMaxCombatants)
    {
        kSide.akList[kSide.uCount++] = kCasualty;
    }
    if (!kCasualty.bDies)
    {
        ++kSide.uAlive;
    }
}

Casualty Entry(const Battle& kBattle, unsigned int uIndex)
{
    Casualty kCasualty;
    kCasualty.uCombatant = uIndex;
    kCasualty.uObject = kBattle.akAll[uIndex].uObject;
    kCasualty.bDies = false;
    kCasualty.uDowngrade = FocDatabase::kNone;
    kCasualty.bEscapes = false;
    return kCasualty;
}

void Casualties(const Battle& kBattle, unsigned int uSide, double dBudget, bool bWon, bool bPlayable,
                bool bEnemyKiller, float fAllowance, float fTransportLosses, Result& kOut)
{
    SideResult& kSide = kOut.akSide[uSide];
    unsigned int auRoster[kMaxCombatants];
    unsigned int uRoster = 0;
    unsigned int uTransports = 0;
    bool abAlive[kMaxCombatants] = {};
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        if (kBattle.akAll[i].uSide == uSide)
        {
            auRoster[uRoster++] = i;
            uTransports += kBattle.akAll[i].bTransport ? 1u : 0u;
        }
    }
    if (bWon)
    {
        for (unsigned int r = 0; r < uRoster; ++r)
        {
            abAlive[auRoster[r]] = kBattle.akAll[auRoster[r]].bTransport;
        }
    }
    else if (bPlayable && uTransports > 1)
    {
        const unsigned int uQuota = (unsigned int)floor(JsMath::Fround(
            (double)JsMath::Fround((double)JsMath::Fround(1.0 - fTransportLosses) * uTransports) + 0.5));
        unsigned int uKept = 0;
        for (unsigned int h = 0; h < 2 && uKept < uQuota; ++h)
        {
            for (unsigned int r = 0; r < uRoster && uKept < uQuota; ++r)
            {
                const Combatant& kCombatant = kBattle.akAll[auRoster[r]];
                if (kCombatant.bTransport && (kCombatant.uHero != FocDatabase::kNone) == (h == 0))
                {
                    abAlive[auRoster[r]] = true;
                    ++uKept;
                }
            }
        }
    }
    unsigned int auPending[kMaxCombatants];
    unsigned int uPending = 0;
    for (unsigned int r = 0; r < uRoster; ++r)
    {
        const unsigned int uIndex = auRoster[r];
        const Combatant& kCombatant = kBattle.akAll[uIndex];
        if (bWon || !kCombatant.bTransport || kCombatant.uHero == FocDatabase::kNone || !abAlive[uIndex])
        {
            auPending[uPending++] = uIndex;
            continue;
        }
        Casualty kCasualty = Entry(kBattle, uIndex);
        kCasualty.bEscapes = true;
        Push(kSide, kCasualty);
    }
    unsigned int uWeakest = GalacticAutoResolve::kNoObject;
    for (unsigned int r = 0; r < uRoster; ++r)
    {
        const Combatant& kCombatant = kBattle.akAll[auRoster[r]];
        const bool bEligible =
            !(kBattle.bSpace && kCombatant.bTransport && kCombatant.uHero == FocDatabase::kNone) && !kCombatant.bBase;
        if (bEligible && (uWeakest == GalacticAutoResolve::kNoObject || kCombatant.fPower < kBattle.akAll[uWeakest].fPower))
        {
            uWeakest = auRoster[r];
        }
    }
    const Mask uSuper = GalacticAutoResolve::CategoryMask("SUPER");
    bool bDeferred = false;
    Casualty kDeferred = {};
    while (uPending > 0)
    {
        unsigned int uAt = uPending;
        for (unsigned int p = 0; p < uPending && uAt == uPending; ++p)
        {
            const Combatant& kCombatant = kBattle.akAll[auPending[p]];
            if (kCombatant.uHero != FocDatabase::kNone || kCombatant.bStation || kCombatant.bBase)
            {
                uAt = p;
            }
        }
        if (uAt == uPending)
        {
            const unsigned int uStream = GalacticRandom::Draws();
            uAt = GalacticRandom::Index(uPending);
            AddDraw(kOut, uStream, uPending, uAt, kBattle.akAll[auPending[uAt]].uObject);
        }
        const unsigned int uIndex = auPending[uAt];
        memmove(&auPending[uAt], &auPending[uAt + 1], (uPending - uAt - 1) * sizeof(auPending[0]));
        --uPending;
        const Combatant& kCombatant = kBattle.akAll[uIndex];
        Casualty kCasualty = Entry(kBattle, uIndex);
        const bool bLost = !bWon && !bPlayable;
        if (kCombatant.bBase)
        {
            abAlive[uIndex] = bWon;
        }
        else if (kCombatant.bTransport || bLost)
        {
            kCasualty.bDies = !abAlive[uIndex];
        }
        else if (Matches(kCombatant.uType, uSuper))
        {
            if (bWon || !bEnemyKiller)
            {
                abAlive[uIndex] = true;
                kCasualty.uDowngrade = kCombatant.bStation ? kCombatant.uOriginal : FocDatabase::kNone;
            }
        }
        else
        {
            if (kCombatant.dSpawnPower)
            {
                dBudget = dBudget - kCombatant.dSpawnPower > 0.0 ? dBudget - kCombatant.dSpawnPower : 0.0;
            }
            if (kCombatant.bStation)
            {
                const FocDatabase::Object uType =
                    bWon ? Downgrade(kCombatant.uOriginal, dBudget, fAllowance) : FocDatabase::kNone;
                if (uType != FocDatabase::kNone)
                {
                    abAlive[uIndex] = true;
                    kCasualty.uDowngrade = uType;
                    const double dLeft = dBudget - GalacticAutoResolve::StrategicPower(uType);
                    dBudget = dLeft > 0.0 ? dLeft : 0.0;
                }
            }
            else if (dBudget > JsMath::Fround((double)kCombatant.fPower * fAllowance))
            {
                abAlive[uIndex] = true;
                const double dLeft = dBudget - kCombatant.fPower;
                dBudget = dLeft > 0.0 ? dLeft : 0.0;
            }
        }
        kCasualty.bDies = !abAlive[uIndex];
        if (kCasualty.bDies && bWon && uIndex == uWeakest)
        {
            bDeferred = true;
            kDeferred = kCasualty;
            continue;
        }
        Push(kSide, kCasualty);
    }
    if (bDeferred)
    {
        if (kSide.uAlive == 0)
        {
            kDeferred.bDies = false;
            kDeferred.uDowngrade =
                kBattle.akAll[uWeakest].bStation ? kBattle.akAll[uWeakest].uOriginal : FocDatabase::kNone;
        }
        Push(kSide, kDeferred);
    }
}

void Survivors(const Battle& kBattle, unsigned int uSide, Result& kOut)
{
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        if (kBattle.akAll[i].uSide == uSide)
        {
            Casualty kCasualty = Entry(kBattle, i);
            kCasualty.uDowngrade = kBattle.akAll[i].bStation ? kBattle.akAll[i].uOriginal : FocDatabase::kNone;
            Push(kOut.akSide[uSide], kCasualty);
        }
    }
}

FocDatabase::Object SpawnBomber(FocDatabase::Object uType, int iTier)
{
    char acTag[64];
    sprintf(acTag, "Starting_Spawned_Units_Tech_%d", iTier);
    FocDatabase::Object uFound = FocDatabase::kNone;
    FocDatabase::Object uSpawn = FocDatabase::kNone;
    bool bName = false;
    GalacticTypes::ForEachListItem(uType, acTag, [&](const char* pcItem) {
        if (!bName)
        {
            uSpawn = TypeNamed(pcItem);
            bName = true;
            return true;
        }
        bName = false;
        if (uSpawn != FocDatabase::kNone)
        {
            GalacticTypes::ForEachListItem(uSpawn, "Squadron_Units", [&](const char* pcName) {
                const FocDatabase::Object uMember = TypeNamed(pcName);
                uFound = uMember != FocDatabase::kNone ? TypeNamed(GalacticTypes::Text(uMember, "Land_Bomber_Type"))
                                                       : FocDatabase::kNone;
                return uFound == FocDatabase::kNone;
            });
        }
        return uFound == FocDatabase::kNone;
    });
    return uFound;
}
}

bool GalacticAutoResolve::Resolve(const Battle& kBattle, bool bHumanBattle, FocDatabase::Object uBombardment,
                                  float fScale, Result& kOut)
{
    memset(&kOut, 0, sizeof(kOut));
    kOut.uStation = kNoObject;
    kOut.uStationOld = FocDatabase::kNone;
    kOut.uStationNew = FocDatabase::kNone;
    Outcome& kOutcome = kOut.kOutcome;
    Rounds(kBattle, bHumanBattle, kBattle.bSpace ? FocDatabase::kNone : uBombardment, kOutcome);
    bool abPlayable[kSides];
    bool abSuper[kSides];
    bool abKiller[kSides];
    unsigned int auCount[kSides];
    SideFacts(kBattle, abPlayable, abSuper, abKiller, auCount);
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    if (kOutcome.bShortcut)
    {
        for (unsigned int s = 0; s < kSides; ++s)
        {
            Survivors(kBattle, s, kOut);
        }
    }
    else
    {
        const float fAllowance = FocDatabase::GetFloat(uConstants, "AutoResolveAttritionAllowanceFactor", 0.333333f);
        const float fTransportLosses = FocDatabase::GetFloat(uConstants, "AutoResolveTransportLosses", 0.333333f);
        const bool bOverrun = kOutcome.iOverrun >= 0;
        const unsigned int uA = kOutcome.uFirstSide;
        const unsigned int auOrder[kSides] = {uA, 1 - uA};
        for (unsigned int o = 0; o < kSides; ++o)
        {
            const unsigned int uSide = auOrder[o];
            const bool bWon = (int)uSide == kOutcome.iWinner;
            const char* const pcName =
                bOverrun ? (bWon ? "RetreatAutoResolveWinnerAttrition" : "RetreatAutoResolveLoserAttrition")
                         : (bWon ? "AutoResolveWinnerAttrition" : "AutoResolveLoserAttrition");
            const float fAttrition =
                FocDatabase::GetFloat(uConstants, pcName, bOverrun ? (bWon ? 0.5f : 0.65f) : (bWon ? 0.75f : 0.8f));
            const unsigned int uTotal = kBattle.bSpace ? kSpaceTotal : kGroundTotal;
            const double dResidual = kOutcome.aadRemaining[uSide][uTotal];
            const double dLost = kBattle.aadInitial[uSide][uTotal] - dResidual;
            const double dBudget =
                !bWon && !abPlayable[uSide]
                    ? 0.0
                    : (dResidual + dLost * (double)JsMath::Fround(1.0 - fAttrition)) * (double)fScale;
            kOut.akSide[uSide].dBudget = dBudget;
            kOut.akSide[uSide].fAttrition = fAttrition;
            Casualties(kBattle, uSide, dBudget, bWon, abPlayable[uSide], abKiller[1 - uSide], fAllowance,
                       fTransportLosses, kOut);
        }
        const unsigned int uLoser = 1 - (unsigned int)kOutcome.iWinner;
        kOutcome.bRetreat = kOut.akSide[uLoser].uAlive > 0;
        kOutcome.bSuperweaponDestroyed = abSuper[uLoser] && abKiller[kOutcome.iWinner];
    }
    for (unsigned int s = 0; s < kSides; ++s)
    {
        const SideResult& kSide = kOut.akSide[s];
        for (unsigned int c = 0; c < kSide.uCount; ++c)
        {
            const Combatant& kCombatant = kBattle.akAll[kSide.akList[c].uCombatant];
            if (kCombatant.bStation)
            {
                kOut.uStation = kSide.akList[c].uCombatant;
                kOut.uStationOld = kCombatant.uOriginal;
                kOut.uStationNew = kSide.akList[c].bDies ? FocDatabase::kNone : kSide.akList[c].uDowngrade;
            }
        }
    }
    return kOut.uDrawsRefused == 0;
}

FocDatabase::Object GalacticAutoResolve::LandBomber(unsigned int uPlanet, int iOwner)
{
    const int iTech =
        iOwner >= 0 && (unsigned int)iOwner < GalacticSim::Players() ? GalacticSim::Player((unsigned int)iOwner).iTech : 0;
    const unsigned int uFleets =
        spState ? GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets) : 0;
    for (unsigned int o = 0; o < uFleets; ++o)
    {
        const unsigned int f = spState->auOrbit[o];
        if (GalacticFleets::At(f).iOwner != iOwner)
        {
            continue;
        }
        for (unsigned int u = GalacticFleets::First(f); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            if (!kObject.bAlive)
            {
                continue;
            }
            const FocDatabase::Object uMember = MemberType(kObject);
            FocDatabase::Object uFound = FocDatabase::kNone;
            for (int iTier = 0; iTier <= (iTech < (int)kMaxTech ? iTech : (int)kMaxTech) && uFound == FocDatabase::kNone;
                 ++iTier)
            {
                int iRow = iTier;
                char acTag[64];
                sprintf(acTag, "Starting_Spawned_Units_Tech_%d", iRow);
                while (iRow > 0 && !Listed(uMember, acTag))
                {
                    sprintf(acTag, "Starting_Spawned_Units_Tech_%d", --iRow);
                }
                uFound = SpawnBomber(uMember, iRow);
            }
            if (uFound == FocDatabase::kNone)
            {
                ForEachChild(uMember, [&](FocDatabase::Object uChild) {
                    uFound = TypeNamed(GalacticTypes::Text(uChild, "Land_Bomber_Type"));
                    return uFound == FocDatabase::kNone;
                });
            }
            if (uFound != FocDatabase::kNone)
            {
                return uFound;
            }
        }
    }
    return FocDatabase::kNone;
}
