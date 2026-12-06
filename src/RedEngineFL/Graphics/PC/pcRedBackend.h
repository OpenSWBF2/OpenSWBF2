#ifndef SWBF2_GRAPHICS_PC_PCREDBACKEND_H
#define SWBF2_GRAPHICS_PC_PCREDBACKEND_H

#include "RedEngineFL/Graphics/RedColor.h"

struct RedGpuBaseTexture
{
};

struct RedGpuTexture : RedGpuBaseTexture
{
};

struct RedGpuCubeTexture : RedGpuBaseTexture
{
};

struct RedGpuVolumeTexture : RedGpuBaseTexture
{
};

struct RedGpuSurface;
struct RedGpuVertexBuffer;
struct RedGpuIndexBuffer;
struct RedGpuDecl;
struct RedGpuVertexShader;
struct RedGpuPixelShader;
struct RedGpuQuery;
struct RedGpuSwapChain;
class RedLockedSurface;

struct RedLockedImage
{
    void* pBits;
    int iPitch;
    unsigned int uiWidth;
    unsigned int uiHeight;
    RedLockedSurface* pSurface;
};

enum RedStatus : long
{
    RED_OK = 0,
    RED_S_FALSE = 1,
    RED_E_FAIL = (long)0x80004005UL,
    RED_E_OUTOFMEMORY = (long)0x8007000EUL,
    RED_ERR_OUTOFVIDEOMEMORY = (long)0x8876017CUL,
    RED_ERR_DEVICELOST = (long)0x88760868UL,
    RED_ERR_DEVICENOTRESET = (long)0x88760869UL,
    RED_ERR_NOTAVAILABLE = (long)0x8876086AUL,
    RED_ERR_INVALIDCALL = (long)0x8876086CUL,
    RED_ERR_DEVICEREMOVED = (long)0x887A0005UL
};

enum RedFormat : int
{
    RED_FMT_A8R8G8B8 = 21,
    RED_FMT_X8R8G8B8 = 22,
    RED_FMT_R5G6B5 = 23,
    RED_FMT_A4R4G4B4 = 26,
    RED_FMT_D24S8 = 75,
    RED_FMT_D16_LOCKABLE = 70,
    RED_FMT_D16 = 80,
    RED_FMT_INDEX16 = 101
};

enum RedMultiSampleType : int
{
    RED_MULTISAMPLE_NONE = 0
};

enum RedPrimitiveType : int
{
    RED_PT_POINTLIST = 1,
    RED_PT_LINELIST = 2,
    RED_PT_LINESTRIP = 3,
    RED_PT_TRIANGLELIST = 4,
    RED_PT_TRIANGLESTRIP = 5,
    RED_PT_TRIANGLEFAN = 6
};

enum RedPool : int
{
    RED_POOL_DEFAULT = 0,
    RED_POOL_MANAGED = 1,
    RED_POOL_SYSTEMMEM = 2,
    RED_POOL_SCRATCH = 3
};

enum RedUsage : unsigned long
{
    RED_USAGE_RENDERTARGET = 0x1,
    RED_USAGE_DEPTHSTENCIL = 0x2,
    RED_USAGE_WRITEONLY = 0x8,
    RED_USAGE_DYNAMIC = 0x200
};

enum RedLock : unsigned long
{
    RED_LOCK_READONLY = 0x10,
    RED_LOCK_NOSYSLOCK = 0x800,
    RED_LOCK_NOOVERWRITE = 0x1000,
    RED_LOCK_DISCARD = 0x2000
};

enum RedClear : unsigned long
{
    RED_CLEAR_TARGET = 0x1,
    RED_CLEAR_ZBUFFER = 0x2,
    RED_CLEAR_STENCIL = 0x4
};

enum RedRenderState : unsigned long
{
    RED_RS_ZENABLE = 7,
    RED_RS_COLORWRITEENABLE = 168
};

enum RedZBufferType : unsigned long
{
    RED_ZB_FALSE = 0,
    RED_ZB_TRUE = 1
};

