#pragma once

#include "FocLuaObjects.h"
#include "EawFL/GalacticAi.h"

namespace FocLuaPlans
{
const unsigned int kMaxLive = 32;
const unsigned int kGlobalTarget = 0xFFFFFFFFu;

struct Caller
{
    int iPlayer;
    unsigned int uGoal;
    bool bStarting;
};

struct Peaks
{
    unsigned int uLive;
    unsigned int uEvaluators;
    unsigned int uBonuses;
    unsigned int uMarkups;
};

struct Tally
{
    unsigned int uStarted;
    unsigned int uSucceeded;
    unsigned int uFailed;
    unsigned int uRefused;
    unsigned int uStopped;
    unsigned int uErrors;
};

bool Open(const FocCampaign::Start* pStart);
void Close();
const Tally& TallyOf(int iPlayer);
const Peaks& GetPeaks();

GalacticAi::Answer Prepare(const char* pcName, FocLua::Kind eKind, int iPlayer, unsigned int uGoal, int* piInstance,
                           unsigned int* puStep, bool* pbOff = 0);
void Release(unsigned int uSlot);
Caller& CallerOf(int iInstance);
const Caller& Calling();
void SetGlobal(FocLua_State* L, const char* pcName, unsigned int uKind, unsigned int uIndex, unsigned int uSerial = 0);
bool PlanetOf(const FocLuaObjects::Handle& kHandle, int* piPlanet);
}
