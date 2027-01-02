#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <windows.h>

#include "GalacticState.h"

#include "CommandLine.h"
#include "FocDialog.h"
#include "FocUiScore.h"
#include "FocUiStory.h"
#include "FocUiStoryText.h"
#include "FocUiSummary.h"
#include "FocLua.h"
#include "FocLuaContrast.h"
#include "FocLuaPlans.h"
#include "FocLuaScoring.h"
#include "FocLuaStory.h"
#include "FocUi.h"
#include "FocUiCard.h"
#include "FocUiHeroBar.h"
#include "FocUiRadar.h"
#include "FocUiLog.h"
#include "FocUiMap.h"
#include "GalacticCamera.h"
#include "GalacticCensus.h"
#include "GalacticCursor.h"
#include "GalacticFleetView.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticScene.h"
#include "GameMemory.h"
#include "PlayerProfile.h"
#include "UiDump.h"
#include "pcCrash.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocFont.h"
#include "EawFL/FocInstall.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/input/RedMouse.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "RedEngineFL/Memory/RedMemoryReport.h"
#include "RedEngineFL/Util/RedLocalizeDB.h"
#include "RedEngineFL/Util/RedLog.h"

extern bool gAppActive;
extern HWND hGlobalWnd;

namespace
{

const unsigned int kShellStateHash = 0x11E1FC01;

FocCampaign::Start* spStart;
bool sbEscapeDown;
bool sbHomeDown;
bool sbTabDown;
int siHome;
bool sbFromShell;
bool sbFailed;
unsigned int suEawFailures;
unsigned long long suClockValue;
unsigned long long suClockRemainder;
bool sbClockMarked;
unsigned int suOwnerSerial;
unsigned int suOrbitSerial;
unsigned int suRefreshes;
int siDragFleet = -1;
int siDragGround = -1;
bool sbGroundUnits;
bool sbGroundMoved;
unsigned int suDragSerial;
unsigned int suDragIcon;
bool sbDragLive;
float sfDragX;
float sfDragY;
char sacCampaign[128];
const char* spcLanguage = "";

void* EawDataAlloc(size_t uSize)
{
    void* const p = RedTryAllocFromHeap(GameMemory::EawDataHeap, uSize);
    if (!p)
    {
        ++suEawFailures;
        LOG(LogEaw, Error, "heap EawData: allocation of %Iu bytes failed", uSize);
    }
    return p;
}

void EawDataFree(void* p)
{
    RedFreeToHeap(GameMemory::EawDataHeap, p, 0);
}

bool Fail(int iCode)
{
    if (!sbFromShell)
    {
        _exit(iCode);
    }
    sbFailed = true;
    return false;
}

bool LoadData()
{
    const char* const pcRoot = FocInstall::Root();
    if (!pcRoot)
    {
        LOG(LogEaw, Error, "eawgc: no FoC install found");
        return Fail(3);
    }
    spStart = (FocCampaign::Start*)EawAlloc(sizeof(FocCampaign::Start));
    if (!spStart)
    {
        LOG(LogEaw, Error, "eawgc: out of memory for campaign %s", sbFromShell ? "first conquest" : gEawCampaign);
        return Fail(5);
    }
    const PlayerProfile::tProfile* const pProfile = PlayerProfile::GetCurProfile();
    FocCampaign::SetDifficulty(pProfile ? (int)pProfile->mGameOptions.mCurDiffLevel : PlayerPrefs::gDefaultDifficulty);
    if (!FocVfs::MountUnder(pcRoot, "GameData") || !FocVfs::MountUnder(pcRoot, "corruption") ||
        !FocDatabase::Load() ||
        !(sbFromShell ? FocCampaign::FirstConquest(spStart) : FocCampaign::Find(gEawCampaign, gEawFaction, spStart)))
    {
        return Fail(5);
    }
    if (!FocLua::Open())
    {
        LOG(LogEaw, Error, "eawgc: FoC Lua unavailable: %s", FocLua::Cause());
        return Fail(5);
    }
    LOG(LogEaw, Inform, "galactic enter campaign %s faction %s from %s: planets %u routes %u players %u",
        FocDatabase::Name(spStart->uCampaign), FocDatabase::Name(spStart->uFaction),
        sbFromShell ? "the shell" : "the command line", spStart->uPlanets, spStart->uRoutes, spStart->uPlayers);
    FocCampaign::LogStart(*spStart);
    strncpy(sacCampaign, FocDatabase::Name(spStart->uCampaign), sizeof(sacCampaign) - 1);
    const unsigned int uLanguage = FocText::FromGameLanguage(RedLocalizeDB::GetLanguageID());
    if (!FocText::Load(uLanguage))
    {
        LOG(LogEaw, Error, "galactic text: the MasterTextFile for %s did not load", FocText::LanguageName(uLanguage));
    }
    spcLanguage = FocText::LanguageName(FocText::Language());
    if (!FocFont::Load(pcRoot))
    {
        LOG(LogEaw, Error, "galactic text: the EaW fonts were not found");
    }
    LOG(LogEaw, Inform, "galactic text: %u strings in %s, %u fonts", FocText::Count(),
        FocText::LanguageName(FocText::Language()), FocFont::Count());
    return true;
}

void BuildScene()
{
    if (!GalacticMaterial::Init())
    {
        LOG(LogEaw, Error, "galactic material: the galaxy programs were not all created");
    }
    GalacticScene::Build(*spStart);
    if (!GalacticCamera::Start(*spStart, RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight))
    {
        Fail(5);
        return;
    }
    float afMin[2];
    float afMax[2];
    if (GalacticScene::PlanetBounds(afMin, afMax))
    {
        GalacticCamera::SetBounds(afMin, afMax);
    }
    else
    {
        LOG(LogEaw, Warning, "galactic camera: no planet bounds, the scroll is not clamped");
    }
    GalacticCursor::Load();
}

bool InputLive()
{
    if (gUiDumpDir[0])
    {
        return true;
    }
#ifdef OPENSWBF2_TEST
    if (pcCrash::HandsOffRequested())
    {
        return false;
    }
#endif
    return gAppActive;
}

const char* PlanetName(int iPlanet)
{
    return iPlanet >= 0 ? FocDatabase::Name(spStart->akPlanets[iPlanet].uType) : "none";
}

bool Select(int iPlanet, const char* pcWhy)
{
    if (iPlanet == GalacticScene::GetSelected())
    {
        return true;
    }
    const bool bSelected = GalacticScene::SetSelected(iPlanet);
    LOG(LogEaw, Inform, "galactic select %s (%s)%s", PlanetName(iPlanet), pcWhy,
        bSelected ? "" : " refused, it is not discovered");
    return bSelected;
}

void Visit(int iPlanet, const char* pcWhy)
{
    const float* const afPos = spStart->akPlanets[iPlanet].afPos;
    if (Select(iPlanet, pcWhy))
    {
        GalacticCamera::Position(iPlanet, afPos, GalacticScene::FocusRadius(iPlanet));
    }
    else
    {
        GalacticCamera::PositionAt(afPos);
    }
}

void Click(int iPicked)
{
    const GalacticCamera::State eState = GalacticCamera::GetState();
    if (iPicked < 0)
    {
        if (eState == GalacticCamera::StateOverview)
        {
            Select(-1, "click on empty space");
        }
        return;
    }
    if (Select(iPicked, "click") &&
        GalacticCamera::Refocus(iPicked, spStart->akPlanets[iPicked].afPos, GalacticScene::FocusRadius(iPicked)))
    {
        LOG(LogEaw, Inform, "galactic camera refocus %s", PlanetName(iPicked));
    }
}

int LeaderPlanet()
{
    if (spStart->uLocal >= spStart->uPlayers)
    {
        return -1;
    }
    const char* const pcLeader = FocDatabase::Get(spStart->akPlayers[spStart->uLocal].uFaction, "Faction_Leader");
    char acLeader[128];
    FocNumbers::Trim(pcLeader ? pcLeader : "", acLeader, sizeof(acLeader));
    if (!acLeader[0])
    {
        return -1;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!kObject.bAlive || kObject.uPlanet >= GalacticSim::Planets())
        {
            continue;
        }
        const FocDatabase::Object uType = kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType;
        bool bLeader = GalacticTypes::SameName(FocDatabase::Name(uType), acLeader);
        GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcItem) {
            bLeader = bLeader || GalacticTypes::SameName(pcItem, acLeader);
            return !bLeader;
        });
        if (bLeader)
        {
            return (int)kObject.uPlanet;
        }
    }
    return -1;
}

