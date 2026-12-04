#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "corpus_replay.h"
#include "testutil.h"
#include "PebbleFL/Common/PblSha256.h"
#include "RedEngineFL/Graphics/PC/pcShaderChunk.h"

namespace
{

typedef std::vector<unsigned char> BytesT;

struct SpecT
{
    unsigned int uiDeclStates;
    unsigned int uiDeclVertex;
    unsigned int uiDeclPixel;
    unsigned int uiVertexPrograms;
    unsigned int uiPixelPrograms;
    unsigned int uiSecondStateIndex;
    unsigned int uiDeclPasses;
    unsigned int uiPasses;
    unsigned int uiSlot;
    unsigned int uiVertexIndex;
    unsigned int uiPixelIndex;
    unsigned int uiVertexSize;
    unsigned int uiPixelSize;
    unsigned int uiProgramSeed;
    bool bPassBeforeStateInfo;
    bool bPvsBeforePassInfo;
    bool bStatBeforeInfo;
    bool bSecondPipe;
    bool bShortInfo;
    bool bSizePastChunk;
    bool bNoEndToken;
    bool bNoPixelProgram;
    bool bNoVertexProgram;
};

SpecT ValidSpec()
{
    SpecT s;
    memset(&s, 0, sizeof(s));
    s.uiDeclStates = 2;
    s.uiDeclVertex = 3;
    s.uiDeclPixel = 3;
    s.uiVertexPrograms = 3;
    s.uiPixelPrograms = 3;
    s.uiSecondStateIndex = 1;
    s.uiDeclPasses = 2;
    s.uiPasses = 2;
    s.uiSlot = 5;
    s.uiVertexIndex = 1;
    s.uiPixelIndex = 0;
    return s;
}

void Put32(BytesT& rBytes, unsigned int uiValue)
{
    rBytes.push_back((unsigned char)uiValue);
    rBytes.push_back((unsigned char)(uiValue >> 8));
    rBytes.push_back((unsigned char)(uiValue >> 16));
    rBytes.push_back((unsigned char)(uiValue >> 24));
}

void Append(BytesT& rBytes, const BytesT& rMore)
{
    rBytes.insert(rBytes.end(), rMore.begin(), rMore.end());
}

BytesT Chunk(const char* pcId, const BytesT& rBody)
{
    BytesT out(pcId, pcId + 4);
    Put32(out, (unsigned int)rBody.size());
    Append(out, rBody);
    while (out.size() & 3)
    {
        out.push_back(0);
    }
    return out;
}

BytesT Text(const char* pcText)
{
    return BytesT(pcText, pcText + strlen(pcText) + 1);
}

BytesT Words(unsigned int uiA)
{
    BytesT out;
    Put32(out, uiA);
    return out;
}

BytesT Words(unsigned int uiA, unsigned int uiB)
{
    BytesT out = Words(uiA);
    Put32(out, uiB);
    return out;
}

BytesT ProgramCode(bool bVertex, unsigned int uiIndex, unsigned int uiSeed, bool bEndToken)
{
    BytesT out;
    Put32(out, bVertex ? 0xFFFE0101u : 0xFFFF0101u);
    for (unsigned int i = 0; i < 2 + uiIndex; ++i)
    {
        Put32(out, 0x00000001u + uiIndex * 0x101u + i * 0x10001u + uiSeed * 0x1000001u);
    }
    Put32(out, bEndToken ? 0x0000FFFFu : 0x00000000u);
    return out;
}

BytesT ProgramChunk(const SpecT& rSpec, bool bVertex, unsigned int uiIndex)
{
    const BytesT code = ProgramCode(bVertex, uiIndex, rSpec.uiProgramSeed, !(rSpec.bNoEndToken && uiIndex == 0));
    unsigned int uiSize = (unsigned int)code.size();
    if (uiIndex == 0)
    {
        const unsigned int uiForced = bVertex ? rSpec.uiVertexSize : rSpec.uiPixelSize;
        if (uiForced)
        {
            uiSize = uiForced;
        }
        if (rSpec.bSizePastChunk && bVertex)
        {
            uiSize += 64;
        }
    }
    BytesT body = Words(uiSize);
    Append(body, code);
    return Chunk(bVertex ? "VS__" : "PS__", body);
}

BytesT PassChunk(unsigned int uiCaps, const BytesT& rPrograms, bool bInfoLast)
{
    BytesT body;
    if (!bInfoLast)
    {
        Append(body, Chunk("INFO", Words(uiCaps)));
    }
    Append(body, rPrograms);
    if (bInfoLast)
    {
        Append(body, Chunk("INFO", Words(uiCaps)));
    }
    return Chunk("PASS", body);
}

BytesT PipeBody(const SpecT& rSpec)
{
    BytesT info = Words(1, rSpec.uiDeclStates);
    Append(info, Words(rSpec.uiDeclVertex, rSpec.uiDeclPixel));
    if (rSpec.bShortInfo)
    {
        info.resize(10);
    }

    BytesT vertexPool;
    for (unsigned int i = 0; i < rSpec.uiVertexPrograms; ++i)
    {
        Append(vertexPool, ProgramChunk(rSpec, true, i));
    }
    BytesT pixelPool;
    for (unsigned int i = 0; i < rSpec.uiPixelPrograms; ++i)
    {
        Append(pixelPool, ProgramChunk(rSpec, false, i));
    }

    BytesT state0;
    BytesT firstPass = Chunk("PVS_", Words(0, 0));
    Append(firstPass, Chunk("PVS_", Words(rSpec.uiSlot, rSpec.uiVertexIndex)));
    Append(firstPass, Chunk("PPS_", Words(rSpec.uiPixelIndex)));
    if (rSpec.bPassBeforeStateInfo)
    {
        Append(state0, PassChunk(0x11, firstPass, rSpec.bPvsBeforePassInfo));
        Append(state0, Chunk("INFO", Words(0, rSpec.uiDeclPasses)));
    }
    else
    {
        Append(state0, Chunk("INFO", Words(0, rSpec.uiDeclPasses)));
        Append(state0, PassChunk(0x11, firstPass, rSpec.bPvsBeforePassInfo));
    }
    for (unsigned int i = 1; i < rSpec.uiPasses; ++i)
    {
        BytesT pass = Chunk("PVS_", Words(1, 2));
        Append(pass, Chunk("PPS_", Words(1)));
        Append(state0, PassChunk(0x22, pass, false));
    }

    BytesT state1 = Chunk("INFO", Words(rSpec.uiSecondStateIndex, 1));
    BytesT lastPass = rSpec.bNoVertexProgram ? BytesT() : Chunk("PVS_", Words(0, 0));
    if (!rSpec.bNoPixelProgram)
    {
        Append(lastPass, Chunk("PPS_", Words(2)));
    }
    Append(state1, PassChunk(0x33, lastPass, false));

    BytesT pipe;
    if (rSpec.bStatBeforeInfo)
    {
        Append(pipe, Chunk("STAT", state0));
        Append(pipe, Chunk("INFO", info));
    }
    else
    {
        Append(pipe, Chunk("INFO", info));
        Append(pipe, Chunk("STAT", state0));
    }
    Append(pipe, Chunk("VSP_", vertexPool));
    Append(pipe, Chunk("PSP_", pixelPool));
    Append(pipe, Chunk("STAT", state1));
    return pipe;
}

BytesT Build(const SpecT& rSpec)
{
    BytesT info = Words(1);
    info.push_back(26);

    BytesT out = Chunk("RTYP", Text("fuzztype"));
    Append(out, Chunk("NAME", Text("fuzztype.xml")));
    Append(out, Chunk("INFO", info));
    Append(out, Chunk("PIPE", PipeBody(rSpec)));
    if (rSpec.bSecondPipe)
    {
        Append(out, Chunk("PIPE", PipeBody(rSpec)));
    }
    return out;
}

struct CaseT
{
    const char* pcFile;
    const char* pcRefusal;
    SpecT spec;
};

std::vector<CaseT> Cases()
{
    std::vector<CaseT> out;
#define SHADER_CASE(File, Refusal, Change) \
    { \
        CaseT c; \
        c.pcFile = File; \
        c.pcRefusal = Refusal; \
        c.spec = ValidSpec(); \
        SpecT& s = c.spec; \
        Change; \
        out.push_back(c); \
    }
    SHADER_CASE("state-index.bin", "state index", s.uiSecondStateIndex = 2);
    SHADER_CASE("fifth-pass.bin", "pass count", (s.uiDeclPasses = 4, s.uiPasses = 5));
    SHADER_CASE("pass-before-state.bin", "PASS before state INFO", s.bPassBeforeStateInfo = true);
    SHADER_CASE("slot-255.bin", "slot", s.uiSlot = 255);
    SHADER_CASE("vs-program-index.bin", "vertex program index", s.uiVertexIndex = 3);
    SHADER_CASE("pvs-before-pass.bin", "PVS_ before pass INFO", s.bPvsBeforePassInfo = true);
    SHADER_CASE("ps-program-index.bin", "pixel program index", s.uiPixelIndex = 3);
    SHADER_CASE("num-passes-over.bin", "pass count mismatch", (s.uiDeclPasses = 3, s.uiPasses = 2));
    SHADER_CASE("pool-overfill.bin", "pool overfill", s.uiVertexPrograms = 4);
    SHADER_CASE("pool-short.bin", "pool short", s.uiPixelPrograms = 2);
    SHADER_CASE("count-huge.bin", "counts", s.uiDeclVertex = 0x10000000u);
    SHADER_CASE("count-zero.bin", "counts", s.uiDeclStates = 0);
    SHADER_CASE("stat-before-info.bin", "STAT before INFO", s.bStatBeforeInfo = true);
    SHADER_CASE("second-pipe.bin", "second PIPE", s.bSecondPipe = true);
    SHADER_CASE("ps-size-wrap.bin", "program size", s.uiPixelSize = 0x40000004u);
    SHADER_CASE("vs-size-negative.bin", "program size", s.uiVertexSize = 0xFFFFFFFCu);
    SHADER_CASE("size-past-chunk.bin", "program size", s.bSizePastChunk = true);
    SHADER_CASE("no-end-token.bin", "program tokens", s.bNoEndToken = true);
    SHADER_CASE("info-short.bin", "INFO size", s.bShortInfo = true);
    SHADER_CASE("pass-no-pixel.bin", "pass without a pixel program", s.bNoPixelProgram = true);
    SHADER_CASE("pass-no-vertex.bin", "pass without a vertex program", s.bNoVertexProgram = true);
    SHADER_CASE("states-over-present.bin", "state missing", (s.uiDeclStates = 8, s.uiDeclPasses = 4, s.uiPasses = 5));
#undef SHADER_CASE
    return out;
}

struct ExactT
{
    unsigned char* pBytes;
    unsigned int uiSize;

