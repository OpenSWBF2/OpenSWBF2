#include "pcRedTexture.h"
#include "pcRedTextureChunk.h"

#include "PebbleFL/pc/pcD3dxMath.h"
#include <string.h>

#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblFile.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "RedEngineFL/Util/RedLocalizeDB.h"
#include "RedEngineFL/Util/RedLog.h"

#define D3DX_FILTER_NONE (1 << 0)

extern "C"
{
HRESULT WINAPI D3DXCheckTextureRequirements(LPDIRECT3DDEVICE9 pDevice, UINT* pWidth, UINT* pHeight,
                                            UINT* pNumMipLevels, DWORD uUsage, D3DFORMAT* pFormat, D3DPOOL ePool);
HRESULT WINAPI D3DXLoadSurfaceFromSurface(LPDIRECT3DSURFACE9 pDestSurface, const PALETTEENTRY* pDestPalette,
                                          const RECT* pDestRect, LPDIRECT3DSURFACE9 pSrcSurface,
                                          const PALETTEENTRY* pSrcPalette, const RECT* pSrcRect, DWORD uFilter,
                                          D3DCOLOR uColorKey);
}

static_assert(pcRedTextureChunk::FORMAT_UNKNOWN == D3DFMT_UNKNOWN, "format unknown");
static_assert(pcRedTextureChunk::FORMAT_R8G8B8 == D3DFMT_R8G8B8, "format r8g8b8");
static_assert(pcRedTextureChunk::FORMAT_A8R8G8B8 == D3DFMT_A8R8G8B8, "format a8r8g8b8");
static_assert(pcRedTextureChunk::FORMAT_X8R8G8B8 == D3DFMT_X8R8G8B8, "format x8r8g8b8");
static_assert(pcRedTextureChunk::FORMAT_R5G6B5 == D3DFMT_R5G6B5, "format r5g6b5");
static_assert(pcRedTextureChunk::FORMAT_X1R5G5B5 == D3DFMT_X1R5G5B5, "format x1r5g5b5");
static_assert(pcRedTextureChunk::FORMAT_A1R5G5B5 == D3DFMT_A1R5G5B5, "format a1r5g5b5");
static_assert(pcRedTextureChunk::FORMAT_A4R4G4B4 == D3DFMT_A4R4G4B4, "format a4r4g4b4");
static_assert(pcRedTextureChunk::FORMAT_R3G3B2 == D3DFMT_R3G3B2, "format r3g3b2");
static_assert(pcRedTextureChunk::FORMAT_A8 == D3DFMT_A8, "format a8");
static_assert(pcRedTextureChunk::FORMAT_A8R3G3B2 == D3DFMT_A8R3G3B2, "format a8r3g3b2");
static_assert(pcRedTextureChunk::FORMAT_X4R4G4B4 == D3DFMT_X4R4G4B4, "format x4r4g4b4");
static_assert(pcRedTextureChunk::FORMAT_A2B10G10R10 == D3DFMT_A2B10G10R10, "format a2b10g10r10");
static_assert(pcRedTextureChunk::FORMAT_A8B8G8R8 == D3DFMT_A8B8G8R8, "format a8b8g8r8");
static_assert(pcRedTextureChunk::FORMAT_X8B8G8R8 == D3DFMT_X8B8G8R8, "format x8b8g8r8");
static_assert(pcRedTextureChunk::FORMAT_G16R16 == D3DFMT_G16R16, "format g16r16");
static_assert(pcRedTextureChunk::FORMAT_A2R10G10B10 == D3DFMT_A2R10G10B10, "format a2r10g10b10");
static_assert(pcRedTextureChunk::FORMAT_A16B16G16R16 == D3DFMT_A16B16G16R16, "format a16b16g16r16");
static_assert(pcRedTextureChunk::FORMAT_L8 == D3DFMT_L8, "format l8");
static_assert(pcRedTextureChunk::FORMAT_A8L8 == D3DFMT_A8L8, "format a8l8");
static_assert(pcRedTextureChunk::FORMAT_A4L4 == D3DFMT_A4L4, "format a4l4");
static_assert(pcRedTextureChunk::FORMAT_L16 == D3DFMT_L16, "format l16");
static_assert(pcRedTextureChunk::FORMAT_V8U8 == D3DFMT_V8U8, "format v8u8");
static_assert(pcRedTextureChunk::FORMAT_DXT1 == D3DFMT_DXT1, "format dxt1");
static_assert(pcRedTextureChunk::FORMAT_DXT2 == D3DFMT_DXT2, "format dxt2");
static_assert(pcRedTextureChunk::FORMAT_DXT3 == D3DFMT_DXT3, "format dxt3");
static_assert(pcRedTextureChunk::FORMAT_DXT4 == D3DFMT_DXT4, "format dxt4");
static_assert(pcRedTextureChunk::FORMAT_DXT5 == D3DFMT_DXT5, "format dxt5");
static_assert(pcRedTextureChunk::TYPE_TEXTURE == RedTexture::PC_REDTEXTURE_TYPE_TEXTURE, "type texture");
static_assert(pcRedTextureChunk::TYPE_CUBEMAP == RedTexture::PC_REDTEXTURE_TYPE_CUBEMAP, "type cubemap");
static_assert(pcRedTextureChunk::TYPE_VOLUME == RedTexture::PC_REDTEXTURE_TYPE_VOLUME, "type volume");
static_assert(sizeof(_D3DFORMAT) == sizeof(unsigned int), "format list element");

