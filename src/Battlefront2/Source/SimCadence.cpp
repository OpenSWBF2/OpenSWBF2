#include "SimCadence.h"
#include "GameLoop.h"
#include "GameState.h"
#include "NetGame.h"
#include "PebbleFL/Common/PblTimeBase.h"
#include "RedEngineFL/Util/RedLog.h"
#include <string.h>

extern bool sMissionTimeInitialized;

struct SimCadenceStat
{
    unsigned int uiFires;
    unsigned int uiIntervals;
    unsigned __int64 uiSum;
};

static SimCadenceStat sSimCadenceStats[SIMCADENCE_COUNT];

static const char* const sSimCadenceNames[SIMCADENCE_COUNT] =
{
    "periodic", "vehicle", "visregion", "door", "droideka"
};

unsigned __int64 SimCadence::Now()
{
    if (sMissionTimeInitialized && GameState::_TimeBase._iValue > GameLoop::sMissionTime._iValue)
    {
        return GameState::_TimeBase._iValue - GameLoop::sMissionTime._iValue;
    }
    return 0;
}

unsigned __int64 SimCadence::Turns(unsigned int uiTurns, unsigned int uiRate)
{
    return uiTurns * ((PblTimeBase::_iTicksPerSecond << PblTimeBase::TICK_SHIFT) / uiRate);
}

void SimCadence::Reset(unsigned __int64 uiFirstDue)
{
    uiDue = uiFirstDue;
    uiLast = 0;
}

void SimCadence::Arm(unsigned __int64 uiOffset)
{
    uiLast = Now();
    uiDue = uiLast + uiOffset;
}

bool SimCadence::Expired() const
{
    return Now() >= uiDue;
}

unsigned int SimCadence::Take(unsigned __int64 uiInterval, unsigned int uiMax)
{
    unsigned __int64 uiNow = Now();
    unsigned int n = 0;
    while (n < uiMax && uiNow > uiDue)
    {
        uiDue += uiInterval;
        ++n;
    }
    if (uiNow > uiDue)
    {
        uiDue += ((uiNow - uiDue) / uiInterval + 1) * uiInterval;
    }
    return n;
}

void SimCadence::Count(SimCadenceId eId, unsigned int uiFires)
{
    if (uiFires == 0 || (NetGame::IsHost() && NetGame::IsClient()))
    {
        return;
    }
    unsigned __int64 uiNow = Now();
    sSimCadenceStats[eId].uiFires += uiFires;
    if (uiLast != 0)
    {
        sSimCadenceStats[eId].uiIntervals += uiFires;
        sSimCadenceStats[eId].uiSum += uiNow - uiLast;
    }
    uiLast = uiNow;
}

void SimCadence::ResetStats()
{
    memset(sSimCadenceStats, 0, sizeof(sSimCadenceStats));
}

void SimCadence::LogStats()
{
    for (int i = 0; i < SIMCADENCE_COUNT; ++i)
    {
        const SimCadenceStat& rStat = sSimCadenceStats[i];
        float fMean = 0.0f;
        if (rStat.uiIntervals != 0)
        {
            fMean = (float)(rStat.uiSum >> PblTimeBase::TICK_SHIFT) * PblTimeBase::_fSecondsPerTick / rStat.uiIntervals;
        }
        LOG(LogSim, Inform, "Sim cadence %s path=%s fires=%u time=%.3f mean=%.5f", sSimCadenceNames[i],
            NetGame::IsEnabled() ? "turns" : "time", rStat.uiFires, GameLoop::GetMissionTime(), fMean);
    }
}
