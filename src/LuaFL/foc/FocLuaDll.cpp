#include <stdio.h>
#include <string.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "lstate.h"
#include "ldo.h"

#include "LuaFL/foc/FocLuaApi.h"

static_assert(sizeof(lua_Number) == 8, "FoC Lua numbers must be binary64");
static_assert(sizeof(FocLua_Number) == sizeof(lua_Number), "FocLua_Number must match lua_Number");
static_assert(FOCLUA_REGISTRYINDEX == LUA_REGISTRYINDEX, "registry index");
static_assert(FOCLUA_GLOBALSINDEX == LUA_GLOBALSINDEX, "globals index");
static_assert(foclua_upvalueindex(1) == lua_upvalueindex(1), "upvalue index");
static_assert(FOCLUA_MULTRET == LUA_MULTRET, "multret");
static_assert(FOCLUA_ERRRUN == LUA_ERRRUN, "errrun");
static_assert(FOCLUA_ERRFILE == LUA_ERRFILE, "errfile");
static_assert(FOCLUA_ERRSYNTAX == LUA_ERRSYNTAX, "errsyntax");
static_assert(FOCLUA_ERRMEM == LUA_ERRMEM, "errmem");
static_assert(FOCLUA_ERRERR == LUA_ERRERR, "errerr");
static_assert(FOCLUA_TNONE == LUA_TNONE, "tnone");
static_assert(FOCLUA_TNIL == LUA_TNIL, "tnil");
static_assert(FOCLUA_TBOOLEAN == LUA_TBOOLEAN, "tboolean");
static_assert(FOCLUA_TLIGHTUSERDATA == LUA_TLIGHTUSERDATA, "tlightuserdata");
static_assert(FOCLUA_TNUMBER == LUA_TNUMBER, "tnumber");
static_assert(FOCLUA_TSTRING == LUA_TSTRING, "tstring");
static_assert(FOCLUA_TTABLE == LUA_TTABLE, "ttable");
static_assert(FOCLUA_TFUNCTION == LUA_TFUNCTION, "tfunction");
static_assert(FOCLUA_TUSERDATA == LUA_TUSERDATA, "tuserdata");
static_assert(FOCLUA_TTHREAD == LUA_TTHREAD, "tthread");

static FocLuaHost sHost;
const FocLuaHost *gpFocLuaHost = &sHost;

static FocLuaApi sApi;
static int siOpenStates = 0;

static lua_State* ToLua(FocLua_State* L)
{
    return reinterpret_cast<lua_State*>(L);
}

static FocLua_State* ToFoc(lua_State* L)
{
    return reinterpret_cast<FocLua_State*>(L);
}

static lua_CFunction ToLuaFn(FocLua_CFunction pfn)
{
    return reinterpret_cast<lua_CFunction>(pfn);
}

static FocLua_State* Open(void)
{
    lua_State* L = lua_open();
    if (L)
    {
        ++siOpenStates;
    }
    return ToFoc(L);
}

static void Close(FocLua_State* L)
{
    lua_focsetbudget(ToLua(L), 0);
    lua_close(ToLua(L));
    --siOpenStates;
}

static int GetTop(FocLua_State* L)
{
    return lua_gettop(ToLua(L));
}

static void SetTop(FocLua_State* L, int iIndex)
{
    lua_settop(ToLua(L), iIndex);
}

static void PushValue(FocLua_State* L, int iIndex)
{
    lua_pushvalue(ToLua(L), iIndex);
}

static void Remove(FocLua_State* L, int iIndex)
{
    lua_remove(ToLua(L), iIndex);
}

static void Insert(FocLua_State* L, int iIndex)
{
    lua_insert(ToLua(L), iIndex);
}

static int CheckStack(FocLua_State* L, int iExtra)
{
    return lua_checkstack(ToLua(L), iExtra);
}

static int Type(FocLua_State* L, int iIndex)
{
    return lua_type(ToLua(L), iIndex);
}

