#include "EawFL/GalacticVictory.h"

#include <stdio.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::Object;
using GalacticSim::PlayerName;
using GalacticTypes::SameName;

const char* const kapcKindNames[GalacticVictory::kKinds] = {"Galactic_All_Planets_Controlled",
                                                             "Galactic_Opponent_Controls_No_Planets",
                                                             "Galactic_Credits_Accrued",
                                                             "Galactic_Super_Weapon_Destruction",
                                                             "Galactic_Percentage_Control",
                                                             "Galactic_Conquer_Enemy_Homeworld_And_Leader",
                                                             "Galactic_Super_Weapon_Destroys_Last_Enemy_Planet",
                                                             "Galactic_Super_Weapon_Kills_Enemy_Leader",
                                                             "Galactic_Kill_Enemy_Leader",
                                                             "Galactic_Control_Named_Planets",
                                                             "Galactic_Cycles_Elapsed"};

const char* const kapcParams[GalacticVictory::kKinds] = {0,
                                                          "Faction_Names",
                                                          "Credit_Target",
                                                          0,
                                                          "Galactic_Control",
                                                          0,
                                                          0,
                                                          "Leader_Names",
                                                          "Leader_Names",
                                                          "Planet_Names",
                                                          "Cycle_Limit"};

const unsigned int kDefaultFrames = 30;

struct Condition
{
    unsigned int uKind;
    int iPlayer;
    unsigned int uFrames;
    bool bHuman;
    bool bParams;
    bool bOccurred;
    float fValue;
};

struct Queued
{
    unsigned int uKind;
    int iPlayer;
};

struct DeadLeader
{
    Object uType;
    int iOwner;
    int iKiller;
};

struct State
{
    Condition akConditions[GalacticVictory::kMaxConditions];
    unsigned int uConditions;
    unsigned int uConditionsRefused;
    Queued akQueue[GalacticVictory::kMaxWaits];
    unsigned int uQueued;
    unsigned int uQueuePeak;
    unsigned int uQueueRefused;
    unsigned int uWaits;
    DeadLeader akDead[GalacticVictory::kMaxDeadLeaders];
    unsigned int uDead;
    unsigned int uDeadRefused;
    bool bPending;
    Condition kPending;
    int iLeft;
    unsigned int uLastService;
    bool bFound;
    unsigned int uFoundFrame;
    bool bAnnouncing;
};

State* spState;

Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players()
               ? GalacticSim::Player((unsigned int)iPlayer).uFaction
               : FocDatabase::kNone;
}

bool FactionBool(int iPlayer, const char* pcTag)
{
    const Object uFaction = FactionOf(iPlayer);
    return uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, pcTag, false);
}

bool Playable(int iPlayer)
{
    return FactionBool(iPlayer, "Is_Playable");
}

bool Allied(int iA, int iB)
{
    return iB >= 0 && GalacticTypes::Allied(FactionOf(iA), FactionOf(iB));
}

bool Hostile(int iA, int iB)
{
    return iA >= 0 && iB >= 0 && iA != iB && GalacticTypes::Enemies(FactionOf(iA), FactionOf(iB));
}

bool HasAi(int iPlayer)
{
    const char* const pcAi = GalacticSim::Start().akPlayers[iPlayer].acAi;
    return pcAi[0] && !SameName(pcAi, "Human");
}

void Tag(const Condition& kCondition, char* acOut, size_t uSize)
{
    snprintf(acOut, uSize, "%s_Victory_%s", kCondition.bHuman ? "Human" : "AI",
             kapcParams[kCondition.uKind] ? kapcParams[kCondition.uKind] : "");
}

bool HasNames(const Condition& kCondition)
{
    if (!kCondition.bParams)
    {
        return false;
    }
    char acTag[64];
    Tag(kCondition, acTag, sizeof(acTag));
    bool bAny = false;
    GalacticTypes::ForEachListItem(GalacticSim::Start().uCampaign, acTag, [&](const char*) {
        bAny = true;
        return false;
    });
    return bAny;
}

