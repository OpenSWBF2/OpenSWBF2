#include "unit/galactic_testing.h"

#include <vector>

#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticScoring.h"

using namespace GalacticTesting;

namespace
{
const char* const kpcGateways = "Sandbox_Gateways_Underworld";
const float kfVaderCost = 4000.0f;

struct Death
{
    unsigned int uObject;
    int iOwner;
    int iKiller;
    unsigned int uPlanet;
};

std::vector<Death> skDeaths;

void AddDeath(unsigned int uObject, FocDatabase::Object, int iOwner, int iKiller, unsigned int uPlanet)
{
    skDeaths.push_back({uObject, iOwner, iKiller, uPlanet});
}

void CheckDeath(size_t uIndex, unsigned int uObject, int iOwner, int iKiller, unsigned int uPlanet)
{
    REQUIRE(uIndex < skDeaths.size());
    CHECK(skDeaths[uIndex].uObject == uObject);
    CHECK(skDeaths[uIndex].iOwner == iOwner);
    CHECK(skDeaths[uIndex].iKiller == iKiller);
    CHECK(skDeaths[uIndex].uPlanet == uPlanet);
}

unsigned int SabotageRow(int iPlayer, FocDatabase::Object uType)
{
    const GalacticCovert::SabotageOffer* const pOffer = GalacticCovert::OfferOf(iPlayer);
    REQUIRE(pOffer);
    unsigned int uRow = 0;
    while (uRow < pOffer->uRows && pOffer->akRows[uRow].uType != uType)
    {
        ++uRow;
    }
    REQUIRE(uRow < pOffer->uRows);
    return uRow;
}

unsigned int NeutralizeRow(unsigned int uActor, unsigned int uPlanet, const char* pcVictim)
{
    const FocDatabase::Object uType = TypeOf(pcVictim);
    Order(uActor, uPlanet, GalacticAbilities::kNeutralize);
    const GalacticCovert::NeutralizeOffer* const pOffer =
        GalacticCovert::NeutralizeOfferOf(GalacticSim::ObjectAt(uActor).iOwner);
    REQUIRE(pOffer);
    REQUIRE(pOffer->uActor == uActor);
    unsigned int uRow = 0;
    while (uRow < pOffer->uRows && pOffer->akRows[uRow].uType != uType)
    {
        ++uRow;
    }
    CAPTURE(pcVictim);
    REQUIRE(uRow < pOffer->uRows);
    return uRow;
}

GalacticCovert::NeutralizeRow RowAt(int iPlayer, unsigned int uRow)
{
    return GalacticCovert::NeutralizeOfferOf(iPlayer)->akRows[uRow];
}

const GalacticHeroes::Return* ReturnOf(unsigned int uObject)
{
    for (unsigned int i = 0; i < GalacticHeroes::Count(); ++i)
    {
        if (GalacticHeroes::At(i).uObject == uObject)
        {
            return &GalacticHeroes::At(i);
        }
    }
    return 0;
}

void CheckAbsence(const GalacticHeroes::Return* pReturn, float fSeconds, int iLow, int iHigh, int iKiller)
{
    REQUIRE(pReturn);
    const int iFrames = pReturn->iDueFrame - pReturn->iStartFrame;
    CHECK(iFrames >= iLow);
    CHECK(iFrames <= iHigh);
    CHECK(iFrames == (int)((double)fSeconds * 30.0 + 0.5));
    CHECK(pReturn->iKiller == iKiller);
}
}

