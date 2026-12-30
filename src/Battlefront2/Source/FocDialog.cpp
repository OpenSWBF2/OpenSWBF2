#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "FocDialog.h"

#include "FocUi.h"
#include "FocUiStyle.h"
#include "GalacticMaterial.h"
#include "GalacticText.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocMtd.h"
#include "EawFL/FocText.h"
#include "EawFL/FocVfs.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using FocDialog::Dialog;
using FocDialog::Gadget;

const char kRcKey[] = "Data\\Resources\\GUIDialog\\GUIDialogs.rc";
const char kXmlKey[] = "DATA\\XML\\GUIDIALOGS.XML";
const unsigned int kMaxStatement = 2048;
const unsigned int kMaxArgs = 8;
const char* const kapcGalactic[] = { "IDD_BATTLE_END_DIALOG", "IDD_CAMPAIGN_SCORE_DIALOG" };

struct Arg
{
    const char* pc;
    size_t uLength;
};

char* spPool;
size_t suPool;
size_t suPoolCap;
Dialog* spDialogs;
unsigned int suDialogs;
Gadget* spGadgets;
unsigned int suGadgets;
unsigned int suDialogsRefused;
unsigned int suGadgetsRefused;
unsigned int suStatementsRefused;
unsigned int suRedefined;
FocDatabase::Node suTextures = FocDatabase::kNone;
FocDatabase::Node suFonts = FocDatabase::kNone;
bool sbLoaded;

bool IsSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f';
}

bool IsWord(char ch)
{
    return isalnum((unsigned char)ch) || ch == '_';
}

void Trim(const char** ppc, size_t* puLength)
{
    const char* pc = *ppc;
    size_t u = *puLength;
    while (u && IsSpace(*pc))
    {
        ++pc;
        --u;
    }
    while (u && IsSpace(pc[u - 1]))
    {
        --u;
    }
    *ppc = pc;
    *puLength = u;
}

const char* Intern(const char* pc, size_t uLength)
{
    if (suPool + uLength + 1 > suPoolCap)
    {
        return 0;
    }
    char* const pcOut = spPool + suPool;
    memcpy(pcOut, pc, uLength);
    pcOut[uLength] = 0;
    suPool += uLength + 1;
    return pcOut;
}

bool Same(const char* pc, size_t uLength, const char* pcWord)
{
    const size_t uWord = strlen(pcWord);
    return uLength == uWord && memcmp(pc, pcWord, uWord) == 0;
}

bool TrimmedIs(const char* pc, size_t uLength, const char* pcWord)
{
    Trim(&pc, &uLength);
    return Same(pc, uLength, pcWord);
}

int ParseInt(const char* pc, size_t uLength)
{
    size_t i = 0;
    while (i < uLength && IsSpace(pc[i]))
    {
        ++i;
    }
    bool bNegative = false;
    if (i < uLength && (pc[i] == '-' || pc[i] == '+'))
    {
        bNegative = pc[i] == '-';
        ++i;
    }
    long long llValue = 0;
    for (; i < uLength && pc[i] >= '0' && pc[i] <= '9'; ++i)
    {
        llValue = llValue * 10 + (pc[i] - '0');
        if (llValue > INT_MAX)
        {
            llValue = INT_MAX;
        }
    }
    return bNegative ? -(int)llValue : (int)llValue;
}

bool Digits(const char*& pc, const char* pcEnd, bool bSign, int* piOut)
{
    const char* const pcStart = pc;
    if (bSign && pc < pcEnd && *pc == '-')
    {
        ++pc;
    }
    const char* const pcDigits = pc;
    while (pc < pcEnd && *pc >= '0' && *pc <= '9')
    {
        ++pc;
    }
    if (pc == pcDigits)
    {
        return false;
    }
    *piOut = ParseInt(pcStart, (size_t)(pc - pcStart));
    return true;
}

void Spaces(const char*& pc, const char* pcEnd)
{
    while (pc < pcEnd && IsSpace(*pc))
    {
        ++pc;
    }
}

bool Comma(const char*& pc, const char* pcEnd)
{
    Spaces(pc, pcEnd);
    if (pc >= pcEnd || *pc != ',')
    {
        return false;
    }
    ++pc;
    Spaces(pc, pcEnd);
    return true;
}

bool MatchHeader(const char* pcLine, size_t uLength, Arg* pId, int aiNumbers[4])
{
    const char* pc = pcLine;
    const char* const pcEnd = pcLine + uLength;
    if (uLength < 4 || memcmp(pc, "IDD_", 4) != 0)
    {
        return false;
    }
    pc += 4;
    if (pc >= pcEnd || !IsWord(*pc))
    {
        return false;
    }
    while (pc < pcEnd && IsWord(*pc))
    {
        ++pc;
    }
    pId->pc = pcLine;
    pId->uLength = (size_t)(pc - pcLine);
    if (pc >= pcEnd || !IsSpace(*pc))
    {
        return false;
    }
    Spaces(pc, pcEnd);
    if (pcEnd - pc >= 9 && memcmp(pc, "DIALOGEX", 8) == 0 && IsSpace(pc[8]))
    {
        pc += 8;
    }
    else if (pcEnd - pc >= 6 && memcmp(pc, "DIALOG", 6) == 0)
    {
        pc += 6;
    }
    else
    {
        return false;
    }
    if (pc >= pcEnd || !IsSpace(*pc))
    {
        return false;
    }
    Spaces(pc, pcEnd);
    return Digits(pc, pcEnd, true, &aiNumbers[0]) && Comma(pc, pcEnd) && Digits(pc, pcEnd, true, &aiNumbers[1]) &&
           Comma(pc, pcEnd) && Digits(pc, pcEnd, false, &aiNumbers[2]) && Comma(pc, pcEnd) &&
           Digits(pc, pcEnd, false, &aiNumbers[3]);
}

bool FlushStart(const char* pcLine, size_t uLength)
{
    size_t i = 0;
    while (i < uLength && i < 4 && IsSpace(pcLine[i]))
    {
        ++i;
    }
    const size_t uCaps = i;
    while (i < uLength && pcLine[i] >= 'A' && pcLine[i] <= 'Z')
    {
        ++i;
    }
    return i > uCaps && i < uLength && IsSpace(pcLine[i]);
}

unsigned int Args(const char* pc, size_t uLength, Arg* pOut)
{
    unsigned int uArgs = 0;
    bool bQuoted = false;
    const char* pcCur = pc;
    for (size_t i = 0; i < uLength; ++i)
    {
        if (pc[i] == '"')
        {
            bQuoted = !bQuoted;
        }
        if (pc[i] == ',' && !bQuoted)
        {
            Arg k = { pcCur, (size_t)(pc + i - pcCur) };
            Trim(&k.pc, &k.uLength);
            if (uArgs < kMaxArgs)
            {
                pOut[uArgs] = k;
            }
            ++uArgs;
            pcCur = pc + i + 1;
        }
    }
    Arg k = { pcCur, (size_t)(pc + uLength - pcCur) };
    Trim(&k.pc, &k.uLength);
    if (k.uLength)
    {
        if (uArgs < kMaxArgs)
        {
            pOut[uArgs] = k;
        }
        ++uArgs;
    }
    return uArgs < kMaxArgs ? uArgs : kMaxArgs;
}

Arg Unquote(Arg k)
{
    if (k.uLength && k.pc[0] == '"')
    {
        ++k.pc;
        --k.uLength;
    }
    if (k.uLength && k.pc[k.uLength - 1] == '"')
    {
        --k.uLength;
    }
    return k;
}

unsigned int KindOf(const char* pc, size_t uLength)
{
    static const char* const kapcKinds[] = { "PUSHBUTTON", "DEFPUSHBUTTON", "LTEXT",   "CTEXT",
                                             "RTEXT",      "GROUPBOX",      "EDITTEXT", "COMBOBOX",
                                             "LISTBOX",    "SCROLLBAR",     "CONTROL" };
    for (unsigned int i = 0; i < FocDialog::kGadgetKinds; ++i)
    {
        if (Same(pc, uLength, kapcKinds[i]))
        {
            return i;
        }
    }
    return FocDialog::kGadgetKinds;
}

void Flush(const char* pcDialog, const char* pcStatement, size_t uLength)
{
    const char* pc = pcStatement;
    Trim(&pc, &uLength);
    size_t uWord = 0;
    while (uWord < uLength && IsWord(pc[uWord]))
    {
        ++uWord;
    }
    if (!uWord || uWord >= uLength || !IsSpace(pc[uWord]))
    {
        return;
    }
    const unsigned int uKind = KindOf(pc, uWord);
    if (uKind == FocDialog::kGadgetKinds)
    {
        return;
    }
    const char* pcRest = pc + uWord;
    size_t uRest = uLength - uWord;
    Trim(&pcRest, &uRest);
    Arg akArgs[kMaxArgs];
    const unsigned int uArgs = Args(pcRest, uRest, akArgs);
    const Arg kNone = { "", 0 };
    for (unsigned int i = uArgs; i < kMaxArgs; ++i)
    {
        akArgs[i] = kNone;
    }
    Arg kText = kNone;
    Arg kId = kNone;
    Arg kClass = kNone;
    Arg kStyle = kNone;
    unsigned int uAt = 0;
    if (uKind <= FocDialog::kGroupBox)
    {
        kText = Unquote(akArgs[0]);
        kId = akArgs[1];
        uAt = 2;
        kStyle = akArgs[6];
    }
    else if (uKind < FocDialog::kCustom)
    {
        kId = akArgs[0];
        uAt = 1;
        kStyle = akArgs[5];
    }
    else
    {
        kText = Unquote(akArgs[0]);
        kId = akArgs[1];
        kClass = Unquote(akArgs[2]);
        kStyle = akArgs[3];
        uAt = 4;
    }
    if (suGadgets >= FocDialog::kMaxControls)
    {
        if (!suGadgetsRefused++)
        {
            LOG(LogEaw, Warning, "focdialog: the control table is full (%u), %s loses controls", FocDialog::kMaxControls,
                pcDialog);
        }
        return;
    }
    Gadget& k = spGadgets[suGadgets];
    k.uKind = uKind;
    k.pcText = Intern(kText.pc, kText.uLength);
    k.pcId = Intern(kId.pc, kId.uLength);
    k.pcClass = Intern(kClass.pc, kClass.uLength);
    k.pcStyle = Intern(kStyle.pc, kStyle.uLength);
    k.iX = ParseInt(akArgs[uAt].pc, akArgs[uAt].uLength);
    k.iY = ParseInt(akArgs[uAt + 1].pc, akArgs[uAt + 1].uLength);
    k.iW = ParseInt(akArgs[uAt + 2].pc, akArgs[uAt + 2].uLength);
    k.iH = ParseInt(akArgs[uAt + 3].pc, akArgs[uAt + 3].uLength);
    if (!k.pcText || !k.pcId || !k.pcClass || !k.pcStyle)
    {
        ++suGadgetsRefused;
        LOG(LogEaw, Warning, "focdialog: the string pool is full, a %s control is refused", pcDialog);
        return;
    }
    ++suGadgets;
}

