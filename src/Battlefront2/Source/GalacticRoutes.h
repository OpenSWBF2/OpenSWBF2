#pragma once

#include "GalacticMaterial.h"
#include "EawFL/FocCampaign.h"

namespace GalacticRoutes
{
struct Stats
{
    unsigned int uRoutes;
    unsigned int uGated;
    unsigned int uDrawn;
    unsigned int uSparkRoutes;
};

bool Build(const FocCampaign::Start& kStart);
void Refresh(const FocCampaign::Start& kStart);
void Release();
void Update(float fDeltaSeconds);
void SetZoom(float fZoom);
void Draw(const GalacticMath::Matrix& kViewProjection);
const Stats& GetStats();
void Segment(const float afA[3], const float afB[3], float fWidth, unsigned int uColor,
             GalacticMaterial::PrimVertex* pOut);
}
