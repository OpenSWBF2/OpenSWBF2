#include "tables/tables_compare.h"

#include <regex>

#include "harness/compare.h"

namespace Tables
{

namespace
{

TableVerdict Thrown(const std::string& sWhy)
{
    TableVerdict k;
    k.bOk = false;
    k.bThrown = true;
    k.sLine = sWhy;
    return k;
}

TableVerdict Verdict(bool bOk, const std::string& sLine, const std::vector<std::string>& kProblems)
{
    TableVerdict k;
    k.bOk = bOk;
    k.bThrown = false;
    k.sLine = sLine;
    k.kProblems = kProblems;
    return k;
}

std::string KeyOf(const std::string& sLine, int iKeyCols)
{
    const std::vector<std::string> kCols = SplitTabs(sLine);
    std::vector<std::string> kKey;
    for (int i = 0; i < iKeyCols && (size_t)i < kCols.size(); ++i)
    {
        kKey.push_back(kCols[(size_t)i]);
    }
    return JoinText(kKey, "\t");
}

std::vector<std::string> SortedKeys(const KeyedRows& kRows)
{
    std::vector<std::string> k;
    for (KeyedRows::const_iterator it = kRows.begin(); it != kRows.end(); ++it)
    {
        k.push_back(it->first);
    }
    CultureSort(k, true);
    return k;
}

}

std::string VerdictText(const TableVerdict& kVerdict)
{
    std::string s = kVerdict.sLine + "\n";
    for (size_t i = 0; i < kVerdict.kProblems.size(); ++i)
    {
        s += "    " + kVerdict.kProblems[i] + "\n";
    }
    return s;
}

bool ReadKeyed(const FileText& kText, const std::string& sName, const std::string& sDir, int iKeyCols, bool bOffThread,
               const std::string& sSkipRx, KeyedRows& kRows, std::string& sWhy)
{
    if (!kText.bFound)
    {
        sWhy = sName + " not found in " + sDir;
        return false;
    }
    std::regex kSkip;
    if (!sSkipRx.empty())
    {
        kSkip = std::regex(sSkipRx);
    }
    int iCount = 0;
    const std::vector<std::string> kLines = ReadAllLines(kText.sText);
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        std::string sLine = kLines[i];
        if (bOffThread)
        {
            if (sLine == "## sound-on")
            {
                break;
            }
            if (StartsWith(sLine, "case\t"))
            {
                continue;
            }
            std::vector<std::string> kCols = SplitTabs(sLine);
            if (kCols.size() > 4)
            {
                kCols.erase(kCols.begin() + 1);
                sLine = JoinText(kCols, "\t");
            }
        }
        if (sLine.empty() || StartsWith(sLine, "#") || StartsWith(sLine, "mission\t"))
        {
            continue;
        }
        ++iCount;
        const std::string sKey = KeyOf(sLine, iKeyCols);
        if (!sSkipRx.empty() && std::regex_search(sKey, kSkip))
        {
            continue;
        }
        kRows[sKey].push_back(sLine);
    }
    if (iCount == 0)
    {
        sWhy = sName + " in " + sDir + " has no rows";
        return false;
    }
    return true;
}

TableVerdict CompareTable(const std::string& sLabel, const std::string& sName, int iKeyCols, bool bOffThread,
                          const std::string& sSkipRx, const std::string& sBaseDir, const FileText& kBase,
                          const std::string& sTablesDir, const FileText& kNew)
{
    KeyedRows kB;
    KeyedRows kT;
    std::string sWhy;
    if (!ReadKeyed(kBase, sName, sBaseDir, iKeyCols, bOffThread, sSkipRx, kB, sWhy) ||
        !ReadKeyed(kNew, sName, sTablesDir, iKeyCols, bOffThread, sSkipRx, kT, sWhy))
    {
        return Thrown(sWhy);
    }
    std::vector<std::string> kBad;
    if (kB.empty())
    {
        kBad.push_back("no baseline rows to compare");
    }
    const std::vector<std::string> kBaseKeys = SortedKeys(kB);
    for (size_t i = 0; i < kBaseKeys.size(); ++i)
    {
        const std::string& k = kBaseKeys[i];
        KeyedRows::const_iterator it = kT.find(k);
        if (it == kT.end())
        {
            kBad.push_back(k + " missing from tables");
            continue;
        }
        const std::vector<std::string>& b = kB[k];
        const std::vector<std::string>& t = it->second;
        const size_t n = b.size() > t.size() ? b.size() : t.size();
        for (size_t j = 0; j < n; ++j)
        {
            const std::string bl = j < b.size() ? b[j] : std::string("<none>");
            const std::string tl = j < t.size() ? t[j] : std::string("<none>");
            if (tl != bl)
            {
                kBad.push_back("tables '" + tl + "' baseline '" + bl + "'");
                break;
            }
        }
    }
    const std::vector<std::string> kNewKeys = SortedKeys(kT);
    for (size_t i = 0; i < kNewKeys.size(); ++i)
    {
        if (!kB.count(kNewKeys[i]))
        {
            kBad.push_back(kNewKeys[i] + " not in baseline");
        }
    }
    const std::string sKeys = " keys=" + std::to_string(kB.size());
    return Verdict(kBad.empty(), (kBad.empty() ? "[PASS] " : "[FAIL] ") + sLabel + sKeys, kBad);
}