TEST_CASE_NAMED(FGalacticCovertBribe, "Unit::GalacticCovert::blockade bribe pays the owner and refuses a short payer", "[EngineFilter]")
{
    const float fEmpireToll = 60.0f;
    const float fRebelToll = 120.0f;
    const float fCarriedToll = 50.0f;
    const float fEasyIncome = 0.5f;
    const float fStart = 1000.0f;
    const Difficulty kDifficulty(1);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uKuat = PlanetOf("Kuat");
    const unsigned int uCoruscant = PlanetOf("Coruscant");

    Corrupt(PlanetOf("Anaxes"), GalacticCorruption::kBribery);
    Corrupt(PlanetOf("Bothawui"), GalacticCorruption::kBribery);

    const unsigned int uFirst = Detach(Place(uKuat, uZann, "Crusader_Gunship"));
    SetCredits(uZann, fEmpireToll - 1.0f);
    SetCredits(uEmpire, fStart);
    Move(uFirst, uCoruscant);
    CHECK(!GalacticFleets::At(uFirst).bOnLeg);
    CHECK(Credits(uZann) == fEmpireToll - 1.0f);
    CHECK(Credits(uEmpire) == fStart);

    SetCredits(uZann, fStart);
    Move(uFirst, uCoruscant);
    REQUIRE(GalacticFleets::At(uFirst).bOnLeg);
    REQUIRE(GalacticFleets::At(uFirst).uPath == 3);
    CHECK(GalacticFleets::At(uFirst).auPath[1] == PlanetOf("Anaxes"));
    CHECK(Credits(uZann) == fStart - fEmpireToll);
    CHECK(Credits(uEmpire) == fStart + fEmpireToll * fEasyIncome);

    const unsigned int uSecond = Detach(Place(uKuat, uZann, "Crusader_Gunship"));
    SetCredits(uZann, fStart);
    SetCredits(uRebel, fStart);
    Move(uSecond, PlanetOf("Tatooine"));
    REQUIRE(GalacticFleets::At(uSecond).bOnLeg);
    REQUIRE(GalacticFleets::At(uSecond).uPath == 3);
    CHECK(GalacticFleets::At(uSecond).auPath[1] == PlanetOf("Bothawui"));
    CHECK(Credits(uZann) == fStart - fRebelToll);
    CHECK(Credits(uRebel) == fStart + fRebelToll * fEasyIncome);

    const unsigned int uThird = Detach(Place(uKuat, uZann, "Crusader_Gunship"));
    const unsigned int uDroids = Place(uKuat, uZann, "Destroyer_Droid_Company");
    REQUIRE(GalacticFleets::Embark((int)uZann, uDroids, (int)uThird, 0));
    const float fCap = GalacticEconomy::Cap((int)uEmpire);
    SetCredits(uZann, fStart);
    SetCredits(uEmpire, fCap - 1.0f);
    Move(uThird, uCoruscant);
    REQUIRE(GalacticFleets::At(uThird).bOnLeg);
    CHECK(Credits(uZann) == fStart - fEmpireToll - fCarriedToll);
    CHECK(Credits(uEmpire) == fCap);

    REQUIRE(GalacticFleets::Bribes() == 3);
    CHECK(GalacticFleets::BribeAt(0).uFleet == uFirst);
    std::vector<unsigned int> kPayers = {uFirst, uSecond, uThird};
    for (unsigned int i = 0; i < GalacticFleets::kMaxBribes; ++i)
    {
        kPayers.push_back(Detach(Place(uKuat, uZann, "Crusader_Gunship")));
        SetCredits(uZann, fStart);
        REQUIRE(GalacticFleets::Move((int)uZann, kPayers.back(), uCoruscant, -1));
    }
    REQUIRE(GalacticFleets::Bribes() == GalacticFleets::kMaxBribes);
    const size_t uOld = kPayers.size() - GalacticFleets::kMaxBribes;
    for (unsigned int i = 0; i < GalacticFleets::kMaxBribes; ++i)
    {
        REQUIRE(GalacticFleets::BribeAt(i).uFleet == kPayers[uOld + i]);
    }
}

