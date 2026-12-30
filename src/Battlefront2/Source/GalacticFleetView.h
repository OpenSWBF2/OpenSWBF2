#pragma once

#include "GalacticMaterial.h"

namespace GalacticFleetView
{
const unsigned int kMaxIconFleets = 16;

struct Icon
{
    unsigned int uPlanet;
    unsigned int uIndex;
    unsigned int auFleets[kMaxIconFleets];
    unsigned int uFleets;
    unsigned int uCount;
    int iRepresentative;
    float afRect[4];
    bool bShown;
};

enum SpotKind
{
    kSpotNone,
    kSpotStack,
    kSpotSlot,
    kSpotSurface,
    kSpotSpecial
};

struct Spot
{
    SpotKind eKind;
    unsigned int uPlanet;
    unsigned int uIndex;
    int iFleet;
    float afRect[4];
};

bool Build();
void Release();
void Update();
void Draw(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight);
unsigned int Icons(const Icon** ppOut);
int Representative(const unsigned int* puFleets, unsigned int uFleets, bool bHeroFirst);
bool PickSpot(float fX, float fY, Spot* pOut);
bool FindSpot(SpotKind eKind, unsigned int uPlanet, unsigned int uIndex, Spot* pOut);
bool Special(unsigned int uCode, unsigned int* puCommand, const char** ppcName);
int SelectedFleet();
void SelectFleet(int iFleet);
void SetBand(int iFleet, float fX, float fY, int iPicked, unsigned int uWidth, unsigned int uHeight);
void SetGroundBand(int iPlanet);
}
