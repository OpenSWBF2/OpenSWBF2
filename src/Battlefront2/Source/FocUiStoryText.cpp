#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "FocUi.h"
#include "FocUiStory.h"
#include "FocUiStoryText.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using FocUiStyle::Icon;
using FocUiStyle::Style;
using GalacticStory::TextRequest;

const unsigned int kMaxRows = 128;
const unsigned int kRowText = 256;
const unsigned int kMaxItems = 2 + GalacticStory::kMaxObjectives * 8;
const unsigned int kWrapLimit = 200;
const float kDefaultRate = 120.0f;
const unsigned int kPages = 8;
const unsigned int kObjectiveRows = 8;
const float kAllLetters = 1.0e9f;
const float kMaxRowPixels = (float)GalacticText::kAtlasSize - 4.0f;

struct Row
{
    char acKey[GalacticStory::kNameSize];
    char acVariable[GalacticStory::kNameSize];
    wchar_t ac[kRowText];
    unsigned short ausRight[kRowText];
    unsigned int uLength;
    bool bStarted;
    bool bStays;
    float fSeconds;
    float fLetters;
    unsigned int uRgba;
    GalacticText::Label kLabel;
    unsigned int uPage;
    bool bLabel;
};

struct Item
{
    wchar_t ac[kRowText];
    unsigned int uLength;
    unsigned int uStatus;
    bool bHeader;
    bool bIcon;
    float afAt[2];
    GalacticText::Label kLabel;
    unsigned int uPage;
    bool bLabel;
};

FocUiStyle::Art skArt;
Icon skFrame;
Icon skPanel;
Icon skDivider;
Icon skChecked;
Icon skFailed;
Icon skTextBack;
Style skHeader;
Style skHeader2;
Style skBody;
Style skBody2;
Style skText;
float safBackSize[2];
float safBackOffset[2];
float safBackAt[2];
float safBackAtWide[2];
bool sbWide;
float sfBackAlpha;
float safHeaderSize[2];
float safBodySize[2];
float safIconSize[2];
float safTextSize[2];
float safTextBackSize[2];
float safTextBackOffset[2];
float sfTextBackAlpha;
float sfRate;
unsigned int sauColours[4];
Row sakRows[kMaxRows];
unsigned int suRows;
Item sakItems[kMaxItems];
unsigned int suItems;
GalacticStory::Objective sakShown[GalacticStory::kMaxObjectives];
unsigned int suShown;
unsigned int suRead;
bool sbDirty;
bool sbBuilt;
RedTexture* sapText[kPages];
unsigned int suPages;
unsigned int suWidth;
unsigned int suHeight;
float sfScale;
unsigned int suShows;
unsigned int suFull;
unsigned int suCut;
unsigned int suLost;
unsigned int suLaid;
unsigned int suMissing;
float sfDividerY;
float sfPanelHeight;

float Scale()
{
    return FocUi::PanelScale();
}

