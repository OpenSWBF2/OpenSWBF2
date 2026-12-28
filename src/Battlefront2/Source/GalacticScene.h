#pragma once

#include "EawFL/FocCampaign.h"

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
bool PlanetBounds(float afMin[2], float afMax[2]);
float FocusRadius(int iPlanet);
int Pick(float fX, float fY, unsigned int uWidth, unsigned int uHeight);
void SetZoom(float fBlend, float fLight);
}
