#ifndef SWBF2_GRAPHICS_PC_PCREDBACKENDNULL_H
#define SWBF2_GRAPHICS_PC_PCREDBACKENDNULL_H

#include "pcRedBackend.h"

struct RedNullSurface
{
    constexpr RedNullSurface() : iRefCount(1), bTracked(false) {}

    int iRefCount;
    bool bTracked;
};

class RedBackendNullHooks
{
public:

    constexpr RedBackendNullHooks() {}

    virtual bool CreatePixelShader(const unsigned long*)
    {
        return false;
    }

    virtual bool CreateSaveState()
    {
        return false;
    }

    virtual long CreateTexture(unsigned int, unsigned int, unsigned int, unsigned long, RedFormat, RedPool)
    {
        return RED_OK;
    }

    virtual void TextureCreated(RedGpuTexture*, unsigned int, unsigned int, unsigned long, RedPool) {}

    virtual void TextureReleased(RedGpuTexture*) {}

    virtual RedNullSurface* GetBackBuffer(unsigned int, unsigned int, unsigned long)
    {
        return 0;
    }

    virtual RedNullSurface* GetDepthStencilSurface()
    {
        return 0;
    }

    virtual void GetCaps(RedGpuCaps&) {}

    virtual long Present()
    {
        return RED_OK;
    }

    virtual long Reset(RedGpuPresentParams*)
    {
        return RED_OK;
    }

    virtual long TestCooperativeLevel()
    {
        return RED_OK;
    }

    virtual void SetGammaRamp(unsigned int, unsigned long, const RedGammaRamp*) {}

    virtual void DrawPrimitiveUP(unsigned long, unsigned int, const void*, unsigned int) {}

    virtual long StretchRect(RedGpuSurface*, const RedGpuRect*, RedGpuSurface*, const RedGpuRect*, unsigned long)
    {
        return RED_OK;
    }

    virtual void SwapChainCreated(unsigned int, unsigned int) {}

    virtual void SwapChainPresented(unsigned int, unsigned int, unsigned int) {}

    virtual void SwapChainReleased() {}
};

class RedBackendNull : public RedBackend
{
public:

    constexpr RedBackendNull() : m_bInterface(false), m_bDevice(false), m_bSaveState(false), m_pHooks(0) {}

    void SetHooks(RedBackendNullHooks* pHooks);

    unsigned long AddRef() override;
    unsigned long Release() override;
    unsigned long Release(RedGpuBaseTexture* pTexture) override;

