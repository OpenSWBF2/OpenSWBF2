#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticCovert
{
const unsigned int kMaxSabotageRows = 16;
const unsigned int kMaxResults = 256;
const unsigned int kMaxNeutralizeRows = 16;
const unsigned int kMaxNeutralizations = 256;
const unsigned int kNoTarget = 0xFFFFFFFFu;

struct SabotageRow
{
    unsigned int uObject;
    unsigned int uSerial;
    FocDatabase::Object uType;
    float fPrice;
    float fBase;
};

struct SabotageOffer
{
    bool bOpen;
    unsigned int uSerial;
    unsigned int uFrame;
    unsigned int uActor;
    unsigned int uActorSerial;
    FocDatabase::Object uActorType;
    unsigned int uPlanet;
    SabotageRow akRows[kMaxSabotageRows];
    unsigned int uRows;
};

struct NeutralizeRow
{
    unsigned int uTarget;
    unsigned int uTargetSerial;
    FocDatabase::Object uType;
    FocDatabase::Object uCompany;
    int iOwner;
    bool bOrbit;
    bool bSiphon;
    bool bNamed;
    float fPrice;
    float fActorAbsence;
    float fTargetAbsence;
    bool bValid;
    const char* pcWhy;
};

struct NeutralizeOffer
{
    bool bOpen;
    unsigned int uSerial;
    unsigned int uFrame;
    unsigned int uActor;
    unsigned int uActorSerial;
    FocDatabase::Object uActorType;
    unsigned int uPlanet;
    NeutralizeRow akRows[kMaxNeutralizeRows];
    unsigned int uRows;
};

struct HackOffer
{
    bool bOpen;
    unsigned int uSerial;
    unsigned int uFrame;
    unsigned int uActor;
    unsigned int uActorSerial;
    FocDatabase::Object uActorType;
    unsigned int uPlanet;
    float fPrice;
};

struct Neutralization
{
    FocDatabase::Object uCompany;
    int iAttacker;
    unsigned int uCount;
};

struct Result
{
    unsigned int uFrame;
    unsigned int uCode;
    int iPlayer;
    unsigned int uActor;
    FocDatabase::Object uActorType;
    unsigned int uPlanet;
    FocDatabase::Object uTarget;
    float fPrice;
    float fFraction;
    unsigned int uEnd;
    float fCredits;
    const char* pcResult;
};

bool Begin();
void End();
const char* SiphonSpot(unsigned int uActor, unsigned int uPlanet);
const char* SabotageSpot(unsigned int uActor, unsigned int uPlanet);
const char* NeutralizeSpot(unsigned int uActor, unsigned int uPlanet);
const char* HackSpot(unsigned int uActor, unsigned int uPlanet);
bool OpposingPlanet(int iPlayer, unsigned int uPlanet);
bool Tutorial(int iPlayer);
void Note(unsigned int uCode, int iPlayer, unsigned int uActor, FocDatabase::Object uActorType, unsigned int uPlanet,
          FocDatabase::Object uTarget, float fPrice, float fFraction, unsigned int uEnd, const char* pcResult);
bool ExecuteSiphon(int iSender, unsigned int uActor, unsigned int uPlanet);
bool PrepareSabotage(int iSender, unsigned int uActor, unsigned int uPlanet);
bool ExecuteSabotage(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice);
bool PrepareNeutralize(int iSender, unsigned int uActor, unsigned int uPlanet);
bool ExecuteNeutralize(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice);
bool PrepareHack(int iSender, unsigned int uActor, unsigned int uPlanet);
bool ExecuteHack(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice);
const HackOffer* HackOfferOf(int iPlayer);
const NeutralizeOffer* NeutralizeOfferOf(int iPlayer);
unsigned int Neutralizations();
const Neutralization& NeutralizationAt(unsigned int uIndex);
const SabotageOffer* OfferOf(int iPlayer);
void CloseOffer(int iPlayer, unsigned int uCode);
bool RowLive(int iPlayer, unsigned int uCode, unsigned int uRow);
bool AnyRowLive(int iPlayer, unsigned int uCode);
void SetSabotageTutorial(int iPlayer, bool bOn);
unsigned int SabotageCount(unsigned int uPlanet);
unsigned int Results();
const Result& ResultAt(unsigned int uIndex);
}
