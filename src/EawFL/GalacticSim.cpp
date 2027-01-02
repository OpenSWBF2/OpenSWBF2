#include "EawFL/GalacticSim.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAi.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticHistory.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticVictory.h"

namespace
{
using GalacticSim::PlayerName;

const unsigned int kMaxServices = FocCampaign::kMaxPlanets * 2;

enum ServiceKind
{
    kServicePlanet,
    kServiceProduction
};

const char* const kapcCommandNames[GalacticSim::kCmdKinds] = {"user_pause", "fast_forward", "buy", "cancel",
                                                                   "move", "merge",
                                                                   "transfer", "zoommerge", "land", "embark", "sell",
                                                                   "summary_closed", "raid", "destroy_planet",
                                                                   "land_unit", "launch", "launch_here", "ground_layout",
                                                                   "ability_prepare", "ability_execute",
                                                                   "ability_cancel", "story_offer", "story_open",
                                                                   "story_read", "story_closed",
                                                                   "story_no_dialogs"};
const char* const kapcServiceNames[] = {"planet", "production"};

struct Service
{
    unsigned int uKind;
    unsigned int uPlanet;
    unsigned int uInterval;
    unsigned int uDeadline;
};

struct Layout
{
    unsigned int uEntries;
    GalacticSim::LayoutEntry akEntries[GalacticSim::kMaxLayout];
};

struct State
{
    const FocCampaign::Start* pStart;
    unsigned int uSeed;
    unsigned int uCommands;
    unsigned int uSerial;
    unsigned int uServices;
    unsigned int uPlayers;
    unsigned int uPlanets;
    unsigned int uObjects;
    unsigned int uObjectsRefused;
    unsigned int uObjectSerials;
    unsigned int uOwnerSerial;
    unsigned int uLandings;
    unsigned int uNotices;
    GalacticSim::Notice akNotices[GalacticSim::kMaxNotices];
    GalacticSim::Constants kConstants;
    GalacticSim::Command akCommands[GalacticSim::kMaxCommands];
    Service akServices[kMaxServices];
    GalacticSim::SimPlayer akPlayers[FocCampaign::kMaxPlayers];
    GalacticSim::SimPlanet akPlanets[FocCampaign::kMaxPlanets];
    GalacticSim::SimObject akObjects[GalacticSim::kMaxObjects];
    unsigned int uPoolUsed;
    GalacticSim::LayoutEntry akPool[GalacticSim::kLayoutPool];
    Layout akLayouts[FocCampaign::kMaxPlanets];
};

State* spState;
bool sbVerbose;
GalacticSim::Observer spfnObserver;
GalacticSim::LayoutObserver spfnLayoutObserver;
GalacticSim::StepObserver spfnStepObserver;

void Record(const char* pcWhy)
{
    if (spfnObserver)
    {
        spfnObserver(pcWhy);
        return;
    }
    if (sbVerbose)
    {
        EawLog("galactic record %u %u %s", GalacticClock::SyncFrame(), GalacticClock::ModeFrame(), pcWhy);
    }
}

bool Register(unsigned int uKind, unsigned int uPlanet, unsigned int uInterval)
{
    if (spState->uServices >= kMaxServices)
    {
        EawLog("galactic sim: the service table is full (%u), %s at planet %u refused", kMaxServices,
               kapcServiceNames[uKind], uPlanet);
        return false;
    }
    Service& kService = spState->akServices[spState->uServices++];
    kService.uKind = uKind;
    kService.uPlanet = uPlanet;
    kService.uInterval = uInterval;
    kService.uDeadline =
        uInterval < 2 ? 0 : GalacticClock::ModeFrame() + (unsigned int)GalacticRandom::Integer(0, uInterval - 1);
    return true;
}

bool LayoutRefused(unsigned int uPlanet, const char* pcWhy)
{
    EawLog("galactic ground layout %s refused %s frame %u", GalacticSim::PlanetName(uPlanet), pcWhy,
           GalacticClock::SyncFrame());
    return false;
}

bool LayoutHolder(unsigned int uObject, unsigned int uPlanet, int iOwner)
{
    if (uObject >= spState->uObjects)
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = spState->akObjects[uObject];
    return kObject.bAlive && kObject.uPlanet == uPlanet && kObject.iOwner == iOwner &&
           (kObject.uKind == FocCampaign::kForceGarrison || kObject.uKind == FocCampaign::kForceGroundStructure);
}

bool ExecuteLayout(const GalacticSim::Command& kCommand)
{
    const int iSender = kCommand.aiArg[3];
    const unsigned int uPlanet = (unsigned int)kCommand.aiArg[0];
    const unsigned int uFirst = (unsigned int)kCommand.aiArg[1];
    const unsigned int uCount = (unsigned int)kCommand.aiArg[2];
    if (iSender < 0 || (unsigned int)iSender >= spState->uPlayers)
    {
        return LayoutRefused(uPlanet, "inactive seat");
    }
    if (GalacticClock::Paused())
    {
        return LayoutRefused(uPlanet, "paused");
    }
    if (uPlanet >= spState->uPlanets)
    {
        return LayoutRefused(uPlanet, "unknown planet");
    }
    const int iOwner = spState->akPlanets[uPlanet].iOwner;
    if (iOwner != iSender)
    {
        return LayoutRefused(uPlanet, "not the owner");
    }
    if (uCount == 0 || uCount > GalacticSim::kMaxLayout || uFirst > GalacticSim::kLayoutPool ||
        uCount > GalacticSim::kLayoutPool - uFirst)
    {
        return LayoutRefused(uPlanet, "empty or oversized list");
    }
    const GalacticSim::LayoutEntry* const pEntries = spState->akPool + uFirst;
    const Layout& kOld = spState->akLayouts[uPlanet];
    Layout kNew = kOld;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        for (unsigned int j = 0; j < i; ++j)
        {
            if (pEntries[j].uObject == pEntries[i].uObject)
            {
                return LayoutRefused(uPlanet, "duplicate object");
            }
        }
        if (!LayoutHolder(pEntries[i].uObject, uPlanet, iOwner))
        {
            return LayoutRefused(uPlanet, "not a landed company or ground structure of the owner");
        }
        unsigned int uKept = 0;
        for (unsigned int j = 0; j < kNew.uEntries; ++j)
        {
            if (kNew.akEntries[j].uObject != pEntries[i].uObject)
            {
                kNew.akEntries[uKept++] = kNew.akEntries[j];
            }
        }
        kNew.uEntries = uKept;
    }
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (pEntries[i].uMarker == GalacticSim::kNoMarker)
        {
            continue;
        }
        if (kNew.uEntries >= GalacticSim::kMaxLayout)
        {
            return LayoutRefused(uPlanet, "empty or oversized list");
        }
        kNew.akEntries[kNew.uEntries++] = pEntries[i];
    }
    for (unsigned int i = 0; i < kNew.uEntries; ++i)
    {
        for (unsigned int j = 0; j < i; ++j)
        {
            if (kNew.akEntries[j].uMarker == kNew.akEntries[i].uMarker)
            {
                return LayoutRefused(uPlanet, "duplicate marker");
            }
        }
    }
    std::sort(kNew.akEntries, kNew.akEntries + kNew.uEntries,
              [](const GalacticSim::LayoutEntry& kA, const GalacticSim::LayoutEntry& kB) {
                  return kA.uObject < kB.uObject;
              });
    const bool bChanged = kOld.uEntries != kNew.uEntries ||
                          memcmp(kOld.akEntries, kNew.akEntries, sizeof(GalacticSim::LayoutEntry) * kNew.uEntries) != 0;
    spState->akLayouts[uPlanet] = kNew;
    EawLog("galactic ground layout %s accepted %u frame %u", GalacticSim::PlanetName(uPlanet), uCount,
           GalacticClock::SyncFrame());
    if (bChanged && spfnLayoutObserver)
    {
        spfnLayoutObserver(uPlanet);
    }
    return true;
}

