#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "GalacticFleetView.h"

#include "FocUi.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticRoutes.h"
#include "GalacticScene.h"
#include "GalacticText.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocMtd.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

using GalacticFleetView::Icon;
using GalacticFleetView::Spot;
using FocDatabase::kNone;

const unsigned int kMaxIcons = FocCampaign::kMaxPlanets * GalacticFleets::kSlots;
const unsigned int kMaxHeroDepth = 4;
const unsigned int kMaxStackTextures = 8;
const unsigned int kShipsPerStack = 5;
const char kAtlasKey[] = "Data\\Art\\Textures\\MT_COMMANDBAR.MTD";
const char kStealthOverlay[] = "i_icon_stealth.tga";
const char kRaidOverlay[] = "i_icon_raid.tga";
const char kBribePlate[] = "I_bribe.tga";
const char kSpecialComponent[] = "g_special_ability";

struct Special
{
    unsigned int uCode;
    const char* pcText;
    unsigned int uCommand;
    const char* pcName;
    bool (*pfnOffered)(unsigned int uFleet, unsigned int uPlanet);
};

bool RaidOffered(unsigned int uFleet, unsigned int uPlanet)
{
    return GalacticFleets::RaidCapable(uFleet, uPlanet);
}

bool DestroyOffered(unsigned int uFleet, unsigned int uPlanet)
{
    return GalacticDestruction::Allowed(uFleet, uPlanet);
}

const Special kaSpecials[] = {
    {0, "TEXT_ABILITY_SLOT_RAID", GalacticSim::kCmdRaid, "raid", RaidOffered},
    {6, "TEXT_TOOLTIP_ABILITY_DESTROY_PLANET_NAME", GalacticSim::kCmdDestroyPlanet, "destroy_planet", DestroyOffered},
    {1, "TEXT_ABILITY_SLOT_SLICE", GalacticSim::kCmdAbilityPrepare, "slice", 0},
    {9, "TEXT_ABILITY_SLOT_BLACK_MARKET", GalacticSim::kCmdAbilityPrepare, "black_market", 0},
    {2, "TEXT_ABILITY_SLOT_SABOTAGE", GalacticSim::kCmdAbilityPrepare, "sabotage", 0},
    {3, "TEXT_ABILITY_SLOT_SPY", GalacticSim::kCmdAbilityPrepare, "spy", 0},
    {4, "TEXT_ABILITY_SLOT_NEUTRALIZE_HERO", GalacticSim::kCmdAbilityPrepare, "neutralize", 0},
    {5, "TEXT_ABILITY_SLOT_SIPHON_CREDITS", GalacticSim::kCmdAbilityPrepare, "siphon", 0},
    {7, "TEXT_ABILITY_SLOT_CORRUPT_PLANET", GalacticSim::kCmdAbilityPrepare, "corrupt", 0},
    {8, "TEXT_ABILITY_SLOT_REMOVE_CORRUPTION", GalacticSim::kCmdAbilityPrepare, "remove_corruption", 0},
    {10, "TEXT_ABILITY_SLOT_HACK_SUPER_WEAPON", GalacticSim::kCmdAbilityPrepare, "hack", 0},
};

unsigned int AbilityOffered(unsigned int uFleet, unsigned int uPlanet, unsigned int* puActor, bool* pbEnabled,
                            const char** ppcReason)
{
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (kFleet.uMembers != 1)
    {
        return GalacticAbilities::kNoCode;
    }
    const unsigned int uActor = GalacticFleets::First(uFleet);
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uActor);
    if (!GalacticAbilities::IsHero(kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType))
    {
        return GalacticAbilities::kNoCode;
    }
    *puActor = uActor;
    return GalacticAbilities::SlotFor(uActor, uPlanet, pbEnabled, ppcReason);
}
const unsigned int kSpecials = sizeof(kaSpecials) / sizeof(kaSpecials[0]);
const unsigned int kMaxSpots = kMaxIcons * 2 + FocCampaign::kMaxPlanets * 2;

struct Sprite
{
    float afUv[4];
    float afSize[2];
    bool bHave;
};

struct Stack
{
    Sprite akTextures[kMaxStackTextures];
    unsigned int uTextures;
    float afOffset[2];
    float afSize[2];
    float fScale;
    float afSide[2];
    float afWide[2];
    bool bWide;
};

struct Ground
{
    unsigned int uPlanet;
    unsigned int uCount;
    int iOwner;
    int iRepresentative;
    float afRect[4];
};

Icon* spIcons;
unsigned int suIcons;
unsigned int* spOrder;
struct StackFlash
{
    bool bOn;
    float fSeconds;
};
StackFlash sakFlash[FocCampaign::kMaxPlanets][GalacticFleets::kSlots + 1];
float sfCycleSpeed = 5.0f;
unsigned int suArrivals;
unsigned int suFlashes;
struct SeenLeg
{
    bool bOnLeg;
    unsigned int uSerial;
    unsigned int uFrom;
    unsigned int uTo;
    unsigned int uFrame;
};
SeenLeg* spSeen;
bool sbPrimed;
bool sbWarned;
unsigned int suWarnedAt;
bool sbBuilt;
Ground* spGround;
unsigned int suGround;
FocMtd::Atlas skAtlas;
bool sbAtlas;
RedTexture* spAtlasTexture;
Stack skFleet;
Stack skLand;
Sprite skStealth;
Sprite skRaid;
Sprite skBribe;
Sprite skSpecialFrame;
Sprite skSpecialOver;
float sfSpecialScale = 1.0f;
float safSpecialOffset[2];
FocUiStyle::Style skSpecialStyle;
GalacticText::Label sakSpecialLabel[kSpecials];
bool sabSpecialLabel[kSpecials];
RedTexture* spSpecialText;
unsigned int suSpecialTextHeight;
unsigned int suSpecialLogged;
float safMouse[2];
char sacPrefix[64];
unsigned int suLogged;
Spot* spSpots;
unsigned int suSpots;
int siFleet = -1;
unsigned int suFleetSerial;
const unsigned int kWidgetsPerPlanet = 8;
int* spWidgets;
unsigned int suWidgetPlanets;
const unsigned int kMaxBandHops = 64;
const float kBandWidth = 2.0f;
int siBandFleet = -1;
int siBandGround = -1;
bool sabBandReach[FocCampaign::kMaxPlanets];
unsigned int sauBand[kMaxBandHops];
unsigned int suBand;
bool sbGuide;
float safGuide[3];
int siBandLogged = -1;
RedTexture* spBandTexture;
GalacticMaterial::PrimVertex sakBand[kMaxBandHops * 6];
float sfBribe;
float sfBribeLogged;
int siBribeFleet = -1;
RedTexture* spBribeText;
GalacticText::Label skBribeLabel;
GalacticText::Label skBribeValue;
bool sbBribeLabel;
bool sbBribeValue;
float sfBribeBuilt = -1.0f;
unsigned int suBribePixels;
const float kLineWidth = 2.0f;
struct Flight
{
    bool bOnLeg;
    unsigned int uSerial;
    unsigned int uFrom;
    unsigned int uTo;
    unsigned int uLegFrame;
    unsigned int uFrame;
    unsigned long long uFedAt;
    float afPrev[3];
    float afCur[3];
    int iModel;
};
Flight* spFlight;
int siFleetModel = -1;
float sfFleetScale = 1.0f;
RedTexture* spLineTexture;
GalacticMaterial::PrimVertex* spLines;
unsigned int suFlightLogged = ~0u;
bool sbFlightEmptyLogged;

bool BandFleetDocked(int iFleet)
{
    if (iFleet < 0 || (unsigned int)iFleet >= GalacticFleets::Count())
    {
        return false;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At((unsigned int)iFleet);
    return kFleet.bAlive && !kFleet.bOnLeg && kFleet.uPlanet < GalacticSim::Start().uPlanets;
}

bool PlanePoint(const GalacticMath::Matrix& kVp, float fX, float fY, unsigned int uWidth, unsigned int uHeight,
                float afOut[3])
{
    const float* m = kVp.m;
    const float nx = fX / (float)uWidth * 2.0f - 1.0f;
    const float ny = 1.0f - fY / (float)uHeight * 2.0f;
    const float a = m[0] - nx * m[12];
    const float b = m[1] - nx * m[13];
    const float c = nx * m[15] - m[3];
    const float d = m[4] - ny * m[12];
    const float e = m[5] - ny * m[13];
    const float f = ny * m[15] - m[7];
    const float fDet = a * e - b * d;
    if (fDet == 0.0f)
    {
        return false;
    }
    afOut[0] = (c * e - b * f) / fDet;
    afOut[1] = (a * f - c * d) / fDet;
    afOut[2] = 0.0f;
    return m[12] * afOut[0] + m[13] * afOut[1] + m[15] > 0.0f;
}

void DrawBand(const GalacticMath::Matrix& kViewProjection)
{
    if (siBandFleet < 0 || !spBandTexture || (suBand < 2 && !sbGuide))
    {
        return;
    }
    const FocCampaign::Start& kStart = GalacticSim::Start();
    unsigned int uTriangles = 0;
    if (sbGuide)
    {
        const float f = 50.0f / 255.0f;
        GalacticRoutes::Segment(kStart.akPlanets[GalacticFleets::At((unsigned int)siBandFleet).uPlanet].afPos, safGuide,
                                kBandWidth, GalacticMaterial::Color(f, f, f, 1.0f), sakBand);
        uTriangles = 2;
    }
    const float f = 128.0f / 255.0f;
    for (unsigned int i = 1; i < suBand; ++i)
    {
        GalacticRoutes::Segment(kStart.akPlanets[sauBand[i - 1]].afPos, kStart.akPlanets[sauBand[i]].afPos, kBandWidth,
                                GalacticMaterial::Color(f, f, f, 1.0f), sakBand + uTriangles * 3);
        uTriangles += 2;
    }
    GalacticMaterial::DrawPrims(true, true, GalacticMaterial::PrimAnisotropic, kViewProjection, spBandTexture, sakBand,
                                uTriangles);
}

FocDatabase::Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players()
               ? GalacticSim::Player((unsigned int)iPlayer).uFaction
               : kNone;
}

FocDatabase::Object Shown(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
}

unsigned int LiveMembers(unsigned int uFleet)
{
    unsigned int uCount = 0;
    for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
    {
        uCount += GalacticSim::ObjectAt(u).bAlive ? 1 : 0;
    }
    return uCount;
}