    explicit ExactT(const BytesT& rBytes)
        : pBytes((unsigned char*)malloc(rBytes.size() ? rBytes.size() : 1))
        , uiSize((unsigned int)rBytes.size())
    {
        if (uiSize)
        {
            memcpy(pBytes, &rBytes[0], uiSize);
        }
    }

    ~ExactT()
    {
        free(pBytes);
    }
};

struct DescHolderT
{
    pcShaderChunk::DescT desc;

    DescHolderT()
    {
        pcShaderChunk::Init(desc);
    }

    ~DescHolderT()
    {
        pcShaderChunk::Free(desc);
    }
};

void CheckCorpus(const char* pcFile)
{
    const std::vector<CaseT> cases = Cases();
    const char* pcExpected = 0;
    for (size_t i = 0; i < cases.size(); ++i)
    {
        if (strcmp(cases[i].pcFile, pcFile) == 0)
        {
            pcExpected = cases[i].pcRefusal;
        }
    }
    REQUIRE((pcExpected != 0));

    BytesT bytes;
    REQUIRE(LoadCorpusFile(std::string("tests\\corpus\\shdr\\") + pcFile, bytes));
    ExactT exact(bytes);
    DescHolderT holder;
    const char* pcRefusal = 0;
    const bool bAccepted = pcShaderChunk::Parse(exact.pBytes, exact.uiSize, holder.desc, pcRefusal);
    CHECK(!bAccepted);
    REQUIRE((pcRefusal != 0));
    CHECK(std::string(pcRefusal) == pcExpected);
}

struct CreateLogT
{
    std::set<void*> live;
    unsigned int uiCreated;
    unsigned int uiReleased;
    unsigned int uiBadRelease;
    unsigned int uiFailVertex;
    unsigned int uiFailPixel;
    unsigned int uiVertexCalls;
    unsigned int uiPixelCalls;
    unsigned int uiByteSum;
};

void* LogCreate(CreateLogT* pLog, const unsigned char* pBytes, unsigned int uiSize)
{
    for (unsigned int i = 0; i < uiSize; ++i)
    {
        pLog->uiByteSum += pBytes[i];
    }
    void* pHandle = malloc(1);
    pLog->live.insert(pHandle);
    ++pLog->uiCreated;
    return pHandle;
}

void* LogCreateVertex(void* pUser, const unsigned char* pBytes, unsigned int uiSize)
{
    CreateLogT* pLog = (CreateLogT*)pUser;
    if (pLog->uiVertexCalls++ == pLog->uiFailVertex)
    {
        return 0;
    }
    return LogCreate(pLog, pBytes, uiSize);
}

void* LogCreatePixel(void* pUser, const unsigned char* pBytes, unsigned int uiSize)
{
    CreateLogT* pLog = (CreateLogT*)pUser;
    if (pLog->uiPixelCalls++ == pLog->uiFailPixel)
    {
        return 0;
    }
    return LogCreate(pLog, pBytes, uiSize);
}

void LogRelease(void* pUser, void* pProgram, bool)
{
    CreateLogT* pLog = (CreateLogT*)pUser;
    if (pLog->live.erase(pProgram) != 1)
    {
        ++pLog->uiBadRelease;
        return;
    }
    free(pProgram);
    ++pLog->uiReleased;
}

void InitLog(CreateLogT& rLog, pcShaderChunk::CreateFuncsT& rFuncs)
{
    rLog.live.clear();
    rLog.uiCreated = 0;
    rLog.uiReleased = 0;
    rLog.uiBadRelease = 0;
    rLog.uiFailVertex = 0xFFFFFFFFu;
    rLog.uiFailPixel = 0xFFFFFFFFu;
    rLog.uiVertexCalls = 0;
    rLog.uiPixelCalls = 0;
    rLog.uiByteSum = 0;
    rFuncs.pfnCreateVertex = &LogCreateVertex;
    rFuncs.pfnCreatePixel = &LogCreatePixel;
    rFuncs.pfnRelease = &LogRelease;
    rFuncs.pUser = &rLog;
}

void ReleaseAll(CreateLogT& rLog, const pcShaderChunk::CreateFuncsT& rFuncs, std::vector<void*>& rPrograms)
{
    for (size_t i = 0; i < rPrograms.size(); ++i)
    {
        if (rPrograms[i])
        {
            rFuncs.pfnRelease(&rLog, rPrograms[i], false);
        }
    }
}

struct OwnT
{
    const pcShaderChunk::DescT* pDesc;
    const unsigned char* pBytes;
};

bool FindOwn(void* pUser, const unsigned char* pucHash, bool bVertex, pcShaderChunk::SubstituteT& rSubstitute)
{
    const OwnT& rOwn = *(const OwnT*)pUser;
    const unsigned int uiCount = bVertex ? rOwn.pDesc->uiNumVertexPrograms : rOwn.pDesc->uiNumPixelPrograms;
    const pcShaderChunk::ProgramT* pPrograms = bVertex ? rOwn.pDesc->pVertexPrograms : rOwn.pDesc->pPixelPrograms;
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        if (memcmp(pPrograms[i].aucHash, pucHash, pcShaderChunk::HASH_BYTES) == 0)
        {
            rSubstitute.pBytes = rOwn.pBytes + pPrograms[i].uiOffset;
            rSubstitute.uiSize = pPrograms[i].uiSize;
            return true;
        }
    }
    return false;
}

