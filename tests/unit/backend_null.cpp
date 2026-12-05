#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>

#include "RedEngineFL/Graphics/PC/pcRedBackendNull.h"
#include "RedEngineFL/Memory/RedMemory.h"

extern bool g_bNoWait;

namespace
{

alignas(16) char sacNullHeap[0x40000];

class NullHeap
{
public:
    NullHeap()
        : miHeap(RedCreateHeap(sacNullHeap, sacNullHeap + sizeof(sacNullHeap), 0x10, "T1BackendNull")),
          miSaved(__RedCurrHeap)
    {
        REQUIRE(miHeap > 0);
        RedSetCurrentHeap(miHeap);
    }

    ~NullHeap()
    {
        RedSetCurrentHeap(miSaved);
        RedDestroyHeap(miHeap);
    }

    int miHeap;
    int miSaved;
};

struct FindBlock
{
    const void* pBlock;
    size_t uSize;
};

bool VisitBlock(void* pUser, size_t uSize, void* pArg)
{
    FindBlock& rFind = *(FindBlock*)pArg;
    if (pUser == rFind.pBlock)
    {
        rFind.uSize = uSize;
        return false;
    }
    return true;
}

size_t BlockSize(const NullHeap& kHeap, const void* pBlock)
{
    FindBlock kFind = { pBlock, 0 };
    RedVisitHeap(kHeap.miHeap, VisitBlock, &kFind);
    return kFind.uSize;
}

bool HoldsBytes(const NullHeap& kHeap, const void* pBlock, size_t uBytes)
{
    const size_t uSize = BlockSize(kHeap, pBlock);
    return uSize >= uBytes && uSize < uBytes + 0x10;
}

void* const kpSentinel = (void*)(size_t)0x5A5A5A5A;

template <typename T>
T* Sentinel()
{
    return (T*)kpSentinel;
}

class TestHooks : public RedBackendNullHooks
{
public:

    TestHooks()
        : iCalls(0),
          bAnswer(false),
          lAnswer(RED_OK),
          pSurfaceAnswer(0),
          pulFunction(0),
          uiA(0),
          uiB(0),
          uiC(0),
          ulA(0),
          eFormat(RED_FMT_R5G6B5),
          ePool(RED_POOL_SCRATCH),
          pTexture(0),
          pParams(0),
          pRamp(0),
          pData(0),
          pSourceSurface(0),
          pSourceRect(0),
          pDestSurface(0),
          pDestRect(0)
    {
    }

    bool CreatePixelShader(const unsigned long* pulCode) override
    {
        ++iCalls;
        pulFunction = pulCode;
        return bAnswer;
    }

    bool CreateSaveState() override
    {
        ++iCalls;
        return bAnswer;
    }

    long CreateTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiLevels, unsigned long ulUsage,
                       RedFormat eFmt, RedPool ePl) override
    {
        ++iCalls;
        uiA = uiWidth;
        uiB = uiHeight;
        uiC = uiLevels;
        ulA = ulUsage;
        eFormat = eFmt;
        ePool = ePl;
        return lAnswer;
    }

    void TextureCreated(RedGpuTexture* pTex, unsigned int uiWidth, unsigned int uiHeight, unsigned long ulUsage,
                        RedPool ePl) override
    {
        ++iCalls;
        pTexture = pTex;
        uiA = uiWidth;
        uiB = uiHeight;
        ulA = ulUsage;
        ePool = ePl;
    }

    void TextureReleased(RedGpuTexture* pTex) override
    {
        ++iCalls;
        pTexture = pTex;
    }

    RedNullSurface* GetBackBuffer(unsigned int uiSwapChain, unsigned int uiBackBuffer, unsigned long ulType) override
    {
        ++iCalls;
        uiA = uiSwapChain;
        uiB = uiBackBuffer;
        ulA = ulType;
        return pSurfaceAnswer;
    }

    RedNullSurface* GetDepthStencilSurface() override
    {
        ++iCalls;
        return pSurfaceAnswer;
    }

    void GetCaps(RedGpuCaps& rCaps) override
    {
        ++iCalls;
        uiA = rCaps.MaxVertexShaderConst;
        rCaps.MaxVertexShaderConst = 64;
    }

    long Present() override
    {
        ++iCalls;
        return lAnswer;
    }

    long Reset(RedGpuPresentParams* pPresent) override
    {
        ++iCalls;
        pParams = pPresent;
        return lAnswer;
    }

    long TestCooperativeLevel() override
    {
        ++iCalls;
        return lAnswer;
    }

    void SetGammaRamp(unsigned int uiSwapChain, unsigned long ulFlags, const RedGammaRamp* pGamma) override
    {
        ++iCalls;
        uiA = uiSwapChain;
        ulA = ulFlags;
        pRamp = pGamma;
    }

    void DrawPrimitiveUP(unsigned long ulType, unsigned int uiCount, const void* pVertices,
                         unsigned int uiStride) override
    {
        ++iCalls;
        ulA = ulType;
        uiA = uiCount;
        pData = pVertices;
        uiB = uiStride;
    }

    long StretchRect(RedGpuSurface* pSource, const RedGpuRect* pSrcRect, RedGpuSurface* pDest,
                     const RedGpuRect* pDstRect, unsigned long ulFilter) override
    {
        ++iCalls;
        pSourceSurface = pSource;
        pSourceRect = pSrcRect;
        pDestSurface = pDest;
        pDestRect = pDstRect;
        ulA = ulFilter;
        return lAnswer;
    }

    void SwapChainCreated(unsigned int uiWidth, unsigned int uiHeight) override
    {
        ++iCalls;
        uiA = uiWidth;
        uiB = uiHeight;
    }

    void SwapChainPresented(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiPresents) override
    {
        ++iCalls;
        uiA = uiWidth;
        uiB = uiHeight;
        uiC = uiPresents;
    }

    void SwapChainReleased() override
    {
        ++iCalls;
    }

    int iCalls;
    bool bAnswer;
    long lAnswer;
    RedNullSurface* pSurfaceAnswer;
    const unsigned long* pulFunction;
    unsigned int uiA;
    unsigned int uiB;
    unsigned int uiC;
    unsigned long ulA;
    RedFormat eFormat;
    RedPool ePool;
    RedGpuTexture* pTexture;
    RedGpuPresentParams* pParams;
    const RedGammaRamp* pRamp;
    const void* pData;
    RedGpuSurface* pSourceSurface;
    const RedGpuRect* pSourceRect;
    RedGpuSurface* pDestSurface;
    const RedGpuRect* pDestRect;
};

}

TEST_CASE_NAMED(FBackendNullTest1, "Unit::BackendNull::CreateQuery succeeds and leaves the query as the caller set it",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    RedGpuQuery* pQuery = Sentinel<RedGpuQuery>();
    CHECK(kNull.CreateQuery(9, &pQuery) == RED_OK);
    CHECK(pQuery == Sentinel<RedGpuQuery>());
    pQuery = 0;
    CHECK(kNull.CreateQuery(8, &pQuery) == RED_OK);
    CHECK(pQuery == nullptr);
}

