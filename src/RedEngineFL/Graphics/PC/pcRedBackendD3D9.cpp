#include "pcRedBackendD3D9.h"

#include <float.h>
#include <stddef.h>
#include <string.h>

#include "RedEngineFL/Util/RedLog.h"
#include "pcDisplayLogic.h"
#include "pcRedTextureChunk.h"

extern char gUiDumpDir[260];

static_assert(RED_OK == D3D_OK, "status ok");
static_assert(RED_S_FALSE == S_FALSE, "status false");
static_assert(RED_E_FAIL == E_FAIL, "status fail");
static_assert(RED_E_OUTOFMEMORY == E_OUTOFMEMORY, "status out of memory");
static_assert(RED_ERR_OUTOFVIDEOMEMORY == D3DERR_OUTOFVIDEOMEMORY, "status out of video memory");
static_assert(RED_ERR_DEVICELOST == D3DERR_DEVICELOST, "status device lost");
static_assert(RED_ERR_DEVICENOTRESET == D3DERR_DEVICENOTRESET, "status device not reset");
static_assert(RED_ERR_NOTAVAILABLE == D3DERR_NOTAVAILABLE, "status not available");
static_assert(RED_ERR_INVALIDCALL == D3DERR_INVALIDCALL, "status invalid call");
static_assert(sizeof(RedStatus) == sizeof(HRESULT), "status size");

static_assert(sizeof(RedFormat) == 4 && sizeof(RedFormat) == sizeof(D3DFORMAT), "format size");
static_assert(RED_FMT_A8R8G8B8 == D3DFMT_A8R8G8B8, "format A8R8G8B8");
static_assert(RED_FMT_X8R8G8B8 == D3DFMT_X8R8G8B8, "format X8R8G8B8");
static_assert(RED_FMT_R5G6B5 == D3DFMT_R5G6B5, "format R5G6B5");
static_assert(RED_FMT_A4R4G4B4 == D3DFMT_A4R4G4B4, "format A4R4G4B4");
static_assert(RED_FMT_D24S8 == D3DFMT_D24S8, "format D24S8");
static_assert(RED_FMT_D16_LOCKABLE == D3DFMT_D16_LOCKABLE, "format D16_LOCKABLE");
static_assert(RED_FMT_D16 == D3DFMT_D16, "format D16");
static_assert(RED_FMT_INDEX16 == D3DFMT_INDEX16, "format INDEX16");

static_assert(sizeof(RedMultiSampleType) == 4 && sizeof(RedMultiSampleType) == sizeof(D3DMULTISAMPLE_TYPE),
              "multisample size");
static_assert(RED_MULTISAMPLE_NONE == D3DMULTISAMPLE_NONE, "multisample none");

static_assert(sizeof(RedPrimitiveType) == sizeof(D3DPRIMITIVETYPE), "primitive size");
static_assert(RED_PT_POINTLIST == D3DPT_POINTLIST, "primitive point list");
static_assert(RED_PT_LINELIST == D3DPT_LINELIST, "primitive line list");
static_assert(RED_PT_LINESTRIP == D3DPT_LINESTRIP, "primitive line strip");
static_assert(RED_PT_TRIANGLELIST == D3DPT_TRIANGLELIST, "primitive triangle list");
static_assert(RED_PT_TRIANGLESTRIP == D3DPT_TRIANGLESTRIP, "primitive triangle strip");
static_assert(RED_PT_TRIANGLEFAN == D3DPT_TRIANGLEFAN, "primitive triangle fan");

static_assert(sizeof(RedPool) == sizeof(D3DPOOL), "pool size");
static_assert(RED_POOL_DEFAULT == D3DPOOL_DEFAULT, "pool default");
static_assert(RED_POOL_MANAGED == D3DPOOL_MANAGED, "pool managed");
static_assert(RED_POOL_SYSTEMMEM == D3DPOOL_SYSTEMMEM, "pool system memory");
static_assert(RED_POOL_SCRATCH == D3DPOOL_SCRATCH, "pool scratch");

static_assert(RED_USAGE_RENDERTARGET == D3DUSAGE_RENDERTARGET, "usage render target");
static_assert(RED_USAGE_DEPTHSTENCIL == D3DUSAGE_DEPTHSTENCIL, "usage depth stencil");
static_assert(RED_USAGE_WRITEONLY == D3DUSAGE_WRITEONLY, "usage write only");
static_assert(RED_USAGE_DYNAMIC == D3DUSAGE_DYNAMIC, "usage dynamic");

static_assert(RED_LOCK_READONLY == D3DLOCK_READONLY, "lock read only");
static_assert(RED_LOCK_NOSYSLOCK == D3DLOCK_NOSYSLOCK, "lock no system lock");
static_assert(RED_LOCK_NOOVERWRITE == D3DLOCK_NOOVERWRITE, "lock no overwrite");
static_assert(RED_LOCK_DISCARD == D3DLOCK_DISCARD, "lock discard");

static_assert(RED_CLEAR_TARGET == D3DCLEAR_TARGET, "clear target");
static_assert(RED_CLEAR_ZBUFFER == D3DCLEAR_ZBUFFER, "clear z buffer");
static_assert(RED_CLEAR_STENCIL == D3DCLEAR_STENCIL, "clear stencil");

static_assert(RED_RS_ZENABLE == D3DRS_ZENABLE, "render state z enable");
static_assert(RED_RS_COLORWRITEENABLE == D3DRS_COLORWRITEENABLE, "render state colour write enable");
static_assert(RED_ZB_FALSE == D3DZB_FALSE, "z buffer false");
static_assert(RED_ZB_TRUE == D3DZB_TRUE, "z buffer true");
static_assert(RED_COLORWRITEENABLE_ALPHA == D3DCOLORWRITEENABLE_ALPHA, "colour write alpha");

static_assert(RED_PRESENT_INTERVAL_DEFAULT == D3DPRESENT_INTERVAL_DEFAULT, "present interval default");
static_assert(RED_PRESENT_INTERVAL_ONE == D3DPRESENT_INTERVAL_ONE, "present interval one");
static_assert(RED_PRESENT_INTERVAL_TWO == D3DPRESENT_INTERVAL_TWO, "present interval two");
static_assert(RED_PRESENT_INTERVAL_THREE == D3DPRESENT_INTERVAL_THREE, "present interval three");
static_assert(RED_PRESENT_INTERVAL_FOUR == D3DPRESENT_INTERVAL_FOUR, "present interval four");
static_assert(RED_PRESENT_INTERVAL_IMMEDIATE == D3DPRESENT_INTERVAL_IMMEDIATE, "present interval immediate");

static_assert(sizeof(RedGpuRect) == sizeof(RECT), "rect size");
static_assert(offsetof(RedGpuRect, left) == offsetof(RECT, left), "rect left");
static_assert(offsetof(RedGpuRect, top) == offsetof(RECT, top), "rect top");
static_assert(offsetof(RedGpuRect, right) == offsetof(RECT, right), "rect right");
static_assert(offsetof(RedGpuRect, bottom) == offsetof(RECT, bottom), "rect bottom");

static_assert(sizeof(RedGpuViewport) == sizeof(D3DVIEWPORT9), "viewport size");
static_assert(offsetof(RedGpuViewport, X) == offsetof(D3DVIEWPORT9, X), "viewport X");
static_assert(offsetof(RedGpuViewport, Y) == offsetof(D3DVIEWPORT9, Y), "viewport Y");
static_assert(offsetof(RedGpuViewport, Width) == offsetof(D3DVIEWPORT9, Width), "viewport Width");
static_assert(offsetof(RedGpuViewport, Height) == offsetof(D3DVIEWPORT9, Height), "viewport Height");
static_assert(offsetof(RedGpuViewport, MinZ) == offsetof(D3DVIEWPORT9, MinZ), "viewport MinZ");
static_assert(offsetof(RedGpuViewport, MaxZ) == offsetof(D3DVIEWPORT9, MaxZ), "viewport MaxZ");

static_assert(sizeof(RedGpuMatrix) == sizeof(D3DMATRIX), "matrix size");
static_assert(offsetof(RedGpuMatrix, m) == offsetof(D3DMATRIX, m), "matrix m");

static_assert(sizeof(RedColorValue) == sizeof(D3DCOLORVALUE), "colour value size");
static_assert(offsetof(RedColorValue, r) == offsetof(D3DCOLORVALUE, r), "colour value r");
static_assert(offsetof(RedColorValue, g) == offsetof(D3DCOLORVALUE, g), "colour value g");
static_assert(offsetof(RedColorValue, b) == offsetof(D3DCOLORVALUE, b), "colour value b");
static_assert(offsetof(RedColorValue, a) == offsetof(D3DCOLORVALUE, a), "colour value a");
static_assert(sizeof(RedGpuMaterial) == sizeof(D3DMATERIAL9), "material size");
static_assert(offsetof(RedGpuMaterial, Diffuse) == offsetof(D3DMATERIAL9, Diffuse), "material Diffuse");
static_assert(offsetof(RedGpuMaterial, Ambient) == offsetof(D3DMATERIAL9, Ambient), "material Ambient");
static_assert(offsetof(RedGpuMaterial, Specular) == offsetof(D3DMATERIAL9, Specular), "material Specular");
static_assert(offsetof(RedGpuMaterial, Emissive) == offsetof(D3DMATERIAL9, Emissive), "material Emissive");
static_assert(offsetof(RedGpuMaterial, Power) == offsetof(D3DMATERIAL9, Power), "material Power");