extern bool g_bNoRender;

// SYNTHETIC: SWBF2 0x00407750
// `dynamic initializer for 'RedTexture::s_textureHashTable''

// GLOBAL: SWBF2 0x008eed88
PblHashTable<RedTexture, 4096> RedTexture::s_textureHashTable;

// GLOBAL: SWBF2 0x007de9a0
PblList<RedTexture> RedTexture::s_defaultPoolTextures;

// GLOBAL: SWBF2 0x007de950
const char* kLOCALIZE_TEXTURE_PREFIX = "_LOCALIZE_";

// FUNCTION: SWBF2 0x006b9f90
RedTexture::RedTexture(unsigned int uiWidth, unsigned int uiHeight, _D3DFORMAT format,
                       unsigned int uiLevels, unsigned int uiUsage, _D3DPOOL pool,
                       unsigned int uiNameHash)
    : m_uiLastFrameUsed(0)
    , m_uiNameHash(0)
    , m_uiHeight(0)
    , m_uiWidth(0)
    , m_uiDepth(0)
    , m_uiNumMipMaps(0)
    , m_format((_D3DFORMAT)0)
    , m_type(PC_REDTEXTURE_TYPE_NONE)
    , m_pTexture(0)
    , m_pool(pool)
    , m_usage(uiUsage)
    , m_sizeInBytes(0)
{
    pcInit(uiWidth, uiHeight, format, uiLevels, uiUsage, pool, uiNameHash);
}

// FUNCTION: SWBF2 0x006ba030
RedTexture::RedTexture(IDirect3DTexture9* pTexture, unsigned int uiNameHash)
    : m_uiLastFrameUsed(0)
    , m_uiNameHash(0)
    , m_uiHeight(0)
    , m_uiWidth(0)
    , m_uiDepth(0)
    , m_uiNumMipMaps(0)
    , m_format((_D3DFORMAT)0)
    , m_type(PC_REDTEXTURE_TYPE_NONE)
    , m_pTexture(0)
    , m_pool(D3DPOOL_MANAGED)
    , m_usage(0)
    , m_sizeInBytes(0)
{
    pcInit(pTexture, uiNameHash);
}

// FUNCTION: SWBF2 0x006ba0c0
RedTexture::RedTexture()
    : m_uiLastFrameUsed(0)
    , m_uiNameHash(0)
    , m_uiHeight(0)
    , m_uiWidth(0)
    , m_uiDepth(0)
    , m_uiNumMipMaps(0)
    , m_format((_D3DFORMAT)0)
    , m_type(PC_REDTEXTURE_TYPE_NONE)
    , m_pTexture(0)
    , m_pool(D3DPOOL_MANAGED)
    , m_usage(0)
    , m_sizeInBytes(0)
{
}

// FUNCTION: SWBF2 0x006ba140
RedTexture::~RedTexture()
{
    if (m_uiNameHash && s_textureHashTable.Find(m_uiNameHash) == this)
    {
        s_textureHashTable.Remove(m_uiNameHash);
    }

    if (m_pTexture)
    {
        m_pTexture->Release();
        m_pTexture = 0;
    }

    if (m_listNode.IsInList())
    {
        s_defaultPoolTextures.Remove(&m_listNode);
    }
}

