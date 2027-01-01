#include "unit/galactic_testing.h"

#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticRandom.h"

using namespace GalacticTesting;

namespace
{
const char* const kpcGateways = "Sandbox_Gateways_Underworld";

float OwnedIncome(unsigned int uPlayer)
{
    float fTotal = 0.0f;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        if (GalacticSim::Planet(i).iOwner == (int)uPlayer)
        {
            fTotal += GalacticEconomy::PlanetIncome(i);
        }
    }
    return fTotal;
}

float Pool(unsigned int uPlanet)
{
    return GalacticCorruption::SiteOf(uPlanet)->fPiracy;
}

float Gamble(unsigned int uPlanet, FocDatabase::Object uArena)
{
    GalacticEconomy::Term akTerms[32];
    const unsigned int uTerms = GalacticEconomy::PlanetTerms(uPlanet, akTerms, 32);
    for (unsigned int i = 0; i < uTerms; ++i)
    {
        if (akTerms[i].uType == uArena)
        {
            return akTerms[i].fValue;
        }
    }
    return 0.0f;
}
}

TEST_CASE_NAMED(FGalacticIncomeShare, "Unit::GalacticIncome::beneficiary share uses the corruption type factor", "[EngineFilter]")
{
    const float fRacketeering = 4.5f;
    const float fKidnapping = 0.4f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int auPlanet[2] = {PlanetOf("Thyferra"), PlanetOf("Carida")};
    CHECK(GalacticEconomy::PlayerIncome((int)uZann) == doctest::Approx(OwnedIncome(uZann)));

    Corrupt(auPlanet[0], GalacticCorruption::kRacketeering);
    CHECK(GalacticEconomy::PlayerIncome((int)uZann) ==
          doctest::Approx(OwnedIncome(uZann) + GalacticEconomy::PlanetGross(auPlanet[0]) * fRacketeering));
    Corrupt(auPlanet[1], GalacticCorruption::kKidnapping);
    CHECK(GalacticEconomy::PlayerIncome((int)uZann) ==
          doctest::Approx(OwnedIncome(uZann) + GalacticEconomy::PlanetGross(auPlanet[0]) * fRacketeering +
                          GalacticEconomy::PlanetGross(auPlanet[1]) * fKidnapping));

    for (unsigned int i = 0; i < 2; ++i)
    {
        REQUIRE(GalacticEconomy::PlanetGross(auPlanet[i]) > 0.0f);
        CHECK(GalacticEconomy::PlanetIncome(auPlanet[i]) == GalacticEconomy::PlanetGross(auPlanet[i]));
    }
    CHECK(GalacticEconomy::PlayerIncome((int)uEmpire) == doctest::Approx(OwnedIncome(uEmpire)));
}

TEST_CASE_NAMED(FGalacticIncomePiracy, "Unit::GalacticIncome::piracy accrues on hostile departure and pays once", "[EngineFilter]")
{
    const float fValue = 50.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    Corrupt(uAnaxes, GalacticCorruption::kPiracy);
    CHECK(Pool(uAnaxes) == 0.0f);

    const unsigned int uOwn = Detach(Place(uAnaxes, uZann, "Tartan_Patrol_Cruiser"));
    Move(uOwn, PlanetOf("Kuat"));
    REQUIRE(GalacticFleets::At(uOwn).bOnLeg);
    CHECK(Pool(uAnaxes) == 0.0f);
    const unsigned int uHostile = Detach(Place(uAnaxes, PlayerOf("Empire"), "Tartan_Patrol_Cruiser"));
    Move(uHostile, PlanetOf("Coruscant"));
    REQUIRE(GalacticFleets::At(uHostile).bOnLeg);
    CHECK(Pool(uAnaxes) == fValue);

    const unsigned int uCycle = GalacticEconomy::Cycle();
    while (GalacticEconomy::Cycle() == uCycle)
    {
        CHECK(Pool(uAnaxes) == fValue);
        Step();
    }
    CHECK(GalacticEconomy::LedgerRow(uAnaxes)->fPiracy == fValue);
    CHECK(Pool(uAnaxes) == 0.0f);
}

