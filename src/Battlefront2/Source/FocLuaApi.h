#pragma once

#include "LuaFL/foc/FocLuaApi.h"

namespace FocLuaRegistry
{
void Reset();
void Register(FocLua_State* L);
void LogCounts(const char* pcTag);
}
