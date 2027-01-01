#include "FocUiScore.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include <random>

#include "FocDialog.h"
#include "FocLuaScoring.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticVictory.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char kDialog[] = "IDD_CAMPAIGN_SCORE_DIALOG";
const unsigned int kMaxLabel = 1024;
const unsigned int kStats = 4;
const char* const kapcStats[kStats] = { "IDC_TITLE_STATIC", "IDC_MILITARY_EFFICIENCY_STATIC",
                                        "IDC_CONQUEST_EFFICIENCY_STATIC", "IDC_KILL_EFFICIENCY_STATIC" };

int siDialog = -1;
bool sbShown;
bool sbOpen;
bool sbQuit;
bool sbEnterDown;
bool sbSpaceDown;
std::mt19937_64 skPresentation;

struct Value
{
    bool bOk;
    double dScore;
    char acScore[256];
};

Value sakValues[kStats];
unsigned int suValues;

void Translate(const char* pcKey, wchar_t* pcOut, unsigned int uMax)
{
    pcOut[0] = 0;
    char acKey[256];
    FocNumbers::Trim(pcKey, acKey, sizeof(acKey));
    if (!acKey[0])
    {
        return;
    }
    unsigned int uLength = 0;
    const wchar_t* const pc = FocText::Find(acKey, &uLength);
    if (pc && uLength)
    {
        uLength = uLength < uMax - 1 ? uLength : uMax - 1;
        wmemcpy(pcOut, pc, uLength);
        pcOut[uLength] = 0;
        return;
    }
    const char* pcFrom = strncmp(acKey, "TEXT_", 5) == 0 ? acKey + 5 : acKey;
    unsigned int u = 0;
    for (; pcFrom[u] && u + 1 < uMax; ++u)
    {
        pcOut[u] = pcFrom[u] == '_' ? L' ' : (wchar_t)(unsigned char)pcFrom[u];
    }
    pcOut[u] = 0;
}

void OnQuit(int)
{
    sbQuit = true;
    LOG(LogEaw, Inform, "galactic score quit");
}

bool Gather()
{
    const int iLocal = GalacticSim::Local();
    for (; suValues < kStats; ++suValues)
    {
        Value& rValue = sakValues[suValues];
        memset(&rValue, 0, sizeof(rValue));
        const FocLuaScoring::Stat eStat =
            iLocal >= 0 ? FocLuaScoring::StatForControl(iLocal, kapcStats[suValues], &rValue.dScore, rValue.acScore,
                                                        sizeof(rValue.acScore))
                        : FocLuaScoring::kStatFailed;
        if (eStat == FocLuaScoring::kStatLater)
        {
            return false;
        }
        rValue.bOk = eStat == FocLuaScoring::kStatOk;
    }
    return true;
}

