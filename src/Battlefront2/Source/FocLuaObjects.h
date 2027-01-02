#pragma once

#include "FocLua.h"
#include "FocLuaApi.h"
#include "EawFL/FocDatabase.h"

namespace FocLuaObjects
{
enum HandleKind
{
    kPlayer = 1,
    kPlanet,
    kObject,
    kType,
    kStoryPlot,
    kStoryEvent,
    kAiTarget,
    kTaskForce,
    kProduceBlock,
    kStarbaseBlock,
    kBonusBlock,
    kMarkup,
    kBudget,
    kFreeStore,
    kMoveBlock,
    kLandUnitsBlockStatus,
    kInvasionBlockStatus,
    kHandleKinds = 32
};

struct Handle
{
    unsigned int uKind;
    unsigned int uIndex;
    unsigned int uSerial;
};

struct Facts
{
    bool bObject;
    unsigned int uObject;
    unsigned int uSerial;
    FocDatabase::Object uType;
    FocDatabase::Object uCarries;
    int iOwner;
    unsigned int uAt;
    bool bPlanet;
    unsigned int uPlanet;
    int iPlanetOwner;
};

void Bind(FocLua_State* L);
void Reset();
void Release(unsigned int uSlot);
unsigned int ScriptBit(FocLua::Kind eKind);
bool AddMembers(unsigned int uKind, unsigned int uScripts, const FocLuaRegistry::Member* pMembers,
                unsigned int uMembers, bool (*pfnAlive)(const Handle& kHandle) = 0);

void Push(FocLua_State* L, const Handle& kHandle);
void PushPlayer(FocLua_State* L, int iPlayer);
void PushOwner(FocLua_State* L, int iOwner);
void PushPlanet(FocLua_State* L, unsigned int uPlanet);
void PushObject(FocLua_State* L, unsigned int uObject);
void PushType(FocLua_State* L, FocDatabase::Object uType);
void PushUpper(FocLua_State* L, const char* pcText);
bool Read(FocLua_State* L, int iIndex, Handle* pHandle);
bool Self(FocLua_State* L, unsigned int uKind, Handle* pHandle);
bool Alive(const Handle& kHandle);
void SetFacts(const Facts* pFacts);
const Facts* FactsOf(const Handle& kHandle);
int IsValid(FocLua_State* L);
int PlayerId(FocDatabase::Object uFaction);
}
