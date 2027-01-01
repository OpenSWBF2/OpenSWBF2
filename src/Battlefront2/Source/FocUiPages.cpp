#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "FocUiLog.h"

#include "FocDialog.h"
#include "FocUi.h"
#include "FocUiCard.h"
#include "GalacticCamera.h"
#include "GalacticScene.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticHistory.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;

const unsigned int kSides = 3;
const unsigned int kHoverItems = 512;
const unsigned int kName = 64;
const unsigned int kRowIcons = 15;
const unsigned int kGroups = 48;
const unsigned int kSources = 64;
const unsigned int kFleetRows = FocCampaign::kMaxPlanets * 4;
const unsigned int kDimmed = 0x5A5A5AFFu;
const unsigned int kWhite = 0xFFFFFFFFu;

const char kRebelTree[] = "IDD_TECH_TREE_REBEL";
const char kRebelSpaceTree[] = "IDD_TECH_TREE_REBEL_SPACE";
const char* const kapcSummary[3] = { "IDD_SUMMARY_SCREEN_PRODUCTION", "IDD_SUMMARY_SCREEN_ECONOMY",
                                     "IDD_SUMMARY_SCREEN_FLEETS" };

char sacTree[64];
char sacSpaceTree[64];
bool sbCombinedTree;
int saiLines[kSides] = { -1, -1, -1 };
unsigned int suMetric;
int siHistory = -1;
Object sauHover[kHoverItems];
int siHoverDialog = -1;

wchar_t* Widen(const char* pc, wchar_t* pcOut, unsigned int uMax)
{
    unsigned int u = 0;
    for (; pc && pc[u] && u + 1 < uMax; ++u)
    {
        pcOut[u] = (wchar_t)(unsigned char)pc[u];
    }
    pcOut[u] = 0;
    return pcOut;
}

const wchar_t* Localized(const char* pcKey, wchar_t* pcOut, unsigned int uMax)
{
    unsigned int uLength = 0;
    const wchar_t* const pc = pcKey && pcKey[0] ? FocText::Find(pcKey, &uLength) : 0;
    unsigned int u = 0;
    for (; pc && u < uLength && u + 1 < uMax; ++u)
    {
        pcOut[u] = pc[u];
    }
    pcOut[u] = 0;
    return pcOut;
}

void DisplayName(Object uObject, wchar_t* pcOut, unsigned int uMax)
{
    char acKey[128];
    FocNumbers::Trim(uObject != kNone ? FocDatabase::Get(uObject, "Text_ID") : "", acKey, sizeof(acKey));
    Localized(acKey, pcOut, uMax);
    if (!pcOut[0])
    {
        Widen(uObject != kNone ? FocDatabase::Name(uObject) : "", pcOut, uMax);
    }
}

void Number(long long iValue, wchar_t* pcOut, unsigned int uMax)
{
    _snwprintf(pcOut, uMax, L"%lld", iValue);
    pcOut[uMax - 1] = 0;
}

unsigned int Rgba(Object uFaction)
{
    float af[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
    if (uFaction != kNone)
    {
        FocDatabase::GetFloatList(uFaction, "Color", af, 4);
    }
    unsigned int u = 0;
    for (int c = 0; c < 4; ++c)
    {
        const double d = JsMath::Trunc((double)af[c]);
        u = (u << 8) | (unsigned int)(d < 0.0 ? 0.0 : d > 255.0 ? 255.0 : d);
    }
    return u;
}

const char* Icon(Object uType, char* acOut, unsigned int uMax)
{
    FocNumbers::Trim(uType != kNone ? FocDatabase::Get(uType, "Icon_Name") : "", acOut, uMax);
    return acOut;
}

void ClearHover(int iDialog)
{
    siHoverDialog = iDialog;
    for (unsigned int i = 0; i < kHoverItems; ++i)
    {
        sauHover[i] = kNone;
    }
}

void OnHoverType(int iDialog, const char*, int iItem)
{
    if (iDialog == siHoverDialog && iItem >= 0 && (unsigned int)iItem < kHoverItems && sauHover[iItem] != kNone)
    {
        FocUiCard::Offer(FocUiCard::kDialog, (unsigned int)iItem, sauHover[iItem]);
    }
}

void Hovered(int iDialog, const char* pcId, Object uType)
{
    const FocDialog::Dialog* const p = FocDialog::At((unsigned int)iDialog);
    for (unsigned int i = 0; p && i < p->uGadgets && i < kHoverItems; ++i)
    {
        if (strcmp(FocDialog::GadgetAt(p->uFirst + i)->pcId, pcId) == 0)
        {
            sauHover[i] = uType;
            FocDialog::OnHover(iDialog, pcId, uType != kNone ? OnHoverType : 0);
            return;
        }
    }
}

bool Placeholder(const FocDialog::Gadget& g)
{
    return (g.uKind == FocDialog::kLText || g.uKind == FocDialog::kRText || g.uKind == FocDialog::kCText) &&
           (strcmp(g.pcText, "Static") == 0 || strcmp(g.pcText, "xN") == 0 || strncmp(g.pcText, "planet name", 11) == 0);
}

void ClearPage(int iDialog)
{
    const FocDialog::Dialog* const p = FocDialog::At((unsigned int)iDialog);
    for (unsigned int i = 0; p && i < p->uGadgets; ++i)
    {
        const FocDialog::Gadget& g = *FocDialog::GadgetAt(p->uFirst + i);
        if (Placeholder(g))
        {
            FocDialog::SetText(iDialog, g.pcId, L"");
        }
        else if (g.uKind == FocDialog::kCustom && strcmp(g.pcClass, "PETROGLYPH_DIALOG_IMAGE") == 0)
        {
            FocDialog::SetImage(iDialog, g.pcId, "");
            FocDialog::ImageText(iDialog, g.pcId, L"");
            FocDialog::Show(iDialog, g.pcId, false);
            FocDialog::OnHover(iDialog, g.pcId, 0);
        }
    }
}

bool Picture(int iDialog, const char* pcId, Object uType, bool bFrame, unsigned int uTint)
{
    char acIcon[128];
    Icon(uType, acIcon, sizeof(acIcon));
    FocDialog::ImageFrame(iDialog, pcId, bFrame);
    const bool bShown = acIcon[0] && FocDialog::SetImage(iDialog, pcId, acIcon);
    FocDialog::SetTint(iDialog, pcId, uTint);
    FocDialog::Show(iDialog, pcId, bShown);
    Hovered(iDialog, pcId, bShown ? uType : kNone);
    return bShown;
}

int Local()
{
    const int iLocal = GalacticSim::Local();
    return iLocal >= 0 && (unsigned int)iLocal < GalacticSim::Players() ? iLocal : -1;
}

unsigned int HistorySides(int* piOut)
{
    static const char* const kapcTags[kSides] = { "Good_Side_Name", "Evil_Side_Name", "Corrupt_Side_Name" };
    unsigned int uSides = 0;
    for (unsigned int t = 0; t < kSides; ++t)
    {
        char acSide[64];
        FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), kapcTags[t]), acSide, sizeof(acSide));
        for (unsigned int p = 0; acSide[0] && p < GalacticSim::Players() && uSides < kSides; ++p)
        {
            if (GalacticTypes::SameName(FocDatabase::Name(GalacticSim::Player(p).uFaction), acSide))
            {
                piOut[uSides++] = (int)p;
            }
        }
    }
    return uSides;
}

