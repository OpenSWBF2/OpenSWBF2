#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>
#include <stdio.h>
#include <string>

#include "RedEngineFL/Util/RedWarning.h"

namespace
{

std::string ReadWholeFile(const std::string& sPath)
{
    std::string sData;
    FILE* pFile = fopen(sPath.c_str(), "rb");
    if (pFile)
    {
        char acBuf[512];
        size_t uiRead;
        while ((uiRead = fread(acBuf, 1, sizeof(acBuf), pFile)) > 0)
        {
            sData.append(acBuf, uiRead);
        }
        fclose(pFile);
    }
    return sData;
}

std::string TempDir()
{
    char acTemp[MAX_PATH];
    GetTempPathA(MAX_PATH, acTemp);
    return std::string(acTemp);
}

void LogOne(const std::string& sPath, const char* pcMessage)
{
    RedWarning::SetLogFileName(sPath.c_str());
    RedWarning::SetSeverityToDestination(RED_LOG_DESTINATION_INDEX_FILE, RedWarning::RED_SEVERITY_INFORM);
    RedWarning::SetLogData(RedWarning::RED_SEVERITY_INFORM);
    RedWarning::LogMessage("%s\n", pcMessage);
    RedWarning::SetSeverityToDestination(RED_LOG_DESTINATION_INDEX_FILE, RedWarning::RED_SEVERITY_NONE);
}

}

TEST_CASE_NAMED(FRedwarningLogTest1, "Unit::RedwarningLog::file log writes percent text literally", "[EngineFilter]")
{
    std::string sPath = TempDir() + "owb2_pct.log";
    DeleteFileA(sPath.c_str());
    LogOne(sPath, "100%d%x marker");
    std::string sData = ReadWholeFile(sPath);
    CHECK(sData.find("100%d%x marker") != std::string::npos);
    DeleteFileA(sPath.c_str());
}

TEST_CASE_NAMED(FRedwarningLogTest2, "Unit::RedwarningLog::log file name accepts a long path", "[EngineFilter]")
{
    std::string sDir = TempDir() + "owb2_long_directory_name_one";
    std::string sDir2 = sDir + "\\owb2_long_directory_name_two_padding_padding";
    std::string sDir3 = sDir2 + "\\owb2_long_directory_name_three_padding_padding";
    CreateDirectoryA(sDir.c_str(), 0);
    CreateDirectoryA(sDir2.c_str(), 0);
    CreateDirectoryA(sDir3.c_str(), 0);
    std::string sPath = sDir3 + "\\owb2_long_file_name_padding_padding_padding.log";
    REQUIRE(sPath.size() > 150);
    REQUIRE(sPath.size() < MAX_PATH);
    LogOne(sPath, "long path marker");
    std::string sData = ReadWholeFile(sPath);
    CHECK(sData.find("long path marker") != std::string::npos);
    DeleteFileA(sPath.c_str());
    RemoveDirectoryA(sDir3.c_str());
    RemoveDirectoryA(sDir2.c_str());
    RemoveDirectoryA(sDir.c_str());
}
