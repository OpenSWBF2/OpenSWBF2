#include "pcRedBackendD3D11.h"

#include <float.h>
#include <stdlib.h>
#include <string.h>

#include <d3d9.h>
#include <d3d11_1.h>
#include <dxgi1_5.h>

#include "pcGammaPass.h"
#include "pcRedFpuPrecision.h"
#include "pcRedTextureChunk.h"
#include "pcRenderTier.h"
#include "pcShaderPrograms.h"
#include "pcShaderVariant.h"
#include "Battlefront2/Source/pcCrash.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/Util/RedWarning.h"

static RedBackendD3D11 sBackendD3D11;

RedBackendD3D11& RedGetBackendD3D11()
{
    return sBackendD3D11;
}

static unsigned long FloatBits(float f)
{
    unsigned long ul;
    memcpy(&ul, &f, sizeof(ul));
    return ul;
}

static void ColorToFloats(unsigned long ulColor, float* pfOut)
{
    pfOut[0] = (float)((ulColor >> 16) & 0xFF) / 255.0f;
    pfOut[1] = (float)((ulColor >> 8) & 0xFF) / 255.0f;
    pfOut[2] = (float)(ulColor & 0xFF) / 255.0f;
    pfOut[3] = (float)((ulColor >> 24) & 0xFF) / 255.0f;
}

static void ReleaseCom(IUnknown* pUnknown)
{
    if (pUnknown)
    {
        pUnknown->Release();
    }
}

enum
{
    DIRTY_BLEND = 0x1,
    DIRTY_DEPTH = 0x2,
    DIRTY_RASTER = 0x4,
    DIRTY_VERTEX = 0x8,
    DIRTY_PIXEL = 0x10,
    DIRTY_STREAMS = 0x20,
    DIRTY_INDICES = 0x40,
    DIRTY_TARGETS = 0x80,
    DIRTY_VSCONST = 0x100,
    DIRTY_PSCONST = 0x200,
    DIRTY_CBUFFERS = 0x400
};

enum
{
    WARN_NOVERTEX = 0x1,
    WARN_NOPIXEL = 0x2,
    WARN_FAN = 0x8,
    WARN_TYPE = 0x10,
    WARN_STATE = 0x20,
    WARN_STREAM = 0x40,
    WARN_TARGETSIZE = 0x100,
    WARN_READLOCK = 0x200,
    WARN_BUFFERLOCK = 0x400,
    WARN_CONSTMAP = 0x800,
    WARN_OVERLAY = 0x1000
};

static unsigned int RenderStateGroup(unsigned long ulState)
{
    switch (ulState)
    {
    case D3DRS_ALPHABLENDENABLE:
    case D3DRS_SRCBLEND:
    case D3DRS_DESTBLEND:
    case D3DRS_BLENDOP:
    case D3DRS_SEPARATEALPHABLENDENABLE:
    case D3DRS_SRCBLENDALPHA:
    case D3DRS_DESTBLENDALPHA:
    case D3DRS_BLENDOPALPHA:
    case D3DRS_COLORWRITEENABLE:
    case D3DRS_BLENDFACTOR:
        return DIRTY_BLEND;
    case D3DRS_ZENABLE:
    case D3DRS_ZWRITEENABLE:
    case D3DRS_ZFUNC:
    case D3DRS_STENCILENABLE:
    case D3DRS_STENCILFAIL:
    case D3DRS_STENCILZFAIL:
    case D3DRS_STENCILPASS:
    case D3DRS_STENCILFUNC:
    case D3DRS_STENCILREF:
    case D3DRS_STENCILMASK:
    case D3DRS_STENCILWRITEMASK:
    case D3DRS_TWOSIDEDSTENCILMODE:
    case D3DRS_CCW_STENCILFAIL:
    case D3DRS_CCW_STENCILZFAIL:
    case D3DRS_CCW_STENCILPASS:
    case D3DRS_CCW_STENCILFUNC:
        return DIRTY_DEPTH;
    case D3DRS_CULLMODE:
    case D3DRS_FILLMODE:
        return DIRTY_RASTER;
    default:
        return 0;
    }
}

static bool ViewportCovers(const RedGpuViewport& rViewport, const RedGpuSurfaceDesc& rDesc)
{
    return rViewport.X == 0 && rViewport.Y == 0 && rViewport.Width >= rDesc.Width &&
           rViewport.Height >= rDesc.Height;
}

static void HoldShader(RedD3D11Shader* pShader)
{
    if (pShader)
    {
        ++pShader->iRefCount;
    }
}

static unsigned long ReleaseShader(RedD3D11Shader* pShader)
{
    if (!pShader)
    {
        return 0;
    }
    const int iLeft = --pShader->iRefCount;
    if (iLeft <= 0)
    {
        ReleaseCom(pShader->pVertex);
        ReleaseCom(pShader->pVertexInt);
        ReleaseCom(pShader->pVertexIntTex);
        ReleaseCom(pShader->pPixel);
        free(pShader);
        return 0;
    }
    return (unsigned long)iLeft;
}

static RedD3D11Buffer* Buf(RedGpuVertexBuffer* pBuffer)
{
    return reinterpret_cast<RedD3D11Buffer*>(pBuffer);
}

static RedD3D11Buffer* Buf(RedGpuIndexBuffer* pBuffer)
{
    return reinterpret_cast<RedD3D11Buffer*>(pBuffer);
}

static void HoldBuffer(RedD3D11Buffer* pBuffer)
{
    if (pBuffer)
    {
        ++pBuffer->iRefCount;
    }
}

static unsigned long DropBuffer(RedD3D11Buffer* pBuffer)
{
    if (!pBuffer)
    {
        return 0;
    }
    const int iLeft = --pBuffer->iRefCount;
    if (iLeft > 0)
    {
        return (unsigned long)iLeft;
    }
    for (unsigned int i = 0; i < pBuffer->uiRanges; ++i)
    {
        free(pBuffer->pRanges[i].pData);
    }
    free(pBuffer->pRanges);
    ReleaseCom(pBuffer->pBuffer);
    free(pBuffer);
    return 0;
}

static RedD3D11Decl* Decl(RedGpuDecl* pDecl)
{
    return reinterpret_cast<RedD3D11Decl*>(pDecl);
}

static void HoldDecl(RedD3D11Decl* pDecl)
{
    if (pDecl)
    {
        ++pDecl->iRefCount;
    }
}

static unsigned long DropDecl(RedD3D11Decl* pDecl)
{
    if (!pDecl)
    {
        return 0;
    }
    const int iLeft = --pDecl->iRefCount;
    if (iLeft <= 0)
    {
        for (unsigned int i = 0; i < pDecl->uiLayouts; ++i)
        {
            ReleaseCom(pDecl->pLayouts[i].pLayout);
        }
        free(pDecl->pLayouts);
        free(pDecl);
        return 0;
    }
    return (unsigned long)iLeft;
}

static RedD3D11Query* Query(RedGpuQuery* pQuery)
{
    return reinterpret_cast<RedD3D11Query*>(pQuery);
}

void RedBackendD3D11::DropBuffers()
{
    for (unsigned int i = 0; i < 16; ++i)
    {
        DropBuffer(Buf(m_akStream[i].pBuffer));
        m_akStream[i].pBuffer = 0;
        m_akStream[i].uiOffset = 0;
        m_akStream[i].uiStride = 0;
    }
    DropBuffer(Buf(m_pIndices));
    m_pIndices = 0;
    DropDecl(Decl(m_pDecl));
    m_pDecl = 0;
}

bool RedBackendD3D11::FirstRefusal(unsigned int uiKey)
{
    for (unsigned int i = 0; i < m_uiRefusedDecls; ++i)
    {
        if (m_auiRefusedDecl[i] == uiKey)
        {
            return false;
        }
    }
    if (m_uiRefusedDecls >= sizeof(m_auiRefusedDecl) / sizeof(m_auiRefusedDecl[0]))
    {
        return false;
    }
    m_auiRefusedDecl[m_uiRefusedDecls++] = uiKey;
    return true;
}

bool RedBackendD3D11::FirstRefusedShader(const void* pKey)
{
    for (unsigned int i = 0; i < m_uiRefusedShaders; ++i)
    {
        if (m_apRefusedShader[i] == pKey)
        {
            return false;
        }
    }
    if (m_uiRefusedShaders >= sizeof(m_apRefusedShader) / sizeof(m_apRefusedShader[0]))
    {
        return false;
    }
    m_apRefusedShader[m_uiRefusedShaders++] = pKey;
    return true;
}

void RedBackendD3D11::DropShaders()
{
    ReleaseShader(reinterpret_cast<RedD3D11Shader*>(m_pVertexShader));
    ReleaseShader(reinterpret_cast<RedD3D11Shader*>(m_pPixelShader));
    m_pVertexShader = 0;
    m_pPixelShader = 0;
}

static RedD3D11Surface* Surf(RedGpuSurface* pSurface)
{
    return reinterpret_cast<RedD3D11Surface*>(pSurface);
}

static RedD3D11Texture* Tex(RedGpuBaseTexture* pTexture)
{
    return reinterpret_cast<RedD3D11Texture*>(pTexture);
}

static unsigned int Extent(unsigned int uiExtent, unsigned int uiLevel)
{
    const unsigned int uiShifted = uiLevel < 32 ? uiExtent >> uiLevel : 0;
    return uiShifted ? uiShifted : 1;
}

static unsigned int FullChain(unsigned int uiLargest)
{
    unsigned int uiLevels = 1;
    while (uiLargest > 1)
    {
        uiLargest >>= 1;
        ++uiLevels;
    }
    return uiLevels;
}

static void FreeSurface(RedD3D11Surface* pSurface)
{
    ReleaseCom(pSurface->pDsv);
    ReleaseCom(pSurface->pSrv);
    ReleaseCom(pSurface->pRtv);
    ReleaseCom(pSurface->pTexture);
    free(pSurface);
}

static void FreeTexture(RedD3D11Texture* pTexture)
{
    const unsigned int uiSubresources = pTexture->uiLevels * pTexture->uiFaces;
    for (unsigned int i = 0; i < uiSubresources; ++i)
    {
        if (pTexture->ppLock)
        {
            free(pTexture->ppLock[i]);
        }
        if (pTexture->ppSurface && pTexture->ppSurface[i])
        {
            FreeSurface(pTexture->ppSurface[i]);
        }
    }
    free(pTexture->ppLock);
    free(pTexture->pucLevelState);
    free(pTexture->ppSurface);
    ReleaseCom(pTexture->pSrv);
    ReleaseCom(pTexture->pResource);
    free(pTexture);
}

static unsigned long HoldTexture(RedD3D11Texture* pTexture)
{
    return pTexture ? (unsigned long)++pTexture->iRefCount : 0;
}

static unsigned long DropTexture(RedD3D11Texture* pTexture)
{
    if (!pTexture)
    {
        return 0;
    }
    const int iLeft = --pTexture->iRefCount;
    if (iLeft <= 0)
    {
        FreeTexture(pTexture);
        return 0;
    }
    return (unsigned long)iLeft;
}

static unsigned long HoldSurfaceRef(RedD3D11Surface* pSurface)
{
    if (!pSurface)
    {
        return 0;
    }
    if (pSurface->iRefCount++ == 0 && pSurface->pOwner)
    {
        HoldTexture(pSurface->pOwner);
    }
    return (unsigned long)pSurface->iRefCount;
}

static unsigned long DropSurfaceRef(RedD3D11Surface* pSurface)
{
    if (!pSurface || pSurface->iRefCount <= 0)
    {
        return 0;
    }
    const int iLeft = --pSurface->iRefCount;
    if (iLeft == 0 && !pSurface->bEmbedded)
    {
        if (pSurface->pOwner)
        {
            DropTexture(pSurface->pOwner);
        }
        else
        {
            FreeSurface(pSurface);
        }
    }
    return (unsigned long)iLeft;
}

static unsigned int BlockBytes(unsigned int uiFormat)
{
    if (uiFormat == D3DFMT_DXT1)
    {
        return 8;
    }
    return uiFormat == D3DFMT_DXT3 || uiFormat == D3DFMT_DXT5 ? 16 : 0;
}

static bool LevelLayout(const RedD3D11Texture* pTexture, unsigned int uiLevel, unsigned int& ruiPitch,
                        unsigned int& ruiRows, unsigned int& ruiSlices)
{
    const unsigned int uiWidth = Extent(pTexture->uiWidth, uiLevel);
    const unsigned int uiHeight = Extent(pTexture->uiHeight, uiLevel);
    ruiSlices = pTexture->eType == RED_RTYPE_VOLUMETEXTURE ? Extent(pTexture->uiDepth, uiLevel) : 1;
    const unsigned int uiBlock = BlockBytes((unsigned int)pTexture->eFormat);
    unsigned long long ullPitch;
    if (uiBlock)
    {
        ullPitch = (unsigned long long)((uiWidth + 3) / 4) * uiBlock;
        ruiRows = (uiHeight + 3) / 4;
    }
    else
    {
        ullPitch = (unsigned long long)uiWidth *
                   (unsigned int)pcRedTextureChunk::BytesFromFormat((unsigned int)pTexture->eFormat);
        ruiRows = uiHeight;
    }
    const unsigned long long ullBytes = ullPitch * ruiRows * ruiSlices;
    if (ullPitch == 0 || ullBytes > 0x7FFFFFFFull)
    {
        return false;
    }
    ruiPitch = (unsigned int)ullPitch;
    return true;
}

static unsigned int Expand5(unsigned int uiValue)
{
    return (uiValue << 3) | (uiValue >> 2);
}

static unsigned int Expand6(unsigned int uiValue)
{
    return (uiValue << 2) | (uiValue >> 4);
}

static void ConvertToBgra(unsigned int uiSource, const unsigned char* pucSrc, unsigned int uiSrcPitch,
                          unsigned char* pucDst, unsigned int uiDstPitch, unsigned int uiWidth, unsigned int uiRows)
{
    for (unsigned int y = 0; y < uiRows; ++y)
    {
        const unsigned char* pucIn = pucSrc + (size_t)y * uiSrcPitch;
        unsigned char* pucOut = pucDst + (size_t)y * uiDstPitch;
        for (unsigned int x = 0; x < uiWidth; ++x)
        {
            unsigned int uiB;
            unsigned int uiG;
            unsigned int uiR;
            unsigned int uiA;
            if (uiSource == D3DFMT_L8)
            {
                uiB = uiG = uiR = pucIn[x];
                uiA = 0xFF;
            }
            else
            {
                const unsigned int uiLow = pucIn[x * 2];
                const unsigned int uiHigh = pucIn[x * 2 + 1];
                const unsigned int uiValue = uiLow | (uiHigh << 8);
                switch (uiSource)
                {
                case D3DFMT_A8L8:
                    uiB = uiG = uiR = uiLow;
                    uiA = uiHigh;
                    break;
                case D3DFMT_R5G6B5:
                    uiR = Expand5((uiValue >> 11) & 0x1F);
                    uiG = Expand6((uiValue >> 5) & 0x3F);
                    uiB = Expand5(uiValue & 0x1F);
                    uiA = 0xFF;
                    break;
                case D3DFMT_A1R5G5B5:
                    uiA = (uiValue & 0x8000) ? 0xFF : 0;
                    uiR = Expand5((uiValue >> 10) & 0x1F);
                    uiG = Expand5((uiValue >> 5) & 0x1F);
                    uiB = Expand5(uiValue & 0x1F);
                    break;
                default:
                    uiA = ((uiValue >> 12) & 0xF) * 0x11;
                    uiR = ((uiValue >> 8) & 0xF) * 0x11;
                    uiG = ((uiValue >> 4) & 0xF) * 0x11;
                    uiB = (uiValue & 0xF) * 0x11;
                    break;
                }
            }
            pucOut[x * 4] = (unsigned char)uiB;
            pucOut[x * 4 + 1] = (unsigned char)uiG;
            pucOut[x * 4 + 2] = (unsigned char)uiR;
            pucOut[x * 4 + 3] = (unsigned char)uiA;
        }
    }
}

static void ConvertFromBgra(unsigned int uiTarget, const unsigned char* pucIn, unsigned char* pucOut,
                            unsigned int uiWidth)
{
    for (unsigned int x = 0; x < uiWidth; ++x)
    {
        const unsigned int uiB = pucIn[x * 4];
        const unsigned int uiG = pucIn[x * 4 + 1];
        const unsigned int uiR = pucIn[x * 4 + 2];
        const unsigned int uiA = pucIn[x * 4 + 3];
        unsigned int uiValue;
        switch (uiTarget)
        {
        case D3DFMT_L8:
            pucOut[x] = (unsigned char)uiB;
            continue;
        case D3DFMT_A8L8:
            uiValue = uiB | (uiA << 8);
            break;
        case D3DFMT_R5G6B5:
            uiValue = ((uiR >> 3) << 11) | ((uiG >> 2) << 5) | (uiB >> 3);
            break;
        case D3DFMT_A1R5G5B5:
            uiValue = ((uiA >> 7) << 15) | ((uiR >> 3) << 10) | ((uiG >> 3) << 5) | (uiB >> 3);
            break;
        default:
            uiValue = ((uiA >> 4) << 12) | ((uiR >> 4) << 8) | ((uiG >> 4) << 4) | (uiB >> 4);
            break;
        }
        pucOut[x * 2] = (unsigned char)(uiValue & 0xFF);
        pucOut[x * 2 + 1] = (unsigned char)(uiValue >> 8);
    }
}

static const unsigned char kucLevelFilled = 1;
static const unsigned char kucLevelLocked = 2;

static void GpuWroteLevel(RedD3D11Surface* pSurface)
{
    RedD3D11Texture* pOwner = pSurface->pOwner;
    if (!pOwner || pOwner->bStaging)
    {
        return;
    }
    const unsigned int uiSub = D3D11CalcSubresource(pSurface->uiLevel, pSurface->uiFace, pOwner->uiLevels);
    pOwner->pucLevelState[uiSub] |= kucLevelFilled;
    if (!(pOwner->pucLevelState[uiSub] & kucLevelLocked))
    {
        free(pOwner->ppLock[uiSub]);
        pOwner->ppLock[uiSub] = 0;
    }
}

static int Support16Index(unsigned int uiFormat)
{
    switch (uiFormat)
    {
    case D3DFMT_R5G6B5:
        return 0;
    case D3DFMT_A1R5G5B5:
        return 1;
    case D3DFMT_A4R4G4B4:
        return 2;
    default:
        return -1;
    }
}

static const DXGI_FORMAT kaeFormat16[3] = {DXGI_FORMAT_B5G6R5_UNORM, DXGI_FORMAT_B5G5R5A1_UNORM,
                                           DXGI_FORMAT_B4G4R4A4_UNORM};

static const unsigned int kuiTextureNeed = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_TEXTURECUBE |
                                           D3D11_FORMAT_SUPPORT_SHADER_SAMPLE | D3D11_FORMAT_SUPPORT_MIP;

void RedBackendD3D11::HoldSurface(RedGpuSurface* pSurface)
{
    HoldSurfaceRef(Surf(pSurface));
}

void RedBackendD3D11::DropSurface(RedGpuSurface* pSurface)
{
    DropSurfaceRef(Surf(pSurface));
}

void RedBackendD3D11::DropTextures()
{
    for (unsigned int i = 0; i < 16; ++i)
    {
        DropTexture(Tex(m_apTexture[i]));
        m_apTexture[i] = 0;
    }
}

ID3D11Device* RedBackendD3D11::FormatDevice(unsigned int uiAdapter)
{
    if (m_pDevice)
    {
        return m_pDevice;
    }
    if (uiAdapter >= m_uiAdapters)
    {
        return 0;
    }
    if (m_pProbe && m_uiProbeAdapter == uiAdapter)
    {
        return m_pProbe;
    }
    ReleaseCom(m_pProbe);
    m_pProbe = 0;
    if (FAILED(D3D11CreateDevice(m_akAdapters[uiAdapter].pAdapter, D3D_DRIVER_TYPE_UNKNOWN, 0, 0, 0, 0,
                                 D3D11_SDK_VERSION, &m_pProbe, 0, 0)))
    {
        m_pProbe = 0;
        return 0;
    }
    m_uiProbeAdapter = uiAdapter;
    return m_pProbe;
}

void RedBackendD3D11::ReadFormatSupport()
{
    for (int i = 0; i < 3; ++i)
    {
        UINT uiSupport = 0;
        if (FAILED(m_pDevice->CheckFormatSupport(kaeFormat16[i], &uiSupport)))
        {
            uiSupport = 0;
        }
        m_auiSupport16[i] = uiSupport;
    }
}

bool RedBackendD3D11::Supports(int iDxgi, unsigned int uiNeed)
{
    for (int i = 0; i < 3; ++i)
    {
        if (kaeFormat16[i] == (DXGI_FORMAT)iDxgi)
        {
            return (m_auiSupport16[i] & uiNeed) == uiNeed;
        }
    }
    return true;
}

bool RedBackendD3D11::MapFormat(RedFormat eFormat, unsigned int uiNeed, int& riDxgi, bool& rbConvert)
{
    rbConvert = false;
    switch ((unsigned int)eFormat)
    {
    case D3DFMT_DXT1:
        riDxgi = DXGI_FORMAT_BC1_UNORM;
        return true;
    case D3DFMT_DXT3:
        riDxgi = DXGI_FORMAT_BC2_UNORM;
        return true;
    case D3DFMT_DXT5:
        riDxgi = DXGI_FORMAT_BC3_UNORM;
        return true;
    case D3DFMT_A8R8G8B8:
        riDxgi = DXGI_FORMAT_B8G8R8A8_UNORM;
        return true;
    case D3DFMT_X8R8G8B8:
        riDxgi = DXGI_FORMAT_B8G8R8X8_UNORM;
        return true;
    case D3DFMT_V8U8:
        riDxgi = DXGI_FORMAT_R8G8_SNORM;
        return true;
    case D3DFMT_L8:
    case D3DFMT_A8L8:
        riDxgi = DXGI_FORMAT_B8G8R8A8_UNORM;
        rbConvert = true;
        return true;
    default:
        break;
    }
    const int iIndex = Support16Index((unsigned int)eFormat);
    if (iIndex < 0)
    {
        return false;
    }
    riDxgi = kaeFormat16[iIndex];
    if (!Supports(riDxgi, uiNeed))
    {
        riDxgi = DXGI_FORMAT_B8G8R8A8_UNORM;
        rbConvert = true;
    }
    return true;
}

unsigned long RedBackendD3D11::AddRef()
{
    return m_pDevice ? m_pDevice->AddRef() : 0;
}

unsigned long RedBackendD3D11::Release()
{
    return m_pDevice ? m_pDevice->Release() : 0;
}

unsigned long RedBackendD3D11::Release(RedGpuBaseTexture* pTexture)
{
    return DropTexture(Tex(pTexture));
}

long RedBackendD3D11::SetRenderState(unsigned long ulState, unsigned long ulValue)
{
    if (ulState >= 256)
    {
        return RED_ERR_INVALIDCALL;
    }
    m_aulRenderState[ulState] = ulValue;
    m_uiDirty |= RenderStateGroup(ulState);
    return RED_OK;
}

long RedBackendD3D11::GetRenderState(unsigned long ulState, unsigned long* pulValue)
{
    if (ulState >= 256 || !pulValue)
    {
        return RED_ERR_INVALIDCALL;
    }
    *pulValue = m_aulRenderState[ulState];
    return RED_OK;
}

long RedBackendD3D11::SetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long ulValue)
{
    if (ulStage >= 8 || ulType >= 33)
    {
        return RED_ERR_INVALIDCALL;
    }
    m_aulStageState[ulStage][ulType] = ulValue;
    return RED_OK;
}

long RedBackendD3D11::GetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long* pulValue)
{
    if (ulStage >= 8 || ulType >= 33 || !pulValue)
    {
        return RED_ERR_INVALIDCALL;
    }
    *pulValue = m_aulStageState[ulStage][ulType];
    return RED_OK;
}

long RedBackendD3D11::SetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long ulValue)
{
    if (ulSampler >= 16 || ulType >= 14)
    {
        return RED_ERR_INVALIDCALL;
    }
    m_aulSamplerState[ulSampler][ulType] = ulValue;
    m_uiSamplerDirty |= 1u << ulSampler;
    return RED_OK;
}

long RedBackendD3D11::GetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long* pulValue)
{
    if (ulSampler >= 16 || ulType >= 14 || !pulValue)
    {
        return RED_ERR_INVALIDCALL;
    }
    *pulValue = m_aulSamplerState[ulSampler][ulType];
    return RED_OK;
}

long RedBackendD3D11::SetTexture(unsigned long ulStage, RedGpuBaseTexture* pTexture)
{
    if (ulStage >= 16)
    {
        return RED_ERR_INVALIDCALL;
    }
    HoldTexture(Tex(pTexture));
    DropTexture(Tex(m_apTexture[ulStage]));
    m_apTexture[ulStage] = pTexture;
    m_uiTextureDirty |= 1u << ulStage;
    return RED_OK;
}

long RedBackendD3D11::GetTexture(unsigned long ulStage, RedGpuBaseTexture** ppTexture)
{
    if (ulStage >= 16 || !ppTexture)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppTexture = m_apTexture[ulStage];
    HoldTexture(Tex(m_apTexture[ulStage]));
    return RED_OK;
}

long RedBackendD3D11::SetTransform(unsigned long, const RedGpuMatrix* pMatrix)
{
    return pMatrix ? RED_OK : RED_ERR_INVALIDCALL;
}

long RedBackendD3D11::SetMaterial(const RedGpuMaterial* pMaterial)
{
    if (!pMaterial)
    {
        return RED_ERR_INVALIDCALL;
    }
    m_kMaterial = *pMaterial;
    return RED_OK;
}

long RedBackendD3D11::SetFVF(unsigned long ulFVF)
{
    m_ulFVF = ulFVF;
    DropDecl(Decl(m_pDecl));
    m_pDecl = 0;
    m_uiDirty |= DIRTY_VERTEX;
    return RED_OK;
}

long RedBackendD3D11::GetFVF(unsigned long* pulFVF)
{
    if (!pulFVF)
    {
        return RED_ERR_INVALIDCALL;
    }
    *pulFVF = m_ulFVF;
    return RED_OK;
}

long RedBackendD3D11::SetVertexShader(RedGpuVertexShader* pShader)
{
    HoldShader(reinterpret_cast<RedD3D11Shader*>(pShader));
    ReleaseShader(reinterpret_cast<RedD3D11Shader*>(m_pVertexShader));
    m_pVertexShader = pShader;
    m_uiDirty |= DIRTY_VERTEX;
    return RED_OK;
}

long RedBackendD3D11::SetPixelShader(RedGpuPixelShader* pShader)
{
    HoldShader(reinterpret_cast<RedD3D11Shader*>(pShader));
    ReleaseShader(reinterpret_cast<RedD3D11Shader*>(m_pPixelShader));
    m_pPixelShader = pShader;
    m_uiDirty |= DIRTY_PIXEL;
    return RED_OK;
}

long RedBackendD3D11::GetPixelShader(RedGpuPixelShader** ppShader)
{
    if (!ppShader)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppShader = m_pPixelShader;
    HoldShader(reinterpret_cast<RedD3D11Shader*>(m_pPixelShader));
    return RED_OK;
}

