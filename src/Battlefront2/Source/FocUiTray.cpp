#include <float.h>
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
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using GalacticMaterial::PrimVertex;
using GalacticProduction::Gate;
using GalacticProduction::Offer;
using FocUiStyle::Floats;
using FocUiStyle::Icon;
using FocUiStyle::Style;
using FocUiStyle::Value;
using FocUiStyle::Yes;

const unsigned int kMaxSlots = 64;
const unsigned int kStrips = 10;
const unsigned int kStripDomain = 5;
const unsigned int kMaxOffers = 1024;
const unsigned int kMaxText = 16;
const float kDim = 0.502f;
const float kInset = 9.0f;
const float kDial = 36.0f;

struct Text
{
    wchar_t acText[kMaxText];
    unsigned int uLength;
    float afInk[3];
    float fAlpha;
    bool bLabel;
    GalacticText::Label kLabel;
};

struct Slot
{
    int iWidget;
    char acName[16];
    Icon akPad[2];
    Icon kOver;
    float afOverOffset[2];
    bool bSwap;
    float afIconOffset[2];
    float fScale;
    Style kStyle;
    Icon kIcon;
    FocDatabase::Object uType;
    bool bDisabled;
    Text kText;
    FocDatabase::Object uLogged;
    Gate eLogged;
    bool bLoggedLocked;
    unsigned int uChanges;
};

struct Strip
{
    int iWidget;
    Icon kBlank;
    Icon kBuild;
    Style kStyle;
    Icon kIcon;
    FocDatabase::Object uType;
    float fProgress;
    Text kText;
};

struct Tab
{
    int iWidget;
    char acName[16];
    bool bSwap;
    bool bSelectedNamed;
    bool bDisabledNamed;
    bool bSelectedAlpha;
    Icon kNormal;
    Icon kSelected;
    Icon kDisabled;
    Icon kOver;
    float afOverOffset[2];
    Icon akLayer[4];
    float afIconOffset[2];
    float afDisabledOffset[2];
    float fScale;
    bool bDisabled;
};

RedTexture* spText;
FocUiStyle::Art skArt;
bool sbBuilt;
bool sbDirty;
unsigned int suTextWidth;
unsigned int suTextHeight;
Slot saSlots[kMaxSlots];
unsigned int suSlots;
Strip saStrips[kStrips];
Tab saTabs[GalacticProduction::kDomains];
GalacticProduction::Domain seTab;
Offer saOffers[kMaxOffers];
int siShownPlanet = -2;
int siShownTab = -1;

void LoadIcon(const char* pcName, Icon* pOut)
{
    FocUiStyle::LoadArtIcon(skArt, pcName, pOut);
}

void TokenIcon(const char* pcComponent, const char* pcTag, unsigned int uIndex, bool bAllNodes, Icon* pOut)
{
    char acName[96];
    pOut->bLoaded = false;
    if (bAllNodes ? FocUiStyle::TextureName(pcComponent, pcTag, uIndex, acName, sizeof(acName))
                  : FocUiStyle::ValueToken(pcComponent, pcTag, uIndex, acName, sizeof(acName)))
    {
        LoadIcon(acName, pOut);
    }
}

void SetText(Text* pText, const wchar_t* pcText, const float afInk[3], float fAlpha)
{
    if (wcscmp(pText->acText, pcText) != 0 || memcmp(pText->afInk, afInk, sizeof(pText->afInk)) != 0)
    {
        wcsncpy(pText->acText, pcText, kMaxText - 1);
        pText->acText[kMaxText - 1] = 0;
        pText->uLength = (unsigned int)wcslen(pText->acText);
        memcpy(pText->afInk, afInk, sizeof(pText->afInk));
        sbDirty = true;
    }
    pText->fAlpha = fAlpha;
}