bool HumanOrder(const GalacticSim::Command& kCommand)
{
    const int iSender = kCommand.aiArg[3];
    if (!GalacticSim::ValidPlayer(iSender) || !GalacticSim::Player((unsigned int)iSender).bHuman)
    {
        EawLog("galactic refuse %s: player %d is no human, its orders do not come as commands",
               kapcCommandNames[kCommand.uKind], iSender);
        return false;
    }
    return true;
}

void Execute(const GalacticSim::Command& kCommand)
{
    if (!HumanOrder(kCommand))
    {
        return;
    }
    switch (kCommand.uKind)
    {
    case GalacticSim::kCmdUserPause:
        GalacticClock::SetUserPause(kCommand.aiArg[0] != 0);
        break;
    case GalacticSim::kCmdFastForward:
        GalacticClock::SetFastForward(kCommand.aiArg[0] != 0);
        break;
    case GalacticSim::kCmdBuy:
        GalacticProduction::Buy(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0],
                                (GalacticProduction::Domain)kCommand.aiArg[1],
                                FocDatabase::Find(FocDatabase::GameObjects, kCommand.acName));
        break;
    case GalacticSim::kCmdCancel:
        GalacticProduction::Cancel(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0],
                                   (GalacticProduction::Domain)kCommand.aiArg[1], (unsigned int)kCommand.aiArg[2],
                                   FocDatabase::Find(FocDatabase::GameObjects, kCommand.acName));
        break;
    case GalacticSim::kCmdMove:
        GalacticFleets::Move(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1],
                             kCommand.aiArg[2]);
        break;
    case GalacticSim::kCmdMerge:
        GalacticFleets::MergeCmd(kCommand.aiArg[3], kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1],
                                 (unsigned int)kCommand.aiArg[2]);
        break;
    case GalacticSim::kCmdTransfer:
        GalacticFleets::Transfer(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], kCommand.aiArg[1],
                                 (unsigned int)kCommand.aiArg[2]);
        break;
    case GalacticSim::kCmdZoomMerge:
        GalacticFleets::ZoomMerge(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0]);
        break;
    case GalacticSim::kCmdLand:
        GalacticFleets::Land(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1]);
        break;
    case GalacticSim::kCmdEmbark:
        GalacticFleets::Embark(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], kCommand.aiArg[1],
                               (unsigned int)kCommand.aiArg[2]);
        break;
    case GalacticSim::kCmdSell:
        GalacticFleets::Sell(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0]);
        break;
    case GalacticSim::kCmdSummaryClosed:
        GalacticConflicts::SummaryClosed((unsigned int)kCommand.aiArg[0]);
        break;
    case GalacticSim::kCmdRaid:
        GalacticFleets::Raid(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1]);
        break;
    case GalacticSim::kCmdDestroyPlanet:
        GalacticDestruction::Activate(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1]);
        break;
    case GalacticSim::kCmdAbilityPrepare:
        GalacticAbilities::Prepare(kCommand);
        break;
    case GalacticSim::kCmdAbilityExecute:
        GalacticAbilities::Execute(kCommand);
        break;
    case GalacticSim::kCmdAbilityCancel:
        GalacticAbilities::Cancel(kCommand);
        break;
    case GalacticSim::kCmdStoryOffer:
        GalacticStory::AnswerOffer(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], kCommand.aiArg[1] != 0);
        break;
    case GalacticSim::kCmdStoryOpen:
        GalacticStory::OpenWindow(kCommand.aiArg[3]);
        break;
    case GalacticSim::kCmdStoryRead:
        GalacticStory::ReadGoal(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0]);
        break;
    case GalacticSim::kCmdStoryClosed:
        GalacticStory::CloseWindow(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0]);
        break;
    case GalacticSim::kCmdStoryNoDialogs:
        GalacticStory::StopDialogs(kCommand.aiArg[3]);
        break;
    case GalacticSim::kCmdLandUnit:
        GalacticFleets::LandUnit(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1],
                                 kCommand.aiArg[2]);
        break;
    case GalacticSim::kCmdLaunch:
        GalacticFleets::Launch(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1],
                               kCommand.aiArg[2]);
        break;
    case GalacticSim::kCmdLaunchHere:
        GalacticFleets::LaunchHere(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], kCommand.aiArg[1],
                                   (unsigned int)kCommand.aiArg[2]);
        break;
    case GalacticSim::kCmdGroundLayout:
        ExecuteLayout(kCommand);
        break;
    default:
        break;
    }
}

