#pragma once

#include "FocLuaObjects.h"

namespace FocLuaThreads
{
const unsigned int kMaxParams = 8;
const unsigned int kMaxName = 96;

struct Param
{
    int iType;
    double dValue;
    FocLuaObjects::Handle kHandle;
};

enum Pumped
{
    kNotDue,
    kRan,
    kWaits,
    kEnded
};

void Bind(FocLua_State* L);
void Release(unsigned int uSlot);
int Create(int iInstance, const char* pcFunction);
Pumped Pump(int iInstance, bool* pbBudget = 0);
Pumped Service(int iInstance, bool* pbBudget = 0);
bool Signal(int iInstance, const char* pcFunction, const Param* pParams = 0, unsigned int uParams = 0);
unsigned int Threads(int iInstance);
bool Live(int iInstance, unsigned int uThread);
double Seconds();
}