long RedBackendD3D11::SetVertexDeclaration(RedGpuDecl* pDecl)
{
    HoldDecl(Decl(pDecl));
    DropDecl(Decl(m_pDecl));
    m_pDecl = pDecl;
    m_ulFVF = 0;
    m_uiDirty |= DIRTY_VERTEX;
    return RED_OK;
}

long RedBackendD3D11::SetVertexShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount)
{
    if (uiStart > 256 || uiCount > 256 - uiStart || (uiCount && !pfData))
    {
        return RED_ERR_INVALIDCALL;
    }
    memcpy(m_afVertexConst[uiStart], pfData, uiCount * 4 * sizeof(float));
    m_uiDirty |= DIRTY_VSCONST;
    return RED_OK;
}

long RedBackendD3D11::SetPixelShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount)
{
    if (uiStart > 256 || uiCount > 256 - uiStart || (uiCount && !pfData))
    {
        return RED_ERR_INVALIDCALL;
    }
    memcpy(m_afPixelConst[uiStart], pfData, uiCount * 4 * sizeof(float));
    m_uiDirty |= DIRTY_PSCONST;
    return RED_OK;
}

long RedBackendD3D11::GetPixelShaderConstantF(unsigned int uiStart, float* pfData, unsigned int uiCount)
{
    if (uiStart > 256 || uiCount > 256 - uiStart || (uiCount && !pfData))
    {
        return RED_ERR_INVALIDCALL;
    }
    memcpy(pfData, m_afPixelConst[uiStart], uiCount * 4 * sizeof(float));
    return RED_OK;
}

long RedBackendD3D11::SetStreamSource(unsigned int uiStream, RedGpuVertexBuffer* pBuffer, unsigned int uiOffset,
                                      unsigned int uiStride)
{
    if (uiStream >= 16)
    {
        return RED_ERR_INVALIDCALL;
    }
    HoldBuffer(Buf(pBuffer));
    DropBuffer(Buf(m_akStream[uiStream].pBuffer));
    m_akStream[uiStream].pBuffer = pBuffer;
    m_akStream[uiStream].uiOffset = uiOffset;
    m_akStream[uiStream].uiStride = uiStride;
    m_uiDirty |= DIRTY_STREAMS;
    return RED_OK;
}

long RedBackendD3D11::SetIndices(RedGpuIndexBuffer* pBuffer)
{
    HoldBuffer(Buf(pBuffer));
    DropBuffer(Buf(m_pIndices));
    m_pIndices = pBuffer;
    m_uiDirty |= DIRTY_INDICES;
    return RED_OK;
}

void RedBackendD3D11::ApplyViewport()
{
    if (!m_pContext)
    {
        return;
    }
    D3D11_VIEWPORT kVp;
    kVp.TopLeftX = (float)m_kViewport.X + 0.5f;
    kVp.TopLeftY = (float)m_kViewport.Y + 0.5f;
    kVp.Width = (float)m_kViewport.Width;
    kVp.Height = (float)m_kViewport.Height;
    kVp.MinDepth = m_kViewport.MinZ;
    kVp.MaxDepth = m_kViewport.MaxZ;
    m_pContext->RSSetViewports(1, &kVp);
}

long RedBackendD3D11::SetViewport(const RedGpuViewport* pViewport)
{
    if (!pViewport)
    {
        return RED_ERR_INVALIDCALL;
    }
    m_kViewport = *pViewport;
    ApplyViewport();
    return RED_OK;
}

long RedBackendD3D11::GetViewport(RedGpuViewport* pViewport)
{
    if (!pViewport)
    {
        return RED_ERR_INVALIDCALL;
    }
    *pViewport = m_kViewport;
    return RED_OK;
}

void RedBackendD3D11::FullViewport(RedGpuSurface* pSurface)
{
    RedGpuSurfaceDesc kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    GetDesc(pSurface, &kDesc);
    m_kViewport.X = 0;
    m_kViewport.Y = 0;
    m_kViewport.Width = kDesc.Width;
    m_kViewport.Height = kDesc.Height;
    m_kViewport.MinZ = 0.0f;
    m_kViewport.MaxZ = 1.0f;
    ApplyViewport();
}

