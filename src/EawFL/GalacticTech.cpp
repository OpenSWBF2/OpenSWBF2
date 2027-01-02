#include "EawFL/GalacticTech.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Node;
using FocDatabase::Object;
using GalacticSim::HeldType;
using GalacticSim::PlanetName;
using GalacticSim::ValidPlayer;
using GalacticSim::PlayerName;
using GalacticTech::SliceOffer;
using GalacticTech::SliceOption;
using JsMath::Fround;

const unsigned int kMaxCurve = 32;
const unsigned int kRespawnLevels = 5;
const int kEngineLevels = 5;

struct Curve
{
    unsigned int uPoints;
    float afX[kMaxCurve];
    float afY[kMaxCurve];
};

struct Actor
{
    int iOwner;
    Object uType;
    bool bAlive;
};

SliceOffer sakOffers[FocCampaign::kMaxPlayers];

int TechLevel(Object uType)
{
    const double d = JsMath::Trunc((double)FocDatabase::GetFloat(uType, "Tech_Level", 0.0f));
    return d > 2147483647.0 ? 2147483647 : (d < -2147483647.0 ? -2147483647 : (int)d);
}

bool Lockable(Object uType)
{
    return FocDatabase::GetBool(uType, "Build_Initially_Locked", false) &&
           FocDatabase::GetBool(uType, "Build_Can_Be_Unlocked_By_Slicer", false);
}

void NotifyStory(int iPlayer, int iLevel)
{
    GalacticStory::TechChanged(iPlayer, iLevel);
}

unsigned int UnlockPass(int iPlayer, const char* pcWhy)
{
    const int iTech = GalacticSim::Player((unsigned int)iPlayer).iTech;
    unsigned int uAdded = 0;
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        if (!Lockable(uType) || GalacticProduction::Unlocked(iPlayer, uType) || !(TechLevel(uType) < iTech) ||
            !GalacticProduction::IsAffiliated(uType, iPlayer))
        {
            continue;
        }
        GalacticProduction::SetUnlocked(iPlayer, uType, true);
        ++uAdded;
        if (GalacticSim::Verbose())
        {
            EawLog("galactic unlock %s %s tech %d (%s)", PlayerName(iPlayer), FocDatabase::Name(uType),
                   TechLevel(uType), pcWhy);
        }
    }
    return uAdded;
}

Node SlicerAbility(Object uType)
{
    Node uFound = kNone;
    GalacticTypes::ForEachMemberAbility(uType, "Slicer_Ability", false, [&](Node uAbility) {
        if (uFound == kNone)
        {
            uFound = uAbility;
        }
    });
    return uFound;
}

bool ActorOf(unsigned int uHero, Actor* pActor)
{
    if (uHero >= GalacticSim::Objects())
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uHero);
    pActor->iOwner = kObject.iOwner;
    pActor->uType = HeldType(kObject);
    pActor->bAlive = kObject.bAlive;
    return true;
}

bool Playable(int iPlayer)
{
    return ValidPlayer(iPlayer) &&
           FocDatabase::GetBool(GalacticSim::Player((unsigned int)iPlayer).uFaction, "Is_Playable", false);
}

bool InPool(Object uType, int iPlayer)
{
    return Lockable(uType) && FocDatabase::Has(uType, "Slice_Cost_Credits") &&
           GalacticProduction::IsAffiliated(uType, iPlayer) &&
           TechLevel(uType) <= GalacticSim::Player((unsigned int)iPlayer).iTech &&
           !GalacticProduction::Unlocked(iPlayer, uType) && !GalacticProduction::Locked(iPlayer, uType);
}

unsigned int Pool(int iPlayer, Object* auOut, unsigned int uMax, unsigned int* puCut)
{
    unsigned int uFound = 0;
    *puCut = 0;
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        if (!InPool(uType, iPlayer))
        {
            continue;
        }
        if (uFound < uMax)
        {
            auOut[uFound++] = uType;
        }
        else
        {
            ++*puCut;
        }
    }
    return uFound;
}

bool PoolEmpty(int iPlayer)
{
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (InPool(FocDatabase::At(FocDatabase::GameObjects, i), iPlayer))
        {
            return false;
        }
    }
    return true;
}

