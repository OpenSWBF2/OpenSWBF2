#pragma once

#include "GalacticMaterial.h"
#include "EawFL/FocCampaign.h"

namespace GalacticMarkers
{
struct Stats
{
    unsigned int uPlanets;
    unsigned int uLabels;
    unsigned int uRings;
    unsigned int uLabelsDrawn;
    unsigned int uRingsDrawn;
};

bool Build(const FocCampaign::Start& kStart, unsigned int uWidth, unsigned int uHeight);
void Release();
void Draw(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight, int iSelected,
          bool bSelectionShown);
bool OwnerColor(const FocCampaign::Start& kStart, unsigned int uPlanet, float afRgb[3]);
const Stats& GetStats();
}
