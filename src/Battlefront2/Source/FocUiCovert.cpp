#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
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
#include "EawFL/FocText.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticTypes.h"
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

const char kTitle[] = "bm_title01";
const char kDescription[] = "bm_text_steal";
const unsigned int kPanels = 3;
const unsigned int kButtons = 2;
const char* const kapcPrices[] = {"000", "001", "100", "101", "200", "201", "300", "301", "400", "401"};
const unsigned int kMaxRows = sizeof(kapcPrices) / sizeof(kapcPrices[0]);
const char* const kapcMarketNames[] = {"market_title04", "market_title06", "market_title08", "market_title10",
                                       "market_title12"};
const char* const kapcMarketPrices[] = {"market_title05", "market_title07", "market_title09", "market_title11",
                                        "market_title13"};
const unsigned int kMarketSlots = sizeof(kapcMarketNames) / sizeof(kapcMarketNames[0]);
const unsigned int kMaxTech = 8;
const unsigned int kTechRow = 64;
const unsigned int kHackLines = 7;
const unsigned int kMaxWidgets = 96;
const unsigned int kMaxArt = 32;
const unsigned int kMaxSlots = 16;
const unsigned int kMaxBones = 96;
const unsigned int kMaxLines = 64;
const unsigned int kLineText = 128;
const unsigned int kMaxDescription = 1024;

struct Art
{
    PrimVertex* pGui;
    PrimVertex* pScreen;
    unsigned int uTriangles;
    RedTexture* pTexture;
    unsigned int uColor;
    bool bAdditive;
};

