#pragma once

#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"

namespace GalacticFog
{
const unsigned int kMaxSources = 8192;
const unsigned int kMaxNeighbours = 16384;
const unsigned int kForever = 0xFFFFFFFFu;
const unsigned int kPlanetSource = 0x80000000u;
const unsigned int kNoSource = 0x7FFFFFFFu;

enum Bit
{
    kOwnership = 1u << 0,
    kGroundLevel = 1u << 1,
    kSpaceLevel = 1u << 2,
    kIncome = 1u << 3,
    kFleetPresence = 1u << 4,
    kFleetCount = 1u << 5,
    kFleetContents = 1u << 6,
    kGroundCount = 1u << 7,
    kGroundContents = 1u << 8,
    kStructures = 1u << 9,
    kPoliticalControl = 1u << 10,
    kPoliticalBreakdown = 1u << 11,
    kProduction = 1u << 12,
    kMinorStealth = 1u << 13,
    kMajorStealth = 1u << 14,
    kIncomeBreakdown = 1u << 15,
    kStrongestShip = 1u << 16,
    kForceSensitive = 1u << 17,
    kSuperweapon = 1u << 18
};

const unsigned int kAllIntelligence = (1u << 19) - 1;
const unsigned int kOwnerIntelligence = ((1u << 13) - 1) | kIncomeBreakdown;

struct Knowledge
{
    bool bOwnership;
    bool bSpaceLevel;
    bool bGroundLevel;
    bool bIncome;
    bool bIncomeBreakdown;
    bool bFleetPresence;
    bool bFleetCount;
    bool bFleetContents;
    bool bGroundCount;
    bool bGroundContents;
    bool bStructures;
    bool bPoliticalControl;
    bool bPoliticalBreakdown;
    bool bProduction;
    bool bMinorStealth;
    bool bMajorStealth;
    bool bStrongestShip;
    bool bForceSensitive;
    bool bSuperweapon;
};

struct Record
{
    bool bDiscovered;
    unsigned int uCounter;
    unsigned int uMask;
    unsigned int uRefresh;
    int iApparentOwner;
    float fApparentControl;
};

struct Source
{
    int iPlayer;
    unsigned int uPlanet;
    unsigned int uSource;
    unsigned int uAbility;
    unsigned int uMask;
    unsigned int uFinal;
};

bool Begin();
void End();
bool Running();
void ServiceDiscovery();
void ServiceExpiry();
void ServiceSpies();
void RefreshFleetSpies(unsigned int uFleet);
void OwnerChanged(unsigned int uPlanet, int iOldOwner, int iNewOwner);
bool AutoReveals(unsigned int uPlanet);
bool Discovered(unsigned int uPlanet, int iPlayer);
Knowledge Know(unsigned int uPlanet, int iViewer);
bool ObjectDetailsKnown(unsigned int uObject, int iViewer);
bool ShipNamed(unsigned int uObject, int iViewer);
bool FleetVisible(unsigned int uFleet, int iViewer);
unsigned int ValidatedMask(unsigned int uMask);
unsigned int SpyMask(FocDatabase::Node uAbility);
bool ExpiryFrame(float fSeconds, unsigned int uFrame, unsigned int* puOut);
bool AddSource(int iPlayer, unsigned int uPlanet, unsigned int uMask, unsigned int uExpiryFrame, unsigned int uObject,
               unsigned int uAbility);
void RemoveSourcesOf(unsigned int uObject);
void Forget(unsigned int uObject);
unsigned int Threshold();
const Record& RecordAt(int iPlayer, unsigned int uPlanet);
unsigned int Sources();
const Source& SourceAt(unsigned int uIndex);
}
