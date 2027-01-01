#include "EawFL/GalacticAiBudget.h"

#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiEquations.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/JsMath.h"

using namespace GalacticAiBudget;
using JsMath::Fround;

namespace
{
const unsigned int kCategories = GalacticAiData::kMaxCategories;
const unsigned int kNone = GalacticAiData::kNone;
const float kLeastBanked = 0.0001f;

Account* spAccounts;

float Positive(float f)
{
    return f > 0.0f ? f : 0.0f;
}

bool Valid(float f)
{
    return f >= 0.0f && f <= kMaxAmount;
}

bool Signed(float f)
{
    return f >= -kMaxAmount && f <= kMaxAmount;
}

Account* Of(int iPlayer)
{
    return spAccounts && iPlayer >= 0 && iPlayer < (int)FocCampaign::kMaxPlayers ? spAccounts + iPlayer : 0;
}

Row* Find(Account& kAccount, unsigned int uGoal)
{
    for (unsigned int i = 0; i < kAccount.uRows; ++i)
    {
        if (kAccount.akRows[i].uGoal == uGoal)
        {
            return &kAccount.akRows[i];
        }
    }
    return 0;
}

Row* FindRow(int iPlayer, unsigned int uGoal)
{
    Account* const pAccount = Of(iPlayer);
    return pAccount ? Find(*pAccount, uGoal) : 0;
}

Category* Open(int iPlayer, unsigned int uCategory, int iPriority, bool bEquation)
{
    Account* const pAccount = Of(iPlayer);
    if (!pAccount || uCategory >= kCategories)
    {
        return 0;
    }
    pAccount->bChanged = true;
    Category& kCategory = pAccount->akCategories[uCategory];
    if (!kCategory.bExists)
    {
        kCategory.bExists = true;
        kCategory.uEquation = kNone;
        kCategory.iPriority = bEquation ? iPriority : 1;
        kCategory.iAllowancePriority = bEquation ? 1 : iPriority;
        return &kCategory;
    }
    int& iStored = bEquation ? kCategory.iPriority : kCategory.iAllowancePriority;
    if (iPriority < iStored)
    {
        return 0;
    }
    iStored = iPriority;
    return &kCategory;
}

void Shares(Account& kAccount, int iPlayer)
{
    float fSum = 0.0f;
    unsigned int uCount = 0;
    for (Category& kCategory : kAccount.akCategories)
    {
        if (!kCategory.bExists)
        {
            continue;
        }
        ++uCount;
        if (kCategory.uEquation == kNone)
        {
            kCategory.fShare = 0.0f;
            continue;
        }
        const GalacticAiEquations::Value kValue = GalacticAiEquations::Evaluate(kCategory.uEquation, iPlayer, -1);
        const float fWeight = Fround(kValue.dValue);
        if (kValue.eAnswer == GalacticAi::kAnswerDone && JsMath::Finite(fWeight))
        {
            kCategory.fShare = std::min(Positive(fWeight), kMaxAmount);
        }
        fSum += kCategory.fShare;
    }
    for (Category& kCategory : kAccount.akCategories)
    {
        if (kCategory.bExists)
        {
            kCategory.fShare = fSum > 0.0f ? kCategory.fShare / fSum : 1.0f / (float)uCount;
        }
    }
}

float HeldCost(const Row& kRow, const Request& kRequest)
{
    const float fCost = std::max(kRow.fCost, kRow.fMarked);
    return fCost + Positive(kRequest.bRunning ? kRow.fUnallocated : kRequest.fCost);
}

void Consume(Row& kRow, float fAmount)
{
    const float fSaved = std::min(kRow.fAccumulated, fAmount);
    kRow.fAccumulated -= fSaved;
    kRow.fCapital = Positive(kRow.fCapital - (fAmount - fSaved));
}
}

bool GalacticAiBudget::Begin()
{
    End();
    const size_t uSize = sizeof(Account) * FocCampaign::kMaxPlayers;
    spAccounts = (Account*)EawAlloc(uSize);
    if (spAccounts)
    {
        memset(spAccounts, 0, uSize);
    }
    return spAccounts != 0;
}

void GalacticAiBudget::End()
{
    EawFree(spAccounts);
    spAccounts = 0;
}

const Account& GalacticAiBudget::AccountOf(int iPlayer)
{
    return spAccounts[iPlayer];
}

const Row* GalacticAiBudget::RowOf(int iPlayer, unsigned int uGoal)
{
    return FindRow(iPlayer, uGoal);
}