double SampleValue(const GalacticHistory::Sample& k)
{
    return suMetric == 0 ? (double)k.fEconomy : suMetric == 1 ? (double)k.fMilitary : (double)k.uPlanets;
}

void Corners(double dAx, double dAy, double dBx, double dBy, float* pfOut)
{
    const double dHalf = 5.0 / 1024.0;
    const double dDx = dBx - dAx;
    const double dDy = dBy - dAy;
    const double dLength = sqrt(dDx * dDx + dDy * dDy);
    const double dOx = -dDy / dLength * dHalf;
    const double dOy = dDx / dLength * dHalf;
    const double aadAt[4][2] = {
        { dAx + dOx, dAy + dOy }, { dBx + dOx, dBy + dOy }, { dBx - dOx, dBy - dOy }, { dAx - dOx, dAy - dOy }
    };
    for (unsigned int c = 0; c < 4; ++c)
    {
        pfOut[c * 2] = (float)(256.0 * aadAt[c][0]);
        pfOut[c * 2 + 1] = (float)(256.0 * (aadAt[c][1] + 0.05) / 1.1);
    }
}

void ChartText(const char* pcId, const wchar_t* pc)
{
    FocDialog::SetText(siHistory, pcId, pc);
}

void HideLines()
{
    for (unsigned int s = 0; s < kSides; ++s)
    {
        FocUi::SetVisible(saiLines[s], false);
    }
}

void DrawChart()
{
    static const char* const kapcIds[5] = { "IDC_STATIC_START", "IDC_STATIC_MIDDLE", "IDC_STATIC_END", "IDC_Y_MIN",
                                            "IDC_Y_MAX" };
    static const char* const kapcCaption[3] = { "TEXT_AXIS_ECONOMY", "TEXT_AXIS_MILITARY", "TEXT_AXIS_PLANETS" };
    int aiSides[kSides];
    const unsigned int uSides = HistorySides(aiSides);
    const double dFrames =
        JsMath::RoundHalfAway((double)GalacticSim::TheConstants().fFiscalSeconds * GalacticClock::kLogicFps);
    const unsigned int uFiscal = dFrames < 1.0 ? 1u : dFrames > 1.0e9 ? 1000000000u : (unsigned int)dFrames;
    unsigned int uObjects = 0;
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        uObjects += GalacticSim::Planet(p).bBackground ? 0 : 1;
    }
    bool bAvailable = uSides > 0;
    unsigned int uFirst = 0xFFFFFFFFu;
    unsigned int uLast = 0;
    float fEconomy = 0.0f;
    float fMilitary = 0.0f;
    unsigned int uPlanets = 0;
    for (unsigned int s = 0; s < uSides; ++s)
    {
        const unsigned int uCount = GalacticHistory::Count(aiSides[s]);
        bAvailable = bAvailable && uCount >= 2;
        for (unsigned int u = 0; u < uCount; ++u)
        {
            const GalacticHistory::Sample& k = GalacticHistory::At(aiSides[s], u);
            uFirst = k.uFrame < uFirst ? k.uFrame : uFirst;
            uLast = k.uFrame > uLast ? k.uFrame : uLast;
            fEconomy = k.fEconomy > fEconomy ? k.fEconomy : fEconomy;
            fMilitary = k.fMilitary > fMilitary ? k.fMilitary : fMilitary;
            uPlanets = k.uPlanets > uPlanets ? k.uPlanets : uPlanets;
        }
    }
    HideLines();
    FocDialog::SetImage(siHistory, "IDC_DATA_CHART_IMAGE", "");
    if (!bAvailable)
    {
        ChartText("IDC_Y_CAPTION", L"");
        for (unsigned int i = 0; i < 5; ++i)
        {
            ChartText(kapcIds[i], L"");
        }
        FocDialog::SetImagePolys(siHistory, "IDC_DATA_CHART_IMAGE", 0, 0, 0);
        FocDialog::SetImageLabels(siHistory, "IDC_DATA_CHART_IMAGE", 0, 0, 0, 0);
        LOG(LogEaw, Inform, "focui history: no chart (%u sides)", uSides);
        return;
    }
    const double dMaximum = suMetric == 0   ? (double)fEconomy
                            : suMetric == 1 ? (double)fMilitary
                                            : (double)(uPlanets > uObjects ? uPlanets : uObjects);
    const double dMax = dMaximum > 0.0 ? dMaximum : 1.0;
    const unsigned int uEnd = uLast / uFiscal + 1;
    const unsigned int uMiddle = uEnd / 2;
    wchar_t ac[kName];
    ChartText("IDC_Y_CAPTION", Localized(kapcCaption[suMetric], ac, kName));
    ChartText("IDC_STATIC_START", L"0");
    Number(uMiddle, ac, kName);
    ChartText("IDC_STATIC_MIDDLE", ac);
    Number(uEnd, ac, kName);
    ChartText("IDC_STATIC_END", ac);
    ChartText("IDC_Y_MIN", suMetric == 1 ? L"0%" : L"0");
    Number((long long)JsMath::Trunc(dMax), ac, kName);
    ChartText("IDC_Y_MAX", suMetric == 1 ? L"100%" : ac);
    FocDialog::ImageFrame(siHistory, "IDC_DATA_CHART_IMAGE", true);
    static float safCorners[(1 + kSides * GalacticHistory::kCapacity) * 8];
    static unsigned int sauRgba[1 + kSides * GalacticHistory::kCapacity];
    const float afBack[8] = { 0.0f, 0.0f, 512.0f, 0.0f, 512.0f, 256.0f, 0.0f, 256.0f };
    memcpy(safCorners, afBack, sizeof(afBack));
    sauRgba[0] = 0x000000FFu;
    unsigned int uPolys = 1;
    wchar_t aacNames[kSides][kName];
    const wchar_t* apcNames[kSides];
    float afEnds[kSides];
    unsigned int auColours[kSides];
    const double dSpan = (double)(uLast - uFirst);
    for (unsigned int s = 0; s < uSides; ++s)
    {
        const Object uFaction = GalacticSim::Player((unsigned int)aiSides[s]).uFaction;
        auColours[s] = Rgba(uFaction);
        DisplayName(uFaction, aacNames[s], kName);
        apcNames[s] = aacNames[s];
        const unsigned int uCount = GalacticHistory::Count(aiSides[s]);
        double dPrevX = 0.0;
        double dPrevY = 0.0;
        for (unsigned int u = 0; u < uCount; ++u)
        {
            const GalacticHistory::Sample& k = GalacticHistory::At(aiSides[s], u);
            const double dX = uLast == uFirst ? 0.0 : (double)(k.uFrame - uFirst) / dSpan;
            const double dY = SampleValue(k) / dMax;
            const double dBx = 1.5 * dX;
            const double dBy = 1.0 - dY;
            if (u > 0 && (dBx != dPrevX || dBy != dPrevY) && uPolys < 1 + kSides * GalacticHistory::kCapacity)
            {
                Corners(dPrevX, dPrevY, dBx, dBy, safCorners + uPolys * 8);
                sauRgba[uPolys++] = auColours[s];
            }
            dPrevX = dBx;
            dPrevY = dBy;
        }
        afEnds[s] = (float)dPrevY;
        wchar_t acLine[64];
        _snwprintf(acLine, 64, L"%ls: %u points", aacNames[s], uCount);
        acLine[63] = 0;
        FocUi::SetText(saiLines[s], acLine);
        FocUi::SetVisible(saiLines[s], true);
        LOG(LogEaw, Inform, "focui history: %s line %u points, last frame %u value %.9g, colour %08x",
            FocDatabase::Name(uFaction), uCount, uCount ? GalacticHistory::At(aiSides[s], uCount - 1).uFrame : 0,
            uCount ? SampleValue(GalacticHistory::At(aiSides[s], uCount - 1)) : 0.0, auColours[s]);
    }
    FocDialog::SetImagePolys(siHistory, "IDC_DATA_CHART_IMAGE", safCorners, sauRgba, uPolys);
    FocDialog::SetImageLabels(siHistory, "IDC_DATA_CHART_IMAGE", apcNames, afEnds, auColours, uSides);
    LOG(LogEaw, Inform,
        "focui history: metric %u, %u sides, frames %u..%u, maximum %.9g, cycles 0 %u %u, %u quads (fiscal %u frames, "
        "%u planets)",
        suMetric, uSides, uFirst, uLast, dMax, uMiddle, uEnd, uPolys, uFiscal, uObjects);
}

