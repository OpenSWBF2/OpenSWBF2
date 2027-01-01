#pragma once
#include <stdio.h>
#include <stdlib.h>

extern char gCurrentCase[256];
void WatchdogArm(const char* pcLabel);

const char* FindGameDataRoot();

void SkipCase(const char* pcReason);

void HarnessError(const char* pcReason);

#define SKIP_IF(cond, reason) \
    do \
    { \
        if (cond) \
        { \
            SkipCase(reason); \
        } \
    } while (0)

#define REQUIRE_GAMEDATA() SKIP_IF(FindGameDataRoot() == 0, "GameData not found")

#include <string>
#include <vector>

#include "harness/expect.h"

namespace RedWarning
{
extern void(__cdecl* g_fnLogCallback)(char const*, ...);
}

class LogCapture
{
public:
    LogCapture();
    ~LogCapture();
    bool Contains(const char* pcText) const;
    int Count(const char* pcText) const;
    int IndexOf(const char* pcText) const;

private:
    static void __cdecl Sink(char const* pcLine, ...);
    static std::vector<std::string> sLines;
    void(__cdecl* mpOldCallback)(char const*, ...);
    int meOldSeverity;
};

std::string RepoRoot();
std::string RepoPath(const std::string& sRelPath);
bool ReadRepoText(const char* pcRelPath, std::string& sOut);
bool ReadRepoBytes(const std::string& sRelPath, std::string& sOut);
FILE* OpenRepoFile(const std::string& sRelPath);

struct RepoEntry
{
    std::string sName;
    bool bDir;
};

bool ListRepoFolder(const std::string& sRelDir, const char* pcPattern, std::vector<RepoEntry>& kOut);

template <class TABLE, class VALUE>
bool HashStoreNew(TABLE& kTable, unsigned int uiHash, VALUE* pValue)
{
    const int iBefore = kTable.GetNumEntries();
    kTable.Store(uiHash, pValue);
    return kTable.GetNumEntries() == iBefore + 1;
}

template <class TABLE>
bool HashRemoveOld(TABLE& kTable, unsigned int uiHash)
{
    const int iBefore = kTable.GetNumEntries();
    kTable.Remove(uiHash);
    return kTable.GetNumEntries() == iBefore - 1;
}