bool CreateOwn(const pcShaderChunk::DescT& rDesc, const unsigned char* pBytes,
               const pcShaderChunk::CreateFuncsT& rFuncs, void** apVertexPrograms, void** apPixelPrograms,
               const char*& rpcRefusal)
{
    OwnT own;
    own.pDesc = &rDesc;
    own.pBytes = pBytes;
    return pcShaderChunk::CreatePrograms(rDesc, &FindOwn, &own, rFuncs, apVertexPrograms, apPixelPrograms, rpcRefusal);
}

void CheckFailedCreate(bool bVertex, unsigned int uiFail)
{
    const BytesT bytes = Build(ValidSpec());
    ExactT exact(bytes);
    DescHolderT holder;
    const char* pcRefusal = 0;
    REQUIRE(pcShaderChunk::Parse(exact.pBytes, exact.uiSize, holder.desc, pcRefusal));

    CreateLogT log;
    pcShaderChunk::CreateFuncsT funcs;
    InitLog(log, funcs);
    (bVertex ? log.uiFailVertex : log.uiFailPixel) = uiFail;
    std::vector<void*> vertex(holder.desc.uiNumVertexPrograms, (void*)1);
    std::vector<void*> pixel(holder.desc.uiNumPixelPrograms, (void*)1);
    const bool bCreated =
        CreateOwn(holder.desc, exact.pBytes, funcs, &vertex[0], &pixel[0], pcRefusal);
    CHECK(!bCreated);
    CHECK((pcRefusal != 0));
    CHECK(log.uiCreated == log.uiReleased);
    CHECK(log.uiBadRelease == 0);
    CHECK(log.live.empty());
    for (size_t i = 0; i < vertex.size(); ++i)
    {
        CHECK(vertex[i] == (void*)0);
    }
    for (size_t i = 0; i < pixel.size(); ++i)
    {
        CHECK(pixel[i] == (void*)0);
    }
    if (bCreated)
    {
        std::vector<void*> all(vertex);
        all.insert(all.end(), pixel.begin(), pixel.end());
        ReleaseAll(log, funcs, all);
    }
}

