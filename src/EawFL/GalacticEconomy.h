#pragma once

namespace GalacticEconomy
{
void Begin();
void Fiscal();
float PlanetIncome(unsigned int uPlanet);
float PlayerIncome(int iPlayer);
float Cap(int iPlayer);
void AdjustCredits(int iPlayer, float fAmount);
void RefreshCaps();
void Rebind(unsigned int uPlanet, int iOldOwner, int iNewOwner);
unsigned int Cycle();
unsigned int PipLevel();
float Curve(float fControl);
}