// FUNCTION: SWBF2 0x006ba260
template <>
void PblList<RedTexture>::Clear()
{
    while (_iCount > 0)
    {
        Node* pNode = _head._pNext;
        Remove(pNode);
    }
}

// FUNCTION: SWBF2 0x006ba2a0
void RedTexture::Init()
{
    s_textureHashTable.Clear();

    RedRenderer::pcRegisterResetFunction(&RedTexture::pcReset);

    s_defaultPoolTextures.Clear();
}

// FUNCTION: SWBF2 0x006ba1b0
void RedTexture::Cleanup()
{
    RedRenderer::pcUnregisterResetFunction(&RedTexture::pcReset);

    for (PblHashTable<RedTexture, 4096>::Itor it = s_textureHashTable.Begin();
         (RedTexture*)it != (RedTexture*)s_textureHashTable.End(); ++it)
    {
        delete (RedTexture*)it;
    }

    s_textureHashTable.Clear();
}

// FUNCTION: SWBF2 0x006ba370
void RedTexture::Remove(unsigned int uiHash)
{
    RedTexture* pTexture = Find(uiHash);
    if (pTexture)
    {
        delete pTexture;
    }
}

// FUNCTION: SWBF2 0x006ba2d0
RedTexture* RedTexture::Read(PblFileChunk& chunk)
{
    RedTexture* pTexture = new RedTexture;

    if (!pTexture->_Read(chunk))
    {
        delete pTexture;
        return 0;
    }

    RedTexture* pOld = s_textureHashTable.Find(pTexture->m_uiNameHash);
    if (pOld)
    {
        delete pOld;
    }

    s_textureHashTable.Store(pTexture->m_uiNameHash, pTexture);

    return pTexture;
}

namespace
{

struct TextureReadT
{
    RedTexture* pTexture;
    PblFile* pFile;
    int iBase;
    int iFileSize;
    bool bResult;
};

bool ReadChunkBytes(void* pUser, unsigned int uiOffset, void* pBuffer, unsigned int uiBytes)
{
    TextureReadT* pRead = (TextureReadT*)pUser;
    if (uiOffset > 0x7FFFFFFFu || uiBytes > 0x7FFFFFFFu ||
        (long long)pRead->iBase + uiOffset + uiBytes > (long long)pRead->iFileSize)
    {
        return false;
    }
    pRead->pFile->Seek(pRead->iBase + (int)uiOffset, PblFile::SeekFromStart);
    pRead->pFile->ReadData(pBuffer, (int)uiBytes);
    return true;
}

void ReadChunkName(void* pUser, const char* pcName)
{
    TextureReadT* pRead = (TextureReadT*)pUser;
    char acName[pcRedTextureChunk::MAX_NAME];
    if (!pcRedTextureChunk::LocalizedName(pcName, kLOCALIZE_TEXTURE_PREFIX, RedLocalizeDB::GetLanguageStr(), acName,
                                          sizeof(acName)))
    {
        pRead->bResult = false;
    }

    pRead->pTexture->m_uiNameHash = PblHash(acName);
}

unsigned int ChooseChunkFormat(void*, const unsigned int* auiFormats, int iNumFormats)
{
    return (unsigned int)RedTexture::pcChooseFormat((const _D3DFORMAT*)auiFormats, iNumFormats);
}

bool CreateChunkTexture(void* pUser, const pcRedTextureChunk::InfoT& rInfo)
{
    return ((TextureReadT*)pUser)->pTexture->pcReadFormat(rInfo);
}

bool LockChunkLevel(void* pUser, unsigned int uiFace, unsigned int uiLevel, pcRedTextureChunk::LockT& rLock)
{
    return ((TextureReadT*)pUser)->pTexture->pcReadLevel(uiFace, uiLevel, rLock);
}

void UnlockChunkLevel(void* pUser, unsigned int uiFace, unsigned int uiLevel)
{
    RedTexture* pTexture = ((TextureReadT*)pUser)->pTexture;
    if (pTexture->m_type == RedTexture::PC_REDTEXTURE_TYPE_VOLUME)
    {
        ((IDirect3DVolumeTexture9*)pTexture->m_pTexture)->UnlockBox(uiLevel);
    }
    else if (pTexture->m_type == RedTexture::PC_REDTEXTURE_TYPE_CUBEMAP)
    {
        ((IDirect3DCubeTexture9*)pTexture->m_pTexture)->UnlockRect((D3DCUBEMAP_FACES)uiFace, uiLevel);
    }
    else if (pTexture->m_type == RedTexture::PC_REDTEXTURE_TYPE_TEXTURE)
    {
        ((IDirect3DTexture9*)pTexture->m_pTexture)->UnlockRect(uiLevel);
    }
}

void ReleaseChunkTexture(void* pUser)
{
    RedTexture* pTexture = ((TextureReadT*)pUser)->pTexture;
    if (pTexture->m_pTexture)
    {
        pTexture->m_pTexture->Release();
        pTexture->m_pTexture = 0;
    }
}

}

