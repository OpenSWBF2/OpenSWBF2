#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "FocUi.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticScene.h"
#include "GalacticText.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using GalacticMaterial::PrimVertex;
using FocUiStyle::Floats;
using FocUiStyle::Icon;
using FocUiStyle::Style;
using GalacticCorruption::Check;
using GalacticCorruption::OfferRow;

const char kComponent[] = "corruption_shell";
const char kFallback[] = "i_corrupt_choice.alo";
const char kClose[] = "corrupt_close";
const unsigned int kMaxWidgets = 160;
const unsigned int kMaxArt = 64;
const unsigned int kMaxBones = 128;
const unsigned int kMaxLines = 96;
const unsigned int kLineText = 128;
const unsigned int kColumns = GalacticCorruption::kSlots;
const unsigned int kSlots = 8;
const char kLetters[] = "abc";

struct Art
{
    PrimVertex* pGui;
    PrimVertex* pScreen;
    unsigned int uTriangles;
    RedTexture* pTexture;
    unsigned int uColor;
    bool bAdditive;
};

struct Origin
{
    char acName[48];
    float af[2];
};

struct Line
{
    wchar_t acText[kLineText];
    unsigned int uLength;
    Style kStyle;
    float afGui[2];
    float afInk[3];
    float fAlpha;
    bool bLabel;
    GalacticText::Label kLabel;
};

struct Require
{
    unsigned int uKind;
    unsigned int uIcon;
    Icon kIcon;
    int iMission;
    FocDatabase::Object uType;
};

struct Column
{
    int iButton;
    float afRect[4];
    bool bRect;
    Icon kIcon;
    Require akRequire[3];
    unsigned int uRequire;
    Check kCheck;
};

const unsigned int kMission = 0;
const unsigned int kUnit = 1;
const unsigned int kPlanet = 2;

int saiWidgets[kMaxWidgets];
unsigned int suWidgets;
int siPanel = -1;
int siClose = -1;
float safCloseMesh[4];
bool sbCloseMesh;
float safPicture[4];
bool sbPicture;
Art saArt[kMaxArt];
unsigned int suArt;
Origin saOrigins[kMaxBones];
unsigned int suOrigins;
Column saColumns[kColumns];
Line saLines[kMaxLines];
unsigned int suLines;
unsigned int suLinesDropped;
FocUiStyle::Art skArt;
Icon skCloseArt;
Icon skCloseOver;
Icon skButtonOver;
RedTexture* spText;
bool sbOpen;
bool sbInfo;
bool sbDirty;
int siPlayer = -1;
unsigned int suPlanet;
unsigned int suActor;
unsigned int suOfferSerial;
unsigned int suOfferSeen;
OfferRow sakRows[kColumns];
unsigned int suRows;
unsigned int suDrawWidth;
unsigned int suDrawHeight;

const float* OriginOf(const char* pcName)
{
    for (unsigned int i = 0; i < suOrigins; ++i)
    {
        if (_stricmp(saOrigins[i].acName, pcName) == 0)
        {
            return saOrigins[i].af;
        }
    }
    return 0;
}

int FindWidget(const char* pcName)
{
    for (unsigned int i = 0; i < suWidgets; ++i)
    {
        if (_stricmp(FocUi::At((unsigned int)saiWidgets[i]).acName, pcName) == 0)
        {
            return saiWidgets[i];
        }
    }
    return -1;
}

bool Prefixed(const char* pcName, const char* pcPrefix)
{
    return _strnicmp(pcName, pcPrefix, strlen(pcPrefix)) == 0;
}

bool TextName(const char* pcName)
{
    return Prefixed(pcName, "corrupt_planet_title") || Prefixed(pcName, "corrupt_planet_defiler") ||
           Prefixed(pcName, "corrupt_title_") || Prefixed(pcName, "corrupt_cost_") || Prefixed(pcName, "corrupt_text0") ||
           Prefixed(pcName, "corrupt_icon_0");
}

int ButtonColumn(const char* pcName)
{
    if (!Prefixed(pcName, "corrupt_button_icon_") || !pcName[20] || pcName[21])
    {
        return -1;
    }
    const char* const pc = strchr(kLetters, (char)tolower((unsigned char)pcName[20]));
    return pc ? (int)(pc - kLetters) : -1;
}

unsigned int Localized(const char* pcKey, wchar_t* acOut, unsigned int uMax)
{
    unsigned int uLength = 0;
    const wchar_t* const pc = pcKey && pcKey[0] ? FocText::Find(pcKey, &uLength) : 0;
    uLength = pc ? (uLength < uMax - 1 ? uLength : uMax - 1) : 0;
    if (uLength)
    {
        memcpy(acOut, pc, uLength * sizeof(wchar_t));
    }
    acOut[uLength] = 0;
    return uLength;
}

unsigned int TypeText(FocDatabase::Object uType, wchar_t* acOut, unsigned int uMax)
{
    char acId[96];
    FocNumbers::Trim(FocDatabase::Get(uType, "Text_ID"), acId, sizeof(acId));
    const unsigned int uLength = Localized(acId, acOut, uMax);
    if (uLength)
    {
        return uLength;
    }
    const char* const pc = FocDatabase::Name(uType);
    unsigned int u = 0;
    for (; pc && pc[u] && u + 1 < uMax; ++u)
    {
        acOut[u] = (wchar_t)(unsigned char)pc[u];
    }
    acOut[u] = 0;
    return u;
}

unsigned int TextHeight()
{
    return GalacticText::TextHeight(suDrawWidth, suDrawHeight);
}

float GuiWidth(const Style& kStyle, const wchar_t* pc, unsigned int uLength)
{
    const float s = FocUi::PanelScale();
    const unsigned int uWidth =
        GalacticText::Width(pc, uLength, kStyle.acFace, GalacticText::FontPixelsAt(TextHeight(), kStyle.fPoint));
    return s > 0.0f ? (float)uWidth / s * kStyle.fScale : 0.0f;
}

