#pragma once

namespace GalacticClock
{
const unsigned int kLogicFps = 30;
const unsigned int kSpeeds = 5;
const unsigned int kDefaultSpeed = 2;
const unsigned int kFastForwardFps = 120;

void Reset(unsigned int uSpeed);
bool Admit(long long iMicroseconds);
void EndFrame();
unsigned int SyncFrame();
unsigned int ModeFrame();
unsigned int Speed();
unsigned int TargetFps();
unsigned int PeriodMs();
bool FastForward();
bool SetFastForward(bool bOn);
void Hold();
void Release();
bool SetUserPause(bool bOn);
unsigned int PauseCount();
bool UserPaused();
void SetPauseInputs(bool bLocalConflict, bool bTacticalConflict, bool bSpeech);
bool Paused();
void SetDriverHold(bool bHold);
bool DriverHeld();
unsigned long long FedMicroseconds();
}
