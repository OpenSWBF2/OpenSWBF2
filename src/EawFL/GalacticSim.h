#pragma once

#include "EawFL/FocCampaign.h"

namespace GalacticSim
{
const unsigned int kMaxCommands = 64;
const unsigned int kRecordFrames = 30;
const unsigned int kMaxObjects = 8192;
const unsigned int kMaxCurvePoints = 32;
const unsigned int kMaxNotices = 64;
const unsigned int kMaxLayout = 96;
const unsigned int kLayoutPool = 1024;
const unsigned int kNoMarker = 0xFFFFFFFFu;

enum CommandKind
{
    kCmdUserPause,
    kCmdFastForward,
    kCmdBuy,
    kCmdCancel,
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
    kCmdGroundLayout,
    kCmdAbilityPrepare,
    kCmdAbilityExecute,
    kCmdAbilityCancel,
    kCmdStoryOffer,
    kCmdStoryOpen,
    kCmdStoryRead,
    kCmdStoryClosed,
    kCmdStoryNoDialogs,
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
    unsigned int uLanding;
    FocDatabase::Object uType;
    FocDatabase::Object uCarries;
    int iOwner;
    unsigned int uPlanet;
    unsigned int uKind;
    bool bAlive;
    unsigned int uDied;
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

enum NoticeKind
{
    kNoticeOwner,
    kNoticeInterrupted,
    kNoticeApproach,
    kNoticePercentage
};

struct Notice
{
    unsigned int uSerial;
    unsigned int uKind;
    unsigned int uPlanet;
    int iPlayer;
    int iFrom;
    int iTo;
    int iBonus;
    float fShare;
    float fTarget;
};

struct LayoutEntry
{
    unsigned int uObject;
    unsigned int uMarker;
};

typedef void (*Observer)(const char* pcWhy);
typedef void (*LayoutObserver)(unsigned int uPlanet);
typedef void (*StepObserver)(const char* pcStep);

bool Begin(const FocCampaign::Start* pStart, unsigned int uSeed, unsigned int uSpeed, bool bVerbose);
bool Verbose();
unsigned int Seed();
void End();
bool Push(const Command& kCommand);
unsigned int CommandRoom();
bool Update(long long iMicroseconds);
void SetObserver(Observer pfnObserver);
void SetLayoutObserver(LayoutObserver pfnObserver);
void SetStepObserver(StepObserver pfnObserver);
void EnterStep(const char* pcStep);
bool PushLayout(int iPlayer, unsigned int uPlanet, const LayoutEntry* pEntries, unsigned int uEntries);
unsigned int GroundLayout(unsigned int uPlanet, const LayoutEntry** ppOut);
void DropLayout(unsigned int uObject);
void ClearLayout(unsigned int uPlanet);
bool Running();
void Emit(const char* pcWhy);
void OwnerChanged();
unsigned int OwnerSerial();
void Notify(const Notice& kNotice);
unsigned int Notices();
const Notice* NoticeAt(unsigned int uSerial);
const char* OwnerName(unsigned int uPlanet);

const FocCampaign::Start& Start();
const Constants& TheConstants();
unsigned int Players();
const SimPlayer& Player(unsigned int uPlayer);
SimPlayer& EditPlayer(unsigned int uPlayer);
bool ValidPlayer(int iPlayer);
FocDatabase::Object FactionOf(int iPlayer);
int Local();
unsigned int Planets();
const SimPlanet& Planet(unsigned int uPlanet);
SimPlanet& EditPlanet(unsigned int uPlanet);
const char* PlayerName(int iPlayer);
const char* PlanetName(unsigned int uPlanet);
unsigned int NextLanding();
unsigned int Objects();
unsigned int ObjectRoom();
const SimObject& ObjectAt(unsigned int uObject);
bool Live(unsigned int uObject);
FocDatabase::Object HeldType(const SimObject& kObject);
SimObject& EditObject(unsigned int uObject);
void Retire(unsigned int uObject);
void RefreshGroundBase(unsigned int uPlanet);
int AddObject(FocDatabase::Object uType, FocDatabase::Object uCarries, int iOwner, unsigned int uPlanet,
              unsigned int uKind);
}
