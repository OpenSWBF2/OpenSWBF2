#pragma once

#include "EawFL/FocDatabase.h"
#include "EawFL/GalacticTypes.h"

namespace GalacticCorruption
{
using GalacticTypes::kBlackMarket;
using GalacticTypes::kBondedCitizens;
using GalacticTypes::kBribery;
using GalacticTypes::kCorruptMilitia;
using GalacticTypes::kIntimidation;
using GalacticTypes::kKidnapping;
using GalacticTypes::kPiracy;
const int kNone = GalacticTypes::kNoCorruption;
const int kRacketeering = GalacticTypes::kDefaultCorruption;
const int kTypes = GalacticTypes::kCorruptionTypes;
const unsigned int kSlots = 3;
const unsigned int kMaxChanges = 1024;
const unsigned int kNoActor = 0xFFFFFFFFu;
const unsigned int kMaxRequired = 8;
const unsigned int kMaxExecutions = 256;

enum Cause
{
    kCauseSeed,
    kCauseTransition,
    kCauseDestroyed
};

enum Mode
{
    kModeNone,
    kModeLand,
    kModeSpace
};

struct TypeData
{
    const char* pcName;
    float fIncome;
};

struct Slot
{
    int iType;
    int iMission;
    float fCost;
    unsigned int uUnits;
    unsigned int uMissions;
    float fBonus;
    FocDatabase::Object uTactical;
    FocDatabase::Object uUnlock;
    float fUnlockCost;
    unsigned int uMode;
    FocDatabase::Object auUnits[kMaxRequired];
    unsigned int uUnitTypes;
    FocDatabase::Object auPlanets[kMaxRequired];
    unsigned int uPlanetTypes;
};

struct Site
{
    int iCurrent;
    int iTarget;
    bool bIncreasing;
    bool bDecreasing;
    unsigned int uStart;
    unsigned int uEnd;
    unsigned int uLastChange;
    float fPiracy;
    int iSiphonTo;
    FocDatabase::Object uSiphonType;
    float fSiphonFraction;
    unsigned int uSiphonEnd;
    float fSiphoned;
    float fRemovalCost;
    int iGrantTo;
    FocDatabase::Object uGrant;
    Slot akSlots[kSlots];
};

struct Change
{
    unsigned int uFrame;
    unsigned int uPlanet;
    int iOld;
    int iNew;
    unsigned int uCause;
    int iBeneficiary;
    float fReward;
    FocDatabase::Object uUnlock;
};

struct OfferRow
{
    unsigned int uSlot;
    int iType;
    float fPrice;
};

struct Offer
{
    bool bOpen;
    unsigned int uSerial;
    unsigned int uFrame;
    unsigned int uActor;
    unsigned int uActorSerial;
    FocDatabase::Object uActorType;
    unsigned int uPlanet;
    OfferRow akRows[kSlots];
    unsigned int uRows;
};

struct Check
{
    bool bCredits;
    bool bMissionShown;
    bool bMissions;
    unsigned int uHaveMissions;
    unsigned int uNeedMissions;
    bool bUnitShown;
    bool bUnits;
    unsigned int uHaveUnits;
    unsigned int uNeedUnits;
    FocDatabase::Object uUnitIcon;
    bool bPlanetShown;
    bool bPlanets;
    FocDatabase::Object uPlanetType;
    bool bEnabled;
    const char* pcReason;
};

struct Execution
{
    unsigned int uFrame;
    int iPlayer;
    unsigned int uActor;
    FocDatabase::Object uActorType;
    unsigned int uPlanet;
    bool bRemoval;
    int iChoice;
    int iType;
    float fPrice;
    float fCredits;
    unsigned int uConsumed;
    const char* pcResult;
};

bool Begin();
void End();
void Service();

int Current(unsigned int uPlanet);
int Target(unsigned int uPlanet);
bool Corrupted(unsigned int uPlanet);
bool Transitioning(unsigned int uPlanet);
float Progress(unsigned int uPlanet);
const Site* SiteOf(unsigned int uPlanet);

bool BeginCorruption(unsigned int uPlanet, int iType, float fSeconds);
bool BeginRemoval(unsigned int uPlanet, float fSeconds);
void Abort(unsigned int uPlanet);
void Ruin(unsigned int uPlanet);
void CaptureCorruption(unsigned int uPlanet, int iOldOwner, int iNewOwner);

bool Benefits(int iPlayer);
bool BuildUnlocked(int iPlayer, FocDatabase::Object uType);
FocDatabase::Object AutomaticUpgrade(unsigned int uPlanet, int iPlayer);
bool ConsumedAsPrerequisite(FocDatabase::Object uType);

void AddPiracy(unsigned int uPlanet, float fCredits);
float TakePiracy(unsigned int uPlanet);

int SiphonTo(unsigned int uPlanet);
void SetSiphon(unsigned int uPlanet, int iPlayer, unsigned int uActor, float fFraction, unsigned int uEnd);
void StoreSiphoned(unsigned int uPlanet, float fCredits);
void ClearSiphon(unsigned int uPlanet);

const TypeData& Type(int iType);
const char* TypeName(int iType);
const Slot* SlotOf(unsigned int uPlanet, unsigned int uSlot);

unsigned int Changes();
const Change& ChangeAt(unsigned int uIndex);
unsigned int Refused();
unsigned int UnlockCount(int iPlayer);
FocDatabase::Object UnlockAt(int iPlayer, unsigned int uIndex);

unsigned int Uses(int iPlayer, int iType);
bool Evaluate(int iPlayer, unsigned int uPlanet, const OfferRow& kRow, Check* pOut);
bool PrepareCorruption(int iSender, unsigned int uActor, unsigned int uPlanet);
bool ExecuteCorruption(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice);
bool ExecuteRemoval(int iSender, unsigned int uActor, unsigned int uPlanet);
const Offer* OfferOf(int iPlayer);
void CloseOffer(int iPlayer);
unsigned int Executions();
const Execution& ExecutionAt(unsigned int uIndex);
}