void TypeIcon(FocDatabase::Object uType, Icon* pOut)
{
    char acIcon[96];
    FocNumbers::Trim(FocDatabase::Get(uType, "Icon_Name"), acIcon, sizeof(acIcon));
    if (!acIcon[0])
    {
        const char* pcMember = FocDatabase::Get(uType, "Company_Units");
        char acMember[96] = "";
        if (pcMember)
        {
            FocNumbers::NextToken(pcMember, ", \t\r\n", acMember, sizeof(acMember));
        }
        if (!acMember[0] && (pcMember = FocDatabase::Get(uType, "Squadron_Units")) != 0)
        {
            FocNumbers::NextToken(pcMember, ", \t\r\n", acMember, sizeof(acMember));
        }
        const FocDatabase::Object uMember =
            acMember[0] ? FocDatabase::Find(FocDatabase::GameObjects, acMember) : FocDatabase::kNone;
        if (uMember != FocDatabase::kNone)
        {
            FocNumbers::Trim(FocDatabase::Get(uMember, "Icon_Name"), acIcon, sizeof(acIcon));
        }
    }
    LoadIcon(acIcon, pOut);
}

int SelectedPlanet()
{
    const int iPlanet = GalacticScene::GetSelected();
    return iPlanet >= 0 && (unsigned int)iPlanet < GalacticSim::Planets() ? iPlanet : -1;
}

bool SurfaceReachable(int iPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet((unsigned int)iPlanet);
    return !kPlanet.bDestroyed && FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true);
}

bool TabDisabled(GalacticProduction::Domain eDomain, int iPlanet)
{
    return eDomain == GalacticProduction::kGround && iPlanet >= 0 && !SurfaceReachable(iPlanet);
}

void PressTab(int iWidget, int iButton)
{
    if (iButton != 0)
    {
        return;
    }
    const int iPlanet = SelectedPlanet();
    for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        if (saTabs[d].iWidget == iWidget && !TabDisabled((GalacticProduction::Domain)d, iPlanet))
        {
            seTab = (GalacticProduction::Domain)d;
            LOG(LogEaw, Inform, "focui tray: tab %s", GalacticProduction::DomainName(seTab));
        }
    }
}

void PressSlot(int iWidget, int iButton)
{
    const int iPlanet = SelectedPlanet();
    if (iButton != 0 || iPlanet < 0)
    {
        return;
    }
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        const Slot& s = saSlots[i];
        if (s.iWidget != iWidget || s.uType == FocDatabase::kNone)
        {
            continue;
        }
        GalacticSim::Command kCommand = {};
        kCommand.uKind = GalacticSim::kCmdBuy;
        kCommand.aiArg[0] = iPlanet;
        kCommand.aiArg[1] = (int)seTab;
        kCommand.aiArg[3] = GalacticSim::Local();
        snprintf(kCommand.acName, sizeof(kCommand.acName), "%s", FocDatabase::Name(s.uType));
        LOG(LogEaw, Inform, "focui tray: buy %s from %s", kCommand.acName, s.acName);
        if (!GalacticSim::Push(kCommand))
        {
            LOG(LogEaw, Warning, "focui tray: the command queue refused the buy of %s", kCommand.acName);
        }
        return;
    }
}

void PressStrip(int iWidget, int iButton)
{
    const int iPlanet = SelectedPlanet();
    if (iButton != 1 || iPlanet < 0)
    {
        return;
    }
    for (unsigned int i = 0; i < kStrips; ++i)
    {
        const Strip& s = saStrips[i];
        if (s.iWidget != iWidget || s.uType == FocDatabase::kNone)
        {
            continue;
        }
        GalacticSim::Command kCommand = {};
        kCommand.uKind = GalacticSim::kCmdCancel;
        kCommand.aiArg[0] = iPlanet;
        kCommand.aiArg[1] = (int)(i / kStripDomain);
        kCommand.aiArg[2] = (int)(i % kStripDomain);
        kCommand.aiArg[3] = GalacticSim::Local();
        snprintf(kCommand.acName, sizeof(kCommand.acName), "%s", FocDatabase::Name(s.uType));
        LOG(LogEaw, Inform, "focui tray: cancel %s at queue%02u", kCommand.acName, i);
        if (!GalacticSim::Push(kCommand))
        {
            LOG(LogEaw, Warning, "focui tray: the command queue refused the cancel of %s", kCommand.acName);
        }
        return;
    }
}

