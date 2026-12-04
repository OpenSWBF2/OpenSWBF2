#include "pcShaderChunk.h"

#include <string.h>

#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblSha256.h"

namespace pcShaderChunk
{

namespace
{

enum
{
    MIN_STATE_BYTES = 24,
    MIN_PROGRAM_BYTES = 20,
    MIN_CODE_BYTES = 8
};

const unsigned int MAX_CHUNK_BYTES = 0x7FFFFFFFu;
const unsigned int END_TOKEN = 0x0000FFFFu;
const unsigned int VERSION_MASK = 0xFFFF0000u;
const unsigned int VERTEX_VERSION = 0xFFFE0000u;
const unsigned int PIXEL_VERSION = 0xFFFF0000u;

struct ChunkT
{
    unsigned int uiId;
    unsigned int uiData;
    unsigned int uiNext;
    unsigned int uiEnd;
};

struct ParseT
{
    const unsigned char* pBytes;
    DescT* pDesc;
    const char* pcRefusal;
    unsigned int uiStatesRead;
    unsigned int uiVertexRead;
    unsigned int uiPixelRead;
    bool bVertexPool;
    bool bPixelPool;
};

bool Refuse(ParseT& rParse, const char* pcRefusal)
{
    rParse.pcRefusal = pcRefusal;
    return false;
}

unsigned int Align(unsigned int uiOffset)
{
    return (uiOffset + 3) & ~3u;
}

unsigned int Read32(const unsigned char* pBytes, unsigned int uiOffset)
{
    return (unsigned int)pBytes[uiOffset] | ((unsigned int)pBytes[uiOffset + 1] << 8) |
           ((unsigned int)pBytes[uiOffset + 2] << 16) | ((unsigned int)pBytes[uiOffset + 3] << 24);
}

bool IsDone(const ChunkT& rChunk)
{
    return Align(rChunk.uiNext) >= rChunk.uiEnd;
}

unsigned int Size(const ChunkT& rChunk)
{
    return rChunk.uiEnd - rChunk.uiData;
}

bool NextChild(ParseT& rParse, ChunkT& rParent, ChunkT& rChild)
{
    const unsigned int uiHeader = Align(rParent.uiNext);
    if (rParent.uiEnd - uiHeader < 8)
    {
        return Refuse(rParse, "chunk past its parent");
    }
    const unsigned int uiSize = Read32(rParse.pBytes, uiHeader + 4);
    if (uiSize > rParent.uiEnd - uiHeader - 8)
    {
        return Refuse(rParse, "chunk past its parent");
    }
    rChild.uiId = Read32(rParse.pBytes, uiHeader);
    rChild.uiData = uiHeader + 8;
    rChild.uiNext = rChild.uiData;
    rChild.uiEnd = rChild.uiData + uiSize;
    rParent.uiNext = rChild.uiEnd;
    return true;
}

bool ParsePool(ParseT& rParse, ChunkT& rPool, bool bVertex)
{
    DescT& rDesc = *rParse.pDesc;
    if (!rDesc.bHasPrograms)
    {
        return Refuse(rParse, "pool before INFO");
    }
    bool& rbSeen = bVertex ? rParse.bVertexPool : rParse.bPixelPool;
    if (rbSeen)
    {
        return Refuse(rParse, "second pool");
    }
    rbSeen = true;

    const unsigned int uiProgramId = bVertex ? CHUNK_ID('V', 'S', '_', '_') : CHUNK_ID('P', 'S', '_', '_');
    const unsigned int uiDeclared = bVertex ? rDesc.uiNumVertexPrograms : rDesc.uiNumPixelPrograms;
    ProgramT* pPrograms = bVertex ? rDesc.pVertexPrograms : rDesc.pPixelPrograms;
    unsigned int& ruiRead = bVertex ? rParse.uiVertexRead : rParse.uiPixelRead;
    while (!IsDone(rPool))
    {
        ChunkT program;
        if (!NextChild(rParse, rPool, program))
        {
            return false;
        }
        if (program.uiId != uiProgramId)
        {
            continue;
        }
        if (ruiRead >= uiDeclared)
        {
            return Refuse(rParse, "pool overfill");
        }
        if (Size(program) < 4)
        {
            return Refuse(rParse, "program size");
        }
        const unsigned int uiSize = Read32(rParse.pBytes, program.uiData);
        if ((uiSize & 3) != 0 || uiSize < MIN_CODE_BYTES || uiSize > Size(program) - 4)
        {
            return Refuse(rParse, "program size");
        }
        const unsigned int uiOffset = program.uiData + 4;
        if (!ProgramTokens(rParse.pBytes + uiOffset, uiSize, bVertex))
        {
            return Refuse(rParse, "program tokens");
        }

        ProgramT& rProgram = pPrograms[ruiRead++];
        rProgram.uiSize = uiSize;
        rProgram.uiOffset = uiOffset;
        PblSha256(rParse.pBytes + uiOffset, uiSize, rProgram.aucHash);
    }
    return true;
}

bool ParsePass(ParseT& rParse, ChunkT& rPassChunk, StateT* pState, unsigned int& ruiPasses)
{
    const DescT& rDesc = *rParse.pDesc;
    if (!pState)
    {
        return Refuse(rParse, "PASS before state INFO");
    }

    PassT* pPass = 0;
    while (!IsDone(rPassChunk))
    {
        ChunkT item;
        if (!NextChild(rParse, rPassChunk, item))
        {
            return false;
        }
        switch (item.uiId)
        {
        case CHUNK_ID('P', 'V', 'S', '_'):
        {
            if (!pPass)
            {
                return Refuse(rParse, "PVS_ before pass INFO");
            }
            if (Size(item) < 8)
            {
                return Refuse(rParse, "PVS_ size");
            }
            const unsigned int uiSlot = Read32(rParse.pBytes, item.uiData);
            if (uiSlot >= MAX_SLOTS)
            {
                return Refuse(rParse, "slot");
            }
            const unsigned int uiProgram = Read32(rParse.pBytes, item.uiData + 4);
            if (uiProgram >= rDesc.uiNumVertexPrograms)
            {
                return Refuse(rParse, "vertex program index");
            }
            pPass->auiVertexProgram[uiSlot] = uiProgram;
            break;
        }

        case CHUNK_ID('P', 'P', 'S', '_'):
        {
            if (!pPass)
            {
                return Refuse(rParse, "PPS_ before pass INFO");
            }
            if (Size(item) < 4)
            {
                return Refuse(rParse, "PPS_ size");
            }
            const unsigned int uiProgram = Read32(rParse.pBytes, item.uiData);
            if (uiProgram >= rDesc.uiNumPixelPrograms)
            {
                return Refuse(rParse, "pixel program index");
            }
            pPass->uiPixelProgram = uiProgram;
            break;
        }

        case CHUNK_ID('I', 'N', 'F', 'O'):
            if (pPass)
            {
                return Refuse(rParse, "second pass INFO");
            }
            if (Size(item) < 4)
            {
                return Refuse(rParse, "INFO size");
            }
            if (ruiPasses >= MAX_PASSES)
            {
                return Refuse(rParse, "pass count");
            }
            pPass = &pState->aPass[ruiPasses++];
            pPass->uiPassCaps = Read32(rParse.pBytes, item.uiData);
            pPass->uiPixelProgram = NO_PROGRAM;
            for (unsigned int i = 0; i < MAX_SLOTS; ++i)
            {
                pPass->auiVertexProgram[i] = NO_PROGRAM;
            }
            break;
        }
    }
    if (!pPass)
    {
        return true;
    }
    if (pPass->uiPixelProgram == NO_PROGRAM)
    {
        return Refuse(rParse, "pass without a pixel program");
    }
    for (unsigned int i = 0; i < MAX_SLOTS; ++i)
    {
        if (pPass->auiVertexProgram[i] != NO_PROGRAM)
        {
            return true;
        }
    }
    return Refuse(rParse, "pass without a vertex program");
}

bool CountPresent(ParseT& rParse, ChunkT pipe, unsigned int& ruiStates, unsigned int& ruiVertex,
                  unsigned int& ruiPixel)
{
    ruiStates = 0;
    ruiVertex = 0;
    ruiPixel = 0;
    while (!IsDone(pipe))
    {
        ChunkT child;
        if (!NextChild(rParse, pipe, child))
        {
            return false;
        }
        if (child.uiId == CHUNK_ID('S', 'T', 'A', 'T'))
        {
            ++ruiStates;
            continue;
        }
        const bool bVertex = child.uiId == CHUNK_ID('V', 'S', 'P', '_');
        if (!bVertex && child.uiId != CHUNK_ID('P', 'S', 'P', '_'))
        {
            continue;
        }
        const unsigned int uiProgramId = bVertex ? CHUNK_ID('V', 'S', '_', '_') : CHUNK_ID('P', 'S', '_', '_');
        while (!IsDone(child))
        {
            ChunkT program;
            if (!NextChild(rParse, child, program))
            {
                return false;
            }
            if (program.uiId == uiProgramId)
            {
                ++(bVertex ? ruiVertex : ruiPixel);
            }
        }
    }
    return true;
}

bool ParseState(ParseT& rParse, ChunkT& rStat)
{
    DescT& rDesc = *rParse.pDesc;
    if (!rDesc.bHasPrograms)
    {
        return Refuse(rParse, "STAT before INFO");
    }

    StateT* pState = 0;
    unsigned int uiPasses = 0;
    while (!IsDone(rStat))
    {
        ChunkT child;
        if (!NextChild(rParse, rStat, child))
        {
            return false;
        }
        switch (child.uiId)
        {
        case CHUNK_ID('P', 'A', 'S', 'S'):
            if (!ParsePass(rParse, child, pState, uiPasses))
            {
                return false;
            }
            break;

        case CHUNK_ID('I', 'N', 'F', 'O'):
        {
            if (pState)
            {
                return Refuse(rParse, "second state INFO");
            }
            if (Size(child) < 8)
            {
                return Refuse(rParse, "INFO size");
            }
            const unsigned int uiState = Read32(rParse.pBytes, child.uiData);
            if (uiState >= rDesc.uiNumStates)
            {
                return Refuse(rParse, "state index");
            }
            if (rDesc.pStates[uiState].uiOrder != NO_STATE)
            {
                return Refuse(rParse, "state twice");
            }
            const unsigned int uiNumPasses = Read32(rParse.pBytes, child.uiData + 4);
            if (uiNumPasses == 0 || uiNumPasses > MAX_PASSES)
            {
                return Refuse(rParse, "pass count");
            }
            pState = &rDesc.pStates[uiState];
            pState->uiNumPasses = uiNumPasses;
            pState->uiOrder = rParse.uiStatesRead++;
            break;
        }
        }
    }

    if (pState && uiPasses != pState->uiNumPasses)
    {
        return Refuse(rParse, "pass count mismatch");
    }
    return true;
}

bool ParsePipe(ParseT& rParse, ChunkT& rPipe)
{
    DescT& rDesc = *rParse.pDesc;
    bool bInfo = false;
    while (!IsDone(rPipe))
    {
        ChunkT child;
        if (!NextChild(rParse, rPipe, child))
        {
            return false;
        }
        switch (child.uiId)
        {
        case CHUNK_ID('I', 'N', 'F', 'O'):
        {
            if (bInfo)
            {
                return Refuse(rParse, "second pipe INFO");
            }
            bInfo = true;
            if (Size(child) < 4)
            {
                return Refuse(rParse, "INFO size");
            }
            rDesc.bHasPipe = true;
            rDesc.uiPipeline = Read32(rParse.pBytes, child.uiData);
            if (rDesc.uiPipeline != PIPELINE_PROGRAMS)
            {
                return true;
            }
            if (Size(child) < 16)
            {
                return Refuse(rParse, "INFO size");
            }

            const unsigned int uiNumStates = Read32(rParse.pBytes, child.uiData + 4);
            const unsigned int uiNumVertex = Read32(rParse.pBytes, child.uiData + 8);
            const unsigned int uiNumPixel = Read32(rParse.pBytes, child.uiData + 12);
            const unsigned int uiLeft = rPipe.uiEnd - child.uiEnd;
            if (uiNumStates == 0 || uiNumVertex == 0 || uiNumPixel == 0 || uiNumStates > uiLeft / MIN_STATE_BYTES ||
                uiNumVertex > uiLeft / MIN_PROGRAM_BYTES || uiNumPixel > uiLeft / MIN_PROGRAM_BYTES)
            {
                return Refuse(rParse, "counts");
            }
            unsigned int uiStatesPresent = 0;
            unsigned int uiVertexPresent = 0;
            unsigned int uiPixelPresent = 0;
            if (!CountPresent(rParse, rPipe, uiStatesPresent, uiVertexPresent, uiPixelPresent))
            {
                return false;
            }
            if (uiNumStates > uiStatesPresent)
            {
                return Refuse(rParse, "state missing");
            }
            if (uiNumVertex > uiVertexPresent || uiNumPixel > uiPixelPresent)
            {
                return Refuse(rParse, "pool short");
            }

            rDesc.pStates = new StateT[uiNumStates];
            rDesc.pVertexPrograms = new ProgramT[uiNumVertex];
            rDesc.pPixelPrograms = new ProgramT[uiNumPixel];
            if (!rDesc.pStates || !rDesc.pVertexPrograms || !rDesc.pPixelPrograms)
            {
                return Refuse(rParse, "out of memory");
            }
            memset(rDesc.pStates, 0, uiNumStates * sizeof(StateT));
            memset(rDesc.pVertexPrograms, 0, uiNumVertex * sizeof(ProgramT));
            memset(rDesc.pPixelPrograms, 0, uiNumPixel * sizeof(ProgramT));
            for (unsigned int i = 0; i < uiNumStates; ++i)
            {
                rDesc.pStates[i].uiOrder = NO_STATE;
            }
            rDesc.uiNumStates = uiNumStates;
            rDesc.uiNumVertexPrograms = uiNumVertex;
            rDesc.uiNumPixelPrograms = uiNumPixel;
            rDesc.bHasPrograms = true;
            break;
        }

        case CHUNK_ID('S', 'T', 'A', 'T'):
            if (!ParseState(rParse, child))
            {
                return false;
            }
            break;

        case CHUNK_ID('P', 'S', 'P', '_'):
            if (!ParsePool(rParse, child, false))
            {
                return false;
            }
            break;

        case CHUNK_ID('V', 'S', 'P', '_'):
            if (!ParsePool(rParse, child, true))
            {
                return false;
            }
            break;
        }
    }

    if (rDesc.bHasPrograms)
    {
        if (rParse.uiVertexRead != rDesc.uiNumVertexPrograms || rParse.uiPixelRead != rDesc.uiNumPixelPrograms)
        {
            return Refuse(rParse, "pool short");
        }
        if (rParse.uiStatesRead != rDesc.uiNumStates)
        {
            return Refuse(rParse, "state missing");
        }
    }
    return true;
}

bool ParseRoot(ParseT& rParse, unsigned int uiSize)
{
    DescT& rDesc = *rParse.pDesc;
    if (uiSize > MAX_CHUNK_BYTES)
    {
        return Refuse(rParse, "chunk size");
    }

    bool bPipe = false;
    ChunkT root;
    root.uiId = 0;
    root.uiData = 0;
    root.uiNext = 0;
    root.uiEnd = uiSize;
    while (!IsDone(root))
    {
        ChunkT child;
        if (!NextChild(rParse, root, child))
        {
            return false;
        }
        switch (child.uiId)
        {
        case CHUNK_ID('R', 'T', 'Y', 'P'):
        {
            unsigned int uiLength = 0;
            while (uiLength < MAX_RENDER_TYPE - 1 && uiLength < Size(child) &&
                   rParse.pBytes[child.uiData + uiLength] != 0)
            {
                rDesc.acRenderType[uiLength] = (char)rParse.pBytes[child.uiData + uiLength];
                ++uiLength;
            }
            rDesc.acRenderType[uiLength] = 0;
            break;
        }

        case CHUNK_ID('P', 'I', 'P', 'E'):
            if (bPipe)
            {
                return Refuse(rParse, "second PIPE");
            }
            bPipe = true;
            if (!ParsePipe(rParse, child))
            {
                return false;
            }
            break;

        case CHUNK_ID('I', 'N', 'F', 'O'):
            if (Size(child) < 5)
            {
                return Refuse(rParse, "INFO size");
            }
            rDesc.bHasInfo = true;
            rDesc.uiNumPipelines = Read32(rParse.pBytes, child.uiData);
            rDesc.uiVertexFormatSupport = rParse.pBytes[child.uiData + 4];
            break;
        }
    }
    return true;
}

void ReleaseAll(const DescT& rDesc, const CreateFuncsT& rFuncs, void** apVertexPrograms, void** apPixelPrograms)
{
    for (unsigned int i = 0; i < rDesc.uiNumPixelPrograms; ++i)
    {
        if (apPixelPrograms[i])
        {
            rFuncs.pfnRelease(rFuncs.pUser, apPixelPrograms[i], false);
            apPixelPrograms[i] = 0;
        }
    }
    for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms; ++i)
    {
        if (apVertexPrograms[i])
        {
            rFuncs.pfnRelease(rFuncs.pUser, apVertexPrograms[i], true);
            apVertexPrograms[i] = 0;
        }
    }
}

}

