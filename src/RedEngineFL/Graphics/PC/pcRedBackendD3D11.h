#ifndef SWBF2_GRAPHICS_PC_PCREDBACKENDD3D11_H
#define SWBF2_GRAPHICS_PC_PCREDBACKENDD3D11_H

#include "pcRedBackend.h"

struct IDXGIFactory1;
struct IDXGIAdapter1;
struct IDXGIOutput;
struct IDXGISwapChain1;
struct ID3D11Device;
struct ID3D11Device1;
struct ID3D11DeviceContext;
struct ID3D11DeviceContext1;
struct ID3D11InfoQueue;
struct ID3D11Resource;
struct ID3D11Texture2D;
struct ID3D11RenderTargetView;
struct ID3D11ShaderResourceView;
struct ID3D11DepthStencilView;

struct RedD3D11Surface;

struct RedD3D11Texture
{
    int iRefCount;
    RedResourceType eType;
    RedFormat eFormat;
    unsigned long ulUsage;
    RedPool ePool;
    unsigned int uiWidth;
    unsigned int uiHeight;
    unsigned int uiDepth;
    unsigned int uiLevels;
    unsigned int uiFaces;
    int iDxgiFormat;
    bool bConvert;
    bool bStaging;
    ID3D11Resource* pResource;
    ID3D11ShaderResourceView* pSrv;
    void** ppLock;
    unsigned char* pucLevelState;
    RedD3D11Surface** ppSurface;
};

struct RedD3D11Surface
{
    int iRefCount;
    bool bEmbedded;
    bool bMapped;
    RedD3D11Texture* pOwner;
    unsigned int uiLevel;
    unsigned int uiFace;
    ID3D11Texture2D* pTexture;
    ID3D11RenderTargetView* pRtv;
    ID3D11ShaderResourceView* pSrv;
    ID3D11DepthStencilView* pDsv;
    RedGpuSurfaceDesc kDesc;
};

namespace pcShaderPrograms
{
struct ProgramT;
}

struct ID3D11Buffer;
struct ID3D11Query;
struct ID3D11VertexShader;
struct ID3D11PixelShader;
struct ID3D11InputLayout;
struct ID3D11DeviceChild;
struct ID3D11BlendState;
struct ID3D11DepthStencilState;
struct ID3D11RasterizerState;
struct ID3D11SamplerState;

struct RedD3D11Shader
{
    int iRefCount;
    const pcShaderPrograms::ProgramT* pRow;
    ID3D11VertexShader* pVertex;
    ID3D11VertexShader* pVertexInt;
    ID3D11VertexShader* pVertexIntTex;
    ID3D11PixelShader* pPixel;
    unsigned int uiSamplerTypes;
};

struct RedD3D11Range
{
    unsigned int uiOffset;
    unsigned int uiSize;
    void* pData;
};

struct RedD3D11Buffer
{
    int iRefCount;
    bool bDynamic;
    unsigned int uiLength;
    ID3D11Buffer* pBuffer;
    int iLocks;
    unsigned char* pucMapped;
    RedD3D11Range* pRanges;
    unsigned int uiRanges;
    unsigned int uiRangeCapacity;
};

struct RedD3D11Layout
{
    const void* pProgram;
    ID3D11InputLayout* pLayout;
};

struct RedD3D11Decl
{
    int iRefCount;
    bool bIntVariant;
    bool bIntTexCoord;
    unsigned int uiElements;
    RedGpuVertexElement akElement[64];
    int aiFormat[64];
    RedD3D11Layout* pLayouts;
    unsigned int uiLayouts;
    unsigned int uiLayoutCapacity;
};

struct RedD3D11StateEntry
{
    unsigned long long aullKey[2];
    ID3D11DeviceChild* pState;
};

struct RedD3D11StateCache
{
    RedD3D11StateEntry* pEntries;
    unsigned int uiCapacity;
    unsigned int uiCount;
};

struct RedD3D11Query
{
    int iRefCount;
    bool bOcclusion;
    int iState;
    unsigned long long ullResult;
    ID3D11Query* pQuery;
};

struct RedD3D11SaveState;
struct D3D11_VIEWPORT;

struct RedD3D11Adapter
{
    IDXGIAdapter1* pAdapter;
    IDXGIOutput* pOutput;
    RedGpuDisplayMode* pModes;
    unsigned int uiModes;
    bool bModes;
};

struct RedD3D11Chain
{
    unsigned int uiWidth;
    unsigned int uiHeight;
};

struct RedD3D11Stream
{
    RedGpuVertexBuffer* pBuffer;
    unsigned int uiOffset;
    unsigned int uiStride;
};

typedef void (*RedOverlayFn)(void* pUser, ID3D11Device1* pDevice, ID3D11DeviceContext1* pContext,
                             ID3D11RenderTargetView* pTarget, unsigned int uiWidth, unsigned int uiHeight);
