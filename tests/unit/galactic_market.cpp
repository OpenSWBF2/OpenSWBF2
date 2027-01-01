#include "unit/galactic_testing.h"

#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"

using namespace GalacticTesting;

namespace
{
const char* const kpcGateways = "Sandbox_Gateways_Underworld";

struct Expected
{
    const char* pcItem;
    float fPrice;
    bool bUncommon;
};

void CheckOffer(unsigned int uActor, unsigned int uPlanet, const Expected* pExpected, unsigned int uExpected)
{
    Order(uActor, uPlanet, GalacticAbilities::kBlackMarket);
    const GalacticMarket::Offer* const pOffer = GalacticMarket::OfferOf(GalacticSim::ObjectAt(uActor).iOwner);
    REQUIRE(pOffer);
    REQUIRE(pOffer->uActor == uActor);
    REQUIRE(pOffer->uRows == uExpected);
    for (unsigned int i = 0; i < uExpected; ++i)
    {
        CAPTURE(pExpected[i].pcItem);
        CHECK(std::string(GalacticMarket::ItemAt(pOffer->akRows[i].uItem).pcName) == pExpected[i].pcItem);
        CHECK(pOffer->akRows[i].fPrice == pExpected[i].fPrice);
        CHECK(pOffer->akRows[i].bUncommon == pExpected[i].bUncommon);
    }
}

void CheckReturn(unsigned int uObject, int iFrames)
{
    for (unsigned int i = 0; i < GalacticHeroes::Count(); ++i)
    {
        if (GalacticHeroes::At(i).uObject == uObject)
        {
            CHECK(GalacticHeroes::At(i).iDueFrame - GalacticHeroes::At(i).iStartFrame == iFrames);
            return;
        }
    }
    FAIL("no return record");
}

unsigned int SabotageFirst(unsigned int uActor, unsigned int uPlanet)
{
    Order(uActor, uPlanet, GalacticAbilities::kSabotage);
    REQUIRE(GalacticCovert::OfferOf(GalacticSim::ObjectAt(uActor).iOwner));
    const unsigned int uFrame = GalacticClock::ModeFrame();
    Choose(uActor, 0);
    REQUIRE(!GalacticSim::ObjectAt(uActor).bAlive);
    return uFrame;
}
}

TEST_CASE_NAMED(FGalacticMarketOffers, "Unit::GalacticMarket::offers follow the owner faction and the uncommon price", "[EngineFilter]")
{
    const Expected akEmpire[] = {{"Buzz_Droid_Tech", 2000.0f, false},
                                 {"Disruptor_Tech", 3000.0f, false},
                                 {"Core_Overload_Tech", 22000.0f, true},
                                 {"Vehicle_Cloaking_Tech", 26950.0f, true},
                                 {"Point_Defense_System_Tech", 31900.0f, true}};
    const Expected akRebel[] = {{"Proximity_Mine_Tech", 3000.0f, false},
                                {"Full_Salvo_Sync", 4500.0f, false},
                                {"Sensor_Jamming_Tech", 31350.0f, true},
                                {"Weaponized_Carbonite_Tech", 38775.0f, true},
                                {"Shield_Leech_Tech", 42900.0f, true}};
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    const unsigned int uBothawui = PlanetOf("Bothawui");
    REQUIRE(GalacticSim::Player(PlayerOf("Empire")).iTech == 2);
    REQUIRE(GalacticSim::Player(PlayerOf("Rebel")).iTech == 1);
    REQUIRE(GalacticProduction::TechPriceMultiplier((int)uZann) == 1.0f);
    const unsigned int uTyber = Place(uAnaxes, uZann, "Tyber_Zann_Team");
    const unsigned int uUrai = Place(uBothawui, uZann, "Urai_Fen_Team");

    Order(uTyber, uAnaxes, GalacticAbilities::kBlackMarket);
    CHECK(!GalacticMarket::OfferOf((int)uZann));
    Corrupt(uAnaxes, GalacticCorruption::kBlackMarket);
    const int iTarget = GalacticSim::Planet(uAnaxes).iControlPlayer;
    GalacticSim::EditPlanet(uAnaxes).iControlPlayer = (int)uZann;
    Order(uTyber, uAnaxes, GalacticAbilities::kBlackMarket);
    CHECK(!GalacticMarket::OfferOf((int)uZann));
    GalacticSim::EditPlanet(uAnaxes).iControlPlayer = iTarget;

    CheckOffer(uTyber, uAnaxes, akEmpire, 5);
    Corrupt(uBothawui, GalacticCorruption::kBlackMarket);
    CheckOffer(uUrai, uBothawui, akRebel, 5);
}