void GalacticAiBudget::SetEquation(int iPlayer, unsigned int uCategory, unsigned int uEquation, int iPriority)
{
    Category* const pCategory = Open(iPlayer, uCategory, iPriority, true);
    if (pCategory)
    {
        pCategory->uEquation = uEquation;
    }
}

void GalacticAiBudget::SetAllowance(int iPlayer, unsigned int uCategory, float fAllowance, int iPriority)
{
    Category* const pCategory = Signed(fAllowance) ? Open(iPlayer, uCategory, iPriority, false) : 0;
    if (pCategory)
    {
        pCategory->fAllowance = fAllowance;
    }
}

void GalacticAiBudget::ClearEquations(int iPlayer)
{
    Account* const pAccount = Of(iPlayer);
    for (unsigned int i = 0; pAccount && i < kCategories; ++i)
    {
        pAccount->akCategories[i].uEquation = kNone;
        pAccount->akCategories[i].iPriority = 1;
        pAccount->bChanged = true;
    }
}

void GalacticAiBudget::Initialize(int iPlayer)
{
    Account* const pAccount = Of(iPlayer);
    if (!pAccount)
    {
        return;
    }
    Shares(*pAccount, iPlayer);
    const float fCredits = GalacticSim::Player((unsigned int)iPlayer).fCredits;
    for (Category& kCategory : pAccount->akCategories)
    {
        kCategory.fCash = kCategory.fAvailableCash = fCredits * kCategory.fShare;
        kCategory.fPreviousShare = kCategory.fShare;
    }
    pAccount->bChanged = false;
    pAccount->bReady = true;
}

void GalacticAiBudget::Maintain(int iPlayer)
{
    Account* const pAccount = Of(iPlayer);
    if (!pAccount)
    {
        return;
    }
    Shares(*pAccount, iPlayer);
    for (Category& kCategory : pAccount->akCategories)
    {
        kCategory.fAvailableCash = kCategory.fCash;
        kCategory.fAvailableIncome = kCategory.fIncome;
    }
    for (unsigned int i = 0; i < pAccount->uRows; ++i)
    {
        Row& kRow = pAccount->akRows[i];
        pAccount->akCategories[kRow.uCategory].fAvailableCash -= kRow.fAccumulated;
        kRow.fCapital = 0.0f;
        kRow.fReservedIncome = 0.0f;
        kRow.bReassessed = false;
    }
}

unsigned int GalacticAiBudget::Order(int iPlayer, unsigned int* puOut)
{
    const Account* const pAccount = Of(iPlayer);
    unsigned int uCount = 0;
    for (unsigned int i = 0; pAccount && i < kCategories; ++i)
    {
        if (pAccount->akCategories[i].bExists)
        {
            puOut[uCount++] = i;
        }
    }
    std::stable_sort(puOut, puOut + uCount, [pAccount](unsigned int uA, unsigned int uB) {
        return pAccount->akCategories[uA].fShare > pAccount->akCategories[uB].fShare;
    });
    return uCount;
}

bool GalacticAiBudget::Feasible(int iPlayer, const Request& kRequest, bool bActivation)
{
    Account* const pAccount = Of(iPlayer);
    if (!pAccount || kRequest.uCategory >= kCategories || !pAccount->akCategories[kRequest.uCategory].bExists ||
        !Valid(kRequest.fCost) || !Valid(kRequest.fSeconds))
    {
        return false;
    }
    const Category& kCategory = pAccount->akCategories[kRequest.uCategory];
    const Row* const pRow = Find(*pAccount, kRequest.uGoal);
    float fCost = kRequest.fCost;
    float fHorizon = kRequest.fLimit == -1.0f ? kRequest.fSeconds : std::min(kRequest.fSeconds, kRequest.fLimit);
    if (pRow)
    {
        fCost = Positive(HeldCost(*pRow, kRequest) - pRow->fAccumulated);
        fHorizon = pRow->fRemaining;
    }
    fHorizon = std::max(fHorizon, pAccount->fInterval);
    const float fCash = bActivation ? kCategory.fAvailableCash : kCategory.fCash;
    const float fIncome = bActivation ? kCategory.fAvailableIncome : kCategory.fIncome;
    return fCost <= Positive(fCash + fIncome * fHorizon);
}

