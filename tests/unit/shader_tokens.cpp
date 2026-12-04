#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string>

#include "shader_bytecode.h"

namespace
{

bool ReadTokens(const unsigned int* puiTokens, size_t uiCount, ShaderBytecode::ProgramT& rProgram, std::string& rsWhy)
{
    return ShaderBytecode::Read((const unsigned char*)puiTokens, uiCount * 4, rProgram, rsWhy);
}

}

TEST_CASE_NAMED(FShaderBytecodeTest1, "Unit::ShaderBytecode::vs_1_1 registers", "[SmokeFilter]")
{
    const unsigned int auiTokens[] = { 0xFFFE0101u, 0x0000001Fu, 0x80000000u, 0x900F0000u, 0x00000001u, 0xC00F0000u,
                                       0x90E40000u, 0x00000009u, 0x80010000u, 0x90E40000u, 0xA0E42033u, 0x00000005u,
                                       0xD0070000u, 0x80E40000u, 0xA0E40004u, 0x00000001u, 0xE0030001u, 0xA0E4000Cu,
                                       0x00000001u, 0xC00F0001u, 0x80000000u, 0x0000FFFFu };
    ShaderBytecode::ProgramT program;
    std::string sWhy;
    REQUIRE(ReadTokens(auiTokens, sizeof(auiTokens) / 4, program, sWhy));
    CHECK(ShaderBytecode::Profile(program) == "vs_1_1");
    REQUIRE(program.declarations.size() == 1);
    CHECK(program.declarations[0].uiUsage == 0);
    CHECK(program.declarations[0].dest.reg.uiType == ShaderBytecode::REG_INPUT);
    REQUIRE(program.instructions.size() == 5);
    CHECK(program.instructions[1].uiOpcode == 9);
    CHECK(program.instructions[1].dest.uiWriteMask == 1);
    REQUIRE(program.instructions[1].sources.size() == 2);
    CHECK(program.instructions[1].sources[1].bRelative);
    CHECK(program.instructions[1].sources[1].reg.uiNumber == 51);
    CHECK(program.instructions[1].sources[0].uiSwizzle == 0xE4);

    const ShaderBytecode::UseT use = ShaderBytecode::Uses(program);
    CHECK(ShaderBytecode::ConstantRanges(use.constants) == "c4,c12,c51");
    CHECK(ShaderBytecode::ConstantsText(use) == "c4,c12,c51+");
    CHECK(ShaderBytecode::OutputsText(use) == "D0.xyz Fog.xyzw Pos.xyzw T1.xy");
}

TEST_CASE_NAMED(FShaderBytecodeTest2, "Unit::ShaderBytecode::ps_1_1 registers", "[SmokeFilter]")
{
    const unsigned int auiTokens[] = { 0xFFFF0101u, 0x00000051u, 0xA00F0000u, 0x3F800000u, 0x00000000u, 0x00000000u,
                                       0x3F000000u, 0x00000042u, 0xB00F0000u, 0x00000040u, 0xB00F0001u, 0x00000005u,
                                       0x80070000u, 0xB0E40000u, 0x90E40000u, 0x40000005u, 0x80080000u, 0xB0FF0000u,
                                       0xA0FF0000u, 0x0000FFFFu };
    ShaderBytecode::ProgramT program;
    std::string sWhy;
    REQUIRE(ReadTokens(auiTokens, sizeof(auiTokens) / 4, program, sWhy));
    CHECK(ShaderBytecode::Profile(program) == "ps_1_1");
    REQUIRE(program.definitions.size() == 1);
    CHECK(program.definitions[0].uiRegister == 0);
    CHECK(program.definitions[0].auiBits[3] == 0x3F000000u);
    REQUIRE(program.instructions.size() == 4);
    CHECK(!program.instructions[2].bCoissue);
    CHECK(program.instructions[3].bCoissue);
    CHECK(program.instructions[3].sources[0].uiSwizzle == 0xFF);

    const ShaderBytecode::UseT use = ShaderBytecode::Uses(program);
    CHECK(ShaderBytecode::ConstantsText(use) == "c0");
    CHECK(ShaderBytecode::InputsText(use) == "t0 t1 v0");
    CHECK(ShaderBytecode::SamplersText(use) == "0");
    CHECK(use.textureRegisters.size() == 2);
}

