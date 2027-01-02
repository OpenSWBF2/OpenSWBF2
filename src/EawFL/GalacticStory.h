#pragma once

#include "EawFL/FocCampaign.h"

namespace pugi
{
class xml_node;
}

namespace GalacticStory
{
const unsigned int kMaxPlots = 64;
const unsigned int kMaxEvents = 2048;
const unsigned int kMaxPlotEvents = 512;
const unsigned int kMaxLines = 16;
const unsigned int kMaxLineNames = 16;
const unsigned int kMaxTokens = 64;
const unsigned int kMaxFlags = 256;
const unsigned int kMaxAiFlags = 256;
const unsigned int kMaxGoals = 64;
const unsigned int kMaxFileSize = 1024 * 1024;
const unsigned int kMaxDepth = 128;
const unsigned int kMaxResetDepth = 3;
const unsigned int kMaxTriggers = 8192;
const unsigned int kShownRepeats = 8;
const unsigned int kShownLines = 64;
const unsigned int kMaxLinks = 16384;
const unsigned int kTextSize = 512 * 1024;
const unsigned int kHistory = 256;
const unsigned int kArrivals = 64;
const unsigned int kMaxObjectives = 64;
const unsigned int kTextRequests = 128;
const unsigned int kMaxNotices = 8192;
const unsigned int kMaxNoticeTypes = 8192;
const unsigned int kNameSize = 128;
const unsigned int kTagSize = kNameSize + 16;
const unsigned int kEventParams = 7;
const unsigned int kRewardParams = 14;
const unsigned int kRewardKinds = 141;
const unsigned int kNone = 0xFFFFFFFFu;
const int kMaxArrivals = 1024;
const int kMaxChapter = 1024;
const int kBadChapter = -1;
const double kMaxSeconds = 1.0e7;
const double kTextSeconds = 5.0;
const float kMaxCredits = 1.0e9f;
const unsigned int kMaxRandomSteps = 16;
const unsigned int kMaxTries = 100;
const unsigned int kMaxChapters = 128;
const unsigned int kMaxSteps = 256;
const int kMaxBlankLines = 32;
const int kMaxWait = 600000;

enum EventKind
{
    kEventTrigger,
    kEventElapsed,
    kEventFlag,
    kEventTech,
    kEventEnter,
    kEventMove,
    kEventLandOn,
    kEventDeploy,
    kEventConquer,
    kEventConstruct,
    kEventConstructLevel,
    kEventAccumulate,
    kEventDestroy,
    kEventDestroyBase,
    kEventWinBattles,
    kEventDefeatHero,
    kEventAiNotification,
    kEventsBuilt
};

enum RewardKind
{
    kRewardTriggerEvent,
    kRewardResetEvent,
    kRewardResetBranch,
    kRewardDisableBranch,
    kRewardDisableEvent,
    kRewardSetFlag,
    kRewardIncrementFlag,
    kRewardElement,
    kRewardRemoveGoal,
    kRewardSpawnHero,
    kRewardUniqueUnit,
    kRewardBuildable,
    kRewardCredits,
    kRewardSetTech,
    kRewardSetMaxTech,
    kRewardRandomStory,
    kRewardGoalCompleted,
    kRewardAddObjective,
    kRewardRemoveObjective,
    kRewardObjectiveComplete,
    kRewardObjectiveFailed,
    kRewardUpdateObjective,
    kRewardRemoveObjectives,
    kRewardShowObjectives,
    kRewardScreenText,
    kRewardTriggerAi
};

enum ObjectiveStatus
{
    kObjectiveOpen,
    kObjectiveComplete,
    kObjectiveFailed
};

enum TextStyle
{
    kTextSpeech,
    kTextHint,
    kTextSystem,
    kTextTask
};

enum Why
{
    kWhyEvent,
    kWhyReward,
    kWhyPrerequisite,
    kWhyInactive,
    kWhys
};

enum StepKind
{
    kStepTitle,
    kStepText,
    kStepColour,
    kStepNewline,
    kStepWait,
    kStepImage,
    kStepClearText,
    kStepClearImage,
    kStepExtraText,
    kStepSound,
    kStepMusic,
    kStepSpeech,
    kStepMovie,
    kStepMovieOnce,
    kStepStopMovie,
    kStepLoadCinematic,
    kStepAnim,
    kStepHideCinematic,
    kStepPause,
    kStepWaitSpeech,
    kStepKinds
};

struct Slot
{
    unsigned int uFirst;
    unsigned short uCount;
    unsigned short uRoom;
};

struct Event
{
    unsigned int uPlot;
    unsigned int uKey;
    unsigned int uName;
    unsigned int uBranch;
    unsigned int uDialog;
    unsigned int uVariable;
    unsigned int uTag;
    unsigned int uVoice;
    unsigned int uKind;
    unsigned int uReward;
    Slot akParams[kEventParams];
    Slot akRewards[kRewardParams];
    Slot kRewardList;
    Slot kRewardPosition;
    Slot akLines[kMaxLines];
    Slot kDependants;
    unsigned int uLines;
    unsigned int uDuration;
    unsigned int uInactiveDelay;
    unsigned int uTimeout;
    int iValue;
    float fCredits;
    int iChapter;
    bool bPerpetual;
    bool bMultiplayer;
    bool bPopup;
    bool bSound;
    bool bRemoveAfterRead;
    bool bActive;
    bool bTriggered;
    bool bDisabled;
    bool bClock;
    bool bIdle;
    bool bTechKnown;
    bool bCounted;
    bool bDeepLogged;
    bool bCallWaits;
    unsigned int uCallOrder;
    unsigned int uElapsed;
    unsigned int uLast;
    unsigned int uIdle;
    unsigned int uFired;
    int iTech;
    int aiLeft[kMaxTokens];
};

struct Plot
{
    char acName[kNameSize];
    int iPlayer;
    bool bActive;
    bool bGenerated;
    unsigned int uSerial;
    unsigned int uFirst;
    unsigned int uEvents;
    char acScript[kNameSize];
    int iScript;
};

enum ScriptAnswer
{
    kScriptDone,
    kScriptWaits,
    kScriptEnded
};

struct ScriptHooks
{
    int (*pfnAttach)(const char* pcPlot, const char* pcScript);
    void (*pfnDetach)(int iScript);
    ScriptAnswer (*pfnPump)(int iScript);
    ScriptAnswer (*pfnTrigger)(int iScript, const char* pcEvent);
};

struct Flag
{
    char acName[kNameSize];
    int iValue;
};

struct AiFlag
{
    char acName[kNameSize];
    int iPlayer;
    int iPlanet;
};

struct Goal
{
    char acDialog[kNameSize];
    char acVariable[kNameSize];
    char acTag[kTagSize];
    char acVoice[kNameSize];
    int iChapter;
    int iPlayer;
    unsigned int uSerial;
    bool bCompleted;
    bool bRead;
    bool bRemoveAfterRead;
    bool bGenerated;
    bool bOffered;
};

struct Objective
{
    char acText[kNameSize];
    int iPlayer;
    unsigned int uNumber;
    unsigned int uStatus;
};

struct TextRequest
{
    unsigned int uSerial;
    char acText[kNameSize];
    char acVariable[kNameSize];
    float fSeconds;
    bool bStays;
    bool bRemove;
    bool bTeletype;
    bool bColour;
    unsigned int uRgba;
    unsigned int uStyle;
};

struct Offer
{
    unsigned int uSerial;
    unsigned int uGoal;
    int iPlayer;
};

struct Notice
{
    unsigned int uKind;
    int iPlayer;
    unsigned int uPlanet;
    FocDatabase::Object uType;
    int iOwner;
    int iValue;
    bool bSpace;
    bool bFleet;
    bool bStealth;
    unsigned int uMembers;
    unsigned int uFirstType;
    unsigned int uTypes;
};

struct Triggered
{
    unsigned int uSerial;
    unsigned int uFrame;
    char acPlot[kNameSize];
    char acEvent[kNameSize];
};

struct Window
{
    unsigned int uSerial;
    bool bOpen;
};

struct DialogStep
{
    unsigned int uKind;
    int iValue;
    unsigned int uRgba;
    char acName[kNameSize];
};

struct Chapter
{
    bool bFound;
    bool bFailed;
    unsigned int uSteps;
    DialogStep akSteps[kMaxSteps];
};

struct Arrival
{
    int iPlayer;
    unsigned int uPlanet;
    unsigned int uObject;
    unsigned int uObjectSerial;
};

struct Tables
{
    bool bStarted;
    bool bBudgetLogged;
    bool bNoDialogs;
    bool bRingLogged;
    bool abRewardLogged[kRewardKinds];
    unsigned int uDepth;
    unsigned int uResetDepth;
    unsigned int uTriggers;
    unsigned int uBudgetRuns;
    unsigned int uRingRuns;
    unsigned int uSerial;
    unsigned int uPlots;
    unsigned int uFilePlots;
    unsigned int uWalk;
    unsigned int uLoads;
    unsigned int uEvents;
    unsigned int uFlags;
    unsigned int uAiFlags;
    unsigned int uCallsWaiting;
    unsigned int uCalls;
    bool bCalling;
    unsigned int uGoals;
    unsigned int uTriggered;
    unsigned int uArrivals;
    unsigned int uObjectives;
    unsigned int uTextRequests;
    unsigned int auObjectiveNumbers[FocCampaign::kMaxPlayers];
    bool abObjectivesHidden[FocCampaign::kMaxPlayers];
    unsigned int uLinks;
    unsigned int uText;
    unsigned int uNotices;
    unsigned int uNoticeTypes;
    unsigned int auHeard[kEventsBuilt];
    bool bRandom;
    unsigned int uRandomSteps;
    unsigned int uRandomPlots;
    bool abRandomUsed[kMaxTokens];
    Offer kOffer;
    Window kWindow;
    unsigned int uQuietGoals;
    int aiStationLevel[FocCampaign::kMaxPlanets];
    int aiStationOwner[FocCampaign::kMaxPlanets];
    unsigned int auWalk[kMaxPlots];
    Plot akPlots[kMaxPlots];
    Event akEvents[kMaxEvents];
    Flag akFlags[kMaxFlags];
    AiFlag akAiFlags[kMaxAiFlags];
    Goal akGoals[kMaxGoals];
    Triggered akTriggered[kHistory];
    Arrival akArrivals[kArrivals];
    Objective akObjectives[kMaxObjectives];
    TextRequest akTextRequests[kTextRequests];
    Notice akNotices[kMaxNotices];
    FocDatabase::Object auNoticeTypes[kMaxNoticeTypes];
    unsigned short auLinks[kMaxLinks];
    unsigned short auDependants[kMaxLinks];
    char acText[kTextSize];
};

bool Begin(const FocCampaign::Start& kStart);
void End();
void Service();
void TechChanged(int iPlayer, int iLevel);
void Trigger(unsigned int uEvent, Why eWhy);
bool FirstOrDoubling(unsigned int& uCount, unsigned int uFirst = kShownRepeats);
int WholeCredits(float fCredits);
bool SetFlag(const char* pcName, int iValue);
const Flag* FindFlag(const char* pcName);
void SetScripts(const ScriptHooks* pHooks);
void AiNotice(const char* pcName);
const Plot* PlotNamed(const char* pcName);
const Plot* PlotOf(unsigned int uSerial);
void SwitchPlot(unsigned int uSerial, bool bActive);
void ResetPlot(unsigned int uSerial);
const char* SetParameter(unsigned int uEvent, bool bReward, unsigned int uParam, const char* pcTokens,
                         unsigned int uTokens, unsigned int uSize);
bool SetReward(unsigned int uEvent, const char* pcReward);
bool TakeAiFlag(int iPlayer, int iPlanet, const char* pcName, bool bClear);

void FleetLinked(unsigned int uFleet, unsigned int uPlanet);
void TransportLanded(unsigned int uFleet, unsigned int uObject, unsigned int uPlanet);
void LandingOrdered(unsigned int uFleet, unsigned int uPlanet);
void HeroLanded(unsigned int uActor, unsigned int uPlanet);
void Constructed(unsigned int uPlanet, FocDatabase::Object uType);
void BaseRaised(unsigned int uPlanet, int iLevel, bool bSpace);
void Conquered(unsigned int uPlanet);
void ObjectLost(unsigned int uObject, unsigned int uPlanet);
void BattleWon(int iPlayer, unsigned int uPlanet, bool bSpace);
void CreditsChanged(int iPlayer);

unsigned int Plots();
const Plot& PlotAt(unsigned int uWalk);
unsigned int Events();
const Event& EventAt(unsigned int uEvent);
unsigned int FindEvent(const Plot& kPlot, const char* pcName);
const char* Text(unsigned int uText);
const char* Token(const Slot& kSlot, unsigned int uToken);
unsigned int Flags();
const Flag& FlagAt(unsigned int uFlag);
unsigned int Goals();
const Goal& GoalAt(unsigned int uGoal);
unsigned int TriggeredSerial();
const Triggered* TriggeredAt(unsigned int uSerial);
unsigned int ArrivalSerial();
const Arrival* ArrivalAt(unsigned int uSerial);
unsigned int Objectives();
const Objective& ObjectiveAt(unsigned int uObjective);
bool ObjectivesHidden(int iPlayer);
unsigned int TextSerial();
const TextRequest* TextAt(unsigned int uSerial);
const Offer* PendingOffer();
const Goal* FindGoal(unsigned int uSerial);
bool StopDialogs(int iSender);
bool AnswerOffer(int iSender, unsigned int uSerial, bool bAccept);
const Window* OpenedWindow();
unsigned int QuietGoals();
bool Sees(int iPlayer, const Goal& kGoal);
bool HasGoal(int iPlayer);
bool OpenWindow(int iSender);
bool ReadGoal(int iSender, unsigned int uSerial);
bool CloseWindow(int iSender, unsigned int uSerial);
bool ParseDialog(const char* pcFile, const char* pcText, size_t uSize, int iChapter, Chapter* pOut);
bool LoadDialog(const char* pcDialog, int iChapter, Chapter* pOut);
bool LoadGoal(const Goal& kGoal, Chapter* pOut);
const char* GoalLine(const Goal& kGoal, const Chapter& kChapter);
const char* StepName(unsigned int uKind);

unsigned int NameKey(const char* pcName);
typedef bool (*Before)(unsigned int uA, unsigned int uB, const void* pUser);
unsigned int MixHash(unsigned int uValue);
void TableWalk(const unsigned int* puHashes, unsigned int uCount, Before pfnBefore, const void* pUser,
               unsigned int* puOrder, unsigned int* puWork);
unsigned int WalkOrder(const unsigned int* puKeys, unsigned int uKeys, unsigned int* puOrder);
void LoadPlots(Tables& kTables, const FocCampaign::Start& kStart);
void OrderPlots(Tables& kTables);
int AddPlot(Tables& kTables, const char* pcName, int iPlayer, const pugi::xml_node& kRoot, unsigned int uEvents);
void RemovePlot(Tables& kTables, unsigned int uPlot);
void CheckRandom(Tables& kTables);
int MakeRandomPlot(Tables& kTables);
int DrawBetween(int iLow, int iHigh);
const char* EditParameter(Tables& kTables, unsigned int uEvent, bool bReward, unsigned int uParam,
                          const char* pcTokens, unsigned int uTokens, unsigned int uSize);
bool EditReward(Tables& kTables, unsigned int uEvent, const char* pcReward);
const char* ReadScreenText(const char* pcTexts, const Event& kEvent, TextRequest* pOut);
bool ReadShown(const char* pcTexts, const Event& kEvent, bool* pbOut);
void Upper(const char* pcIn, char* acOut, size_t uSize);
unsigned int FindIn(const Tables& kTables, unsigned int uFirst, unsigned int uEvents, const char* pcName);
const char* RewardName(unsigned int uReward);
const char* RewardOwner(unsigned int uReward);
}