    long SetRenderState(unsigned long ulState, unsigned long ulValue) override;
    long GetRenderState(unsigned long ulState, unsigned long* pulValue) override;
    long SetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long ulValue) override;
    long GetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long* pulValue) override;
    long SetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long ulValue) override;
    long GetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long* pulValue) override;
    long SetTexture(unsigned long ulStage, RedGpuBaseTexture* pTexture) override;
    long GetTexture(unsigned long ulStage, RedGpuBaseTexture** ppTexture) override;
    long SetTransform(unsigned long ulState, const RedGpuMatrix* pMatrix) override;
    long SetMaterial(const RedGpuMaterial* pMaterial) override;
    long SetFVF(unsigned long ulFVF) override;
    long GetFVF(unsigned long* pulFVF) override;
    long SetVertexShader(RedGpuVertexShader* pShader) override;
    long SetPixelShader(RedGpuPixelShader* pShader) override;
    long GetPixelShader(RedGpuPixelShader** ppShader) override;
    long SetVertexDeclaration(RedGpuDecl* pDecl) override;
    long SetVertexShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount) override;
    long SetPixelShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount) override;
    long GetPixelShaderConstantF(unsigned int uiStart, float* pfData, unsigned int uiCount) override;
    long SetStreamSource(unsigned int uiStream, RedGpuVertexBuffer* pBuffer, unsigned int uiOffset,
                         unsigned int uiStride) override;
    long SetIndices(RedGpuIndexBuffer* pBuffer) override;
    long SetViewport(const RedGpuViewport* pViewport) override;
    long GetViewport(RedGpuViewport* pViewport) override;
    long SetRenderTarget(unsigned long ulIndex, RedGpuSurface* pSurface) override;
    long GetRenderTarget(unsigned long ulIndex, RedGpuSurface** ppSurface) override;
    long SetDepthStencilSurface(RedGpuSurface* pSurface) override;
    long GetDepthStencilSurface(RedGpuSurface** ppSurface) override;
    long GetBackBuffer(unsigned int uiSwapChain, unsigned int uiBackBuffer, unsigned long ulType,
                       RedGpuSurface** ppSurface) override;
    long StretchRect(RedGpuSurface* pSource, const RedGpuRect* pSourceRect, RedGpuSurface* pDest,
                     const RedGpuRect* pDestRect, unsigned long ulFilter) override;
    long ColorFill(RedGpuSurface* pSurface, const RedGpuRect* pRect, unsigned long ulColor) override;
    long CreateQuery(unsigned long ulType, RedGpuQuery** ppQuery) override;
    long Issue(RedGpuQuery* pQuery, unsigned long ulFlags) override;
    long GetOcclusionCount(RedGpuQuery* pQuery, unsigned int& ruiCount, bool bFlush) override;
    long IsEventDone(RedGpuQuery* pQuery, bool bFlush) override;
    void SetGammaRamp(unsigned int uiSwapChain, unsigned long ulFlags, const RedGammaRamp* pRamp) override;
    long DrawPrimitive(unsigned long ulType, unsigned int uiStart, unsigned int uiCount) override;
    long DrawIndexedPrimitive(unsigned long ulType, int iBaseVertex, unsigned int uiMinIndex,
                              unsigned int uiNumVertices, unsigned int uiStartIndex,
                              unsigned int uiPrimCount) override;
    long Clear(unsigned long ulFlags, unsigned long ulColor, float fZ, unsigned long ulStencil) override;

    unsigned long AddRef(RedGpuBaseTexture* pTexture) override;
    unsigned long Release(RedGpuSurface* pSurface) override;
    long CreateTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiLevels, unsigned long ulUsage,
                       RedFormat eFormat, RedPool ePool, RedGpuTexture** ppTexture) override;
    long CreateCubeTexture(unsigned int uiEdge, unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat,
                           RedPool ePool, RedGpuCubeTexture** ppTexture) override;
    long CreateVolumeTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                             unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                             RedGpuVolumeTexture** ppTexture) override;
    unsigned long GetLevelCount(RedGpuBaseTexture* pTexture) override;
    RedResourceType GetType(RedGpuBaseTexture* pTexture) override;
    long GetLevelDesc(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc) override;
    long GetLevelDesc(RedGpuCubeTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc) override;
    long GetLevelDesc(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuVolumeDesc* pDesc) override;
    long GetSurfaceLevel(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurface** ppSurface) override;
    long LockRect(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuLockedRect* pRect,
                  unsigned long ulFlags) override;
    long UnlockRect(RedGpuTexture* pTexture, unsigned int uiLevel) override;
    long LockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel, RedGpuLockedRect* pRect,
                  unsigned long ulFlags) override;
    long UnlockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel) override;
    long LockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuLockedBox* pBox,
                 unsigned long ulFlags) override;
    long UnlockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel) override;
    long CreateOffscreenPlainSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat, RedPool ePool,
                                     RedGpuSurface** ppSurface) override;
    long LockRect(RedGpuSurface* pSurface, RedGpuLockedRect* pRect, unsigned long ulFlags) override;
    long UnlockRect(RedGpuSurface* pSurface) override;
    long GetDesc(RedGpuSurface* pSurface, RedGpuSurfaceDesc* pDesc) override;
    long CheckTextureFormat(unsigned long ulUsage, RedFormat eFormat) override;
    long LoadSurfaceFromSurface(RedGpuSurface* pDest, RedGpuSurface* pSource) override;

    long CreateVertexBuffer(unsigned int uiLength, unsigned long ulUsage, unsigned long ulFVF, RedPool ePool,
                            RedGpuVertexBuffer** ppBuffer) override;
    long CreateIndexBuffer(unsigned int uiLength, unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                           RedGpuIndexBuffer** ppBuffer) override;
    long Lock(RedGpuVertexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
              unsigned long ulFlags) override;
    long Unlock(RedGpuVertexBuffer* pBuffer) override;
    long ReadBuffer(RedGpuVertexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void* pOut) override;
    long Lock(RedGpuIndexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
              unsigned long ulFlags) override;
    long Unlock(RedGpuIndexBuffer* pBuffer) override;
    unsigned long Release(RedGpuVertexBuffer* pBuffer) override;
    unsigned long Release(RedGpuIndexBuffer* pBuffer) override;
    long CreateVertexDeclaration(const RedGpuVertexElement* pElements, RedGpuDecl** ppDecl) override;
    unsigned long Release(RedGpuDecl* pDecl) override;
    long CreateVertexShader(const unsigned long* pulFunction, RedGpuVertexShader** ppShader) override;
    unsigned long Release(RedGpuVertexShader* pShader) override;
    long CreatePixelShader(const unsigned long* pulFunction, RedGpuPixelShader** ppShader) override;
    unsigned long Release(RedGpuPixelShader* pShader) override;

    unsigned long AddRef(RedGpuSurface* pSurface) override;
    long CreateDepthStencilSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                   RedMultiSampleType eMultiSample, unsigned long ulQuality, bool bDiscard,
                                   RedGpuSurface** ppSurface) override;
    unsigned long Release(RedGpuQuery* pQuery) override;

    bool Create() override;
    bool HasInterface() override;
    long CreateDevice(unsigned int uiAdapter, void* pWindow, bool bHardwareVertexProcessing,
                      RedGpuPresentParams* pParams) override;
    bool HasDevice() override;
    void Destroy() override;
    unsigned int GetAdapterCount() override;
    long GetAdapterIdentifier(unsigned int uiAdapter, RedGpuAdapterId* pId) override;
    void* GetAdapterMonitor(unsigned int uiAdapter) override;
    long GetAdapterDisplayMode(unsigned int uiAdapter, RedGpuDisplayMode* pMode) override;
    unsigned int GetAdapterModeCount(unsigned int uiAdapter, RedFormat eFormat) override;
    long EnumAdapterModes(unsigned int uiAdapter, RedFormat eFormat, unsigned int uiMode,
                          RedGpuDisplayMode* pMode) override;
    long GetAdapterCaps(unsigned int uiAdapter, RedGpuCaps& rCaps) override;
    long CheckDeviceType(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eBackBufferFormat,
                         bool bWindowed) override;
    long IsFormatSupported(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eTargetFormat,
                           RedFormat eFormat, RedFormatUse eUse) override;
    long CheckMultiSampleType(unsigned int uiAdapter, RedFormat eFormat, bool bWindowed, RedMultiSampleType eType,
                              unsigned long* pulQuality) override;
    long GetCaps(RedGpuCaps& rCaps) override;
    long TestCooperativeLevel() override;
    void SetExclusiveSize(unsigned int uiWidth, unsigned int uiHeight) override;
    long Reset(RedGpuPresentParams* pParams) override;
    long Present() override;
    long BeginScene() override;
    long EndScene() override;
    long CreateAdditionalSwapChain(RedGpuPresentParams* pParams, RedGpuSwapChain** ppChain) override;
    long GetBackBuffer(RedGpuSwapChain* pChain, unsigned int uiBackBuffer, RedGpuSurface** ppSurface) override;
    long Present(RedGpuSwapChain* pChain) override;
    unsigned long Release(RedGpuSwapChain* pChain) override;
    long SetCursor(RedGpuSurface* pSurface, unsigned int uiX, unsigned int uiY) override;
    void LockScreenImage(RedLockedImage& rImage) override;
    void GetScreenImageSize(unsigned int& ruiWidth, unsigned int& ruiHeight) override;
    void UnlockScreenImage(RedLockedImage& rImage) override;
    long CreateSaveState() override;
    bool HasSaveState() override;
    long SaveState() override;
    long RestoreState() override;
    void ReleaseSaveState() override;
    long DrawPrimitiveUP(unsigned long ulType, unsigned int uiCount, const void* pData,
                         unsigned int uiStride) override;

private:

    bool m_bInterface;
    bool m_bDevice;
    bool m_bSaveState;
    RedBackendNullHooks* m_pHooks;
};

RedBackendNull& RedGetBackendNull();

#endif
