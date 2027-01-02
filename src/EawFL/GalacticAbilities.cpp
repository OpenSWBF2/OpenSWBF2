#include "EawFL/GalacticAbilities.h"

#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/GalacticVictory.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticSim::FactionOf;
using GalacticSim::HeldType;
using GalacticSim::Live;
using GalacticSim::PlanetName;
using GalacticSim::PlayerName;
using GalacticTypes::SameName;

struct Kind
{
    unsigned int uCode;
    const char* pcName;
    const char* pcTag;
    const char* pcNames;
    const char* pcText;
};

const Kind kakKinds[] = {
    {GalacticAbilities::kDestroy, "destroy_planet", "Planet_Destruction_Ability", "Activated_Destroy_Planet_Ability_Names",
     "TEXT_TOOLTIP_ABILITY_DESTROY_PLANET_NAME"},
    {GalacticAbilities::kSlice, "slice", "Slicer_Ability", "Activated_Slice_Ability_Names", "TEXT_ABILITY_SLOT_SLICE"},
    {GalacticAbilities::kBlackMarket, "black_market", "Black_Market_Ability", "Activated_Black_Market_Ability_Names",
     "TEXT_ABILITY_SLOT_BLACK_MARKET"},
    {GalacticAbilities::kSabotage, "sabotage", "Galactic_Sabotage_Ability", "Activated_Sabotage_Ability_Names",
     "TEXT_ABILITY_SLOT_SABOTAGE"},
    {GalacticAbilities::kSpy, "spy", "System_Spy_Ability", "Activated_System_Spy_Ability_Names",
     "TEXT_ABILITY_SLOT_SPY"},
    {GalacticAbilities::kNeutralize, "neutralize", "Neutralize_Hero_Ability", "Activated_Neutralize_Hero_Ability_Names",
     "TEXT_ABILITY_SLOT_NEUTRALIZE_HERO"},
    {GalacticAbilities::kSiphon, "siphon", "Siphon_Credits_Ability", "Activated_Siphon_Credits_Ability_Names",
     "TEXT_ABILITY_SLOT_SIPHON_CREDITS"},
    {GalacticAbilities::kCorrupt, "corrupt", "Corruption_Ability", "Activated_Corrupt_Planet_Ability_Names",
     "TEXT_ABILITY_SLOT_CORRUPT_PLANET"},
    {GalacticAbilities::kRemove, "remove_corruption", "Remove_Corruption_Ability",
     "Activated_Remove_Corruption_Ability_Names", "TEXT_ABILITY_SLOT_REMOVE_CORRUPTION"},
    {GalacticAbilities::kHack, "hack", "Hack_Super_Weapon_Ability", "Activated_Hack_Super_Weapon_Ability_Names",
     "TEXT_ABILITY_SLOT_HACK_SUPER_WEAPON"},
};

const unsigned int kKinds = sizeof(kakKinds) / sizeof(kakKinds[0]);

struct State
{
    GalacticAbilities::Profile akProfiles[GalacticAbilities::kMaxProfiles];
    unsigned int uProfiles;
    GalacticAbilities::Result akResults[GalacticAbilities::kMaxResults];
    unsigned int uSerial;
    unsigned int uOffers;
};

struct Offer
{
    unsigned int uCode;
    unsigned int uPlanet;
    unsigned int uSerial;
};

State* spState = 0;

const Kind* KindOf(unsigned int uCode)
{
    for (unsigned int k = 0; k < kKinds; ++k)
    {
        if (kakKinds[k].uCode == uCode)
        {
            return &kakKinds[k];
        }
    }
    return 0;
}

bool Yes(const char* pcValue)
{
    return pcValue && (SameName(pcValue, "yes") || SameName(pcValue, "true") || SameName(pcValue, "1"));
}

bool NotNo(const char* pcValue)
{
    const char* const pcText = pcValue ? pcValue : "";
    return !(SameName(pcText, "no") || SameName(pcText, "false") || SameName(pcText, "0"));
}

bool Listed(const char* pcConstant, const char* pcName)
{
    bool bFound = false;
    GalacticTypes::ForEachListItem(FocDatabase::TheConstants(), pcConstant, [&](const char* pcItem) {
        bFound = SameName(pcItem, pcName);
        return !bFound;
    });
    return bFound;
}

