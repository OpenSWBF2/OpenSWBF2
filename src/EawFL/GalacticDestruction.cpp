#include "EawFL/GalacticDestruction.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/GalacticVictory.h"

namespace
{
using FocDatabase::Object;
using GalacticSim::FactionOf;
using GalacticTypes::SameName;

const unsigned int kLeaderFrames = 30;

bool AlliedPlayers(int iA, int iB)
{
    return iA >= 0 && iB >= 0 && GalacticTypes::Allied(FactionOf(iA), FactionOf(iB));
}

bool Listed(const char* pcName)
{
    bool bFound = false;
    GalacticTypes::ForEachListItem(FocDatabase::TheConstants(), "Activated_Destroy_Planet_Ability_Names",
                                   [&](const char* pcItem) {
                                       bFound = SameName(pcItem, pcName);
                                       return !bFound;
                                   });
    return bFound;
}

bool InOrbit(const GalacticFleets::Fleet& kFleet)
{
    return !kFleet.bOnLeg && kFleet.uPlanet != GalacticFleets::kNoPlanet;
}

bool Permitted(int iActor, unsigned int uPlanet)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.bDestroyed || AlliedPlayers(iActor, kPlanet.iOwner))
    {
        return false;
    }
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kOther = GalacticFleets::At(i);
        if (kOther.bAlive && kOther.uMembers > 0 && InOrbit(kOther) && kOther.uPlanet == uPlanet &&
            !GalacticPaths::AllStealth(i) && !AlliedPlayers(iActor, kOther.iOwner))
        {
            return false;
        }
    }
    return true;
}

bool Contains(Object uType, Object uWanted)
{
    if (uType == uWanted)
    {
        return true;
    }
    bool bFound = false;
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcItem) {
        bFound = SameName(pcItem, FocDatabase::Name(uWanted));
        return !bFound;
    });
    return bFound;
}

bool Landed(const GalacticSim::SimObject& kObject, unsigned int uPlanet, unsigned int uKind)
{
    return kObject.bAlive && kObject.uKind == uKind && kObject.uPlanet == uPlanet &&
           kObject.uFleet == GalacticFleets::kNoFleet;
}

bool LeaderLanded(unsigned int uPlanet)
{
    const char* const pcLeader = FocDatabase::Get(FactionOf(GalacticSim::Planet(uPlanet).iOwner), "Faction_Leader");
    char acLeader[128];
    FocNumbers::Trim(pcLeader, acLeader, sizeof(acLeader));
    const Object uLeader = acLeader[0] ? FocDatabase::Find(FocDatabase::GameObjects, acLeader) : FocDatabase::kNone;
    for (unsigned int i = 0; uLeader != FocDatabase::kNone && i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (Landed(kObject, uPlanet, FocCampaign::kForceGarrison) && Contains(kObject.uType, uLeader))
        {
            return true;
        }
    }
    return false;
}

void Remove(unsigned int uObject, unsigned int uPlanet)
{
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uObject);
    GalacticSim::Retire(uObject);
    GalacticSim::DropLayout(uObject);
    if (kObject.uFleet != GalacticFleets::kNoFleet)
    {
        GalacticFleets::Remove(kObject.uFleet, uObject);
    }
    if (kObject.uKind == FocCampaign::kForceGroundStructure)
    {
        GalacticSim::RefreshGroundBase(kObject.uPlanet);
    }
    EawLog("galactic destroy remove %u %s owner %s planet %s", uObject, FocDatabase::Name(kObject.uType),
           GalacticSim::PlayerName(kObject.iOwner), GalacticSim::PlanetName(uPlanet));
}

void DestroyTransports(unsigned int uPlanet)
{
    for (unsigned int i = GalacticSim::Objects(); i-- > 0;)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!Landed(kObject, uPlanet, FocCampaign::kForceGarrison))
        {
            continue;
        }
        GalacticAbilities::Consume(i, uPlanet, 0.0f, -1, GalacticAutoResolve::NamedHero(kObject.uType));
    }
}

void ClearGround(unsigned int uPlanet)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (Landed(GalacticSim::ObjectAt(i), uPlanet, FocCampaign::kForceGroundStructure))
        {
            Remove(i, uPlanet);
        }
    }
}

bool Fire(int iActor, unsigned int uPlanet)
{
    if (!Permitted(iActor, uPlanet))
    {
        EawLog("galactic destroy refused %s by %s: not allowed", GalacticSim::PlanetName(uPlanet),
               GalacticSim::PlayerName(iActor));
        return false;
    }
    if (LeaderLanded(uPlanet))
    {
        GalacticVictory::Latch(GalacticVictory::kSuperweaponKillsLeader, iActor, kLeaderFrames);
    }
    GalacticDestruction::DestroyPlanet(uPlanet, iActor);
    return true;
}

bool Refused(unsigned int uFleet, const char* pcWhy)
{
    EawLog("galactic destroy refused fleet %u: %s", uFleet, pcWhy);
    return false;
}
}

bool GalacticDestruction::HasPlanetDestruction(Object uType)
{
    bool bFound = false;
    GalacticTypes::ForEachMemberAbility(uType, "Planet_Destruction_Ability", false, [&](FocDatabase::Node uAbility) {
        char acStyle[64];
        const char* const pcStyle = GalacticTypes::NodeValue(uAbility, "Activation_Style");
        FocNumbers::Trim(pcStyle ? pcStyle : "Ground_Activated", acStyle, sizeof(acStyle));
        bFound = bFound || ((!acStyle[0] || SameName(acStyle, "Ground_Activated")) && Listed(FocDatabase::NodeName(uAbility)));
    });
    return bFound;
}

