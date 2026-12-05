#ifdef OPENSWBF2_TEST

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "AutomationTest.h"
#include "FLGuiManager.h"
#include "GameLoop.h"
#include "GameMovie.h"
#include "GameState.h"
#include "LuaCallbacks_PC.h"
#include "LuaHelper.h"
#include "LuaSaveItems.h"
#include "NetSetup.h"
#include "PauseMenu.h"
#include "RiderLink.h"
#include "SimDigest.h"
#include "SkyManager.h"
#include "pcCrash.h"
#include "Battlefront2/Platform/Pc/pcProgress.h"
#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblFile.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "RedEngineFL/Application/pc/pcWindow.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcGammaPass.h"
#include "RedEngineFL/Graphics/PC/pcRedAutoSettings.h"
#include "RedEngineFL/Graphics/PC/pcRedBackendRecord.h"
#include "RedEngineFL/Graphics/PC/pcRedDeviceEnumerator.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/pcShaderPrograms.h"
#include "RedEngineFL/Graphics/PC/pcShaderVariant.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcPerPixelDiffuseLightingShader.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcTerrainShader2.h"
#include "RedEngineFL/Graphics/RedDirectionalLight.h"
#include "RedEngineFL/Graphics/RedMaterial.h"
#include "RedEngineFL/Graphics/RedOmniLight.h"
#include "RedEngineFL/Graphics/RedSpotLight.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "RedEngineFL/movie/RedMovie.h"
#include "RedEngineFL/movie/pc/pcRedMoviePlayer.h"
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

void CheckCount(FAutomationTestBase& rTest, char const* pcParams, char const* pcKey, unsigned int uActual)
{
    char acValue[32];
    if (!FindParam(pcParams, pcKey, acValue, sizeof(acValue)))
    {
        return;
    }
    char* pcEnd = 0;
    const unsigned long ulWant = strtoul(acValue, &pcEnd, 0);
    const bool bAtLeast = pcEnd != acValue && strcmp(pcEnd, "..") == 0;
    if (pcEnd == acValue || (!bAtLeast && *pcEnd != 0))
    {
        rTest.AddError("parameter %s:%s is not a count", pcKey, acValue);
        return;
    }
    if (bAtLeast ? uActual < ulWant : uActual != ulWant)
    {
        rTest.AddError("%s is %u, expected %s", pcKey, uActual, acValue);
    }
}

void CheckText(FAutomationTestBase& rTest, char const* pcParams, char const* pcKey, char const* pcActual)
{
    char acValue[64];
    if (FindParam(pcParams, pcKey, acValue, sizeof(acValue)))
    {
        rTest.TestEqual(pcKey, pcActual, acValue);
    }
}

bool OneOf(char const* pcValue, char const* pcChoices)
{
    const size_t uLen = strlen(pcValue);
    char const* pc = pcChoices;
    while (*pc)
    {
        char const* pcEnd = strchr(pc, '|');
        const size_t uPart = pcEnd ? (size_t)(pcEnd - pc) : strlen(pc);
        if (uPart == uLen && strncmp(pc, pcValue, uLen) == 0)
        {
            return true;
        }
        if (!pcEnd)
        {
            break;
        }
        pc = pcEnd + 1;
    }
    return false;
}

void CheckChoice(FAutomationTestBase& rTest, char const* pcParams, char const* pcKey, char const* pcActual)
{
    char acValue[64];
    if (FindParam(pcParams, pcKey, acValue, sizeof(acValue)) && !OneOf(pcActual, acValue))
    {
        rTest.AddError("%s is \"%s\", expected one of \"%s\"", pcKey, pcActual, acValue);
    }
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameMemoryPerturbTest, "Game.Memory.Perturb", EAutomationTestFlags::ProductFilter)

bool FGameMemoryPerturbTest::RunTest(char const* pcParameters)
{
    char acModes[32];
    RedPerturbFormatModes(RedPerturbModes(), acModes, sizeof(acModes));
    char acHave[64];
    _snprintf(acHave, sizeof(acHave) - 1, "seed:%u,modes:%s", RedPerturbSeed(), acModes[0] ? acModes : "none");
    acHave[sizeof(acHave) - 1] = 0;
    return TestEqual("heap perturbation", acHave, pcParameters);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameMemoryPoolSizesTest, "Game.Memory.PoolSizes", EAutomationTestFlags::ProductFilter)

bool FGameMemoryPoolSizesTest::RunTest(char const* pcParameters)
{
    TestEqual("memory pool size refusals", (int)MemoryPool::RefusedSizes(), 0);
    return TestEqual("parameters", pcParameters, "");
}

namespace
{

bool HeapByName(char const* pcName, int iLen, RedHeapStats* pStats)
{
    for (int iHeap = 0; iHeap < maxheaps; ++iHeap)
    {
        char const* pcHeap = RedGetHeapName(iHeap);
        if (pcHeap && (int)strlen(pcHeap) == iLen && strncmp(pcHeap, pcName, iLen) == 0 && RedGetHeapStats(iHeap, pStats))
        {
            return true;
        }
    }
    return false;
}

bool ReportedPool(char const* pcName, int iLen)
{
    const bool bPrefix = iLen > 0 && pcName[iLen - 1] == '*';
    const int iMatch = bPrefix ? iLen - 1 : iLen;
    for (PblList<MemoryPool>::Itor itor(*GetMemoryPoolList()); itor; ++itor)
    {
        if (itor->mPool == 0 && itor->GetPeak() == 0)
        {
            continue;
        }
        if (strncmp(itor->mLabel, pcName, iMatch) == 0 && (bPrefix || itor->mLabel[iMatch] == 0))
        {
            return true;
        }
    }
    return false;
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameMemoryReportTest, "Game.Memory.Report", EAutomationTestFlags::ProductFilter)

bool FGameMemoryReportTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"heaps", "pools", "cap"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    char acList[256];
    if (FindParam(pcParameters, "heaps", acList, sizeof(acList)))
    {
        for (char const* pc = acList; *pc;)
        {
            char const* pcEnd = strchr(pc, '|');
            const int iLen = pcEnd ? (int)(pcEnd - pc) : (int)strlen(pc);
            RedHeapStats kStats;
            if (!HeapByName(pc, iLen, &kStats))
            {
                AddError("heap %.*s is not live", iLen, pc);
            }
            pc += iLen + (pcEnd ? 1 : 0);
        }
    }
    if (FindParam(pcParameters, "pools", acList, sizeof(acList)))
    {
        for (char const* pc = acList; *pc;)
        {
            char const* pcEnd = strchr(pc, '|');
            const int iLen = pcEnd ? (int)(pcEnd - pc) : (int)strlen(pc);
            if (!ReportedPool(pc, iLen))
            {
                AddError("no reported memory pool %.*s", iLen, pc);
            }
            pc += iLen + (pcEnd ? 1 : 0);
        }
    }
    if (FindParam(pcParameters, "cap", acList, sizeof(acList)))
    {
        char const* pcSlash = strchr(acList, '/');
        RedHeapStats kStats;
        if (!pcSlash)
        {
            AddError("parameter cap:%s is not <heap>/<bytes>", acList);
        }
        else if (!HeapByName(acList, (int)(pcSlash - acList), &kStats))
        {
            AddError("heap %.*s is not live", (int)(pcSlash - acList), acList);
        }
        else if (kStats.uCap != strtoul(pcSlash + 1, 0, 10))
        {
            AddError("heap %.*s cap %u, expected %s", (int)(pcSlash - acList), acList, kStats.uCap, pcSlash + 1);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderPacingTest, "Game.Render.Pacing", EAutomationTestFlags::ProductFilter)

bool FGameRenderPacingTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"fps", "vsync", "interval", "waitquery", "timer"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    const RedPacingState kState = RedGetPacingState();
    char acInterval[16];
    _snprintf(acInterval, sizeof(acInterval) - 1, "0x%08lX", kState.ulInterval);
    acInterval[sizeof(acInterval) - 1] = 0;
    char const* pcVsync = kState.ulInterval == RED_PRESENT_INTERVAL_IMMEDIATE
                              ? "off"
                              : (kState.ulInterval == RED_PRESENT_INTERVAL_TWO ? "half" : "on");
    CheckCount(*this, pcParameters, "fps", kState.uFps);
    CheckText(*this, pcParameters, "vsync", pcVsync);
    CheckText(*this, pcParameters, "interval", acInterval);
    CheckCount(*this, pcParameters, "waitquery", kState.bWaitQuery ? 1u : 0u);
    CheckChoice(*this, pcParameters, "timer", kState.pcTimer);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderVidModeFileTest, "Game.Render.VidModeFile", EAutomationTestFlags::ProductFilter)

bool FGameRenderVidModeFileTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"read"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    char acWanted[8];
    if (!FindParam(pcParameters, "read", acWanted, sizeof(acWanted)))
    {
        AddError("parameter read is missing");
        return false;
    }
    CheckCount(*this, pcParameters, "read", RedVideoConfig::m_VidModeFileRead ? 1u : 0u);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderCpuRegistryTest, "Game.Render.CpuRegistry", EAutomationTestFlags::ProductFilter)

bool FGameRenderCpuRegistryTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"cpureg", "cpunamereg"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    for (size_t i = 0; i < sizeof(sapcKeys) / sizeof(sapcKeys[0]); ++i)
    {
        char acWanted[16];
        if (!FindParam(pcParameters, sapcKeys[i], acWanted, sizeof(acWanted)))
        {
            AddError("parameter %s is missing", sapcKeys[i]);
            return false;
        }
    }
    CheckCount(*this, pcParameters, "cpureg", (unsigned int)RedAutoSettings::sCpuRegResult);
    CheckCount(*this, pcParameters, "cpunamereg", (unsigned int)RedAutoSettings::sCpuNameRegResult);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameWindowDpiTest, "Game.Window.Dpi", EAutomationTestFlags::ProductFilter)

bool FGameWindowDpiTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"awareness"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    CheckChoice(*this, pcParameters, "awareness", DisplayLogic::DpiLevelName(PcWindow::GetDpiLevel()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderGammaTest, "Game.Render.Gamma", EAutomationTestFlags::ProductFilter)

bool FGameRenderGammaTest::RunTest(char const* pcParameters)
{
    if (g_bNoRender)
    {
        TestEqual("gamma path without a renderer", GammaPass::TestPathName(), "ramp");
        TestEqual("gamma reason without a renderer", GammaPass::TestReason(), "norender");
    }
    else
    {
        TestFalse("a rendered run took the gamma ramp for want of a renderer",
                  strcmp(GammaPass::TestReason(), "norender") == 0);
    }
    return TestEqual("parameters", pcParameters, "");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderTierTest, "Game.Render.Tier", EAutomationTestFlags::ProductFilter)

bool FGameRenderTierTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"pipeline"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    char acWanted[8];
    if (!FindParam(pcParameters, "pipeline", acWanted, sizeof(acWanted)))
    {
        AddError("parameter pipeline is missing");
        return false;
    }
    const PipelineT ePipeline = RedRenderer::pcGetRenderCaps().pipeline;
    TestFalse("the renderer runs the fixed-function pipeline", ePipeline == PIPELINE_FIXED);
    CheckCount(*this, pcParameters, "pipeline", (unsigned int)ePipeline);
    lua_State* L = LuaHelper::mState;
    const int iTop = lua_gettop(L);
    const int iPushed = Lua_Callbacks::ScriptCB_IsPCVideoFixedFunction(L);
    TestEqual("values pushed by ScriptCB_IsPCVideoFixedFunction", iPushed, 1);
    TestFalse("ScriptCB_IsPCVideoFixedFunction answered true", lua_toboolean(L, -1) != 0);
    lua_pop(L, 1);
    TestEqual("Lua stack after ScriptCB_IsPCVideoFixedFunction", lua_gettop(L), iTop);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderTierDeviceDefTest, "Game.Render.TierDeviceDef", EAutomationTestFlags::ProductFilter)

bool FGameRenderTierDeviceDefTest::RunTest(char const* pcParameters)
{
    if (!*pcParameters)
    {
        AddError("Game.Render.TierDeviceDef needs the device.def path");
        return false;
    }
    char const* pcDefault = RedAutoSettings::sDeviceDefPath;
    const int iGeneration = RedAutoSettings::sHardwareGeneration;
    RedAutoSettings::sDeviceDefPath = pcParameters;
    RenderCapsT kCaps = RedRenderer::pcGetRenderCaps();
    RedRenderCapOverrides::_LoadVendorDeviceRenderCapOverrides();
    RedRenderCapOverrides::_ApplyVendorDeviceRenderCapOverrides(kCaps);
    RedAutoSettings::_LoadVendorDeviceOverrides();
    TestEqual("pipeline after device.def pipeline=fixed", (int)kCaps.pipeline,
              (int)RedRenderer::pcGetRenderCaps().pipeline);
    TestEqual("generation after device.def generation=1", RedAutoSettings::sHardwareGeneration, 2);
    RedAutoSettings::sDeviceDefPath = pcDefault;
    RedAutoSettings::sHardwareGeneration = iGeneration;
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderTierSkyTest, "Game.Render.TierSky", EAutomationTestFlags::ProductFilter)

bool FGameRenderTierSkyTest::RunTest(char const* pcParameters)
{
    if (!*pcParameters)
    {
        AddError("Game.Render.TierSky needs the sky chunk path");
        return false;
    }
    for (int i = 0; i < 2; ++i)
    {
        PblFile kFile;
        if (!kFile.Open(pcParameters, true, false, true))
        {
            AddError("cannot open the sky chunk %s", pcParameters);
            return false;
        }
        PblFileChunk kChunk(&kFile);
        SkyManager::Read(kChunk);
        kFile.Close();
    }
    TestTrue("the terrain shader is on after sky OldTerrainShader 1", pcTerrainShader2::IsEnabled());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderShaderSourceTest, "Game.Render.ShaderSource", EAutomationTestFlags::ProductFilter)

