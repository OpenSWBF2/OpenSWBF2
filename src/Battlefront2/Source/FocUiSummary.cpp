#include "FocUiSummary.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "FocDialog.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char kDialog[] = "IDD_BATTLE_END_DIALOG";
const unsigned int kMaxRows = GalacticConflicts::kMaxSummaryKinds;
const unsigned int kSides = 2;
const unsigned int kMaxLabel = 256;
const char* const kapcSides[kSides] = { "YOUR", "ENEMY" };
const char* const kapcHidden[] = { "IDC_LAND_INVADE_BUTTON", "IDC_SAVE_REPLAY_BUTTON", "IDC_COUNTDOWN_TIMER",
                                   "IDC_DIALOG_CLOSE_BUTTON", "IDC_STATIC_BOUNTY" };
const char* const kapcArrows[] = { "IDC_RIGHT_ARROW1", "IDC_RIGHT_ARROW2" };

struct Row
{
    FocDatabase::Object uType;
    unsigned int uCount;
};

struct SideRows
{
    Row akHeroes[kMaxRows];
    unsigned int uHeroes;
    Row akUnits[kMaxRows];
    unsigned int uUnits;
};

int siDialog = -1;
bool sbOpen;
unsigned int suSerial;
bool sbClosed;
unsigned int suClosed;
bool sbEnterDown;
bool sbSpaceDown;
SideRows sakSides[kSides];

void Localized(const char* pcKey, const wchar_t* pcFallback, wchar_t* pcOut, unsigned int uMax)
{
    unsigned int uLength = 0;
    const wchar_t* const pc = pcKey && pcKey[0] ? FocText::Find(pcKey, &uLength) : 0;
    if (!pc || !uLength)
    {
        wcsncpy(pcOut, pcFallback, uMax - 1);
        pcOut[uMax - 1] = 0;
        return;
    }
    uLength = uLength < uMax - 1 ? uLength : uMax - 1;
    wmemcpy(pcOut, pc, uLength);
    pcOut[uLength] = 0;
}

void Label(FocDatabase::Object uType, wchar_t* pcOut, unsigned int uMax)
{
    char acId[96];
    FocNumbers::Trim(FocDatabase::Get(uType, "Text_ID"), acId, sizeof(acId));
    wchar_t acName[96];
    const char* const pcName = FocDatabase::Name(uType);
    unsigned int u = 0;
    for (; pcName && pcName[u] && u + 1 < 96; ++u)
    {
        acName[u] = (wchar_t)(unsigned char)pcName[u];
    }
    acName[u] = 0;
    Localized(acId, acName, pcOut, uMax);
}

void TypeIcon(FocDatabase::Object uType, char* acOut, size_t uSize)
{
    FocNumbers::Trim(FocDatabase::Get(uType, "Icon_Name"), acOut, uSize);
    const char* const apcKeys[2] = { "Company_Units", "Squadron_Units" };
    for (unsigned int k = 0; k < 2 && !acOut[0]; ++k)
    {
        const char* const pcMember = FocDatabase::Get(uType, apcKeys[k]);
        char acMember[96] = "";
        if (pcMember)
        {
            FocNumbers::NextToken(pcMember, ", \t\r\n", acMember, sizeof(acMember));
        }
        const FocDatabase::Object uMember =
            acMember[0] ? FocDatabase::Find(FocDatabase::GameObjects, acMember) : FocDatabase::kNone;
        if (uMember != FocDatabase::kNone)
        {
            FocNumbers::Trim(FocDatabase::Get(uMember, "Icon_Name"), acOut, uSize);
        }
    }
}

bool IsHero(FocDatabase::Object uType)
{
    bool bNamed = false;
    GalacticAutoResolve::Mask uOwn = 0;
    GalacticTypes::ForEachListItem(uType, "CategoryMask", [&](const char* pcName) {
        char acUpper[128];
        unsigned int c = 0;
        for (; pcName[c] && c + 1 < sizeof(acUpper); ++c)
        {
            acUpper[c] = (char)toupper((unsigned char)pcName[c]);
        }
        acUpper[c] = 0;
        bNamed = bNamed || strstr(acUpper, "HERO") != 0;
        uOwn |= GalacticAutoResolve::CategoryMask(pcName);
        return true;
    });
    return bNamed || (uOwn & GalacticAutoResolve::CategoriesNamed("HERO")) != 0;
}

