#include "unit/galactic_testing.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <memory>

#include "Battlefront2/Source/FocLua.h"
#include "Battlefront2/Source/FocLuaContrast.h"
#include "Battlefront2/Source/FocLuaObjects.h"
#include "Battlefront2/Source/FocLuaFreeStore.h"
#include "Battlefront2/Source/FocLuaPlans.h"
#include "Battlefront2/Source/FocLuaScoring.h"
#include "Battlefront2/Source/FocLuaStory.h"
#include "Battlefront2/Source/FocLuaThreads.h"
#include "Battlefront2/Source/GameMemory.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticAi.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiEquations.h"
#include "EawFL/GalacticAiGoals.h"
#include "EawFL/GalacticAiPerception.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiRoutes.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"
#include "RedEngineFL/Util/RedLog.h"

using namespace GalacticTesting;

namespace
{
class Host
{
public:
    Host()
    {
        REQUIRE(FocLua::Open());
    }

    ~Host()
    {
        FocLua::Close();
    }
};

int NewScript(const std::string& sText, FocLua::Kind eKind = FocLua::kKindStory, FocLua::Result* pResult = 0)
{
    const int iInstance = FocLua::NewInstance("Case", eKind);
    REQUIRE(iInstance);
    const FocLua::Result kResult = FocLua::RunChunk(iInstance, "Case", sText.data(), sText.size());
    if (pResult)
    {
        *pResult = kResult;
    }
    else
    {
        REQUIRE(kResult.iStatus == 0);
    }
    return iInstance;
}

struct Reading
{
    const char* pcName;
    std::string sValue;
};

int ReadGlobal(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    Reading& rReading = *static_cast<Reading*>(FocLua::HostData());
    rApi.pushstring(L, rReading.pcName);
    rApi.rawget(L, FOCLUA_GLOBALSINDEX);
    if (rApi.type(L, -1) == FOCLUA_TBOOLEAN)
    {
        rReading.sValue = rApi.toboolean(L, -1) ? "true" : "false";
    }
    else if (rApi.tostring(L, -1))
    {
        rReading.sValue = rApi.tostring(L, -1);
    }
    else
    {
        rReading.sValue = rApi.typename_(L, rApi.type(L, -1));
    }
    return 0;
}

std::string Global(int iInstance, const char* pcName)
{
    Reading kReading = { pcName };
    REQUIRE(FocLua::ReadHost(iInstance, pcName, ReadGlobal, &kReading).iStatus == 0);
    return kReading.sValue;
}

int SetUnit(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    rApi.pushstring(L, "unit");
    FocLuaObjects::PushObject(L, *static_cast<const unsigned int*>(FocLua::HostData()));
    rApi.rawset(L, FOCLUA_GLOBALSINDEX);
    return 0;
}

void GiveUnit(int iInstance, unsigned int uObject)
{
    REQUIRE(FocLua::CallHost(iInstance, "unit", SetUnit, &uObject).iStatus == 0);
}

void Call(int iInstance, const char* pcFunction)
{
    const FocLua::Result kResult = FocLua::CallGlobal(iInstance, pcFunction);
    REQUIRE(kResult.iStatus == 0);
    REQUIRE(!kResult.bMissing);
}

unsigned int suReported;

int Nest(FocLua_State* L)
{
    const FocLuaApi& rApi = FocLua::Api();
    const std::string sFunction = rApi.tostring(L, 2);
    rApi.pushnumber(L, FocLua::CallGlobal((int)rApi.tonumber(L, 1), sFunction.c_str()).iStatus);
    return 1;
}

int Report(FocLua_State*)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(suReported);
    GalacticScoring::UnitDestroyed(suReported, kObject.uType, kObject.iOwner, 0, kObject.uPlanet);
    return 0;
}

int BindNest(FocLua_State* L)
{
    FocLuaRegistry::SetObject(L, "Nest", Nest, 0, 0);
    FocLuaRegistry::SetObject(L, "Report", Report, 0, 0);
    return 0;
}

int NewNestScript(const std::string& sText, FocLua::Kind eKind)
{
    const int iInstance = NewScript(sText, eKind);
    REQUIRE(FocLua::CallHost(iInstance, "bind", BindNest, 0).iStatus == 0);
    return iInstance;
}

struct Number
{
    const char* pcName;
    double dValue;
};

int WriteNumber(FocLua_State* L)
{
    const Number& kNumber = *static_cast<const Number*>(FocLua::HostData());
    FocLua::Api().pushstring(L, kNumber.pcName);
    FocLua::Api().pushnumber(L, kNumber.dValue);
    FocLua::Api().rawset(L, FOCLUA_GLOBALSINDEX);
    return 0;
}

void SetNumber(int iInstance, const char* pcName, double dValue)
{
    Number kNumber = { pcName, dValue };
    REQUIRE(FocLua::CallHost(iInstance, pcName, WriteNumber, &kNumber).iStatus == 0);
}

unsigned int EmpirePlanet(unsigned int uSkip)
{
    const int iEmpire = (int)PlayerOf("Empire");
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        bool bAlone = GalacticSim::Planet(p).iOwner == iEmpire;
        for (unsigned int i = 0; i < GalacticSim::Objects() && bAlone; ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            bAlone = !kObject.bAlive || kObject.uPlanet != p || kObject.iOwner == iEmpire;
        }
        if (bAlone && !uSkip--)
        {
            return p;
        }
    }
    FAIL("no such planet");
    return 0;
}

unsigned int Fight(unsigned int uPlanet, unsigned int uAttacker, unsigned int uShips)
{
    const unsigned int uEmpire = PlayerOf("Empire");
    for (unsigned int i = 0; i < uShips; ++i)
    {
        Place(uPlanet, uEmpire, "Acclamator_Assault_Ship");
        Place(uPlanet, uAttacker, "Nebulon_B_Frigate");
    }
    const unsigned int uRecords = GalacticConflicts::Records();
    for (unsigned int i = 0; i < 10 && GalacticConflicts::Records() == uRecords; ++i)
    {
        Step();
    }
    REQUIRE(GalacticConflicts::Records() == uRecords + 1);
    return uRecords;
}

unsigned int SummaryLosses()
{
    const GalacticConflicts::Summary& kSummary = GalacticConflicts::SummaryAt(0);
    unsigned int uLosses = 0;
    for (unsigned int s = 0; s < 2; ++s)
    {
        for (unsigned int k = 0; k < kSummary.auKinds[s]; ++k)
        {
            uLosses += kSummary.aauCounts[s][k];
        }
    }
    return uLosses;
}

void CheckHostTables()
{
    Host kHost;
    Step();
    LogCapture kLog;
    const int iScript = NewScript("count = 0 function Hit() end\n"
                                  "function main() local kept = {text = 'kept'} while true do coroutine.yield(true)\n"
                                  "  for i = 1, 20 do collectgarbage() end text = kept.text\n"
                                  "  while GetEvent() do count = count + 1 end end end\n"
                                  "function Load() local f, why = loadfile('..\\\\x.lua') answer = tostring(f) .. why end\n"
                                  "Create_Thread('main')\n");
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    unsigned int uTaken = 0;
    for (unsigned int i = 0; i < 1000; ++i)
    {
        uTaken += FocLuaThreads::Signal(iScript, "Hit") ? 1 : 0;
    }
    CHECK(uTaken == FocLua::kMaxEvents);
    CHECK(kLog.Count("unread events, later ones are dropped") == 1);
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "text") == "kept");
    CHECK(Global(iScript, "count") == "256");
    Call(iScript, "Load");
    CHECK(Global(iScript, "answer") == "nilcannot read ..\\x.lua");

    AddExpectedErrorPlain("foclua: no free instance for More");
    unsigned int uLive = 1;
    while (FocLua::NewInstance("More", FocLua::kKindStory) && uLive < 1000)
    {
        ++uLive;
    }
    CHECK(uLive == FocLua::kMaxInstances);
    CHECK(FocLua::GetPeaks().uInstances == FocLua::kMaxInstances);
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
}
}

TEST_CASE_NAMED(FFocLuaThreadOrder, "Unit::FocLuaHost::Threads run in creation order", "[EngineFilter]")
{
    Host kHost;
    const int iScript = NewScript("order = ''\n"
                                  "function Note(s) order = order .. s .. ' ' end\n"
                                  "function A() Note('A' .. GetThreadID()) coroutine.yield(true) Note('a') end\n"
                                  "function B() Note('B' .. GetThreadID()) made = Create_Thread('C', 7)\n"
                                  "  coroutine.yield(true) Note('b') end\n"
                                  "function C(v) Note('C' .. GetThreadID() .. ':' .. v) end\n"
                                  "function Make() late = Create_Thread('A') end\n"
                                  "outside = GetThreadID()\n"
                                  "first = Create_Thread('A')\n"
                                  "second = Create_Thread('B')\n");
    CHECK(Global(iScript, "outside") == "-1");
    CHECK(Global(iScript, "first") == "0");
    CHECK(Global(iScript, "second") == "1");
    CHECK(Global(iScript, "order") == "");
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "order") == "A0 B1 C2:7 ");
    CHECK(Global(iScript, "made") == "2");
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "order") == "A0 B1 C2:7 a b ");
    CHECK(FocLua::CallGlobal(iScript, "Make").iStatus == 0);
    CHECK(Global(iScript, "late") == "3");
}

TEST_CASE_NAMED(FFocLuaThreadKeep, "Unit::FocLuaHost::A returned true restarts a thread", "[EngineFilter]")
{
    Host kHost;
    const int iScript = NewScript("order = ''\n"
                                  "function Again(v) order = order .. 'r' .. tostring(v) return true end\n"
                                  "function Once() order = order .. 'o' end\n"
                                  "function Last() order = order .. 'l' coroutine.yield(1, true) order = order .. 'L'\n"
                                  "  coroutine.yield(true, 1) order = order .. 'X' end\n"
                                  "function Bad() order = order .. 'b' local n = nil + 1 end\n"
                                  "function After() order = order .. 'z ' return true end\n"
                                  "Create_Thread('Again', 5) Create_Thread('Once') Create_Thread('Last')\n"
                                  "Create_Thread('Bad') Create_Thread('After')\n");
    AddExpectedErrorPlain("foclua error: Case thread 3 Bad: Case:6: attempt to perform arithmetic");
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "order") == "r5olbz ");
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "order") == "r5olbz rnilLz rnilz ");
    CHECK(FocLuaThreads::Live(iScript, 0));
    CHECK(!FocLuaThreads::Live(iScript, 1));
    CHECK(!FocLuaThreads::Live(iScript, 2));
    CHECK(!FocLuaThreads::Live(iScript, 3));
}

TEST_CASE_NAMED(FFocLuaThreadKill, "Unit::FocLuaHost::Kill rules keep the caller", "[EngineFilter]")
{
    Host kHost;
    const int iScript = NewScript("order = ''\n"
                                  "function One() while true do order = order .. '1' coroutine.yield(true) end end\n"
                                  "function Two() Thread.Kill(GetThreadID()) order = order .. '2' coroutine.yield(true)\n"
                                  "  Thread.Kill(0) Thread.Kill(99) Thread.Kill(-1) Thread.Kill(0.5) order = order .. 'k'\n"
                                  "  coroutine.yield(true) Create_Thread.Kill_All() order = order .. 'K' coroutine.yield(true)\n"
                                  "  order = order .. 'e' end\n"
                                  "function Three() while true do order = order .. '3 ' coroutine.yield(true) end end\n"
                                  "Create_Thread('One') Create_Thread('Two') Create_Thread('Three')\n"
                                  "function Ask() a = Thread.Is_Thread_Active(0) b = Thread.Is_Thread_Active(3)\n"
                                  "  c = Thread.Is_Thread_Active(-1) n = Thread.Get_Name(1) gone = Thread.Get_Name(0) end\n");
    for (int i = 0; i < 4; ++i)
    {
        CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
        if (i == 2)
        {
            CHECK(FocLua::CallGlobal(iScript, "Ask").iStatus == 0);
        }
    }
    CHECK(Global(iScript, "order") == "123 1k3 Ke");
    CHECK(Global(iScript, "a") == "true");
    CHECK(Global(iScript, "b") == "false");
    CHECK(Global(iScript, "c") == "false");
    CHECK(Global(iScript, "n") == "Two");
    CHECK(Global(iScript, "gone") == "");
}

TEST_CASE_NAMED(FFocLuaEvents, "Unit::FocLuaHost::Events and parameters are separate queues", "[EngineFilter]")
{
    Host kHost;
    const int iScript = NewScript("log = ''\n"
                                  "function First() end function Second() end\n"
                                  "function Name(f) if f == First then return 'f' elseif f == Second then return 's' end\n"
                                  "  return '-' end\n"
                                  "function Show(...) local r = '' for i = 1, table.getn(arg) do\n"
                                  "  local v = arg[i] if type(v) == 'table' then v = '{' .. table.concat(v, ',') .. '}' else v = Name(v) end\n"
                                  "  r = r .. v end return table.getn(arg) .. r .. ' ' end\n"
                                  "function Reader() log = log .. Show(GetEvent()) .. Show(GetEvent.Params()) coroutine.yield(true)\n"
                                  "  log = log .. Show(GetEvent()) .. Show(GetEvent()) .. Show(GetEvent())\n"
                                  "  log = log .. Show(GetEvent.Params()) .. Show(GetEvent.Params()) .. Show(GetEvent.Params())\n"
                                  "  coroutine.yield(true) GetEvent.Reset()\n"
                                  "  log = log .. Show(GetEvent()) .. Show(GetEvent.Params()) end\n"
                                  "Create_Thread('Reader')\n");
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "log") == "0 0 ");
    const FocLuaThreads::Param akParams[] = { { FOCLUA_TNUMBER, 4 }, { FOCLUA_TNUMBER, 5 } };
    CHECK(FocLuaThreads::Signal(iScript, "First"));
    CHECK(FocLuaThreads::Signal(iScript, "Missing", akParams, 1));
    CHECK(FocLuaThreads::Signal(iScript, "Second", akParams, 2));
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "log") == "0 0 1f 1s 0 0 1{4,5} 0 ");
    CHECK(FocLuaThreads::Signal(iScript, "Second", akParams, 2));
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "log") == "0 0 1f 1s 0 0 1{4,5} 0 0 0 ");
}

TEST_CASE_NAMED(FFocLuaSleep, "Unit::FocLuaHost::Stock sleep waits on the mode clock", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    Host kHost;
    const int iScript = NewScript("require('PGBase')\n"
                                  "function main() Sleep(1) woke = GetCurrentTime.Frame() end\n"
                                  "Create_Thread('main')\n");
    REQUIRE(GalacticClock::ModeFrame() == 0);
    for (unsigned int i = 0; i < 75; ++i)
    {
        CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
        if (i == 20)
        {
            GalacticClock::Hold();
        }
        if (i == 65)
        {
            GalacticClock::Release();
        }
        CHECK(Global(iScript, "woke") == "nil");
        Step();
    }
    REQUIRE(GalacticClock::ModeFrame() == 30);
    REQUIRE(GalacticClock::SyncFrame() == 75);
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kRan);
    CHECK(Global(iScript, "woke") == "2.5");
}

TEST_CASE_NAMED(FFocLuaReject, "Unit::FocLuaHost::A rejected engine call ends the script after its pass",
                "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    Host kHost;
    const int iScript = NewScript("function Show(...) return table.getn(arg) end\n"
                                  "function Bad() count = Show(Find_Player('Nobody')) print('bad went on ' .. count)\n"
                                  "  coroutine.yield(true) print('bad again') end\n"
                                  "function Later() print('later ran') end\n"
                                  "Create_Thread('Bad') Create_Thread('Later')\n");
    LogCapture kLog;
    AddExpectedErrorPlain("foclua: Case ends, a call was rejected: Find_Player: there is no faction Nobody");
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kEnded);
    CHECK(kLog.Contains("foclua: bad went on 0"));
    CHECK(!kLog.Contains("later ran"));
    CHECK(!FocLua::State(iScript));
    CHECK(FocLuaThreads::Pump(iScript) == FocLuaThreads::kEnded);
    CHECK(!kLog.Contains("bad again"));

    const int iValues = NewScript("function main() ThreadValue.Set('a', 7) print('kept ' .. ThreadValue('a'))\n"
                                  "  ThreadValue('a', 'b') print('wrong went on') coroutine.yield(true) end\n"
                                  "Create_Thread('main')\n");
    AddExpectedErrorPlain("foclua: Case ends, a call was rejected: ThreadValue expects one string");
    CHECK(FocLuaThreads::Pump(iValues) == FocLuaThreads::kEnded);
    CHECK(kLog.Contains("foclua: kept 7"));
    CHECK(kLog.Contains("foclua: wrong went on"));
}