FocDatabase::Object NamedHero(FocDatabase::Object uType, unsigned int uDepth)
{
    if (uType == kNone || uDepth > kMaxHeroDepth)
    {
        return kNone;
    }
    if (FocDatabase::GetBool(uType, "Is_Named_Hero", false))
    {
        return uType;
    }
    FocDatabase::Object uFound = kNone;
    const auto fnMember = [&](const char* pcName) {
        uFound = NamedHero(FocDatabase::Find(FocDatabase::GameObjects, pcName), uDepth + 1);
        return uFound == kNone;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    if (uFound == kNone)
    {
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    }
    return uFound;
}

struct Ranker
{
    FocDatabase::Object uBest;
    float fBest;
    FocDatabase::Object uHero;
    bool bAuthoredOnly;

    explicit Ranker(bool bAuthored = true) : uBest(kNone), fBest(-HUGE_VALF), uHero(kNone), bAuthoredOnly(bAuthored)
    {
    }

    void Health(FocDatabase::Object uType, bool bTie)
    {
        if (bAuthoredOnly && !FocDatabase::Has(uType, "Tactical_Health"))
        {
            return;
        }
        const float f = FocDatabase::GetFloat(uType, "Tactical_Health", 0.0f);
        if (f > fBest || (bTie && f == fBest))
        {
            uBest = uType;
            fBest = f;
        }
    }

    void Add(const GalacticSim::SimObject& kObject)
    {
        if (!kObject.bAlive || kObject.uType == kNone)
        {
            return;
        }
        const FocDatabase::Object uOwn = kObject.uType;
        FocDatabase::Object uNamed = NamedHero(uOwn, 0);
        if (uNamed == kNone && kObject.uCarries != kNone)
        {
            uNamed = NamedHero(kObject.uCarries, 0);
        }
        FocDatabase::Object uPresent = kNone;
        if (uNamed != kNone)
        {
            uPresent = uNamed;
        }
        else if (FocDatabase::GetBool(uOwn, "Is_Generic_Hero", false) && GalacticTypes::Text(uOwn, "Icon_Name")[0])
        {
            uPresent = uOwn;
        }
        if (uPresent != kNone)
        {
            if (uHero == kNone || FocDatabase::GetFloat(uPresent, "Ranking_In_Category", 0.0f) <
                                      FocDatabase::GetFloat(uHero, "Ranking_In_Category", 0.0f))
            {
                uHero = uPresent;
            }
            Health(uPresent, true);
        }
        else
        {
            Health(Shown(kObject), false);
        }
    }

    int Pick(bool bHeroFirst) const
    {
        const FocDatabase::Object uPick =
            bHeroFirst ? (uHero != kNone ? uHero : uBest) : (uBest != kNone ? uBest : uHero);
        return uPick != kNone ? (int)uPick : -1;
    }
};

bool Pair(FocDatabase::Node uComponent, const char* pcTag, float afOut[2])
{
    float af[8];
    const char* const pcValue = uComponent != kNone ? GalacticTypes::NodeValue(uComponent, pcTag) : 0;
    const unsigned int uCount = pcValue ? FocNumbers::ParseFloatList(pcValue, af, 8) : 0;
    if (uCount < 2 || !_finite(af[0]) || !_finite(af[1]))
    {
        return false;
    }
    afOut[0] = af[0];
    afOut[1] = af[1];
    return true;
}

void PairOr(FocDatabase::Node uComponent, const char* pcTag, float fX, float fY, float afOut[2])
{
    if (!Pair(uComponent, pcTag, afOut))
    {
        afOut[0] = fX;
        afOut[1] = fY;
    }
}

bool Find(const char* pcName, Sprite* pOut)
{
    pOut->bHave = false;
    const FocMtd::Entry* const pEntry = sbAtlas && spAtlasTexture && pcName && pcName[0] ? FocMtd::Find(skAtlas, pcName) : 0;
    if (!pEntry)
    {
        return false;
    }
    FocMtd::Uv(*pEntry, spAtlasTexture->GetWidth(), spAtlasTexture->GetHeight(), pOut->afUv);
    pOut->afSize[0] = (float)pEntry->uWidth;
    pOut->afSize[1] = (float)pEntry->uHeight;
    pOut->bHave = true;
    return true;
}

void ReadStack(const char* pcName, Stack* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    const FocDatabase::Node uComponent = GalacticMarkers::Component(pcName);
    const char* pcList = uComponent != kNone ? GalacticTypes::NodeValue(uComponent, "Blank_Texture_Name") : 0;
    char acName[96];
    unsigned int uMissing = 0;
    while (pcList && pOut->uTextures < kMaxStackTextures &&
           (pcList = FocNumbers::NextToken(pcList, " \t\r\n", acName, sizeof(acName))) != 0)
    {
        if (acName[0])
        {
            uMissing += Find(acName, &pOut->akTextures[pOut->uTextures]) ? 0 : 1;
            ++pOut->uTextures;
        }
    }
    PairOr(uComponent, "Offset", 3.0f, 5.0f, pOut->afOffset);
    PairOr(uComponent, "Size", 0.75f, 0.0f, pOut->afSize);
    pOut->fScale = uComponent != kNone ? GalacticTypes::NodeFloat(uComponent, "Scale", 1.0f) : 1.0f;
    PairOr(uComponent, "Default_Offset", 36.0f, 42.0f, pOut->afSide);
    pOut->bWide = Pair(uComponent, "Default_Offset_Widescreen", pOut->afWide);
    LOG(LogEaw, Inform,
        "galactic fleet view: %s %s Blank_Texture_Name %u (%u missing) Offset %g %g Size %g %g Scale %g "
        "Default_Offset %g %g widescreen %s",
        pcName, uComponent != kNone ? "found" : "missing", pOut->uTextures, uMissing, pOut->afOffset[0],
        pOut->afOffset[1], pOut->afSize[0], pOut->afSize[1], pOut->fScale, pOut->afSide[0], pOut->afSide[1],
        pOut->bWide ? "yes" : "no");
}

bool Portrait(int iType, Sprite* pOut)
{
    pOut->bHave = false;
    if (iType < 0)
    {
        return false;
    }
    const char* const pcIcon = GalacticTypes::Text((FocDatabase::Object)iType, "Icon_Name");
    if (!pcIcon[0])
    {
        return false;
    }
    char acPrefixed[160];
    if (sacPrefix[0] && strlen(sacPrefix) + strlen(pcIcon) < sizeof(acPrefixed))
    {
        strcpy(acPrefixed, sacPrefix);
        strcat(acPrefixed, pcIcon);
        if (Find(acPrefixed, pOut))
        {
            return true;
        }
    }
    return Find(pcIcon, pOut);
}

void OwnerRgb(int iPlayer, float afOut[3])
{
    float af[4];
    const FocDatabase::Object uFaction = FactionOf(iPlayer);
    if (uFaction == kNone || FocDatabase::GetFloatList(uFaction, "Color", af, 4) < 3)
    {
        afOut[0] = afOut[1] = afOut[2] = 1.0f;
        return;
    }
    for (int c = 0; c < 3; ++c)
    {
        afOut[c] = af[c] / 255.0f;
    }
}

unsigned int OwnerTint(int iPlayer)
{
    float af[3];
    OwnerRgb(iPlayer, af);
    return GalacticMaterial::Color(af[0], af[1], af[2], 1.0f);
}

int FlightModel(unsigned int uFleet)
{
    for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        char acName[128];
        FocNumbers::Trim(kObject.bAlive ? FocDatabase::Get(kObject.uType, "Galactic_Fleet_Override_Model_Name") : "",
                         acName, sizeof(acName));
        if (!acName[0])
        {
            continue;
        }
        const int iModel = GalacticScene::AddModel(acName);
        if (iModel < 0)
        {
            LOG(LogEaw, Warning, "galactic fleet view: fleet %u override model %s did not load, drawn as the fleet model",
                uFleet, acName);
            return siFleetModel;
        }
        return iModel;
    }
    return siFleetModel;
}

void FlightPosition(const Flight& kFlight, float afOut[3])
{
    const unsigned long long uPeriod = (unsigned long long)GalacticClock::PeriodMs() * 1000ull;
    const unsigned long long uSince = GalacticClock::FedMicroseconds() - kFlight.uFedAt;
    const float t = uPeriod == 0 || uSince >= uPeriod ? 1.0f : (float)uSince / (float)uPeriod;
    for (int c = 0; c < 3; ++c)
    {
        afOut[c] = kFlight.afPrev[c] + (kFlight.afCur[c] - kFlight.afPrev[c]) * t;
    }
}

void FlightRoot(const float afPos[3], const float afFacing[3], float fScale, GalacticMath::Matrix* pOut)
{
    const float x = afFacing[0], y = afFacing[1], z = afFacing[2];
    const float fYaw = atan2f(y, x) - 1.57079633f;
    const float fPitch = atan2f(z, sqrtf(x * x + y * y));
    const float cy = cosf(fYaw), sy = sinf(fYaw), cp = cosf(fPitch), sp = sinf(fPitch);
    float* m = pOut->m;
    GalacticMath::Identity(pOut);
    m[0] = cy * fScale;
    m[1] = -sy * cp * fScale;
    m[2] = sy * sp * fScale;
    m[4] = sy * fScale;
    m[5] = cy * cp * fScale;
    m[6] = -cy * sp * fScale;
    m[8] = 0.0f;
    m[9] = sp * fScale;
    m[10] = cp * fScale;
    m[3] = afPos[0];
    m[7] = afPos[1];
    m[11] = afPos[2];
}

void UpdateFlights()
{
    const unsigned int uFrame = GalacticClock::SyncFrame();
    for (unsigned int i = 0; i < GalacticFleets::Count() && i < GalacticFleets::kMaxFleets; ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        Flight& f = spFlight[i];
        if (!kFleet.bAlive || !kFleet.bOnLeg)
        {
            f.bOnLeg = false;
            continue;
        }
        if (!f.bOnLeg || f.uSerial != kFleet.uSerial || f.uFrom != kFleet.uFrom || f.uTo != kFleet.uTo ||
            f.uLegFrame != kFleet.uLegFrame)
        {
            f.bOnLeg = true;
            f.uSerial = kFleet.uSerial;
            f.uFrom = kFleet.uFrom;
            f.uTo = kFleet.uTo;
            f.uLegFrame = kFleet.uLegFrame;
            f.uFrame = uFrame;
            f.uFedAt = GalacticClock::FedMicroseconds();
            memcpy(f.afPrev, kFleet.afPos, sizeof(f.afPrev));
            memcpy(f.afCur, kFleet.afPos, sizeof(f.afCur));
            f.iModel = FlightModel(i);
            continue;
        }
        if (f.uFrame != uFrame)
        {
            FlightPosition(f, f.afPrev);
            memcpy(f.afCur, kFleet.afPos, sizeof(f.afCur));
            f.uFrame = uFrame;
            f.uFedAt = GalacticClock::FedMicroseconds();
        }
    }
}

void DrawFlights(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight)
{
    if (!spFlight)
    {
        return;
    }
    const int iLocal = GalacticSim::Local();
    const FocCampaign::Start& kStart = GalacticSim::Start();
    unsigned int uModels = 0;
    unsigned int uLines = 0;
    unsigned int uSignature = 0;
    GalacticMaterial::Begin();
    for (unsigned int i = 0; i < GalacticFleets::Count() && i < GalacticFleets::kMaxFleets; ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        const Flight& f = spFlight[i];
        if (!f.bOnLeg || !kFleet.bAlive || !kFleet.bOnLeg || LiveMembers(i) == 0 || !GalacticFog::FleetVisible(i, iLocal))
        {
            continue;
        }
        float afPos[3];
        FlightPosition(f, afPos);
        float afTeam[3];
        OwnerRgb(kFleet.iOwner, afTeam);
        if (f.iModel >= 0)
        {
            GalacticMath::Matrix kRoot;
            FlightRoot(afPos, kFleet.afFacing, sfFleetScale, &kRoot);
            GalacticScene::DrawModel(f.iModel, kRoot, afTeam);
            ++uModels;
        }
        uSignature = uSignature * 31u + i * 7u + kFleet.uTo;
        if (kFleet.uTo >= kStart.uPlanets || !spLineTexture)
        {
            continue;
        }
        const float* const afTo = kStart.akPlanets[kFleet.uTo].afPos;
        const float afD[3] = { afPos[0] - afTo[0], afPos[1] - afTo[1], afPos[2] - afTo[2] };
        const float fDistance = sqrtf(afD[0] * afD[0] + afD[1] * afD[1] + afD[2] * afD[2]);
        const float fPull = fDistance > 0.0f ? GalacticScene::PlanetExtentX(kFleet.uTo) / fDistance : 1.0f;
        if (fPull >= 1.0f)
        {
            continue;
        }
        const float afEnd[3] = { afTo[0] + afD[0] * fPull, afTo[1] + afD[1] * fPull, afTo[2] + afD[2] * fPull };
        GalacticRoutes::Segment(afPos, afEnd, kLineWidth, OwnerTint(kFleet.iOwner), spLines + uLines * 6);
        ++uLines;
    }
    GalacticMaterial::End();
    if (uLines)
    {
        GalacticMaterial::DrawPrims(true, true, GalacticMaterial::PrimAnisotropic, kViewProjection, spLineTexture,
                                    spLines, uLines * 2);
    }
    uSignature = (uSignature * 31u + uModels * 1009u + uLines) * 31u +
                 GalacticClock::SyncFrame() / GalacticSim::kRecordFrames;
    const bool bEmpty = uModels == 0 && uLines == 0;
    if (bEmpty ? sbFlightEmptyLogged : !sbFlightEmptyLogged && uSignature == suFlightLogged)
    {
        return;
    }
    sbFlightEmptyLogged = bEmpty;
    suFlightLogged = uSignature;
    LOG(LogEaw, Inform, "galactic fleet flight: frame %u models %u lines %u", GalacticClock::SyncFrame(), uModels,
        uLines);
    for (unsigned int i = 0; i < GalacticFleets::Count() && i < GalacticFleets::kMaxFleets; ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (!spFlight[i].bOnLeg || !kFleet.bAlive || !kFleet.bOnLeg || LiveMembers(i) == 0 ||
            !GalacticFog::FleetVisible(i, iLocal))
        {
            continue;
        }
        float afPos[3];
        FlightPosition(spFlight[i], afPos);
        float afPoint[2] = { -1.0f, -1.0f };
        GalacticMarkers::ScreenPoint(kViewProjection, afPos, uWidth, uHeight, afPoint);
        LOG(LogEaw, Inform, "galactic fleet flight: fleet %u %s to %s model %d pos %.1f %.1f %.1f screen %.0f %.0f",
            i, GalacticSim::PlanetName(kFleet.uFrom), GalacticSim::PlanetName(kFleet.uTo), spFlight[i].iModel,
            afPos[0], afPos[1], afPos[2], afPoint[0], afPoint[1]);
    }
}

