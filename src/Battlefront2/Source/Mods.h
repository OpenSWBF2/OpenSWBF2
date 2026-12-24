#pragma once

namespace Mods
{

struct ModEntry
{
    char acName[64];
    bool bEnabled;
};

void Scan();
int Count();
const char* Name(int i);
const wchar_t* Folder(int i);
const wchar_t* UiFolder();
void RescanShell();
const char* ShellPlatform();
const char* ShellLvlPath();
const wchar_t* ShellFolder();
bool SetOverridesFile(const wchar_t* pcPath);
int ListAll(ModEntry* pEntries, int iMax);
bool WriteEnabled(const char* const* ppcNames, const bool* pbEnabled, int iCount);

}