TEST_CASE_NAMED(FGalacticCovertSabotage, "Unit::GalacticCovert::sabotage price doubles and the structure goes", "[EngineFilter]")
{
    const float fBarracks = 1000.0f;
    const float fShield = 4000.0f;
    const float fFactor = 2.0f;
    const float fTutorial = 100000.0f;
    const float fStart = 150000.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Discover("Underworld", "Hoth");
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uHoth = PlanetOf("Hoth");
    const FocDatabase::Object uShield = TypeOf("R_Ground_Base_Shield");
    const unsigned int uFirst = Place(uHoth, uZann, "Underworld_Saboteur_Team");
    const unsigned int uSecond = Place(uHoth, uZann, "Underworld_Saboteur_Team");
    Corrupt(uHoth, GalacticCorruption::kBribery);
    SetCredits(uZann, fStart);

    Order(uFirst, uHoth, GalacticAbilities::kSabotage);
    unsigned int uRow = SabotageRow((int)uZann, uShield);
    CHECK(GalacticCovert::OfferOf((int)uZann)->akRows[uRow].fPrice == fShield);
    uRow = SabotageRow((int)uZann, TypeOf("R_Ground_Barracks"));
    CHECK(GalacticCovert::OfferOf((int)uZann)->akRows[uRow].fPrice == fBarracks);
    const unsigned int uBarracks = GalacticCovert::OfferOf((int)uZann)->akRows[uRow].uObject;
    Choose(uFirst, uRow);
    CHECK(!GalacticSim::ObjectAt(uBarracks).bAlive);
    CHECK(!GalacticSim::ObjectAt(uFirst).bAlive);
    CHECK(Credits(uZann) == fStart - fBarracks);

    Order(uSecond, uHoth, GalacticAbilities::kSabotage);
    uRow = SabotageRow((int)uZann, uShield);
    CHECK(GalacticCovert::OfferOf((int)uZann)->akRows[uRow].fPrice == fShield * fFactor);
    GalacticCovert::SetSabotageTutorial((int)uZann, true);
    Order(uSecond, uHoth, GalacticAbilities::kSabotage);
    uRow = SabotageRow((int)uZann, uShield);
    CHECK(GalacticCovert::OfferOf((int)uZann)->akRows[uRow].fPrice == fTutorial);
    Choose(uSecond, uRow);
    CHECK(Credits(uZann) == fStart - fBarracks - fTutorial);
}

TEST_CASE_NAMED(FGalacticCovertPrice, "Unit::GalacticCovert::neutralize price follows the three curves", "[EngineFilter]")
{
    const float fPerLevel = 0.2f;
    const float fPerNeutralization = 0.75f;
    const float fCorrupted = 0.25f;
    const float fHanProtection = 1.25f - 1.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const int iZann = (int)PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    const unsigned int uNaboo = PlanetOf("Naboo");
    REQUIRE(GalacticSim::Planet(uThyferra).iStationLevel == 2);
    SetCredits((unsigned int)iZann, 50000.0f);

    Place(uThyferra, uEmpire, "Darth_Team");
    const unsigned int uFirst = Place(uThyferra, (unsigned int)iZann, "Bossk_Team");
    Step();
    unsigned int uRow = NeutralizeRow(uFirst, uThyferra, "Darth_Vader");
    CHECK(RowAt(iZann, uRow).fPrice == doctest::Approx(kfVaderCost * (1.0f + fPerLevel * 2.0f)));
    Choose(uFirst, uRow);
    REQUIRE(!GalacticSim::ObjectAt(uFirst).bAlive);

    const unsigned int uVader = Place(uThyferra, uEmpire, "Darth_Team");
    const unsigned int uSecond = Place(uThyferra, (unsigned int)iZann, "Bossk_Team");
    Corrupt(uThyferra, GalacticCorruption::kBribery);
    uRow = NeutralizeRow(uSecond, uThyferra, "Darth_Vader");
    CHECK(RowAt(iZann, uRow).fPrice ==
          doctest::Approx(kfVaderCost * (1.0f + fPerLevel * 2.0f + fPerNeutralization - fCorrupted)));
    Place(uThyferra, PlayerOf("Rebel"), "Han_Solo_Team");
    uRow = NeutralizeRow(uSecond, uThyferra, "Darth_Vader");
    CHECK(RowAt(iZann, uRow).fPrice ==
          doctest::Approx(kfVaderCost * (1.0f + fPerLevel * 2.0f + fPerNeutralization - fCorrupted + fHanProtection)));

    const unsigned int uThird = Place(uNaboo, (unsigned int)iZann, "Bossk_Team");
    GalacticCorruption::SetSiphon(uNaboo, (int)uEmpire, uVader, 0.25f, 100000);
    uRow = NeutralizeRow(uThird, uNaboo, "Darth_Vader");
    CHECK(RowAt(iZann, uRow).bSiphon);
    CHECK(RowAt(iZann, uRow).fPrice == doctest::Approx(kfVaderCost));
}