// FUNCTION: SWBF2 0x006ba3b0
bool RedTexture::_Read(PblFileChunk& chunk)
{
    TextureReadT read;
    read.pTexture = this;
    read.pFile = chunk._pFile;
    read.iBase = chunk._iEnd - chunk._iSize;
    read.iFileSize = chunk._pFile->GetSize();
    read.bResult = true;

    const QualityT textureDetail = RedRenderer::pcGetRenderOptions().textureDetail;
    pcRedTextureChunk::FuncsT funcs;
    funcs.pfnRead = &ReadChunkBytes;
    funcs.pfnName = &ReadChunkName;
    funcs.pfnChooseFormat = &ChooseChunkFormat;
    funcs.pfnCreate = &CreateChunkTexture;
    funcs.pfnLock = &LockChunkLevel;
    funcs.pfnUnlock = &UnlockChunkLevel;
    funcs.pfnRelease = &ReleaseChunkTexture;
    funcs.pUser = &read;
    funcs.uiSkipLimit =
        textureDetail == QUALITY_HIGH ? 0 : (textureDetail == QUALITY_LOW ? 0x40000 : 0x80000);

    pcRedTextureChunk::ResultT result;
    const char* pcRefusal = 0;
    const bool bRead = pcRedTextureChunk::Read(chunk._iSize > 0 ? (unsigned int)chunk._iSize : 0, funcs, result,
                                               pcRefusal);
    chunk._iNext = chunk._iEnd;
    if (!bRead)
    {
        LOG(LogRender, Warning, "Texture 0x%08X refused: %s", m_uiNameHash, pcRefusal);
        return false;
    }
    m_sizeInBytes += result.uiSizeInBytes;

    return read.bResult;
}

