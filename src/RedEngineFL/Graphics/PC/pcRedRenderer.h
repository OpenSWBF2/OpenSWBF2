#ifndef SWBF2_GRAPHICS_PC_PCREDRENDERER_H
#define SWBF2_GRAPHICS_PC_PCREDRENDERER_H

#include <stddef.h>
#include <d3d9.h>

enum QualityT
{
    QUALITY_LOW = 0,
    QUALITY_MEDIUM = 1,
    QUALITY_HIGH = 2
};

enum Quality2T
{
    QUALITY2_OFF = 0,
    QUALITY2_LOW = 1,
    QUALITY2_HIGH = 2
};

enum TextureQualityT
{
    TEXTURE_QUALITY_16BITS = 0,
    TEXTURE_QUALITY_32BITS = 1,
    TEXTURE_QUALITY_COMPRESSED = 2
};

enum GeometryModeT
{
    GEOMETRYMODE_UNCOMPRESSED = 0,
    GEOMETRYMODE_COMPRESSED = 1
};

enum PipelineT
{
    PIPELINE_FIXED = 0,
    PIPELINE_PROG1 = 1,
    PIPELINE_PROG2 = 2,
    MAX_PIPELINES = 3
};

enum TextureCapsT
{
    TEXTURE_CAPS_UNCOMPRESSED = 0,
    TEXTURE_CAPS_COMPRESSED = 1
};

enum SkinningModeT
{
    SKINNING_SOFTWARE = 0,
    SKINNING_HARDWARE = 1
};

enum ShadowVolumeModeT
{
    SHADOWVOLUME_SOFTWARE = 0,
    SHADOWVOLUME_SOFTWARE_SKINNED = 1,
    SHADOWVOLUME_HARDWARE = 2
};

enum BackBufferCopyT
{
    BACKBUFFERCOPY_CAN_STRETCH = 0,
    BACKBUFFERCOPY_CAN_COPY = 1,
    BACKBUFFERCOPY_NONE = 2
};

enum TextureNonPow2SupportT
{
    TEXTURE_NONPOW2_NEVER = 0,
    TEXTURE_NONPOW2_CONDITIONAL = 1,
    TEXTURE_NONPOW2_ALWAYS = 2
};

struct RenderCapsT
{
    GeometryModeT geometry;
    PipelineT pipeline;
    TextureCapsT textureCaps;
    SkinningModeT skinning;
    ShadowVolumeModeT shadowVolume;
    BackBufferCopyT backBufferCopy;
    bool cubemaps;
    bool volumemaps;
    TextureNonPow2SupportT nonpow2textures;
};
 

struct RenderOptionsT
{

    // FUNCTION: SWBF2 0x005990f0
    RenderOptionsT()
        : textureQuality(TEXTURE_QUALITY_COMPRESSED)
        , textureDetail(QUALITY_MEDIUM)
        , waterQuality(QUALITY_MEDIUM)
        , particleQuality(QUALITY_MEDIUM)
        , shadowQuality(QUALITY2_LOW)
        , motionBlur(false)
        , distortion(false)
        , mGammaBrightness(0.5f)
        , mGammaContrast(0.5f)
        , mNearSceneFadeFactor(0.5f)
        , mFarSceneRangeFactor(0.5f)
        , mEnableHDR(false)
        , defaultWidth(800)
        , defaultHeight(600)
        , masterQuality(1)
        , mGraphicsTier(1)
        , bumpMapping(true)
        , specularQuality(QUALITY2_LOW)
        , terrainQuality(QUALITY_MEDIUM)
    {
    }

    TextureQualityT textureQuality;
    QualityT textureDetail;
    QualityT waterQuality;
    QualityT particleQuality;
    Quality2T shadowQuality;
    bool motionBlur;
    bool distortion;

    unsigned char mReservedAfterDistortion[2];

    float mGammaBrightness;
    float mGammaContrast;

    float mNearSceneFadeFactor;
    float mFarSceneRangeFactor;

    bool mEnableHDR;

    unsigned char mReservedAfterHDR[3];
    int defaultWidth;
    int defaultHeight;
    int masterQuality;

    int mGraphicsTier;
    bool bumpMapping;

    unsigned char mReservedAfterBumpMapping[3];
    Quality2T specularQuality;
    QualityT terrainQuality;
};
 

#include "pcDisplayLogic.h"

extern unsigned int gAdapter;

#include "StateManager_DX.h"

#include "RedEngineFL/Util/ext/heap.h"

#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "RedEngineFL/Graphics/RedMaterial.h"
#include "PebbleFL/Common/PblVector.h"

#include "pcRedBackend.h"

struct DisplayRequestTag
{
    bool bValid;
    unsigned int uiOwner;
    unsigned short resX;
    unsigned short resY;
    bool windowed;
    bool vsync;
    RedMultiSampleType ms;
    unsigned long msq;
    bool bBorderless;
    unsigned int uiRefresh;
    unsigned int uiVsync;
    bool bVsyncSet;
    bool bConfirm;
};

