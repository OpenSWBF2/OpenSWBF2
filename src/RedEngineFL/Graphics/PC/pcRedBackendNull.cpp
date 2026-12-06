#include "pcRedBackendNull.h"

#include <stddef.h>
#include <string.h>
#include <windows.h>

#include "RedEngineFL/Util/RedLog.h"

extern bool g_bNoWait;
extern float g_fFixedRate;

namespace
{

struct NullTexture : RedGpuTexture
{
    NullTexture(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat, unsigned long ulUsage, RedPool ePool)
        : eType(RED_RTYPE_TEXTURE),
          iRefCount(1),
          iLockCount(0),
          uiW(uiWidth),
          uiH(uiHeight),
          eFmt(eFormat),
          pBits(0),
          ulUsg(ulUsage),
          ePl(ePool)
    {
    }

    RedResourceType eType;
    int iRefCount;
    int iLockCount;
    unsigned int uiW;
    unsigned int uiH;
    RedFormat eFmt;
    unsigned char* pBits;
    unsigned long ulUsg;
    RedPool ePl;
};

struct NullCubeTexture : RedGpuCubeTexture
{
    NullCubeTexture(unsigned int uiEdge, unsigned int uiNumLevels, RedFormat eFormat, unsigned long ulUsage,
                    RedPool ePool)
        : eType(RED_RTYPE_CUBETEXTURE),
          iRefCount(1),
          iLockCount(0),
          uiLength(uiEdge),
          uiLevels(uiNumLevels),
          pBits(0),
          eFmt(eFormat),
          ulUsg(ulUsage),
          ePl(ePool)
    {
    }

    RedResourceType eType;
    int iRefCount;
    int iLockCount;
    unsigned int uiLength;
    unsigned int uiLevels;
    unsigned char* pBits;
    RedFormat eFmt;
    unsigned long ulUsg;
    RedPool ePl;
};

struct NullVolumeTexture : RedGpuVolumeTexture
{
    NullVolumeTexture(unsigned int uiW, unsigned int uiH, unsigned int uiD, unsigned int uiNumLevels,
                      RedFormat eFormat, unsigned long ulUsage, RedPool ePool)
        : eType(RED_RTYPE_VOLUMETEXTURE),
          iRefCount(1),
          iLockCount(0),
          pBits(0),
          uiWidth(uiW),
          uiHeight(uiH),
          uiDepth(uiD),
          uiLevels(uiNumLevels),
          eFmt(eFormat),
          ulUsg(ulUsage),
          ePl(ePool)
    {
    }

    RedResourceType eType;
    int iRefCount;
    int iLockCount;
    unsigned char* pBits;
    unsigned int uiWidth;
    unsigned int uiHeight;
    unsigned int uiDepth;
    unsigned int uiLevels;
    RedFormat eFmt;
    unsigned long ulUsg;
    RedPool ePl;
};

const unsigned int kNullMaxExtent = 2048;
const unsigned long long kNullMaxLockBytes = 0x7FFFFFFFull;

bool FitsCaps(unsigned int uiExtent)
{
    return uiExtent != 0 && uiExtent <= kNullMaxExtent;
}

unsigned long long TextureBytes(unsigned int uiWidth, unsigned int uiHeight)
{
    return (unsigned long long)uiWidth * uiHeight * 4;
}

unsigned long long CubeBytes(unsigned int uiEdge, unsigned int uiLevels)
{
    return (unsigned long long)uiLevels * uiEdge * uiEdge * 4;
}

unsigned long long VolumeBytes(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                               unsigned int uiLevels)
{
    return (unsigned long long)uiLevels * uiDepth * uiHeight * uiWidth * 4;
}

bool LockBytes(unsigned long long ullBytes)
{
    return ullBytes != 0 && ullBytes <= kNullMaxLockBytes;
}

struct NullTextureHead
{
    RedResourceType eType;
    int iRefCount;
};

static_assert(offsetof(NullTexture, eType) == offsetof(NullTextureHead, eType), "2D texture head type");
static_assert(offsetof(NullTexture, iRefCount) == offsetof(NullTextureHead, iRefCount), "2D texture head count");
static_assert(offsetof(NullCubeTexture, eType) == offsetof(NullTextureHead, eType), "cube texture head type");
static_assert(offsetof(NullCubeTexture, iRefCount) == offsetof(NullTextureHead, iRefCount), "cube texture head count");
static_assert(offsetof(NullVolumeTexture, eType) == offsetof(NullTextureHead, eType), "volume texture head type");
static_assert(offsetof(NullVolumeTexture, iRefCount) == offsetof(NullTextureHead, iRefCount),
              "volume texture head count");

struct NullBuffer
{
    explicit NullBuffer(unsigned int uiLength) : iRefCount(1), iLockCount(0), uiLen(uiLength), pBits(0) {}

