#include "EawFL/GalacticEconomy.h"

#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAi.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/GalacticVictory.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using JsMath::Fround;

struct Window
{
    unsigned int uFrames;
    unsigned int uStart;
    unsigned int uEnd;
    unsigned int uNumber;
};

Window skWindow;

const unsigned int kMaxGambling = 256;
const unsigned int kPlanetGamble = 0x80000000u;
const unsigned int kMaxGambleFrames = 32767;
const float kMaxGambleModifier = 65536.0f;

struct Gamble
{
    unsigned int uSource;
    unsigned int uSerial;
    unsigned int uPlanet;
    Object uType;
    unsigned int uDeadline;
    int iPlanetOwner;
    float fIncome;
    bool bScheduled;
};

struct GambleData
{
    float fChance;
    float fMin;
    float fMax;
    unsigned int uFrames;
};

struct Gambling
{
    unsigned int uRows;
    unsigned int uRefused;
    unsigned int uSamples;
    bool bFull;
    Gamble akRows[kMaxGambling];
    Gamble akNext[kMaxGambling];
};

Gambling* spGambling;

struct Ledger
{
    unsigned int uCycle;
    GalacticEconomy::CycleRow akRows[FocCampaign::kMaxPlanets];
};

Ledger* spLedger;

const unsigned int kMaxHalts = 256;
const float kfDefaultHaltSeconds = 10.0f;

struct Halt
{
    unsigned int uPlanet;
    unsigned int uSource;
    unsigned int uSerial;
    unsigned int uExpired;
};

Halt sakHalts[kMaxHalts];
unsigned int suHalts;

GalacticEconomy::CycleRow* Row(unsigned int uPlanet, bool bCommit)
{
    return bCommit && spLedger && uPlanet < FocCampaign::kMaxPlanets ? &spLedger->akRows[uPlanet] : 0;
}

float BasicOf(const GalacticSim::SimPlanet& kPlanet)
{
    return FocDatabase::GetFloat(kPlanet.uType,
                                 kPlanet.bDestroyed ? "Planet_Destroyed_Credit_Value" : "Planet_Credit_Value", 0.0f);
}

template <typename F>
void ForEachGamble(unsigned int uPlanet, F fn)
{
    for (unsigned int i = 0; spGambling && i < spGambling->uRows; ++i)
    {
        if (spGambling->akRows[i].uPlanet == uPlanet)
        {
            fn(spGambling->akRows[i]);
        }
    }
}

bool AutomaticStyle(FocDatabase::Node uAbility)
{
    char acStyle[64];
    const char* const pcStyle = GalacticTypes::NodeValue(uAbility, "Activation_Style");
    FocNumbers::Trim(pcStyle ? pcStyle : "", acStyle, sizeof(acStyle));
    return !acStyle[0] || GalacticTypes::SameName(acStyle, "Galactic_Automatic") ||
           GalacticTypes::SameName(acStyle, "Global_Automatic");
}

bool GambleOf(Object uType, GambleData* pOut, bool bLog)
{
    bool bFound = false;
    bool bRefused = false;
    GalacticTypes::ForEachMemberAbility(uType, "Planet_Income_Gambling_Ability", true, [&](FocDatabase::Node uAbility) {
        if (bFound || !FocNumbers::ParseBool(GalacticTypes::NodeValue(uAbility, "Initially_Enabled"), true) ||
            !AutomaticStyle(uAbility))
        {
            return;
        }
        bFound = true;
        const float fChance = GalacticTypes::NodeFloat(uAbility, "Chance_To_Win", 0.0f);
        const float fMin = GalacticTypes::NodeFloat(uAbility, "Min_Income_Modifier", 0.0f);
        const float fMax = GalacticTypes::NodeFloat(uAbility, "Max_Income_Modifier", 0.0f);
        const float fSeconds = GalacticTypes::NodeFloat(uAbility, "Evaluation_Interval_In_Secs", 0.0f);
        pOut->fChance = fChance >= 0.0f && fChance <= 1.0f ? fChance : 0.0f;
        pOut->fMin = fMin >= -1.0f && fMin <= 0.0f ? fMin : 0.0f;
        pOut->fMax = fMax >= 0.0f ? fMax : 0.0f;
        const double dFrames = fSeconds > 0.0f ? JsMath::RoundHalfAway((double)fSeconds * GalacticClock::kLogicFps) : 0.0;
        if (pOut->fMax > kMaxGambleModifier || dFrames > (double)kMaxGambleFrames)
        {
            bRefused = true;
            if (bLog)
            {
                EawLog("galactic gambling: %s max modifier %.9g (limit %.9g) or interval %.9g s (limit %u frames) out "
                       "of range, source ignored",
                       FocDatabase::Name(uType), pOut->fMax, kMaxGambleModifier, fSeconds, kMaxGambleFrames);
            }
            return;
        }
        pOut->uFrames = (unsigned int)dFrames;
    });
    return bFound && !bRefused;
}