void ClearSlot(Slot& s)
{
    s.uType = FocDatabase::kNone;
    s.bDisabled = false;
    FocUi::SetVisible(s.iWidget, false);
    FocUi::SetEnabled(s.iWidget, true);
    FocUi::SetRecord(s.iWidget, FocDatabase::kNone, 0.0f, 0, 0.0f, 0);
}

void FillSlot(Slot& s, const Offer& kOffer, int iPlayer, int iPlanet, bool bQueueRoom, int iPopRoom)
{
    const bool bDisabled = kOffer.eGate != GalacticProduction::kGateNone || kOffer.bLocked;
    if (s.uType != kOffer.uType)
    {
        TypeIcon(kOffer.uType, &s.kIcon);
    }
    s.uType = kOffer.uType;
    s.bDisabled = bDisabled;
    const char* const pcReason = kOffer.eGate != GalacticProduction::kGateNone ? GalacticProduction::GateName(kOffer.eGate) : 0;
    FocUi::SetVisible(s.iWidget, true);
    FocUi::SetEnabled(s.iWidget, !bDisabled);
    FocUi::SetRecord(s.iWidget, kOffer.uType, kOffer.fPrice, pcReason, 0.0f, 0);
    const float fPop = FocDatabase::GetFloat(kOffer.uType, "Population_Value", 0.0f);
    const bool bBright = bQueueRoom && fPop <= (float)(iPopRoom > 0 ? iPopRoom : 0);
    const float v = bBright ? 1.0f : 128.0f / 255.0f;
    const float fBase = FocDatabase::GetFloat(kOffer.uType, "Build_Cost_Credits", 0.0f);
    float afInk[3] = { v, v, v };
    float fAlpha = 200.0f / 255.0f;
    if (kOffer.fPrice < fBase)
    {
        afInk[0] = afInk[2] = 0.0f;
        fAlpha = 1.0f;
    }
    else if (kOffer.fPrice > fBase)
    {
        afInk[1] = afInk[2] = 0.0f;
        fAlpha = 1.0f;
    }
    wchar_t acCost[kMaxText];
    const bool bWhole =
        _finite(kOffer.fPrice) && fabsf(kOffer.fPrice) < 1e21f && kOffer.fPrice == floorf(kOffer.fPrice);
    _snwprintf(acCost, kMaxText, bWhole ? L"%.0f" : L"%.9g", kOffer.fPrice);
    acCost[kMaxText - 1] = 0;
    SetText(&s.kText, acCost, afInk, fAlpha);
    if (s.uLogged != kOffer.uType || s.eLogged != kOffer.eGate || s.bLoggedLocked != kOffer.bLocked)
    {
        s.uLogged = kOffer.uType;
        s.eLogged = kOffer.eGate;
        s.bLoggedLocked = kOffer.bLocked;
        if (GalacticStory::FirstOrDoubling(s.uChanges, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Inform, "focui tray: %s %s price %.9g %s%s player %d planet %s (%u so far)", s.acName,
                FocDatabase::Name(kOffer.uType), kOffer.fPrice, GalacticProduction::GateName(kOffer.eGate),
                kOffer.bLocked ? " locked" : "", iPlayer,
                FocDatabase::Name(GalacticSim::Planet((unsigned int)iPlanet).uType), s.uChanges);
        }
    }
}

