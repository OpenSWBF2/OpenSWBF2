#include "EawFL/GalacticPolitics.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/GalacticVictory.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticSim::PlanetName;
using GalacticSim::PlayerName;
using GalacticTypes::SameName;
using JsMath::Fround;

const unsigned int kMaxSpecialCategories = 3;
const unsigned int kMaxTransitionCategories = 32;
const float kMinimumTransition = 0.01f;

const char* const kapcBy[] = {"none", "base", "troops", "starbase", "orbit", "residual", "leaning", "neutral",
                              "production"};

float Clamp(float f, float fLo, float fHi)
{
    return f < fLo ? fLo : (f > fHi ? fHi : f);
}

Object Shown(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
}

int StationOwner(const GalacticSim::SimPlanet& kPlanet)
{
    return kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
}

bool AutomaticAbility(FocDatabase::Node uAbility)
{
    const char* const pcEnabled = GalacticTypes::NodeValue(uAbility, "Initially_Enabled");
    const char* const pcStyle = GalacticTypes::NodeValue(uAbility, "Activation_Style");
    return FocNumbers::ParseBool(pcEnabled, true) && !SameName(pcStyle, "Ground_Activated");
}

struct Groups
{
    bool abHave[2];
    float afMax[2];

    void Include(unsigned int uSlot, float fValue)
    {
        if (!abHave[uSlot] || fValue > afMax[uSlot])
        {
            afMax[uSlot] = fValue;
        }
        abHave[uSlot] = true;
    }
};

void CollectChanges(Object uType, bool bFriendly, Groups& kGroups)
{
    const char* const pcTag = bFriendly ? "Political_Control_Bonus_Ability" : "Sabotage_Political_Control_Ability";
    GalacticTypes::ForEachMemberAbility(uType, pcTag, false, [&](FocDatabase::Node uAbility) {
        if (!AutomaticAbility(uAbility))
        {
            return;
        }
        const float fChange = GalacticTypes::NodeFloat(uAbility, "Political_Change", 1.0f);
        if (bFriendly)
        {
            kGroups.Include(0, fChange);
        }
        else
        {
            kGroups.Include(1, -(fChange > 1.0f ? fChange : 1.0f));
        }
    });
}

float FactionMax(Object uPlanetType, Object uFaction)
{
    const unsigned int uCount = FocDatabase::CountValues(uPlanetType, "Planet_Max_Political_Control_For_Faction");
    char acFaction[256];
    char acValue[256];
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const char* p = FocDatabase::Value(uPlanetType, "Planet_Max_Political_Control_For_Faction", i);
        p = FocNumbers::NextToken(p, ",", acFaction, sizeof(acFaction));
        char acTrimmed[256];
        FocNumbers::Trim(acFaction, acTrimmed, sizeof(acTrimmed));
        if (!p || !SameName(acTrimmed, FocDatabase::Name(uFaction)))
        {
            continue;
        }
        if (!FocNumbers::NextToken(p, ",", acValue, sizeof(acValue)))
        {
            return 0.0f;
        }
        return (float)atoi(acValue);
    }
    return 5.0f;
}

int FactionPlayer(const char* pcFaction)
{
    char acName[256];
    FocNumbers::Trim(pcFaction, acName, sizeof(acName));
    if (!acName[0])
    {
        return -1;
    }
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (SameName(FocDatabase::Name(GalacticSim::Player(i).uFaction), acName))
        {
            return (int)i;
        }
    }
    return -1;
}

float Leaning(Object uPlanetType)
{
    return Clamp(FocDatabase::GetFloat(uPlanetType, "Political_Control", 0.0f), 0.0f, 5.0f);
}

int OrbitOwner(unsigned int uPlanet, unsigned int uFleet)
{
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int u = GalacticFleets::First(uFleet); u < uObjects; u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.iOwner >= 0 &&
            !GalacticProduction::IsStealth(Shown(kObject)))
        {
            return kObject.iOwner;
        }
    }
    return -1;
}