TEST_CASE_NAMED(FFocLuaHandles, "Unit::FocLuaHost::Equal objects give the same handle", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uKuat = PlanetOf("Kuat");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uUnit = Place(uKuat, uEmpire, "Star_Destroyer");
    Host kHost;
    const int iScript = NewScript("seen = {}\n"
                                  "function Take() first = unit seen[unit] = 'yes' end\n"
                                  "function Look() same = unit == first key = tostring(seen[unit])\n"
                                  "  valid = first.Is_Valid() newvalid = unit.Is_Valid()\n"
                                  "  kind = first.Get_Type() if kind then kind = kind.Get_Name() end\n"
                                  "  owner = first.Get_Owner() if owner then owner = owner.Get_Faction_Name() end\n"
                                  "  place = first.Get_Planet_Location() if place then place = place == FindPlanet('kuat') end\n"
                                  "  unknown = first.No_Such_Member\n"
                                  "  typesame = Find_Object_Type('star_destroyer') == Find_Object_Type('Star_Destroyer') end\n"
                                  "function Pry() meta = tostring(getmetatable(unit)) ok = pcall(function() unit.x = 1 end) end\n"
                                  "function Planets() local all = FindPlanet.Get_All_Planets() n = table.getn(all)\n"
                                  "  newest = all[1].Get_Type().Get_Name() end\n"
                                  "function Names() local kuat = FindPlanet('kuat')\n"
                                  "  itself = kuat.Get_Planet_Location() == kuat\n"
                                  "  id = Find_Player('Empire').Get_ID() plain = Find_Player('Rebel').Get_Name() end\n");
    GiveUnit(iScript, uUnit);
    Call(iScript, "Take");
    GiveUnit(iScript, uUnit);
    Call(iScript, "Look");
    CHECK(Global(iScript, "same") == "true");
    CHECK(Global(iScript, "key") == "yes");
    CHECK(Global(iScript, "valid") == "true");
    CHECK(Global(iScript, "kind") == "STAR_DESTROYER");
    CHECK(Global(iScript, "owner") == "EMPIRE");
    CHECK(Global(iScript, "place") == "true");
    CHECK(Global(iScript, "unknown") == "nil");
    CHECK(Global(iScript, "typesame") == "true");
    Call(iScript, "Pry");
    CHECK(Global(iScript, "meta") == "false");
    CHECK(Global(iScript, "ok") == "false");
    Call(iScript, "Planets");
    CHECK(Global(iScript, "n") == std::to_string(GalacticSim::Planets()));
    std::string sNewest = GalacticSim::PlanetName(GalacticSim::Planets() - 1);
    for (char& ch : sNewest)
    {
        ch = (char)toupper((unsigned char)ch);
    }
    CHECK(Global(iScript, "newest") == sNewest);
    Call(iScript, "Names");
    CHECK(Global(iScript, "itself") == "true");
    CHECK(Global(iScript, "id") == "2");
    CHECK(Global(iScript, "plain") == "Rebel");
    REQUIRE(FocText::Load(0));
    Call(iScript, "Names");
    unsigned int uLength = 0;
    const wchar_t* const pcText = FocText::Find("TEXT_FACTION_REBELS", &uLength);
    REQUIRE(pcText);
    std::string sText;
    for (unsigned int i = 0; i < uLength; ++i)
    {
        sText += (char)pcText[i];
    }
    CHECK(Global(iScript, "plain") == sText);
    FocText::Unload();

    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uUnit);
    kObject.bAlive = false;
    Call(iScript, "Look");
    CHECK(Global(iScript, "valid") == "false");
    CHECK(Global(iScript, "kind") == "nil");
    CHECK(Global(iScript, "owner") == "nil");
    CHECK(Global(iScript, "place") == "nil");

    const unsigned int uOldSerial = kObject.uSerial;
    kObject.bAlive = true;
    kObject.uSerial = uOldSerial + 100000;
    GiveUnit(iScript, uUnit);
    Call(iScript, "Look");
    CHECK(Global(iScript, "same") == "false");
    CHECK(Global(iScript, "key") == "nil");
    CHECK(Global(iScript, "valid") == "false");
    CHECK(Global(iScript, "newvalid") == "true");
    CHECK(Global(iScript, "owner") == "nil");
    kObject.uSerial = uOldSerial;
}

TEST_CASE_NAMED(FFocLuaShared, "Unit::FocLuaHost::Shared values keep only the values", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uUnit = Place(PlanetOf("Kuat"), PlayerOf("Empire"), "Star_Destroyer");
    Host kHost;
    const int iWriter = NewScript("function Write() local list = {1, 'two', false, {4, 5}} GlobalValue.Set('list', list) list[1] = 9\n"
                                  "  GlobalValue.Set('keyed', {alpha = 7}) local t = {3} GlobalValue.Set('twice', {t, t})\n"
                                  "  GlobalValue.Set('plain', 12.5) GlobalValue.Set('gone', 1) GlobalValue.Set('gone', nil)\n"
                                  "  GlobalValue.Set('units', {unit}) end\n"
                                  "function Direct() GlobalValue.Set('unit', unit) end\n");
    const int iReader = NewScript("function Read() local l = GlobalValue.Get('list')\n"
                                  "  list = l[1] .. l[2] .. tostring(l[3]) .. l[4][1] .. l[4][2] l[1] = 50\n"
                                  "  again = GlobalValue.Get('list')[1] local k = GlobalValue.Get('keyed')\n"
                                  "  keyed = tostring(k.alpha) .. k[1] local t = GlobalValue.Get('twice')\n"
                                  "  twice = table.getn(t) .. table.getn(t[1]) .. table.getn(t[2])\n"
                                  "  plain = GlobalValue.Get('plain') gone = GlobalValue.Get('gone')\n"
                                  "  local u = GlobalValue.Get('units')[1] equal = u == unit valid = u.Is_Valid() end\n");
    GiveUnit(iWriter, uUnit);
    GiveUnit(iReader, uUnit);
    Call(iWriter, "Write");
    Call(iReader, "Read");
    CHECK(Global(iReader, "list") == "1twofalse45");
    CHECK(Global(iReader, "again") == "1");
    CHECK(Global(iReader, "keyed") == "nil7");
    CHECK(Global(iReader, "twice") == "210");
    CHECK(Global(iReader, "plain") == "12.5");
    CHECK(Global(iReader, "gone") == "nil");
    CHECK(Global(iReader, "equal") == "true");
    CHECK(Global(iReader, "valid") == "true");
    GalacticSim::EditObject(uUnit).bAlive = false;
    Call(iReader, "Read");
    CHECK(Global(iReader, "valid") == "false");
    AddExpectedErrorPlain("a call was rejected: GlobalValue.Set unit: an engine object is not a value");
    CHECK(FocLua::CallGlobal(iWriter, "Direct").bExit);
}

TEST_CASE_NAMED(FFocLuaRandom, "Unit::FocLuaHost::Game random uses the sim stream", "[EngineFilter]")
{
    Host kHost;
    const int iScript = NewScript("function Plain() v = GameRandom() end\n"
                                  "function Float() v = GameRandom.Get_Float() end\n"
                                  "function Free() v = GameRandom.Free_Random(0, 32766) end\n"
                                  "function Equal() v = GameRandom(5, 5) + GameRandom.Get_Float(2, 2) end\n"
                                  "function Swapped() v = GameRandom(1, 0) end\n"
                                  "function Spread() low, high = 99, -99 for i = 1, 200 do v = GameRandom(7, 3)\n"
                                  "  if v < low then low = v end if v > high then high = v end end end\n"
                                  "function Wrong() v = GameRandom('x') end\n");
    GalacticRandom::Seed(7);
    GalacticRandom::Next();
    const unsigned int uSecond = GalacticRandom::Next();
    GalacticRandom::Seed(7);
    Call(iScript, "Float");
    CHECK(GalacticRandom::Draws() == 1);
    Call(iScript, "Float");
    CHECK(GalacticRandom::Draws() == 2);
    CHECK(fabs(atof(Global(iScript, "v").c_str()) - uSecond / 32767.0) < 1e-12);
    Call(iScript, "Swapped");
    CHECK(GalacticRandom::Draws() == 3);
    const unsigned int uBefore = GalacticRandom::Draws();
    Call(iScript, "Equal");
    CHECK(Global(iScript, "v") == "7");
    CHECK(GalacticRandom::Draws() == uBefore);
    GalacticRandom::Seed(11);
    unsigned int uCopy = GalacticRandom::Next();
    const unsigned int uDraws = uCopy > 32766 ? 2 : 1;
    uCopy = uCopy > 32766 ? GalacticRandom::Next() : uCopy;
    GalacticRandom::Seed(11);
    Call(iScript, "Plain");
    CHECK(Global(iScript, "v") == std::to_string(uCopy));
    CHECK(GalacticRandom::Draws() == uDraws);
    GalacticRandom::Seed(11);
    Call(iScript, "Free");
    CHECK(Global(iScript, "v") == std::to_string(uCopy));
    Call(iScript, "Spread");
    CHECK(Global(iScript, "low") == "3");
    CHECK(Global(iScript, "high") == "7");
    AddExpectedErrorPlain("a call was rejected: GameRandom expects numbers");
    const unsigned int uRejected = GalacticRandom::Draws();
    CHECK(FocLua::CallGlobal(iScript, "Wrong").bExit);
    CHECK(GalacticRandom::Draws() > uRejected);
}

TEST_CASE_NAMED(FFocLuaScoringDraws, "Unit::FocLuaHost::Stock scoring draws nothing", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    Host kHost;
    LogCapture kLog;
    const unsigned int uDraws = GalacticRandom::Draws();
    const unsigned int uState = GalacticRandom::State();
    REQUIRE(FocLuaScoring::Open("Sandbox_Gateways_Rebel"));
    for (unsigned int i = 0; i < 9 * 301 + 1; ++i)
    {
        GalacticScoring::Service();
        REQUIRE(GalacticClock::Admit((long long)GalacticClock::PeriodMs() * 1000));
        GalacticClock::EndFrame();
    }
    FocLuaScoring::Close();
    CHECK(kLog.Contains("0 battles, 10 pumps of main"));
    CHECK(GalacticRandom::Draws() == uDraws);
    CHECK(GalacticRandom::State() == uState);
}

TEST_CASE_NAMED(FFocLuaNested, "Unit::FocLuaHost::One nested evaluator entry is allowed", "[EngineFilter]")
{
    const size_t uInnerLoops = 100000;
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    Host kHost;
    Step();
    const std::string sEvaluator = "function Eval() GlobalValue.Set('id', GetThreadID()) for i = 1, 100000 do end end\n"
                                   "function Deeper() return Nest(other, 'Eval') end\n"
                                   "function Own() back = Nest(other, 'Eval') end\n"
                                   "function Spin() while true do end end\n"
                                   "function Leave() _ScriptExit() end\n";
    const int iOther = NewNestScript(sEvaluator, FocLua::kKindEvaluator);
    const int iInner = NewNestScript("other = " + std::to_string(iOther) + "\n" + sEvaluator, FocLua::kKindEvaluator);
    const std::string sOuter = "inner = " + std::to_string(iInner) + "\n"
                               "function main() before = GetThreadID() first = Nest(inner, 'Eval')\n"
                               "  id = GlobalValue.Get('id') after = GetThreadID() coroutine.yield(true)\n"
                               "  second = Nest(inner, 'Deeper') left = Nest(inner, 'Leave') coroutine.yield(true) end\n"
                               "function Spin() Nest(other, 'Spin') reached = 1 end\n"
                               "Create_Thread('main')\n";
    const int iOuter = NewNestScript("other = " + std::to_string(iOther) + "\n" + sOuter, FocLua::kKindStory);
    const size_t uStory = FocLua::FrameUsed(FocLua::kShareStory);
    const size_t uAi = FocLua::FrameUsed(FocLua::kShareAi);
    CHECK(FocLuaThreads::Pump(iOuter) == FocLuaThreads::kRan);
    CHECK(Global(iOuter, "before") == "0");
    CHECK(Global(iOuter, "first") == "0");
    CHECK(Global(iOuter, "id") == "-1");
    CHECK(Global(iOuter, "after") == "0");
    CHECK(FocLua::FrameUsed(FocLua::kShareStory) - uStory >= uInnerLoops);
    CHECK(FocLua::FrameUsed(FocLua::kShareAi) == uAi);

    AddExpectedErrorPlain("foclua: Eval refused, an entry of Case is running", EAutomationExpectedMessageFlags::Contains,
                          2);
    CHECK(FocLuaThreads::Pump(iOuter) == FocLuaThreads::kRan);
    CHECK(Global(iOuter, "second") == "0");
    CHECK(Global(iOuter, "left") == "0");
    CHECK(FocLua::CallGlobal(iInner, "Eval").bExit);

    const int iSelf = NewNestScript(sEvaluator, FocLua::kKindEvaluator);
    SetNumber(iSelf, "other", iSelf);
    Call(iSelf, "Own");
    CHECK(Global(iSelf, "back") == "1");

    Step();
    const FocLua::Result kSpin = FocLua::CallGlobal(iOuter, "Spin");
    CHECK(kSpin.bBudget);
    CHECK(Global(iOuter, "reached") == "nil");
    CHECK(FocLua::FrameUsed(FocLua::kShareStory) <= FocLua::kBudget);
    CHECK(FocLua::GetPeaks().uNested == 2);
}

