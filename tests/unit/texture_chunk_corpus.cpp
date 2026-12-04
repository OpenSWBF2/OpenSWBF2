#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>

#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

#include "testutil.h"
#include "unit/texture_chunk_testing.h"

namespace
{

struct SourceT
{
    FILE* pFile;
    unsigned long long ullBase;
    unsigned long long ullEnd;
};

struct TallyT
{
    unsigned int uiFiles;
    unsigned int uiChunks;
    unsigned int uiWalks;
    unsigned int uiCreated;
    unsigned int uiLevels;
    unsigned int uiRefusals;
    unsigned int uiMalformed;
    unsigned long long ullBytes;
    unsigned long long ullFileBytes;
};

bool ReadAt(FILE* pFile, unsigned long long ullOffset, void* pBuffer, size_t uiBytes)
{
    return _fseeki64(pFile, (__int64)ullOffset, SEEK_SET) == 0 && fread(pBuffer, 1, uiBytes, pFile) == uiBytes;
}

bool ReadSource(void* pUser, unsigned int uiOffset, void* pBuffer, unsigned int uiBytes)
{
    const SourceT& rSource = *(const SourceT*)((TextureChunkTesting::DeviceT*)pUser)->pSource;
    if (rSource.ullBase + uiOffset + uiBytes > rSource.ullEnd)
    {
        memset(pBuffer, 0, uiBytes);
        return false;
    }
    return ReadAt(rSource.pFile, rSource.ullBase + uiOffset, pBuffer, uiBytes);
}

unsigned int Word(const unsigned char* pBytes)
{
    return (unsigned int)pBytes[0] | ((unsigned int)pBytes[1] << 8) | ((unsigned int)pBytes[2] << 16) |
           ((unsigned int)pBytes[3] << 24);
}

void WalkTexture(const std::string& sFile, FILE* pFile, unsigned long long ullData, unsigned int uiSize,
                 unsigned long long ullFileSize, TallyT& rTally)
{
    static const unsigned int kauiSkipLimits[] = { 0, 0x40000, 0x80000 };
    ++rTally.uiChunks;
    SourceT source;
    source.pFile = pFile;
    source.ullBase = ullData;
    source.ullEnd = ullFileSize;
    int iNumFormats = 1;
    for (int iFormat = 0; iFormat < iNumFormats; ++iFormat)
    {
        for (size_t s = 0; s < sizeof(kauiSkipLimits) / sizeof(kauiSkipLimits[0]); ++s)
        {
            TextureChunkTesting::DeviceT device;
            device.pSource = &source;
            device.uiFormatIndex = (unsigned int)iFormat;
            device.bSum = false;
            pcRedTextureChunk::FuncsT funcs;
            TextureChunkTesting::Bind(funcs, device, &ReadSource, kauiSkipLimits[s]);
            pcRedTextureChunk::ResultT result;
            const char* pcRefusal = 0;
            const bool bRead = pcRedTextureChunk::Read(uiSize, funcs, result, pcRefusal);
            ++rTally.uiWalks;
            if (!bRead)
            {
                ++rTally.uiRefusals;
                printf("texture-corpus REFUSED %s offset=%llu name=%s format-index=%d skip-limit=0x%x: %s "
                       "(format=0x%08x type=%u %ux%ux%u mips=%u)\n",
                       sFile.c_str(), ullData, device.sName.c_str(), iFormat, kauiSkipLimits[s],
                       pcRefusal ? pcRefusal : "-", result.info.uiFormat, result.info.uiType, result.info.uiWidth,
                       result.info.uiHeight, result.info.uiDepth, result.info.uiNumMipMaps);
            }
            else if (result.bCreated)
            {
                ++rTally.uiCreated;
                rTally.uiLevels += device.uiLocks;
                rTally.ullBytes += device.ullBytes;
                rTally.ullFileBytes += result.uiSizeInBytes;
            }
            if (device.uiLocks != device.uiUnlocks || device.uiCreates != (bRead && result.bCreated ? 1u : 0u) + device.uiReleases)
            {
                ++rTally.uiRefusals;
                printf("texture-corpus LEAK %s offset=%llu\n", sFile.c_str(), ullData);
            }
            if (device.iNumFormats > iNumFormats)
            {
                iNumFormats = device.iNumFormats;
            }
        }
    }
}

bool WalkLevel(const std::string& sFile, FILE* pFile, unsigned long long ullStart, unsigned long long ullEnd,
               unsigned long long ullFileSize, int iDepth, TallyT& rTally)
{
    if (iDepth > 16)
    {
        return false;
    }
    unsigned long long ullAt = ullStart;
    while (ullAt + 8 <= ullEnd)
    {
        unsigned char aucHead[8];
        if (!ReadAt(pFile, ullAt, aucHead, sizeof(aucHead)))
        {
            return false;
        }
        const unsigned int uiSize = Word(aucHead + 4);
        const unsigned long long ullData = ullAt + 8;
        if (uiSize > ullEnd - ullData)
        {
            return false;
        }
        if (memcmp(aucHead, "lvl_", 4) == 0)
        {
            unsigned long long ullChild = ullData;
            const unsigned long long ullChildEnd = ullData + uiSize;
            while (ullChild + 8 <= ullChildEnd)
            {
                unsigned char aucChild[8];
                if (!ReadAt(pFile, ullChild, aucChild, sizeof(aucChild)))
                {
                    return false;
                }
                const unsigned int uiChildSize = Word(aucChild + 4);
                const unsigned long long ullChildData = ullChild + 8;
                if (uiChildSize > ullChildEnd - ullChildData ||
                    !WalkLevel(sFile, pFile, ullChildData, ullChildData + uiChildSize, ullFileSize, iDepth + 1, rTally))
                {
                    return false;
                }
                ullChild = (ullChildData + uiChildSize + 3) & ~3ull;
            }
        }
        else if (memcmp(aucHead, "tex_", 4) == 0)
        {
            WalkTexture(sFile, pFile, ullData, uiSize, ullFileSize, rTally);
        }
        ullAt = (ullData + uiSize + 3) & ~3ull;
    }
    return true;
}

void ListLevelFiles(const std::string& sDir, std::vector<std::string>& rFiles)
{
    WIN32_FIND_DATAA find;
    HANDLE hFind = FindFirstFileA((sDir + "\\*").c_str(), &find);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return;
    }
    do
    {
        const std::string sName = find.cFileName;
        if (sName == "." || sName == "..")
        {
            continue;
        }
        if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            ListLevelFiles(sDir + "\\" + sName, rFiles);
        }
        else if (sName.size() > 4 && _stricmp(sName.c_str() + sName.size() - 4, ".lvl") == 0)
        {
            rFiles.push_back(sDir + "\\" + sName);
        }
    } while (FindNextFileA(hFind, &find));
    FindClose(hFind);
}

