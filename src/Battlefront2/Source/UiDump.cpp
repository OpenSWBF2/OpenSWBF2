#include <float.h>
#include <io.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Spritesheet.h>
#include <RmlUi/Core/StyleSheet.h>
#include <RmlUi/Core/StyleSheetTypes.h>

#include "RmlUiFL/Source/Core/TransformState.h"

#include "UiDump.h"
#include "Character.h"
#include "CommandLine.h"
#include "FocUi.h"
#include "FocUiCard.h"
#include "FocUiHeroBar.h"
#include "FocUiRadar.h"
#include "FocUiMap.h"
#include "FocUiLog.h"
#include "FocUiStoryText.h"
#include "GalacticFleetView.h"
#include "GalacticMarkers.h"
#include "GalacticCamera.h"
#include "GalacticScene.h"
#include "FLGuiManager.h"
#include "FlashyTextElement.h"
#include "GameLoop.h"
#include "GameMemory.h"
#include "GameState.h"
#include "HUDElement.h"
#include "LoadUtil.h"
#include "LuaHelper.h"
#include "NetGame.h"
#include "NetSetup.h"
#include "PauseMenu.h"
#include "PlayerProfile.h"
#include "UiHud.h"
#include "UiSystem.h"
#include "Battlefront2/Platform/Pc/pcSpawnDisplay.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticHistory.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticVictory.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Graphics/PC/pcRedBackendD3D11.h"
#include "RedEngineFL/Graphics/PC/pcRedBackendD3D9.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedSegment.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexBuffer.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexFormat.h"
#include "RedEngineFL/Graphics/RedModel.h"
#include "RedEngineFL/Graphics/RedPose.h"
#include "RedEngineFL/Graphics/RedSkeleton.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcInterfaceShader.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "RedEngineFL/Interface/Red3DModelElementLite.h"
#include "RedEngineFL/Interface/RedBitmapElement.h"
#include "RedEngineFL/Interface/RedBorderElement.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedIFScreen.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/movie/RedMoviePlayerBase.h"

#include <windows.h>
#include <psapi.h>

extern int pcWidth;
extern int pcHeight;
extern HWND hGlobalWnd;

#define UIDUMP_STR2(x) #x
#define UIDUMP_STR(x) UIDUMP_STR2(x)

namespace UiDump
{

namespace
{

const unsigned int kShellState = 0x11E1FC01;
const unsigned int kSettle = 90;
const unsigned int kBaseStable = 30;
const unsigned int kPopCap = 300;
const unsigned int kPlayCap = 1800;
const unsigned int kMaxItems = 512;
const unsigned int kMaxHud = 2048;
const unsigned int kShellW = 800;
const unsigned int kShellH = 600;
const unsigned int kReadyCap = 9000;
const unsigned int kStateCap = 1 << 20;
const char* const kPauseMenu = "ifs_pausemenu";
const int kExitFailed = 4;

struct Skip
{
    const char* pcName;
    const char* pcReason;
};

const Skip kaSkip[] = {
    { "ifs_attract", "attract flow" },
    { "ifs_boot", "boot flow" },
    { "ifs_legal", "boot flow" },
    { "ifs_movietrans", "movie transition flow" },
    { "ifs_mp_autonet", "autonet flow" },
    { "ifs_mp_lobby_quick", "Enter hosts a lobby and Update launches a mission" },
    { "ifs_mpgs_galaxylogin", "login flow" },
    { "ifs_mpgs_pclogin", "login flow" },
};

enum Kind
{
    KIND_SHELL,
    KIND_PAUSE,
    KIND_OVER_PAUSE,
    KIND_IN_PLACE,
    KIND_PLAY
};

enum Step
{
    STEP_START,
    STEP_WAIT_BASE,
    STEP_NEXT,
    STEP_PREP,
    STEP_SETTLE,
    STEP_WAIT_POP,
    STEP_WAIT_PLAYER,
    STEP_STEPS,
    STEP_DONE
};

struct Item
{
    char acName[128];
    char acScreen[128];
    char acPopup[64];
    char acStatus[160];
    const char* pcReason;
    char acFile[160];
    int iBaseOk;
    const char* pcHookError;
    char acStepError[96];
};

struct HudEntry
{
    RedInterfaceElement* pElement;
    char acPath[128];
};

Item saItems[kMaxItems];
unsigned int suItems;
unsigned int suCur;
Step seStep = STEP_START;
Kind seKind;
unsigned int suStartState;
bool sbMission;
unsigned int suCount;
char sacLast[64];
char sacBase[64];
char sacPopTo[64];
bool sbPrepPause;
bool sbStateRan;
bool sbReady;
unsigned int suReadyCount;
bool sbRebase;
unsigned int suRebaseCount;
bool sbPopupOpened;
char sacStateError[256];
unsigned int suSpawnTurn;
int siExitCode;
unsigned int suStepIndex;
unsigned int suStepPhase;
float safDrag[4];
bool sbDragCtrl;
bool sbDragHold;
bool sbDragHeld;
bool sbDragAbort;
char sacDragTo[96];
unsigned int suStepWait;
int siStepX;
int siStepY;
HudEntry saHud[kMaxHud];
unsigned int suHud;
unsigned short sausLines[4096];

struct Json
{
    FILE* pFile;
    int iDepth;
    bool abFirst[16];
};

void Begin(Json& j, char c)
{
    fputc(c, j.pFile);
    ++j.iDepth;
    j.abFirst[j.iDepth] = true;
}

void End(Json& j, char c)
{
    if (j.iDepth <= 2 && !j.abFirst[j.iDepth])
    {
        fputc('\n', j.pFile);
    }
    fputc(c, j.pFile);
    --j.iDepth;
}

void Sep(Json& j)
{
    if (!j.abFirst[j.iDepth])
    {
        fputc(',', j.pFile);
    }
    j.abFirst[j.iDepth] = false;
    if (j.iDepth <= 2)
    {
        fputc('\n', j.pFile);
    }
}

void Key(Json& j, const char* pcKey)
{
    Sep(j);
    fprintf(j.pFile, "\"%s\":", pcKey);
}

void Comma(FILE* pFile, int i)
{
    if (i)
    {
        fputc(',', pFile);
    }
}

void Float(FILE* pFile, float fValue, const char* pcFormat)
{
    if (!_finite(fValue))
    {
        fputs("null", pFile);
        return;
    }
    char acBuf[64];
    snprintf(acBuf, sizeof(acBuf), pcFormat, (double)fValue);
    const char* pc = acBuf;
    if (pc[0] == '-' && strspn(pc + 1, "0.") == strlen(pc + 1))
    {
        ++pc;
    }
    fputs(pc, pFile);
}

void F3(FILE* pFile, float fValue)
{
    Float(pFile, fValue, "%.3f");
}

void F6(FILE* pFile, float fValue)
{
    Float(pFile, fValue, "%.6f");
}

void F3Array(FILE* pFile, const float* pfValues, int iCount)
{
    fputc('[', pFile);
    for (int i = 0; i < iCount; ++i)
    {
        Comma(pFile, i);
        F3(pFile, pfValues[i]);
    }
    fputc(']', pFile);
}

void F6Array(FILE* pFile, const float* pfValues, int iCount)
{
    fputc('[', pFile);
    for (int i = 0; i < iCount; ++i)
    {
        Comma(pFile, i);
        F6(pFile, pfValues[i]);
    }
    fputc(']', pFile);
}

void G9Array(FILE* pFile, const float* pfValues, int iCount)
{
    fputc('[', pFile);
    for (int i = 0; i < iCount; ++i)
    {
        Comma(pFile, i);
        Float(pFile, pfValues[i], "%.9g");
    }
    fputc(']', pFile);
}

void IntArray(FILE* pFile, const int* piValues, int iCount)
{
    fputc('[', pFile);
    for (int i = 0; i < iCount; ++i)
    {
        Comma(pFile, i);
        fprintf(pFile, "%d", piValues[i]);
    }
    fputc(']', pFile);
}

void Bool(FILE* pFile, bool bValue)
{
    fputs(bValue ? "true" : "false", pFile);
}

void Hash(FILE* pFile, unsigned int uiHash)
{
    fprintf(pFile, "\"#%08x\"", uiHash);
}

void Unit(FILE* pFile, unsigned int uiUnit)
{
    if (uiUnit == '"')
    {
        fputs("\\\"", pFile);
    }
    else if (uiUnit == '\\')
    {
        fputs("\\\\", pFile);
    }
    else if (uiUnit < 0x20 || uiUnit >= 0x7F)
    {
        fprintf(pFile, "\\u%04x", uiUnit);
    }
    else
    {
        fputc((int)uiUnit, pFile);
    }
}

void CodePoint(FILE* pFile, unsigned int uiCode)
{
    if (uiCode >= 0x10000)
    {
        uiCode -= 0x10000;
        Unit(pFile, 0xD800 + (uiCode >> 10));
        Unit(pFile, 0xDC00 + (uiCode & 0x3FF));
    }
    else
    {
        Unit(pFile, uiCode);
    }
}

void Str(FILE* pFile, const char* pcText)
{
    if (!pcText)
    {
        fputs("null", pFile);
        return;
    }
    fputc('"', pFile);
    const unsigned char* p = (const unsigned char*)pcText;
    while (*p)
    {
        const unsigned int uiLead = *p++;
        unsigned int uiCode;
        unsigned int uiMore;
        if (uiLead < 0x80)
        {
            uiCode = uiLead;
            uiMore = 0;
        }
        else if ((uiLead & 0xE0) == 0xC0)
        {
            uiCode = uiLead & 0x1F;
            uiMore = 1;
        }
        else if ((uiLead & 0xF0) == 0xE0)
        {
            uiCode = uiLead & 0x0F;
            uiMore = 2;
        }
        else if ((uiLead & 0xF8) == 0xF0)
        {
            uiCode = uiLead & 0x07;
            uiMore = 3;
        }
        else
        {
            CodePoint(pFile, 0xFFFD);
            continue;
        }
        unsigned int i = 0;
        for (; i < uiMore && (p[i] & 0xC0) == 0x80; ++i)
        {
            uiCode = (uiCode << 6) | (p[i] & 0x3F);
        }
        p += i;
        static const unsigned int kauiMin[4] = { 0, 0x80, 0x800, 0x10000 };
        const bool bBad = i < uiMore || uiCode > 0x10FFFF || uiCode < kauiMin[uiMore] ||
                          (uiCode >= 0xD800 && uiCode <= 0xDFFF);
        CodePoint(pFile, bBad ? 0xFFFD : uiCode);
    }
    fputc('"', pFile);
}

void Str16(FILE* pFile, const unsigned short* pusText)
{
    if (!pusText)
    {
        fputs("null", pFile);
        return;
    }
    fputc('"', pFile);
    for (; *pusText; ++pusText)
    {
        const unsigned int uiUnit = *pusText;
        if (uiUnit >= 0xD800 && uiUnit <= 0xDBFF && pusText[1] >= 0xDC00 && pusText[1] <= 0xDFFF)
        {
            Unit(pFile, uiUnit);
            Unit(pFile, *++pusText);
        }
        else
        {
            Unit(pFile, uiUnit >= 0xD800 && uiUnit <= 0xDFFF ? 0xFFFD : uiUnit);
        }
    }
    fputc('"', pFile);
}

void D6(FILE* pFile, double dValue)
{
    if (!_finite(dValue))
    {
        fputs("null", pFile);
        return;
    }
    char acBuf[64];
    snprintf(acBuf, sizeof(acBuf), "%.6f", dValue);
    const char* pc = acBuf;
    if (pc[0] == '-' && strspn(pc + 1, "0.") == strlen(pc + 1))
    {
        ++pc;
    }
    fputs(pc, pFile);
}

const int kLuaDepthCap = 12;
const unsigned int kLuaNodeCap = 20000;
const unsigned int kSeenSlots = 65536;
const unsigned int kMaxAlias = 20000;
const unsigned int kAliasBytes = 0x100000;
const unsigned int kMaxNames = 65536;
const unsigned int kNameBytes = 0x100000;
const size_t kMaxNameLen = 63;
const unsigned int kMaxEngine = 16384;
const unsigned int kEngineBytes = 0x100000;
const unsigned int kMaxRoots = 48;
const size_t kPathCap = 256;
const char* const kapcPulse[] = { "gButton_CurSizeAdd", "gButton_CurDir", "gListbox_CurSizeAdd",
                                  "gListbox_CurDir", "gFlashObj_CurSizeAdd", "gFlashObj_CurDir" };

struct LuaScalar
{
    int iType;
    double dValue;
};

struct Seen
{
    const void* pTable;
    int iDepth;
};

struct Alias
{
    const void* pElement;
    unsigned int uiPath;
    LuaScalar kHide;
    LuaScalar kWant;
};

struct TexName
{
    unsigned int uiHash;
    unsigned int uiText;
};

struct EngineRef
{
    const void* pElement;
    unsigned int uiOrder;
    unsigned int uiPath;
};

Seen saSeen[kSeenSlots];
Alias saAlias[kMaxAlias];
unsigned int suAlias;
char sacAliasText[kAliasBytes];
unsigned int suAliasText;
TexName saNames[kMaxNames];
unsigned int suNames;
char sacNameText[kNameBytes];
unsigned int suNameText;
EngineRef saEngine[kMaxEngine];
unsigned int suEngine;
char sacEngineText[kEngineBytes];
unsigned int suEngineText;
const char* sapcRoots[kMaxRoots];
unsigned int suRoots;
const void* sapRootTables[kMaxRoots];
unsigned int suRootTables;
unsigned int suLuaNodes;
unsigned int suLuaPaths;
bool sbLuaTruncated;
bool sbTruncated;
bool sbItemsTruncated;
LuaScalar sakPulse[sizeof(kapcPulse) / sizeof(kapcPulse[0])];
const char* sapcHeld[kMaxEngine];

void RawField(lua_State* L, int iTable, const char* pcKey)
{
    lua_pushnil(L);
    while (lua_next(L, iTable))
    {
        if (lua_type(L, -2) == LUA_TSTRING && strcmp(lua_tostring(L, -2), pcKey) == 0)
        {
            lua_remove(L, -2);
            return;
        }
        lua_pop(L, 1);
    }
    lua_pushnil(L);
}

bool Field(lua_State* L, const char* pcKey)
{
    const int iTable = lua_gettop(L);
    RawField(L, iTable, pcKey);
    lua_remove(L, iTable);
    return lua_type(L, -1) == LUA_TTABLE;
}

bool Index(lua_State* L, int iIndex)
{
    const int iTable = lua_gettop(L);
    lua_rawgeti(L, iTable, iIndex);
    lua_remove(L, iTable);
    return lua_type(L, -1) == LUA_TTABLE;
}

bool Global(lua_State* L, const char* pcName)
{
    RawField(L, LUA_GLOBALSINDEX, pcName);
    return lua_type(L, -1) == LUA_TTABLE;
}

bool Truthy(lua_State* L, int iTable, const char* pcKey)
{
    RawField(L, iTable, pcKey);
    const bool bTrue = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return bTrue;
}

LuaScalar ReadScalar(lua_State* L, int iTable, const char* pcKey)
{
    RawField(L, iTable, pcKey);
    LuaScalar k;
    k.iType = lua_type(L, -1);
    k.dValue = 0.0;
    if (k.iType == LUA_TNUMBER)
    {
        k.dValue = lua_tonumber(L, -1);
    }
    else if (k.iType == LUA_TBOOLEAN)
    {
        k.dValue = lua_toboolean(L, -1) ? 1.0 : 0.0;
    }
    lua_pop(L, 1);
    return k;
}

bool IsInt(double dValue)
{
    return fabs(dValue) < 2147483648.0 && dValue == floor(dValue);
}

void WriteScalar(FILE* pFile, const LuaScalar* pScalar)
{
    if (!pScalar || pScalar->iType == LUA_TNIL || pScalar->iType == LUA_TNONE)
    {
        fputs("null", pFile);
    }
    else if (pScalar->iType == LUA_TBOOLEAN)
    {
        Bool(pFile, pScalar->dValue != 0.0);
    }
    else if (pScalar->iType == LUA_TNUMBER)
    {
        if (IsInt(pScalar->dValue))
        {
            fprintf(pFile, "%d", (int)pScalar->dValue);
        }
        else
        {
            D6(pFile, pScalar->dValue);
        }
    }
    else
    {
        Str(pFile, lua_typename(LuaHelper::mState, pScalar->iType));
    }
}

const void* ElementOf(lua_State* L, int iTable)
{
    RawField(L, iTable, "cp");
    const void* pElement = lua_type(L, -1) == LUA_TLIGHTUSERDATA ? lua_touserdata(L, -1) : 0;
    lua_pop(L, 1);
    return pElement;
}

Seen* FindSeen(const void* pTable)
{
    const unsigned int uiStart = (unsigned int)(((uintptr_t)pTable >> 3) * 2654435761u);
    for (unsigned int i = 0; i < kSeenSlots; ++i)
    {
        Seen& kSeen = saSeen[(uiStart + i) & (kSeenSlots - 1)];
        if (!kSeen.pTable || kSeen.pTable == pTable)
        {
            return &kSeen;
        }
    }
    return 0;
}

bool KeyOk(lua_State* L)
{
    const int iType = lua_type(L, -2);
    if (iType == LUA_TSTRING)
    {
        return lua_tostring(L, -2)[0] != '_';
    }
    if (iType == LUA_TNUMBER)
    {
        return IsInt(lua_tonumber(L, -2));
    }
    return false;
}

bool Segment(lua_State* L, char* pcPath, size_t uiLen, size_t& ruiOut)
{
    if (!KeyOk(L))
    {
        return false;
    }
    const int iWritten = lua_type(L, -2) == LUA_TSTRING
                             ? snprintf(pcPath + uiLen, kPathCap - uiLen, ".%s", lua_tostring(L, -2))
                             : snprintf(pcPath + uiLen, kPathCap - uiLen, "[%d]", (int)lua_tonumber(L, -2));
    if (iWritten < 0 || uiLen + (size_t)iWritten >= kPathCap)
    {
        pcPath[uiLen] = 0;
        sbLuaTruncated = true;
        return false;
    }
    ruiOut = uiLen + (size_t)iWritten;
    return true;
}

void AddName(lua_State* L)
{
    const size_t uiLen = lua_strlen(L, -1);
    const char* pcText = lua_tostring(L, -1);
    if (!uiLen || uiLen > kMaxNameLen || strlen(pcText) != uiLen)
    {
        return;
    }
    if (suNames >= kMaxNames || suNameText + uiLen + 1 > kNameBytes)
    {
        sbLuaTruncated = true;
        return;
    }
    saNames[suNames].uiHash = PblHash(pcText);
    saNames[suNames].uiText = suNameText;
    memcpy(sacNameText + suNameText, pcText, uiLen + 1);
    suNameText += (unsigned int)uiLen + 1;
    ++suNames;
}

void AddAlias(lua_State* L, int iTable, const char* pcPath)
{
    const void* pElement = ElementOf(L, iTable);
    if (!pElement)
    {
        return;
    }
    const size_t uiLen = strlen(pcPath) + 1;
    if (suAlias >= kMaxAlias || suAliasText + uiLen > kAliasBytes)
    {
        sbLuaTruncated = true;
        return;
    }
    Alias& kAlias = saAlias[suAlias++];
    kAlias.pElement = pElement;
    kAlias.uiPath = suAliasText;
    memcpy(sacAliasText + suAliasText, pcPath, uiLen);
    suAliasText += (unsigned int)uiLen;
    kAlias.kHide = ReadScalar(L, iTable, "bUiHide");
    kAlias.kWant = ReadScalar(L, iTable, "bUiWant");
}

void LuaDepths(lua_State* L, int iTable, int iDepth)
{
    const void* pTable = lua_topointer(L, iTable);
    Seen* pSeen = FindSeen(pTable);
    if (!pSeen || (pSeen->pTable && pSeen->iDepth <= iDepth))
    {
        return;
    }
    if (suLuaNodes >= kLuaNodeCap)
    {
        sbLuaTruncated = true;
        return;
    }
    ++suLuaNodes;
    const bool bNew = !pSeen->pTable;
    pSeen->pTable = pTable;
    pSeen->iDepth = iDepth;
    lua_pushnil(L);
    while (lua_next(L, iTable))
    {
        if (KeyOk(L))
        {
            const int iType = lua_type(L, -1);
            if (iType == LUA_TSTRING && bNew)
            {
                AddName(L);
            }
            else if (iType == LUA_TTABLE)
            {
                if (iDepth < kLuaDepthCap)
                {
                    LuaDepths(L, lua_gettop(L), iDepth + 1);
                }
                else
                {
                    const Seen* pChild = FindSeen(lua_topointer(L, -1));
                    if (!pChild || !pChild->pTable)
                    {
                        sbLuaTruncated = true;
                    }
                }
            }
        }
        lua_pop(L, 1);
    }
}

void LuaPaths(lua_State* L, int iTable, int iDepth, char* pcPath, size_t uiLen)
{
    if (suLuaPaths >= kLuaNodeCap)
    {
        sbLuaTruncated = true;
        return;
    }
    ++suLuaPaths;
    lua_pushnil(L);
    while (lua_next(L, iTable))
    {
        size_t uiChild;
        if (lua_type(L, -1) == LUA_TTABLE && Segment(L, pcPath, uiLen, uiChild))
        {
            const int iValue = lua_gettop(L);
            AddAlias(L, iValue, pcPath);
            const Seen* pSeen = FindSeen(lua_topointer(L, iValue));
            if (pSeen && pSeen->pTable && pSeen->iDepth == iDepth + 1)
            {
                LuaPaths(L, iValue, iDepth + 1, pcPath, uiChild);
            }
            pcPath[uiLen] = 0;
        }
        lua_pop(L, 1);
    }
}

void AddRoot(const char* pcName)
{
    if (!pcName || !pcName[0] || suRoots >= kMaxRoots)
    {
        return;
    }
    for (unsigned int i = 0; i < suRoots; ++i)
    {
        if (strcmp(sapcRoots[i], pcName) == 0)
        {
            return;
        }
    }
    sapcRoots[suRoots++] = pcName;
}

int CompareAlias(const void* pA, const void* pB)
{
    const Alias& kA = *(const Alias*)pA;
    const Alias& kB = *(const Alias*)pB;
    if (kA.pElement != kB.pElement)
    {
        return (uintptr_t)kA.pElement < (uintptr_t)kB.pElement ? -1 : 1;
    }
    return strcmp(sacAliasText + kA.uiPath, sacAliasText + kB.uiPath);
}

int CompareTexName(const void* pA, const void* pB)
{
    const TexName& kA = *(const TexName*)pA;
    const TexName& kB = *(const TexName*)pB;
    if (kA.uiHash != kB.uiHash)
    {
        return kA.uiHash < kB.uiHash ? -1 : 1;
    }
    return strcmp(sacNameText + kA.uiText, sacNameText + kB.uiText);
}

void WalkLua()
{
    suAlias = 0;
    suAliasText = 0;
    suNames = 0;
    suNameText = 0;
    suRoots = 0;
    suRootTables = 0;
    suLuaNodes = 0;
    suLuaPaths = 0;
    sbLuaTruncated = false;
    memset(saSeen, 0, sizeof(saSeen));
    for (unsigned int i = 0; i < sizeof(kapcPulse) / sizeof(kapcPulse[0]); ++i)
    {
        sakPulse[i].iType = LUA_TNIL;
        sakPulse[i].dValue = 0.0;
    }
    lua_State* L = LuaHelper::mState;
    if (!L)
    {
        return;
    }
    const GuiManager* pGui = GuiManager::Instance(0);
    for (int i = 0; i <= pGui->mScreenStackPos && i < 32; ++i)
    {
        if (pGui->mScreenStack[i])
        {
            AddRoot(pGui->mScreenStack[i]->GetNameStr());
        }
    }
    AddRoot(pGui->mCurrentPopup);
    const char* apcTables[32];
    const int iTables = UiSystem::DocumentTables(apcTables, 32);
    for (int i = 0; i < iTables; ++i)
    {
        AddRoot(apcTables[i]);
    }

    const int iTop = lua_gettop(L);
    if (!lua_checkstack(L, 96))
    {
        sbLuaTruncated = true;
        return;
    }
    for (unsigned int i = 0; i < sizeof(kapcPulse) / sizeof(kapcPulse[0]); ++i)
    {
        sakPulse[i] = ReadScalar(L, LUA_GLOBALSINDEX, kapcPulse[i]);
    }
    for (unsigned int i = 0; i < suRoots; ++i)
    {
        if (Global(L, sapcRoots[i]))
        {
            LuaDepths(L, lua_gettop(L), 0);
        }
        lua_settop(L, iTop);
    }
    char acPath[kPathCap];
    for (unsigned int i = 0; i < suRoots; ++i)
    {
        if (Global(L, sapcRoots[i]))
        {
            const void* pTable = lua_topointer(L, -1);
            bool bDone = false;
            for (unsigned int j = 0; j < suRootTables; ++j)
            {
                bDone = bDone || sapRootTables[j] == pTable;
            }
            const size_t uiLen = strlen(sapcRoots[i]);
            if (!bDone && uiLen < kPathCap)
            {
                sapRootTables[suRootTables++] = pTable;
                memcpy(acPath, sapcRoots[i], uiLen + 1);
                AddAlias(L, lua_gettop(L), acPath);
                LuaPaths(L, lua_gettop(L), 0, acPath, uiLen);
            }
        }
        lua_settop(L, iTop);
    }
    lua_settop(L, iTop);
    qsort(saAlias, suAlias, sizeof(saAlias[0]), CompareAlias);
    qsort(saNames, suNames, sizeof(saNames[0]), CompareTexName);
}

const char* TextureName(unsigned int uiHash)
{
    if (const char* pcName = RedTexture::DumpName(uiHash))
    {
        return pcName;
    }
    unsigned int uiLow = 0;
    unsigned int uiHigh = suNames;
    while (uiLow < uiHigh)
    {
        const unsigned int uiMid = (uiLow + uiHigh) / 2;
        if (saNames[uiMid].uiHash < uiHash)
        {
            uiLow = uiMid + 1;
        }
        else
        {
            uiHigh = uiMid;
        }
    }
    return uiLow < suNames && saNames[uiLow].uiHash == uiHash ? sacNameText + saNames[uiLow].uiText : 0;
}

void Texture(FILE* pFile, unsigned int uiHash)
{
    unsigned int uiPlayer = 0;
    for (PblList<RedMoviePlayerBase>::Itor it = RedMoviePlayerBase::sMovieList.Begin();
         uiHash && it != RedMoviePlayerBase::sMovieList.End(); ++it, ++uiPlayer)
    {
        for (unsigned int i = 0; i < it->mNumTextures; ++i)
        {
            if (it->CreateTextureHash(i) == uiHash)
            {
                fprintf(pFile, "\"movie:%u:%u\",\"texture_name\":null", uiPlayer, i);
                return;
            }
        }
    }
    Hash(pFile, uiHash);
    fputs(",\"texture_name\":", pFile);
    Str(pFile, TextureName(uiHash));
}

void AliasRange(const void* pElement, unsigned int& ruiFirst, unsigned int& ruiEnd)
{
    unsigned int uiLow = 0;
    unsigned int uiHigh = suAlias;
    while (uiLow < uiHigh)
    {
        const unsigned int uiMid = (uiLow + uiHigh) / 2;
        if ((uintptr_t)saAlias[uiMid].pElement < (uintptr_t)pElement)
        {
            uiLow = uiMid + 1;
        }
        else
        {
            uiHigh = uiMid;
        }
    }
    ruiFirst = uiLow;
    while (uiLow < suAlias && saAlias[uiLow].pElement == pElement)
    {
        ++uiLow;
    }
    ruiEnd = uiLow;
}

void AddEngine(const void* pElement, const char* pcPath)
{
    const size_t uiLen = strlen(pcPath) + 1;
    if (suEngine >= kMaxEngine || suEngineText + uiLen > kEngineBytes)
    {
        sbTruncated = true;
        return;
    }
    EngineRef& kRef = saEngine[suEngine];
    kRef.pElement = pElement;
    kRef.uiOrder = suEngine;
    kRef.uiPath = suEngineText;
    memcpy(sacEngineText + suEngineText, pcPath, uiLen);
    suEngineText += (unsigned int)uiLen;
    ++suEngine;
}

int CompareEngine(const void* pA, const void* pB)
{
    const EngineRef& kA = *(const EngineRef*)pA;
    const EngineRef& kB = *(const EngineRef*)pB;
    if (kA.pElement != kB.pElement)
    {
        return (uintptr_t)kA.pElement < (uintptr_t)kB.pElement ? -1 : 1;
    }
    return kA.uiOrder < kB.uiOrder ? -1 : (kA.uiOrder > kB.uiOrder ? 1 : 0);
}

const char* EnginePath(const void* pElement)
{
    unsigned int uiLow = 0;
    unsigned int uiHigh = suEngine;
    while (uiLow < uiHigh)
    {
        const unsigned int uiMid = (uiLow + uiHigh) / 2;
        if ((uintptr_t)saEngine[uiMid].pElement < (uintptr_t)pElement)
        {
            uiLow = uiMid + 1;
        }
        else
        {
            uiHigh = uiMid;
        }
    }
    return uiLow < suEngine && saEngine[uiLow].pElement == pElement
               ? sacEngineText + saEngine[uiLow].uiPath
               : 0;
}

const char* Current()
{
    return GuiManager::Instance(0)->GetCurrentScreen();
}

bool Quiet()
{
    return !gLoading && GuiManager::Instance(0)->mEventQueue.GetList().GetCount() == 0;
}

bool Same(const char* pcA, const char* pcB)
{
    return _stricmp(pcA, pcB) == 0;
}

const char* FileName(const char* pcPath)
{
    const char* pcSlash = strrchr(pcPath, '\\');
    const char* pcFwd = strrchr(pcPath, '/');
    if (pcFwd > pcSlash)
    {
        pcSlash = pcFwd;
    }
    return pcSlash ? pcSlash + 1 : pcPath;
}

const char* Build()
{
#ifdef OPENSWBF2_RIDERLINK
    return UIDUMP_STR(OPENSWBF2_RIDERLINK);
#else
    return "Release";
#endif
}

const char* Platform()
{
#ifdef _WIN64
    return "Win64";
#else
    return "Win32";
#endif
}

void RunHeader(Json& j)
{
    Key(j, "format");
    fputs("1", j.pFile);
    Key(j, "build");
    Str(j.pFile, Build());
    Key(j, "platform");
    Str(j.pFile, Platform());
    Key(j, "resolution");
    const int aiRes[2] = { pcWidth, pcHeight };
    IntArray(j.pFile, aiRes, 2);
    Key(j, "state");
    const bool bGalactic = strcmp(gUiDumpList, "galactic") == 0;
    Str(j.pFile, bGalactic ? "galactic" : (sbMission ? "mission" : "shell"));
    Key(j, "mission");
    Str(j.pFile, sbMission && GameLoop::mMissionScript[0] ? GameLoop::mMissionScript : 0);
    Key(j, "uistate");
    Str(j.pFile, gUiDumpState[0] ? FileName(gUiDumpState) : 0);
}

struct Frame
{
    unsigned int uiBackW;
    unsigned int uiBackH;
    unsigned int uiClientW;
    unsigned int uiClientH;
    DisplayLogic::PresentRect kPresent;
    float fDpPerPx;
};

Frame GetFrame()
{
    Frame k;
    k.uiBackW = RedRenderer::m_d3dpp.BackBufferWidth;
    k.uiBackH = RedRenderer::m_d3dpp.BackBufferHeight;
    k.uiClientW = RedRenderer::m_clientW;
    k.uiClientH = RedRenderer::m_clientH;
    if (sbMission)
    {
        const DisplayLogic::PresentRect kRect = { 0, 0, k.uiClientW, k.uiClientH };
        k.kPresent = kRect;
        k.fDpPerPx = 1.0f / UiSystem::FrameScale();
    }
    else
    {
        k.kPresent = DisplayLogic::ShellPresentRect(kShellW, kShellH, k.uiClientW, k.uiClientH);
        const float fClientPerBack = (float)k.kPresent.uiHeight / (float)k.uiBackH;
        const float fClientPerDp = (float)k.kPresent.uiHeight / (float)kShellH;
        k.fDpPerPx = fClientPerBack / fClientPerDp;
    }
    return k;
}

const char* TypeName(RedInterfaceElement* pElement)
{
    if (pElement->IsScreenGroup())
    {
        return "screen_group";
    }
    if (pElement->IsGroup())
    {
        return "group";
    }
    if (pElement->IsFlashyText())
    {
        return "flashy_text";
    }
    if (pElement->IsText())
    {
        return "text";
    }
    if (pElement->IsMaskedBitmap())
    {
        return "masked_bitmap";
    }
    if (pElement->IsBitmap())
    {
        return "bitmap";
    }
    if (pElement->IsBorderElement())
    {
        return "border";
    }
    if (pElement->IsModel())
    {
        return "model";
    }
    return "other";
}

const char* FontName(unsigned int uiHash)
{
    if (uiHash == RedFont::GAMEFONT_LARGE)
    {
        return "gamefont_large";
    }
    if (uiHash == RedFont::GAMEFONT_MEDIUM)
    {
        return "gamefont_medium";
    }
    if (uiHash == RedFont::GAMEFONT_SMALL)
    {
        return "gamefont_small";
    }
    if (uiHash == RedFont::GAMEFONT_TINY)
    {
        return "gamefont_tiny";
    }
    if (uiHash == RedFont::GAMEFONT_SUPER_TINY)
    {
        return "gamefont_super_tiny";
    }
    return 0;
}

void MakePath(char* pcOut, size_t uiCap, const char* pcScreen, unsigned int uiGroup, const char* pcPath)
{
    const int iWritten = snprintf(pcOut, uiCap, "%s/%u/%s", pcScreen, uiGroup, pcPath);
    if (iWritten < 0 || (size_t)iWritten >= uiCap)
    {
        sbTruncated = true;
    }
}

bool WorldBox(const RedHotSpot& kHot, float* pfOut)
{
    bool bSet = false;
    const float afLocal[4][2] = { { kHot.m_fLeft, kHot.m_fTop },
                                  { kHot.m_fRight, kHot.m_fTop },
                                  { kHot.m_fLeft, kHot.m_fBottom },
                                  { kHot.m_fRight, kHot.m_fBottom } };
    const float fW = (float)RedInterfaceScreen::GetScreenWidth();
    const float fH = (float)RedInterfaceScreen::GetScreenHeight();
    for (unsigned int i = 0; i < 4; ++i)
    {
        const float fLX = afLocal[i][0];
        const float fLY = afLocal[i][1];
        const float fX = fLX * kHot.m_mWorld[0][0] + fLY * kHot.m_mWorld[1][0] + kHot.m_mWorld[2][0];
        const float fY = fLX * kHot.m_mWorld[0][1] + fLY * kHot.m_mWorld[1][1] + kHot.m_mWorld[2][1];
        const float fZ = fLX * kHot.m_mWorld[0][2] + fLY * kHot.m_mWorld[1][2] + kHot.m_mWorld[2][2];
        bSet = bSet || fZ != 0.0f;
        const float fInvZ = fZ != 0.0f ? -1.0f / fZ : 0.0f;
        const float fPX = (fX * fInvZ + 1.0f) * fW * 0.5f;
        const float fPY = (1.0f - fY * fInvZ) * fH * 0.5f;
        if (!i || fPX < pfOut[0])
        {
            pfOut[0] = fPX;
        }
        if (!i || fPY < pfOut[1])
        {
            pfOut[1] = fPY;
        }
        if (!i || fPX > pfOut[2])
        {
            pfOut[2] = fPX;
        }
        if (!i || fPY > pfOut[3])
        {
            pfOut[3] = fPY;
        }
    }
    return bSet;
}

const unsigned int kMaxMeshBytes = 1 << 24;
const unsigned int kMaxBaselines = 80;

struct MeshBox
{
    float afBox[4];
    unsigned int uiPoints;
    unsigned int uiBoned;
    unsigned int uiUnread;
};

void MeshPoint(MeshBox& rBox, const PblMatrix& mWorld, const PblMatrix& mViewProj, const PblVector3& vLocal,
               float fShift)
{
    const PblVector3 vWorld = mWorld.ApplyTransform(vLocal);
    float afClip[4];
    for (unsigned int j = 0; j < 4; ++j)
    {
        afClip[j] = vWorld.x * mViewProj.m[0][j] + vWorld.y * mViewProj.m[1][j] +
                    vWorld.z * mViewProj.m[2][j] + mViewProj.m[3][j];
    }
    const float fW = (float)RedInterfaceScreen::GetScreenWidth();
    const float fH = (float)RedInterfaceScreen::GetScreenHeight();
    float afPoint[4] = { 0.0f, 0.0f, fW, fH };
    if (afClip[3] > 0.0f)
    {
        afPoint[0] = afPoint[2] = (afClip[0] / afClip[3] + fShift + 1.0f) * fW * 0.5f;
        afPoint[1] = afPoint[3] = (1.0f - afClip[1] / afClip[3]) * fH * 0.5f;
    }
    const bool bFirst = rBox.uiPoints == 0;
    for (unsigned int i = 0; i < 4; ++i)
    {
        const bool bLess = i < 2 ? afPoint[i] < rBox.afBox[i] : afPoint[i] > rBox.afBox[i];
        rBox.afBox[i] = bFirst || bLess ? afPoint[i] : rBox.afBox[i];
    }
    ++rBox.uiPoints;
}

bool SegmentPoints(MeshBox& rBox, const pcShaderSegment& rSegment, const PblMatrix& mWorld,
                   const PblMatrix& mViewProj, float fShift)
{
    const pcRedPrimitive* pPrim = rSegment.m_pPrimitive;
    const pcRedVertexBuffer* pBuffer = pPrim ? pPrim->m_vertexBuffer : 0;
    if (!pBuffer || !pBuffer->m_buffer || !pPrim->m_vertexFormat)
    {
        return false;
    }
    const unsigned int uiFormat = pPrim->m_vertexFormat->m_uiVertexBufferRVF;
    const unsigned int uiSize = pBuffer->m_vertexSize;
    const unsigned int uiCount = pPrim->m_numVertices;
    const unsigned int uiComponents = (uiFormat & 3) + 1;
    const bool bCompressed = (uiFormat & 0x1000) != 0;
    const unsigned int uiNeed = bCompressed ? (uiComponents > 2 ? 8u : 4u) : uiComponents * 4u;
    if (!(uiFormat & 3) || !uiCount || uiSize < uiNeed || uiCount > kMaxMeshBytes / uiSize)
    {
        return false;
    }
    unsigned char* pucData = (unsigned char*)malloc(uiCount * uiSize);
    if (!pucData)
    {
        return false;
    }
    const bool bRead = RedGetBackendD3D11().ReadBuffer(pBuffer->m_buffer, pPrim->m_startVertex * uiSize,
                                                       uiCount * uiSize, pucData) == RED_OK;
    const PblBox& kBox = pPrim->m_bbox;
    const PblVector3 vScale = (kBox._vMax - kBox._vMin) * (1.0f / 65534.0f);
    const PblVector3 vCentre = (kBox._vMax + kBox._vMin) * 0.5f;
    for (unsigned int i = 0; bRead && i < uiCount; ++i)
    {
        const unsigned char* pucVertex = pucData + (size_t)i * uiSize;
        PblVector3 vLocal(0.0f, 0.0f, 0.0f);
        if (bCompressed)
        {
            short asPos[3] = { 0, 0, 0 };
            memcpy(asPos, pucVertex, (uiComponents > 2 ? 3 : 2) * sizeof(short));
            vLocal.x = asPos[0] * vScale.x + vCentre.x;
            vLocal.y = asPos[1] * vScale.y + vCentre.y;
            vLocal.z = uiComponents > 2 ? asPos[2] * vScale.z + vCentre.z : vCentre.z;
        }
        else
        {
            float afPos[3] = { 0.0f, 0.0f, 0.0f };
            memcpy(afPos, pucVertex, (uiComponents > 3 ? 3 : uiComponents) * sizeof(float));
            vLocal = PblVector3(afPos[0], afPos[1], afPos[2]);
        }
        MeshPoint(rBox, mWorld, mViewProj, vLocal, fShift);
    }
    free(pucData);
    return bRead;
}

bool MeshBounds(Red3DModelElementLite& rModel, const PblMatrix& mContext, const PblMatrix& mViewProj,
                MeshBox& rBox)
{
    memset(&rBox, 0, sizeof(rBox));
    if (!rModel.GetLocalBounds())
    {
        return false;
    }
    const RedModel* pModel = rModel.GetModel();
    const RedSkeleton* pSkeleton = pModel->GetSkeleton();
    RedPose kPose;
    kPose.Clear();
    kPose.BindToSkeleton(0);
    PblMatrix mWorld;
    rModel.GetDrawMatrix(mContext, mWorld);
    pModel->SetupPose(kPose);
    kPose.BindToSkeleton(pSkeleton);
    for (int i = 0; i < pModel->_iNumSegments; ++i)
    {
        const RedSegment* pSegment = pModel->_apSegments[i];
        if (pSegment->m_uiNumBones > 0)
        {
            ++rBox.uiBoned;
            continue;
        }
        const pcShaderSegment* pShader = dynamic_cast<const pcShaderSegment*>(pSegment);
        if (!pShader || !pSkeleton || pSegment->m_uiBoneIndex >= pSkeleton->GetNumBones() ||
            pSegment->m_uiBoneIndex > 255)
        {
            ++rBox.uiUnread;
            continue;
        }
        const unsigned char ucBone = (unsigned char)pSegment->m_uiBoneIndex;
        PblMatrix mBone;
        kPose.GetHardSkinMatrices(&mBone, &ucBone, 1);
        if (!SegmentPoints(rBox, *pShader, mBone * mWorld, mViewProj, rModel.GetScreenShiftX()))
        {
            ++rBox.uiUnread;
        }
    }
    return rBox.uiPoints > 0 && !rBox.uiBoned && !rBox.uiUnread;
}

void LocalBounds(const float* pfX, const float* pfY, unsigned int uiStride, unsigned int uiCount,
                 float* pfLocal)
{
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        const float fX = *(const float*)((const char*)pfX + i * uiStride);
        const float fY = *(const float*)((const char*)pfY + i * uiStride);
        pfLocal[0] = i && pfLocal[0] < fX ? pfLocal[0] : fX;
        pfLocal[1] = i && pfLocal[1] < fY ? pfLocal[1] : fY;
        pfLocal[2] = i && pfLocal[2] > fX ? pfLocal[2] : fX;
        pfLocal[3] = i && pfLocal[3] > fY ? pfLocal[3] : fY;
    }
}

void Bytes(FILE* pFile, const unsigned char* pucBytes)
{
    fprintf(pFile, "[%u,%u,%u,%u]", (unsigned int)pucBytes[0], (unsigned int)pucBytes[1],
            (unsigned int)pucBytes[2], (unsigned int)pucBytes[3]);
}

void PxDp(FILE* pFile, const char* pcName, const float* pfPx, float fDpPerPx)
{
    float afDp[4];
    for (unsigned int i = 0; i < 4; ++i)
    {
        afDp[i] = pfPx[i] * fDpPerPx;
    }
    fprintf(pFile, ",\"%s_px\":", pcName);
    F3Array(pFile, pfPx, 4);
    fprintf(pFile, ",\"%s_dp\":", pcName);
    F3Array(pFile, afDp, 4);
}

struct ScanVisitor : RedLayoutVisitor
{
    unsigned int uiActiveFlashy;