TEST_CASE_NAMED(FFocLuaHostile, "Unit::FocLuaHost::A hostile script hits every limit", "[EngineFilter]")
{
    struct Attack
    {
        const char* pcName;
        const char* pcScript;
        unsigned int uPumps;
        const char* pcLog;
        int iErrors;
        bool bEnds;
    };
    const Attack akAttacks[] = {
        { "endless main thread", "function main() while true do end end Create_Thread('main')", 1, "foclua budget: Case pump",
          0, true },
        { "endless second thread",
          "function a() end function b() while true do end end Create_Thread('a') Create_Thread('b')", 1,
          "foclua budget: Case pump", 0, true },
        { "budget stop caught by pcall",
          "function s() while true do end end function main() while true do pcall(s) end end Create_Thread('main')", 1,
          "foclua budget: Case pump", 0, true },
        { "thread flood", "function f() end for i = 1, 1000 do Create_Thread('f') end", 0,
          "Create_Thread: the script has made 256 threads", 1, true },
        { "print as a thread", "Create_Thread('print')", 0, "print is not a script function", 1, true },
        { "string format as a thread", "fmt = string.format Create_Thread('fmt')", 0, "fmt is not a script function", 1,
          true },
        { "engine function as a thread", "Create_Thread('GetThreadID')", 0, "GetThreadID is not a script function", 1,
          true },
        { "callable table as a thread", "t = setmetatable({}, {__call = print}) Create_Thread('t')", 0,
          "t is not a script function", 1, true },
        { "function replaced before its restart", "function f() f = print return true end Create_Thread('f')", 2,
          "thread 0 f: it is no longer a script function", 1, false },
        { "print in a coroutine", "function main() w = coroutine.wrap(print) w() end Create_Thread('main')", 1,
          "Lua function expected", 1, false },
        { "string doubling", "s = 'x' while true do s = s .. s end", 0, "foclua budget: Case main chunk", 0, true },
        { "a long weighted list", "WeightedTypeList.Create().Parse(string.rep('a,1,', 100000))", 0,
          "foclua budget: Case main chunk", 0, true },
        { "a weighted text of spaces",
          "s = string.rep(' ', 65536) w = WeightedTypeList.Create() for i = 1, 1000 do n = i w.Parse(s) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "a weighted table of refused entries",
          "t = {} for i = 1, 10000 do t[i] = true end w = WeightedTypeList.Create() for i = 1, 2000 do n = "
          "i w.Parse(t) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "a weighted name that is long",
          "t = {string.rep('x', 65536)} w = WeightedTypeList.Create() for i = 1, 1000 do n = i w.Parse(t) "
          "end",
          0, "foclua budget: Case main chunk", 0, true },
        { "a weighted list filled by the script",
          "w = WeightedTypeList.Create() for i = 1, 20000 do w.kinds[i] = 1 end for i = 1, 2000 do n = i "
          "w.kinds[20001] = nil w.Parse('a,1') end",
          0, "foclua budget: Case main chunk", 0, true },
        { "shared names with one hash",
          "k = {string.rep('x', 3068)} for b = 1, 8 do local p = b == 1 and {'bgwzx', 'b16cd'} or b == 2 "
          "and {'axyao', 'a0kia'} or {'ajpfo', 'a2rja'} local m = {} for i, s in ipairs(k) do for j = 1, 2 "
          "do m[(i - 1) * 2 + j] = s .. string.rep('x', 124) .. p[j] end end k = m end for i, s in "
          "ipairs(k) do n = i GlobalValue.Set(s, i) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "a character class against a long text",
          "s = string.rep('a', 10000) p = '[' .. string.rep('b', 10000) .. 'a]*' n = string.find(s, p)",
          0, "foclua budget: Case main chunk", 0, true },
        { "a long class without an end",
          "p = '[' .. string.rep('b', 65536) for i = 1, 1000 do n = i pcall(string.gsub, 'a', p, '') end",
          0, "foclua budget: Case main chunk", 0, true },
        { "a long run of format flags",
          "p = '%' .. string.rep('-', 65536) for i = 1, 1000 do n = i pcall(string.format, p, 1) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "number keys with one hash",
          "t = {} for i = 0, 9999 do n = i t[4503599627370496 + i * 4294967296 + 1000000 - i - 1] = i end",
          0, "foclua budget: Case main chunk", 0, true },
        { "long strings with one hash",
          "t = {} s, e = string.rep('x', 4000), string.rep('y', 50) for i = 1, 400 do n = i t[i] = s .. "
          "string.format('%04d', i) .. e end",
          0, "foclua budget: Case main chunk", 0, true },
        { "collections over a large table",
          "t = {} for i = 1, 100000 do t[i] = i end for i = 1, 200 do n = i collectgarbage() end",
          0, "foclua budget: Case main chunk", 0, true },
        { "a long chunk name",
          "s = string.rep('n', 1048576) for i = 1, 100 do n = i loadstring('return 1', s) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "errors over many globals",
          "for i = 1, 20000 do _G['g' .. i] = i end for i = 1, 3000 do n = i pcall(string.rep) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "errors after much code",
          "f = loadstring('if q then ' .. string.rep('a = 1 ', 20000) .. 'end return x.y') for i = 1, 1000 "
          "do n = i pcall(f) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "a long chain of elseif",
          "n = loadstring('if a then ' .. string.rep('elseif a then ', 10000) .. 'end')",
          0, "foclua budget: Case main chunk", 0, true },
        { "results copied at every return",
          "t = {} for i = 1, 1000 do t[i] = i end function r(d) if d == 0 then return unpack(t) end return "
          "d, r(d - 1) end for i = 1, 200 do n = i r(150) end",
          0, "foclua budget: Case main chunk", 0, true },
        { "growing table", "t = {} n = 0 while true do n = n + 1 t[n] = {} end", 0, "foclua budget: Case main chunk",
          0, true },
        { "Lua recursion", "function r() return 1 + r() end r()", 0, "stack overflow", 2, false },
        { "recursion through pcall", "function r() pcall(r) end r()", 0, 0, 0, false },
        { "recursion through a metamethod",
          "t = setmetatable({}, {__index = function(a, k) return a[k .. 'x'] end}) v = t.a", 0, "stack overflow", 0,
          false },
        { "yield in a metamethod",
          "t = setmetatable({}, {__index = function() coroutine.yield(true) end}) function main() local v = t.a end "
          "Create_Thread('main')",
          1, "attempt to yield across metamethod/C-call boundary", 1, false },
        { "shared names", "for i = 1, 5000 do GlobalValue.Set('name' .. i, i) end", 0, "there are 4096 names already", 1,
          true },
        { "shared depth", "t = {} for i = 1, 8 do t = {t} end GlobalValue.Set('deep', t)", 0,
          "its tables are nested too deeply", 1, true },
        { "shared entries", "t = {} for i = 1, 4097 do t[i] = i end GlobalValue.Set('wide', t)", 0,
          "it has too many entries", 1, true },
        { "io", "io.open('x')", 0, "attempt to index global `io'", 1, false },
        { "os", "os.execute('x')", 0, "attempt to index global `os'", 1, false },
        { "required path", "require('..\\\\AI\\\\x')", 0, "module '..\\AI\\x' not found", 1, false },
        { "required drive", "require('C:x')", 0, "module 'C:x' not found", 1, false },
        { "required device", "require('CON')", 0, "module 'CON' not found", 1, false },
        { "run file path", "dofile('Data\\\\Scripts\\\\Library\\\\PGBase.lua')", 0, "cannot read Data", 1, false },
        { "run file parent", "dofile('..')", 0, "cannot read ..", 1, false },
    };
    Overlay kOverlay;
    kOverlay.Write("PGAICommands.lua",
                   "function Base_Definitions() local s = string.rep('x', 65536) EnemyContrastTypes = {}\n"
                   "FriendlyContrastTypes = {} for i = 1, 2000 do EnemyContrastTypes[i] = s\n"
                   "FriendlyContrastTypes[i] = {} end end\n",
                   "Scripts\\Library");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    for (unsigned int i = 0; i < sizeof(akAttacks) / sizeof(akAttacks[0]); ++i)
    {
        const Attack& kAttack = akAttacks[i];
        CAPTURE(kAttack.pcName);
        Host kHost;
        Step();
        LogCapture kLog;
        if (kAttack.iErrors)
        {
            AddExpectedErrorPlain(kAttack.pcLog, EAutomationExpectedMessageFlags::Contains, kAttack.iErrors);
        }
        FocLua::Result kResult = {};
        const int iScript = NewScript(kAttack.pcScript, FocLua::kKindStory, &kResult);
        for (unsigned int p = 0; p < kAttack.uPumps; ++p)
        {
            Step();
            FocLuaThreads::Pump(iScript);
        }
        if (kAttack.pcLog)
        {
            CHECK(kLog.Count(kAttack.pcLog) == 1);
        }
        printf("hostile %s: %u units, n %s\n", kAttack.pcName, (unsigned int)FocLua::GetPeaks().uEntry,
               FocLua::State(iScript) ? Global(iScript, "n").c_str() : "-");
        CHECK(FocLua::GetPeaks().uEntry <= FocLua::kBudget);
        CHECK((!FocLua::State(iScript) || FocLua::CallGlobal(iScript, "none").bExit) == kAttack.bEnds);
        Step();
        const int iFresh = NewScript("function main() ran = 1 coroutine.yield(true) end Create_Thread('main')");
        CHECK(FocLuaThreads::Pump(iFresh) == FocLuaThreads::kRan);
        CHECK(Global(iFresh, "ran") == "1");
    }
    CheckHostTables();
    Host kHost;
    LogCapture kLog;
    AddExpectedErrorPlain("EnemyContrastTypes is not a list", EAutomationExpectedMessageFlags::Contains, 1);
    CHECK_FALSE(FocLuaContrast::Load());
    CHECK(kLog.Count("foclua budget:") == 1);
}

TEST_CASE_NAMED(FFocLuaFullHeap, "Unit::FocLuaHost::A full script heap ends the script only", "[EngineFilter]")
{
    const unsigned int uSpare = 16u * 1024u * 1024u;
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    Host kHost;
    Step();
    const int iFull = NewScript("list = {} for i = 1, 600 do list[i] = i end piece = string.rep('x', 65536)\n"
                                "function wait() coroutine.yield() end co = coroutine.create(wait)\n"
                                "function strings() for i = 1, 40 do n = n + 1 keep = {keep, piece .. string.rep('x', n)} end end\n"
                                "function cells() while true do keep = {keep} end end\n"
                                "function many() coroutine.resume(co, unpack(list)) end\n"
                                "n = 0 pumps = 0\n"
                                "function main() pumps = pumps + 1\n"
                                "  if not full and not pcall(strings) then pcall(cells) full = true end\n"
                                "  if full then pcall(many) pcall(cells) end return true end\n"
                                "Create_Thread('main')");
    RedHeapSlot& rSlot = gRedHeapSlots[GameMemory::FocLuaHeap];
    rSlot.cap = (unsigned int)rSlot.used + uSpare;
    unsigned int uLeast = uSpare;
    AddExpectedErrorPlain("foclua error: Case host entry status 4");
    for (unsigned int i = 0; i < 20; ++i)
    {
        Step();
        FocLuaThreads::Pump(iFull);
        const unsigned int uFree = rSlot.cap - (unsigned int)rSlot.used;
        uLeast = uFree < uLeast ? uFree : uLeast;
    }
    CHECK(uLeast < 1024);
    CHECK(!FocLua::State(iFull));
    Step();
    const int iFresh = NewScript("function main() ran = 1 coroutine.yield(true) end Create_Thread('main')");
    CHECK(FocLuaThreads::Pump(iFresh) == FocLuaThreads::kRan);
    CHECK(Global(iFresh, "ran") == "1");
}

TEST_CASE_NAMED(FFocLuaPrinted, "Unit::FocLuaHost::A printed object shows its serial", "[EngineFilter]")
{
    Host kHost;
    const std::string sScript = "function f() end local a, b = {}, {}\n"
                                "text = tostring(a) .. ' ' .. tostring(b) .. ' ' .. tostring(f) .. ' ' .. tostring(print)\n"
                                "  .. ' ' .. tostring(GameRandom) .. ' ' .. tostring(coroutine.create(f))\n"
                                "same = tostring(a) == tostring(a) and tostring(a) ~= tostring(b)\n"
                                "local ok, why = pcall(string.format, '%s', a) fault = why\n"
                                "ok, percent = pcall(string.format, '%')\n";
    const int iFirst = NewScript(sScript);
    const int iSecond = NewScript(sScript);
    const std::string sText = Global(iFirst, "text");
    unsigned int auSerial[6] = {};
    CHECK(sscanf(sText.c_str(), "table: %8X table: %8X function: %8X function: %8X userdata: %8X thread: %8X",
                 &auSerial[0], &auSerial[1], &auSerial[2], &auSerial[3], &auSerial[4], &auSerial[5]) == 6);
    CHECK(sText.size() == 15 + 1 + 15 + 1 + 18 + 1 + 18 + 1 + 18 + 1 + 16);
    CHECK(auSerial[1] == auSerial[0] + 1);
    CHECK(auSerial[5] < 0x10000);
    CHECK(Global(iSecond, "text") == sText);
    CHECK(Global(iFirst, "same") == "true");
    CHECK(Global(iFirst, "fault") == Global(iSecond, "fault"));
    CHECK(Global(iFirst, "percent").find("invalid option to `format'") != std::string::npos);
    printf("printed: %s | %s\n", sText.c_str(), Global(iFirst, "fault").c_str());
}

TEST_CASE_NAMED(FFocLuaLate, "Unit::FocLuaHost::Late script calls wait in order", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("GameScoring.lua",
                   "ServiceRate = 0\n"
                   "TacticalTeamKillStatsTable = { {} } death_index = 1\n"
                   "function Add(s) GlobalValue.Set('order', (GlobalValue.Get('order') or '') .. s .. ' ') end\n"
                   "function Reset_Tactical_Stats() Add('reset') TacticalTeamKillStatsTable = { {} } end\n"
                   "function Galactic_Unit_Destroyed_Event(object, killer)\n"
                   "  if GlobalValue.Get('spin') then while true do end end\n"
                   "  local type = object.Get_Game_Scoring_Type() local id = object.Get_Owner().Get_ID()\n"
                   "  Add('dead:' .. type.Get_Name() .. ':' .. object.Get_Owner().Get_Faction_Name() .. ':' .. tostring(object.Is_Valid()))\n"
                   "  local all = TacticalTeamKillStatsTable[1] if not all[id] then all[id] = {} end\n"
                   "  if not all[id][type] then all[id][type] = {kills = 0} end\n"
                   "  all[id][type].kills = all[id][type].kills + 1 end\n"
                   "function Galactic_Planet_Faction_Change(planet) Add('owner:' .. planet.Get_Owner().Get_Faction_Name()) end\n"
                   "function Get_Game_Stat_For_Control_ID() Add('stat') return 0.5 end\n"
                   "function main() while true do Add('pump') if GlobalValue.Get('burn') then for i = 1, 5100000 do end end\n"
                   "  coroutine.yield(true) end end\n",
                   "Scripts\\Miscellaneous");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uKuat = PlanetOf("Kuat");
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uUnit = Place(uKuat, uEmpire, "Star_Destroyer");
    Host kHost;
    REQUIRE(FocLuaContrast::Load());
    REQUIRE(FocLuaScoring::Open("Sandbox_Gateways_Rebel"));
    Step();
    const int iStory = NewNestScript("function Read() order = GlobalValue.Get('order') GlobalValue.Set('order', nil) end\n"
                                     "function Kill() GlobalValue.Set('order', 'in ') Report()\n"
                                     "  GlobalValue.Set('order', GlobalValue.Get('order') .. 'out ') end\n"
                                     "function Burn(on) GlobalValue.Set('burn', true) end\n"
                                     "function Cool(on) GlobalValue.Set('burn', nil) end\n"
                                     "function Spin(on) GlobalValue.Set('spin', true) end\n"
                                     "function main() while true do coroutine.yield(true) end end Create_Thread('main')\n",
                                     FocLua::kKindStory);
    Call(iStory, "Read");

    const std::string sBurner = "function Burn() for i = 1, 5100000 do end end\n";
    const int iScoringBurner = NewScript(sBurner, FocLua::kKindScoring);
    Call(iScoringBurner, "Burn");
    CHECK(!FocLua::FrameOpen(FocLua::kShareScoring));
    GalacticScoring::BattleStart(uKuat);
    GalacticScoring::UnitDestroyed(uUnit, TypeOf("Star_Destroyer"), (int)uEmpire, (int)uRebel, uKuat);
    const int iOwner = GalacticSim::Planet(uKuat).iOwner;
    GalacticSim::EditPlanet(uKuat).iOwner = (int)uRebel;
    GalacticScoring::PlanetFactionChange(uKuat, (int)uRebel, iOwner);
    GalacticSim::EditPlanet(uKuat).iOwner = iOwner;
    GalacticAbilities::Consume(uUnit, uKuat);
    REQUIRE(!GalacticSim::Live(uUnit));
    GalacticScoring::Service();
    double dValue = 0;
    char acText[64];
    CHECK(FocLuaScoring::StatForControl((int)uRebel, "X", &dValue, acText, sizeof(acText)) == FocLuaScoring::kStatLater);
    CHECK(FocLuaThreads::Pump(iStory) == FocLuaThreads::kRan);
    Call(iStory, "Read");
    CHECK(Global(iStory, "order") == "nil");
    Step();
    CHECK(FocLuaScoring::StatForControl((int)uRebel, "X", &dValue, acText, sizeof(acText)) == FocLuaScoring::kStatOk);
    CHECK(dValue == 0.5);
    Call(iStory, "Read");
    CHECK(Global(iStory, "order") == "reset dead:STAR_DESTROYER:EMPIRE:true owner:REBEL dead:STAR_DESTROYER:EMPIRE:true pump stat ");

    suReported = uUnit;
    Call(iStory, "Kill");
    Call(iStory, "Read");
    CHECK(Global(iStory, "order") == "in out dead:STAR_DESTROYER:EMPIRE:true ");

    const int iPlan = NewScript(sBurner, FocLua::kKindPlan);
    Call(iPlan, "Burn");
    CHECK(!FocLua::FrameOpen(FocLua::kShareAi));
    GalacticScoring::BattleStart(uKuat);
    CHECK(FocLuaThreads::Pump(iStory) == FocLuaThreads::kRan);
    CHECK(FocLuaThreads::Pump(iPlan) == FocLuaThreads::kWaits);
    Call(iStory, "Read");
    CHECK(Global(iStory, "order") == "reset ");

    Call(iStory, "Burn");
    const unsigned int uBattle = Fight(EmpirePlanet(0), uRebel, 12);
    REQUIRE(GalacticConflicts::Summaries() == 1);
    CHECK(GalacticConflicts::SummaryAt(0).bWaiting);
    CHECK(GalacticConflicts::SummaryAt(0).auKinds[0] + GalacticConflicts::SummaryAt(0).auKinds[1] == 0);
    GalacticConflicts::SummaryClosed(GalacticConflicts::SummaryAt(0).uSerial);
    REQUIRE(GalacticConflicts::Summaries() == 1);
    Call(iStory, "Cool");
    Step();
    CHECK(!GalacticConflicts::SummaryAt(0).bWaiting);
    CHECK(SummaryLosses() == GalacticConflicts::RecordAt(uBattle).uDeaths);
    GalacticConflicts::SummaryClosed(GalacticConflicts::SummaryAt(0).uSerial);
    REQUIRE(GalacticConflicts::Summaries() == 0);

    Call(iStory, "Burn");
    Fight(EmpirePlanet(1), uRebel, 12);
    REQUIRE(GalacticConflicts::Summaries() == 1);
    CHECK(GalacticConflicts::SummaryAt(0).bWaiting);
    Call(iStory, "Spin");
    LogCapture kLog;
    AddExpectedErrorPlain("focscoring: Galactic_Unit_Destroyed_Event: budget");
    Step();
    CHECK(kLog.Contains("focscoring: the scoring script has ended"));
    CHECK(!GalacticConflicts::SummaryAt(0).bWaiting);
    CHECK(SummaryLosses() == 0);
    CHECK(FocLuaScoring::StatForControl((int)uRebel, "X", &dValue, acText, sizeof(acText)) ==
          FocLuaScoring::kStatFailed);
}