static_assert(sizeof(RedGammaRamp) == sizeof(D3DGAMMARAMP), "gamma ramp size");
static_assert(offsetof(RedGammaRamp, red) == offsetof(D3DGAMMARAMP, red), "gamma ramp red");
static_assert(offsetof(RedGammaRamp, green) == offsetof(D3DGAMMARAMP, green), "gamma ramp green");
static_assert(offsetof(RedGammaRamp, blue) == offsetof(D3DGAMMARAMP, blue), "gamma ramp blue");

static_assert(sizeof(RedResourceType) == sizeof(D3DRESOURCETYPE), "resource type size");
static_assert(RED_RTYPE_SURFACE == D3DRTYPE_SURFACE, "resource type surface");
static_assert(RED_RTYPE_VOLUME == D3DRTYPE_VOLUME, "resource type volume");
static_assert(RED_RTYPE_TEXTURE == D3DRTYPE_TEXTURE, "resource type texture");
static_assert(RED_VS_VERSION_1_0 == D3DVS_VERSION(1, 0), "vertex shader version 1.0");
static_assert(RED_PS_VERSION_1_0 == D3DPS_VERSION(1, 0), "pixel shader version 1.0");
static_assert(RED_VS_VERSION_3_0 == D3DVS_VERSION(3, 0), "vertex shader version 3.0");
static_assert(RED_PS_VERSION_3_0 == D3DPS_VERSION(3, 0), "pixel shader version 3.0");
static_assert(RED_TEXF_NONE == D3DTEXF_NONE, "texture filter none");
static_assert(RED_TEXF_LINEAR == D3DTEXF_LINEAR, "texture filter linear");
static_assert(RED_RTYPE_VOLUMETEXTURE == D3DRTYPE_VOLUMETEXTURE, "resource type volume texture");
static_assert(RED_RTYPE_CUBETEXTURE == D3DRTYPE_CUBETEXTURE, "resource type cube texture");

static_assert(sizeof(RedGpuSurfaceDesc) == sizeof(D3DSURFACE_DESC), "surface desc size");
static_assert(offsetof(RedGpuSurfaceDesc, Format) == offsetof(D3DSURFACE_DESC, Format), "surface desc Format");
static_assert(offsetof(RedGpuSurfaceDesc, Type) == offsetof(D3DSURFACE_DESC, Type), "surface desc Type");
static_assert(offsetof(RedGpuSurfaceDesc, Usage) == offsetof(D3DSURFACE_DESC, Usage), "surface desc Usage");
static_assert(offsetof(RedGpuSurfaceDesc, Pool) == offsetof(D3DSURFACE_DESC, Pool), "surface desc Pool");
static_assert(offsetof(RedGpuSurfaceDesc, MultiSampleType) == offsetof(D3DSURFACE_DESC, MultiSampleType),
              "surface desc MultiSampleType");
static_assert(offsetof(RedGpuSurfaceDesc, MultiSampleQuality) == offsetof(D3DSURFACE_DESC, MultiSampleQuality),
              "surface desc MultiSampleQuality");
static_assert(offsetof(RedGpuSurfaceDesc, Width) == offsetof(D3DSURFACE_DESC, Width), "surface desc Width");
static_assert(offsetof(RedGpuSurfaceDesc, Height) == offsetof(D3DSURFACE_DESC, Height), "surface desc Height");

static_assert(sizeof(RedGpuVolumeDesc) == sizeof(D3DVOLUME_DESC), "volume desc size");
static_assert(offsetof(RedGpuVolumeDesc, Format) == offsetof(D3DVOLUME_DESC, Format), "volume desc Format");
static_assert(offsetof(RedGpuVolumeDesc, Type) == offsetof(D3DVOLUME_DESC, Type), "volume desc Type");
static_assert(offsetof(RedGpuVolumeDesc, Usage) == offsetof(D3DVOLUME_DESC, Usage), "volume desc Usage");
static_assert(offsetof(RedGpuVolumeDesc, Pool) == offsetof(D3DVOLUME_DESC, Pool), "volume desc Pool");
static_assert(offsetof(RedGpuVolumeDesc, Width) == offsetof(D3DVOLUME_DESC, Width), "volume desc Width");
static_assert(offsetof(RedGpuVolumeDesc, Height) == offsetof(D3DVOLUME_DESC, Height), "volume desc Height");
static_assert(offsetof(RedGpuVolumeDesc, Depth) == offsetof(D3DVOLUME_DESC, Depth), "volume desc Depth");

static_assert(sizeof(RedGpuLockedRect) == sizeof(D3DLOCKED_RECT), "locked rect size");
static_assert(offsetof(RedGpuLockedRect, Pitch) == offsetof(D3DLOCKED_RECT, Pitch), "locked rect Pitch");
static_assert(offsetof(RedGpuLockedRect, pBits) == offsetof(D3DLOCKED_RECT, pBits), "locked rect pBits");

static_assert(sizeof(RedGpuLockedBox) == sizeof(D3DLOCKED_BOX), "locked box size");
static_assert(offsetof(RedGpuLockedBox, RowPitch) == offsetof(D3DLOCKED_BOX, RowPitch), "locked box RowPitch");
static_assert(offsetof(RedGpuLockedBox, SlicePitch) == offsetof(D3DLOCKED_BOX, SlicePitch), "locked box SlicePitch");
static_assert(offsetof(RedGpuLockedBox, pBits) == offsetof(D3DLOCKED_BOX, pBits), "locked box pBits");

static_assert(sizeof(RedGpuVertexElement) == sizeof(D3DVERTEXELEMENT9), "vertex element size");
static_assert(offsetof(RedGpuVertexElement, Stream) == offsetof(D3DVERTEXELEMENT9, Stream), "vertex element Stream");
static_assert(offsetof(RedGpuVertexElement, Offset) == offsetof(D3DVERTEXELEMENT9, Offset), "vertex element Offset");
static_assert(offsetof(RedGpuVertexElement, Type) == offsetof(D3DVERTEXELEMENT9, Type), "vertex element Type");
static_assert(offsetof(RedGpuVertexElement, Method) == offsetof(D3DVERTEXELEMENT9, Method), "vertex element Method");
static_assert(offsetof(RedGpuVertexElement, Usage) == offsetof(D3DVERTEXELEMENT9, Usage), "vertex element Usage");
static_assert(offsetof(RedGpuVertexElement, UsageIndex) == offsetof(D3DVERTEXELEMENT9, UsageIndex),
              "vertex element UsageIndex");
static_assert(sizeof(unsigned long) == sizeof(DWORD), "program token size");

static_assert(RED_PTEXTURECAPS_POW2 == D3DPTEXTURECAPS_POW2, "caps texture pow2");
static_assert(RED_STENCILCAPS_TWOSIDED == D3DSTENCILCAPS_TWOSIDED, "caps stencil two sided");
static_assert(RED_PTFILTERCAPS_MINFLINEAR == D3DPTFILTERCAPS_MINFLINEAR, "caps filter min linear");
static_assert(RED_PMISCCAPS_PERSTAGECONSTANT == D3DPMISCCAPS_PERSTAGECONSTANT, "caps per stage constant");
static_assert(RED_DEVCAPS_HWTRANSFORMANDLIGHT == D3DDEVCAPS_HWTRANSFORMANDLIGHT, "caps hardware transform");
static_assert(RED_PTEXTURECAPS_NOPROJECTEDBUMPENV == D3DPTEXTURECAPS_NOPROJECTEDBUMPENV,
              "caps no projected bump env");
static_assert(RED_TEXOPCAPS_BUMPENVMAP == D3DTEXOPCAPS_BUMPENVMAP, "caps bump env map");
static_assert(RED_TEXOPCAPS_MULTIPLYADD == D3DTEXOPCAPS_MULTIPLYADD, "caps multiply add");
static_assert(RED_PTFILTERCAPS_MAGFLINEAR == D3DPTFILTERCAPS_MAGFLINEAR, "caps filter mag linear");

static_assert(sizeof(RedGpuVShaderCaps2) == sizeof(D3DVSHADERCAPS2_0), "vs20 caps size");
static_assert(offsetof(RedGpuVShaderCaps2, Caps) == offsetof(D3DVSHADERCAPS2_0, Caps), "vs20 Caps");
static_assert(offsetof(RedGpuVShaderCaps2, DynamicFlowControlDepth) ==
                  offsetof(D3DVSHADERCAPS2_0, DynamicFlowControlDepth), "vs20 DynamicFlowControlDepth");
static_assert(offsetof(RedGpuVShaderCaps2, NumTemps) == offsetof(D3DVSHADERCAPS2_0, NumTemps), "vs20 NumTemps");
static_assert(offsetof(RedGpuVShaderCaps2, StaticFlowControlDepth) ==
                  offsetof(D3DVSHADERCAPS2_0, StaticFlowControlDepth), "vs20 StaticFlowControlDepth");