void ParseRc(char* pcText, size_t uSize)
{
    size_t uOut = 0;
    for (size_t i = 0; i < uSize; ++i)
    {
        if (pcText[i] != '\r')
        {
            pcText[uOut++] = pcText[i];
        }
    }
    uSize = uOut;
    unsigned int uLines = 1;
    for (size_t i = 0; i < uSize; ++i)
    {
        uLines += pcText[i] == '\n' ? 1 : 0;
    }
    Arg* const pLines = (Arg*)EawAlloc(sizeof(Arg) * uLines);
    char* const pcStatement = (char*)EawAlloc(kMaxStatement + 1);
    if (!pLines || !pcStatement)
    {
        EawFree(pLines);
        EawFree(pcStatement);
        LOG(LogEaw, Error, "focdialog: no memory for %u lines of %s", uLines, kRcKey);
        return;
    }
    unsigned int uLine = 0;
    const char* pcStart = pcText;
    for (size_t i = 0; i <= uSize; ++i)
    {
        if (i == uSize || pcText[i] == '\n')
        {
            pLines[uLine].pc = pcStart;
            pLines[uLine].uLength = (size_t)(pcText + i - pcStart);
            ++uLine;
            pcStart = pcText + i + 1;
        }
    }
    for (unsigned int i = 0; i < uLines; ++i)
    {
        Arg kId;
        int aiNumbers[4];
        if (!MatchHeader(pLines[i].pc, pLines[i].uLength, &kId, aiNumbers))
        {
            continue;
        }
        char acId[96];
        const size_t uIdLength = kId.uLength < sizeof(acId) - 1 ? kId.uLength : sizeof(acId) - 1;
        memcpy(acId, kId.pc, uIdLength);
        acId[uIdLength] = 0;
        int iSlot = -1;
        for (unsigned int d = 0; d < suDialogs; ++d)
        {
            if (Same(kId.pc, kId.uLength, spDialogs[d].pcId))
            {
                iSlot = (int)d;
            }
        }
        const unsigned int uFirst = suGadgets;
        while (i < uLines && !TrimmedIs(pLines[i].pc, pLines[i].uLength, "BEGIN"))
        {
            ++i;
        }
        size_t uStatement = 0;
        bool bLong = false;
        for (++i; i < uLines && !TrimmedIs(pLines[i].pc, pLines[i].uLength, "END"); ++i)
        {
            if (FlushStart(pLines[i].pc, pLines[i].uLength))
            {
                if (bLong)
                {
                    ++suStatementsRefused;
                    LOG(LogEaw, Warning, "focdialog: a %s statement is longer than %u characters and is refused", acId,
                        kMaxStatement);
                }
                else
                {
                    Flush(acId, pcStatement, uStatement);
                }
                uStatement = 0;
                bLong = false;
            }
            const char* pc = pLines[i].pc;
            size_t uLength = pLines[i].uLength;
            Trim(&pc, &uLength);
            if (uStatement + 1 + uLength > kMaxStatement)
            {
                bLong = true;
                continue;
            }
            pcStatement[uStatement++] = ' ';
            memcpy(pcStatement + uStatement, pc, uLength);
            uStatement += uLength;
        }
        if (bLong)
        {
            ++suStatementsRefused;
            LOG(LogEaw, Warning, "focdialog: a %s statement is longer than %u characters and is refused", acId,
                kMaxStatement);
        }
        else
        {
            Flush(acId, pcStatement, uStatement);
        }
        if (iSlot < 0 && suDialogs >= FocDialog::kMaxDialogs)
        {
            ++suDialogsRefused;
            LOG(LogEaw, Warning, "focdialog: the dialog table is full (%u), %s is refused", FocDialog::kMaxDialogs,
                acId);
            suGadgets = uFirst;
            continue;
        }
        const char* const pcId = iSlot >= 0 ? spDialogs[iSlot].pcId : Intern(kId.pc, kId.uLength);
        if (!pcId)
        {
            ++suDialogsRefused;
            LOG(LogEaw, Warning, "focdialog: the string pool is full, %s is refused", acId);
            suGadgets = uFirst;
            continue;
        }
        if (iSlot >= 0)
        {
            ++suRedefined;
            LOG(LogEaw, Inform, "focdialog: %s is defined again, the later one is kept", pcId);
        }
        Dialog& k = spDialogs[iSlot >= 0 ? (unsigned int)iSlot : suDialogs++];
        k.pcId = pcId;
        k.uW = (unsigned int)aiNumbers[2];
        k.uH = (unsigned int)aiNumbers[3];
        k.uFirst = uFirst;
        k.uGadgets = suGadgets - uFirst;
    }
    EawFree(pcStatement);
    EawFree(pLines);
}

FocDatabase::Node FindSection(FocDatabase::Node uNode, const char* pcTag)
{
    if (uNode == FocDatabase::kNone)
    {
        return FocDatabase::kNone;
    }
    if (_stricmp(FocDatabase::NodeTag(uNode), pcTag) == 0)
    {
        return uNode;
    }
    for (FocDatabase::Node n = FocDatabase::FirstChild(uNode); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        const FocDatabase::Node uFound = FindSection(n, pcTag);
        if (uFound != FocDatabase::kNone)
        {
            return uFound;
        }
    }
    return FocDatabase::kNone;
}

unsigned int Children(FocDatabase::Node uNode)
{
    unsigned int u = 0;
    for (FocDatabase::Node n = FocDatabase::FirstChild(uNode); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        ++u;
    }
    return u;
}

void LogGadget(const Dialog& kDialog, unsigned int uIndex)
{
    const Gadget& k = spGadgets[kDialog.uFirst + uIndex];
    LOG(LogEaw, Inform, "focdialog %s %u %s id %s text \"%s\" class \"%s\" style \"%s\" rect %d %d %d %d", kDialog.pcId,
        uIndex, FocDialog::KindName(k.uKind), k.pcId, k.pcText, k.pcClass, k.pcStyle, k.iX, k.iY, k.iW, k.iH);
}
}