void BuildRows(const GalacticConflicts::Summary& kSummary, unsigned int uSide, SideRows& r)
{
    r.uHeroes = 0;
    r.uUnits = 0;
    for (unsigned int i = 0; i < kSummary.auKinds[uSide]; ++i)
    {
        const FocDatabase::Object uType = kSummary.aauTypes[uSide][i];
        const unsigned int uCount = kSummary.aauCounts[uSide][i];
        if (!uCount || FocDatabase::GetFloat(uType, "Score_Cost_Credits", 0.0f) < 1.0f)
        {
            continue;
        }
        const bool bHero = IsHero(uType);
        Row& kRow = bHero ? r.akHeroes[r.uHeroes++] : r.akUnits[r.uUnits++];
        kRow.uType = uType;
        kRow.uCount = uCount;
    }
}

unsigned int Put(const char* pcSide, const char* pcKind, bool bNames, const Row* pRows, unsigned int uRows,
                 unsigned int uFrom)
{
    unsigned int i = 0;
    for (;; ++i)
    {
        char acId[64];
        _snprintf(acId, sizeof(acId), "IDC_%s_%s%u", pcSide, pcKind, i);
        acId[sizeof(acId) - 1] = 0;
        if (FocDialog::Control(siDialog, acId) < 0)
        {
            break;
        }
        const Row* const p = uFrom + i < uRows ? &pRows[uFrom + i] : 0;
        char acName[64];
        _snprintf(acName, sizeof(acName), "IDC_%s_%s_NAME%u", pcSide, pcKind, i);
        acName[sizeof(acName) - 1] = 0;
        FocDialog::Show(siDialog, acId, p != 0);
        if (bNames && FocDialog::Control(siDialog, acName) >= 0)
        {
            FocDialog::Show(siDialog, acName, p != 0);
        }
        wchar_t acCount[16] = L"";
        if (p && p->uCount > 1)
        {
            _snwprintf(acCount, 15, L"%u", p->uCount);
            acCount[15] = 0;
        }
        FocDialog::ImageText(siDialog, acId, acCount);
        if (!p)
        {
            continue;
        }
        char acIcon[96];
        TypeIcon(p->uType, acIcon, sizeof(acIcon));
        FocDialog::SetImage(siDialog, acId, acIcon);
        FocDialog::ImageFrame(siDialog, acId, false);
        if (bNames)
        {
            wchar_t acLabel[kMaxLabel];
            Label(p->uType, acLabel, kMaxLabel);
            FocDialog::SetText(siDialog, acName, acLabel);
        }
    }
    return i;
}

const FocDialog::Gadget* GadgetOf(const char* pcId)
{
    const FocDialog::Dialog* const pDialog = FocDialog::At((unsigned int)siDialog);
    for (unsigned int i = 0; pDialog && i < pDialog->uGadgets; ++i)
    {
        const FocDialog::Gadget* const p = FocDialog::GadgetAt(pDialog->uFirst + i);
        if (p && p->pcId && strcmp(p->pcId, pcId) == 0)
        {
            return p;
        }
    }
    return 0;
}

void OnScroll(int, const char* pcId, int iValue)
{
    const unsigned int s = strstr(pcId, "ENEMY") ? 1 : 0;
    Put(kapcSides[s], "UNIT", true, sakSides[s].akUnits, sakSides[s].uUnits, (unsigned int)iValue);
}