    virtual void Visit(RedInterfaceElement* pElement, const char* pcScreen, unsigned int uiGroup,
                       const char* pcPath, const PblMatrix&, float, float, bool, bool, unsigned char,
                       const RedColor&)
    {
        if (pElement->IsFlashyText() &&
            FlashyTextManager::IsElementActive(static_cast<FlashyTextElement*>(pElement)))
        {
            ++uiActiveFlashy;
        }
        char acPath[160];
        MakePath(acPath, sizeof(acPath), pcScreen, uiGroup, pcPath);
        AddEngine(pElement, acPath);
        for (unsigned int i = 0; i < suHud; ++i)
        {
            if (saHud[i].pElement == pElement && !saHud[i].acPath[0])
            {
                MakePath(saHud[i].acPath, sizeof(saHud[i].acPath), pcScreen, uiGroup, pcPath);
            }
        }
    }
};

struct ElementVisitor : RedLayoutVisitor
{
    Json* pJson;
    float fDpPerPx;

    void Rects(const PblMatrix& mContext, const float* pfLocal)
    {
        FILE* pFile = pJson->pFile;
        float afPx[4];
        RedInterfaceScreen::ProjectRectBox(mContext, pfLocal[0], pfLocal[1], pfLocal[2], pfLocal[3],
                                           afPx[0], afPx[1], afPx[2], afPx[3]);
        float afDp[4];
        float afLayout[4];
        for (unsigned int i = 0; i < 4; ++i)
        {
            afDp[i] = afPx[i] * fDpPerPx;
            afLayout[i] = RedInterfaceScreen::ScreenToLayout(afPx[i]);
        }
        fputs(",\"rect_px\":", pFile);
        F3Array(pFile, afPx, 4);
        fputs(",\"rect_dp\":", pFile);
        F3Array(pFile, afDp, 4);
        fputs(",\"rect_layout\":", pFile);
        F3Array(pFile, afLayout, 4);
    }

    void Text(RedTextElement* pText)
    {
        FILE* pFile = pJson->pFile;
        fputs(",\"text\":", pFile);
        Str16(pFile, pText->m_text.GetData());
        pText->GetWrappedText(sausLines, sizeof(sausLines) / sizeof(sausLines[0]));
        fputs(",\"lines\":", pFile);
        Str16(pFile, sausLines);
        fprintf(pFile, ",\"num_lines\":%u,\"extent\":%d,\"max_line_extent\":%u",
                (unsigned int)pText->m_uiNumLines, (int)pText->m_iTextExtent,
                (unsigned int)pText->m_uiMaxLineExtent);
        const RedFont* pFont = pText->GetFont();
        fputs(",\"font\":", pFile);
        if (!pFont)
        {
            fputs("null", pFile);
        }
        else if (FontName(pFont->m_crcName))
        {
            Str(pFile, FontName(pFont->m_crcName));
        }
        else
        {
            Hash(pFile, pFont->m_crcName);
        }
        fputs(",\"font_h\":", pFile);
        if (pFont)
        {
            fprintf(pFile, "%u", (unsigned int)pFont->GetHeight());
        }
        else
        {
            fputs("null", pFile);
        }
        RedTextElement::TextHAlignT eH;
        RedTextElement::TextVAlignT eV;
        pText->GetTextAlign(eH, eV);
        unsigned int uiBoxW, uiBoxH;
        pText->GetTextBox(uiBoxW, uiBoxH);
        fprintf(pFile, ",\"align\":[%d,%d],\"box\":[%u,%u],\"scale\":", (int)eH, (int)eV, uiBoxW,
                uiBoxH);
        const float afScale[2] = { pText->m_fScaleX, pText->m_fScaleY };
        F6Array(pFile, afScale, 2);
        fprintf(pFile, ",\"leading\":%d,\"spacing\":%d,\"break\":%u,\"clip\":%u",
                (int)pText->m_leading, (int)pText->m_iSpacing, (unsigned int)pText->m_break,
                (unsigned int)pText->m_clip);
    }

    void Drawn(const PblMatrix& mContext, const float* pfLocal, bool bShadow)
    {
        float afPx[4];
        float afShadow[4];
        RedInterfaceScreen::ProjectDrawnBox(mContext, pfLocal[0], pfLocal[1], pfLocal[2], pfLocal[3], afPx,
                                            afShadow);
        PxDp(pJson->pFile, "rect_drawn", afPx, fDpPerPx);
        if (bShadow)
        {
            PxDp(pJson->pFile, "rect_shadow", afShadow, fDpPerPx);
        }
    }

    void Baselines(RedTextElement* pText, const PblMatrix& mContext)
    {
        FILE* pFile = pJson->pFile;
        const RedFont* pFont = pText->GetFont();
        const unsigned int uiLines = pFont ? (pText->m_uiNumLines < kMaxBaselines ? pText->m_uiNumLines
                                                                                   : kMaxBaselines)
                                           : 0;
        const int iHeight = pFont ? (int)pText->GetTextHeight() : 0;
        int iTop = 0;
        if (pText->m_valign == RedTextElement::TEXT_VALIGN_BOTTOM)
        {
            iTop = (int)pText->m_uiHeight - (int)pText->m_uiNumLines * iHeight;
        }
        else if (pText->m_valign == RedTextElement::TEXT_VALIGN_CENTER)
        {
            iTop = ((int)pText->m_uiHeight - (int)pText->m_uiNumLines * iHeight) / 2;
        }
        else if (pText->m_valign == RedTextElement::TEXT_VALIGN_BASELINE && pFont)
        {
            iTop = -(int)(pFont->m_iAscent * pText->m_fScaleY + 0.5f);
        }
        const float fBase = pFont ? floorf(UiSystem::FontBaseline(pFont) * pText->m_fScaleY + 0.5f) : 0.0f;
        float fAnchor = 0.0f;
        if (pText->m_halign == RedTextElement::TEXT_HALIGN_RIGHT)
        {
            fAnchor = (float)pText->m_uiWidth;
        }
        else if (pText->m_halign == RedTextElement::TEXT_HALIGN_CENTER)
        {
            fAnchor = (float)pText->m_uiWidth * 0.5f;
        }
        const bool bShadow = pText->m_eStyle == RedGlyphCacheElement::TEXT_STYLE_SHADOW;
        static const char* const sapcKey[4] = { "anchor_dp", "baseline_dp", "shadow_anchor_dp",
                                                "shadow_baseline_dp" };
        for (unsigned int k = 0; k < (bShadow ? 4u : 2u); ++k)
        {
            fprintf(pFile, ",\"%s\":[", sapcKey[k]);
            for (unsigned int i = 0; i < uiLines; ++i)
            {
                float afPoint[4];
                RedInterfaceScreen::ProjectPoint(mContext, fAnchor, (float)(iTop + (int)i * iHeight) + fBase,
                                                 afPoint[0], afPoint[1], afPoint[2], afPoint[3]);
                Comma(pFile, (int)i);
                F3(pFile, afPoint[k] * fDpPerPx);
            }
            fputc(']', pFile);
        }
    }

    void Flashy(FlashyTextElement* pFlashy, const PblMatrix& mContext)
    {
        FILE* pFile = pJson->pFile;
        fputs(",\"flashy\":{\"left\":", pFile);
        Hash(pFile, pFlashy->mHashLeft);
        fputs(",\"mid\":", pFile);
        Hash(pFile, pFlashy->mHashMid);
        fputs(",\"right\":", pFile);
        Hash(pFile, pFlashy->mHashRight);
        fputs(",\"left_name\":", pFile);
        Str(pFile, TextureName(pFlashy->mHashLeft));
        fputs(",\"mid_name\":", pFile);
        Str(pFile, TextureName(pFlashy->mHashMid));
        fputs(",\"right_name\":", pFile);
        Str(pFile, TextureName(pFlashy->mHashRight));
        fprintf(pFile, ",\"offset\":[%d,%d],\"expand\":[%d,%d],\"width\":%u,\"tail\":%u,\"state\":%u,\"time\":",
                (int)pFlashy->mBGOffsetX, (int)pFlashy->mBGOffsetY, (int)pFlashy->mBGExpandX,
                (int)pFlashy->mBGExpandY, (unsigned int)pFlashy->mWidth, (unsigned int)pFlashy->mTail,
                (unsigned int)pFlashy->mState);
        F6(pFile, pFlashy->mTime);
        fputs(",\"flipped\":", pFile);
        Bool(pFile, pFlashy->mFlipped != 0);
        fputs(",\"xflipped\":", pFile);
        Bool(pFile, pFlashy->mXFlipped != 0);
        fputs(",\"right_justify\":", pFile);
        Bool(pFile, pFlashy->mRightJustifyBG != 0);
        fputs(",\"draw_bg\":", pFile);
        Bool(pFile, pFlashy->mDrawBG != 0);
        fputs(",\"bg\":", pFile);
        float fLeft, fTop, fRight, fBottom;
        FlashyTextElement::BGQuad akQuad[3];
        if (pFlashy->GetBGLayout(fLeft, fTop, fRight, fBottom, akQuad))
        {
            fputc('[', pFile);
            for (int i = 0; i < 3; ++i)
            {
                Comma(pFile, i);
                float afPx[4];
                RedInterfaceScreen::ProjectRectBox(mContext, akQuad[i].fX0, akQuad[i].fY0,
                                                   akQuad[i].fX1, akQuad[i].fY1, afPx[0], afPx[1],
                                                   afPx[2], afPx[3]);
                const float afLocal[4] = { akQuad[i].fX0, akQuad[i].fY0, akQuad[i].fX1,
                                           akQuad[i].fY1 };
                fputs("{\"texture\":", pFile);
                Hash(pFile, akQuad[i].uHash);
                fputs(",\"local\":", pFile);
                F3Array(pFile, afLocal, 4);
                fputs(",\"px\":", pFile);
                F3Array(pFile, afPx, 4);
                fputc('}', pFile);
            }
            fputc(']', pFile);
        }
        else
        {
            fputs("null", pFile);
        }
        fputc('}', pFile);
    }

    void HotSpot(RedHotSpot* pHot, const PblMatrix& mContext)
    {
        FILE* pFile = pJson->pFile;
        fputs(",\"hotspot\":", pFile);
        if (!pHot)
        {
            fputs("null", pFile);
            return;
        }
        const float afLocal[4] = { pHot->m_fLeft, pHot->m_fTop, pHot->m_fRight, pHot->m_fBottom };
        float afPx[4];
        RedInterfaceScreen::ProjectRectBox(mContext, afLocal[0], afLocal[1], afLocal[2], afLocal[3],
                                           afPx[0], afPx[1], afPx[2], afPx[3]);
        float afWorld[4];
        const bool bWorld = WorldBox(*pHot, afWorld);
        fputs("{\"local\":", pFile);
        F3Array(pFile, afLocal, 4);
        fputs(",\"px\":", pFile);
        F3Array(pFile, afPx, 4);
        fputs(",\"world_px\":", pFile);
        if (bWorld)
        {
            F3Array(pFile, afWorld, 4);
        }
        else
        {
            fputs("null", pFile);
        }
        fputc('}', pFile);
    }

    virtual void Visit(RedInterfaceElement* pElement, const char* pcScreen, unsigned int uiGroup,
                       const char* pcPath, const PblMatrix& mContext, float fSX, float fSY,
                       bool bEnabled, bool bVisible, unsigned char ucAlpha, const RedColor& kColor)
    {
        FILE* pFile = pJson->pFile;
        Sep(*pJson);
        char acPath[160];
        MakePath(acPath, sizeof(acPath), pcScreen, uiGroup, pcPath);
        fputs("{\"path\":", pFile);
        Str(pFile, acPath);
        fputs(",\"parent\":", pFile);
        unsigned int uiIndex = uiGroup;
        if (strcmp(pcPath, "root") == 0)
        {
            fputs("null", pFile);
        }
        else
        {
            const char* pcDot = strrchr(pcPath, '.');
            char acParent[160];
            if (pcDot)
            {
                snprintf(acParent, sizeof(acParent), "%s/%u/%.*s", pcScreen, uiGroup,
                         (int)(pcDot - pcPath), pcPath);
                uiIndex = (unsigned int)strtoul(pcDot + 1, 0, 10);
            }
            else
            {
                MakePath(acParent, sizeof(acParent), pcScreen, uiGroup, "root");
                uiIndex = (unsigned int)strtoul(pcPath, 0, 10);
            }
            Str(pFile, acParent);
        }
        fprintf(pFile, ",\"index\":%u,\"crc\":", uiIndex);
        Hash(pFile, pElement->m_crcName);
        fputs(",\"type\":", pFile);
        Str(pFile, TypeName(pElement));
        fputs(",\"on\":", pFile);
        Bool(pFile, bEnabled);
        fputs(",\"vis\":", pFile);
        Bool(pFile, bVisible);
        fprintf(pFile, ",\"alpha\":%u,\"color\":[%u,%u,%u,%u]", (unsigned int)ucAlpha,
                (unsigned int)pElement->m_color.r, (unsigned int)pElement->m_color.g,
                (unsigned int)pElement->m_color.b, (unsigned int)pElement->m_color.a);
        const unsigned char aucRgba[4] = { kColor.r, kColor.g, kColor.b, kColor.a };
        fputs(",\"rgba\":", pFile);
        Bytes(pFile, aucRgba);
        fputs(",\"mirrored\":", pFile);
        Bool(pFile, pElement->IsMirrored());
        unsigned int uiFirst;
        unsigned int uiEnd;
        AliasRange(pElement, uiFirst, uiEnd);
        fputs(",\"lua\":[", pFile);
        const char* pcPrev = 0;
        for (unsigned int i = uiFirst; i < uiEnd; ++i)
        {
            const char* pcAlias = sacAliasText + saAlias[i].uiPath;
            if (pcPrev && strcmp(pcPrev, pcAlias) == 0)
            {
                continue;
            }
            Comma(pFile, pcPrev != 0);
            Str(pFile, pcAlias);
            pcPrev = pcAlias;
        }
        fputs("],\"ui_hide\":", pFile);
        WriteScalar(pFile, uiFirst < uiEnd ? &saAlias[uiFirst].kHide : 0);
        fputs(",\"ui_want\":", pFile);
        WriteScalar(pFile, uiFirst < uiEnd ? &saAlias[uiFirst].kWant : 0);
        const float afXform[7] = { mContext.m[0][0], mContext.m[0][1], mContext.m[1][0],
                                   mContext.m[1][1], mContext.m[3][0], mContext.m[3][1],
                                   mContext.m[3][2] };
        fputs(",\"xform\":{\"m\":", pFile);
        F6Array(pFile, afXform, 7);
        fputs(",\"sx\":", pFile);
        F6(pFile, fSX);
        fputs(",\"sy\":", pFile);
        F6(pFile, fSY);
        fputc('}', pFile);

        float afLocal[4];
        if (pElement->IsBitmap())
        {
            RedBitmapElement* pBitmap = static_cast<RedBitmapElement*>(pElement);
            pBitmap->GetRect(afLocal[0], afLocal[1], afLocal[2], afLocal[3]);
            Rects(mContext, afLocal);
            fputs(",\"texture\":", pFile);
            if (pBitmap->m_pInterfaceBitmapShader)
            {
                Texture(pFile, pBitmap->m_pInterfaceBitmapShader->GetTexture());
            }
            else
            {
                fputs("null,\"texture_name\":null", pFile);
            }
            float afUv[4];
            pBitmap->GetTexCoords(afUv[0], afUv[1], afUv[2], afUv[3]);
            fputs(",\"uv\":", pFile);
            F6Array(pFile, afUv, 4);
            const RedBitmapElement::BitmapVertexT* pDrawn = pBitmap->GetDrawnVertices();
            LocalBounds(&pDrawn[0].x, &pDrawn[0].y, sizeof(pDrawn[0]), 4, afLocal);
            Drawn(mContext, afLocal,
                  pBitmap->GetStyle() == RedBitmapElement::BITMAP_STYLE_SHADOW &&
                      pBitmap->GetBlendMode() != RedInterfaceElement::BLEND_ADDITIVE);
        }
        else if (pElement->IsBorderElement())
        {
            RedBorderElement* pBorder = static_cast<RedBorderElement*>(pElement);
            float afBorder[2];
            pBorder->GetBorderRect(afLocal[0], afLocal[1], afLocal[2], afLocal[3], afBorder[0],
                                   afBorder[1]);
            Rects(mContext, afLocal);
            float afUv[6];
            pBorder->GetBorderTexCoords(afUv[0], afUv[1], afUv[2], afUv[3], afUv[4], afUv[5]);
            const RedTexture* pTexture = pBorder->GetTexture();
            fputs(",\"border\":{\"local\":", pFile);
            F3Array(pFile, afLocal, 4);
            fputs(",\"size\":", pFile);
            F3Array(pFile, afBorder, 2);
            fputs(",\"uv\":", pFile);
            F6Array(pFile, afUv, 4);
            fputs(",\"border_uv\":", pFile);
            F6Array(pFile, afUv + 4, 2);
            fputs(",\"texture\":", pFile);
            if (pTexture)
            {
                Texture(pFile, pTexture->GetName());
            }
            else
            {
                fputs("null,\"texture_name\":null", pFile);
            }
            fputc('}', pFile);
            if (pBorder->CanRender())
            {
                const RedBorderElement::Vertex* pDrawn = pBorder->GetDrawnVertices();
                LocalBounds(&pDrawn[0].x, &pDrawn[0].y, sizeof(pDrawn[0]), RedBorderElement::kNumVertices,
                            afLocal);
                Drawn(mContext, afLocal,
                      pBorder->IsShadowed() && pBorder->GetBlendMode() != RedInterfaceElement::BLEND_ADDITIVE);
            }
        }
        else if (pElement->IsText())
        {
            RedTextElement* pText = static_cast<RedTextElement*>(pElement);
            if (pText->GetFont())
            {
                pText->GetRect(afLocal[0], afLocal[1], afLocal[2], afLocal[3]);
                Rects(mContext, afLocal);
            }
            Text(pText);
            Baselines(pText, mContext);
            if (pElement->IsFlashyText())
            {
                Flashy(static_cast<FlashyTextElement*>(pElement), mContext);
            }
        }
        else if (pElement->IsModel())
        {
            Red3DModelElementLite* pModel = static_cast<Red3DModelElementLite*>(pElement);
            PblMatrix mViewProj;
            const bool bViewProj = RedInterfaceScreen::DrawnViewProjection(strcmp(pcScreen, "full") == 0, mViewProj);
            float afBox[4];
            if (bViewProj && RedInterfaceScreen::ProjectModelBox(*pModel, mContext, mViewProj, afBox))
            {
                PxDp(pFile, "rect_drawn", afBox, fDpPerPx);
            }
            MeshBox kMesh;
            memset(&kMesh, 0, sizeof(kMesh));
            if (bViewProj && MeshBounds(*pModel, mContext, mViewProj, kMesh))
            {
                PxDp(pFile, "mesh", kMesh.afBox, fDpPerPx);
            }
            else
            {
                fputs(",\"mesh_px\":null,\"mesh_dp\":null", pFile);
            }
            fprintf(pFile, ",\"mesh_points\":%u,\"mesh_boned\":%u,\"mesh_unread\":%u", kMesh.uiPoints,
                    kMesh.uiBoned, kMesh.uiUnread);
        }
        HotSpot(pElement->m_pHotSpot, mContext);
        fputc('}', pFile);
    }
};

void FillHud()
{
    suHud = 0;
    if (!sbMission)
    {
        return;
    }
    for (HUD::Element* pElement = HUD::Element::GetFirst(); pElement;
         pElement = HUD::Element::GetNext(pElement))
    {
        if (suHud >= kMaxHud)
        {
            sbTruncated = true;
            break;
        }
        saHud[suHud].pElement = &pElement->GetRedInterfaceElement();
        saHud[suHud].acPath[0] = 0;
        ++suHud;
    }
}

void WriteHud(Json& j)
{
    Key(j, "hud");
    Begin(j, '[');
    unsigned int i = 0;
    for (HUD::Element* pElement = HUD::Element::GetFirst(); pElement && i < kMaxHud;
         pElement = HUD::Element::GetNext(pElement), ++i)
    {
        const HUD::Item::Factory* pFactory = pElement->GetFactory();
        Sep(j);
        fputs("{\"factory\":", j.pFile);
        Str(j.pFile, pFactory ? pFactory->GetName() : 0);
        fputs(",\"name\":", j.pFile);
        Str(j.pFile, pElement->GetName());
        fputs(",\"path\":", j.pFile);
        Str(j.pFile, saHud[i].acPath[0] ? saHud[i].acPath : 0);
        fputc('}', j.pFile);
    }
    End(j, ']');
}

int CompareNames(const void* pA, const void* pB);

bool Letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool Digits(const char* pc)
{
    return pc[0] && strspn(pc, "0123456789") == strlen(pc);
}

bool FormItem(lua_State* L, const char* pcTable, const char* pcPart, const char* pcTag, char* pcPath,
              size_t uiCap)
{
    const int iTop = lua_gettop(L);
    for (int i = 1;; ++i)
    {
        lua_settop(L, iTop);
        if (!Global(L, pcTable) || !Field(L, "uiForms") || !Index(L, i))
        {
            lua_settop(L, iTop);
            return false;
        }
        if (Field(L, pcPart) && Field(L, pcTag))
        {
            snprintf(pcPath, uiCap, "%s.uiForms[%d].%s.%s", pcTable, i, pcPart, pcTag);
            return true;
        }
    }
}

bool OpenList(lua_State* L, const char* pcTable, char* pcPath, size_t uiCap)
{
    const int iTop = lua_gettop(L);
    for (int i = 1;; ++i)
    {
        lua_settop(L, iTop);
        if (!Global(L, pcTable) || !Field(L, "uiForms") || !Index(L, i))
        {
            lua_settop(L, iTop);
            return false;
        }
        if (!Field(L, "dropdowns"))
        {
            continue;
        }
        const int iDrops = lua_gettop(L);
        const char* pcBest = 0;
        lua_pushnil(L);
        while (lua_next(L, iDrops))
        {
            if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TTABLE &&
                Truthy(L, lua_gettop(L), "expanded") && Truthy(L, lua_gettop(L), "listbox"))
            {
                const char* pcKey = lua_tostring(L, -2);
                if (!pcBest || strcmp(pcKey, pcBest) < 0)
                {
                    pcBest = pcKey;
                }
            }
            lua_pop(L, 1);
        }
        if (pcBest && Field(L, pcBest) && Field(L, "listbox"))
        {
            snprintf(pcPath, uiCap, "%s.uiForms[%d].dropdowns.%s.listbox", pcTable, i, pcBest);
            return true;
        }
    }
}