long RedBackendD3D11::SetRenderTarget(unsigned long ulIndex, RedGpuSurface* pSurface)
{
    if (ulIndex != 0 || !pSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    HoldSurface(pSurface);
    DropSurface(m_pRenderTarget);
    m_pRenderTarget = pSurface;
    m_uiDirty |= DIRTY_TARGETS;
    FullViewport(pSurface);
    return RED_OK;
}

long RedBackendD3D11::GetRenderTarget(unsigned long ulIndex, RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = 0;
    if (ulIndex != 0 || !m_pRenderTarget)
    {
        return RED_E_FAIL;
    }
    *ppSurface = m_pRenderTarget;
    HoldSurface(m_pRenderTarget);
    return RED_OK;
}

long RedBackendD3D11::SetDepthStencilSurface(RedGpuSurface* pSurface)
{
    HoldSurface(pSurface);
    DropSurface(m_pDepthStencil);
    m_pDepthStencil = pSurface;
    m_uiDirty |= DIRTY_TARGETS;
    return RED_OK;
}

long RedBackendD3D11::GetDepthStencilSurface(RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = 0;
    if (!m_pDepthStencil)
    {
        return RED_E_FAIL;
    }
    *ppSurface = m_pDepthStencil;
    HoldSurface(m_pDepthStencil);
    return RED_OK;
}

long RedBackendD3D11::GetBackBuffer(unsigned int uiSwapChain, unsigned int uiBackBuffer, unsigned long,
                                    RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = 0;
    if (uiSwapChain != 0 || uiBackBuffer != 0 || !m_kBackBuffer.pTexture)
    {
        return RED_ERR_INVALIDCALL;
    }
    ++m_kBackBuffer.iRefCount;
    *ppSurface = reinterpret_cast<RedGpuSurface*>(&m_kBackBuffer);
    return RED_OK;
}

static bool SurfaceRect(const RedGpuRect* pRect, const RedD3D11Surface* pSurface, RedGpuRect& rOut)
{
    if (!pRect)
    {
        rOut.left = 0;
        rOut.top = 0;
        rOut.right = (long)pSurface->kDesc.Width;
        rOut.bottom = (long)pSurface->kDesc.Height;
        return rOut.right > 0 && rOut.bottom > 0;
    }
    rOut = *pRect;
    return rOut.left >= 0 && rOut.top >= 0 && rOut.left < rOut.right && rOut.top < rOut.bottom &&
           rOut.right <= (long)pSurface->kDesc.Width && rOut.bottom <= (long)pSurface->kDesc.Height;
}

static unsigned int SurfaceSubresource(const RedD3D11Surface* pSurface)
{
    return pSurface->pOwner ? D3D11CalcSubresource(pSurface->uiLevel, pSurface->uiFace, pSurface->pOwner->uiLevels)
                            : 0;
}

void RedBackendD3D11::UnbindSurfaceSrv(const RedD3D11Surface* pSurface)
{
    const ID3D11ShaderResourceView* pOwnerSrv = pSurface->pOwner ? pSurface->pOwner->pSrv : 0;
    for (unsigned int i = 0; i < 16; ++i)
    {
        if (m_apBoundSrv[i] && (m_apBoundSrv[i] == pOwnerSrv || m_apBoundSrv[i] == pSurface->pSrv))
        {
            ID3D11ShaderResourceView* pNone = 0;
            m_pContext->PSSetShaderResources(i, 1, &pNone);
            m_apBoundSrv[i] = 0;
            m_uiTextureDirty |= 1u << i;
        }
    }
}

void RedBackendD3D11::BindInternalTargets(const RedD3D11Surface* pColor, ID3D11DepthStencilView* pDsv)
{
    ID3D11RenderTargetView* pRtv = pColor ? pColor->pRtv : 0;
    if (pColor)
    {
        UnbindSurfaceSrv(pColor);
    }
    m_pContext->OMSetRenderTargets(pRtv ? 1 : 0, pRtv ? &pRtv : 0, pDsv);
    m_pBoundRtv = pRtv;
    m_pBoundDsv = pDsv;
    m_uiDirty |= DIRTY_TARGETS;
}

ID3D11ShaderResourceView* RedBackendD3D11::SourceView(RedD3D11Surface* pSurface)
{
    const RedD3D11Texture* pOwner = pSurface->pOwner;
    if (pSurface->pSrv || !pOwner)
    {
        return pSurface->pSrv;
    }
    if (pOwner->bStaging || pOwner->eType != RED_RTYPE_TEXTURE)
    {
        return 0;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC kView;
    memset(&kView, 0, sizeof(kView));
    kView.Format = (DXGI_FORMAT)pOwner->iDxgiFormat;
    kView.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    kView.Texture2D.MostDetailedMip = pSurface->uiLevel;
    kView.Texture2D.MipLevels = 1;
    if (FAILED(m_pDevice->CreateShaderResourceView(pSurface->pTexture, &kView, &pSurface->pSrv)))
    {
        pSurface->pSrv = 0;
    }
    return pSurface->pSrv;
}

RedD3D11Surface* RedBackendD3D11::ResolvedSource(RedD3D11Surface* pSurface)
{
    D3D11_TEXTURE2D_DESC kSource;
    pSurface->pTexture->GetDesc(&kSource);
    if (kSource.SampleDesc.Count == 1)
    {
        return pSurface;
    }
    if (kSource.Format != DXGI_FORMAT_B8G8R8A8_UNORM)
    {
        return 0;
    }
    if (m_kResolve.pTexture &&
        (m_kResolve.kDesc.Width != kSource.Width || m_kResolve.kDesc.Height != kSource.Height))
    {
        ReleaseCom(m_kResolve.pSrv);
        ReleaseCom(m_kResolve.pTexture);
        m_kResolve.pSrv = 0;
        m_kResolve.pTexture = 0;
    }
    if (!m_kResolve.pTexture)
    {
        D3D11_TEXTURE2D_DESC kDesc;
        memset(&kDesc, 0, sizeof(kDesc));
        kDesc.Width = kSource.Width;
        kDesc.Height = kSource.Height;
        kDesc.MipLevels = 1;
        kDesc.ArraySize = 1;
        kDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        kDesc.SampleDesc.Count = 1;
        kDesc.Usage = D3D11_USAGE_DEFAULT;
        kDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        HRESULT hr = m_pDevice->CreateTexture2D(&kDesc, 0, &m_kResolve.pTexture);
        if (SUCCEEDED(hr))
        {
            hr = m_pDevice->CreateShaderResourceView(m_kResolve.pTexture, 0, &m_kResolve.pSrv);
        }
        if (FAILED(hr))
        {
            ReleaseCom(m_kResolve.pTexture);
            m_kResolve.pTexture = 0;
            m_kResolve.pSrv = 0;
            return 0;
        }
        memset(&m_kResolve.kDesc, 0, sizeof(m_kResolve.kDesc));
        m_kResolve.bEmbedded = true;
        m_kResolve.kDesc.Format = pSurface->kDesc.Format;
        m_kResolve.kDesc.Type = RED_RTYPE_SURFACE;
        m_kResolve.kDesc.Pool = RED_POOL_DEFAULT;
        m_kResolve.kDesc.Width = kSource.Width;
        m_kResolve.kDesc.Height = kSource.Height;
    }
    m_pContext->ResolveSubresource(m_kResolve.pTexture, 0, pSurface->pTexture, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    return &m_kResolve;
}

void RedBackendD3D11::DrawInternal(ID3D11PixelShader* pPixel, ID3D11BlendState* pBlend,
                                   ID3D11DepthStencilState* pDepth, unsigned int uiStencilRef,
                                   const D3D11_VIEWPORT& rViewport, const RedGpuRect& rScissor)
{
    static const float kafFactor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    D3D11_RECT kScissor;
    kScissor.left = rScissor.left;
    kScissor.top = rScissor.top;
    kScissor.right = rScissor.right;
    kScissor.bottom = rScissor.bottom;
    m_pContext->IASetInputLayout(0);
    m_pContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    m_pContext->VSSetShader(m_pFillVertex, 0, 0);
    m_pContext->PSSetShader(pPixel, 0, 0);
    m_pContext->VSSetConstantBuffers(0, 1, &m_pInternalConst);
    m_pContext->PSSetConstantBuffers(0, 1, &m_pInternalConst);
    m_pContext->OMSetBlendState(pBlend, kafFactor, 0xFFFFFFFFu);
    m_pContext->OMSetDepthStencilState(pDepth, uiStencilRef);
    m_pContext->RSSetState(m_pInternalRaster);
    m_pContext->RSSetViewports(1, &rViewport);
    m_pContext->RSSetScissorRects(1, &kScissor);
    m_pContext->Draw(4, 0);
    m_iTopology = -1;
    m_uiDirty |= DIRTY_VERTEX | DIRTY_PIXEL | DIRTY_BLEND | DIRTY_DEPTH | DIRTY_RASTER | DIRTY_CBUFFERS;
    ApplyViewport();
}

bool RedBackendD3D11::WriteInternalConstants(unsigned long ulColor, float fZ, const float* pfTex)
{
    D3D11_MAPPED_SUBRESOURCE kMapped;
    if (FAILED(m_pContext->Map(m_pInternalConst, 0, D3D11_MAP_WRITE_DISCARD, 0, &kMapped)))
    {
        return false;
    }
    float(*pafRegister)[4] = (float(*)[4])kMapped.pData;
    memset(pafRegister, 0, 98 * 4 * sizeof(float));
    ColorToFloats(ulColor, pafRegister[16]);
    pafRegister[97][0] = fZ;
    if (pfTex)
    {
        memcpy(pafRegister[17], pfTex, 4 * sizeof(float));
    }
    m_pContext->Unmap(m_pInternalConst, 0);
    return true;
}

long RedBackendD3D11::BlitRect(RedD3D11Surface* pSource, const RedGpuRect& rSource, RedD3D11Surface* pDest,
                               const RedGpuRect& rDest, unsigned long ulFilter)
{
    ID3D11ShaderResourceView* pSrv = SourceView(pSource);
    if (!pSrv || !pDest->pRtv)
    {
        return RED_ERR_INVALIDCALL;
    }
    D3D11_VIEWPORT kViewport;
    kViewport.TopLeftX = (float)rDest.left;
    kViewport.TopLeftY = (float)rDest.top;
    kViewport.Width = (float)(rDest.right - rDest.left);
    kViewport.Height = (float)(rDest.bottom - rDest.top);
    kViewport.MinDepth = 0.0f;
    kViewport.MaxDepth = 1.0f;
    const float afTex[4] = {(float)(rSource.right - rSource.left) / (float)pSource->kDesc.Width,
                            (float)(rSource.bottom - rSource.top) / (float)pSource->kDesc.Height,
                            (float)rSource.left / (float)pSource->kDesc.Width,
                            (float)rSource.top / (float)pSource->kDesc.Height};
    if (!WriteInternalConstants(0, 0.0f, afTex))
    {
        return RED_E_FAIL;
    }
    BindInternalTargets(pDest, 0);
    m_pContext->PSSetShaderResources(0, 1, &pSrv);
    m_pContext->PSSetSamplers(0, 1, &m_apBlitSampler[ulFilter >= D3DTEXF_LINEAR ? 1 : 0]);
    DrawInternal(m_pBlitPixel, m_apInternalBlend[1], m_apClearDepth[0], 0, kViewport, rDest);
    ID3D11ShaderResourceView* pNone = 0;
    m_pContext->PSSetShaderResources(0, 1, &pNone);
    m_apBoundSrv[0] = 0;
    m_uiTextureDirty |= 1u;
    m_uiSamplerDirty |= 1u;
    return RED_OK;
}

long RedBackendD3D11::StretchRect(RedGpuSurface* pSource, const RedGpuRect* pSourceRect, RedGpuSurface* pDest,
                                  const RedGpuRect* pDestRect, unsigned long ulFilter)
{
    RedD3D11Surface* pFrom = Surf(pSource);
    RedD3D11Surface* pTo = Surf(pDest);
    if (pTo == &m_kChainSurface && m_kChainSurface.iRefCount > 0)
    {
        const long lBuilt = BuildChainSurface();
        if (FAILED(lBuilt))
        {
            return lBuilt;
        }
    }
    RedGpuRect kSource;
    RedGpuRect kDest;
    if (!m_pContext || !pFrom || !pTo || pFrom == pTo || !pFrom->pTexture || !pTo->pTexture ||
        !SurfaceRect(pSourceRect, pFrom, kSource) || !SurfaceRect(pDestRect, pTo, kDest))
    {
        return RED_ERR_INVALIDCALL;
    }
    D3D11_TEXTURE2D_DESC kFromDesc;
    D3D11_TEXTURE2D_DESC kToDesc;
    pFrom->pTexture->GetDesc(&kFromDesc);
    pTo->pTexture->GetDesc(&kToDesc);
    if (kFromDesc.SampleDesc.Count > 1)
    {
        if (kSource.left == 0 && kSource.top == 0 && kSource.right == (long)kFromDesc.Width &&
            kSource.bottom == (long)kFromDesc.Height && kDest.left == 0 && kDest.top == 0 &&
            kDest.right == (long)pTo->kDesc.Width && kDest.bottom == (long)pTo->kDesc.Height &&
            pTo->kDesc.Width == kFromDesc.Width && pTo->kDesc.Height == kFromDesc.Height &&
            kFromDesc.Format == kToDesc.Format && kToDesc.SampleDesc.Count == 1 &&
            kToDesc.Usage == D3D11_USAGE_DEFAULT)
        {
            m_pContext->ResolveSubresource(pTo->pTexture, SurfaceSubresource(pTo), pFrom->pTexture, 0,
                                           kFromDesc.Format);
            GpuWroteLevel(pTo);
            return RED_OK;
        }
        pFrom = ResolvedSource(pFrom);
        if (!pFrom)
        {
            return RED_ERR_INVALIDCALL;
        }
        pFrom->pTexture->GetDesc(&kFromDesc);
    }
    if (kSource.right - kSource.left == kDest.right - kDest.left &&
        kSource.bottom - kSource.top == kDest.bottom - kDest.top && kFromDesc.Format == kToDesc.Format &&
        kFromDesc.SampleDesc.Count == 1 && kToDesc.SampleDesc.Count == 1)
    {
        D3D11_BOX kBox;
        kBox.left = (UINT)kSource.left;
        kBox.top = (UINT)kSource.top;
        kBox.front = 0;
        kBox.right = (UINT)kSource.right;
        kBox.bottom = (UINT)kSource.bottom;
        kBox.back = 1;
        m_pContext->CopySubresourceRegion(pTo->pTexture, SurfaceSubresource(pTo), (UINT)kDest.left,
                                          (UINT)kDest.top, 0, pFrom->pTexture, SurfaceSubresource(pFrom), &kBox);
        GpuWroteLevel(pTo);
        return RED_OK;
    }
    const long lStatus = BlitRect(pFrom, kSource, pTo, kDest, ulFilter);
    if (SUCCEEDED(lStatus))
    {
        GpuWroteLevel(pTo);
    }
    return lStatus;
}

long RedBackendD3D11::ColorFill(RedGpuSurface* pSurface, const RedGpuRect* pRect, unsigned long ulColor)
{
    RedD3D11Surface* pSurf = Surf(pSurface);
    RedGpuRect kRect;
    if (!m_pContext1 || !pSurf || !pSurf->pRtv || !SurfaceRect(pRect, pSurf, kRect))
    {
        return RED_ERR_INVALIDCALL;
    }
    float afColor[4];
    ColorToFloats(ulColor, afColor);
    D3D11_RECT kClear;
    kClear.left = kRect.left;
    kClear.top = kRect.top;
    kClear.right = kRect.right;
    kClear.bottom = kRect.bottom;
    m_pContext1->ClearView(pSurf->pRtv, afColor, &kClear, 1);
    return RED_OK;
}

enum
{
    QUERY_SIGNALED,
    QUERY_BUILDING,
    QUERY_ISSUED
};

long RedBackendD3D11::CreateQuery(unsigned long ulType, RedGpuQuery** ppQuery)
{
    if (ppQuery)
    {
        *ppQuery = 0;
    }
    if (!m_pDevice)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (ulType != D3DQUERYTYPE_EVENT && ulType != D3DQUERYTYPE_OCCLUSION)
    {
        return RED_ERR_NOTAVAILABLE;
    }
    if (!ppQuery)
    {
        return RED_OK;
    }
    RedD3D11Query* pQuery = (RedD3D11Query*)calloc(1, sizeof(RedD3D11Query));
    if (!pQuery)
    {
        return RED_E_OUTOFMEMORY;
    }
    pQuery->iRefCount = 1;
    pQuery->bOcclusion = ulType == D3DQUERYTYPE_OCCLUSION;
    pQuery->iState = QUERY_SIGNALED;
    D3D11_QUERY_DESC kDesc;
    kDesc.Query = pQuery->bOcclusion ? D3D11_QUERY_OCCLUSION : D3D11_QUERY_EVENT;
    kDesc.MiscFlags = 0;
    const HRESULT hr = m_pDevice->CreateQuery(&kDesc, &pQuery->pQuery);
    if (FAILED(hr))
    {
        free(pQuery);
        return hr;
    }
    *ppQuery = reinterpret_cast<RedGpuQuery*>(pQuery);
    return RED_OK;
}

void RedBackendD3D11::AbandonQuery(RedD3D11Query* pQuery)
{
    if (pQuery->iState == QUERY_SIGNALED)
    {
        return;
    }
    if (pQuery->iState == QUERY_BUILDING)
    {
        m_pContext->End(pQuery->pQuery);
    }
    else
    {
        UINT64 ullCount = 0;
        BOOL bDone = FALSE;
        const HRESULT hr = pQuery->bOcclusion
                               ? m_pContext->GetData(pQuery->pQuery, &ullCount, sizeof(ullCount),
                                                     D3D11_ASYNC_GETDATA_DONOTFLUSH)
                               : m_pContext->GetData(pQuery->pQuery, &bDone, sizeof(bDone),
                                                     D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if (hr == S_OK)
        {
            pQuery->ullResult = ullCount;
            pQuery->iState = QUERY_SIGNALED;
            return;
        }
    }
    D3D11_QUERY_DESC kDesc;
    kDesc.Query = pQuery->bOcclusion ? D3D11_QUERY_OCCLUSION : D3D11_QUERY_EVENT;
    kDesc.MiscFlags = 0;
    ID3D11Query* pFresh = 0;
    if (SUCCEEDED(m_pDevice->CreateQuery(&kDesc, &pFresh)))
    {
        ReleaseCom(pQuery->pQuery);
        pQuery->pQuery = pFresh;
    }
    pQuery->iState = QUERY_SIGNALED;
}

long RedBackendD3D11::Issue(RedGpuQuery* pQuery, unsigned long ulFlags)
{
    RedD3D11Query* pOwn = Query(pQuery);
    if (!pOwn || !m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (ulFlags & D3DISSUE_BEGIN)
    {
        if (pOwn->bOcclusion)
        {
            AbandonQuery(pOwn);
            m_pContext->Begin(pOwn->pQuery);
            pOwn->iState = QUERY_BUILDING;
        }
    }
    else if (ulFlags & D3DISSUE_END)
    {
        if (pOwn->iState == QUERY_ISSUED)
        {
            AbandonQuery(pOwn);
        }
        if (pOwn->bOcclusion && pOwn->iState != QUERY_BUILDING)
        {
            m_pContext->Begin(pOwn->pQuery);
        }
        m_pContext->End(pOwn->pQuery);
        pOwn->iState = QUERY_ISSUED;
    }
    return RED_OK;
}

long RedBackendD3D11::GetOcclusionCount(RedGpuQuery* pQuery, unsigned int& ruiCount, bool bFlush)
{
    RedD3D11Query* pOwn = Query(pQuery);
    if (!pOwn || !pOwn->bOcclusion || !m_pContext || pOwn->iState == QUERY_BUILDING)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (pOwn->iState == QUERY_ISSUED)
    {
        UINT64 ullCount = 0;
        const HRESULT hr =
            m_pContext->GetData(pOwn->pQuery, &ullCount, sizeof(ullCount), bFlush ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if (hr == S_FALSE)
        {
            return RED_S_FALSE;
        }
        if (FAILED(hr))
        {
            return RED_E_FAIL;
        }
        pOwn->ullResult = ullCount;
        pOwn->iState = QUERY_SIGNALED;
    }
    ruiCount = pOwn->ullResult > 0xFFFFFFFFull ? 0xFFFFFFFFu : (unsigned int)pOwn->ullResult;
    return RED_OK;
}

long RedBackendD3D11::IsEventDone(RedGpuQuery* pQuery, bool bFlush)
{
    RedD3D11Query* pOwn = Query(pQuery);
    if (!pOwn || pOwn->bOcclusion || !m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (pOwn->iState == QUERY_ISSUED)
    {
        BOOL bDone = FALSE;
        const HRESULT hr =
            m_pContext->GetData(pOwn->pQuery, &bDone, sizeof(bDone), bFlush ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if (hr == S_FALSE)
        {
            return RED_S_FALSE;
        }
        if (FAILED(hr))
        {
            return RED_E_FAIL;
        }
        pOwn->iState = QUERY_SIGNALED;
    }
    return RED_OK;
}

void RedBackendD3D11::SetGammaRamp(unsigned int, unsigned long, const RedGammaRamp*)
{
}

static unsigned int HashKey(const unsigned long long* pullKey)
{
    const unsigned long long ullHash =
        pullKey[0] * 0x9E3779B97F4A7C15ull ^ (pullKey[1] + 0x632BE59BD9B4E019ull) * 0xC2B2AE3D27D4EB4Full;
    return (unsigned int)(ullHash ^ (ullHash >> 29));
}

static RedD3D11StateEntry* CacheSlot(RedD3D11StateEntry* pEntries, unsigned int uiCapacity,
                                     const unsigned long long* pullKey)
{
    unsigned int i = HashKey(pullKey) & (uiCapacity - 1);
    while (pEntries[i].pState &&
           (pEntries[i].aullKey[0] != pullKey[0] || pEntries[i].aullKey[1] != pullKey[1]))
    {
        i = (i + 1) & (uiCapacity - 1);
    }
    return &pEntries[i];
}

static ID3D11DeviceChild* CacheFind(const RedD3D11StateCache& rCache, const unsigned long long* pullKey)
{
    return rCache.uiCapacity ? CacheSlot(rCache.pEntries, rCache.uiCapacity, pullKey)->pState : 0;
}

static bool CacheAdd(RedD3D11StateCache& rCache, const unsigned long long* pullKey, ID3D11DeviceChild* pState)
{
    if ((rCache.uiCount + 1) * 2 > rCache.uiCapacity)
    {
        const unsigned int uiCapacity = rCache.uiCapacity ? rCache.uiCapacity * 2 : 64;
        RedD3D11StateEntry* pEntries = (RedD3D11StateEntry*)calloc(uiCapacity, sizeof(RedD3D11StateEntry));
        if (!pEntries)
        {
            return false;
        }
        for (unsigned int i = 0; i < rCache.uiCapacity; ++i)
        {
            if (rCache.pEntries[i].pState)
            {
                *CacheSlot(pEntries, uiCapacity, rCache.pEntries[i].aullKey) = rCache.pEntries[i];
            }
        }
        free(rCache.pEntries);
        rCache.pEntries = pEntries;
        rCache.uiCapacity = uiCapacity;
    }
    RedD3D11StateEntry* pSlot = CacheSlot(rCache.pEntries, rCache.uiCapacity, pullKey);
    pSlot->aullKey[0] = pullKey[0];
    pSlot->aullKey[1] = pullKey[1];
    pSlot->pState = pState;
    ++rCache.uiCount;
    return true;
}

static void CacheRelease(RedD3D11StateCache& rCache)
{
    for (unsigned int i = 0; i < rCache.uiCapacity; ++i)
    {
        ReleaseCom(rCache.pEntries[i].pState);
    }
    free(rCache.pEntries);
    memset(&rCache, 0, sizeof(rCache));
}

static unsigned long long Byte(unsigned long ulValue, int iShift)
{
    return (unsigned long long)(ulValue & 0xFF) << iShift;
}

static void BothAlpha(unsigned long& rulSource, unsigned long& rulDest)
{
    if (rulSource == D3DBLEND_BOTHSRCALPHA)
    {
        rulSource = D3DBLEND_SRCALPHA;
        rulDest = D3DBLEND_INVSRCALPHA;
    }
    else if (rulSource == D3DBLEND_BOTHINVSRCALPHA)
    {
        rulSource = D3DBLEND_INVSRCALPHA;
        rulDest = D3DBLEND_SRCALPHA;
    }
}

static D3D11_BLEND AlphaFactor(unsigned long ulBlend)
{
    switch (ulBlend)
    {
    case D3DBLEND_SRCCOLOR:
        return D3D11_BLEND_SRC_ALPHA;
    case D3DBLEND_INVSRCCOLOR:
        return D3D11_BLEND_INV_SRC_ALPHA;
    case D3DBLEND_DESTCOLOR:
        return D3D11_BLEND_DEST_ALPHA;
    case D3DBLEND_INVDESTCOLOR:
        return D3D11_BLEND_INV_DEST_ALPHA;
    case D3DBLEND_SRCCOLOR2:
        return D3D11_BLEND_SRC1_ALPHA;
    case D3DBLEND_INVSRCCOLOR2:
        return D3D11_BLEND_INV_SRC1_ALPHA;
    default:
        return (D3D11_BLEND)ulBlend;
    }
}

static D3D11_FILTER_TYPE FilterType(unsigned long ulFilter)
{
    return ulFilter >= D3DTEXF_LINEAR ? D3D11_FILTER_TYPE_LINEAR : D3D11_FILTER_TYPE_POINT;
}

static unsigned int VertexCount(unsigned long ulType, unsigned int uiPrims)
{
    switch (ulType)
    {
    case RED_PT_POINTLIST:
        return uiPrims;
    case RED_PT_LINELIST:
        return uiPrims * 2;
    case RED_PT_LINESTRIP:
        return uiPrims + 1;
    case RED_PT_TRIANGLELIST:
        return uiPrims * 3;
    case RED_PT_TRIANGLESTRIP:
        return uiPrims + 2;
    default:
        return 0;
    }
}

static const char* const kapcSemantic[MAXD3DDECLUSAGE + 1] = {
    "POSITION", "BLENDWEIGHT", "BLENDINDICES", "NORMAL", "PSIZE", "TEXCOORD", "TANGENT",
    "BINORMAL", "TESSFACTOR", "POSITIONT",    "COLOR",  "FOG",   "DEPTH",    "SAMPLE"};

static const unsigned char kaucFill[][2] = {
    {D3DDECLUSAGE_POSITION, 0},     {D3DDECLUSAGE_POSITION, 1},     {D3DDECLUSAGE_POSITION, 2},
    {D3DDECLUSAGE_BLENDWEIGHT, 0},  {D3DDECLUSAGE_BLENDWEIGHT, 1},  {D3DDECLUSAGE_BLENDWEIGHT, 2},
    {D3DDECLUSAGE_BLENDINDICES, 0}, {D3DDECLUSAGE_BLENDINDICES, 1}, {D3DDECLUSAGE_BLENDINDICES, 2},
    {D3DDECLUSAGE_NORMAL, 0},       {D3DDECLUSAGE_TANGENT, 0},      {D3DDECLUSAGE_BINORMAL, 0},
    {D3DDECLUSAGE_COLOR, 0},        {D3DDECLUSAGE_COLOR, 1},        {D3DDECLUSAGE_TEXCOORD, 0},
    {D3DDECLUSAGE_TEXCOORD, 1}};

static const unsigned int kuiFillSlot = 15;

static const unsigned char kaucFillData[8] = {0, 0, 0, 255, 0, 0, 0, 1};

bool RedBackendD3D11::WarnOnce(unsigned int uiBit)
{
    if (m_uiWarned & uiBit)
    {
        return false;
    }
    m_uiWarned |= uiBit;
    return true;
}

void* RedBackendD3D11::MapConstants(ID3D11Buffer* pBuffer)
{
    D3D11_MAPPED_SUBRESOURCE kMapped;
    const HRESULT hr = m_pContext->Map(pBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &kMapped);
    if (SUCCEEDED(hr))
    {
        return kMapped.pData;
    }
    if (CheckRemoved(hr) != RED_ERR_DEVICEREMOVED && WarnOnce(WARN_CONSTMAP))
    {
        LOG(LogRender, Warning, "Direct3D 11 constant buffer map failed hr=0x%08X; draw dropped",
            (unsigned int)hr);
    }
    return 0;
}

void RedBackendD3D11::MarkAllDirty()
{
    m_uiDirty = 0xFFFFFFFFu;
    m_uiSamplerDirty = 0xFFFFu;
    m_uiTextureDirty = 0xFFFFu;
    m_iTopology = -1;
    m_pBoundRtv = 0;
    m_pBoundDsv = 0;
    memset(m_apBoundSrv, 0, sizeof(m_apBoundSrv));
}

long RedBackendD3D11::CreateDrawObjects()
{
    D3D11_BUFFER_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    kDesc.ByteWidth = sizeof(m_afVertexConst);
    kDesc.Usage = D3D11_USAGE_DYNAMIC;
    kDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    kDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    HRESULT hr = m_pDevice->CreateBuffer(&kDesc, 0, &m_pVertexConst);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateBuffer(&kDesc, 0, &m_pPixelConst);
    }
    if (SUCCEEDED(hr))
    {
        D3D11_BUFFER_DESC kFill;
        memset(&kFill, 0, sizeof(kFill));
        kFill.ByteWidth = sizeof(kaucFillData);
        kFill.Usage = D3D11_USAGE_IMMUTABLE;
        kFill.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA kData;
        memset(&kData, 0, sizeof(kData));
        kData.pSysMem = kaucFillData;
        hr = m_pDevice->CreateBuffer(&kFill, &kData, &m_pFill);
    }
    if (SUCCEEDED(hr))
    {
        hr = CreateInternalObjects();
    }
    return hr;
}

long RedBackendD3D11::CreateInternalObjects()
{
    const pcShaderPrograms::ProgramT* pFillVertex = pcShaderPrograms::FindNamed("fill_vs");
    const pcShaderPrograms::ProgramT* pFillPixel = pcShaderPrograms::FindNamed("fill_ps");
    const pcShaderPrograms::ProgramT* pBlitPixel = pcShaderPrograms::FindNamed("blit_ps");
    const pcShaderPrograms::ProgramT* pXyzrhwVertex = pcShaderPrograms::FindNamed("xyzrhw_vs");
    if (!pFillVertex || !pFillPixel || !pBlitPixel || !pXyzrhwVertex || !pFillVertex->pBytes5 ||
        !pFillPixel->pBytes5 || !pBlitPixel->pBytes5 || !pXyzrhwVertex->pBytes5)
    {
        LOG(LogRender, Error, "Direct3D 11 internal programs fill_vs, fill_ps, blit_ps or xyzrhw_vs are missing");
        return RED_E_FAIL;
    }
    HRESULT hr = m_pDevice->CreateVertexShader(pFillVertex->pBytes5, pFillVertex->uiSize5, 0, &m_pFillVertex);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreatePixelShader(pFillPixel->pBytes5, pFillPixel->uiSize5, 0, &m_pFillPixel);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreatePixelShader(pBlitPixel->pBytes5, pBlitPixel->uiSize5, 0, &m_pBlitPixel);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateVertexShader(pXyzrhwVertex->pBytes5, pXyzrhwVertex->uiSize5, 0, &m_pXyzrhwVertex);
    }
    if (SUCCEEDED(hr))
    {
        D3D11_INPUT_ELEMENT_DESC akElement[2];
        memset(akElement, 0, sizeof(akElement));
        akElement[0].SemanticName = kapcSemantic[D3DDECLUSAGE_POSITIONT];
        akElement[0].Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        akElement[0].AlignedByteOffset = 0;
        akElement[0].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        akElement[1].SemanticName = kapcSemantic[D3DDECLUSAGE_TEXCOORD];
        akElement[1].Format = DXGI_FORMAT_R32G32_FLOAT;
        akElement[1].AlignedByteOffset = 4 * sizeof(float);
        akElement[1].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        hr = m_pDevice->CreateInputLayout(akElement, 2, pXyzrhwVertex->pBytes5, pXyzrhwVertex->uiSize5,
                                          &m_pXyzrhwLayout);
    }
    if (SUCCEEDED(hr))
    {
        D3D11_BUFFER_DESC kDesc;
        memset(&kDesc, 0, sizeof(kDesc));
        kDesc.ByteWidth = 98 * 4 * sizeof(float);
        kDesc.Usage = D3D11_USAGE_DYNAMIC;
        kDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        kDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        hr = m_pDevice->CreateBuffer(&kDesc, 0, &m_pInternalConst);
    }
    for (int i = 0; SUCCEEDED(hr) && i < 2; ++i)
    {
        D3D11_BLEND_DESC kBlend;
        memset(&kBlend, 0, sizeof(kBlend));
        kBlend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        kBlend.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
        kBlend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        kBlend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        kBlend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        kBlend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        kBlend.RenderTarget[0].RenderTargetWriteMask = i ? D3D11_COLOR_WRITE_ENABLE_ALL : 0;
        hr = m_pDevice->CreateBlendState(&kBlend, &m_apInternalBlend[i]);
    }
    for (int i = 0; SUCCEEDED(hr) && i < 4; ++i)
    {
        D3D11_DEPTH_STENCIL_DESC kDepth;
        memset(&kDepth, 0, sizeof(kDepth));
        kDepth.DepthEnable = (i & 1) ? TRUE : FALSE;
        kDepth.DepthWriteMask = (i & 1) ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        kDepth.DepthFunc = D3D11_COMPARISON_ALWAYS;
        kDepth.StencilEnable = (i & 2) ? TRUE : FALSE;
        kDepth.StencilReadMask = 0xFF;
        kDepth.StencilWriteMask = 0xFF;
        kDepth.FrontFace.StencilFailOp = D3D11_STENCIL_OP_REPLACE;
        kDepth.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_REPLACE;
        kDepth.FrontFace.StencilPassOp = D3D11_STENCIL_OP_REPLACE;
        kDepth.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
        kDepth.BackFace = kDepth.FrontFace;
        hr = m_pDevice->CreateDepthStencilState(&kDepth, &m_apClearDepth[i]);
    }
    if (SUCCEEDED(hr))
    {
        D3D11_RASTERIZER_DESC kRaster;
        memset(&kRaster, 0, sizeof(kRaster));
        kRaster.FillMode = D3D11_FILL_SOLID;
        kRaster.CullMode = D3D11_CULL_NONE;
        kRaster.DepthClipEnable = TRUE;
        kRaster.ScissorEnable = TRUE;
        hr = m_pDevice->CreateRasterizerState(&kRaster, &m_pInternalRaster);
    }
    for (int i = 0; SUCCEEDED(hr) && i < 2; ++i)
    {
        D3D11_SAMPLER_DESC kSampler;
        memset(&kSampler, 0, sizeof(kSampler));
        kSampler.Filter = i ? D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_POINT;
        kSampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        kSampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        kSampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        kSampler.MaxAnisotropy = 1;
        kSampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        kSampler.MaxLOD = D3D11_FLOAT32_MAX;
        hr = m_pDevice->CreateSamplerState(&kSampler, &m_apBlitSampler[i]);
    }
    if (SUCCEEDED(hr))
    {
        hr = CreateEmptyViews();
    }
    return hr;
}

long RedBackendD3D11::CreateEmptyViews()
{
    static const unsigned char kaucTexel[4] = {0, 0, 0, 255};
    D3D11_SUBRESOURCE_DATA akData[6];
    for (int i = 0; i < 6; ++i)
    {
        akData[i].pSysMem = kaucTexel;
        akData[i].SysMemPitch = sizeof(kaucTexel);
        akData[i].SysMemSlicePitch = sizeof(kaucTexel);
    }
    D3D11_TEXTURE2D_DESC k2D;
    memset(&k2D, 0, sizeof(k2D));
    k2D.Width = 1;
    k2D.Height = 1;
    k2D.MipLevels = 1;
    k2D.ArraySize = 1;
    k2D.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    k2D.SampleDesc.Count = 1;
    k2D.Usage = D3D11_USAGE_IMMUTABLE;
    k2D.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D* pTexture = 0;
    HRESULT hr = m_pDevice->CreateTexture2D(&k2D, akData, &pTexture);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateShaderResourceView(pTexture, 0, &m_apEmptySrv[0]);
    }
    ReleaseCom(pTexture);
    pTexture = 0;
    if (SUCCEEDED(hr))
    {
        k2D.ArraySize = 6;
        k2D.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
        hr = m_pDevice->CreateTexture2D(&k2D, akData, &pTexture);
    }
    if (SUCCEEDED(hr))
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC kView;
        memset(&kView, 0, sizeof(kView));
        kView.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        kView.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
        kView.TextureCube.MipLevels = 1;
        hr = m_pDevice->CreateShaderResourceView(pTexture, &kView, &m_apEmptySrv[1]);
    }
    ReleaseCom(pTexture);
    ID3D11Texture3D* pVolume = 0;
    if (SUCCEEDED(hr))
    {
        D3D11_TEXTURE3D_DESC k3D;
        memset(&k3D, 0, sizeof(k3D));
        k3D.Width = 1;
        k3D.Height = 1;
        k3D.Depth = 1;
        k3D.MipLevels = 1;
        k3D.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        k3D.Usage = D3D11_USAGE_IMMUTABLE;
        k3D.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        hr = m_pDevice->CreateTexture3D(&k3D, akData, &pVolume);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateShaderResourceView(pVolume, 0, &m_apEmptySrv[2]);
    }
    ReleaseCom(pVolume);
    return hr;
}

ID3D11ShaderResourceView* RedBackendD3D11::EmptySrv(unsigned int uiStage)
{
    const RedD3D11Shader* pPixel = reinterpret_cast<RedD3D11Shader*>(m_pPixelShader);
    if (!pPixel || uiStage >= pcShaderVariant::NUM_STAGES)
    {
        return 0;
    }
    const unsigned int uiType = pcShaderVariant::StageType(pPixel->uiSamplerTypes, uiStage);
    return uiType == pcShaderVariant::TYPE_NONE ? 0 : m_apEmptySrv[uiType - pcShaderVariant::TYPE_2D];
}

ID3D11DepthStencilState* RedBackendD3D11::ClearDepthState(bool bDepth, bool bStencil)
{
    return m_apClearDepth[(bDepth ? 1 : 0) | (bStencil ? 2 : 0)];
}

void RedBackendD3D11::ReleaseDrawObjects()
{
    ReleaseCom(m_pFillVertex);
    ReleaseCom(m_pFillPixel);
    ReleaseCom(m_pBlitPixel);
    ReleaseCom(m_pXyzrhwVertex);
    ReleaseCom(m_pXyzrhwLayout);
    ReleaseCom(m_pInternalConst);
    ReleaseCom(m_pInternalRaster);
    m_pFillVertex = 0;
    m_pFillPixel = 0;
    m_pBlitPixel = 0;
    m_pXyzrhwVertex = 0;
    m_pXyzrhwLayout = 0;
    m_pInternalConst = 0;
    m_pInternalRaster = 0;
    for (int i = 0; i < 2; ++i)
    {
        ReleaseCom(m_apInternalBlend[i]);
        ReleaseCom(m_apBlitSampler[i]);
        m_apInternalBlend[i] = 0;
        m_apBlitSampler[i] = 0;
    }
    for (int i = 0; i < 4; ++i)
    {
        ReleaseCom(m_apClearDepth[i]);
        m_apClearDepth[i] = 0;
    }
    for (int i = 0; i < 3; ++i)
    {
        ReleaseCom(m_apEmptySrv[i]);
        m_apEmptySrv[i] = 0;
    }
    DropBuffer(m_pUpBuffer);
    m_pUpBuffer = 0;
    CacheRelease(m_kBlendCache);
    CacheRelease(m_kDepthCache);
    CacheRelease(m_kRasterCache);
    CacheRelease(m_kSamplerCache);
    ReleaseCom(m_pVertexConst);
    ReleaseCom(m_pPixelConst);
    ReleaseCom(m_pFill);
    ReleaseCom(m_pFanIndices);
    m_pVertexConst = 0;
    m_pPixelConst = 0;
    m_pFill = 0;
    m_pFanIndices = 0;
    m_uiFanPrims = 0;
}

ID3D11BlendState* RedBackendD3D11::BlendState()
{
    const unsigned long* pulState = m_aulRenderState;
    unsigned long long aullKey[2];
    aullKey[0] = Byte(pulState[D3DRS_ALPHABLENDENABLE], 0) | Byte(pulState[D3DRS_SRCBLEND], 8) |
                 Byte(pulState[D3DRS_DESTBLEND], 16) | Byte(pulState[D3DRS_BLENDOP], 24) |
                 Byte(pulState[D3DRS_SEPARATEALPHABLENDENABLE], 32) | Byte(pulState[D3DRS_SRCBLENDALPHA], 40) |
                 Byte(pulState[D3DRS_DESTBLENDALPHA], 48) | Byte(pulState[D3DRS_BLENDOPALPHA], 56);
    aullKey[1] = Byte(pulState[D3DRS_COLORWRITEENABLE], 0);
    ID3D11DeviceChild* pFound = CacheFind(m_kBlendCache, aullKey);
    if (pFound)
    {
        return static_cast<ID3D11BlendState*>(pFound);
    }
    unsigned long ulSource = pulState[D3DRS_SRCBLEND];
    unsigned long ulDest = pulState[D3DRS_DESTBLEND];
    BothAlpha(ulSource, ulDest);
    const bool bSeparate = pulState[D3DRS_SEPARATEALPHABLENDENABLE] != FALSE;
    unsigned long ulSourceAlpha = bSeparate ? pulState[D3DRS_SRCBLENDALPHA] : ulSource;
    unsigned long ulDestAlpha = bSeparate ? pulState[D3DRS_DESTBLENDALPHA] : ulDest;
    BothAlpha(ulSourceAlpha, ulDestAlpha);
    D3D11_BLEND_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    D3D11_RENDER_TARGET_BLEND_DESC& rTarget = kDesc.RenderTarget[0];
    rTarget.BlendEnable = pulState[D3DRS_ALPHABLENDENABLE] ? TRUE : FALSE;
    rTarget.SrcBlend = (D3D11_BLEND)ulSource;
    rTarget.DestBlend = (D3D11_BLEND)ulDest;
    rTarget.BlendOp = (D3D11_BLEND_OP)pulState[D3DRS_BLENDOP];
    rTarget.SrcBlendAlpha = AlphaFactor(ulSourceAlpha);
    rTarget.DestBlendAlpha = AlphaFactor(ulDestAlpha);
    rTarget.BlendOpAlpha = (D3D11_BLEND_OP)(bSeparate ? pulState[D3DRS_BLENDOPALPHA] : pulState[D3DRS_BLENDOP]);
    rTarget.RenderTargetWriteMask = (UINT8)(pulState[D3DRS_COLORWRITEENABLE] & 0xF);
    ID3D11BlendState* pState = 0;
    const HRESULT hr = m_pDevice->CreateBlendState(&kDesc, &pState);
    if (FAILED(hr) || !CacheAdd(m_kBlendCache, aullKey, pState))
    {
        if (WarnOnce(WARN_STATE))
        {
            LOG(LogRender, Warning, "Direct3D 11 cannot make a blend state (hr=0x%08x src=%lu dest=%lu op=%lu)",
                (unsigned int)hr, ulSource, ulDest, pulState[D3DRS_BLENDOP]);
        }
        ReleaseCom(pState);
        return 0;
    }
    return pState;
}

ID3D11DepthStencilState* RedBackendD3D11::DepthState()
{
    const unsigned long* pulState = m_aulRenderState;
    unsigned long long aullKey[2];
    aullKey[0] = Byte(pulState[D3DRS_ZENABLE], 0) | Byte(pulState[D3DRS_ZWRITEENABLE], 8) |
                 Byte(pulState[D3DRS_ZFUNC], 16) | Byte(pulState[D3DRS_STENCILENABLE], 24) |
                 Byte(pulState[D3DRS_STENCILFAIL], 32) | Byte(pulState[D3DRS_STENCILZFAIL], 40) |
                 Byte(pulState[D3DRS_STENCILPASS], 48) | Byte(pulState[D3DRS_STENCILFUNC], 56);
    aullKey[1] = Byte(pulState[D3DRS_STENCILMASK], 0) | Byte(pulState[D3DRS_STENCILWRITEMASK], 8) |
                 Byte(pulState[D3DRS_TWOSIDEDSTENCILMODE], 16) | Byte(pulState[D3DRS_CCW_STENCILFAIL], 24) |
                 Byte(pulState[D3DRS_CCW_STENCILZFAIL], 32) | Byte(pulState[D3DRS_CCW_STENCILPASS], 40) |
                 Byte(pulState[D3DRS_CCW_STENCILFUNC], 48);
    ID3D11DeviceChild* pFound = CacheFind(m_kDepthCache, aullKey);
    if (pFound)
    {
        return static_cast<ID3D11DepthStencilState*>(pFound);
    }
    D3D11_DEPTH_STENCIL_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    kDesc.DepthEnable = pulState[D3DRS_ZENABLE] != D3DZB_FALSE ? TRUE : FALSE;
    kDesc.DepthWriteMask = pulState[D3DRS_ZWRITEENABLE] ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    kDesc.DepthFunc = (D3D11_COMPARISON_FUNC)pulState[D3DRS_ZFUNC];
    kDesc.StencilEnable = pulState[D3DRS_STENCILENABLE] ? TRUE : FALSE;
    kDesc.StencilReadMask = (UINT8)(pulState[D3DRS_STENCILMASK] & 0xFF);
    kDesc.StencilWriteMask = (UINT8)(pulState[D3DRS_STENCILWRITEMASK] & 0xFF);
    kDesc.FrontFace.StencilFailOp = (D3D11_STENCIL_OP)pulState[D3DRS_STENCILFAIL];
    kDesc.FrontFace.StencilDepthFailOp = (D3D11_STENCIL_OP)pulState[D3DRS_STENCILZFAIL];
    kDesc.FrontFace.StencilPassOp = (D3D11_STENCIL_OP)pulState[D3DRS_STENCILPASS];
    kDesc.FrontFace.StencilFunc = (D3D11_COMPARISON_FUNC)pulState[D3DRS_STENCILFUNC];
    kDesc.BackFace = kDesc.FrontFace;
    if (pulState[D3DRS_TWOSIDEDSTENCILMODE])
    {
        kDesc.BackFace.StencilFailOp = (D3D11_STENCIL_OP)pulState[D3DRS_CCW_STENCILFAIL];
        kDesc.BackFace.StencilDepthFailOp = (D3D11_STENCIL_OP)pulState[D3DRS_CCW_STENCILZFAIL];
        kDesc.BackFace.StencilPassOp = (D3D11_STENCIL_OP)pulState[D3DRS_CCW_STENCILPASS];
        kDesc.BackFace.StencilFunc = (D3D11_COMPARISON_FUNC)pulState[D3DRS_CCW_STENCILFUNC];
    }
    ID3D11DepthStencilState* pState = 0;
    const HRESULT hr = m_pDevice->CreateDepthStencilState(&kDesc, &pState);
    if (FAILED(hr) || !CacheAdd(m_kDepthCache, aullKey, pState))
    {
        if (WarnOnce(WARN_STATE))
        {
            LOG(LogRender, Warning, "Direct3D 11 cannot make a depth-stencil state (hr=0x%08x zfunc=%lu)",
                (unsigned int)hr, pulState[D3DRS_ZFUNC]);
        }
        ReleaseCom(pState);
        return 0;
    }
    return pState;
}

ID3D11RasterizerState* RedBackendD3D11::RasterState()
{
    const unsigned long* pulState = m_aulRenderState;
    unsigned long long aullKey[2];
    aullKey[0] = Byte(pulState[D3DRS_CULLMODE], 0) | Byte(pulState[D3DRS_FILLMODE], 8);
    aullKey[1] = 0;
    ID3D11DeviceChild* pFound = CacheFind(m_kRasterCache, aullKey);
    if (pFound)
    {
        return static_cast<ID3D11RasterizerState*>(pFound);
    }
    D3D11_RASTERIZER_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    kDesc.FillMode = pulState[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
    switch (pulState[D3DRS_CULLMODE])
    {
    case D3DCULL_CW:
        kDesc.CullMode = D3D11_CULL_FRONT;
        break;
    case D3DCULL_CCW:
        kDesc.CullMode = D3D11_CULL_BACK;
        break;
    default:
        kDesc.CullMode = D3D11_CULL_NONE;
        break;
    }
    kDesc.FrontCounterClockwise = FALSE;
    kDesc.DepthClipEnable = TRUE;
    kDesc.ScissorEnable = FALSE;
    kDesc.MultisampleEnable = FALSE;
    kDesc.AntialiasedLineEnable = FALSE;
    ID3D11RasterizerState* pState = 0;
    const HRESULT hr = m_pDevice->CreateRasterizerState(&kDesc, &pState);
    if (FAILED(hr) || !CacheAdd(m_kRasterCache, aullKey, pState))
    {
        if (WarnOnce(WARN_STATE))
        {
            LOG(LogRender, Warning, "Direct3D 11 cannot make a rasterizer state (hr=0x%08x)", (unsigned int)hr);
        }
        ReleaseCom(pState);
        return 0;
    }
    return pState;
}

ID3D11SamplerState* RedBackendD3D11::SamplerState(unsigned int uiStage)
{
    const unsigned long* pulState = m_aulSamplerState[uiStage];
    unsigned long long aullKey[2];
    aullKey[0] = Byte(pulState[D3DSAMP_ADDRESSU], 0) | Byte(pulState[D3DSAMP_ADDRESSV], 8) |
                 Byte(pulState[D3DSAMP_ADDRESSW], 16) | Byte(pulState[D3DSAMP_MAGFILTER], 24) |
                 Byte(pulState[D3DSAMP_MINFILTER], 32) | Byte(pulState[D3DSAMP_MIPFILTER], 40) |
                 Byte(pulState[D3DSAMP_MAXANISOTROPY], 48) | Byte(pulState[D3DSAMP_MAXMIPLEVEL], 56);
    aullKey[1] = (unsigned long long)pulState[D3DSAMP_BORDERCOLOR] |
                 ((unsigned long long)pulState[D3DSAMP_MIPMAPLODBIAS] << 32);
    ID3D11DeviceChild* pFound = CacheFind(m_kSamplerCache, aullKey);
    if (pFound)
    {
        return static_cast<ID3D11SamplerState*>(pFound);
    }
    D3D11_SAMPLER_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    const unsigned long ulMin = pulState[D3DSAMP_MINFILTER];
    const unsigned long ulMag = pulState[D3DSAMP_MAGFILTER];
    const unsigned long ulMip = pulState[D3DSAMP_MIPFILTER];
    unsigned long ulAnisotropy = pulState[D3DSAMP_MAXANISOTROPY];
    ulAnisotropy = ulAnisotropy < 1 ? 1 : (ulAnisotropy > D3D11_REQ_MAXANISOTROPY ? D3D11_REQ_MAXANISOTROPY : ulAnisotropy);
    if (ulMin == D3DTEXF_ANISOTROPIC || ulMag == D3DTEXF_ANISOTROPIC)
    {
        kDesc.Filter = D3D11_FILTER_ANISOTROPIC;
    }
    else
    {
        kDesc.Filter = D3D11_ENCODE_BASIC_FILTER(FilterType(ulMin), FilterType(ulMag), FilterType(ulMip),
                                                 D3D11_FILTER_REDUCTION_TYPE_STANDARD);
    }
    kDesc.MaxAnisotropy = ulAnisotropy;
    const unsigned long aulAddress[3] = {pulState[D3DSAMP_ADDRESSU], pulState[D3DSAMP_ADDRESSV],
                                         pulState[D3DSAMP_ADDRESSW]};
    D3D11_TEXTURE_ADDRESS_MODE aeAddress[3];
    for (int i = 0; i < 3; ++i)
    {
        aeAddress[i] = aulAddress[i] >= D3DTADDRESS_WRAP && aulAddress[i] <= D3DTADDRESS_MIRRORONCE
                           ? (D3D11_TEXTURE_ADDRESS_MODE)aulAddress[i]
                           : D3D11_TEXTURE_ADDRESS_WRAP;
    }
    kDesc.AddressU = aeAddress[0];
    kDesc.AddressV = aeAddress[1];
    kDesc.AddressW = aeAddress[2];
    float fBias;
    memcpy(&fBias, &pulState[D3DSAMP_MIPMAPLODBIAS], sizeof(fBias));
    kDesc.MipLODBias = fBias;
    kDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    ColorToFloats(pulState[D3DSAMP_BORDERCOLOR], kDesc.BorderColor);
    kDesc.MinLOD = (float)pulState[D3DSAMP_MAXMIPLEVEL];
    kDesc.MaxLOD = ulMip == D3DTEXF_NONE ? kDesc.MinLOD : D3D11_FLOAT32_MAX;
    ID3D11SamplerState* pState = 0;
    const HRESULT hr = m_pDevice->CreateSamplerState(&kDesc, &pState);
    if (FAILED(hr) || !CacheAdd(m_kSamplerCache, aullKey, pState))
    {
        if (WarnOnce(WARN_STATE))
        {
            LOG(LogRender, Warning, "Direct3D 11 cannot make a sampler state (hr=0x%08x stage %u)", (unsigned int)hr,
                uiStage);
        }
        ReleaseCom(pState);
        return 0;
    }
    return pState;
}

ID3D11InputLayout* RedBackendD3D11::InputLayout(RedD3D11Decl* pDecl, const RedD3D11Shader* pShader)
{
    const pcShaderPrograms::ProgramT* pRow = pShader->pRow;
    const void* pProgram = pRow->pBytes5;
    unsigned int uiSize = pRow->uiSize5;
    if (pDecl->bIntVariant)
    {
        pProgram = pRow->pBytes5i;
        uiSize = pRow->uiSize5i;
    }
    else if (pDecl->bIntTexCoord)
    {
        pProgram = pRow->pBytes5t;
        uiSize = pRow->uiSize5t;
    }
    for (unsigned int i = 0; i < pDecl->uiLayouts; ++i)
    {
        if (pDecl->pLayouts[i].pProgram == pProgram)
        {
            return pDecl->pLayouts[i].pLayout;
        }
    }
    if (pDecl->uiLayouts == pDecl->uiLayoutCapacity)
    {
        const unsigned int uiCapacity = pDecl->uiLayoutCapacity ? pDecl->uiLayoutCapacity * 2 : 4;
        RedD3D11Layout* pLayouts = (RedD3D11Layout*)realloc(pDecl->pLayouts, uiCapacity * sizeof(RedD3D11Layout));
        if (!pLayouts)
        {
            return 0;
        }
        pDecl->pLayouts = pLayouts;
        pDecl->uiLayoutCapacity = uiCapacity;
    }
    D3D11_INPUT_ELEMENT_DESC akElement[64 + sizeof(kaucFill) / sizeof(kaucFill[0])];
    unsigned int uiCount = 0;
    bool bValid = true;
    for (unsigned int i = 0; i < pDecl->uiElements; ++i)
    {
        const RedGpuVertexElement& rElement = pDecl->akElement[i];
        if (rElement.Usage > MAXD3DDECLUSAGE || rElement.Stream >= kuiFillSlot)
        {
            bValid = false;
            break;
        }
        D3D11_INPUT_ELEMENT_DESC& rOut = akElement[uiCount++];
        rOut.SemanticName = kapcSemantic[rElement.Usage];
        rOut.SemanticIndex = rElement.UsageIndex;
        rOut.Format = (DXGI_FORMAT)pDecl->aiFormat[i];
        rOut.InputSlot = rElement.Stream;
        rOut.AlignedByteOffset = rElement.Offset;
        rOut.InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        rOut.InstanceDataStepRate = 0;
    }
    for (unsigned int f = 0; bValid && f < sizeof(kaucFill) / sizeof(kaucFill[0]); ++f)
    {
        bool bPresent = false;
        for (unsigned int i = 0; i < pDecl->uiElements && !bPresent; ++i)
        {
            bPresent = pDecl->akElement[i].Usage == kaucFill[f][0] && pDecl->akElement[i].UsageIndex == kaucFill[f][1];
        }
        if (bPresent)
        {
            continue;
        }
        const bool bIntegerFill = (pDecl->bIntVariant && kaucFill[f][0] == D3DDECLUSAGE_POSITION) ||
                                  (pDecl->bIntTexCoord && kaucFill[f][0] == D3DDECLUSAGE_TEXCOORD);
        D3D11_INPUT_ELEMENT_DESC& rOut = akElement[uiCount++];
        rOut.SemanticName = kapcSemantic[kaucFill[f][0]];
        rOut.SemanticIndex = kaucFill[f][1];
        rOut.Format = bIntegerFill ? DXGI_FORMAT_R8G8B8A8_SINT : DXGI_FORMAT_R8G8B8A8_UNORM;
        rOut.InputSlot = kuiFillSlot;
        rOut.AlignedByteOffset = bIntegerFill ? 4 : 0;
        rOut.InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA;
        rOut.InstanceDataStepRate = 1;
    }
    ID3D11InputLayout* pLayout = 0;
    HRESULT hr = E_INVALIDARG;
    if (bValid && pProgram)
    {
        hr = m_pDevice->CreateInputLayout(akElement, uiCount, pProgram, uiSize, &pLayout);
    }
    if (FAILED(hr))
    {
        pLayout = 0;
        LOG(LogRender, Warning, "Direct3D 11 cannot make an input layout for %s%s (hr=0x%08x, %u elements)",
            pRow->pcName ? pRow->pcName : "?",
            pDecl->bIntVariant ? " (integer inputs)" : pDecl->bIntTexCoord ? " (integer texcoords)" : "",
            (unsigned int)hr, pDecl->uiElements);
    }
    pDecl->pLayouts[pDecl->uiLayouts].pProgram = pProgram;
    pDecl->pLayouts[pDecl->uiLayouts].pLayout = pLayout;
    ++pDecl->uiLayouts;
    return pLayout;
}

void RedBackendD3D11::FlushTargets()
{
    RedD3D11Surface* pTarget = Surf(m_pRenderTarget);
    RedD3D11Surface* pDepth = Surf(m_pDepthStencil);
    ID3D11RenderTargetView* pRtv = pTarget ? pTarget->pRtv : 0;
    ID3D11DepthStencilView* pDsv = pDepth ? pDepth->pDsv : 0;
    if (pRtv && pDsv &&
        (pTarget->kDesc.Width != pDepth->kDesc.Width || pTarget->kDesc.Height != pDepth->kDesc.Height ||
         pTarget->kDesc.MultiSampleType != pDepth->kDesc.MultiSampleType ||
         pTarget->kDesc.MultiSampleQuality != pDepth->kDesc.MultiSampleQuality))
    {
        if (WarnOnce(WARN_TARGETSIZE))
        {
            LOG(LogRender, Warning,
                "Direct3D 11 draws to a %ux%u x%u target without its %ux%u x%u depth surface",
                pTarget->kDesc.Width, pTarget->kDesc.Height, (unsigned int)pTarget->kDesc.MultiSampleType,
                pDepth->kDesc.Width, pDepth->kDesc.Height, (unsigned int)pDepth->kDesc.MultiSampleType);
        }
        pDsv = 0;
    }
    if (pRtv == m_pBoundRtv && pDsv == m_pBoundDsv)
    {
        return;
    }
    ID3D11ShaderResourceView* pTargetSrv = pTarget && pTarget->pOwner ? pTarget->pOwner->pSrv : 0;
    for (unsigned int i = 0; pTargetSrv && i < 16; ++i)
    {
        if (m_apBoundSrv[i] == pTargetSrv)
        {
            ID3D11ShaderResourceView* pNone = 0;
            m_pContext->PSSetShaderResources(i, 1, &pNone);
            m_apBoundSrv[i] = 0;
        }
    }
    m_pContext->OMSetRenderTargets(1, &pRtv, pDsv);
    m_pBoundRtv = pRtv;
    m_pBoundDsv = pDsv;
    m_uiTextureDirty = 0xFFFFu;
}

bool RedBackendD3D11::Flush(unsigned long ulType)
{
    RedD3D11Shader* pVertex = reinterpret_cast<RedD3D11Shader*>(m_pVertexShader);
    RedD3D11Decl* pDecl = Decl(m_pDecl);
    const bool bXyzrhw = !pVertex && !pDecl && m_ulFVF == (D3DFVF_XYZRHW | D3DFVF_TEX1);
    if (!bXyzrhw && (!pVertex || !pVertex->pVertex || !pDecl))
    {
        if (WarnOnce(WARN_NOVERTEX))
        {
            LOG(LogRender, Warning, "Direct3D 11 draw without a vertex program or declaration skipped");
        }
        return false;
    }
    if (m_uiDirty & DIRTY_TARGETS)
    {
        FlushTargets();
        m_uiDirty &= ~DIRTY_TARGETS;
    }
    if (bXyzrhw && (m_uiDirty & DIRTY_VERTEX))
    {
        m_pContext->VSSetShader(m_pXyzrhwVertex, 0, 0);
        m_pContext->IASetInputLayout(m_pXyzrhwLayout);
        m_uiDirty &= ~DIRTY_VERTEX;
    }
    if (m_uiDirty & DIRTY_VERTEX)
    {
        ID3D11VertexShader* pObject = pVertex->pVertex;
        if (pDecl->bIntVariant)
        {
            pObject = pVertex->pVertexInt;
        }
        else if (pDecl->bIntTexCoord)
        {
            pObject = pVertex->pVertexIntTex;
        }
        ID3D11InputLayout* pLayout = pObject ? InputLayout(pDecl, pVertex) : 0;
        if (!pLayout)
        {
            if (!pObject && pDecl->bIntVariant && FirstRefusedShader(&pVertex->pRow->pBytes5i))
            {
                LOG(LogRender, Warning, "Direct3D 11 vertex program %s has no integer-input variant",
                    pVertex->pRow->pcName ? pVertex->pRow->pcName : "?");
            }
            else if (!pObject && pDecl->bIntTexCoord && !pDecl->bIntVariant &&
                     FirstRefusedShader(&pVertex->pRow->pBytes5t))
            {
                LOG(LogRender, Warning,
                    "Direct3D 11 vertex program %s has no variant for float positions with SHORT texcoords",
                    pVertex->pRow->pcName ? pVertex->pRow->pcName : "?");
            }
            return false;
        }
        m_pContext->VSSetShader(pObject, 0, 0);
        m_pContext->IASetInputLayout(pLayout);
        m_uiDirty &= ~DIRTY_VERTEX;
    }
    if (m_uiDirty & DIRTY_PIXEL)
    {
        RedD3D11Shader* pPixel = reinterpret_cast<RedD3D11Shader*>(m_pPixelShader);
        m_pContext->PSSetShader(pPixel ? pPixel->pPixel : 0, 0, 0);
        m_uiDirty &= ~DIRTY_PIXEL;
        m_uiTextureDirty |= (1u << pcShaderVariant::NUM_STAGES) - 1;
    }
    if (!m_pPixelShader && (m_aulRenderState[D3DRS_COLORWRITEENABLE] & 0xF) && WarnOnce(WARN_NOPIXEL))
    {
        LOG(LogRender, Warning, "Direct3D 11 draw without a pixel program writes no colour");
    }
    if (m_uiDirty & DIRTY_BLEND)
    {
        ID3D11BlendState* pState = BlendState();
        if (!pState)
        {
            return false;
        }
        float afFactor[4];
        ColorToFloats(m_aulRenderState[D3DRS_BLENDFACTOR], afFactor);
        m_pContext->OMSetBlendState(pState, afFactor, 0xFFFFFFFFu);
        m_uiDirty &= ~DIRTY_BLEND;
    }
    if (m_uiDirty & DIRTY_DEPTH)
    {
        ID3D11DepthStencilState* pState = DepthState();
        if (!pState)
        {
            return false;
        }
        m_pContext->OMSetDepthStencilState(pState, m_aulRenderState[D3DRS_STENCILREF] & 0xFF);
        m_uiDirty &= ~DIRTY_DEPTH;
    }
    if (m_uiDirty & DIRTY_RASTER)
    {
        ID3D11RasterizerState* pState = RasterState();
        if (!pState)
        {
            return false;
        }
        m_pContext->RSSetState(pState);
        m_uiDirty &= ~DIRTY_RASTER;
    }
    for (unsigned int i = 0; m_uiSamplerDirty && i < 16; ++i)
    {
        if (m_uiSamplerDirty & (1u << i))
        {
            ID3D11SamplerState* pState = SamplerState(i);
            if (!pState)
            {
                return false;
            }
            m_pContext->PSSetSamplers(i, 1, &pState);
            m_uiSamplerDirty &= ~(1u << i);
        }
    }
    RedD3D11Surface* pTarget = Surf(m_pRenderTarget);
    const RedD3D11Texture* pTargetOwner = pTarget ? pTarget->pOwner : 0;
    for (unsigned int i = 0; m_uiTextureDirty && i < 16; ++i)
    {
        if (m_uiTextureDirty & (1u << i))
        {
            const RedD3D11Texture* pTexture = Tex(m_apTexture[i]);
            ID3D11ShaderResourceView* pSrv = pTexture && pTexture != pTargetOwner ? pTexture->pSrv : 0;
            if (!pSrv)
            {
                pSrv = EmptySrv(i);
            }
            if (pSrv != m_apBoundSrv[i])
            {
                m_pContext->PSSetShaderResources(i, 1, &pSrv);
                m_apBoundSrv[i] = pSrv;
            }
        }
    }
    m_uiTextureDirty = 0;
    ID3D11Buffer* apConstants[2] = {m_pVertexConst, m_pPixelConst};
    const float(*apfShadow[2])[4] = {m_afVertexConst, m_afPixelConst};
    const unsigned int auiBit[2] = {DIRTY_VSCONST, DIRTY_PSCONST};
    for (int i = 0; i < 2; ++i)
    {
        if (m_uiDirty & auiBit[i])
        {
            void* pData = MapConstants(apConstants[i]);
            if (!pData)
            {
                return false;
            }
            memcpy(pData, apfShadow[i], sizeof(m_afVertexConst));
            m_pContext->Unmap(apConstants[i], 0);
            m_uiDirty &= ~auiBit[i];
        }
    }
    if (m_uiDirty & DIRTY_CBUFFERS)
    {
        m_pContext->VSSetConstantBuffers(0, 1, &m_pVertexConst);
        m_pContext->PSSetConstantBuffers(0, 1, &m_pPixelConst);
        m_uiDirty &= ~DIRTY_CBUFFERS;
    }
    if (bXyzrhw)
    {
        float* pfViewport = (float*)MapConstants(m_pInternalConst);
        if (!pfViewport)
        {
            return false;
        }
        pfViewport[0] = (float)m_kViewport.X;
        pfViewport[1] = (float)m_kViewport.Y;
        pfViewport[2] = (float)m_kViewport.Width;
        pfViewport[3] = (float)m_kViewport.Height;
        m_pContext->Unmap(m_pInternalConst, 0);
        m_pContext->VSSetConstantBuffers(0, 1, &m_pInternalConst);
        m_uiDirty |= DIRTY_CBUFFERS;
    }
    if (m_uiDirty & DIRTY_STREAMS)
    {
        ID3D11Buffer* apBuffer[16];
        UINT auiStride[16];
        UINT auiOffset[16];
        for (unsigned int i = 0; i < kuiFillSlot; ++i)
        {
            const RedD3D11Buffer* pBuffer = Buf(m_akStream[i].pBuffer);
            apBuffer[i] = pBuffer ? pBuffer->pBuffer : 0;
            auiStride[i] = pBuffer ? m_akStream[i].uiStride : 0;
            auiOffset[i] = pBuffer ? m_akStream[i].uiOffset : 0;
        }
        if (m_akStream[kuiFillSlot].pBuffer && WarnOnce(WARN_STREAM))
        {
            LOG(LogRender, Warning, "Direct3D 11 keeps vertex stream 15 for missing elements; stream 15 not bound");
        }
        apBuffer[kuiFillSlot] = m_pFill;
        auiStride[kuiFillSlot] = sizeof(kaucFillData);
        auiOffset[kuiFillSlot] = 0;
        m_pContext->IASetVertexBuffers(0, 16, apBuffer, auiStride, auiOffset);
        m_uiDirty &= ~DIRTY_STREAMS;
    }
    if (m_uiDirty & DIRTY_INDICES)
    {
        const RedD3D11Buffer* pIndices = Buf(m_pIndices);
        m_pContext->IASetIndexBuffer(pIndices ? pIndices->pBuffer : 0, DXGI_FORMAT_R16_UINT, 0);
        m_uiDirty &= ~DIRTY_INDICES;
    }
    if ((int)ulType != m_iTopology)
    {
        m_pContext->IASetPrimitiveTopology((D3D11_PRIMITIVE_TOPOLOGY)ulType);
        m_iTopology = (int)ulType;
    }
    return true;
}

long RedBackendD3D11::DrawFan(unsigned int uiStart, unsigned int uiPrims)
{
    if (uiPrims >= 0xFFFFu)
    {
        if (WarnOnce(WARN_FAN))
        {
            LOG(LogRender, Warning, "Direct3D 11 cannot draw a triangle fan of %u triangles with 16-bit indices",
                uiPrims);
        }
        return RED_ERR_INVALIDCALL;
    }
    if (uiPrims > m_uiFanPrims)
    {
        unsigned short* pusIndices = (unsigned short*)malloc(uiPrims * 3 * sizeof(unsigned short));
        if (!pusIndices)
        {
            return RED_E_OUTOFMEMORY;
        }
        for (unsigned int i = 0; i < uiPrims; ++i)
        {
            pusIndices[i * 3] = 0;
            pusIndices[i * 3 + 1] = (unsigned short)(i + 1);
            pusIndices[i * 3 + 2] = (unsigned short)(i + 2);
        }
        D3D11_BUFFER_DESC kDesc;
        memset(&kDesc, 0, sizeof(kDesc));
        kDesc.ByteWidth = uiPrims * 3 * sizeof(unsigned short);
        kDesc.Usage = D3D11_USAGE_IMMUTABLE;
        kDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA kData;
        memset(&kData, 0, sizeof(kData));
        kData.pSysMem = pusIndices;
        ID3D11Buffer* pBuffer = 0;
        const HRESULT hr = m_pDevice->CreateBuffer(&kDesc, &kData, &pBuffer);
        free(pusIndices);
        if (FAILED(hr))
        {
            return hr;
        }
        ReleaseCom(m_pFanIndices);
        m_pFanIndices = pBuffer;
        m_uiFanPrims = uiPrims;
    }
    if (Flush(RED_PT_TRIANGLELIST))
    {
        m_pContext->IASetIndexBuffer(m_pFanIndices, DXGI_FORMAT_R16_UINT, 0);
        m_pContext->DrawIndexed(uiPrims * 3, 0, (INT)uiStart);
        m_uiDirty |= DIRTY_INDICES;
    }
    return RED_OK;
}

long RedBackendD3D11::DrawPrimitive(unsigned long ulType, unsigned int uiStart, unsigned int uiCount)
{
    if (!m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (uiCount == 0)
    {
        return RED_OK;
    }
    if (ulType == RED_PT_TRIANGLEFAN)
    {
        return DrawFan(uiStart, uiCount);
    }
    const unsigned int uiVertices = VertexCount(ulType, uiCount);
    if (!uiVertices)
    {
        if (WarnOnce(WARN_TYPE))
        {
            LOG(LogRender, Warning, "Direct3D 11 cannot draw primitive type %lu", ulType);
        }
        return RED_ERR_INVALIDCALL;
    }
    if (Flush(ulType))
    {
        m_pContext->Draw(uiVertices, uiStart);
    }
    return RED_OK;
}

long RedBackendD3D11::DrawIndexedPrimitive(unsigned long ulType, int iBaseVertex, unsigned int,
                                           unsigned int, unsigned int uiStartIndex, unsigned int uiPrimCount)
{
    if (!m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (uiPrimCount == 0)
    {
        return RED_OK;
    }
    if (ulType == RED_PT_TRIANGLEFAN)
    {
        if (WarnOnce(WARN_FAN))
        {
            LOG(LogRender, Warning, "Direct3D 11 does not draw indexed triangle fans");
        }
        return RED_ERR_INVALIDCALL;
    }
    const unsigned int uiIndices = VertexCount(ulType, uiPrimCount);
    if (!uiIndices)
    {
        if (WarnOnce(WARN_TYPE))
        {
            LOG(LogRender, Warning, "Direct3D 11 cannot draw indexed primitive type %lu", ulType);
        }
        return RED_ERR_INVALIDCALL;
    }
    if (Flush(ulType))
    {
        m_pContext->DrawIndexed(uiIndices, uiStartIndex, iBaseVertex);
    }
    return RED_OK;
}

long RedBackendD3D11::Clear(unsigned long ulFlags, unsigned long ulColor, float fZ, unsigned long ulStencil)
{
    if (!m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    bool bQuadColor = false;
    RedD3D11Surface* pTarget = Surf(m_pRenderTarget);
    if ((ulFlags & RED_CLEAR_TARGET) && pTarget && pTarget->pRtv)
    {
        if (ViewportCovers(m_kViewport, pTarget->kDesc))
        {
            float afColor[4];
            ColorToFloats(ulColor, afColor);
            m_pContext->ClearRenderTargetView(pTarget->pRtv, afColor);
        }
        else
        {
            bQuadColor = true;
        }
    }
    bool bQuadDepth = false;
    bool bQuadStencil = false;
    RedD3D11Surface* pDepth = Surf(m_pDepthStencil);
    if (pDepth && pDepth->pDsv)
    {
        const bool bDepth = (ulFlags & RED_CLEAR_ZBUFFER) != 0;
        const bool bStencil = (ulFlags & RED_CLEAR_STENCIL) && pDepth->kDesc.Format == RED_FMT_D24S8;
        if (ViewportCovers(m_kViewport, pDepth->kDesc))
        {
            const UINT uiClear = (bDepth ? D3D11_CLEAR_DEPTH : 0) | (bStencil ? D3D11_CLEAR_STENCIL : 0);
            if (uiClear)
            {
                m_pContext->ClearDepthStencilView(pDepth->pDsv, uiClear, fZ, (UINT8)(ulStencil & 0xFF));
            }
        }
        else
        {
            bQuadDepth = bDepth;
            bQuadStencil = bStencil;
        }
    }
    if (!bQuadColor && !bQuadDepth && !bQuadStencil)
    {
        return RED_OK;
    }
    if (!WriteInternalConstants(ulColor, fZ))
    {
        return RED_E_FAIL;
    }
    D3D11_VIEWPORT kViewport;
    kViewport.TopLeftX = (float)m_kViewport.X;
    kViewport.TopLeftY = (float)m_kViewport.Y;
    kViewport.Width = (float)m_kViewport.Width;
    kViewport.Height = (float)m_kViewport.Height;
    kViewport.MinDepth = 0.0f;
    kViewport.MaxDepth = 1.0f;
    RedGpuRect kScissor;
    kScissor.left = (long)m_kViewport.X;
    kScissor.top = (long)m_kViewport.Y;
    kScissor.right = (long)(m_kViewport.X + m_kViewport.Width);
    kScissor.bottom = (long)(m_kViewport.Y + m_kViewport.Height);
    ID3D11DepthStencilView* pDsv = bQuadDepth || bQuadStencil ? pDepth->pDsv : 0;
    const bool bTogether = bQuadColor && pDsv && pTarget->kDesc.Width == pDepth->kDesc.Width &&
                           pTarget->kDesc.Height == pDepth->kDesc.Height &&
                           pTarget->kDesc.MultiSampleType == pDepth->kDesc.MultiSampleType &&
                           pTarget->kDesc.MultiSampleQuality == pDepth->kDesc.MultiSampleQuality;
    if (bQuadColor)
    {
        BindInternalTargets(pTarget, bTogether ? pDsv : 0);
        DrawInternal(m_pFillPixel, m_apInternalBlend[1],
                     ClearDepthState(bTogether && bQuadDepth, bTogether && bQuadStencil), (UINT)(ulStencil & 0xFF),
                     kViewport, kScissor);
    }
    if (pDsv && !bTogether)
    {
        BindInternalTargets(0, pDsv);
        DrawInternal(0, m_apInternalBlend[0], ClearDepthState(bQuadDepth, bQuadStencil),
                     (UINT)(ulStencil & 0xFF), kViewport, kScissor);
    }
    return RED_OK;
}

unsigned long RedBackendD3D11::AddRef(RedGpuBaseTexture* pTexture)
{
    return HoldTexture(Tex(pTexture));
}

unsigned long RedBackendD3D11::Release(RedGpuSurface* pSurface)
{
    return DropSurfaceRef(Surf(pSurface));
}

long RedBackendD3D11::NewTexture(RedResourceType eType, unsigned int uiWidth, unsigned int uiHeight,
                                 unsigned int uiDepth, unsigned int uiLevels, unsigned long ulUsage,
                                 RedFormat eFormat, RedPool ePool, RedD3D11Texture** ppTexture)
{
    *ppTexture = 0;
    if (!m_pDevice || uiWidth == 0 || uiHeight == 0 || uiDepth == 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    const bool bTarget = (ulUsage & RED_USAGE_RENDERTARGET) != 0;
    const bool bStaging = ePool == RED_POOL_SYSTEMMEM || ePool == RED_POOL_SCRATCH;
    if ((ulUsage & RED_USAGE_DEPTHSTENCIL) || (bStaging && (bTarget || eType != RED_RTYPE_TEXTURE)))
    {
        return RED_ERR_INVALIDCALL;
    }
    unsigned int uiNeed = kuiTextureNeed;
    if (eType == RED_RTYPE_VOLUMETEXTURE)
    {
        uiNeed |= D3D11_FORMAT_SUPPORT_TEXTURE3D;
    }
    if (bTarget)
    {
        uiNeed |= D3D11_FORMAT_SUPPORT_RENDER_TARGET;
    }
    int iDxgi = 0;
    bool bConvert = false;
    if (!MapFormat(eFormat, uiNeed, iDxgi, bConvert) || (bStaging && bConvert))
    {
        return RED_ERR_NOTAVAILABLE;
    }
    unsigned int uiLargest = uiWidth > uiHeight ? uiWidth : uiHeight;
    if (uiDepth > uiLargest)
    {
        uiLargest = uiDepth;
    }
    const unsigned int uiChain = FullChain(uiLargest);
    if (uiLevels == 0 || uiLevels > uiChain)
    {
        uiLevels = uiChain;
    }
    const unsigned int uiFaces = eType == RED_RTYPE_CUBETEXTURE ? 6 : 1;
    const unsigned int uiSubresources = uiLevels * uiFaces;

    RedD3D11Texture* pTexture = (RedD3D11Texture*)calloc(1, sizeof(RedD3D11Texture));
    if (!pTexture)
    {
        return RED_E_OUTOFMEMORY;
    }
    pTexture->iRefCount = 1;
    pTexture->eType = eType;
    pTexture->eFormat = eFormat;
    pTexture->ulUsage = ulUsage;
    pTexture->ePool = ePool;
    pTexture->uiWidth = uiWidth;
    pTexture->uiHeight = eType == RED_RTYPE_CUBETEXTURE ? uiWidth : uiHeight;
    pTexture->uiDepth = uiDepth;
    pTexture->uiLevels = uiLevels;
    pTexture->uiFaces = uiFaces;
    pTexture->iDxgiFormat = iDxgi;
    pTexture->bConvert = bConvert;
    pTexture->bStaging = bStaging;
    pTexture->ppLock = (void**)calloc(uiSubresources, sizeof(void*));
    pTexture->pucLevelState = (unsigned char*)calloc(uiSubresources, 1);
    pTexture->ppSurface = (RedD3D11Surface**)calloc(uiSubresources, sizeof(RedD3D11Surface*));
    if (!pTexture->ppLock || !pTexture->pucLevelState || !pTexture->ppSurface)
    {
        FreeTexture(pTexture);
        return RED_E_OUTOFMEMORY;
    }

    UINT uiBind = bStaging ? 0 : D3D11_BIND_SHADER_RESOURCE;
    if (bTarget)
    {
        uiBind |= D3D11_BIND_RENDER_TARGET;
    }
    HRESULT hr;
    if (eType == RED_RTYPE_VOLUMETEXTURE)
    {
        D3D11_TEXTURE3D_DESC kDesc;
        memset(&kDesc, 0, sizeof(kDesc));
        kDesc.Width = uiWidth;
        kDesc.Height = uiHeight;
        kDesc.Depth = uiDepth;
        kDesc.MipLevels = uiLevels;
        kDesc.Format = (DXGI_FORMAT)iDxgi;
        kDesc.Usage = D3D11_USAGE_DEFAULT;
        kDesc.BindFlags = uiBind;
        ID3D11Texture3D* pVolume = 0;
        hr = m_pDevice->CreateTexture3D(&kDesc, 0, &pVolume);
        pTexture->pResource = pVolume;
    }
    else
    {
        D3D11_TEXTURE2D_DESC kDesc;
        memset(&kDesc, 0, sizeof(kDesc));
        kDesc.Width = uiWidth;
        kDesc.Height = pTexture->uiHeight;
        kDesc.MipLevels = uiLevels;
        kDesc.ArraySize = uiFaces;
        kDesc.Format = (DXGI_FORMAT)iDxgi;
        kDesc.SampleDesc.Count = 1;
        kDesc.Usage = bStaging ? D3D11_USAGE_STAGING : D3D11_USAGE_DEFAULT;
        kDesc.BindFlags = uiBind;
        kDesc.CPUAccessFlags = bStaging ? D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE : 0;
        kDesc.MiscFlags = eType == RED_RTYPE_CUBETEXTURE ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
        ID3D11Texture2D* pFlat = 0;
        hr = m_pDevice->CreateTexture2D(&kDesc, 0, &pFlat);
        pTexture->pResource = pFlat;
    }
    if (SUCCEEDED(hr) && !bStaging)
    {
        if (eType == RED_RTYPE_CUBETEXTURE)
        {
            D3D11_SHADER_RESOURCE_VIEW_DESC kView;
            memset(&kView, 0, sizeof(kView));
            kView.Format = (DXGI_FORMAT)iDxgi;
            kView.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
            kView.TextureCube.MostDetailedMip = 0;
            kView.TextureCube.MipLevels = uiLevels;
            hr = m_pDevice->CreateShaderResourceView(pTexture->pResource, &kView, &pTexture->pSrv);
        }
        else
        {
            hr = m_pDevice->CreateShaderResourceView(pTexture->pResource, 0, &pTexture->pSrv);
        }
    }
    if (FAILED(hr))
    {
        FreeTexture(pTexture);
        return hr;
    }
    *ppTexture = pTexture;
    return RED_OK;
}

long RedBackendD3D11::CreateTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiLevels,
                                    unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                                    RedGpuTexture** ppTexture)
{
    if (!ppTexture)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Texture* pTexture = 0;
    const long lStatus =
        NewTexture(RED_RTYPE_TEXTURE, uiWidth, uiHeight, 1, uiLevels, ulUsage, eFormat, ePool, &pTexture);
    *ppTexture = reinterpret_cast<RedGpuTexture*>(pTexture);
    return lStatus;
}

long RedBackendD3D11::CreateCubeTexture(unsigned int uiEdge, unsigned int uiLevels, unsigned long ulUsage,
                                        RedFormat eFormat, RedPool ePool, RedGpuCubeTexture** ppTexture)
{
    if (!ppTexture)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Texture* pTexture = 0;
    const long lStatus =
        NewTexture(RED_RTYPE_CUBETEXTURE, uiEdge, uiEdge, 1, uiLevels, ulUsage, eFormat, ePool, &pTexture);
    *ppTexture = reinterpret_cast<RedGpuCubeTexture*>(pTexture);
    return lStatus;
}

long RedBackendD3D11::CreateVolumeTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                                          unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat,
                                          RedPool ePool, RedGpuVolumeTexture** ppTexture)
{
    if (!ppTexture)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Texture* pTexture = 0;
    const long lStatus = NewTexture(RED_RTYPE_VOLUMETEXTURE, uiWidth, uiHeight, uiDepth, uiLevels, ulUsage, eFormat,
                                    ePool, &pTexture);
    *ppTexture = reinterpret_cast<RedGpuVolumeTexture*>(pTexture);
    return lStatus;
}

unsigned long RedBackendD3D11::GetLevelCount(RedGpuBaseTexture* pTexture)
{
    return pTexture ? Tex(pTexture)->uiLevels : 0;
}

RedResourceType RedBackendD3D11::GetType(RedGpuBaseTexture* pTexture)
{
    return Tex(pTexture)->eType;
}

static long LevelDesc(const RedD3D11Texture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    if (!pTexture || !pDesc || uiLevel >= pTexture->uiLevels)
    {
        return RED_ERR_INVALIDCALL;
    }
    memset(pDesc, 0, sizeof(*pDesc));
    pDesc->Format = pTexture->eFormat;
    pDesc->Type = RED_RTYPE_SURFACE;
    pDesc->Usage = pTexture->ulUsage;
    pDesc->Pool = pTexture->ePool;
    pDesc->MultiSampleType = RED_MULTISAMPLE_NONE;
    pDesc->Width = Extent(pTexture->uiWidth, uiLevel);
    pDesc->Height = Extent(pTexture->uiHeight, uiLevel);
    return RED_OK;
}

long RedBackendD3D11::GetLevelDesc(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    return LevelDesc(Tex(pTexture), uiLevel, pDesc);
}

long RedBackendD3D11::GetLevelDesc(RedGpuCubeTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    return LevelDesc(Tex(pTexture), uiLevel, pDesc);
}

long RedBackendD3D11::GetLevelDesc(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuVolumeDesc* pDesc)
{
    const RedD3D11Texture* pVolume = Tex(pTexture);
    if (!pVolume || !pDesc || uiLevel >= pVolume->uiLevels)
    {
        return RED_ERR_INVALIDCALL;
    }
    memset(pDesc, 0, sizeof(*pDesc));
    pDesc->Format = pVolume->eFormat;
    pDesc->Type = RED_RTYPE_VOLUME;
    pDesc->Usage = pVolume->ulUsage;
    pDesc->Pool = pVolume->ePool;
    pDesc->Width = Extent(pVolume->uiWidth, uiLevel);
    pDesc->Height = Extent(pVolume->uiHeight, uiLevel);
    pDesc->Depth = Extent(pVolume->uiDepth, uiLevel);
    return RED_OK;
}

long RedBackendD3D11::GetSurfaceLevel(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = 0;
    RedD3D11Texture* pOwner = Tex(pTexture);
    if (!pOwner || pOwner->eType != RED_RTYPE_TEXTURE || uiLevel >= pOwner->uiLevels)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Surface* pSurface = pOwner->ppSurface[uiLevel];
    if (!pSurface)
    {
        pSurface = (RedD3D11Surface*)calloc(1, sizeof(RedD3D11Surface));
        if (!pSurface)
        {
            return RED_E_OUTOFMEMORY;
        }
        pSurface->pOwner = pOwner;
        pSurface->uiLevel = uiLevel;
        pSurface->pTexture = static_cast<ID3D11Texture2D*>(pOwner->pResource);
        pSurface->pTexture->AddRef();
        LevelDesc(pOwner, uiLevel, &pSurface->kDesc);
        if (pOwner->ulUsage & RED_USAGE_RENDERTARGET)
        {
            D3D11_RENDER_TARGET_VIEW_DESC kView;
            memset(&kView, 0, sizeof(kView));
            kView.Format = (DXGI_FORMAT)pOwner->iDxgiFormat;
            kView.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            kView.Texture2D.MipSlice = uiLevel;
            const HRESULT hr = m_pDevice->CreateRenderTargetView(pSurface->pTexture, &kView, &pSurface->pRtv);
            if (FAILED(hr))
            {
                FreeSurface(pSurface);
                return hr;
            }
        }
        pOwner->ppSurface[uiLevel] = pSurface;
    }
    HoldSurfaceRef(pSurface);
    *ppSurface = reinterpret_cast<RedGpuSurface*>(pSurface);
    return RED_OK;
}

long RedBackendD3D11::LockLevel(RedD3D11Texture* pTexture, unsigned int uiFace, unsigned int uiLevel, void** ppBits,
                                int* piRowPitch, int* piSlicePitch, bool bRead)
{
    if (!m_pContext || !pTexture || uiFace >= pTexture->uiFaces || uiLevel >= pTexture->uiLevels)
    {
        return RED_ERR_INVALIDCALL;
    }
    const unsigned int uiSub = D3D11CalcSubresource(uiLevel, uiFace, pTexture->uiLevels);
    if (pTexture->bStaging)
    {
        D3D11_MAPPED_SUBRESOURCE kMapped;
        const HRESULT hr =
            m_pContext->Map(pTexture->pResource, uiSub, bRead ? D3D11_MAP_READ : D3D11_MAP_READ_WRITE, 0, &kMapped);
        if (FAILED(hr))
        {
            return hr;
        }
        *ppBits = kMapped.pData;
        *piRowPitch = (int)kMapped.RowPitch;
        if (piSlicePitch)
        {
            *piSlicePitch = (int)kMapped.DepthPitch;
        }
        return RED_OK;
    }
    if (bRead)
    {
        if (WarnOnce(WARN_READLOCK))
        {
            LOG(LogRender, Warning, "Direct3D 11 refuses a read-only lock of a texture that is not a staging texture");
        }
        return RED_ERR_INVALIDCALL;
    }
    unsigned int uiPitch = 0;
    unsigned int uiRows = 0;
    unsigned int uiSlices = 0;
    if (!LevelLayout(pTexture, uiLevel, uiPitch, uiRows, uiSlices))
    {
        return RED_ERR_INVALIDCALL;
    }
    unsigned char& rucState = pTexture->pucLevelState[uiSub];
    if (!pTexture->ppLock[uiSub])
    {
        void* pBits = calloc((size_t)uiPitch * uiRows, uiSlices);
        if (!pBits)
        {
            return RED_E_OUTOFMEMORY;
        }
        if ((rucState & kucLevelFilled) || (pTexture->ulUsage & RED_USAGE_RENDERTARGET))
        {
            const long lStatus =
                ReadLevel(pTexture, uiSub, uiLevel, (unsigned char*)pBits, uiPitch, uiRows, uiSlices);
            if (FAILED(lStatus))
            {
                free(pBits);
                return lStatus;
            }
        }
        pTexture->ppLock[uiSub] = pBits;
    }
    rucState |= kucLevelLocked;
    *ppBits = pTexture->ppLock[uiSub];
    *piRowPitch = (int)uiPitch;
    if (piSlicePitch)
    {
        *piSlicePitch = (int)(uiPitch * uiRows);
    }
    return RED_OK;
}

long RedBackendD3D11::UnlockLevel(RedD3D11Texture* pTexture, unsigned int uiFace, unsigned int uiLevel)
{
    if (!m_pContext || !pTexture || uiFace >= pTexture->uiFaces || uiLevel >= pTexture->uiLevels)
    {
        return RED_ERR_INVALIDCALL;
    }
    const unsigned int uiSub = D3D11CalcSubresource(uiLevel, uiFace, pTexture->uiLevels);
    if (pTexture->bStaging)
    {
        m_pContext->Unmap(pTexture->pResource, uiSub);
        return RED_OK;
    }
    unsigned char& rucState = pTexture->pucLevelState[uiSub];
    void* pBits = pTexture->ppLock[uiSub];
    if (!pBits || !(rucState & kucLevelLocked))
    {
        return RED_ERR_INVALIDCALL;
    }
    unsigned int uiPitch = 0;
    unsigned int uiRows = 0;
    unsigned int uiSlices = 0;
    LevelLayout(pTexture, uiLevel, uiPitch, uiRows, uiSlices);
    long lStatus = RED_OK;
    if (!pTexture->bConvert)
    {
        m_pContext->UpdateSubresource(pTexture->pResource, uiSub, 0, pBits, uiPitch, uiPitch * uiRows);
    }
    else
    {
        const unsigned int uiWidth = Extent(pTexture->uiWidth, uiLevel);
        const unsigned int uiOutPitch = uiWidth * 4;
        unsigned char* pucOut = (unsigned char*)malloc((size_t)uiOutPitch * uiRows * uiSlices);
        if (pucOut)
        {
            ConvertToBgra((unsigned int)pTexture->eFormat, (const unsigned char*)pBits, uiPitch, pucOut, uiOutPitch,
                          uiWidth, uiRows * uiSlices);
            m_pContext->UpdateSubresource(pTexture->pResource, uiSub, 0, pucOut, uiOutPitch, uiOutPitch * uiRows);
            free(pucOut);
        }
        else
        {
            lStatus = RED_E_OUTOFMEMORY;
        }
    }
    const bool bKeep = lStatus == RED_OK && (rucState & kucLevelFilled) &&
                       !(pTexture->ulUsage & RED_USAGE_RENDERTARGET);
    rucState &= (unsigned char)~kucLevelLocked;
    if (lStatus == RED_OK)
    {
        rucState |= kucLevelFilled;
    }
    if (!bKeep)
    {
        free(pBits);
        pTexture->ppLock[uiSub] = 0;
    }
    return lStatus;
}

long RedBackendD3D11::ReadLevel(RedD3D11Texture* pTexture, unsigned int uiSub, unsigned int uiLevel,
                                unsigned char* pucOut, unsigned int uiPitch, unsigned int uiRows,
                                unsigned int uiSlices)
{
    const unsigned int uiWidth = Extent(pTexture->uiWidth, uiLevel);
    const unsigned int uiHeight = Extent(pTexture->uiHeight, uiLevel);
    const bool bBlock = BlockBytes((unsigned int)pTexture->eFormat) != 0;
    const unsigned int uiCopyW = bBlock ? (uiWidth + 3) & ~3u : uiWidth;
    const unsigned int uiCopyH = bBlock ? (uiHeight + 3) & ~3u : uiHeight;
    ID3D11Resource* pCopy = 0;
    HRESULT hr;
    if (pTexture->eType == RED_RTYPE_VOLUMETEXTURE)
    {
        D3D11_TEXTURE3D_DESC kDesc;
        static_cast<ID3D11Texture3D*>(pTexture->pResource)->GetDesc(&kDesc);
        kDesc.Width = uiCopyW;
        kDesc.Height = uiCopyH;
        kDesc.Depth = uiSlices;
        kDesc.MipLevels = 1;
        kDesc.Usage = D3D11_USAGE_STAGING;
        kDesc.BindFlags = 0;
        kDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        kDesc.MiscFlags = 0;
        ID3D11Texture3D* pVolume = 0;
        hr = m_pDevice->CreateTexture3D(&kDesc, 0, &pVolume);
        pCopy = pVolume;
    }
    else
    {
        D3D11_TEXTURE2D_DESC kDesc;
        static_cast<ID3D11Texture2D*>(pTexture->pResource)->GetDesc(&kDesc);
        kDesc.Width = uiCopyW;
        kDesc.Height = uiCopyH;
        kDesc.MipLevels = 1;
        kDesc.ArraySize = 1;
        kDesc.Usage = D3D11_USAGE_STAGING;
        kDesc.BindFlags = 0;
        kDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        kDesc.MiscFlags = 0;
        ID3D11Texture2D* pFlat = 0;
        hr = m_pDevice->CreateTexture2D(&kDesc, 0, &pFlat);
        pCopy = pFlat;
    }
    if (FAILED(hr))
    {
        return CheckRemoved(hr);
    }
    m_pContext->CopySubresourceRegion(pCopy, 0, 0, 0, 0, pTexture->pResource, uiSub, 0);
    D3D11_MAPPED_SUBRESOURCE kMapped;
    hr = m_pContext->Map(pCopy, 0, D3D11_MAP_READ, 0, &kMapped);
    if (FAILED(hr))
    {
        ReleaseCom(pCopy);
        return CheckRemoved(hr);
    }
    for (unsigned int z = 0; z < uiSlices; ++z)
    {
        for (unsigned int y = 0; y < uiRows; ++y)
        {
            const unsigned char* pucIn =
                (const unsigned char*)kMapped.pData + (size_t)z * kMapped.DepthPitch + (size_t)y * kMapped.RowPitch;
            unsigned char* pucRow = pucOut + ((size_t)z * uiRows + y) * uiPitch;
            if (pTexture->bConvert)
            {
                ConvertFromBgra((unsigned int)pTexture->eFormat, pucIn, pucRow, uiWidth);
            }
            else
            {
                memcpy(pucRow, pucIn, uiPitch);
            }
        }
    }
    m_pContext->Unmap(pCopy, 0);
    ReleaseCom(pCopy);
    return RED_OK;
}

long RedBackendD3D11::LockRect(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuLockedRect* pRect,
                               unsigned long ulFlags)
{
    if (!pRect)
    {
        return RED_ERR_INVALIDCALL;
    }
    return LockLevel(Tex(pTexture), 0, uiLevel, &pRect->pBits, &pRect->Pitch, 0, (ulFlags & RED_LOCK_READONLY) != 0);
}

long RedBackendD3D11::UnlockRect(RedGpuTexture* pTexture, unsigned int uiLevel)
{
    return UnlockLevel(Tex(pTexture), 0, uiLevel);
}

long RedBackendD3D11::LockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel,
                               RedGpuLockedRect* pRect, unsigned long ulFlags)
{
    if (!pRect)
    {
        return RED_ERR_INVALIDCALL;
    }
    return LockLevel(Tex(pTexture), uiFace, uiLevel, &pRect->pBits, &pRect->Pitch, 0,
                     (ulFlags & RED_LOCK_READONLY) != 0);
}

long RedBackendD3D11::UnlockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel)
{
    return UnlockLevel(Tex(pTexture), uiFace, uiLevel);
}

long RedBackendD3D11::LockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuLockedBox* pBox,
                              unsigned long ulFlags)
{
    if (!pBox)
    {
        return RED_ERR_INVALIDCALL;
    }
    return LockLevel(Tex(pTexture), 0, uiLevel, &pBox->pBits, &pBox->RowPitch, &pBox->SlicePitch,
                     (ulFlags & RED_LOCK_READONLY) != 0);
}

long RedBackendD3D11::UnlockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel)
{
    return UnlockLevel(Tex(pTexture), 0, uiLevel);
}

long RedBackendD3D11::CreateOffscreenPlainSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                                  RedPool ePool, RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = 0;
    if (!m_pDevice || uiWidth == 0 || uiHeight == 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    int iDxgi = 0;
    bool bConvert = false;
    if ((ePool != RED_POOL_SYSTEMMEM && ePool != RED_POOL_SCRATCH) ||
        !MapFormat(eFormat, D3D11_FORMAT_SUPPORT_TEXTURE2D, iDxgi, bConvert) || bConvert)
    {
        return RED_ERR_NOTAVAILABLE;
    }
    RedD3D11Surface* pSurface = (RedD3D11Surface*)calloc(1, sizeof(RedD3D11Surface));
    if (!pSurface)
    {
        return RED_E_OUTOFMEMORY;
    }
    D3D11_TEXTURE2D_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    kDesc.Width = uiWidth;
    kDesc.Height = uiHeight;
    kDesc.MipLevels = 1;
    kDesc.ArraySize = 1;
    kDesc.Format = (DXGI_FORMAT)iDxgi;
    kDesc.SampleDesc.Count = 1;
    kDesc.Usage = D3D11_USAGE_STAGING;
    kDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
    const HRESULT hr = m_pDevice->CreateTexture2D(&kDesc, 0, &pSurface->pTexture);
    if (FAILED(hr))
    {
        free(pSurface);
        return hr;
    }
    pSurface->iRefCount = 1;
    pSurface->kDesc.Format = eFormat;
    pSurface->kDesc.Type = RED_RTYPE_SURFACE;
    pSurface->kDesc.Pool = ePool;
    pSurface->kDesc.Width = uiWidth;
    pSurface->kDesc.Height = uiHeight;
    *ppSurface = reinterpret_cast<RedGpuSurface*>(pSurface);
    return RED_OK;
}

long RedBackendD3D11::LockRect(RedGpuSurface* pSurface, RedGpuLockedRect* pRect, unsigned long ulFlags)
{
    RedD3D11Surface* pSurf = Surf(pSurface);
    if (!pSurf || !pRect || !m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    const bool bRead = (ulFlags & RED_LOCK_READONLY) != 0;
    if (pSurf->pOwner)
    {
        return LockLevel(pSurf->pOwner, pSurf->uiFace, pSurf->uiLevel, &pRect->pBits, &pRect->Pitch, 0, bRead);
    }
    if (pSurf->bEmbedded || pSurf->bMapped ||
        (pSurf->kDesc.Pool != RED_POOL_SYSTEMMEM && pSurf->kDesc.Pool != RED_POOL_SCRATCH))
    {
        return RED_ERR_INVALIDCALL;
    }
    D3D11_MAPPED_SUBRESOURCE kMapped;
    const HRESULT hr = m_pContext->Map(pSurf->pTexture, 0, bRead ? D3D11_MAP_READ : D3D11_MAP_READ_WRITE, 0, &kMapped);
    if (FAILED(hr))
    {
        return hr;
    }
    pSurf->bMapped = true;
    pRect->pBits = kMapped.pData;
    pRect->Pitch = (int)kMapped.RowPitch;
    return RED_OK;
}

long RedBackendD3D11::UnlockRect(RedGpuSurface* pSurface)
{
    RedD3D11Surface* pSurf = Surf(pSurface);
    if (!pSurf || !m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (pSurf->pOwner)
    {
        return UnlockLevel(pSurf->pOwner, pSurf->uiFace, pSurf->uiLevel);
    }
    if (!pSurf->bMapped)
    {
        return RED_ERR_INVALIDCALL;
    }
    m_pContext->Unmap(pSurf->pTexture, 0);
    pSurf->bMapped = false;
    return RED_OK;
}

long RedBackendD3D11::GetDesc(RedGpuSurface* pSurface, RedGpuSurfaceDesc* pDesc)
{
    if (!pSurface || !pDesc)
    {
        return RED_ERR_INVALIDCALL;
    }
    *pDesc = Surf(pSurface)->kDesc;
    return RED_OK;
}

long RedBackendD3D11::CheckTextureFormat(unsigned long, RedFormat eFormat)
{
    int iDxgi = 0;
    bool bConvert = false;
    if (MapFormat(eFormat, kuiTextureNeed, iDxgi, bConvert))
    {
        return RED_OK;
    }
    const unsigned int uiFormat = (unsigned int)eFormat;
    for (unsigned int i = 0; i < m_uiRefusedFormats; ++i)
    {
        if (m_auiRefusedFormat[i] == uiFormat)
        {
            return RED_ERR_NOTAVAILABLE;
        }
    }
    if (m_uiRefusedFormats < sizeof(m_auiRefusedFormat) / sizeof(m_auiRefusedFormat[0]))
    {
        m_auiRefusedFormat[m_uiRefusedFormats++] = uiFormat;
        LOG(LogRender, Warning, "Direct3D 11 cannot use texture format %u", uiFormat);
    }
    return RED_ERR_NOTAVAILABLE;
}

long RedBackendD3D11::LoadSurfaceFromSurface(RedGpuSurface* pDest, RedGpuSurface* pSource)
{
    RedD3D11Surface* pTo = Surf(pDest);
    RedD3D11Surface* pFrom = Surf(pSource);
    if (!pTo || !pFrom || !m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Texture* pOwner = pFrom->pOwner;
    unsigned int uiPitch = 0;
    unsigned int uiRows = 0;
    unsigned int uiSlices = 0;
    if (!pOwner || pOwner->eType == RED_RTYPE_VOLUMETEXTURE || pTo->pOwner || pTo->bEmbedded || pTo->bMapped ||
        pTo->kDesc.Format != RED_FMT_A8R8G8B8 ||
        (pTo->kDesc.Pool != RED_POOL_SYSTEMMEM && pTo->kDesc.Pool != RED_POOL_SCRATCH) ||
        pTo->kDesc.Width != pFrom->kDesc.Width || pTo->kDesc.Height != pFrom->kDesc.Height ||
        !LevelLayout(pOwner, pFrom->uiLevel, uiPitch, uiRows, uiSlices))
    {
        return RED_ERR_NOTAVAILABLE;
    }
    unsigned char* pucBits = (unsigned char*)malloc((size_t)uiPitch * uiRows);
    if (!pucBits)
    {
        return RED_E_OUTOFMEMORY;
    }
    long lStatus = ReadLevel(pOwner, D3D11CalcSubresource(pFrom->uiLevel, pFrom->uiFace, pOwner->uiLevels),
                             pFrom->uiLevel, pucBits, uiPitch, uiRows, 1);
    if (SUCCEEDED(lStatus))
    {
        D3D11_MAPPED_SUBRESOURCE kMapped;
        lStatus = m_pContext->Map(pTo->pTexture, 0, D3D11_MAP_WRITE, 0, &kMapped);
        if (SUCCEEDED(lStatus))
        {
            if (!pcRedTextureChunk::ToArgb((unsigned int)pOwner->eFormat, pucBits, uiPitch,
                                           (unsigned char*)kMapped.pData, kMapped.RowPitch, pTo->kDesc.Width,
                                           pTo->kDesc.Height))
            {
                lStatus = RED_ERR_NOTAVAILABLE;
            }
            m_pContext->Unmap(pTo->pTexture, 0);
        }
    }
    free(pucBits);
    return lStatus;
}

long RedBackendD3D11::NewBuffer(unsigned int uiLength, unsigned long ulUsage, bool bIndex, RedD3D11Buffer** ppBuffer)
{
    *ppBuffer = 0;
    if (!m_pDevice || uiLength == 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Buffer* pBuffer = (RedD3D11Buffer*)calloc(1, sizeof(RedD3D11Buffer));
    if (!pBuffer)
    {
        return RED_E_OUTOFMEMORY;
    }
    pBuffer->iRefCount = 1;
    pBuffer->bDynamic = (ulUsage & RED_USAGE_DYNAMIC) != 0;
    pBuffer->uiLength = uiLength;
    D3D11_BUFFER_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    kDesc.ByteWidth = uiLength;
    kDesc.Usage = pBuffer->bDynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
    kDesc.BindFlags = bIndex ? D3D11_BIND_INDEX_BUFFER : D3D11_BIND_VERTEX_BUFFER;
    kDesc.CPUAccessFlags = pBuffer->bDynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    const HRESULT hr = m_pDevice->CreateBuffer(&kDesc, 0, &pBuffer->pBuffer);
    if (FAILED(hr))
    {
        free(pBuffer);
        return hr;
    }
    *ppBuffer = pBuffer;
    return RED_OK;
}

long RedBackendD3D11::LockBuffer(RedD3D11Buffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                                 unsigned long ulFlags)
{
    if (!ppData)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppData = 0;
    if (!pBuffer || !m_pContext || uiOffset > pBuffer->uiLength)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (uiSize == 0)
    {
        uiSize = pBuffer->uiLength - uiOffset;
    }
    if (uiSize > pBuffer->uiLength - uiOffset)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (pBuffer->bDynamic)
    {
        if (!(ulFlags & (RED_LOCK_DISCARD | RED_LOCK_NOOVERWRITE)))
        {
            if (WarnOnce(WARN_BUFFERLOCK))
            {
                LOG(LogRender, Warning,
                    "Direct3D 11 refuses a dynamic buffer lock without the discard or no-overwrite flag");
            }
            return RED_ERR_INVALIDCALL;
        }
        if (pBuffer->iLocks == 0)
        {
            D3D11_MAPPED_SUBRESOURCE kMapped;
            const D3D11_MAP eMap = (ulFlags & RED_LOCK_DISCARD) ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE;
            const HRESULT hr = m_pContext->Map(pBuffer->pBuffer, 0, eMap, 0, &kMapped);
            if (FAILED(hr))
            {
                return hr;
            }
            pBuffer->pucMapped = (unsigned char*)kMapped.pData;
        }
        ++pBuffer->iLocks;
        *ppData = pBuffer->pucMapped + uiOffset;
        return RED_OK;
    }
    if (pBuffer->uiRanges == pBuffer->uiRangeCapacity)
    {
        const unsigned int uiCapacity = pBuffer->uiRangeCapacity ? pBuffer->uiRangeCapacity * 2 : 4;
        RedD3D11Range* pRanges = (RedD3D11Range*)realloc(pBuffer->pRanges, uiCapacity * sizeof(RedD3D11Range));
        if (!pRanges)
        {
            return RED_E_OUTOFMEMORY;
        }
        pBuffer->pRanges = pRanges;
        pBuffer->uiRangeCapacity = uiCapacity;
    }
    void* pData = calloc(1, uiSize ? uiSize : 1);
    if (!pData)
    {
        return RED_E_OUTOFMEMORY;
    }
    RedD3D11Range& rRange = pBuffer->pRanges[pBuffer->uiRanges++];
    rRange.uiOffset = uiOffset;
    rRange.uiSize = uiSize;
    rRange.pData = pData;
    ++pBuffer->iLocks;
    *ppData = pData;
    return RED_OK;
}

long RedBackendD3D11::UnlockBuffer(RedD3D11Buffer* pBuffer)
{
    if (!pBuffer || !m_pContext || pBuffer->iLocks <= 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (--pBuffer->iLocks > 0)
    {
        return RED_OK;
    }
    if (pBuffer->bDynamic)
    {
        m_pContext->Unmap(pBuffer->pBuffer, 0);
        pBuffer->pucMapped = 0;
        return RED_OK;
    }
    for (unsigned int i = 0; i < pBuffer->uiRanges; ++i)
    {
        const RedD3D11Range& rRange = pBuffer->pRanges[i];
        if (rRange.uiSize)
        {
            D3D11_BOX kBox;
            kBox.left = rRange.uiOffset;
            kBox.right = rRange.uiOffset + rRange.uiSize;
            kBox.top = 0;
            kBox.bottom = 1;
            kBox.front = 0;
            kBox.back = 1;
            m_pContext->UpdateSubresource(pBuffer->pBuffer, 0, &kBox, rRange.pData, 0, 0);
        }
        free(rRange.pData);
    }
    pBuffer->uiRanges = 0;
    return RED_OK;
}

long RedBackendD3D11::CreateVertexBuffer(unsigned int uiLength, unsigned long ulUsage, unsigned long, RedPool,
                                         RedGpuVertexBuffer** ppBuffer)
{
    if (!ppBuffer)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Buffer* pBuffer = 0;
    const long lStatus = NewBuffer(uiLength, ulUsage, false, &pBuffer);
    *ppBuffer = reinterpret_cast<RedGpuVertexBuffer*>(pBuffer);
    return lStatus;
}

long RedBackendD3D11::CreateIndexBuffer(unsigned int uiLength, unsigned long ulUsage, RedFormat eFormat, RedPool,
                                        RedGpuIndexBuffer** ppBuffer)
{
    if (!ppBuffer)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppBuffer = 0;
    if (eFormat != RED_FMT_INDEX16)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Buffer* pBuffer = 0;
    const long lStatus = NewBuffer(uiLength, ulUsage, true, &pBuffer);
    *ppBuffer = reinterpret_cast<RedGpuIndexBuffer*>(pBuffer);
    return lStatus;
}

long RedBackendD3D11::Lock(RedGpuVertexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                           unsigned long ulFlags)
{
    return LockBuffer(Buf(pBuffer), uiOffset, uiSize, ppData, ulFlags);
}

long RedBackendD3D11::Unlock(RedGpuVertexBuffer* pBuffer)
{
    return UnlockBuffer(Buf(pBuffer));
}

long RedBackendD3D11::ReadBuffer(RedGpuVertexBuffer* pGpu, unsigned int uiOffset, unsigned int uiSize, void* pOut)
{
    RedD3D11Buffer* pBuffer = Buf(pGpu);
    if (!pBuffer || !pBuffer->pBuffer || pBuffer->bDynamic || pBuffer->iLocks || !m_pDevice || !m_pContext ||
        !pOut || uiSize == 0 || uiOffset > pBuffer->uiLength || uiSize > pBuffer->uiLength - uiOffset)
    {
        return RED_ERR_INVALIDCALL;
    }
    D3D11_BUFFER_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    kDesc.ByteWidth = uiSize;
    kDesc.Usage = D3D11_USAGE_STAGING;
    kDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Buffer* pCopy = 0;
    HRESULT hr = m_pDevice->CreateBuffer(&kDesc, 0, &pCopy);
    if (FAILED(hr))
    {
        return CheckRemoved(hr);
    }
    D3D11_BOX kBox;
    kBox.left = uiOffset;
    kBox.right = uiOffset + uiSize;
    kBox.top = 0;
    kBox.bottom = 1;
    kBox.front = 0;
    kBox.back = 1;
    m_pContext->CopySubresourceRegion(pCopy, 0, 0, 0, 0, pBuffer->pBuffer, 0, &kBox);
    D3D11_MAPPED_SUBRESOURCE kMapped;
    hr = m_pContext->Map(pCopy, 0, D3D11_MAP_READ, 0, &kMapped);
    if (SUCCEEDED(hr))
    {
        memcpy(pOut, kMapped.pData, uiSize);
        m_pContext->Unmap(pCopy, 0);
    }
    pCopy->Release();
    return SUCCEEDED(hr) ? RED_OK : CheckRemoved(hr);
}

long RedBackendD3D11::Lock(RedGpuIndexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                           unsigned long ulFlags)
{
    return LockBuffer(Buf(pBuffer), uiOffset, uiSize, ppData, ulFlags);
}

long RedBackendD3D11::Unlock(RedGpuIndexBuffer* pBuffer)
{
    return UnlockBuffer(Buf(pBuffer));
}

unsigned long RedBackendD3D11::Release(RedGpuVertexBuffer* pBuffer)
{
    return DropBuffer(Buf(pBuffer));
}

unsigned long RedBackendD3D11::Release(RedGpuIndexBuffer* pBuffer)
{
    return DropBuffer(Buf(pBuffer));
}

static int DeclFormat(unsigned int uiType)
{
    switch (uiType)
    {
    case D3DDECLTYPE_FLOAT1:
        return DXGI_FORMAT_R32_FLOAT;
    case D3DDECLTYPE_FLOAT2:
        return DXGI_FORMAT_R32G32_FLOAT;
    case D3DDECLTYPE_FLOAT3:
        return DXGI_FORMAT_R32G32B32_FLOAT;
    case D3DDECLTYPE_FLOAT4:
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case D3DDECLTYPE_D3DCOLOR:
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    case D3DDECLTYPE_SHORT2:
        return DXGI_FORMAT_R16G16_SINT;
    case D3DDECLTYPE_SHORT4:
        return DXGI_FORMAT_R16G16B16A16_SINT;
    default:
        return DXGI_FORMAT_UNKNOWN;
    }
}

long RedBackendD3D11::CreateVertexDeclaration(const RedGpuVertexElement* pElements, RedGpuDecl** ppDecl)
{
    if (!ppDecl)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppDecl = 0;
    if (!pElements)
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Decl* pDecl = (RedD3D11Decl*)calloc(1, sizeof(RedD3D11Decl));
    if (!pDecl)
    {
        return RED_E_OUTOFMEMORY;
    }
    int iPosition = -1;
    int iTexCoord = -1;
    bool bMixed = false;
    unsigned int uiCount = 0;
    for (; uiCount < MAXD3DDECLLENGTH && pElements[uiCount].Stream != 0xFF; ++uiCount)
    {
        const RedGpuVertexElement& rElement = pElements[uiCount];
        const int iFormat = DeclFormat(rElement.Type);
        if (iFormat == DXGI_FORMAT_UNKNOWN)
        {
            if (FirstRefusal(rElement.Type))
            {
                LOG(LogRender, Warning, "Direct3D 11 cannot use vertex element type %u", (unsigned int)rElement.Type);
            }
            free(pDecl);
            return RED_ERR_NOTAVAILABLE;
        }
        const int iShort = rElement.Type == D3DDECLTYPE_SHORT2 || rElement.Type == D3DDECLTYPE_SHORT4 ? 1 : 0;
        if (rElement.Usage == D3DDECLUSAGE_POSITION)
        {
            bMixed = bMixed || (iPosition >= 0 && iPosition != iShort);
            iPosition = iShort;
        }
        else if (rElement.Usage == D3DDECLUSAGE_TEXCOORD)
        {
            bMixed = bMixed || (iTexCoord >= 0 && iTexCoord != iShort);
            iTexCoord = iShort;
        }
        pDecl->akElement[uiCount] = rElement;
        pDecl->aiFormat[uiCount] = iFormat;
    }
    if (bMixed || (iPosition == 1 && iTexCoord == 0))
    {
        if (FirstRefusal(0x10000))
        {
            LOG(LogRender, Warning,
                "Direct3D 11 cannot use a vertex declaration that mixes SHORT and float positions or texcoords, "
                "or has SHORT positions with float texcoords");
        }
        free(pDecl);
        return RED_ERR_NOTAVAILABLE;
    }
    pDecl->iRefCount = 1;
    pDecl->uiElements = uiCount;
    pDecl->bIntVariant = iPosition >= 0 ? iPosition == 1 : iTexCoord == 1;
    pDecl->bIntTexCoord = iTexCoord >= 0 ? iTexCoord == 1 : pDecl->bIntVariant;
    *ppDecl = reinterpret_cast<RedGpuDecl*>(pDecl);
    return RED_OK;
}

unsigned long RedBackendD3D11::Release(RedGpuDecl* pDecl)
{
    return DropDecl(Decl(pDecl));
}

RedD3D11Shader* RedBackendD3D11::NewShader(const unsigned long* pulFunction, bool bVertex)
{
    const pcShaderPrograms::ProgramT* pRow = pulFunction == kGammaPassPS ? pcShaderPrograms::FindNamed("gamma_ps")
                                                                          : pcShaderPrograms::FindBySm3(pulFunction);
    const pcShaderPrograms::KindT eKind = bVertex ? pcShaderPrograms::KIND_VERTEX : pcShaderPrograms::KIND_PIXEL;
    if (!m_pDevice || !pRow || pRow->eKind != eKind || !pRow->pBytes5)
    {
        if (FirstRefusedShader(pulFunction))
        {
            LOG(LogRender, Warning, "Direct3D 11 has no shader model 5 program for %s program %p (no program table row)",
                bVertex ? "vertex" : "pixel", (const void*)pulFunction);
        }
        return 0;
    }
    RedD3D11Shader* pShader = (RedD3D11Shader*)calloc(1, sizeof(RedD3D11Shader));
    if (!pShader)
    {
        return 0;
    }
    pShader->iRefCount = 1;
    pShader->pRow = pRow;
    HRESULT hr;
    if (bVertex)
    {
        hr = m_pDevice->CreateVertexShader(pRow->pBytes5, pRow->uiSize5, 0, &pShader->pVertex);
        if (SUCCEEDED(hr) && pRow->pBytes5i)
        {
            hr = m_pDevice->CreateVertexShader(pRow->pBytes5i, pRow->uiSize5i, 0, &pShader->pVertexInt);
        }
        if (SUCCEEDED(hr) && pRow->pBytes5t)
        {
            hr = m_pDevice->CreateVertexShader(pRow->pBytes5t, pRow->uiSize5t, 0, &pShader->pVertexIntTex);
        }
    }
    else
    {
        pShader->uiSamplerTypes = pcShaderVariant::ReadSamplerTypes(pRow->pBytes, pRow->uiSize);
        hr = m_pDevice->CreatePixelShader(pRow->pBytes5, pRow->uiSize5, 0, &pShader->pPixel);
    }
    if (FAILED(hr))
    {
        LOG(LogRender, Warning, "Direct3D 11 shader create failed for %s hr=0x%08x", pRow->pcName ? pRow->pcName : "?",
            (unsigned int)hr);
        ReleaseShader(pShader);
        return 0;
    }
    return pShader;
}

long RedBackendD3D11::CreateVertexShader(const unsigned long* pulFunction, RedGpuVertexShader** ppShader)
{
    if (!ppShader)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppShader = reinterpret_cast<RedGpuVertexShader*>(NewShader(pulFunction, true));
    return *ppShader ? RED_OK : RED_E_FAIL;
}

unsigned long RedBackendD3D11::Release(RedGpuVertexShader* pShader)
{
    return ReleaseShader(reinterpret_cast<RedD3D11Shader*>(pShader));
}

long RedBackendD3D11::CreatePixelShader(const unsigned long* pulFunction, RedGpuPixelShader** ppShader)
{
    if (!ppShader)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppShader = reinterpret_cast<RedGpuPixelShader*>(NewShader(pulFunction, false));
    return *ppShader ? RED_OK : RED_E_FAIL;
}

unsigned long RedBackendD3D11::Release(RedGpuPixelShader* pShader)
{
    return ReleaseShader(reinterpret_cast<RedD3D11Shader*>(pShader));
}

unsigned long RedBackendD3D11::AddRef(RedGpuSurface* pSurface)
{
    return HoldSurfaceRef(Surf(pSurface));
}

static bool DepthFormat(RedFormat eFormat, DXGI_FORMAT& reDxgi)
{
    if (eFormat == RED_FMT_D24S8)
    {
        reDxgi = DXGI_FORMAT_D24_UNORM_S8_UINT;
        return true;
    }
    if (eFormat == RED_FMT_D16 || eFormat == RED_FMT_D16_LOCKABLE)
    {
        reDxgi = DXGI_FORMAT_D16_UNORM;
        return true;
    }
    return false;
}

long RedBackendD3D11::CreateDepthStencilSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                                RedMultiSampleType eMultiSample, unsigned long, bool,
                                                RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = 0;
    DXGI_FORMAT eDxgi;
    if (!m_pDevice || uiWidth == 0 || uiHeight == 0 || eMultiSample != RED_MULTISAMPLE_NONE ||
        !DepthFormat(eFormat, eDxgi))
    {
        return RED_ERR_INVALIDCALL;
    }
    RedD3D11Surface* pSurface = (RedD3D11Surface*)calloc(1, sizeof(RedD3D11Surface));
    if (!pSurface)
    {
        return RED_E_OUTOFMEMORY;
    }
    D3D11_TEXTURE2D_DESC kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    kDesc.Width = uiWidth;
    kDesc.Height = uiHeight;
    kDesc.MipLevels = 1;
    kDesc.ArraySize = 1;
    kDesc.Format = eDxgi;
    kDesc.SampleDesc.Count = 1;
    kDesc.Usage = D3D11_USAGE_DEFAULT;
    kDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    HRESULT hr = m_pDevice->CreateTexture2D(&kDesc, 0, &pSurface->pTexture);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateDepthStencilView(pSurface->pTexture, 0, &pSurface->pDsv);
    }
    if (FAILED(hr))
    {
        FreeSurface(pSurface);
        return hr;
    }
    pSurface->iRefCount = 1;
    pSurface->kDesc.Format = eFormat;
    pSurface->kDesc.Type = RED_RTYPE_SURFACE;
    pSurface->kDesc.Usage = RED_USAGE_DEPTHSTENCIL;
    pSurface->kDesc.Pool = RED_POOL_DEFAULT;
    pSurface->kDesc.Width = uiWidth;
    pSurface->kDesc.Height = uiHeight;
    *ppSurface = reinterpret_cast<RedGpuSurface*>(pSurface);
    return RED_OK;
}

unsigned long RedBackendD3D11::Release(RedGpuQuery* pQuery)
{
    RedD3D11Query* pOwn = Query(pQuery);
    if (!pOwn)
    {
        return 0;
    }
    const int iLeft = --pOwn->iRefCount;
    if (iLeft > 0)
    {
        return (unsigned long)iLeft;
    }
    if (pOwn->iState == QUERY_BUILDING && m_pContext)
    {
        m_pContext->End(pOwn->pQuery);
    }
    ReleaseCom(pOwn->pQuery);
    free(pOwn);
    return 0;
}

bool RedBackendD3D11::Create()
{
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&m_pFactory))))
    {
        m_pFactory = 0;
        return false;
    }
    m_uiAdapters = 0;
    IDXGIAdapter1* pAdapter = 0;
    for (UINT uiAdapter = 0; m_uiAdapters < 16 && m_pFactory->EnumAdapters1(uiAdapter, &pAdapter) == S_OK;
         ++uiAdapter)
    {
        IDXGIOutput* pOutput = 0;
        for (UINT uiOutput = 0; m_uiAdapters < 16 && pAdapter->EnumOutputs(uiOutput, &pOutput) == S_OK; ++uiOutput)
        {
            RedD3D11Adapter& rEntry = m_akAdapters[m_uiAdapters++];
            memset(&rEntry, 0, sizeof(rEntry));
            pAdapter->AddRef();
            rEntry.pAdapter = pAdapter;
            rEntry.pOutput = pOutput;
        }
        pAdapter->Release();
    }
    return true;
}

bool RedBackendD3D11::HasInterface()
{
    return m_pFactory != 0;
}

void RedBackendD3D11::ApplyParams(const RedGpuPresentParams* pParams)
{
    switch (pParams->PresentationInterval)
    {
    case RED_PRESENT_INTERVAL_IMMEDIATE:
        m_uiSyncInterval = 0;
        break;
    case RED_PRESENT_INTERVAL_TWO:
        m_uiSyncInterval = 2;
        break;
    case RED_PRESENT_INTERVAL_THREE:
        m_uiSyncInterval = 3;
        break;
    case RED_PRESENT_INTERVAL_FOUR:
        m_uiSyncInterval = 4;
        break;
    default:
        m_uiSyncInterval = 1;
        break;
    }
}

long RedBackendD3D11::CreateTargets(RedGpuPresentParams* pParams)
{
    memset(&m_kBackBuffer.kDesc, 0, sizeof(m_kBackBuffer.kDesc));
    memset(&m_kAutoDepth.kDesc, 0, sizeof(m_kAutoDepth.kDesc));
    m_kBackBuffer.bEmbedded = true;
    m_kAutoDepth.bEmbedded = true;
    HRESULT hr = m_pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&m_pChainBuffer));
    if (FAILED(hr))
    {
        m_pChainBuffer = 0;
        return hr;
    }
    if (pParams->MultiSampleType == (RedMultiSampleType)1)
    {
        return RED_ERR_INVALIDCALL;
    }
    const bool bMulti = pParams->MultiSampleType != RED_MULTISAMPLE_NONE;
    const RedMultiSampleType eSamples = bMulti ? pParams->MultiSampleType : RED_MULTISAMPLE_NONE;
    const unsigned long ulQuality = bMulti ? pParams->MultiSampleQuality : 0;
    D3D11_TEXTURE2D_DESC kTexture;
    m_pChainBuffer->GetDesc(&kTexture);
    if (pParams->BackBufferWidth != 0 && pParams->BackBufferHeight != 0)
    {
        kTexture.Width = pParams->BackBufferWidth;
        kTexture.Height = pParams->BackBufferHeight;
    }
    D3D11_TEXTURE2D_DESC kEngine;
    memset(&kEngine, 0, sizeof(kEngine));
    kEngine.Width = kTexture.Width;
    kEngine.Height = kTexture.Height;
    kEngine.MipLevels = 1;
    kEngine.ArraySize = 1;
    kEngine.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    kEngine.SampleDesc.Count = bMulti ? (UINT)eSamples : 1;
    kEngine.SampleDesc.Quality = (UINT)ulQuality;
    kEngine.Usage = D3D11_USAGE_DEFAULT;
    kEngine.BindFlags = bMulti ? D3D11_BIND_RENDER_TARGET : D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    hr = m_pDevice->CreateTexture2D(&kEngine, 0, &m_kBackBuffer.pTexture);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateRenderTargetView(m_kBackBuffer.pTexture, 0, &m_kBackBuffer.pRtv);
    }
    if (SUCCEEDED(hr) && !bMulti)
    {
        hr = m_pDevice->CreateShaderResourceView(m_kBackBuffer.pTexture, 0, &m_kBackBuffer.pSrv);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    m_kBackBuffer.kDesc.Format = pParams->BackBufferFormat;
    m_kBackBuffer.kDesc.Type = RED_RTYPE_SURFACE;
    m_kBackBuffer.kDesc.Usage = RED_USAGE_RENDERTARGET;
    m_kBackBuffer.kDesc.Pool = RED_POOL_DEFAULT;
    m_kBackBuffer.kDesc.MultiSampleType = eSamples;
    m_kBackBuffer.kDesc.MultiSampleQuality = ulQuality;
    m_kBackBuffer.kDesc.Width = kTexture.Width;
    m_kBackBuffer.kDesc.Height = kTexture.Height;
    pParams->BackBufferWidth = kTexture.Width;
    pParams->BackBufferHeight = kTexture.Height;
    if (!pParams->EnableAutoDepthStencil)
    {
        return RED_OK;
    }
    DXGI_FORMAT eDepth;
    if (!DepthFormat(pParams->AutoDepthStencilFormat, eDepth))
    {
        return RED_ERR_INVALIDCALL;
    }
    D3D11_TEXTURE2D_DESC kDepth;
    memset(&kDepth, 0, sizeof(kDepth));
    kDepth.Width = kTexture.Width;
    kDepth.Height = kTexture.Height;
    kDepth.MipLevels = 1;
    kDepth.ArraySize = 1;
    kDepth.Format = eDepth;
    kDepth.SampleDesc = kEngine.SampleDesc;
    kDepth.Usage = D3D11_USAGE_DEFAULT;
    kDepth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = m_pDevice->CreateTexture2D(&kDepth, 0, &m_kAutoDepth.pTexture);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateDepthStencilView(m_kAutoDepth.pTexture, 0, &m_kAutoDepth.pDsv);
    }
    if (FAILED(hr))
    {
        return hr;
    }
    m_kAutoDepth.kDesc.Format = pParams->AutoDepthStencilFormat;
    m_kAutoDepth.kDesc.Type = RED_RTYPE_SURFACE;
    m_kAutoDepth.kDesc.Usage = RED_USAGE_DEPTHSTENCIL;
    m_kAutoDepth.kDesc.Pool = RED_POOL_DEFAULT;
    m_kAutoDepth.kDesc.MultiSampleType = eSamples;
    m_kAutoDepth.kDesc.MultiSampleQuality = ulQuality;
    m_kAutoDepth.kDesc.Width = kTexture.Width;
    m_kAutoDepth.kDesc.Height = kTexture.Height;
    return RED_OK;
}

