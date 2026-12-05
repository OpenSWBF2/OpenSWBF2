#include "pcRedShader.h"

#include "RedEngineFL/Memory/engineAlloc.h"
#include "RedEngineFL/Memory/RedMemory.h"

#include "pcRedRenderer.h"
#include "pcRenderTier.h"

#include <stdlib.h>
#include <string.h>

#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblCrtHeap.h"
#include "PebbleFL/Common/PblFile.h"
#include "pcRedPixelShader.h"
#include "pcRedVertexShader.h"
#include "pcShaderChunk.h"
#include "pcShaderPrograms.h"
#include "pcShaderVariant.h"

#pragma init_seg(lib)

void __cdecl PblTraceP(const char* Format, ...);
extern bool g_bNoRender;

static_assert(pcShaderChunk::MAX_PASSES <= pcRedShaderDef::MAX_PASSES, "a parsed state fits a definition state");
static_assert(pcShaderChunk::MAX_SLOTS < pcRedShaderDef::SLOT_ENTRIES, "every parsed slot has a table entry");
static_assert(pcRedShaderDef::SLOT_ENTRIES == 1u << 8, "the table holds every value of an 8-bit slot index");

// GLOBAL: SWBF2 0x007f4fe8
// pcRedShaderDef::s_IDCount
unsigned int pcRedShaderDef::s_IDCount;

// FUNCTION: SWBF2 0x006ac5c0
pcRedShader::pcRedShader()
{
    m_material = 0;
    m_pWaitDef = 0;
}

// FUNCTION: SWBF2 0x006ac5e0
pcRedShaderDef::pcRedShaderDef(const char* pcName)
    : m_pcName(pcName)
    , m_uiNameHash(PblHash(pcName))
    , m_uiNumStates(0)
    , m_uiVertexFormatSupport(0)
    , m_supportedPipeline(PIPELINE_FIXED)
{
    m_states = 0;
    m_pixelShaderPool = 0;
    m_vertexShaderPool = 0;
    m_uiNumShadersToBind = 0;
    m_apShadersToBind = 0;
    m_bStateRefused = false;
    m_bHlsl = false;
}

// FUNCTION: SWBF2 0x006ac640
pcRedShaderDef::pcRedShaderDef()
    : m_pcName(0)
    , m_uiNameHash(0)
    , m_uiNumStates(0)
    , m_uiVertexFormatSupport(0)
    , m_supportedPipeline(PIPELINE_FIXED)
{
    m_states = 0;
    m_pixelShaderPool = 0;
    m_vertexShaderPool = 0;
    m_uiNumShadersToBind = 0;
    m_apShadersToBind = 0;
    m_bStateRefused = false;
    m_bHlsl = false;
}

// FUNCTION: SWBF2 0x006ac6a0
pcRedShaderDef::~pcRedShaderDef()
{
    Reset();
}

// FUNCTION: SWBF2 0x006ac6e0
void pcRedShaderDef::BindOnRead(pcRedShader* pShader)
{
    if ((m_uiNumShadersToBind & 63) == 0)
    {
        pcRedShader** apShaders =
            (pcRedShader**)PblCrtAlloc((m_uiNumShadersToBind + 64) * sizeof(pcRedShader*));
        if (m_uiNumShadersToBind)
        {
            memcpy(apShaders, m_apShadersToBind, m_uiNumShadersToBind * sizeof(pcRedShader*));
            PblCrtFree(m_apShadersToBind);
        }
        m_apShadersToBind = apShaders;
    }
    m_apShadersToBind[m_uiNumShadersToBind++] = pShader;
    pShader->m_pWaitDef = this;
}

void pcRedShaderDef::RemoveFromBindOnRead(pcRedShader* pShader)
{
    unsigned int uiKept = 0;
    for (unsigned int i = 0; i < m_uiNumShadersToBind; ++i)
    {
        if (m_apShadersToBind[i] != pShader)
        {
            m_apShadersToBind[uiKept++] = m_apShadersToBind[i];
        }
    }
    m_uiNumShadersToBind = uiKept;
    if (m_uiNumShadersToBind == 0)
    {
        PblCrtFree(m_apShadersToBind);
        m_apShadersToBind = 0;
    }
    pShader->m_pWaitDef = 0;
}

void pcRedShaderDef::DropShadersToBind()
{
    for (unsigned int i = 0; i < m_uiNumShadersToBind; ++i)
    {
        m_apShadersToBind[i]->m_pWaitDef = 0;
    }
    PblCrtFree(m_apShadersToBind);
    m_apShadersToBind = 0;
    m_uiNumShadersToBind = 0;
}

// FUNCTION: SWBF2 0x006ac740
void __cdecl pcRedShader::Cleanup()
{
    for (PblHashTable<const pcRedShader, FACTORY_SLOTS>::Itor it = s_ShaderFactoryByRenderType.Begin();
         it != s_ShaderFactoryByRenderType.End(); ++it)
    {
        const pcRedShader* pShader = it;
        pShader->GetShaderDef()->Reset();
    }

    pcRedShaderDef::Cleanup();
}

// FUNCTION: SWBF2 0x006ac7c0
void __cdecl pcRedShaderDef::Cleanup()
{
    s_IDCount = 0;
}

// FUNCTION: SWBF2 0x006ac7d0
pcRedShader* __cdecl pcRedShader::Create(unsigned int uiNameHash,
                                         unsigned int uiFlags,
                                         const unsigned int* pParams,
                                         unsigned int uiArg3,
                                         unsigned int uiArg4,
                                         const RedColor& color0,
                                         const RedColor& color1,
                                         float fArg7)
{
    const pcRedShader* pFactory = s_ShaderFactoryByRenderType.Find(uiNameHash);
    if (pFactory)
    {
        return pFactory->_Create(uiFlags, pParams, uiArg3, uiArg4, color0, color1, fArg7);
    }

    return 0;
}