bool Append(char* pcPath, size_t uiCap, const char* pcFormat, const char* pcText, int iValue)
{
    const size_t uiLen = strlen(pcPath);
    const int iWritten = pcText ? snprintf(pcPath + uiLen, uiCap - uiLen, pcFormat, pcText)
                                : snprintf(pcPath + uiLen, uiCap - uiLen, pcFormat, iValue);
    return iWritten >= 0 && uiLen + (size_t)iWritten < uiCap;
}

const void* ResolveMirror(lua_State* L, const char* pcTable, const char* pcId, char* pcPath, size_t uiCap)
{
    if (!Letter(pcId[0]) || !Letter(pcId[1]) || pcId[2] != '_' || !pcId[3] || strlen(pcId) >= 64)
    {
        return 0;
    }
    const char acKind[3] = { pcId[0], pcId[1], 0 };
    const char* pcRest = pcId + 3;
    bool bFound = false;
    if (strcmp(acKind, "vb") == 0 || strcmp(acKind, "bt") == 0)
    {
        const char* pcPart = acKind[0] == 'v' ? "buttons" : "uiButtons";
        bFound = Global(L, pcTable) && Field(L, pcPart) && Field(L, pcRest);
        snprintf(pcPath, uiCap, "%s.%s.%s", pcTable, pcPart, pcRest);
    }
    else if (strcmp(acKind, "dd") == 0)
    {
        bFound = FormItem(L, pcTable, "dropdowns", pcRest, pcPath, uiCap) && Field(L, "button") &&
                 Append(pcPath, uiCap, ".button", 0, 0);
    }
    else if (strcmp(acKind, "sl") == 0)
    {
        const int iTop = lua_gettop(L);
        bFound = FormItem(L, pcTable, "sliders", pcRest, pcPath, uiCap);
        if (!bFound)
        {
            lua_settop(L, iTop);
            bFound = Global(L, pcTable) && Field(L, "sliders") && Field(L, pcRest) && Field(L, "sliderbg");
            snprintf(pcPath, uiCap, "%s.sliders.%s.sliderbg", pcTable, pcRest);
        }
    }
    else if (strcmp(acKind, "rb") == 0)
    {
        const char* pcUnder = strrchr(pcRest, '_');
        if (pcUnder && pcUnder > pcRest && Digits(pcUnder + 1))
        {
            char acTag[64];
            snprintf(acTag, sizeof(acTag), "%.*s", (int)(pcUnder - pcRest), pcRest);
            const int iItem = atoi(pcUnder + 1);
            bFound = FormItem(L, pcTable, "radiobuttons", acTag, pcPath, uiCap) && Index(L, iItem) &&
                     Field(L, "radiobutton") && Append(pcPath, uiCap, "[%d]", 0, iItem) &&
                     Append(pcPath, uiCap, ".radiobutton", 0, 0);
        }
    }
    else if ((strcmp(acKind, "li") == 0 || strcmp(acKind, "lh") == 0) && Digits(pcRest))
    {
        const int iTop = lua_gettop(L);
        bool bList = OpenList(L, pcTable, pcPath, uiCap);
        if (!bList)
        {
            lua_settop(L, iTop);
            bList = Global(L, pcTable) && Field(L, "listbox");
            snprintf(pcPath, uiCap, "%s.listbox", pcTable);
        }
        if (bList)
        {
            const int iList = lua_gettop(L);
            int iFirst = 1;
            lua_pushvalue(L, iList);
            if (Field(L, "Layout"))
            {
                const LuaScalar kFirst = ReadScalar(L, lua_gettop(L), "FirstShownIdx");
                if (kFirst.iType == LUA_TNUMBER)
                {
                    iFirst = (int)kFirst.dValue;
                }
            }
            lua_settop(L, iList);
            const int iRow = atoi(pcRest) - iFirst + 1;
            bFound = iRow >= 1 && Index(L, iRow) && Append(pcPath, uiCap, "[%d]", 0, iRow);
            if (bFound && acKind[1] == 'h')
            {
                bFound = Field(L, "slider") && Field(L, "sliderbg") && Append(pcPath, uiCap, ".slider.sliderbg", 0, 0);
            }
        }
    }
    else if (strcmp(acKind, "ls") == 0 && strcmp(pcRest, "bar") == 0)
    {
        bFound = OpenList(L, pcTable, pcPath, uiCap) && Field(L, "sliderbg") &&
                 Append(pcPath, uiCap, ".sliderbg", 0, 0);
    }
    return bFound ? ElementOf(L, lua_gettop(L)) : 0;
}

struct RmlVisitor : UiSystem::UiDocVisitor
{
    Json* pJson;
    bool bOpen;
    float fLeft;
    float fTop;
    float fDpRatio;
    unsigned int uiIndex;

    virtual void Frame(bool bHaveRect, int iLeft, int iTop, int iWidth, int iHeight, float fRatio)
    {
        FILE* pFile = pJson->pFile;
        Key(*pJson, "rml_frame");
        fputs("{\"available\":true,\"rect\":", pFile);
        if (bHaveRect)
        {
            fprintf(pFile, "[%d,%d,%d,%d],\"dp_ratio\":", iLeft, iTop, iWidth, iHeight);
            F6(pFile, fRatio);
        }
        else
        {
            fputs("null,\"dp_ratio\":null", pFile);
        }
        fputc('}', pFile);
        fLeft = (float)iLeft;
        fTop = (float)iTop;
        fDpRatio = bHaveRect ? fRatio : 0.0f;
        Key(*pJson, "rml");
        Begin(*pJson, '[');
        bOpen = true;
    }

    void Value(const UiSystem::UiDumpValue& kValue)
    {
        FILE* pFile = pJson->pFile;
        if (kValue.iKind == UiSystem::UI_NUMBER)
        {
            D6(pFile, kValue.dNumber);
        }
        else if (kValue.iKind == UiSystem::UI_BOOL)
        {
            Bool(pFile, kValue.bValue);
        }
        else
        {
            Str(pFile, kValue.pcText);
        }
    }

    void Values(const UiSystem::UiDocInfo& kInfo)
    {
        FILE* pFile = pJson->pFile;
        fputs(",\"values\":{", pFile);
        int i = 0;
        int iCount = 0;
        while (i < kInfo.iValueCount)
        {
            const UiSystem::UiDumpValue& kValue = kInfo.pkValues[i++];
            Comma(pFile, iCount++);
            Str(pFile, kValue.pcKey);
            fputc(':', pFile);
            if (kValue.iKind != UiSystem::UI_LIST)
            {
                Value(kValue);
                continue;
            }
            const int iRecords = (int)kValue.dNumber;
            fputc('[', pFile);
            for (int iRecord = 0; iRecord < iRecords; ++iRecord)
            {
                Comma(pFile, iRecord);
                fputc('{', pFile);
                int iField = 0;
                while (i < kInfo.iValueCount && kInfo.pkValues[i].iRecord == iRecord)
                {
                    const UiSystem::UiDumpValue& kField = kInfo.pkValues[i++];
                    Comma(pFile, iField++);
                    Str(pFile, kField.pcKey);
                    fputc(':', pFile);
                    Value(kField);
                }
                fputc('}', pFile);
            }
            fputc(']', pFile);
        }
        fputc('}', pFile);
    }

    void Held(const char* pcTable)
    {
        FILE* pFile = pJson->pFile;
        const size_t uiLen = strlen(pcTable);
        unsigned int uiCount = 0;
        for (unsigned int i = 0; i < suAlias; ++i)
        {
            const char* pcAlias = sacAliasText + saAlias[i].uiPath;
            const LuaScalar& kHide = saAlias[i].kHide;
            const bool bHeld = kHide.iType != LUA_TNIL && kHide.iType != LUA_TNONE &&
                               !(kHide.iType == LUA_TBOOLEAN && kHide.dValue == 0.0);
            if (!bHeld || strncmp(pcAlias, pcTable, uiLen) != 0 ||
                (pcAlias[uiLen] != '.' && pcAlias[uiLen] != '[' && pcAlias[uiLen] != 0))
            {
                continue;
            }
            const char* pcEngine = EnginePath(saAlias[i].pElement);
            if (pcEngine && uiCount >= kMaxEngine)
            {
                sbTruncated = true;
                break;
            }
            if (pcEngine)
            {
                sapcHeld[uiCount++] = pcEngine;
            }
        }
        qsort(sapcHeld, uiCount, sizeof(sapcHeld[0]), CompareNames);
        fputs(",\"held\":[", pFile);
        const char* pcPrev = 0;
        for (unsigned int i = 0; i < uiCount; ++i)
        {
            if (pcPrev && strcmp(pcPrev, sapcHeld[i]) == 0)
            {
                continue;
            }
            Comma(pFile, pcPrev != 0);
            Str(pFile, sapcHeld[i]);
            pcPrev = sapcHeld[i];
        }
        fputc(']', pFile);
    }

    void Source(const char* pcToken, const char* pcSource, const Rml::Rectanglef* pRect)
    {
        FILE* pFile = pJson->pFile;
        const char* pcLvl = pcSource && strncmp(pcSource, "lvl:", 4) == 0    ? pcSource + 4
                            : pcSource && strncmp(pcSource, "icon:", 5) == 0 ? pcSource + 5
                                                                              : 0;
        fputs("{\"token\":", pFile);
        Str(pFile, pcToken);
        fputs(",\"lvl\":", pFile);
        Str(pFile, pcLvl);
        fputs(",\"hash\":", pFile);
        if (pcLvl)
        {
            Hash(pFile, pcLvl[0] == '#' ? (unsigned int)strtoul(pcLvl + 1, 0, 16)
                                        : (unsigned int)PblHash(pcLvl));
        }
        else
        {
            fputs("null", pFile);
        }
        fputs(",\"uv\":", pFile);
        if (pRect)
        {
            const float afUv[4] = { pRect->Left(), pRect->Top(), pRect->Width(), pRect->Height() };
            F3Array(pFile, afUv, 4);
        }
        else
        {
            fputs("null", pFile);
        }
        fputc('}', pFile);
    }

    void Image(Rml::Element* pElement)
    {
        FILE* pFile = pJson->pFile;
        const Rml::Property* pProperty = pElement->GetProperty(Rml::PropertyId::Decorator);
        if (!pProperty || pProperty->value.GetType() != Rml::Variant::DECORATORSPTR ||
            !pProperty->value.GetReference<Rml::DecoratorsPtr>())
        {
            return;
        }
        const Rml::String& kValue = pProperty->value.GetReference<Rml::DecoratorsPtr>()->value;
        fputs(",\"image\":{\"decorator\":", pFile);
        Str(pFile, kValue.c_str());
        fputs(",\"sources\":[", pFile);
        const Rml::StyleSheet* pSheet = pElement->GetStyleSheet();
        int iCount = 0;
        size_t i = 0;
        while (i < kValue.size())
        {
            const size_t uiEnd = kValue.find_first_of("(), \t", i);
            const size_t uiStop = uiEnd == Rml::String::npos ? kValue.size() : uiEnd;
            if (uiStop > i)
            {
                const Rml::String kToken = kValue.substr(i, uiStop - i);
                if (kToken.compare(0, 4, "lvl:") == 0 || kToken.compare(0, 5, "icon:") == 0)
                {
                    Comma(pFile, iCount++);
                    Source(kToken.c_str(), kToken.c_str(), 0);
                }
                else if (const Rml::Sprite* pSprite = pSheet ? pSheet->GetSprite(kToken) : 0)
                {
                    Comma(pFile, iCount++);
                    Source(kToken.c_str(),
                           pSprite->sprite_sheet ? pSprite->sprite_sheet->texture_source.GetSource().c_str() : 0,
                           &pSprite->rectangle);
                }
            }
            i = uiStop + 1;
        }
        fputs("]}", pFile);
    }

    void Mirror(const char* pcTable, const Rml::String& kId)
    {
        lua_State* L = LuaHelper::mState;
        if (!L || kId.empty())
        {
            return;
        }
        const int iTop = lua_gettop(L);
        char acLua[kPathCap];
        acLua[0] = 0;
        const void* pElement = ResolveMirror(L, pcTable, kId.c_str(), acLua, sizeof(acLua));
        lua_settop(L, iTop);
        const char* pcEngine = pElement ? EnginePath(pElement) : 0;
        if (!pcEngine)
        {
            return;
        }
        FILE* pFile = pJson->pFile;
        fputs(",\"mirror\":{\"via\":\"id\",\"engine\":", pFile);
        Str(pFile, pcEngine);
        fputs(",\"lua\":", pFile);
        Str(pFile, acLua);
        fputc('}', pFile);
    }

    void Transformed(Rml::Element* pElement)
    {
        const Rml::TransformState* pState = pElement->GetTransformState();
        const Rml::Matrix4f* pMatrix = pState ? pState->GetTransform() : 0;
        if (!pMatrix)
        {
            return;
        }
        FILE* pFile = pJson->pFile;
        Rml::Rectanglef kBox;
        if (Rml::ElementUtilities::GetBoundingBox(kBox, pElement, Rml::BoxArea::Border))
        {
            const float afPx[4] = { kBox.Left() + fLeft, kBox.Top() + fTop, kBox.Right() + fLeft,
                                    kBox.Bottom() + fTop };
            fputs(",\"rect_px_xf\":", pFile);
            F3Array(pFile, afPx, 4);
            fputs(",\"rect_dp_xf\":", pFile);
            if (fDpRatio > 0.0f)
            {
                const float afDp[4] = { kBox.Left() / fDpRatio, kBox.Top() / fDpRatio, kBox.Right() / fDpRatio,
                                        kBox.Bottom() / fDpRatio };
                F3Array(pFile, afDp, 4);
            }
            else
            {
                fputs("null", pFile);
            }
        }
        else
        {
            fputs(",\"rect_px_xf\":null,\"rect_dp_xf\":null", pFile);
        }
        float afMatrix[16];
        for (int iRow = 0; iRow < 4; ++iRow)
        {
            for (int iCol = 0; iCol < 4; ++iCol)
            {
                afMatrix[iRow * 4 + iCol] = pMatrix->GetRow(iRow)[iCol];
            }
        }
        fputs(",\"transform\":", pFile);
        G9Array(pFile, afMatrix, 16);
    }

    void Walk(Rml::Element* pElement, int iParent, const char* pcTable, bool bDocVisible)
    {
        FILE* pFile = pJson->pFile;
        const unsigned int uiSelf = uiIndex++;
        fprintf(pFile, "%s\n{\"index\":%u,\"parent\":", uiSelf ? "," : "", uiSelf);
        if (iParent < 0)
        {
            fputs("null", pFile);
        }
        else
        {
            fprintf(pFile, "%d", iParent);
        }
        fputs(",\"tag\":", pFile);
        Str(pFile, pElement->GetTagName().c_str());
        const Rml::String& kId = pElement->GetId();
        fputs(",\"id\":", pFile);
        Str(pFile, kId.empty() ? 0 : kId.c_str());
        fputs(",\"class\":[", pFile);
        const Rml::String kClasses = pElement->GetClassNames();
        const char* apcClass[64];
        char acClasses[1024];
        unsigned int uiClasses = 0;
        strlcpy(acClasses, kClasses.c_str(), sizeof(acClasses));
        for (char* pc = strtok(acClasses, " "); pc && uiClasses < 64; pc = strtok(0, " "))
        {
            apcClass[uiClasses++] = pc;
        }
        qsort(apcClass, uiClasses, sizeof(apcClass[0]), CompareNames);
        for (unsigned int i = 0; i < uiClasses; ++i)
        {
            Comma(pFile, i);
            Str(pFile, apcClass[i]);
        }
        fputc(']', pFile);
        const Rml::Vector2f kOffset = pElement->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f kSize = pElement->GetBox().GetSize(Rml::BoxArea::Border);
        const float afPx[4] = { kOffset.x + fLeft, kOffset.y + fTop, kOffset.x + fLeft + kSize.x,
                                kOffset.y + fTop + kSize.y };
        fputs(",\"rect_px\":", pFile);
        F3Array(pFile, afPx, 4);
        fputs(",\"rect_dp\":", pFile);
        if (fDpRatio > 0.0f)
        {
            const float afDp[4] = { (afPx[0] - fLeft) / fDpRatio, (afPx[1] - fTop) / fDpRatio,
                                    (afPx[2] - fLeft) / fDpRatio, (afPx[3] - fTop) / fDpRatio };
            F3Array(pFile, afDp, 4);
        }
        else
        {
            fputs("null", pFile);
        }
        Transformed(pElement);
        fputs(",\"visible\":", pFile);
        Bool(pFile, bDocVisible && pElement->IsVisible(true));
        fputs(",\"opacity\":", pFile);
        F6(pFile, pElement->GetComputedValues().opacity());
        const Rml::Colourb kBackground = pElement->GetComputedValues().background_color();
        fprintf(pFile, ",\"background\":[%d,%d,%d,%d]", kBackground.red, kBackground.green, kBackground.blue,
                kBackground.alpha);
        fputs(",\"pointer_events\":", pFile);
        Str(pFile, pElement->GetComputedValues().pointer_events() == Rml::Style::PointerEvents::None ? "none" : "auto");
        if (Rml::ElementText* pText = dynamic_cast<Rml::ElementText*>(pElement))
        {
            fputs(",\"text\":", pFile);
            Str(pFile, pText->GetText().c_str());
            fputs(",\"face\":", pFile);
            Str(pFile, UiSystem::FaceName(pText));
            fputs(",\"lines\":[", pFile);
            const Rml::ElementText::LineList& kLines = pText->GetLines();
            for (size_t i = 0; i < kLines.size(); ++i)
            {
                Comma(pFile, (int)i);
                fputs("{\"text\":", pFile);
                Str(pFile, kLines[i].text.c_str());
                const float afPos[2] = { kLines[i].position.x, kLines[i].position.y };
                fputs(",\"pos\":", pFile);
                F3Array(pFile, afPos, 2);
                fprintf(pFile, ",\"width\":%d}", kLines[i].width);
            }
            fputc(']', pFile);
        }
        Image(pElement);
        Mirror(pcTable, kId);
        fputc('}', pFile);
        for (int i = 0; i < pElement->GetNumChildren(); ++i)
        {
            Walk(pElement->GetChild(i), (int)uiSelf, pcTable, bDocVisible);
        }
    }

    virtual void Document(const UiSystem::UiDocInfo& kInfo)
    {
        FILE* pFile = pJson->pFile;
        Sep(*pJson);
        fputs("{\"model\":", pFile);
        Str(pFile, kInfo.pcModel);
        fputs(",\"table\":", pFile);
        Str(pFile, kInfo.pcTable);
        fputs(",\"popup\":", pFile);
        Bool(pFile, kInfo.bPopup);
        fputs(",\"visible\":", pFile);
        Bool(pFile, kInfo.bVisible);
        Values(kInfo);
        Held(kInfo.pcTable);
        fputs(",\"elements\":[", pFile);
        uiIndex = 0;
        Walk(kInfo.pDocument, -1, kInfo.pcTable, kInfo.bVisible);
        fputs("\n]}", pFile);
    }
};

bool WriteRml(Json& j)
{
    fflush(j.pFile);
    const long lStart = ftell(j.pFile);
    const Json kStart = j;
    RmlVisitor kVisitor;
    kVisitor.pJson = &j;
    kVisitor.bOpen = false;
    kVisitor.uiIndex = 0;
    const UiSystem::VisitResult eResult = UiSystem::VisitDocuments(kVisitor);
    const char* pcError = 0;
    if (eResult == UiSystem::VISIT_HEAP_FULL)
    {
        pcError = "heap";
        fflush(j.pFile);
        if (lStart < 0 || _chsize(_fileno(j.pFile), lStart) != 0 || fseek(j.pFile, lStart, SEEK_SET) != 0)
        {
            pcError = "heap_truncate_failed";
        }
        j = kStart;
        kVisitor.bOpen = false;
    }
    if (kVisitor.bOpen)
    {
        End(j, ']');
    }
    else
    {
        Key(j, "rml_frame");
        fputs("{\"available\":false,\"rect\":null,\"dp_ratio\":null}", j.pFile);
        Key(j, "rml");
        fputs("[]", j.pFile);
    }
    if (pcError)
    {
        Key(j, "rml_error");
        Str(j.pFile, pcError);
        LOG(LogCore, Error, "UiDump RmlUi walk failed: %s", pcError);
    }
    return !pcError || strcmp(pcError, "heap") == 0;
}

struct HudVisitor : UiHud::UiHudVisitor
{
    FILE* pFile;
    float fDpPerPx;
    unsigned int uiCount;

    void Quad(const UiHud::UiHudPart& kPart)
    {
        fputs(",\"rgba\":", pFile);
        Bytes(pFile, kPart.aucColor);
        fputs(",\"vertex_rgba\":", pFile);
        if (kPart.bMesh)
        {
            Bytes(pFile, kPart.aucVertex);
            PxDp(pFile, "rect", kPart.afRect, fDpPerPx);
        }
        else
        {
            fputs("null,\"rect_px\":null,\"rect_dp\":null", pFile);
        }
        fputs(",\"additive\":", pFile);
        Bool(pFile, kPart.bAdditive);
        fputs(",\"texture\":", pFile);
        if (kPart.uiTexture)
        {
            Hash(pFile, kPart.uiTexture);
        }
        else
        {
            fputs("null", pFile);
        }
        fputs(",\"uv\":", pFile);
        if (kPart.bMesh)
        {
            F6Array(pFile, kPart.afUv, 4);
        }
        else
        {
            fputs("null", pFile);
        }
    }

