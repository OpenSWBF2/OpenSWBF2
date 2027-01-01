#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "FocUi.h"
#include "FocUiLog.h"
#include "FocUiStory.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticScene.h"
#include "GalacticText.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using GalacticMaterial::PrimVertex;
using FocUiStyle::Floats;
using FocUiStyle::Icon;
using FocUiStyle::Value;

const unsigned int kMaxText = 64;
const unsigned int kPips = 10;
const float kFlashSeconds = 0.5f;

enum ReadoutId
{
    kCredits,
    kDayCredits,
    kDayCounter,
    kTechLevel,
    kPopCap,
    kPlanet,
    kPlanetIncome,
    kReadouts
};

const char* const kapcReadouts[kReadouts] = { "Text_Credits", "Text_Day_Credits", "Text_Day_Counter",
                                              "Text_Tech_Level", "Text_Pop_Cap", "Text_Planet",
                                              "Text_Planetary_Income" };

struct Readout
{
    int iWidget;
    FocUiStyle::Style kStyle;
    float afInk[3];
    float fAlpha;
    wchar_t acText[kMaxText];
    unsigned int uLength;
    bool bLabel;
    GalacticText::Label kLabel;
};

Readout sakReadouts[kReadouts];
RedTexture* spText;
FocUiStyle::Art skArt;
bool sbBuilt;
bool sbDirty;
unsigned int suTextWidth;
unsigned int suTextHeight;
float sfSeconds;
int siPip = -1;
int siPlay = -1;
int siFast = -1;
int siAllegiance = -1;
Icon sakPip[2];
Icon skFlash;
Icon skPop;
float safPopOffset[2];
float safPipGap[2];
float safPipAt[2];
Icon sakPlay[3];
Icon sakFast[3];
int siStory = -1;
Icon sakStory[3];
Icon skStoryOff;
Icon skStoryFlash;
bool sbStoryFlash;
unsigned int suQuietGoals;
Icon sakAllegiance[5];
unsigned int suAllegiances;
float safAllegianceOffset[2];
float sfAllegianceScale = 1.0f;
int siAllegianceIndex = -1;
const unsigned int kFilters = 4;
const unsigned int kauFilterBits[kFilters] = { FocUi::kFilterCredits, FocUi::kFilterLevels, FocUi::kFilterStatus,
                                               FocUi::kFilterHeroes };
int saiFilter[kFilters] = { -1, -1, -1, -1 };
Icon saakFilter[kFilters][3];
unsigned int suFilters;

void TokenIcon(const char* pcComponent, const char* pcTag, unsigned int uIndex, bool bAllNodes, Icon* pOut)
{
    char acName[96];
    pOut->bLoaded = false;
    if (bAllNodes ? FocUiStyle::TextureName(pcComponent, pcTag, uIndex, acName, sizeof(acName))
                  : FocUiStyle::ValueToken(pcComponent, pcTag, uIndex, acName, sizeof(acName)))
    {
        FocUiStyle::LoadArtIcon(skArt, acName, pOut);
    }
}

void ButtonArt(const char* pcComponent, Icon akArt[3])
{
    char acName[96];
    const bool bIcon = FocUiStyle::TextureName(pcComponent, "Icon_Texture_Name", 0, acName, sizeof(acName));
    TokenIcon(pcComponent, bIcon ? "Icon_Texture_Name" : "Icon_Alternate_Texture_Name", 0, true, &akArt[0]);
    TokenIcon(pcComponent, "Selected_Texture_Name", 0, true, &akArt[1]);
    TokenIcon(pcComponent, "Mouse_Over_Texture_Name", 0, true, &akArt[2]);
}

void ReadStyle(unsigned int uId)
{
    Readout& r = sakReadouts[uId];
    memset(&r, 0, sizeof(r));
    r.iWidget = FocUi::Find(kapcReadouts[uId]);
    FocUiStyle::ReadStyle(kapcReadouts[uId], false, &r.kStyle);
    memcpy(r.afInk, r.kStyle.afColor, sizeof(r.afInk));
    r.fAlpha = r.kStyle.afColor[3];
}