bool Named(const Condition& kCondition, const char* pcName)
{
    if (!kCondition.bParams)
    {
        return false;
    }
    char acTag[64];
    Tag(kCondition, acTag, sizeof(acTag));
    bool bFound = false;
    GalacticTypes::ForEachListItem(GalacticSim::Start().uCampaign, acTag, [&](const char* pcItem) {
        bFound = SameName(pcItem, pcName);
        return !bFound;
    });
    return bFound;
}

bool CampaignPlanet(unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    return !kPlanet.bBackground && kPlanet.iOwner >= 0;
}

Object FirstListed(Object uObject, const char* pcTag)
{
    Object uFirst = FocDatabase::kNone;
    GalacticTypes::ForEachListItem(uObject, pcTag, [&](const char* pcItem) {
        uFirst = FocDatabase::Find(FocDatabase::GameObjects, pcItem);
        return false;
    });
    return uFirst;
}

Object FactionType(int iPlayer, const char* pcTag)
{
    const char* const pcName = FocDatabase::Get(FactionOf(iPlayer), pcTag);
    return pcName && pcName[0] ? FocDatabase::Find(FocDatabase::GameObjects, pcName) : FocDatabase::kNone;
}

bool LeaderDead(Object uLeader, int iOwner, int iKiller)
{
    for (unsigned int i = 0; uLeader != FocDatabase::kNone && i < spState->uDead; ++i)
    {
        const DeadLeader& kDead = spState->akDead[i];
        if (kDead.uType == uLeader && kDead.iOwner == iOwner && (iKiller < 0 || kDead.iKiller == iKiller))
        {
            return true;
        }
    }
    return false;
}

bool RecordLeader(unsigned int uObject, int iKiller)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const Object uCompany = FactionType(kObject.iOwner, "Faction_Leader_Company");
    const Object uLeader = uCompany != FocDatabase::kNone ? FirstListed(uCompany, "Company_Units") : FocDatabase::kNone;
    if (uLeader == FocDatabase::kNone)
    {
        return false;
    }
    const Object uGroup = kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType;
    if (kObject.uType != uLeader && uGroup != uCompany)
    {
        return false;
    }
    if (spState->uDead >= GalacticVictory::kMaxDeadLeaders)
    {
        ++spState->uDeadRefused;
        EawLog("galactic victory: the dead leader list is full (%u), %s refused", GalacticVictory::kMaxDeadLeaders,
               FocDatabase::Name(uLeader));
        return false;
    }
    DeadLeader& kDead = spState->akDead[spState->uDead++];
    kDead.uType = uLeader;
    kDead.iOwner = kObject.iOwner;
    kDead.iKiller = iKiller;
    EawLog("galactic victory leader killed %s owner %s killer %s", FocDatabase::Name(uLeader),
           PlayerName(kObject.iOwner), PlayerName(iKiller));
    return true;
}

void LogCondition(const char* pcWhat, const Condition& kCondition)
{
    char acTag[64];
    Tag(kCondition, acTag, sizeof(acTag));
    EawLog("galactic victory %s %s kind %u %s frames %u value %.9g%s%s", pcWhat, PlayerName(kCondition.iPlayer),
           kCondition.uKind, kapcKindNames[kCondition.uKind], kCondition.uFrames, kCondition.fValue,
           kCondition.bParams ? " params " : "", kCondition.bParams ? acTag : "");
}

void Install(unsigned int uKind, int iPlayer, bool bHuman, const char* pcWhat)
{
    const bool bAuthored = pcWhat[0] == 0;
    if (spState->uConditions >= GalacticVictory::kMaxConditions)
    {
        ++spState->uConditionsRefused;
        EawLog("galactic victory: the condition table is full (%u), %s for %s refused",
               GalacticVictory::kMaxConditions, kapcKindNames[uKind], PlayerName(iPlayer));
        return;
    }
    Condition& kCondition = spState->akConditions[spState->uConditions++];
    kCondition.uKind = uKind;
    kCondition.iPlayer = iPlayer;
    kCondition.uFrames = kDefaultFrames;
    kCondition.bHuman = bHuman;
    kCondition.bParams = bAuthored && kapcParams[uKind] != 0;
    kCondition.bOccurred = false;
    kCondition.fValue = uKind == GalacticVictory::kPercentageControl ? 1.0f : 0.0f;
    const bool bValue = uKind == GalacticVictory::kCreditsAccrued || uKind == GalacticVictory::kPercentageControl ||
                        uKind == GalacticVictory::kCyclesElapsed;
    if (kCondition.bParams && bValue)
    {
        char acTag[64];
        Tag(kCondition, acTag, sizeof(acTag));
        kCondition.fValue = FocDatabase::GetFloat(GalacticSim::Start().uCampaign, acTag, kCondition.fValue);
        if (uKind != GalacticVictory::kPercentageControl)
        {
            kCondition.fValue = (float)JsMath::Trunc((double)kCondition.fValue);
        }
    }
    LogCondition(bAuthored ? "install" : pcWhat, kCondition);
}

