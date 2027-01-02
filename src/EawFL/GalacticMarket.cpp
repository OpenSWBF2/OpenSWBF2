#include "EawFL/GalacticMarket.h"

#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Node;
using FocDatabase::Object;
using GalacticSim::FactionOf;
using GalacticSim::HeldType;
using GalacticSim::Live;
using GalacticSim::PlanetName;
using GalacticSim::ValidPlayer;
using GalacticSim::PlayerName;
using JsMath::Fround;

const char* const kpcItemFile = "DATA\\XML\\BLACKMARKETITEMS.XML";
const unsigned int kAbsences = 5;

struct State
{
    GalacticMarket::Item akItems[GalacticMarket::kMaxItems];
    unsigned int uItems;
    bool aabOwned[FocCampaign::kMaxPlayers][GalacticMarket::kMaxItems];
    GalacticMarket::Offer akOffers[FocCampaign::kMaxPlayers];
};

State* spState = 0;

int NodeInt(Node uNode, const char* pcTag, int iDefault)
{
    int iValue = 0;
    return FocNumbers::ParseInt(GalacticTypes::NodeValue(uNode, pcTag), &iValue) ? iValue : iDefault;
}

float Amount(Node uItem, const char* pcTag, float fDefault)
{
    float fValue = 0.0f;
    return FocNumbers::ParseFloat(GalacticTypes::NodeValue(uItem, pcTag), &fValue) ? fValue : fDefault;
}

void ReadItems()
{
    const Node uRoot = FocDatabase::FileRoot(kpcItemFile);
    if (uRoot == kNone)
    {
        EawLog("galactic market: %s is missing, no items", kpcItemFile);
        return;
    }
    for (Node n = FocDatabase::FirstChild(uRoot); n != kNone; n = FocDatabase::NextSibling(n))
    {
        if (!GalacticTypes::SameName(FocDatabase::NodeTag(n), "Item"))
        {
            continue;
        }
        if (spState->uItems >= GalacticMarket::kMaxItems)
        {
            EawLog("galactic market item refused %s: the table of %u is full", FocDatabase::NodeName(n),
                   GalacticMarket::kMaxItems);
            continue;
        }
        char acFaction[128];
        const char* const pcFaction = GalacticTypes::NodeValue(n, "Faction");
        FocNumbers::Trim(pcFaction ? pcFaction : "", acFaction, sizeof(acFaction));
        GalacticMarket::Item& k = spState->akItems[spState->uItems++];
        k.uNode = n;
        k.pcName = FocDatabase::NodeName(n);
        k.uFaction = acFaction[0] ? FocDatabase::Find(FocDatabase::Factions, acFaction) : kNone;
        k.iTech = NodeInt(n, "Tech_Level", 1);
        k.fCost = Amount(n, "Base_Cost_Credits", 0.0f);
        k.fUncommon = Amount(n, "Uncommon_Price_Multiplier", 0.0f);
        k.iTutorialTech = NodeInt(n, "Tutorial_Tech_Level", k.iTech);
        k.fTutorialCost = Amount(n, "Tutorial_Base_Cost_Credits", k.fCost);
        EawLog("galactic market item %u %s faction %s tech %d cost %.9g uncommon %.9g tutorial tech %d cost %.9g",
               spState->uItems - 1, k.pcName, k.uFaction != kNone ? FocDatabase::Name(k.uFaction) : "none", k.iTech,
               k.fCost, k.fUncommon, k.iTutorialTech, k.fTutorialCost);
    }
}

bool Uncommon(Object uFaction, int iTech)
{
    for (unsigned int i = 0; uFaction != kNone && i < GalacticSim::Players(); ++i)
    {
        if (GalacticSim::Player(i).uFaction == uFaction && GalacticTech::Displayed((int)i) < iTech)
        {
            return true;
        }
    }
    return false;
}

float PriceOf(const GalacticMarket::Item& kItem, int iBuyer, Node uAbility, unsigned int uPlanet, bool* pbUncommon)
{
    const bool bTutorial = GalacticCovert::Tutorial(iBuyer);
    float fPrice = bTutorial ? kItem.fTutorialCost : kItem.fCost;
    if (!bTutorial)
    {
        const float fPlanet =
            FocDatabase::GetFloat(GalacticSim::Planet(uPlanet).uType, "Planet_Black_Market_Modifier", 0.0f);
        const float fAbility = GalacticTypes::NodeFloat(uAbility, "Price_Modifier", 1.0f);
        fPrice = Fround(fPrice + fPlanet);
        fPrice = Fround(fPrice * (fAbility >= 0.0f ? fAbility : 1.0f));
        fPrice = Fround(fPrice * GalacticProduction::TechPriceMultiplier(iBuyer));
    }
    *pbUncommon = Uncommon(kItem.uFaction, bTutorial ? kItem.iTutorialTech : kItem.iTech);
    if (*pbUncommon)
    {
        fPrice = Fround(fPrice * kItem.fUncommon);
    }
    return fPrice < 0.0f && JsMath::Finite(fPrice) ? 0.0f : fPrice;
}

