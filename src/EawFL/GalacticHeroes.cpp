#include "EawFL/GalacticHeroes.h"

#include <stdio.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/GalacticVictory.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticSim::PlanetName;
using GalacticSim::PlayerName;

struct State
{
    GalacticHeroes::Return akReturns[GalacticHeroes::kMaxReturns];
    unsigned int uReturns;
    unsigned int uSerial;
    unsigned int uPlaced;
    unsigned int uErased;
    unsigned int uRefused;
    unsigned int uPeak;
    float fDefault;
};

State* spState = 0;

Object RespawnType(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
}

unsigned int OwnedCount(int iOwner, Object uType, bool bStructure, unsigned int uPlanet)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; uType != kNone && i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!kObject.bAlive || kObject.iOwner != iOwner || (uPlanet < GalacticSim::Planets() && kObject.uPlanet != uPlanet))
        {
            continue;
        }
        if (bStructure ? kObject.uType == uType : RespawnType(kObject) == uType)
        {
            ++uCount;
        }
    }
    return uCount;
}

Object TiedStructure(Object uType)
{
    Object uStructure = kNone;
    const auto first = [&](const char* pcName) {
        uStructure = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        return false;
    };
    GalacticTypes::ForEachListItem(uType, "Respawn_Tied_To_Structure", first);
    if (uStructure == kNone && !FocDatabase::Has(uType, "Respawn_Tied_To_Structure"))
    {
        GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
            const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
            if (uMember != kNone)
            {
                GalacticTypes::ForEachListItem(uMember, "Respawn_Tied_To_Structure", first);
            }
            return false;
        });
    }
    return uStructure;
}

bool Candidate(const GalacticHeroes::Return& kReturn, unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.iOwner != kReturn.iOwner)
    {
        return false;
    }
    return kReturn.uStructure == kNone || OwnedCount(kReturn.iOwner, kReturn.uStructure, true, uPlanet) > 0;
}

double Distance(unsigned int uFrom, unsigned int uTo)
{
    const float* const pfFrom = GalacticSim::Start().akPlanets[uFrom].afPos;
    const float* const pfTo = GalacticSim::Start().akPlanets[uTo].afPos;
    double dSum = 0.0;
    for (unsigned int k = 0; k < 3; ++k)
    {
        const double d = (double)pfTo[k] - (double)pfFrom[k];
        dSum += d * d;
    }
    return dSum;
}

bool Before(double dA, unsigned int uA, double dB, unsigned int uB)
{
    return dA != dB ? dA < dB : uA < uB;
}

unsigned int Next(const GalacticHeroes::Return& kReturn, bool bFirst, double dAfter, unsigned int uAfter,
                  double* pdOut)
{
    unsigned int uBest = GalacticSim::Planets();
    double dBest = 0.0;
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        if (!Candidate(kReturn, p))
        {
            continue;
        }
        const double d = Distance(kReturn.uFromPlanet, p);
        if ((bFirst || Before(dAfter, uAfter, d, p)) && (uBest == GalacticSim::Planets() || Before(d, p, dBest, uBest)))
        {
            uBest = p;
            dBest = d;
        }
    }
    *pdOut = dBest;
    return uBest;
}

void Ranking(const GalacticHeroes::Return& kReturn, char* pcOut, size_t uSize)
{
    size_t uUsed = 0;
    pcOut[0] = 0;
    double d = 0.0;
    unsigned int uAt = Next(kReturn, true, 0.0, 0, &d);
    while (uAt < GalacticSim::Planets() && uUsed + 1 < uSize)
    {
        const int iWritten = snprintf(pcOut + uUsed, uSize - uUsed, " %s %.6g", PlanetName(uAt), d);
        uUsed += iWritten > 0 ? (size_t)iWritten : 0;
        uAt = Next(kReturn, false, d, uAt, &d);
    }
}

void Erase(unsigned int uIndex)
{
    for (unsigned int i = uIndex + 1; i < spState->uReturns; ++i)
    {
        spState->akReturns[i - 1] = spState->akReturns[i];
    }
    --spState->uReturns;
}