unsigned int TextHeight()
{
    return GalacticText::TextHeight(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
}

void ReadFloats(const char* pcComponent, const char* pcTag, float fA, float fB, float* afOut)
{
    float af[2] = { fA, fB };
    FocUiStyle::Floats(pcComponent, pcTag, af, 2);
    afOut[0] = fabsf(af[0]) <= 4096.0f ? af[0] : fA;
    afOut[1] = fabsf(af[1]) <= 4096.0f ? af[1] : fB;
}

void ReadSize(const char* pcComponent, float fA, float fB, float* afOut)
{
    ReadFloats(pcComponent, "Size", fA, fB, afOut);
    afOut[0] = afOut[0] > 0.0f ? afOut[0] : fA;
    afOut[1] = afOut[1] > 0.0f ? afOut[1] : fB;
}

float ReadAlpha(const char* pcComponent)
{
    float af[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
    FocUiStyle::Floats(pcComponent, "Color", af, 4);
    return af[3] >= 0.0f && af[3] <= 255.0f ? af[3] / 255.0f : 1.0f;
}

void ReadIcon(const char* pcComponent, const char* pcTag, Icon* pOut)
{
    char acName[96];
    pOut->bLoaded = false;
    if (FocUiStyle::ValueToken(pcComponent, pcTag, 0, acName, sizeof(acName)))
    {
        FocUiStyle::LoadArtIcon(skArt, acName, pOut);
    }
}

unsigned int ReadColour(const char* pcTag)
{
    float af[3] = { 255.0f, 255.0f, 255.0f };
    const char* const pc = FocDatabase::Get(FocDatabase::TheConstants(), pcTag);
    if (!pc || FocNumbers::ParseFloatList(pc, af, 3) < 3)
    {
        return 0xFFFFFFFFu;
    }
    unsigned int uRgba = 0;
    for (int i = 0; i < 3; ++i)
    {
        uRgba = (uRgba << 8) | (unsigned int)(af[i] > 0.0f ? fminf(af[i], 255.0f) : 0.0f);
    }
    return (uRgba << 8) | 0xFFu;
}

void Ink(unsigned int uRgba, float afOut[3])
{
    for (int i = 0; i < 3; ++i)
    {
        afOut[i] = (float)((uRgba >> (24 - 8 * i)) & 0xFF) / 255.0f;
    }
}

float Measure(const wchar_t* pc, unsigned int uLength, const Style& kStyle)
{
    const float fOutline =
        kStyle.bOutline ? floorf((float)RedRenderer::m_d3dpp.BackBufferHeight / 600.0f + 0.5f) : 0.0f;
    return (float)GalacticText::Width(pc, uLength, kStyle.acFace, GalacticText::FontPixelsAt(TextHeight(), kStyle.fPoint)) +
           fOutline;
}

void LogCut(const char* pcKey, unsigned int uRows)
{
    if (GalacticStory::FirstOrDoubling(suCut, GalacticStory::kShownLines))
    {
        LOG(LogEaw, Warning, "galactic story text: %s is cut after %u rows (%u cut so far)", pcKey, uRows, suCut);
    }
}

void RemoveKey(const char* pcKey)
{
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < suRows; ++i)
    {
        if (strcmp(sakRows[i].acKey, pcKey) != 0)
        {
            if (uKept != i)
            {
                sakRows[uKept] = sakRows[i];
            }
            ++uKept;
        }
    }
    sbDirty = sbDirty || uKept != suRows;
    suRows = uKept;
}

bool MakeRoom(unsigned int uNeed, bool bStays)
{
    while (suRows + uNeed > kMaxRows)
    {
        int iOut = -1;
        for (unsigned int i = 0; i < suRows; ++i)
        {
            if (sakRows[i].bStays == bStays && (iOut < 0 || (!bStays && sakRows[i].fSeconds < sakRows[iOut].fSeconds)))
            {
                iOut = (int)i;
            }
        }
        if (iOut < 0)
        {
            return false;
        }
        char acKey[GalacticStory::kNameSize];
        strcpy_s(acKey, sakRows[iOut].acKey);
        if (GalacticStory::FirstOrDoubling(suFull, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Warning, "galactic story text: %u rows are full, %s goes (%u so far)", kMaxRows, acKey, suFull);
        }
        RemoveKey(acKey);
    }
    return true;
}

unsigned int WrapText(const wchar_t* pcText, unsigned int uLength, float fWidth, unsigned int* puFrom,
                      unsigned int* puCount, bool* pbCut)
{
    unsigned int uRows = 0;
    unsigned int uAt = 0;
    while (uAt < uLength && uRows < kMaxRows)
    {
        unsigned int uEnd = uAt;
        while (uEnd < uLength && pcText[uEnd] != L'\n')
        {
            ++uEnd;
        }
        while (uAt < uEnd && uRows < kMaxRows)
        {
            unsigned int uFit = uEnd - uAt;
            uFit = uFit < kRowText ? uFit : kRowText - 1;
            bool bSpace = false;
            if (uFit < uEnd - uAt || Measure(pcText + uAt, uFit, skText) > fWidth)
            {
                unsigned int uCut = uFit;
                while (uCut > 0 && (pcText[uAt + uCut] != L' ' || Measure(pcText + uAt, uCut, skText) > fWidth))
                {
                    --uCut;
                }
                bSpace = uCut > 0;
                while (!bSpace && uFit > 1 && Measure(pcText + uAt, uFit, skText) > fWidth)
                {
                    --uFit;
                }
                uFit = bSpace ? uCut : uFit;
            }
            puFrom[uRows] = uAt;
            puCount[uRows++] = uFit;
            uAt += uFit + (bSpace ? 1 : 0);
        }
        uAt = uAt < uEnd ? uAt : uEnd + 1;
    }
    *pbCut = uAt < uLength;
    return uRows;
}

void Place(const char* pcKey, const char* pcVariable, bool bStays, float fSeconds, unsigned int uRgba, float fLetters)
{
    wchar_t acRaw[FocUiStory::kMaxLine];
    wchar_t ac[FocUiStory::kMaxLine];
    const unsigned int uRaw = FocUiStory::Localized(pcKey, pcVariable, acRaw);
    unsigned int uLength = 0;
    for (unsigned int i = 0; i < uRaw; ++i)
    {
        const bool bBreak = acRaw[i] == L'\\' && i + 1 < uRaw && acRaw[i + 1] == L'n';
        ac[uLength++] = bBreak ? L'\n' : acRaw[i];
        i += bBreak ? 1 : 0;
    }
    unsigned int auFrom[kMaxRows];
    unsigned int auCount[kMaxRows];
    const float fWrap = fminf(floorf((safTextBackSize[0] - 9.0f) * Scale()), kMaxRowPixels);
    if (!GalacticText::Begin())
    {
        return;
    }
    bool bCut = false;
    const unsigned int uRows = WrapText(ac, uLength, fWrap, auFrom, auCount, &bCut);
    GalacticText::Release();
    if (bCut)
    {
        LogCut(pcKey, uRows);
    }
    if (!MakeRoom(uRows, bStays))
    {
        if (GalacticStory::FirstOrDoubling(suFull, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Warning, "galactic story text: no room for %s (%u so far)", pcKey, suFull);
        }
        return;
    }
    for (unsigned int i = 0; i < uRows; ++i)
    {
        Row& r = sakRows[suRows++];
        memset(&r, 0, sizeof(r));
        strcpy_s(r.acKey, pcKey);
        strcpy_s(r.acVariable, pcVariable);
        wmemcpy(r.ac, ac + auFrom[i], auCount[i]);
        r.uLength = auCount[i];
        r.bStarted = i == 0 || fLetters > 0.0f;
        r.bStays = bStays;
        r.fSeconds = fSeconds;
        r.fLetters = fminf((float)r.uLength, fLetters);
        r.uRgba = uRgba;
        fLetters -= r.fLetters;
    }
    sbDirty = true;
    if (GalacticStory::FirstOrDoubling(suShows, GalacticStory::kShownLines))
    {
        LOG(LogEaw, Inform, "galactic story text: %s in %u rows, %u up (%u so far)", pcKey, uRows, suRows, suShows);
    }
}

void Show(const TextRequest& k)
{
    RemoveKey(k.acText);
    if (!k.bRemove)
    {
        Place(k.acText, k.acVariable, k.bStays, k.fSeconds, k.bColour ? k.uRgba : sauColours[k.uStyle],
              k.bTeletype ? 0.0f : kAllLetters);
    }
}

void PlaceAgain()
{
    static Row sakWas[kMaxRows];
    const unsigned int uWas = suRows;
    memcpy(sakWas, sakRows, uWas * sizeof(sakRows[0]));
    suRows = 0;
    for (unsigned int i = 0; i < uWas;)
    {
        const Row& k = sakWas[i];
        float fLetters = 0.0f;
        bool bAll = true;
        for (; i < uWas && strcmp(sakWas[i].acKey, k.acKey) == 0; ++i)
        {
            fLetters += sakWas[i].fLetters;
            bAll = bAll && sakWas[i].fLetters >= (float)sakWas[i].uLength;
        }
        Place(k.acKey, k.acVariable, k.bStays, k.fSeconds, k.uRgba, bAll ? kAllLetters : fLetters);
    }
}

void Advance(float fSeconds)
{
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < suRows; ++i)
    {
        Row& r = sakRows[i];
        r.fSeconds -= r.bStays ? 0.0f : fSeconds;
        if (!r.bStays && r.fSeconds <= 0.0f)
        {
            sbDirty = true;
            continue;
        }
        if (uKept != i)
        {
            sakRows[uKept] = r;
        }
        ++uKept;
    }
    suRows = uKept;
    for (unsigned int i = 0; i < suRows; ++i)
    {
        Row& r = sakRows[i];
        if (r.fLetters >= (float)r.uLength)
        {
            continue;
        }
        if (!r.bStarted)
        {
            r.bStarted = i > 0 && sakRows[i - 1].fLetters >= (float)sakRows[i - 1].uLength;
            continue;
        }
        r.fLetters = fminf((float)r.uLength, r.fLetters + fSeconds * sfRate);
    }
}

