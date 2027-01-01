#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "FocUiLog.h"
#include "FocUiMap.h"

#include "FocDialog.h"
#include "FocUiCard.h"
#include "FocUiScore.h"
#include "FocUiStory.h"
#include "GalacticMarkers.h"
#include "GalacticScene.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char* const kapcTabs[4] = { "IDC_DROID_LOG_RADIO", "IDC_DATA_CHART_RADIO", "IDC_TECH_TREE_RADIO",
                                  "IDC_SUMMARY_SCREEN_RADIO" };
const char* const kapcClose[2] = { "IDC_BUTTON_CLOSE", "IDC_BUTTON_EXIT" };

FocUiLog::Page sePage = FocUiLog::kLog;
bool sbOpen;
bool sbWasPaused;
int siDialog = -1;
bool sbSpace;
unsigned int suCategory;

const unsigned int kQueue = 64;
const unsigned int kArchive = 512;
const unsigned int kLine = 256;
const unsigned int kDate = 32;
const unsigned int kHintRgba = 0x00C15BFFu;
const unsigned int kPlainRgba = 0xFFFFFFFFu;
const unsigned int kWarningRgba = 0xFF1827FFu;
const unsigned int kControlRgba = 0x6DF7FFFFu;

struct Line
{
    wchar_t ac[kLine];
    unsigned int uLength;
    unsigned int uRgba;
    bool bUrgent;
};

struct Entry
{
    wchar_t acDate[kDate];
    Line kLine;
};

Line sakQueue[kQueue];
unsigned int suQueueHead;
unsigned int suQueued;
unsigned int suQueueRefused;
unsigned int suQueueTotal;
unsigned int suQueuePushed;
unsigned int suPopups;
unsigned int suArchiveTotal;
Entry sakArchive[kArchive];
unsigned int suArchiveHead;
unsigned int suArchived;
unsigned int suArchiveDropped;
unsigned int suArchiveRevision;
Line skPopup;
double sdDelay;
int siAlpha;
double sdCharSeconds = -1.0;
unsigned int suNoticeSeen;
bool sbBattlePrimed;
bool sbBattleSeen;
unsigned int suBattleSerial;
bool sbApproach;
unsigned int suApproachFrame;
unsigned int suQuietGoals;
const unsigned int kFirstHint = 90;
const double kMaxHintSeconds = 1.0e6;
unsigned int suHintInterval;
unsigned int suHintFrame;
unsigned int suHint;
bool sbHints = true;

void Append(wchar_t* pcOut, unsigned int* puLength, unsigned int uMax, const wchar_t* pc, unsigned int uLength)
{
    for (unsigned int i = 0; i < uLength && *puLength + 1 < uMax; ++i)
    {
        pcOut[(*puLength)++] = pc[i];
    }
    pcOut[*puLength] = 0;
}

unsigned int Widen(const char* pc, wchar_t* pcOut, unsigned int uMax)
{
    unsigned int u = 0;
    for (; pc && pc[u] && u + 1 < uMax; ++u)
    {
        pcOut[u] = (wchar_t)(unsigned char)pc[u];
    }
    pcOut[u] = 0;
    return u;
}

const wchar_t* Text(const char* pcKey, unsigned int* puLength)
{
    *puLength = 0;
    return pcKey && pcKey[0] ? FocText::Find(pcKey, puLength) : 0;
}

unsigned int DisplayName(FocDatabase::Object uObject, const char* pcFallback, wchar_t* pcOut, unsigned int uMax)
{
    char acKey[128];
    FocNumbers::Trim(uObject != FocDatabase::kNone ? FocDatabase::Get(uObject, "Text_ID") : "", acKey,
                     sizeof(acKey));
    unsigned int uLength = 0;
    const wchar_t* const pc = Text(acKey, &uLength);
    if (!pc || !uLength)
    {
        return Widen(pcFallback, pcOut, uMax);
    }
    unsigned int u = 0;
    pcOut[0] = 0;
    Append(pcOut, &u, uMax, pc, uLength);
    return u;
}

unsigned int PlanetName(unsigned int uPlanet, wchar_t* pcOut, unsigned int uMax)
{
    const FocDatabase::Object uType = GalacticSim::Planet(uPlanet).uType;
    return DisplayName(uType, FocDatabase::Name(uType), pcOut, uMax);
}

unsigned int FactionName(int iPlayer, wchar_t* pcOut, unsigned int uMax)
{
    FocDatabase::Object uFaction = iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players()
                                       ? GalacticSim::Player((unsigned int)iPlayer).uFaction
                                       : FocDatabase::Find(FocDatabase::Factions, "Neutral");
    return DisplayName(uFaction, uFaction != FocDatabase::kNone ? FocDatabase::Name(uFaction) : "Neutral", pcOut,
                       uMax);
}

unsigned int ExpandTokens(const wchar_t* pcFormat, unsigned int uFormat, const wchar_t* const* ppcArgs,
                          unsigned int uArgs, wchar_t* pcOut, unsigned int uMax)
{
    unsigned int u = 0;
    pcOut[0] = 0;
    for (unsigned int at = 0; at < uFormat;)
    {
        if (at + 1 < uFormat && pcFormat[at] == L'#' && pcFormat[at + 1] == L'#')
        {
            unsigned int uEnd = at + 2;
            unsigned int uIndex = 0;
            while (uEnd < uFormat && pcFormat[uEnd] >= L'0' && pcFormat[uEnd] <= L'9' && uEnd - at - 2 < 4)
            {
                uIndex = uIndex * 10 + (unsigned int)(pcFormat[uEnd++] - L'0');
            }
            if (uEnd > at + 2 && uIndex < uArgs)
            {
                Append(pcOut, &u, uMax, ppcArgs[uIndex], (unsigned int)wcslen(ppcArgs[uIndex]));
                at = uEnd;
                continue;
            }
        }
        Append(pcOut, &u, uMax, pcFormat + at, 1);
        ++at;
    }
    return u;
}