void AddProfiles(Object uType)
{
    for (unsigned int k = 0; k < kKinds; ++k)
    {
        const Kind& kKind = kakKinds[k];
        GalacticTypes::ForEachOwnAbility(uType, kKind.pcTag, [&](FocDatabase::Node uNode) {
            if (!Listed(kKind.pcNames, FocDatabase::NodeName(uNode)))
            {
                return;
            }
            if (spState->uProfiles >= GalacticAbilities::kMaxProfiles)
            {
                EawLog("galactic ability profile refused %s %s: the table of %u is full", FocDatabase::Name(uType),
                       kKind.pcName, GalacticAbilities::kMaxProfiles);
                return;
            }
            GalacticAbilities::Profile& p = spState->akProfiles[spState->uProfiles++];
            char acStyle[64];
            const char* const pcStyle = GalacticTypes::NodeValue(uNode, "Activation_Style");
            FocNumbers::Trim(pcStyle ? pcStyle : "Ground_Activated", acStyle, sizeof(acStyle));
            p.uType = uType;
            p.uCode = kKind.uCode;
            p.uNode = uNode;
            p.bGround = !acStyle[0] || SameName(acStyle, "Ground_Activated");
            p.bEnabled = NotNo(GalacticTypes::NodeValue(uNode, "Initially_Enabled"));
            p.bDespawn = Yes(GalacticTypes::NodeValue(uNode, "Causes_Despawn"));
            p.uMask = kKind.uCode == GalacticAbilities::kSpy ? GalacticFog::SpyMask(uNode) : 0u;
            p.fSeconds = GalacticTypes::NodeFloat(uNode, "Duration_In_Secs", 0.0f);
            p.fRange = FocDatabase::GetFloat(uType, "Galactic_Influence_Range", 0.0f);
        });
    }
}

const GalacticAbilities::Profile* OwnProfile(Object uType, unsigned int uCode)
{
    for (unsigned int i = 0; spState && i < spState->uProfiles; ++i)
    {
        const GalacticAbilities::Profile& p = spState->akProfiles[i];
        if (p.uType == uType && p.uCode == uCode && p.bGround && p.bEnabled)
        {
            return &p;
        }
    }
    return 0;
}

bool Refused(unsigned int uObject, unsigned int uCode, unsigned int uPlanet, const char* pcWhy)
{
    EawLog("galactic ability refused %u %s at %s: %s", uObject, GalacticAbilities::CodeName(uCode),
           uPlanet < GalacticSim::Planets() ? PlanetName(uPlanet) : "?", pcWhy);
    return false;
}

GalacticAbilities::Result* NewResult(unsigned int uObject, unsigned int uPlanet, unsigned int uCode)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    GalacticAbilities::Result& r = spState->akResults[spState->uSerial % GalacticAbilities::kMaxResults];
    memset(&r, 0, sizeof(r));
    r.uSerial = ++spState->uSerial;
    r.uActor = uObject;
    r.uType = HeldType(kObject);
    r.iOwner = kObject.iOwner;
    r.uPlanet = uPlanet;
    r.uCode = uCode;
    r.uFrame = GalacticClock::ModeFrame();
    return &r;
}

bool ExecuteSpy(unsigned int uObject, unsigned int uPlanet)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const GalacticAbilities::Profile* const p = GalacticAbilities::ProfileOf(HeldType(kObject), GalacticAbilities::kSpy);
    unsigned int uExpiry = 0;
    if (!p || !GalacticFog::ExpiryFrame(p->fSeconds, GalacticClock::ModeFrame(), &uExpiry))
    {
        return Refused(uObject, GalacticAbilities::kSpy, uPlanet, "no spy duration");
    }
    GalacticAbilities::Result* const pResult = NewResult(uObject, uPlanet, GalacticAbilities::kSpy);
    const unsigned int uAbility = (unsigned int)(p - spState->akProfiles) + 1;
    pResult->uExpiry = uExpiry;
    pResult->bSuccess = GalacticFog::AddSource(kObject.iOwner, uPlanet, p->uMask, uExpiry, uObject, uAbility);
    EawLog("galactic ability spy %u %s owner %s planet %s mask %u frame %u expiry %u %s", uObject,
           FocDatabase::Name(pResult->uType), PlayerName(kObject.iOwner), PlanetName(uPlanet), p->uMask,
           pResult->uFrame, uExpiry, pResult->bSuccess ? "added" : "refused");
    if (pResult->bSuccess)
    {
        GalacticStory::HeroLanded(uObject, uPlanet);
    }
    if (pResult->bSuccess && p->bDespawn)
    {
        GalacticAbilities::Consume(uObject, uPlanet, 0.0f, -1, true, false);
    }
    GalacticSim::Emit("ability");
    return pResult->bSuccess;
}

