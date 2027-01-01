#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "FocDialog.h"
#include "FocUi.h"
#include "FocUiCard.h"
#include "FocUiHeroBar.h"
#include "FocUiMap.h"
#include "FocUiStyle.h"
#include "GalacticCamera.h"
#include "GalacticFleetView.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticScene.h"
#include "GalacticText.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocMtd.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticMaterial::PrimVertex;

const unsigned int kMaxItems = 192;
const unsigned int kItemText = 160;
const unsigned int kLines = 40;
const unsigned int kTipLines = 8;
const unsigned int kZoomedLines = 20;
const unsigned int kHelpLines = 16;
const unsigned int kAdvisorText = 512;
const unsigned int kMaxCells = 48;
const unsigned int kMaxTerms = 64;
const unsigned int kMaxUnits = 256;
const unsigned int kMarketGroup = 10;
const int kGateReset = 500;
const char kBack[] = "encyclopedia_back";
const char kHeaderText[] = "encyclopedia_header_text";
const char kBodyText[] = "encyclopedia_text";
const char kRightText[] = "encyclopedia_right_text";
const char kCenterText[] = "encyclopedia_center_text";
const char kCostText[] = "encyclopedia_cost_text";
const char kZoomedBack[] = "zoomed_back";
const char kZoomedHeaderText[] = "zoomed_header_text";
const char kZoomedText[] = "zoomed_text";
const char kZoomedRightText[] = "zoomed_right_text";
const char kZoomedCenterText[] = "zoomed_center_text";
const char kZoomedCostText[] = "zoomed_cost_text";
const char kInfoButton[] = "planet_info";
const char kHelpText[] = "text_galactic_help";
const char* spcBack = kBack;
const char* spcHeader = kHeaderText;
const char* spcBody = kBodyText;
const char* spcRight = kRightText;
const char* spcCenter = kCenterText;
const char* spcCost = kCostText;
const char kTipBack[] = "tooltip_back";
const char kTipText[] = "tooltip_left_text";
const char kAnchor[] = "TEXT_GALACTIC_HELP";
const char kProductionPrefix[] = "TEXT_PRODUCTION_";

struct Pic
{
    RedTexture* pTexture;
    float afUv[4];
    float afSize[2];
};

struct Item
{
    bool bImage;
    bool bPicture;
    Pic kPic;
    float fX;
    float fY;
    float fW;
    float fH;
    bool bEnd;
    bool bExclude;
    bool bPip;
    bool bTint;
    float afTint[4];
    const char* pcKind;
    int iAlign;
    wchar_t acText[kItemText];
    unsigned int uLength;
    FocUiStyle::Style kStyle;
    bool bLabel;
    GalacticText::Label kLabel;
};

struct Subject
{
    unsigned int uKind;
    unsigned int uIndex;
    Object uType;
    float fPrice;
    const char* pcReason;
    GalacticFleetView::Spot kSpot;
};

struct Cell
{
    Object uType;
    unsigned int uCount;
    unsigned int uObject;
    int iOwner;
    bool bKnown;
};

FocUiCard::Timing skTiming;
bool sbTimed;
bool sbBuilt;
int siGateMs = kGateReset;
float sfX;
float sfY;
bool sbIdle;
bool sbPointer;
unsigned long long suPlanetCandidate;
double sdPlanetHeld;
float safPlanetAt[2];
bool sbPlanetShown;
bool sbPaintCard;
bool sbLinesCut;
Subject skCandidate;
Subject skShown;
bool sbOffered;
Subject skOffer;
double sdLinked;
const char* spcLinked;
float safLinkedAt[2];
unsigned long long suLinkedFor;
FocUiStyle::Art skArt;
int siAnchor = -1;
int siTipBackWidget = -1;
int siTipTextWidget = -1;
struct Deck
{
    Item aItems[kMaxItems];
    unsigned int uItems;
    unsigned int uDropped;
    int iBack;
    int iEdge;
    int iGlow;
    int iIcon;
    int iHeader;
    int iPips;
    int aiLines[kLines];
    unsigned int uLines;
    bool bShown;
};

Deck skCard;
Deck skZoomed;
Deck skHelp;
Deck* spDeck = &skCard;
wchar_t sacAdvisor[kAdvisorText];
unsigned int suAdvisor;
float safAdvisorTint[4];
float sfAdvisorAlpha;
int siZoomedLogged = -2;
Item saTip[kTipLines];
unsigned int suTip;
RedTexture* spText;
unsigned int suTextSignature;
unsigned int suTextWidth;
unsigned int suTextHeight;
int siLoggedHover = -1;
unsigned long long suLoggedShown;

unsigned long long Id(unsigned int uKind, unsigned int uIndex)
{
    return ((unsigned long long)uKind << 32) | uIndex;
}

unsigned long long Id(const Subject& k)
{
    return k.uKind == FocUiCard::kNone ? 0ull : Id(k.uKind, k.uIndex);
}

bool ReadSeconds(const char* pcTag, double dDivisor, double* pdOut)
{
    const char* const pcValue = FocDatabase::Get(FocDatabase::TheConstants(), pcTag);
    float f = 0.0f;
    if (!pcValue || !FocNumbers::ParseFloat(pcValue, &f) || !_finite(f) || f < 0.0f)
    {
        LOG(LogEaw, Warning, "focui card: GameConstants %s is missing or malformed", pcTag);
        return false;
    }
    *pdOut = (double)f / dDivisor;
    return true;
}

int TooltipDelayMs()
{
    char acText[64];
    FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Tooltip_Delay"), acText, sizeof(acText));
    const char* pc = acText;
    if (pc[0] == '+' && pc[1] && pc[1] != '-')
    {
        ++pc;
    }
    if (!pc[0] || pc[0] == '+' || pc[0] == ' ' || pc[0] == '\t')
    {
        return kGateReset;
    }
    char* pcEnd = 0;
    errno = 0;
    const long long iValue = strtoll(pc, &pcEnd, 10);
    if (errno != 0 || !pcEnd || *pcEnd || iValue < -2147483647ll - 1 || iValue > 2147483647ll)
    {
        return kGateReset;
    }
    return (int)iValue;
}

int GateFor(int iDelay, bool bEnabled)
{
    const int iSelected = bEnabled ? iDelay : 0;
    return iSelected > 0 ? iSelected : 0;
}

unsigned int Localized(const char* pcKey, wchar_t* acOut, unsigned int uMax)
{
    acOut[0] = 0;
    unsigned int uLength = 0;
    const wchar_t* const pc = pcKey && pcKey[0] ? FocText::Find(pcKey, &uLength) : 0;
    if (!pc)
    {
        return 0;
    }
    const unsigned int u = uLength < uMax - 1 ? uLength : uMax - 1;
    memcpy(acOut, pc, u * sizeof(wchar_t));
    acOut[u] = 0;
    return u;
}

unsigned int Widen(const char* pc, wchar_t* acOut, unsigned int uMax)
{
    unsigned int u = 0;
    for (; pc && pc[u] && u + 1 < uMax; ++u)
    {
        acOut[u] = (wchar_t)(unsigned char)pc[u];
    }
    acOut[u] = 0;
    return u;
}

void FirstToken(const char* pcText, char* acOut, size_t uSize)
{
    acOut[0] = 0;
    if (pcText)
    {
        FocNumbers::NextToken(pcText, " \t\r\n,", acOut, uSize);
    }
}

float Pair(const char* pcComponent, const char* pcTag, unsigned int uIndex, float fDefault)
{
    float af[2] = { 0.0f, 0.0f };
    const unsigned int u = FocUiStyle::Floats(pcComponent, pcTag, af, 2);
    return u > uIndex && _finite(af[uIndex]) ? af[uIndex] : fDefault;
}

