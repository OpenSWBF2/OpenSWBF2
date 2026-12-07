#pragma once

enum SimCadenceId
{
    SIMCADENCE_PERIODIC,
    SIMCADENCE_VEHICLE,
    SIMCADENCE_VISREGION,
    SIMCADENCE_DOOR,
    SIMCADENCE_DROIDEKA,
    SIMCADENCE_COUNT
};

enum FrameStatId
{
    FRAMESTAT_TICK,
    FRAMESTAT_FLICKERSYNC,
    FRAMESTAT_FLICKERUNSYNC,
    FRAMESTAT_TRAIL,
    FRAMESTAT_CLOTH,
    FRAMESTAT_SOLDIERRESET,
    FRAMESTAT_SOLDIERKEEP,
    FRAMESTAT_LOCKON,
    FRAMESTAT_IFACESPIN,
    FRAMESTAT_IFACEANIM,
    FRAMESTAT_COUNT
};

const unsigned int kSimCadenceRate = 80;

struct SimCadence
{
    unsigned __int64 uiDue;
    unsigned __int64 uiLast;

    static unsigned __int64 Now();
    static unsigned __int64 Turns(unsigned int uiTurns, unsigned int uiRate);
    void Reset(unsigned __int64 uiFirstDue);
    void Arm(unsigned __int64 uiOffset);
    bool Expired() const;
    unsigned int Take(unsigned __int64 uiInterval, unsigned int uiMax);
    void Count(SimCadenceId eId, unsigned int uiFires);
    static void ResetStats();
    static void LogStats();
    static void Note(FrameStatId eId, float fValue, float fWeight);
    static void LogFrameStats();
    static void LogAll();
};
