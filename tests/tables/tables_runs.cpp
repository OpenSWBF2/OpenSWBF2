#include "tables/tables_runs.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

namespace Tables
{

FileText ReadDataFile(const std::string& sPath)
{
    FILE* pFile = fopen(sPath.c_str(), "rb");
    if (!pFile)
    {
        return Absent();
    }
    std::string sText;
    char acBuf[65536];
    size_t uRead;
    while ((uRead = fread(acBuf, 1, sizeof(acBuf), pFile)) > 0)
    {
        sText.append(acBuf, uRead);
    }
    fclose(pFile);
    return Found(sText);
}

std::vector<std::string> ListDataFolder(const std::string& sDir)
{
    std::vector<std::string> kNames;
    WIN32_FIND_DATAA kFind;
    HANDLE hFind = FindFirstFileA((sDir + "\\*").c_str(), &kFind);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return kNames;
    }
    do
    {
        if ((kFind.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && strcmp(kFind.cFileName, ".") != 0 &&
            strcmp(kFind.cFileName, "..") != 0)
        {
            kNames.push_back(kFind.cFileName);
        }
    } while (FindNextFileA(hFind, &kFind));
    FindClose(hFind);
    std::sort(kNames.begin(), kNames.end());
    return kNames;
}

std::vector<CaseLog> RunCases(const std::string& sSmokeDir)
{
    std::vector<CaseLog> kCases;
    const std::vector<std::string> kNames = ListDataFolder(sSmokeDir);
    for (size_t i = 0; i < kNames.size(); ++i)
    {
        CaseLog k;
        k.sName = kNames[i];
        k.kRunLog = ReadDataFile(sSmokeDir + "\\" + kNames[i] + "\\run.log");
        k.kFinalScore = ReadDataFile(sSmokeDir + "\\" + kNames[i] + "\\finalscore.log");
        kCases.push_back(k);
    }
    return kCases;
}

}
