#pragma once

#include "GalacticMaterial.h"
#include "EawFL/FocCampaign.h"

class RedTexture;

namespace GalacticScene
{
struct Stats
{
    unsigned int uPlanets;
    unsigned int uInstances;
    unsigned int uModels;
    unsigned int uIdle;
    unsigned int uPlanetsDrawn;
    unsigned int uSubsDrawn;
};

bool Build(const FocCampaign::Start& kStart);
void Release();
void Update(float fDeltaSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
const Stats& GetStats();

void SetSelected(int iPlanet);
void RefreshOwners();
int GetSelected();
const GalacticMath::Matrix& ViewProjection();
bool PlanetBounds(float afMin[2], float afMax[2]);
float FocusRadius(int iPlanet);
int Pick(float fX, float fY, unsigned int uWidth, unsigned int uHeight);
void SetZoom(float fBlend, float fLight);
int AddModel(const char* pcName);
void DrawModel(int iModel, const GalacticMath::Matrix& kRoot, const float afTeam[3]);
float PlanetExtentX(unsigned int uPlanet);
RedTexture* Portrait(unsigned int uPlanet, unsigned int uSize);
}