unsigned int Wrap(const Style& kStyle, float fWidth, const wchar_t* pcText, wchar_t aacOut[][kLineText],
                  unsigned int uMax)
{
    unsigned int uOut = 0;
    wchar_t acLine[kLineText];
    unsigned int uLine = 0;
    const wchar_t* pc = pcText;
    while (*pc && uOut < uMax)
    {
        while (*pc && iswspace(*pc))
        {
            ++pc;
        }
        const wchar_t* pcEnd = pc;
        while (*pcEnd && !iswspace(*pcEnd))
        {
            ++pcEnd;
        }
        const unsigned int uWord = (unsigned int)(pcEnd - pc);
        if (!uWord)
        {
            break;
        }
        wchar_t acNext[kLineText];
        unsigned int uNext = 0;
        for (unsigned int i = 0; i < uLine && uNext + 1 < kLineText; ++i)
        {
            acNext[uNext++] = acLine[i];
        }
        if (uLine && uNext + 1 < kLineText)
        {
            acNext[uNext++] = L' ';
        }
        for (unsigned int i = 0; i < uWord && uNext + 1 < kLineText; ++i)
        {
            acNext[uNext++] = pc[i];
        }
        acNext[uNext] = 0;
        if (uLine && GuiWidth(kStyle, acNext, uNext) > fWidth)
        {
            memcpy(aacOut[uOut], acLine, uLine * sizeof(wchar_t));
            aacOut[uOut++][uLine] = 0;
            uLine = 0;
            for (unsigned int i = 0; i < uWord && uLine + 1 < kLineText; ++i)
            {
                acLine[uLine++] = pc[i];
            }
        }
        else
        {
            memcpy(acLine, acNext, uNext * sizeof(wchar_t));
            uLine = uNext;
        }
        pc = pcEnd;
    }
    if (uLine && uOut < uMax)
    {
        memcpy(aacOut[uOut], acLine, uLine * sizeof(wchar_t));
        aacOut[uOut++][uLine] = 0;
    }
    return uOut;
}

void AddLine(const wchar_t* pcText, const Style& kStyle, float fX, float fY, const float* afTint)
{
    if (!pcText || !pcText[0])
    {
        return;
    }
    if (suLines >= kMaxLines)
    {
        ++suLinesDropped;
        return;
    }
    Line& k = saLines[suLines++];
    wcsncpy(k.acText, pcText, kLineText - 1);
    k.acText[kLineText - 1] = 0;
    k.uLength = (unsigned int)wcslen(k.acText);
    k.kStyle = kStyle;
    k.afGui[0] = fX;
    k.afGui[1] = fY;
    memcpy(k.afInk, afTint ? afTint : kStyle.afColor, sizeof(k.afInk));
    k.fAlpha = afTint ? 1.0f : kStyle.afColor[3];
    k.bLabel = false;
}

void TextAt(const char* pcName, const wchar_t* pcText, const float* afTint)
{
    const float* const pfOrigin = OriginOf(pcName);
    if (!pfOrigin)
    {
        return;
    }
    Style kStyle;
    FocUiStyle::ReadStyle(pcName, false, &kStyle);
    AddLine(pcText, kStyle, pfOrigin[0] + kStyle.afOffset[0], pfOrigin[1] + kStyle.afOffset[1], afTint);
    FocUi::SetText(FindWidget(pcName), pcText);
}

void KeyAt(const char* pcName, const char* pcKey, const float* afTint)
{
    wchar_t ac[kLineText];
    Localized(pcKey, ac, kLineText);
    TextAt(pcName, ac, afTint);
}

bool ConstantAt(const char* pcTag, unsigned int uIndex, char* acOut, size_t uSize)
{
    acOut[0] = 0;
    const char* pc = FocDatabase::Get(FocDatabase::TheConstants(), pcTag);
    unsigned int uAt = 0;
    while (pc && (pc = FocNumbers::NextToken(pc, " ,\t\r\n", acOut, uSize)) != 0)
    {
        if (acOut[0] && uAt++ == uIndex)
        {
            return true;
        }
    }
    acOut[0] = 0;
    return false;
}

float ComponentWidth(const char* pcName, float fDefault)
{
    float afSize[2] = { 0.0f, 0.0f };
    return Floats(pcName, "Size", afSize, 2) >= 2 && afSize[1] > 0.0f ? afSize[1] : fDefault;
}

