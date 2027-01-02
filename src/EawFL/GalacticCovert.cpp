#include "EawFL/GalacticCovert.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticSim::FactionOf;
using GalacticSim::HeldType;
using GalacticSim::Live;
using GalacticSim::PlanetName;
using GalacticSim::ValidPlayer;
using GalacticSim::PlayerName;

struct State
{
    GalacticCovert::SabotageOffer akOffers[FocCampaign::kMaxPlayers];
    unsigned int auSabotaged[FocCampaign::kMaxPlanets];
    bool abTutorial[FocCampaign::kMaxPlayers];
    GalacticCovert::Result akResults[GalacticCovert::kMaxResults];
    unsigned int uResults;
    GalacticCovert::NeutralizeOffer akNeutralize[FocCampaign::kMaxPlayers];
    GalacticCovert::Neutralization akHistory[GalacticCovert::kMaxNeutralizations];
    unsigned int uHistory;
    GalacticCovert::HackOffer akHack[FocCampaign::kMaxPlayers];
    unsigned int auOrbit[GalacticFleets::kMaxFleets];
    unsigned int auLoss[GalacticSim::kMaxObjects];
};

const float kfHackRemovalSeconds = 5.0f;
const unsigned int kMaxCurve = 16;
const unsigned int kMaxCategories = 16;

struct Curve
{
    float afX[kMaxCurve];
    float afY[kMaxCurve];
    unsigned int uPoints;
};

State* spState = 0;

int TargetPlayer(unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    return kPlanet.iControlPlayer >= 0 ? kPlanet.iControlPlayer : kPlanet.iOwner;
}

bool Opposing(int iActor, int iTarget)
{
    return iTarget < 0 || (iTarget != iActor && !GalacticTypes::Allied(FactionOf(iActor), FactionOf(iTarget)));
}

bool InTransport(const GalacticSim::SimObject& kObject)
{
    return kObject.uFleet != GalacticFleets::kNoFleet && kObject.uCarries != kNone && kObject.uCarries != kObject.uType;
}

bool GenericHero(Object uType)
{
    bool bGeneric = uType != kNone && FocDatabase::GetBool(uType, "Is_Generic_Hero", false);
    if (!bGeneric && uType != kNone)
    {
        GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
            const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
            bGeneric = uMember != kNone && FocDatabase::GetBool(uMember, "Is_Generic_Hero", false);
            return !bGeneric;
        });
    }
    return bGeneric;
}

bool Captures(const GalacticSim::SimObject& kActor, unsigned int uPlanet)
{
    return FocDatabase::GetBool(GalacticSim::Planet(uPlanet).uType, "Planet_Auto_Capture_Minor_Heroes", false) &&
           GenericHero(HeldType(kActor));
}

bool Structure(const GalacticSim::SimObject& kObject, unsigned int uPlanet, unsigned int uKind)
{
    return kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == uKind;
}

bool AnyStructure(unsigned int uPlanet)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt(i);
        if (Structure(k, uPlanet, FocCampaign::kForceGroundStructure) ||
            Structure(k, uPlanet, FocCampaign::kForceOrbitalStructure))
        {
            return true;
        }
    }
    return false;
}

bool Reject(int iSender, unsigned int uActor, unsigned int uPlanet, const char* pcWhat, const char* pcWhy)
{
    EawLog("galactic covert refused %s %s actor %u at %s: %s", pcWhat, PlayerName(iSender), uActor,
           uPlanet < GalacticSim::Planets() ? PlanetName(uPlanet) : "?", pcWhy);
    return false;
}

float Price(float fBase, float fFactor, unsigned int uCount)
{
    const double d = floor((double)fBase * pow((double)fFactor, (double)uCount) + 0.5);
    return JsMath::Fround(d);
}

void Capture(int iSender, unsigned int uActor, unsigned int uPlanet, unsigned int uCode)
{
    const Object uType = HeldType(GalacticSim::ObjectAt(uActor));
    GalacticAbilities::Consume(uActor, uPlanet);
    GalacticCovert::Note(uCode, iSender, uActor, uType, uPlanet, kNone, 0.0f, 0.0f, 0, "captured");
    EawLog("galactic covert %s captured %s actor %u %s at %s", GalacticAbilities::CodeName(uCode), PlayerName(iSender),
           uActor, FocDatabase::Name(uType), PlanetName(uPlanet));
    GalacticSim::Emit("ability");
}

void LogOffer(const GalacticCovert::SabotageOffer& kOffer, int iPlayer)
{
    char acRows[1024];
    acRows[0] = 0;
    size_t uUsed = 0;
    for (unsigned int r = 0; r < kOffer.uRows && uUsed + 1 < sizeof(acRows); ++r)
    {
        const GalacticCovert::SabotageRow& k = kOffer.akRows[r];
        const int iWrote = snprintf(acRows + uUsed, sizeof(acRows) - uUsed, " [%u %u %s %.9g base %.9g]", r, k.uObject,
                                    FocDatabase::Name(k.uType), k.fPrice, k.fBase);
        uUsed = iWrote < 0 ? sizeof(acRows) - 1 : (uUsed + (size_t)iWrote < sizeof(acRows) ? uUsed + (size_t)iWrote
                                                                                             : sizeof(acRows) - 1);
    }
    EawLog("galactic sabotage offer %u %s actor %u %s at %s history %u tutorial %d rows %u:%s", kOffer.uSerial,
           PlayerName(iPlayer), kOffer.uActor, FocDatabase::Name(kOffer.uActorType), PlanetName(kOffer.uPlanet),
           spState->auSabotaged[kOffer.uPlanet], spState->abTutorial[iPlayer] ? 1 : 0, kOffer.uRows, acRows);
}

bool Yes(const char* pcValue)
{
    char acValue[16];
    FocNumbers::Trim(pcValue ? pcValue : "", acValue, sizeof(acValue));
    return GalacticTypes::SameName(acValue, "yes") || GalacticTypes::SameName(acValue, "true") ||
           GalacticTypes::SameName(acValue, "1");
}

bool Flag(Object uType, const char* pcTag)
{
    return uType != kNone && FocDatabase::GetBool(uType, pcTag, false);
}

bool MemberFlag(Object uType, const char* pcTag)
{
    bool bFound = Flag(uType, pcTag);
    const auto fnMember = [&](const char* pcName) {
        bFound = Flag(FocDatabase::Find(FocDatabase::GameObjects, pcName), pcTag);
        return !bFound;
    };
    if (!bFound && uType != kNone)
    {
        GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    }
    if (!bFound && uType != kNone)
    {
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    }
    return bFound;
}

float Cost(Object uType)
{
    return uType != kNone ? FocDatabase::GetFloat(uType, "Neutralization_Cost", 0.0f) : 0.0f;
}

bool NeutralizeHero(Object uType)
{
    return uType != kNone && (Flag(uType, "Is_Named_Hero") || Cost(uType) != 0.0f || GalacticAbilities::HasProfile(uType));
}

