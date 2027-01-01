#include "unit/galactic_testing.h"

#include <vector>

#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"

using namespace GalacticTesting;

namespace
{
const char* const kpcGateways = "Sandbox_Gateways_Underworld";

void Cleanse(unsigned int uPlanet)
{
    const unsigned int uShortestRemoval = 3;
    REQUIRE(GalacticCorruption::BeginRemoval(uPlanet, 0.0f));
    Step(uShortestRemoval + 1);
    REQUIRE(GalacticCorruption::Current(uPlanet) == GalacticCorruption::kNone);
}

GalacticCorruption::Check OfferedRow(unsigned int uPlayer, unsigned int uPlanet, unsigned int uActor,
                                     unsigned int uRow, int iType, float fPrice)
{
    Order(uActor, uPlanet, GalacticAbilities::kCorrupt);
    const GalacticCorruption::Offer* const pOffer = GalacticCorruption::OfferOf((int)uPlayer);
    REQUIRE(pOffer);
    REQUIRE(pOffer->uActor == uActor);
    REQUIRE(uRow < pOffer->uRows);
    CHECK(pOffer->akRows[uRow].iType == iType);
    CHECK(pOffer->akRows[uRow].fPrice == fPrice);
    GalacticCorruption::Check kCheck;
    REQUIRE(GalacticCorruption::Evaluate((int)uPlayer, uPlanet, pOffer->akRows[uRow], &kCheck));
    return kCheck;
}
}

TEST_CASE_NAMED(FGalacticCorruptionDirect, "Unit::GalacticCorruption::direct path debits and completes in 150 frames", "[EngineFilter]")
{
    const float fStart = 2000.0f;
    const float fPrice = 1300.0f;
    const float fReward = 7500.0f;
    const unsigned int uFrames = 150;
    Conquest kConquest(kpcGateways);
    kConquest.Discover("Underworld", "Thyferra");
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    const unsigned int uTyber = Place(PlanetOf("Wayland"), uZann, "Tyber_Zann_Team");
    const unsigned int uSaboteur = Place(uThyferra, uZann, "Underworld_Saboteur_Team");
    SetCredits(uZann, fStart);

    const unsigned int uHoth = PlanetOf("Hoth");
    REQUIRE(!GalacticFog::Discovered(uHoth, (int)uZann));
    Order(Place(uHoth, uZann, "Underworld_Saboteur_Team"), uHoth, GalacticAbilities::kCorrupt);
    CHECK(!GalacticCorruption::OfferOf((int)uZann));

    CHECK(OfferedRow(uZann, uThyferra, uSaboteur, 0, GalacticCorruption::kKidnapping, fPrice).bEnabled);
    Choose(uSaboteur, 0);
    CHECK(Credits(uZann) == fStart - fPrice);
    CHECK(!GalacticSim::ObjectAt(uSaboteur).bAlive);
    CHECK(GalacticSim::ObjectAt(uTyber).bAlive);

    Step(uFrames - 1);
    CHECK(GalacticCorruption::Current(uThyferra) == GalacticCorruption::kNone);
    CHECK(Credits(uZann) == fStart - fPrice);
    Step();
    CHECK(GalacticCorruption::Current(uThyferra) == GalacticCorruption::kKidnapping);
    CHECK(Credits(uZann) == fStart - fPrice + fReward);
}

