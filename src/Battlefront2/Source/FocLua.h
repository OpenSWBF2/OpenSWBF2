#pragma once

#include <stddef.h>

#include "LuaFL/foc/FocLuaApi.h"

namespace FocLua
{
const size_t kMaxChunk = 64u * 1024u * 1024u;
const size_t kBudget = 10000000;

struct Result
{
    int iStatus;
    bool bBudget;
    bool bMissing;
    bool bRefused;
    bool bCompiled;
};

bool Open();
void Close();
bool IsOpen();
const char* Cause();
const FocLuaApi& Api();

int NewInstance(const char* pcScript);
void CloseInstance(int iInstance);
FocLua_State* State(int iInstance);

Result RunChunk(int iInstance, const char* pcName, const void* pData, size_t uSize);
Result CallGlobal(int iInstance, const char* pcFunction);
}