struct RenderItem;

union SortIdT
{
    unsigned int id;
    struct
    {
        unsigned int t_tnl : 8;
        unsigned int t_customID : 8;
        unsigned int t_pass : 2;
        unsigned int t_zval : 13;
        unsigned int transparent : 1;
    };
    struct
    {
        unsigned int t_shaderID : 16;
        unsigned int t_sortval : 16;
    };
    struct
    {
        unsigned int o_zval : 13;
        unsigned int o_tnl : 8;
        unsigned int o_customID : 8;
        unsigned int o_pass : 2;
        unsigned int zz_reserved1 : 1;
    };
    struct
    {
        unsigned int zz_reserved2 : 13;
        unsigned int o_shaderID : 16;
    };
};
 

class RedTexture;
class RedDepthSurface;
class RedQuery;

struct RedSurfaceInfo
{
    unsigned int uiWidth;
    unsigned int uiHeight;
    RedFormat eFormat;
    RedMultiSampleType eMultiSample;
};

class PblTimeBase;

class pcRedPrimitive;
class pcRedShader;
class RedShadingState;

enum pcBufferT
{
    PC_BUFFER_TEMP = 0,
    PC_BUFFER_SKY = 1,
    PC_BUFFER_REFRACTION = 2,
    PC_MAX_BUFFERS = 3,
    PC_BUFFER_FORCE_DWORD = 0x7fffffff
};

enum ResetFlagsT
{
    RESETFLAGS_NONE = 0,
    RESETFLAGS_FREE_RESOURCES = 1,
    RESETFLAGS_CREATE_RESOURCES = 2,
    RESETFLAGS_FORCE_DWORD = 2147483647
};

template <class ITEM, class KEY>
class TransparentHeap
{
public:
    struct Node
    {
        ITEM Item;
        KEY idSort;
        Node* pNext;
    };

    TransparentHeap(unsigned int uiMaxSize);
    ~TransparentHeap();

    bool Push(ITEM& rItem, KEY idSort);

    bool IsEmpty() const { return m_pFirstNode == 0; }

    KEY Value() const { return m_pFirstNode->idSort; }
    ITEM& Get() const { return m_pFirstNode->Item; }
    void Pop()
    {
        Node* pNode = m_pFirstNode;
        if (pNode)
        {
            m_pFirstNode = pNode->pNext;
            FreeNode(pNode);
            --m_iCount;
        }
    }

    void Flush()
    {
        Node* pNode = m_pFirstNode;
        if (pNode)
        {
            Node* pFree = m_pFirstFreeNode;
            do
            {
                m_pFirstNode = pNode->pNext;
                pNode->pNext = pFree;
                pFree = pNode;
                pNode = m_pFirstNode;
                m_pFirstFreeNode = pFree;
            } while (pNode);
        }
        m_iCount = 0;
    }

    int globalPass_;
    Node* m_aNodePool;
    Node* m_pFirstFreeNode;
    Node* m_pFirstNode;
    int m_iCount;
    int m_iMaxSize;

private:
    void InitNodePool(unsigned int uiMaxSize);

    Node* AllocNode()
    {
        Node* pNode = m_pFirstFreeNode;
        if (pNode)
        {
            m_pFirstFreeNode = pNode->pNext;
            pNode->pNext = 0;
        }
        return pNode;
    }

    void FreeNode(Node* pNode)
    {
        pNode->pNext = m_pFirstFreeNode;
        m_pFirstFreeNode = pNode;
    }
};

 
 

class RedViewport
{
public:
    float fOffsetX;
    float fOffsetY;
    float fWidth;
    float fHeight;
};
 
 
 
 
 

class PblMatrix;
class PblVector3;
class PblVector4;
class RedCamera;

struct pcRedVertexShaderConstantRegister
{

    void SetMatrix4x4(const PblMatrix& rMatrix);

    void SetMatrix4x3(const PblMatrix& rMatrix);

    void SetFloats(float fX, float fY, float fZ)
    {
        component[0] = fX;
        component[1] = fY;
        component[2] = fZ;
    }

    void SetFloats(float fX, float fY, float fZ, float fW)
    {
        component[0] = fX;
        component[1] = fY;
        component[2] = fZ;
        component[3] = fW;
    }

    void SetColor(const RedColorValue& color)
    {
        r = color.r;
        g = color.g;
        b = color.b;
        a = color.a;
    }

    void SetColorAlpha(const RedColorValue& color, float fAlpha)
    {
        r = color.r;
        g = color.g;
        b = color.b;
        a = fAlpha;
    }

    void SetVector(const PblVector4& vector)
    {
        x = vector.x;
        y = vector.y;
        z = vector.z;
        w = vector.w;
    }

    void SetVectorXYZ(const PblVector3& vector)
    {
        x = vector.x;
        y = vector.y;
        z = vector.z;
    }