void UpdateSlots(int iPlayer, int iPlanet)
{
    unsigned int uOffers = 0;
    if (iPlanet >= 0)
    {
        uOffers = GalacticProduction::Offers(iPlayer, (unsigned int)iPlanet, seTab, saOffers, kMaxOffers);
        if (uOffers == kMaxOffers)
        {
            LOG(LogEaw, Warning, "focui tray: the offer list reached %u entries", kMaxOffers);
        }
    }
    const Offer* apTop[kMaxSlots];
    const Offer* apBottom[kMaxSlots];
    unsigned int uTop = 0;
    unsigned int uBottom = 0;
    const unsigned int uVisible = (suSlots + 1) / 2;
    for (unsigned int i = 0; i < uOffers; ++i)
    {
        if (saOffers[i].bTop)
        {
            if (uTop < uVisible)
            {
                apTop[uTop] = &saOffers[i];
            }
            ++uTop;
        }
        else
        {
            if (uBottom < uVisible)
            {
                apBottom[uBottom] = &saOffers[i];
            }
            ++uBottom;
        }
    }
    unsigned int uQueued = 0;
    if (iPlanet >= 0)
    {
        GalacticProduction::Queue((unsigned int)iPlanet, seTab, &uQueued);
    }
    const bool bQueueRoom = uQueued < GalacticProduction::MaxQueue();
    const int iPopRoom = GalacticProduction::PopulationCap(iPlayer) - GalacticProduction::PopulationUsed(iPlayer);
    for (unsigned int c = 0; c < uVisible; ++c)
    {
        const Offer* const apAt[2] = { c < uBottom ? apBottom[c] : 0, c < uTop ? apTop[c] : 0 };
        for (unsigned int r = 0; r < 2; ++r)
        {
            const unsigned int i = c * 2 + r;
            if (i >= suSlots)
            {
                continue;
            }
            if (apAt[r])
            {
                FillSlot(saSlots[i], *apAt[r], iPlayer, iPlanet, bQueueRoom, iPopRoom);
            }
            else
            {
                ClearSlot(saSlots[i]);
            }
        }
    }
    if (iPlanet != siShownPlanet || (int)seTab != siShownTab)
    {
        siShownPlanet = iPlanet;
        siShownTab = (int)seTab;
        LOG(LogEaw, Inform, "focui tray: planet %s tab %s, %u offers (%u top, %u bottom), %u slots, %u shown, queue %u",
            iPlanet >= 0 ? FocDatabase::Name(GalacticSim::Planet((unsigned int)iPlanet).uType) : "-",
            GalacticProduction::DomainName(seTab), uOffers, uTop, uBottom, suSlots,
            (uTop < uVisible ? uTop : uVisible) + (uBottom < uVisible ? uBottom : uVisible), uQueued);
    }
}

void UpdateStrips(int iPlanet)
{
    for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        unsigned int uCount = 0;
        const GalacticProduction::Entry* const pQueue =
            iPlanet >= 0 ? GalacticProduction::Queue((unsigned int)iPlanet, (GalacticProduction::Domain)d, &uCount) : 0;
        for (unsigned int i = 0; i < kStripDomain; ++i)
        {
            Strip& s = saStrips[d * kStripDomain + i];
            if (!pQueue || i >= uCount)
            {
                s.uType = FocDatabase::kNone;
                FocUi::SetVisible(s.iWidget, false);
                FocUi::SetRecord(s.iWidget, FocDatabase::kNone, 0.0f, 0, 0.0f, 0);
                continue;
            }
            const GalacticProduction::Entry& kEntry = pQueue[i];
            if (s.uType != kEntry.uType)
            {
                TypeIcon(kEntry.uType, &s.kIcon);
            }
            s.uType = kEntry.uType;
            s.fProgress = GalacticProduction::Progress(kEntry);
            wchar_t acText[kMaxText] = L"";
            if (i == 0)
            {
                _snwprintf(acText, kMaxText, L"%.0f%%", JsMath::RoundHalfAway((double)s.fProgress * 100.0));
                acText[kMaxText - 1] = 0;
            }
            SetText(&s.kText, acText, s.kStyle.afColor, s.kStyle.afColor[3]);
            FocUi::SetVisible(s.iWidget, true);
            FocUi::SetRecord(s.iWidget, kEntry.uType, kEntry.fPrice, 0, s.fProgress, uCount);
        }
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
    for (unsigned int i = 0; i < suSlots + kStrips; ++i)
    {
        const bool bSlot = i < suSlots;
        Text& t = bSlot ? saSlots[i].kText : saStrips[i - suSlots].kText;
        const Style& k = bSlot ? saSlots[i].kStyle : saStrips[i - suSlots].kStyle;
        t.bLabel = FocUiStyle::AddText(t.acText, t.uLength, k, t.afInk, &t.kLabel);
    }
    spText = GalacticText::End();
}