int ControllingFleet(unsigned int uPlanet, const unsigned int* auFleets, unsigned int uFleets)
{
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        if (OrbitOwner(uPlanet, auFleets[f]) >= 0)
        {
            return (int)f;
        }
    }
    return -1;
}

struct Category
{
    int iCategory;
    float fValue;
};

struct Transition
{
    Category akCategories[kMaxTransitionCategories];
    unsigned int uCategories;
    bool bProtected;

    void Include(int iCategory, float fValue)
    {
        for (unsigned int i = 0; i < uCategories; ++i)
        {
            if (akCategories[i].iCategory == iCategory)
            {
                akCategories[i].fValue = fValue < akCategories[i].fValue ? fValue : akCategories[i].fValue;
                return;
            }
        }
        if (uCategories == kMaxTransitionCategories)
        {
            EawLog("galactic politics: more than %u transition categories, category %d is not used",
                   kMaxTransitionCategories, iCategory);
            return;
        }
        akCategories[uCategories].iCategory = iCategory;
        akCategories[uCategories].fValue = fValue;
        ++uCategories;
    }
};

void TransitionSources(Object uType, Transition& kTransition)
{
    GalacticTypes::ForEachMemberAbility(uType, "Political_Control_Protection_Ability", true,
                                        [&](FocDatabase::Node uAbility) {
                                            kTransition.bProtected =
                                                kTransition.bProtected || AutomaticAbility(uAbility);
                                        });
    GalacticTypes::ForEachMemberAbility(uType, "Political_Transition_Bonus_Ability", true,
                                        [&](FocDatabase::Node uAbility) {
                                            if (!AutomaticAbility(uAbility))
                                            {
                                                return;
                                            }
                                            float fValue =
                                                GalacticTypes::NodeFloat(uAbility, "Time_Reduction_Percentage", 0.0f);
                                            fValue = fValue >= 0.0f && fValue < 1.0f ? fValue : 0.0f;
                                            const float fCategory =
                                                GalacticTypes::NodeFloat(uAbility, "Stacking_Category", 0.0f);
                                            const int iCategory = JsMath::ClampedInt(fCategory);
                                            kTransition.Include((double)iCategory == fCategory ? iCategory : 0,
                                                                fValue);
                                        });
}

bool Alignment(unsigned int uPlanet, int iPlayer, float* pfMultiplier)
{
    if (iPlayer < 0)
    {
        return false;
    }
    const Object uFaction = GalacticSim::Player((unsigned int)iPlayer).uFaction;
    if (FocDatabase::GetBool(uFaction, "Is_Neutral", false))
    {
        return false;
    }
    const Object uType = GalacticSim::Planet(uPlanet).uType;
    char acFaction[64];
    char acPlanet[64];
    FocNumbers::Trim(GalacticTypes::Text(uFaction, "Force_Alignment"), acFaction, sizeof(acFaction));
    FocNumbers::Trim(GalacticTypes::Text(uType, "The_Force"), acPlanet, sizeof(acPlanet));
    const bool bLike = acFaction[0] && SameName(acFaction, acPlanet);
    const GalacticSim::Constants& kConstants = GalacticSim::TheConstants();
    const float fEffect = Fround(FocDatabase::GetFloat(uType, "Force_Strength", 0.0f) *
                                 (bLike ? kConstants.fTransitionBonus : kConstants.fTransitionPenalty));
    if (!(fEffect > 0.0f))
    {
        return false;
    }
    *pfMultiplier = Fround(bLike ? 1.0f - fEffect : 1.0f + fEffect);
    return true;
}

float Delta(float fRate)
{
    const float fDenominator =
        Fround(Fround(GalacticSim::TheConstants().fChangeSeconds * fRate) * (float)GalacticClock::kLogicFps);
    if (!(fDenominator > 0.0f) || fDenominator - fDenominator != 0.0f)
    {
        return 1.0f;
    }
    const float fDelta = Fround(1.0f / fDenominator);
    return fDelta > 0.0f ? fDelta : 1.0f;
}