void Sample(Gamble& kRow, const GambleData& kData, unsigned int uMode)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(kRow.uPlanet);
    const unsigned int uWin = GalacticRandom::Next();
    const unsigned int uFactor = GalacticRandom::Next();
    const double dUnit = (double)uWin / 32767.0;
    const bool bWon = dUnit < (double)kData.fChance;
    const float fLow = bWon ? 0.0f : kData.fMin;
    const float fHigh = bWon ? kData.fMax : 0.0f;
    const float fModifier = Fround(fLow + Fround(Fround(fHigh - fLow) * Fround((double)uFactor / 32767.0)));
    const float fBasic = BasicOf(kPlanet);
    kRow.fIncome = Fround(fBasic * fModifier);
    ++spGambling->uSamples;
    EawLog("galactic gambling sample %s %s source %u frame %u win %u factor %u unit %.9g chance %.9g %s modifier %.9g "
           "basic %.9g income %.9g draws %u",
           GalacticSim::PlanetName(kRow.uPlanet), FocDatabase::Name(kRow.uType), kRow.uSource, uMode, uWin, uFactor,
           dUnit, kData.fChance, bWon ? "won" : "lost", fModifier, fBasic, kRow.fIncome, GalacticRandom::Draws());
}

void Gather(unsigned int uSource, unsigned int uPlanet, Object uType, int iSourceOwner, bool bPlanetSource,
            const GambleData& kData, unsigned int uMode, unsigned int* puNext)
{
    if (*puNext >= kMaxGambling)
    {
        ++spGambling->uRefused;
        if (!spGambling->bFull)
        {
            spGambling->bFull = true;
            EawLog("galactic gambling: the source table is full (%u), %s at %s refused", kMaxGambling,
                   FocDatabase::Name(uType), GalacticSim::PlanetName(uPlanet));
        }
        return;
    }
    const unsigned int uSerial = bPlanetSource ? 0 : GalacticSim::ObjectAt(uSource).uSerial;
    const Gamble* pOld = 0;
    for (unsigned int i = 0; i < spGambling->uRows && !pOld; ++i)
    {
        const Gamble& kOld = spGambling->akRows[i];
        pOld = kOld.uSource == uSource && kOld.uSerial == uSerial ? &kOld : 0;
    }
    Gamble kRow = {uSource, uSerial, uPlanet, uType, 0xFFFFFFFFu, -1, 0.0f, false};
    if (pOld)
    {
        kRow = *pOld;
    }
    else
    {
        EawLog("galactic gambling source %s %s source %u interval %u chance %.9g min %.9g max %.9g",
               GalacticSim::PlanetName(uPlanet), FocDatabase::Name(uType), uSource, kData.uFrames, kData.fChance,
               kData.fMin, kData.fMax);
    }
    const int iOwner = GalacticSim::Planet(uPlanet).iOwner;
    if (pOld && !bPlanetSource && kRow.uPlanet == uPlanet && kRow.iPlanetOwner != iOwner &&
        (kRow.iPlanetOwner < 0 || kRow.iPlanetOwner == iSourceOwner))
    {
        kRow.fIncome = 0.0f;
    }
    if (kRow.uPlanet != uPlanet)
    {
        kRow.fIncome = 0.0f;
        kRow.uPlanet = uPlanet;
    }
    kRow.iPlanetOwner = iOwner;
    kRow.uType = uType;
    if (kData.uFrames && !kRow.bScheduled)
    {
        kRow.uDeadline = (unsigned int)GalacticRandom::Integer((double)uMode, (double)uMode + (double)kData.uFrames);
        kRow.bScheduled = true;
        EawLog("galactic gambling schedule %s %s source %u frame %u deadline %u draws %u",
               GalacticSim::PlanetName(uPlanet), FocDatabase::Name(uType), uSource, uMode, kRow.uDeadline,
               GalacticRandom::Draws());
    }
    if (kRow.bScheduled && uMode >= kRow.uDeadline)
    {
        Sample(kRow, kData, uMode);
        kRow.uDeadline = uMode + kData.uFrames;
    }
    spGambling->akNext[(*puNext)++] = kRow;
}

bool Neutral(Object uFaction)
{
    return uFaction != kNone && FocDatabase::GetBool(uFaction, "Is_Neutral", false);
}

bool Earns(Object uFaction)
{
    return uFaction != kNone && !Neutral(uFaction) && FocDatabase::GetBool(uFaction, "Is_Playable", false) &&
           FocDatabase::GetBool(uFaction, "Can_Control_Planets", false);
}

Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players()
               ? GalacticSim::Player((unsigned int)iPlayer).uFaction
               : kNone;
}

float SiphonedIncome(unsigned int uPlanet, float fGross, bool bCommit)
{
    const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(uPlanet);
    if (!pSite || pSite->iSiphonTo < 0)
    {
        return 0.0f;
    }
    if (GalacticEconomy::IncomeHalted(uPlanet))
    {
        return 0.0f;
    }
    const unsigned int uMode = GalacticClock::ModeFrame();
    if (pSite->iCurrent == GalacticCorruption::kNone && uMode > pSite->uSiphonEnd)
    {
        if (bCommit)
        {
            EawLog("galactic siphon ended %s recipient %s frame %u end %u", GalacticSim::PlanetName(uPlanet),
                   GalacticSim::PlayerName(pSite->iSiphonTo), uMode, pSite->uSiphonEnd);
            GalacticCorruption::ClearSiphon(uPlanet);
        }
        return 0.0f;
    }
    if (!(pSite->fSiphonFraction >= 0.0f && pSite->fSiphonFraction <= 1.0f))
    {
        return 0.0f;
    }
    const float fSiphon = Fround(fGross * pSite->fSiphonFraction);
    if (bCommit)
    {
        GalacticCorruption::StoreSiphoned(uPlanet, fSiphon);
    }
    return fSiphon;
}

