#include "EawFL/GalacticSim.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticScoring.h"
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
                                                                   "slice_open", "slice", "move", "merge",
                                                                   "transfer", "zoommerge", "land", "embark", "sell",
                                                                   "summary_closed", "raid", "destroy_planet",
                                                                   "land_unit", "launch", "launch_here"};
const char* const kapcServiceNames[] = {"planet", "production"};

struct Service
{
    unsigned int uKind;
    unsigned int uPlanet;
    unsigned int uInterval;
    unsigned int uDeadline;
};

struct State
{
    const FocCampaign::Start* pStart;
    unsigned int uCommands;
    unsigned int uSerial;
    unsigned int uServices;
    unsigned int uPlayers;
    unsigned int uPlanets;
    unsigned int uObjects;
    unsigned int uObjectsRefused;
    unsigned int uOwnerSerial;
    GalacticSim::Constants kConstants;
    GalacticSim::Command akCommands[GalacticSim::kMaxCommands];
    Service akServices[kMaxServices];
    GalacticSim::SimPlayer akPlayers[FocCampaign::kMaxPlayers];
    GalacticSim::SimPlanet akPlanets[FocCampaign::kMaxPlanets];
    GalacticSim::SimObject akObjects[GalacticSim::kMaxObjects];
};

State* spState;
bool sbVerbose;
GalacticSim::Observer spfnObserver;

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

void Execute(const GalacticSim::Command& kCommand)
{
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
    case GalacticSim::kCmdSliceOpen:
        GalacticTech::Prepare(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0], (unsigned int)kCommand.aiArg[1]);
        break;
    case GalacticSim::kCmdSlice:
        GalacticTech::ExecuteSlice(kCommand.aiArg[3], (unsigned int)kCommand.aiArg[0],
                                   (unsigned int)kCommand.aiArg[1], (unsigned int)kCommand.aiArg[2]);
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
    default:
        break;
    }
}

void RunCommands()
{
    const unsigned int uFrame = GalacticClock::SyncFrame();
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < spState->uCommands; ++i)
    {
        const GalacticSim::Command& kCommand = spState->akCommands[i];
        if (kCommand.uFrame > uFrame)
        {
            spState->akCommands[uKept++] = kCommand;
            continue;
        }
        Execute(kCommand);
        Record("command");
    }
    spState->uCommands = uKept;
}

void ServiceScoring()
{
    GalacticScoring::Service();
}

void ServiceDiscovery()
{
}

void ServicePlanet(unsigned int uPlanet)
{
    GalacticPolitics::Service(uPlanet);
}

void ServiceProduction(unsigned int uPlanet)
{
    GalacticProduction::Service(uPlanet);
}

void ServiceCinematic()
{
}

void ServiceFiscal()
{
    GalacticEconomy::Fiscal();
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
}

void ServiceStory()
{
}

void ServiceVictory()
{
    GalacticVictory::Service();
}

void ServiceObjects(unsigned int uMode)
{
    GalacticFleets::Service();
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
    if (GalacticClock::Paused())
    {
        return;
    }
    const unsigned int uMode = GalacticClock::ModeFrame();
    ServiceDiscovery();
    ServiceObjects(uMode);
    GalacticConflicts::Service();
    ServiceCinematic();
    ServiceFiscal();
    ServiceLeader(uMode);
    GalacticFleets::NoteOrbits();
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
        GalacticSim::SimObject& kObject = spState->akObjects[spState->uObjects];
        kObject.uSerial = spState->uObjects++;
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
    GalacticEconomy::Begin();
    GalacticProduction::Begin();
    GalacticTech::Begin();
    if (!GalacticVictory::Begin())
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

void GalacticSim::End()
{
    if (!spState)
    {
        return;
    }
    EawLog("galactic sim end: sync %u mode %u draws %u fed %llu us", GalacticClock::SyncFrame(),
           GalacticClock::ModeFrame(), GalacticRandom::Draws(), GalacticClock::FedMicroseconds());
    GalacticVictory::End();
    GalacticTech::End();
    GalacticProduction::End();
    GalacticConflicts::End();
    GalacticFleets::End();
    GalacticPaths::End();
    EawFree(spState);
    spState = 0;
    spfnObserver = 0;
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
    RunCommands();
    ServiceScoring();
    ServiceMode();
    ServicePlayers();
    ServiceStory();
    ServiceVictory();
    GalacticClock::EndFrame();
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

unsigned int GalacticSim::Objects()
{
    return spState ? spState->uObjects : 0;
}

const GalacticSim::SimObject& GalacticSim::ObjectAt(unsigned int uObject)
{
    return spState->akObjects[uObject];
}

GalacticSim::SimObject& GalacticSim::EditObject(unsigned int uObject)
{
    return spState->akObjects[uObject];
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
    if (spState->uObjects >= kMaxObjects)
    {
        ++spState->uObjectsRefused;
        EawLog("galactic sim: the object table is full (%u), %s at planet %u refused", kMaxObjects,
               FocDatabase::Name(uType), uPlanet);
        return -1;
    }
    SimObject& kObject = spState->akObjects[spState->uObjects];
    kObject.uSerial = spState->uObjects;
    kObject.uType = uType;
    kObject.uCarries = uCarries;
    kObject.iOwner = iOwner;
    kObject.uPlanet = uPlanet;
    kObject.uKind = uKind;
    kObject.bAlive = true;
    kObject.iReturnFrame = 0;
    kObject.uFleet = GalacticFleets::kNoFleet;
    kObject.uPrevMember = GalacticFleets::kNoFleet;
    kObject.uNextMember = GalacticFleets::kNoFleet;
    kObject.uHold = GalacticFleets::kNoFleet;
    kObject.fPaid = 0.0f;
    kObject.bRaiding = false;
    kObject.bWithdrawn = false;
    return (int)spState->uObjects++;
}