bool HasMembers(Object uType)
{
    return FocDatabase::CountValues(uType, "Company_Units") != 0 || FocDatabase::CountValues(uType, "Squadron_Units") != 0;
}

Object FirstHero(Object uGroup)
{
    Object uFound = kNone;
    const auto fnMember = [&](const char* pcName) {
        const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        uFound = NeutralizeHero(uMember) ? uMember : kNone;
        return uFound == kNone;
    };
    GalacticTypes::ForEachListItem(uGroup, "Company_Units", fnMember);
    if (uFound == kNone)
    {
        GalacticTypes::ForEachListItem(uGroup, "Squadron_Units", fnMember);
    }
    return uFound;
}

Object VictimType(Object uHeld)
{
    if (HasMembers(uHeld))
    {
        return FirstHero(uHeld);
    }
    return NeutralizeHero(uHeld) ? uHeld : kNone;
}

Object CompanyOf(const GalacticSim::SimObject& kObject, Object uVictim)
{
    return kObject.uCarries != kNone && kObject.uCarries != kObject.uType ? kObject.uCarries : uVictim;
}

bool Allies(int iA, int iB)
{
    return iA == iB || (iA >= 0 && iB >= 0 && GalacticTypes::Allied(FactionOf(iA), FactionOf(iB)));
}

void ReadCurve(FocDatabase::Node uNode, const char* pcTag, Curve* pOut)
{
    float af[kMaxCurve * 2];
    const unsigned int uValues = FocNumbers::ParseFloatList(GalacticTypes::NodeValue(uNode, pcTag), af, kMaxCurve * 2);
    pOut->uPoints = 0;
    for (unsigned int i = 0; i + 1 < uValues; i += 2)
    {
        unsigned int uAt = pOut->uPoints++;
        while (uAt > 0 && pOut->afX[uAt - 1] > af[i])
        {
            pOut->afX[uAt] = pOut->afX[uAt - 1];
            pOut->afY[uAt] = pOut->afY[uAt - 1];
            --uAt;
        }
        pOut->afX[uAt] = af[i];
        pOut->afY[uAt] = af[i + 1];
    }
}

double CurveAt(const Curve& kCurve, double dX)
{
    if (kCurve.uPoints < 2 || !(dX >= kCurve.afX[0]) || !(dX <= kCurve.afX[kCurve.uPoints - 1]))
    {
        return 0.0;
    }
    unsigned int u = 0;
    while (kCurve.afX[u] < dX)
    {
        ++u;
    }
    if (kCurve.afX[u] == dX)
    {
        return kCurve.afY[u];
    }
    const double dX0 = kCurve.afX[u - 1];
    const double dY0 = kCurve.afY[u - 1];
    return dY0 + (dX - dX0) / ((double)kCurve.afX[u] - dX0) * ((double)kCurve.afY[u] - dY0);
}

bool Absence(FocDatabase::Node uNode, const char* pcTag, float* pfOut)
{
    float af[3] = {0.0f, 0.0f, 0.0f};
    const unsigned int uValues = FocNumbers::ParseFloatList(GalacticTypes::NodeValue(uNode, pcTag), af, 3);
    const float fLow = uValues == 2 ? af[0] : 0.0f;
    const float fHigh = uValues == 2 ? af[1] : 0.0f;
    if (!(fLow > 0.0f) || !(fHigh > 0.0f))
    {
        *pfOut = GalacticHeroes::DefaultSeconds();
        return true;
    }
    if (fLow > fHigh)
    {
        return false;
    }
    *pfOut = GalacticRandom::Float(fLow, fHigh);
    return true;
}

unsigned int HistoryOf(Object uCompany, int iAttacker)
{
    for (unsigned int i = 0; i < spState->uHistory; ++i)
    {
        const GalacticCovert::Neutralization& k = spState->akHistory[i];
        if (k.uCompany == uCompany && k.iAttacker == iAttacker)
        {
            return i;
        }
    }
    return GalacticCovert::kNoTarget;
}

unsigned int HackWeapon(unsigned int uPlanet)
{
    char acName[96];
    FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Hack_Super_Weapon_Required_Type"), acName,
                     sizeof(acName));
    const Object uWeapon = acName[0] ? FocDatabase::Find(FocDatabase::GameObjects, acName) : kNone;
    const unsigned int uFleets =
        uWeapon != kNone ? GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets) : 0;
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        for (unsigned int o = GalacticFleets::At(spState->auOrbit[f]).uHead; o != GalacticFleets::kNoFleet;
             o = GalacticSim::ObjectAt(o).uNextMember)
        {
            if (GalacticSim::ObjectAt(o).bAlive && GalacticSim::ObjectAt(o).uType == uWeapon)
            {
                return o;
            }
        }
    }
    return GalacticCovert::kNoTarget;
}

void DestroyOrbit(unsigned int uPlanet)
{
    const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    unsigned int uLosses = 0;
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        for (unsigned int o = GalacticFleets::At(spState->auOrbit[f]).uHead; o != GalacticFleets::kNoFleet;
             o = GalacticSim::ObjectAt(o).uNextMember)
        {
            if (GalacticSim::ObjectAt(o).bAlive)
            {
                spState->auLoss[uLosses++] = o;
            }
        }
    }
    while (uLosses-- > 0)
    {
        const unsigned int uObject = spState->auLoss[uLosses];
        GalacticAbilities::Consume(uObject, uPlanet, 0.0f, -1,
                                   GalacticAutoResolve::NamedHero(HeldType(GalacticSim::ObjectAt(uObject))));
    }
}

void ClearStation(unsigned int uPlanet)
{
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    if (kPlanet.uStation == kNone && kPlanet.iStationLevel == 0)
    {
        return;
    }
    EawLog("galactic hack station %s level %d cleared", PlanetName(uPlanet), kPlanet.iStationLevel);
    kPlanet.uStation = kNone;
    kPlanet.iStationLevel = 0;
    kPlanet.iStationOwner = -1;
    GalacticSim::OwnerChanged();
}

