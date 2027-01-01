#include <ctype.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "FocUi.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticText.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/FocText.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using GalacticMaterial::PrimVertex;

const char kSliceComponent[] = "target_type_back";
const char kSliceFallback[] = "i_neutralize_hero.alo";
const unsigned int kMaxSliceWidgets = 96;

int saiSlice[kMaxSliceWidgets];
unsigned int suSlice;
int siPanel = -1;
GalacticTech::SliceOption sakRows[GalacticTech::kMaxSliceRows];
unsigned int suRows;
const GalacticTech::SliceOption skNoRow = {};

bool StartsWithNoCase(const char* pcName, const char* pcPrefix)
{
    return _strnicmp(pcName, pcPrefix, strlen(pcPrefix)) == 0;
}

bool sbGrid;
const char* spcTitle = "H_TITLE";
const char* spcClose = "H_CLOSE";
const char* spcDescription = "TEXT_HERO";

unsigned int SliceKind(const char* pcName, bool bArt)
{
    if (StartsWithNoCase(pcName, "h_name_") || StartsWithNoCase(pcName, "h_price_") ||
        StartsWithNoCase(pcName, "TEXT_") || _stricmp(pcName, spcTitle) == 0)
    {
        return FocUi::kText;
    }
    if (_stricmp(pcName, spcClose) == 0)
    {
        return FocUi::kButton;
    }
    return bArt ? FocUi::kShell : FocUi::kSlot;
}

bool InSlice(const char* pcName)
{
    for (unsigned int i = 0; i < suSlice; ++i)
    {
        if (_stricmp(FocUi::At((unsigned int)saiSlice[i]).acName, pcName) == 0)
        {
            return true;
        }
    }
    return false;
}

bool TextBone(const FocAlo::Model& kModel, unsigned int uBone)
{
    char acName[48] = "";
    FocAlo::Copy(kModel.pBones[uBone].kName, acName, sizeof(acName));
    if (!acName[0] || SliceKind(acName, false) != FocUi::kText || InSlice(acName))
    {
        return false;
    }
    for (unsigned int b = 0; b < uBone; ++b)
    {
        char acEarlier[48] = "";
        FocAlo::Copy(kModel.pBones[b].kName, acEarlier, sizeof(acEarlier));
        if (_stricmp(acEarlier, acName) == 0)
        {
            return false;
        }
    }
    return true;
}

void AppendName(char* acList, size_t uSize, size_t* puUsed, const FocAlo::Text& kName)
{
    char acName[48];
    FocAlo::Copy(kName, acName, sizeof(acName));
    if (*puUsed < uSize)
    {
        const int iWritten = snprintf(acList + *puUsed, uSize - *puUsed, " %s", acName);
        *puUsed += iWritten > 0 ? (size_t)iWritten : 0;
    }
}

const unsigned int kMaxFrames = 8;
const unsigned int kMaxSlots = 32;
const unsigned int kMaxBones = 96;
const unsigned int kMaxLines = 96;
const unsigned int kLineText = 128;
const unsigned int kMaxDescription = 1024;
const float kSlotStep = 43.0f;

struct Frame
{
    int iAlt;
    int iWidget;
    PrimVertex* pGui;
    PrimVertex* pScreen;
    unsigned int uTriangles;
    RedTexture* pTexture;
    unsigned int uColor;
};

struct Slot
{
    char acName[16];
    int iWidget;
    float afRect[4];
};

struct Origin
{
    char acName[48];
    float af[2];
};

using FocUiStyle::Icon;
using FocUiStyle::Style;
using FocUiStyle::Value;
using FocUiStyle::Floats;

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

Frame saFrames[kMaxFrames];
unsigned int suFrames;
Slot saSlots[kMaxSlots];
unsigned int suSlots;
unsigned int suColumns = 1;
int siLastFrame;
Origin saOrigins[kMaxBones];
unsigned int suOrigins;
float safCloseMesh[4];
bool sbCloseMesh;
int siClose = -1;
int siHero = -1;
float safHeroRect[4];
float safHeroOrigin[2];
Line saLines[kMaxLines];
unsigned int suLines;
unsigned int suLinesDropped;
unsigned int suLinesCut;
Icon sakRowIcons[GalacticTech::kMaxSliceRows];
bool sabUsable[GalacticTech::kMaxSliceRows];
Icon skCloseArt;
Icon skCloseOver;
Icon skSlotOver;
float sfCloseScale = 1.0f;
float sfCloseArtLift;
FocUiStyle::Art skArt;
RedTexture* spText;
bool sbOpen;
bool sbDirty;
int siFrame;
float sfShift;
int siPlayer = -1;
unsigned int suHero;
unsigned int suOffer;
bool sbHero;
unsigned int suOfferSeen;
unsigned int suPlanet;
bool sbNeutralize;
unsigned int suNeutralizeSeen;
unsigned int sauKey[GalacticTech::kMaxSliceRows];
unsigned int suNeutralizeOptions;
unsigned int suNeutralizeValid;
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

int FindSlice(const char* pcName)
{
    for (unsigned int i = 0; i < suSlice; ++i)
    {
        if (_stricmp(FocUi::At((unsigned int)saiSlice[i]).acName, pcName) == 0)
        {
            return saiSlice[i];
        }
    }
    return -1;
}

void ReadStyle(const char* pcName, Style* pOut)
{
    FocUiStyle::ReadStyle(pcName, false, pOut);
}

void ReadSize(const char* pcName, float afSize[2])
{
    afSize[0] = afSize[1] = 0.0f;
    Floats(pcName, "Size", afSize, 2);
}

unsigned int LocalizedCopy(const char* pcKey, wchar_t* acOut, unsigned int uMax)
{
    unsigned int uLength = 0;
    const wchar_t* const pc = FocText::Find(pcKey, &uLength);
    uLength = pc ? (uLength < uMax - 1 ? uLength : uMax - 1) : 0;
    if (uLength)
    {
        memcpy(acOut, pc, uLength * sizeof(wchar_t));
    }
    acOut[uLength] = 0;
    return uLength;
}