// FUNCTION: SWBF2 0x006ac850
int pcRedShader::GetDiffuseMapHash(const RenderItem*, int)
{
    return *(const int*)m_material;
}

// FUNCTION: SWBF2 0x006ac870
void __cdecl pcRedShader::Init()
{
    const unsigned int uiPipeline = RedRenderer::pcGetRenderCaps().pipeline;

    pcRedShaderDef::Init();

    for (PblHashTable<const pcRedShader, FACTORY_SLOTS>::Itor it = s_ShaderFactoryByRenderType.Begin();
         it != s_ShaderFactoryByRenderType.End(); ++it)
    {
        (*it)._StaticInit();
        if (uiPipeline == 0 || (*it).GetShaderDef()->m_uiNameHash == 0)
        {
            (*it).InitFixedFunctionShaderDef();
        }
    }
}

// FUNCTION: SWBF2 0x006ac920
void __cdecl pcRedShaderDef::Init()
{
    s_IDCount = 0;
}

// FUNCTION: SWBF2 0x006ac930
void pcRedShaderDef::InitFixedFunction(unsigned int uiVertexFormatSupport,
                                       unsigned int uiNumStates,
                                       const FixedFunctionStateT* const pStates)
{
    m_uiVertexFormatSupport = uiVertexFormatSupport;
    m_supportedPipeline = PIPELINE_FIXED;
    m_uiNumStates = uiNumStates;
    m_states = new StateT[uiNumStates];

    for (unsigned int i = 0; i < uiNumStates; ++i)
    {
        m_states[i].uiID = ++s_IDCount;
        const unsigned int uiNumPasses = pStates[i].uiNumPasses;
        m_states[i].uiNumPasses = uiNumPasses;

        for (unsigned int p = 0; p < uiNumPasses; ++p)
        {
            m_states[i].pass[p].uiPassCaps = pStates[i].uiPassCaps[p];
            m_states[i].pass[p].apVertexShaders = 0;
            m_states[i].pass[p].pPixelShader = 0;
        }
    }
}

// FUNCTION: SWBF2 0x006aca00
void pcRedShaderDef::LoadVertexAndPixelShader(unsigned int uiState, unsigned int uiPass,
                                              unsigned int uiVertexShader) const
{
    if (m_supportedPipeline == PIPELINE_FIXED)
    {
        if (DrawsNamedPrograms())
        {
            return;
        }
        RedRenderer::pcLoadVertexShader(0);
        RedRenderer::pcLoadPixelShader(0);
        dx::StateManager_DX::GetInstance().SetHlslPrograms(false);
#ifdef OPENSWBF2_TEST
        ++s_uiNullBinds;
#endif
    }
    else
    {
        RedRenderer::pcLoadVertexShader(m_states[uiState].pass[uiPass].apVertexShaders[uiVertexShader]);
        RedRenderer::pcLoadPixelShader(m_states[uiState].pass[uiPass].pPixelShader);
        bool bHlsl = m_bHlsl && m_states[uiState].pass[uiPass].pPixelShader != 0;
#ifdef OPENSWBF2_TEST
        bHlsl = bHlsl && !RenderTier::RetailShaders();
        s_uiNullBinds += m_states[uiState].pass[uiPass].apVertexShaders[uiVertexShader] == 0 ||
                                 m_states[uiState].pass[uiPass].pPixelShader == 0
                             ? 1
                             : 0;
#endif
        dx::StateManager_DX::GetInstance().SetHlslPrograms(bHlsl);
    }
}

// FUNCTION: SWBF2 0x006aca70
void __cdecl pcRedShader::Read(PblFileChunk& chunk)
{
    while (!chunk.IsDone())
    {
        PblFileChunk child = chunk.ReadNextChild();
        if (child._iId != CHUNK_ID('R', 'T', 'Y', 'P'))
        {
            continue;
        }

        char acName[256];
        child.ReadString(acName, 256);
        const unsigned int uiHash = PblHash(acName);
        PblTraceP("pcRedShader [%s]\tHash 0x%08x\n", acName, uiHash);

        const pcRedShader* pFactory = s_ShaderFactoryByRenderType.Find(uiHash);
        if (pFactory)
        {
            if (RedRenderer::pcGetRenderCaps().pipeline != PIPELINE_FIXED)
            {
                pFactory->_Read(chunk);
                const pcRedShaderDef* pDef = pFactory->GetShaderDef();
                if (pDef && pDef->m_uiNumStates)
                {
                    unsigned int uiVertexPrograms = 0;
                    unsigned int uiPixelPrograms = 0;
                    for (unsigned int i = 0; i < pDef->m_uiVertexShaderPoolSize; ++i)
                    {
                        uiVertexPrograms += pDef->m_vertexShaderPool[i] ? 1 : 0;
                    }
                    for (unsigned int i = 0; i < pDef->m_uiPixelShaderPoolSize; ++i)
                    {
                        uiPixelPrograms += pDef->m_pixelShaderPool[i] ? 1 : 0;
                    }
                    LOG(LogRender, Inform, "Shader definition %.63s: %s, %u vertex programs, %u pixel programs",
                        acName, pDef->m_bHlsl ? "hlsl" : "retail", uiVertexPrograms, uiPixelPrograms);
                }
            }
        }
        else
        {
            PblTraceP("Error: pcRedShader 0x%08x not found\n", uiHash);
        }
    }
}