unsigned int Word(const unsigned char* pBytes, unsigned int uiOffset)
{
    return (unsigned int)pBytes[uiOffset] | ((unsigned int)pBytes[uiOffset + 1] << 8) |
           ((unsigned int)pBytes[uiOffset + 2] << 16) | ((unsigned int)pBytes[uiOffset + 3] << 24);
}

bool ProgramsHold(const pcShaderChunk::ProgramT* pPrograms, unsigned int uiCount, const ExactT& rExact)
{
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        const pcShaderChunk::ProgramT& p = pPrograms[i];
        if (p.uiSize < 8 || (p.uiSize & 3) || p.uiOffset > rExact.uiSize || p.uiSize > rExact.uiSize - p.uiOffset)
        {
            return false;
        }
        if (Word(rExact.pBytes, p.uiOffset + p.uiSize - 4) != 0x0000FFFFu)
        {
            return false;
        }
    }
    return true;
}

bool Holds(const pcShaderChunk::DescT& rDesc, const ExactT& rExact)
{
    if (!rDesc.bHasPrograms)
    {
        return rDesc.pStates == 0 && rDesc.pVertexPrograms == 0 && rDesc.pPixelPrograms == 0;
    }
    if (rDesc.uiNumStates == 0 || rDesc.uiNumVertexPrograms == 0 || rDesc.uiNumPixelPrograms == 0)
    {
        return false;
    }
    for (unsigned int i = 0; i < rDesc.uiNumStates; ++i)
    {
        const pcShaderChunk::StateT& rState = rDesc.pStates[i];
        if (rState.uiNumPasses > pcShaderChunk::MAX_PASSES || rState.uiOrder >= rDesc.uiNumStates)
        {
            return false;
        }
        for (unsigned int p = 0; p < rState.uiNumPasses; ++p)
        {
            const pcShaderChunk::PassT& rPass = rState.aPass[p];
            if (rPass.uiPixelProgram != pcShaderChunk::NO_PROGRAM && rPass.uiPixelProgram >= rDesc.uiNumPixelPrograms)
            {
                return false;
            }
            for (unsigned int s = 0; s < pcShaderChunk::MAX_SLOTS; ++s)
            {
                const unsigned int uiProgram = rPass.auiVertexProgram[s];
                if (uiProgram != pcShaderChunk::NO_PROGRAM && uiProgram >= rDesc.uiNumVertexPrograms)
                {
                    return false;
                }
            }
        }
    }
    return ProgramsHold(rDesc.pVertexPrograms, rDesc.uiNumVertexPrograms, rExact) &&
           ProgramsHold(rDesc.pPixelPrograms, rDesc.uiNumPixelPrograms, rExact);
}

const unsigned int kauiFuzzValues[] = { 0u,          1u,          2u,          3u,          4u,          5u,
                                        8u,          16u,         254u,        255u,        256u,        0xFFFFu,
                                        0x10000u,    0x3FFFFFFFu, 0x40000000u, 0x40000004u, 0x7FFFFFFFu, 0x80000000u,
                                        0xFFFFFFFCu, 0xFFFFFFFFu, 0x0000FFFFu, 0xFFFE0101u, 0xFFFF0101u };

typedef std::vector<std::pair<size_t, size_t> > RangesT;

bool Opaque(const RangesT& rOpaque, size_t uiFirst, size_t uiBytes)
{
    for (size_t i = 0; i < rOpaque.size(); ++i)
    {
        if (uiFirst >= rOpaque[i].first && uiFirst + uiBytes <= rOpaque[i].second)
        {
            return true;
        }
    }
    return false;
}

