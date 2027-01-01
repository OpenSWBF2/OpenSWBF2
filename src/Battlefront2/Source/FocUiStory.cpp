#include <math.h>
#include <string.h>
#include <wchar.h>

#include "FocDialog.h"
#include "FocUiStory.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticVictory.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char* const kDialog = "IDD_STORY_SUMMARY_DIALOG";
const char* const kOfferDialog = "IDD_STORY_DIALOG";
const char* const kAccept = "IDC_STORY_DIALOG_ACCEPT";
const char* const kCancel = "IDC_STORY_DIALOG_CANCEL";
const unsigned int kMaxLines = 512;
using FocUiStory::kMaxLine;
using FocUiStory::Localized;
const unsigned int kMaxChars = 64 * 1024;
const unsigned int kWhite = 0xFFFFFFFFu;

struct Lines
{
    wchar_t ac[kMaxChars];
    const wchar_t* apc[kMaxLines];
    unsigned int auTop[kMaxLines];
    unsigned int auBottom[kMaxLines];
    unsigned int uChars;
    unsigned int uLines;
    bool bFull;
};

GalacticStory::Chapter skChapter;
Lines skNames;
Lines skRecap;
unsigned int sauGoals[GalacticStory::kMaxGoals];
unsigned int suGoals;
int siDialog = -1;
unsigned int suSerial;
bool sbOpen;
bool sbClosed;
unsigned int suClosed;
unsigned int suOffer;
unsigned int suAnswered;
bool sbCompleted;
unsigned int suPlaying;
unsigned int suStep;
double sdWait;
unsigned int suRgba;
char sacVariable[GalacticStory::kNameSize];
bool sbFailed;
bool sbStopped;
bool sbEnterDown;
bool sbSpaceDown;
unsigned int suLongTexts;

void Clear(Lines& k)
{
    k.uChars = k.uLines = 0;
    k.bFull = false;
}

void Put(wchar_t* pcOut, unsigned int* puLength, const wchar_t* pc, unsigned int uLength)
{
    for (unsigned int i = 0; i < uLength && *puLength + 1 < kMaxLine; ++i)
    {
        pcOut[(*puLength)++] = pc[i];
    }
    pcOut[*puLength] = 0;
}

void PutKey(wchar_t* pcOut, unsigned int* puLength, const char* pcKey)
{
    unsigned int uText = 0;
    const wchar_t* const pcText = pcKey[0] ? FocText::Find(pcKey, &uText) : 0;
    if (pcText)
    {
        Put(pcOut, puLength, pcText, uText);
        return;
    }
    for (const char* pc = pcKey; *pc; ++pc)
    {
        const wchar_t ch = (wchar_t)(unsigned char)*pc;
        Put(pcOut, puLength, &ch, 1);
    }
}

void PutVariable(wchar_t* pcOut, unsigned int* puLength, const char* pcName)
{
    for (unsigned int c = 0; c < FocDatabase::Constants; ++c)
    {
        const FocDatabase::Object uObject = FocDatabase::Find((FocDatabase::Catalog)c, pcName);
        if (uObject != FocDatabase::kNone)
        {
            char acKey[GalacticStory::kNameSize];
            FocNumbers::Trim(FocDatabase::Get(uObject, "Text_ID"), acKey, sizeof(acKey));
            PutKey(pcOut, puLength, acKey);
            return;
        }
    }
    PutKey(pcOut, puLength, pcName);
}

void AddLine(Lines& k, const wchar_t* pc, unsigned int uLength, unsigned int uTop, unsigned int uBottom)
{
    if (k.uLines >= kMaxLines || k.uChars + uLength + 1 > kMaxChars)
    {
        if (!k.bFull)
        {
            k.bFull = true;
            LOG(LogEaw, Warning, "galactic story window: the text stops after %u lines and %u characters", k.uLines,
                k.uChars);
        }
        return;
    }
    wchar_t* const pcTo = k.ac + k.uChars;
    wmemcpy(pcTo, pc, uLength);
    pcTo[uLength] = 0;
    k.uChars += uLength + 1;
    k.apc[k.uLines] = pcTo;
    k.auTop[k.uLines] = uTop;
    k.auBottom[k.uLines++] = uBottom;
}

void ShowLines(const char* pcId, const Lines& k)
{
    FocDialog::SetTextList(siDialog, pcId, k.apc, k.uLines);
    FocDialog::SetTextColours(siDialog, pcId, k.auTop, k.uLines, k.auBottom);
}

