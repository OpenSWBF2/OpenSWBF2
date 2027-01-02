#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticTech
{
const unsigned int kMaxSliceRows = 32;

struct SliceOption
{
    FocDatabase::Object uType;
    float fCost;
    float fChance;
};

struct SliceOffer
{
    unsigned int uActor;
    unsigned int uActorSerial;
    unsigned int uPlanet;
    SliceOption akRows[kMaxSliceRows];
    unsigned int uRows;
    float fRespawn;
    bool bOnly;
    bool bOpen;
    unsigned int uSerial;
};

void Begin();
void End();
void SetTech(int iPlayer, int iTarget, bool bUnlock, bool bNotify, const char* pcWhy);
bool Increment(int iPlayer, const char* pcWhy);
void IncrementWhenSliced(int iPlayer, const char* pcWhy);
int Displayed(int iPlayer);
int HighestLevel();
unsigned int UnlockedCount(int iPlayer);

bool CanSlice(unsigned int uHero, unsigned int uPlanet);
unsigned int TypeOptions(int iPlayer, FocDatabase::Object uType, unsigned int uPlanet, SliceOption* pOut,
                         unsigned int uMax);
bool SliceUsable(const SliceOption& kOption, int iPlayer);
bool Prepare(int iPlayer, unsigned int uHero, unsigned int uPlanet);
const SliceOffer* OfferOf(int iPlayer);
void CloseOffer(int iPlayer);
bool ExecuteSlice(int iIssuer, unsigned int uHero, unsigned int uPlanet, unsigned int uOption);
void LogSlices();
}