void OnMetric(int, const char*, int iValue)
{
    if (iValue >= 0 && iValue < 3 && siHistory >= 0 && FocDialog::IsOpen(siHistory))
    {
        suMetric = (unsigned int)iValue;
        DrawChart();
    }
}

void OnDomain(int, const char*, int iValue)
{
    FocUiLog::ShowTree(iValue == 1);
}

const char* ArrowTexture(const char* pcId)
{
    static const char* const kaapcFamilies[4][2] = { { "IDC_RIGHT_ARROW", "i_tree_arrow_right.tga" },
                                                      { "IDC_DRIGHT_ARROW", "i_tree_arrow_2right.tga" },
                                                      { "IDC_RRIGHT_ARROW", "i_tree_arrow_3right.tga" },
                                                      { "IDC_DOWN_ARROW", "i_tree_arrow_down.tga" } };
    for (unsigned int f = 0; f < 4; ++f)
    {
        const size_t uPrefix = strlen(kaapcFamilies[f][0]);
        if (strncmp(pcId, kaapcFamilies[f][0], uPrefix) != 0)
        {
            continue;
        }
        const char* const pcIndex = pcId + uPrefix;
        const size_t uDigits = strlen(pcIndex);
        bool bDecimal = uDigits >= 1 && uDigits <= 2 && (uDigits == 1 || pcIndex[0] != '0');
        for (size_t c = 0; bDecimal && c < uDigits; ++c)
        {
            bDecimal = pcIndex[c] >= '0' && pcIndex[c] <= '9';
        }
        return bDecimal ? kaapcFamilies[f][1] : 0;
    }
    return 0;
}

bool SlotName(const char* pcType, char* acOut, size_t uMax)
{
    const size_t uPrefix = strlen("IDC_TECHTREE_");
    if (strlen(pcType) + uPrefix + 1 > uMax)
    {
        return false;
    }
    strcpy(acOut, "IDC_TECHTREE_");
    for (size_t c = 0; pcType[c]; ++c)
    {
        acOut[uPrefix + c] = pcType[c] == '-' ? '_' : pcType[c];
    }
    acOut[uPrefix + strlen(pcType)] = 0;
    return true;
}

bool Affiliated(Object uType, Object uFaction)
{
    bool bAffiliated = false;
    const char* const pcFaction = FocDatabase::Name(uFaction);
    GalacticTypes::ForEachListItem(uType, "Affiliation", [&](const char* pcItem) {
        bAffiliated = bAffiliated || GalacticTypes::SameName(pcItem, pcFaction);
        return !bAffiliated;
    });
    return bAffiliated;
}

struct RowIcon
{
    Object uType;
    unsigned int uCount;
};

struct IconRow
{
    RowIcon akIcons[kRowIcons];
    unsigned int uIcons;
};

struct Front
{
    Object uType;
    int iPercent;
};

struct SummaryPlanet
{
    unsigned int uPlanet;
    wchar_t acName[kName];
    long long iBasic;
    long long iTrade;
    long long iMining;
    long long iTotal;
    unsigned int uMines;
    Object uMine;
    int iCapacity;
    Front akFronts[2];
    IconRow kGround;
    IconRow akOrbit[3];
};

struct FleetRow
{
    unsigned int uPlanet;
    bool bFirst;
    const IconRow* pRow;
};

enum Sort
{
    kSortName,
    kSortFronts,
    kSortUpgrades,
    kSortCapacity,
    kSortTotal,
    kSortBasic,
    kSortTrade,
    kSortMining,
    kSorts
};

const char* const kapcSortIds[kSorts] = { "IDC_BUTTON_PLANETARY",           "IDC_BUTTON_PRODUCING",
                                          "IDC_BUTTON_UPGRADES",            "IDC_BUTTON_POP_CAP",
                                          "IDC_BUTTON_TOTAL_INCOME",        "IDC_BUTTON_BASE_CREDIT_VALUE",
                                          "IDC_BUTTON_TRADE_ROUTE_INCOME",  "IDC_BUTTON_MINING_FACILITY_INCOME" };