void RedBackendD3D11::ReleaseTargets()
{
    RedD3D11Surface* apSurface[3] = {&m_kBackBuffer, &m_kAutoDepth, &m_kResolve};
    for (int i = 0; i < 3; ++i)
    {
        ReleaseCom(apSurface[i]->pDsv);
        ReleaseCom(apSurface[i]->pSrv);
        ReleaseCom(apSurface[i]->pRtv);
        ReleaseCom(apSurface[i]->pTexture);
        apSurface[i]->pDsv = 0;
        apSurface[i]->pSrv = 0;
        apSurface[i]->pRtv = 0;
        apSurface[i]->pTexture = 0;
    }
    DropChainSurface();
    ReleaseCom(m_pChainBuffer);
    m_pChainBuffer = 0;
    ReleaseCom(m_pScreenRead);
    m_pScreenRead = 0;
    ReleaseCom(m_pChainRead);
    m_pChainRead = 0;
    m_bChainReady = false;
    m_kChain.uiWidth = 0;
    m_kChain.uiHeight = 0;
}

void RedBackendD3D11::DropChainSurface()
{
    ReleaseCom(m_kChainSurface.pRtv);
    ReleaseCom(m_kChainSurface.pTexture);
    m_kChainSurface.pRtv = 0;
    m_kChainSurface.pTexture = 0;
    ReleaseCom(m_pOverlayRtv);
    m_pOverlayRtv = 0;
}

