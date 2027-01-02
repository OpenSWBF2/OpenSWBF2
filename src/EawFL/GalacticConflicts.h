#pragma once

#include "EawFL/GalacticAutoResolve.h"

namespace GalacticConflicts
{
const unsigned int kMaxConflicts = 64;
const unsigned int kMaxSettled = 64;
const unsigned int kMaxBattleRecords = 8;
const unsigned int kNone = 0xFFFFFFFFu;
const unsigned int kMaxDeaths = 1024;
const unsigned int kMaxPayments = 2048;
const unsigned int kMaxRetreats = 256;
const unsigned int kMaxLandings = 256;
const unsigned int kMaxSummaryKinds = 64;

enum Layer
{
    kSpace,
    kLand
};

enum Admission
{
    kArrival,
    kProduction,
    kLiftOff,
    kLanding,
    kRaid,
    kReadmit,
    kPlan
};

struct Conflict
{
    unsigned int uSerial;
    unsigned int uPlanet;
    unsigned int uLayer;
    unsigned int uAdmission;
    unsigned int uFrame;
    int iAttacker;
    int iDefender;
    int iDefendingPlayer;
    unsigned int uFleet;
    unsigned int uFleetSerial;
    bool bAnnounced;
    bool bLive;
};

struct Death
{
    unsigned int uObject;
    FocDatabase::Object uType;
    int iOwner;
    int iKiller;
    unsigned int uPlanet;
    bool bRefused;
};

struct Payment
{
    int iPlayer;
    unsigned int uObject;
    FocDatabase::Object uType;
    float fValue;
};

struct Retreat
{
    unsigned int uFleet;
    unsigned int uSerial;
    unsigned int uFrom;
    unsigned int uTo;
    bool bMoved;
};

struct Landing
{
    unsigned int uObject;
    unsigned int uSlot;
    unsigned int uFleet;
};

struct BattleRecord
{
    unsigned int uSerial;
    unsigned int uPlanet;
    unsigned int uLayer;
    unsigned int uAdmission;
    unsigned int uFrame;
    unsigned int uArbitrated;
    int iAttacker;
    int iDefender;
    GalacticAutoResolve::Battle kBattle;
    GalacticAutoResolve::Result kResult;
    Death akDeaths[kMaxDeaths];
    unsigned int uDeaths;
    unsigned int uDeathsRefused;
    Payment akBounty[kMaxPayments];
    unsigned int uBounty;
    unsigned int uBountyRefused;
    int iRetreating;
    Retreat akRetreats[kMaxRetreats];
    unsigned int uRetreats;
    unsigned int uRetreatsRefused;
    FocDatabase::Object uBomber;
    Landing akLanded[kMaxLandings];
    unsigned int uLanded;
    Landing akSurplus[kMaxLandings];
    unsigned int uSurplus;
    Landing akRollback[kMaxLandings];
    unsigned int uRollback;
    unsigned int uLandingsRefused;
};

struct Summary
{
    unsigned int uSerial;
    unsigned int uPlanet;
    unsigned int uLayer;
    unsigned int uFrame;
    int iWinner;
    bool bWon;
    float fBounty;
    unsigned int auKinds[2];
    FocDatabase::Object aauTypes[2][kMaxSummaryKinds];
    unsigned int aauCounts[2][kMaxSummaryKinds];
    bool bWaiting;
};

bool Begin();
void End();
bool Admit(unsigned int uPlanet, unsigned int uLayer, unsigned int uAdmission, int iAttacker, unsigned int uFleet);
void Service();
unsigned int Count();
const Conflict& At(unsigned int uIndex);
bool Queued(unsigned int uPlanet);
bool LocalQueued();
bool AnyOpen();
int DefenderOf(unsigned int uPlanet, int iAttacker);
int DefendingPlayer(unsigned int uPlanet);
const char* LayerName(unsigned int uLayer);
const char* AdmissionName(unsigned int uAdmission);
unsigned int Records();
const BattleRecord& RecordAt(unsigned int uIndex);
void LogPeak();
void SetStation(unsigned int uPlanet, FocDatabase::Object uNew, int iKiller);
float Bounty(int iPlayer);
unsigned int Summaries();
const Summary& SummaryAt(unsigned int uIndex);
void SummaryClosed(unsigned int uBattle);
void ReadLosses(unsigned int uBattle);
}
