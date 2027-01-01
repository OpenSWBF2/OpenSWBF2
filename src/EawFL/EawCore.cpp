#include "EawFL/EawCore.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static EawLogSink spfnSink;
static bool sbMuted;
static EawAllocFn spfnAlloc = malloc;
static EawFreeFn spfnFree = free;

void EawSetLogSink(EawLogSink pfnSink)
{
    spfnSink = pfnSink;
}

void EawLog(const char* pcFmt, ...)
{
    if (!spfnSink || sbMuted)
    {
        return;
    }
    char acLine[1024];
    va_list kArgs;
    va_start(kArgs, pcFmt);
    const int iLen = _vsnprintf(acLine, sizeof(acLine) - 1, pcFmt, kArgs);
    va_end(kArgs);
    acLine[iLen < 0 ? sizeof(acLine) - 1 : iLen] = 0;
    spfnSink(pcFmt, acLine);
}

bool EawMuteLog(bool bMute)
{
    const bool bWas = sbMuted;
    sbMuted = bMute;
    return bWas;
}

void EawSetAllocator(EawAllocFn pfnAlloc, EawFreeFn pfnFree)
{
    spfnAlloc = pfnAlloc ? pfnAlloc : malloc;
    spfnFree = pfnFree ? pfnFree : free;
}

void* EawAlloc(size_t uSize)
{
    return spfnAlloc(uSize);
}

void EawFree(void* p)
{
    if (p)
    {
        spfnFree(p);
    }
}