void RunCommands()
{
    const unsigned int uFrame = GalacticClock::SyncFrame();
    unsigned int uKept = 0;
    bool bPoolHeld = false;
    for (unsigned int i = 0; i < spState->uCommands; ++i)
    {
        const GalacticSim::Command& kCommand = spState->akCommands[i];
        if (kCommand.uFrame > uFrame)
        {
            bPoolHeld = bPoolHeld || kCommand.uKind == GalacticSim::kCmdGroundLayout;
            spState->akCommands[uKept++] = kCommand;
            continue;
        }
        Execute(kCommand);
        Record("command");
    }
    spState->uCommands = uKept;
    if (!bPoolHeld)
    {
        spState->uPoolUsed = 0;
    }
}

void ServiceScoring()
{
    GalacticScoring::Service();
}

void ServiceDiscovery()
{
    GalacticFog::ServiceDiscovery();
}

void ServicePlanet(unsigned int uPlanet)
{
    GalacticSim::EnterStep("politics");
    GalacticPolitics::Service(uPlanet);
}

void ServiceProduction(unsigned int uPlanet)
{
    GalacticSim::EnterStep("ai queues");
    GalacticAi::ServicePlanet(uPlanet);
    GalacticSim::EnterStep("production");
    GalacticProduction::Service(uPlanet);
}

void ServiceCinematic()
{
}

void ServiceFiscal()
{
    float afPaid[FocCampaign::kMaxPlayers] = {};
    if (!GalacticEconomy::Fiscal(afPaid))
    {
        return;
    }
    const float fSeconds = (float)GalacticEconomy::CycleFrames() / (float)GalacticClock::kLogicFps;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (afPaid[i] != 0.0f)
        {
            GalacticAi::Fiscal((int)i, afPaid[i], fSeconds);
        }
    }
}

void ServiceLeader(unsigned int uMode)
{
    if (uMode % 30 == 0)
    {
        GalacticVictory::Leader();
    }
}

void ServicePlayers()
{
    GalacticAi::Service();
}

void ServiceStory()
{
    GalacticStory::Service();
}

void ServiceVictory()
{
    GalacticVictory::Service();
}

void ServiceObjects(unsigned int uMode)
{
    GalacticSim::EnterStep("fog expiry");
    GalacticFog::ServiceExpiry();
    GalacticSim::EnterStep("fleets");
    GalacticFleets::Service();
    GalacticSim::EnterStep("corruption");
    GalacticCorruption::Service();
    GalacticEconomy::ServiceGambling();
    for (unsigned int i = 0; i < spState->uServices; ++i)
    {
        Service& kService = spState->akServices[i];
        if (kService.uDeadline > uMode)
        {
            continue;
        }
        if (kService.uKind == kServicePlanet)
        {
            ServicePlanet(kService.uPlanet);
        }
        else
        {
            ServiceProduction(kService.uPlanet);
        }
        kService.uDeadline = uMode + kService.uInterval;
    }
}

void ServiceMode()
{
    GalacticSim::EnterStep("discovery");
    ServiceDiscovery();
    if (GalacticClock::Paused())
    {
        return;
    }
    const unsigned int uMode = GalacticClock::ModeFrame();
    ServiceObjects(uMode);
    GalacticSim::EnterStep("heroes");
    GalacticHeroes::Service();
    GalacticSim::EnterStep("conflicts");
    GalacticConflicts::Service();
    ServiceCinematic();
    GalacticSim::EnterStep("fiscal");
    ServiceFiscal();
    GalacticSim::EnterStep("leader");
    ServiceLeader(uMode);
    GalacticSim::EnterStep("orbits");
    GalacticFleets::NoteOrbits();
    GalacticSim::EnterStep("spies");
    GalacticFog::ServiceSpies();
}

struct CurvePoint
{
    float fX;
    float fY;
};

