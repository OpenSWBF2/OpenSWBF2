#ifndef SWBF2_GRAPHICS_PC_PCREDSHADER_H
#define SWBF2_GRAPHICS_PC_PCREDSHADER_H

#include <stddef.h>

#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblRef.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Util/RedLog.h"

#include "pcRedAutoSettings.h"
#include "pcRedBackend.h"

const unsigned int kuiNormalShader = 0xe68b9c52 /* "normal" */;
const unsigned int kuiFlareShader = 0x96834737 /* "Flare" */;
const unsigned int kuiHDRShader = 0xfeb6dbe1 /* "HDR" */;
const unsigned int kuiSampleShader = 0x96e382a7 /* "Sample" */;
const unsigned int kuiShimmerShader = 0x4cc5882a /* "refraction" */;

class PblFileChunk;
class RedShadingState;
class pcRedPixelShader;
class pcRedShader;
class pcRedShaderDef;
class pcRedVertexFormat;
class pcRedVertexShader;
struct RedMaterial;

namespace pcShaderPrograms
{
struct ProgramT;
}
struct RedShaderData;
struct RenderItem;

namespace pcShaderChunk
{
struct DescT;
struct StateT;
}

class PblMatrix;
class pcRedPrimitive;
struct RedLightingState;
struct RenderItem
{
    pcRedPrimitive* pPrim;
    pcRedShader* pRootShader;
    pcRedShader* pShaderChain[3];
    unsigned short uiShaderChainSize;
    unsigned short uiCurrentShader;
    unsigned int uiShaderState;
    PblMatrix* pmObjWorld;
    PblMatrix* pBoneMatrices;
    unsigned short numBoneMatrices;
    RedColor tweakColor;
    RedShadingState* pShadingState;
    unsigned int flags;
    RedGpuQuery* pVisibilityQuery;
    RedLightingState* pLightingState;
    unsigned int uiEnvState;
    float fStencilShadowLength;
    unsigned int unknown44;
    float fClipShiftX;

    RenderItem();

    void Free();

    ~RenderItem();
};
 
 
 

 
 
 
 
 
 
 
 
 
 
 
 
 
 

enum RenderPhaseT
{
    RENDERPHASE_OPAQUE = 1,
    RENDERPHASE_PRESHADOW_TRANSPARENT = 2,
    RENDERPHASE_SHADOW = 4,
    RENDERPHASE_POSTSHADOW = 8,
    RENDERPHASE_TRANSPARENT = 16,
    RENDERPHASE_POSTTRANSPARENT = 32,
    RENDERPHASE_ALL = 63,
    RENDERPHASE_FORCE_DWORD = 2147483647
};

class pcRedShaderDef
{
public:

    enum { MAX_PASSES = 4, SLOT_ENTRIES = 256 };

    pcRedShaderDef();
    pcRedShaderDef(const char* pcName);
    ~pcRedShaderDef();

    struct PassT
    {
        unsigned int uiPassCaps;
        pcRedVertexShader** apVertexShaders;
        pcRedPixelShader* pPixelShader;
    };

    struct StateT
    {
        unsigned int uiID;
        unsigned int uiNumPasses;
        PassT pass[MAX_PASSES];
    };

    struct FixedFunctionStateT
    {
        unsigned int uiNumPasses;
        unsigned int uiPassCaps[MAX_PASSES];
    };

    // FUNCTION: SWBF2 0x006ac930
    void InitFixedFunction(unsigned int uiVertexFormatSupport,
                           unsigned int uiNumStates,
                           const FixedFunctionStateT* const pStates);

    void BindOnRead(pcRedShader* pShader);

    void RemoveFromBindOnRead(pcRedShader* pShader);

    bool InitNamedPrograms(const pcShaderPrograms::ProgramT* const* apVertex, unsigned int uiVertex,
                           const pcShaderPrograms::ProgramT* const* apPixel, unsigned int uiPixel);

    bool DrawsNamedPrograms() const;

    void LoadVertexAndPixelShader(unsigned int uiState, unsigned int uiPass,
                                  unsigned int uiVertexShader) const;

    unsigned int GetPassCaps(unsigned int uiState, unsigned int uiPass) const
    {
        return m_states[uiState].pass[uiPass].uiPassCaps;
    }