const pcRedShaderDef* pcRedShader::FindDef(unsigned int uiRenderTypeHash)
{
    const pcRedShader* pFactory = s_ShaderFactoryByRenderType.Find(uiRenderTypeHash);
    return pFactory ? pFactory->GetShaderDef() : 0;
}

void __cdecl pcRedShader::RefuseMissingDefinitions()
{
    if (g_bNoRender)
    {
        return;
    }
    for (PblHashTable<const pcRedShader, FACTORY_SLOTS>::Itor it = s_ShaderFactoryByRenderType.Begin();
         it != s_ShaderFactoryByRenderType.End(); ++it)
    {
        const pcRedShader* pFactory = it;
        pcRedShaderDef* pDef = pFactory->GetShaderDef();
        if (pDef->m_uiNameHash == 0 || pDef->m_uiNumStates != 0 || pDef->m_bStateRefused)
        {
            continue;
        }
        pDef->m_bStateRefused = true;
        LOG(LogRender, Warning, "Render type 0x%08X has no shader definition (%s), its shaders draw nothing",
            pFactory->GetRenderTypeHash(), pDef->m_pcName ? pDef->m_pcName : "unnamed");
    }
}

#ifdef OPENSWBF2_TEST
unsigned int pcRedShaderDef::s_uiNullBinds;

const char* pcRedShaderDef::BoundSource() const
{
    if (m_supportedPipeline == PIPELINE_FIXED && m_vertexShaderPool != 0)
    {
        return RenderTier::RetailShaders() ? "retail" : "hlsl";
    }
    if (m_uiNumStates == 0)
    {
        return "none";
    }
    unsigned int uiPrograms = 0;
    unsigned int uiRetail = 0;
    for (unsigned int i = 0; i < m_uiVertexShaderPoolSize; ++i)
    {
        const pcRedVertexShader* pShader = m_vertexShaderPool[i];
        if (pShader)
        {
            ++uiPrograms;
            uiRetail += !m_bHlsl || pShader->GetBound() != pShader->m_pD3DVertexShader ? 1 : 0;
        }
    }
    for (unsigned int i = 0; i < m_uiPixelShaderPoolSize; ++i)
    {
        const pcRedPixelShader* pShader = m_pixelShaderPool[i];
        if (pShader)
        {
            ++uiPrograms;
            uiRetail += !m_bHlsl || pShader->GetBound() != pShader->m_pD3DPixelShader ? 1 : 0;
        }
    }
    if (uiPrograms == 0)
    {
        return "none";
    }
    if (uiRetail == 0)
    {
        return "hlsl";
    }
    return uiRetail == uiPrograms ? "retail" : "mixed";
}
#endif

namespace
{

void* CreateVertexProgram(void*, const unsigned char* pBytes, unsigned int uiSize)
{
    pcRedVertexShader* pShader = new pcRedVertexShader;
    if (pShader && !pShader->Read(pBytes, uiSize))
    {
        delete pShader;
        pShader = 0;
    }
    return pShader;
}

void* CreatePixelProgram(void*, const unsigned char* pBytes, unsigned int uiSize)
{
    pcRedPixelShader* pShader = new pcRedPixelShader;
    if (pShader && !pShader->Read(pBytes, uiSize))
    {
        delete pShader;
        pShader = 0;
    }
    return pShader;
}

void ReleaseProgram(void*, void* pProgram, bool bVertex)
{
    if (bVertex)
    {
        delete (pcRedVertexShader*)pProgram;
    }
    else
    {
        delete (pcRedPixelShader*)pProgram;
    }
}

bool FindEmbeddedProgram(void*, const unsigned char* pucHash, bool bVertex, pcShaderChunk::SubstituteT& rSubstitute)
{
    const pcShaderPrograms::ProgramT* pProgram = pcShaderPrograms::Find(pucHash);
    if (!pProgram || (pProgram->eKind == pcShaderPrograms::KIND_VERTEX) != bVertex)
    {
        return false;
    }
    rSubstitute.pBytes = pProgram->pBytes;
    rSubstitute.uiSize = pProgram->uiSize;
    return true;
}

bool CreateVariants(const pcShaderChunk::DescT& rDesc, pcRedPixelShader** ppPixelPool)
{
    for (unsigned int i = 0; i < rDesc.uiNumPixelPrograms; ++i)
    {
        pcRedPixelShader* pShader = ppPixelPool[i];
        if (!pShader)
        {
            continue;
        }
        const unsigned char* pucHash = rDesc.pPixelPrograms[i].aucHash;
        const pcShaderPrograms::ProgramT* apVariant[pcShaderVariant::MAX_VARIANTS + 1];
        const unsigned int uiVariants =
            pcShaderPrograms::FindVariants(pucHash, apVariant, pcShaderVariant::MAX_VARIANTS + 1);
        memcpy(pShader->m_aucHash, pucHash, sizeof(pShader->m_aucHash));
        if (uiVariants < 2)
        {
            continue;
        }
        if (uiVariants > pcShaderVariant::MAX_VARIANTS)
        {
            return false;
        }
        const unsigned char* apBytes[pcShaderVariant::MAX_VARIANTS];
        unsigned int auiSizes[pcShaderVariant::MAX_VARIANTS];
        for (unsigned int v = 0; v < uiVariants; ++v)
        {
            apBytes[v] = apVariant[v]->pBytes;
            auiSizes[v] = apVariant[v]->uiSize;
        }
        if (!pShader->CreateVariants(apBytes, auiSizes, uiVariants))
        {
            return false;
        }
    }
    return true;
}

bool CreatePools(const pcShaderChunk::DescT& rDesc, const unsigned char* pBytes,
                 const pcShaderChunk::CreateFuncsT& rFuncs, pcRedVertexShader** ppVertexPool,
                 pcRedPixelShader** ppPixelPool, const char*& rpcRefusal)
{
    if (!pcShaderChunk::CreatePrograms(rDesc, &FindEmbeddedProgram, 0, rFuncs, (void**)ppVertexPool,
                                       (void**)ppPixelPool, rpcRefusal))
    {
        return false;
    }
    const char* pcFailed = CreateVariants(rDesc, ppPixelPool) ? 0 : "variant program create failed";
#ifdef OPENSWBF2_TEST
    bool bRetail = true;
    for (unsigned int i = 0; i < rDesc.uiNumPixelPrograms && bRetail; ++i)
    {
        const pcShaderChunk::ProgramT& rProgram = rDesc.pPixelPrograms[i];
        bRetail = !ppPixelPool[i] || ppPixelPool[i]->ReadRetail(pBytes + rProgram.uiOffset, rProgram.uiSize);
    }
    for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms && bRetail; ++i)
    {
        const pcShaderChunk::ProgramT& rProgram = rDesc.pVertexPrograms[i];
        bRetail = !ppVertexPool[i] || ppVertexPool[i]->ReadRetail(pBytes + rProgram.uiOffset, rProgram.uiSize);
    }
    if (!bRetail && !pcFailed)
    {
        pcFailed = "retail program create failed";
    }
#endif
    if (pcFailed)
    {
        for (unsigned int i = 0; i < rDesc.uiNumPixelPrograms; ++i)
        {
            delete ppPixelPool[i];
            ppPixelPool[i] = 0;
        }
        for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms; ++i)
        {
            delete ppVertexPool[i];
            ppVertexPool[i] = 0;
        }
        rpcRefusal = pcFailed;
        return false;
    }
    return true;
}

}