TEST_CASE_NAMED(FGalacticCovertPermissions, "Unit::GalacticCovert::neutralize permissions follow the hero class", "[EngineFilter]")
{
    const float fStart = 50000.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    const unsigned int uNaboo = PlanetOf("Naboo");
    SetCredits(uZann, fStart);
    const unsigned int uVader = Place(uThyferra, PlayerOf("Empire"), "Darth_Team");
    const unsigned int uMothma = Place(uNaboo, PlayerOf("Rebel"), "Mon_Mothma_Team");
    const unsigned int uAtVader = Place(uThyferra, uZann, "Bossk_Team");
    const unsigned int uAtMothma = Place(uNaboo, uZann, "Bossk_Team");
    const unsigned int uHunter = Place(uThyferra, uZann, "Bounty_Hunter_Team_R");
    Step();

    unsigned int uRow = NeutralizeRow(uAtVader, uThyferra, "Darth_Vader");
    CHECK(RowAt((int)uZann, uRow).bValid);

    uRow = NeutralizeRow(uAtMothma, uNaboo, "Mon_Mothma");
    CHECK(!RowAt((int)uZann, uRow).bValid);
    Choose(uAtMothma, uRow);
    CHECK(GalacticSim::ObjectAt(uMothma).bAlive);
    CHECK(GalacticSim::ObjectAt(uAtMothma).bAlive);

    uRow = NeutralizeRow(uHunter, uThyferra, "Darth_Vader");
    CHECK(!RowAt((int)uZann, uRow).bValid);
    Choose(uHunter, uRow);
    CHECK(GalacticSim::ObjectAt(uVader).bAlive);
    CHECK(GalacticSim::ObjectAt(uHunter).bAlive);
    CHECK(Credits(uZann) == fStart);
}