SummaryPlanet sakFacts[FocCampaign::kMaxPlanets];
unsigned int suFacts;
SummaryPlanet sakPlanets[FocCampaign::kMaxPlanets];
unsigned int suPlanets;
FleetRow sakFleetRows[kFleetRows];
unsigned int suFleetRows;
long long saiTotals[4];
int siCapacity;
unsigned int suKind;
unsigned int suOffset;
Sort seSort = kSortName;
bool sbAscending = true;
int siSummary = -1;
unsigned int suLastFrame;

bool Hero(Object uType)
{
    const char* const pcElement = FocDatabase::Element(uType);
    return (pcElement && (GalacticTypes::SameName(pcElement, "HeroUnit") || GalacticTypes::SameName(pcElement, "HeroCompany") ||
                          GalacticTypes::SameName(pcElement, "GenericHeroUnit"))) ||
           FocDatabase::GetBool(uType, "Is_Named_Hero", false);
}

bool Container(Object uType)
{
    bool bContainer = false;
    const unsigned int uValues = FocDatabase::CountValues(uType, "Behavior");
    for (unsigned int v = 0; v < uValues && !bContainer; ++v)
    {
        char acList[512];
        FocNumbers::Trim(FocDatabase::Value(uType, "Behavior", v), acList, sizeof(acList));
        for (char* pc = strtok(acList, ", \t"); pc && !bContainer; pc = strtok(0, ", \t"))
        {
            bContainer = GalacticTypes::SameName(pc, "FLEET") || GalacticTypes::SameName(pc, "TRANSPORT");
        }
    }
    return bContainer;
}

struct IconBuilder
{
    Object auHeroes[kGroups];
    unsigned int uHeroes;
    RowIcon akGroups[kGroups];
    unsigned int uGroups;
    unsigned int uDropped;

    void Add(Object uType, bool bOrbital)
    {
        char acIcon[128];
        if (uType == kNone || !Icon(uType, acIcon, sizeof(acIcon))[0] || (bOrbital && Container(uType)))
        {
            return;
        }
        if (Hero(uType))
        {
            if (uHeroes < kGroups)
            {
                auHeroes[uHeroes++] = uType;
            }
            else
            {
                ++uDropped;
            }
            return;
        }
        unsigned int g = 0;
        while (g < uGroups && akGroups[g].uType < uType)
        {
            ++g;
        }
        if (g < uGroups && akGroups[g].uType == uType)
        {
            ++akGroups[g].uCount;
            return;
        }
        if (uGroups >= kGroups)
        {
            ++uDropped;
            return;
        }
        memmove(akGroups + g + 1, akGroups + g, sizeof(RowIcon) * (uGroups - g));
        akGroups[g].uType = uType;
        akGroups[g].uCount = 1;
        ++uGroups;
    }

    void Write(IconRow* pOut) const
    {
        pOut->uIcons = 0;
        for (unsigned int h = 0; h < uHeroes && pOut->uIcons < kRowIcons; ++h)
        {
            pOut->akIcons[pOut->uIcons].uType = auHeroes[h];
            pOut->akIcons[pOut->uIcons++].uCount = 1;
        }
        for (unsigned int g = 0; g < uGroups && pOut->uIcons < kRowIcons; ++g)
        {
            pOut->akIcons[pOut->uIcons++] = akGroups[g];
        }
    }
};

bool Ally(int iOwner, int iLocal)
{
    return iOwner == iLocal || (iOwner >= 0 && (unsigned int)iOwner < GalacticSim::Players() &&
                                GalacticTypes::Allied(GalacticSim::Player((unsigned int)iOwner).uFaction,
                                                      GalacticSim::Player((unsigned int)iLocal).uFaction));
}

Object Shown(const GalacticSim::SimObject& k)
{
    return k.uCarries != kNone ? k.uCarries : k.uType;
}

void Capacity(SummaryPlanet& k, const GalacticSim::SimPlanet& kPlanet, int iLocal)
{
    k.iCapacity = FocDatabase::GetInt(kPlanet.uType, "Additional_Population_Capacity", 0);
    if (kPlanet.uStation != kNone)
    {
        k.iCapacity += FocDatabase::GetInt(kPlanet.uStation, "Additional_Population_Capacity", 0);
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& o = GalacticSim::ObjectAt(i);
        if (o.bAlive && o.uPlanet == k.uPlanet && o.iOwner == iLocal &&
            (o.uKind == FocCampaign::kForceGroundStructure || o.uKind == FocCampaign::kForceOrbitalStructure))
        {
            k.iCapacity += FocDatabase::GetInt(Shown(o), "Additional_Population_Capacity", 0);
        }
    }
}

void Economy(SummaryPlanet& k)
{
    float fBasic = 0.0f;
    float fTrade = 0.0f;
    GalacticEconomy::Source akSources[kSources];
    unsigned int uSources = 0;
    GalacticEconomy::SummaryIncome(k.uPlanet, &fBasic, &fTrade, akSources, kSources, &uSources);
    k.iBasic = (long long)JsMath::RoundHalfAway((double)fBasic);
    k.iTrade = (long long)JsMath::RoundHalfAway((double)fTrade);
    k.iMining = 0;
    k.uMines = 0;
    k.uMine = kNone;
    bool bCounted = false;
    unsigned int uCounted = 0;
    for (unsigned int s = 0; s < uSources && s < kSources; ++s)
    {
        const GalacticEconomy::Source& m = akSources[s];
        if (!m.bMining || m.fIncome == 0.0f)
        {
            continue;
        }
        if (!bCounted || uCounted != m.uObject)
        {
            bCounted = true;
            uCounted = m.uObject;
            if (k.uMines++ == 0)
            {
                k.uMine = m.uType;
            }
        }
        k.iMining += (long long)JsMath::RoundHalfAway((double)m.fIncome);
    }
    k.iTotal = k.iBasic + k.iTrade + k.iMining;
}

void Fronts(SummaryPlanet& k)
{
    for (unsigned int d = 0; d < 2; ++d)
    {
        unsigned int uCount = 0;
        const GalacticProduction::Entry* const p =
            GalacticProduction::Queue(k.uPlanet, d == 0 ? GalacticProduction::kSpace : GalacticProduction::kGround, &uCount);
        k.akFronts[d].uType = p && uCount ? p[0].uType : kNone;
        k.akFronts[d].iPercent =
            p && uCount ? (int)JsMath::Trunc(100.0 * (double)GalacticProduction::Progress(p[0])) : 0;
    }
}