TEST_CASE_NAMED(FBackendNullTest2, "Unit::BackendNull::state reads succeed and write nothing", "[EngineFilter]")
{
    RedBackendNull kNull;
    unsigned long ulValue = 0xA5A5A5A5UL;
    CHECK(kNull.GetRenderState(7, &ulValue) == RED_OK);
    CHECK(kNull.GetTextureStageState(1, 2, &ulValue) == RED_OK);
    CHECK(kNull.GetSamplerState(3, 1, &ulValue) == RED_OK);
    CHECK(kNull.GetFVF(&ulValue) == RED_OK);
    CHECK(ulValue == 0xA5A5A5A5UL);
    RedGpuBaseTexture* pTexture = Sentinel<RedGpuBaseTexture>();
    CHECK(kNull.GetTexture(0, &pTexture) == RED_OK);
    CHECK(pTexture == Sentinel<RedGpuBaseTexture>());
    RedGpuPixelShader* pShader = Sentinel<RedGpuPixelShader>();
    CHECK(kNull.GetPixelShader(&pShader) == RED_OK);
    CHECK(pShader == Sentinel<RedGpuPixelShader>());
    float afConstants[8];
    memset(afConstants, 0xA5, sizeof(afConstants));
    float afBefore[8];
    memcpy(afBefore, afConstants, sizeof(afBefore));
    CHECK(kNull.GetPixelShaderConstantF(0, afConstants, 2) == RED_OK);
    CHECK(memcmp(afConstants, afBefore, sizeof(afConstants)) == 0);
}

TEST_CASE_NAMED(FBackendNullTest3, "Unit::BackendNull::GetCaps writes only shader model 3 with 256 constants and 2048 texture and volume size",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    RedGpuCaps kCaps;
    memset(&kCaps, 0xA5, sizeof(kCaps));
    RedGpuCaps kExpected = kCaps;
    kExpected.VertexShaderVersion = RED_VS_VERSION_3_0;
    kExpected.PixelShaderVersion = RED_PS_VERSION_3_0;
    kExpected.MaxVertexShaderConst = 256;
    kExpected.MaxTextureWidth = 2048;
    kExpected.MaxTextureHeight = 2048;
    kExpected.MaxVolumeExtent = 2048;
    CHECK(kNull.GetCaps(kCaps) == RED_OK);
    CHECK(kCaps.VertexShaderVersion == 0xFFFE0300UL);
    CHECK(kCaps.PixelShaderVersion == 0xFFFF0300UL);
    CHECK(kCaps.PrimitiveMiscCaps == 0xA5A5A5A5UL);
    CHECK(kCaps.TextureOpCaps == 0xA5A5A5A5UL);
    CHECK(kCaps.MaxSimultaneousTextures == 0xA5A5A5A5UL);
    CHECK(kCaps.TextureCaps == 0xA5A5A5A5UL);
    CHECK(kCaps.StencilCaps == 0xA5A5A5A5UL);
    CHECK(kCaps.StretchRectFilterCaps == 0xA5A5A5A5UL);
    CHECK(kCaps.DevCaps == 0xA5A5A5A5UL);
    CHECK(kCaps.PresentationIntervals == 0xA5A5A5A5UL);
    CHECK(memcmp(&kCaps, &kExpected, sizeof(kCaps)) == 0);
}

TEST_CASE_NAMED(FBackendNullTest4, "Unit::BackendNull::GetAdapterCaps and GetAdapterIdentifier write zeros",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    RedGpuCaps kCaps;
    memset(&kCaps, 0xA5, sizeof(kCaps));
    RedGpuCaps kZeroCaps;
    memset(&kZeroCaps, 0, sizeof(kZeroCaps));
    CHECK(kNull.GetAdapterCaps(0, kCaps) == RED_OK);
    CHECK(memcmp(&kCaps, &kZeroCaps, sizeof(kCaps)) == 0);
    RedGpuAdapterId kId;
    memset(&kId, 0xA5, sizeof(kId));
    RedGpuAdapterId kZeroId;
    memset(&kZeroId, 0, sizeof(kZeroId));
    CHECK(kNull.GetAdapterIdentifier(0, &kId) == RED_OK);
    CHECK(memcmp(&kId, &kZeroId, sizeof(kId)) == 0);
    CHECK(kNull.GetAdapterIdentifier(0, 0) == RED_OK);
}

TEST_CASE_NAMED(FBackendNullTest5, "Unit::BackendNull::one adapter with one 640x512 A8R8G8B8 mode", "[EngineFilter]")
{
    RedBackendNull kNull;
    CHECK(kNull.GetAdapterCount() == 1);
    CHECK(kNull.GetAdapterModeCount(0, RED_FMT_X8R8G8B8) == 1);
    RedGpuDisplayMode kMode;
    memset(&kMode, 0xA5, sizeof(kMode));
    CHECK(kNull.EnumAdapterModes(0, RED_FMT_X8R8G8B8, 0, &kMode) == RED_OK);
    CHECK(kMode.Width == 640);
    CHECK(kMode.Height == 512);
    CHECK(kMode.RefreshRate == 0);
    CHECK(kMode.Format == RED_FMT_A8R8G8B8);
    CHECK(kNull.GetAdapterMonitor(0) == nullptr);
}

TEST_CASE_NAMED(FBackendNullTest6, "Unit::BackendNull::display modes and the viewport and the occlusion count read as zeros",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    RedGpuDisplayMode kZeroMode;
    memset(&kZeroMode, 0, sizeof(kZeroMode));
    RedGpuDisplayMode kMode;
    memset(&kMode, 0xA5, sizeof(kMode));
    CHECK(kNull.GetAdapterDisplayMode(0, &kMode) == RED_OK);
    CHECK(memcmp(&kMode, &kZeroMode, sizeof(kMode)) == 0);
    memset(&kMode, 0xA5, sizeof(kMode));
    CHECK(kNull.GetDisplayMode(&kMode) == RED_OK);
    CHECK(memcmp(&kMode, &kZeroMode, sizeof(kMode)) == 0);
    RedGpuViewport kZeroViewport;
    memset(&kZeroViewport, 0, sizeof(kZeroViewport));
    RedGpuViewport kViewport;
    memset(&kViewport, 0xA5, sizeof(kViewport));
    CHECK(kNull.GetViewport(&kViewport) == RED_OK);
    CHECK(memcmp(&kViewport, &kZeroViewport, sizeof(kViewport)) == 0);
    unsigned int uiCount = 7;
    CHECK(kNull.GetOcclusionCount(0, uiCount, false) == RED_OK);
    CHECK(uiCount == 0);
}