bool AllStealth(const Icon& kIcon)
{
    for (unsigned int i = 0; i < kIcon.uFleets; ++i)
    {
        if (!GalacticPaths::AllStealth(kIcon.auFleets[i]))
        {
            return false;
        }
    }
    return kIcon.uFleets > 0;
}

bool AllRaid(const Icon& kIcon)
{
    for (unsigned int i = 0; i < kIcon.uFleets; ++i)
    {
        if (!GalacticFleets::IsRaidForce(kIcon.auFleets[i]))
        {
            return false;
        }
    }
    return kIcon.uFleets > 0;
}

const Sprite* Badge(const Icon& kIcon)
{
    return AllStealth(kIcon) ? &skStealth : AllRaid(kIcon) ? &skRaid : 0;
}

void Quad(const GalacticMath::Matrix& kScreen, const Sprite& kSprite, float fX, float fY, float fW, float fH,
          unsigned int uColor)
{
    GalacticMaterial::PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(fX, fY, fW, fH, kSprite.afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spAtlasTexture, akQuad, 2);
}

unsigned int StackIndex(const Stack& kStack, unsigned int uCount)
{
    const unsigned int uIndex = (uCount + kShipsPerStack - 1) / kShipsPerStack;
    return kStack.uTextures && uIndex >= kStack.uTextures ? kStack.uTextures - 1 : uIndex;
}

unsigned int Faded(unsigned int uColor, float fAlpha)
{
    const float fA = (float)(uColor >> 24) * fAlpha;
    return ((unsigned int)(fA > 255.0f ? 255.0f : fA < 0.0f ? 0.0f : fA + 0.5f) << 24) | (uColor & 0xFFFFFFu);
}

bool DrawStack(const GalacticMath::Matrix& kScreen, const Stack& kStack, float fX, float fY, float fUi,
               unsigned int uCount, int iOwner, int iRepresentative, const Sprite* pBadge, float afRect[4],
               float fAlpha = 1.0f)
{
    if (!kStack.uTextures || !uCount)
    {
        return false;
    }
    const unsigned int uIndex = StackIndex(kStack, uCount);
    const Sprite& kBack = kStack.akTextures[uIndex];
    if (!kBack.bHave)
    {
        return false;
    }
    const float fZoom = fUi * kStack.fScale;
    const float fW = kBack.afSize[0] * fZoom;
    const float fH = kBack.afSize[1] * fZoom;
    const float fLeft = floorf(fX - fW * 0.5f + 0.5f);
    const float fTop = floorf(fY - fH * 0.5f + 0.5f);
    const float fCx = fLeft + fW * 0.5f;
    const float fCy = fTop + fH * 0.5f;
    const float fLift = (float)uIndex * kStack.afOffset[0] * fUi;
    Quad(kScreen, kBack, fLeft, fTop, fW, fH, Faded(OwnerTint(iOwner), fAlpha));
    Sprite kShip;
    if (Portrait(iRepresentative, &kShip))
    {
        const float fPw = kShip.afSize[0] * kStack.afSize[0] * fUi;
        const float fPh = kShip.afSize[1] * kStack.afSize[0] * fUi;
        Quad(kScreen, kShip, fCx - fPw * 0.5f, fCy - fPh * 0.5f + (fH - fPh) * 0.5f - fLift, fPw, fPh,
             Faded(0xFFFFFFFFu, fAlpha));
    }
    if (pBadge && pBadge->bHave)
    {
        const float fBw = pBadge->afSize[0] * kStack.afSize[0] * fUi;
        const float fBh = pBadge->afSize[1] * kStack.afSize[0] * fUi;
        Quad(kScreen, *pBadge, fCx - fBw * 0.5f, fCy - fBh * 0.5f + (fH - fBh) * 0.5f - fLift, fBw, fBh,
             Faded(0xFFFFFFFFu, fAlpha));
    }
    afRect[0] = fLeft;
    afRect[1] = fTop;
    afRect[2] = fW;
    afRect[3] = fH;
    return true;
}

bool GroundCount(unsigned int uPlanet, int iLocal)
{
    return GalacticFog::Know(uPlanet, iLocal).bGroundCount;
}

bool GroundShown(const GalacticSim::SimObject& k, bool bCount, int iLocal)
{
    return bCount ? (k.iOwner >= 0 &&
                     GalacticTypes::Allied(FactionOf(k.iOwner), FactionOf(GalacticSim::Planet(k.uPlanet).iOwner)))
                  : k.iOwner == iLocal;
}

void UpdateGround(int iLocal)
{
    suGround = 0;
    const unsigned int uPlanets = GalacticSim::Planets();
    unsigned int auCount[FocCampaign::kMaxPlanets];
    bool abCount[FocCampaign::kMaxPlanets];
    static Ranker sakRank[FocCampaign::kMaxPlanets];
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        auCount[p] = 0;
        sakRank[p] = Ranker(false);
    }
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        abCount[p] = GroundCount(p, iLocal);
    }
    const bool bHeroFirst = (FocUi::Filters() & FocUi::kFilterHeroes) != 0;
    for (unsigned int u = 0; u < GalacticSim::Objects(); ++u)
    {
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt(u);
        if (!k.bAlive || k.uPlanet >= uPlanets || k.uKind != FocCampaign::kForceGarrison)
        {
            continue;
        }
        if (GroundShown(k, abCount[k.uPlanet], iLocal))
        {
            ++auCount[k.uPlanet];
            sakRank[k.uPlanet].Add(k);
        }
    }
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (!auCount[p] || kPlanet.bBackground || kPlanet.bDestroyed || !GalacticMarkers::Discovered(p) ||
            !FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true))
        {
            continue;
        }
        Ground& g = spGround[suGround++];
        memset(&g, 0, sizeof(g));
        g.uPlanet = p;
        g.uCount = auCount[p];
        g.iOwner = kPlanet.iOwner;
        g.iRepresentative = sakRank[p].Pick(bHeroFirst);
    }
}

void HitRect(const Stack& kStack, float fX, float fY, float fUi, float afRect[4])
{
    const Sprite& kFirst = kStack.akTextures[0];
    const float fW = (kStack.uTextures && kFirst.bHave ? kFirst.afSize[0] : 36.0f) * kStack.fScale * fUi;
    const float fH = (kStack.uTextures && kFirst.bHave ? kFirst.afSize[1] : 45.0f) * kStack.fScale * fUi;
    afRect[0] = fX - fW * 0.5f;
    afRect[1] = fY - fH * 0.5f;
    afRect[2] = fW;
    afRect[3] = fH;
}

void AddSpot(GalacticFleetView::SpotKind eKind, unsigned int uPlanet, unsigned int uIndex, int iFleet,
             const Stack& kStack, float fX, float fY, float fUi)
{
    if (suSpots >= kMaxSpots)
    {
        return;
    }
    Spot& k = spSpots[suSpots++];
    k.eKind = eKind;
    k.uPlanet = uPlanet;
    k.uIndex = uIndex;
    k.iFleet = iFleet;
    HitRect(kStack, fX, fY, fUi, k.afRect);
}

int SpotFleet(const Icon& kIcon)
{
    const int iLocal = GalacticSim::Local();
    for (unsigned int i = 0; i < kIcon.uFleets; ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(kIcon.auFleets[i]);
        if (kFleet.iOwner == iLocal && !kFleet.bOnLeg && LiveMembers(kIcon.auFleets[i]))
        {
            return (int)kIcon.auFleets[i];
        }
    }
    return kIcon.uFleets ? (int)kIcon.auFleets[0] : -1;
}

bool PickIn(bool bSurface, float fX, float fY, Spot* pOut)
{
    const Spot* pBest = 0;
    unsigned int uBest = ~0u;
    for (unsigned int i = 0; i < suSpots; ++i)
    {
        const Spot& k = spSpots[i];
        if (k.eKind == GalacticFleetView::kSpotSpecial || (k.eKind == GalacticFleetView::kSpotSurface) != bSurface)
        {
            continue;
        }
        const float fDx = k.afRect[0] + k.afRect[2] * 0.5f - fX;
        const float fDy = k.afRect[1] + k.afRect[3] * 0.5f - fY;
        const unsigned int uD = k.uPlanet * 8u + (bSurface ? 4u : k.uIndex);
        if (fabsf(fDx) <= k.afRect[2] * 0.5f && fabsf(fDy) <= k.afRect[3] * 0.5f && uD < uBest)
        {
            pBest = &k;
            uBest = uD;
        }
    }
    if (pBest)
    {
        *pOut = *pBest;
    }
    return pBest != 0;
}

bool PickSpecial(float fX, float fY, Spot* pOut)
{
    for (unsigned int i = 0; i < suSpots; ++i)
    {
        const Spot& k = spSpots[i];
        if (k.eKind == GalacticFleetView::kSpotSpecial &&
            fabsf(k.afRect[0] + k.afRect[2] * 0.5f - fX) <= k.afRect[2] * 0.5f &&
            fabsf(k.afRect[1] + k.afRect[3] * 0.5f - fY) <= k.afRect[3] * 0.5f)
        {
            *pOut = k;
            return true;
        }
    }
    return false;
}

int SpecialRow(unsigned int uCode)
{
    for (unsigned int r = 0; r < kSpecials; ++r)
    {
        if (kaSpecials[r].uCode == uCode)
        {
            return (int)r;
        }
    }
    return -1;
}