Offer OpenOffer(int iPlayer, unsigned int uObject, unsigned int uSkip)
{
    Offer kOpen = {GalacticAbilities::kNoCode, GalacticFleets::kNoPlanet, 0};
    const auto fnTake = [&](unsigned int uCode, const auto* pOffer) {
        if (kOpen.uCode == GalacticAbilities::kNoCode && uCode != uSkip && pOffer && pOffer->uActor == uObject &&
            pOffer->uActorSerial == GalacticSim::ObjectAt(uObject).uSerial)
        {
            kOpen = {uCode, pOffer->uPlanet, pOffer->uSerial};
        }
    };
    fnTake(GalacticAbilities::kCorrupt, GalacticCorruption::OfferOf(iPlayer));
    fnTake(GalacticAbilities::kSabotage, GalacticCovert::OfferOf(iPlayer));
    fnTake(GalacticAbilities::kNeutralize, GalacticCovert::NeutralizeOfferOf(iPlayer));
    fnTake(GalacticAbilities::kBlackMarket, GalacticMarket::OfferOf(iPlayer));
    fnTake(GalacticAbilities::kHack, GalacticCovert::HackOfferOf(iPlayer));
    fnTake(GalacticAbilities::kSlice, GalacticTech::OfferOf(iPlayer));
    return kOpen;
}

void CloseOffer(int iPlayer, unsigned int uCode)
{
    if (uCode == GalacticAbilities::kCorrupt)
    {
        GalacticCorruption::CloseOffer(iPlayer);
    }
    else if (uCode == GalacticAbilities::kBlackMarket)
    {
        GalacticMarket::CloseOffer(iPlayer);
    }
    else if (uCode == GalacticAbilities::kSlice)
    {
        GalacticTech::CloseOffer(iPlayer);
    }
    else
    {
        GalacticCovert::CloseOffer(iPlayer, uCode);
    }
}

void CloseReplaced(int iPlayer, unsigned int uObject, unsigned int uKeep)
{
    for (Offer k = OpenOffer(iPlayer, uObject, uKeep); k.uCode != GalacticAbilities::kNoCode;
         k = OpenOffer(iPlayer, uObject, uKeep))
    {
        EawLog("galactic ability offer %u closed %u %s: replaced by %s", k.uSerial, uObject,
               GalacticAbilities::CodeName(k.uCode), GalacticAbilities::CodeName(uKeep));
        CloseOffer(iPlayer, k.uCode);
    }
}

bool FindOffer(const GalacticSim::Command& kCommand, Offer* pOut)
{
    const int iSender = kCommand.aiArg[3];
    const unsigned int uObject = (unsigned int)kCommand.aiArg[0];
    const unsigned int uSerial = (unsigned int)kCommand.aiArg[1];
    if (!GalacticSim::ValidPlayer(iSender) || !Live(uObject) || GalacticSim::ObjectAt(uObject).iOwner != iSender)
    {
        return Refused(uObject, GalacticAbilities::kNoCode, GalacticFleets::kNoPlanet,
                       "the sender owns no such live actor");
    }
    *pOut = OpenOffer(iSender, uObject, GalacticAbilities::kNoCode);
    if (!uSerial || pOut->uSerial != uSerial)
    {
        EawLog("galactic ability offer %u of actor %u is stale or closed", uSerial, uObject);
        return false;
    }
    return true;
}