    void Text(const UiHud::UiHudPart& kPart)
    {
        Rml::Element* pDiv = kPart.pRml;
        const Rml::ComputedValues& kValues = pDiv->GetComputedValues();
        fputs(",\"rgba\":", pFile);
        Bytes(pFile, kPart.aucColor);
        fprintf(pFile, ",\"line\":%u,\"font\":", kPart.uiLine);
        Str(pFile, kPart.pcFont);
        fputs(",\"font_px\":", pFile);
        F3(pFile, kValues.font_size());
        char acText[1024];
        acText[0] = 0;
        bool bAny = false;
        bool bBase = false;
        float afPx[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float fBase = 0.0f;
        float fDrawn = 0.0f;
        const int iCount = pDiv->GetNumChildren();
        for (int c = 0; c < iCount; ++c)
        {
            Rml::Element* pChild = pDiv->GetChild(c);
            const Rml::Vector2f kAt = pChild->GetAbsoluteOffset(Rml::BoxArea::Border);
            Rml::ElementText* pNode = dynamic_cast<Rml::ElementText*>(pChild);
            float fX0 = kAt.x;
            float fX1 = kAt.x + pChild->GetBox().GetSize(Rml::BoxArea::Border).x;
            if (pNode)
            {
                const Rml::ElementText::LineList& kLines = pNode->GetLines();
                if (kLines.empty())
                {
                    continue;
                }
                fX0 = kAt.x + kLines[0].position.x;
                fX1 = fX0 + (float)kLines[0].width;
                for (size_t i = 0; i < kLines.size(); ++i)
                {
                    fX0 = fX0 < kAt.x + kLines[i].position.x ? fX0 : kAt.x + kLines[i].position.x;
                    const float fEnd = kAt.x + kLines[i].position.x + (float)kLines[i].width;
                    fX1 = fX1 > fEnd ? fX1 : fEnd;
                }
                if (!bBase)
                {
                    bBase = true;
                    fBase = kAt.y + kLines[0].position.y;
                    fDrawn = kAt.Round().y + kLines[0].position.y;
                    afPx[1] = kAt.y;
                    afPx[3] = kAt.y + pNode->GetBox().GetSize(Rml::BoxArea::Border).y;
                }
                strlcat(acText, pNode->GetText().c_str(), (unsigned int)sizeof(acText));
            }
            else if (!bBase && !bAny)
            {
                fBase = kAt.y;
                fDrawn = kAt.Round().y;
                afPx[1] = afPx[3] = kAt.y;
            }
            afPx[0] = bAny && afPx[0] < fX0 ? afPx[0] : fX0;
            afPx[2] = bAny && afPx[2] > fX1 ? afPx[2] : fX1;
            bAny = true;
        }
        fputs(",\"text\":", pFile);
        Str(pFile, acText);
        if (!bAny)
        {
            fputs(",\"rect_px\":null,\"rect_dp\":null,\"x_dp\":null,\"anchor_dp\":null,\"baseline_dp\":null,"
                  "\"baseline_drawn_dp\":null",
                  pFile);
            return;
        }
        PxDp(pFile, "rect", afPx, fDpPerPx);
        const float afX[2] = { afPx[0] * fDpPerPx, afPx[2] * fDpPerPx };
        fputs(",\"x_dp\":", pFile);
        F3Array(pFile, afX, 2);
        const RedTextElement* pText = static_cast<const RedTextElement*>(kPart.pElement);
        float fAnchor = afX[0];
        if (pText->m_halign == RedTextElement::TEXT_HALIGN_RIGHT)
        {
            fAnchor = afX[1];
        }
        else if (pText->m_halign == RedTextElement::TEXT_HALIGN_CENTER)
        {
            fAnchor = (afX[0] + afX[1]) * 0.5f;
        }
        fputs(",\"anchor_dp\":", pFile);
        F3(pFile, fAnchor);
        fputs(",\"baseline_dp\":", pFile);
        F3(pFile, fBase * fDpPerPx);
        fputs(",\"baseline_drawn_dp\":", pFile);
        F3(pFile, fDrawn * fDpPerPx);
    }

    virtual void Part(const UiHud::UiHudPart& kPart)
    {
        if (uiCount >= kMaxEngine)
        {
            sbTruncated = true;
            return;
        }
        fprintf(pFile, "%s\n{\"engine\":", uiCount ? "," : "");
        ++uiCount;
        Str(pFile, EnginePath(kPart.pElement));
        fputs(",\"context\":", pFile);
        const Rml::Context* pContext = kPart.pRml->GetContext();
        Str(pFile, pContext ? pContext->GetName().c_str() : 0);
        fputs(",\"kind\":", pFile);
        Str(pFile, TypeName(kPart.pElement));
        fputs(",\"part\":", pFile);
        Str(pFile, kPart.iKind == UiHud::PART_QUAD ? "quad" : (kPart.iKind == UiHud::PART_TEXT ? "text" : "icon"));
        fputs(",\"shadow\":", pFile);
        Bool(pFile, kPart.bShadow);
        if (kPart.iKind == UiHud::PART_TEXT)
        {
            Text(kPart);
        }
        else
        {
            Quad(kPart);
        }
        fputc('}', pFile);
    }
};

void WriteRmlHud(Json& j, float fDpPerPx)
{
    Key(j, "rml_hud");
    fputs("{\"elements\":[", j.pFile);
    HudVisitor kVisitor;
    kVisitor.pFile = j.pFile;
    kVisitor.fDpPerPx = fDpPerPx;
    kVisitor.uiCount = 0;
    const bool bOpen = UiHud::Visit(kVisitor);
    fputs("\n],\"available\":", j.pFile);
    Bool(j.pFile, bOpen);
    Rml::ElementDocument* pDocument = UiSystem::HudDocument(0);
    const Rml::Context* pContext = pDocument ? pDocument->GetContext() : 0;
    fputs(",\"rect\":", j.pFile);
    if (bOpen && pContext)
    {
        const Rml::Vector2i kSize = pContext->GetDimensions();
        fprintf(j.pFile, "[0,0,%d,%d]", kSize.x, kSize.y);
    }
    else
    {
        fputs("null", j.pFile);
    }
    fputs(",\"dp_per_px\":", j.pFile);
    F6(j.pFile, fDpPerPx);
    fputc('}', j.pFile);
}

void OutPath(char* pcOut, size_t uiCap, const char* pcFile)
{
    const size_t uiLen = strlen(gUiDumpDir);
    const bool bSlash = uiLen && (gUiDumpDir[uiLen - 1] == '\\' || gUiDumpDir[uiLen - 1] == '/');
    snprintf(pcOut, uiCap, "%s%s%s", gUiDumpDir, bSlash ? "" : "\\", pcFile);
}

void PutLe(unsigned char* pucOut, unsigned int uiValue, int iBytes)
{
    for (int i = 0; i < iBytes; ++i)
    {
        pucOut[i] = (unsigned char)(uiValue >> (8 * i));
    }
}

bool WriteFrame(const char* pcName, bool bChain)
{
    char acFile[192];
    snprintf(acFile, sizeof(acFile), "%s.bmp", pcName);
    char acPath[512];
    OutPath(acPath, sizeof(acPath), acFile);
    RedLockedImage kImage;
    if (bChain)
    {
        RedGetBackendD3D11().LockChainImage(kImage);
    }
    else if (&RedGetBackend() == &RedGetBackendD3D9())
    {
        RedGetBackendD3D9().LockKeptFrame(kImage);
    }
    else
    {
        RedRenderer::pcLockFrontBuffer(kImage);
    }
    if (!kImage.pBits || kImage.uiWidth == 0 || kImage.uiHeight == 0 || kImage.uiWidth > 16384 ||
        kImage.uiHeight > 16384)
    {
        RedRenderer::pcUnlockFrontBuffer(kImage);
        LOG(LogCore, Warning, "UiDump frame %s not written: the back buffer could not be read", acFile);
        return false;
    }
    const unsigned int uiRow = (kImage.uiWidth * 3 + 3) & ~3u;
    const unsigned int uiPixels = uiRow * kImage.uiHeight;
    unsigned char aucHeader[54];
    memset(aucHeader, 0, sizeof(aucHeader));
    aucHeader[0] = 'B';
    aucHeader[1] = 'M';
    PutLe(aucHeader + 2, 54 + uiPixels, 4);
    PutLe(aucHeader + 10, 54, 4);
    PutLe(aucHeader + 14, 40, 4);
    PutLe(aucHeader + 18, kImage.uiWidth, 4);
    PutLe(aucHeader + 22, kImage.uiHeight, 4);
    PutLe(aucHeader + 26, 1, 2);
    PutLe(aucHeader + 28, 24, 2);
    PutLe(aucHeader + 34, uiPixels, 4);
    unsigned char* pucRow = (unsigned char*)malloc(uiRow);
    FILE* pFile = pucRow ? fopen(acPath, "wb") : 0;
    bool bOk = pFile && fwrite(aucHeader, sizeof(aucHeader), 1, pFile) == 1;
    for (unsigned int y = kImage.uiHeight; bOk && y-- > 0;)
    {
        const unsigned char* pucSrc = (const unsigned char*)kImage.pBits + (size_t)kImage.iPitch * y;
        memset(pucRow, 0, uiRow);
        for (unsigned int x = 0; x < kImage.uiWidth; ++x)
        {
            pucRow[x * 3] = pucSrc[x * 4];
            pucRow[x * 3 + 1] = pucSrc[x * 4 + 1];
            pucRow[x * 3 + 2] = pucSrc[x * 4 + 2];
        }
        bOk = fwrite(pucRow, uiRow, 1, pFile) == 1;
    }
    RedRenderer::pcUnlockFrontBuffer(kImage);
    free(pucRow);
    if (pFile && fclose(pFile) != 0)
    {
        bOk = false;
    }
    if (!bOk)
    {
        LOG(LogCore, Warning, "UiDump frame %s not written", acFile);
    }
    return bOk;
}

void SetStatus(Item& kItem, const char* pcStatus, const char* pcDetail)
{
    if (pcDetail)
    {
        snprintf(kItem.acStatus, sizeof(kItem.acStatus), "%s:%s", pcStatus, pcDetail);
    }
    else
    {
        snprintf(kItem.acStatus, sizeof(kItem.acStatus), "%s", pcStatus);
    }
}

void Dump(Item& kItem)
{
    const char* pcCur = Current();
    const char* pcPopup = GuiManager::Instance(0)->mCurrentPopup;
    if (kItem.pcHookError)
    {
        SetStatus(kItem, "hook_error", kItem.pcHookError);
    }
    else if (kItem.acStepError[0])
    {
        SetStatus(kItem, "step_error", kItem.acStepError);
    }
    else if (kItem.acPopup[0] && !Same(pcPopup, kItem.acPopup))
    {
        SetStatus(kItem, "popup_not_open", pcPopup);
    }
    else if (seKind == KIND_PLAY || Same(pcCur, kItem.acScreen))
    {
        SetStatus(kItem, "ok", 0);
    }
    else
    {
        SetStatus(kItem, "not_current", pcCur);
    }

    const Frame kFrame = GetFrame();
    char acError[160] = "";
    const unsigned int uiW = sbMission ? kFrame.uiBackW : kFrame.uiClientW;
    const unsigned int uiH = sbMission ? kFrame.uiBackH : kFrame.uiClientH;
    if (uiW != (unsigned int)pcWidth || uiH != (unsigned int)pcHeight)
    {
        snprintf(acError, sizeof(acError), "%s is %ux%u, -resolution asked for %dx%d",
                 sbMission ? "back buffer" : "client", uiW, uiH, pcWidth, pcHeight);
        if (strcmp(kItem.acStatus, "ok") == 0)
        {
            SetStatus(kItem, "size_mismatch", 0);
        }
        else
        {
            const size_t uiLen = strlen(kItem.acStatus);
            snprintf(kItem.acStatus + uiLen, sizeof(kItem.acStatus) - uiLen, ";size_mismatch");
        }
    }

    snprintf(kItem.acFile, sizeof(kItem.acFile), "%s.json", kItem.acName);
    char acPath[512];
    OutPath(acPath, sizeof(acPath), kItem.acFile);
    FILE* pFile = fopen(acPath, "wb");
    if (!pFile)
    {
        SetStatus(kItem, "write_failed", 0);
        kItem.acFile[0] = 0;
        return;
    }

    sbTruncated = false;
    WalkLua();
    FillHud();
    suEngine = 0;
    suEngineText = 0;
    ScanVisitor kScan;
    kScan.uiActiveFlashy = 0;
    RedInterfaceScreen::VisitLayout(kScan);
    qsort(saEngine, suEngine, sizeof(saEngine[0]), CompareEngine);

    Json j;
    j.pFile = pFile;
    j.iDepth = 0;
    Begin(j, '{');
    RunHeader(j);
    Key(j, "screen");
    Str(pFile, kItem.acName);
    Key(j, "status");
    Str(pFile, kItem.acStatus);
    Key(j, "current");
    Str(pFile, pcCur);
    const GuiManager* pGui = GuiManager::Instance(0);
    Key(j, "popup");
    Str(pFile, pGui->mCurrentPopup[0] ? pGui->mCurrentPopup : 0);
    Key(j, "settle");
    fprintf(pFile, "%u", kSettle);
    Key(j, "turn");
    if (sbMission)
    {
        fprintf(pFile, "%u", NetGame::GetTurnNumber());
    }
    else
    {
        fputs("null", pFile);
    }
    if (seKind == KIND_PLAY)
    {
        Key(j, "spawn_turn");
        fprintf(pFile, "%u", suSpawnTurn);
    }
    if (acError[0])
    {
        Key(j, "error");
        Str(pFile, acError);
    }

    Key(j, "engine_frame");
    Begin(j, '{');
    Key(j, "backbuffer");
    fprintf(pFile, "[%u,%u]", kFrame.uiBackW, kFrame.uiBackH);
    Key(j, "client");
    fprintf(pFile, "[%u,%u]", kFrame.uiClientW, kFrame.uiClientH);
    Key(j, "present_rect");
    fprintf(pFile, "[%u,%u,%u,%u]", kFrame.kPresent.uiLeft, kFrame.kPresent.uiTop,
            kFrame.kPresent.uiWidth, kFrame.kPresent.uiHeight);
    Key(j, "px_unit");
    Str(pFile, sbMission ? "client" : "backbuffer");
    Key(j, "dp_per_px");
    F6(pFile, kFrame.fDpPerPx);
    Key(j, "layout");
    const float afSize[2] = { RedInterfaceScreen::GetLayoutWidth(),
                              RedInterfaceScreen::GetLayoutHeight() };
    const float afSafe[2] = {
        RedInterfaceScreen::ScreenToLayout((float)RedInterfaceScreen::GetScreenWidth() *
                                           RedInterfaceScreen::GetScreenSafeAreaWidth()),
        RedInterfaceScreen::ScreenToLayout((float)RedInterfaceScreen::GetScreenHeight() *
                                           RedInterfaceScreen::GetScreenSafeAreaHeight())
    };
    fputs("{\"size\":", pFile);
    F3Array(pFile, afSize, 2);
    fputs(",\"safe\":", pFile);
    F3Array(pFile, afSafe, 2);
    fputs(",\"scale\":", pFile);
    F6(pFile, RedInterfaceScreen::GetLayoutScale());
    fputc('}', pFile);
    Key(j, "interface");
    fprintf(pFile, "[%u,%u]", RedInterfaceScreen::GetScreenWidth(),
            RedInterfaceScreen::GetScreenHeight());
    End(j, '}');

    Key(j, "screen_info");
    const float afInfo[5] = { RedInterfaceScreen::GetLayoutWidth(),
                              RedInterfaceScreen::GetLayoutHeight(),
                              RedInterfaceScreen::GetScreenBottomV(),
                              RedInterfaceScreen::GetLayoutAspectCorrection(),
                              RedInterfaceScreen::ScreenToLayout(
                                  (float)RedInterfaceScreen::GetScreenWidth()) };
    F6Array(pFile, afInfo, 5);
    Key(j, "hudscale");
    fprintf(pFile, "%u", (unsigned int)DisplayCfg::gDisplay.uiHudScale);
    Key(j, "hudwidth");
    fprintf(pFile, "%u", RedInterfaceScreen::GetHudWidthPercent());
    Key(j, "anim");
    fputs("{\"rml_time\":", pFile);
    F6(pFile, (float)((double)gUiDumpUpdates / (double)g_fFixedRate));
    fprintf(pFile, ",\"updates\":%u,\"active_flashy\":%u", gUiDumpUpdates, kScan.uiActiveFlashy);
    for (unsigned int i = 0; i < sizeof(kapcPulse) / sizeof(kapcPulse[0]); ++i)
    {
        fprintf(pFile, ",\"%s\":", kapcPulse[i]);
        if (sakPulse[i].iType == LUA_TNUMBER)
        {
            D6(pFile, sakPulse[i].dValue);
        }
        else
        {
            fputs("null", pFile);
        }
    }
    fputc('}', pFile);
    Key(j, "lua_walk_truncated");
    Bool(pFile, sbLuaTruncated);

    Key(j, "engine");
    Begin(j, '[');
    ElementVisitor kVisitor;
    kVisitor.pJson = &j;
    kVisitor.fDpPerPx = kFrame.fDpPerPx;
    RedInterfaceScreen::VisitLayout(kVisitor);
    End(j, ']');
    if (sbMission)
    {
        WriteHud(j);
    }
    const bool bRmlOk = WriteRml(j);
    if (sbMission)
    {
        WriteRmlHud(j, kFrame.fDpPerPx);
    }
    Key(j, "truncated");
    Bool(pFile, sbTruncated || RedTexture::DumpNamesFull());
    End(j, '}');
    fputc('\n', pFile);
    if (fclose(pFile) != 0 || !bRmlOk)
    {
        SetStatus(kItem, "write_failed", 0);
    }
    if (gUiDumpFrame)
    {
        WriteFrame(kItem.acName, false);
    }
}

void WriteIndex()
{
    char acPath[512];
    OutPath(acPath, sizeof(acPath), "index.json");
    FILE* pFile = fopen(acPath, "wb");
    if (!pFile)
    {
        LOG(LogCore, Error, "UiDump cannot write %s", acPath);
        return;
    }
    Json j;
    j.pFile = pFile;
    j.iDepth = 0;
    Begin(j, '{');
    RunHeader(j);
    Key(j, "window");
    Str(pFile, gUiDumpHidden ? "hidden" : "shown");
    Key(j, "base");
    Str(pFile, sacBase);
    Key(j, "settle");
    fprintf(pFile, "%u", kSettle);
    Key(j, "uistate_error");
    Str(pFile, sacStateError[0] ? sacStateError : 0);
    Key(j, "truncated");
    Bool(pFile, sbItemsTruncated);
    Key(j, "screens");
    Begin(j, '[');
    for (unsigned int i = 0; i < suItems; ++i)
    {
        const Item& kItem = saItems[i];
        Sep(j);
        fprintf(pFile, "{\"order\":%u,\"screen\":", i);
        Str(pFile, kItem.acName);
        fputs(",\"file\":", pFile);
        Str(pFile, kItem.acFile[0] ? kItem.acFile : 0);
        fputs(",\"status\":", pFile);
        Str(pFile, kItem.acStatus);
        fputs(",\"reason\":", pFile);
        Str(pFile, kItem.pcReason);
        fputs(",\"base_ok\":", pFile);
        if (kItem.iBaseOk < 0)
        {
            fputs("null", pFile);
        }
        else
        {
            Bool(pFile, kItem.iBaseOk != 0);
        }
        fputc('}', pFile);
    }
    End(j, ']');
    End(j, '}');
    fputc('\n', pFile);
    fclose(pFile);
}

const char* SkipReason(const char* pcName)
{
    for (unsigned int i = 0; i < sizeof(kaSkip) / sizeof(kaSkip[0]); ++i)
    {
        if (Same(kaSkip[i].pcName, pcName))
        {
            return kaSkip[i].pcReason;
        }
    }
    return 0;
}

Item* AddItem(const char* pcName, size_t uiLen, unsigned int uiVisit)
{
    if (suItems >= kMaxItems)
    {
        sbItemsTruncated = true;
        return 0;
    }
    Item& kItem = saItems[suItems++];
    memset(&kItem, 0, sizeof(kItem));
    if (uiLen >= sizeof(kItem.acScreen))
    {
        uiLen = sizeof(kItem.acScreen) - 1;
    }
    memcpy(kItem.acScreen, pcName, uiLen);
    if (uiVisit > 1)
    {
        snprintf(kItem.acName, sizeof(kItem.acName), "%s@%u", kItem.acScreen, uiVisit);
    }
    else
    {
        strlcpy(kItem.acName, kItem.acScreen, sizeof(kItem.acName));
    }
    char* pcDot = strchr(kItem.acScreen, '.');
    if (pcDot)
    {
        *pcDot = 0;
        strlcpy(kItem.acPopup, pcDot + 1, sizeof(kItem.acPopup));
    }
    kItem.iBaseOk = -1;
    return &kItem;
}

int CompareNames(const void* pA, const void* pB)
{
    return strcmp(*(const char* const*)pA, *(const char* const*)pB);
}

void ExpandAll()
{
    static const char* apcNames[kMaxItems];
    unsigned int uiCount = 0;
    for (PblList<IFScreen>::Itor it = IFScreen::sAllScreensList.Begin(); it != IFScreen::sAllScreensList.End(); ++it)
    {
        if (uiCount >= kMaxItems)
        {
            sbItemsTruncated = true;
            break;
        }
        apcNames[uiCount++] = it->GetNameStr();
    }
    qsort(apcNames, uiCount, sizeof(apcNames[0]), CompareNames);
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        const char* pcName = apcNames[i];
        const size_t uiLen = strlen(pcName);
        Item* pItem = AddItem(pcName, uiLen, 1);
        if (!pItem)
        {
            continue;
        }
        bool bDuplicate = false;
        for (unsigned int j = 0; j < i && !bDuplicate; ++j)
        {
            bDuplicate = _stricmp(apcNames[j], pcName) == 0;
        }
        if (!UiDumpNameOk(pcName, uiLen))
        {
            SetStatus(*pItem, "skipped", 0);
            pItem->pcReason = "bad name";
        }
        else if (bDuplicate)
        {
            SetStatus(*pItem, "skipped", 0);
            pItem->pcReason = "duplicate name";
        }
    }
}

void ParseList()
{
    suItems = 0;
    const char* pc = gUiDumpList;
    while (*pc)
    {
        const char* pcEnd = strchr(pc, ',');
        const size_t uiLen = pcEnd ? (size_t)(pcEnd - pc) : strlen(pc);
        if (uiLen == 9 && _strnicmp(pc, "all-shell", 9) == 0 && !sbMission)
        {
            ExpandAll();
        }
        else if (uiLen == 11 && _strnicmp(pc, "all-mission", 11) == 0 && sbMission)
        {
            ExpandAll();
        }
        else if (uiLen)
        {
            size_t uiBase = uiLen;
            unsigned int uiRepeat = 1;
            UiDumpItemOk(pc, uiLen, &uiBase, &uiRepeat);
            for (unsigned int uiVisit = 1; uiVisit <= uiRepeat; ++uiVisit)
            {
                Item* pItem = AddItem(pc, uiBase, uiVisit);
                if (pItem && (Same(pItem->acName, "all-shell") || Same(pItem->acName, "all-mission")))
                {
                    SetStatus(*pItem, "not_in_state", 0);
                }
            }
        }
        pc += uiLen;
        if (*pc == ',')
        {
            ++pc;
        }
    }
}

bool PlayerSpawned()
{
    Character* pCharacter = Character::FindPlayer(
        NetGame::IsEnabled() ? NetGame::GetLocalIndex(0) : PlayerPrefs::FindByViewport(0));
    return pCharacter && pCharacter->GetUnit();
}

bool HookDefined(const char* pcName)
{
    lua_State* L = LuaHelper::mState;
    if (!L)
    {
        return false;
    }
    lua_pushstring(L, pcName);
    lua_rawget(L, LUA_GLOBALSINDEX);
    const bool bFunction = lua_isfunction(L, -1) != 0;
    lua_pop(L, 1);
    return bFunction;
}

bool StateUnskips(const char* pcScreen)
{
    lua_State* L = LuaHelper::mState;
    if (!L)
    {
        return false;
    }
    lua_pushstring(L, "gUiDumpUnskip");
    lua_rawget(L, LUA_GLOBALSINDEX);
    bool bUnskip = false;
    if (lua_istable(L, -1))
    {
        lua_pushstring(L, pcScreen);
        lua_rawget(L, -2);
        bUnskip = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return bUnskip;
}

int CallHook(const char* pcName, const char* pcScreen, const char* pcPopup, bool* pbResult)
{
    lua_State* L = LuaHelper::mState;
    if (!L)
    {
        return -1;
    }
    const int iTop = lua_gettop(L);
    lua_pushstring(L, pcName);
    lua_rawget(L, LUA_GLOBALSINDEX);
    if (!lua_isfunction(L, -1))
    {
        lua_settop(L, iTop);
        return -1;
    }
    int iArgs = 0;
    if (pcScreen)
    {
        lua_pushstring(L, pcScreen);
        ++iArgs;
    }
    if (pcPopup)
    {
        lua_pushstring(L, pcPopup);
        ++iArgs;
    }
    if (lua_pcall(L, iArgs, 1, 0) != 0)
    {
        const char* pcMessage = lua_tostring(L, -1);
        LOG(LogCore, Error, "UiDump hook %s failed: %.240s", pcName,
            pcMessage ? pcMessage : "error object is not a string");
        lua_settop(L, iTop);
        return 0;
    }
    if (pbResult)
    {
        *pbResult = lua_toboolean(L, -1) != 0;
    }
    lua_settop(L, iTop);
    return 1;
}

void RunState()
{
    sbStateRan = true;
    if (!gUiDumpState[0])
    {
        return;
    }
    lua_State* L = LuaHelper::mState;
    const char* pcError = 0;
    char* pcBuf = gUiDumpStateBuf;
    const unsigned int uRead = gUiDumpStateSize;
    gUiDumpStateBuf = 0;
    gUiDumpStateSize = 0;
    if (!L)
    {
        pcError = "no Lua state";
    }
    else if (!pcBuf || uRead > kStateCap)
    {
        pcError = "file was not read";
    }
    else if (uRead && pcBuf[0] == '\033')
    {
        pcError = "binary chunk";
    }
    if (pcError)
    {
        snprintf(sacStateError, sizeof(sacStateError), "%s", pcError);
    }
    else
    {
        const int iTop = lua_gettop(L);
        int iResult = luaL_loadbuffer(L, pcBuf, uRead, "=uistate");
        if (iResult == 0)
        {
            iResult = lua_pcall(L, 0, 0, 0);
        }
        if (iResult != 0)
        {
            const char* pcMessage = lua_tostring(L, -1);
            snprintf(sacStateError, sizeof(sacStateError), "%.240s",
                     pcMessage ? pcMessage : "error object is not a string");
        }
        lua_settop(L, iTop);
    }
    if (pcBuf)
    {
        VirtualFree(pcBuf, 0, MEM_RELEASE);
    }
    if (sacStateError[0])
    {
        LOG(LogCore, Error, "UiDump state script failed: %s", sacStateError);
    }
    else
    {
        LOG(LogCore, Inform, "UiDump state script ran: %s", FileName(gUiDumpState));
    }
}

bool Ready()
{
    if (sbReady)
    {
        return true;
    }
    bool bReady = true;
    if (CallHook("gUiDump_fnReady", 0, 0, &bReady) == 0)
    {
        if (!sacStateError[0])
        {
            snprintf(sacStateError, sizeof(sacStateError), "hook_error:gUiDump_fnReady");
        }
        bReady = true;
    }
    if (!bReady && ++suReadyCount < kReadyCap)
    {
        return false;
    }
    if (!bReady)
    {
        if (!sacStateError[0])
        {
            snprintf(sacStateError, sizeof(sacStateError), "gUiDump_fnReady not true after %u updates",
                     kReadyCap);
        }
        LOG(LogCore, Error, "UiDump gUiDump_fnReady not true after %u updates", kReadyCap);
    }
    sbReady = true;
    return true;
}

void EndItem()
{
    Item& kItem = saItems[suCur];
    if (CallHook("gUiDump_fnAfter", kItem.acScreen, kItem.acPopup[0] ? kItem.acPopup : 0, 0) == 0)
    {
        SetStatus(kItem, "hook_error", "gUiDump_fnAfter");
        LOG(LogCore, Inform, "UiDump %s %s", kItem.acName, kItem.acStatus);
    }
    PROCESS_MEMORY_COUNTERS_EX kMem = {};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&kMem, sizeof(kMem)))
    {
        LOG(LogCore, Inform, "UiDump mem %s ws=%llu private=%llu runtime_free=%u lua_free=%u ui_free=%u", kItem.acName,
            (unsigned long long)kMem.WorkingSetSize, (unsigned long long)kMem.PrivateUsage,
            RedGetHeapFree(GameMemory::RunTimeHeap), RedGetHeapFree(GameMemory::LuaHeap),
            UiSystem::Heap() >= 0 ? RedGetHeapFree(UiSystem::Heap()) : 0u);
    }
    ++suCur;
    seStep = STEP_NEXT;
}

FILE* spGalacticJson;
unsigned int suPressHits;
bool sbEndPress;
unsigned int suEndHits;
int siEndHit = -1;
bool sbEndHandled;
int siEndWant = -1;
char sacEndHit[96];

void Num(FILE* pFile, const char* pcKey, float fValue)
{
    fprintf(pFile, ",\"%s\":", pcKey);
    Float(pFile, fValue, "%.9g");
}
Json skGalacticJson;
FILE* spGalacticWidgets;
FILE* spGalacticHistory;
FILE* spGalacticLayout;
unsigned int suHistoryRows;
unsigned int suLayoutRows;
unsigned int suGalacticDumps;
unsigned int suWidgetSnapshots;
bool sbWidgetsEnded;