unsigned int ExpandPrintf(const wchar_t* pcFormat, unsigned int uFormat, const wchar_t* const* ppcArgs,
                          unsigned int uArgs, wchar_t* pcOut, unsigned int uMax)
{
    unsigned int u = 0;
    unsigned int uNext = 0;
    pcOut[0] = 0;
    for (unsigned int at = 0; at < uFormat;)
    {
        if (pcFormat[at] == L'%' && at + 1 < uFormat)
        {
            if (pcFormat[at + 1] == L'%')
            {
                Append(pcOut, &u, uMax, L"%", 1);
                at += 2;
                continue;
            }
            unsigned int uSkip = 0;
            if (at + 2 < uFormat && pcFormat[at + 1] == L'l' && pcFormat[at + 2] == L's')
            {
                uSkip = 3;
            }
            else if (pcFormat[at + 1] == L's' || pcFormat[at + 1] == L'S' || pcFormat[at + 1] == L'd')
            {
                uSkip = 2;
            }
            if (uSkip && uNext < uArgs)
            {
                Append(pcOut, &u, uMax, ppcArgs[uNext], (unsigned int)wcslen(ppcArgs[uNext]));
                ++uNext;
                at += uSkip;
                continue;
            }
        }
        Append(pcOut, &u, uMax, pcFormat + at, 1);
        ++at;
    }
    return u;
}

unsigned int ExpandPercent(const wchar_t* pcFormat, unsigned int uFormat, const double* pdArgs, unsigned int uArgs,
                           wchar_t* pcOut, unsigned int uMax)
{
    unsigned int u = 0;
    unsigned int uNext = 0;
    pcOut[0] = 0;
    for (unsigned int at = 0; at < uFormat;)
    {
        if (pcFormat[at] == L'%' && uNext < uArgs)
        {
            unsigned int uEnd = at + 1;
            while (uEnd < uFormat && (wcschr(L"-+.", pcFormat[uEnd]) || (pcFormat[uEnd] >= L'0' && pcFormat[uEnd] <= L'9')))
            {
                ++uEnd;
            }
            if (uEnd < uFormat && (pcFormat[uEnd] == L'f' || pcFormat[uEnd] == L'd'))
            {
                wchar_t acNumber[32];
                swprintf(acNumber, 32, L"%.0f", pdArgs[uNext++]);
                Append(pcOut, &u, uMax, acNumber, (unsigned int)wcslen(acNumber));
                at = uEnd + 1;
                continue;
            }
        }
        if (pcFormat[at] == L'%' && at + 1 < uFormat && pcFormat[at + 1] == L'%')
        {
            Append(pcOut, &u, uMax, L"%", 1);
            at += 2;
            continue;
        }
        Append(pcOut, &u, uMax, pcFormat + at, 1);
        ++at;
    }
    return u;
}

void Enqueue(const wchar_t* pcText, unsigned int uLength, unsigned int uRgba, bool bUrgent)
{
    if (sdCharSeconds < 0.0 || !uLength)
    {
        return;
    }
    if (suQueued >= kQueue && bUrgent)
    {
        unsigned int uAt = 0;
        while (uAt < suQueued && sakQueue[(suQueueHead + uAt) % kQueue].bUrgent)
        {
            ++uAt;
        }
        if (uAt < suQueued)
        {
            if (GalacticStory::FirstOrDoubling(suQueuePushed, GalacticStory::kShownLines))
            {
                LOG(LogEaw, Warning,
                    "focui advisor: the queue is full (%u), the oldest ordinary line %ls makes way (%u so far)", kQueue,
                    sakQueue[(suQueueHead + uAt) % kQueue].ac, suQueuePushed);
            }
            for (; uAt + 1 < suQueued; ++uAt)
            {
                sakQueue[(suQueueHead + uAt) % kQueue] = sakQueue[(suQueueHead + uAt + 1) % kQueue];
            }
            --suQueued;
        }
    }
    if (suQueued >= kQueue)
    {
        if (GalacticStory::FirstOrDoubling(suQueueRefused, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Warning, "focui advisor: the queue is full (%u), a line is refused (%u so far)", kQueue,
                suQueueRefused);
        }
        return;
    }
    unsigned int uSlot;
    if (bUrgent)
    {
        suQueueHead = (suQueueHead + kQueue - 1) % kQueue;
        uSlot = suQueueHead;
        sdDelay = 0.0;
    }
    else
    {
        uSlot = (suQueueHead + suQueued) % kQueue;
    }
    ++suQueued;
    Line& k = sakQueue[uSlot];
    k.uLength = 0;
    k.ac[0] = 0;
    Append(k.ac, &k.uLength, kLine, pcText, uLength);
    k.uRgba = uRgba;
    k.bUrgent = bUrgent;
    if (GalacticStory::FirstOrDoubling(suQueueTotal, GalacticStory::kShownLines))
    {
        LOG(LogEaw, Inform, "focui advisor: queued %s %ls (%u pending, %u so far)", bUrgent ? "urgent" : "ordinary",
            k.ac, suQueued, suQueueTotal);
    }
}

void Submit(const Line& kLine)
{
    if (suArchived >= kArchive)
    {
        suArchiveHead = (suArchiveHead + 1) % kArchive;
        --suArchived;
        if (suArchiveDropped++ == 0)
        {
            LOG(LogEaw, Warning, "focui advisor: the archive is full (%u), the oldest entries are dropped", kArchive);
        }
    }
    Entry& k = sakArchive[(suArchiveHead + suArchived++) % kArchive];
    unsigned int uFormat = 0;
    const wchar_t* const pcFormat = Text("TEXT_LOG_CYCLE_01", &uFormat);
    wchar_t acCycle[16];
    swprintf(acCycle, 16, L"%u", GalacticEconomy::Cycle());
    const wchar_t* const apcArgs[1] = { acCycle };
    k.acDate[0] = 0;
    if (pcFormat)
    {
        ExpandTokens(pcFormat, uFormat, apcArgs, 1, k.acDate, kDate);
    }
    k.kLine = kLine;
    ++suArchiveRevision;
    if (GalacticStory::FirstOrDoubling(suArchiveTotal, GalacticStory::kShownLines))
    {
        LOG(LogEaw, Inform, "focui advisor: archived %ls %ls rgba %08x (%u so far)", k.acDate, kLine.ac, kLine.uRgba,
            suArchiveTotal);
    }
}

