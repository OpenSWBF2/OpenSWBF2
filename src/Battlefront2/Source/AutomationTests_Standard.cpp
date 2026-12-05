#ifdef OPENSWBF2_TEST

#include <stdio.h>
#include <string.h>

#include "AutomationTest.h"
#include "pcCrash.h"
#include "Battlefront2/Platform/Pc/pcProgress.h"
#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblFile.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

bool FindParam(char const* pcParams, char const* pcKey, char* pcOut, size_t uSize)
{
    const size_t uKey = strlen(pcKey);
    char const* pc = pcParams;
    while (pc && *pc)
    {
        char const* pcEnd = strchr(pc, ',');
        const size_t uLen = pcEnd ? (size_t)(pcEnd - pc) : strlen(pc);
        if (uLen > uKey && strncmp(pc, pcKey, uKey) == 0 && pc[uKey] == ':')
        {
            const size_t uValue = uLen - uKey - 1;
            if (uValue >= uSize)
            {
                return false;
            }
            memcpy(pcOut, pc + uKey + 1, uValue);
            pcOut[uValue] = 0;
            return true;
        }
        pc = pcEnd ? pcEnd + 1 : 0;
    }
    return false;
}

bool KnownKeys(FAutomationTestBase& rTest, char const* pcParams, char const* const* ppcKeys, size_t uKeys)
{
    bool bOk = true;
    char const* pc = pcParams;
    while (pc && *pc)
    {
        char const* pcColon = strchr(pc, ':');
        char const* pcEnd = strchr(pc, ',');
        if (!pcColon || (pcEnd && pcColon > pcEnd))
        {
            rTest.AddError("parameter part without a key:value in \"%s\"", pcParams);
            return false;
        }
        bool bKnown = false;
        for (size_t i = 0; i < uKeys && !bKnown; ++i)
        {
            bKnown = strlen(ppcKeys[i]) == (size_t)(pcColon - pc) && strncmp(pc, ppcKeys[i], pcColon - pc) == 0;
        }
        if (!bKnown)
        {
            rTest.AddError("unknown parameter key %.*s in \"%s\"", (int)(pcColon - pc), pc, pcParams);
            bOk = false;
        }
        pc = pcEnd ? pcEnd + 1 : 0;
    }
    return bOk;
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameMemoryMiOptionsTest, "Game.Memory.MiOptions", EAutomationTestFlags::ProductFilter)

bool FGameMemoryMiOptionsTest::RunTest(char const* pcParameters)
{
    char const* pcVal = 0;
    int iLen = 0;
    bool bRejected = false;
    pcCrash::FindCommandArg("-mipurge", &pcVal, &iLen);
    const long lPurge = RedParseMiPurgeArg(pcVal, iLen, &bRejected);
    char acWant[256];
    _snprintf(acWant, sizeof(acWant) - 1,
              "Mimalloc options purge_delay=%ld retry_on_oom=0 arena_reserve=67108864 arena_eager_commit=0 "
              "reserve_os_memory=0 page_full_retain=-1",
              lPurge);
    acWant[sizeof(acWant) - 1] = 0;
    char acHave[256];
    TestTrue("the mimalloc options fit the line", RedMiFormatOptions(acHave, sizeof(acHave)));
    TestEqual("mimalloc options", acHave, acWant);
    return TestEqual("parameters", pcParameters, "");
}

namespace
{

unsigned int suTierShaderBegins;
unsigned int suTierShaderRenders;

class TierTestShader : public pcRedShader
{
public:
    TierTestShader()
    {
        GetStateFunc = 0;
        BeginFunc = 0;
        EndFunc = 0;
        RenderFunc = 0;
    }

    static unsigned int Hash()
    {
        return PblHash("TierTest");
    }

    static void Register()
    {
        static TierTestShader sFactory;
        static bool sbRegistered;
        if (!sbRegistered)
        {
            sbRegistered = true;
            saGetState[PIPELINE_PROG1] = (GetStateFuncT)&TierTestShader::GetState_Prog1;
            saBegin[PIPELINE_PROG1] = (BeginFuncT)&TierTestShader::Begin_Prog1;
            saEnd[PIPELINE_PROG1] = (EndFuncT)&TierTestShader::End_Prog1;
            saRender[PIPELINE_PROG1] = (RenderFuncT)&TierTestShader::Render_Prog1;
            _Register(Hash(), &sFactory);
        }
    }

    virtual RenderPhaseT GetRenderPhase(const RenderItem*, unsigned int) const
    {
        return RENDERPHASE_OPAQUE;
    }

    virtual unsigned int GetID(unsigned int uiState) const
    {
        return Def().m_states[uiState].uiID;
    }

    virtual unsigned int GetRenderTypeHash() const
    {
        return Hash();
    }

    virtual void Bind()
    {
        _BindPipeline(saGetState, saBegin, saEnd, saRender);
    }

    unsigned int GetState_Prog1(const RenderItem*) const
    {
        return 0;
    }

    void Begin_Prog1(unsigned int, unsigned int) const
    {
        ++suTierShaderBegins;
    }

    void End_Prog1(unsigned int, unsigned int) const
    {
    }

    void Render_Prog1(const RenderItem*, unsigned int) const
    {
        ++suTierShaderRenders;
    }

protected:
    virtual pcRedShader* _Create(unsigned int, const unsigned int*, unsigned int, unsigned int, const RedColor&,
                                 const RedColor&, float) const
    {
        TierTestShader* pShader = new TierTestShader;
        pShader->Bind();
        return pShader;
    }