bool FGameRenderShaderSourceTest::RunTest(char const* pcParameters)
{
    static char const* const sapcTypes[] = {
        "sample", "shadowquad", "filtercopy", "hdr", "skyfog", "interface", "flare", "rain", "lightbeam",
        "prereflection", "particle", "decal", "shield", "ocean", "zprepass", "normalmapadder", "water", "terrain2",
        "clear", "refraction", "normal", "stencilshadow", "pervertexdiffuselighting", "perpixeldiffuselighting",
        "specularlighting" };
    const bool bRetail = strcmp(pcParameters, "retail") == 0;
    if (!bRetail && strcmp(pcParameters, "hlsl") != 0)
    {
        AddError("Game.Render.ShaderSource parameter %s is not hlsl or retail", pcParameters);
        return false;
    }
    unsigned int uNamed = 0;
    unsigned int uSourceHlsl = 0;
    unsigned int uBoundHlsl = 0;
    for (size_t i = 0; i < sizeof(sapcTypes) / sizeof(sapcTypes[0]); ++i)
    {
        const pcRedShaderDef* pDef = pcRedShader::FindDef(PblHash(sapcTypes[i]));
        if (!pDef)
        {
            continue;
        }
        char const* pcBound = pDef->BoundSource();
        LOG(LogRender, Inform, "ShaderSource %s source=%s bound=%s", sapcTypes[i], pDef->m_bHlsl ? "hlsl" : "retail",
            pcBound);
        TestEqual(sapcTypes[i], pcBound, pDef->m_bHlsl && !bRetail ? "hlsl" : "retail");
        ++uNamed;
        uSourceHlsl += pDef->m_bHlsl ? 1 : 0;
        uBoundHlsl += strcmp(pcBound, "hlsl") == 0 ? 1 : 0;
    }
    LOG(LogRender, Inform, "ShaderSources mode=%s named=%u source_hlsl=%u bound_hlsl=%u", pcParameters, uNamed,
        uSourceHlsl, uBoundHlsl);
    TestTrue("Game.Render.ShaderSource found a definition", uNamed != 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderShaderConstantsTest, "Game.Render.ShaderConstants", EAutomationTestFlags::ProductFilter)

bool FGameRenderShaderConstantsTest::RunTest(char const* pcParameters)
{
    char acType[64];
    char acSource[16];
    char acOrder[16];
    acOrder[0] = 0;
    const int iFields = sscanf(pcParameters, "%63[^:]:%15[^:]:%15[^:]", acType, acSource, acOrder);
    const bool bHlsl = iFields >= 2 && strcmp(acSource, "hlsl") == 0;
    const bool bFogThenClamp = strcmp(acOrder, "fogthenclamp") == 0;
    if (iFields < 2 || (!bHlsl && strcmp(acSource, "retail") != 0) ||
        (bHlsl && !bFogThenClamp && strcmp(acOrder, "clampthenfog") != 0))
    {
        AddError("Game.Render.ShaderConstants parameter %s is not type:retail or "
                 "type:hlsl:fogthenclamp|clampthenfog", pcParameters);
        return false;
    }

    const RedShaderConstantsProbe kProbe = RedProbeShaderConstants(PblHash(acType));
    const float (*pafC)[4] = kProbe.afConstants;
    LOG(LogRender, Inform,
        "ShaderConstants %s hlsl=%d c8=(%g,%g,%g,%g) c9=(%g,%g) c10=(%g,%g,%g,%g) deviceAlphaTest=%lu "
        "heldAlphaTest=%lu testOff=%g",
        acType, kProbe.bHlsl ? 1 : 0, pafC[0][0], pafC[0][1], pafC[0][2], pafC[0][3], pafC[1][0], pafC[1][1],
        pafC[2][0], pafC[2][1], pafC[2][2], pafC[2][3], kProbe.ulDeviceAlphaTest, kProbe.ulHeldAlphaTest,
        kProbe.fReferenceTestOff);
    if (!TestTrue("the shader constants were read back from the device", kProbe.bProbed))
    {
        return false;
    }
    TestTrue("the recorded alpha test is the game's", kProbe.ulHeldAlphaTest == 1);
    TestTrue("the bound pair is of the expected source", kProbe.bHlsl == bHlsl);
    if (!bHlsl)
    {
        TestTrue("the device tests alpha for a retail pair", kProbe.ulDeviceAlphaTest == 1);
        return true;
    }

    TestTrue("the device alpha test is off for an HLSL pair", kProbe.ulDeviceAlphaTest == 0);
    TestTrue("c8 is the fog colour and the fog enable",
             pafC[0][0] == 64.0f / 255.0f && pafC[0][1] == 96.0f / 255.0f && pafC[0][2] == 128.0f / 255.0f &&
                 pafC[0][3] == 1.0f);
    TestTrue("c9.x is the fog order of the run", pafC[1][0] == (bFogThenClamp ? 1.0f : 0.0f));
    TestTrue("c9.y is (127 + 0.5) / 255", pafC[1][1] == 0.5f);
    TestTrue("c9.z and c9.w are 0", pafC[1][2] == 0.0f && pafC[1][3] == 0.0f);
    TestTrue("c9.y is -1 with the alpha test off", kProbe.fReferenceTestOff == -1.0f);
    TestTrue("c10 flags stages 1 and 3",
             pafC[2][0] == 0.0f && pafC[2][1] == 1.0f && pafC[2][2] == 0.0f && pafC[2][3] == 1.0f);
    TestTrue("c14 is the bump matrix of stage 3",
             pafC[6][0] == 0.25f && pafC[6][1] == -0.5f && pafC[6][2] == 0.75f && pafC[6][3] == 2.0f);
    TestTrue("c15 is the texture factor",
             pafC[7][0] == 1.0f && pafC[7][1] == 64.0f / 255.0f && pafC[7][2] == 32.0f / 255.0f &&
                 pafC[7][3] == 128.0f / 255.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderShaderVariantTest, "Game.Render.ShaderVariant", EAutomationTestFlags::ProductFilter)

bool FGameRenderShaderVariantTest::RunTest(char const* pcParameters)
{
    char acType[64];
    unsigned int uiState = 0;
    unsigned int uiPass = 0;
    unsigned int uiSlot = 0;
    unsigned int uiStage = 0;
    if (sscanf(pcParameters, "%63[^:]:%u:%u:%u:%u", acType, &uiState, &uiPass, &uiSlot, &uiStage) != 5)
    {
        AddError("Game.Render.ShaderVariant parameter %s is not type:state:pass:slot:stage", pcParameters);
        return false;
    }

    const RedShaderVariantProbe kProbe = RedProbeShaderVariant(PblHash(acType), uiState, uiPass, uiSlot, uiStage);
    LOG(LogRender, Inform, "ShaderVariant %s hlsl=%d variants=%u 2d=%d cube=%d volume=%d", acType, kProbe.bHlsl ? 1 : 0,
        kProbe.uiVariants, kProbe.aiVariant[0], kProbe.aiVariant[1], kProbe.aiVariant[2]);
    if (!TestTrue("the bound pixel program was read back from the device", kProbe.bProbed))
    {
        return false;
    }
    TestTrue("the pair is an HLSL pair", kProbe.bHlsl);
    TestTrue("the program has a 2D and a cube variant", kProbe.uiVariants == 2);
    TestTrue("a 2D texture binds the default variant", kProbe.aiVariant[0] == 0);
    TestTrue("a cube texture binds the cube variant", kProbe.aiVariant[1] == 1);
    TestTrue("a volume texture binds the default variant", kProbe.aiVariant[2] == 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderShaderNullBindsTest, "Game.Render.ShaderNullBinds", EAutomationTestFlags::ProductFilter)

bool FGameRenderShaderNullBindsTest::RunTest(char const*)
{
    LOG(LogRender, Inform, "ShaderNullBinds count=%u", pcRedShaderDef::s_uiNullBinds);
    TestTrue("no pass was bound with a null vertex or pixel program", pcRedShaderDef::s_uiNullBinds == 0);
    return true;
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

pcRedShader* DrawTierTestShader()
{
    suTierShaderBegins = 0;
    suTierShaderRenders = 0;
    pcRedShader* pShader = CreateTierTestShader();
    pcRedPrimitive* pPrim = pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x203, 24, 4, 0, false);
    RedRenderer::pcRenderPrimitive(pPrim, pShader, gMatrixIdentity, RedColor::WHITE, 0x200, 0, 0, 0);
    pPrim->Release();
    return pShader;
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

namespace
{

struct AdapterLinesT
{
    unsigned int uiLines;
    char acLines[8][2048];
};

void AddAdapterLine(void* pUser, const char* pcLine)
{
    AdapterLinesT& rLines = *(AdapterLinesT*)pUser;
    LOG(LogRender, Inform, "AdapterLists %s", pcLine);
    if (rLines.uiLines < sizeof(rLines.acLines) / sizeof(rLines.acLines[0]))
    {
        strncpy(rLines.acLines[rLines.uiLines], pcLine, sizeof(rLines.acLines[0]) - 1);
        rLines.acLines[rLines.uiLines][sizeof(rLines.acLines[0]) - 1] = 0;
    }
    ++rLines.uiLines;
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderAdapterListsTest, "Game.Render.AdapterLists", EAutomationTestFlags::ProductFilter)

bool FGameRenderAdapterListsTest::RunTest(char const*)
{
    static AdapterLinesT sLines;
    memset(&sLines, 0, sizeof(sLines));
    pcRedDeviceEnumerator::DescribeLists(&AddAdapterLine, &sLines);
    DisplayLogic::DisplayModeRec akModes[8];
    memset(akModes, 0, sizeof(akModes));
    const unsigned int uiModes = RedRenderer::pcGetValidDisplayModes(0, akModes, 8, 0, 0);
    LOG(LogRender, Inform, "AdapterLists valid modes=%u first=%ux%u@%u adapter=%u", uiModes, akModes[0].w,
        akModes[0].h, akModes[0].refresh, akModes[0].adapter);
    static char const* const sapcCombo[2] = {
        "combo windowed=0 adapterformat=21 backbuffer=21 depth=75 "
        "textures=27,50,28,52,41,23,24,30,25,26,29,81,51,40,20,22,33,34,21,32,35,31,827611204,844388420,"
        "861165636,877942852,894720068,36 ms=0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 "
        "msq=0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 conflicts= vp=0 intervals=0",
        "combo windowed=1 adapterformat=21 backbuffer=21 depth=75 "
        "textures=27,50,28,52,41,23,24,30,25,26,29,81,51,40,20,22,33,34,21,32,35,31,827611204,844388420,"
        "861165636,877942852,894720068,36 ms=0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 "
        "msq=0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 conflicts= vp=0 intervals=0"};
    TestEqual("enumerator lines", (int)sLines.uiLines, 6);
    TestEqual("adapter count", sLines.acLines[0], "adapters=1");
    TestEqual("adapter 0", sLines.acLines[1],
              "adapter=0 modes=1 devices=1 vendor=0x00000000 device=0x00000000 name0=0");
    TestEqual("adapter 0 mode", sLines.acLines[2], "mode=640x512@0 format=21");
    TestEqual("adapter 0 device", sLines.acLines[3],
              "devtype=1 combos=2 devcaps=0x00000000 presentintervals=0x00000000");
    TestEqual("fullscreen combo", sLines.acLines[4], sapcCombo[0]);
    TestEqual("windowed combo", sLines.acLines[5], sapcCombo[1]);
    TestEqual("valid display modes of adapter 0", (int)uiModes, 1);
    TestEqual("valid mode width", (int)akModes[0].w, 640);
    TestEqual("valid mode height", (int)akModes[0].h, 512);
    return true;
}

namespace
{

const char kacPass1Program[] = "6ad68eb980fb50fe4f01ad50842cd62c49a1d1926dc900b1fc5bda90b43ab4ac";

struct Pass1TextureT
{
    const char* pcName;
    unsigned int uiType;
    RedTexture* pOld;
    RedTexture* pNew;
};

unsigned int Pass1Nibble(char cDigit)
{
    return cDigit <= '9' ? (unsigned int)(cDigit - '0') : (unsigned int)(cDigit - 'a') + 10;
}

unsigned int Pass1Signatures(unsigned int* auiSignatures)
{
    unsigned char aucHash[pcShaderPrograms::HASH_BYTES];
    for (unsigned int i = 0; i < pcShaderPrograms::HASH_BYTES; ++i)
    {
        aucHash[i] =
            (unsigned char)(Pass1Nibble(kacPass1Program[2 * i]) * 16 + Pass1Nibble(kacPass1Program[2 * i + 1]));
    }
    const pcShaderPrograms::ProgramT* apVariant[pcShaderVariant::MAX_VARIANTS];
    const unsigned int uiCount = pcShaderPrograms::FindVariants(aucHash, apVariant, pcShaderVariant::MAX_VARIANTS);
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        auiSignatures[i] = pcShaderVariant::ReadSamplerTypes(apVariant[i]->pBytes, apVariant[i]->uiSize);
    }
    return uiCount;
}

unsigned int Pass1VariantType(RedResourceType eType)
{
    if (eType == RED_RTYPE_TEXTURE)
    {
        return pcShaderVariant::TYPE_2D;
    }
    if (eType == RED_RTYPE_CUBETEXTURE)
    {
        return pcShaderVariant::TYPE_CUBE;
    }
    if (eType == RED_RTYPE_VOLUMETEXTURE)
    {
        return pcShaderVariant::TYPE_VOLUME;
    }
    return pcShaderVariant::TYPE_NONE;
}

RedGpuBaseTexture* CreatePass1Texture(unsigned int uiType)
{
    RedBackend& rBackend = RedGetBackend();
    if (uiType == pcShaderVariant::TYPE_CUBE)
    {
        RedGpuCubeTexture* pCube = 0;
        rBackend.CreateCubeTexture(4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube);
        return pCube;
    }
    if (uiType == pcShaderVariant::TYPE_VOLUME)
    {
        RedGpuVolumeTexture* pVolume = 0;
        rBackend.CreateVolumeTexture(4, 4, 4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume);
        return pVolume;
    }
    RedGpuTexture* pTexture = 0;
    rBackend.CreateTexture(4, 4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture);
    return pTexture;
}

int Pass1FoundType(const char* pcName)
{
    const RedTexture* pTexture = RedTexture::Find(PblHash(pcName));
    return pTexture ? (int)pTexture->m_type : -1;
}

unsigned int CheckPass1Draws(FAutomationTestBase& rTest, unsigned int uiFirst, const unsigned int* auiSignatures,
                             unsigned int uiSignatures, unsigned int& ruiBound, unsigned int& ruiDrawn,
                             const char* pcPattern, bool bBump)
{
    unsigned int uiDraws = 0;
    const unsigned int uiCount = RedBackendRecord::GetCount();
    for (unsigned int i = uiFirst; i < uiCount; ++i)
    {
        const RedBackendRecordEntry& rEntry = RedBackendRecord::GetEntry(i);
        if (strcmp(rEntry.pcMethod, "SetTexture") == 0 && rEntry.ulStage < pcShaderVariant::NUM_STAGES)
        {
            ruiBound = pcShaderVariant::WithStage(ruiBound, rEntry.ulStage, Pass1VariantType(rEntry.eTextureType));
        }
        else if (strcmp(rEntry.pcMethod, "DrawPrimitive") == 0 || strcmp(rEntry.pcMethod, "DrawIndexedPrimitive") == 0)
        {
            ++uiDraws;
            const int iVariant = pcShaderVariant::Select(ruiBound, auiSignatures, uiSignatures);
            LOG(LogRender, Inform, "PerPixelPass1Binds %s bump=%d draw=%u bound=%s,%s,%s,%s variant=%d", pcPattern,
                bBump ? 1 : 0, uiDraws, pcShaderVariant::TypeName(pcShaderVariant::StageType(ruiBound, 0)),
                pcShaderVariant::TypeName(pcShaderVariant::StageType(ruiBound, 1)),
                pcShaderVariant::TypeName(pcShaderVariant::StageType(ruiBound, 2)),
                pcShaderVariant::TypeName(pcShaderVariant::StageType(ruiBound, 3)), iVariant);
            rTest.TestTrue("a declared pass-1 variant takes the stage types the draw binds", iVariant >= 0);
            if (iVariant >= 0 && iVariant < 32)
            {
                ruiDrawn |= 1u << iVariant;
            }
        }
    }
    rTest.TestTrue("the pass-1 pattern drew", uiDraws != 0);
    return uiCount;
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderPerPixelPass1BindsTest, "Game.Render.PerPixelPass1Binds",
                                 EAutomationTestFlags::ProductFilter)

bool FGameRenderPerPixelPass1BindsTest::RunTest(char const*)
{
    unsigned int auiSignatures[pcShaderVariant::MAX_VARIANTS];
    const unsigned int uiSignatures = Pass1Signatures(auiSignatures);
    if (!TestTrue("the pass-1 program has declared variants", uiSignatures != 0))
    {
        return false;
    }
    LOG(LogRender, Inform,
        "PerPixelPass1Binds found attenuation_volume=%d cube_normalizationmap=%d default_spotlight=%d",
        Pass1FoundType("attenuation_volume"), Pass1FoundType("cube_normalizationmap"),
        Pass1FoundType("default_spotlight"));
    pcRedShader* pShader = pcRedShader::Create(PblHash("perpixeldiffuselighting"), 0, 0, 0, 0, RedColor::WHITE,
                                               RedColor::BLACK, 32.0f);
    if (!TestTrue("the perpixeldiffuselighting class is registered", pShader != 0))
    {
        return false;
    }

    for (unsigned int uiStage = 0; uiStage < pcShaderVariant::NUM_STAGES; ++uiStage)
    {
        RedRenderer::pcSetTexture(uiStage, 0);
    }
    RedBackendRecord::Begin();

    Pass1TextureT akTextures[] = {
        {"attenuation_volume", pcShaderVariant::TYPE_VOLUME, 0, 0},
        {"cube_normalizationmap", pcShaderVariant::TYPE_CUBE, 0, 0},
        {"default_spotlight", pcShaderVariant::TYPE_2D, 0, 0},
        {"perpixelpass1_bump", pcShaderVariant::TYPE_2D, 0, 0},
        {"perpixelpass1_projected", pcShaderVariant::TYPE_2D, 0, 0},
        {"perpixelpass1_projectedcube", pcShaderVariant::TYPE_CUBE, 0, 0}};
    const unsigned int uiTextures = sizeof(akTextures) / sizeof(akTextures[0]);
    for (unsigned int i = 0; i < uiTextures; ++i)
    {
        akTextures[i].pOld = RedTexture::Find(PblHash(akTextures[i].pcName));
        RedGpuBaseTexture* pGpu = CreatePass1Texture(akTextures[i].uiType);
        akTextures[i].pNew = new RedTexture;
        akTextures[i].pNew->pcInit(pGpu, PblHash(akTextures[i].pcName));
        RedGetBackend().Release(pGpu);
    }

    pcRedPrimitive* pPrim = pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x203, 24, 4, 0, false);
    RedMaterial kMaterial;
    memset(&kMaterial, 0, sizeof(kMaterial));
    pShader->m_material = &kMaterial;

    RedSpotLight kSpot(RedColorValue::WHITE, PblVector3(0.0f, -1.0f, 0.0f), PblVector3(0.0f, 10.0f, 0.0f), 20.0f,
                       1.0f);
    RedDirectionalLight kDirectional(PblVector3(0.0f, -1.0f, 0.0f), RedColorValue::WHITE);
    kDirectional.SetProjectionTexture(PblHash("perpixelpass1_projected"));
    RedOmniLight kOmni(PblVector3(0.0f, 5.0f, 0.0f), 10.0f, RedColorValue::WHITE);
    kOmni.SetProjectionTexture(PblHash("perpixelpass1_projectedcube"));

    RedLightingState kLighting;
    kLighting.numDirectionalLights = 0;
    kLighting.numOmniLights = 0;
    kLighting.numSpotLights = 0;
    kLighting.pSpotLights[0] = &kSpot;
    kLighting.pProjectedLight = 0;

    RenderItem kItem;
    memset(&kItem, 0, sizeof(kItem));
    kItem.pPrim = pPrim;
    kItem.pRootShader = pShader;
    kItem.pLightingState = &kLighting;

    const char* const apcPatterns[] = {"spot", "directional", "omni"};
    RedLight* const apProjected[] = {0, &kDirectional, &kOmni};
    unsigned int uiBound = 0;
    unsigned int uiDrawn = 0;
    unsigned int uiFirst = RedBackendRecord::GetCount();
    for (unsigned int uiBump = 0; uiBump < 2; ++uiBump)
    {
        kMaterial.bumpMapHash = uiBump ? PblHash("perpixelpass1_bump") : 0;
        for (unsigned int uiPattern = 0; uiPattern < 3; ++uiPattern)
        {
            kLighting.numSpotLights = uiPattern == 0 ? 1 : 0;
            kLighting.pProjectedLight = apProjected[uiPattern];
            static_cast<const pcPerPixelDiffuseLightingShader*>(pShader)->Render_Prog1(&kItem, 1);
            uiFirst = CheckPass1Draws(*this, uiFirst, auiSignatures, uiSignatures, uiBound, uiDrawn,
                                      apcPatterns[uiPattern], uiBump != 0);
        }
    }
    LOG(LogRender, Inform, "PerPixelPass1Binds variants declared=%u drawn=0x%x", uiSignatures, uiDrawn);
    TestTrue("every declared pass-1 variant is drawn",
             uiSignatures < 32 && uiDrawn == (1u << uiSignatures) - 1);
    TestTrue("the record window held every call", !RedBackendRecord::Overflowed());
    RedBackendRecord::End();

    kItem.pPrim = 0;
    kItem.pRootShader = 0;
    kItem.pLightingState = 0;
    pShader->m_material = 0;
    pPrim->Release();
    pShader->Release();
    for (unsigned int uiStage = 0; uiStage < pcShaderVariant::NUM_STAGES; ++uiStage)
    {
        RedRenderer::pcSetTexture(uiStage, 0);
    }
    for (unsigned int i = 0; i < uiTextures; ++i)
    {
        delete akTextures[i].pNew;
        if (akTextures[i].pOld)
        {
            RedTexture::s_textureHashTable.Store(PblHash(akTextures[i].pcName), akTextures[i].pOld);
        }
    }
    return true;
}

void RegisterShaderTypeTest()
{
    if (strcmp(pcCrash::GetCrashTest(), "shadertype") == 0)
    {
        TierTestShader::Register();
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderShaderNoDefinitionTest, "Game.Render.ShaderNoDefinition", EAutomationTestFlags::ProductFilter)

bool FGameRenderShaderNoDefinitionTest::RunTest(char const* pcParameters)
{
    const pcRedShaderDef* pDef = pcRedShader::FindDef(TierTestShader::Hash());
    if (!TestTrue("-crashtest shadertype registered the render type", pDef != 0))
    {
        return false;
    }
    TestEqual("states of a type with no definition", (int)pDef->m_uiNumStates, 0);
    pcRedShader* pShader = DrawTierTestShader();
    TestEqual("draws begun with no definition", (int)suTierShaderBegins, 0);
    TestEqual("draws rendered with no definition", (int)suTierShaderRenders, 0);
    pShader->Release();
    return TestEqual("parameters", pcParameters, "");
}

namespace
{

bool ReadShaderChunkFile(FAutomationTestBase& rTest, char const* pcParameters, char const* pcKey)
{
    char acFile[260];
    if (!FindParam(pcParameters, pcKey, acFile, sizeof(acFile)))
    {
        rTest.AddError("Game.Render.ShaderModChunk needs %s:<path>, got \"%s\"", pcKey, pcParameters);
        return false;
    }
    PblFile kFile;
    if (!kFile.Open(acFile, true, false, true))
    {
        rTest.AddError("cannot open the shader chunk %s", acFile);
        return false;
    }
    PblFileChunk kChunk(&kFile);
    pcRedShader::Read(kChunk);
    kFile.Close();
    return true;
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderShaderModChunkTest, "Game.Render.ShaderModChunk", EAutomationTestFlags::ProductFilter)

bool FGameRenderShaderModChunkTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"first", "second", "retail"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    TierTestShader::Register();
    const pcRedShaderDef* pSample = pcRedShader::FindDef(PblHash("sample"));
    const pcRedShaderDef* pTier = pcRedShader::FindDef(TierTestShader::Hash());
    if (!TestTrue("the sample and TierTest render types are registered", pSample != 0 && pTier != 0))
    {
        return false;
    }
    const unsigned int uSampleStates = pSample->m_uiNumStates;
    TestTrue("the retail sample definition is loaded", uSampleStates != 0);
    TestEqual("TierTest states before any chunk", (int)pTier->m_uiNumStates, 0);

    if (!ReadShaderChunkFile(*this, pcParameters, "first"))
    {
        return false;
    }
    const unsigned int uFirstStates = pTier->m_uiNumStates;
    pcRedShader* pFirst = DrawTierTestShader();
    const unsigned int uFirstBegins = suTierShaderBegins;
    const unsigned int uFirstRenders = suTierShaderRenders;

    if (!ReadShaderChunkFile(*this, pcParameters, "second"))
    {
        return false;
    }
    const unsigned int uSecondStates = pSample->m_uiNumStates;
    char const* pcSampleBound = pSample->BoundSource();

    if (!ReadShaderChunkFile(*this, pcParameters, "retail") || !ReadShaderChunkFile(*this, pcParameters, "retail"))
    {
        return false;
    }
    const unsigned int uRetailStates = pTier->m_uiNumStates;
    char const* pcTierBound = pTier->BoundSource();
    pcRedShader* pLast = DrawTierTestShader();
    pFirst->Release();
    pLast->Release();

    LOG(LogRender, Inform,
        "ShaderModChunk first states=%u begins=%u renders=%u second states=%u/%u bound=%s retail states=%u bound=%s "
        "begins=%u renders=%u",
        uFirstStates, uFirstBegins, uFirstRenders, uSecondStates, uSampleStates, pcSampleBound, uRetailStates,
        pcTierBound, suTierShaderBegins, suTierShaderRenders);
    TestEqual("states after a chunk with a program that has no HLSL", (int)uFirstStates, 0);
    TestEqual("draws begun after the refused chunk", (int)uFirstBegins, 0);
    TestEqual("draws rendered after the refused chunk", (int)uFirstRenders, 0);
    TestEqual("sample states after its refused chunk", (int)uSecondStates, (int)uSampleStates);
    TestEqual("sample source after its refused chunk", pcSampleBound, "hlsl");
    TestEqual("states after the retail chunk under another render type", (int)uRetailStates, (int)uSampleStates);
    TestEqual("source of the retail chunk under another render type", pcTierBound, "hlsl");
    TestEqual("draws begun with the retail chunk", (int)suTierShaderBegins, 1);
    TestEqual("draws rendered with the retail chunk", (int)suTierShaderRenders, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRenderChunkRefusalsTest, "Game.Render.ChunkRefusals", EAutomationTestFlags::ProductFilter)

bool FGameRenderChunkRefusalsTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"shader", "texture"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    char acShader[260];
    char acTexture[260];
    if (!FindParam(pcParameters, "shader", acShader, sizeof(acShader)) ||
        !FindParam(pcParameters, "texture", acTexture, sizeof(acTexture)))
    {
        AddError("Game.Render.ChunkRefusals needs shader:<path>,texture:<path>, got \"%s\"", pcParameters);
        return false;
    }
    TierTestShader::Register();
    PblFile kShaderFile;
    if (!kShaderFile.Open(acShader, true, false, true))
    {
        AddError("cannot open the shader chunk %s", acShader);
        return false;
    }
    PblFileChunk kShaderChunk(&kShaderFile);
    pcRedShader::Read(kShaderChunk);
    kShaderFile.Close();

    RedTexture* pWhite = RedTexture::Find(PblHash("white"));
    if (!TestTrue("the level holds the texture white", pWhite != 0))
    {
        return false;
    }
    PblFile kTextureFile;
    if (!kTextureFile.Open(acTexture, true, false, true))
    {
        AddError("cannot open the texture chunk %s", acTexture);
        return false;
    }
    PblFileChunk kTextureChunk(&kTextureFile);
    const RedTexture* pRefused = RedTexture::Read(kTextureChunk);
    kTextureFile.Close();
    TestTrue("the refused texture chunk named white is not stored", pRefused == 0);
    return TestTrue("white is still the loaded texture after a refused chunk of that name",
                    RedTexture::Find(PblHash("white")) == pWhite);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameInputCursorTest, "Game.Input.Cursor", EAutomationTestFlags::ProductFilter)

bool FGameInputCursorTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"mode", "image"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    CheckText(*this, pcParameters, "mode", HwCursor::Software() ? "sw" : "hw");
    CheckText(*this, pcParameters, "image", HwCursor::BuiltImage());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameStateShellFirstTest, "Game.State.ShellFirst", EAutomationTestFlags::ProductFilter)

bool FGameStateShellFirstTest::RunTest(char const* pcParameters)
{
    TestTrue("-shellfirst was requested", pcCrash::ShellFirstRequested());
    TestTrue("the shell handed over to the mission for -shellfirst", pcCrash::ShellFirstTaken());
    TestTrue("the run ends in the mission", GameState::GetState() == 0x8FF60339);
    return TestEqual("parameters", pcParameters, "");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameProgressTurnsTest, "Game.Progress.Turns", EAutomationTestFlags::ProductFilter)

bool FGameProgressTurnsTest::RunTest(char const* pcParameters)
{
    TestTrue("the progress block is shared with the harness", pcProgress::IsShared());
    TestTrue("the turns counted in this mission cover its simulated turns",
             pcProgress::MissionTurns() >= pcProgress::SimTurnsWritten());
    return TestEqual("parameters", pcParameters, "");
}

#ifdef OPENSWBF2_RIDERLINK

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameRiderLinkFreeCameraPauseTest, "Game.RiderLink.FreeCameraPause",
                                 EAutomationTestFlags::ProductFilter)

bool FGameRiderLinkFreeCameraPauseTest::RunTest(char const* pcParameters)
{
    using namespace RiderLinkProtocol;
    const bool bWasPaused = GameLoop::sPauseMode;
    GameLoop::Resume();
    GameLoop::sPauseMode = true;
    TestEqual("RESUME of a link pause before the free camera", (int)RiderLink::CommandRefusal(MsgResume),
              (int)RefuseNone);
    GameLoop::sPauseMode = false;
    PauseMenu::ToggleFreeCameraPause(0);
    TestTrue("the free-camera select pauses the game", GameLoop::sPauseMode);
    TestEqual("RESUME while the free camera holds the pause", (int)RiderLink::CommandRefusal(MsgResume),
              (int)RefuseGameHolds);
    TestEqual("STEP while the free camera holds the pause", (int)RiderLink::CommandRefusal(MsgStep),
              (int)RefuseGameHolds);
    PauseMenu::ToggleFreeCameraPause(0);
    TestFalse("the free-camera select resumes the game", GameLoop::sPauseMode);
    GameLoop::sPauseMode = true;
    TestEqual("RESUME of a link pause after the free camera released its pause",
              (int)RiderLink::CommandRefusal(MsgResume), (int)RefuseNone);
    GameLoop::sPauseMode = false;
    PauseMenu::ToggleFreeCameraPause(0);
    GameLoop::Resume();
    GameLoop::sPauseMode = true;
    TestEqual("RESUME of a link pause after another resume ended the free-camera pause",
              (int)RiderLink::CommandRefusal(MsgResume), (int)RefuseNone);
    PauseMenu::ToggleFreeCameraPause(0);
    TestFalse("the free-camera select ends the pause it began", GameLoop::sPauseMode);
    GameLoop::sPauseMode = bWasPaused;
    return TestEqual("parameters", pcParameters, "");
}

#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSimDigestDetailTest, "Game.Sim.DigestDetail", EAutomationTestFlags::ProductFilter)

bool FGameSimDigestDetailTest::RunTest(char const* pcParameters)
{
    char* pcEnd = 0;
    const unsigned long ulFirst = strtoul(pcParameters, &pcEnd, 10);
    if (pcEnd == pcParameters || *pcEnd != 0)
    {
        AddError("Game.Sim.DigestDetail needs the first detail turn, got \"%s\"", pcParameters);
        return false;
    }
    const SimDigest::DetailRecord& rDetail = SimDigest::GetDetailRecord();
    TestEqual("detail turns", (int)rDetail.uTurns, 3);
    TestEqual("first detail turn", (int)rDetail.uFirst, (int)ulFirst);
    TestEqual("last detail turn", (int)rDetail.uLast, (int)ulFirst + 2);
    TestEqual("detail time rows", (int)rDetail.uTimes, 3);
    TestTrue("detail character rows", rDetail.uCharacters > 0);
    TestTrue("detail object rows", rDetail.uObjects > 0);
    TestTrue("detail team rows", rDetail.uTeams > 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameMovieEventsTest, "Game.Movie.Events", EAutomationTestFlags::ProductFilter)

bool FGameMovieEventsTest::RunTest(char const* pcParameters)
{
    static char const* const sapcKeys[] = {"opens",     "closes",    "rejects",  "reject",     "ends",
                                           "mismatch",  "endseg",    "endframes", "endshown",  "endheader",
                                           "endwaits",  "hashed",    "frame300", "notify",     "testframes",
                                           "waits",     "skip",      "state"};
    if (!KnownKeys(*this, pcParameters, sapcKeys, sizeof(sapcKeys) / sizeof(sapcKeys[0])))
    {
        return false;
    }
    const RedMovieTestRecord& rMovie = gRedMovieTestRecord;
    CheckCount(*this, pcParameters, "opens", rMovie.uOpens);
    CheckCount(*this, pcParameters, "closes", gRedMovieCloses);
    CheckCount(*this, pcParameters, "rejects", rMovie.uRejects);
    CheckText(*this, pcParameters, "reject", rMovie.acReject);
    CheckCount(*this, pcParameters, "ends", rMovie.uEnds);
    CheckCount(*this, pcParameters, "mismatch", rMovie.uEndMismatches);
    CheckCount(*this, pcParameters, "endseg", rMovie.uEndSegment);
    CheckCount(*this, pcParameters, "endframes", rMovie.uEndFrames);
    CheckCount(*this, pcParameters, "endshown", rMovie.uEndShown);
    CheckCount(*this, pcParameters, "endheader", rMovie.uEndHeader);
    CheckCount(*this, pcParameters, "endwaits", rMovie.uEndWaits);
    CheckCount(*this, pcParameters, "hashed", rMovie.uHashed);
    CheckCount(*this, pcParameters, "notify", gRedMovieNotifyEnds);
    CheckCount(*this, pcParameters, "testframes", gRedMovieTestFrames);
    CheckCount(*this, pcParameters, "waits", rMovie.uWaits);
    CheckCount(*this, pcParameters, "skip", GameMovie::TestSkipFrame());
    char acFrame[48];
    _snprintf(acFrame, sizeof(acFrame) - 1, "0x%08X/%016llX", rMovie.uFrame300Segment, rMovie.ullFrame300);
    acFrame[sizeof(acFrame) - 1] = 0;
    CheckText(*this, pcParameters, "frame300", acFrame);
    CheckText(*this, pcParameters, "state", GameState::GetState() == 0x11E1FC01 ? "shell" : "mission");
    return true;
}

namespace
{

bool WriteSaveSidecar(char const* pcPath, pcCrash::SaveTestRecord const& rRecord)
{
    FILE* pFile = fopen(pcPath, "wb");
    if (!pFile)
    {
        return false;
    }
    for (int i = 0; i < 2; ++i)
    {
        fprintf(pFile, "%d %s 0x%08X\r\n", i == 0 ? 1 : 3, rRecord.akWrites[i].acName, rRecord.akWrites[i].uFields);
    }
    return fclose(pFile) == 0;
}

bool ReadSaveSidecar(char const* pcPath, int iType, char* pcName, size_t uName, unsigned int* puFields)
{
    FILE* pFile = fopen(pcPath, "rb");
    if (!pFile)
    {
        return false;
    }
    bool bFound = false;
    char acLine[256];
    while (!bFound && fgets(acLine, (int)sizeof(acLine), pFile))
    {
        int iLineType = 0;
        char acName[128];
        unsigned int uFields = 0;
        if (sscanf(acLine, "%d %127s 0x%8X", &iLineType, acName, &uFields) == 3 && iLineType == iType &&
            strlen(acName) < uName)
        {
            strcpy(pcName, acName);
            *puFields = uFields;
            bFound = true;
        }
    }
    fclose(pFile);
    return bFound;
}

void CheckSaveProblems(FAutomationTestBase& rTest, pcCrash::SaveTestRecord const& rRecord)
{
    rTest.TestEqual("save test lua errors, missing campaign saves, failed preops and popups", (int)rRecord.uProblems,
                    0);
    rTest.TestEqual("rejected saves and profile CRC mismatches", (int)SaveRejects::Count(), 0);
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSaveWriteTest, "Game.Save.Write", EAutomationTestFlags::ProductFilter)

bool FGameSaveWriteTest::RunTest(char const* pcParameters)
{
    if (!*pcParameters)
    {
        AddError("Game.Save.Write needs the sidecar path");
        return false;
    }
    pcCrash::SaveTestRecord const& rRecord = pcCrash::GetSaveTestRecord();
    static const long salBytes[2] = {4356, 260};
    for (int i = 0; i < 2; ++i)
    {
        pcCrash::SaveTestWrite const& rWrite = rRecord.akWrites[i];
        TestTrue(i == 0 ? "the profile was written" : "the campaign save was written", rWrite.bWritten && rWrite.bOk);
        TestEqual(i == 0 ? "profile bytes" : "campaign save bytes", (int)rWrite.lBytes, (int)salBytes[i]);
    }
    TestEqual("profile name", rRecord.akWrites[0].acName, "SaveTest");
    const char* pcCampaign = rRecord.akWrites[1].acName;
    bool bCampaignName = strlen(pcCampaign) == 16 && strncmp(pcCampaign, "SaveTest", 8) == 0;
    for (int i = 8; i < 16 && bCampaignName; ++i)
    {
        const char c = pcCampaign[i];
        bCampaignName = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }
    if (!bCampaignName)
    {
        AddError("campaign save name \"%s\" is not SaveTest and 8 letters or digits", pcCampaign);
    }
    CheckSaveProblems(*this, rRecord);
    TestTrue("the write fields are kept for the load runs", WriteSaveSidecar(pcParameters, rRecord));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSaveLoadTest, "Game.Save.Load", EAutomationTestFlags::ProductFilter)

bool FGameSaveLoadTest::RunTest(char const* pcParameters)
{
    char const* pcBar = strchr(pcParameters, '|');
    const int iType = atoi(pcParameters);
    if (!pcBar || (iType != 1 && iType != 3) || pcBar != pcParameters + 1 || !pcBar[1])
    {
        AddError("Game.Save.Load needs <1|3>|<sidecar path>, got \"%s\"", pcParameters);
        return false;
    }
    char acName[128];
    unsigned int uFields = 0;
    if (!ReadSaveSidecar(pcBar + 1, iType, acName, sizeof(acName), &uFields))
    {
        AddError("no type %d write in the sidecar %s", iType, pcBar + 1);
        return false;
    }
    pcCrash::SaveTestRecord const& rRecord = pcCrash::GetSaveTestRecord();
    TestTrue("the save was loaded", rRecord.bLoaded && rRecord.bLoadOk);
    TestEqual("load type", rRecord.iLoadType, iType);
    TestEqual("loaded save", rRecord.acLoadName, acName);
    if (rRecord.uLoadFields != uFields)
    {
        AddError("load fields 0x%08X differ from the write fields 0x%08X", rRecord.uLoadFields, uFields);
    }
    CheckSaveProblems(*this, rRecord);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameShellMovieDriveTest, "Game.Shell.MovieDrive", EAutomationTestFlags::ProductFilter)

bool FGameShellMovieDriveTest::RunTest(char const* pcParameters)
{
    if (!TestTrue("the run ends in the shell", GameState::GetState() == 0x11E1FC01))
    {
        return false;
    }
    GuiManager* pGui = GuiManager::Instance();
    LOG(LogCore, Inform, "movie drive: screen before the drive %s", pGui && pGui->GetCurrentScreen() ? pGui->GetCurrentScreen() : "none");
    static char const* const sapcProperties[] = {"shell_main", "shell_sub_left", "attractmovie"};
    for (size_t i = 0; i < sizeof(sapcProperties) / sizeof(sapcProperties[0]); ++i)
    {
        LOG(LogCore, Inform, "movie drive: properties %s in the open shell movie: %s", sapcProperties[i],
            RedMovie::Properties::FindByHashID(PblHash(sapcProperties[i])) ? "found" : "not found");
    }
    const int iBefore = GameMovie::TestPlayRequests();
    static char const kChunk[] =
        "ScriptCB_AddProfile(ScriptCB_tounicode('MovieDrive')) "
        "ScriptCB_PushScreen('ifs_main') "
        "return ScriptCB_IsMoviePlaying()";
    lua_State* L = LuaHelper::mState;
    const int iTop = lua_gettop(L);
    const bool bOk = luaL_loadbuffer(L, kChunk, strlen(kChunk), "=moviedrive") == 0 && lua_pcall(L, 0, 1, 0) == 0;
    if (!bOk)
    {
        const char* pcErr = lua_tostring(L, -1);
        AddError("movie drive lua error: %s", pcErr ? pcErr : "?");
    }
    const bool bPlaying = bOk && lua_toboolean(L, -1) != 0;
    lua_settop(L, iTop);
    LOG(LogCore, Inform, "movie drive: screen after the drive %s, movie playing %d",
        pGui && pGui->GetCurrentScreen() ? pGui->GetCurrentScreen() : "none", bPlaying ? 1 : 0);
    for (int i = iBefore; i < GameMovie::TestPlayRequests(); ++i)
    {
        const GameMovie::TestPlayRequest& rRequest = GameMovie::GetTestPlayRequest(i);
        LOG(LogCore, Inform, "movie drive: play request %s loop=%d blocked=%d found=%d", rRequest.acName,
            rRequest.bLoop ? 1 : 0, rRequest.bBlocked ? 1 : 0, rRequest.bFound ? 1 : 0);
    }
    TestTrue("the drive reached ifs_main",
             pGui && pGui->GetCurrentScreen() && strcmp(pGui->GetCurrentScreen(), "ifs_main") == 0);
    return TestEqual("parameters", pcParameters, "");
}

#endif