void ReadCurve(Node uAbility, const char* pcTag, Curve& kCurve)
{
    kCurve.uPoints = 0;
    const char* p = GalacticTypes::NodeValue(uAbility, pcTag);
    float afValues[kMaxCurve * 2];
    unsigned int uValues = 0;
    char acToken[64];
    while (p && (p = FocNumbers::NextToken(p, " ,\t\r\n", acToken, sizeof(acToken))) != 0)
    {
        float f = 0.0f;
        if (!acToken[0] || !FocNumbers::ParseFloat(acToken, &f))
        {
            continue;
        }
        if (uValues >= kMaxCurve * 2)
        {
            EawLog("galactic slice: %s has more than %u points, the rest is cut", pcTag, kMaxCurve);
            break;
        }
        afValues[uValues++] = f;
    }
    unsigned int auOrder[kMaxCurve];
    const unsigned int uPoints = uValues / 2;
    for (unsigned int i = 0; i < uPoints; ++i)
    {
        auOrder[i] = i;
    }
    std::stable_sort(auOrder, auOrder + uPoints,
                     [&](unsigned int a, unsigned int b) { return afValues[a * 2] < afValues[b * 2]; });
    for (unsigned int i = 0; i < uPoints; ++i)
    {
        kCurve.afX[i] = afValues[auOrder[i] * 2];
        kCurve.afY[i] = afValues[auOrder[i] * 2 + 1];
    }
    kCurve.uPoints = uPoints;
}

float Evaluate(const Curve& kCurve, float fX)
{
    const unsigned int uPoints = kCurve.uPoints;
    if (uPoints < 2 || !(fX >= kCurve.afX[0]) || fX > kCurve.afX[uPoints - 1])
    {
        return 0.0f;
    }
    for (unsigned int i = 1; i < uPoints; ++i)
    {
        if (fX <= kCurve.afX[i])
        {
            const float fSpan = Fround(kCurve.afX[i] - kCurve.afX[i - 1]);
            if (!(fSpan > 0.0f))
            {
                return kCurve.afY[i];
            }
            const float fRise = Fround(kCurve.afY[i] - kCurve.afY[i - 1]);
            const float fRun = Fround(fX - kCurve.afX[i - 1]);
            return Fround(kCurve.afY[i - 1] + Fround(Fround(fRise * fRun) / fSpan));
        }
    }
    return 0.0f;
}

bool Liked(Object uPlanetType, Object uType)
{
    bool bFound = false;
    GalacticTypes::ForEachListItem(uPlanetType, "Planet_Slice_Affinity_Types", [&](const char* pcItem) {
        bFound = GalacticTypes::SameName(pcItem, FocDatabase::Name(uType));
        return !bFound;
    });
    return bFound;
}

