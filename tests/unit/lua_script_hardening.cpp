#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>
#include <io.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <string>

#include "testutil.h"
#include "LuaFL/include/lua.h"
#include "LuaFL/include/lauxlib.h"
#include "LuaFL/include/lualib.h"
#include "Battlefront2/Source/Team.h"
#include "Battlefront2/Source/DataFileName.h"

Team** Team::sTeams;

namespace
{

std::string WriteTempScript(const char* pcText)
{
    char acDir[MAX_PATH];
    char acPath[MAX_PATH];
    REQUIRE(GetTempPathA(sizeof(acDir), acDir) > 0);
    REQUIRE(GetTempFileNameA(acDir, "lsh", 0, acPath) != 0);
    FILE* pFile = fopen(acPath, "wb");
    REQUIRE(pFile != (FILE*)0);
    fputs(pcText, pFile);
    fclose(pFile);
    return acPath;
}

class StdinFromFile
{
public:
    explicit StdinFromFile(const std::string& sPath)
    {
        fflush(stdin);
        miSaved = _dup(_fileno(stdin));
        mpFile = freopen(sPath.c_str(), "r", stdin);
    }
    ~StdinFromFile()
    {
        if (miSaved >= 0)
        {
            _dup2(miSaved, _fileno(stdin));
            _close(miSaved);
        }
        clearerr(stdin);
    }
    bool IsOpen() const { return mpFile != (FILE*)0; }

private:
    int miSaved;
    FILE* mpFile;
};

bool GlobalIsNil(lua_State* L, const char* pcName)
{
    lua_pushstring(L, pcName);
    lua_gettable(L, LUA_GLOBALSINDEX);
    const bool bNil = lua_isnil(L, -1) != 0;
    lua_pop(L, 1);
    return bNil;
}

void RunIfFunction(lua_State* L)
{
    if (lua_isfunction(L, -1))
    {
        lua_pushvalue(L, -1);
        lua_pcall(L, 0, 0, 0);
    }
}

bool TableHasFunction(lua_State* L, int iIndex)
{
    bool bFound = false;
    lua_pushnil(L);
    while (lua_next(L, iIndex) != 0)
    {
        if (lua_type(L, -1) == LUA_TFUNCTION)
        {
            bFound = true;
        }
        lua_pop(L, 1);
    }
    return bFound;
}

}

TEST_CASE_NAMED(FLuaScriptHardeningTest1, "Unit::LuaScriptHardening::lua loadfile dofile and require cannot read files", "[EngineFilter]")
{
    const std::string sPath = WriteTempScript("Pwned = 1\n");
    lua_State* L = lua_open();
    REQUIRE(L != (lua_State*)0);

    int iTop = lua_gettop(L);
    CHECK(luaL_loadfile(L, sPath.c_str()) == LUA_ERRFILE);
    CHECK(lua_gettop(L) == iTop + 1);
    RunIfFunction(L);
    REQUIRE(lua_isstring(L, -1));
    CHECK(strstr(lua_tostring(L, -1), "disabled") != (const char*)0);
    CHECK(GlobalIsNil(L, "Pwned"));

    {
        StdinFromFile kStdin(sPath);
        REQUIRE(kStdin.IsOpen());
        iTop = lua_gettop(L);
        CHECK(luaL_loadfile(L, 0) == LUA_ERRFILE);
        CHECK(lua_gettop(L) == iTop + 1);
        RunIfFunction(L);
        REQUIRE(lua_isstring(L, -1));
        CHECK(strstr(lua_tostring(L, -1), "disabled") != (const char*)0);
    }
    CHECK(GlobalIsNil(L, "Pwned"));

    lua_close(L);
    DeleteFileA(sPath.c_str());
}

TEST_CASE_NAMED(FLuaScriptHardeningTest2, "Unit::LuaScriptHardening::lua debug debug does not read stdin", "[EngineFilter]")
{
    const std::string sPath = WriteTempScript("Pwned = 1\ncont\n");
    lua_State* L = lua_open();
    REQUIRE(L != (lua_State*)0);
    luaopen_debug(L);
    lua_settop(L, 0);

    {
        StdinFromFile kStdin(sPath);
        REQUIRE(kStdin.IsOpen());
        lua_pushstring(L, "debug");
        lua_gettable(L, LUA_GLOBALSINDEX);
        REQUIRE(lua_istable(L, -1));
        lua_pushstring(L, "debug");
        lua_gettable(L, -2);
        REQUIRE(lua_isfunction(L, -1));
        CHECK(lua_pcall(L, 0, 0, 0) == 0);
    }
    lua_settop(L, 0);
    CHECK(GlobalIsNil(L, "Pwned"));

    lua_close(L);
    DeleteFileA(sPath.c_str());
}

