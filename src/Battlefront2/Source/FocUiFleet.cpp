#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "FocUi.h"
#include "FocUiStyle.h"
#include "GalacticCamera.h"
#include "GalacticFleetView.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticText.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocMtd.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using GalacticMaterial::PrimVertex;
using FocUiStyle::Icon;
using FocUiStyle::Style;

const char kComponent[] = "i_main_organize";
const char kFallback[] = "i_galactic_organize.alo";
const unsigned int kPanels = 3;
const unsigned int kMaxCells = 64;
const unsigned int kMaxCellObjects = 64;
const unsigned int kMaxText = 64;
const unsigned int kMaxPads = 10;
const float kBig = 52.0f;
const float kShift = 22.0f;
const FocDatabase::Object kNone = FocDatabase::kNone;

struct Text
{
    wchar_t acText[kMaxText];
    unsigned int uLength;
    bool bLabel;
    GalacticText::Label kLabel;
};

struct Group
{
    FocDatabase::Object uType;
    unsigned int uCount;
    unsigned int auObjects[kMaxCellObjects];
    unsigned int uObjects;
    int iFleet;
};

struct Cell
{
    int iWidget;
    char acName[16];
    int iRow;
    int iCol;
    bool bPathfinder;
    float afRect[4];
    float afOrigin[2];
    float afIconOffset[2];
    Style kStyle;
    Icon kBlank;
    int iGroup;
    int iAnchor;
    Icon kIcon;
    float fIconScale;
    bool bWide;
    bool bTall;
    Text kText;
};

struct Frame
{
    int iWidget;
    PrimVertex* pGui;
    PrimVertex* pScreen;
    unsigned int uTriangles;
    RedTexture* pTexture;
    float afTint[4];
};

struct Panel
{
    int iCard;
    int iCaption;
    int iIcon;
    float afCaption[2];
    float afIcon[2];
    Style kCaptionStyle;
    Text kCaption;
    Icon kStealth;
    Icon kRaid;
    bool bStealth;
    bool bRaid;
    Frame kFrame;
    Cell aCells[kMaxCells];
    unsigned int uCells;
    Group aGroups[kMaxCells];
    unsigned int uGroups;
    unsigned int auFleets[GalacticFleetView::kMaxIconFleets];
    unsigned int uFleets;
    int iOwner;
};

struct Saved
{
    unsigned int uSerial;
    int iCell;
};

Panel saPanels[kPanels];
int siRoot = -1;
bool sbBuilt;
bool sbShown;
bool sbDirty;
float sfAlpha;
int siPlanet = -1;
RedTexture* spText;
FocUiStyle::Art skArt;
char sacPrefix[32];
unsigned int suDrawWidth;
unsigned int suDrawHeight;
unsigned int suTextWidth;
unsigned int suTextHeight;
Saved saSaved[GalacticSim::kMaxObjects];
char sacLogged[2048];

struct Pad
{
    int iWidget;
    char acName[16];
    float afRect[4];
    float afOrigin[2];
    int iObject;
    Icon kIcon;
    bool bWide;
    bool bTall;
};

Pad saPads[kMaxPads];
unsigned int suPads;
bool sbPadSource;

struct Sale
{
    int iWidget;
    int iObject;
    unsigned int uSerial;
    float afAt[2];
    float afRect[4];
    Icon kButton;
    Icon kDisabled;
    Style kStyle;
    Text kText;
};

Sale skSale = { -1, -1 };

void ToScreen(const float afGui[2], float afOut[2])
{
    const float s = FocUi::PanelScale();
    afOut[0] = (float)suDrawWidth * 0.5f + 0.5f * s + afGui[0] * s;
    afOut[1] = (float)suDrawHeight * 0.5f - 0.5f * s - afGui[1] * s;
}

bool HasIcon(const char* pcName, float afSize[2])
{
    if (!skArt.bAtlas || !pcName[0])
    {
        return false;
    }
    const FocMtd::Entry* const p = FocMtd::Find(skArt.kAtlas, pcName);
    if (p && afSize)
    {
        afSize[0] = (float)p->uWidth;
        afSize[1] = (float)p->uHeight;
    }
    return p != 0;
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
            acMember[0] ? FocDatabase::Find(FocDatabase::GameObjects, acMember) : kNone;
        if (uMember != kNone)
        {
            FocNumbers::Trim(FocDatabase::Get(uMember, "Icon_Name"), acOut, uSize);
        }
    }
}

bool BigRect(FocDatabase::Object uType, float afSize[2])
{
    char acIcon[96];
    TypeIcon(uType, acIcon, sizeof(acIcon));
    char acName[160];
    _snprintf(acName, sizeof(acName), "%sbig_%s", sacPrefix, acIcon);
    acName[sizeof(acName) - 1] = 0;
    if (acIcon[0] && HasIcon(acName, afSize))
    {
        return true;
    }
    _snprintf(acName, sizeof(acName), "big_%s", acIcon);
    acName[sizeof(acName) - 1] = 0;
    return acIcon[0] && HasIcon(acName, afSize);
}

void OverviewIcon(FocDatabase::Object uType, char* acOut, size_t uSize)
{
    if (uType == kNone)
    {
        strncpy(acOut, "i_button_unknown.tga", uSize - 1);
        acOut[uSize - 1] = 0;
        return;
    }
    char acIcon[96];
    TypeIcon(uType, acIcon, sizeof(acIcon));
    const char* const apcForms[4] = { "%sbig_%s", "big_%s", "%s%s", "%s" };
    for (unsigned int i = 0; i < 4 && acIcon[0]; ++i)
    {
        if (i == 0 || i == 2)
        {
            _snprintf(acOut, uSize, apcForms[i], sacPrefix, acIcon);
        }
        else
        {
            _snprintf(acOut, uSize, apcForms[i], acIcon);
        }
        acOut[uSize - 1] = 0;
        if (HasIcon(acOut, 0))
        {
            return;
        }
    }
    strncpy(acOut, "i_button_temporary.tga", uSize - 1);
    acOut[uSize - 1] = 0;
}

void SetText(Text* pText, const wchar_t* pcText)
{
    if (wcscmp(pText->acText, pcText) != 0)
    {
        wcsncpy(pText->acText, pcText, kMaxText - 1);
        pText->acText[kMaxText - 1] = 0;
        pText->uLength = (unsigned int)wcslen(pText->acText);
        sbDirty = true;
    }
}

int PanelOf(const char* pcName)
{
    const char c = pcName[1];
    return (pcName[0] == 'q' || pcName[0] == 'Q') && c >= '1' && c <= '3' && pcName[2] == '_' ? c - '1' : -1;
}

bool IsCellName(const char* pcName)
{
    if (PanelOf(pcName) < 0 || strlen(pcName) != 7)
    {
        return false;
    }
    for (unsigned int i = 3; i < 7; ++i)
    {
        if (pcName[i] < '0' || pcName[i] > '9')
        {
            return false;
        }
    }
    return true;
}

int CompareCells(const void* pA, const void* pB)
{
    return _stricmp(((const Cell*)pA)->acName, ((const Cell*)pB)->acName);
}

int Find(const Panel& p, int iRow, int iCol)
{
    for (unsigned int i = 0; i < p.uCells; ++i)
    {
        if (p.aCells[i].iRow == iRow && p.aCells[i].iCol == iCol)
        {
            return (int)i;
        }
    }
    return -1;
}

struct Slot
{
    int iGroup;
    int iAnchor;
    bool bTaken;
};

bool Place(const Panel& p, Slot* pSlots, unsigned int uGroup, int i, bool bCompact)
{
    if (i < 0 || (unsigned int)i >= p.uCells)
    {
        return false;
    }
    float afBig[2] = { 0.0f, 0.0f };
    const bool bBig = !bCompact && BigRect(p.aGroups[uGroup].uType, afBig);
    const bool bWide = bBig && afBig[0] >= kBig;
    const bool bTall = bBig && afBig[1] >= kBig;
    const Cell& c = p.aCells[i];
    int aiNeed[4] = { i, -2, -2, -2 };
    if (bWide)
    {
        aiNeed[1] = Find(p, c.iRow, c.iCol + 1);
    }
    if (bTall)
    {
        aiNeed[2] = Find(p, c.iRow + 1, c.iCol);
    }
    if (bWide && bTall)
    {
        aiNeed[3] = Find(p, c.iRow + 1, c.iCol + 1);
    }
    for (unsigned int n = 0; n < 4; ++n)
    {
        if (aiNeed[n] == -1 || (aiNeed[n] >= 0 && pSlots[aiNeed[n]].bTaken))
        {
            return false;
        }
    }
    for (unsigned int n = 1; n < 4; ++n)
    {
        if (aiNeed[n] >= 0)
        {
            pSlots[aiNeed[n]].bTaken = true;
            pSlots[aiNeed[n]].iAnchor = i;
        }
    }
    pSlots[i].bTaken = true;
    pSlots[i].iGroup = (int)uGroup;
    pSlots[i].iAnchor = -1;
    return true;
}

int SavedIndex(const Group& g)
{
    for (unsigned int m = 0; m < g.uObjects; ++m)
    {
        const unsigned int u = g.auObjects[m];
        if (saSaved[u].iCell >= 0 && saSaved[u].uSerial == GalacticSim::ObjectAt(u).uSerial)
        {
            return saSaved[u].iCell;
        }
    }
    return -1;
}