void Init(DescT& rDesc)
{
    memset(&rDesc, 0, sizeof(rDesc));
}

void Free(DescT& rDesc)
{
    delete[] rDesc.pStates;
    delete[] rDesc.pVertexPrograms;
    delete[] rDesc.pPixelPrograms;
    Init(rDesc);
}

bool Parse(const unsigned char* pBytes, unsigned int uiSize, DescT& rDesc, const char*& rpcRefusal)
{
    ParseT parse;
    memset(&parse, 0, sizeof(parse));
    parse.pBytes = pBytes;
    parse.pDesc = &rDesc;
    const bool bParsed = ParseRoot(parse, uiSize);
    rpcRefusal = parse.pcRefusal;
    return bParsed;
}

bool HasSubstitutes(const DescT& rDesc, FindSubstituteT pfnFind, void* pUser)
{
    unsigned int uiUsed = 0;
    SubstituteT substitute;
    for (unsigned int uiState = 0; uiState < rDesc.uiNumStates; ++uiState)
    {
        const StateT& rState = rDesc.pStates[uiState];
        for (unsigned int uiPass = 0; uiPass < rState.uiNumPasses; ++uiPass)
        {
            const PassT& rPass = rState.aPass[uiPass];
            if (rPass.uiPixelProgram != NO_PROGRAM)
            {
                if (!pfnFind(pUser, rDesc.pPixelPrograms[rPass.uiPixelProgram].aucHash, false, substitute))
                {
                    return false;
                }
                ++uiUsed;
            }
            for (unsigned int uiSlot = 0; uiSlot < MAX_SLOTS; ++uiSlot)
            {
                const unsigned int uiProgram = rPass.auiVertexProgram[uiSlot];
                if (uiProgram == NO_PROGRAM)
                {
                    continue;
                }
                if (!pfnFind(pUser, rDesc.pVertexPrograms[uiProgram].aucHash, true, substitute))
                {
                    return false;
                }
                ++uiUsed;
            }
        }
    }
    return uiUsed != 0;
}