void Lines()
{
    suLines = 0;
    const float afWhite[3] = { 1.0f, 1.0f, 1.0f };
    const float afRed[3] = { 1.0f, 0.0f, 0.0f };
    KeyAt("corrupt_planet_title00", sbInfo ? "TEXT_PLANETARY_CORRUPTION_INFO" : "TEXT_CORRUPTION_TITLE", 0);
    wchar_t acText[1100];
    TypeText(GalacticSim::Planet(suPlanet).uType, acText, kLineText);
    TextAt("corrupt_planet_title01", acText, 0);
    if (sbInfo)
    {
        Style kStyle;
        FocUiStyle::ReadStyle("corrupt_planet_defiler_00", false, &kStyle);
        Localized("TEXT_CORRUPTION_REQUIRED", acText, 1100);
        wchar_t aacNeed[2][kLineText];
        const unsigned int uNeed = Wrap(kStyle, ComponentWidth("corrupt_planet_defiler_00", 252.0f), acText, aacNeed, 2);
        TextAt("corrupt_planet_defiler_00", uNeed > 0 ? aacNeed[0] : L"", afRed);
        TextAt("corrupt_planet_defiler_01", uNeed > 1 ? aacNeed[1] : L"", afRed);
    }
    for (unsigned int c = 0; c < suRows; ++c)
    {
        const Column& kColumn = saColumns[c];
        const Check& k = kColumn.kCheck;
        const int iType = sakRows[c].iType;
        char acName[32];
        char acKey[96];
        snprintf(acName, sizeof(acName), "corrupt_title_%c", kLetters[c]);
        ConstantAt("Corruption_Choice_Name", (unsigned int)iType, acKey, sizeof(acKey));
        KeyAt(acName, acKey, 0);
        snprintf(acName, sizeof(acName), "corrupt_cost_%c", kLetters[c]);
        swprintf(acText, kLineText, L"$ %.0f", JsMath::Trunc((double)sakRows[c].fPrice + 0.5));
        TextAt(acName, acText, k.bCredits ? afWhite : afRed);
        snprintf(acName, sizeof(acName), "corrupt_text00%c", kLetters[c]);
        Style kStyle;
        FocUiStyle::ReadStyle(acName, false, &kStyle);
        ConstantAt("Corruption_Choice_Benefit", (unsigned int)iType, acKey, sizeof(acKey));
        Localized(acKey, acText, 1100);
        wchar_t aacBenefit[4][kLineText];
        const unsigned int uBenefit = Wrap(kStyle, ComponentWidth(acName, 445.0f), acText, aacBenefit, 4);
        for (unsigned int l = 0; l < uBenefit; ++l)
        {
            snprintf(acName, sizeof(acName), "corrupt_text0%u%c", l, kLetters[c]);
            TextAt(acName, aacBenefit[l], 0);
        }
        snprintf(acName, sizeof(acName), "corrupt_text04%c", kLetters[c]);
        KeyAt(acName, "TEXT_CORRUPTION_REQUIREMENT", 0);
        for (unsigned int r = 0; r < kColumn.uRequire; ++r)
        {
            const Require& kRequire = kColumn.akRequire[r];
            const bool bMet = kRequire.uKind == kMission ? k.bMissions : kRequire.uKind == kUnit ? k.bUnits : k.bPlanets;
            const unsigned int uNeed =
                kRequire.uKind == kMission ? k.uNeedMissions : kRequire.uKind == kUnit ? k.uNeedUnits : 1;
            const unsigned int uHave = kRequire.uKind == kMission ? k.uHaveMissions
                                       : kRequire.uKind == kUnit  ? k.uHaveUnits
                                       : k.bPlanets               ? 1
                                                                  : 0;
            snprintf(acName, sizeof(acName), "corrupt_icon_0%u%c", kRequire.uIcon + 1, kLetters[c]);
            swprintf(acText, kLineText, L"%u/%u", uHave < uNeed ? uHave : uNeed, uNeed);
            TextAt(acName, acText, bMet ? afWhite : afRed);
        }
    }
    const float* const pfClose = OriginOf(kClose);
    if (pfClose)
    {
        Style kStyle;
        FocUiStyle::ReadStyle(kClose, false, &kStyle);
        Localized("TEXT_BUTTON_CANCEL", acText, kLineText);
        AddLine(acText, kStyle, pfClose[0] + kStyle.afOffset[0], pfClose[1] + kStyle.afOffset[1], 0);
        FocUi::SetText(siClose, acText);
    }
}

void BuildText()
{
    delete spText;
    spText = 0;
    if (!GalacticText::Begin())
    {
        return;
    }
    suLinesDropped = 0;
    Lines();
    if (suLinesDropped)
    {
        LOG(LogEaw, Warning, "focui corrupt: %u text lines past %u are not drawn", suLinesDropped, kMaxLines);
    }
    const float s = FocUi::PanelScale();
    for (unsigned int i = 0; i < suLines; ++i)
    {
        Line& k = saLines[i];
        k.bLabel = FocUiStyle::AddTextAt(k.acText, k.uLength, k.kStyle, k.afInk, s, TextHeight(), &k.kLabel);
    }
    spText = GalacticText::End();
}

void ToScreen(const float afGui[2], float afOut[2])
{
    const float s = FocUi::PanelScale();
    afOut[0] = (float)suDrawWidth * 0.5f + 0.5f * s + afGui[0] * s;
    afOut[1] = (float)suDrawHeight * 0.5f - 0.5f * s - afGui[1] * s;
}

void PlaceArt()
{
    const float fHalf = RedRenderer::pcHalfPixel();
    const float afZero[2] = { 0.0f, 0.0f };
    float afAt[2];
    ToScreen(afZero, afAt);
    const float s = FocUi::PanelScale();
    for (unsigned int a = 0; a < suArt; ++a)
    {
        const Art& k = saArt[a];
        for (unsigned int v = 0; v < k.uTriangles * 3; ++v)
        {
            k.pScreen[v] = k.pGui[v];
            k.pScreen[v].afPos[0] = afAt[0] + k.pGui[v].afPos[0] * s - fHalf;
            k.pScreen[v].afPos[1] = afAt[1] - k.pGui[v].afPos[1] * s - fHalf;
            k.pScreen[v].afPos[2] = 0.0f;
            k.pScreen[v].uColor = k.uColor;
        }
    }
}

void DrawIconAt(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afGui[2], unsigned int uColor)
{
    if (!kIcon.bLoaded)
    {
        return;
    }
    const float s = FocUi::PanelScale();
    float afAt[2];
    ToScreen(afGui, afAt);
    const float fW = kIcon.afSize[0] * s;
    const float fH = kIcon.afSize[1] * s;
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(afAt[0] - fW * 0.5f, afAt[1] - fH * 0.5f, fW, fH, kIcon.afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, skArt.pTexture, akQuad, 2);
}

void DrawLines(const GalacticMath::Matrix& kScreen)
{
    if (!spText)
    {
        return;
    }
    const float fAtlas = (float)GalacticText::kAtlasSize;
    for (unsigned int i = 0; i < suLines; ++i)
    {
        const Line& r = saLines[i];
        if (!r.bLabel)
        {
            continue;
        }
        const GalacticText::Label& k = r.kLabel;
        const float fW = (float)k.uWidth * r.kStyle.fScale;
        const float fH = (float)k.uHeight * r.kStyle.fScale;
        float afAt[2];
        ToScreen(r.afGui, afAt);
        const float fX = afAt[0] - (r.kStyle.iAlign == 1 ? 0.0f : r.kStyle.iAlign == 2 ? fW : fW * 0.5f);
        const float fY = afAt[1] - fH * 0.5f;
        const float afUv[4] = { k.uX / fAtlas, k.uY / fAtlas, (k.uX + k.uWidth) / fAtlas, (k.uY + k.uHeight) / fAtlas };
        PrimVertex akQuad[6];
        GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, afUv,
                                    GalacticMaterial::Color(1.0f, 1.0f, 1.0f, r.fAlpha), akQuad);
        GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spText, akQuad, 2);
        FocUiStyle::DrawShine(kScreen, spText, k, floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, r.fAlpha);
    }
}