void ReadCurve(FocDatabase::Object uConstants, GalacticSim::Constants& kConstants)
{
    const unsigned int kMaxValues = GalacticSim::kMaxCurvePoints * 2;
    float afValues[kMaxValues + 1];
    const unsigned int uValues =
        FocDatabase::GetFloatList(uConstants, "Political_Income_Curve", afValues, kMaxValues + 1);
    kConstants.uCurve = 0;
    bool bBad = (uValues & 1) != 0 || uValues > kMaxValues;
    for (unsigned int i = 0; i < uValues && !bBad; ++i)
    {
        bBad = afValues[i] != afValues[i];
    }
    if (bBad)
    {
        EawLog("galactic constants: Political_Income_Curve has %u values (pairs of numbers, at most %u), the curve "
               "is treated as absent",
               uValues, kMaxValues);
        return;
    }
    CurvePoint akPoints[GalacticSim::kMaxCurvePoints];
    const unsigned int uPoints = uValues / 2;
    for (unsigned int i = 0; i < uPoints; ++i)
    {
        akPoints[i].fX = afValues[i * 2];
        akPoints[i].fY = afValues[i * 2 + 1];
    }
    std::stable_sort(akPoints, akPoints + uPoints,
                     [](const CurvePoint& kA, const CurvePoint& kB) { return kA.fX < kB.fX; });
    for (unsigned int i = 0; i < uPoints; ++i)
    {
        kConstants.afCurveX[i] = akPoints[i].fX;
        kConstants.afCurveY[i] = akPoints[i].fY;
    }
    kConstants.uCurve = uPoints;
}

void ReadConstants(GalacticSim::Constants& kConstants)
{
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    kConstants.fFiscalSeconds = FocDatabase::GetFloat(uConstants, "Fiscal_Cycle_Time_In_Secs", 60.0f);
    kConstants.fCapPerPlanet = FocDatabase::GetFloat(uConstants, "Credit_Cap_Per_Planet", 5000.0f);
    kConstants.fAlignmentBonus = FocDatabase::GetFloat(uConstants, "MaxCreditIncomeAlignmentBonus", 0.0f);
    kConstants.fAlignmentPenalty = FocDatabase::GetFloat(uConstants, "MaxCreditIncomeAlignmentPenalty", 0.0f);
    kConstants.fMarketMin = FocDatabase::GetFloat(uConstants, "Black_Market_Income_Mult_Min", 1.0f);
    kConstants.fMarketMax = FocDatabase::GetFloat(uConstants, "Black_Market_Income_Mult_Max", 1.0f);
    kConstants.fMaxControl = FocDatabase::GetFloat(uConstants, "MaximumPoliticalControl", 5.0f);
    kConstants.fChangeSeconds = FocDatabase::GetFloat(uConstants, "Political_Control_Change_Time_Seconds", 7.0f);
    kConstants.fTransitionBonus = FocDatabase::GetFloat(uConstants, "MaxInfluenceTransitionAlignmentBonus", 0.0f);
    kConstants.fTransitionPenalty = FocDatabase::GetFloat(uConstants, "MaxInfluenceTransitionAlignmentPenalty", 0.0f);
    ReadCurve(uConstants, kConstants);
    char acCurve[512];
    size_t uUsed = 0;
    acCurve[0] = 0;
    for (unsigned int i = 0; i < kConstants.uCurve && uUsed < sizeof(acCurve); ++i)
    {
        const int iWritten = snprintf(acCurve + uUsed, sizeof(acCurve) - uUsed, "%s%.9g,%.9g", i ? ", " : "",
                                      kConstants.afCurveX[i], kConstants.afCurveY[i]);
        uUsed += iWritten > 0 ? (size_t)iWritten : 0;
    }
    EawLog("galactic constants: Fiscal_Cycle_Time_In_Secs %.9g Credit_Cap_Per_Planet %.9g Political_Income_Curve %s "
           "(%u points) MaxCreditIncomeAlignmentBonus %.9g MaxCreditIncomeAlignmentPenalty %.9g "
           "Black_Market_Income_Mult_Min %.9g Black_Market_Income_Mult_Max %.9g MaximumPoliticalControl %.9g "
           "Political_Control_Change_Time_Seconds %.9g MaxInfluenceTransitionAlignmentBonus %.9g "
           "MaxInfluenceTransitionAlignmentPenalty %.9g",
           kConstants.fFiscalSeconds, kConstants.fCapPerPlanet, kConstants.uCurve ? acCurve : "-", kConstants.uCurve,
           kConstants.fAlignmentBonus, kConstants.fAlignmentPenalty, kConstants.fMarketMin, kConstants.fMarketMax,
           kConstants.fMaxControl, kConstants.fChangeSeconds, kConstants.fTransitionBonus,
           kConstants.fTransitionPenalty);
}

int FindPlayer(FocDatabase::Object uFaction)
{
    for (unsigned int i = 0; uFaction != FocDatabase::kNone && i < spState->uPlayers; ++i)
    {
        if (spState->akPlayers[i].uFaction == uFaction)
        {
            return (int)i;
        }
    }
    return -1;
}

