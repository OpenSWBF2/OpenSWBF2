#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>

#include <regex>
#include <string>

#include "testutil.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

char sLast[1100];
int sSeen;

void __cdecl Record(int iSeverity, int iCategory, char const* pcLine)
{
    ++sSeen;
    strncpy(sLast, pcLine, sizeof(sLast) - 1);
    sLast[sizeof(sLast) - 1] = 0;
    TestLogObserver(iSeverity, iCategory, pcLine);
}

struct Scope
{
    RedLog::Observer mOld;
    Scope()
    {
        RedLog::ResetForTest();
        sSeen = 0;
        sLast[0] = 0;
        mOld = RedLog::gObserver;
        RedLog::gObserver = Record;
    }
    ~Scope()
    {
        RedLog::gObserver = mOld;
        RedLog::ResetForTest();
    }
};

}

TEST_CASE_NAMED(FRedlogCoreTest3, "Unit::RedlogCore::redlog caps line length", "[EngineFilter]")
{
    Scope scope;
    LogCapture capture;
    AddExpectedError("zzzz");
    char acBig[3000];
    memset(acBig, 'z', sizeof(acBig) - 1);
    acBig[sizeof(acBig) - 1] = 0;
    RedLog::Write(RedLog::LogCore, RedLog::Error, "x.cpp", 1, "%s", acBig);
    CHECK(strlen(sLast) <= 1023);
    CHECK(sLast[strlen(sLast) - 1] == '\n');
}

TEST_CASE_NAMED(FRedlogCoreTest10, "Unit::RedlogCore::redlog treats arguments as data", "[EngineFilter]")
{
    Scope scope;
    LogCapture capture;
    AddExpectedErrorPlain("name %n%s");
    LOG(LogCore, Error, "name %s", "%n%s");
    CHECK(strstr(sLast, "name %n%s\n") != nullptr);
    CHECK(capture.Contains("name %n%s"));
}

TEST_CASE_NAMED(FRedlogCoreRepeats, "Unit::RedlogCore::galactic lines of one place thin out", "[EngineFilter]")
{
    Scope kScope;
    for (int i = 0; i < 100000; ++i)
    {
        LOG(LogEaw, Inform, "the same place %d", i);
    }
    CHECK(sSeen == 1024 + 6);
    CHECK((strstr(sLast, "the same place 65535 (line 65536 from here, the next at 131072)") != 0));
    LOG(LogEaw, Inform, "another place");
    CHECK(sSeen == 1024 + 7);
    for (int i = 0; i < 2000; ++i)
    {
        LOG(LogCore, Inform, "another category %d", i);
    }
    CHECK(sSeen == 1024 + 7 + 2000);
    RedLog::ResetRepeats();
    for (int i = 0; i < 2000; ++i)
    {
        LOG(LogEaw, Inform, "the next conquest %d", i);
    }
    CHECK(sSeen == 1024 + 7 + 2000 + 1024);
}
