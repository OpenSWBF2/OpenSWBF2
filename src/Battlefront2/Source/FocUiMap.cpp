#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include <algorithm>

#include "FocDialog.h"
#include "FocUi.h"
#include "FocUiCard.h"
#include "FocUiLog.h"
#include "FocUiMap.h"
#include "FocUiStyle.h"
#include "GalacticCamera.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticText.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocTed.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"
#include "ZlibFL/zlib.h"

namespace
{
const FocDatabase::Object kNone = FocDatabase::kNone;
const unsigned int kMaxHeader = 1024;
const unsigned int kBaseCap = 80;
const unsigned int kUnitCap = 10;
const unsigned int kMaxBuilds = 80;
const unsigned int kMaxUnits = 10;
const unsigned int kMaxStructures = 128;
const unsigned int kMaxCompanies = 128;
const unsigned int kNoObject = 0xFFFFFFFFu;

enum MarkerKind
{
    kInBase,
    kOutBase,
    kDefender,
    kSpecific,
    kReinforcement,
    kBunker,
    kBuildPad
};

struct TypeCrc
{
    unsigned int uCrc;
    FocDatabase::Object uType;
};

struct UiMarker
{
    unsigned int uRecord;
    unsigned int uKind;
    float fX;
    float fY;
    char acSpecific[160];
};

struct Pad
{
    const UiMarker* pMarker;
    unsigned int uObject;
    FocDatabase::Object uType;
    char acSpecificType[64];
    float fShield;
    bool bFixed;
    bool bDim;
};

struct Structure
{
    unsigned int uId;
    FocDatabase::Object uType;
    int iOwner;
    char acName[64];
    char acBase[32];
    char acEvery[64];
    char acAdditional[64];
    float fShield;
    bool bRemembered;
    unsigned int uRemembered;
};

struct Company
{
    unsigned int uId;
    unsigned int uLanding;
    FocDatabase::Object uType;
    bool bRemembered;
    unsigned int uRemembered;
};

struct Model
{
    UiMarker akMarkers[kMaxHeader];
    unsigned int uMarkers;
    float afExtent[2];
    Pad akBuilds[kMaxBuilds];
    unsigned int uBuilds;
    Pad akUnits[kMaxUnits];
    unsigned int uUnits;
    const UiMarker* apPosts[kMaxHeader];
    unsigned int uPosts;
    const UiMarker* apStrong[kMaxHeader];
    unsigned int uStrong;
};

TypeCrc* spCrcs;
unsigned int suCrcs;
FocTed::Marker* spHeader;
Model* spModel;

void Fold(const char* pcFrom, char* acOut, size_t uSize)
{
    FocNumbers::Trim(pcFrom ? pcFrom : "", acOut, uSize);
    for (char* pc = acOut; *pc; ++pc)
    {
        *pc = (char)toupper((unsigned char)*pc);
    }
}

bool Whole(const char* pcIn, char* acOut, size_t uSize)
{
    FocNumbers::Trim(pcIn, acOut, uSize);
    const size_t uLen = strlen(acOut);
    if (uLen + 1 < uSize)
    {
        return true;
    }
    char acRest[2];
    FocNumbers::Trim(strstr(pcIn, acOut) + uLen, acRest, sizeof(acRest));
    return acRest[0] == 0;
}

unsigned int TypeNameCrc(const char* pcName)
{
    char acUpper[256];
    Fold(pcName, acUpper, sizeof(acUpper));
    return (unsigned int)crc32(0L, (const Bytef*)acUpper, (uInt)strlen(acUpper));
}

bool CompareCrc(const TypeCrc& kA, const TypeCrc& kB)
{
    return kA.uCrc < kB.uCrc;
}

FocDatabase::Object TypeOfCrc(unsigned int uCrc)
{
    const TypeCrc kKey = { uCrc, kNone };
    const TypeCrc* const p = std::lower_bound(spCrcs, spCrcs + suCrcs, kKey, CompareCrc);
    return p != spCrcs + suCrcs && p->uCrc == uCrc ? p->uType : kNone;
}

bool MarkerAccepts(const UiMarker& kMarker, const char* pcName)
{
    char acTarget[96];
    Fold(pcName, acTarget, sizeof(acTarget));
    if (!acTarget[0])
    {
        return false;
    }
    char acValues[160];
    Fold(kMarker.acSpecific, acValues, sizeof(acValues));
    const char* pc = acValues;
    while (*pc)
    {
        const size_t uLen = strcspn(pc, ", \t\r\n");
        if (uLen == strlen(acTarget) && strncmp(pc, acTarget, uLen) == 0)
        {
            return true;
        }
        if (!pc[uLen])
        {
            break;
        }
        pc += uLen + 1;
    }
    return false;
}

bool KindOf(FocDatabase::Object uType, unsigned int* puKind, char* acSpecific, size_t uSize)
{
    char acName[160];
    Fold(FocDatabase::Name(uType), acName, sizeof(acName));
    if (!Whole(FocDatabase::Get(uType, "Marker_For_Specific_Object_Type"), acSpecific, uSize))
    {
        LOG(LogEaw, Inform, "focui map: marker type %s has a specific type list longer than %u, refused",
            FocDatabase::Name(uType), (unsigned int)uSize - 1);
        return false;
    }
    if (strcmp(acName, "IN BASE SPECIAL STRUCTURE POSITION") == 0)
    {
        *puKind = kInBase;
    }
    else if (strcmp(acName, "OUT BASE SPECIAL STRUCTURE POSITION") == 0)
    {
        *puKind = kOutBase;
    }
    else if (strcmp(acName, "DEFENDING FORCES POSITION") == 0)
    {
        *puKind = kDefender;
    }
    else if (acSpecific[0])
    {
        *puKind = kSpecific;
    }
    else if (strncmp(acName, "REINFORCEMENT_POINT", 19) == 0)
    {
        *puKind = kReinforcement;
    }
    else if (strcmp(acName, "GARRISON_BUNKER_CAPTURABLE") == 0)
    {
        *puKind = kBunker;
    }
    else if (strcmp(acName, "SKIRMISH_BUILD_PAD") == 0)
    {
        *puKind = kBuildPad;
    }
    else
    {
        return false;
    }
    return true;
}

bool ReadMarkers(const char* pcMap, Model& m, unsigned int* puUnmatched, unsigned int* puDropped)
{
    m.uMarkers = 0;
    *puDropped = 0;
    *puUnmatched = 0;
    unsigned int uCount = 0;
    if (!pcMap[0] || !FocTed::ReadMarkers(pcMap, spHeader, kMaxHeader, &uCount, m.afExtent))
    {
        return false;
    }
    static UiMarker sakGroups[7][kMaxHeader];
    unsigned int auGroups[7] = {};
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const FocDatabase::Object uType = TypeOfCrc(spHeader[i].uTypeCrc);
        UiMarker kMarker;
        if (uType == kNone || !KindOf(uType, &kMarker.uKind, kMarker.acSpecific, sizeof(kMarker.acSpecific)))
        {
            *puUnmatched += uType == kNone ? 1 : 0;
            continue;
        }
        kMarker.uRecord = spHeader[i].uObjectId;
        bool bTaken = kMarker.uRecord == GalacticSim::kNoMarker;
        for (unsigned int j = 0; j < i && !bTaken; ++j)
        {
            bTaken = spHeader[j].uObjectId == kMarker.uRecord;
        }
        if (bTaken)
        {
            ++*puDropped;
            continue;
        }
        kMarker.fX = spHeader[i].fX;
        kMarker.fY = spHeader[i].fY;
        sakGroups[kMarker.uKind][auGroups[kMarker.uKind]++] = kMarker;
    }
    UiMarker* const pInside = sakGroups[kInBase];
    const unsigned int uInside = auGroups[kInBase];
    if (uInside)
    {
        double dX = 0.0;
        double dY = 0.0;
        for (unsigned int i = 0; i < uInside; ++i)
        {
            dX += pInside[i].fX;
            dY += pInside[i].fY;
        }
        dX /= (double)uInside;
        dY /= (double)uInside;
        std::stable_sort(pInside, pInside + uInside, [=](const UiMarker& kA, const UiMarker& kB) {
            const double dAx = kA.fX - dX;
            const double dAy = kA.fY - dY;
            const double dBx = kB.fX - dX;
            const double dBy = kB.fY - dY;
            return dAx * dAx + dAy * dAy < dBx * dBx + dBy * dBy;
        });
    }
    const auto Append = [&](unsigned int uKind, unsigned int uCap) {
        for (unsigned int i = 0; i < auGroups[uKind] && m.uMarkers < uCap; ++i)
        {
            m.akMarkers[m.uMarkers++] = sakGroups[uKind][i];
        }
    };
    Append(kInBase, kBaseCap);
    Append(kSpecific, kBaseCap);
    Append(kOutBase, kBaseCap);
    Append(kDefender, m.uMarkers + kUnitCap);
    Append(kReinforcement, kMaxHeader);
    Append(kBunker, kMaxHeader);
    Append(kBuildPad, kMaxHeader);
    return true;
}

void EmptyPad(Pad& p, const UiMarker& kMarker, bool bFixed)
{
    memset(&p, 0, sizeof(p));
    p.pMarker = &kMarker;
    p.uObject = kNoObject;
    p.uType = kNone;
    p.bFixed = bFixed;
}

void BuildLayout(Model& m, const Structure* pStructures, unsigned int uStructures, const Company* pCompanies,
                 unsigned int uCompanies, unsigned int uBaseSlots)
{
    m.uBuilds = m.uUnits = m.uPosts = m.uStrong = 0;
    for (unsigned int i = 0; i < m.uMarkers; ++i)
    {
        const UiMarker& k = m.akMarkers[i];
        if (k.uKind == kInBase || k.uKind == kOutBase || k.uKind == kSpecific)
        {
            if (m.uBuilds < uBaseSlots && m.uBuilds < kMaxBuilds)
            {
                EmptyPad(m.akBuilds[m.uBuilds++], k, k.uKind == kSpecific);
            }
        }
        else if (k.uKind == kDefender)
        {
            if (m.uUnits < kMaxUnits)
            {
                EmptyPad(m.akUnits[m.uUnits++], k, false);
            }
        }
        else if (k.uKind == kReinforcement)
        {
            m.apPosts[m.uPosts++] = &k;
        }
        else
        {
            m.apStrong[m.uStrong++] = &k;
        }
    }
    for (unsigned int s = 0; s < uStructures; ++s)
    {
        const Structure& kS = pStructures[s];
        for (unsigned int i = 0; i < m.uBuilds; ++i)
        {
            Pad& p = m.akBuilds[i];
            if (!p.bFixed || p.uObject != kNoObject ||
                !MarkerAccepts(*p.pMarker, kS.acEvery[0] ? kS.acEvery : kS.acName))
            {
                continue;
            }
            p.uObject = kS.uId;
            p.uType = kS.uType;
            strcpy(p.acSpecificType, kS.acEvery);
            p.fShield = kS.acEvery[0] ? 0.0f : kS.fShield;
            p.bDim = !kS.acEvery[0];
            if (!kS.acEvery[0])
            {
                break;
            }
        }
        if (kS.acAdditional[0])
        {
            for (unsigned int i = 0; i < m.uBuilds; ++i)
            {
                Pad& p = m.akBuilds[i];
                if (!p.bFixed || p.uObject != kNoObject || !MarkerAccepts(*p.pMarker, kS.acAdditional))
                {
                    continue;
                }
                p.uObject = kS.uId;
                strcpy(p.acSpecificType, kS.acAdditional);
            }
        }
    }
    const auto Assigned = [&](unsigned int uId) {
        for (unsigned int i = 0; i < m.uBuilds; ++i)
        {
            if (m.akBuilds[i].uObject == uId && m.akBuilds[i].uType != kNone)
            {
                return true;
            }
        }
        return false;
    };
    for (unsigned int s = 0; s < uStructures; ++s)
    {
        const Structure& kS = pStructures[s];
        if (!kS.bRemembered || Assigned(kS.uId))
        {
            continue;
        }
        for (unsigned int i = 0; i < m.uBuilds; ++i)
        {
            Pad& p = m.akBuilds[i];
            if (!p.bFixed && p.uObject == kNoObject && p.pMarker->uRecord == kS.uRemembered)
            {
                p.uObject = kS.uId;
                p.uType = kS.uType;
                break;
            }
        }
    }
    for (unsigned int s = 0; s < uStructures; ++s)
    {
        const Structure& kS = pStructures[s];
        if (Assigned(kS.uId) || kS.acEvery[0])
        {
            continue;
        }
        char acBase[32];
        Fold(kS.acBase, acBase, sizeof(acBase));
        if (strcmp(acBase, "IN_BASE") != 0 && strcmp(acBase, "OUT_BASE") != 0)
        {
            continue;
        }
        const unsigned int uPreferred = strcmp(acBase, "OUT_BASE") == 0 ? kOutBase : kInBase;
        Pad* pChosen = 0;
        for (unsigned int i = 0; i < m.uBuilds && !pChosen; ++i)
        {
            Pad& p = m.akBuilds[i];
            pChosen = !p.bFixed && p.uObject == kNoObject && p.pMarker->uKind == uPreferred ? &p : 0;
        }
        for (unsigned int i = 0; i < m.uBuilds && !pChosen; ++i)
        {
            Pad& p = m.akBuilds[i];
            pChosen = !p.bFixed && p.uObject == kNoObject ? &p : 0;
        }
        if (pChosen)
        {
            pChosen->uObject = kS.uId;
            pChosen->uType = kS.uType;
        }
    }
    for (unsigned int c = 0; c < uCompanies; ++c)
    {
        if (!pCompanies[c].bRemembered)
        {
            continue;
        }
        for (unsigned int i = 0; i < m.uUnits; ++i)
        {
            Pad& p = m.akUnits[i];
            if (p.uObject == kNoObject && p.pMarker->uRecord == pCompanies[c].uRemembered)
            {
                p.uObject = pCompanies[c].uId;
                p.uType = pCompanies[c].uType;
                break;
            }
        }
    }
    for (unsigned int c = 0; c < uCompanies; ++c)
    {
        bool bPlaced = false;
        for (unsigned int i = 0; i < m.uUnits && !bPlaced; ++i)
        {
            bPlaced = m.akUnits[i].uObject == pCompanies[c].uId;
        }
        for (unsigned int i = 0; i < m.uUnits && !bPlaced; ++i)
        {
            Pad& p = m.akUnits[i];
            if (p.uObject == kNoObject)
            {
                p.uObject = pCompanies[c].uId;
                p.uType = pCompanies[c].uType;
                bPlaced = true;
            }
        }
    }
}