void ResetSlots(const Panel& p, Slot* pSlots)
{
    for (unsigned int i = 0; i < p.uCells; ++i)
    {
        pSlots[i].iGroup = -1;
        pSlots[i].iAnchor = -1;
        pSlots[i].bTaken = p.aCells[i].bPathfinder;
    }
}

bool Attempt(const Panel& p, Slot* pSlots, bool bCompact, bool bPreserve)
{
    ResetSlots(p, pSlots);
    bool abPlaced[kMaxCells];
    for (unsigned int g = 0; g < p.uGroups; ++g)
    {
        abPlaced[g] = bPreserve && Place(p, pSlots, g, SavedIndex(p.aGroups[g]), bCompact);
    }
    for (unsigned int g = 0; g < p.uGroups; ++g)
    {
        bool bDone = abPlaced[g];
        for (unsigned int i = 0; i < p.uCells && !bDone; ++i)
        {
            bDone = Place(p, pSlots, g, (int)i, bCompact);
        }
        if (!bDone)
        {
            return false;
        }
    }
    return true;
}

bool Pack(const Panel& p, Slot* pSlots)
{
    if (Attempt(p, pSlots, false, true) || Attempt(p, pSlots, false, false))
    {
        return false;
    }
    if (Attempt(p, pSlots, true, false))
    {
        return true;
    }
    ResetSlots(p, pSlots);
    unsigned int uCell = 0;
    for (unsigned int g = 0; g < p.uGroups; ++g)
    {
        while (uCell < p.uCells && pSlots[uCell].bTaken)
        {
            ++uCell;
        }
        if (uCell >= p.uCells)
        {
            LOG(LogEaw, Warning, "focui fleet: %u of %u groups did not fit the %u cells", p.uGroups - g, p.uGroups,
                p.uCells);
            break;
        }
        pSlots[uCell].bTaken = true;
        pSlots[uCell].iGroup = (int)g;
    }
    return true;
}

FocDatabase::Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players()
               ? GalacticSim::Player((unsigned int)iPlayer).uFaction
               : kNone;
}

bool Friendly(int iPlayer, int iViewer)
{
    return iPlayer >= 0 && GalacticTypes::Allied(FactionOf(iPlayer), FactionOf(iViewer));
}

void Collect(Panel& p, unsigned int uPlanet, int iLocal)
{
    p.uGroups = 0;
    bool bKnown = p.iOwner < 0 || Friendly(p.iOwner, iLocal);
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    bKnown = bKnown || Friendly(kPlanet.iControlPlayer >= 0 ? kPlanet.iControlPlayer : kPlanet.iOwner, iLocal);
    bool bFull = false;
    for (unsigned int f = 0; f < p.uFleets && !bFull; ++f)
    {
        for (unsigned int u = GalacticFleets::First(p.auFleets[f]); u < GalacticSim::Objects() && !bFull;
             u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& k = GalacticSim::ObjectAt(u);
            if (!k.bAlive)
            {
                continue;
            }
            const FocDatabase::Object uType = k.uCarries != kNone ? k.uCarries : k.uType;
            unsigned int g = 0;
            while (g < p.uGroups && p.aGroups[g].uType != uType)
            {
                ++g;
            }
            if (g == p.uGroups)
            {
                if (p.uGroups >= p.uCells)
                {
                    bFull = true;
                    LOG(LogEaw, Warning, "focui fleet: panel type limit %u reached, the rest of the fleet is cut",
                        p.uCells);
                    continue;
                }
                Group& kNew = p.aGroups[p.uGroups++];
                kNew.uType = uType;
                kNew.uCount = 0;
                kNew.uObjects = 0;
                kNew.iFleet = (int)p.auFleets[f];
            }
            Group& kGroup = p.aGroups[g];
            ++kGroup.uCount;
            if (kGroup.uObjects < kMaxCellObjects)
            {
                kGroup.auObjects[kGroup.uObjects++] = u;
            }
        }
    }
    if (bKnown || !p.uGroups)
    {
        return;
    }
    int iBest = -1;
    float fBest = 0.0f;
    unsigned int uBestObject = 0;
    for (unsigned int g = 0; g < p.uGroups; ++g)
    {
        const float fPower = FocDatabase::GetFloat(p.aGroups[g].uType, "AI_Combat_Power", 0.0f);
        if (iBest < 0 || fPower > fBest)
        {
            iBest = (int)g;
            fBest = fPower;
            uBestObject = p.aGroups[g].auObjects[0];
        }
    }
    Group kStrongest = p.aGroups[iBest];
    kStrongest.uCount = 1;
    kStrongest.uObjects = 1;
    kStrongest.auObjects[0] = uBestObject;
    p.aGroups[0] = kStrongest;
    p.uGroups = 1;
}

void AppendText(char* acOut, size_t uSize, size_t* puUsed, const char* pcFormat, const char* pcText, unsigned int uValue)
{
    if (*puUsed >= uSize)
    {
        return;
    }
    const int iWrote = pcText ? _snprintf(acOut + *puUsed, uSize - *puUsed, pcFormat, pcText, uValue)
                              : _snprintf(acOut + *puUsed, uSize - *puUsed, pcFormat, uValue);
    if (iWrote < 0 || (size_t)iWrote >= uSize - *puUsed)
    {
        acOut[*puUsed] = 0;
        *puUsed = uSize;
        return;
    }
    *puUsed += (size_t)iWrote;
}

void GroupText(const Group& g, char* acOut, size_t uSize)
{
    acOut[0] = 0;
    size_t uUsed = 0;
    AppendText(acOut, uSize, &uUsed, "%s:%u", FocDatabase::Name(g.uType), g.uCount);
}

void ObjectText(const Group& g, char* acOut, size_t uSize)
{
    acOut[0] = 0;
    size_t uUsed = 0;
    for (unsigned int m = 0; m < g.uObjects; ++m)
    {
        AppendText(acOut, uSize, &uUsed, m ? ",%u" : "%u", 0, GalacticSim::ObjectAt(g.auObjects[m]).uSerial);
    }
}