// FUNCTION: SWBF2 0x006ba590
_D3DFORMAT RedTexture::pcChooseFormat(const _D3DFORMAT* aFormats, int iNumFormats)
{
    if (g_bNoRender || !RedRenderer::pcGetDevice())
    {
        return iNumFormats > 0 ? aFormats[0] : D3DFMT_UNKNOWN;
    }

    if (iNumFormats == 1)
    {
        D3DFORMAT format = aFormats[0];
        if (D3DXCheckTextureRequirements(RedRenderer::pcGetDevice(), 0, 0, 0, 0, &format,
                                         D3DPOOL_MANAGED) != D3D_OK
            || format != aFormats[0])
        {
            return D3DFMT_UNKNOWN;
        }
        return aFormats[0];
    }

    const TextureCapsT textureCaps = RedRenderer::pcGetRenderCaps().textureCaps;
    const TextureQualityT textureQuality = RedRenderer::pcGetRenderOptions().textureQuality;

    int iLuminosity = -1;
    int iCompressed = -1;
    int iSmall = -1;
    int iLarge = -1;

    for (int i = 0; i < iNumFormats; i++)
    {
        const int iBytes = pcGetBytesFromFormat(aFormats[i]);
        D3DFORMAT format = aFormats[i];
        if (FAILED(D3DXCheckTextureRequirements(RedRenderer::pcGetDevice(), 0, 0, 0, 0,
                                                &format, D3DPOOL_MANAGED)))
        {
            continue;
        }
        if (format != aFormats[i])
        {
            continue;
        }

        if (pcIsLuminosityFormat(aFormats[i]))
        {
            iLuminosity = i;
        }
        else if (pcIsCompressedFormat(aFormats[i]))
        {
            if (textureCaps == TEXTURE_CAPS_COMPRESSED)
            {
                iCompressed = i;
            }
        }
        else if (iBytes <= 2)
        {
            iSmall = i;
        }
        else if (iBytes <= 4)
        {
            iLarge = i;
        }
    }

    switch (textureQuality)
    {
    case TEXTURE_QUALITY_16BITS:
        if (iLuminosity >= 0)
        {
            return aFormats[iLuminosity];
        }
        if (iSmall >= 0)
        {
            return aFormats[iSmall];
        }
        if (iCompressed >= 0)
        {
            return aFormats[iCompressed];
        }
        if (iLarge >= 0)
        {
            return aFormats[iLarge];
        }
        return D3DFMT_UNKNOWN;

    case TEXTURE_QUALITY_32BITS:
        if (iLuminosity >= 0)
        {
            return aFormats[iLuminosity];
        }
        if (iLarge >= 0)
        {
            return aFormats[iLarge];
        }
        if (iSmall >= 0)
        {
            return aFormats[iSmall];
        }
        if (iCompressed >= 0)
        {
            return aFormats[iCompressed];
        }
        return D3DFMT_UNKNOWN;

    case TEXTURE_QUALITY_COMPRESSED:
        if (iLuminosity >= 0)
        {
            return aFormats[iLuminosity];
        }
        if (iCompressed >= 0)
        {
            return aFormats[iCompressed];
        }
        if (iSmall >= 0)
        {
            return aFormats[iSmall];
        }
        if (iLarge >= 0)
        {
            return aFormats[iLarge];
        }
        return D3DFMT_UNKNOWN;
    }

    return D3DFMT_UNKNOWN;
}

// FUNCTION: SWBF2 0x006ba720
int RedTexture::pcGetBytesFromFormat(_D3DFORMAT format)
{
    return pcRedTextureChunk::BytesFromFormat((unsigned int)format);
}
// FUNCTION: SWBF2 0x006ba7c0
void RedTexture::pcInit(unsigned int uiWidth, unsigned int uiHeight, _D3DFORMAT format,
                        unsigned int uiLevels, unsigned int uiUsage, _D3DPOOL pool,
                        unsigned int uiNameHash)
{
    IDirect3DTexture9* pTexture = 0;

    if (FAILED(RedRenderer::pcGetDevice()->CreateTexture(uiWidth, uiHeight, uiLevels, uiUsage,
                                                         format, pool, &pTexture, 0)) ||
        !pTexture)
    {
        m_type = PC_REDTEXTURE_TYPE_TEXTURE;
        m_uiWidth = uiWidth;
        m_uiHeight = uiHeight;
        m_uiDepth = 1;
        m_uiNumMipMaps = uiLevels;
        m_format = format;
        m_usage = uiUsage;
        m_pool = pool;
        if (m_pool == D3DPOOL_DEFAULT)
        {
            s_defaultPoolTextures.Add(&m_listNode, this);
        }
        return;
    }
    pcInit(pTexture, uiNameHash);
    pTexture->Release();
}