bool Remembered(unsigned int uPlanet, unsigned int uObject, unsigned int* puMarker)
{
    const GalacticSim::LayoutEntry* pEntries = 0;
    const unsigned int uEntries = GalacticSim::GroundLayout(uPlanet, &pEntries);
    for (unsigned int i = 0; i < uEntries; ++i)
    {
        if (pEntries[i].uObject == uObject)
        {
            *puMarker = pEntries[i].uMarker;
            return true;
        }
    }
    return false;
}

void Collect(unsigned int uPlanet, Structure* pStructures, unsigned int* puStructures, Company* pCompanies,
             unsigned int* puCompanies)
{
    *puStructures = *puCompanies = 0;
    const int iOwner = GalacticSim::Planet(uPlanet).iOwner;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!kObject.bAlive || kObject.uPlanet != uPlanet)
        {
            continue;
        }
        if (kObject.uKind == FocCampaign::kForceGroundStructure && *puStructures < kMaxStructures)
        {
            Structure& kS = pStructures[*puStructures];
            memset(&kS, 0, sizeof(kS));
            kS.uId = i;
            kS.uType = kObject.uType;
            kS.iOwner = kObject.iOwner;
            if (!Whole(FocDatabase::Name(kObject.uType), kS.acName, sizeof(kS.acName)) ||
                !Whole(FocDatabase::Get(kObject.uType, "Base_Position"), kS.acBase, sizeof(kS.acBase)) ||
                !Whole(FocDatabase::Get(kObject.uType, "Place_Other_Type_At_Every_Specific_Marker_Position"),
                       kS.acEvery, sizeof(kS.acEvery)) ||
                !Whole(FocDatabase::Get(kObject.uType, "Tactical_Additional_Structure_Type"), kS.acAdditional,
                       sizeof(kS.acAdditional)))
            {
                LOG(LogEaw, Inform, "focui map: structure %u %s has a type name longer than %u, refused", i,
                    FocDatabase::Name(kObject.uType), (unsigned int)sizeof(kS.acName) - 1);
                continue;
            }
            ++*puStructures;
            kS.fShield = FocDatabase::GetFloat(kObject.uType, "Base_Shield_Radius", 0.0f);
            kS.bRemembered = Remembered(uPlanet, i, &kS.uRemembered);
        }
        else if (kObject.uKind == FocCampaign::kForceGarrison && iOwner >= 0 && kObject.iOwner == iOwner &&
                 *puCompanies < kMaxCompanies)
        {
            Company& kC = pCompanies[(*puCompanies)++];
            kC.uId = i;
            kC.uType = kObject.uType;
            kC.uLanding = kObject.uLanding;
            kC.bRemembered = Remembered(uPlanet, i, &kC.uRemembered);
        }
    }
    std::sort(pCompanies, pCompanies + *puCompanies,
              [](const Company& kA, const Company& kB) { return kA.uLanding < kB.uLanding; });
}

unsigned int Defaults(unsigned int uPlanet, const Model& m, const Structure* pStructures, unsigned int uStructures,
                      const Company* pCompanies, unsigned int uCompanies, int iLocal, GalacticSim::LayoutEntry* pOut,
                      unsigned int uMax)
{
    unsigned int uCount = 0;
    const auto Gather = [&](const Pad* pPads, unsigned int uPads) {
        for (unsigned int i = 0; i < uPads; ++i)
        {
            const Pad& p = pPads[i];
            if (p.uObject == kNoObject || p.bFixed)
            {
                continue;
            }
            unsigned int uKnown = 0;
            if (Remembered(uPlanet, p.uObject, &uKnown) && uKnown == p.pMarker->uRecord)
            {
                continue;
            }
            bool bForeign = false;
            for (unsigned int s = 0; s < uStructures; ++s)
            {
                bForeign = bForeign || (pStructures[s].uId == p.uObject && pStructures[s].iOwner != iLocal);
            }
            if (!bForeign && uCount < uMax)
            {
                pOut[uCount].uObject = p.uObject;
                pOut[uCount].uMarker = p.pMarker->uRecord;
                ++uCount;
            }
        }
    };
    Gather(m.akBuilds, m.uBuilds);
    Gather(m.akUnits, m.uUnits);
    const auto Missing = [&](unsigned int uId, unsigned int uMarker) {
        for (unsigned int i = 0; i < m.uMarkers; ++i)
        {
            if (m.akMarkers[i].uRecord == uMarker)
            {
                return false;
            }
        }
        for (unsigned int i = 0; i < m.uBuilds; ++i)
        {
            if (m.akBuilds[i].uObject == uId)
            {
                return false;
            }
        }
        for (unsigned int i = 0; i < m.uUnits; ++i)
        {
            if (m.akUnits[i].uObject == uId)
            {
                return false;
            }
        }
        return true;
    };
    for (unsigned int s = 0; s < uStructures && uCount < uMax; ++s)
    {
        const Structure& kS = pStructures[s];
        if (kS.bRemembered && kS.iOwner == iLocal && Missing(kS.uId, kS.uRemembered))
        {
            pOut[uCount].uObject = kS.uId;
            pOut[uCount].uMarker = GalacticSim::kNoMarker;
            ++uCount;
        }
    }
    for (unsigned int c = 0; c < uCompanies && uCount < uMax; ++c)
    {
        const Company& kC = pCompanies[c];
        if (kC.bRemembered && Missing(kC.uId, kC.uRemembered))
        {
            pOut[uCount].uObject = kC.uId;
            pOut[uCount].uMarker = GalacticSim::kNoMarker;
            ++uCount;
        }
    }
    return uCount;
}

using GalacticMaterial::PrimVertex;
using FocUiStyle::Icon;
using FocUiStyle::Style;

const char kShellComponent[] = "map_shell";
const char kShellFallback[] = "planetary_mode.alo";
const char kOverlayComponent[] = "map_overlay_shell";
const char kOverlayFallback[] = "planetary_mode_overlay.alo";
const unsigned int kMaxMeshes = 160;
const unsigned int kMaxText = 64;
const unsigned int kTexts = 8;
const unsigned int kTray = 20;
const unsigned int kPips = 10;
const unsigned int kShields = 80;
const unsigned int kBuildComponents = 80;
const float kRefreshSeconds = 0.25f;
const float kFlashSeconds = 0.5f;
const unsigned int kMaxPulse = 8;
const unsigned int kGroupShift = 16;

enum Access
{
    kClosed,
    kViewOnly,
    kEdit
};

enum PadGroup
{
    kGroupBase,
    kGroupPost,
    kGroupStrong
};

struct Mesh
{
    char acName[48];
    PrimVertex* pGui;
    PrimVertex* pScreen;
    unsigned int uTriangles;
    RedTexture* pTexture;
    float afTint[4];
    bool bAdditive;
    bool bOpaque;
    float afScroll[2];
    float fArea;
};

struct Text
{
    int iWidget;
    Style kStyle;
    float afAt[2];
    wchar_t acText[kMaxText];
    unsigned int uLength;
    float afInk[3];
    bool bLabel;
    GalacticText::Label kLabel;
};

struct PadWidget
{
    int iWidget;
    char acName[16];
    unsigned int uGroup;
    float afSize[2];
    float afCentre[2];
    Icon kBlank;
    Icon akAlt[2];
    unsigned int uCrc;
    bool bFree;
    Icon akPulse[kMaxPulse];
    unsigned int uPulse;
    float fFps;
    Icon kDisabled;
    Icon kObject;
    FocDatabase::Object uShown;
    bool bBuilding;
    int iModel;
    bool bFixed;
    bool bDim;
    bool bPulse;
    unsigned int uFrame;
};

struct TrayEntry
{
    FocDatabase::Object uType;
    unsigned int uCount;
    unsigned int uUnit;
    unsigned int uFleet;
};

struct PlanetIcon
{
    int iWidget;
    bool bAnchored;
    float afOrigin[2];
    float fScale;
    char acName[96];
    Icon kIcon;
};

enum DragKind
{
    kDragNone,
    kDragBuild,
    kDragUnit,
    kDragTray
};

struct Button
{
    int iWidget;
    float afOrigin[2];
    Icon kArt;
    Icon kOver;
    Text kText;
};

struct TraySlot
{
    int iWidget;
    float afCentre[2];
    float afSize[2];
    Icon kIcon;
    FocDatabase::Object uShown;
    Icon kOver;
    Text kText;
};

const char* const kapcTexts[kTexts] = { "ground_forces_text", "drage_drop_text",     "unit_cap_text",
                                        "building_cap_text",  "unit_cap_number",     "building_cap_number",
                                        "Planet_name_text",   "Day_Counter_text" };
const char* const kapcTextKeys[kTexts] = { "TEXT_GROUND_FORCES", "TEXT_DRAG_AND_DROP", "TEXT_UNIT_CAP",
                                           "TEXT_BUILDING_CAP",  0,                    0,
                                           0,                    0 };

bool sbBuilt;
bool sbOpen;
unsigned int suPlanet;
unsigned int suAccess;
unsigned int suFirst;
unsigned int suEnd;
FocUiStyle::Art skArt;
Mesh saPlate[kMaxMeshes];
unsigned int suPlate;
Mesh saOverlay[kMaxMeshes];
unsigned int suOverlay;
bool sbPlateOpaque;
Text saTexts[kTexts];
Button skBack;
Button skZoom;
int siShell = -1;
int siOverlay = -1;
int siWindow = -1;
PadWidget saBuild[kBuildComponents];
unsigned int suBuild;
PadWidget saUnit[kMaxUnits];
unsigned int suUnit;
unsigned int sauBase[kBuildComponents];
unsigned int suBase;
unsigned int sauPost[kBuildComponents];
unsigned int suPost;
unsigned int sauStrong[kBuildComponents];
unsigned int suStrong;
PadWidget* sapDraw[kBuildComponents + kMaxUnits];
unsigned int suDraw;
float safWindow[2];
float sfWindowScale = 1.0f;
float safWindowColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
RedTexture* spPreview;
float safPreview[2];
RedTexture* spText;
bool sbTextDirty;
unsigned int suTextWidth;
unsigned int suTextHeight;
unsigned int suDrawWidth;
unsigned int suDrawHeight;
float sfClock;
float sfRefresh;
bool sbDefaultsPending;
bool sbMarkers;
unsigned int suUnmatched;
unsigned int suDropped;
Structure* spStructures;
Company* spCompanies;
unsigned int suStructures;
unsigned int suCompanies;
TraySlot saTray[kTray];
TrayEntry saTrayEntries[kTray];
unsigned int suTrayEntries;
bool sbTrayEnabled;
int saiPip[kPips];
Icon sakPip[2];
Icon skFlash;
float safPip[kPips][2];
bool sbClock;
unsigned int suPipLevel;
PlanetIcon skWeather;
PlanetIcon skBonus;
int saiShield[kShields];
float safShield[kShields][4];
Icon skShield;
unsigned int suShields;
unsigned int suDrag;
unsigned int suDragIndex;
bool sbDragMoving;
float safPress[2];
float safPointer[2];
float sfMinDrag = 4.0f;
bool sbRadar;
float safRadarRect[4];
float safRadarOrigin[2];
unsigned int suLitBuilds;
unsigned int suLitUnits;

void ToScreen(const float afGui[2], float afOut[2])
{
    const float s = FocUi::PanelScale();
    afOut[0] = (float)suDrawWidth * 0.5f + 0.5f * s + afGui[0] * s;
    afOut[1] = (float)suDrawHeight * 0.5f - 0.5f * s - afGui[1] * s;
}

unsigned int Localized(const char* pcKey, wchar_t* acOut, unsigned int uMax)
{
    unsigned int uLength = 0;
    const wchar_t* const pc = pcKey ? FocText::Find(pcKey, &uLength) : 0;
    uLength = pc ? (uLength < uMax - 1 ? uLength : uMax - 1) : 0;
    if (uLength)
    {
        memcpy(acOut, pc, uLength * sizeof(wchar_t));
    }
    acOut[uLength] = 0;
    return uLength;
}

void SetText(Text& t, const wchar_t* pcText)
{
    wchar_t acText[kMaxText];
    wcsncpy(acText, pcText, kMaxText - 1);
    acText[kMaxText - 1] = 0;
    if (wcscmp(acText, t.acText) == 0)
    {
        return;
    }
    wcscpy(t.acText, acText);
    t.uLength = (unsigned int)wcslen(t.acText);
    FocUi::SetText(t.iWidget, t.acText);
    sbTextDirty = true;
}