TEST_CASE_NAMED(FGalacticCovertAbsence, "Unit::GalacticCovert::neutralize absences and history apply on execution", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const int iZann = (int)PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    const unsigned int uNaboo = PlanetOf("Naboo");
    const FocDatabase::Object uCompany = TypeOf("Darth_Team");
    SetCredits((unsigned int)iZann, 50000.0f);
    const unsigned int uVader = Place(uThyferra, uEmpire, "Darth_Team");
    const unsigned int uBossk = Place(uThyferra, (unsigned int)iZann, "Bossk_Team");
    const unsigned int uOther = Place(uNaboo, (unsigned int)iZann, "Bossk_Team");
    GalacticCorruption::SetSiphon(uNaboo, (int)uEmpire, uVader, 0.25f, 100000);
    Step();

    unsigned int uRow = NeutralizeRow(uBossk, uThyferra, "Darth_Vader");
    GalacticCovert::NeutralizeRow kRow = RowAt(iZann, uRow);
    GalacticScoring::Hooks kHooks = {};
    kHooks.pfnUnitDestroyed = AddDeath;
    skDeaths.clear();
    GalacticScoring::SetHooks(&kHooks);
    Choose(uBossk, uRow);
    GalacticScoring::SetHooks(0);
    CHECK(skDeaths.size() == 2);
    CheckDeath(0, uVader, (int)uEmpire, iZann, uThyferra);
    CheckDeath(1, uBossk, iZann, -1, uThyferra);
    CHECK(!GalacticSim::ObjectAt(uVader).bAlive);
    CHECK(!GalacticSim::ObjectAt(uBossk).bAlive);
    CheckAbsence(ReturnOf(uVader), kRow.fTargetAbsence, 7200, 9000, iZann);
    CheckAbsence(ReturnOf(uBossk), kRow.fActorAbsence, 3600, 4500, -1);
    REQUIRE(GalacticCovert::Neutralizations() == 1);
    CHECK(GalacticCovert::NeutralizationAt(0).uCompany == uCompany);
    CHECK(GalacticCovert::NeutralizationAt(0).iAttacker == iZann);
    CHECK(GalacticCovert::NeutralizationAt(0).uCount == 1);
    CHECK(GalacticCorruption::SiphonTo(uNaboo) == (int)uEmpire);

    const unsigned int uReturns = GalacticHeroes::Count();
    const float fBefore = Credits((unsigned int)iZann);
    uRow = NeutralizeRow(uOther, uNaboo, "Darth_Vader");
    kRow = RowAt(iZann, uRow);
    REQUIRE(kRow.bSiphon);
    Choose(uOther, uRow);
    CHECK(GalacticCorruption::SiphonTo(uNaboo) == -1);
    CHECK(Credits((unsigned int)iZann) == fBefore - kRow.fPrice);
    CHECK(!GalacticSim::ObjectAt(uOther).bAlive);
    CHECK(GalacticHeroes::Count() == uReturns);
    CHECK(GalacticCovert::NeutralizationAt(0).uCount == 2);
}

TEST_CASE_NAMED(FGalacticCovertStale, "Unit::GalacticCovert::stale and cancelled offers are refused", "[EngineFilter]")
{
    const float fStart = 50000.0f;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    const unsigned int uVader = Place(uThyferra, PlayerOf("Empire"), "Darth_Team");
    const unsigned int uBossk = Place(uThyferra, uZann, "Bossk_Team");
    SetCredits(uZann, fStart);
    Step();

    NeutralizeRow(uBossk, uThyferra, "Darth_Vader");
    const unsigned int uOld = OfferOf(uBossk);
    const unsigned int uRow = NeutralizeRow(uBossk, uThyferra, "Darth_Vader");
    const unsigned int uNew = OfferOf(uBossk);
    REQUIRE(uNew != uOld);
    Answer(GalacticSim::kCmdAbilityExecute, uBossk, uOld, uRow);
    Answer(GalacticSim::kCmdAbilityCancel, uBossk, uOld, 0);
    Answer(GalacticSim::kCmdAbilityCancel, uVader, uNew, 0);
    CHECK(GalacticSim::ObjectAt(uVader).bAlive);
    CHECK(OfferOf(uBossk) == uNew);

    Answer(GalacticSim::kCmdAbilityCancel, uBossk, uNew, 0);
    CHECK(OfferOf(uBossk) == 0);
    Answer(GalacticSim::kCmdAbilityExecute, uBossk, uNew, uRow);
    Answer(GalacticSim::kCmdAbilityExecute, uBossk, 0, uRow);
    CHECK(GalacticSim::ObjectAt(uVader).bAlive);
    CHECK(GalacticSim::ObjectAt(uBossk).bAlive);
    CHECK(Credits(uZann) == fStart);
}

