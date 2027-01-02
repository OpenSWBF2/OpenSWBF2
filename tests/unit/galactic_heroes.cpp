#include "unit/galactic_testing.h"

#include <string.h>

#include <algorithm>
#include <vector>

#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticVictory.h"

using namespace GalacticTesting;

namespace
{
const char* const kpcGateways = "Sandbox_Gateways_Underworld";

int ReturnedAt(const char* pcCompany)
{
    const FocDatabase::Object uType = TypeOf(pcCompany);
    int iPlanet = -1;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && (kObject.uType == uType || kObject.uCarries == uType))
        {
            CHECK(iPlanet == -1);
            iPlanet = (int)kObject.uPlanet;
        }
    }
    return iPlanet;
}

void Revolt(const std::vector<unsigned int>& kPlanets)
{
    for (size_t i = 0; i < kPlanets.size(); ++i)
    {
        REQUIRE(GalacticCorruption::BeginCorruption(kPlanets[i], GalacticCorruption::kCorruptMilitia, 0.0f));
    }
    Step();
    for (size_t i = 0; i < kPlanets.size(); ++i)
    {
        REQUIRE(GalacticCorruption::BeginRemoval(kPlanets[i], 0.0f));
    }
    Step(4);
    for (size_t i = 0; i < kPlanets.size(); ++i)
    {
        REQUIRE(GalacticSim::Planet(kPlanets[i]).iOwner == GalacticPolitics::NeutralPlayer());
    }
}

void AddCapitalContrast()
{
    const char* const pcCapital = "Capital";
    GalacticAutoResolve::BeginContrast();
    REQUIRE(GalacticAutoResolve::AddContrast(pcCapital, false, 0, 0.0));
    REQUIRE(GalacticAutoResolve::AddContrast(pcCapital, false, "AntiCapital", 2.0));
    REQUIRE(GalacticAutoResolve::AddContrast(pcCapital, false, "Corvette", 0.33));
    REQUIRE(GalacticAutoResolve::AddContrast(pcCapital, false, "Frigate", 0.5));
    REQUIRE(GalacticAutoResolve::AddContrast(pcCapital, false, "Fighter", 1.0));
    REQUIRE(GalacticAutoResolve::AddContrast(pcCapital, false, "Bomber", 1.0));
    REQUIRE(GalacticAutoResolve::AddContrast(pcCapital, false, "Capital", 1.0));
    REQUIRE(GalacticAutoResolve::FreezeContrast());
}

unsigned int KillAtKuat(const char* pcFrom, const char* pcOwner, const char* pcHero)
{
    const unsigned int uMaxTravel = 3000;
    const unsigned int uKuat = PlanetOf("Kuat");
    const unsigned int uHero = Place(PlanetOf(pcFrom), PlayerOf(pcOwner), pcHero);
    const unsigned int uFleet = Detach(uHero);
    for (unsigned int i = 0; i < 4; ++i)
    {
        Place(uKuat, PlayerOf("Underworld"), "Kedalbe_Battleship");
    }
    Move(uFleet, uKuat);
    REQUIRE(GalacticFleets::At(uFleet).bOnLeg);
    const unsigned int uRecords = GalacticConflicts::Records();
    unsigned int uFrames = 0;
    while (GalacticConflicts::Records() == uRecords && uFrames < uMaxTravel)
    {
        Step();
        ++uFrames;
    }
    REQUIRE(GalacticConflicts::Records() == uRecords + 1);
    CAPTURE(pcHero);
    REQUIRE(!GalacticSim::ObjectAt(uHero).bAlive);
    REQUIRE(GalacticConflicts::Summaries() == 1);
    GalacticConflicts::SummaryClosed(GalacticConflicts::SummaryAt(0).uSerial);
    REQUIRE(!GalacticClock::Paused());
    return uHero;
}

double Strike(const char* pcShip)
{
    static GalacticAutoResolve::Battle kBattle;
    static GalacticAutoResolve::Result kResult;
    memset(&kBattle, 0, sizeof(kBattle));
    kBattle.aiOwner[0] = (int)PlayerOf("Rebel");
    kBattle.aiOwner[1] = (int)PlayerOf("Underworld");
    kBattle.uFirstSide = GalacticAutoResolve::kNoSide;
    kBattle.uRows = GalacticAutoResolve::Contrasts();
    kBattle.bSpace = true;
    kBattle.uPlanet = PlanetOf("Kuat");
    const FocDatabase::Object uShip = TypeOf(pcShip);
    const FocDatabase::Object uTarget = TypeOf("Kedalbe_Battleship");
    REQUIRE(GalacticAutoResolve::AutoCombatant(kBattle, 0, 0, uShip, uShip, kBattle.aiOwner[0], false, false, true, 1));
    for (unsigned int i = 1; i <= 4; ++i)
    {
        REQUIRE(GalacticAutoResolve::AutoCombatant(kBattle, 1, i, uTarget, uTarget, kBattle.aiOwner[1], false, false,
                                                   true, 1));
    }
    GalacticAutoResolve::Buckets(kBattle, 0, kBattle.aadInitial[0]);
    GalacticAutoResolve::Buckets(kBattle, 1, kBattle.aadInitial[1]);
    REQUIRE(GalacticAutoResolve::Resolve(kBattle, false, FocDatabase::kNone, 1.0f, kResult));
    const unsigned int uTotal = GalacticAutoResolve::kSpaceTotal;
    return (kBattle.aadInitial[1][uTotal] - kResult.kOutcome.aadRemaining[1][uTotal]) /
           GalacticAutoResolve::StrategicPower(uShip);
}

