#include "harness/compare.h"

#include <algorithm>
#include <ctype.h>
#include <map>
#include <regex>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RedEngineFL/Util/RedLog.h"
#include "harness/logparse.h"

static std::vector<std::string> LogLines(const std::string& sText)
{
    std::vector<std::string> kLines;
    size_t uStart = 0;
    while (uStart < sText.size())
    {
        size_t uEnd = sText.find('\n', uStart);
        if (uEnd == std::string::npos)
        {
            uEnd = sText.size();
        }
        std::string sLine = sText.substr(uStart, uEnd - uStart);
        if (!sLine.empty() && sLine[sLine.size() - 1] == '\r')
        {
            sLine.erase(sLine.size() - 1);
        }
        kLines.push_back(sLine);
        uStart = uEnd + 1;
    }
    return kLines;
}

static std::string Trim(const std::string& s)
{
    const size_t uFirst = s.find_first_not_of(" \t");
    if (uFirst == std::string::npos)
    {
        return std::string();
    }
    return s.substr(uFirst, s.find_last_not_of(" \t") - uFirst + 1);
}

std::vector<std::string> MarkerLines(const std::string& sLog, const char* pcMarker)
{
    std::vector<std::string> kOut;
    const std::vector<std::string> kLines = LogLines(sLog);
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        const size_t uAt = kLines[i].find(pcMarker);
        if (uAt != std::string::npos)
        {
            kOut.push_back(kLines[i].substr(uAt));
        }
    }
    return kOut;
}

std::string LastMarkerLine(const std::string& sLog, const char* pcMarker)
{
    const std::vector<std::string> kLines = MarkerLines(sLog, pcMarker);
    return kLines.empty() ? std::string() : kLines.back();
}

bool FindTableRow(const std::string& sTable, const char* pcSection, const std::string& sName, std::string& sRow)
{
    const std::vector<std::string> kLines = LogLines(sTable);
    std::string sSection;
    int iFound = 0;
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        if (pcSection && kLines[i].compare(0, 3, "## ") == 0)
        {
            sSection = kLines[i].substr(3);
            continue;
        }
        if (pcSection && sSection != pcSection)
        {
            continue;
        }
        const std::string sLine = pcSection ? kLines[i] : Trim(kLines[i]);
        if (sLine.empty() || sLine[0] == '#')
        {
            continue;
        }
        const size_t uTab = sLine.find('\t');
        if (uTab != std::string::npos && uTab > 0 && sLine.compare(0, uTab, sName) == 0 && uTab == sName.size())
        {
            sRow = sLine.substr(uTab + 1);
            ++iFound;
        }
    }
    return iFound == 1;
}

bool CompareDigestRow(const std::string& sLog, const std::string& sRow, std::string& sWhy)
{
    const std::string sGot = LastMarkerLine(sLog, "Sim digest ");
    if (sRow.empty() || sGot != sRow)
    {
        sWhy = "digest expected '" + sRow + "', actual '" + sGot + "'";
        return false;
    }
    return true;
}

bool HasDigestTrace(const std::string& sLog, unsigned int uTurn)
{
    char acPattern[96];
    _snprintf(acPattern, sizeof(acPattern) - 1, "Digest trace turn=%u state=0x[0-9A-F]{8} rand=\\d+/\\d+$", uTurn);
    acPattern[sizeof(acPattern) - 1] = 0;
    const std::regex kRx(acPattern);
    const std::vector<std::string> kLines = MarkerLines(sLog, "Digest trace ");
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        if (std::regex_match(kLines[i], kRx))
        {
            return true;
        }
    }
    return false;
}

struct HeapMargin
{
    const char* pcName;
    unsigned int uPercent;
};

static const HeapMargin skHeapMargins[] = {
    {"Runtime", 20}, {"Lua", 42},     {"Application", 49}, {"Debug", 33},
    {"Artist", 50},  {"Gamespy", 50}, {"HUDEditHeap", 50}, {"Ui", 33},
};

static bool ParseLogNumber(const std::string& sDigits, unsigned long long& ullOut)
{
    if (sDigits.empty() || sDigits.size() > 17)
    {
        return false;
    }
    ullOut = 0;
    for (size_t i = 0; i < sDigits.size(); ++i)
    {
        if (sDigits[i] < '0' || sDigits[i] > '9')
        {
            return false;
        }
        ullOut = ullOut * 10 + (unsigned long long)(sDigits[i] - '0');
    }
    return true;
}