bool GalacticDestruction::Destroyer(unsigned int uFleet)
{
    if (uFleet >= GalacticFleets::Count())
    {
        return false;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (!kFleet.bAlive || kFleet.uMembers != 1)
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(GalacticFleets::First(uFleet));
    return kObject.bAlive &&
           HasPlanetDestruction(kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType);
}

bool GalacticDestruction::Allowed(unsigned int uFleet, unsigned int uPlanet)
{
    return Destroyer(uFleet) && Permitted(GalacticFleets::At(uFleet).iOwner, uPlanet);
}

bool GalacticDestruction::Activate(int iSender, unsigned int uFleet, unsigned int uPlanet)
{
    if (GalacticClock::Paused())
    {
        return Refused(uFleet, "paused");
    }
    if (uFleet >= GalacticFleets::Count() || !GalacticFleets::At(uFleet).bAlive || uPlanet >= GalacticSim::Planets())
    {
        return Refused(uFleet, "no such live fleet or planet");
    }
    if (GalacticFleets::At(uFleet).iOwner != iSender)
    {
        return Refused(uFleet, "the sender does not own the fleet");
    }
    if (!Allowed(uFleet, uPlanet))
    {
        return Refused(uFleet, "the destroy-planet slot is not allowed there");
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (InOrbit(kFleet) && kFleet.uPlanet == uPlanet)
    {
        EawLog("galactic destroy order fleet %u %s here", uFleet, GalacticSim::PlanetName(uPlanet));
        return Fire(iSender, uPlanet);
    }
    if (!GalacticFleets::Move(iSender, uFleet, uPlanet, -1))
    {
        return Refused(uFleet, "the move was refused");
    }
    GalacticFleets::Edit(uFleet).iPendingAbility = (int)uPlanet;
    EawLog("galactic destroy order fleet %u %s pending", uFleet, GalacticSim::PlanetName(uPlanet));
    return true;
}

bool GalacticDestruction::Deploy(unsigned int uObject, unsigned int uPlanet)
{
    if (!GalacticSim::Live(uObject) || !HasPlanetDestruction(GalacticSim::HeldType(GalacticSim::ObjectAt(uObject))))
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const int iFleet = GalacticFleets::FleetOf(uObject);
    if (iFleet < 0 || !InOrbit(GalacticFleets::At((unsigned int)iFleet)) || kObject.uPlanet != uPlanet ||
        !GalacticSim::ValidPlayer(kObject.iOwner))
    {
        EawLog("galactic destroy refused object %u fleet %d: the destroyer is not in that orbit", uObject, iFleet);
        return false;
    }
    EawLog("galactic destroy deploy %u %s fleet %d %s", uObject, FocDatabase::Name(kObject.uType), iFleet,
           GalacticSim::PlanetName(uPlanet));
    return Fire(kObject.iOwner, uPlanet);
}

void GalacticDestruction::Arrived(unsigned int uFleet, unsigned int uPlanet, int iPending)
{
    if (iPending != (int)uPlanet || uFleet >= GalacticFleets::Count() || !GalacticFleets::At(uFleet).bAlive)
    {
        return;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    const char* pcWhy = 0;
    if (GalacticClock::Paused())
    {
        pcWhy = "paused";
    }
    if (pcWhy)
    {
        EawLog("galactic destroy pending dropped fleet %u %s: %s", uFleet, GalacticSim::PlanetName(uPlanet), pcWhy);
        return;
    }
    EawLog("galactic destroy arrive fleet %u %s", uFleet, GalacticSim::PlanetName(uPlanet));
    Fire(kFleet.iOwner, uPlanet);
}

void GalacticDestruction::DestroyPlanet(unsigned int uPlanet, int iActor)
{
    if (uPlanet >= GalacticSim::Planets() || GalacticSim::Planet(uPlanet).bDestroyed)
    {
        return;
    }
    EawLog("galactic event story_planet_destroyed %s", GalacticSim::PlanetName(uPlanet));
    if (GalacticCorruption::SiphonTo(uPlanet) >= 0)
    {
        EawLog("galactic siphon ended %s by ruins", GalacticSim::PlanetName(uPlanet));
        GalacticCorruption::ClearSiphon(uPlanet);
    }
    DestroyTransports(uPlanet);
    ClearGround(uPlanet);
    GalacticCorruption::Ruin(uPlanet);
    GalacticFog::RemoveSourcesOf(GalacticFog::kPlanetSource | uPlanet);
    GalacticSim::EditPlanet(uPlanet).bDestroyed = true;
    GalacticProduction::RefreshTechPrice(uPlanet, false, true);
    EawLog("galactic destroy planet abilities %s: spy sources detached, income and gambling ended, technology price "
           "removed",
           GalacticSim::PlanetName(uPlanet));
    EawLog("galactic destroy planet %s by %s frame %u", GalacticSim::PlanetName(uPlanet), GalacticSim::PlayerName(iActor),
           GalacticClock::ModeFrame());
    GalacticSim::OwnerChanged();
    GalacticAi::TargetChanged(uPlanet, GalacticAiBuild::kTargetDestroyed, -1, -1);
    GalacticSim::Emit("destroy");
}