unsigned int TypeName(FocDatabase::Object uType, wchar_t* acOut, unsigned int uMax)
{
    char acId[96];
    FocNumbers::Trim(FocDatabase::Get(uType, "Text_ID"), acId, sizeof(acId));
    const unsigned int uLength = acId[0] ? LocalizedCopy(acId, acOut, uMax) : 0;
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

unsigned int StylePixels(float fPoint)
{
    return GalacticText::FontPixelsAt(TextHeight(), fPoint);
}

float GuiWidth(const Style& kStyle, const wchar_t* pc, unsigned int uLength)
{
    const float s = FocUi::PanelScale();
    const unsigned int uWidth = GalacticText::Width(pc, uLength, kStyle.acFace, StylePixels(kStyle.fPoint));
    return s > 0.0f ? (float)uWidth / s * kStyle.fScale : 0.0f;
}

int LastSpace(const wchar_t* pc, int iFrom)
{
    for (int i = iFrom < 0 ? 0 : iFrom; i >= 0; --i)
    {
        if (pc[i] == L' ')
        {
            return i;
        }
    }
    return -1;
}

unsigned int ComponentLines(const Style& kStyle, const float afSize[2], const wchar_t* pcText, unsigned int uLength,
                            wchar_t aacOut[2][kLineText])
{
    aacOut[0][0] = aacOut[1][0] = 0;
    if (!(afSize[0] > 0.0f && afSize[1] > 0.0f))
    {
        const unsigned int u = uLength < kLineText - 1 ? uLength : kLineText - 1;
        memcpy(aacOut[0], pcText, u * sizeof(wchar_t));
        aacOut[0][u] = 0;
        return 1;
    }
    if (uLength >= 8192)
    {
        return 0;
    }
    const float fWidth = afSize[0] * afSize[1];
    wchar_t acAll[kLineText * 2];
    unsigned int uAll = 0;
    for (unsigned int i = 0; i < uLength && uAll + 1 < sizeof(acAll) / sizeof(acAll[0]); ++i)
    {
        if (pcText[i] == L'\\' && i + 1 < uLength && pcText[i + 1] == L'n')
        {
            acAll[uAll++] = L'\n';
            ++i;
        }
        else
        {
            acAll[uAll++] = pcText[i];
        }
    }
    acAll[uAll] = 0;
    unsigned int uOut = 0;
    wchar_t* pcLine = acAll;
    while (uOut < 2 && pcLine)
    {
        wchar_t* const pcBreak = wcschr(pcLine, L'\n');
        if (pcBreak)
        {
            *pcBreak = 0;
        }
        wchar_t* pc = pcLine;
        int iLen = (int)wcslen(pc);
        while (iLen > 0 && uOut < 2)
        {
            if (GuiWidth(kStyle, pc, (unsigned int)iLen) <= fWidth)
            {
                wcsncpy(aacOut[uOut], pc, kLineText - 1);
                aacOut[uOut++][kLineText - 1] = 0;
                break;
            }
            int iEnd = LastSpace(pc, iLen - 1);
            bool bSpaced = true;
            while (iEnd >= 0 && GuiWidth(kStyle, pc, (unsigned int)iEnd) > fWidth)
            {
                iEnd = LastSpace(pc, iEnd - 1);
            }
            if (iEnd < 0)
            {
                bSpaced = false;
                iEnd = iLen - 1;
                while (iEnd > 1 && GuiWidth(kStyle, pc, (unsigned int)iEnd) > fWidth)
                {
                    --iEnd;
                }
                iEnd = iEnd > 1 ? iEnd : 1;
            }
            const int iCopy = iEnd < (int)kLineText - 1 ? iEnd : (int)kLineText - 1;
            memcpy(aacOut[uOut], pc, (size_t)iCopy * sizeof(wchar_t));
            aacOut[uOut++][iCopy] = 0;
            pc += iEnd + (bSpaced ? 1 : 0);
            iLen = (int)wcslen(pc);
        }
        pcLine = pcBreak ? pcBreak + 1 : 0;
    }
    return uOut;
}

void AddLine(const wchar_t* pcText, const Style& kStyle, float fX, float fY, const float* afTint)
{
    if (!pcText)
    {
        return;
    }
    if (suLines >= kMaxLines)
    {
        ++suLinesDropped;
        return;
    }
    Line& k = saLines[suLines++];
    suLinesCut += wcslen(pcText) >= kLineText ? 1 : 0;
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
    ReadStyle(pcName, &kStyle);
    AddLine(pcText, kStyle, pfOrigin[0] + kStyle.afOffset[0], pfOrigin[1] + kStyle.afOffset[1], afTint);
}

void Lines()
{
    suLines = 0;
    wchar_t acText[kLineText];
    LocalizedCopy(sbNeutralize ? "TEXT_NEUTRALIZE_HERO_DIALOG_TITLE" : "TEXT_SLICE_DIALOG_TITLE", acText, kLineText);
    TextAt(spcTitle, acText, 0);
    FocUi::SetText(FindSlice(spcTitle), acText);
    const float afWhite[3] = { 1.0f, 1.0f, 1.0f };
    const float afGrey[3] = { 128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f };
    for (unsigned int i = 0; i < suRows && !sbGrid; ++i)
    {
        char acName[16];
        char acPrice[16];
        snprintf(acName, sizeof(acName), "h_name_%02u", i);
        snprintf(acPrice, sizeof(acPrice), "h_price_%02u", i);
        const float* const afTint = sabUsable[i] ? afWhite : afGrey;
        const float* const pfName = OriginOf(acName);
        if (pfName)
        {
            Style kStyle;
            ReadStyle(acName, &kStyle);
            float afSize[2];
            ReadSize(acName, afSize);
            float afOffset2[2] = { 0.0f, 0.0f };
            Floats(acName, "Text_Offset2", afOffset2, 2);
            for (int c = 0; c < 2; ++c)
            {
                afOffset2[c] = _finite(afOffset2[c]) ? afOffset2[c] : 0.0f;
            }
            const unsigned int uLength = TypeName(sakRows[i].uType, acText, kLineText);
            wchar_t aacLines[2][kLineText];
            ComponentLines(kStyle, afSize, acText, uLength, aacLines);
            AddLine(aacLines[0], kStyle, pfName[0] + kStyle.afOffset[0], pfName[1] + kStyle.afOffset[1], afTint);
            FocUi::SetText(FindSlice(acName), aacLines[0]);
            AddLine(aacLines[1], kStyle, pfName[0] + afOffset2[0], pfName[1] + afOffset2[1], afTint);
        }
        swprintf(acText, kLineText, L"$ %.0f", JsMath::Trunc((double)sakRows[i].fCost + 0.5));
        TextAt(acPrice, acText, afTint);
        FocUi::SetText(FindSlice(acPrice), acText);
    }
    const float* const pfHero = OriginOf(spcDescription);
    if (pfHero)
    {
        Style kStyle;
        ReadStyle(spcDescription, &kStyle);
        float afSize[2] = { 57.0f, 10.0f };
        Floats(spcDescription, "Size", afSize, 2);
        const double dCount = JsMath::Trunc(afSize[0]);
        const float fStep = _finite(afSize[1]) ? (float)JsMath::Trunc(afSize[1]) : 0.0f;
        wchar_t acDescription[kMaxDescription + 2];
        const unsigned int uLength =
            LocalizedCopy(sbNeutralize ? "TEXT_NEUTRALIZE_HERO_DIALOG_DESCRIPTION" : "TEXT_SLICE_DIALOG_DESCRIPTION",
                          acDescription, sizeof(acDescription) / sizeof(wchar_t));
        FocUi::SetText(siHero, acDescription);
        if (uLength <= kMaxDescription)
        {
            const int iLimit = dCount == dCount ? JsMath::ClampedInt(dCount - 1.0 > 1.0 ? dCount - 1.0 : 1.0) : INT_MAX;
            const wchar_t* pc = acDescription;
            int iLeft = (int)uLength;
            unsigned int uIndex = 0;
            wchar_t acLine[kLineText];
            while (iLeft > iLimit)
            {
                int iEnd = LastSpace(pc, iLimit - 1);
                iEnd = iEnd <= 0 ? iLimit : iEnd;
                const int iCopy = iEnd < (int)kLineText - 1 ? iEnd : (int)kLineText - 1;
                memcpy(acLine, pc, (size_t)iCopy * sizeof(wchar_t));
                acLine[iCopy] = 0;
                AddLine(acLine, kStyle, pfHero[0] + kStyle.afOffset[0], pfHero[1] + sfShift - (float)uIndex * fStep, 0);
                ++uIndex;
                const int iSkip = iEnd + (pc[iEnd] == L' ' ? 1 : 0);
                pc += iSkip;
                iLeft -= iSkip;
            }
            if (iLeft > 0)
            {
                AddLine(pc, kStyle, pfHero[0] + kStyle.afOffset[0], pfHero[1] + sfShift - (float)uIndex * fStep, 0);
            }
        }
    }
    const float* const pfClose = OriginOf(spcClose);
    if (pfClose)
    {
        Style kStyle;
        ReadStyle(spcClose, &kStyle);
        LocalizedCopy("TEXT_BUTTON_CANCEL", acText, kLineText);
        AddLine(acText, kStyle, pfClose[0] + kStyle.afOffset[0], pfClose[1] + kStyle.afOffset[1] + sfShift, 0);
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
    suLinesCut = 0;
    Lines();
    if (suLinesDropped || suLinesCut)
    {
        LOG(LogEaw, Warning, "focui slice: %u text lines past %u are not drawn and %u are cut at %u characters",
            suLinesDropped, kMaxLines, suLinesCut, kLineText - 1);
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

void PlaceFrames()
{
    const float fHalf = RedRenderer::pcHalfPixel();
    const float afZero[2] = { 0.0f, 0.0f };
    float afAt[2];
    ToScreen(afZero, afAt);
    const float s = FocUi::PanelScale();
    for (unsigned int f = 0; f < suFrames; ++f)
    {
        const Frame& k = saFrames[f];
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

void DrawIconAt(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afGui[2], float fScale,
                unsigned int uColor)
{
    if (!kIcon.bLoaded)
    {
        return;
    }
    const float s = FocUi::PanelScale();
    float afAt[2];
    ToScreen(afGui, afAt);
    const float fW = kIcon.afSize[0] * fScale * s;
    const float fH = kIcon.afSize[1] * fScale * s;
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

bool Resolve(const char* pcType, const char* pcPlanet, int* piPlayer, FocDatabase::Object* puType,
             unsigned int* puPlanet)
{
    *puType = FocDatabase::Find(FocDatabase::GameObjects, pcType);
    *piPlayer = -1;
    for (unsigned int p = 0; p < GalacticSim::Players() && *piPlayer < 0; ++p)
    {
        if (*puType != FocDatabase::kNone && GalacticProduction::IsAffiliated(*puType, (int)p))
        {
            *piPlayer = (int)p;
        }
    }
    *puPlanet = GalacticSim::Planets();
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const char* const pc = FocDatabase::Name(GalacticSim::Planet(p).uType);
        if (pc && _stricmp(pc, pcPlanet) == 0)
        {
            *puPlanet = p;
        }
    }
    if (*piPlayer < 0 || *puPlanet >= GalacticSim::Planets())
    {
        LOG(LogEaw, Error, "focui slice: %s needs an affiliated player (%d) and planet %s (%u)", pcType, *piPlayer,
            pcPlanet, *puPlanet);
        return false;
    }
    return true;
}

void LogStyle(const char* pcName)
{
    Style k;
    ReadStyle(pcName, &k);
    float afSize[2];
    ReadSize(pcName, afSize);
    const float* const pf = OriginOf(pcName);
    LOG(LogEaw, Inform,
        "focui slice: style %s face %s%s point %g color %g %g %g %g align %d outline %d offset %g %g "
        "max %g scale %g size %g %g origin %s %g %g",
        pcName, k.acFace, k.bOwnFace ? "" : " (default)", k.fPoint, k.afColor[0] * 255.0f, k.afColor[1] * 255.0f,
        k.afColor[2] * 255.0f, k.afColor[3] * 255.0f, k.iAlign, k.bOutline ? 1 : 0, k.afOffset[0], k.afOffset[1],
        k.fMaxWidth, k.fScale, afSize[0], afSize[1], pf ? "bone" : "none", pf ? pf[0] : 0.0f, pf ? pf[1] : 0.0f);
}

bool IsSlotName(const char* pcName)
{
    if (toupper((unsigned char)pcName[0]) != (sbGrid ? 'S' : 'H') || pcName[1] != '_' || strlen(pcName) != 6)
    {
        return false;
    }
    for (int i = 2; i < 6; ++i)
    {
        if (!isdigit((unsigned char)pcName[i]))
        {
            return false;
        }
    }
    return true;
}

int FrameNumber(const char* pcName)
{
    if (_strnicmp(pcName, "FRAME_ALT", 9) != 0 || !pcName[9])
    {
        return -1;
    }
    for (const char* pc = pcName + 9; *pc; ++pc)
    {
        if (!isdigit((unsigned char)*pc))
        {
            return -1;
        }
    }
    return atoi(pcName + 9);
}

void SortSlots()
{
    for (unsigned int i = 1; i < suSlots; ++i)
    {
        const Slot k = saSlots[i];
        unsigned int j = i;
        while (j > 0 && _stricmp(saSlots[j - 1].acName, k.acName) > 0)
        {
            saSlots[j] = saSlots[j - 1];
            --j;
        }
        saSlots[j] = k;
    }
}

bool Contains(const int* aiRect, int iX, int iY)
{
    return iX >= aiRect[0] && iY >= aiRect[1] && iX < aiRect[0] + aiRect[2] && iY < aiRect[1] + aiRect[3];
}

void ShowWidgets()
{
    FocUi::SetVisible(siPanel, sbOpen);
    for (unsigned int i = 0; i < suSlice; ++i)
    {
        FocUi::SetVisible(saiSlice[i], false);
    }
    if (!sbOpen)
    {
        return;
    }
    for (unsigned int f = 0; f < suFrames; ++f)
    {
        FocUi::SetVisible(saFrames[f].iWidget, saFrames[f].iAlt == siFrame);
    }
    for (unsigned int i = 0; i < suSlots && i < suRows; ++i)
    {
        FocUi::SetVisible(saSlots[i].iWidget, true);
        FocUi::SetEnabled(saSlots[i].iWidget, sabUsable[i]);
        char acName[16];
        snprintf(acName, sizeof(acName), "h_name_%02u", i);
        FocUi::SetVisible(FindSlice(acName), true);
        snprintf(acName, sizeof(acName), "h_price_%02u", i);
        FocUi::SetVisible(FindSlice(acName), true);
    }
    FocUi::SetVisible(FindSlice(spcTitle), true);
    FocUi::SetVisible(siClose, OriginOf(spcClose) != 0);
    FocUi::SetVisible(siHero, OriginOf(spcDescription) != 0);
}

void PlaceShifted()
{
    if (siClose >= 0)
    {
        const float* const pfOrigin = OriginOf(spcClose);
        const float afOrigin[2] = { pfOrigin ? pfOrigin[0] : 0.0f, pfOrigin ? pfOrigin[1] + sfShift : 0.0f };
        const float fArtW = skCloseArt.bLoaded ? skCloseArt.afSize[0] : 24.0f;
        const float fArtH = skCloseArt.bLoaded ? skCloseArt.afSize[1] : 24.0f;
        float afBase[4] = { afOrigin[0] - fArtW * 0.5f, afOrigin[1] - sfShift - fArtH * 0.5f, fArtW, fArtH };
        if (sbCloseMesh)
        {
            memcpy(afBase, safCloseMesh, sizeof(afBase));
        }
        const float k = sfCloseScale;
        float afHit[4] = { afBase[0] + afBase[2] * (1.0f - k) * 0.5f, afBase[1] + afBase[3] * (1.0f - k) * 0.5f,
                           afBase[2] * k, afBase[3] * k };
        sfCloseArtLift = 0.0f;
        if (sbCloseMesh)
        {
            const float fTop = afBase[1] + afBase[3] + sfShift;
            sfCloseArtLift = fTop - (afHit[1] + afHit[3]);
            afHit[1] = fTop - afHit[3];
        }
        FocUi::SetGuiRect(siClose, afHit, afOrigin);
    }
    if (siHero >= 0)
    {
        const float afRect[4] = { safHeroRect[0], safHeroRect[1] + sfShift, safHeroRect[2], safHeroRect[3] };
        const float afOrigin[2] = { safHeroOrigin[0], safHeroOrigin[1] + sfShift };
        FocUi::SetGuiRect(siHero, afRect, afOrigin);
    }
    FocUi::Place(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
}

bool RowUsable(unsigned int i, int iPlayer)
{
    if (!sbNeutralize)
    {
        return GalacticTech::SliceUsable(sakRows[i], iPlayer);
    }
    const double dCredits = iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players()
                                ? (double)GalacticSim::Player((unsigned int)iPlayer).fCredits
                                : 0.0;
    return GalacticCovert::RowLive(iPlayer, GalacticAbilities::kNeutralize, sauKey[i]) &&
           JsMath::Trunc(dCredits + 0.5) >= JsMath::Trunc((double)sakRows[i].fCost + 0.5);
}

void RefreshUsable()
{
    for (unsigned int i = 0; i < suRows; ++i)
    {
        const bool bUsable = RowUsable(i, siPlayer);
        if (bUsable != sabUsable[i])
        {
            sabUsable[i] = bUsable;
            sbDirty = true;
            LOG(LogEaw, Inform, "focui slice: row %u %s is %s", i, FocDatabase::Name(sakRows[i].uType),
                bUsable ? "usable" : "dim");
        }
        if (i < suSlots)
        {
            FocUi::SetEnabled(saSlots[i].iWidget, bUsable);
        }
    }
}

bool Open(int iPlayer, const GalacticTech::SliceOption* pRows, unsigned int uRows)
{
    if (sbOpen || siPanel < 0 || !suSlots || !uRows)
    {
        LOG(LogEaw, Warning, "focui slice: not opened (%s, %u slots, %u rows)", sbOpen ? "already open" : "closed",
            suSlots, uRows);
        return false;
    }
    if (FocUi::PanelBlocked())
    {
        LOG(LogEaw, Inform, "focui slice: not opened, another covert panel or the map is open");
        return false;
    }
    suRows = uRows < suSlots ? uRows : suSlots;
    memcpy(sakRows, pRows, suRows * sizeof(sakRows[0]));
    siPlayer = iPlayer;
    siFrame = (int)((suRows - 1) / suColumns);
    sfShift = (float)(siLastFrame - siFrame) * kSlotStep;
    char acRows[1024];
    size_t uUsed = 0;
    acRows[0] = 0;
    for (unsigned int i = 0; i < suRows; ++i)
    {
        sabUsable[i] = RowUsable(i, iPlayer);
        char acIcon[96];
        FocNumbers::Trim(FocDatabase::Get(sakRows[i].uType, "Icon_Name"), acIcon, sizeof(acIcon));
        FocUiStyle::LoadArtIcon(skArt, acIcon[0] ? acIcon : "i_button_temporary.tga", &sakRowIcons[i]);
        if (uUsed < sizeof(acRows))
        {
            const int iWritten =
                snprintf(acRows + uUsed, sizeof(acRows) - uUsed, " [%s %s %.0f %s icon %s%s]", saSlots[i].acName,
                         FocDatabase::Name(sakRows[i].uType), JsMath::Trunc((double)sakRows[i].fCost + 0.5),
                         sabUsable[i] ? "usable" : "dim", acIcon[0] ? acIcon : "i_button_temporary.tga",
                         sakRowIcons[i].bLoaded ? "" : " (not in atlas)");
            uUsed += iWritten > 0 ? (size_t)iWritten : 0;
        }
    }
    sbOpen = true;
    sbDirty = true;
    PlaceShifted();
    ShowWidgets();
    LOG(LogEaw, Inform, "focui slice: open %s for player %d, %u rows, frame_ALT%d of %d, shift %g, columns %u:%s",
        sbNeutralize ? "neutralize" : "slice", iPlayer, suRows, siFrame, siLastFrame, sfShift, suColumns, acRows);
    return true;
}

void OpenNeutralize(const GalacticCovert::NeutralizeOffer& kOffer)
{
    GalacticTech::SliceOption akRows[GalacticCovert::kMaxNeutralizeRows];
    unsigned int uShown = 0;
    for (unsigned int r = 0; r < kOffer.uRows; ++r)
    {
        const GalacticCovert::NeutralizeRow& k = kOffer.akRows[r];
        LOG(LogEaw, Inform, "neutralize: option %u %s price %.9g absences %.9g %.9g %s%s", r, FocDatabase::Name(k.uType),
            k.fPrice, k.fActorAbsence, k.fTargetAbsence, k.bValid ? "valid" : "invalid: ",
            k.bValid ? "" : (k.pcWhy ? k.pcWhy : ""));
        if (k.bValid && uShown < suSlots)
        {
            akRows[uShown].uType = k.uType;
            akRows[uShown].fCost = k.fPrice;
            akRows[uShown].fChance = 1.0f;
            sauKey[uShown++] = r;
        }
    }
    LOG(LogEaw, Inform, "neutralize: panel %s options %u valid %u", GalacticSim::PlanetName(kOffer.uPlanet),
        kOffer.uRows, uShown);
    if (!uShown)
    {
        LOG(LogEaw, Inform, "neutralize: offer %u has no valid option, no panel", kOffer.uSerial);
        return;
    }
    sbNeutralize = true;
    if (!Open(GalacticSim::Local(), akRows, uShown))
    {
        sbNeutralize = false;
        LOG(LogEaw, Warning, "neutralize: offer %u could not be shown, it stays open with no panel", kOffer.uSerial);
        return;
    }
    sbHero = true;
    suHero = kOffer.uActor;
    suOffer = kOffer.uSerial;
    suPlanet = kOffer.uPlanet;
    suNeutralizeOptions = kOffer.uRows;
    suNeutralizeValid = uShown;
}
}

void FocUiSlice::Build()
{
    Release();
    char acModel[96];
    const FocDatabase::Node uComponent = GalacticMarkers::Component(kSliceComponent);
    const FocDatabase::Node uModelNode =
        uComponent != FocDatabase::kNone ? FocDatabase::NodeChild(uComponent, "Model_Name") : FocDatabase::kNone;
    FocNumbers::Trim(uModelNode != FocDatabase::kNone ? FocDatabase::NodeText(uModelNode) : 0, acModel,
                     sizeof(acModel));
    if (!acModel[0])
    {
        strcpy(acModel, kSliceFallback);
    }
    char acKey[192];
    FocAlo::Model kModel;
    memset(&kModel, 0, sizeof(kModel));
    if (!FocAlo::Resolve(acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &kModel))
    {
        LOG(LogEaw, Error, "focui slice: %s model '%s' was not loaded", kSliceComponent, acModel);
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
        LOG(LogEaw, Error, "focui slice: out of memory for the %u meshes of '%s'", kModel.uMeshes, acModel);
        for (unsigned int i = 0; pLayout && i < kModel.uMeshes; ++i)
        {
            EawFree(pLayout[i].pArt);
        }
        EawFree(pLayout);
        EawFree(pfBones);
        FocAlo::Free(&kModel);
        return;
    }
    char acMeshes[2048];
    size_t uMeshesUsed = 0;
    acMeshes[0] = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        AppendName(acMeshes, sizeof(acMeshes), &uMeshesUsed, kModel.pMeshes[i].kName);
    }
    char acBones[2048];
    size_t uBonesUsed = 0;
    acBones[0] = 0;
    for (unsigned int i = 0; i < kModel.uBones; ++i)
    {
        AppendName(acBones, sizeof(acBones), &uBonesUsed, kModel.pBones[i].kName);
    }
    LOG(LogEaw, Inform, "focui slice: %s (%s) meshes %u:%s", kSliceComponent, acModel, kModel.uMeshes, acMeshes);
    LOG(LogEaw, Inform, "focui slice: %s bones %u:%s", acModel, kModel.uBones, acBones);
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
    sbGrid = false;
    for (unsigned int i = 0; i < kModel.uMeshes && !sbGrid; ++i)
    {
        char acName[48];
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        sbGrid = _stricmp(acName, "S_0000") == 0;
    }
    spcTitle = sbGrid ? "S_TITLE" : "H_TITLE";
    spcClose = sbGrid ? "S_CLOSE" : "H_CLOSE";
    spcDescription = sbGrid ? "TEXT_STEAL" : "TEXT_HERO";
    unsigned int uNamed = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        uNamed += acName[0] ? 1 : 0;
    }
    FocUi::Reserve(1 + uNamed);
    siPanel = FocUi::AddWidget(kSliceComponent, FocUi::kPanel, afBounds, afCentre, false, true);
    unsigned int uDropped = siPanel < 0 ? 1 : 0;
    unsigned int uFramesDropped = 0;
    unsigned int uSlotsDropped = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        if (!acName[0])
        {
            continue;
        }
        const int iWidget = FocUi::AddWidget(acName, SliceKind(acName, pLayout[i].bArt), pLayout[i].afRect,
                                             pLayout[i].afOrigin, false, true);
        if (iWidget < 0 || suSlice >= kMaxSliceWidgets)
        {
            ++uDropped;
            continue;
        }
        saiSlice[suSlice++] = iWidget;
        const int iAlt = FrameNumber(acName);
        if (iAlt >= 0 && pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture && suFrames >= kMaxFrames)
        {
            ++uFramesDropped;
        }
        else if (iAlt >= 0 && pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture)
        {
            Frame& f = saFrames[suFrames];
            f.pScreen = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * (pLayout[i].uArtTriangles * 3 + 3));
            if (f.pScreen)
            {
                const float* const t = pLayout[i].afTint;
                f.iAlt = iAlt;
                f.iWidget = iWidget;
                f.pGui = pLayout[i].pArt;
                f.uTriangles = pLayout[i].uArtTriangles;
                f.pTexture = pLayout[i].pTexture;
                f.uColor = GalacticMaterial::Color(fminf(t[0], 1.0f), fminf(t[1], 1.0f), fminf(t[2], 1.0f),
                                                   fminf(t[3], 1.0f));
                pLayout[i].pArt = 0;
                ++suFrames;
            }
        }
        if (IsSlotName(acName) && suSlots >= kMaxSlots)
        {
            ++uSlotsDropped;
        }
        else if (IsSlotName(acName))
        {
            Slot& s = saSlots[suSlots++];
            strncpy(s.acName, acName, sizeof(s.acName) - 1);
            s.acName[sizeof(s.acName) - 1] = 0;
            s.iWidget = iWidget;
            memcpy(s.afRect, pLayout[i].afRect, sizeof(s.afRect));
        }
        if (_stricmp(acName, spcClose) == 0)
        {
            siClose = iWidget;
            sbCloseMesh = true;
            memcpy(safCloseMesh, pLayout[i].afRect, sizeof(safCloseMesh));
        }
        if (_stricmp(acName, spcDescription) == 0)
        {
            siHero = iWidget;
            memcpy(safHeroRect, pLayout[i].afRect, sizeof(safHeroRect));
            memcpy(safHeroOrigin, pLayout[i].afOrigin, sizeof(safHeroOrigin));
        }
    }
    const float* const pfClose = OriginOf(spcClose);
    unsigned int uTexts = siClose < 0 && pfClose ? 1 : 0;
    for (unsigned int b = 0; b < kModel.uBones; ++b)
    {
        uTexts += TextBone(kModel, b) ? 1 : 0;
    }
    FocUi::Reserve(uTexts);
    for (unsigned int b = 0; b < kModel.uBones; ++b)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pBones[b].kName, acName, sizeof(acName));
        if (!acName[0] || SliceKind(acName, false) != FocUi::kText || InSlice(acName))
        {
            continue;
        }
        const float afRect[4] = { pfBones[b * 2], pfBones[b * 2 + 1], 0.0f, 0.0f };
        const int iWidget = FocUi::AddWidget(acName, FocUi::kText, afRect, pfBones + b * 2, false, true);
        if (iWidget < 0 || suSlice >= kMaxSliceWidgets)
        {
            ++uDropped;
            continue;
        }
        saiSlice[suSlice++] = iWidget;
    }
    if (siClose < 0 && pfClose)
    {
        const float afRect[4] = { pfClose[0], pfClose[1], 0.0f, 0.0f };
        const int iWidget = FocUi::AddWidget(spcClose, FocUi::kButton, afRect, pfClose, false, true);
        if (iWidget < 0 || suSlice >= kMaxSliceWidgets)
        {
            ++uDropped;
        }
        else
        {
            siClose = iWidget;
            saiSlice[suSlice++] = iWidget;
        }
    }
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        EawFree(pLayout[i].pArt);
    }
    EawFree(pLayout);
    EawFree(pfBones);
    FocAlo::Free(&kModel);
    SortSlots();
    unsigned int uColumns = 0;
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        uColumns += saSlots[i].acName[2] == '0' && saSlots[i].acName[3] == '0' ? 1 : 0;
    }
    suColumns = uColumns ? uColumns : 1;
    siLastFrame = suSlots ? (int)((suSlots + suColumns - 1) / suColumns) - 1 : -1;
    FocUiStyle::LoadArt(&skArt);
    char acArt[64];
    if (!FocUiStyle::ValueToken(spcClose, "Icon_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::ValueToken(spcClose, "Blank_Texture_Name", 0, acArt, sizeof(acArt));
    }
    FocUiStyle::LoadArtIcon(skArt, acArt, &skCloseArt);
    skCloseOver.bLoaded = false;
    if (FocUiStyle::ValueToken(spcClose, "Mouse_Over_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, &skCloseOver);
    }
    skSlotOver.bLoaded = false;
    if (suSlots && FocUiStyle::ValueToken(saSlots[0].acName, "Mouse_Over_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, &skSlotOver);
    }
    float fScale = 1.0f;
    sfCloseScale = Floats(spcClose, "Scale", &fScale, 1) && fScale > 0.0f ? fScale : 1.0f;
    FocUi::Place(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    const FocUi::Widget& kPanel = FocUi::At(siPanel < 0 ? 0u : (unsigned int)siPanel);
    LOG(LogEaw, Inform,
        "focui slice: bounds %.0f %.0f %.0f %.0f, panel rect %d %d %d %d at scale %.4f, widgets %u hidden "
        "(dropped %u)",
        afBounds[0], afBounds[1], afBounds[2], afBounds[3], kPanel.aiRect[0], kPanel.aiRect[1], kPanel.aiRect[2],
        kPanel.aiRect[3], FocUi::PanelScale(), suSlice + (siPanel >= 0 ? 1 : 0), uDropped);
    if (uBonesDropped || uFramesDropped || uSlotsDropped)
    {
        LOG(LogEaw, Warning, "focui slice: %s has more than %u bones (%u dropped), %u frames (%u dropped) or %u slots "
            "(%u dropped)", acModel, kMaxBones, uBonesDropped, kMaxFrames, uFramesDropped, kMaxSlots, uSlotsDropped);
    }
    if (uDropped)
    {
        LOG(LogEaw, Error, "focui slice: %u widgets of %s did not fit the widget table and are not shown", uDropped,
            acModel);
    }
    if (siClose < 0)
    {
        LOG(LogEaw, Warning, "focui slice: %s has no %s, the panel closes only through a usable row", acModel,
            spcClose);
    }
    char acFrames[256];
    size_t uFramesUsed = 0;
    acFrames[0] = 0;
    for (unsigned int f = 0; f < suFrames && uFramesUsed < sizeof(acFrames); ++f)
    {
        const int iWritten = snprintf(acFrames + uFramesUsed, sizeof(acFrames) - uFramesUsed, " ALT%d:%u:%08x",
                                      saFrames[f].iAlt, saFrames[f].uTriangles, saFrames[f].uColor);
        uFramesUsed += iWritten > 0 ? (size_t)iWritten : 0;
    }
    LOG(LogEaw, Inform, "focui slice: frames %u%s, %s slots %u in %u columns (last frame %d), close art %s scale %g",
        suFrames, acFrames, sbGrid ? "grid" : "list", suSlots, suColumns, siLastFrame,
        skCloseArt.bLoaded ? acArt : "-", sfCloseScale);
    LogStyle(spcTitle);
    LogStyle("h_name_00");
    LogStyle("h_price_00");
    LogStyle(spcDescription);
    LogStyle(spcClose);
}

void FocUiSlice::Release()
{
    for (unsigned int f = 0; f < suFrames; ++f)
    {
        EawFree(saFrames[f].pGui);
        EawFree(saFrames[f].pScreen);
    }
    suFrames = 0;
    delete spText;
    spText = 0;
    FocUiStyle::FreeArt(&skArt);
    suSlice = 0;
    suSlots = 0;
    suColumns = 1;
    siLastFrame = -1;
    suOrigins = 0;
    sbCloseMesh = false;
    siClose = -1;
    siHero = -1;
    siPanel = -1;
    suRows = 0;
    suLines = 0;
    sbOpen = false;
    sbDirty = false;
    sbHero = false;
    suOfferSeen = 0;
    sbNeutralize = false;
    suNeutralizeSeen = 0;
    suNeutralizeOptions = suNeutralizeValid = 0;
    siPlayer = -1;
    suDrawWidth = suDrawHeight = 0;
}

void FocUiSlice::Update()
{
    if (sbOpen && (sbHero ? !GalacticAbilities::OfferLive(siPlayer, suHero, suOffer)
                          : GalacticSim::Planet(suPlanet).bDestroyed))
    {
        LOG(LogEaw, Inform, "focui slice: closed, offer %u is stale", sbHero ? suOffer : 0);
        Close();
    }
    if (sbOpen)
    {
        RefreshUsable();
    }
    const GalacticCovert::NeutralizeOffer* const pNeutralize =
        GalacticSim::Running() ? GalacticCovert::NeutralizeOfferOf(GalacticSim::Local()) : 0;
    if (pNeutralize && pNeutralize->uSerial != suNeutralizeSeen && !FocUi::PanelBlocked())
    {
        suNeutralizeSeen = pNeutralize->uSerial;
        OpenNeutralize(*pNeutralize);
    }
    const GalacticTech::SliceOffer* const pOffer = GalacticSim::Running() ? GalacticTech::OfferOf(GalacticSim::Local()) : 0;
    if (!pOffer || pOffer->uSerial == suOfferSeen || FocUi::PanelBlocked())
    {
        return;
    }
    suOfferSeen = pOffer->uSerial;
    LOG(LogEaw, Inform, "focui slice: offer %u opens for hero %u at %s", pOffer->uSerial, pOffer->uActor,
        GalacticSim::PlanetName(pOffer->uPlanet));
    if (!Open(GalacticSim::Local(), pOffer->akRows, pOffer->uRows))
    {
        LOG(LogEaw, Warning, "focui slice: offer %u could not be shown, it stays open with no panel", pOffer->uSerial);
        return;
    }
    sbHero = true;
    suHero = pOffer->uActor;
    suOffer = pOffer->uSerial;
    suPlanet = pOffer->uPlanet;
}

bool FocUiSlice::OpenSlice(int iPlayer, FocDatabase::Object uType, unsigned int uPlanet)
{
    GalacticTech::SliceOption akRows[GalacticTech::kMaxSliceRows];
    const unsigned int uRows = GalacticTech::TypeOptions(iPlayer, uType, uPlanet, akRows, GalacticTech::kMaxSliceRows);
    if (!Open(iPlayer, akRows, uRows))
    {
        return false;
    }
    sbHero = false;
    suPlanet = uPlanet;
    return true;
}

bool FocUiSlice::OpenType(const char* pcType, const char* pcPlanet)
{
    int iPlayer = -1;
    FocDatabase::Object uType = FocDatabase::kNone;
    unsigned int uPlanet = 0;
    return Resolve(pcType, pcPlanet, &iPlayer, &uType, &uPlanet) && OpenSlice(iPlayer, uType, uPlanet);
}

void FocUiSlice::Close()
{
    if (!sbOpen)
    {
        return;
    }
    sbOpen = false;
    suRows = 0;
    ShowWidgets();
    LOG(LogEaw, Inform, "focui slice: closed%s", sbNeutralize ? " (neutralize)" : "");
    sbNeutralize = false;
}

bool FocUiSlice::IsOpen()
{
    return sbOpen;
}

void FocUiSlice::Draw(unsigned int uWidth, unsigned int uHeight)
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
        PlaceFrames();
        BuildText();
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    for (unsigned int f = 0; f < suFrames; ++f)
    {
        const Frame& k = saFrames[f];
        if (k.iAlt == siFrame)
        {
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, k.pTexture, k.pScreen,
                                        k.uTriangles);
        }
    }
    for (unsigned int i = 0; i < suRows && i < suSlots; ++i)
    {
        const float* const r = saSlots[i].afRect;
        float afOffset[2] = { 0.0f, 0.0f };
        Floats(saSlots[i].acName, "Icon_Offset", afOffset, 2);
        const float afCentre[2] = { r[0] + r[2] * 0.5f + afOffset[0], r[1] + r[3] * 0.5f + afOffset[1] };
        const unsigned int uColor = sabUsable[i] ? 0xFFFFFFFFu : GalacticMaterial::Color(0.5f, 0.5f, 0.5f, 1.0f);
        DrawIconAt(kScreen, sakRowIcons[i], afCentre, 1.0f, uColor);
        if (sabUsable[i] && FocUi::Hovered() == saSlots[i].iWidget)
        {
            const float afSlot[2] = { r[0] + r[2] * 0.5f, r[1] + r[3] * 0.5f };
            DrawIconAt(kScreen, skSlotOver, afSlot, 1.0f, 0xFFFFFFFFu);
        }
    }
    const float* const pfClose = OriginOf(spcClose);
    if (pfClose)
    {
        const float afArt[2] = { pfClose[0], pfClose[1] + sfCloseArtLift };
        DrawIconAt(kScreen, skCloseArt, afArt, sfCloseScale, 0xFFFFFFFFu);
        if (siClose >= 0 && FocUi::Hovered() == siClose)
        {
            DrawIconAt(kScreen, skCloseOver, afArt, sfCloseScale, 0xFFFFFFFFu);
        }
    }
    DrawLines(kScreen);
}

bool FocUiSlice::HitTest(int iX, int iY, int iButton, int* piWidget, bool* pbHandled)
{
    *piWidget = -1;
    *pbHandled = false;
    if (!sbOpen)
    {
        return false;
    }
    RefreshUsable();
    if (iButton != 0)
    {
        return true;
    }
    if (siClose >= 0 && FocUi::At((unsigned int)siClose).bVisible && Contains(FocUi::At((unsigned int)siClose).aiRect, iX, iY))
    {
        LOG(LogEaw, Inform, "focui slice: close pressed");
        *piWidget = siClose;
        *pbHandled = true;
        Close();
        if (sbHero)
        {
            FocUi::AnswerOffer(GalacticSim::kCmdAbilityCancel, suHero, suOffer, 0);
        }
        return true;
    }
    for (unsigned int i = 0; i < suRows && i < suSlots; ++i)
    {
        const FocUi::Widget& k = FocUi::At((unsigned int)saSlots[i].iWidget);
        if (k.bVisible && Contains(k.aiRect, iX, iY))
        {
            *piWidget = saSlots[i].iWidget;
            *pbHandled = sabUsable[i];
            if (!sabUsable[i])
            {
                return true;
            }
            const GalacticTech::SliceOption kRow = sakRows[i];
            const int iChoice = sbNeutralize ? (int)sauKey[i] : (int)i;
            LOG(LogEaw, Inform, "focui slice: chose row %u %s choice %d", i, FocDatabase::Name(kRow.uType), iChoice);
            Close();
            if (sbHero)
            {
                FocUi::AnswerOffer(GalacticSim::kCmdAbilityExecute, suHero, suOffer, (unsigned int)iChoice);
            }
            return true;
        }
    }
    return true;
}

int FocUiSlice::HoverRow(int iX, int iY, int* piWidget)
{
    *piWidget = -1;
    if (!sbOpen)
    {
        return -1;
    }
    if (siClose >= 0 && FocUi::At((unsigned int)siClose).bVisible && Contains(FocUi::At((unsigned int)siClose).aiRect, iX, iY))
    {
        *piWidget = siClose;
        return -1;
    }
    for (unsigned int i = 0; i < suRows && i < suSlots; ++i)
    {
        const FocUi::Widget& k = FocUi::At((unsigned int)saSlots[i].iWidget);
        if (k.bVisible && Contains(k.aiRect, iX, iY))
        {
            *piWidget = saSlots[i].iWidget;
            return (int)i;
        }
    }
    return -1;
}

bool FocUiSlice::NeutralizeState(unsigned int* puPlanet, unsigned int* puOptions, unsigned int* puShown)
{
    const bool bOpen = sbOpen && sbNeutralize;
    *puPlanet = suPlanet;
    *puOptions = bOpen ? suNeutralizeOptions : 0;
    *puShown = bOpen ? suRows : 0;
    return bOpen;
}

unsigned int FocUiSlice::Rows()
{
    return suRows;
}

const GalacticTech::SliceOption& FocUiSlice::Row(unsigned int uRow)
{
    return uRow < suRows ? sakRows[uRow] : skNoRow;
}