bool AbsenceList(Node uAbility, const char* pcTag, float af[kAbsences])
{
    float afRead[kAbsences + 1];
    if (FocNumbers::ParseFloatList(GalacticTypes::NodeValue(uAbility, pcTag), afRead, kAbsences + 1) != kAbsences)
    {
        return false;
    }
    unsigned int uZero = 0;
    for (unsigned int i = 0; i < kAbsences; ++i)
    {
        if (!(afRead[i] >= 0.0f))
        {
            return false;
        }
        uZero += afRead[i] == 0.0f ? 1 : 0;
        af[i] = afRead[i];
    }
    return uZero == 0 || uZero == kAbsences;
}

float Absence(Node uAbility, int iTech)
{
    float afLow[kAbsences];
    float afHigh[kAbsences];
    if (iTech < 1 || iTech > (int)kAbsences || !AbsenceList(uAbility, "Min_Respawn_Times", afLow) ||
        !AbsenceList(uAbility, "Max_Respawn_Times", afHigh))
    {
        return 0.0f;
    }
    for (unsigned int i = 0; i < kAbsences; ++i)
    {
        if (afLow[i] > afHigh[i])
        {
            return 0.0f;
        }
    }
    return GalacticRandom::Float(afLow[iTech - 1], afHigh[iTech - 1]);
}

bool Reject(int iSender, unsigned int uActor, unsigned int uPlanet, const char* pcWhat, const char* pcWhy)
{
    EawLog("galactic market refused %s %s actor %u at %s: %s", pcWhat, PlayerName(iSender), uActor,
           uPlanet < GalacticSim::Planets() ? PlanetName(uPlanet) : "?", pcWhy);
    return false;
}
}

bool GalacticMarket::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic market: out of memory for the market tables (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    ReadItems();
    return true;
}

void GalacticMarket::End()
{
    if (spState)
    {
        EawFree(spState);
        spState = 0;
    }
}

const char* GalacticMarket::Spot(unsigned int uActor, unsigned int uPlanet)
{
    if (!spState || !Live(uActor))
    {
        return "no live actor";
    }
    if (uPlanet >= GalacticSim::Planets())
    {
        return "no such planet";
    }
    if (!GalacticCovert::OpposingPlanet(GalacticSim::ObjectAt(uActor).iOwner, uPlanet))
    {
        return "the planet's target allegiance is own or allied";
    }
    const Object uOwner = FactionOf(GalacticSim::Planet(uPlanet).iOwner);
    if (uOwner == kNone || !FocDatabase::GetBool(uOwner, "Is_Playable", false))
    {
        return "the planet's current allegiance is not playable";
    }
    const int iType = GalacticCorruption::Current(uPlanet);
    if (iType == GalacticCorruption::kBlackMarket)
    {
        return 0;
    }
    bool bSlot = false;
    for (unsigned int i = 0; i < GalacticCorruption::kSlots; ++i)
    {
        const GalacticCorruption::Slot* const pSlot = GalacticCorruption::SlotOf(uPlanet, i);
        bSlot = bSlot || (pSlot && pSlot->iType == GalacticCorruption::kBlackMarket);
    }
    if (!bSlot)
    {
        return "the planet cannot host a black market";
    }
    return iType == GalacticCorruption::kNone ? "no black market is established there"
                                              : "the planet has another corruption";
}

