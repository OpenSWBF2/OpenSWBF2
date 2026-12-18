#include <windows.h>

#include "pcSaveDevice.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Battlefront2/Source/LuaSaveItems.h"

#include <direct.h>
#include <errno.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>

// STRING: SWBF2 0x007965c0
unsigned short* SAVE_DIRECTORY = (unsigned short*)L"SaveGames";

// GLOBAL: SWBF2 0x007886c0
unsigned short* SFTPrefix[4] = {
    (unsigned short*)L"",
    (unsigned short*)L"profile",
    (unsigned short*)L"gc",
    (unsigned short*)L"rote",
};

// FUNCTION: SWBF2 0x00426200
int SaveDevice::StartCreateFile(const unsigned short* pName, int iType)
{
    wchar_t path[_MAX_PATH];
    wchar_t search[_MAX_PATH];
    _wfinddata_t findData;

    _wmakepath(search, 0, (const wchar_t*)SAVE_DIRECTORY, L"*", L"*");
    _wfullpath(path, search, _MAX_PATH);
    intptr_t hFind = _wfindfirst(path, &findData);
    if (hFind == -1 && errno == ENOENT)
    {
        _wfullpath(path, (const wchar_t*)SAVE_DIRECTORY, _MAX_PATH);
        if (_wmkdir(path) == -1)
        {
            return -1;
        }
    }
    else
    {
        _findclose(hFind);
    }

    _wmakepath(search, 0, (const wchar_t*)SAVE_DIRECTORY, (const wchar_t*)pName,
               (const wchar_t*)SFTPrefix[iType]);
    _wfullpath(path, search, _MAX_PATH);
    FILE* pFile = _wfopen(path, L"wb+");
    if (pFile == 0)
    {
        return -1;
    }
    fclose(pFile);

    int iResult = StartRefreshFileList();
    if (iResult == 0)
    {
        do
            iResult = CycleRefreshFileList();
        while (iResult == 1);
    }
    return iResult;
}

// FUNCTION: SWBF2 0x00425f40
SaveDevice::SaveDevice()
    : mCurFile(0)
    , mLastAsyncResult(0)
{
}

// FUNCTION: SWBF2 0x00425f90
unsigned int SaveDevice::GetFreeSpace()
{
    ULARGE_INTEGER freeToCaller;
    ULARGE_INTEGER total;
    ULARGE_INTEGER totalFree;
    GetDiskFreeSpaceExW(L"\\", &freeToCaller, &total, &totalFree);
    if ((__int64)totalFree.QuadPart > 0xffffffff)
    {
        return 0xffffffff;
    }
    return totalFree.LowPart;
}

// FUNCTION: SWBF2 0x00425fd0
unsigned int SaveDevice::BytesToBlocks(unsigned int uiBytes)
{
    return uiBytes;
}

void SaveDevice::MarkMemoryCard()
{
}

// FUNCTION: SWBF2 0x00425ff0
bool SaveDevice::CheckMemoryCardMark()
{
    return true;
}

// FUNCTION: SWBF2 0x00426320
int SaveDevice::CycleCreateFile(const unsigned short* pName, int iType)
{
    return 0;
}

// FUNCTION: SWBF2 0x00426330
int SaveDevice::StartOpenFile(SaveFile& file, bool bArg)
{
    wchar_t path[_MAX_PATH];
    wchar_t search[_MAX_PATH];

    _wmakepath(search, 0, (const wchar_t*)SAVE_DIRECTORY, (const wchar_t*)file.mFileName,
               (const wchar_t*)SFTPrefix[file.GetType()]);
    _wfullpath(path, search, _MAX_PATH);
    FILE* pFile = _wfopen(path, L"rb+");
    if (pFile == 0)
    {
        return -1;
    }
    file.mFileHandle = pFile;
    mLastAsyncResult = 0;
    return 0;
}

// FUNCTION: SWBF2 0x004263c0
int SaveDevice::CycleOpenFile(SaveFile& file, bool bArg)
{
    return 0;
}

// FUNCTION: SWBF2 0x004263d0
int SaveDevice::StartWriteFile(SaveFile& file, void* pBuf, unsigned int uiSize)
{
    unsigned int uiWritten = fwrite(pBuf, 1, uiSize, file.mFileHandle);
    if (uiWritten != uiSize)
    {
        return -1;
    }
    mLastAsyncResult = uiWritten;
    return 0;
}

// FUNCTION: SWBF2 0x00426410
int SaveDevice::CycleWriteFile(SaveFile& file, void* pBuf, unsigned int uiSize)
{
    return 0;
}