void FillPanel(Panel& p, unsigned int uIndex, unsigned int uPlanet, int iLocal, char* acLog, size_t uLogSize,
               size_t* puLog)
{
    Collect(p, uPlanet, iLocal);
    Slot aSlots[kMaxCells];
    const bool bCompact = Pack(p, aSlots);
    for (unsigned int i = 0; i < p.uCells; ++i)
    {
        if (aSlots[i].iGroup >= 0)
        {
            const Group& g = p.aGroups[aSlots[i].iGroup];
            for (unsigned int m = 0; m < g.uObjects; ++m)
            {
                saSaved[g.auObjects[m]].uSerial = GalacticSim::ObjectAt(g.auObjects[m]).uSerial;
                saSaved[g.auObjects[m]].iCell = (int)i;
            }
        }
    }
    char acFleets[48];
    size_t uFleetsUsed = 0;
    unsigned int uSlots = 0;
    acFleets[0] = 0;
    for (unsigned int f = 0; f < p.uFleets; ++f)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(p.auFleets[f]);
        uSlots |= 1u << (kFleet.uSlot < GalacticFleets::kSlots ? kFleet.uSlot : 0);
        AppendText(acFleets, sizeof(acFleets), &uFleetsUsed, f ? ",%u" : "%u", 0, kFleet.uSerial);
    }
    char acGroups[160];
    size_t uGroupsUsed = 0;
    acGroups[0] = 0;
    for (unsigned int g = 0; g < p.uGroups; ++g)
    {
        AppendText(acGroups, sizeof(acGroups), &uGroupsUsed, g ? ",%s:%u" : "%s:%u",
                   FocDatabase::Name(p.aGroups[g].uType), p.aGroups[g].uCount);
    }
    const int iSerial = p.uFleets ? (int)GalacticFleets::At(p.auFleets[0]).uSerial : -1;
    FocUi::SetRecord(p.iCard, iSerial, p.iOwner, uSlots, acFleets, acGroups);
    FocUi::SetObjects(p.iCard, "");
    p.bStealth = p.uFleets > 0;
    for (unsigned int f = 0; f < p.uFleets; ++f)
    {
        p.bStealth = p.bStealth && GalacticPaths::AllStealth(p.auFleets[f]);
    }
    p.bRaid = !p.bStealth && p.uFleets > 0;
    for (unsigned int f = 0; f < p.uFleets; ++f)
    {
        p.bRaid = p.bRaid && GalacticFleets::IsRaidForce(p.auFleets[f]);
    }
    const Icon* const pShown = p.bStealth && p.kStealth.bLoaded ? &p.kStealth : p.bRaid && p.kRaid.bLoaded ? &p.kRaid : 0;
    if (pShown)
    {
        const float afRect[4] = { p.afIcon[0] - pShown->afSize[0] * 0.5f, p.afIcon[1] - pShown->afSize[1] * 0.5f,
                                  pShown->afSize[0], pShown->afSize[1] };
        FocUi::SetGuiRect(p.iIcon, afRect, p.afIcon);
    }
    FocUi::SetVisible(p.iIcon, pShown != 0);
    AppendText(acLog, uLogSize, puLog, " [panel %u", 0, uIndex + 1);
    AppendText(acLog, uLogSize, puLog, " fleets %s", acFleets[0] ? acFleets : "-", 0);
    AppendText(acLog, uLogSize, puLog, " owner %u", 0, (unsigned int)(p.iOwner + 1));
    AppendText(acLog, uLogSize, puLog, "%s", bCompact ? " compact" : "", 0);
    AppendText(acLog, uLogSize, puLog, "%s", p.bStealth ? " stealth" : p.bRaid ? " raid" : "", 0);
    for (unsigned int i = 0; i < p.uCells; ++i)
    {
        Cell& c = p.aCells[i];
        const int iSource = aSlots[i].iGroup >= 0 ? (int)i : aSlots[i].iAnchor;
        c.iGroup = iSource >= 0 ? aSlots[iSource].iGroup : -1;
        c.iAnchor = aSlots[i].iGroup >= 0 ? -1 : aSlots[i].iAnchor;
        c.kIcon.bLoaded = false;
        c.bWide = c.bTall = false;
        c.fIconScale = 1.0f;
        wchar_t acCount[16] = L"";
        if (c.iGroup >= 0 && c.iAnchor < 0)
        {
            const Group& g = p.aGroups[c.iGroup];
            char acIcon[160];
            OverviewIcon(g.uType, acIcon, sizeof(acIcon));
            FocUiStyle::LoadArtIcon(skArt, acIcon, &c.kIcon);
            const bool bBig = c.kIcon.bLoaded;
            c.fIconScale = bCompact && bBig && c.kIcon.afSize[0] >= kBig ? 0.5f : 1.0f;
            c.bWide = !bCompact && bBig && c.kIcon.afSize[0] >= kBig;
            c.bTall = !bCompact && bBig && c.kIcon.afSize[1] >= kBig;
            if (g.uCount > 1)
            {
                _snwprintf(acCount, 16, L"x%u", g.uCount);
                acCount[15] = 0;
            }
            AppendText(acLog, uLogSize, puLog, " %s", c.acName, 0);
            AppendText(acLog, uLogSize, puLog, "=%s", FocDatabase::Name(g.uType), 0);
            AppendText(acLog, uLogSize, puLog, ":%u", 0, g.uCount);
            AppendText(acLog, uLogSize, puLog, "%s", c.bWide && c.bTall ? "(2x2)" : c.bWide ? "(2x1)" : c.bTall ? "(1x2)" : "", 0);
        }
        SetText(&c.kText, acCount);
        if (c.iGroup >= 0)
        {
            const Group& g = p.aGroups[c.iGroup];
            const GalacticFleets::Fleet& kHome = GalacticFleets::At((unsigned int)g.iFleet);
            char acHome[16];
            _snprintf(acHome, sizeof(acHome), "%u", kHome.uSerial);
            acHome[sizeof(acHome) - 1] = 0;
            char acGroup[160];
            char acObjects[160];
            GroupText(g, acGroup, sizeof(acGroup));
            ObjectText(g, acObjects, sizeof(acObjects));
            FocUi::SetRecord(c.iWidget, (int)kHome.uSerial, kHome.iOwner,
                             1u << (kHome.uSlot < GalacticFleets::kSlots ? kHome.uSlot : 0), acHome, acGroup);
            FocUi::SetObjects(c.iWidget, acObjects);
        }
        else
        {
            FocUi::SetRecord(c.iWidget, -1, -1, 0, "", "");
            FocUi::SetObjects(c.iWidget, "");
        }
        FocUi::SetVisible(c.iWidget, c.iGroup >= 0 || c.bPathfinder);
    }
    AppendText(acLog, uLogSize, puLog, "]", 0, 0);
}

void CloseSale();

void HideAll()
{
    FocUi::SetVisible(siRoot, false);
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        Panel& p = saPanels[n];
        FocUi::SetVisible(p.iCard, false);
        FocUi::SetVisible(p.iCaption, false);
        FocUi::SetVisible(p.iIcon, false);
        FocUi::SetVisible(p.kFrame.iWidget, false);
        for (unsigned int i = 0; i < p.uCells; ++i)
        {
            FocUi::SetVisible(p.aCells[i].iWidget, false);
        }
    }
    for (unsigned int i = 0; i < suPads; ++i)
    {
        FocUi::SetVisible(saPads[i].iWidget, false);
    }
    CloseSale();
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
    const float s = FocUi::PanelScale();
    const unsigned int uText = GalacticText::TextHeight(uWidth, uHeight);
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        Panel& p = saPanels[n];
        const float afBlack[3] = { p.kCaptionStyle.afColor[0], p.kCaptionStyle.afColor[1],
                                   p.kCaptionStyle.afColor[2] };
        p.kCaption.bLabel = FocUiStyle::AddTextAt(p.kCaption.acText, p.kCaption.uLength, p.kCaptionStyle, afBlack, s,
                                                  uText, &p.kCaption.kLabel);
        for (unsigned int i = 0; i < p.uCells; ++i)
        {
            Cell& c = p.aCells[i];
            const float afInk[3] = { c.kStyle.afColor[0], c.kStyle.afColor[1], c.kStyle.afColor[2] };
            c.kText.bLabel = FocUiStyle::AddTextAt(c.kText.acText, c.kText.uLength, c.kStyle, afInk, s, uText,
                                                   &c.kText.kLabel);
        }
    }
    if (skSale.iObject >= 0)
    {
        const float afInk[3] = { skSale.kStyle.afColor[0], skSale.kStyle.afColor[1], skSale.kStyle.afColor[2] };
        skSale.kText.bLabel = FocUiStyle::AddTextAt(skSale.kText.acText, skSale.kText.uLength, skSale.kStyle, afInk, s,
                                                    uText, &skSale.kText.kLabel);
    }
    else
    {
        skSale.kText.bLabel = false;
    }
    spText = GalacticText::End();
}

void DrawQuad(const GalacticMath::Matrix& kScreen, RedTexture* pTexture, const float afUv[4], float fX, float fY,
              float fW, float fH, float fAlpha)
{
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, afUv,
                                GalacticMaterial::Color(1.0f, 1.0f, 1.0f, fAlpha), akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, pTexture, akQuad, 2);
}

void DrawIcon(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afGui[2], float fScale)
{
    if (!kIcon.bLoaded || !skArt.pTexture)
    {
        return;
    }
    const float s = FocUi::PanelScale();
    float afAt[2];
    ToScreen(afGui, afAt);
    const float fW = kIcon.afSize[0] * fScale * s;
    const float fH = kIcon.afSize[1] * fScale * s;
    DrawQuad(kScreen, skArt.pTexture, kIcon.afUv, afAt[0] - fW * 0.5f, afAt[1] - fH * 0.5f, fW, fH, sfAlpha);
}

void DrawLabel(const GalacticMath::Matrix& kScreen, const Text& t, const Style& k, const float afGui[2])
{
    if (!t.bLabel || !spText)
    {
        return;
    }
    const float fAtlas = (float)GalacticText::kAtlasSize;
    const float fW = (float)t.kLabel.uWidth * k.fScale;
    const float fH = (float)t.kLabel.uHeight * k.fScale;
    const float afPoint[2] = { afGui[0] + k.afOffset[0], afGui[1] + k.afOffset[1] };
    float afAt[2];
    ToScreen(afPoint, afAt);
    float fX = afAt[0] - (k.iAlign == 1 ? 0.0f : k.iAlign == 2 ? fW : fW * 0.5f);
    const float fY = afAt[1] - fH * 0.5f;
    const float afUv[4] = { t.kLabel.uX / fAtlas, t.kLabel.uY / fAtlas, (t.kLabel.uX + t.kLabel.uWidth) / fAtlas,
                            (t.kLabel.uY + t.kLabel.uHeight) / fAtlas };
    DrawQuad(kScreen, spText, afUv, fX, fY, fW, fH, sfAlpha);
}

void DrawFrame(const GalacticMath::Matrix& kScreen, const Frame& f)
{
    if (!f.pGui || !f.pScreen || !f.pTexture)
    {
        return;
    }
    const float fHalf = RedRenderer::pcHalfPixel();
    const float s = FocUi::PanelScale();
    const float afZero[2] = { 0.0f, 0.0f };
    float afAt[2];
    ToScreen(afZero, afAt);
    const unsigned int uColor = GalacticMaterial::Color(fminf(f.afTint[0], 1.0f), fminf(f.afTint[1], 1.0f),
                                                        fminf(f.afTint[2], 1.0f), fminf(f.afTint[3], 1.0f) * sfAlpha);
    for (unsigned int v = 0; v < f.uTriangles * 3; ++v)
    {
        f.pScreen[v] = f.pGui[v];
        f.pScreen[v].afPos[0] = afAt[0] + f.pGui[v].afPos[0] * s - fHalf;
        f.pScreen[v].afPos[1] = afAt[1] - f.pGui[v].afPos[1] * s - fHalf;
        f.pScreen[v].afPos[2] = 0.0f;
        f.pScreen[v].uColor = uColor;
    }
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, f.pTexture, f.pScreen,
                                f.uTriangles);
}

unsigned int Localized(const char* pcKey, wchar_t* acOut, unsigned int uMax)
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

