#include "EawFL/GalacticAbilities.h"

#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticTypes.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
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
    bool bLater;
};

const Kind kakKinds[] = {
    {GalacticAbilities::kDestroy, "destroy_planet", "Planet_Destruction_Ability", "Activated_Destroy_Planet_Ability_Names",
     "TEXT_TOOLTIP_ABILITY_DESTROY_PLANET_NAME", false},
    {GalacticAbilities::kSlice, "slice", "Slicer_Ability", "Activated_Slice_Ability_Names", "TEXT_ABILITY_SLOT_SLICE",
     false},
    {GalacticAbilities::kBlackMarket, "black_market", "Black_Market_Ability", "Activated_Black_Market_Ability_Names",
     "TEXT_ABILITY_SLOT_BLACK_MARKET", true},
    {GalacticAbilities::kSabotage, "sabotage", "Galactic_Sabotage_Ability", "Activated_Sabotage_Ability_Names",
     "TEXT_ABILITY_SLOT_SABOTAGE", true},
    {GalacticAbilities::kSpy, "spy", "System_Spy_Ability", "Activated_System_Spy_Ability_Names",
     "TEXT_ABILITY_SLOT_SPY", false},
    {GalacticAbilities::kNeutralize, "neutralize", "Neutralize_Hero_Ability", "Activated_Neutralize_Hero_Ability_Names",
     "TEXT_ABILITY_SLOT_NEUTRALIZE_HERO", true},
    {GalacticAbilities::kSiphon, "siphon", "Siphon_Credits_Ability", "Activated_Siphon_Credits_Ability_Names",
     "TEXT_ABILITY_SLOT_SIPHON_CREDITS", true},
    {GalacticAbilities::kCorrupt, "corrupt", "Corruption_Ability", "Activated_Corrupt_Planet_Ability_Names",
     "TEXT_ABILITY_SLOT_CORRUPT_PLANET", true},
    {GalacticAbilities::kRemove, "remove_corruption", "Remove_Corruption_Ability",
     "Activated_Remove_Corruption_Ability_Names", "TEXT_ABILITY_SLOT_REMOVE_CORRUPTION", true},
    {GalacticAbilities::kHack, "hack", "Hack_Super_Weapon_Ability", "Activated_Hack_Super_Weapon_Ability_Names",
     "TEXT_ABILITY_SLOT_HACK_SUPER_WEAPON", true},
};

const unsigned int kKinds = sizeof(kakKinds) / sizeof(kakKinds[0]);

struct State
{
    GalacticAbilities::Profile akProfiles[GalacticAbilities::kMaxProfiles];
    unsigned int uProfiles;
    GalacticAbilities::Result akResults[GalacticAbilities::kMaxResults];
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

Object ActorType(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
}

Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players()
               ? GalacticSim::Player((unsigned int)iPlayer).uFaction
               : kNone;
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

bool Live(unsigned int uObject)
{
    return uObject < GalacticSim::Objects() && GalacticSim::ObjectAt(uObject).bAlive;
}

GalacticAbilities::Result* NewResult(unsigned int uObject, unsigned int uPlanet, unsigned int uCode)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    GalacticAbilities::Result& r = spState->akResults[spState->uSerial % GalacticAbilities::kMaxResults];
    memset(&r, 0, sizeof(r));
    r.uSerial = ++spState->uSerial;
    r.uActor = uObject;
    r.uType = ActorType(kObject);
    r.iOwner = kObject.iOwner;
    r.uPlanet = uPlanet;
    r.uCode = uCode;
    r.uFrame = GalacticClock::ModeFrame();
    return &r;
}

void Consume(unsigned int uObject, unsigned int uPlanet)
{
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uObject);
    kObject.bAlive = false;
    GalacticSim::DropLayout(uObject);
    if (kObject.uFleet != GalacticFleets::kNoFleet)
    {
        GalacticFleets::Remove(kObject.uFleet, uObject);
        GalacticFleets::Sweep();
    }
    EawLog("galactic ability consumed %u %s owner %s planet %s", uObject, FocDatabase::Name(kObject.uType),
           PlayerName(kObject.iOwner), PlanetName(uPlanet));
}

bool ExecuteSpy(unsigned int uObject, unsigned int uPlanet)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const GalacticAbilities::Profile* const p = GalacticAbilities::ProfileOf(ActorType(kObject), GalacticAbilities::kSpy);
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
    if (pResult->bSuccess && p->bDespawn)
    {
        Consume(uObject, uPlanet);
    }
    GalacticSim::Emit("ability");
    return pResult->bSuccess;
}

bool Dispatch(int iSender, unsigned int uObject, unsigned int uPlanet, unsigned int uCode)
{
    switch (uCode)
    {
    case GalacticAbilities::kSpy:
        return ExecuteSpy(uObject, uPlanet);
    case GalacticAbilities::kSlice:
        return GalacticTech::Prepare(iSender, uObject, uPlanet);
    default:
        return Refused(uObject, uCode, uPlanet, "no execute path");
    }
}

bool HeroFlag(Object uType)
{
    return uType != kNone &&
           (FocDatabase::GetBool(uType, "Is_Named_Hero", false) || FocDatabase::GetBool(uType, "Is_Generic_Hero", false));
}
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
    else if (!ProfileOf(ActorType(GalacticSim::ObjectAt(uObject)), uCode))
    {
        pcWhy = "no enabled ground-activated ability of that kind";
    }
    else if (pKind->bLater)
    {
        pcWhy = "Phase 86.1";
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
    if (ppcReason)
    {
        *ppcReason = pcWhy ? pcWhy : "";
    }
    return !pcWhy;
}

unsigned int GalacticAbilities::SlotFor(unsigned int uObject, unsigned int uPlanet, bool* pbEnabled,
                                        const char** ppcReason)
{
    unsigned int uLocked = kNoCode;
    const char* pcLocked = "";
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
        if (kakKinds[k].bLater && uLocked == kNoCode && strcmp(pcWhy, "Phase 86.1") == 0)
        {
            uLocked = kakKinds[k].uCode;
            pcLocked = pcWhy;
        }
    }
    *pbEnabled = false;
    *ppcReason = pcLocked;
    return uLocked;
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
    const unsigned int uPlanet = (unsigned int)kCommand.aiArg[1];
    if (GalacticClock::Paused())
    {
        return Refused(uObject, kSlice, uPlanet, "paused");
    }
    if (!Live(uObject) || GalacticSim::ObjectAt(uObject).iOwner != iSender)
    {
        return Refused(uObject, kSlice, uPlanet, "the sender owns no such live actor");
    }
    const char* pcWhy = "";
    if (!Enabled(uObject, kSlice, uPlanet, &pcWhy))
    {
        return Refused(uObject, kSlice, uPlanet, pcWhy);
    }
    return GalacticTech::ExecuteSlice(iSender, uObject, uPlanet, (unsigned int)kCommand.aiArg[2]);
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