// FUNCTION: SWBF2 0x00426420
int SaveDevice::StartReadFile(SaveFile& file, void* pBuf, unsigned int uiSize)
{
    unsigned int uiRead = fread(pBuf, 1, uiSize, file.mFileHandle);
    if (uiRead != uiSize)
    {
        char acName[128] = {};
        PblUnicode::ustrncnv(acName, file.mFileName, sizeof(acName) - 1);
        char acExt[16] = {};
        if ((unsigned int)file.GetType() < sizeof(SFTPrefix) / sizeof(SFTPrefix[0]))
        {
            PblUnicode::ustrncnv(acExt, SFTPrefix[file.GetType()], sizeof(acExt) - 1);
        }
        LOG(LogLoad, Warning, "Save data rejected short file \"%s.%s\" read %u of %u bytes", acName,
            acExt, uiRead, uiSize);
#ifdef OPENSWBF2_TEST
        SaveRejects::Note();
#endif
        return -5;
    }
    mLastAsyncResult = uiRead;
    return 0;
}

// FUNCTION: SWBF2 0x00426460
int SaveDevice::CycleReadFile(SaveFile& file, void* pBuf, unsigned int uiSize)
{
    return 0;
}

// FUNCTION: SWBF2 0x00426470
int SaveDevice::StartCloseFile(SaveFile& file, bool bArg)
{
    int iResult = fclose(file.mFileHandle);
    file.mFileHandle = 0;
    if (iResult != 0)
    {
        return -1;
    }
    mLastAsyncResult = 0;
    return 0;
}

// FUNCTION: SWBF2 0x004264c0
int SaveDevice::CycleCloseFile(SaveFile& file, bool bArg)
{
    return 0;
}

// FUNCTION: SWBF2 0x004264d0
int SaveDevice::StartDeleteFile(const unsigned short* pName, int iType, int iArg)
{
    wchar_t path[_MAX_PATH];
    wchar_t search[_MAX_PATH];

    _wmakepath(search, 0, (const wchar_t*)SAVE_DIRECTORY, (const wchar_t*)pName,
               (const wchar_t*)SFTPrefix[iType]);
    _wfullpath(path, search, _MAX_PATH);
    if (_wremove(path) != 0 && errno != ENOENT)
    {
        return -1;
    }

    int iResult = StartRefreshFileList();
    if (iResult == 0)
    {
        do
            iResult = CycleRefreshFileList();
        while (iResult == 1);
    }
    return iResult;
}

// FUNCTION: SWBF2 0x00426550
int SaveDevice::CycleDeleteFile(const unsigned short* pName, int iType)
{
    return 0;
}

// FUNCTION: SWBF2 0x00426560
int SaveDevice::StartFormat()
{
    return 0;
}

// FUNCTION: SWBF2 0x00426570
int SaveDevice::CycleFormat()
{
    return 0;
}

// FUNCTION: SWBF2 0x00426580
SaveFile* SaveDevice::FindFileInList(const unsigned short* pName, int iType)
{
    ResetFileIterator();
    for (SaveFile* pFile = GetNextFile(); pFile; pFile = GetNextFile())
    {
        if (pFile->GetType() == iType && PblUnicode::ustrcmp(pName, pFile->GetGameName()) == 0)
        {
            return pFile;
        }
    }
    return 0;
}

static bool LastProfilePath(wchar_t* path, const wchar_t* ext = L"txt")
{
    wchar_t search[_MAX_PATH];
    _wmakepath(search, 0, (const wchar_t*)SAVE_DIRECTORY, L"LastProfile", ext);
    return _wfullpath(path, search, _MAX_PATH) != 0;
}

bool SaveDevice::ModSettingsPath(const unsigned short* pName, wchar_t* path, const wchar_t* ext)
{
    wchar_t name[17];
    unsigned int i = 0;
    for (; pName && i < 16 && pName[i]; ++i)
    {
        const wchar_t c = (wchar_t)pName[i];
        if (c < 32 || wcschr(L"\\/:*?\"<>|", c))
        {
            return false;
        }
        name[i] = c;
    }
    name[i] = 0;
    if (i == 0 || name[0] == L'.' || (i == 16 && pName[16]))
    {
        return false;
    }
    wchar_t search[_MAX_PATH];
    _wmakepath(search, 0, (const wchar_t*)SAVE_DIRECTORY, name, ext);
    return _wfullpath(path, search, _MAX_PATH) != 0;
}

bool SaveDevice::ClaimLastProfile()
{
    static HANDLE shClaim;
    if (shClaim)
    {
        return true;
    }
    wchar_t folder[_MAX_PATH];
    if (!_wfullpath(folder, (const wchar_t*)SAVE_DIRECTORY, _MAX_PATH))
    {
        return false;
    }
    wchar_t resolved[1024];
    wchar_t* pcKey = folder;
    HANDLE hFolder = CreateFileW(folder, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0,
                                 OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, 0);
    if (hFolder != INVALID_HANDLE_VALUE)
    {
        const DWORD uLength = GetFinalPathNameByHandleW(hFolder, resolved, sizeof(resolved) / sizeof(resolved[0]),
                                                        FILE_NAME_NORMALIZED);
        CloseHandle(hFolder);
        if (uLength != 0 && uLength < sizeof(resolved) / sizeof(resolved[0]))
        {
            pcKey = resolved;
        }
    }
    CharLowerW(pcKey);
    unsigned __int64 uHash = 14695981039346656037ULL;
    for (const wchar_t* pc = pcKey; *pc; ++pc)
    {
        uHash = (uHash ^ (unsigned short)*pc) * 1099511628211ULL;
    }
    wchar_t name[64];
    _snwprintf(name, sizeof(name) / sizeof(name[0]), L"Global\\OpenSWBF2LastProfile-%016I64x", uHash);
    HANDLE hClaim = CreateMutexW(0, FALSE, name);
    if (!hClaim)
    {
        return false;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle(hClaim);
        return false;
    }
    shClaim = hClaim;
    return true;
}

