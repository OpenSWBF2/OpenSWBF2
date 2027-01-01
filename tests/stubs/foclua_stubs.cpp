#include "Battlefront2/Source/GameMemory.h"
#include "Battlefront2/Source/pcCrash.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedScriptLimits.h"
#include "testutil.h"

namespace GameMemory
{
int FocLuaHeap;
}

bool GameMemory::CreateFocLuaHeap()
{
    if (!FocLuaHeap)
    {
        const int iHeap = RedCreateSizedHeap(RedScriptLimits::kHeapCapMax, kHeapAlignment, "FocLua");
        FocLuaHeap = iHeap < 0 ? 0 : iHeap;
    }
    return FocLuaHeap != 0;
}

void GameMemory::DestroyFocLuaHeap(bool)
{
    if (FocLuaHeap)
    {
        RedPurgeHeapHandles(FocLuaHeap, "FocLua");
        RedDestroyHeap(FocLuaHeap);
        FocLuaHeap = 0;
    }
}

void pcCrash::FatalMessageExit(char const* pcMessage)
{
    HarnessError(pcMessage);
}
