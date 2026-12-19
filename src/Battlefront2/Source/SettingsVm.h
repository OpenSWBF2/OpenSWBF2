#pragma once

#include <stddef.h>

struct lua_State;

namespace SettingsVm
{

bool Owns(lua_State* L);
void* Realloc(void* pBlock, size_t uOld, size_t uNew);
bool Start();
lua_State* State();
unsigned int UsedBytes();
bool RunCondition(int iRef, const char* pcId, bool bLog, bool& rbResult);

}