bool Send(unsigned int uKind, unsigned int uSerial, bool bAccept = false)
{
    GalacticSim::Command kCommand = {};
    kCommand.uKind = uKind;
    kCommand.aiArg[0] = (int)uSerial;
    kCommand.aiArg[1] = bAccept ? 1 : 0;
    kCommand.aiArg[3] = GalacticSim::Local();
    return GalacticSim::Push(kCommand);
}

void Play()
{
    for (; suStep < skChapter.uSteps && sdWait <= 0.0; ++suStep)
    {
        const GalacticStory::DialogStep& k = skChapter.akSteps[suStep];
        wchar_t acText[kMaxLine];
        unsigned int uText = 0;
        switch (k.uKind)
        {
        case GalacticStory::kStepTitle:
            Localized(k.acName, "", acText);
            FocDialog::SetText(siDialog, "IDC_STATIC", acText);
            break;
        case GalacticStory::kStepText:
            uText = Localized(k.acName, sacVariable, acText);
            AddLine(skRecap, acText, uText, suRgba, suRgba);
            break;
        case GalacticStory::kStepColour:
            suRgba = k.uRgba;
            break;
        case GalacticStory::kStepNewline:
            for (int i = 0; i < k.iValue; ++i)
            {
                AddLine(skRecap, L" ", 1, suRgba, suRgba);
            }
            break;
        case GalacticStory::kStepWait:
            sdWait += (double)k.iValue / 1000.0;
            break;
        case GalacticStory::kStepImage:
            LOG(LogEaw, Inform, "galactic story picture %s%s", k.acName,
                !suOffer || FocDialog::SetImage(siDialog, "IDC_IMAGE", k.acName) ? "" : " is missing");
            break;
        case GalacticStory::kStepClearText:
        case GalacticStory::kStepExtraText:
        case GalacticStory::kStepPause:
        case GalacticStory::kStepWaitSpeech:
            break;
        default:
            LOG(LogEaw, Inform, "galactic event story_%s %s %d (phase 89)", GalacticStory::StepName(k.uKind), k.acName,
                k.iValue);
            break;
        }
    }
    ShowLines(suOffer ? "IDC_STORY_TEXT" : "IDC_STORY_RECAP", skRecap);
}

void Start(const GalacticStory::Goal& kGoal)
{
    suStep = 0;
    sdWait = 0.0;
    suRgba = kWhite;
    strcpy_s(sacVariable, kGoal.acVariable);
    Clear(skRecap);
    FocDialog::SetText(siDialog, "IDC_STATIC", L"");
    GalacticStory::LoadGoal(kGoal, &skChapter);
    Play();
}

void Select(const GalacticStory::Goal& kGoal)
{
    suPlaying = kGoal.uSerial;
    Start(kGoal);
    LOG(LogEaw, Inform, "galactic story window %u: goal %u %s chapter %d of %s, %u steps", suSerial, kGoal.uSerial,
        kGoal.acTag, kGoal.iChapter, kGoal.acDialog, skChapter.uSteps);
    if (!kGoal.bRead && !Send(GalacticSim::kCmdStoryRead, kGoal.uSerial))
    {
        LOG(LogEaw, Warning, "galactic story window %u: the read command for goal %u was refused", suSerial,
            kGoal.uSerial);
    }
}

void OnGoal(int, const char*, int iLine)
{
    const GalacticStory::Goal* const p =
        iLine >= 0 && (unsigned int)iLine < suGoals ? GalacticStory::FindGoal(sauGoals[iLine]) : 0;
    if (p && p->uSerial != suPlaying)
    {
        Select(*p);
    }
}

unsigned int Dimmed(unsigned int uRgba)
{
    unsigned int uOut = 0;
    for (int c = 24; c >= 0; c -= 8)
    {
        uOut = (uOut << 8) | ((uRgba >> c) & 0xFF) * 66u / 100u;
    }
    return uOut;
}