static const char* TypeName(FocLua_State* L, int iType)
{
    return lua_typename(ToLua(L), iType);
}

static FocLua_Number ToNumber(FocLua_State* L, int iIndex)
{
    return lua_tonumber(ToLua(L), iIndex);
}

static int ToBoolean(FocLua_State* L, int iIndex)
{
    return lua_toboolean(ToLua(L), iIndex);
}

static const char* ToString(FocLua_State* L, int iIndex)
{
    return lua_tostring(ToLua(L), iIndex);
}

static size_t StrLen(FocLua_State* L, int iIndex)
{
    return lua_strlen(ToLua(L), iIndex);
}

static void* ToUserdata(FocLua_State* L, int iIndex)
{
    return lua_touserdata(ToLua(L), iIndex);
}

static void PushNil(FocLua_State* L)
{
    lua_pushnil(ToLua(L));
}

static void PushNumber(FocLua_State* L, FocLua_Number fValue)
{
    lua_pushnumber(ToLua(L), fValue);
}

static void PushLString(FocLua_State* L, const char* pcText, size_t uLength)
{
    lua_pushlstring(ToLua(L), pcText, uLength);
}

static void PushString(FocLua_State* L, const char* pcText)
{
    lua_pushstring(ToLua(L), pcText);
}

static void PushCClosure(FocLua_State* L, FocLua_CFunction pfn, int iUpvalues)
{
    lua_pushcclosure(ToLua(L), ToLuaFn(pfn), iUpvalues);
}

static void PushBoolean(FocLua_State* L, int bValue)
{
    lua_pushboolean(ToLua(L), bValue);
}

static void NewTable(FocLua_State* L)
{
    lua_newtable(ToLua(L));
}

static void* NewUserdata(FocLua_State* L, size_t uSize)
{
    return lua_newuserdata(ToLua(L), uSize);
}

static void GetTable(FocLua_State* L, int iIndex)
{
    lua_gettable(ToLua(L), iIndex);
}

static void RawGet(FocLua_State* L, int iIndex)
{
    lua_rawget(ToLua(L), iIndex);
}

static void RawGetI(FocLua_State* L, int iIndex, int iKey)
{
    lua_rawgeti(ToLua(L), iIndex, iKey);
}

static void SetTable(FocLua_State* L, int iIndex)
{
    lua_settable(ToLua(L), iIndex);
}

static void RawSet(FocLua_State* L, int iIndex)
{
    lua_rawset(ToLua(L), iIndex);
}

static void RawSetI(FocLua_State* L, int iIndex, int iKey)
{
    lua_rawseti(ToLua(L), iIndex, iKey);
}

static int SetMetatable(FocLua_State* L, int iIndex)
{
    return lua_setmetatable(ToLua(L), iIndex);
}

static int GetMetatable(FocLua_State* L, int iIndex)
{
    return lua_getmetatable(ToLua(L), iIndex);
}

static int Next(FocLua_State* L, int iIndex)
{
    return lua_next(ToLua(L), iIndex);
}

static int PCall(FocLua_State* L, int iArgs, int iResults, int iErrFunc)
{
    return lua_pcall(ToLua(L), iArgs, iResults, iErrFunc);
}

static int CPCall(FocLua_State* L, FocLua_CFunction pfn, void* pUd)
{
    return lua_cpcall(ToLua(L), ToLuaFn(pfn), pUd);
}

struct ReaderBridge
{
    FocLua_Reader pfnReader;
    void* pUd;
};

static const char* BridgeReader(lua_State* L, void* pUd, size_t* puSize)
{
    ReaderBridge* pBridge = static_cast<ReaderBridge*>(pUd);
    return pBridge->pfnReader(ToFoc(L), pBridge->pUd, puSize);
}

static int Load(FocLua_State* L, FocLua_Reader pfnReader, void* pUd, const char* pcChunkName)
{
    ReaderBridge kBridge;
    kBridge.pfnReader = pfnReader;
    kBridge.pUd = pUd;
    return lua_load(ToLua(L), BridgeReader, &kBridge, pcChunkName);
}