TEST_CASE_NAMED(FLuaScriptHardeningTest3, "Unit::LuaScriptHardening::lua io and os libraries expose no functions", "[EngineFilter]")
{
    lua_State* L = lua_open();
    REQUIRE(L != (lua_State*)0);
    luaopen_io(L);
    lua_settop(L, 0);

    const char* apcLibs[2] = { "io", "os" };
    for (int i = 0; i < 2; ++i)
    {
        lua_pushstring(L, apcLibs[i]);
        lua_gettable(L, LUA_GLOBALSINDEX);
        REQUIRE(lua_istable(L, -1));
        CHECK_FALSE(TableHasFunction(L, lua_gettop(L)));
        lua_settop(L, 0);
    }

    const char* apcFiles[3] = { "stdin", "stdout", "stderr" };
    for (int i = 0; i < 3; ++i)
    {
        lua_pushstring(L, "io");
        lua_gettable(L, LUA_GLOBALSINDEX);
        lua_pushstring(L, apcFiles[i]);
        lua_gettable(L, -2);
        REQUIRE(lua_isuserdata(L, -1));
        REQUIRE(lua_getmetatable(L, -1) != 0);
        CHECK_FALSE(TableHasFunction(L, lua_gettop(L)));
        lua_settop(L, 0);
    }

    lua_close(L);
}

TEST_CASE_NAMED(FLuaScriptHardeningTest4, "Unit::LuaScriptHardening::team lookup rejects out of range indices", "[EngineFilter]")
{
    Team* apSlots[10];
    for (int i = 0; i < 10; ++i)
    {
        apSlots[i] = (Team*)(uintptr_t)(0x1000 + i * 0x40);
    }
    Team** ppSaved = Team::sTeams;
    Team::sTeams = &apSlots[1];
    for (int i = 0; i < 8; ++i)
    {
        CHECK(Team::Lookup(i) == apSlots[1 + i]);
    }
    CHECK(Team::Lookup(-1) == (Team*)0);
    CHECK(Team::Lookup(8) == (Team*)0);
    CHECK(Team::Lookup(100) == (Team*)0);
    CHECK(Team::Lookup(INT_MIN) == (Team*)0);
    CHECK(Team::Lookup(INT_MAX) == (Team*)0);
    Team::sTeams = ppSaved;
}

struct DataFileNameProbe
{
    char acFile[8];
    char acFileAfter[4];
    char acLvl[8];
    char acLvlAfter[4];
};

static bool DataFileNameGuardsIntact(const DataFileNameProbe& kProbe)
{
    for (int i = 0; i < 4; ++i)
    {
        if (kProbe.acFileAfter[i] != 'x' || kProbe.acLvlAfter[i] != 'x')
        {
            return false;
        }
    }
    return true;
}

TEST_CASE_NAMED(FLuaScriptHardeningTest11, "Unit::LuaScriptHardening::read data file name parts stay inside their blocks", "[EngineFilter]")
{
    DataFileNameProbe probe;
    memset(&probe, 'x', sizeof(probe));
    CHECK(SplitDataFileName("a.lvl;b", probe.acFile, probe.acLvl, 8));
    CHECK(strcmp(probe.acFile, "a.lvl") == 0);
    CHECK(strcmp(probe.acLvl, "b") == 0);
    CHECK(SplitDataFileName("abcdefg;hijklmn", probe.acFile, probe.acLvl, 8));
    CHECK(strcmp(probe.acFile, "abcdefg") == 0);
    CHECK(strcmp(probe.acLvl, "hijklmn") == 0);
    CHECK(SplitDataFileName("side", probe.acFile, probe.acLvl, 8));
    CHECK(strcmp(probe.acFile, "side") == 0);
    CHECK(probe.acLvl[0] == '\0');
    CHECK(DataFileNameGuardsIntact(probe));

    memset(&probe, 'x', sizeof(probe));
    CHECK_FALSE(SplitDataFileName("abcdefgh", probe.acFile, probe.acLvl, 8));
    CHECK(DataFileNameGuardsIntact(probe));

    memset(&probe, 'x', sizeof(probe));
    CHECK_FALSE(SplitDataFileName("a;abcdefgh", probe.acFile, probe.acLvl, 8));
    CHECK(DataFileNameGuardsIntact(probe));
}