void OwnerLine(const GalacticSim::Notice& k)
{
    const bool bBonus = k.iTo >= 0 && k.iTo == GalacticSim::Local() && k.iBonus >= 0;
    const char* const pcKey = bBonus ? "TEXT_PLANET_CHANGED_HANDS_BONUS" : "TEXT_PLANET_CHANGED_HANDS";
    unsigned int uFormat = 0;
    const wchar_t* const pcFormat = Text(pcKey, &uFormat);
    if (!pcFormat || !uFormat)
    {
        return;
    }
    wchar_t aacArgs[4][96];
    PlanetName(k.uPlanet, aacArgs[0], 96);
    FactionName(k.iFrom, aacArgs[1], 96);
    FactionName(k.iTo, aacArgs[2], 96);
    swprintf(aacArgs[3], 96, L"%d", k.iBonus);
    const wchar_t* const apcArgs[4] = { aacArgs[0], aacArgs[1], aacArgs[2], aacArgs[3] };
    wchar_t acLine[kLine];
    const unsigned int u = ExpandPrintf(pcFormat, uFormat, apcArgs, bBonus ? 4 : 3, acLine, kLine);
    Enqueue(acLine, u, kWarningRgba, false);
}

void PlanetLine(const char* pcKey, unsigned int uPlanet, bool bPrintf)
{
    unsigned int uFormat = 0;
    const wchar_t* const pcFormat = Text(pcKey, &uFormat);
    if (!pcFormat || !uFormat)
    {
        return;
    }
    wchar_t acPlanet[96];
    PlanetName(uPlanet, acPlanet, 96);
    const wchar_t* const apcArgs[1] = { acPlanet };
    wchar_t acLine[kLine];
    const unsigned int u = bPrintf ? ExpandPrintf(pcFormat, uFormat, apcArgs, 1, acLine, kLine)
                                   : ExpandTokens(pcFormat, uFormat, apcArgs, 1, acLine, kLine);
    Enqueue(acLine, u, kHintRgba, true);
}

void PercentageLine(const GalacticSim::Notice& k)
{
    unsigned int uFormat = 0;
    const wchar_t* const pcFormat = Text("TEXT_GALACTIC_PERCENTAGE_CONTROL", &uFormat);
    if (!pcFormat || !uFormat)
    {
        return;
    }
    const double adArgs[2] = { (double)k.fShare * 100.0, (double)k.fTarget * 100.0 };
    wchar_t acLine[kLine];
    const unsigned int u = ExpandPercent(pcFormat, uFormat, adArgs, 2, acLine, kLine);
    Enqueue(acLine, u, kControlRgba, true);
}

void OnNotice(const GalacticSim::Notice& k)
{
    const int iLocal = GalacticSim::Local();
    switch (k.uKind)
    {
    case GalacticSim::kNoticeOwner:
        OwnerLine(k);
        break;
    case GalacticSim::kNoticeInterrupted:
        if (k.iPlayer == iLocal)
        {
            PlanetLine("TEXT_TOOLTIP_INTERRUPTED_PRODUCTION", k.uPlanet, true);
        }
        break;
    case GalacticSim::kNoticeApproach:
        if (k.iPlayer == iLocal && k.iPlayer >= 0 &&
            (!sbApproach || GalacticClock::ModeFrame() - suApproachFrame >= 5 * GalacticClock::kLogicFps))
        {
            sbApproach = true;
            suApproachFrame = GalacticClock::ModeFrame();
            PlanetLine("TEXT_ENEMY_FLEET_APPROACHING_LOCATION", k.uPlanet, false);
        }
        break;
    case GalacticSim::kNoticePercentage:
        if (k.iPlayer == iLocal)
        {
            PercentageLine(k);
        }
        break;
    default:
        break;
    }
}

void BattleLines(const GalacticConflicts::BattleRecord& k)
{
    const int iLocal = GalacticSim::Local();
    const bool bInvolved = iLocal >= 0 && (iLocal == k.iAttacker || iLocal == k.iDefender);
    const int iSide = k.kResult.kOutcome.iWinner;
    const int iWinner = iSide == 0 || iSide == 1 ? k.kBattle.aiOwner[iSide] : -1;
    const int iViewer = bInvolved ? iLocal : iWinner;
    if (!bInvolved && !GalacticFog::Know(k.uPlanet, iLocal).bFleetCount)
    {
        return;
    }
    unsigned int uOwn = 0;
    unsigned int uOther = 0;
    for (unsigned int i = 0; i < k.uDeaths; ++i)
    {
        if (k.akDeaths[i].iOwner == iViewer)
        {
            ++uOwn;
        }
        else
        {
            ++uOther;
        }
    }
    const bool bWon = iViewer == iWinner;
    const unsigned int uSmaller = bWon ? uOwn : uOther;
    const unsigned int uLarger = bWon ? uOther : uOwn;
    const char* const pcBand = uSmaller < uLarger / 3 + (uLarger % 3 != 0 ? 1 : 0) ? "MAJOR"
                               : uSmaller < uLarger                              ? "REGULAR"
                                                                                 : "MINOR";
    char acKey[64];
    _snprintf(acKey, sizeof(acKey), "TEXT_AR_%s%s%s", k.uLayer == GalacticConflicts::kLand ? "LAND_" : "SPACE_",
              bWon ? "WIN_" : "LOSS_", pcBand);
    acKey[sizeof(acKey) - 1] = 0;
    unsigned int uFormat = 0;
    const wchar_t* const pcFormat = Text(acKey, &uFormat);
    if (!pcFormat || !uFormat)
    {
        return;
    }
    wchar_t aacArgs[3][96];
    FactionName(iViewer, aacArgs[0], 96);
    PlanetName(k.uPlanet, aacArgs[1], 96);
    swprintf(aacArgs[2], 96, L"%u", uOwn);
    const wchar_t* const apcArgs[3] = { aacArgs[0], aacArgs[1], aacArgs[2] };
    wchar_t acLine[kLine];
    const unsigned int u = ExpandTokens(pcFormat, uFormat, apcArgs, 3, acLine, kLine);
    Enqueue(acLine, u, kWarningRgba, false);
}

