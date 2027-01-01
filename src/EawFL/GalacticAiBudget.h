#pragma once

#include "EawFL/GalacticAiData.h"

namespace GalacticAiBudget
{
const unsigned int kMaxRows = 512;
const float kMaxAmount = 1.0e18f;

struct Category
{
    bool bExists;
    unsigned int uEquation;
    int iPriority;
    float fAllowance;
    int iAllowancePriority;
    float fCash;
    float fAvailableCash;
    float fIncome;
    float fAvailableIncome;
    float fShare;
    float fPreviousShare;
};

struct Row
{
    unsigned int uGoal;
    unsigned int uCategory;
    float fCost;
    float fUnallocated;
    float fMarked;
    float fAccumulated;
    float fCapital;
    float fReservedIncome;
    float fRemaining;
    bool bReassessed;
};

struct Request
{
    unsigned int uGoal;
    unsigned int uCategory;
    float fCost;
    float fSeconds;
    float fLimit;
    bool bRunning;
};

struct Account
{
    Category akCategories[GalacticAiData::kMaxCategories];
    Row akRows[kMaxRows];
    unsigned int uRows;
    float fDead;
    float fInterval;
    float fServiceIncome;
    bool bChanged;
    bool bReady;
    bool bFull;
};

bool Begin();
void End();
const Account& AccountOf(int iPlayer);
const Row* RowOf(int iPlayer, unsigned int uGoal);
void SetEquation(int iPlayer, unsigned int uCategory, unsigned int uEquation, int iPriority);
void SetAllowance(int iPlayer, unsigned int uCategory, float fAllowance, int iPriority);
void ClearEquations(int iPlayer);
void Initialize(int iPlayer);
void Maintain(int iPlayer);
unsigned int Order(int iPlayer, unsigned int* puOut);
bool Feasible(int iPlayer, const Request& kRequest, bool bActivation);
bool Reserve(int iPlayer, const Request& kRequest);
bool Mark(int iPlayer, unsigned int uGoal, float fAmount);
bool Spend(int iPlayer, unsigned int uGoal, float fAmount);
bool Allocate(int iPlayer, unsigned int uGoal, float fAmount);
bool Release(int iPlayer, unsigned int uGoal, float fAmount);
bool Remove(int iPlayer, unsigned int uGoal, float fSalvage);
bool Flush(int iPlayer, unsigned int uCategory);
float PurchaseWait(int iPlayer, unsigned int uGoal, float fAmount);
void Fiscal(int iPlayer, float fIncome, float fSeconds);
void Windfall(int iPlayer, float fAmount);
}