bool Refuse(const GalacticSim::SimObject& kObject, unsigned int uObject, unsigned int uPlanet, const char* pcReason)
{
    ++spState->uRefused;
    EawLog("hero respawn: object %u of type %s (player %s, planet %s) NOT scheduled at frame %u: %s", uObject,
           FocDatabase::Name(RespawnType(kObject)), PlayerName(kObject.iOwner),
           uPlanet < GalacticSim::Planets() ? PlanetName(uPlanet) : "none", GalacticClock::ModeFrame(), pcReason);
    return false;
}
}

bool GalacticHeroes::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("hero respawn: out of memory for the return table (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    const Object uConstants = FocDatabase::TheConstants();
    spState->fDefault = 10.0f;
    if (FocDatabase::Has(uConstants, "Default_Hero_Respawn_Time"))
    {
        spState->fDefault = FocDatabase::GetFloat(uConstants, "Default_Hero_Respawn_Time", 10.0f);
    }
    EawLog("hero respawn begin: Default_Hero_Respawn_Time %.9g%s, capacity %u", spState->fDefault,
           FocDatabase::Has(uConstants, "Default_Hero_Respawn_Time") ? "" : " (absent, code default)", kMaxReturns);
    return true;
}

void GalacticHeroes::End()
{
    if (!spState)
    {
        return;
    }
    EawLog("hero respawn end: pending %u peak %u/%u placed %u erased %u refused %u", spState->uReturns, spState->uPeak,
           kMaxReturns, spState->uPlaced, spState->uErased, spState->uRefused);
    EawFree(spState);
    spState = 0;
}

bool GalacticHeroes::Schedule(unsigned int uObject, unsigned int uPlanet, float fSeconds, int iKiller)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const Object uType = RespawnType(kObject);
    const Object uStructure = TiedStructure(uType);
    const bool bNamed = GalacticAutoResolve::NamedHero(uType);
    if (!bNamed && uStructure == kNone)
    {
        return Refuse(kObject, uObject, uPlanet, "not a named hero and no respawn structure (WGM-79)");
    }
    if (uStructure != kNone && OwnedCount(kObject.iOwner, uStructure, true, GalacticSim::Planets()) <=
                                   OwnedCount(kObject.iOwner, uType, false, GalacticSim::Planets()))
    {
        return Refuse(kObject, uObject, uPlanet, "no spare backing structure (WGM-79)");
    }
    for (unsigned int i = 0; bNamed && i < spState->uReturns; ++i)
    {
        if (spState->akReturns[i].iOwner == kObject.iOwner && spState->akReturns[i].uType == uType)
        {
            return Refuse(kObject, uObject, uPlanet, "type already waits to return (WGM-79)");
        }
    }
    unsigned int uLocation = uPlanet;
    for (unsigned int p = 0; uLocation >= GalacticSim::Planets() && p < GalacticSim::Planets(); ++p)
    {
        if (GalacticSim::Planet(p).iOwner == kObject.iOwner)
        {
            uLocation = p;
        }
    }
    const float fDelay = fSeconds > 0.0f ? fSeconds : spState->fDefault;
    if (uLocation >= GalacticSim::Planets() || fDelay < 0.0f || fDelay != fDelay)
    {
        return Refuse(kObject, uObject, uPlanet, "no location to return to, or a negative delay (WGM-80)");
    }
    const double dFrames = (double)fDelay * 30.0 + 0.5;
    const long long iDelay = dFrames > 2147483647.0 ? 2147483647LL : (long long)dFrames;
    const long long iDue = (long long)GalacticClock::ModeFrame() + iDelay;
    if (spState->uReturns >= kMaxReturns)
    {
        return Refuse(kObject, uObject, uLocation, "the hero return table is full");
    }
    Return& kReturn = spState->akReturns[spState->uReturns++];
    kReturn.uSerial = ++spState->uSerial;
    kReturn.uObject = uObject;
    kReturn.uObjectType = kObject.uType;
    kReturn.uType = uType;
    kReturn.uStructure = uStructure;
    kReturn.iOwner = kObject.iOwner;
    kReturn.iKiller = iKiller;
    kReturn.uFromPlanet = uLocation;
    kReturn.iStartFrame = (int)GalacticClock::ModeFrame();
    kReturn.iDueFrame = iDue > 2147483647LL ? 2147483647 : (int)iDue;
    if (spState->uReturns > spState->uPeak)
    {
        spState->uPeak = spState->uReturns;
    }
    EawLog("hero respawn: object %u of type %s (player %s, planet %s) scheduled as type %s at planet %s, frame %d due %d "
           "(%.9g s)",
           uObject, FocDatabase::Name(kObject.uType), PlayerName(kObject.iOwner),
           uPlanet < GalacticSim::Planets() ? PlanetName(uPlanet) : "none", FocDatabase::Name(uType), PlanetName(uLocation), kReturn.iStartFrame, kReturn.iDueFrame, fDelay);
    return true;
}