static_assert(sizeof(RedGpuPShaderCaps2) == sizeof(D3DPSHADERCAPS2_0), "ps20 caps size");
static_assert(offsetof(RedGpuPShaderCaps2, Caps) == offsetof(D3DPSHADERCAPS2_0, Caps), "ps20 Caps");
static_assert(offsetof(RedGpuPShaderCaps2, DynamicFlowControlDepth) ==
                  offsetof(D3DPSHADERCAPS2_0, DynamicFlowControlDepth), "ps20 DynamicFlowControlDepth");
static_assert(offsetof(RedGpuPShaderCaps2, NumTemps) == offsetof(D3DPSHADERCAPS2_0, NumTemps), "ps20 NumTemps");
static_assert(offsetof(RedGpuPShaderCaps2, StaticFlowControlDepth) ==
                  offsetof(D3DPSHADERCAPS2_0, StaticFlowControlDepth), "ps20 StaticFlowControlDepth");
static_assert(offsetof(RedGpuPShaderCaps2, NumInstructionSlots) == offsetof(D3DPSHADERCAPS2_0, NumInstructionSlots),
              "ps20 NumInstructionSlots");

#define RED_CAPS_FIELD(name) static_assert(offsetof(RedGpuCaps, name) == offsetof(D3DCAPS9, name), "caps " #name)
static_assert(sizeof(RedGpuCaps) == sizeof(D3DCAPS9), "caps size");
RED_CAPS_FIELD(DeviceType);
RED_CAPS_FIELD(AdapterOrdinal);
RED_CAPS_FIELD(Caps);
RED_CAPS_FIELD(Caps2);
RED_CAPS_FIELD(Caps3);
RED_CAPS_FIELD(PresentationIntervals);
RED_CAPS_FIELD(CursorCaps);
RED_CAPS_FIELD(DevCaps);
RED_CAPS_FIELD(PrimitiveMiscCaps);
RED_CAPS_FIELD(RasterCaps);
RED_CAPS_FIELD(ZCmpCaps);
RED_CAPS_FIELD(SrcBlendCaps);
RED_CAPS_FIELD(DestBlendCaps);
RED_CAPS_FIELD(AlphaCmpCaps);
RED_CAPS_FIELD(ShadeCaps);
RED_CAPS_FIELD(TextureCaps);
RED_CAPS_FIELD(TextureFilterCaps);
RED_CAPS_FIELD(CubeTextureFilterCaps);
RED_CAPS_FIELD(VolumeTextureFilterCaps);
RED_CAPS_FIELD(TextureAddressCaps);
RED_CAPS_FIELD(VolumeTextureAddressCaps);
RED_CAPS_FIELD(LineCaps);
RED_CAPS_FIELD(MaxTextureWidth);
RED_CAPS_FIELD(MaxTextureHeight);
RED_CAPS_FIELD(MaxVolumeExtent);
RED_CAPS_FIELD(MaxTextureRepeat);
RED_CAPS_FIELD(MaxTextureAspectRatio);
RED_CAPS_FIELD(MaxAnisotropy);
RED_CAPS_FIELD(MaxVertexW);
RED_CAPS_FIELD(GuardBandLeft);
RED_CAPS_FIELD(GuardBandTop);
RED_CAPS_FIELD(GuardBandRight);
RED_CAPS_FIELD(GuardBandBottom);
RED_CAPS_FIELD(ExtentsAdjust);
RED_CAPS_FIELD(StencilCaps);
RED_CAPS_FIELD(FVFCaps);
RED_CAPS_FIELD(TextureOpCaps);
RED_CAPS_FIELD(MaxTextureBlendStages);
RED_CAPS_FIELD(MaxSimultaneousTextures);
RED_CAPS_FIELD(VertexProcessingCaps);
RED_CAPS_FIELD(MaxActiveLights);
RED_CAPS_FIELD(MaxUserClipPlanes);
RED_CAPS_FIELD(MaxVertexBlendMatrices);
RED_CAPS_FIELD(MaxVertexBlendMatrixIndex);
RED_CAPS_FIELD(MaxPointSize);
RED_CAPS_FIELD(MaxPrimitiveCount);
RED_CAPS_FIELD(MaxVertexIndex);
RED_CAPS_FIELD(MaxStreams);
RED_CAPS_FIELD(MaxStreamStride);
RED_CAPS_FIELD(VertexShaderVersion);
RED_CAPS_FIELD(MaxVertexShaderConst);
RED_CAPS_FIELD(PixelShaderVersion);
RED_CAPS_FIELD(PixelShader1xMaxValue);
RED_CAPS_FIELD(DevCaps2);
RED_CAPS_FIELD(MaxNpatchTessellationLevel);
RED_CAPS_FIELD(Reserved5);
RED_CAPS_FIELD(MasterAdapterOrdinal);
RED_CAPS_FIELD(AdapterOrdinalInGroup);
RED_CAPS_FIELD(NumberOfAdaptersInGroup);
RED_CAPS_FIELD(DeclTypes);
RED_CAPS_FIELD(NumSimultaneousRTs);
RED_CAPS_FIELD(StretchRectFilterCaps);
RED_CAPS_FIELD(VS20Caps);
RED_CAPS_FIELD(PS20Caps);
RED_CAPS_FIELD(VertexTextureFilterCaps);
RED_CAPS_FIELD(MaxVShaderInstructionsExecuted);
RED_CAPS_FIELD(MaxPShaderInstructionsExecuted);
RED_CAPS_FIELD(MaxVertexShader30InstructionSlots);
RED_CAPS_FIELD(MaxPixelShader30InstructionSlots);
#undef RED_CAPS_FIELD

static_assert(sizeof(RedGpuGuid) == sizeof(GUID), "guid size");
static_assert(offsetof(RedGpuGuid, Data1) == offsetof(GUID, Data1), "guid Data1");
static_assert(offsetof(RedGpuGuid, Data2) == offsetof(GUID, Data2), "guid Data2");
static_assert(offsetof(RedGpuGuid, Data3) == offsetof(GUID, Data3), "guid Data3");
static_assert(offsetof(RedGpuGuid, Data4) == offsetof(GUID, Data4), "guid Data4");