TEST_CASE_NAMED(FShaderBytecodeTest3, "Unit::ShaderBytecode::shader model 3 declarations", "[SmokeFilter]")
{
    const unsigned int auiVertex[] = { 0xFFFE0300u, 0x0200001Fu, 0x80000000u, 0x900F0000u, 0x0200001Fu, 0x80000000u,
                                       0xE00F0000u, 0x0200001Fu, 0x80010005u, 0xE0030001u, 0x02000001u, 0xE00F0000u,
                                       0x90E40000u, 0x03000001u, 0xE0030001u, 0xA0E42005u, 0xB0000000u, 0x0000FFFFu };
    ShaderBytecode::ProgramT vertex;
    std::string sWhy;
    REQUIRE(ReadTokens(auiVertex, sizeof(auiVertex) / 4, vertex, sWhy));
    CHECK(ShaderBytecode::Profile(vertex) == "vs_3_0");
    REQUIRE(vertex.instructions.size() == 2);
    CHECK(vertex.instructions[1].sources.size() == 1);
    const ShaderBytecode::UseT vertexUse = ShaderBytecode::Uses(vertex);
    CHECK(ShaderBytecode::OutputsText(vertexUse) == "POSITION0.xyzw TEXCOORD1.xy");
    CHECK(ShaderBytecode::ConstantsText(vertexUse) == "c5+");

    const unsigned int auiPixel[] = { 0xFFFF0300u, 0x0200001Fu, 0x80000005u, 0x90030000u, 0x0200001Fu, 0x90000000u,
                                      0xA00F0801u, 0x03000042u, 0x800F0000u, 0x90E40000u, 0xA0E40801u, 0x02000001u,
                                      0x800F0800u, 0x80E40000u, 0x0000FFFFu };
    ShaderBytecode::ProgramT pixel;
    REQUIRE(ReadTokens(auiPixel, sizeof(auiPixel) / 4, pixel, sWhy));
    CHECK(ShaderBytecode::Profile(pixel) == "ps_3_0");
    const ShaderBytecode::UseT pixelUse = ShaderBytecode::Uses(pixel);
    CHECK(ShaderBytecode::InputsText(pixelUse) == "TEXCOORD0");
    CHECK(ShaderBytecode::SamplersText(pixelUse) == "1");
    CHECK(ShaderBytecode::ConstantsText(pixelUse) == "-");
}

TEST_CASE_NAMED(FShaderBytecodeTest4, "Unit::ShaderBytecode::bad streams are refused", "[SmokeFilter]")
{
    ShaderBytecode::ProgramT program;
    std::string sWhy;
    const unsigned int auiNoEnd[] = { 0xFFFE0101u, 0x00000001u, 0xC00F0000u, 0x90E40000u };
    CHECK(!ReadTokens(auiNoEnd, 4, program, sWhy));
    CHECK(sWhy == "no end token");
    const unsigned int auiVersion[] = { 0x12340101u, 0x0000FFFFu };
    CHECK(!ReadTokens(auiVersion, 2, program, sWhy));
    CHECK(sWhy == "version token");
    const unsigned int auiLong[] = { 0xFFFE0300u, 0x05000001u, 0xE00F0000u, 0x0000FFFFu };
    CHECK(!ReadTokens(auiLong, 4, program, sWhy));
    CHECK(sWhy == "instruction past the end");
    CHECK(!ShaderBytecode::Read((const unsigned char*)auiNoEnd, 6, program, sWhy));
    CHECK(sWhy == "size");
    const unsigned int auiPacked[] = { 0xFFFE0300u, 0x0200001Fu, 0x80000000u, 0x900F0000u, 0x0200001Fu, 0x80000000u,
                                       0xE00F0000u, 0x0200001Fu, 0x80000005u, 0xE0030001u, 0x0200001Fu, 0x80010005u,
                                       0xE00C0001u, 0x02000001u, 0xE00F0000u, 0x90E40000u, 0x02000001u, 0xE00F0001u,
                                       0x90E40000u, 0x0000FFFFu };
    CHECK(!ReadTokens(auiPacked, sizeof(auiPacked) / 4, program, sWhy));
    CHECK(sWhy == "two declarations on one register");
}