TEST_CASE_NAMED(FFocLuaLargeBattle, "Unit::FocLuaHost::A large battle fits the scoring share", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    Host kHost;
    REQUIRE(FocLuaContrast::Load());
    REQUIRE(FocLuaScoring::Open("Sandbox_Gateways_Rebel"));
    Step();
    const unsigned int uRecord = Fight(EmpirePlanet(0), PlayerOf("Rebel"), 240);
    const GalacticConflicts::BattleRecord& kRecord = GalacticConflicts::RecordAt(uRecord);
    const unsigned int uUnits = kRecord.kBattle.uCount;
    const size_t uUsed = FocLua::FrameUsed(FocLua::kShareScoring);
    REQUIRE(uUnits >= 300);
    REQUIRE(kRecord.uDeaths > 0);
    printf("large battle: %u units, %u destroyed, scoring units %u of %u, %u per destroyed unit, peak %u\n", uUnits,
           kRecord.uDeaths, (unsigned int)uUsed, (unsigned int)FocLua::kShareBudget,
           (unsigned int)(uUsed / kRecord.uDeaths), (unsigned int)FocLua::GetPeaks().auShare[FocLua::kShareScoring]);
    CHECK(FocLua::GetPeaks().uScoringCalls == 0);
    REQUIRE(GalacticConflicts::Summaries() == 1);
    CHECK(!GalacticConflicts::SummaryAt(0).bWaiting);
    const unsigned int uStation = kRecord.kResult.uStationOld != kRecord.kResult.uStationNew ? 1 : 0;
    CHECK(SummaryLosses() == kRecord.uDeaths + uStation);
    FocLuaScoring::Close();
}

namespace
{
const char* const kpcStory = "Test.xml";

class StoryHost
{
public:
    StoryHost()
    {
        REQUIRE(FocLua::Open());
        FocLuaStory::Open();
    }

    ~StoryHost()
    {
        FocLuaStory::Close();
        FocLua::Close();
        EawSetLogSink(0);
    }
};

std::string StoryEvent(const std::string& sName, const std::string& sType, const std::string& sRest)
{
    return "<Event Name=\"" + sName + "\"><Event_Type>" + sType + "</Event_Type>" + sRest + "</Event>\n";
}

std::string Field(const std::string& sName, const std::string& sValue)
{
    return "<" + sName + ">" + sValue + "</" + sName + ">";
}

std::string Elapsed(const std::string& sName, const std::string& sSeconds, const std::string& sRest = "")
{
    return StoryEvent(sName, "STORY_ELAPSED", Field("Event_Param1", sSeconds) + sRest);
}

std::string Heard(const std::string& sName, const std::string& sText, const std::string& sRest = "")
{
    return StoryEvent(sName, "STORY_AI_NOTIFICATION", Field("Event_Param2", sText) + sRest);
}

std::string Gives(const std::string& sType, const std::string& sFirst, const std::string& sSecond = "")
{
    return Field("Reward_Type", sType) + Field("Reward_Param1", sFirst) + Field("Reward_Param2", sSecond);
}

void WriteStory(Overlay& kOverlay, const std::string& sScript, const std::string& sEvents,
                const std::string& sOthers = "", const std::string& sName = "Case_Story")
{
    kOverlay.Write("Case_Story.lua", sScript, "Scripts\\Story");
    kOverlay.Write("Test_Plots.xml", "<Story>" + Field("Lua_Script", sName) + Field("Active_Plot", kpcStory) + sOthers +
                                         "</Story>");
    kOverlay.Write(kpcStory, "<Story>" + sEvents + "</Story>");
}

int StoryScript()
{
    return GalacticStory::PlotNamed(kpcStory)->iScript;
}

const GalacticStory::Event& StoryRow(const char* pcEvent, const char* pcPlot = kpcStory)
{
    const unsigned int uEvent = GalacticStory::FindEvent(*GalacticStory::PlotNamed(pcPlot), pcEvent);
    REQUIRE(uEvent != GalacticStory::kNone);
    return GalacticStory::EventAt(uEvent);
}

void ForwardLine(const char*, const char* pcLine)
{
    LOG(LogEaw, Inform, "%s", pcLine);
}

int FlipPlanet(FocLua_State*)
{
    GalacticPolitics::ForceOwner(PlanetOf("Kuat"), (int)PlayerOf("Rebel"), 100.0f);
    return 0;
}

int BindFlip(FocLua_State* L)
{
    FocLuaRegistry::SetObject(L, "Flip", FlipPlanet, 0, 0);
    return 0;
}

int SetTextGlobal(FocLua_State* L)
{
    FocLua::Api().pushstring(L, "text");
    FocLua::Api().pushstring(L, static_cast<const char*>(FocLua::HostData()));
    FocLua::Api().rawset(L, FOCLUA_GLOBALSINDEX);
    return 0;
}

int siBurner;

void BurnShare()
{
    if (siBurner)
    {
        Call(siBurner, "Burn");
    }
}

const GalacticScoring::Hooks skBurnHooks = { 0, 0, 0, 0, 0, BurnShare, 0, 0 };

const char* const kpcIdle = "ServiceRate = 0 function main() while true do coroutine.yield(true) end end\n";
}

TEST_CASE_NAMED(FFocLuaStoryRate, "Unit::FocLuaStory::A plot script starts after scoring and keeps its rate",
                "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("GameScoring.lua", "function Game_Mode_Starting_Event() GlobalValue.Set('map', 'kept') end\n",
                   "Scripts\\Miscellaneous");
    WriteStory(kOverlay,
               "ServiceRate = 0.2 pumps = 0 map = GlobalValue.Get('map')\n"
               "function main() while true do pumps = pumps + 1 coroutine.yield(true) end end\n",
               Elapsed("LATE", "1"));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Host kHost;
    REQUIRE(FocLuaScoring::Open("Sandbox_Gateways_Rebel"));
    FocLuaStory::Open();
    const int iScript = StoryScript();
    REQUIRE(iScript > 0);
    CHECK(Global(iScript, "map") == "kept");
    CHECK(Global(iScript, "pumps") == "0");
    std::string sFrames;
    std::string sBefore = "0";
    for (unsigned int i = 0; i < 20; ++i)
    {
        Step();
        const std::string sNow = Global(iScript, "pumps");
        sFrames += sNow != sBefore ? std::to_string(i) + " " : "";
        sBefore = sNow;
    }
    CHECK(sFrames == "0 6 12 18 ");
    FocLuaStory::Close();
    FocLuaScoring::Close();
}

TEST_CASE_NAMED(FFocLuaStoryPaused, "Unit::FocLuaStory::A paused galaxy still services the script", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteStory(kOverlay,
               "ServiceRate = 0.2 pumps = 0\n"
               "function main() while true do pumps = pumps + 1 now = GetCurrentTime() coroutine.yield(true) end end\n",
               Elapsed("LATE", "9"));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    StoryHost kHost;
    Step(31);
    const int iPumps = std::stoi(Global(StoryScript(), "pumps"));
    REQUIRE(GalacticClock::SetUserPause(true));
    Step(7);
    const std::string sNow = Global(StoryScript(), "now");
    Step(60);
    CHECK(GalacticClock::ModeFrame() == 31);
    CHECK(Global(StoryScript(), "now") == sNow);
    CHECK(std::stoi(Global(StoryScript(), "pumps")) >= iPumps + 9);
    GalacticClock::SetUserPause(false);
    Step(10);
    CHECK(Global(StoryScript(), "now") != sNow);
}

TEST_CASE_NAMED(FFocLuaStoryOrder, "Unit::FocLuaStory::The script is called before mark and reward", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteStory(kOverlay,
               "require('PGStoryMode')\n"
               "local stock = Story_Event_Trigger\n"
               "function Story_Event_Trigger(name) print('call ' .. name) stock(name) end\n"
               "function Definitions() StoryModeEvents = { FIRST = State_First, SECOND = State_Second } end\n"
               "function State_First(message) if message == OnEnter then print('entered FIRST') end end\n"
               "function State_Second(message) if message == OnEnter then print('entered SECOND') end end\n",
               Elapsed("FIRST", "1", Gives("CREDITS", "100")) + Elapsed("SECOND", "1", Gives("CREDITS", "200")));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    StoryHost kHost;
    REQUIRE(StoryScript() > 0);
    LogCapture kLog;
    EawSetLogSink(ForwardLine);
    Step(60);
    const bool bFirst = kLog.IndexOf("call FIRST") < kLog.IndexOf("call SECOND");
    const std::string sFirst = bFirst ? "FIRST" : "SECOND";
    const std::string sSecond = bFirst ? "SECOND" : "FIRST";
    REQUIRE(kLog.Count("call ") == 2);
    for (const std::string& sName : { sFirst, sSecond })
    {
        const int iCall = kLog.IndexOf(("call " + sName).c_str());
        const int iMark = kLog.IndexOf(("Test.xml " + sName + " by event").c_str());
        const int iReward = kLog.IndexOf((sName + " Rebel " + (sName == "FIRST" ? "100" : "200")).c_str());
        CHECK(iCall >= 0);
        CHECK(iMark == iCall + 1);
        CHECK(iReward == iMark + 1);
    }
    CHECK(kLog.Count(("entered " + sFirst).c_str()) == 1);
    CHECK(kLog.Count(("entered " + sSecond).c_str()) == 0);
    CHECK(kLog.IndexOf(("entered " + sFirst).c_str()) > kLog.IndexOf(("call " + sSecond).c_str()));
}

TEST_CASE_NAMED(FFocLuaStoryNow, "Unit::FocLuaStory::A story event triggers at the call", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteStory(kOverlay,
               std::string(kpcIdle) +
                   "function Go() local gift = Get_Story_Plot('Test.xml').Get_Event('gift')\n"
                   "  for i = 1, 3 do gift.Set_Reward_Parameter(0, i * 100) Story_Event('gift_now') end\n"
                   "  Story_Event('GIFT_NOW', FindPlanet('Kuat')) Story_Event('NOBODY') end\n",
               Heard("GIFT", "OTHER, Gift_Now", Gives("CREDITS", "1") + Field("Perpetual", "Yes")) +
                   StoryEvent("PLANET_ONLY", "STORY_AI_NOTIFICATION", Field("Event_Param1", "Kuat")));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    StoryHost kHost;
    Step();
    const unsigned int uRebel = PlayerOf("Rebel");
    SetCredits(uRebel, 0.0f);
    LogCapture kLog;
    EawSetLogSink(ForwardLine);
    Call(StoryScript(), "Go");
    CHECK(Credits(uRebel) == 600.0f);
    CHECK(kLog.Count("galactic story credits") == 3);
    const int iFirst = kLog.IndexOf("GIFT Rebel 100");
    const int iSecond = kLog.IndexOf("GIFT Rebel 200");
    CHECK(iFirst >= 0);
    CHECK(iSecond > iFirst);
    CHECK(kLog.IndexOf("GIFT Rebel 300") > iSecond);
    CHECK_FALSE(StoryRow("PLANET_ONLY").bTriggered);
}

TEST_CASE_NAMED(FFocLuaStoryWhole, "Unit::FocLuaStory::Parameters become whole numbers and names", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteStory(kOverlay,
               std::string(kpcIdle) +
                   "function Go() local plot = Get_Story_Plot('Test.xml') local e = plot.Get_Event('Edited')\n"
                   "  e.Set_Reward_Parameter(0, 1.15) e.Set_Reward_Parameter(1, 1.54) e.Set_Reward_Parameter(2.4, -1.7)\n"
                   "  e.Set_Reward_Parameter(3, Find_Object_Type('star_destroyer'))\n"
                   "  e.Set_Reward_Parameter(12.6, FindPlanet('Kuat'))\n"
                   "  e.Set_Event_Parameter(0, 2) e.Set_Event_Parameter(1, 'a b', nil, 7) e.Set_Event_Parameter(2, nil)\n"
                   "  long, short = string.rep('x', 127), 'x'\n"
                   "  for i = 1, 20000 do e.Set_Reward_Parameter(5, long) long, short = short, long end\n"
                   "  e.Set_Reward_Type('SET_FLAG') done = e.Is_Valid() end\n"
                   "function Late() plot = Get_Story_Plot('test.XML') end\n",
               Elapsed("EDITED", "900", Field("Event_Param3", "old")));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    StoryHost kHost;
    Step();
    Call(StoryScript(), "Go");
    CHECK(Global(StoryScript(), "done") == "true");
    const GalacticStory::Event& kRow = StoryRow("EDITED");
    const char* const apcWanted[] = { "1", "2", "-1", "STAR_DESTROYER" };
    for (unsigned int i = 0; i < 4; ++i)
    {
        CHECK(std::string(GalacticStory::Token(kRow.akRewards[i], 0)) == apcWanted[i]);
    }
    CHECK(std::string(GalacticStory::Token(kRow.akRewards[13], 0)) == "KUAT");
    CHECK(kRow.uDuration == 60);
    CHECK(kRow.akParams[1].uCount == 2);
    CHECK(std::string(GalacticStory::Token(kRow.akParams[1], 0)) == "a b");
    CHECK(std::string(GalacticStory::Token(kRow.akParams[1], 1)) == "7");
    CHECK(kRow.akParams[2].uCount == 0);
    CHECK(std::string(GalacticStory::Token(kRow.akRewards[5], 0)) == "x");
    CHECK(kRow.uReward == GalacticStory::kRewardSetFlag);
    Step(61);
    CHECK(kRow.bTriggered);
    CHECK(GalacticStory::FindFlag("1")->iValue == 2);
    LogCapture kLog;
    Call(StoryScript(), "Late");
    CHECK(Global(StoryScript(), "plot") == "nil");
    CHECK(kLog.Count("asks for the plot test.XML, which is not loaded") == 1);
    CHECK(StoryScript() > 0);
}

TEST_CASE_NAMED(FFocLuaStorySwitch, "Unit::FocLuaStory::Plot calls activate suspend and reset", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteStory(kOverlay,
               "ServiceRate = 0 pumps = 0\n"
               "function main() while true do pumps = pumps + 1 coroutine.yield(true) end end\n"
               "function Wake() Get_Story_Plot('Sleeper.xml').Activate() Get_Story_Plot('Test.xml').Suspend('x') end\n"
               "function Reset() Get_Story_Plot('Sleeper.xml').Reset() end\n"
               "function Flags() local p, k = Find_Player('Rebel'), FindPlanet('Kuat')\n"
               "  bare = Check_Story_Flag(p, 'ALARM') other = Check_Story_Flag(Find_Player('Empire'), 'ALARM', k)\n"
               "  nobody = Check_Story_Flag(nil, 'ALARM', k) first = Check_Story_Flag(p, 'alarm', k)\n"
               "  second = Check_Story_Flag(p, 'ALARM', k, true) third = Check_Story_Flag(p, 'ALARM', k, true) end\n",
               Elapsed("OWN", "2"), Field("Suspended_Plot", "Sleeper.xml"));
    kOverlay.Write("Sleeper.xml",
                   "<Story>" +
                       Elapsed("ROOT", "0", Gives("TRIGGER_AI", "Alarm", "Rebel") + Field("Reward_Param3", "Kuat")) +
                       StoryEvent("CHILD", "STORY_TRIGGER", Field("Prereq", "ROOT")) + "</Story>");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    StoryHost kHost;
    Step(5);
    CHECK_FALSE(StoryRow("ROOT", "Sleeper.xml").bTriggered);
    Call(StoryScript(), "Wake");
    CHECK(GalacticStory::PlotNamed("Sleeper.xml")->bActive);
    CHECK_FALSE(GalacticStory::PlotNamed(kpcStory)->bActive);
    const int iPumps = std::stoi(Global(StoryScript(), "pumps"));
    Step(100);
    CHECK(StoryRow("ROOT", "Sleeper.xml").bTriggered);
    CHECK(StoryRow("CHILD", "Sleeper.xml").bTriggered);
    CHECK_FALSE(StoryRow("OWN").bTriggered);
    CHECK(std::stoi(Global(StoryScript(), "pumps")) == iPumps + 100);
    Call(StoryScript(), "Flags");
    CHECK(Global(StoryScript(), "bare") == "false");
    CHECK(Global(StoryScript(), "other") == "false");
    CHECK(Global(StoryScript(), "nobody") == "false");
    CHECK(Global(StoryScript(), "first") == "true");
    CHECK(Global(StoryScript(), "second") == "true");
    CHECK(Global(StoryScript(), "third") == "false");
    Call(StoryScript(), "Reset");
    CHECK_FALSE(StoryRow("ROOT", "Sleeper.xml").bTriggered);
    CHECK(StoryRow("ROOT", "Sleeper.xml").bActive);
    CHECK_FALSE(StoryRow("CHILD", "Sleeper.xml").bTriggered);
    CHECK_FALSE(StoryRow("CHILD", "Sleeper.xml").bActive);
}