unsigned int Grouping()
{
    wchar_t acGroup[16];
    if (!GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SGROUPING, acGroup, 16))
    {
        return 3;
    }
    unsigned int uGroup = 0;
    unsigned int uDigits = 0;
    for (const wchar_t* pc = acGroup; *pc; ++pc)
    {
        if (*pc >= L'0' && *pc <= L'9')
        {
            uGroup = uGroup * 10 + (unsigned int)(*pc - L'0');
            ++uDigits;
        }
    }
    const size_t uLen = wcslen(acGroup);
    const bool bRepeat = uLen >= 2 && acGroup[uLen - 1] == L'0' && acGroup[uLen - 2] == L';';
    return bRepeat ? uGroup / 10 : uDigits ? uGroup * 10 : 3;
}

void GroupedCredits(float fCredits, wchar_t* acOut, unsigned int uMax)
{
    wchar_t acNumber[32];
    _snwprintf(acNumber, 32, L"%.0f", JsMath::Trunc((double)fCredits));
    acNumber[31] = 0;
    wchar_t acDecimal[8] = L".";
    wchar_t acThousand[8] = L",";
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SDECIMAL, acDecimal, 8);
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, acThousand, 8);
    DWORD uNegative = 1;
    GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_INEGNUMBER | LOCALE_RETURN_NUMBER, (LPWSTR)&uNegative,
                   sizeof(uNegative) / sizeof(wchar_t));
    NUMBERFMTW kFormat = {};
    kFormat.NumDigits = 0;
    kFormat.LeadingZero = 0;
    kFormat.Grouping = Grouping();
    kFormat.lpDecimalSep = acDecimal;
    kFormat.lpThousandSep = acThousand;
    kFormat.NegativeOrder = uNegative;
    wchar_t acGrouped[48];
    if (!GetNumberFormatW(LOCALE_USER_DEFAULT, 0, acNumber, &kFormat, acGrouped, 48))
    {
        wcscpy(acGrouped, acNumber);
    }
    const char* const pcLanguage = FocText::LanguageName(FocText::Language());
    if (pcLanguage && (_stricmp(pcLanguage, "FRENCH") == 0 || _stricmp(pcLanguage, "SPANISH") == 0 ||
                       _stricmp(pcLanguage, "ITALIAN") == 0))
    {
        for (wchar_t* pc = acGrouped; *pc; ++pc)
        {
            *pc = *pc == L',' ? L'.' : *pc;
        }
    }
    _snwprintf(acOut, uMax, L"$ %ls", acGrouped);
    acOut[uMax - 1] = 0;
}

void Localized(const char* pcKey, wchar_t* acOut, unsigned int uMax)
{
    unsigned int uLength = 0;
    const wchar_t* const pc = FocText::Find(pcKey, &uLength);
    if (!pc)
    {
        uLength = 0;
    }
    uLength = uLength < uMax - 1 ? uLength : uMax - 1;
    if (uLength)
    {
        memcpy(acOut, pc, uLength * sizeof(wchar_t));
    }
    acOut[uLength] = 0;
}

void SetReadout(unsigned int uId, const wchar_t* pcText, const float* afInk)
{
    Readout& r = sakReadouts[uId];
    const float* const afUse = afInk ? afInk : r.kStyle.afColor;
    r.fAlpha = afInk ? 1.0f : r.kStyle.afColor[3];
    if (wcscmp(r.acText, pcText) != 0 || memcmp(r.afInk, afUse, sizeof(r.afInk)) != 0)
    {
        wcsncpy(r.acText, pcText, kMaxText - 1);
        r.acText[kMaxText - 1] = 0;
        r.uLength = (unsigned int)wcslen(r.acText);
        memcpy(r.afInk, afUse, sizeof(r.afInk));
        sbDirty = true;
    }
    FocUi::SetText(r.iWidget, r.acText);
}