bool Contains(const int* aiRect, int iX, int iY)
{
    return iX >= aiRect[0] && iY >= aiRect[1] && iX < aiRect[0] + aiRect[2] && iY < aiRect[1] + aiRect[3];
}

bool Enabled(unsigned int uColumn)
{
    return !sbInfo && uColumn < suRows && saColumns[uColumn].kCheck.bEnabled;
}

void ShowWidgets()
{
    FocUi::SetVisible(siPanel, sbOpen);
    for (unsigned int i = 0; i < suWidgets; ++i)
    {
        FocUi::SetVisible(saiWidgets[i], sbOpen);
    }
    if (!sbOpen)
    {
        return;
    }
    for (unsigned int c = 0; c < kColumns; ++c)
    {
        const bool bShown = c < suRows;
        FocUi::SetVisible(saColumns[c].iButton, bShown);
        FocUi::SetEnabled(saColumns[c].iButton, Enabled(c));
        if (bShown)
        {
            FocUi::SetRecord(saColumns[c].iButton, FocDatabase::kNone, sakRows[c].fPrice,
                             sbInfo ? "info" : saColumns[c].kCheck.bEnabled ? "" : saColumns[c].kCheck.pcReason, 0.0f, 0);
        }
        for (unsigned int u = 0; u < suWidgets; ++u)
        {
            const char* const pcName = FocUi::At((unsigned int)saiWidgets[u]).acName;
            const size_t uLength = strlen(pcName);
            const bool bColumn = uLength > 1 && tolower((unsigned char)pcName[uLength - 1]) == kLetters[c] &&
                                 (Prefixed(pcName, "corrupt_title_") || Prefixed(pcName, "corrupt_cost_") ||
                                  Prefixed(pcName, "corrupt_text0") || Prefixed(pcName, "corrupt_icon_0"));
            if (bColumn && !bShown)
            {
                FocUi::SetVisible(saiWidgets[u], false);
            }
        }
    }
    if (!sbInfo)
    {
        FocUi::SetVisible(FindWidget("corrupt_planet_defiler_00"), false);
        FocUi::SetVisible(FindWidget("corrupt_planet_defiler_01"), false);
    }
}

void LoadColumn(unsigned int c)
{
    Column& kColumn = saColumns[c];
    kColumn.uRequire = 0;
    const int iType = sakRows[c].iType;
    char acIcon[96];
    ConstantAt("Corruption_Choice_Icon_Name", (unsigned int)iType, acIcon, sizeof(acIcon));
    char acFull[100];
    snprintf(acFull, sizeof(acFull), "f_%s", acIcon);
    FocUiStyle::LoadArtIcon(skArt, sbInfo ? acFull : acIcon, &kColumn.kIcon);
    if (sbInfo && !kColumn.kIcon.bLoaded)
    {
        FocUiStyle::LoadArtIcon(skArt, acIcon, &kColumn.kIcon);
    }
    const GalacticCorruption::Slot* const pSlot = GalacticCorruption::SlotOf(suPlanet, sakRows[c].uSlot);
    const Check& k = kColumn.kCheck;
    if (k.bMissionShown && pSlot)
    {
        Require& r = kColumn.akRequire[kColumn.uRequire];
        r.uKind = kMission;
        r.uIcon = kColumn.uRequire * 4;
        r.iMission = pSlot->iMission;
        r.uType = FocDatabase::kNone;
        ConstantAt("Corruption_Mission_Requirement_Icon_Name", (unsigned int)pSlot->iMission, acIcon, sizeof(acIcon));
        FocUiStyle::LoadArtIcon(skArt, acIcon, &r.kIcon);
        ++kColumn.uRequire;
    }
    if (k.bUnitShown && k.uUnitIcon != FocDatabase::kNone)
    {
        Require& r = kColumn.akRequire[kColumn.uRequire];
        r.uKind = kUnit;
        r.uIcon = kColumn.uRequire * 4;
        r.iMission = GalacticCorruption::kNone;
        r.uType = k.uUnitIcon;
        FocNumbers::Trim(FocDatabase::Get(k.uUnitIcon, "Icon_Name"), acIcon, sizeof(acIcon));
        FocUiStyle::LoadArtIcon(skArt, acIcon, &r.kIcon);
        ++kColumn.uRequire;
    }
    if (k.bPlanetShown)
    {
        Require& r = kColumn.akRequire[kColumn.uRequire];
        r.uKind = kPlanet;
        r.uIcon = kColumn.uRequire * 4;
        r.iMission = GalacticCorruption::kNone;
        r.uType = k.uPlanetType;
        ConstantAt("Corruption_Mission_Requirement_Icon_Name", 8, acIcon, sizeof(acIcon));
        FocUiStyle::LoadArtIcon(skArt, acIcon, &r.kIcon);
        ++kColumn.uRequire;
    }
}

void Refresh()
{
    bool bChanged = false;
    for (unsigned int c = 0; c < suRows; ++c)
    {
        Check k;
        GalacticCorruption::Evaluate(siPlayer, suPlanet, sakRows[c], &k);
        if (memcmp(&k, &saColumns[c].kCheck, sizeof(k)) != 0)
        {
            saColumns[c].kCheck = k;
            bChanged = true;
        }
    }
    if (bChanged && sbOpen)
    {
        sbDirty = true;
        ShowWidgets();
    }
}

bool Stale()
{
    if (sbInfo)
    {
        return GalacticSim::Planet(suPlanet).bDestroyed;
    }
    return !GalacticAbilities::OfferLive(siPlayer, suActor, suOfferSerial) || GalacticCorruption::Corrupted(suPlanet) ||
           GalacticCorruption::Transitioning(suPlanet);
}