void Step(unsigned int uPlanet)
{
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    const float fFrom = kPlanet.fControl;
    const float fDelta = Delta(kPlanet.fRate);
    if (kPlanet.iOwner == kPlanet.iControlPlayer)
    {
        if (kPlanet.fControl < kPlanet.fGoal)
        {
            const float fDistance = Fround(kPlanet.fGoal - kPlanet.fControl);
            kPlanet.fControl = Fround(kPlanet.fControl + (fDelta < fDistance ? fDelta : fDistance));
        }
        else if (kPlanet.fControl > kPlanet.fGoal)
        {
            const float fDistance = Fround(kPlanet.fControl - kPlanet.fGoal);
            kPlanet.fControl = Fround(kPlanet.fControl - (fDelta < fDistance ? fDelta : fDistance));
        }
    }
    else
    {
        kPlanet.fControl = Fround(kPlanet.fControl - (fDelta < kPlanet.fControl ? fDelta : kPlanet.fControl));
        if (kPlanet.fControl == 0.0f)
        {
            kPlanet.iOwner = kPlanet.iControlPlayer;
        }
    }
    if (kPlanet.fControl != fFrom && GalacticSim::Verbose())
    {
        EawLog("galactic control %u %u %s %s %.9g -> %.9g goal %.9g rate %.9g step %.9g", GalacticClock::SyncFrame(),
               GalacticClock::ModeFrame(), PlanetName(uPlanet), PlayerName(kPlanet.iOwner), fFrom, kPlanet.fControl,
               kPlanet.fGoal, kPlanet.fRate, fDelta);
    }
}

bool VictoryTests(unsigned int uPlanet)
{
    return GalacticVictory::OwnerChanged(uPlanet);
}

void CorruptionTransitions(unsigned int uPlanet, int iOldOwner, int iNewOwner)
{
    GalacticCorruption::CaptureCorruption(uPlanet, iOldOwner, iNewOwner);
}

unsigned int TypeSlot(unsigned int uPlanet)
{
    const Object uType = GalacticSim::Planet(uPlanet).uType;
    for (unsigned int i = 0; i < uPlanet; ++i)
    {
        if (GalacticSim::Planet(i).uType == uType)
        {
            return i;
        }
    }
    return uPlanet;
}

int CaptureBonus(unsigned int uPlanet, int iPlayer)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (iPlayer < 0 || kPlanet.bDestroyed ||
        !FocDatabase::GetBool(GalacticSim::Player((unsigned int)iPlayer).uFaction, "Is_Playable", false))
    {
        return -1;
    }
    GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer((unsigned int)iPlayer);
    const unsigned int uSlot = TypeSlot(uPlanet);
    if (kPlayer.abCaptured[uSlot])
    {
        EawLog("galactic capture %s %s: this planet type was captured before, no bonus", PlanetName(uPlanet),
               PlayerName(iPlayer));
        return -1;
    }
    kPlayer.abCaptured[uSlot] = true;
    const double dBonus = JsMath::Trunc(FocDatabase::GetFloat(kPlanet.uType, "Planet_Capture_Bonus_Reward", 0.0f));
    if (dBonus != 0.0)
    {
        GalacticEconomy::AdjustCredits(iPlayer, (float)dBonus);
    }
    EawLog("galactic capture %s %s bonus %.9g credits %.9g", PlanetName(uPlanet), PlayerName(iPlayer), dBonus,
           kPlayer.fCredits);
    return (int)dBonus;
}