Item* AddItem(const wchar_t* pc, unsigned int uLength, float fX, float fY)
{
    if (suItems >= kMaxItems)
    {
        return 0;
    }
    Item& k = sakItems[suItems++];
    memset(&k, 0, sizeof(k));
    k.uLength = uLength < kRowText ? uLength : kRowText - 1;
    wmemcpy(k.ac, pc, k.uLength);
    k.afAt[0] = fX;
    k.afAt[1] = fY;
    return &k;
}

unsigned int WrapObjective(const wchar_t* pc, unsigned int uLength, unsigned int uLimit, unsigned int* puFrom,
                           unsigned int* puCount, unsigned int uMax, bool* pbCut)
{
    unsigned int uRows = 0;
    unsigned int uAt = 0;
    while (uAt < uLength && uRows < uMax)
    {
        unsigned int uCut = uLength - uAt;
        unsigned int uNext = uLength;
        if (uCut >= uLimit)
        {
            uCut = uLimit - 1;
            uNext = uAt + uCut;
            unsigned int uSpace = uLimit - 1;
            while (uSpace > 0 && pc[uAt + uSpace - 1] != L' ')
            {
                --uSpace;
            }
            if (uSpace > 0)
            {
                uCut = uSpace - 1;
                uNext = uAt + uSpace;
            }
        }
        while (uCut > 1 && Measure(pc + uAt, uCut, skBody) > kMaxRowPixels)
        {
            --uCut;
            uNext = uAt + uCut;
        }
        if (uCut)
        {
            puFrom[uRows] = uAt;
            puCount[uRows++] = uCut;
        }
        uAt = uNext;
    }
    *pbCut = uAt < uLength;
    return uRows;
}