bool AtPlanet(const GalacticSim::SimObject& kObject, unsigned int uPlanet)
{
    if (!kObject.bAlive)
    {
        return false;
    }
    if (kObject.uFleet == GalacticFleets::kNoFleet)
    {
        return kObject.uPlanet == uPlanet;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(kObject.uFleet);
    return kFleet.bAlive && !kFleet.bOnLeg && kFleet.uPlanet == uPlanet;
}

double Protection(unsigned int uPlanet, unsigned int uSkip)
{
    const char* apcCategory[kMaxCategories];
    double adBest[kMaxCategories];
    unsigned int uCategories = 0;
    for (unsigned int o = 0; o < GalacticSim::Objects(); ++o)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(o);
        if (o == uSkip || !AtPlanet(kObject, uPlanet))
        {
            continue;
        }
        GalacticTypes::ForEachMemberAbility(HeldType(kObject), "Hero_Protection_Ability", true, [&](FocDatabase::Node n) {
            const float fMultiplier = GalacticTypes::NodeFloat(n, "Neutralization_Cost_Multiplier", 1.0f);
            const char* const pcValue = GalacticTypes::NodeValue(n, "Stacking_Category");
            const char* const pcCategory = pcValue ? pcValue : "";
            unsigned int c = 0;
            while (c < uCategories && !GalacticTypes::SameName(apcCategory[c], pcCategory))
            {
                ++c;
            }
            if (c == uCategories)
            {
                if (uCategories >= kMaxCategories)
                {
                    EawLog("galactic neutralize protection refused %s at %s: %u categories are full",
                           FocDatabase::Name(kObject.uType), PlanetName(uPlanet), kMaxCategories);
                    return;
                }
                apcCategory[uCategories] = pcCategory;
                adBest[uCategories++] = fMultiplier;
            }
            else if (fMultiplier > adBest[c])
            {
                adBest[c] = fMultiplier;
            }
        });
    }
    double dProduct = 1.0;
    for (unsigned int c = 0; c < uCategories; ++c)
    {
        dProduct *= adBest[c];
    }
    return dProduct;
}

bool AddRow(GalacticCovert::NeutralizeOffer& kOffer, FocDatabase::Node uAbility, bool bActorNamed, unsigned int uPlanet,
            int iActorOwner, unsigned int uTarget, Object uType, Object uCompany, int iOwner, bool bOrbit, bool bSiphon,
            float fCost, bool bMajorAllowed, bool bMinorAllowed)
{
    float fMine = 0.0f;
    float fTheirs = 0.0f;
    if (!Absence(uAbility, "Owner_Respawn_Time_In_Secs", &fMine) ||
        !Absence(uAbility, "Target_Respawn_Time_In_Secs", &fTheirs))
    {
        EawLog("galactic neutralize refused at %s: the absence range is inverted", PlanetName(uPlanet));
        return false;
    }
    if (kOffer.uRows >= GalacticCovert::kMaxNeutralizeRows)
    {
        EawLog("galactic neutralize row refused %s at %s: the offer of %u rows is full", FocDatabase::Name(uType),
               PlanetName(uPlanet), GalacticCovert::kMaxNeutralizeRows);
        return true;
    }
    const bool bNamed = Flag(uType, "Is_Named_Hero");
    const bool bGeneric = Flag(uType, "Is_Generic_Hero");
    const double dMod = bNamed ? GalacticTypes::NodeFloat(uAbility, "General_Major_Hero_Cost_Mod", 1.0f)
                        : bGeneric ? GalacticTypes::NodeFloat(uAbility, "General_Minor_Hero_Cost_Mod", 1.0f)
                                   : 1.0;
    const double dBase = (double)fCost * dMod;
    unsigned int uBy = 0;
    const int iController = GalacticPolitics::Controller(uPlanet, &uBy);
    const int iLevel = !Allies(iOwner, iController) ? 0
                       : bOrbit                     ? GalacticSim::Planet(uPlanet).iStationLevel
                                                    : GalacticProduction::GroundBaseLevel(uPlanet, -1);
    Curve kBase;
    Curve kHistory;
    Curve kCorruption;
    ReadCurve(uAbility, "Cost_Mod_By_Base_Level", &kBase);
    ReadCurve(uAbility, "Cost_Mod_By_Previous_Neutralizations", &kHistory);
    ReadCurve(uAbility, "Cost_Mod_By_Planetary_Corruption_Level", &kCorruption);
    const double dProtection = Protection(uPlanet, bSiphon ? GalacticCovert::kNoTarget : uTarget);
    double dPrice = dBase + dBase * CurveAt(kBase, (double)(iLevel > 0 ? iLevel : 0)) + dBase * (dProtection - 1.0);
    unsigned int uCount = 0;
    if (bNamed && !bSiphon)
    {
        const unsigned int uAt = HistoryOf(uCompany, iActorOwner);
        uCount = uAt != GalacticCovert::kNoTarget ? spState->akHistory[uAt].uCount : 0;
        dPrice += dBase * CurveAt(kHistory, (double)uCount);
    }
    dPrice -= dBase * CurveAt(kCorruption, GalacticCorruption::Corrupted(uPlanet) ? 1.0 : 0.0);
    const bool bCanMajor = Yes(GalacticTypes::NodeValue(uAbility, "Can_Neutralize_Major_Heroes"));
    const bool bCanMinor = Yes(GalacticTypes::NodeValue(uAbility, "Can_Neutralize_Minor_Heroes"));
    const char* pcWhy = 0;
    if (bNamed && !bCanMajor)
    {
        pcWhy = "the ability cannot neutralize named heroes";
    }
    else if (bGeneric && !bCanMinor)
    {
        pcWhy = "the ability cannot neutralize generic heroes";
    }
    else if (bActorNamed ? !bMajorAllowed : !bMinorAllowed)
    {
        pcWhy = bActorNamed ? "the target cannot be neutralized by major heroes"
                            : "the target cannot be neutralized by minor heroes";
    }
    const bool bWorkable = fabs(dPrice) < 3.0e38;
    if (!pcWhy && !bWorkable)
    {
        pcWhy = "the price is out of range";
    }
    GalacticCovert::NeutralizeRow& kRow = kOffer.akRows[kOffer.uRows++];
    memset(&kRow, 0, sizeof(kRow));
    kRow.uTarget = uTarget;
    kRow.uTargetSerial = uTarget < GalacticSim::Objects() ? GalacticSim::ObjectAt(uTarget).uSerial : 0;
    kRow.uType = uType;
    kRow.uCompany = uCompany;
    kRow.iOwner = iOwner;
    kRow.bOrbit = bOrbit;
    kRow.bSiphon = bSiphon;
    kRow.bNamed = bNamed;
    kRow.fPrice = bWorkable ? JsMath::Fround(dPrice > 1.0 ? dPrice : 1.0) : 0.0f;
    kRow.fActorAbsence = fMine;
    kRow.fTargetAbsence = fTheirs;
    kRow.bValid = !pcWhy;
    kRow.pcWhy = pcWhy ? pcWhy : "";
    EawLog("galactic neutralize row %u %s %s owner %s %s cost %.9g mod %.9g level %d protection %.9g history %u "
           "corrupted %d price %.9g absences %.9g %.9g %s%s%s",
           kOffer.uRows - 1, bSiphon ? "siphon" : (bOrbit ? "orbit" : "landed"), FocDatabase::Name(uType),
           PlayerName(iOwner), FocDatabase::Name(uCompany), fCost, dMod, iLevel, dProtection, uCount,
           GalacticCorruption::Corrupted(uPlanet) ? 1 : 0, kRow.fPrice, fMine, fTheirs, pcWhy ? "invalid (" : "valid",
           pcWhy ? pcWhy : "", pcWhy ? ")" : "");
    return true;
}
}

bool GalacticCovert::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic covert: out of memory for the covert tables (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    EawLog("galactic covert begin: sabotage rows %u, results %u", kMaxSabotageRows, kMaxResults);
    return true;
}