FocDatabase::Object LocalFaction()
{
    const int iLocal = GalacticSim::Local();
    return iLocal >= 0 && (unsigned int)iLocal < GalacticSim::Players()
               ? GalacticSim::Player((unsigned int)iLocal).uFaction
               : FocDatabase::kNone;
}

void QuietGoal()
{
    const unsigned int uGoals = GalacticStory::QuietGoals();
    if (uGoals == suQuietGoals)
    {
        return;
    }
    suQuietGoals = uGoals;
    const FocDatabase::Object uFaction = LocalFaction();
    if (uFaction == FocDatabase::kNone)
    {
        return;
    }
    char acKey[128];
    FocNumbers::Trim(FocDatabase::Get(uFaction, "Default_Transmission_Message"), acKey, sizeof(acKey));
    unsigned int uLength = 0;
    const wchar_t* const pcText = Text(acKey, &uLength);
    if (pcText && uLength)
    {
        Enqueue(pcText, uLength, kPlainRgba, true);
    }
}

void Hints()
{
    const unsigned int uFrame = GalacticClock::ModeFrame();
    const FocDatabase::Object uFaction = LocalFaction();
    if (!sbHints || !suHintInterval || uFrame < suHintFrame || uFaction == FocDatabase::kNone)
    {
        return;
    }
    unsigned int uHints = 0;
    GalacticTypes::ForEachListItem(uFaction, "Galactic_Advisor_Hints", [&](const char*) {
        ++uHints;
        return true;
    });
    if (!uHints)
    {
        return;
    }
    const unsigned int uShown = suHint % uHints;
    unsigned int uAt = 0;
    GalacticTypes::ForEachListItem(uFaction, "Galactic_Advisor_Hints", [&](const char* pcKey) {
        if (uAt++ != uShown)
        {
            return true;
        }
        unsigned int uLength = 0;
        const wchar_t* const pcText = Text(pcKey, &uLength);
        LOG(LogEaw, Inform, "focui advisor: hint %u of %u %s at mode frame %u", uShown + 1, uHints, pcKey, uFrame);
        if (pcText)
        {
            Enqueue(pcText, uLength, kHintRgba, false);
        }
        return false;
    });
    suHint = (uShown + 1) % uHints;
    suHintFrame = uFrame + suHintInterval;
}

void Producers()
{
    if (!GalacticSim::Running())
    {
        return;
    }
    const unsigned int uNotices = GalacticSim::Notices();
    if (uNotices - suNoticeSeen > GalacticSim::kMaxNotices)
    {
        LOG(LogEaw, Warning, "focui advisor: %u sim notices were overwritten before they were read",
            uNotices - suNoticeSeen - GalacticSim::kMaxNotices);
        suNoticeSeen = uNotices - GalacticSim::kMaxNotices;
    }
    for (; suNoticeSeen < uNotices; ++suNoticeSeen)
    {
        const GalacticSim::Notice* const p = GalacticSim::NoticeAt(suNoticeSeen);
        if (p)
        {
            OnNotice(*p);
        }
    }
    QuietGoal();
    Hints();
    const unsigned int uRecords = GalacticConflicts::Records();
    const GalacticConflicts::BattleRecord* const pLast = uRecords ? &GalacticConflicts::RecordAt(uRecords - 1) : 0;
    if (!sbBattlePrimed)
    {
        sbBattlePrimed = true;
        sbBattleSeen = pLast != 0;
        suBattleSerial = pLast ? pLast->uSerial : 0;
        return;
    }
    if (pLast && (!sbBattleSeen || pLast->uSerial != suBattleSerial))
    {
        sbBattleSeen = true;
        suBattleSerial = pLast->uSerial;
        BattleLines(*pLast);
    }
}

void Service(double dSeconds)
{
    if (sdCharSeconds < 0.0)
    {
        return;
    }
    const double dElapsed = dSeconds > 0.0 ? dSeconds : 0.0;
    sdDelay = sdDelay - dElapsed > 0.0 ? sdDelay - dElapsed : 0.0;
    if (sdDelay > 0.0)
    {
        siAlpha = siAlpha + 8 < 255 ? siAlpha + 8 : 255;
    }
    else if (siAlpha != 0)
    {
        siAlpha = siAlpha - 8 > 0 ? siAlpha - 8 : 0;
    }
    else if (suQueued && !FocUiMap::IsOpen())
    {
        skPopup = sakQueue[suQueueHead];
        suQueueHead = (suQueueHead + 1) % kQueue;
        --suQueued;
        sdDelay = sdCharSeconds * (double)skPopup.uLength;
        if (GalacticStory::FirstOrDoubling(suPopups, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Inform, "focui advisor: popup %ls for %.3f s (%u pending, %u so far)", skPopup.ac, sdDelay,
                suQueued, suPopups);
        }
        Submit(skPopup);
    }
}

void ReadDuration()
{
    sdCharSeconds = -1.0;
    char acValue[64];
    FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Advisor_Hint_Duration"), acValue, sizeof(acValue));
    char* pcEnd = 0;
    const double d = acValue[0] ? strtod(acValue, &pcEnd) : -1.0;
    if (acValue[0] && pcEnd && !*pcEnd && _finite(d) && d >= 0.0)
    {
        sdCharSeconds = d;
    }
    else
    {
        LOG(LogEaw, Warning, "focui advisor: Advisor_Hint_Duration '%s' is not a nonnegative number, no advisor popup",
            acValue);
    }
}