TEST_CASE_NAMED(FBackendNullTest7, "Unit::BackendNull::format checks succeed and multisample quality is 0",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    CHECK(kNull.CheckDeviceType(0, RED_FMT_A8R8G8B8, RED_FMT_A8R8G8B8, true) == RED_OK);
    CHECK(kNull.IsFormatSupported(0, RED_FMT_A8R8G8B8, RED_FMT_A8R8G8B8, RED_FMT_D24S8, RED_FORMAT_USE_DEPTHMATCH) ==
          RED_OK);
    CHECK(kNull.IsFormatSupported(0, RED_FMT_A8R8G8B8, RED_FMT_A8R8G8B8, RED_FMT_D16, RED_FORMAT_USE_DEPTHSTENCIL) ==
          RED_OK);
    CHECK(kNull.IsFormatSupported(0, RED_FMT_A8R8G8B8, RED_FMT_A8R8G8B8, RED_FMT_R5G6B5, RED_FORMAT_USE_TEXTURE) ==
          RED_OK);
    unsigned long ulQuality = 0xA5A5A5A5UL;
    CHECK(kNull.CheckMultiSampleType(0, RED_FMT_A8R8G8B8, false, (RedMultiSampleType)4, &ulQuality) == RED_OK);
    CHECK(ulQuality == 0);
    CHECK(kNull.CheckMultiSampleType(0, RED_FMT_D24S8, true, RED_MULTISAMPLE_NONE, 0) == RED_OK);
}

TEST_CASE_NAMED(FBackendNullTest8, "Unit::BackendNull::shader and depth and offscreen creation leave the out handle",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    static const unsigned long kaulCode[] = { 0xFFFE0300UL, 0x0000FFFFUL };
    RedGpuVertexShader* pVertex = Sentinel<RedGpuVertexShader>();
    CHECK(kNull.CreateVertexShader(kaulCode, &pVertex) == RED_OK);
    CHECK(pVertex == Sentinel<RedGpuVertexShader>());
    RedGpuPixelShader* pPixel = Sentinel<RedGpuPixelShader>();
    CHECK(kNull.CreatePixelShader(kaulCode, &pPixel) == RED_OK);
    CHECK(pPixel == Sentinel<RedGpuPixelShader>());
    RedGpuSurface* pSurface = Sentinel<RedGpuSurface>();
    CHECK(kNull.CreateDepthStencilSurface(64, 64, RED_FMT_D24S8, RED_MULTISAMPLE_NONE, 0, false, &pSurface) == RED_OK);
    CHECK(pSurface == Sentinel<RedGpuSurface>());
    CHECK(kNull.CreateOffscreenPlainSurface(64, 64, RED_FMT_A8R8G8B8, RED_POOL_SCRATCH, &pSurface) == RED_OK);
    CHECK(pSurface == Sentinel<RedGpuSurface>());
}

TEST_CASE_NAMED(FBackendNullTest9, "Unit::BackendNull::CreateTexture returns a new 2D texture with one level",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuTexture* pA = 0;
    RedGpuTexture* pB = 0;
    CHECK(kNull.CreateTexture(64, 32, 7, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pA) == RED_OK);
    CHECK(kNull.CreateTexture(64, 32, 7, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pB) == RED_OK);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK(pA != pB);
    CHECK((void*)static_cast<RedGpuBaseTexture*>(pA) == (void*)pA);
    CHECK(BlockSize(kHeap, pA) != 0);
    CHECK(kNull.GetType(pA) == RED_RTYPE_TEXTURE);
    CHECK(kNull.GetLevelCount(pA) == 1);
    kNull.Release(pA);
    kNull.Release(pB);
}

TEST_CASE_NAMED(FBackendNullTest10, "Unit::BackendNull::2D GetLevelDesc writes the creation values shifted by level",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuTexture* pTexture = 0;
    REQUIRE(kNull.CreateTexture(256, 64, 9, RED_USAGE_RENDERTARGET, RED_FMT_R5G6B5, RED_POOL_DEFAULT, &pTexture) ==
            RED_OK);
    RedGpuSurfaceDesc kDesc;
    memset(&kDesc, 0xA5, sizeof(kDesc));
    CHECK(kNull.GetLevelDesc(pTexture, 2, &kDesc) == RED_OK);
    CHECK(kDesc.Format == RED_FMT_R5G6B5);
    CHECK(kDesc.Type == RED_RTYPE_SURFACE);
    CHECK(kDesc.Usage == RED_USAGE_RENDERTARGET);
    CHECK(kDesc.Pool == RED_POOL_DEFAULT);
    CHECK(kDesc.MultiSampleType == RED_MULTISAMPLE_NONE);
    CHECK(kDesc.MultiSampleQuality == 0);
    CHECK(kDesc.Width == 64);
    CHECK(kDesc.Height == 16);
    kNull.Release(pTexture);
}