bool Open(int iPlayer, unsigned int uPlanet, const OfferRow* pRows, unsigned int uRows, bool bInfo)
{
    if (sbOpen || siPanel < 0 || !uRows)
    {
        LOG(LogEaw, Warning, "focui corrupt: not opened (%s, %u rows)", sbOpen ? "already open" : "no panel", uRows);
        return false;
    }
    if (FocUi::PanelBlocked())
    {
        LOG(LogEaw, Inform, "focui corrupt: not opened, another covert panel or the map is open");
        return false;
    }
    siPlayer = iPlayer;
    suPlanet = uPlanet;
    sbInfo = bInfo;
    suRows = uRows < kColumns ? uRows : kColumns;
    memcpy(sakRows, pRows, suRows * sizeof(sakRows[0]));
    for (unsigned int c = 0; c < kColumns; ++c)
    {
        memset(&saColumns[c].kCheck, 0, sizeof(saColumns[c].kCheck));
        saColumns[c].uRequire = 0;
    }
    Refresh();
    unsigned int uEnabled = 0;
    for (unsigned int c = 0; c < suRows; ++c)
    {
        LoadColumn(c);
        uEnabled += Enabled(c) ? 1 : 0;
    }
    sbOpen = true;
    sbDirty = true;
    ShowWidgets();
    LOG(LogEaw, Inform, "corrupt: panel %s rows %u enabled %u%s", GalacticSim::PlanetName(uPlanet), suRows, uEnabled,
        bInfo ? " (info)" : "");
    for (unsigned int c = 0; c < suRows; ++c)
    {
        const Check& k = saColumns[c].kCheck;
        LOG(LogEaw, Inform,
            "corrupt: row %u slot %u %s price %.0f %s missions %u/%u%s units %u/%u%s %s planets %s%s icons %u%s",
            c, sakRows[c].uSlot, GalacticCorruption::TypeName(sakRows[c].iType), sakRows[c].fPrice,
            Enabled(c) ? "enabled" : bInfo ? "info" : k.pcReason, k.uHaveMissions, k.uNeedMissions,
            k.bMissionShown ? "" : " (hidden)", k.uHaveUnits, k.uNeedUnits, k.bUnitShown ? "" : " (hidden)",
            k.uUnitIcon != FocDatabase::kNone ? FocDatabase::Name(k.uUnitIcon) : "-",
            k.uPlanetType != FocDatabase::kNone ? FocDatabase::Name(k.uPlanetType) : "-",
            k.bPlanetShown ? "" : " (hidden)", saColumns[c].uRequire, saColumns[c].kIcon.bLoaded ? "" : " (no button icon)");
    }
    return true;
}

bool PickRequire(int iX, int iY, unsigned int* puColumn, unsigned int* puRequire)
{
    const float s = FocUi::PanelScale();
    for (unsigned int c = 0; c < suRows; ++c)
    {
        for (unsigned int r = 0; r < saColumns[c].uRequire; ++r)
        {
            const Require& k = saColumns[c].akRequire[r];
            char acName[32];
            snprintf(acName, sizeof(acName), "corrupt_icon_0%u%c", k.uIcon, kLetters[c]);
            const float* const pf = OriginOf(acName);
            if (!pf || !k.kIcon.bLoaded)
            {
                continue;
            }
            float afAt[2];
            ToScreen(pf, afAt);
            if (fabsf((float)iX - afAt[0]) <= k.kIcon.afSize[0] * s * 0.5f &&
                fabsf((float)iY - afAt[1]) <= k.kIcon.afSize[1] * s * 0.5f)
            {
                *puColumn = c;
                *puRequire = r;
                return true;
            }
        }
    }
    return false;
}
}

bool FocUiCorrupt::ConstantToken(const char* pcTag, unsigned int uIndex, char* acOut, size_t uSize)
{
    return ConstantAt(pcTag, uIndex, acOut, uSize);
}