void ReadInterval()
{
    suHintInterval = 0;
    char acValue[64];
    FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Advisor_Hint_Interval"), acValue, sizeof(acValue));
    char* pcEnd = 0;
    const double d = acValue[0] ? strtod(acValue, &pcEnd) : 0.0;
    if (pcEnd && !*pcEnd && _finite(d) && d >= 1.0 && d <= kMaxHintSeconds)
    {
        suHintInterval = (unsigned int)(d * (double)GalacticClock::kLogicFps + 0.5);
    }
    else
    {
        LOG(LogEaw, Warning, "focui advisor: Advisor_Hint_Interval '%s' is not between 1 and %.0f, no hints", acValue,
            kMaxHintSeconds);
    }
}

void ResetAdvisor()
{
    suQuietGoals = GalacticStory::QuietGoals();
    suHintFrame = kFirstHint;
    suHint = 0;
    suQueueHead = suQueued = suQueueRefused = suQueueTotal = suQueuePushed = suPopups = suArchiveTotal = 0;
    suArchiveHead = suArchived = suArchiveDropped = 0;
    ++suArchiveRevision;
    memset(&skPopup, 0, sizeof(skPopup));
    sdDelay = 0.0;
    siAlpha = 0;
    suNoticeSeen = GalacticSim::Notices();
    sbBattlePrimed = sbBattleSeen = false;
    suBattleSerial = 0;
    sbApproach = false;
    suApproachFrame = 0;
}

void Pause(bool bOn)
{
    GalacticSim::Command kCommand = {};
    kCommand.uKind = GalacticSim::kCmdUserPause;
    kCommand.aiArg[0] = bOn ? 1 : 0;
    kCommand.aiArg[3] = GalacticSim::Local();
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "focui log: the command queue refused the pause %s", bOn ? "on" : "off");
    }
}

const char* DialogName(FocUiLog::Page ePage)
{
    return FocUiLog::PageDialog(ePage, sbSpace, suCategory);
}

const char* const kapcWeather[5] = { "i_pa_weather_sun.tga", "i_pa_weather_fire.tga", "i_pa_weather_snow.tga",
                                      "i_pa_weather_rain.tga", "i_pa_weather_wind.tga" };
const unsigned int kLegend = 64;

unsigned int ConstantRgba(const char* pcTag, unsigned int uDefault)
{
    unsigned int auValue[4] = { 0, 0, 0, 255 };
    unsigned int uRead = 0;
    GalacticTypes::ForEachListItem(FocDatabase::TheConstants(), pcTag, [&](const char* pcItem) {
        if (uRead < 4)
        {
            auValue[uRead++] = (unsigned int)atoi(pcItem) & 0xFF;
        }
        return uRead < 4;
    });
    return uRead >= 3 ? (auValue[0] << 24) | (auValue[1] << 16) | (auValue[2] << 8) | auValue[3] : uDefault;
}

unsigned int ConstantList(const char* pcTag, char (*aacOut)[64], unsigned int uMax)
{
    unsigned int uCount = 0;
    GalacticTypes::ForEachListItem(FocDatabase::TheConstants(), pcTag, [&](const char* pcItem) {
        if (uCount < uMax)
        {
            strncpy(aacOut[uCount], pcItem, 63);
            aacOut[uCount][63] = 0;
            ++uCount;
        }
        return true;
    });
    return uCount;
}

void OnHints(int, const char*, int iValue)
{
    sbHints = iValue != 0;
    LOG(LogEaw, Inform, "focui log: hints %s", sbHints ? "on" : "off");
}