void GalacticWidgets(const char* pcWhy, int iDump)
{
    FILE* const pFile = spGalacticWidgets;
    if (!pFile)
    {
        return;
    }
    Comma(pFile, (int)suWidgetSnapshots++);
    fputs("{\"why\":", pFile);
    Str(pFile, pcWhy);
    fprintf(pFile, ",\"sync\":%u,\"dump\":%d,\"width\":%u,\"height\":%u,\"widgets\":[", GalacticClock::SyncFrame(),
            iDump, RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    for (unsigned int i = 0; i < FocUi::Count(); ++i)
    {
        const FocUi::Widget& k = FocUi::At(i);
        Comma(pFile, (int)i);
        fputs("{\"name\":", pFile);
        Str(pFile, k.acName);
        fputs(",\"kind\":", pFile);
        Str(pFile, FocUi::KindName(k.uKind));
        fputs(",\"rect\":", pFile);
        IntArray(pFile, k.aiRect, 4);
        fputs(",\"visible\":", pFile);
        Bool(pFile, k.bVisible);
        fputs(",\"enabled\":", pFile);
        Bool(pFile, k.bEnabled);
        fputs(",\"selected\":", pFile);
        Bool(pFile, k.bSelected);
        fputs(",\"hovered\":", pFile);
        Bool(pFile, k.bHovered);
        fputs(",\"text\":", pFile);
        Str16(pFile, (const unsigned short*)k.acText);
        if (k.uKind == FocUi::kSlot)
        {
            fputs(",\"type\":", pFile);
            Str(pFile, k.uType != FocDatabase::kNone ? FocDatabase::Name(k.uType) : "");
            Num(pFile, "price", k.fPrice);
            fputs(",\"reason\":", pFile);
            Str(pFile, k.pcReason ? k.pcReason : "");
        }
        if (k.uKind == FocUi::kQueue)
        {
            fprintf(pFile, ",\"entries\":%u", k.uEntries);
            Num(pFile, "progress", k.fProgress);
        }
        if (k.bSpot)
        {
            fprintf(pFile, ",\"fleetSerial\":%d,\"owner\":%d,\"slots\":%u,\"fleets\":", k.iFleetSerial, k.iOwner, k.uSlot);
            Str(pFile, k.acFleets);
            fputs(",\"groups\":", pFile);
            Str(pFile, k.acGroups);
            fputs(",\"objects\":", pFile);
            Str(pFile, k.acObjects);
        }
        if (k.bSpot || k.bAbility)
        {
            fputs(",\"ability\":{\"kind\":", pFile);
            Str(pFile, k.bAbility ? GalacticAbilities::CodeName(k.uAbility) : "none");
            fprintf(pFile, ",\"actor\":%d,\"enabled\":", k.bAbility ? k.iActor : -1);
            Bool(pFile, k.bAbility && k.bAbilityEnabled);
            fputs(",\"reason\":", pFile);
            Str(pFile, k.bAbility && k.pcAbilityReason ? k.pcAbilityReason : "");
            fputc('}', pFile);
        }
        fputc('}', pFile);
    }
    const unsigned long long uCandidate = FocUiCard::Candidate();
    const unsigned long long uShown = FocUiCard::Shown();
    fprintf(pFile,
            "],\"card\":{\"candidate\":{\"kind\":%u,\"index\":%u},\"shown\":{\"kind\":%u,\"index\":%u},"
            "\"alpha\":%.9g,\"hoveredSeconds\":%.9g,\"remaining\":%.9g,\"gateMs\":%d,\"planetShown\":",
            (unsigned int)(uCandidate >> 32), (unsigned int)uCandidate, (unsigned int)(uShown >> 32), (unsigned int)uShown,
            FocUiCard::Alpha(), FocUiCard::Hovered(), FocUiCard::Remaining(), FocUiCard::GateMs());
    Bool(pFile, FocUiCard::PlanetShown());
    fprintf(pFile, "},\"advisor\":{\"alpha\":%d,\"delay\":%.9g,\"pending\":%u,\"text\":", FocUiLog::AdvisorAlpha(),
            FocUiLog::AdvisorDelay(), FocUiLog::AdvisorPending());
    Str16(pFile, (const unsigned short*)FocUiLog::AdvisorText());
    fputs(",\"archive\":[", pFile);
    for (unsigned int i = 0; i < FocUiLog::Archived(); ++i)
    {
        Comma(pFile, (int)i);
        fputs("{\"date\":", pFile);
        Str16(pFile, (const unsigned short*)FocUiLog::ArchiveDate(i));
        fputs(",\"text\":", pFile);
        Str16(pFile, (const unsigned short*)FocUiLog::ArchiveText(i));
        fprintf(pFile, ",\"rgba\":\"%08x\"}", FocUiLog::ArchiveRgba(i));
    }
    fprintf(pFile, "]},\"storyText\":{\"objectiveRows\":%u,\"rows\":[", FocUiStoryText::ObjectiveRows());
    for (unsigned int i = 0; i < FocUiStoryText::Rows(); ++i)
    {
        Comma(pFile, (int)i);
        fprintf(pFile, "{\"letters\":%u,\"text\":", FocUiStoryText::RowLetters(i));
        Str16(pFile, (const unsigned short*)FocUiStoryText::RowText(i));
        fputc('}', pFile);
    }
    fputs("]},\"map\":", pFile);
    FocUiMap::Dump(pFile, Str);
    fputc('}', pFile);
}

void GalacticQueue(FILE* pFile, unsigned int uPlanet, GalacticProduction::Domain eDomain)
{
    unsigned int uCount = 0;
    const GalacticProduction::Entry* const pQueue = GalacticProduction::Queue(uPlanet, eDomain, &uCount);
    fprintf(pFile, ",\"%s\":[", GalacticProduction::DomainName(eDomain));
    for (unsigned int i = 0; i < uCount; ++i)
    {
        Comma(pFile, (int)i);
        fputs("{\"type\":", pFile);
        Str(pFile, FocDatabase::Name(pQueue[i].uType));
        Num(pFile, "price", pQueue[i].fPrice);
        fprintf(pFile, ",\"full\":%d,\"remaining\":%d}", pQueue[i].iFull, pQueue[i].iRemaining);
    }
    fputc(']', pFile);
}

void RadarRecord(FILE* pFile)
{
    static const char* const kapcArt[3] = { "icon", "selected", "over" };
    float afOffset[2] = { 0.0f, 0.0f };
    float afRate[2] = { 0.0f, 0.0f };
    const bool bScan = FocUiRadar::ScanOffset(afOffset, afRate);
    fputs(",\"radar\":{\"scan\":", pFile);
    Bool(pFile, bScan);
    Num(pFile, "seconds", FocUiRadar::ScanSeconds());
    fputs(",\"offset\":[", pFile);
    Float(pFile, afOffset[0], "%.9g");
    fputc(',', pFile);
    Float(pFile, afOffset[1], "%.9g");
    fputs("],\"rate\":[", pFile);
    Float(pFile, afRate[0], "%.9g");
    fputc(',', pFile);
    Float(pFile, afRate[1], "%.9g");
    fprintf(pFile, "],\"count\":%u,\"blips\":[", FocUiRadar::Blips());
    for (unsigned int i = 0; i < FocUiRadar::Blips(); ++i)
    {
        const FocUiRadar::Blip& b = FocUiRadar::BlipAt(i);
        Comma(pFile, (int)i);
        fputs("{\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(b.uPlanet));
        fputs(",\"owner\":", pFile);
        Str(pFile, GalacticMarkers::DisplayOwner(GalacticSim::Start(), b.uPlanet));
        fputs(",\"known\":", pFile);
        Bool(pFile, b.bKnown);
        fputs(",\"rgb\":[", pFile);
        for (int c = 0; c < 3; ++c)
        {
            Comma(pFile, c);
            Float(pFile, b.afRgb[c], "%.9g");
        }
        fputc(']', pFile);
        Num(pFile, "alpha", b.fAlpha);
        fputs(",\"art\":", pFile);
        Str(pFile, kapcArt[b.uArt < 3 ? b.uArt : 0]);
        fprintf(pFile, ",\"flash\":%d,\"gui\":[", b.iFlash);
        Float(pFile, b.afGui[0], "%.9g");
        fputc(',', pFile);
        Float(pFile, b.afGui[1], "%.9g");
        fputs("]}", pFile);
    }
    const FocUiRadar::View& kView = FocUiRadar::GetView();
    const float* const afLast = FocUiRadar::LastPosition();
    fputs("],\"host\":", pFile);
    Str(pFile, FocUiRadar::OnMap() ? "radar_galactic_adv_map" : "radar_galactic");
    fprintf(pFile, ",\"positions\":%u,\"last_position\":[", FocUiRadar::Positions());
    Float(pFile, afLast[0], "%.9g");
    fputc(',', pFile);
    Float(pFile, afLast[1], "%.9g");
    fputs("],\"view\":{\"kind\":", pFile);
    Str(pFile, kView.bLoaded ? "guide" : "none");
    fputs(",\"centre\":[", pFile);
    Float(pFile, kView.afCentre[0], "%.9g");
    fputc(',', pFile);
    Float(pFile, kView.afCentre[1], "%.9g");
    fputs("],\"visible\":", pFile);
    Bool(pFile, kView.bVisible);
    fputs(",\"animation\":", pFile);
    Str(pFile, FocUiRadar::AnimationName(kView.uAnimation));
    Num(pFile, "time", kView.fTime);
    Num(pFile, "speed", kView.fSpeed);
    fputs("}}", pFile);
}

void HeroBarRecord(FILE* pFile)
{
    fputs(",\"herobar\":{\"visible\":", pFile);
    Bool(pFile, FocUiHeroBar::Shown());
    fprintf(pFile, ",\"variant\":%u,\"slots\":%u,\"entries\":[", FocUiHeroBar::Variant(), FocUiHeroBar::Slots());
    for (unsigned int i = 0; i < FocUiHeroBar::Entries(); ++i)
    {
        const FocUiHeroBar::Entry& e = FocUiHeroBar::EntryAt(i);
        Comma(pFile, (int)i);
        fputs("{\"type\":", pFile);
        Str(pFile, FocDatabase::Name(e.uType));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(e.uPlanet));
        fputs(",\"scheduled\":", pFile);
        Bool(pFile, e.bScheduled);
        fprintf(pFile, ",\"start\":%d,\"due\":%d", e.iStart, e.iDue);
        Num(pFile, "completion", e.fCompletion);
        fprintf(pFile, ",\"rank\":%d,\"slot\":%u}", e.iRank, e.uSlot);
    }
    fputs("]}", pFile);
}

void CorruptionRecord(FILE* pFile)
{
    fprintf(pFile, ",\"corruption\":{\"refused\":%u,\"sites\":[", GalacticCorruption::Refused());
    int iSite = 0;
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(p);
        if (!pSite || (pSite->iCurrent == GalacticCorruption::kNone && !GalacticCorruption::Transitioning(p)))
        {
            continue;
        }
        Comma(pFile, iSite++);
        fputs("{\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(p));
        fputs(",\"current\":", pFile);
        Str(pFile, GalacticCorruption::TypeName(pSite->iCurrent));
        fputs(",\"target\":", pFile);
        Str(pFile, GalacticCorruption::TypeName(GalacticCorruption::Target(p)));
        fputs(",\"direction\":", pFile);
        Str(pFile, pSite->bIncreasing ? "increase" : (pSite->bDecreasing ? "removal" : "none"));
        fprintf(pFile, ",\"start\":%u,\"end\":%u,\"last\":%u", pSite->uStart, pSite->uEnd, pSite->uLastChange);
        Num(pFile, "piracy", pSite->fPiracy);
        fputs(",\"siphon\":", pFile);
        Str(pFile, GalacticSim::PlayerName(pSite->iSiphonTo));
        Num(pFile, "siphonFraction", pSite->fSiphonFraction);
        fprintf(pFile, ",\"siphonEnd\":%u", pSite->uSiphonEnd);
        Num(pFile, "siphoned", pSite->fSiphoned);
        fputc('}', pFile);
    }
    fprintf(pFile, "],\"income\":{\"cycle\":%u,\"rows\":[", GalacticEconomy::LedgerCycle());
    int iRow = 0;
    for (unsigned int p = 0; GalacticEconomy::LedgerCycle() && p < GalacticSim::Planets(); ++p)
    {
        const GalacticEconomy::CycleRow* const pRow = GalacticEconomy::LedgerRow(p);
        if (!pRow || (!pRow->bInfluenced && pRow->fGross == 0.0f && pRow->fOwner == 0.0f &&
                      pRow->fCorruption == 0.0f && pRow->fSiphon == 0.0f && pRow->fPiracy == 0.0f))
        {
            continue;
        }
        Comma(pFile, iRow++);
        fputs("{\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(p));
        Num(pFile, "gross", pRow->fGross);
        Num(pFile, "owner", pRow->fOwner);
        Num(pFile, "corruption", pRow->fCorruption);
        Num(pFile, "siphon", pRow->fSiphon);
        Num(pFile, "piracy", pRow->fPiracy);
        fputs(",\"influenced\":", pFile);
        Bool(pFile, pRow->bInfluenced);
        fputs(",\"drawn\":", pFile);
        Bool(pFile, pRow->bDrawn);
        Num(pFile, "factor", pRow->fFactor);
        fputc('}', pFile);
    }
    fputs("]},\"changes\":[", pFile);
    for (unsigned int u = 0; u < GalacticCorruption::Changes(); ++u)
    {
        const GalacticCorruption::Change& kChange = GalacticCorruption::ChangeAt(u);
        static const char* const kapcCauses[] = {"seed", "transition", "destroyed"};
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"frame\":%u,\"planet\":", kChange.uFrame);
        Str(pFile, GalacticSim::PlanetName(kChange.uPlanet));
        fputs(",\"old\":", pFile);
        Str(pFile, GalacticCorruption::TypeName(kChange.iOld));
        fputs(",\"new\":", pFile);
        Str(pFile, GalacticCorruption::TypeName(kChange.iNew));
        fputs(",\"cause\":", pFile);
        Str(pFile, kChange.uCause < 3 ? kapcCauses[kChange.uCause] : "?");
        fputs(",\"beneficiary\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kChange.iBeneficiary));
        Num(pFile, "reward", kChange.fReward);
        fputs(",\"unlock\":", pFile);
        Str(pFile, kChange.uUnlock != FocDatabase::kNone ? FocDatabase::Name(kChange.uUnlock) : "none");
        fputc('}', pFile);
    }
    fputs("],\"unlocks\":[", pFile);
    int iUnlock = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        for (unsigned int u = 0; u < GalacticCorruption::UnlockCount((int)i); ++u)
        {
            Comma(pFile, iUnlock++);
            fputs("{\"player\":", pFile);
            Str(pFile, GalacticSim::PlayerName((int)i));
            fputs(",\"type\":", pFile);
            Str(pFile, FocDatabase::Name(GalacticCorruption::UnlockAt((int)i, u)));
            fputc('}', pFile);
        }
    }
    fputs("],\"offers\":[", pFile);
    int iOffer = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const GalacticCorruption::Offer* const pOffer = GalacticCorruption::OfferOf((int)i);
        if (!pOffer)
        {
            continue;
        }
        Comma(pFile, iOffer++);
        fprintf(pFile, "{\"serial\":%u,\"frame\":%u,\"player\":", pOffer->uSerial, pOffer->uFrame);
        Str(pFile, GalacticSim::PlayerName((int)i));
        fprintf(pFile, ",\"actor\":%u,\"actorType\":", pOffer->uActor);
        Str(pFile, FocDatabase::Name(pOffer->uActorType));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(pOffer->uPlanet));
        fputs(",\"rows\":[", pFile);
        for (unsigned int r = 0; r < pOffer->uRows; ++r)
        {
            GalacticCorruption::Check k;
            GalacticCorruption::Evaluate((int)i, pOffer->uPlanet, pOffer->akRows[r], &k);
            Comma(pFile, (int)r);
            fprintf(pFile, "{\"slot\":%u,\"type\":", pOffer->akRows[r].uSlot);
            Str(pFile, GalacticCorruption::TypeName(pOffer->akRows[r].iType));
            Num(pFile, "price", pOffer->akRows[r].fPrice);
            fputs(",\"enabled\":", pFile);
            Bool(pFile, k.bEnabled);
            fputs(",\"reason\":", pFile);
            Str(pFile, k.pcReason);
            fputs(",\"credits\":", pFile);
            Bool(pFile, k.bCredits);
            fprintf(pFile, ",\"missions\":[%u,%u],\"missionShown\":", k.uHaveMissions, k.uNeedMissions);
            Bool(pFile, k.bMissionShown);
            fprintf(pFile, ",\"units\":[%u,%u],\"unitShown\":", k.uHaveUnits, k.uNeedUnits);
            Bool(pFile, k.bUnitShown);
            fputs(",\"unitIcon\":", pFile);
            Str(pFile, k.uUnitIcon != FocDatabase::kNone ? FocDatabase::Name(k.uUnitIcon) : "none");
            fputs(",\"planetShown\":", pFile);
            Bool(pFile, k.bPlanetShown);
            fputs(",\"planets\":", pFile);
            Bool(pFile, k.bPlanets);
            fputs(",\"planetType\":", pFile);
            Str(pFile, k.uPlanetType != FocDatabase::kNone ? FocDatabase::Name(k.uPlanetType) : "none");
            fputc('}', pFile);
        }
        fputs("]}", pFile);
    }
    fputs("],\"executions\":[", pFile);
    for (unsigned int u = 0; u < GalacticCorruption::Executions(); ++u)
    {
        const GalacticCorruption::Execution& k = GalacticCorruption::ExecutionAt(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"frame\":%u,\"player\":", k.uFrame);
        Str(pFile, GalacticSim::PlayerName(k.iPlayer));
        fprintf(pFile, ",\"actor\":%u,\"actorType\":", k.uActor);
        Str(pFile, FocDatabase::Name(k.uActorType));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(k.uPlanet));
        fputs(",\"kind\":", pFile);
        Str(pFile, k.bRemoval ? "removal" : "corrupt");
        fprintf(pFile, ",\"choice\":%d,\"type\":", k.iChoice);
        Str(pFile, GalacticCorruption::TypeName(k.iType));
        Num(pFile, "price", k.fPrice);
        Num(pFile, "credits", k.fCredits);
        fprintf(pFile, ",\"consumed\":%u,\"result\":", k.uConsumed);
        Str(pFile, k.pcResult);
        fputc('}', pFile);
    }
    fputs("]}", pFile);
}

unsigned int suStoryFrom;

void StoryRecord(FILE* pFile)
{
    const GalacticStory::Window* const pWindow = GalacticStory::OpenedWindow();
    fprintf(pFile, ",\"story\":{\"window\":%u,\"quiet\":%u,\"goals\":[", pWindow ? pWindow->uSerial : 0,
            GalacticStory::QuietGoals());
    for (unsigned int u = 0; u < GalacticStory::Goals(); ++u)
    {
        const GalacticStory::Goal& k = GalacticStory::GoalAt(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"serial\":%u,\"player\":%d,\"dialog\":", k.uSerial, k.iPlayer);
        Str(pFile, k.acDialog);
        fprintf(pFile, ",\"chapter\":%d,\"tag\":", k.iChapter);
        Str(pFile, k.acTag);
        fprintf(pFile, ",\"read\":%s,\"completed\":%s}", k.bRead ? "true" : "false", k.bCompleted ? "true" : "false");
    }
    fputs("],\"objectives\":[", pFile);
    for (unsigned int u = 0; u < GalacticStory::Objectives(); ++u)
    {
        const GalacticStory::Objective& k = GalacticStory::ObjectiveAt(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"player\":%d,\"number\":%u,\"status\":%u,\"text\":", k.iPlayer, k.uNumber, k.uStatus);
        Str(pFile, k.acText);
        fputc('}', pFile);
    }
    const GalacticStory::Offer* const pOffer = GalacticStory::PendingOffer();
    fprintf(pFile, "],\"objectivesHidden\":%s,\"texts\":%u,\"offer\":%u",
            GalacticStory::ObjectivesHidden(GalacticSim::Local()) ? "true" : "false", GalacticStory::TextSerial(),
            pOffer ? pOffer->uSerial : 0);
    fputs(",\"triggered\":[", pFile);
    const unsigned int uEnd = GalacticStory::TriggeredSerial();
    suStoryFrom = suStoryFrom > uEnd ? 0 : suStoryFrom;
    int iWritten = 0;
    while (suStoryFrom < uEnd)
    {
        const GalacticStory::Triggered* const p = GalacticStory::TriggeredAt(++suStoryFrom);
        if (!p)
        {
            continue;
        }
        Comma(pFile, iWritten++);
        fprintf(pFile, "{\"serial\":%u,\"frame\":%u,\"plot\":", p->uSerial, p->uFrame);
        Str(pFile, p->acPlot);
        fputs(",\"event\":", pFile);
        Str(pFile, p->acEvent);
        fputc('}', pFile);
    }
    fputs("]}", pFile);
}

void CovertRecord(FILE* pFile)
{
    fputs(",\"covert\":{\"bribes\":[", pFile);
    for (unsigned int u = 0; u < GalacticFleets::Bribes(); ++u)
    {
        const GalacticFleets::Bribe& k = GalacticFleets::BribeAt(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"frame\":%u,\"fleet\":%u,\"payer\":", k.uFrame, k.uFleet);
        Str(pFile, GalacticSim::PlayerName(k.iPayer));
        Num(pFile, "total", k.fTotal);
        fputs(",\"recipients\":[", pFile);
        for (unsigned int r = 0; r < k.uRecipients; ++r)
        {
            Comma(pFile, (int)r);
            fputs("{\"player\":", pFile);
            Str(pFile, GalacticSim::PlayerName(k.aiRecipient[r]));
            Num(pFile, "credits", k.afCredits[r]);
            fputc('}', pFile);
        }
        fputs("]}", pFile);
    }
    fputs("],\"sabotageOffers\":[", pFile);
    int iOffers = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const GalacticCovert::SabotageOffer* const pOffer = GalacticCovert::OfferOf((int)i);
        if (!pOffer)
        {
            continue;
        }
        Comma(pFile, iOffers++);
        fputs("{\"player\":", pFile);
        Str(pFile, GalacticSim::PlayerName((int)i));
        fprintf(pFile, ",\"serial\":%u,\"frame\":%u,\"actor\":%u,\"planet\":", pOffer->uSerial, pOffer->uFrame,
                pOffer->uActor);
        Str(pFile, GalacticSim::PlanetName(pOffer->uPlanet));
        fprintf(pFile, ",\"history\":%u,\"rows\":[", GalacticCovert::SabotageCount(pOffer->uPlanet));
        for (unsigned int r = 0; r < pOffer->uRows; ++r)
        {
            Comma(pFile, (int)r);
            fprintf(pFile, "{\"object\":%u,\"type\":", pOffer->akRows[r].uObject);
            Str(pFile, FocDatabase::Name(pOffer->akRows[r].uType));
            Num(pFile, "price", pOffer->akRows[r].fPrice);
            Num(pFile, "base", pOffer->akRows[r].fBase);
            fputc('}', pFile);
        }
        fputs("]}", pFile);
    }
    fputs("],\"neutralizeOffers\":[", pFile);
    iOffers = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const GalacticCovert::NeutralizeOffer* const pOffer = GalacticCovert::NeutralizeOfferOf((int)i);
        if (!pOffer)
        {
            continue;
        }
        Comma(pFile, iOffers++);
        fputs("{\"player\":", pFile);
        Str(pFile, GalacticSim::PlayerName((int)i));
        fprintf(pFile, ",\"serial\":%u,\"frame\":%u,\"actor\":%u,\"actorType\":", pOffer->uSerial, pOffer->uFrame,
                pOffer->uActor);
        Str(pFile, FocDatabase::Name(pOffer->uActorType));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(pOffer->uPlanet));
        fputs(",\"options\":[", pFile);
        for (unsigned int r = 0; r < pOffer->uRows; ++r)
        {
            const GalacticCovert::NeutralizeRow& k = pOffer->akRows[r];
            Comma(pFile, (int)r);
            fputs("{\"target\":", pFile);
            if (k.bSiphon)
            {
                Str(pFile, "siphon");
            }
            else
            {
                fprintf(pFile, "%u", k.uTarget);
            }
            fputs(",\"type\":", pFile);
            Str(pFile, FocDatabase::Name(k.uType));
            fputs(",\"company\":", pFile);
            Str(pFile, FocDatabase::Name(k.uCompany));
            fputs(",\"owner\":", pFile);
            Str(pFile, GalacticSim::PlayerName(k.iOwner));
            fputs(",\"orbit\":", pFile);
            Bool(pFile, k.bOrbit);
            Num(pFile, "price", k.fPrice);
            Num(pFile, "actorAbsence", k.fActorAbsence);
            Num(pFile, "targetAbsence", k.fTargetAbsence);
            fputs(",\"valid\":", pFile);
            Bool(pFile, k.bValid);
            fputs(",\"why\":", pFile);
            Str(pFile, k.pcWhy ? k.pcWhy : "");
            fputc('}', pFile);
        }
        fputs("]}", pFile);
    }
    fputs("],\"marketOffers\":[", pFile);
    iOffers = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const GalacticMarket::Offer* const pOffer = GalacticMarket::OfferOf((int)i);
        if (!pOffer)
        {
            continue;
        }
        Comma(pFile, iOffers++);
        fputs("{\"player\":", pFile);
        Str(pFile, GalacticSim::PlayerName((int)i));
        fprintf(pFile, ",\"serial\":%u,\"frame\":%u,\"actor\":%u,\"actorType\":", pOffer->uSerial, pOffer->uFrame,
                pOffer->uActor);
        Str(pFile, FocDatabase::Name(pOffer->uActorType));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(pOffer->uPlanet));
        Num(pFile, "absence", pOffer->fAbsence);
        fputs(",\"rows\":[", pFile);
        for (unsigned int r = 0; r < pOffer->uRows; ++r)
        {
            const GalacticMarket::OfferRow& k = pOffer->akRows[r];
            Comma(pFile, (int)r);
            fputs("{\"item\":", pFile);
            Str(pFile, GalacticMarket::ItemAt(k.uItem).pcName);
            Num(pFile, "price", k.fPrice);
            fputs(",\"uncommon\":", pFile);
            Bool(pFile, k.bUncommon);
            fputs(",\"owned\":", pFile);
            Bool(pFile, k.bOwned);
            fputc('}', pFile);
        }
        fputs("]}", pFile);
    }
    fputs("],\"marketOwned\":[", pFile);
    iOffers = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        for (unsigned int u = 0; u < GalacticMarket::Items(); ++u)
        {
            if (!GalacticMarket::Owned((int)i, u))
            {
                continue;
            }
            Comma(pFile, iOffers++);
            fputs("{\"player\":", pFile);
            Str(pFile, GalacticSim::PlayerName((int)i));
            fputs(",\"item\":", pFile);
            Str(pFile, GalacticMarket::ItemAt(u).pcName);
            fputc('}', pFile);
        }
    }
    fputs("],\"hackOffers\":[", pFile);
    iOffers = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const GalacticCovert::HackOffer* const pOffer = GalacticCovert::HackOfferOf((int)i);
        if (!pOffer)
        {
            continue;
        }
        Comma(pFile, iOffers++);
        fputs("{\"player\":", pFile);
        Str(pFile, GalacticSim::PlayerName((int)i));
        fprintf(pFile, ",\"serial\":%u,\"frame\":%u,\"actor\":%u,\"planet\":", pOffer->uSerial, pOffer->uFrame,
                pOffer->uActor);
        Str(pFile, GalacticSim::PlanetName(pOffer->uPlanet));
        Num(pFile, "price", pOffer->fPrice);
        fputc('}', pFile);
    }
    fputs("],\"neutralizations\":[", pFile);
    for (unsigned int u = 0; u < GalacticCovert::Neutralizations(); ++u)
    {
        const GalacticCovert::Neutralization& k = GalacticCovert::NeutralizationAt(u);
        Comma(pFile, (int)u);
        fputs("{\"company\":", pFile);
        Str(pFile, FocDatabase::Name(k.uCompany));
        fputs(",\"attacker\":", pFile);
        Str(pFile, GalacticSim::PlayerName(k.iAttacker));
        fprintf(pFile, ",\"count\":%u}", k.uCount);
    }
    fputs("],\"results\":[", pFile);
    for (unsigned int u = 0; u < GalacticCovert::Results(); ++u)
    {
        const GalacticCovert::Result& k = GalacticCovert::ResultAt(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"frame\":%u,\"kind\":", k.uFrame);
        Str(pFile, GalacticAbilities::CodeName(k.uCode));
        fputs(",\"player\":", pFile);
        Str(pFile, GalacticSim::PlayerName(k.iPlayer));
        fprintf(pFile, ",\"actor\":%u,\"actorType\":", k.uActor);
        Str(pFile, FocDatabase::Name(k.uActorType));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(k.uPlanet));
        fputs(",\"target\":", pFile);
        Str(pFile, k.uTarget != FocDatabase::kNone ? FocDatabase::Name(k.uTarget) : "none");
        Num(pFile, "price", k.fPrice);
        Num(pFile, "fraction", k.fFraction);
        fprintf(pFile, ",\"end\":%u", k.uEnd);
        Num(pFile, "credits", k.fCredits);
        fputs(",\"result\":", pFile);
        Str(pFile, k.pcResult ? k.pcResult : "");
        fputc('}', pFile);
    }
    fputs("]}", pFile);
}