unsigned int KindOf(const char* pcName)
{
    for (unsigned int k = 0; k < GalacticVictory::kKinds; ++k)
    {
        if (SameName(pcName, kapcKindNames[k]))
        {
            return k;
        }
    }
    return GalacticVictory::kKinds;
}

bool KnownPlanets(bool bHuman)
{
    const char* const pcTag = bHuman ? "Human_Victory_Planet_Names" : "AI_Victory_Planet_Names";
    bool bKnown = true;
    GalacticTypes::ForEachListItem(GalacticSim::Start().uCampaign, pcTag, [&](const char* pcItem) {
        const Object uType = FocDatabase::Find(FocDatabase::GameObjects, pcItem);
        bKnown = uType != FocDatabase::kNone && SameName(FocDatabase::Element(uType), "Planet");
        if (!bKnown)
        {
            EawLog("galactic victory: %s lists %s, not a planet type, the campaign is refused", pcTag, pcItem);
        }
        return bKnown;
    });
    return bKnown;
}

bool InstallPlayer(int iPlayer)
{
    const Object uFaction = FactionOf(iPlayer);
    const bool bStarting = uFaction == GalacticSim::Start().uFaction;
    const char* const pcList = bStarting ? "Human_Victory_Conditions" : "AI_Victory_Conditions";
    unsigned int uAuthored = 0;
    bool bValid = true;
    GalacticTypes::ForEachListItem(GalacticSim::Start().uCampaign, pcList, [&](const char* pcItem) {
        const unsigned int uKind = KindOf(pcItem);
        if (uKind >= GalacticVictory::kKinds)
        {
            EawLog("galactic victory: %s lists %s, not a galactic condition, the campaign is refused", pcList, pcItem);
            bValid = false;
            return false;
        }
        if (uKind == GalacticVictory::kNamedPlanets && !KnownPlanets(bStarting))
        {
            bValid = false;
            return false;
        }
        ++uAuthored;
        Install(uKind, iPlayer, bStarting, "");
        return true;
    });
    if (!bValid)
    {
        return false;
    }
    if (!bStarting && uAuthored)
    {
        Install(GalacticVictory::kOpponentNoPlanets, iPlayer, false, "install extra");
    }
    Install(GalacticVictory::kAllPlanets, iPlayer, bStarting, "install default");
    Install(GalacticVictory::kSuperweaponLastPlanet, iPlayer, bStarting, "install default");
    if (!bStarting)
    {
        Install(GalacticVictory::kOpponentNoPlanets, iPlayer, false, "install default");
    }
    return true;
}

Condition* Registered(unsigned int uKind, int iPlayer)
{
    for (unsigned int i = 0; i < spState->uConditions; ++i)
    {
        Condition& kCondition = spState->akConditions[i];
        if (kCondition.uKind == uKind && kCondition.iPlayer == iPlayer)
        {
            return &kCondition;
        }
    }
    return 0;
}

bool AllPlanets(int iPlayer)
{
    const unsigned int uPlanets = GalacticSim::Planets();
    bool bFirst = true;
    for (unsigned int i = 0; i < uPlanets; ++i)
    {
        if (!CampaignPlanet(i))
        {
            continue;
        }
        const int iOwner = GalacticSim::Planet(i).iOwner;
        if (bFirst && FactionBool(iOwner, "Is_Neutral"))
        {
            return false;
        }
        bFirst = false;
        if (!Allied(iPlayer, iOwner))
        {
            return false;
        }
    }
    return !bFirst;
}