    int iRefCount;
    int iLockCount;
    unsigned int uiLen;
    unsigned char* pBits;
};

struct NullDecl
{
    NullDecl() : iRefCount(1) {}

    int iRefCount;
};

struct NullPixelShader
{
    NullPixelShader() : iRefCount(1) {}

    int iRefCount;
};

struct NullSwapChain
{
    NullSwapChain(unsigned int uiWidth, unsigned int uiHeight) : iRefCount(1), uiW(uiWidth), uiH(uiHeight), uiPresents(0)
    {
    }

    int iRefCount;
    unsigned int uiW;
    unsigned int uiH;
    unsigned int uiPresents;
};

NullTextureHead* Head(RedGpuBaseTexture* pTexture)
{
    return reinterpret_cast<NullTextureHead*>(pTexture);
}

RedNullSurface* Null(RedGpuSurface* pSurface)
{
    return reinterpret_cast<RedNullSurface*>(pSurface);
}

RedGpuSurface* NewSurface()
{
    return reinterpret_cast<RedGpuSurface*>(new RedNullSurface);
}

RedGpuSurface* HookedSurface(RedNullSurface* pSurface)
{
    return pSurface ? reinterpret_cast<RedGpuSurface*>(pSurface) : NewSurface();
}

NullPixelShader* Null(RedGpuPixelShader* pShader)
{
    return reinterpret_cast<NullPixelShader*>(pShader);
}

NullBuffer* Null(RedGpuVertexBuffer* pBuffer)
{
    return reinterpret_cast<NullBuffer*>(pBuffer);
}

NullBuffer* Null(RedGpuIndexBuffer* pBuffer)
{
    return reinterpret_cast<NullBuffer*>(pBuffer);
}

NullDecl* Null(RedGpuDecl* pDecl)
{
    return reinterpret_cast<NullDecl*>(pDecl);
}

NullSwapChain* Null(RedGpuSwapChain* pChain)
{
    return reinterpret_cast<NullSwapChain*>(pChain);
}

long LockBuffer(NullBuffer* pBuffer, void** ppData)
{
    if (pBuffer->iLockCount++ == 0)
    {
        pBuffer->pBits = new unsigned char[pBuffer->uiLen];
    }
    *ppData = pBuffer->pBits;
    return RED_OK;
}

long UnlockBuffer(NullBuffer* pBuffer)
{
    if (--pBuffer->iLockCount == 0)
    {
        delete[] pBuffer->pBits;
        pBuffer->pBits = 0;
    }
    return RED_OK;
}

unsigned long ReleaseBuffer(NullBuffer* pBuffer)
{
    if (--pBuffer->iRefCount == 0)
    {
        delete pBuffer;
    }
    return 0;
}

NullTexture* Null(RedGpuTexture* pTexture)
{
    return static_cast<NullTexture*>(pTexture);
}

NullCubeTexture* Null(RedGpuCubeTexture* pTexture)
{
    return static_cast<NullCubeTexture*>(pTexture);
}

NullVolumeTexture* Null(RedGpuVolumeTexture* pTexture)
{
    return static_cast<NullVolumeTexture*>(pTexture);
}

void PresentWait()
{
    if (!g_bNoWait)
    {
        if (g_fFixedRate > 0.0f)
        {
            Sleep((int)(1000.0f / g_fFixedRate));
        }
        else
        {
            Sleep(16);
        }
    }
}

}

static RedBackendNull sBackendNull;

RedBackendNull& RedGetBackendNull()
{
    return sBackendNull;
}

void RedBackendNull::SetHooks(RedBackendNullHooks* pHooks)
{
    m_pHooks = pHooks;
}

unsigned long RedBackendNull::AddRef()
{
    return 0;
}

unsigned long RedBackendNull::Release()
{
    return 0;
}

