#pragma once

#include "EawFL/GalacticAiData.h"

namespace GalacticAiReach
{
bool Begin();
void End();
bool Usable(int iPlayer, unsigned int uPlanet);
void Refresh(int iPlayer);
unsigned int Sites(int iPlayer, unsigned int uTarget, GalacticAiData::Reach eReach, const unsigned short** ppOut);
}
