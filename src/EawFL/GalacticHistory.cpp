#include "EawFL/GalacticHistory.h"

#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"

namespace
{
using FocDatabase::Object;

struct Archive
{
    unsigned int auCount[FocCampaign::kMaxPlayers];
    unsigned int auRefused[FocCampaign::kMaxPlayers];
    GalacticHistory::Sample aakSamples[FocCampaign::kMaxPlayers][GalacticHistory::kCapacity];
};

Archive* spArchive;
GalacticHistory::Observer spfnObserver;
const GalacticHistory::Sample skEmpty = {};

bool Behaves(Object uType, const char* pcFlag)
{
    bool bFound = false;
    GalacticTypes::ForEachListItem(uType, "Behavior", [&](const char* pcItem) {
        bFound = GalacticTypes::SameName(pcItem, pcFlag);
        return !bFound;
    });
    return bFound;
}

bool FleetType(Object uType)
{
    return Behaves(uType, "FLEET") || Behaves(uType, "SQUADRON");
}

bool SquadronType(Object uType)
{
    return Behaves(uType, "SQUADRON") || Behaves(uType, "DUMMY_SPACE_FIGHTER_SQUADRON");
}

float Metric(Object uType)
{
    return uType != FocDatabase::kNone ? GalacticAutoResolve::StrategicPower(uType) : 0.0f;
}

float MemberMetric(const char* pcName)
{
    char acName[256];
    FocNumbers::Trim(pcName, acName, sizeof(acName));
    return acName[0] ? Metric(FocDatabase::Find(FocDatabase::GameObjects, acName)) : 0.0f;
}

float Ground(const GalacticSim::SimObject& kObject)
{
    if (Behaves(kObject.uType, "TRANSPORT") && kObject.uCarries != FocDatabase::kNone &&
        Behaves(kObject.uCarries, "DUMMY_GROUND_COMPANY"))
    {
        return Metric(kObject.uCarries);
    }
    return Metric(kObject.uType);
}

float AddObject(float fMilitary, const GalacticSim::SimObject& kObject)
{
    if (!FleetType(kObject.uType))
    {
        return (fMilitary + Metric(kObject.uType)) + Ground(kObject);
    }
    float fSpace = 0.0f;
    GalacticTypes::ForEachListItem(kObject.uType, "Squadron_Units", [&](const char* pcName) {
        fSpace = fSpace + MemberMetric(pcName);
        return true;
    });
    fMilitary = (fMilitary + fSpace) + 0.0f;
    GalacticTypes::ForEachListItem(kObject.uType, "Squadron_Units", [&](const char* pcName) {
        const float fMember = MemberMetric(pcName);
        fMilitary = (fMilitary + fMember) + fMember;
        return true;
    });
    return fMilitary;
}

float AddFleet(float fMilitary, unsigned int uFleet)
{
    float fSpace = 0.0f;
    float fGround = 0.0f;
    for (unsigned int u = GalacticFleets::First(uFleet); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kMember = GalacticSim::ObjectAt(u);
        if (FleetType(kMember.uType))
        {
            if (SquadronType(kMember.uType))
            {
                fSpace = fSpace + Metric(kMember.uType);
            }
            continue;
        }
        fSpace = fSpace + Metric(kMember.uType);
        if (Behaves(kMember.uType, "TRANSPORT"))
        {
            fGround = fGround + Ground(kMember);
        }
    }
    return (fMilitary + fSpace) + fGround;
}

float Military(int iPlayer)
{
    float fMilitary = 0.0f;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        if (kPlanet.bBackground || kPlanet.iOwner != iPlayer)
        {
            continue;
        }
        const float fPower = FocDatabase::GetFloat(kPlanet.uType, "AI_Combat_Power", 0.0f);
        fMilitary = (fMilitary + fPower) + fPower;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.iOwner == iPlayer)
        {
            fMilitary = AddObject(fMilitary, kObject);
        }
    }
    for (unsigned int k = 0; k < GalacticFleets::Alive(); ++k)
    {
        const unsigned int uFleet = GalacticFleets::AliveAt(k);
        if (GalacticFleets::At(uFleet).iOwner == iPlayer)
        {
            fMilitary = AddFleet(fMilitary, uFleet);
        }
    }
    return fMilitary;
}