void LoadToken(const char* pcName, const char* pcTag, unsigned int uIndex, Icon* pOut)
{
    char acArt[96];
    pOut->bLoaded = false;
    if (FocUiStyle::ValueToken(pcName, pcTag, uIndex, acArt, sizeof(acArt)))
    {
        FocUiStyle::LoadArtIcon(skArt, acArt, pOut);
    }
}

unsigned int AccessOf(unsigned int uPlanet)
{
    if (uPlanet >= GalacticSim::Planets() || !GalacticMarkers::Discovered(uPlanet))
    {
        return kClosed;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bDestroyed || !FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true))
    {
        return kClosed;
    }
    if (GalacticSim::Local() < 0)
    {
        return kClosed;
    }
    if (kPlanet.iOwner == GalacticSim::Local())
    {
        return kEdit;
    }
    return GalacticFog::Know(uPlanet, GalacticSim::Local()).bGroundContents ? kViewOnly : kClosed;
}

const char* AccessName(unsigned int uAccess)
{
    return uAccess == kEdit ? "edit" : uAccess == kViewOnly ? "view_only" : "closed";
}

void FreeMeshes(Mesh* pMeshes, unsigned int* puMeshes)
{
    for (unsigned int i = 0; i < *puMeshes; ++i)
    {
        EawFree(pMeshes[i].pGui);
        EawFree(pMeshes[i].pScreen);
    }
    memset(pMeshes, 0, sizeof(Mesh) * kMaxMeshes);
    *puMeshes = 0;
}

bool LoadShell(const char* pcComponent, const char* pcFallback, FocAlo::Model* pModel, FocUi::MeshLayout** ppLayout,
               float** ppfBones)
{
    char acModel[96];
    FocNumbers::Trim(FocUiStyle::Value(pcComponent, "Model_Name"), acModel, sizeof(acModel));
    if (!acModel[0])
    {
        strcpy(acModel, pcFallback);
    }
    char acKey[192];
    if (!FocAlo::Resolve(acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, pModel))
    {
        LOG(LogEaw, Error, "focui map: %s model '%s' was not loaded", pcComponent, acModel);
        return false;
    }
    const unsigned int uLayouts = pModel->uMeshes ? pModel->uMeshes : 1;
    *ppLayout = (FocUi::MeshLayout*)EawAlloc(sizeof(FocUi::MeshLayout) * uLayouts);
    *ppfBones = (float*)EawAlloc(sizeof(float) * 2 * (pModel->uBones ? pModel->uBones : 1));
    if (*ppLayout)
    {
        memset(*ppLayout, 0, sizeof(FocUi::MeshLayout) * uLayouts);
    }
    if (!*ppLayout || !*ppfBones || !FocUi::Layout(*pModel, *ppLayout, *ppfBones))
    {
        LOG(LogEaw, Error, "focui map: the %u meshes of '%s' were not laid out", pModel->uMeshes, acModel);
        return false;
    }
    LOG(LogEaw, Inform, "focui map: %s (%s) meshes %u bones %u", pcComponent, acModel, pModel->uMeshes,
        pModel->uBones);
    return true;
}

void FreeShell(FocAlo::Model* pModel, FocUi::MeshLayout* pLayout, float* pfBones)
{
    for (unsigned int i = 0; pLayout && i < pModel->uMeshes; ++i)
    {
        EawFree(pLayout[i].pArt);
    }
    EawFree(pLayout);
    EawFree(pfBones);
    FocAlo::Free(pModel);
}

void TakeArt(const FocAlo::Model& kModel, FocUi::MeshLayout* pLayout, bool bAdditive, Mesh* pMeshes,
             unsigned int* puMeshes, float afMin[2], float afMax[2])
{
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        FocUi::MeshLayout& l = pLayout[i];
        if (_stricmp(acName, "map_window") == 0 || !l.bArt || !l.pArt || !l.pTexture || !l.uArtTriangles ||
            (l.bAdditive && !bAdditive))
        {
            continue;
        }
        if (*puMeshes >= kMaxMeshes)
        {
            LOG(LogEaw, Warning, "focui map: mesh %s dropped, more than %u art meshes", acName, kMaxMeshes);
            continue;
        }
        Mesh& m = pMeshes[*puMeshes];
        m.pScreen = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * l.uArtTriangles * 3);
        if (!m.pScreen)
        {
            LOG(LogEaw, Error, "focui map: out of memory for mesh %s", acName);
            continue;
        }
        ++*puMeshes;
        strncpy(m.acName, acName, sizeof(m.acName) - 1);
        m.pGui = l.pArt;
        l.pArt = 0;
        m.uTriangles = l.uArtTriangles;
        m.pTexture = l.pTexture;
        memcpy(m.afTint, l.afTint, sizeof(m.afTint));
        m.bAdditive = l.bAdditive;
        m.bOpaque = l.bOpaque;
        memcpy(m.afScroll, l.afScroll, sizeof(m.afScroll));
        m.fArea = l.afRect[2] * l.afRect[3];
        afMin[0] = fminf(afMin[0], l.afRect[0]);
        afMin[1] = fminf(afMin[1], l.afRect[1]);
        afMax[0] = fmaxf(afMax[0], l.afRect[0] + l.afRect[2]);
        afMax[1] = fmaxf(afMax[1], l.afRect[1] + l.afRect[3]);
    }
    std::stable_sort(pMeshes, pMeshes + *puMeshes, [](const Mesh& kA, const Mesh& kB) {
        if (kA.bAdditive != kB.bAdditive)
        {
            return !kA.bAdditive;
        }
        return kA.fArea > kB.fArea;
    });
}

int FindMesh(const FocAlo::Model& kModel, const char* pcName)
{
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        if (_stricmp(acName, pcName) == 0)
        {
            return (int)i;
        }
    }
    return -1;
}

int FindBone(const FocAlo::Model& kModel, const char* pcName)
{
    for (unsigned int b = 0; b < kModel.uBones; ++b)
    {
        char acName[48] = "";
        FocAlo::Copy(kModel.pBones[b].kName, acName, sizeof(acName));
        if (_stricmp(acName, pcName) == 0)
        {
            return (int)b;
        }
    }
    return -1;
}

void Anchor(const FocAlo::Model& kModel, const FocUi::MeshLayout* pLayout, const float* pfBones, const char* pcName,
            float afRect[4], float afOrigin[2])
{
    const int iMesh = FindMesh(kModel, pcName);
    const int iBone = FindBone(kModel, pcName);
    afOrigin[0] = afOrigin[1] = 0.0f;
    afRect[0] = afRect[1] = afRect[2] = afRect[3] = 0.0f;
    if (iBone >= 0)
    {
        afOrigin[0] = afRect[0] = pfBones[iBone * 2];
        afOrigin[1] = afRect[1] = pfBones[iBone * 2 + 1];
    }
    if (iMesh >= 0)
    {
        memcpy(afRect, pLayout[iMesh].afRect, sizeof(float) * 4);
        if (iBone < 0)
        {
            memcpy(afOrigin, pLayout[iMesh].afOrigin, sizeof(float) * 2);
        }
    }
}

int AddHidden(const char* pcName, unsigned int uKind, const float afRect[4], const float afOrigin[2])
{
    return FocUi::AddWidget(pcName, uKind, afRect, afOrigin, false, true);
}

void BuildButton(Button& k, const char* pcName, const char* pcLabel, const FocAlo::Model& kModel,
                 const FocUi::MeshLayout* pLayout, const float* pfBones, FocUi::Handler pfnHandler)
{
    float afRect[4];
    Anchor(kModel, pLayout, pfBones, pcName, afRect, k.afOrigin);
    LoadToken(pcName, "Icon_Texture_Name", 0, &k.kArt);
    if (!k.kArt.bLoaded)
    {
        LoadToken(pcName, "Blank_Texture_Name", 0, &k.kArt);
    }
    LoadToken(pcName, "Mouse_Over_Texture_Name", 0, &k.kOver);
    if (afRect[2] <= 0.0f && k.kArt.bLoaded)
    {
        afRect[0] = k.afOrigin[0] - k.kArt.afSize[0] * 0.5f;
        afRect[1] = k.afOrigin[1] - k.kArt.afSize[1] * 0.5f;
        afRect[2] = k.kArt.afSize[0];
        afRect[3] = k.kArt.afSize[1];
    }
    const float fScale = FocUiStyle::Number(pcName, "Scale", 1.0f);
    if (fScale > 0.0f && fScale != 1.0f)
    {
        afRect[0] += afRect[2] * (1.0f - fScale) * 0.5f;
        afRect[1] += afRect[3] * (1.0f - fScale) * 0.5f;
        afRect[2] *= fScale;
        afRect[3] *= fScale;
    }
    k.iWidget = AddHidden(pcName, FocUi::kButton, afRect, k.afOrigin);
    FocUi::SetHandler(k.iWidget, pfnHandler);
    k.kText.iWidget = k.iWidget;
    FocUiStyle::ReadStyle(pcName, false, &k.kText.kStyle);
    memcpy(k.kText.afAt, k.afOrigin, sizeof(k.kText.afAt));
    memcpy(k.kText.afInk, k.kText.kStyle.afColor, sizeof(k.kText.afInk));
    wchar_t acText[kMaxText] = L"";
    Localized(pcLabel, acText, kMaxText);
    SetText(k.kText, acText);
}

void OnClose(int iWidget, int iButton)
{
    if (iButton == 0)
    {
        LOG(LogEaw, Inform, "focui map: %s pressed", FocUi::At((unsigned int)iWidget).acName);
        FocUiMap::Close();
    }
}

void BuildText(unsigned int uWidth, unsigned int uHeight)
{
    delete spText;
    spText = 0;
    suTextWidth = uWidth;
    suTextHeight = uHeight;
    sbTextDirty = false;
    if (!GalacticText::Begin())
    {
        return;
    }
    const float s = FocUi::PanelScale();
    const unsigned int uText = GalacticText::TextHeight(uWidth, uHeight);
    for (unsigned int i = 0; i < kTexts + 1 + kTray; ++i)
    {
        Text& t = i < kTexts ? saTexts[i] : i == kTexts ? skBack.kText : saTray[i - kTexts - 1].kText;
        t.bLabel = t.iWidget >= 0 && FocUiStyle::AddTextAt(t.acText, t.uLength, t.kStyle, t.afInk, s, uText, &t.kLabel);
    }
    spText = GalacticText::End();
}

void DrawQuad(const GalacticMath::Matrix& kScreen, RedTexture* pTexture, const float afUv[4], float fX, float fY,
              float fW, float fH, unsigned int uColor)
{
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, pTexture, akQuad, 2);
}

void DrawIcon(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afGui[2])
{
    if (!kIcon.bLoaded || !skArt.pTexture)
    {
        return;
    }
    const float s = FocUi::PanelScale();
    float afAt[2];
    ToScreen(afGui, afAt);
    const float fW = kIcon.afSize[0] * s;
    const float fH = kIcon.afSize[1] * s;
    DrawQuad(kScreen, skArt.pTexture, kIcon.afUv, afAt[0] - fW * 0.5f, afAt[1] - fH * 0.5f, fW, fH, 0xFFFFFFFFu);
}

void QuietIcon(const char* pcName, Icon* pOut)
{
    pOut->bLoaded = false;
    if (pcName && pcName[0] && skArt.bAtlas && FocMtd::Find(skArt.kAtlas, pcName))
    {
        FocUiStyle::LoadArtIcon(skArt, pcName, pOut);
    }
}

void ObjectIcon(FocDatabase::Object uType, Icon* pOut)
{
    char acIcon[96] = "";
    if (uType != kNone)
    {
        FocNumbers::Trim(FocDatabase::Get(uType, "Icon_Name"), acIcon, sizeof(acIcon));
    }
    const char* const apcKeys[2] = { "Company_Units", "Squadron_Units" };
    for (unsigned int k = 0; k < 2 && uType != kNone && !acIcon[0]; ++k)
    {
        const char* const pcMember = FocDatabase::Get(uType, apcKeys[k]);
        char acMember[96] = "";
        if (pcMember)
        {
            FocNumbers::NextToken(pcMember, ", \t\r\n", acMember, sizeof(acMember));
        }
        const FocDatabase::Object uMember = acMember[0] ? FocDatabase::Find(FocDatabase::GameObjects, acMember) : kNone;
        if (uMember != kNone)
        {
            FocNumbers::Trim(FocDatabase::Get(uMember, "Icon_Name"), acIcon, sizeof(acIcon));
        }
    }
    QuietIcon(acIcon, pOut);
}

void DrawStretch(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afGui[2], float fGuiW,
                 float fGuiH, unsigned int uColor)
{
    if (!kIcon.bLoaded || !skArt.pTexture)
    {
        return;
    }
    const float s = FocUi::PanelScale();
    float afAt[2];
    ToScreen(afGui, afAt);
    const float fW = fGuiW * s;
    const float fH = fGuiH * s;
    DrawQuad(kScreen, skArt.pTexture, kIcon.afUv, afAt[0] - fW * 0.5f, afAt[1] - fH * 0.5f, fW, fH, uColor);
}

void DrawFit(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afGui[2], const float afBox[2],
             float fAlpha)
{
    if (!kIcon.bLoaded || kIcon.afSize[0] <= 0.0f || kIcon.afSize[1] <= 0.0f)
    {
        return;
    }
    const float fFit = fminf(afBox[0] / kIcon.afSize[0], afBox[1] / kIcon.afSize[1]);
    DrawStretch(kScreen, kIcon, afGui, kIcon.afSize[0] * fFit, kIcon.afSize[1] * fFit,
                GalacticMaterial::Color(1.0f, 1.0f, 1.0f, fAlpha));
}