void FocUiCorrupt::Build()
{
    Release();
    char acModel[96];
    const FocDatabase::Node uComponent = GalacticMarkers::Component(kComponent);
    const FocDatabase::Node uModelNode =
        uComponent != FocDatabase::kNone ? FocDatabase::NodeChild(uComponent, "Model_Name") : FocDatabase::kNone;
    FocNumbers::Trim(uModelNode != FocDatabase::kNone ? FocDatabase::NodeText(uModelNode) : 0, acModel,
                     sizeof(acModel));
    if (!acModel[0])
    {
        strcpy(acModel, kFallback);
    }
    char acKey[192];
    FocAlo::Model kModel;
    memset(&kModel, 0, sizeof(kModel));
    if (!FocAlo::Resolve(acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &kModel))
    {
        LOG(LogEaw, Error, "focui corrupt: %s model '%s' was not loaded", kComponent, acModel);
        return;
    }
    const unsigned int uLayouts = kModel.uMeshes ? kModel.uMeshes : 1;
    FocUi::MeshLayout* const pLayout = (FocUi::MeshLayout*)EawAlloc(sizeof(FocUi::MeshLayout) * uLayouts);
    float* const pfBones = (float*)EawAlloc(sizeof(float) * 2 * (kModel.uBones ? kModel.uBones : 1));
    if (pLayout)
    {
        memset(pLayout, 0, sizeof(FocUi::MeshLayout) * uLayouts);
    }
    if (!pLayout || !pfBones || !FocUi::Layout(kModel, pLayout, pfBones))
    {
        LOG(LogEaw, Error, "focui corrupt: out of memory for the %u meshes of '%s'", kModel.uMeshes, acModel);
        for (unsigned int i = 0; pLayout && i < kModel.uMeshes; ++i)
        {
            EawFree(pLayout[i].pArt);
        }
        EawFree(pLayout);
        EawFree(pfBones);
        FocAlo::Free(&kModel);
        return;
    }
    unsigned int uBonesDropped = 0;
    for (unsigned int b = 0; b < kModel.uBones; ++b)
    {
        if (suOrigins >= kMaxBones)
        {
            ++uBonesDropped;
            continue;
        }
        Origin& k = saOrigins[suOrigins];
        FocAlo::Copy(kModel.pBones[b].kName, k.acName, sizeof(k.acName));
        if (k.acName[0] && !OriginOf(k.acName))
        {
            k.af[0] = pfBones[b * 2];
            k.af[1] = pfBones[b * 2 + 1];
            ++suOrigins;
        }
    }
    float afMin[2] = { 1e30f, 1e30f };
    float afMax[2] = { -1e30f, -1e30f };
    unsigned int uNamed = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        const float* const r = pLayout[i].afRect;
        if (pLayout[i].bArt)
        {
            afMin[0] = fminf(afMin[0], r[0]);
            afMin[1] = fminf(afMin[1], r[1]);
            afMax[0] = fmaxf(afMax[0], r[0] + r[2]);
            afMax[1] = fmaxf(afMax[1], r[1] + r[3]);
        }
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        uNamed += acName[0] ? 1 : 0;
    }
    float afBounds[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (afMin[0] <= afMax[0])
    {
        afBounds[0] = floorf(afMin[0]);
        const float fTop = ceilf(afMax[1]);
        afBounds[2] = ceilf(afMax[0]) - afBounds[0];
        afBounds[3] = fTop - floorf(afMin[1]);
        afBounds[1] = fTop - afBounds[3];
    }
    const float afCentre[2] = { afBounds[0] + afBounds[2] * 0.5f, afBounds[1] + afBounds[3] * 0.5f };
    unsigned int uTexts = 0;
    for (unsigned int o = 0; o < suOrigins; ++o)
    {
        uTexts += TextName(saOrigins[o].acName) ? 1 : 0;
    }
    FocUi::Reserve(1 + uNamed + uTexts + 1);
    siPanel = FocUi::AddWidget(kComponent, FocUi::kPanel, afBounds, afCentre, false, true);
    unsigned int uDropped = siPanel < 0 ? 1 : 0;
    unsigned int uArtDropped = 0;
    for (unsigned int c = 0; c < kColumns; ++c)
    {
        saColumns[c].iButton = -1;
        saColumns[c].bRect = false;
    }
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        if (pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture && suArt >= kMaxArt)
        {
            ++uArtDropped;
        }
        else if (pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture)
        {
            Art& a = saArt[suArt];
            a.pScreen = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * (pLayout[i].uArtTriangles * 3 + 3));
            if (a.pScreen)
            {
                const float* const t = pLayout[i].afTint;
                a.pGui = pLayout[i].pArt;
                a.uTriangles = pLayout[i].uArtTriangles;
                a.pTexture = pLayout[i].pTexture;
                a.bAdditive = pLayout[i].bAdditive;
                a.uColor = GalacticMaterial::Color(fminf(t[0], 1.0f), fminf(t[1], 1.0f), fminf(t[2], 1.0f),
                                                   fminf(t[3], 1.0f));
                pLayout[i].pArt = 0;
                ++suArt;
            }
        }
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        if (!acName[0])
        {
            continue;
        }
        if (!OriginOf(acName) && suOrigins < kMaxBones)
        {
            Origin& k = saOrigins[suOrigins++];
            strncpy(k.acName, acName, sizeof(k.acName) - 1);
            k.acName[sizeof(k.acName) - 1] = 0;
            k.af[0] = pLayout[i].afOrigin[0];
            k.af[1] = pLayout[i].afOrigin[1];
        }
        const int iColumn = ButtonColumn(acName);
        const bool bClose = _stricmp(acName, kClose) == 0;
        const unsigned int uKind = iColumn >= 0 ? FocUi::kSlot : bClose ? FocUi::kButton
                                                     : pLayout[i].bArt ? FocUi::kShell
                                                                       : FocUi::kIcon;
        const int iWidget = FocUi::AddWidget(acName, uKind, pLayout[i].afRect, pLayout[i].afOrigin, false, true);
        if (iWidget < 0 || suWidgets >= kMaxWidgets)
        {
            ++uDropped;
            continue;
        }
        saiWidgets[suWidgets++] = iWidget;
        if (iColumn >= 0)
        {
            saColumns[iColumn].iButton = iWidget;
            saColumns[iColumn].bRect = true;
            memcpy(saColumns[iColumn].afRect, pLayout[i].afRect, sizeof(saColumns[iColumn].afRect));
        }
        if (_stricmp(acName, "i_planet_image") == 0)
        {
            sbPicture = true;
            memcpy(safPicture, pLayout[i].afRect, sizeof(safPicture));
        }
        if (bClose)
        {
            siClose = iWidget;
            sbCloseMesh = true;
            memcpy(safCloseMesh, pLayout[i].afRect, sizeof(safCloseMesh));
        }
    }
    for (unsigned int o = 0; o < suOrigins; ++o)
    {
        const char* const pcName = saOrigins[o].acName;
        if (!TextName(pcName) || FindWidget(pcName) >= 0)
        {
            continue;
        }
        const float afRect[4] = { saOrigins[o].af[0], saOrigins[o].af[1], 0.0f, 0.0f };
        const int iWidget = FocUi::AddWidget(pcName, FocUi::kText, afRect, saOrigins[o].af, false, true);
        if (iWidget < 0 || suWidgets >= kMaxWidgets)
        {
            ++uDropped;
            continue;
        }
        saiWidgets[suWidgets++] = iWidget;
    }
    FocUiStyle::LoadArt(&skArt);
    char acArt[64];
    if (FocUiStyle::ValueToken(kClose, "Icon_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, &skCloseArt);
    }
    if (FocUiStyle::ValueToken(kClose, "Mouse_Over_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, &skCloseOver);
    }
    const float* const pfClose = OriginOf(kClose);
    if (siClose < 0 && pfClose && suWidgets < kMaxWidgets)
    {
        const float fW = skCloseArt.bLoaded ? skCloseArt.afSize[0] : 24.0f;
        const float fH = skCloseArt.bLoaded ? skCloseArt.afSize[1] : 24.0f;
        const float afRect[4] = { pfClose[0] - fW * 0.5f, pfClose[1] - fH * 0.5f, fW, fH };
        siClose = FocUi::AddWidget(kClose, FocUi::kButton, afRect, pfClose, false, true);
        if (siClose >= 0)
        {
            saiWidgets[suWidgets++] = siClose;
        }
    }
    if (FocUiStyle::ValueToken("corrupt_button_icon_a", "Mouse_Over_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, &skButtonOver);
    }
    unsigned int uButtons = 0;
    for (unsigned int c = 0; c < kColumns; ++c)
    {
        uButtons += saColumns[c].iButton >= 0 ? 1 : 0;
    }
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        EawFree(pLayout[i].pArt);
    }
    EawFree(pLayout);
    EawFree(pfBones);
    const unsigned int uMeshes = kModel.uMeshes;
    const unsigned int uBones = kModel.uBones;
    FocAlo::Free(&kModel);
    FocUi::Place(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    LOG(LogEaw, Inform,
        "focui corrupt: %s (%s) meshes %u art %u bones %u origins %u widgets %u buttons %u close %s (dropped %u, art "
        "%u, bones %u)",
        kComponent, acModel, uMeshes, suArt, uBones, suOrigins, suWidgets, uButtons, siClose >= 0 ? "yes" : "no",
        uDropped, uArtDropped, uBonesDropped);
}

void FocUiCorrupt::Release()
{
    for (unsigned int a = 0; a < suArt; ++a)
    {
        EawFree(saArt[a].pGui);
        EawFree(saArt[a].pScreen);
    }
    suArt = 0;
    delete spText;
    spText = 0;
    FocUiStyle::FreeArt(&skArt);
    skCloseArt.bLoaded = false;
    skCloseOver.bLoaded = false;
    skButtonOver.bLoaded = false;
    suWidgets = 0;
    suOrigins = 0;
    siPanel = -1;
    siClose = -1;
    sbCloseMesh = false;
    sbPicture = false;
    suRows = 0;
    suLines = 0;
    sbOpen = false;
    sbInfo = false;
    sbDirty = false;
    siPlayer = -1;
    suOfferSeen = 0;
    suDrawWidth = suDrawHeight = 0;
}

void FocUiCorrupt::Update()
{
    if (sbOpen && Stale())
    {
        LOG(LogEaw, Inform, "focui corrupt: closed, the offer or the planet changed");
        Close();
    }
    if (sbOpen)
    {
        Refresh();
    }
    const GalacticCorruption::Offer* const pOffer =
        GalacticSim::Running() ? GalacticCorruption::OfferOf(GalacticSim::Local()) : 0;
    if (!pOffer || pOffer->uSerial == suOfferSeen || FocUi::PanelBlocked())
    {
        return;
    }
    suOfferSeen = pOffer->uSerial;
    if (Open(GalacticSim::Local(), pOffer->uPlanet, pOffer->akRows, pOffer->uRows, false))
    {
        suActor = pOffer->uActor;
        suOfferSerial = pOffer->uSerial;
    }
}

bool FocUiCorrupt::OpenInfo(unsigned int uPlanet)
{
    if (!GalacticSim::Running() || uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    OfferRow akRows[kColumns];
    unsigned int uRows = 0;
    for (unsigned int i = 0; i < GalacticCorruption::kSlots; ++i)
    {
        const GalacticCorruption::Slot* const pSlot = GalacticCorruption::SlotOf(uPlanet, i);
        if (pSlot && pSlot->iType != GalacticCorruption::kNone)
        {
            akRows[uRows].uSlot = i;
            akRows[uRows].iType = pSlot->iType;
            akRows[uRows].fPrice = pSlot->fCost;
            ++uRows;
        }
    }
    return Open(GalacticSim::Local(), uPlanet, akRows, uRows, true);
}

void FocUiCorrupt::Close()
{
    if (!sbOpen)
    {
        return;
    }
    sbOpen = false;
    suRows = 0;
    ShowWidgets();
    LOG(LogEaw, Inform, "focui corrupt: closed");
}

bool FocUiCorrupt::IsOpen()
{
    return sbOpen;
}

void FocUiCorrupt::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbOpen)
    {
        return;
    }
    if (sbDirty || uWidth != suDrawWidth || uHeight != suDrawHeight)
    {
        suDrawWidth = uWidth;
        suDrawHeight = uHeight;
        sbDirty = false;
        PlaceArt();
        BuildText();
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    for (unsigned int a = 0; a < suArt; ++a)
    {
        const Art& k = saArt[a];
        GalacticMaterial::DrawPrims(k.bAdditive, false, GalacticMaterial::PrimLinear, kScreen, k.pTexture, k.pScreen,
                                    k.uTriangles);
    }
    RedTexture* const pPicture = sbPicture ? GalacticScene::Portrait(suPlanet, 256) : 0;
    if (pPicture)
    {
        const float afCorner[2] = { safPicture[0], safPicture[1] + safPicture[3] };
        float afAt[2];
        ToScreen(afCorner, afAt);
        const float s = FocUi::PanelScale();
        const float afUv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        PrimVertex akQuad[6];
        GalacticMarkers::ScreenQuad(afAt[0], afAt[1], safPicture[2] * s, safPicture[3] * s, afUv, 0xFFFFFFFFu, akQuad);
        GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, pPicture, akQuad, 2);
    }
    const unsigned int uDim = GalacticMaterial::Color(0.5f, 0.5f, 0.5f, 1.0f);
    for (unsigned int c = 0; c < suRows; ++c)
    {
        const Column& kColumn = saColumns[c];
        const Check& k = kColumn.kCheck;
        if (kColumn.bRect)
        {
            const float* const r = kColumn.afRect;
            const float afCentre[2] = { r[0] + r[2] * 0.5f, r[1] + r[3] * 0.5f };
            DrawIconAt(kScreen, kColumn.kIcon, afCentre, k.bEnabled ? 0xFFFFFFFFu : uDim);
            if (Enabled(c) && FocUi::Hovered() == kColumn.iButton)
            {
                DrawIconAt(kScreen, skButtonOver, afCentre, 0xFFFFFFFFu);
            }
        }
        for (unsigned int r = 0; r < kColumn.uRequire; ++r)
        {
            const Require& kRequire = kColumn.akRequire[r];
            char acName[32];
            snprintf(acName, sizeof(acName), "corrupt_icon_0%u%c", kRequire.uIcon, kLetters[c]);
            const float* const pf = OriginOf(acName);
            const bool bMet = kRequire.uKind == kMission ? k.bMissions : kRequire.uKind == kUnit ? k.bUnits : true;
            if (pf)
            {
                DrawIconAt(kScreen, kRequire.kIcon, pf, bMet ? 0xFFFFFFFFu : uDim);
            }
        }
    }
    const float* const pfClose = OriginOf(kClose);
    if (pfClose)
    {
        DrawIconAt(kScreen, skCloseArt, pfClose, 0xFFFFFFFFu);
        if (siClose >= 0 && FocUi::Hovered() == siClose)
        {
            DrawIconAt(kScreen, skCloseOver, pfClose, 0xFFFFFFFFu);
        }
    }
    DrawLines(kScreen);
}

bool FocUiCorrupt::HitTest(int iX, int iY, int iButton, int* piWidget, bool* pbHandled)
{
    *piWidget = -1;
    *pbHandled = false;
    if (!sbOpen)
    {
        return false;
    }
    if (iButton != 0)
    {
        return true;
    }
    if (siClose >= 0 && FocUi::At((unsigned int)siClose).bVisible && Contains(FocUi::At((unsigned int)siClose).aiRect, iX, iY))
    {
        LOG(LogEaw, Inform, "focui corrupt: close pressed");
        *piWidget = siClose;
        *pbHandled = true;
        Close();
        if (!sbInfo)
        {
            FocUi::AnswerOffer(GalacticSim::kCmdAbilityCancel, suActor, suOfferSerial, 0);
        }
        return true;
    }
    Refresh();
    for (unsigned int c = 0; c < suRows; ++c)
    {
        const int iWidget = saColumns[c].iButton;
        if (iWidget < 0 || !FocUi::At((unsigned int)iWidget).bVisible || !Contains(FocUi::At((unsigned int)iWidget).aiRect, iX, iY))
        {
            continue;
        }
        *piWidget = iWidget;
        *pbHandled = Enabled(c);
        if (!Enabled(c))
        {
            LOG(LogEaw, Inform, "focui corrupt: row %u %s is disabled (%s), nothing sent", c,
                GalacticCorruption::TypeName(sakRows[c].iType), sbInfo ? "info" : saColumns[c].kCheck.pcReason);
            return true;
        }
        LOG(LogEaw, Inform, "focui corrupt: chose row %u %s", c, GalacticCorruption::TypeName(sakRows[c].iType));
        Close();
        FocUi::AnswerOffer(GalacticSim::kCmdAbilityExecute, suActor, suOfferSerial, c);
        return true;
    }
    return true;
}

bool FocUiCorrupt::Hover(int iX, int iY, int* piWidget, Tip* pOut)
{
    *piWidget = -1;
    memset(pOut, 0, sizeof(*pOut));
    pOut->uType = FocDatabase::kNone;
    if (!sbOpen)
    {
        return false;
    }
    if (siClose >= 0 && FocUi::At((unsigned int)siClose).bVisible && Contains(FocUi::At((unsigned int)siClose).aiRect, iX, iY))
    {
        *piWidget = siClose;
        return false;
    }
    unsigned int uColumn = 0;
    unsigned int uRequire = 0;
    if (PickRequire(iX, iY, &uColumn, &uRequire))
    {
        const Require& k = saColumns[uColumn].akRequire[uRequire];
        pOut->uKind = k.uKind == kMission ? kTipMission : k.uKind == kUnit ? kTipUnit : kTipPlanet;
        pOut->iType = k.iMission;
        pOut->uType = k.uType;
        return true;
    }
    for (unsigned int c = 0; c < suRows; ++c)
    {
        const int iWidget = saColumns[c].iButton;
        if (iWidget >= 0 && FocUi::At((unsigned int)iWidget).bVisible && Contains(FocUi::At((unsigned int)iWidget).aiRect, iX, iY))
        {
            *piWidget = iWidget;
            pOut->uKind = kTipChoice;
            pOut->iType = (int)c;
            return true;
        }
    }
    return false;
}

bool FocUiCorrupt::Choice(unsigned int uColumn, int* piType, char* acBriefing, size_t uSize)
{
    acBriefing[0] = 0;
    if (!sbOpen || uColumn >= suRows)
    {
        return false;
    }
    *piType = sakRows[uColumn].iType;
    char acTag[48];
    snprintf(acTag, sizeof(acTag), "Corruption_%u_Mission_Briefing", sakRows[uColumn].uSlot + 1);
    FocNumbers::Trim(FocDatabase::Get(GalacticSim::Planet(suPlanet).uType, acTag), acBriefing, uSize);
    return true;
}

bool FocUiCorrupt::TipAnchor(unsigned int uWidth, unsigned int uHeight, float afOut[2])
{
    const float* const pf = sbOpen ? OriginOf("i_corrupt_encycl") : 0;
    if (!pf)
    {
        return false;
    }
    const float s = FocUi::PanelScale();
    afOut[0] = (float)uWidth * 0.5f + 0.5f * s + pf[0] * s;
    afOut[1] = (float)uHeight * 0.5f - 0.5f * s - pf[1] * s;
    return true;
}

bool FocUiCorrupt::State(unsigned int* puPlanet, bool* pbInfo, unsigned int* puRows, unsigned int* puEnabled)
{
    *puPlanet = suPlanet;
    *pbInfo = sbInfo;
    *puRows = sbOpen ? suRows : 0;
    *puEnabled = 0;
    for (unsigned int c = 0; sbOpen && c < suRows; ++c)
    {
        *puEnabled += Enabled(c) ? 1 : 0;
    }
    return sbOpen;
}