RangesT ProgramInteriors(const pcShaderChunk::DescT& rDesc)
{
    RangesT ranges;
    for (unsigned int i = 0; i < rDesc.uiNumVertexPrograms + rDesc.uiNumPixelPrograms; ++i)
    {
        const pcShaderChunk::ProgramT& rProgram = i < rDesc.uiNumVertexPrograms
                                                      ? rDesc.pVertexPrograms[i]
                                                      : rDesc.pPixelPrograms[i - rDesc.uiNumVertexPrograms];
        ranges.push_back(std::make_pair((size_t)rProgram.uiOffset + 4, (size_t)rProgram.uiOffset + rProgram.uiSize - 4));
    }
    return ranges;
}

BytesT FuzzInput(const BytesT& rBase, unsigned int uiSeed, unsigned int uiIter, const RangesT& rOpaque,
                 bool& rbNeutral)
{
    std::mt19937 rng(uiSeed * 2654435761u + uiIter * 40503u + 1u);
    BytesT v(rBase);
    rbNeutral = true;
    const unsigned int uiOps = 1 + rng() % 3;
    for (unsigned int i = 0; i < uiOps && !v.empty(); ++i)
    {
        const unsigned int uiWord = (rng() % (unsigned int)((v.size() + 3) / 4)) * 4;
        switch (rng() % 6)
        {
        case 0:
        {
            const size_t uiByte = rng() % v.size();
            v[uiByte] ^= (unsigned char)(1u << (rng() % 8));
            rbNeutral = rbNeutral && Opaque(rOpaque, uiByte, 1);
            break;
        }

        case 1:
        case 2:
            if (uiWord + 4 <= v.size())
            {
                const unsigned int uiValue =
                    kauiFuzzValues[rng() % (sizeof(kauiFuzzValues) / sizeof(kauiFuzzValues[0]))];
                memcpy(&v[uiWord], &uiValue, 4);
                rbNeutral = rbNeutral && Opaque(rOpaque, uiWord, 4);
            }
            break;

        case 3:
            if (uiWord + 4 <= v.size())
            {
                unsigned int uiValue;
                memcpy(&uiValue, &v[uiWord], 4);
                uiValue += (rng() % 9) - 4;
                memcpy(&v[uiWord], &uiValue, 4);
                rbNeutral = rbNeutral && Opaque(rOpaque, uiWord, 4);
            }
            break;

        case 4:
        {
            const size_t uiSize = rng() % (v.size() + 1);
            rbNeutral = rbNeutral && uiSize == v.size();
            v.resize(uiSize);
            break;
        }

        case 5:
            if (uiWord + 8 <= v.size())
            {
                const unsigned int uiOther = (rng() % (unsigned int)(v.size() / 4)) * 4;
                unsigned char aucSwap[4];
                memcpy(aucSwap, &v[uiWord], 4);
                memcpy(&v[uiWord], &v[uiOther], 4);
                memcpy(&v[uiOther], aucSwap, 4);
                rbNeutral = rbNeutral && Opaque(rOpaque, uiWord, 4) && Opaque(rOpaque, uiOther, 4);
            }
            break;
        }
    }
    return v;
}

bool RunFuzz(unsigned int uiSeed, unsigned int uiCount)
{
    const BytesT base = Build(ValidSpec());
    RangesT opaque;
    {
        ExactT exact(base);
        DescHolderT holder;
        const char* pcRefusal = 0;
        if (!pcShaderChunk::Parse(exact.pBytes, exact.uiSize, holder.desc, pcRefusal))
        {
            printf("shader chunk fuzz FAIL the base chunk is refused: %s\n", pcRefusal ? pcRefusal : "-");
            return false;
        }
        opaque = ProgramInteriors(holder.desc);
    }
    unsigned int uiAccepted = 0;
    unsigned int uiRefused = 0;
    unsigned int uiNeutral = 0;
    unsigned int uiSum = 2166136261u;
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        bool bNeutral = false;
        const BytesT input = FuzzInput(base, uiSeed, i, opaque, bNeutral);
        uiNeutral += bNeutral ? 1 : 0;
        ExactT exact(input);
        DescHolderT holder;
        const char* pcRefusal = 0;
        if (!pcShaderChunk::Parse(exact.pBytes, exact.uiSize, holder.desc, pcRefusal))
        {
            if (!pcRefusal)
            {
                printf("shader chunk fuzz FAIL refused with no text: seed=%u iter=%u\n", uiSeed, i);
                return false;
            }
            if (bNeutral)
            {
                printf("shader chunk fuzz FAIL refused a change inside program code only (%s): seed=%u iter=%u\n",
                       pcRefusal, uiSeed, i);
                return false;
            }
            ++uiRefused;
            uiSum = (uiSum ^ (unsigned int)strlen(pcRefusal)) * 16777619u;
            continue;
        }
        if (!Holds(holder.desc, exact))
        {
            printf("shader chunk fuzz FAIL accepted description breaks an invariant: seed=%u iter=%u\n", uiSeed, i);
            return false;
        }
        ++uiAccepted;
        if (holder.desc.bHasPrograms)
        {
            CreateLogT log;
            pcShaderChunk::CreateFuncsT funcs;
            InitLog(log, funcs);
            std::vector<void*> vertex(holder.desc.uiNumVertexPrograms, (void*)0);
            std::vector<void*> pixel(holder.desc.uiNumPixelPrograms, (void*)0);
            if (!CreateOwn(holder.desc, exact.pBytes, funcs, &vertex[0], &pixel[0], pcRefusal))
            {
                printf("shader chunk fuzz FAIL create refused: seed=%u iter=%u\n", uiSeed, i);
                return false;
            }
            ReleaseAll(log, funcs, vertex);
            ReleaseAll(log, funcs, pixel);
            if (!log.live.empty() || log.uiBadRelease)
            {
                printf("shader chunk fuzz FAIL programs left: seed=%u iter=%u\n", uiSeed, i);
                return false;
            }
            uiSum = (uiSum ^ log.uiByteSum) * 16777619u;
        }
    }
    printf("shader-chunk-fuzz seed=%u count=%u accepted=%u refused=%u neutral=%u sum=0x%08x\n", uiSeed, uiCount,
           uiAccepted, uiRefused, uiNeutral, uiSum);
    if (uiNeutral == 0 || uiAccepted < uiNeutral || uiRefused == 0)
    {
        printf("shader chunk fuzz FAIL accepted=%u neutral=%u refused=%u: both paths must be reached\n", uiAccepted,
               uiNeutral, uiRefused);
        return false;
    }
    return true;
}

}

