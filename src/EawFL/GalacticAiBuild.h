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
    kNoUnitsRemaining
};

enum State
{
    kListed,
    kLooking,
    kWaiting,
    kQueued,
    kBuilding,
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
    int iChances;
    int iStage;
    int iPlanet;
    int iObject;
    float fScore;
    unsigned int uUntil;
    unsigned int uOrder;
    unsigned int uEntered;
    unsigned int uEntry;
};

bool Begin();
void End();
bool Open(const GalacticAiGoals::Goal& kGoal);
float Close(const GalacticAiGoals::Goal& kGoal);
bool Produce(unsigned int uGoal, unsigned int uForce, int iStage, bool bSynchronized);
bool Conjure(unsigned int uGoal, unsigned int uForce, unsigned int uPlanet);
unsigned int Members(unsigned int uGoal, unsigned int uForce, unsigned int* puOut, unsigned int uMax);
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