    void SetVectorW(const PblVector3& vector, float fW)
    {
        x = vector.x;
        y = vector.y;
        z = vector.z;
        w = fW;
    }

    union
    {
        float component[4];
        struct { float x, y, z, w; };
        struct { float r, g, b, a; };
    };
};
 

class pcRedVertexShaderConstants;
 
 

enum SystemShaderT
{
    SYSTEM_SHADER_DEBUG = 0,
    SYSTEM_SHADER_ZPREPASS = 1,
    SYSTEM_SHADER_PERVERTEXDIFFUSELIGHTING = 2,
    SYSTEM_SHADER_PERPIXELDIFFUSELIGHTING = 3,
    SYSTEM_SHADER_SPECULARLIGHTING = 4,
    SYSTEM_SHADER_NORMAL = 5,
    MAX_SYSTEM_SHADER = 6
};

enum OcclusionQueryShapeT
{
    OCCLUSION_QUERY_SPHERE = 0,
    OCCLUSION_QUERY_CYLINDER = 1,
    OCCLUSION_QUERY_BOX = 2,
    OCCLUSION_QUERY_CONE = 3,
    OCCLUSION_QUERY_NUM_SHAPES = 4
};

enum pcRedCullT
{
    PCREDCULL_NONE = 0,
    PCREDCULL_FRONT = 1,
    PCREDCULL_BACK = 2,
    PCREDCULL_FORCE_DWORD = 3
};

enum pcRedFrontT
{
    PCREDFRONT_CW = 0,
    PCREDFRONT_CCW = 1,
    PCREDFRONT_FORCE_DWORD = 2
};

class PblFileChunk;

class RedCamera;
class RedViewport;
struct RedLightingState;
class PblMatrix;

class RedRenderer
{
public:
    static const unsigned int kLodBudgetFactor = 4;
    static const unsigned int kRenderItemPoolSize = 4748 * kLodBudgetFactor;
    static const unsigned int kMatrixPoolSize = 3062 * kLodBudgetFactor;
    static const unsigned int kLightingStatePoolSize = 2048 * kLodBudgetFactor;
    static const unsigned int kLightingStateBlack = kLightingStatePoolSize;
    static const unsigned int kLightingStateWhite = kLightingStatePoolSize + 1;
    static const unsigned int kLightingStateDefault = kLightingStatePoolSize + 2;
    static const unsigned int kLightingStateUnavailable = kLightingStatePoolSize + 3;
    static const unsigned int kLightingStateCount = kLightingStatePoolSize + 4;
    static const unsigned int kTransparentHeapSize = 800 * kLodBudgetFactor;
    static const unsigned int kPostTransparentHeapSize = 512;
    static const unsigned int kPreShadowHeapSize = 100 * kLodBudgetFactor;

    static void Read(PblFileChunk& chunk);

    static void SetSky(bool bEnable);

    static void SetStencilShadowLength(float fLength);
    static void SetStencilShadowZFail(bool bZFail);

    static int GetFrameNumber();

    static const RedCamera* GetCamera();
    static bool GetOcclusionQueryPixelCount(unsigned int uiQuery,
                                            unsigned int& uiPixelCount);

    static void InitStatic();

    static void CleanupStatic();

    static void Init();

    static void OpenDynamic();
    static void internalBeginConstants();
    static void internalSetClipShiftX(float fShiftX);
    static void internalEndConstants();
    static void internalInitOcclusionQuery();
    static void pcEnableScreenSpaceShadow(bool bEnable);
    static void pcSetImmediateMode(int iValue);

    static void SetFogEnable(bool bEnable);

    static bool GetFogEnable();

    static bool GetLightingEnable();
    static const struct RedLightingState& GetDefaultLightingState();
    static struct RedLightingState* AllocLightingStateInCache();

    static void SetDefaultLightingState(const struct RedLightingState& state);

    static void pcSetUserNearClipPlaneEnable(bool bEnable);

    static void pcSetUserNearClipPlane(const class PblPlane& plane);

    static const PblMatrix* AllocMatrixInCache(const PblMatrix& mat);
    static PblMatrix* AllocBoneMatricesInCache(unsigned int uiCount);
    static bool HasRenderItemRoom(unsigned int uiCount);
    static void SetLightingState(const struct RedLightingState& state);
    static void SetClipShiftX(float fShiftX);
    static float GetStencilShadowLength();

    static void SetLightingScale(float fScale);

    static float GetLightingScale();

    static void SetShadowIntensity(float fIntensity);

