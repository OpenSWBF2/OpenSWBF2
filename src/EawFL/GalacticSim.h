#pragma once

#include "EawFL/FocCampaign.h"

namespace GalacticSim
{
const unsigned int kMaxCommands = 64;
const unsigned int kRecordFrames = 30;
const unsigned int kMaxObjects = 8192;
const unsigned int kMaxCurvePoints = 32;

enum CommandKind
{
    kCmdUserPause,
    kCmdFastForward,
    kCmdBuy,
    kCmdCancel,
    kCmdSliceOpen,
    kCmdSlice,
    kCmdMove,
    kCmdMerge,
    kCmdTransfer,
    kCmdZoomMerge,
    kCmdLand,
    kCmdEmbark,
    kCmdSell,
    kCmdSummaryClosed,
    kCmdRaid,
    kCmdDestroyPlanet,
    kCmdLandUnit,
    kCmdLaunch,
    kCmdLaunchHere,
    kCmdKinds
};

struct Command
{
    unsigned int uKind;
    unsigned int uSerial;
    unsigned int uFrame;
    int aiArg[4];
    char acName[64];
};

struct SimPlayer
{
    FocDatabase::Object uFaction;
    float fCredits;
    int iTech;
    int iMaxTech;
    bool bHuman;
    bool abCaptured[FocCampaign::kMaxPlanets];
};

struct SimPlanet
{
    FocDatabase::Object uType;
    int iOwner;
    int iControlPlayer;
    float fControl;
    float fGoal;
    float fRate;
    bool bAlignment;
    float fAlignment;
    bool bBackground;
    bool bDestroyed;
    float fBlackMarket;
    float fPolitical;
    FocDatabase::Object uStation;
    int iStationOwner;
    int iStationLevel;
    int iBaseOwner;
};

struct SimObject
{
    unsigned int uSerial;
    FocDatabase::Object uType;
    FocDatabase::Object uCarries;
    int iOwner;
    unsigned int uPlanet;
    unsigned int uKind;
    bool bAlive;
    int iReturnFrame;
    unsigned int uFleet;
    unsigned int uPrevMember;
    unsigned int uNextMember;
    unsigned int uHold;
    float fPaid;
    bool bRaiding;
    bool bWithdrawn;
};

struct Constants
{
    float fFiscalSeconds;
    float fCapPerPlanet;
    unsigned int uCurve;
    float afCurveX[kMaxCurvePoints];
    float afCurveY[kMaxCurvePoints];
    float fAlignmentBonus;
    float fAlignmentPenalty;
    float fMarketMin;
    float fMarketMax;
    float fMaxControl;
    float fChangeSeconds;
    float fTransitionBonus;
    float fTransitionPenalty;
};

typedef void (*Observer)(const char* pcWhy);

bool Begin(const FocCampaign::Start* pStart, unsigned int uSeed, unsigned int uSpeed, bool bVerbose);
bool Verbose();
void End();
bool Push(const Command& kCommand);
unsigned int CommandRoom();
bool Update(long long iMicroseconds);
void SetObserver(Observer pfnObserver);
bool Running();
void Emit(const char* pcWhy);
void OwnerChanged();
unsigned int OwnerSerial();
const char* OwnerName(unsigned int uPlanet);

const FocCampaign::Start& Start();
const Constants& TheConstants();
unsigned int Players();
const SimPlayer& Player(unsigned int uPlayer);
SimPlayer& EditPlayer(unsigned int uPlayer);
int Local();
unsigned int Planets();
const SimPlanet& Planet(unsigned int uPlanet);
SimPlanet& EditPlanet(unsigned int uPlanet);
const char* PlayerName(int iPlayer);
const char* PlanetName(unsigned int uPlanet);
unsigned int Objects();
const SimObject& ObjectAt(unsigned int uObject);
SimObject& EditObject(unsigned int uObject);
void RefreshGroundBase(unsigned int uPlanet);
int AddObject(FocDatabase::Object uType, FocDatabase::Object uCarries, int iOwner, unsigned int uPlanet,
              unsigned int uKind);
}
