#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticProduction
{
const unsigned int kMaxRequiredGroups = 16;
const unsigned int kMaxRequiredAlternatives = 8;

enum Domain
{
    kSpace,
    kGround,
    kDomains
};

enum Gate
{
    kGateNone,
    kGateContent,
    kGateFunds,
    kGateTech,
    kGateOwner,
    kGateRequired,
    kGateLevel,
    kGateSlots,
    kGateStation,
    kGateLimits,
    kGatePlacement,
    kGateQueueFull,
    kGatePopulation,
    kGates
};

struct Offer
{
    FocDatabase::Object uType;
    Gate eGate;
    float fPrice;
    bool bLocked;
    bool bTop;
};

enum Event
{
    kEventBuild,
    kEventComplete,
    kEventCancel,
    kEventStation,
    kEvents
};

struct Entry
{
    FocDatabase::Object uType;
    float fPrice;
    int iFull;
    int iRemaining;
    int iPlayer;
    unsigned int uSerial;
    float fSeconds;
    float fLast;
    unsigned int uStart;
    int iCount;
    bool bPayAsYouGo;
};

void Begin();
void End();
void LogOffers();

const char* GateName(Gate eGate);
const char* DomainName(Domain eDomain);
bool TypeDomain(FocDatabase::Object uType, Domain* peDomain);

Gate Admit(int iPlayer, unsigned int uPlanet, FocDatabase::Object uType, Domain eDomain);
float Price(int iPlayer, unsigned int uPlanet, FocDatabase::Object uType);
float PlainSeconds(FocDatabase::Object uType);
float Seconds(int iPlayer, unsigned int uPlanet, FocDatabase::Object uType);
int Frames(float fSeconds);
int PlaceObject(unsigned int uPlanet, int iOwner, FocDatabase::Object uType);
int PopulationCap(int iPlayer);
int PopulationUsed(int iPlayer);
bool PopulationRoom(int iPlayer, int* piRoom);
bool StillFits(int iPlayer, int iPlanet, FocDatabase::Object uType);
bool IsTech(FocDatabase::Object uType);
unsigned int Offers(int iPlayer, unsigned int uPlanet, Domain eDomain, Offer* pOut, unsigned int uMax);

unsigned int MaxQueue();
bool PayAsYouGo(int iPlayer);
unsigned int QueuedCount(unsigned int uPlanet, Domain eDomain);
unsigned int BuiltCount(int iPlayer, FocDatabase::Object uType);

const Entry* Queue(unsigned int uPlanet, Domain eDomain, unsigned int* pCount);
float Progress(const Entry& kEntry);
const char* EventName(Event eEvent);
bool Buy(int iPlayer, unsigned int uPlanet, Domain eDomain, FocDatabase::Object uType,
         unsigned int* puSerial = 0);
bool Cancel(int iPlayer, unsigned int uPlanet, Domain eDomain, unsigned int uIndex, FocDatabase::Object uType);
void Service(unsigned int uPlanet);
void StopQueues(unsigned int uPlanet);

bool IsAffiliated(FocDatabase::Object uType, int iPlayer);
bool PlanetRestricts(unsigned int uPlanet, FocDatabase::Object uType);
bool IsStealth(FocDatabase::Object uType);
bool IsBuiltOnGround(FocDatabase::Object uType);
float TechPriceMultiplier(int iPlayer);
void RefreshTechPrice(unsigned int uPlanet, bool bOwnership, bool bRemove);
int GroundBaseLevel(unsigned int uPlanet, int iPlayer);
int StationLevel(unsigned int uPlanet, int iPlayer);
void RequiredBases(FocDatabase::Object uType, int* piGround, int* piStar);
bool IsMember(FocDatabase::Object uType);

bool Unlocked(int iPlayer, FocDatabase::Object uType);
void SetUnlocked(int iPlayer, FocDatabase::Object uType, bool bUnlocked);
bool Locked(int iPlayer, FocDatabase::Object uType);
void SetLocked(int iPlayer, FocDatabase::Object uType, bool bLocked);
}