TEST_CASE_NAMED(FBackendNullTest11, "Unit::BackendNull::2D lock gives height by width by 4 heap bytes at pitch width by 4 at any level",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuTexture* pTexture = 0;
    REQUIRE(kNull.CreateTexture(20, 6, 3, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_OK);
    RedGpuLockedRect kRect = { 0, 0 };
    CHECK(kNull.LockRect(pTexture, 0, &kRect, 0) == RED_OK);
    CHECK(kRect.Pitch == 80);
    REQUIRE(kRect.pBits != nullptr);
    CHECK(HoldsBytes(kHeap, kRect.pBits, 20 * 6 * 4));
    RedGpuLockedRect kLevel = { 0, 0 };
    CHECK(kNull.LockRect(pTexture, 2, &kLevel, 0) == RED_OK);
    CHECK(kLevel.pBits == kRect.pBits);
    CHECK(kLevel.Pitch == 80);
    CHECK(kNull.UnlockRect(pTexture, 2) == RED_OK);
    CHECK(BlockSize(kHeap, kRect.pBits) != 0);
    CHECK(kNull.UnlockRect(pTexture, 0) == RED_OK);
    CHECK(BlockSize(kHeap, kRect.pBits) == 0);
    kNull.Release(pTexture);
}

TEST_CASE_NAMED(FBackendNullTest12, "Unit::BackendNull::cube texture has no levels and a full desc and locks levels by edge squared by 4 bytes",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuCubeTexture* pCube = 0;
    REQUIRE(kNull.CreateCubeTexture(8, 3, RED_USAGE_RENDERTARGET, RED_FMT_R5G6B5, RED_POOL_DEFAULT, &pCube) == RED_OK);
    REQUIRE(pCube != nullptr);
    CHECK((void*)static_cast<RedGpuBaseTexture*>(pCube) == (void*)pCube);
    CHECK(kNull.GetType(pCube) == RED_RTYPE_CUBETEXTURE);
    CHECK(kNull.GetLevelCount(pCube) == 0);
    RedGpuSurfaceDesc kDesc;
    memset(&kDesc, 0xA5, sizeof(kDesc));
    CHECK(kNull.GetLevelDesc(pCube, 1, &kDesc) == RED_OK);
    CHECK(kDesc.Format == RED_FMT_R5G6B5);
    CHECK(kDesc.Type == RED_RTYPE_SURFACE);
    CHECK(kDesc.Usage == RED_USAGE_RENDERTARGET);
    CHECK(kDesc.Pool == RED_POOL_DEFAULT);
    CHECK(kDesc.MultiSampleType == RED_MULTISAMPLE_NONE);
    CHECK(kDesc.MultiSampleQuality == 0);
    CHECK(kDesc.Width == 4);
    CHECK(kDesc.Height == 4);
    RedGpuLockedRect kRect = { 0, 0 };
    CHECK(kNull.LockRect(pCube, 4, 1, &kRect, 0) == RED_OK);
    CHECK(kRect.Pitch == 32);
    REQUIRE(kRect.pBits != nullptr);
    CHECK(HoldsBytes(kHeap, kRect.pBits, 3 * 8 * 8 * 4));
    CHECK(kNull.UnlockRect(pCube, 4, 1) == RED_OK);
    CHECK(BlockSize(kHeap, kRect.pBits) == 0);
    kNull.Release(pCube);
}

TEST_CASE_NAMED(FBackendNullTest13, "Unit::BackendNull::volume texture full desc and levels by depth by height by width by 4 lock with row and slice pitch",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuVolumeTexture* pVolume = 0;
    REQUIRE(kNull.CreateVolumeTexture(10, 8, 6, 2, RED_USAGE_RENDERTARGET, RED_FMT_A4R4G4B4, RED_POOL_DEFAULT,
                                      &pVolume) == RED_OK);
    REQUIRE(pVolume != nullptr);
    CHECK((void*)static_cast<RedGpuBaseTexture*>(pVolume) == (void*)pVolume);
    CHECK(kNull.GetType(pVolume) == RED_RTYPE_VOLUMETEXTURE);
    CHECK(kNull.GetLevelCount(pVolume) == 0);
    RedGpuVolumeDesc kDesc;
    memset(&kDesc, 0xA5, sizeof(kDesc));
    CHECK(kNull.GetLevelDesc(pVolume, 1, &kDesc) == RED_OK);
    CHECK(kDesc.Width == 5);
    CHECK(kDesc.Height == 4);
    CHECK(kDesc.Depth == 3);
    CHECK(kDesc.Format == RED_FMT_A4R4G4B4);
    CHECK(kDesc.Type == RED_RTYPE_VOLUME);
    CHECK(kDesc.Usage == RED_USAGE_RENDERTARGET);
    CHECK(kDesc.Pool == RED_POOL_DEFAULT);
    kNull.Release(pVolume);
    REQUIRE(kNull.CreateVolumeTexture(5, 4, 3, 2, 0, RED_FMT_A4R4G4B4, RED_POOL_MANAGED, &pVolume) == RED_OK);
    RedGpuLockedBox kBox = { 0, 0, 0 };
    CHECK(kNull.LockBox(pVolume, 0, &kBox, 0) == RED_OK);
    CHECK(kBox.RowPitch == 20);
    CHECK(kBox.SlicePitch == 80);
    REQUIRE(kBox.pBits != nullptr);
    CHECK(HoldsBytes(kHeap, kBox.pBits, 2 * 3 * 4 * 5 * 4));
    CHECK(kNull.UnlockBox(pVolume, 0) == RED_OK);
    CHECK(BlockSize(kHeap, kBox.pBits) == 0);
    kNull.Release(pVolume);
}

TEST_CASE_NAMED(FBackendNullTest14, "Unit::BackendNull::buffer locks give len heap bytes freed at lock count 0",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuVertexBuffer* pVertex = 0;
    REQUIRE(kNull.CreateVertexBuffer(1000, RED_USAGE_WRITEONLY, 0, RED_POOL_MANAGED, &pVertex) == RED_OK);
    REQUIRE(pVertex != nullptr);
    void* pData = 0;
    CHECK(kNull.Lock(pVertex, 240, 200, &pData, RED_LOCK_NOOVERWRITE) == RED_OK);
    REQUIRE(pData != nullptr);
    CHECK(HoldsBytes(kHeap, pData, 1000));
    void* pAgain = 0;
    CHECK(kNull.Lock(pVertex, 0, 0, &pAgain, 0) == RED_OK);
    CHECK(pAgain == pData);
    CHECK(kNull.Unlock(pVertex) == RED_OK);
    CHECK(BlockSize(kHeap, pData) != 0);
    CHECK(kNull.Unlock(pVertex) == RED_OK);
    CHECK(BlockSize(kHeap, pData) == 0);
    kNull.Release(pVertex);

    RedGpuIndexBuffer* pIndex = 0;
    REQUIRE(kNull.CreateIndexBuffer(4096, RED_USAGE_WRITEONLY, RED_FMT_INDEX16, RED_POOL_MANAGED, &pIndex) == RED_OK);
    REQUIRE(pIndex != nullptr);
    CHECK(kNull.Lock(pIndex, 0, 196, &pData, RED_LOCK_NOOVERWRITE) == RED_OK);
    REQUIRE(pData != nullptr);
    CHECK(HoldsBytes(kHeap, pData, 4096));
    CHECK(kNull.Unlock(pIndex) == RED_OK);
    CHECK(BlockSize(kHeap, pData) == 0);
    kNull.Release(pIndex);
}

TEST_CASE_NAMED(FBackendNullTest15, "Unit::BackendNull::CreateVertexDeclaration returns a new declaration",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    static const RedGpuVertexElement kaElements[] = { { 0, 0, 2, 0, 0, 0 }, { 0xFF, 0, 17, 0, 0, 0 } };
    RedGpuDecl* pA = 0;
    RedGpuDecl* pB = 0;
    CHECK(kNull.CreateVertexDeclaration(kaElements, &pA) == RED_OK);
    CHECK(kNull.CreateVertexDeclaration(kaElements, &pB) == RED_OK);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK(pA != pB);
    CHECK(BlockSize(kHeap, pA) != 0);
    kNull.Release(pA);
    CHECK(BlockSize(kHeap, pA) == 0);
    kNull.Release(pB);
}

TEST_CASE_NAMED(FBackendNullTest16, "Unit::BackendNull::GetRenderTarget returns a new 128x128 A8R8G8B8 surface",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuSurface* pA = 0;
    RedGpuSurface* pB = 0;
    CHECK(kNull.GetRenderTarget(0, &pA) == RED_OK);
    CHECK(kNull.GetRenderTarget(0, &pB) == RED_OK);
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK(pA != pB);
    RedGpuSurfaceDesc kDesc;
    memset(&kDesc, 0xA5, sizeof(kDesc));
    CHECK(kNull.GetDesc(pA, &kDesc) == RED_OK);
    CHECK(kDesc.Width == 128);
    CHECK(kDesc.Height == 128);
    CHECK(kDesc.Format == RED_FMT_A8R8G8B8);
    CHECK(kDesc.Type == RED_RTYPE_SURFACE);
    CHECK(kDesc.Usage == 0);
    CHECK((unsigned long)kDesc.Pool == 0);
    CHECK(kDesc.MultiSampleType == RED_MULTISAMPLE_NONE);
    CHECK(kDesc.MultiSampleQuality == 0);
    kNull.Release(pA);
    kNull.Release(pB);
}

TEST_CASE_NAMED(FBackendNullTest17, "Unit::BackendNull::back buffer and depth surface and surface level are new surfaces",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuSurface* pBack = 0;
    RedGpuSurface* pDepth = 0;
    RedGpuSurface* pLevel = 0;
    CHECK(kNull.GetBackBuffer(0, 0, 0, &pBack) == RED_OK);
    CHECK(kNull.GetDepthStencilSurface(&pDepth) == RED_OK);
    RedGpuTexture* pTexture = 0;
    REQUIRE(kNull.CreateTexture(16, 16, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_OK);
    CHECK(kNull.GetSurfaceLevel(pTexture, 0, &pLevel) == RED_OK);
    REQUIRE(pBack != nullptr);
    REQUIRE(pDepth != nullptr);
    REQUIRE(pLevel != nullptr);
    CHECK(pBack != pDepth);
    CHECK(pLevel != pBack);
    CHECK(BlockSize(kHeap, pBack) != 0);
    CHECK(BlockSize(kHeap, pDepth) != 0);
    CHECK(BlockSize(kHeap, pLevel) != 0);
    kNull.Release(pBack);
    kNull.Release(pDepth);
    kNull.Release(pLevel);
    kNull.Release(pTexture);
}

TEST_CASE_NAMED(FBackendNullTest18, "Unit::BackendNull::surface locks fail and write nothing", "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuSurface* pSurface = 0;
    REQUIRE(kNull.GetRenderTarget(0, &pSurface) == RED_OK);
    RedGpuLockedRect kRect = { 0x5A5A, kpSentinel };
    CHECK(kNull.LockRect(pSurface, &kRect, RED_LOCK_READONLY) == RED_ERR_INVALIDCALL);
    CHECK(kRect.Pitch == 0x5A5A);
    CHECK(kRect.pBits == kpSentinel);
    kNull.Release(pSurface);
}

TEST_CASE_NAMED(FBackendNullTest19, "Unit::BackendNull::AddRef and Release return 0 and free at reference count 0",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuTexture* pTexture = 0;
    REQUIRE(kNull.CreateTexture(16, 16, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_OK);
    CHECK(kNull.AddRef(pTexture) == 0);
    CHECK(kNull.Release(pTexture) == 0);
    CHECK(BlockSize(kHeap, pTexture) != 0);
    CHECK(kNull.Release(pTexture) == 0);
    CHECK(BlockSize(kHeap, pTexture) == 0);

    RedGpuSurface* pSurface = 0;
    REQUIRE(kNull.GetRenderTarget(0, &pSurface) == RED_OK);
    CHECK(kNull.AddRef(pSurface) == 0);
    CHECK(kNull.Release(pSurface) == 0);
    CHECK(BlockSize(kHeap, pSurface) != 0);
    CHECK(kNull.Release(pSurface) == 0);
    CHECK(BlockSize(kHeap, pSurface) == 0);

    RedGpuCubeTexture* pCube = 0;
    REQUIRE(kNull.CreateCubeTexture(4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_OK);
    CHECK(kNull.Release(pCube) == 0);
    CHECK(BlockSize(kHeap, pCube) == 0);
    RedGpuVolumeTexture* pVolume = 0;
    REQUIRE(kNull.CreateVolumeTexture(4, 4, 4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) == RED_OK);
    CHECK(kNull.Release(pVolume) == 0);
    CHECK(BlockSize(kHeap, pVolume) == 0);
    RedGpuVertexBuffer* pVertex = 0;
    REQUIRE(kNull.CreateVertexBuffer(64, 0, 0, RED_POOL_MANAGED, &pVertex) == RED_OK);
    CHECK(kNull.Release(pVertex) == 0);
    CHECK(BlockSize(kHeap, pVertex) == 0);
    RedGpuIndexBuffer* pIndex = 0;
    REQUIRE(kNull.CreateIndexBuffer(64, 0, RED_FMT_INDEX16, RED_POOL_MANAGED, &pIndex) == RED_OK);
    CHECK(kNull.Release(pIndex) == 0);
    CHECK(BlockSize(kHeap, pIndex) == 0);
    CHECK(kNull.AddRef() == 0);
    CHECK(kNull.Release() == 0);
}

TEST_CASE_NAMED(FBackendNullTest20, "Unit::BackendNull::swap chain gives new back buffers and releases to 0",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    kParams.BackBufferWidth = 320;
    kParams.BackBufferHeight = 200;
    RedGpuSwapChain* pChain = 0;
    CHECK(kNull.CreateAdditionalSwapChain(0, &pChain) == RED_ERR_INVALIDCALL);
    CHECK(kNull.CreateAdditionalSwapChain(&kParams, 0) == RED_ERR_INVALIDCALL);
    CHECK(pChain == nullptr);
    CHECK(kNull.CreateAdditionalSwapChain(&kParams, &pChain) == RED_OK);
    REQUIRE(pChain != nullptr);
    RedGpuSurface* pSurface = 0;
    CHECK(kNull.GetBackBuffer(pChain, 0, 0) == RED_ERR_INVALIDCALL);
    CHECK(kNull.GetBackBuffer(pChain, 0, &pSurface) == RED_OK);
    REQUIRE(pSurface != nullptr);
    kNull.Release(pSurface);
    const bool bSaved = g_bNoWait;
    g_bNoWait = true;
    CHECK(kNull.Present(pChain) == RED_OK);
    g_bNoWait = bSaved;
    CHECK(kNull.Release(pChain) == 0);
    CHECK(BlockSize(kHeap, pChain) == 0);
}

TEST_CASE_NAMED(FBackendNullTest21, "Unit::BackendNull::interface and device live from Create to Destroy",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    CHECK(!kNull.HasInterface());
    CHECK(!kNull.HasDevice());
    CHECK(kNull.Create());
    CHECK(kNull.HasInterface());
    CHECK(!kNull.HasDevice());
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    CHECK(kNull.CreateDevice(0, 0, false, &kParams) == RED_OK);
    CHECK(kNull.HasDevice());
    kNull.Destroy();
    CHECK(!kNull.HasInterface());
    CHECK(!kNull.HasDevice());
}

TEST_CASE_NAMED(FBackendNullTest22, "Unit::BackendNull::the save state is never created", "[EngineFilter]")
{
    RedBackendNull kNull;
    CHECK(kNull.CreateSaveState() == RED_E_FAIL);
    CHECK(!kNull.HasSaveState());
    kNull.ReleaseSaveState();
    CHECK(!kNull.HasSaveState());
}

TEST_CASE_NAMED(FBackendNullTest23, "Unit::BackendNull::every other device call succeeds", "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    const bool bSaved = g_bNoWait;
    g_bNoWait = true;
    RedGpuMatrix kMatrix;
    memset(&kMatrix, 0, sizeof(kMatrix));
    RedGpuMaterial kMaterial;
    memset(&kMaterial, 0, sizeof(kMaterial));
    RedGpuViewport kViewport = { 0, 0, 640, 480, 0.0f, 1.0f };
    const float afConstants[8] = { 0 };
    RedGpuSurface* pSurface = 0;
    REQUIRE(kNull.GetRenderTarget(0, &pSurface) == RED_OK);
    CHECK(kNull.SetRenderState(7, 1) == RED_OK);
    CHECK(kNull.SetTextureStageState(0, 1, 2) == RED_OK);
    CHECK(kNull.SetSamplerState(0, 5, 2) == RED_OK);
    CHECK(kNull.SetTexture(0, 0) == RED_OK);
    CHECK(kNull.SetTransform(256, &kMatrix) == RED_OK);
    CHECK(kNull.SetMaterial(&kMaterial) == RED_OK);
    CHECK(kNull.SetFVF(0x142) == RED_OK);
    CHECK(kNull.SetVertexShader(0) == RED_OK);
    CHECK(kNull.SetPixelShader(0) == RED_OK);
    CHECK(kNull.SetVertexDeclaration(0) == RED_OK);
    CHECK(kNull.SetVertexShaderConstantF(0, afConstants, 2) == RED_OK);
    CHECK(kNull.SetPixelShaderConstantF(0, afConstants, 2) == RED_OK);
    CHECK(kNull.SetStreamSource(0, 0, 0, 32) == RED_OK);
    CHECK(kNull.SetIndices(0) == RED_OK);
    CHECK(kNull.SetViewport(&kViewport) == RED_OK);
    CHECK(kNull.SetRenderTarget(0, pSurface) == RED_OK);
    CHECK(kNull.SetDepthStencilSurface(pSurface) == RED_OK);
    CHECK(kNull.StretchRect(pSurface, 0, pSurface, 0, 2) == RED_OK);
    CHECK(kNull.ColorFill(pSurface, 0, 0) == RED_OK);
    CHECK(kNull.DrawPrimitive(RED_PT_TRIANGLESTRIP, 0, 2) == RED_OK);
    CHECK(kNull.DrawIndexedPrimitive(RED_PT_TRIANGLELIST, 0, 0, 4, 0, 2) == RED_OK);
    CHECK(kNull.DrawPrimitiveUP(RED_PT_TRIANGLESTRIP, 2, afConstants, 8) == RED_OK);
    CHECK(kNull.Clear(RED_CLEAR_TARGET | RED_CLEAR_ZBUFFER | RED_CLEAR_STENCIL, 0xFF000000UL, 1.0f, 0) == RED_OK);
    CHECK(kNull.TestCooperativeLevel() == RED_OK);
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    CHECK(kNull.Reset(&kParams) == RED_OK);
    CHECK(kNull.Present() == RED_OK);
    CHECK(kNull.BeginScene() == RED_OK);
    CHECK(kNull.EndScene() == RED_OK);
    CHECK(kNull.SetCursor(pSurface, 0, 0) == RED_OK);
    CHECK(kNull.SaveState() == RED_OK);
    CHECK(kNull.RestoreState() == RED_OK);
    RedGammaRamp kRamp;
    memset(&kRamp, 0, sizeof(kRamp));
    kNull.SetGammaRamp(0, 0, &kRamp);
    CHECK(kNull.Issue(0, 2) == RED_OK);
    CHECK(kNull.IsEventDone(0, false) == RED_OK);
    CHECK(kNull.Release((RedGpuQuery*)0) == 0);
    CHECK(kNull.Release((RedGpuVertexShader*)0) == 0);
    g_bNoWait = bSaved;
    kNull.Release(pSurface);
}

TEST_CASE_NAMED(FBackendNullTest24, "Unit::BackendNull::calls left to d3dx or a real device fail and write nothing",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    unsigned int uiWidth = 0xA5A5A5A5U;
    RedFormat eFormat = RED_FMT_R5G6B5;
    CHECK(kNull.CheckTextureRequirements(&uiWidth, &uiWidth, &uiWidth, 0, &eFormat, RED_POOL_MANAGED) ==
          RED_ERR_INVALIDCALL);
    CHECK(uiWidth == 0xA5A5A5A5U);
    CHECK(eFormat == RED_FMT_R5G6B5);
    CHECK(kNull.LoadSurfaceFromSurface(0, 0) == RED_ERR_INVALIDCALL);
    RedLockedImage kImage;
    memset(&kImage, 0xA5, sizeof(kImage));
    kNull.LockScreenImage(kImage);
    CHECK(kImage.pBits == nullptr);
    CHECK(kImage.iPitch == 0);
    CHECK(kImage.uiWidth == 0);
    CHECK(kImage.uiHeight == 0);
    CHECK(kImage.pSurface == nullptr);
    kNull.UnlockScreenImage(kImage);
}

TEST_CASE_NAMED(FBackendNullTest25, "Unit::BackendNull::hook CreatePixelShader sees the code and decides the shader object",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    static const unsigned long kaulCode[] = { 0xFFFF0300UL, 0x0000FFFFUL };
    RedGpuPixelShader* pShader = Sentinel<RedGpuPixelShader>();
    CHECK(kNull.CreatePixelShader(kaulCode, &pShader) == RED_OK);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.pulFunction == kaulCode);
    CHECK(pShader == Sentinel<RedGpuPixelShader>());
    kHooks.bAnswer = true;
    CHECK(kNull.CreatePixelShader(kaulCode, &pShader) == RED_OK);
    CHECK(kHooks.iCalls == 2);
    REQUIRE(pShader != Sentinel<RedGpuPixelShader>());
    REQUIRE(pShader != nullptr);
    CHECK(BlockSize(kHeap, pShader) != 0);
    CHECK(kNull.Release(pShader) == 0);
    CHECK(BlockSize(kHeap, pShader) == 0);
}

TEST_CASE_NAMED(FBackendNullTest26, "Unit::BackendNull::hook CreateSaveState decides the save state", "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    CHECK(kNull.CreateSaveState() == RED_E_FAIL);
    CHECK(kHooks.iCalls == 1);
    CHECK(!kNull.HasSaveState());
    kHooks.bAnswer = true;
    CHECK(kNull.CreateSaveState() == RED_OK);
    CHECK(kHooks.iCalls == 2);
    CHECK(kNull.HasSaveState());
    CHECK(kNull.SaveState() == RED_OK);
    CHECK(kNull.RestoreState() == RED_OK);
    kNull.ReleaseSaveState();
    CHECK(!kNull.HasSaveState());
}

TEST_CASE_NAMED(FBackendNullTest27, "Unit::BackendNull::hook CreateTexture sees the arguments and its failure writes a null texture",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    kHooks.lAnswer = RED_ERR_OUTOFVIDEOMEMORY;
    RedGpuTexture* pTexture = Sentinel<RedGpuTexture>();
    CHECK(kNull.CreateTexture(64, 32, 3, RED_USAGE_RENDERTARGET, RED_FMT_A8R8G8B8, RED_POOL_DEFAULT, &pTexture) ==
          RED_ERR_OUTOFVIDEOMEMORY);
    CHECK(pTexture == nullptr);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.uiA == 64);
    CHECK(kHooks.uiB == 32);
    CHECK(kHooks.uiC == 3);
    CHECK(kHooks.ulA == RED_USAGE_RENDERTARGET);
    CHECK(kHooks.eFormat == RED_FMT_A8R8G8B8);
    CHECK(kHooks.ePool == RED_POOL_DEFAULT);
}

TEST_CASE_NAMED(FBackendNullTest28, "Unit::BackendNull::hook TextureCreated sees the new texture and its arguments",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuTexture* pTexture = 0;
    CHECK(kNull.CreateTexture(48, 16, 1, RED_USAGE_RENDERTARGET, RED_FMT_X8R8G8B8, RED_POOL_DEFAULT, &pTexture) ==
          RED_OK);
    REQUIRE(pTexture != nullptr);
    CHECK(kHooks.iCalls == 2);
    CHECK(kHooks.pTexture == pTexture);
    CHECK(kHooks.uiA == 48);
    CHECK(kHooks.uiB == 16);
    CHECK(kHooks.ulA == RED_USAGE_RENDERTARGET);
    CHECK(kHooks.ePool == RED_POOL_DEFAULT);
    kNull.Release(pTexture);
}

TEST_CASE_NAMED(FBackendNullTest29, "Unit::BackendNull::hook TextureReleased sees a 2D texture at its last release only",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    RedGpuTexture* pTexture = 0;
    REQUIRE(kNull.CreateTexture(16, 16, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_OK);
    RedGpuCubeTexture* pCube = 0;
    REQUIRE(kNull.CreateCubeTexture(4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_OK);
    kNull.SetHooks(&kHooks);
    kNull.AddRef(pTexture);
    kNull.Release(pTexture);
    CHECK(kHooks.iCalls == 0);
    kNull.Release(pCube);
    CHECK(kHooks.iCalls == 0);
    kNull.Release(pTexture);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.pTexture == pTexture);
    CHECK(BlockSize(kHeap, pTexture) == 0);
}

TEST_CASE_NAMED(FBackendNullTest30, "Unit::BackendNull::hook GetBackBuffer sees the arguments and gives a tracked surface",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuSurface* pSurface = 0;
    CHECK(kNull.GetBackBuffer(2, 1, 3, &pSurface) == RED_OK);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.uiA == 2);
    CHECK(kHooks.uiB == 1);
    CHECK(kHooks.ulA == 3);
    REQUIRE(pSurface != nullptr);
    CHECK(BlockSize(kHeap, pSurface) != 0);
    kNull.Release(pSurface);
    RedNullSurface kTracked;
    kTracked.bTracked = true;
    kTracked.iRefCount = 2;
    kHooks.pSurfaceAnswer = &kTracked;
    CHECK(kNull.GetBackBuffer(0, 0, 0, &pSurface) == RED_OK);
    CHECK(pSurface == reinterpret_cast<RedGpuSurface*>(&kTracked));
    CHECK(kNull.Release(pSurface) == 0);
    CHECK(kTracked.iRefCount == 1);
}

TEST_CASE_NAMED(FBackendNullTest31, "Unit::BackendNull::hook GetDepthStencilSurface gives a tracked surface",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuSurface* pSurface = 0;
    CHECK(kNull.GetDepthStencilSurface(&pSurface) == RED_OK);
    CHECK(kHooks.iCalls == 1);
    REQUIRE(pSurface != nullptr);
    CHECK(BlockSize(kHeap, pSurface) != 0);
    kNull.Release(pSurface);
    RedNullSurface kTracked;
    kTracked.bTracked = true;
    kHooks.pSurfaceAnswer = &kTracked;
    CHECK(kNull.GetDepthStencilSurface(&pSurface) == RED_OK);
    CHECK(kHooks.iCalls == 2);
    CHECK(pSurface == reinterpret_cast<RedGpuSurface*>(&kTracked));
}

TEST_CASE_NAMED(FBackendNullTest32, "Unit::BackendNull::hook GetCaps sees the written caps last", "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuCaps kCaps;
    memset(&kCaps, 0, sizeof(kCaps));
    CHECK(kNull.GetCaps(kCaps) == RED_OK);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.uiA == 256);
    CHECK(kCaps.MaxVertexShaderConst == 64);
    CHECK(kCaps.VertexShaderVersion == RED_VS_VERSION_3_0);
}

TEST_CASE_NAMED(FBackendNullTest33, "Unit::BackendNull::hook Present answers the present", "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    const bool bSaved = g_bNoWait;
    g_bNoWait = true;
    kHooks.lAnswer = RED_ERR_INVALIDCALL;
    CHECK(kNull.Present() == RED_ERR_INVALIDCALL);
    CHECK(kHooks.iCalls == 1);
    g_bNoWait = bSaved;
}

TEST_CASE_NAMED(FBackendNullTest34, "Unit::BackendNull::hook Reset sees the parameters and answers the reset",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    kHooks.lAnswer = RED_ERR_DEVICELOST;
    CHECK(kNull.Reset(&kParams) == RED_ERR_DEVICELOST);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.pParams == &kParams);
}