long RedBackendD3D11::ResizeChain(unsigned int uiWidth, unsigned int uiHeight)
{
    m_pContext->ClearState();
    MarkAllDirty();
    ApplyViewport();
    DropChainSurface();
    ReleaseCom(m_pChainBuffer);
    m_pChainBuffer = 0;
    HRESULT hr = m_pSwapChain->ResizeBuffers(0, uiWidth, uiHeight, DXGI_FORMAT_UNKNOWN, m_uiChainFlags);
    if (SUCCEEDED(hr))
    {
        hr = m_pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&m_pChainBuffer));
    }
    if (FAILED(hr))
    {
        m_pChainBuffer = 0;
        return CheckRemoved(hr);
    }
    return RED_OK;
}

long RedBackendD3D11::SizeChain(unsigned int uiWidth, unsigned int uiHeight)
{
    if (m_pChainBuffer)
    {
        D3D11_TEXTURE2D_DESC kBuffer;
        m_pChainBuffer->GetDesc(&kBuffer);
        if (kBuffer.Width == uiWidth && kBuffer.Height == uiHeight)
        {
            return RED_OK;
        }
    }
    return ResizeChain(uiWidth, uiHeight);
}

long RedBackendD3D11::BuildChainSurface()
{
    if (m_kChain.uiWidth == 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    const long lSized = SizeChain(m_kChain.uiWidth, m_kChain.uiHeight);
    if (FAILED(lSized))
    {
        return lSized;
    }
    if (m_kChainSurface.pTexture)
    {
        return RED_OK;
    }
    const HRESULT hr = m_pDevice->CreateRenderTargetView(m_pChainBuffer, 0, &m_kChainSurface.pRtv);
    if (FAILED(hr))
    {
        m_kChainSurface.pRtv = 0;
        return CheckRemoved(hr);
    }
    m_pChainBuffer->AddRef();
    m_kChainSurface.pTexture = m_pChainBuffer;
    memset(&m_kChainSurface.kDesc, 0, sizeof(m_kChainSurface.kDesc));
    m_kChainSurface.bEmbedded = true;
    m_kChainSurface.kDesc.Format = m_kBackBuffer.kDesc.Format;
    m_kChainSurface.kDesc.Type = RED_RTYPE_SURFACE;
    m_kChainSurface.kDesc.Usage = RED_USAGE_RENDERTARGET;
    m_kChainSurface.kDesc.Pool = RED_POOL_DEFAULT;
    m_kChainSurface.kDesc.Width = m_kChain.uiWidth;
    m_kChainSurface.kDesc.Height = m_kChain.uiHeight;
    return RED_OK;
}

void RedBackendD3D11::ResetShadow()
{
    DropSurface(m_pRenderTarget);
    DropSurface(m_pDepthStencil);

    memset(m_aulRenderState, 0, sizeof(m_aulRenderState));
    m_aulRenderState[D3DRS_ZENABLE] = m_kAutoDepth.pDsv ? D3DZB_TRUE : D3DZB_FALSE;
    m_aulRenderState[D3DRS_FILLMODE] = D3DFILL_SOLID;
    m_aulRenderState[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
    m_aulRenderState[D3DRS_ZWRITEENABLE] = TRUE;
    m_aulRenderState[D3DRS_LASTPIXEL] = TRUE;
    m_aulRenderState[D3DRS_SRCBLEND] = D3DBLEND_ONE;
    m_aulRenderState[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
    m_aulRenderState[D3DRS_CULLMODE] = D3DCULL_CCW;
    m_aulRenderState[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    m_aulRenderState[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
    m_aulRenderState[D3DRS_FOGTABLEMODE] = D3DFOG_NONE;
    m_aulRenderState[D3DRS_FOGSTART] = FloatBits(0.0f);
    m_aulRenderState[D3DRS_FOGEND] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_FOGDENSITY] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
    m_aulRenderState[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
    m_aulRenderState[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
    m_aulRenderState[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    m_aulRenderState[D3DRS_STENCILMASK] = 0xFFFFFFFF;
    m_aulRenderState[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFF;
    m_aulRenderState[D3DRS_TEXTUREFACTOR] = 0xFFFFFFFF;
    m_aulRenderState[D3DRS_CLIPPING] = TRUE;
    m_aulRenderState[D3DRS_LIGHTING] = TRUE;
    m_aulRenderState[D3DRS_FOGVERTEXMODE] = D3DFOG_NONE;
    m_aulRenderState[D3DRS_COLORVERTEX] = TRUE;
    m_aulRenderState[D3DRS_LOCALVIEWER] = TRUE;
    m_aulRenderState[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
    m_aulRenderState[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
    m_aulRenderState[D3DRS_AMBIENTMATERIALSOURCE] = D3DMCS_MATERIAL;
    m_aulRenderState[D3DRS_EMISSIVEMATERIALSOURCE] = D3DMCS_MATERIAL;
    m_aulRenderState[D3DRS_VERTEXBLEND] = D3DVBF_DISABLE;
    m_aulRenderState[D3DRS_POINTSIZE] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_POINTSIZE_MIN] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_POINTSCALE_A] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_POINTSCALE_B] = FloatBits(0.0f);
    m_aulRenderState[D3DRS_POINTSCALE_C] = FloatBits(0.0f);
    m_aulRenderState[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
    m_aulRenderState[D3DRS_MULTISAMPLEMASK] = 0xFFFFFFFF;
    m_aulRenderState[D3DRS_PATCHEDGESTYLE] = D3DPATCHEDGE_DISCRETE;
    m_aulRenderState[D3DRS_DEBUGMONITORTOKEN] = D3DDMT_ENABLE;
    m_aulRenderState[D3DRS_POINTSIZE_MAX] = FloatBits(64.0f);
    m_aulRenderState[D3DRS_COLORWRITEENABLE] = 0x0000000F;
    m_aulRenderState[D3DRS_TWEENFACTOR] = FloatBits(0.0f);
    m_aulRenderState[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
    m_aulRenderState[D3DRS_POSITIONDEGREE] = D3DDEGREE_CUBIC;
    m_aulRenderState[D3DRS_NORMALDEGREE] = D3DDEGREE_LINEAR;
    m_aulRenderState[D3DRS_MINTESSELLATIONLEVEL] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_MAXTESSELLATIONLEVEL] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_ADAPTIVETESS_Z] = FloatBits(1.0f);
    m_aulRenderState[D3DRS_CCW_STENCILFAIL] = D3DSTENCILOP_KEEP;
    m_aulRenderState[D3DRS_CCW_STENCILZFAIL] = D3DSTENCILOP_KEEP;
    m_aulRenderState[D3DRS_CCW_STENCILPASS] = D3DSTENCILOP_KEEP;
    m_aulRenderState[D3DRS_CCW_STENCILFUNC] = D3DCMP_ALWAYS;
    m_aulRenderState[D3DRS_COLORWRITEENABLE1] = 0x0000000F;
    m_aulRenderState[D3DRS_COLORWRITEENABLE2] = 0x0000000F;
    m_aulRenderState[D3DRS_COLORWRITEENABLE3] = 0x0000000F;
    m_aulRenderState[D3DRS_BLENDFACTOR] = 0xFFFFFFFF;
    m_aulRenderState[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE;
    m_aulRenderState[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
    m_aulRenderState[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;

    memset(m_aulStageState, 0, sizeof(m_aulStageState));
    for (unsigned int uiStage = 0; uiStage < 8; ++uiStage)
    {
        unsigned long* pulStage = m_aulStageState[uiStage];
        pulStage[D3DTSS_COLOROP] = uiStage == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
        pulStage[D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        pulStage[D3DTSS_COLORARG2] = D3DTA_CURRENT;
        pulStage[D3DTSS_ALPHAOP] = uiStage == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
        pulStage[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        pulStage[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        pulStage[D3DTSS_TEXCOORDINDEX] = uiStage;
        pulStage[D3DTSS_TEXTURETRANSFORMFLAGS] = D3DTTFF_DISABLE;
        pulStage[D3DTSS_COLORARG0] = D3DTA_CURRENT;
        pulStage[D3DTSS_ALPHAARG0] = D3DTA_CURRENT;
        pulStage[D3DTSS_RESULTARG] = D3DTA_CURRENT;
    }

    memset(m_aulSamplerState, 0, sizeof(m_aulSamplerState));
    for (unsigned int uiSampler = 0; uiSampler < 16; ++uiSampler)
    {
        unsigned long* pulSampler = m_aulSamplerState[uiSampler];
        pulSampler[D3DSAMP_ADDRESSU] = D3DTADDRESS_WRAP;
        pulSampler[D3DSAMP_ADDRESSV] = D3DTADDRESS_WRAP;
        pulSampler[D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
        pulSampler[D3DSAMP_MAGFILTER] = D3DTEXF_POINT;
        pulSampler[D3DSAMP_MINFILTER] = D3DTEXF_POINT;
        pulSampler[D3DSAMP_MIPFILTER] = D3DTEXF_NONE;
        pulSampler[D3DSAMP_MAXANISOTROPY] = 1;
    }

    DropTextures();
    DropBuffers();
    DropShaders();
    m_ulFVF = 0;
    memset(&m_kMaterial, 0, sizeof(m_kMaterial));
    memset(m_afVertexConst, 0, sizeof(m_afVertexConst));
    memset(m_afPixelConst, 0, sizeof(m_afPixelConst));

    m_pRenderTarget = m_kBackBuffer.pTexture ? reinterpret_cast<RedGpuSurface*>(&m_kBackBuffer) : 0;
    m_pDepthStencil = m_kAutoDepth.pDsv ? reinterpret_cast<RedGpuSurface*>(&m_kAutoDepth) : 0;
    HoldSurface(m_pRenderTarget);
    HoldSurface(m_pDepthStencil);
    if (m_pRenderTarget)
    {
        FullViewport(m_pRenderTarget);
    }
    else
    {
        memset(&m_kViewport, 0, sizeof(m_kViewport));
    }
    MarkAllDirty();
}

void RedBackendD3D11::DrainInfoQueue()
{
    if (!m_pInfoQueue)
    {
        return;
    }
    const UINT64 ullCount = m_pInfoQueue->GetNumStoredMessages();
    for (UINT64 i = 0; i < ullCount; ++i)
    {
        SIZE_T uiLength = 0;
        if (FAILED(m_pInfoQueue->GetMessage(i, 0, &uiLength)) || uiLength == 0)
        {
            continue;
        }
        D3D11_MESSAGE* pMessage = (D3D11_MESSAGE*)malloc(uiLength);
        if (!pMessage)
        {
            continue;
        }
        if (SUCCEEDED(m_pInfoQueue->GetMessage(i, pMessage, &uiLength)))
        {
            const int iLength = (int)pMessage->DescriptionByteLength;
            if (pMessage->Severity <= D3D11_MESSAGE_SEVERITY_ERROR)
            {
                LOG(LogRender, Error, "Direct3D 11 debug layer: %.*s", iLength, pMessage->pDescription);
            }
            else if (pMessage->Severity == D3D11_MESSAGE_SEVERITY_WARNING)
            {
                LOG(LogRender, Warning, "Direct3D 11 debug layer: %.*s", iLength, pMessage->pDescription);
            }
        }
        free(pMessage);
    }
    m_pInfoQueue->ClearStoredMessages();
}

void RedBackendD3D11::DestroyDevice()
{
    DrainInfoQueue();
    ReleaseSaveState();
    DropShaders();
    DropTextures();
    DropBuffers();
    DropSurface(m_pRenderTarget);
    DropSurface(m_pDepthStencil);
    m_pRenderTarget = 0;
    m_pDepthStencil = 0;
    ReleaseTargets();
    ReleaseDrawObjects();
    ReleaseCom(m_pInfoQueue);
    if (m_pSwapChain)
    {
        m_pSwapChain->SetFullscreenState(FALSE, 0);
    }
    m_bExclusive = false;
    m_bExclusiveRefused = false;
    ReleaseCom(m_pSwapChain);
    ReleaseCom(m_pContext1);
    ReleaseCom(m_pContext);
    ReleaseCom(m_pDevice1);
    ReleaseCom(m_pDevice);
    m_pInfoQueue = 0;
    m_pSwapChain = 0;
    m_pContext1 = 0;
    m_pContext = 0;
    m_pDevice1 = 0;
    m_pDevice = 0;
}

long RedBackendD3D11::CreateDevice(unsigned int uiAdapter, void* pWindow, bool, RedGpuPresentParams* pParams)
{
    if (m_pDevice || uiAdapter >= m_uiAdapters || !pParams)
    {
        return RED_ERR_INVALIDCALL;
    }
    UINT uiFlags = RenderTier::GetD3D11Debug() ? D3D11_CREATE_DEVICE_DEBUG : 0;
    static const D3D_FEATURE_LEVEL keLevel = D3D_FEATURE_LEVEL_11_0;
    D3D_FEATURE_LEVEL eLevel = (D3D_FEATURE_LEVEL)0;
    IDXGIAdapter* pAdapter = m_akAdapters[uiAdapter].pAdapter;
    HRESULT hr = D3D11CreateDevice(pAdapter, D3D_DRIVER_TYPE_UNKNOWN, 0, uiFlags, &keLevel, 1, D3D11_SDK_VERSION,
                                   &m_pDevice, &eLevel, &m_pContext);
    if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING && uiFlags)
    {
        LOG(LogRender, Warning, "-d3d11debug: the Direct3D 11 debug layer is not installed, running without it");
        uiFlags = 0;
        hr = D3D11CreateDevice(pAdapter, D3D_DRIVER_TYPE_UNKNOWN, 0, uiFlags, &keLevel, 1, D3D11_SDK_VERSION,
                               &m_pDevice, &eLevel, &m_pContext);
    }
    if (hr == DXGI_ERROR_UNSUPPORTED)
    {
        LOG(LogRender, Fatal, "Direct3D 11 device creation: feature level 11_0 is not supported (hr=0x%08x)",
            (unsigned int)hr);
        RedWarning::DialogBoxMessage("This graphics device does not support Direct3D feature level 11_0. "
                                     "The Direct3D 11 renderer needs it; start with -renderer d3d9.");
        pcCrash::Exit(1);
    }
    if (FAILED(hr))
    {
        m_pDevice = 0;
        m_pContext = 0;
        return hr;
    }
    RedMatchDirect3D9FpuPrecision();
    hr = m_pDevice->QueryInterface(__uuidof(ID3D11Device1), reinterpret_cast<void**>(&m_pDevice1));
    if (SUCCEEDED(hr))
    {
        hr = m_pContext->QueryInterface(__uuidof(ID3D11DeviceContext1), reinterpret_cast<void**>(&m_pContext1));
    }
    BOOL bTearing = FALSE;
    IDXGIFactory5* pFactory5 = 0;
    if (SUCCEEDED(m_pFactory->QueryInterface(__uuidof(IDXGIFactory5), reinterpret_cast<void**>(&pFactory5))))
    {
        if (FAILED(pFactory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &bTearing,
                                                  sizeof(bTearing))))
        {
            bTearing = FALSE;
        }
        pFactory5->Release();
    }
    m_bTearing = bTearing != FALSE;
    m_bExclusive = false;
    m_bExclusiveRefused = false;
    m_bRemoved = false;
    m_uiChainFlags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    if (m_bTearing)
    {
        m_uiChainFlags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    }
    IDXGIFactory2* pFactory2 = 0;
    if (SUCCEEDED(hr))
    {
        hr = m_pFactory->QueryInterface(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&pFactory2));
    }
    HWND hWnd = (HWND)(pParams->hDeviceWindow ? pParams->hDeviceWindow : pWindow);
    if (SUCCEEDED(hr))
    {
        DXGI_SWAP_CHAIN_DESC1 kDesc;
        memset(&kDesc, 0, sizeof(kDesc));
        kDesc.Width = pParams->BackBufferWidth;
        kDesc.Height = pParams->BackBufferHeight;
        kDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        kDesc.SampleDesc.Count = 1;
        kDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        kDesc.BufferCount = 2;
        kDesc.Scaling = DXGI_SCALING_STRETCH;
        kDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        kDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        kDesc.Flags = m_uiChainFlags;
        hr = pFactory2->CreateSwapChainForHwnd(m_pDevice, hWnd, &kDesc, 0, 0, &m_pSwapChain);
    }
    ReleaseCom(pFactory2);
    if (SUCCEEDED(hr))
    {
        hr = m_pFactory->MakeWindowAssociation(hWnd, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
    }
    if (SUCCEEDED(hr))
    {
        hr = CreateTargets(pParams);
    }
    if (SUCCEEDED(hr))
    {
        hr = CreateDrawObjects();
    }
    if (SUCCEEDED(hr) && (uiFlags & D3D11_CREATE_DEVICE_DEBUG))
    {
        hr = m_pDevice->QueryInterface(__uuidof(ID3D11InfoQueue), reinterpret_cast<void**>(&m_pInfoQueue));
    }
    if (FAILED(hr))
    {
        DestroyDevice();
        return hr;
    }
    m_uiAdapter = uiAdapter;
    ReleaseCom(m_pProbe);
    m_pProbe = 0;
    ReadFormatSupport();
    ApplyParams(pParams);
    ResetShadow();

    RedGpuAdapterId kId;
    GetAdapterIdentifier(uiAdapter, &kId);
    const char* apcFormat[3];
    for (int i = 0; i < 3; ++i)
    {
        apcFormat[i] = Supports(kaeFormat16[i], kuiTextureNeed) ? "native" : "converted";
    }
    LOG(LogRender, Inform,
        "Renderer d3d11 feature level 0x%x adapter %s x87 0x%08x formats R5G6B5=%s A1R5G5B5=%s A4R4G4B4=%s",
        (unsigned int)eLevel, kId.Description, _controlfp(0, 0), apcFormat[0], apcFormat[1], apcFormat[2]);
    return RED_OK;
}

bool RedBackendD3D11::HasDevice()
{
    return m_pDevice != 0;
}

void RedBackendD3D11::Destroy()
{
    DestroyDevice();
    ReleaseCom(m_pProbe);
    m_pProbe = 0;
    for (unsigned int i = 0; i < m_uiAdapters; ++i)
    {
        ReleaseCom(m_akAdapters[i].pOutput);
        ReleaseCom(m_akAdapters[i].pAdapter);
        free(m_akAdapters[i].pModes);
        memset(&m_akAdapters[i], 0, sizeof(m_akAdapters[i]));
    }
    m_uiAdapters = 0;
    ReleaseCom(m_pFactory);
    m_pFactory = 0;
}

unsigned int RedBackendD3D11::GetAdapterCount()
{
    return m_uiAdapters;
}

long RedBackendD3D11::GetAdapterIdentifier(unsigned int uiAdapter, RedGpuAdapterId* pId)
{
    if (uiAdapter >= m_uiAdapters || !pId)
    {
        return RED_ERR_INVALIDCALL;
    }
    memset(pId, 0, sizeof(*pId));
    DXGI_ADAPTER_DESC1 kAdapter;
    DXGI_OUTPUT_DESC kOutput;
    if (FAILED(m_akAdapters[uiAdapter].pAdapter->GetDesc1(&kAdapter)) ||
        FAILED(m_akAdapters[uiAdapter].pOutput->GetDesc(&kOutput)))
    {
        return RED_E_FAIL;
    }
    WideCharToMultiByte(CP_ACP, 0, kAdapter.Description, -1, pId->Description, sizeof(pId->Description), 0, 0);
    WideCharToMultiByte(CP_ACP, 0, kOutput.DeviceName, -1, pId->DeviceName, sizeof(pId->DeviceName), 0, 0);
    pId->VendorId = kAdapter.VendorId;
    pId->DeviceId = kAdapter.DeviceId;
    pId->SubSysId = kAdapter.SubSysId;
    pId->Revision = kAdapter.Revision;
    return RED_OK;
}

void* RedBackendD3D11::GetAdapterMonitor(unsigned int uiAdapter)
{
    DXGI_OUTPUT_DESC kOutput;
    if (uiAdapter >= m_uiAdapters || FAILED(m_akAdapters[uiAdapter].pOutput->GetDesc(&kOutput)))
    {
        return 0;
    }
    return kOutput.Monitor;
}

long RedBackendD3D11::GetAdapterDisplayMode(unsigned int uiAdapter, RedGpuDisplayMode* pMode)
{
    DXGI_OUTPUT_DESC kOutput;
    if (uiAdapter >= m_uiAdapters || !pMode || FAILED(m_akAdapters[uiAdapter].pOutput->GetDesc(&kOutput)))
    {
        return RED_ERR_INVALIDCALL;
    }
    DEVMODEW kMode;
    memset(&kMode, 0, sizeof(kMode));
    kMode.dmSize = sizeof(kMode);
    if (!EnumDisplaySettingsW(kOutput.DeviceName, ENUM_CURRENT_SETTINGS, &kMode))
    {
        return RED_E_FAIL;
    }
    pMode->Width = kMode.dmPelsWidth;
    pMode->Height = kMode.dmPelsHeight;
    pMode->RefreshRate = kMode.dmDisplayFrequency;
    pMode->Format = RED_FMT_X8R8G8B8;
    return RED_OK;
}

bool RedBackendD3D11::LoadModes(unsigned int uiAdapter)
{
    RedD3D11Adapter& rEntry = m_akAdapters[uiAdapter];
    if (rEntry.bModes)
    {
        return true;
    }
    UINT uiCount = 0;
    if (FAILED(rEntry.pOutput->GetDisplayModeList(DXGI_FORMAT_B8G8R8A8_UNORM, 0, &uiCount, 0)))
    {
        return false;
    }
    DXGI_MODE_DESC* pList = (DXGI_MODE_DESC*)malloc((uiCount ? uiCount : 1) * sizeof(DXGI_MODE_DESC));
    RedGpuDisplayMode* pModes = (RedGpuDisplayMode*)malloc((uiCount ? uiCount : 1) * sizeof(RedGpuDisplayMode));
    if (!pList || !pModes ||
        FAILED(rEntry.pOutput->GetDisplayModeList(DXGI_FORMAT_B8G8R8A8_UNORM, 0, &uiCount, pList)))
    {
        free(pList);
        free(pModes);
        return false;
    }
    unsigned int uiModes = 0;
    for (UINT i = 0; i < uiCount; ++i)
    {
        const DXGI_RATIONAL& rRate = pList[i].RefreshRate;
        const unsigned int uiHz =
            rRate.Denominator ? (rRate.Numerator + rRate.Denominator / 2) / rRate.Denominator : 0;
        bool bSeen = false;
        for (unsigned int j = 0; j < uiModes && !bSeen; ++j)
        {
            bSeen = pModes[j].Width == pList[i].Width && pModes[j].Height == pList[i].Height &&
                    pModes[j].RefreshRate == uiHz;
        }
        if (!bSeen)
        {
            pModes[uiModes].Width = pList[i].Width;
            pModes[uiModes].Height = pList[i].Height;
            pModes[uiModes].RefreshRate = uiHz;
            pModes[uiModes].Format = RED_FMT_X8R8G8B8;
            ++uiModes;
        }
    }
    free(pList);
    rEntry.pModes = pModes;
    rEntry.uiModes = uiModes;
    rEntry.bModes = true;
    return true;
}

unsigned int RedBackendD3D11::GetAdapterModeCount(unsigned int uiAdapter, RedFormat eFormat)
{
    if (uiAdapter >= m_uiAdapters || eFormat != RED_FMT_X8R8G8B8 || !LoadModes(uiAdapter))
    {
        return 0;
    }
    return m_akAdapters[uiAdapter].uiModes;
}

long RedBackendD3D11::EnumAdapterModes(unsigned int uiAdapter, RedFormat eFormat, unsigned int uiMode,
                                       RedGpuDisplayMode* pMode)
{
    if (uiAdapter >= m_uiAdapters || eFormat != RED_FMT_X8R8G8B8 || !pMode || !LoadModes(uiAdapter) ||
        uiMode >= m_akAdapters[uiAdapter].uiModes)
    {
        return RED_ERR_INVALIDCALL;
    }
    *pMode = m_akAdapters[uiAdapter].pModes[uiMode];
    return RED_OK;
}

void RedBackendD3D11::FillCaps(unsigned int uiAdapter, RedGpuCaps& rCaps)
{
    memset(&rCaps, 0, sizeof(rCaps));
    rCaps.DeviceType = D3DDEVTYPE_HAL;
    rCaps.AdapterOrdinal = uiAdapter;
    rCaps.VertexShaderVersion = RED_VS_VERSION_3_0;
    rCaps.PixelShaderVersion = RED_PS_VERSION_3_0;
    rCaps.MaxVertexShaderConst = 256;
    rCaps.MaxTextureWidth = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
    rCaps.MaxTextureHeight = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
    rCaps.MaxVolumeExtent = D3D11_REQ_TEXTURE3D_U_V_OR_W_DIMENSION;
    rCaps.TextureCaps = D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_VOLUMEMAP;
    rCaps.StretchRectFilterCaps = RED_PTFILTERCAPS_MINFLINEAR | RED_PTFILTERCAPS_MAGFLINEAR;
    rCaps.DevCaps2 = D3DDEVCAPS2_CAN_STRETCHRECT_FROM_TEXTURES;
    rCaps.DevCaps = RED_DEVCAPS_HWTRANSFORMANDLIGHT;
    rCaps.StencilCaps = RED_STENCILCAPS_TWOSIDED;
    rCaps.TextureOpCaps = RED_TEXOPCAPS_MULTIPLYADD | RED_TEXOPCAPS_BUMPENVMAP;
    rCaps.PrimitiveMiscCaps = RED_PMISCCAPS_PERSTAGECONSTANT;
    rCaps.MaxSimultaneousTextures = 8;
    rCaps.PresentationIntervals = D3DPRESENT_INTERVAL_ONE | D3DPRESENT_INTERVAL_TWO | D3DPRESENT_INTERVAL_THREE |
                                  D3DPRESENT_INTERVAL_FOUR | D3DPRESENT_INTERVAL_IMMEDIATE;
    rCaps.TextureFilterCaps = D3DPTFILTERCAPS_MINFANISOTROPIC | D3DPTFILTERCAPS_MAGFANISOTROPIC;
    rCaps.MaxAnisotropy = D3D11_REQ_MAXANISOTROPY;
    rCaps.NumSimultaneousRTs = 1;
}

long RedBackendD3D11::GetAdapterCaps(unsigned int uiAdapter, RedGpuCaps& rCaps)
{
    if (uiAdapter >= m_uiAdapters)
    {
        return RED_ERR_INVALIDCALL;
    }
    FillCaps(uiAdapter, rCaps);
    return RED_OK;
}

long RedBackendD3D11::CheckDeviceType(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eBackBufferFormat,
                                      bool)
{
    if (uiAdapter >= m_uiAdapters)
    {
        return RED_ERR_INVALIDCALL;
    }
    const bool bAdapter = eAdapterFormat == RED_FMT_X8R8G8B8 || eAdapterFormat == RED_FMT_A8R8G8B8;
    const bool bBack = eBackBufferFormat == RED_FMT_X8R8G8B8 || eBackBufferFormat == RED_FMT_A8R8G8B8;
    return bAdapter && bBack ? RED_OK : RED_ERR_NOTAVAILABLE;
}

static bool DeviceSupports(ID3D11Device* pDevice, DXGI_FORMAT eFormat, unsigned int uiNeed)
{
    UINT uiSupport = 0;
    return SUCCEEDED(pDevice->CheckFormatSupport(eFormat, &uiSupport)) && (uiSupport & uiNeed) == uiNeed;
}

long RedBackendD3D11::IsFormatSupported(unsigned int uiAdapter, RedFormat, RedFormat eTargetFormat,
                                        RedFormat eFormat, RedFormatUse eUse)
{
    ID3D11Device* pDevice = FormatDevice(uiAdapter);
    if (!pDevice)
    {
        return RED_ERR_INVALIDCALL;
    }
    DXGI_FORMAT eDepth;
    if (eUse == RED_FORMAT_USE_DEPTHSTENCIL || eUse == RED_FORMAT_USE_DEPTHMATCH)
    {
        if (!DepthFormat(eFormat, eDepth) || !DeviceSupports(pDevice, eDepth, D3D11_FORMAT_SUPPORT_DEPTH_STENCIL))
        {
            return RED_ERR_NOTAVAILABLE;
        }
        if (eUse == RED_FORMAT_USE_DEPTHSTENCIL)
        {
            return RED_OK;
        }
    }
    const RedFormat eTexture = eUse == RED_FORMAT_USE_DEPTHMATCH ? eTargetFormat : eFormat;
    const unsigned int uiNeed =
        eUse == RED_FORMAT_USE_DEPTHMATCH ? D3D11_FORMAT_SUPPORT_RENDER_TARGET : kuiTextureNeed;
    int iDxgi = 0;
    bool bConvert = false;
    if (!MapFormat(eTexture, 0, iDxgi, bConvert))
    {
        return RED_ERR_NOTAVAILABLE;
    }
    if (DeviceSupports(pDevice, (DXGI_FORMAT)iDxgi, uiNeed))
    {
        return RED_OK;
    }
    return eUse == RED_FORMAT_USE_TEXTURE && DeviceSupports(pDevice, DXGI_FORMAT_B8G8R8A8_UNORM, uiNeed)
               ? RED_OK
               : RED_ERR_NOTAVAILABLE;
}

long RedBackendD3D11::CheckMultiSampleType(unsigned int uiAdapter, RedFormat eFormat, bool,
                                           RedMultiSampleType eType, unsigned long* pulQuality)
{
    if (uiAdapter >= m_uiAdapters)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (eType == RED_MULTISAMPLE_NONE)
    {
        if (pulQuality)
        {
            *pulQuality = 1;
        }
        return RED_OK;
    }
    if ((unsigned int)eType < 2 || (unsigned int)eType > D3D11_MAX_MULTISAMPLE_SAMPLE_COUNT)
    {
        return RED_ERR_NOTAVAILABLE;
    }
    DXGI_FORMAT eDxgi = DXGI_FORMAT_B8G8R8A8_UNORM;
    const bool bColor = eFormat == RED_FMT_A8R8G8B8 || eFormat == RED_FMT_X8R8G8B8;
    if (!bColor && !DepthFormat(eFormat, eDxgi))
    {
        return RED_ERR_NOTAVAILABLE;
    }
    ID3D11Device* pDevice = FormatDevice(uiAdapter);
    if (!pDevice)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (bColor && !DeviceSupports(pDevice, eDxgi, D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE))
    {
        return RED_ERR_NOTAVAILABLE;
    }
    UINT uiLevels = 0;
    if (pDevice->CheckMultisampleQualityLevels(eDxgi, (UINT)eType, &uiLevels) != S_OK || uiLevels == 0)
    {
        return RED_ERR_NOTAVAILABLE;
    }
    if (pulQuality)
    {
        *pulQuality = uiLevels;
    }
    return RED_OK;
}

long RedBackendD3D11::GetCaps(RedGpuCaps& rCaps)
{
    if (!m_pDevice)
    {
        return RED_ERR_INVALIDCALL;
    }
    FillCaps(m_uiAdapter, rCaps);
    return RED_OK;
}

long RedBackendD3D11::TestCooperativeLevel()
{
    if (!m_pDevice)
    {
        return RED_ERR_INVALIDCALL;
    }
    const long lRemoved = CheckRemoved(m_pDevice->GetDeviceRemovedReason());
    if (lRemoved != S_OK)
    {
        return lRemoved;
    }
    BOOL bFullScreen = TRUE;
    HWND hWnd = 0;
    if (m_bExclusive && m_pSwapChain && SUCCEEDED(m_pSwapChain->GetFullscreenState(&bFullScreen, 0)) &&
        !bFullScreen && SUCCEEDED(m_pSwapChain->GetHwnd(&hWnd)))
    {
        if (IsIconic(hWnd) || GetForegroundWindow() != hWnd)
        {
            m_bExclusiveRefused = false;
            return RED_ERR_DEVICELOST;
        }
        return m_bExclusiveRefused ? RED_OK : RED_ERR_DEVICENOTRESET;
    }
    return RED_OK;
}

void RedBackendD3D11::SetExclusiveSize(unsigned int uiWidth, unsigned int uiHeight)
{
    m_uiExclusiveW = uiWidth;
    m_uiExclusiveH = uiHeight;
}

long RedBackendD3D11::Reset(RedGpuPresentParams* pParams)
{
    if (!m_pSwapChain || !pParams)
    {
        return RED_ERR_INVALIDCALL;
    }
    DropSurface(m_pRenderTarget);
    DropSurface(m_pDepthStencil);
    m_pRenderTarget = 0;
    m_pDepthStencil = 0;
    m_pContext->ClearState();
    MarkAllDirty();
    ReleaseTargets();
    m_bExclusive = pParams->Windowed == FALSE;
    m_bExclusiveRefused = false;
    const bool bOwnSize = m_bExclusive && m_uiExclusiveW != 0 && m_uiExclusiveH != 0;
    const unsigned int uiChainW = bOwnSize ? m_uiExclusiveW : pParams->BackBufferWidth;
    const unsigned int uiChainH = bOwnSize ? m_uiExclusiveH : pParams->BackBufferHeight;
    DXGI_MODE_DESC kMode;
    memset(&kMode, 0, sizeof(kMode));
    HRESULT hr = S_OK;
    if (m_bExclusive)
    {
        IDXGIOutput* pOutput = m_akAdapters[m_uiAdapter].pOutput;
        DXGI_MODE_DESC kWant;
        memset(&kWant, 0, sizeof(kWant));
        kWant.Width = uiChainW;
        kWant.Height = uiChainH;
        kWant.RefreshRate.Numerator = pParams->FullScreen_RefreshRateInHz;
        kWant.RefreshRate.Denominator = pParams->FullScreen_RefreshRateInHz ? 1 : 0;
        kWant.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        hr = pOutput->FindClosestMatchingMode(&kWant, &kMode, m_pDevice);
        if (SUCCEEDED(hr) && (kMode.Width != kWant.Width || kMode.Height != kWant.Height))
        {
            hr = RED_ERR_INVALIDCALL;
        }
        if (SUCCEEDED(hr))
        {
            hr = m_pSwapChain->ResizeTarget(&kMode);
        }
        if (SUCCEEDED(hr))
        {
            hr = m_pSwapChain->SetFullscreenState(TRUE, pOutput);
        }
        if (hr == S_OK)
        {
            hr = m_pSwapChain->ResizeTarget(&kMode);
        }
        HWND hWnd = 0;
        if (hr == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE)
        {
            m_bExclusiveRefused = SUCCEEDED(m_pSwapChain->GetHwnd(&hWnd)) && !IsIconic(hWnd) &&
                                  GetForegroundWindow() == hWnd;
            LOG(LogRender, Inform,
                "Renderer d3d11 exclusive deferred, windowed until the window %s focus hr=0x%08X",
                m_bExclusiveRefused ? "regains" : "has", (unsigned int)hr);
            hr = S_OK;
        }
    }
    else
    {
        BOOL bFullScreen = FALSE;
        if (SUCCEEDED(m_pSwapChain->GetFullscreenState(&bFullScreen, 0)) && bFullScreen)
        {
            hr = m_pSwapChain->SetFullscreenState(FALSE, 0);
        }
    }
    if (hr == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE || hr == DXGI_STATUS_MODE_CHANGE_IN_PROGRESS)
    {
        hr = RED_ERR_DEVICELOST;
    }
    if (SUCCEEDED(hr))
    {
        hr = m_pSwapChain->ResizeBuffers(0, uiChainW, uiChainH, DXGI_FORMAT_UNKNOWN, m_uiChainFlags);
    }
    if (SUCCEEDED(hr))
    {
        hr = CreateTargets(pParams);
    }
    if (FAILED(hr))
    {
        ReleaseTargets();
        return CheckRemoved(hr);
    }
    ApplyParams(pParams);
    ResetShadow();
    LOG(LogRender, Inform,
        "Renderer d3d11 reset %ux%u windowed=%d sync=%u tearing=%d exclusive=%d mode=%ux%u@%u/%u msaa=%u/%lu",
        pParams->BackBufferWidth, pParams->BackBufferHeight, pParams->Windowed, m_uiSyncInterval,
        m_uiSyncInterval == 0 && m_bTearing && !m_bExclusive ? 1 : 0, m_bExclusive ? 1 : 0, kMode.Width,
        kMode.Height, kMode.RefreshRate.Numerator, kMode.RefreshRate.Denominator,
        (unsigned int)m_kBackBuffer.kDesc.MultiSampleType, m_kBackBuffer.kDesc.MultiSampleQuality);
    return RED_OK;
}

long RedBackendD3D11::Present()
{
    if (!m_pSwapChain)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (!m_kBackBuffer.pTexture)
    {
        return RED_ERR_INVALIDCALL;
    }
    const long lSized = SizeChain(m_kBackBuffer.kDesc.Width, m_kBackBuffer.kDesc.Height);
    if (FAILED(lSized))
    {
        return lSized;
    }
    if (m_kBackBuffer.kDesc.MultiSampleType != RED_MULTISAMPLE_NONE)
    {
        m_pContext->ResolveSubresource(m_pChainBuffer, 0, m_kBackBuffer.pTexture, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    }
    else
    {
        m_pContext->CopyResource(m_pChainBuffer, m_kBackBuffer.pTexture);
    }
    const long lOverlay = RunOverlay();
    if (FAILED(lOverlay))
    {
        return lOverlay;
    }
    return PresentChain();
}

long RedBackendD3D11::RunOverlay()
{
    if (!m_pfnOverlay || !m_pChainBuffer || !m_pDevice1 || !m_pContext1 ||
        (m_pfnOverlayActive && !m_pfnOverlayActive(m_pOverlayUser)))
    {
        return RED_OK;
    }
    if (!m_pOverlayRtv)
    {
        const HRESULT hr = m_pDevice->CreateRenderTargetView(m_pChainBuffer, 0, &m_pOverlayRtv);
        if (FAILED(hr))
        {
            m_pOverlayRtv = 0;
            if (CheckRemoved(hr) == RED_ERR_DEVICEREMOVED)
            {
                return RED_ERR_DEVICEREMOVED;
            }
            if (WarnOnce(WARN_OVERLAY))
            {
                LOG(LogRender, Warning, "Direct3D 11 overlay target failed hr=0x%08X; overlay skipped",
                    (unsigned int)hr);
            }
            return RED_OK;
        }
    }
    D3D11_TEXTURE2D_DESC kBuffer;
    m_pChainBuffer->GetDesc(&kBuffer);
    m_pfnOverlay(m_pOverlayUser, m_pDevice1, m_pContext1, m_pOverlayRtv, kBuffer.Width, kBuffer.Height);
    MarkAllDirty();
    return RED_OK;
}

void RedBackendD3D11::SetOverlay(RedOverlayFn pfnOverlay, RedOverlayActiveFn pfnActive, void* pUser)
{
    m_pfnOverlay = pfnOverlay;
    m_pfnOverlayActive = pfnActive;
    m_pOverlayUser = pUser;
}

void RedBackendD3D11::SetHudPass(RedHudPassFn pfnPass, RedHudFallbackFn pfnFallback, void* pUser)
{
    m_pfnHudPass = pfnPass;
    m_pfnHudFallback = pfnFallback;
    m_pHudPassUser = pUser;
}

long RedBackendD3D11::RunHudPass()
{
    const RedHudPassFn pfnPass = m_pfnHudPass;
    const RedHudFallbackFn pfnFallback = m_pfnHudFallback;
    void* const pUser = m_pHudPassUser;
    if (!pfnPass)
    {
        return RED_OK;
    }
    const RedD3D11Surface* pTarget = Surf(m_pRenderTarget);
    bool bDrawn = false;
    if (m_pDevice1 && m_pContext1 && pTarget && pTarget->pRtv)
    {
        bDrawn = pfnPass(pUser, m_pDevice1, m_pContext1, pTarget->pRtv, pTarget->kDesc.Width,
                         pTarget->kDesc.Height);
        MarkAllDirty();
    }
    if (!bDrawn && pfnFallback)
    {
        pfnFallback(pUser);
    }
    return RED_OK;
}

long RedBackendD3D11::PresentChain()
{
    if (m_bChainRequest && m_pChainBuffer)
    {
        m_bChainRequest = false;
        m_bChainReady = CopyToStaging(m_pChainBuffer, m_pChainRead);
    }
    const UINT uiPresent = m_uiSyncInterval == 0 && m_bTearing && !m_bExclusive ? DXGI_PRESENT_ALLOW_TEARING : 0;
    const HRESULT hr = m_pSwapChain->Present(m_uiSyncInterval, uiPresent);
    DrainInfoQueue();
    if (SUCCEEDED(hr))
    {
        return RED_OK;
    }
    if (CheckRemoved(hr) == RED_ERR_DEVICEREMOVED)
    {
        return RED_ERR_DEVICEREMOVED;
    }
    BOOL bFullScreen = TRUE;
    if (hr == DXGI_ERROR_INVALID_CALL && m_bExclusive &&
        SUCCEEDED(m_pSwapChain->GetFullscreenState(&bFullScreen, 0)) && !bFullScreen)
    {
        return RED_ERR_DEVICELOST;
    }
    return RED_E_FAIL;
}

long RedBackendD3D11::CheckRemoved(long hr)
{
    const HRESULT hrReason = m_pDevice->GetDeviceRemovedReason();
    if (hrReason == S_OK && hr != DXGI_ERROR_DEVICE_REMOVED && hr != DXGI_ERROR_DEVICE_RESET &&
        hr != DXGI_ERROR_DEVICE_HUNG && hr != DXGI_ERROR_DRIVER_INTERNAL_ERROR)
    {
        return hr;
    }
    if (!m_bRemoved)
    {
        m_bRemoved = true;
        LOG(LogRender, Error, "Direct3D 11 device removed hr=0x%08X reason=0x%08X", (unsigned int)hr,
            (unsigned int)hrReason);
        if (m_bExclusive && m_pSwapChain)
        {
            m_pSwapChain->SetFullscreenState(FALSE, 0);
            m_bExclusive = false;
        }
    }
    return RED_ERR_DEVICEREMOVED;
}

long RedBackendD3D11::BeginScene()
{
    return RED_OK;
}

long RedBackendD3D11::EndScene()
{
    return RED_OK;
}

long RedBackendD3D11::CreateAdditionalSwapChain(RedGpuPresentParams* pParams, RedGpuSwapChain** ppChain)
{
    if (ppChain)
    {
        *ppChain = 0;
    }
    if (!m_pSwapChain || !pParams || !ppChain || pParams->BackBufferWidth == 0 || pParams->BackBufferHeight == 0 ||
        m_kChain.uiWidth != 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    const long lSized = SizeChain(pParams->BackBufferWidth, pParams->BackBufferHeight);
    if (FAILED(lSized))
    {
        return lSized;
    }
    m_kChain.uiWidth = pParams->BackBufferWidth;
    m_kChain.uiHeight = pParams->BackBufferHeight;
    *ppChain = reinterpret_cast<RedGpuSwapChain*>(&m_kChain);
    return RED_OK;
}

long RedBackendD3D11::GetBackBuffer(RedGpuSwapChain* pChain, unsigned int uiBackBuffer, RedGpuSurface** ppSurface)
{
    if (!ppSurface)
    {
        return RED_ERR_INVALIDCALL;
    }
    *ppSurface = 0;
    if (pChain != reinterpret_cast<RedGpuSwapChain*>(&m_kChain) || uiBackBuffer != 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    const long lBuilt = BuildChainSurface();
    if (FAILED(lBuilt))
    {
        return lBuilt;
    }
    ++m_kChainSurface.iRefCount;
    *ppSurface = reinterpret_cast<RedGpuSurface*>(&m_kChainSurface);
    return RED_OK;
}

long RedBackendD3D11::Present(RedGpuSwapChain* pChain)
{
    if (!m_pSwapChain || pChain != reinterpret_cast<RedGpuSwapChain*>(&m_kChain) || m_kChain.uiWidth == 0 ||
        !m_kChainSurface.pTexture)
    {
        return RED_ERR_INVALIDCALL;
    }
    const long lOverlay = RunOverlay();
    if (FAILED(lOverlay))
    {
        return lOverlay;
    }
    return PresentChain();
}

unsigned long RedBackendD3D11::Release(RedGpuSwapChain* pChain)
{
    if (pChain == reinterpret_cast<RedGpuSwapChain*>(&m_kChain))
    {
        DropChainSurface();
        m_kChain.uiWidth = 0;
        m_kChain.uiHeight = 0;
    }
    return 0;
}

long RedBackendD3D11::SetCursor(RedGpuSurface*, unsigned int, unsigned int)
{
    return RED_OK;
}

void RedBackendD3D11::LockScreenImage(RedLockedImage& rImage)
{
    memset(&rImage, 0, sizeof(rImage));
    if (!m_pContext || !m_kBackBuffer.pTexture)
    {
        return;
    }
    RedD3D11Surface* pSource = ResolvedSource(&m_kBackBuffer);
    if (!pSource)
    {
        return;
    }
    if (CopyToStaging(pSource->pTexture, m_pScreenRead))
    {
        MapStaging(m_pScreenRead, rImage);
    }
}

void RedBackendD3D11::RequestChainImage()
{
    m_bChainRequest = true;
    m_bChainReady = false;
}

void RedBackendD3D11::LockChainImage(RedLockedImage& rImage)
{
    memset(&rImage, 0, sizeof(rImage));
    if (m_bChainReady && m_pContext && m_pChainRead)
    {
        MapStaging(m_pChainRead, rImage);
    }
}

bool RedBackendD3D11::CopyToStaging(ID3D11Texture2D* pSource, ID3D11Texture2D*& rpRead)
{
    D3D11_TEXTURE2D_DESC kSource;
    pSource->GetDesc(&kSource);
    if (rpRead)
    {
        D3D11_TEXTURE2D_DESC kRead;
        rpRead->GetDesc(&kRead);
        if (kRead.Width != kSource.Width || kRead.Height != kSource.Height)
        {
            ReleaseCom(rpRead);
            rpRead = 0;
        }
    }
    if (!rpRead)
    {
        D3D11_TEXTURE2D_DESC kDesc;
        memset(&kDesc, 0, sizeof(kDesc));
        kDesc.Width = kSource.Width;
        kDesc.Height = kSource.Height;
        kDesc.MipLevels = 1;
        kDesc.ArraySize = 1;
        kDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        kDesc.SampleDesc.Count = 1;
        kDesc.Usage = D3D11_USAGE_STAGING;
        kDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        const HRESULT hrCreate = m_pDevice->CreateTexture2D(&kDesc, 0, &rpRead);
        if (FAILED(hrCreate))
        {
            rpRead = 0;
            CheckRemoved(hrCreate);
            return false;
        }
    }
    m_pContext->CopyResource(rpRead, pSource);
    return true;
}

void RedBackendD3D11::MapStaging(ID3D11Texture2D* pRead, RedLockedImage& rImage)
{
    D3D11_TEXTURE2D_DESC kRead;
    pRead->GetDesc(&kRead);
    D3D11_MAPPED_SUBRESOURCE kMapped;
    const HRESULT hrMap = m_pContext->Map(pRead, 0, D3D11_MAP_READ, 0, &kMapped);
    if (FAILED(hrMap))
    {
        CheckRemoved(hrMap);
        return;
    }
    rImage.pBits = kMapped.pData;
    rImage.iPitch = (int)kMapped.RowPitch;
    rImage.uiWidth = kRead.Width;
    rImage.uiHeight = kRead.Height;
    rImage.pSurface = reinterpret_cast<RedLockedSurface*>(pRead);
}

void RedBackendD3D11::GetScreenImageSize(unsigned int& ruiWidth, unsigned int& ruiHeight)
{
    ruiWidth = m_kBackBuffer.pTexture ? m_kBackBuffer.kDesc.Width : 0;
    ruiHeight = m_kBackBuffer.pTexture ? m_kBackBuffer.kDesc.Height : 0;
}

void RedBackendD3D11::UnlockScreenImage(RedLockedImage& rImage)
{
    if (rImage.pSurface && m_pContext)
    {
        m_pContext->Unmap(reinterpret_cast<ID3D11Texture2D*>(rImage.pSurface), 0);
    }
    memset(&rImage, 0, sizeof(rImage));
}

struct RedD3D11SaveState
{
    unsigned long aulRenderState[256];
    unsigned long aulStageState[8][33];
    unsigned long aulSamplerState[16][14];
    RedGpuBaseTexture* apTexture[16];
    RedD3D11Stream akStream[16];
    RedGpuIndexBuffer* pIndices;
    RedGpuDecl* pDecl;
    RedGpuVertexShader* pVertexShader;
    RedGpuPixelShader* pPixelShader;
    RedGpuViewport kViewport;
    unsigned long ulFVF;
    RedGpuMaterial kMaterial;
    float afVertexConst[256][4];
    float afPixelConst[256][4];
};

void RedBackendD3D11::DropSaveState(RedD3D11SaveState* pState)
{
    for (unsigned int i = 0; i < 16; ++i)
    {
        DropTexture(Tex(pState->apTexture[i]));
        DropBuffer(Buf(pState->akStream[i].pBuffer));
        pState->apTexture[i] = 0;
        pState->akStream[i].pBuffer = 0;
    }
    DropBuffer(Buf(pState->pIndices));
    DropDecl(Decl(pState->pDecl));
    ReleaseShader(reinterpret_cast<RedD3D11Shader*>(pState->pVertexShader));
    ReleaseShader(reinterpret_cast<RedD3D11Shader*>(pState->pPixelShader));
    pState->pIndices = 0;
    pState->pDecl = 0;
    pState->pVertexShader = 0;
    pState->pPixelShader = 0;
}

void RedBackendD3D11::CaptureState(RedD3D11SaveState* pState)
{
    for (unsigned int i = 0; i < 16; ++i)
    {
        HoldTexture(Tex(m_apTexture[i]));
        HoldBuffer(Buf(m_akStream[i].pBuffer));
    }
    HoldBuffer(Buf(m_pIndices));
    HoldDecl(Decl(m_pDecl));
    HoldShader(reinterpret_cast<RedD3D11Shader*>(m_pVertexShader));
    HoldShader(reinterpret_cast<RedD3D11Shader*>(m_pPixelShader));
    DropSaveState(pState);
    memcpy(pState->aulRenderState, m_aulRenderState, sizeof(m_aulRenderState));
    memcpy(pState->aulStageState, m_aulStageState, sizeof(m_aulStageState));
    memcpy(pState->aulSamplerState, m_aulSamplerState, sizeof(m_aulSamplerState));
    memcpy(pState->apTexture, m_apTexture, sizeof(m_apTexture));
    memcpy(pState->akStream, m_akStream, sizeof(m_akStream));
    pState->pIndices = m_pIndices;
    pState->pDecl = m_pDecl;
    pState->pVertexShader = m_pVertexShader;
    pState->pPixelShader = m_pPixelShader;
    pState->kViewport = m_kViewport;
    pState->ulFVF = m_ulFVF;
    pState->kMaterial = m_kMaterial;
    memcpy(pState->afVertexConst, m_afVertexConst, sizeof(m_afVertexConst));
    memcpy(pState->afPixelConst, m_afPixelConst, sizeof(m_afPixelConst));
}

long RedBackendD3D11::CreateSaveState()
{
    if (!m_pDevice)
    {
        return RED_ERR_INVALIDCALL;
    }
    ReleaseSaveState();
    m_pSaveState = (RedD3D11SaveState*)calloc(1, sizeof(RedD3D11SaveState));
    if (!m_pSaveState)
    {
        return RED_E_OUTOFMEMORY;
    }
    CaptureState(m_pSaveState);
    return RED_OK;
}

bool RedBackendD3D11::HasSaveState()
{
    return m_pSaveState != 0;
}

long RedBackendD3D11::SaveState()
{
    if (!m_pSaveState)
    {
        return RED_ERR_INVALIDCALL;
    }
    CaptureState(m_pSaveState);
    return RED_OK;
}

long RedBackendD3D11::RestoreState()
{
    const RedD3D11SaveState* pState = m_pSaveState;
    if (!pState || !m_pContext)
    {
        return RED_ERR_INVALIDCALL;
    }
    memcpy(m_aulRenderState, pState->aulRenderState, sizeof(m_aulRenderState));
    memcpy(m_aulStageState, pState->aulStageState, sizeof(m_aulStageState));
    memcpy(m_aulSamplerState, pState->aulSamplerState, sizeof(m_aulSamplerState));
    for (unsigned int i = 0; i < 16; ++i)
    {
        SetTexture(i, pState->apTexture[i]);
        SetStreamSource(i, pState->akStream[i].pBuffer, pState->akStream[i].uiOffset, pState->akStream[i].uiStride);
    }
    SetIndices(pState->pIndices);
    SetVertexDeclaration(pState->pDecl);
    SetVertexShader(pState->pVertexShader);
    SetPixelShader(pState->pPixelShader);
    m_ulFVF = pState->ulFVF;
    m_kMaterial = pState->kMaterial;
    memcpy(m_afVertexConst, pState->afVertexConst, sizeof(m_afVertexConst));
    memcpy(m_afPixelConst, pState->afPixelConst, sizeof(m_afPixelConst));
    m_uiDirty |= DIRTY_BLEND | DIRTY_DEPTH | DIRTY_RASTER | DIRTY_VSCONST | DIRTY_PSCONST;
    m_uiSamplerDirty = 0xFFFFu;
    SetViewport(&pState->kViewport);
    return RED_OK;
}

void RedBackendD3D11::ReleaseSaveState()
{
    if (m_pSaveState)
    {
        DropSaveState(m_pSaveState);
        free(m_pSaveState);
        m_pSaveState = 0;
    }
}

long RedBackendD3D11::DrawPrimitiveUP(unsigned long ulType, unsigned int uiCount, const void* pData,
                                      unsigned int uiStride)
{
    if (!m_pContext || !pData || uiStride == 0)
    {
        return RED_ERR_INVALIDCALL;
    }
    const unsigned int uiVertices = ulType == RED_PT_TRIANGLEFAN ? uiCount + 2 : VertexCount(ulType, uiCount);
    if (uiCount == 0 || uiVertices == 0)
    {
        return uiCount == 0 ? RED_OK : RED_ERR_INVALIDCALL;
    }
    const unsigned long long ullBytes = (unsigned long long)uiVertices * uiStride;
    if (ullBytes > D3D11_REQ_RESOURCE_SIZE_IN_MEGABYTES_EXPRESSION_A_TERM * 1024ull * 1024ull)
    {
        return RED_ERR_INVALIDCALL;
    }
    if (!m_pUpBuffer || m_pUpBuffer->uiLength < ullBytes)
    {
        RedD3D11Buffer* pBuffer = 0;
        const long lStatus = NewBuffer((unsigned int)ullBytes, RED_USAGE_DYNAMIC, false, &pBuffer);
        if (lStatus != RED_OK)
        {
            return lStatus;
        }
        DropBuffer(m_pUpBuffer);
        m_pUpBuffer = pBuffer;
    }
    D3D11_MAPPED_SUBRESOURCE kMapped;
    const HRESULT hr = m_pContext->Map(m_pUpBuffer->pBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &kMapped);
    if (FAILED(hr))
    {
        return hr;
    }
    memcpy(kMapped.pData, pData, (size_t)ullBytes);
    m_pContext->Unmap(m_pUpBuffer->pBuffer, 0);
    SetStreamSource(0, reinterpret_cast<RedGpuVertexBuffer*>(m_pUpBuffer), 0, uiStride);
    const long lResult = DrawPrimitive(ulType, 0, uiCount);
    SetStreamSource(0, 0, 0, 0);
    return lResult;
}