TEST_CASE_NAMED(FFocLuaStoryHostile, "Unit::FocLuaStory::A hostile story script is contained", "[EngineFilter]")
{
    const std::string sEdit = std::string(kpcIdle) +
                              "function Definitions() e = Get_Story_Plot('Test.xml').Get_Event('START') end\n"
                              "function Story_Event_Trigger() Definitions() ";
    struct Attack
    {
        const char* pcWhat;
        std::string sScript;
        const char* pcError;
        bool bStarts;
        bool bEnds;
        std::string sName;
    };
    const Attack akAttacks[] = {
        { "chunk loop", "while true do end", "foclua budget: Case_Story main chunk", false, true },
        { "state loop", "ServiceRate = 0 function main() while true do end end", "foclua budget: Case_Story pump",
          true, true },
        { "call loop", std::string(kpcIdle) + "function Story_Event_Trigger() while true do end end",
          "foclua budget: Case_Story Story_Event_Trigger", true, true },
        { "event loop",
          "ServiceRate = 0 function Story_Event_Trigger() Story_Event('AGAIN') end\n"
          "function main() while true do Story_Event('AGAIN') coroutine.yield(true) end end",
          0, true, false },
        { "flood", "ServiceRate = 0 function main() while true do Story_Event('AGAIN') end end",
          "foclua budget: Case_Story pump", true, true },
        { "negative index", sEdit + "e.Set_Reward_Parameter(-1, 1) end",
          "Set_Reward_Parameter expects the index of a parameter and a value", true, true },
        { "index past the end", sEdit + "e.Set_Event_Parameter(7, 1) end",
          "Set_Event_Parameter expects the index of a parameter and a value", true, true },
        { "index not finite", sEdit + "e.Set_Reward_Parameter(0/0, 1) end",
          "Set_Reward_Parameter expects the index of a parameter and a value", true, true },
        { "endless index", sEdit + "e.Set_Reward_Parameter(1/0, 1) end",
          "Set_Reward_Parameter expects the index of a parameter and a value", true, true },
        { "index a string", sEdit + "e.Set_Reward_Parameter('0', 1) end",
          "Set_Reward_Parameter expects the index of a parameter and a value", true, true },
        { "value not finite", sEdit + "e.Set_Reward_Parameter(0, 1/0) end", "Set_Reward_Parameter: value 1 is no name",
          true, true },
        { "value a table", sEdit + "e.Set_Reward_Parameter(0, {}) end", "Set_Reward_Parameter: value 1 is no name", true,
          true },
        { "value too long", sEdit + "e.Set_Reward_Parameter(0, string.rep('x', 128)) end",
          "Set_Reward_Parameter: value 1 is no name", true, true },
        { "too many values", sEdit + "local t = {} for i = 1, 65 do t[i] = i end e.Set_Reward_Parameter(0, unpack(t)) end",
          "Set_Reward_Parameter: value 65 is no name", true, true },
        { "endless wait", sEdit + "e.Set_Event_Parameter(0, '1e9') end",
          "Set_Event_Parameter: the event type cannot take it", true, true },
        { "no such event", sEdit + "Get_Story_Plot('Test.xml').Get_Event('NONE') end",
          "Get_Event: the plot has no event named NONE", true, true },
        { "long event names", sEdit + "local s = string.rep('x', 65536) for i = 1, 1000 do Story_Event(s) end end",
          "foclua budget: Case_Story Story_Event_Trigger", true, true },
        { "long plot names", sEdit + "local s = string.rep('x', 65536) for i = 1, 1000 do Get_Story_Plot(s) end end",
          "foclua budget: Case_Story Story_Event_Trigger", true, true },
        { "long flag names", sEdit + "local s = string.rep('x', 65536) for i = 1, 1000 do Check_Story_Flag(nil, s) end end",
          "foclua budget: Case_Story Story_Event_Trigger", true, true },
        { "long reward types", sEdit + "local s = string.rep('x', 65536) for i = 1, 1000 do e.Set_Reward_Type(s) end end",
          "foclua budget: Case_Story Story_Event_Trigger", true, true },
        { "three arguments", sEdit + "Story_Event('A', nil, 1) end", "Story_Event expects a name", true, true },
        { "log loop", "ServiceRate = 0 function main() while true do for i = 1, 20000 do print(i) end coroutine.yield(true) end end",
          0, true, false },
        { "path in a call", sEdit + "plot = Get_Story_Plot('..\\\\Good.xml') end", 0, true, false },
        { "path as a script", "", 0, false, true, "..\\Story\\Case_Story" },
        { "no such script", "", 0, false, true, "Missing_Story" },
        { "missing definitions", "ServiceRate = 0", "thread 0 main: it is no longer a script function", true, false },
    };
    std::map<std::string, int> kErrors;
    for (const Attack& kAttack : akAttacks)
    {
        kErrors[kAttack.pcError && !strstr(kAttack.pcError, "foclua budget") ? kAttack.pcError : ""] += 1;
    }
    kErrors.erase("");
    for (const auto& kError : kErrors)
    {
        AddExpectedErrorPlain(kError.first.c_str(), EAutomationExpectedMessageFlags::Contains, kError.second);
    }
    for (const Attack& kAttack : akAttacks)
    {
        CAPTURE(kAttack.pcWhat);
        Overlay kOverlay;
        WriteStory(kOverlay, kAttack.sScript,
                   Elapsed("START", "0") + Heard("AGAIN", "AGAIN", Field("Perpetual", "Yes") + Gives("INCREMENT_FLAG", "N", "1")),
                   Field("Active_Plot", "Good.xml"), kAttack.sName.empty() ? "Case_Story" : kAttack.sName);
        kOverlay.Write("Good.xml", "<Story>" + Elapsed("ONE", "0") + Elapsed("TWO", "0.5") + "</Story>");
        Conquest kConquest("Sandbox_Gateways_Rebel");
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        LogCapture kLog;
        StoryHost kHost;
        CHECK((StoryScript() > 0) == kAttack.bStarts);
        Step(40);
        CHECK(GalacticClock::SyncFrame() == 40);
        CHECK((StoryScript() < 0) == kAttack.bEnds);
        CHECK(StoryRow("START").bTriggered);
        CHECK(StoryRow("ONE", "Good.xml").bTriggered);
        CHECK(StoryRow("TWO", "Good.xml").bTriggered);
        CHECK(kLog.Count("foclua: ") < 40 * 30);
        if (kAttack.pcError)
        {
            CHECK(kLog.Count(kAttack.pcError) == 1);
        }
        if (!kAttack.bStarts)
        {
            CHECK(kLog.Count("Test.xml runs without its script") == 1);
        }
    }

    Overlay kOverlay;
    WriteStory(kOverlay,
               std::string(kpcIdle) +
                   "function Take() plot = Get_Story_Plot(text) event = plot.Get_Event('RANDOM_TRIGGER_0') live = event.Is_Valid() end\n"
                   "function Use() still = event.Is_Valid() plot.Reset() plot.Activate() plot.Suspend()\n"
                   "  event.Set_Reward_Parameter(0, 'X') event.Set_Event_Parameter(0, 1) event.Set_Reward_Type('CREDITS')\n"
                   "  after = 'went on' end\n",
               StoryEvent("ASK", "STORY_FLAG",
                          Field("Event_Param1", "GO") + Field("Event_Param2", "0") + Field("Event_Param3", "EQUAL_TO") +
                              Gives("RANDOM_STORY", "")) +
                   Elapsed("GO", "0", Gives("SET_FLAG", "GO", "0")));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    StoryHost kHost;
    Step(5);
    REQUIRE(GalacticStory::PendingOffer());
    std::string sRandom;
    for (unsigned int i = 0; i < GalacticStory::Plots(); ++i)
    {
        sRandom = GalacticStory::PlotAt(i).bGenerated ? GalacticStory::PlotAt(i).acName : sRandom;
    }
    REQUIRE(FocLua::CallHost(StoryScript(), "text", SetTextGlobal, const_cast<char*>(sRandom.c_str())).iStatus == 0);
    Call(StoryScript(), "Take");
    CHECK(Global(StoryScript(), "live") == "true");
    AnswerStory(GalacticStory::PendingOffer()->uSerial, false, GalacticSim::Local());
    REQUIRE(!GalacticStory::PlotNamed(sRandom.c_str()));
    Call(StoryScript(), "Use");
    CHECK(Global(StoryScript(), "still") == "false");
    CHECK(Global(StoryScript(), "after") == "went on");
    Step(5);
    CHECK(StoryScript() > 0);
}

TEST_CASE_NAMED(FFocLuaStoryOwner, "Unit::FocLuaStory::An owner change from a script reaches the score",
                "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("GameScoring.lua",
                   "function Add(s) GlobalValue.Set('order', (GlobalValue.Get('order') or '') .. s .. ' ') end\n"
                   "function Galactic_Planet_Faction_Change(planet) Add(planet.Get_Type().Get_Name() .. ':' .. planet.Get_Owner().Get_Faction_Name()) end\n"
                   "function Reset_Tactical_Stats() Add('reset') end\n",
                   "Scripts\\Miscellaneous");
    WriteStory(kOverlay,
               std::string(kpcIdle) +
                   "function Add(s) GlobalValue.Set('order', (GlobalValue.Get('order') or '') .. s .. ' ') end\n"
                   "function Story_Event_Trigger(name) if name == 'FLIP' then Add('in') Flip() Story_Event('HEARD') Add('out') end end\n"
                   "function Read() order = GlobalValue.Get('order') end\n",
               Elapsed("FLIP", "0") + Heard("HEARD", "HEARD", Gives("SET_FLAG", "HEARD", "1")));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Host kHost;
    REQUIRE(FocLuaScoring::Open("Sandbox_Gateways_Rebel"));
    FocLuaStory::Open();
    REQUIRE(StoryScript() > 0);
    REQUIRE(GalacticSim::Planet(PlanetOf("Kuat")).iOwner != (int)PlayerOf("Rebel"));
    REQUIRE(FocLua::CallHost(StoryScript(), "flip", BindFlip, 0).iStatus == 0);
    Step(3);
    CHECK(StoryRow("HEARD").bTriggered);
    GalacticScoring::BattleStart(PlanetOf("Kuat"));
    Call(StoryScript(), "Read");
    const std::string sOrder = Global(StoryScript(), "order");
    CAPTURE(sOrder);
    CHECK(sOrder.find("in out KUAT:REBEL ") == 0);
    CHECK(sOrder.find(" reset ") == sOrder.size() - 7);
    FocLuaStory::Close();
    FocLuaScoring::Close();
}

TEST_CASE_NAMED(FFocLuaStoryLate, "Unit::FocLuaStory::Late event calls are not lost", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteStory(kOverlay,
               "ServiceRate = 0 order = ''\n"
               "function Story_Event_Trigger(name) order = order .. name .. ' ' end\n"
               "function main() while true do order = order .. 'pump ' coroutine.yield(true) end end\n"
               "function Clear() order = '' end\n",
               Elapsed("A", "1", Gives("SET_FLAG", "A", "1")) + Elapsed("B", "1.05", Gives("SET_FLAG", "B", "1")) +
                   Elapsed("C", "1.05", Gives("TRIGGER_EVENT", "D")) +
                   StoryEvent("D", "STORY_TRIGGER", Gives("SET_FLAG", "D", "1")));
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    StoryHost kHost;
    Step(28);
    siBurner = NewScript("function Burn() for i = 1, 5100000 do end end\n");
    GalacticScoring::SetHooks(&skBurnHooks);
    Call(StoryScript(), "Clear");
    unsigned int uFrames = 0;
    LogCapture kLog;
    EawSetLogSink(ForwardLine);
    while (!GalacticStory::FindFlag("D") && uFrames < 10)
    {
        Step();
        REQUIRE(!FocLua::FrameOpen(FocLua::kShareStory));
        ++uFrames;
    }
    REQUIRE(GalacticStory::FindFlag("A"));
    REQUIRE(GalacticStory::FindFlag("B"));
    REQUIRE(GalacticStory::FindFlag("D"));
    CHECK(Global(StoryScript(), "order") == "");
    std::string sWanted;
    const unsigned int uRows = GalacticStory::TriggeredSerial();
    for (unsigned int i = uRows - 3; i <= uRows; ++i)
    {
        sWanted += std::string(GalacticStory::TriggeredAt(i)->acEvent) + " ";
    }
    CHECK(sWanted.substr(0, 2) == "A ");
    GalacticStory::SwitchPlot(GalacticStory::PlotNamed(kpcStory)->uSerial, false);
    GalacticStory::ResetPlot(GalacticStory::PlotNamed(kpcStory)->uSerial);
    CHECK_FALSE(StoryRow("A").bTriggered);
    Step();
    CHECK(Global(StoryScript(), "order") == "");
    siBurner = 0;
    Step();
    CHECK(Global(StoryScript(), "order") == sWanted + "pump ");
    Step();
    CHECK(Global(StoryScript(), "order") == sWanted + "pump pump ");
    GalacticScoring::SetHooks(0);
}

namespace
{
std::string UpperText(std::string sText)
{
    for (char& cLetter : sText)
    {
        cLetter = (char)toupper((unsigned char)cLetter);
    }
    return sText;
}

class PlanHost
{
public:
    explicit PlanHost(unsigned int uPlayers = 2)
    {
        REQUIRE(FocLua::Open());
        FocLuaContrast::Load();
        REQUIRE(FocLuaPlans::Open(&GalacticSim::Start()));
        REQUIRE(GalacticAiData::AiPlayers() == uPlayers);
    }

    ~PlanHost()
    {
        FocLuaPlans::Close();
        FocLua::Close();
        EawSetLogSink(0);
    }
};

const char* const kpcEquations = "XML\\AI\\PERCEPTUALEQUATIONS";
const char* const kpcEconomy = "BUILDECONOMICSTRUCTUREPLAN";

std::string Equation(const std::string& sName, const std::string& sText)
{
    return "<" + sName + ">" + sText + "</" + sName + ">\n";
}

void WriteEquations(Overlay& kOverlay, const std::string& sText)
{
    kOverlay.Write("Zz_Case.xml", "<Equations>\n" + sText + "</Equations>", kpcEquations);
}

void WriteEconomyPlan(Overlay& kOverlay, const std::string& sThread)
{
    kOverlay.Write("BuildEconomicStructurePlan.lua",
                   "Category = 'Build_Economic_Structure'\nIgnoreTarget = true\n"
                   "TaskForce = { { 'StructureForce', 'Empire_Ground_Mining_Facility = 1' } }\n" +
                       sThread,
                   "Scripts\\AI");
}

int SetCaller(FocLua_State* L)
{
    const unsigned int uPlayer = *static_cast<const unsigned int*>(FocLua::HostData());
    FocLuaPlans::SetGlobal(L, "PlayerObject", FocLuaObjects::kPlayer, uPlayer);
    FocLuaPlans::SetGlobal(L, "FreeStore", FocLuaObjects::kFreeStore, uPlayer);
    return 0;
}

int AiScript(const char* pcName, unsigned int uPlayer)
{
    int iInstance = 0;
    unsigned int uStep = 0;
    REQUIRE(FocLuaPlans::Prepare(pcName, FocLua::kKindPlan, (int)uPlayer, 0, &iInstance, &uStep) ==
            GalacticAi::kAnswerDone);
    REQUIRE(FocLua::CallHost(iInstance, "caller", SetCaller, &uPlayer).iStatus == 0);
    return iInstance;
}

int SetPlace(FocLua_State* L)
{
    FocLuaPlans::SetGlobal(L, "place", FocLuaObjects::kPlanet, *static_cast<const unsigned int*>(FocLua::HostData()));
    return 0;
}

void GivePlace(int iInstance, unsigned int uPlanet)
{
    REQUIRE(FocLua::CallHost(iInstance, "place", SetPlace, &uPlanet).iStatus == 0);
}

const GalacticAiGoals::Goal* RunningPlan(int iPlayer, const char* pcPlan)
{
    for (unsigned int i = 0; i < GalacticAiGoals::Active(iPlayer); ++i)
    {
        const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt(iPlayer, i);
        if (kGoal.bRunning && _stricmp(GalacticAiData::PlanAt(kGoal.uPlan).acName, pcPlan) == 0)
        {
            return &kGoal;
        }
    }
    return 0;
}

bool Ended(unsigned int uSerial)
{
    const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(uSerial);
    return !pGoal || pGoal->bFinished;
}

const GalacticAiGoals::Goal& AwaitPlan(int iPlayer, const char* pcPlan)
{
    for (unsigned int i = 0; i < 400 && !RunningPlan(iPlayer, pcPlan); ++i)
    {
        Step();
    }
    REQUIRE(RunningPlan(iPlayer, pcPlan));
    return *RunningPlan(iPlayer, pcPlan);
}
}

TEST_CASE_NAMED(FFocLuaPlansStock, "Unit::FocLuaPlans::All stock plans declare themselves", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    LogCapture kLog;
    EawSetLogSink(ForwardLine);
    PlanHost kHost;
    CHECK(GalacticAiData::Plans() == 55);
    CHECK(kLog.Count("is refused") == 0);
    CHECK(kLog.Count("55 of 55 plan files declare a plan") == 1);
    CHECK((GalacticAi::ActiveHooks()->pfnStartPlan != 0));
    for (unsigned int i = 0; i < GalacticAiData::Plans(); ++i)
    {
        const GalacticAiData::Plan& kPlan = GalacticAiData::PlanAt(i);
        CAPTURE(kPlan.acName);
        CHECK(kPlan.kForces.uCount > 0);
    }
}