unsigned long RedBackendNull::Release(RedGpuBaseTexture* pTexture)
{
    const RedResourceType eType = Head(pTexture)->eType;
    if (--Head(pTexture)->iRefCount == 0)
    {
        if (eType == RED_RTYPE_TEXTURE)
        {
            if (m_pHooks)
            {
                m_pHooks->TextureReleased(static_cast<RedGpuTexture*>(pTexture));
            }
            delete Null(static_cast<RedGpuTexture*>(pTexture));
        }
        else if (eType == RED_RTYPE_CUBETEXTURE)
        {
            delete Null(static_cast<RedGpuCubeTexture*>(pTexture));
        }
        else
        {
            delete Null(static_cast<RedGpuVolumeTexture*>(pTexture));
        }
    }
    return 0;
}

long RedBackendNull::SetRenderState(unsigned long, unsigned long)
{
    return RED_OK;
}

long RedBackendNull::GetRenderState(unsigned long, unsigned long* pulValue)
{
    if (pulValue)
    {
        *pulValue = 0;
    }
    return RED_OK;
}

long RedBackendNull::SetTextureStageState(unsigned long, unsigned long, unsigned long)
{
    return RED_OK;
}

long RedBackendNull::GetTextureStageState(unsigned long, unsigned long, unsigned long* pulValue)
{
    if (pulValue)
    {
        *pulValue = 0;
    }
    return RED_OK;
}

long RedBackendNull::SetSamplerState(unsigned long, unsigned long, unsigned long)
{
    return RED_OK;
}

long RedBackendNull::GetSamplerState(unsigned long, unsigned long, unsigned long* pulValue)
{
    if (pulValue)
    {
        *pulValue = 0;
    }
    return RED_OK;
}

long RedBackendNull::SetTexture(unsigned long, RedGpuBaseTexture*)
{
    return RED_OK;
}

long RedBackendNull::GetTexture(unsigned long, RedGpuBaseTexture** ppTexture)
{
    if (ppTexture)
    {
        *ppTexture = 0;
    }
    return RED_OK;
}

long RedBackendNull::SetTransform(unsigned long, const RedGpuMatrix*)
{
    return RED_OK;
}

long RedBackendNull::SetMaterial(const RedGpuMaterial*)
{
    return RED_OK;
}

long RedBackendNull::SetFVF(unsigned long)
{
    return RED_OK;
}

long RedBackendNull::GetFVF(unsigned long* pulFVF)
{
    if (pulFVF)
    {
        *pulFVF = 0;
    }
    return RED_OK;
}

long RedBackendNull::SetVertexShader(RedGpuVertexShader*)
{
    return RED_OK;
}

long RedBackendNull::SetPixelShader(RedGpuPixelShader*)
{
    return RED_OK;
}

long RedBackendNull::GetPixelShader(RedGpuPixelShader** ppShader)
{
    if (ppShader)
    {
        *ppShader = 0;
    }
    return RED_OK;
}

long RedBackendNull::SetVertexDeclaration(RedGpuDecl*)
{
    return RED_OK;
}

long RedBackendNull::SetVertexShaderConstantF(unsigned int, const float*, unsigned int)
{
    return RED_OK;
}

long RedBackendNull::SetPixelShaderConstantF(unsigned int, const float*, unsigned int)
{
    return RED_OK;
}

long RedBackendNull::GetPixelShaderConstantF(unsigned int, float* pfData, unsigned int uiCount)
{
    if (pfData)
    {
        memset(pfData, 0, uiCount * 4 * sizeof(float));
    }
    return RED_OK;
}

long RedBackendNull::SetStreamSource(unsigned int, RedGpuVertexBuffer*, unsigned int, unsigned int)
{
    return RED_OK;
}

long RedBackendNull::SetIndices(RedGpuIndexBuffer*)
{
    return RED_OK;
}

long RedBackendNull::SetViewport(const RedGpuViewport*)
{
    return RED_OK;
}

long RedBackendNull::GetViewport(RedGpuViewport* pViewport)
{
    memset(pViewport, 0, sizeof(*pViewport));
    return RED_OK;
}

long RedBackendNull::SetRenderTarget(unsigned long, RedGpuSurface*)
{
    return RED_OK;
}

long RedBackendNull::GetRenderTarget(unsigned long, RedGpuSurface** ppSurface)
{
    *ppSurface = NewSurface();
    return RED_OK;
}

long RedBackendNull::SetDepthStencilSurface(RedGpuSurface*)
{
    return RED_OK;
}

long RedBackendNull::GetDepthStencilSurface(RedGpuSurface** ppSurface)
{
    *ppSurface = HookedSurface(m_pHooks ? m_pHooks->GetDepthStencilSurface() : 0);
    return RED_OK;
}