unsigned int TypeLabel(FocDatabase::Object uType, wchar_t* acOut, unsigned int uMax)
{
    char acId[96];
    FocNumbers::Trim(FocDatabase::Get(uType, "Text_ID"), acId, sizeof(acId));
    unsigned int u = acId[0] ? Localized(acId, acOut, uMax) : 0;
    const char* const pc = FocDatabase::Name(uType);
    for (; !u && pc && pc[u] && u + 1 < uMax; ++u)
    {
        acOut[u] = (wchar_t)(unsigned char)pc[u];
        acOut[u + 1] = 0;
    }
    return u;
}

bool IsPadName(const char* pcName)
{
    return strlen(pcName) == 6 && _strnicmp(pcName, "Pad_", 4) == 0 && pcName[4] >= '0' && pcName[4] <= '9' &&
           pcName[5] >= '0' && pcName[5] <= '9';
}

int ComparePads(const void* pA, const void* pB)
{
    return _stricmp(((const Pad*)pA)->acName, ((const Pad*)pB)->acName);
}

void FillPads(unsigned int uPlanet, int iLocal)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const bool bOpen =
        !kPlanet.bDestroyed && FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true);
    const bool bKnown = Friendly(kPlanet.iOwner, iLocal);
    sbPadSource = kPlanet.iOwner == iLocal;
    unsigned int uPad = 0;
    for (unsigned int u = 0; u < GalacticSim::Objects() && uPad < suPads; ++u)
    {
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt(u);
        if (!k.bAlive || k.uKind != FocCampaign::kForceGarrison || k.uPlanet != uPlanet)
        {
            continue;
        }
        if (bKnown ? (k.iOwner == kPlanet.iOwner || Friendly(k.iOwner, kPlanet.iOwner)) : k.iOwner == iLocal)
        {
            saPads[uPad++].iObject = (int)u;
        }
    }
    for (unsigned int i = uPad; i < suPads; ++i)
    {
        saPads[i].iObject = -1;
    }
    for (unsigned int i = 0; i < suPads; ++i)
    {
        Pad& d = saPads[i];
        d.kIcon.bLoaded = false;
        d.bWide = d.bTall = false;
        if (d.iObject < 0)
        {
            FocUi::SetRecord(d.iWidget, -1, -1, 0, "", "");
            FocUi::SetObjects(d.iWidget, "");
            FocUi::SetVisible(d.iWidget, bOpen);
            continue;
        }
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt((unsigned int)d.iObject);
        char acIcon[160];
        OverviewIcon(k.uType, acIcon, sizeof(acIcon));
        FocUiStyle::LoadArtIcon(skArt, acIcon, &d.kIcon);
        d.bWide = d.kIcon.bLoaded && d.kIcon.afSize[0] >= kBig;
        d.bTall = d.kIcon.bLoaded && d.kIcon.afSize[1] >= kBig;
        char acGroup[128];
        char acSerial[16];
        _snprintf(acGroup, sizeof(acGroup), "%s:1", FocDatabase::Name(k.uType));
        acGroup[sizeof(acGroup) - 1] = 0;
        _snprintf(acSerial, sizeof(acSerial), "%u", k.uSerial);
        acSerial[sizeof(acSerial) - 1] = 0;
        FocUi::SetRecord(d.iWidget, -1, k.iOwner, 0, "", acGroup);
        FocUi::SetObjects(d.iWidget, acSerial);
        FocUi::SetVisible(d.iWidget, true);
    }
}

void CloseSale()
{
    if (skSale.iObject >= 0)
    {
        LOG(LogEaw, Inform, "focui fleet: sale widget closed");
    }
    skSale.iObject = -1;
    FocUi::SetVisible(skSale.iWidget, false);
}

void BuildText(unsigned int uWidth, unsigned int uHeight);

const Icon& SaleArt()
{
    const bool bEnabled = FocUi::At((unsigned int)skSale.iWidget).bEnabled;
    return bEnabled || !skSale.kDisabled.bLoaded ? skSale.kButton : skSale.kDisabled;
}

void PlaceSale()
{
    if (skSale.iObject < 0)
    {
        return;
    }
    if (sbDirty || suDrawWidth != suTextWidth || suDrawHeight != suTextHeight)
    {
        BuildText(suDrawWidth, suDrawHeight);
    }
    const bool bLabel = skSale.kText.bLabel && spText;
    const Icon& kArt = SaleArt();
    const float fTextW = bLabel ? (float)skSale.kText.kLabel.uWidth * skSale.kStyle.fScale : 0.0f;
    const float fTextH = bLabel ? (float)skSale.kText.kLabel.uHeight * skSale.kStyle.fScale : 0.0f;
    const float fH = kArt.bLoaded ? kArt.afSize[1] * FocUi::PanelScale() : fTextH;
    skSale.afRect[0] = floorf(skSale.afAt[0] + 0.5f);
    skSale.afRect[1] = floorf(skSale.afAt[1] + 0.5f);
    skSale.afRect[2] = ceilf(fTextW);
    skSale.afRect[3] = ceilf(fH);
    FocUi::SetScreenRect(skSale.iWidget, skSale.afRect);
}

void SaleLabel()
{
    const GalacticSim::SimObject& k = GalacticSim::ObjectAt((unsigned int)skSale.iObject);
    wchar_t acSell[32];
    wchar_t acName[48];
    Localized("TEXT_BUTTON_SELL", acSell, 32);
    TypeLabel(k.uCarries != kNone ? k.uCarries : k.uType, acName, 48);
    wchar_t acText[kMaxText];
    _snwprintf(acText, kMaxText, L" %ls %ls ($ %.0f) ", acSell, acName, (double)GalacticFleets::SaleRefund((unsigned int)skSale.iObject));
    acText[kMaxText - 1] = 0;
    SetText(&skSale.kText, acText);
    FocUi::SetText(skSale.iWidget, acText);
}

void OpenSale(int iObject, float fX, float fY)
{
    const int iLocal = GalacticSim::Local();
    if (iObject < 0 || GalacticSim::ObjectAt((unsigned int)iObject).iOwner != iLocal ||
        !GalacticFleets::CanSell(iLocal, (unsigned int)iObject))
    {
        LOG(LogEaw, Inform, "focui fleet: no sale widget for object %d", iObject);
        return;
    }
    skSale.iObject = iObject;
    skSale.uSerial = GalacticSim::ObjectAt((unsigned int)iObject).uSerial;
    skSale.afAt[0] = fX;
    skSale.afAt[1] = fY;
    SaleLabel();
    sbDirty = true;
    FocUi::SetEnabled(skSale.iWidget, true);
    FocUi::SetVisible(skSale.iWidget, true);
    FocUi::SetRecord(skSale.iWidget, kNone, GalacticFleets::SaleRefund((unsigned int)iObject), 0, 0.0f, 0);
    char acSerial[16];
    _snprintf(acSerial, sizeof(acSerial), "%u", skSale.uSerial);
    acSerial[sizeof(acSerial) - 1] = 0;
    FocUi::SetObjects(skSale.iWidget, acSerial);
    PlaceSale();
    LOG(LogEaw, Inform, "focui fleet: sale widget object %d %s refund %.9g at %g %g", iObject,
        FocDatabase::Name(GalacticSim::ObjectAt((unsigned int)iObject).uType),
        (double)GalacticFleets::SaleRefund((unsigned int)iObject), fX, fY);
}

void OnSell(int, int iButton)
{
    if (iButton != 0 || skSale.iObject < 0)
    {
        return;
    }
    const int iLocal = GalacticSim::Local();
    if (GalacticFleets::CanSell(iLocal, (unsigned int)skSale.iObject))
    {
        GalacticSim::Command kCommand = {};
        kCommand.uKind = GalacticSim::kCmdSell;
        kCommand.aiArg[0] = skSale.iObject;
        kCommand.aiArg[3] = iLocal;
        LOG(LogEaw, Inform, "focui fleet: sell object %d refund %.9g", skSale.iObject,
            (double)GalacticFleets::SaleRefund((unsigned int)skSale.iObject));
        if (!GalacticSim::Push(kCommand))
        {
            LOG(LogEaw, Warning, "focui fleet: the command queue refused the sale");
        }
    }
    CloseSale();
}

void UpdateSale()
{
    if (skSale.iObject < 0)
    {
        return;
    }
    const GalacticSim::SimObject& k = GalacticSim::ObjectAt((unsigned int)skSale.iObject);
    if (!k.bAlive || k.uSerial != skSale.uSerial || k.iOwner != GalacticSim::Local())
    {
        CloseSale();
        return;
    }
    SaleLabel();
    FocUi::SetEnabled(skSale.iWidget, GalacticFleets::CanSell(GalacticSim::Local(), (unsigned int)skSale.iObject));
    PlaceSale();
}

const Cell* CellAt(int iWidget, const Panel** ppPanel)
{
    for (unsigned int n = 0; iWidget >= 0 && n < kPanels; ++n)
    {
        for (unsigned int i = 0; i < saPanels[n].uCells; ++i)
        {
            if (saPanels[n].aCells[i].iWidget == iWidget)
            {
                *ppPanel = &saPanels[n];
                return &saPanels[n].aCells[i];
            }
        }
    }
    return 0;
}

struct Press
{
    int iPanel;
    int iCell;
    unsigned int auObjects[GalacticSim::kMaxObjects];
    unsigned int auSerials[GalacticSim::kMaxObjects];
    unsigned int uObjects;
    int iFleet;
    unsigned int uFleetSerial;
    float afStart[2];
    bool bLive;
    bool bCtrl;
    int iPad;
};