bool pcRedShaderDef::DrawsNamedPrograms() const
{
#ifdef OPENSWBF2_TEST
    if (RenderTier::RetailShaders())
    {
        return false;
    }
#endif
    return m_supportedPipeline == PIPELINE_FIXED && m_vertexShaderPool != 0;
}

bool pcRedShaderDef::InitNamedPrograms(const pcShaderPrograms::ProgramT* const* apVertex, unsigned int uiVertex,
                                       const pcShaderPrograms::ProgramT* const* apPixel, unsigned int uiPixel)
{
    if (m_vertexShaderPool != 0)
    {
        return true;
    }
    if (g_bNoRender)
    {
        return false;
    }
    pcRedVertexShader** ppVertexPool = new pcRedVertexShader*[uiVertex];
    pcRedPixelShader** ppPixelPool = new pcRedPixelShader*[uiPixel];
    bool bCreated = true;
    for (unsigned int i = 0; i < uiVertex; ++i)
    {
        const pcShaderPrograms::ProgramT* pProgram = apVertex[i];
        ppVertexPool[i] = pProgram && pProgram->eKind == pcShaderPrograms::KIND_VERTEX
                              ? (pcRedVertexShader*)CreateVertexProgram(0, pProgram->pBytes, pProgram->uiSize)
                              : 0;
        bCreated = bCreated && ppVertexPool[i] != 0;
    }
    for (unsigned int i = 0; i < uiPixel; ++i)
    {
        const pcShaderPrograms::ProgramT* pProgram = apPixel[i];
        ppPixelPool[i] = pProgram && pProgram->eKind == pcShaderPrograms::KIND_PIXEL
                             ? (pcRedPixelShader*)CreatePixelProgram(0, pProgram->pBytes, pProgram->uiSize)
                             : 0;
        bCreated = bCreated && ppPixelPool[i] != 0;
    }
    if (!bCreated)
    {
        for (unsigned int i = 0; i < uiVertex; ++i)
        {
            delete ppVertexPool[i];
        }
        for (unsigned int i = 0; i < uiPixel; ++i)
        {
            delete ppPixelPool[i];
        }
        delete[] ppVertexPool;
        delete[] ppPixelPool;
        return false;
    }
    m_vertexShaderPool = ppVertexPool;
    m_uiVertexShaderPoolSize = uiVertex;
    m_pixelShaderPool = ppPixelPool;
    m_uiPixelShaderPoolSize = uiPixel;
    m_bHlsl = true;
    return true;
}

// FUNCTION: SWBF2 0x006acb60
void pcRedShaderDef::Read(PblFileChunk& chunk)
{
    PblFile* pFile = chunk._pFile;
    pFile->Seek(chunk._iNext, PblFile::SeekFromStart);
    pFile->SeekAlign(4);
    const int iStart = pFile->Tell();
    const unsigned int uiSize = chunk._iEnd > iStart ? (unsigned int)(chunk._iEnd - iStart) : 0;
    chunk._iNext = chunk._iEnd;
    const char* pcRefusal = chunk._iEnd > pFile->GetSize() ? "chunk past the end of the file" : 0;

    int iHeap = __RedTempHeap;
    unsigned char* pBytes = 0;
    if (uiSize && !pcRefusal)
    {
        if (iHeap >= 0)
        {
            pBytes = (unsigned char*)RedTryAllocFromHeap(iHeap, uiSize);
        }
        if (!pBytes)
        {
            iHeap = __RedCurrHeap;
            pBytes = (unsigned char*)RedTryAllocFromHeap(iHeap, uiSize);
        }
    }

    if (pBytes)
    {
        memset(pBytes, 0, uiSize);
        pFile->ReadData(pBytes, (int)uiSize);

        pcShaderChunk::DescT desc;
        pcShaderChunk::Init(desc);
        if (pcShaderChunk::Parse(pBytes, uiSize, desc, pcRefusal) && desc.bHasPipe)
        {
            ReadPipeline(desc, pBytes, pcRefusal);
        }
        pcShaderChunk::Free(desc);
        RedFreeToHeap(iHeap, pBytes, 0);
    }
    else if (uiSize && !pcRefusal)
    {
        pcRefusal = "out of memory";
    }

    if (pcRefusal)
    {
        LOG(LogRender, Warning, "Shader definition 0x%08X refused: %s", m_uiNameHash, pcRefusal);
    }

    if (m_uiNumShadersToBind && m_uiNumStates)
    {
        for (unsigned int i = 0; i < m_uiNumShadersToBind; ++i)
        {
            m_apShadersToBind[i]->m_pWaitDef = 0;
            m_apShadersToBind[i]->Bind();
        }

        PblCrtFree(m_apShadersToBind);
        m_apShadersToBind = 0;
        m_uiNumShadersToBind = 0;
    }
}