void FillGoals()
{
    Clear(skNames);
    suGoals = 0;
    suPlaying = 0;
    unsigned int uAuthored = 0;
    bool bAuthored = false;
    int iNewest = -1;
    for (unsigned int i = 0; i < GalacticStory::Goals(); ++i)
    {
        const GalacticStory::Goal& k = GalacticStory::GoalAt(i);
        if (!GalacticStory::Sees(GalacticSim::Local(), k) || k.bCompleted != sbCompleted)
        {
            continue;
        }
        GalacticStory::LoadGoal(k, &skChapter);
        for (unsigned int s = 0; s < skChapter.uSteps && skChapter.akSteps[s].uKind != GalacticStory::kStepText; ++s)
        {
            if (skChapter.akSteps[s].uKind == GalacticStory::kStepColour)
            {
                uAuthored = skChapter.akSteps[s].uRgba;
                bAuthored = true;
            }
        }
        const bool bDim = k.bRead || k.bCompleted;
        const unsigned int uTop = bAuthored ? (bDim ? Dimmed(uAuthored) : uAuthored) : bDim ? 0x808080FFu : 0x8080FFFFu;
        wchar_t acName[kMaxLine];
        const unsigned int uName = Localized(GalacticStory::GoalLine(k, skChapter), k.acVariable, acName);
        AddLine(skNames, acName, uName, uTop, k.bRead && !k.bCompleted ? 0xACACFFFFu : uTop);
        if (iNewest < 0 || k.uSerial > sauGoals[iNewest])
        {
            iNewest = (int)suGoals;
        }
        sauGoals[suGoals++] = k.uSerial;
    }
    ShowLines("IDC_GOAL_LIST", skNames);
    FocDialog::OnLine(siDialog, "IDC_GOAL_LIST", iNewest, OnGoal);
    if (iNewest >= 0)
    {
        Select(*GalacticStory::FindGoal(sauGoals[iNewest]));
        return;
    }
    skChapter.uSteps = 0;
    suStep = 0;
    Clear(skRecap);
    FocDialog::SetText(siDialog, "IDC_STATIC", L"");
    ShowLines("IDC_STORY_RECAP", skRecap);
}

void OnTab(int, const char*, int iTab)
{
    sbCompleted = iTab == 1;
    FillGoals();
}

void OnClose(int)
{
    FocUiStory::Close();
}

void Fail(const char* pcDialog)
{
    sbFailed = true;
    LOG(LogEaw, Error, "galactic story: %s cannot open, no story dialogs for the rest of this conquest", pcDialog);
}

void Open(unsigned int uSerial)
{
    suSerial = uSerial;
    siDialog = FocDialog::Open(kDialog);
    if (siDialog < 0)
    {
        Fail(kDialog);
        return;
    }
    sbOpen = true;
    sbCompleted = false;
    FocDialog::Show(siDialog, "IDC_SUMMARY_DIALOG_ABANDON", false);
    FocDialog::Show(siDialog, "IDC_DIALOG_CLOSE_BUTTON", false);
    const char* const kapcTabs[2] = { "IDC_RADIO_ACTIVE", "IDC_RADIO_COMPLETED" };
    const bool bTabs = FocDatabase::GetBool(GalacticSim::Start().uCampaign, "Show_Completed_Tab", true);
    FocDialog::Show(siDialog, kapcTabs[0], bTabs);
    FocDialog::Show(siDialog, kapcTabs[1], bTabs);
    FocDialog::Radios(siDialog, kapcTabs, 2, 0, OnTab);
    FocDialog::OnPress(siDialog, "IDC_SUMMARY_DIALOG_CLOSE_BUTTON", OnClose);
    FillGoals();
    LOG(LogEaw, Inform, "galactic story window %u shown with %u goals", suSerial, suGoals);
}

void Answer(bool bAccept)
{
    if (!Send(GalacticSim::kCmdStoryOffer, suOffer, bAccept))
    {
        LOG(LogEaw, Warning, "galactic story offer %u: the answer was refused, the dialog stays open", suOffer);
        return;
    }
    LOG(LogEaw, Inform, "galactic story offer %u: the player %s", suOffer, bAccept ? "accepts" : "cancels");
    FocDialog::Close(siDialog);
    suAnswered = suOffer;
    suOffer = 0;
}

void OnAccept(int)
{
    Answer(true);
}

void OnCancel(int)
{
    Answer(false);
}

void OpenOffer(const GalacticStory::Offer& kOffer)
{
    const GalacticStory::Goal* const pGoal = GalacticStory::FindGoal(kOffer.uGoal);
    siDialog = pGoal ? FocDialog::Open(kOfferDialog) : -1;
    if (siDialog < 0)
    {
        Fail(kOfferDialog);
        return;
    }
    suOffer = kOffer.uSerial;
    FocDialog::Show(siDialog, "IDC_DIALOG_CLOSE_BUTTON", false);
    FocDialog::Show(siDialog, "IDC_STORY_DIALOG_CLOSE_BUTTON", false);
    FocDialog::OnPress(siDialog, kAccept, OnAccept);
    FocDialog::OnPress(siDialog, kCancel, OnCancel);
    Start(*pGoal);
    LOG(LogEaw, Inform, "galactic story offer %u shown for %s", suOffer, pGoal->acDialog);
}
}