float PlanetGrossOf(unsigned int uPlanet, bool bCommit);

float CorruptionIncome(unsigned int uPlanet, int iPlayer)
{
    const int iType = GalacticCorruption::Current(uPlanet);
    if (iType == GalacticCorruption::kNone || !GalacticCorruption::Benefits(iPlayer))
    {
        return 0.0f;
    }
    const float fFactor = GalacticCorruption::Type(iType).fIncome;
    if (!(fFactor > 0.0f))
    {
        return 0.0f;
    }
    const float fIncome = Fround(PlanetGrossOf(uPlanet, false) * fFactor);
    return fIncome > 0.0f ? fIncome : 0.0f;
}

float SiphonIncome(unsigned int uPlanet, int iPlayer, bool bCommit)
{
    if (iPlayer < 0 || GalacticCorruption::SiphonTo(uPlanet) != iPlayer)
    {
        return 0.0f;
    }
    const float fSiphon = SiphonedIncome(uPlanet, PlanetGrossOf(uPlanet, false), bCommit);
    return bCommit || GalacticEconomy::IncomeHalted(uPlanet) ? GalacticCorruption::SiteOf(uPlanet)->fSiphoned : fSiphon;
}

float PiracyIncome(unsigned int uPlanet, int iPlayer, bool bCollect)
{
    const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(uPlanet);
    if (!pSite || !(pSite->fPiracy > 0.0f) || !GalacticCorruption::Benefits(iPlayer))
    {
        return 0.0f;
    }
    return bCollect ? GalacticCorruption::TakePiracy(uPlanet) : pSite->fPiracy;
}

float AlignmentIncome(Object uPlanetType, Object uFaction, float fBasic)
{
    if (uFaction == kNone || Neutral(uFaction))
    {
        return 0.0f;
    }
    const float fStrength = FocDatabase::GetFloat(uPlanetType, "Force_Strength", 0.0f);
    const bool bLike = GalacticTypes::SameName(GalacticTypes::Text(uFaction, "Force_Alignment"),
                                               GalacticTypes::Text(uPlanetType, "The_Force"));
    const GalacticSim::Constants& kConstants = GalacticSim::TheConstants();
    const float fBonus = Fround(Fround(fBasic * (bLike ? fStrength : 0.0f)) * kConstants.fAlignmentBonus);
    if (fBonus > 0.0f)
    {
        return fBonus;
    }
    const float fPenalty = Fround(Fround(fBasic * (bLike ? 0.0f : fStrength)) * kConstants.fAlignmentPenalty);
    return fPenalty > 0.0f ? -fPenalty : 0.0f;
}

int PoliticalOf(const GalacticSim::SimPlanet& kPlanet)
{
    return kPlanet.iControlPlayer >= 0 ? kPlanet.iControlPlayer : kPlanet.iOwner;
}

float BaseIncome(unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet, float fBasic)
{
    return Fround(fBasic * kPlanet.fBlackMarket);
}

float PoliticalIncome(const GalacticSim::SimPlanet& kPlanet, Object uPolitical, float fBasic)
{
    if (uPolitical != kNone && !Neutral(uPolitical))
    {
        const float fCurve = GalacticEconomy::Curve(kPlanet.fControl);
        if (fCurve > 0.0f)
        {
            return Fround(fBasic * Fround(fCurve - 1.0f));
        }
    }
    return kPlanet.fPolitical;
}

float AbilityIncome(FocDatabase::Node uAbility, float fBasic, bool bMining)
{
    const float fPercent = GalacticTypes::NodeFloat(uAbility, "Percentage_Income_Modifier", 0.0f);
    const float fAbsolute = GalacticTypes::NodeFloat(uAbility, "Absolute_Income_Modifier", 0.0f);
    const float fMining =
        bMining ? GalacticTypes::NodeFloat(uAbility, "Additional_Multiplier_On_Mining_Colonies", 1.0f) : 1.0f;
    return Fround(Fround(Fround(fBasic * fPercent) + fAbsolute) * fMining);
}

bool MiningColony(Object uPlanetType)
{
    return FocDatabase::GetBool(uPlanetType, "Planet_Is_Mining_Colony", false);
}

template <typename F>
void ForEachIncomeObject(unsigned int uPlanet, F fn)
{
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.uPlanet != uPlanet || !kObject.bAlive || kObject.bWithdrawn)
        {
            continue;
        }
        fn(i, kObject.uCarries != kNone ? kObject.uCarries : kObject.uType);
    }
}