#define SHADER_CORPUS_TEST(Class, File) \
    TEST_CASE_NAMED(Class, "Unit::ShaderChunk::corpus " File, "[EngineFilter]") \
    { \
        CheckCorpus(File ".bin"); \
    }

SHADER_CORPUS_TEST(FShaderChunkCorpus1, "state-index")
SHADER_CORPUS_TEST(FShaderChunkCorpus2, "fifth-pass")
SHADER_CORPUS_TEST(FShaderChunkCorpus3, "pass-before-state")
SHADER_CORPUS_TEST(FShaderChunkCorpus4, "slot-255")
SHADER_CORPUS_TEST(FShaderChunkCorpus5, "vs-program-index")
SHADER_CORPUS_TEST(FShaderChunkCorpus6, "pvs-before-pass")
SHADER_CORPUS_TEST(FShaderChunkCorpus7, "ps-program-index")
SHADER_CORPUS_TEST(FShaderChunkCorpus8, "num-passes-over")
SHADER_CORPUS_TEST(FShaderChunkCorpus9, "pool-overfill")
SHADER_CORPUS_TEST(FShaderChunkCorpus10, "pool-short")
SHADER_CORPUS_TEST(FShaderChunkCorpus11, "count-huge")
SHADER_CORPUS_TEST(FShaderChunkCorpus12, "count-zero")
SHADER_CORPUS_TEST(FShaderChunkCorpus13, "stat-before-info")
SHADER_CORPUS_TEST(FShaderChunkCorpus14, "second-pipe")
SHADER_CORPUS_TEST(FShaderChunkCorpus15, "ps-size-wrap")
SHADER_CORPUS_TEST(FShaderChunkCorpus16, "vs-size-negative")
SHADER_CORPUS_TEST(FShaderChunkCorpus17, "size-past-chunk")
SHADER_CORPUS_TEST(FShaderChunkCorpus18, "no-end-token")
SHADER_CORPUS_TEST(FShaderChunkCorpus19, "info-short")
SHADER_CORPUS_TEST(FShaderChunkCorpus20, "pass-no-pixel")
SHADER_CORPUS_TEST(FShaderChunkCorpus21, "pass-no-vertex")
SHADER_CORPUS_TEST(FShaderChunkCorpus22, "states-over-present")

TEST_CASE_NAMED(FShaderChunkTest1, "Unit::ShaderChunk::corpus files match their builders", "[EngineFilter]")
{
    const std::vector<CaseT> cases = Cases();
    const char* pcGen = getenv("OPENSWBF2_GEN_CORPUS");
    for (size_t i = 0; i < cases.size(); ++i)
    {
        const BytesT built = Build(cases[i].spec);
        const std::string sRel = std::string("tests\\corpus\\shdr\\") + cases[i].pcFile;
        if (pcGen && pcGen[0] == '1')
        {
            CreateDirectoryA(RepoPath("tests\\corpus\\shdr").c_str(), 0);
            FILE* pFile = fopen(RepoPath(sRel).c_str(), "wb");
            REQUIRE(pFile);
            fwrite(&built[0], 1, built.size(), pFile);
            fclose(pFile);
        }
        BytesT bytes;
        REQUIRE(LoadCorpusFile(sRel, bytes));
        CHECK_MESSAGE(bytes == built, cases[i].pcFile);
    }
}

TEST_CASE_NAMED(FShaderChunkTest2, "Unit::ShaderChunk::failed create refuses the definition", "[EngineFilter]")
{
    CheckFailedCreate(true, 0);
    CheckFailedCreate(true, 1);
    CheckFailedCreate(true, 2);
    CheckFailedCreate(false, 0);
    CheckFailedCreate(false, 1);
    CheckFailedCreate(false, 2);
}