void DrawQuad(const GalacticMath::Matrix& kScreen, RedTexture* pTexture, const float afUv[4], float fX, float fY,
              float fW, float fH, unsigned int uColor, bool bAdditive = false)
{
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(fX, fY, fW, fH, afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(bAdditive, false, GalacticMaterial::PrimLinear, kScreen, pTexture, akQuad, 2);
}

void DrawArt(const GalacticMath::Matrix& kScreen, const Icon& kIcon, int iWidget, const float afOffset[2],
             float fScale, unsigned int uColor, bool bAdditive = false)
{
    if (!kIcon.bLoaded)
    {
        return;
    }
    const FocUi::Widget& w = FocUi::At((unsigned int)iWidget);
    const float s = FocUi::Scale();
    const float fW = kIcon.afSize[0] * fScale * s;
    const float fH = kIcon.afSize[1] * fScale * s;
    const float fX = floorf(w.afOrigin[0] + afOffset[0] * s - fW * 0.5f + 0.5f);
    const float fY = floorf(w.afOrigin[1] - afOffset[1] * s - fH * 0.5f + 0.5f);
    DrawQuad(kScreen, skArt.pTexture, kIcon.afUv, fX, fY, fW, fH, uColor, bAdditive);
}

void DrawLabel(const GalacticMath::Matrix& kScreen, const Text& t, const Style& k, int iWidget)
{
    if (t.bLabel)
    {
        FocUiStyle::DrawLabel(kScreen, spText, t.kLabel, k, iWidget, t.fAlpha);
    }
}

void LogComponent(const char* pcName)
{
    LOG(LogEaw, Inform,
        "focui tray: %s blank '%s' disabled '%s' icon '%s' selected '%s' build '%s' flash '%s' swap '%s' "
        "icon offset '%s' disabled offset '%s' scale '%s' font '%s' %s colour '%s' '%s' offset '%s' '%s' max width '%s'",
        pcName, Value(pcName, "Blank_Texture_Name"), Value(pcName, "Disabled_Texture_Name"),
        Value(pcName, "Icon_Texture_Name"), Value(pcName, "Selected_Texture_Name"),
        Value(pcName, "Build_Texture_Name"), Value(pcName, "Flash_Texture_Name"), Value(pcName, "Swap_Texture"),
        Value(pcName, "Icon_Offset"), Value(pcName, "Disabled_Offset"), Value(pcName, "Scale"),
        Value(pcName, "Font_Name"), Value(pcName, "Font_Point_Size"), Value(pcName, "Text_Color"),
        Value(pcName, "Text_Color2"), Value(pcName, "Text_Offset"), Value(pcName, "Text_Offset2"),
        Value(pcName, "Max_Text_Width"));
}

float ComponentScale(const char* pcName)
{
    float fScale = 1.0f;
    Floats(pcName, "Scale", &fScale, 1);
    return fScale;
}
}

