#pragma once

#include <stddef.h>

#include "LuaFL/foc/FocLuaApi.h"

namespace FocLua
{
const size_t kMaxChunk = 64u * 1024u * 1024u;
const size_t kBudget = 10000000;
const size_t kShareBudget = 15000000;
const size_t kLoadBudget = 100000000;
const size_t kChargePerItemLookedAt = 1;
const size_t kChargePerTagRead = 8;
const unsigned int kMaxInstances = 255;
const unsigned int kMaxNested = 2;
const unsigned int kMaxThreads = 256;
const unsigned int kMaxEvents = 256;
const unsigned int kMaxSharedKeys = 4096;
const unsigned int kMaxSharedDepth = 8;
const unsigned int kMaxSharedEntries = 4096;
const size_t kMaxSharedBytes = 16u * 1024u * 1024u;

enum Kind
{
    kKindLibrary,
    kKindScoring,
    kKindStory,
    kKindPlan,
    kKindEvaluator,
    kKindFreeStore,
    kKinds
};

enum Share
{
    kShareScoring,
    kShareStory,
    kShareAi,
    kShares,
    kShareNone = kShares
};

enum RefusalBit
{
    kRefusedCall = 1,
    kRefusedEvent = 2
};

struct Result
{
    int iStatus;
    bool bBudget;
    bool bMissing;
    bool bRefused;
    bool bCompiled;
    bool bWaits;
    bool bExit;
};

struct Call
{
    const char* pcFunction;
    int (*pfnPush)(FocLua_State* L, void* pUd);
    void (*pfnRead)(FocLua_State* L, void* pUd, int iResults);
    void* pUd;
    int iResults;
    char* pcError;
    size_t uError;
};

struct Peaks
{
    size_t uEntry;
    size_t auShare[kShares];
    size_t uLoad;
    unsigned int uInstances;
    unsigned int uNested;
    unsigned int uThreads;
    unsigned int uEvents;
    unsigned int uSharedKeys;
    unsigned int uSharedDepth;
    unsigned int uSharedEntries;
    size_t uSharedBytes;
    unsigned int uHandles;
    unsigned int uScoringCalls;
};

bool Open();
void Close();
bool IsOpen();
const char* Cause();
const FocLuaApi& Api();
void* Reallocate(void* pBlock, size_t uOld, size_t uNew);

bool BareName(const char* pcName);
bool ScriptKey(Kind eKind, const char* pcName, char* acKey, size_t uSize);
int NewInstance(const char* pcScript, Kind eKind = kKindLibrary, const char* pcDirectories = 0);
void CloseInstance(int iInstance);
FocLua_State* State(int iInstance);
const char* ScriptName(int iInstance);

Share ShareOf(int iInstance);
bool FrameOpen(Share eShare);
size_t FrameUsed(Share eShare);
bool Running();
void SetIdle(void (*pfnIdle)());

Result RunChunk(int iInstance, const char* pcName, const void* pData, size_t uSize);
Result CallGlobal(int iInstance, const char* pcFunction);
Result CallWith(int iInstance, const Call& kCall);
Result CallHost(int iInstance, const char* pcWhat, FocLua_CFunction pfnHost, void* pUd);
Result ReadHost(int iInstance, const char* pcWhat, FocLua_CFunction pfnHost, void* pUd);

void* HostData();
unsigned int CurrentSlot();
Kind CurrentKind();
const char* CurrentScript();
int CurrentThread();
void SetThread(int iThread);
void RequestExit();
bool ExitRequested();
bool Charge(size_t uUnits);
bool Stopped();
int Reject(const char* pcFormat, ...);
bool FirstRefusal(unsigned int uSlot, unsigned int uRefusal);
void LogThreadError(const char* pcFunction, const char* pcMessage);
int TracebackHandler(FocLua_State* L);

unsigned int SlotOf(int iInstance);
unsigned int Errors(int iInstance);
Peaks& EditPeaks();
const Peaks& GetPeaks();
}