void LayObjectives()
{
    suItems = 0;
    if (!suShown || !GalacticText::Begin())
    {
        return;
    }
    const float fIconX = -safBackSize[0] * 0.5f + safBackOffset[0] + safIconSize[0] * 0.5f;
    const float fTextX = fIconX + safIconSize[0] * 0.5f;
    wchar_t ac[FocUiStory::kMaxLine + 16];
    const unsigned int uHeader = FocUiStory::Localized("TEXT_TEST_OBJECTIVE_HEADER", "", ac);
    float fY = -safBackOffset[1] - safHeaderSize[1] * 0.5f;
    Item* const pHeader = AddItem(ac, uHeader, fIconX, fY);
    pHeader->bHeader = true;
    fY -= (safHeaderSize[1] + safHeaderSize[0]) * 0.5f;
    sfDividerY = fY;
    fY -= (safHeaderSize[0] + safBodySize[1]) * 0.5f;
    float fLimit = fminf(fmaxf(floorf(safBodySize[0]), 2.0f), (float)kWrapLimit);
    fLimit = RedRenderer::m_d3dpp.BackBufferWidth == 800 ? fmaxf(floorf(fLimit * 0.95f), 2.0f) : fLimit;
    unsigned int uRows = 0;
    for (unsigned int i = 0; i < suShown; ++i)
    {
        const GalacticStory::Objective& k = sakShown[i];
        const int iNumber = swprintf(ac, 16, L"%u. ", k.uNumber);
        const unsigned int uText = (unsigned int)iNumber + FocUiStory::Localized(k.acText, "", ac + iNumber);
        unsigned int auFrom[kObjectiveRows];
        unsigned int auCount[kObjectiveRows];
        bool bCut = false;
        const unsigned int uLines =
            WrapObjective(ac, uText, (unsigned int)fLimit, auFrom, auCount, kObjectiveRows, &bCut);
        if (bCut)
        {
            LogCut(k.acText, uLines);
        }
        for (unsigned int l = 0; l < uLines; ++l)
        {
            Item* const p = AddItem(ac + auFrom[l], auCount[l], fTextX, fY);
            if (p)
            {
                p->uStatus = k.uStatus;
                p->bIcon = l == 0 && k.uStatus != GalacticStory::kObjectiveOpen;
                fY -= safBodySize[1];
                ++uRows;
            }
        }
    }
    GalacticText::Release();
    sfPanelHeight = safHeaderSize[1] + safHeaderSize[0] + (float)uRows * safBodySize[1] + 2.0f * safBackOffset[1];
    if (GalacticStory::FirstOrDoubling(suLaid, GalacticStory::kShownLines))
    {
        LOG(LogEaw, Inform, "galactic story objectives: %u shown in %u rows (%u so far)", suShown, uRows, suLaid);
    }
}