float TradeIncome(unsigned int uPlanet, int iPolitical, float fBasic)
{
    const Object uFaction = FactionOf(iPolitical);
    if (uFaction == kNone || Neutral(uFaction))
    {
        return 0.0f;
    }
    const FocCampaign::Start& kStart = GalacticSim::Start();
    float fFactor = 0.0f;
    for (unsigned int r = 0; r < kStart.uRoutes; ++r)
    {
        const FocCampaign::Route& kRoute = kStart.akRoutes[r];
        if (kRoute.uA != uPlanet && kRoute.uB != uPlanet)
        {
            continue;
        }
        const GalacticSim::SimPlanet& kOther = GalacticSim::Planet(kRoute.uA == uPlanet ? kRoute.uB : kRoute.uA);
        const int iOther = kOther.iControlPlayer >= 0 ? kOther.iControlPlayer : kOther.iOwner;
        const float fGain = FocDatabase::GetFloat(kRoute.uType, "Credit_Gain_Factor", 0.0f);
        if (fGain > 0.0f && GalacticTypes::Allied(uFaction, FactionOf(iOther)))
        {
            fFactor = Fround(fFactor + fGain);
        }
    }
    return Fround(fBasic * fFactor);
}

template <typename F>
void ForEachPlanetIncomeAbility(const GalacticSim::SimPlanet& kPlanet, F fn)
{
    if (!kPlanet.bDestroyed)
    {
        GalacticTypes::ForEachOwnAbility(kPlanet.uType, "Planet_Income_Bonus_Ability", fn);
    }
}

float StructureIncome(unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet, float fBasic)
{
    const bool bMining = MiningColony(kPlanet.uType);
    float fTotal = 0.0f;
    ForEachPlanetIncomeAbility(kPlanet, [&](FocDatabase::Node uAbility) {
        fTotal = Fround(fTotal + AbilityIncome(uAbility, fBasic, bMining));
    });
    ForEachIncomeObject(uPlanet, [&](unsigned int, Object uType) {
        GalacticTypes::ForEachMemberAbility(uType, "Planet_Income_Bonus_Ability", true, [&](FocDatabase::Node uAbility) {
            fTotal = Fround(fTotal + AbilityIncome(uAbility, fBasic, bMining));
        });
    });
    ForEachGamble(uPlanet, [&](const Gamble& kRow) { fTotal = Fround(fTotal + kRow.fIncome); });
    return fTotal;
}

bool FacilityText(FocDatabase::Node uAbility)
{
    const char* const pcSource = GalacticTypes::NodeValue(uAbility, "Specific_Mod_Source_Text");
    char acSource[64];
    FocNumbers::Trim(pcSource ? pcSource : "", acSource, sizeof(acSource));
    return strcmp(acSource, "TEXT_ECONOMY_MINING_FACILITIES") == 0;
}

float PlanetGrossOf(unsigned int uPlanet, bool bCommit)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0.0f;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.iOwner < 0 || GalacticEconomy::IncomeHalted(uPlanet))
    {
        return 0.0f;
    }
    const Object uType = kPlanet.uType;
    const float fBasic = BasicOf(kPlanet);
    const int iPolitical = PoliticalOf(kPlanet);
    const Object uPolitical = FactionOf(iPolitical);
    float fTotal = BaseIncome(uPlanet, kPlanet, fBasic);
    fTotal = Fround(fTotal + AlignmentIncome(uType, uPolitical, fBasic));
    const float fPolitical = PoliticalIncome(kPlanet, uPolitical, fBasic);
    if (bCommit)
    {
        GalacticSim::EditPlanet(uPlanet).fPolitical = fPolitical;
    }
    fTotal = Fround(fTotal + fPolitical);
    fTotal = Fround(fTotal + TradeIncome(uPlanet, iPolitical, fBasic));
    fTotal = Fround(fTotal + StructureIncome(uPlanet, kPlanet, fBasic));
    return fTotal;
}

float PlanetIncomeOf(unsigned int uPlanet, bool bCommit)
{
    const float fGross = PlanetGrossOf(uPlanet, bCommit);
    const float fNet = Fround(fGross - SiphonedIncome(uPlanet, fGross, bCommit));
    if (GalacticEconomy::CycleRow* const pRow = Row(uPlanet, bCommit))
    {
        pRow->fGross = fGross;
        pRow->fOwner = fNet;
    }
    return fNet;
}

float PlayerIncomeOf(int iPlayer, bool bCommit)
{
    if (!Earns(FactionOf(iPlayer)))
    {
        return 0.0f;
    }
    float fTotal = 0.0f;
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int i = 0; i < uPlanets; ++i)
    {
        if (GalacticSim::Planet(i).bBackground)
        {
            continue;
        }
        GalacticEconomy::CycleRow* const pRow = Row(i, bCommit);
        if (GalacticSim::Planet(i).iOwner == iPlayer)
        {
            fTotal = Fround(fTotal + PlanetIncomeOf(i, bCommit));
        }
        else
        {
            const float fCorruption = CorruptionIncome(i, iPlayer);
            fTotal = Fround(fTotal + fCorruption);
            if (pRow && fCorruption > 0.0f)
            {
                pRow->fCorruption = Fround(pRow->fCorruption + fCorruption);
                EawLog("galactic corruption income %s %s %s %.9g", GalacticSim::PlanetName(i),
                       GalacticSim::PlayerName(iPlayer), GalacticCorruption::TypeName(GalacticCorruption::Current(i)),
                       fCorruption);
            }
        }
        const float fSiphon = SiphonIncome(i, iPlayer, bCommit);
        fTotal = Fround(fTotal + fSiphon);
        const float fPiracy = PiracyIncome(i, iPlayer, bCommit);
        fTotal = Fround(fTotal + fPiracy);
        if (pRow && fSiphon != 0.0f)
        {
            pRow->fSiphon = Fround(pRow->fSiphon + fSiphon);
            EawLog("galactic siphon income %s %s %.9g", GalacticSim::PlanetName(i), GalacticSim::PlayerName(iPlayer),
                   fSiphon);
        }
        if (pRow && fPiracy > 0.0f)
        {
            pRow->fPiracy = Fround(pRow->fPiracy + fPiracy);
            EawLog("galactic piracy income %s %s %.9g", GalacticSim::PlanetName(i), GalacticSim::PlayerName(iPlayer),
                   fPiracy);
        }
    }
    return fTotal;
}