float sfPressX;
float sfPressY;

void GoHome()
{
    if (siHome < 0)
    {
        siHome = LeaderPlanet();
    }
    if (siHome < 0 || (unsigned int)siHome >= spStart->uPlanets)
    {
        LOG(LogEaw, Inform, "galactic home key: no home planet");
        return;
    }
    Visit(siHome, "home key");
    LOG(LogEaw, Inform, "galactic camera home %s (%s)", PlanetName(siHome),
        GalacticCamera::GetState() == GalacticCamera::StateFocused ? "close-up" : "overview");
}

void RadarPress(float fX, float fY)
{
    int iPlanet = -1;
    float afWorld[2];
    if (!FocUiRadar::Locate(fX, fY, &iPlanet, afWorld))
    {
        return;
    }
    const GalacticCamera::State eState = GalacticCamera::GetState();
    if (iPlanet >= 0 && !FocUiRadar::OnMap())
    {
        if (Select(iPlanet, "radar") &&
            (eState == GalacticCamera::StateFocused || eState == GalacticCamera::StateInward))
        {
            GalacticCamera::Refocus(iPlanet, spStart->akPlanets[iPlanet].afPos, GalacticScene::FocusRadius(iPlanet));
        }
    }
    GalacticCamera::PositionAt(afWorld);
    FocUiRadar::Positioned(afWorld);
    LOG(LogEaw, Inform, "galactic radar press at %.1f %.1f: %s, camera scroll target %.4f %.4f (%s)", fX, fY,
        iPlanet >= 0 ? PlanetName(iPlanet) : "background", afWorld[0], afWorld[1],
        FocUiRadar::OnMap() ? "advanced map" : eState == GalacticCamera::StateOverview ? "overview" : "close-up");
}

void OnRadar(int iWidget, int iButton)
{
    (void)iWidget;
    if (iButton == 0)
    {
        RadarPress(sfPressX, sfPressY);
    }
}

void OnHeroSlot(int iWidget, int iButton)
{
    if (iButton != 0)
    {
        return;
    }
    bool bScheduled = false;
    FocDatabase::Object uType = FocDatabase::kNone;
    const int iPlanet = FocUiHeroBar::PressPlanet(iWidget, &bScheduled, &uType);
    if (bScheduled)
    {
        LOG(LogEaw, Inform, "galactic hero bar: %s is returning, the press does nothing", FocDatabase::Name(uType));
        return;
    }
    if (iPlanet < 0)
    {
        LOG(LogEaw, Inform, "galactic hero bar: %s has no planet", FocDatabase::Name(uType));
        return;
    }
    Visit(iPlanet, "hero bar");
    LOG(LogEaw, Inform, "galactic camera hero %s at %s (%s)", FocDatabase::Name(uType), PlanetName(iPlanet),
        GalacticCamera::GetState() == GalacticCamera::StateFocused ? "close-up" : "overview");
}

void Wheel(int iNotches, int iPicked)
{
    if (iNotches > 0)
    {
        if (GalacticCamera::GetState() == GalacticCamera::StateFocused)
        {
            FocUiMap::Open((unsigned int)GalacticCamera::Focus());
            return;
        }
        if (GalacticCamera::GetState() != GalacticCamera::StateOverview)
        {
            return;
        }
        if (iPicked >= 0)
        {
            Select(iPicked, "wheel");
        }
        const int iSelected = GalacticScene::GetSelected();
        const float fRadius = iSelected >= 0 ? GalacticScene::FocusRadius(iSelected) : 0.0f;
        float afTarget[3];
        float fPitch = 0.0f;
        float fPull = 0.0f;
        GalacticCamera::GetPose(afTarget, &fPitch, &fPull);
        if (iSelected >= 0 && GalacticCamera::ZoomIn(iSelected, spStart->akPlanets[iSelected].afPos, fRadius))
        {
            FocUiRadar::Play(FocUiRadar::kAnimMove, 1.5f);
            LOG(LogEaw, Inform, "galactic camera zoom in %s radius %.2f", PlanetName(iSelected), fRadius);
            LOG(LogEaw, Inform, "galactic camera pose before zoom: target %.4f %.4f %.4f pitch %.4f pullback %.4f",
                afTarget[0], afTarget[1], afTarget[2], fPitch, fPull);
            GalacticSim::Command kCommand = {};
            kCommand.uKind = GalacticSim::kCmdZoomMerge;
            kCommand.aiArg[0] = iSelected;
            kCommand.aiArg[3] = GalacticSim::Local();
            if (!GalacticSim::Push(kCommand))
            {
                LOG(LogEaw, Warning, "galactic: the command queue refused the zoom merge");
            }
        }
        return;
    }
    if (FocUiMap::IsOpen())
    {
        LOG(LogEaw, Inform, "galactic wheel back: closing the base layout map");
        FocUiMap::Close();
        return;
    }
    if (GalacticCamera::GetState() == GalacticCamera::StateFocused && GalacticCamera::ZoomOut())
    {
        FocUiRadar::Play(FocUiRadar::kAnimAttack, 1.5f);
        LOG(LogEaw, Inform, "galactic camera zoom out");
    }
}

void PushDrop(unsigned int uKind, int iArg0, int iArg1, int iArg2, const char* pcWhat)
{
    GalacticSim::Command kCommand = {};
    kCommand.uKind = uKind;
    kCommand.aiArg[0] = iArg0;
    kCommand.aiArg[1] = iArg1;
    kCommand.aiArg[2] = iArg2;
    kCommand.aiArg[3] = GalacticSim::Local();
    LOG(LogEaw, Inform, "galactic drag drop %s %d %d %d", pcWhat, iArg0, iArg1, iArg2);
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "galactic: the command queue refused the drag %s", pcWhat);
    }
}