void FillLog()
{
    const unsigned int uDate = ConstantRgba("Droid_Date_Color", 0xFF0000FFu);
    const unsigned int uSeparator = ConstantRgba("Droid_Seperator_Color", 0x808080FFu);
    unsigned int uFormat = 0;
    const wchar_t* const pcSeparator = Text("TEXT_HELP_SEPERATOR", &uFormat);
    static wchar_t sacSeparator[kLine];
    unsigned int uSep = 0;
    sacSeparator[0] = 0;
    if (pcSeparator)
    {
        Append(sacSeparator, &uSep, kLine, pcSeparator, uFormat);
    }
    static const wchar_t* sapcRows[kArchive * 3];
    static unsigned int sauRgba[kArchive * 3];
    unsigned int uRows = 0;
    for (unsigned int i = 0; i < suArchived; ++i)
    {
        const Entry& k = sakArchive[(suArchiveHead + i) % kArchive];
        sapcRows[uRows] = k.acDate;
        sauRgba[uRows++] = uDate;
        sapcRows[uRows] = k.kLine.ac;
        sauRgba[uRows++] = k.kLine.uRgba;
        sapcRows[uRows] = sacSeparator;
        sauRgba[uRows++] = uSeparator;
    }
    FocDialog::SetTextList(siDialog, "IDC_DROID_LIST", sapcRows, uRows, true);
    FocDialog::SetTextColours(siDialog, "IDC_DROID_LIST", sauRgba, uRows);
    const int iLocal = GalacticSim::Local();
    const FocDatabase::Object uFaction = iLocal >= 0 && (unsigned int)iLocal < GalacticSim::Players()
                                             ? GalacticSim::Player((unsigned int)iLocal).uFaction
                                             : FocDatabase::kNone;
    char acIcon[64];
    FocNumbers::Trim(uFaction != FocDatabase::kNone ? FocDatabase::Get(uFaction, "Helper_Icon_Name") : "", acIcon,
                     sizeof(acIcon));
    FocDialog::ImageFrame(siDialog, "IDC_DROID_PICTURE_", false);
    FocDialog::SetImage(siDialog, "IDC_DROID_PICTURE_", acIcon);
    static char saacIcons[kLegend][64];
    static char saacTexts[kLegend][64];
    static char saacRgb[kLegend * 3][64];
    const unsigned int uIcons = ConstantList("Planet_Ability_Icon_Names", saacIcons, kLegend);
    const unsigned int uTexts = ConstantList("Planet_Ability_Text_IDs", saacTexts, kLegend);
    const unsigned int uRgb = ConstantList("Planet_Ability_RGBs", saacRgb, kLegend * 3);
    const unsigned int uLegend = uIcons < uTexts ? uIcons : uTexts;
    for (unsigned int i = 0; i < uLegend; ++i)
    {
        char acText[32];
        char acIconId[32];
        _snprintf(acText, sizeof(acText), "IDC_PA_TEXT%u", i);
        _snprintf(acIconId, sizeof(acIconId), "IDC_PA_ICON%u", i);
        acText[sizeof(acText) - 1] = acIconId[sizeof(acIconId) - 1] = 0;
        wchar_t acLabel[kLine];
        unsigned int uLength = 0;
        const wchar_t* const pcLabel = Text(saacTexts[i], &uLength);
        unsigned int uLabel = 0;
        acLabel[0] = 0;
        if (pcLabel)
        {
            Append(acLabel, &uLabel, kLine, pcLabel, uLength);
        }
        FocDialog::SetText(siDialog, acText, acLabel);
        FocDialog::ImageFrame(siDialog, acIconId, false);
        FocDialog::SetImage(siDialog, acIconId, saacIcons[i]);
        const bool bRgb = i * 3 + 2 < uRgb;
        const unsigned int uTint = bRgb ? (((unsigned int)atoi(saacRgb[i * 3]) & 0xFF) << 24) |
                                              (((unsigned int)atoi(saacRgb[i * 3 + 1]) & 0xFF) << 16) |
                                              (((unsigned int)atoi(saacRgb[i * 3 + 2]) & 0xFF) << 8) | 0xFF
                                        : 0xFFFFFFFFu;
        FocDialog::SetTint(siDialog, acIconId, uTint);
    }
    for (unsigned int i = 0; i < 5; ++i)
    {
        char acId[32];
        _snprintf(acId, sizeof(acId), "IDC_WEATHER_ICON%u", i);
        acId[sizeof(acId) - 1] = 0;
        FocDialog::ImageFrame(siDialog, acId, false);
        FocDialog::SetImage(siDialog, acId, kapcWeather[i]);
    }
    FocDialog::Check(siDialog, "IDC_HINTS_CHECK", sbHints, OnHints);
    LOG(LogEaw, Inform, "focui log: droid log %u entries (%u rows), portrait %s, legend %u of %u icons %u texts, hints %s",
        suArchived, uRows, acIcon, uLegend, uIcons, uTexts, sbHints ? "on" : "off");
}

void ShowPage(FocUiLog::Page ePage);

void OnTab(int, const char*, int iValue)
{
    if (iValue >= FocUiLog::kLog && iValue <= FocUiLog::kSummary)
    {
        suCategory = iValue == FocUiLog::kSummary ? 0 : suCategory;
        ShowPage((FocUiLog::Page)iValue);
    }
}

void OnClose(int)
{
    FocUiLog::Close();
}

void ShowPage(FocUiLog::Page ePage)
{
    const char* const pcName = DialogName(ePage);
    sePage = ePage;
    if (siDialog >= 0 && siDialog == FocDialog::Find(pcName) && FocDialog::IsOpen(siDialog))
    {
        return;
    }
    if (siDialog >= 0)
    {
        FocDialog::Close(siDialog);
    }
    siDialog = FocDialog::Open(pcName);
    if (siDialog < 0)
    {
        LOG(LogEaw, Warning, "focui log: %s did not open, the log closes", pcName);
        FocUiLog::Close();
        return;
    }
    FocDialog::Veil(siDialog, false);
    FocDialog::Show(siDialog, "IDC_DIALOG_CLOSE_BUTTON", false);
    FocDialog::Radios(siDialog, kapcTabs, 4, (int)ePage, OnTab);
    for (unsigned int i = 0; i < 2; ++i)
    {
        FocDialog::OnPress(siDialog, kapcClose[i], OnClose);
    }
    if (ePage == FocUiLog::kLog)
    {
        FillLog();
    }
    else if (ePage == FocUiLog::kHistory)
    {
        FocUiLog::FillHistory(siDialog);
    }
    else if (ePage == FocUiLog::kTech)
    {
        FocUiLog::FillTech(siDialog, sbSpace && !FocUiLog::CombinedTree());
    }
    else
    {
        FocUiLog::FillSummary(siDialog, suCategory);
    }
    LOG(LogEaw, Inform, "focui log: page %d %s", (int)ePage, pcName);
}

int siInfo = -1;
int siInfoPlanet = -1;

void OnInfoClose(int)
{
    FocUiLog::ClosePlanetInfo();
}

unsigned int Describe(FocDatabase::Object uType, const char* pcField, wchar_t* pcOut, unsigned int uMax)
{
    char acTag[64];
    char acKey[128];
    _snprintf(acTag, sizeof(acTag), "Describe_%s", pcField);
    acTag[sizeof(acTag) - 1] = 0;
    FocNumbers::Trim(FocDatabase::Get(uType, acTag), acKey, sizeof(acKey));
    unsigned int uLength = 0;
    const wchar_t* const pc = Text(acKey, &uLength);
    unsigned int u = 0;
    pcOut[0] = 0;
    if (pc)
    {
        Append(pcOut, &u, uMax, pc, uLength);
    }
    return u;
}

void InfoText(const char* pcId, const wchar_t* pcText, unsigned int uRgba)
{
    FocDialog::SetText(siInfo, pcId, pcText);
    FocDialog::SetTextColours(siInfo, pcId, &uRgba, 1);
}

void InfoList(const char* pcId, const wchar_t* pcText, unsigned int uRgba)
{
    FocDialog::SetTextList(siInfo, pcId, &pcText, 1);
    FocDialog::SetTextColours(siInfo, pcId, &uRgba, 1);
}