void GalacticCovert::End()
{
    if (!spState)
    {
        return;
    }
    EawLog("galactic covert end: results %u", spState->uResults);
    EawFree(spState);
    spState = 0;
}

void GalacticCovert::Note(unsigned int uCode, int iPlayer, unsigned int uActor, Object uActorType, unsigned int uPlanet,
                          Object uTarget, float fPrice, float fFraction, unsigned int uEnd, const char* pcResult)
{
    if (spState->uResults >= kMaxResults)
    {
        EawLog("galactic covert: the result log is full (%u), %s at %s not recorded", kMaxResults,
               pcResult, PlanetName(uPlanet));
        return;
    }
    Result& r = spState->akResults[spState->uResults++];
    memset(&r, 0, sizeof(r));
    r.uFrame = GalacticClock::ModeFrame();
    r.uCode = uCode;
    r.iPlayer = iPlayer;
    r.uActor = uActor;
    r.uActorType = uActorType;
    r.uPlanet = uPlanet;
    r.uTarget = uTarget;
    r.fPrice = fPrice;
    r.fFraction = fFraction;
    r.uEnd = uEnd;
    r.fCredits = ValidPlayer(iPlayer) ? GalacticSim::Player((unsigned int)iPlayer).fCredits : 0.0f;
    r.pcResult = pcResult;
}

bool GalacticCovert::OpposingPlanet(int iPlayer, unsigned int uPlanet)
{
    return Opposing(iPlayer, TargetPlayer(uPlanet));
}

bool GalacticCovert::Tutorial(int iPlayer)
{
    return ValidPlayer(iPlayer) && spState->abTutorial[iPlayer];
}

const char* GalacticCovert::SiphonSpot(unsigned int uActor, unsigned int uPlanet)
{
    if (!spState || !Live(uActor))
    {
        return "no live actor";
    }
    if (uPlanet >= GalacticSim::Planets())
    {
        return "no such planet";
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bDestroyed)
    {
        return "the planet is destroyed";
    }
    if (!Opposing(GalacticSim::ObjectAt(uActor).iOwner, TargetPlayer(uPlanet)))
    {
        return "the planet's target allegiance is own or allied";
    }
    const Object uCurrent = FactionOf(kPlanet.iOwner);
    if (uCurrent == kNone || !FocDatabase::GetBool(uCurrent, "Is_Playable", false))
    {
        return "the planet's current allegiance is not playable";
    }
    const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(uPlanet);
    if (!pSite)
    {
        return "no corruption site";
    }
    return pSite->iSiphonTo >= 0 ? "the planet already carries a siphon" : 0;
}

const char* GalacticCovert::SabotageSpot(unsigned int uActor, unsigned int uPlanet)
{
    if (!spState || !Live(uActor))
    {
        return "no live actor";
    }
    if (uPlanet >= GalacticSim::Planets())
    {
        return "no such planet";
    }
    if (GalacticSim::Planet(uPlanet).bDestroyed)
    {
        return "the planet is destroyed";
    }
    if (!GalacticCorruption::Corrupted(uPlanet))
    {
        return "the planet is not corrupted";
    }
    return Opposing(GalacticSim::ObjectAt(uActor).iOwner, TargetPlayer(uPlanet))
               ? 0
               : "the planet's target allegiance is own or allied";
}

bool GalacticCovert::ExecuteSiphon(int iSender, unsigned int uActor, unsigned int uPlanet)
{
    const char* const pcWhat = "siphon";
    if (!ValidPlayer(iSender) || !Live(uActor) || GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no live actor of the sender");
    }
    const GalacticSim::SimObject& kActor = GalacticSim::ObjectAt(uActor);
    const Object uType = HeldType(kActor);
    const GalacticAbilities::Profile* const pProfile = GalacticAbilities::ProfileOf(uType, GalacticAbilities::kSiphon);
    if (!pProfile)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no activated siphon ability");
    }
    const char* const pcWhy = SiphonSpot(uActor, uPlanet);
    if (pcWhy)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, pcWhy);
    }
    if (!InTransport(kActor))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the actor rides no transport");
    }
    const float fMin = GalacticTypes::NodeFloat(pProfile->uNode, "Min_Siphon_Percentage", 0.0f);
    const float fMax = GalacticTypes::NodeFloat(pProfile->uNode, "Max_Siphon_Percentage", 0.0f);
    const float fCycles = GalacticTypes::NodeFloat(pProfile->uNode, "Siphon_Duration_In_Cycles", 0.0f);
    if (!JsMath::Finite(fMin) || !JsMath::Finite(fMax) || fMin > fMax || !(fCycles >= 0.0f && fCycles <= 4294967295.0f))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the siphon percentages or duration are invalid");
    }
    float fRespawnMin = GalacticTypes::NodeFloat(pProfile->uNode, "Min_Respawn_Time", 0.0f);
    float fRespawnMax = GalacticTypes::NodeFloat(pProfile->uNode, "Max_Respawn_Time", 0.0f);
    if (fRespawnMin > fRespawnMax)
    {
        fRespawnMin = fRespawnMax = 0.0f;
    }
    const bool bAuthored = fRespawnMin > 0.0f && fRespawnMax > 0.0f;
    if (Captures(kActor, uPlanet))
    {
        Capture(iSender, uActor, uPlanet, GalacticAbilities::kSiphon);
        return true;
    }
    const double dEnd = (double)GalacticClock::ModeFrame() +
                        JsMath::Trunc((double)fCycles) * (double)GalacticEconomy::CycleFrames();
    if (dEnd > 4294967295.0)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the siphon end is past the frame range");
    }
    const unsigned int uEnd = (unsigned int)dEnd;
    const float fFraction = GalacticRandom::Float(fMin, fMax);
    float fSeconds = bAuthored ? fRespawnMin : 0.0f;
    if (bAuthored && fRespawnMin != fRespawnMax)
    {
        fSeconds = GalacticRandom::Float(fRespawnMin, fRespawnMax);
    }
    GalacticCorruption::SetSiphon(uPlanet, iSender, uActor, fFraction, uEnd);
    GalacticStory::HeroLanded(uActor, uPlanet);
    if (pProfile->bDespawn)
    {
        GalacticAbilities::Consume(uActor, uPlanet, fSeconds);
    }
    Note(GalacticAbilities::kSiphon, iSender, uActor, uType, uPlanet, kNone, 0.0f, fFraction, uEnd, "installed");
    EawLog("galactic siphon installed %s actor %u %s at %s owner %s fraction %.9g end %u cycles %.9g despawn %d "
           "absence %.9g",
           PlayerName(iSender), uActor, FocDatabase::Name(uType), PlanetName(uPlanet),
           PlayerName(GalacticSim::Planet(uPlanet).iOwner), fFraction, uEnd, fCycles, pProfile->bDespawn ? 1 : 0,
           fSeconds);
    GalacticSim::Emit("ability");
    return true;
}