void Fleets(SummaryPlanet& k, int iLocal)
{
    IconBuilder kGround;
    memset(&kGround, 0, sizeof(kGround));
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& o = GalacticSim::ObjectAt(i);
        if (o.bAlive && o.uPlanet == k.uPlanet && o.uKind == FocCampaign::kForceGarrison && Ally(o.iOwner, iLocal))
        {
            kGround.Add(Shown(o), false);
        }
    }
    kGround.Write(&k.kGround);
    for (unsigned int s = 0; s < 3; ++s)
    {
        IconBuilder kOrbit;
        memset(&kOrbit, 0, sizeof(kOrbit));
        for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
        {
            const GalacticFleets::Fleet& kFleet = GalacticFleets::At(f);
            if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.uPlanet != k.uPlanet || kFleet.uSlot != s ||
                !Ally(kFleet.iOwner, iLocal))
            {
                continue;
            }
            for (unsigned int u = GalacticFleets::First(f); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
            {
                kOrbit.Add(Shown(GalacticSim::ObjectAt(u)), true);
            }
        }
        kOrbit.Write(&k.akOrbit[s]);
        if (kOrbit.uDropped || kGround.uDropped)
        {
            LOG(LogEaw, Warning, "focui summary: %ls row kept %u icon groups, %u dropped", k.acName, kGroups,
                kOrbit.uDropped + kGround.uDropped);
        }
    }
}

void Publish()
{
    suFacts = 0;
    const int iLocal = Local();
    for (unsigned int p = 0; iLocal >= 0 && p < GalacticSim::Planets() && suFacts < FocCampaign::kMaxPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.bBackground || kPlanet.iOwner != iLocal)
        {
            continue;
        }
        SummaryPlanet& k = sakFacts[suFacts++];
        memset(&k, 0, sizeof(k));
        k.uPlanet = p;
        DisplayName(kPlanet.uType, k.acName, kName);
        Economy(k);
        Capacity(k, kPlanet, iLocal);
        Fronts(k);
        Fleets(k, iLocal);
    }
}

bool HasKey(const SummaryPlanet&)
{
    return seSort != kSortUpgrades;
}

double Key(const SummaryPlanet& k)
{
    switch (seSort)
    {
    case kSortFronts:
        return (double)((k.akFronts[0].uType != kNone ? 1 : 0) + (k.akFronts[1].uType != kNone ? 1 : 0));
    case kSortCapacity:
        return (double)k.iCapacity;
    case kSortBasic:
        return (double)k.iBasic;
    case kSortTrade:
        return (double)k.iTrade;
    case kSortMining:
        return (double)k.iMining;
    case kSortTotal:
        return (double)k.iTotal;
    default:
        return 0.0;
    }
}

bool Before(const SummaryPlanet& a, const SummaryPlanet& b)
{
    if (seSort == kSortName)
    {
        return sbAscending ? wcscmp(a.acName, b.acName) < 0 : wcscmp(b.acName, a.acName) < 0;
    }
    const bool bLeft = HasKey(a);
    const bool bRight = HasKey(b);
    if (bLeft != bRight)
    {
        return bLeft;
    }
    if (!bLeft)
    {
        return false;
    }
    return sbAscending ? Key(a) < Key(b) : Key(b) < Key(a);
}

unsigned int Window()
{
    return suKind == 2 ? 10u : 6u;
}

unsigned int MaximumOffset()
{
    const unsigned int uCount = suKind == 2 ? suFleetRows : suPlanets;
    return uCount > Window() ? uCount - Window() : 0;
}

void Rebuild()
{
    suPlanets = suFacts;
    memcpy(sakPlanets, sakFacts, sizeof(SummaryPlanet) * suFacts);
    for (unsigned int i = 1; i < suPlanets; ++i)
    {
        SummaryPlanet kMoving = sakPlanets[i];
        unsigned int j = i;
        while (j > 0 && Before(kMoving, sakPlanets[j - 1]))
        {
            sakPlanets[j] = sakPlanets[j - 1];
            --j;
        }
        sakPlanets[j] = kMoving;
    }
    memset(saiTotals, 0, sizeof(saiTotals));
    siCapacity = 0;
    suFleetRows = 0;
    for (unsigned int i = 0; i < suPlanets; ++i)
    {
        const SummaryPlanet& k = sakPlanets[i];
        saiTotals[0] += k.iTotal;
        saiTotals[1] += k.iBasic;
        saiTotals[2] += k.iTrade;
        saiTotals[3] += k.iMining;
        siCapacity += k.iCapacity;
        bool bFirst = true;
        const IconRow* const apRows[4] = { &k.kGround, &k.akOrbit[0], &k.akOrbit[1], &k.akOrbit[2] };
        for (unsigned int r = 0; r < 4 && suFleetRows < kFleetRows; ++r)
        {
            if (!apRows[r]->uIcons)
            {
                continue;
            }
            FleetRow& f = sakFleetRows[suFleetRows++];
            f.uPlanet = i;
            f.bFirst = bFirst;
            f.pRow = apRows[r];
            bFirst = false;
        }
        if (bFirst && suFleetRows < kFleetRows)
        {
            FleetRow& f = sakFleetRows[suFleetRows++];
            f.uPlanet = i;
            f.bFirst = true;
            f.pRow = 0;
        }
    }
    const unsigned int uBound = suPlanets > Window() ? suPlanets - Window() : 0;
    suOffset = suOffset < uBound ? suOffset : uBound;
}

void Paint();

void OnScroll(int, const char*, int iValue)
{
    const unsigned int uValue = iValue > 0 ? (unsigned int)iValue : 0;
    const unsigned int uMax = MaximumOffset();
    suOffset = uValue < uMax ? uValue : uMax;
    Paint();
}

void Choose(unsigned int uRow)
{
    if (uRow >= Window() || suOffset + uRow >= suPlanets)
    {
        return;
    }
    const unsigned int uPlanet = sakPlanets[suOffset + uRow].uPlanet;
    LOG(LogEaw, Inform, "focui summary: row %u chooses %s", uRow, FocDatabase::Name(GalacticSim::Planet(uPlanet).uType));
    if (!GalacticScene::SetSelected((int)uPlanet))
    {
        LOG(LogEaw, Inform, "focui summary: the planet is not discovered");
        return;
    }
    GalacticCamera::Position((int)uPlanet, GalacticSim::Start().akPlanets[uPlanet].afPos,
                             GalacticScene::FocusRadius((int)uPlanet));
    FocUiLog::Close();
}

template <unsigned int N>
void OnPlanetIcon(int)
{
    Choose(N);
}