enum RedColorWrite : unsigned long
{
    RED_COLORWRITEENABLE_ALPHA = 0x8
};

enum RedPresentInterval : unsigned long
{
    RED_PRESENT_INTERVAL_DEFAULT = 0x0,
    RED_PRESENT_INTERVAL_ONE = 0x1,
    RED_PRESENT_INTERVAL_TWO = 0x2,
    RED_PRESENT_INTERVAL_THREE = 0x4,
    RED_PRESENT_INTERVAL_FOUR = 0x8,
    RED_PRESENT_INTERVAL_IMMEDIATE = 0x80000000UL
};

enum RedResourceType : int
{
    RED_RTYPE_SURFACE = 1,
    RED_RTYPE_VOLUME = 2,
    RED_RTYPE_TEXTURE = 3,
    RED_RTYPE_VOLUMETEXTURE = 4,
    RED_RTYPE_CUBETEXTURE = 5
};

enum RedCapsBit : unsigned long
{
    RED_PTEXTURECAPS_POW2 = 0x2,
    RED_STENCILCAPS_TWOSIDED = 0x100,
    RED_PTFILTERCAPS_MINFLINEAR = 0x200,
    RED_PMISCCAPS_PERSTAGECONSTANT = 0x8000,
    RED_DEVCAPS_HWTRANSFORMANDLIGHT = 0x10000,
    RED_PTEXTURECAPS_NOPROJECTEDBUMPENV = 0x200000,
    RED_TEXOPCAPS_BUMPENVMAP = 0x200000,
    RED_TEXOPCAPS_MULTIPLYADD = 0x1000000,
    RED_PTFILTERCAPS_MAGFLINEAR = 0x2000000
};

enum RedShaderVersion : unsigned long
{
    RED_VS_VERSION_1_0 = 0xFFFE0100UL,
    RED_PS_VERSION_1_0 = 0xFFFF0100UL,
    RED_VS_VERSION_3_0 = 0xFFFE0300UL,
    RED_PS_VERSION_3_0 = 0xFFFF0300UL
};

enum RedTextureFilter : unsigned long
{
    RED_TEXF_NONE = 0,
    RED_TEXF_LINEAR = 2
};

enum RedFormatUse : int
{
    RED_FORMAT_USE_TEXTURE = 0,
    RED_FORMAT_USE_DEPTHSTENCIL = 1,
    RED_FORMAT_USE_DEPTHMATCH = 2
};

struct RedGpuVShaderCaps2
{
    unsigned long Caps;
    int DynamicFlowControlDepth;
    int NumTemps;
    int StaticFlowControlDepth;
};

struct RedGpuPShaderCaps2
{
    unsigned long Caps;
    int DynamicFlowControlDepth;
    int NumTemps;
    int StaticFlowControlDepth;
    int NumInstructionSlots;
};

