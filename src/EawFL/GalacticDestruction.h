#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticDestruction
{
bool HasPlanetDestruction(FocDatabase::Object uType);
bool Destroyer(unsigned int uFleet);
bool Allowed(unsigned int uFleet, unsigned int uPlanet);
bool Activate(int iSender, unsigned int uFleet, unsigned int uPlanet);
bool Deploy(unsigned int uObject, unsigned int uPlanet);
void Arrived(unsigned int uFleet, unsigned int uPlanet, int iPending);
void DestroyPlanet(unsigned int uPlanet, int iActor);
}