    static bool BeginFrame();
    static void BeginScene();
    static void Cleanup();
    static void EndFrame();
    static void EndScene();
    static void Flush();
    static void FlushOcclusionQueries();
    static RedColor GetFogColor();
    static const PblMatrix& GetProjectionMatrix();
    static float GetShadowIntensity();
    static void GetWorldFogRange(float& fStart, float& fEnd);
    static void PostLoad();
    static void SetAmbientFilter(bool bEnable);
    static void SetAmbientIntensity(int iIntensity);
    static void SetAmbientThreshold(int iThreshold);
    static void SetColorFilter(bool bEnable);
    static void SetFilterColor(RedColor color, int iAmount);
    static void SetFogColor(const RedColor& color);
    static void SetFogRange(float fStart, float fEnd);
    static void SetMultiplicativeFog(int iPower);
    static void SetScreenOffset(float fX, float fY);
    static void SetSoftnessEnable(bool bEnable);
    static void SetSoftnessValue(int iValue);
    static void SetWorldFogRange(float fStart, float fEnd);
    static unsigned int SubmitOcclusionQuery(const PblMatrix& mWorld,
                                             enum OcclusionQueryShapeT eShape,
                                             const PblVector3& vScale, bool);
    static const PblVector3 TransformCameraPointToProjectionSpace(const PblVector3& vPoint);
    static const PblVector3 TransformProjectionPointToScreenSpace(const PblVector3& vPoint);

    static const PblVector3 TransformCameraPointToScreenSpace(const PblVector3& vPoint)
    {
        return TransformProjectionPointToScreenSpace(TransformCameraPointToProjectionSpace(vPoint));
    }
    static const PblVector3 TransformWorldPointToProjectionSpace(const PblVector3& vPoint);

    static void internalCleanupOcclusionQuery();
    static RedGpuQuery* internalGetD3DVisibilityQuery();
    static unsigned int internalGetTransformAndLightingID(unsigned int uiRVF,
                                                          unsigned int uiEnvState,
                                                          unsigned int uiPassCaps);
    static void internalRenderZPrepassProg1(RenderItem* pItem, unsigned int uiShaderID);
    static void internalReset();

    static void pcFlush(unsigned int uiPhases);
    static void internalShaderBeginEnd();
    static void internalStateStackPop();

    static void __cdecl pcRenderPrimitive(pcRedPrimitive* pPrim, pcRedShader* pShader,
                                          const PblMatrix& mWorld, const RedColor& tweakColor,
                                          unsigned int uiFlags, const PblMatrix* pBoneMatrices,
                                          unsigned int uiNumBoneMatrices,
                                          RedShadingState* pShadingState);

    static void internalRenderImmediate(RenderItem* pItem);
    static void internalShaderBeginEnd(RenderItem* pItem, unsigned int uiShaderID,
                                       unsigned int uiPass);
    static void internalStateStackPush();

    template <class HEAP>
    static void internalRenderFromHeap(HEAP& heap);

    // GLOBAL: SWBF2 0x0086ad10 -- `RedLightingState[8196]` here, pdb_globals.tsv `RedLightingState[2051]`.

    static struct RedLightingState m_aLightingStatePool[kLightingStateCount];

    static struct RenderItem m_renderItemPool[kRenderItemPoolSize];

    // GLOBAL: SWBF2 0x008bef50 -- `PblMatrix[12248]` here, pdb_globals.tsv `PblMatrix[3062]` (22, TU 42;

    static class PblMatrix m_amMatrixPool[kMatrixPoolSize];

    // GLOBAL: SWBF2 0x007fbf60 -- pdb_globals.tsv `OcclusionQueryT[1400]`,

    static struct OcclusionQueryT m_occlusionQueries[1400];

    // GLOBAL: SWBF2 0x007de2a4 -- .data, 1.0f. SetLightingScale's first store.
    static float m_lightingScale;
    // GLOBAL: SWBF2 0x0086ac70 -- SetLightingScale's grey colour.
    static RedColor m_lightingScaleColor;

    static float GetScreenAspectRatio();

    static void pcRegisterResetFunction(void(__cdecl* pFunction)(ResetFlagsT));

    static void pcUnregisterResetFunction(void(__cdecl* pFunction)(ResetFlagsT));

    static bool pcCheckDepthStencilMatch(RedFormat renderTargetFormat,
                                         RedFormat depthStencilFormat);
    static void pcSetClearColor(const RedColor& color);

    static RedColor pcGetClearColor();

    static void SetCursorImage(RedTexture const* pTexture, unsigned int uiX,
                               unsigned int uiY);

    static void pcSetCursorImage(RedTexture const* pTexture, unsigned int uiX,
                                 unsigned int uiY);

    static const D3DADAPTER_IDENTIFIER9& pcGetAdaptorIdentifier();

    static const RedGpuCaps& pcGetDeviceCaps();

    static unsigned int pcAnisotropyLevel(unsigned int uiSetting, unsigned int& ruiMax);

    static const RenderCapsT& pcGetRenderCaps();

    static GeometryModeT pcGetGeometryMode();

    static const RenderOptionsT& pcGetRenderOptions();

    static bool pcIsNearScene();

    static float pcGetNearSceneStart();
    static float pcGetNearSceneEnd();
    static void pcSetNearScene(bool bNearScene);
    static void pcSetNearSceneStart(float fStart);
    static void pcSetNearSceneEnd(float fEnd);
    static pcRedShader* pcGetSystemShader(SystemShaderT eShader);