namespace
{

bool PassUses(const DescT& rDesc, unsigned int uiProgram, bool bVertex)
{
    for (unsigned int uiState = 0; uiState < rDesc.uiNumStates; ++uiState)
    {
        const StateT& rState = rDesc.pStates[uiState];
        for (unsigned int uiPass = 0; uiPass < rState.uiNumPasses; ++uiPass)
        {
            const PassT& rPass = rState.aPass[uiPass];
            if (!bVertex)
            {
                if (rPass.uiPixelProgram == uiProgram)
                {
                    return true;
                }
                continue;
            }
            for (unsigned int uiSlot = 0; uiSlot < MAX_SLOTS; ++uiSlot)
            {
                if (rPass.auiVertexProgram[uiSlot] == uiProgram)
                {
                    return true;
                }
            }
        }
    }
    return false;
}

}

bool AcceptPrograms(const DescT& rDesc, FindSubstituteT pfnFind, void* pUser, unsigned int& ruiUnmatched,
                    const char*& rpcRefusal)
{
    ruiUnmatched = 0;
    SubstituteT substitute;
    for (unsigned int i = 0; i < rDesc.uiNumPixelPrograms; ++i)
    {
        if (!pfnFind(pUser, rDesc.pPixelPrograms[i].aucHash, false, substitute) && PassUses(rDesc, i, false))
        {
            ++ruiUnmatched;
        }
    }
    for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms; ++i)
    {
        if (!pfnFind(pUser, rDesc.pVertexPrograms[i].aucHash, true, substitute) && PassUses(rDesc, i, true))
        {
            ++ruiUnmatched;
        }
    }
    rpcRefusal = ruiUnmatched ? "a program a pass uses has no HLSL" : 0;
    return ruiUnmatched == 0;
}