bool ReadObjectives()
{
    static GalacticStory::Objective sakNow[GalacticStory::kMaxObjectives];
    unsigned int uNow = 0;
    for (unsigned int i = 0; !GalacticStory::ObjectivesHidden(GalacticSim::Local()) && i < GalacticStory::Objectives(); ++i)
    {
        if (GalacticStory::ObjectiveAt(i).iPlayer == GalacticSim::Local())
        {
            sakNow[uNow++] = GalacticStory::ObjectiveAt(i);
        }
    }
    if (uNow == suShown && memcmp(sakNow, sakShown, uNow * sizeof(sakNow[0])) == 0)
    {
        return false;
    }
    memcpy(sakShown, sakNow, uNow * sizeof(sakNow[0]));
    suShown = uNow;
    return true;
}

float FirstRow()
{
    return floorf(10.0f * Scale()) + 0.5f;
}

float RowPitch()
{
    return floorf((10.0f + safTextSize[1]) * Scale()) + 0.5f - FirstRow();
}

void FreePages()
{
    for (unsigned int i = 0; i < kPages; ++i)
    {
        delete sapText[i];
        sapText[i] = 0;
    }
    suPages = 0;
}

float PanelTop(float fWidth, float fHeight)
{
    const float* const pfAt = sbWide && fWidth / fHeight >= 1.75f ? safBackAtWide : safBackAt;
    return fHeight * 0.5f - (pfAt[1] + sfPanelHeight) * Scale();
}

bool AddLabel(const wchar_t* pc, unsigned int uLength, const Style& kStyle, const float* pfInk,
              GalacticText::Label* pOut, unsigned int* puPage)
{
    if (!uLength || kStyle.fScale == 0.0f)
    {
        return false;
    }
    bool bAdded = FocUiStyle::AddTextAt(pc, uLength, kStyle, pfInk, Scale(), TextHeight(), pOut);
    if (!bAdded && suPages + 1 < kPages)
    {
        sapText[suPages++] = GalacticText::End();
        bAdded = GalacticText::Begin() &&
                 FocUiStyle::AddTextAt(pc, uLength, kStyle, pfInk, Scale(), TextHeight(), pOut);
    }
    *puPage = suPages;
    if (!bAdded && GalacticStory::FirstOrDoubling(suMissing, GalacticStory::kShownLines))
    {
        LOG(LogEaw, Warning, "galactic story text: a row of %u characters does not fit the %u text pages (%u so far)",
            uLength, kPages, suMissing);
    }
    return bAdded;
}