    static void pcLoadVertexShader(const class pcRedVertexShader* pShader);
    static void pcLoadPixelShader(const class pcRedPixelShader* pShader);

    // FUNCTION: SWBF2 0x006b1970
    static PblTimeBase* GetTimeBase();

    static unsigned int pcGetValidDisplayModes(unsigned int uiAdapter,
                                               DisplayLogic::DisplayModeRec* pModes,
                                               unsigned int uiMaxModes,
                                               unsigned int uiMinWidth,
                                               unsigned int uiMinHeight);

    static void pcGetAdapterDesktop(unsigned int uiAdapter, unsigned int& uiW,
                                    unsigned int& uiH);

    static bool pcRequestAdapter(unsigned int uiIndex);

    static void pcRequestReset();

    static unsigned int pcGetAdapterCount();

    static bool pcGetAdapterLabel(unsigned int uiIndex, char* pcOut, unsigned int uiSize);

    static unsigned int pcGetRunningAdapter();

    static void pcSetWaitForFrameQuery(bool bWait);

    static bool pcMultiSampleSupported(unsigned int uiAdapter, RedMultiSampleType eType,
                                       unsigned long ulQuality, bool bWindowed);

    static void pcGetMultiSampleLevels(unsigned int uiAdapter, bool bWindowed,
                                       unsigned int* auiLevels);

    static bool pcPresentThrottles();

    static DisplayLogic::RefreshRead pcGetRefreshRead();

    static void pcNoteMonitorChange(bool bDisplayChanged);

    static void pcGetMaxTextureSize(unsigned int& uiW, unsigned int& uiH);

    static void pcSetDisplayMode(unsigned int uiWidth, unsigned int uiHeight,
                                 DisplayLogic::DisplayMode eMode, unsigned int uiClientW,
                                 unsigned int uiClientH, bool bVSync,
                                 RedMultiSampleType msType, unsigned long ulMSQuality);

    static bool pcApplyDisplayMode(unsigned int uiWidth, unsigned int uiHeight,
                                   DisplayLogic::DisplayMode eMode, unsigned int uiClientW,
                                   unsigned int uiClientH, bool bVSync,
                                   RedMultiSampleType msType, unsigned long ulMSQuality);

    static void pcSetGammaRamp(const RedGammaRamp& ramp);

    static void pcSetShellActive(bool bShell);

    static bool pcShellPresented();

    static void pcStageRequestTag(const DisplayRequestTag& kTag);

    static bool pcApplyPending();
    static bool pcResolveDraggedSize(bool bKeep, unsigned int& uiW, unsigned int& uiH);
    static void pcResizeWindowClient(unsigned int uiW, unsigned int uiH);

    static bool pcPendingConfirm();

    static void pcClearStageArm();

    static bool pcTakeApplyNotice(unsigned int& uiKind, DisplayRequestTag& rTag);

    static unsigned int pcGetDisplayGeneration();

    static DisplayLogic::DisplayMode GetDisplayMode();

    static void pcSeedDisplayMode(DisplayLogic::DisplayMode eMode);

    static void pcSetRenderOptions(const RenderOptionsT& rOptions);

    static void SetTimeBase(PblTimeBase* pTimeBase);

    static void internalSetupCaps();

    static void __cdecl internalRenderProg1(RenderItem* pItem, unsigned int uiFlags,
                                            unsigned int uiPass);

    // GLOBAL: SWBF2 0x007fbea8
    // internalRenderFunc
    static void(__cdecl* internalRenderFunc)(RenderItem*, unsigned int, unsigned int);

    static TransparentHeap<RenderItem*, unsigned int> m_preShadowTransparentItems;
    static TransparentHeap<RenderItem*, unsigned int> m_transparentItems;
    static TransparentHeap<RenderItem*, unsigned int> m_posttransparentItems;

    // GLOBAL: SWBF2 0x007f5ecc -- 56 B, and the field/offset pairing is proved

    static D3DPRESENT_PARAMETERS m_d3dpp;
    static D3DPRESENT_PARAMETERS m_d3dppLast;
    static DisplayLogic::DisplayMode m_displayMode;
    static DisplayLogic::DisplayMode m_displayModeLast;
    static unsigned int m_clientW;
    static unsigned int m_clientH;
    static unsigned int m_clientWLast;
    static unsigned int m_clientHLast;
    static bool m_bResourcesReleased;

    // GLOBAL: SWBF2 0x007de300 -- the one INITIALISED datum of the seven, and the

    static RenderOptionsT m_renderOptions;

    // GLOBAL: SWBF2 0x007f5f28 -- 400 B, `void ()*[100]` in pdb_globals.tsv, and

    static void(__cdecl* m_resetFunctions[100])(ResetFlagsT);
    // GLOBAL: SWBF2 0x007f60b8
    static unsigned int m_numResetFunctions;
    // GLOBAL: SWBF2 0x007f5a80 -- 1100 B, an exact size match with