namespace
{
using GalacticMaterial::PrimVertex;

enum FramePiece
{
    kTopLeft,
    kTop,
    kTopRight,
    kRight,
    kBottomRight,
    kBottom,
    kBottomLeft,
    kLeft,
    kBackground,
    kTopTransitionLeft,
    kTopTransitionRight,
    kBottomTransitionLeft,
    kBottomTransitionRight,
    kLeftTransitionTop,
    kLeftTransitionBottom,
    kRightTransitionTop,
    kRightTransitionBottom,
    kFramePieces
};

enum Role
{
    kRoleNone,
    kRoleButton,
    kRoleText,
    kRoleImage,
    kRoleList,
    kRoleTrack
};

const char* const kapcFrame[kFramePieces] = { "Top_Left",
                                              "Top",
                                              "Top_Right",
                                              "Right",
                                              "Bottom_Right",
                                              "Bottom",
                                              "Bottom_Left",
                                              "Left",
                                              "Background",
                                              "Top_Transition_Left",
                                              "Top_Transition_Right",
                                              "Bottom_Transition_Left",
                                              "Bottom_Transition_Right",
                                              "Left_Transition_Top",
                                              "Left_Transition_Bottom",
                                              "Right_Transition_Top",
                                              "Right_Transition_Bottom" };
const char* const kapcStates[4] = { "", "_Mouse_Over", "_Pressed", "_Disabled" };
const char* const kapcCaps[3] = { "Left", "Middle", "Right" };
const char* const kapcListParts[4] = { "Scroll_Up_Button", "Scroll_Down_Button", "Scroll_Middle", "Scroll_Tab" };
const char* const kapcTrackParts[4] = { "Trackbar_Scroll_Up_Button", "Trackbar_Scroll_Down_Button",
                                        "Trackbar_Scroll_Middle", "Trackbar_Scroll_Tab" };
const char* const kapcFullScreen[] = { "IDD_BATTLE_END_DIALOG",           "IDD_CAMPAIGN_SCORE_DIALOG",
                                       "IDD_LAN_LOBBY_DIALOG",            "IDD_MAIN_CAMPAIGN_DIALOG",
                                       "IDD_SKIRMISH_BATTLE_LOAD_DIALOG", "IDD_SPACE_BATTLE_LOAD_DIALOG",
                                       "IDD_LAND_BATTLE_LOAD_DIALOG",     "IDD_SPACE_MISSION_LOAD_DIALOG",
                                       "IDD_LAND_MISSION_LOAD_DIALOG" };
const unsigned int kPics = 34;
const unsigned int kListScroll = kFramePieces;
const unsigned int kMaxText = 255;
const unsigned int kMaxRuns = 768;
const unsigned int kMaxQuads = 2048;
const unsigned int kMaxCalls = 256;
const unsigned int kMaxWrap = 64;
const unsigned int kMaxListText = 1024;
const float kVeilAlpha = 0.35f;
const float kTextGap = 3.0f;
const float kDisabledAlpha = 0.8f;
const float kDisabledBright = 0.35f;

struct Pic
{
    RedTexture* pTexture;
    float afUv[4];
    float afSize[2];
    bool bAtlas;
};

struct Font
{
    char acFace[64];
    int iSize;
    double dStretch;
    unsigned int uPadding;
    float afTop[4];
    float afBottom[4];
    bool bOutline;
    bool bEmboss;
    unsigned int uPixels;
    unsigned int uCell;
};

struct Run
{
    unsigned int uItem;
    GalacticText::Label kBase;
    GalacticText::Label kShine;
    bool bShine;
    float afAt[2];
    bool bClip;
    float afClip[4];
};

struct Item
{
    const Gadget* pGadget;
    unsigned int uRole;
    int iWidget;
    Pic akPic[kPics];
    Pic kImage;
    Font kFont;
    wchar_t acText[kMaxText + 1];
    wchar_t* pcLines;
    unsigned int uLines;
    bool bShown;
    bool bEnabled;
    FocDialog::Press pfnPress;
    float afRect[4];
    float afLaid[4];
    float afInset[4];
    unsigned int uRows;
    unsigned int uListLines;
    float fListHeight;
    bool bNoFrame;
    int iMax;
    int iValue;
    FocDialog::Change pfnChange;
    bool bWheel;
    int aiWheel[4];
};

struct Call
{
    RedTexture* pTexture;
    bool bAdditive;
    unsigned int uFirst;
    unsigned int uTriangles;
};

struct Slot
{
    int iDialog;
    Item* pItems;
    unsigned int uItems;
    Pic akFrame[kFramePieces];
    double dAspect;
    bool bDirty;
    unsigned int uWidth;
    unsigned int uHeight;
    float fS;
    float fKx;
    RedTexture* pText;
    Run* pRuns;
    unsigned int uRuns;
    unsigned int uRunsDropped;
    PrimVertex* pVertices;
    unsigned int uQuads;
    unsigned int uQuadsDropped;
    bool bDropsLogged;
    Call* pCalls;
    unsigned int uCalls;
};

Slot saSlots[FocDialog::kMaxOpen];
unsigned int suOpen;
int* spWidgetBase;
FocUiStyle::Art skArt;
bool sbArt;
int siHoverX = -1;
int siHoverY = -1;
bool sbHoverDown;
int siDragDialog = -1;
unsigned int suDragItem;
int siPressDialog = -1;
unsigned int suPressItem;
int siPressStep;

bool ContainsNoCase(const char* pcText, const char* pcPart)
{
    const size_t uPart = strlen(pcPart);
    for (const char* pc = pcText; pc && *pc; ++pc)
    {
        if (_strnicmp(pc, pcPart, uPart) == 0)
        {
            return true;
        }
    }
    return false;
}

bool HasGrandchildren(FocDatabase::Node uNode)
{
    for (FocDatabase::Node n = FocDatabase::FirstChild(uNode); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        if (FocDatabase::FirstChild(n) != FocDatabase::kNone)
        {
            return true;
        }
    }
    return false;
}

bool IsLeafMap(FocDatabase::Node uNode)
{
    return FocDatabase::FirstChild(uNode) != FocDatabase::kNone && !HasGrandchildren(uNode);
}

FocDatabase::Node Owner(FocDatabase::Node uSection, const char* pcOwner, bool bFirstWins)
{
    FocDatabase::Node uFound = FocDatabase::kNone;
    if (uSection == FocDatabase::kNone || !pcOwner || !pcOwner[0])
    {
        return uFound;
    }
    for (FocDatabase::Node n = FocDatabase::FirstChild(uSection); n != FocDatabase::kNone;
         n = FocDatabase::NextSibling(n))
    {
        if (_stricmp(FocDatabase::NodeTag(n), pcOwner) == 0)
        {
            uFound = n;
            if (bFirstWins)
            {
                break;
            }
        }
    }
    return uFound;
}

FocDatabase::Node LastChild(FocDatabase::Node uNode, const char* pcTag)
{
    FocDatabase::Node uFound = FocDatabase::kNone;
    if (uNode == FocDatabase::kNone)
    {
        return uFound;
    }
    for (FocDatabase::Node n = FocDatabase::FirstChild(uNode); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        if (strcmp(FocDatabase::NodeTag(n), pcTag) == 0)
        {
            uFound = n;
        }
    }
    return uFound;
}

const char* Tex(const char* pcDialog, const char* pcControl, const char* pcKey)
{
    const char* const apcIds[3] = { pcControl, pcDialog, "DEFAULT" };
    for (unsigned int i = 0; i < 3; ++i)
    {
        const FocDatabase::Node uOwner = Owner(suTextures, apcIds[i], false);
        if (uOwner == FocDatabase::kNone || !IsLeafMap(uOwner))
        {
            continue;
        }
        const FocDatabase::Node uEntry = LastChild(uOwner, pcKey);
        if (uEntry != FocDatabase::kNone)
        {
            return FocDatabase::NodeText(uEntry);
        }
    }
    return "";
}

bool Image(const char* pcName, Pic* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    if (!pcName || !pcName[0] || _stricmp(pcName, "none") == 0)
    {
        return false;
    }
    const FocMtd::Entry* const pEntry = sbArt ? FocMtd::Find(skArt.kAtlas, pcName) : 0;
    if (pEntry)
    {
        FocMtd::Uv(*pEntry, skArt.pTexture->GetWidth(), skArt.pTexture->GetHeight(), pOut->afUv);
        pOut->pTexture = skArt.pTexture;
        pOut->afSize[0] = (float)pEntry->uWidth;
        pOut->afSize[1] = (float)pEntry->uHeight;
        pOut->bAtlas = true;
        return true;
    }
    const char* const pcDot = strrchr(pcName, '.');
    const size_t uExtension = pcDot ? strlen(pcDot + 1) : 0;
    bool bExtension = uExtension >= 2 && uExtension <= 4;
    for (size_t i = 0; bExtension && i < uExtension; ++i)
    {
        bExtension = isalnum((unsigned char)pcDot[1 + i]) != 0;
    }
    char acPath[260];
    const int iLength = _snprintf(acPath, sizeof(acPath), "Data\\Art\\Textures\\%s%s", pcName, bExtension ? "" : ".dds");
    RedTexture* const pTexture =
        iLength > 0 && (size_t)iLength < sizeof(acPath) ? GalacticMaterial::LoadTexture(acPath) : 0;
    if (!pTexture)
    {
        return false;
    }
    pOut->pTexture = pTexture;
    pOut->afUv[2] = pOut->afUv[3] = 1.0f;
    pOut->afSize[0] = (float)pTexture->GetWidth();
    pOut->afSize[1] = (float)pTexture->GetHeight();
    return true;
}

bool TexImage(const char* pcDialog, const char* pcControl, const char* pcKey, Pic* pOut)
{
    return Image(Tex(pcDialog, pcControl, pcKey), pOut);
}

void Insets(const char* pcDialog, const char* pcControl, float afOut[4])
{
    static const char* const kapcSides[4] = { "Small_Frame_Left", "Small_Frame_Top", "Small_Frame_Right",
                                              "Small_Frame_Bottom" };
    for (unsigned int i = 0; i < 4; ++i)
    {
        Pic k;
        afOut[i] = TexImage(pcDialog, pcControl, kapcSides[i], &k) ? k.afSize[i & 1] : 0.0f;
    }
}

struct FontSource
{
    FocDatabase::Node uOwn;
    FocDatabase::Node uGlobal;
    FocDatabase::Node uKind;
};

const char* FontProp(const FontSource& k, const char* pcKey)
{
    if (k.uOwn != FocDatabase::kNone)
    {
        const FocDatabase::Node uEntry = IsLeafMap(k.uOwn) ? LastChild(k.uOwn, pcKey) : FocDatabase::kNone;
        return uEntry != FocDatabase::kNone ? FocDatabase::NodeText(uEntry) : 0;
    }
    FocDatabase::Node uEntry = LastChild(k.uKind, pcKey);
    if (uEntry == FocDatabase::kNone)
    {
        uEntry = LastChild(k.uGlobal, pcKey);
    }
    return uEntry != FocDatabase::kNone ? FocDatabase::NodeText(uEntry) : 0;
}

void ParseColour(const char* pcValue, float afOut[4])
{
    const char* pc = pcValue && pcValue[0] ? pcValue : "255,255,255,255";
    float afValues[4] = { 0.0f, 0.0f, 0.0f, 255.0f };
    unsigned int uToken = 0;
    for (;;)
    {
        const char* pcEnd = pc;
        while (*pcEnd && *pcEnd != ',' && !IsSpace(*pcEnd))
        {
            ++pcEnd;
        }
        if (uToken < 4)
        {
            char acToken[32] = {};
            const size_t uLength =
                (size_t)(pcEnd - pc) < sizeof(acToken) - 1 ? (size_t)(pcEnd - pc) : sizeof(acToken) - 1;
            memcpy(acToken, pc, uLength);
            char* pcStop = 0;
            const double d = strtod(acToken, &pcStop);
            afValues[uToken] = pcStop && *pcStop == 0 && d == d ? (float)d : 0.0f;
        }
        ++uToken;
        if (!*pcEnd)
        {
            break;
        }
        pc = pcEnd;
        while (*pc && (*pc == ',' || IsSpace(*pc)))
        {
            ++pc;
        }
    }
    memcpy(afOut, afValues, sizeof(afValues));
}

bool Yes(const char* pcValue)
{
    return pcValue && (_stricmp(pcValue, "yes") == 0 || _stricmp(pcValue, "true") == 0);
}

void ReadFont(const char* pcDialog, const char* pcControl, const char* pcKind, Font* pOut)
{
    FontSource k;
    k.uOwn = Owner(suFonts, pcControl, true);
    const FocDatabase::Node uDefault = Owner(suFonts, "DEFAULT", true);
    const bool bDefaultMaps = uDefault != FocDatabase::kNone && !IsLeafMap(uDefault);
    k.uGlobal = bDefaultMaps ? LastChild(uDefault, "Global_Default") : FocDatabase::kNone;
    const FocDatabase::Node uDialog = Owner(suFonts, pcDialog, true);
    const FocDatabase::Node uDialogKind =
        uDialog != FocDatabase::kNone && !IsLeafMap(uDialog) ? LastChild(uDialog, pcKind) : FocDatabase::kNone;
    k.uKind = uDialogKind != FocDatabase::kNone ? uDialogKind
              : bDefaultMaps                   ? LastChild(uDefault, pcKind)
                                               : FocDatabase::kNone;
    memset(pOut, 0, sizeof(*pOut));
    const char* const pcName = FontProp(k, "Name");
    strncpy(pOut->acFace, pcName && pcName[0] ? pcName : "Arial", sizeof(pOut->acFace) - 1);
    const char* const pcSize = FontProp(k, "Size");
    pOut->iSize = pcSize ? ParseInt(pcSize, strlen(pcSize)) : 0;
    pOut->iSize = pOut->iSize ? pOut->iSize : 7;
    const char* const pcStretch = FontProp(k, "Stretch_Factor");
    const double dStretch = pcStretch ? atof(pcStretch) : 0.0;
    pOut->dStretch = dStretch != 0.0 && dStretch == dStretch ? dStretch : 1.0;
    const char* const pcPadding = FontProp(k, "Character_Padding");
    const int iPadding = pcPadding ? ParseInt(pcPadding, strlen(pcPadding)) : 0;
    pOut->uPadding = iPadding > 0 ? (unsigned int)iPadding : 0;
    ParseColour(FontProp(k, "Top_Color"), pOut->afTop);
    ParseColour(FontProp(k, "Bottom_Color"), pOut->afBottom);
    pOut->bEmboss = Yes(FontProp(k, "Emboss"));
    pOut->bOutline = Yes(FontProp(k, "Outline"));
}

bool FullScreen(const char* pcDialog)
{
    for (unsigned int i = 0; i < sizeof(kapcFullScreen) / sizeof(kapcFullScreen[0]); ++i)
    {
        if (strcmp(kapcFullScreen[i], pcDialog) == 0)
        {
            return true;
        }
    }
    return false;
}

unsigned int RoleOf(const Gadget& k)
{
    switch (k.uKind)
    {
    case FocDialog::kPushButton:
    case FocDialog::kDefPushButton:
        return kRoleButton;
    case FocDialog::kLText:
    case FocDialog::kCText:
    case FocDialog::kRText:
        return kRoleText;
    case FocDialog::kListBox:
        return kRoleList;
    case FocDialog::kCustom:
        if (ContainsNoCase(k.pcClass, "DIALOG_IMAGE"))
        {
            return kRoleImage;
        }
        if (ContainsNoCase(k.pcClass, "trackbar") && strstr(k.pcStyle, "TBS_VERT"))
        {
            return kRoleTrack;
        }
        return kRoleNone;
    default:
        return kRoleNone;
    }
}

unsigned int WidgetKind(unsigned int uRole)
{
    static const unsigned int kauKinds[] = { FocUi::kPanel, FocUi::kButton, FocUi::kText,
                                             FocUi::kIcon,  FocUi::kList,   FocUi::kScroll };
    return kauKinds[uRole];
}

void LocalText(const char* pcKey, wchar_t* pcOut)
{
    pcOut[0] = 0;
    unsigned int uLength = 0;
    const wchar_t* const pc = FocText::Find(pcKey, &uLength);
    if (pc)
    {
        uLength = uLength < kMaxText ? uLength : kMaxText;
        wmemcpy(pcOut, pc, uLength);
        pcOut[uLength] = 0;
    }
}

void FreeSlot(Slot& s)
{
    for (unsigned int i = 0; s.pItems && i < s.uItems; ++i)
    {
        EawFree(s.pItems[i].pcLines);
    }
    EawFree(s.pItems);
    EawFree(s.pRuns);
    EawFree(s.pVertices);
    EawFree(s.pCalls);
    delete s.pText;
    memset(&s, 0, sizeof(s));
    s.iDialog = -1;
}

Slot* SlotOf(int iDialog)
{
    for (unsigned int i = 0; i < suOpen; ++i)
    {
        if (saSlots[i].iDialog == iDialog)
        {
            return &saSlots[i];
        }
    }
    return 0;
}

Item* ItemOf(int iDialog, const char* pcId)
{
    Slot* const p = SlotOf(iDialog);
    for (unsigned int i = 0; p && pcId && i < p->uItems; ++i)
    {
        if (strcmp(p->pItems[i].pGadget->pcId, pcId) == 0)
        {
            return &p->pItems[i];
        }
    }
    return 0;
}

void PressWidget(int iWidget, int iButton)
{
    if (iButton != 0)
    {
        return;
    }
    for (unsigned int i = 0; i < suOpen; ++i)
    {
        const Slot& s = saSlots[i];
        const int iBase = spWidgetBase ? spWidgetBase[s.iDialog] : -1;
        if (iBase < 0 || iWidget < iBase || iWidget >= iBase + (int)s.uItems)
        {
            continue;
        }
        siPressDialog = s.iDialog;
        suPressItem = (unsigned int)(iWidget - iBase);
        siPressStep = 0;
        return;
    }
}

struct TrackGeometry
{
    float fTop;
    float fHeight;
    float fButton;
    float fTab;
    float fTabTop;
};

void TrackOf(const Slot& s, const Item& k, TrackGeometry* pOut)
{
    const float S = s.fS;
    const float cw = k.afLaid[2];
    const float ch = k.afLaid[3];
    const Pic& kTab = k.akPic[9];
    const float fTab = kTab.pTexture ? floorf(kTab.afSize[1] * cw / kTab.afSize[0] + 0.5f) : cw;
    const float fSpan = ch - 2.0f * cw - fTab;
    pOut->fTop = k.afRect[1];
    pOut->fHeight = ch * S;
    pOut->fButton = cw * S;
    pOut->fTab = fTab * S;
    pOut->fTabTop = k.afRect[1] + (cw + (k.iMax > 0 ? fSpan * (float)k.iValue / (float)k.iMax : 0.0f)) * S;
}

void SetValue(int iDialog, Item& k, float fValue)
{
    const float fRounded = floorf(fValue + 0.5f);
    const int iValue = fRounded < 0.0f ? 0 : fRounded > (float)k.iMax ? k.iMax : (int)fRounded;
    if (iValue == k.iValue)
    {
        return;
    }
    k.iValue = iValue;
    LOG(LogEaw, Inform, "focdialog %s: %s scrolled to %d of %d", spDialogs[iDialog].pcId, k.pGadget->pcId, iValue,
        k.iMax);
    if (k.pfnChange)
    {
        k.pfnChange(iDialog, k.pGadget->pcId, iValue);
    }
}

int TrackStep(const TrackGeometry& g, int iY)
{
    const float fY = (float)iY;
    return fY < g.fTop + g.fButton ? -1 : fY >= g.fTop + g.fHeight - g.fButton ? 1 : 0;
}

float TrackAt(const Slot& s, const Item& k, int iY)
{
    TrackGeometry g;
    TrackOf(s, k, &g);
    const float fTrackTop = g.fTop + g.fButton;
    const float fTrack = g.fHeight - 2.0f * g.fButton;
    const float fRoom = fTrack - g.fTab > 1.0f ? fTrack - g.fTab : 1.0f;
    return (float)k.iMax * ((float)iY - fTrackTop - g.fTab * 0.5f) / fRoom;
}

void PressTrack(int iWidget, int iButton)
{
    if (iButton != 0)
    {
        return;
    }
    for (unsigned int i = 0; i < suOpen; ++i)
    {
        Slot& s = saSlots[i];
        const int iBase = spWidgetBase ? spWidgetBase[s.iDialog] : -1;
        if (iBase < 0 || iWidget < iBase || iWidget >= iBase + (int)s.uItems)
        {
            continue;
        }
        Item& k = s.pItems[iWidget - iBase];
        if (k.iMax <= 0)
        {
            return;
        }
        TrackGeometry g;
        TrackOf(s, k, &g);
        const int iStep = TrackStep(g, siHoverY);
        if (iStep != 0)
        {
            siPressDialog = s.iDialog;
            suPressItem = (unsigned int)(iWidget - iBase);
            siPressStep = iStep;
        }
        else if ((float)siHoverY >= g.fTabTop && (float)siHoverY < g.fTabTop + g.fTab)
        {
            siDragDialog = s.iDialog;
            suDragItem = (unsigned int)(iWidget - iBase);
        }
        else
        {
            SetValue(s.iDialog, k, TrackAt(s, k, siHoverY));
        }
        return;
    }
}

float Centred(unsigned int uSize, float fReference)
{
    const float fRatio = (float)((float)uSize / fReference);
    const float fRest = (float)(1.0f - fRatio);
    return (float)(int)(float)(fRest * (fReference / 2.0f));
}

void InkOf(const Item& k, GalacticText::Ink* pOut, unsigned int uScreenHeight, const float* pfColour)
{
    memset(pOut, 0, sizeof(*pOut));
    for (int c = 0; c < 4; ++c)
    {
        pOut->afTop[c] = pfColour ? pfColour[c] : k.kFont.afTop[c];
        pOut->afBottom[c] = pfColour ? pfColour[c] : k.kFont.afBottom[c];
    }
    pOut->bOutline = k.kFont.bOutline;
    pOut->bEmboss = k.kFont.bEmboss;
    pOut->uPadding = k.kFont.uPadding;
    pOut->dStretch = k.kFont.dStretch;
    pOut->uScreenHeight = uScreenHeight;
    pOut->fShineBright = 1.0f;
    if (k.uRole == kRoleButton && !k.bEnabled)
    {
        for (int c = 0; c < 2; ++c)
        {
            float* const pf = c ? pOut->afBottom : pOut->afTop;
            const float fGrey = (0.2126f * pf[0] + 0.7152f * pf[1] + 0.0722f * pf[2]) * kDisabledBright;
            pf[0] = pf[1] = pf[2] = fGrey;
        }
        pOut->fShineBright = kDisabledBright;
    }
}

Run* AddRun(Slot& s, unsigned int uItem, const wchar_t* pc, unsigned int uLength, unsigned int uScreenHeight,
            const float* pfColour)
{
    const Item& k = s.pItems[uItem];
    if (!uLength)
    {
        return 0;
    }
    if (s.uRuns >= kMaxRuns)
    {
        ++s.uRunsDropped;
        return 0;
    }
    Run& r = s.pRuns[s.uRuns];
    memset(&r, 0, sizeof(r));
    GalacticText::Ink kInk;
    InkOf(k, &kInk, uScreenHeight, pfColour);
    if (!GalacticText::AddInk(pc, uLength, k.kFont.acFace, k.kFont.uPixels, kInk, &r.kBase, &r.kShine))
    {
        return 0;
    }
    r.uItem = uItem;
    r.bShine = r.kShine.uWidth != 0;
    ++s.uRuns;
    return &r;
}

float Advance(const Item& k, const wchar_t* pc, unsigned int uLength)
{
    return (float)GalacticText::InkWidth(pc, uLength, k.kFont.acFace, k.kFont.uPixels, k.kFont.dStretch,
                                         k.kFont.uPadding);
}

struct Span
{
    unsigned int uStart;
    unsigned int uLength;
};

int LastSpace(const wchar_t* pc, unsigned int uLength, int iFrom)
{
    if (!uLength)
    {
        return -1;
    }
    iFrom = iFrom < 0 ? 0 : iFrom >= (int)uLength ? (int)uLength - 1 : iFrom;
    for (int i = iFrom; i >= 0; --i)
    {
        if (pc[i] == L' ')
        {
            return i;
        }
    }
    return -1;
}

unsigned int WrapStatic(const Item& k, const wchar_t* pcText, unsigned int uLength, float fWidth, float fEffect,
                        Span* pOut)
{
    unsigned int uRows = 0;
    if (uLength >= 8192)
    {
        return 0;
    }
    unsigned int uAt = 0;
    while (uAt <= uLength && uRows < kMaxWrap)
    {
        unsigned int uEnd = uAt;
        while (uEnd < uLength && pcText[uEnd] != L'\n')
        {
            ++uEnd;
        }
        unsigned int s = uAt;
        unsigned int n = uEnd - uAt;
        while (n && uRows < kMaxWrap)
        {
            const wchar_t* const pc = pcText + s;
            if (Advance(k, pc, n) + fEffect <= fWidth)
            {
                pOut[uRows].uStart = s;
                pOut[uRows++].uLength = n;
                break;
            }
            int iEnd = LastSpace(pc, n, (int)n - 1);
            bool bSpace = true;
            while (iEnd >= 0 && Advance(k, pc, (unsigned int)iEnd) + fEffect > fWidth)
            {
                const int iNext = LastSpace(pc, n, iEnd - 1);
                if (iNext == iEnd)
                {
                    break;
                }
                iEnd = iNext;
            }
            if (iEnd < 0)
            {
                bSpace = false;
                iEnd = (int)n - 1;
                while (iEnd > 1 && Advance(k, pc, (unsigned int)iEnd) + fEffect > fWidth)
                {
                    --iEnd;
                }
            }
            const unsigned int uTake = iEnd <= 0 ? 1 : (unsigned int)iEnd;
            const unsigned int uSkip = iEnd <= 0 ? 1 : (unsigned int)iEnd + (bSpace ? 1 : 0);
            pOut[uRows].uStart = s;
            pOut[uRows++].uLength = uTake;
            s += uSkip < n ? uSkip : n;
            n -= uSkip < n ? uSkip : n;
        }
        uAt = uEnd + 1;
    }
    return uRows;
}

unsigned int WrapDialog(const Item& k, const wchar_t* pcText, unsigned int uLength, float fWidth, Span* pOut,
                        unsigned int uMax)
{
    if (!uLength)
    {
        return 0;
    }
    if (Advance(k, pcText, uLength) < fWidth)
    {
        pOut[0].uStart = 0;
        pOut[0].uLength = uLength;
        return 1;
    }
    if (uLength > kMaxListText)
    {
        return 0;
    }
    unsigned int uRows = 0;
    unsigned int uCursor = 0;
    while (uCursor < uLength && uRows < uMax)
    {
        const unsigned int uStart = uCursor;
        float fLine = 0.0f;
        int iSpace = -1;
        while (uCursor < uLength && fLine + Advance(k, pcText + uCursor, 1) < fWidth)
        {
            if (pcText[uCursor] == L' ')
            {
                iSpace = (int)uCursor;
            }
            fLine += Advance(k, pcText + uCursor, 1);
            ++uCursor;
        }
        if (uCursor == uLength)
        {
            pOut[uRows].uStart = uStart;
            pOut[uRows++].uLength = uCursor - uStart;
        }
        else if (iSpace >= (int)uStart)
        {
            pOut[uRows].uStart = uStart;
            pOut[uRows++].uLength = (unsigned int)iSpace - uStart;
            uCursor = (unsigned int)iSpace + 1;
        }
        else if (uCursor > uStart)
        {
            pOut[uRows].uStart = uStart;
            pOut[uRows++].uLength = uCursor - uStart;
        }
        else
        {
            pOut[uRows].uStart = uCursor++;
            pOut[uRows++].uLength = 1;
        }
    }
    return uRows;
}

void StaticText(const wchar_t* pcIn, wchar_t* pcOut, unsigned int* puLength)
{
    unsigned int u = 0;
    for (const wchar_t* pc = pcIn; *pc && u < kMaxText; ++pc)
    {
        if (pc[0] == L'\\' && pc[1] == L'n')
        {
            pcOut[u++] = L'\n';
            ++pc;
        }
        else
        {
            pcOut[u++] = *pc;
        }
    }
    pcOut[u] = 0;
    *puLength = u;
}

void ButtonBox(const Slot& s, const Item& k, float afLaid[4])
{
    const Pic& kMiddle = k.akPic[1];
    afLaid[0] = k.afLaid[0];
    afLaid[1] = k.afLaid[1];
    afLaid[2] = kMiddle.pTexture && !kMiddle.bAtlas ? kMiddle.afSize[0] * s.fKx : k.afLaid[2];
    afLaid[3] = kMiddle.pTexture ? kMiddle.afSize[1] : k.afLaid[3];
}

void BuildText(Slot& s, unsigned int i, unsigned int uTextHeight, float fEffect)
{
    static const float kafWhite[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
    Item& k = s.pItems[i];
    const Gadget& g = *k.pGadget;
    const float fS = s.fS;
    if (k.uRole == kRoleButton && k.acText[0])
    {
        Run* const r = AddRun(s, i, k.acText, (unsigned int)wcslen(k.acText), uTextHeight, 0);
        if (r)
        {
            r->afAt[0] = k.afRect[0] + (k.afRect[2] - (float)r->kBase.uWidth) * 0.5f;
            r->afAt[1] = k.afRect[1] + (k.afRect[3] - (float)r->kBase.uHeight) * 0.5f;
        }
    }
    else if (k.uRole == kRoleText && k.acText[0])
    {
        wchar_t acStatic[kMaxText + 1];
        unsigned int uLength = 0;
        StaticText(k.acText, acStatic, &uLength);
        Span akRows[kMaxWrap];
        const float fOutline = k.kFont.bOutline ? fEffect : 0.0f;
        const unsigned int uRows = WrapStatic(k, acStatic, uLength, k.afRect[2], fOutline, akRows);
        const float fPitch = ((float)k.kFont.uCell + (k.kFont.bOutline || k.kFont.bEmboss ? fEffect : 0.0f)) * 1.05f;
        for (unsigned int r = 0; r < uRows; ++r)
        {
            Run* const p = AddRun(s, i, acStatic + akRows[r].uStart, akRows[r].uLength, uTextHeight, 0);
            if (!p)
            {
                continue;
            }
            const float fSpare = k.afRect[2] - (float)p->kBase.uWidth;
            p->afAt[0] = k.afRect[0] + (g.uKind == FocDialog::kLText   ? 0.0f
                                        : g.uKind == FocDialog::kRText ? fSpare
                                                                       : fSpare * 0.5f);
            p->afAt[1] = k.afRect[1] + (float)r * fPitch;
        }
    }
    else if (k.uRole == kRoleImage && k.acText[0])
    {
        Run* const p = AddRun(s, i, k.acText, (unsigned int)wcslen(k.acText), uTextHeight, k.kFont.afTop);
        if (p)
        {
            const float* const n = k.afInset;
            p->afAt[0] = k.afRect[0] + (k.afLaid[2] - n[2]) * fS - (float)p->kBase.uWidth;
            p->afAt[1] = k.afRect[1] + (k.afLaid[3] - n[3]) * fS - (float)p->kBase.uHeight;
        }
    }
    else if (k.uRole == kRoleList && k.pcLines)
    {
        const float fSw = k.akPic[kListScroll].pTexture ? k.akPic[kListScroll].afSize[0] : 0.0f;
        const float fIx = k.afInset[0] * 2.0f;
        const float fIy = k.afInset[1] * 2.0f;
        const float fWrap = (k.afLaid[2] - fSw - fIx * 4.0f) * fS;
        const wchar_t* pc = k.pcLines;
        for (unsigned int l = 0; l < k.uLines; ++l)
        {
            const unsigned int uLength = (unsigned int)wcslen(pc);
            Span akRows[kMaxWrap];
            const unsigned int uRows = WrapDialog(k, pc, uLength, fWrap, akRows, kMaxWrap);
            for (unsigned int r = 0; r < uRows; ++r, ++k.uListLines)
            {
                if (k.uListLines >= k.uRows)
                {
                    continue;
                }
                Run* const p = AddRun(s, i, pc + akRows[r].uStart, akRows[r].uLength, uTextHeight, kafWhite);
                if (!p)
                {
                    continue;
                }
                p->afAt[0] = k.afRect[0] + (fIx + kTextGap) * fS;
                p->afAt[1] = k.afRect[1] + fIy * fS + (float)(k.uListLines * k.kFont.uCell);
                p->bClip = true;
                p->afClip[0] = k.afRect[0] + fIx * fS;
                p->afClip[1] = k.afRect[1] + fIy * fS;
                p->afClip[2] = (k.afLaid[2] - fSw - fIx * 2.0f) * fS;
                p->afClip[3] = (float)(k.uRows * k.kFont.uCell);
            }
            pc += uLength + 1;
        }
    }
}

void Build(Slot& s, unsigned int uWidth, unsigned int uHeight)
{
    const Dialog& kDialog = spDialogs[s.iDialog];
    const float fS = (float)uHeight / 768.0f;
    const float fSx = (float)uWidth / 1024.0f;
    s.fS = fS;
    s.fKx = fSx / fS;
    s.uWidth = uWidth;
    s.uHeight = uHeight;
    s.bDirty = false;
    s.bDropsLogged = false;
    const float fDx = Centred(kDialog.uW, 1024.0f);
    const float fDy = Centred(kDialog.uH, 768.0f);
    const unsigned int uByAspect = (unsigned int)floor((double)uWidth / s.dAspect);
    const unsigned int uTextHeight = uHeight < uByAspect ? uHeight : uByAspect;
    const float fEffect = (float)(int)((double)(float)((double)uTextHeight / 600.0) + 0.5);
    delete s.pText;
    s.pText = 0;
    s.uRuns = 0;
    s.uRunsDropped = 0;
    const bool bText = GalacticText::Begin();
    for (unsigned int i = 0; i < s.uItems; ++i)
    {
        Item& k = s.pItems[i];
        const Gadget& g = *k.pGadget;
        k.afLaid[0] = ((float)g.iX + fDx) * s.fKx;
        k.afLaid[1] = (float)g.iY + fDy;
        k.afLaid[2] = (float)g.iW * s.fKx;
        k.afLaid[3] = (float)g.iH;
        k.kFont.uPixels = GalacticText::FontPixelsAt(uTextHeight, (float)k.kFont.iSize);
        k.kFont.uCell = bText ? GalacticText::InkCell(k.kFont.acFace, k.kFont.uPixels, k.kFont.dStretch) : 0;
        k.uListLines = 0;
        float afBox[4] = { k.afLaid[0], k.afLaid[1], k.afLaid[2], k.afLaid[3] };
        if (k.uRole == kRoleButton)
        {
            ButtonBox(s, k, afBox);
        }
        else if (k.uRole == kRoleList)
        {
            const float fRow = k.kFont.uCell ? (float)k.kFont.uCell / fS : 1.0f;
            const float fIy = k.afInset[1] * 2.0f;
            const float fRows = floorf((k.afLaid[3] - fIy * 2.0f) / fRow);
            k.uRows = fRows > 0.0f ? (unsigned int)fRows : 0;
            k.fListHeight = (float)k.uRows * fRow + fIy * 2.0f;
            afBox[3] = k.fListHeight;
        }
        for (int c = 0; c < 4; ++c)
        {
            k.afRect[c] = afBox[c] * fS;
        }
        FocUi::SetScreenRect(k.iWidget, k.afRect);
        if (bText && k.kFont.uCell)
        {
            BuildText(s, i, uTextHeight, fEffect);
        }
    }
    s.pText = bText ? GalacticText::End() : 0;
    LOG(LogEaw, Inform,
        "focdialog %s laid out for %ux%u: scale %.4f widen %.4f, offset %.0f %.0f, text height %u, %u labels%s",
        kDialog.pcId, uWidth, uHeight, fS, s.fKx, fDx, fDy, uTextHeight, s.uRuns,
        s.uRunsDropped ? ", labels dropped" : "");
}

void Quad(Slot& s, const Pic& k, float fX, float fY, float fW, float fH, unsigned int uColour, bool bAdditive,
          const float* pfClip)
{
    if (!k.pTexture || !(fW > 0.0f) || !(fH > 0.0f))
    {
        return;
    }
    float afX[2] = { floorf(fX + 0.5f), floorf(fX + fW + 0.5f) };
    float afY[2] = { floorf(fY + 0.5f), floorf(fY + fH + 0.5f) };
    float afU[2] = { k.afUv[0], k.afUv[2] };
    float afV[2] = { k.afUv[1], k.afUv[3] };
    if (pfClip)
    {
        const float afLo[2] = { floorf(pfClip[0] + 0.5f), floorf(pfClip[1] + 0.5f) };
        const float afHi[2] = { floorf(pfClip[0] + pfClip[2] + 0.5f), floorf(pfClip[1] + pfClip[3] + 0.5f) };
        float* const apfPos[2] = { afX, afY };
        float* const apfTex[2] = { afU, afV };
        for (int a = 0; a < 2; ++a)
        {
            float* const p = apfPos[a];
            float* const t = apfTex[a];
            const float fSpan = p[1] - p[0];
            const float fLo = p[0] < afLo[a] ? afLo[a] : p[0];
            const float fHi = p[1] > afHi[a] ? afHi[a] : p[1];
            if (!(fSpan > 0.0f) || !(fHi > fLo))
            {
                return;
            }
            const float fT0 = t[0] + (t[1] - t[0]) * (fLo - p[0]) / fSpan;
            const float fT1 = t[0] + (t[1] - t[0]) * (fHi - p[0]) / fSpan;
            p[0] = fLo;
            p[1] = fHi;
            t[0] = fT0;
            t[1] = fT1;
        }
    }
    if (!(afX[1] > afX[0]) || !(afY[1] > afY[0]))
    {
        return;
    }
    if (s.uQuads >= kMaxQuads)
    {
        ++s.uQuadsDropped;
        return;
    }
    if (!s.uCalls || s.pCalls[s.uCalls - 1].pTexture != k.pTexture || s.pCalls[s.uCalls - 1].bAdditive != bAdditive)
    {
        if (s.uCalls >= kMaxCalls)
        {
            ++s.uQuadsDropped;
            return;
        }
        Call& c = s.pCalls[s.uCalls++];
        c.pTexture = k.pTexture;
        c.bAdditive = bAdditive;
        c.uFirst = s.uQuads * 6;
        c.uTriangles = 0;
    }
    const float fHalf = RedRenderer::pcHalfPixel();
    const unsigned int auCorner[6] = { 0, 1, 2, 1, 3, 2 };
    PrimVertex* const pOut = s.pVertices + s.uQuads * 6;
    for (unsigned int i = 0; i < 6; ++i)
    {
        const unsigned int c = auCorner[i];
        PrimVertex& v = pOut[i];
        v.afPos[0] = afX[c & 1] - fHalf;
        v.afPos[1] = afY[c >> 1] - fHalf;
        v.afPos[2] = 0.0f;
        v.uColor = uColour;
        v.afUv[0] = afU[c & 1];
        v.afUv[1] = afV[c >> 1];
    }
    ++s.uQuads;
    s.pCalls[s.uCalls - 1].uTriangles += 2;
}

float PicW(const Pic& k)
{
    return k.pTexture ? k.afSize[0] : 0.0f;
}

float PicH(const Pic& k)
{
    return k.pTexture ? k.afSize[1] : 0.0f;
}

struct Put
{
    unsigned int uPiece;
    float x;
    float y;
    float w;
    float h;
};

void Frame(Slot& s, const Pic* p, float fX, float fY, float w, float h, bool bOutside, bool bBackground,
           unsigned int uColour)
{
    const float S = s.fS;
    float ox = 0.0f;
    float oy = 0.0f;
    if (bBackground)
    {
        Quad(s, p[kBackground], fX, fY, w * S, h * S, uColour, false, 0);
    }
    if (bOutside)
    {
        const float l = PicW(p[kLeft]);
        const float t = PicH(p[kTop]);
        const float r = PicW(p[kRight]);
        const float b = PicH(p[kBottom]);
        ox = -l;
        oy = -t;
        w += l + r;
        h += t + b;
    }
    const float tlw = PicW(p[kTopLeft]);
    const float tlh = PicH(p[kTopLeft]);
    const float trw = PicW(p[kTopRight]);
    const float trh = PicH(p[kTopRight]);
    const float blw = PicW(p[kBottomLeft]);
    const float blh = PicH(p[kBottomLeft]);
    const float brw = PicW(p[kBottomRight]);
    const float brh = PicH(p[kBottomRight]);
    const float tt = PicW(p[kTopTransitionLeft]);
    const float ttr = PicW(p[kTopTransitionRight]);
    const float bt = PicW(p[kBottomTransitionLeft]);
    const float btr = PicW(p[kBottomTransitionRight]);
    const float lt = PicH(p[kLeftTransitionTop]);
    const float ltb = PicH(p[kLeftTransitionBottom]);
    const float rt = PicH(p[kRightTransitionTop]);
    const float rtb = PicH(p[kRightTransitionBottom]);
    const Put akPut[16] = {
        { kTop, tlw + tt, 0.0f, w - tlw - trw - tt - ttr, PicH(p[kTop]) },
        { kBottom, blw + bt, h - PicH(p[kBottom]), w - blw - brw - bt - btr, PicH(p[kBottom]) },
        { kLeft, 0.0f, tlh + lt, PicW(p[kLeft]), h - tlh - blh - lt - ltb },
        { kRight, w - PicW(p[kRight]), trh + rt, PicW(p[kRight]), h - trh - brh - rt - rtb },
        { kTopTransitionLeft, tlw, 0.0f, tt, PicH(p[kTopTransitionLeft]) },
        { kTopTransitionRight, w - trw - ttr, 0.0f, ttr, PicH(p[kTopTransitionRight]) },
        { kBottomTransitionLeft, blw, h - PicH(p[kBottomTransitionLeft]), bt, PicH(p[kBottomTransitionLeft]) },
        { kBottomTransitionRight, w - brw - btr, h - PicH(p[kBottomTransitionRight]), btr,
          PicH(p[kBottomTransitionRight]) },
        { kLeftTransitionTop, 0.0f, tlh, PicW(p[kLeftTransitionTop]), lt },
        { kLeftTransitionBottom, 0.0f, h - blh - ltb, PicW(p[kLeftTransitionBottom]), ltb },
        { kRightTransitionTop, w - PicW(p[kRightTransitionTop]), trh, PicW(p[kRightTransitionTop]), rt },
        { kRightTransitionBottom, w - PicW(p[kRightTransitionBottom]), h - brh - rtb, PicW(p[kRightTransitionBottom]),
          rtb },
        { kTopLeft, 0.0f, 0.0f, tlw, tlh },
        { kTopRight, w - trw, 0.0f, trw, trh },
        { kBottomLeft, 0.0f, h - blh, blw, blh },
        { kBottomRight, w - brw, h - brh, brw, brh },
    };
    for (unsigned int i = 0; i < 16; ++i)
    {
        const Put& k = akPut[i];
        if (k.w > 0.0f && k.h > 0.0f)
        {
            Quad(s, p[k.uPiece], fX + (k.x + ox) * S, fY + (k.y + oy) * S, k.w * S, k.h * S, uColour, false, 0);
        }
    }
}

bool Over(float fX, float fY, float fW, float fH)
{
    return (float)siHoverX >= fX && (float)siHoverY >= fY && (float)siHoverX < fX + fW && (float)siHoverY < fY + fH;
}

const Pic& State(const Pic* p, bool bOver, bool bDown, bool bOff, unsigned int uStates)
{
    if (bOff)
    {
        return uStates > 3 && p[3].pTexture ? p[3] : p[0];
    }
    if (bOver && bDown && p[2].pTexture)
    {
        return p[2];
    }
    if (bOver && !bDown && p[1].pTexture)
    {
        return p[1];
    }
    return p[0];
}

void EmitRuns(Slot& s, unsigned int uItem, unsigned int* puRun, unsigned int uColour, unsigned int uShine)
{
    const float fAtlas = (float)GalacticText::kAtlasSize;
    for (; *puRun < s.uRuns && s.pRuns[*puRun].uItem == uItem; ++*puRun)
    {
        const Run& r = s.pRuns[*puRun];
        for (int i = 0; i < (r.bShine ? 2 : 1); ++i)
        {
            const GalacticText::Label& l = i ? r.kShine : r.kBase;
            Pic k;
            memset(&k, 0, sizeof(k));
            k.pTexture = s.pText;
            k.afUv[0] = (float)l.uX / fAtlas;
            k.afUv[1] = (float)l.uY / fAtlas;
            k.afUv[2] = (float)(l.uX + l.uWidth) / fAtlas;
            k.afUv[3] = (float)(l.uY + l.uHeight) / fAtlas;
            Quad(s, k, r.afAt[0], r.afAt[1], (float)l.uWidth, (float)l.uHeight, i ? uShine : uColour, i != 0,
                 r.bClip ? r.afClip : 0);
        }
    }
}

void EmitButton(Slot& s, const Item& k, unsigned int uColour)
{
    const float* const r = k.afRect;
    const bool bOver = Over(r[0], r[1], r[2], r[3]);
    unsigned int uState = !k.bEnabled ? 3 : bOver && sbHoverDown ? 2 : bOver ? 1 : 0;
    if (!k.akPic[uState * 3 + 1].pTexture)
    {
        uState = 0;
    }
    const Pic* const p = &k.akPic[uState * 3];
    if (p[1].pTexture && !p[1].bAtlas)
    {
        Quad(s, p[1], r[0], r[1], r[2], r[3], uColour, false, 0);
    }
    else if (p[1].pTexture)
    {
        const float fLw = PicW(p[0]) * s.fS;
        const float fRw = PicW(p[2]) * s.fS;
        Quad(s, p[1], r[0] + fLw, r[1], r[2] - fLw - fRw, r[3], uColour, false, 0);
        Quad(s, p[0], r[0], r[1], fLw, r[3], uColour, false, 0);
        Quad(s, p[2], r[0] + r[2] - fRw, r[1], fRw, r[3], uColour, false, 0);
    }
}

void EmitList(Slot& s, const Item& k, unsigned int uWhite)
{
    const float S = s.fS;
    const float* const r = k.afRect;
    const Pic* const p = &k.akPic[kListScroll];
    const float fSw = PicW(p[0]);
    const bool bOff = k.uListLines <= k.uRows;
    const float fH = k.fListHeight;
    const float fUp = p[0].pTexture ? PicH(p[0]) : fSw;
    const float fDown = p[4].pTexture ? PicH(p[4]) : fSw;
    const float fTab = p[12].pTexture ? PicH(p[12]) : fSw;
    const float fTrack = fH - fUp - fDown > 0.0f ? fH - fUp - fDown : 0.0f;
    const float fX = r[0] + (k.afLaid[2] - fSw - k.afInset[2]) * S;
    const float afTop[4] = { 0.0f, fH - fDown, fUp, fUp };
    const float afHeight[4] = { fUp, fDown, fTrack, fTab };
    for (unsigned int part = 0; part < 4; ++part)
    {
        const float fY = r[1] + afTop[part] * S;
        const bool bOver = part != 2 && Over(fX, fY, fSw * S, afHeight[part] * S);
        Quad(s, State(p + part * 4, bOver, sbHoverDown, bOff, 4), fX, fY, fSw * S, afHeight[part] * S, uWhite, false,
             0);
    }
}

void EmitTrack(Slot& s, const Item& k, unsigned int uWhite)
{
    const float S = s.fS;
    const float* const r = k.afRect;
    const float cw = k.afLaid[2];
    const float ch = k.afLaid[3];
    const Pic& kTab = k.akPic[9];
    const float fTab = kTab.pTexture ? floorf(kTab.afSize[1] * cw / kTab.afSize[0] + 0.5f) : cw;
    TrackGeometry g;
    TrackOf(s, k, &g);
    const float afTop[4] = { 0.0f, ch - cw, cw, (g.fTabTop - r[1]) / S };
    const float afHeight[4] = { cw, cw, ch - 2.0f * cw, fTab };
    for (unsigned int part = 0; part < 4; ++part)
    {
        const float fY = r[1] + afTop[part] * S;
        const bool bOver = Over(r[0], fY, cw * S, afHeight[part] * S);
        Quad(s, State(k.akPic + part * 3, bOver, sbHoverDown, false, 3), r[0], fY, cw * S, afHeight[part] * S, uWhite,
             false, 0);
    }
}

void Emit(Slot& s)
{
    s.uQuads = 0;
    s.uCalls = 0;
    s.uQuadsDropped = 0;
    const float S = s.fS;
    const unsigned int uWhite = GalacticMaterial::Color(1.0f, 1.0f, 1.0f, 1.0f);
    Pic kVeil;
    memset(&kVeil, 0, sizeof(kVeil));
    kVeil.pTexture = GalacticMaterial::White();
    kVeil.afUv[2] = kVeil.afUv[3] = 1.0f;
    Quad(s, kVeil, 0.0f, 0.0f, (float)s.uWidth, (float)s.uHeight, GalacticMaterial::Color(0.0f, 0.0f, 0.0f, kVeilAlpha),
         false, 0);
    Frame(s, s.akFrame, 0.0f, 0.0f, 1024.0f * s.fKx, 768.0f, true, true, uWhite);
    unsigned int uRun = 0;
    for (unsigned int i = 0; i < s.uItems; ++i)
    {
        const Item& k = s.pItems[i];
        while (uRun < s.uRuns && s.pRuns[uRun].uItem < i)
        {
            ++uRun;
        }
        if (!k.bShown)
        {
            continue;
        }
        const bool bOff = k.uRole == kRoleButton && !k.bEnabled;
        const unsigned int uColour = bOff ? GalacticMaterial::Color(1.0f, 1.0f, 1.0f, kDisabledAlpha) : uWhite;
        const unsigned int uShine =
            bOff ? GalacticMaterial::Color(kDisabledAlpha, kDisabledAlpha, kDisabledAlpha, 1.0f) : uWhite;
        if (k.uRole == kRoleButton)
        {
            EmitButton(s, k, uColour);
        }
        else if (k.uRole == kRoleImage)
        {
            if (!k.bNoFrame)
            {
                Frame(s, k.akPic, k.afRect[0], k.afRect[1], k.afLaid[2], k.afLaid[3], false, false, uWhite);
            }
            const float* const n = k.afInset;
            Quad(s, k.kImage, k.afRect[0] + n[0] * S, k.afRect[1] + n[1] * S, (k.afLaid[2] - n[0] - n[2]) * S,
                 (k.afLaid[3] - n[1] - n[3]) * S, uWhite, false, 0);
        }
        else if (k.uRole == kRoleList)
        {
            Frame(s, k.akPic, k.afRect[0], k.afRect[1], k.afLaid[2] - PicW(k.akPic[kListScroll]), k.fListHeight, false,
                  true, uWhite);
            EmitRuns(s, i, &uRun, uWhite, uWhite);
            EmitList(s, k, uWhite);
        }
        else if (k.uRole == kRoleTrack)
        {
            EmitTrack(s, k, uWhite);
        }
        EmitRuns(s, i, &uRun, uColour, uShine);
    }
}

void Resolve(Slot& s)
{
    const char* const pcDialog = spDialogs[s.iDialog].pcId;
    char acKey[80];
    for (unsigned int f = 0; f < kFramePieces; ++f)
    {
        snprintf(acKey, sizeof(acKey), "Frame_%s", kapcFrame[f]);
        TexImage(pcDialog, 0, acKey, &s.akFrame[f]);
    }
    const Pic& kBack = s.akFrame[kBackground];
    s.dAspect = kBack.pTexture && kBack.afSize[1] > 0.0f && kBack.afSize[0] / kBack.afSize[1] > 4.0f / 3.0f
                    ? (double)kBack.afSize[0] / kBack.afSize[1]
                    : 4.0 / 3.0;
    for (unsigned int i = 0; i < s.uItems; ++i)
    {
        Item& k = s.pItems[i];
        const Gadget& g = *k.pGadget;
        const char* const pcId = g.pcId;
        if (k.uRole == kRoleButton)
        {
            for (unsigned int st = 0; st < 4; ++st)
            {
                for (unsigned int c = 0; c < 3; ++c)
                {
                    snprintf(acKey, sizeof(acKey), "Button_%s%s", kapcCaps[c], kapcStates[st]);
                    TexImage(pcDialog, pcId, acKey, &k.akPic[st * 3 + c]);
                }
            }
            ReadFont(pcDialog, pcId, "Push_Button", &k.kFont);
        }
        else if (k.uRole == kRoleText)
        {
            ReadFont(pcDialog, pcId,
                     g.uKind == FocDialog::kRText   ? "R_Text"
                     : g.uKind == FocDialog::kCText ? "C_Text"
                                                    : "L_Text",
                     &k.kFont);
        }
        else if (k.uRole == kRoleImage || k.uRole == kRoleList)
        {
            for (unsigned int f = 0; f < kFramePieces; ++f)
            {
                if (k.uRole == kRoleImage && f == kBackground)
                {
                    continue;
                }
                snprintf(acKey, sizeof(acKey), "Small_Frame_%s", kapcFrame[f]);
                TexImage(pcDialog, pcId, acKey, &k.akPic[f]);
            }
            Insets(pcDialog, pcId, k.afInset);
            if (k.uRole == kRoleImage)
            {
                ReadFont(pcDialog, pcId, "Overlay_Caption_Text", &k.kFont);
            }
            for (unsigned int part = 0; k.uRole == kRoleList && part < 4; ++part)
            {
                for (unsigned int st = 0; st < 4; ++st)
                {
                    snprintf(acKey, sizeof(acKey), "%s%s", kapcListParts[part], kapcStates[st]);
                    TexImage(pcDialog, pcId, acKey, &k.akPic[kListScroll + part * 4 + st]);
                }
            }
            if (k.uRole == kRoleList)
            {
                ReadFont(pcDialog, pcId, "List_Box", &k.kFont);
            }
        }
        else if (k.uRole == kRoleTrack)
        {
            for (unsigned int part = 0; part < 4; ++part)
            {
                for (unsigned int st = 0; st < 3; ++st)
                {
                    snprintf(acKey, sizeof(acKey), "%s%s", kapcTrackParts[part], kapcStates[st]);
                    TexImage(pcDialog, pcId, acKey, &k.akPic[part * 3 + st]);
                }
            }
        }
    }
}

void CloseSlot(unsigned int uSlot)
{
    Slot& s = saSlots[uSlot];
    const int iBase = spWidgetBase ? spWidgetBase[s.iDialog] : -1;
    for (unsigned int i = 0; iBase >= 0 && i < s.uItems; ++i)
    {
        FocUi::SetVisible(iBase + (int)i, false);
        FocUi::SetHandler(iBase + (int)i, 0);
    }
    LOG(LogEaw, Inform, "focdialog close %s", spDialogs[s.iDialog].pcId);
    if (siPressDialog == s.iDialog)
    {
        siPressDialog = -1;
    }
    FreeSlot(s);
    for (unsigned int i = uSlot + 1; i < suOpen; ++i)
    {
        saSlots[i - 1] = saSlots[i];
    }
    --suOpen;
    memset(&saSlots[suOpen], 0, sizeof(saSlots[suOpen]));
    saSlots[suOpen].iDialog = -1;
}

bool AddWidgets(int iDialog)
{
    if (spWidgetBase[iDialog] >= 0)
    {
        return true;
    }
    const Dialog& kDialog = spDialogs[iDialog];
    if (!FocUi::Reserve(kDialog.uGadgets))
    {
        LOG(LogEaw, Error, "focdialog: no memory for the %u widgets of %s", kDialog.uGadgets, kDialog.pcId);
        return false;
    }
    const float afZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    const int iBase = (int)FocUi::Count();
    for (unsigned int i = 0; i < kDialog.uGadgets; ++i)
    {
        const Gadget& g = spGadgets[kDialog.uFirst + i];
        char acName[96];
        _snprintf(acName, sizeof(acName), "%s/%s", kDialog.pcId, g.pcId);
        acName[sizeof(acName) - 1] = 0;
        FocUi::AddWidget(acName, WidgetKind(RoleOf(g)), afZero, afZero, false, false);
    }
    spWidgetBase[iDialog] = iBase;
    return true;
}
}

bool FocDialog::Load()
{
    Release();
    size_t uSize = 0;
    char* const pcRc = (char*)FocVfs::Read(kRcKey, &uSize);
    if (!pcRc)
    {
        LOG(LogEaw, Error, "focdialog: %s is missing, no FoC dialogs", kRcKey);
        return false;
    }
    suPoolCap = uSize + 64 * 1024;
    spPool = (char*)EawAlloc(suPoolCap);
    spDialogs = (Dialog*)EawAlloc(sizeof(Dialog) * kMaxDialogs);
    spGadgets = (Gadget*)EawAlloc(sizeof(Gadget) * kMaxControls);
    spWidgetBase = (int*)EawAlloc(sizeof(int) * kMaxDialogs);
    if (!spPool || !spDialogs || !spGadgets || !spWidgetBase)
    {
        FocVfs::Free(pcRc);
        LOG(LogEaw, Error, "focdialog: no memory for the dialog tables");
        Release();
        return false;
    }
    for (unsigned int i = 0; i < kMaxDialogs; ++i)
    {
        spWidgetBase[i] = -1;
    }
    ParseRc(pcRc, uSize);
    FocVfs::Free(pcRc);
    sbArt = FocUiStyle::LoadArt(&skArt) && skArt.pTexture;
    const FocDatabase::Node uRoot = FocDatabase::FileRoot(kXmlKey);
    suTextures = FindSection(uRoot, "Textures");
    suFonts = FindSection(uRoot, "Fonts");
    if (suTextures == FocDatabase::kNone || suFonts == FocDatabase::kNone)
    {
        LOG(LogEaw, Warning, "focdialog: %s has %s, dialogs draw without them", kXmlKey,
            uRoot == FocDatabase::kNone ? "not loaded" : "no Textures or no Fonts section");
    }
    for (unsigned int d = 0; d < suDialogs; ++d)
    {
        const Dialog& k = spDialogs[d];
        LOG(LogEaw, Inform, "focdialog %s %ux%u controls %u", k.pcId, k.uW, k.uH, k.uGadgets);
    }
    for (unsigned int i = 0; i < sizeof(kapcGalactic) / sizeof(kapcGalactic[0]); ++i)
    {
        const int iDialog = Find(kapcGalactic[i]);
        if (iDialog < 0)
        {
            LOG(LogEaw, Warning, "focdialog: %s is not in %s", kapcGalactic[i], kRcKey);
            continue;
        }
        for (unsigned int c = 0; c < spDialogs[iDialog].uGadgets; ++c)
        {
            LogGadget(spDialogs[iDialog], c);
        }
        AddWidgets(iDialog);
    }
    LOG(LogEaw, Inform,
        "focdialog: %u dialogs of %u, %u controls of %u, refused %u dialogs %u controls %u "
        "statements, redefined %u, strings %u of %u bytes, textures %u entries, fonts %u entries",
        suDialogs, kMaxDialogs, suGadgets, kMaxControls, suDialogsRefused, suGadgetsRefused,
        suStatementsRefused, suRedefined, (unsigned int)suPool, (unsigned int)suPoolCap,
        suTextures != FocDatabase::kNone ? Children(suTextures) : 0, suFonts != FocDatabase::kNone ? Children(suFonts) : 0);
    sbLoaded = true;
    return true;
}

void FocDialog::Release()
{
    while (suOpen)
    {
        CloseSlot(suOpen - 1);
    }
    FocUiStyle::FreeArt(&skArt);
    sbArt = false;
    EawFree(spWidgetBase);
    spWidgetBase = 0;
    EawFree(spPool);
    EawFree(spDialogs);
    EawFree(spGadgets);
    spPool = 0;
    spDialogs = 0;
    spGadgets = 0;
    suPool = suPoolCap = 0;
    suDialogs = suGadgets = 0;
    suDialogsRefused = suGadgetsRefused = suStatementsRefused = suRedefined = 0;
    suTextures = suFonts = FocDatabase::kNone;
    sbLoaded = false;
}

const Dialog* FocDialog::At(unsigned int uDialog)
{
    return uDialog < suDialogs ? &spDialogs[uDialog] : 0;
}

const Gadget* FocDialog::GadgetAt(unsigned int uGadget)
{
    return uGadget < suGadgets ? &spGadgets[uGadget] : 0;
}

const char* FocDialog::KindName(unsigned int uKind)
{
    static const char* const kapcKinds[] = { "PUSHBUTTON", "DEFPUSHBUTTON", "LTEXT",   "CTEXT",
                                             "RTEXT",      "GROUPBOX",      "EDITTEXT", "COMBOBOX",
                                             "LISTBOX",    "SCROLLBAR",     "CONTROL" };
    return uKind < kGadgetKinds ? kapcKinds[uKind] : "UNKNOWN";
}

int FocDialog::Find(const char* pcDialog)
{
    for (unsigned int d = 0; pcDialog && d < suDialogs; ++d)
    {
        if (strcmp(spDialogs[d].pcId, pcDialog) == 0)
        {
            return (int)d;
        }
    }
    return -1;
}

int FocDialog::Open(const char* pcDialog)
{
    const int iDialog = Find(pcDialog);
    if (iDialog < 0)
    {
        LOG(LogEaw, Warning, "focdialog: %s is not a dialog", pcDialog ? pcDialog : "(null)");
        return -1;
    }
    if (SlotOf(iDialog))
    {
        return iDialog;
    }
    if (!FullScreen(pcDialog))
    {
        LOG(LogEaw, Warning, "focdialog: %s is not anchored at 9, only the full-screen dialogs are ported", pcDialog);
        return -1;
    }
    if (suOpen >= kMaxOpen)
    {
        LOG(LogEaw, Warning, "focdialog: %s refused, %u dialogs are already open", pcDialog, suOpen);
        return -1;
    }
    if (!AddWidgets(iDialog))
    {
        return -1;
    }
    const Dialog& kDialog = spDialogs[iDialog];
    Slot& s = saSlots[suOpen];
    memset(&s, 0, sizeof(s));
    s.iDialog = iDialog;
    s.uItems = kDialog.uGadgets;
    s.pItems = (Item*)EawAlloc(sizeof(Item) * (kDialog.uGadgets ? kDialog.uGadgets : 1));
    s.pRuns = (Run*)EawAlloc(sizeof(Run) * kMaxRuns);
    s.pVertices = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * 6 * kMaxQuads);
    s.pCalls = (Call*)EawAlloc(sizeof(Call) * kMaxCalls);
    if (!s.pItems || !s.pRuns || !s.pVertices || !s.pCalls)
    {
        FreeSlot(s);
        LOG(LogEaw, Error, "focdialog: no memory to open %s", pcDialog);
        return -1;
    }
    memset(s.pItems, 0, sizeof(Item) * kDialog.uGadgets);
    ++suOpen;
    unsigned int auRoles[6] = {};
    for (unsigned int i = 0; i < s.uItems; ++i)
    {
        Item& k = s.pItems[i];
        k.pGadget = &spGadgets[kDialog.uFirst + i];
        k.uRole = RoleOf(*k.pGadget);
        k.iWidget = spWidgetBase[iDialog] + (int)i;
        k.bShown = k.uRole != kRoleNone && k.uRole != kRoleTrack;
        k.bEnabled = true;
        ++auRoles[k.uRole];
        if (k.uRole == kRoleButton || k.uRole == kRoleText)
        {
            LocalText(k.pGadget->pcText, k.acText);
        }
        FocUi::SetVisible(k.iWidget, k.bShown);
        FocUi::SetHandler(k.iWidget, k.uRole == kRoleButton ? PressWidget : 0);
    }
    Resolve(s);
    s.bDirty = true;
    LOG(LogEaw, Inform,
        "focdialog open %s: widgets %d..%d, buttons %u, texts %u, images %u, lists %u, trackbars %u, unported %u, "
        "aspect %.4f",
        pcDialog, spWidgetBase[iDialog], spWidgetBase[iDialog] + (int)s.uItems - 1, auRoles[kRoleButton],
        auRoles[kRoleText], auRoles[kRoleImage], auRoles[kRoleList], auRoles[kRoleTrack], auRoles[kRoleNone],
        s.dAspect);
    for (unsigned int i = 0; i < s.uItems; ++i)
    {
        if (s.pItems[i].uRole == kRoleNone)
        {
            LOG(LogEaw, Inform, "focdialog %s: %s %s class \"%s\" is not ported and stays hidden", pcDialog,
                KindName(s.pItems[i].pGadget->uKind), s.pItems[i].pGadget->pcId, s.pItems[i].pGadget->pcClass);
        }
    }
    return iDialog;
}