TEST_CASE_NAMED(FFocLuaPlansBuild, "Unit::FocLuaPlans::A structure plan runs from goal to building", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.NoAttacks();
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    PlanHost kHost;
    LogCapture kLog;
    EawSetLogSink(ForwardLine);
    const int iEmpire = (int)PlayerOf("Empire");
    const GalacticAiGoals::Goal& kGoal = AwaitPlan(iEmpire, kpcEconomy);
    const unsigned int uPlanet = (unsigned int)kGoal.iTarget;
    const std::string sPlanet = GalacticSim::PlanetName(uPlanet);
    const unsigned int uSerial = kGoal.uSerial;
    const auto fnMines = [&]() {
        unsigned int uCount = 0;
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            uCount += kObject.bAlive && kObject.uPlanet == uPlanet && kObject.iOwner == iEmpire &&
                              kObject.uType == TypeOf("Empire_Ground_Mining_Facility")
                          ? 1
                          : 0;
        }
        return uCount;
    };
    CHECK(fnMines() == 0);
    for (unsigned int i = 0; i < 1200 && !Ended(uSerial); ++i)
    {
        Step();
    }
    CHECK(fnMines() == 1);
    const int iStart = kLog.IndexOf(("Empire starts BUILDECONOMICSTRUCTUREPLAN at " + sPlanet).c_str());
    const int iBuild = kLog.IndexOf((sPlanet + " ground Empire Empire_Ground_Mining_Facility price 500").c_str());
    const int iEnd = kLog.IndexOf(("Empire ends BUILDECONOMICSTRUCTUREPLAN at " + sPlanet + ", goal " +
                                   std::to_string(uSerial) + " succeeds")
                                      .c_str());
    CHECK(iStart >= 0);
    CHECK(iBuild > iStart);
    CHECK(iEnd > iBuild);
    CHECK(FocLuaPlans::TallyOf(iEmpire).uSucceeded > 0);
    CHECK(FocLuaPlans::TallyOf((int)PlayerOf("Rebel")).uStarted == 0);
}

TEST_CASE_NAMED(FFocLuaPlansMagic, "Unit::FocLuaPlans::A magic plan creates its units at no cost", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("BuildEconomicStructurePlan.lua",
                   "require('pgevents')\nfunction Definitions()\n"
                   "Category = 'Build_Economic_Structure'\nIgnoreTarget = true\n"
                   "AllowFreeStoreUnits = false\nMagicPlan = true\nMagicPlanStealing = false\n"
                   "TaskForce = { { 'StructureForce', 'DenyHeroAttach', 'Imperial_Stormtrooper_Squad = 2',"
                   " 'Tartan_Patrol_Cruiser = 1' } } end\n"
                   "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
                   "for i = 1, 3 do coroutine.yield(true) end\n"
                   "block = StructureForce.Produce_Force(Target)\n"
                   "while not block.IsFinished() do coroutine.yield(true) end\n"
                   "local near = FindTarget(StructureForce, 'T_One', 'Friendly', 1.0, 60)\n"
                   "GlobalValue.Set(PlayerObject.Get_Faction_Name() .. Target.Get_Type().Get_Name(), near.Get_Type().Get_Name())\n"
                   "while true do coroutine.yield(true) end end\n",
                   "Scripts\\AI");
    WriteEquations(kOverlay, Equation("T_One", "Variable_Target.Markup"));
    kOverlay.Write("T_Case.lua", "function Read() text = GlobalValue.Get('EMPIRE' .. place.Get_Type().Get_Name()) end\n",
                   "Scripts\\AI");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    PlanHost kHost;
    const int iEmpire = (int)PlayerOf("Empire");
    const GalacticAiGoals::Goal& kGoal = AwaitPlan(iEmpire, kpcEconomy);
    const unsigned int uPlanet = (unsigned int)kGoal.iTarget;
    const unsigned int uSerial = kGoal.uSerial;
    const float* const pfHome = GalacticSim::Start().akPlanets[uPlanet].afPos;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const float* const pfAt = GalacticSim::Start().akPlanets[i].afPos;
        const bool bFar = hypotf(pfAt[0] - pfHome[0], pfAt[1] - pfHome[1]) > 100.0f;
        GalacticAiPerception::Mark(iEmpire, i, i == uPlanet ? 1.0 : bFar ? 9.0 : 0.5);
    }
    unsigned int auUnits[GalacticAi::kMaxUnits];
    const auto fnNew = [&](const char* pcType) {
        unsigned int uCount = 0;
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            uCount += kObject.bAlive && kObject.uPlanet == uPlanet && kObject.iOwner == iEmpire &&
                              (kObject.uType == TypeOf(pcType) || kObject.uCarries == TypeOf(pcType))
                          ? 1
                          : 0;
        }
        return uCount;
    };
    const unsigned int uSquads = fnNew("Imperial_Stormtrooper_Squad");
    const unsigned int uTartans = fnNew("Tartan_Patrol_Cruiser");
    float fPaid = 1.0e6f;
    for (unsigned int i = 0; i < 60; ++i)
    {
        const float fCredits = Credits((unsigned int)iEmpire);
        const unsigned int uBefore = fnNew("Tartan_Patrol_Cruiser");
        Step();
        fPaid = fnNew("Tartan_Patrol_Cruiser") > uBefore ? fCredits - Credits((unsigned int)iEmpire) : fPaid;
    }
    REQUIRE(!Ended(uSerial));
    CHECK(GalacticAiBuild::Produced(uSerial, 0) == GalacticAi::kAnswerDone);
    CHECK(GalacticAiBuild::Members(uSerial, 0, auUnits, GalacticAi::kMaxUnits) == 3);
    CHECK(fPaid < 48.0f);
    CHECK(fnNew("Imperial_Stormtrooper_Squad") == uSquads + 2);
    CHECK(fnNew("Tartan_Patrol_Cruiser") == uTartans + 1);
    const int iCase = AiScript("T_CASE", (unsigned int)iEmpire);
    GivePlace(iCase, uPlanet);
    Call(iCase, "Read");
    CHECK(UpperText(Global(iCase, "text")) == UpperText(GalacticSim::PlanetName(uPlanet)));
    CHECK(FocLuaPlans::TallyOf(iEmpire).uErrors == 0);
}

TEST_CASE_NAMED(FFocLuaPlansFailed, "Unit::FocLuaPlans::A failed purchase reaches the plan", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.NoAttacks();
    WriteEconomyPlan(kOverlay, "require('pgevents')\n"
                               "function StructureForce_Thread()\n"
                               "StructureForce.Set_As_Goal_System_Removable(false)\n"
                               "StructureForce.Produce_Force(AITarget)\n"
                               "while true do Sleep(1) end end\n"
                               "function StructureForce_Production_Failed(tf, kind)\n"
                               "PlayerObject.Give_Money(100) ScriptExit() end\n");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    PlanHost kHost;
    const unsigned int uEmpire = PlayerOf("Empire");
    const GalacticAiGoals::Goal& kGoal = AwaitPlan((int)uEmpire, kpcEconomy);
    const unsigned int uSerial = kGoal.uSerial;
    const unsigned int uTarget = (unsigned int)kGoal.iTarget;
    SetCredits(uEmpire, 0.0f);
    GalacticEconomy::AdjustCredits((int)uEmpire, 100.0f);
    const float fOnce = Credits(uEmpire);
    REQUIRE(fOnce > 0.0f);
    SetCredits(uEmpire, 0.0f);
    for (int i = 0; i < FocDatabase::GetInt(GalacticSim::Planet(uTarget).uType, "Special_Structures_Land", 3); ++i)
    {
        Place(uTarget, uEmpire, "E_Ground_Barracks");
    }
    for (unsigned int i = 0; i < 12 && !Ended(uSerial); ++i)
    {
        Step();
    }
    CHECK(Ended(uSerial));
    CHECK(Credits(uEmpire) == fOnce);
    Step(6);
    CHECK(Credits(uEmpire) == fOnce);
    CHECK(FocLuaPlans::TallyOf((int)uEmpire).uFailed == 1);
}

TEST_CASE_NAMED(FFocLuaPlansPerception, "Unit::FocLuaPlans::A failing perception is a script error", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteEquations(kOverlay, Equation("T_Fail", "Variable_Self.NoSuchToken") + Equation("T_Five", "5"));
    WriteEconomyPlan(kOverlay, "function StructureForce_Thread()\n"
                               "EvaluatePerception('T_Fail', PlayerObject)\n"
                               "StructureForce.Produce_Force(AITarget)\n"
                               "while true do coroutine.yield(true) end end\n");
    kOverlay.Write("T_Case.lua",
                   "function Good() value = EvaluatePerception('T_Five', PlayerObject) end\n"
                   "function Bad() value = 7 value = EvaluatePerception('T_Fail', PlayerObject) end\n",
                   "Scripts\\AI");
    AddExpectedErrorPlain("foclua: T_CASE ends, a call was rejected: EvaluatePerception: T_Fail has no value");
    AddExpectedErrorPlain("foclua: BUILDECONOMICSTRUCTUREPLAN ends, a call was rejected: EvaluatePerception: T_Fail",
                          EAutomationExpectedErrorFlags::Contains, 0);
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    LogCapture kLog;
    EawSetLogSink(ForwardLine);
    PlanHost kHost;
    const unsigned int uEmpire = PlayerOf("Empire");
    const int iCase = AiScript("T_CASE", uEmpire);
    Call(iCase, "Good");
    CHECK(Global(iCase, "value") == "5");
    const FocLua::Result kBad = FocLua::CallGlobal(iCase, "Bad");
    CHECK(kBad.iStatus == 0);
    CHECK(kBad.bExit);
    CHECK(Global(iCase, "value") == "nil");
    const char* const pcStarts = "Empire starts BUILDECONOMICSTRUCTUREPLAN at";
    for (unsigned int i = 0; i < 400 && !kLog.Contains(pcStarts); ++i)
    {
        Step();
    }
    const int iStarted = kLog.Count(pcStarts);
    REQUIRE(iStarted > 0);
    Step(9);
    CHECK(kLog.Count("Empire ends BUILDECONOMICSTRUCTUREPLAN at") >= iStarted);
    CHECK(FocLuaPlans::TallyOf((int)uEmpire).uFailed >= 1);
    CHECK(FocLuaPlans::TallyOf((int)uEmpire).uSucceeded == 0);
    CHECK(kLog.Count("T_Fail has no value") >= 2);
    CHECK(kLog.Count("BUILDECONOMICSTRUCTUREPLAN ends, a call was rejected") ==
          kLog.Count("ends BUILDECONOMICSTRUCTUREPLAN at"));
    CHECK(kLog.Count("Empire_Ground_Mining_Facility price") == 0);
}

TEST_CASE_NAMED(FFocLuaPlansFind, "Unit::FocLuaPlans::Find target follows its rules", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteEquations(kOverlay, Equation("T_Score", "Variable_Target.Markup") + Equation("T_None", "0 - 1"));
    kOverlay.Write("T_Case.lua",
                   "function Find(text, chance)\n"
                   "local best = FindTarget.Reachable_Target(PlayerObject, text, 'Friendly', 'Any', chance)\n"
                   "if best then best = best.Get_Game_Object().Get_Type().Get_Name() end return best end\n"
                   "function Best() found = Find('T_Score', 1.0) end\n"
                   "function Drawn() found = Find('T_Score', 0.5) end\n"
                   "function None() found = Find('T_None', 0.5) end\n"
                   "function Nowhere() found = FindTarget.Reachable_Target(PlayerObject, 'T_Score', 'Friendly', 'Any', 1.0, unit)\n"
                   "found = found.Get_Game_Object().Get_Type().Get_Name() end\n"
                   "function Far() FindTarget.Reachable_Target(PlayerObject, 'T_Score', 'Friendly', 'Any', 1.0, unit, 5) end\n",
                   "Scripts\\AI");
    kOverlay.Write("T_Mark.lua",
                   "function Mark() place = FindPlanet('Kuat') old = Apply_Markup(PlayerObject, place, amount) end\n"
                   "function Again() Apply_Markup(PlayerObject, place, amount, place) end\n"
                   "function Leave() _ScriptExit() end\n",
                   "Scripts\\AI");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    PlanHost kHost;
    Step();
    const unsigned int uEmpire = PlayerOf("Empire");
    std::vector<std::string> kNames;
    const double adMarks[] = { 2.0, 3.0, 3.0 };
    for (unsigned int i = 0; i < GalacticSim::Planets() && kNames.size() < 3; ++i)
    {
        if (GalacticSim::Planet(i).iOwner == (int)uEmpire && !GalacticSim::Planet(i).bBackground)
        {
            GalacticAiPerception::Mark((int)uEmpire, i, adMarks[kNames.size()]);
            kNames.push_back(UpperText(FocDatabase::Name(GalacticSim::Planet(i).uType)));
        }
    }
    REQUIRE(kNames.size() == 3);
    const int iCase = AiScript("T_CASE", uEmpire);
    const unsigned int uDraws = GalacticRandom::Draws();
    Call(iCase, "Best");
    CHECK(UpperText(Global(iCase, "found")) == kNames[1]);
    CHECK(GalacticRandom::Draws() == uDraws);
    bool abSeen[3] = {};
    for (unsigned int i = 0; i < 24; ++i)
    {
        const unsigned int uState = GalacticRandom::State();
        const unsigned int uBefore = GalacticRandom::Draws();
        const float fDraw = GalacticRandom::Float(0.0f, 10.0f);
        GalacticRandom::Restore(uState, uBefore);
        const unsigned int uWanted = fDraw < 2.0f ? 0 : fDraw < 5.0f ? 2 : 1;
        abSeen[uWanted] = true;
        Call(iCase, "Drawn");
        CHECK(UpperText(Global(iCase, "found")) == kNames[uWanted]);
        CHECK(GalacticRandom::Draws() == uBefore + 1);
    }
    CHECK(abSeen[0]);
    CHECK(abSeen[1]);
    CHECK(abSeen[2]);
    const unsigned int uLast = GalacticRandom::Draws();
    Call(iCase, "None");
    CHECK(Global(iCase, "found") == "nil");
    CHECK(GalacticRandom::Draws() == uLast);

    const unsigned int uTravels = Place(EmpirePlanet(0), uEmpire, "Star_Destroyer");
    GiveUnit(iCase, uTravels);
    GalacticSim::EditObject(uTravels).uPlanet = GalacticFleets::kNoPlanet;
    Call(iCase, "Nowhere");
    CHECK(UpperText(Global(iCase, "found")) == kNames[1]);
    AddExpectedErrorPlain("FindTarget: a distance needs a source with a place");
    CHECK(FocLua::CallGlobal(iCase, "Far").bExit);

    const int iMarker = AiScript("T_MARK", uEmpire);
    const auto fnMark = [&] { return GalacticAiPerception::Markup((int)uEmpire, PlanetOf("Kuat")); };
    const double dBefore = fnMark();
    SetNumber(iMarker, "amount", 0.1);
    Call(iMarker, "Mark");
    CHECK(fnMark() == doctest::Approx(dBefore + 0.1f).epsilon(1e-9));
    Call(iMarker, "Again");
    CHECK(fnMark() == doctest::Approx(dBefore + 0.2f).epsilon(1e-6));
    CHECK(FocLua::CallGlobal(iMarker, "Leave").bExit);
    FocLua::CloseInstance(iMarker);
    CHECK(fnMark() == doctest::Approx(dBefore).epsilon(1e-9));
}

namespace
{
unsigned int Counted(const std::string& sText, const std::string& sWord)
{
    unsigned int uCount = 0;
    for (size_t u = sText.find(sWord); u != std::string::npos; u = sText.find(sWord, u + sWord.size()))
    {
        ++uCount;
    }
    return uCount;
}

bool FindWay(int iPlayer, unsigned int uHops, unsigned int* puFrom, unsigned int* puTo)
{
    for (unsigned int i = 0; i < GalacticSim::Planets() * GalacticSim::Planets(); ++i)
    {
        *puFrom = i / GalacticSim::Planets();
        *puTo = i % GalacticSim::Planets();
        const GalacticAiRoutes::Route kRoute = GalacticAiRoutes::Find(iPlayer, *puFrom, *puTo);
        unsigned int auPath[GalacticFleets::kMaxPath];
        if (kRoute.bFound && kRoute.fThreat <= 0.0f && GalacticAiReach::Usable(iPlayer, *puFrom) &&
            GalacticAiRoutes::Path(iPlayer, *puFrom, *puTo, auPath, GalacticFleets::kMaxPath) == uHops + 1)
        {
            return true;
        }
    }
    return false;
}
}