    static D3DADAPTER_IDENTIFIER9 m_adaptorIdentifier;

    // GLOBAL: SWBF2 0x007f5950 -- 304 B, D3DCAPS9, an exact size match with

    static RedGpuCaps m_deviceCaps;
    // GLOBAL: SWBF2 0x007f5f08 -- 32 B, RenderCapsT. Located by the getter's

    static RenderCapsT m_renderCaps;

    // GLOBAL: SWBF2 0x007f5934 -- the ONE store 0x006b3ea0 makes, and its only

    static PblTimeBase* m_pTimeBase;

    class SortHeap : public util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >
    {
    public:
        SortHeap() : lastkey_(0) {}

        SortHeap(SortHeap const& rOther)
            : util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >(rOther),
              lastkey_(rOther.lastkey_), globalPass_(rOther.globalPass_)
        {
        }

        void Push(RenderItem* pItem, unsigned int uiKey);

        unsigned int Value() { return _numElements > 0 ? _elements[0].key_ : 0; }
        RenderItem* Get() { return _numElements > 0 ? _elements[0].elem_ : 0; }
        void Pop()
        {
            util::HeapPop_<util::TKeyPair_<RenderItem*, unsigned int>,
                           util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >,
                           util::GreaterEqOp<util::TKeyPair_<RenderItem*, unsigned int> > >(*this, 0);
        }

        unsigned int lastkey_;
        int globalPass_;
    };

    // GLOBAL: SWBF2 0x008174e0
    static util::Vector<SortHeap> m_opaqueQueues;

    static void internalResetState();

    static void internalStateStackInit();

    static void pcSetRenderState(D3DRENDERSTATETYPE eState, unsigned long ulValue);

    static void pcSetRenderState(RedRenderState eState, unsigned long ulValue)
    {
        pcSetRenderState((D3DRENDERSTATETYPE)eState, ulValue);
    }

    enum FOGFORBLEND_MODE
    {
        FOGFORBLEND_NORMAL = 0,
        FOGFORBLEND_ADD = 1,
        FOGFORBLEND_MODULATE = 2,
        FOGFORBLEND_MODULATE2X = 3
    };

    static void pcSetFogForBlendMode(FOGFORBLEND_MODE eMode);

    static void pcSetCullMode(pcRedCullT eCull);

    static void pcLoadFormat(const class pcRedVertexFormat* pFormat);

    static void pcSetStreamSource(unsigned int uiStream, const class pcRedVertexBuffer* pVertexBuffer);
    static void pcSetIndices(const class pcRedIndexBuffer* pIndexBuffer);

    static void pcSetSamplerState(unsigned int uiSampler, D3DSAMPLERSTATETYPE eType,
                                  unsigned int uiValue);

    static void pcSetTexture(unsigned int uiStage, const class RedTexture* pTexture);

    static void pcSetTextureStageState(unsigned int uiStage, D3DTEXTURESTAGESTATETYPE eType,
                                       unsigned long ulValue);

    static void pcSetTransform(D3DTRANSFORMSTATETYPE eState, const class PblMatrix& rMatrix);

    static void pcGetViewportExtents(float& fMinX, float& fMinY, float& fMaxX, float& fMaxY);

    static float pcHalfPixel() { return 0.5f; }

    static void pcClear(unsigned int uiFlags, RedColor color, float fZ, unsigned int uiStencil);

    static const D3DPRESENT_PARAMETERS& pcGetPresentParameters();
    static RedTexture* pcGetRenderTarget();
    static RedDepthSurface* pcGetDepthTarget();
    static void pcGetViewport(RedViewport& rViewport);
    static void pcSetRenderTarget(RedTexture* pTarget, RedDepthSurface* pDepth);

    static void pcCreateDepthSurface(unsigned int uiWidth, unsigned int uiHeight,
                                     RedDepthSurface** ppOut);
    static void pcReleaseDepthSurface(RedDepthSurface*& pSurface);
    static void pcGetSurfaceInfo(const RedTexture* pBuffer, RedSurfaceInfo& kBack,
                                 RedSurfaceInfo& kBuffer);
    static void pcGetPresentInfo(RedSurfaceInfo& kOut);
    static bool pcCanStretchFromTextures();
    static void pcCopyBackBuffer(const RECT* pSrc, const RedTexture* pDest,
                                 const RECT* pDestRect, const char* pcSite);
    static void pcCopyBackBufferRects(const RedTexture* pDest, const RECT* pSrc,
                                      const RECT* pDst, int iCount, const char* pcSite);
    static void pcCopyRenderTarget(const RECT* pSrc, const RedTexture* pSun,
                                   const RECT* pSunRect, const RedTexture* pSample,
                                   const RECT* pSampleRect, bool bCopySample,
                                   const char* pcSite);
    static void pcForgetCopyFailures(const RedTexture* pDest);
    static void pcQueryBegin(RedQuery*& pQuery);
    static bool pcQuerySupported();
    static bool pcQueryResult(RedQuery* pQuery, unsigned int& uiValue);
    static void pcQueryEnd(RedQuery* pQuery);
    static void pcQueryRelease(RedQuery* pQuery);
    static void pcWaitForGpu();
    static void pcGetScreenImageSize(unsigned int& uiWidth, unsigned int& uiHeight);
    static void pcLockFrontBuffer(RedLockedImage& kImage);
    static void pcUnlockFrontBuffer(RedLockedImage& kImage);
    static void pcGetAdapterIds(unsigned long& ulVendor, unsigned long& ulDevice);