bool CanSliceFor(const Actor& kActor, unsigned int uPlanet)
{
    if (!ValidPlayer(kActor.iOwner) || !kActor.bAlive || uPlanet >= GalacticSim::Planets() ||
        SlicerAbility(kActor.uType) == kNone)
    {
        return false;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iOwner = kPlanet.iOwner;
    if (!ValidPlayer(iOwner) || kPlanet.bDestroyed || kPlanet.bBackground || !Playable(iOwner) ||
        !Playable(kActor.iOwner))
    {
        return false;
    }
    if (GalacticTypes::Allied(GalacticSim::Player((unsigned int)kActor.iOwner).uFaction,
                              GalacticSim::Player((unsigned int)iOwner).uFaction))
    {
        return false;
    }
    return !PoolEmpty(kActor.iOwner);
}

unsigned int OptionsFor(const Actor& kActor, unsigned int uPlanet, SliceOption* pOut, unsigned int uMax)
{
    const Node uAbility = SlicerAbility(kActor.uType);
    if (!ValidPlayer(kActor.iOwner) || uPlanet >= GalacticSim::Planets() || uAbility == kNone)
    {
        return 0;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    Curve kCost;
    Curve kBase;
    Curve kDifficulty;
    ReadCurve(uAbility, "Cost_Multiplier_By_Planet_Tech_Availability", kCost);
    ReadCurve(uAbility, "Chance_Modifier_By_Base_Level", kBase);
    ReadCurve(uAbility, "Chance_Modifier_By_Planet_Difficulty", kDifficulty);
    const float fCostAffinity = GalacticTypes::NodeFloat(uAbility, "Cost_Affinity_Modifier", 0.0f);
    const float fChanceAffinity = GalacticTypes::NodeFloat(uAbility, "Chance_Affinity_Modifier", 0.0f);
    const float fAvailability =
        Evaluate(kCost, FocDatabase::GetFloat(kPlanet.uType, "Planet_Tech_Availability_Rating", 0.0f));
    const float fDifficulty =
        Evaluate(kDifficulty, FocDatabase::GetFloat(kPlanet.uType, "Planet_Slice_Difficulty_Rating", 0.0f));
    const float fGround = Evaluate(kBase, (float)GalacticProduction::GroundBaseLevel(uPlanet, -1));
    const float fSpace =
        Evaluate(kBase, (float)(kPlanet.uStation != kNone ? kPlanet.iStationLevel : 0));
    const float fTechPrice = GalacticProduction::TechPriceMultiplier(kActor.iOwner);
    Object auTypes[GalacticTech::kMaxSliceRows];
    unsigned int uCut = 0;
    const unsigned int uMaxTypes = uMax < GalacticTech::kMaxSliceRows ? uMax : GalacticTech::kMaxSliceRows;
    const unsigned int uTypes = Pool(kActor.iOwner, auTypes, uMaxTypes, &uCut);
    if (uCut)
    {
        EawLog("galactic slice: %s has %u more sliceable types than the %u option rows, cut",
               PlayerName(kActor.iOwner), uCut, uMaxTypes);
    }
    unsigned int uRows = 0;
    for (unsigned int i = 0; i < uTypes; ++i)
    {
        const Object uType = auTypes[i];
        const bool bLiked = Liked(kPlanet.uType, uType);
        const float fFactor = Fround(fAvailability + (bLiked ? fCostAffinity : 0.0f));
        const float fPrice = Fround(
            Fround(FocDatabase::GetFloat(uType, "Slice_Cost_Credits", 0.0f) * fFactor) * fTechPrice);
        if (!JsMath::Finite(fPrice))
        {
            EawLog("galactic slice option refused %s at %s: its price is not a finite number", FocDatabase::Name(uType),
                   PlanetName(uPlanet));
            continue;
        }
        float fChance = Fround(1.0f + (GalacticProduction::IsBuiltOnGround(uType) ? fGround : fSpace));
        fChance = Fround(fChance + fDifficulty);
        fChance = Fround(fChance + (bLiked ? fChanceAffinity : 0.0f));
        pOut[uRows].uType = uType;
        pOut[uRows].fCost = fPrice > 0.0f ? fPrice : 0.0f;
        pOut[uRows++].fChance = fChance < 0.0f ? 0.0f : (fChance > 1.0f ? 1.0f : fChance);
    }
    return uRows;
}

float RespawnRoll(int iPlayer, Node uAbility)
{
    float afLo[kRespawnLevels + 1];
    float afHi[kRespawnLevels + 1];
    const unsigned int uLo =
        FocNumbers::ParseFloatList(GalacticTypes::NodeValue(uAbility, "Min_Respawn_Time_Per_Tech_Level"), afLo,
                                   kRespawnLevels + 1);
    const unsigned int uHi =
        FocNumbers::ParseFloatList(GalacticTypes::NodeValue(uAbility, "Max_Respawn_Time_Per_Tech_Level"), afHi,
                                   kRespawnLevels + 1);
    bool bValid = uLo == kRespawnLevels && uHi == kRespawnLevels;
    for (unsigned int i = 0; bValid && i < kRespawnLevels; ++i)
    {
        bValid = afLo[i] >= 0.0f && afLo[i] <= afHi[i] && afHi[i] - afHi[i] == 0.0f;
    }
    const int iTech = GalacticSim::Player((unsigned int)iPlayer).iTech;
    if (!bValid || iTech < 0 || iTech >= (int)kRespawnLevels)
    {
        return 0.0f;
    }
    return GalacticRandom::Float(afLo[iTech], afHi[iTech]);
}

bool Vigilant(unsigned int uPlanet, Object uType)
{
    if (!FocDatabase::GetBool(GalacticSim::Planet(uPlanet).uType, "Planet_Vigilance", false))
    {
        return false;
    }
    bool bGeneric = FocDatabase::GetBool(uType, "Is_Generic_Hero", false);
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
        const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        bGeneric = bGeneric || (uMember != kNone && FocDatabase::GetBool(uMember, "Is_Generic_Hero", false));
        return !bGeneric;
    });
    return bGeneric;
}