void GalacticRecord(const char* pcWhy)
{
    FILE* const pFile = spGalacticJson;
    if (!pFile)
    {
        return;
    }
    Sep(skGalacticJson);
    fputs("{\"why\":", pFile);
    Str(pFile, pcWhy);
    fprintf(pFile, ",\"sync\":%u,\"mode\":%u,\"speed\":%u,\"ff\":", GalacticClock::SyncFrame(),
            GalacticClock::ModeFrame(), GalacticClock::Speed());
    Bool(pFile, GalacticClock::FastForward());
    fprintf(pFile, ",\"pause\":%u,\"paused\":", GalacticClock::PauseCount());
    Bool(pFile, GalacticClock::Paused());
    fprintf(pFile, ",\"seed\":%u,\"draws\":%u,\"state\":%u,\"fedUs\":%llu", gSeed, GalacticRandom::Draws(),
            GalacticRandom::State(), GalacticClock::FedMicroseconds());
    if (!GalacticSim::Running())
    {
        fputc('}', pFile);
        return;
    }
    fprintf(pFile, ",\"cycle\":%u,\"pip\":%u,\"players\":[", GalacticEconomy::Cycle(), GalacticEconomy::PipLevel());
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player(i);
        Comma(pFile, (int)i);
        fputs("{\"faction\":", pFile);
        Str(pFile, FocDatabase::Name(kPlayer.uFaction));
        fputs(",\"human\":", pFile);
        Bool(pFile, kPlayer.bHuman);
        Num(pFile, "credits", kPlayer.fCredits);
        fprintf(pFile, ",\"tech\":%d,\"max\":%d", kPlayer.iTech, kPlayer.iMaxTech);
        Num(pFile, "income", GalacticEconomy::PlayerIncome((int)i));
        Num(pFile, "cap", GalacticEconomy::Cap((int)i));
        fprintf(pFile, ",\"pop\":%d,\"popCap\":%d,\"displayedTech\":%d,\"unlocked\":%u,\"captured\":%u}",
                GalacticProduction::PopulationUsed((int)i), GalacticProduction::PopulationCap((int)i),
                GalacticTech::Displayed((int)i), GalacticTech::UnlockedCount((int)i), GalacticPolitics::Captured((int)i));
    }
    fputs("],\"planets\":[", pFile);
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        Comma(pFile, (int)i);
        fputs("{\"name\":", pFile);
        Str(pFile, FocDatabase::Name(kPlanet.uType));
        fputs(",\"owner\":", pFile);
        Str(pFile, kPlanet.iOwner >= 0 ? FocDatabase::Name(GalacticSim::Player(kPlanet.iOwner).uFaction) : "");
        fputs(",\"controlPlayer\":", pFile);
        Str(pFile, kPlanet.iControlPlayer >= 0 ? FocDatabase::Name(GalacticSim::Player(kPlanet.iControlPlayer).uFaction)
                                               : "");
        Num(pFile, "control", kPlanet.fControl);
        Num(pFile, "goal", kPlanet.fGoal);
        Num(pFile, "rate", kPlanet.fRate);
        Num(pFile, "blackMarket", kPlanet.fBlackMarket);
        Num(pFile, "political", kPlanet.fPolitical);
        Num(pFile, "income", GalacticEconomy::PlanetIncome(i));
        fputs(",\"destroyed\":", pFile);
        Bool(pFile, kPlanet.bDestroyed);
        fputs(",\"station\":", pFile);
        Str(pFile, kPlanet.uStation != FocDatabase::kNone ? FocDatabase::Name(kPlanet.uStation) : "");
        fprintf(pFile, ",\"stationLevel\":%d", kPlanet.iStationLevel);
        const bool bDiscovered = GalacticMarkers::Discovered(i);
        bool bSpaceKnown = false;
        bool bGroundKnown = false;
        GalacticMarkers::LevelsKnown(i, &bSpaceKnown, &bGroundKnown);
        fputs(",\"model\":", pFile);
        Str(pFile, !bDiscovered && GalacticScene::HasAlt(i, 2) ? "alt2" : "normal");
        fputs(",\"discovered\":", pFile);
        Bool(pFile, bDiscovered);
        fputs(",\"known\":[", pFile);
        Bool(pFile, bSpaceKnown);
        fputc(',', pFile);
        Bool(pFile, bGroundKnown);
        fputc(']', pFile);
        bool bAbilityDrawn = false;
        const char* const pcAbilityIcon = GalacticMarkers::AbilityIcon(i, &bAbilityDrawn);
        if (pcAbilityIcon)
        {
            fputs(",\"ability_icons\":[{\"icon\":", pFile);
            Str(pFile, pcAbilityIcon);
            fputs(",\"drawn\":", pFile);
            Bool(pFile, bAbilityDrawn);
            fputs("}]", pFile);
        }
        GalacticQueue(pFile, i, GalacticProduction::kSpace);
        GalacticQueue(pFile, i, GalacticProduction::kGround);
        fputc('}', pFile);
    }
    fputs("],\"fleets\":[", pFile);
    int iFleets = 0;
    for (unsigned int k = 0; k < GalacticFleets::Alive(); ++k)
    {
        const unsigned int i = GalacticFleets::AliveAt(k);
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        Comma(pFile, iFleets++);
        fprintf(pFile, "{\"serial\":%u,\"owner\":", kFleet.uSerial);
        Str(pFile, kFleet.iOwner >= 0 ? FocDatabase::Name(GalacticSim::Player(kFleet.iOwner).uFaction) : "");
        fputs(",\"planet\":", pFile);
        Str(pFile, kFleet.bOnLeg ? "" : GalacticSim::PlanetName(kFleet.uPlanet));
        fprintf(pFile, ",\"slot\":%u,\"orbit\":%u,\"members\":[", kFleet.uSlot, kFleet.uOrbitSeq);
        int iMember = 0;
        for (unsigned int u = GalacticFleets::First(i); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            Comma(pFile, iMember++);
            fprintf(pFile, "{\"serial\":%u,\"type\":", kObject.uSerial);
            Str(pFile, FocDatabase::Name(kObject.uType));
            fputs(",\"carries\":", pFile);
            Str(pFile, kObject.uCarries != FocDatabase::kNone ? FocDatabase::Name(kObject.uCarries) : "");
            fprintf(pFile, ",\"hold\":%u,\"planet\":", kObject.uHold);
            Str(pFile, kObject.uPlanet < GalacticSim::Planets() ? GalacticSim::PlanetName(kObject.uPlanet) : "");
            Num(pFile, "paid", kObject.fPaid);
            fputs(",\"raiding\":", pFile);
            Bool(pFile, kObject.bRaiding);
            fputc('}', pFile);
        }
        fputs("],\"leg\":", pFile);
        if (kFleet.bOnLeg)
        {
            fputs("{\"from\":", pFile);
            Str(pFile, GalacticSim::PlanetName(kFleet.uFrom));
            fputs(",\"to\":", pFile);
            Str(pFile, GalacticSim::PlanetName(kFleet.uTo));
            fprintf(pFile, ",\"frame\":%u,\"pos\":[%.9g,%.9g,%.9g],\"end\":[%.9g,%.9g,%.9g]}", kFleet.uLegFrame,
                    kFleet.afPos[0], kFleet.afPos[1], kFleet.afPos[2], kFleet.afDest[0], kFleet.afDest[1],
                    kFleet.afDest[2]);
        }
        else
        {
            fputs("null", pFile);
        }
        fputs(",\"path\":[", pFile);
        for (unsigned int h = 0; h < kFleet.uPath; ++h)
        {
            Comma(pFile, (int)h);
            Str(pFile, GalacticSim::PlanetName(kFleet.auPath[h]));
        }
        fprintf(pFile, "],\"hop\":%u,\"dest\":", kFleet.uHop);
        Str(pFile, kFleet.iDest >= 0 ? GalacticSim::PlanetName((unsigned int)kFleet.iDest) : "");
        fputs(",\"raid\":", pFile);
        Str(pFile, kFleet.iRaid >= 0 ? GalacticSim::PlanetName((unsigned int)kFleet.iRaid) : "");
        fputs(",\"pending\":", pFile);
        Str(pFile, kFleet.iPendingAbility >= 0 ? GalacticSim::PlanetName((unsigned int)kFleet.iPendingAbility) : "");
        fprintf(pFile, ",\"speed\":%.9g,\"facing\":[%.9g,%.9g,%.9g]}", kFleet.fSpeed, kFleet.afFacing[0],
                kFleet.afFacing[1], kFleet.afFacing[2]);
    }
    fputs("],\"arrivals\":[", pFile);
    for (unsigned int a = 0; a < GalacticFleets::Arrivals(); ++a)
    {
        const GalacticFleets::Arrival& kArrival = GalacticFleets::ArrivalAt(a);
        Comma(pFile, (int)a);
        fprintf(pFile, "{\"fleet\":%u,\"planet\":", kArrival.uSerial);
        Str(pFile, GalacticSim::PlanetName(kArrival.uPlanet));
        fprintf(pFile, ",\"frame\":%u}", kArrival.uFrame);
    }
    fprintf(pFile, "],\"fog\":{\"threshold\":%u,\"players\":[", GalacticFog::Threshold());
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        Comma(pFile, (int)i);
        fputs("{\"faction\":", pFile);
        Str(pFile, GalacticSim::PlayerName((int)i));
        fputs(",\"discovered\":[", pFile);
        int iItem = 0;
        for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
        {
            if (GalacticFog::RecordAt((int)i, p).bDiscovered)
            {
                Comma(pFile, iItem++);
                Str(pFile, GalacticSim::PlanetName(p));
            }
        }
        fputs("],\"records\":[", pFile);
        iItem = 0;
        for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
        {
            const GalacticFog::Record& kRecord = GalacticFog::RecordAt((int)i, p);
            if (!kRecord.uCounter && !kRecord.uMask && kRecord.iApparentOwner < 0)
            {
                continue;
            }
            Comma(pFile, iItem++);
            fputs("{\"planet\":", pFile);
            Str(pFile, GalacticSim::PlanetName(p));
            fprintf(pFile, ",\"counter\":%u,\"mask\":%u,\"refresh\":%u,\"apparentOwner\":", kRecord.uCounter,
                    kRecord.uMask, kRecord.uRefresh);
            Str(pFile, GalacticSim::PlayerName(kRecord.iApparentOwner));
            Num(pFile, "apparentControl", kRecord.fApparentControl);
            fputc('}', pFile);
        }
        fputs("]}", pFile);
    }
    fputs("],\"sources\":[", pFile);
    for (unsigned int u = 0; u < GalacticFog::Sources(); ++u)
    {
        const GalacticFog::Source& kSource = GalacticFog::SourceAt(u);
        Comma(pFile, (int)u);
        fputs("{\"player\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kSource.iPlayer));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(kSource.uPlanet));
        fputs(",\"source\":", pFile);
        if (kSource.uSource & GalacticFog::kPlanetSource)
        {
            Str(pFile, GalacticSim::PlanetName(kSource.uSource & ~GalacticFog::kPlanetSource));
        }
        else
        {
            fprintf(pFile, "%u", kSource.uSource);
        }
        fprintf(pFile, ",\"ability\":%u,\"mask\":%u,\"final\":%lld}", kSource.uAbility, kSource.uMask,
                kSource.uFinal == GalacticFog::kForever ? -1LL : (long long)kSource.uFinal);
    }
    fputs("]}", pFile);
    fprintf(pFile, ",\"heroes\":{\"placed\":%u,\"refused\":%u,\"returns\":[", GalacticHeroes::Placed(),
            GalacticHeroes::Refused());
    for (unsigned int u = 0; u < GalacticHeroes::Count(); ++u)
    {
        const GalacticHeroes::Return& kReturn = GalacticHeroes::At(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"serial\":%u,\"object\":%u,\"type\":", kReturn.uSerial, kReturn.uObject);
        Str(pFile, FocDatabase::Name(kReturn.uType));
        fputs(",\"owner\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kReturn.iOwner));
        fputs(",\"killer\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kReturn.iKiller));
        fputs(",\"from\":", pFile);
        Str(pFile, GalacticSim::PlanetName(kReturn.uFromPlanet));
        fprintf(pFile, ",\"start\":%d,\"due\":%d}", kReturn.iStartFrame, kReturn.iDueFrame);
    }
    fputs("]}", pFile);
    fprintf(pFile, ",\"abilities\":{\"profiles\":%u,\"results\":[", GalacticAbilities::Profiles());
    for (unsigned int u = 0; u < GalacticAbilities::Results(); ++u)
    {
        const GalacticAbilities::Result& kResult = GalacticAbilities::ResultAt(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"serial\":%u,\"actor\":%u,\"type\":", kResult.uSerial, kResult.uActor);
        Str(pFile, FocDatabase::Name(kResult.uType));
        fputs(",\"kind\":", pFile);
        Str(pFile, GalacticAbilities::CodeName(kResult.uCode));
        fputs(",\"owner\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kResult.iOwner));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName(kResult.uPlanet));
        fprintf(pFile, ",\"frame\":%u,\"expiry\":%u,\"success\":%s}", kResult.uFrame, kResult.uExpiry,
                kResult.bSuccess ? "true" : "false");
    }
    fputs("],\"pending\":[", pFile);
    int iPending = 0;
    for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(f);
        if (!kFleet.bAlive || kFleet.iPendingSpot < 0)
        {
            continue;
        }
        Comma(pFile, iPending++);
        fprintf(pFile, "{\"fleet\":%u,\"actor\":%u,\"kind\":", f, kFleet.uPendingActor);
        Str(pFile, GalacticAbilities::CodeName(kFleet.uPendingCode));
        fputs(",\"planet\":", pFile);
        Str(pFile, GalacticSim::PlanetName((unsigned int)kFleet.iPendingSpot));
        fputc('}', pFile);
    }
    fputs("]}", pFile);
    CorruptionRecord(pFile);
    CovertRecord(pFile);
    StoryRecord(pFile);
    unsigned int uPanelPlanet = 0;
    bool bPanelInfo = false;
    unsigned int uPanelRows = 0;
    unsigned int uPanelEnabled = 0;
    const bool bPanel = FocUiCorrupt::State(&uPanelPlanet, &bPanelInfo, &uPanelRows, &uPanelEnabled);
    fputs(",\"corruptPanel\":{\"open\":", pFile);
    Bool(pFile, bPanel);
    fputs(",\"planet\":", pFile);
    Str(pFile, bPanel ? GalacticSim::PlanetName(uPanelPlanet) : "none");
    fputs(",\"info\":", pFile);
    Bool(pFile, bPanel && bPanelInfo);
    fprintf(pFile, ",\"rows\":%u,\"enabled\":%u}", uPanelRows, uPanelEnabled);
    const char* const apcCovert[3] = {"sabotage", "market", "hack"};
    for (unsigned int i = 0; i < 3; ++i)
    {
        unsigned int uCovertPlanet = 0;
        unsigned int uCovertRows = 0;
        unsigned int uCovertUsable = 0;
        const bool bCovert = FocUiCovert::State(i, &uCovertPlanet, &uCovertRows, &uCovertUsable);
        fprintf(pFile, ",\"%sPanel\":{\"open\":", apcCovert[i]);
        Bool(pFile, bCovert);
        fputs(",\"planet\":", pFile);
        Str(pFile, bCovert ? GalacticSim::PlanetName(uCovertPlanet) : "none");
        fprintf(pFile, ",\"rows\":%u,\"usable\":%u}", uCovertRows, uCovertUsable);
    }
    unsigned int uNeutralizePlanet = 0;
    unsigned int uNeutralizeOptions = 0;
    unsigned int uNeutralizeShown = 0;
    const bool bNeutralize = FocUiSlice::NeutralizeState(&uNeutralizePlanet, &uNeutralizeOptions, &uNeutralizeShown);
    fputs(",\"neutralizePanel\":{\"open\":", pFile);
    Bool(pFile, bNeutralize);
    fputs(",\"planet\":", pFile);
    Str(pFile, bNeutralize ? GalacticSim::PlanetName(uNeutralizePlanet) : "none");
    fprintf(pFile, ",\"options\":%u,\"shown\":%u}", uNeutralizeOptions, uNeutralizeShown);
    RadarRecord(pFile);
    HeroBarRecord(pFile);
    fputs(",\"conflicts\":[", pFile);
    for (unsigned int c = 0; c < GalacticConflicts::Count(); ++c)
    {
        const GalacticConflicts::Conflict& kConflict = GalacticConflicts::At(c);
        Comma(pFile, (int)c);
        fprintf(pFile, "{\"serial\":%u,\"planet\":", kConflict.uSerial);
        Str(pFile, GalacticSim::PlanetName(kConflict.uPlanet));
        fputs(",\"layer\":", pFile);
        Str(pFile, GalacticConflicts::LayerName(kConflict.uLayer));
        fputs(",\"admission\":", pFile);
        Str(pFile, GalacticConflicts::AdmissionName(kConflict.uAdmission));
        fprintf(pFile, ",\"frame\":%u,\"attacker\":", kConflict.uFrame);
        Str(pFile, GalacticSim::PlayerName(kConflict.iAttacker));
        fputs(",\"defender\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kConflict.iDefender));
        fprintf(pFile, ",\"fleet\":%d,\"announced\":%s,\"live\":%s}",
                kConflict.uFleetSerial == GalacticConflicts::kNone ? -1 : (int)kConflict.uFleetSerial,
                kConflict.bAnnounced ? "true" : "false", kConflict.bLive ? "true" : "false");
    }
    fputs("],\"battles\":[", pFile);
    for (unsigned int r = 0; r < GalacticConflicts::Records(); ++r)
    {
        const GalacticConflicts::BattleRecord& kRecord = GalacticConflicts::RecordAt(r);
        const GalacticAutoResolve::Battle& kBattle = kRecord.kBattle;
        const unsigned int uA = kBattle.uFirstSide < GalacticAutoResolve::kSides ? kBattle.uFirstSide : 1;
        Comma(pFile, (int)r);
        fprintf(pFile, "{\"serial\":%u,\"planet\":", kRecord.uSerial);
        Str(pFile, GalacticSim::PlanetName(kRecord.uPlanet));
        fputs(",\"layer\":", pFile);
        Str(pFile, GalacticConflicts::LayerName(kRecord.uLayer));
        fputs(",\"admission\":", pFile);
        Str(pFile, GalacticConflicts::AdmissionName(kRecord.uAdmission));
        fprintf(pFile, ",\"frame\":%u,\"arbitrated\":%u,\"attacker\":", kRecord.uFrame, kRecord.uArbitrated);
        Str(pFile, GalacticSim::PlayerName(kRecord.iAttacker));
        fputs(",\"defender\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kRecord.iDefender));
        fputs(",\"sideA\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kBattle.aiOwner[uA]));
        fputs(",\"sideB\":", pFile);
        Str(pFile, GalacticSim::PlayerName(kBattle.aiOwner[1 - uA]));
        fprintf(pFile, ",\"firstSide\":%d,\"refused\":%u,\"combatants\":[",
                kBattle.uFirstSide < GalacticAutoResolve::kSides ? (int)kBattle.uFirstSide : -1, kBattle.uRefused);
        for (unsigned int i = 0; i < kBattle.uCount; ++i)
        {
            const GalacticAutoResolve::Combatant& kCombatant = kBattle.akAll[i];
            Comma(pFile, (int)i);
            fprintf(pFile, "{\"side\":%u,\"object\":%d,\"type\":", kCombatant.uSide,
                    kCombatant.uObject == GalacticAutoResolve::kNoObject ? -1 : (int)kCombatant.uObject);
            Str(pFile, FocDatabase::Name(kCombatant.uType));
            fputs(",\"original\":", pFile);
            Str(pFile, FocDatabase::Name(kCombatant.uOriginal));
            fputs(",\"owner\":", pFile);
            Str(pFile, GalacticSim::PlayerName(kCombatant.iOwner));
            fprintf(pFile, ",\"station\":%s,\"transport\":%s,\"hero\":%s,\"base\":%s,\"super\":%s,\"killer\":%s",
                    kCombatant.bStation ? "true" : "false", kCombatant.bTransport ? "true" : "false",
                    kCombatant.uHero != FocDatabase::kNone ? "true" : "false", kCombatant.bBase ? "true" : "false",
                    kCombatant.bSuper ? "true" : "false", kCombatant.bKiller ? "true" : "false");
            Num(pFile, "power", kCombatant.fPower);
            fprintf(pFile, ",\"spawnPower\":%.17g,\"parts\":[", kCombatant.dSpawnPower);
            for (unsigned int k = 0; k < kCombatant.uParts; ++k)
            {
                Comma(pFile, (int)k);
                Str(pFile, FocDatabase::Name(kCombatant.auParts[k]));
            }
            fputs("],\"spawns\":[", pFile);
            for (unsigned int k = 0; k < kCombatant.uSpawns; ++k)
            {
                Comma(pFile, (int)k);
                fputs("{\"type\":", pFile);
                Str(pFile, FocDatabase::Name(kCombatant.akSpawns[k].uType));
                fprintf(pFile, ",\"count\":%u}", kCombatant.akSpawns[k].uCount);
            }
            fputs("]}", pFile);
        }
        fputs("],\"initial\":[", pFile);
        for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
        {
            Comma(pFile, (int)s);
            fputc('[', pFile);
            for (unsigned int k = 0; k < GalacticAutoResolve::kFirstCategory + kBattle.uRows; ++k)
            {
                Comma(pFile, (int)k);
                fprintf(pFile, "%.17g", kBattle.aadInitial[s][k]);
            }
            fputc(']', pFile);
        }
        const GalacticAutoResolve::Result& kResult = kRecord.kResult;
        const GalacticAutoResolve::Outcome& kOutcome = kResult.kOutcome;
        fputs("],\"remaining\":[", pFile);
        for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
        {
            Comma(pFile, (int)s);
            fputc('[', pFile);
            for (unsigned int k = 0; k < GalacticAutoResolve::kFirstCategory + kBattle.uRows; ++k)
            {
                Comma(pFile, (int)k);
                fprintf(pFile, "%.17g", kOutcome.aadRemaining[s][k]);
            }
            fputc(']', pFile);
        }
        fprintf(pFile, "],\"winnerSide\":%d,\"winner\":", kOutcome.iWinner);
        Str(pFile, GalacticSim::PlayerName(kBattle.aiOwner[kOutcome.iWinner]));
        fprintf(pFile, ",\"overrun\":%d,\"shortcut\":%s,\"retreat\":%s,\"superweaponDestroyed\":%s,\"budget\":[",
                kOutcome.iOverrun, kOutcome.bShortcut ? "true" : "false", kOutcome.bRetreat ? "true" : "false",
                kOutcome.bSuperweaponDestroyed ? "true" : "false");
        for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
        {
            Comma(pFile, (int)s);
            fprintf(pFile, "%.17g", kResult.akSide[s].dBudget);
        }
        fprintf(pFile, "],\"drawsRefused\":%u,\"draws\":[", kResult.uDrawsRefused);
        for (unsigned int d = 0; d < kResult.uDraws; ++d)
        {
            const GalacticAutoResolve::Draw& kDraw = kResult.akDraws[d];
            Comma(pFile, (int)d);
            fprintf(pFile, "{\"stream\":%u,\"count\":%u,\"pick\":%u,\"object\":%d}", kDraw.uStream, kDraw.uCount,
                    kDraw.uPick, kDraw.uObject == GalacticAutoResolve::kNoObject ? -1 : (int)kDraw.uObject);
        }
        fputs("],\"casualties\":[", pFile);
        for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
        {
            const GalacticAutoResolve::SideResult& kSide = kResult.akSide[s];
            Comma(pFile, (int)s);
            fputc('[', pFile);
            for (unsigned int c = 0; c < kSide.uCount; ++c)
            {
                const GalacticAutoResolve::Casualty& kCasualty = kSide.akList[c];
                Comma(pFile, (int)c);
                fprintf(pFile, "{\"object\":%d,\"type\":",
                        kCasualty.uObject == GalacticAutoResolve::kNoObject ? -1 : (int)kCasualty.uObject);
                Str(pFile, FocDatabase::Name(kBattle.akAll[kCasualty.uCombatant].uOriginal));
                fprintf(pFile, ",\"dies\":%s,\"downgrade\":", kCasualty.bDies ? "true" : "false");
                if (kCasualty.uDowngrade != FocDatabase::kNone)
                {
                    Str(pFile, FocDatabase::Name(kCasualty.uDowngrade));
                }
                else
                {
                    fputs("null", pFile);
                }
                fprintf(pFile, ",\"escapes\":%s}", kCasualty.bEscapes ? "true" : "false");
            }
            fputc(']', pFile);
        }
        fputs("],\"station\":", pFile);
        if (kResult.uStation != GalacticAutoResolve::kNoObject)
        {
            fputs("{\"old\":", pFile);
            Str(pFile, FocDatabase::Name(kResult.uStationOld));
            fputs(",\"new\":", pFile);
            if (kResult.uStationNew != FocDatabase::kNone)
            {
                Str(pFile, FocDatabase::Name(kResult.uStationNew));
            }
            else
            {
                fputs("null", pFile);
            }
            fputc('}', pFile);
        }
        else
        {
            fputs("null", pFile);
        }
        fprintf(pFile, ",\"deathsRefused\":%u,\"deaths\":[", kRecord.uDeathsRefused);
        for (unsigned int d = 0; d < kRecord.uDeaths; ++d)
        {
            const GalacticConflicts::Death& kDeath = kRecord.akDeaths[d];
            Comma(pFile, (int)d);
            fprintf(pFile, "{\"object\":%u,\"type\":", kDeath.uObject);
            Str(pFile, FocDatabase::Name(kDeath.uType));
            fputs(",\"owner\":", pFile);
            Str(pFile, GalacticSim::PlayerName(kDeath.iOwner));
            fputs(",\"killer\":", pFile);
            Str(pFile, GalacticSim::PlayerName(kDeath.iKiller));
            fputs(",\"planet\":", pFile);
            Str(pFile, GalacticSim::PlanetName(kDeath.uPlanet));
            fprintf(pFile, ",\"refused\":%s}", kDeath.bRefused ? "true" : "false");
        }
        fprintf(pFile, "],\"bountyRefused\":%u,\"bounty\":[", kRecord.uBountyRefused);
        for (unsigned int b = 0; b < kRecord.uBounty; ++b)
        {
            const GalacticConflicts::Payment& kPayment = kRecord.akBounty[b];
            Comma(pFile, (int)b);
            fputs("{\"player\":", pFile);
            Str(pFile, GalacticSim::PlayerName(kPayment.iPlayer));
            fprintf(pFile, ",\"object\":%u,\"type\":", kPayment.uObject);
            Str(pFile, FocDatabase::Name(kPayment.uType));
            fprintf(pFile, ",\"value\":%.9g}", kPayment.fValue);
        }
        fputs("],\"retreating\":", pFile);
        if (kRecord.iRetreating >= 0)
        {
            Str(pFile, GalacticSim::PlayerName(kRecord.iRetreating));
        }
        else
        {
            fputs("null", pFile);
        }
        fprintf(pFile, ",\"retreatsRefused\":%u,\"retreats\":[", kRecord.uRetreatsRefused);
        for (unsigned int t = 0; t < kRecord.uRetreats; ++t)
        {
            const GalacticConflicts::Retreat& kRetreat = kRecord.akRetreats[t];
            Comma(pFile, (int)t);
            fprintf(pFile, "{\"fleet\":%u,\"serial\":%u,\"from\":", kRetreat.uFleet, kRetreat.uSerial);
            Str(pFile, GalacticSim::PlanetName(kRetreat.uFrom));
            fputs(",\"to\":", pFile);
            if (kRetreat.uTo < GalacticSim::Planets())
            {
                Str(pFile, GalacticSim::PlanetName(kRetreat.uTo));
            }
            else
            {
                fputs("null", pFile);
            }
            fprintf(pFile, ",\"moved\":%s}", kRetreat.bMoved ? "true" : "false");
        }
        fputs("],\"bomber\":", pFile);
        if (kRecord.uBomber != FocDatabase::kNone)
        {
            Str(pFile, FocDatabase::Name(kRecord.uBomber));
        }
        else
        {
            fputs("null", pFile);
        }
        fprintf(pFile, ",\"landingsRefused\":%u,\"landed\":[", kRecord.uLandingsRefused);
        for (unsigned int l = 0; l < kRecord.uLanded; ++l)
        {
            Comma(pFile, (int)l);
            fprintf(pFile, "{\"object\":%u,\"slot\":%u}", kRecord.akLanded[l].uObject, kRecord.akLanded[l].uSlot);
        }
        fputs("],\"surplus\":[", pFile);
        for (unsigned int l = 0; l < kRecord.uSurplus; ++l)
        {
            Comma(pFile, (int)l);
            fprintf(pFile, "{\"object\":%u,\"slot\":%u,\"fleet\":%u}", kRecord.akSurplus[l].uObject,
                    kRecord.akSurplus[l].uSlot, kRecord.akSurplus[l].uFleet);
        }
        fputs("],\"rollback\":[", pFile);
        for (unsigned int l = 0; l < kRecord.uRollback; ++l)
        {
            Comma(pFile, (int)l);
            fprintf(pFile, "{\"object\":%u,\"slot\":%u,\"fleet\":%u}", kRecord.akRollback[l].uObject,
                    kRecord.akRollback[l].uSlot, kRecord.akRollback[l].uFleet);
        }
        fputs("]}", pFile);
    }
    fputs("],\"summaries\":[", pFile);
    for (unsigned int u = 0; u < GalacticConflicts::Summaries(); ++u)
    {
        const GalacticConflicts::Summary& kSummary = GalacticConflicts::SummaryAt(u);
        Comma(pFile, (int)u);
        fprintf(pFile, "{\"serial\":%u,\"planet\":", kSummary.uSerial);
        Str(pFile, GalacticSim::PlanetName(kSummary.uPlanet));
        fputs(",\"layer\":", pFile);
        Str(pFile, GalacticConflicts::LayerName(kSummary.uLayer));
        fprintf(pFile, ",\"frame\":%u,\"winner\":", kSummary.uFrame);
        Str(pFile, GalacticSim::PlayerName(kSummary.iWinner));
        fprintf(pFile, ",\"won\":%s,\"bounty\":%.9g", kSummary.bWon ? "true" : "false", kSummary.fBounty);
        for (unsigned int s = 0; s < 2; ++s)
        {
            fputs(s ? "],\"enemy\":[" : ",\"yours\":[", pFile);
            for (unsigned int k = 0; k < kSummary.auKinds[s]; ++k)
            {
                Comma(pFile, (int)k);
                fputs("{\"type\":", pFile);
                Str(pFile, FocDatabase::Name(kSummary.aauTypes[s][k]));
                fprintf(pFile, ",\"count\":%u}", kSummary.aauCounts[s][k]);
            }
        }
        fputs("]}", pFile);
    }
    fprintf(pFile, "],\"victory\":{\"found\":%s,\"winner\":", GalacticVictory::Found() ? "true" : "false");
    Str(pFile, GalacticSim::PlayerName(GalacticVictory::Winner()));
    fprintf(pFile, ",\"kind\":%d,\"frame\":%u,\"pending\":[",
            GalacticVictory::Found() ? (int)GalacticVictory::Kind() : -1, GalacticVictory::FoundFrame());
    if (GalacticVictory::Pending())
    {
        fputs("{\"player\":", pFile);
        Str(pFile, GalacticSim::PlayerName(GalacticVictory::PendingPlayer()));
        fprintf(pFile, ",\"kind\":%u,\"left\":%d}", GalacticVictory::PendingKind(), GalacticVictory::PendingLeft());
    }
    fprintf(pFile, "]},\"fleetPeak\":%u}", GalacticFleets::Peak());
}

void GalacticHistoryRow(int iPlayer, const GalacticHistory::Sample& kSample)
{
    FILE* const pFile = spGalacticHistory;
    if (!pFile)
    {
        return;
    }
    Comma(pFile, (int)suHistoryRows++);
    fputs("{\"player\":", pFile);
    Str(pFile, GalacticSim::PlayerName(iPlayer));
    fprintf(pFile, ",\"sync\":%u,\"frame\":%u", GalacticClock::SyncFrame(), kSample.uFrame);
    Num(pFile, "economy", kSample.fEconomy);
    Num(pFile, "military", kSample.fMilitary);
    fprintf(pFile, ",\"planets\":%u,\"tech\":%d}", kSample.uPlanets, kSample.iTech);
}

void GalacticLayoutRow(unsigned int uPlanet)
{
    FILE* const pFile = spGalacticLayout;
    if (!pFile)
    {
        return;
    }
    const GalacticSim::LayoutEntry* pEntries = 0;
    const unsigned int uEntries = GalacticSim::GroundLayout(uPlanet, &pEntries);
    Comma(pFile, (int)suLayoutRows++);
    fputs("{\"planet\":", pFile);
    Str(pFile, GalacticSim::PlanetName(uPlanet));
    fprintf(pFile, ",\"sync\":%u,\"entries\":[", GalacticClock::SyncFrame());
    for (unsigned int i = 0; i < uEntries; ++i)
    {
        Comma(pFile, (int)i);
        fprintf(pFile, "{\"object\":%u,\"marker\":%u}", pEntries[i].uObject, pEntries[i].uMarker);
    }
    fputs("]}", pFile);
}

FILE* OpenTemp(const char* pcName)
{
    char acPath[512];
    OutPath(acPath, sizeof(acPath), pcName);
    FILE* const pFile = fopen(acPath, "w+b");
    if (!pFile)
    {
        LOG(LogCore, Error, "UiDump cannot write %s", acPath);
        siExitCode = kExitFailed;
    }
    return pFile;
}

void AppendTemp(FILE*& pTemp, const char* pcKey, const char* pcName)
{
    Key(skGalacticJson, pcKey);
    fputc('[', spGalacticJson);
    char acBuffer[4096];
    size_t uRead;
    fflush(pTemp);
    rewind(pTemp);
    while ((uRead = fread(acBuffer, 1, sizeof(acBuffer), pTemp)) > 0)
    {
        fwrite(acBuffer, 1, uRead, spGalacticJson);
    }
    fputc(']', spGalacticJson);
    if (ferror(pTemp) || ferror(spGalacticJson))
    {
        LOG(LogCore, Error, "UiDump could not copy %s into galactic.json", pcName);
        siExitCode = kExitFailed;
    }
    fclose(pTemp);
    pTemp = 0;
    char acPath[512];
    OutPath(acPath, sizeof(acPath), pcName);
    remove(acPath);
}

void OpenGalacticRecords()
{
    char acPath[512];
    OutPath(acPath, sizeof(acPath), "galactic.json");
    spGalacticJson = fopen(acPath, "wb");
    if (!spGalacticJson)
    {
        LOG(LogCore, Error, "UiDump cannot write %s", acPath);
        return;
    }
    Json& j = skGalacticJson;
    j.pFile = spGalacticJson;
    j.iDepth = 0;
    Begin(j, '{');
    RunHeader(j);
    Key(j, "sim");
    Begin(j, '[');
    spGalacticWidgets = OpenTemp("galactic.widgets.tmp");
    spGalacticHistory = OpenTemp("galactic.history.tmp");
    spGalacticLayout = OpenTemp("galactic.layout.tmp");
    suGalacticDumps = 0;
    suWidgetSnapshots = 0;
    suHistoryRows = 0;
    suLayoutRows = 0;
    sbWidgetsEnded = false;
    GalacticSim::SetObserver(GalacticRecord);
    GalacticHistory::SetObserver(GalacticHistoryRow);
    GalacticSim::SetLayoutObserver(GalacticLayoutRow);
    GalacticRecord("start");
}

void CloseGalacticRecords()
{
    if (!spGalacticJson)
    {
        return;
    }
    GalacticSim::SetObserver(0);
    GalacticHistory::SetObserver(0);
    GalacticSim::SetLayoutObserver(0);
    End(skGalacticJson, ']');
    if (spGalacticHistory)
    {
        AppendTemp(spGalacticHistory, "history", "galactic.history.tmp");
    }
    if (spGalacticLayout)
    {
        AppendTemp(spGalacticLayout, "ground_layout", "galactic.layout.tmp");
    }
    if (spGalacticWidgets)
    {
        if (!sbWidgetsEnded)
        {
            GalacticWidgets("end", -1);
        }
        AppendTemp(spGalacticWidgets, "widgets", "galactic.widgets.tmp");
    }
    End(skGalacticJson, '}');
    fputc('\n', spGalacticJson);
    if (fclose(spGalacticJson) != 0)
    {
        LOG(LogCore, Error, "UiDump could not finish galactic.json");
        siExitCode = kExitFailed;
    }
    spGalacticJson = 0;
}

void Finish()
{
    CloseGalacticRecords();
    if (sbMission && PauseMenu::GetPaused(0))
    {
        PauseMenu::SetPaused(0, false);
    }
    if (sacStateError[0])
    {
        siExitCode = kExitFailed;
    }
    WriteIndex();
    LOG(LogCore, Inform, "UiDump run complete screens=%u exit=%d", suItems, siExitCode);
    seStep = STEP_DONE;
    GameLoop::SetRunExitCode(siExitCode);
    GameLoop::PostRunComplete();
}

void StartMain()
{
    Item& kItem = saItems[suCur];
    suCount = 0;
    sbPopupOpened = false;
    if (seKind == KIND_SHELL || seKind == KIND_OVER_PAUSE)
    {
        const char* pcBase = seKind == KIND_SHELL ? sacBase : kPauseMenu;
        strcpy(sacPopTo, pcBase);
        GuiManager::Instance(0)->PushScreen(kItem.acScreen, -1, 0);
        GuiManager::Instance(0)->HandleEvents();
        seStep = STEP_SETTLE;
        return;
    }
    if (seKind == KIND_PLAY)
    {
        seStep = STEP_WAIT_PLAYER;
        return;
    }
    if (seKind == KIND_IN_PLACE && Same(kItem.acScreen, "ifs_pc_SpawnSelect") &&
        !Same(Current(), kItem.acScreen))
    {
        SpawnDisplay* pDisplay = SpawnDisplay::Instance(0);
        if (pDisplay && pDisplay->IsSelectingTeam())
        {
            pDisplay->AcceptSide(1);
            pDisplay->mMode = SpawnDisplay::eSPAWNDISPLAY;
        }
    }
    if (seKind == KIND_IN_PLACE && Same(kItem.acScreen, "ifs_pc_Spectator") &&
        !Same(Current(), kItem.acScreen))
    {
        SpawnDisplay* pDisplay = SpawnDisplay::Instance(0);
        if (pDisplay && pDisplay->IsSelectingTeam())
        {
            pDisplay->AcceptSide(4);
        }
    }
    seStep = STEP_SETTLE;
}

void StartItem()
{
    Item& kItem = saItems[suCur];
    if (kItem.acStatus[0])
    {
        ++suCur;
        return;
    }
    if (kItem.acPopup[0] && !HookDefined("gUiDump_fnOpenPopup"))
    {
        SetStatus(kItem, "no_popup_recipe", 0);
        ++suCur;
        return;
    }
    if (SkipReason(kItem.acScreen) && !StateUnskips(kItem.acScreen))
    {
        SetStatus(kItem, "skipped", 0);
        kItem.pcReason = SkipReason(kItem.acScreen);
        ++suCur;
        return;
    }
    if (Same(kItem.acScreen, "play"))
    {
        if (!sbMission)
        {
            SetStatus(kItem, "not_in_state", 0);
            ++suCur;
            return;
        }
        seKind = KIND_PLAY;
    }
    else if (!IFScreen::Find(kItem.acScreen))
    {
        SetStatus(kItem, "not_in_state", 0);
        ++suCur;
        return;
    }
    else if (!sbMission && Same(kItem.acScreen, sacBase))
    {
        seKind = KIND_IN_PLACE;
    }
    else if (!sbMission)
    {
        seKind = KIND_SHELL;
    }
    else if (Same(kItem.acScreen, kPauseMenu))
    {
        seKind = KIND_PAUSE;
    }
    else if (Same(kItem.acScreen, "ifs_sideselect1") || Same(kItem.acScreen, "ifs_pc_SpawnSelect") ||
             Same(kItem.acScreen, "ifs_pc_Spectator"))
    {
        seKind = KIND_IN_PLACE;
    }
    else
    {
        seKind = KIND_OVER_PAUSE;
    }

    kItem.pcHookError = 0;
    if (CallHook("gUiDump_fnBefore", kItem.acScreen, kItem.acPopup[0] ? kItem.acPopup : 0, 0) == 0)
    {
        kItem.pcHookError = "gUiDump_fnBefore";
    }
    suCount = 0;
    if (seKind == KIND_PAUSE || seKind == KIND_OVER_PAUSE)
    {
        if (!PauseMenu::GetPaused(0))
        {
            PauseMenu::SetPaused(0, true);
            sbPrepPause = true;
            seStep = STEP_PREP;
            return;
        }
    }
    else if (seKind == KIND_IN_PLACE || seKind == KIND_PLAY)
    {
        if (PauseMenu::GetPaused(0))
        {
            PauseMenu::SetPaused(0, false);
            sbPrepPause = false;
            seStep = STEP_PREP;
            return;
        }
    }
    StartMain();
}

void AfterDump()
{
    Item& kItem = saItems[suCur];
    LOG(LogCore, Inform, "UiDump %s %s", kItem.acName, kItem.acStatus);
    GuiManager* pGui = GuiManager::Instance(0);
    if (kItem.acPopup[0] && pGui->IsPopupOpen())
    {
        pGui->ClosePopup(false);
    }
    if (seKind == KIND_SHELL || seKind == KIND_OVER_PAUSE)
    {
        pGui->PopScreen(sacPopTo);
        pGui->HandleEvents();
        suCount = 0;
        seStep = STEP_WAIT_POP;
        return;
    }
    EndItem();
}

void StateChanged(unsigned int uiState)
{
    char acState[16];
    snprintf(acState, sizeof(acState), "%08x", uiState);
    for (unsigned int i = suCur; i < suItems; ++i)
    {
        if (i == suCur && seStep != STEP_NEXT && seStep != STEP_WAIT_BASE)
        {
            SetStatus(saItems[i], "state_changed", acState);
        }
        else if (!saItems[i].acStatus[0])
        {
            SetStatus(saItems[i], "skipped", "state_changed");
        }
    }
    LOG(LogCore, Error, "UiDump game state changed to %s", acState);
    CloseGalacticRecords();
    WriteIndex();
    seStep = STEP_DONE;
    GameLoop::SetRunExitCode(kExitFailed);
    GameLoop::PostRunComplete();
}

int StepAt(const char* pcScreen, unsigned int uiIndex, char* pcVerb, unsigned int uiVerbCap, char* pcArg,
           unsigned int uiArgCap, double& rdNumber)
{
    lua_State* L = LuaHelper::mState;
    if (!L)
    {
        return 0;
    }
    const int iTop = lua_gettop(L);
    int iResult = 0;
    lua_pushstring(L, "gUiDumpSteps");
    lua_rawget(L, LUA_GLOBALSINDEX);
    if (lua_istable(L, -1))
    {
        lua_pushstring(L, pcScreen);
        lua_rawget(L, -2);
        if (lua_istable(L, -1))
        {
            lua_rawgeti(L, -1, (int)uiIndex);
            if (lua_istable(L, -1))
            {
                iResult = -1;
                lua_rawgeti(L, -1, 1);
                lua_rawgeti(L, -2, 2);
                if (lua_type(L, -2) == LUA_TSTRING)
                {
                    strlcpy(pcVerb, lua_tostring(L, -2), uiVerbCap);
                    pcArg[0] = 0;
                    rdNumber = 0.0;
                    if (lua_type(L, -1) == LUA_TSTRING)
                    {
                        const size_t uiLength = lua_strlen(L, -1);
                        const char* pcValue = lua_tostring(L, -1);
                        if (uiLength < uiArgCap && strlen(pcValue) == uiLength)
                        {
                            strlcpy(pcArg, pcValue, uiArgCap);
                        }
                    }
                    else if (lua_type(L, -1) == LUA_TNUMBER)
                    {
                        rdNumber = lua_tonumber(L, -1);
                    }
                    iResult = 1;
                }
            }
            else if (!lua_isnil(L, -1))
            {
                iResult = -1;
            }
        }
    }
    lua_settop(L, iTop);
    return iResult;
}

bool HasSteps(const char* pcScreen)
{
    char acVerb[16];
    char acArg[64];
    double dNumber = 0.0;
    return StepAt(pcScreen, 1, acVerb, sizeof(acVerb), acArg, sizeof(acArg), dNumber) != 0;
}

void PointAt(int iX, int iY, bool bDown)
{
    UiSystem::DumpPointer(iX, iY, bDown);
    RECT kRc = { 0, 0, 0, 0 };
    if (!hGlobalWnd || !GetClientRect(hGlobalWnd, &kRc))
    {
        return;
    }
    const unsigned int uiCw = (unsigned int)kRc.right;
    const unsigned int uiCh = (unsigned int)kRc.bottom;
    const int iSw = (int)RedInterfaceScreen::GetScreenWidth();
    const int iSh = (int)RedInterfaceScreen::GetScreenHeight();
    int iEx = 0;
    int iEy = 0;
    if (RedRenderer::pcShellPresented())
    {
        DisplayLogic::MapClientToBackBufferRect(iX, iY, DisplayLogic::ShellPresentRect(iSw, iSh, uiCw, uiCh), iSw,
                                                iSh, iEx, iEy);
    }
    else
    {
        DisplayLogic::MapClientToBackBuffer(iX, iY, uiCw, uiCh, iSw, iSh, iEx, iEy);
    }
    iEx = iEx < 0 ? 0 : (iEx > iSw ? iSw : iEx);
    iEy = iEy < 0 ? 0 : (iEy > iSh ? iSh : iEy);
    GuiManager* pGui = GuiManager::Instance(0);
    if (GuiManager::mMouseX != iEx || GuiManager::mMouseY != iEy)
    {
        GuiManager::mMouseX = iEx;
        GuiManager::mMouseY = iEy;
        pGui->CreateInputEvent(GuiManager::eInputCode_Coords, pGui->mJoystickIndex);
    }
}

bool ClassicPointAt(const char* pcPath, int& riX, int& riY)
{
    lua_State* L = LuaHelper::mState;
    if (!L || !pcPath || !pcPath[0])
    {
        return false;
    }
    char acPath[64];
    strlcpy(acPath, pcPath, sizeof(acPath));
    float fAlongX = 0.5f;
    char* pcAt = strchr(acPath, '@');
    if (pcAt)
    {
        *pcAt = 0;
        char* pcEnd = 0;
        fAlongX = (float)strtod(pcAt + 1, &pcEnd);
        if (pcEnd == pcAt + 1 || *pcEnd || !(fAlongX >= 0.0f && fAlongX <= 1.0f))
        {
            return false;
        }
    }
    const int iTop = lua_gettop(L);
    bool bOk = true;
    bool bFirst = true;
    const char* pc = acPath;
    while (bOk && *pc)
    {
        char acPart[64];
        const size_t uiLen = strcspn(pc, ".");
        bOk = uiLen > 0 && uiLen < sizeof(acPart);
        if (!bOk)
        {
            break;
        }
        memcpy(acPart, pc, uiLen);
        acPart[uiLen] = 0;
        pc += uiLen;
        if (*pc == '.')
        {
            ++pc;
            bOk = *pc != 0;
        }
        if (bFirst)
        {
            bOk = bOk && Global(L, acPart);
            bFirst = false;
        }
        else if (Digits(acPart))
        {
            bOk = bOk && Index(L, atoi(acPart));
        }
        else
        {
            bOk = bOk && Field(L, acPart);
        }
    }
    RedInterfaceElement* pElement = bOk ? (RedInterfaceElement*)ElementOf(L, lua_gettop(L)) : 0;
    lua_settop(L, iTop);
    if (!pElement || !RedInterfaceElement::sLuaHandles.Contains(pElement) || !pElement->m_pHotSpot)
    {
        return false;
    }
    float afBox[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!WorldBox(*pElement->m_pHotSpot, afBox))
    {
        return false;
    }
    riX = (int)(afBox[0] + (afBox[2] - afBox[0]) * fAlongX);
    riY = (int)((afBox[1] + afBox[3]) * 0.5f);
    return true;
}

void PointAtScreen(int iEx, int iEy)
{
    const int iSw = (int)RedInterfaceScreen::GetScreenWidth();
    const int iSh = (int)RedInterfaceScreen::GetScreenHeight();
    iEx = iEx < 0 ? 0 : (iEx > iSw ? iSw : iEx);
    iEy = iEy < 0 ? 0 : (iEy > iSh ? iSh : iEy);
    GuiManager* pGui = GuiManager::Instance(0);
    if (GuiManager::mMouseX != iEx || GuiManager::mMouseY != iEy)
    {
        GuiManager::mMouseX = iEx;
        GuiManager::mMouseY = iEy;
        pGui->CreateInputEvent(GuiManager::eInputCode_Coords, pGui->mJoystickIndex);
    }
}

bool sbStepClassic = false;
bool sbStepHeld = false;

bool LuaGlobalSet(const char* pcName)
{
    lua_State* L = LuaHelper::mState;
    if (!L)
    {
        return false;
    }
    lua_getglobal(L, pcName);
    const bool bSet = !lua_isnil(L, -1);
    lua_pop(L, 1);
    return bSet;
}

bool StepTarget(const char* pcId)
{
    sbStepClassic = !UiSystem::DumpPointAt(pcId, siStepX, siStepY);
    return !sbStepClassic || ClassicPointAt(pcId, siStepX, siStepY);
}

void PointStep(bool bDown)
{
    if (sbStepClassic)
    {
        UiSystem::DumpPointer(-1, -1, bDown);
        const bool bWantDown = bDown && sbStepHeld && LuaGlobalSet("gbWantMousedownEvents");
        PointAtScreen(siStepX, siStepY);
        if (bWantDown)
        {
            GuiManager* pGui = GuiManager::Instance(0);
            pGui->CreateInputEvent(GuiManager::eInputCode_Accept, pGui->mJoystickIndex);
        }
        return;
    }
    PointAt(siStepX, siStepY, bDown);
}

int ClassicKey(const char* pcName)
{
    static const struct
    {
        const char* pcName;
        int iKey;
    } kakKeys[] = {
        { "left", -0xCB }, { "right", -0xCD }, { "up", -0xC8 }, { "down", -0xD0 }, { "home", -0xC7 },
        { "end", -0xCF }, { "backspace", 8 }, { "delete", -0xD3 }, { "enter", 13 },
    };
    if (pcName[0] && !pcName[1])
    {
        return (unsigned char)pcName[0];
    }
    for (size_t k = 0; k < sizeof(kakKeys) / sizeof(kakKeys[0]); ++k)
    {
        if (!strcmp(kakKeys[k].pcName, pcName))
        {
            return kakKeys[k].iKey;
        }
    }
    return 0;
}


bool StepFailed(Item& kItem, const char* pcVerb, const char* pcWhy)
{
    snprintf(kItem.acStepError, sizeof(kItem.acStepError), "%u %s: %s", suStepIndex, pcVerb, pcWhy);
    LOG(LogCore, Error, "UiDump %s step %s", kItem.acName, kItem.acStepError);
    siExitCode = kExitFailed;
    sbStepHeld = false;
    PointAt(-1, -1, false);
    return true;
}

bool NextStep()
{
    ++suStepIndex;
    suStepPhase = 0;
    return false;
}

bool RunStep()
{
    Item& kItem = saItems[suCur];
    if (suStepWait)
    {
        --suStepWait;
        return false;
    }
    char acVerb[16];
    char acArg[64];
    double dNumber = 0.0;
    const int iFound = StepAt(kItem.acScreen, suStepIndex, acVerb, sizeof(acVerb), acArg, sizeof(acArg), dNumber);
    if (iFound == 0)
    {
        sbStepHeld = false;
        PointAt(-1, -1, false);
        return true;
    }
    if (iFound < 0)
    {
        return StepFailed(kItem, "?", "a step must be {verb[, argument]}");
    }
    if (strcmp(acVerb, "hover") == 0 || strcmp(acVerb, "click") == 0)
    {
        if (suStepPhase == 0 && !StepTarget(acArg))
        {
            return StepFailed(kItem, acVerb, "no visible element or hotspot with that id");
        }
        const bool bClick = acVerb[0] == 'c';
        PointStep(sbStepHeld || (bClick && suStepPhase == 1));
        if (bClick && suStepPhase == 1 && !UiSystem::OwnsMouse())
        {
            GuiManager* pGui = GuiManager::Instance(0);
            pGui->CreateInputEvent(GuiManager::eInputCode_Accept, pGui->mJoystickIndex);
        }
        if (bClick && suStepPhase < 2)
        {
            ++suStepPhase;
            return false;
        }
        return NextStep();
    }
    if (strcmp(acVerb, "press") == 0)
    {
        if (!StepTarget(acArg))
        {
            return StepFailed(kItem, acVerb, "no visible element or hotspot with that id");
        }
        PointStep(true);
        if (!UiSystem::OwnsMouse())
        {
            GuiManager* pGui = GuiManager::Instance(0);
            pGui->CreateInputEvent(GuiManager::eInputCode_Accept, pGui->mJoystickIndex);
        }
        sbStepHeld = true;
        return NextStep();
    }
    if (strcmp(acVerb, "release") == 0)
    {
        sbStepHeld = false;
        PointStep(false);
        return NextStep();
    }
    if (strcmp(acVerb, "wheel") == 0)
    {
        if (!(dNumber >= -100.0 && dNumber <= 100.0 && dNumber != 0.0))
        {
            return StepFailed(kItem, acVerb, "needs a notch count from -100 to 100, positive scrolls down");
        }
        UiSystem::DumpWheel((float)dNumber);
        if (!UiSystem::OwnsMouse())
        {
            GuiManager* pGui = GuiManager::Instance(0);
            const int iCode = dNumber > 0.0 ? GuiManager::eInputCode_GeneralDown : GuiManager::eInputCode_GeneralUp;
            for (int i = (int)fabs(dNumber); i > 0; --i)
            {
                pGui->CreateInputEvent(iCode, pGui->mJoystickIndex);
            }
        }
        return NextStep();
    }
    if (strcmp(acVerb, "key") == 0)
    {
        const bool bClassic = !UiSystem::WantsKeys();
        const int iClassicKey = ClassicKey(acArg);
        if (!UiSystem::DumpKey(acArg) || !iClassicKey)
        {
            return StepFailed(kItem, acVerb, "needs left, right, up, down, home, end, backspace, delete, a-z or 0-9");
        }
        if (bClassic)
        {
            GuiManager* pGui = GuiManager::Instance(0);
            pGui->CreateKeyInputEvent(pGui->mJoystickIndex, iClassicKey);
        }
        return NextStep();
    }
    if (strcmp(acVerb, "text") == 0)
    {
        bool bValid = acArg[0] != 0;
        for (const unsigned char* pc = (const unsigned char*)acArg; *pc; ++pc)
        {
            bValid = bValid && *pc >= 32 && *pc != 127 && *pc != 255;
        }
        if (!bValid)
        {
            return StepFailed(kItem, acVerb, "needs 1 to 63 bytes, each 32 to 126 or 128 to 254");
        }
        const bool bClassic = !UiSystem::WantsKeys();
        UiSystem::DumpText(acArg);
        if (bClassic)
        {
            GuiManager* pGui = GuiManager::Instance(0);
            for (const unsigned char* pc = (const unsigned char*)acArg; *pc; ++pc)
            {
                pGui->CreateKeyInputEvent(pGui->mJoystickIndex, *pc);
            }
        }
        return NextStep();
    }
    if (strcmp(acVerb, "leave") == 0)
    {
        sbStepHeld = false;
        PointAt(-1, -1, false);
        return NextStep();
    }
    if (strcmp(acVerb, "wait") == 0)
    {
        if (!(dNumber >= 1.0 && dNumber <= (double)kReadyCap))
        {
            return StepFailed(kItem, acVerb, "needs a frame count from 1 to 9000");
        }
        suStepWait = (unsigned int)dNumber - 1;
        return NextStep();
    }
    if (strcmp(acVerb, "shot") == 0)
    {
        if (!UiDumpNameOk(acArg, strlen(acArg)))
        {
            return StepFailed(kItem, acVerb, "needs a name of 1 to 63 characters of [A-Za-z0-9_]");
        }
        if (suStepPhase == 0)
        {
            RedGetBackendD3D11().RequestChainImage();
            suStepPhase = 1;
            return false;
        }
        Item kShot = kItem;
        snprintf(kShot.acName, sizeof(kShot.acName), "%s.%s", kItem.acName, acArg);
        Dump(kShot);
        LOG(LogCore, Inform, "UiDump %s %s", kShot.acName, kShot.acStatus);
        if (!WriteFrame(kShot.acName, true))
        {
            return StepFailed(kItem, acVerb, "the presented frame could not be read");
        }
        return NextStep();
    }
    return StepFailed(kItem, acVerb, "unknown step, use hover, click, press, release, wheel, key, text, leave, wait or shot");
}

bool NeedsRebase()
{
    return !sbMission && suCur < suItems && SkipReason(sacBase) &&
           !(Same(saItems[suCur].acScreen, sacBase) && StateUnskips(sacBase));
}

void WaitRebase(const char* pcCur)
{
    if (++suRebaseCount >= kReadyCap)
    {
        LOG(LogCore, Error, "UiDump base %s did not leave after %u updates", sacBase, kReadyCap);
        for (unsigned int i = suCur; i < suItems; ++i)
        {
            if (!saItems[i].acStatus[0])
            {
                SetStatus(saItems[i], "skipped", "base_lost");
            }
        }
        siExitCode = kExitFailed;
        sbRebase = false;
        Finish();
        return;
    }
    if (!Quiet() || SkipReason(pcCur) || strcmp(pcCur, sacLast) != 0)
    {
        strlcpy(sacLast, pcCur, sizeof(sacLast));
        suCount = 0;
        return;
    }
    if (++suCount >= kBaseStable)
    {
        strlcpy(sacBase, pcCur, sizeof(sacBase));
        LOG(LogCore, Inform, "UiDump base %s", sacBase);
        sbRebase = false;
        seStep = STEP_NEXT;
    }
}

const unsigned int kMaxGalacticSteps = 256;

struct GalacticStep
{
    char acVerb[16];
    char acArg[64];
};

GalacticStep sakGalacticSteps[kMaxGalacticSteps];
unsigned int suGalacticSteps;
unsigned int suGalacticFrame;
unsigned int suGalacticTarget;
int siGalacticKey = -1;
bool sbGalacticFocusBack;
bool sbGalacticHandoff;

bool GalacticRun()
{
    return strcmp(gUiDumpList, "galactic") == 0;
}

bool Blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

bool ParseGalacticLines(const char* pcBuf, unsigned int uSize)
{
    suGalacticSteps = 0;
    bool bOk = pcBuf != 0 && uSize <= kStateCap;
    unsigned int uLine = 0;
    const char* pc = pcBuf;
    const char* const pcEnd = bOk ? pcBuf + uSize : pcBuf;
    while (bOk && pc < pcEnd)
    {
        ++uLine;
        const char* pcFrom = pc;
        while (pc < pcEnd && *pc != '\n')
        {
            ++pc;
        }
        const char* pcTo = pc;
        if (pc < pcEnd)
        {
            ++pc;
        }
        while (pcFrom < pcTo && Blank(*pcFrom))
        {
            ++pcFrom;
        }
        while (pcTo > pcFrom && Blank(pcTo[-1]))
        {
            --pcTo;
        }
        if (pcFrom == pcTo || (pcTo - pcFrom >= 2 && pcFrom[0] == '-' && pcFrom[1] == '-'))
        {
            continue;
        }
        const char* pcVerbEnd = pcFrom;
        while (pcVerbEnd < pcTo && !Blank(*pcVerbEnd))
        {
            ++pcVerbEnd;
        }
        const char* pcArg = pcVerbEnd;
        while (pcArg < pcTo && Blank(*pcArg))
        {
            ++pcArg;
        }
        const size_t uVerb = (size_t)(pcVerbEnd - pcFrom);
        const size_t uArg = (size_t)(pcTo - pcArg);
        bOk = suGalacticSteps < kMaxGalacticSteps && uVerb < sizeof(sakGalacticSteps[0].acVerb) &&
              uArg < sizeof(sakGalacticSteps[0].acArg) && memchr(pcFrom, 0, (size_t)(pcTo - pcFrom)) == 0;
        if (bOk)
        {
            GalacticStep& kStep = sakGalacticSteps[suGalacticSteps];
            memcpy(kStep.acVerb, pcFrom, uVerb);
            kStep.acVerb[uVerb] = 0;
            memcpy(kStep.acArg, pcArg, uArg);
            kStep.acArg[uArg] = 0;
            ++suGalacticSteps;
        }
    }
    if (!bOk)
    {
        snprintf(sacStateError, sizeof(sacStateError),
                 "line %u: a galactic step is <verb> [argument] under 16 and 64 bytes, at most %u steps", uLine,
                 kMaxGalacticSteps);
        LOG(LogCore, Error, "UiDump galactic steps refused: %s", sacStateError);
    }
    return bOk;
}

bool ParseGalacticSteps()
{
    char* const pcBuf = gUiDumpStateBuf;
    const unsigned int uSize = gUiDumpStateSize;
    gUiDumpStateBuf = 0;
    gUiDumpStateSize = 0;
    const bool bOk = ParseGalacticLines(pcBuf, uSize);
    if (pcBuf)
    {
        VirtualFree(pcBuf, 0, MEM_RELEASE);
    }
    return bOk;
}

int GalacticKey(const char* pcName)
{
    static const struct
    {
        const char* pcName;
        int iKey;
    } kakKeys[] = {
        { "escape", DIK_ESCAPE }, { "enter", DIK_RETURN }, { "space", DIK_SPACE }, { "tab", DIK_TAB },
        { "left", DIK_LEFT },     { "right", DIK_RIGHT },  { "up", DIK_UP },       { "down", DIK_DOWN },
        { "home", DIK_HOME },     { "end", DIK_END },      { "pageup", DIK_PRIOR }, { "pagedown", DIK_NEXT },
    };
    for (size_t k = 0; k < sizeof(kakKeys) / sizeof(kakKeys[0]); ++k)
    {
        if (!strcmp(kakKeys[k].pcName, pcName))
        {
            return kakKeys[k].iKey;
        }
    }
    static const struct
    {
        const char* pcRow;
        int iFirst;
    } kakRows[] = {
        { "1234567890", DIK_1 }, { "qwertyuiop", DIK_Q }, { "asdfghjkl", DIK_A }, { "zxcvbnm", DIK_Z },
    };
    const char* const pcAt = pcName[0] && !pcName[1] ? pcName : 0;
    for (size_t r = 0; pcAt && r < sizeof(kakRows) / sizeof(kakRows[0]); ++r)
    {
        const char* const pcFound = strchr(kakRows[r].pcRow, *pcAt);
        if (pcFound)
        {
            return kakRows[r].iFirst + (int)(pcFound - kakRows[r].pcRow);
        }
    }
    return -1;
}

bool ParsePoint(const char* pcArg, int& riX, int& riY)
{
    char cExtra = 0;
    return sscanf(pcArg, "%d %d %c", &riX, &riY, &cExtra) == 2 && riX >= 0 && riY >= 0 && riX <= 16384 &&
           riY <= 16384;
}

bool DragPoint(const char* pcArg, bool bTo, float afOut[2])
{
    char acKind[16] = {};
    char acName[64] = {};
    unsigned int uIndex = 0;
    char cExtra = 0;
    const int iRead = sscanf(pcArg, "%15[a-z]:%63[^: ]:%u%c", acKind, acName, &uIndex, &cExtra);
    if (strcmp(acKind, "pad") == 0 && iRead == 2)
    {
        char* pcEnd = 0;
        const unsigned long uPad = strtoul(acName, &pcEnd, 10);
        if (acName[0] < '0' || acName[0] > '9' || *pcEnd || uPad >= 100)
        {
            return false;
        }
        _snprintf(acName, sizeof(acName), "Pad_%02lu", uPad);
        acName[sizeof(acName) - 1] = 0;
        strcpy(acKind, "widget");
    }
    if ((strcmp(acKind, "widget") == 0 || strcmp(acKind, "cell") == 0) && iRead == 2)
    {
        const int iWidget = FocUi::Find(acName);
        if (iWidget < 0 || !FocUi::At((unsigned int)iWidget).bVisible ||
            (acKind[0] == 'c' && FocUiFleet::CellFleet(iWidget) < 0 && !bTo))
        {
            return false;
        }
        const int* const aiRect = FocUi::At((unsigned int)iWidget).aiRect;
        if (aiRect[2] <= 0 || aiRect[3] <= 0)
        {
            return false;
        }
        afOut[0] = (float)(aiRect[0] + aiRect[2] / 2);
        afOut[1] = (float)(aiRect[1] + aiRect[3] / 2);
        return true;
    }
    unsigned int uPlanet = 0;
    while (uPlanet < GalacticSim::Planets() &&
           _stricmp(FocDatabase::Name(GalacticSim::Planet(uPlanet).uType), acName) != 0)
    {
        ++uPlanet;
    }
    if (uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    if (strcmp(acKind, "planet") == 0 && iRead == 2)
    {
        return GalacticMarkers::ScreenPoint(GalacticScene::ViewProjection(), GalacticSim::Start().akPlanets[uPlanet].afPos,
                                            RedRenderer::m_d3dpp.BackBufferWidth,
                                            RedRenderer::m_d3dpp.BackBufferHeight, afOut);
    }
    GalacticFleetView::SpotKind eKind = GalacticFleetView::kSpotNone;
    if (strcmp(acKind, "stack") == 0 && iRead == 3)
    {
        eKind = GalacticFleetView::kSpotStack;
    }
    else if (bTo && strcmp(acKind, "slot") == 0 && iRead == 3)
    {
        eKind = GalacticFleetView::kSpotSlot;
    }
    else if (strcmp(acKind, "surface") == 0 && iRead == 2)
    {
        eKind = GalacticFleetView::kSpotSurface;
    }
    else if (bTo && strcmp(acKind, "spot") == 0 && iRead == 3)
    {
        eKind = GalacticFleetView::kSpotSpecial;
    }
    GalacticFleetView::Spot kSpot;
    if (eKind == GalacticFleetView::kSpotNone || !GalacticFleetView::FindSpot(eKind, uPlanet, uIndex, &kSpot))
    {
        return false;
    }
    afOut[0] = kSpot.afRect[0] + kSpot.afRect[2] * 0.5f;
    afOut[1] = kSpot.afRect[1] + kSpot.afRect[3] * 0.5f;
    return true;
}

void GalacticFailed(const char* pcVerb, const char* pcWhy)
{
    Item& kItem = saItems[suCur];
    snprintf(kItem.acStepError, sizeof(kItem.acStepError), "%u %s: %s", suStepIndex, pcVerb, pcWhy);
    LOG(LogCore, Error, "UiDump galactic step %s", kItem.acStepError);
    SetStatus(kItem, "step_error", kItem.acStepError);
    siExitCode = kExitFailed;
    RedInputManager::ClearSynthetic();
    sbDragAbort = false;
    sbDragCtrl = false;
    sbDragHold = false;
    sbDragHeld = false;
    Finish();
}

bool PressLanded(const char* pcVerb, bool bRight, unsigned int uHits, int iHit, bool bHandled, int iWant,
                 const char* pcHit)
{
    if (uHits == suPressHits)
    {
        GalacticFailed(pcVerb, "the click did not reach the command bar");
        return false;
    }
    if (iHit != iWant)
    {
        char acWhy[128];
        snprintf(acWhy, sizeof(acWhy), "the click landed on %s", pcHit);
        GalacticFailed(pcVerb, acWhy);
        return false;
    }
    if (!bHandled && !bRight)
    {
        GalacticFailed(pcVerb, "the widget is disabled or has no handler");
        return false;
    }
    return true;
}

bool GalacticNext(const char* pcVerb)
{
    float afTarget[3];
    float fPitch;
    float fPullback;
    GalacticCamera::GetPose(afTarget, &fPitch, &fPullback);
    LOG(LogCore, Inform,
        "galactic step %u %s: frame %u state %08x camera %.1f %.1f %.1f pitch %.1f pullback %.1f selected %d",
        suStepIndex, pcVerb, suGalacticFrame, GameState::GetState(), afTarget[0], afTarget[1], afTarget[2], fPitch,
        fPullback, GalacticScene::GetSelected());
    return NextStep();
}

bool RunGalacticStep()
{
    if (siGalacticKey >= 0)
    {
        RedInputManager::SetSyntheticKey((unsigned char)siGalacticKey, false);
        siGalacticKey = -1;
    }
    if (sbGalacticFocusBack)
    {
        sbGalacticFocusBack = false;
        SendMessageA(hGlobalWnd, WM_ACTIVATEAPP, TRUE, 0);
    }
    if (suStepWait)
    {
        --suStepWait;
        return false;
    }
    if (suStepIndex > suGalacticSteps)
    {
        GalacticClock::SetDriverHold(true);
        return true;
    }
    const GalacticStep& kStep = sakGalacticSteps[suStepIndex - 1];
    const char* const pcVerb = kStep.acVerb;
    const char* const pcArg = kStep.acArg;
    char cExtra = 0;
    int iValue = 0;
    int iX = 0;
    int iY = 0;
    if (strcmp(pcVerb, "frames") == 0)
    {
        if (!GalacticSim::Running())
        {
            GalacticClock::SetDriverHold(true);
            GalacticFailed(pcVerb, "the galactic sim is not running");
            return false;
        }
        if (suStepPhase == 0)
        {
            if (sscanf(pcArg, "%d %c", &iValue, &cExtra) != 1 || iValue < 1 || iValue > 1000000)
            {
                GalacticFailed(pcVerb, "needs a sync frame count from 1 to 1000000");
                return false;
            }
            suGalacticTarget = GalacticClock::SyncFrame() + (unsigned int)iValue;
            ++suStepPhase;
            GalacticClock::SetDriverHold(false);
            return false;
        }
        if (GalacticClock::SyncFrame() < suGalacticTarget)
        {
            return false;
        }
        GalacticClock::SetDriverHold(true);
        return GalacticNext(pcVerb);
    }
    GalacticClock::SetDriverHold(true);
    if (strcmp(pcVerb, "dump") == 0)
    {
        if (pcArg[0])
        {
            GalacticFailed(pcVerb, "takes no argument");
            return false;
        }
        if (!spGalacticJson)
        {
            GalacticFailed(pcVerb, "galactic.json is not open");
            return false;
        }
        GalacticRecord("dump");
        char acFrame[16];
        snprintf(acFrame, sizeof(acFrame), "dump%u", suGalacticDumps);
        GalacticWidgets("dump", (int)suGalacticDumps);
        ++suGalacticDumps;
        WriteFrame(acFrame, false);
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "wait") == 0)
    {
        if (sscanf(pcArg, "%d %c", &iValue, &cExtra) != 1 || iValue < 1 || iValue > (int)kReadyCap)
        {
            GalacticFailed(pcVerb, "needs a frame count from 1 to 9000");
            return false;
        }
        suStepWait = (unsigned int)iValue - 1;
        GalacticClock::SetDriverHold(false);
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "key") == 0)
    {
        const int iKey = GalacticKey(pcArg);
        if (iKey < 0)
        {
            GalacticFailed(pcVerb,
                           "needs escape, enter, space, tab, an arrow, home, end, pageup, pagedown, a-z or 0-9");
            return false;
        }
        RedInputManager::SetSyntheticKey((unsigned char)iKey, true);
        siGalacticKey = iKey;
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "wheel") == 0)
    {
        if (sscanf(pcArg, "%d %c", &iValue, &cExtra) != 1 || iValue < -100 || iValue > 100 || iValue == 0)
        {
            GalacticFailed(pcVerb, "needs a notch count from -100 to 100, positive scrolls down");
            return false;
        }
        RedInputManager::AddSyntheticWheel(-iValue * WHEEL_DELTA);
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "resize") == 0)
    {
        if (sscanf(pcArg, "%d %d %c", &iX, &iY, &cExtra) != 2 || iX < 320 || iY < 240 || iX > 8192 || iY > 8192)
        {
            GalacticFailed(pcVerb, "needs a client width and height from 320 240 to 8192 8192");
            return false;
        }
        RedRenderer::pcResizeWindowClient((unsigned int)iX, (unsigned int)iY);
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "stack") == 0)
    {
        char acPlanet[40];
        unsigned int uIcon = 0;
        char acName[64];
        if (sscanf(pcArg, "%39s %u %c", acPlanet, &uIcon, &cExtra) != 2 || uIcon > 2)
        {
            GalacticFailed(pcVerb, "needs <planet> <icon 0 to 2>");
            return false;
        }
        snprintf(acName, sizeof(acName), "stack_%s_%u", acPlanet, uIcon);
        const int iWidget = FocUi::Find(acName);
        if (iWidget < 0)
        {
            GalacticFailed(pcVerb, "no such stack widget");
            return false;
        }
        const FocUi::Widget& kWidget = FocUi::At((unsigned int)iWidget);
        RedMouse* const pMouse = RedInputManager::GetMouse(0);
        if (!pMouse)
        {
            GalacticFailed(pcVerb, "no mouse device");
            return false;
        }
        if (suStepPhase == 0)
        {
            if (!kWidget.bVisible || kWidget.aiRect[2] <= 0 || kWidget.aiRect[3] <= 0)
            {
                GalacticFailed(pcVerb, "the stack is hidden");
                return false;
            }
            pMouse->SetCursorPos(kWidget.aiRect[0] + kWidget.aiRect[2] / 2, kWidget.aiRect[1] + kWidget.aiRect[3] / 2);
            RedInputManager::SetSyntheticButton(0, true);
            ++suStepPhase;
            return false;
        }
        RedInputManager::SetSyntheticButton(0, false);
        if (!kWidget.bSelected)
        {
            GalacticFailed(pcVerb, "the click did not select the stack");
            return false;
        }
        LOG(LogCore, Inform, "UiDump galactic stack %s selected fleetSerial %d (fleets %s)", acName, kWidget.iFleetSerial,
            kWidget.acFleets);
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "point") == 0 || strcmp(pcVerb, "click") == 0 || strcmp(pcVerb, "press") == 0 ||
        strcmp(pcVerb, "cancel") == 0 || strcmp(pcVerb, "rclick") == 0)
    {
        const bool bRight = pcVerb[0] == 'r';
        const bool bCancel = pcVerb[1] == 'a' || bRight;
        const unsigned int uButton = bCancel ? 1 : 0;
        if (suStepPhase == 0 && (pcVerb[1] == 'r' || bCancel))
        {
            const int iWidget = FocUi::Find(pcArg);
            if (iWidget < 0 || (bCancel && !bRight && _strnicmp(pcArg, "queue", 5) != 0))
            {
                GalacticFailed(pcVerb, bCancel && !bRight ? "needs the name of a queue strip, queue00 to queue09"
                                                          : "needs the name of a command bar widget");
                return false;
            }
            if (!FocUi::At((unsigned int)iWidget).bVisible)
            {
                GalacticFailed(pcVerb, "the widget is hidden");
                return false;
            }
            const int* const aiRect = FocUi::At((unsigned int)iWidget).aiRect;
            if (aiRect[2] <= 0 || aiRect[3] <= 0)
            {
                GalacticFailed(pcVerb, "the widget has no area to click");
                return false;
            }
            iX = aiRect[0] + aiRect[2] / 2;
            iY = aiRect[1] + aiRect[3] / 2;
            suPressHits = FocUi::Hits();
        }
        else if (suStepPhase == 0 && !ParsePoint(pcArg, iX, iY))
        {
            GalacticFailed(pcVerb, "needs <x> <y> back buffer pixels from 0 to 16384");
            return false;
        }
        if (suStepPhase == 1 && (pcVerb[1] == 'r' || bCancel))
        {
            bool bHandled = false;
            const int iHit = FocUi::LastHit(&bHandled);
            if (!PressLanded(pcVerb, bRight, FocUi::Hits(), iHit, bHandled, FocUi::Find(pcArg),
                             iHit >= 0 ? FocUi::At((unsigned int)iHit).acName : "the map"))
            {
                return false;
            }
        }
        const bool bClick = pcVerb[0] != 'p' || pcVerb[1] == 'r';
        RedMouse* const pMouse = RedInputManager::GetMouse(0);
        if (!pMouse)
        {
            GalacticFailed(pcVerb, "no mouse device");
            return false;
        }
        const bool bHeldPoint = !bClick && sbDragHeld;
        if (suStepPhase == 0)
        {
            pMouse->SetCursorPos(iX, iY);
            if (!bHeldPoint)
            {
                RedInputManager::SetSyntheticButton(uButton, bClick);
            }
            if (bClick)
            {
                ++suStepPhase;
                return false;
            }
        }
        if (!bHeldPoint)
        {
            RedInputManager::SetSyntheticButton(uButton, false);
        }
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "drag") == 0)
    {
        RedMouse* const pMouse = RedInputManager::GetMouse(0);
        if (!pMouse)
        {
            GalacticFailed(pcVerb, "no mouse device");
            return false;
        }
        if (strncmp(pcArg, "release", 7) == 0 && (pcArg[7] == 0 || pcArg[7] == ' '))
        {
            if (!sbDragHeld)
            {
                GalacticFailed(pcVerb, "release needs a held drag");
                return false;
            }
            const char* pcEnd = pcArg + 7;
            while (*pcEnd == ' ')
            {
                ++pcEnd;
            }
            if (suStepPhase == 0 && *pcEnd)
            {
                float afEnd[2];
                if (!DragPoint(pcEnd, true, afEnd))
                {
                    GalacticFailed(pcVerb, "the release end is unknown or hidden");
                    return false;
                }
                pMouse->SetCursorPos((int)afEnd[0], (int)afEnd[1]);
                ++suStepPhase;
                return false;
            }
            if (suStepPhase == 0 || (suStepPhase == 1 && *pcEnd))
            {
                RedInputManager::SetSyntheticButton(0, false);
                ++suStepPhase;
                return false;
            }
            sbDragHeld = false;
            if (sbDragCtrl)
            {
                RedInputManager::SetSyntheticKey(DIK_LCONTROL, false);
                sbDragCtrl = false;
            }
            return GalacticNext(pcVerb);
        }
        if (suStepPhase == 0)
        {
            char acFrom[96] = {};
            char acTo[96] = {};
            char acOpt[2][8] = {};
            const int iRead = sscanf(pcArg, "%95s %95s %7s %7s %c", acFrom, acTo, acOpt[0], acOpt[1], &cExtra);
            bool bCtrl = false;
            bool bHold = false;
            bool bBad = iRead < 2 || iRead > 4 || sbDragHeld;
            for (int i = 0; !bBad && i < iRead - 2; ++i)
            {
                bool& bOpt = strcmp(acOpt[i], "ctrl") == 0 ? bCtrl : bHold;
                bBad = bOpt || (strcmp(acOpt[i], "ctrl") != 0 && strcmp(acOpt[i], "hold") != 0);
                bOpt = true;
            }
            if (bBad)
            {
                GalacticFailed(pcVerb, "needs <from> <to> [ctrl] [hold] or release: widget:<name>, "
                                       "cell:<name>, stack:<planet>:<icon>, surface:<planet>, planet:<name>, and for <to> also "
                                       "slot:<planet>:<n> or spot:<planet>:<code>; a held drag must be released first");
                return false;
            }
            char acPlanet[96] = {};
            char acName[64] = {};
            const char* const pcAt = strncmp(acTo, "slot:", 5) == 0      ? acTo + 5
                                     : strncmp(acTo, "surface:", 8) == 0 ? acTo + 8
                                     : strncmp(acTo, "spot:", 5) == 0    ? acTo + 5
                                                                         : 0;
            if (pcAt && sscanf(pcAt, "%63[^: ]", acName) == 1)
            {
                _snprintf(acPlanet, sizeof(acPlanet), "planet:%s", acName);
            }
            if (!DragPoint(acFrom, false, safDrag) ||
                (!DragPoint(acTo, true, safDrag + 2) && !(acPlanet[0] && DragPoint(acPlanet, false, safDrag + 2))))
            {
                GalacticFailed(pcVerb, "an end is unknown or hidden");
                return false;
            }
            strcpy(sacDragTo, acTo);
            sbDragHold = bHold;
            sbDragCtrl = bCtrl;
            if (sbDragCtrl)
            {
                RedInputManager::SetSyntheticKey(DIK_LCONTROL, true);
            }
            pMouse->SetCursorPos((int)safDrag[0], (int)safDrag[1]);
            RedInputManager::SetSyntheticButton(0, true);
            ++suStepPhase;
            return false;
        }
        float afTo[2];
        const bool bTo = suStepPhase == 1 && DragPoint(sacDragTo, true, afTo);
        if (bTo)
        {
            safDrag[2] = afTo[0];
            safDrag[3] = afTo[1];
        }
        const float fDx = safDrag[2] - safDrag[0];
        const float fDy = safDrag[3] - safDrag[1];
        const float fLength = sqrtf(fDx * fDx + fDy * fDy);
        if (fLength > 0.0f)
        {
            const float fStep = fLength < 16.0f ? 1.0f : 16.0f / fLength;
            safDrag[0] += fDx * fStep;
            safDrag[1] += fDy * fStep;
            pMouse->SetCursorPos((int)safDrag[0], (int)safDrag[1]);
            return false;
        }
        if (suStepPhase == 1 && !bTo)
        {
            RedInputManager::SetSyntheticButton(1, true);
            sbDragAbort = true;
            ++suStepPhase;
            return false;
        }
        if (sbDragAbort)
        {
            GalacticFailed(pcVerb, "the target did not appear during the drag");
            return false;
        }
        if (suStepPhase == 1 && sbDragHold)
        {
            sbDragHeld = true;
            return GalacticNext(pcVerb);
        }
        if (suStepPhase == 1)
        {
            RedInputManager::SetSyntheticButton(0, false);
            ++suStepPhase;
            return false;
        }
        if (sbDragCtrl)
        {
            RedInputManager::SetSyntheticKey(DIK_LCONTROL, false);
            sbDragCtrl = false;
        }
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "focuslost") == 0)
    {
        RedInputManager::ClearSynthetic();
        siGalacticKey = -1;
        SendMessageA(hGlobalWnd, WM_ACTIVATEAPP, FALSE, 0);
        sbGalacticFocusBack = true;
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "reset") == 0)
    {
        RedRenderer::pcRequestReset();
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "select") == 0)
    {
        for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
        {
            if (_stricmp(FocDatabase::Name(GalacticSim::Planet(i).uType), pcArg) == 0)
            {
                if (GalacticScene::SetSelected((int)i))
                {
                    return GalacticNext(pcVerb);
                }
                GalacticFailed(pcVerb, "the planet is not discovered");
                return false;
            }
        }
        GalacticFailed(pcVerb, "needs the XML name of a campaign planet");
        return false;
    }
    if (strcmp(pcVerb, "slice") == 0)
    {
        char acHero[64];
        char acPlanet[64];
        if (sscanf(pcArg, "%63s %63s %c", acHero, acPlanet, &cExtra) != 2)
        {
            GalacticFailed(pcVerb, "needs the XML names of a slicing hero type and a campaign planet");
            return false;
        }
        if (!GalacticSim::Running() || !FocUiSlice::OpenType(acHero, acPlanet))
        {
            GalacticFailed(pcVerb, "the slice panel did not open for that hero and planet");
            return false;
        }
        return GalacticNext(pcVerb);
    }
    if (strcmp(pcVerb, "build") == 0 || strcmp(pcVerb, "unbuild") == 0)
    {
        const int iPlanet = GalacticScene::GetSelected();
        if (!GalacticSim::Running() || iPlanet < 0 || (unsigned int)iPlanet >= GalacticSim::Planets())
        {
            GalacticFailed(pcVerb, "needs a running sim and a selected planet");
            return false;
        }
        GalacticSim::Command kCommand = {};
        kCommand.aiArg[0] = iPlanet;
        kCommand.aiArg[3] = GalacticSim::Local();
        if (pcVerb[0] == 'b')
        {
            const FocDatabase::Object uType = FocDatabase::Find(FocDatabase::GameObjects, pcArg);
            GalacticProduction::Domain eDomain = GalacticProduction::kSpace;
            if (uType == FocDatabase::kNone || !GalacticProduction::TypeDomain(uType, &eDomain))
            {
                GalacticFailed(pcVerb, "needs the XML name of a type built in space or on the ground");
                return false;
            }
            kCommand.uKind = GalacticSim::kCmdBuy;
            kCommand.aiArg[1] = (int)eDomain;
            snprintf(kCommand.acName, sizeof(kCommand.acName), "%s", FocDatabase::Name(uType));
        }
        else
        {
            char acDomain[16];
            if (sscanf(pcArg, "%15s %d %c", acDomain, &iValue, &cExtra) != 2 || iValue < 0 ||
                (strcmp(acDomain, "space") != 0 && strcmp(acDomain, "ground") != 0))
            {
                GalacticFailed(pcVerb, "needs space or ground and an entry index of 0 or more");
                return false;
            }
            const GalacticProduction::Domain eDomain =
                acDomain[0] == 's' ? GalacticProduction::kSpace : GalacticProduction::kGround;
            unsigned int uCount = 0;
            const GalacticProduction::Entry* const pQueue =
                GalacticProduction::Queue((unsigned int)iPlanet, eDomain, &uCount);
            kCommand.uKind = GalacticSim::kCmdCancel;
            kCommand.aiArg[1] = (int)eDomain;
            kCommand.aiArg[2] = iValue;
            snprintf(kCommand.acName, sizeof(kCommand.acName), "%s",
                     (unsigned int)iValue < uCount ? FocDatabase::Name(pQueue[iValue].uType) : "");
        }
        if (!GalacticSim::Push(kCommand))
        {
            GalacticFailed(pcVerb, "the command queue refused it");
            return false;
        }
        return GalacticNext(pcVerb);
    }
    GalacticFailed(pcVerb, "unknown step, use frames, dump, select, build, unbuild, slice, key, wheel, point, "
                           "click, press, cancel, stack, drag, focuslost, reset or wait");
    return false;
}

}