void Commit(unsigned int uPlanet, int iOldOwner, float fBefore, bool bStop)
{
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    const bool bOwnerChanged = kPlanet.iOwner != iOldOwner;
    if (bOwnerChanged)
    {
        if (!VictoryTests(uPlanet))
        {
            EawLog("galactic event story_political_control %s owner %s control %d", PlanetName(uPlanet),
                   PlayerName(kPlanet.iOwner), (int)kPlanet.fControl);
        }
        GalacticSim::ClearLayout(uPlanet);
        GalacticEconomy::Rebind(uPlanet, iOldOwner, kPlanet.iOwner);
        GalacticEconomy::RefreshCaps();
        GalacticProduction::RefreshTechPrice(uPlanet, true, false);
        GalacticFog::OwnerChanged(uPlanet, iOldOwner, kPlanet.iOwner);
        EawLog("galactic event story_conquer %s owner %s", PlanetName(uPlanet), PlayerName(kPlanet.iOwner));
        GalacticStory::Conquered(uPlanet);
        GalacticSim::OwnerChanged();
        EawLog("galactic owner %s %s -> %s sync %u mode %u", PlanetName(uPlanet), PlayerName(iOldOwner),
               PlayerName(kPlanet.iOwner), GalacticClock::SyncFrame(), GalacticClock::ModeFrame());
    }
    if (bStop)
    {
        EawLog("galactic control below 1 %u %u %s %.9g -> %.9g, both queues stop", GalacticClock::SyncFrame(),
               GalacticClock::ModeFrame(), PlanetName(uPlanet), fBefore, kPlanet.fControl);
        GalacticProduction::StopQueues(uPlanet);
    }
    if (bOwnerChanged)
    {
        CorruptionTransitions(uPlanet, iOldOwner, kPlanet.iOwner);
        GalacticScoring::PlanetFactionChange(uPlanet, kPlanet.iOwner, iOldOwner);
        GalacticSim::Notice kNotice = {};
        kNotice.uKind = GalacticSim::kNoticeOwner;
        kNotice.uPlanet = uPlanet;
        kNotice.iFrom = iOldOwner;
        kNotice.iTo = kPlanet.iOwner;
        kNotice.iBonus = CaptureBonus(uPlanet, kPlanet.iOwner);
        GalacticSim::Notify(kNotice);
        GalacticSim::Emit("owner");
    }
}
}

const char* GalacticPolitics::ByName(unsigned int uBy)
{
    return uBy < sizeof(kapcBy) / sizeof(kapcBy[0]) ? kapcBy[uBy] : "?";
}

int GalacticPolitics::Controller(unsigned int uPlanet, unsigned int* puBy)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const unsigned int uObjects = GalacticSim::Objects();
    if (kPlanet.iBaseOwner >= 0)
    {
        *puBy = FocCampaign::kByBase;
        return kPlanet.iBaseOwner;
    }
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceGarrison &&
            kObject.iOwner >= 0)
        {
            *puBy = FocCampaign::kByTroops;
            return kObject.iOwner;
        }
    }
    if (kPlanet.uStation != kNone && kPlanet.iStationLevel > 0 && StationOwner(kPlanet) >= 0)
    {
        *puBy = FocCampaign::kByStarbase;
        return StationOwner(kPlanet);
    }
    const GalacticProduction::Domain aeQueues[] = {GalacticProduction::kGround, GalacticProduction::kSpace};
    for (unsigned int d = 0; d < 2; ++d)
    {
        unsigned int uCount = 0;
        const GalacticProduction::Entry* const pQueue = GalacticProduction::Queue(uPlanet, aeQueues[d], &uCount);
        if (pQueue && uCount && pQueue[0].iPlayer >= 0)
        {
            *puBy = FocCampaign::kByProduction;
            return pQueue[0].iPlayer;
        }
    }
    if (kPlanet.bDestroyed || !FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true))
    {
        static unsigned int auFleets[GalacticFleets::kMaxFleets];
        const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, auFleets, GalacticFleets::kMaxFleets);
        const int iFirst = ControllingFleet(uPlanet, auFleets, uFleets);
        if (iFirst >= 0)
        {
            *puBy = FocCampaign::kByOrbit;
            return OrbitOwner(uPlanet, auFleets[iFirst]);
        }
    }
    if (!kPlanet.bDestroyed && kPlanet.iOwner >= 0 &&
        FocDatabase::GetBool(kPlanet.uType, "Planet_Retains_Residual_Influence", true))
    {
        *puBy = FocCampaign::kByResidual;
        return kPlanet.iOwner;
    }
    const int iLeaning = FactionPlayer(GalacticTypes::Text(kPlanet.uType, "Political_Faction"));
    if (Leaning(kPlanet.uType) > 0.0f && iLeaning >= 0)
    {
        *puBy = FocCampaign::kByLeaning;
        return iLeaning;
    }
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (FocDatabase::GetBool(GalacticSim::Player(i).uFaction, "Is_Neutral", false))
        {
            *puBy = FocCampaign::kByNeutral;
            return (int)i;
        }
    }
    *puBy = FocCampaign::kByNone;
    return -1;
}