static const char* const skRequiredHeaps[] = {"Runtime", "Lua", "Application"};

static void RequireHeaps(const std::string& sSource, const std::set<std::string>& kSeen, std::vector<std::string>& kFails)
{
    for (size_t i = 0; i < sizeof(skRequiredHeaps) / sizeof(skRequiredHeaps[0]); ++i)
    {
        if (!kSeen.count(skRequiredHeaps[i]))
        {
            kFails.push_back(std::string(skRequiredHeaps[i]) + " missing at source=" + sSource);
        }
    }
}

bool CheckHeapHeadroom(const std::string& sLog, std::string& sWhy)
{
    const std::regex kRx("^Memory report heap=(.*) cap=(\\d+) peak=(\\d+) used=(\\d+) allocs=(\\d+) failed=(\\d+)$");
    const std::vector<std::string> kLines = LogLines(sLog);
    std::vector<std::string> kFails;
    std::string sSource = "none";
    std::set<std::string> kBlockHeaps;
    bool bBlock = false;
    int iSeen = 0;
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        const size_t uSource = kLines[i].find("Memory report source=");
        if (uSource != std::string::npos)
        {
            if (bBlock)
            {
                RequireHeaps(sSource, kBlockHeaps, kFails);
            }
            sSource = kLines[i].substr(uSource + 21);
            kBlockHeaps.clear();
            bBlock = true;
            continue;
        }
        const size_t uAt = kLines[i].find("Memory report heap=");
        if (uAt == std::string::npos)
        {
            continue;
        }
        ++iSeen;
        bBlock = true;
        const std::string sLine = kLines[i].substr(uAt);
        std::smatch kMatch;
        unsigned long long ullCap = 0;
        unsigned long long ullPeak = 0;
        unsigned long long ullFailed = 0;
        if (!std::regex_match(sLine, kMatch, kRx) || !ParseLogNumber(kMatch[2].str(), ullCap) ||
            !ParseLogNumber(kMatch[3].str(), ullPeak) || !ParseLogNumber(kMatch[6].str(), ullFailed))
        {
            kFails.push_back("malformed heap line at source=" + sSource + ": '" + sLine + "'");
            continue;
        }
        const std::string sName = kMatch[1].str();
        kBlockHeaps.insert(sName);
        const HeapMargin* pMargin = 0;
        for (size_t j = 0; j < sizeof(skHeapMargins) / sizeof(skHeapMargins[0]); ++j)
        {
            if (sName == skHeapMargins[j].pcName)
            {
                pMargin = &skHeapMargins[j];
            }
        }
        if (!pMargin)
        {
            kFails.push_back(sName + " has no margin at source=" + sSource);
            continue;
        }
        if (ullFailed > 0)
        {
            kFails.push_back(sName + " failed=" + std::to_string(ullFailed) + " at source=" + sSource);
        }
        if (ullPeak * 100 > ullCap * (100 - pMargin->uPercent))
        {
            kFails.push_back(sName + " peak=" + std::to_string(ullPeak) + " cap=" + std::to_string(ullCap) +
                             " is inside the " + std::to_string(pMargin->uPercent) + "% margin at source=" + sSource);
        }
    }
    if (bBlock)
    {
        RequireHeaps(sSource, kBlockHeaps, kFails);
    }
    if (iSeen == 0)
    {
        kFails.push_back("no Memory report heap line");
    }
    sWhy.clear();
    for (size_t i = 0; i < kFails.size(); ++i)
    {
        sWhy += (i ? "; " : "") + kFails[i];
    }
    return kFails.empty();
}

static std::vector<std::string> Words(const std::string& sLine)
{
    std::vector<std::string> kWords;
    size_t uAt = 0;
    while (uAt < sLine.size())
    {
        const size_t uStart = sLine.find_first_not_of(" \t", uAt);
        if (uStart == std::string::npos)
        {
            break;
        }
        const size_t uEnd = sLine.find_first_of(" \t", uStart);
        kWords.push_back(sLine.substr(uStart, uEnd == std::string::npos ? std::string::npos : uEnd - uStart));
        uAt = uEnd == std::string::npos ? sLine.size() : uEnd;
    }
    return kWords;
}