void DrawLabel(const GalacticMath::Matrix& kScreen, const Text& t)
{
    if (!t.bLabel || !spText || t.iWidget < 0 || !FocUi::At((unsigned int)t.iWidget).bVisible)
    {
        return;
    }
    const float s = FocUi::PanelScale();
    const float fAtlas = (float)GalacticText::kAtlasSize;
    const float fW = (float)t.kLabel.uWidth * t.kStyle.fScale;
    const float fH = (float)t.kLabel.uHeight * t.kStyle.fScale;
    float afAt[2];
    ToScreen(t.afAt, afAt);
    float fX = afAt[0] + t.kStyle.afOffset[0] * s;
    const float fY = afAt[1] - t.kStyle.afOffset[1] * s - fH * 0.5f;
    fX -= t.kStyle.iAlign == 1 ? 0.0f : t.kStyle.iAlign == 2 ? fW : fW * 0.5f;
    const float afUv[4] = { t.kLabel.uX / fAtlas, t.kLabel.uY / fAtlas, (t.kLabel.uX + t.kLabel.uWidth) / fAtlas,
                            (t.kLabel.uY + t.kLabel.uHeight) / fAtlas };
    DrawQuad(kScreen, spText, afUv, fX, fY, fW, fH, GalacticMaterial::Color(1.0f, 1.0f, 1.0f, t.kStyle.afColor[3]));
    FocUiStyle::DrawShine(kScreen, spText, t.kLabel, floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH,
                          t.kStyle.afColor[3]);
}

void DrawMesh(const GalacticMath::Matrix& kScreen, const Mesh& m, bool bOpaque)
{
    const float fHalf = RedRenderer::pcHalfPixel();
    const float s = FocUi::PanelScale();
    const float afZero[2] = { 0.0f, 0.0f };
    float afAt[2];
    ToScreen(afZero, afAt);
    const float afShift[2] = { m.afScroll[0] * sfClock, m.afScroll[1] * sfClock };
    const float afOff[2] = { afShift[0] - floorf(afShift[0]), afShift[1] - floorf(afShift[1]) };
    const bool bScroll = m.afScroll[0] != 0.0f || m.afScroll[1] != 0.0f;
    for (unsigned int v = 0; v < m.uTriangles * 3; ++v)
    {
        m.pScreen[v] = m.pGui[v];
        m.pScreen[v].afPos[0] = afAt[0] + m.pGui[v].afPos[0] * s - fHalf;
        m.pScreen[v].afPos[1] = afAt[1] - m.pGui[v].afPos[1] * s - fHalf;
        m.pScreen[v].afPos[2] = 0.0f;
        m.pScreen[v].afUv[0] += afOff[0];
        m.pScreen[v].afUv[1] += afOff[1];
    }
    GalacticMaterial::DrawPrims(m.bAdditive, false, GalacticMaterial::PrimLinear, kScreen, m.pTexture, m.pScreen,
                                m.uTriangles, bOpaque, bScroll);
}

void LoadPreview(unsigned int uPlanet)
{
    char acMap[160];
    FocNumbers::Trim(FocDatabase::Get(GalacticSim::Planet(uPlanet).uType, "Land_Tactical_Map"), acMap,
                     sizeof(acMap));
    char* const pcDot = strrchr(acMap, '.');
    if (pcDot && !strpbrk(pcDot, "/\\"))
    {
        *pcDot = 0;
    }
    char acName[192];
    _snprintf(acName, sizeof(acName), "Data\\Art\\Textures\\%s.tga", acMap);
    acName[sizeof(acName) - 1] = 0;
    spPreview = acMap[0] ? GalacticMaterial::LoadTexture(acName) : 0;
    const char* pcUsed = acName;
    if (!spPreview)
    {
        pcUsed = "Data\\Art\\Textures\\maptemp.tga";
        spPreview = GalacticMaterial::LoadTexture(pcUsed);
    }
    safPreview[0] = spPreview ? (float)spPreview->GetWidth() : 0.0f;
    safPreview[1] = spPreview ? (float)spPreview->GetHeight() : 0.0f;
    const float afRect[4] = { safWindow[0] - safPreview[0] * sfWindowScale * 0.5f,
                              safWindow[1] - safPreview[1] * sfWindowScale * 0.5f, safPreview[0] * sfWindowScale,
                              safPreview[1] * sfWindowScale };
    FocUi::SetGuiRect(siWindow, afRect, safWindow);
    FocUi::SetVisible(siWindow, spPreview != 0);
    LOG(LogEaw, Inform, "focui map: preview %s %s (%gx%g) at %g %g scale %g", pcUsed, spPreview ? "loaded" : "missing",
        safPreview[0], safPreview[1], safWindow[0], safWindow[1], sfWindowScale);
}

void PlacePad(PadWidget& p, const UiMarker& kMarker, float fW, float fH, bool bEnabled)
{
    p.afCentre[0] = safWindow[0] + (kMarker.fX - 0.5f) * safPreview[0] * sfWindowScale;
    p.afCentre[1] = safWindow[1] + (kMarker.fY - 0.5f) * safPreview[1] * sfWindowScale;
    const float afRect[4] = { p.afCentre[0] - fW * 0.5f, p.afCentre[1] - fH * 0.5f, fW, fH };
    FocUi::SetGuiRect(p.iWidget, afRect, p.afCentre);
    FocUi::SetVisible(p.iWidget, true);
    FocUi::SetEnabled(p.iWidget, bEnabled);
}

void TakePad(PadWidget& p, const Pad& d, bool bBuilding, int iModel)
{
    p.bFree = d.uObject == kNoObject;
    p.bBuilding = bBuilding;
    p.iModel = iModel;
    p.bFixed = d.bFixed;
    p.bDim = d.bDim;
    if (p.uShown != d.uType)
    {
        p.uShown = d.uType;
        ObjectIcon(d.uType, &p.kObject);
    }
    PlacePad(p, *d.pMarker, p.afSize[0], p.afSize[1], suAccess == kEdit && !d.bFixed);
}

void FillPads()
{
    for (unsigned int i = 0; i < suBuild; ++i)
    {
        FocUi::SetVisible(saBuild[i].iWidget, false);
        saBuild[i].bFree = false;
        saBuild[i].iModel = -1;
    }
    for (unsigned int i = 0; i < suUnit; ++i)
    {
        FocUi::SetVisible(saUnit[i].iWidget, false);
        saUnit[i].bFree = false;
        saUnit[i].iModel = -1;
    }
    suShields = 0;
    for (unsigned int i = 0; i < kShields; ++i)
    {
        FocUi::SetVisible(saiShield[i], false);
    }
    if (!sbMarkers || !spPreview)
    {
        return;
    }
    const Model& m = *spModel;
    for (unsigned int i = 0; i < suBase && i < m.uBuilds; ++i)
    {
        PadWidget& p = saBuild[sauBase[i]];
        const Pad& d = m.akBuilds[i];
        if (d.bFixed && d.uObject == kNoObject)
        {
            continue;
        }
        TakePad(p, d, true, (int)i);
        if (i < kShields && d.uObject != kNoObject && d.fShield > 0.0f && skShield.bLoaded && m.afExtent[0] > 0.0f &&
            m.afExtent[1] > 0.0f)
        {
            const float fW = 2.0f * d.fShield / m.afExtent[0] * safPreview[0] * sfWindowScale;
            const float fH = 2.0f * d.fShield / m.afExtent[1] * safPreview[1] * sfWindowScale;
            const float afRect[4] = { p.afCentre[0] - fW * 0.5f, p.afCentre[1] - fH * 0.5f, fW, fH };
            FocUi::SetGuiRect(saiShield[i], afRect, p.afCentre);
            memcpy(safShield[i], afRect, sizeof(afRect));
            FocUi::SetVisible(saiShield[i], true);
            ++suShields;
        }
    }
    for (unsigned int i = 0; i < suUnit && i < m.uUnits; ++i)
    {
        TakePad(saUnit[i], m.akUnits[i], false, (int)i);
    }
    for (unsigned int i = 0; i < suPost && i < m.uPosts; ++i)
    {
        PadWidget& p = saBuild[sauPost[i]];
        if (p.akAlt[0].bLoaded)
        {
            PlacePad(p, *m.apPosts[i], p.akAlt[0].afSize[0], p.akAlt[0].afSize[1], false);
        }
    }
    for (unsigned int i = 0; i < suStrong && i < m.uStrong; ++i)
    {
        PadWidget& p = saBuild[sauStrong[i]];
        const unsigned int uWhich = m.apStrong[i]->uKind == kBunker ? 0 : 1;
        if (p.akAlt[uWhich].bLoaded)
        {
            p.bFree = uWhich == 1;
            PlacePad(p, *m.apStrong[i], p.akAlt[uWhich].afSize[0], p.akAlt[uWhich].afSize[1], false);
        }
    }
}

void Restore()
{
    for (unsigned int i = suFirst; i < suEnd; ++i)
    {
        FocUi::SetVisible((int)i, false);
    }
    FocUi::ClearLayer();
}

void RefreshTray()
{
    suTrayEntries = 0;
    const int iLocal = GalacticSim::Local();
    sbTrayEnabled = suAccess == kEdit && GalacticSim::Planet(suPlanet).iOwner == iLocal &&
                    GalacticFleets::Landed(suPlanet) < GalacticFleets::GroundCapacity();
    for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(f);
        if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.iOwner != iLocal || kFleet.uPlanet != suPlanet ||
            kFleet.uSlot >= GalacticFleets::kSlots)
        {
            continue;
        }
        for (unsigned int u = GalacticFleets::First(f); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& k = GalacticSim::ObjectAt(u);
            if (!k.bAlive || k.uCarries == kNone || k.uCarries == k.uType)
            {
                continue;
            }
            unsigned int e = 0;
            while (e < suTrayEntries && saTrayEntries[e].uType != k.uCarries)
            {
                ++e;
            }
            if (e < suTrayEntries)
            {
                ++saTrayEntries[e].uCount;
            }
            else if (suTrayEntries < kTray)
            {
                const TrayEntry kEntry = { k.uCarries, 1, u, f };
                saTrayEntries[suTrayEntries++] = kEntry;
            }
        }
    }
    for (unsigned int i = 0; i < kTray; ++i)
    {
        TraySlot& t = saTray[i];
        if (t.iWidget < 0)
        {
            continue;
        }
        const bool bShow = i < suTrayEntries;
        FocUi::SetVisible(t.iWidget, bShow);
        FocUi::SetEnabled(t.iWidget, bShow && sbTrayEnabled);
        wchar_t acCount[16] = L"";
        if (bShow)
        {
            if (t.uShown != saTrayEntries[i].uType)
            {
                t.uShown = saTrayEntries[i].uType;
                ObjectIcon(t.uShown, &t.kIcon);
            }
            if (saTrayEntries[i].uCount > 1)
            {
                _snwprintf(acCount, 16, L"x%u", saTrayEntries[i].uCount);
                acCount[15] = 0;
            }
        }
        SetText(t.kText, acCount);
    }
}

void RefreshPips()
{
    suPipLevel = GalacticEconomy::PipLevel();
    const bool bShow = sbClock && sakPip[0].bLoaded && sakPip[1].bLoaded && GalacticSim::Running();
    for (unsigned int i = 0; i < kPips; ++i)
    {
        FocUi::SetVisible(saiPip[i], bShow);
        FocUi::SetSelected(saiPip[i], bShow && i <= suPipLevel);
    }
}

void RefreshIcon(PlanetIcon& k, const char* pcTag)
{
    char acName[96];
    FocNumbers::Trim(FocDatabase::Get(GalacticSim::Planet(suPlanet).uType, pcTag), acName, sizeof(acName));
    if (strcmp(acName, k.acName) != 0)
    {
        strcpy(k.acName, acName);
        QuietIcon(acName, &k.kIcon);
    }
    const bool bShow = k.bAnchored && k.kIcon.bLoaded;
    if (bShow)
    {
        const float fW = k.kIcon.afSize[0] * k.fScale;
        const float fH = k.kIcon.afSize[1] * k.fScale;
        const float afRect[4] = { k.afOrigin[0], k.afOrigin[1] - fH, fW, fH };
        FocUi::SetGuiRect(k.iWidget, afRect, k.afOrigin);
    }
    FocUi::SetVisible(k.iWidget, bShow);
}

void UpdatePads()
{
    suLitBuilds = suLitUnits = 0;
    const bool bMoving = sbDragMoving && (suDrag == kDragBuild || suDrag == kDragUnit);
    const bool bTrayHeld = sbDragMoving && suDrag == kDragTray && !GalacticClock::Paused();
    for (unsigned int i = 0; i < suDraw; ++i)
    {
        PadWidget& p = *sapDraw[i];
        if (p.iModel < 0 || p.iWidget < 0 || !FocUi::At((unsigned int)p.iWidget).bVisible)
        {
            p.bPulse = false;
            continue;
        }
        const bool bDragged = bMoving && (suDrag == kDragBuild) == p.bBuilding;
        const bool bPulse = p.bFree && !p.bFixed && (bDragged || (bTrayHeld && !p.bBuilding));
        p.uFrame = p.fFps > 0.0f ? (unsigned int)((double)sfClock * (double)p.fFps) : 0u;
        p.bPulse = bPulse && p.uPulse > 0;
        if (p.bPulse)
        {
            ++(p.bBuilding ? suLitBuilds : suLitUnits);
        }
        const bool bDisabled = suAccess != kEdit || p.bFixed || (bMoving && !bDragged) || (bTrayHeld && p.bBuilding);
        FocUi::SetEnabled(p.iWidget, !bDisabled);
    }
}

