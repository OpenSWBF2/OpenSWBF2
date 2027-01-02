#pragma once

#include "EawFL/GalacticAiGoals.h"

namespace GalacticAiSelect
{
const unsigned int kMaxSlots = 256;
const unsigned int kMaxProposals = 1024;
const unsigned int kMaxEntries = 8192;
const unsigned int kMaxProducers = 32768;
const unsigned int kMaxBrought = 8192;
const unsigned int kMaxPlaces = 1024;
const unsigned int kNoGoal = 0;
const int kNoPool = 0;
const float kLevelWeight = 1.0f;

struct Hold
{
    unsigned int uReserved;
    unsigned int uAssigned;
    unsigned int uForce;
    int iPool;
};

struct Peaks
{
    unsigned int uSlots;
    unsigned int uProposals;
    unsigned int uEntries;
    unsigned int uProducers;
    unsigned int uBrought;
    unsigned int uPlaces;
};

bool Begin();
void End();
bool Select(const GalacticAiGoals::Goal& kGoal, bool bInitial, GalacticAi::Estimate* pOut);
bool Holds(const GalacticAiGoals::Goal& kGoal);
float Get_Linear_Build_Time(const GalacticAiGoals::Goal& kGoal);
FocDatabase::Object StationProposal(FocDatabase::Object uType, int iTarget);
bool Structure(FocDatabase::Object uType);
bool Company(FocDatabase::Object uType);
bool Ordinary(FocDatabase::Object uType);
float PlainPrice(FocDatabase::Object uType);
bool CanJump(FocDatabase::Object uType);
float JumpSpeed(FocDatabase::Object uType, int iPlayer);
float Distance(unsigned int uFrom, unsigned int uTo);
bool Free(int iPlayer, unsigned int uObject);
const Hold& HoldOf(unsigned int uObject);
void Ignore_Reservations(unsigned int uGoal);
void Release_Single_Free_Store_Unit(unsigned int uObject);
bool Test_Free_Store_Units(const GalacticAiGoals::Goal& kGoal);
void Reserve(int iPlayer, unsigned int uGoal, GalacticAi::Estimate& kEstimate);
void Remove_Potential_Queue_Item(unsigned int uPlanet, GalacticProduction::Domain eDomain, FocDatabase::Object uType,
                                 unsigned int uGoal);
void Assign(unsigned int uObject, unsigned int uGoal, unsigned int uForce);
void Release(unsigned int uObject);
bool Admit(int iPlayer, unsigned int uObject);
bool Pooled(int iPlayer, unsigned int uObject);
void ReleaseGoal(unsigned int uGoal);
void Register_Unit_Survival(int iPlayer, FocDatabase::Object uType, bool bSurvived);
float Get_Survival_Rate(int iPlayer, FocDatabase::Object uType);
const Peaks& GetPeaks();
}
