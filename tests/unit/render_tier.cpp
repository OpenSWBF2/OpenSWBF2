#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "testutil.h"
#include "RedEngineFL/Graphics/PC/pcRenderTier.h"

namespace
{

const char* kCapsError = "render tier: device caps";
const char* kPipeWarning = "render tier: shader definition 0x1234abcd declares pipeline 0, refused";

}

TEST_CASE_NAMED(FRenderTierTest1, "Unit::RenderTier::caps at shader model 3 are accepted silently and select prog2", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK(RenderTier::AcceptCaps(0xFFFE0300, 0xFFFF0300, 256));
    CHECK(RenderTier::AcceptCaps(0xFFFE0300, 0xFFFF0300, 8192));
    CHECK(RenderTier::AcceptCaps(0xFFFE0300, 0xFFFF0300, 97));
    CHECK(RenderTier::PipelineFromCaps(0xFFFF0300) == RenderTier::kPipeProg2);
    CHECK(kLog.Count(kCapsError) == 0);
}

TEST_CASE_NAMED(FRenderTierTest2, "Unit::RenderTier::caps below shader model 3 are refused with one Error and are not raised", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    AddExpectedErrorPlain("render tier: device caps vs 0xfffe0200 ps 0xffff0200 with 256 vertex shader constants are "
                          "below shader model 3, the renderer cannot start",
                          EAutomationExpectedMessageFlags::Exact, 1);
    LogCapture kLog;
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0200, 0xFFFF0200, 256));
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0200, 0xFFFF0200, 256));
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0101, 0xFFFF0101, 96));
    CHECK(kLog.Count(kCapsError) == 1);
}

TEST_CASE_NAMED(FRenderTierTest3, "Unit::RenderTier::a vertex or pixel version or constant count below the floor alone refuses the caps", "[SmokeFilter]")
{
    AddExpectedError("render tier: device caps", EAutomationExpectedMessageFlags::Contains, 3);
    LogCapture kLog;
    RenderTier::ResetWarnings();
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0200, 0xFFFF0300, 256));
    RenderTier::ResetWarnings();
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0300, 0xFFFF0200, 256));
    RenderTier::ResetWarnings();
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0300, 0xFFFF0300, 96));
    CHECK(kLog.Count(kCapsError) == 3);
}

TEST_CASE_NAMED(FRenderTierTest4, "Unit::RenderTier::shader model 3 caps are accepted and shader model 1 caps are refused",
                "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    AddExpectedErrorPlain("render tier: device caps vs 0xfffe0100 ps 0xffff0100 with 64 vertex shader constants are "
                          "below shader model 3, the renderer cannot start",
                          EAutomationExpectedMessageFlags::Exact, 1);
    LogCapture kLog;
    CHECK(RenderTier::AcceptCaps(0xFFFE0300, 0xFFFF0300, 256));
    CHECK(kLog.Count(kCapsError) == 0);
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0100, 0xFFFF0100, 64));
    CHECK(kLog.Count(kCapsError) == 1);
}

TEST_CASE_NAMED(FRenderTierTest6, "Unit::RenderTier::device.def fixed or unknown pipeline is refused with one Warning", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK_FALSE(RenderTier::AcceptDevicePipeline(RenderTier::kPipeFixed, "fixed"));
    CHECK_FALSE(RenderTier::AcceptDevicePipeline(RenderTier::kPipeFixed, "bogus"));
    CHECK(kLog.Count("render tier: device.def pipeline=") == 1);
    CHECK(kLog.Count("render tier: device.def pipeline=fixed ignored, using the programmable pipeline") == 1);
}

TEST_CASE_NAMED(FRenderTierTest7, "Unit::RenderTier::device.def pipeline 1.1 and 2.0 are accepted silently", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK(RenderTier::AcceptDevicePipeline(RenderTier::kPipeProg1, "1.1"));
    CHECK(RenderTier::AcceptDevicePipeline(RenderTier::kPipeProg2, "2.0"));
    CHECK(kLog.Count("render tier:") == 0);
}