    static RedTexture* pcGetBuffer(pcBufferT eBuffer);

    static bool pcGetUserNearClipPlaneEnable();

    static void pcSetFrontFace(pcRedFrontT eFront);

    static void pcSetViewport(const RedViewport& rViewport);

    static pcRedVertexShaderConstantRegister* pcLockVertexShaderConstants(int iFirst,
                                                                          int iCount);
    static void pcSetShadowMapTransform(const PblVector4& u, const PblVector4& v,
                                        const PblVector4& w);

    static void pcUnlockVertexShaderConstants(pcRedVertexShaderConstantRegister* pRegs);

    static void SetCamera(const RedCamera* pCamera);

    static void internalUpdateSceneConstants();

    static void GetFogRange(float& fStart, float& fEnd);

    // GLOBAL: SWBF2 0x007de348 -- 1,544 B, .data, and the one INITIALISED

    static pcRedVertexShaderConstants m_VSConstants;
    // GLOBAL: SWBF2 0x007f58f8 -- 24 B. The six stores internalResetState makes

    static D3DVIEWPORT9 m_viewport;
    // GLOBAL: SWBF2 0x007f5928 -- 0x4B7FFFFF = 16777215.0f = 2^24 - 1, which is

    static float m_fMaxZDepth;
    // GLOBAL: SWBF2 0x007f5930 -- internalResetState's only writer, and the

    static float m_screenAspectRatio;

    static float m_fNearSceneStart;
    static float m_fNearSceneEnd;
    static bool m_bIsNearScene;
    // GLOBAL: SWBF2 0x007fa02c -- IDirect3DDevice9::GetBackBuffer's out slot

    static RedGpuSurface* m_pBackBufferSurface;
    // GLOBAL: SWBF2 0x007fa030 -- GetDepthStencilSurface's out slot

    static RedGpuSurface* m_pDepthSurface;
    // GLOBAL: SWBF2 0x007fa040 -- set to 0, i.e. "the back buffer", right after

    static RedTexture* m_curRenderTarget;
    // GLOBAL: SWBF2 0x007fa044 -- a copy of m_pDepthSurface (0x006b6e47).
    static RedGpuSurface* m_curDepthTarget;
    // GLOBAL: SWBF2 0x007fa058 -- 840 B = 210 dwords, and 0x007fa3a0 is exactly

    static unsigned long m_curRenderStateMode[210];
    // GLOBAL: SWBF2 0x007fa3a0 -- 32 B, the eight RedTexture* the xorps/movdqu

    static RedTexture* m_curSetTextures[8];
    // GLOBAL: SWBF2 0x007fa3c0 -- 1,056 B. The dims are the TRAVERSAL's (eight

    static unsigned long m_curTextureStageState[8][33];
    // GLOBAL: SWBF2 0x007fa7e0 -- 896 B, sixteen samplers of fourteen types.
    static unsigned long m_curSamplerState[16][14];
    // GLOBAL: SWBF2 0x007fab60 -- 64 B, the memset at 0x006b6d94.
    static RedGpuVertexBuffer* m_curStream[16];

    // GLOBAL: SWBF2 0x007f60c8
    static RedGpuQuery* m_pVisibility[4048];
    // GLOBAL: SWBF2 0x007fa014
    static pcRedPrimitive* m_occlusionQueryShapes[4];

    // GLOBAL: SWBF2 0x007fa034
    static RedTexture* m_buffers[3];
    // GLOBAL: SWBF2 0x007fbe78
    static pcRedShader* m_systemShaders[6];
    // GLOBAL: SWBF2 0x007f5f04
    static RedGpuQuery* m_pd3dQuery;

    struct RenderStateUndo
    {
        D3DRENDERSTATETYPE state;
        unsigned long mode;
    };
    struct TextureStageStateUndo
    {
        unsigned int stage;
        D3DTEXTURESTAGESTATETYPE type;
        unsigned long value;
    };
    struct SamplerStateUndo
    {
        unsigned int sampler;
        D3DSAMPLERSTATETYPE type;
        unsigned int value;
    };

    // GLOBAL: SWBF2 0x007faba0
    static int m_iStateStackFrame;
    // GLOBAL: SWBF2 0x007faba4
    static unsigned int m_uiNumRenderStateUndo;
    // GLOBAL: SWBF2 0x007faba8 -- 1,024 B = 128 * 8, and pcSetRenderState

