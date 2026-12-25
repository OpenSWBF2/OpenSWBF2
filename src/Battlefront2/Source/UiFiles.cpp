#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "UiFiles.h"
#include "RedEngineFL/Util/RedLog.h"

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

#include "CommandLine.h"
#include "Mods.h"
#include "NetSetup.h"

namespace UiFiles
{

const wchar_t kSystemFontName[] = L"ariblk.ttf";

namespace
{

struct AllowedFile
{
    const char* pcExtension;
    unsigned long long ullCap;
};

const AllowedFile skAllowed[] = {
    { ".rml", 65536 },
    { ".rcss", 65536 },
};

const unsigned int kPathChars = 1024;
const size_t kMaxNameBytes = 200;
const unsigned long long kSystemFontCap = 8388608;
const int kMaxDepth = 64;
const size_t kMaxValue = 256;
const size_t kMaxRun = 2048;

struct OpenFile
{
    Rml::String kData;
    size_t uiPosition;
};

struct HandleCloser
{
    HANDLE hFile;
    ~HandleCloser()
    {
        CloseHandle(hFile);
    }
};

struct Scan
{
    const char* pcData;
    size_t uiSize;
    size_t uiAt;
};

enum FindResult
{
    FIND_FOUND,
    FIND_END,
    FIND_ERROR,
    FIND_TOO_LONG
};

bool Space(char c)
{
    return c == '\r' || c == '\n' || c == ' ' || c == '\t';
}

bool Peek(Scan& kScan, const char* pcText, bool bConsume)
{
    const size_t uiStart = kScan.uiAt;
    bool bFound = true;
    for (int i = 0; pcText[i];)
    {
        if (kScan.uiAt >= kScan.uiSize)
        {
            bFound = false;
            break;
        }
        const char c = kScan.pcData[kScan.uiAt];
        if (i == 0 && Space(c))
        {
            ++kScan.uiAt;
            continue;
        }
        if (c != pcText[i])
        {
            bFound = false;
            break;
        }
        ++i;
        ++kScan.uiAt;
    }
    if (!bConsume || !bFound)
    {
        kScan.uiAt = uiStart;
    }
    return bFound;
}

bool FindWord(Scan& kScan, const char* pcTerminators, size_t& uiStart, size_t& uiLength)
{
    uiStart = kScan.uiAt;
    uiLength = 0;
    while (kScan.uiAt < kScan.uiSize)
    {
        const char c = kScan.pcData[kScan.uiAt];
        if (Space(c))
        {
            if (uiLength != 0)
            {
                return true;
            }
            ++kScan.uiAt;
            continue;
        }
        if (strchr(pcTerminators, c))
        {
            return uiLength != 0;
        }
        if (uiLength == 0)
        {
            uiStart = kScan.uiAt;
        }
        ++uiLength;
        ++kScan.uiAt;
    }
    return false;
}

bool BracketError(bool& bBrackets, bool& bString, char c, char cPrevious)
{
    if (!bBrackets)
    {
        if (c == '{' && cPrevious == '{')
        {
            bBrackets = true;
            return false;
        }
        return c == '}' && cPrevious == '}';
    }
    if (c == '\'')
    {
        bString = !bString;
    }
    if (bString)
    {
        return false;
    }
    if (c == '}' && cPrevious == '}')
    {
        bBrackets = false;
        return false;
    }
    return (c == '{' && cPrevious == '{') || (cPrevious == '}' && c != '}' && c != '\'') ||
           (cPrevious == '/' && c == '>') || (cPrevious == '<' && c == '/');
}

FindResult FindString(Scan& kScan, const char* pcText, bool bBracketed)
{
    bool bBrackets = false;
    bool bString = false;
    char cPrevious = 0;
    size_t uiExpression = 0;
    while (kScan.uiAt < kScan.uiSize)
    {
        const char c = kScan.pcData[kScan.uiAt];
        if (bBracketed)
        {
            const bool bWasIn = bBrackets;
            if (BracketError(bBrackets, bString, c, cPrevious))
            {
                return FIND_ERROR;
            }
            uiExpression = bWasIn ? uiExpression + 1 : 0;
            if (uiExpression > kMaxValue)
            {
                return FIND_TOO_LONG;
            }
        }
        if (c == pcText[0] && !bBrackets && Peek(kScan, pcText, true))
        {
            return FIND_FOUND;
        }
        cPrevious = c;
        ++kScan.uiAt;
    }
    return FIND_END;
}

const char* CheckStyle(const char* pcData, size_t uiSize)
{
    size_t uiRun = 0;
    bool bComment = false;
    for (size_t i = 0; i < uiSize; ++i)
    {
        const char c = pcData[i];
        const char cNext = i + 1 < uiSize ? pcData[i + 1] : 0;
        if (bComment)
        {
            if (c == '*' && cNext == '/')
            {
                bComment = false;
                ++i;
            }
            continue;
        }
        if (c == '/' && cNext == '*')
        {
            bComment = true;
            ++i;
            continue;
        }
        if (c == '{' || c == '}')
        {
            uiRun = 0;
            continue;
        }
        if (++uiRun > kMaxRun)
        {
            return "style rule too long";
        }
    }
    return 0;
}

bool HasWord(const char* pcData, size_t uiSize, const char* pcWord)
{
    const size_t uiWord = strlen(pcWord);
    for (size_t i = 0; i + uiWord <= uiSize; ++i)
    {
        if (_strnicmp(pcData + i, pcWord, uiWord) == 0)
        {
            return true;
        }
    }
    return false;
}

FindResult ReadAttributes(Scan& kScan)
{
    for (;;)
    {
        size_t uiStart = 0;
        size_t uiLength = 0;
        if (!FindWord(kScan, "=/>", uiStart, uiLength))
        {
            return FIND_END;
        }
        if (Peek(kScan, "=", true))
        {
            if (Peek(kScan, "\"", true) || Peek(kScan, "'", true))
            {
                const char acQuote[2] = { kScan.pcData[kScan.uiAt - 1], 0 };
                uiStart = kScan.uiAt;
                if (FindString(kScan, acQuote, false) != FIND_FOUND)
                {
                    return FIND_END;
                }
                uiLength = kScan.uiAt - 1 - uiStart;
            }
            else if (!FindWord(kScan, "/>", uiStart, uiLength))
            {
                return FIND_END;
            }
            if (uiLength > kMaxValue)
            {
                return FIND_TOO_LONG;
            }
        }
        if (Peek(kScan, "/", false) || Peek(kScan, ">", false))
        {
            return FIND_FOUND;
        }
    }
}

bool ReadRawTag(Scan& kScan, const char* pcTag, size_t& uiEnd)
{
    for (;;)
    {
        if (FindString(kScan, "<", false) != FIND_FOUND)
        {
            return false;
        }
        uiEnd = kScan.uiAt - 1;
        if (!Peek(kScan, "/", false))
        {
            continue;
        }
        const size_t uiStart = kScan.uiAt;
        if (FindString(kScan, ">", false) != FIND_FOUND)
        {
            continue;
        }
        const char* pcName = (const char*)memchr(kScan.pcData + uiStart, '/', kScan.uiAt - 1 - uiStart) + 1;
        const char* pcEnd = kScan.pcData + kScan.uiAt - 1;
        while (pcName < pcEnd && Space(*pcName))
        {
            ++pcName;
        }
        while (pcEnd > pcName && Space(pcEnd[-1]))
        {
            --pcEnd;
        }
        if ((size_t)(pcEnd - pcName) == strlen(pcTag) && _strnicmp(pcName, pcTag, strlen(pcTag)) == 0)
        {
            return true;
        }
    }
}

const char* CheckMarkup(const char* pcData, size_t uiSize)
{
    if (HasWord(pcData, uiSize, "template"))
    {
        return "templates are not allowed";
    }
    if (HasWord(pcData, uiSize, "data-rml"))
    {
        return "data-rml is not allowed";
    }
    Scan kScan = { pcData, uiSize, 0 };
    if (Peek(kScan, "<?", true))
    {
        FindString(kScan, ">", false);
    }
    int iDepth = 0;
    for (;;)
    {
        const FindResult eText = FindString(kScan, "<", true);
        if (eText == FIND_TOO_LONG)
        {
            return "data expression too long";
        }
        if (eText != FIND_FOUND)
        {
            return 0;
        }
        if (Peek(kScan, "!--", true))
        {
            if (FindString(kScan, "-->", false) != FIND_FOUND)
            {
                return 0;
            }
            continue;
        }
        if (Peek(kScan, "![CDATA[", true))
        {
            FindString(kScan, "]]>", false);
            continue;
        }
        if (Peek(kScan, "/", true))
        {
            if (iDepth <= 0 || FindString(kScan, ">", false) != FIND_FOUND || --iDepth == 0)
            {
                return 0;
            }
            continue;
        }
        if (++iDepth > kMaxDepth)
        {
            return "nesting too deep";
        }
        size_t uiName = 0;
        size_t uiNameLength = 0;
        if (!FindWord(kScan, "/>", uiName, uiNameLength))
        {
            return 0;
        }
        bool bOpened = false;
        if (Peek(kScan, ">", true))
        {
            bOpened = true;
        }
        else if (Peek(kScan, "/", true) && Peek(kScan, ">", true))
        {
            --iDepth;
        }
        else
        {
            const FindResult eAttributes = ReadAttributes(kScan);
            if (eAttributes == FIND_TOO_LONG)
            {
                return "attribute value too long";
            }
            if (eAttributes != FIND_FOUND)
            {
                return 0;
            }
            if (Peek(kScan, ">", true))
            {
                bOpened = true;
            }
            else if (Peek(kScan, "/", true) && Peek(kScan, ">", true))
            {
                --iDepth;
            }
            else
            {
                return 0;
            }
        }
        const char* pcName = pcData + uiName;
        const bool bStyle = uiNameLength == 5 && _strnicmp(pcName, "style", 5) == 0;
        const bool bScript = uiNameLength == 6 && _strnicmp(pcName, "script", 6) == 0;
        if (bOpened && (bStyle || bScript))
        {
            const size_t uiStart = kScan.uiAt;
            size_t uiEnd = uiStart;
            if (!ReadRawTag(kScan, bStyle ? "style" : "script", uiEnd))
            {
                return 0;
            }
            --iDepth;
            const char* pcReason = bStyle ? CheckStyle(pcData + uiStart, uiEnd - uiStart) : 0;
            if (pcReason)
            {
                return pcReason;
            }
        }
    }
}

wchar_t sacRoot[kPathChars];
size_t suRootLength = 0;
int siRootState = 0;
wchar_t sacOverlay[kPathChars];
size_t suOverlayLength = 0;
wchar_t sacOverlayFolder[MAX_PATH];
bool sbOverlayRead = false;

bool RootAt(int iRoot, const wchar_t*& rpcRoot, size_t& ruiLength)
{
    if (siRootState <= 0 || iRoot < 0 || iRoot >= (suOverlayLength ? 2 : 1))
    {
        return false;
    }
    const bool bOverlay = suOverlayLength && iRoot == 0;
    rpcRoot = bOverlay ? sacOverlay : sacRoot;
    ruiLength = bOverlay ? suOverlayLength : suRootLength;
    return true;
}

bool FinalPath(HANDLE hFile, wchar_t* pcOut, size_t& uiLength)
{
    const DWORD uLength = GetFinalPathNameByHandleW(hFile, pcOut, kPathChars, FILE_NAME_NORMALIZED);
    if (uLength == 0 || uLength >= kPathChars)
    {
        return false;
    }
    CharLowerBuffW(pcOut, uLength);
    uiLength = uLength;
    return true;
}

bool NameChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
           c == '-' || c == '/' || c == '\\';
}

const char* CheckName(const Rml::String& kPath, unsigned long long& ullCap)
{
    const size_t uiLength = kPath.size();
    if (uiLength == 0)
    {
        return "empty name";
    }
    if (uiLength > kMaxNameBytes)
    {
        return "name too long";
    }
    if (kPath.find(':') != Rml::String::npos)
    {
        return "drive or stream name";
    }
    if (kPath[0] == '/' || kPath[0] == '\\')
    {
        return "absolute path";
    }
    size_t uiStart = 0;
    for (size_t i = 0; i <= uiLength; ++i)
    {
        const char c = i < uiLength ? kPath[i] : '/';
        if (!NameChar(c))
        {
            return "character not allowed";
        }
        if (c == '/' || c == '\\')
        {
            const size_t uiPart = i - uiStart;
            if (uiPart == 0)
            {
                return "empty path component";
            }
            if (uiPart <= 2 && kPath.compare(uiStart, uiPart, "..", uiPart) == 0)
            {
                return "dot path component";
            }
            uiStart = i + 1;
        }
    }
    const size_t uiDot = kPath.rfind('.');
    const size_t uiSlash = kPath.find_last_of("/\\");
    if (uiDot == Rml::String::npos || (uiSlash != Rml::String::npos && uiDot < uiSlash))
    {
        return "extension not allowed";
    }
    for (size_t i = 0; i < sizeof(skAllowed) / sizeof(skAllowed[0]); ++i)
    {
        if (_stricmp(kPath.c_str() + uiDot, skAllowed[i].pcExtension) == 0)
        {
            ullCap = skAllowed[i].ullCap;
            return 0;
        }
    }
    return "extension not allowed";
}

bool FolderPath(const wchar_t* pcFolder, wchar_t* pcOut, size_t& uiLength)
{
    HANDLE hFolder = CreateFileW(pcFolder, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING,
                                 FILE_FLAG_BACKUP_SEMANTICS, 0);
    if (hFolder == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    BY_HANDLE_FILE_INFORMATION kInfo;
    const bool bFolder = GetFileInformationByHandle(hFolder, &kInfo) &&
                         (kInfo.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
                         FinalPath(hFolder, pcOut, uiLength) && uiLength + 1 < kPathChars;
    CloseHandle(hFolder);
    if (!bFolder)
    {
        return false;
    }
    pcOut[uiLength] = L'\\';
    pcOut[uiLength + 1] = 0;
    ++uiLength;
    return true;
}

const char* CheckOpened(HANDLE hFile, const wchar_t* pcRoot, size_t uiRootLength, unsigned long long ullCap,
                        unsigned long long& ullSize)
{
    BY_HANDLE_FILE_INFORMATION kInfo;
    if (GetFileType(hFile) != FILE_TYPE_DISK || !GetFileInformationByHandle(hFile, &kInfo) ||
        (kInfo.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        return "not a file";
    }
    wchar_t acFinal[kPathChars];
    size_t uiFinal = 0;
    if (!FinalPath(hFile, acFinal, uiFinal) || uiFinal <= uiRootLength || wcsncmp(acFinal, pcRoot, uiRootLength) != 0)
    {
        return "outside its folder";
    }
    LARGE_INTEGER kSize;
    if (!GetFileSizeEx(hFile, &kSize) || kSize.QuadPart < 0 || (unsigned long long)kSize.QuadPart > ullCap)
    {
        return "size over the cap";
    }
    ullSize = (unsigned long long)kSize.QuadPart;
    return 0;
}

size_t ReadAll(HANDLE hFile, void* pBuffer, size_t uiSize)
{
    char* pcOut = (char*)pBuffer;
    size_t uiTotal = 0;
    while (uiTotal < uiSize)
    {
        const size_t uiLeft = uiSize - uiTotal;
        const DWORD uChunk = uiLeft > 0x10000000u ? 0x10000000u : (DWORD)uiLeft;
        DWORD uRead = 0;
        if (!ReadFile(hFile, pcOut + uiTotal, uChunk, &uRead, 0) || uRead == 0)
        {
            break;
        }
        uiTotal += uRead;
    }
    return uiTotal;
}

Rml::FileHandle Reject(const Rml::String& kPath, const char* pcReason)
{
    LOG(LogLoad, Warning, "Ui file rejected %.200s: %s", kPath.c_str(), pcReason);
    return 0;
}

}

bool ResolveRoot()
{
    if (siRootState != 0)
    {
        return siRootState > 0;
    }
    const wchar_t* pcFolder = Mods::UiFolder();
    siRootState = pcFolder && FolderPath(pcFolder, sacRoot, suRootLength) ? 1 : -1;
    if (siRootState > 0)
    {
        LOG(LogLoad, Inform, "Ui root %ls", sacRoot);
    }
    else
    {
        LOG(LogLoad, Inform, "No enabled mod has a ui folder, using the old screens");
    }
    return siRootState > 0;
}

bool RefreshOverlay()
{
    if (!ResolveRoot())
    {
        return false;
    }
    const wchar_t* pcShell = Mods::ShellFolder();
    const wchar_t* pcFolder = pcShell ? pcShell : L"";
    if (sbOverlayRead && wcscmp(pcFolder, sacOverlayFolder) == 0)
    {
        return false;
    }
    sbOverlayRead = true;
    wcsncpy_s(sacOverlayFolder, pcFolder, _TRUNCATE);
    suOverlayLength = 0;
    wchar_t acUi[MAX_PATH];
    if (pcShell && swprintf(acUi, MAX_PATH, L"%ls\\ui", pcShell) > 0 &&
        FolderPath(acUi, sacOverlay, suOverlayLength))
    {
        LOG(LogLoad, Inform, "Ui overlay from %ls", sacOverlay);
    }
    else
    {
        suOverlayLength = 0;
        LOG(LogLoad, Inform, "Ui overlay none");
    }
    return true;
}

int RootCount()
{
    return siRootState > 0 ? (suOverlayLength ? 2 : 1) : 0;
}

bool RootPath(int iRoot, const char* pcName, wchar_t* pcOut, size_t uiChars)
{
    const wchar_t* pcRoot = 0;
    size_t uiRoot = 0;
    const size_t uiName = strlen(pcName);
    if (!ResolveRoot() || !RootAt(iRoot, pcRoot, uiRoot) || uiRoot + uiName >= uiChars)
    {
        return false;
    }
    wmemcpy(pcOut, pcRoot, uiRoot);
    for (size_t i = 0; i < uiName; ++i)
    {
        pcOut[uiRoot + i] = pcName[i] == '/' ? L'\\' : (wchar_t)(unsigned char)pcName[i];
    }
    pcOut[uiRoot + uiName] = 0;
    return true;
}

int FindPath(const char* pcName, wchar_t* pcOut, size_t uiChars)
{
    for (int i = 0; i < RootCount(); ++i)
    {
        if (!RootPath(i, pcName, pcOut, uiChars))
        {
            continue;
        }
        if (GetFileAttributesW(pcOut) != INVALID_FILE_ATTRIBUTES)
        {
            return i;
        }
    }
    return -1;
}

const char* ReadSystemFont(Rml::Vector<Rml::byte>& kOut)
{
    kOut.clear();
    PWSTR pcFonts = 0;
    const HRESULT hResult = SHGetKnownFolderPath(FOLDERID_Fonts, KF_FLAG_DEFAULT, 0, &pcFonts);
    wchar_t acRoot[kPathChars];
    size_t uiRootLength = 0;
    const bool bRoot = SUCCEEDED(hResult) && FolderPath(pcFonts, acRoot, uiRootLength);
    CoTaskMemFree(pcFonts);
    if (!bRoot)
    {
        return "no Windows Fonts folder";
    }
    const size_t uiName = wcslen(kSystemFontName);
    if (uiRootLength + uiName >= kPathChars)
    {
        return "Fonts folder path too long";
    }
    wchar_t acPath[kPathChars];
    wmemcpy(acPath, acRoot, uiRootLength);
    wmemcpy(acPath + uiRootLength, kSystemFontName, uiName + 1);
    HANDLE hFile = CreateFileW(acPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return "not found in the Windows Fonts folder";
    }
    HandleCloser kCloser = { hFile };
    unsigned long long ullSize = 0;
    const char* pcReason = CheckOpened(hFile, acRoot, uiRootLength, kSystemFontCap, ullSize);
    if (!pcReason && ullSize == 0)
    {
        pcReason = "empty file";
    }
    if (!pcReason)
    {
        kOut.resize((size_t)ullSize);
        if (ReadAll(hFile, kOut.data(), kOut.size()) != kOut.size())
        {
            kOut.clear();
            pcReason = "read failed";
        }
    }
    return pcReason;
}

FileInterface::FileInterface() : mbDocument(false)
{
}

void FileInterface::ExpectDocument(bool bDocument)
{
    mbDocument = bDocument;
}

Rml::FileHandle FileInterface::Open(const Rml::String& kPath)
{
    const bool bDocument = mbDocument;
    mbDocument = false;
    unsigned long long ullCap = 0;
    const char* pcReason = CheckName(kPath, ullCap);
    if (pcReason)
    {
        return Reject(kPath, pcReason);
    }
    if (!ResolveRoot())
    {
        return Reject(kPath, "no ui folder");
    }
    HANDLE hFile = INVALID_HANDLE_VALUE;
    const wchar_t* pcRoot = 0;
    size_t uiRoot = 0;
    bool bNamed = false;
    for (int i = 0; i < RootCount() && hFile == INVALID_HANDLE_VALUE; ++i)
    {
        wchar_t acPath[kPathChars];
        if (!RootPath(i, kPath.c_str(), acPath, kPathChars) || !RootAt(i, pcRoot, uiRoot))
        {
            continue;
        }
        bNamed = true;
        hFile = CreateFileW(acPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
        if (hFile == INVALID_HANDLE_VALUE)
        {
            const DWORD uError = GetLastError();
            if (uError != ERROR_FILE_NOT_FOUND && uError != ERROR_PATH_NOT_FOUND)
            {
                return Reject(kPath, "open failed");
            }
        }
    }
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return Reject(kPath, bNamed ? "not found" : "name too long");
    }
    HandleCloser kCloser = { hFile };
    unsigned long long ullSize = 0;
    pcReason = CheckOpened(hFile, pcRoot, uiRoot, ullCap, ullSize);
    if (pcReason)
    {
        return Reject(kPath, pcReason);
    }
    Rml::UniquePtr<OpenFile> pFile(new OpenFile);
    pFile->kData.resize((size_t)ullSize);
    pFile->uiPosition = 0;
    if (ullSize != 0 && ReadAll(hFile, &pFile->kData[0], pFile->kData.size()) != pFile->kData.size())
    {
        return Reject(kPath, "read failed");
    }
    pcReason = bDocument ? CheckMarkup(pFile->kData.data(), pFile->kData.size())
                         : CheckStyle(pFile->kData.data(), pFile->kData.size());
    if (pcReason)
    {
        return Reject(kPath, pcReason);
    }
    return (Rml::FileHandle)pFile.release();
}

void FileInterface::Close(Rml::FileHandle hFile)
{
    delete (OpenFile*)hFile;
}

size_t FileInterface::Read(void* pBuffer, size_t uiSize, Rml::FileHandle hFile)
{
    OpenFile* pFile = (OpenFile*)hFile;
    if (!pFile || !pBuffer || pFile->uiPosition >= pFile->kData.size())
    {
        return 0;
    }
    const size_t uiLeft = pFile->kData.size() - pFile->uiPosition;
    const size_t uiCopy = uiSize < uiLeft ? uiSize : uiLeft;
    memcpy(pBuffer, pFile->kData.data() + pFile->uiPosition, uiCopy);
    pFile->uiPosition += uiCopy;
    return uiCopy;
}

bool FileInterface::Seek(Rml::FileHandle hFile, long iOffset, int iOrigin)
{
    OpenFile* pFile = (OpenFile*)hFile;
    if (!pFile)
    {
        return false;
    }
    long long llBase;
    if (iOrigin == SEEK_SET)
    {
        llBase = 0;
    }
    else if (iOrigin == SEEK_CUR)
    {
        llBase = (long long)pFile->uiPosition;
    }
    else if (iOrigin == SEEK_END)
    {
        llBase = (long long)pFile->kData.size();
    }
    else
    {
        return false;
    }
    const long long llPosition = llBase + iOffset;
    if (llPosition < 0 || llPosition > (long long)pFile->kData.size())
    {
        return false;
    }
    pFile->uiPosition = (size_t)llPosition;
    return true;
}

size_t FileInterface::Tell(Rml::FileHandle hFile)
{
    OpenFile* pFile = (OpenFile*)hFile;
    return pFile ? pFile->uiPosition : 0;
}

size_t FileInterface::Length(Rml::FileHandle hFile)
{
    OpenFile* pFile = (OpenFile*)hFile;
    return pFile ? pFile->kData.size() : 0;
}

SystemInterface::SystemInterface() : miProblems(0)
{
    LARGE_INTEGER kValue;
    QueryPerformanceFrequency(&kValue);
    mFrequency = kValue.QuadPart;
    QueryPerformanceCounter(&kValue);
    mStart = kValue.QuadPart;
}

double SystemInterface::GetElapsedTime()
{
    if (gUiDumpDir[0] && g_fFixedRate > 0.0f)
    {
        return (double)gUiDumpUpdates / (double)g_fFixedRate;
    }
    LARGE_INTEGER kNow;
    QueryPerformanceCounter(&kNow);
    return (double)(kNow.QuadPart - mStart) / (double)mFrequency;
}

bool SystemInterface::LogMessage(Rml::Log::Type eType, const Rml::String& kMessage)
{
    if (eType == Rml::Log::LT_ASSERT || eType == Rml::Log::LT_ERROR)
    {
        ++miProblems;
        LOG(LogCore, Error, "RmlUi %s", kMessage.c_str());
    }
    else if (eType == Rml::Log::LT_WARNING)
    {
        ++miProblems;
        LOG(LogCore, Warning, "RmlUi %s", kMessage.c_str());
    }
    else
    {
        LOG(LogCore, Verbose, "RmlUi %s", kMessage.c_str());
    }
    return true;
}

int SystemInterface::Problems() const
{
    return miProblems;
}

void SystemInterface::JoinPath(Rml::String& kTranslated, const Rml::String& kDocumentPath, const Rml::String& kPath)
{
    if (kPath.compare(0, 4, "lvl:") == 0 || kPath.compare(0, 5, "icon:") == 0)
    {
        kTranslated = kPath;
        return;
    }
    Rml::SystemInterface::JoinPath(kTranslated, kDocumentPath, kPath);
}

void SystemInterface::SetMouseCursor(const Rml::String& kCursor)
{
    (void)kCursor;
}

void SystemInterface::SetClipboardText(const Rml::String& kText)
{
    (void)kText;
}

void SystemInterface::GetClipboardText(Rml::String& kText)
{
    kText.clear();
}

}