void Fill()
{
    const int iLocal = GalacticSim::Local();
    const int iWinner = GalacticVictory::Winner();
    const bool bWon = iLocal >= 0 && iWinner == iLocal;
    const FocDatabase::Object uFaction =
        iLocal >= 0 ? GalacticSim::Player((unsigned int)iLocal).uFaction : FocDatabase::kNone;
    wchar_t acText[kMaxLabel];
    FocDialog::Show(siDialog, "IDC_DIALOG_CLOSE_BUTTON", false);
    Translate(bWon ? "TEXT_VICTORY" : "TEXT_DEFEAT", acText, kMaxLabel);
    FocDialog::SetText(siDialog, "IDC_VICTORY_STATIC", acText);
    const char* const pcListKey =
        uFaction != FocDatabase::kNone ? FocDatabase::Get(uFaction, bWon ? "Victory_Text" : "Defeat_Text") : 0;
    Translate(pcListKey, acText, kMaxLabel);
    const wchar_t* const pcList = acText;
    FocDialog::SetTextList(siDialog, "IDC_VICTORY_LIST", &pcList, 1);
    int aiValues[kStats] = { -1, -1, -1, -1 };
    char acTitle[256] = "";
    for (unsigned int i = 0; i < kStats; ++i)
    {
        const double dScore = sakValues[i].dScore;
        const char* const pcScore = sakValues[i].acScore;
        const bool bOk = sakValues[i].bOk;
        const bool bText = bOk && pcScore[0] != 0;
        if (i == 0)
        {
            Translate(bText ? pcScore : "", acText, kMaxLabel);
            strncpy(acTitle, bText ? pcScore : "", sizeof(acTitle) - 1);
            acTitle[sizeof(acTitle) - 1] = 0;
        }
        else if (bOk && !bText)
        {
            const double dPercent = dScore * 100.0;
            aiValues[i] = dPercent >= 100.0 ? 100 : dPercent > 0.0 ? (int)dPercent : 0;
            _snwprintf(acText, kMaxLabel - 1, L"%d", aiValues[i]);
            acText[kMaxLabel - 1] = 0;
        }
        else
        {
            wcscpy(acText, L"0%");
        }
        FocDialog::SetText(siDialog, kapcStats[i], acText);
    }
    char acTag[32];
    _snprintf(acTag, sizeof(acTag), "%s%s", (skPresentation() & 1u) == 0 ? "Space_" : "Land_",
              bWon ? "Win_Image" : "Lose_Image");
    acTag[sizeof(acTag) - 1] = 0;
    char acImage[128] = "";
    if (uFaction != FocDatabase::kNone)
    {
        FocNumbers::Trim(FocDatabase::Get(uFaction, acTag), acImage, sizeof(acImage));
    }
    if (acImage[0])
    {
        FocDialog::SetImage(siDialog, "IDC_BATTLE_VICTORY_IMAGE", acImage);
    }
    FocDialog::ImageFrame(siDialog, "IDC_BATTLE_VICTORY_IMAGE", false);
    Translate("TEXT_BUTTON_MAIN_MENU", acText, kMaxLabel);
    FocDialog::SetText(siDialog, "IDC_QUIT_BUTTON", acText);
    FocDialog::OnPress(siDialog, "IDC_QUIT_BUTTON", OnQuit);
    LOG(LogEaw, Inform, "galactic score %s %s military %d conquest %d kill %d", bWon ? "victory" : "defeat",
        GalacticSim::PlayerName(iWinner), aiValues[1], aiValues[2], aiValues[3]);
    LOG(LogEaw, Inform, "galactic score kind %u frame %u local %s title %s list %s image %s %s",
        GalacticVictory::Kind(), GalacticVictory::FoundFrame(), GalacticSim::PlayerName(iLocal),
        acTitle[0] ? acTitle : "-", pcListKey ? pcListKey : "-", acTag, acImage[0] ? acImage : "-");
}
}

void FocUiScore::Seed(bool bRunSeed, unsigned int uSeed)
{
    skPresentation.seed(bRunSeed ? uSeed ^ 0x9E3779B9u : std::random_device()());
}

void FocUiScore::Update(bool bEnter, bool bSpace)
{
    const bool bEnterEdge = bEnter && !sbEnterDown;
    const bool bSpaceEdge = bSpace && !sbSpaceDown;
    sbEnterDown = bEnter;
    sbSpaceDown = bSpace;
    if (sbOpen && !FocDialog::IsOpen(siDialog))
    {
        LOG(LogEaw, Warning, "galactic score: the dialog was closed without Quit");
        sbOpen = false;
    }
    if (sbOpen && (bEnterEdge || bSpaceEdge))
    {
        OnQuit(0);
    }
    if (sbShown || !GalacticSim::Running() || !GalacticVictory::Found())
    {
        return;
    }
    if (!Gather())
    {
        return;
    }
    sbShown = true;
    siDialog = FocDialog::Open(kDialog);
    if (siDialog < 0)
    {
        LOG(LogEaw, Error, "galactic score: %s cannot open", kDialog);
        return;
    }
    sbOpen = true;
    Fill();
}

bool FocUiScore::Open()
{
    return sbOpen;
}

bool FocUiScore::Quitting()
{
    const bool bQuit = sbQuit;
    sbQuit = false;
    return bQuit;
}

void FocUiScore::Release()
{
    if (sbOpen)
    {
        FocDialog::Close(siDialog);
    }
    siDialog = -1;
    suValues = 0;
    sbShown = false;
    sbOpen = false;
    sbQuit = false;
    sbEnterDown = false;
    sbSpaceDown = false;
}