struct Slot
{
    char acName[24];
    int iWidget;
    float afRect[4];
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

struct Button
{
    int iWidget;
    float afMesh[4];
    bool bMesh;
    Icon kArt;
    Icon kOver;
    float fScale;
};

struct Row
{
    FocDatabase::Object uType;
    FocDatabase::Node uItem;
    float fPrice;
    bool bOwned;
    bool bUsable;
    unsigned int uSlot;
    unsigned int uChoice;
    Icon kIcon;
};

struct Kind
{
    const char* pcLog;
    const char* pcComponent;
    const char* pcFallback;
    const char* apcButtons[kButtons];
    const char* apcTexts[3];
};

const Kind kakKinds[kPanels] = {
    {"sabotage", "bm_frame", "i_sabotage.alo", {"bm_close", 0}, {"bm_title", kDescription, 0}},
    {"market", "market_frame", "i_black_market.alo", {"market_close", 0}, {"market_title", 0, 0}},
    {"hack", "hack_shell", "i_hack.alo", {"hack_close", "hack_hack"}, {"hack_title", "hack_text_", "hack_cost"}}};

struct Shell
{
    int aiWidgets[kMaxWidgets];
    unsigned int uWidgets;
    int iPanel;
    Button akButtons[kButtons];
    Art aArt[kMaxArt];
    unsigned int uArt;
    Slot aSlots[kMaxSlots];
    unsigned int uSlots;
    Slot aTech[kMaxTech];
    unsigned int uTech;
    Origin aOrigins[kMaxBones];
    unsigned int uOrigins;
    Icon kSlotOver;
    unsigned int uOfferSeen;
};

Shell saShells[kPanels];
unsigned int suKind;
Shell* sp = saShells;
Line saLines[kMaxLines];
unsigned int suLines;
unsigned int suLinesDropped;
Row saRows[kMaxRows];
unsigned int suRows;
Icon sakTech[kMaxTech];
FocDatabase::Object suTechFaction = FocDatabase::kNone;
int siTechPlayer = -1;
int siTechLevel;
float sfHackPrice;
FocUiStyle::Art skArt;
RedTexture* spText;
bool sbOpen;
bool sbDirty;
int siPlayer = -1;
unsigned int suActor;
unsigned int suPlanet;
unsigned int suDrawWidth;
unsigned int suDrawHeight;

bool StartsWithNoCase(const char* pcName, const char* pcPrefix)
{
    return _strnicmp(pcName, pcPrefix, strlen(pcPrefix)) == 0;
}

void Use(unsigned int uKind)
{
    suKind = uKind;
    sp = &saShells[uKind];
}

const char* LogName()
{
    return kakKinds[suKind].pcLog;
}

bool IsText(const char* pcName)
{
    for (unsigned int i = 0; i < 3; ++i)
    {
        const char* const pc = kakKinds[suKind].apcTexts[i];
        if (pc && StartsWithNoCase(pcName, pc))
        {
            return true;
        }
    }
    return false;
}

bool PrefixAndDigits(const char* pcName, const char* pcPrefix, unsigned int uDigits)
{
    const size_t uPrefix = strlen(pcPrefix);
    if (!StartsWithNoCase(pcName, pcPrefix) || strlen(pcName) != uPrefix + uDigits)
    {
        return false;
    }
    for (unsigned int i = 0; i < uDigits; ++i)
    {
        if (!isdigit((unsigned char)pcName[uPrefix + i]))
        {
            return false;
        }
    }
    return true;
}

bool IsSlotName(const char* pcName)
{
    return (suKind == FocUiCovert::kSabotage && PrefixAndDigits(pcName, "BM_", 4)) ||
           (suKind == FocUiCovert::kMarket && PrefixAndDigits(pcName, "MARKET_0", 1));
}

bool IsTechName(const char* pcName)
{
    return suKind == FocUiCovert::kMarket && PrefixAndDigits(pcName, "MARKET_TECH_LEVEL", 2);
}

int ButtonOf(const char* pcName)
{
    for (unsigned int i = 0; i < kButtons; ++i)
    {
        const char* const pc = kakKinds[suKind].apcButtons[i];
        if (pc && _stricmp(pcName, pc) == 0)
        {
            return (int)i;
        }
    }
    return -1;
}

const float* OriginOf(const char* pcName)
{
    for (unsigned int i = 0; i < sp->uOrigins; ++i)
    {
        if (_stricmp(sp->aOrigins[i].acName, pcName) == 0)
        {
            return sp->aOrigins[i].af;
        }
    }
    return 0;
}

int FindWidget(const char* pcName)
{
    for (unsigned int i = 0; i < sp->uWidgets; ++i)
    {
        if (_stricmp(FocUi::At((unsigned int)sp->aiWidgets[i]).acName, pcName) == 0)
        {
            return sp->aiWidgets[i];
        }
    }
    return -1;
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

float GuiWidth(const Style& kStyle, const wchar_t* pc, unsigned int uLength)
{
    const float s = FocUi::PanelScale();
    const unsigned int uWidth =
        GalacticText::Width(pc, uLength, kStyle.acFace, GalacticText::FontPixelsAt(TextHeight(), kStyle.fPoint));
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

void SabotageLines()
{
    wchar_t acText[kLineText];
    LocalizedCopy("TEXT_SABOTAGE_BUILDING", acText, kLineText);
    TextAt(kTitle, acText, 0);
    const float afWhite[3] = {1.0f, 1.0f, 1.0f};
    const float afGrey[3] = {128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f};
    const float afRed[3] = {1.0f, 64.0f / 255.0f, 64.0f / 255.0f};
    for (unsigned int i = 0; i < suRows; ++i)
    {
        char acName[24];
        char acWrap[16];
        char acPrice[24];
        snprintf(acName, sizeof(acName), "bm_title_%u", 402 + i);
        snprintf(acWrap, sizeof(acWrap), "h_name_%02u", i);
        snprintf(acPrice, sizeof(acPrice), "bm_title_%s", kapcPrices[i]);
        const float* const afName = saRows[i].bUsable ? afWhite : afGrey;
        const float* const pfName = OriginOf(acName);
        if (pfName)
        {
            Style kStyle;
            FocUiStyle::ReadStyle(acName, false, &kStyle);
            float afSize[2] = {0.0f, 0.0f};
            Floats(acWrap, "Size", afSize, 2);
            float afOffset2[2] = {0.0f, 0.0f};
            Floats(acName, "Text_Offset2", afOffset2, 2);
            for (int c = 0; c < 2; ++c)
            {
                afOffset2[c] = _finite(afOffset2[c]) ? afOffset2[c] : 0.0f;
            }
            const unsigned int uLength = TypeName(saRows[i].uType, acText, kLineText);
            wchar_t aacLines[2][kLineText];
            ComponentLines(kStyle, afSize, acText, uLength, aacLines);
            AddLine(aacLines[0], kStyle, pfName[0] + kStyle.afOffset[0], pfName[1] + kStyle.afOffset[1], afName);
            FocUi::SetText(FindWidget(acName), aacLines[0]);
            AddLine(aacLines[1], kStyle, pfName[0] + afOffset2[0], pfName[1] + afOffset2[1], afName);
        }
        const double dPrice = JsMath::Trunc((double)saRows[i].fPrice + 0.5);
        const bool bRaised = dPrice > (double)FocDatabase::GetFloat(saRows[i].uType, "Sabotage_Cost_Credits", 0.0f);
        swprintf(acText, kLineText, L"$ %.0f", dPrice);
        TextAt(acPrice, acText, !saRows[i].bUsable ? afGrey : bRaised ? afRed : afWhite);
    }
    const float* const pfText = OriginOf(kDescription);
    if (pfText)
    {
        Style kStyle;
        FocUiStyle::ReadStyle(kDescription, false, &kStyle);
        float afSize[2] = {37.0f, 10.0f};
        Floats(kDescription, "Size", afSize, 2);
        const double dCount = JsMath::Trunc(afSize[0]);
        const float fStep = _finite(afSize[1]) ? (float)JsMath::Trunc(afSize[1]) : 0.0f;
        wchar_t acDescription[kMaxDescription + 2];
        const unsigned int uLength =
            LocalizedCopy("TEXT_SABOTAGE_DESCRIPTION", acDescription, sizeof(acDescription) / sizeof(wchar_t));
        FocUi::SetText(FindWidget(kDescription), acDescription);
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
                AddLine(acLine, kStyle, pfText[0] + kStyle.afOffset[0], pfText[1] - (float)uIndex * fStep, 0);
                ++uIndex;
                const int iSkip = iEnd + (pc[iEnd] == L' ' ? 1 : 0);
                pc += iSkip;
                iLeft -= iSkip;
            }
            if (iLeft > 0)
            {
                AddLine(pc, kStyle, pfText[0] + kStyle.afOffset[0], pfText[1] - (float)uIndex * fStep, 0);
            }
        }
    }
}

unsigned int NodeCopy(FocDatabase::Node uNode, const char* pcTag, wchar_t* acOut, unsigned int uMax)
{
    char acKey[96];
    FocNumbers::Trim(GalacticTypes::NodeValue(uNode, pcTag), acKey, sizeof(acKey));
    return LocalizedCopy(acKey, acOut, uMax);
}

void MarketLines()
{
    const float afWhite[3] = {1.0f, 1.0f, 1.0f};
    const float afLight[3] = {192.0f / 255.0f, 192.0f / 255.0f, 192.0f / 255.0f};
    const float afRed[3] = {1.0f, 16.0f / 255.0f, 16.0f / 255.0f};
    wchar_t acText[kLineText];
    LocalizedCopy("TEXT_BLACK_MARKET_TITLE", acText, kLineText);
    TextAt("market_title00", acText, 0);
    TypeName(GalacticSim::Planet(suPlanet).uType, acText, kLineText);
    TextAt("market_title01", acText, 0);
    LocalizedCopy("TEXT_TECH", acText, kLineText);
    TextAt("market_title02", acText, 0);
    LocalizedCopy("TEXT_BLACK_MARKET_SLOTS", acText, kLineText);
    TextAt("market_title03", acText, 0);
    for (unsigned int i = 0; i < suRows; ++i)
    {
        const Row& k = saRows[i];
        if (!NodeCopy(k.uItem, "Localized_Name", acText, kLineText))
        {
            swprintf(acText, kLineText, L"%hs", FocDatabase::NodeName(k.uItem));
        }
        TextAt(kapcMarketNames[k.uSlot], acText, k.bUsable ? afWhite : afLight);
        if (k.bOwned)
        {
            LocalizedCopy("TEXT_BLACK_MARKET_PURCHASED", acText, kLineText);
        }
        else
        {
            swprintf(acText, kLineText, L"$ %.0f", JsMath::Trunc((double)k.fPrice + 0.5));
        }
        TextAt(kapcMarketPrices[k.uSlot], acText, k.bOwned ? afRed : k.bUsable ? afWhite : afLight);
    }
}

unsigned int DialogLines(const Style& kStyle, const wchar_t* pcText, unsigned int uLength, float fWidth,
                         wchar_t (*aacOut)[kLineText], unsigned int uMax)
{
    unsigned int uOut = 0;
    if (!uLength || uLength > kMaxDescription)
    {
        return 0;
    }
    if (uLength < kLineText && GuiWidth(kStyle, pcText, uLength) < fWidth)
    {
        wcscpy(aacOut[0], pcText);
        return 1;
    }
    unsigned int uAt = 0;
    while (uAt < uLength && uOut < uMax)
    {
        const unsigned int uStart = uAt;
        int iSpace = -1;
        while (uAt < uLength && uAt - uStart + 1 < kLineText && GuiWidth(kStyle, pcText + uStart, uAt - uStart + 1) < fWidth)
        {
            iSpace = pcText[uAt] == L' ' ? (int)uAt : iSpace;
            ++uAt;
        }
        unsigned int uEnd = uAt;
        if (uAt < uLength && iSpace >= 0)
        {
            uEnd = (unsigned int)iSpace;
            uAt = uEnd + 1;
        }
        else if (uAt == uStart)
        {
            uEnd = ++uAt;
        }
        memcpy(aacOut[uOut], pcText + uStart, (uEnd - uStart) * sizeof(wchar_t));
        aacOut[uOut++][uEnd - uStart] = 0;
    }
    return uOut;
}

void HackLines()
{
    wchar_t acText[kMaxDescription + 2];
    LocalizedCopy("TEXT_ABILITY_SLOT_HACK_SUPER_WEAPON", acText, kLineText);
    TextAt("hack_title01", acText, 0);
    Style kStyle;
    FocUiStyle::ReadStyle("hack_text_00", false, &kStyle);
    float afSize[2] = {0.0f, 0.0f};
    Floats("hack_text_00", "Size", afSize, 2);
    const unsigned int uLength = LocalizedCopy("TEXT_HACK_SUPER_WEAPON_DESCRIPTION", acText, kMaxDescription + 2);
    static wchar_t aacLines[kHackLines][kLineText];
    const unsigned int uLines =
        DialogLines(kStyle, acText, uLength, afSize[1] > 0.0f ? afSize[1] : 292.0f, aacLines, kHackLines);
    for (unsigned int i = 0; i < uLines; ++i)
    {
        char acName[24];
        snprintf(acName, sizeof(acName), "hack_text_%02u", i);
        TextAt(acName, aacLines[i], 0);
    }
    swprintf(acText, kLineText, L"$ %.0f", JsMath::Trunc((double)sfHackPrice + 0.5));
    TextAt("hack_cost", acText, 0);
    LocalizedCopy("TEXT_BUTTON_ACCEPT", acText, kLineText);
    TextAt(kakKinds[suKind].apcButtons[1], acText, 0);
}

void Lines()
{
    suLines = 0;
    if (suKind == FocUiCovert::kSabotage)
    {
        SabotageLines();
    }
    else if (suKind == FocUiCovert::kMarket)
    {
        MarketLines();
    }
    else
    {
        HackLines();
    }
    wchar_t acText[kLineText];
    LocalizedCopy("TEXT_BUTTON_CANCEL", acText, kLineText);
    TextAt(kakKinds[suKind].apcButtons[0], acText, 0);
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
        LOG(LogEaw, Warning, "focui %s: %u text lines past %u are not drawn", LogName(), suLinesDropped, kMaxLines);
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
    const float afZero[2] = {0.0f, 0.0f};
    float afAt[2];
    ToScreen(afZero, afAt);
    const float s = FocUi::PanelScale();
    for (unsigned int a = 0; a < sp->uArt; ++a)
    {
        const Art& k = sp->aArt[a];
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
        const float afUv[4] = {k.uX / fAtlas, k.uY / fAtlas, (k.uX + k.uWidth) / fAtlas, (k.uY + k.uHeight) / fAtlas};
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

bool Usable(const Row& kRow)
{
    const float fCredits =
        siPlayer >= 0 && (unsigned int)siPlayer < GalacticSim::Players() ? GalacticSim::Player((unsigned int)siPlayer).fCredits
                                                                         : 0.0f;
    return !kRow.bOwned &&
           (suKind != FocUiCovert::kSabotage ||
            GalacticCovert::RowLive(siPlayer, GalacticAbilities::kSabotage, kRow.uChoice)) &&
           JsMath::Trunc((double)fCredits + 0.5) >= JsMath::Trunc((double)kRow.fPrice + 0.5);
}

void ShowText(const char* pcName)
{
    FocUi::SetVisible(FindWidget(pcName), true);
}

void ShowWidgets()
{
    FocUi::SetVisible(sp->iPanel, sbOpen);
    for (unsigned int i = 0; i < sp->uWidgets; ++i)
    {
        FocUi::SetVisible(sp->aiWidgets[i], false);
    }
    if (!sbOpen)
    {
        return;
    }
    for (unsigned int i = 0; i < suRows; ++i)
    {
        const Row& k = saRows[i];
        FocUi::SetVisible(sp->aSlots[k.uSlot].iWidget, true);
        FocUi::SetEnabled(sp->aSlots[k.uSlot].iWidget, k.bUsable);
        if (suKind == FocUiCovert::kMarket)
        {
            ShowText(kapcMarketNames[k.uSlot]);
            ShowText(kapcMarketPrices[k.uSlot]);
            continue;
        }
        char acName[24];
        snprintf(acName, sizeof(acName), "bm_title_%u", 402 + i);
        ShowText(acName);
        snprintf(acName, sizeof(acName), "bm_title_%s", kapcPrices[i]);
        ShowText(acName);
    }
    for (unsigned int i = 0; i < sp->uTech; ++i)
    {
        FocUi::SetVisible(sp->aTech[i].iWidget, true);
    }
    const char* const aapcTexts[kPanels][4] = {
        {kTitle, kDescription, 0, 0},
        {"market_title00", "market_title01", "market_title02", "market_title03"},
        {"hack_title01", "hack_cost", 0, 0}};
    for (unsigned int i = 0; i < 4 && aapcTexts[suKind][i]; ++i)
    {
        ShowText(aapcTexts[suKind][i]);
    }
    for (unsigned int i = 0; suKind == FocUiCovert::kHack && i < kHackLines; ++i)
    {
        char acName[24];
        snprintf(acName, sizeof(acName), "hack_text_%02u", i);
        ShowText(acName);
    }
    for (unsigned int i = 0; i < kButtons; ++i)
    {
        FocUi::SetVisible(sp->akButtons[i].iWidget, true);
    }
}

void PlaceButtons()
{
    for (unsigned int i = 0; i < kButtons; ++i)
    {
        const Button& b = sp->akButtons[i];
        if (b.iWidget < 0)
        {
            continue;
        }
        const float* const pfOrigin = OriginOf(kakKinds[suKind].apcButtons[i]);
        const float afOrigin[2] = {pfOrigin ? pfOrigin[0] : 0.0f, pfOrigin ? pfOrigin[1] : 0.0f};
        const float fArtW = b.kArt.bLoaded ? b.kArt.afSize[0] : 24.0f;
        const float fArtH = b.kArt.bLoaded ? b.kArt.afSize[1] : 24.0f;
        float afBase[4] = {afOrigin[0] - fArtW * 0.5f, afOrigin[1] - fArtH * 0.5f, fArtW, fArtH};
        if (b.bMesh)
        {
            memcpy(afBase, b.afMesh, sizeof(afBase));
        }
        const float k = b.fScale;
        const float afHit[4] = {afBase[0] + afBase[2] * (1.0f - k) * 0.5f, afBase[1] + afBase[3] * (1.0f - k) * 0.5f,
                                afBase[2] * k, afBase[3] * k};
        FocUi::SetGuiRect(b.iWidget, afHit, afOrigin);
    }
}

const char* RowName(const Row& k)
{
    return k.uItem != FocDatabase::kNone ? FocDatabase::NodeName(k.uItem) : FocDatabase::Name(k.uType);
}

void RefreshUsable()
{
    for (unsigned int i = 0; i < suRows; ++i)
    {
        Row& k = saRows[i];
        const bool bUsable = Usable(k);
        if (bUsable != k.bUsable)
        {
            k.bUsable = bUsable;
            sbDirty = true;
            LOG(LogEaw, Inform, "focui %s: row %u %s is %s", LogName(), i, RowName(k), bUsable ? "usable" : "dim");
        }
        FocUi::SetEnabled(sp->aSlots[k.uSlot].iWidget, bUsable);
    }
}

bool Prepare(unsigned int uKind)
{
    const char* const pcName = kakKinds[uKind].pcLog;
    if (sbOpen || saShells[uKind].iPanel < 0)
    {
        LOG(LogEaw, Warning, "focui %s: not opened, %s", pcName, sbOpen ? "a covert panel is already open" : "no panel");
        return false;
    }
    if (FocUi::PanelBlocked())
    {
        LOG(LogEaw, Inform, "focui %s: not opened, another covert panel or the map is open", pcName);
        return false;
    }
    Use(uKind);
    suRows = 0;
    return true;
}

bool Show(unsigned int uActor, unsigned int uPlanet)
{
    siPlayer = GalacticSim::Local();
    suActor = uActor;
    suPlanet = uPlanet;
    char acRows[1024];
    size_t uUsed = 0;
    acRows[0] = 0;
    for (unsigned int i = 0; i < suRows; ++i)
    {
        Row& k = saRows[i];
        k.bUsable = Usable(k);
        char acIcon[96];
        FocNumbers::Trim(k.uItem != FocDatabase::kNone ? GalacticTypes::NodeValue(k.uItem, "Icon_Name")
                                                      : FocDatabase::Get(k.uType, "Icon_Name"),
                         acIcon, sizeof(acIcon));
        FocUiStyle::LoadArtIcon(skArt, acIcon[0] ? acIcon : "i_button_temporary.tga", &k.kIcon);
        if (uUsed < sizeof(acRows))
        {
            const int iWritten =
                snprintf(acRows + uUsed, sizeof(acRows) - uUsed, " [%s %s %.0f %s icon %s%s]", sp->aSlots[k.uSlot].acName,
                         RowName(k), JsMath::Trunc((double)k.fPrice + 0.5),
                         k.bOwned ? "owned" : k.bUsable ? "usable" : "dim", acIcon[0] ? acIcon : "i_button_temporary.tga",
                         k.kIcon.bLoaded ? "" : " (not in atlas)");
            uUsed += iWritten > 0 ? (size_t)iWritten : 0;
        }
    }
    sbOpen = true;
    sbDirty = true;
    PlaceButtons();
    FocUi::Place(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    ShowWidgets();
    LOG(LogEaw, Inform, "focui %s: open for player %d actor %u at %s, %u rows:%s", LogName(), siPlayer, suActor,
        GalacticSim::PlanetName(suPlanet), suRows, acRows);
    return true;
}

bool OpenSabotage(const GalacticCovert::SabotageOffer& kOffer)
{
    if (!Prepare(FocUiCovert::kSabotage))
    {
        return false;
    }
    const unsigned int uMax = sp->uSlots < kMaxRows ? sp->uSlots : kMaxRows;
    for (unsigned int i = 0; i < kOffer.uRows && i < uMax; ++i)
    {
        Row& k = saRows[suRows++];
        k.uType = kOffer.akRows[i].uType;
        k.uItem = FocDatabase::kNone;
        k.fPrice = kOffer.akRows[i].fPrice;
        k.bOwned = false;
        k.uSlot = i;
        k.uChoice = i;
    }
    return suRows && Show(kOffer.uActor, kOffer.uPlanet);
}

bool OpenMarket(const GalacticMarket::Offer& kOffer)
{
    if (!Prepare(FocUiCovert::kMarket))
    {
        return false;
    }
    const unsigned int uSlots = sp->uSlots < kMarketSlots ? sp->uSlots : kMarketSlots;
    for (unsigned int i = 0; i < kOffer.uRows && i < kMarketSlots; ++i)
    {
        const GalacticMarket::Item& kItem = GalacticMarket::ItemAt(kOffer.akRows[i].uItem);
        const unsigned int uSlot = (unsigned int)(kItem.iTech - 1);
        if (uSlot >= uSlots)
        {
            continue;
        }
        unsigned int uRow = 0;
        while (uRow < suRows && saRows[uRow].uSlot != uSlot)
        {
            ++uRow;
        }
        suRows = uRow == suRows ? suRows + 1 : suRows;
        Row& k = saRows[uRow];
        k.uType = FocDatabase::kNone;
        k.uItem = kItem.uNode;
        k.fPrice = kOffer.akRows[i].fPrice;
        k.bOwned = kOffer.akRows[i].bOwned;
        k.uSlot = uSlot;
        k.uChoice = i;
    }
    if (!suRows)
    {
        return false;
    }
    siTechPlayer = GalacticSim::Planet(kOffer.uPlanet).iOwner;
    suTechFaction = siTechPlayer >= 0 ? GalacticSim::Player((unsigned int)siTechPlayer).uFaction : FocDatabase::kNone;
    siTechLevel = siTechPlayer >= 0 ? GalacticTech::Displayed(siTechPlayer) : 0;
    char acPrefix[64] = "";
    if (suTechFaction != FocDatabase::kNone)
    {
        FocNumbers::Trim(FocDatabase::Get(suTechFaction, "Tech_Level_Icon_Name"), acPrefix, sizeof(acPrefix));
    }
    for (unsigned int i = 0; i < sp->uTech; ++i)
    {
        char acIcon[80];
        snprintf(acIcon, sizeof(acIcon), "%s%u.tga", acPrefix, i + 1);
        FocUiStyle::LoadArtIcon(skArt, acIcon, &sakTech[i]);
    }
    return Show(kOffer.uActor, kOffer.uPlanet);
}

bool OpenHack(const GalacticCovert::HackOffer& kOffer)
{
    if (!Prepare(FocUiCovert::kHack))
    {
        return false;
    }
    sfHackPrice = kOffer.fPrice;
    return Show(kOffer.uActor, kOffer.uPlanet);
}

void Execute(unsigned int uChoice)
{
    FocUiCovert::Close();
    FocUi::AnswerOffer(GalacticSim::kCmdAbilityExecute, suActor, sp->uOfferSeen, uChoice);
}

bool Contains(int iWidget, int iX, int iY)
{
    return iWidget >= 0 && FocUi::At((unsigned int)iWidget).bVisible &&
           Contains(FocUi::At((unsigned int)iWidget).aiRect, iX, iY);
}

void AddSlot(Slot* pOut, const char* pcName, int iWidget, const float afRect[4])
{
    strncpy(pOut->acName, pcName, sizeof(pOut->acName) - 1);
    pOut->acName[sizeof(pOut->acName) - 1] = 0;
    pOut->iWidget = iWidget;
    memcpy(pOut->afRect, afRect, sizeof(pOut->afRect));
}

void SlotCentre(const Slot& kSlot, bool bIcon, float afOut[2])
{
    float afOffset[2] = {0.0f, 0.0f};
    if (bIcon)
    {
        Floats(kSlot.acName, "Icon_Offset", afOffset, 2);
    }
    afOut[0] = kSlot.afRect[0] + kSlot.afRect[2] * 0.5f + afOffset[0];
    afOut[1] = kSlot.afRect[1] + kSlot.afRect[3] * 0.5f + afOffset[1];
}

void LoadButton(unsigned int uButton)
{
    const char* const pcName = kakKinds[suKind].apcButtons[uButton];
    Button& b = sp->akButtons[uButton];
    char acArt[64];
    if (!FocUiStyle::ValueToken(pcName, "Icon_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::ValueToken(pcName, "Blank_Texture_Name", 0, acArt, sizeof(acArt));
    }
    FocUiStyle::LoadArtIcon(skArt, acArt, &b.kArt);
    b.kOver.bLoaded = false;
    if (FocUiStyle::ValueToken(pcName, "Mouse_Over_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, &b.kOver);
    }
    float fScale = 1.0f;
    b.fScale = Floats(pcName, "Scale", &fScale, 1) && fScale > 0.0f ? fScale : 1.0f;
}

void SortSlots(Slot* pSlots, unsigned int uSlots)
{
    for (unsigned int i = 1; i < uSlots; ++i)
    {
        const Slot k = pSlots[i];
        unsigned int j = i;
        while (j > 0 && _stricmp(pSlots[j - 1].acName, k.acName) > 0)
        {
            pSlots[j] = pSlots[j - 1];
            --j;
        }
        pSlots[j] = k;
    }
}

void AddOwned(int iWidget, unsigned int* puDropped)
{
    if (iWidget < 0 || sp->uWidgets >= kMaxWidgets)
    {
        ++*puDropped;
        return;
    }
    sp->aiWidgets[sp->uWidgets++] = iWidget;
}

void BuildShell()
{
    const char* const kComponent = kakKinds[suKind].pcComponent;
    char acModel[96];
    const FocDatabase::Node uComponent = GalacticMarkers::Component(kComponent);
    const FocDatabase::Node uModelNode =
        uComponent != FocDatabase::kNone ? FocDatabase::NodeChild(uComponent, "Model_Name") : FocDatabase::kNone;
    FocNumbers::Trim(uModelNode != FocDatabase::kNone ? FocDatabase::NodeText(uModelNode) : 0, acModel,
                     sizeof(acModel));
    if (!acModel[0])
    {
        strcpy(acModel, kakKinds[suKind].pcFallback);
    }
    char acKey[192];
    FocAlo::Model kModel;
    memset(&kModel, 0, sizeof(kModel));
    if (!FocAlo::Resolve(acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &kModel))
    {
        LOG(LogEaw, Error, "focui %s: %s model '%s' was not loaded", LogName(), kComponent, acModel);
        return;
    }
    const unsigned int uLayouts = kModel.uMeshes ? kModel.uMeshes : 1;
    const unsigned int uMeshes = kModel.uMeshes;
    FocUi::MeshLayout* const pLayout = (FocUi::MeshLayout*)EawAlloc(sizeof(FocUi::MeshLayout) * uLayouts);
    float* const pfBones = (float*)EawAlloc(sizeof(float) * 2 * (kModel.uBones ? kModel.uBones : 1));
    if (pLayout)
    {
        memset(pLayout, 0, sizeof(FocUi::MeshLayout) * uLayouts);
    }
    if (!pLayout || !pfBones || !FocUi::Layout(kModel, pLayout, pfBones))
    {
        LOG(LogEaw, Error, "focui %s: out of memory for the %u meshes of '%s'", LogName(), kModel.uMeshes, acModel);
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
        if (sp->uOrigins >= kMaxBones)
        {
            ++uBonesDropped;
            continue;
        }
        Origin& k = sp->aOrigins[sp->uOrigins];
        FocAlo::Copy(kModel.pBones[b].kName, k.acName, sizeof(k.acName));
        if (k.acName[0] && !OriginOf(k.acName))
        {
            k.af[0] = pfBones[b * 2];
            k.af[1] = pfBones[b * 2 + 1];
            ++sp->uOrigins;
        }
    }
    float afMin[2] = {1e30f, 1e30f};
    float afMax[2] = {-1e30f, -1e30f};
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
    float afBounds[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if (afMin[0] <= afMax[0])
    {
        afBounds[0] = floorf(afMin[0]);
        const float fTop = ceilf(afMax[1]);
        afBounds[2] = ceilf(afMax[0]) - afBounds[0];
        afBounds[3] = fTop - floorf(afMin[1]);
        afBounds[1] = fTop - afBounds[3];
    }
    const float afCentre[2] = {afBounds[0] + afBounds[2] * 0.5f, afBounds[1] + afBounds[3] * 0.5f};
    unsigned int uTexts = kButtons;
    for (unsigned int o = 0; o < sp->uOrigins; ++o)
    {
        uTexts += IsText(sp->aOrigins[o].acName) ? 1 : 0;
    }
    FocUi::Reserve(1 + uNamed + uTexts);
    sp->iPanel = FocUi::AddWidget(kComponent, FocUi::kPanel, afBounds, afCentre, false, true);
    unsigned int uDropped = sp->iPanel < 0 ? 1 : 0;
    unsigned int uArtDropped = 0;
    unsigned int uSlotsDropped = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        if (pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture && sp->uArt >= kMaxArt)
        {
            ++uArtDropped;
        }
        else if (pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture)
        {
            Art& a = sp->aArt[sp->uArt];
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
                ++sp->uArt;
            }
        }
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        if (!acName[0])
        {
            continue;
        }
        const bool bSlot = IsSlotName(acName);
        const bool bTech = IsTechName(acName);
        const int iButton = ButtonOf(acName);
        const unsigned int uKind = bSlot || bTech ? FocUi::kSlot
                                         : iButton >= 0 ? FocUi::kButton
                                                  : IsText(acName) ? FocUi::kText
                                                                   : pLayout[i].bArt ? FocUi::kShell : FocUi::kIcon;
        const int iWidget = FocUi::AddWidget(acName, uKind, pLayout[i].afRect, pLayout[i].afOrigin, false, true);
        const unsigned int uBefore = uDropped;
        AddOwned(iWidget, &uDropped);
        if (uDropped != uBefore)
        {
            continue;
        }
        if (bSlot && sp->uSlots >= kMaxSlots)
        {
            ++uSlotsDropped;
        }
        else if (bSlot)
        {
            AddSlot(&sp->aSlots[sp->uSlots++], acName, iWidget, pLayout[i].afRect);
        }
        else if (bTech && sp->uTech >= kMaxTech)
        {
            ++uSlotsDropped;
        }
        else if (bTech)
        {
            AddSlot(&sp->aTech[sp->uTech++], acName, iWidget, pLayout[i].afRect);
        }
        if (iButton >= 0)
        {
            Button& b = sp->akButtons[iButton];
            b.iWidget = iWidget;
            b.bMesh = true;
            memcpy(b.afMesh, pLayout[i].afRect, sizeof(b.afMesh));
        }
    }
    for (unsigned int o = 0; o < sp->uOrigins; ++o)
    {
        const char* const pcName = sp->aOrigins[o].acName;
        if (!IsText(pcName) || FindWidget(pcName) >= 0)
        {
            continue;
        }
        const float afRect[4] = {sp->aOrigins[o].af[0], sp->aOrigins[o].af[1], 0.0f, 0.0f};
        AddOwned(FocUi::AddWidget(pcName, FocUi::kText, afRect, sp->aOrigins[o].af, false, true), &uDropped);
    }
    for (unsigned int i = 0; i < kButtons; ++i)
    {
        const char* const pcName = kakKinds[suKind].apcButtons[i];
        const float* const pfOrigin = pcName ? OriginOf(pcName) : 0;
        if (sp->akButtons[i].iWidget >= 0 || !pfOrigin)
        {
            continue;
        }
        const float afRect[4] = {pfOrigin[0], pfOrigin[1], 0.0f, 0.0f};
        const int iWidget = FocUi::AddWidget(pcName, FocUi::kButton, afRect, pfOrigin, false, true);
        const unsigned int uBefore = uDropped;
        AddOwned(iWidget, &uDropped);
        sp->akButtons[i].iWidget = uDropped == uBefore ? iWidget : -1;
    }
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        EawFree(pLayout[i].pArt);
    }
    EawFree(pLayout);
    EawFree(pfBones);
    FocAlo::Free(&kModel);
    SortSlots(sp->aSlots, sp->uSlots);
    SortSlots(sp->aTech, sp->uTech);
    for (unsigned int i = 0; i < kButtons && kakKinds[suKind].apcButtons[i]; ++i)
    {
        LoadButton(i);
    }
    char acArt[64];
    sp->kSlotOver.bLoaded = false;
    if (sp->uSlots && FocUiStyle::ValueToken(sp->aSlots[0].acName, "Mouse_Over_Texture_Name", 0, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, &sp->kSlotOver);
    }
    PlaceButtons();
    FocUi::Place(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    const FocUi::Widget& kPanel = FocUi::At(sp->iPanel < 0 ? 0u : (unsigned int)sp->iPanel);
    LOG(LogEaw, Inform,
        "focui %s: %s (%s) meshes %u art %u bones %u slots %u widgets %u, panel rect %d %d %d %d, close %s",
        LogName(), kComponent, acModel, uMeshes, sp->uArt, sp->uOrigins, sp->uSlots, sp->uWidgets, kPanel.aiRect[0], kPanel.aiRect[1],
        kPanel.aiRect[2], kPanel.aiRect[3], sp->akButtons[0].iWidget >= 0 ? "yes" : "no");
    if (uDropped || uArtDropped || uSlotsDropped || uBonesDropped)
    {
        LOG(LogEaw, Error,
            "focui %s: %s dropped %u widgets, %u art meshes past %u, %u slots past %u and %u bones past %u",
            LogName(), acModel, uDropped, uArtDropped, kMaxArt, uSlotsDropped, kMaxSlots, uBonesDropped, kMaxBones);
    }
}
}

void FocUiCovert::Build()
{
    Release();
    FocUiStyle::LoadArt(&skArt);
    for (unsigned int i = 0; i < kPanels; ++i)
    {
        Use(i);
        BuildShell();
    }
    FocUi::Place(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
}

void FocUiCovert::Release()
{
    for (unsigned int p = 0; p < kPanels; ++p)
    {
        Shell& k = saShells[p];
        for (unsigned int a = 0; a < k.uArt; ++a)
        {
            EawFree(k.aArt[a].pGui);
            EawFree(k.aArt[a].pScreen);
        }
        memset(&k, 0, sizeof(k));
        k.iPanel = -1;
        for (unsigned int i = 0; i < kButtons; ++i)
        {
            k.akButtons[i].iWidget = -1;
        }
    }
    Use(kSabotage);
    delete spText;
    spText = 0;
    FocUiStyle::FreeArt(&skArt);
    suRows = 0;
    suLines = 0;
    sbOpen = false;
    sbDirty = false;
    siPlayer = -1;
    suDrawWidth = suDrawHeight = 0;
}

void FocUiCovert::Update()
{
    if (!GalacticSim::Running())
    {
        return;
    }
    if (sbOpen && !GalacticAbilities::OfferLive(siPlayer, suActor, sp->uOfferSeen))
    {
        LOG(LogEaw, Inform, "focui %s: closed, offer %u is stale", LogName(), sp->uOfferSeen);
        Close();
    }
    if (sbOpen)
    {
        RefreshUsable();
    }
    const int iLocal = GalacticSim::Local();
    const GalacticCovert::SabotageOffer* const pSabotage = GalacticCovert::OfferOf(iLocal);
    const GalacticMarket::Offer* const pMarket = GalacticMarket::OfferOf(iLocal);
    const GalacticCovert::HackOffer* const pHack = GalacticCovert::HackOfferOf(iLocal);
    const unsigned int auSerials[kPanels] = {pSabotage ? pSabotage->uSerial : 0, pMarket ? pMarket->uSerial : 0,
                                             pHack ? pHack->uSerial : 0};
    for (unsigned int i = 0; i < kPanels && !FocUi::PanelBlocked(); ++i)
    {
        if (!auSerials[i] || auSerials[i] == saShells[i].uOfferSeen)
        {
            continue;
        }
        saShells[i].uOfferSeen = auSerials[i];
        if (!(i == kSabotage ? OpenSabotage(*pSabotage) : i == kMarket ? OpenMarket(*pMarket) : OpenHack(*pHack)))
        {
            LOG(LogEaw, Warning, "focui %s: offer %u could not be shown, it stays open with no panel", kakKinds[i].pcLog,
                auSerials[i]);
        }
    }
}

void FocUiCovert::Close()
{
    if (!sbOpen)
    {
        return;
    }
    sbOpen = false;
    suRows = 0;
    ShowWidgets();
    LOG(LogEaw, Inform, "focui %s: closed", LogName());
}

bool FocUiCovert::IsOpen()
{
    return sbOpen;
}

bool FocUiCovert::MarketOpen()
{
    return sbOpen && suKind == kMarket;
}

bool FocUiCovert::State(unsigned int uKind, unsigned int* puPlanet, unsigned int* puRows, unsigned int* puUsable)
{
    const bool bOpen = sbOpen && uKind == suKind;
    unsigned int uUsable = 0;
    for (unsigned int i = 0; i < suRows; ++i)
    {
        uUsable += saRows[i].bUsable ? 1 : 0;
    }
    *puPlanet = suPlanet;
    *puRows = bOpen ? suRows : 0;
    *puUsable = bOpen ? uUsable : 0;
    return bOpen;
}

void FocUiCovert::Draw(unsigned int uWidth, unsigned int uHeight)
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
    for (unsigned int a = 0; a < sp->uArt; ++a)
    {
        const Art& k = sp->aArt[a];
        GalacticMaterial::DrawPrims(k.bAdditive, false, GalacticMaterial::PrimLinear, kScreen, k.pTexture, k.pScreen,
                                    k.uTriangles);
    }
    const unsigned int uDim = GalacticMaterial::Color(0.5f, 0.5f, 0.5f, 1.0f);
    for (unsigned int i = 0; i < sp->uTech; ++i)
    {
        float afCentre[2];
        SlotCentre(sp->aTech[i], true, afCentre);
        DrawIconAt(kScreen, sakTech[i], afCentre, 1.0f, (int)i < siTechLevel ? 0xFFFFFFFFu : uDim);
    }
    for (unsigned int i = 0; i < suRows; ++i)
    {
        const Row& k = saRows[i];
        const Slot& s = sp->aSlots[k.uSlot];
        float afCentre[2];
        SlotCentre(s, true, afCentre);
        DrawIconAt(kScreen, k.kIcon, afCentre, 1.0f, k.bUsable || k.bOwned ? 0xFFFFFFFFu : uDim);
        if (k.bUsable && FocUi::Hovered() == s.iWidget)
        {
            SlotCentre(s, false, afCentre);
            DrawIconAt(kScreen, sp->kSlotOver, afCentre, 1.0f, 0xFFFFFFFFu);
        }
    }
    for (unsigned int i = 0; i < kButtons; ++i)
    {
        const Button& b = sp->akButtons[i];
        const float* const pfOrigin = b.iWidget >= 0 ? OriginOf(kakKinds[suKind].apcButtons[i]) : 0;
        if (pfOrigin)
        {
            DrawIconAt(kScreen, b.kArt, pfOrigin, b.fScale, 0xFFFFFFFFu);
            if (FocUi::Hovered() == b.iWidget)
            {
                DrawIconAt(kScreen, b.kOver, pfOrigin, b.fScale, 0xFFFFFFFFu);
            }
        }
    }
    DrawLines(kScreen);
}

bool FocUiCovert::HitTest(int iX, int iY, int iButton, int* piWidget, bool* pbHandled)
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
    for (unsigned int i = 0; i < kButtons; ++i)
    {
        if (Contains(sp->akButtons[i].iWidget, iX, iY))
        {
            LOG(LogEaw, Inform, "focui %s: %s pressed", LogName(), i ? "accept" : "close");
            *piWidget = sp->akButtons[i].iWidget;
            *pbHandled = true;
            if (i)
            {
                Execute(0);
            }
            else
            {
                Close();
                FocUi::AnswerOffer(GalacticSim::kCmdAbilityCancel, suActor, sp->uOfferSeen, 0);
            }
            return true;
        }
    }
    for (unsigned int i = 0; i < suRows; ++i)
    {
        const Row& k = saRows[i];
        if (!Contains(sp->aSlots[k.uSlot].iWidget, iX, iY))
        {
            continue;
        }
        *piWidget = sp->aSlots[k.uSlot].iWidget;
        *pbHandled = k.bUsable;
        if (k.bUsable)
        {
            LOG(LogEaw, Inform, "focui %s: chose row %u %s", LogName(), k.uChoice, RowName(k));
            Execute(k.uChoice);
        }
        return true;
    }
    return true;
}

int FocUiCovert::HoverRow(int iX, int iY, int* piWidget)
{
    *piWidget = -1;
    if (!sbOpen)
    {
        return -1;
    }
    for (unsigned int i = 0; i < kButtons; ++i)
    {
        if (Contains(sp->akButtons[i].iWidget, iX, iY))
        {
            *piWidget = sp->akButtons[i].iWidget;
            return -1;
        }
    }
    for (unsigned int i = 0; i < suRows; ++i)
    {
        if (Contains(sp->aSlots[saRows[i].uSlot].iWidget, iX, iY))
        {
            *piWidget = sp->aSlots[saRows[i].uSlot].iWidget;
            return (int)i;
        }
    }
    for (unsigned int i = 0; i < sp->uTech; ++i)
    {
        if (Contains(sp->aTech[i].iWidget, iX, iY))
        {
            return (int)(kTechRow + i);
        }
    }
    return -1;
}

FocDatabase::Object FocUiCovert::RowType(unsigned int uRow)
{
    return uRow < suRows ? saRows[uRow].uType : FocDatabase::kNone;
}

bool FocUiCovert::MarketTip(unsigned int uRow, FocDatabase::Node* puItem, FocDatabase::Object* puFaction,
                            unsigned int* puTech)
{
    if (!MarketOpen())
    {
        return false;
    }
    *puItem = uRow < suRows ? saRows[uRow].uItem : FocDatabase::kNone;
    *puFaction = suTechFaction;
    *puTech = uRow >= kTechRow ? uRow - kTechRow + 1 : 0;
    return uRow < suRows || (uRow >= kTechRow && uRow - kTechRow < sp->uTech);
}

bool FocUiCovert::TipAnchor(unsigned int uWidth, unsigned int uHeight, float afOut[2])
{
    const float* const pf = MarketOpen() ? OriginOf("i_blackmarket_encycl") : 0;
    if (!pf)
    {
        return false;
    }
    const float s = FocUi::PanelScale();
    afOut[0] = (float)uWidth * 0.5f + 0.5f * s + pf[0] * s;
    afOut[1] = (float)uHeight * 0.5f - 0.5f * s - pf[1] * s;
    return true;
}