bool OpponentNoPlanets(const Condition& kCondition)
{
    const int iPlayer = kCondition.iPlayer;
    const int iLocal = GalacticSim::Local();
    const bool bNames = HasNames(kCondition);
    const bool bAiContender = HasAi(iPlayer) && iPlayer != iLocal;
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int i = 0; i < uPlanets; ++i)
    {
        if (!CampaignPlanet(i))
        {
            continue;
        }
        const int iOwner = GalacticSim::Planet(i).iOwner;
        if (!Hostile(iPlayer, iOwner) || !Playable(iOwner))
        {
            continue;
        }
        if (bNames && !Named(kCondition, FocDatabase::Name(FactionOf(iOwner))))
        {
            continue;
        }
        if (bAiContender && HasAi(iOwner) && iOwner != iLocal)
        {
            continue;
        }
        return false;
    }
    return true;
}

bool PercentageControl(const Condition& kCondition)
{
    unsigned int uPlanets = 0;
    unsigned int uOwned = 0;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        if (CampaignPlanet(i))
        {
            ++uPlanets;
            uOwned += GalacticSim::Planet(i).iControlPlayer == kCondition.iPlayer ? 1 : 0;
        }
    }
    if (!uPlanets)
    {
        return false;
    }
    const float fShare = JsMath::Fround((double)uOwned / (double)uPlanets);
    const bool bMet = fShare >= kCondition.fValue;
    if (!bMet && spState->bAnnouncing && kCondition.iPlayer == GalacticSim::Local())
    {
        EawLog("galactic event percentage_control %s share %.0f target %.0f", PlayerName(kCondition.iPlayer),
               (double)fShare * 100.0, (double)kCondition.fValue * 100.0);
        GalacticSim::Notice kNotice = {};
        kNotice.uKind = GalacticSim::kNoticePercentage;
        kNotice.iPlayer = kCondition.iPlayer;
        kNotice.fShare = fShare;
        kNotice.fTarget = kCondition.fValue;
        GalacticSim::Notify(kNotice);
    }
    return bMet;
}

int PlayerOfFaction(Object uFaction)
{
    for (unsigned int p = 0; uFaction != FocDatabase::kNone && p < GalacticSim::Players(); ++p)
    {
        if (GalacticSim::Player(p).uFaction == uFaction)
        {
            return (int)p;
        }
    }
    return -1;
}

bool HomeworldAndLeader(const Condition& kCondition)
{
    const char* const pcEnemy = FocDatabase::Get(FactionOf(kCondition.iPlayer), "Primary_Enemy");
    const Object uEnemy = pcEnemy && pcEnemy[0] ? FocDatabase::Find(FocDatabase::Factions, pcEnemy) : FocDatabase::kNone;
    if (uEnemy == FocDatabase::kNone)
    {
        return false;
    }
    const char* const pcHome = FocDatabase::Get(uEnemy, "Home_Planet");
    int iHome = -1;
    for (unsigned int i = 0; pcHome && i < GalacticSim::Planets() && iHome < 0; ++i)
    {
        if (CampaignPlanet(i) && SameName(FocDatabase::Name(GalacticSim::Planet(i).uType), pcHome))
        {
            iHome = (int)i;
        }
    }
    const int iEnemy = PlayerOfFaction(uEnemy);
    const Object uCompany = FactionType(iEnemy, "Faction_Leader_Company");
    return iHome >= 0 && GalacticSim::Planet((unsigned int)iHome).iControlPlayer == kCondition.iPlayer &&
           uCompany != FocDatabase::kNone && LeaderDead(FirstListed(uCompany, "Company_Units"), iEnemy, -1);
}

bool KillEnemyLeader(const Condition& kCondition)
{
    const bool bNames = HasNames(kCondition);
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        if (!Hostile(kCondition.iPlayer, (int)p))
        {
            continue;
        }
        const Object uCompany = FactionType((int)p, "Faction_Leader_Company");
        if (uCompany == FocDatabase::kNone)
        {
            continue;
        }
        const Object uFirst = FirstListed(uCompany, "Company_Units");
        if (bNames && (uFirst == FocDatabase::kNone || !Named(kCondition, FocDatabase::Name(uFirst))))
        {
            continue;
        }
        if (LeaderDead(uFirst, (int)p, kCondition.iPlayer))
        {
            return true;
        }
    }
    return false;
}