bool InfoImage(const char* pcId, const char* pcTexture, bool bOpaque)
{
    FocDialog::ImageFrame(siInfo, pcId, strcmp(pcId, "IDC_MAP_ICON") == 0);
    FocDialog::ImageOpaque(siInfo, pcId, bOpaque);
    const bool bShown = FocDialog::SetImage(siInfo, pcId, pcTexture);
    FocDialog::Show(siInfo, pcId, bShown);
    return bShown;
}
}

void FocUiLog::Build()
{
    Release();
    ReadDuration();
    ReadInterval();
    ResetAdvisor();
    sbHints = true;
    FocUiLog::BuildPages();
    LOG(LogEaw, Inform, "focui log: advisor %.3f s per character", sdCharSeconds);
}

void FocUiLog::Release()
{
    siInfo = -1;
    siInfoPlanet = -1;
    sbOpen = false;
    sbWasPaused = false;
    siDialog = -1;
    sePage = kLog;
    sbSpace = false;
    suCategory = 0;
    FocUiLog::ReleasePages();
}

void FocUiLog::Open(Page ePage)
{
    if (!sbOpen)
    {
        sbWasPaused = GalacticClock::UserPaused();
        if (!sbWasPaused)
        {
            Pause(true);
        }
        sbOpen = true;
        LOG(LogEaw, Inform, "focui log: open (paused before %s)", sbWasPaused ? "yes" : "no");
    }
    suCategory = ePage == kSummary ? 0 : suCategory;
    ShowPage(ePage);
}

void FocUiLog::Close()
{
    if (!sbOpen)
    {
        return;
    }
    sbOpen = false;
    if (siDialog >= 0)
    {
        FocDialog::Close(siDialog);
    }
    siDialog = -1;
    if (!sbWasPaused)
    {
        Pause(false);
    }
    LOG(LogEaw, Inform, "focui log: closed on page %d", (int)sePage);
}

bool FocUiLog::IsOpen()
{
    return sbOpen;
}

FocUiLog::Page FocUiLog::Current()
{
    return sePage;
}

void FocUiLog::Update(float fSeconds)
{
    if (siInfo >= 0 && !FocDialog::IsOpen(siInfo))
    {
        siInfo = siInfoPlanet = -1;
    }
    if (siInfo >= 0 && (GalacticConflicts::Summaries() || FocUiScore::Open() || FocUiStory::IsOpen()))
    {
        LOG(LogEaw, Inform, "focui planet info: closing for the %s", FocUiStory::IsOpen() ? "story window" : FocUiScore::Open() ? "campaign score" : "battle");
        ClosePlanetInfo();
    }
    if (sbOpen && (siDialog < 0 || !FocDialog::IsOpen(siDialog)))
    {
        LOG(LogEaw, Warning, "focui log: the page dialog was closed outside the log");
        siDialog = -1;
        Close();
    }
    FocUiLog::UpdatePages(GalacticClock::SyncFrame());
    Producers();
    if (!FocUiStory::IsOpen())
    {
        Service((double)fSeconds);
    }
    const float afTint[4] = { (float)((skPopup.uRgba >> 24) & 0xFF) / 255.0f, (float)((skPopup.uRgba >> 16) & 0xFF) / 255.0f,
                              (float)((skPopup.uRgba >> 8) & 0xFF) / 255.0f, 1.0f };
    FocUiCard::Advisor(skPopup.ac, skPopup.uLength, afTint, (float)siAlpha / 255.0f);
}

int FocUiLog::AdvisorAlpha()
{
    return siAlpha;
}

double FocUiLog::AdvisorDelay()
{
    return sdDelay;
}

unsigned int FocUiLog::AdvisorPending()
{
    return suQueued;
}

const wchar_t* FocUiLog::AdvisorText()
{
    return skPopup.ac;
}

unsigned int FocUiLog::Archived()
{
    return suArchived;
}

const wchar_t* FocUiLog::ArchiveDate(unsigned int u)
{
    return u < suArchived ? sakArchive[(suArchiveHead + u) % kArchive].acDate : L"";
}

const wchar_t* FocUiLog::ArchiveText(unsigned int u)
{
    return u < suArchived ? sakArchive[(suArchiveHead + u) % kArchive].kLine.ac : L"";
}

unsigned int FocUiLog::ArchiveRgba(unsigned int u)
{
    return u < suArchived ? sakArchive[(suArchiveHead + u) % kArchive].kLine.uRgba : 0;
}

void FocUiLog::ShowTree(bool bSpace)
{
    if (!sbOpen || sePage != kTech)
    {
        return;
    }
    sbSpace = bSpace;
    ShowPage(kTech);
}

void FocUiLog::ShowSummary(unsigned int uCategory)
{
    if (!sbOpen || sePage != kSummary || uCategory >= 3)
    {
        return;
    }
    suCategory = uCategory;
    ShowPage(kSummary);
}

int FocUiLog::Dialog()
{
    return sbOpen ? siDialog : -1;
}

