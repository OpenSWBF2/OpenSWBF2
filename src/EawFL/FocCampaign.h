#pragma once

#include "EawFL/FocDatabase.h"

namespace FocCampaign
{
const unsigned int kMaxPlanets = 512;
const unsigned int kMaxRoutes = 2048;
const unsigned int kMaxPlayers = 16;
const unsigned int kMaxForces = 8192;
const unsigned int kMaxSpecials = 1024;
const unsigned int kAiNameSize = 64;
const unsigned int kMaxStories = 64;
const unsigned int kStoryNameSize = 128;
const int kMaxStationLevel = 5;

enum ForceKind
{
    kForceGroundStructure,
    kForceOrbitalStructure,
    kForceGarrison,
    kForceFleet,
    kForceKinds
};

enum ControlBy
{
    kByNone,
    kByBase,
    kByTroops,
    kByStarbase,
    kByOrbit,
    kByResidual,
    kByLeaning,
    kByNeutral,
    kByProduction
};

struct Planet
{
    FocDatabase::Object uType;
    float afPos[3];
    bool bBackground;
    bool bSelectable;
    bool bDestroyed;
    int iCorruption;
    const char* pcOwner;
    FocDatabase::Object uStation;
    FocDatabase::Object uStationOwner;
    int iStationLevel;
    unsigned int uControlBy;
};

struct Force
{
    unsigned int uPlanet;
    unsigned int uKind;
    FocDatabase::Object uType;
    FocDatabase::Object uCarries;
    FocDatabase::Object uOwner;
    int iBorn;
    bool bGuard;
};

struct Special
{
    unsigned int uPlanet;
    FocDatabase::Object uFaction;
    FocDatabase::Object uType;
};

struct Difficulty
{
    float fCreditMultiplier;
    float fBuildTimeMultiplier;
    float fBribeMultiplier;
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
    bool bHuman;
    char acAi[kAiNameSize];
    float fCredits;
    int iTech;
    int iMaxTech;
};

struct Story
{
    unsigned int uPlayer;
    char acFile[kStoryNameSize];
};

struct Start
{
    FocDatabase::Object uCampaign;
    FocDatabase::Object uFaction;
    unsigned int uPlanets;
    unsigned int uRoutes;
    unsigned int uPlayers;
    unsigned int uLocal;
    unsigned int uForces;
    unsigned int uForcesRefused;
    unsigned int uSpecials;
    unsigned int uSpecialsSkipped;
    unsigned int uStories;
    const char* pcDifficulty;
    int iDifficulty;
    Difficulty kDifficulty;
    Planet akPlanets[kMaxPlanets];
    Route akRoutes[kMaxRoutes];
    Player akPlayers[kMaxPlayers];
    Force akForces[kMaxForces];
    Special akSpecials[kMaxSpecials];
    Story akStories[kMaxStories];
};

bool Find(const char* pcName, const char* pcFaction, Start* pStart);
bool FirstConquest(Start* pStart);
bool Build(FocDatabase::Object uCampaign, Start* pStart);
void SetDifficulty(int iLevel);
void LogStart(const Start& kStart);
unsigned int GroundLimit(int iMax);
unsigned int RuntimeGroundLimit();
float MoveRange();
}
