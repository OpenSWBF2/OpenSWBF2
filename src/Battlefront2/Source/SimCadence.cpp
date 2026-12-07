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

struct FrameStat
{
    unsigned int uiCount;
    double dSum;
    double dWeight;
    float fMin;
    float fMax;
};

static FrameStat sFrameStats[FRAMESTAT_COUNT];
static bool sbStatsLogged = false;

static const char* const sFrameStatNames[FRAMESTAT_COUNT] =
{
    "tick", "flickersync", "flickerunsync", "trail", "cloth", "soldierreset", "soldierkeep", "lockon",
    "ifacespin", "ifaceanim"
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
    memset(sFrameStats, 0, sizeof(sFrameStats));
    sbStatsLogged = false;
}

void SimCadence::Note(FrameStatId eId, float fValue, float fWeight)
{
    if ((eId == FRAMESTAT_FLICKERSYNC || eId == FRAMESTAT_FLICKERUNSYNC) && NetGame::IsHost() &&
        NetGame::IsClient())
    {
        return;
    }
    FrameStat& rStat = sFrameStats[eId];
    if (rStat.uiCount == 0 || fValue < rStat.fMin)
    {
        rStat.fMin = fValue;
    }
    if (rStat.uiCount == 0 || fValue > rStat.fMax)
    {
        rStat.fMax = fValue;
    }
    ++rStat.uiCount;
    rStat.dSum += fValue;
    rStat.dWeight += fWeight;
}

void SimCadence::LogFrameStats()
{
    const float fTime = GameLoop::GetMissionTime();
    for (int i = 0; i < FRAMESTAT_COUNT; ++i)
    {
        const FrameStat& rStat = sFrameStats[i];
        const double dPerSec = fTime > 0.0f ? rStat.dSum / fTime : 0.0;
        const double dPerWeight = rStat.dWeight != 0.0 ? rStat.dSum / rStat.dWeight : 0.0;
        LOG(LogSim, Inform,
            "Frame stat %s n=%u sum=%.5f weight=%.5f min=%.5f max=%.5f persec=%.3f perweight=%.3f time=%.3f",
            sFrameStatNames[i], rStat.uiCount, rStat.dSum, rStat.dWeight,
            rStat.uiCount != 0 ? rStat.fMin : 0.0f, rStat.uiCount != 0 ? rStat.fMax : 0.0f, dPerSec, dPerWeight,
            fTime);
    }
}

void SimCadence::LogAll()
{
    if (sbStatsLogged)
    {
        return;
    }
    sbStatsLogged = true;
    LogStats();
    LogFrameStats();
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