bool ProgramTokens(const unsigned char* pBytes, unsigned int uiSize, bool bVertex)
{
    if (!pBytes || (uiSize & 3) != 0 || uiSize < MIN_CODE_BYTES)
    {
        return false;
    }
    return (Read32(pBytes, 0) & VERSION_MASK) == (bVertex ? VERTEX_VERSION : PIXEL_VERSION) &&
           Read32(pBytes, uiSize - 4) == END_TOKEN;
}

bool CreatePrograms(const DescT& rDesc, FindSubstituteT pfnFind, void* pUser, const CreateFuncsT& rFuncs,
                    void** apVertexPrograms, void** apPixelPrograms, const char*& rpcRefusal)
{
    rpcRefusal = 0;
    for (unsigned int i = 0; i < rDesc.uiNumPixelPrograms; ++i)
    {
        apPixelPrograms[i] = 0;
    }
    for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms; ++i)
    {
        apVertexPrograms[i] = 0;
    }

    SubstituteT substitute;
    for (unsigned int i = 0; i < rDesc.uiNumPixelPrograms; ++i)
    {
        if (!pfnFind(pUser, rDesc.pPixelPrograms[i].aucHash, false, substitute))
        {
            continue;
        }
        apPixelPrograms[i] = rFuncs.pfnCreatePixel(rFuncs.pUser, substitute.pBytes, substitute.uiSize);
        if (!apPixelPrograms[i])
        {
            ReleaseAll(rDesc, rFuncs, apVertexPrograms, apPixelPrograms);
            rpcRefusal = "pixel program create failed";
            return false;
        }
    }
    for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms; ++i)
    {
        if (!pfnFind(pUser, rDesc.pVertexPrograms[i].aucHash, true, substitute))
        {
            continue;
        }
        apVertexPrograms[i] = rFuncs.pfnCreateVertex(rFuncs.pUser, substitute.pBytes, substitute.uiSize);
        if (!apVertexPrograms[i])
        {
            ReleaseAll(rDesc, rFuncs, apVertexPrograms, apPixelPrograms);
            rpcRefusal = "vertex program create failed";
            return false;
        }
    }
    return true;
}

