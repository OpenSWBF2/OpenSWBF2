#pragma once

namespace pcShaderChunk
{

enum
{
    MAX_PASSES = 4,
    MAX_SLOTS = 255,
    HASH_BYTES = 32,
    MAX_RENDER_TYPE = 64,
    PIPELINE_PROGRAMS = 1
};

const unsigned int NO_PROGRAM = 0xFFFFFFFFu;
const unsigned int NO_STATE = 0xFFFFFFFFu;

struct ProgramT
{
    unsigned int uiOffset;
    unsigned int uiSize;
    unsigned char aucHash[HASH_BYTES];
};

struct PassT
{
    unsigned int uiPassCaps;
    unsigned int uiPixelProgram;
    unsigned int auiVertexProgram[MAX_SLOTS];
};

struct StateT
{
    unsigned int uiOrder;
    unsigned int uiNumPasses;
    PassT aPass[MAX_PASSES];
};

struct DescT
{
    char acRenderType[MAX_RENDER_TYPE];
    unsigned int uiNumPipelines;
    unsigned int uiVertexFormatSupport;
    bool bHasInfo;
    bool bHasPipe;
    bool bHasPrograms;
    unsigned int uiPipeline;
    unsigned int uiNumStates;
    StateT* pStates;
    unsigned int uiNumVertexPrograms;
    ProgramT* pVertexPrograms;
    unsigned int uiNumPixelPrograms;
    ProgramT* pPixelPrograms;
};

struct CreateFuncsT
{
    void* (*pfnCreateVertex)(void* pUser, const unsigned char* pBytes, unsigned int uiSize);
    void* (*pfnCreatePixel)(void* pUser, const unsigned char* pBytes, unsigned int uiSize);
    void (*pfnRelease)(void* pUser, void* pProgram, bool bVertex);
    void* pUser;
};

struct SubstituteT
{
    const unsigned char* pBytes;
    unsigned int uiSize;
};

typedef bool (*FindSubstituteT)(void* pUser, const unsigned char* pucHash, bool bVertex, SubstituteT& rSubstitute);

enum SecondChunkT
{
    SECOND_CHUNK_SKIP,
    SECOND_CHUNK_REFUSE
};

void Init(DescT& rDesc);

void Free(DescT& rDesc);

bool Parse(const unsigned char* pBytes, unsigned int uiSize, DescT& rDesc, const char*& rpcRefusal);

bool HasSubstitutes(const DescT& rDesc, FindSubstituteT pfnFind, void* pUser);

bool AcceptPrograms(const DescT& rDesc, FindSubstituteT pfnFind, void* pUser, unsigned int& ruiUnmatched,
                    const char*& rpcRefusal);

bool ProgramTokens(const unsigned char* pBytes, unsigned int uiSize, bool bVertex);

bool CreatePrograms(const DescT& rDesc, FindSubstituteT pfnFind, void* pUser, const CreateFuncsT& rFuncs,
                    void** apVertexPrograms, void** apPixelPrograms, const char*& rpcRefusal);

void Fingerprint(const DescT& rDesc, unsigned char* pucFingerprint);

SecondChunkT DecideSecondChunk(const unsigned char* pucLoaded, const DescT& rDesc);

}