// FUNCTION: SWBF2 0x006ba810
void RedTexture::pcInit(IDirect3DBaseTexture9* pTexture, unsigned int uiNameHash)
{
    if (m_pTexture)
    {
        m_pTexture->Release();
    }

    m_pTexture = pTexture;
    m_pTexture->AddRef();

    m_uiNumMipMaps = m_pTexture->GetLevelCount();

    switch (m_pTexture->GetType())
    {
    case D3DRTYPE_CUBETEXTURE:
    {
        D3DSURFACE_DESC desc;
        m_type = PC_REDTEXTURE_TYPE_CUBEMAP;
        ((IDirect3DCubeTexture9*)m_pTexture)->GetLevelDesc(0, &desc);
        m_uiWidth = desc.Width;
        m_uiHeight = desc.Height;
        m_format = desc.Format;
        m_usage = desc.Usage;
        m_uiDepth = 1;
        m_pool = desc.Pool;
        break;
    }

    case D3DRTYPE_VOLUMETEXTURE:
    {
        D3DVOLUME_DESC desc;
        m_type = PC_REDTEXTURE_TYPE_VOLUME;
        ((IDirect3DVolumeTexture9*)m_pTexture)->GetLevelDesc(0, &desc);
        m_uiWidth = desc.Width;
        m_uiHeight = desc.Height;
        m_uiDepth = desc.Depth;
        m_format = desc.Format;
        m_usage = desc.Usage;
        m_pool = desc.Pool;
        break;
    }

    case D3DRTYPE_TEXTURE:
    {
        D3DSURFACE_DESC desc;
        m_type = PC_REDTEXTURE_TYPE_TEXTURE;
        ((IDirect3DTexture9*)m_pTexture)->GetLevelDesc(0, &desc);
        m_uiWidth = desc.Width;
        m_uiHeight = desc.Height;
        m_format = desc.Format;
        m_usage = desc.Usage;
        m_uiDepth = 1;
        m_pool = desc.Pool;
        break;
    }

    default:
        break;
    }

    m_uiNameHash = uiNameHash;
    if (uiNameHash)
    {
        if (s_textureHashTable.Find(uiNameHash))
        {
            s_textureHashTable.Remove(uiNameHash);
        }
        s_textureHashTable.Store(uiNameHash, this);
    }

    if (m_pool == D3DPOOL_DEFAULT)
    {
        s_defaultPoolTextures.Add(&m_listNode, this);
    }
}

// FUNCTION: SWBF2 0x006ba980
bool RedTexture::pcIsCompressedFormat(_D3DFORMAT format)
{
    return pcRedTextureChunk::IsCompressedFormat((unsigned int)format);
}

// FUNCTION: SWBF2 0x006ba9c0
bool RedTexture::pcIsLuminosityFormat(_D3DFORMAT format)
{
    switch (format)
    {
    case D3DFMT_A8:
    case D3DFMT_L8:
    case D3DFMT_A8L8:
    case D3DFMT_A4L4:
    case D3DFMT_L16:
        return true;

    default:
        return false;
    }
}

// FUNCTION: SWBF2 0x006baa30
bool RedTexture::pcReadFormat(const pcRedTextureChunk::InfoT& rInfo)
{
    m_format = (_D3DFORMAT)rInfo.uiFormat;
    m_uiWidth = rInfo.uiWidth;
    m_uiHeight = rInfo.uiHeight;
    m_uiDepth = rInfo.uiDepth;
    m_uiNumMipMaps = rInfo.uiNumMipMaps;
    m_type = (pcRedTextureTypeT)rInfo.uiType;

    HRESULT hr;
    if (m_type == PC_REDTEXTURE_TYPE_VOLUME)
    {
        IDirect3DVolumeTexture9* pVolume = 0;
        hr = RedRenderer::pcGetDevice()->CreateVolumeTexture(
            m_uiWidth, m_uiHeight, m_uiDepth, m_uiNumMipMaps, 0, m_format,
            D3DPOOL_MANAGED, &pVolume, 0);
        m_pTexture = pVolume;
    }
    else if (m_type == PC_REDTEXTURE_TYPE_CUBEMAP)
    {
        IDirect3DCubeTexture9* pCube = 0;
        hr = RedRenderer::pcGetDevice()->CreateCubeTexture(
            m_uiWidth, m_uiNumMipMaps, 0, m_format, D3DPOOL_MANAGED, &pCube, 0);
        m_pTexture = pCube;
    }
    else if (m_type == PC_REDTEXTURE_TYPE_TEXTURE)
    {
        IDirect3DTexture9* pTexture = 0;
        hr = RedRenderer::pcGetDevice()->CreateTexture(
            m_uiWidth, m_uiHeight, m_uiNumMipMaps, 0, m_format, D3DPOOL_MANAGED,
            &pTexture, 0);
        m_pTexture = pTexture;
    }
    else
    {
        return false;
    }

    return !FAILED(hr);
}