void FillSide(const GalacticConflicts::Summary& kSummary, unsigned int s)
{
    SideRows& r = sakSides[s];
    BuildRows(kSummary, s, r);
    Put(kapcSides[s], "HERO", false, r.akHeroes, r.uHeroes, 0);
    const unsigned int uSlots = Put(kapcSides[s], "UNIT", true, r.akUnits, r.uUnits, 0);
    char acFirst[64];
    char acBar[64];
    _snprintf(acFirst, sizeof(acFirst), "IDC_%s_UNIT0", kapcSides[s]);
    _snprintf(acBar, sizeof(acBar), "IDC_%s_SCROLLBAR", kapcSides[s]);
    acFirst[sizeof(acFirst) - 1] = 0;
    acBar[sizeof(acBar) - 1] = 0;
    const FocDialog::Gadget* const pFirst = GadgetOf(acFirst);
    const FocDialog::Gadget* const pBar = GadgetOf(acBar);
    int aiOver[4] = {};
    if (pFirst && pBar)
    {
        aiOver[0] = pFirst->iX;
        aiOver[1] = pBar->iY;
        aiOver[2] = pBar->iX - pFirst->iX;
        aiOver[3] = pBar->iH;
    }
    FocDialog::Scroll(siDialog, acBar, (int)r.uUnits - (int)uSlots, OnScroll, pFirst && pBar ? aiOver : 0);
    char acLine[2048];
    int iAt = _snprintf(acLine, sizeof(acLine), "galactic summary %u %s heroes %u units %u slots %u", kSummary.uSerial,
                        kapcSides[s], r.uHeroes, r.uUnits, uSlots);
    for (unsigned int k = 0; k < r.uHeroes + r.uUnits && iAt > 0 && (size_t)iAt < sizeof(acLine) - 96; ++k)
    {
        const Row& kRow = k < r.uHeroes ? r.akHeroes[k] : r.akUnits[k - r.uHeroes];
        char acIcon[96];
        TypeIcon(kRow.uType, acIcon, sizeof(acIcon));
        const int iWrote = _snprintf(acLine + iAt, sizeof(acLine) - (size_t)iAt, " %s%s x%u icon %s",
                                     k < r.uHeroes ? "hero " : "", FocDatabase::Name(kRow.uType), kRow.uCount,
                                     acIcon[0] ? acIcon : "-");
        iAt = iWrote < 0 ? (int)sizeof(acLine) : iAt + iWrote;
    }
    acLine[sizeof(acLine) - 1] = 0;
    LOG(LogEaw, Inform, "%s", acLine);
}

void OnContinue(int)
{
    FocUiSummary::Continue();
}

void Fill(const GalacticConflicts::Summary& kSummary)
{
    wchar_t acText[kMaxLabel];
    Localized(kSummary.bWon ? "TEXT_WIN_BATTLE" : "TEXT_LOST_BATTLE", kSummary.bWon ? L"Victory!" : L"Defeat!", acText,
              kMaxLabel);
    FocDialog::SetText(siDialog, "IDC_TITLE_STATIC", acText);
    wchar_t acTime[kMaxLabel];
    Localized("TEXT_BATTLE_TIME", L"Battle Time:", acTime, kMaxLabel);
    _snwprintf(acText, kMaxLabel - 1, L"%s 00:00:00", acTime);
    acText[kMaxLabel - 1] = 0;
    FocDialog::SetText(siDialog, "IDC_TIME_STATIC", acText);
    char acPlanetId[96];
    const FocDatabase::Object uPlanetType = GalacticSim::Planet(kSummary.uPlanet).uType;
    FocNumbers::Trim(FocDatabase::Get(uPlanetType, "Text_ID"), acPlanetId, sizeof(acPlanetId));
    wchar_t acPlanetName[96];
    const char* const pcPlanet = GalacticSim::PlanetName(kSummary.uPlanet);
    unsigned int u = 0;
    for (; pcPlanet && pcPlanet[u] && u + 1 < 96; ++u)
    {
        acPlanetName[u] = (wchar_t)(unsigned char)pcPlanet[u];
    }
    acPlanetName[u] = 0;
    Localized(acPlanetId, acPlanetName, acText, kMaxLabel);
    FocDialog::SetText(siDialog, "IDC_BATTLE_END_PLANET_STATIC", acText);
    for (unsigned int i = 0; i < sizeof(kapcHidden) / sizeof(kapcHidden[0]); ++i)
    {
        FocDialog::Show(siDialog, kapcHidden[i], false);
    }
    for (unsigned int i = 0; i < sizeof(kapcArrows) / sizeof(kapcArrows[0]); ++i)
    {
        FocDialog::SetImage(siDialog, kapcArrows[i], "i_tree_arrow_right.tga");
        FocDialog::ImageFrame(siDialog, kapcArrows[i], false);
    }
    const int iLocal = GalacticSim::Local();
    const FocDatabase::Object uFaction =
        iLocal >= 0 ? GalacticSim::Player((unsigned int)iLocal).uFaction : FocDatabase::kNone;
    const bool bCollects =
        uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false);
    const bool bBounty = kSummary.fBounty >= 1.0f || bCollects;
    if (bBounty)
    {
        wchar_t acFormat[kMaxLabel];
        Localized("TEXT_SUMMARY_BOUNTY_COLLECTED", L"Salvage collected: $ %d", acFormat, kMaxLabel);
        wchar_t acValue[32];
        _snwprintf(acValue, 31, L"%d", (int)kSummary.fBounty);
        acValue[31] = 0;
        const wchar_t* const pcAt = wcsstr(acFormat, L"%d");
        if (pcAt)
        {
            const size_t uHead = (size_t)(pcAt - acFormat);
            _snwprintf(acText, kMaxLabel - 1, L"%.*s%s%s", (int)uHead, acFormat, acValue, pcAt + 2);
        }
        else
        {
            wcsncpy(acText, acFormat, kMaxLabel - 1);
        }
        acText[kMaxLabel - 1] = 0;
        FocDialog::SetText(siDialog, "IDC_STATIC_BOUNTY", acText);
        FocDialog::Show(siDialog, "IDC_STATIC_BOUNTY", true);
    }
    for (unsigned int s = 0; s < kSides; ++s)
    {
        FillSide(kSummary, s);
    }
    Localized("TEXT_BUTTON_RETURN_TO_GALACTIC", L"", acText, kMaxLabel);
    if (acText[0])
    {
        FocDialog::SetText(siDialog, "IDC_CONTINUE_BUTTON", acText);
    }
    FocDialog::OnPress(siDialog, "IDC_CONTINUE_BUTTON", OnContinue);
    LOG(LogEaw, Inform, "galactic summary open %u planet %s layer %s winner %s %s bounty %.9g collects %d shown %d",
        kSummary.uSerial, GalacticSim::PlanetName(kSummary.uPlanet), GalacticConflicts::LayerName(kSummary.uLayer),
        GalacticSim::PlayerName(kSummary.iWinner), kSummary.bWon ? "won" : "lost", kSummary.fBounty, bCollects ? 1 : 0,
        bBounty ? 1 : 0);
    LOG(LogEaw, Inform, "galactic event music_battle_%s", kSummary.bWon ? "won" : "lost");
}
}