static int Error(FocLua_State* L)
{
    return lua_error(ToLua(L));
}

static int ErrorStr(FocLua_State* L, const char* pcMessage)
{
    return luaL_error(ToLua(L), "%s", pcMessage);
}

static void Traceback(FocLua_State* L, int iLevel, char* pcBuffer, size_t uSize)
{
    if (!pcBuffer || uSize == 0)
    {
        return;
    }
    pcBuffer[0] = '\0';
    size_t uUsed = 0;
    lua_Debug kAr;
    while (lua_getstack(ToLua(L), iLevel++, &kAr))
    {
        lua_getinfo(ToLua(L), "Snl", &kAr);
        char acLine[LUA_IDSIZE + 96];
        if (kAr.currentline > 0)
        {
            _snprintf(acLine, sizeof(acLine), "\n  %s:%d", kAr.short_src, kAr.currentline);
        }
        else
        {
            _snprintf(acLine, sizeof(acLine), "\n  %s", kAr.short_src);
        }
        acLine[sizeof(acLine) - 1] = '\0';
        if (kAr.name)
        {
            size_t uHave = strlen(acLine);
            _snprintf(acLine + uHave, sizeof(acLine) - uHave, " in function `%.160s'", kAr.name);
            acLine[sizeof(acLine) - 1] = '\0';
        }
        else if (kAr.what && *kAr.what == 'm')
        {
            size_t uHave = strlen(acLine);
            _snprintf(acLine + uHave, sizeof(acLine) - uHave, " in main chunk");
            acLine[sizeof(acLine) - 1] = '\0';
        }
        size_t uLine = strlen(acLine);
        if (uUsed + uLine + 1 > uSize)
        {
            break;
        }
        memcpy(pcBuffer + uUsed, acLine, uLine + 1);
        uUsed += uLine;
    }
}

static int OpenLibs(FocLua_State* L)
{
    lua_State* pL = ToLua(L);
    luaopen_base(pL);
    luaopen_table(pL);
    luaopen_string(pL);
    lua_settop(pL, 0);
    return 0;
}

static FocLua_CFunction AtPanic(FocLua_State* L, FocLua_CFunction pfnPanic)
{
    return reinterpret_cast<FocLua_CFunction>(lua_atpanic(ToLua(L), ToLuaFn(pfnPanic)));
}

static size_t GetGcBytes(FocLua_State* L)
{
    return static_cast<size_t>(G(ToLua(L))->nblocks);
}

static void Call(FocLua_State* L, int iArgs, int iResults)
{
    lua_call(ToLua(L), iArgs, iResults);
}

static void SetGcThreshold(FocLua_State* L, int iKBytes)
{
    lua_setgcthreshold(ToLua(L), iKBytes);
}

static void SetBudget(FocLua_State* L, size_t uUnits)
{
    lua_focsetbudget(ToLua(L), uUnits);
}

static size_t Budget(FocLua_State* L, int* pbStopped)
{
    return lua_focbudget(ToLua(L), pbStopped);
}

static void Charge(FocLua_State* L, size_t uUnits)
{
    lua_foccharge(ToLua(L), uUnits);
}

static int ChargeQuiet(FocLua_State* L, size_t uUnits)
{
    lua_State* const pL = ToLua(L);
    luaD_chargequiet(pL, uUnits);
    return G(pL)->budgetstop ? 0 : 1;
}

static FocLua_State* NewThread(FocLua_State* L)
{
    return ToFoc(lua_newthread(ToLua(L)));
}

static FocLua_State* ToThread(FocLua_State* L, int iIndex)
{
    return ToFoc(lua_tothread(ToLua(L), iIndex));
}

static void XMove(FocLua_State* pFrom, FocLua_State* pTo, int iCount)
{
    lua_xmove(ToLua(pFrom), ToLua(pTo), iCount);
}