// FUNCTION: SWBF2 0x006acc20
bool pcRedShaderDef::ReadPipeline(const pcShaderChunk::DescT& rDesc, const unsigned char* pBytes,
                                  const char*& rpcRefusal)
{
    unsigned int uiUnmatched = 0;
    const char* pcNoHlsl = 0;
    if (!pcShaderChunk::AcceptPrograms(rDesc, &FindEmbeddedProgram, 0, uiUnmatched, pcNoHlsl))
    {
        if (m_uiNumStates == 0)
        {
            m_bStateRefused = true;
        }
        LOG(LogRender, Warning,
            "Shader definition %s refused: %u of the programs its passes use have no HLSL, shader programs from a "
            ".lvl are not loaded",
            m_pcName ? m_pcName : "unnamed", uiUnmatched);
        return false;
    }
    if (!RenderTier::AcceptShaderPipe(rDesc.uiPipeline, m_uiNameHash))
    {
        m_bStateRefused = true;
        return true;
    }
    const PipelineT eCaps = RedRenderer::pcGetRenderCaps().pipeline;
    if (eCaps == PIPELINE_FIXED || (eCaps == PIPELINE_PROG1 && rDesc.uiPipeline >= PIPELINE_PROG2))
    {
        return true;
    }
    if (!rDesc.bHasPrograms)
    {
        return true;
    }

    if (m_uiNumStates)
    {
        if (pcShaderChunk::DecideSecondChunk(m_aucFingerprint, rDesc) == pcShaderChunk::SECOND_CHUNK_SKIP)
        {
            return true;
        }
        rpcRefusal = "a different definition is already loaded";
        return false;
    }

    StateT* pStates = new StateT[rDesc.uiNumStates];
    pcRedPixelShader** ppPixelPool = new pcRedPixelShader*[rDesc.uiNumPixelPrograms];
    pcRedVertexShader** ppVertexPool = new pcRedVertexShader*[rDesc.uiNumVertexPrograms];
    pcShaderChunk::CreateFuncsT funcs;
    funcs.pfnCreateVertex = &CreateVertexProgram;
    funcs.pfnCreatePixel = &CreatePixelProgram;
    funcs.pfnRelease = &ReleaseProgram;
    funcs.pUser = 0;
    if (!pStates || !ppPixelPool || !ppVertexPool)
    {
        rpcRefusal = "out of memory";
    }
    const bool bHlsl = pcShaderChunk::HasSubstitutes(rDesc, &FindEmbeddedProgram, 0);
    if (rpcRefusal || !CreatePools(rDesc, pBytes, funcs, ppVertexPool, ppPixelPool, rpcRefusal))
    {
        delete[] pStates;
        delete[] ppPixelPool;
        delete[] ppVertexPool;
        return false;
    }
    memset(pStates, 0, rDesc.uiNumStates * sizeof(StateT));

    m_supportedPipeline = (PipelineT)rDesc.uiPipeline;
    m_uiVertexFormatSupport = rDesc.uiVertexFormatSupport;
    m_uiNumStates = rDesc.uiNumStates;
    m_uiVertexShaderPoolSize = rDesc.uiNumVertexPrograms;
    m_uiPixelShaderPoolSize = rDesc.uiNumPixelPrograms;
    m_states = pStates;
    m_pixelShaderPool = ppPixelPool;
    m_vertexShaderPool = ppVertexPool;

    bool bCommitted = true;
    for (unsigned int uiOrder = 0; uiOrder < m_uiNumStates && bCommitted; ++uiOrder)
    {
        for (unsigned int i = 0; i < m_uiNumStates && bCommitted; ++i)
        {
            if (rDesc.pStates[i].uiOrder == uiOrder)
            {
                bCommitted = ReadState(rDesc.pStates[i], i);
            }
        }
    }
    if (!bCommitted)
    {
        pcRedShader** apShadersToBind = m_apShadersToBind;
        const unsigned int uiNumShadersToBind = m_uiNumShadersToBind;
        m_apShadersToBind = 0;
        m_uiNumShadersToBind = 0;
        Reset();
        m_apShadersToBind = apShadersToBind;
        m_uiNumShadersToBind = uiNumShadersToBind;
        rpcRefusal = "out of memory";
        return false;
    }

    m_bHlsl = bHlsl;
    m_bStateRefused = false;
    pcShaderChunk::Fingerprint(rDesc, m_aucFingerprint);
    return true;
}