bool HasArgWord(const std::string& sArgs, const std::string& sArg)
{
    const std::vector<std::string> kWords = Words(sArgs);
    return std::find(kWords.begin(), kWords.end(), sArg) != kWords.end();
}

bool CheckMissionClass(const std::string& sClass, unsigned int uTurns, unsigned int uSoakTurns, unsigned int uCap,
                       std::string& sWhy)
{
    if (sClass == "Pass")
    {
        if (uTurns == 0)
        {
            sWhy = "class Pass, but the progress block counted no turns";
            return false;
        }
        if (uTurns >= uCap)
        {
            sWhy = "class Pass, but the run reached the turn cap " + std::to_string(uCap);
            return false;
        }
        return true;
    }
    if (sClass == "TimeOut")
    {
        if (uTurns < uSoakTurns)
        {
            sWhy = "class TimeOut, but the run ended at progress turn " + std::to_string(uTurns) + " before -soakturns " +
                   std::to_string(uSoakTurns);
            return false;
        }
        return true;
    }
    sWhy = "unknown class '" + sClass + "'";
    return false;
}

bool StandardTurnsOk(unsigned int uTurns, unsigned int uSoak, unsigned int uCap, std::string& sWhy)
{
    return CheckMissionClass(uSoak > 0 ? "TimeOut" : "Pass", uTurns, uSoak, uCap, sWhy);
}

bool ProgressCovers(bool bHasProgress, unsigned int uTurns, unsigned int uMissionTurns, unsigned int uSimTurns,
                    std::string& sWhy)
{
    if (!bHasProgress)
    {
        sWhy = "the run has no progress block";
        return false;
    }
    if (uTurns == 0)
    {
        sWhy = "the progress block counted no turns";
        return false;
    }
    if (uSimTurns == 0)
    {
        sWhy = "the game wrote no simulated turn count into the progress block";
        return false;
    }
    if (uMissionTurns < uSimTurns)
    {
        sWhy = "the turns counted in the last mission, " + std::to_string(uMissionTurns) +
               ", are below its simulated turns " + std::to_string(uSimTurns);
        return false;
    }
    return true;
}

bool CheckHeapCaps(const std::string& sLog, const std::string& sCaps, std::string& sWhy)
{
    std::map<std::string, std::string> kCaps;
    for (size_t uStart = 0; uStart < sCaps.size();)
    {
        size_t uEnd = sCaps.find(',', uStart);
        if (uEnd == std::string::npos)
        {
            uEnd = sCaps.size();
        }
        const std::string sItem = sCaps.substr(uStart, uEnd - uStart);
        const size_t uColon = sItem.find(':');
        if (uColon != std::string::npos)
        {
            kCaps[sItem.substr(0, uColon)] = sItem.substr(uColon + 1);
        }
        uStart = uEnd + 1;
    }
    const std::regex kRx("^Memory report heap=(.*) cap=(\\d+) peak=");
    const std::vector<std::string> kLines = LogLines(sLog);
    std::vector<std::string> kFails;
    int iSeen = 0;
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        const size_t uAt = kLines[i].find("Memory report heap=");
        if (uAt == std::string::npos)
        {
            continue;
        }
        ++iSeen;
        const std::string sLine = kLines[i].substr(uAt);
        std::smatch kMatch;
        std::string sFail;
        if (!std::regex_search(sLine, kMatch, kRx))
        {
            sFail = "malformed heap line '" + sLine + "'";
        }
        else
        {
            const std::map<std::string, std::string>::const_iterator it = kCaps.find(kMatch[1].str());
            if (it == kCaps.end())
            {
                sFail = kMatch[1].str() + " has no recorded cap";
            }
            else if (it->second != kMatch[2].str())
            {
                sFail = kMatch[1].str() + " cap=" + kMatch[2].str() + ", recorded " + it->second;
            }
        }
        if (!sFail.empty() && std::find(kFails.begin(), kFails.end(), sFail) == kFails.end())
        {
            kFails.push_back(sFail);
        }
    }
    if (iSeen == 0)
    {
        kFails.push_back("no Memory report heap line");
    }
    sWhy.clear();
    for (size_t i = 0; i < kFails.size(); ++i)
    {
        sWhy += (i ? "; " : "") + kFails[i];
    }
    return kFails.empty();
}
