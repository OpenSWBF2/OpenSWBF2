#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>
#include <string>
#include <vector>

#include "harness/gamerun.h"
#include "game/standard_case.h"
#include "testutil.h"
#include "gate/gate_keys.h"

namespace
{

const char* const kStandard = "geo1c_con";

void Put32(std::string& sOut, unsigned int uValue)
{
    sOut.append((const char*)&uValue, 4);
}

std::string Chunk(const char* pcId, const std::string& sBody)
{
    std::string sOut(pcId, 4);
    Put32(sOut, (unsigned int)sBody.size());
    sOut += sBody;
    sOut.append((4 - sBody.size() % 4) % 4, '\0');
    return sOut;
}

unsigned int Get32(const std::string& sBytes, size_t uAt)
{
    unsigned int uValue = 0;
    memcpy(&uValue, sBytes.data() + uAt, 4);
    return uValue;
}

bool NextChunk(const std::string& sBytes, size_t& ruAt, std::string& rsId, std::string& rsBody)
{
    ruAt = (ruAt + 3) & ~(size_t)3;
    if (ruAt + 8 > sBytes.size())
    {
        return false;
    }
    const size_t uSize = Get32(sBytes, ruAt + 4);
    if (uSize > sBytes.size() - ruAt - 8)
    {
        return false;
    }
    rsId = sBytes.substr(ruAt, 4);
    rsBody = sBytes.substr(ruAt + 8, uSize);
    ruAt += 8 + uSize;
    return true;
}

struct RetailShaderT
{
    std::string sRenderType;
    std::string sName;
    std::string sRest;
};

bool RetailSampleShader(RetailShaderT& rShader)
{
    std::vector<unsigned char> kFile;
    if (!Gate::ReadFileBytes(std::string(FindGameDataRoot()) + "\\data\\_lvl_pc\\core.lvl", kFile) || kFile.size() < 8)
    {
        return false;
    }
    const std::string sLevel((const char*)&kFile[0] + 8, kFile.size() - 8);
    std::string sId;
    std::string sBody;
    for (size_t uAt = 0; NextChunk(sLevel, uAt, sId, sBody);)
    {
        if (sId != "SHDR")
        {
            continue;
        }
        size_t uChild = 0;
        std::string sChildId;
        if (!NextChunk(sBody, uChild, sChildId, rShader.sRenderType) || sChildId != "RTYP" ||
            _stricmp(rShader.sRenderType.c_str(), "sample") != 0)
        {
            continue;
        }
        if (!NextChunk(sBody, uChild, sChildId, rShader.sName) || sChildId != "NAME")
        {
            return false;
        }
        uChild = (uChild + 3) & ~(size_t)3;
        rShader.sRest = sBody.substr(uChild);
        return true;
    }
    return false;
}

std::string ShaderChunk(const std::string& sRenderType, const RetailShaderT& rShader, const std::string& sRest)
{
    return Chunk("SHDR", Chunk("RTYP", sRenderType) + Chunk("NAME", rShader.sName) + sRest);
}

}

TEST_CASE_NAMED(FStandardTest1, "Game::Standard::geo1c_con", "[ProductFilter][Standard]")
{
    GameRun kRun(kStandard);
    kRun.AddArg(StandardArgs(kStandard, std::string(kStandard) + " " + StandardTail(false)));
    AddStandardTests(kRun);
    kRun.Start();
    kRun.Wait();
    CheckStandardRun(kRun, kStandard, 0);
}

TEST_CASE_NAMED(FStandardTest35, "Game::Standard::shader-waiting-freed", "[ProductFilter][Standard]")
{
    REQUIRE_GAMEDATA();
    RetailShaderT kRetail;
    REQUIRE_MESSAGE(RetailSampleShader(kRetail), "the sample SHDR chunk was not found in the retail core.lvl");

    GameRun kRun("shader-waiting-freed");
    kRun.AddArg(StandardArgs("shader-waiting-freed",
                             std::string(kStandard) + " " + RenderTail() + " -win -handsoff -nosound -soakturns 300"));
    kRun.WriteWorkerFile("mod-retail.chunk", ShaderChunk(std::string("TierTest", 9), kRetail, kRetail.sRest));
    AddStandardTests(kRun);
    kRun.AddInGameTest("Game.Render.TierShaderPipe", "file:mod-retail.chunk,waiting:0,freed:1");
    kRun.AddExpectedMessagePlain("TierShaderPipe freed waiting=1 released=0 states=", RedLog::Inform,
                                 EAutomationExpectedMessageFlags::Contains, 1);
    kRun.Start();
    kRun.Wait();
    CheckStandardRun(kRun, "shader-waiting-freed", 300);
    CHECK_MESSAGE(LineCount(kRun.Result(), "LogRender", RedLog::Warning, "Shader definition") == 0,
                  "shader-waiting-freed: the chunk read after the release logged a Warning");
}
