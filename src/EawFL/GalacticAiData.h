#pragma once

#include "EawFL/FocCampaign.h"
#include "EawFL/GalacticAutoResolve.h"

namespace GalacticAiData
{
const unsigned int kNone = 0xFFFFFFFFu;
const unsigned int kNameSize = 128;
const unsigned int kMaxGoals = 1024;
const unsigned int kMaxSets = 256;
const unsigned int kMaxEntries = 8192;
const unsigned int kMaxTemplates = 256;
const unsigned int kMaxPlayerTypes = 128;
const unsigned int kMaxRows = 128;
const unsigned int kMaxPlans = 1024;
const unsigned int kMaxForces = 16;
const unsigned int kMaxRequired = 8;
const unsigned int kMaxCategories = 64;
const int kDefaultExtension = 2;
const int kLevels = 3;

enum GoalFlag
{
    kFriendly = 1,
    kEnemy = 2,
    kNeutral = 4,
    kGlobal = 8
};

enum Reach
{
    kReachFriendlyOnly,
    kReachFriendlyIgnoreThreat,
    kReachEnemyDestination,
    kReachEnemyUndefended,
    kReachSingleHop,
    kReachAny,
    kReachPolicies,
    kReachTactical = kReachPolicies
};

struct Range
{
    unsigned int uFirst;
    unsigned int uCount;
};

struct Goal
{
    char acName[kNameSize];
    bool bGalactic;
    unsigned int uFlags;
    unsigned int uCategory;
    unsigned int uReach;
    double dTimeLimit;
    double dDelayTolerance;
    double dTracking;
    double dFailureAdjust;
    double dActivationTracking;
    double dActivationFailureAdjust;
    Range kLike;
    Range kExclusions;
};

struct Entry
{
    unsigned int uGoal;
    unsigned int uEquation;
};

struct Set
{
    char acName[kNameSize];
    Range kEntries;
};

struct Switch
{
    unsigned long long uGoalCategories;
    unsigned long long uPlanCategories;
    Range kGoals;
    Range kPlanGoals;
    Range kPlans;
};

struct Template
{
    char acName[kNameSize];
    bool bRejected;
    int iPriority;
    unsigned int uTrigger;
    unsigned int uUntrigger;
    unsigned int auBudget[kMaxCategories];
    unsigned long long uAllowances;
    double adAllowance[kMaxCategories];
    Switch kOn;
    Switch kOff;
};

struct Row
{
    char acName[kNameSize];
    double dContrast;
    double dBuildTime;
    double dGoalSleep;
    double dCredits;
};

struct PlayerType
{
    char acName[kNameSize];
    char acFreeStore[kNameSize];
    int iExtension;
    Range kSets;
    Range kTemplates;
    unsigned int auRows[kLevels];
};

struct Team
{
    int iMin;
    int iMax;
    int iPercent;
    bool bPercent;
    Range kTypes;
};

struct Force
{
    char acName[kNameSize];
    bool bEscort;
    bool bRequired;
    bool bDenyHeroes;
    bool bDenySpecialWeapons;
    bool bUniqueStage;
    bool bMatchingStage;
    int iMinSize;
    float fMinForce;
    Range kTeams;
};

struct Plan
{
    char acName[kNameSize];
    Range kGoals;
    Range kForces;
    bool bIgnoreTarget;
    bool bMagic;
    bool bFreeStoreUnits;
    bool bEngagedUnits;
    bool bHeroes;
    bool bSpecialWeapons;
    float fFailureAdjust;
    float fMinContrast;
    float fMaxContrast;
    float fAdditionalCost;
    float fMinimumCost;
    GalacticAutoResolve::Mask auRequired[kMaxRequired];
    unsigned int uRequired;
};

struct ForceText
{
    const char* pcName;
    const char* const* ppcEntries;
    unsigned int uEntries;
};

struct PlanText
{
    const char* pcName;
    const char* pcCategory;
    const ForceText* pForces;
    unsigned int uForces;
    const char* const* ppcRequired;
    unsigned int uRequired;
    bool bIgnoreTarget;
    bool bMagic;
    bool bFreeStoreUnits;
    bool bEngagedUnits;
    double dFailureAdjust;
    double dMinContrast;
    double dMaxContrast;
    double dAdditionalCost;
    double dMinimumCost;
};

bool Begin(const FocCampaign::Start& kStart);
void End();
unsigned int AiPlayers();
unsigned int TypeOf(int iPlayer);
bool Plays(int iPlayer);
bool HumanSeat(int iPlayer);
bool Is_AI_Player(int iPlayer);
void SeatForTests(int iPlayer, const char* pcType);
unsigned int PlayerTypes();
const PlayerType& PlayerTypeAt(unsigned int uType);
unsigned int Goals();
const Goal& GoalAt(unsigned int uGoal);
unsigned int FindGoal(const char* pcName);
unsigned int Sets();
const Set& SetAt(unsigned int uSet);
const Entry& EntryAt(unsigned int uEntry);
unsigned int Templates();
const Template& TemplateAt(unsigned int uTemplate);
unsigned int RefAt(unsigned int uRef);
const char* Text(unsigned int uText);
const Row& Get_Difficulty_Adjustment(int iPlayer);
unsigned int Category(const char* pcName);
double ReservationSeconds();
bool AddPlan(const PlanText& kText);
bool OrderPlans();
unsigned int Plans();
const Plan& PlanAt(unsigned int uPlan);
const Force& ForceAt(unsigned int uForce);
const Team& TeamAt(unsigned int uTeam);
}