void BuildText()
{
    sbDirty = false;
    FreePages();
    if ((!suRows && !suItems) || !GalacticText::Begin())
    {
        return;
    }
    const unsigned int uHeight = TextHeight();
    const float fScreen = (float)RedRenderer::m_d3dpp.BackBufferHeight;
    const float fTop = PanelTop((float)RedRenderer::m_d3dpp.BackBufferWidth, fScreen);
    for (unsigned int i = 0; i < suItems; ++i)
    {
        Item& k = sakItems[i];
        const float fY = fTop - k.afAt[1] * Scale();
        const float fHalf = (k.bHeader ? safHeaderSize[1] : safBodySize[1]) * Scale();
        const Style& kStyle = k.bHeader ? skHeader : skBody;
        const float* const pfInk = k.bHeader                                         ? skHeader.afColor
                                   : k.uStatus == GalacticStory::kObjectiveComplete ? skBody2.afColor
                                   : k.uStatus == GalacticStory::kObjectiveFailed   ? skHeader2.afColor
                                                                                    : skBody.afColor;
        k.bLabel = fY + fHalf > 0.0f && fY - fHalf < fScreen &&
                   AddLabel(k.ac, k.uLength, kStyle, pfInk, &k.kLabel, &k.uPage);
    }
    for (unsigned int i = 0; i < suRows; ++i)
    {
        Row& r = sakRows[i];
        float afInk[3];
        Ink(r.uRgba, afInk);
        r.bLabel = FirstRow() + (float)i * RowPitch() < fScreen &&
                   AddLabel(r.ac, r.uLength, skText, afInk, &r.kLabel, &r.uPage);
        const unsigned int uPixels = GalacticText::FontPixelsAt(uHeight, skText.fPoint);
        unsigned int uRight = 0;
        for (unsigned int c = 0; r.bLabel && c < r.uLength; ++c)
        {
            uRight += GalacticText::Width(r.ac + c, 1, skText.acFace, uPixels);
            r.ausRight[c] = (unsigned short)uRight;
        }
    }
    sapText[suPages] = GalacticText::End();
}

void DrawArt(const GalacticMath::Matrix& kScreen, const Icon& kIcon, float fX, float fY, float fW, float fH,
             float fAlpha)
{
    if (!kIcon.bLoaded)
    {
        return;
    }
    GalacticMaterial::PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(fX, fY, fW, fH, kIcon.afUv, GalacticMaterial::Color(1.0f, 1.0f, 1.0f, fAlpha), akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, skArt.pTexture, akQuad, 2);
}

void DrawLabel(const GalacticMath::Matrix& kScreen, const GalacticText::Label& k, unsigned int uPage,
               const Style& kStyle, float fX, float fCentreY, float fWidth)
{
    if (!sapText[uPage])
    {
        return;
    }
    const float fAtlas = (float)GalacticText::kAtlasSize;
    const float fW = fWidth * kStyle.fScale;
    const float fH = (float)k.uHeight * kStyle.fScale;
    const float afUv[4] = { k.uX / fAtlas, k.uY / fAtlas, (k.uX + fWidth) / fAtlas, (k.uY + k.uHeight) / fAtlas };
    GalacticMaterial::PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fCentreY - fH * 0.5f + 0.5f), fW, fH, afUv, 0xFFFFFFFFu,
                                akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, sapText[uPage], akQuad, 2);
}