void BuildTables(const FocCampaign::Start& kStart)
{
    spState->uPlayers = kStart.uPlayers < FocCampaign::kMaxPlayers ? kStart.uPlayers : FocCampaign::kMaxPlayers;
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        const FocCampaign::Player& kFrom = kStart.akPlayers[i];
        GalacticSim::SimPlayer& kPlayer = spState->akPlayers[i];
        kPlayer.uFaction = kFrom.uFaction;
        kPlayer.fCredits = kFrom.fCredits;
        kPlayer.bHuman = kFrom.bHuman;
    }
    spState->uPlanets = kStart.uPlanets < FocCampaign::kMaxPlanets ? kStart.uPlanets : FocCampaign::kMaxPlanets;
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        const FocCampaign::Planet& kFrom = kStart.akPlanets[i];
        GalacticSim::SimPlanet& kPlanet = spState->akPlanets[i];
        kPlanet.uType = kFrom.uType;
        kPlanet.iOwner = FindPlayer(kFrom.pcOwner ? FocDatabase::Find(FocDatabase::Factions, kFrom.pcOwner)
                                                  : FocDatabase::kNone);
        kPlanet.iControlPlayer = kPlanet.iOwner;
        kPlanet.fControl = 0.0f;
        kPlanet.bBackground = kFrom.bBackground;
        kPlanet.bDestroyed = kFrom.bDestroyed;
        kPlanet.fBlackMarket = 1.0f;
        kPlanet.uStation = kFrom.uStation;
        kPlanet.iStationOwner = FindPlayer(kFrom.uStationOwner);
        kPlanet.iStationLevel = kFrom.uStation != FocDatabase::kNone ? kFrom.iStationLevel : 0;
        kPlanet.iBaseOwner = -1;
    }
    for (unsigned int i = 0; i < kStart.uForces; ++i)
    {
        if (spState->uObjects >= GalacticSim::kMaxObjects)
        {
            ++spState->uObjectsRefused;
            continue;
        }
        const FocCampaign::Force& kFrom = kStart.akForces[i];
        GalacticSim::SimObject& kObject = spState->akObjects[spState->uObjects++];
        kObject.uSerial = spState->uObjectSerials++;
        kObject.uLanding = spState->uLandings++;
        kObject.uType = kFrom.uType;
        kObject.uCarries = kFrom.uCarries;
        kObject.iOwner = FindPlayer(kFrom.uOwner);
        kObject.uPlanet = kFrom.uPlanet;
        kObject.uKind = kFrom.uKind;
        kObject.bAlive = true;
        kObject.uFleet = GalacticFleets::kNoFleet;
        kObject.uPrevMember = GalacticFleets::kNoFleet;
        kObject.uNextMember = GalacticFleets::kNoFleet;
        kObject.uHold = GalacticFleets::kNoFleet;
        kObject.fPaid = 0.0f;
        kObject.bWithdrawn = false;
        if (kObject.uKind == FocCampaign::kForceGroundStructure && kObject.uPlanet < spState->uPlanets)
        {
            spState->akPlanets[kObject.uPlanet].iBaseOwner = kObject.iOwner;
        }
    }
    if (spState->uObjectsRefused)
    {
        EawLog("galactic sim: the object table is full (%u), %u starting objects refused", GalacticSim::kMaxObjects,
               spState->uObjectsRefused);
    }
}

void StartControl(const FocCampaign::Start& kStart)
{
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        GalacticSim::SimPlanet& kPlanet = spState->akPlanets[i];
        kPlanet.iControlPlayer = kPlanet.iOwner;
        kPlanet.fRate = 1.0f;
        if (!kPlanet.bBackground)
        {
            kPlanet.fControl = GalacticPolitics::Goal(i, kPlanet.iOwner, kStart.akPlanets[i].uControlBy, false);
            bool bProtected = false;
            kPlanet.fRate = GalacticPolitics::Rate(i, &bProtected);
        }
        kPlanet.fGoal = kPlanet.fControl;
    }
}

void LogTables(const FocCampaign::Start& kStart)
{
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        const GalacticSim::SimPlayer& kPlayer = spState->akPlayers[i];
        EawLog("galactic player %u %s %s credits %.9g tech %d max %d", i, FocDatabase::Name(kPlayer.uFaction),
               kPlayer.bHuman ? "human" : "AI", kPlayer.fCredits, kPlayer.iTech, kPlayer.iMaxTech);
    }
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = spState->akPlanets[i];
        const unsigned int uBy = kStart.akPlanets[i].uControlBy;
        EawLog("galactic planet %u %s owner %s control %s %.9g by %s station %s owner %s level %d%s", i,
               FocDatabase::Name(kPlanet.uType), PlayerName(kPlanet.iOwner), PlayerName(kPlanet.iControlPlayer),
               kPlanet.fControl, GalacticPolitics::ByName(uBy),
               kPlanet.uStation != FocDatabase::kNone ? FocDatabase::Name(kPlanet.uStation) : "-",
               PlayerName(kPlanet.iStationOwner), kPlanet.iStationLevel, kPlanet.bBackground ? " background" : "");
    }
    EawLog("galactic tables: players %u/%u planets %u/%u objects %u/%u refused %u, sim state %u bytes",
           spState->uPlayers, FocCampaign::kMaxPlayers, spState->uPlanets, FocCampaign::kMaxPlanets,
           spState->uObjects, GalacticSim::kMaxObjects, spState->uObjectsRefused, (unsigned int)sizeof(State));
}
}