unsigned int PlanetSpies(unsigned int uPlanet, unsigned int uPlayer)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < GalacticFog::Sources(); ++i)
    {
        const GalacticFog::Source& kSource = GalacticFog::SourceAt(i);
        uCount += kSource.uSource == (GalacticFog::kPlanetSource | uPlanet) && kSource.iPlayer == (int)uPlayer ? 1 : 0;
    }
    return uCount;
}
}

TEST_CASE_NAMED(FGalacticHeroesNearest, "Unit::GalacticHeroes::default absence is 10800 frames and the nearest planet wins", "[EngineFilter]")
{
    const int iDefault = 10800;
    const unsigned int uAway = 30;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    const unsigned int uExpected = std::min(PlanetOf("Polus"), PlanetOf("Jabiim"));
    REQUIRE(GalacticSim::Planet(PlanetOf("Polus")).iOwner == (int)uEmpire);
    REQUIRE(GalacticSim::Planet(PlanetOf("Jabiim")).iOwner == (int)uEmpire);
    Revolt({uThyferra});

    GalacticAbilities::Consume(Place(uThyferra, uEmpire, "Emperor_Palpatine_Team"), uThyferra);
    REQUIRE(GalacticHeroes::Count() == 1);
    CHECK(GalacticHeroes::At(0).iDueFrame - GalacticHeroes::At(0).iStartFrame == iDefault);

    GalacticAbilities::Consume(Place(uThyferra, uEmpire, "Darth_Team"), uThyferra, 1.0f);
    REQUIRE(GalacticHeroes::Count() == 2);
    Step(uAway);
    CHECK(GalacticHeroes::Count() == 2);
    CHECK(ReturnedAt("Darth_Team") == -1);
    Step();
    CHECK(GalacticHeroes::Count() == 1);
    CHECK(ReturnedAt("Darth_Team") == (int)uExpected);
}

TEST_CASE_NAMED(FGalacticHeroesRefused, "Unit::GalacticHeroes::same type return is refused and an owner without planets loses the hero", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uNaboo = PlanetOf("Naboo");
    const unsigned int uFirst = Place(uNaboo, uRebel, "Mon_Mothma_Team");
    const unsigned int uSecond = Place(uNaboo, uRebel, "Mon_Mothma_Team");
    GalacticAbilities::Consume(uFirst, uNaboo, 1.0f);
    GalacticAbilities::Consume(uSecond, uNaboo, 1.0f);
    REQUIRE(GalacticHeroes::Count() == 1);
    CHECK(GalacticHeroes::At(0).uObject == uFirst);

    std::vector<unsigned int> kOwned;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        if (GalacticSim::Planet(i).iOwner == (int)uRebel)
        {
            kOwned.push_back(i);
        }
    }
    Revolt(kOwned);
    CHECK(GalacticHeroes::Count() == 1);
    Step(26);
    CHECK(GalacticHeroes::Count() == 0);
    CHECK(GalacticHeroes::Placed() == 0);
    CHECK(ReturnedAt("Mon_Mothma_Team") == -1);
}

TEST_CASE_NAMED(FGalacticHeroesBonus, "Unit::GalacticHeroes::A commander bonus reaches the battle as the program reads it", "[EngineFilter]")
{
    Overlay kOverlay;
    double dPeacebringer = 1.0;
    SUBCASE("no stock ability has a strength factor")
    {
    }
    SUBCASE("an ability of any kind may have one")
    {
        kOverlay.Strengthen("Units_Hero_Underworld_Tyber_Zann.xml", "Stealth_Peacebringer", "Capital");
        dPeacebringer = 2.0;
    }
    Conquest kConquest(kpcGateways);
    AddCapitalContrast();
    kConquest.Begin();
    CHECK(Strike("Home_One") == 1.0);
    CHECK(Strike("Admonitor_Star_Destroyer") == doctest::Approx(0.105));
    CHECK(Strike("The_Peacebringer") == dPeacebringer);
}