bool Perform(int iSender, unsigned int uObject, unsigned int uPlanet, unsigned int uCode)
{
    switch (uCode)
    {
    case GalacticAbilities::kSpy:
        return ExecuteSpy(uObject, uPlanet);
    case GalacticAbilities::kSlice:
        return GalacticTech::Prepare(iSender, uObject, uPlanet);
    case GalacticAbilities::kCorrupt:
        return GalacticCorruption::PrepareCorruption(iSender, uObject, uPlanet);
    case GalacticAbilities::kRemove:
        return GalacticCorruption::ExecuteRemoval(iSender, uObject, uPlanet);
    case GalacticAbilities::kSiphon:
        return GalacticCovert::ExecuteSiphon(iSender, uObject, uPlanet);
    case GalacticAbilities::kSabotage:
        return GalacticCovert::PrepareSabotage(iSender, uObject, uPlanet);
    case GalacticAbilities::kNeutralize:
        return GalacticCovert::PrepareNeutralize(iSender, uObject, uPlanet);
    case GalacticAbilities::kBlackMarket:
        return GalacticMarket::Prepare(iSender, uObject, uPlanet);
    case GalacticAbilities::kHack:
        return GalacticCovert::PrepareHack(iSender, uObject, uPlanet);
    default:
        return Refused(uObject, uCode, uPlanet, "no execute path");
    }
}

bool Dispatch(int iSender, unsigned int uObject, unsigned int uPlanet, unsigned int uCode)
{
    if (!Perform(iSender, uObject, uPlanet, uCode))
    {
        return false;
    }
    CloseReplaced(iSender, uObject, uCode);
    return true;
}

bool HeroFlag(Object uType)
{
    return uType != kNone &&
           (FocDatabase::GetBool(uType, "Is_Named_Hero", false) || FocDatabase::GetBool(uType, "Is_Generic_Hero", false));
}

bool Undiscovered(int iPlayer, unsigned int uCode, unsigned int uPlanet)
{
    const bool bGated = uCode == GalacticAbilities::kCorrupt || uCode == GalacticAbilities::kSabotage ||
                        uCode == GalacticAbilities::kHack || uCode == GalacticAbilities::kSlice;
    return bGated && GalacticAiData::HumanSeat(iPlayer) && !GalacticFog::Discovered(uPlanet, iPlayer);
}

const char* CorruptSpot(unsigned int uObject, unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iOwner = kPlanet.iOwner;
    const Object uFaction = FactionOf(iOwner);
    bool bChoices = false;
    for (unsigned int i = 0; i < GalacticCorruption::kSlots && !bChoices; ++i)
    {
        const GalacticCorruption::Slot* const pSlot = GalacticCorruption::SlotOf(uPlanet, i);
        bChoices = pSlot && pSlot->iType != GalacticCorruption::kNone;
    }
    if (iOwner < 0 || uFaction == kNone)
    {
        return "the planet has no owner";
    }
    if (kPlanet.bDestroyed)
    {
        return "the planet is destroyed";
    }
    if (!FocDatabase::GetBool(kPlanet.uType, "Planet_Retains_Residual_Influence", true))
    {
        return "the planet keeps no residual influence";
    }
    if (FocDatabase::GetBool(uFaction, "Is_Neutral", false))
    {
        return "the owner is neutral";
    }
    const int iActor = GalacticSim::ObjectAt(uObject).iOwner;
    if (iActor == iOwner || GalacticTypes::Allied(FactionOf(iActor), uFaction))
    {
        return "the planet is own or allied";
    }
    if (GalacticCorruption::Corrupted(uPlanet) || GalacticCorruption::Transitioning(uPlanet))
    {
        return "the planet is corrupted or in transition";
    }
    return bChoices ? 0 : "the planet has no corruption choice";
}

const char* RemoveSpot(unsigned int uObject, unsigned int uPlanet)
{
    if (!GalacticCorruption::Corrupted(uPlanet) || GalacticCorruption::Transitioning(uPlanet))
    {
        return "the planet is not corrupted or is in transition";
    }
    unsigned int uBy = 0;
    return GalacticPolitics::Controller(uPlanet, &uBy) == GalacticSim::ObjectAt(uObject).iOwner
               ? 0
               : "the planet is not the actor's";
}
}

