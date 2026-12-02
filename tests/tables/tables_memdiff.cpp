#include "tables/tables_memdiff.h"

#include <map>
#include <set>

#include "tables/tables_compare.h"

namespace Tables
{

namespace
{

struct MemTable
{
    const char* pcName;
    int iKeyCols;
};

const MemTable kMemTables[] = {
    {"mem-peaks", 4}, {"pool-sizes", 1}, {"cloth-headroom", 1}, {"lua-bins", 3}, {"lua-hist", 2},
};

struct Side
{
    const char* pcName;
    std::vector<CaseLog> kCases;
    std::vector<std::string> kLeftOut;
    bool bLua;
    std::map<std::string, KeyedRows> kTables;
};

Side LoadSide(const char* pcName, const std::vector<CaseLog>& kCases)
{
    Side k;
    k.pcName = pcName;
    k.bLua = false;
    for (size_t i = 0; i < kCases.size(); ++i)
    {
        const std::vector<std::string> kMr = LogLines(kCases[i].kRunLog, "Memory report ", false);
        if (kMr.empty())
        {
            k.kLeftOut.push_back(kCases[i].sName);
            continue;
        }
        k.kCases.push_back(kCases[i]);
        for (size_t j = 0; j < kMr.size() && !k.bLua; ++j)
        {
            k.bLua = StartsWith(kMr[j], "Memory report luaspill ") || StartsWith(kMr[j], "Memory report luahist ");
        }
    }
    return k;
}

bool AddBuilt(Side& kSide, const BuildResult& kBuild, std::string& sWhy)
{
    if (!kBuild.bOk)
    {
        sWhy = kBuild.sWhy;
        return false;
    }
    for (size_t i = 0; i < kBuild.kTables.size(); ++i)
    {
        for (size_t t = 0; t < sizeof(kMemTables) / sizeof(kMemTables[0]); ++t)
        {
            if (kBuild.kTables[i].sName != std::string(kMemTables[t].pcName) + ".txt")
            {
                continue;
            }
            KeyedRows kRows;
            if (!ReadKeyed(Found(JoinText(kBuild.kTables[i].kLines, "\n")), kBuild.kTables[i].sName, kSide.pcName,
                           kMemTables[t].iKeyCols, false, "", kRows, sWhy))
            {
                return false;
            }
            kSide.kTables[kMemTables[t].pcName] = kRows;
        }
    }
    return true;
}

bool BuildSide(Side& kSide, std::string& sWhy)
{
    std::vector<std::string> kNames;
    for (size_t i = 0; i < kSide.kCases.size(); ++i)
    {
        kNames.push_back(kSide.kCases[i].sName);
    }
    const std::string sMissions = JoinText(kNames, "\r\n");
    if (!AddBuilt(kSide, BuildSmokeAllTables(kSide.kCases, sMissions, "memdiff"), sWhy))
    {
        return false;
    }
    return !kSide.bLua || AddBuilt(kSide, BuildLuaTables(kSide.kCases, sMissions, "memdiff"), sWhy);
}

std::vector<std::string> OnlyIn(const std::vector<std::string>& kRows, const std::vector<std::string>& kOther)
{
    std::map<std::string, int> kLeft;
    for (size_t i = 0; i < kOther.size(); ++i)
    {
        ++kLeft[kOther[i]];
    }
    std::vector<std::string> kOut;
    for (size_t i = 0; i < kRows.size(); ++i)
    {
        int& iLeft = kLeft[kRows[i]];
        if (iLeft > 0)
        {
            --iLeft;
        }
        else
        {
            kOut.push_back(kRows[i]);
        }
    }
    return kOut;
}

MemDiffResult Stop(MemDiffResult& k, const std::string& sLine)
{
    k.iExit = 2;
    k.kLines.push_back(sLine);
    return k;
}

}

MemDiffResult MemDiff(const std::vector<CaseLog>& kA, const std::vector<CaseLog>& kB)
{
    MemDiffResult k;
    k.iExit = 0;
    Side akSide[2] = {LoadSide("a", kA), LoadSide("b", kB)};
    for (size_t s = 0; s < 2; ++s)
    {
        if (!akSide[s].kLeftOut.empty())
        {
            k.kLines.push_back(std::string("memdiff run ") + akSide[s].pcName +
                               " left out cases with no Memory report line: " + JoinText(akSide[s].kLeftOut, ", "));
        }
    }
    for (size_t s = 0; s < 2; ++s)
    {
        if (akSide[s].kCases.empty())
        {
            return Stop(k, std::string("[FAIL] memdiff run ") + akSide[s].pcName + " - no case has a Memory report line");
        }
    }
    if (akSide[0].bLua != akSide[1].bLua)
    {
        return Stop(k, std::string("[FAIL] memdiff - only run ") + (akSide[0].bLua ? "a" : "b") +
                           " has luaspill or luahist lines");
    }
    if (!akSide[0].bLua)
    {
        k.kLines.push_back("memdiff lua-bins and lua-hist skipped: no luaspill or luahist line in either run");
    }
    for (size_t s = 0; s < 2; ++s)
    {
        std::string sWhy;
        if (!BuildSide(akSide[s], sWhy))
        {
            return Stop(k, std::string("[FAIL] memdiff run ") + akSide[s].pcName + " - " + sWhy);
        }
    }
    size_t uRows = 0;
    for (size_t t = 0; t < sizeof(kMemTables) / sizeof(kMemTables[0]); ++t)
    {
        const std::string sTable = kMemTables[t].pcName;
        KeyedRows& kRowsA = akSide[0].kTables[sTable];
        KeyedRows& kRowsB = akSide[1].kTables[sTable];
        std::set<std::string> kKeys;
        for (KeyedRows::const_iterator it = kRowsA.begin(); it != kRowsA.end(); ++it)
        {
            kKeys.insert(it->first);
        }
        for (KeyedRows::const_iterator it = kRowsB.begin(); it != kRowsB.end(); ++it)
        {
            kKeys.insert(it->first);
        }
        for (std::set<std::string>::const_iterator it = kKeys.begin(); it != kKeys.end(); ++it)
        {
            const std::vector<std::string>& a = kRowsA[*it];
            const std::vector<std::string>& b = kRowsB[*it];
            const std::vector<std::string> kOnlyA = OnlyIn(a, b);
            const std::vector<std::string> kOnlyB = OnlyIn(b, a);
            for (size_t i = 0; i < kOnlyA.size(); ++i)
            {
                k.kLines.push_back(sTable + " " + *it + " a: " + kOnlyA[i]);
            }
            for (size_t i = 0; i < kOnlyB.size(); ++i)
            {
                k.kLines.push_back(sTable + " " + *it + " b: " + kOnlyB[i]);
            }
            uRows += kOnlyA.size() + kOnlyB.size();
        }
    }
    if (uRows == 0)
    {
        k.kLines.push_back("[PASS] memdiff no differing rows");
        return k;
    }
    k.iExit = 1;
    k.kLines.push_back("[FAIL] memdiff " + std::to_string(uRows) + " differing rows");
    return k;
}

}
