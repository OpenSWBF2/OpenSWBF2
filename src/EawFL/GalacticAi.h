#pragma once

#include "EawFL/FocCampaign.h"
#include "EawFL/GalacticProduction.h"

namespace GalacticAi
{
enum Answer
{
    kAnswerFailed,
    kAnswerDone,
    kAnswerLater
};

struct Unit
{
    FocDatabase::Object uType;
    unsigned int uForce;
    int iObject;
    unsigned int uPick;
};

const unsigned int kMaxUnits = 64;
const unsigned int kNoForce = 0xFFFFFFFFu;
const unsigned int kMaxStages = 16;
const unsigned int kNoStage = 0xFFFFFFFFu;

struct Estimate
{
    float fCost;
    float fSeconds;
    float fLinear;
    unsigned int uUnits;
    Unit akUnits[kMaxUnits];
    unsigned int auStages[kMaxStages];
};

typedef bool (*EstimateFn)(unsigned int uGoal, Estimate* pOut);

struct Hooks
{
    Answer (*pfnStartPlan)(unsigned int uGoal);
    void (*pfnPumpPlan)(unsigned int uGoal);
    void (*pfnClosePlan)(unsigned int uGoal);
    void (*pfnSignal)(unsigned int uGoal, unsigned int uForce, unsigned int uEvent, unsigned int uType);
    void (*pfnFreeStoreAdded)(int iPlayer, unsigned int uObject);
    void (*pfnFreeStoreMain)(int iPlayer);
    Answer (*pfnEvaluate)(const char* pcModule, int iPlayer, int iTarget, const char* pcParameter, double* pdOut);
    bool (*pfnOpen)();
};

void SetHooks(const Hooks* pHooks);
bool Load(const FocCampaign::Start* pStart);
void End();
bool Active();
bool Open();
const Hooks* ActiveHooks();
void SetEstimate(EstimateFn pfnEstimate);
bool EstimateGoal(unsigned int uGoal, Estimate* pOut);
void Service();
void Fiscal(int iPlayer, float fIncome, float fSeconds);
void Windfall(int iPlayer, float fAmount);
void Produced(GalacticProduction::Event eEvent, const GalacticProduction::Entry& kEntry, unsigned int uObject);
bool Bill(const GalacticProduction::Entry& kEntry, float fDue, float* pfPay);
void ServicePlanet(unsigned int uPlanet);
Answer Evaluate(const char* pcModule, int iPlayer, int iTarget, const char* pcParameter, double* pdOut);
}