void DrawPanel(const GalacticMath::Matrix& kScreen, float fWidth, float fHeight)
{
    if (!suItems)
    {
        return;
    }
    const float s = Scale();
    const float* const pfAt = sbWide && fWidth / fHeight >= 1.75f ? safBackAtWide : safBackAt;
    const float fX = fWidth * 0.5f + pfAt[0] * s;
    const float fTop = PanelTop(fWidth, fHeight);
    const float fW = safBackSize[0] * s;
    const float fH = sfPanelHeight * s;
    DrawArt(kScreen, skFrame, fX - fW * 0.5f - 1.0f, fTop - 1.0f, fW + 2.0f, fH + 2.0f, 1.0f);
    DrawArt(kScreen, skPanel, fX - fW * 0.5f, fTop, fW, fH, sfBackAlpha);
    const float fDividerW = skDivider.afSize[0] * s;
    const float fDividerH = skDivider.afSize[1] * s;
    DrawArt(kScreen, skDivider, fX - fDividerW * 0.5f, fTop - sfDividerY * s - fDividerH * 0.5f, fDividerW, fDividerH,
            1.0f);
    for (unsigned int i = 0; i < suItems; ++i)
    {
        const Item& k = sakItems[i];
        const float fY = fTop - k.afAt[1] * s;
        if (k.bIcon)
        {
            const float fIconW = safIconSize[0] * s;
            const float fIconH = safIconSize[1] * s;
            DrawArt(kScreen, k.uStatus == GalacticStory::kObjectiveFailed ? skFailed : skChecked,
                    fX + k.afAt[0] * s - fIconW, fY - fIconH * 0.5f, fIconW, fIconH, 1.0f);
        }
        if (k.bLabel)
        {
            DrawLabel(kScreen, k.kLabel, k.uPage, k.bHeader ? skHeader : skBody, fX + k.afAt[0] * s, fY,
                      (float)k.kLabel.uWidth);
        }
    }
}

void DrawRows(const GalacticMath::Matrix& kScreen)
{
    if (!suRows)
    {
        return;
    }
    const float s = Scale();
    DrawArt(kScreen, skTextBack, 3.0f + safTextBackOffset[0] * s,
            10.0f * s - safTextSize[1] * s * 0.5f - 2.0f - safTextBackOffset[1] * s, (safTextBackSize[0] + 5.0f) * s,
            (float)suRows * safTextSize[1] * s + 4.0f, sfTextBackAlpha);
    const float fX = floorf(5.0f * s) + skText.afOffset[0] * s + 0.5f;
    const float fY = floorf(FirstRow()) - skText.afOffset[1] * s + 0.5f;
    for (unsigned int i = 0; i < suRows; ++i)
    {
        const Row& r = sakRows[i];
        const unsigned int uLetters = (unsigned int)r.fLetters;
        if (!r.bLabel || !uLetters)
        {
            continue;
        }
        float fWidth = (float)r.kLabel.uWidth;
        if (uLetters < r.uLength)
        {
            fWidth = fminf(fWidth, (float)r.ausRight[uLetters - 1]);
        }
        DrawLabel(kScreen, r.kLabel, r.uPage, skText, fX, fY + (float)i * RowPitch(), fWidth);
    }
}
}