float GalacticPolitics::Goal(unsigned int uPlanet, int iController, unsigned int uBy, bool bTrade)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (iController < 0)
    {
        return 0.0f;
    }
    const Object uOwner = GalacticSim::Player((unsigned int)iController).uFaction;
    const bool bHeld = uBy != FocCampaign::kByLeaning && uBy != FocCampaign::kByNeutral && uBy != FocCampaign::kByNone;
    const float fTop = GalacticSim::TheConstants().fMaxControl;
    float fSum = 0.0f;
    const float fLeaning = Leaning(kPlanet.uType);
    if (fLeaning > 0.0f)
    {
        const int iLeaning = FactionPlayer(GalacticTypes::Text(kPlanet.uType, "Political_Faction"));
        const bool bOpposed = iLeaning >= 0 && GalacticSim::Player((unsigned int)iLeaning).uFaction != uOwner;
        fSum += iLeaning < 0 ? 0.0f : (bOpposed ? -fLeaning : fLeaning);
    }

    float fShips = 0.0f;
    unsigned int uBases = 0;
    bool bTroops = false;
    Groups kGroups = {};
    const unsigned int uObjects = GalacticSim::Objects();
    const bool bWalked = uBy == FocCampaign::kByBase || uBy == FocCampaign::kByTroops ||
                         uBy == FocCampaign::kByStarbase || uBy == FocCampaign::kByProduction;
    static unsigned int auOrbit[GalacticFleets::kMaxFleets];
    static bool abCounted[GalacticFleets::kMaxFleets];
    if (uBy == FocCampaign::kByOrbit)
    {
        memset(abCounted, 0, sizeof(abCounted));
        const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, auOrbit, GalacticFleets::kMaxFleets);
        const int iFirst = ControllingFleet(uPlanet, auOrbit, uFleets);
        for (unsigned int f = iFirst < 0 ? uFleets : (unsigned int)iFirst; f < uFleets; ++f)
        {
            if (auOrbit[f] < GalacticFleets::kMaxFleets)
            {
                abCounted[auOrbit[f]] = true;
            }
        }
    }
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.uPlanet != uPlanet || !kObject.bAlive)
        {
            continue;
        }
        const bool bMine = kObject.iOwner == iController;
        switch (kObject.uKind)
        {
        case FocCampaign::kForceFleet:
        {
            const float fValue =
                (float)JsMath::ClampedInt(FocDatabase::GetFloat(Shown(kObject), "Political_Control", 0.0f));
            const bool bCounted =
                bWalked || (uBy == FocCampaign::kByOrbit && kObject.uFleet < GalacticFleets::kMaxFleets &&
                            abCounted[kObject.uFleet]);
            fShips += bCounted && bMine ? fValue : -fValue;
            CollectChanges(Shown(kObject), bMine, kGroups);
            break;
        }
        case FocCampaign::kForceGarrison:
            bTroops = true;
            CollectChanges(Shown(kObject), bMine, kGroups);
            break;
        case FocCampaign::kForceGroundStructure:
            ++uBases;
            break;
        default:
            break;
        }
    }
    float fLevel = (float)(uBases < 5 ? uBases : 5);
    const float afLevels[] = {
        bTroops ? 1.0f : 0.0f,
        kPlanet.uStation != kNone ? (float)kPlanet.iStationLevel : 0.0f,
        uBy == FocCampaign::kByOrbit ? 1.0f : 0.0f,
        fShips > 0.0f ? 1.0f : 0.0f,
        uBy == FocCampaign::kByResidual ? 1.0f : 0.0f,
    };
    for (unsigned int i = 0; i < sizeof(afLevels) / sizeof(afLevels[0]); ++i)
    {
        fLevel = afLevels[i] > fLevel ? afLevels[i] : fLevel;
    }
    fSum += fLevel + (fShips < 0.0f ? -1.0f : 0.0f);

    unsigned int uSpecial = 0;
    const unsigned int auStructures[] = {FocCampaign::kForceGroundStructure, FocCampaign::kForceOrbitalStructure};
    for (unsigned int k = 0; k < 2 && uSpecial < kMaxSpecialCategories; ++k)
    {
        for (unsigned int i = 0; i < uObjects && uSpecial < kMaxSpecialCategories; ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (kObject.uPlanet != uPlanet || !kObject.bAlive || kObject.uKind != auStructures[k])
            {
                continue;
            }
            const float fValue =
                (float)JsMath::ClampedInt(FocDatabase::GetFloat(kObject.uType, "Political_Control", 0.0f));
            if (fValue != 0.0f)
            {
                fSum += fValue;
                ++uSpecial;
            }
        }
    }

    if (bTrade)
    {
        const FocCampaign::Start& kStart = GalacticSim::Start();
        for (unsigned int r = 0; r < kStart.uRoutes; ++r)
        {
            const FocCampaign::Route& kRoute = kStart.akRoutes[r];
            if (kRoute.uA != uPlanet && kRoute.uB != uPlanet)
            {
                continue;
            }
            const float fGain = FocDatabase::GetFloat(kRoute.uType, "Political_Control_Gain", 0.0f);
            const GalacticSim::SimPlanet& kOther = GalacticSim::Planet(kRoute.uA == uPlanet ? kRoute.uB : kRoute.uA);
            if (fGain != 0.0f && kPlanet.fControl >= 1.0f && kOther.fControl >= 1.0f && kOther.iOwner >= 0 &&
                GalacticTypes::Allied(GalacticSim::Player((unsigned int)kOther.iOwner).uFaction, uOwner))
            {
                fSum += fGain;
            }
        }
    }
    for (unsigned int g = 0; g < 2; ++g)
    {
        fSum += kGroups.abHave[g] ? kGroups.afMax[g] : 0.0f;
    }
    const float fFloor = bHeld ? 1.0f : 0.0f;
    float fCeiling = bHeld ? FactionMax(kPlanet.uType, uOwner) : 5.0f;
    if (fCeiling < fFloor)
    {
        fCeiling = 5.0f;
    }
    const float fTarget = Clamp(fSum, fFloor, fCeiling);
    return Fround(fTarget < fTop ? fTarget : fTop);
}