bool GalacticSim::Begin(const FocCampaign::Start* pStart, unsigned int uSeed, unsigned int uSpeed, bool bVerbose)
{
    End();
    if (!pStart)
    {
        return false;
    }
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic sim: out of memory for the sim state (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->pStart = pStart;
    spState->uSeed = uSeed;
    sbVerbose = bVerbose;
    ReadConstants(spState->kConstants);
    BuildTables(*pStart);
    if (!GalacticPaths::Build() || !GalacticFleets::Begin() || !GalacticConflicts::Begin())
    {
        End();
        return false;
    }
    for (unsigned int i = 0; i < spState->uObjects; ++i)
    {
        if (spState->akObjects[i].uKind == FocCampaign::kForceFleet)
        {
            GalacticFleets::Created(i, i < pStart->uForces && pStart->akForces[i].bGuard);
        }
    }
    GalacticFleets::LogPeak();
    GalacticFleets::LogSpeeds();
    StartControl(*pStart);
    GalacticRandom::Seed(uSeed);
    GalacticClock::Reset(uSpeed);
    if (!GalacticEconomy::Begin() || !GalacticCorruption::Begin())
    {
        End();
        return false;
    }
    GalacticProduction::Begin();
    GalacticTech::Begin();
    if (!GalacticHistory::Reset() || !GalacticVictory::Begin() || !GalacticFog::Begin() ||
        !GalacticHeroes::Begin() || !GalacticAbilities::Begin() || !GalacticCovert::Begin() ||
        !GalacticMarket::Begin() || !GalacticStory::Begin(*pStart))
    {
        End();
        return false;
    }
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        if (spState->akPlanets[i].bBackground)
        {
            continue;
        }
        Register(kServicePlanet, i, 1);
        Register(kServiceProduction, i, 1);
    }
    EawLog("galactic sim begin: seed %u speed %u services %u scheduler draws %u", uSeed, GalacticClock::Speed(),
           spState->uServices, GalacticRandom::Draws());
    LogTables(*pStart);
    if (sbVerbose)
    {
        GalacticProduction::LogOffers();
        GalacticTech::LogSlices();
        GalacticAutoResolve::LogHeroBonuses();
    }
    Record("start");
    return true;
}

bool GalacticSim::Verbose()
{
    return sbVerbose;
}

unsigned int GalacticSim::Seed()
{
    return spState ? spState->uSeed : 0;
}

void GalacticSim::End()
{
    if (!spState)
    {
        return;
    }
    EawLog("galactic sim end: sync %u mode %u draws %u fed %llu us", GalacticClock::SyncFrame(),
           GalacticClock::ModeFrame(), GalacticRandom::Draws(), GalacticClock::FedMicroseconds());
    GalacticAi::End();
    GalacticStory::End();
    GalacticMarket::End();
    GalacticCovert::End();
    GalacticAbilities::End();
    GalacticHeroes::End();
    GalacticFog::End();
    GalacticVictory::End();
    GalacticHistory::End();
    GalacticTech::End();
    GalacticProduction::End();
    GalacticCorruption::End();
    GalacticEconomy::End();
    GalacticConflicts::End();
    GalacticFleets::End();
    GalacticPaths::End();
    EawFree(spState);
    spState = 0;
    spfnObserver = 0;
    spfnLayoutObserver = 0;
    spfnStepObserver = 0;
    sbVerbose = false;
}

bool GalacticSim::Push(const Command& kCommand)
{
    if (!spState || kCommand.uKind >= kCmdKinds)
    {
        return false;
    }
    if (spState->uCommands >= kMaxCommands)
    {
        EawLog("galactic command refused: the queue is full (%u) at sync %u", kMaxCommands,
               GalacticClock::SyncFrame());
        return false;
    }
    Command& kQueued = spState->akCommands[spState->uCommands++];
    kQueued = kCommand;
    kQueued.acName[sizeof(kQueued.acName) - 1] = 0;
    kQueued.uSerial = ++spState->uSerial;
    kQueued.uFrame = GalacticClock::SyncFrame() + 1;
    EawLog("galactic command %u %s %d %d %d %d %s", kQueued.uFrame, kapcCommandNames[kQueued.uKind],
           kQueued.aiArg[0], kQueued.aiArg[1], kQueued.aiArg[2], kQueued.aiArg[3], kQueued.acName);
    return true;
}

unsigned int GalacticSim::CommandRoom()
{
    return spState && spState->uCommands < kMaxCommands ? kMaxCommands - spState->uCommands : 0;
}

bool GalacticSim::Update(long long iMicroseconds)
{
    if (!spState || !GalacticClock::Admit(iMicroseconds))
    {
        return false;
    }
    EnterStep("commands");
    RunCommands();
    EnterStep("scoring");
    ServiceScoring();
    ServiceMode();
    EnterStep("players");
    ServicePlayers();
    EnterStep("story");
    ServiceStory();
    EnterStep("victory");
    ServiceVictory();
    EnterStep("frame end");
    const unsigned int uMode = GalacticClock::ModeFrame();
    GalacticClock::EndFrame();
    if (GalacticClock::ModeFrame() != uMode)
    {
        GalacticHistory::Service(uMode);
    }
    if (GalacticClock::SyncFrame() % kRecordFrames == 0)
    {
        Record("frame");
    }
    return true;
}

void GalacticSim::SetObserver(Observer pfnObserver)
{
    spfnObserver = pfnObserver;
}

void GalacticSim::SetLayoutObserver(LayoutObserver pfnObserver)
{
    spfnLayoutObserver = pfnObserver;
}

void GalacticSim::SetStepObserver(StepObserver pfnObserver)
{
    spfnStepObserver = pfnObserver;
}

void GalacticSim::EnterStep(const char* pcStep)
{
    if (spfnStepObserver)
    {
        spfnStepObserver(pcStep);
    }
}

