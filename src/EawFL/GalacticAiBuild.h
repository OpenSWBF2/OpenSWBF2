#pragma once

#include "EawFL/GalacticAiGoals.h"
#include "EawFL/GalacticAiPerception.h"

namespace GalacticAiBuild
{
const unsigned int kMaxTasks = 1024;

struct Tally
{
    unsigned int uBought;
    unsigned int uFinished;
    unsigned int uFailed;
};

enum Event
{
    kProductionFailed,
    kNoUnitsRemaining,
    kSpaceConflictBegin,
    kSpaceConflictEnd,
    kGroundConflictBegin,
    kGroundConflictEnd,
    kUnitDestroyed,
    kFleetDestroyed,
    kTargetDestroyed,
    kTargetOwnerChanged,
    kEvents
};

enum State
{
    kListed,
    kLooking,
    kWaiting,
    kQueued,
    kBuilding,
    BUILD_STATE_WAIT_FOR_SYNC_MOVE,
    BUILD_STATE_SYNC_MOVE_COUNTDOWN,
    BUILD_STATE_PRE_PATH_SEPERATE,
    BUILD_STATE_PATHING_DEST,
    BUILD_STATE_WAIT_FOR_ALL,
    BUILD_STATE_READY_TO_MERGE,
    kDone,
    kFailed
};

struct Task
{
    unsigned int uSerial;
    unsigned int uGoal;
    unsigned int uForce;
    FocDatabase::Object uType;
    State eState;
    bool bListed;
    bool bJoined;
    bool bAllocated;
    bool bArrived;
    bool bSynchronized;
    bool bOffered;
    int iChosen;
    unsigned int uChosenSerial;
    int iChances;
    int iStage;
    int iPlanet;
    int iObject;
    unsigned int uObjectSerial;
    float fScore;
    unsigned int uUntil;
    unsigned int uOrder;
    unsigned int uEntered;
    unsigned int uEntry;
    unsigned int uMove;
    float fTravel;
    float fRemaining;
};

bool Begin();
void End();
const char* EventName(unsigned int uEvent);
void Losses();
void Retreated(unsigned int uFleet);
bool Open(const GalacticAiGoals::Goal& kGoal);
float Close(const GalacticAiGoals::Goal& kGoal);
float Estimate_Remaining_Build_Time(const GalacticAiGoals::Goal& kGoal);
float Get_Production_Seconds_Left(unsigned int uPlanet, GalacticProduction::Domain eDomain);
float Queue_Time(unsigned int uPlanet, GalacticProduction::Domain eDomain);
bool Produce(unsigned int uGoal, unsigned int uForce, int iStage, bool bSynchronized);
bool Conjure(unsigned int uGoal, unsigned int uForce, unsigned int uPlanet);
unsigned int Members(unsigned int uGoal, unsigned int uForce, unsigned int* puOut, unsigned int uMax,
                     bool bJoined = true);
int FleetOf(unsigned int uGoal, unsigned int uForce);
int Form_Units(unsigned int uGoal, unsigned int uForce);
GalacticAi::Answer Produced(unsigned int uGoal, unsigned int uForce);
unsigned int Tasks(int iPlayer);
const Tally& TallyOf(int iPlayer);
const Task& TaskAt(int iPlayer, unsigned int uIndex);
bool ReleaseUnit(unsigned int uObject);
void ReleaseForce(unsigned int uGoal, unsigned int uForce);
void Admit(int iPlayer);
bool InTransit(unsigned int uObject);
bool Safe(unsigned int uObject);
void LandIdle(int iPlayer);
bool Redeploy(int iPlayer, unsigned int uObject, unsigned int uPlanet);
void Service(int iPlayer);
void Tell(GalacticProduction::Event eEvent, const GalacticProduction::Entry& kEntry, unsigned int uObject);
bool Bill(const GalacticProduction::Entry& kEntry, float fDue, float* pfPay);
bool TaskOf(int iPlayer, unsigned int uPlanet, const GalacticProduction::Entry& kEntry,
            GalacticAiPerception::Task* pOut);
void ServicePlanet(int iPlayer, unsigned int uPlanet);
}