long RedBackendNull::GetBackBuffer(unsigned int uiSwapChain, unsigned int uiBackBuffer, unsigned long ulType,
                                   RedGpuSurface** ppSurface)
{
    *ppSurface = HookedSurface(m_pHooks ? m_pHooks->GetBackBuffer(uiSwapChain, uiBackBuffer, ulType) : 0);
    return RED_OK;
}

long RedBackendNull::StretchRect(RedGpuSurface* pSource, const RedGpuRect* pSourceRect, RedGpuSurface* pDest,
                                 const RedGpuRect* pDestRect, unsigned long ulFilter)
{
    if (m_pHooks)
    {
        return m_pHooks->StretchRect(pSource, pSourceRect, pDest, pDestRect, ulFilter);
    }
    return RED_OK;
}

long RedBackendNull::ColorFill(RedGpuSurface*, const RedGpuRect*, unsigned long)
{
    return RED_OK;
}

long RedBackendNull::CreateQuery(unsigned long, RedGpuQuery** ppQuery)
{
    if (ppQuery)
    {
        *ppQuery = 0;
    }
    return RED_OK;
}

long RedBackendNull::Issue(RedGpuQuery*, unsigned long)
{
    return RED_OK;
}

long RedBackendNull::GetOcclusionCount(RedGpuQuery*, unsigned int& ruiCount, bool)
{
    ruiCount = 0;
    return RED_OK;
}

long RedBackendNull::IsEventDone(RedGpuQuery*, bool)
{
    return RED_OK;
}

void RedBackendNull::SetGammaRamp(unsigned int uiSwapChain, unsigned long ulFlags, const RedGammaRamp* pRamp)
{
    if (m_pHooks)
    {
        m_pHooks->SetGammaRamp(uiSwapChain, ulFlags, pRamp);
    }
}

long RedBackendNull::DrawPrimitive(unsigned long, unsigned int, unsigned int)
{
    return RED_OK;
}

long RedBackendNull::DrawIndexedPrimitive(unsigned long, int, unsigned int, unsigned int, unsigned int, unsigned int)
{
    return RED_OK;
}

long RedBackendNull::Clear(unsigned long, unsigned long, float, unsigned long)
{
    return RED_OK;
}

unsigned long RedBackendNull::AddRef(RedGpuBaseTexture* pTexture)
{
    ++Head(pTexture)->iRefCount;
    return 0;
}

unsigned long RedBackendNull::Release(RedGpuSurface* pSurface)
{
    RedNullSurface* pNull = Null(pSurface);
    --pNull->iRefCount;
    if (pNull->bTracked)
    {
        check(pNull->iRefCount >= 1);
        return 0;
    }
    if (pNull->iRefCount == 0)
    {
        delete pNull;
    }
    return 0;
}

long RedBackendNull::CreateTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiLevels,
                                   unsigned long ulUsage, RedFormat eFormat, RedPool ePool, RedGpuTexture** ppTexture)
{
    if (!FitsCaps(uiWidth) || !FitsCaps(uiHeight))
    {
        *ppTexture = 0;
        return RED_ERR_INVALIDCALL;
    }
    if (m_pHooks)
    {
        const long lStatus = m_pHooks->CreateTexture(uiWidth, uiHeight, uiLevels, ulUsage, eFormat, ePool);
        if (lStatus != RED_OK)
        {
            *ppTexture = 0;
            return lStatus;
        }
    }
    NullTexture* pTexture = new NullTexture(uiWidth, uiHeight, eFormat, ulUsage, ePool);
    if (m_pHooks)
    {
        m_pHooks->TextureCreated(pTexture, uiWidth, uiHeight, ulUsage, ePool);
    }
    *ppTexture = pTexture;
    return RED_OK;
}

long RedBackendNull::CreateCubeTexture(unsigned int uiEdge, unsigned int uiLevels, unsigned long ulUsage,
                                       RedFormat eFormat, RedPool ePool, RedGpuCubeTexture** ppTexture)
{
    if (!FitsCaps(uiEdge))
    {
        *ppTexture = 0;
        return RED_ERR_INVALIDCALL;
    }
    if (CubeBytes(uiEdge, uiLevels) > kNullMaxLockBytes)
    {
        *ppTexture = 0;
        return RED_ERR_OUTOFVIDEOMEMORY;
    }
    *ppTexture = new NullCubeTexture(uiEdge, uiLevels, eFormat, ulUsage, ePool);
    return RED_OK;
}