void BuildSpecialSpots(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight,
                       float fUi)
{
    if (siBandFleet < 0)
    {
        return;
    }
    const unsigned int uFleet = (unsigned int)siBandFleet;
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (kFleet.iOwner != GalacticSim::Local())
    {
        return;
    }
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const float fW = (skSpecialFrame.bHave ? skSpecialFrame.afSize[0] : 36.0f) * sfSpecialScale * fUi;
    const float fH = (skSpecialFrame.bHave ? skSpecialFrame.afSize[1] : 45.0f) * sfSpecialScale * fUi;
    for (unsigned int p = 0; p < kStart.uPlanets && p < GalacticSim::Planets() && suSpots < kMaxSpots; ++p)
    {
        if (GalacticSim::Planet(p).bBackground || !(p == kFleet.uPlanet || sabBandReach[p]) ||
            !GalacticMarkers::Discovered(p))
        {
            continue;
        }
        int iRow = -1;
        for (unsigned int r = 0; r < kSpecials && iRow < 0; ++r)
        {
            iRow = kaSpecials[r].pfnOffered && kaSpecials[r].pfnOffered(uFleet, p) ? (int)r : -1;
        }
        unsigned int uActor = 0;
        bool bEnabled = true;
        const char* pcReason = "";
        if (iRow < 0)
        {
            const unsigned int uCode = AbilityOffered(uFleet, p, &uActor, &bEnabled, &pcReason);
            iRow = uCode != GalacticAbilities::kNoCode ? SpecialRow(uCode) : -1;
        }
        float afPoint[2];
        if (iRow < 0 ||
            !GalacticMarkers::ScreenPoint(kViewProjection, kStart.akPlanets[p].afPos, uWidth, uHeight, afPoint))
        {
            continue;
        }
        Spot& k = spSpots[suSpots++];
        k.eKind = GalacticFleetView::kSpotSpecial;
        k.uPlanet = p;
        k.uIndex = kaSpecials[iRow].uCode;
        k.iFleet = siBandFleet;
        k.bLocked = !bEnabled;
        k.uActor = uActor;
        k.pcReason = pcReason;
        const float fX = afPoint[0] + safSpecialOffset[0] * fUi;
        k.afRect[0] = fX - fW * 0.5f;
        k.afRect[1] = afPoint[1] - fH * 0.5f;
        k.afRect[2] = fW;
        k.afRect[3] = fH;
    }
}

void LogSpecials(unsigned int uFirst)
{
    unsigned int uSignature = siBandFleet >= 0 ? (unsigned int)siBandFleet + 1u : 0u;
    for (unsigned int i = uFirst; i < suSpots; ++i)
    {
        uSignature = uSignature * 31u + spSpots[i].uPlanet * 64u + spSpots[i].uIndex * 2u +
                     (spSpots[i].bLocked ? 1u : 0u) + 1u;
    }
    if (uSignature == suSpecialLogged)
    {
        return;
    }
    suSpecialLogged = uSignature;
    for (unsigned int i = uFirst; i < suSpots; ++i)
    {
        const Spot& k = spSpots[i];
        LOG(LogEaw, Inform, "slot: draw %s 0 %s %s spot_%s%s%s", GalacticSim::PlanetName(k.uPlanet),
            GalacticAbilities::CodeName(k.uIndex), k.bLocked ? "locked" : "enabled", GalacticSim::PlanetName(k.uPlanet),
            k.pcReason && k.pcReason[0] ? " reason " : "", k.pcReason ? k.pcReason : "");
    }
    char acList[512];
    size_t uUsed = 0;
    acList[0] = 0;
    for (unsigned int i = uFirst; i < suSpots; ++i)
    {
        const Spot& k = spSpots[i];
        const int iWrote = _snprintf(acList + uUsed, sizeof(acList) - uUsed, "%s%s:%u rect %.0f %.0f %.0f %.0f",
                                     i > uFirst ? ", " : "", GalacticSim::PlanetName(k.uPlanet), k.uIndex,
                                     k.afRect[0], k.afRect[1], k.afRect[2], k.afRect[3]);
        if (iWrote < 0 || (size_t)iWrote >= sizeof(acList) - uUsed)
        {
            break;
        }
        uUsed += (size_t)iWrote;
    }
    acList[uUsed] = 0;
    LOG(LogEaw, Inform, "galactic special spots fleet %d: %u%s%s", siBandFleet, suSpots - uFirst,
        acList[0] ? " " : "", acList);
}

void BuildSpecials(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight, float fUi)
{
    const unsigned int uFirst = suSpots;
    BuildSpecialSpots(kViewProjection, uWidth, uHeight, fUi);
    LogSpecials(uFirst);
}

void BuildSpecialText(unsigned int uWidth, unsigned int uHeight, float fUi)
{
    const unsigned int uText = GalacticText::TextHeight(uWidth, uHeight);
    if (uText == suSpecialTextHeight)
    {
        return;
    }
    suSpecialTextHeight = uText;
    delete spSpecialText;
    spSpecialText = 0;
    memset(sabSpecialLabel, 0, sizeof(sabSpecialLabel));
    if (!GalacticText::Begin())
    {
        return;
    }
    const float afInk[3] = {skSpecialStyle.afColor[0], skSpecialStyle.afColor[1], skSpecialStyle.afColor[2]};
    for (unsigned int r = 0; r < kSpecials; ++r)
    {
        unsigned int uLength = 0;
        const wchar_t* const pc = FocText::Find(kaSpecials[r].pcText, &uLength);
        if (!pc)
        {
            LOG(LogEaw, Warning, "galactic fleet view: %s is not in the text database", kaSpecials[r].pcText);
            continue;
        }
        sabSpecialLabel[r] =
            FocUiStyle::AddTextAt(pc, uLength, skSpecialStyle, afInk, fUi, uText, &sakSpecialLabel[r]);
    }
    spSpecialText = GalacticText::End();
}

void DrawSpecials(const GalacticMath::Matrix& kScreen, float fUi)
{
    Spot kHover;
    const bool bHover = PickSpecial(safMouse[0], safMouse[1], &kHover);
    const float fAtlas = (float)GalacticText::kAtlasSize;
    for (unsigned int i = 0; i < suSpots; ++i)
    {
        const Spot& k = spSpots[i];
        if (k.eKind != GalacticFleetView::kSpotSpecial)
        {
            continue;
        }
        const bool bOver = bHover && kHover.uPlanet == k.uPlanet && skSpecialOver.bHave && !k.bLocked;
        const unsigned int uTint = k.bLocked ? 0xFF808080u : 0xFFFFFFFFu;
        const Sprite& kFrame = bOver ? skSpecialOver : skSpecialFrame;
        const float fCx = k.afRect[0] + k.afRect[2] * 0.5f;
        const float fCy = k.afRect[1] + k.afRect[3] * 0.5f;
        if (kFrame.bHave)
        {
            const float fW = kFrame.afSize[0] * sfSpecialScale * fUi;
            const float fH = kFrame.afSize[1] * sfSpecialScale * fUi;
            Quad(kScreen, kFrame, fCx - fW * 0.5f, fCy - fH * 0.5f, fW, fH, uTint);
        }
        const int iRow = SpecialRow(k.uIndex);
        if (iRow < 0 || !sabSpecialLabel[iRow] || !spSpecialText)
        {
            continue;
        }
        const GalacticText::Label& l = sakSpecialLabel[iRow];
        const float fW = (float)l.uWidth;
        const float fH = (float)l.uHeight;
        const float fX = fCx + skSpecialStyle.afOffset[0] * fUi - fW;
        const float fY = fCy + skSpecialStyle.afOffset[1] * fUi - fH * 0.5f;
        const float afUv[4] = {l.uX / fAtlas, l.uY / fAtlas, (l.uX + l.uWidth) / fAtlas, (l.uY + l.uHeight) / fAtlas};
        GalacticMaterial::PrimVertex akQuad[6];
        GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, afUv, uTint, akQuad);
        GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spSpecialText, akQuad, 2);
        FocUiStyle::DrawShine(kScreen, spSpecialText, l, floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, 1.0f);
    }
}

float StackBribe(unsigned int uFleet)
{
    const GalacticFleets::Fleet& kLead = GalacticFleets::At(uFleet);
    float fTotal = GalacticFleets::BribeQuote(uFleet, sauBand, suBand);
    for (unsigned int i = 0; i < suIcons; ++i)
    {
        const Icon& kIcon = spIcons[i];
        bool bHolds = false;
        for (unsigned int f = 0; f < kIcon.uFleets && !bHolds; ++f)
        {
            bHolds = kIcon.auFleets[f] == uFleet;
        }
        for (unsigned int f = 0; bHolds && f < kIcon.uFleets; ++f)
        {
            const unsigned int uOther = kIcon.auFleets[f];
            const GalacticFleets::Fleet& kOther = GalacticFleets::At(uOther);
            if (uOther != uFleet && kOther.bAlive && !kOther.bOnLeg && kOther.uMembers &&
                kOther.iOwner == kLead.iOwner && kOther.uPlanet == kLead.uPlanet)
            {
                fTotal = JsMath::Fround(fTotal + GalacticFleets::BribeQuote(uOther, sauBand, suBand));
            }
        }
        if (bHolds)
        {
            break;
        }
    }
    return fTotal;
}

void BuildBribeText(float fTotal, unsigned int uPixels)
{
    sfBribeBuilt = fTotal;
    suBribePixels = uPixels;
    delete spBribeText;
    spBribeText = 0;
    sbBribeLabel = sbBribeValue = false;
    if (!GalacticText::Begin())
    {
        return;
    }
    const float afWhite[3] = {1.0f, 1.0f, 1.0f};
    unsigned int uLength = 0;
    const wchar_t* const pcLabel = FocText::Find("TEXT_BRIBE_DISPLAY_TEXT", &uLength);
    if (pcLabel)
    {
        sbBribeLabel = GalacticText::Add(pcLabel, uLength, "EmpireAtWar-Medium", uPixels, false, afWhite, &skBribeLabel);
    }
    wchar_t acValue[32];
    const int iValue = swprintf(acValue, sizeof(acValue) / sizeof(acValue[0]), L"%.9g", fTotal);
    sbBribeValue = iValue > 0 &&
                   GalacticText::Add(acValue, (unsigned int)iValue, "EmpireAtWar-Medium", uPixels, false, afWhite,
                                     &skBribeValue);
    spBribeText = GalacticText::End();
}

void BribeLabel(const GalacticMath::Matrix& kScreen, const GalacticText::Label& kLabel, float fX, float fY, float fUi,
                unsigned int uColor)
{
    const float fAtlas = (float)GalacticText::kAtlasSize;
    const float afUv[4] = {kLabel.uX / fAtlas, kLabel.uY / fAtlas, (kLabel.uX + kLabel.uWidth) / fAtlas,
                           (kLabel.uY + kLabel.uHeight) / fAtlas};
    const float fW = (float)kLabel.uWidth;
    const float fH = (float)kLabel.uHeight;
    GalacticMaterial::PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(floorf(fX + fUi + 0.5f), floorf(fY + fUi - fH * 0.5f + 0.5f), fW, fH, afUv,
                                GalacticMaterial::Color(0.0f, 0.0f, 0.0f, 0.8f), akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spBribeText, akQuad, 2);
    GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fY - fH * 0.5f + 0.5f), fW, fH, afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spBribeText, akQuad, 2);
}

void DrawBribe(const GalacticMath::Matrix& kScreen, float fUi)
{
    if (siBandFleet < 0 || !(sfBribe > 0.0f))
    {
        return;
    }
    const unsigned int uPixels = (unsigned int)(7.0f * 1.6f * fUi + 0.5f);
    if (sfBribe != sfBribeBuilt || uPixels != suBribePixels)
    {
        BuildBribeText(sfBribe, uPixels ? uPixels : 1u);
    }
    const float fW = skBribe.bHave ? skBribe.afSize[0] : 182.0f;
    const float fH = skBribe.bHave ? skBribe.afSize[1] : 31.0f;
    const float fCx = safMouse[0] + (fW * 0.5f + 20.0f) * fUi;
    const float fPy = safMouse[1] + (fH * 0.5f + 20.0f - 7.0f) * fUi;
    if (skBribe.bHave)
    {
        Quad(kScreen, skBribe, fCx - fW * fUi * 0.5f, safMouse[1] + 20.0f * fUi, fW * fUi, fH * fUi, 0xFFFFFFFFu);
    }
    if (!spBribeText)
    {
        return;
    }
    const int iLocal = GalacticSim::Local();
    const bool bPay = iLocal >= 0 && (unsigned int)iLocal < GalacticSim::Players() &&
                      GalacticSim::Player((unsigned int)iLocal).fCredits >= sfBribe;
    if (sbBribeLabel)
    {
        BribeLabel(kScreen, skBribeLabel, fCx - 78.0f * fUi, fPy, fUi, GalacticMaterial::Color(64.0f / 255.0f, 1.0f, 64.0f / 255.0f, 1.0f));
    }
    if (sbBribeValue)
    {
        BribeLabel(kScreen, skBribeValue, fCx + 47.0f * fUi, fPy, fUi,
                   bPay ? 0xFFFFFFFFu : GalacticMaterial::Color(1.0f, 0.0f, 0.0f, 1.0f));
    }
}