void Refresh(const char* pcWhy)
{
    const unsigned int uAccess = AccessOf(suPlanet);
    if (GalacticConflicts::LocalQueued() || uAccess == kClosed)
    {
        LOG(LogEaw, Inform, "focui map: %s closes the map (%s)", pcWhy, uAccess == kClosed ? "access closed" : "battle");
        FocUiMap::Close();
        return;
    }
    suAccess = uAccess;
    if (suDrag != kDragNone)
    {
        return;
    }
    Collect(suPlanet, spStructures, &suStructures, spCompanies, &suCompanies);
    BuildLayout(*spModel, spStructures, suStructures, spCompanies, suCompanies, suBase);
    FillPads();
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(suPlanet);
    wchar_t acText[kMaxText];
    _snwprintf(acText, kMaxText, L"%u/%u", GalacticFleets::Landed(suPlanet), GalacticFleets::GroundCapacity());
    acText[kMaxText - 1] = 0;
    SetText(saTexts[4], acText);
    const int iSlots = kPlanet.bDestroyed
                           ? 0
                           : (int)JsMath::Trunc((double)FocDatabase::GetFloat(kPlanet.uType, "Special_Structures_Land",
                                                                              3.0f));
    _snwprintf(acText, kMaxText, L"%u/%d", suStructures, iSlots);
    acText[kMaxText - 1] = 0;
    SetText(saTexts[5], acText);
    wchar_t acName[GalacticMarkers::kMaxPlanetName];
    GalacticMarkers::PlanetName(GalacticSim::Start().akPlanets[suPlanet], acName);
    for (wchar_t* pc = acName; *pc; ++pc)
    {
        *pc = (wchar_t)towupper(*pc);
    }
    SetText(saTexts[6], acName);
    float afInk[3] = { saTexts[6].kStyle.afColor[0], saTexts[6].kStyle.afColor[1], saTexts[6].kStyle.afColor[2] };
    GalacticMarkers::OwnerColor(GalacticSim::Start(), suPlanet, afInk);
    if (memcmp(afInk, saTexts[6].afInk, sizeof(afInk)) != 0)
    {
        memcpy(saTexts[6].afInk, afInk, sizeof(afInk));
        sbTextDirty = true;
    }
    wchar_t acCycles[kMaxText];
    Localized("TEXT_CYCLES", acCycles, kMaxText);
    _snwprintf(acText, kMaxText, L"%ls: %u", acCycles, GalacticEconomy::Cycle());
    acText[kMaxText - 1] = 0;
    SetText(saTexts[7], acText);
    RefreshTray();
    RefreshPips();
    RefreshIcon(skWeather, "Encyclopedia_Weather_Icon");
    RefreshIcon(skBonus, "Planet_Ability_Icon");
    UpdatePads();
}

void SendDefaults()
{
    GalacticSim::LayoutEntry akEntries[kMaxBuilds + kMaxUnits];
    const unsigned int uEntries = Defaults(suPlanet, *spModel, spStructures, suStructures, spCompanies, suCompanies,
                                           GalacticSim::Local(), akEntries, kMaxBuilds + kMaxUnits);
    if (!uEntries)
    {
        sbDefaultsPending = false;
        LOG(LogEaw, Inform, "focui map: default placement for %s has no change", GalacticSim::PlanetName(suPlanet));
        return;
    }
    sbDefaultsPending = !GalacticSim::PushLayout(GalacticSim::Local(), suPlanet, akEntries, uEntries);
    LOG(LogEaw, Inform, "focui map: default placement for %s sends %u entries (%s, %s)",
        GalacticSim::PlanetName(suPlanet), uEntries, AccessName(suAccess), sbDefaultsPending ? "held" : "sent");
}

PadWidget* PadOf(bool bBuilding, unsigned int uIndex)
{
    if (bBuilding)
    {
        return uIndex < suBase && uIndex < spModel->uBuilds ? &saBuild[sauBase[uIndex]] : 0;
    }
    return uIndex < suUnit && uIndex < spModel->uUnits ? &saUnit[uIndex] : 0;
}

const char* PadName(bool bBuilding, unsigned int uIndex)
{
    const PadWidget* const p = PadOf(bBuilding, uIndex);
    return p ? p->acName : "-";
}

const Pad* ModelPad(bool bBuilding, unsigned int uIndex)
{
    if (bBuilding)
    {
        return uIndex < spModel->uBuilds ? &spModel->akBuilds[uIndex] : 0;
    }
    return uIndex < spModel->uUnits ? &spModel->akUnits[uIndex] : 0;
}

bool Inside(int iWidget, float fX, float fY)
{
    if (iWidget < 0 || !FocUi::At((unsigned int)iWidget).bVisible)
    {
        return false;
    }
    const int* const r = FocUi::At((unsigned int)iWidget).aiRect;
    return fX >= (float)r[0] && fY >= (float)r[1] && fX < (float)(r[0] + r[2]) && fY < (float)(r[1] + r[3]);
}

bool HitPad(float fX, float fY, bool* pbBuilding, unsigned int* puIndex)
{
    for (unsigned int i = suDraw; i-- > 0;)
    {
        const PadWidget& p = *sapDraw[i];
        if (p.iModel >= 0 && Inside(p.iWidget, fX, fY))
        {
            *pbBuilding = p.bBuilding;
            *puIndex = (unsigned int)p.iModel;
            return true;
        }
    }
    return false;
}

int HitTray(float fX, float fY)
{
    for (unsigned int i = 0; i < kTray && i < suTrayEntries; ++i)
    {
        if (Inside(saTray[i].iWidget, fX, fY))
        {
            return (int)i;
        }
    }
    return -1;
}

int StructureOwner(unsigned int uObject)
{
    for (unsigned int s = 0; s < suStructures; ++s)
    {
        if (spStructures[s].uId == uObject)
        {
            return spStructures[s].iOwner;
        }
    }
    return GalacticSim::Local();
}

const char* DragName()
{
    static char sacName[32];
    if (suDrag == kDragTray)
    {
        _snprintf(sacName, sizeof(sacName), "land_fleet_%02u", suDragIndex);
    }
    else
    {
        const PadWidget* const p = PadOf(suDrag == kDragBuild, suDragIndex);
        _snprintf(sacName, sizeof(sacName), "%s", p ? p->acName : "-");
    }
    sacName[sizeof(sacName) - 1] = 0;
    return sacName;
}

void EndDrag(const char* pcWhy)
{
    if (suDrag == kDragNone)
    {
        return;
    }
    if (pcWhy)
    {
        LOG(LogEaw, Inform, "focui map: drag of %s %s", DragName(), pcWhy);
    }
    suDrag = kDragNone;
    sbDragMoving = false;
    UpdatePads();
}

void StartDrag(float fX, float fY)
{
    EndDrag("cancelled by a new press");
    bool bBuilding = false;
    unsigned int uIndex = 0;
    const int iTray = HitTray(fX, fY);
    const bool bPad = iTray < 0 && HitPad(fX, fY, &bBuilding, &uIndex);
    if (iTray < 0 && !bPad)
    {
        return;
    }
    if (suAccess != kEdit)
    {
        LOG(LogEaw, Inform, "focui map: press on %s refused (%s)",
            iTray >= 0 ? "the tray" : PadName(bBuilding, uIndex), AccessName(suAccess));
        return;
    }
    if (iTray >= 0)
    {
        if (!FocUi::At((unsigned int)saTray[iTray].iWidget).bEnabled)
        {
            LOG(LogEaw, Inform, "focui map: tray slot %d is disabled (landed %u of %u)", iTray,
                GalacticFleets::Landed(suPlanet), GalacticFleets::GroundCapacity());
            return;
        }
        suDrag = kDragTray;
        suDragIndex = (unsigned int)iTray;
    }
    else
    {
        const Pad* const d = ModelPad(bBuilding, uIndex);
        if (!d || d->uObject == kNoObject || d->bFixed ||
            (bBuilding && StructureOwner(d->uObject) != GalacticSim::Local()))
        {
            LOG(LogEaw, Inform, "focui map: press on %s picks nothing up", PadName(bBuilding, uIndex));
            return;
        }
        suDrag = bBuilding ? kDragBuild : kDragUnit;
        suDragIndex = uIndex;
    }
    sbDragMoving = false;
    safPress[0] = safPointer[0] = fX;
    safPress[1] = safPointer[1] = fY;
    LOG(LogEaw, Inform, "focui map: press on %s holds a drag", DragName());
}

void MovePad(bool bBuilding, unsigned int uFrom, unsigned int uTo)
{
    const Pad* const pFrom = ModelPad(bBuilding, uFrom);
    const Pad* const pTo = ModelPad(bBuilding, uTo);
    if (!pFrom || !pTo || uFrom == uTo || pFrom->uObject == kNoObject || pFrom->bFixed || pTo->bFixed)
    {
        LOG(LogEaw, Inform, "focui map: move of %s onto %s has no change", DragName(),
            PadName(bBuilding, uTo));
        return;
    }
    if (bBuilding && pTo->uObject != kNoObject && StructureOwner(pTo->uObject) != GalacticSim::Local())
    {
        LOG(LogEaw, Inform, "focui map: move onto %s refused, its structure is not the local player's",
            PadName(bBuilding, uTo));
        return;
    }
    GalacticSim::LayoutEntry akEntries[2];
    unsigned int uEntries = 0;
    akEntries[uEntries].uObject = pFrom->uObject;
    akEntries[uEntries++].uMarker = pTo->pMarker->uRecord;
    if (pTo->uObject != kNoObject)
    {
        akEntries[uEntries].uObject = pTo->uObject;
        akEntries[uEntries++].uMarker = pFrom->pMarker->uRecord;
    }
    const bool bSent = GalacticSim::PushLayout(GalacticSim::Local(), suPlanet, akEntries, uEntries);
    LOG(LogEaw, Inform, "focui map: move %s (object %u marker %u) onto %s (object %d marker %u) sends %u entries (%s)",
        DragName(), pFrom->uObject, pFrom->pMarker->uRecord, PadName(bBuilding, uTo),
        pTo->uObject == kNoObject ? -1 : (int)pTo->uObject, pTo->pMarker->uRecord, uEntries,
        bSent ? "sent" : "refused by the queue");
}

