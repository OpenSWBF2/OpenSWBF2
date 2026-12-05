#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>
#include <string>

#include "Battlefront2/Source/CommandLine.h"
#include "Battlefront2/Source/GameLoop.h"

#include "testutil.h"

namespace
{

void Parse(const char* pcLine)
{
    GameLoop::mMissionScript[0] = 0;
    gExitOnGameOver = false;
    ParseCommandLine(0, pcLine);
}

std::string Mission()
{
    return GameLoop::mMissionScript;
}

}

TEST_CASE_NAMED(FCommandLineTest19, "Unit::CommandLine::command line parser ignores tokens past its argument table", "[EngineFilter]")
{
    std::string sLine;
    for (int n = 0; n < 300; ++n)
    {
        sLine += "a ";
    }
    Parse((sLine + "geo1c_con").c_str());
    CHECK(Mission() == "a");
}

TEST_CASE_NAMED(FCommandLineTest21, "Unit::CommandLine::command line repeat count takes any digits and clamps them", "[EngineFilter]")
{
    CHECK(CommandLineRepeatCount("3", 1) == 3);
    CHECK(CommandLineRepeatCount("0", 1) == 1);
    CHECK(CommandLineRepeatCount("9", 1) == 9);
    CHECK(CommandLineRepeatCount("16", 2) == 16);
    CHECK(CommandLineRepeatCount("17", 2) == 16);
    CHECK(CommandLineRepeatCount("00", 2) == 1);
    CHECK(CommandLineRepeatCount("99999999999", 11) == 16);
    CHECK(CommandLineRepeatCount("abc", 3) == -1);
    CHECK(CommandLineRepeatCount("12x", 3) == -1);
    CHECK(CommandLineRepeatCount("", 0) == -1);
}