bool GalacticAiBudget::Reserve(int iPlayer, const Request& kRequest)
{
    Account* const pAccount = Of(iPlayer);
    Row* pRow = pAccount ? Find(*pAccount, kRequest.uGoal) : 0;
    if (pRow && pRow->bReassessed)
    {
        return true;
    }
    if (!Feasible(iPlayer, kRequest, true))
    {
        return false;
    }
    if (!pRow)
    {
        if (pAccount->uRows >= kMaxRows)
        {
            if (!pAccount->bFull)
            {
                EawLog("galactic ai: the budget of %s is full at %u goals", GalacticSim::PlayerName(iPlayer), kMaxRows);
                pAccount->bFull = true;
            }
            return false;
        }
        pRow = &pAccount->akRows[pAccount->uRows++];
        memset(pRow, 0, sizeof(*pRow));
        pRow->uGoal = kRequest.uGoal;
        pRow->uCategory = kRequest.uCategory;
        pRow->fRemaining =
            Positive(kRequest.fLimit == -1.0f ? kRequest.fSeconds : std::min(kRequest.fSeconds, kRequest.fLimit));
    }
    Row& kRow = *pRow;
    Category& kCategory = pAccount->akCategories[kRow.uCategory];
    if (!kRequest.bRunning)
    {
        kRow.fUnallocated = kRequest.fCost;
    }
    kRow.fCost = std::max(kRow.fCost, kRow.fMarked);
    const float fHeld = HeldCost(kRow, kRequest);
    if (kRow.fAccumulated > fHeld)
    {
        kCategory.fAvailableCash += kRow.fAccumulated - fHeld;
        kRow.fAccumulated = fHeld;
    }
    const float fNeeded = Positive(fHeld - kRow.fAccumulated);
    const float fSeconds = kRow.fRemaining > 0.0f ? kRow.fRemaining : pAccount->fInterval;
    kRow.fCapital = std::min(Positive(kCategory.fAvailableCash), fNeeded);
    const float fRest = fNeeded - kRow.fCapital;
    kRow.fReservedIncome = fRest > 0.0f && fSeconds > 0.0f ? fRest / fSeconds : 0.0f;
    if (kRow.fReservedIncome > Positive(kCategory.fAvailableIncome))
    {
        kRow.fReservedIncome = Positive(kCategory.fAvailableIncome);
        kRow.fCapital = Positive(fNeeded - kRow.fReservedIncome * fSeconds);
    }
    kCategory.fAvailableCash -= kRow.fCapital;
    kCategory.fAvailableIncome -= kRow.fReservedIncome;
    kRow.bReassessed = true;
    return true;
}

bool GalacticAiBudget::Mark(int iPlayer, unsigned int uGoal, float fAmount)
{
    Row* const pRow = Valid(fAmount) ? FindRow(iPlayer, uGoal) : 0;
    if (pRow)
    {
        pRow->fMarked += fAmount;
    }
    return pRow != 0;
}

bool GalacticAiBudget::Spend(int iPlayer, unsigned int uGoal, float fAmount)
{
    Account* const pAccount = Of(iPlayer);
    if (!pAccount || !Valid(fAmount))
    {
        return false;
    }
    Row* const pRow = Find(*pAccount, uGoal);
    if (!pRow)
    {
        pAccount->fDead = Positive(pAccount->fDead - fAmount);
        return true;
    }
    pAccount->akCategories[pRow->uCategory].fCash -= fAmount;
    pRow->fMarked = Positive(pRow->fMarked - fAmount);
    pRow->fCost = Positive(pRow->fCost - fAmount);
    Consume(*pRow, fAmount);
    return true;
}

bool GalacticAiBudget::Allocate(int iPlayer, unsigned int uGoal, float fAmount)
{
    Row* const pRow = Valid(fAmount) ? FindRow(iPlayer, uGoal) : 0;
    if (pRow)
    {
        pRow->fUnallocated -= fAmount;
        pRow->fCost += fAmount;
    }
    return pRow != 0;
}

bool GalacticAiBudget::Release(int iPlayer, unsigned int uGoal, float fAmount)
{
    Row* const pRow = Valid(fAmount) ? FindRow(iPlayer, uGoal) : 0;
    if (pRow)
    {
        pRow->fCost -= std::min(pRow->fCost, fAmount);
    }
    return pRow != 0;
}

