#pragma once

namespace GalacticPolitics
{
int Controller(unsigned int uPlanet, unsigned int* puBy);
float Goal(unsigned int uPlanet, int iController, unsigned int uBy, bool bTrade);
float Rate(unsigned int uPlanet, bool* pbProtected);
void Service(unsigned int uPlanet);
void ForceOwner(unsigned int uPlanet, int iOwner, float fControl);
int NeutralPlayer();
const char* ByName(unsigned int uBy);
unsigned int Captured(int iPlayer);
}