int AllegianceIndex(int iPlanet)
{
    if (iPlanet < 0 || (unsigned int)iPlanet >= GalacticSim::Planets())
    {
        return -1;
    }
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const char* const pcOwner = GalacticMarkers::DisplayOwner(kStart, (unsigned int)iPlanet);
    if (!pcOwner || !pcOwner[0])
    {
        return -1;
    }
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    char acGood[64];
    char acEvil[64];
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Good_Side_Name"), acGood, sizeof(acGood));
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Evil_Side_Name"), acEvil, sizeof(acEvil));
    if (_stricmp(pcOwner, acGood) == 0)
    {
        return 0;
    }
    if (_stricmp(pcOwner, acEvil) == 0)
    {
        return 1;
    }
    return _stricmp(pcOwner, "PIRATES") == 0 ? 2 : -1;
}

void PlayPause(int, int iButton)
{
    if (iButton != 0)
    {
        return;
    }
    GalacticSim::Command kCommand = {};
    kCommand.uKind = GalacticSim::kCmdUserPause;
    kCommand.aiArg[0] = GalacticClock::UserPaused() ? 0 : 1;
    kCommand.aiArg[3] = GalacticSim::Local();
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "focui bar: the command queue refused the pause toggle");
    }
}

void DroidHelp(int, int iButton)
{
    if (iButton == 0)
    {
        FocUiLog::Open(FocUiLog::Current());
    }
}

void StoryArc(int, int iButton)
{
    if (iButton == 0)
    {
        FocUiBar::OpenStory();
    }
}

void FastForward(int, int iButton)
{
    if (iButton != 0)
    {
        return;
    }
    GalacticSim::Command kCommand = {};
    kCommand.uKind = GalacticSim::kCmdFastForward;
    kCommand.aiArg[0] = GalacticClock::FastForward() ? 0 : 1;
    kCommand.aiArg[3] = GalacticSim::Local();
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "focui bar: the command queue refused the fast forward toggle");
    }
}

void Filter(int iWidget, int iButton)
{
    if (iButton != 0)
    {
        return;
    }
    for (unsigned int i = 0; i < kFilters; ++i)
    {
        if (saiFilter[i] == iWidget)
        {
            suFilters ^= kauFilterBits[i];
            FocUi::SetSelected(iWidget, (suFilters & kauFilterBits[i]) != 0);
            LOG(LogEaw, Inform, "focui bar: filter %u %s, filters %u", kauFilterBits[i],
                (suFilters & kauFilterBits[i]) ? "on" : "off", suFilters);
        }
    }
}

void ToScreen(const float afGui[2], unsigned int uHeight, float afOut[2])
{
    const float s = FocUi::Scale();
    afOut[0] = afGui[0] * s;
    afOut[1] = (float)uHeight - afGui[1] * s;
}

