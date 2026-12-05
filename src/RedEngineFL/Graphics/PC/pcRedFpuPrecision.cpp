#include "pcRedFpuPrecision.h"

#include <float.h>

#include "RedEngineFL/Util/RedLog.h"

void RedMatchDirect3D9FpuPrecision()
{
    unsigned int uiWord = 0;
    const errno_t iError = _controlfp_s(&uiWord, _PC_24, _MCW_PC);
    if (iError != 0)
    {
        LOG(LogRender, Error, "x87 precision: _controlfp_s(_PC_24, _MCW_PC) failed with %d", iError);
    }
}