TEST_CASE_NAMED(FGalacticMarketPurchase, "Unit::GalacticMarket::purchase debits once and sends the buyer away", "[EngineFilter]")
{
    const float fStart = 50000.0f;
    const float fBuzz = 2000.0f;
    const float fDisruptor = 4500.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    const unsigned int uTyber = Place(uAnaxes, uZann, "Tyber_Zann_Team");
    const unsigned int uUrai = Place(uAnaxes, uZann, "Urai_Fen_Team");
    Corrupt(uAnaxes, GalacticCorruption::kBlackMarket);

    Order(uTyber, uAnaxes, GalacticAbilities::kBlackMarket);
    REQUIRE(GalacticMarket::OfferOf((int)uZann));
    const unsigned int uItem = GalacticMarket::OfferOf((int)uZann)->akRows[0].uItem;
    SetCredits(uZann, fBuzz - 1.0f);
    Choose(uTyber, 0);
    CHECK(Credits(uZann) == fBuzz - 1.0f);
    CHECK(!GalacticMarket::Owned((int)uZann, uItem));
    REQUIRE(GalacticSim::ObjectAt(uTyber).bAlive);

    SetCredits(uZann, fStart);
    Choose(uTyber, 0);
    CHECK(Credits(uZann) == fStart - fBuzz);
    CHECK(GalacticMarket::Owned((int)uZann, uItem));
    CHECK(!GalacticSim::ObjectAt(uTyber).bAlive);
    CheckReturn(uTyber, 2700);
    CHECK(!GalacticMarket::OfferOf((int)uZann));

    Order(uUrai, uAnaxes, GalacticAbilities::kBlackMarket);
    REQUIRE(GalacticMarket::OfferOf((int)uZann));
    CHECK(GalacticMarket::OfferOf((int)uZann)->akRows[0].bOwned);
    CHECK(!GalacticMarket::OfferOf((int)uZann)->akRows[1].bOwned);
    Choose(uUrai, 1);
    CHECK(Credits(uZann) == fStart - fBuzz - fDisruptor);
    CheckReturn(uUrai, 900);
}

TEST_CASE_NAMED(FGalacticMarketHack, "Unit::GalacticMarket::hacking pays 50000 and ruins the planet", "[EngineFilter]")
{
    const float fCost = 50000.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    const unsigned int uHacker = Place(uAnaxes, uZann, "IG88_Team");
    REQUIRE(GalacticSim::Planet(uAnaxes).iStationLevel == 1);

    Order(uHacker, uAnaxes, GalacticAbilities::kHack);
    CHECK(!GalacticCovert::HackOfferOf((int)uZann));

    const unsigned int uWeapon = Place(uAnaxes, uEmpire, "Death_Star_II");
    const unsigned int uVader = Place(uAnaxes, uEmpire, "Darth_Team");
    Detach(uVader);
    REQUIRE(!GalacticProduction::Locked((int)uEmpire, TypeOf("Death_Star_II")));
    SetCredits(uZann, fCost - 1.0f);
    Order(uHacker, uAnaxes, GalacticAbilities::kHack);
    REQUIRE(GalacticCovert::HackOfferOf((int)uZann));
    CHECK(GalacticCovert::HackOfferOf((int)uZann)->fPrice == fCost);
    Choose(uHacker, 0);
    CHECK(Credits(uZann) == fCost - 1.0f);
    REQUIRE(GalacticSim::ObjectAt(uHacker).bAlive);
    REQUIRE(GalacticSim::ObjectAt(uWeapon).bAlive);

    SetCredits(uZann, fCost);
    Choose(uHacker, 0);
    CHECK(Credits(uZann) == 0.0f);
    CHECK(GalacticProduction::Locked((int)uEmpire, TypeOf("Death_Star_II")));
    CHECK(!GalacticSim::ObjectAt(uHacker).bAlive);
    REQUIRE(GalacticHeroes::Count() == 1);
    CHECK(GalacticHeroes::At(0).uObject == uVader);
    CHECK(GalacticSim::Planet(uAnaxes).iStationLevel == 0);
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        CHECK(!(kFleet.bAlive && !kFleet.bOnLeg && kFleet.uPlanet == uAnaxes));
    }
    CHECK(GalacticSim::Planet(uAnaxes).bDestroyed);
    CHECK(GalacticSim::Planet(uAnaxes).iOwner == GalacticPolitics::NeutralPlayer());
}

