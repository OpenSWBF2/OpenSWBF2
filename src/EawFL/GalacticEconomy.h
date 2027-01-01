#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticEconomy
{
struct Term
{
    const char* pcLabel;
    FocDatabase::Object uType;
    float fValue;
};

struct Source
{
    unsigned int uObject;
    FocDatabase::Object uType;
    unsigned int uAbility;
    float fIncome;
    bool bMining;
};

const unsigned int kPlanetSourceObject = 0xFFFFFFFFu;

bool Begin();
void End();
void ServiceGambling();
void Fiscal();
float PlanetIncome(unsigned int uPlanet);
float PlanetSourceIncome(unsigned int uPlanet, bool* pbFound);
float PlanetGross(unsigned int uPlanet);
float SiphonedFrom(unsigned int uPlanet, int iPlayer);
float PlayerIncome(int iPlayer);
float Cap(int iPlayer);
void AdjustCredits(int iPlayer, float fAmount);
void RefreshCaps();
void Rebind(unsigned int uPlanet, int iOldOwner, int iNewOwner);
unsigned int Cycle();
unsigned int PipLevel();
float Curve(float fControl);
unsigned int PlanetTerms(unsigned int uPlanet, Term* pOut, unsigned int uMax);
bool SummaryIncome(unsigned int uPlanet, float* pfBasic, float* pfTrade, Source* pOut, unsigned int uMax,
                   unsigned int* puSources);
}
