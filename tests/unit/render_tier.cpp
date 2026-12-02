#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "testutil.h"
#include "RedEngineFL/Graphics/PC/pcRenderTier.h"

namespace
{

const char* kCapsWarning = "render tier: device caps";
const char* kPipeWarning = "render tier: shader definition 0x1234abcd declares pipeline 0, refused";

struct Caps
{
    unsigned long ulVertexShader;
    unsigned long ulPixelShader;
    unsigned long ulConstants;
};

Caps Floored(unsigned long ulVertexShader, unsigned long ulPixelShader, unsigned long ulConstants)
{
    Caps kCaps = {ulVertexShader, ulPixelShader, ulConstants};
    RenderTier::FloorCaps(kCaps.ulVertexShader, kCaps.ulPixelShader, kCaps.ulConstants);
    return kCaps;
}

}

TEST_CASE_NAMED(FRenderTierTest1, "Unit::RenderTier::caps at shader model 1.1 select prog1 silently", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    const Caps kCaps = Floored(0xFFFE0101, 0xFFFF0101, 96);
    CHECK(kCaps.ulVertexShader == 0xFFFE0101);
    CHECK(kCaps.ulPixelShader == 0xFFFF0101);
    CHECK(kCaps.ulConstants == 96);
    CHECK(RenderTier::PipelineFromCaps(kCaps.ulPixelShader) == RenderTier::kPipeProg1);
    CHECK(kLog.Count(kCapsWarning) == 0);
}

TEST_CASE_NAMED(FRenderTierTest2, "Unit::RenderTier::caps with ps 2.0 select prog2 silently", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    const Caps kCaps = Floored(0xFFFE0101, 0xFFFF0200, 96);
    CHECK(kCaps.ulPixelShader == 0xFFFF0200);
    CHECK(RenderTier::PipelineFromCaps(kCaps.ulPixelShader) == RenderTier::kPipeProg2);
    CHECK(kLog.Count(kCapsWarning) == 0);
}

TEST_CASE_NAMED(FRenderTierTest3, "Unit::RenderTier::caps below the floor are raised to it and select prog1 with one Warning", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    const Caps kFirst = Floored(0xFFFE0000, 0xFFFF0000, 0);
    const Caps kSecond = Floored(0xFFFE0000, 0xFFFF0000, 0);
    CHECK(kFirst.ulVertexShader == 0xFFFE0101);
    CHECK(kFirst.ulPixelShader == 0xFFFF0101);
    CHECK(kFirst.ulConstants == 0x60);
    CHECK(kSecond.ulVertexShader == 0xFFFE0101);
    CHECK(RenderTier::PipelineFromCaps(kFirst.ulPixelShader) == RenderTier::kPipeProg1);
    CHECK(kLog.Count(kCapsWarning) == 1);
    CHECK(kLog.Count("render tier: device caps vs 0xfffe0000 ps 0xffff0000 with 0 vertex shader constants are below "
                     "shader model 1.1, using the programmable pipeline") == 1);
}

TEST_CASE_NAMED(FRenderTierTest4, "Unit::RenderTier::caps below the floor with ps 2.0 keep ps 2.0 and select prog2 with one Warning", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    const Caps kCaps = Floored(0xFFFE0000, 0xFFFF0200, 0);
    CHECK(kCaps.ulVertexShader == 0xFFFE0101);
    CHECK(kCaps.ulPixelShader == 0xFFFF0200);
    CHECK(kCaps.ulConstants == 0x60);
    CHECK(RenderTier::PipelineFromCaps(kCaps.ulPixelShader) == RenderTier::kPipeProg2);
    CHECK(kLog.Count(kCapsWarning) == 1);
}

TEST_CASE_NAMED(FRenderTierTest5, "Unit::RenderTier::fake device caps select prog1 and prog2 silently", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK(RenderTier::PipelineFromCaps(Floored(0xFFFE0101, 0xFFFF0101, 96).ulPixelShader) == RenderTier::kPipeProg1);
    CHECK(RenderTier::PipelineFromCaps(Floored(0xFFFE0101, 0xFFFF0200, 96).ulPixelShader) == RenderTier::kPipeProg2);
    CHECK(kLog.Count(kCapsWarning) == 0);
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

TEST_CASE_NAMED(FRenderTierTest10, "Unit::RenderTier::the caps Warning does not depend on which floor runs first", "[SmokeFilter]")
{
    RenderTier::ResetWarnings();
    LogCapture kLog;
    CHECK(RenderTier::FloorGeneration(1) == 2);
    const Caps kCaps = Floored(0xFFFE0000, 0xFFFF0000, 0);
    const Caps kReread = Floored(kCaps.ulVertexShader, kCaps.ulPixelShader, kCaps.ulConstants);
    CHECK(kReread.ulVertexShader >= 0xFFFE0101);
    CHECK(kReread.ulPixelShader >= 0xFFFF0101);
    CHECK(kReread.ulConstants >= 0x60);
    CHECK(kLog.Count(kCapsWarning) == 1);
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
    LogCapture kLog;
    for (int i = 0; i < 2; ++i)
    {
        RenderTier::ResetWarnings();
        Floored(0xFFFE0000, 0xFFFF0000, 0);
        RenderTier::AcceptDevicePipeline(RenderTier::kPipeFixed, "fixed");
        RenderTier::FloorGeneration(1);
        RenderTier::OldTerrainShader(true);
        RenderTier::AcceptShaderPipe(0, 0x1234ABCDu);
    }
    CHECK(kLog.Count(kCapsWarning) == 2);
    CHECK(kLog.Count("render tier: device.def pipeline=") == 2);
    CHECK(kLog.Count("render tier: device.def generation=") == 2);
    CHECK(kLog.Count("render tier: sky OldTerrainShader") == 2);
    CHECK(kLog.Count(kPipeWarning) == 2);
}