bool GalacticCovert::PrepareSabotage(int iSender, unsigned int uActor, unsigned int uPlanet)
{
    const char* const pcWhat = "sabotage prepare";
    if (!ValidPlayer(iSender) || !Live(uActor) || GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no live actor of the sender");
    }
    const GalacticSim::SimObject& kActor = GalacticSim::ObjectAt(uActor);
    const Object uType = HeldType(kActor);
    const GalacticAbilities::Profile* const pProfile = GalacticAbilities::ProfileOf(uType, GalacticAbilities::kSabotage);
    if (!pProfile)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no activated sabotage ability");
    }
    const char* const pcWhy = SabotageSpot(uActor, uPlanet);
    if (pcWhy)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, pcWhy);
    }
    if (Captures(kActor, uPlanet) && AnyStructure(uPlanet))
    {
        spState->akOffers[iSender].bOpen = false;
        Capture(iSender, uActor, uPlanet, GalacticAbilities::kSabotage);
        return true;
    }
    const float fFactor = GalacticTypes::NodeFloat(pProfile->uNode, "Sabotage_Cost_Increase_Factor", 2.0f);
    if (!(fFactor >= 0.0f))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the sabotage cost factor is invalid");
    }
    const bool bHuman = GalacticAiData::HumanSeat(iSender);
    const bool bTutorial = spState->abTutorial[iSender];
    const unsigned int uPrior = spState->auSabotaged[uPlanet];
    SabotageOffer kOffer;
    memset(&kOffer, 0, sizeof(kOffer));
    const unsigned int auKinds[] = {FocCampaign::kForceGroundStructure, FocCampaign::kForceOrbitalStructure};
    for (unsigned int k = 0; k < 2; ++k)
    {
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (!Structure(kObject, uPlanet, auKinds[k]))
            {
                continue;
            }
            const float fBase = FocDatabase::GetFloat(
                kObject.uType, bTutorial ? "Tutorial_Sabotage_Cost_Credits" : "Sabotage_Cost_Credits", 0.0f);
            const bool bPriced = fBase >= 1.0f;
            if (!bPriced && bHuman)
            {
                continue;
            }
            const float fPrice = !bPriced ? 0.0f : bTutorial ? fBase : Price(fBase, fFactor, uPrior);
            if (!JsMath::Finite(fPrice))
            {
                EawLog("galactic sabotage row refused %s at %s: its price is not a finite number",
                       FocDatabase::Name(kObject.uType), PlanetName(uPlanet));
                continue;
            }
            if (!bHuman && fPrice > GalacticSim::Player((unsigned int)iSender).fCredits)
            {
                continue;
            }
            if (kOffer.uRows >= kMaxSabotageRows)
            {
                EawLog("galactic sabotage row refused %s at %s: the offer of %u rows is full",
                       FocDatabase::Name(kObject.uType), PlanetName(uPlanet), kMaxSabotageRows);
                continue;
            }
            SabotageRow& kRow = kOffer.akRows[kOffer.uRows++];
            kRow.uObject = i;
            kRow.uSerial = kObject.uSerial;
            kRow.uType = kObject.uType;
            kRow.fBase = fBase;
            kRow.fPrice = fPrice;
        }
    }
    if (!kOffer.uRows)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no sabotage target");
    }
    kOffer.bOpen = true;
    kOffer.uFrame = GalacticClock::ModeFrame();
    kOffer.uActor = uActor;
    kOffer.uActorSerial = kActor.uSerial;
    kOffer.uActorType = uType;
    kOffer.uPlanet = uPlanet;
    if (!bHuman)
    {
        spState->akOffers[iSender] = kOffer;
        const bool bDone =
            ExecuteSabotage(iSender, uActor, uPlanet, GalacticRandom::Integer(0.0, (double)(kOffer.uRows - 1)));
        spState->akOffers[iSender].bOpen = false;
        return bDone;
    }
    kOffer.uSerial = GalacticAbilities::NextOffer();
    spState->akOffers[iSender] = kOffer;
    LogOffer(kOffer, iSender);
    GalacticSim::Emit("sabotage_offer");
    return true;
}

bool GalacticCovert::ExecuteSabotage(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice)
{
    const char* const pcWhat = "sabotage execute";
    if (!ValidPlayer(iSender))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no such player");
    }
    SabotageOffer& kOffer = spState->akOffers[iSender];
    if (!kOffer.bOpen || kOffer.uActor != uActor || kOffer.uPlanet != uPlanet || iChoice < 0 ||
        (unsigned int)iChoice >= kOffer.uRows)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no open offer for that actor, planet and choice");
    }
    if (!Live(uActor) || GalacticSim::ObjectAt(uActor).uSerial != kOffer.uActorSerial ||
        GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the actor is gone or changed owner");
    }
    const SabotageRow kRow = kOffer.akRows[iChoice];
    if (!(kRow.fPrice >= 0.0f) || GalacticSim::Player((unsigned int)iSender).fCredits < kRow.fPrice)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the credits are short");
    }
    if (!RowLive(iSender, GalacticAbilities::kSabotage, (unsigned int)iChoice))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the structure is gone");
    }
    const unsigned int uKind = GalacticSim::ObjectAt(kRow.uObject).uKind;
    if (Captures(GalacticSim::ObjectAt(uActor), uPlanet))
    {
        kOffer.bOpen = false;
        Capture(iSender, uActor, uPlanet, GalacticAbilities::kSabotage);
        return true;
    }
    if (spState->auSabotaged[uPlanet] == 0xFFFFFFFFu)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the sabotage history is full");
    }
    const Object uActorType = HeldType(GalacticSim::ObjectAt(uActor));
    GalacticSim::SimObject& kStructure = GalacticSim::EditObject(kRow.uObject);
    GalacticSim::Retire(kRow.uObject);
    kStructure.uHold = GalacticFleets::kNoFleet;
    GalacticSim::DropLayout(kRow.uObject);
    if (kStructure.uFleet != GalacticFleets::kNoFleet)
    {
        GalacticFleets::Remove(kStructure.uFleet, kRow.uObject);
        GalacticFleets::Sweep();
    }
    if (uKind == FocCampaign::kForceGroundStructure)
    {
        GalacticSim::RefreshGroundBase(uPlanet);
    }
    GalacticFog::RemoveSourcesOf(kRow.uObject);
    ++spState->auSabotaged[uPlanet];
    EawLog("galactic sabotage removed %u %s at %s owner %s history %u", kRow.uObject, FocDatabase::Name(kRow.uType),
           PlanetName(uPlanet), PlayerName(kStructure.iOwner), spState->auSabotaged[uPlanet]);
    const bool bHuman = GalacticAiData::HumanSeat(iSender);
    if (bHuman && kRow.fPrice > 0.0f)
    {
        GalacticEconomy::AdjustCredits(iSender, -kRow.fPrice);
    }
    if (const GalacticAbilities::Profile* const pProfile =
            GalacticAbilities::ProfileOf(uActorType, GalacticAbilities::kSabotage))
    {
        GalacticEconomy::HaltIncome(uActor, uPlanet, pProfile->uNode);
    }
    if (!bHuman)
    {
        GalacticStory::HeroLanded(uActor, uPlanet);
    }
    GalacticAbilities::Consume(uActor, uPlanet);
    kOffer.bOpen = false;
    Note(GalacticAbilities::kSabotage, iSender, uActor, uActorType, uPlanet, kRow.uType, kRow.fPrice, 0.0f, 0,
         "sabotaged");
    EawLog("galactic sabotage execute %s actor %u %s at %s row %d %s price %.9g credits %.9g", PlayerName(iSender),
           uActor, FocDatabase::Name(uActorType), PlanetName(uPlanet), iChoice, FocDatabase::Name(kRow.uType),
           kRow.fPrice, GalacticSim::Player((unsigned int)iSender).fCredits);
    GalacticSim::Emit("ability");
    return true;
}