bool GalacticAiBudget::Remove(int iPlayer, unsigned int uGoal, float fSalvage)
{
    Account* const pAccount = Of(iPlayer);
    Row* const pRow = pAccount ? Find(*pAccount, uGoal) : 0;
    if (!pRow)
    {
        return false;
    }
    const float fHeld = pRow->fCapital + pRow->fAccumulated;
    const float fKept = std::min(Valid(fSalvage) ? fSalvage : 0.0f, fHeld);
    Category& kCategory = pAccount->akCategories[pRow->uCategory];
    kCategory.fAvailableCash += fHeld - fKept;
    kCategory.fCash -= fKept;
    kCategory.fAvailableIncome += pRow->fReservedIncome;
    pAccount->fDead += fKept;
    const unsigned int uRow = (unsigned int)(pRow - pAccount->akRows);
    --pAccount->uRows;
    memmove(pRow, pRow + 1, (pAccount->uRows - uRow) * sizeof(Row));
    return true;
}

bool GalacticAiBudget::Flush(int iPlayer, unsigned int uCategory)
{
    Account* const pAccount = Of(iPlayer);
    if (!pAccount || uCategory >= kCategories || !pAccount->akCategories[uCategory].bExists)
    {
        return false;
    }
    pAccount->akCategories[uCategory].fAvailableCash = 0.0f;
    return true;
}

float GalacticAiBudget::PurchaseWait(int iPlayer, unsigned int uGoal, float fAmount)
{
    const Row* const pRow = Valid(fAmount) ? FindRow(iPlayer, uGoal) : 0;
    if (!pRow)
    {
        return -1.0f;
    }
    const float fHeld = pRow->fCapital + pRow->fAccumulated;
    const float fShortage = fAmount + pRow->fMarked - std::min(fHeld, pRow->fCost);
    if (JsMath::Trunc(fShortage) < 1.0)
    {
        return 0.0f;
    }
    float fRate = std::max(pRow->fCost - fHeld, fShortage);
    if (pRow->fRemaining > 0.0f)
    {
        fRate /= pRow->fRemaining;
    }
    return fShortage / fRate;
}

void GalacticAiBudget::Fiscal(int iPlayer, float fIncome, float fSeconds)
{
    Account* const pAccount = Of(iPlayer);
    if (!pAccount || !pAccount->bReady || !(fSeconds > 0.0f) || !Signed(fIncome))
    {
        return;
    }
    Account& kAccount = *pAccount;
    kAccount.fInterval = fSeconds;
    kAccount.fServiceIncome = fIncome / fSeconds;
    float fTotal = kAccount.fDead;
    for (unsigned int c = 0; c < kCategories; ++c)
    {
        Category& kCategory = kAccount.akCategories[c];
        const float fFunding = fIncome * kCategory.fPreviousShare;
        kCategory.fCash = kCategory.fAvailableCash;
        for (unsigned int i = 0; i < kAccount.uRows; ++i)
        {
            Row& kRow = kAccount.akRows[i];
            if (kRow.uCategory != c)
            {
                continue;
            }
            const float fGross =
                kCategory.fIncome > 0.0f ? fFunding * (kRow.fReservedIncome / kCategory.fIncome) : 0.0f;
            const float fOpen = Positive(kRow.fUnallocated);
            float fBanked = Positive(kRow.fRemaining > 0.0f ? fOpen / kRow.fRemaining * fSeconds - fGross
                                                           : fGross - fOpen);
            fBanked = fBanked > 0.0f ? std::max(fBanked, kLeastBanked) : 0.0f;
            kRow.fAccumulated += fBanked;
            kRow.fCost = std::max(kRow.fCost, kRow.fMarked);
            kCategory.fCash += fGross - fBanked + (kRow.fAccumulated + kRow.fCapital);
            kRow.fRemaining = Positive(kRow.fRemaining - fSeconds);
        }
        fTotal += kCategory.fCash;
        kCategory.fIncome = fFunding / fSeconds;
        kCategory.fPreviousShare = kCategory.fShare;
    }
    const float fRest = GalacticSim::Player((unsigned int)iPlayer).fCredits - fTotal;
    for (Category& kCategory : kAccount.akCategories)
    {
        kCategory.fCash = (kAccount.bChanged ? fTotal * kCategory.fShare : kCategory.fCash) + fRest * kCategory.fShare;
    }
    kAccount.bChanged = false;
}

void GalacticAiBudget::Windfall(int iPlayer, float fAmount)
{
    Account* const pAccount = Of(iPlayer);
    for (unsigned int i = 0; pAccount && pAccount->bReady && Signed(fAmount) && i < kCategories; ++i)
    {
        pAccount->akCategories[i].fCash += fAmount * pAccount->akCategories[i].fShare;
    }
}