void FocDialog::Close(int iDialog)
{
    for (unsigned int i = 0; i < suOpen; ++i)
    {
        if (saSlots[i].iDialog == iDialog)
        {
            CloseSlot(i);
            return;
        }
    }
}

bool FocDialog::IsOpen(int iDialog)
{
    return SlotOf(iDialog) != 0;
}

unsigned int FocDialog::OpenCount()
{
    return suOpen;
}

int FocDialog::Control(int iDialog, const char* pcId)
{
    const Item* const p = ItemOf(iDialog, pcId);
    return p ? p->iWidget : -1;
}

void FocDialog::SetText(int iDialog, const char* pcId, const wchar_t* pcText)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (!p)
    {
        return;
    }
    wchar_t acText[kMaxText + 1];
    wcsncpy(acText, pcText ? pcText : L"", kMaxText);
    acText[kMaxText] = 0;
    if (wcscmp(acText, p->acText) != 0)
    {
        wcscpy(p->acText, acText);
        SlotOf(iDialog)->bDirty = true;
    }
}

void FocDialog::SetTextList(int iDialog, const char* pcId, const wchar_t* const* ppcLines, unsigned int uLines)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (!p || p->uRole != kRoleList)
    {
        return;
    }
    size_t uChars = 0;
    for (unsigned int i = 0; i < uLines; ++i)
    {
        uChars += (ppcLines[i] ? wcslen(ppcLines[i]) : 0) + 1;
    }
    wchar_t* const pcLines = (wchar_t*)EawAlloc(sizeof(wchar_t) * (uChars ? uChars : 1));
    if (!pcLines)
    {
        LOG(LogEaw, Error, "focdialog: no memory for the %s lines", pcId);
        return;
    }
    wchar_t* pcAt = pcLines;
    for (unsigned int i = 0; i < uLines; ++i)
    {
        const size_t uLength = ppcLines[i] ? wcslen(ppcLines[i]) : 0;
        wmemcpy(pcAt, ppcLines[i] ? ppcLines[i] : L"", uLength);
        pcAt[uLength] = 0;
        pcAt += uLength + 1;
    }
    EawFree(p->pcLines);
    p->pcLines = pcLines;
    p->uLines = uLines;
    SlotOf(iDialog)->bDirty = true;
}

