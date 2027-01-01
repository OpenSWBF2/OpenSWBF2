#pragma once

#include "EawFL/FocDatabase.h"
#include "EawFL/GalacticTech.h"

namespace FocAlo
{
struct Model;
}

namespace GalacticMaterial
{
struct PrimVertex;
}

class RedTexture;

namespace FocUi
{
enum Kind
{
    kShell,
    kText,
    kButton,
    kToggle,
    kTab,
    kSlot,
    kQueue,
    kPip,
    kIcon,
    kPanel,
    kList,
    kScroll
};

struct Widget
{
    char acName[96];
    unsigned int uKind;
    int aiRect[4];
    float afOrigin[2];
    bool bVisible;
    bool bEnabled;
    bool bSelected;
    bool bHovered;
    wchar_t acText[64];
    FocDatabase::Object uType;
    float fPrice;
    const char* pcReason;
    float fProgress;
    unsigned int uEntries;
    bool bSpot;
    int iFleetSerial;
    int iOwner;
    unsigned int uSlot;
    char acFleets[48];
    char acGroups[160];
    char acObjects[160];
    bool bAbility;
    unsigned int uAbility;
    int iActor;
    bool bAbilityEnabled;
    const char* pcAbilityReason;
};

typedef void (*Handler)(int iWidget, int iButton);

struct MeshLayout
{
    float afRect[4];
    float afOrigin[2];
    bool bArt;
    GalacticMaterial::PrimVertex* pArt;
    unsigned int uArtTriangles;
    RedTexture* pTexture;
    float afTint[4];
    bool bAdditive;
    bool bOpaque;
    float afScroll[2];
};

bool Build(unsigned int uWidth, unsigned int uHeight, int iLocalPlayer);
void Release();
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton);
bool HitTestRange(int iX, int iY, int iButton, unsigned int uFirst, unsigned int uEnd);
int Pick(int iX, int iY, unsigned int uFirst, unsigned int uEnd);
bool Reserve(unsigned int uMore);
unsigned int Count();
const Widget& At(unsigned int uWidget);
const char* KindName(unsigned int uKind);
int Find(const char* pcName);
void SetText(int iWidget, const wchar_t* pcText);
void SetVisible(int iWidget, bool bVisible);
void SetAbove(int iWidget);
void SetLayer(unsigned int uFirst, unsigned int uEnd);
void ClearLayer();
void SetEnabled(int iWidget, bool bEnabled);
void SetSelected(int iWidget, bool bSelected);
void SetHovered(int iWidget);
int Hovered();
bool Covers(int iX, int iY);
bool HelpOrigin(float afOut[2]);
const unsigned int kFilterCredits = 1;
const unsigned int kFilterLevels = 2;
const unsigned int kFilterStatus = 4;
const unsigned int kFilterHeroes = 8;
unsigned int Filters();
void SetHandler(int iWidget, Handler pfnHandler);
bool PanelOpen();
bool PanelBlocked();
void AnswerOffer(unsigned int uCommand, unsigned int uActor, unsigned int uOffer, unsigned int uChoice);
unsigned int Hits();
int LastHit(bool* pbHandled);
void SetScrollClock(float fSeconds);
bool ScrollOffset(const char* pcMesh, float afOut[2], float afRate[2]);
float Scale();
float PanelScale();
bool GuiOrigin(int iWidget, float afOut[2]);
bool Layout(const FocAlo::Model& kModel, MeshLayout* pOut, float* pfBoneOrigins);
int AddWidget(const char* pcName, unsigned int uKind, const float afRect[4], const float afOrigin[2], bool bVisible,
              bool bCentred = false);
void Place(unsigned int uWidth, unsigned int uHeight);
void SetGuiRect(int iWidget, const float afRect[4], const float afOrigin[2]);
void SetRecord(int iWidget, FocDatabase::Object uType, float fPrice, const char* pcReason, float fProgress,
               unsigned int uEntries);
void SetRecord(int iWidget, int iFleetSerial, int iOwner, unsigned int uSlot, const char* pcFleets, const char* pcGroups);
void SetScreenRect(int iWidget, const float afRect[4]);
void SetObjects(int iWidget, const char* pcObjects);
void SetAbility(int iWidget, unsigned int uAbility, int iActor, bool bEnabled, const char* pcReason);
}

namespace FocUiTray
{
void Build();
void Update();
void Draw(unsigned int uWidth, unsigned int uHeight);
void Release();
}

namespace FocUiSlice
{
void Build();
void Release();
void Update();
bool OpenSlice(int iPlayer, FocDatabase::Object uType, unsigned int uPlanet);
bool OpenType(const char* pcType, const char* pcPlanet);
void Close();
bool IsOpen();
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton, int* piWidget, bool* pbHandled);
unsigned int Rows();
const GalacticTech::SliceOption& Row(unsigned int uRow);
int HoverRow(int iX, int iY, int* piWidget);
bool NeutralizeState(unsigned int* puPlanet, unsigned int* puOptions, unsigned int* puShown);
}

namespace FocUiCovert
{
const unsigned int kSabotage = 0;
const unsigned int kMarket = 1;
const unsigned int kHack = 2;

void Build();
void Release();
void Update();
void Close();
bool IsOpen();
bool State(unsigned int uKind, unsigned int* puPlanet, unsigned int* puRows, unsigned int* puUsable);
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton, int* piWidget, bool* pbHandled);
int HoverRow(int iX, int iY, int* piWidget);
FocDatabase::Object RowType(unsigned int uRow);
bool MarketOpen();
bool MarketTip(unsigned int uRow, FocDatabase::Node* puItem, FocDatabase::Object* puFaction, unsigned int* puTech);
bool TipAnchor(unsigned int uWidth, unsigned int uHeight, float afOut[2]);
}

namespace FocUiCorrupt
{
const unsigned int kTipNone = 0;
const unsigned int kTipChoice = 1;
const unsigned int kTipMission = 2;
const unsigned int kTipUnit = 3;
const unsigned int kTipPlanet = 4;

struct Tip
{
    unsigned int uKind;
    int iType;
    FocDatabase::Object uType;
};

void Build();
void Release();
void Update();
bool OpenInfo(unsigned int uPlanet);
void Close();
bool IsOpen();
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton, int* piWidget, bool* pbHandled);
bool Hover(int iX, int iY, int* piWidget, Tip* pOut);
bool State(unsigned int* puPlanet, bool* pbInfo, unsigned int* puRows, unsigned int* puEnabled);
bool Choice(unsigned int uColumn, int* piType, char* acBriefing, size_t uSize);
bool TipAnchor(unsigned int uWidth, unsigned int uHeight, float afOut[2]);
bool ConstantToken(const char* pcTag, unsigned int uIndex, char* acOut, size_t uSize);
}

namespace FocUiFleet
{
void Build();
void Update();
void Draw(unsigned int uWidth, unsigned int uHeight);
void DrawTop(unsigned int uWidth, unsigned int uHeight);
void Release();
bool Shown();
int Planet();
int CellFleet(int iWidget);
unsigned int CellObjects(int iWidget, unsigned int* puOut, unsigned int uMax);
bool Press(int iWidget, float fX, float fY, bool bCtrl, bool bShift);
void Hover(int iWidget);
void Drag(float fX, float fY, bool bReleased, bool bCancel);
bool Dragging();
void RightClick(int iWidget, float fX, float fY);
}

namespace FocUiBar
{
void Build();
void OpenStory();
void Update(float fSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
void Release();
}