    static RenderStateUndo m_RenderStateUndo[128];
    // GLOBAL: SWBF2 0x007fafa8 -- 210 B, internalStateStackInit's first memset.
    static bool m_bIsRenderStateUndo[210];
    // GLOBAL: SWBF2 0x007fb07c
    static unsigned int m_uiNumTextureStageStateUndo;
    // GLOBAL: SWBF2 0x007fb080 -- 1,536 B = 128 * 12.
    static TextureStageStateUndo m_TextureStageStateUndo[128];
    // GLOBAL: SWBF2 0x007fb680 -- 264 B, the second memset (0x108).
    static bool m_bIsTextureStageStateUndo[8][33];
    // GLOBAL: SWBF2 0x007fb788 -- 1,536 B, and it is the 1,536 bytes between

    static SamplerStateUndo m_SamplerStateUndo[128];
    // GLOBAL: SWBF2 0x007fbd88
    static unsigned int m_uiNumSamplerStateUndo;
    // GLOBAL: SWBF2 0x007fbd90 -- 224 B, the third memset (0xE0).
    static bool m_bIsSamplerStateUndo[16][14];

    // GLOBAL: SWBF2 0x007f60bc -- pcSetFrontFace's redundant-set guard and its

    static pcRedFrontT m_FrontFace;
    // GLOBAL: SWBF2 0x007f60c0 / 0x007f60c4 -- the D3DCULL pair pcSetFrontFace

    static D3DCULL m_frontCull;
    static D3DCULL m_backCull;
    // GLOBAL: SWBF2 0x0086ac6c -- pdb_globals.tsv `RedRenderer::m_clearColor`,

    static RedColor m_clearColor;
public:
    static bool sLightingEnable;
    static float m_shadowIntensity;
    static RedCamera* m_camera;
    static bool m_bSetTransform_View;
    static bool m_bSetTransform_Projection;
    static bool m_bFogEnable;
    static RedViewport m_normalizedViewport;
    static float m_screenOffsetX;
    static float m_screenOffsetY;
    static int m_frameNumber;
    static float m_fWorldFogStart;
    static float m_fWorldFogEnd;
    static unsigned int m_curVisibilityIndex;
    static unsigned int m_occlusionQueryFlushOffset;
    static bool m_userNearClipPlaneEnable;
    static bool m_bStencilShadowZFail;
    static bool m_bScreenSpaceShadows;
    static float m_fStencilShadowLength;
    static int m_iImmediateMode;
    static unsigned int m_uiCurMatrixPoolOffset;
    static unsigned int m_curRenderItemOffset;
    static unsigned int m_uiCurLightingStatePoolOffset;
    static int m_bIsSetTransformViewUndo;
    static int m_bIsSetTransformProjectionUndo;
    static RedLightingState* m_pLightingState;
    static const pcRedVertexShader* m_curVertexShader;
    static const pcRedPixelShader* m_curPixelShader;
    static const pcRedVertexFormat* m_curFormat;
    static int m_PrevSortID;
    static pcRedShader* m_pPrevShader;
    static int m_uiPrevShaderState;
    static const PblMatrix* m_pmObjWorldPrev;
    static float m_fClipShiftX;
    static float m_fClipShiftXPrev;
    static PblMatrix m_mSceneViewProjection;
    static const PblMatrix* m_pmBoneMatricesPrev;
    static const pcRedPrimitive* m_pPrimPrev;
    static const RedLightingState* m_pLightingStatePrev;
    static RedColor m_colorFog;
    static PblMatrix m_mViewUndo;
    static PblMatrix m_mProjectionUndo;
    static PblMatrix m_mProjection;
    static PblMatrix m_mProjectionTemp;
    static PblPlane m_userNearClipPlane;
    static PblMatrix m_mViewProjection;
    __declspec(align(16)) static PblMatrix m_mView;
};

#ifdef OPENSWBF2_TEST
struct RedPacingState
{
    unsigned int uFps;
    unsigned long ulInterval;
    bool bWaitQuery;
    const char* pcTimer;
};
RedPacingState RedGetPacingState();

struct RedShaderConstantsProbe
{
    bool bProbed;
    bool bHlsl;
    float afConstants[8][4];
    float fReferenceTestOff;
    unsigned long ulDeviceAlphaTest;
    unsigned long ulHeldAlphaTest;
};
RedShaderConstantsProbe RedProbeShaderConstants(unsigned int uiRenderTypeHash);

struct RedShaderVariantProbe
{
    bool bProbed;
    bool bHlsl;
    unsigned int uiVariants;
    int aiVariant[3];
};
RedShaderVariantProbe RedProbeShaderVariant(unsigned int uiRenderTypeHash, unsigned int uiState, unsigned int uiPass,
                                            unsigned int uiSlot, unsigned int uiStage);
#endif

#endif