#define RED_ADAPTER_FIELD(name) \
    static_assert(offsetof(RedGpuAdapterId, name) == offsetof(D3DADAPTER_IDENTIFIER9, name), "adapter " #name)
static_assert(sizeof(RedGpuAdapterId) == offsetof(D3DADAPTER_IDENTIFIER9, WHQLLevel) + sizeof(DWORD),
              "adapter id size");
static_assert(sizeof(RedGpuAdapterId) <= sizeof(D3DADAPTER_IDENTIFIER9), "adapter id fits");
RED_ADAPTER_FIELD(Driver);
RED_ADAPTER_FIELD(Description);
RED_ADAPTER_FIELD(DeviceName);
static_assert(offsetof(RedGpuAdapterId, DriverVersionLowPart) == offsetof(D3DADAPTER_IDENTIFIER9, DriverVersion),
              "adapter DriverVersion low part");
static_assert(offsetof(RedGpuAdapterId, DriverVersionHighPart) ==
                  offsetof(D3DADAPTER_IDENTIFIER9, DriverVersion) + sizeof(DWORD),
              "adapter DriverVersion high part");
RED_ADAPTER_FIELD(VendorId);
RED_ADAPTER_FIELD(DeviceId);
RED_ADAPTER_FIELD(SubSysId);
RED_ADAPTER_FIELD(Revision);
RED_ADAPTER_FIELD(DeviceIdentifier);
RED_ADAPTER_FIELD(WHQLLevel);
#undef RED_ADAPTER_FIELD

static_assert(sizeof(RedGpuDisplayMode) == sizeof(D3DDISPLAYMODE), "display mode size");
static_assert(offsetof(RedGpuDisplayMode, Width) == offsetof(D3DDISPLAYMODE, Width), "display mode Width");
static_assert(offsetof(RedGpuDisplayMode, Height) == offsetof(D3DDISPLAYMODE, Height), "display mode Height");
static_assert(offsetof(RedGpuDisplayMode, RefreshRate) == offsetof(D3DDISPLAYMODE, RefreshRate),
              "display mode RefreshRate");
static_assert(offsetof(RedGpuDisplayMode, Format) == offsetof(D3DDISPLAYMODE, Format), "display mode Format");

#define RED_PRESENT_FIELD(name) \
    static_assert(offsetof(RedGpuPresentParams, name) == offsetof(D3DPRESENT_PARAMETERS, name), "present " #name)
static_assert(sizeof(RedGpuPresentParams) == sizeof(D3DPRESENT_PARAMETERS), "present params size");
RED_PRESENT_FIELD(BackBufferWidth);
RED_PRESENT_FIELD(BackBufferHeight);
RED_PRESENT_FIELD(BackBufferFormat);
RED_PRESENT_FIELD(BackBufferCount);
RED_PRESENT_FIELD(MultiSampleType);
RED_PRESENT_FIELD(MultiSampleQuality);
RED_PRESENT_FIELD(SwapEffect);
RED_PRESENT_FIELD(hDeviceWindow);
RED_PRESENT_FIELD(Windowed);
RED_PRESENT_FIELD(EnableAutoDepthStencil);
RED_PRESENT_FIELD(AutoDepthStencilFormat);
RED_PRESENT_FIELD(Flags);
RED_PRESENT_FIELD(FullScreen_RefreshRateInHz);
RED_PRESENT_FIELD(PresentationInterval);
#undef RED_PRESENT_FIELD

static RedBackendD3D9 sBackendD3D9;

RedBackendD3D9& RedGetBackendD3D9()
{
    return sBackendD3D9;
}

static IDirect3DBaseTexture9* D3D9(RedGpuBaseTexture* pTexture)
{
    return reinterpret_cast<IDirect3DBaseTexture9*>(pTexture);
}

static IDirect3DTexture9* D3D9(RedGpuTexture* pTexture)
{
    return reinterpret_cast<IDirect3DTexture9*>(pTexture);
}

static IDirect3DCubeTexture9* D3D9(RedGpuCubeTexture* pTexture)
{
    return reinterpret_cast<IDirect3DCubeTexture9*>(pTexture);
}

static IDirect3DVolumeTexture9* D3D9(RedGpuVolumeTexture* pTexture)
{
    return reinterpret_cast<IDirect3DVolumeTexture9*>(pTexture);
}

static IDirect3DSurface9* D3D9(RedGpuSurface* pSurface)
{
    return reinterpret_cast<IDirect3DSurface9*>(pSurface);
}

static IDirect3DVertexBuffer9* D3D9(RedGpuVertexBuffer* pBuffer)
{
    return reinterpret_cast<IDirect3DVertexBuffer9*>(pBuffer);
}

static IDirect3DIndexBuffer9* D3D9(RedGpuIndexBuffer* pBuffer)
{
    return reinterpret_cast<IDirect3DIndexBuffer9*>(pBuffer);
}

static IDirect3DVertexDeclaration9* D3D9(RedGpuDecl* pDecl)
{
    return reinterpret_cast<IDirect3DVertexDeclaration9*>(pDecl);
}

static IDirect3DVertexShader9* D3D9(RedGpuVertexShader* pShader)
{
    return reinterpret_cast<IDirect3DVertexShader9*>(pShader);
}

static IDirect3DPixelShader9* D3D9(RedGpuPixelShader* pShader)
{
    return reinterpret_cast<IDirect3DPixelShader9*>(pShader);
}

static IDirect3DQuery9* D3D9(RedGpuQuery* pQuery)
{
    return reinterpret_cast<IDirect3DQuery9*>(pQuery);
}

static const RECT* D3D9(const RedGpuRect* pRect)
{
    return reinterpret_cast<const RECT*>(pRect);
}

IDirect3D9* RedBackendD3D9::GetDirect3D()
{
    return m_pD3D;
}

unsigned long RedBackendD3D9::AddRef()
{
    return m_pDevice ? m_pDevice->AddRef() : 0;
}

unsigned long RedBackendD3D9::Release()
{
    return m_pDevice ? m_pDevice->Release() : 0;
}

unsigned long RedBackendD3D9::Release(RedGpuBaseTexture* pTexture)
{
    return D3D9(pTexture)->Release();
}

long RedBackendD3D9::SetRenderState(unsigned long ulState, unsigned long ulValue)
{
    return m_pDevice->SetRenderState((D3DRENDERSTATETYPE)ulState, ulValue);
}

long RedBackendD3D9::GetRenderState(unsigned long ulState, unsigned long* pulValue)
{
    return m_pDevice->GetRenderState((D3DRENDERSTATETYPE)ulState, pulValue);
}

long RedBackendD3D9::SetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long ulValue)
{
    return m_pDevice->SetTextureStageState(ulStage, (D3DTEXTURESTAGESTATETYPE)ulType, ulValue);
}

long RedBackendD3D9::GetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long* pulValue)
{
    return m_pDevice->GetTextureStageState(ulStage, (D3DTEXTURESTAGESTATETYPE)ulType, pulValue);
}

long RedBackendD3D9::SetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long ulValue)
{
    return m_pDevice->SetSamplerState(ulSampler, (D3DSAMPLERSTATETYPE)ulType, ulValue);
}

long RedBackendD3D9::GetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long* pulValue)
{
    return m_pDevice->GetSamplerState(ulSampler, (D3DSAMPLERSTATETYPE)ulType, pulValue);
}

long RedBackendD3D9::SetTexture(unsigned long ulStage, RedGpuBaseTexture* pTexture)
{
    return m_pDevice->SetTexture(ulStage, D3D9(pTexture));
}

long RedBackendD3D9::GetTexture(unsigned long ulStage, RedGpuBaseTexture** ppTexture)
{
    return m_pDevice->GetTexture(ulStage, reinterpret_cast<IDirect3DBaseTexture9**>(ppTexture));
}

long RedBackendD3D9::SetTransform(unsigned long ulState, const RedGpuMatrix* pMatrix)
{
    return m_pDevice->SetTransform((D3DTRANSFORMSTATETYPE)ulState, reinterpret_cast<const D3DMATRIX*>(pMatrix));
}

long RedBackendD3D9::SetMaterial(const RedGpuMaterial* pMaterial)
{
    return m_pDevice->SetMaterial(reinterpret_cast<const D3DMATERIAL9*>(pMaterial));
}

long RedBackendD3D9::SetFVF(unsigned long ulFVF)
{
    return m_pDevice->SetFVF(ulFVF);
}

long RedBackendD3D9::GetFVF(unsigned long* pulFVF)
{
    return m_pDevice->GetFVF(pulFVF);
}

long RedBackendD3D9::SetVertexShader(RedGpuVertexShader* pShader)
{
    return m_pDevice->SetVertexShader(reinterpret_cast<IDirect3DVertexShader9*>(pShader));
}

long RedBackendD3D9::SetPixelShader(RedGpuPixelShader* pShader)
{
    return m_pDevice->SetPixelShader(reinterpret_cast<IDirect3DPixelShader9*>(pShader));
}

long RedBackendD3D9::GetPixelShader(RedGpuPixelShader** ppShader)
{
    return m_pDevice->GetPixelShader(reinterpret_cast<IDirect3DPixelShader9**>(ppShader));
}

long RedBackendD3D9::SetVertexDeclaration(RedGpuDecl* pDecl)
{
    return m_pDevice->SetVertexDeclaration(reinterpret_cast<IDirect3DVertexDeclaration9*>(pDecl));
}

long RedBackendD3D9::SetVertexShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount)
{
    return m_pDevice->SetVertexShaderConstantF(uiStart, pfData, uiCount);
}

long RedBackendD3D9::SetPixelShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount)
{
    return m_pDevice->SetPixelShaderConstantF(uiStart, pfData, uiCount);
}

long RedBackendD3D9::GetPixelShaderConstantF(unsigned int uiStart, float* pfData, unsigned int uiCount)
{
    return m_pDevice->GetPixelShaderConstantF(uiStart, pfData, uiCount);
}

long RedBackendD3D9::SetStreamSource(unsigned int uiStream, RedGpuVertexBuffer* pBuffer, unsigned int uiOffset,
                                     unsigned int uiStride)
{
    return m_pDevice->SetStreamSource(uiStream, reinterpret_cast<IDirect3DVertexBuffer9*>(pBuffer), uiOffset,
                                      uiStride);
}

long RedBackendD3D9::SetIndices(RedGpuIndexBuffer* pBuffer)
{
    return m_pDevice->SetIndices(reinterpret_cast<IDirect3DIndexBuffer9*>(pBuffer));
}

long RedBackendD3D9::SetViewport(const RedGpuViewport* pViewport)
{
    return m_pDevice->SetViewport(reinterpret_cast<const D3DVIEWPORT9*>(pViewport));
}

long RedBackendD3D9::GetViewport(RedGpuViewport* pViewport)
{
    return m_pDevice->GetViewport(reinterpret_cast<D3DVIEWPORT9*>(pViewport));
}

long RedBackendD3D9::SetRenderTarget(unsigned long ulIndex, RedGpuSurface* pSurface)
{
    return m_pDevice->SetRenderTarget(ulIndex, D3D9(pSurface));
}

long RedBackendD3D9::GetRenderTarget(unsigned long ulIndex, RedGpuSurface** ppSurface)
{
    return m_pDevice->GetRenderTarget(ulIndex, reinterpret_cast<IDirect3DSurface9**>(ppSurface));
}

long RedBackendD3D9::SetDepthStencilSurface(RedGpuSurface* pSurface)
{
    return m_pDevice->SetDepthStencilSurface(D3D9(pSurface));
}

long RedBackendD3D9::GetDepthStencilSurface(RedGpuSurface** ppSurface)
{
    return m_pDevice->GetDepthStencilSurface(reinterpret_cast<IDirect3DSurface9**>(ppSurface));
}