TEST_CASE_NAMED(FGalacticMarketRuins, "Unit::GalacticMarket::ruins end the siphon and the corruption without a reward", "[EngineFilter]")
{
    const float fStart = 20000.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uBespin = PlanetOf("Bespin");
    const FocDatabase::Object uBroadside = TypeOf("Broadside_Underworld");
    GalacticPolitics::ForceOwner(uBespin, (int)uEmpire, 5.0f);
    const unsigned int uVader = Place(uBespin, uEmpire, "Darth_Team");
    REQUIRE(GalacticFleets::FleetOf(uVader) < 0);
    Corrupt(uBespin, GalacticCorruption::kPiracy);
    REQUIRE(GalacticCorruption::BuildUnlocked((int)uZann, uBroadside));
    GalacticCorruption::SetSiphon(uBespin, (int)PlayerOf("Rebel"), uVader, 0.25f, 100000);
    REQUIRE(GalacticCorruption::BeginRemoval(uBespin, 100.0f));
    SetCredits(uZann, fStart);

    GalacticDestruction::DestroyPlanet(uBespin, (int)uZann);
    CHECK(GalacticSim::Planet(uBespin).bDestroyed);
    CHECK(GalacticCorruption::SiphonTo(uBespin) == -1);
    CHECK(!GalacticCorruption::Transitioning(uBespin));
    CHECK(GalacticCorruption::Current(uBespin) == GalacticCorruption::kNone);
    CHECK(!GalacticCorruption::BuildUnlocked((int)uZann, uBroadside));
    CHECK(Credits(uZann) == fStart);
    CHECK(!GalacticSim::ObjectAt(uVader).bAlive);
    CheckReturn(uVader, 10800);
}