TEST_CASE_NAMED(FShaderChunkTest3, "Unit::ShaderChunk::valid chunk round-trips", "[EngineFilter]")
{
    const SpecT spec = ValidSpec();
    const BytesT bytes = Build(spec);
    ExactT exact(bytes);
    DescHolderT holder;
    const pcShaderChunk::DescT& d = holder.desc;
    const char* pcRefusal = 0;
    REQUIRE(pcShaderChunk::Parse(exact.pBytes, exact.uiSize, holder.desc, pcRefusal));
    CHECK((pcRefusal == 0));
    CHECK(std::string(d.acRenderType) == "fuzztype");
    CHECK(d.uiVertexFormatSupport == 26);
    CHECK(d.uiPipeline == 1);
    REQUIRE(d.bHasPrograms);
    REQUIRE(d.uiNumStates == 2);
    REQUIRE(d.uiNumVertexPrograms == 3);
    REQUIRE(d.uiNumPixelPrograms == 3);
    CHECK(Holds(d, exact));

    CHECK(d.pStates[0].uiOrder == 0);
    CHECK(d.pStates[1].uiOrder == 1);
    REQUIRE(d.pStates[0].uiNumPasses == 2);
    REQUIRE(d.pStates[1].uiNumPasses == 1);
    CHECK(d.pStates[0].aPass[0].uiPassCaps == 0x11);
    CHECK(d.pStates[0].aPass[1].uiPassCaps == 0x22);
    CHECK(d.pStates[1].aPass[0].uiPassCaps == 0x33);
    CHECK(d.pStates[0].aPass[0].uiPixelProgram == 0);
    CHECK(d.pStates[0].aPass[1].uiPixelProgram == 1);
    CHECK(d.pStates[1].aPass[0].uiPixelProgram == 2);
    for (unsigned int s = 0; s < pcShaderChunk::MAX_SLOTS; ++s)
    {
        CHECK(d.pStates[0].aPass[0].auiVertexProgram[s] == (s == 0 ? 0u : (s == 5 ? 1u : pcShaderChunk::NO_PROGRAM)));
        CHECK(d.pStates[0].aPass[1].auiVertexProgram[s] == (s == 1 ? 2u : pcShaderChunk::NO_PROGRAM));
        CHECK(d.pStates[1].aPass[0].auiVertexProgram[s] == (s == 0 ? 0u : pcShaderChunk::NO_PROGRAM));
    }

    for (unsigned int i = 0; i < 6; ++i)
    {
        const bool bVertex = i < 3;
        const BytesT code = ProgramCode(bVertex, i % 3, spec.uiProgramSeed, true);
        const pcShaderChunk::ProgramT& p = bVertex ? d.pVertexPrograms[i] : d.pPixelPrograms[i - 3];
        unsigned char aucHash[PBL_SHA256_BYTES];
        PblSha256(&code[0], code.size(), aucHash);
        REQUIRE(p.uiSize == code.size());
        CHECK(memcmp(exact.pBytes + p.uiOffset, &code[0], code.size()) == 0);
        CHECK(memcmp(p.aucHash, aucHash, PBL_SHA256_BYTES) == 0);
    }
}

TEST_CASE_NAMED(FShaderChunkTest4, "Unit::ShaderChunk::second chunk", "[EngineFilter]")
{
    const BytesT bytes = Build(ValidSpec());
    ExactT exact(bytes);
    DescHolderT loaded;
    DescHolderT same;
    const char* pcRefusal = 0;
    REQUIRE(pcShaderChunk::Parse(exact.pBytes, exact.uiSize, loaded.desc, pcRefusal));
    REQUIRE(pcShaderChunk::Parse(exact.pBytes, exact.uiSize, same.desc, pcRefusal));
    unsigned char aucLoaded[pcShaderChunk::HASH_BYTES];
    pcShaderChunk::Fingerprint(loaded.desc, aucLoaded);
    CHECK(pcShaderChunk::DecideSecondChunk(aucLoaded, same.desc) == pcShaderChunk::SECOND_CHUNK_SKIP);

    SpecT aSpecs[3] = { ValidSpec(), ValidSpec(), ValidSpec() };
    aSpecs[0].uiProgramSeed = 1;
    aSpecs[1].uiSlot = 6;
    aSpecs[2].uiPixelIndex = 1;
    for (unsigned int i = 0; i < 3; ++i)
    {
        const BytesT otherBytes = Build(aSpecs[i]);
        ExactT otherExact(otherBytes);
        DescHolderT other;
        REQUIRE(pcShaderChunk::Parse(otherExact.pBytes, otherExact.uiSize, other.desc, pcRefusal));
        CHECK(pcShaderChunk::DecideSecondChunk(aucLoaded, other.desc) == pcShaderChunk::SECOND_CHUNK_REFUSE);
    }
}

namespace
{

struct KnownT
{
    std::set<std::string> hashes;
};

const unsigned char kaucSubstitute[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };

std::string HashKey(const pcShaderChunk::ProgramT& rProgram)
{
    return std::string((const char*)rProgram.aucHash, pcShaderChunk::HASH_BYTES);
}

bool FindKnown(void* pUser, const unsigned char* pucHash, bool, pcShaderChunk::SubstituteT& rSubstitute)
{
    const KnownT* pKnown = (const KnownT*)pUser;
    if (!pKnown->hashes.count(std::string((const char*)pucHash, pcShaderChunk::HASH_BYTES)))
    {
        return false;
    }
    rSubstitute.pBytes = kaucSubstitute;
    rSubstitute.uiSize = sizeof(kaucSubstitute);
    return true;
}

}