long RedBackendD3D9::GetBackBuffer(unsigned int uiSwapChain, unsigned int uiBackBuffer, unsigned long ulType,
                                   RedGpuSurface** ppSurface)
{
    if (m_pScaledTarget && uiSwapChain == 0 && uiBackBuffer == 0)
    {
        m_pScaledTarget->AddRef();
        *ppSurface = reinterpret_cast<RedGpuSurface*>(m_pScaledTarget);
        return D3D_OK;
    }
    return m_pDevice->GetBackBuffer(uiSwapChain, uiBackBuffer, (D3DBACKBUFFER_TYPE)ulType,
                                    reinterpret_cast<IDirect3DSurface9**>(ppSurface));
}

long RedBackendD3D9::StretchRect(RedGpuSurface* pSource, const RedGpuRect* pSourceRect, RedGpuSurface* pDest,
                                 const RedGpuRect* pDestRect, unsigned long ulFilter)
{
    return m_pDevice->StretchRect(D3D9(pSource), D3D9(pSourceRect), D3D9(pDest), D3D9(pDestRect),
                                  (D3DTEXTUREFILTERTYPE)ulFilter);
}

long RedBackendD3D9::ColorFill(RedGpuSurface* pSurface, const RedGpuRect* pRect, unsigned long ulColor)
{
    return m_pDevice->ColorFill(D3D9(pSurface), D3D9(pRect), ulColor);
}

long RedBackendD3D9::CreateQuery(unsigned long ulType, RedGpuQuery** ppQuery)
{
    return m_pDevice->CreateQuery((D3DQUERYTYPE)ulType, reinterpret_cast<IDirect3DQuery9**>(ppQuery));
}

long RedBackendD3D9::Issue(RedGpuQuery* pQuery, unsigned long ulFlags)
{
    return D3D9(pQuery)->Issue(ulFlags);
}

long RedBackendD3D9::GetOcclusionCount(RedGpuQuery* pQuery, unsigned int& ruiCount, bool bFlush)
{
    return D3D9(pQuery)->GetData(&ruiCount, sizeof(ruiCount), bFlush ? D3DGETDATA_FLUSH : 0);
}

long RedBackendD3D9::IsEventDone(RedGpuQuery* pQuery, bool bFlush)
{
    BOOL bData;
    return D3D9(pQuery)->GetData(&bData, sizeof(bData), bFlush ? D3DGETDATA_FLUSH : 0);
}

void RedBackendD3D9::SetGammaRamp(unsigned int uiSwapChain, unsigned long ulFlags, const RedGammaRamp* pRamp)
{
    m_pDevice->SetGammaRamp(uiSwapChain, ulFlags, reinterpret_cast<const D3DGAMMARAMP*>(pRamp));
}

long RedBackendD3D9::DrawPrimitive(unsigned long ulType, unsigned int uiStart, unsigned int uiCount)
{
    return m_pDevice->DrawPrimitive((D3DPRIMITIVETYPE)ulType, uiStart, uiCount);
}

long RedBackendD3D9::DrawIndexedPrimitive(unsigned long ulType, int iBaseVertex, unsigned int uiMinIndex,
                                          unsigned int uiNumVertices, unsigned int uiStartIndex,
                                          unsigned int uiPrimCount)
{
    return m_pDevice->DrawIndexedPrimitive((D3DPRIMITIVETYPE)ulType, iBaseVertex, uiMinIndex, uiNumVertices,
                                           uiStartIndex, uiPrimCount);
}

long RedBackendD3D9::Clear(unsigned long ulFlags, unsigned long ulColor, float fZ, unsigned long ulStencil)
{
    return m_pDevice->Clear(0, 0, ulFlags, ulColor, fZ, ulStencil);
}

unsigned long RedBackendD3D9::AddRef(RedGpuBaseTexture* pTexture)
{
    return D3D9(pTexture)->AddRef();
}

unsigned long RedBackendD3D9::Release(RedGpuSurface* pSurface)
{
    return D3D9(pSurface)->Release();
}

long RedBackendD3D9::CreateTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiLevels,
                                   unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                                   RedGpuTexture** ppTexture)
{
    return m_pDevice->CreateTexture(uiWidth, uiHeight, uiLevels, ulUsage, (D3DFORMAT)eFormat, (D3DPOOL)ePool,
                                    reinterpret_cast<IDirect3DTexture9**>(ppTexture), 0);
}

long RedBackendD3D9::CreateCubeTexture(unsigned int uiEdge, unsigned int uiLevels, unsigned long ulUsage,
                                       RedFormat eFormat, RedPool ePool, RedGpuCubeTexture** ppTexture)
{
    return m_pDevice->CreateCubeTexture(uiEdge, uiLevels, ulUsage, (D3DFORMAT)eFormat, (D3DPOOL)ePool,
                                        reinterpret_cast<IDirect3DCubeTexture9**>(ppTexture), 0);
}

long RedBackendD3D9::CreateVolumeTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                                         unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat,
                                         RedPool ePool, RedGpuVolumeTexture** ppTexture)
{
    return m_pDevice->CreateVolumeTexture(uiWidth, uiHeight, uiDepth, uiLevels, ulUsage, (D3DFORMAT)eFormat,
                                          (D3DPOOL)ePool, reinterpret_cast<IDirect3DVolumeTexture9**>(ppTexture),
                                          0);
}

unsigned long RedBackendD3D9::GetLevelCount(RedGpuBaseTexture* pTexture)
{
    return D3D9(pTexture)->GetLevelCount();
}

RedResourceType RedBackendD3D9::GetType(RedGpuBaseTexture* pTexture)
{
    return (RedResourceType)D3D9(pTexture)->GetType();
}

long RedBackendD3D9::GetLevelDesc(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    return D3D9(pTexture)->GetLevelDesc(uiLevel, reinterpret_cast<D3DSURFACE_DESC*>(pDesc));
}

long RedBackendD3D9::GetLevelDesc(RedGpuCubeTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    return D3D9(pTexture)->GetLevelDesc(uiLevel, reinterpret_cast<D3DSURFACE_DESC*>(pDesc));
}

long RedBackendD3D9::GetLevelDesc(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuVolumeDesc* pDesc)
{
    return D3D9(pTexture)->GetLevelDesc(uiLevel, reinterpret_cast<D3DVOLUME_DESC*>(pDesc));
}

long RedBackendD3D9::GetSurfaceLevel(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurface** ppSurface)
{
    return D3D9(pTexture)->GetSurfaceLevel(uiLevel, reinterpret_cast<IDirect3DSurface9**>(ppSurface));
}

long RedBackendD3D9::LockRect(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuLockedRect* pRect,
                              unsigned long ulFlags)
{
    return D3D9(pTexture)->LockRect(uiLevel, reinterpret_cast<D3DLOCKED_RECT*>(pRect), 0, ulFlags);
}

long RedBackendD3D9::UnlockRect(RedGpuTexture* pTexture, unsigned int uiLevel)
{
    return D3D9(pTexture)->UnlockRect(uiLevel);
}

long RedBackendD3D9::LockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel,
                              RedGpuLockedRect* pRect, unsigned long ulFlags)
{
    return D3D9(pTexture)->LockRect((D3DCUBEMAP_FACES)uiFace, uiLevel, reinterpret_cast<D3DLOCKED_RECT*>(pRect),
                                    0, ulFlags);
}

long RedBackendD3D9::UnlockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel)
{
    return D3D9(pTexture)->UnlockRect((D3DCUBEMAP_FACES)uiFace, uiLevel);
}

long RedBackendD3D9::LockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuLockedBox* pBox,
                             unsigned long ulFlags)
{
    return D3D9(pTexture)->LockBox(uiLevel, reinterpret_cast<D3DLOCKED_BOX*>(pBox), 0, ulFlags);
}

long RedBackendD3D9::UnlockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel)
{
    return D3D9(pTexture)->UnlockBox(uiLevel);
}

long RedBackendD3D9::CreateOffscreenPlainSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                                 RedPool ePool, RedGpuSurface** ppSurface)
{
    return m_pDevice->CreateOffscreenPlainSurface(uiWidth, uiHeight, (D3DFORMAT)eFormat, (D3DPOOL)ePool,
                                                  reinterpret_cast<IDirect3DSurface9**>(ppSurface), 0);
}

long RedBackendD3D9::LockRect(RedGpuSurface* pSurface, RedGpuLockedRect* pRect, unsigned long ulFlags)
{
    return D3D9(pSurface)->LockRect(reinterpret_cast<D3DLOCKED_RECT*>(pRect), 0, ulFlags);
}

long RedBackendD3D9::UnlockRect(RedGpuSurface* pSurface)
{
    return D3D9(pSurface)->UnlockRect();
}

long RedBackendD3D9::GetDesc(RedGpuSurface* pSurface, RedGpuSurfaceDesc* pDesc)
{
    return D3D9(pSurface)->GetDesc(reinterpret_cast<D3DSURFACE_DESC*>(pDesc));
}