unsigned int Planets(int iPlayer)
{
    unsigned int uPlanets = 0;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        if (!kPlanet.bBackground && kPlanet.iOwner == iPlayer)
        {
            ++uPlanets;
        }
    }
    return uPlanets;
}

unsigned int Mean(unsigned int uA, unsigned int uB)
{
    return uA / 2 + uB / 2 + (uA % 2 + uB % 2) / 2;
}

int TechMean(int iA, int iB)
{
    if ((iA < 0) != (iB < 0))
    {
        return (iA + iB) / 2;
    }
    return iA / 2 + iB / 2 + (iA % 2 + iB % 2) / 2;
}

void Compact(GalacticHistory::Sample* pkRows, unsigned int& uCount)
{
    if (uCount < 100 || uCount % 2 != 0)
    {
        return;
    }
    for (unsigned int i = 0; i < uCount / 2; ++i)
    {
        const GalacticHistory::Sample kLeft = pkRows[2 * i];
        const GalacticHistory::Sample kRight = pkRows[2 * i + 1];
        GalacticHistory::Sample& kOut = pkRows[i];
        kOut.uFrame = Mean(kLeft.uFrame, kRight.uFrame);
        kOut.uPlanets = Mean(kLeft.uPlanets, kRight.uPlanets);
        kOut.iTech = TechMean(kLeft.iTech, kRight.iTech);
        kOut.fEconomy = (kLeft.fEconomy + kRight.fEconomy) * 0.5f;
        kOut.fMilitary = (kLeft.fMilitary + kRight.fMilitary) * 0.5f;
    }
    EawLog("galactic history compact %u -> %u at mode %u", uCount, uCount / 2, GalacticClock::ModeFrame());
    uCount /= 2;
}
}

bool GalacticHistory::Reset()
{
    End();
    spArchive = (Archive*)EawAlloc(sizeof(Archive));
    if (!spArchive)
    {
        EawLog("galactic history: out of memory for the archive (%u bytes)", (unsigned int)sizeof(Archive));
        return false;
    }
    memset(spArchive, 0, sizeof(Archive));
    return true;
}

void GalacticHistory::End()
{
    if (spArchive)
    {
        EawFree(spArchive);
        spArchive = 0;
    }
}

void GalacticHistory::Service(unsigned int uFrame)
{
    if (!spArchive)
    {
        return;
    }
    const bool bSampling = uFrame < 3 || uFrame % 30 == 0;
    for (unsigned int p = 0; p < GalacticSim::Players() && p < FocCampaign::kMaxPlayers; ++p)
    {
        unsigned int& uCount = spArchive->auCount[p];
        Sample* const pkRows = spArchive->aakSamples[p];
        if (bSampling)
        {
            if (uCount >= kCapacity)
            {
                if (spArchive->auRefused[p]++ == 0)
                {
                    EawLog("galactic history: the archive of %s is full (%u), frame %u refused",
                           GalacticSim::PlayerName((int)p), kCapacity, uFrame);
                }
            }
            else
            {
                Sample& kSample = pkRows[uCount++];
                kSample.uFrame = uFrame;
                kSample.fEconomy = GalacticSim::Player(p).fCredits;
                kSample.fMilitary = Military((int)p);
                kSample.uPlanets = Planets((int)p);
                kSample.iTech = GalacticSim::Player(p).iTech;
                if (spfnObserver)
                {
                    spfnObserver((int)p, kSample);
                }
            }
        }
        Compact(pkRows, uCount);
    }
}

unsigned int GalacticHistory::Count(int iPlayer)
{
    return spArchive && iPlayer >= 0 && (unsigned int)iPlayer < FocCampaign::kMaxPlayers
               ? spArchive->auCount[iPlayer]
               : 0;
}

const GalacticHistory::Sample& GalacticHistory::At(int iPlayer, unsigned int u)
{
    return u < Count(iPlayer) ? spArchive->aakSamples[iPlayer][u] : skEmpty;
}

void GalacticHistory::SetObserver(Observer pfnObserver)
{
    spfnObserver = pfnObserver;
}
