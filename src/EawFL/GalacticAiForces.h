#pragma once

#include "EawFL/FocCampaign.h"
#include "EawFL/GalacticAutoResolve.h"

namespace GalacticAiForces
{
enum Side
{
    kFriendly,
    kEnemy
};

enum Layer
{
    kSpace,
    kGround,
    kLayers
};

bool Begin(const FocCampaign::Start& kStart);
void End();
bool Related(int iPlayer, Side eSide, int iOwner);
unsigned int Presence(unsigned int uPlanet, Layer eLayer);
bool PlanetTotal(int iPlayer, Side eSide, Layer eLayer, unsigned int uPlanet, GalacticAutoResolve::Mask uMask,
                 double* pdOut);
double StationPower(int iPlayer, Side eSide, unsigned int uPlanet);
bool PlayerTotal(int iOwner, Layer eLayer, GalacticAutoResolve::Mask uMask, double* pdOut);
}