Press skPress = { -1, -1, { 0 }, { 0 }, 0, -1, 0, { 0.0f, 0.0f }, false, false, -1 };

void ClearPress()
{
    skPress.iPad = -1;
    skPress.iPanel = -1;
    skPress.iCell = -1;
    skPress.uObjects = 0;
    skPress.iFleet = -1;
    skPress.uFleetSerial = 0;
    skPress.bLive = false;
}

void HoldObject(unsigned int uObject)
{
    if (skPress.uObjects < GalacticSim::kMaxObjects)
    {
        skPress.auObjects[skPress.uObjects] = uObject;
        skPress.auSerials[skPress.uObjects] = GalacticSim::ObjectAt(uObject).uSerial;
        ++skPress.uObjects;
    }
}

void HoldFleet(int iFleet)
{
    skPress.iFleet = iFleet;
    skPress.uFleetSerial = iFleet >= 0 ? GalacticFleets::At((unsigned int)iFleet).uSerial : 0;
}

bool HeldStillValid(int iLocal)
{
    if (skPress.iFleet >= 0)
    {
        const unsigned int uFleet = (unsigned int)skPress.iFleet;
        if (uFleet >= GalacticFleets::Count() || !GalacticFleets::At(uFleet).bAlive ||
            GalacticFleets::At(uFleet).uSerial != skPress.uFleetSerial || GalacticFleets::At(uFleet).iOwner != iLocal)
        {
            LOG(LogEaw, Inform, "focui fleet: drop refused, the dragged fleet %d is gone", skPress.iFleet);
            return false;
        }
    }
    unsigned int uKept = 0;
    for (unsigned int m = 0; m < skPress.uObjects; ++m)
    {
        const unsigned int u = skPress.auObjects[m];
        if (u < GalacticSim::Objects() && GalacticSim::ObjectAt(u).bAlive &&
            GalacticSim::ObjectAt(u).uSerial == skPress.auSerials[m] && GalacticSim::ObjectAt(u).iOwner == iLocal)
        {
            skPress.auObjects[uKept] = u;
            skPress.auSerials[uKept] = skPress.auSerials[m];
            ++uKept;
        }
    }
    if (uKept < skPress.uObjects)
    {
        LOG(LogEaw, Inform, "focui fleet: %u of %u dragged objects are gone", skPress.uObjects - uKept,
            skPress.uObjects);
    }
    const bool bHadObjects = skPress.uObjects > 0;
    skPress.uObjects = uKept;
    return !bHadObjects || uKept > 0;
}

bool Inside(int iWidget, float fX, float fY)
{
    if (iWidget < 0 || !FocUi::At((unsigned int)iWidget).bVisible)
    {
        return false;
    }
    const int* const r = FocUi::At((unsigned int)iWidget).aiRect;
    return (int)fX >= r[0] && (int)fY >= r[1] && (int)fX < r[0] + r[2] && (int)fY < r[1] + r[3];
}

int PanelAt(float fX, float fY)
{
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        const Panel& p = saPanels[n];
        bool bIn = Inside(p.iCard, fX, fY) || Inside(p.kFrame.iWidget, fX, fY);
        for (unsigned int i = 0; i < p.uCells && !bIn; ++i)
        {
            bIn = Inside(p.aCells[i].iWidget, fX, fY);
        }
        if (bIn)
        {
            return (int)n;
        }
    }
    return -1;
}

int PadAt(float fX, float fY)
{
    for (unsigned int i = 0; i < suPads; ++i)
    {
        if (Inside(saPads[i].iWidget, fX, fY))
        {
            return (int)i;
        }
    }
    return -1;
}

int LocalFleet(const Panel& p, int iLocal)
{
    for (unsigned int f = 0; f < p.uFleets; ++f)
    {
        if (GalacticFleets::At(p.auFleets[f]).iOwner == iLocal)
        {
            return (int)p.auFleets[f];
        }
    }
    return -1;
}

int EmptySlot(unsigned int uPanel, int iLocal)
{
    const Panel& kFirst = saPanels[0];
    const bool bForeign = kFirst.uFleets > 0 && kFirst.iOwner != iLocal;
    if (!bForeign)
    {
        return (int)uPanel;
    }
    return uPanel == 0 ? -1 : uPanel == 1 ? 1 : 0;
}

void PushFleet(unsigned int uKind, int iArg0, int iArg1, int iArg2, const char* pcWhat)
{
    GalacticSim::Command kCommand = {};
    kCommand.uKind = uKind;
    kCommand.aiArg[0] = iArg0;
    kCommand.aiArg[1] = iArg1;
    kCommand.aiArg[2] = iArg2;
    kCommand.aiArg[3] = GalacticSim::Local();
    LOG(LogEaw, Inform, "focui fleet: drop %s %d %d %d", pcWhat, iArg0, iArg1, iArg2);
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "focui fleet: the command queue refused the %s", pcWhat);
    }
}

unsigned int CardMerges(const Panel& p, int iLead, int iLocal, bool bPush)
{
    unsigned int uCount = 0;
    for (unsigned int f = 0; f < p.uFleets; ++f)
    {
        const unsigned int uFleet = p.auFleets[f];
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
        if ((int)uFleet == iLead || !kFleet.bAlive || kFleet.bOnLeg || kFleet.iOwner != iLocal || !kFleet.uMembers)
        {
            continue;
        }
        ++uCount;
        if (bPush)
        {
            PushFleet(GalacticSim::kCmdMerge, iLead, (int)uFleet, -1, "merge");
        }
    }
    return uCount;
}

bool CardRoom(unsigned int uCommands)
{
    if (uCommands <= GalacticSim::CommandRoom())
    {
        return true;
    }
    LOG(LogEaw, Warning, "focui fleet: drop refused, %u commands do not fit the %u free command entries", uCommands,
        GalacticSim::CommandRoom());
    return false;
}

void DropAt(float fX, float fY)
{
    const int iLocal = GalacticSim::Local();
    if (!HeldStillValid(iLocal))
    {
        return;
    }
    const int iPadTo = PadAt(fX, fY);
    if (skPress.iPad < 0 && iPadTo >= 0)
    {
        if (skPress.iCell >= 0)
        {
            if (!CardRoom(skPress.uObjects))
            {
                return;
            }
            for (unsigned int m = 0; m < skPress.uObjects; ++m)
            {
                PushFleet(GalacticSim::kCmdLandUnit, (int)skPress.auObjects[m], siPlanet, (int)skPress.auObjects[0],
                          "land unit");
            }
            return;
        }
        const Panel& kFrom = saPanels[skPress.iPanel];
        if (!CardRoom(CardMerges(kFrom, skPress.iFleet, iLocal, false) + 1))
        {
            return;
        }
        CardMerges(kFrom, skPress.iFleet, iLocal, true);
        PushFleet(GalacticSim::kCmdLand, skPress.iFleet, siPlanet, 0, "land");
        return;
    }
    const int iTo = PanelAt(fX, fY);
    if (skPress.iPad >= 0 && iTo < 0)
    {
        LOG(LogEaw, Inform, "focui fleet: pad drop on %s, nothing to do", iPadTo >= 0 ? "a pad" : "no card");
        return;
    }
    if (iTo < 0 || iTo == skPress.iPanel)
    {
        LOG(LogEaw, Inform, "focui fleet: drop on %s, nothing to do", iTo < 0 ? "no card" : "the same card");
        return;
    }
    const Panel& kTo = saPanels[iTo];
    const int iInto = LocalFleet(kTo, iLocal);
    const int iSlot = kTo.uFleets ? -1 : EmptySlot((unsigned int)iTo, iLocal);
    if (iInto < 0 && iSlot < 0)
    {
        LOG(LogEaw, Inform, "focui fleet: drop on card %d refused, it holds no local fleet and no free slot", iTo + 1);
        return;
    }
    if (skPress.iPad >= 0)
    {
        PushFleet(GalacticSim::kCmdEmbark, (int)skPress.auObjects[0], iInto, iInto >= 0 ? 0 : iSlot, "embark");
        return;
    }
    if (skPress.iCell < 0)
    {
        const Panel& kFrom = saPanels[skPress.iPanel];
        const int iLead = iInto >= 0 ? iInto : skPress.iFleet;
        const unsigned int uMerges = CardMerges(kFrom, iLead, iLocal, false);
        if (!CardRoom(uMerges + (iInto >= 0 ? 0 : 1)))
        {
            return;
        }
        CardMerges(kFrom, iLead, iLocal, true);
        if (iInto < 0)
        {
            PushFleet(GalacticSim::kCmdMerge, -1, skPress.iFleet, iSlot, "merge");
        }
        return;
    }
    if (skPress.uObjects > GalacticSim::CommandRoom())
    {
        LOG(LogEaw, Warning, "focui fleet: drop refused, %u transfers do not fit the %u free command entries",
            skPress.uObjects, GalacticSim::CommandRoom());
        return;
    }
    for (unsigned int m = 0; m < skPress.uObjects; ++m)
    {
        PushFleet(GalacticSim::kCmdTransfer, (int)skPress.auObjects[m], iInto, iInto >= 0 ? 0 : iSlot, "transfer");
    }
}
}