const FocDialog::Press kapfnPlanetIcons[10] = { OnPlanetIcon<0>, OnPlanetIcon<1>, OnPlanetIcon<2>, OnPlanetIcon<3>,
                                                OnPlanetIcon<4>, OnPlanetIcon<5>, OnPlanetIcon<6>, OnPlanetIcon<7>,
                                                OnPlanetIcon<8>, OnPlanetIcon<9> };

void Order(Sort eSort)
{
    sbAscending = seSort == eSort ? !sbAscending : eSort == kSortName;
    seSort = eSort;
    const unsigned int uOffset = suOffset;
    Rebuild();
    const unsigned int uMax = MaximumOffset();
    suOffset = uOffset < uMax ? uOffset : uMax;
    LOG(LogEaw, Inform, "focui summary: sort %s %s, offset %u", kapcSortIds[eSort], sbAscending ? "ascending" : "descending",
        suOffset);
    Paint();
}

template <Sort E>
void OnSort(int)
{
    Order(E);
}

const FocDialog::Press kapfnSorts[kSorts] = { OnSort<kSortName>,  OnSort<kSortFronts>, OnSort<kSortUpgrades>,
                                              OnSort<kSortCapacity>, OnSort<kSortTotal>, OnSort<kSortBasic>,
                                              OnSort<kSortTrade>, OnSort<kSortMining> };

void OnCategory(int, const char*, int iValue)
{
    FocUiLog::ShowSummary((unsigned int)iValue);
}

void SetRowText(const char* pcFormat, unsigned int uRow, const wchar_t* pc)
{
    char acId[64];
    _snprintf(acId, sizeof(acId), pcFormat, uRow);
    acId[sizeof(acId) - 1] = 0;
    FocDialog::SetText(siSummary, acId, pc);
}

void SetRowNumber(const char* pcFormat, unsigned int uRow, long long iValue)
{
    wchar_t ac[kName];
    Number(iValue, ac, kName);
    SetRowText(pcFormat, uRow, ac);
}

void PlanetCell(unsigned int uRow, const SummaryPlanet& k)
{
    SetRowText("IDC_PLANET_NAME%u", uRow, k.acName);
    char acId[32];
    _snprintf(acId, sizeof(acId), "IDC_PLANET_ICON%u", uRow);
    acId[sizeof(acId) - 1] = 0;
    RedTexture* const pPortrait = GalacticScene::Portrait(k.uPlanet, 128);
    FocDialog::ImageFrame(siSummary, acId, false);
    FocDialog::SetImageTarget(siSummary, acId, pPortrait);
    FocDialog::Show(siSummary, acId, pPortrait != 0);
    FocUi::SetText(FocDialog::Control(siSummary, acId), k.acName);
    FocDialog::OnPress(siSummary, acId, kapfnPlanetIcons[uRow]);
}

void Paint()
{
    if (siSummary < 0 || !FocDialog::IsOpen(siSummary))
    {
        return;
    }
    ClearPage(siSummary);
    ClearHover(siSummary);
    for (unsigned int r = 0; r < 10; ++r)
    {
        char acId[32];
        _snprintf(acId, sizeof(acId), "IDC_PLANET_ICON%u", r);
        acId[sizeof(acId) - 1] = 0;
        FocDialog::OnPress(siSummary, acId, 0);
    }
    const bool bFleets = suKind == 2;
    unsigned int uShown = 0;
    for (unsigned int r = 0; r < Window(); ++r)
    {
        const unsigned int uIndex = suOffset + r;
        if (uIndex >= (bFleets ? suFleetRows : suPlanets))
        {
            continue;
        }
        ++uShown;
        const SummaryPlanet& k = sakPlanets[bFleets ? sakFleetRows[uIndex].uPlanet : uIndex];
        if (!bFleets || sakFleetRows[uIndex].bFirst)
        {
            PlanetCell(r, k);
        }
        char acId[64];
        if (suKind == 1)
        {
            SetRowNumber("IDC_TOTAL_INCOME_%u", r, k.iTotal);
            SetRowNumber("IDC_BASE_CREDIT_VALUE_%u", r, k.iBasic);
            SetRowNumber("IDC_TRADE_ROUTE_INCOME_%u", r, k.iTrade);
            SetRowNumber("IDC_MINING_FACILITY_INCOME_%u", r, k.iMining);
            if (k.uMines)
            {
                _snprintf(acId, sizeof(acId), "IDC_MINING_FACILITY_ICON_%u", r);
                acId[sizeof(acId) - 1] = 0;
                Picture(siSummary, acId, k.uMine, false, kWhite);
                wchar_t ac[kName];
                _snwprintf(ac, kName, L"x%u", k.uMines);
                ac[kName - 1] = 0;
                SetRowText("IDC_NUM_MINING_FACILITIES_STATIC_%u", r, ac);
            }
        }
        else if (bFleets)
        {
            const IconRow* const pRow = sakFleetRows[uIndex].pRow;
            for (unsigned int i = 0; pRow && i < pRow->uIcons; ++i)
            {
                _snprintf(acId, sizeof(acId), "IDC_ROW%u_FLEET%u", r, i);
                acId[sizeof(acId) - 1] = 0;
                Picture(siSummary, acId, pRow->akIcons[i].uType, false, kWhite);
                wchar_t ac[kName];
                ac[0] = 0;
                if (pRow->akIcons[i].uCount > 1)
                {
                    _snwprintf(ac, kName, L"x%u", pRow->akIcons[i].uCount);
                    ac[kName - 1] = 0;
                }
                FocDialog::ImageText(siSummary, acId, ac);
            }
            if (r < 9 && uIndex + 1 < suFleetRows && sakFleetRows[uIndex + 1].bFirst)
            {
                _snprintf(acId, sizeof(acId), "IDC_HEROES_DIVIDERS%u", r);
                acId[sizeof(acId) - 1] = 0;
                FocDialog::ImageFrame(siSummary, acId, false);
                FocDialog::Show(siSummary, acId, FocDialog::SetImage(siSummary, acId, "i_tree_arrow_right.tga"));
            }
        }
        else
        {
            if (k.iCapacity > 0)
            {
                SetRowNumber("IDC_POP_CAP_%u", r, k.iCapacity);
            }
            for (unsigned int d = 0; d < 2; ++d)
            {
                if (k.akFronts[d].uType == kNone)
                {
                    continue;
                }
                _snprintf(acId, sizeof(acId), d == 0 ? "IDC_SP_ICON%u" : "IDC_GP_ICON%u", r);
                acId[sizeof(acId) - 1] = 0;
                Picture(siSummary, acId, k.akFronts[d].uType, false, kWhite);
                wchar_t ac[kName];
                _snwprintf(ac, kName, L"%d%%", k.akFronts[d].iPercent);
                ac[kName - 1] = 0;
                SetRowText(d == 0 ? "IDC_PER_SP_STATIC%u" : "IDC_PER_GP_STATIC%u", r, ac);
            }
        }
    }
    if (suKind == 1)
    {
        static const char* const kapcTotals[4] = { "IDC_TOTAL_INCOME_TOTAL", "IDC_BASE_CREDIT_VALUE_TOTAL",
                                                   "IDC_TRADE_ROUTE_INCOME_TOTAL", "IDC_MINING_FACILITIES_INCOME_TOTAL" };
        for (unsigned int t = 0; t < 4; ++t)
        {
            wchar_t ac[kName];
            Number(saiTotals[t], ac, kName);
            FocDialog::SetText(siSummary, kapcTotals[t], ac);
        }
    }
    else if (suKind == 0)
    {
        wchar_t ac[kName];
        Number(siCapacity, ac, kName);
        FocDialog::SetText(siSummary, "IDC_POP_TOTAL_STATIC", ac);
    }
    const FocDialog::Dialog* const pDialog = FocDialog::At((unsigned int)siSummary);
    int aiWheel[4] = { 0, 0, 0, 0 };
    for (unsigned int i = 0; pDialog && i < pDialog->uGadgets; ++i)
    {
        const FocDialog::Gadget& g = *FocDialog::GadgetAt(pDialog->uFirst + i);
        if (strcmp(g.pcId, "IDC_LIST2") == 0)
        {
            aiWheel[0] = g.iX;
            aiWheel[1] = g.iY;
            aiWheel[2] = g.iW;
            aiWheel[3] = g.iH;
        }
    }
    FocDialog::Scroll(siSummary, "IDC_SCROLLBAR_SLIDER", (int)MaximumOffset(), OnScroll, aiWheel, (int)suOffset);
    LOG(LogEaw, Inform,
        "focui summary: %s %u planets, %u fleet rows, offset %u of %u, %u rows shown, sort %s %s, totals %lld %lld "
        "%lld %lld, capacity %d",
        FocDialog::At((unsigned int)siSummary)->pcId, suPlanets, suFleetRows, suOffset, MaximumOffset(), uShown,
        kapcSortIds[seSort], sbAscending ? "ascending" : "descending", saiTotals[0], saiTotals[1], saiTotals[2],
        saiTotals[3], siCapacity);
    for (unsigned int i = 0; i < suPlanets; ++i)
    {
        const SummaryPlanet& k = sakPlanets[i];
        LOG(LogEaw, Inform,
            "focui summary row %u: %s total %lld basic %lld trade %lld mining %lld (%u mines), capacity %d, fronts %s %d%% "
            "%s %d%%, ground %u, orbit %u %u %u",
            i, FocDatabase::Name(GalacticSim::Planet(k.uPlanet).uType), k.iTotal, k.iBasic, k.iTrade, k.iMining,
            k.uMines, k.iCapacity, k.akFronts[0].uType != kNone ? FocDatabase::Name(k.akFronts[0].uType) : "-",
            k.akFronts[0].iPercent, k.akFronts[1].uType != kNone ? FocDatabase::Name(k.akFronts[1].uType) : "-",
            k.akFronts[1].iPercent, k.kGround.uIcons, k.akOrbit[0].uIcons, k.akOrbit[1].uIcons, k.akOrbit[2].uIcons);
    }
}

