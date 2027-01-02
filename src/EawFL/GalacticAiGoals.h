#pragma once

#include "EawFL/GalacticAi.h"

namespace GalacticAiGoals
{
const unsigned int kMaxGoals = 512;
const unsigned int kMaxOutcomes = 1024;

struct Goal
{
    unsigned int uSerial;
    int iPlayer;
    unsigned int uGoal;
    unsigned int uEquation;
    int iTarget;
    unsigned int uCategory;
    unsigned int uPlan;
    float fDesire;
    GalacticAi::Estimate kEstimate;
    bool bActive;
    bool bRunning;
    bool bRemovable;
    bool bTestContrast;
    bool bExited;
    bool bPurged;
    bool bResult;
    bool bFinished;
    bool bExcludes;
    bool bNoUnits;
    bool bSelected;
    unsigned int uProposed;
};

struct Turn
{
    unsigned int uFunctions;
    unsigned int uTargets;
    unsigned int uPerFrame;
    unsigned int uNontrivial;
    unsigned int uVisits;
    unsigned int uCounted;
    unsigned int uPasses;
    int iSleep;
};

struct Setting
{
    bool bOn;
    int iPriority;
};

bool Begin();
void End();
void Start(int iPlayer);
bool ServiceGoals(int iPlayer);
bool ServicePlans(int iPlayer);
void ServiceTemplates(int iPlayer);
void ServiceLearning(int iPlayer);
const Goal* Find(unsigned int uSerial);
unsigned int Active(int iPlayer);
const Goal& ActiveAt(int iPlayer, unsigned int uIndex);
unsigned int ActiveIn(int iPlayer, unsigned long long uCategory);
const Turn& TurnOf(int iPlayer);
const Setting& GoalSetting(int iPlayer, unsigned int uGoal);
const Setting& PlanSetting(int iPlayer, unsigned int uPlan);
unsigned int PlanFailures(int iPlayer, unsigned int uPlan, int iTarget);
unsigned int Outcomes(int iPlayer);
void BlockProposals(int iPlayer, bool bBlock);
bool SetRemovable(unsigned int uSerial, bool bRemovable);
bool Set_Test_Target_Contrast(unsigned int uSerial, bool bTest);
void Remove_Unit(unsigned int uSerial, int iObject, unsigned int uObjectSerial);
bool Exit(unsigned int uSerial, bool bResult);
void Purge(int iPlayer, unsigned int uKeep);
bool GiveBonus(int iPlayer, unsigned int uGoal, int iTarget, float fBonus);
bool Matches(int iPlayer, unsigned int uFlags, int iTarget);
}