void FocUiFleet::Build()
{
    Release();
    ClearPress();
    suPads = 0;
    skSale.iObject = -1;
    skSale.iWidget = -1;
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        Panel& p = saPanels[n];
        memset(&p, 0, sizeof(p));
        p.iCard = p.iCaption = p.iIcon = p.kFrame.iWidget = -1;
        p.iOwner = -1;
    }
    for (unsigned int u = 0; u < GalacticSim::kMaxObjects; ++u)
    {
        saSaved[u].iCell = -1;
    }
    FocUiStyle::LoadArt(&skArt);
    const int iLocal = GalacticSim::Local();
    const FocDatabase::Object uFaction = FactionOf(iLocal);
    FocNumbers::Trim(uFaction != kNone ? GalacticTypes::Text(uFaction, "Alternate_Icon_Prefix") : "", sacPrefix,
                     sizeof(sacPrefix));
    char acModel[96];
    FocNumbers::Trim(FocUiStyle::Value(kComponent, "Model_Name"), acModel, sizeof(acModel));
    if (!acModel[0])
    {
        strcpy(acModel, kFallback);
    }
    char acKey[192];
    FocAlo::Model kModel;
    memset(&kModel, 0, sizeof(kModel));
    if (!FocAlo::Resolve(acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &kModel))
    {
        LOG(LogEaw, Error, "focui fleet: %s model '%s' was not loaded", kComponent, acModel);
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
        LOG(LogEaw, Error, "focui fleet: out of memory for the %u meshes of '%s'", kModel.uMeshes, acModel);
        for (unsigned int i = 0; pLayout && i < kModel.uMeshes; ++i)
        {
            EawFree(pLayout[i].pArt);
        }
        EawFree(pLayout);
        EawFree(pfBones);
        FocAlo::Free(&kModel);
        return;
    }
    float afMin[2] = { 1e30f, 1e30f };
    float afMax[2] = { -1e30f, -1e30f };
    unsigned int uDropped = 0;
    unsigned int uMeshWidgets = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        if (!IsPadName(acName) && PanelOf(acName) >= 0 && !IsCellName(acName) &&
            ((_stricmp(acName + 3, "FRAME") == 0 && pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture) ||
             _stricmp(acName + 3, "FLEET") == 0))
        {
            ++uMeshWidgets;
        }
    }
    FocUi::Reserve(uMeshWidgets);
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        if (IsPadName(acName) && suPads < kMaxPads)
        {
            Pad& d = saPads[suPads++];
            memset(&d, 0, sizeof(d));
            strncpy(d.acName, acName, sizeof(d.acName) - 1);
            memcpy(d.afRect, pLayout[i].afRect, sizeof(d.afRect));
            memcpy(d.afOrigin, pLayout[i].afOrigin, sizeof(d.afOrigin));
            d.iObject = -1;
            continue;
        }
        const int iPanel = PanelOf(acName);
        if (iPanel < 0)
        {
            continue;
        }
        Panel& p = saPanels[iPanel];
        const float* const r = pLayout[i].afRect;
        if (IsCellName(acName))
        {
            if (p.uCells >= kMaxCells)
            {
                ++uDropped;
                continue;
            }
            Cell& c = p.aCells[p.uCells++];
            strncpy(c.acName, acName, sizeof(c.acName) - 1);
            c.iRow = (acName[3] - '0') * 10 + (acName[4] - '0');
            c.iCol = (acName[5] - '0') * 10 + (acName[6] - '0');
            memcpy(c.afRect, r, sizeof(c.afRect));
            memcpy(c.afOrigin, pLayout[i].afOrigin, sizeof(c.afOrigin));
            c.iGroup = c.iAnchor = -1;
        }
        else if (_stricmp(acName + 3, "FRAME") == 0 && pLayout[i].bArt && pLayout[i].pArt && pLayout[i].pTexture)
        {
            Frame& f = p.kFrame;
            f.pScreen = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * (pLayout[i].uArtTriangles * 3 + 3));
            if (f.pScreen)
            {
                f.pGui = pLayout[i].pArt;
                f.uTriangles = pLayout[i].uArtTriangles;
                f.pTexture = pLayout[i].pTexture;
                memcpy(f.afTint, pLayout[i].afTint, sizeof(f.afTint));
                pLayout[i].pArt = 0;
                f.iWidget = FocUi::AddWidget(acName, FocUi::kPanel, r, pLayout[i].afOrigin, false, true);
                afMin[0] = fminf(afMin[0], r[0]);
                afMin[1] = fminf(afMin[1], r[1]);
                afMax[0] = fmaxf(afMax[0], r[0] + r[2]);
                afMax[1] = fmaxf(afMax[1], r[1] + r[3]);
            }
        }
        else if (_stricmp(acName + 3, "FLEET") == 0)
        {
            p.iCard = FocUi::AddWidget(acName, FocUi::kButton, r, pLayout[i].afOrigin, false, true);
        }
    }
    unsigned int uLater = suPads + 2;
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        uLater += saPanels[n].uCells;
    }
    bool abCaption[kPanels] = {};
    bool abIcon[kPanels] = {};
    for (unsigned int b = 0; b < kModel.uBones; ++b)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pBones[b].kName, acName, sizeof(acName));
        if (_strnicmp(acName, "text_fleet", 10) == 0 && acName[10] >= '1' && acName[10] <= '3' && !acName[11] &&
            !abCaption[acName[10] - '1'])
        {
            abCaption[acName[10] - '1'] = true;
            ++uLater;
        }
        else if (_strnicmp(acName, "icon_fleet0", 11) == 0 && acName[11] >= '1' && acName[11] <= '3' && !acName[12] &&
                 !abIcon[acName[11] - '1'])
        {
            abIcon[acName[11] - '1'] = true;
            ++uLater;
        }
    }
    FocUi::Reserve(uLater);
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        Panel& p = saPanels[n];
        qsort(p.aCells, p.uCells, sizeof(Cell), CompareCells);
        for (unsigned int i = 0; i < p.uCells; ++i)
        {
            Cell& c = p.aCells[i];
            c.bPathfinder = c.iRow == 0 && c.iCol == 0;
            c.iWidget = FocUi::AddWidget(c.acName, FocUi::kButton, c.afRect, c.afOrigin, false, true);
            FocUiStyle::Floats(c.acName, "Icon_Offset", c.afIconOffset, 2);
            FocUiStyle::ReadStyle(c.acName, false, &c.kStyle);
            char acBlank[96];
            c.kBlank.bLoaded = false;
            if (c.bPathfinder && FocUiStyle::ValueToken(c.acName, "Blank_Texture_Name", 0, acBlank, sizeof(acBlank)))
            {
                FocUiStyle::LoadArtIcon(skArt, acBlank, &c.kBlank);
            }
        }
    }
    qsort(saPads, suPads, sizeof(Pad), ComparePads);
    for (unsigned int i = 0; i < suPads; ++i)
    {
        saPads[i].iWidget = FocUi::AddWidget(saPads[i].acName, FocUi::kButton, saPads[i].afRect, saPads[i].afOrigin,
                                             false, true);
    }
    {
        const float afZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        skSale.iWidget = FocUi::AddWidget("g_ground_sell", FocUi::kButton, afZero, afZero, false, false);
        FocUi::SetHandler(skSale.iWidget, OnSell);
        FocUiStyle::ReadStyle("g_ground_sell", false, &skSale.kStyle);
        char acTexture[96];
        skSale.kButton.bLoaded = skSale.kDisabled.bLoaded = false;
        if (FocUiStyle::TextureName("g_ground_sell", "Icon_Texture_Name", 0, acTexture, sizeof(acTexture)))
        {
            FocUiStyle::LoadArtIcon(skArt, acTexture, &skSale.kButton);
        }
        if (FocUiStyle::TextureName("g_ground_sell", "Disabled_Texture_Name", 0, acTexture, sizeof(acTexture)))
        {
            FocUiStyle::LoadArtIcon(skArt, acTexture, &skSale.kDisabled);
        }
        skSale.iObject = -1;
        LOG(LogEaw, Inform, "focui fleet: pads %u, sale widget %d (button art %s, disabled art %s)", suPads,
            skSale.iWidget, skSale.kButton.bLoaded ? "loaded" : "missing",
            skSale.kDisabled.bLoaded ? "loaded" : "missing");
    }
    for (unsigned int b = 0; b < kModel.uBones; ++b)
    {
        char acName[48];
        FocAlo::Copy(kModel.pBones[b].kName, acName, sizeof(acName));
        const float afRect[4] = { pfBones[b * 2], pfBones[b * 2 + 1], 0.0f, 0.0f };
        if (_strnicmp(acName, "text_fleet", 10) == 0 && acName[10] >= '1' && acName[10] <= '3' && !acName[11])
        {
            Panel& p = saPanels[acName[10] - '1'];
            if (p.iCaption >= 0)
            {
                continue;
            }
            p.iCaption = FocUi::AddWidget(acName, FocUi::kText, afRect, pfBones + b * 2, false, true);
            memcpy(p.afCaption, pfBones + b * 2, sizeof(p.afCaption));
            FocUiStyle::ReadStyle(acName, false, &p.kCaptionStyle);
            char acKey[32];
            _snprintf(acKey, sizeof(acKey), "TEXT_FLEET_PANE_%c", acName[10] - 1);
            acKey[sizeof(acKey) - 1] = 0;
            unsigned int uLength = 0;
            const wchar_t* const pc = FocText::Find(acKey, &uLength);
            wchar_t acText[kMaxText];
            uLength = pc ? (uLength < kMaxText - 1 ? uLength : kMaxText - 1) : 0;
            if (uLength)
            {
                memcpy(acText, pc, uLength * sizeof(wchar_t));
            }
            acText[uLength] = 0;
            SetText(&p.kCaption, acText);
            FocUi::SetText(p.iCaption, acText);
        }
        else if (_strnicmp(acName, "icon_fleet0", 11) == 0 && acName[11] >= '1' && acName[11] <= '3' && !acName[12])
        {
            Panel& p = saPanels[acName[11] - '1'];
            if (p.iIcon >= 0)
            {
                continue;
            }
            char acStealth[96];
            p.kStealth.bLoaded = false;
            if (FocUiStyle::ValueToken(acName, "Icon_Alternate_Texture_Name", 0, acStealth, sizeof(acStealth)))
            {
                FocUiStyle::LoadArtIcon(skArt, acStealth, &p.kStealth);
            }
            char acRaid[96];
            p.kRaid.bLoaded = false;
            if (FocUiStyle::ValueToken(acName, "Icon_Alternate_Texture_Name", 1, acRaid, sizeof(acRaid)))
            {
                FocUiStyle::LoadArtIcon(skArt, acRaid, &p.kRaid);
            }
            const float afIconRect[4] = { pfBones[b * 2] - p.kStealth.afSize[0] * 0.5f,
                                          pfBones[b * 2 + 1] - p.kStealth.afSize[1] * 0.5f, p.kStealth.afSize[0],
                                          p.kStealth.afSize[1] };
            p.iIcon = FocUi::AddWidget(acName, FocUi::kIcon, p.kStealth.bLoaded ? afIconRect : afRect,
                                       pfBones + b * 2, false, true);
            memcpy(p.afIcon, pfBones + b * 2, sizeof(p.afIcon));
        }
    }
    float afBounds[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (afMin[0] <= afMax[0])
    {
        afBounds[0] = floorf(afMin[0]);
        afBounds[1] = floorf(afMin[1]);
        afBounds[2] = ceilf(afMax[0]) - afBounds[0];
        afBounds[3] = ceilf(afMax[1]) - afBounds[1];
    }
    const float afCentre[2] = { afBounds[0] + afBounds[2] * 0.5f, afBounds[1] + afBounds[3] * 0.5f };
    siRoot = FocUi::AddWidget(kComponent, FocUi::kPanel, afBounds, afCentre, false, true);
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        EawFree(pLayout[i].pArt);
    }
    EawFree(pLayout);
    EawFree(pfBones);
    const unsigned int uMeshes = kModel.uMeshes;
    const unsigned int uBones = kModel.uBones;
    FocAlo::Free(&kModel);
    suDrawWidth = RedRenderer::m_d3dpp.BackBufferWidth;
    suDrawHeight = RedRenderer::m_d3dpp.BackBufferHeight;
    FocUi::Place(suDrawWidth, suDrawHeight);
    sbBuilt = true;
    sbShown = false;
    sbDirty = true;
    siPlanet = -1;
    sacLogged[0] = 0;
    LOG(LogEaw, Inform,
        "focui fleet: %s (%s) meshes %u bones %u, cells %u %u %u (dropped %u), cards %d %d %d, captions %d %d %d, "
        "frames %d %d %d, bounds %g %g %g %g, prefix '%s'",
        kComponent, acModel, uMeshes, uBones, saPanels[0].uCells, saPanels[1].uCells, saPanels[2].uCells, uDropped,
        saPanels[0].iCard, saPanels[1].iCard, saPanels[2].iCard, saPanels[0].iCaption, saPanels[1].iCaption,
        saPanels[2].iCaption, saPanels[0].kFrame.iWidget, saPanels[1].kFrame.iWidget, saPanels[2].kFrame.iWidget,
        afBounds[0], afBounds[1], afBounds[2], afBounds[3], sacPrefix);
}