long RedBackendNull::CreateVolumeTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                                         unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat,
                                         RedPool ePool, RedGpuVolumeTexture** ppTexture)
{
    if (!FitsCaps(uiWidth) || !FitsCaps(uiHeight) || !FitsCaps(uiDepth))
    {
        *ppTexture = 0;
        return RED_ERR_INVALIDCALL;
    }
    if (VolumeBytes(uiWidth, uiHeight, uiDepth, uiLevels) > kNullMaxLockBytes)
    {
        *ppTexture = 0;
        return RED_ERR_OUTOFVIDEOMEMORY;
    }
    *ppTexture = new NullVolumeTexture(uiWidth, uiHeight, uiDepth, uiLevels, eFormat, ulUsage, ePool);
    return RED_OK;
}

unsigned long RedBackendNull::GetLevelCount(RedGpuBaseTexture* pTexture)
{
    return Head(pTexture)->eType == RED_RTYPE_TEXTURE ? 1 : 0;
}

RedResourceType RedBackendNull::GetType(RedGpuBaseTexture* pTexture)
{
    return Head(pTexture)->eType;
}

long RedBackendNull::GetLevelDesc(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    const NullTexture* pNull = Null(pTexture);
    pDesc->Format = pNull->eFmt;
    pDesc->Type = RED_RTYPE_SURFACE;
    pDesc->Usage = pNull->ulUsg;
    pDesc->Pool = pNull->ePl;
    pDesc->MultiSampleType = RED_MULTISAMPLE_NONE;
    pDesc->MultiSampleQuality = 0;
    pDesc->Width = pNull->uiW >> uiLevel;
    pDesc->Height = pNull->uiH >> uiLevel;
    return RED_OK;
}

long RedBackendNull::GetLevelDesc(RedGpuCubeTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    const NullCubeTexture* pNull = Null(pTexture);
    pDesc->Format = pNull->eFmt;
    pDesc->Type = RED_RTYPE_SURFACE;
    pDesc->Usage = pNull->ulUsg;
    pDesc->Pool = pNull->ePl;
    pDesc->MultiSampleType = RED_MULTISAMPLE_NONE;
    pDesc->MultiSampleQuality = 0;
    pDesc->Width = pNull->uiLength >> uiLevel;
    pDesc->Height = pNull->uiLength >> uiLevel;
    return RED_OK;
}

long RedBackendNull::GetLevelDesc(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuVolumeDesc* pDesc)
{
    const NullVolumeTexture* pNull = Null(pTexture);
    pDesc->Format = pNull->eFmt;
    pDesc->Type = RED_RTYPE_VOLUME;
    pDesc->Usage = pNull->ulUsg;
    pDesc->Pool = pNull->ePl;
    pDesc->Width = pNull->uiWidth >> uiLevel;
    pDesc->Height = pNull->uiHeight >> uiLevel;
    pDesc->Depth = pNull->uiDepth >> uiLevel;
    return RED_OK;
}

long RedBackendNull::GetSurfaceLevel(RedGpuTexture*, unsigned int, RedGpuSurface** ppSurface)
{
    *ppSurface = NewSurface();
    return RED_OK;
}

long RedBackendNull::LockRect(RedGpuTexture* pTexture, unsigned int, RedGpuLockedRect* pRect, unsigned long)
{
    NullTexture* pNull = Null(pTexture);
    const unsigned long long ullBytes = TextureBytes(pNull->uiW, pNull->uiH);
    if (!LockBytes(ullBytes))
    {
        return RED_ERR_INVALIDCALL;
    }
    if (pNull->iLockCount++ == 0)
    {
        pNull->pBits = new unsigned char[(size_t)ullBytes];
    }
    pRect->pBits = pNull->pBits;
    pRect->Pitch = pNull->uiW * 4;
    return RED_OK;
}

long RedBackendNull::UnlockRect(RedGpuTexture* pTexture, unsigned int)
{
    NullTexture* pNull = Null(pTexture);
    if (--pNull->iLockCount == 0)
    {
        delete[] pNull->pBits;
        pNull->pBits = 0;
    }
    return RED_OK;
}

long RedBackendNull::LockRect(RedGpuCubeTexture* pTexture, unsigned int, unsigned int, RedGpuLockedRect* pRect,
                              unsigned long)
{
    NullCubeTexture* pNull = Null(pTexture);
    const unsigned long long ullBytes = CubeBytes(pNull->uiLength, pNull->uiLevels);
    if (!LockBytes(ullBytes))
    {
        return RED_ERR_INVALIDCALL;
    }
    if (pNull->iLockCount++ == 0)
    {
        pNull->pBits = new unsigned char[(size_t)ullBytes];
    }
    pRect->pBits = pNull->pBits;
    pRect->Pitch = (int)(pNull->uiLength * 4);
    return RED_OK;
}