bool NamedPlanets(const Condition& kCondition)
{
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        if (CampaignPlanet(i) && Named(kCondition, FocDatabase::Name(kPlanet.uType)) &&
            kPlanet.iOwner != kCondition.iPlayer)
        {
            return false;
        }
    }
    return true;
}

bool Matches(const Condition& kCondition)
{
    const unsigned int uKind = kCondition.uKind;
    const int iPlayer = kCondition.iPlayer;
    if ((uKind == GalacticVictory::kAllPlanets || uKind == GalacticVictory::kOpponentNoPlanets ||
         uKind == GalacticVictory::kCreditsAccrued || uKind == GalacticVictory::kPercentageControl ||
         uKind == GalacticVictory::kHomeworldAndLeader || uKind == GalacticVictory::kKillEnemyLeader) &&
        !Playable(iPlayer))
    {
        return false;
    }
    switch (uKind)
    {
    case GalacticVictory::kAllPlanets:
        return AllPlanets(iPlayer);
    case GalacticVictory::kOpponentNoPlanets:
        return OpponentNoPlanets(kCondition);
    case GalacticVictory::kCreditsAccrued:
        return JsMath::Trunc((double)GalacticSim::Player((unsigned int)iPlayer).fCredits) >=
               JsMath::Trunc((double)kCondition.fValue);
    case GalacticVictory::kPercentageControl:
        return PercentageControl(kCondition);
    case GalacticVictory::kHomeworldAndLeader:
        return HomeworldAndLeader(kCondition);
    case GalacticVictory::kKillEnemyLeader:
        return KillEnemyLeader(kCondition);
    case GalacticVictory::kNamedPlanets:
        return NamedPlanets(kCondition);
    case GalacticVictory::kCyclesElapsed:
        return (double)GalacticEconomy::Cycle() > JsMath::Trunc((double)kCondition.fValue);
    default:
        return false;
    }
}

bool Register(const Condition& kCondition, unsigned int uFrames)
{
    if (spState->bPending)
    {
        EawLog("galactic victory: %s kind %u %s refused, %s kind %u is already pending",
               PlayerName(kCondition.iPlayer), kCondition.uKind, kapcKindNames[kCondition.uKind],
               PlayerName(spState->kPending.iPlayer), spState->kPending.uKind);
        return false;
    }
    if (kCondition.iPlayer < 0 || (unsigned int)kCondition.iPlayer >= GalacticSim::Players())
    {
        return false;
    }
    spState->bPending = true;
    spState->kPending = kCondition;
    spState->kPending.uFrames = uFrames;
    spState->kPending.bOccurred = true;
    spState->iLeft = (int)uFrames;
    EawLog("galactic victory pending %s kind %u %s frames %u frame %u", PlayerName(kCondition.iPlayer),
           kCondition.uKind, kapcKindNames[kCondition.uKind], uFrames, GalacticClock::ModeFrame());
    GalacticSim::Emit("victory");
    return true;
}

bool Test(unsigned int uKind, int iPlayer)
{
    Condition* const pCondition = Registered(uKind, iPlayer);
    if (!pCondition)
    {
        return false;
    }
    if (spState->uWaits)
    {
        for (unsigned int i = 0; i < spState->uQueued; ++i)
        {
            if (spState->akQueue[i].uKind == uKind && spState->akQueue[i].iPlayer == iPlayer)
            {
                return false;
            }
        }
        if (spState->uQueued >= GalacticVictory::kMaxWaits)
        {
            ++spState->uQueueRefused;
            EawLog("galactic victory: the wait queue is full (%u), %s kind %u refused", GalacticVictory::kMaxWaits,
                   PlayerName(iPlayer), uKind);
            return false;
        }
        spState->akQueue[spState->uQueued].uKind = uKind;
        spState->akQueue[spState->uQueued].iPlayer = iPlayer;
        ++spState->uQueued;
        spState->uQueuePeak = spState->uQueued > spState->uQueuePeak ? spState->uQueued : spState->uQueuePeak;
        return false;
    }
    if (spState->bPending)
    {
        return spState->kPending.uKind == uKind && spState->kPending.iPlayer == iPlayer;
    }
    for (unsigned int i = 0; i < spState->uConditions; ++i)
    {
        Condition& kCondition = spState->akConditions[i];
        if (kCondition.uKind != uKind || kCondition.iPlayer != iPlayer ||
            (!kCondition.bOccurred && !Matches(kCondition)))
        {
            continue;
        }
        kCondition.bOccurred = true;
        return Register(kCondition, kCondition.uFrames);
    }
    return false;
}