void FocUiTray::Build()
{
    Release();
    FocUiStyle::LoadArt(&skArt);
    suSlots = 0;
    for (unsigned int i = 0; i < kMaxSlots; ++i)
    {
        char acName[16];
        _snprintf(acName, sizeof(acName), "b_Create_%02u", i);
        acName[sizeof(acName) - 1] = 0;
        if (FocUi::Find(acName) < 0)
        {
            break;
        }
        suSlots = i + 1;
    }
    const float fRows =
        FocDatabase::GetFloat(FocDatabase::TheConstants(), "Strategic_Command_Bar_Buildable_Row_Count", 0.0f);
    if (fRows > 0.0f && (unsigned int)fRows < suSlots)
    {
        suSlots = (unsigned int)fRows;
    }
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        Slot& s = saSlots[i];
        memset(&s, 0, sizeof(s));
        _snprintf(s.acName, sizeof(s.acName), "b_Create_%02u", i);
        s.acName[sizeof(s.acName) - 1] = 0;
        s.iWidget = FocUi::Find(s.acName);
        s.eLogged = GalacticProduction::kGates;
        TokenIcon(s.acName, "Blank_Texture_Name", 0, true, &s.akPad[0]);
        TokenIcon(s.acName, "Blank_Texture_Name", 1, true, &s.akPad[1]);
        TokenIcon(s.acName, "Mouse_Over_Texture_Name", 0, false, &s.kOver);
        Floats(s.acName, "Mouse_Over_Offset", s.afOverOffset, 2);
        s.bSwap = Yes(s.acName, "Swap_Texture");
        Floats(s.acName, "Icon_Offset", s.afIconOffset, 2);
        s.fScale = ComponentScale(s.acName);
        FocUiStyle::ReadStyle(s.acName, true, &s.kStyle);
        ClearSlot(s);
        FocUi::SetHandler(s.iWidget, PressSlot);
    }
    for (unsigned int i = 0; i < kStrips; ++i)
    {
        Strip& s = saStrips[i];
        memset(&s, 0, sizeof(s));
        char acName[16];
        _snprintf(acName, sizeof(acName), "queue%02u", i);
        acName[sizeof(acName) - 1] = 0;
        s.iWidget = FocUi::Find(acName);
        TokenIcon(acName, "Blank_Texture_Name", 0, true, &s.kBlank);
        TokenIcon(acName, "Build_Texture_Name", 0, true, &s.kBuild);
        FocUiStyle::ReadStyle(acName, false, &s.kStyle);
        FocUi::SetVisible(s.iWidget, false);
        FocUi::SetHandler(s.iWidget, PressStrip);
        if (i == 0 || i == kStripDomain)
        {
            LogComponent(acName);
        }
    }
    const char* const apcTabs[GalacticProduction::kDomains] = { "b_space_tab", "b_planet_tab" };
    for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        Tab& t = saTabs[d];
        memset(&t, 0, sizeof(t));
        strcpy(t.acName, apcTabs[d]);
        t.iWidget = FocUi::Find(t.acName);
        t.bSwap = Yes(t.acName, "Swap_Texture");
        char acName[96];
        t.bSelectedNamed = FocUiStyle::ValueToken(t.acName, "Selected_Texture_Name", 0, acName, sizeof(acName));
        t.bDisabledNamed = FocUiStyle::ValueToken(t.acName, "Disabled_Texture_Name", 0, acName, sizeof(acName));
        t.bSelectedAlpha = Yes(t.acName, "Selected_Alpha");
        TokenIcon(t.acName, "Icon_Texture_Name", 0, false, &t.kNormal);
        TokenIcon(t.acName, "Selected_Texture_Name", 0, false, &t.kSelected);
        TokenIcon(t.acName, "Disabled_Texture_Name", 0, false, &t.kDisabled);
        TokenIcon(t.acName, "Mouse_Over_Texture_Name", 0, false, &t.kOver);
        Floats(t.acName, "Mouse_Over_Offset", t.afOverOffset, 2);
        const bool bIcon = FocUiStyle::TextureName(t.acName, "Icon_Texture_Name", 0, acName, sizeof(acName));
        TokenIcon(t.acName, "Blank_Texture_Name", 0, true, &t.akLayer[0]);
        TokenIcon(t.acName, bIcon ? "Icon_Texture_Name" : "Icon_Alternate_Texture_Name", 0, true, &t.akLayer[1]);
        TokenIcon(t.acName, "Selected_Texture_Name", 0, true, &t.akLayer[2]);
        TokenIcon(t.acName, "Disabled_Texture_Name", 0, true, &t.akLayer[3]);
        Floats(t.acName, "Icon_Offset", t.afIconOffset, 2);
        Floats(t.acName, "Disabled_Offset", t.afDisabledOffset, 2);
        t.fScale = ComponentScale(t.acName);
        FocUi::SetVisible(t.iWidget, true);
        FocUi::SetHandler(t.iWidget, PressTab);
        LogComponent(t.acName);
    }
    if (suSlots)
    {
        LogComponent(saSlots[0].acName);
    }
    seTab = GalacticProduction::kSpace;
    siShownPlanet = -2;
    siShownTab = -1;
    sbDirty = true;
    sbBuilt = true;
    LOG(LogEaw, Inform, "focui tray: %u slots (row count constant %g), tabs %d %d, strips %d..%d", suSlots, fRows,
        saTabs[0].iWidget, saTabs[1].iWidget, saStrips[0].iWidget, saStrips[kStrips - 1].iWidget);
}