static HRESULT CopySurfaceToArgb(IDirect3DSurface9* pDest, IDirect3DSurface9* pSource)
{
    D3DSURFACE_DESC kTo;
    D3DSURFACE_DESC kFrom;
    if (!pDest || !pSource || FAILED(pDest->GetDesc(&kTo)) || FAILED(pSource->GetDesc(&kFrom)))
    {
        return D3DERR_INVALIDCALL;
    }
    if (kTo.Format != D3DFMT_A8R8G8B8 || kTo.Width != kFrom.Width || kTo.Height != kFrom.Height)
    {
        return D3DERR_NOTAVAILABLE;
    }
    D3DLOCKED_RECT kIn;
    HRESULT hr = pSource->LockRect(&kIn, 0, D3DLOCK_READONLY);
    if (FAILED(hr))
    {
        return hr;
    }
    D3DLOCKED_RECT kOut;
    hr = pDest->LockRect(&kOut, 0, 0);
    if (FAILED(hr))
    {
        pSource->UnlockRect();
        return hr;
    }
    const bool bConverted =
        pcRedTextureChunk::ToArgb(kFrom.Format, static_cast<const unsigned char*>(kIn.pBits), (unsigned int)kIn.Pitch,
                                  static_cast<unsigned char*>(kOut.pBits), (unsigned int)kOut.Pitch, kTo.Width,
                                  kTo.Height);
    pDest->UnlockRect();
    pSource->UnlockRect();
    return bConverted ? D3D_OK : D3DERR_NOTAVAILABLE;
}

long RedBackendD3D9::CheckTextureFormat(unsigned long ulUsage, RedFormat eFormat)
{
    D3DDEVICE_CREATION_PARAMETERS kParams;
    HRESULT hr = m_pDevice->GetCreationParameters(&kParams);
    if (FAILED(hr))
    {
        return hr;
    }
    D3DDISPLAYMODE kMode;
    hr = m_pDevice->GetDisplayMode(0, &kMode);
    if (FAILED(hr))
    {
        return hr;
    }
    hr = m_pD3D->CheckDeviceFormat(kParams.AdapterOrdinal, kParams.DeviceType, kMode.Format, ulUsage,
                                   D3DRTYPE_TEXTURE, (D3DFORMAT)eFormat);
    return SUCCEEDED(hr) ? D3D_OK : D3DERR_NOTAVAILABLE;
}

long RedBackendD3D9::LoadSurfaceFromSurface(RedGpuSurface* pDest, RedGpuSurface* pSource)
{
    D3DSURFACE_DESC kFrom;
    IDirect3DSurface9* const pFrom = D3D9(pSource);
    if (!pFrom || FAILED(pFrom->GetDesc(&kFrom)) || kFrom.Pool != D3DPOOL_DEFAULT ||
        !(kFrom.Usage & D3DUSAGE_RENDERTARGET))
    {
        return CopySurfaceToArgb(D3D9(pDest), pFrom);
    }
    IDirect3DSurface9* pCopy = 0;
    HRESULT hr = m_pDevice->CreateOffscreenPlainSurface(kFrom.Width, kFrom.Height, kFrom.Format, D3DPOOL_SYSTEMMEM,
                                                        &pCopy, 0);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->GetRenderTargetData(pFrom, pCopy);
    }
    if (SUCCEEDED(hr))
    {
        hr = CopySurfaceToArgb(D3D9(pDest), pCopy);
    }
    if (pCopy)
    {
        pCopy->Release();
    }
    return hr;
}

long RedBackendD3D9::CreateVertexBuffer(unsigned int uiLength, unsigned long ulUsage, unsigned long ulFVF,
                                        RedPool ePool, RedGpuVertexBuffer** ppBuffer)
{
    return m_pDevice->CreateVertexBuffer(uiLength, ulUsage, ulFVF, (D3DPOOL)ePool,
                                         reinterpret_cast<IDirect3DVertexBuffer9**>(ppBuffer), 0);
}

long RedBackendD3D9::CreateIndexBuffer(unsigned int uiLength, unsigned long ulUsage, RedFormat eFormat,
                                       RedPool ePool, RedGpuIndexBuffer** ppBuffer)
{
    return m_pDevice->CreateIndexBuffer(uiLength, ulUsage, (D3DFORMAT)eFormat, (D3DPOOL)ePool,
                                        reinterpret_cast<IDirect3DIndexBuffer9**>(ppBuffer), 0);
}

long RedBackendD3D9::Lock(RedGpuVertexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                          unsigned long ulFlags)
{
    return D3D9(pBuffer)->Lock(uiOffset, uiSize, ppData, ulFlags);
}

long RedBackendD3D9::Unlock(RedGpuVertexBuffer* pBuffer)
{
    return D3D9(pBuffer)->Unlock();
}

long RedBackendD3D9::ReadBuffer(RedGpuVertexBuffer* pGpu, unsigned int uiOffset, unsigned int uiSize, void* pOut)
{
    IDirect3DVertexBuffer9* pBuffer = D3D9(pGpu);
    D3DVERTEXBUFFER_DESC kDesc;
    if (!pBuffer || !pOut || uiSize == 0 || FAILED(pBuffer->GetDesc(&kDesc)) || uiOffset > kDesc.Size ||
        uiSize > kDesc.Size - uiOffset)
    {
        return RED_ERR_INVALIDCALL;
    }
    void* pData = 0;
    const HRESULT hr = pBuffer->Lock(uiOffset, uiSize, &pData, D3DLOCK_READONLY);
    if (FAILED(hr) || !pData)
    {
        return FAILED(hr) ? hr : RED_ERR_INVALIDCALL;
    }
    memcpy(pOut, pData, uiSize);
    pBuffer->Unlock();
    return RED_OK;
}

long RedBackendD3D9::Lock(RedGpuIndexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                          unsigned long ulFlags)
{
    return D3D9(pBuffer)->Lock(uiOffset, uiSize, ppData, ulFlags);
}

long RedBackendD3D9::Unlock(RedGpuIndexBuffer* pBuffer)
{
    return D3D9(pBuffer)->Unlock();
}

unsigned long RedBackendD3D9::Release(RedGpuVertexBuffer* pBuffer)
{
    return D3D9(pBuffer)->Release();
}

unsigned long RedBackendD3D9::Release(RedGpuIndexBuffer* pBuffer)
{
    return D3D9(pBuffer)->Release();
}

long RedBackendD3D9::CreateVertexDeclaration(const RedGpuVertexElement* pElements, RedGpuDecl** ppDecl)
{
    return m_pDevice->CreateVertexDeclaration(reinterpret_cast<const D3DVERTEXELEMENT9*>(pElements),
                                              reinterpret_cast<IDirect3DVertexDeclaration9**>(ppDecl));
}

unsigned long RedBackendD3D9::Release(RedGpuDecl* pDecl)
{
    return D3D9(pDecl)->Release();
}

long RedBackendD3D9::CreateVertexShader(const unsigned long* pulFunction, RedGpuVertexShader** ppShader)
{
    return m_pDevice->CreateVertexShader(pulFunction, reinterpret_cast<IDirect3DVertexShader9**>(ppShader));
}

unsigned long RedBackendD3D9::Release(RedGpuVertexShader* pShader)
{
    return D3D9(pShader)->Release();
}

long RedBackendD3D9::CreatePixelShader(const unsigned long* pulFunction, RedGpuPixelShader** ppShader)
{
    return m_pDevice->CreatePixelShader(pulFunction, reinterpret_cast<IDirect3DPixelShader9**>(ppShader));
}

unsigned long RedBackendD3D9::Release(RedGpuPixelShader* pShader)
{
    return D3D9(pShader)->Release();
}

unsigned long RedBackendD3D9::AddRef(RedGpuSurface* pSurface)
{
    return D3D9(pSurface)->AddRef();
}

long RedBackendD3D9::CreateDepthStencilSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                               RedMultiSampleType eMultiSample, unsigned long ulQuality,
                                               bool bDiscard, RedGpuSurface** ppSurface)
{
    return m_pDevice->CreateDepthStencilSurface(uiWidth, uiHeight, (D3DFORMAT)eFormat,
                                                (D3DMULTISAMPLE_TYPE)eMultiSample, ulQuality,
                                                bDiscard ? TRUE : FALSE,
                                                reinterpret_cast<IDirect3DSurface9**>(ppSurface), 0);
}

unsigned long RedBackendD3D9::Release(RedGpuQuery* pQuery)
{
    return D3D9(pQuery)->Release();
}

static IDirect3DSwapChain9* D3D9(RedGpuSwapChain* pChain)
{
    return reinterpret_cast<IDirect3DSwapChain9*>(pChain);
}

static D3DPRESENT_PARAMETERS* D3D9(RedGpuPresentParams* pParams)
{
    return reinterpret_cast<D3DPRESENT_PARAMETERS*>(pParams);
}

static D3DDISPLAYMODE* D3D9(RedGpuDisplayMode* pMode)
{
    return reinterpret_cast<D3DDISPLAYMODE*>(pMode);
}

static D3DCAPS9* D3D9(RedGpuCaps& rCaps)
{
    return reinterpret_cast<D3DCAPS9*>(&rCaps);
}

bool RedBackendD3D9::Create()
{
    m_pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    return m_pD3D != 0;
}