static int Resume(FocLua_State* L, FocLua_State* pFrom, int iArgs, int iErrFunc)
{
    lua_State* const pL = ToLua(L);
    lua_State* const pResumer = ToLua(pFrom);
    if (pResumer->nCcalls >= LUA_MAXCCALLS)
    {
        lua_pushliteral(pResumer, "C stack overflow");
        lua_xmove(pResumer, pL, 1);
        return LUA_ERRRUN;
    }
    if (pL->ci == pL->base_ci)
    {
        pL->errfunc = iErrFunc ? savestack(pL, pL->base + (iErrFunc - 1)) : 0;
    }
    const unsigned short usCalls = pL->nCcalls;
    pL->nCcalls = pResumer->nCcalls;
    const int iStatus = lua_resume(pL, iArgs);
    pL->nCcalls = usCalls;
    return iStatus;
}

static int Finished(FocLua_State* L)
{
    return ToLua(L)->ci == ToLua(L)->base_ci ? 1 : 0;
}

static int IsCFunction(FocLua_State* L, int iIndex)
{
    return lua_iscfunction(ToLua(L), iIndex);
}

extern "C" const FocLuaApi* FocLuaGetApi(unsigned int uVersion, const FocLuaHost* pHost)
{
    if (uVersion != FOCLUA_API_VERSION || !pHost || !pHost->pfnRealloc || !pHost->pfnLog)
    {
        return NULL;
    }
    if (siOpenStates > 0 && (pHost->pfnRealloc != sHost.pfnRealloc || pHost->pfnLog != sHost.pfnLog))
    {
        return NULL;
    }
    sHost = *pHost;
    sApi.uVersion = FOCLUA_API_VERSION;
    sApi.uSize = sizeof(FocLuaApi);
    sApi.open = Open;
    sApi.close = Close;
    sApi.gettop = GetTop;
    sApi.settop = SetTop;
    sApi.pushvalue = PushValue;
    sApi.remove = Remove;
    sApi.insert = Insert;
    sApi.checkstack = CheckStack;
    sApi.type = Type;
    sApi.typename_ = TypeName;
    sApi.tonumber = ToNumber;
    sApi.toboolean = ToBoolean;
    sApi.tostring = ToString;
    sApi.strlen = StrLen;
    sApi.touserdata = ToUserdata;
    sApi.pushnil = PushNil;
    sApi.pushnumber = PushNumber;
    sApi.pushlstring = PushLString;
    sApi.pushstring = PushString;
    sApi.pushcclosure = PushCClosure;
    sApi.pushboolean = PushBoolean;
    sApi.newtable = NewTable;
    sApi.newuserdata = NewUserdata;
    sApi.gettable = GetTable;
    sApi.rawget = RawGet;
    sApi.rawgeti = RawGetI;
    sApi.settable = SetTable;
    sApi.rawset = RawSet;
    sApi.rawseti = RawSetI;
    sApi.setmetatable = SetMetatable;
    sApi.getmetatable = GetMetatable;
    sApi.next = Next;
    sApi.pcall = PCall;
    sApi.cpcall = CPCall;
    sApi.load = Load;
    sApi.error = Error;
    sApi.error_str = ErrorStr;
    sApi.traceback = Traceback;
    sApi.openlibs = OpenLibs;
    sApi.atpanic = AtPanic;
    sApi.getgcbytes = GetGcBytes;
    sApi.call = Call;
    sApi.setgcthreshold = SetGcThreshold;
    sApi.setbudget = SetBudget;
    sApi.budget = Budget;
    sApi.charge = Charge;
    sApi.chargequiet = ChargeQuiet;
    sApi.newthread = NewThread;
    sApi.tothread = ToThread;
    sApi.xmove = XMove;
    sApi.resume = Resume;
    sApi.finished = Finished;
    sApi.iscfunction = IsCFunction;
    return &sApi;
}