float GalacticPolitics::Rate(unsigned int uPlanet, bool* pbProtected)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    Transition kTransition = {};
    if (kPlanet.bAlignment)
    {
        kTransition.Include(-1, kPlanet.fAlignment);
    }
    const int iTarget = kPlanet.iControlPlayer;
    if (!kPlanet.bDestroyed && iTarget >= 0)
    {
        const unsigned int uObjects = GalacticSim::Objects();
        for (unsigned int i = 0; i < uObjects; ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.iOwner == iTarget)
            {
                TransitionSources(Shown(kObject), kTransition);
            }
        }
        if (kPlanet.uStation != kNone && kPlanet.iStationLevel > 0 && StationOwner(kPlanet) == iTarget)
        {
            TransitionSources(kPlanet.uStation, kTransition);
        }
    }
    std::stable_sort(kTransition.akCategories, kTransition.akCategories + kTransition.uCategories,
                     [](const Category& kA, const Category& kB) { return kA.iCategory < kB.iCategory; });
    float fRate = 1.0f;
    for (unsigned int i = 0; i < kTransition.uCategories; ++i)
    {
        fRate = Fround(fRate * kTransition.akCategories[i].fValue);
    }
    *pbProtected = kTransition.bProtected;
    return fRate > kMinimumTransition ? fRate : Fround(kMinimumTransition);
}