namespace
{

const unsigned int kuiPositionDcl[] = { 0xFFFE0101u, 0x0000001Fu, 0x80000000u, 0x900F0000u };
const unsigned int kuiEndToken = 0x0000FFFFu;
const unsigned int kuiV0 = 0x90E40000u;
const unsigned int kuiC4 = 0xA0E40004u;
const unsigned int kuiC5 = 0xA0E40005u;
const unsigned int kuiR0 = 0x80E40000u;
const unsigned int kuiR3 = 0x80E40003u;
const unsigned int kuiR0All = 0x800F0000u;
const unsigned int kuiR3All = 0x800F0003u;
const unsigned int kuiPosAll = 0xC00F0000u;

template <size_t uiCount> std::string Signature(const unsigned int (&rauiBody)[uiCount])
{
    std::vector<unsigned int> tokens(kuiPositionDcl, kuiPositionDcl + 4);
    tokens.insert(tokens.end(), rauiBody, rauiBody + uiCount);
    tokens.push_back(kuiEndToken);
    ShaderBytecode::ProgramT program;
    std::string sWhy;
    std::string sSignature;
    REQUIRE_MESSAGE(ReadTokens(&tokens[0], tokens.size(), program, sWhy), sWhy);
    REQUIRE_MESSAGE(ShaderBytecode::PositionSignature(program, sSignature, sWhy), sWhy);
    return sSignature;
}

}

TEST_CASE_NAMED(FShaderBytecodeTest5, "Unit::ShaderBytecode::position signature follows masks and swizzles",
                "[SmokeFilter]")
{
    const unsigned int auiSwizzled[] = { 1, kuiR0All, 0x90E10000u, 1, kuiPosAll, kuiR0 };
    CHECK(Signature(auiSwizzled) == "POSITION0.y;POSITION0.x;POSITION0.z;POSITION0.w");

    const unsigned int auiMasked[] = { 1, kuiR0All, kuiV0, 1, 0x80020000u, kuiC4, 1, kuiPosAll, kuiR0 };
    CHECK(Signature(auiMasked) == "POSITION0.x;c4.y;POSITION0.z;POSITION0.w");

    const unsigned int auiRelative[] = { 1, 0xB0010000u, 0x90000000u, 1, kuiPosAll, 0xA0E42033u };
    CHECK(Signature(auiRelative) ==
          "c51[POSITION0.x].x;c51[POSITION0.x].y;c51[POSITION0.x].z;c51[POSITION0.x].w");

    const unsigned int auiUnwritten[] = { 1, 0xC0070000u, kuiV0 };
    std::vector<unsigned int> tokens(kuiPositionDcl, kuiPositionDcl + 4);
    tokens.insert(tokens.end(), auiUnwritten, auiUnwritten + 3);
    tokens.push_back(kuiEndToken);
    ShaderBytecode::ProgramT program;
    std::string sWhy;
    std::string sSignature;
    REQUIRE(ReadTokens(&tokens[0], tokens.size(), program, sWhy));
    CHECK(!ShaderBytecode::PositionSignature(program, sSignature, sWhy));
    CHECK(sWhy == "position.w is not written");
}