void FocUiStoryText::Build()
{
    Release();
    FocUiStyle::LoadArt(&skArt);
    ReadIcon("objective_back", "Icon_Alternate_Texture_Name", &skFrame);
    ReadIcon("objective_back", "Blank_Texture_Name", &skPanel);
    ReadIcon("objective_icon", "Icon_Texture_Name", &skChecked);
    ReadIcon("objective_icon", "Icon_Alternate_Texture_Name", &skFailed);
    ReadIcon("tutorial_text_back", "Blank_Texture_Name", &skTextBack);
    FocUiStyle::LoadArtIcon(skArt, "i_encyclopedia_border.tga", &skDivider);
    FocUiStyle::ReadStyle("objective_header_text", false, &skHeader);
    FocUiStyle::ReadStyle("objective_header_text", true, &skHeader2);
    FocUiStyle::ReadStyle("objective_text", false, &skBody);
    FocUiStyle::ReadStyle("objective_text", true, &skBody2);
    FocUiStyle::ReadStyle("tutorial_text", false, &skText);
    ReadSize("objective_back", 266.0f, 14.0f, safBackSize);
    ReadFloats("objective_back", "Offset", 5.0f, 2.0f, safBackOffset);
    ReadFloats("objective_back", "Default_Offset", 0.0f, 0.0f, safBackAt);
    ReadFloats("objective_back", "Default_Offset_Widescreen", 0.0f, 0.0f, safBackAtWide);
    sbWide = FocUiStyle::Value("objective_back", "Default_Offset_Widescreen") != 0;
    sfBackAlpha = ReadAlpha("objective_back");
    ReadSize("objective_header_text", 5.0f, 18.0f, safHeaderSize);
    ReadSize("objective_text", 40.0f, 16.0f, safBodySize);
    ReadSize("objective_icon", 16.0f, 16.0f, safIconSize);
    ReadSize("tutorial_text", 64.0f, 14.0f, safTextSize);
    ReadSize("tutorial_text_back", 600.0f, 14.0f, safTextBackSize);
    ReadFloats("tutorial_text_back", "Offset", 0.0f, 0.0f, safTextBackOffset);
    sfTextBackAlpha = ReadAlpha("tutorial_text_back");
    sauColours[GalacticStory::kTextSpeech] = ReadColour("Speech_Text_Color");
    sauColours[GalacticStory::kTextHint] = ReadColour("Hint_Text_Color");
    sauColours[GalacticStory::kTextSystem] = ReadColour("System_Text_Color");
    sauColours[GalacticStory::kTextTask] = ReadColour("Task_Text_Color");
    sfRate = FocDatabase::GetFloat(FocDatabase::TheConstants(), "Text_Reveal_Rate", kDefaultRate);
    sfRate = sfRate > 0.0f && sfRate <= 1.0e6f ? sfRate : kDefaultRate;
    sbBuilt = true;
}

void FocUiStoryText::Release()
{
    FocUiStyle::FreeArt(&skArt);
    FreePages();
    suRows = suItems = suShown = suRead = 0;
    suShows = suFull = suCut = suLost = suLaid = suMissing = 0;
    suWidth = suHeight = 0;
    sfScale = 0.0f;
    sbDirty = sbBuilt = false;
}

void FocUiStoryText::Update(float fSeconds)
{
    if (!sbBuilt)
    {
        return;
    }
    if (GalacticStory::TextSerial() - suRead > GalacticStory::kTextRequests)
    {
        if (GalacticStory::FirstOrDoubling(suLost, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Warning, "galactic story text: %u requests were lost, time %u",
                GalacticStory::TextSerial() - suRead - GalacticStory::kTextRequests, suLost);
        }
        suRead = GalacticStory::TextSerial() - GalacticStory::kTextRequests;
    }
    const unsigned int uWidth = RedRenderer::m_d3dpp.BackBufferWidth;
    const unsigned int uHeight = RedRenderer::m_d3dpp.BackBufferHeight;
    const bool bResized = uWidth != suWidth || uHeight != suHeight || Scale() != sfScale;
    if (bResized)
    {
        suWidth = uWidth;
        suHeight = uHeight;
        sfScale = Scale();
        PlaceAgain();
    }
    while (suRead < GalacticStory::TextSerial())
    {
        const TextRequest* const p = GalacticStory::TextAt(++suRead);
        if (p)
        {
            Show(*p);
        }
    }
    Advance(fSeconds > 0.0f ? fSeconds : 0.0f);
    if (ReadObjectives() || bResized)
    {
        LayObjectives();
        sbDirty = true;
    }
    if (sbDirty)
    {
        BuildText();
    }
}

void FocUiStoryText::DrawLines(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt || !(Scale() > 0.0f))
    {
        return;
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    DrawRows(kScreen);
}

void FocUiStoryText::DrawObjectives(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt || !(Scale() > 0.0f))
    {
        return;
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    DrawPanel(kScreen, (float)uWidth, (float)uHeight);
}

unsigned int FocUiStoryText::Rows()
{
    return suRows;
}

const wchar_t* FocUiStoryText::RowText(unsigned int uRow)
{
    return sakRows[uRow].ac;
}

unsigned int FocUiStoryText::RowLetters(unsigned int uRow)
{
    return (unsigned int)sakRows[uRow].fLetters;
}

unsigned int FocUiStoryText::ObjectiveRows()
{
    return suItems ? suItems - 1 : 0;
}