long RedBackendNull::UnlockRect(RedGpuCubeTexture* pTexture, unsigned int, unsigned int)
{
    NullCubeTexture* pNull = Null(pTexture);
    if (--pNull->iLockCount == 0)
    {
        delete[] pNull->pBits;
        pNull->pBits = 0;
    }
    return RED_OK;
}

long RedBackendNull::LockBox(RedGpuVolumeTexture* pTexture, unsigned int, RedGpuLockedBox* pBox, unsigned long)
{
    NullVolumeTexture* pNull = Null(pTexture);
    const unsigned long long ullBytes = VolumeBytes(pNull->uiWidth, pNull->uiHeight, pNull->uiDepth, pNull->uiLevels);
    if (!LockBytes(ullBytes))
    {
        return RED_ERR_INVALIDCALL;
    }
    if (pNull->iLockCount++ == 0)
    {
        pNull->pBits = new unsigned char[(size_t)ullBytes];
    }
    pBox->pBits = pNull->pBits;
    pBox->RowPitch = (int)(pNull->uiWidth * 4);
    pBox->SlicePitch = (int)(pNull->uiHeight * pNull->uiWidth * 4);
    return RED_OK;
}

long RedBackendNull::UnlockBox(RedGpuVolumeTexture* pTexture, unsigned int)
{
    NullVolumeTexture* pNull = Null(pTexture);
    if (--pNull->iLockCount == 0)
    {
        delete[] pNull->pBits;
        pNull->pBits = 0;
    }
    return RED_OK;
}

long RedBackendNull::CreateOffscreenPlainSurface(unsigned int, unsigned int, RedFormat, RedPool,
                                                 RedGpuSurface** ppSurface)
{
    if (ppSurface)
    {
        *ppSurface = 0;
    }
    return RED_OK;
}

long RedBackendNull::LockRect(RedGpuSurface*, RedGpuLockedRect*, unsigned long)
{
    return RED_ERR_INVALIDCALL;
}

long RedBackendNull::UnlockRect(RedGpuSurface*)
{
    return RED_OK;
}

long RedBackendNull::GetDesc(RedGpuSurface*, RedGpuSurfaceDesc* pDesc)
{
    memset(pDesc, 0, sizeof(*pDesc));
    pDesc->Type = RED_RTYPE_SURFACE;
    pDesc->Width = 128;
    pDesc->Height = 128;
    pDesc->Format = RED_FMT_A8R8G8B8;
    return RED_OK;
}

long RedBackendNull::CheckTextureRequirements(unsigned int*, unsigned int*, unsigned int*, unsigned long, RedFormat*,
                                              RedPool)
{
    return RED_ERR_INVALIDCALL;
}

long RedBackendNull::LoadSurfaceFromSurface(RedGpuSurface*, RedGpuSurface*)
{
    return RED_ERR_INVALIDCALL;
}

long RedBackendNull::CreateVertexBuffer(unsigned int uiLength, unsigned long, unsigned long, RedPool,
                                        RedGpuVertexBuffer** ppBuffer)
{
    *ppBuffer = reinterpret_cast<RedGpuVertexBuffer*>(new NullBuffer(uiLength));
    return RED_OK;
}

long RedBackendNull::CreateIndexBuffer(unsigned int uiLength, unsigned long, RedFormat, RedPool,
                                       RedGpuIndexBuffer** ppBuffer)
{
    *ppBuffer = reinterpret_cast<RedGpuIndexBuffer*>(new NullBuffer(uiLength));
    return RED_OK;
}

long RedBackendNull::Lock(RedGpuVertexBuffer* pBuffer, unsigned int, unsigned int, void** ppData, unsigned long)
{
    return LockBuffer(Null(pBuffer), ppData);
}

long RedBackendNull::Unlock(RedGpuVertexBuffer* pBuffer)
{
    return UnlockBuffer(Null(pBuffer));
}

long RedBackendNull::Lock(RedGpuIndexBuffer* pBuffer, unsigned int, unsigned int, void** ppData, unsigned long)
{
    return LockBuffer(Null(pBuffer), ppData);
}

long RedBackendNull::Unlock(RedGpuIndexBuffer* pBuffer)
{
    return UnlockBuffer(Null(pBuffer));
}