unsigned int StackMerges(unsigned int uPlanet, unsigned int uIcon, int iLead, bool bPush)
{
    const GalacticFleetView::Icon* pIcons = 0;
    const unsigned int uIcons = GalacticFleetView::Icons(&pIcons);
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < uIcons; ++i)
    {
        const GalacticFleetView::Icon& kIcon = pIcons[i];
        if (kIcon.uPlanet != uPlanet || kIcon.uIndex != uIcon)
        {
            continue;
        }
        for (unsigned int f = 0; f < kIcon.uFleets; ++f)
        {
            const unsigned int uOther = kIcon.auFleets[f];
            const GalacticFleets::Fleet& kOther = GalacticFleets::At(uOther);
            if ((int)uOther == iLead || !kOther.bAlive || kOther.bOnLeg || !kOther.uMembers ||
                kOther.iOwner != GalacticSim::Local() || kOther.uPlanet != uPlanet)
            {
                continue;
            }
            ++uCount;
            if (bPush)
            {
                PushDrop(GalacticSim::kCmdMerge, iLead, (int)uOther, -1, "merge");
            }
        }
    }
    return uCount;
}

void Order(unsigned int uPlanet, unsigned int uIcon, int iLead, unsigned int uKind, int iArg0, int iArg1, int iArg2,
           const char* pcWhat)
{
    const unsigned int uCommands = StackMerges(uPlanet, uIcon, iLead, false) + (uKind < GalacticSim::kCmdKinds ? 1 : 0);
    if (uCommands > GalacticSim::CommandRoom())
    {
        LOG(LogEaw, Warning, "galactic drag drop refused, %u commands do not fit the %u free command entries", uCommands,
            GalacticSim::CommandRoom());
        return;
    }
    StackMerges(uPlanet, uIcon, iLead, true);
    if (uKind < GalacticSim::kCmdKinds)
    {
        PushDrop(uKind, iArg0, iArg1, iArg2, pcWhat);
    }
}

bool AbilityMove(unsigned int uHome, unsigned int uIcon, unsigned int uFleet, unsigned int uPlanet)
{
    if (GalacticFleets::At(uFleet).uMembers != 1 || GalacticFleets::CanMoveWithoutAbility(uFleet) ||
        StackMerges(uHome, uIcon, (int)uFleet, false) != 0)
    {
        return false;
    }
    const unsigned int uActor = GalacticFleets::First(uFleet);
    bool bEnabled = false;
    const char* pcWhy = "";
    const unsigned int uCode = GalacticAbilities::SlotFor(uActor, uPlanet, &bEnabled, &pcWhy);
    if (uCode == GalacticAbilities::kNoCode || !bEnabled)
    {
        return false;
    }
    PushDrop(GalacticSim::kCmdAbilityPrepare, (int)uActor, (int)uPlanet, (int)uCode, GalacticAbilities::CodeName(uCode));
    return true;
}

void CancelDrag(const char* pcWhy)
{
    if (sbDragLive)
    {
        LOG(LogEaw, Inform, "galactic drag cancel fleet %d (%s)", siDragFleet, pcWhy);
    }
    siDragFleet = -1;
    sbDragLive = false;
    GalacticFleetView::SetBand(-1, 0.0f, 0.0f, -1, 0, 0);
}

bool DragFleetValid()
{
    const unsigned int uFleet = (unsigned int)siDragFleet;
    return siDragFleet >= 0 && uFleet < GalacticFleets::Count() && GalacticFleets::At(uFleet).bAlive &&
           GalacticFleets::At(uFleet).uSerial == suDragSerial &&
           GalacticFleets::At(uFleet).iOwner == GalacticSim::Local() && !GalacticFleets::At(uFleet).bOnLeg;
}

bool DropTargetKnown(unsigned int uPlanet)
{
    if (GalacticMarkers::Discovered(uPlanet))
    {
        return true;
    }
    LOG(LogEaw, Inform, "galactic drag drop refused: %s is not discovered (GUI_Bad_Sound)",
        GalacticSim::PlanetName(uPlanet));
    return false;
}

bool OverHud(float fX, float fY)
{
    return FocUi::Covers((int)fX, (int)fY) || FocUiRadar::Covers(fX, fY);
}