const char* GalacticCovert::NeutralizeSpot(unsigned int uActor, unsigned int uPlanet)
{
    if (!spState || !Live(uActor))
    {
        return "no live actor";
    }
    if (uPlanet >= GalacticSim::Planets())
    {
        return "no such planet";
    }
    return HackWeapon(uPlanet) != kNoTarget ? "the planet holds a hackable superweapon" : 0;
}

bool GalacticCovert::PrepareNeutralize(int iSender, unsigned int uActor, unsigned int uPlanet)
{
    const char* const pcWhat = "neutralize prepare";
    if (!ValidPlayer(iSender) || !Live(uActor) || GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no live actor of the sender");
    }
    const GalacticSim::SimObject& kActor = GalacticSim::ObjectAt(uActor);
    const Object uType = HeldType(kActor);
    const GalacticAbilities::Profile* const pProfile = GalacticAbilities::ProfileOf(uType, GalacticAbilities::kNeutralize);
    if (!pProfile)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no activated neutralize ability");
    }
    const char* const pcWhy = NeutralizeSpot(uActor, uPlanet);
    if (pcWhy)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, pcWhy);
    }
    const bool bActorNamed = MemberFlag(uType, "Is_Named_Hero");
    NeutralizeOffer kOffer;
    memset(&kOffer, 0, sizeof(kOffer));
    unsigned int uForeign = 0;
    unsigned int uAllied = 0;
    unsigned int uHidden = 0;
    const auto fnCandidate = [&](unsigned int uObject, bool bOrbit) {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
        const Object uVictim = VictimType(HeldType(kObject));
        if (uVictim == kNone || kObject.iOwner == iSender)
        {
            return true;
        }
        ++uForeign;
        if (Allies(iSender, kObject.iOwner))
        {
            ++uAllied;
            return true;
        }
        if (!GalacticFog::ObjectDetailsKnown(uObject, iSender))
        {
            ++uHidden;
            return true;
        }
        const float fCost = Cost(uVictim);
        if (!(fCost > 0.0f))
        {
            return true;
        }
        return AddRow(kOffer, pProfile->uNode, bActorNamed, uPlanet, iSender, uObject, uVictim, CompanyOf(kObject, uVictim),
                      kObject.iOwner, bOrbit, false, fCost, Flag(uVictim, "Can_Be_Neutralized_By_Major_Heroes"),
                      Flag(uVictim, "Can_Be_Neutralized_By_Minor_Heroes"));
    };
    for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(f);
        if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.uPlanet != uPlanet || kFleet.iOwner == iSender)
        {
            continue;
        }
        for (unsigned int o = kFleet.uHead; o != GalacticFleets::kNoFleet; o = GalacticSim::ObjectAt(o).uNextMember)
        {
            if (GalacticSim::ObjectAt(o).bAlive && !fnCandidate(o, true))
            {
                return false;
            }
        }
    }
    for (unsigned int o = 0; o < GalacticSim::Objects(); ++o)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(o);
        if (kObject.bAlive && kObject.uFleet == GalacticFleets::kNoFleet && kObject.uPlanet == uPlanet &&
            kObject.uKind == FocCampaign::kForceGarrison && !fnCandidate(o, false))
        {
            return false;
        }
    }
    const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(uPlanet);
    if (pSite && pSite->iSiphonTo >= 0 && pSite->iSiphonTo != iSender)
    {
        ++uForeign;
        const Object uCompany = pSite->uSiphonType;
        const Object uSource = uCompany != kNone ? VictimType(uCompany) : kNone;
        if (Allies(iSender, pSite->iSiphonTo))
        {
            ++uAllied;
        }
        else if (uSource != kNone && uCompany != kNone &&
                 !AddRow(kOffer, pProfile->uNode, bActorNamed, uPlanet, iSender, kNoTarget, uSource, uCompany,
                         pSite->iSiphonTo, false, true, Cost(uSource),
                         Flag(uSource, "Can_Be_Neutralized_By_Major_Heroes"),
                         Flag(uSource, "Can_Be_Neutralized_By_Minor_Heroes")))
        {
            return false;
        }
    }
    if (!kOffer.uRows)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat,
                      !uForeign                       ? "no hero there"
                      : uAllied == uForeign           ? "only allied heroes there"
                      : uHidden + uAllied == uForeign ? "no hero whose details the player sees"
                                                      : "no targetable hero");
    }
    unsigned int uValid = 0;
    for (unsigned int r = 0; r < kOffer.uRows; ++r)
    {
        uValid += kOffer.akRows[r].bValid ? 1 : 0;
    }
    kOffer.bOpen = true;
    kOffer.uFrame = GalacticClock::ModeFrame();
    kOffer.uActor = uActor;
    kOffer.uActorSerial = kActor.uSerial;
    kOffer.uActorType = uType;
    kOffer.uPlanet = uPlanet;
    if (!GalacticAiData::HumanSeat(iSender))
    {
        float afWeights[kMaxNeutralizeRows] = {};
        for (unsigned int r = 0; r < kOffer.uRows; ++r)
        {
            const NeutralizeRow& kRow = kOffer.akRows[r];
            afWeights[r] =
                kRow.bValid && kRow.fPrice <= GalacticSim::Player((unsigned int)iSender).fCredits ? 1.0f : 0.0f;
        }
        const int iChoice = GalacticRandom::Sample(afWeights, kOffer.uRows);
        if (iChoice < 0)
        {
            return Reject(iSender, uActor, uPlanet, pcWhat, "the computer can neutralize and pay for no hero there");
        }
        spState->akNeutralize[iSender] = kOffer;
        const bool bDone = ExecuteNeutralize(iSender, uActor, uPlanet, iChoice);
        spState->akNeutralize[iSender].bOpen = false;
        return bDone;
    }
    kOffer.uSerial = GalacticAbilities::NextOffer();
    spState->akNeutralize[iSender] = kOffer;
    EawLog("galactic neutralize offer %u %s actor %u %s at %s rows %u valid %u hidden %u", kOffer.uSerial,
           PlayerName(iSender), uActor, FocDatabase::Name(uType), PlanetName(uPlanet), kOffer.uRows, uValid, uHidden);
    GalacticSim::Emit("neutralize_offer");
    return true;
}