TEST_CASE_NAMED(FGalacticHeroesBattle, "Unit::GalacticHeroes::hero killed in auto resolve is scheduled", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    AddCapitalContrast();
    kConquest.Begin();
    const unsigned int uHero = KillAtKuat("Bothawui", "Rebel", "Mon_Mothma_Team");
    REQUIRE(GalacticHeroes::Count() == 1);
    const GalacticHeroes::Return& kReturn = GalacticHeroes::At(0);
    CHECK(kReturn.uObject == uHero);
    CHECK(kReturn.uType == TypeOf("Mon_Mothma_Team"));
    CHECK(kReturn.iOwner == (int)PlayerOf("Rebel"));
    CHECK(kReturn.iKiller == (int)PlayerOf("Underworld"));
    CHECK(kReturn.uFromPlanet == PlanetOf("Kuat"));
}

TEST_CASE_NAMED(FGalacticHeroesSlicer, "Unit::GalacticHeroes::slicer pays the offer and is away 1800 frames", "[EngineFilter]")
{
    const float fStart = 50000.0f;
    const float fCost = 800.0f * 1.75f;
    const int iAway = 1800;
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Discover("Rebel", "Polus");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uPolus = PlanetOf("Polus");
    REQUIRE(GalacticSim::Player(uRebel).iTech <= 2);
    const unsigned int uDroids = Place(uPolus, uRebel, "Droids_Team");
    SetCredits(uRebel, fStart);
    CHECK_FALSE(GalacticTech::Prepare((int)uRebel, uDroids, PlanetOf("Thyferra")));
    CHECK_FALSE(GalacticTech::OfferOf((int)uRebel));
    Order(uDroids, uPolus, GalacticAbilities::kSlice);
    const GalacticTech::SliceOffer* const pOffer = GalacticTech::OfferOf((int)uRebel);
    REQUIRE(pOffer);
    REQUIRE(pOffer->uRows > 0);
    const FocDatabase::Object uGunboat = TypeOf("Corellian_Gunboat");
    unsigned int uRow = 0;
    while (uRow < pOffer->uRows && pOffer->akRows[uRow].uType != uGunboat)
    {
        ++uRow;
    }
    REQUIRE(uRow < pOffer->uRows);
    REQUIRE(pOffer->akRows[uRow].fChance == 1.0f);
    REQUIRE(GalacticProduction::TechPriceMultiplier((int)uRebel) == 1.0f);
    CHECK(pOffer->akRows[uRow].fCost == fCost);
    Choose(uDroids, uRow);
    CHECK(Credits(uRebel) == fStart - fCost);
    CHECK(!GalacticSim::ObjectAt(uDroids).bAlive);
    REQUIRE(GalacticHeroes::Count() == 1);
    CHECK(GalacticHeroes::At(0).uObject == uDroids);
    CHECK(GalacticHeroes::At(0).iDueFrame - GalacticHeroes::At(0).iStartFrame == iAway);
}

TEST_CASE_NAMED(FGalacticHeroesLeader, "Unit::GalacticHeroes::leader death meets the kill leader condition", "[EngineFilter]")
{
    const char* const pcFile = "Campaigns_Underworld_GC.xml";
    const std::string sCondition = "Galactic_Super_Weapon_Destruction";
    Overlay kOverlay;
    std::string sText = kOverlay.Retail(pcFile);
    const size_t uHuman = sText.find("<Human_Victory_Conditions>");
    REQUIRE(uHuman != std::string::npos);
    REQUIRE(sText.rfind("<Campaign Name=", uHuman) == sText.find("<Campaign Name=\"Sandbox_Gateways_Underworld\""));
    sText.replace(sText.find(sCondition, uHuman), sCondition.size(), "Galactic_Kill_Enemy_Leader");
    kOverlay.Write(pcFile, sText);

    Conquest kConquest(kpcGateways);
    AddCapitalContrast();
    kConquest.Begin();
    KillAtKuat("Anaxes", "Empire", "Darth_Team");
    Step(30);
    CHECK(!GalacticVictory::Pending());

    KillAtKuat("Bothawui", "Rebel", "Mon_Mothma_Team");
    REQUIRE(GalacticVictory::Pending());
    CHECK(GalacticVictory::PendingPlayer() == (int)PlayerOf("Underworld"));
    CHECK(GalacticVictory::PendingKind() == GalacticVictory::kKillEnemyLeader);
}

TEST_CASE_NAMED(FGalacticHeroesSpy, "Unit::GalacticHeroes::planet spy follows the new owner", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uBothawui = PlanetOf("Bothawui");
    const unsigned int uSpies = PlanetSpies(uBothawui, uRebel);
    REQUIRE(uSpies > 0);
    REQUIRE(PlanetSpies(uBothawui, uZann) == 0);

    GalacticPolitics::ForceOwner(uBothawui, (int)uZann, 5.0f);
    CHECK(PlanetSpies(uBothawui, uRebel) == 0);
    CHECK(PlanetSpies(uBothawui, uZann) == uSpies);
}
