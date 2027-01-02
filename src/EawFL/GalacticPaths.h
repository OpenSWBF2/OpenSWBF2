#pragma once

namespace GalacticPaths
{
const unsigned int kMaxLinks = 16384;

struct Link
{
    unsigned int uTo;
    int iRoute;
    float fCost;
};

typedef bool (*CanEnter)(unsigned int uPlanet, void* pUser);
typedef float (*Penalty)(unsigned int uPlanet, void* pUser);

bool Build();
void End();
unsigned int Links(unsigned int uPlanet, const Link** ppOut);
float MaxFactor();
float RouteFactor(int iRoute);
bool Restricted(unsigned int uPlanet);
unsigned int FindPath(unsigned int uFrom, unsigned int uTo, CanEnter pfnEnter, Penalty pfnPenalty, void* pUser,
                      unsigned int* puOut, unsigned int uMax);
unsigned int HumanPath(unsigned int uFleet, unsigned int uTo, unsigned int* puOut, unsigned int uMax);
bool HostilePresence(unsigned int uPlanet, int iOwner);
unsigned int HumanReach(unsigned int uFleet, bool* pbOut, unsigned int uMax);
unsigned int HumanReachFrom(int iOwner, unsigned int uFrom, bool bStealth, bool* pbOut, unsigned int uMax);
bool Barred(unsigned int uFleet, unsigned int uTo);
bool AllStealth(unsigned int uFleet);
}
