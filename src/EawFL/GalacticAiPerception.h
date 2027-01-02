#pragma once

#include "EawFL/FocCampaign.h"
#include "EawFL/GalacticProduction.h"

namespace GalacticAiPerception
{
const unsigned int kNotReady = 0xFFFFFFFFu;
const unsigned int kAllCategories = 0xFFFFFFFFu;
const unsigned int kMaxTypes = 128;
const unsigned int kMaxFactions = 16;

enum Given
{
    kGivenCount = 1,
    kGivenLevel = 2,
    kGivenDifficulty = 4,
    kGivenAttenuator = 8,
    kGivenComplete = 16,
    kGivenCategory = 32
};

struct Params
{
    const FocDatabase::Object* puTypes;
    unsigned int uTypes;
    const FocDatabase::Object* puFactions;
    unsigned int uFactions;
    unsigned int uGiven;
    unsigned int uCategories;
    double dCategory;
    double dCount;
    double dLevel;
    double dDifficulty;
    double dAttenuator;
    double dComplete;
    const char* pcString;
};

struct Neighbour
{
    unsigned int uPlanet;
    float fDistance;
    bool bRoute;
};

struct Budget
{
    float fIncome;
    float fResources;
};

struct Task
{
    bool bFinished;
    bool bGoal;
    float fCostToCompletion;
    float fSpendable;
    float fBudgetSeconds;
};

struct Sources
{
    void (*pfnBudget)(int iPlayer, unsigned int uCategory, Budget* pOut);
    bool (*pfnTask)(int iPlayer, unsigned int uPlanet, const GalacticProduction::Entry& kEntry, Task* pOut);
    unsigned int (*pfnGoals)(int iPlayer, unsigned long long uCategory);
};

bool Begin(const FocCampaign::Start& kStart);
void End();
void SetSources(const Sources* pSources);
unsigned int Work();
unsigned int Neighbours(unsigned int uPlanet, const Neighbour** ppOut);
unsigned int Find(const char* pcToken);
void Mark(int iPlayer, unsigned int uTarget, double dValue);
double Markup(int iPlayer, unsigned int uTarget);
void ConflictEnded(unsigned int uPlanet, bool bGround);
bool Read(unsigned int uToken, unsigned int uParams, const Params& kParams, int iPlayer, int iTarget, double* pdOut);
}