void Drop(float fX, float fY, int iPicked)
{
    const unsigned int uFleet = (unsigned int)siDragFleet;
    const unsigned int uIcon = suDragIcon;
    const bool bValid = DragFleetValid();
    siDragFleet = -1;
    sbDragLive = false;
    GalacticFleetView::SetBand(-1, 0.0f, 0.0f, -1, 0, 0);
    if (!bValid)
    {
        LOG(LogEaw, Inform, "galactic drag drop refused: the dragged fleet %d is gone", (int)uFleet);
        return;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    const unsigned int uHome = kFleet.uPlanet;
    GalacticFleetView::Spot kSpot;
    const bool bSpot = !OverHud(fX, fY) && GalacticFleetView::PickSpot(fX, fY, &kSpot);
    const bool bSurface = bSpot && kSpot.eKind == GalacticFleetView::kSpotSurface;
    const bool bOrbit = bSpot && (kSpot.eKind == GalacticFleetView::kSpotSlot ||
                                  (kSpot.eKind == GalacticFleetView::kSpotStack && kSpot.iFleet >= 0));
    const bool bCombine = true;
    const bool bOwnSurface = bSurface && kSpot.uPlanet == kFleet.uPlanet &&
                             GalacticSim::Planet(kSpot.uPlanet).iOwner == kFleet.iOwner;
    const bool bSameOrbit = bOrbit && kSpot.uPlanet == kFleet.uPlanet && kSpot.iFleet >= 0 &&
                            (unsigned int)kSpot.iFleet != uFleet;
    if (!bCombine && (bOwnSurface || bSameOrbit))
    {
        LOG(LogEaw, Inform, "galactic drag refused: fleets cannot combine (GUI_Bad_Sound)");
        return;
    }
    unsigned int uSpecial = 0;
    const char* pcSpecial = 0;
    if (bSpot && kSpot.eKind == GalacticFleetView::kSpotSpecial &&
        GalacticFleetView::Special(kSpot.uIndex, &uSpecial, &pcSpecial))
    {
        if (uSpecial == GalacticSim::kCmdAbilityPrepare)
        {
            if (kSpot.bLocked)
            {
                LOG(LogEaw, Inform, "galactic drag drop refused: the %s slot at %s is locked (%s) (GUI_Bad_Sound)",
                    pcSpecial, GalacticSim::PlanetName(kSpot.uPlanet), kSpot.pcReason ? kSpot.pcReason : "");
                return;
            }
            PushDrop(uSpecial, (int)kSpot.uActor, (int)kSpot.uPlanet, (int)kSpot.uIndex, pcSpecial);
            return;
        }
        Order(uHome, uIcon, (int)uFleet, uSpecial, (int)uFleet, (int)kSpot.uPlanet, -1, pcSpecial);
        return;
    }
    if (bSurface)
    {
        if (kSpot.uPlanet == kFleet.uPlanet)
        {
            Order(uHome, uIcon, (int)uFleet, GalacticSim::kCmdLand, (int)uFleet, (int)kSpot.uPlanet, -1, "land");
        }
        else if (DropTargetKnown(kSpot.uPlanet) && !AbilityMove(uHome, uIcon, uFleet, kSpot.uPlanet))
        {
            Order(uHome, uIcon, (int)uFleet, GalacticSim::kCmdMove, (int)uFleet, (int)kSpot.uPlanet, -1, "move");
        }
        return;
    }
    if (bOrbit)
    {
        if (kSpot.eKind == GalacticFleetView::kSpotStack && kSpot.uPlanet == kFleet.uPlanet && kSpot.uIndex == uIcon)
        {
            return;
        }
        if (kSpot.iFleet >= 0 && (!GalacticFleets::At((unsigned int)kSpot.iFleet).bAlive ||
                                  GalacticFleets::At((unsigned int)kSpot.iFleet).iOwner != kFleet.iOwner))
        {
            return;
        }
        const int iSlot = kSpot.eKind == GalacticFleetView::kSpotSlot
                              ? (int)kSpot.uIndex
                              : (int)GalacticFleets::At((unsigned int)kSpot.iFleet).uSlot;
        if (kSpot.uPlanet == kFleet.uPlanet && kSpot.iFleet >= 0)
        {
            Order(uHome, uIcon, kSpot.iFleet, GalacticSim::kCmdKinds, 0, 0, 0, "merge");
        }
        else if (kSpot.uPlanet == kFleet.uPlanet)
        {
            Order(uHome, uIcon, (int)uFleet, GalacticSim::kCmdMerge, -1, (int)uFleet, iSlot, "merge");
        }
        else if (DropTargetKnown(kSpot.uPlanet) && !AbilityMove(uHome, uIcon, uFleet, kSpot.uPlanet))
        {
            Order(uHome, uIcon, (int)uFleet, GalacticSim::kCmdMove, (int)uFleet, (int)kSpot.uPlanet, iSlot, "move");
        }
        return;
    }
    if (iPicked >= 0 && (unsigned int)iPicked != kFleet.uPlanet && DropTargetKnown((unsigned int)iPicked) &&
        !AbilityMove(uHome, uIcon, uFleet, (unsigned int)iPicked))
    {
        Order(uHome, uIcon, (int)uFleet, GalacticSim::kCmdMove, (int)uFleet, iPicked, -1, "move");
    }
}

bool SurfaceAllied(const GalacticFleetView::Spot& kSpot)
{
    const int iLocal = GalacticSim::Local();
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(kSpot.uPlanet);
    const FocDatabase::Object uLocal = iLocal >= 0 ? GalacticSim::Player((unsigned int)iLocal).uFaction : FocDatabase::kNone;
    const FocDatabase::Object uOwner =
        kPlanet.iOwner >= 0 ? GalacticSim::Player((unsigned int)kPlanet.iOwner).uFaction : FocDatabase::kNone;
    return kSpot.eKind == GalacticFleetView::kSpotSurface && GalacticTypes::Allied(uLocal, uOwner);
}

bool GroundDragStart(const GalacticFleetView::Spot& kSpot)
{
    const int iLocal = GalacticSim::Local();
    if (!SurfaceAllied(kSpot))
    {
        return false;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& k = GalacticSim::ObjectAt(i);
        if (k.bAlive && k.uKind == FocCampaign::kForceGarrison && k.uFleet == GalacticFleets::kNoFleet &&
            k.uPlanet == kSpot.uPlanet && k.iOwner == iLocal)
        {
            return true;
        }
    }
    return false;
}

void GroundDrop(float fX, float fY, int iPicked)
{
    const unsigned int uFrom = (unsigned int)siDragGround;
    siDragGround = -1;
    sbDragLive = false;
    GalacticFleetView::Spot kSpot;
    const bool bSpot = !OverHud(fX, fY) && GalacticFleetView::PickSpot(fX, fY, &kSpot);
    GalacticFleetView::SetGroundBand(-1);
    const int iTarget = bSpot ? (int)kSpot.uPlanet : iPicked;
    if (iTarget >= 0 && (unsigned int)iTarget != uFrom && !DropTargetKnown((unsigned int)iTarget))
    {
        return;
    }
    if (bSpot && kSpot.uPlanet != uFrom && kSpot.eKind == GalacticFleetView::kSpotSurface)
    {
        PushDrop(GalacticSim::kCmdLaunch, (int)uFrom, (int)kSpot.uPlanet, -2, "launch land");
        return;
    }
    if (bSpot && kSpot.uPlanet == uFrom &&
        (kSpot.eKind == GalacticFleetView::kSpotSlot ||
         (kSpot.eKind == GalacticFleetView::kSpotStack && kSpot.iFleet >= 0 &&
          GalacticFleets::At((unsigned int)kSpot.iFleet).iOwner == GalacticSim::Local())))
    {
        const bool bSlot = kSpot.eKind == GalacticFleetView::kSpotSlot;
        PushDrop(GalacticSim::kCmdLaunchHere, (int)uFrom, bSlot ? -1 : kSpot.iFleet, bSlot ? (int)kSpot.uIndex : 0,
                 "launch here");
        return;
    }
    if (bSpot && kSpot.uPlanet != uFrom &&
        (kSpot.eKind == GalacticFleetView::kSpotSlot || kSpot.eKind == GalacticFleetView::kSpotStack))
    {
        int iSlot = kSpot.eKind == GalacticFleetView::kSpotSlot ? (int)kSpot.uIndex : -1;
        if (kSpot.eKind == GalacticFleetView::kSpotStack && kSpot.iFleet >= 0 &&
            GalacticFleets::At((unsigned int)kSpot.iFleet).iOwner == GalacticSim::Local())
        {
            iSlot = (int)GalacticFleets::At((unsigned int)kSpot.iFleet).uSlot;
        }
        PushDrop(GalacticSim::kCmdLaunch, (int)uFrom, (int)kSpot.uPlanet, iSlot, "launch");
        return;
    }
    if (!bSpot && iPicked >= 0 && (unsigned int)iPicked != uFrom)
    {
        PushDrop(GalacticSim::kCmdLaunch, (int)uFrom, iPicked, -1, "launch");
        return;
    }
    LOG(LogEaw, Inform, "galactic ground drag drop %s: nothing to do", GalacticSim::PlanetName(uFrom));
}

void UpdateGroundDrag(RedMouse* pMouse, float fX, float fY, unsigned int uBackW, unsigned int uBackH)
{
    if ((pMouse->m_uiPressedButtons & 2) != 0)
    {
        LOG(LogEaw, Inform, "galactic ground drag cancel %s (right button)", GalacticSim::PlanetName(siDragGround));
        siDragGround = -1;
        sbDragLive = false;
        GalacticFleetView::SetGroundBand(-1);
        return;
    }
    sbGroundMoved = sbGroundMoved || (fX - sfDragX) * (fX - sfDragX) + (fY - sfDragY) * (fY - sfDragY) > 12.0f * 12.0f;
    if (!sbDragLive && sbGroundUnits && sbGroundMoved)
    {
        sbDragLive = true;
        LOG(LogEaw, Inform, "galactic ground drag start %s", GalacticSim::PlanetName(siDragGround));
        GalacticFleetView::SetGroundBand(siDragGround);
    }
    if ((pMouse->m_uiReleasedButtons & 1) == 0)
    {
        return;
    }
    if (!sbDragLive)
    {
        const int iPlanet = siDragGround;
        siDragGround = -1;
        if (!sbGroundMoved)
        {
            Click(iPlanet);
        }
        return;
    }
    GroundDrop(fX, fY, OverHud(fX, fY) ? -1 : GalacticScene::Pick(fX, fY, uBackW, uBackH));
}

int DropPick(float fX, float fY, unsigned int uBackW, unsigned int uBackH)
{
    if (FocUiRadar::Covers(fX, fY))
    {
        return FocUiRadar::PickPlanet(fX, fY);
    }
    return FocUi::Covers((int)fX, (int)fY) ? -1 : GalacticScene::Pick(fX, fY, uBackW, uBackH);
}

void UpdateDrag(RedMouse* pMouse, float fX, float fY, unsigned int uBackW, unsigned int uBackH)
{
    if (siDragGround >= 0)
    {
        UpdateGroundDrag(pMouse, fX, fY, uBackW, uBackH);
        return;
    }
    if (siDragFleet < 0)
    {
        return;
    }
    if ((pMouse->m_uiPressedButtons & 2) != 0)
    {
        CancelDrag("right button");
        return;
    }
    if (!DragFleetValid())
    {
        CancelDrag("the fleet is gone");
        return;
    }
    if (!sbDragLive && (fX - sfDragX) * (fX - sfDragX) + (fY - sfDragY) * (fY - sfDragY) > 12.0f * 12.0f)
    {
        sbDragLive = true;
        LOG(LogEaw, Inform, "galactic drag start fleet %d", siDragFleet);
    }
    if ((pMouse->m_uiReleasedButtons & 1) == 0)
    {
        if (sbDragLive)
        {
            GalacticFleetView::Spot kSpot;
            const int iBand = !OverHud(fX, fY) && GalacticFleetView::PickSpot(fX, fY, &kSpot)
                                  ? (int)kSpot.uPlanet
                                  : DropPick(fX, fY, uBackW, uBackH);
            GalacticFleetView::SetBand(siDragFleet, fX, fY,
                                       iBand >= 0 && GalacticMarkers::Discovered((unsigned int)iBand) ? iBand : -1,
                                       uBackW, uBackH);
        }
        return;
    }
    if (!sbDragLive)
    {
        CancelDrag("click");
        return;
    }
    Drop(fX, fY, DropPick(fX, fY, uBackW, uBackH));
}

void UpdateInput(float fSeconds)
{
    RedMouse* const pMouse = RedInputManager::GetMouse(0);
    const unsigned int uBackW = RedRenderer::m_d3dpp.BackBufferWidth;
    const unsigned int uBackH = RedRenderer::m_d3dpp.BackBufferHeight;
    const unsigned int uScreenW = RedInterfaceScreen::GetScreenWidth() ? RedInterfaceScreen::GetScreenWidth() : uBackW;
    const unsigned int uScreenH =
        RedInterfaceScreen::GetScreenHeight() ? RedInterfaceScreen::GetScreenHeight() : uBackH;
    GalacticCamera::Scroll kScroll;
    memset(&kScroll, 0, sizeof(kScroll));
    kScroll.fWidth = (float)uBackW;
    kScroll.fHeight = (float)uBackH;
    kScroll.bFullscreen = RedRenderer::GetDisplayMode() == DisplayLogic::kModeFullscreen;
    const bool bDialog = FocDialog::OpenCount() != 0;
    kScroll.bFeeds = pMouse && InputLive() && !bDialog;
    RedKeyboard* const pKeyboard = RedInputManager::GetKeyboard(0);
    if (pKeyboard && InputLive() && !bDialog)
    {
        kScroll.iKeyRight = (pKeyboard->IsKeyDown(DIK_RIGHT) ? 1 : 0) - (pKeyboard->IsKeyDown(DIK_LEFT) ? 1 : 0);
        kScroll.iKeyForward = (pKeyboard->IsKeyDown(DIK_UP) ? 1 : 0) - (pKeyboard->IsKeyDown(DIK_DOWN) ? 1 : 0);
    }
    const bool bHome = pKeyboard && pKeyboard->IsKeyDown(DIK_HOME);
    if (bHome && !sbHomeDown && InputLive() && !bDialog && !FocUiMap::IsOpen())
    {
        GoHome();
    }
    sbHomeDown = bHome;
    float fX = 0.0f;
    float fY = 0.0f;
    if (pMouse)
    {
        pMouse->Update(fSeconds);
        fX = (float)pMouse->m_X * (float)uBackW / (float)uScreenW;
        fY = (float)pMouse->m_Y * (float)uBackH / (float)uScreenH;
    }
    kScroll.fX = fX;
    kScroll.fY = fY;
    POINT kPt;
    RECT kRc;
    if (kScroll.bFeeds && !gUiDumpDir[0] && hGlobalWnd && GetCursorPos(&kPt) && ScreenToClient(hGlobalWnd, &kPt) &&
        GetClientRect(hGlobalWnd, &kRc) && kRc.right > 0 && kRc.bottom > 0)
    {
        kScroll.fX = (float)kPt.x * (float)uBackW / (float)kRc.right;
        kScroll.fY = (float)kPt.y * (float)uBackH / (float)kRc.bottom;
    }
    const GalacticCamera::State eWas = GalacticCamera::GetState();
    GalacticCamera::Update(fSeconds, kScroll);
    if (eWas == GalacticCamera::StateOutward && GalacticCamera::GetState() == GalacticCamera::StateOverview)
    {
        float afTarget[3];
        float fPitch = 0.0f;
        float fPull = 0.0f;
        GalacticCamera::GetPose(afTarget, &fPitch, &fPull);
        LOG(LogEaw, Inform, "galactic camera pose after zoom: target %.4f %.4f %.4f pitch %.4f pullback %.4f",
            afTarget[0], afTarget[1], afTarget[2], fPitch, fPull);
    }
    if (bDialog && pMouse && InputLive())
    {
        FocDialog::Hover((int)fX, (int)fY, (pMouse->m_uiDownButtons & 1) != 0, fSeconds);
        if (siDragFleet >= 0)
        {
            CancelDrag("dialog");
        }
        if (siDragGround >= 0)
        {
            siDragGround = -1;
            sbDragLive = false;
            GalacticFleetView::SetGroundBand(-1);
        }
        if (FocUiFleet::Dragging())
        {
            FocUiFleet::Drag(fX, fY, false, true);
        }
        if ((pMouse->m_uiPressedButtons & 1) != 0)
        {
            FocDialog::HitTest((int)fX, (int)fY, 0);
        }
        if ((pMouse->m_uiPressedButtons & 2) != 0)
        {
            FocDialog::HitTest((int)fX, (int)fY, 1);
        }
        if ((pMouse->m_uiReleasedButtons & 1) != 0)
        {
            FocDialog::Up((int)fX, (int)fY);
        }
        if (pMouse->m_dZ != 0)
        {
            FocDialog::Wheel((int)fX, (int)fY, pMouse->m_dZ > 0 ? 1 : -1);
        }
    }
    if (kScroll.bFeeds)
    {
        sfPressX = fX;
        sfPressY = fY;
        FocUiRadar::Pointer(fX, fY);
    }
    if (kScroll.bFeeds && FocUiMap::IsOpen())
    {
        if ((pMouse->m_uiPressedButtons & 1) != 0)
        {
            if (FocUiRadar::Covers(fX, fY))
            {
                RadarPress(fX, fY);
            }
            else
            {
                FocUiMap::HitTest((int)fX, (int)fY, 0);
            }
        }
        if ((pMouse->m_uiPressedButtons & 2) != 0)
        {
            FocUiMap::HitTest((int)fX, (int)fY, 1);
        }
        if (pMouse->m_dZ != 0)
        {
            Wheel(pMouse->m_dZ > 0 ? 1 : -1, -1);
        }
        FocUiMap::Pointer(fX, fY, (pMouse->m_uiReleasedButtons & 1) != 0);
    }
    else if (kScroll.bFeeds)
    {
        const bool bClick = (pMouse->m_uiPressedButtons & 1) != 0;
        const bool bModal = FocUi::PanelOpen();
        const int iWheel = bModal ? 0 : pMouse->m_dZ > 0 ? 1 : pMouse->m_dZ < 0 ? -1 : 0;
        bool bUi = bClick && FocUi::HitTest((int)fX, (int)fY, 0);
        if (bClick && !bModal)
        {
            bool bHandled = false;
            RedKeyboard* const pKeyboard = RedInputManager::GetKeyboard(0);
            const bool bCtrl = pKeyboard && (pKeyboard->IsKeyDown(DIK_LCONTROL) || pKeyboard->IsKeyDown(DIK_RCONTROL));
            const bool bShift = pKeyboard && (pKeyboard->IsKeyDown(DIK_LSHIFT) || pKeyboard->IsKeyDown(DIK_RSHIFT));
            bUi = FocUiFleet::Press(bUi ? FocUi::LastHit(&bHandled) : -1, fX, fY, bCtrl, bShift) || bUi;
        }
        if ((pMouse->m_uiPressedButtons & 2) != 0 && siDragFleet < 0 && !FocUiFleet::Dragging())
        {
            bool bHandled = false;
            FocUi::HitTest((int)fX, (int)fY, 1);
            if (!bModal)
            {
                FocUiFleet::RightClick(FocUi::LastHit(&bHandled), fX, fY);
            }
        }
        if ((bClick && !bUi) || iWheel)
        {
            const int iPicked = GalacticScene::Pick(fX, fY, uBackW, uBackH);
            int iMark = -2;
            const int iMarked = bClick && !bUi ? GalacticMarkers::PickCorruption(fX, fY, &iMark) : -1;
            if (iMarked >= 0 && iMark == -1)
            {
                LOG(LogEaw, Inform, "galactic press: corruption information of %s",
                    FocDatabase::Name(GalacticSim::Planet((unsigned int)iMarked).uType));
                FocUiCorrupt::OpenInfo((unsigned int)iMarked);
            }
            else if (bClick && !bUi)
            {
                GalacticFleetView::Spot kGround;
                const bool bSurface = GalacticFleetView::PickSurface(fX, fY, &kGround);
                const bool bAllied = bSurface && SurfaceAllied(kGround);
                if (bSurface && !bAllied)
                {
                    LOG(LogEaw, Inform, "galactic press: surface of %s is not allied (GUI_Bad_Sound)",
                        FocDatabase::Name(GalacticSim::Planet(kGround.uPlanet).uType));
                }
                GalacticFleetView::Spot kSpot;
                const bool bStack = !bAllied && GalacticFleetView::PickSpot(fX, fY, &kSpot) &&
                                    kSpot.eKind == GalacticFleetView::kSpotStack && kSpot.iFleet >= 0;
                GalacticFleetView::SelectFleet(bStack ? kSpot.iFleet : -1);
                const unsigned int uSpotFleet = bStack ? (unsigned int)kSpot.iFleet : 0;
                if (bStack && GalacticFleets::At(uSpotFleet).iOwner == GalacticSim::Local() &&
                    !GalacticFleets::At(uSpotFleet).bOnLeg &&
                    GalacticFleets::First(uSpotFleet) < GalacticSim::Objects())
                {
                    siDragFleet = kSpot.iFleet;
                    suDragSerial = GalacticFleets::At(uSpotFleet).uSerial;
                    suDragIcon = kSpot.uIndex;
                    sbDragLive = false;
                    sfDragX = fX;
                    sfDragY = fY;
                }
                else if (bAllied)
                {
                    siDragGround = (int)kGround.uPlanet;
                    sbGroundUnits = GroundDragStart(kGround);
                    sbGroundMoved = false;
                    sbDragLive = false;
                    sfDragX = fX;
                    sfDragY = fY;
                }
                if (!bAllied)
                {
                    Click(bStack ? (int)kSpot.uPlanet : iPicked);
                }
            }
            if (iWheel)
            {
                Wheel(iWheel, OverHud(fX, fY) ? -1 : iPicked);
            }
        }
        UpdateDrag(pMouse, fX, fY, uBackW, uBackH);
        FocUiFleet::Drag(fX, fY, (pMouse->m_uiReleasedButtons & 1) != 0, (pMouse->m_uiPressedButtons & 2) != 0);
    }
    if (bDialog)
    {
        FocUiRadar::Pointer(-1.0f, -1.0f);
    }
    if (pMouse && InputLive())
    {
        FocUiCard::Pointer(fX, fY,
                           kScroll.bFeeds && !FocUiMap::IsOpen() && siDragFleet < 0 && siDragGround < 0 &&
                               !FocUiFleet::Dragging());
    }
    GalacticScene::SetZoom(GalacticCamera::Blend(), GalacticCamera::LightBlend());
    GalacticCursor::Update(fSeconds);
}

void LogReferenceDraws()
{
    const unsigned int uSaved = GalacticRandom::State();
    const unsigned int uDraws = GalacticRandom::Draws();
    char acLine[256] = {};
    int iLen = 0;
    for (unsigned int i = 0; i < 16; ++i)
    {
        const int iWrote = snprintf(acLine + iLen, sizeof(acLine) - iLen, " %u", GalacticRandom::Next());
        if (iWrote < 0 || iWrote >= (int)sizeof(acLine) - iLen)
        {
            break;
        }
        iLen += iWrote;
    }
    LOG(LogEaw, Inform, "galactic random next%s", acLine);
    GalacticRandom::Restore(uSaved, uDraws);
    const unsigned int kauCounts[] = {1, 2, 3, 4, 5, 32767};
    iLen = 0;
    for (unsigned int i = 0; i < sizeof(kauCounts) / sizeof(kauCounts[0]); ++i)
    {
        const int iWrote = snprintf(acLine + iLen, sizeof(acLine) - iLen, " %u", GalacticRandom::Index(kauCounts[i]));
        if (iWrote < 0 || iWrote >= (int)sizeof(acLine) - iLen)
        {
            break;
        }
        iLen += iWrote;
    }
    LOG(LogEaw, Inform, "galactic random index%s state %u", acLine, GalacticRandom::State());
    GalacticRandom::Restore(uSaved, uDraws);
}

long long ClockMicroseconds()
{
    const unsigned long long uValue = GameState::GetSystemTimeBase()->_iValue;
    if (!sbClockMarked)
    {
        sbClockMarked = true;
        suClockValue = uValue;
        suClockRemainder = 0;
        return 0;
    }
    const unsigned long long uPerSecond = PblTimeBase::_iTicksPerSecond << PblTimeBase::TICK_SHIFT;
    unsigned long long uDelta = uValue > suClockValue ? uValue - suClockValue : 0;
    suClockValue = uValue;
    if (uDelta > uPerSecond / 10)
    {
        uDelta = uPerSecond / 10;
        suClockRemainder = 0;
    }
    const unsigned long long uScaled = uDelta * 1000000ull + suClockRemainder;
    if (!GalacticClock::DriverHeld())
    {
        suClockRemainder = uScaled % uPerSecond;
    }
    return (long long)(uScaled / uPerSecond);
}

const unsigned int kMaxTimedSteps = 64;
const unsigned int kShownSteps = 3;
const long long kStallMs = 200;

struct TimedStep
{
    const char* pcName;
    long long iTicks;
};

struct TickTimes
{
    TimedStep akSteps[kMaxTimedSteps];
    unsigned int uSteps;
    unsigned int uCurrent;
    long long iLast;
};

TickTimes skTimes;

long long WallTicks()
{
    LARGE_INTEGER kNow;
    QueryPerformanceCounter(&kNow);
    return kNow.QuadPart;
}

double WallMs(long long iTicks)
{
    LARGE_INTEGER kRate;
    QueryPerformanceFrequency(&kRate);
    return (double)iTicks * 1000.0 / (double)kRate.QuadPart;
}

double ProcessMs()
{
    FILETIME akTimes[4];
    if (!GetProcessTimes(GetCurrentProcess(), &akTimes[0], &akTimes[1], &akTimes[2], &akTimes[3]))
    {
        return 0.0;
    }
    unsigned long long uTotal = 0;
    for (int i = 2; i < 4; ++i)
    {
        uTotal += ((unsigned long long)akTimes[i].dwHighDateTime << 32) | akTimes[i].dwLowDateTime;
    }
    return (double)uTotal / 10000.0;
}

void CloseStep()
{
    const long long iNow = WallTicks();
    if (skTimes.uCurrent < skTimes.uSteps)
    {
        skTimes.akSteps[skTimes.uCurrent].iTicks += iNow - skTimes.iLast;
    }
    skTimes.iLast = iNow;
}

void TimeStep(const char* pcStep)
{
    CloseStep();
    unsigned int i = 0;
    while (i < skTimes.uSteps && strcmp(skTimes.akSteps[i].pcName, pcStep) != 0)
    {
        ++i;
    }
    if (i == skTimes.uSteps && i < kMaxTimedSteps)
    {
        const TimedStep kStep = {pcStep, 0};
        skTimes.akSteps[skTimes.uSteps++] = kStep;
    }
    skTimes.uCurrent = i;
}

void UpdateSim()
{
    skTimes.uSteps = 0;
    skTimes.uCurrent = kMaxTimedSteps;
    const double dProcess = ProcessMs();
    const long long iStart = WallTicks();
    if (!GalacticSim::Update(ClockMicroseconds()))
    {
        return;
    }
    CloseStep();
    const double dWall = WallMs(skTimes.iLast - iStart);
    if (dWall <= (double)kStallMs)
    {
        return;
    }
    char acSteps[256] = "";
    int iLen = 0;
    for (unsigned int n = 0; n < kShownSteps && n < skTimes.uSteps; ++n)
    {
        TimedStep* pLongest = skTimes.akSteps;
        for (unsigned int i = 1; i < skTimes.uSteps; ++i)
        {
            pLongest = skTimes.akSteps[i].iTicks > pLongest->iTicks ? &skTimes.akSteps[i] : pLongest;
        }
        const int iWrote = snprintf(acSteps + iLen, sizeof(acSteps) - iLen, " %s %.1f", pLongest->pcName,
                                    WallMs(pLongest->iTicks));
        if (iWrote < 0 || iWrote >= (int)sizeof(acSteps) - iLen)
        {
            break;
        }
        iLen += iWrote;
        pLongest->iTicks = -1;
    }
    LOG(LogEaw, Inform, "galactic slow tick frame %u: wall %.1f ms, process CPU %.1f ms, longest steps (ms)%s",
        GalacticClock::SyncFrame(), dWall, ProcessMs() - dProcess, acSteps);
}

void BeginSim()
{
    sbClockMarked = false;
    suOwnerSerial = 0;
    suOrbitSerial = 0;
    suRefreshes = 0;
    RedLog::ResetRepeats();
    const unsigned int uSeed = gSeedSet ? gSeed : (unsigned int)time(0);
    const bool bVerbose = gUiDumpDir[0] != 0;
    FocLuaContrast::Load();
    if (!GalacticSim::Begin(spStart, uSeed, (unsigned int)gEawSpeed, bVerbose))
    {
        Fail(5);
        return;
    }
    GalacticSim::SetStepObserver(TimeStep);
    FocLuaScoring::Open(sacCampaign);
    FocLuaStory::Open();
    if (!FocLuaPlans::Open(spStart))
    {
        LOG(LogEaw, Warning, "the AI scripts cannot run, the computer factions stay passive");
    }
    FocUiScore::Seed(gSeedSet, uSeed);
    if (UiDump::GalacticDriving())
    {
        GalacticClock::SetDriverHold(true);
    }
    LOG(LogEaw, Inform, "galactic seed %u (%s)", uSeed, gSeedSet ? "from -seed" : "from the time");
    if (bVerbose)
    {
        LogReferenceDraws();
    }
}

void FreeData()
{
    FocLuaPlans::Close();
    FocLuaStory::Close();
    FocLuaScoring::Close();
    GalacticSim::End();
    GalacticAutoResolve::EndContrast();
    if (spStart)
    {
        EawFree(spStart);
        spStart = 0;
    }
    FocLua::Close();
    FocFont::Unload();
    FocText::Unload();
    FocDatabase::Unload();
    FocVfs::Unmount();
}

}