TEST_CASE_NAMED(FBackendNullTest35, "Unit::BackendNull::hook TestCooperativeLevel answers the poll", "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    kHooks.lAnswer = RED_ERR_DEVICENOTRESET;
    CHECK(kNull.TestCooperativeLevel() == RED_ERR_DEVICENOTRESET);
    CHECK(kHooks.iCalls == 1);
}

TEST_CASE_NAMED(FBackendNullTest36, "Unit::BackendNull::hook SetGammaRamp sees the arguments", "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGammaRamp kRamp;
    memset(&kRamp, 0, sizeof(kRamp));
    kNull.SetGammaRamp(1, 4, &kRamp);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.uiA == 1);
    CHECK(kHooks.ulA == 4);
    CHECK(kHooks.pRamp == &kRamp);
}

TEST_CASE_NAMED(FBackendNullTest37, "Unit::BackendNull::hook DrawPrimitiveUP sees the arguments", "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    const float afVertices[8] = { 0 };
    CHECK(kNull.DrawPrimitiveUP(RED_PT_TRIANGLESTRIP, 2, afVertices, 8) == RED_OK);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.ulA == RED_PT_TRIANGLESTRIP);
    CHECK(kHooks.uiA == 2);
    CHECK(kHooks.pData == afVertices);
    CHECK(kHooks.uiB == 8);
}