bool GalacticCovert::ExecuteNeutralize(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice)
{
    const char* const pcWhat = "neutralize execute";
    if (!ValidPlayer(iSender))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no such player");
    }
    NeutralizeOffer& kOffer = spState->akNeutralize[iSender];
    if (!kOffer.bOpen || kOffer.uActor != uActor || kOffer.uPlanet != uPlanet || iChoice < 0 ||
        (unsigned int)iChoice >= kOffer.uRows)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no open offer for that actor, planet and choice");
    }
    if (!Live(uActor) || GalacticSim::ObjectAt(uActor).uSerial != kOffer.uActorSerial ||
        GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the actor is gone or changed owner");
    }
    const NeutralizeRow kRow = kOffer.akRows[iChoice];
    if (!RowLive(iSender, GalacticAbilities::kNeutralize, (unsigned int)iChoice))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, kRow.bSiphon ? "no active siphon" : "the target is gone");
    }
    if (!kRow.bValid)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, kRow.pcWhy);
    }
    if (GalacticSim::Player((unsigned int)iSender).fCredits < kRow.fPrice)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the credits are short");
    }
    if (Captures(GalacticSim::ObjectAt(uActor), uPlanet))
    {
        kOffer.bOpen = false;
        Capture(iSender, uActor, uPlanet, GalacticAbilities::kNeutralize);
        return true;
    }
    unsigned int uHistory = HistoryOf(kRow.uCompany, iSender);
    if (uHistory == kNoTarget && spState->uHistory >= kMaxNeutralizations)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the neutralization history is full");
    }
    if (uHistory != kNoTarget && spState->akHistory[uHistory].uCount == 0xFFFFFFFFu)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the neutralization history count is full");
    }
    const Object uActorType = HeldType(GalacticSim::ObjectAt(uActor));
    int iVictimOwner = kRow.iOwner;
    if (kRow.bSiphon)
    {
        iVictimOwner = GalacticCorruption::SiphonTo(uPlanet);
        GalacticCorruption::ClearSiphon(uPlanet);
        EawLog("galactic neutralize ended the siphon at %s of %s", PlanetName(uPlanet), PlayerName(iVictimOwner));
    }
    else
    {
        iVictimOwner = GalacticSim::ObjectAt(kRow.uTarget).iOwner;
        GalacticAbilities::Consume(kRow.uTarget, uPlanet, kRow.fTargetAbsence, iSender);
        EawLog("galactic neutralize final blow %s on %u %s of %s", PlayerName(iSender), kRow.uTarget,
               FocDatabase::Name(kRow.uType), PlayerName(iVictimOwner));
    }
    if (uHistory == kNoTarget)
    {
        uHistory = spState->uHistory++;
        spState->akHistory[uHistory].uCompany = kRow.uCompany;
        spState->akHistory[uHistory].iAttacker = iSender;
        spState->akHistory[uHistory].uCount = 0;
    }
    ++spState->akHistory[uHistory].uCount;
    GalacticEconomy::AdjustCredits(iSender, -kRow.fPrice);
    GalacticStory::HeroLanded(uActor, uPlanet);
    GalacticAbilities::Consume(uActor, uPlanet, kRow.fActorAbsence, -1);
    kOffer.bOpen = false;
    Note(GalacticAbilities::kNeutralize, iSender, uActor, uActorType, uPlanet, kRow.uType, kRow.fPrice, 0.0f, 0,
         kRow.bSiphon ? "siphon_ended" : "neutralized");
    EawLog("galactic neutralize execute %s actor %u %s at %s row %d %s of %s price %.9g history %u credits %.9g",
           PlayerName(iSender), uActor, FocDatabase::Name(uActorType), PlanetName(uPlanet), iChoice,
           FocDatabase::Name(kRow.uType), PlayerName(iVictimOwner), kRow.fPrice, spState->akHistory[uHistory].uCount,
           GalacticSim::Player((unsigned int)iSender).fCredits);
    GalacticSim::Emit("ability");
    return true;
}

const char* GalacticCovert::HackSpot(unsigned int uActor, unsigned int uPlanet)
{
    if (!spState || !Live(uActor))
    {
        return "no live actor";
    }
    if (uPlanet >= GalacticSim::Planets())
    {
        return "no such planet";
    }
    return HackWeapon(uPlanet) != kNoTarget ? 0 : "no hackable superweapon in orbit";
}

bool GalacticCovert::PrepareHack(int iSender, unsigned int uActor, unsigned int uPlanet)
{
    const char* const pcWhat = "hack prepare";
    if (!ValidPlayer(iSender) || !Live(uActor) || GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no live actor of the sender");
    }
    const Object uType = HeldType(GalacticSim::ObjectAt(uActor));
    if (!GalacticAbilities::ProfileOf(uType, GalacticAbilities::kHack))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no activated hack ability");
    }
    const char* const pcWhy = HackSpot(uActor, uPlanet);
    if (pcWhy)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, pcWhy);
    }
    const bool bHuman = GalacticAiData::HumanSeat(iSender);
    const float fPrice =
        bHuman ? FocDatabase::GetFloat(FocDatabase::TheConstants(), "Hack_Super_Weapon_Cost", 0.0f) : 0.0f;
    if (!JsMath::Finite(fPrice) || fPrice < 0.0f)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "Hack_Super_Weapon_Cost is not a price");
    }
    HackOffer& kOffer = spState->akHack[iSender];
    kOffer.bOpen = true;
    kOffer.uFrame = GalacticClock::ModeFrame();
    kOffer.uActor = uActor;
    kOffer.uActorSerial = GalacticSim::ObjectAt(uActor).uSerial;
    kOffer.uActorType = uType;
    kOffer.uPlanet = uPlanet;
    kOffer.fPrice = fPrice;
    if (!bHuman)
    {
        const bool bDone = ExecuteHack(iSender, uActor, uPlanet, 0);
        kOffer.bOpen = false;
        return bDone;
    }
    kOffer.uSerial = GalacticAbilities::NextOffer();
    EawLog("galactic hack offer %u %s actor %u %s at %s price %.9g", kOffer.uSerial, PlayerName(iSender), uActor,
           FocDatabase::Name(uType), PlanetName(uPlanet), kOffer.fPrice);
    GalacticSim::Emit("hack_offer");
    return true;
}

