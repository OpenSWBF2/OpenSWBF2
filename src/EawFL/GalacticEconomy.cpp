#include "EawFL/GalacticEconomy.h"

#include "EawFL/EawCore.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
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

float GamblingIncome(unsigned int, float)
{
    return 0.0f;
}

float SiphonedIncome(unsigned int, float)
{
    return 0.0f;
}

float CorruptionIncome(unsigned int, int)
{
    return 0.0f;
}

float SiphonIncome(unsigned int, int)
{
    return 0.0f;
}

float PiracyIncome(unsigned int, int, bool)
{
    return 0.0f;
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

float StructureIncome(unsigned int uPlanet, Object uPlanetType, float fBasic)
{
    const bool bMining = FocDatabase::GetBool(uPlanetType, "Planet_Is_Mining_Colony", false);
    float fTotal = 0.0f;
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.uPlanet != uPlanet || !kObject.bAlive || kObject.bWithdrawn)
        {
            continue;
        }
        const Object uType = kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
        const auto fnBonus = [&](FocDatabase::Node uAbility) {
            const float fPercent = GalacticTypes::NodeFloat(uAbility, "Percentage_Income_Modifier", 0.0f);
            const float fAbsolute = GalacticTypes::NodeFloat(uAbility, "Absolute_Income_Modifier", 0.0f);
            const float fMining =
                bMining ? GalacticTypes::NodeFloat(uAbility, "Additional_Multiplier_On_Mining_Colonies", 1.0f) : 1.0f;
            fTotal = Fround(fTotal + Fround(Fround(Fround(fBasic * fPercent) + fAbsolute) * fMining));
        };
        GalacticTypes::ForEachMemberAbility(uType, "Planet_Income_Bonus_Ability", true, fnBonus);
    }
    return fTotal;
}

float PlanetIncomeOf(unsigned int uPlanet, bool bCommit)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0.0f;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.iOwner < 0)
    {
        return 0.0f;
    }
    const Object uType = kPlanet.uType;
    const float fBasic = FocDatabase::GetFloat(
        uType, kPlanet.bDestroyed ? "Planet_Destroyed_Credit_Value" : "Planet_Credit_Value", 0.0f);
    const int iPolitical = kPlanet.iControlPlayer >= 0 ? kPlanet.iControlPlayer : kPlanet.iOwner;
    const Object uPolitical = FactionOf(iPolitical);
    float fTotal = Fround(fBasic * kPlanet.fBlackMarket);
    fTotal = Fround(fTotal + GamblingIncome(uPlanet, fBasic));
    fTotal = Fround(fTotal + AlignmentIncome(uType, uPolitical, fBasic));
    float fPolitical = kPlanet.fPolitical;
    if (uPolitical != kNone && !Neutral(uPolitical))
    {
        const float fCurve = GalacticEconomy::Curve(kPlanet.fControl);
        if (fCurve > 0.0f)
        {
            fPolitical = Fround(fBasic * Fround(fCurve - 1.0f));
        }
    }
    if (bCommit)
    {
        GalacticSim::EditPlanet(uPlanet).fPolitical = fPolitical;
    }
    fTotal = Fround(fTotal + fPolitical);
    fTotal = Fround(fTotal + TradeIncome(uPlanet, iPolitical, fBasic));
    fTotal = Fround(fTotal + StructureIncome(uPlanet, uType, fBasic));
    return Fround(fTotal - SiphonedIncome(uPlanet, fTotal));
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
        if (GalacticSim::Planet(i).iOwner == iPlayer)
        {
            fTotal = Fround(fTotal + PlanetIncomeOf(i, bCommit));
        }
        else
        {
            fTotal = Fround(fTotal + CorruptionIncome(i, iPlayer));
        }
        fTotal = Fround(fTotal + SiphonIncome(i, iPlayer));
        fTotal = Fround(fTotal + PiracyIncome(i, iPlayer, false));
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
        EawLog("galactic black market %s %.9g draws %u", FocDatabase::Name(kPlanet.uType), kPlanet.fBlackMarket,
               GalacticRandom::Draws());
    }
}
}

void GalacticEconomy::Begin()
{
    const double dFrames =
        JsMath::RoundHalfAway((double)GalacticSim::TheConstants().fFiscalSeconds * GalacticClock::kLogicFps);
    skWindow.uFrames = dFrames < 1.0 ? 1u : (dFrames > 1.0e9 ? 1000000000u : (unsigned int)dFrames);
    skWindow.uStart = 0;
    skWindow.uEnd = skWindow.uFrames;
    skWindow.uNumber = 1;
    EawLog("galactic fiscal window: %u frames, start %u end %u cycle %u, AI credit multiplier %.9g", skWindow.uFrames,
           skWindow.uStart, skWindow.uEnd, skWindow.uNumber, GalacticSim::Start().kDifficulty.fCreditMultiplier);
}

void GalacticEconomy::Fiscal()
{
    const unsigned int uMode = GalacticClock::ModeFrame();
    if (uMode < skWindow.uEnd)
    {
        return;
    }
    const unsigned int uPlayers = GalacticSim::Players();
    for (unsigned int p = 0; p < uPlayers; ++p)
    {
        const float fIncome = PlayerIncomeOf((int)p, true);
        if (fIncome == 0.0f)
        {
            continue;
        }
        AdjustCredits((int)p, fIncome);
        EawLog("galactic fiscal %u cycle %u %s %+.9g = %.9g", uMode, skWindow.uNumber,
               FocDatabase::Name(GalacticSim::Player(p).uFaction), fIncome, GalacticSim::Player(p).fCredits);
    }
    Reroll();
    skWindow.uStart = skWindow.uEnd;
    skWindow.uEnd += skWindow.uFrames;
    ++skWindow.uNumber;
    GalacticVictory::Fiscal();
    GalacticSim::Emit("fiscal");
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

float GalacticEconomy::PlanetIncome(unsigned int uPlanet)
{
    return PlanetIncomeOf(uPlanet, false);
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

void GalacticEconomy::AdjustCredits(int iPlayer, float fAmount)
{
    if (iPlayer < 0 || (unsigned int)iPlayer >= GalacticSim::Players())
    {
        return;
    }
    GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer((unsigned int)iPlayer);
    if (fAmount > 0.0f && !kPlayer.bHuman)
    {
        fAmount = Fround(fAmount * GalacticSim::Start().kDifficulty.fCreditMultiplier);
    }
    float fCredits = Fround(kPlayer.fCredits + fAmount);
    const float fCap = Cap(iPlayer);
    if (fCap >= 0.0f && fCredits > fCap)
    {
        fCredits = fCap;
    }
    kPlayer.fCredits = fCredits > 0.0f ? fCredits : 0.0f;
    GalacticVictory::Credits(iPlayer);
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