TEST_CASE_NAMED(FFocLuaPlansStore, "Unit::FocLuaPlans::The free store places a new unit", "[EngineFilter]")
{
    Overlay kOverlay;
    SUBCASE("each unit enters once, and a rate that is spelled right serves it")
    {
        kOverlay.Write("GalacticFreeStore.lua",
                       "function Add(s) local k = PlayerObject.Get_Faction_Name()\n"
                       "GlobalValue.Set(k, (GlobalValue.Get(k) or '') .. s .. ' ') end\n"
                       "function Base_Definitions() ServiceRate = 1 UnitServiceRate = 2 end\n"
                       "function main() while 1 do Add('main') coroutine.yield(true) end end\n"
                       "function On_Unit_Added(u) local n = EvaluatePerception('T_One', PlayerObject)\n"
                       "Add((n and 'late:' or 'start:') .. u.Get_Type().Get_Name()) end\n"
                       "function On_Unit_Service(u) Add('serve:' .. u.Get_Type().Get_Name()) end\n",
                       "Scripts\\FreeStore");
        kOverlay.Write("T_Case.lua", "function Read() text = GlobalValue.Get('EMPIRE') end\n", "Scripts\\AI");
        WriteEquations(kOverlay, Equation("T_One", "1"));
        Conquest kConquest("Sandbox_Gateways_Rebel");
        kConquest.Begin();
        PlanHost kHost;
        const unsigned int uEmpire = PlayerOf("Empire");
        const int iCase = AiScript("T_CASE", uEmpire);
        Step(6);
        Call(iCase, "Read");
        const std::string sStart = Global(iCase, "text");
        CHECK(Counted(sStart, "start:") == FocLuaFreeStore::TallyOf((int)uEmpire).uAdded);
        CHECK(Counted(sStart, "start:") > 0);
        CHECK(Counted(sStart, "late:") == 0);
        CHECK(Counted(sStart, "main") == 0);
        Place(EmpirePlanet(0), uEmpire, "Star_Destroyer");
        Step(90);
        Call(iCase, "Read");
        const std::string sLater = Global(iCase, "text");
        CHECK(Counted(sLater, "start:") == Counted(sStart, "start:"));
        CHECK(Counted(sLater, "late:STAR_DESTROYER") == 1);
        CHECK(Counted(sLater, "serve:STAR_DESTROYER") == 1);
        CHECK(Counted(sLater, "main") >= 2);
        CHECK(Counted(sLater, "main") <= 3);
        CHECK(sLater.find("main") < sLater.find("serve:"));
    }
    SUBCASE("the stock script")
    {
        Conquest kConquest("Sandbox_Gateways_Rebel");
        kConquest.Begin();
        PlanHost kHost;
        const int iEmpire = (int)PlayerOf("Empire");
        Step(6);
        const unsigned int uStart = FocLuaFreeStore::TallyOf(iEmpire).uAdded;
        CHECK(uStart > 0);
        CHECK(FocLuaFreeStore::TallyOf(iEmpire).uMoved == 0);
        const unsigned int uPlanet = EmpirePlanet(0);
        const unsigned int uShip = Place(uPlanet, (unsigned int)iEmpire, "Star_Destroyer");
        const unsigned int uCompany = Place(uPlanet, (unsigned int)iEmpire, "Imperial_Stormtrooper_Squad");
        Detach(uCompany);
        REQUIRE(GalacticFleets::FleetOf(uCompany) >= 0);
        Step(3);
        CHECK(FocLuaFreeStore::TallyOf(iEmpire).uAdded >= uStart + 2);
        const bool bMoved = GalacticAiBuild::InTransit(uCompany) || GalacticAiBuild::InTransit(uShip);
        CHECK(bMoved == (FocLuaFreeStore::TallyOf(iEmpire).uMoved > 0));
        CHECK((GalacticAiBuild::InTransit(uCompany) || GalacticFleets::FleetOf(uCompany) < 0));
        Step(1500);
        CHECK(FocLuaFreeStore::TallyOf(iEmpire).uErrors == 0);
        CHECK(FocLuaFreeStore::TallyOf((int)PlayerOf("Underworld")).uErrors == 0);
        CHECK(FocLuaFreeStore::TallyOf((int)PlayerOf("Rebel")).uAdded == 0);
        CHECK(FocLuaFreeStore::TallyOf(iEmpire).uMoved > 0);
    }
}

TEST_CASE_NAMED(FFocLuaPlansTravel, "Unit::FocLuaPlans::An idle unit lifts off and a bad order is refused",
                "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("GalacticFreeStore.lua", "function Base_Definitions() end function main() end\n",
                   "Scripts\\FreeStore");
    kOverlay.Write("T_Case.lua",
                   "function Go() ok = FreeStore.Move_Object(unit, place) end\n"
                   "function Ask() transit = FreeStore.Is_Unit_In_Transit(unit) safe = FreeStore.Is_Unit_Safe(unit)\n"
                   "carrier = unit.Is_Transport() lands = unit.Can_Land_On_Planet(place)\n"
                   "usable = place.Get_Is_Planet_AI_Usable() hero = unit.Get_Type().Is_Hero()\n"
                   "count = FreeStore.Get_Object_Count() ships = FreeStore.Get_Object_Count(true)\n"
                   "companies = FreeStore.Get_Object_Count(false) first = Find_First_Object(unit.Get_Type().Get_Name()) == unit\n"
                   "none = Find_First_Object('T_NO_SUCH') end\n",
                   "Scripts\\AI");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    PlanHost kHost;
    const unsigned int uEmpire = PlayerOf("Empire");
    const int iEmpire = (int)uEmpire;
    const int iCase = AiScript("T_CASE", uEmpire);
    Step(3);
    unsigned int uFrom = 0;
    unsigned int uTo = 0;
    const auto fnGo = [&](unsigned int uUnit, unsigned int uPlanet) {
        GiveUnit(iCase, uUnit);
        GivePlace(iCase, uPlanet);
        Call(iCase, "Go");
        return Global(iCase, "ok");
    };
    REQUIRE(FindWay(iEmpire, 1, &uFrom, &uTo));
    SUBCASE("a company lifts off, travels and lands")
    {
        const unsigned int uUnit = Place(uFrom, uEmpire, "Imperial_Stormtrooper_Squad");
        Step(3);
        REQUIRE(GalacticFleets::FleetOf(uUnit) < 0);
        GiveUnit(iCase, uUnit);
        GivePlace(iCase, uTo);
        Call(iCase, "Ask");
        CHECK(Global(iCase, "transit") == "false");
        CHECK(Global(iCase, "safe") == "true");
        CHECK(Global(iCase, "carrier") == "true");
        CHECK(Global(iCase, "lands") == "true");
        CHECK(Global(iCase, "usable") == "true");
        CHECK(Global(iCase, "hero") == "false");
        CHECK(Global(iCase, "first") == "true");
        CHECK(Global(iCase, "none") == "nil");
        CHECK(std::stoi(Global(iCase, "ships")) + std::stoi(Global(iCase, "companies")) ==
              std::stoi(Global(iCase, "count")));
        CHECK(fnGo(uUnit, uTo) == "true");
        REQUIRE(GalacticAiBuild::InTransit(uUnit));
        Call(iCase, "Ask");
        CHECK(Global(iCase, "transit") == "true");
        CHECK(fnGo(uUnit, uFrom) == "false");
        for (unsigned int i = 0; i < 3000 && GalacticFleets::FleetOf(uUnit) >= 0; ++i)
        {
            Step();
        }
        CHECK(GalacticFleets::FleetOf(uUnit) < 0);
        CHECK(GalacticSim::ObjectAt(uUnit).uPlanet == uTo);
    }
    SUBCASE("a ship leaves its fleet, and the fleet stays")
    {
        const unsigned int uStay = Place(uFrom, uEmpire, "Star_Destroyer");
        const unsigned int uGo = Place(uFrom, uEmpire, "Star_Destroyer");
        if (GalacticFleets::FleetOf(uStay) != GalacticFleets::FleetOf(uGo))
        {
            REQUIRE(GalacticFleets::Transfer(iEmpire, uGo, GalacticFleets::FleetOf(uStay), 0));
        }
        Step(3);
        CHECK(fnGo(uGo, uTo) == "true");
        CHECK(GalacticAiBuild::InTransit(uGo));
        CHECK_FALSE(GalacticAiBuild::InTransit(uStay));
        CHECK(GalacticSim::ObjectAt(uStay).uPlanet == uFrom);
    }
    SUBCASE("bad units and bad targets are refused")
    {
        const unsigned int uUnit = Place(uFrom, uEmpire, "Star_Destroyer");
        CHECK(fnGo(uUnit, uTo) == "false");
        Step(3);
        const unsigned int uFleets = GalacticFleets::Alive();
        CHECK(fnGo(uUnit, uFrom) == "true");
        CHECK_FALSE(GalacticAiBuild::InTransit(uUnit));
        const unsigned int uForeign = Place(uFrom, PlayerOf("Underworld"), "Star_Destroyer");
        CHECK(fnGo(uForeign, uTo) == "false");
        CHECK(GalacticSim::ObjectAt(uForeign).uPlanet == uFrom);
        GiveUnit(iCase, uUnit);
        GalacticSim::EditObject(uUnit).uSerial += 100000;
        Call(iCase, "Go");
        CHECK(Global(iCase, "ok") == "false");
        CHECK(GalacticFleets::Alive() <= uFleets + 1);
    }
}

namespace
{
TEST_CASE_NAMED(FFocLuaPlansDeadHandle, "Unit::FocLuaPlans::A handle to a dead unit never reaches the next one",
                "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("GalacticFreeStore.lua",
                   "function Base_Definitions() end\n"
                   "function main() while 1 do coroutine.yield(true) end end\n"
                   "function On_Unit_Added(u) local k = PlayerObject.Get_Faction_Name()\n"
                   "GlobalValue.Set(k, (GlobalValue.Get(k) or '') .. u.Get_Type().Get_Name() .. ' ') end\n",
                   "Scripts\\FreeStore");
    kOverlay.Write("T_Case.lua",
                   "function Take() old = unit end\n"
                   "function Look() text = GlobalValue.Get('EMPIRE') same = old == unit\n"
                   "valid = old.Is_Valid() newvalid = unit.Is_Valid()\n"
                   "kind = old.Get_Type() owner = old.Get_Owner() place = old.Get_Planet_Location()\n"
                   "newkind = unit.Get_Type().Get_Name() end\n",
                   "Scripts\\AI");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    PlanHost kHost;
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uPlanet = EmpirePlanet(0);
    const int iCase = AiScript("T_CASE", uEmpire);
    const unsigned int uOld = Place(uPlanet, uEmpire, "Imperial_Stormtrooper_Squad");
    while (GalacticSim::Objects() < GalacticSim::kMaxObjects)
    {
        REQUIRE(GalacticSim::AddObject(TypeOf("E_Ground_Barracks"), FocDatabase::kNone, (int)uEmpire, uPlanet,
                                       FocCampaign::kForceGroundStructure) >= 0);
    }
    Step(6);
    GiveUnit(iCase, uOld);
    Call(iCase, "Take");
    Call(iCase, "Look");
    CHECK(Global(iCase, "valid") == "true");
    const unsigned int uSquads = Counted(Global(iCase, "text"), "IMPERIAL_STORMTROOPER_SQUAD");
    CHECK(uSquads > 0);

    GalacticSim::Retire(uOld);
    Step();
    REQUIRE(Place(uPlanet, uEmpire, "Imperial_Stormtrooper_Squad") == uOld);
    GiveUnit(iCase, uOld);
    Step(3);
    Call(iCase, "Look");
    CHECK(Global(iCase, "same") == "false");
    CHECK(Global(iCase, "valid") == "false");
    CHECK(Global(iCase, "kind") == "nil");
    CHECK(Global(iCase, "owner") == "nil");
    CHECK(Global(iCase, "place") == "nil");
    CHECK(Global(iCase, "newvalid") == "true");
    CHECK(Global(iCase, "newkind") == "IMPERIAL_STORMTROOPER_SQUAD");
    CHECK(Counted(Global(iCase, "text"), "IMPERIAL_STORMTROOPER_SQUAD") == uSquads + 1);
}

class GameHost
{
public:
    GameHost()
    {
        REQUIRE(FocLua::Open());
        FocLuaContrast::Load();
        REQUIRE(FocLuaScoring::Open("Sandbox_Gateways_Rebel"));
        FocLuaStory::Open();
        REQUIRE(FocLuaPlans::Open(&GalacticSim::Start()));
    }

    ~GameHost()
    {
        FocLuaPlans::Close();
        FocLuaStory::Close();
        FocLuaScoring::Close();
        FocLua::Close();
        EawSetLogSink(0);
    }
};

bool FreePlan(unsigned int, GalacticAi::Estimate* pOut)
{
    pOut->fSeconds = 1.0f;
    return true;
}

void Survives(unsigned int uFrames = 300)
{
    const int iOther = (int)PlayerOf("Underworld");
    const unsigned int uStarted = FocLuaPlans::TallyOf(iOther).uStarted;
    const unsigned int uPasses = GalacticAiGoals::TurnOf(iOther).uPasses;
    Step(uFrames);
    CHECK(GalacticAiGoals::TurnOf(iOther).uPasses > uPasses);
    CHECK(FocLuaPlans::TallyOf(iOther).uStarted > uStarted);
    CHECK(FocLuaPlans::TallyOf(iOther).uStopped == 0);
}

void WriteGoals(Overlay& kOverlay, const std::string& sEquation, const std::string& sFlags, unsigned int uGoals)
{
    std::string sGoals;
    std::string sSet;
    for (unsigned int i = 0; i < uGoals; ++i)
    {
        const std::string sName = "T_Goal" + std::to_string(i);
        sGoals += Equation(sName, Equation("GameMode", "Galactic") + Equation("AIGoalApplicationFlags", sFlags) +
                                      Equation("Category", "Hero") + Equation("Reachability", "Any"));
        sSet += Equation("F_" + sName, Equation("Goal", sName) + Equation("Function", "T_Desire"));
    }
    const std::string sOn =
        Equation("Goals", Equation("Category", "Hero")) + Equation("Plans", Equation("Goal_Category", "Hero"));
    WriteEquations(kOverlay, Equation("T_Desire", sEquation));
    kOverlay.Write("Zz_Goals.xml", Equation("Goals", sGoals), "XML\\AI\\GOALS");
    kOverlay.Write("T_Set.xml", Equation("FunctionSet", sSet), "XML\\AI\\GOALFUNCTIONS");
    kOverlay.Write("Zz_Templates.xml",
                   Equation("AITemplates",
                            Equation("T_Base", Equation("Trigger", "One") + Equation("Priority", "1") +
                                                   Equation("Budget", Equation("Hero", "One")) + Equation("Turn_On", sOn))),
                   "XML\\AI\\TEMPLATES");
    kOverlay.Write("BasicEmpirePlayer.xml",
                   Equation("AIPlayerType", Equation("Name", "BasicEmpire") +
                                                Equation("GalacticFreeStoreScript", "GalacticFreeStore") +
                                                Equation("GoalProposalFunctionSets", "T_Set") +
                                                Equation("Templates", Equation("Galactic", "T_Base"))),
                   "XML\\AI\\PLAYERS");
}
}