const char* TrayRefusal(const TrayEntry& kEntry, const Pad& kPad, unsigned int* puOccupant)
{
    const int iLocal = GalacticSim::Local();
    *puOccupant = kNoObject;
    if (suAccess != kEdit)
    {
        return "view only";
    }
    if (GalacticClock::Paused())
    {
        return "paused";
    }
    if (AccessOf(suPlanet) == kClosed)
    {
        return "surface closed";
    }
    if (kPad.bFixed)
    {
        return "fixed pad";
    }
    if (kEntry.uUnit >= GalacticSim::Objects() || !GalacticSim::ObjectAt(kEntry.uUnit).bAlive ||
        GalacticFleets::FleetOf(kEntry.uUnit) != (int)kEntry.uFleet)
    {
        return "no unit";
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(kEntry.uFleet);
    if (!kFleet.bAlive || kFleet.iOwner != iLocal || kFleet.bOnLeg || kFleet.uPlanet != suPlanet)
    {
        return "not in orbit";
    }
    const GalacticSim::SimObject& kUnit = GalacticSim::ObjectAt(kEntry.uUnit);
    if (kUnit.uCarries == kNone || kUnit.uCarries == kUnit.uType || !GalacticFleets::CanLand(kEntry.uFleet, suPlanet))
    {
        return "not a transport";
    }
    if (GalacticSim::Planet(suPlanet).iOwner != iLocal)
    {
        return "not the planet owner";
    }
    if (kPad.uObject != kNoObject)
    {
        const GalacticSim::SimObject& kOld = GalacticSim::ObjectAt(kPad.uObject);
        if (!kOld.bAlive || kOld.uKind != FocCampaign::kForceGarrison || kOld.iOwner != iLocal ||
            kOld.uPlanet != suPlanet || kOld.uFleet != GalacticFleets::kNoFleet)
        {
            return "occupant missing";
        }
        char acTransport[96] = "";
        const char* const pcTransport = FocDatabase::Get(kOld.uType, "Company_Transport_Unit");
        if (pcTransport)
        {
            FocNumbers::NextToken(pcTransport, ", \t\r\n", acTransport, sizeof(acTransport));
        }
        if (!acTransport[0] || FocDatabase::Find(FocDatabase::GameObjects, acTransport) == kNone)
        {
            return "not a transport";
        }
        for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
        {
            const GalacticFleets::Fleet& k = GalacticFleets::At(f);
            if (k.bAlive && !k.bOnLeg && k.uPlanet == suPlanet && k.uMembers && GalacticFleets::Enemies(iLocal, k.iOwner))
            {
                return "blockaded";
            }
        }
        *puOccupant = kPad.uObject;
    }
    const int iBase = GalacticSim::Planet(suPlanet).iBaseOwner;
    int iGround = iBase;
    unsigned int uFirst = 0xFFFFFFFFu;
    for (unsigned int i = 0; iBase < 0 && i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt(i);
        if (i != *puOccupant && k.bAlive && k.uKind == FocCampaign::kForceGarrison && k.uPlanet == suPlanet &&
            k.uFleet == GalacticFleets::kNoFleet && k.uLanding < uFirst)
        {
            uFirst = k.uLanding;
            iGround = k.iOwner;
        }
    }
    if (iGround >= 0 && (unsigned int)iGround < GalacticSim::Players() &&
        !GalacticTypes::Allied(GalacticSim::Player((unsigned int)iLocal).uFaction,
                               GalacticSim::Player((unsigned int)iGround).uFaction))
    {
        return "alliance blocked";
    }
    const unsigned int uOnSurface = GalacticFleets::Landed(suPlanet) - (*puOccupant != kNoObject ? 1u : 0u);
    if (GalacticFleets::GroundCapacity() <= uOnSurface)
    {
        return "no capacity";
    }
    const GalacticSim::LayoutEntry* pLayout = 0;
    const unsigned int uLayout = GalacticSim::GroundLayout(suPlanet, &pLayout);
    for (unsigned int i = 0; i < uLayout; ++i)
    {
        if (pLayout[i].uMarker == kPad.pMarker->uRecord && pLayout[i].uObject != *puOccupant)
        {
            return "marker taken";
        }
    }
    if (GalacticSim::CommandRoom() < (*puOccupant != kNoObject ? 3u : 2u))
    {
        return "the command queue is full";
    }
    return 0;
}

void PushMapCommand(unsigned int uKind, int iArg0, int iArg1, int iArg2, const char* pcWhat)
{
    GalacticSim::Command kCommand = {};
    kCommand.uKind = uKind;
    kCommand.aiArg[0] = iArg0;
    kCommand.aiArg[1] = iArg1;
    kCommand.aiArg[2] = iArg2;
    kCommand.aiArg[3] = GalacticSim::Local();
    const bool bSent = GalacticSim::Push(kCommand);
    LOG(LogEaw, Inform, "focui map: tray drop %s %d %d %d (%s)", pcWhat, iArg0, iArg1, iArg2,
        bSent ? "sent" : "refused by the queue");
}

void TrayDrop(unsigned int uSlot, unsigned int uPad)
{
    const Pad* const pPad = ModelPad(false, uPad);
    if (uSlot >= suTrayEntries || !pPad)
    {
        LOG(LogEaw, Inform, "focui map: tray drop refused (no unit)");
        return;
    }
    const TrayEntry& kEntry = saTrayEntries[uSlot];
    unsigned int uOccupant = kNoObject;
    const char* const pcRefused = TrayRefusal(kEntry, *pPad, &uOccupant);
    if (pcRefused)
    {
        LOG(LogEaw, Inform, "focui map: tray drop of %s onto %s refused (%s)", FocDatabase::Name(kEntry.uType),
            PadName(false, uPad), pcRefused);
        return;
    }
    LOG(LogEaw, Inform, "focui map: tray drop of object %u %s onto %s (marker %u), occupant %d",
        kEntry.uUnit, FocDatabase::Name(kEntry.uType), PadName(false, uPad), pPad->pMarker->uRecord,
        uOccupant == kNoObject ? -1 : (int)uOccupant);
    if (uOccupant != kNoObject)
    {
        PushMapCommand(GalacticSim::kCmdEmbark, (int)uOccupant, -1, 0, "launch occupant");
    }
    PushMapCommand(GalacticSim::kCmdLandUnit, (int)kEntry.uUnit, (int)suPlanet, (int)kEntry.uUnit, "land unit");
    const GalacticSim::LayoutEntry kEntryMarker = { kEntry.uUnit, pPad->pMarker->uRecord };
    const bool bSent = GalacticSim::PushLayout(GalacticSim::Local(), suPlanet, &kEntryMarker, 1);
    LOG(LogEaw, Inform, "focui map: tray drop marker %u for object %u (%s)", kEntryMarker.uMarker, kEntryMarker.uObject,
        bSent ? "sent" : "refused by the queue");
}

void Drop(float fX, float fY)
{
    bool bBuilding = false;
    unsigned int uIndex = 0;
    const bool bTarget = HitPad(fX, fY, &bBuilding, &uIndex);
    if (!sbDragMoving)
    {
        EndDrag("released before it moved");
        return;
    }
    if ((suDrag == kDragBuild || suDrag == kDragUnit) && bTarget && bBuilding == (suDrag == kDragBuild))
    {
        MovePad(bBuilding, suDragIndex, uIndex);
    }
    else if (suDrag == kDragTray && bTarget && !bBuilding)
    {
        TrayDrop(suDragIndex, uIndex);
    }
    else
    {
        LOG(LogEaw, Inform, "focui map: drop of %s on %s: nothing to do", DragName(),
            bTarget ? PadName(bBuilding, uIndex) : "no pad");
    }
    EndDrag("ended");
}

void OfferHover(float fX, float fY)
{
    const int iTray = HitTray(fX, fY);
    if (iTray >= 0)
    {
        FocUiCard::Offer(FocUiCard::kMap, (2u << kGroupShift) | (unsigned int)iTray, saTrayEntries[iTray].uType);
        return;
    }
    bool bBuilding = false;
    unsigned int uIndex = 0;
    if (HitPad(fX, fY, &bBuilding, &uIndex))
    {
        const Pad* const d = ModelPad(bBuilding, uIndex);
        FocDatabase::Object uType = d ? d->uType : kNone;
        if (d && d->acSpecificType[0])
        {
            uType = FocDatabase::Find(FocDatabase::GameObjects, d->acSpecificType);
        }
        if (d && d->uObject != kNoObject && uType != kNone)
        {
            FocUiCard::Offer(FocUiCard::kMap, ((bBuilding ? 0u : 1u) << kGroupShift) | uIndex, uType);
        }
        return;
    }
    if (Inside(skWeather.iWidget, fX, fY))
    {
        FocUiCard::Offer(FocUiCard::kMap, (3u << kGroupShift) | suPlanet, kNone);
    }
    else if (Inside(skBonus.iWidget, fX, fY))
    {
        FocUiCard::Offer(FocUiCard::kMap, (4u << kGroupShift) | suPlanet, kNone);
    }
}

void DrawGhost(const GalacticMath::Matrix& kScreen)
{
    if (!sbDragMoving || suDrag == kDragNone || !skArt.pTexture)
    {
        return;
    }
    const Icon* pIcon = 0;
    const Icon* pFrame = 0;
    const float* pfSize = 0;
    if (suDrag == kDragTray)
    {
        pIcon = &saTray[suDragIndex].kIcon;
        pFrame = &saTray[suDragIndex].kOver;
        pfSize = saTray[suDragIndex].afSize;
    }
    else if (const PadWidget* const p = PadOf(suDrag == kDragBuild, suDragIndex))
    {
        pIcon = &p->kObject;
        pfSize = p->afSize;
    }
    if (!pIcon || !pIcon->bLoaded || pIcon->afSize[0] <= 0.0f || pIcon->afSize[1] <= 0.0f)
    {
        return;
    }
    const float s = FocUi::PanelScale();
    const float fFit = fminf(pfSize[0] / pIcon->afSize[0], pfSize[1] / pIcon->afSize[1]);
    const float fW = pIcon->afSize[0] * fFit * s;
    const float fH = pIcon->afSize[1] * fFit * s;
    DrawQuad(kScreen, skArt.pTexture, pIcon->afUv, safPointer[0] - fW * 0.5f, safPointer[1] - fH * 0.5f, fW, fH,
             0xFFFFFFFFu);
    if (pFrame && pFrame->bLoaded)
    {
        DrawQuad(kScreen, skArt.pTexture, pFrame->afUv, safPointer[0] - pfSize[0] * s * 0.5f,
                 safPointer[1] - pfSize[1] * s * 0.5f, pfSize[0] * s, pfSize[1] * s, 0xFFFFFFFFu);
    }
}

void LogPose(const char* pcWhen)
{
    float afTarget[3];
    float fPitch = 0.0f;
    float fPull = 0.0f;
    GalacticCamera::GetPose(afTarget, &fPitch, &fPull);
    LOG(LogEaw, Inform, "focui map: camera pose %s: target %.4f %.4f %.4f pitch %.4f pullback %.4f", pcWhen,
        afTarget[0], afTarget[1], afTarget[2], fPitch, fPull);
}
}