void Fingerprint(const DescT& rDesc, unsigned char* pucFingerprint)
{
    const unsigned int auiHeader[5] = { rDesc.uiVertexFormatSupport, rDesc.uiPipeline, rDesc.uiNumStates,
                                        rDesc.uiNumVertexPrograms, rDesc.uiNumPixelPrograms };
    PblSha256(auiHeader, sizeof(auiHeader), pucFingerprint);

    struct StateLinkT
    {
        unsigned char aucPrevious[HASH_BYTES];
        StateT state;
    };
    static_assert(sizeof(StateLinkT) == HASH_BYTES + sizeof(StateT), "state link has no gap");
    StateLinkT stateLink;
    for (unsigned int i = 0; i < rDesc.uiNumStates; ++i)
    {
        memcpy(stateLink.aucPrevious, pucFingerprint, HASH_BYTES);
        stateLink.state = rDesc.pStates[i];
        PblSha256(&stateLink, sizeof(stateLink), pucFingerprint);
    }

    unsigned char aucProgramLink[HASH_BYTES * 2];
    for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms + rDesc.uiNumPixelPrograms; ++i)
    {
        const ProgramT& rProgram = i < rDesc.uiNumVertexPrograms
                                       ? rDesc.pVertexPrograms[i]
                                       : rDesc.pPixelPrograms[i - rDesc.uiNumVertexPrograms];
        memcpy(aucProgramLink, pucFingerprint, HASH_BYTES);
        memcpy(aucProgramLink + HASH_BYTES, rProgram.aucHash, HASH_BYTES);
        PblSha256(aucProgramLink, sizeof(aucProgramLink), pucFingerprint);
    }
}

SecondChunkT DecideSecondChunk(const unsigned char* pucLoaded, const DescT& rDesc)
{
    unsigned char aucFingerprint[HASH_BYTES];
    Fingerprint(rDesc, aucFingerprint);
    return memcmp(pucLoaded, aucFingerprint, HASH_BYTES) == 0 ? SECOND_CHUNK_SKIP : SECOND_CHUNK_REFUSE;
}

}