void FocDialog::SetImage(int iDialog, const char* pcId, const char* pcTexture)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (!p || p->uRole != kRoleImage)
    {
        return;
    }
    if (!Image(pcTexture, &p->kImage) && pcTexture && pcTexture[0])
    {
        LOG(LogEaw, Warning, "focdialog: %s image %s is not in MT_CommandBar or the textures", pcId, pcTexture);
    }
}

void FocDialog::Show(int iDialog, const char* pcId, bool bShow)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (p && p->uRole != kRoleNone)
    {
        p->bShown = bShow;
        FocUi::SetVisible(p->iWidget, bShow);
    }
}

void FocDialog::OnPress(int iDialog, const char* pcId, Press pfn)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (p && p->uRole == kRoleButton)
    {
        p->pfnPress = pfn;
    }
}

void FocDialog::ImageText(int iDialog, const char* pcId, const wchar_t* pcText)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (p && p->uRole == kRoleImage)
    {
        wchar_t acText[kMaxText + 1];
        wcsncpy(acText, pcText ? pcText : L"", kMaxText);
        acText[kMaxText] = 0;
        if (wcscmp(acText, p->acText) != 0)
        {
            wcscpy(p->acText, acText);
            SlotOf(iDialog)->bDirty = true;
        }
    }
}

