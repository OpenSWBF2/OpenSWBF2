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
    kPanel
};

struct Widget
{
    char acName[48];
    unsigned int uKind;
    int aiRect[4];
    float afOrigin[2];
    bool bVisible;
    bool bEnabled;
    bool bSelected;
    wchar_t acText[64];
    FocDatabase::Object uType;
    float fPrice;
    const char* pcReason;
    float fProgress;
    unsigned int uEntries;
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
};

bool Build(unsigned int uWidth, unsigned int uHeight, int iLocalPlayer);
void Release();
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton);
unsigned int Count();
const Widget& At(unsigned int uWidget);
const char* KindName(unsigned int uKind);
int Find(const char* pcName);
void SetText(int iWidget, const wchar_t* pcText);
void SetVisible(int iWidget, bool bVisible);
void SetEnabled(int iWidget, bool bEnabled);
void SetSelected(int iWidget, bool bSelected);
const unsigned int kFilterCredits = 1;
const unsigned int kFilterLevels = 2;
const unsigned int kFilterStatus = 4;
const unsigned int kFilterHeroes = 8;
unsigned int Filters();
void SetHandler(int iWidget, Handler pfnHandler);
unsigned int Hits();
int LastHit(bool* pbHandled);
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
bool OpenSlice(unsigned int uHero, unsigned int uPlanet);
bool OpenSlice(int iPlayer, FocDatabase::Object uType, unsigned int uPlanet);
bool OpenType(const char* pcType, const char* pcPlanet);
void Close();
bool IsOpen();
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton, int* piWidget, bool* pbHandled);
unsigned int Rows();
const GalacticTech::SliceOption& Row(unsigned int uRow);
}

namespace FocUiBar
{
void Build();
void Update(float fSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
void Release();
}