void GalacticPolitics::Service(unsigned int uPlanet)
{
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    if (kPlanet.bBackground)
    {
        return;
    }
    unsigned int uBy = FocCampaign::kByNone;
    const int iController = Controller(uPlanet, &uBy);
    const float fGoal = Goal(uPlanet, iController, uBy, true);
    const float fBefore = kPlanet.fControl;
    const int iOldOwner = kPlanet.iOwner;
    const bool bDegrading = iController != kPlanet.iOwner || fGoal < kPlanet.fControl;
    if (kPlanet.iControlPlayer != iController || kPlanet.fGoal != fGoal)
    {
        if (!bDegrading)
        {
            float fAlignment = 1.0f;
            kPlanet.bAlignment = Alignment(uPlanet, iController, &fAlignment);
            kPlanet.fAlignment = kPlanet.bAlignment ? fAlignment : 0.0f;
        }
        const int iPrior = kPlanet.iControlPlayer;
        EawLog("galactic goal %u %u %s %s %.9g -> %s %.9g by %s alignment %.9g", GalacticClock::SyncFrame(),
               GalacticClock::ModeFrame(), PlanetName(uPlanet), PlayerName(iPrior), kPlanet.fGoal,
               PlayerName(iController), fGoal, ByName(uBy), kPlanet.bAlignment ? kPlanet.fAlignment : 1.0f);
        kPlanet.iControlPlayer = iController;
        kPlanet.fGoal = fGoal;
        if (iController != iPrior)
        {
            EawLog("galactic control reset %u %u %s %s %.9g -> %s 0", GalacticClock::SyncFrame(),
                   GalacticClock::ModeFrame(), PlanetName(uPlanet), PlayerName(kPlanet.iOwner), kPlanet.fControl,
                   PlayerName(iController));
            kPlanet.iOwner = iController;
            kPlanet.fControl = 0.0f;
        }
    }
    bool bProtected = false;
    kPlanet.fRate = Rate(uPlanet, &bProtected);
    if (!bDegrading || !bProtected)
    {
        Step(uPlanet);
    }
    Commit(uPlanet, iOldOwner, fBefore, fBefore >= 1.0f && kPlanet.fControl < 1.0f);
}

void GalacticPolitics::ForceOwner(unsigned int uPlanet, int iOwner, float fControl)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        return;
    }
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    const int iOldOwner = kPlanet.iOwner;
    const float fBefore = kPlanet.fControl;
    if (kPlanet.iOwner == iOwner && kPlanet.iControlPlayer == iOwner && kPlanet.fControl == fControl)
    {
        return;
    }
    EawLog("galactic control forced %u %u %s %s %.9g -> %s %.9g", GalacticClock::SyncFrame(),
           GalacticClock::ModeFrame(), PlanetName(uPlanet), PlayerName(iOldOwner), fBefore, PlayerName(iOwner),
           fControl);
    kPlanet.iOwner = iOwner;
    kPlanet.iControlPlayer = iOwner;
    kPlanet.fControl = fControl;
    kPlanet.fGoal = fControl;
    Commit(uPlanet, iOldOwner, fBefore, fBefore >= 1.0f);
}

int GalacticPolitics::NeutralPlayer()
{
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (FocDatabase::GetBool(GalacticSim::Player(i).uFaction, "Is_Neutral", false))
        {
            return (int)i;
        }
    }
    return -1;
}

unsigned int GalacticPolitics::Captured(int iPlayer)
{
    if (iPlayer < 0 || (unsigned int)iPlayer >= GalacticSim::Players())
    {
        return 0;
    }
    const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iPlayer);
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        uCount += kPlayer.abCaptured[i] ? 1 : 0;
    }
    return uCount;
}