unsigned int FocUiStory::Localized(const char* pcKey, const char* pcVariable, wchar_t* pcOut)
{
    wchar_t acText[kMaxLine];
    unsigned int uText = 0;
    acText[0] = 0;
    PutKey(acText, &uText, pcKey);
    bool bUsed = pcVariable[0] == 0;
    unsigned int uOut = 0;
    pcOut[0] = 0;
    for (unsigned int i = 0; i < uText; ++i)
    {
        if (acText[i] == L'%' && acText[i + 1] == L'%')
        {
            ++i;
        }
        else if (acText[i] == L'%' && !bUsed)
        {
            unsigned int uEnd = i + 1;
            while (acText[uEnd] == L'-' || acText[uEnd] == L'l' || (acText[uEnd] >= L'0' && acText[uEnd] <= L'9'))
            {
                ++uEnd;
            }
            if (acText[uEnd] == L's' || acText[uEnd] == L'S')
            {
                PutVariable(pcOut, &uOut, pcVariable);
                bUsed = true;
                i = uEnd;
                continue;
            }
        }
        Put(pcOut, &uOut, acText + i, 1);
    }
    if ((uText + 1 == kMaxLine || uOut + 1 == kMaxLine) &&
        GalacticStory::FirstOrDoubling(suLongTexts, GalacticStory::kShownLines))
    {
        LOG(LogEaw, Warning, "galactic story text: %s is cut to %u characters (%u cut so far)", pcKey, kMaxLine - 1,
            suLongTexts);
    }
    return uOut;
}

void FocUiStory::Update(float fSeconds, bool bEnter, bool bSpace)
{
    const bool bPress = (bEnter && !sbEnterDown) || (bSpace && !sbSpaceDown);
    sbEnterDown = bEnter;
    sbSpaceDown = bSpace;
    const GalacticStory::Window* const pWindow = GalacticStory::OpenedWindow();
    if (sbOpen && (!pWindow || pWindow->uSerial != suSerial || !FocDialog::IsOpen(siDialog)))
    {
        LOG(LogEaw, Warning, "galactic story window %u: closed without its button", suSerial);
        FocDialog::Close(siDialog);
        sbOpen = false;
    }
    const GalacticStory::Offer* const pOffer = GalacticStory::PendingOffer();
    if (suOffer && (!pOffer || pOffer->uSerial != suOffer || !FocDialog::IsOpen(siDialog)))
    {
        LOG(LogEaw, Warning, "galactic story offer %u: closed without an answer", suOffer);
        FocDialog::Close(siDialog);
        suOffer = 0;
    }
    if (sbOpen || suOffer)
    {
        if (bPress)
        {
            Close();
            return;
        }
        if (suStep < skChapter.uSteps)
        {
            sdWait -= fSeconds > 0.0f ? (double)fSeconds : 0.0;
            if (sdWait <= 0.0)
            {
                Play();
            }
        }
        return;
    }
    if (sbFailed)
    {
        sbStopped = sbStopped || Send(GalacticSim::kCmdStoryNoDialogs, 0);
        return;
    }
    if (GalacticConflicts::Summaries() || GalacticVictory::Found())
    {
        return;
    }
    if (pWindow && !(sbClosed && pWindow->uSerial == suClosed))
    {
        Open(pWindow->uSerial);
    }
    else if (!pWindow && pOffer && pOffer->uSerial != suAnswered && pOffer->iPlayer == GalacticSim::Local())
    {
        OpenOffer(*pOffer);
    }
}

bool FocUiStory::Close()
{
    if (suOffer)
    {
        Answer(true);
        return true;
    }
    if (!sbOpen)
    {
        return false;
    }
    if (!Send(GalacticSim::kCmdStoryClosed, suSerial))
    {
        LOG(LogEaw, Warning, "galactic story window %u: the close command was refused, the window stays open", suSerial);
        return true;
    }
    LOG(LogEaw, Inform, "galactic story window %u closed by the player", suSerial);
    FocDialog::Close(siDialog);
    sbOpen = false;
    sbClosed = true;
    suClosed = suSerial;
    return true;
}

bool FocUiStory::IsOpen()
{
    return sbOpen || suOffer;
}

void FocUiStory::Release()
{
    if (sbOpen || suOffer)
    {
        FocDialog::Close(siDialog);
    }
    siDialog = -1;
    sbOpen = sbClosed = sbCompleted = sbFailed = sbStopped = false;
    suSerial = suClosed = suOffer = suAnswered = suPlaying = suGoals = suLongTexts = 0;
}