TEST_CASE_NAMED(FGalacticCorruptionPrerequisite, "Unit::GalacticCorruption::mercenary prerequisite is spent and a finished mission opens the next", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Discover("Underworld", "Thyferra");
    kConquest.Discover("Underworld", "Tatooine");
    kConquest.Discover("Underworld", "Jabiim");
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    const unsigned int uTatooine = PlanetOf("Tatooine");
    Place(PlanetOf("Wayland"), uZann, "Tyber_Zann_Team");
    const unsigned int uFirst = Place(uThyferra, uZann, "Underworld_Saboteur_Team");
    const unsigned int uSecond = Place(uTatooine, uZann, "Underworld_Saboteur_Team");

    GalacticCorruption::Check kCheck = OfferedRow(uZann, uTatooine, uSecond, 0, GalacticCorruption::kBribery, 500.0f);
    CHECK(!kCheck.bEnabled);
    CHECK(!kCheck.bMissions);
    CHECK(kCheck.bCredits);
    CHECK(kCheck.bUnits);

    Order(uFirst, uThyferra, GalacticAbilities::kCorrupt);
    Choose(uFirst, 0);
    REQUIRE(GalacticCorruption::Target(uThyferra) == GalacticCorruption::kKidnapping);
    CHECK(OfferedRow(uZann, uTatooine, uSecond, 0, GalacticCorruption::kBribery, 500.0f).bEnabled);

    const FocDatabase::Object uSkipray = TypeOf("Skipray_Squadron");
    std::vector<unsigned int> kHolders;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uType == uSkipray && kObject.iOwner == (int)uZann)
        {
            kHolders.push_back(i);
        }
    }
    REQUIRE(kHolders.size() > 1);
    const unsigned int uState = GalacticRandom::State();
    const unsigned int uRolls = GalacticRandom::Draws();
    unsigned int uDrawn = 0;
    unsigned int uHeaviest = 0;
    for (size_t i = 0; i < kHolders.size(); ++i)
    {
        const unsigned int uWeight = GalacticRandom::Index(32768);
        if (uWeight >= uHeaviest)
        {
            uHeaviest = uWeight;
            uDrawn = kHolders[i];
        }
    }
    GalacticRandom::Restore(uState, uRolls);

    Choose(uSecond, 0);
    REQUIRE(GalacticCorruption::Target(uTatooine) == GalacticCorruption::kBribery);
    for (size_t i = 0; i < kHolders.size(); ++i)
    {
        CAPTURE(kHolders[i]);
        CHECK(GalacticSim::ObjectAt(kHolders[i]).bAlive == (kHolders[i] != uDrawn));
    }

    const FocDatabase::Object uMerc = TypeOf("Underworld_Merc_Squad");
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && (kObject.uType == uMerc || kObject.uCarries == uMerc) && kObject.iOwner == (int)uZann)
        {
            GalacticAbilities::Consume(i, kObject.uPlanet);
        }
    }
    const unsigned int uJabiim = PlanetOf("Jabiim");
    const unsigned int uWayland = PlanetOf("Wayland");
    const unsigned int uThird = Place(uJabiim, uZann, "Underworld_Saboteur_Team");
    const unsigned int uSquad = Place(uWayland, uZann, "Underworld_Merc_Squad");
    kCheck = OfferedRow(uZann, uJabiim, uThird, 1, GalacticCorruption::kCorruptMilitia, 600.0f);
    CHECK(kCheck.uHaveUnits == 1);
    CHECK(kCheck.uNeedUnits == 2);
    CHECK(kCheck.bMissions);
    CHECK(!kCheck.bEnabled);
    const unsigned int uOtherSquad = Place(uWayland, uZann, "Underworld_Merc_Squad");
    kCheck = OfferedRow(uZann, uJabiim, uThird, 1, GalacticCorruption::kCorruptMilitia, 600.0f);
    CHECK(kCheck.uHaveUnits == 2);
    CHECK(kCheck.bEnabled);
    Choose(uThird, 1);
    CHECK(GalacticCorruption::Target(uJabiim) == GalacticCorruption::kCorruptMilitia);
    CHECK(!GalacticSim::ObjectAt(uSquad).bAlive);
    CHECK(!GalacticSim::ObjectAt(uOtherSquad).bAlive);
}

TEST_CASE_NAMED(FGalacticCorruptionUnlock, "Unit::GalacticCorruption::piracy unlock stays with the last planet that grants it", "[EngineFilter]")
{
    const std::string sTartan = "Tartan_Underworld";
    Overlay kOverlay;
    std::string sPlanets = kOverlay.Retail("Planets.xml");
    const size_t uGrant = sPlanets.find(sTartan, sPlanets.find("<Planet Name=\"Mandalore\""));
    REQUIRE(uGrant != std::string::npos);
    kOverlay.Write("Planets.xml", sPlanets.replace(uGrant, sTartan.size(), "Broadside_Underworld"));
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const int iZann = (int)PlayerOf("Underworld");
    const unsigned int uMandalore = PlanetOf("Mandalore");
    const unsigned int uBespin = PlanetOf("Bespin");
    const unsigned int uWayland = PlanetOf("Wayland");
    const FocDatabase::Object uBroadside = TypeOf("Broadside_Underworld");
    const auto fnGate = [&]() {
        return GalacticProduction::Admit(iZann, uWayland, uBroadside, GalacticProduction::kSpace);
    };

    CHECK(fnGate() == GalacticProduction::kGateTech);
    Corrupt(uBespin, GalacticCorruption::kPiracy);
    CHECK(fnGate() == GalacticProduction::kGateNone);
    Corrupt(uMandalore, GalacticCorruption::kPiracy);
    Cleanse(uBespin);
    CHECK(fnGate() == GalacticProduction::kGateNone);
    Cleanse(uMandalore);
    CHECK(fnGate() == GalacticProduction::kGateTech);
}