void GalacticHeroes::Service()
{
    if (!spState || GalacticClock::Paused())
    {
        return;
    }
    const unsigned int uFrame = GalacticClock::ModeFrame();
    for (unsigned int i = 0; i < spState->uReturns;)
    {
        const Return kReturn = spState->akReturns[i];
        if ((long long)uFrame < (long long)kReturn.iDueFrame)
        {
            ++i;
            continue;
        }
        if (kReturn.uStructure != kNone && OwnedCount(kReturn.iOwner, kReturn.uType, false, GalacticSim::Planets()) >=
                                               OwnedCount(kReturn.iOwner, kReturn.uStructure, true, GalacticSim::Planets()))
        {
            EawLog("hero respawn: type %s of player %s record erased without a placement (no spare backing structure, "
                   "WGM-110) at frame %u (due %d)",
                   FocDatabase::Name(kReturn.uType), PlayerName(kReturn.iOwner), uFrame, kReturn.iDueFrame);
            ++spState->uErased;
            Erase(i);
            continue;
        }
        char acRanking[512];
        Ranking(kReturn, acRanking, sizeof(acRanking));
        double d = 0.0;
        unsigned int uAt = Next(kReturn, true, 0.0, 0, &d);
        if (uAt >= GalacticSim::Planets())
        {
            EawLog("hero respawn: type %s of player %s record erased without a placement (no owned planet or backing "
                   "structure left, WGM-109) at frame %u (due %d)",
                   FocDatabase::Name(kReturn.uType), PlayerName(kReturn.iOwner), uFrame, kReturn.iDueFrame);
            ++spState->uErased;
            Erase(i);
            continue;
        }
        EawLog("hero respawn: type %s of player %s due %d from %s, candidates by squared distance:%s",
               FocDatabase::Name(kReturn.uType), PlayerName(kReturn.iOwner), kReturn.iDueFrame,
               PlanetName(kReturn.uFromPlanet), acRanking);
        int iPlaced = -1;
        while (uAt < GalacticSim::Planets())
        {
            iPlaced = GalacticProduction::PlaceObject(uAt, kReturn.iOwner, kReturn.uType);
            if (iPlaced >= 0 || kReturn.uStructure != kNone)
            {
                break;
            }
            EawLog("hero respawn: type %s placement at %s failed", FocDatabase::Name(kReturn.uType), PlanetName(uAt));
            uAt = Next(kReturn, false, d, uAt, &d);
        }
        if (iPlaced < 0)
        {
            ++i;
            continue;
        }
        EawLog("hero respawn: type %s of player %s returned at planet %s at frame %u (due %d) object %d",
               FocDatabase::Name(kReturn.uType), PlayerName(kReturn.iOwner), PlanetName(uAt), uFrame,
               kReturn.iDueFrame, iPlaced);
        ++spState->uPlaced;
        Erase(i);
        GalacticVictory::HeroReturned(kReturn.iOwner, kReturn.uObjectType, kReturn.uType);
    }
}

unsigned int GalacticHeroes::Count()
{
    return spState ? spState->uReturns : 0;
}

const GalacticHeroes::Return& GalacticHeroes::At(unsigned int uIndex)
{
    static const Return skNone = {};
    if (!spState || uIndex >= spState->uReturns)
    {
        return skNone;
    }
    return spState->akReturns[uIndex];
}

unsigned int GalacticHeroes::Serial()
{
    return spState ? spState->uSerial : 0;
}

unsigned int GalacticHeroes::Placed()
{
    return spState ? spState->uPlaced : 0;
}

unsigned int GalacticHeroes::Refused()
{
    return spState ? spState->uRefused : 0;
}

float GalacticHeroes::DefaultSeconds()
{
    return spState ? spState->fDefault : 0.0f;
}
