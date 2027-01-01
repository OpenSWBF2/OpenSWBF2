#pragma once

#include "FocLuaApi.h"

namespace FocLuaFreeStore
{
struct Tally
{
    unsigned int uAdded;
    unsigned int uMoved;
    unsigned int uRefused;
    unsigned int uErrors;
};

bool Open();
void Close();
void Added(int iPlayer, unsigned int uObject);
void Service(int iPlayer);
const Tally& TallyOf(int iPlayer);
void Bind(FocLua_State* L);
}