TEST_CASE_NAMED(FGalacticCovertLive, "Unit::GalacticCovert::offer goes stale with its target its actor or a newer offer", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Discover("Underworld", "Hoth");
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uHoth = PlanetOf("Hoth");
    const unsigned int uFirst = Place(uHoth, uZann, "Underworld_Saboteur_Team");
    const unsigned int uSecond = Place(uHoth, uZann, "Underworld_Saboteur_Team");
    Corrupt(uHoth, GalacticCorruption::kBribery);
    Order(uFirst, uHoth, GalacticAbilities::kSabotage);
    const unsigned int uOld = OfferOf(uFirst);
    CHECK(GalacticAbilities::OfferLive((int)uZann, uFirst, uOld));
    CHECK(!GalacticAbilities::OfferLive((int)PlayerOf("Empire"), uFirst, uOld));

    Order(uSecond, uHoth, GalacticAbilities::kSabotage);
    const unsigned int uNew = OfferOf(uSecond);
    CHECK(!GalacticAbilities::OfferLive((int)uZann, uFirst, uOld));
    REQUIRE(GalacticAbilities::OfferLive((int)uZann, uSecond, uNew));

    const GalacticCovert::SabotageOffer kOffer = *GalacticCovert::OfferOf((int)uZann);
    REQUIRE(kOffer.uRows > 1);
    GalacticSim::EditObject(kOffer.akRows[0].uObject).bAlive = false;
    CHECK(!GalacticCovert::RowLive((int)uZann, GalacticAbilities::kSabotage, 0));
    CHECK(GalacticAbilities::OfferLive((int)uZann, uSecond, uNew));
    for (unsigned int i = 1; i < kOffer.uRows; ++i)
    {
        GalacticSim::EditObject(kOffer.akRows[i].uObject).bAlive = false;
    }
    CHECK(!GalacticAbilities::OfferLive((int)uZann, uSecond, uNew));
    GalacticSim::EditObject(kOffer.akRows[0].uObject).bAlive = true;
    REQUIRE(GalacticAbilities::OfferLive((int)uZann, uSecond, uNew));
    GalacticAbilities::Consume(uSecond, uHoth);
    CHECK(!GalacticAbilities::OfferLive((int)uZann, uSecond, uNew));
}

TEST_CASE_NAMED(FGalacticCovertContested, "Unit::GalacticCovert::contested arrival drops the pending ability", "[EngineFilter]")
{
    const unsigned int uMaxTravel = 3000;
    const unsigned int uSettle = 10;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uHoth = PlanetOf("Hoth");
    const unsigned int uMustafar = PlanetOf("Mustafar");
    for (unsigned int i = 0; i < 4; ++i)
    {
        Place(uMustafar, uEmpire, "Acclamator_Assault_Ship");
    }
    Step(uSettle);
    REQUIRE(GalacticConflicts::Records() == 1);
    REQUIRE(GalacticSim::Planet(uMustafar).iOwner == (int)uRebel);
    const unsigned int uMothma = Place(uHoth, uRebel, "Mon_Mothma_Team");
    const unsigned int uFleet = Detach(uMothma);
    Corrupt(uMustafar, GalacticCorruption::kBribery);
    Order(uMothma, uMustafar, GalacticAbilities::kRemove);
    REQUIRE(GalacticFleets::At(uFleet).bOnLeg);
    REQUIRE(GalacticFleets::At(uFleet).iPendingSpot == (int)uMustafar);
    const float fCredits = Credits(uRebel);
    unsigned int uFrames = 0;
    while (GalacticFleets::At(uFleet).bAlive && GalacticFleets::At(uFleet).bOnLeg && uFrames < uMaxTravel)
    {
        Step();
        ++uFrames;
    }
    REQUIRE(uFrames < uMaxTravel);
    Step(uSettle);
    CHECK(GalacticConflicts::Records() == 2);
    CHECK(GalacticCorruption::Target(uMustafar) == GalacticCorruption::kNone);
    CHECK(GalacticCorruption::Current(uMustafar) == GalacticCorruption::kBribery);
    CHECK(Credits(uRebel) == fCredits);
}