void Tick(bool bMission)
{
    if (seStep == STEP_DONE)
    {
        return;
    }
    if (sbGalacticHandoff && !bMission && GameState::GetState() == suStartState && suGalacticFrame == 0)
    {
        return;
    }
    if (GalacticRun() || sbGalacticHandoff)
    {
        const bool bLastPress = seStep == STEP_STEPS && suStepIndex == suGalacticSteps && suStepPhase == 1 &&
                                strcmp(sakGalacticSteps[suStepIndex - 1].acVerb, "press") == 0;
        if (seStep == STEP_STEPS && (suStepIndex > suGalacticSteps || bLastPress) && !bMission)
        {
            if (bLastPress && (!sbEndPress || !PressLanded("press", false, suEndHits, siEndHit, sbEndHandled,
                                                           siEndWant, sacEndHit)))
            {
                if (!sbEndPress)
                {
                    GalacticFailed("press", "the galactic state ended before its widgets were read");
                }
                return;
            }
            LOG(LogCore, Inform, "UiDump galactic returned to state %08x%s", GameState::GetState(),
                bLastPress ? " on the last press" : "");
            SetStatus(saItems[suCur], "ok", 0);
            Finish();
            return;
        }
        StateChanged(GameState::GetState());
        return;
    }
    if (seStep == STEP_START)
    {
        suStartState = GameState::GetState();
        sbMission = bMission;
        ParseList();
        sacLast[0] = 0;
        suCount = 0;
        seStep = STEP_WAIT_BASE;
        LOG(LogCore, Inform, "UiDump start state=%s items=%u", bMission ? "mission" : "shell",
            suItems);
        return;
    }
    if (GameState::GetState() != suStartState || bMission != sbMission)
    {
        StateChanged(GameState::GetState());
        return;
    }

    const char* pcCur = Current();
    switch (seStep)
    {
    case STEP_WAIT_BASE:
        if (sbRebase)
        {
            WaitRebase(pcCur);
            return;
        }
        if (!Quiet() || strcmp(pcCur, sacLast) != 0)
        {
            strlcpy(sacLast, pcCur, sizeof(sacLast));
            suCount = 0;
            return;
        }
        if (sbStateRan && !Ready())
        {
            suCount = 0;
            return;
        }
        if (++suCount >= kBaseStable)
        {
            if (!sbStateRan)
            {
                RunState();
                if (gUiDumpState[0])
                {
                    sacLast[0] = 0;
                    suCount = 0;
                    return;
                }
            }
            strlcpy(sacBase, pcCur, sizeof(sacBase));
            LOG(LogCore, Inform, "UiDump base %s", sacBase[0] ? sacBase : "-");
            suCur = 0;
            seStep = STEP_NEXT;
        }
        return;
    case STEP_NEXT:
        while (seStep == STEP_NEXT && suCur < suItems)
        {
            if (NeedsRebase())
            {
                LOG(LogCore, Inform, "UiDump base %s is a startup screen, waiting for the next base", sacBase);
                sbRebase = true;
                suRebaseCount = 0;
                suCount = 0;
                sacLast[0] = 0;
                seStep = STEP_WAIT_BASE;
                return;
            }
            const unsigned int uiBefore = suCur;
            StartItem();
            if (suCur != uiBefore)
            {
                LOG(LogCore, Inform, "UiDump %s %s", saItems[uiBefore].acName,
                    saItems[uiBefore].acStatus);
            }
        }
        if (seStep == STEP_NEXT && suCur >= suItems)
        {
            Finish();
        }
        return;
    case STEP_PREP:
    {
        const bool bOnPause = Same(pcCur, kPauseMenu);
        if (Quiet() && bOnPause == sbPrepPause)
        {
            StartMain();
            return;
        }
        if (++suCount >= kPopCap)
        {
            SetStatus(saItems[suCur], sbPrepPause ? "pause_failed" : "unpause_failed", pcCur);
            LOG(LogCore, Inform, "UiDump %s %s", saItems[suCur].acName, saItems[suCur].acStatus);
            EndItem();
        }
        return;
    }
    case STEP_WAIT_PLAYER:
        if (PlayerSpawned())
        {
            suSpawnTurn = NetGame::GetTurnNumber();
            suCount = 0;
            seStep = STEP_SETTLE;
            return;
        }
        if (++suCount >= kPlayCap)
        {
            SetStatus(saItems[suCur], "no_player", 0);
            LOG(LogCore, Inform, "UiDump %s %s", saItems[suCur].acName, saItems[suCur].acStatus);
            EndItem();
        }
        return;
    case STEP_SETTLE:
        if (++suCount >= kSettle)
        {
            Item& kItem = saItems[suCur];
            if (kItem.acPopup[0] && !sbPopupOpened)
            {
                sbPopupOpened = true;
                if (CallHook("gUiDump_fnOpenPopup", kItem.acScreen, kItem.acPopup, 0) == 0 &&
                    !kItem.pcHookError)
                {
                    kItem.pcHookError = "gUiDump_fnOpenPopup";
                }
                suCount = 0;
                return;
            }
            if (HasSteps(kItem.acScreen))
            {
                suStepIndex = 1;
                suStepPhase = 0;
                suStepWait = 0;
                seStep = STEP_STEPS;
                return;
            }
            Dump(kItem);
            AfterDump();
        }
        return;
    case STEP_STEPS:
        if (RunStep())
        {
            Dump(saItems[suCur]);
            AfterDump();
        }
        return;
    case STEP_WAIT_POP:
        if (Quiet() && Same(pcCur, sacPopTo))
        {
            saItems[suCur].iBaseOk = 1;
            EndItem();
            return;
        }
        if (++suCount >= kPopCap)
        {
            SetStatus(saItems[suCur], "pop_failed", pcCur);
            saItems[suCur].iBaseOk = 0;
            LOG(LogCore, Error, "UiDump %s %s", saItems[suCur].acName, saItems[suCur].acStatus);
            for (unsigned int i = suCur + 1; i < suItems; ++i)
            {
                if (!saItems[i].acStatus[0])
                {
                    SetStatus(saItems[i], "skipped", "base_lost");
                }
            }
            siExitCode = kExitFailed;
            EndItem();
        }
        return;
    default:
        return;
    }
}