TEST_CASE_NAMED(FShaderBytecodeTest6, "Unit::ShaderBytecode::position signature is canonical", "[SmokeFilter]")
{
    const unsigned int auiSum[] = { 2, kuiR0All, kuiV0, kuiC4, 1, kuiPosAll, kuiR0 };
    const unsigned int auiSumSwapped[] = { 2, kuiR0All, kuiC4, kuiV0, 1, kuiPosAll, kuiR0 };
    CHECK(Signature(auiSum) == Signature(auiSumSwapped));

    const unsigned int auiLeft[] = { 2, kuiR0All, kuiV0, kuiC4, 2, kuiR0All, kuiR0, kuiC5, 1, kuiPosAll, kuiR0 };
    const unsigned int auiRight[] = { 2, kuiR0All, kuiC4, kuiC5, 2, kuiR0All, kuiV0, kuiR0, 1, kuiPosAll, kuiR0 };
    CHECK(Signature(auiLeft) != Signature(auiRight));

    const unsigned int auiMad[] = { 4, kuiPosAll, kuiV0, kuiC4, kuiC5 };
    const unsigned int auiMadSwapped[] = { 4, kuiPosAll, kuiC4, kuiV0, kuiC5 };
    const unsigned int auiMulAdd[] = { 5, kuiR0All, kuiV0, kuiC4, 2, kuiPosAll, kuiR0, kuiC5 };
    CHECK(Signature(auiMad) == Signature(auiMadSwapped));
    CHECK(Signature(auiMad) != Signature(auiMulAdd));

    const unsigned int auiFirst[] = { 5, kuiR0All, kuiV0, kuiC4, 2, kuiR3All, kuiV0, kuiC5,
                                      9, 0xC0010000u, kuiR0, kuiR3, 9, 0xC00E0000u, kuiR3, kuiC4 };
    const unsigned int auiSecond[] = { 2, kuiR0All, kuiC5, kuiV0, 5, kuiR3All, kuiC4, kuiV0,
                                       9, 0xC00E0000u, kuiC4, kuiR0, 9, 0xC0010000u, kuiR0, kuiR3 };
    CHECK(Signature(auiFirst) == Signature(auiSecond));

    const unsigned int auiMatrix[] = { 20, kuiPosAll, kuiV0, kuiC4 };
    const unsigned int auiRows[] = { 9, 0xC0010000u, kuiV0, 0xA0E40004u, 9, 0xC0020000u, kuiV0, 0xA0E40005u,
                                     9, 0xC0040000u, kuiV0, 0xA0E40006u, 9, 0xC0080000u, kuiV0, 0xA0E40007u };
    CHECK(Signature(auiMatrix) == Signature(auiRows));
}