void GameState::GalacticState::Enter()
{
    GameMemory::BuildGalacticHeaps();
    EawSetAllocator(EawDataAlloc, EawDataFree);
    sbFailed = false;
    suEawFailures = 0;
    memset(sacCampaign, 0, sizeof(sacCampaign));
    spcLanguage = "";
    RedSetCurrentHeap(GameMemory::ApplicationHeap);
    OneTimeInit();
    RedSetCurrentHeap(GameMemory::RunTimeHeap);
    SetIgnoreNextUpdate(true);

    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile)
    {
        pProfile->mPCOptions.ApplyPreLoadSettings();
    }

    RedTexture::Init();
    RedRenderer::Init();
    if (LoadData())
    {
        BuildScene();
        if (!sbFailed)
        {
            BeginSim();
        }
        if (!sbFailed)
        {
            FocUi::Build(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight,
                         GalacticSim::Local());
            FocUiSlice::Build();
            FocUiCorrupt::Build();
            FocUiCovert::Build();
            FocUiBar::Build();
            FocUiTray::Build();
            FocUiFleet::Build();
            FocUiRadar::Build(OnRadar);
            FocUiHeroBar::Build(OnHeroSlot);
            FocUiCard::Build();
            FocDialog::Load();
            FocUiLog::Build();
            FocUiMap::Build();
            FocUiStoryText::Build();
            GalacticFleetView::Build();
        }
    }
    GameMemory::ReleaseTempHeap();
    RedHeapCapCloseWindow();
    if (gUiDumpDir[0] && RedInputManager::GetMouse(0))
    {
        RedInputManager::GetMouse(0)->SetCursorPos((int)RedInterfaceScreen::GetScreenWidth() / 2,
                                                   (int)RedInterfaceScreen::GetScreenHeight() / 2);
    }
    sbEscapeDown = true;
    sbHomeDown = true;
    sbTabDown = true;
    siHome = spStart->uLocal < spStart->uPlayers ? spStart->akPlayers[spStart->uLocal].iHome : -1;
    MarkStateStart();
    LOG(LogEaw, Inform, "galactic enter: %ux%u", RedRenderer::m_d3dpp.BackBufferWidth,
        RedRenderer::m_d3dpp.BackBufferHeight);
}

