#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticHeroes
{
const unsigned int kMaxReturns = 256;

struct Return
{
    unsigned int uSerial;
    unsigned int uObject;
    FocDatabase::Object uObjectType;
    FocDatabase::Object uType;
    FocDatabase::Object uStructure;
    int iOwner;
    int iKiller;
    unsigned int uFromPlanet;
    int iStartFrame;
    int iDueFrame;
};

bool Begin();
void End();
bool Schedule(unsigned int uObject, unsigned int uPlanet, float fSeconds, int iKiller);
void Service();
unsigned int Count();
const Return& At(unsigned int uIndex);
unsigned int Serial();
unsigned int Placed();
unsigned int Refused();
float DefaultSeconds();
}
