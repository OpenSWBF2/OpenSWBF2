#pragma once

#include "GalacticMaterial.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"

namespace GalacticMarkers
{
struct Stats
{
    unsigned int uPlanets;
    unsigned int uLabels;
    unsigned int uRings;
    unsigned int uLabelsDrawn;
    unsigned int uRingsDrawn;
    unsigned int uWeather;
    unsigned int uWeatherDrawn;
    unsigned int uAbility;
    unsigned int uAbilityDrawn;
    unsigned int uValues;
    unsigned int uValuesDrawn;
    unsigned int uPipPlanetsDrawn;
    unsigned int uPipsDrawn;
};

bool Build(const FocCampaign::Start& kStart, unsigned int uWidth, unsigned int uHeight);
void Release();
void Draw(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight, int iSelected,
          bool bSelectionShown);
bool OwnerColor(const FocCampaign::Start& kStart, unsigned int uPlanet, float afRgb[3]);
const char* Owner(const FocCampaign::Start& kStart, unsigned int uPlanet);
bool Discovered(unsigned int uPlanet);
bool OwnerKnown(unsigned int uPlanet);
int ApparentOwner(unsigned int uPlanet);
const char* DisplayOwner(const FocCampaign::Start& kStart, unsigned int uPlanet);
void Refresh();
const Stats& GetStats();
FocDatabase::Node Component(const char* pcName);
const unsigned int kMaxPlanetName = 128;
unsigned int PlanetName(const FocCampaign::Planet& kPlanet, wchar_t acOut[kMaxPlanetName]);
bool ScreenPoint(const GalacticMath::Matrix& kViewProjection, const float afPos[3], unsigned int uWidth,
                 unsigned int uHeight, float afOut[2]);
void ScreenQuad(float fX, float fY, float fW, float fH, const float afUv[4], unsigned int uColor,
                GalacticMaterial::PrimVertex* pOut);
int PickLabel(float fX, float fY);
int PickWeather(float fX, float fY);
int PickAbility(float fX, float fY);
int PickCorruption(float fX, float fY, int* piType);
const char* AbilityIcon(unsigned int uPlanet, bool* pbDrawn);
void Pips(unsigned int uPlanet, int aiCounts[2], int aiCaps[2]);
void LevelsKnown(unsigned int uPlanet, bool* pbSpace, bool* pbGround);
double VisibleIncome(unsigned int uPlanet, bool* pbKnown);
}