void BuildSpots(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight, float fUi,
                const float* afSide)
{
    suSpots = 0;
    const FocCampaign::Start& kStart = GalacticSim::Start();
    static unsigned char sauOccupied[FocCampaign::kMaxPlanets];
    memset(sauOccupied, 0, sizeof(sauOccupied));
    for (unsigned int i = 0; i < suIcons; ++i)
    {
        const Icon& k = spIcons[i];
        if (k.uPlanet >= kStart.uPlanets)
        {
            continue;
        }
        sauOccupied[k.uPlanet] |= (unsigned char)(1u << k.uIndex);
        if (k.afRect[2] > 0.0f)
        {
            AddSpot(GalacticFleetView::kSpotStack, k.uPlanet, k.uIndex, SpotFleet(k), skFleet,
                    k.afRect[0] + k.afRect[2] * 0.5f, k.afRect[1] + k.afRect[3] * 0.5f, fUi);
        }
    }
    for (unsigned int p = 0; p < kStart.uPlanets && p < GalacticSim::Planets(); ++p)
    {
        if (GalacticSim::Planet(p).bBackground || !GalacticMarkers::Discovered(p))
        {
            continue;
        }
        float afPoint[2];
        if (!GalacticMarkers::ScreenPoint(kViewProjection, kStart.akPlanets[p].afPos, uWidth, uHeight, afPoint))
        {
            continue;
        }
        const bool bBand = siBandFleet >= 0
                               ? sabBandReach[p] || GalacticFleets::At((unsigned int)siBandFleet).uPlanet == p
                               : siBandGround >= 0 && ((unsigned int)siBandGround == p || sabBandReach[p]);
        if (!bBand)
        {
            continue;
        }
        for (unsigned int uSlot = 0; uSlot < GalacticFleets::kSlots; ++uSlot)
        {
            if (sauOccupied[p] & (1u << uSlot))
            {
                continue;
            }
            const float fDx = uSlot == 0 ? -afSide[0] : uSlot == 2 ? afSide[0] : 0.0f;
            const float fDy = uSlot == 1 ? skFleet.afOffset[1] : afSide[1];
            AddSpot(GalacticFleetView::kSpotSlot, p, uSlot, -1, skFleet, afPoint[0] + fDx * fUi,
                    afPoint[1] - fDy * fUi, fUi);
        }
    }
    static bool sabBadge[FocCampaign::kMaxPlanets];
    memset(sabBadge, 0, sizeof(sabBadge));
    for (unsigned int i = 0; i < suGround; ++i)
    {
        const Ground& g = spGround[i];
        if (g.afRect[2] > 0.0f)
        {
            sabBadge[g.uPlanet] = true;
            AddSpot(GalacticFleetView::kSpotSurface, g.uPlanet, 0, -1, skLand, g.afRect[0] + g.afRect[2] * 0.5f,
                    g.afRect[1] + g.afRect[3] * 0.5f, fUi);
        }
    }
    for (unsigned int p = 0; siBandGround >= 0 && p < kStart.uPlanets && p < GalacticSim::Planets(); ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        float afPoint[2];
        if ((unsigned int)siBandGround == p || !sabBandReach[p] || sabBadge[p] || kPlanet.bBackground ||
            kPlanet.bDestroyed || !GalacticMarkers::Discovered(p) ||
            !FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true) ||
            !GalacticMarkers::ScreenPoint(kViewProjection, kStart.akPlanets[p].afPos, uWidth, uHeight, afPoint))
        {
            continue;
        }
        AddSpot(GalacticFleetView::kSpotSurface, p, 0, -1, skLand, afPoint[0], afPoint[1] - skLand.afOffset[1] * fUi,
                fUi);
    }
    if (siBandFleet < 0)
    {
        return;
    }
    const unsigned int uHome = GalacticFleets::At((unsigned int)siBandFleet).uPlanet;
    float afPoint[2];
    if (uHome >= kStart.uPlanets || !GalacticFleets::CanLand((unsigned int)siBandFleet, uHome) ||
        !GalacticMarkers::ScreenPoint(kViewProjection, kStart.akPlanets[uHome].afPos, uWidth, uHeight, afPoint))
    {
        return;
    }
    for (unsigned int i = 0; i < suGround; ++i)
    {
        if (spGround[i].uPlanet == uHome && spGround[i].afRect[2] > 0.0f)
        {
            return;
        }
    }
    AddSpot(GalacticFleetView::kSpotSurface, uHome, 0, -1, skLand, afPoint[0], afPoint[1] - skLand.afOffset[1] * fUi,
            fUi);
}

void Groups(const Icon& kIcon, char* pcOut, size_t uSize)
{
    FocDatabase::Object auType[32];
    unsigned int auCount[32];
    unsigned int uTypes = 0;
    for (unsigned int i = 0; i < kIcon.uFleets; ++i)
    {
        for (unsigned int u = GalacticFleets::First(kIcon.auFleets[i]); u < GalacticSim::Objects();
             u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& k = GalacticSim::ObjectAt(u);
            if (!k.bAlive)
            {
                continue;
            }
            unsigned int t = 0;
            while (t < uTypes && auType[t] != k.uType)
            {
                ++t;
            }
            if (t == uTypes && uTypes < 32)
            {
                auType[uTypes] = k.uType;
                auCount[uTypes++] = 0;
            }
            if (t < uTypes)
            {
                ++auCount[t];
            }
        }
    }
    size_t uUsed = 0;
    pcOut[0] = 0;
    for (unsigned int t = 0; t < uTypes && uUsed < uSize; ++t)
    {
        const int iWrote = _snprintf(pcOut + uUsed, uSize - uUsed, t ? ",%s:%u" : "%s:%u", FocDatabase::Name(auType[t]),
                                     auCount[t]);
        if (iWrote < 0 || (size_t)iWrote >= uSize - uUsed)
        {
            pcOut[uUsed] = 0;
            break;
        }
        uUsed += (size_t)iWrote;
    }
}

void RefreshWidgets()
{
    for (unsigned int i = 0; i < suWidgetPlanets * kWidgetsPerPlanet; ++i)
    {
        FocUi::SetVisible(spWidgets[i], false);
        FocUi::SetSelected(spWidgets[i], false);
        if (i % kWidgetsPerPlanet == 7)
        {
            FocUi::SetAbility(spWidgets[i], GalacticAbilities::kNoCode, -1, false, "");
        }
    }
    const int iSelected = GalacticFleetView::SelectedFleet();
    for (unsigned int i = 0; i < suIcons; ++i)
    {
        const Icon& k = spIcons[i];
        if (k.uPlanet >= suWidgetPlanets || k.afRect[2] <= 0.0f)
        {
            continue;
        }
        const int iWidget = spWidgets[k.uPlanet * kWidgetsPerPlanet + k.uIndex];
        if (iWidget < 0)
        {
            continue;
        }
        char acFleets[48];
        char acGroups[160];
        size_t uUsed = 0;
        unsigned int uSlots = 0;
        bool bSelected = false;
        acFleets[0] = 0;
        for (unsigned int f = 0; f < k.uFleets; ++f)
        {
            const GalacticFleets::Fleet& kFleet = GalacticFleets::At(k.auFleets[f]);
            uSlots |= 1u << (kFleet.uSlot < GalacticFleets::kSlots ? kFleet.uSlot : 0);
            bSelected = bSelected || (int)k.auFleets[f] == iSelected;
            const int iWrote =
                _snprintf(acFleets + uUsed, sizeof(acFleets) - uUsed, f ? ",%u" : "%u", kFleet.uSerial);
            if (iWrote > 0 && (size_t)iWrote < sizeof(acFleets) - uUsed)
            {
                uUsed += (size_t)iWrote;
            }
        }
        acFleets[uUsed] = 0;
        Groups(k, acGroups, sizeof(acGroups));
        const int iFleet = SpotFleet(k);
        FocUi::SetScreenRect(iWidget, k.afRect);
        FocUi::SetRecord(iWidget, iFleet >= 0 ? (int)GalacticFleets::At((unsigned int)iFleet).uSerial : -1,
                         GalacticFleets::At(k.auFleets[0]).iOwner, uSlots, acFleets, acGroups);
        FocUi::SetSelected(iWidget, bSelected);
        FocUi::SetVisible(iWidget, true);
    }
    for (unsigned int i = 0; i < suSpots; ++i)
    {
        const Spot& k = spSpots[i];
        if (k.eKind == GalacticFleetView::kSpotStack || k.uPlanet >= suWidgetPlanets)
        {
            continue;
        }
        if (k.eKind == GalacticFleetView::kSpotSpecial)
        {
            const int iRow = SpecialRow(k.uIndex);
            const int iSpecial = iRow >= 0 ? spWidgets[k.uPlanet * kWidgetsPerPlanet + 7] : -1;
            if (iSpecial >= 0)
            {
                FocUi::SetScreenRect(iSpecial, k.afRect);
                FocUi::SetRecord(iSpecial, (int)GalacticFleets::At((unsigned int)k.iFleet).uSerial,
                                 GalacticFleets::At((unsigned int)k.iFleet).iOwner, 1u << k.uIndex, "",
                                 kaSpecials[iRow].pcText);
                FocUi::SetAbility(iSpecial, k.uIndex, kaSpecials[iRow].uCommand == GalacticSim::kCmdAbilityPrepare
                                                          ? (int)k.uActor
                                                          : -1,
                                  !k.bLocked, k.pcReason);
                FocUi::SetEnabled(iSpecial, !k.bLocked);
                FocUi::SetVisible(iSpecial, true);
            }
            continue;
        }
        const bool bSurface = k.eKind == GalacticFleetView::kSpotSurface;
        const int iWidget = spWidgets[k.uPlanet * kWidgetsPerPlanet + (bSurface ? 6 : 3 + k.uIndex)];
        if (iWidget < 0)
        {
            continue;
        }
        int iOwner = GalacticSim::Local();
        for (unsigned int g = 0; bSurface && g < suGround; ++g)
        {
            if (spGround[g].uPlanet == k.uPlanet)
            {
                iOwner = spGround[g].iOwner;
            }
        }
        FocUi::SetScreenRect(iWidget, k.afRect);
        FocUi::SetRecord(iWidget, -1, iOwner, bSurface ? 0 : 1u << k.uIndex, "", "");
        FocUi::SetVisible(iWidget, true);
    }
}

const char* Lead(unsigned int uFleet)
{
    const unsigned int u = GalacticFleets::First(uFleet);
    return u < GalacticSim::Objects() ? FocDatabase::Name(Shown(GalacticSim::ObjectAt(u))) : "-";
}

bool OrbitLess(unsigned int uA, unsigned int uB)
{
    const GalacticFleets::Fleet& kA = GalacticFleets::At(uA);
    const GalacticFleets::Fleet& kB = GalacticFleets::At(uB);
    if (kA.uPlanet != kB.uPlanet)
    {
        return kA.uPlanet < kB.uPlanet;
    }
    return kA.uOrbitSeq != kB.uOrbitSeq ? kA.uOrbitSeq < kB.uOrbitSeq : uA < uB;
}

void Put(Icon* pIcons, unsigned int uPlanet, unsigned int uIndex, unsigned int uFleet, bool bMerge)
{
    Icon& k = pIcons[uIndex];
    if (k.bShown && !bMerge)
    {
        return;
    }
    if (!k.bShown)
    {
        memset(&k, 0, sizeof(k));
        k.uPlanet = uPlanet;
        k.uIndex = uIndex;
        k.bShown = true;
        k.iRepresentative = -1;
    }
    if (k.uFleets < GalacticFleetView::kMaxIconFleets)
    {
        k.auFleets[k.uFleets++] = uFleet;
    }
    k.uCount += LiveMembers(uFleet);
}