void DrawIcon(const GalacticMath::Matrix& kScreen, const Icon& kIcon, float fX, float fY, float fW, float fH,
              unsigned int uColor, bool bAdditive)
{
    if (!kIcon.bLoaded)
    {
        return;
    }
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(fX, fY, fW, fH, kIcon.afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(bAdditive, false, GalacticMaterial::PrimLinear, kScreen, skArt.pTexture, akQuad, 2);
}

void DrawCentred(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afScreen[2], bool bPixelAlign,
                 unsigned int uColor, bool bAdditive, float fScale = 1.0f)
{
    const float s = FocUi::Scale() * fScale;
    const float fW = kIcon.afSize[0] * s;
    const float fH = kIcon.afSize[1] * s;
    float fX = afScreen[0] - fW * 0.5f;
    float fY = afScreen[1] - fH * 0.5f;
    if (bPixelAlign)
    {
        fX = floorf(fX + 0.5f);
        fY = floorf(fY + 0.5f);
    }
    DrawIcon(kScreen, kIcon, fX, fY, fW, fH, uColor, bAdditive);
}

void DrawButton(const GalacticMath::Matrix& kScreen, int iWidget, const Icon akArt[3], bool bSelected)
{
    if (iWidget < 0 || !FocUi::At((unsigned int)iWidget).bVisible)
    {
        return;
    }
    const FocUi::Widget& w = FocUi::At((unsigned int)iWidget);
    const int* const r = w.aiRect;
    const bool bOver = w.bHovered && w.bEnabled && akArt[2].bLoaded;
    const bool bSwap = FocUiStyle::Yes(w.acName, "Swap_Texture");
    const Icon& kArt = bOver && bSwap ? akArt[2] : akArt[bSelected && akArt[1].bLoaded ? 1 : 0];
    DrawIcon(kScreen, kArt, (float)r[0], (float)r[1], (float)r[2], (float)r[3], 0xFFFFFFFFu, false);
    if (bOver && !bSwap)
    {
        float afOffset[2] = { 0.0f, 0.0f };
        Floats(w.acName, "Mouse_Over_Offset", afOffset, 2);
        const float s = FocUi::Scale();
        DrawIcon(kScreen, akArt[2], (float)r[0] + afOffset[0] * s, (float)r[1] - afOffset[1] * s, (float)r[2],
                 (float)r[3], 0xFFFFFFFFu, true);
    }
}

void DrawStory(const GalacticMath::Matrix& kScreen)
{
    if (siStory < 0 || !FocUi::At((unsigned int)siStory).bVisible)
    {
        return;
    }
    const FocUi::Widget& w = FocUi::At((unsigned int)siStory);
    DrawButton(kScreen, siStory, sakStory, FocUiStory::IsOpen());
    const int* const r = w.aiRect;
    if (!w.bEnabled)
    {
        DrawIcon(kScreen, skStoryOff, (float)r[0], (float)r[1], (float)r[2], (float)r[3], 0xFFFFFFFFu, false);
    }
    if (sbStoryFlash)
    {
        const float fAlpha = 1.0f - fmodf(sfSeconds, kFlashSeconds) / kFlashSeconds;
        DrawIcon(kScreen, skStoryFlash, (float)r[0], (float)r[1], (float)r[2], (float)r[3],
                 GalacticMaterial::Color(fAlpha, fAlpha, fAlpha, fAlpha), true);
    }
}

void BuildText(unsigned int uWidth, unsigned int uHeight)
{
    delete spText;
    spText = 0;
    suTextWidth = uWidth;
    suTextHeight = uHeight;
    sbDirty = false;
    if (!GalacticText::Begin())
    {
        return;
    }
    for (unsigned int i = 0; i < kReadouts; ++i)
    {
        Readout& r = sakReadouts[i];
        r.bLabel = r.iWidget >= 0 && FocUiStyle::AddText(r.acText, r.uLength, r.kStyle, r.afInk, &r.kLabel);
    }
    spText = GalacticText::End();
}

void DrawText(const GalacticMath::Matrix& kScreen)
{
    for (unsigned int i = 0; i < kReadouts; ++i)
    {
        const Readout& r = sakReadouts[i];
        if (r.bLabel && FocUi::At((unsigned int)r.iWidget).bVisible)
        {
            FocUiStyle::DrawLabel(kScreen, spText, r.kLabel, r.kStyle, r.iWidget, r.fAlpha);
        }
    }
}
}