unsigned long RedBackendNull::Release(RedGpuVertexBuffer* pBuffer)
{
    return ReleaseBuffer(Null(pBuffer));
}

unsigned long RedBackendNull::Release(RedGpuIndexBuffer* pBuffer)
{
    return ReleaseBuffer(Null(pBuffer));
}

long RedBackendNull::CreateVertexDeclaration(const RedGpuVertexElement*, RedGpuDecl** ppDecl)
{
    *ppDecl = reinterpret_cast<RedGpuDecl*>(new NullDecl);
    return RED_OK;
}

unsigned long RedBackendNull::Release(RedGpuDecl* pDecl)
{
    NullDecl* pNull = Null(pDecl);
    if (--pNull->iRefCount <= 0)
    {
        delete pNull;
    }
    return 0;
}

long RedBackendNull::CreateVertexShader(const unsigned long*, RedGpuVertexShader** ppShader)
{
    if (ppShader)
    {
        *ppShader = 0;
    }
    return RED_OK;
}

unsigned long RedBackendNull::Release(RedGpuVertexShader*)
{
    return 0;
}

long RedBackendNull::CreatePixelShader(const unsigned long* pulFunction, RedGpuPixelShader** ppShader)
{
    if (!ppShader)
    {
        return RED_OK;
    }
    *ppShader = 0;
    if (m_pHooks && m_pHooks->CreatePixelShader(pulFunction))
    {
        *ppShader = reinterpret_cast<RedGpuPixelShader*>(new NullPixelShader);
    }
    return RED_OK;
}

unsigned long RedBackendNull::Release(RedGpuPixelShader* pShader)
{
    NullPixelShader* pNull = Null(pShader);
    if (--pNull->iRefCount <= 0)
    {
        delete pNull;
    }
    return 0;
}

unsigned long RedBackendNull::AddRef(RedGpuSurface* pSurface)
{
    ++Null(pSurface)->iRefCount;
    return 0;
}

long RedBackendNull::CreateDepthStencilSurface(unsigned int, unsigned int, RedFormat, RedMultiSampleType,
                                               unsigned long, bool, RedGpuSurface** ppSurface)
{
    if (ppSurface)
    {
        *ppSurface = 0;
    }
    return RED_OK;
}

unsigned long RedBackendNull::Release(RedGpuQuery*)
{
    return 0;
}

bool RedBackendNull::Create()
{
    m_bInterface = true;
    return true;
}

bool RedBackendNull::HasInterface()
{
    return m_bInterface;
}

long RedBackendNull::CreateDevice(unsigned int, void*, bool, RedGpuPresentParams*)
{
    m_bDevice = true;
    return RED_OK;
}

bool RedBackendNull::HasDevice()
{
    return m_bDevice;
}

void RedBackendNull::Destroy()
{
    m_bDevice = false;
    m_bInterface = false;
}

unsigned int RedBackendNull::GetAdapterCount()
{
    return 1;
}

long RedBackendNull::GetAdapterIdentifier(unsigned int, RedGpuAdapterId* pId)
{
    if (pId)
    {
        memset(pId, 0, sizeof(*pId));
    }
    return RED_OK;
}

void* RedBackendNull::GetAdapterMonitor(unsigned int)
{
    return 0;
}

long RedBackendNull::GetAdapterDisplayMode(unsigned int, RedGpuDisplayMode* pMode)
{
    memset(pMode, 0, sizeof(*pMode));
    return RED_OK;
}

unsigned int RedBackendNull::GetAdapterModeCount(unsigned int, RedFormat)
{
    return 1;
}

long RedBackendNull::EnumAdapterModes(unsigned int, RedFormat, unsigned int, RedGpuDisplayMode* pMode)
{
    pMode->Width = 640;
    pMode->Height = 512;
    pMode->RefreshRate = 0;
    pMode->Format = RED_FMT_A8R8G8B8;
    return RED_OK;
}

long RedBackendNull::GetAdapterCaps(unsigned int, RedGpuCaps& rCaps)
{
    memset(&rCaps, 0, sizeof(rCaps));
    return RED_OK;
}

long RedBackendNull::CheckDeviceType(unsigned int, RedFormat, RedFormat, bool)
{
    return RED_OK;
}

long RedBackendNull::IsFormatSupported(unsigned int, RedFormat, RedFormat, RedFormat, RedFormatUse)
{
    return RED_OK;
}