struct RedGpuCaps
{
    int DeviceType;
    unsigned int AdapterOrdinal;
    unsigned long Caps;
    unsigned long Caps2;
    unsigned long Caps3;
    unsigned long PresentationIntervals;
    unsigned long CursorCaps;
    unsigned long DevCaps;
    unsigned long PrimitiveMiscCaps;
    unsigned long RasterCaps;
    unsigned long ZCmpCaps;
    unsigned long SrcBlendCaps;
    unsigned long DestBlendCaps;
    unsigned long AlphaCmpCaps;
    unsigned long ShadeCaps;
    unsigned long TextureCaps;
    unsigned long TextureFilterCaps;
    unsigned long CubeTextureFilterCaps;
    unsigned long VolumeTextureFilterCaps;
    unsigned long TextureAddressCaps;
    unsigned long VolumeTextureAddressCaps;
    unsigned long LineCaps;
    unsigned long MaxTextureWidth;
    unsigned long MaxTextureHeight;
    unsigned long MaxVolumeExtent;
    unsigned long MaxTextureRepeat;
    unsigned long MaxTextureAspectRatio;
    unsigned long MaxAnisotropy;
    float MaxVertexW;
    float GuardBandLeft;
    float GuardBandTop;
    float GuardBandRight;
    float GuardBandBottom;
    float ExtentsAdjust;
    unsigned long StencilCaps;
    unsigned long FVFCaps;
    unsigned long TextureOpCaps;
    unsigned long MaxTextureBlendStages;
    unsigned long MaxSimultaneousTextures;
    unsigned long VertexProcessingCaps;
    unsigned long MaxActiveLights;
    unsigned long MaxUserClipPlanes;
    unsigned long MaxVertexBlendMatrices;
    unsigned long MaxVertexBlendMatrixIndex;
    float MaxPointSize;
    unsigned long MaxPrimitiveCount;
    unsigned long MaxVertexIndex;
    unsigned long MaxStreams;
    unsigned long MaxStreamStride;
    unsigned long VertexShaderVersion;
    unsigned long MaxVertexShaderConst;
    unsigned long PixelShaderVersion;
    float PixelShader1xMaxValue;
    unsigned long DevCaps2;
    float MaxNpatchTessellationLevel;
    unsigned long Reserved5;
    unsigned int MasterAdapterOrdinal;
    unsigned int AdapterOrdinalInGroup;
    unsigned int NumberOfAdaptersInGroup;
    unsigned long DeclTypes;
    unsigned long NumSimultaneousRTs;
    unsigned long StretchRectFilterCaps;
    RedGpuVShaderCaps2 VS20Caps;
    RedGpuPShaderCaps2 PS20Caps;
    unsigned long VertexTextureFilterCaps;
    unsigned long MaxVShaderInstructionsExecuted;
    unsigned long MaxPShaderInstructionsExecuted;
    unsigned long MaxVertexShader30InstructionSlots;
    unsigned long MaxPixelShader30InstructionSlots;
};

struct RedGpuGuid
{
    unsigned long Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char Data4[8];
};

struct RedGpuAdapterId
{
    char Driver[512];
    char Description[512];
    char DeviceName[32];
    unsigned long DriverVersionLowPart;
    unsigned long DriverVersionHighPart;
    unsigned long VendorId;
    unsigned long DeviceId;
    unsigned long SubSysId;
    unsigned long Revision;
    RedGpuGuid DeviceIdentifier;
    unsigned long WHQLLevel;
};

struct RedGpuDisplayMode
{
    unsigned int Width;
    unsigned int Height;
    unsigned int RefreshRate;
    RedFormat Format;
};

struct RedGpuPresentParams
{
    unsigned int BackBufferWidth;
    unsigned int BackBufferHeight;
    RedFormat BackBufferFormat;
    unsigned int BackBufferCount;
    RedMultiSampleType MultiSampleType;
    unsigned long MultiSampleQuality;
    int SwapEffect;
    void* hDeviceWindow;
    int Windowed;
    int EnableAutoDepthStencil;
    RedFormat AutoDepthStencilFormat;
    unsigned long Flags;
    unsigned int FullScreen_RefreshRateInHz;
    unsigned int PresentationInterval;
};

struct RedGpuSurfaceDesc
{
    RedFormat Format;
    RedResourceType Type;
    unsigned long Usage;
    RedPool Pool;
    RedMultiSampleType MultiSampleType;
    unsigned long MultiSampleQuality;
    unsigned int Width;
    unsigned int Height;
};

struct RedGpuVolumeDesc
{
    RedFormat Format;
    RedResourceType Type;
    unsigned long Usage;
    RedPool Pool;
    unsigned int Width;
    unsigned int Height;
    unsigned int Depth;
};

struct RedGpuLockedRect
{
    int Pitch;
    void* pBits;
};

struct RedGpuLockedBox
{
    int RowPitch;
    int SlicePitch;
    void* pBits;
};

struct RedGpuVertexElement
{
    unsigned short Stream;
    unsigned short Offset;
    unsigned char Type;
    unsigned char Method;
    unsigned char Usage;
    unsigned char UsageIndex;
};

struct RedGpuRect
{
    long left;
    long top;
    long right;
    long bottom;
};

struct RedGpuViewport
{
    unsigned long X;
    unsigned long Y;
    unsigned long Width;
    unsigned long Height;
    float MinZ;
    float MaxZ;
};