TEST_CASE_NAMED(FBackendNullTest38, "Unit::BackendNull::hook StretchRect sees the arguments and answers the copy",
                "[EngineFilter]")
{
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    const RedGpuRect kSource = { 0, 0, 4, 4 };
    const RedGpuRect kDest = { 0, 0, 8, 8 };
    RedGpuSurface* pSource = Sentinel<RedGpuSurface>();
    RedGpuSurface* pDest = (RedGpuSurface*)&kDest;
    kHooks.lAnswer = RED_ERR_INVALIDCALL;
    CHECK(kNull.StretchRect(pSource, &kSource, pDest, &kDest, RED_TEXF_LINEAR) == RED_ERR_INVALIDCALL);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.pSourceSurface == pSource);
    CHECK(kHooks.pSourceRect == &kSource);
    CHECK(kHooks.pDestSurface == pDest);
    CHECK(kHooks.pDestRect == &kDest);
    CHECK(kHooks.ulA == RED_TEXF_LINEAR);
}

TEST_CASE_NAMED(FBackendNullTest39, "Unit::BackendNull::hook SwapChainCreated sees the chain size", "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    kParams.BackBufferWidth = 320;
    kParams.BackBufferHeight = 200;
    RedGpuSwapChain* pChain = 0;
    CHECK(kNull.CreateAdditionalSwapChain(0, &pChain) == RED_ERR_INVALIDCALL);
    CHECK(kHooks.iCalls == 0);
    CHECK(kNull.CreateAdditionalSwapChain(&kParams, &pChain) == RED_OK);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.uiA == 320);
    CHECK(kHooks.uiB == 200);
    kNull.SetHooks(0);
    kNull.Release(pChain);
}

