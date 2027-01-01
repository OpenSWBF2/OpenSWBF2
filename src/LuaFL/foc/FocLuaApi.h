#pragma once

#include <stddef.h>

#define FOCLUA_API_VERSION 3

#define FOCLUA_REGISTRYINDEX (-10000)
#define FOCLUA_GLOBALSINDEX (-10001)
#define foclua_upvalueindex(i) (FOCLUA_GLOBALSINDEX - (i))

#define FOCLUA_MULTRET (-1)

#define FOCLUA_ERRRUN 1
#define FOCLUA_ERRFILE 2
#define FOCLUA_ERRSYNTAX 3
#define FOCLUA_ERRMEM 4
#define FOCLUA_ERRERR 5

#define FOCLUA_TNONE (-1)
#define FOCLUA_TNIL 0
#define FOCLUA_TBOOLEAN 1
#define FOCLUA_TLIGHTUSERDATA 2
#define FOCLUA_TNUMBER 3
#define FOCLUA_TSTRING 4
#define FOCLUA_TTABLE 5
#define FOCLUA_TFUNCTION 6
#define FOCLUA_TUSERDATA 7
#define FOCLUA_TTHREAD 8

typedef struct FocLua_State FocLua_State;
typedef double FocLua_Number;
typedef int (*FocLua_CFunction)(FocLua_State* L);
typedef const char* (*FocLua_Reader)(FocLua_State* L, void* pUd, size_t* puSize);

typedef struct FocLuaHost
{
    void* (*pfnRealloc)(void* pBlock, size_t uOld, size_t uNew);
    void (*pfnLog)(const char* pcText);
} FocLuaHost;

typedef struct FocLuaApi
{
    unsigned int uVersion;
    unsigned int uSize;

    FocLua_State* (*open)(void);
    void (*close)(FocLua_State* L);

    int (*gettop)(FocLua_State* L);
    void (*settop)(FocLua_State* L, int iIndex);
    void (*pushvalue)(FocLua_State* L, int iIndex);
    void (*remove)(FocLua_State* L, int iIndex);
    void (*insert)(FocLua_State* L, int iIndex);
    int (*checkstack)(FocLua_State* L, int iExtra);

    int (*type)(FocLua_State* L, int iIndex);
    const char* (*typename_)(FocLua_State* L, int iType);
    FocLua_Number (*tonumber)(FocLua_State* L, int iIndex);
    int (*toboolean)(FocLua_State* L, int iIndex);
    const char* (*tostring)(FocLua_State* L, int iIndex);
    size_t (*strlen)(FocLua_State* L, int iIndex);
    void* (*touserdata)(FocLua_State* L, int iIndex);

    void (*pushnil)(FocLua_State* L);
    void (*pushnumber)(FocLua_State* L, FocLua_Number fValue);
    void (*pushlstring)(FocLua_State* L, const char* pcText, size_t uLength);
    void (*pushstring)(FocLua_State* L, const char* pcText);
    void (*pushcclosure)(FocLua_State* L, FocLua_CFunction pfn, int iUpvalues);
    void (*pushboolean)(FocLua_State* L, int bValue);

    void (*newtable)(FocLua_State* L);
    void* (*newuserdata)(FocLua_State* L, size_t uSize);
    void (*gettable)(FocLua_State* L, int iIndex);
    void (*rawget)(FocLua_State* L, int iIndex);
    void (*rawgeti)(FocLua_State* L, int iIndex, int iKey);
    void (*settable)(FocLua_State* L, int iIndex);
    void (*rawset)(FocLua_State* L, int iIndex);
    void (*rawseti)(FocLua_State* L, int iIndex, int iKey);
    int (*setmetatable)(FocLua_State* L, int iIndex);
    int (*getmetatable)(FocLua_State* L, int iIndex);
    int (*next)(FocLua_State* L, int iIndex);

    int (*pcall)(FocLua_State* L, int iArgs, int iResults, int iErrFunc);
    int (*cpcall)(FocLua_State* L, FocLua_CFunction pfn, void* pUd);
    int (*load)(FocLua_State* L, FocLua_Reader pfnReader, void* pUd, const char* pcChunkName);
    int (*error)(FocLua_State* L);
    int (*error_str)(FocLua_State* L, const char* pcMessage);

    void (*traceback)(FocLua_State* L, int iLevel, char* pcBuffer, size_t uSize);
    FocLua_CFunction openlibs;
    FocLua_CFunction (*atpanic)(FocLua_State* L, FocLua_CFunction pfnPanic);
    size_t (*getgcbytes)(FocLua_State* L);
    void (*call)(FocLua_State* L, int iArgs, int iResults);
    void (*setgcthreshold)(FocLua_State* L, int iKBytes);
    void (*setbudget)(FocLua_State* L, size_t uUnits);
    size_t (*budget)(FocLua_State* L, int* pbStopped);
    void (*charge)(FocLua_State* L, size_t uUnits);
    int (*chargequiet)(FocLua_State* L, size_t uUnits);

    FocLua_State* (*newthread)(FocLua_State* L);
    FocLua_State* (*tothread)(FocLua_State* L, int iIndex);
    void (*xmove)(FocLua_State* pFrom, FocLua_State* pTo, int iCount);
    int (*resume)(FocLua_State* L, FocLua_State* pFrom, int iArgs, int iErrFunc);
    int (*finished)(FocLua_State* L);
    int (*iscfunction)(FocLua_State* L, int iIndex);
} FocLuaApi;

#ifdef __cplusplus
extern "C" {
#endif

typedef const FocLuaApi* (*FocLuaGetApiFn)(unsigned int uVersion, const FocLuaHost* pHost);
const FocLuaApi* FocLuaGetApi(unsigned int uVersion, const FocLuaHost* pHost);

#ifdef __cplusplus
}
#endif