void LogPeak()
{
    EawLog("galactic victory: conditions %u/%u refused %u, wait queue %u/%u peak %u refused %u, dead leaders %u/%u "
           "refused %u",
           spState->uConditions, GalacticVictory::kMaxConditions, spState->uConditionsRefused, spState->uQueued,
           GalacticVictory::kMaxWaits, spState->uQueuePeak, spState->uQueueRefused, spState->uDead,
           GalacticVictory::kMaxDeadLeaders, spState->uDeadRefused);
}
}

bool GalacticVictory::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic victory: out of memory for the monitor (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->uLastService = GalacticClock::ModeFrame();
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        if (FactionBool((int)p, "Is_Neutral"))
        {
            continue;
        }
        if (!InstallPlayer((int)p))
        {
            End();
            return false;
        }
    }
    LogPeak();
    return true;
}

void GalacticVictory::End()
{
    if (!spState)
    {
        return;
    }
    LogPeak();
    EawFree(spState);
    spState = 0;
}

bool GalacticVictory::OwnerChanged(unsigned int uPlanet)
{
    if (!spState)
    {
        return false;
    }
    static const unsigned int kauKinds[] = {kAllPlanets, kOpponentNoPlanets, kPercentageControl, kHomeworldAndLeader,
                                            kNamedPlanets};
    spState->bAnnouncing = true;
    bool bWon = false;
    for (unsigned int p = 0; p < GalacticSim::Players() && !bWon; ++p)
    {
        for (unsigned int k = 0; k < sizeof(kauKinds) / sizeof(kauKinds[0]) && !bWon; ++k)
        {
            bWon = Test(kauKinds[k], (int)p);
            if (bWon)
            {
                EawLog("galactic victory owner change %s: %s kind %u", GalacticSim::PlanetName(uPlanet),
                       PlayerName((int)p), kauKinds[k]);
            }
        }
    }
    spState->bAnnouncing = false;
    if (!bWon)
    {
        EawLog("galactic victory owner change %s: no result", GalacticSim::PlanetName(uPlanet));
    }
    return bWon;
}

void GalacticVictory::Fiscal()
{
    if (!spState)
    {
        return;
    }
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        Test(kCyclesElapsed, (int)p);
    }
}

void GalacticVictory::Leader()
{
    if (!spState)
    {
        return;
    }
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        Test(kKillEnemyLeader, (int)p);
    }
}

void GalacticVictory::Credits(int iPlayer)
{
    if (spState)
    {
        Test(kCreditsAccrued, iPlayer);
    }
}

void GalacticVictory::Superweapon(int iPlayer)
{
    Latch(kSuperweaponDestruction, iPlayer, 5);
}

void GalacticVictory::HeroReturned(unsigned int uObject)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const Object uCompany = FactionType(kObject.iOwner, "Faction_Leader_Company");
    const Object uLeader = uCompany != FocDatabase::kNone ? FirstListed(uCompany, "Company_Units") : FocDatabase::kNone;
    const Object uGroup = kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType;
    if (uLeader == FocDatabase::kNone || (kObject.uType != uLeader && uGroup != uCompany))
    {
        return;
    }
    for (unsigned int i = 0; i < spState->uDead; ++i)
    {
        if (spState->akDead[i].uType == uLeader && spState->akDead[i].iOwner == kObject.iOwner)
        {
            memmove(&spState->akDead[i], &spState->akDead[i + 1], (spState->uDead - i - 1) * sizeof(DeadLeader));
            --spState->uDead;
            EawLog("galactic victory leader returned %s owner %s, dead leaders %u", FocDatabase::Name(uLeader),
                   PlayerName(kObject.iOwner), spState->uDead);
            return;
        }
    }
}