void Reroll()
{
    const GalacticSim::Constants& kConstants = GalacticSim::TheConstants();
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int i = 0; i < uPlanets; ++i)
    {
        GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(i);
        if (!FocDatabase::GetBool(kPlanet.uType, "Planet_Black_Market_Influences", false))
        {
            continue;
        }
        kPlanet.fBlackMarket =
            kPlanet.bDestroyed ? 1.0f : GalacticRandom::Float(kConstants.fMarketMin, kConstants.fMarketMax);
        if (GalacticEconomy::CycleRow* const pRow = Row(i, true))
        {
            pRow->fFactor = kPlanet.fBlackMarket;
            pRow->bInfluenced = true;
            pRow->bDrawn = !kPlanet.bDestroyed;
        }
        EawLog("galactic black market %s %.9g draws %u", FocDatabase::Name(kPlanet.uType), kPlanet.fBlackMarket,
               GalacticRandom::Draws());
    }
}
}

bool GalacticEconomy::Begin()
{
    End();
    spGambling = (Gambling*)EawAlloc(sizeof(Gambling));
    if (!spGambling)
    {
        EawLog("galactic gambling: out of memory for the source table (%u bytes)", (unsigned int)sizeof(Gambling));
        return false;
    }
    memset(spGambling, 0, sizeof(Gambling));
    spLedger = (Ledger*)EawAlloc(sizeof(Ledger));
    if (!spLedger)
    {
        EawLog("galactic economy: out of memory for the cycle ledger (%u bytes)", (unsigned int)sizeof(Ledger));
        return false;
    }
    memset(spLedger, 0, sizeof(Ledger));
    suHalts = 0;
    GambleData kData;
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uTypes; ++i)
    {
        GambleOf(FocDatabase::At(FocDatabase::GameObjects, i), &kData, true);
    }
    const double dFrames =
        JsMath::RoundHalfAway((double)GalacticSim::TheConstants().fFiscalSeconds * GalacticClock::kLogicFps);
    skWindow.uFrames = dFrames < 1.0 ? 1u : (dFrames > 1.0e9 ? 1000000000u : (unsigned int)dFrames);
    skWindow.uStart = 0;
    skWindow.uEnd = skWindow.uFrames;
    skWindow.uNumber = 1;
    EawLog("galactic fiscal window: %u frames, start %u end %u cycle %u, AI credit multiplier %.9g", skWindow.uFrames,
           skWindow.uStart, skWindow.uEnd, skWindow.uNumber, GalacticSim::Start().kDifficulty.fCreditMultiplier);
    return true;
}

void GalacticEconomy::End()
{
    if (spLedger)
    {
        EawFree(spLedger);
        spLedger = 0;
    }
    if (!spGambling)
    {
        return;
    }
    EawLog("galactic gambling end: sources %u/%u samples %u refused %u", spGambling->uRows, kMaxGambling,
           spGambling->uSamples, spGambling->uRefused);
    EawFree(spGambling);
    spGambling = 0;
}

void GalacticEconomy::HaltIncome(unsigned int uSource, unsigned int uPlanet, FocDatabase::Node uAbility)
{
    if (!FocNumbers::ParseBool(GalacticTypes::NodeValue(uAbility, "Can_Halt_Credit_Production"), false))
    {
        return;
    }
    const char* const pcSeconds = GalacticTypes::NodeValue(uAbility, "Duration_Of_Credit_Halt");
    float fSeconds = GalacticTypes::NodeFloat(uAbility, "Duration_Of_Credit_Halt", 0.0f);
    if (!FocNumbers::IsPlaceholder(pcSeconds) && !(fSeconds > 0.0f))
    {
        EawLog("galactic income halt at %s: the duration '%s' is not above 0, %.9g s used",
               GalacticSim::PlanetName(uPlanet), pcSeconds, kfDefaultHaltSeconds);
        fSeconds = kfDefaultHaltSeconds;
    }
    const unsigned int uNow = GalacticClock::ModeFrame();
    const double dFrames = JsMath::RoundHalfAway((double)fSeconds * GalacticClock::kLogicFps);
    if (dFrames < 1.0)
    {
        return;
    }
    if (dFrames > 4294967295.0 - (double)uNow)
    {
        EawLog("galactic income halt refused at %s: %.9g s is past the frame range", GalacticSim::PlanetName(uPlanet),
               fSeconds);
        return;
    }
    const unsigned int uSerial = GalacticSim::ObjectAt(uSource).uSerial;
    unsigned int uKept = 0;
    bool bLive = false;
    for (unsigned int i = 0; i < suHalts; ++i)
    {
        if (sakHalts[i].uExpired > uNow)
        {
            bLive = bLive || (sakHalts[i].uPlanet == uPlanet && sakHalts[i].uSource == uSource &&
                              sakHalts[i].uSerial == uSerial);
            sakHalts[uKept++] = sakHalts[i];
        }
    }
    suHalts = uKept;
    if (bLive || suHalts >= kMaxHalts)
    {
        EawLog("galactic income halt refused at %s source %u: %s", GalacticSim::PlanetName(uPlanet), uSource,
               bLive ? "that source already halts it" : "the table is full");
        return;
    }
    Halt& kHalt = sakHalts[suHalts++];
    kHalt.uPlanet = uPlanet;
    kHalt.uSource = uSource;
    kHalt.uSerial = uSerial;
    kHalt.uExpired = uNow + (unsigned int)dFrames;
    EawLog("galactic income halt %s source %u frames %u to %u", GalacticSim::PlanetName(uPlanet), uSource,
           uNow, kHalt.uExpired);
}