void FocUiSummary::Update(bool bEnter, bool bSpace)
{
    const bool bEnterEdge = bEnter && !sbEnterDown;
    const bool bSpaceEdge = bSpace && !sbSpaceDown;
    sbEnterDown = bEnter;
    sbSpaceDown = bSpace;
    if (sbOpen && !FocDialog::IsOpen(siDialog))
    {
        LOG(LogEaw, Warning, "galactic summary %u: the dialog was closed without Continue", suSerial);
        sbOpen = false;
    }
    if (sbOpen)
    {
        if (bEnterEdge || bSpaceEdge)
        {
            Continue();
        }
        return;
    }
    if (!GalacticSim::Running() || !GalacticConflicts::Summaries())
    {
        return;
    }
    const GalacticConflicts::Summary& kSummary = GalacticConflicts::SummaryAt(0);
    if (kSummary.bWaiting || (sbClosed && kSummary.uSerial == suClosed))
    {
        return;
    }
    siDialog = FocDialog::Open(kDialog);
    if (siDialog < 0)
    {
        LOG(LogEaw, Error, "galactic summary %u: %s cannot open, closing it unseen", kSummary.uSerial, kDialog);
        GalacticSim::Command kCommand = {};
        kCommand.uKind = GalacticSim::kCmdSummaryClosed;
        kCommand.aiArg[0] = (int)kSummary.uSerial;
        kCommand.aiArg[3] = GalacticSim::Local();
        if (GalacticSim::Push(kCommand))
        {
            sbClosed = true;
            suClosed = kSummary.uSerial;
        }
        return;
    }
    sbOpen = true;
    suSerial = kSummary.uSerial;
    Fill(kSummary);
}

bool FocUiSummary::Continue()
{
    if (!sbOpen)
    {
        return false;
    }
    GalacticSim::Command kCommand;
    memset(&kCommand, 0, sizeof(kCommand));
    kCommand.uKind = GalacticSim::kCmdSummaryClosed;
    kCommand.aiArg[0] = (int)suSerial;
    kCommand.aiArg[3] = GalacticSim::Local();
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "galactic summary %u: the close command was refused, the summary stays open", suSerial);
        return true;
    }
    LOG(LogEaw, Inform, "galactic summary continue %u", suSerial);
    FocDialog::Close(siDialog);
    sbOpen = false;
    sbClosed = true;
    suClosed = suSerial;
    return true;
}

void FocUiSummary::Release()
{
    if (sbOpen)
    {
        FocDialog::Close(siDialog);
    }
    siDialog = -1;
    sbOpen = false;
    sbClosed = false;
    suSerial = 0;
    suClosed = 0;
    sbEnterDown = false;
    sbSpaceDown = false;
}
