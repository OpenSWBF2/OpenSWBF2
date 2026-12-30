#include "EawFL/GalacticClock.h"

#include "EawFL/EawCore.h"

namespace
{
const unsigned int kauTargets[GalacticClock::kSpeeds] = {10, 20, 30, 45, 60};

unsigned int suSpeed = GalacticClock::kDefaultSpeed;
bool sbFastForward;
unsigned int suPause;
bool sbUserPaused;
bool sbLocalConflict;
bool sbTacticalConflict;
bool sbSpeech;
bool sbDriverHold;
long long siCarry;
unsigned int suSyncFrame;
unsigned int suModeFrame;
unsigned long long suFed;

void LogChange(const char* pcWhat)
{
    EawLog("galactic clock %s: speed %u target %u period %u ms fast forward %s pause %u at sync %u mode %u fed %llu us "
           "carry %lld us",
           pcWhat, suSpeed, GalacticClock::TargetFps(), GalacticClock::PeriodMs(), sbFastForward ? "on" : "off",
           suPause, suSyncFrame, suModeFrame, suFed, siCarry);
}
}

void GalacticClock::Reset(unsigned int uSpeed)
{
    suSpeed = uSpeed < kSpeeds ? uSpeed : kDefaultSpeed;
    sbFastForward = false;
    suPause = 0;
    sbUserPaused = false;
    sbLocalConflict = false;
    sbTacticalConflict = false;
    sbSpeech = false;
    sbDriverHold = false;
    siCarry = 0;
    suSyncFrame = 0;
    suModeFrame = 0;
    suFed = 0;
    LogChange("reset");
}

bool GalacticClock::Admit(long long iMicroseconds)
{
    if (sbDriverHold || iMicroseconds < 0)
    {
        return false;
    }
    suFed += (unsigned long long)iMicroseconds;
    siCarry += iMicroseconds;
    const long long iPeriod = (long long)PeriodMs() * 1000;
    if (siCarry < iPeriod)
    {
        return false;
    }
    siCarry %= iPeriod;
    ++suSyncFrame;
    return true;
}

void GalacticClock::EndFrame()
{
    if (!Paused())
    {
        ++suModeFrame;
    }
}

unsigned int GalacticClock::SyncFrame()
{
    return suSyncFrame;
}

unsigned int GalacticClock::ModeFrame()
{
    return suModeFrame;
}

unsigned int GalacticClock::Speed()
{
    return suSpeed;
}

unsigned int GalacticClock::TargetFps()
{
    return sbFastForward ? kFastForwardFps : kauTargets[suSpeed];
}

unsigned int GalacticClock::PeriodMs()
{
    return 1000u / TargetFps();
}

bool GalacticClock::FastForward()
{
    return sbFastForward;
}

bool GalacticClock::SetFastForward(bool bOn)
{
    const bool bWant = bOn && !Paused();
    if (bOn && !bWant)
    {
        LogChange("fast forward refused while paused");
    }
    if (bWant == sbFastForward)
    {
        return bWant == bOn;
    }
    sbFastForward = bWant;
    LogChange(bWant ? "fast forward on" : "fast forward off");
    return bWant == bOn;
}

void GalacticClock::Hold()
{
    SetFastForward(false);
    ++suPause;
    LogChange(suPause == 1 ? "pause" : "pause nested");
}

void GalacticClock::Release()
{
    SetFastForward(false);
    if (suPause == 0)
    {
        return;
    }
    --suPause;
    LogChange(suPause == 0 ? "resume" : "release nested");
}

bool GalacticClock::SetUserPause(bool bOn)
{
    if (sbUserPaused == bOn || (bOn && suPause > 0))
    {
        return false;
    }
    sbUserPaused = bOn;
    if (bOn)
    {
        Hold();
    }
    else
    {
        Release();
    }
    return true;
}

unsigned int GalacticClock::PauseCount()
{
    return suPause;
}

bool GalacticClock::UserPaused()
{
    return sbUserPaused;
}

void GalacticClock::SetPauseInputs(bool bLocalConflict, bool bTacticalConflict, bool bSpeech)
{
    sbLocalConflict = bLocalConflict;
    sbTacticalConflict = bTacticalConflict;
    sbSpeech = bSpeech;
}

bool GalacticClock::Paused()
{
    return suPause > 0 || (sbLocalConflict && (sbTacticalConflict || sbSpeech));
}

void GalacticClock::SetDriverHold(bool bHold)
{
    if (bHold == sbDriverHold)
    {
        return;
    }
    sbDriverHold = bHold;
    LogChange(bHold ? "driver hold" : "driver release");
}

bool GalacticClock::DriverHeld()
{
    return sbDriverHold;
}

unsigned long long GalacticClock::FedMicroseconds()
{
    return suFed;
}
