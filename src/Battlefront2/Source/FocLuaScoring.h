#pragma once

#include "EawFL/FocDatabase.h"

namespace FocLuaScoring
{
bool Open(const char* pcCampaign, unsigned int uSeed);
void Close();
bool StatForControl(int iPlayer, const char* pcControl, double* pdValue, char* pcText, unsigned int uText);
unsigned int Kills(int iVictimOwner, FocDatabase::Object* puTypes, unsigned int* puCounts, unsigned int uMax);
}
