#pragma once

#include "EawFL/FocDatabase.h"

namespace FocLuaScoring
{
const unsigned int kMaxWaiting = 4096;

enum Stat
{
    kStatOk,
    kStatFailed,
    kStatLater
};

bool Open(const char* pcCampaign);
void Close();
Stat StatForControl(int iPlayer, const char* pcControl, double* pdValue, char* pcText, unsigned int uText);
unsigned int Kills(int iVictimOwner, FocDatabase::Object* puTypes, unsigned int* puCounts, unsigned int uMax);
}