TEST_CASE_NAMED(FShaderBytecodeTest7, "Unit::ShaderBytecode::live constants and stages", "[SmokeFilter]")
{
    const unsigned int auiVertex[] = { 0xFFFE0101u, 0x0000001Fu, 0x80000000u, 0x900F0000u, 2,           kuiR3All,
                                       kuiV0,       0xA0E40018u, 1,           0xB0010000u, 0x90000000u, 2,
                                       kuiR0All,    kuiV0,       0xA0E42033u, 1,           kuiPosAll,   kuiR0,
                                       kuiEndToken };
    ShaderBytecode::ProgramT vertex;
    std::string sWhy;
    REQUIRE(ReadTokens(auiVertex, sizeof(auiVertex) / 4, vertex, sWhy));
    ShaderBytecode::TraceT trace;
    REQUIRE(ShaderBytecode::Trace(vertex, trace, sWhy));
    CHECK(ShaderBytecode::ConstantsText(ShaderBytecode::Uses(vertex)) == "c24,c51+");
    CHECK(ShaderBytecode::ConstantsText(ShaderBytecode::LiveUses(trace)) == "c51+");

    const unsigned int auiPixel[] = { 0xFFFF0101u, 0x00000051u, 0xA00F0000u, 0x3F800000u, 0x00000000u, 0x00000000u,
                                      0x3F000000u, 0x00000042u, 0xB00F0000u, 0x00000043u, 0xB00F0001u, 0xB0E40000u,
                                      0x00000005u, 0x800F0001u, 0xB0E40001u, 0xA0E40002u, 0x00000005u, 0x800F0000u,
                                      0xB0E40000u, 0xA0E40000u, 0x0000FFFFu };
    ShaderBytecode::ProgramT pixel;
    REQUIRE(ReadTokens(auiPixel, sizeof(auiPixel) / 4, pixel, sWhy));
    REQUIRE(ShaderBytecode::Trace(pixel, trace, sWhy));
    CHECK(ShaderBytecode::StagesText(pixel) == "0:tex 1:texbem");
    CHECK(ShaderBytecode::ConstantsText(ShaderBytecode::Uses(pixel)) == "c0,c2");
    CHECK(ShaderBytecode::ConstantsText(ShaderBytecode::LiveUses(trace)) == "-");
    REQUIRE(trace.outputs.count("C0") == 1);
    float fValue = 0.0f;
    CHECK(!ShaderBytecode::ConstantValue(trace, trace.outputs["C0"][0], fValue));
    const std::string sAlpha = ShaderBytecode::Text(trace, trace.outputs["C0"][3]);
    const std::string sTexel = "tex((t0.x,t0.y,t0.z,t0.w)).w";
    const bool bAlpha = sAlpha == "mul(k3f000000," + sTexel + ")" || sAlpha == "mul(" + sTexel + ",k3f000000)";
    CHECK_MESSAGE(bAlpha, sAlpha);
}

namespace
{

ShaderBytecode::DependenciesT TokenDependencies(const unsigned int* puiTokens, size_t uiCount)
{
    ShaderBytecode::ProgramT program;
    ShaderBytecode::TraceT trace;
    std::string sWhy;
    REQUIRE_MESSAGE(ReadTokens(puiTokens, uiCount, program, sWhy), sWhy);
    REQUIRE_MESSAGE(ShaderBytecode::Trace(program, trace, sWhy), sWhy);
    return ShaderBytecode::Dependencies(program, trace);
}

}

TEST_CASE_NAMED(FShaderBytecodeTest8, "Unit::ShaderBytecode::output dependencies follow what each instruction reads",
                "[SmokeFilter]")
{
    const unsigned int auiNormalise[] = { 0xFFFE0300u, 0x0200001Fu, 0x80000000u, 0x900F0000u, 0x0200001Fu,
                                          0x80000000u, 0xE00F0000u, 0x03000005u, 0x800F0000u, 0x90E40000u,
                                          0xA0E40004u, 0x02000001u, 0x80080000u, 0xA0E40005u, 0x02000024u,
                                          0x80070001u, 0x80E40000u, 0x02000001u, 0xE00F0000u, 0x80E40001u,
                                          0x0000FFFFu };
    ShaderBytecode::DependenciesT vertex = TokenDependencies(auiNormalise, sizeof(auiNormalise) / 4);
    REQUIRE(vertex.count("POSITION0") == 1);
    std::set<std::string> expected;
    expected.insert("POSITION0");
    expected.insert("c4");
    CHECK(vertex["POSITION0"].components[0] == expected);
    CHECK(ShaderBytecode::DependenciesText(vertex) == "POSITION0.xyzw:c4,POSITION0,undef:r1.w");

    const unsigned int auiMatrix[] = { 0xFFFF0101u, 0x00000042u, 0xB00F0000u, 0x00000047u, 0xB00F0001u, 0xB0E40000u,
                                       0x00000048u, 0xB00F0002u, 0xB0E40000u, 0x00000001u, 0x800F0000u, 0xB0E40002u,
                                       0x0000FFFFu };
    ShaderBytecode::DependenciesT pixel = TokenDependencies(auiMatrix, sizeof(auiMatrix) / 4);
    CHECK(ShaderBytecode::DependenciesText(pixel) == "C0.xyzw:TEXCOORD0,TEXCOORD1,TEXCOORD2");
}