int Leave(unsigned int uHero, float fSeconds)
{
    return GalacticAbilities::Consume(uHero, GalacticSim::ObjectAt(uHero).uPlanet, fSeconds)
               ? GalacticHeroes::At(GalacticHeroes::Count() - 1).iDueFrame
               : -1;
}

Object SlicerTypeFor(int iPlayer)
{
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        if (GalacticProduction::IsAffiliated(uType, iPlayer) && SlicerAbility(uType) != kNone)
        {
            return uType;
        }
    }
    return kNone;
}

void LogActor(const Actor& kActor, const char* pcHero)
{
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.bBackground || kPlanet.iOwner == kActor.iOwner)
        {
            continue;
        }
        SliceOption akRows[GalacticTech::kMaxSliceRows];
        const bool bCan = CanSliceFor(kActor, p);
        const unsigned int uRows = OptionsFor(kActor, p, akRows, GalacticTech::kMaxSliceRows);
        char acRows[1024];
        size_t uUsed = 0;
        acRows[0] = 0;
        for (unsigned int i = 0; i < uRows && uUsed < sizeof(acRows); ++i)
        {
            const int iWritten =
                snprintf(acRows + uUsed, sizeof(acRows) - uUsed, " %s %.9g %.9g", FocDatabase::Name(akRows[i].uType),
                         akRows[i].fCost, akRows[i].fChance);
            uUsed += iWritten > 0 ? (size_t)iWritten : 0;
        }
        EawLog("galactic slice %s %s owner %s can=%d options=%u%s", pcHero, PlanetName(p),
               PlayerName(kPlanet.iOwner), bCan ? 1 : 0, uRows, acRows);
    }
}
}

void GalacticTech::Begin()
{
    memset(sakOffers, 0, sizeof(sakOffers));
    const FocCampaign::Start& kStart = GalacticSim::Start();
    for (unsigned int i = 0; i < GalacticSim::Players() && i < kStart.uPlayers; ++i)
    {
        const FocCampaign::Player& kFrom = kStart.akPlayers[i];
        GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer(i);
        kPlayer.iTech = 0;
        kPlayer.iMaxTech = kFrom.iTech > kFrom.iMaxTech ? kFrom.iTech : kFrom.iMaxTech;
        SetTech((int)i, kFrom.iTech, true, false, "start");
        kPlayer.iMaxTech = kFrom.iMaxTech;
    }
}

void GalacticTech::End()
{
    memset(sakOffers, 0, sizeof(sakOffers));
}

void GalacticTech::SetTech(int iPlayer, int iTarget, bool bUnlock, bool bNotify, const char* pcWhy)
{
    if (!ValidPlayer(iPlayer))
    {
        return;
    }
    GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer((unsigned int)iPlayer);
    const int iOld = kPlayer.iTech;
    const int iMax = kPlayer.iMaxTech > 0 ? kPlayer.iMaxTech : 0;
    kPlayer.iTech = iTarget < 0 ? 0 : (iTarget > iMax ? iMax : iTarget);
    if (bNotify)
    {
        NotifyStory(iPlayer, kPlayer.iTech);
    }
    const unsigned int uAdded = bUnlock ? UnlockPass(iPlayer, pcWhy) : 0;
    EawLog("galactic tech %s %d -> %d (%s) unlocked %u", PlayerName(iPlayer), iOld, kPlayer.iTech, pcWhy, uAdded);
    GalacticSim::Emit("tech");
}

bool GalacticTech::Increment(int iPlayer, const char* pcWhy)
{
    if (!ValidPlayer(iPlayer))
    {
        return false;
    }
    const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iPlayer);
    if (kPlayer.iTech >= kPlayer.iMaxTech)
    {
        return false;
    }
    SetTech(iPlayer, kPlayer.iTech + 1, true, true, pcWhy);
    return true;
}

void GalacticTech::IncrementWhenSliced(int iPlayer, const char* pcWhy)
{
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; ValidPlayer(iPlayer) && i < uTypes; ++i)
    {
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        if (Lockable(uType) && TechLevel(uType) <= GalacticSim::Player((unsigned int)iPlayer).iTech &&
            GalacticProduction::IsAffiliated(uType, iPlayer) && !GalacticProduction::Unlocked(iPlayer, uType))
        {
            return;
        }
    }
    Increment(iPlayer, pcWhy);
}