TEST_CASE_NAMED(FRenderTierTest8, "Unit::RenderTier::device.def generation below 2 is raised with one Warning", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK(RenderTier::FloorGeneration(1) == 2);
    CHECK(RenderTier::FloorGeneration(0) == 2);
    CHECK(kLog.Count("render tier: device.def generation=") == 1);
    CHECK(kLog.Count("render tier: device.def generation=1 raised to 2") == 1);
}

TEST_CASE_NAMED(FRenderTierTest9, "Unit::RenderTier::device.def generation 2 to 4 is kept silently", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK(RenderTier::FloorGeneration(2) == 2);
    CHECK(RenderTier::FloorGeneration(3) == 3);
    CHECK(RenderTier::FloorGeneration(4) == 4);
    CHECK(kLog.Count("render tier:") == 0);
}

TEST_CASE_NAMED(FRenderTierTest10, "Unit::RenderTier::the caps Error does not depend on which check runs first", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    AddExpectedError("render tier: device caps", EAutomationExpectedMessageFlags::Contains, 1);
    LogCapture kLog;
    CHECK(RenderTier::FloorGeneration(1) == 2);
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0000, 0xFFFF0000, 0));
    CHECK_FALSE(RenderTier::AcceptCaps(0xFFFE0000, 0xFFFF0000, 0));
    CHECK(kLog.Count(kCapsError) == 1);
    CHECK(kLog.Count("render tier: device.def generation=1 raised to 2") == 1);
}

TEST_CASE_NAMED(FRenderTierTest11, "Unit::RenderTier::sky OldTerrainShader 1 keeps the terrain shader with one Warning", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK_FALSE(RenderTier::OldTerrainShader(true));
    CHECK_FALSE(RenderTier::OldTerrainShader(true));
    CHECK(kLog.Count("render tier: sky OldTerrainShader 1 ignored, using the terrain shader") == 1);
    CHECK(kLog.Count("render tier:") == 1);
}

TEST_CASE_NAMED(FRenderTierTest12, "Unit::RenderTier::sky OldTerrainShader 0 is silent", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK_FALSE(RenderTier::OldTerrainShader(false));
    CHECK(kLog.Count("render tier:") == 0);
}

TEST_CASE_NAMED(FRenderTierTest13, "Unit::RenderTier::shader definition with pipe 0 is refused with one Warning per definition", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK_FALSE(RenderTier::AcceptShaderPipe(0, 0x1234ABCDu));
    CHECK(kLog.Count(kPipeWarning) == 1);
    CHECK_FALSE(RenderTier::AcceptShaderPipe(0, 0x1234ABCDu));
    CHECK(kLog.Count(kPipeWarning) == 1);
    CHECK_FALSE(RenderTier::AcceptShaderPipe(0, 0x5678EF01u));
    CHECK(kLog.Count("render tier: shader definition 0x5678ef01 declares pipeline 0, refused") == 1);
    CHECK(kLog.Count("render tier: shader definition") == 2);
}

TEST_CASE_NAMED(FRenderTierTest14, "Unit::RenderTier::shader definition with pipe 1 or 2 is accepted silently", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK(RenderTier::AcceptShaderPipe(1, 0x1234ABCDu));
    CHECK(RenderTier::AcceptShaderPipe(2, 0x1234ABCDu));
    CHECK(kLog.Count("render tier:") == 0);
}

TEST_CASE_NAMED(FRenderTierTest15, "Unit::RenderTier::ResetWarnings re-arms every source", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    AddExpectedError("render tier: device caps", EAutomationExpectedMessageFlags::Contains, 2);
    LogCapture kLog;
    for (int i = 0; i < 2; ++i)
    {
        RenderTier::ResetWarnings();
        RenderTier::AcceptCaps(0xFFFE0000, 0xFFFF0000, 0);
        RenderTier::AcceptDevicePipeline(RenderTier::kPipeFixed, "fixed");
        RenderTier::FloorGeneration(1);
        RenderTier::OldTerrainShader(true);
        RenderTier::AcceptShaderPipe(0, 0x1234ABCDu);
    }
    CHECK(kLog.Count(kCapsError) == 2);
    CHECK(kLog.Count("render tier: device.def pipeline=") == 2);
    CHECK(kLog.Count("render tier: device.def generation=") == 2);
    CHECK(kLog.Count("render tier: sky OldTerrainShader") == 2);
    CHECK(kLog.Count(kPipeWarning) == 2);
}