unsigned int ForeignRank(const unsigned int* puFleets, unsigned int uFleets, int iLocal, int iBelow, bool bAll)
{
    unsigned int uRank = 0;
    for (unsigned int i = 0; i < uFleets; ++i)
    {
        const int iOwner = GalacticFleets::At(puFleets[i]).iOwner;
        if (iOwner == iLocal || (!bAll && iOwner >= iBelow))
        {
            continue;
        }
        bool bSeen = false;
        for (unsigned int j = 0; j < i && !bSeen; ++j)
        {
            bSeen = GalacticFleets::At(puFleets[j]).iOwner == iOwner;
        }
        uRank += bSeen ? 0 : 1;
    }
    return uRank;
}

float FlashAlpha(unsigned int uPlanet, unsigned int uStack)
{
    const StackFlash& k = sakFlash[uPlanet][uStack];
    return k.bOn ? 0.5f + 0.5f * cosf(k.fSeconds * sfCycleSpeed) : 1.0f;
}

void FlashArrivals(float fSeconds)
{
    const float fEnd = 3.0f * 6.28318531f / sfCycleSpeed;
    for (unsigned int p = 0; p < FocCampaign::kMaxPlanets; ++p)
    {
        for (unsigned int s = 0; s <= GalacticFleets::kSlots; ++s)
        {
            sakFlash[p][s].fSeconds += fSeconds;
            sakFlash[p][s].bOn = sakFlash[p][s].bOn && sakFlash[p][s].fSeconds < fEnd;
        }
    }
    const unsigned int uSerial = GalacticStory::ArrivalSerial();
    for (; suArrivals < uSerial; ++suArrivals)
    {
        const GalacticStory::Arrival* const pArrival = GalacticStory::ArrivalAt(suArrivals + 1);
        if (!pArrival || pArrival->iPlayer != GalacticSim::Local())
        {
            continue;
        }
        unsigned int uStack = GalacticFleets::kSlots;
        const int iFleet = GalacticFleets::FleetOf(pArrival->uObject);
        for (unsigned int i = 0; iFleet >= 0 && i < suIcons; ++i)
        {
            for (unsigned int f = 0; f < spIcons[i].uFleets; ++f)
            {
                uStack = spIcons[i].auFleets[f] == (unsigned int)iFleet ? spIcons[i].uIndex : uStack;
            }
        }
        StackFlash& kFlash = sakFlash[pArrival->uPlanet][uStack];
        kFlash.bOn = true;
        kFlash.fSeconds = 0.0f;
        if (GalacticStory::FirstOrDoubling(suFlashes, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Inform, "galactic arrival flash %u at %s stack %u for %g s", suArrivals + 1,
                GalacticSim::PlanetName(pArrival->uPlanet), uStack, fEnd);
        }
    }
}

void AssignPlanet(unsigned int uPlanet, unsigned int* puFleets, unsigned int uFleets, int iLocal)
{
    unsigned int* const auShown = puFleets;
    unsigned int uShown = 0;
    bool bOwn = true;
    for (unsigned int i = 0; i < uFleets; ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(puFleets[i]);
        if (!LiveMembers(puFleets[i]) || !GalacticFog::FleetVisible(puFleets[i], iLocal))
        {
            continue;
        }
        auShown[uShown++] = puFleets[i];
        bOwn = bOwn && kFleet.iOwner == iLocal;
    }
    if (!uShown || suIcons + GalacticFleets::kSlots > kMaxIcons)
    {
        return;
    }
    Icon akPanes[GalacticFleets::kSlots];
    memset(akPanes, 0, sizeof(akPanes));
    const unsigned int uForeign = ForeignRank(auShown, uShown, iLocal, 0, true);
    if (uForeign >= 2)
    {
        bool bLocalDrawn = false;
        for (unsigned int i = 0; i < uShown; ++i)
        {
            bLocalDrawn = bLocalDrawn || GalacticFleets::At(auShown[i]).iOwner == iLocal;
        }
        for (unsigned int r = 0; r < uForeign; ++r)
        {
            for (unsigned int i = 0; i < uShown; ++i)
            {
                const int iOwner = GalacticFleets::At(auShown[i]).iOwner;
                if (iOwner != iLocal && ForeignRank(auShown, uShown, iLocal, iOwner, false) == r)
                {
                    Put(akPanes, uPlanet, r == 0 ? 0 : r == 1 || bLocalDrawn ? 2 : 1, auShown[i], true);
                }
            }
        }
        for (unsigned int i = 0; i < uShown; ++i)
        {
            if (GalacticFleets::At(auShown[i]).iOwner == iLocal)
            {
                Put(akPanes, uPlanet, 1, auShown[i], true);
            }
        }
    }
    for (unsigned int s = 0; uForeign < 2 && s < GalacticFleets::kSlots; ++s)
    {
        for (unsigned int i = 0; i < uShown; ++i)
        {
            const GalacticFleets::Fleet& kFleet = GalacticFleets::At(auShown[i]);
            const unsigned int uSlot = kFleet.uSlot < GalacticFleets::kSlots ? kFleet.uSlot : 0;
            if (uSlot != s)
            {
                continue;
            }
            if (bOwn)
            {
                Put(akPanes, uPlanet, s, auShown[i], s == 0);
            }
            else if (kFleet.iOwner != iLocal)
            {
                Put(akPanes, uPlanet, 0, auShown[i], true);
            }
            else
            {
                Put(akPanes, uPlanet, s == 1 ? 1 : 2, auShown[i], true);
            }
        }
    }
    const bool bHeroFirst = (FocUi::Filters() & FocUi::kFilterHeroes) != 0;
    for (unsigned int s = 0; s < GalacticFleets::kSlots; ++s)
    {
        if (akPanes[s].bShown)
        {
            akPanes[s].iRepresentative =
                GalacticFleetView::Representative(akPanes[s].auFleets, akPanes[s].uFleets, bHeroFirst);
            spIcons[suIcons++] = akPanes[s];
        }
    }
}

}

bool GalacticFleetView::Build()
{
    Release();
    sfCycleSpeed = FocDatabase::GetFloat(FocDatabase::TheConstants(), "GUI_Cycle_Speed", 5.0f);
    sfCycleSpeed = sfCycleSpeed >= 0.1f && sfCycleSpeed <= 1000.0f ? sfCycleSpeed : 5.0f;
    spIcons = new Icon[kMaxIcons];
    spOrder = new unsigned int[GalacticFleets::kMaxFleets];
    spSeen = new SeenLeg[GalacticFleets::kMaxFleets];
    memset(spSeen, 0, sizeof(SeenLeg) * GalacticFleets::kMaxFleets);
    spFlight = new Flight[GalacticFleets::kMaxFleets];
    memset(spFlight, 0, sizeof(Flight) * GalacticFleets::kMaxFleets);
    spLines = new GalacticMaterial::PrimVertex[GalacticFleets::kMaxFleets * 6];
    suFlightLogged = ~0u;
    sbFlightEmptyLogged = false;
    const FocDatabase::Object uFleetType = FocDatabase::Find(FocDatabase::GameObjects, "Galactic_Fleet");
    char acFleetModel[128];
    FocNumbers::Trim(uFleetType != kNone ? FocDatabase::Get(uFleetType, "Galactic_Model_Name") : "", acFleetModel,
                     sizeof(acFleetModel));
    sfFleetScale = uFleetType != kNone ? FocDatabase::GetFloat(uFleetType, "Scale_Factor", 1.0f) : 1.0f;
    siFleetModel = GalacticScene::AddModel(acFleetModel[0] ? acFleetModel : "w_planet_fleet.alo");
    if (siFleetModel < 0)
    {
        LOG(LogEaw, Warning, "galactic fleet view: fleet model %s did not load, fleets in flight draw no model",
            acFleetModel[0] ? acFleetModel : "w_planet_fleet.alo");
    }
    char acLine[64];
    FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Fleet_Movement_Line_Texture_Name"), acLine,
                     sizeof(acLine));
    char acLinePath[128];
    _snprintf(acLinePath, sizeof(acLinePath), "Data\\Art\\Textures\\%s", acLine[0] ? acLine : "w_galaxy_line.tga");
    acLinePath[sizeof(acLinePath) - 1] = 0;
    spLineTexture = GalacticMaterial::LoadTexture(acLinePath);
    if (!spLineTexture)
    {
        LOG(LogEaw, Warning, "galactic fleet view: line texture %s did not load, route lines are not drawn", acLinePath);
    }
    LOG(LogEaw, Inform, "galactic fleet view: flight model %s (%d) scale %.2f line %s",
        acFleetModel[0] ? acFleetModel : "w_planet_fleet.alo", siFleetModel, sfFleetScale, acLinePath);
    sbPrimed = false;
    sbWarned = false;
    suWarnedAt = 0;
    spGround = new Ground[FocCampaign::kMaxPlanets];
    spSpots = new Spot[kMaxSpots];
    suSpots = 0;
    siFleet = -1;
    suIcons = 0;
    suGround = 0;
    suLogged = ~0u;
    sbAtlas = FocMtd::Load(kAtlasKey, &skAtlas);
    spAtlasTexture = sbAtlas ? GalacticMaterial::LoadTexture(skAtlas.acTexture) : 0;
    char acBand[64];
    FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), "Fleet_Hyperspace_Band_Texture_Name"), acBand,
                     sizeof(acBand));
    char acBandPath[128];
    _snprintf(acBandPath, sizeof(acBandPath), "Data\\Art\\Textures\\%s", acBand[0] ? acBand : "w_galaxy_line.tga");
    acBandPath[sizeof(acBandPath) - 1] = 0;
    spBandTexture = GalacticMaterial::LoadTexture(acBandPath);
    if (!spBandTexture)
    {
        LOG(LogEaw, Warning, "galactic fleet view: band texture %s did not load, the drag band is not drawn", acBandPath);
    }
    if (!spAtlasTexture)
    {
        LOG(LogEaw, Error, "galactic fleet view: %s or its texture did not load", kAtlasKey);
    }
    const FocDatabase::Object uLocal = FactionOf(GalacticSim::Local());
    FocNumbers::Trim(uLocal != kNone ? GalacticTypes::Text(uLocal, "Alternate_Icon_Prefix") : "", sacPrefix,
                     sizeof(sacPrefix));
    ReadStack("g_planet_fleet", &skFleet);
    ReadStack("g_planet_land_forces", &skLand);
    if (!Find(kStealthOverlay, &skStealth))
    {
        LOG(LogEaw, Warning, "galactic fleet view: %s is not in %s", kStealthOverlay, kAtlasKey);
    }
    if (!Find(kBribePlate, &skBribe))
    {
        LOG(LogEaw, Warning, "galactic fleet view: %s is not in %s, the bribe quote draws without its plate", kBribePlate,
            kAtlasKey);
    }
    if (!Find(kRaidOverlay, &skRaid))
    {
        LOG(LogEaw, Warning, "galactic fleet view: %s is not in %s", kRaidOverlay, kAtlasKey);
    }
    char acFrame[96] = {};
    char acOver[96] = {};
    FocUiStyle::TextureName(kSpecialComponent, "Blank_Texture_Name", 0, acFrame, sizeof(acFrame));
    FocUiStyle::TextureName(kSpecialComponent, "Mouse_Over_Texture_Name", 0, acOver, sizeof(acOver));
    Find(acFrame, &skSpecialFrame);
    Find(acOver, &skSpecialOver);
    const FocDatabase::Node uSpecial = GalacticMarkers::Component(kSpecialComponent);
    sfSpecialScale = uSpecial != kNone ? GalacticTypes::NodeFloat(uSpecial, "Scale", 1.0f) : 1.0f;
    PairOr(uSpecial, "Offset", -48.0f, -20.0f, safSpecialOffset);
    FocUiStyle::ReadStyle(kSpecialComponent, false, &skSpecialStyle);
    suSpecialTextHeight = 0;
    suSpecialLogged = 0;
    LOG(LogEaw, Inform,
        "galactic fleet view: %s frame %s (%s) over %s (%s) scale %g offset %g %g text %s %g pt offset %g %g, "
        "%s %s",
        kSpecialComponent, acFrame[0] ? acFrame : "-", skSpecialFrame.bHave ? "found" : "missing",
        acOver[0] ? acOver : "-", skSpecialOver.bHave ? "found" : "missing", sfSpecialScale, safSpecialOffset[0],
        safSpecialOffset[1], skSpecialStyle.acFace, skSpecialStyle.fPoint, skSpecialStyle.afOffset[0],
        skSpecialStyle.afOffset[1], kRaidOverlay, skRaid.bHave ? "found" : "missing");
    const FocCampaign::Start& kStart = GalacticSim::Start();
    suWidgetPlanets = kStart.uPlanets;
    spWidgets = new int[suWidgetPlanets * kWidgetsPerPlanet];
    unsigned int uAdded = 0;
    unsigned int uShown = 0;
    for (unsigned int p = 0; p < suWidgetPlanets; ++p)
    {
        uShown += kStart.akPlanets[p].bBackground ? 0 : 1;
    }
    FocUi::Reserve(uShown * kWidgetsPerPlanet);
    const float afNone[4] = {};
    for (unsigned int p = 0; p < suWidgetPlanets; ++p)
    {
        for (unsigned int w = 0; w < kWidgetsPerPlanet; ++w)
        {
            spWidgets[p * kWidgetsPerPlanet + w] = -1;
            if (kStart.akPlanets[p].bBackground)
            {
                continue;
            }
            char acName[48];
            const char* const pcPlanet = GalacticSim::PlanetName(p);
            if (w < 3)
            {
                _snprintf(acName, sizeof(acName), "stack_%s_%u", pcPlanet, w);
            }
            else if (w < 6)
            {
                _snprintf(acName, sizeof(acName), "slot_%s_%u", pcPlanet, w - 3);
            }
            else if (w == 6)
            {
                _snprintf(acName, sizeof(acName), "surface_%s", pcPlanet);
            }
            else
            {
                _snprintf(acName, sizeof(acName), "spot_%s", pcPlanet);
            }
            acName[sizeof(acName) - 1] = 0;
            spWidgets[p * kWidgetsPerPlanet + w] = FocUi::AddWidget(acName, FocUi::kIcon, afNone, afNone, false);
            if (w >= 3 && w != 6)
            {
                FocUi::SetAbility(spWidgets[p * kWidgetsPerPlanet + w], GalacticAbilities::kNoCode, -1, false, "");
            }
            uAdded += spWidgets[p * kWidgetsPerPlanet + w] >= 0 ? 1 : 0;
        }
    }
    LOG(LogEaw, Inform, "galactic fleet view: %u spot widgets for %u planets (%u widgets in all)", uAdded,
        suWidgetPlanets, FocUi::Count());
    sbBuilt = true;
    return true;
}