TEST_CASE_NAMED(FGalacticMarketHalt, "Unit::GalacticMarket::credit halt blocks the income during its time", "[EngineFilter]")
{
    const unsigned int uFrames = 8;
    Overlay kOverlay;
    std::string sFiles = kOverlay.Retail("GameObjectFiles.xml");
    const size_t uEnd = sFiles.find("</Game_Object_Files>");
    REQUIRE(uEnd != std::string::npos);
    sFiles.insert(uEnd, "<File>Halting_Saboteur.xml</File>");
    kOverlay.Write("GameObjectFiles.xml", sFiles);
    kOverlay.Write("Halting_Saboteur.xml",
                   "<?xml version=\"1.0\"?><Halting>"
                   "<GenericHeroUnit Name=\"Halting_Saboteur\">"
                   "<Variant_Of_Existing_Type>Underworld_Saboteur</Variant_Of_Existing_Type>"
                   "<Abilities SubObjectList=\"Yes\"><Galactic_Sabotage_Ability Name=\"Saboteur_Galactic_Sabotage\">"
                   "<Initially_Enabled>Yes</Initially_Enabled><Activation_Style>Ground_Activated</Activation_Style>"
                   "<Causes_Despawn>Yes</Causes_Despawn>"
                   "<Can_Halt_Credit_Production>Yes</Can_Halt_Credit_Production>"
                   "<Duration_Of_Credit_Halt>0.25</Duration_Of_Credit_Halt>"
                   "</Galactic_Sabotage_Ability></Abilities></GenericHeroUnit>"
                   "<HeroCompany Name=\"Halting_Saboteur_Team\">"
                   "<Variant_Of_Existing_Type>Underworld_Saboteur_Team</Variant_Of_Existing_Type>"
                   "<Company_Units>Halting_Saboteur</Company_Units></HeroCompany></Halting>");
    Conquest kConquest(kpcGateways);
    kConquest.Discover("Underworld", "Hoth");
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uHoth = PlanetOf("Hoth");
    const unsigned int uStock = Place(uHoth, uZann, "Underworld_Saboteur_Team");
    const unsigned int uHalting = Place(uHoth, uZann, "Halting_Saboteur_Team");
    Corrupt(uHoth, GalacticCorruption::kBribery);
    SetCredits(uZann, 50000.0f);

    SabotageFirst(uStock, uHoth);
    CHECK(GalacticEconomy::PlanetIncome(uHoth) > 0.0f);
    GalacticCorruption::SetSiphon(uHoth, (int)PlayerOf("Empire"), uHalting, 0.25f, 100000);
    StepCycle();
    const float fSiphon = GalacticEconomy::LedgerRow(uHoth)->fSiphon;
    REQUIRE(fSiphon > 0.0f);
    Step(GalacticEconomy::CycleFrames() - uFrames / 2);

    const unsigned int uCycle = GalacticEconomy::Cycle();
    const unsigned int uFirst = SabotageFirst(uHalting, uHoth);
    CHECK(GalacticEconomy::PlanetIncome(uHoth) == 0.0f);
    Step(uFirst + uFrames - 1 - GalacticClock::ModeFrame());
    CHECK(GalacticEconomy::PlanetIncome(uHoth) == 0.0f);
    REQUIRE(GalacticEconomy::Cycle() == uCycle + 1);
    CHECK(GalacticEconomy::LedgerRow(uHoth)->fSiphon == fSiphon);
    Step();
    CHECK(GalacticEconomy::PlanetIncome(uHoth) > 0.0f);
}

TEST_CASE_NAMED(FGalacticMarketAmounts, "Unit::GalacticMarket::amounts that do not fit are refused", "[EngineFilter]")
{
    const Expected akEmpire[] = {{"Disruptor_Tech", 3000.0f, false},
                                 {"Core_Overload_Tech", 22000.0f, true},
                                 {"Vehicle_Cloaking_Tech", 26950.0f, true},
                                 {"Point_Defense_System_Tech", 31900.0f, true}};
    const auto fnReplace = [](std::string& sText, const char* pcOwner, const char* pcTag, const char* pcValue) {
        const std::string sOpen = std::string("<") + pcTag + ">";
        const size_t uOwner = sText.find(pcOwner);
        REQUIRE(uOwner != std::string::npos);
        const size_t uStart = sText.find(sOpen, uOwner);
        REQUIRE(uStart != std::string::npos);
        const size_t uEnd = sText.find("</", uStart);
        sText.replace(uStart + sOpen.size(), uEnd - uStart - sOpen.size(), pcValue);
    };
    Overlay kOverlay;
    std::string sPlanets = kOverlay.Retail("Planets.xml");
    fnReplace(sPlanets, "<Planet Name=\"Jabiim\"", "Corruption_1_Credit_Cost", "1e39");
    fnReplace(sPlanets, "<Planet Name=\"Jabiim\"", "Corruption_2_Required_Unit_Count", "4294967296");
    kOverlay.Write("Planets.xml", sPlanets);
    std::string sItems = kOverlay.Retail("BlackMarketItems.xml");
    fnReplace(sItems, "Name=\"Buzz_Droid_Tech\"", "Base_Cost_Credits", "1e39");
    kOverlay.Write("BlackMarketItems.xml", sItems);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uJabiim = PlanetOf("Jabiim");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    CHECK(GalacticCorruption::SlotOf(uJabiim, 0)->iType == GalacticCorruption::kNone);
    CHECK(GalacticCorruption::SlotOf(uJabiim, 1)->iType == GalacticCorruption::kNone);
    const unsigned int uTyber = Place(uAnaxes, uZann, "Tyber_Zann_Team");
    Corrupt(uAnaxes, GalacticCorruption::kBlackMarket);
    CheckOffer(uTyber, uAnaxes, akEmpire, 4);
}