bool GalacticAbilities::Consume(unsigned int uActor, unsigned int uPlanet, float fSeconds, int iKiller, bool bReturn,
                                bool bDetach)
{
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uActor);
    const Object uType = HeldType(kObject);
    const bool bScheduled =
        bReturn && IsHero(uType) && GalacticHeroes::Schedule(uActor, kObject.uPlanet, fSeconds, iKiller);
    GalacticSim::Retire(uActor);
    GalacticSim::DropLayout(uActor);
    if (kObject.uFleet != GalacticFleets::kNoFleet)
    {
        GalacticFleets::Remove(kObject.uFleet, uActor);
        GalacticFleets::Sweep();
    }
    if (bDetach)
    {
        GalacticFog::RemoveSourcesOf(uActor);
    }
    EawLog("galactic ability consumed %u %s owner %s planet %s", uActor, FocDatabase::Name(kObject.uType),
           PlayerName(kObject.iOwner), PlanetName(uPlanet));
    GalacticScoring::UnitDestroyed(uActor, kObject.uType, kObject.iOwner, iKiller, uPlanet);
    if (bScheduled)
    {
        GalacticVictory::HeroLost(uActor, iKiller);
    }
    EawLog("galactic event story_defeat %s %s planet %s", FocDatabase::Name(kObject.uType), FocDatabase::Name(uType),
           PlanetName(uPlanet));
    return bScheduled;
}

bool GalacticAbilities::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic abilities: out of memory for the ability host (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uTypes; ++i)
    {
        AddProfiles(FocDatabase::At(FocDatabase::GameObjects, i));
    }
    EawLog("galactic abilities begin: profiles %u/%u results capacity %u", spState->uProfiles, kMaxProfiles,
           kMaxResults);
    if (GalacticSim::Verbose())
    {
        for (unsigned int i = 0; i < spState->uProfiles; ++i)
        {
            const Profile& p = spState->akProfiles[i];
            EawLog("galactic ability profile %s %s %s ground %d enabled %d despawn %d mask %u seconds %.9g range %.9g",
                   FocDatabase::Name(p.uType), CodeName(p.uCode), FocDatabase::NodeName(p.uNode), p.bGround ? 1 : 0,
                   p.bEnabled ? 1 : 0, p.bDespawn ? 1 : 0, p.uMask, p.fSeconds, p.fRange);
        }
    }
    return true;
}

void GalacticAbilities::End()
{
    if (!spState)
    {
        return;
    }
    EawLog("galactic abilities end: results %u, last %u kept", spState->uSerial, GalacticAbilities::Results());
    EawFree(spState);
    spState = 0;
}

bool GalacticAbilities::IsHero(Object uType)
{
    bool bHero = HeroFlag(uType);
    if (!bHero && uType != kNone)
    {
        const auto fnMember = [&](const char* pcName) {
            bHero = HeroFlag(FocDatabase::Find(FocDatabase::GameObjects, pcName));
            return !bHero;
        };
        GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
        if (!bHero)
        {
            GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
        }
    }
    return bHero;
}

const char* GalacticAbilities::CodeName(unsigned int uCode)
{
    if (uCode == kRaid)
    {
        return "raid";
    }
    const Kind* const pKind = KindOf(uCode);
    return pKind ? pKind->pcName : "none";
}

const char* GalacticAbilities::CodeText(unsigned int uCode)
{
    if (uCode == kRaid)
    {
        return "TEXT_ABILITY_SLOT_RAID";
    }
    const Kind* const pKind = KindOf(uCode);
    return pKind ? pKind->pcText : "";
}

const GalacticAbilities::Profile* GalacticAbilities::ProfileOf(Object uType, unsigned int uCode)
{
    if (uType == kNone)
    {
        return 0;
    }
    const Profile* pFound = OwnProfile(uType, uCode);
    const auto fnMember = [&](const char* pcName) {
        pFound = OwnProfile(FocDatabase::Find(FocDatabase::GameObjects, pcName), uCode);
        return !pFound;
    };
    if (!pFound)
    {
        GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    }
    if (!pFound)
    {
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    }
    return pFound;
}

bool GalacticAbilities::HasProfile(Object uType)
{
    for (unsigned int i = 0; spState && uType != kNone && i < spState->uProfiles; ++i)
    {
        if (spState->akProfiles[i].uType == uType)
        {
            return true;
        }
    }
    return false;
}

