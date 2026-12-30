#pragma once

#include "LuaFL/foc/FocLuaApi.h"

namespace FocLuaRegistry
{
struct Member
{
    const char* pcName;
    FocLua_CFunction pfn;
};

void Reset();
void Register(FocLua_State* L);
void SetObject(FocLua_State* L, const char* pcName, FocLua_CFunction pfnCall, const Member* pMembers,
               unsigned int uMembers);
void SetThread(int iThread);
void ClearExit();
bool ExitRequested();
void LogCounts(const char* pcTag);
}