void FocDialog::ImageFrame(int iDialog, const char* pcId, bool bOn)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (p && p->uRole == kRoleImage)
    {
        p->bNoFrame = !bOn;
    }
}

void FocDialog::Scroll(int iDialog, const char* pcId, int iMax, Change pfn, const int* piWheelRect)
{
    Item* const p = ItemOf(iDialog, pcId);
    if (!p || p->uRole != kRoleTrack)
    {
        return;
    }
    p->iMax = iMax > 0 ? iMax : 0;
    p->iValue = 0;
    p->pfnChange = pfn;
    p->bWheel = piWheelRect != 0 && iMax > 0;
    for (int c = 0; c < 4; ++c)
    {
        p->aiWheel[c] = piWheelRect ? piWheelRect[c] : 0;
    }
    p->bShown = iMax > 0;
    FocUi::SetVisible(p->iWidget, p->bShown);
    FocUi::SetHandler(p->iWidget, iMax > 0 ? PressTrack : 0);
    LOG(LogEaw, Inform, "focdialog %s: %s scroll range %d", spDialogs[iDialog].pcId, pcId, p->iMax);
}

void FocDialog::Wheel(int iX, int iY, int iNotches)
{
    if (!suOpen || !iNotches)
    {
        return;
    }
    Slot& s = saSlots[suOpen - 1];
    const Dialog& kDialog = spDialogs[s.iDialog];
    const float fDx = Centred(kDialog.uW, 1024.0f);
    const float fDy = Centred(kDialog.uH, 768.0f);
    for (unsigned int i = 0; i < s.uItems; ++i)
    {
        Item& k = s.pItems[i];
        if (k.uRole != kRoleTrack || k.iMax <= 0 || !k.bShown)
        {
            continue;
        }
        const float* const r = k.afRect;
        bool bOver = (float)iX >= r[0] && (float)iY >= r[1] && (float)iX < r[0] + r[2] && (float)iY < r[1] + r[3];
        if (!bOver && k.bWheel)
        {
            const float fX = ((float)k.aiWheel[0] + fDx) * s.fKx * s.fS;
            const float fY = ((float)k.aiWheel[1] + fDy) * s.fS;
            const float fW = (float)k.aiWheel[2] * s.fKx * s.fS;
            const float fH = (float)k.aiWheel[3] * s.fS;
            bOver = (float)iX >= fX && (float)iY >= fY && (float)iX < fX + fW && (float)iY < fY + fH;
        }
        if (bOver)
        {
            SetValue(s.iDialog, k, (float)(k.iValue - (iNotches > 0 ? 1 : -1)));
        }
    }
}