bool GalacticAbilities::Enabled(unsigned int uObject, unsigned int uCode, unsigned int uPlanet, const char** ppcReason)
{
    const char* pcWhy = 0;
    const Kind* const pKind = KindOf(uCode);
    if (!spState || !Live(uObject))
    {
        pcWhy = "no live actor";
    }
    else if (uPlanet >= GalacticSim::Planets() || GalacticSim::Planet(uPlanet).bBackground)
    {
        pcWhy = "no such planet";
    }
    else if (!pKind || uCode == kDestroy)
    {
        pcWhy = "not an ability slot kind";
    }
    else if (!ProfileOf(HeldType(GalacticSim::ObjectAt(uObject)), uCode))
    {
        pcWhy = "no enabled ground-activated ability of that kind";
    }
    else if (Undiscovered(GalacticSim::ObjectAt(uObject).iOwner, uCode, uPlanet))
    {
        pcWhy = "the planet is not discovered";
    }
    else if (uCode == kSpy)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
        const int iOwner = GalacticSim::ObjectAt(uObject).iOwner;
        if (kPlanet.bDestroyed)
        {
            pcWhy = "the planet is destroyed";
        }
        else if (kPlanet.iOwner == iOwner || (kPlanet.iOwner >= 0 &&
                                              GalacticTypes::Allied(FactionOf(iOwner), FactionOf(kPlanet.iOwner))))
        {
            pcWhy = "the planet is own or allied";
        }
    }
    else if (uCode == kSlice && !GalacticTech::CanSlice(uObject, uPlanet))
    {
        pcWhy = "nothing to slice there";
    }
    else if (uCode == kCorrupt)
    {
        pcWhy = CorruptSpot(uObject, uPlanet);
    }
    else if (uCode == kRemove)
    {
        pcWhy = RemoveSpot(uObject, uPlanet);
    }
    else if (uCode == kSiphon)
    {
        pcWhy = GalacticCovert::SiphonSpot(uObject, uPlanet);
    }
    else if (uCode == kSabotage)
    {
        pcWhy = GalacticCovert::SabotageSpot(uObject, uPlanet);
    }
    else if (uCode == kNeutralize)
    {
        pcWhy = GalacticCovert::NeutralizeSpot(uObject, uPlanet);
    }
    else if (uCode == kBlackMarket)
    {
        pcWhy = GalacticMarket::Spot(uObject, uPlanet);
    }
    else if (uCode == kHack)
    {
        pcWhy = GalacticCovert::HackSpot(uObject, uPlanet);
    }
    if (ppcReason)
    {
        *ppcReason = pcWhy ? pcWhy : "";
    }
    return !pcWhy;
}

unsigned int GalacticAbilities::SlotFor(unsigned int uObject, unsigned int uPlanet, bool* pbEnabled,
                                        const char** ppcReason)
{
    for (unsigned int k = 0; k < kKinds; ++k)
    {
        const char* pcWhy = "";
        if (kakKinds[k].uCode == kDestroy)
        {
            continue;
        }
        if (Enabled(uObject, kakKinds[k].uCode, uPlanet, &pcWhy))
        {
            *pbEnabled = true;
            *ppcReason = "";
            return kakKinds[k].uCode;
        }
    }
    *pbEnabled = false;
    *ppcReason = "";
    return kNoCode;
}