bool HasDomainSwitch(const char* pcDialog)
{
    const int iDialog = FocDialog::Find(pcDialog);
    const FocDialog::Dialog* const p = iDialog >= 0 ? FocDialog::At((unsigned int)iDialog) : 0;
    for (unsigned int i = 0; p && i < p->uGadgets; ++i)
    {
        const char* const pcId = FocDialog::GadgetAt(p->uFirst + i)->pcId;
        if (strcmp(pcId, "IDC_TECH_TREE_LAND") == 0 || strcmp(pcId, "IDC_TECH_TREE_SPACE") == 0)
        {
            return true;
        }
    }
    return false;
}

void ChooseTree()
{
    strcpy(sacTree, kRebelTree);
    const int iLocal = GalacticSim::Local();
    if (iLocal >= 0 && (unsigned int)iLocal < GalacticSim::Players())
    {
        const char* const pcAuthored =
            FocDatabase::Get(GalacticSim::Player((unsigned int)iLocal).uFaction, "Tech_Tree_Dialog_Name");
        char acName[56];
        FocNumbers::Trim(pcAuthored ? pcAuthored : "", acName, sizeof(acName));
        if (acName[0] && FocDialog::Find(acName) >= 0)
        {
            strcpy(sacTree, acName);
        }
    }
    sbCombinedTree = !HasDomainSwitch(sacTree);
    _snprintf(sacSpaceTree, sizeof(sacSpaceTree), "%s_SPACE", sacTree);
    sacSpaceTree[sizeof(sacSpaceTree) - 1] = 0;
    if (sbCombinedTree)
    {
        strcpy(sacSpaceTree, sacTree);
    }
    else if (FocDialog::Find(sacSpaceTree) < 0)
    {
        strcpy(sacSpaceTree, kRebelSpaceTree);
    }
}
}

void FocUiLog::BuildPages()
{
    ReleasePages();
    ChooseTree();
    LOG(LogEaw, Inform, "focui pages: tech tree dialogs %s and %s%s", sacTree, sacSpaceTree,
        sbCombinedTree ? " (combined)" : "");
    if (!FocUi::Reserve(kSides))
    {
        LOG(LogEaw, Error, "focui pages: no memory for the history line widgets");
        return;
    }
    const float afZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (unsigned int s = 0; s < kSides; ++s)
    {
        char acName[64];
        _snprintf(acName, sizeof(acName), "IDD_DATA_CHART/IDC_DATA_CHART_IMAGE/line%u", s);
        acName[sizeof(acName) - 1] = 0;
        saiLines[s] = FocUi::AddWidget(acName, FocUi::kIcon, afZero, afZero, false);
    }
}

void FocUiLog::ReleasePages()
{
    sacTree[0] = 0;
    sacSpaceTree[0] = 0;
    sbCombinedTree = false;
    for (unsigned int s = 0; s < kSides; ++s)
    {
        saiLines[s] = -1;
    }
    suMetric = 0;
    siHistory = -1;
    siSummary = -1;
    siHoverDialog = -1;
    suKind = 0;
    suOffset = 0;
    seSort = kSortName;
    sbAscending = true;
    suFacts = suPlanets = suFleetRows = 0;
    suLastFrame = 0;
}