// FUNCTION: SWBF2 0x006bacb0
bool RedTexture::pcReadLevel(unsigned int uiFace, unsigned int uiLevel, pcRedTextureChunk::LockT& rLock)
{
    rLock.pBits = 0;
    rLock.iRowPitch = 0;
    rLock.iSlicePitch = 0;

    if (m_type == PC_REDTEXTURE_TYPE_VOLUME)
    {
        D3DLOCKED_BOX box;
        if (FAILED(((IDirect3DVolumeTexture9*)m_pTexture)->LockBox(uiLevel, &box, 0, 0)))
        {
            return false;
        }
        rLock.pBits = box.pBits;
        rLock.iRowPitch = box.RowPitch;
        rLock.iSlicePitch = box.SlicePitch;
        return true;
    }

    D3DLOCKED_RECT rect;
    if (m_type == PC_REDTEXTURE_TYPE_CUBEMAP)
    {
        if (FAILED(((IDirect3DCubeTexture9*)m_pTexture)->LockRect((D3DCUBEMAP_FACES)uiFace, uiLevel, &rect, 0, 0)))
        {
            return false;
        }
    }
    else if (m_type == PC_REDTEXTURE_TYPE_TEXTURE)
    {
        if (FAILED(((IDirect3DTexture9*)m_pTexture)->LockRect(uiLevel, &rect, 0, 0)))
        {
            return false;
        }
    }
    else
    {
        return false;
    }
    rLock.pBits = rect.pBits;
    rLock.iRowPitch = rect.Pitch;
    return true;
}

// FUNCTION: SWBF2 0x006bafd0
void RedTexture::pcReset(ResetFlagsT eFlags)
{
    if (eFlags & RESETFLAGS_FREE_RESOURCES)
    {
        for (PblList<RedTexture>::Itor it = s_defaultPoolTextures.Begin();
             (RedTexture*)it != (RedTexture*)s_defaultPoolTextures.End(); ++it)
        {
            if (it->m_pTexture)
            {
                it->m_pTexture->Release();
                it->m_pTexture = 0;
            }
        }
    }

    if (eFlags & RESETFLAGS_CREATE_RESOURCES)
    {
        for (PblList<RedTexture>::Itor it = s_defaultPoolTextures.Begin();
             (RedTexture*)it != (RedTexture*)s_defaultPoolTextures.End(); ++it)
        {
            if (it->m_pTexture)
            {
                continue;
            }
            if (it->m_type == PC_REDTEXTURE_TYPE_VOLUME)
            {
                IDirect3DVolumeTexture9* pVolume = 0;
                if (FAILED(RedRenderer::pcGetDevice()->CreateVolumeTexture(
                        it->m_uiWidth, it->m_uiHeight, it->m_uiDepth, it->m_uiNumMipMaps,
                        it->m_usage, it->m_format, it->m_pool, &pVolume, 0)))
                {
                    pVolume = 0;
                }
                it->m_pTexture = pVolume;
            }
            else if (it->m_type == PC_REDTEXTURE_TYPE_CUBEMAP)
            {
                IDirect3DCubeTexture9* pCube = 0;
                if (FAILED(RedRenderer::pcGetDevice()->CreateCubeTexture(
                        it->m_uiWidth, it->m_uiNumMipMaps, it->m_usage, it->m_format,
                        it->m_pool, &pCube, 0)))
                {
                    pCube = 0;
                }
                it->m_pTexture = pCube;
            }
            else if (it->m_type == PC_REDTEXTURE_TYPE_TEXTURE)
            {
                IDirect3DTexture9* pTexture = 0;
                if (FAILED(RedRenderer::pcGetDevice()->CreateTexture(
                        it->m_uiWidth, it->m_uiHeight, it->m_uiNumMipMaps, it->m_usage,
                        it->m_format, it->m_pool, &pTexture, 0)))
                {
                    pTexture = 0;
                }
                it->m_pTexture = pTexture;
            }
        }
    }
}

bool RedTexture::pcDefaultPoolCreated()
{
    for (PblList<RedTexture>::Itor it = s_defaultPoolTextures.Begin();
         (RedTexture*)it != (RedTexture*)s_defaultPoolTextures.End(); ++it)
    {
        if (!it->m_pTexture)
        {
            return false;
        }
    }
    return true;
}