TEST_CASE_NAMED(FGalacticIncomeSiphon, "Unit::GalacticIncome::siphon outlives its end only on a corrupted planet", "[EngineFilter]")
{
    const float fFraction = 0.25f;
    const float fStart = 1000.0f;
    const unsigned int uFrames = 5;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uClean = PlanetOf("Thyferra");
    const unsigned int uDirty = PlanetOf("Carida");
    const unsigned int uActor = Place(uClean, uRebel, "Smuggler_Team_R");
    Corrupt(uDirty, GalacticCorruption::kBribery);
    const unsigned int uEnd = GalacticClock::ModeFrame() + uFrames;
    GalacticCorruption::SetSiphon(uClean, (int)uRebel, uActor, fFraction, uEnd);
    GalacticCorruption::SetSiphon(uDirty, (int)uRebel, uActor, fFraction, uEnd);

    Step(uFrames);
    REQUIRE(GalacticClock::ModeFrame() == uEnd);
    CHECK(GalacticEconomy::SiphonedFrom(uClean, (int)uRebel) ==
          doctest::Approx(GalacticEconomy::PlanetGross(uClean) * fFraction));
    Step();
    CHECK(GalacticEconomy::SiphonedFrom(uClean, (int)uRebel) == 0.0f);
    CHECK(GalacticEconomy::PlanetIncome(uClean) == GalacticEconomy::PlanetGross(uClean));
    CHECK(GalacticEconomy::SiphonedFrom(uDirty, (int)uRebel) ==
          doctest::Approx(GalacticEconomy::PlanetGross(uDirty) * fFraction));
    CHECK(GalacticEconomy::PlanetIncome(uDirty) ==
          doctest::Approx(GalacticEconomy::PlanetGross(uDirty) * (1.0f - fFraction)));

    const float fSiphon = GalacticEconomy::SiphonedFrom(uDirty, (int)uRebel);
    SetCredits(uRebel, fStart);
    StepCycle();
    CHECK(GalacticCorruption::SiphonTo(uClean) == -1);
    CHECK(GalacticEconomy::LedgerRow(uClean)->fSiphon == 0.0f);
    CHECK(GalacticEconomy::LedgerRow(uDirty)->fSiphon == doctest::Approx(fSiphon));
    CHECK(Credits(uRebel) == doctest::Approx(fStart + OwnedIncome(uRebel) + fSiphon));

    GalacticPolitics::ForceOwner(uDirty, (int)uRebel, 5.0f);
    CHECK(GalacticCorruption::SiphonTo(uDirty) == -1);
}

TEST_CASE_NAMED(FGalacticIncomeGambling, "Unit::GalacticIncome::gambling rerolls every 900 frames inside its range", "[EngineFilter]")
{
    const unsigned int uInterval = 900;
    const double dChance = 0.80;
    const double dMin = -0.20;
    const double dMax = 0.60;
    const unsigned int uRolls = 2;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uNaboo = PlanetOf("Naboo");
    const FocDatabase::Object uArena = TypeOf("Ground_Grand_Arena");
    Place(uNaboo, PlayerOf("Rebel"), "Ground_Grand_Arena");
    const double dBasic = FocDatabase::GetFloat(GalacticSim::Planet(uNaboo).uType, "Planet_Credit_Value", 0.0f);
    REQUIRE(dBasic > 0.0);

    const unsigned int uPlaced = GalacticClock::ModeFrame();
    unsigned int uLast = 0;
    float fHeld = 0.0f;
    unsigned int uSeen = 0;
    for (unsigned int i = 0; i <= uInterval * uRolls && uSeen < uRolls; ++i)
    {
        const unsigned int uFrame = GalacticClock::ModeFrame();
        const unsigned int uState = GalacticRandom::State();
        const unsigned int uDraws = GalacticRandom::Draws();
        Step();
        const float fNow = Gamble(uNaboo, uArena);
        if (fNow == fHeld)
        {
            continue;
        }
        const unsigned int uAfter = GalacticRandom::State();
        const unsigned int uDrawn = GalacticRandom::Draws();
        REQUIRE(uDrawn == uDraws + 2);
        GalacticRandom::Restore(uState, uDraws);
        const double dWin = GalacticRandom::Next() / 32767.0;
        const double dUnit = GalacticRandom::Next() / 32767.0;
        GalacticRandom::Restore(uAfter, uDrawn);
        const double dLow = dWin < dChance ? 0.0 : dMin;
        const double dHigh = dWin < dChance ? dMax : 0.0;
        CHECK(fNow == doctest::Approx(dBasic * (dLow + (dHigh - dLow) * dUnit)));
        if (uSeen == 0)
        {
            CHECK(uFrame - uPlaced <= uInterval);
        }
        else
        {
            CHECK(uFrame - uLast == uInterval);
        }
        fHeld = fNow;
        uLast = uFrame;
        ++uSeen;
    }
    CHECK(uSeen == uRolls);
}