bool GalacticSim::PushLayout(int iPlayer, unsigned int uPlanet, const LayoutEntry* pEntries, unsigned int uEntries)
{
    if (!spState)
    {
        return false;
    }
    if (uEntries > kLayoutPool - spState->uPoolUsed)
    {
        EawLog("galactic command refused: the layout payload pool is full (%u of %u used, %u more) at sync %u",
               spState->uPoolUsed, kLayoutPool, uEntries, GalacticClock::SyncFrame());
        return false;
    }
    Command kCommand = {};
    kCommand.uKind = kCmdGroundLayout;
    kCommand.aiArg[0] = (int)uPlanet;
    kCommand.aiArg[1] = (int)spState->uPoolUsed;
    kCommand.aiArg[2] = (int)uEntries;
    kCommand.aiArg[3] = iPlayer;
    if (uEntries)
    {
        memcpy(spState->akPool + spState->uPoolUsed, pEntries, sizeof(LayoutEntry) * uEntries);
    }
    if (!Push(kCommand))
    {
        return false;
    }
    for (unsigned int i = 0; i < uEntries; ++i)
    {
        EawLog("galactic command ground_layout %s entry %u object %u marker %d", PlanetName(uPlanet), i,
               pEntries[i].uObject, pEntries[i].uMarker == kNoMarker ? -1 : (int)pEntries[i].uMarker);
    }
    spState->uPoolUsed += uEntries;
    return true;
}

unsigned int GalacticSim::GroundLayout(unsigned int uPlanet, const LayoutEntry** ppOut)
{
    *ppOut = 0;
    if (!spState || uPlanet >= spState->uPlanets)
    {
        return 0;
    }
    const Layout& kLayout = spState->akLayouts[uPlanet];
    *ppOut = kLayout.akEntries;
    return kLayout.uEntries;
}

void GalacticSim::DropLayout(unsigned int uObject)
{
    for (unsigned int p = 0; spState && p < spState->uPlanets; ++p)
    {
        Layout& kLayout = spState->akLayouts[p];
        unsigned int uKept = 0;
        for (unsigned int i = 0; i < kLayout.uEntries; ++i)
        {
            if (kLayout.akEntries[i].uObject != uObject)
            {
                kLayout.akEntries[uKept++] = kLayout.akEntries[i];
            }
        }
        if (uKept != kLayout.uEntries)
        {
            kLayout.uEntries = uKept;
            EawLog("galactic ground layout %s drops object %u frame %u", PlanetName(p), uObject,
                   GalacticClock::SyncFrame());
            if (spfnLayoutObserver)
            {
                spfnLayoutObserver(p);
            }
        }
    }
}

void GalacticSim::ClearLayout(unsigned int uPlanet)
{
    if (!spState || uPlanet >= spState->uPlanets || spState->akLayouts[uPlanet].uEntries == 0)
    {
        return;
    }
    spState->akLayouts[uPlanet].uEntries = 0;
    EawLog("galactic ground layout %s cleared frame %u", PlanetName(uPlanet), GalacticClock::SyncFrame());
    if (spfnLayoutObserver)
    {
        spfnLayoutObserver(uPlanet);
    }
}

bool GalacticSim::Running()
{
    return spState != 0;
}

void GalacticSim::OwnerChanged()
{
    if (spState)
    {
        ++spState->uOwnerSerial;
    }
}

unsigned int GalacticSim::OwnerSerial()
{
    return spState ? spState->uOwnerSerial : 0;
}

void GalacticSim::Notify(const Notice& kNotice)
{
    if (!spState)
    {
        return;
    }
    Notice& kSlot = spState->akNotices[spState->uNotices % kMaxNotices];
    kSlot = kNotice;
    kSlot.uSerial = spState->uNotices++;
}

unsigned int GalacticSim::Notices()
{
    return spState ? spState->uNotices : 0;
}

const GalacticSim::Notice* GalacticSim::NoticeAt(unsigned int uSerial)
{
    if (!spState || uSerial >= spState->uNotices || spState->uNotices - uSerial > kMaxNotices)
    {
        return 0;
    }
    return &spState->akNotices[uSerial % kMaxNotices];
}

const char* GalacticSim::OwnerName(unsigned int uPlanet)
{
    if (!spState || uPlanet >= spState->uPlanets || spState->akPlanets[uPlanet].iOwner < 0)
    {
        return 0;
    }
    return FocDatabase::Name(spState->akPlayers[spState->akPlanets[uPlanet].iOwner].uFaction);
}

void GalacticSim::Emit(const char* pcWhy)
{
    if (spState)
    {
        Record(pcWhy);
    }
}

const FocCampaign::Start& GalacticSim::Start()
{
    return *spState->pStart;
}

const GalacticSim::Constants& GalacticSim::TheConstants()
{
    return spState->kConstants;
}

unsigned int GalacticSim::Players()
{
    return spState ? spState->uPlayers : 0;
}

const GalacticSim::SimPlayer& GalacticSim::Player(unsigned int uPlayer)
{
    return spState->akPlayers[uPlayer];
}

GalacticSim::SimPlayer& GalacticSim::EditPlayer(unsigned int uPlayer)
{
    return spState->akPlayers[uPlayer];
}

int GalacticSim::Local()
{
    return spState ? (int)spState->pStart->uLocal : -1;
}

unsigned int GalacticSim::Planets()
{
    return spState ? spState->uPlanets : 0;
}