struct RedGpuMatrix
{
    float m[4][4];
};

struct RedGpuMaterial
{
    RedColorValue Diffuse;
    RedColorValue Ambient;
    RedColorValue Specular;
    RedColorValue Emissive;
    float Power;
};

class RedBackend
{
public:

    virtual unsigned long AddRef() = 0;
    virtual unsigned long Release() = 0;
    virtual unsigned long Release(RedGpuBaseTexture* pTexture) = 0;

    virtual long SetRenderState(unsigned long ulState, unsigned long ulValue) = 0;
    virtual long GetRenderState(unsigned long ulState, unsigned long* pulValue) = 0;
    virtual long SetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long ulValue) = 0;
    virtual long GetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long* pulValue) = 0;
    virtual long SetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long ulValue) = 0;
    virtual long GetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long* pulValue) = 0;
    virtual long SetTexture(unsigned long ulStage, RedGpuBaseTexture* pTexture) = 0;
    virtual long GetTexture(unsigned long ulStage, RedGpuBaseTexture** ppTexture) = 0;
    virtual long SetTransform(unsigned long ulState, const RedGpuMatrix* pMatrix) = 0;
    virtual long SetMaterial(const RedGpuMaterial* pMaterial) = 0;
    virtual long SetFVF(unsigned long ulFVF) = 0;
    virtual long GetFVF(unsigned long* pulFVF) = 0;
    virtual long SetVertexShader(RedGpuVertexShader* pShader) = 0;
    virtual long SetPixelShader(RedGpuPixelShader* pShader) = 0;
    virtual long GetPixelShader(RedGpuPixelShader** ppShader) = 0;
    virtual long SetVertexDeclaration(RedGpuDecl* pDecl) = 0;
    virtual long SetVertexShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount) = 0;
    virtual long SetPixelShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount) = 0;
    virtual long GetPixelShaderConstantF(unsigned int uiStart, float* pfData, unsigned int uiCount) = 0;
    virtual long SetStreamSource(unsigned int uiStream, RedGpuVertexBuffer* pBuffer, unsigned int uiOffset,
                                 unsigned int uiStride) = 0;
    virtual long SetIndices(RedGpuIndexBuffer* pBuffer) = 0;
    virtual long SetViewport(const RedGpuViewport* pViewport) = 0;
    virtual long GetViewport(RedGpuViewport* pViewport) = 0;
    virtual long SetRenderTarget(unsigned long ulIndex, RedGpuSurface* pSurface) = 0;
    virtual long GetRenderTarget(unsigned long ulIndex, RedGpuSurface** ppSurface) = 0;
    virtual long SetDepthStencilSurface(RedGpuSurface* pSurface) = 0;
    virtual long GetDepthStencilSurface(RedGpuSurface** ppSurface) = 0;
    virtual long GetBackBuffer(unsigned int uiSwapChain, unsigned int uiBackBuffer, unsigned long ulType,
                               RedGpuSurface** ppSurface) = 0;
    virtual long StretchRect(RedGpuSurface* pSource, const RedGpuRect* pSourceRect, RedGpuSurface* pDest,
                             const RedGpuRect* pDestRect, unsigned long ulFilter) = 0;
    virtual long ColorFill(RedGpuSurface* pSurface, const RedGpuRect* pRect, unsigned long ulColor) = 0;
    virtual long CreateQuery(unsigned long ulType, RedGpuQuery** ppQuery) = 0;
    virtual long Issue(RedGpuQuery* pQuery, unsigned long ulFlags) = 0;
    virtual long GetOcclusionCount(RedGpuQuery* pQuery, unsigned int& ruiCount, bool bFlush) = 0;
    virtual long IsEventDone(RedGpuQuery* pQuery, bool bFlush) = 0;
    virtual void SetGammaRamp(unsigned int uiSwapChain, unsigned long ulFlags, const RedGammaRamp* pRamp) = 0;
    virtual long DrawPrimitive(unsigned long ulType, unsigned int uiStart, unsigned int uiCount) = 0;
    virtual long DrawIndexedPrimitive(unsigned long ulType, int iBaseVertex, unsigned int uiMinIndex,
                                      unsigned int uiNumVertices, unsigned int uiStartIndex,
                                      unsigned int uiPrimCount) = 0;
    virtual long Clear(unsigned long ulFlags, unsigned long ulColor, float fZ, unsigned long ulStencil) = 0;

    virtual unsigned long AddRef(RedGpuBaseTexture* pTexture) = 0;
    virtual unsigned long Release(RedGpuSurface* pSurface) = 0;
    virtual long CreateTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiLevels,
                               unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                               RedGpuTexture** ppTexture) = 0;
    virtual long CreateCubeTexture(unsigned int uiEdge, unsigned int uiLevels, unsigned long ulUsage,
                                   RedFormat eFormat, RedPool ePool, RedGpuCubeTexture** ppTexture) = 0;
    virtual long CreateVolumeTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                                     unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat,
                                     RedPool ePool, RedGpuVolumeTexture** ppTexture) = 0;
    virtual unsigned long GetLevelCount(RedGpuBaseTexture* pTexture) = 0;
    virtual RedResourceType GetType(RedGpuBaseTexture* pTexture) = 0;
    virtual long GetLevelDesc(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc) = 0;
    virtual long GetLevelDesc(RedGpuCubeTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc) = 0;
    virtual long GetLevelDesc(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuVolumeDesc* pDesc) = 0;
    virtual long GetSurfaceLevel(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurface** ppSurface) = 0;
    virtual long LockRect(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuLockedRect* pRect,
                          unsigned long ulFlags) = 0;
    virtual long UnlockRect(RedGpuTexture* pTexture, unsigned int uiLevel) = 0;
    virtual long LockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel,
                          RedGpuLockedRect* pRect, unsigned long ulFlags) = 0;
    virtual long UnlockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel) = 0;
    virtual long LockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuLockedBox* pBox,
                         unsigned long ulFlags) = 0;
    virtual long UnlockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel) = 0;
    virtual long CreateOffscreenPlainSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                             RedPool ePool, RedGpuSurface** ppSurface) = 0;
    virtual long LockRect(RedGpuSurface* pSurface, RedGpuLockedRect* pRect, unsigned long ulFlags) = 0;
    virtual long UnlockRect(RedGpuSurface* pSurface) = 0;
    virtual long GetDesc(RedGpuSurface* pSurface, RedGpuSurfaceDesc* pDesc) = 0;
    virtual long CheckTextureRequirements(unsigned int* puiWidth, unsigned int* puiHeight,
                                          unsigned int* puiLevels, unsigned long ulUsage, RedFormat* peFormat,
                                          RedPool ePool) = 0;
    virtual long LoadSurfaceFromSurface(RedGpuSurface* pDest, RedGpuSurface* pSource) = 0;

    virtual long CreateVertexBuffer(unsigned int uiLength, unsigned long ulUsage, unsigned long ulFVF, RedPool ePool,
                                    RedGpuVertexBuffer** ppBuffer) = 0;
    virtual long CreateIndexBuffer(unsigned int uiLength, unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                                   RedGpuIndexBuffer** ppBuffer) = 0;
    virtual long Lock(RedGpuVertexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                      unsigned long ulFlags) = 0;
    virtual long Unlock(RedGpuVertexBuffer* pBuffer) = 0;
    virtual long Lock(RedGpuIndexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                      unsigned long ulFlags) = 0;
    virtual long Unlock(RedGpuIndexBuffer* pBuffer) = 0;
    virtual unsigned long Release(RedGpuVertexBuffer* pBuffer) = 0;
    virtual unsigned long Release(RedGpuIndexBuffer* pBuffer) = 0;
    virtual long CreateVertexDeclaration(const RedGpuVertexElement* pElements, RedGpuDecl** ppDecl) = 0;
    virtual unsigned long Release(RedGpuDecl* pDecl) = 0;
    virtual long CreateVertexShader(const unsigned long* pulFunction, RedGpuVertexShader** ppShader) = 0;
    virtual unsigned long Release(RedGpuVertexShader* pShader) = 0;
    virtual long CreatePixelShader(const unsigned long* pulFunction, RedGpuPixelShader** ppShader) = 0;
    virtual unsigned long Release(RedGpuPixelShader* pShader) = 0;

    virtual unsigned long AddRef(RedGpuSurface* pSurface) = 0;
    virtual long CreateDepthStencilSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                           RedMultiSampleType eMultiSample, unsigned long ulQuality,
                                           bool bDiscard, RedGpuSurface** ppSurface) = 0;
    virtual unsigned long Release(RedGpuQuery* pQuery) = 0;

    virtual bool Create() = 0;
    virtual bool HasInterface() = 0;
    virtual long CreateDevice(unsigned int uiAdapter, void* pWindow, bool bHardwareVertexProcessing,
                              RedGpuPresentParams* pParams) = 0;
    virtual bool HasDevice() = 0;
    virtual void Destroy() = 0;
    virtual unsigned int GetAdapterCount() = 0;
    virtual long GetAdapterIdentifier(unsigned int uiAdapter, RedGpuAdapterId* pId) = 0;
    virtual void* GetAdapterMonitor(unsigned int uiAdapter) = 0;
    virtual long GetAdapterDisplayMode(unsigned int uiAdapter, RedGpuDisplayMode* pMode) = 0;
    virtual unsigned int GetAdapterModeCount(unsigned int uiAdapter, RedFormat eFormat) = 0;
    virtual long EnumAdapterModes(unsigned int uiAdapter, RedFormat eFormat, unsigned int uiMode,
                                  RedGpuDisplayMode* pMode) = 0;
    virtual long GetAdapterCaps(unsigned int uiAdapter, RedGpuCaps& rCaps) = 0;
    virtual long CheckDeviceType(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eBackBufferFormat,
                                 bool bWindowed) = 0;
    virtual long IsFormatSupported(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eTargetFormat,
                                   RedFormat eFormat, RedFormatUse eUse) = 0;
    virtual long CheckMultiSampleType(unsigned int uiAdapter, RedFormat eFormat, bool bWindowed,
                                      RedMultiSampleType eType, unsigned long* pulQuality) = 0;
    virtual long GetCaps(RedGpuCaps& rCaps) = 0;
    virtual long TestCooperativeLevel() = 0;
    virtual long Reset(RedGpuPresentParams* pParams) = 0;
    virtual long Present() = 0;
    virtual long BeginScene() = 0;
    virtual long EndScene() = 0;
    virtual long CreateAdditionalSwapChain(RedGpuPresentParams* pParams, RedGpuSwapChain** ppChain) = 0;
    virtual long GetBackBuffer(RedGpuSwapChain* pChain, unsigned int uiBackBuffer, RedGpuSurface** ppSurface) = 0;
    virtual long Present(RedGpuSwapChain* pChain) = 0;
    virtual unsigned long Release(RedGpuSwapChain* pChain) = 0;
    virtual long GetDisplayMode(RedGpuDisplayMode* pMode) = 0;
    virtual long SetCursor(RedGpuSurface* pSurface, unsigned int uiX, unsigned int uiY) = 0;
    virtual void LockScreenImage(RedLockedImage& rImage) = 0;
    virtual void GetScreenImageSize(unsigned int& ruiWidth, unsigned int& ruiHeight) = 0;
    virtual void UnlockScreenImage(RedLockedImage& rImage) = 0;
    virtual long CreateSaveState() = 0;
    virtual bool HasSaveState() = 0;
    virtual long SaveState() = 0;
    virtual long RestoreState() = 0;
    virtual void ReleaseSaveState() = 0;
    virtual long DrawPrimitiveUP(unsigned long ulType, unsigned int uiCount, const void* pData,
                                 unsigned int uiStride) = 0;

protected:

    ~RedBackend() = default;
};

RedBackend& RedGetBackend();
void RedSelectBackend(bool bNull);

#endif