void FocDialog::Hover(int iX, int iY, bool bDown)
{
    siHoverX = iX;
    siHoverY = iY;
    sbHoverDown = bDown;
    if (siDragDialog < 0)
    {
        return;
    }
    Slot* const p = SlotOf(siDragDialog);
    if (!bDown || !p || suDragItem >= p->uItems)
    {
        siDragDialog = -1;
        return;
    }
    SetValue(p->iDialog, p->pItems[suDragItem], TrackAt(*p, p->pItems[suDragItem], iY));
}

void FocDialog::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!suOpen || !uWidth || !uHeight)
    {
        return;
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    for (unsigned int i = 0; i < suOpen; ++i)
    {
        Slot& s = saSlots[i];
        if (s.bDirty || s.uWidth != uWidth || s.uHeight != uHeight)
        {
            Build(s, uWidth, uHeight);
        }
        Emit(s);
        if (s.uQuadsDropped && !s.bDropsLogged)
        {
            s.bDropsLogged = true;
            LOG(LogEaw, Warning, "focdialog %s: %u quads dropped (%u of %u)", spDialogs[s.iDialog].pcId,
                s.uQuadsDropped, s.uQuads, kMaxQuads);
        }
        for (unsigned int c = 0; c < s.uCalls; ++c)
        {
            const Call& k = s.pCalls[c];
            GalacticMaterial::DrawPrims(k.bAdditive, false, GalacticMaterial::PrimLinear, kScreen, k.pTexture,
                                        s.pVertices + k.uFirst, k.uTriangles);
        }
    }
}

