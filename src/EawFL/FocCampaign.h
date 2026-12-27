#pragma once

#include "EawFL/FocDatabase.h"

namespace FocCampaign
{
const unsigned int kMaxPlanets = 512;
const unsigned int kMaxRoutes = 2048;
const unsigned int kMaxPlayers = 16;

struct Planet
{
    FocDatabase::Object uType;
    float afPos[3];
    bool bBackground;
    bool bSelectable;
    bool bDestroyed;
    int iCorruption;
    const char* pcOwner;
};

struct Route
{
    FocDatabase::Object uType;
    unsigned int uA;
    unsigned int uB;
};

struct Player
{
    FocDatabase::Object uFaction;
    int iHome;
    bool abDiscovered[kMaxPlanets];
};

struct Start
{
    FocDatabase::Object uCampaign;
    FocDatabase::Object uFaction;
    unsigned int uPlanets;
    unsigned int uRoutes;
    unsigned int uPlayers;
    unsigned int uLocal;
    Planet akPlanets[kMaxPlanets];
    Route akRoutes[kMaxRoutes];
    Player akPlayers[kMaxPlayers];
};

bool Find(const char* pcName, const char* pcFaction, Start* pStart);
bool FirstConquest(Start* pStart);
bool Build(FocDatabase::Object uCampaign, Start* pStart);

bool Discovered(const Start& kStart, unsigned int uPlanet);
bool OwnerKnown(const Start& kStart, unsigned int uPlanet);
const char* DisplayOwner(const Start& kStart, unsigned int uPlanet);
const char* ConnectionOwner(const Start& kStart, unsigned int uPlanet);
}