TEST_CASE_NAMED(FBackendNullTest40, "Unit::BackendNull::hook SwapChainPresented sees the chain size and present count",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    kParams.BackBufferWidth = 640;
    kParams.BackBufferHeight = 480;
    RedGpuSwapChain* pChain = 0;
    REQUIRE(kNull.CreateAdditionalSwapChain(&kParams, &pChain) == RED_OK);
    kNull.SetHooks(&kHooks);
    const bool bSaved = g_bNoWait;
    g_bNoWait = true;
    CHECK(kNull.Present(pChain) == RED_OK);
    CHECK(kHooks.iCalls == 1);
    CHECK(kHooks.uiA == 640);
    CHECK(kHooks.uiB == 480);
    CHECK(kHooks.uiC == 1);
    CHECK(kNull.Present(pChain) == RED_OK);
    CHECK(kHooks.uiC == 2);
    g_bNoWait = bSaved;
    kNull.SetHooks(0);
    kNull.Release(pChain);
}

TEST_CASE_NAMED(FBackendNullTest41, "Unit::BackendNull::hook SwapChainReleased sees the release that frees the chain",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    RedGpuPresentParams kParams;
    memset(&kParams, 0, sizeof(kParams));
    RedGpuSwapChain* pChain = 0;
    REQUIRE(kNull.CreateAdditionalSwapChain(&kParams, &pChain) == RED_OK);
    kNull.SetHooks(&kHooks);
    CHECK(kNull.Release(pChain) == 0);
    CHECK(kHooks.iCalls == 1);
    CHECK(BlockSize(kHeap, pChain) == 0);
}

