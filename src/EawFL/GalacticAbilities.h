#pragma once

#include "EawFL/FocDatabase.h"
#include "EawFL/GalacticSim.h"

namespace GalacticAbilities
{
const unsigned int kMaxProfiles = 512;
const unsigned int kMaxResults = 256;
const unsigned int kNoCode = 0xFFFFFFFFu;

enum Code
{
    kRaid = 0,
    kSlice = 1,
    kSabotage = 2,
    kSpy = 3,
    kNeutralize = 4,
    kSiphon = 5,
    kDestroy = 6,
    kCorrupt = 7,
    kRemove = 8,
    kBlackMarket = 9,
    kHack = 10,
    kCodes = 11
};

struct Profile
{
    FocDatabase::Object uType;
    unsigned int uCode;
    FocDatabase::Node uNode;
    bool bGround;
    bool bEnabled;
    bool bDespawn;
    unsigned int uMask;
    float fSeconds;
    float fRange;
};

struct Result
{
    unsigned int uSerial;
    unsigned int uActor;
    FocDatabase::Object uType;
    int iOwner;
    unsigned int uPlanet;
    unsigned int uCode;
    unsigned int uFrame;
    unsigned int uExpiry;
    bool bSuccess;
};

bool Begin();
void End();
bool IsHero(FocDatabase::Object uType);
const char* CodeName(unsigned int uCode);
const char* CodeText(unsigned int uCode);
const Profile* ProfileOf(FocDatabase::Object uType, unsigned int uCode);
bool HasProfile(FocDatabase::Object uType);
bool Enabled(unsigned int uObject, unsigned int uCode, unsigned int uPlanet, const char** ppcReason);
unsigned int SlotFor(unsigned int uObject, unsigned int uPlanet, bool* pbEnabled, const char** ppcReason);
bool Prepare(const GalacticSim::Command& kCommand);
bool Execute(const GalacticSim::Command& kCommand);
bool Cancel(const GalacticSim::Command& kCommand);
bool OnDeployedToPlanet(unsigned int uObject, unsigned int uPlanet);
unsigned int NextOffer();
bool OfferLive(int iPlayer, unsigned int uActor, unsigned int uSerial);
bool Consume(unsigned int uActor, unsigned int uPlanet, float fSeconds = 0.0f, int iKiller = -1,
             bool bReturn = true, bool bDetach = true);
void Arrived(unsigned int uFleet, unsigned int uThere, unsigned int uPlanet, int iSpot);
void Dropped(unsigned int uFleet, unsigned int uPlanet, int iSpot, const char* pcWhy);
unsigned int Profiles();
unsigned int Results();
const Result& ResultAt(unsigned int uIndex);
}