void GameState::GalacticState::Update(float, float fSystemDeltaTime)
{
    if (gUiDumpDir[0])
    {
        UiDump::TickGalactic();
    }

    RedKeyboard* const pKeyboard = RedInputManager::GetKeyboard(0);
    pKeyboard->Update(fSystemDeltaTime);
    if (sbFailed || suEawFailures)
    {
        LOG(LogEaw, Error, "galactic: leaving after a load or allocation failure");
        Fail(5);
        SetState(kShellStateHash);
        return;
    }
    const bool bEscape = pKeyboard->IsKeyDown(DIK_ESCAPE);
    if (bEscape && !sbEscapeDown && (sbDragLive || FocUiFleet::Dragging()))
    {
        CancelDrag("escape");
        FocUiFleet::Drag(0.0f, 0.0f, false, true);
    }
    else if (bEscape && !sbEscapeDown && FocUiMap::Dragging())
    {
        FocUiMap::CancelDrag();
    }
    else if (bEscape && !sbEscapeDown && FocUiLog::PlanetInfoOpen())
    {
        FocUiLog::ClosePlanetInfo();
    }
    else if (bEscape && !sbEscapeDown && FocUiLog::IsOpen())
    {
        FocUiLog::Close();
    }
    else if (bEscape && !sbEscapeDown && !FocUiStory::Close() && !FocUiSummary::Continue())
    {
        LOG(LogEaw, Inform, "galactic escape%s: returning to the shell (entered from %s)",
            FocUiScore::Open() ? " from the campaign score" : "", sbFromShell ? "the shell" : "the command line");
        SetState(kShellStateHash);
    }
    sbEscapeDown = bEscape;
    UpdateInput(fSystemDeltaTime);
    UpdateSim();
    const bool bEnter = pKeyboard->IsKeyDown(DIK_RETURN) || pKeyboard->IsKeyDown(DIK_NUMPADENTER);
    const bool bSpace = pKeyboard->IsKeyDown(DIK_SPACE);
    const bool bTab = pKeyboard->IsKeyDown(DIK_TAB);
    if (bTab && !sbTabDown && InputLive() && !FocDialog::OpenCount() && !FocUi::PanelOpen())
    {
        FocUiBar::OpenStory();
    }
    sbTabDown = bTab;
    FocUiStory::Update(fSystemDeltaTime, bEnter, bSpace);
    FocUiSummary::Update(bEnter, bSpace);
    FocUiScore::Update(bEnter, bSpace);
    if (FocUiScore::Quitting())
    {
        LOG(LogEaw, Inform, "galactic score quit: returning to the shell (entered from %s)",
            sbFromShell ? "the shell" : "the command line");
        SetState(kShellStateHash);
    }
    const bool bOwners = GalacticSim::OwnerSerial() != suOwnerSerial;
    const bool bOrbits = GalacticFleets::OrbitSerial() != suOrbitSerial;
    if (bOwners || bOrbits)
    {
        suOwnerSerial = GalacticSim::OwnerSerial();
        suOrbitSerial = GalacticFleets::OrbitSerial();
        if (GalacticStory::FirstOrDoubling(suRefreshes, GalacticStory::kShownLines))
        {
            LOG(LogEaw, Inform,
                "galactic %s changed (owner serial %u, orbit serial %u), refreshing the map colours (%u so far)",
                bOwners && bOrbits ? "owners and orbits" : bOwners ? "owners" : "orbits", suOwnerSerial, suOrbitSerial,
                suRefreshes);
        }
        GalacticScene::RefreshOwners();
    }
    GalacticScene::Update(fSystemDeltaTime);
    GalacticFleetView::Update(fSystemDeltaTime);
    FocUiBar::Update(fSystemDeltaTime);
    FocUiTray::Update();
    FocUiFleet::Update();
    FocUiHeroBar::Update(fSystemDeltaTime);
    FocUiSlice::Update();
    FocUiCorrupt::Update();
    FocUiCovert::Update();
    FocUiRadar::Update(fSystemDeltaTime);
    FocUiCard::Update(fSystemDeltaTime);
    FocUiLog::Update(fSystemDeltaTime);
    FocUiMap::Update(fSystemDeltaTime);
    FocUiStoryText::Update(fSystemDeltaTime);

    if (!RedRenderer::BeginFrame())
    {
        return;
    }
    RedRenderer::pcClear(7, RedColor::BLACK, 1.0f, 0);
    RedGetBackend().BeginScene();
    if (!FocUiScore::Open())
    {
        GalacticScene::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
        GalacticFleetView::Draw(GalacticScene::ViewProjection(), RedRenderer::m_d3dpp.BackBufferWidth,
                                RedRenderer::m_d3dpp.BackBufferHeight);
        if (!FocUiMap::IsOpen())
        {
            FocUiFleet::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
        }
        FocUiStoryText::DrawLines(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
        if (FocUiMap::IsOpen())
        {
            FocUiMap::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiStoryText::DrawObjectives(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiRadar::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiCard::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
        }
        else
        {
            FocUiStoryText::DrawObjectives(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUi::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiBar::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiRadar::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiHeroBar::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiTray::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiFleet::DrawTop(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiCard::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiSlice::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiCorrupt::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
            FocUiCovert::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
        }
    }
    FocDialog::Draw(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    if (!FocUiScore::Open())
    {
        FocUiCard::DrawCards(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    }
    RedGetBackend().EndScene();
    RedRenderer::EndFrame();
}

void GameState::GalacticState::Exit()
{
    GalacticCleanup();
}

void GameState::GalacticCleanup()
{
    RedInputManager::ClearSynthetic();
    GalacticCursor::Release();
    UiDump::EndGalacticWidgets();
    FocUiScore::Release();
    FocUiStory::Release();
    FocUiStoryText::Release();
    FocUiSummary::Release();
    FocUiMap::Release();
    FocUiLog::Release();
    FocDialog::Release();
    FocUiCard::Release();
    FocUiHeroBar::Release();
    FocUiRadar::Release();
    FocUiFleet::Release();
    FocUiTray::Release();
    FocUiBar::Release();
    FocUi::Release();
    GalacticFleetView::Release();
    GalacticScene::Release();
    GalacticMaterial::Shutdown();
    FreeData();
    RedHeapStats kStats;
    if (GameMemory::EawDataHeap && RedGetHeapStats(GameMemory::EawDataHeap, &kStats))
    {
        LOG(LogMemory, Inform,
            "heap EawData exit used %u bytes peak %u KB cap %u KB failed %u campaign %s language %s", kStats.uUsed,
            kStats.uPeak / 1024, kStats.uCap / 1024, kStats.uFailed, sacCampaign[0] ? sacCampaign : "none",
            spcLanguage[0] ? spcLanguage : "none");
        if (kStats.uUsed)
        {
            LOG(LogMemory, Error, "heap EawData: %u bytes still allocated after the galactic data was freed",
                kStats.uUsed);
        }
    }
    GalacticCensus::Init();
    RedTexture::Cleanup();
    RedRenderer::Cleanup();
    RedMemoryReport::LogMemReport("galactic exit");
    MemoryPool::DestroyAll();
    LOG(LogEaw, Inform, "galactic exit");
}

bool GameState::EnterGalacticFromShell()
{
    if (GetState() != kShellStateHash || !FocInstall::Root())
    {
        return false;
    }
    sbFromShell = true;
    SetState(kGalacticStateHash);
    return true;
}