bool GalacticEconomy::IncomeHalted(unsigned int uPlanet)
{
    const unsigned int uNow = GalacticClock::ModeFrame();
    for (unsigned int i = 0; i < suHalts; ++i)
    {
        if (sakHalts[i].uPlanet == uPlanet && uNow < sakHalts[i].uExpired)
        {
            return true;
        }
    }
    return false;
}

void GalacticEconomy::ServiceGambling()
{
    if (!spGambling)
    {
        return;
    }
    const unsigned int uMode = GalacticClock::ModeFrame();
    unsigned int uNext = 0;
    GambleData kData;
    const unsigned int uObjects = GalacticSim::Objects();
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        const Object uType = kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
        if (kObject.bAlive && kObject.uPlanet < uPlanets && GambleOf(uType, &kData, false))
        {
            Gather(i, kObject.uPlanet, uType, kObject.iOwner, false, kData, uMode, &uNext);
        }
    }
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (!kPlanet.bBackground && !kPlanet.bDestroyed && GambleOf(kPlanet.uType, &kData, false))
        {
            Gather(kPlanetGamble | p, p, kPlanet.uType, kPlanet.iOwner, true, kData, uMode, &uNext);
        }
    }
    for (unsigned int i = 0; i < spGambling->uRows; ++i)
    {
        const Gamble& kOld = spGambling->akRows[i];
        bool bKept = false;
        for (unsigned int n = 0; n < uNext && !bKept; ++n)
        {
            bKept = spGambling->akNext[n].uSource == kOld.uSource && spGambling->akNext[n].uSerial == kOld.uSerial;
        }
        if (!bKept)
        {
            EawLog("galactic gambling source ended %s %s source %u frame %u", GalacticSim::PlanetName(kOld.uPlanet),
                   FocDatabase::Name(kOld.uType), kOld.uSource, uMode);
        }
    }
    spGambling->bFull = uNext >= kMaxGambling && spGambling->bFull;
    memcpy(spGambling->akRows, spGambling->akNext, uNext * sizeof(Gamble));
    spGambling->uRows = uNext;
}

bool GalacticEconomy::Fiscal(float* pfPaid)
{
    const unsigned int uMode = GalacticClock::ModeFrame();
    if (uMode < skWindow.uEnd)
    {
        return false;
    }
    if (spLedger)
    {
        memset(spLedger, 0, sizeof(Ledger));
        spLedger->uCycle = skWindow.uNumber;
    }
    const unsigned int uPlayers = GalacticSim::Players();
    for (unsigned int p = 0; p < uPlayers; ++p)
    {
        const float fIncome = PlayerIncomeOf((int)p, true);
        pfPaid[p] = fIncome;
        if (fIncome == 0.0f)
        {
            continue;
        }
        AdjustCredits((int)p, fIncome, false);
        EawLog("galactic fiscal %u cycle %u %s %+.9g = %.9g", uMode, skWindow.uNumber,
               FocDatabase::Name(GalacticSim::Player(p).uFaction), fIncome, GalacticSim::Player(p).fCredits);
    }
    Reroll();
    skWindow.uStart = skWindow.uEnd;
    skWindow.uEnd += skWindow.uFrames;
    ++skWindow.uNumber;
    GalacticVictory::Fiscal();
    GalacticSim::Emit("fiscal");
    return true;
}

float GalacticEconomy::Curve(float fControl)
{
    const GalacticSim::Constants& kConstants = GalacticSim::TheConstants();
    const unsigned int uPoints = kConstants.uCurve;
    if (uPoints < 2 || !(fControl >= kConstants.afCurveX[0]) || fControl > kConstants.afCurveX[uPoints - 1])
    {
        return 0.0f;
    }
    unsigned int i = 1;
    while (fControl > kConstants.afCurveX[i])
    {
        ++i;
    }
    const float fSpan = Fround(kConstants.afCurveX[i] - kConstants.afCurveX[i - 1]);
    if (!(fSpan > 0.0f))
    {
        return kConstants.afCurveY[i];
    }
    const float fRise = Fround(kConstants.afCurveY[i] - kConstants.afCurveY[i - 1]);
    const float fRun = Fround(fControl - kConstants.afCurveX[i - 1]);
    return Fround(kConstants.afCurveY[i - 1] + Fround(Fround(fRise * fRun) / fSpan));
}