bool LoadPic(const char* pcName, Pic* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    if (!pcName || !pcName[0])
    {
        return false;
    }
    const FocMtd::Entry* const pEntry = skArt.bAtlas && skArt.pTexture ? FocMtd::Find(skArt.kAtlas, pcName) : 0;
    if (pEntry)
    {
        FocMtd::Uv(*pEntry, skArt.pTexture->GetWidth(), skArt.pTexture->GetHeight(), pOut->afUv);
        pOut->pTexture = skArt.pTexture;
        pOut->afSize[0] = (float)pEntry->uWidth;
        pOut->afSize[1] = (float)pEntry->uHeight;
        return true;
    }
    char acPath[260];
    const int iLength = _snprintf(acPath, sizeof(acPath), "Data\\Art\\Textures\\%s", pcName);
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

bool AtlasPic(const char* pcName, Pic* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    return pcName && pcName[0] && skArt.bAtlas && FocMtd::Find(skArt.kAtlas, pcName) && LoadPic(pcName, pOut);
}

Item* NewItem()
{
    if (spDeck->uItems >= kMaxItems)
    {
        ++spDeck->uDropped;
        return 0;
    }
    Item* const p = &spDeck->aItems[spDeck->uItems++];
    memset(p, 0, sizeof(*p));
    p->iAlign = -1;
    return p;
}

void SetTint(Item* p, const float* afTint)
{
    if (afTint)
    {
        p->bTint = true;
        memcpy(p->afTint, afTint, sizeof(p->afTint));
    }
}

Item* Image(const char* pcName, float fX, float fY, bool bEnd, bool bExclude, float fScale, const float* afTint)
{
    Pic kPic;
    if (!LoadPic(pcName, &kPic))
    {
        return 0;
    }
    Item* const p = NewItem();
    if (!p)
    {
        return 0;
    }
    p->bImage = true;
    p->kPic = kPic;
    p->fX = fX;
    p->fY = fY;
    p->fW = kPic.afSize[0] * fScale;
    p->fH = kPic.afSize[1] * fScale;
    p->bEnd = bEnd;
    p->bExclude = bExclude;
    SetTint(p, afTint);
    return p;
}

void RowEnd()
{
    Item* const p = NewItem();
    if (p)
    {
        p->pcKind = spcBody;
        p->bEnd = true;
    }
}

void PushLine(const wchar_t* pc, unsigned int uLength, const char* pcKind, float fX, float fY, float fH, bool bEnd,
              const float* afTint, int iAlign)
{
    Item* const p = NewItem();
    if (!p)
    {
        return;
    }
    const unsigned int u = uLength < kItemText - 1 ? uLength : kItemText - 1;
    memcpy(p->acText, pc, u * sizeof(wchar_t));
    p->acText[u] = 0;
    p->uLength = u;
    p->pcKind = pcKind;
    p->fX = fX;
    p->fY = fY;
    p->fH = fH;
    p->bEnd = bEnd;
    p->iAlign = iAlign;
    SetTint(p, afTint);
}

unsigned int Lines(const wchar_t* pcText, unsigned int uLength, float fCount, unsigned int* auStart,
                   unsigned int* auLength, unsigned int uMax)
{
    if (uLength > 1024)
    {
        if (!sbLinesCut)
        {
            sbLinesCut = true;
            LOG(LogEaw, Warning, "focui card: text of %u characters is over 1024 and is not drawn", uLength);
        }
        return 0;
    }
    const int iTrunc = (int)fCount;
    const unsigned int uLimit = iTrunc - 1 > 1 ? (unsigned int)(iTrunc - 1) : 1u;
    unsigned int uOut = 0;
    unsigned int uAt = 0;
    unsigned int uLeft = uLength;
    while (uLeft > uLimit && uOut < uMax)
    {
        int iEnd = -1;
        for (int i = (int)uLimit - 1; i >= 0; --i)
        {
            if (pcText[uAt + i] == L' ')
            {
                iEnd = i;
                break;
            }
        }
        const unsigned int uEnd = iEnd <= 0 ? uLimit : (unsigned int)iEnd;
        auStart[uOut] = uAt;
        auLength[uOut++] = uEnd;
        const unsigned int uSkip = uEnd + (pcText[uAt + uEnd] == L' ' ? 1 : 0);
        uAt += uSkip;
        uLeft -= uSkip;
    }
    if (uLeft && uOut < uMax)
    {
        auStart[uOut] = uAt;
        auLength[uOut++] = uLeft;
    }
    else if (uLeft && !sbLinesCut)
    {
        sbLinesCut = true;
        LOG(LogEaw, Warning, "focui card: text of %u characters wraps past %u lines, %u characters are not drawn", uLength,
            uMax, uLeft);
    }
    return uOut;
}

void Text(const wchar_t* pcText, unsigned int uLength, const char* pcKind, float fX, float fY, bool bEnd,
          const float* afTint, float fExtra, float fColumns, int iAlign)
{
    const float fCount = fColumns >= 0.0f ? fColumns : Pair(pcKind, "Size", 0, 41.0f) + fExtra;
    const float fH = Pair(pcKind, "Size", 1, 14.0f);
    unsigned int auStart[64];
    unsigned int auLength[64];
    const unsigned int uLines = Lines(pcText, uLength, fCount, auStart, auLength, 64);
    for (unsigned int i = 0; i < uLines; ++i)
    {
        PushLine(pcText + auStart[i], auLength[i], pcKind, fX, fY, fH, i + 1 < uLines || bEnd, afTint, iAlign);
    }
}

void Text(const wchar_t* pcText, const char* pcKind = spcBody, float fX = 0.0f, float fY = 0.0f, bool bEnd = true,
          const float* afTint = 0, float fExtra = 0.0f, float fColumns = -1.0f)
{
    Text(pcText, (unsigned int)wcslen(pcText), pcKind, fX, fY, bEnd, afTint, fExtra, fColumns, -1);
}

void KeyText(const char* pcKey, const char* pcKind = spcBody)
{
    wchar_t ac[1100];
    if (Localized(pcKey, ac, 1100))
    {
        Text(ac, pcKind);
    }
}

float Width()
{
    return Pair(spcBack, "Size", 0, 262.0f);
}

float Padding()
{
    return Pair(spcBack, "Offset", 0, 5.0f);
}

float HeaderX(float fX)
{
    return fX - Padding();
}

float Constant(const char* pcTag, float fDefault)
{
    return FocDatabase::GetFloat(FocDatabase::TheConstants(), pcTag, fDefault);
}

struct Header
{
    float fIcon;
    float fIconY;
    float fName;
    float fClassY;
    const char* pcBar;
};

Header HeaderSlots(float fPopulation, bool bPortrait)
{
    const float fBadge = Constant("Encyclopedia_Population_Offset", 11.0f);
    const float fPortrait = Constant("Encyclopedia_Icon_X_Offset", 39.0f);
    const float fTitle = Constant("Encyclopedia_Name_Offset", 68.0f);
    Header k;
    const bool bPop = fPopulation != 0.0f;
    k.fIcon = bPop ? fPortrait : fPortrait - fBadge;
    k.fIconY = Constant("Encyclopedia_Icon_Y_Offset", -12.0f);
    k.fName = bPortrait ? (bPop ? fTitle : fTitle - fBadge) : bPop ? fTitle + fBadge - fPortrait : fBadge;
    k.fClassY = Constant("Encyclopedia_Class_Y_Offset", 5.0f);
    k.pcBar = bPop ? "e_topbar.tga" : "e_topbar2.tga";
    return k;
}

float ClassColumns(unsigned int uAbilities)
{
    const int i = (8 - (int)uAbilities) * 4;
    return (float)(i > 1 ? i : 1);
}

const char* CenterKind()
{
    return GalacticMarkers::Component(spcCenter) != kNone ? spcCenter : spcHeader;
}

void Population(float fPop)
{
    wchar_t ac[32];
    const float fAbs = fabsf(fPop);
    for (int iDigits = 1; iDigits <= 9; ++iDigits)
    {
        swprintf(ac, 32, L"%.*g", iDigits, (double)fAbs);
        if ((float)wcstod(ac, 0) == fAbs)
        {
            break;
        }
    }
    const float afGreen[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
    const float afGold[4] = { 1.0f, 215.0f / 255.0f, 56.0f / 255.0f, 1.0f };
    Text(ac, CenterKind(), HeaderX(Constant("Encyclopedia_Population_Offset", 11.0f)), 0.0f, false,
         fPop > 0.0f ? afGreen : afGold);
}

void Cost(double dCost)
{
    wchar_t ac[48];
    const double d = floor(dCost + 0.5);
    swprintf(ac, 48, L"$ %.0f", d == 0.0 ? 0.0 : d);
    Text(ac, spcCost, HeaderX(Constant("Encyclopedia_Cost_Offset", 250.0f)));
}

void TypeName(Object uType, wchar_t* ac, unsigned int uMax)
{
    if (!Localized(FocDatabase::Get(uType, "Text_ID"), ac, uMax))
    {
        Widen(FocDatabase::Name(uType), ac, uMax);
    }
}

const char* const kapcAbility[][2] = {
    { "DEFEND", "defend_mode" }, { "DEPLOY", "deploy" }, { "INTERDICT", "interdict" }, { "HARASS", "" },
    { "BARRAGE", "barrage_area" }, { "HUNT", "hunt" }, { "SPREAD_OUT", "spread_out" }, { "AFTERBURNER", "" },
    { "TURBO", "power_to_engines" }, { "LURE", "lure" }, { "ROCKET_ATTACK", "rocket_attack" }, { "AVOID_DANGER", "" },
    { "FORCE_TELEKINESIS", "force_crush" }, { "FORCE_WHIRLWIND", "force_push" },
    { "FORCE_LIGHTNING", "force_lighting" }, { "FLAME_THROWER", "flame_thrower" }, { "JET_PACK", "jetpack_jump" },
    { "CAPTURE_VEHICLE", "capture_vehicles" }, { "TARGETED_INVULNERABILITY", "force_protect" },
    { "TARGETED_HACK", "hack_turret" }, { "TARGETED_REPAIR", "repair_vehicle" }, { "STICKY_BOMB", "sticky_bomb" },
    { "AREA_EFFECT_STUN", "electronic_scramble" }, { "AREA_EFFECT_HEAL", "area_heal" },
    { "AREA_EFFECT_CONVERT", "join_me" }, { "DISTRACT", "" }, { "CABLE_ATTACK", "tow_cable_attack" },
    { "FOW_REVEAL_PING", "sensor_ping" }, { "POWER_TO_WEAPONS", "power_to_weapons" },
    { "TRACTOR_BEAM", "tractor_beam" }, { "ENERGY_WEAPON", "fire_energy_weapon" },
    { "MISSILE_SHIELD", "missile_jammer" }, { "INVULNERABILITY", "evasive_maneuvers" },
    { "LUCKY_SHOT", "lucky_shot" }, { "HARMONIC_BOMB", "Harmonic_bomb" }, { "UNTARGETED_STICKY_BOMB", "drop_bomb" },
    { "CONCENTRATE_FIRE", "all_ships_concentrate_fire" }, { "DEPLOY_TROOPERS", "deploy_stormtroopers" },
    { "SELF_DESTRUCT", "self_destruct" }, { "SPRINT", "sprint" }, { "ION_CANNON_SHOT", "ion_cannon_shot" },
    { "WEAKEN_ENEMY", "weaken_enemy" }, { "SPOILER_LOCK", "s_foil_mode" }, { "REPLENISH_WINGMEN", "cover_me" },
    { "MAXIMUM_FIREPOWER", "maximum_firepower" }, { "EJECT_VEHICLE_THIEF", "capture_vehicles" },
    { "FIRE_LOBBING_SUPERWEAPON", "weaken_enemy" }, { "STEALTH", "force_cloak" }, { "STUN", "stun" },
    { "RADIOACTIVE_CONTAMINATE", "contaminate" }, { "BERSERKER", "berserker" }, { "FORCE_SIGHT", "force_sight" },
    { "SABER_THROW", "saber_throw" }, { "FORCE_CLOAK", "force_cloak" }, { "SUPER_LASER", "fire_energy_weapon" },
    { "LASER_DEFENSE", "laser_defense" }, { "FORCE_CONFUSE", "force_confuse" }, { "LEECH_SHIELDS", "leech_shields" },
    { "TACTICAL_BRIBE", "tactical_bribe" }, { "SWAP_WEAPONS", "swap_weapons" }, { "CLUSTER_BOMB", "cluster_bomb" },
    { "FULL_SALVO", "full_salvo" }, { "SENSOR_JAMMING", "sensor_jamming" },
    { "PLACE_REMOTE_BOMB", "place_remote_bomb" }, { "DETONATE_REMOTE_BOMB", "detonate_remote_bomb" },
    { "INFECTION", "infection" }, { "PROXIMITY_MINES", "proximity_mines" }, { "STIM_PACK", "stim_pack" },
    { "DRAIN_LIFE", "drain_life" }, { "BLAST", "blast" }, { "BUZZ_DROIDS", "buzz_droids" },
    { "SHIELD_FLARE", "shield_flare" }, { "SUMMON", "summon" }, { "CORRUPT_SYSTEMS", "corrupt_systems" },
    { "DEPLOY_SQUAD", "deploy_squad" }
};

unsigned int AbilityIcons(Object uType, char (*aacOut)[64], unsigned int uMax)
{
    unsigned int uOut = 0;
    const unsigned int uSubs = FocDatabase::CountSubs(uType, "Unit_Abilities_Data");
    for (unsigned int s = 0; s < uSubs; ++s)
    {
        for (FocDatabase::Node n = FocDatabase::FirstChild(FocDatabase::Sub(uType, "Unit_Abilities_Data", s));
             n != kNone; n = FocDatabase::NextSibling(n))
        {
            if (!GalacticTypes::SameName(FocDatabase::NodeTag(n), "Unit_Ability"))
            {
                continue;
            }
            char acKind[64];
            FocNumbers::Trim(GalacticTypes::NodeValue(n, "Type"), acKind, sizeof(acKind));
            int iFound = -1;
            for (unsigned int k = 0; k < sizeof(kapcAbility) / sizeof(kapcAbility[0]) && iFound < 0; ++k)
            {
                iFound = _stricmp(kapcAbility[k][0], acKind) == 0 ? (int)k : -1;
            }
            if (iFound < 0 || uOut >= uMax)
            {
                continue;
            }
            char acAlternate[64];
            FocNumbers::Trim(GalacticTypes::NodeValue(n, "Alternate_Icon_Name"), acAlternate, sizeof(acAlternate));
            if (acAlternate[0])
            {
                strcpy(aacOut[uOut], acAlternate);
            }
            else if (kapcAbility[iFound][1][0])
            {
                _snprintf(aacOut[uOut], 64, "i_sa_%s.tga", kapcAbility[iFound][1]);
                aacOut[uOut][63] = 0;
            }
            else
            {
                aacOut[uOut][0] = 0;
            }
            ++uOut;
        }
    }
    return uOut;
}

void ListLines(Object uType, const char* pcTag)
{
    GalacticTypes::ForEachListItem(uType, pcTag, [&](const char* pcItem) {
        wchar_t ac[1100];
        Localized(pcItem, ac, 1100);
        Text(ac);
        return true;
    });
}

void Against(Object uType, const char* pcTag, char (*aacOut)[64])
{
    unsigned int u = 0;
    for (unsigned int i = 0; i < 3; ++i)
    {
        aacOut[i][0] = 0;
    }
    GalacticTypes::ForEachListItem(uType, pcTag, [&](const char* pcItem) {
        if (u < 3)
        {
            const Object uOther = FocDatabase::Find(FocDatabase::GameObjects, pcItem);
            FirstToken(uOther != kNone ? FocDatabase::Get(uOther, "Icon_Name") : 0, aacOut[u], 64);
        }
        ++u;
        return u < 3;
    });
}

bool HasAgainst(Object uType, const char* pcTag)
{
    bool bAny = false;
    GalacticTypes::ForEachListItem(uType, pcTag, [&](const char*) {
        bAny = true;
        return false;
    });
    return bAny;
}

bool ShowType(Object uType, bool bCost, double dCost)
{
    char acTextId[96];
    FocNumbers::Trim(FocDatabase::Get(uType, "Text_ID"), acTextId, sizeof(acTextId));
    bool bDescribed = false;
    GalacticTypes::ForEachListItem(uType, "Encyclopedia_Text", [&](const char*) {
        bDescribed = true;
        return false;
    });
    if (!acTextId[0] && !bDescribed)
    {
        return false;
    }
    char aacAbilities[16][64];
    const unsigned int uAbilities = AbilityIcons(uType, aacAbilities, 16);
    const float fW = Width();
    const float fP = Padding();
    const float fPopValue = FocDatabase::GetFloat(uType, "Population_Value", 0.0f);
    const float fPop = fPopValue > 0.0f ? -fPopValue : FocDatabase::GetFloat(uType, "Additional_Population_Capacity", 0.0f);
    char acPortrait[96];
    FocNumbers::Trim(FocDatabase::Get(uType, "Icon_Name"), acPortrait, sizeof(acPortrait));
    const Header k = HeaderSlots(fPop, acPortrait[0] != 0);
    Image(k.pcBar, fW / 2.0f - fP, 0.0f, false, false, 1.0f, 0);
    if (fPop != 0.0f)
    {
        Population(fPop);
    }
    Image(acPortrait, k.fIcon - fP, k.fIconY, false, true, 1.0f, 0);
    wchar_t acName[256];
    TypeName(uType, acName, 256);
    Text(acName, spcHeader, HeaderX(k.fName), 0.0f, !bCost, 0, bCost ? 0.0f : 8.0f);
    if (bCost)
    {
        Cost(dCost);
    }
    wchar_t acClass[256];
    Localized(FocDatabase::Get(uType, "Encyclopedia_Unit_Class"), acClass, 256);
    Text(acClass, spcBody, HeaderX(k.fName), k.fClassY, false, 0, 0.0f, ClassColumns(uAbilities));
    int iCursor = (int)(fW - fP);
    for (unsigned int i = 0; i < uAbilities; ++i)
    {
        Item* const p = Image(aacAbilities[i], 0.0f, 0.0f, false, false, 1.0f, 0);
        if (p)
        {
            const int iHalf = (int)(p->fW / 2.0f);
            p->fX = (float)(iCursor - iHalf);
            iCursor -= 2 * iHalf;
        }
    }
    Image("e_line.tga", fW / 2.0f - fP, 0.0f, true, false, 1.0f, 0);
    ListLines(uType, "Encyclopedia_Text");
    ListLines(uType, "Hero_Ability");
    const char* const apcGroups[2] = { "Encyclopedia_Good_Against", "Encyclopedia_Vulnerable_To" };
    if (HasAgainst(uType, apcGroups[0]) || HasAgainst(uType, apcGroups[1]))
    {
        Image("e_line2.tga", (float)(int)(fW / 2.0f - fP) - fP, 0.0f, true, false, 1.0f, 0);
        Pic kFrame;
        if (LoadPic("e_against_frame.tga", &kFrame))
        {
            const int iStep = (int)(kFrame.afSize[0] / 3.0f);
            const int iHalf = iStep / 2;
            const float aafTints[2][4] = { { 0.0f, 192.0f / 255.0f, 0.0f, 1.0f }, { 192.0f / 255.0f, 0.0f, 0.0f, 1.0f } };
            const char* const apcTitles[2] = { "TEXT_GOOD_AGAINST", "TEXT_VULNERABLE_TO" };
            for (int iSide = 0; iSide < 2; ++iSide)
            {
                const float fX = iSide ? kFrame.afSize[0] + 4.0f : 0.0f;
                Image("e_against_frame.tga", fX + (float)(int)(kFrame.afSize[0] / 2.0f) - fP, 0.0f, false, false, 1.0f,
                      aafTints[iSide]);
                wchar_t acTitle[128];
                Localized(apcTitles[iSide], acTitle, 128);
                Text(acTitle, spcBody, (float)(iSide * 3 * iStep + iSide * 4) - fP, 27.0f, false, aafTints[iSide]);
                char aacIcons[3][64];
                Against(uType, apcGroups[iSide], aacIcons);
                for (int i = 0; i < 3; ++i)
                {
                    Image(aacIcons[i], (float)((iSide * 3 + i) * iStep + iSide * 4 + iHalf) - fP, 0.0f, false, false,
                          1.0f, 0);
                }
            }
            RowEnd();
        }
    }
    return true;
}

void ShowInfo(const char* pcIcon, const wchar_t* pcTitle, const wchar_t* pcBody)
{
    const float fW = Width();
    const float fP = Padding();
    Image("e_topbar2.tga", fW / 2.0f - fP, 0.0f, false, false, 1.0f, 0);
    Image(pcIcon, HeaderSlots(0.0f, true).fIcon - fP, Constant("Encyclopedia_Icon_Y_Offset", -12.0f), false, true, 1.0f,
          0);
    Text(pcTitle, spcHeader, HeaderX(HeaderSlots(0.0f, pcIcon && pcIcon[0]).fName), 0.0f, true, 0, 8.0f);
    Image("e_line.tga", fW / 2.0f - fP, 0.0f, true, false, 1.0f, 0);
    Text(pcBody);
}

Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players() ? GalacticSim::Player((unsigned int)iPlayer).uFaction
                                                                             : kNone;
}

bool SameFaction(int iA, int iB)
{
    return iA >= 0 && iB >= 0 && GalacticTypes::SameName(FocDatabase::Name(FactionOf(iA)), FocDatabase::Name(FactionOf(iB)));
}

bool IsSuper(Object uType)
{
    bool bSuper = false;
    GalacticTypes::ForEachListItem(uType, "CategoryMask", [&](const char* pcItem) {
        bSuper = GalacticTypes::SameName(pcItem, "Super");
        return !bSuper;
    });
    return bSuper;
}

Object Shown(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
}

const char* SideKey(int iOwner)
{
    const char* const pcName = FocDatabase::Name(FactionOf(iOwner));
    const Object uConstants = FocDatabase::TheConstants();
    char acSide[64];
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Good_Side_Name"), acSide, sizeof(acSide));
    if (GalacticTypes::SameName(pcName, acSide))
    {
        return "TEXT_GOOD_";
    }
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Evil_Side_Name"), acSide, sizeof(acSide));
    if (GalacticTypes::SameName(pcName, acSide))
    {
        return "TEXT_EVIL_";
    }
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Corrupt_Side_Name"), acSide, sizeof(acSide));
    return GalacticTypes::SameName(pcName, acSide) ? "TEXT_CORRUPT_" : "TEXT_PIRATE_";
}

bool ShowFleet(const GalacticFleetView::Spot& kSpot, bool bBuild)
{
    const unsigned int uPlanet = kSpot.uPlanet;
    if (uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const bool bArmy = kSpot.eKind == GalacticFleetView::kSpotSurface;
    unsigned int auFleets[GalacticFleetView::kMaxIconFleets];
    unsigned int uFleets = 0;
    if (!bArmy)
    {
        const GalacticFleetView::Icon* pIcons = 0;
        const unsigned int uIcons = GalacticFleetView::Icons(&pIcons);
        for (unsigned int i = 0; i < uIcons; ++i)
        {
            if (pIcons[i].uPlanet == uPlanet && pIcons[i].uIndex == kSpot.uIndex)
            {
                uFleets = pIcons[i].uFleets;
                memcpy(auFleets, pIcons[i].auFleets, sizeof(unsigned int) * uFleets);
            }
        }
        if (!uFleets)
        {
            return false;
        }
    }
    const int iLocal = GalacticSim::Local();
    const GalacticFog::Knowledge kKnow = GalacticFog::Know(uPlanet, iLocal);
    const bool bContents = bArmy ? kKnow.bGroundContents : kKnow.bFleetContents;
    const bool bCountOnly = bArmy ? kKnow.bGroundCount : kKnow.bFleetCount;
    Cell akCells[kMaxCells];
    unsigned int uCells = 0;
    bool bCount = false;
    bool bAllStealth = true;
    bool bAllRaid = !bArmy;
    const auto fnAdd = [&](unsigned int uObject, int iOwner, bool bRevealed) {
        const Object uType = Shown(GalacticSim::ObjectAt(uObject));
        for (unsigned int c = 0; c < uCells; ++c)
        {
            if (akCells[c].uType == uType)
            {
                ++akCells[c].uCount;
                akCells[c].bKnown = akCells[c].bKnown || bRevealed;
                return;
            }
        }
        if (uCells < kMaxCells)
        {
            Cell& k = akCells[uCells++];
            k.uType = uType;
            k.uCount = 1;
            k.uObject = uObject;
            k.iOwner = iOwner;
            k.bKnown = bRevealed;
        }
    };
    if (bArmy)
    {
        unsigned int auUnits[kMaxUnits];
        const unsigned int uUnits = GalacticFleetView::GroundUnits(uPlanet, auUnits, kMaxUnits);
        bool bStealth = uUnits > 0;
        for (unsigned int i = 0; i < uUnits; ++i)
        {
            bStealth = bStealth && GalacticProduction::IsStealth(Shown(GalacticSim::ObjectAt(auUnits[i])));
        }
        bAllStealth = bStealth;
        const int iOwner = GalacticSim::Planet(uPlanet).iOwner;
        const bool bHostile = !SameFaction(iOwner, iLocal);
        bool bListed = true;
        bool bReveal = !bHostile;
        if (bHostile)
        {
            bListed = !bStealth && (bContents || bCountOnly);
            bReveal = bListed && bContents;
            bCount = bListed && !bContents;
        }
        for (unsigned int i = 0; bListed && i < uUnits; ++i)
        {
            fnAdd(auUnits[i], iOwner, bReveal);
        }
    }
    else
    {
        for (unsigned int f = 0; f < uFleets; ++f)
        {
            const GalacticFleets::Fleet& kFleet = GalacticFleets::At(auFleets[f]);
            const bool bStealth = GalacticPaths::AllStealth(auFleets[f]);
            bAllStealth = bAllStealth && bStealth;
            bAllRaid = bAllRaid && GalacticFleets::IsRaidForce(auFleets[f]);
            const bool bHostile = !SameFaction(kFleet.iOwner, iLocal);
            if (bHostile)
            {
                if (bStealth || (!bContents && !bCountOnly))
                {
                    continue;
                }
                bCount = bCount || !bContents;
            }
            for (unsigned int u = GalacticFleets::First(auFleets[f]); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
            {
                if (GalacticSim::ObjectAt(u).bAlive)
                {
                    fnAdd(u, kFleet.iOwner, !bHostile || bContents);
                }
            }
        }
    }
    if (!uCells)
    {
        return false;
    }
    for (unsigned int i = 1; i < uCells; ++i)
    {
        for (unsigned int j = i; j > 0 && akCells[j].uType < akCells[j - 1].uType; --j)
        {
            const Cell kSwap = akCells[j];
            akCells[j] = akCells[j - 1];
            akCells[j - 1] = kSwap;
        }
    }
    int iStrongest = -1;
    if (bCount && kKnow.bStrongestShip)
    {
        for (unsigned int c = 0; c < uCells; ++c)
        {
            if (akCells[c].bKnown)
            {
                continue;
            }
            if (iStrongest < 0 || FocDatabase::GetFloat(akCells[c].uType, "Damage", 0.0f) >
                                      FocDatabase::GetFloat(akCells[iStrongest].uType, "Damage", 0.0f))
            {
                iStrongest = (int)c;
            }
        }
    }
    float fPop = 0.0f;
    for (unsigned int c = 0; c < uCells; ++c)
    {
        Cell& k = akCells[c];
        k.bKnown = k.bKnown || (int)c == iStrongest || IsSuper(k.uType) || GalacticFog::ObjectDetailsKnown(k.uObject, iLocal);
        fPop += FocDatabase::GetFloat(k.uType, "Population_Value", 0.0f) * (float)k.uCount;
    }
    if (!bBuild)
    {
        return true;
    }
    float afPicture[2];
    if (!GalacticFleetView::Picture(kSpot, 0, 0.0f, 0.0f, 1.0f, 1.0f, afPicture))
    {
        return false;
    }
    char acTitle[64];
    _snprintf(acTitle, sizeof(acTitle), "%s%s", SideKey(akCells[0].iOwner), bArmy ? "LAND_GARRISON" : "SPACE_FLEET");
    acTitle[sizeof(acTitle) - 1] = 0;
    const float fW = Width();
    const float fP = Padding();
    const float fShownPop = fPop > 0.0f ? fPop : 0.0f;
    Image(fPop > 0.0f ? "e_topbar.tga" : "e_topbar2.tga", fW / 2.0f - fP, 0.0f, false, false, 1.0f, 0);
    if (fPop > 0.0f)
    {
        wchar_t ac[32];
        swprintf(ac, 32, L"%.0f", (double)fPop);
        const float afGold[4] = { 1.0f, 215.0f / 255.0f, 56.0f / 255.0f, 1.0f };
        Text(ac, CenterKind(), HeaderX(Constant("Encyclopedia_Population_Offset", 11.0f)), 0.0f, false, afGold);
    }
    Item* const pPicture = NewItem();
    if (pPicture)
    {
        pPicture->bImage = true;
        pPicture->bPicture = true;
        pPicture->fX = HeaderSlots(fShownPop, true).fIcon - fP;
        pPicture->fY = Constant("Encyclopedia_Icon_Y_Offset", -12.0f);
        pPicture->fW = afPicture[0];
        pPicture->fH = afPicture[1];
        pPicture->bExclude = true;
    }
    wchar_t acHeader[128];
    Localized(acTitle, acHeader, 128);
    Text(acHeader, spcHeader, HeaderX(HeaderSlots(fShownPop, true).fName), 0.0f, true, 0, 8.0f);
    char aacMarks[2][64];
    FocUiStyle::ValueToken("icon_fleet01", "Icon_Alternate_Texture_Name", 0, aacMarks[0], 64);
    FocUiStyle::ValueToken("icon_fleet01", "Icon_Alternate_Texture_Name", 1, aacMarks[1], 64);
    int iCursor = (int)(fW - fP);
    const bool abFlags[2] = { bAllStealth, bAllRaid };
    for (int m = 0; m < 2; ++m)
    {
        if (!abFlags[m])
        {
            continue;
        }
        Item* const p = Image(aacMarks[m], 0.0f, 0.0f, false, false, 1.0f, 0);
        if (p)
        {
            const int iHalf = (int)(p->fW / 2.0f);
            p->fX = (float)(iCursor - iHalf);
            iCursor -= 2 * iHalf;
        }
    }
    Image("e_line.tga", fW / 2.0f - fP, 0.0f, true, false, 1.0f, 0);
    wchar_t acBody[256];
    acBody[0] = 0;
    if (bAllRaid)
    {
        Localized("TEXT_RAID_FLEET", acBody, 256);
        if (bAllStealth)
        {
            wchar_t acStealth[128];
            Localized("TEXT_STEALTH_FLEET", acStealth, 128);
            wcsncat(acBody, L", ", 255 - wcslen(acBody));
            wcsncat(acBody, acStealth, 255 - wcslen(acBody));
        }
    }
    else if (bAllStealth)
    {
        Localized("TEXT_STEALTH_FLEET", acBody, 256);
    }
    if (acBody[0])
    {
        Text(acBody);
    }
    const int iStep = (int)((fW - 2.0f * fP) / 6.0f);
    for (unsigned int i = 0; i < uCells; ++i)
    {
        const Cell& k = akCells[i];
        const float fX = (float)((int)(i % 6) * iStep + iStep / 2);
        const bool bLast = i % 6 == 5 || i + 1 == uCells;
        char acIcon[96];
        FirstToken(FocDatabase::Get(k.uType, "Icon_Name"), acIcon, sizeof(acIcon));
        Item* const pIcon =
            Image(k.bKnown ? (acIcon[0] ? acIcon : "i_button_temporary.tga") : "i_button_unknown.tga", fX, 0.0f, false,
                  false, 1.0f, 0);
        const float fIconH = pIcon ? pIcon->fH : (float)iStep;
        if (k.bKnown && GalacticProduction::IsStealth(k.uType))
        {
            Image("i_icon_stealth.tga", fX, 0.0f, false, true, 1.0f, 0);
        }
        if (k.uCount >= 2)
        {
            wchar_t acLabel[16];
            swprintf(acLabel, 16, L"x%u", k.uCount);
            Text(acLabel, spcBody, fX + (float)(iStep / 2) - 14.0f, -fIconH / 2.0f + 8.0f, false);
        }
        if (bLast)
        {
            RowEnd();
        }
    }
    return true;
}

bool ShowPlanet(unsigned int uPlanet, bool bIncome)
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    if (uPlanet >= GalacticSim::Planets() || GalacticSim::Planet(uPlanet).bBackground ||
        !GalacticMarkers::Discovered(uPlanet))
    {
        return false;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const Object uType = kPlanet.uType;
    const float fW = Width();
    const float fP = Padding();
    const float fPop = FocDatabase::GetFloat(uType, "Additional_Population_Capacity", 0.0f);
    float afRgb[3];
    GalacticMarkers::OwnerColor(kStart, uPlanet, afRgb);
    Image(fPop != 0.0f ? "e_topbar.tga" : "e_topbar2.tga", fW / 2.0f - fP, 0.0f, false, false, 1.0f, 0);
    if (fPop != 0.0f)
    {
        Population(fPop);
    }
    char acEmblem[64] = "";
    if (GalacticMarkers::Discovered(uPlanet) && GalacticMarkers::OwnerKnown(uPlanet))
    {
        const char* const pcOwner = FocDatabase::Name(FactionOf(kPlanet.iOwner));
        char acGood[64];
        char acEvil[64];
        FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Good_Side_Name"), acGood, sizeof(acGood));
        FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Evil_Side_Name"), acEvil, sizeof(acEvil));
        const unsigned int uEmblem =
            GalacticTypes::SameName(pcOwner, acGood) ? 0 : GalacticTypes::SameName(pcOwner, acEvil) ? 1 : 2;
        FocUiStyle::ValueToken("g_planet_fleet", "Icon_Alternate_Texture_Name", uEmblem, acEmblem, sizeof(acEmblem));
    }
    if (acEmblem[0])
    {
        Image(acEmblem, HeaderSlots(fPop, true).fIcon - fP, Constant("Encyclopedia_Icon_Y_Offset", -12.0f), false, true,
              1.0f, 0);
    }
    const Header k = HeaderSlots(fPop, acEmblem[0] != 0);
    wchar_t acName[GalacticMarkers::kMaxPlanetName];
    GalacticMarkers::PlanetName(kStart.akPlanets[uPlanet], acName);
    bool bKnown = false;
    const double dIncome = bIncome ? GalacticMarkers::VisibleIncome(uPlanet, &bKnown) : 0.0;
    const bool bCost = bKnown && floor(dIncome + 0.5) > 0.0;
    Text(acName, spcHeader, HeaderX(k.fName), 0.0f, !bCost, 0, bCost ? 0.0f : 8.0f);
    if (bCost)
    {
        Cost(dIncome);
    }
    if (!kPlanet.bDestroyed)
    {
        char acWeather[96];
        FocNumbers::Trim(FocDatabase::Get(uType, "Encyclopedia_Weather_Icon"), acWeather, sizeof(acWeather));
        Pic kSky;
        if (AtlasPic(acWeather, &kSky) && kSky.afSize[0] <= fW)
        {
            Item* const p = Image(acWeather, 0.0f, 0.0f, false, true, 1.0f, 0);
            if (p)
            {
                p->fX = (float)(int)(fW - fP) - (float)(int)(p->fW / 2.0f);
            }
        }
    }
    const int iCorruption = GalacticCorruption::Current(uPlanet);
    if (iCorruption >= 0 && GalacticMarkers::OwnerKnown(uPlanet) &&
        !FocDatabase::GetBool(FactionOf(kPlanet.iOwner), "Benefits_From_Corruption", false))
    {
        char acKey[96];
        wchar_t acCorrupt[256];
        FocUiCorrupt::ConstantToken("Corruption_Planet_Icon_Encyclopedia_Name", (unsigned int)iCorruption, acKey,
                                    sizeof(acKey));
        if (!Localized(acKey, acCorrupt, 256))
        {
            Localized("TEXT_ENCYCLOPEDIA_PLANET_CORRUPTED", acCorrupt, 256);
        }
        char acSide[64];
        FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Corrupt_Side_Name"), acSide, sizeof(acSide));
        const Object uSide = acSide[0] ? FocDatabase::Find(FocDatabase::Factions, acSide) : kNone;
        float afColor[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
        if (uSide == kNone || FocDatabase::GetFloatList(uSide, "Color", afColor, 4) < 3)
        {
            afColor[0] = afColor[1] = afColor[2] = 255.0f;
        }
        const float afTint[4] = { floorf(afColor[0] + 0.5f) / 255.0f, floorf(afColor[1] + 0.5f) / 255.0f,
                                  floorf(afColor[2] + 0.5f) / 255.0f, 1.0f };
        Text(acCorrupt, spcBody, k.fName, Constant("Encyclopedia_Class_Y_Offset", 5.0f), false, afTint);
    }
    Image("e_line.tga", fW / 2.0f - fP, 0.0f, true, false, 1.0f, 0);
    if (kPlanet.bDestroyed)
    {
        KeyText("TEXT_ENCYCLOPEDIA_PLANET_DESTROYED");
    }
    else
    {
        ListLines(uType, "Encyclopedia_Text");
    }
    Image("e_line2.tga", (float)(int)(fW / 2.0f - fP) - fP, 0.0f, true, false, 1.0f, 0);
    int aiCounts[2];
    int aiCaps[2];
    GalacticMarkers::Pips(uPlanet, aiCounts, aiCaps);
    const char* const apcBars[2] = { "i_bar_icons_space.tga", "i_bar_icons_land.tga" };
    for (int iRow = 0; iRow < 2; ++iRow)
    {
        Pic kIcon;
        if (!LoadPic(apcBars[iRow], &kIcon) || aiCaps[iRow] <= 0)
        {
            continue;
        }
        const float fIconW = kIcon.afSize[0] * 1.5f;
        for (int i = 0; i < aiCaps[iRow]; ++i)
        {
            const float fHalf = i < aiCounts[iRow] ? 1.0f : 0.5f;
            const float afTint[4] = { floorf(afRgb[0] * 255.0f + 0.5f) / 255.0f * fHalf,
                                      floorf(afRgb[1] * 255.0f + 0.5f) / 255.0f * fHalf,
                                      floorf(afRgb[2] * 255.0f + 0.5f) / 255.0f * fHalf, 1.0f };
            Item* const p =
                Image(apcBars[iRow], fIconW / 2.0f + (float)i * fIconW, 0.0f, i == aiCaps[iRow] - 1, false, 1.5f, afTint);
            if (p)
            {
                p->bPip = true;
            }
        }
    }
    return true;
}

void FirstTooltipKey(const char* pcComponent, char* acOut, size_t uSize)
{
    acOut[0] = 0;
    const FocDatabase::Node uComponent = GalacticMarkers::Component(pcComponent);
    for (FocDatabase::Node n = uComponent != kNone ? FocDatabase::FirstChild(uComponent) : kNone; n != kNone && !acOut[0];
         n = FocDatabase::NextSibling(n))
    {
        if (GalacticTypes::SameName(FocDatabase::NodeTag(n), "Tooltip_Text"))
        {
            FirstToken(FocDatabase::NodeText(n), acOut, uSize);
        }
    }
}

void SignedText(double dValue, wchar_t* acOut, unsigned int uMax)
{
    const double d = floor(dValue + 0.5);
    swprintf(acOut, uMax, dValue >= 0.0 ? L"+%.0f" : L"%.0f", d == 0.0 ? 0.0 : d);
}

void IncomeRow(const wchar_t* pcLabel, double dValue, const float* afTint, double* pdTotal)
{
    const float fRight = Width() - 2.0f * Padding();
    Text(pcLabel, (unsigned int)wcslen(pcLabel), spcBody, 0.0f, 0.0f, false, afTint, 0.0f, -1.0f, -1);
    wchar_t acValue[48];
    SignedText(dValue, acValue, 48);
    Text(acValue, spcRight, fRight, 0.0f, true, afTint);
    *pdTotal += dValue;
}

void TermLabel(const GalacticEconomy::Term& k, wchar_t* ac, unsigned int uMax)
{
    if (k.pcLabel)
    {
        if (!Localized(k.pcLabel, ac, uMax))
        {
            Widen(k.pcLabel, ac, uMax);
        }
        return;
    }
    TypeName(k.uType, ac, uMax);
}

bool ShowIncome(bool bPlanet)
{
    const int iLocal = GalacticSim::Local();
    if (iLocal < 0)
    {
        return false;
    }
    GalacticEconomy::Term akRows[kMaxTerms];
    unsigned int uRows = 0;
    double dCost = 0.0;
    int iPlanet = -1;
    if (bPlanet)
    {
        iPlanet = GalacticScene::GetSelected();
        iPlanet = iPlanet >= 0 && (unsigned int)iPlanet < GalacticSim::Planets() ? iPlanet : -1;
        bool bKnown = false;
        if (iPlanet < 0)
        {
            return false;
        }
        dCost = GalacticMarkers::VisibleIncome((unsigned int)iPlanet, &bKnown);
        if (!bKnown)
        {
            return false;
        }
        uRows = GalacticEconomy::PlanetTerms((unsigned int)iPlanet, akRows, kMaxTerms);
    }
    else
    {
        for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
        {
            if (GalacticSim::Planet(p).bBackground)
            {
                continue;
            }
            GalacticEconomy::Term akTerms[kMaxTerms];
            unsigned int uTerms = 0;
            if (GalacticSim::Planet(p).iOwner == iLocal)
            {
                uTerms = GalacticEconomy::PlanetTerms(p, akTerms, kMaxTerms);
            }
            else
            {
                akTerms[0].pcLabel = "TEXT_INCOME_SMUGGLER";
                akTerms[0].uType = FocDatabase::kNone;
                akTerms[0].fValue = GalacticEconomy::SiphonedFrom(p, iLocal);
                uTerms = akTerms[0].fValue != 0.0f ? 1 : 0;
            }
            for (unsigned int t = 0; t < uTerms; ++t)
            {
                if (GalacticSim::Planet(p).iOwner == iLocal && akTerms[t].pcLabel &&
                    strcmp(akTerms[t].pcLabel, "TEXT_INCOME_SMUGGLER") == 0)
                {
                    akTerms[t].pcLabel = "TEXT_ECONOMY_SMUGGLING";
                }
                unsigned int r = 0;
                while (r < uRows && !(akRows[r].uType == akTerms[t].uType &&
                                      (akRows[r].pcLabel == akTerms[t].pcLabel ||
                                       (akRows[r].pcLabel && akTerms[t].pcLabel &&
                                        strcmp(akRows[r].pcLabel, akTerms[t].pcLabel) == 0))))
                {
                    ++r;
                }
                if (r < uRows)
                {
                    akRows[r].fValue += akTerms[t].fValue;
                }
                else if (uRows < kMaxTerms)
                {
                    akRows[uRows++] = akTerms[t];
                }
            }
        }
    }
    const float fW = Width();
    const float fP = Padding();
    char acKey[96];
    FirstTooltipKey(bPlanet ? "Text_Planetary_Income" : "Text_Day_Credits", acKey, sizeof(acKey));
    wchar_t acTitle[256];
    Localized(acKey, acTitle, 256);
    Image("e_topbar2.tga", fW / 2.0f - fP, 0.0f, false, false, 1.0f, 0);
    Text(acTitle, spcHeader, HeaderX(Constant("Encyclopedia_Population_Offset", 11.0f)), 0.0f, !bPlanet, 0, 8.0f);
    if (bPlanet)
    {
        Cost(dCost);
    }
    Image("e_line.tga", fW / 2.0f - fP, 0.0f, true, false, 1.0f, 0);
    double dTotal = 0.0;
    for (unsigned int r = 0; r < uRows; ++r)
    {
        wchar_t acLabel[256];
        TermLabel(akRows[r], acLabel, 256);
        IncomeRow(acLabel, akRows[r].fValue, 0, &dTotal);
    }
    const Object uFaction = FactionOf(iLocal);
    if (!bPlanet && uFaction != kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false))
    {
        float af[4];
        float afTint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        if (FocDatabase::GetFloatList(uFaction, "Color", af, 4) >= 3)
        {
            for (int c = 0; c < 3; ++c)
            {
                afTint[c] = af[c] / 255.0f;
            }
        }
        wchar_t acLabel[256];
        Localized("TEXT_ENCYCLOPEDIA_PLANET_CORRUPTION_INCOME", acLabel, 256);
        IncomeRow(acLabel, 0.0, afTint, &dTotal);
    }
    Text(L" ");
    wchar_t acTotal[256];
    Localized(bPlanet ? "TEXT_TOOLTIP_CREDITS_TOTAL" : "TEXT_ECONOMY_TOTAL_INCOME", acTotal, 256);
    double dIgnored = 0.0;
    IncomeRow(acTotal, 0.0, 0, &dIgnored);
    if (spDeck->uItems)
    {
        Item& kLast = spDeck->aItems[spDeck->uItems - 1];
        SignedText(dTotal, kLast.acText, kItemText);
        kLast.uLength = (unsigned int)wcslen(kLast.acText);
    }
    return true;
}

void PickSubject(Subject* pOut, int* piHover)
{
    memset(pOut, 0, sizeof(*pOut));
    *piHover = -1;
    if (!sbPointer || !GalacticSim::Running())
    {
        return;
    }
    const int iX = (int)sfX;
    const int iY = (int)sfY;
    if (FocUiSlice::IsOpen())
    {
        const int iRow = FocUiSlice::HoverRow(iX, iY, piHover);
        const Object uType = iRow >= 0 ? FocUiSlice::Row((unsigned int)iRow).uType : kNone;
        if (uType != kNone)
        {
            pOut->uKind = FocUiCard::kSlice;
            pOut->uIndex = (unsigned int)iRow;
            pOut->uType = uType;
        }
        return;
    }
    if (FocUiCovert::IsOpen())
    {
        const int iRow = FocUiCovert::HoverRow(iX, iY, piHover);
        const Object uType = iRow >= 0 ? FocUiCovert::RowType((unsigned int)iRow) : kNone;
        if (uType != kNone)
        {
            pOut->uKind = FocUiCard::kSlice;
            pOut->uIndex = (unsigned int)iRow;
            pOut->uType = uType;
        }
        else if (iRow >= 0)
        {
            pOut->uKind = FocUiCard::kMap;
            pOut->uIndex = (kMarketGroup << 16) | (unsigned int)iRow;
        }
        return;
    }
    if (FocUiCorrupt::IsOpen())
    {
        FocUiCorrupt::Tip kTip;
        if (FocUiCorrupt::Hover(iX, iY, piHover, &kTip))
        {
            pOut->uKind = FocUiCard::kMap;
            pOut->uIndex = ((5u + kTip.uKind) << 16) | (unsigned int)(kTip.iType + 1);
            pOut->uType = kTip.uType;
        }
        return;
    }
    *piHover = FocUi::Pick(iX, iY, 1, FocUi::Count());
    if (*piHover >= 0)
    {
        const FocUi::Widget& w = FocUi::At((unsigned int)*piHover);
        if (_strnicmp(w.acName, "b_Create_", 9) == 0 && w.bVisible && w.uType != kNone)
        {
            pOut->uKind = FocUiCard::kBuild;
            pOut->uIndex = (unsigned int)*piHover;
            pOut->uType = w.uType;
            pOut->fPrice = w.fPrice;
            pOut->pcReason = w.pcReason && strncmp(w.pcReason, kProductionPrefix, sizeof(kProductionPrefix) - 1) == 0
                                 ? w.pcReason
                                 : 0;
            return;
        }
        FocUiFleet::Hover(*piHover);
        FocUiHeroBar::Hover(*piHover);
    }
    if (sbOffered)
    {
        *pOut = skOffer;
        return;
    }
    if (*piHover < 0)
    {
        const char* const apcIncome[2] = { "Text_Day_Credits", "Text_Planetary_Income" };
        for (unsigned int i = 0; i < 2; ++i)
        {
            const int iWidget = FocUi::Find(apcIncome[i]);
            const int* const r = iWidget >= 0 ? FocUi::At((unsigned int)iWidget).aiRect : 0;
            if (r && FocUi::At((unsigned int)iWidget).bVisible && iX >= r[0] && iY >= r[1] && iX < r[0] + r[2] &&
                iY < r[1] + r[3])
            {
                pOut->uKind = FocUiCard::kIncome;
                pOut->uIndex = i;
                return;
            }
        }
    }
    if (!sbIdle || FocUi::Covers(iX, iY))
    {
        return;
    }
    int iMark = -2;
    const int iMarked = GalacticMarkers::PickCorruption(sfX, sfY, &iMark);
    if (iMarked >= 0)
    {
        pOut->uKind = FocUiCard::kMap;
        pOut->uIndex = (5u << 16) | (unsigned int)iMarked;
        pOut->pcReason = iMark < 0 ? "TEXT_TOOLTIP_CLICK_FOR_INFO" : 0;
        return;
    }
    const int iWeather = GalacticMarkers::PickWeather(sfX, sfY);
    if (iWeather >= 0)
    {
        pOut->uKind = FocUiCard::kFeature;
        pOut->uIndex = (unsigned int)iWeather;
        return;
    }
    const int iAbility = GalacticMarkers::PickAbility(sfX, sfY);
    if (iAbility >= 0)
    {
        pOut->uKind = FocUiCard::kMap;
        pOut->uIndex = (4u << 16) | (unsigned int)iAbility;
        return;
    }
    GalacticFleetView::Spot kSpot;
    const bool bSpot = GalacticFleetView::PickSpot(sfX, sfY, &kSpot);
    if (bSpot && (kSpot.eKind == GalacticFleetView::kSpotStack || kSpot.eKind == GalacticFleetView::kSpotSurface))
    {
        if (ShowFleet(kSpot, false))
        {
            pOut->uKind = FocUiCard::kFleet;
            pOut->uIndex = kSpot.uPlanet * 8u + (kSpot.eKind == GalacticFleetView::kSpotSurface ? 7u : kSpot.uIndex);
            pOut->kSpot = kSpot;
        }
        return;
    }
    if (bSpot)
    {
        return;
    }
    const int iPlanet = GalacticMarkers::PickLabel(sfX, sfY);
    if (iPlanet >= 0 && (unsigned int)iPlanet < GalacticSim::Planets() && !GalacticSim::Planet((unsigned int)iPlanet).bBackground &&
        GalacticMarkers::Discovered((unsigned int)iPlanet))
    {
        pOut->uKind = FocUiCard::kPlanet;
        pOut->uIndex = (unsigned int)iPlanet;
    }
}

bool ShowCorruption(unsigned int uKind, unsigned int uAt, Object uType)
{
    char acIcon[96] = "";
    char acTitle[96] = "";
    char acBody[96] = "";
    wchar_t acTitleText[256] = L"";
    wchar_t acBodyText[1100] = L"";
    int iType = (int)uAt - 1;
    if (uKind == FocUiCorrupt::kTipChoice && (iType < 0 || !FocUiCorrupt::Choice((unsigned int)iType, &iType, acBody,
                                                                                   sizeof(acBody))))
    {
        return false;
    }
    if (uKind == FocUiCorrupt::kTipNone)
    {
        if (uAt >= GalacticSim::Planets())
        {
            return false;
        }
        const int iCurrent = GalacticCorruption::Current(uAt);
        if (iCurrent < 0)
        {
            FocUiCorrupt::ConstantToken("Corruption_Mission_Requirement_Icon_Name", 9, acIcon, sizeof(acIcon));
            strcpy(acTitle, "TEXT_CORRUPTION_ENCYCLOPEDIA_TITLE");
        }
        else
        {
            FocUiCorrupt::ConstantToken("Corruption_Mission_Requirement_Icon_Name", (unsigned int)iCurrent, acIcon,
                                        sizeof(acIcon));
            FocUiCorrupt::ConstantToken("Corruption_Planet_Icon_Encyclopedia_Name", (unsigned int)iCurrent, acTitle,
                                        sizeof(acTitle));
            FocUiCorrupt::ConstantToken("Corruption_Planet_Icon_Encyclopedia_Desc", (unsigned int)iCurrent, acBody,
                                        sizeof(acBody));
        }
    }
    else if (uKind == FocUiCorrupt::kTipChoice || uKind == FocUiCorrupt::kTipMission)
    {
        if (iType < 0)
        {
            return false;
        }
        FocUiCorrupt::ConstantToken("Corruption_Mission_Requirement_Icon_Name", (unsigned int)iType, acIcon,
                                    sizeof(acIcon));
        FocUiCorrupt::ConstantToken("Corruption_Choice_Name", (unsigned int)iType, acTitle, sizeof(acTitle));
        if (uKind == FocUiCorrupt::kTipChoice && !acBody[0])
        {
            FocUiCorrupt::ConstantToken("Corruption_Choice_Encyclopedia", (unsigned int)iType, acBody, sizeof(acBody));
        }
        else
        {
            strcpy(acBody, "TEXT_CORRUPTION_MISSION_REQUIREMENT");
        }
    }
    else
    {
        if (uType == kNone)
        {
            return false;
        }
        if (uKind == FocUiCorrupt::kTipUnit)
        {
            FocNumbers::Trim(FocDatabase::Get(uType, "Icon_Name"), acIcon, sizeof(acIcon));
        }
        else
        {
            FocUiCorrupt::ConstantToken("Corruption_Mission_Requirement_Icon_Name", 8, acIcon, sizeof(acIcon));
        }
        char acId[96];
        FocNumbers::Trim(FocDatabase::Get(uType, "Text_ID"), acId, sizeof(acId));
        if (!Localized(acId, acTitleText, 256))
        {
            const char* const pc = FocDatabase::Name(uType);
            unsigned int u = 0;
            for (; pc && pc[u] && u + 1 < 256; ++u)
            {
                acTitleText[u] = (wchar_t)(unsigned char)pc[u];
            }
            acTitleText[u] = 0;
        }
        strcpy(acBody, uKind == FocUiCorrupt::kTipUnit ? "TEXT_CORRUPTION_UNIT_REQUIREMENT"
                                                       : "TEXT_CORRUPTION_PLANET_REQUIREMENT");
    }
    if (acTitle[0])
    {
        Localized(acTitle, acTitleText, 256);
    }
    if (acBody[0])
    {
        Localized(acBody, acBodyText, 1100);
    }
    Pic kAtlas;
    if (!AtlasPic(acIcon, &kAtlas))
    {
        acIcon[0] = 0;
    }
    ShowInfo(acIcon, acTitleText, acBodyText);
    return true;
}

bool ShowMarket(unsigned int uRow)
{
    FocDatabase::Node uItem = FocDatabase::kNone;
    Object uFaction = kNone;
    unsigned int uTech = 0;
    if (!FocUiCovert::MarketTip(uRow, &uItem, &uFaction, &uTech))
    {
        return false;
    }
    char acIcon[96] = "";
    char acKey[96];
    wchar_t acTitle[256];
    wchar_t acBody[1100];
    if (uTech)
    {
        char acPrefix[64] = "";
        if (uFaction != kNone)
        {
            FocNumbers::Trim(FocDatabase::Get(uFaction, "Tech_Level_Icon_Name"), acPrefix, sizeof(acPrefix));
        }
        snprintf(acIcon, sizeof(acIcon), "%s%u.tga", acPrefix, uTech);
        Localized("TEXT_TECH", acTitle, 240);
        const size_t uLength = wcslen(acTitle);
        swprintf(acTitle + uLength, 256 - uLength, L" %u", uTech);
        snprintf(acKey, sizeof(acKey), "%s_BM_TECH_%u", uFaction != kNone ? FocDatabase::Name(uFaction) : "", uTech);
        _strupr(acKey);
        Localized(acKey, acBody, 1100);
        ShowInfo(acIcon, acTitle, acBody);
        return true;
    }
    FocNumbers::Trim(GalacticTypes::NodeValue(uItem, "Icon_Name"), acIcon, sizeof(acIcon));
    FocNumbers::Trim(GalacticTypes::NodeValue(uItem, "Localized_Name"), acKey, sizeof(acKey));
    if (!Localized(acKey, acTitle, 256))
    {
        Widen(FocDatabase::NodeName(uItem), acTitle, 256);
    }
    FocNumbers::Trim(GalacticTypes::NodeValue(uItem, "Localized_Description"), acKey, sizeof(acKey));
    Localized(acKey, acBody, 1100);
    ShowInfo(acIcon, acTitle, acBody);
    const float fP = Padding();
    Image("e_line2.tga", (float)(int)(Width() / 2.0f - fP) - fP, 0.0f, true, false, 1.0f, 0);
    Pic kFrame;
    if (!LoadPic("e_against_frame.tga", &kFrame))
    {
        return true;
    }
    const int iStep = (int)(kFrame.afSize[0] / 3.0f);
    Image("e_against_frame.tga", (float)(int)(kFrame.afSize[0] / 2.0f) - fP, 0.0f, false, false, 1.0f, 0);
    const char* pcUnits = GalacticTypes::NodeValue(uItem, "Used_By_Units");
    for (int i = 0; i < 3 && pcUnits; ++i)
    {
        pcUnits = FocNumbers::NextToken(pcUnits, " ,\t\r\n", acKey, sizeof(acKey));
        const Object uUnit = pcUnits && acKey[0] ? FocDatabase::Find(FocDatabase::GameObjects, acKey) : kNone;
        if (uUnit != kNone)
        {
            FocNumbers::Trim(FocDatabase::Get(uUnit, "Icon_Name"), acIcon, sizeof(acIcon));
            Image(acIcon, (float)(i * iStep + iStep / 2) - fP, 0.0f, false, false, 1.0f, 0);
        }
    }
    RowEnd();
    return true;
}

bool Content(const Subject& k)
{
    spDeck->uItems = 0;
    spDeck->uDropped = 0;
    switch (k.uKind)
    {
    case FocUiCard::kBuild:
        return ShowType(k.uType, true, (double)k.fPrice);
    case FocUiCard::kSlice:
    case FocUiCard::kOverview:
    case FocUiCard::kPad:
    case FocUiCard::kDialog:
        return k.uType != kNone && ShowType(k.uType, false, 0.0);
    case FocUiCard::kFleet:
        return ShowFleet(k.kSpot, true);
    case FocUiCard::kPlanet:
        return ShowPlanet(k.uIndex, false);
    case FocUiCard::kIncome:
        return ShowIncome(k.uIndex == 1);
    case FocUiCard::kFeature:
    {
        if (k.uIndex >= GalacticSim::Planets())
        {
            return false;
        }
        const Object uType = GalacticSim::Planet(k.uIndex).uType;
        char acIcon[96];
        FocNumbers::Trim(FocDatabase::Get(uType, "Encyclopedia_Weather_Icon"), acIcon, sizeof(acIcon));
        Pic kAtlas;
        if (!AtlasPic(acIcon, &kAtlas))
        {
            acIcon[0] = 0;
        }
        char acTitleKey[96];
        FocNumbers::Trim(FocDatabase::Get(uType, "Encyclopedia_Weather_Name"), acTitleKey, sizeof(acTitleKey));
        char acBodyKey[96];
        acBodyKey[0] = 0;
        GalacticTypes::ForEachListItem(uType, "Encyclopedia_Weather_Info", [&](const char* pcItem) {
            strncpy(acBodyKey, pcItem, sizeof(acBodyKey) - 1);
            acBodyKey[sizeof(acBodyKey) - 1] = 0;
            return false;
        });
        wchar_t acTitle[256];
        wchar_t acBody[1100];
        Localized(acTitleKey, acTitle, 256);
        Localized(acBodyKey, acBody, 1100);
        ShowInfo(acIcon, acTitle, acBody);
        return true;
    }
    case FocUiCard::kMap:
    {
        const unsigned int uGroup = k.uIndex >> 16;
        const unsigned int uAt = k.uIndex & 0xFFFFu;
        if (uGroup == kMarketGroup)
        {
            return ShowMarket(uAt);
        }
        if (uGroup >= 5)
        {
            return ShowCorruption(uGroup - 5, uAt, k.uType);
        }
        if (uGroup <= 2)
        {
            return k.uType != kNone && ShowType(k.uType, false, 0.0);
        }
        if (uGroup == 3)
        {
            Subject kWeather = k;
            kWeather.uKind = FocUiCard::kFeature;
            kWeather.uIndex = uAt;
            return Content(kWeather);
        }
        if (uGroup != 4 || uAt >= GalacticSim::Planets())
        {
            return false;
        }
        const Object uType = GalacticSim::Planet(uAt).uType;
        char acIcon[96];
        FocNumbers::Trim(FocDatabase::Get(uType, "Planet_Ability_Icon"), acIcon, sizeof(acIcon));
        Pic kAtlas;
        if (!AtlasPic(acIcon, &kAtlas))
        {
            acIcon[0] = 0;
        }
        char acTitleKey[96];
        FocNumbers::Trim(FocDatabase::Get(uType, "Describe_Advantage"), acTitleKey, sizeof(acTitleKey));
        char acBodyKey[96];
        acBodyKey[0] = 0;
        GalacticTypes::ForEachListItem(uType, "Encyclopedia_Text", [&](const char* pcItem) {
            strncpy(acBodyKey, pcItem, sizeof(acBodyKey) - 1);
            acBodyKey[sizeof(acBodyKey) - 1] = 0;
            return false;
        });
        wchar_t acTitle[256];
        wchar_t acBody[1100];
        Localized(acTitleKey, acTitle, 256);
        Localized(acBodyKey, acBody, 1100);
        ShowInfo(acIcon, acTitle, acBody);
        return true;
    }
    default:
        return false;
    }
}

void TipLines(const char* pcReason)
{
    suTip = 0;
    wchar_t acText[512];
    const unsigned int uLength = Localized(pcReason, acText, 512);
    const float fCount = Pair(kTipText, "Size", 0, 60.0f);
    unsigned int uAt = 0;
    while (uAt <= uLength && suTip < kTipLines)
    {
        unsigned int uEnd = uAt;
        while (uEnd < uLength && acText[uEnd] != L'\n')
        {
            ++uEnd;
        }
        unsigned int auStart[kTipLines];
        unsigned int auLength[kTipLines];
        const unsigned int uLines = Lines(acText + uAt, uEnd - uAt, fCount, auStart, auLength, kTipLines - suTip);
        for (unsigned int i = 0; i < uLines; ++i)
        {
            Item& k = saTip[suTip++];
            memset(&k, 0, sizeof(k));
            memcpy(k.acText, acText + uAt + auStart[i], auLength[i] * sizeof(wchar_t));
            k.acText[auLength[i]] = 0;
            k.uLength = auLength[i];
            k.pcKind = kTipText;
        }
        uAt = uEnd + 1;
    }
}

unsigned int Hash(unsigned int uHash, const void* p, size_t uSize)
{
    const unsigned char* pc = (const unsigned char*)p;
    for (size_t i = 0; i < uSize; ++i)
    {
        uHash = (uHash ^ pc[i]) * 16777619u;
    }
    return uHash;
}

void Ink(const Item& k, float afInk[3])
{
    for (int c = 0; c < 3; ++c)
    {
        afInk[c] = k.bTint ? k.afTint[c] : k.kStyle.afColor[c];
    }
}

void BuildText(unsigned int uWidth, unsigned int uHeight)
{
    unsigned int uSignature = 2166136261u;
    uSignature = Hash(uSignature, &uWidth, sizeof(uWidth));
    uSignature = Hash(uSignature, &uHeight, sizeof(uHeight));
    for (unsigned int pass = 0; pass < 4; ++pass)
    {
        Item* const pItems = pass == 3 ? skHelp.aItems : pass == 2 ? skZoomed.aItems : pass ? saTip : skCard.aItems;
        const unsigned int uCount = pass == 3 ? skHelp.uItems : pass == 2 ? skZoomed.uItems : pass ? suTip : skCard.uItems;
        for (unsigned int i = 0; i < uCount; ++i)
        {
            Item& k = pItems[i];
            if (k.bImage || !k.uLength)
            {
                continue;
            }
            FocUiStyle::ReadStyle(k.pcKind, false, &k.kStyle);
            k.kStyle.bEmboss = false;
            float afInk[3];
            Ink(k, afInk);
            const unsigned int auSlot[2] = { pass, i };
            uSignature = Hash(uSignature, auSlot, sizeof(auSlot));
            uSignature = Hash(uSignature, k.acText, k.uLength * sizeof(wchar_t));
            uSignature = Hash(uSignature, k.pcKind, strlen(k.pcKind));
            uSignature = Hash(uSignature, afInk, sizeof(afInk));
        }
    }
    const bool bRebuild = !spText || uSignature != suTextSignature;
    if (bRebuild)
    {
        delete spText;
        spText = 0;
        if (!GalacticText::Begin())
        {
            return;
        }
    }
    static GalacticText::Label sakLabels[kMaxItems * 3 + kTipLines];
    static bool sabLabels[kMaxItems * 3 + kTipLines];
    unsigned int uSlot = 0;
    for (unsigned int pass = 0; pass < 4; ++pass)
    {
        Item* const pItems = pass == 3 ? skHelp.aItems : pass == 2 ? skZoomed.aItems : pass ? saTip : skCard.aItems;
        const unsigned int uCount = pass == 3 ? skHelp.uItems : pass == 2 ? skZoomed.uItems : pass ? suTip : skCard.uItems;
        for (unsigned int i = 0; i < uCount; ++i, ++uSlot)
        {
            Item& k = pItems[i];
            if (k.bImage || !k.uLength)
            {
                k.bLabel = false;
                continue;
            }
            if (bRebuild)
            {
                float afInk[3];
                Ink(k, afInk);
                sabLabels[uSlot] = FocUiStyle::AddText(k.acText, k.uLength, k.kStyle, afInk, &sakLabels[uSlot]);
            }
            k.bLabel = sabLabels[uSlot];
            k.kLabel = sakLabels[uSlot];
        }
    }
    if (bRebuild)
    {
        spText = GalacticText::End();
        suTextSignature = uSignature;
        suTextWidth = uWidth;
        suTextHeight = uHeight;
    }
}

unsigned int Faded(const float afTint[4], float fAlpha)
{
    return GalacticMaterial::Color(afTint[0], afTint[1], afTint[2], afTint[3] * fAlpha);
}

void DrawPic(const GalacticMath::Matrix& kScreen, const Pic& kPic, float fX, float fY, float fW, float fH,
             unsigned int uColor, bool bAdditive)
{
    if (!kPic.pTexture)
    {
        return;
    }
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(fX, fY, fW, fH, kPic.afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(bAdditive, false, GalacticMaterial::PrimLinear, kScreen, kPic.pTexture, akQuad, 2);
}

void DrawText(const GalacticMath::Matrix& kScreen, const Item& k, float fLeft, float fCy, float fAlpha)
{
    if (!k.bLabel || !spText)
    {
        return;
    }
    const float fAtlas = (float)GalacticText::kAtlasSize;
    const float fW = (float)k.kLabel.uWidth * k.kStyle.fScale;
    const float fH = (float)k.kLabel.uHeight * k.kStyle.fScale;
    const int iAlign = k.iAlign >= 0 ? k.iAlign : k.kStyle.iAlign;
    const float fX = fLeft - (iAlign == 1 ? 0.0f : iAlign == 2 ? fW : fW * 0.5f);
    const float afUv[4] = { k.kLabel.uX / fAtlas, k.kLabel.uY / fAtlas, (k.kLabel.uX + k.kLabel.uWidth) / fAtlas,
                            (k.kLabel.uY + k.kLabel.uHeight) / fAtlas };
    const float fInkAlpha = k.bTint ? k.afTint[3] : k.kStyle.afColor[3];
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fCy - fH * 0.5f + 0.5f), fW, fH, afUv,
                                GalacticMaterial::Color(1.0f, 1.0f, 1.0f, fInkAlpha * fAlpha), akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spText, akQuad, 2);
}

void HideWidgets(Deck& kDeck)
{
    if (!kDeck.bShown)
    {
        return;
    }
    const bool bCard = &kDeck == &skCard;
    const int aiWidgets[8] = { kDeck.iBack, kDeck.iEdge, kDeck.iGlow, kDeck.iIcon, kDeck.iHeader, kDeck.iPips,
                               bCard ? siTipBackWidget : -1, bCard ? siTipTextWidget : -1 };
    for (int i = 0; i < 8; ++i)
    {
        FocUi::SetVisible(aiWidgets[i], false);
    }
    for (unsigned int i = 0; i < kDeck.uLines; ++i)
    {
        FocUi::SetVisible(kDeck.aiLines[i], false);
    }
    kDeck.bShown = false;
}

void ShowWidget(int iWidget, float fX, float fY, float fW, float fH, const wchar_t* pcText)
{
    if (iWidget < 0)
    {
        return;
    }
    const float afRect[4] = { fX, fY, fW, fH };
    FocUi::SetScreenRect(iWidget, afRect);
    FocUi::SetText(iWidget, pcText ? pcText : L"");
    FocUi::SetVisible(iWidget, true);
}

void Paint(const GalacticMath::Matrix& kScreen, unsigned int uHeight, float fAlpha, const float afAnchor[2])
{
    const float s = FocUi::Scale();
    const float fH = (float)uHeight;
    const float fW = Width();
    const float afPad[2] = { Pair(spcBack, "Offset", 0, 5.0f), Pair(spcBack, "Offset", 1, 2.0f) };
    const float afDefault[2] = { Pair(spcBack, "Default_Offset", 0, 0.0f), Pair(spcBack, "Default_Offset", 1, 0.0f) };
    float afHeights[kMaxItems];
    unsigned int auRowStart[kMaxItems + 1];
    unsigned int uRows = 0;
    float fHeight = 0.0f;
    for (unsigned int i = 0; i < spDeck->uItems;)
    {
        auRowStart[uRows] = i;
        float fRow = 0.0f;
        bool bEnd = false;
        for (; i < spDeck->uItems && !bEnd; ++i)
        {
            fRow = !spDeck->aItems[i].bExclude && spDeck->aItems[i].fH > fRow ? spDeck->aItems[i].fH : fRow;
            bEnd = spDeck->aItems[i].bEnd;
        }
        afHeights[uRows++] = fRow;
        fHeight += fRow;
    }
    auRowStart[uRows] = spDeck->uItems;
    fHeight += afPad[1];
    const float fX = afAnchor[0] + afDefault[0] + fW / 2.0f;
    const float fY = afAnchor[1] + afDefault[1];
    const float fCy = fY + fHeight / 2.0f;
    char acGlow[96];
    char acEdge[96];
    char acBlank[96];
    FocUiStyle::ValueToken(spcBack, "Icon_Alternate_Texture_Name", 1, acGlow, sizeof(acGlow));
    FocUiStyle::ValueToken(spcBack, "Icon_Alternate_Texture_Name", 0, acEdge, sizeof(acEdge));
    FocUiStyle::ValueToken(spcBack, "Blank_Texture_Name", 0, acBlank, sizeof(acBlank));
    const bool bAdditive = FocUiStyle::Yes(spcBack, "Lower_Effect_Additive");
    const float afGrey[4] = { 128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f };
    const float afWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    const struct
    {
        const char* pcName;
        float fGrow;
        const float* afTint;
        bool bAdditive;
        int iWidget;
    } akLayers[3] = { { acGlow, 16.0f, afGrey, bAdditive, spDeck->iGlow },
                      { acEdge, 2.0f, afWhite, false, spDeck->iEdge },
                      { acBlank, 0.0f, afWhite, false, spDeck->iBack } };
    for (int l = 0; l < 3; ++l)
    {
        const float fLayerW = (fW + (s > 0.0f ? akLayers[l].fGrow / s : 0.0f)) * s;
        const float fLayerH = (fHeight + (s > 0.0f ? akLayers[l].fGrow / s : 0.0f)) * s;
        const float fLeft = fX * s - fLayerW * 0.5f;
        const float fTop = fH - fCy * s - fLayerH * 0.5f;
        Pic kPic;
        if (LoadPic(akLayers[l].pcName, &kPic))
        {
            DrawPic(kScreen, kPic, fLeft, fTop, fLayerW, fLayerH, Faded(akLayers[l].afTint, fAlpha), akLayers[l].bAdditive);
        }
        ShowWidget(akLayers[l].iWidget, fLeft, fTop, fLayerW, fLayerH, 0);
    }
    const float fLeft = fX - fW / 2.0f + afPad[0];
    float fTop = fY + fHeight;
    bool bIcon = false;
    bool bHeader = false;
    unsigned int uLine = 0;
    float afPips[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    bool bPips = false;
    for (unsigned int r = 0; r < uRows; ++r)
    {
        const float fCenter = fTop - afHeights[r] / 2.0f;
        fTop -= afHeights[r];
        for (unsigned int i = auRowStart[r]; i < auRowStart[r + 1]; ++i)
        {
            const Item& k = spDeck->aItems[i];
            const float fIx = (fLeft + k.fX) * s;
            const float fIy = fH - (fCenter + k.fY) * s;
            if (k.bImage)
            {
                const float fIw = k.fW * s;
                const float fIh = k.fH * s;
                if (k.bPicture)
                {
                    float afSize[2];
                    GalacticFleetView::Picture(skShown.kSpot, &kScreen, fIx, fIy, s, fAlpha, afSize);
                }
                else
                {
                    DrawPic(kScreen, k.kPic, fIx - fIw * 0.5f, fIy - fIh * 0.5f, fIw, fIh,
                            Faded(k.bTint ? k.afTint : afWhite, fAlpha), false);
                }
                if (k.bPip)
                {
                    const float afPip[4] = { fIx - fIw * 0.5f, fIy - fIh * 0.5f, fIx + fIw * 0.5f, fIy + fIh * 0.5f };
                    for (int c = 0; c < 4; ++c)
                    {
                        afPips[c] = !bPips ? afPip[c] : c < 2 ? fminf(afPips[c], afPip[c]) : fmaxf(afPips[c], afPip[c]);
                    }
                    bPips = true;
                }
                if (k.bExclude && !bIcon)
                {
                    ShowWidget(spDeck->iIcon, fIx - fIw * 0.5f, fIy - fIh * 0.5f, fIw, fIh, 0);
                    bIcon = true;
                }
                continue;
            }
            DrawText(kScreen, k, fIx, fIy, fAlpha);
            if (!k.uLength)
            {
                continue;
            }
            const float fTw = k.bLabel ? (float)k.kLabel.uWidth * k.kStyle.fScale : 0.0f;
            const float fTh = k.fH * s;
            const int iAlign = k.iAlign >= 0 ? k.iAlign : k.kStyle.iAlign;
            const float fTx = fIx - (iAlign == 1 ? 0.0f : iAlign == 2 ? fTw : fTw * 0.5f);
            if (!bHeader && k.pcKind == spcHeader)
            {
                ShowWidget(spDeck->iHeader, fTx, fIy - fTh * 0.5f, fTw, fTh, k.acText);
                bHeader = true;
            }
            else if (uLine < spDeck->uLines)
            {
                ShowWidget(spDeck->aiLines[uLine++], fTx, fIy - fTh * 0.5f, fTw, fTh, k.acText);
            }
        }
    }
    for (; uLine < spDeck->uLines; ++uLine)
    {
        FocUi::SetVisible(spDeck->aiLines[uLine], false);
    }
    if (bPips)
    {
        ShowWidget(spDeck->iPips, afPips[0], afPips[1], afPips[2] - afPips[0], afPips[3] - afPips[1], 0);
    }
    else
    {
        FocUi::SetVisible(spDeck->iPips, false);
    }
    if (!bIcon)
    {
        FocUi::SetVisible(spDeck->iIcon, false);
    }
    if (!bHeader)
    {
        FocUi::SetVisible(spDeck->iHeader, false);
    }
    spDeck->bShown = true;
}

void ResetDeck(Deck& kDeck)
{
    kDeck.uItems = 0;
    kDeck.uDropped = 0;
    kDeck.iBack = kDeck.iEdge = kDeck.iGlow = kDeck.iIcon = kDeck.iHeader = kDeck.iPips = -1;
    for (unsigned int i = 0; i < kLines; ++i)
    {
        kDeck.aiLines[i] = -1;
    }
    kDeck.uLines = 0;
    kDeck.bShown = false;
}

const char* Zoomed(const char* pcZoomed, const char* pcCard)
{
    return GalacticMarkers::Component(pcZoomed) != kNone ? pcZoomed : pcCard;
}

void UseDeck(Deck& kDeck)
{
    spDeck = &kDeck;
    const bool bZoomed = &kDeck == &skZoomed;
    spcBack = bZoomed ? Zoomed(kZoomedBack, kBack) : kBack;
    spcHeader = bZoomed ? Zoomed(kZoomedHeaderText, kHeaderText) : kHeaderText;
    spcBody = bZoomed ? Zoomed(kZoomedText, kBodyText) : &kDeck == &skHelp ? Zoomed(kHelpText, kBodyText) : kBodyText;
    spcRight = bZoomed ? Zoomed(kZoomedRightText, kRightText) : kRightText;
    spcCenter = bZoomed ? Zoomed(kZoomedCenterText, kCenterText) : kCenterText;
    spcCost = bZoomed ? Zoomed(kZoomedCostText, kCostText) : kCostText;
}

bool ZoomedAnchor(unsigned int uHeight, float afOut[2])
{
    const int iInfo = FocUi::Find(kInfoButton);
    const float s = FocUi::Scale();
    if (iInfo < 0 || s <= 0.0f)
    {
        return false;
    }
    const FocUi::Widget& w = FocUi::At((unsigned int)iInfo);
    if (!w.bVisible)
    {
        return false;
    }
    afOut[0] = ((float)w.aiRect[0] + (float)w.aiRect[2] * 0.5f) / s;
    afOut[1] = ((float)uHeight - ((float)w.aiRect[1] + (float)w.aiRect[3] * 0.5f)) / s;
    return true;
}

int ZoomedPlanet()
{
    if (GalacticCamera::GetState() != GalacticCamera::StateFocused || !FocUiFleet::Shown() || FocUiMap::IsOpen())
    {
        return -1;
    }
    return FocUiFleet::Planet();
}

void LogZoomed(int iPlanet, const float afAnchor[2])
{
    if (iPlanet == siZoomedLogged)
    {
        return;
    }
    siZoomedLogged = iPlanet;
    if (iPlanet < 0)
    {
        LOG(LogEaw, Inform, "focui card: zoomed card hidden");
        return;
    }
    LOG(LogEaw, Inform, "focui card: zoomed card planet %s, %u items, anchor %.2f %.2f, components %s %s %s %s",
        FocDatabase::Name(GalacticSim::Planet((unsigned int)iPlanet).uType), skZoomed.uItems, afAnchor[0], afAnchor[1],
        spcBack, spcHeader, spcBody, spcCost);
}

void PaintTip(const GalacticMath::Matrix& kScreen, unsigned int uWidth, unsigned int uHeight)
{
    if (!suTip)
    {
        FocUi::SetVisible(siTipBackWidget, false);
        FocUi::SetVisible(siTipTextWidget, false);
        return;
    }
    const float s = FocUi::Scale();
    float fPitch = 0.0f;
    float fWidest = 0.0f;
    for (unsigned int i = 0; i < suTip; ++i)
    {
        const Item& k = saTip[i];
        const float fLineW = k.bLabel ? (float)k.kLabel.uWidth * k.kStyle.fScale : 0.0f;
        const float fLineH = k.bLabel ? (float)k.kLabel.uHeight * k.kStyle.fScale : 0.0f;
        fWidest = fLineW > fWidest ? fLineW : fWidest;
        fPitch = fLineH > fPitch ? fLineH : fPitch;
    }
    const float fBoxW = ceilf(fWidest) + 4.0f + 2.0f;
    const float fBoxH = (float)suTip * (fPitch + 2.0f) + 2.0f + 2.0f;
    const float fMarginX = 8192.0f / (float)uWidth * s;
    const float fMarginY = 18432.0f / (float)uHeight * s;
    float fLeft = safLinkedAt[0] + fMarginX;
    float fTop = safLinkedAt[1] + fMarginY;
    if (fLeft + fBoxW >= (float)uWidth)
    {
        fLeft = safLinkedAt[0] - fMarginX - fBoxW;
    }
    if (fTop + fBoxH >= (float)uHeight)
    {
        fTop = safLinkedAt[1] - fBoxH;
    }
    char acFrame[96];
    char acBlank[96];
    FocUiStyle::ValueToken(kTipBack, "Icon_Alternate_Texture_Name", 0, acFrame, sizeof(acFrame));
    FocUiStyle::ValueToken(kTipBack, "Blank_Texture_Name", 0, acBlank, sizeof(acBlank));
    const float afWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    Pic kPic;
    if (LoadPic(acFrame, &kPic))
    {
        DrawPic(kScreen, kPic, fLeft, fTop, fBoxW, fBoxH, Faded(afWhite, 1.0f), false);
    }
    if (LoadPic(acBlank, &kPic))
    {
        DrawPic(kScreen, kPic, fLeft + 1.0f, fTop + 1.0f, fBoxW - 2.0f, fBoxH - 2.0f, Faded(afWhite, 1.0f), false);
    }
    ShowWidget(siTipBackWidget, fLeft, fTop, fBoxW, fBoxH, 0);
    for (unsigned int i = 0; i < suTip; ++i)
    {
        Item& k = saTip[i];
        k.iAlign = 1;
        const float fLineTop = fTop + 3.0f + (float)i * (fPitch + 2.0f);
        DrawText(kScreen, k, fLeft + 3.0f, fLineTop + fPitch * 0.5f, 1.0f);
        if (i == 0)
        {
            ShowWidget(siTipTextWidget, fLeft + 3.0f, fLineTop, fBoxW - 6.0f, fPitch, k.acText);
        }
    }
}
}

void FocUiCard::Service(Timing& k, unsigned long long uHovered, double dElapsed, bool bAdmitted)
{
    if (!_finite(dElapsed) || dElapsed < 0.0)
    {
        return;
    }
    if (!bAdmitted)
    {
        uHovered = 0;
    }
    if (uHovered != k.uCandidate)
    {
        k.uCandidate = uHovered;
        k.dHovered = 0.0;
    }
    else if (k.uCandidate)
    {
        k.dHovered += dElapsed;
    }
    k.dRemaining = k.dRemaining - dElapsed > 0.0 ? k.dRemaining - dElapsed : 0.0;
    if (k.uCandidate && k.dHovered >= k.dDelay)
    {
        if (k.uShown != k.uCandidate)
        {
            k.uShown = k.uCandidate;
            k.dRemaining = k.dMinimum;
            k.dAlpha = 0.0;
        }
        k.dAlpha = k.dAlpha + k.dFadeRate * dElapsed < 1.0 ? k.dAlpha + k.dFadeRate * dElapsed : 1.0;
    }
    else if (k.dRemaining == 0.0)
    {
        k.dAlpha = k.dAlpha - k.dFadeRate * dElapsed > 0.0 ? k.dAlpha - k.dFadeRate * dElapsed : 0.0;
        if (k.dAlpha == 0.0)
        {
            k.uShown = 0;
        }
    }
}

void FocUiCard::Build()
{
    Release();
    FocUiStyle::LoadArt(&skArt);
    memset(&skTiming, 0, sizeof(skTiming));
    sbTimed = ReadSeconds("Encyclopedia_Delay", 1000.0, &skTiming.dDelay) &&
              ReadSeconds("Encyclopedia_Min_Display_Time", 1.0, &skTiming.dMinimum) &&
              ReadSeconds("Encyclopedia_Fade_Rate", 1.0, &skTiming.dFadeRate);
    double dLong = 0.0;
    ReadSeconds("Long_Encyclopedia_Delay", 1000.0, &dLong);
    if (!sbTimed)
    {
        memset(&skTiming, 0, sizeof(skTiming));
        LOG(LogEaw, Error, "focui card: encyclopedia timing needs authored nonnegative values; cards stay hidden");
    }
    const int iDelay = TooltipDelayMs();
    siGateMs = GateFor(iDelay, true);
    float afHelp[2];
    siAnchor = FocUi::HelpOrigin(afHelp) ? 0 : -1;
    if (siAnchor < 0)
    {
        LOG(LogEaw, Error, "focui card: the command bar has no %s bone; the card sits at the origin", kAnchor);
    }
    if (!FocUi::Reserve(6 + kZoomedLines + 6 + kLines + 2 + 3 + kHelpLines))
    {
        return;
    }
    const float afZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    skZoomed.iGlow = FocUi::AddWidget("zoomed/glow", FocUi::kPanel, afZero, afZero, false);
    skZoomed.iEdge = FocUi::AddWidget("zoomed/edge", FocUi::kPanel, afZero, afZero, false);
    skZoomed.iBack = FocUi::AddWidget("zoomed/back", FocUi::kPanel, afZero, afZero, false);
    skZoomed.iIcon = FocUi::AddWidget("zoomed/icon", FocUi::kIcon, afZero, afZero, false);
    skZoomed.iHeader = FocUi::AddWidget("zoomed/header", FocUi::kText, afZero, afZero, false);
    skZoomed.iPips = FocUi::AddWidget("zoomed/pips", FocUi::kIcon, afZero, afZero, false);
    skZoomed.uLines = kZoomedLines;
    for (unsigned int i = 0; i < kZoomedLines; ++i)
    {
        char acName[24];
        _snprintf(acName, sizeof(acName), "zoomed/line%02u", i);
        acName[sizeof(acName) - 1] = 0;
        skZoomed.aiLines[i] = FocUi::AddWidget(acName, FocUi::kText, afZero, afZero, false);
    }
    spDeck->iGlow = FocUi::AddWidget("card/glow", FocUi::kPanel, afZero, afZero, false);
    spDeck->iEdge = FocUi::AddWidget("card/edge", FocUi::kPanel, afZero, afZero, false);
    spDeck->iBack = FocUi::AddWidget("card/back", FocUi::kPanel, afZero, afZero, false);
    spDeck->iIcon = FocUi::AddWidget("card/icon", FocUi::kIcon, afZero, afZero, false);
    spDeck->iHeader = FocUi::AddWidget("card/header", FocUi::kText, afZero, afZero, false);
    spDeck->iPips = FocUi::AddWidget("card/pips", FocUi::kIcon, afZero, afZero, false);
    spDeck->uLines = kLines;
    for (unsigned int i = 0; i < kLines; ++i)
    {
        char acName[24];
        _snprintf(acName, sizeof(acName), "card/line%02u", i);
        acName[sizeof(acName) - 1] = 0;
        spDeck->aiLines[i] = FocUi::AddWidget(acName, FocUi::kText, afZero, afZero, false);
    }
    siTipBackWidget = FocUi::AddWidget("tooltip/back", FocUi::kPanel, afZero, afZero, false);
    siTipTextWidget = FocUi::AddWidget("tooltip/text", FocUi::kText, afZero, afZero, false);
    skHelp.iGlow = FocUi::AddWidget("advisor/glow", FocUi::kPanel, afZero, afZero, false);
    skHelp.iEdge = FocUi::AddWidget("advisor/edge", FocUi::kPanel, afZero, afZero, false);
    skHelp.iBack = FocUi::AddWidget("advisor/back", FocUi::kPanel, afZero, afZero, false);
    skHelp.uLines = kHelpLines;
    for (unsigned int i = 0; i < kHelpLines; ++i)
    {
        char acName[24];
        _snprintf(acName, sizeof(acName), "advisor/line%02u", i);
        acName[sizeof(acName) - 1] = 0;
        skHelp.aiLines[i] = FocUi::AddWidget(acName, FocUi::kText, afZero, afZero, false);
    }
    sbBuilt = true;
    LOG(LogEaw, Inform,
        "focui card: delay %.3f s, minimum %.3f s, fade rate %.3f, long delay %.3f s (unused), tooltip delay %d ms "
        "gate %d ms, anchor %.2f %.2f, widgets %d..%d",
        skTiming.dDelay, skTiming.dMinimum, skTiming.dFadeRate, dLong, iDelay, siGateMs, afHelp[0], afHelp[1],
        skZoomed.iGlow, siTipTextWidget);
}

void FocUiCard::Release()
{
    delete spText;
    spText = 0;
    suTextSignature = 0;
    FocUiStyle::FreeArt(&skArt);
    memset(&skTiming, 0, sizeof(skTiming));
    sbTimed = false;
    sbBuilt = false;
    sbPaintCard = false;
    sbLinesCut = false;
    sbPointer = false;
    sbOffered = false;
    sbPlanetShown = false;
    suPlanetCandidate = 0;
    sdPlanetHeld = 0.0;
    suTip = 0;
    spcLinked = 0;
    suLinkedFor = 0;
    siLoggedHover = -1;
    suLoggedShown = 0;
    siAnchor = -1;
    siTipBackWidget = siTipTextWidget = -1;
    ResetDeck(skCard);
    ResetDeck(skZoomed);
    ResetDeck(skHelp);
    UseDeck(skCard);
    suAdvisor = 0;
    sfAdvisorAlpha = 0.0f;
    siZoomedLogged = -2;
    memset(&skCandidate, 0, sizeof(skCandidate));
    memset(&skShown, 0, sizeof(skShown));
}

void FocUiCard::Pointer(float fX, float fY, bool bIdle)
{
    sfX = fX;
    sfY = fY;
    sbIdle = bIdle;
    sbPointer = true;
}

void FocUiCard::Offer(unsigned int uKind, unsigned int uIndex, FocDatabase::Object uType)
{
    if (uKind == kNone || uKind > kMap)
    {
        return;
    }
    memset(&skOffer, 0, sizeof(skOffer));
    skOffer.uKind = uKind;
    skOffer.uIndex = uIndex;
    skOffer.uType = uType;
    sbOffered = true;
}

void FocUiCard::Update(float fSeconds)
{
    if (!sbBuilt)
    {
        return;
    }
    const double dElapsed = (double)fSeconds;
    int iHover = -1;
    PickSubject(&skCandidate, &iHover);
    FocUi::SetHovered(iHover);
    if (iHover != siLoggedHover)
    {
        siLoggedHover = iHover;
        if (iHover >= 0)
        {
            const FocUi::Widget& w = FocUi::At((unsigned int)iHover);
            LOG(LogEaw, Inform, "focui card: pointer over %s (%s, %s)", w.acName, FocUi::KindName(w.uKind),
                w.bEnabled ? "enabled" : "disabled");
        }
    }
    const bool bAdmitted = FocDialog::OpenCount() == 0 || skCandidate.uKind == kDialog;
    const unsigned long long uId = skCandidate.uKind == kPlanet ? 0ull : Id(skCandidate);
    if (sbTimed)
    {
        Service(skTiming, uId, dElapsed, bAdmitted);
    }
    const unsigned long long uPlanet = bAdmitted && skCandidate.uKind == kPlanet ? Id(skCandidate) : 0ull;
    if (uPlanet != suPlanetCandidate || sfX != safPlanetAt[0] || sfY != safPlanetAt[1])
    {
        suPlanetCandidate = uPlanet;
        sdPlanetHeld = 0.0;
        safPlanetAt[0] = sfX;
        safPlanetAt[1] = sfY;
    }
    else if (uPlanet && _finite(dElapsed) && dElapsed >= 0.0)
    {
        sdPlanetHeld += dElapsed;
    }
    sbPlanetShown = uPlanet != 0 && sdPlanetHeld * 1000.0 >= (double)siGateMs;
    if (sbPlanetShown)
    {
        skShown = skCandidate;
    }
    else if (skTiming.uShown && skTiming.uShown == uId)
    {
        skShown = skCandidate;
    }
    else if (!skTiming.uShown)
    {
        memset(&skShown, 0, sizeof(skShown));
    }
    const unsigned long long uLinkedFor = !sbPlanetShown && skTiming.uShown &&
                                                  (skShown.uKind == kBuild || skShown.uKind == kMap) && skShown.pcReason
                                              ? skTiming.uShown
                                              : 0ull;
    if (uLinkedFor != suLinkedFor || (uLinkedFor && skShown.pcReason != spcLinked))
    {
        suLinkedFor = uLinkedFor;
        spcLinked = uLinkedFor ? skShown.pcReason : 0;
        sdLinked = 0.0;
        safLinkedAt[0] = sfX;
        safLinkedAt[1] = sfY;
    }
    else if (uLinkedFor)
    {
        sdLinked += dElapsed;
        safLinkedAt[0] = sfX;
        safLinkedAt[1] = sfY;
    }
    const unsigned long long uShownNow = FocUiCard::Shown();
    if (uShownNow != suLoggedShown)
    {
        suLoggedShown = uShownNow;
        LOG(LogEaw, Inform, "focui card: shown kind %u index %u (%s)", (unsigned int)(uShownNow >> 32),
            (unsigned int)uShownNow, sbPlanetShown ? "tooltip gate" : "encyclopedia timing");
    }
    sbOffered = false;
    sbPointer = false;
}

void FocUiCard::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt)
    {
        return;
    }
    float afZoomed[2] = { 0.0f, 0.0f };
    int iZoomed = ZoomedPlanet();
    UseDeck(skZoomed);
    skZoomed.uItems = 0;
    if (iZoomed >= 0 && !(ZoomedAnchor(uHeight, afZoomed) && ShowPlanet((unsigned int)iZoomed, true)))
    {
        skZoomed.uItems = 0;
        iZoomed = -1;
    }
    LogZoomed(iZoomed, afZoomed);
    if (iZoomed < 0)
    {
        HideWidgets(skZoomed);
    }
    UseDeck(skCard);
    const bool bCard = sbPlanetShown || (skTiming.uShown && skTiming.dAlpha > 0.0);
    const bool bContent = bCard && Content(skShown);
    const bool bTip = bContent && spcLinked && sdLinked * 1000.0 >= (double)siGateMs;
    suTip = 0;
    if (bTip)
    {
        TipLines(spcLinked);
    }
    if (!bContent)
    {
        skCard.uItems = 0;
        HideWidgets(skCard);
    }
    UseDeck(skHelp);
    skHelp.uItems = 0;
    const bool bHelp = sfAdvisorAlpha > 0.0f && suAdvisor && !sbPlanetShown && !skTiming.uShown;
    if (bHelp)
    {
        Text(sacAdvisor, suAdvisor, spcBody, 0.0f, 0.0f, true, safAdvisorTint, 0.0f, -1.0f, 1);
    }
    else
    {
        HideWidgets(skHelp);
    }
    UseDeck(skCard);
    sbPaintCard = bContent;
    if (!bContent && iZoomed < 0 && !bHelp)
    {
        return;
    }
    BuildText(uWidth, uHeight);
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    if (iZoomed >= 0)
    {
        UseDeck(skZoomed);
        Paint(kScreen, uHeight, 1.0f, afZoomed);
        UseDeck(skCard);
    }
    if (bHelp)
    {
        float afHelp[2];
        FocUi::HelpOrigin(afHelp);
        UseDeck(skHelp);
        Paint(kScreen, uHeight, sfAdvisorAlpha, afHelp);
        UseDeck(skCard);
    }
}