void TickGalactic()
{
    if (seStep == STEP_DONE)
    {
        return;
    }
    ++suGalacticFrame;
    if (suGalacticFrame == 1)
    {
        OpenGalacticRecords();
    }
    if (seStep == STEP_START)
    {
        suStartState = GameState::GetState();
        sbMission = false;
        ParseList();
        LOG(LogCore, Inform, "UiDump start state=galactic items=%u", suItems);
        suStepIndex = 1;
        suStepPhase = 0;
        suStepWait = 0;
        seStep = STEP_STEPS;
        if (!ParseGalacticSteps())
        {
            SetStatus(saItems[suCur], "uistate_error", 0);
            siExitCode = kExitFailed;
            Finish();
        }
        return;
    }
    if (RunGalacticStep())
    {
        LOG(LogCore, Inform, "UiDump galactic steps done in state %08x", GameState::GetState());
        SetStatus(saItems[suCur], "ok", 0);
        Finish();
    }
}

void EndGalacticWidgets()
{
    sbEndPress = seStep == STEP_STEPS && suStepIndex >= 1 && suStepIndex <= suGalacticSteps;
    suEndHits = FocUi::Hits();
    siEndHit = FocUi::LastHit(&sbEndHandled);
    siEndWant = sbEndPress ? FocUi::Find(sakGalacticSteps[suStepIndex - 1].acArg) : -1;
    strlcpy(sacEndHit, siEndHit >= 0 ? FocUi::At((unsigned int)siEndHit).acName : "the map", sizeof(sacEndHit));
    if (spGalacticWidgets && !sbWidgetsEnded)
    {
        GalacticWidgets("end", -1);
        sbWidgetsEnded = true;
    }
    suStoryFrom = 0;
}

void HandOffGalactic()
{
    lua_State* L = LuaHelper::mState;
    if (!gUiDumpDir[0] || GalacticRun() || seStep != STEP_STEPS || !L)
    {
        return;
    }
    const int iTop = lua_gettop(L);
    lua_pushstring(L, "gUiDumpGalacticSteps");
    lua_rawget(L, LUA_GLOBALSINDEX);
    const bool bSteps = lua_type(L, -1) == LUA_TSTRING;
    const bool bParsed = bSteps && ParseGalacticLines(lua_tostring(L, -1), (unsigned int)lua_strlen(L, -1));
    lua_settop(L, iTop);
    if (!bSteps)
    {
        return;
    }
    if (!bParsed || suGalacticSteps == 0)
    {
        SetStatus(saItems[suCur], "uistate_error", "gUiDumpGalacticSteps");
        siExitCode = kExitFailed;
        Finish();
        return;
    }
    LOG(LogCore, Inform, "UiDump %s hands off to the galactic state with %u steps", saItems[suCur].acName,
        suGalacticSteps);
    sbGalacticHandoff = true;
    suGalacticFrame = 0;
    suStepIndex = 1;
    suStepPhase = 0;
    suStepWait = 0;
}

bool GalacticDriving()
{
    return gUiDumpDir[0] && seStep != STEP_DONE && (GalacticRun() || sbGalacticHandoff);
}

}