// FUNCTION: SWBF2 0x006ace30
bool pcRedShaderDef::ReadState(const pcShaderChunk::StateT& rState, unsigned int uiState)
{
    StateT& rOut = m_states[uiState];
    rOut.uiID = ++s_IDCount;
    for (unsigned int uiPass = 0; uiPass < rState.uiNumPasses; ++uiPass)
    {
        const pcShaderChunk::PassT& rPass = rState.aPass[uiPass];
        PassT& rOutPass = rOut.pass[uiPass];
        rOutPass.uiPassCaps = rPass.uiPassCaps;
        rOutPass.apVertexShaders = new pcRedVertexShader*[pcRedShaderDef::SLOT_ENTRIES];
        if (!rOutPass.apVertexShaders)
        {
            return false;
        }
        rOut.uiNumPasses = uiPass + 1;
        for (unsigned int uiSlot = 0; uiSlot < pcRedShaderDef::SLOT_ENTRIES; ++uiSlot)
        {
            const unsigned int uiProgram =
                uiSlot < pcShaderChunk::MAX_SLOTS ? rPass.auiVertexProgram[uiSlot] : pcShaderChunk::NO_PROGRAM;
            rOutPass.apVertexShaders[uiSlot] =
                uiProgram == pcShaderChunk::NO_PROGRAM ? 0 : m_vertexShaderPool[uiProgram];
        }
        rOutPass.pPixelShader =
            rPass.uiPixelProgram == pcShaderChunk::NO_PROGRAM ? 0 : m_pixelShaderPool[rPass.uiPixelProgram];
    }
    return true;
}

// FUNCTION: SWBF2 0x006ad020
void pcRedShaderDef::Reset()
{
    for (unsigned int i = 0; i < m_uiNumStates; ++i)
    {
        for (unsigned int j = 0; j < m_states[i].uiNumPasses; ++j)
        {
            delete[] m_states[i].pass[j].apVertexShaders;
        }
    }

    for (unsigned int i = 0; i < m_uiPixelShaderPoolSize; ++i)
    {
        delete m_pixelShaderPool[i];
    }

    for (unsigned int i = 0; i < m_uiVertexShaderPoolSize; ++i)
    {
        delete m_vertexShaderPool[i];
    }

    delete[] m_states;
    m_states = 0;
    delete[] m_pixelShaderPool;
    m_pixelShaderPool = 0;
    delete[] m_vertexShaderPool;
    m_vertexShaderPool = 0;
    m_uiNumStates = 0;
    m_uiVertexFormatSupport = 0;
    m_supportedPipeline = PIPELINE_FIXED;
    DropShadersToBind();
    m_bStateRefused = false;
    m_bHlsl = false;
}

// FUNCTION: SWBF2 0x006ad150
void pcRedShader::_BindPipeline(const GetStateFuncT* pGetState,
                                const BeginFuncT* pBegin,
                                const EndFuncT* pEnd,
                                const RenderFuncT* pRender)
{
    const int iPipeline = (int)RedRenderer::pcGetRenderCaps().pipeline;

    if (iPipeline != 0)
    {
        const pcRedShaderDef* pDef = GetShaderDef();
        if (pDef->m_uiNameHash != 0 && pDef->m_uiNumStates == 0)
        {
            GetStateFunc = &pcRedShader::GetNoState;
            BeginFunc = 0;
            EndFunc = 0;
            RenderFunc = 0;
            GetShaderDef()->BindOnRead(this);
            return;
        }
    }

    for (int i = PIPELINE_PROG2; i >= PIPELINE_FIXED; --i)
    {
        if (iPipeline < i || pRender[i] == 0)
        {
            continue;
        }
        if ((int)GetShaderDef()->m_supportedPipeline < i)
        {
            continue;
        }

        GetStateFunc = pGetState[i];
        BeginFunc = pBegin[i];
        EndFunc = pEnd[i];
        RenderFunc = pRender[i];
        return;
    }
}

// FUNCTION: SWBF2 0x006ad200
unsigned int __cdecl pcRedShader::_Register(unsigned int uiHash, const pcRedShader* pFactory)
{
    s_ShaderFactoryByRenderType.Store(uiHash, pFactory);

    return (unsigned int)s_ShaderFactoryByRenderType.GetNumEntries();
}

// FUNCTION: SWBF2 0x006ad230
void pcRedShader::_StaticInit() const
{
}

// LIBRARY: SWBF2 0x00752ad4
// _vsnprintf

extern unsigned int g_pcNormalShader;
extern unsigned int g_pcInterfaceShader;
extern unsigned int g_pcZPrepassShader;
extern unsigned int g_pcParticleShader;
extern unsigned int g_pcTerrainShader2;
extern unsigned int g_pcSkyFogShader;
extern unsigned int g_pcLightBeamShader;
extern unsigned int g_pcRainShader;
extern unsigned int g_pcSampleShader;
extern unsigned int g_pcFlareShader;
extern unsigned int g_pcClearShader;
extern unsigned int g_pcStencilShadowShader;
extern unsigned int g_pcShadowQuadShader;
extern unsigned int g_pcWaterShader;
extern unsigned int g_pcPreReflectionShader;
extern unsigned int g_pcNormalMapAdderShader;
extern unsigned int g_pcOceanShader;
extern unsigned int g_pcRefractionShader;
extern unsigned int g_pcDecalShader;
extern unsigned int g_pcFilterCopyShader;
extern unsigned int g_pcShieldShader;
extern unsigned int g_pcPerVertexDiffuseLightingShader;
extern unsigned int g_pcPerPixelDiffuseLightingShader;
extern unsigned int g_pcSpecularLightingShader;
extern unsigned int g_pcHDRShader;

// FUNCTION: SWBF2 0x006ad2c0
static int _link_pcNormalShader() { return ++g_pcNormalShader; }

// SYNTHETIC: SWBF2 0x004073c0
// `dynamic initializer for 's_pcNormalShaderLinked''