RedTexture* RedTexture::pcCreateFromBits(unsigned int uiWidth, unsigned int uiHeight,
                                         const void* pBits, unsigned int uiBytes,
                                         unsigned int uiNameHash)
{
    IDirect3DTexture9* pTexture;
    RedRenderer::pcGetDevice()->CreateTexture(uiWidth, uiHeight, 1, 0, D3DFMT_A4R4G4B4,
                                             D3DPOOL_MANAGED, &pTexture, 0);

    D3DLOCKED_RECT lr;
    pTexture->LockRect(0, &lr, 0, 0);
    unsigned char* pRow = (unsigned char*)lr.pBits;
    const unsigned char* pSrc = (const unsigned char*)pBits;
    for (unsigned int uiRow = 0; uiRow < uiHeight && uiBytes > 0; ++uiRow)
    {
        const unsigned int uiCopy = uiBytes < uiWidth * 2 ? uiBytes : uiWidth * 2;
        memcpy(pRow, pSrc, uiCopy);
        pRow += lr.Pitch;
        pSrc += uiCopy;
        uiBytes -= uiCopy;
    }
    pTexture->UnlockRect(0);

    RedTexture* pResult = new RedTexture(pTexture, uiNameHash);
    pTexture->Release();
    return pResult;
}

bool RedTexture::pcGetLevelSize(unsigned int& uiWidth, unsigned int& uiHeight) const
{
    IDirect3DTexture9* pTex = (IDirect3DTexture9*)m_pTexture;
    D3DSURFACE_DESC kDesc;
    if (FAILED(pTex->GetLevelDesc(0, &kDesc)))
    {
        return false;
    }
    uiWidth = kDesc.Width;
    uiHeight = kDesc.Height;
    return true;
}

const char* RedTexture::pcReadArgb(unsigned int uiWidth, unsigned int uiHeight,
                                   void (*pfnRows)(const void* pBits, int iPitch,
                                                   unsigned int uiWidth,
                                                   unsigned int uiHeight)) const
{
    IDirect3DTexture9* pTex = (IDirect3DTexture9*)m_pTexture;
    IDirect3DDevice9* pDevice = RedRenderer::pcGetDevice();
    if (!pDevice)
    {
        return "readback";
    }

    const char* pcReason = "readback";
    IDirect3DSurface9* pSrc = 0;
    IDirect3DSurface9* pDst = 0;
    if (SUCCEEDED(pTex->GetSurfaceLevel(0, &pSrc))
        && SUCCEEDED(pDevice->CreateOffscreenPlainSurface(uiWidth, uiHeight,
                                                          D3DFMT_A8R8G8B8, D3DPOOL_SCRATCH,
                                                          &pDst, 0))
        && SUCCEEDED(D3DXLoadSurfaceFromSurface(pDst, 0, 0, pSrc, 0, 0, D3DX_FILTER_NONE, 0)))
    {
        D3DLOCKED_RECT kLr;
        if (SUCCEEDED(pDst->LockRect(&kLr, 0, D3DLOCK_READONLY)))
        {
            pfnRows(kLr.pBits, kLr.Pitch, uiWidth, uiHeight);
            pDst->UnlockRect();
            pcReason = 0;
        }
    }
    if (pDst)
    {
        pDst->Release();
    }
    if (pSrc)
    {
        pSrc->Release();
    }
    return pcReason;
}

RedTextureSurface* RedTexture::pcAcquireSurface() const
{
    IDirect3DSurface9* pSurface = 0;
    if (FAILED(((IDirect3DTexture9*)m_pTexture)->GetSurfaceLevel(0, &pSurface)))
    {
        return 0;
    }
    return (RedTextureSurface*)pSurface;
}

bool RedTexture::pcLockSurface(RedTextureSurface* pSurface, void*& pBits, int& iPitch)
{
    D3DLOCKED_RECT rect;
    if (FAILED(((IDirect3DSurface9*)pSurface)->LockRect(&rect, 0, 0)))
    {
        return false;
    }
    pBits = rect.pBits;
    iPitch = rect.Pitch;
    return true;
}

void RedTexture::pcUnlockSurface(RedTextureSurface* pSurface)
{
    ((IDirect3DSurface9*)pSurface)->UnlockRect();
}

void RedTexture::pcReleaseSurface(RedTextureSurface* pSurface)
{
    ((IDirect3DSurface9*)pSurface)->Release();
}

// LIBRARY: SWBF2 0x007548f6
// D3DXCheckTextureRequirements