int GalacticTech::Displayed(int iPlayer)
{
    if (!ValidPlayer(iPlayer))
    {
        return 0;
    }
    const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iPlayer);
    return kPlayer.iTech +
           (int)JsMath::Trunc(FocDatabase::GetFloat(kPlayer.uFaction, "Displayed_Tech_Level_Adjustment", 0.0f));
}

int GalacticTech::HighestLevel()
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    int iLevel = kEngineLevels;
    for (unsigned int i = 0; i < kStart.uPlayers; ++i)
    {
        iLevel = kStart.akPlayers[i].iTech > iLevel ? kStart.akPlayers[i].iTech : iLevel;
        iLevel = kStart.akPlayers[i].iMaxTech > iLevel ? kStart.akPlayers[i].iMaxTech : iLevel;
    }
    return iLevel;
}

unsigned int GalacticTech::UnlockedCount(int iPlayer)
{
    unsigned int uCount = 0;
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; ValidPlayer(iPlayer) && i < uTypes; ++i)
    {
        uCount += GalacticProduction::Unlocked(iPlayer, FocDatabase::At(FocDatabase::GameObjects, i)) ? 1 : 0;
    }
    return uCount;
}

bool GalacticTech::CanSlice(unsigned int uHero, unsigned int uPlanet)
{
    Actor kActor;
    return ActorOf(uHero, &kActor) && CanSliceFor(kActor, uPlanet);
}

unsigned int GalacticTech::TypeOptions(int iPlayer, Object uType, unsigned int uPlanet, SliceOption* pOut,
                                       unsigned int uMax)
{
    const Actor kActor = {iPlayer, uType, true};
    return OptionsFor(kActor, uPlanet, pOut, uMax);
}

bool GalacticTech::SliceUsable(const SliceOption& kOption, int iPlayer)
{
    return ValidPlayer(iPlayer) && kOption.fChance > 0.0f &&
           GalacticSim::Player((unsigned int)iPlayer).fCredits >= kOption.fCost;
}

bool GalacticTech::Prepare(int iPlayer, unsigned int uHero, unsigned int uPlanet)
{
    Actor kActor;
    if (!ActorOf(uHero, &kActor) || kActor.iOwner != iPlayer || GalacticSim::ObjectAt(uHero).uPlanet != uPlanet ||
        !CanSliceFor(kActor, uPlanet))
    {
        EawLog("galactic slice refused: player %d hero %u at %s cannot slice", iPlayer, uHero, PlanetName(uPlanet));
        return false;
    }
    while (PoolEmpty(kActor.iOwner))
    {
        if (!Increment(kActor.iOwner, "slice empty pool"))
        {
            EawLog("galactic slice refused: %s has nothing to slice at maximum tech", PlayerName(kActor.iOwner));
            return false;
        }
    }
    SliceOffer& kOffer = sakOffers[kActor.iOwner];
    kOffer.uActor = uHero;
    kOffer.uActorSerial = GalacticSim::ObjectAt(uHero).uSerial;
    kOffer.uPlanet = uPlanet;
    kOffer.uRows = OptionsFor(kActor, uPlanet, kOffer.akRows, kMaxSliceRows);
    kOffer.fRespawn = RespawnRoll(kActor.iOwner, SlicerAbility(kActor.uType));
    kOffer.bOnly = kOffer.uRows == 1;
    kOffer.bOpen = kOffer.uRows > 0;
    if (!GalacticAiData::HumanSeat(kActor.iOwner))
    {
        float afWeights[kMaxSliceRows] = {};
        for (unsigned int r = 0; r < kOffer.uRows; ++r)
        {
            afWeights[r] =
                kOffer.akRows[r].fCost <= GalacticSim::Player((unsigned int)kActor.iOwner).fCredits ? 1.0f : 0.0f;
        }
        const int iChoice = GalacticRandom::Sample(afWeights, kOffer.uRows);
        const bool bDone = iChoice >= 0 && ExecuteSlice(kActor.iOwner, uHero, uPlanet, (unsigned int)iChoice);
        if (iChoice < 0)
        {
            EawLog("galactic slice refused: %s can pay for nothing at %s", PlayerName(kActor.iOwner),
                   PlanetName(uPlanet));
        }
        kOffer.bOpen = false;
        return bDone;
    }
    kOffer.uSerial = GalacticAbilities::NextOffer();
    EawLog("galactic slice open %s hero %u %s rows %u respawn %.9g only %d", PlayerName(kActor.iOwner), uHero,
           PlanetName(uPlanet), kOffer.uRows, kOffer.fRespawn, kOffer.bOnly ? 1 : 0);
    GalacticSim::Emit("slice_open");
    return kOffer.bOpen;
}