// GLOBAL: SWBF2 0x007f5040
// s_pcNormalShaderLinked
static unsigned int s_pcNormalShaderLinked = _link_pcNormalShader();

// FUNCTION: SWBF2 0x006ad290
static int _link_pcInterfaceShader() { return ++g_pcInterfaceShader; }

// SYNTHETIC: SWBF2 0x00407390
// `dynamic initializer for 's_pcInterfaceShaderLinked''

// GLOBAL: SWBF2 0x007f5858
// s_pcInterfaceShaderLinked
static unsigned int s_pcInterfaceShaderLinked = _link_pcInterfaceShader();

// FUNCTION: SWBF2 0x006ad3d0
static int _link_pcZPrepassShader() { return ++g_pcZPrepassShader; }

// SYNTHETIC: SWBF2 0x004074d0
// `dynamic initializer for 's_pcZPrepassShaderLinked''

// GLOBAL: SWBF2 0x007f5034
// s_pcZPrepassShaderLinked
static unsigned int s_pcZPrepassShaderLinked = _link_pcZPrepassShader();

// FUNCTION: SWBF2 0x006ad2e0
static int _link_pcParticleShader() { return ++g_pcParticleShader; }

// SYNTHETIC: SWBF2 0x004073e0
// `dynamic initializer for 's_pcParticleShaderLinked''

// GLOBAL: SWBF2 0x007f5044
// s_pcParticleShaderLinked
static unsigned int s_pcParticleShaderLinked = _link_pcParticleShader();

// FUNCTION: SWBF2 0x006ad3a0
static int _link_pcTerrainShader2() { return ++g_pcTerrainShader2; }

// SYNTHETIC: SWBF2 0x004074a0
// `dynamic initializer for 's_pcTerrainShader2Linked''

// GLOBAL: SWBF2 0x007f504c
// s_pcTerrainShader2Linked
static unsigned int s_pcTerrainShader2Linked = _link_pcTerrainShader2();

// FUNCTION: SWBF2 0x006ad370
static int _link_pcSkyFogShader() { return ++g_pcSkyFogShader; }

// SYNTHETIC: SWBF2 0x00407470
// `dynamic initializer for 's_pcSkyFogShaderLinked''

// GLOBAL: SWBF2 0x007f585c
// s_pcSkyFogShaderLinked
static unsigned int s_pcSkyFogShaderLinked = _link_pcSkyFogShader();

// FUNCTION: SWBF2 0x006ad2a0
static int _link_pcLightBeamShader() { return ++g_pcLightBeamShader; }

// SYNTHETIC: SWBF2 0x004073a0
// `dynamic initializer for 's_pcLightBeamShaderLinked''

// GLOBAL: SWBF2 0x007f5030
// s_pcLightBeamShaderLinked
static unsigned int s_pcLightBeamShaderLinked = _link_pcLightBeamShader();

// FUNCTION: SWBF2 0x006ad320
static int _link_pcRainShader() { return ++g_pcRainShader; }

// SYNTHETIC: SWBF2 0x00407420
// `dynamic initializer for 's_pcRainShaderLinked''

// GLOBAL: SWBF2 0x007f503c
// s_pcRainShaderLinked
static unsigned int s_pcRainShaderLinked = _link_pcRainShader();

// FUNCTION: SWBF2 0x006ad340
static int _link_pcSampleShader() { return ++g_pcSampleShader; }

// SYNTHETIC: SWBF2 0x00407440
// `dynamic initializer for 's_pcSampleShaderLinked''

// GLOBAL: SWBF2 0x007f5000
// s_pcSampleShaderLinked
static unsigned int s_pcSampleShaderLinked = _link_pcSampleShader();

// FUNCTION: SWBF2 0x006ad270
static int _link_pcFlareShader() { return ++g_pcFlareShader; }

// SYNTHETIC: SWBF2 0x00407370
// `dynamic initializer for 's_pcFlareShaderLinked''

// GLOBAL: SWBF2 0x007f5854
// s_pcFlareShaderLinked
static unsigned int s_pcFlareShaderLinked = _link_pcFlareShader();

// FUNCTION: SWBF2 0x006ad240
static int _link_pcClearShader() { return ++g_pcClearShader; }

// SYNTHETIC: SWBF2 0x00407340
// `dynamic initializer for 's_pcClearShaderLinked''

// GLOBAL: SWBF2 0x007f5860
// s_pcClearShaderLinked
static unsigned int s_pcClearShaderLinked = _link_pcClearShader();

// FUNCTION: SWBF2 0x006ad390
static int _link_pcStencilShadowShader() { return ++g_pcStencilShadowShader; }

// SYNTHETIC: SWBF2 0x00407490
// `dynamic initializer for 's_pcStencilShadowShaderLinked''

// GLOBAL: SWBF2 0x007f5024
// s_pcStencilShadowShaderLinked
static unsigned int s_pcStencilShadowShaderLinked = _link_pcStencilShadowShader();

// FUNCTION: SWBF2 0x006ad350
static int _link_pcShadowQuadShader() { return ++g_pcShadowQuadShader; }

// SYNTHETIC: SWBF2 0x00407450
// `dynamic initializer for 's_pcShadowQuadShaderLinked''

// GLOBAL: SWBF2 0x007f5014
// s_pcShadowQuadShaderLinked
static unsigned int s_pcShadowQuadShaderLinked = _link_pcShadowQuadShader();

// FUNCTION: SWBF2 0x006ad3c0
static int _link_pcWaterShader() { return ++g_pcWaterShader; }

// SYNTHETIC: SWBF2 0x004074c0
// `dynamic initializer for 's_pcWaterShaderLinked''