bool RedBackendD3D9::HasInterface()
{
    return m_pD3D != 0;
}

long RedBackendD3D9::CreateDevice(unsigned int uiAdapter, void* pWindow, bool bHardwareVertexProcessing,
                                  RedGpuPresentParams* pParams)
{
    const DWORD dwBehaviorFlags =
        bHardwareVertexProcessing ? D3DCREATE_HARDWARE_VERTEXPROCESSING : D3DCREATE_SOFTWARE_VERTEXPROCESSING;
    const HRESULT hr = m_pD3D->CreateDevice(uiAdapter, D3DDEVTYPE_HAL, (HWND)pWindow, dwBehaviorFlags,
                                            D3D9(pParams), &m_pDevice);
    if (SUCCEEDED(hr))
    {
        D3DADAPTER_IDENTIFIER9 kId;
        memset(&kId, 0, sizeof(kId));
        m_pD3D->GetAdapterIdentifier(uiAdapter, 0, &kId);
        LOG(LogRender, Inform, "Renderer d3d9 adapter %s x87 0x%08x", kId.Description, _controlfp(0, 0));
    }
    return hr;
}

bool RedBackendD3D9::HasDevice()
{
    return m_pDevice != 0;
}

void RedBackendD3D9::Destroy()
{
    ReleaseKeptFrame();
    ReleaseScaledTarget();
    if (m_pDevice)
    {
        m_pDevice->Release();
    }
    m_pDevice = 0;
    if (m_pD3D)
    {
        m_pD3D->Release();
    }
    m_pD3D = 0;
}

unsigned int RedBackendD3D9::GetAdapterCount()
{
    return m_pD3D->GetAdapterCount();
}

long RedBackendD3D9::GetAdapterIdentifier(unsigned int uiAdapter, RedGpuAdapterId* pId)
{
    D3DADAPTER_IDENTIFIER9 kId;
    memcpy(&kId, pId, sizeof(*pId));
    const HRESULT hr = m_pD3D->GetAdapterIdentifier(uiAdapter, 0, &kId);
    memcpy(pId, &kId, sizeof(*pId));
    return hr;
}

void* RedBackendD3D9::GetAdapterMonitor(unsigned int uiAdapter)
{
    return m_pD3D->GetAdapterMonitor(uiAdapter);
}

long RedBackendD3D9::GetAdapterDisplayMode(unsigned int uiAdapter, RedGpuDisplayMode* pMode)
{
    return m_pD3D->GetAdapterDisplayMode(uiAdapter, D3D9(pMode));
}

unsigned int RedBackendD3D9::GetAdapterModeCount(unsigned int uiAdapter, RedFormat eFormat)
{
    return m_pD3D->GetAdapterModeCount(uiAdapter, (D3DFORMAT)eFormat);
}

long RedBackendD3D9::EnumAdapterModes(unsigned int uiAdapter, RedFormat eFormat, unsigned int uiMode,
                                      RedGpuDisplayMode* pMode)
{
    return m_pD3D->EnumAdapterModes(uiAdapter, (D3DFORMAT)eFormat, uiMode, D3D9(pMode));
}

long RedBackendD3D9::GetAdapterCaps(unsigned int uiAdapter, RedGpuCaps& rCaps)
{
    return m_pD3D->GetDeviceCaps(uiAdapter, D3DDEVTYPE_HAL, D3D9(rCaps));
}

long RedBackendD3D9::CheckDeviceType(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eBackBufferFormat,
                                     bool bWindowed)
{
    return m_pD3D->CheckDeviceType(uiAdapter, D3DDEVTYPE_HAL, (D3DFORMAT)eAdapterFormat,
                                   (D3DFORMAT)eBackBufferFormat, bWindowed ? TRUE : FALSE);
}

long RedBackendD3D9::IsFormatSupported(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eTargetFormat,
                                       RedFormat eFormat, RedFormatUse eUse)
{
    if (eUse == RED_FORMAT_USE_DEPTHMATCH)
    {
        return m_pD3D->CheckDepthStencilMatch(uiAdapter, D3DDEVTYPE_HAL, (D3DFORMAT)eAdapterFormat,
                                              (D3DFORMAT)eTargetFormat, (D3DFORMAT)eFormat);
    }
    if (eUse == RED_FORMAT_USE_DEPTHSTENCIL)
    {
        return m_pD3D->CheckDeviceFormat(uiAdapter, D3DDEVTYPE_HAL, (D3DFORMAT)eAdapterFormat,
                                         D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, (D3DFORMAT)eFormat);
    }
    return m_pD3D->CheckDeviceFormat(uiAdapter, D3DDEVTYPE_HAL, (D3DFORMAT)eAdapterFormat, 0, D3DRTYPE_TEXTURE,
                                     (D3DFORMAT)eFormat);
}

long RedBackendD3D9::CheckMultiSampleType(unsigned int uiAdapter, RedFormat eFormat, bool bWindowed,
                                          RedMultiSampleType eType, unsigned long* pulQuality)
{
    return m_pD3D->CheckDeviceMultiSampleType(uiAdapter, D3DDEVTYPE_HAL, (D3DFORMAT)eFormat, bWindowed ? TRUE : FALSE,
                                              (D3DMULTISAMPLE_TYPE)eType, pulQuality);
}

long RedBackendD3D9::GetCaps(RedGpuCaps& rCaps)
{
    return m_pDevice->GetDeviceCaps(D3D9(rCaps));
}

long RedBackendD3D9::TestCooperativeLevel()
{
    return m_pDevice->TestCooperativeLevel();
}

void RedBackendD3D9::SetExclusiveSize(unsigned int uiWidth, unsigned int uiHeight)
{
    m_uiExclusiveW = uiWidth;
    m_uiExclusiveH = uiHeight;
}

void RedBackendD3D9::ReleaseScaledTarget()
{
    if (m_pScaledTarget)
    {
        IDirect3DSurface9* pBackBuffer = 0;
        if (SUCCEEDED(m_pDevice->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer)) && pBackBuffer)
        {
            m_pDevice->SetRenderTarget(0, pBackBuffer);
            pBackBuffer->Release();
        }
        m_pDevice->SetDepthStencilSurface(0);
        m_pScaledTarget->Release();
        m_pScaledTarget = 0;
    }
    if (m_pScaledDepth)
    {
        m_pScaledDepth->Release();
        m_pScaledDepth = 0;
    }
}

void RedBackendD3D9::ReleaseKeptFrame()
{
    if (m_pKeptFrame)
    {
        m_pKeptFrame->Release();
        m_pKeptFrame = 0;
    }
}

void RedBackendD3D9::KeepFrame()
{
    if (!gUiDumpDir[0])
    {
        return;
    }
    IDirect3DSurface9* pFrame = m_pScaledTarget;
    if (pFrame)
    {
        pFrame->AddRef();
    }
    else if (FAILED(m_pDevice->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pFrame)))
    {
        ReleaseKeptFrame();
        return;
    }
    D3DSURFACE_DESC kDesc;
    HRESULT hr = pFrame->GetDesc(&kDesc);
    if (SUCCEEDED(hr) && !m_pKeptFrame)
    {
        hr = m_pDevice->CreateRenderTarget(kDesc.Width, kDesc.Height, kDesc.Format, D3DMULTISAMPLE_NONE, 0, FALSE,
                                           &m_pKeptFrame, 0);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->StretchRect(pFrame, 0, m_pKeptFrame, 0, D3DTEXF_NONE);
    }
    pFrame->Release();
    if (FAILED(hr))
    {
        ReleaseKeptFrame();
    }
}

