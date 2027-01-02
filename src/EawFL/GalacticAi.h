#pragma once

#include "EawFL/FocCampaign.h"
#include "EawFL/GalacticAutoResolve.h"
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
    unsigned int uSerial;
    unsigned int uRow;
    unsigned int uSite;
};

const unsigned int kMaxUnits = 256;
const unsigned int kNoForce = 0xFFFFFFFFu;
const unsigned int kMaxStages = 16;
const unsigned int kMaxContrastRows = 2 * (GalacticAutoResolve::kMaxContrast + 1);
const unsigned int kNoStage = 0xFFFFFFFFu;
const unsigned int kNoSite = 0;

struct Estimate
{
    float fCost;
    float fSeconds;
    bool bReserved;
    unsigned int uUnits;
    Unit akUnits[kMaxUnits];
    unsigned int auStages[kMaxStages];
    bool abAttempted[2];
    double adBrought[kMaxContrastRows];
};

typedef bool (*EstimateFn)(unsigned int uGoal, Estimate* pOut);

struct Signal
{
    unsigned int uGoal;
    unsigned int uForce;
    unsigned int uEvent;
    unsigned int uType;
    int iFrom;
    int iTo;
};

const unsigned int kMaxSignals = 1024;

struct Hooks
{
    Answer (*pfnStartPlan)(unsigned int uGoal);
    void (*pfnPumpPlan)(unsigned int uGoal);
    void (*pfnClosePlan)(unsigned int uGoal);
    void (*pfnFreeStoreAdded)(int iPlayer, unsigned int uObject);
    void (*pfnFreeStoreMain)(int iPlayer);
    Answer (*pfnEvaluate)(const char* pcModule, int iPlayer, int iTarget, const char* pcParameter, double* pdOut);
    bool (*pfnOpen)();
    bool (*pfnTell)(const Signal& kSignal);
};

void SetHooks(const Hooks* pHooks);
bool Load(const FocCampaign::Start* pStart);
void End();
bool Active();
bool Open();
const Hooks* ActiveHooks();
void SetEstimate(EstimateFn pfnEstimate);
bool EstimateGoal(unsigned int uGoal, Estimate* pOut);
void Tell(const Signal& kSignal);
void Deliver();
void TargetChanged(unsigned int uPlanet, unsigned int uEvent, int iFrom, int iTo);
void Service();
void Fiscal(int iPlayer, float fIncome, float fSeconds);
void Windfall(int iPlayer, float fAmount);
void Produced(GalacticProduction::Event eEvent, const GalacticProduction::Entry& kEntry, unsigned int uObject);
bool Bill(const GalacticProduction::Entry& kEntry, float fDue, float* pfPay);
void ServicePlanet(unsigned int uPlanet);
Answer Evaluate(const char* pcModule, int iPlayer, int iTarget, const char* pcParameter, double* pdOut);
}