void WalkFile(const std::string& sPath, TallyT& rTally)
{
    FILE* pFile = fopen(sPath.c_str(), "rb");
    if (!pFile)
    {
        ++rTally.uiMalformed;
        return;
    }
    unsigned char aucHead[8];
    const __int64 iSize = _fseeki64(pFile, 0, SEEK_END) == 0 ? _ftelli64(pFile) : -1;
    if (iSize >= 8 && ReadAt(pFile, 0, aucHead, sizeof(aucHead)) && memcmp(aucHead, "ucfb", 4) == 0)
    {
        const unsigned long long ullEnd =
            Word(aucHead + 4) > (unsigned long long)iSize - 8 ? (unsigned long long)iSize : 8ull + Word(aucHead + 4);
        ++rTally.uiFiles;
        WatchdogArm(sPath.c_str());
        if (!WalkLevel(sPath, pFile, 8, ullEnd, (unsigned long long)iSize, 0, rTally))
        {
            ++rTally.uiMalformed;
            printf("texture-corpus MALFORMED %s\n", sPath.c_str());
        }
    }
    fclose(pFile);
}

}

TEST_CASE_NAMED(FTextureChunkCorpusTest1, "Unit::TextureChunkCorpus::every retail texture chunk validates",
                "[SmokeFilter][OnRequest]")
{
    REQUIRE_GAMEDATA();
    std::vector<std::string> files;
    ListLevelFiles(std::string(FindGameDataRoot()) + "\\data\\_lvl_pc", files);
    std::sort(files.begin(), files.end());
    REQUIRE(!files.empty());

    TallyT tally;
    memset(&tally, 0, sizeof(tally));
    for (size_t i = 0; i < files.size(); ++i)
    {
        WalkFile(files[i], tally);
    }
    printf("texture-corpus files=%u chunks=%u walks=%u created=%u levels=%u level-bytes=%llu file-bytes=%llu "
           "refusals=%u malformed=%u every-body-equals-its-level=%s\n",
           tally.uiFiles, tally.uiChunks, tally.uiWalks, tally.uiCreated, tally.uiLevels, tally.ullBytes,
           tally.ullFileBytes, tally.uiRefusals, tally.uiMalformed, tally.ullBytes == tally.ullFileBytes ? "yes" : "no");
    fflush(stdout);
    CHECK(tally.uiChunks > 0);
    CHECK(tally.uiRefusals == 0);
    CHECK(tally.uiMalformed == 0);
}