TEST_CASE_NAMED(FShaderChunkTest6, "Unit::ShaderChunk::substitutes replace the programs a pass uses", "[EngineFilter]")
{
    SpecT spec = ValidSpec();
    spec.uiDeclVertex = 4;
    spec.uiVertexPrograms = 4;
    const BytesT bytes = Build(spec);
    ExactT exact(bytes);
    DescHolderT holder;
    const char* pcRefusal = 0;
    REQUIRE(pcShaderChunk::Parse(exact.pBytes, exact.uiSize, holder.desc, pcRefusal));
    const pcShaderChunk::DescT& d = holder.desc;
    REQUIRE(d.uiNumVertexPrograms == 4);
    REQUIRE(d.uiNumPixelPrograms == 3);

    KnownT known;
    CHECK(!pcShaderChunk::HasSubstitutes(d, &FindKnown, &known));
    for (unsigned int i = 0; i < 3; ++i)
    {
        known.hashes.insert(HashKey(d.pVertexPrograms[i]));
        CHECK(!pcShaderChunk::HasSubstitutes(d, &FindKnown, &known));
        known.hashes.insert(HashKey(d.pPixelPrograms[i]));
        CHECK(pcShaderChunk::HasSubstitutes(d, &FindKnown, &known) == (i == 2));
    }

    {
        CreateLogT log;
        pcShaderChunk::CreateFuncsT funcs;
        InitLog(log, funcs);
        std::vector<void*> vertex(d.uiNumVertexPrograms, (void*)1);
        std::vector<void*> pixel(d.uiNumPixelPrograms, (void*)1);
        REQUIRE(pcShaderChunk::CreatePrograms(d, &FindKnown, &known, funcs, &vertex[0], &pixel[0], pcRefusal));
        CHECK((pcRefusal == 0));
        CHECK(log.uiCreated == 6);
        CHECK(log.uiByteSum == 6 * 36);
        for (unsigned int i = 0; i < 3; ++i)
        {
            CAPTURE(i);
            CHECK((vertex[i] != 0));
            CHECK((pixel[i] != 0));
        }
        CHECK(vertex[3] == (void*)0);
        std::vector<void*> all(vertex);
        all.insert(all.end(), pixel.begin(), pixel.end());
        ReleaseAll(log, funcs, all);
        CHECK(log.live.empty());
    }
    {
        CreateLogT log;
        pcShaderChunk::CreateFuncsT funcs;
        InitLog(log, funcs);
        log.uiFailVertex = 1;
        std::vector<void*> vertex(d.uiNumVertexPrograms, (void*)1);
        std::vector<void*> pixel(d.uiNumPixelPrograms, (void*)1);
        CHECK(!pcShaderChunk::CreatePrograms(d, &FindKnown, &known, funcs, &vertex[0], &pixel[0], pcRefusal));
        CHECK((pcRefusal != 0));
        CHECK(log.uiCreated == 4);
        CHECK(log.uiReleased == 4);
        CHECK(log.live.empty());
        for (unsigned int i = 0; i < 3; ++i)
        {
            CHECK(vertex[i] == (void*)0);
            CHECK(pixel[i] == (void*)0);
        }
    }
}

TEST_CASE_NAMED(FShaderChunkTest7, "Unit::ShaderChunk::unmatched program refuses the chunk", "[EngineFilter]")
{
    SpecT spec = ValidSpec();
    spec.uiDeclVertex = 4;
    spec.uiVertexPrograms = 4;
    const BytesT bytes = Build(spec);
    ExactT exact(bytes);
    DescHolderT holder;
    const char* pcRefusal = 0;
    REQUIRE(pcShaderChunk::Parse(exact.pBytes, exact.uiSize, holder.desc, pcRefusal));
    const pcShaderChunk::DescT& d = holder.desc;
    REQUIRE(d.uiNumVertexPrograms == 4);
    REQUIRE(d.uiNumPixelPrograms == 3);

    KnownT known;
    for (unsigned int i = 0; i < 3; ++i)
    {
        known.hashes.insert(HashKey(d.pVertexPrograms[i]));
        known.hashes.insert(HashKey(d.pPixelPrograms[i]));
    }
    unsigned int uiUnmatched = 7;
    pcRefusal = "stale";
    CHECK(pcShaderChunk::AcceptPrograms(d, &FindKnown, &known, uiUnmatched, pcRefusal));
    CHECK(uiUnmatched == 0);
    CHECK((pcRefusal == 0));

    for (unsigned int i = 0; i < 3; ++i)
    {
        CAPTURE(i);
        KnownT fewer = known;
        fewer.hashes.erase(HashKey(i < 2 ? d.pPixelPrograms[i] : d.pVertexPrograms[i]));
        pcRefusal = 0;
        CHECK(!pcShaderChunk::AcceptPrograms(d, &FindKnown, &fewer, uiUnmatched, pcRefusal));
        CHECK(uiUnmatched == 1);
        REQUIRE((pcRefusal != 0));
        CHECK(std::string(pcRefusal).find("no HLSL") != std::string::npos);
    }

    KnownT none;
    CHECK(!pcShaderChunk::AcceptPrograms(d, &FindKnown, &none, uiUnmatched, pcRefusal));
    CHECK(uiUnmatched == 6);
}

TEST_CASE_NAMED(FShaderChunkTest5, "Unit::ShaderChunk::fuzz mutated chunks", "[StressFilter][OnRequest]")
{
    if (gFuzzDump)
    {
        REQUIRE(gFuzzOutPath[0] != 0);
        bool bNeutral = false;
        const BytesT input = FuzzInput(Build(ValidSpec()), gFuzzSeed, gFuzzIter, RangesT(), bNeutral);
        FILE* pFile = fopen(gFuzzOutPath, "wb");
        REQUIRE(pFile);
        const bool bWritten = input.empty() || fwrite(&input[0], 1, input.size(), pFile) == input.size();
        fclose(pFile);
        CHECK(bWritten);
        return;
    }
    CHECK(RunFuzz(gFuzzSeed, gFuzzCount ? gFuzzCount : 20000));
}