void FocUiBar::Build()
{
    Release();
    for (unsigned int i = 0; i < kReadouts; ++i)
    {
        ReadStyle(i);
        const FocUiStyle::Style& k = sakReadouts[i].kStyle;
        LOG(LogEaw, Inform, "focui bar: %s face %s%s point %g scale %g alpha %g max width %g", kapcReadouts[i],
            k.acFace, k.bOwnFace ? " (own)" : "", k.fPoint, k.fScale, k.afColor[3], k.fMaxWidth);
    }
    FocUiStyle::LoadArt(&skArt);
    siPip = FocUi::Find("balance_pip");
    TokenIcon("balance_pip", "Icon_Alternate_Texture_Name", 0, true, &sakPip[0]);
    TokenIcon("balance_pip", "Icon_Alternate_Texture_Name", 1, true, &sakPip[1]);
    char acFlash[96];
    TokenIcon("balance_pip",
              FocUiStyle::ValueToken("balance_pip", "Flash_Texture_Name", 0, acFlash, sizeof(acFlash))
                  ? "Flash_Texture_Name"
                  : "Selected_Texture_Name",
              0, false, &skFlash);
    safPipGap[0] = 6.0f;
    safPipGap[1] = 0.0f;
    if (!Floats("balance_pip", "Offset", safPipGap, 2))
    {
        safPipGap[0] = 6.0f;
    }
    safPipAt[0] = safPipAt[1] = 0.0f;
    Floats("balance_pip", "Icon_Offset", safPipAt, 2);
    TokenIcon("Text_Pop_Cap", "Icon_Texture_Name", 0, false, &skPop);
    safPopOffset[0] = safPopOffset[1] = 0.0f;
    Floats("Text_Pop_Cap", "Icon_Offset", safPopOffset, 2);
    siPlay = FocUi::Find("b_play_pause");
    siFast = FocUi::Find("b_fast_forward");
    ButtonArt("b_play_pause", sakPlay);
    ButtonArt("b_fast_forward", sakFast);
    FocUi::SetHandler(siPlay, PlayPause);
    FocUi::SetHandler(siFast, FastForward);
    FocUi::SetHandler(FocUi::Find("b_droid_help"), DroidHelp);
    siStory = FocUi::Find("b_story_arc_g");
    ButtonArt("b_story_arc_g", sakStory);
    TokenIcon("b_story_arc_g", "Disabled_Texture_Name", 0, false, &skStoryOff);
    TokenIcon("b_story_arc_g", "Flash_Texture_Name", 0, false, &skStoryFlash);
    FocUi::SetHandler(siStory, StoryArc);
    FocUi::SetEnabled(siStory, false);
    sbStoryFlash = false;
    suQuietGoals = GalacticStory::QuietGoals();
    LOG(LogEaw, Inform, "focui bar: story button %d art %d over %d press %d disabled %d flash %d", siStory,
        sakStory[0].bLoaded, sakStory[2].bLoaded, sakStory[1].bLoaded, skStoryOff.bLoaded, skStoryFlash.bLoaded);
    FocUi::SetVisible(FocUi::Find("b_scroll_left"), false);
    FocUi::SetVisible(FocUi::Find("b_scroll_right"), false);
    suFilters = 0;
    for (unsigned int i = 0; i < kFilters; ++i)
    {
        char acName[16];
        _snprintf(acName, sizeof(acName), "b_filters%u", i);
        acName[sizeof(acName) - 1] = 0;
        saiFilter[i] = FocUi::Find(acName);
        ButtonArt(acName, saakFilter[i]);
        FocUi::SetHandler(saiFilter[i], Filter);
        FocUi::SetSelected(saiFilter[i], false);
        LOG(LogEaw, Inform, "focui bar: %s widget %d bit %u art %s %s", acName, saiFilter[i], kauFilterBits[i],
            saakFilter[i][0].bLoaded ? Value(acName, "Icon_Texture_Name") : "-",
            saakFilter[i][1].bLoaded ? Value(acName, "Selected_Texture_Name") : "-");
    }
    siAllegiance = FocUi::Find("Text_Allegiance_A");
    suAllegiances = 0;
    for (unsigned int i = 0; i < 5; ++i)
    {
        TokenIcon("Text_Allegiance_A", "Icon_Alternate_Texture_Name", i, false, &sakAllegiance[i]);
        suAllegiances += sakAllegiance[i].bLoaded ? 1 : 0;
    }
    safAllegianceOffset[0] = safAllegianceOffset[1] = 0.0f;
    Floats("Text_Allegiance_A", "Icon_Offset", safAllegianceOffset, 2);
    sfAllegianceScale = 1.0f;
    Floats("Text_Allegiance_A", "Scale", &sfAllegianceScale, 1);
    sfAllegianceScale = sfAllegianceScale != 0.0f && sfAllegianceScale == sfAllegianceScale ? sfAllegianceScale : 1.0f;
    sfSeconds = 0.0f;
    sbDirty = true;
    sbBuilt = true;
    LOG(LogEaw, Inform,
        "focui bar: readouts %d %d %d %d %d %d %d, pips %d (%s %s flash %s gap %g %g at %g %g), pop icon %s, play %d "
        "ff %d, allegiance %d icons %u",
        sakReadouts[0].iWidget, sakReadouts[1].iWidget, sakReadouts[2].iWidget, sakReadouts[3].iWidget,
        sakReadouts[4].iWidget, sakReadouts[5].iWidget, sakReadouts[6].iWidget, siPip,
        sakPip[0].bLoaded ? "red" : "-", sakPip[1].bLoaded ? "blue" : "-", skFlash.bLoaded ? "yes" : "no",
        safPipGap[0], safPipGap[1], safPipAt[0], safPipAt[1], skPop.bLoaded ? "yes" : "no", siPlay, siFast,
        siAllegiance, suAllegiances);
}