    virtual void _Read(PblFileChunk& chunk) const
    {
        while (!chunk.IsDone())
        {
            PblFileChunk child = chunk.ReadNextChild();
            if (child._iId == CHUNK_ID('N', 'A', 'M', 'E'))
            {
                Def().Read(chunk);
            }
        }
    }

    virtual pcRedShaderDef* GetShaderDef() const
    {
        return &Def();
    }

private:
    static pcRedShaderDef& Def()
    {
        static pcRedShaderDef sDef("TierTest");
        return sDef;
    }

    static GetStateFuncT saGetState[MAX_PIPELINES];
    static BeginFuncT saBegin[MAX_PIPELINES];
    static EndFuncT saEnd[MAX_PIPELINES];
    static RenderFuncT saRender[MAX_PIPELINES];
};

pcRedShader::GetStateFuncT TierTestShader::saGetState[MAX_PIPELINES];
pcRedShader::BeginFuncT TierTestShader::saBegin[MAX_PIPELINES];
pcRedShader::EndFuncT TierTestShader::saEnd[MAX_PIPELINES];
pcRedShader::RenderFuncT TierTestShader::saRender[MAX_PIPELINES];

pcRedShader* CreateTierTestShader()
{
    return pcRedShader::Create(TierTestShader::Hash(), 0x203, 0, 0, 0, RedColor::WHITE, RedColor::BLACK, 32.0f);
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderTierShaderPipeTest, "Game.Render.TierShaderPipe", EAutomationTestFlags::ProductFilter)

bool FGameRenderTierShaderPipeTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"file", "waiting", "freed"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    char acFile[260];
    char acWaiting[4];
    char acFreed[260] = "0";
    FindParam(pcParameters, "freed", acFreed, sizeof(acFreed));
    if (!FindParam(pcParameters, "file", acFile, sizeof(acFile)) ||
        !FindParam(pcParameters, "waiting", acWaiting, sizeof(acWaiting)) ||
        (strcmp(acFreed, "0") != 0 && strcmp(acFreed, "1") != 0))
    {
        AddError("Game.Render.TierShaderPipe needs file:<path>,waiting:<0|1>[,freed:<0|1>], got \"%s\"", pcParameters);
        return false;
    }
    TierTestShader::Register();
    if (strcmp(acFreed, "1") == 0)
    {
        const pcRedShaderDef* pDef = pcRedShader::FindDef(TierTestShader::Hash());
        if (!TestTrue("the TierTest render type is registered", pDef != 0))
        {
            return false;
        }
        TestEqual("TierTest states before the chunk", (int)pDef->m_uiNumStates, 0);
        pcRedShader* pFreed = CreateTierTestShader();
        const unsigned int uiWaiting = pDef->m_uiNumShadersToBind;
        pFreed->Release();
        const unsigned int uiReleased = pDef->m_uiNumShadersToBind;
        TestEqual("shaders waiting after the release", (int)uiReleased, 0);
        PblFile kFile;
        if (!kFile.Open(acFile, true, false, true))
        {
            AddError("cannot open the shader chunk %s", acFile);
            return false;
        }
        PblFileChunk kChunk(&kFile);
        pcRedShader::Read(kChunk);
        kFile.Close();
        LOG(LogRender, Inform, "TierShaderPipe freed waiting=%u released=%u states=%u left=%u", uiWaiting, uiReleased,
            pDef->m_uiNumStates, pDef->m_uiNumShadersToBind);
        TestEqual("shaders waiting after the create", (int)uiWaiting, 1);
        TestTrue("the chunk read after the release is committed", pDef->m_uiNumStates != 0);
        TestEqual("shaders waiting after the chunk", (int)pDef->m_uiNumShadersToBind, 0);
        return true;
    }
    suTierShaderBegins = 0;
    suTierShaderRenders = 0;
    pcRedShader* apShaders[2] = {0, 0};
    if (strcmp(acWaiting, "1") == 0)
    {
        apShaders[1] = CreateTierTestShader();
    }
    for (int i = 0; i < 2; ++i)
    {
        PblFile kFile;
        if (!kFile.Open(acFile, true, false, true))
        {
            AddError("cannot open the shader chunk %s", acFile);
            return false;
        }
        PblFileChunk kChunk(&kFile);
        pcRedShader::Read(kChunk);
        kFile.Close();
    }
    apShaders[0] = CreateTierTestShader();
    pcRedPrimitive* pPrim = pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x203, 24, 4, 0, false);
    for (int i = 0; i < 2; ++i)
    {
        if (apShaders[i])
        {
            RedRenderer::pcRenderPrimitive(pPrim, apShaders[i], gMatrixIdentity, RedColor::WHITE, 0x200, 0, 0, 0);
            apShaders[i]->Release();
        }
    }
    pPrim->Release();
    TestEqual("draws begun with a refused pipe-0 definition", (int)suTierShaderBegins, 0);
    TestEqual("draws rendered with a refused pipe-0 definition", (int)suTierShaderRenders, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameProgressTurnsTest, "Game.Progress.Turns", EAutomationTestFlags::ProductFilter)

bool FGameProgressTurnsTest::RunTest(char const* pcParameters)
{
    TestTrue("the progress block is shared with the harness", pcProgress::IsShared());
    TestTrue("the turns counted in this mission cover its simulated turns",
             pcProgress::MissionTurns() >= pcProgress::SimTurnsWritten());
    return TestEqual("parameters", pcParameters, "");
}

#endif