void FocUiTray::Update()
{
    if (!sbBuilt || !GalacticSim::Running())
    {
        return;
    }
    const int iLocal = GalacticSim::Local();
    const int iPlanet = SelectedPlanet();
    if (TabDisabled(seTab, iPlanet))
    {
        seTab = GalacticProduction::kSpace;
    }
    for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        Tab& t = saTabs[d];
        t.bDisabled = TabDisabled((GalacticProduction::Domain)d, iPlanet);
        FocUi::SetEnabled(t.iWidget, !t.bDisabled);
        FocUi::SetSelected(t.iWidget, (unsigned int)seTab == d);
    }
    const bool bOwned = iPlanet >= 0 && iLocal >= 0 && GalacticSim::Planet((unsigned int)iPlanet).iOwner == iLocal;
    UpdateSlots(iLocal, bOwned ? iPlanet : -1);
    UpdateStrips(bOwned ? iPlanet : -1);
}

void FocUiTray::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt || !skArt.pTexture)
    {
        return;
    }
    if (sbDirty || uWidth != suTextWidth || uHeight != suTextHeight)
    {
        BuildText(uWidth, uHeight);
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    const float afZero[2] = { 0.0f, 0.0f };
    for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        const Tab& t = saTabs[d];
        if (t.iWidget < 0 || !FocUi::At((unsigned int)t.iWidget).bVisible)
        {
            continue;
        }
        const bool bSelected = (unsigned int)seTab == d;
        const bool bHovered = FocUi::At((unsigned int)t.iWidget).bHovered;
        if (!t.bSwap)
        {
            DrawArt(kScreen, t.akLayer[0], t.iWidget, afZero, t.fScale, 0xFFFFFFFFu);
            DrawArt(kScreen, t.akLayer[1], t.iWidget, t.afIconOffset, t.fScale, 0xFFFFFFFFu);
            if (bSelected && !t.bDisabled)
            {
                DrawArt(kScreen, t.akLayer[2], t.iWidget, afZero, t.fScale, 0xFFFFFFFFu, !t.bSelectedAlpha);
            }
            if (bHovered && !t.bDisabled)
            {
                DrawArt(kScreen, t.kOver, t.iWidget, t.afOverOffset, t.fScale, 0xFFFFFFFFu, true);
            }
            if (t.bDisabled)
            {
                DrawArt(kScreen, t.akLayer[3], t.iWidget, t.afDisabledOffset, t.fScale, 0xFFFFFFFFu);
            }
            continue;
        }
        const bool bDisabledArt = t.bDisabled && t.bDisabledNamed;
        const bool bSelectedArt = !bDisabledArt && !t.bDisabled && bSelected && t.bSelectedNamed;
        const bool bOverArt = !bDisabledArt && !bSelectedArt && !t.bDisabled && bHovered && t.kOver.bLoaded;
        const Icon& kArt = bDisabledArt ? t.kDisabled : bSelectedArt ? t.kSelected : bOverArt ? t.kOver : t.kNormal;
        DrawArt(kScreen, kArt, t.iWidget,
                bDisabledArt ? t.afDisabledOffset : bOverArt ? t.afOverOffset : t.afIconOffset, t.fScale, 0xFFFFFFFFu);
    }
    const unsigned int uPad = seTab == GalacticProduction::kSpace ? 1 : 0;
    const unsigned int uDim = GalacticMaterial::Color(kDim, kDim, kDim, 1.0f);
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        const Slot& s = saSlots[i];
        if (s.iWidget < 0 || !FocUi::At((unsigned int)s.iWidget).bVisible)
        {
            continue;
        }
        const unsigned int uColor = s.bDisabled ? uDim : 0xFFFFFFFFu;
        const bool bOver = FocUi::At((unsigned int)s.iWidget).bHovered && !s.bDisabled && s.kOver.bLoaded;
        DrawArt(kScreen, s.akPad[uPad], s.iWidget, afZero, s.fScale, uColor);
        if (!(bOver && s.bSwap))
        {
            DrawArt(kScreen, s.kIcon, s.iWidget, s.afIconOffset, s.fScale, uColor);
        }
        if (bOver)
        {
            DrawArt(kScreen, s.kOver, s.iWidget, s.afOverOffset, s.fScale, 0xFFFFFFFFu, !s.bSwap);
        }
    }
    const float sc = FocUi::Scale();
    for (unsigned int i = 0; i < kStrips; ++i)
    {
        const Strip& s = saStrips[i];
        if (s.iWidget < 0 || !FocUi::At((unsigned int)s.iWidget).bVisible)
        {
            continue;
        }
        const int* const r = FocUi::At((unsigned int)s.iWidget).aiRect;
        if (s.kBlank.bLoaded)
        {
            DrawQuad(kScreen, skArt.pTexture, s.kBlank.afUv, (float)r[0], (float)r[1], (float)r[2], (float)r[3], 0xFFFFFFFFu);
        }
        const float fInset = kInset * sc;
        if (s.kIcon.bLoaded)
        {
            DrawQuad(kScreen, skArt.pTexture, s.kIcon.afUv, (float)r[0] + fInset, (float)r[1] + fInset,
                     (float)r[2] - 2.0f * fInset, (float)r[3] - 2.0f * fInset,
                     GalacticMaterial::Color(1.0f, 1.0f, 1.0f, 0.9f));
        }
        const float fLeft = 1.0f - s.fProgress;
        if (s.kBuild.bLoaded && fLeft > 0.0f)
        {
            const float fCentre = (float)r[0] + (float)r[2] * 0.5f;
            float afUv[4] = { s.kBuild.afUv[0], s.kBuild.afUv[1], s.kBuild.afUv[2], s.kBuild.afUv[3] };
            afUv[3] = afUv[1] + (afUv[3] - afUv[1]) * fLeft;
            DrawQuad(kScreen, skArt.pTexture, afUv, fCentre - kDial * 0.5f * sc, (float)r[1] + fInset, kDial * sc,
                     kDial * fLeft * sc, GalacticMaterial::Color(1.0f, 1.0f, 1.0f, 0.75f));
        }
    }
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        if (saSlots[i].iWidget >= 0 && FocUi::At((unsigned int)saSlots[i].iWidget).bVisible)
        {
            DrawLabel(kScreen, saSlots[i].kText, saSlots[i].kStyle, saSlots[i].iWidget);
        }
    }
    for (unsigned int i = 0; i < kStrips; ++i)
    {
        if (saStrips[i].iWidget >= 0 && FocUi::At((unsigned int)saStrips[i].iWidget).bVisible)
        {
            DrawLabel(kScreen, saStrips[i].kText, saStrips[i].kStyle, saStrips[i].iWidget);
        }
    }
}

void FocUiTray::Release()
{
    delete spText;
    spText = 0;
    FocUiStyle::FreeArt(&skArt);
    sbBuilt = false;
    suSlots = 0;
    suTextWidth = suTextHeight = 0;
}