bool GalacticCovert::ExecuteHack(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice)
{
    const char* const pcWhat = "hack execute";
    if (!ValidPlayer(iSender))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no such player");
    }
    HackOffer& kOffer = spState->akHack[iSender];
    if (!kOffer.bOpen || kOffer.uActor != uActor || kOffer.uPlanet != uPlanet || iChoice != 0)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no open offer for that actor, planet and choice");
    }
    if (!Live(uActor) || GalacticSim::ObjectAt(uActor).uSerial != kOffer.uActorSerial ||
        GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the actor is gone or changed owner");
    }
    const unsigned int uWeapon = HackWeapon(uPlanet);
    if (uWeapon == kNoTarget)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no hackable superweapon in orbit");
    }
    if (!(kOffer.fPrice >= 0.0f) || GalacticSim::Player((unsigned int)iSender).fCredits < kOffer.fPrice)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the credits are short");
    }
    const Object uWeaponType = GalacticSim::ObjectAt(uWeapon).uType;
    const int iWeaponOwner = GalacticSim::ObjectAt(uWeapon).iOwner;
    const float fPrice = kOffer.fPrice;
    if (fPrice > 0.0f)
    {
        GalacticEconomy::AdjustCredits(iSender, -fPrice);
    }
    GalacticProduction::SetLocked(iWeaponOwner, uWeaponType, true);
    EawLog("galactic hack locked %s for %s", FocDatabase::Name(uWeaponType), PlayerName(iWeaponOwner));
    if (!GalacticAiData::HumanSeat(iSender))
    {
        GalacticStory::HeroLanded(uActor, uPlanet);
    }
    GalacticAbilities::Consume(uActor, uPlanet, 0.0f, -1, false);
    kOffer.bOpen = false;
    if (GalacticCorruption::Corrupted(uPlanet))
    {
        GalacticCorruption::BeginRemoval(uPlanet, kfHackRemovalSeconds);
    }
    GalacticDestruction::DestroyPlanet(uPlanet, iSender);
    DestroyOrbit(uPlanet);
    ClearStation(uPlanet);
    const int iNeutral = GalacticPolitics::NeutralPlayer();
    if (iNeutral >= 0)
    {
        GalacticPolitics::ForceOwner(uPlanet, iNeutral, 0.0f);
    }
    Note(GalacticAbilities::kHack, iSender, uActor, kOffer.uActorType, uPlanet, uWeaponType, fPrice, 0.0f, 0, "hacked");
    EawLog("galactic hack execute %s actor %u %s at %s weapon %u %s of %s price %.9g credits %.9g", PlayerName(iSender),
           uActor, FocDatabase::Name(kOffer.uActorType), PlanetName(uPlanet), uWeapon, FocDatabase::Name(uWeaponType),
           PlayerName(iWeaponOwner), fPrice, GalacticSim::Player((unsigned int)iSender).fCredits);
    GalacticSim::Emit("ability");
    return true;
}

const GalacticCovert::HackOffer* GalacticCovert::HackOfferOf(int iPlayer)
{
    return ValidPlayer(iPlayer) && spState->akHack[iPlayer].bOpen ? &spState->akHack[iPlayer] : 0;
}

const GalacticCovert::NeutralizeOffer* GalacticCovert::NeutralizeOfferOf(int iPlayer)
{
    return ValidPlayer(iPlayer) && spState->akNeutralize[iPlayer].bOpen ? &spState->akNeutralize[iPlayer] : 0;
}

unsigned int GalacticCovert::Neutralizations()
{
    return spState ? spState->uHistory : 0;
}

const GalacticCovert::Neutralization& GalacticCovert::NeutralizationAt(unsigned int uIndex)
{
    static const Neutralization skNone = {};
    return uIndex < Neutralizations() ? spState->akHistory[uIndex] : skNone;
}

const GalacticCovert::SabotageOffer* GalacticCovert::OfferOf(int iPlayer)
{
    return ValidPlayer(iPlayer) && spState->akOffers[iPlayer].bOpen ? &spState->akOffers[iPlayer] : 0;
}

bool GalacticCovert::RowLive(int iPlayer, unsigned int uCode, unsigned int uRow)
{
    if (uCode == GalacticAbilities::kSabotage)
    {
        const SabotageOffer* const pOffer = OfferOf(iPlayer);
        if (!pOffer || uRow >= pOffer->uRows || !Live(pOffer->akRows[uRow].uObject))
        {
            return false;
        }
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(pOffer->akRows[uRow].uObject);
        return kObject.uSerial == pOffer->akRows[uRow].uSerial &&
               (Structure(kObject, pOffer->uPlanet, FocCampaign::kForceGroundStructure) ||
                Structure(kObject, pOffer->uPlanet, FocCampaign::kForceOrbitalStructure));
    }
    if (uCode == GalacticAbilities::kNeutralize)
    {
        const NeutralizeOffer* const pOffer = NeutralizeOfferOf(iPlayer);
        if (!pOffer || uRow >= pOffer->uRows)
        {
            return false;
        }
        const NeutralizeRow& k = pOffer->akRows[uRow];
        return k.bSiphon ? GalacticCorruption::SiphonTo(pOffer->uPlanet) >= 0
                         : Live(k.uTarget) && GalacticSim::ObjectAt(k.uTarget).uSerial == k.uTargetSerial;
    }
    if (uCode == GalacticAbilities::kHack)
    {
        const HackOffer* const pOffer = HackOfferOf(iPlayer);
        return pOffer && uRow == 0 && HackWeapon(pOffer->uPlanet) != kNoTarget;
    }
    return true;
}

bool GalacticCovert::AnyRowLive(int iPlayer, unsigned int uCode)
{
    const NeutralizeOffer* const pNeutralize = uCode == GalacticAbilities::kNeutralize ? NeutralizeOfferOf(iPlayer) : 0;
    for (unsigned int i = 0; i < kMaxSabotageRows || i < kMaxNeutralizeRows; ++i)
    {
        if (RowLive(iPlayer, uCode, i) && (!pNeutralize || pNeutralize->akRows[i].bValid))
        {
            return true;
        }
    }
    return false;
}

void GalacticCovert::CloseOffer(int iPlayer, unsigned int uCode)
{
    if (!ValidPlayer(iPlayer))
    {
        return;
    }
    if (uCode == GalacticAbilities::kSabotage)
    {
        spState->akOffers[iPlayer].bOpen = false;
    }
    else if (uCode == GalacticAbilities::kNeutralize)
    {
        spState->akNeutralize[iPlayer].bOpen = false;
    }
    else if (uCode == GalacticAbilities::kHack)
    {
        spState->akHack[iPlayer].bOpen = false;
    }
}

void GalacticCovert::SetSabotageTutorial(int iPlayer, bool bOn)
{
    if (ValidPlayer(iPlayer))
    {
        spState->abTutorial[iPlayer] = bOn;
    }
}

unsigned int GalacticCovert::SabotageCount(unsigned int uPlanet)
{
    return spState && uPlanet < FocCampaign::kMaxPlanets ? spState->auSabotaged[uPlanet] : 0;
}

unsigned int GalacticCovert::Results()
{
    return spState ? spState->uResults : 0;
}

const GalacticCovert::Result& GalacticCovert::ResultAt(unsigned int uIndex)
{
    static const Result skNone = {};
    if (uIndex >= Results())
    {
        return skNone;
    }
    return spState->akResults[uIndex];
}