void GalacticFleetView::Release()
{
    delete[] spIcons;
    spIcons = 0;
    delete[] spOrder;
    spOrder = 0;
    delete[] spSeen;
    spSeen = 0;
    delete[] spFlight;
    spFlight = 0;
    delete[] spLines;
    spLines = 0;
    siFleetModel = -1;
    spLineTexture = 0;
    delete[] spGround;
    spGround = 0;
    delete[] spSpots;
    spSpots = 0;
    delete[] spWidgets;
    spWidgets = 0;
    delete spSpecialText;
    spSpecialText = 0;
    delete spBribeText;
    spBribeText = 0;
    sfBribeBuilt = -1.0f;
    sfBribe = 0.0f;
    siBribeFleet = -1;
    suSpecialTextHeight = 0;
    suWidgetPlanets = 0;
    suSpots = 0;
    siFleet = -1;
    if (sbAtlas)
    {
        FocMtd::Free(&skAtlas);
    }
    sbAtlas = false;
    spAtlasTexture = 0;
    spBandTexture = 0;
    siBandFleet = -1;
    siBandLogged = -1;
    suBand = 0;
    sbGuide = false;
    suIcons = 0;
    suGround = 0;
    memset(sakFlash, 0, sizeof(sakFlash));
    suArrivals = 0;
    suFlashes = 0;
    sbBuilt = false;
}

static void WarnApproaching(int iLocal)
{
    const bool bFirst = !sbPrimed;
    sbPrimed = true;
    for (unsigned int i = 0; i < GalacticFleets::Count() && i < GalacticFleets::kMaxFleets; ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        SeenLeg& kSeen = spSeen[i];
        if (!kFleet.bAlive || !kFleet.bOnLeg)
        {
            kSeen.bOnLeg = false;
            continue;
        }
        if (kSeen.bOnLeg && kSeen.uSerial == kFleet.uSerial && kSeen.uFrom == kFleet.uFrom && kSeen.uTo == kFleet.uTo &&
            kSeen.uFrame == kFleet.uLegFrame)
        {
            continue;
        }
        kSeen.bOnLeg = true;
        kSeen.uSerial = kFleet.uSerial;
        kSeen.uFrom = kFleet.uFrom;
        kSeen.uTo = kFleet.uTo;
        kSeen.uFrame = kFleet.uLegFrame;
        if (bFirst || kFleet.uTo >= GalacticSim::Planets() || GalacticSim::Planet(kFleet.uTo).iOwner != iLocal ||
            kFleet.iOwner < 0 || iLocal < 0 || !GalacticFleets::Enemies(kFleet.iOwner, iLocal) ||
            GalacticPaths::AllStealth(i))
        {
            continue;
        }
        bool bGuarded = false;
        for (unsigned int j = 0; j < GalacticFleets::Count() && !bGuarded; ++j)
        {
            const GalacticFleets::Fleet& kOther = GalacticFleets::At(j);
            bGuarded = kOther.bAlive && !kOther.bOnLeg && kOther.uPlanet == kFleet.uTo && kOther.iOwner == iLocal &&
                       LiveMembers(j) > 0;
        }
        if (!bGuarded)
        {
            continue;
        }
        const unsigned int uNow = GalacticClock::ModeFrame();
        if (sbWarned && uNow - suWarnedAt < 5 * GalacticClock::kLogicFps)
        {
            continue;
        }
        sbWarned = true;
        suWarnedAt = uNow;
        EawLog("galactic event approaching fleet %u planet %s", i, GalacticSim::PlanetName(kFleet.uTo));
    }
}

void GalacticFleetView::Update(float fSeconds)
{
    suIcons = 0;
    suGround = 0;
    if (!sbBuilt || !GalacticSim::Running())
    {
        return;
    }
    const int iLocal = GalacticSim::Local();
    unsigned int uOrder = 0;
    for (unsigned int i = 0; i < GalacticFleets::Count() && uOrder < GalacticFleets::kMaxFleets; ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (kFleet.bAlive && !kFleet.bOnLeg && kFleet.uPlanet < GalacticSim::Planets())
        {
            spOrder[uOrder++] = i;
        }
    }
    std::sort(spOrder, spOrder + uOrder, OrbitLess);
    for (unsigned int b = 0; b < uOrder;)
    {
        const unsigned int uPlanet = GalacticFleets::At(spOrder[b]).uPlanet;
        unsigned int e = b + 1;
        while (e < uOrder && GalacticFleets::At(spOrder[e]).uPlanet == uPlanet)
        {
            ++e;
        }
        AssignPlanet(uPlanet, spOrder + b, e - b, iLocal);
        b = e;
    }
    UpdateGround(iLocal);
    UpdateFlights();
    FlashArrivals(fSeconds);
    WarnApproaching(iLocal);
}

unsigned int GalacticFleetView::Icons(const Icon** ppOut)
{
    *ppOut = spIcons;
    return suIcons;
}

int GalacticFleetView::Representative(const unsigned int* puFleets, unsigned int uFleets, bool bHeroFirst)
{
    Ranker kRanker;
    for (unsigned int i = 0; i < uFleets; ++i)
    {
        if (puFleets[i] >= GalacticFleets::Count())
        {
            continue;
        }
        for (unsigned int u = GalacticFleets::First(puFleets[i]); u < GalacticSim::Objects();
             u = GalacticFleets::Next(u))
        {
            kRanker.Add(GalacticSim::ObjectAt(u));
        }
    }
    return kRanker.Pick(bHeroFirst);
}

bool GalacticFleetView::PickSpot(float fX, float fY, Spot* pOut)
{
    pOut->eKind = kSpotNone;
    return sbBuilt && (PickSpecial(fX, fY, pOut) || PickIn(false, fX, fY, pOut) || PickIn(true, fX, fY, pOut));
}

bool GalacticFleetView::PickSurface(float fX, float fY, Spot* pOut)
{
    pOut->eKind = kSpotNone;
    return sbBuilt && PickIn(true, fX, fY, pOut);
}

bool GalacticFleetView::Special(unsigned int uCode, unsigned int* puCommand, const char** ppcName)
{
    const int iRow = SpecialRow(uCode);
    if (iRow < 0)
    {
        *puCommand = GalacticSim::kCmdKinds;
        *ppcName = "";
        return false;
    }
    *puCommand = kaSpecials[iRow].uCommand;
    *ppcName = kaSpecials[iRow].pcName;
    return true;
}

bool GalacticFleetView::FindSpot(SpotKind eKind, unsigned int uPlanet, unsigned int uIndex, Spot* pOut)
{
    for (unsigned int i = 0; sbBuilt && i < suSpots; ++i)
    {
        const Spot& k = spSpots[i];
        if (k.eKind == eKind && k.uPlanet == uPlanet && (eKind == kSpotSurface || k.uIndex == uIndex))
        {
            *pOut = k;
            return true;
        }
    }
    pOut->eKind = kSpotNone;
    return false;
}

bool GalacticFleetView::Picture(const Spot& kSpot, const GalacticMath::Matrix* pScreen, float fCx, float fCy,
                                float fScale, float fAlpha, float afSize[2])
{
    afSize[0] = afSize[1] = 0.0f;
    const Stack* pStack = 0;
    unsigned int uCount = 0;
    int iOwner = -1;
    int iRepresentative = -1;
    const Sprite* pBadge = 0;
    for (unsigned int i = 0; kSpot.eKind == kSpotStack && i < suIcons; ++i)
    {
        const Icon& k = spIcons[i];
        if (k.uPlanet == kSpot.uPlanet && k.uIndex == kSpot.uIndex && k.uFleets)
        {
            pStack = &skFleet;
            uCount = k.uCount;
            iOwner = GalacticFleets::At(k.auFleets[0]).iOwner;
            iRepresentative = k.iRepresentative;
            pBadge = Badge(k);
        }
    }
    for (unsigned int i = 0; kSpot.eKind == kSpotSurface && i < suGround; ++i)
    {
        const Ground& g = spGround[i];
        if (g.uPlanet == kSpot.uPlanet)
        {
            pStack = &skLand;
            uCount = g.uCount;
            iOwner = g.iOwner;
            iRepresentative = g.iRepresentative;
        }
    }
    if (!sbBuilt || !spAtlasTexture || !pStack || !pStack->uTextures || !uCount)
    {
        return false;
    }
    const Sprite& kBack = pStack->akTextures[StackIndex(*pStack, uCount)];
    if (!kBack.bHave)
    {
        return false;
    }
    afSize[0] = kBack.afSize[0] * pStack->fScale;
    afSize[1] = kBack.afSize[1] * pStack->fScale;
    float afRect[4];
    if (pScreen)
    {
        DrawStack(*pScreen, *pStack, fCx, fCy, fScale, uCount, iOwner, iRepresentative, pBadge, afRect, fAlpha);
    }
    return true;
}