void FocUiCard::DrawCards(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt || !sbPaintCard)
    {
        return;
    }
    sbPaintCard = false;
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    UseDeck(skCard);
    float afHelp[2];
    FocUi::HelpOrigin(afHelp);
    float afPanel[2];
    const float fBar = FocUi::Scale();
    if ((FocUiCorrupt::TipAnchor(uWidth, uHeight, afPanel) || FocUiCovert::TipAnchor(uWidth, uHeight, afPanel)) &&
        fBar > 0.0f)
    {
        afHelp[0] = afPanel[0] / fBar;
        afHelp[1] = ((float)uHeight - afPanel[1]) / fBar;
    }
    Paint(kScreen, uHeight, sbPlanetShown ? 1.0f : (float)skTiming.dAlpha, afHelp);
    PaintTip(kScreen, uWidth, uHeight);
}

void FocUiCard::Advisor(const wchar_t* pcText, unsigned int uLength, const float afTint[4], float fAlpha)
{
    const unsigned int u = pcText && uLength < kAdvisorText ? uLength : pcText ? kAdvisorText - 1 : 0;
    if (u)
    {
        memcpy(sacAdvisor, pcText, u * sizeof(wchar_t));
    }
    sacAdvisor[u] = 0;
    suAdvisor = u;
    memcpy(safAdvisorTint, afTint, sizeof(safAdvisorTint));
    sfAdvisorAlpha = fAlpha;
}

unsigned long long FocUiCard::Candidate()
{
    return sbPlanetShown || skCandidate.uKind == kPlanet ? Id(skCandidate) : skTiming.uCandidate;
}

unsigned long long FocUiCard::Shown()
{
    return sbPlanetShown ? Id(skShown) : skTiming.uShown;
}

double FocUiCard::Alpha()
{
    return sbPlanetShown ? 1.0 : skTiming.dAlpha;
}

double FocUiCard::Hovered()
{
    return skCandidate.uKind == kPlanet ? sdPlanetHeld : skTiming.dHovered;
}

double FocUiCard::Remaining()
{
    return skTiming.dRemaining;
}

int FocUiCard::GateMs()
{
    return siGateMs;
}

bool FocUiCard::PlanetShown()
{
    return sbPlanetShown;
}