void FocUiBar::OpenStory()
{
    sbStoryFlash = false;
    GalacticSim::Command kCommand = {};
    kCommand.uKind = GalacticSim::kCmdStoryOpen;
    kCommand.aiArg[3] = GalacticSim::Local();
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "focui bar: the command queue refused the story window");
    }
}

void FocUiBar::Update(float fSeconds)
{
    if (!sbBuilt || !GalacticSim::Running())
    {
        return;
    }
    sfSeconds = fmodf(sfSeconds + fSeconds, 3600.0f);
    const int iLocal = GalacticSim::Local();
    if (iLocal < 0 || (unsigned int)iLocal >= GalacticSim::Players())
    {
        return;
    }
    FocUi::SetEnabled(siStory, GalacticStory::HasGoal(iLocal));
    if (GalacticStory::QuietGoals() != suQuietGoals)
    {
        suQuietGoals = GalacticStory::QuietGoals();
        if (!sbStoryFlash)
        {
            LOG(LogEaw, Inform, "focui bar: the story button flashes");
        }
        sbStoryFlash = true;
    }
    const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iLocal);
    wchar_t acText[kMaxText];
    wchar_t acLabel[kMaxText];
    GroupedCredits(kPlayer.fCredits, acText, kMaxText);
    SetReadout(kCredits, acText, 0);
    _snwprintf(acText, kMaxText, L"$ %.0f", JsMath::RoundHalfAway((double)GalacticEconomy::PlayerIncome(iLocal)));
    acText[kMaxText - 1] = 0;
    SetReadout(kDayCredits, acText, 0);
    Localized("TEXT_CYCLES", acLabel, kMaxText);
    _snwprintf(acText, kMaxText, L"%ls: %u", acLabel, GalacticEconomy::Cycle());
    acText[kMaxText - 1] = 0;
    SetReadout(kDayCounter, acText, 0);
    const char* const pcFaction = FocDatabase::Name(kPlayer.uFaction);
    const bool bUnderworld = pcFaction && _stricmp(pcFaction, "UNDERWORLD") == 0;
    acText[0] = 0;
    if (!bUnderworld)
    {
        Localized("TEXT_TECH", acLabel, kMaxText);
        _snwprintf(acText, kMaxText, L"%ls %d", acLabel, GalacticTech::Displayed(iLocal));
        acText[kMaxText - 1] = 0;
    }
    SetReadout(kTechLevel, acText, 0);
    FocUi::SetVisible(sakReadouts[kTechLevel].iWidget, !bUnderworld);
    _snwprintf(acText, kMaxText, L"%d / %d", GalacticProduction::PopulationUsed(iLocal),
               GalacticProduction::PopulationCap(iLocal));
    acText[kMaxText - 1] = 0;
    SetReadout(kPopCap, acText, 0);
    const int iPlanet = GalacticScene::GetSelected();
    const bool bPlanet = iPlanet >= 0 && (unsigned int)iPlanet < GalacticSim::Planets();
    float afInk[3] = { 1.0f, 1.0f, 1.0f };
    acText[0] = 0;
    if (bPlanet)
    {
        const FocCampaign::Start& kStart = GalacticSim::Start();
        wchar_t acName[GalacticMarkers::kMaxPlanetName];
        unsigned int uLength = GalacticMarkers::PlanetName(kStart.akPlanets[iPlanet], acName);
        uLength = uLength < kMaxText - 1 ? uLength : kMaxText - 1;
        memcpy(acText, acName, uLength * sizeof(wchar_t));
        acText[uLength] = 0;
        GalacticMarkers::OwnerColor(kStart, (unsigned int)iPlanet, afInk);
    }
    SetReadout(kPlanet, acText, bPlanet ? afInk : 0);
    acText[0] = 0;
    if (bPlanet)
    {
        bool bKnown = false;
        const double dIncome = GalacticMarkers::VisibleIncome((unsigned int)iPlanet, &bKnown);
        _snwprintf(acText, kMaxText, L"$ %.0f", JsMath::RoundHalfAway(dIncome));
        acText[kMaxText - 1] = 0;
    }
    SetReadout(kPlanetIncome, acText, bPlanet ? afInk : 0);
    siAllegianceIndex = bPlanet ? AllegianceIndex(iPlanet) : -1;
}