bool GalacticMarket::Prepare(int iSender, unsigned int uActor, unsigned int uPlanet)
{
    const char* const pcWhat = "prepare";
    if (!ValidPlayer(iSender) || !Live(uActor) || GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no live actor of the sender");
    }
    const Object uType = HeldType(GalacticSim::ObjectAt(uActor));
    const GalacticAbilities::Profile* const pProfile =
        GalacticAbilities::ProfileOf(uType, GalacticAbilities::kBlackMarket);
    if (!pProfile)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no activated black market ability");
    }
    const char* const pcWhy = Spot(uActor, uPlanet);
    if (pcWhy)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, pcWhy);
    }
    const Object uSeller = FactionOf(GalacticSim::Planet(uPlanet).iOwner);
    Offer kOffer;
    memset(&kOffer, 0, sizeof(kOffer));
    for (unsigned int i = 0; i < spState->uItems; ++i)
    {
        if (spState->akItems[i].uFaction != uSeller)
        {
            continue;
        }
        bool bUncommon = false;
        const float fPrice = PriceOf(spState->akItems[i], iSender, pProfile->uNode, uPlanet, &bUncommon);
        if (!JsMath::Finite(fPrice))
        {
            EawLog("galactic market row refused %s at %s: its price is not a finite number", spState->akItems[i].pcName,
                   PlanetName(uPlanet));
            continue;
        }
        kOffer.akRows[kOffer.uRows++] = {i, fPrice, spState->aabOwned[iSender][i], bUncommon};
    }
    if (!kOffer.uRows)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "nothing to offer");
    }
    kOffer.bOpen = true;
    kOffer.uFrame = GalacticClock::ModeFrame();
    kOffer.uActor = uActor;
    kOffer.uActorSerial = GalacticSim::ObjectAt(uActor).uSerial;
    kOffer.uActorType = uType;
    kOffer.uPlanet = uPlanet;
    kOffer.fAbsence = Absence(pProfile->uNode, GalacticTech::Displayed(iSender));
    if (!GalacticAiData::HumanSeat(iSender))
    {
        float afWeights[kMaxItems] = {};
        for (unsigned int r = 0; r < kOffer.uRows; ++r)
        {
            const OfferRow& kRow = kOffer.akRows[r];
            afWeights[r] =
                !kRow.bOwned && kRow.fPrice <= GalacticSim::Player((unsigned int)iSender).fCredits ? kRow.fPrice : 0.0f;
        }
        const int iChoice = GalacticRandom::Sample(afWeights, kOffer.uRows);
        if (iChoice < 0)
        {
            return Reject(iSender, uActor, uPlanet, pcWhat, "the computer finds nothing new it can pay for");
        }
        spState->akOffers[iSender] = kOffer;
        const bool bDone = Buy(iSender, uActor, uPlanet, iChoice);
        spState->akOffers[iSender].bOpen = false;
        return bDone;
    }
    kOffer.uSerial = GalacticAbilities::NextOffer();
    spState->akOffers[iSender] = kOffer;
    EawLog("galactic market offer %u %s actor %u %s at %s seller %s rows %u absence %.9g draws %u", kOffer.uSerial,
           PlayerName(iSender), uActor, FocDatabase::Name(uType), PlanetName(uPlanet), FocDatabase::Name(uSeller),
           kOffer.uRows, kOffer.fAbsence, GalacticRandom::Draws());
    for (unsigned int r = 0; r < kOffer.uRows; ++r)
    {
        const OfferRow& kRow = kOffer.akRows[r];
        EawLog("galactic market row %u %s price %.9g%s%s", r, spState->akItems[kRow.uItem].pcName, kRow.fPrice,
               kRow.bUncommon ? " uncommon" : "", kRow.bOwned ? " owned" : "");
    }
    GalacticSim::Emit("market_offer");
    return true;
}

bool GalacticMarket::Buy(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice)
{
    const char* const pcWhat = "buy";
    if (!ValidPlayer(iSender))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no such player");
    }
    Offer& kOffer = spState->akOffers[iSender];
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
    const OfferRow kRow = kOffer.akRows[iChoice];
    if (GalacticSim::Player((unsigned int)iSender).fCredits < kRow.fPrice)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the credits are short");
    }
    if (kRow.fPrice > 0.0f)
    {
        GalacticEconomy::AdjustCredits(iSender, -kRow.fPrice);
    }
    spState->aabOwned[iSender][kRow.uItem] = true;
    kOffer.bOpen = false;
    GalacticAbilities::Consume(uActor, uPlanet, kOffer.fAbsence);
    GalacticCovert::Note(GalacticAbilities::kBlackMarket, iSender, uActor, kOffer.uActorType, uPlanet, kNone,
                         kRow.fPrice, 0.0f, 0, spState->akItems[kRow.uItem].pcName);
    EawLog("galactic market buy %s actor %u %s at %s row %d %s price %.9g credits %.9g absence %.9g",
           PlayerName(iSender), uActor, FocDatabase::Name(kOffer.uActorType), PlanetName(uPlanet), iChoice,
           spState->akItems[kRow.uItem].pcName, kRow.fPrice, GalacticSim::Player((unsigned int)iSender).fCredits,
           kOffer.fAbsence);
    GalacticSim::Emit("ability");
    return true;
}

const GalacticMarket::Offer* GalacticMarket::OfferOf(int iPlayer)
{
    return ValidPlayer(iPlayer) && spState->akOffers[iPlayer].bOpen ? &spState->akOffers[iPlayer] : 0;
}

void GalacticMarket::CloseOffer(int iPlayer)
{
    if (ValidPlayer(iPlayer))
    {
        spState->akOffers[iPlayer].bOpen = false;
    }
}

unsigned int GalacticMarket::Items()
{
    return spState ? spState->uItems : 0;
}

const GalacticMarket::Item& GalacticMarket::ItemAt(unsigned int uItem)
{
    static const Item skNone = {};
    return uItem < Items() ? spState->akItems[uItem] : skNone;
}

bool GalacticMarket::Owned(int iPlayer, unsigned int uItem)
{
    return ValidPlayer(iPlayer) && uItem < Items() && spState->aabOwned[iPlayer][uItem];
}