TableVerdict CompareTableBytes(const std::string& sLabel, const std::string& sName, const std::string& sBaseDir,
                               const FileText& kBase, const std::string& sTablesDir, const FileText& kNew)
{
    if (!kBase.bFound)
    {
        return Thrown(sName + " not found in " + sBaseDir);
    }
    std::vector<std::string> kBad;
    if (!kNew.bFound)
    {
        kBad.push_back(sName + " not found in " + sTablesDir);
        return Verdict(false, "[FAIL] " + sLabel, kBad);
    }
    const std::vector<std::string> kBl = ReadAllLines(kBase.sText);
    if (kBase.sText.empty())
    {
        kBad.push_back(sName + " in " + sBaseDir + " is empty");
        return Verdict(false, "[FAIL] " + sLabel, kBad);
    }
    const std::string sLines = " lines=" + std::to_string(kBl.size());
    std::string sBytes;
    if (CompareBytes(kBase.sText, kNew.sText, sBytes))
    {
        return Verdict(true, "[PASS] " + sLabel + sLines, kBad);
    }
    const std::vector<std::string> kTl = ReadAllLines(kNew.sText);
    const size_t n = kBl.size() > kTl.size() ? kBl.size() : kTl.size();
    std::string sMsg = "bytes differ with equal lines (line endings or final newline): tables " +
                       std::to_string(kNew.sText.size()) + " bytes, baseline " + std::to_string(kBase.sText.size()) +
                       " bytes";
    for (size_t i = 0; i < n; ++i)
    {
        const std::string x = i < kBl.size() ? kBl[i] : std::string("<none>");
        const std::string y = i < kTl.size() ? kTl[i] : std::string("<none>");
        if (y != x)
        {
            sMsg = "line " + std::to_string(i + 1) + ": tables '" + y + "' baseline '" + x + "'";
            break;
        }
    }
    kBad.push_back(sMsg);
    return Verdict(false, "[FAIL] " + sLabel + sLines, kBad);
}

std::string BaselineDirFor(const std::string& sName, const CompareInput& kIn)
{
    if (kIn.sPlatform == "Win64" && kIn.fnRead(JoinPath(kIn.sBaseX64, sName)).bFound)
    {
        return kIn.sBaseX64;
    }
    return kIn.sBaseX86;
}

std::vector<TableVerdict> CompareMode(ReaderKind eKind, const CompareInput& kIn)
{
    std::vector<TableVerdict> kOut;
    const std::string sMode = KindName(eKind);
    if (eKind == kReadCommit || eKind == kReadX87Inventory || eKind == kReadUnit || eKind == kReadVerify)
    {
        kOut.push_back(Verdict(false, "[FAIL] tables:" + sMode + " - not a table compare", std::vector<std::string>()));
        return kOut;
    }
    const std::vector<Reader> kEntries = SelectReaders(eKind, kIn.sPlatform);
    if (kEntries.empty())
    {
        kOut.push_back(Verdict(false, "[FAIL] tables:" + sMode + " - no reader map entry for -" + sMode + " on " +
                                          kIn.sPlatform,
                               std::vector<std::string>()));
        return kOut;
    }
    for (size_t i = 0; i < kEntries.size(); ++i)
    {
        const Reader& e = kEntries[i];
        kOut.push_back(CompareEntry(e, kIn));
        if (kOut.back().bThrown)
        {
            return kOut;
        }
    }
    return kOut;
}

TableVerdict CompareEntry(const Reader& e, const CompareInput& kIn)
{
    const std::string sFile = e.pcFile;
    const std::string sDir = BaselineDirFor(sFile, kIn);
    if (e.iKeyCols > 0)
    {
        return CompareTable(e.pcLabel, sFile, e.iKeyCols, e.bOffThread, e.pcSkipRx ? e.pcSkipRx : "", sDir,
                            kIn.fnRead(JoinPath(sDir, sFile)), kIn.sTables, kIn.fnRead(JoinPath(kIn.sTables, sFile)));
    }
    return CompareTableBytes(e.pcLabel, sFile, sDir, kIn.fnRead(JoinPath(sDir, sFile)), kIn.sTables,
                             kIn.fnRead(JoinPath(kIn.sTables, sFile)));
}

bool ModeFailed(const std::vector<TableVerdict>& kVerdicts)
{
    for (size_t i = 0; i < kVerdicts.size(); ++i)
    {
        if (!kVerdicts[i].bOk)
        {
            return true;
        }
    }
    return false;
}

}