    static bool AcceptState(unsigned int uiRenderTypeHash, unsigned int uiNumStates, unsigned int uiState,
                            bool& bRefused)
    {
        if (uiState < uiNumStates)
        {
            return true;
        }
        if (!bRefused)
        {
            bRefused = true;
            LOG(LogRender, Warning, "Shader definition 0x%08X has %u states, state %u refused", uiRenderTypeHash,
                uiNumStates, uiState);
        }
        return false;
    }

    void Reset();

    static void __cdecl Cleanup();

    void Read(PblFileChunk& chunk);

private:

    bool ReadPipeline(const pcShaderChunk::DescT& rDesc, const unsigned char* pBytes, const char*& rpcRefusal);

    bool ReadState(const pcShaderChunk::StateT& rState, unsigned int uiState);

    void DropShadersToBind();

public:
    const char* m_pcName;
    unsigned int m_uiNameHash;
    StateT* m_states;
    unsigned int m_uiNumStates;
    unsigned int m_uiVertexShaderPoolSize;
    unsigned int m_uiPixelShaderPoolSize;
    pcRedPixelShader** m_pixelShaderPool;
    pcRedVertexShader** m_vertexShaderPool;
    unsigned int m_uiVertexFormatSupport;
    PipelineT m_supportedPipeline;
    unsigned int m_uiNumShadersToBind;
    pcRedShader** m_apShadersToBind;
    bool m_bStateRefused;
    unsigned char m_aucFingerprint[32];
    bool m_bHlsl;

#ifdef OPENSWBF2_TEST
    const char* BoundSource() const;

    static unsigned int s_uiNullBinds;
#endif


    static unsigned int s_IDCount;

    // FUNCTION: SWBF2 0x006ac920
    static void __cdecl Init();
};
 
 
 
 
 
 

// VTABLE: SWBF2 0x00771bd8
class pcRedShader : public PblRef
{

    friend class RedRenderer;
    friend class pcRedShaderDef;

public:

    typedef unsigned int (pcRedShader::*GetStateFuncT)(const RenderItem*) const;
    typedef void (pcRedShader::*BeginFuncT)(unsigned int, unsigned int) const;
    typedef void (pcRedShader::*EndFuncT)(unsigned int, unsigned int) const;
    typedef void (pcRedShader::*RenderFuncT)(const RenderItem*, unsigned int) const;

    // FUNCTION: SWBF2 0x006ac5c0
    pcRedShader();

    // FUNCTION: SWBF2 0x006ac690
    // pcRedShader::~pcRedShader
    virtual ~pcRedShader()
    {
        if (m_pWaitDef)
        {
            m_pWaitDef->RemoveFromBindOnRead(this);
        }
    }

    // SYNTHETIC: SWBF2 0x006ac6b0
    // pcRedShader::`scalar deleting destructor'

    virtual RenderPhaseT GetRenderPhase(const RenderItem*, unsigned int) const = 0;
    virtual unsigned int GetID(unsigned int) const = 0;
    virtual unsigned int GetRenderTypeHash() const = 0;

    // FUNCTION: SWBF2 0x006ac820
    virtual RedShadingState* CreateShadingState() const
    {
        return 0;
    }

    // FUNCTION: SWBF2 0x006ad130
    virtual void SetData(const RedShaderData&)
    {
    }

    virtual void Bind() = 0;

    // FUNCTION: SWBF2 0x006ac860
    virtual unsigned int GetZPrepassState() const
    {
        return 0xffffffffu;
    }

    // FUNCTION: SWBF2 0x006ad010
    virtual void RenderZPrepass(const RenderItem*) const
    {
    }

    // FUNCTION: SWBF2 0x006ad140
    virtual bool SortAsZWritingTransparent() const
    {
        return false;
    }
    // FUNCTION: SWBF2 0x006ac9f0
    virtual bool IsTransparent() const
    {
        return false;
    }

    // FUNCTION: SWBF2 0x006ac830
    virtual unsigned short GetShaderChain(pcRedShader** const ppOut,
                                          unsigned short,
                                          const RenderItem*)
    {
        *ppOut = this;
        return 1;
    }

    virtual int GetDiffuseMapHash(const RenderItem*, int);