unsigned int GalacticFleetView::GroundUnits(unsigned int uPlanet, unsigned int* puOut, unsigned int uMax)
{
    if (uPlanet >= GalacticSim::Planets())
    {
        return 0;
    }
    const int iLocal = GalacticSim::Local();
    const bool bCount = GroundCount(uPlanet, iLocal);
    unsigned int uOut = 0;
    for (unsigned int u = 0; u < GalacticSim::Objects() && uOut < uMax; ++u)
    {
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt(u);
        if (k.bAlive && k.uPlanet == uPlanet && k.uKind == FocCampaign::kForceGarrison && GroundShown(k, bCount, iLocal))
        {
            puOut[uOut++] = u;
        }
    }
    return uOut;
}

int GalacticFleetView::SelectedFleet()
{
    if (siFleet < 0 || (unsigned int)siFleet >= GalacticFleets::Count())
    {
        return -1;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At((unsigned int)siFleet);
    return kFleet.bAlive && kFleet.uSerial == suFleetSerial ? siFleet : -1;
}

void GalacticFleetView::SelectFleet(int iFleet)
{
    const int iWas = SelectedFleet();
    siFleet = iFleet >= 0 && (unsigned int)iFleet < GalacticFleets::Count() ? iFleet : -1;
    suFleetSerial = siFleet >= 0 ? GalacticFleets::At((unsigned int)siFleet).uSerial : 0;
    if (siFleet != iWas)
    {
        LOG(LogEaw, Inform, "galactic fleet select %d (serial %d, lead %s)", siFleet,
            siFleet >= 0 ? (int)GalacticFleets::At((unsigned int)siFleet).uSerial : -1,
            siFleet >= 0 ? Lead((unsigned int)siFleet) : "-");
    }
}

void GalacticFleetView::Draw(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight)
{
    if (sbBuilt && GalacticSim::Running())
    {
        DrawFlights(kViewProjection, uWidth, uHeight);
    }
    if (!sbBuilt || !spAtlasTexture)
    {
        return;
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    const float fUi = fminf((float)uWidth / 1024.0f, (float)uHeight / 768.0f);
    const float* const afSide =
        skFleet.bWide && (float)uWidth / (float)uHeight >= 1.75f ? skFleet.afWide : skFleet.afSide;
    const FocCampaign::Start& kStart = GalacticSim::Start();
    unsigned int uDrawn = 0;
    unsigned int uSignature = suIcons * 131u + suGround;
    for (unsigned int i = 0; i < suIcons; ++i)
    {
        Icon& k = spIcons[i];
        float afPoint[2];
        memset(k.afRect, 0, sizeof(k.afRect));
        if (k.uPlanet >= kStart.uPlanets ||
            !GalacticMarkers::ScreenPoint(kViewProjection, kStart.akPlanets[k.uPlanet].afPos, uWidth, uHeight, afPoint))
        {
            continue;
        }
        const float fDx = k.uIndex == 0 ? -afSide[0] : k.uIndex == 2 ? afSide[0] : 0.0f;
        const float fDy = k.uIndex == 1 ? skFleet.afOffset[1] : afSide[1];
        const int iOwner = GalacticFleets::At(k.auFleets[0]).iOwner;
        uDrawn += DrawStack(kScreen, skFleet, afPoint[0] + fDx * fUi, afPoint[1] - fDy * fUi, fUi, k.uCount, iOwner,
                            k.iRepresentative, Badge(k), k.afRect, FlashAlpha(k.uPlanet, k.uIndex))
                      ? 1
                      : 0;
        uSignature = uSignature * 31u + k.uPlanet * 7u + k.uIndex + k.uCount * 1009u + (unsigned int)k.iRepresentative;
    }
    unsigned int uGroundDrawn = 0;
    for (unsigned int i = 0; i < suGround; ++i)
    {
        Ground& g = spGround[i];
        float afPoint[2];
        memset(g.afRect, 0, sizeof(g.afRect));
        if (!GalacticMarkers::ScreenPoint(kViewProjection, kStart.akPlanets[g.uPlanet].afPos, uWidth, uHeight, afPoint))
        {
            continue;
        }
        uGroundDrawn += DrawStack(kScreen, skLand, afPoint[0], afPoint[1] - skLand.afOffset[1] * fUi, fUi, g.uCount,
                                  g.iOwner, g.iRepresentative, 0, g.afRect,
                                  FlashAlpha(g.uPlanet, GalacticFleets::kSlots))
                            ? 1
                            : 0;
        uSignature = uSignature * 31u + g.uPlanet * 7u + g.uCount * 1009u + (unsigned int)g.iRepresentative;
    }
    if (siBandFleet >= 0 && !BandFleetDocked(siBandFleet))
    {
        SetBand(-1, 0.0f, 0.0f, -1, uWidth, uHeight);
    }
    BuildSpots(kViewProjection, uWidth, uHeight, fUi, afSide);
    BuildSpecials(kViewProjection, uWidth, uHeight, fUi);
    DrawBand(kViewProjection);
    BuildSpecialText(uWidth, uHeight, fUi);
    DrawSpecials(kScreen, fUi);
    DrawBribe(kScreen, fUi);
    RefreshWidgets();
    if (uSignature == suLogged)
    {
        return;
    }
    suLogged = uSignature;
    LOG(LogEaw, Inform, "galactic fleet view: %u orbit icons (%u drawn), %u ground badges (%u drawn) at %ux%u", suIcons,
        uDrawn, suGround, uGroundDrawn, uWidth, uHeight);
    for (unsigned int i = 0; i < suIcons; ++i)
    {
        const Icon& k = spIcons[i];
        char acFleets[96];
        size_t uUsed = 0;
        acFleets[0] = 0;
        for (unsigned int f = 0; f < k.uFleets; ++f)
        {
            const int iWrote =
                _snprintf(acFleets + uUsed, sizeof(acFleets) - uUsed, f ? ",%u" : "%u", k.auFleets[f]);
            if (iWrote < 0 || (size_t)iWrote >= sizeof(acFleets) - uUsed)
            {
                break;
            }
            uUsed += (size_t)iWrote;
        }
        acFleets[uUsed] = 0;
        LOG(LogEaw, Inform,
            "galactic fleet icon: %s icon %u fleets %s lead %s count %u stack %u best %s rect %.0f %.0f %.0f %.0f%s",
            GalacticSim::PlanetName(k.uPlanet), k.uIndex, acFleets, Lead(k.auFleets[0]), k.uCount,
            StackIndex(skFleet, k.uCount),
            k.iRepresentative >= 0 ? FocDatabase::Name((FocDatabase::Object)k.iRepresentative) : "-", k.afRect[0],
            k.afRect[1], k.afRect[2], k.afRect[3], AllStealth(k) ? " stealth" : AllRaid(k) ? " raid" : "");
    }
    for (unsigned int i = 0; i < suGround; ++i)
    {
        const Ground& g = spGround[i];
        LOG(LogEaw, Inform, "galactic ground badge: %s count %u owner %s best %s rect %.0f %.0f %.0f %.0f",
            GalacticSim::PlanetName(g.uPlanet), g.uCount, GalacticSim::PlayerName(g.iOwner),
            g.iRepresentative >= 0 ? FocDatabase::Name((FocDatabase::Object)g.iRepresentative) : "-", g.afRect[0],
            g.afRect[1], g.afRect[2], g.afRect[3]);
    }
}

void GalacticFleetView::SetBand(int iFleet, float fX, float fY, int iPicked, unsigned int uWidth, unsigned int uHeight)
{
    suBand = 0;
    sbGuide = false;
    sfBribe = 0.0f;
    if (!BandFleetDocked(iFleet))
    {
        siBribeFleet = -1;
        if (siBandFleet >= 0 && siBandLogged >= 0)
        {
            LOG(LogEaw, Inform, "galactic event drag_band fleet %d cleared", siBandFleet);
        }
        siBandFleet = -1;
        siBandLogged = -1;
        return;
    }
    siBandFleet = iFleet;
    siBandGround = -1;
    safMouse[0] = fX;
    safMouse[1] = fY;
    memset(sabBandReach, 0, sizeof(sabBandReach));
    GalacticPaths::HumanReach((unsigned int)iFleet, sabBandReach, FocCampaign::kMaxPlanets);
    const unsigned int uFrom = GalacticFleets::At((unsigned int)iFleet).uPlanet;
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const int iTarget = iPicked;
    int iKey = 0;
    if (iTarget >= 0)
    {
        if ((unsigned int)iTarget != uFrom)
        {
            suBand = GalacticPaths::HumanPath((unsigned int)iFleet, (unsigned int)iTarget, sauBand, kMaxBandHops);
        }
        iKey = 2 + iTarget * (int)(kMaxBandHops + 1) + (int)suBand;
        if (suBand >= 2 && GalacticCorruption::Benefits(GalacticFleets::At((unsigned int)iFleet).iOwner))
        {
            sfBribe = StackBribe((unsigned int)iFleet);
        }
    }
    else if (PlanePoint(GalacticScene::ViewProjection(), fX, fY, uWidth, uHeight, safGuide))
    {
        const float fDx = safGuide[0] - kStart.akPlanets[uFrom].afPos[0];
        const float fDy = safGuide[1] - kStart.akPlanets[uFrom].afPos[1];
        const float fMax = FocCampaign::MoveRange();
        sbGuide = sqrtf(fDx * fDx + fDy * fDy) < fMax;
        iKey = sbGuide ? 1 : 0;
    }
    if (iFleet != siBribeFleet || sfBribe != sfBribeLogged)
    {
        if (sfBribe > 0.0f || (iFleet == siBribeFleet && sfBribeLogged > 0.0f))
        {
            LOG(LogEaw, Inform, "bribe: quote %d %.9g", iFleet, sfBribe);
        }
        siBribeFleet = iFleet;
        sfBribeLogged = sfBribe;
    }
    if (iKey == siBandLogged)
    {
        return;
    }
    siBandLogged = iKey;
    if (suBand >= 2)
    {
        char acPath[256];
        size_t uUsed = 0;
        acPath[0] = 0;
        for (unsigned int i = 0; i < suBand; ++i)
        {
            const int iWrote = _snprintf(acPath + uUsed, sizeof(acPath) - uUsed, i ? " %s" : "%s",
                                         GalacticSim::PlanetName(sauBand[i]));
            if (iWrote < 0 || (size_t)iWrote >= sizeof(acPath) - uUsed)
            {
                break;
            }
            uUsed += (size_t)iWrote;
        }
        acPath[uUsed] = 0;
        LOG(LogEaw, Inform, "galactic event drag_band fleet %d band %u segments path %s", iFleet, suBand - 1, acPath);
    }
    else
    {
        LOG(LogEaw, Inform, "galactic event drag_band fleet %d %s", iFleet, sbGuide ? "guide" : "none");
    }
}

void GalacticFleetView::SetGroundBand(int iPlanet)
{
    if (iPlanet < 0 || (unsigned int)iPlanet >= GalacticSim::Planets())
    {
        if (siBandGround >= 0)
        {
            LOG(LogEaw, Inform, "galactic event drag_band ground %s cleared", GalacticSim::PlanetName((unsigned int)siBandGround));
        }
        siBandGround = -1;
        return;
    }
    SetBand(-1, 0.0f, 0.0f, -1, 0, 0);
    siBandGround = iPlanet;
    const int iLocal = GalacticSim::Local();
    bool bStealth = true;
    unsigned int uUnits = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt(i);
        if (k.bAlive && k.uKind == FocCampaign::kForceGarrison && k.uFleet == GalacticFleets::kNoFleet &&
            k.uPlanet == (unsigned int)iPlanet && k.iOwner == iLocal)
        {
            ++uUnits;
            bStealth = bStealth && GalacticProduction::IsStealth(k.uType);
        }
    }
    memset(sabBandReach, 0, sizeof(sabBandReach));
    const unsigned int uReach = GalacticPaths::HumanReachFrom(iLocal, (unsigned int)iPlanet, uUnits > 0 && bStealth,
                                                             sabBandReach, FocCampaign::kMaxPlanets);
    LOG(LogEaw, Inform, "galactic event drag_band ground %s units %u reach %u", GalacticSim::PlanetName(iPlanet), uUnits,
        uReach);
}