unsigned int GalacticEconomy::PlanetTerms(unsigned int uPlanet, Term* pOut, unsigned int uMax)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.iOwner < 0 || IncomeHalted(uPlanet))
    {
        return 0;
    }
    unsigned int uTerms = 0;
    const auto fnTerm = [&](const char* pcLabel, Object uType, float fValue) {
        if (fValue != 0.0f && uTerms < uMax)
        {
            pOut[uTerms].pcLabel = pcLabel;
            pOut[uTerms].uType = uType;
            pOut[uTerms].fValue = fValue;
            ++uTerms;
        }
    };
    const Object uType = kPlanet.uType;
    const float fBasic = BasicOf(kPlanet);
    const int iPolitical = PoliticalOf(kPlanet);
    const Object uPolitical = FactionOf(iPolitical);
    fnTerm("TEXT_ECONOMY_BASE_INCOME", kNone, BaseIncome(uPlanet, kPlanet, fBasic));
    const float fAlignment = AlignmentIncome(uType, uPolitical, fBasic);
    fnTerm(fAlignment > 0.0f ? "TEXT_INCOME_FORCE_ALIGNMENT" : "TEXT_INCOME_FORCE_OPPOSITION", kNone, fAlignment);
    fnTerm("TEXT_INCOME_POLITICAL_CONTROL", kNone, PoliticalIncome(kPlanet, uPolitical, fBasic));
    fnTerm("TEXT_ECONOMY_TRADE_ROUTES", kNone, TradeIncome(uPlanet, iPolitical, fBasic));
    const bool bMining = MiningColony(uType);
    ForEachPlanetIncomeAbility(kPlanet, [&](FocDatabase::Node uAbility) {
        fnTerm(0, uType, AbilityIncome(uAbility, fBasic, bMining));
    });
    ForEachIncomeObject(uPlanet, [&](unsigned int, Object uShown) {
        GalacticTypes::ForEachMemberAbility(uShown, "Planet_Income_Bonus_Ability", true, [&](FocDatabase::Node uAbility) {
            fnTerm(0, uShown, AbilityIncome(uAbility, fBasic, bMining));
        });
    });
    ForEachGamble(uPlanet, [&](const Gamble& kRow) { fnTerm(0, kRow.uType, kRow.fIncome); });
    const float fGross = PlanetGrossOf(uPlanet, false);
    fnTerm("TEXT_INCOME_SMUGGLER", kNone, -SiphonedIncome(uPlanet, fGross, false));
    return uTerms;
}

bool GalacticEconomy::SummaryIncome(unsigned int uPlanet, float* pfBasic, float* pfTrade, Source* pOut,
                                    unsigned int uMax, unsigned int* puSources)
{
    *puSources = 0;
    if (uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.iOwner < 0)
    {
        return false;
    }
    const float fBasic = BasicOf(kPlanet);
    *pfBasic = fBasic;
    *pfTrade = TradeIncome(uPlanet, PoliticalOf(kPlanet), fBasic);
    const bool bMining = MiningColony(kPlanet.uType);
    unsigned int uPlanetAbility = 0;
    ForEachPlanetIncomeAbility(kPlanet, [&](FocDatabase::Node uNode) {
        if (*puSources < uMax)
        {
            Source& k = pOut[(*puSources)++];
            k.uObject = GalacticEconomy::kPlanetSourceObject;
            k.uType = kPlanet.uType;
            k.uAbility = uPlanetAbility;
            k.fIncome = AbilityIncome(uNode, fBasic, bMining);
            k.bMining = FacilityText(uNode);
        }
        ++uPlanetAbility;
    });
    ForEachIncomeObject(uPlanet, [&](unsigned int i, Object uShown) {
        bool bFacility = false;
        GalacticTypes::ForEachMemberAbility(uShown, "Planet_Income_Bonus_Ability", true, [&](FocDatabase::Node uAbility) {
            bFacility = bFacility || FacilityText(uAbility);
        });
        unsigned int uAbility = 0;
        GalacticTypes::ForEachMemberAbility(uShown, "Planet_Income_Bonus_Ability", true, [&](FocDatabase::Node uNode) {
            if (*puSources < uMax)
            {
                Source& k = pOut[(*puSources)++];
                k.uObject = i;
                k.uType = uShown;
                k.uAbility = uAbility;
                k.fIncome = AbilityIncome(uNode, fBasic, bMining);
                k.bMining = bFacility;
            }
            ++uAbility;
        });
    });
    return true;
}

float GalacticEconomy::PlanetSourceIncome(unsigned int uPlanet, bool* pbFound)
{
    *pbFound = false;
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0.0f;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const float fBasic = BasicOf(kPlanet);
    const bool bMining = MiningColony(kPlanet.uType);
    float fTotal = 0.0f;
    ForEachPlanetIncomeAbility(kPlanet, [&](FocDatabase::Node uAbility) {
        *pbFound = true;
        fTotal = Fround(fTotal + AbilityIncome(uAbility, fBasic, bMining));
    });
    return fTotal;
}