void FocUiFleet::Update()
{
    if (!sbBuilt)
    {
        return;
    }
    const int iFocus = GalacticCamera::Focus();
    const float fBlend = GalacticCamera::Blend();
    const bool bBar = FocUi::Count() > 0 && FocUi::At(0).bVisible;
    const bool bShown = GalacticSim::Running() && iFocus >= 0 && (unsigned int)iFocus < GalacticSim::Planets() &&
                        fBlend > 0.9f && bBar;
    sfAlpha = fmaxf(0.0f, fminf(1.0f, (fBlend - 0.9f) * 10.0f));
    if (bShown != sbShown || (bShown && iFocus != siPlanet))
    {
        LOG(LogEaw, Inform, "focui fleet: shell %s (focus %d, blend %.3f, command bar %s)",
            bShown ? "shown" : "hidden", iFocus, fBlend, bBar ? "on" : "off");
        sacLogged[0] = 0;
    }
    if (!bShown || iFocus != siPlanet)
    {
        ClearPress();
    }
    sbShown = bShown;
    siPlanet = bShown ? iFocus : -1;
    if (!bShown)
    {
        HideAll();
        return;
    }
    const int iLocal = GalacticSim::Local();
    const GalacticFleetView::Icon* pIcons = 0;
    const unsigned int uIcons = GalacticFleetView::Icons(&pIcons);
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        saPanels[n].uFleets = 0;
        saPanels[n].iOwner = -1;
    }
    for (unsigned int i = 0; i < uIcons; ++i)
    {
        const GalacticFleetView::Icon& k = pIcons[i];
        if (k.uPlanet != (unsigned int)iFocus || k.uIndex >= kPanels || !k.uFleets)
        {
            continue;
        }
        Panel& p = saPanels[k.uIndex];
        p.uFleets = k.uFleets < GalacticFleetView::kMaxIconFleets ? k.uFleets : GalacticFleetView::kMaxIconFleets;
        memcpy(p.auFleets, k.auFleets, p.uFleets * sizeof(p.auFleets[0]));
        p.iOwner = GalacticFleets::At(k.auFleets[0]).iOwner;
    }
    char acLog[2048];
    size_t uLog = 0;
    acLog[0] = 0;
    FocUi::SetVisible(siRoot, true);
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        Panel& p = saPanels[n];
        FocUi::SetVisible(p.iCard, true);
        FocUi::SetVisible(p.iCaption, true);
        FocUi::SetVisible(p.kFrame.iWidget, true);
        FillPanel(p, n, (unsigned int)iFocus, iLocal, acLog, sizeof(acLog), &uLog);
    }
    FillPads((unsigned int)iFocus, iLocal);
    UpdateSale();
    for (unsigned int i = 0; i < suPads; ++i)
    {
        if (saPads[i].iObject >= 0)
        {
            AppendText(acLog, sizeof(acLog), &uLog, " %s", saPads[i].acName, 0);
            AppendText(acLog, sizeof(acLog), &uLog, "=%s",
                       FocDatabase::Name(GalacticSim::ObjectAt((unsigned int)saPads[i].iObject).uType), 0);
        }
    }
    if (strcmp(acLog, sacLogged) != 0)
    {
        strcpy(sacLogged, acLog);
        LOG(LogEaw, Inform, "focui fleet: planet %s cells%s", FocDatabase::Name(GalacticSim::Planet((unsigned int)iFocus).uType),
            acLog);
    }
}

