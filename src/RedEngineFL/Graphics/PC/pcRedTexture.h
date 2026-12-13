#pragma once

class PblFileChunk;

namespace pcRedTextureChunk
{
struct InfoT;
struct LockT;
}

#ifndef SWBF2_GRAPHICS_PC_PCREDTEXTURE_H
#define SWBF2_GRAPHICS_PC_PCREDTEXTURE_H

#include <d3d9.h>
#include <stddef.h>

#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblList.h"

#include "pcRedRenderer.h"

class RedTextureSurface;

class RedTexture
{
public:

    static RedTexture* Read(PblFileChunk& chunk);

    // FUNCTION: SWBF2 0x0040f780
    static RedTexture* Find(unsigned int uiHash) { return s_textureHashTable.Find(uiHash); }

    unsigned int GetWidth() const { return m_uiWidth; }
    unsigned int GetHeight() const { return m_uiHeight; }

    unsigned int GetName() const { return m_uiNameHash; }
    static const char* DumpName(unsigned int uiHash);
    static bool DumpNamesFull();
    RedGpuBaseTexture* pcGetD3DTexture() const { return m_pTexture; }
    bool pcHasDeviceTexture() const { return m_pTexture != 0; }

    static const RedTexture* GetFirst();
    static const RedTexture* GetLast();
    static const RedTexture* GetNext(const RedTexture* const pTexture);
    static const RedTexture* GetPrev(const RedTexture* const pTexture);

    RedTexture();

    ~RedTexture();

    bool _Read(PblFileChunk& chunk);

    static _D3DFORMAT pcChooseFormat(const _D3DFORMAT* aFormats, int iNumFormats);

    static int pcGetBytesFromFormat(_D3DFORMAT format);

    static bool pcIsCompressedFormat(_D3DFORMAT format);

    static bool pcIsLuminosityFormat(_D3DFORMAT format);

    bool pcReadFormat(const pcRedTextureChunk::InfoT& rInfo);

    bool pcReadLevel(unsigned int uiFace, unsigned int uiLevel, pcRedTextureChunk::LockT& rLock);

    enum pcRedTextureTypeT
    {
        PC_REDTEXTURE_TYPE_NONE = 0,
        PC_REDTEXTURE_TYPE_TEXTURE = 1,
        PC_REDTEXTURE_TYPE_CUBEMAP = 2,
        PC_REDTEXTURE_TYPE_VOLUME = 3,
        PC_REDTEXTURE_TYPE_FORCEDWORD = 0x7fffffff
    };

    RedTexture(unsigned int uiWidth, unsigned int uiHeight, RedFormat format,
               unsigned int uiLevels, unsigned int uiUsage, RedPool pool,
               unsigned int uiNameHash);

    RedTexture(RedGpuTexture* pTexture, unsigned int uiNameHash);

    void pcInit(unsigned int uiWidth, unsigned int uiHeight, RedFormat format,
                unsigned int uiLevels, unsigned int uiUsage, RedPool pool,
                unsigned int uiNameHash);

    void pcInit(RedGpuBaseTexture* pTexture, unsigned int uiNameHash);

    static void Init();

    static void Cleanup();

    static void Remove(unsigned int uiHash);

    static void pcReset(ResetFlagsT eFlags);

    static bool pcDefaultPoolCreated();

    static RedTexture* pcCreateFromBits(unsigned int uiWidth, unsigned int uiHeight,
                                        const void* pBits, unsigned int uiBytes,
                                        unsigned int uiNameHash);

    bool pcGetLevelSize(unsigned int& uiWidth, unsigned int& uiHeight) const;

    const char* pcReadArgb(unsigned int uiWidth, unsigned int uiHeight,
                           void (*pfnRows)(const void* pBits, int iPitch, unsigned int uiWidth,
                                           unsigned int uiHeight)) const;

    RedTextureSurface* pcAcquireSurface() const;

    static bool pcLockSurface(RedTextureSurface* pSurface, void*& pBits, int& iPitch);

    static void pcUnlockSurface(RedTextureSurface* pSurface);

    static void pcReleaseSurface(RedTextureSurface* pSurface);

    unsigned int m_uiLastFrameUsed;
    unsigned int m_uiNameHash;
    unsigned int m_uiHeight;
    unsigned int m_uiWidth;
    unsigned int m_uiDepth;
    unsigned int m_uiNumMipMaps;

    RedFormat m_format;
    pcRedTextureTypeT m_type;
    RedGpuBaseTexture* m_pTexture;
    RedPool m_pool;
    unsigned int m_usage;
    unsigned int m_sizeInBytes;
    PblList<RedTexture>::Node m_listNode;

    static PblHashTable<RedTexture, 4096> s_textureHashTable;

    static PblList<RedTexture> s_defaultPoolTextures;
};

inline const RedTexture* RedTexture::GetFirst()
{
    return PblHashTable<RedTexture, 4096>::Itor(s_textureHashTable);
}

// FUNCTION: SWBF2 0x00544ae0
inline const RedTexture* RedTexture::GetLast()
{
    const RedTexture* pLast = 0;
    for (PblHashTable<RedTexture, 4096>::Itor it(s_textureHashTable); (RedTexture*)it; ++it)
    {
        pLast = it;
    }
    return pLast;
}

// FUNCTION: SWBF2 0x00544b50
inline const RedTexture* RedTexture::GetNext(const RedTexture* const pTexture)
{
    bool bFound = false;
    PblHashTable<RedTexture, 4096>::Itor it(s_textureHashTable);
    while ((RedTexture*)it && !bFound)
    {
        bFound = (pTexture == it);
        ++it;
    }
    const RedTexture* pNext = it;
    if (!pNext)
    {
        pNext = PblHashTable<RedTexture, 4096>::Itor(s_textureHashTable);
    }
    return pNext;
}

// FUNCTION: SWBF2 0x00544bf0
inline const RedTexture* RedTexture::GetPrev(const RedTexture* const pTexture)
{
    const RedTexture* pPrev = pTexture;
    for (PblHashTable<RedTexture, 4096>::Itor it(s_textureHashTable); (RedTexture*)it; ++it)
    {
        if (pTexture == it)
        {
            break;
        }
        pPrev = it;
    }
    return pPrev;
}

 
 
 
 
 
 
 
 
 
 
 
 

template <> void PblList<RedTexture>::Clear();

#endif