long RedBackendNull::CheckMultiSampleType(unsigned int, RedFormat, bool, RedMultiSampleType, unsigned long* pulQuality)
{
    if (pulQuality)
    {
        *pulQuality = 0;
    }
    return RED_OK;
}

long RedBackendNull::GetCaps(RedGpuCaps& rCaps)
{
    rCaps.VertexShaderVersion = RED_VS_VERSION_3_0;
    rCaps.PixelShaderVersion = RED_PS_VERSION_3_0;
    rCaps.MaxVertexShaderConst = 256;
    rCaps.MaxTextureWidth = kNullMaxExtent;
    rCaps.MaxTextureHeight = kNullMaxExtent;
    rCaps.MaxVolumeExtent = kNullMaxExtent;
    if (m_pHooks)
    {
        m_pHooks->GetCaps(rCaps);
    }
    return RED_OK;
}

long RedBackendNull::TestCooperativeLevel()
{
    if (m_pHooks)
    {
        return m_pHooks->TestCooperativeLevel();
    }
    return RED_OK;
}

long RedBackendNull::Reset(RedGpuPresentParams* pParams)
{
    if (m_pHooks)
    {
        return m_pHooks->Reset(pParams);
    }
    return RED_OK;
}

long RedBackendNull::Present()
{
    PresentWait();
    if (m_pHooks)
    {
        return m_pHooks->Present();
    }
    return RED_OK;
}

long RedBackendNull::BeginScene()
{
    return RED_OK;
}

long RedBackendNull::EndScene()
{
    return RED_OK;
}

long RedBackendNull::CreateAdditionalSwapChain(RedGpuPresentParams* pParams, RedGpuSwapChain** ppChain)
{
    if (!pParams || !ppChain)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppChain = reinterpret_cast<RedGpuSwapChain*>(new NullSwapChain(pParams->BackBufferWidth,
                                                                     pParams->BackBufferHeight));
    if (m_pHooks)
    {
        m_pHooks->SwapChainCreated(pParams->BackBufferWidth, pParams->BackBufferHeight);
    }
    return RED_OK;
}

long RedBackendNull::GetBackBuffer(RedGpuSwapChain*, unsigned int, RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = NewSurface();
    return RED_OK;
}

long RedBackendNull::Present(RedGpuSwapChain* pChain)
{
    PresentWait();
    NullSwapChain* pNull = Null(pChain);
    ++pNull->uiPresents;
    if (m_pHooks)
    {
        m_pHooks->SwapChainPresented(pNull->uiW, pNull->uiH, pNull->uiPresents);
    }
    return RED_OK;
}

unsigned long RedBackendNull::Release(RedGpuSwapChain* pChain)
{
    NullSwapChain* pNull = Null(pChain);
    const int iLeft = --pNull->iRefCount;
    if (iLeft <= 0)
    {
        delete pNull;
        if (m_pHooks)
        {
            m_pHooks->SwapChainReleased();
        }
        return 0;
    }
    return (unsigned long)iLeft;
}

long RedBackendNull::GetDisplayMode(RedGpuDisplayMode* pMode)
{
    memset(pMode, 0, sizeof(*pMode));
    return RED_OK;
}

long RedBackendNull::SetCursor(RedGpuSurface*, unsigned int, unsigned int)
{
    return RED_OK;
}

void RedBackendNull::LockScreenImage(RedLockedImage& rImage)
{
    memset(&rImage, 0, sizeof(rImage));
}

void RedBackendNull::GetScreenImageSize(unsigned int& ruiWidth, unsigned int& ruiHeight)
{
    ruiWidth = 0;
    ruiHeight = 0;
}

void RedBackendNull::UnlockScreenImage(RedLockedImage&)
{
}

long RedBackendNull::CreateSaveState()
{
    if (m_pHooks && m_pHooks->CreateSaveState())
    {
        m_bSaveState = true;
        return RED_OK;
    }
    return RED_E_FAIL;
}

bool RedBackendNull::HasSaveState()
{
    return m_bSaveState;
}

long RedBackendNull::SaveState()
{
    return RED_OK;
}

long RedBackendNull::RestoreState()
{
    return RED_OK;
}

void RedBackendNull::ReleaseSaveState()
{
    m_bSaveState = false;
}

long RedBackendNull::DrawPrimitiveUP(unsigned long ulType, unsigned int uiCount, const void* pData,
                                     unsigned int uiStride)
{
    if (m_pHooks)
    {
        m_pHooks->DrawPrimitiveUP(ulType, uiCount, pData, uiStride);
    }
    return RED_OK;
}