typedef bool (*RedOverlayActiveFn)(void* pUser);
typedef bool (*RedHudPassFn)(void* pUser, ID3D11Device1* pDevice, ID3D11DeviceContext1* pContext,
                             ID3D11RenderTargetView* pTarget, unsigned int uiWidth, unsigned int uiHeight);
typedef void (*RedHudFallbackFn)(void* pUser);

class RedBackendD3D11 : public RedBackend
{
public:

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

    void SetOverlay(RedOverlayFn pfnOverlay, RedOverlayActiveFn pfnActive, void* pUser);
    void SetHudPass(RedHudPassFn pfnPass, RedHudFallbackFn pfnFallback, void* pUser);
    long RunHudPass();
    void RequestChainImage();
    void LockChainImage(RedLockedImage& rImage);
    long ReadBuffer(RedGpuVertexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void* pOut);
    ID3D11Device* GetDevice() const { return m_pDevice; }

private:

    void HoldSurface(RedGpuSurface* pSurface);
    void DropSurface(RedGpuSurface* pSurface);
    void DropShaders();
    void DropTextures();
    void DropBuffers();
    long NewBuffer(unsigned int uiLength, unsigned long ulUsage, bool bIndex, RedD3D11Buffer** ppBuffer);
    long LockBuffer(RedD3D11Buffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                    unsigned long ulFlags);
    long UnlockBuffer(RedD3D11Buffer* pBuffer);
    RedD3D11Shader* NewShader(const unsigned long* pulFunction, bool bVertex);
    void AbandonQuery(RedD3D11Query* pQuery);
    bool FirstRefusal(unsigned int uiKey);
    bool FirstRefusedShader(const void* pKey);
    void ReadFormatSupport();
    bool MapFormat(RedFormat eFormat, unsigned int uiNeed, int& riDxgi, bool& rbConvert);
    bool Supports(int iDxgi, unsigned int uiNeed);
    ID3D11Device* FormatDevice(unsigned int uiAdapter);
    long NewTexture(RedResourceType eType, unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                    unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                    RedD3D11Texture** ppTexture);
    long LockLevel(RedD3D11Texture* pTexture, unsigned int uiFace, unsigned int uiLevel, void** ppBits,
                   int* piRowPitch, int* piSlicePitch, bool bRead);
    long UnlockLevel(RedD3D11Texture* pTexture, unsigned int uiFace, unsigned int uiLevel);
    long ReadLevel(RedD3D11Texture* pTexture, unsigned int uiSub, unsigned int uiLevel, unsigned char* pucOut,
                   unsigned int uiPitch, unsigned int uiRows, unsigned int uiSlices);
    bool LoadModes(unsigned int uiAdapter);
    void FillCaps(unsigned int uiAdapter, RedGpuCaps& rCaps);
    long CreateTargets(RedGpuPresentParams* pParams);
    void ReleaseTargets();
    void DropChainSurface();
    long ResizeChain(unsigned int uiWidth, unsigned int uiHeight);
    long SizeChain(unsigned int uiWidth, unsigned int uiHeight);
    long BuildChainSurface();
    long PresentChain();
    long RunOverlay();
    bool CopyToStaging(ID3D11Texture2D* pSource, ID3D11Texture2D*& rpRead);
    void MapStaging(ID3D11Texture2D* pRead, RedLockedImage& rImage);
    long CheckRemoved(long hr);
    void ApplyParams(const RedGpuPresentParams* pParams);
    void ResetShadow();
    void FullViewport(RedGpuSurface* pSurface);
    void ApplyViewport();
    void DrainInfoQueue();
    void DestroyDevice();
    void MarkAllDirty();
    long CreateDrawObjects();
    void ReleaseDrawObjects();
    ID3D11BlendState* BlendState();
    ID3D11DepthStencilState* DepthState();
    ID3D11RasterizerState* RasterState();
    ID3D11SamplerState* SamplerState(unsigned int uiStage);
    ID3D11InputLayout* InputLayout(RedD3D11Decl* pDecl, const RedD3D11Shader* pShader);
    void FlushTargets();
    bool Flush(unsigned long ulType);
    long DrawFan(unsigned int uiStart, unsigned int uiPrims);
    bool WarnOnce(unsigned int uiBit);
    void* MapConstants(ID3D11Buffer* pBuffer);
    long CreateInternalObjects();
    long CreateEmptyViews();
    ID3D11ShaderResourceView* EmptySrv(unsigned int uiStage);
    ID3D11DepthStencilState* ClearDepthState(bool bDepth, bool bStencil);
    bool WriteInternalConstants(unsigned long ulColor, float fZ, const float* pfTex = 0);
    void DrawInternal(ID3D11PixelShader* pPixel, ID3D11BlendState* pBlend, ID3D11DepthStencilState* pDepth,
                      unsigned int uiStencilRef, const D3D11_VIEWPORT& rViewport, const RedGpuRect& rScissor);
    void UnbindSurfaceSrv(const RedD3D11Surface* pSurface);
    void BindInternalTargets(const RedD3D11Surface* pColor, ID3D11DepthStencilView* pDsv);
    ID3D11ShaderResourceView* SourceView(RedD3D11Surface* pSurface);
    RedD3D11Surface* ResolvedSource(RedD3D11Surface* pSurface);
    long BlitRect(RedD3D11Surface* pSource, const RedGpuRect& rSource, RedD3D11Surface* pDest,
                  const RedGpuRect& rDest, unsigned long ulFilter);
    void CaptureState(RedD3D11SaveState* pState);
    void DropSaveState(RedD3D11SaveState* pState);