const GalacticTech::SliceOffer* GalacticTech::OfferOf(int iPlayer)
{
    return ValidPlayer(iPlayer) && sakOffers[iPlayer].bOpen ? &sakOffers[iPlayer] : 0;
}

void GalacticTech::CloseOffer(int iPlayer)
{
    if (ValidPlayer(iPlayer))
    {
        sakOffers[iPlayer].bOpen = false;
    }
}

bool GalacticTech::ExecuteSlice(int iIssuer, unsigned int uHero, unsigned int uPlanet, unsigned int uOption)
{
    Actor kActor;
    if (!ActorOf(uHero, &kActor) || !ValidPlayer(kActor.iOwner) || kActor.iOwner != iIssuer)
    {
        EawLog("galactic slice refused: player %d hero %u is unknown or not theirs", iIssuer, uHero);
        return false;
    }
    SliceOffer& kOffer = sakOffers[kActor.iOwner];
    if (!kOffer.bOpen || kOffer.uActor != uHero || kOffer.uActorSerial != GalacticSim::ObjectAt(uHero).uSerial ||
        kOffer.uPlanet != uPlanet || uOption >= kOffer.uRows)
    {
        EawLog("galactic slice refused: no open offer for hero %u at %s option %u", uHero, PlanetName(uPlanet),
               uOption);
        return false;
    }
    const SliceOption kRow = kOffer.akRows[uOption];
    const int iPlayer = kActor.iOwner;
    if (!kActor.bAlive || kRow.fCost > GalacticSim::Player((unsigned int)iPlayer).fCredits)
    {
        EawLog("galactic slice refused: %s hero %u %s cost %.9g credits %.9g", PlayerName(iPlayer), uHero,
               kActor.bAlive ? "alive" : "gone", kRow.fCost, GalacticSim::Player((unsigned int)iPlayer).fCredits);
        return false;
    }
    kOffer.bOpen = false;
    if (Vigilant(uPlanet, kActor.uType))
    {
        const int iReturn = Leave(uHero, 0.0f);
        EawLog("galactic slice %s hero %u %s %s vigilance return %d", PlayerName(iPlayer), uHero,
               PlanetName(uPlanet), FocDatabase::Name(kRow.uType), iReturn);
        GalacticSim::Emit("slice");
        return false;
    }
    const bool bSuccess = GalacticRandom::Float(0.0f, 0.999f) < kRow.fChance;
    float fTime = kOffer.fRespawn;
    int iKind = 0;
    if (bSuccess)
    {
        GalacticEconomy::AdjustCredits(iPlayer, -kRow.fCost);
        GalacticProduction::SetUnlocked(iPlayer, kRow.uType, true);
        if (kOffer.bOnly)
        {
            Increment(iPlayer, "slice");
        }
    }
    else
    {
        iKind = GalacticRandom::Integer(1, 3);
        if (iKind == 1)
        {
            fTime = Fround(fTime + fTime);
        }
        else if (iKind == 3)
        {
            GalacticEconomy::AdjustCredits(iPlayer, -kRow.fCost);
        }
    }
    const int iReturn = Leave(uHero, fTime);
    EawLog("galactic slice %s hero %u %s %s %s kind %d credits %.9g return %d", PlayerName(iPlayer), uHero,
           PlanetName(uPlanet), FocDatabase::Name(kRow.uType), bSuccess ? "success" : "failure", iKind,
           GalacticSim::Player((unsigned int)iPlayer).fCredits, iReturn);
    GalacticSim::Emit("slice");
    return bSuccess;
}

void GalacticTech::LogSlices()
{
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        bool bAny = false;
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            Actor kActor;
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (kObject.iOwner != (int)p || !ActorOf(i, &kActor) || SlicerAbility(kActor.uType) == kNone)
            {
                continue;
            }
            bAny = true;
            char acHero[96];
            snprintf(acHero, sizeof(acHero), "%s#%u", FocDatabase::Name(kActor.uType), i);
            LogActor(kActor, acHero);
        }
        const Object uType = bAny ? kNone : SlicerTypeFor((int)p);
        if (uType != kNone)
        {
            const Actor kActor = {(int)p, uType, true};
            LogActor(kActor, FocDatabase::Name(uType));
        }
    }
}
