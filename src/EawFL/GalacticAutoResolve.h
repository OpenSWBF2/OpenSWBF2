#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticAutoResolve
{
typedef unsigned long long Mask;

const unsigned int kMaxContrast = 32;
const unsigned int kGroundTotal = 0;
const unsigned int kSpaceTotal = 1;
const unsigned int kFirstCategory = 2;
const unsigned int kMaxForce = kMaxContrast + kFirstCategory;
const unsigned int kMaxContrastNames = 16;
const unsigned int kMaxCategories = 64;
const unsigned int kMaxCombatants = 512;
const unsigned int kMaxSpawns = 8;
const unsigned int kSides = 2;
const unsigned int kBonusBits = 32;
const unsigned int kNoObject = 0xFFFFFFFFu;
const unsigned int kNoSide = 0xFFFFFFFFu;

struct Spawn
{
    FocDatabase::Object uType;
    unsigned int uCount;
};

struct Combatant
{
    unsigned int uObject;
    unsigned int uSide;
    FocDatabase::Object uType;
    FocDatabase::Object uOriginal;
    int iOwner;
    bool bStation;
    bool bTransport;
    bool bBase;
    FocDatabase::Object uHero;
    FocDatabase::Object uBonus;
    FocDatabase::Object auParts[2];
    unsigned int uParts;
    Spawn akSpawns[kMaxSpawns];
    unsigned int uSpawns;
    double dSpawnPower;
    float fPower;
    bool bSuper;
    bool bKiller;
};

struct Battle
{
    int aiOwner[kSides];
    unsigned int uFirstSide;
    Combatant akAll[kMaxCombatants];
    unsigned int uCount;
    unsigned int uRefused;
    unsigned int uRows;
    double aadInitial[kSides][kMaxForce];
    bool bSpace;
    unsigned int uPlanet;
};

struct Outcome
{
    int iWinner;
    int iOverrun;
    unsigned int uFirstSide;
    bool bShortcut;
    bool bRetreat;
    bool bSuperweaponDestroyed;
    double aadRemaining[kSides][kMaxForce];
};

const unsigned int kMaxDraws = 1024;

struct Draw
{
    unsigned int uStream;
    unsigned int uCount;
    unsigned int uPick;
    unsigned int uObject;
};

struct Casualty
{
    unsigned int uCombatant;
    unsigned int uObject;
    bool bDies;
    FocDatabase::Object uDowngrade;
    bool bEscapes;
    bool bFell;
};

struct SideResult
{
    Casualty akList[kMaxCombatants];
    unsigned int uCount;
    unsigned int uAlive;
    double dBudget;
    float fAttrition;
};

struct Result
{
    Outcome kOutcome;
    SideResult akSide[kSides];
    Draw akDraws[kMaxDraws];
    unsigned int uDraws;
    unsigned int uDrawsRefused;
    unsigned int uStation;
    FocDatabase::Object uStationOld;
    FocDatabase::Object uStationNew;
};

void BeginContrast();
void EndContrast();
bool AddContrast(const char* pcEnemy, bool bType, const char* pcName, double dWeight);
bool FreezeContrast();
unsigned int Contrasts();
const char* ContrastName(unsigned int uRow);
Mask ContrastMask(unsigned int uRow);
double ContrastWeight(FocDatabase::Object uType, unsigned int uRow);
double TerrainFactor(FocDatabase::Object uType, unsigned int uPlanet);

Mask CategoryMask(const char* pcList);
Mask CategoriesNamed(const char* pcPart);
Mask TypeMask(FocDatabase::Object uType);
unsigned int StartingSpawns(FocDatabase::Object uType, int iTech, Spawn* pOut, unsigned int uMax, int* piRow);
bool Behaves(FocDatabase::Object uType, const char* pcFlag);

void LogContrast();

float StrategicPower(FocDatabase::Object uType);
void AddBonuses(FocDatabase::Object uType, float* pfTable);
float BonusFactor(const float* pfTable, FocDatabase::Object uType);
bool NamedHero(FocDatabase::Object uType);
bool AutoCombatant(Battle& kBattle, unsigned int uSide, unsigned int uObject, FocDatabase::Object uType,
                   FocDatabase::Object uCurrent, int iOwner, bool bStation, bool bTransport, bool bSpace, int iTech);
void Buckets(const Battle& kBattle, unsigned int uSide, double* pdOut);
bool HumanBattle(const Battle& kBattle);
bool Resolve(const Battle& kBattle, bool bHumanBattle, FocDatabase::Object uBombardment, float fScale, Result& kOut);
FocDatabase::Object LandBomber(unsigned int uPlanet, int iOwner);
void LogHeroBonuses();
void LogPeak();
}
