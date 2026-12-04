#pragma once

#include <stdlib.h>
#include <string.h>
#include <string>

#include "RedEngineFL/Graphics/PC/pcRedTextureChunk.h"

namespace TextureChunkTesting
{

struct LevelT
{
    unsigned int uiRowBytes;
    unsigned int uiRows;
    unsigned int uiSlices;
};

inline unsigned int Extent(unsigned int uiExtent, unsigned int uiLevel)
{
    const unsigned int uiShifted = uiLevel < 32 ? uiExtent >> uiLevel : 0;
    return uiShifted ? uiShifted : 1;
}

inline LevelT Level(const pcRedTextureChunk::InfoT& rInfo, unsigned int uiLevel)
{
    const unsigned int uiWidth = Extent(rInfo.uiWidth, uiLevel);
    const unsigned int uiHeight =
        rInfo.uiType == pcRedTextureChunk::TYPE_CUBEMAP ? uiWidth : Extent(rInfo.uiHeight, uiLevel);
    LevelT level;
    level.uiSlices = rInfo.uiType == pcRedTextureChunk::TYPE_VOLUME ? Extent(rInfo.uiDepth, uiLevel) : 1;
    switch (rInfo.uiFormat)
    {
    case pcRedTextureChunk::FORMAT_DXT1:
        level.uiRowBytes = ((uiWidth + 3) / 4) * 8;
        level.uiRows = (uiHeight + 3) / 4;
        break;

    case pcRedTextureChunk::FORMAT_DXT2:
    case pcRedTextureChunk::FORMAT_DXT3:
    case pcRedTextureChunk::FORMAT_DXT4:
    case pcRedTextureChunk::FORMAT_DXT5:
        level.uiRowBytes = ((uiWidth + 3) / 4) * 16;
        level.uiRows = (uiHeight + 3) / 4;
        break;

    default:
        level.uiRowBytes = (unsigned int)pcRedTextureChunk::BytesFromFormat(rInfo.uiFormat) * uiWidth;
        level.uiRows = uiHeight;
        break;
    }
    return level;
}

struct DeviceT
{
    unsigned int uiCreates;
    unsigned int uiReleases;
    unsigned int uiLocks;
    unsigned int uiUnlocks;
    unsigned int uiFormatIndex;
    int iNumFormats;
    unsigned int uiRowPad;
    bool bFailLock;
    bool bCanaryTouched;
    bool bLiveLock;
    bool bSum;
    pcRedTextureChunk::InfoT info;
    unsigned char* pLocked;
    size_t uiLocked;
    unsigned long long ullBytes;
    unsigned long long ullUntouched;
    unsigned int uiSum;
    unsigned char aucCanary[64];
    std::string sName;
    void* pSource;

    DeviceT()
        : uiCreates(0)
        , uiReleases(0)
        , uiLocks(0)
        , uiUnlocks(0)
        , uiFormatIndex(0)
        , iNumFormats(0)
        , uiRowPad(0)
        , bFailLock(false)
        , bCanaryTouched(false)
        , bLiveLock(false)
        , bSum(true)
        , pLocked(0)
        , uiLocked(0)
        , ullBytes(0)
        , ullUntouched(0)
        , uiSum(2166136261u)
        , pSource(0)
    {
        memset(&info, 0, sizeof(info));
        memset(aucCanary, 0xAA, sizeof(aucCanary));
    }

    ~DeviceT()
    {
        free(pLocked);
    }
};

inline void Name(void* pUser, const char* pcName)
{
    ((DeviceT*)pUser)->sName = pcName;
}

inline unsigned int ChooseFormat(void* pUser, const unsigned int* auiFormats, int iNumFormats)
{
    DeviceT* pDevice = (DeviceT*)pUser;
    pDevice->iNumFormats = iNumFormats;
    return iNumFormats > 0 && pDevice->uiFormatIndex < (unsigned int)iNumFormats
               ? auiFormats[pDevice->uiFormatIndex]
               : pcRedTextureChunk::FORMAT_UNKNOWN;
}

inline bool Create(void* pUser, const pcRedTextureChunk::InfoT& rInfo)
{
    DeviceT* pDevice = (DeviceT*)pUser;
    ++pDevice->uiCreates;
    pDevice->info = rInfo;
    return true;
}

inline bool Lock(void* pUser, unsigned int, unsigned int uiLevel, pcRedTextureChunk::LockT& rLock)
{
    DeviceT* pDevice = (DeviceT*)pUser;
    if (pDevice->bFailLock)
    {
        rLock.pBits = pDevice->aucCanary;
        rLock.iRowPitch = 4;
        rLock.iSlicePitch = 16;
        return false;
    }
    if (pDevice->bLiveLock)
    {
        return false;
    }
    const LevelT level = Level(pDevice->info, uiLevel);
    const unsigned long long ullPitch = (unsigned long long)level.uiRowBytes + pDevice->uiRowPad;
    const unsigned long long ullSlice = ullPitch * level.uiRows;
    const unsigned long long ullBytes =
        ullSlice * (level.uiSlices - 1) + ullPitch * (level.uiRows - 1) + level.uiRowBytes;
    if (level.uiRowBytes == 0 || ullBytes > 0x4000000ull)
    {
        return false;
    }
    pDevice->pLocked = (unsigned char*)malloc((size_t)ullBytes);
    pDevice->uiLocked = (size_t)ullBytes;
    memset(pDevice->pLocked, 0xEE, pDevice->uiLocked);
    pDevice->bLiveLock = true;
    ++pDevice->uiLocks;
    rLock.pBits = pDevice->pLocked;
    rLock.iRowPitch = (int)ullPitch;
    rLock.iSlicePitch = (int)ullSlice;
    return true;
}

inline void Unlock(void* pUser, unsigned int, unsigned int)
{
    DeviceT* pDevice = (DeviceT*)pUser;
    for (size_t i = 0; pDevice->bSum && i < pDevice->uiLocked; ++i)
    {
        pDevice->uiSum = (pDevice->uiSum ^ pDevice->pLocked[i]) * 16777619u;
        pDevice->ullUntouched += pDevice->pLocked[i] == 0xEE ? 1 : 0;
    }
    pDevice->ullBytes += pDevice->uiLocked;
    free(pDevice->pLocked);
    pDevice->pLocked = 0;
    pDevice->uiLocked = 0;
    pDevice->bLiveLock = false;
    ++pDevice->uiUnlocks;
}

inline void Release(void* pUser)
{
    ++((DeviceT*)pUser)->uiReleases;
}

inline bool CanaryWhole(const DeviceT& rDevice)
{
    for (size_t i = 0; i < sizeof(rDevice.aucCanary); ++i)
    {
        if (rDevice.aucCanary[i] != 0xAA)
        {
            return false;
        }
    }
    return true;
}

inline void Bind(pcRedTextureChunk::FuncsT& rFuncs, DeviceT& rDevice,
                 bool (*pfnRead)(void* pUser, unsigned int uiOffset, void* pBuffer, unsigned int uiBytes),
                 unsigned int uiSkipLimit)
{
    rFuncs.pfnRead = pfnRead;
    rFuncs.pfnName = &Name;
    rFuncs.pfnChooseFormat = &ChooseFormat;
    rFuncs.pfnCreate = &Create;
    rFuncs.pfnLock = &Lock;
    rFuncs.pfnUnlock = &Unlock;
    rFuncs.pfnRelease = &Release;
    rFuncs.pUser = &rDevice;
    rFuncs.uiSkipLimit = uiSkipLimit;
}

}
