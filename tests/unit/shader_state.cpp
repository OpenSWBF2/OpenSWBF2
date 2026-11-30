#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

int siRenderWarnings;
RedLog::Observer spForward;

void __cdecl CountRenderWarnings(int iSeverity, int iCategory, char const* pcLine)
{
    if (iSeverity == RedLog::Warning && iCategory == RedLog::LogRender)
    {
        ++siRenderWarnings;
    }
    if (spForward)
    {
        spForward(iSeverity, iCategory, pcLine);
    }
}

struct ShaderDefT
{
    unsigned int uiRenderTypeHash;
    unsigned int uiNumStates;
    pcRedShaderDef::StateT* pStates;
    bool bRefused;
};

ShaderDefT MakeDef(unsigned int uiRenderTypeHash, unsigned int uiNumStates)
{
    ShaderDefT kDef;
    kDef.uiRenderTypeHash = uiRenderTypeHash;
    kDef.uiNumStates = uiNumStates;
    kDef.pStates = new pcRedShaderDef::StateT[uiNumStates];
    for (unsigned int i = 0; i < uiNumStates; ++i)
    {
        kDef.pStates[i].uiID = i + 1;
        kDef.pStates[i].uiNumPasses = 1;
    }
    kDef.bRefused = false;
    return kDef;
}

const pcRedShaderDef::StateT* TakeState(ShaderDefT& kDef, unsigned int uiState)
{
    if (!pcRedShaderDef::AcceptState(kDef.uiRenderTypeHash, kDef.uiNumStates, uiState, kDef.bRefused))
    {
        return 0;
    }
    return &kDef.pStates[uiState];
}

void BeginCount()
{
    siRenderWarnings = 0;
    spForward = RedLog::gObserver;
    RedLog::gObserver = CountRenderWarnings;
}

void EndCount()
{
    RedLog::gObserver = spForward;
    spForward = 0;
}

}

TEST_CASE_NAMED(FShaderStateTest1,
                "Unit::ShaderState::specularlighting states 7 to 9 are refused against the seven retail states",
                "[EngineFilter]")
{
    ShaderDefT kSpecular = MakeDef(0xE846F024u, 7);
    BeginCount();
    for (int iFrame = 0; iFrame < 3; ++iFrame)
    {
        for (unsigned int uiState = 0; uiState < 7; ++uiState)
        {
            const pcRedShaderDef::StateT* pState = TakeState(kSpecular, uiState);
            REQUIRE(pState == &kSpecular.pStates[uiState]);
            CHECK(pState->uiID == uiState + 1);
        }
        for (unsigned int uiState = 7; uiState <= 9; ++uiState)
        {
            CHECK(!TakeState(kSpecular, uiState));
        }
    }
    EndCount();
    CHECK(kSpecular.bRefused);
    CHECK(siRenderWarnings == 1);
    delete[] kSpecular.pStates;
}

TEST_CASE_NAMED(FShaderStateTest2,
                "Unit::ShaderState::a definition shorter than its class is refused past its end once per definition",
                "[EngineFilter]")
{
    ShaderDefT kZPrepass = MakeDef(0x9A2B93AFu, 1);
    ShaderDefT kDecal = MakeDef(0xDE15F6AEu, 2);
    BeginCount();
    CHECK(!TakeState(kZPrepass, 1));
    CHECK(!TakeState(kZPrepass, 0xFFFFFFFFu));
    CHECK(siRenderWarnings == 1);
    CHECK(!kDecal.bRefused);
    CHECK(!TakeState(kDecal, 2));
    CHECK(!TakeState(kDecal, 2));
    CHECK(siRenderWarnings == 2);
    CHECK(TakeState(kZPrepass, 0) == &kZPrepass.pStates[0]);
    CHECK(TakeState(kDecal, 1) == &kDecal.pStates[1]);
    EndCount();
    CHECK(siRenderWarnings == 2);
    CHECK(kZPrepass.bRefused);
    CHECK(kDecal.bRefused);
    delete[] kZPrepass.pStates;
    delete[] kDecal.pStates;
}
