#pragma once

#include "EawFL/GalacticAiData.h"

namespace GalacticAiReach
{
bool Begin();
void End();
bool Usable(int iPlayer, unsigned int uPlanet);
float Toll(int iPlayer, unsigned int uPlanet, GalacticAiData::Reach eReach);
void Refresh(int iPlayer);
void Connect(int iPlayer);
double IslandShare(int iPlayer);
bool Connects(int iPlayer, unsigned int uPlanet, bool bLargest);
unsigned int Sites(int iPlayer, unsigned int uTarget, GalacticAiData::Reach eReach, const unsigned short** ppOut);
}