float GalacticEconomy::PlanetIncome(unsigned int uPlanet)
{
    return PlanetIncomeOf(uPlanet, false);
}

float GalacticEconomy::PlanetGross(unsigned int uPlanet)
{
    return PlanetGrossOf(uPlanet, false);
}

float GalacticEconomy::SiphonedFrom(unsigned int uPlanet, int iPlayer)
{
    return SiphonIncome(uPlanet, iPlayer, false);
}

bool GalacticEconomy::Earns(int iPlayer)
{
    return ::Earns(FactionOf(iPlayer));
}

float GalacticEconomy::PlayerIncome(int iPlayer)
{
    return PlayerIncomeOf(iPlayer, false);
}

float GalacticEconomy::Cap(int iPlayer)
{
    const float fPerPlanet = GalacticSim::TheConstants().fCapPerPlanet;
    if (fPerPlanet < 0.0f)
    {
        return -1.0f;
    }
    unsigned int uOwned = 0;
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int i = 0; i < uPlanets; ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        uOwned += (!kPlanet.bBackground && kPlanet.iOwner == iPlayer) ? 1 : 0;
    }
    return Fround((float)(uOwned > 1 ? uOwned : 1) * fPerPlanet);
}

void GalacticEconomy::AdjustCredits(int iPlayer, float fAmount, bool bWindfall)
{
    if (iPlayer < 0 || (unsigned int)iPlayer >= GalacticSim::Players())
    {
        return;
    }
    GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer((unsigned int)iPlayer);
    if (fAmount > 0.0f && !GalacticAiData::HumanSeat(iPlayer))
    {
        fAmount = Fround(fAmount * GalacticSim::Start().kDifficulty.fCreditMultiplier);
    }
    else if (fAmount > 0.0f)
    {
        fAmount = Fround(fAmount * GalacticAiData::Get_Difficulty_Adjustment(iPlayer).dCredits);
    }
    const float fBefore = kPlayer.fCredits;
    float fCredits = Fround(fBefore + fAmount);
    const float fCap = Cap(iPlayer);
    if (fCap >= 0.0f && fCredits > fCap)
    {
        fCredits = fCap;
    }
    kPlayer.fCredits = fCredits > 0.0f ? fCredits : 0.0f;
    if (bWindfall)
    {
        GalacticAi::Windfall(iPlayer, Fround(kPlayer.fCredits - fBefore));
    }
    GalacticVictory::Credits(iPlayer);
    if (fAmount != 0.0f)
    {
        GalacticStory::CreditsChanged(iPlayer);
    }
}

void GalacticEconomy::RefreshCaps()
{
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer(p);
        const float fCap = Cap((int)p);
        if (fCap >= 0.0f && kPlayer.fCredits > fCap)
        {
            EawLog("galactic cap %s %.9g -> %.9g", FocDatabase::Name(kPlayer.uFaction), kPlayer.fCredits, fCap);
            kPlayer.fCredits = fCap;
        }
    }
}

void GalacticEconomy::Rebind(unsigned int uPlanet, int iOldOwner, int iNewOwner)
{
    if (iOldOwner == iNewOwner)
    {
        return;
    }
    unsigned int uWithdrawn = 0;
    unsigned int uRestored = 0;
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        GalacticSim::SimObject& kObject = GalacticSim::EditObject(i);
        if (!kObject.bAlive || kObject.uPlanet != uPlanet)
        {
            continue;
        }
        if (kObject.iOwner == iNewOwner)
        {
            uRestored += kObject.bWithdrawn ? 1 : 0;
            kObject.bWithdrawn = false;
        }
        else if (!kObject.bWithdrawn && (iOldOwner < 0 || kObject.iOwner == iOldOwner))
        {
            kObject.bWithdrawn = true;
            ++uWithdrawn;
        }
    }
    if (uWithdrawn || uRestored)
    {
        EawLog("galactic income sources %s withdrawn %u restored %u", GalacticSim::PlanetName(uPlanet), uWithdrawn,
               uRestored);
    }
}

unsigned int GalacticEconomy::Cycle()
{
    return skWindow.uNumber;
}

unsigned int GalacticEconomy::CycleFrames()
{
    return skWindow.uFrames;
}

unsigned int GalacticEconomy::LedgerCycle()
{
    return spLedger ? spLedger->uCycle : 0;
}

const GalacticEconomy::CycleRow* GalacticEconomy::LedgerRow(unsigned int uPlanet)
{
    return spLedger && uPlanet < GalacticSim::Planets() ? &spLedger->akRows[uPlanet] : 0;
}

unsigned int GalacticEconomy::PipLevel()
{
    const unsigned int uMode = GalacticClock::ModeFrame();
    if (uMode <= skWindow.uStart || !skWindow.uFrames)
    {
        return 0;
    }
    const unsigned long long uLevel = 10ull * (uMode - skWindow.uStart) / skWindow.uFrames;
    return uLevel > 9 ? 9u : (unsigned int)uLevel;
}