TEST_CASE_NAMED(FBackendNullTest42, "Unit::BackendNull::creates beyond the reported 2048 caps fail and write a null texture",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuTexture* pTexture = Sentinel<RedGpuTexture>();
    CHECK(kNull.CreateTexture(32768, 32768, 16, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) ==
          RED_ERR_INVALIDCALL);
    CHECK(pTexture == nullptr);
    pTexture = Sentinel<RedGpuTexture>();
    CHECK(kNull.CreateTexture(2049, 1, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_ERR_INVALIDCALL);
    CHECK(pTexture == nullptr);
    CHECK(kNull.CreateTexture(1, 2049, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_ERR_INVALIDCALL);
    CHECK(kNull.CreateTexture(0, 16, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_ERR_INVALIDCALL);
    CHECK(kHooks.iCalls == 0);
    REQUIRE(kNull.CreateTexture(2048, 2048, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_OK);
    REQUIRE(pTexture != nullptr);
    kNull.SetHooks(0);
    kNull.Release(pTexture);

    RedGpuCubeTexture* pCube = Sentinel<RedGpuCubeTexture>();
    CHECK(kNull.CreateCubeTexture(4096, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_ERR_INVALIDCALL);
    CHECK(pCube == nullptr);
    CHECK(kNull.CreateCubeTexture(0, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_ERR_INVALIDCALL);
    pCube = Sentinel<RedGpuCubeTexture>();
    CHECK(kNull.CreateCubeTexture(2048, 0x10000, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) ==
          RED_ERR_OUTOFVIDEOMEMORY);
    CHECK(pCube == nullptr);
    REQUIRE(kNull.CreateCubeTexture(2048, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_OK);
    REQUIRE(pCube != nullptr);
    kNull.Release(pCube);

    RedGpuVolumeTexture* pVolume = Sentinel<RedGpuVolumeTexture>();
    CHECK(kNull.CreateVolumeTexture(4096, 4, 4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) ==
          RED_ERR_INVALIDCALL);
    CHECK(pVolume == nullptr);
    CHECK(kNull.CreateVolumeTexture(4, 4, 2049, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) ==
          RED_ERR_INVALIDCALL);
    pVolume = Sentinel<RedGpuVolumeTexture>();
    CHECK(kNull.CreateVolumeTexture(1024, 1024, 1024, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) ==
          RED_ERR_OUTOFVIDEOMEMORY);
    CHECK(pVolume == nullptr);
    REQUIRE(kNull.CreateVolumeTexture(2048, 2048, 1, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) == RED_OK);
    REQUIRE(pVolume != nullptr);
    kNull.Release(pVolume);
}

TEST_CASE_NAMED(FBackendNullTest43, "Unit::BackendNull::a lock with no bytes to back it fails and writes nothing",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuCubeTexture* pCube = 0;
    REQUIRE(kNull.CreateCubeTexture(8, 0, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_OK);
    RedGpuLockedRect kRect = { 0x5A5A, kpSentinel };
    CHECK(kNull.LockRect(pCube, 0, 0, &kRect, 0) == RED_ERR_INVALIDCALL);
    CHECK(kRect.Pitch == 0x5A5A);
    CHECK(kRect.pBits == kpSentinel);
    kNull.Release(pCube);
    RedGpuVolumeTexture* pVolume = 0;
    REQUIRE(kNull.CreateVolumeTexture(4, 4, 4, 0, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) == RED_OK);
    RedGpuLockedBox kBox = { 0x5A5A, 0x5A5A, kpSentinel };
    CHECK(kNull.LockBox(pVolume, 0, &kBox, 0) == RED_ERR_INVALIDCALL);
    CHECK(kBox.RowPitch == 0x5A5A);
    CHECK(kBox.SlicePitch == 0x5A5A);
    CHECK(kBox.pBits == kpSentinel);
    kNull.Release(pVolume);
}