void FocUiBar::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt)
    {
        return;
    }
    if (sbDirty || uWidth != suTextWidth || uHeight != suTextHeight)
    {
        BuildText(uWidth, uHeight);
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    DrawButton(kScreen, siPlay, sakPlay, GalacticClock::UserPaused());
    DrawButton(kScreen, siFast, sakFast, GalacticClock::FastForward());
    DrawStory(kScreen);
    for (unsigned int i = 0; i < kFilters; ++i)
    {
        DrawButton(kScreen, saiFilter[i], saakFilter[i], (suFilters & kauFilterBits[i]) != 0);
    }
    float afGui[2];
    float afAt[2];
    if (FocUi::GuiOrigin(sakReadouts[kPopCap].iWidget, afGui))
    {
        const float afIcon[2] = { afGui[0] + safPopOffset[0], afGui[1] + safPopOffset[1] };
        ToScreen(afIcon, uHeight, afAt);
        DrawCentred(kScreen, skPop, afAt, false, 0xFFFFFFFFu, false);
    }
    if (siAllegianceIndex >= 0 && (unsigned int)siAllegianceIndex < 5 && FocUi::GuiOrigin(siAllegiance, afGui))
    {
        const float afIcon[2] = { afGui[0] + safAllegianceOffset[0], afGui[1] + safAllegianceOffset[1] };
        ToScreen(afIcon, uHeight, afAt);
        DrawCentred(kScreen, sakAllegiance[siAllegianceIndex], afAt, false, 0xFFFFFFFFu, false, sfAllegianceScale);
    }
    if (GalacticSim::Running() && FocUi::GuiOrigin(siPip, afGui))
    {
        const int iLevel = (int)GalacticEconomy::PipLevel();
        const bool bFlash = !GalacticClock::UserPaused();
        const float fAlpha = 1.0f - fmodf(sfSeconds, kFlashSeconds) / kFlashSeconds;
        const unsigned int uFlash = GalacticMaterial::Color(fAlpha, fAlpha, fAlpha, fAlpha);
        const float fX = floorf(afGui[0]) + 0.5f;
        const float fY = floorf(afGui[1]) + 0.5f;
        for (unsigned int i = 0; i < kPips; ++i)
        {
            const float afPip[2] = { fX + (float)i * safPipGap[0] + safPipAt[0],
                                     fY + (float)i * safPipGap[1] + safPipAt[1] };
            ToScreen(afPip, uHeight, afAt);
            DrawCentred(kScreen, sakPip[(int)i <= iLevel ? 1 : 0], afAt, true, 0xFFFFFFFFu, false);
            if ((int)i == iLevel && bFlash)
            {
                DrawCentred(kScreen, skFlash, afAt, true, uFlash, true);
            }
        }
    }
    DrawText(kScreen);
}

void FocUiBar::Release()
{
    delete spText;
    spText = 0;
    FocUiStyle::FreeArt(&skArt);
    sbBuilt = false;
    siPip = siPlay = siFast = siStory = siAllegiance = siAllegianceIndex = -1;
    for (unsigned int i = 0; i < kFilters; ++i)
    {
        saiFilter[i] = -1;
    }
    suTextWidth = suTextHeight = 0;
}

unsigned int FocUi::Filters()
{
    return suFilters;
}