void GalacticVictory::HeroLost(unsigned int uObject, int iKiller)
{
    if (spState && uObject < GalacticSim::Objects())
    {
        RecordLeader(uObject, iKiller);
    }
}

void GalacticVictory::HeroKilled(unsigned int uObject, int iKiller)
{
    if (!spState || uObject >= GalacticSim::Objects() || !RecordLeader(uObject, iKiller))
    {
        return;
    }
    const int iOwner = GalacticSim::ObjectAt(uObject).iOwner;
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        if (spState->bPending && !spState->uWaits)
        {
            break;
        }
        if (!Hostile((int)p, iOwner))
        {
            continue;
        }
        if (Test(kHomeworldAndLeader, (int)p) || Test(kKillEnemyLeader, (int)p))
        {
            break;
        }
    }
}

void GalacticVictory::Latch(unsigned int uKind, int iPlayer, unsigned int uFrames)
{
    if (!spState || uKind >= kKinds)
    {
        return;
    }
    Condition* const pCondition = Registered(uKind, iPlayer);
    if (!pCondition)
    {
        EawLog("galactic victory latch %s kind %u %s: not installed", PlayerName(iPlayer), uKind,
               kapcKindNames[uKind]);
        return;
    }
    Register(*pCondition, uFrames);
}

void GalacticVictory::Wait()
{
    if (spState)
    {
        ++spState->uWaits;
    }
}

void GalacticVictory::ReleaseWait(bool bEvaluate)
{
    if (!spState)
    {
        return;
    }
    spState->uWaits = spState->uWaits ? spState->uWaits - 1 : 0;
    if (spState->uWaits || !bEvaluate)
    {
        return;
    }
    for (unsigned int i = 0; i < spState->uQueued; ++i)
    {
        if (Test(spState->akQueue[i].uKind, spState->akQueue[i].iPlayer))
        {
            break;
        }
    }
    spState->uQueued = 0;
}

void GalacticVictory::Service()
{
    if (!spState)
    {
        return;
    }
    const unsigned int uMode = GalacticClock::ModeFrame();
    if (uMode >= spState->uLastService)
    {
        const unsigned int uElapsed = uMode - spState->uLastService;
        spState->uLastService = uMode;
        if (spState->bPending && spState->iLeft > 0)
        {
            spState->iLeft = spState->iLeft > (int)uElapsed ? spState->iLeft - (int)uElapsed : 0;
        }
    }
    if (spState->bFound || !spState->bPending || spState->uWaits || spState->iLeft > 0)
    {
        return;
    }
    if (GalacticConflicts::Summaries())
    {
        return;
    }
    spState->bFound = true;
    spState->uFoundFrame = uMode;
    GalacticClock::Hold();
    EawLog("galactic victory %s kind %u %s frame %u", PlayerName(spState->kPending.iPlayer), spState->kPending.uKind,
           kapcKindNames[spState->kPending.uKind], uMode);
    GalacticSim::Emit("victory");
}

bool GalacticVictory::Found()
{
    return spState && spState->bFound;
}

int GalacticVictory::Winner()
{
    return spState && spState->bFound ? spState->kPending.iPlayer : -1;
}

unsigned int GalacticVictory::Kind()
{
    return spState && spState->bFound ? spState->kPending.uKind : kKinds;
}

unsigned int GalacticVictory::FoundFrame()
{
    return spState && spState->bFound ? spState->uFoundFrame : 0;
}

bool GalacticVictory::Pending()
{
    return spState && spState->bPending;
}

int GalacticVictory::PendingPlayer()
{
    return spState && spState->bPending ? spState->kPending.iPlayer : -1;
}

unsigned int GalacticVictory::PendingKind()
{
    return spState && spState->bPending ? spState->kPending.uKind : kKinds;
}

int GalacticVictory::PendingLeft()
{
    return spState && spState->bPending ? spState->iLeft : 0;
}