    // FUNCTION: SWBF2 0x006b1570
    unsigned int GetPassCaps(unsigned int uiState, unsigned int uiPass) const
    {
        return GetShaderDef()->GetPassCaps(uiState, uiPass);
    }

    void Render(const RenderItem* pItem, unsigned int uiPass) const
    {
        (this->*RenderFunc)(pItem, uiPass);
    }


    bool AcceptState(unsigned int uiState) const
    {
        pcRedShaderDef* pDef = GetShaderDef();
        return pcRedShaderDef::AcceptState(GetRenderTypeHash(), pDef->m_uiNumStates, uiState, pDef->m_bStateRefused);
    }

    unsigned int GetNoState(const RenderItem*) const
    {
        return 0xffffffffu;
    }
    // FUNCTION: SWBF2 0x006ac870
    static void __cdecl Init();

protected:

    virtual pcRedShader* _Create(unsigned int uiFlags,
                                 const unsigned int* pParams,
                                 unsigned int uiArg3,
                                 unsigned int uiArg4,
                                 const RedColor& color0,
                                 const RedColor& color1,
                                 float fArg7) const = 0;

    virtual void _Read(PblFileChunk&) const = 0;

    virtual void _StaticInit() const;

    virtual pcRedShaderDef* GetShaderDef() const = 0;
    virtual void InitFixedFunctionShaderDef() const {}

public:

    // FUNCTION: SWBF2 0x006ac7d0
    static pcRedShader* __cdecl Create(unsigned int uiNameHash,
                                       unsigned int uiFlags,
                                       const unsigned int* pParams,
                                       unsigned int uiArg3,
                                       unsigned int uiArg4,
                                       const RedColor& color0,
                                       const RedColor& color1,
                                       float fArg7);

enum
{
FACTORY_SLOTS = 256
}
;

    static PblHashTable<const pcRedShader, FACTORY_SLOTS> s_ShaderFactoryByRenderType;

    static const pcRedShaderDef* FindDef(unsigned int uiRenderTypeHash);

    static void __cdecl RefuseMissingDefinitions();


protected:

    // FUNCTION: SWBF2 0x006ad200
    static unsigned int __cdecl _Register(unsigned int uiHash, const pcRedShader* pFactory);

    // FUNCTION: SWBF2 0x006ad150
    void _BindPipeline(const GetStateFuncT* pGetState,
                       const BeginFuncT* pBegin,
                       const EndFuncT* pEnd,
                       const RenderFuncT* pRender);

public:

    static void __cdecl Read(PblFileChunk& chunk);
    static void __cdecl Cleanup();

    GetStateFuncT GetStateFunc;
    BeginFuncT BeginFunc;
    EndFuncT EndFunc;
    RenderFuncT RenderFunc;

    RedMaterial* m_material;

private:
    pcRedShaderDef* m_pWaitDef;
};

  
 
 
 
 

#define DECLARE_PC_RED_SHADER_METHODS(ShaderClass) \
public: \
virtual unsigned int GetID(unsigned int uiPass) const { return s_shaderDef.m_states[uiPass].uiID; } \
virtual unsigned int GetRenderTypeHash() const { return s_uiRenderTypeHash; } \
virtual void Bind() { _BindPipeline(GetStateFuncArray, BeginFuncArray, EndFuncArray, RenderFuncArray); } \
private: \
static pcRedShaderDef s_shaderDef; \
static unsigned int s_uiID; \
static ShaderClass s_Factory; \
static unsigned int s_uiRenderTypeHash; \
static GetStateFuncT GetStateFuncArray[MAX_PIPELINES]; \
static BeginFuncT BeginFuncArray[MAX_PIPELINES]; \
static EndFuncT EndFuncArray[MAX_PIPELINES]; \
static RenderFuncT RenderFuncArray[MAX_PIPELINES]; \
virtual pcRedShader* _Create(unsigned int uiFlags, const unsigned int* pParams, \
                            unsigned int uiNumParams, unsigned int uiMaterialFlags, \
                            const RedColor& color0, const RedColor& color1, \
                            float fArg7) const; \
virtual void _Read(PblFileChunk& chunk) const; \
virtual pcRedShaderDef* GetShaderDef() const { return &s_shaderDef; } \
void _InitPipelineFuncArray(); \
public:

#endif