void FocUiMap::Build()
{
    Release();
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    spCrcs = (TypeCrc*)EawAlloc(sizeof(TypeCrc) * (uTypes ? uTypes : 1));
    spHeader = (FocTed::Marker*)EawAlloc(sizeof(FocTed::Marker) * kMaxHeader);
    spModel = (Model*)EawAlloc(sizeof(Model));
    if (!spCrcs || !spHeader || !spModel)
    {
        LOG(LogEaw, Error, "focui map: out of memory for the marker types (%u)", uTypes);
        Release();
        return;
    }
    memset(spModel, 0, sizeof(Model));
    for (unsigned int i = 0; i < uTypes; ++i)
    {
        const FocDatabase::Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        spCrcs[suCrcs].uCrc = TypeNameCrc(FocDatabase::Name(uType));
        spCrcs[suCrcs].uType = uType;
        ++suCrcs;
    }
    std::stable_sort(spCrcs, spCrcs + suCrcs, CompareCrc);
    spStructures = (Structure*)EawAlloc(sizeof(Structure) * kMaxStructures);
    spCompanies = (Company*)EawAlloc(sizeof(Company) * kMaxCompanies);
    if (!spStructures || !spCompanies)
    {
        LOG(LogEaw, Error, "focui map: out of memory for the planet rosters");
        Release();
        return;
    }
    FocAlo::Model kShell;
    FocAlo::Model kOverlay;
    memset(&kShell, 0, sizeof(kShell));
    memset(&kOverlay, 0, sizeof(kOverlay));
    FocUi::MeshLayout* pShell = 0;
    FocUi::MeshLayout* pOverlay = 0;
    float* pfShell = 0;
    float* pfOverlay = 0;
    if (!LoadShell(kShellComponent, kShellFallback, &kShell, &pShell, &pfShell) ||
        !LoadShell(kOverlayComponent, kOverlayFallback, &kOverlay, &pOverlay, &pfOverlay))
    {
        FreeShell(&kShell, pShell, pfShell);
        FreeShell(&kOverlay, pOverlay, pfOverlay);
        Release();
        return;
    }
    FocUiStyle::LoadArt(&skArt);
    float afMin[2] = { 1e30f, 1e30f };
    float afMax[2] = { -1e30f, -1e30f };
    TakeArt(kShell, pShell, false, saPlate, &suPlate, afMin, afMax);
    float afOverMin[2] = { 1e30f, 1e30f };
    float afOverMax[2] = { -1e30f, -1e30f };
    TakeArt(kOverlay, pOverlay, true, saOverlay, &suOverlay, afOverMin, afOverMax);
    sbPlateOpaque = suPlate > 0 && saPlate[0].bOpaque;
    unsigned int uPads = 0;
    for (unsigned int i = 0; i < kBuildComponents + kMaxUnits; ++i)
    {
        const bool bBuild = i < kBuildComponents;
        char acName[16];
        _snprintf(acName, sizeof(acName), bBuild ? "build_pad%02u" : "unit_pad%02u", bBuild ? i : i - kBuildComponents);
        uPads += GalacticMarkers::Component(acName) != FocDatabase::kNone && FindMesh(kShell, acName) >= 0 ? 1 : 0;
    }
    FocUi::Reserve(5 + kTexts + kTray + kPips + 2 + uPads + kShields);
    suFirst = FocUi::Count();
    float afBounds[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (afMin[0] <= afMax[0])
    {
        afBounds[0] = floorf(afMin[0]);
        afBounds[1] = floorf(afMin[1]);
        afBounds[2] = ceilf(afMax[0]) - afBounds[0];
        afBounds[3] = ceilf(afMax[1]) - afBounds[1];
    }
    const float afCentre[2] = { afBounds[0] + afBounds[2] * 0.5f, afBounds[1] + afBounds[3] * 0.5f };
    siShell = AddHidden(kShellComponent, FocUi::kPanel, afBounds, afCentre);
    float afOverBounds[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (afOverMin[0] <= afOverMax[0])
    {
        afOverBounds[0] = floorf(afOverMin[0]);
        afOverBounds[1] = floorf(afOverMin[1]);
        afOverBounds[2] = ceilf(afOverMax[0]) - afOverBounds[0];
        afOverBounds[3] = ceilf(afOverMax[1]) - afOverBounds[1];
    }
    siOverlay = AddHidden(kOverlayComponent, FocUi::kPanel, afOverBounds, afCentre);
    float afRect[4];
    float afAt[2];
    Anchor(kShell, pShell, pfShell, "map_window", afRect, safWindow);
    sfWindowScale = FocUiStyle::Number("map_window", "Scale", 1.0f);
    float afColor[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
    FocUiStyle::Floats("map_window", "Color", afColor, 4);
    for (int c = 0; c < 4; ++c)
    {
        safWindowColor[c] = afColor[c] / 255.0f;
    }
    siWindow = AddHidden("map_window", FocUi::kIcon, afRect, safWindow);
    BuildButton(skBack, "back_button", "TEXT_BACK_BUTTON", kShell, pShell, pfShell, OnClose);
    BuildButton(skZoom, "b_zoom_adv_map", 0, kShell, pShell, pfShell, OnClose);
    Anchor(kShell, pShell, pfShell, "radar_galactic_adv_map", safRadarRect, safRadarOrigin);
    sbRadar = FindMesh(kShell, "radar_galactic_adv_map") >= 0;
    LOG(LogEaw, Inform, "focui map: radar_galactic_adv_map %s, rect %g %g %g %g origin %g %g", sbRadar ? "found" : "absent",
        safRadarRect[0], safRadarRect[1], safRadarRect[2], safRadarRect[3], safRadarOrigin[0], safRadarOrigin[1]);
    for (unsigned int i = 0; i < kTexts; ++i)
    {
        Text& t = saTexts[i];
        Anchor(kShell, pShell, pfShell, kapcTexts[i], afRect, t.afAt);
        t.iWidget = AddHidden(kapcTexts[i], FocUi::kText, afRect, t.afAt);
        FocUiStyle::ReadStyle(kapcTexts[i], false, &t.kStyle);
        memcpy(t.afInk, t.kStyle.afColor, sizeof(t.afInk));
        wchar_t acText[kMaxText] = L"";
        Localized(kapcTextKeys[i], acText, kMaxText);
        SetText(t, acText);
    }
    for (unsigned int i = 0; i < kTray; ++i)
    {
        char acName[16];
        _snprintf(acName, sizeof(acName), "land_fleet_%02u", i);
        TraySlot& t = saTray[i];
        memset(&t, 0, sizeof(t));
        t.uShown = kNone;
        Anchor(kShell, pShell, pfShell, acName, afRect, afAt);
        t.iWidget = AddHidden(acName, FocUi::kButton, afRect, afAt);
        t.afCentre[0] = afRect[0] + afRect[2] * 0.5f;
        t.afCentre[1] = afRect[1] + afRect[3] * 0.5f;
        t.afSize[0] = afRect[2];
        t.afSize[1] = afRect[3];
        LoadToken(acName, "Mouse_Over_Texture_Name", 0, &t.kOver);
        t.kText.iWidget = t.iWidget;
        FocUiStyle::ReadStyle(acName, false, &t.kText.kStyle);
        memcpy(t.kText.afAt, t.afCentre, sizeof(t.kText.afAt));
        memcpy(t.kText.afInk, t.kText.kStyle.afColor, sizeof(t.kText.afInk));
    }
    float afClock[2];
    Anchor(kShell, pShell, pfShell, "day_clock", afRect, afClock);
    sbClock = FindBone(kShell, "day_clock") >= 0 || FindMesh(kShell, "day_clock") >= 0;
    LoadToken("balance_pip", "Icon_Alternate_Texture_Name", 0, &sakPip[0]);
    LoadToken("balance_pip", "Icon_Alternate_Texture_Name", 1, &sakPip[1]);
    char acFlash[96];
    LoadToken("balance_pip",
              FocUiStyle::ValueToken("balance_pip", "Flash_Texture_Name", 0, acFlash, sizeof(acFlash))
                  ? "Flash_Texture_Name"
                  : "Selected_Texture_Name",
              0, &skFlash);
    float afGap[2] = { 6.0f, 0.0f };
    if (!FocUiStyle::Floats("balance_pip", "Offset", afGap, 2))
    {
        afGap[0] = 6.0f;
        afGap[1] = 0.0f;
    }
    float afPipAt[2] = { 0.0f, 0.0f };
    FocUiStyle::Floats("balance_pip", "Icon_Offset", afPipAt, 2);
    for (unsigned int i = 0; i < kPips; ++i)
    {
        char acName[16];
        _snprintf(acName, sizeof(acName), "map_pip%02u", i);
        safPip[i][0] = floorf(afClock[0]) + 0.5f + (float)i * afGap[0] + afPipAt[0];
        safPip[i][1] = floorf(afClock[1]) + 0.5f + (float)i * afGap[1] + afPipAt[1];
        const float fW = sakPip[0].bLoaded ? sakPip[0].afSize[0] : 0.0f;
        const float fH = sakPip[0].bLoaded ? sakPip[0].afSize[1] : 0.0f;
        const float afPip[4] = { safPip[i][0] - fW * 0.5f, safPip[i][1] - fH * 0.5f, fW, fH };
        saiPip[i] = AddHidden(acName, FocUi::kPip, afPip, safPip[i]);
    }
    PlanetIcon* const apIcons[2] = { &skWeather, &skBonus };
    const char* const apcIcons[2] = { "weather", "planet_bonus" };
    for (unsigned int i = 0; i < 2; ++i)
    {
        PlanetIcon& k = *apIcons[i];
        memset(&k, 0, sizeof(k));
        Anchor(kShell, pShell, pfShell, apcIcons[i], afRect, k.afOrigin);
        k.bAnchored = FindBone(kShell, apcIcons[i]) >= 0 || FindMesh(kShell, apcIcons[i]) >= 0;
        k.fScale = FocUiStyle::Number(apcIcons[i], "Scale", 1.0f);
        k.iWidget = AddHidden(apcIcons[i], FocUi::kIcon, afRect, k.afOrigin);
    }
    QuietIcon("shield_range.tga", &skShield);
    sfMinDrag = FocDatabase::GetFloat(FocDatabase::TheConstants(), "MinimumDragDistance", 4.0f);
    suBuild = suUnit = suBase = suPost = suStrong = 0;
    for (unsigned int i = 0; i < kBuildComponents + kMaxUnits; ++i)
    {
        const bool bBuild = i < kBuildComponents;
        char acName[16];
        _snprintf(acName, sizeof(acName), bBuild ? "build_pad%02u" : "unit_pad%02u", bBuild ? i : i - kBuildComponents);
        const int iMesh = FindMesh(kShell, acName);
        if (GalacticMarkers::Component(acName) == FocDatabase::kNone || iMesh < 0)
        {
            continue;
        }
        PadWidget& p = bBuild ? saBuild[suBuild] : saUnit[suUnit];
        memset(&p, 0, sizeof(p));
        strcpy(p.acName, acName);
        p.afSize[0] = pShell[iMesh].afRect[2];
        p.afSize[1] = pShell[iMesh].afRect[3];
        p.iWidget = AddHidden(acName, FocUi::kButton, pShell[iMesh].afRect, pShell[iMesh].afOrigin);
        p.uCrc = (unsigned int)crc32(0L, (const Bytef*)acName, (uInt)strlen(acName));
        char acGroup[32];
        FocNumbers::Trim(FocUiStyle::Value(acName, "Group"), acGroup, sizeof(acGroup));
        p.uGroup = !bBuild                                    ? kGroupBase
                   : _stricmp(acGroup, "reinforce_pad") == 0    ? kGroupPost
                   : _stricmp(acGroup, "bunker_build_pad") == 0 ? kGroupStrong
                                                                : kGroupBase;
        LoadToken(acName, "Blank_Texture_Name", 0, &p.kBlank);
        p.iModel = -1;
        p.uShown = kNone;
        if (p.uGroup == kGroupBase)
        {
            for (unsigned int f = 0; f < kMaxPulse; ++f)
            {
                char acFrame[96];
                if (!FocUiStyle::ValueToken(acName, "Icon_Alternate_Texture_Name", f, acFrame, sizeof(acFrame)))
                {
                    break;
                }
                FocUiStyle::LoadArtIcon(skArt, acFrame, &p.akPulse[p.uPulse]);
                p.uPulse += p.akPulse[p.uPulse].bLoaded ? 1 : 0;
            }
            p.fFps = FocUiStyle::Number(acName, "Anim_FPS", 0.0f);
            LoadToken(acName, "Disabled_Texture_Name", 0, &p.kDisabled);
        }
        if (p.uGroup == kGroupPost)
        {
            LoadToken(acName, "Icon_Texture_Name", 0, &p.akAlt[0]);
        }
        else if (p.uGroup == kGroupStrong)
        {
            LoadToken(acName, "Icon_Alternate_Texture_Name", 0, &p.akAlt[0]);
            LoadToken(acName, "Icon_Alternate_Texture_Name", 1, &p.akAlt[1]);
        }
        if (bBuild)
        {
            unsigned int* const puList = p.uGroup == kGroupPost ? sauPost : p.uGroup == kGroupStrong ? sauStrong : sauBase;
            unsigned int* const puCount = p.uGroup == kGroupPost ? &suPost : p.uGroup == kGroupStrong ? &suStrong : &suBase;
            puList[(*puCount)++] = suBuild++;
        }
        else
        {
            ++suUnit;
        }
    }
    for (unsigned int i = 0; i < kShields; ++i)
    {
        char acName[24];
        _snprintf(acName, sizeof(acName), "shield_range%02u", i);
        const float afZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        saiShield[i] = AddHidden(acName, FocUi::kIcon, afZero, afZero);
    }
    suEnd = FocUi::Count();
    suDraw = 0;
    for (unsigned int i = 0; i < suBuild; ++i)
    {
        sapDraw[suDraw++] = &saBuild[i];
    }
    for (unsigned int i = 0; i < suUnit; ++i)
    {
        sapDraw[suDraw++] = &saUnit[i];
    }
    std::stable_sort(sapDraw, sapDraw + suDraw,
                     [](const PadWidget* pA, const PadWidget* pB) { return pA->uCrc < pB->uCrc; });
    FreeShell(&kShell, pShell, pfShell);
    FreeShell(&kOverlay, pOverlay, pfOverlay);
    suDrawWidth = RedRenderer::m_d3dpp.BackBufferWidth;
    suDrawHeight = RedRenderer::m_d3dpp.BackBufferHeight;
    FocUi::Place(suDrawWidth, suDrawHeight);
    sbBuilt = true;
    sbOpen = false;
    sbTextDirty = true;
    LOG(LogEaw, Inform,
        "focui map: built widgets %u..%u, plate meshes %u (%s), overlay meshes %u, build pads %u (base %u, posts %u, "
        "strongpoints %u), unit pads %u, map_window %g %g scale %g, marker types %u",
        suFirst, suEnd, suPlate, sbPlateOpaque ? "opaque" : "blended", suOverlay, suBuild, suBase, suPost, suStrong,
        suUnit, safWindow[0], safWindow[1], sfWindowScale, suCrcs);
    LOG(LogEaw, Inform,
        "focui map: day_clock %s at %g %g, pips %s %s flash %s, weather %s, planet_bonus %s, shield_range.tga %s, "
        "pulse frames %u at %g fps, MinimumDragDistance %g",
        sbClock ? "bone" : "missing", afClock[0], afClock[1], sakPip[0].bLoaded ? "red" : "-",
        sakPip[1].bLoaded ? "blue" : "-", skFlash.bLoaded ? "yes" : "no", skWeather.bAnchored ? "anchored" : "missing",
        skBonus.bAnchored ? "anchored" : "missing", skShield.bLoaded ? "in the atlas" : "missing",
        suBuild ? saBuild[0].uPulse : 0u, suBuild ? saBuild[0].fFps : 0.0f, sfMinDrag);
}

void FocUiMap::Release()
{
    sbBuilt = false;
    sbRadar = false;
    sbOpen = false;
    sbDefaultsPending = false;
    suDrag = kDragNone;
    sbDragMoving = false;
    suTrayEntries = 0;
    suShields = 0;
    delete spText;
    spText = 0;
    FreeMeshes(saPlate, &suPlate);
    FreeMeshes(saOverlay, &suOverlay);
    FocUiStyle::FreeArt(&skArt);
    EawFree(spStructures);
    EawFree(spCompanies);
    spStructures = 0;
    spCompanies = 0;
    spPreview = 0;
    suBuild = suUnit = suBase = suPost = suStrong = suDraw = 0;
    suFirst = suEnd = 0;
    siShell = siOverlay = siWindow = -1;
    EawFree(spCrcs);
    EawFree(spHeader);
    EawFree(spModel);
    spCrcs = 0;
    spHeader = 0;
    spModel = 0;
    suCrcs = 0;
}

bool FocUiMap::Open(unsigned int uPlanet)
{
    const char* pcRefused = 0;
    if (!sbBuilt)
    {
        pcRefused = "the map shell is not built";
    }
    else if (sbOpen)
    {
        pcRefused = "already open";
    }
    else if (GalacticCamera::GetState() != GalacticCamera::StateFocused || GalacticCamera::Focus() != (int)uPlanet)
    {
        pcRefused = "no focused planet";
    }
    else if (GalacticConflicts::LocalQueued())
    {
        pcRefused = "battle";
    }
    else if (FocUiSlice::IsOpen() || FocUiLog::IsOpen() || FocUiLog::PlanetInfoOpen() || FocDialog::OpenCount() != 0)
    {
        pcRefused = "another panel is open";
    }
    const unsigned int uAccess = pcRefused ? kClosed : AccessOf(uPlanet);
    if (!pcRefused && uAccess == kClosed)
    {
        pcRefused = "access closed";
    }
    if (!pcRefused && !GalacticCamera::ZoomIn((int)uPlanet, GalacticSim::Start().akPlanets[uPlanet].afPos, 0.0f))
    {
        pcRefused = "the camera is already advanced";
    }
    if (pcRefused)
    {
        LOG(LogEaw, Inform, "focui map: open %s refused: %s",
            uPlanet < GalacticSim::Planets() ? GalacticSim::PlanetName(uPlanet) : "-", pcRefused);
        return false;
    }
    LogPose("on open");
    sbOpen = true;
    suPlanet = uPlanet;
    suAccess = uAccess;
    sfRefresh = 0.0f;
    FocUi::SetLayer(suFirst, suEnd);
    FocUi::SetVisible(siShell, true);
    FocUi::SetVisible(siOverlay, true);
    FocUi::SetVisible(skBack.iWidget, true);
    FocUi::SetVisible(skZoom.iWidget, true);
    for (unsigned int i = 0; i < kTexts; ++i)
    {
        FocUi::SetVisible(saTexts[i].iWidget, true);
    }
    LoadPreview(uPlanet);
    char acMap[160];
    FocNumbers::Trim(FocDatabase::Get(GalacticSim::Planet(uPlanet).uType, "Land_Tactical_Map"), acMap,
                     sizeof(acMap));
    sbMarkers = ReadMarkers(acMap, *spModel, &suUnmatched, &suDropped);
    Refresh("open");
    if (!sbOpen)
    {
        return false;
    }
    LOG(LogEaw, Inform,
        "focui map: open %s (%s), map %s markers %u (unmatched %u, dropped %u), build pads %u, unit pads %u, "
        "posts %u, strongpoints %u, structures %u, companies %u",
        GalacticSim::PlanetName(uPlanet), AccessName(suAccess), acMap[0] ? acMap : "-", spModel->uMarkers,
        suUnmatched, suDropped, spModel->uBuilds, spModel->uUnits, spModel->uPosts, spModel->uStrong, suStructures, suCompanies);
    for (unsigned int i = 0; i < spModel->uBuilds; ++i)
    {
        const Pad& d = spModel->akBuilds[i];
        if (d.uObject != kNoObject)
        {
            LOG(LogEaw, Inform, "focui map: build pad %u marker %u at %g %g holds object %u %s%s", i,
                d.pMarker->uRecord, d.pMarker->fX, d.pMarker->fY, d.uObject,
                d.uType != kNone ? FocDatabase::Name(d.uType) : "-", d.bFixed ? " fixed" : "");
        }
    }
    for (unsigned int i = 0; i < spModel->uUnits; ++i)
    {
        const Pad& d = spModel->akUnits[i];
        if (d.uObject != kNoObject)
        {
            LOG(LogEaw, Inform, "focui map: unit pad %u marker %u at %g %g holds object %u %s", i,
                d.pMarker->uRecord, d.pMarker->fX, d.pMarker->fY, d.uObject, FocDatabase::Name(d.uType));
        }
    }
    SendDefaults();
    return true;
}

void FocUiMap::Close()
{
    if (!sbOpen)
    {
        return;
    }
    EndDrag("cancelled by the close");
    sbOpen = false;
    sbDefaultsPending = false;
    if (GalacticCamera::Advanced())
    {
        GalacticCamera::ZoomOut();
    }
    Restore();
    LOG(LogEaw, Inform, "focui map: closed %s", GalacticSim::PlanetName(suPlanet));
    LogPose("on close");
}

bool FocUiMap::RadarAnchor(float afRect[4], float afOrigin[2])
{
    memcpy(afRect, safRadarRect, sizeof(safRadarRect));
    memcpy(afOrigin, safRadarOrigin, sizeof(safRadarOrigin));
    return sbRadar;
}

bool FocUiMap::IsOpen()
{
    return sbOpen;
}

void FocUiMap::Update(float fSeconds)
{
    if (!sbOpen)
    {
        return;
    }
    if (!GalacticCamera::Advanced() || GalacticCamera::Focus() != (int)suPlanet)
    {
        LOG(LogEaw, Inform, "focui map: the camera left the advanced view");
        Close();
        return;
    }
    const float fStep = fSeconds > 0.0f ? fSeconds : 0.0f;
    sfClock += fStep;
    sfRefresh += fStep;
    if (sfRefresh >= kRefreshSeconds)
    {
        sfRefresh = fmodf(sfRefresh, kRefreshSeconds);
        Refresh("refresh");
        if (!sbOpen)
        {
            return;
        }
    }
    if (sbDefaultsPending)
    {
        SendDefaults();
    }
    UpdatePads();
}

void FocUiMap::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbOpen)
    {
        return;
    }
    suDrawWidth = uWidth;
    suDrawHeight = uHeight;
    if (sbTextDirty || uWidth != suTextWidth || uHeight != suTextHeight)
    {
        BuildText(uWidth, uHeight);
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    const float afFull[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    if (sbPlateOpaque)
    {
        DrawQuad(kScreen, GalacticMaterial::White(), afFull, 0.0f, 0.0f, (float)uWidth, (float)uHeight,
                 GalacticMaterial::Color(0.0f, 0.0f, 0.0f, 1.0f));
    }
    for (unsigned int i = 0; i < suPlate; ++i)
    {
        DrawMesh(kScreen, saPlate[i], saPlate[i].bOpaque);
    }
    if (spPreview && siWindow >= 0)
    {
        const FocUi::Widget& w = FocUi::At((unsigned int)siWindow);
        DrawQuad(kScreen, spPreview, afFull, (float)w.aiRect[0], (float)w.aiRect[1], (float)w.aiRect[2],
                 (float)w.aiRect[3],
                 GalacticMaterial::Color(safWindowColor[0], safWindowColor[1], safWindowColor[2], safWindowColor[3]));
    }
    for (unsigned int i = 0; i < suOverlay; ++i)
    {
        DrawMesh(kScreen, saOverlay[i], false);
    }
    for (unsigned int i = 0; i < suDraw; ++i)
    {
        const PadWidget& p = *sapDraw[i];
        if (p.iWidget < 0 || !FocUi::At((unsigned int)p.iWidget).bVisible)
        {
            continue;
        }
        if (p.uGroup == kGroupPost)
        {
            DrawIcon(kScreen, p.akAlt[0], p.afCentre);
        }
        else if (p.uGroup == kGroupStrong)
        {
            DrawIcon(kScreen, p.akAlt[p.bFree ? 1 : 0], p.afCentre);
        }
        else
        {
            const bool bLifted = sbDragMoving && (suDrag == kDragBuild || suDrag == kDragUnit) &&
                                 (suDrag == kDragBuild) == p.bBuilding && p.iModel == (int)suDragIndex;
            if (p.bPulse)
            {
                DrawIcon(kScreen, p.akPulse[p.uFrame % p.uPulse], p.afCentre);
            }
            else if (p.bFree || bLifted)
            {
                DrawIcon(kScreen, p.kBlank, p.afCentre);
            }
            else if (p.bFixed)
            {
                DrawIcon(kScreen, p.kDisabled, p.afCentre);
            }
            if (!p.bFree && !bLifted)
            {
                DrawFit(kScreen, p.kObject, p.afCentre, p.afSize, p.bDim ? 192.0f / 255.0f : 1.0f);
            }
        }
    }
    for (unsigned int i = 0; i < kShields; ++i)
    {
        if (saiShield[i] >= 0 && FocUi::At((unsigned int)saiShield[i]).bVisible)
        {
            const float afAt[2] = { safShield[i][0] + safShield[i][2] * 0.5f, safShield[i][1] + safShield[i][3] * 0.5f };
            DrawStretch(kScreen, skShield, afAt, safShield[i][2], safShield[i][3], 0xFFFFFFFFu);
        }
    }
    for (unsigned int i = 0; i < kTray; ++i)
    {
        const TraySlot& t = saTray[i];
        if (t.iWidget < 0 || !FocUi::At((unsigned int)t.iWidget).bVisible)
        {
            continue;
        }
        const bool bLifted = sbDragMoving && suDrag == kDragTray && suDragIndex == i && saTrayEntries[i].uCount <= 1;
        if (!bLifted)
        {
            DrawFit(kScreen, t.kIcon, t.afCentre, t.afSize, 1.0f);
        }
        if (FocUi::Hovered() == t.iWidget && sbTrayEnabled && !sbDragMoving)
        {
            DrawStretch(kScreen, t.kOver, t.afCentre, t.afSize[0], t.afSize[1], 0xFFFFFFFFu);
        }
    }
    if (saiPip[0] >= 0 && FocUi::At((unsigned int)saiPip[0]).bVisible)
    {
        const bool bFlash = !GalacticClock::UserPaused();
        const float fAlpha = 1.0f - fmodf(sfClock, kFlashSeconds) / kFlashSeconds;
        for (unsigned int i = 0; i < kPips; ++i)
        {
            DrawIcon(kScreen, sakPip[i <= suPipLevel ? 1 : 0], safPip[i]);
            if (i == suPipLevel && bFlash && skFlash.bLoaded)
            {
                DrawStretch(kScreen, skFlash, safPip[i], skFlash.afSize[0], skFlash.afSize[1],
                            GalacticMaterial::Color(fAlpha, fAlpha, fAlpha, fAlpha));
            }
        }
    }
    const PlanetIcon* const apIcons[2] = { &skWeather, &skBonus };
    for (unsigned int i = 0; i < 2; ++i)
    {
        const PlanetIcon& k = *apIcons[i];
        if (k.iWidget >= 0 && FocUi::At((unsigned int)k.iWidget).bVisible)
        {
            const float fW = k.kIcon.afSize[0] * k.fScale;
            const float fH = k.kIcon.afSize[1] * k.fScale;
            const float afAt[2] = { k.afOrigin[0] + fW * 0.5f, k.afOrigin[1] - fH * 0.5f };
            DrawStretch(kScreen, k.kIcon, afAt, fW, fH, 0xFFFFFFFFu);
        }
    }
    DrawIcon(kScreen, FocUi::Hovered() == skBack.iWidget && skBack.kOver.bLoaded ? skBack.kOver : skBack.kArt,
             skBack.afOrigin);
    DrawIcon(kScreen, FocUi::Hovered() == skZoom.iWidget && skZoom.kOver.bLoaded ? skZoom.kOver : skZoom.kArt,
             skZoom.afOrigin);
    for (unsigned int i = 0; i < kTexts; ++i)
    {
        DrawLabel(kScreen, saTexts[i]);
    }
    DrawLabel(kScreen, skBack.kText);
    for (unsigned int i = 0; i < kTray; ++i)
    {
        DrawLabel(kScreen, saTray[i].kText);
    }
    DrawGhost(kScreen);
}

bool FocUiMap::HitTest(int iX, int iY, int iButton)
{
    if (!sbOpen)
    {
        return false;
    }
    FocUi::HitTestRange(iX, iY, iButton, suFirst, suEnd);
    if (!sbOpen)
    {
        return true;
    }
    if (iButton == 0)
    {
        StartDrag((float)iX, (float)iY);
    }
    else
    {
        EndDrag("cancelled by the right button");
    }
    return true;
}

void FocUiMap::Pointer(float fX, float fY, bool bReleased)
{
    if (!sbOpen)
    {
        return;
    }
    safPointer[0] = fX;
    safPointer[1] = fY;
    if (suDrag != kDragNone && !sbDragMoving &&
        fmaxf(fabsf(fX - safPress[0]), fabsf(fY - safPress[1])) > sfMinDrag)
    {
        sbDragMoving = true;
        UpdatePads();
        LOG(LogEaw, Inform, "focui map: drag of %s moves past %g pixels (lit build pads %u, unit pads %u)", DragName(),
            sfMinDrag, suLitBuilds, suLitUnits);
    }
    if (suDrag != kDragNone && bReleased)
    {
        Drop(fX, fY);
    }
    if (suDrag == kDragNone)
    {
        OfferHover(fX, fY);
    }
}

bool FocUiMap::Dragging()
{
    return sbOpen && suDrag != kDragNone;
}

void FocUiMap::CancelDrag()
{
    EndDrag("cancelled");
}

void FocUiMap::Dump(FILE* pFile, Writer pfnStr)
{
    fprintf(pFile, "{\"open\":%s", sbOpen ? "true" : "false");
    if (!sbOpen)
    {
        fputc('}', pFile);
        return;
    }
    fputs(",\"planet\":", pFile);
    pfnStr(pFile, GalacticSim::PlanetName(suPlanet));
    fprintf(pFile,
            ",\"access\":\"%s\",\"cycle\":%u,\"pip\":%u,\"pipsLit\":%u,\"shields\":%u,\"drag\":{\"source\":",
            AccessName(suAccess), GalacticEconomy::Cycle(), suPipLevel,
            saiPip[0] >= 0 && FocUi::At((unsigned int)saiPip[0]).bVisible ? suPipLevel + 1 : 0u, suShields);
    pfnStr(pFile, suDrag == kDragNone ? "" : DragName());
    fprintf(pFile, ",\"moving\":%s,\"litBuilds\":%u,\"litUnits\":%u},\"tray\":[", sbDragMoving ? "true" : "false",
            suLitBuilds, suLitUnits);
    for (unsigned int i = 0; i < suTrayEntries; ++i)
    {
        fprintf(pFile, "%s{\"slot\":%u,\"type\":", i ? "," : "", i);
        pfnStr(pFile, FocDatabase::Name(saTrayEntries[i].uType));
        fprintf(pFile, ",\"count\":%u,\"unit\":%u,\"enabled\":%s}", saTrayEntries[i].uCount,
                saTrayEntries[i].uUnit,
                saTray[i].iWidget >= 0 && FocUi::At((unsigned int)saTray[i].iWidget).bEnabled ? "true" : "false");
    }
    fputs("],\"pads\":[", pFile);
    unsigned int uWritten = 0;
    for (unsigned int i = 0; i < suDraw; ++i)
    {
        const PadWidget& p = *sapDraw[i];
        const Pad* const d = p.iModel >= 0 ? ModelPad(p.bBuilding, (unsigned int)p.iModel) : 0;
        if (!d || p.iWidget < 0 || !FocUi::At((unsigned int)p.iWidget).bVisible)
        {
            continue;
        }
        fprintf(pFile, "%s{\"name\":", uWritten++ ? "," : "");
        pfnStr(pFile, p.acName);
        fprintf(pFile, ",\"marker\":%u,\"object\":%d,\"type\":", d->pMarker->uRecord,
                d->uObject == kNoObject ? -1 : (int)d->uObject);
        pfnStr(pFile, d->uType != kNone ? FocDatabase::Name(d->uType) : "");
        fprintf(pFile, ",\"fixed\":%s,\"dim\":%s,\"enabled\":%s,\"pulse\":%s,\"frame\":%u}",
                d->bFixed ? "true" : "false",
                d->bDim ? "true" : "false", FocUi::At((unsigned int)p.iWidget).bEnabled ? "true" : "false",
                p.bPulse ? "true" : "false", p.uPulse ? p.uFrame % p.uPulse : 0u);
    }
    fputs("]}", pFile);
}