void FocUiFleet::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt || !sbShown)
    {
        return;
    }
    suDrawWidth = uWidth;
    suDrawHeight = uHeight;
    if (sbDirty || uWidth != suTextWidth || uHeight != suTextHeight)
    {
        BuildText(uWidth, uHeight);
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        DrawFrame(kScreen, saPanels[n].kFrame);
    }
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        const Panel& p = saPanels[n];
        for (unsigned int i = 0; i < p.uCells; ++i)
        {
            const Cell& c = p.aCells[i];
            const float afCentre[2] = { c.afRect[0] + c.afRect[2] * 0.5f, c.afRect[1] + c.afRect[3] * 0.5f };
            if (c.bPathfinder && c.iGroup < 0)
            {
                DrawIcon(kScreen, c.kBlank, afCentre, 1.0f);
            }
            if (c.iGroup >= 0 && c.iAnchor < 0)
            {
                const float afAt[2] = { afCentre[0] + c.afIconOffset[0] + (c.bWide ? kShift : 0.0f),
                                        afCentre[1] + c.afIconOffset[1] - (c.bTall ? kShift : 0.0f) };
                DrawIcon(kScreen, c.kIcon, afAt, c.fIconScale);
            }
        }
        if (p.bStealth)
        {
            DrawIcon(kScreen, p.kStealth, p.afIcon, 1.0f);
        }
        else if (p.bRaid)
        {
            DrawIcon(kScreen, p.kRaid, p.afIcon, 1.0f);
        }
    }
    for (unsigned int i = 0; i < suPads; ++i)
    {
        const Pad& d = saPads[i];
        if (d.iObject >= 0)
        {
            const float afAt[2] = { d.afRect[0] + d.afRect[2] * 0.5f + (d.bWide ? kShift : 0.0f),
                                    d.afRect[1] + d.afRect[3] * 0.5f - (d.bTall ? kShift : 0.0f) };
            DrawIcon(kScreen, d.kIcon, afAt, 1.0f);
        }
    }
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        const Panel& p = saPanels[n];
        DrawLabel(kScreen, p.kCaption, p.kCaptionStyle, p.afCaption);
        for (unsigned int i = 0; i < p.uCells; ++i)
        {
            const Cell& c = p.aCells[i];
            if (c.iGroup >= 0 && c.iAnchor < 0)
            {
                const float afAt[2] = { c.afOrigin[0] + (c.bWide ? kShift : 0.0f),
                                        c.afOrigin[1] - (c.bTall ? kShift : 0.0f) };
                DrawLabel(kScreen, c.kText, c.kStyle, afAt);
            }
        }
    }
    PlaceSale();
    if (skSale.iObject >= 0 && skSale.kText.bLabel && spText)
    {
        const Icon& kArt = SaleArt();
        const float fTextW = (float)skSale.kText.kLabel.uWidth * skSale.kStyle.fScale;
        const float fTextH = (float)skSale.kText.kLabel.uHeight * skSale.kStyle.fScale;
        const float* const afRect = skSale.afRect;
        if (kArt.bLoaded && skArt.pTexture)
        {
            DrawQuad(kScreen, skArt.pTexture, kArt.afUv, afRect[0], afRect[1], afRect[2], afRect[3], 1.0f);
        }
        const float fAtlas = (float)GalacticText::kAtlasSize;
        const GalacticText::Label& l = skSale.kText.kLabel;
        const float afUv[4] = { l.uX / fAtlas, l.uY / fAtlas, (l.uX + l.uWidth) / fAtlas, (l.uY + l.uHeight) / fAtlas };
        DrawQuad(kScreen, spText, afUv, afRect[0] + (afRect[2] - fTextW) * 0.5f, afRect[1] + (afRect[3] - fTextH) * 0.5f,
                 fTextW, fTextH, 1.0f);
    }
}

void FocUiFleet::Release()
{
    delete spText;
    spText = 0;
    for (unsigned int n = 0; n < kPanels; ++n)
    {
        EawFree(saPanels[n].kFrame.pGui);
        EawFree(saPanels[n].kFrame.pScreen);
        saPanels[n].kFrame.pGui = 0;
        saPanels[n].kFrame.pScreen = 0;
        saPanels[n].uCells = 0;
    }
    FocUiStyle::FreeArt(&skArt);
    ClearPress();
    sbPadSource = false;
    suPads = 0;
    skSale.iObject = -1;
    skSale.iWidget = -1;
    siRoot = -1;
    sbBuilt = false;
    sbShown = false;
    suTextWidth = suTextHeight = 0;
}

bool FocUiFleet::Shown()
{
    return sbShown;
}

int FocUiFleet::CellFleet(int iWidget)
{
    const Panel* pPanel = 0;
    const Cell* const pCell = CellAt(iWidget, &pPanel);
    return pCell && sbShown && pCell->iGroup >= 0 ? pPanel->aGroups[pCell->iGroup].iFleet : -1;
}

unsigned int FocUiFleet::CellObjects(int iWidget, unsigned int* puOut, unsigned int uMax)
{
    const Panel* pPanel = 0;
    const Cell* const pCell = CellAt(iWidget, &pPanel);
    if (!pCell || !sbShown || pCell->iGroup < 0)
    {
        return 0;
    }
    const Group& g = pPanel->aGroups[pCell->iGroup];
    const unsigned int uCount = g.uObjects < uMax ? g.uObjects : uMax;
    memcpy(puOut, g.auObjects, uCount * sizeof(unsigned int));
    return uCount;
}

bool FocUiFleet::Press(int iWidget, float fX, float fY, bool bCtrl)
{
    ClearPress();
    if (iWidget >= 0 && iWidget == skSale.iWidget)
    {
        return true;
    }
    CloseSale();
    if (!sbShown)
    {
        return false;
    }
    const int iPad = PadAt(fX, fY);
    if (iPad >= 0)
    {
        const int iObject = saPads[iPad].iObject;
        if (sbPadSource && iObject >= 0 && GalacticSim::ObjectAt((unsigned int)iObject).iOwner == GalacticSim::Local())
        {
            skPress.iPad = iPad;
            HoldObject((unsigned int)iObject);
            skPress.afStart[0] = fX;
            skPress.afStart[1] = fY;
            skPress.bCtrl = false;
        }
        return true;
    }
    const Panel* pHit = 0;
    const int iFrame = PanelAt(fX, fY);
    if (iWidget >= 0 && !CellAt(iWidget, &pHit) && (iFrame < 0 || iWidget != saPanels[iFrame].iCard))
    {
        return false;
    }
    if (iWidget < 0 && iFrame < 0)
    {
        return false;
    }
    const int iLocal = GalacticSim::Local();
    for (unsigned int n = 0; n < kPanels && skPress.iPanel < 0; ++n)
    {
        const Panel& p = saPanels[n];
        if (iWidget == p.iCard || (iWidget < 0 && (int)n == iFrame))
        {
            HoldFleet(LocalFleet(p, iLocal));
            skPress.iPanel = skPress.iFleet >= 0 ? (int)n : -1;
            break;
        }
        for (unsigned int i = 0; i < p.uCells; ++i)
        {
            const Cell& c = p.aCells[i];
            if (c.iWidget != iWidget)
            {
                continue;
            }
            const int iSource = c.iAnchor >= 0 ? c.iAnchor : (int)i;
            const int iGroup = p.aCells[iSource].iGroup;
            if (iGroup < 0 || GalacticFleets::At((unsigned int)p.aGroups[iGroup].iFleet).iOwner != iLocal)
            {
                break;
            }
            const Group& g = p.aGroups[iGroup];
            if (!bCtrl && g.uObjects)
            {
                HoldObject(g.auObjects[0]);
            }
            for (unsigned int f = 0; bCtrl && f < p.uFleets; ++f)
            {
                for (unsigned int u = GalacticFleets::First(p.auFleets[f]); u < GalacticSim::Objects();
                     u = GalacticFleets::Next(u))
                {
                    const GalacticSim::SimObject& k = GalacticSim::ObjectAt(u);
                    if (k.bAlive && k.iOwner == iLocal && (k.uCarries != kNone ? k.uCarries : k.uType) == g.uType)
                    {
                        HoldObject(u);
                    }
                }
            }
            skPress.iPanel = skPress.uObjects ? (int)n : -1;
            skPress.iCell = iSource;
            HoldFleet(g.iFleet);
            break;
        }
    }
    if (skPress.iPanel < 0)
    {
        ClearPress();
        return true;
    }
    skPress.afStart[0] = fX;
    skPress.afStart[1] = fY;
    skPress.bCtrl = bCtrl;
    return true;
}

void FocUiFleet::Drag(float fX, float fY, bool bReleased, bool bCancel)
{
    if (skPress.iPanel < 0 && skPress.iPad < 0)
    {
        return;
    }
    if (bCancel || !sbShown)
    {
        if (skPress.bLive)
        {
            LOG(LogEaw, Inform, "focui fleet: drag cancel");
        }
        ClearPress();
        return;
    }
    const float fDx = fX - skPress.afStart[0];
    const float fDy = fY - skPress.afStart[1];
    if (!skPress.bLive && fDx * fDx + fDy * fDy > 12.0f * 12.0f)
    {
        skPress.bLive = true;
        const char* const pcFrom = skPress.iPad >= 0    ? saPads[skPress.iPad].acName
                                   : skPress.iCell >= 0 ? saPanels[skPress.iPanel].aCells[skPress.iCell].acName
                                                        : FocUi::At((unsigned int)saPanels[skPress.iPanel].iCard).acName;
        LOG(LogEaw, Inform, "focui fleet: drag start %s fleet %d objects %u%s", pcFrom, skPress.iFleet,
            skPress.uObjects, skPress.bCtrl ? " (ctrl)" : "");
    }
    if (!bReleased)
    {
        return;
    }
    if (skPress.bLive)
    {
        DropAt(fX, fY);
    }
    ClearPress();
}

bool FocUiFleet::Dragging()
{
    return skPress.iPanel >= 0 || skPress.iPad >= 0;
}

void FocUiFleet::RightClick(int iWidget, float fX, float fY)
{
    CloseSale();
    if (!sbShown || iWidget < 0)
    {
        return;
    }
    for (unsigned int i = 0; i < suPads; ++i)
    {
        if (saPads[i].iWidget == iWidget)
        {
            OpenSale(saPads[i].iObject, fX, fY);
            return;
        }
    }
    const Panel* pPanel = 0;
    const Cell* const pCell = CellAt(iWidget, &pPanel);
    if (!pCell)
    {
        return;
    }
    const int iSource = pCell->iAnchor >= 0 ? pCell->iAnchor : pCell->iGroup >= 0 ? (int)(pCell - pPanel->aCells) : -1;
    const int iGroup = iSource >= 0 ? pPanel->aCells[iSource].iGroup : -1;
    OpenSale(iGroup >= 0 && pPanel->aGroups[iGroup].uObjects ? (int)pPanel->aGroups[iGroup].auObjects[0] : -1, fX, fY);
}