    IDXGIFactory1* m_pFactory;
    ID3D11Device* m_pProbe;
    unsigned int m_uiProbeAdapter;
    unsigned int m_auiSupport16[3];
    unsigned int m_auiRefusedFormat[32];
    unsigned int m_uiRefusedFormats;
    const void* m_apRefusedShader[32];
    unsigned int m_uiRefusedShaders;
    unsigned int m_auiRefusedDecl[32];
    unsigned int m_uiRefusedDecls;
    RedD3D11Adapter m_akAdapters[16];
    unsigned int m_uiAdapters;
    ID3D11Device* m_pDevice;
    ID3D11Device1* m_pDevice1;
    ID3D11DeviceContext* m_pContext;
    ID3D11DeviceContext1* m_pContext1;
    IDXGISwapChain1* m_pSwapChain;
    ID3D11InfoQueue* m_pInfoQueue;
    unsigned int m_uiAdapter;
    unsigned int m_uiSyncInterval;
    unsigned int m_uiChainFlags;
    bool m_bTearing;
    bool m_bExclusive;
    bool m_bExclusiveRefused;
    unsigned int m_uiExclusiveW;
    unsigned int m_uiExclusiveH;
    bool m_bRemoved;
    ID3D11Texture2D* m_pChainBuffer;
    RedD3D11Surface m_kBackBuffer;
    RedD3D11Surface m_kAutoDepth;
    RedD3D11Surface m_kResolve;
    ID3D11Texture2D* m_pScreenRead;
    ID3D11Texture2D* m_pChainRead;
    bool m_bChainRequest;
    bool m_bChainReady;
    RedD3D11Chain m_kChain;
    RedD3D11Surface m_kChainSurface;
    RedOverlayFn m_pfnOverlay;
    RedOverlayActiveFn m_pfnOverlayActive;
    void* m_pOverlayUser;
    ID3D11RenderTargetView* m_pOverlayRtv;
    RedHudPassFn m_pfnHudPass;
    RedHudFallbackFn m_pfnHudFallback;
    void* m_pHudPassUser;

    unsigned long m_aulRenderState[256];
    unsigned long m_aulStageState[8][33];
    unsigned long m_aulSamplerState[16][14];
    RedGpuBaseTexture* m_apTexture[16];
    RedD3D11Stream m_akStream[16];
    RedGpuIndexBuffer* m_pIndices;
    RedGpuDecl* m_pDecl;
    RedGpuVertexShader* m_pVertexShader;
    RedGpuPixelShader* m_pPixelShader;
    RedGpuViewport m_kViewport;
    RedGpuSurface* m_pRenderTarget;
    RedGpuSurface* m_pDepthStencil;
    unsigned long m_ulFVF;
    RedGpuMaterial m_kMaterial;
    float m_afVertexConst[256][4];
    float m_afPixelConst[256][4];

    unsigned int m_uiDirty;
    unsigned int m_uiSamplerDirty;
    unsigned int m_uiTextureDirty;
    unsigned int m_uiWarned;
    int m_iTopology;
    RedD3D11StateCache m_kBlendCache;
    RedD3D11StateCache m_kDepthCache;
    RedD3D11StateCache m_kRasterCache;
    RedD3D11StateCache m_kSamplerCache;
    ID3D11Buffer* m_pVertexConst;
    ID3D11Buffer* m_pPixelConst;
    ID3D11Buffer* m_pFill;
    ID3D11Buffer* m_pFanIndices;
    unsigned int m_uiFanPrims;
    ID3D11RenderTargetView* m_pBoundRtv;
    ID3D11DepthStencilView* m_pBoundDsv;
    ID3D11ShaderResourceView* m_apBoundSrv[16];
    ID3D11VertexShader* m_pFillVertex;
    ID3D11PixelShader* m_pFillPixel;
    ID3D11PixelShader* m_pBlitPixel;
    ID3D11VertexShader* m_pXyzrhwVertex;
    ID3D11InputLayout* m_pXyzrhwLayout;
    ID3D11Buffer* m_pInternalConst;
    ID3D11BlendState* m_apInternalBlend[2];
    ID3D11DepthStencilState* m_apClearDepth[4];
    ID3D11RasterizerState* m_pInternalRaster;
    ID3D11SamplerState* m_apBlitSampler[2];
    ID3D11ShaderResourceView* m_apEmptySrv[3];
    RedD3D11Buffer* m_pUpBuffer;
    RedD3D11SaveState* m_pSaveState;
};

RedBackendD3D11& RedGetBackendD3D11();

#endif