const char* FocUiLog::PageDialog(Page ePage, bool bSpace, unsigned int uCategory)
{
    switch (ePage)
    {
    case kHistory:
        return "IDD_DATA_CHART";
    case kTech:
        return bSpace && !sbCombinedTree ? sacSpaceTree : sacTree;
    case kSummary:
        return kapcSummary[uCategory < 3 ? uCategory : 0];
    default:
        return "IDD_DROID_LOG";
    }
}

bool FocUiLog::CombinedTree()
{
    return sbCombinedTree;
}

void FocUiLog::FillHistory(int iDialog)
{
    siHistory = iDialog;
    static const char* const kapcMetrics[3] = { "IDC_RADIO_ECONOMY", "IDC_RADIO_MILITARY", "IDC_RADIO_PLANETS" };
    FocDialog::Radios(iDialog, kapcMetrics, 3, (int)suMetric, OnMetric);
    DrawChart();
}

void FocUiLog::FillTech(int iDialog, bool bSpace)
{
    static const char* const kapcDomains[2] = { "IDC_TECH_TREE_LAND", "IDC_TECH_TREE_SPACE" };
    FocDialog::Radios(iDialog, kapcDomains, 2, bSpace ? 1 : 0, OnDomain);
    ClearPage(iDialog);
    ClearHover(iDialog);
    const FocDialog::Dialog* const pDialog = FocDialog::At((unsigned int)iDialog);
    const int iLocal = Local();
    if (!pDialog || iLocal < 0)
    {
        return;
    }
    const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iLocal);
    unsigned int uArrows = 0;
    for (unsigned int i = 0; i < pDialog->uGadgets; ++i)
    {
        const char* const pcId = FocDialog::GadgetAt(pDialog->uFirst + i)->pcId;
        const char* const pcTexture = ArrowTexture(pcId);
        if (pcTexture)
        {
            FocDialog::ImageFrame(iDialog, pcId, false);
            const bool bShown = FocDialog::SetImage(iDialog, pcId, pcTexture);
            FocDialog::Show(iDialog, pcId, bShown);
            uArrows += bShown ? 1 : 0;
        }
    }
    static bool sabClaimed[kHoverItems];
    memset(sabClaimed, 0, sizeof(sabClaimed));
    unsigned int uSlots = 0;
    unsigned int uDimmed = 0;
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int uPass = 0; uPass < 2; ++uPass)
    {
        for (unsigned int t = 0; t < uTypes; ++t)
        {
            const Object uType = FocDatabase::At(FocDatabase::GameObjects, t);
            const char* const pcName = FocDatabase::Name(uType);
            if (!pcName || (strchr(pcName, '-') != 0) != (uPass == 1))
            {
                continue;
            }
            char acSlot[160];
            if (!SlotName(pcName, acSlot, sizeof(acSlot)))
            {
                continue;
            }
            unsigned int uItem = pDialog->uGadgets;
            for (unsigned int i = 0; i < pDialog->uGadgets && i < kHoverItems; ++i)
            {
                const FocDialog::Gadget& g = *FocDialog::GadgetAt(pDialog->uFirst + i);
                if (!sabClaimed[i] && GalacticTypes::SameName(g.pcId, acSlot) && !strstr(g.pcStyle, "WS_DISABLED"))
                {
                    uItem = i;
                    break;
                }
            }
            if (uItem >= pDialog->uGadgets)
            {
                continue;
            }
            sabClaimed[uItem] = true;
            if (!Affiliated(uType, kPlayer.uFaction))
            {
                continue;
            }
            const char* const pcId = FocDialog::GadgetAt(pDialog->uFirst + uItem)->pcId;
            const int iRequired = (int)JsMath::Trunc((double)FocDatabase::GetFloat(uType, "Tech_Level", 0.0f));
            const bool bLocked = FocDatabase::GetBool(uType, "Build_Initially_Locked", false);
            const bool bUnlocked = GalacticProduction::Unlocked(iLocal, uType);
            const bool bDim = iRequired > kPlayer.iTech || (bLocked && !bUnlocked);
            const bool bShown = Picture(iDialog, pcId, uType, true, bDim ? kDimmed : kWhite);
            FocUi::SetEnabled(FocDialog::Control(iDialog, pcId), !bDim);
            ++uSlots;
            uDimmed += bDim ? 1 : 0;
            LOG(LogEaw, Inform, "focui tech: %s %s tech %d of %d, locked %s, unlocked %s, tint %s%s", pcId, pcName,
                iRequired, kPlayer.iTech, bLocked ? "yes" : "no", bUnlocked ? "yes" : "no", bDim ? "90,90,90" : "255,255,255",
                bShown ? "" : ", no icon");
        }
    }
    LOG(LogEaw, Inform, "focui tech: %s %s, %u slots (%u dimmed), %u arrows, tech %d (displayed %d)",
        pDialog->pcId, bSpace ? "space" : "land", uSlots, uDimmed, uArrows, kPlayer.iTech,
        kPlayer.iTech + (int)JsMath::Trunc((double)FocDatabase::GetFloat(kPlayer.uFaction,
                                                                          "Displayed_Tech_Level_Adjustment", 0.0f)));
}

void FocUiLog::FillSummary(int iDialog, unsigned int uCategory)
{
    static const char* const kapcCategories[3] = { "IDC_PRODUCTION_RADIO", "IDC_ECONOMY_RADIO", "IDC_FLEETS_RADIO" };
    siSummary = iDialog;
    FocDialog::Radios(iDialog, kapcCategories, 3, (int)uCategory, OnCategory);
    for (unsigned int s = 0; s < kSorts; ++s)
    {
        FocDialog::OnPress(iDialog, kapcSortIds[s], kapfnSorts[s]);
    }
    suKind = uCategory < 3 ? uCategory : 0;
    suOffset = 0;
    seSort = kSortName;
    sbAscending = true;
    Publish();
    Rebuild();
    suLastFrame = GalacticClock::SyncFrame();
    Paint();
}

void FocUiLog::UpdatePages(unsigned int uFrame)
{
    if (siHistory >= 0 && !FocDialog::IsOpen(siHistory))
    {
        siHistory = -1;
        HideLines();
    }
    if (siSummary >= 0 && !FocDialog::IsOpen(siSummary))
    {
        siSummary = -1;
    }
    if (siSummary < 0 || uFrame - suLastFrame < GalacticClock::kLogicFps)
    {
        return;
    }
    LOG(LogEaw, Inform, "focui summary: refresh at service frame %u (last %u), sort %s %s -> %s ascending", uFrame,
        suLastFrame, kapcSortIds[seSort], sbAscending ? "ascending" : "descending", kapcSortIds[kSortName]);
    suLastFrame = uFrame;
    seSort = kSortName;
    sbAscending = true;
    Publish();
    Rebuild();
    Paint();
}
