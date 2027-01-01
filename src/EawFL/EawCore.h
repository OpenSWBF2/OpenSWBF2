#pragma once

#include <stddef.h>

typedef void (*EawLogSink)(const char* pcFmt, const char* pcLine);
typedef void* (*EawAllocFn)(size_t uSize);
typedef void (*EawFreeFn)(void* p);

void EawSetLogSink(EawLogSink pfnSink);
void EawLog(const char* pcFmt, ...);
bool EawMuteLog(bool bMute);

void EawSetAllocator(EawAllocFn pfnAlloc, EawFreeFn pfnFree);
void* EawAlloc(size_t uSize);
void EawFree(void* p);
