#pragma once

#include "EawFL/GalacticSim.h"

namespace GalacticFleets
{
const unsigned int kMaxFleets = GalacticSim::kMaxObjects;
const unsigned int kMaxPath = 64;
const unsigned int kNoPlanet = 0xFFFFFFFFu;
const unsigned int kNoFleet = 0xFFFFFFFFu;
const unsigned int kSlots = 3;
const unsigned int kMaxArrivals = 256;
const unsigned int kMaxBribes = 256;

struct Fleet
{
    unsigned int uSerial;
    int iOwner;
    bool bAlive;
    unsigned int uPlanet;
    unsigned int uSlot;
    unsigned int uOrbitSeq;
    bool bOnLeg;
    unsigned int uFrom;
    unsigned int uTo;
    unsigned int uLegFrame;
    unsigned int uLegSteps;
    unsigned int uLegCheck;
    float afPos[3];
    float afDest[3];
    float afFacing[3];
    float afDesiredFacing[3];
    float fSpeed;
    unsigned int auPath[kMaxPath];
    unsigned int uPath;
    unsigned int uHop;
    int iDest;
    int iDepartSlot;
    int iDestinationSlot;
    int iRaid;
    bool bShouldAiFleetPayBribe;
    int iPendingAbility;
    int iPendingSpot;
    unsigned int uPendingCode;
    unsigned int uPendingActor;
    unsigned int uPendingSerial;
    bool bLandOnArrival;
    bool bPresenceCancelsStarbaseProduction;
    unsigned int uHead;
    unsigned int uTail;
    unsigned int uMembers;
};

struct Arrival
{
    unsigned int uFleet;
    unsigned int uSerial;
    unsigned int uPlanet;
    unsigned int uFrame;
};

struct Bribe
{
    unsigned int uFrame;
    unsigned int uFleet;
    int iPayer;
    float fTotal;
    unsigned int uRecipients;
    int aiRecipient[FocCampaign::kMaxPlayers];
    float afCredits[FocCampaign::kMaxPlayers];
};

bool Begin();
void End();
void Forget(unsigned int uObject);
unsigned int Count();
const Fleet& At(unsigned int uFleet);
Fleet& Edit(unsigned int uFleet);
int Create(int iOwner, unsigned int uPlanet, unsigned int uSlot, bool bTell = true);
bool Add(unsigned int uFleet, unsigned int uObject);
bool Remove(unsigned int uFleet, unsigned int uObject);
bool Merge(unsigned int uInto, unsigned int uFrom);
void Sweep();
unsigned int Alive();
unsigned int AliveAt(unsigned int uIndex);
int Created(unsigned int uObject, bool bGuard = false);
void Set_Presence_Cancels_Starbase_Production(unsigned int uFleet, bool bCancels);
int FleetOf(unsigned int uObject);
unsigned int First(unsigned int uFleet);
unsigned int Next(unsigned int uObject);
bool SlotTaken(int iOwner, unsigned int uPlanet, unsigned int uSlot);
void LinkOrbit(unsigned int uFleet, unsigned int uPlanet, unsigned int uSlot, bool bTell = true);
unsigned int Peak();
float BribeQuote(unsigned int uFleet, const unsigned int* auPath, unsigned int uPath);
unsigned int Bribes();
const Bribe& BribeAt(unsigned int uIndex);
bool Move(int iSender, unsigned int uFleet, unsigned int uTo, int iSlot, bool bAbility = false);
bool MoveAlong(int iSender, unsigned int uFleet, const unsigned int* auPath, unsigned int uPath);
void Set_Should_AI_Fleet_Pay_Bribe(unsigned int uFleet);
void Set_Raid_Destination_Planet(unsigned int uFleet, unsigned int uPlanet);
int Single(int iSender, unsigned int uObject);
bool Transport(unsigned int uObject);
bool SurfaceOpen(unsigned int uPlanet);
bool Allied(int iA, int iB);
bool MergeCmd(int iSender, int iInto, unsigned int uFrom, unsigned int uSlot);
bool Transfer(int iSender, unsigned int uObject, int iTarget, unsigned int uSlot);
bool ZoomMerge(int iSender, unsigned int uPlanet);
bool CanLand(unsigned int uFleet, unsigned int uPlanet);
bool IsRaidForce(unsigned int uFleet);
bool RaidCapable(unsigned int uFleet, unsigned int uPlanet);
bool Raid(int iSender, unsigned int uFleet, unsigned int uPlanet);
bool Raiding(unsigned int uFleet);
bool RaidLanding(unsigned int uFleet, unsigned int uPlanet);
bool Land(int iSender, unsigned int uFleet, unsigned int uPlanet);
bool LandUnit(int iSender, unsigned int uObject, unsigned int uPlanet, int iLead);
bool LandObject(unsigned int uFleet, unsigned int uObject, unsigned int uPlanet, bool bTell = true);
bool LiftOff(unsigned int uObject, unsigned int uFleet);
unsigned int GroundCapacity();
unsigned int Landed(unsigned int uPlanet);
int FirstLanded(unsigned int uPlanet, bool (*pfnCounts)(FocDatabase::Object) = 0);
bool Embark(int iSender, unsigned int uObject, int iTarget, unsigned int uSlot);
bool Launch(int iSender, unsigned int uFrom, unsigned int uTo, int iSlot);
bool LaunchHere(int iSender, unsigned int uPlanet, int iTarget, unsigned int uSlot);
bool CanSell(int iPlayer, unsigned int uObject);
float SaleRefund(unsigned int uObject);
bool Sell(int iSender, unsigned int uObject);
float BaseSpeed(unsigned int uFleet);
float LegFactor(unsigned int uA, unsigned int uB, int iOwner);
bool StartLeg(unsigned int uFleet, unsigned int uA, unsigned int uB);
int RetreatDestination(unsigned int uFrom, int iOwner, bool bLand);
bool Retreat(unsigned int uFleet, unsigned int uTo);
bool CanMoveWithoutAbility(unsigned int uFleet);
bool UnitCanMove(unsigned int uObject);
float LegOffset(unsigned int uPlanet);
void Service();
bool Step(unsigned int uFleet);
void Arrive(unsigned int uFleet);
unsigned int Arrivals();
const Arrival& ArrivalAt(unsigned int uIndex);
bool SkipsSpaceCombat(unsigned int uFleet);
bool FightsInSpace(unsigned int uFleet);
bool Enemies(int iA, int iB);
bool PotentialConflict(unsigned int uFleet, unsigned int uPlanet);
void PullIn(unsigned int uPlanet, unsigned int uArriving);
int Occupier(unsigned int uPlanet);
bool Is_Planet_Under_Blockade(unsigned int uPlanet);
void Relink(unsigned int uPlanet, int iInvader);
void Recheck(unsigned int uFleet);
unsigned int OrbitOrder(unsigned int uPlanet, unsigned int* puOut, unsigned int uMax);
void NoteOrbits();
unsigned int OrbitSerial();
void LogSpeeds();
void LogPeak();
}