long RedBackendD3D9::Reset(RedGpuPresentParams* pParams)
{
    ReleaseKeptFrame();
    ReleaseScaledTarget();
    D3DPRESENT_PARAMETERS* pAsked = D3D9(pParams);
    if (pAsked->Windowed || m_uiExclusiveW == 0 || m_uiExclusiveH == 0 ||
        (pAsked->BackBufferWidth == m_uiExclusiveW && pAsked->BackBufferHeight == m_uiExclusiveH))
    {
        const HRESULT hrReset = m_pDevice->Reset(pAsked);
        LOG(LogRender, Inform, "Renderer d3d9 reset %ux%u windowed=%d hr=0x%08X", pAsked->BackBufferWidth,
            pAsked->BackBufferHeight, pAsked->Windowed ? 1 : 0, (unsigned int)hrReset);
        return hrReset;
    }
    D3DPRESENT_PARAMETERS kDevice = *pAsked;
    kDevice.BackBufferWidth = m_uiExclusiveW;
    kDevice.BackBufferHeight = m_uiExclusiveH;
    HRESULT hr = m_pDevice->Reset(&kDevice);
    if (FAILED(hr))
    {
        LOG(LogRender, Inform, "Renderer d3d9 reset exclusive mode=%ux%u hr=0x%08X", kDevice.BackBufferWidth,
            kDevice.BackBufferHeight, (unsigned int)hr);
        return hr;
    }
    hr = m_pDevice->CreateRenderTarget(pAsked->BackBufferWidth, pAsked->BackBufferHeight, kDevice.BackBufferFormat,
                                       kDevice.MultiSampleType, kDevice.MultiSampleQuality, FALSE,
                                       &m_pScaledTarget, 0);
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->CreateDepthStencilSurface(pAsked->BackBufferWidth, pAsked->BackBufferHeight,
                                                  kDevice.AutoDepthStencilFormat, kDevice.MultiSampleType,
                                                  kDevice.MultiSampleQuality, FALSE, &m_pScaledDepth, 0);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->SetRenderTarget(0, m_pScaledTarget);
    }
    if (SUCCEEDED(hr))
    {
        hr = m_pDevice->SetDepthStencilSurface(m_pScaledDepth);
    }
    if (FAILED(hr))
    {
        LOG(LogRender, Inform, "Renderer d3d9 reset %ux%u exclusive mode=%ux%u scaled target hr=0x%08X",
            pAsked->BackBufferWidth, pAsked->BackBufferHeight, kDevice.BackBufferWidth, kDevice.BackBufferHeight,
            (unsigned int)hr);
        ReleaseScaledTarget();
        return hr;
    }
    pAsked->BackBufferFormat = kDevice.BackBufferFormat;
    pAsked->BackBufferCount = kDevice.BackBufferCount;
    LOG(LogRender, Inform, "Renderer d3d9 reset %ux%u exclusive mode=%ux%u hr=0x%08X", pAsked->BackBufferWidth,
        pAsked->BackBufferHeight, kDevice.BackBufferWidth, kDevice.BackBufferHeight, (unsigned int)hr);
    return hr;
}

long RedBackendD3D9::Present()
{
    KeepFrame();
    if (m_pScaledTarget)
    {
        IDirect3DSurface9* pBackBuffer = 0;
        HRESULT hr = m_pDevice->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer);
        if (FAILED(hr))
        {
            return hr;
        }
        D3DSURFACE_DESC kSource;
        D3DSURFACE_DESC kTarget;
        m_pScaledTarget->GetDesc(&kSource);
        pBackBuffer->GetDesc(&kTarget);
        const DisplayLogic::PresentRect kRect =
            DisplayLogic::ShellPresentRect(kSource.Width, kSource.Height, kTarget.Width, kTarget.Height);
        const RECT kDest = { (LONG)kRect.uiLeft, (LONG)kRect.uiTop, (LONG)(kRect.uiLeft + kRect.uiWidth),
                             (LONG)(kRect.uiTop + kRect.uiHeight) };
        D3DCAPS9 kCaps;
        const DWORD dwLinear = D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFLINEAR;
        const bool bLinear = SUCCEEDED(m_pDevice->GetDeviceCaps(&kCaps)) &&
                             (kCaps.StretchRectFilterCaps & dwLinear) == dwLinear;
        hr = m_pDevice->ColorFill(pBackBuffer, 0, 0xFF000000);
        if (SUCCEEDED(hr))
        {
            hr = m_pDevice->StretchRect(m_pScaledTarget, 0, pBackBuffer, &kDest,
                                        bLinear ? D3DTEXF_LINEAR : D3DTEXF_NONE);
        }
        pBackBuffer->Release();
        if (FAILED(hr))
        {
            return hr;
        }
    }
    return m_pDevice->Present(0, 0, 0, 0);
}

long RedBackendD3D9::BeginScene()
{
    return m_pDevice->BeginScene();
}

long RedBackendD3D9::EndScene()
{
    return m_pDevice->EndScene();
}

long RedBackendD3D9::CreateAdditionalSwapChain(RedGpuPresentParams* pParams, RedGpuSwapChain** ppChain)
{
    if (!pParams->Windowed)
    {
        return m_pDevice->GetSwapChain(0, reinterpret_cast<IDirect3DSwapChain9**>(ppChain));
    }
    return m_pDevice->CreateAdditionalSwapChain(D3D9(pParams), reinterpret_cast<IDirect3DSwapChain9**>(ppChain));
}

long RedBackendD3D9::GetBackBuffer(RedGpuSwapChain* pChain, unsigned int uiBackBuffer, RedGpuSurface** ppSurface)
{
    return D3D9(pChain)->GetBackBuffer(uiBackBuffer, D3DBACKBUFFER_TYPE_MONO,
                                       reinterpret_cast<IDirect3DSurface9**>(ppSurface));
}

long RedBackendD3D9::Present(RedGpuSwapChain* pChain)
{
    KeepFrame();
    return D3D9(pChain)->Present(0, 0, 0, 0, 0);
}

unsigned long RedBackendD3D9::Release(RedGpuSwapChain* pChain)
{
    return D3D9(pChain)->Release();
}

long RedBackendD3D9::SetCursor(RedGpuSurface* pSurface, unsigned int uiX, unsigned int uiY)
{
    return m_pDevice->SetCursorProperties(uiX, uiY, D3D9(pSurface));
}

void RedBackendD3D9::LockScreenImage(RedLockedImage& rImage)
{
    memset(&rImage, 0, sizeof(rImage));
    D3DDISPLAYMODE mode;
    if (FAILED(m_pDevice->GetDisplayMode(0, &mode)))
    {
        return;
    }
    IDirect3DSurface9* pSurface = 0;
    if (FAILED(m_pDevice->CreateOffscreenPlainSurface(mode.Width, mode.Height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM,
                                                      &pSurface, NULL)) ||
        !pSurface)
    {
        return;
    }
    m_pDevice->GetFrontBufferData(0, pSurface);

    D3DSURFACE_DESC desc;
    D3DLOCKED_RECT rect;
    if (FAILED(pSurface->GetDesc(&desc)) || FAILED(pSurface->LockRect(&rect, NULL, D3DLOCK_READONLY)))
    {
        pSurface->Release();
        return;
    }

    rImage.pBits = rect.pBits;
    rImage.iPitch = rect.Pitch;
    rImage.uiWidth = desc.Width;
    rImage.uiHeight = desc.Height;
    rImage.pSurface = (RedLockedSurface*)pSurface;
}

void RedBackendD3D9::LockKeptFrame(RedLockedImage& rImage)
{
    memset(&rImage, 0, sizeof(rImage));
    D3DSURFACE_DESC kDesc;
    if (!m_pKeptFrame || FAILED(m_pKeptFrame->GetDesc(&kDesc)))
    {
        return;
    }
    IDirect3DSurface9* pCopy = 0;
    if (FAILED(m_pDevice->CreateOffscreenPlainSurface(kDesc.Width, kDesc.Height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM,
                                                      &pCopy, 0)))
    {
        return;
    }
    D3DLOCKED_RECT kRect;
    if (FAILED(LoadSurfaceFromSurface(reinterpret_cast<RedGpuSurface*>(pCopy),
                                      reinterpret_cast<RedGpuSurface*>(m_pKeptFrame))) ||
        FAILED(pCopy->LockRect(&kRect, 0, D3DLOCK_READONLY)))
    {
        pCopy->Release();
        return;
    }
    rImage.pBits = kRect.pBits;
    rImage.iPitch = kRect.Pitch;
    rImage.uiWidth = kDesc.Width;
    rImage.uiHeight = kDesc.Height;
    rImage.pSurface = (RedLockedSurface*)pCopy;
}

void RedBackendD3D9::GetScreenImageSize(unsigned int& ruiWidth, unsigned int& ruiHeight)
{
    ruiWidth = 0;
    ruiHeight = 0;
    D3DDISPLAYMODE mode;
    if (SUCCEEDED(m_pDevice->GetDisplayMode(0, &mode)))
    {
        ruiWidth = mode.Width;
        ruiHeight = mode.Height;
    }
}

void RedBackendD3D9::UnlockScreenImage(RedLockedImage& rImage)
{
    IDirect3DSurface9* pSurface = (IDirect3DSurface9*)rImage.pSurface;
    if (pSurface)
    {
        pSurface->UnlockRect();
        pSurface->Release();
    }
}

long RedBackendD3D9::CreateSaveState()
{
    IDirect3DStateBlock9* pBlock = 0;
    HRESULT hr = m_pDevice->CreateStateBlock(D3DSBT_ALL, &pBlock);
    if (SUCCEEDED(hr) && !pBlock)
    {
        hr = E_FAIL;
    }
    if (SUCCEEDED(hr))
    {
        m_pStateBlock = pBlock;
    }
    return hr;
}

bool RedBackendD3D9::HasSaveState()
{
    return m_pStateBlock != 0;
}

long RedBackendD3D9::SaveState()
{
    return m_pStateBlock->Capture();
}

long RedBackendD3D9::RestoreState()
{
    return m_pStateBlock->Apply();
}

void RedBackendD3D9::ReleaseSaveState()
{
    if (m_pStateBlock)
    {
        m_pStateBlock->Release();
        m_pStateBlock = 0;
    }
}

long RedBackendD3D9::DrawPrimitiveUP(unsigned long ulType, unsigned int uiCount, const void* pData,
                                     unsigned int uiStride)
{
    return m_pDevice->DrawPrimitiveUP((D3DPRIMITIVETYPE)ulType, uiCount, pData, uiStride);
}