bool GalacticAbilities::Prepare(const GalacticSim::Command& kCommand)
{
    const int iSender = kCommand.aiArg[3];
    const unsigned int uObject = (unsigned int)kCommand.aiArg[0];
    const unsigned int uPlanet = (unsigned int)kCommand.aiArg[1];
    const unsigned int uCode = (unsigned int)kCommand.aiArg[2];
    if (GalacticClock::Paused())
    {
        return Refused(uObject, uCode, uPlanet, "paused");
    }
    if (!Live(uObject) || GalacticSim::ObjectAt(uObject).iOwner != iSender)
    {
        return Refused(uObject, uCode, uPlanet, "the sender owns no such live actor");
    }
    const char* pcWhy = "";
    if (!Enabled(uObject, uCode, uPlanet, &pcWhy))
    {
        return Refused(uObject, uCode, uPlanet, pcWhy);
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (kObject.uFleet == GalacticFleets::kNoFleet)
    {
        if (kObject.uPlanet != uPlanet)
        {
            return Refused(uObject, uCode, uPlanet, "the landed actor is elsewhere");
        }
        EawLog("galactic ability order %u %s %s here", uObject, CodeName(uCode), PlanetName(uPlanet));
        return Dispatch(iSender, uObject, uPlanet, uCode);
    }
    const unsigned int uFleet = kObject.uFleet;
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.uPlanet == GalacticFleets::kNoPlanet)
    {
        return Refused(uObject, uCode, uPlanet, "the actor's fleet is not in orbit");
    }
    if (kFleet.uPlanet == uPlanet)
    {
        EawLog("galactic ability order %u %s %s here", uObject, CodeName(uCode), PlanetName(uPlanet));
        return Dispatch(iSender, uObject, uPlanet, uCode);
    }
    if (kFleet.uMembers != 1)
    {
        return Refused(uObject, uCode, uPlanet, "the actor's fleet holds more than the actor");
    }
    if (!GalacticFleets::Move(iSender, uFleet, uPlanet, -1, true))
    {
        return Refused(uObject, uCode, uPlanet, "the move was refused");
    }
    GalacticFleets::Fleet& kMoving = GalacticFleets::Edit(uFleet);
    kMoving.iPendingSpot = (int)uPlanet;
    kMoving.uPendingCode = uCode;
    kMoving.uPendingActor = uObject;
    kMoving.uPendingSerial = kObject.uSerial;
    EawLog("galactic ability order %u %s %s pending fleet %u", uObject, CodeName(uCode), PlanetName(uPlanet), uFleet);
    return true;
}

bool GalacticAbilities::Execute(const GalacticSim::Command& kCommand)
{
    const int iSender = kCommand.aiArg[3];
    const unsigned int uObject = (unsigned int)kCommand.aiArg[0];
    const int iChoice = kCommand.aiArg[2];
    Offer kOffer;
    if (GalacticClock::Paused())
    {
        return Refused(uObject, kNoCode, GalacticFleets::kNoPlanet, "paused");
    }
    if (!FindOffer(kCommand, &kOffer))
    {
        return false;
    }
    switch (kOffer.uCode)
    {
    case kCorrupt:
        return GalacticCorruption::ExecuteCorruption(iSender, uObject, kOffer.uPlanet, iChoice);
    case kSabotage:
        return GalacticCovert::ExecuteSabotage(iSender, uObject, kOffer.uPlanet, iChoice);
    case kNeutralize:
        return GalacticCovert::ExecuteNeutralize(iSender, uObject, kOffer.uPlanet, iChoice);
    case kBlackMarket:
        return GalacticMarket::Buy(iSender, uObject, kOffer.uPlanet, iChoice);
    case kHack:
        return GalacticCovert::ExecuteHack(iSender, uObject, kOffer.uPlanet, iChoice);
    default:
        break;
    }
    const char* pcWhy = "";
    if (!Enabled(uObject, kSlice, kOffer.uPlanet, &pcWhy))
    {
        return Refused(uObject, kSlice, kOffer.uPlanet, pcWhy);
    }
    return GalacticTech::ExecuteSlice(iSender, uObject, kOffer.uPlanet, (unsigned int)iChoice);
}

bool GalacticAbilities::Cancel(const GalacticSim::Command& kCommand)
{
    Offer kOffer;
    if (!FindOffer(kCommand, &kOffer))
    {
        return false;
    }
    CloseOffer(kCommand.aiArg[3], kOffer.uCode);
    EawLog("galactic ability offer %u closed %d %s at %s: cancelled", kOffer.uSerial, kCommand.aiArg[0],
           CodeName(kOffer.uCode), PlanetName(kOffer.uPlanet));
    GalacticSim::Emit("ability_cancel");
    return true;
}