TEST_CASE_NAMED(FGalacticCorruptionRemoval, "Unit::GalacticCorruption::hero removal charges the multiplied cost and ends in 90 frames", "[EngineFilter]")
{
    const float fStart = 5000.0f;
    const float fPrice = 1500.0f * 0.90f;
    const unsigned int uFrames = 90;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uNaboo = PlanetOf("Naboo");
    const unsigned int uMothma = Place(uNaboo, uRebel, "Mon_Mothma_Team");
    Corrupt(uNaboo, GalacticCorruption::kBribery);
    SetCredits(uRebel, fStart);

    Order(uMothma, uNaboo, GalacticAbilities::kRemove);
    CHECK(Credits(uRebel) == doctest::Approx(fStart - fPrice));
    CHECK(GalacticSim::ObjectAt(uMothma).bAlive);
    Step(uFrames - 1);
    CHECK(GalacticCorruption::Current(uNaboo) == GalacticCorruption::kBribery);
    Step();
    CHECK(GalacticCorruption::Current(uNaboo) == GalacticCorruption::kNone);
    CHECK(GalacticSim::Planet(uNaboo).iOwner == (int)uRebel);
}

TEST_CASE_NAMED(FGalacticCorruptionRevolt, "Unit::GalacticCorruption::militia removal revolts to neutral", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uTatooine = PlanetOf("Tatooine");
    std::vector<unsigned int> kStructures;
    std::vector<unsigned int> kForces;
    unsigned int uLanded = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uTatooine)
        {
            const bool bLanded = kObject.uKind == FocCampaign::kForceGarrison;
            const bool bForce = bLanded || kObject.uKind == FocCampaign::kForceFleet;
            (bForce ? kForces : kStructures).push_back(i);
            uLanded += bLanded ? 1 : 0;
        }
    }
    REQUIRE(kStructures.size() > 0);
    REQUIRE(uLanded > 0);
    REQUIRE(kForces.size() > uLanded);
    REQUIRE(GalacticSim::Planet(uTatooine).iStationLevel == 2);

    Corrupt(uTatooine, GalacticCorruption::kCorruptMilitia);
    Cleanse(uTatooine);
    CHECK(GalacticSim::Planet(uTatooine).iOwner == GalacticPolitics::NeutralPlayer());
    CHECK(GalacticSim::Planet(uTatooine).iStationLevel == 0);
    CHECK(GalacticSim::Planet(uTatooine).uStation == FocDatabase::kNone);
    for (size_t i = 0; i < kStructures.size(); ++i)
    {
        CHECK(!GalacticSim::ObjectAt(kStructures[i]).bAlive);
    }
    for (size_t i = 0; i < kForces.size(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(kForces[i]);
        const char* const pcType = FocDatabase::Name(kObject.uType);
        CAPTURE(pcType);
        CHECK(kObject.bAlive);
        REQUIRE(kObject.uFleet != GalacticFleets::kNoFleet);
        CHECK(GalacticFleets::At(kObject.uFleet).bOnLeg);
    }
}

TEST_CASE_NAMED(FGalacticCorruptionTechnology, "Unit::GalacticCorruption::intimidation suspends the planet technology reduction", "[EngineFilter]")
{
    const float fReduced = 1.0f - 0.15f;
    Conquest kConquest("Sandbox_Origin_Rebel");
    kConquest.Begin();
    const int iEmpire = (int)PlayerOf("Empire");
    const int iRebel = (int)PlayerOf("Rebel");
    const unsigned int uMaw = PlanetOf("The_Maw");
    REQUIRE(GalacticSim::Planet(uMaw).iOwner == iEmpire);

    CHECK(GalacticProduction::TechPriceMultiplier(iEmpire) == doctest::Approx(fReduced));
    Corrupt(uMaw, GalacticCorruption::kIntimidation);
    CHECK(GalacticProduction::TechPriceMultiplier(iEmpire) == 1.0f);
    Cleanse(uMaw);
    CHECK(GalacticProduction::TechPriceMultiplier(iEmpire) == doctest::Approx(fReduced));

    Corrupt(uMaw, GalacticCorruption::kIntimidation);
    GalacticPolitics::ForceOwner(uMaw, iRebel, 5.0f);
    CHECK(GalacticCorruption::Current(uMaw) == GalacticCorruption::kIntimidation);
    CHECK(GalacticProduction::TechPriceMultiplier(iRebel) == doctest::Approx(fReduced));
    CHECK(GalacticProduction::TechPriceMultiplier(iEmpire) == 1.0f);
}