// GLOBAL: SWBF2 0x007f4ff8
// s_pcWaterShaderLinked
static unsigned int s_pcWaterShaderLinked = _link_pcWaterShader();

// FUNCTION: SWBF2 0x006ad310
static int _link_pcPreReflectionShader() { return ++g_pcPreReflectionShader; }

// SYNTHETIC: SWBF2 0x00407410
// `dynamic initializer for 's_pcPreReflectionShaderLinked''

// GLOBAL: SWBF2 0x007f502c
// s_pcPreReflectionShaderLinked
static unsigned int s_pcPreReflectionShaderLinked = _link_pcPreReflectionShader();

// FUNCTION: SWBF2 0x006ad2b0
static int _link_pcNormalMapAdderShader() { return ++g_pcNormalMapAdderShader; }

// SYNTHETIC: SWBF2 0x004073b0
// `dynamic initializer for 's_pcNormalMapAdderShaderLinked''

// GLOBAL: SWBF2 0x007f4ff4
// s_pcNormalMapAdderShaderLinked
static unsigned int s_pcNormalMapAdderShaderLinked = _link_pcNormalMapAdderShader();

// FUNCTION: SWBF2 0x006ad2d0
static int _link_pcOceanShader() { return ++g_pcOceanShader; }

// SYNTHETIC: SWBF2 0x004073d0
// `dynamic initializer for 's_pcOceanShaderLinked''

// GLOBAL: SWBF2 0x007f5028
// s_pcOceanShaderLinked
static unsigned int s_pcOceanShaderLinked = _link_pcOceanShader();

// FUNCTION: SWBF2 0x006ad330
static int _link_pcRefractionShader() { return ++g_pcRefractionShader; }

// SYNTHETIC: SWBF2 0x00407430
// `dynamic initializer for 's_pcRefractionShaderLinked''

// GLOBAL: SWBF2 0x007f5020
// s_pcRefractionShaderLinked
static unsigned int s_pcRefractionShaderLinked = _link_pcRefractionShader();

// FUNCTION: SWBF2 0x006ad250
static int _link_pcDecalShader() { return ++g_pcDecalShader; }

// SYNTHETIC: SWBF2 0x00407350
// `dynamic initializer for 's_pcDecalShaderLinked''

// GLOBAL: SWBF2 0x007f501c
// s_pcDecalShaderLinked
static unsigned int s_pcDecalShaderLinked = _link_pcDecalShader();

// FUNCTION: SWBF2 0x006ad260
static int _link_pcFilterCopyShader() { return ++g_pcFilterCopyShader; }

// SYNTHETIC: SWBF2 0x00407360
// `dynamic initializer for 's_pcFilterCopyShaderLinked''

// GLOBAL: SWBF2 0x007f4ff0
// s_pcFilterCopyShaderLinked
static unsigned int s_pcFilterCopyShaderLinked = _link_pcFilterCopyShader();

// FUNCTION: SWBF2 0x006ad360
static int _link_pcShieldShader() { return ++g_pcShieldShader; }

// SYNTHETIC: SWBF2 0x00407460
// `dynamic initializer for 's_pcShieldShaderLinked''

// GLOBAL: SWBF2 0x007f5038
// s_pcShieldShaderLinked
static unsigned int s_pcShieldShaderLinked = _link_pcShieldShader();

// FUNCTION: SWBF2 0x006ad300
static int _link_pcPerVertexDiffuseLightingShader() { return ++g_pcPerVertexDiffuseLightingShader; }

// SYNTHETIC: SWBF2 0x00407400
// `dynamic initializer for 's_pcPerVertexDiffuseLightingShaderLinked''

// GLOBAL: SWBF2 0x007f5048
// s_pcPerVertexDiffuseLightingShaderLinked
static unsigned int s_pcPerVertexDiffuseLightingShaderLinked = _link_pcPerVertexDiffuseLightingShader();

// FUNCTION: SWBF2 0x006ad2f0
static int _link_pcPerPixelDiffuseLightingShader() { return ++g_pcPerPixelDiffuseLightingShader; }

// SYNTHETIC: SWBF2 0x004073f0
// `dynamic initializer for 's_pcPerPixelDiffuseLightingShaderLinked''

// GLOBAL: SWBF2 0x007f5018
// s_pcPerPixelDiffuseLightingShaderLinked
static unsigned int s_pcPerPixelDiffuseLightingShaderLinked = _link_pcPerPixelDiffuseLightingShader();

// FUNCTION: SWBF2 0x006ad380
static int _link_pcSpecularLightingShader() { return ++g_pcSpecularLightingShader; }

// SYNTHETIC: SWBF2 0x00407480
// `dynamic initializer for 's_pcSpecularLightingShaderLinked''

// GLOBAL: SWBF2 0x007f5010
// s_pcSpecularLightingShaderLinked
static unsigned int s_pcSpecularLightingShaderLinked = _link_pcSpecularLightingShader();

// FUNCTION: SWBF2 0x006ad280
static int _link_pcHDRShader() { return ++g_pcHDRShader; }

// SYNTHETIC: SWBF2 0x00407380
// `dynamic initializer for 's_pcHDRShaderLinked''

// GLOBAL: SWBF2 0x007f500c
// s_pcHDRShaderLinked
static unsigned int s_pcHDRShaderLinked = _link_pcHDRShader();

// SYNTHETIC: SWBF2 0x004072e0
// `dynamic initializer for 'pcRedShader::s_ShaderFactoryByRenderType''

// GLOBAL: SWBF2 0x007f5050
// pcRedShader::s_ShaderFactoryByRenderType
PblHashTable<const pcRedShader, pcRedShader::FACTORY_SLOTS>
    pcRedShader::s_ShaderFactoryByRenderType;