const GalacticSim::SimPlanet& GalacticSim::Planet(unsigned int uPlanet)
{
    return spState->akPlanets[uPlanet];
}

GalacticSim::SimPlanet& GalacticSim::EditPlanet(unsigned int uPlanet)
{
    return spState->akPlanets[uPlanet];
}

const char* GalacticSim::PlayerName(int iPlayer)
{
    return spState && iPlayer >= 0 && (unsigned int)iPlayer < spState->uPlayers
               ? FocDatabase::Name(spState->akPlayers[iPlayer].uFaction)
               : "-";
}

const char* GalacticSim::PlanetName(unsigned int uPlanet)
{
    return spState && uPlanet < spState->uPlanets ? FocDatabase::Name(spState->akPlanets[uPlanet].uType) : "-";
}

unsigned int GalacticSim::NextLanding()
{
    return spState ? spState->uLandings++ : 0;
}

unsigned int GalacticSim::Objects()
{
    return spState ? spState->uObjects : 0;
}

namespace
{
bool Reusable(const GalacticSim::SimObject& kObject)
{
    return !kObject.bAlive && kObject.uDied != GalacticClock::SyncFrame();
}

int FreeRow()
{
    if (spState->uObjects < GalacticSim::kMaxObjects)
    {
        return (int)spState->uObjects++;
    }
    for (unsigned int i = 0; i < spState->uObjects; ++i)
    {
        if (Reusable(spState->akObjects[i]))
        {
            EawLog("galactic sim: the object table is full (%u), row %u of the dead %s %u is used again",
                   GalacticSim::kMaxObjects, i, FocDatabase::Name(spState->akObjects[i].uType),
                   spState->akObjects[i].uSerial);
            GalacticSim::DropLayout(i);
            GalacticFleets::Forget(i);
            GalacticFog::Forget(i);
            GalacticAiSelect::Release(i);
            return (int)i;
        }
    }
    return -1;
}
}

unsigned int GalacticSim::ObjectRoom()
{
    unsigned int uRoom = spState ? kMaxObjects - spState->uObjects : 0;
    for (unsigned int i = 0; i < Objects(); ++i)
    {
        uRoom += Reusable(spState->akObjects[i]) ? 1 : 0;
    }
    return uRoom;
}

const GalacticSim::SimObject& GalacticSim::ObjectAt(unsigned int uObject)
{
    return spState->akObjects[uObject];
}

bool GalacticSim::Live(unsigned int uObject)
{
    return uObject < Objects() && ObjectAt(uObject).bAlive;
}

FocDatabase::Object GalacticSim::HeldType(const SimObject& kObject)
{
    return kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType;
}

bool GalacticSim::ValidPlayer(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < Players();
}

FocDatabase::Object GalacticSim::FactionOf(int iPlayer)
{
    return ValidPlayer(iPlayer) ? Player((unsigned int)iPlayer).uFaction : FocDatabase::kNone;
}

GalacticSim::SimObject& GalacticSim::EditObject(unsigned int uObject)
{
    return spState->akObjects[uObject];
}

void GalacticSim::Retire(unsigned int uObject)
{
    SimObject& kObject = EditObject(uObject);
    kObject.bAlive = false;
    kObject.uDied = GalacticClock::SyncFrame();
}

void GalacticSim::RefreshGroundBase(unsigned int uPlanet)
{
    if (!spState || uPlanet >= spState->uPlanets)
    {
        return;
    }
    SimPlanet& kPlanet = spState->akPlanets[uPlanet];
    bool bStanding = false;
    for (unsigned int i = 0; i < spState->uObjects && !bStanding; ++i)
    {
        const SimObject& kObject = spState->akObjects[i];
        bStanding = kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceGroundStructure;
    }
    const int iOwner = bStanding ? kPlanet.iControlPlayer : -1;
    if (iOwner != kPlanet.iBaseOwner)
    {
        EawLog("galactic ground base %s owner %s -> %s sync %u mode %u", PlanetName(uPlanet),
               PlayerName(kPlanet.iBaseOwner), PlayerName(iOwner), GalacticClock::SyncFrame(),
               GalacticClock::ModeFrame());
        kPlanet.iBaseOwner = iOwner;
    }
}

int GalacticSim::AddObject(FocDatabase::Object uType, FocDatabase::Object uCarries, int iOwner, unsigned int uPlanet,
                           unsigned int uKind)
{
    if (!spState)
    {
        return -1;
    }
    const int iRow = FreeRow();
    if (iRow < 0)
    {
        ++spState->uObjectsRefused;
        EawLog("galactic sim: the object table is full (%u), %s at planet %u refused", kMaxObjects,
               FocDatabase::Name(uType), uPlanet);
        return -1;
    }
    SimObject& kObject = spState->akObjects[iRow];
    memset(&kObject, 0, sizeof(kObject));
    kObject.uSerial = spState->uObjectSerials++;
    kObject.uLanding = spState->uLandings++;
    kObject.uType = uType;
    kObject.uCarries = uCarries;
    kObject.iOwner = iOwner;
    kObject.uPlanet = uPlanet;
    kObject.uKind = uKind;
    kObject.bAlive = true;
    kObject.uFleet = GalacticFleets::kNoFleet;
    kObject.uPrevMember = GalacticFleets::kNoFleet;
    kObject.uNextMember = GalacticFleets::kNoFleet;
    kObject.uHold = GalacticFleets::kNoFleet;
    return iRow;
}