bool SaveDevice::ReadLastProfile(unsigned short* pName, unsigned int uiChars)
{
    wchar_t path[_MAX_PATH];
    if (!LastProfilePath(path))
    {
        return false;
    }
    FILE* pFile = _wfopen(path, L"rt, ccs=UTF-16LE");
    if (pFile == 0)
    {
        return false;
    }
    wchar_t line[64] = {};
    fgetws(line, sizeof(line) / sizeof(line[0]), pFile);
    fclose(pFile);
    line[wcscspn(line, L"\r\n")] = 0;
    if (!line[0] || wcslen(line) >= uiChars || wcspbrk(line, L"/\\:*?\"<>|"))
    {
        _wremove(path);
        return false;
    }
    wcscpy((wchar_t*)pName, line);
    return true;
}

void SaveDevice::WriteLastProfile(const unsigned short* pName)
{
    wchar_t path[_MAX_PATH];
    wchar_t temp[_MAX_PATH];
    if (!LastProfilePath(path) || !LastProfilePath(temp, L"tmp"))
    {
        return;
    }
    const bool bName = pName != 0 && pName[0] != 0;
    bool bStored = false;
    if (bName)
    {
        FILE* pFile = _wfopen(temp, L"wt, ccs=UTF-16LE");
        const bool bWritten = pFile && fputws((const wchar_t*)pName, pFile) >= 0;
        const bool bClosed = pFile && fclose(pFile) == 0;
        bStored = bWritten && bClosed &&
                  MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
        if (!bStored)
        {
            _wremove(temp);
            LOG(LogLoad, Warning, "Remembered profile record could not be written, removing it");
        }
    }
    if (!bStored)
    {
        SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    }
    if (!bStored && _wremove(path) != 0 && errno != ENOENT)
    {
        LOG(LogLoad, Warning, "Remembered profile record could not be removed");
    }
}

// FUNCTION: SWBF2 0x00425f80
int SaveDevice::GetStatus()
{
    return 0;
}

// FUNCTION: SWBF2 0x00425fe0
unsigned int SaveDevice::GetFreeFiles()
{
    return 100;
}

// FUNCTION: SWBF2 0x00426000
int SaveDevice::StartRefreshFileList()
{
    _wfinddata_t findData;
    wchar_t ext[256];
    wchar_t name[256];
    wchar_t path[_MAX_PATH];
    wchar_t search[_MAX_PATH];

    EmptyFileList();
    ResetFileIterator();

    _wmakepath(search, 0, (const wchar_t*)SAVE_DIRECTORY, L"*", L"*");
    _wfullpath(path, search, _MAX_PATH);
    intptr_t hFind = _wfindfirst(path, &findData);
    if (hFind != -1)
    {
        do
        {
            if (wcscmp(L".", findData.name) != 0 && wcscmp(L"..", findData.name) != 0)
            {
                _wsplitpath(findData.name, 0, 0, name, ext);
                if (_wcsicmp(ext, L".modsettings") == 0 || _wcsicmp(ext, L".modsettingstmp") == 0)
                {
                    continue;
                }

                int iType = 0;
                if (ext[0])
                {
                    for (int i = 1; i < 4; ++i)
                    {
                        if (wcscmp((const wchar_t*)SFTPrefix[i], ext + 1) == 0)
                        {
                            iType = i;
                            break;
                        }
                    }
                }

                if (mNumFiles < 200)
                {
                    mFileList[mNumFiles++].SetFileInfo((const unsigned short*)name, iType);
                }
            }
        } while (_wfindnext(hFind, &findData) != -1);
    }
    _findclose(hFind);

    mLastAsyncResult = 0;
    return 0;
}

// FUNCTION: SWBF2 0x004261f0
int SaveDevice::CycleRefreshFileList()
{
    return 0;
}

// FUNCTION: SWBF2 0x004265e0
void SaveDevice::ResetFileIterator()
{
    mCurFile = 0;
}

// FUNCTION: SWBF2 0x004265f0
SaveFile* SaveDevice::GetNextFile()
{
    if (mCurFile < mNumFiles)
    {
        return &mFileList[mCurFile++];
    }
    return 0;
}

// FUNCTION: SWBF2 0x00426620
void SaveDevice::EmptyFileList()
{
    mNumFiles = 0;
}