bool FocDialog::HitTest(int iX, int iY, int iButton)
{
    siHoverX = iX;
    siHoverY = iY;
    if (!suOpen)
    {
        return false;
    }
    const Slot& s = saSlots[suOpen - 1];
    const int iBase = spWidgetBase[s.iDialog];
    FocUi::HitTestRange(iX, iY, iButton, (unsigned int)iBase, (unsigned int)iBase + s.uItems);
    return true;
}

void FocDialog::Up(int iX, int iY)
{
    siHoverX = iX;
    siHoverY = iY;
    const int iDialog = siPressDialog;
    siPressDialog = -1;
    if (iDialog < 0 || !suOpen || saSlots[suOpen - 1].iDialog != iDialog)
    {
        return;
    }
    Slot& s = saSlots[suOpen - 1];
    const int iBase = spWidgetBase[iDialog];
    if (suPressItem >= s.uItems ||
        FocUi::Pick(iX, iY, (unsigned int)iBase, (unsigned int)iBase + s.uItems) != iBase + (int)suPressItem)
    {
        return;
    }
    Item& k = s.pItems[suPressItem];
    if (siPressStep == 0)
    {
        if (k.pfnPress)
        {
            LOG(LogEaw, Inform, "focdialog %s: %s pressed", spDialogs[iDialog].pcId, k.pGadget->pcId);
            const FocDialog::Press pfn = k.pfnPress;
            pfn(iDialog);
        }
        return;
    }
    TrackGeometry g;
    TrackOf(s, k, &g);
    if (k.iMax > 0 && TrackStep(g, iY) == siPressStep)
    {
        SetValue(iDialog, k, (float)(k.iValue + siPressStep));
    }
}