bool FocUiLog::OpenPlanetInfo(unsigned int uPlanet)
{
    if (siInfo >= 0 || !GalacticSim::Running() || uPlanet >= GalacticSim::Planets() ||
        !GalacticMarkers::Discovered(uPlanet))
    {
        return false;
    }
    siInfo = FocDialog::Open("IDD_PLANET_INFO", 9);
    if (siInfo < 0)
    {
        LOG(LogEaw, Warning, "focui planet info: IDD_PLANET_INFO did not open");
        return false;
    }
    siInfoPlanet = (int)uPlanet;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const FocDatabase::Object uType = kPlanet.uType;
    const FocDatabase::Object uFaction = kPlanet.iOwner >= 0 && (unsigned int)kPlanet.iOwner < GalacticSim::Players()
                                             ? GalacticSim::Player((unsigned int)kPlanet.iOwner).uFaction
                                             : FocDatabase::kNone;
    float afColour[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
    if (uFaction != FocDatabase::kNone)
    {
        FocDatabase::GetFloatList(uFaction, "Color", afColour, 4);
    }
    unsigned int uColour = 0;
    for (int c = 0; c < 4; ++c)
    {
        const double d = JsMath::Trunc((double)afColour[c]);
        uColour = (uColour << 8) | (unsigned int)(d < 0.0 ? 0.0 : d > 255.0 ? 255.0 : d);
    }
    FocDialog::Show(siInfo, "IDC_DIALOG_CLOSE_BUTTON", false);
    wchar_t acTitle[kLine];
    unsigned int uTitle = 0;
    acTitle[0] = 0;
    unsigned int uLength = 0;
    const wchar_t* const pcButton = Text("TEXT_BUTTON_PLANET_INFO", &uLength);
    if (pcButton)
    {
        Append(acTitle, &uTitle, kLine, pcButton, uLength);
    }
    Append(acTitle, &uTitle, kLine, L" ", 1);
    wchar_t acName[kLine];
    const unsigned int uName = PlanetName(uPlanet, acName, kLine);
    Append(acTitle, &uTitle, kLine, acName, uName);
    InfoText("IDC_STATIC_PLANET_NAME", acTitle, uColour);
    wchar_t acFaction[kLine];
    acFaction[0] = 0;
    if (uFaction != FocDatabase::kNone)
    {
        DisplayName(uFaction, "", acFaction, kLine);
    }
    InfoText("IDC_STATIC_FACTION", acFaction, uColour);
    const double dIncome = kPlanet.bDestroyed ? (double)FocDatabase::GetFloat(uType, "Planet_Destroyed_Credit_Value", 0.0f)
                                              : (double)GalacticEconomy::PlanetGross(uPlanet);
    wchar_t acIncome[32];
    _snwprintf(acIncome, 32, L"%4.0f", JsMath::RoundHalfAway(dIncome));
    acIncome[31] = 0;
    InfoText("IDC_STATIC_CREDIT", acIncome, 0xFFFFFFFFu);
    const char* const apcFields[4][2] = { { "IDC_STATIC_NATIVE", "Population" },
                                          { "IDC_STATIC_WILDLIFE", "Wildlife" },
                                          { "IDC_STATIC_TERRAIN", "Terrain" },
                                          { "IDC_STATIC_WEATHER", "Weather" } };
    wchar_t acText[kLine];
    for (unsigned int i = 0; i < 4; ++i)
    {
        Describe(uType, apcFields[i][1], acText, kLine);
        InfoText(apcFields[i][0], acText, 0xFFFFFFFFu);
    }
    static wchar_t sacList[3][1024];
    const char* const apcLists[3][2] = { { "IDC_LIST_TACTICAL", "Tactical" },
                                         { "IDC_LIST_ADVANTAGE", "Advantage" },
                                         { "IDC_LIST_REFERENCE", "History" } };
    const unsigned int auListRgba[3] = { 0x32C8FFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
    for (unsigned int i = 0; i < 3; ++i)
    {
        Describe(uType, apcLists[i][1], sacList[i], 1024);
        InfoList(apcLists[i][0], sacList[i], auListRgba[i]);
    }
    FocDialog::OnPress(siInfo, "IDC_CLOSE_BUTTON", OnInfoClose);
    char acIcon[128];
    char acWeather[136];
    FocNumbers::Trim(FocDatabase::Get(uType, "Encyclopedia_Weather_Icon"), acIcon, sizeof(acIcon));
    _snprintf(acWeather, sizeof(acWeather), "load%s", strlen(acIcon) > 4 ? acIcon + 4 : "");
    acWeather[sizeof(acWeather) - 1] = 0;
    char acNative[128];
    FocNumbers::Trim(FocDatabase::Get(uType, "Native_Icon_Name"), acNative, sizeof(acNative));
    char acMap[128];
    FocNumbers::Trim(FocDatabase::Get(uType, "Land_Tactical_Map"), acMap, sizeof(acMap));
    char* const pcTed = strstr(acMap, ".ted");
    if (pcTed)
    {
        memcpy(pcTed, ".tga", 4);
    }
    const bool bWeather = InfoImage("IDC_WEATHER_ICON", acWeather, false);
    const bool bNative = InfoImage("IDC_NATIVE_ICON", acNative, false);
    const bool bMap = InfoImage("IDC_MAP_ICON", acMap, true);
    const bool bOverlay = InfoImage("IDC_PLANET_OVERLAY", "load_overlay.tga", false);
    RedTexture* const pPortrait = GalacticScene::Portrait(uPlanet, 512);
    FocDialog::ImageFrame(siInfo, "IDC_PLANET_ICON", false);
    FocDialog::SetImageTarget(siInfo, "IDC_PLANET_ICON", pPortrait);
    FocDialog::Show(siInfo, "IDC_PLANET_ICON", pPortrait != 0);
    LOG(LogEaw, Inform,
        "focui planet info: %s open, income %.0f, weather %s (%s), native %s (%s), map %s (%s), overlay %s, portrait %s",
        FocDatabase::Name(uType), JsMath::RoundHalfAway(dIncome), acWeather, bWeather ? "shown" : "missing",
        acNative[0] ? acNative : "none", bNative ? "shown" : "hidden", acMap, bMap ? "shown" : "missing",
        bOverlay ? "shown" : "missing", pPortrait ? "512" : "missing");
    return true;
}

void FocUiLog::ClosePlanetInfo()
{
    if (siInfo < 0)
    {
        return;
    }
    FocDialog::Close(siInfo);
    LOG(LogEaw, Inform, "focui planet info: %s closed",
        siInfoPlanet >= 0 ? FocDatabase::Name(GalacticSim::Planet((unsigned int)siInfoPlanet).uType) : "?");
    siInfo = -1;
    siInfoPlanet = -1;
}

bool FocUiLog::PlanetInfoOpen()
{
    return siInfo >= 0;
}