bool GalacticAbilities::OnDeployedToPlanet(unsigned int uObject, unsigned int uPlanet)
{
    const Profile* apOrder[kKinds];
    unsigned int uOrder = 0;
    for (unsigned int k = 0; k < kKinds && Live(uObject); ++k)
    {
        const Profile* const pProfile = ProfileOf(HeldType(GalacticSim::ObjectAt(uObject)), kakKinds[k].uCode);
        if (pProfile)
        {
            apOrder[uOrder++] = pProfile;
        }
    }
    std::sort(apOrder, apOrder + uOrder, [](const Profile* pA, const Profile* pB) { return pA->uNode < pB->uNode; });
    bool bStarted = false;
    for (unsigned int k = 0; k < uOrder && Live(uObject); ++k)
    {
        const unsigned int uCode = apOrder[k]->uCode;
        const int iOwner = GalacticSim::ObjectAt(uObject).iOwner;
        if (uCode == kDestroy)
        {
            bStarted = GalacticDestruction::Deploy(uObject, uPlanet) || bStarted;
        }
        else if (Enabled(uObject, uCode, uPlanet, 0))
        {
            EawLog("galactic ability deploy %s %u %s %s at %s frame %u", PlayerName(iOwner), uObject,
                   FocDatabase::Name(HeldType(GalacticSim::ObjectAt(uObject))), CodeName(uCode), PlanetName(uPlanet),
                   GalacticClock::ModeFrame());
            bStarted = Dispatch(iOwner, uObject, uPlanet, uCode) || bStarted;
        }
    }
    return bStarted;
}

bool GalacticAbilities::OfferLive(int iPlayer, unsigned int uActor, unsigned int uSerial)
{
    if (!Live(uActor) || GalacticSim::ObjectAt(uActor).iOwner != iPlayer)
    {
        return false;
    }
    const Offer kOffer = OpenOffer(iPlayer, uActor, kNoCode);
    return uSerial && kOffer.uSerial == uSerial && !GalacticSim::Planet(kOffer.uPlanet).bDestroyed &&
           GalacticCovert::AnyRowLive(iPlayer, kOffer.uCode);
}

unsigned int GalacticAbilities::NextOffer()
{
    if (!++spState->uOffers)
    {
        ++spState->uOffers;
    }
    return spState->uOffers;
}

void GalacticAbilities::Arrived(unsigned int uFleet, unsigned int uThere, unsigned int uPlanet, int iSpot)
{
    if (iSpot < 0 || iSpot != (int)uPlanet || uFleet >= GalacticFleets::Count())
    {
        return;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    const unsigned int uObject = kFleet.uPendingActor;
    const unsigned int uCode = kFleet.uPendingCode;
    const char* pcWhy = 0;
    if (GalacticClock::Paused())
    {
        pcWhy = "paused";
    }
    else if (!Live(uObject) || GalacticSim::ObjectAt(uObject).uSerial != kFleet.uPendingSerial)
    {
        pcWhy = "the actor is gone";
    }
    else if (GalacticSim::ObjectAt(uObject).uFleet != uThere || GalacticSim::ObjectAt(uObject).iOwner != kFleet.iOwner)
    {
        pcWhy = "the actor left its fleet";
    }
    else if (Enabled(uObject, uCode, uPlanet, &pcWhy))
    {
        pcWhy = 0;
    }
    if (pcWhy)
    {
        Dropped(uFleet, uPlanet, iSpot, pcWhy);
        return;
    }
    EawLog("galactic ability arrive %u %s %s fleet %u", uObject, CodeName(uCode), PlanetName(uPlanet), uThere);
    GalacticFog::RefreshFleetSpies(uThere);
    Dispatch(kFleet.iOwner, uObject, uPlanet, uCode);
}

void GalacticAbilities::Dropped(unsigned int uFleet, unsigned int uPlanet, int iSpot, const char* pcWhy)
{
    if (iSpot < 0 || uFleet >= GalacticFleets::Count())
    {
        return;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    EawLog("galactic ability pending dropped %u %s fleet %u %s: %s", kFleet.uPendingActor,
           CodeName(kFleet.uPendingCode), uFleet, PlanetName(uPlanet), pcWhy);
}

unsigned int GalacticAbilities::Profiles()
{
    return spState ? spState->uProfiles : 0;
}

unsigned int GalacticAbilities::Results()
{
    return spState ? (spState->uSerial < kMaxResults ? spState->uSerial : kMaxResults) : 0;
}

const GalacticAbilities::Result& GalacticAbilities::ResultAt(unsigned int uIndex)
{
    static const Result skNone = {};
    if (uIndex >= Results())
    {
        return skNone;
    }
    const unsigned int uFirst = spState->uSerial > kMaxResults ? spState->uSerial - kMaxResults : 0;
    return spState->akResults[(uFirst + uIndex) % kMaxResults];
}