TEST_CASE_NAMED(FFocLuaPlansHostile, "Unit::FocLuaPlans::A hostile plan script is contained", "[EngineFilter]")
{
    static unsigned int suScript;
    WatchdogArm(("hostile script " + std::to_string(++suScript)).c_str());
    Overlay kOverlay;
    std::unique_ptr<Conquest> pConquest;
    const auto fnBegin = [&](const char* pcPlots = 0) {
        pConquest.reset(new Conquest("Sandbox_Gateways_Rebel"));
        if (pcPlots)
        {
            pConquest->Story("Rebel", pcPlots);
        }
        pConquest->Begin();
    };
    const auto fnEmpire = [] { return FocLuaPlans::TallyOf((int)PlayerOf("Empire")); };
    SUBCASE("a definition chunk that never ends")
    {
        kOverlay.Write("BuildEconomicStructurePlan.lua", "while true do end\n", "Scripts\\AI");
        fnBegin();
        GameHost kHost;
        CHECK(GalacticAiData::Plans() == 54);
        Survives();
    }
    SUBCASE("a thread that never yields")
    {
        WriteEconomyPlan(kOverlay, "function StructureForce_Thread() while true do end end\n");
        fnBegin();
        GameHost kHost;
        Survives();
        CHECK(fnEmpire().uStopped > 0);
        CHECK(fnEmpire().uSucceeded < fnEmpire().uStarted);
    }
    SUBCASE("a plan that starts again after each failure")
    {
        WriteEconomyPlan(kOverlay, "function StructureForce_Thread() StructureForce.Set_Plan_Result(false) end\n");
        fnBegin();
        GameHost kHost;
        Survives();
        CHECK(fnEmpire().uFailed > 0);
        CHECK(fnEmpire().uStarted <= 100);
    }
    SUBCASE("fleet orders in a loop")
    {
        const char* apcCall[] = { "Move_To(Target)", "Launch_Units()", "Form_Units()", "Land_Units()", "Invade()", "Raid(Target)",
                                 "Activate_Ability() StructureForce.Land_Units()" };
        int iCall = 0;
        DOCTEST_SUBCASE("moves") { iCall = 0; }
        DOCTEST_SUBCASE("launches") { iCall = 1; }
        DOCTEST_SUBCASE("joins") { iCall = 2; }
        DOCTEST_SUBCASE("landings") { iCall = 3; }
        DOCTEST_SUBCASE("invasions") { iCall = 4; }
        DOCTEST_SUBCASE("raids") { iCall = 5; }
        DOCTEST_SUBCASE("abilities") { iCall = 6; }
        kOverlay.Write("BuildEconomicStructurePlan.lua",
                       std::string("require('pgevents')\nfunction Definitions()\n"
                                   "Category = 'Build_Economic_Structure'\nIgnoreTarget = true\n"
                                   "AllowFreeStoreUnits = false\nMagicPlan = true\nMagicPlanStealing = false\n"
                                   "TaskForce = { { 'StructureForce', 'DenyHeroAttach', "
                                   "'Imperial_Stormtrooper_Squad = 2' } } end\n"
                                   "function StructureForce_Thread() StructureForce.Produce_Force(Target)\n"
                                   "StructureForce.Launch_Units() StructureForce.Form_Units()\nwhile true do StructureForce.") +
                           apcCall[iCall] + " end end\n",
                       "Scripts\\AI");
        if (iCall == 5)
        {
            AddExpectedErrorPlain("BUILDECONOMICSTRUCTUREPLAN ends, a call was rejected: Raid: the task force is not raid capable",
                                  EAutomationExpectedErrorFlags::Contains, 0);
        }
        fnBegin();
        GameHost kHost;
        Survives();
        CHECK(fnEmpire().uStarted > 0);
        CHECK((iCall == 5 ? fnEmpire().uErrors : fnEmpire().uStopped) > 0);
        CHECK(GalacticFleets::Alive() < 200);
        CHECK(GalacticConflicts::Count() < GalacticConflicts::kMaxConflicts);
    }
    SUBCASE("perceptions and searches in a loop")
    {
        WriteEquations(kOverlay, Equation("T_One", "Variable_Target.Markup + 1"));
        WriteEconomyPlan(kOverlay,
                         "function StructureForce_Thread() local place = FindPlanet('Kuat') while true do\n"
                         "assert(EvaluatePerception('T_One', PlayerObject, place) >= 1)\n"
                         "assert(FindTarget.Reachable_Target(PlayerObject, 'T_One', 'Friendly', 'Any', 1.0)) end end\n");
        fnBegin();
        LogCapture kLog;
        GameHost kHost;
        const unsigned int uDraws = GalacticRandom::Draws();
        Survives();
        CHECK(fnEmpire().uStopped > 0);
        CHECK(fnEmpire().uErrors == 0);
        CHECK(kLog.Count("foclua budget: BUILDECONOMICSTRUCTUREPLAN") == (int)fnEmpire().uStopped);
        CHECK(kLog.Count("a call was rejected") == 0);
        CHECK(GalacticRandom::Draws() - uDraws < 10000);
    }
    SUBCASE("production without end")
    {
        WriteEconomyPlan(kOverlay,
                         "function StructureForce_Thread() while true do\n"
                         "for i = 1, 1000 do StructureForce.Produce_Force() end coroutine.yield(true) end end\n");
        fnBegin();
        GameHost kHost;
        Survives();
        const int iEmpire = (int)PlayerOf("Empire");
        CHECK(fnEmpire().uStarted > 0);
        CHECK(GalacticAiBuild::Tasks(iEmpire) < 100);
        CHECK(Credits((unsigned int)iEmpire) >= 0.0f);
    }
    SUBCASE("an evaluator that asks for its own equation")
    {
        WriteGoals(kOverlay, "Script_T_Eval.Evaluate {Parameter_Script_String = \"x\"}", "Friendly", 1);
        kOverlay.Write("T_Eval.lua",
                       "function Evaluate(text) return (EvaluatePerception('T_Desire', PlayerObject, Target) or 0) + 1 end\n",
                       "Scripts\\Evaluators");
        AddExpectedErrorPlain("foclua: T_EVAL ends, a call was rejected: EvaluatePerception: T_Desire has no value",
                              EAutomationExpectedMessageFlags::Contains, 0);
        fnBegin();
        GameHost kHost;
        Survives();
        CHECK(fnEmpire().uErrors > 0);
    }
    SUBCASE("an evaluator that burns its budget for each target")
    {
        WriteGoals(kOverlay, "Script_T_Eval.Evaluate {Parameter_Script_String = \"x\"}", "Friendly | Enemy | Neutral", 1);
        kOverlay.Write("T_Eval.lua", "function Evaluate(text) while true do end end\n", "Scripts\\Evaluators");
        fnBegin();
        LogCapture kLog;
        GameHost kHost;
        EawSetLogSink(ForwardLine);
        Survives();
        CHECK(kLog.Count("the evaluator T_EVAL of") == 1);
        CHECK(FocLuaFreeStore::TallyOf((int)PlayerOf("Empire")).uAdded > 0);
    }
    SUBCASE("the first player closes the share in every frame")
    {
        WriteGoals(kOverlay, "Script_T_Eval.Evaluate {Parameter_Script_String = \"x\"}", "Friendly | Enemy | Neutral", 1);
        kOverlay.Write("T_Eval.lua", "function Evaluate(text) for i = 1, 5100000 do end return 0 end\n",
                       "Scripts\\Evaluators");
        fnBegin();
        GameHost kHost;
        Survives(600);
        const int iOther = (int)PlayerOf("Underworld");
        CHECK(GalacticAiGoals::TurnOf(iOther).uPasses > 2);
        CHECK(GalacticAiBuild::TallyOf(iOther).uBought > 0);
        CHECK(FocLua::GetPeaks().auShare[FocLua::kShareAi] >= 5000000);
        CHECK(FocLua::GetPeaks().auShare[FocLua::kShareAi] <= FocLua::kShareBudget);
    }
    SUBCASE("every plan file loops at load")
    {
        for (unsigned int i = 0; i < 20; ++i)
        {
            kOverlay.Write(("A_Loop" + std::to_string(i) + ".lua").c_str(), "while true do end\n", "Scripts\\AI");
        }
        kOverlay.Write("GameScoring.lua", "function Game_Mode_Starting_Event() GlobalValue.Set('map', 'kept') end\n",
                       "Scripts\\Miscellaneous");
        WriteStory(kOverlay,
                   "ServiceRate = 0 pumps = 0\n"
                   "function Read() map = GlobalValue.Get('map') end\n"
                   "function main() while true do pumps = pumps + 1 coroutine.yield(true) end end\n",
                   Elapsed("LATE", "1", Gives("SET_FLAG", "LATE", "1")));
        fnBegin("Test_Plots.xml");
        GameHost kHost;
        CHECK(FocLua::GetPeaks().uLoad <= FocLua::kLoadBudget);
        CHECK(GalacticAiData::Plans() < 55);
        Step(60);
        CHECK(GalacticStory::FindFlag("LATE"));
        CHECK(std::stoi(Global(StoryScript(), "pumps")) > 10);
        GalacticScoring::BattleStart(PlanetOf("Kuat"));
        Call(StoryScript(), "Read");
        CHECK(Global(StoryScript(), "map") == "kept");
    }
    SUBCASE("the share is used up and a story script still runs")
    {
        WriteEconomyPlan(kOverlay, "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
                                   "while true do for i = 1, 5100000 do end coroutine.yield(true) end end\n");
        WriteStory(kOverlay,
                   "ServiceRate = 0 pumps = 0\n"
                   "function main() while true do pumps = pumps + 1 coroutine.yield(true) end end\n",
                   Elapsed("LATE", "1"));
        fnBegin("Test_Plots.xml");
        GameHost kHost;
        AwaitPlan((int)PlayerOf("Empire"), kpcEconomy);
        unsigned int uClosed = 0;
        const int iPumps = std::stoi(Global(StoryScript(), "pumps"));
        for (unsigned int i = 0; i < 30; ++i)
        {
            Step();
            uClosed += FocLua::FrameOpen(FocLua::kShareAi) ? 0 : 1;
        }
        CHECK(uClosed > 0);
        CHECK(std::stoi(Global(StoryScript(), "pumps")) == iPumps + 30);
        Survives();
    }
    SUBCASE("a free store script that reaches for other things")
    {
        kOverlay.Write("GalacticFreeStore.lua",
                       "function Base_Definitions() ServiceRate = 1 end\n"
                       "function main() while 1 do\n"
                       "for _, n in pairs({'TATOOINE', 'KUAT', 'HOTH'}) do local p = FindPlanet(n)\n"
                       "local u = Find_First_Object('DROIDS_TEAM') if u then FreeStore.Move_Object(u, p) end\n"
                       "if last then FreeStore.Move_Object(last, p) end\n"
                       "if PlayerObject.Get_Faction_Name() == 'EMPIRE' then FreeStore.Move_Object(p, p) end end\n"
                       "coroutine.yield(true) end end\n"
                       "function On_Unit_Added(u) last = u end\n",
                       "Scripts\\FreeStore");
        AddExpectedErrorPlain(
            "foclua: GalacticFreeStore ends, a call was rejected: Move_Object expects an object and a planet");
        fnBegin();
        GameHost kHost;
        const unsigned int uRebel = PlayerOf("Rebel");
        unsigned int uBusy = 0;
        for (unsigned int i = 0; i < 120; ++i)
        {
            Step();
            for (unsigned int f = 0; f < GalacticFleets::Count(); ++f)
            {
                const GalacticFleets::Fleet& kFleet = GalacticFleets::At(f);
                uBusy += kFleet.bAlive && kFleet.iOwner == (int)uRebel && kFleet.bOnLeg ? 1 : 0;
            }
        }
        CHECK(uBusy == 0);
        CHECK(FocLuaFreeStore::TallyOf((int)PlayerOf("Empire")).uErrors == 3);
        CHECK(FocLuaFreeStore::TallyOf((int)PlayerOf("Underworld")).uRefused > 0);
    }
    SUBCASE("money that is not money")
    {
        kOverlay.Write("T_Case.lua",
                       "function Less() PlayerObject.Give_Money(-1000000) end\n"
                       "function More() PlayerObject.Give_Money(1000000000) end\n"
                       "function Huge() PlayerObject.Give_Money(1e300) end\n"
                       "function None() PlayerObject.Give_Money(0 / 0) end\n"
                       "function Else() Find_Player('REBEL').Give_Money(1000) end\n",
                       "Scripts\\AI");
        AddExpectedErrorPlain("foclua: T_CASE ends, a call was rejected: Give_Money expects one finite number",
                              EAutomationExpectedMessageFlags::Contains, 2);
        AddExpectedErrorPlain(
            "foclua: T_CASE ends, a call was rejected: Give_Money reaches the player of the script only");
        fnBegin();
        GameHost kHost;
        const unsigned int uEmpire = PlayerOf("Empire");
        const unsigned int uRebel = PlayerOf("Rebel");
        const float fRebel = Credits(uRebel);
        const auto fnCall = [&](const char* pcFunction) {
            const int iCase = AiScript("T_CASE", uEmpire);
            FocLua::CallGlobal(iCase, pcFunction);
            CHECK(JsMath::Finite(Credits(uEmpire)));
            FocLua::CloseInstance(iCase);
        };
        fnCall("Less");
        CHECK(Credits(uEmpire) >= 0.0f);
        fnCall("More");
        const float fCap = Credits(uEmpire);
        CHECK(fCap > 0.0f);
        CHECK(fCap <= 1000000000.0f);
        fnCall("Huge");
        fnCall("None");
        CHECK(Credits(uEmpire) == fCap);
        fnCall("Else");
        CHECK(Credits(uRebel) == fRebel);
    }
    SUBCASE("host functions over long names and lists")
    {
        WriteEquations(kOverlay, Equation("T_Unit", "Variable_Self.HasUnit {Parameter_Type = \"Star_Destroyer\"}"));
        kOverlay.Write("T_Case.lua",
                       "function First() local s = string.rep('x', 65536) for i = 1, 1000 do Find_First_Object(s) end end\n"
                       "function Value() for i = 1, 250000 do EvaluatePerception('T_Unit', PlayerObject) end end\n"
                       "function Move() for i = 1, 40000 do FreeStore.Move_Object(unit, place) end end\n"
                       "function Mark() local m = Apply_Markup(PlayerObject, place, 1)\n"
                       "  for i = 1, 20000 do m = Apply_Markup(PlayerObject, place, 1, m) end end\n"
                       "function Money() for i = 1, 400000 do PlayerObject.Give_Money(1) end end\n",
                       "Scripts\\AI");
        fnBegin();
        GameHost kHost;
        const unsigned int uEmpire = PlayerOf("Empire");
        const char* const apcCalls[] = { "First", "Value", "Move", "Mark", "Money" };
        for (const char* const pcCall : apcCalls)
        {
            CAPTURE(pcCall);
            Step();
            const int iCase = AiScript("T_CASE", uEmpire);
            GivePlace(iCase, EmpirePlanet(0));
            GiveUnit(iCase, Place(EmpirePlanet(1), uEmpire, "Acclamator_Assault_Ship"));
            FocLua::EditPeaks().uEntry = 0;
            CHECK(FocLua::CallGlobal(iCase, pcCall).bBudget);
            printf("hostile %s: %u units, %u objects\n", pcCall, (unsigned int)FocLua::GetPeaks().uEntry,
                   GalacticSim::Objects());
            FocLua::CloseInstance(iCase);
        }
        Survives();
    }
    SUBCASE("a category of many names")
    {
        kOverlay.Write("T_Names.lua",
                       "Category = string.rep('a|', 1000000) TaskForce = { { 'MainForce', 'Star_Destroyer = 1' } }\n",
                       "Scripts\\AI");
        fnBegin();
        LogCapture kLog;
        GameHost kHost;
        EawSetLogSink(ForwardLine);
        CHECK(FocLua::GetPeaks().uEntry >= FocLua::kBudget);
        CHECK(GalacticAiData::Plans() == 55);
        Survives();
    }
    SUBCASE("too many teams and types")
    {
        std::string sTeams;
        std::string sTypes;
        for (unsigned int i = 0; i < 1000; ++i)
        {
            sTeams += "{ 'Force" + std::to_string(i) + "', 'Star_Destroyer = 1' },\n";
            sTypes += "Star_Destroyer | ";
        }
        kOverlay.Write("T_Teams.lua", "Category = 'Build_Economic_Structure' TaskForce = { " + sTeams + " }\n",
                       "Scripts\\AI");
        kOverlay.Write("T_Types.lua",
                       "Category = 'Build_Economic_Structure' TaskForce = { { 'MainForce', '" + sTypes +
                           "Star_Destroyer = 1' } }\n",
                       "Scripts\\AI");
        kOverlay.Write("T_Count.lua",
                       "Category = 'Build_Economic_Structure' TaskForce = { { 'MainForce', 'Star_Destroyer = 1000000' } }\n",
                       "Scripts\\AI");
        fnBegin();
        GameHost kHost;
        CHECK(GalacticAiData::Plans() >= 55);
        CHECK(GalacticAiData::Plans() <= 57);
        Survives();
    }
    SUBCASE("forty plans at once")
    {
        WriteGoals(kOverlay, "1", "Friendly | Enemy | Neutral", 20);
        std::string sCategory;
        for (unsigned int i = 0; i < 20; ++i)
        {
            sCategory += (i ? " | T_Goal" : "T_Goal") + std::to_string(i);
        }
        kOverlay.Write("T_Forty.lua",
                       "Category = '" + sCategory + "'\nIgnoreTarget = true\n"
                       "TaskForce = { { 'MainForce', 'TaskForceRequired', 'Star_Destroyer = 1' } }\n"
                       "function MainForce_Thread() MainForce.Set_As_Goal_System_Removable(false)\n"
                       "while true do coroutine.yield(true) end end\n",
                       "Scripts\\AI");
        fnBegin();
        GameHost kHost;
        GalacticAi::SetEstimate(FreePlan);
        Step(3600);
        GalacticAi::SetEstimate(0);
        CHECK(FocLuaPlans::GetPeaks().uLive == FocLuaPlans::kMaxLive);
        CHECK(fnEmpire().uStarted == FocLuaPlans::kMaxLive);
        CHECK(fnEmpire().uRefused > 0);
        CHECK(FocLua::GetPeaks().uInstances <= FocLua::kMaxInstances);
    }
}

TEST_CASE_NAMED(FFocLuaPlansGame, "Unit::FocLuaPlans::The game order starts the AI", "[EngineFilter]")
{
    for (unsigned int i = 0; i < 2; ++i)
    {
        CAPTURE(i);
        Conquest kConquest("Sandbox_Gateways_Rebel");
        kConquest.Begin();
        CHECK_FALSE(GalacticAi::Active());
        CHECK_FALSE(GalacticAi::ActiveHooks());
        const float fEmpire = Credits(PlayerOf("Empire"));
        Step(30);
        CHECK(Credits(PlayerOf("Empire")) == fEmpire);
        {
            GameHost kHost;
            CHECK(GalacticAi::Active());
            Step(300);
            const char* const apcPlayers[] = { "Empire", "Underworld" };
            for (const char* pcPlayer : apcPlayers)
            {
                CAPTURE(pcPlayer);
                const int iPlayer = (int)PlayerOf(pcPlayer);
                CHECK(GalacticAiGoals::Active(iPlayer) > 0);
                CHECK(FocLuaPlans::TallyOf(iPlayer).uStarted > 0);
                CHECK(FocLuaPlans::TallyOf(iPlayer).uErrors == 0);
                CHECK(GalacticAiBuild::TallyOf(iPlayer).uBought > 0);
            }
            CHECK(FocLuaPlans::TallyOf((int)PlayerOf("Rebel")).uStarted == 0);
        }
        CHECK_FALSE(GalacticAi::ActiveHooks());
        CHECK_FALSE(GalacticAi::Active());
        Step(30);
    }
}
