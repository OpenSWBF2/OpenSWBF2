#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <map>
#include <set>
#include <string>
#include <vector>

#include <stdlib.h>
#include <string.h>

#include "gate/gate_keys.h"
#include "hardening/hardening_source.h"
#include "shader_bytecode.h"
#include "shader_static.h"
#include "testutil.h"

namespace
{

const char* const kpcShaderClasses = "src\\RedEngineFL\\Graphics\\PC\\Shaders";

std::vector<ShaderStatic::ProjectedT> ProjectedFlags()
{
    std::vector<RepoEntry> files;
    REQUIRE(ListRepoFolder(kpcShaderClasses, "*.cpp", files));
    std::vector<ShaderStatic::ProjectedT> flags;
    for (size_t i = 0; i < files.size(); ++i)
    {
        std::string sText;
        std::string sBlank;
        std::string sError;
        REQUIRE(ReadRepoText((std::string(kpcShaderClasses) + "\\" + files[i].sName).c_str(), sText));
        REQUIRE_MESSAGE(Hardening::BlankComments(sText, sBlank, sError), sError);
        ShaderStatic::ProjectedStages(files[i].sName, sBlank, flags);
    }
    REQUIRE(!flags.empty());
    return flags;
}

unsigned int RegisterOf(const std::string& sText, const char* pcName, unsigned int& ruiCount)
{
    const size_t uiAt = sText.find(std::string(pcName) + "[");
    REQUIRE_MESSAGE(uiAt != std::string::npos, pcName);
    ruiCount = (unsigned int)atoi(sText.c_str() + uiAt + strlen(pcName) + 1);
    const size_t uiRegister = sText.find("register(vs, c", uiAt);
    REQUIRE_MESSAGE(uiRegister != std::string::npos, pcName);
    return (unsigned int)atoi(sText.c_str() + uiRegister + strlen("register(vs, c"));
}

void LightRange(unsigned int& ruiFirst, unsigned int& ruiLast)
{
    std::string sCommon;
    REQUIRE(ReadRepoText("src\\RedEngineFL\\Graphics\\PC\\Shaders\\hlsl\\common.hlsli", sCommon));
    unsigned int uiCount = 0;
    ruiFirst = RegisterOf(sCommon, "g_avAmbient", uiCount);
    ruiLast = RegisterOf(sCommon, "g_avProjected", uiCount) + uiCount - 1;
}

void CheckLights(const ShaderStatic::TableT& rTable, ShaderStatic::FindingsT& rFindings)
{
    unsigned int uiFirst = 0;
    unsigned int uiLast = 0;
    LightRange(uiFirst, uiLast);
    REQUIRE(uiFirst < uiLast);
    ShaderStatic::CheckLights(rTable, uiFirst, uiLast, rFindings);
}

const char* const kpcDiscardForm = "cmp(add(c9.y,neg(@)),kbf800000,k3f800000)";

const unsigned int kauiMulThenAdd[] = { 0xFFFE0300u, 0x0200001Fu, 0x80000000u, 0x900F0000u, 0x0200001Fu,
                                        0x80000000u, 0xE00F0000u, 0x03000005u, 0x800F0000u, 0x90E40000u,
                                        0xA0E40004u, 0x03000002u, 0xE00F0000u, 0x80E40000u, 0xA0E40005u,
                                        0x0000FFFFu };

ShaderStatic::TableT RealTable()
{
    ShaderStatic::TableT table;
    std::string sPrograms;
    std::string sOverrides;
    std::string sWhy;
    REQUIRE(ReadRepoText("src\\RedEngineFL\\Graphics\\PC\\Shaders\\hlsl\\ShaderPrograms.props", sPrograms));
    REQUIRE(ReadRepoText("src\\RedEngineFL\\Graphics\\PC\\Shaders\\hlsl\\ShaderOverrides.props", sOverrides));
    REQUIRE_MESSAGE(ShaderStatic::LoadTable(sPrograms, sOverrides, table, sWhy), sWhy);
    ShaderStatic::AddEmbedded(table);
    REQUIRE(table.rows.size() == 452);
    REQUIRE(table.pairs.size() == 948);
    REQUIRE(!table.ready.empty());
    REQUIRE(!table.compiled.empty());
    return table;
}

std::string Joined(const ShaderStatic::FindingsT& rFindings)
{
    std::string sText;
    for (size_t i = 0; i < rFindings.size(); ++i)
    {
        sText += rFindings[i] + "\n";
    }
    return sText;
}

void ExpectCount(const ShaderStatic::FindingsT& rFindings, size_t uiCount)
{
    const std::string sFindings = Joined(rFindings);
    CHECK_MESSAGE(rFindings.size() == uiCount, sFindings);
}

bool Names(const ShaderStatic::FindingsT& rFindings, const char* pcFirst, const char* pcSecond)
{
    for (size_t i = 0; i < rFindings.size(); ++i)
    {
        if (rFindings[i].find(pcFirst) != std::string::npos && rFindings[i].find(pcSecond) != std::string::npos)
        {
            return true;
        }
    }
    return false;
}

ShaderStatic::CompiledT PlantedProgram(const char* pcName)
{
    ShaderStatic::CompiledT compiled;
    REQUIRE_MESSAGE(ShaderStatic::Planted(pcName, compiled), pcName);
    return compiled;
}

ShaderStatic::CompiledT Renamed(const char* pcName, const char* pcKey)
{
    ShaderStatic::CompiledT compiled = PlantedProgram(pcName);
    compiled.sKey = pcKey;
    return compiled;
}

ShaderStatic::CompiledT Typed(const char* pcName, const char* pcKey, const char* pcTypes)
{
    ShaderStatic::CompiledT compiled = Renamed(pcName, pcKey);
    compiled.sTypes = pcTypes;
    return compiled;
}

ShaderStatic::VariantT Variant(const char* pcHash, const char* pcTypes)
{
    ShaderStatic::VariantT variant;
    variant.sHash = pcHash;
    variant.sTypes = pcTypes;
    return variant;
}

ShaderStatic::ReadyT Ready(const char* pcDefinition)
{
    ShaderStatic::ReadyT ready;
    ready.sDefinition = pcDefinition;
    ready.bMaxState = false;
    ready.uiMaxState = 0;
    return ready;
}

ShaderStatic::PairT Pair(const char* pcVertex, const char* pcPixel, const char* pcDefinition)
{
    ShaderStatic::PairT pair;
    pair.sVertex = pcVertex;
    pair.sPixel = pcPixel;
    pair.uses.push_back(pcDefinition);
    return pair;
}

}

TEST_CASE_NAMED(FShaderStaticTest1, "Unit::ShaderStatic::one replacement per program", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckReplacements(table, findings);
    ExpectCount(findings, 0);
}

TEST_CASE_NAMED(FShaderStaticTest2, "Unit::ShaderStatic::interpolants match", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckInterpolants(table, findings);
    ShaderStatic::CheckVertexOutputs(table, findings);
    ExpectCount(findings, 0);
}

TEST_CASE_NAMED(FShaderStaticTest3, "Unit::ShaderStatic::position invariance", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckPositions(table, findings);
    ExpectCount(findings, 0);
}

TEST_CASE_NAMED(FShaderStaticTest4, "Unit::ShaderStatic::register use", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckRegisters(table, findings);
    ExpectCount(findings, 0);
}

TEST_CASE_NAMED(FShaderStaticTest5, "Unit::ShaderStatic::projected coordinates are complete", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    ShaderStatic::FindingsT findings;
    const unsigned int uiCases = ShaderStatic::CheckProjected(table, ProjectedFlags(), findings);
    ExpectCount(findings, 0);
    CHECK(uiCases > 0);
}

TEST_CASE_NAMED(FShaderStaticTest6, "Unit::ShaderStatic::planted rows fail one replacement per program",
                "[SmokeFilter]")
{
    ShaderStatic::TableT table;
    table.ready.push_back(Ready("planted"));
    table.rows.push_back(ShaderStatic::Row("vs_interp_short", true, "planted"));
    table.compiled.push_back(PlantedProgram("vs_interp_short"));
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckReplacements(table, findings);
    ExpectCount(findings, 0);

    table.rows.push_back(ShaderStatic::Row("planted_missing", true, "planted"));
    table.rows.push_back(ShaderStatic::Row("vs_interp_full", true, "planted"));
    table.compiled.push_back(PlantedProgram("vs_interp_full"));
    table.compiled.push_back(PlantedProgram("vs_interp_full"));
    table.rows.push_back(ShaderStatic::Row("ps_interp", true, "planted"));
    table.compiled.push_back(PlantedProgram("ps_interp"));
    table.compiled.push_back(PlantedProgram("vs_position_left"));
    table.rows.push_back(ShaderStatic::Row("planted_waiting", true, "waiting"));
    ShaderStatic::CheckReplacements(table, findings);
    ExpectCount(findings, 4);
    CHECK(Names(findings, "planted_missing", "0 embedded"));
    CHECK(Names(findings, "vs_interp_full", "2 embedded"));
    CHECK(Names(findings, "ps_interp", "kind"));
    CHECK(Names(findings, "vs_position_left", "no table row"));
}

TEST_CASE_NAMED(FShaderStaticTest7, "Unit::ShaderStatic::a planted vertex program fails interpolants match",
                "[SmokeFilter]")
{
    ShaderStatic::TableT table;
    table.ready.push_back(Ready("planted"));
    table.compiled.push_back(PlantedProgram("vs_interp_full"));
    table.compiled.push_back(PlantedProgram("vs_interp_short"));
    table.compiled.push_back(PlantedProgram("ps_interp"));
    table.pairs.push_back(Pair("vs_interp_full", "ps_interp", "planted"));
    table.compiled.push_back(PlantedProgram("vs_interp_xy"));
    table.compiled.push_back(PlantedProgram("ps_interp_2d"));
    table.pairs.push_back(Pair("vs_interp_xy", "ps_interp_2d", "planted"));
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckInterpolants(table, findings);
    ExpectCount(findings, 0);

    const ShaderStatic::CompiledT lookup = PlantedProgram("ps_interp_2d");
    ShaderBytecode::ProgramT program;
    ShaderBytecode::TraceT trace;
    std::string sWhy;
    REQUIRE(ShaderBytecode::Read(lookup.pBytes, lookup.uiSize, program, sWhy));
    REQUIRE(ShaderBytecode::Trace(program, trace, sWhy));
    CHECK(ShaderBytecode::InputReads(trace)["TEXCOORD0"] == 3);

    table.pairs.push_back(Pair("vs_interp_short", "ps_interp", "planted"));
    table.pairs.push_back(Pair("vs_interp_full", "ps_absent", "planted"));
    table.pairs.push_back(Pair("vs_interp_full", "ps_waiting", "waiting"));
    table.compiled.push_back(PlantedProgram("ps_interp_z"));
    table.compiled.push_back(PlantedProgram("ps_interp_divide"));
    table.compiled.push_back(PlantedProgram("ps_interp_cube"));
    table.pairs.push_back(Pair("vs_interp_xy", "ps_interp_z", "planted"));
    table.pairs.push_back(Pair("vs_interp_xy", "ps_interp_divide", "planted"));
    table.pairs.push_back(Pair("vs_interp_xy", "ps_interp_cube", "planted"));
    ShaderStatic::CheckInterpolants(table, findings);
    ExpectCount(findings, 5);
    CHECK(Names(findings, "vs_interp_short", "TEXCOORD1"));
    CHECK(Names(findings, "ps_absent", "one side"));
    CHECK(Names(findings, "ps_interp_z", "TEXCOORD0.z"));
    CHECK(Names(findings, "ps_interp_divide", "TEXCOORD0.w"));
    CHECK(Names(findings, "ps_interp_cube", "TEXCOORD0.z"));
}

TEST_CASE_NAMED(FShaderStaticTest8, "Unit::ShaderStatic::planted vertex programs fail position invariance",
                "[SmokeFilter]")
{
    ShaderStatic::CompiledT mulThenAdd;
    mulThenAdd.sKey = "vs_position_mul_then_add";
    mulThenAdd.bNamed = false;
    mulThenAdd.bVertex = true;
    mulThenAdd.pBytes = (const unsigned char*)kauiMulThenAdd;
    mulThenAdd.uiSize = sizeof(kauiMulThenAdd);

    ShaderStatic::TableT table;
    const char* const apcSame[] = { "vs_position_left", "vs_position_left_again" };
    for (size_t i = 0; i < 2; ++i)
    {
        ShaderStatic::RowT row = ShaderStatic::Row(apcSame[i], true, "planted");
        row.sPosClass = "same";
        table.rows.push_back(row);
        table.compiled.push_back(Renamed("vs_position_left", apcSame[i]));
    }
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckPositions(table, findings);
    ExpectCount(findings, 0);

    const char* const apcPlanted[] = { "vs_position_right", "vs_position_mad", "vs_position_mul_then_add" };
    const char* const apcClass[] = { "same", "product", "product" };
    for (size_t i = 0; i < 3; ++i)
    {
        ShaderStatic::RowT row = ShaderStatic::Row(apcPlanted[i], true, "planted");
        row.sPosClass = apcClass[i];
        table.rows.push_back(row);
        table.compiled.push_back(i == 2 ? mulThenAdd : PlantedProgram(apcPlanted[i]));
    }
    ShaderStatic::CheckPositions(table, findings);
    ExpectCount(findings, 2);
    CHECK(Names(findings, "vs_position_left", "vs_position_right"));
    CHECK(Names(findings, "vs_position_mad", "vs_position_mul_then_add"));
}

TEST_CASE_NAMED(FShaderStaticTest9, "Unit::ShaderStatic::planted pixel programs fail register use", "[SmokeFilter]")
{
    ShaderStatic::TableT table;
    ShaderStatic::RowT good = ShaderStatic::Row("ps_sampler_good", false, "planted");
    good.sLiveConsts = "c4";
    good.sSamplers = "3";
    table.rows.push_back(good);
    table.compiled.push_back(Renamed("ps_sampler_stray", "ps_sampler_good"));
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckRegisters(table, findings);
    ExpectCount(findings, 0);

    ShaderStatic::RowT constant = ShaderStatic::Row("ps_register_stray", false, "planted");
    constant.sLiveConsts = "c0-7";
    constant.sSamplers = "0";
    table.rows.push_back(constant);
    table.compiled.push_back(PlantedProgram("ps_register_stray"));
    ShaderStatic::RowT sampler = ShaderStatic::Row("ps_sampler_stray", false, "planted");
    sampler.sLiveConsts = "c4";
    sampler.sSamplers = "0";
    table.rows.push_back(sampler);
    table.compiled.push_back(PlantedProgram("ps_sampler_stray"));
    ShaderStatic::RowT vertex = ShaderStatic::Row("vs_position_left", true, "planted");
    vertex.sLiveConsts = "c4,c8-15";
    table.rows.push_back(vertex);
    table.compiled.push_back(PlantedProgram("vs_position_left"));
    ShaderStatic::CheckRegisters(table, findings);
    ExpectCount(findings, 3);
    CHECK(Names(findings, "ps_register_stray", "c20"));
    CHECK(Names(findings, "ps_sampler_stray", "sampler 3"));
    CHECK(Names(findings, "vs_position_left", "c5"));
}

TEST_CASE_NAMED(FShaderStaticTest10,
                "Unit::ShaderStatic::a planted pairing fails projected coordinates are complete",
                "[SmokeFilter]")
{
    std::vector<ShaderStatic::ProjectedT> flags;
    ShaderStatic::ProjectedStages("pcPlantedShader.cpp",
                                  "RedRenderer::pcSetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, "
                                  "D3DTTFF_PROJECTED);\r\n"
                                  "RedRenderer::pcSetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);\r\n"
                                  "RedRenderer::pcSetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_MODULATE);\r\n",
                                  flags);
    ShaderStatic::ProjectedStages("pcSpotShader.cpp",
                                  "RedRenderer::pcSetTextureStageState(uiSpotStage, D3DTSS_TEXTURETRANSFORMFLAGS, "
                                  "D3DTTFF_PROJECTED);\r\n",
                                  flags);
    REQUIRE(flags.size() == 2);
    CHECK(flags[0].sDefinition == "Planted");
    CHECK(flags[0].iStage == 0);
    CHECK(flags[1].sDefinition == "Spot");
    CHECK(flags[1].iStage == -1);

    ShaderStatic::TableT table;
    const char* const apcVertex[] = { "vs_interp_full", "vs_interp_xy" };
    const char* const apcOut[] = { "Pos.xyzw T0.xyzw", "Pos.xyzw T0.xyzw" };
    for (size_t i = 0; i < 2; ++i)
    {
        ShaderStatic::RowT row = ShaderStatic::Row(apcVertex[i], true, "planted");
        row.sOut = apcOut[i];
        table.rows.push_back(row);
        table.compiled.push_back(PlantedProgram(apcVertex[i]));
    }
    ShaderStatic::RowT narrowRetail = ShaderStatic::Row("planted_narrow_retail", true, "planted");
    narrowRetail.sOut = "Pos.xyzw T0.xy";
    table.rows.push_back(narrowRetail);
    table.compiled.push_back(Renamed("vs_interp_xy", "planted_narrow_retail"));
    const char* const apcPixel[] = { "ps_projected_follows", "ps_interp_2d", "ps_projected_no_flag" };
    for (size_t i = 0; i < 3; ++i)
    {
        ShaderStatic::RowT row = ShaderStatic::Row(apcPixel[i], false, "planted");
        row.sStages = "0:tex";
        table.rows.push_back(row);
        table.compiled.push_back(PlantedProgram(apcPixel[i]));
    }
    table.pairs.push_back(Pair("vs_interp_full", "ps_projected_follows", "planted"));
    table.pairs.push_back(Pair("vs_interp_full", "ps_interp_2d", "spot"));
    table.pairs.push_back(Pair("planted_narrow_retail", "ps_interp_2d", "planted"));
    table.pairs.push_back(Pair("vs_interp_full", "ps_interp_2d", "decal"));
    ShaderStatic::FindingsT findings;
    CHECK(ShaderStatic::CheckProjected(table, flags, findings) == 2);
    ExpectCount(findings, 1);
    CHECK(Names(findings, "vs_interp_full+ps_interp_2d", "does not follow c10.x"));

    findings.clear();
    table.pairs.erase(table.pairs.begin() + 1);
    table.pairs.push_back(Pair("vs_interp_full", "ps_projected_no_flag", "planted"));
    table.pairs.push_back(Pair("vs_interp_xy", "ps_projected_follows", "planted"));
    CHECK(ShaderStatic::CheckProjected(table, flags, findings) == 3);
    ExpectCount(findings, 2);
    CHECK(Names(findings, "vs_interp_full+ps_projected_no_flag", "does not follow c10.x"));
    CHECK(Names(findings, "vs_interp_xy+ps_projected_follows", "writes TEXCOORD0.xy and the retail one T0.xyzw"));
}

TEST_CASE_NAMED(FShaderStaticTest11, "Unit::ShaderStatic::every pixel program discards", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    unsigned int uiPixel = 0;
    for (size_t i = 0; i < table.compiled.size(); ++i)
    {
        uiPixel += table.compiled[i].bVertex ? 0 : 1;
    }
    CHECK(uiPixel >= 2);
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckDiscards(table, kpcDiscardForm, findings);
    ExpectCount(findings, 0);
}

TEST_CASE_NAMED(FShaderStaticTest12, "Unit::ShaderStatic::planted vertex programs fail the fog and colour contract",
                "[SmokeFilter]")
{
    const char* const kpcWithFog = "D0.xyzw D1.xyzw Fog.xyzw Pos.xyzw";
    const char* const kpcWithoutFog = "D0.xyzw D1.xyzw Pos.xyzw";
    ShaderStatic::TableT table;
    ShaderStatic::RowT row = ShaderStatic::Row("vs_contract_good", true, "planted");
    row.sOut = kpcWithFog;
    table.rows.push_back(row);
    table.compiled.push_back(PlantedProgram("vs_contract_good"));
    row = ShaderStatic::Row("vs_contract_fog_zero", true, "planted");
    row.sOut = kpcWithoutFog;
    table.rows.push_back(row);
    table.compiled.push_back(PlantedProgram("vs_contract_fog_zero"));
    row = ShaderStatic::Row("vs_contract_color_one_sided", true, "planted");
    row.sOut = kpcWithFog;
    table.rows.push_back(row);
    table.compiled.push_back(PlantedProgram("vs_contract_color_one_sided"));
    row = ShaderStatic::Row("vs_contract_color_explicit_lit", true, "planted");
    row.sOut = kpcWithFog;
    table.rows.push_back(row);
    table.compiled.push_back(PlantedProgram("vs_contract_color_explicit_lit"));
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckVertexOutputs(table, findings);
    ExpectCount(findings, 0);

    const char* const apcPlanted[] = { "vs_contract_no_fog",           "vs_contract_fog_one",
                                       "vs_contract_fog_saturated",    "vs_contract_color_unsaturated",
                                       "vs_contract_color_min_only",   "vs_contract_color_wrong_guard" };
    const char* const apcOut[] = { kpcWithoutFog, kpcWithoutFog, kpcWithFog, kpcWithFog, kpcWithFog, kpcWithFog };
    for (size_t i = 0; i < 6; ++i)
    {
        row = ShaderStatic::Row(apcPlanted[i], true, "planted");
        row.sOut = apcOut[i];
        table.rows.push_back(row);
        table.compiled.push_back(PlantedProgram(apcPlanted[i]));
    }
    row = ShaderStatic::Row("vs_contract_fog_unasked", true, "planted");
    row.sOut = kpcWithoutFog;
    table.rows.push_back(row);
    table.compiled.push_back(Renamed("vs_contract_good", "vs_contract_fog_unasked"));
    ShaderStatic::CheckVertexOutputs(table, findings);
    ExpectCount(findings, 7);
    CHECK(Names(findings, "vs_contract_color_min_only", "COLOR1"));
    CHECK(Names(findings, "vs_contract_color_wrong_guard", "COLOR1"));
    CHECK(Names(findings, "vs_contract_no_fog", "no FOG output"));
    CHECK(Names(findings, "vs_contract_fog_one", "expected 0"));
    CHECK(Names(findings, "vs_contract_fog_saturated", "clamps FOG"));
    CHECK(Names(findings, "vs_contract_color_unsaturated", "COLOR0"));
    CHECK(Names(findings, "vs_contract_fog_unasked", "expected 0"));
}

TEST_CASE_NAMED(FShaderStaticTest13, "Unit::ShaderStatic::planted pixel programs fail every pixel program discards",
                "[SmokeFilter]")
{
    ShaderStatic::TableT table;
    table.compiled.push_back(PlantedProgram("ps_discard_good"));
    table.compiled.push_back(PlantedProgram("ps_discard_constant_alpha"));
    table.compiled.push_back(PlantedProgram("ps_discard_zero_alpha"));
    table.compiled.push_back(PlantedProgram("ps_discard_select"));
    table.compiled.push_back(PlantedProgram("vs_contract_good"));
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckDiscards(table, kpcDiscardForm, findings);
    ExpectCount(findings, 0);
    CHECK(ShaderStatic::DiscardForm(PlantedProgram("ps_discard_good")) == kpcDiscardForm);
    CHECK(ShaderStatic::DiscardForm(PlantedProgram("ps_discard_zero_alpha")) == kpcDiscardForm);
    CHECK(ShaderStatic::DiscardForm(PlantedProgram("ps_discard_select")) == kpcDiscardForm);

    table.compiled.push_back(PlantedProgram("ps_discard_none"));
    table.compiled.push_back(PlantedProgram("ps_discard_keeps_equal"));
    table.compiled.push_back(PlantedProgram("ps_discard_unclamped_alpha"));
    table.compiled.push_back(PlantedProgram("ps_discard_bare_constant"));
    table.compiled.push_back(PlantedProgram("ps_discard_bare_sampled"));
    table.compiled.push_back(PlantedProgram("ps_discard_select_unsaturated"));
    table.compiled.push_back(PlantedProgram("ps_discard_select_constant"));
    ShaderStatic::CheckDiscards(table, kpcDiscardForm, findings);
    ExpectCount(findings, 7);
    CHECK(Names(findings, "ps_discard_select_unsaturated", "unsaturated output alpha cmp("));
    CHECK(Names(findings, "ps_discard_select_constant", "unsaturated output alpha cmp("));
    CHECK(Names(findings, "ps_discard_none", "no texkill"));
    CHECK(Names(findings, "ps_discard_keeps_equal", "add("));
    CHECK(Names(findings, "ps_discard_unclamped_alpha", "expected"));
    CHECK(Names(findings, "ps_discard_bare_constant", "cmp(c9.y,"));
    CHECK(Names(findings, "ps_discard_bare_sampled", "cmp(c9.y,"));
}

TEST_CASE_NAMED(FShaderStaticTest14, "Unit::ShaderStatic::sampler types are as declared", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckSamplerTypes(table, findings);
    ExpectCount(findings, 0);
}

TEST_CASE_NAMED(FShaderStaticTest15, "Unit::ShaderStatic::planted variants fail sampler types are as declared",
                "[SmokeFilter]")
{
    ShaderStatic::TableT table;
    table.ready.push_back(Ready("planted"));
    table.rows.push_back(ShaderStatic::Row("planted_variants", false, "planted"));
    table.variants.push_back(Variant("planted_variants", "2d,-,-,-"));
    table.variants.push_back(Variant("planted_variants", "-,cube,-,-"));
    table.compiled.push_back(Typed("ps_interp_2d", "planted_variants", "2d,-,-,-"));
    table.compiled.push_back(Typed("ps_interp_cube", "planted_variants", "-,cube,-,-"));
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckSamplerTypes(table, findings);
    ShaderStatic::CheckReplacements(table, findings);
    ExpectCount(findings, 0);

    table.variants[1] = Variant("planted_variants", "cube,-,-,-");
    table.compiled[1] = Typed("ps_interp_2d", "planted_variants", "cube,-,-,-");
    ShaderStatic::CheckSamplerTypes(table, findings);
    ExpectCount(findings, 1);
    CHECK(Names(findings, "planted_variants cube,-,-,-", "declares 2d,-,-,-"));

    findings.clear();
    table.variants[1] = Variant("planted_variants", "2d,-,-,-");
    table.compiled[1] = table.compiled[0];
    table.compiled[0] = Typed("ps_interp_cube", "planted_variants", "-,cube,-,-");
    table.variants.push_back(Variant("planted_variants", "volume,-,-,-"));
    table.variants.push_back(Variant("planted_variants", "2d,ring,-,-"));
    ShaderStatic::CheckSamplerTypes(table, findings);
    CHECK(Names(findings, "planted_variants", "two variants with Types 2d,-,-,-"));
    CHECK(Names(findings, "planted_variants volume,-,-,-", "0 embedded programs"));
    CHECK(Names(findings, "planted_variants -,cube,-,-", "no ShaderVariant item"));
    CHECK(Names(findings, "planted_variants", "the default embedded program is -,cube,-,-"));
    CHECK(Names(findings, "planted_variants", "2d,ring,-,- is not four of"));
    findings.clear();
    ShaderStatic::CheckReplacements(table, findings);
    CHECK(Names(findings, "planted_variants", "2 embedded programs, expected 4"));

    ShaderStatic::TableT plain;
    plain.ready.push_back(Ready("planted"));
    plain.rows.push_back(ShaderStatic::Row("planted_plain", false, "planted"));
    plain.variants.push_back(Variant("planted_plain", "2d,-,-,-"));
    plain.compiled.push_back(Renamed("ps_interp_2d", "planted_plain"));
    findings.clear();
    ShaderStatic::CheckSamplerTypes(plain, findings);
    CHECK(Names(findings, "planted_plain 2d,-,-,-", "0 embedded programs"));
    CHECK(Names(findings, "planted_plain", "embedded without Types"));
}

TEST_CASE_NAMED(FShaderStaticTest16, "Unit::ShaderStatic::light registers match", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    ShaderStatic::FindingsT findings;
    CheckLights(table, findings);
    ExpectCount(findings, 0);
}

TEST_CASE_NAMED(FShaderStaticTest17, "Unit::ShaderStatic::a planted light set fails light registers match",
                "[SmokeFilter]")
{
    ShaderStatic::TableT table;
    ShaderStatic::RowT row = ShaderStatic::Row("vs_light_two", true, "planted");
    row.sLiveConsts = "c0,c21-22,c40";
    table.rows.push_back(row);
    table.compiled.push_back(PlantedProgram("vs_light_two"));
    ShaderStatic::FindingsT findings;
    CheckLights(table, findings);
    ExpectCount(findings, 0);

    row = ShaderStatic::Row("planted_more_lights", true, "planted");
    row.sLiveConsts = "c0,c21-24,c40";
    table.rows.push_back(row);
    table.compiled.push_back(Renamed("vs_light_two", "planted_more_lights"));
    row = ShaderStatic::Row("planted_fewer_lights", true, "planted");
    row.sLiveConsts = "c0,c21,c40";
    table.rows.push_back(row);
    table.compiled.push_back(Renamed("vs_light_two", "planted_fewer_lights"));
    CheckLights(table, findings);
    ExpectCount(findings, 2);
    CHECK(Names(findings, "planted_more_lights", "reads light registers c21-22 and its retail program c21-24"));
    CHECK(Names(findings, "planted_fewer_lights", "reads light registers c21-22 and its retail program c21"));
}

namespace
{

const char* const kpcClearPosition =
    "mul(mad(add(neg(c96.z),POSITION0.x),c96.x,kbf800000),rcp(POSITION0.w));"
    "mul(mad(neg(c96.y),add(neg(c96.w),POSITION0.y),k3f800000),rcp(POSITION0.w));"
    "mul(POSITION0.z,rcp(POSITION0.w));rcp(POSITION0.w)";

const char* const kapcClearVertex[] = { "clear_vs0", "clear_vs1", "clear_vs2" };

const char* const kapcClearPixel[] = { "clear_ps_factor", "clear_ps_texture", "clear_ps_texture_constant",
                                       "clear_ps_mask", "clear_ps_texture_mask" };

std::string PositionOf(const ShaderStatic::CompiledT& rCompiled)
{
    ShaderBytecode::ProgramT program;
    std::string sWhy;
    std::string sSignature;
    REQUIRE_MESSAGE(ShaderBytecode::Read(rCompiled.pBytes, rCompiled.uiSize, program, sWhy), sWhy);
    REQUIRE_MESSAGE(ShaderBytecode::PositionSignature(program, sSignature, sWhy), sWhy);
    return sSignature;
}

}

TEST_CASE_NAMED(FShaderStaticTest18, "Unit::ShaderStatic::clear position", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    for (size_t i = 0; i < 3; ++i)
    {
        const ShaderStatic::CompiledT* pCompiled = 0;
        for (size_t c = 0; c < table.compiled.size(); ++c)
        {
            if (table.compiled[c].bNamed && table.compiled[c].sKey == kapcClearVertex[i])
            {
                pCompiled = &table.compiled[c];
            }
        }
        REQUIRE_MESSAGE(pCompiled != nullptr, kapcClearVertex[i]);
        CHECK(pCompiled->bVertex);
        const std::string sSignature = PositionOf(*pCompiled);
        CHECK_MESSAGE(sSignature == kpcClearPosition, sSignature);
    }
    const std::string sPlanted = PositionOf(PlantedProgram("vs_clear_no_offset"));
    CHECK_MESSAGE(sPlanted != kpcClearPosition, sPlanted);
}

TEST_CASE_NAMED(FShaderStaticTest19, "Unit::ShaderStatic::clear pairs match", "[SmokeFilter]")
{
    const ShaderStatic::TableT real = RealTable();
    ShaderStatic::TableT table;
    table.compiled = real.compiled;
    for (size_t v = 0; v < 3; ++v)
    {
        ShaderStatic::RowT row = ShaderStatic::Row(kapcClearVertex[v], true, "clear");
        row.sOut = "Pos.xyzw T0.xy T1.xy";
        table.rows.push_back(row);
        for (size_t p = 0; p < 5; ++p)
        {
            table.pairs.push_back(Pair(kapcClearVertex[v], kapcClearPixel[p], "clear"));
        }
    }
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckInterpolants(table, findings);
    ShaderStatic::CheckVertexOutputs(table, findings);
    CheckLights(table, findings);
    ExpectCount(findings, 0);
    unsigned int uiPrograms = 0;
    for (size_t c = 0; c < table.compiled.size(); ++c)
    {
        uiPrograms += table.compiled[c].bNamed ? 1 : 0;
    }
    CHECK(uiPrograms == 8);
    for (size_t p = 0; p < 5; ++p)
    {
        bool bFound = false;
        for (size_t c = 0; c < table.compiled.size(); ++c)
        {
            if (table.compiled[c].bNamed && table.compiled[c].sKey == kapcClearPixel[p])
            {
                bFound = true;
                CHECK(ShaderStatic::DiscardForm(table.compiled[c]) == kpcDiscardForm);
            }
        }
        CHECK_MESSAGE(bFound, kapcClearPixel[p]);
    }
}

TEST_CASE_NAMED(FShaderStaticTest20, "Unit::ShaderStatic::all 24 definitions are ready", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    std::set<std::string> ready;
    for (size_t i = 0; i < table.ready.size(); ++i)
    {
        CHECK_MESSAGE(!table.ready[i].bMaxState, table.ready[i].sDefinition);
        ready.insert(Gate::LowerText(table.ready[i].sDefinition));
    }
    CHECK(table.ready.size() == 24);
    CHECK(ready.size() == 24);

    std::set<std::string> definitions;
    std::map<std::string, unsigned int> extra;
    unsigned int uiVertex = 0;
    unsigned int uiPixel = 0;
    unsigned int uiExtra = 0;
    for (size_t r = 0; r < table.rows.size(); ++r)
    {
        const ShaderStatic::RowT& rRow = table.rows[r];
        for (size_t u = 0; u < rRow.uses.size(); ++u)
        {
            definitions.insert(Gate::LowerText(rRow.uses[u]));
        }
        unsigned int uiDeclared = 0;
        for (size_t v = 0; v < table.variants.size(); ++v)
        {
            uiDeclared += table.variants[v].sHash == rRow.sHash ? 1 : 0;
        }
        unsigned int uiCompiled = 0;
        for (size_t c = 0; c < table.compiled.size(); ++c)
        {
            const ShaderStatic::CompiledT& rCompiled = table.compiled[c];
            uiCompiled += !rCompiled.bNamed && rCompiled.sKey == rRow.sHash && rCompiled.bVertex == rRow.bVertex ? 1 : 0;
        }
        CHECK_MESSAGE(uiCompiled == (uiDeclared ? uiDeclared : 1), rRow.sHash);
        if (uiCompiled == 0)
        {
            continue;
        }
        uiVertex += rRow.bVertex ? 1 : 0;
        uiPixel += rRow.bVertex ? 0 : 1;
        uiExtra += uiCompiled - 1;
        if (uiCompiled > 1)
        {
            extra[Gate::LowerText(rRow.sDefinition)] += uiCompiled - 1;
        }
    }
    CHECK(definitions == ready);
    CHECK(uiVertex == 376);
    CHECK(uiPixel == 76);
    CHECK(uiExtra == 47);
    CHECK(extra.size() == 5);
    CHECK(extra["refraction"] == 4);
    CHECK(extra["normal"] == 8);
    CHECK(extra["terrain2"] == 1);
    CHECK(extra["specularlighting"] == 6);
    CHECK(extra["perpixeldiffuselighting"] == 28);

    unsigned int uiPrograms = 0;
    for (size_t c = 0; c < table.compiled.size(); ++c)
    {
        uiPrograms += table.compiled[c].bNamed ? 0 : 1;
    }
    CHECK(uiPrograms == 452 + 47);
}

TEST_CASE_NAMED(FShaderStaticTest21, "Unit::ShaderStatic::output dependencies match", "[SmokeFilter]")
{
    const ShaderStatic::TableT table = RealTable();
    for (size_t i = 0; i < table.rows.size(); ++i)
    {
        CHECK_MESSAGE(!table.rows[i].sDependencies.empty(), table.rows[i].sHash);
    }
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckDependencies(table, findings);
    ExpectCount(findings, 0);
}

namespace
{

std::string DependenciesOf(const char* pcName)
{
    const ShaderStatic::CompiledT compiled = PlantedProgram(pcName);
    ShaderBytecode::ProgramT program;
    ShaderBytecode::TraceT trace;
    std::string sWhy;
    REQUIRE_MESSAGE(ShaderBytecode::Read(compiled.pBytes, compiled.uiSize, program, sWhy), sWhy);
    REQUIRE_MESSAGE(ShaderBytecode::Trace(program, trace, sWhy), sWhy);
    return ShaderBytecode::DependenciesText(ShaderBytecode::Dependencies(program, trace));
}

void AddDependencyRow(ShaderStatic::TableT& rTable, const char* pcKey, bool bVertex, const std::string& sDependencies,
                      const char* pcProgram)
{
    ShaderStatic::RowT row = ShaderStatic::Row(pcKey, bVertex, "planted");
    row.sDependencies = sDependencies;
    rTable.rows.push_back(row);
    rTable.compiled.push_back(Renamed(pcProgram, pcKey));
}

}

TEST_CASE_NAMED(FShaderStaticTest22, "Unit::ShaderStatic::planted programs fail output dependencies match",
                "[SmokeFilter]")
{
    const std::string sVertex = DependenciesOf("vs_deps_good");
    CHECK_MESSAGE(sVertex.find("COLOR1.xyzw:c4-5,POSITION0") != std::string::npos, sVertex);
    const std::string sPixel = DependenciesOf("ps_deps_retail");
    CHECK_MESSAGE(sPixel.find("C0.xyzw:c4,TEXCOORD0") != std::string::npos, sPixel);

    ShaderStatic::TableT table;
    AddDependencyRow(table, "planted_vertex_same", true, sVertex, "vs_deps_good");
    AddDependencyRow(table, "planted_pixel_same", false, sPixel, "ps_deps_retail");
    AddDependencyRow(table, "planted_pixel_fogged", false, sPixel, "ps_deps_fogged");
    ShaderStatic::FindingsT findings;
    ShaderStatic::CheckDependencies(table, findings);
    ExpectCount(findings, 0);

    AddDependencyRow(table, "planted_vertex_dropped", true, sVertex, "vs_deps_dropped");
    AddDependencyRow(table, "planted_vertex_window", true, sVertex, "vs_deps_window");
    AddDependencyRow(table, "planted_pixel_stray", false, sPixel, "ps_deps_stray");
    AddDependencyRow(table, "planted_unreadable", true, "COLOR1", "vs_deps_good");
    ShaderStatic::CheckDependencies(table, findings);
    ExpectCount(findings, 4);
    CHECK(Names(findings, "planted_vertex_dropped", "COLOR1 misses POSITION0 and adds nothing"));
    CHECK(Names(findings, "planted_vertex_window", "COLOR1 misses nothing and adds c8"));
    CHECK(Names(findings, "planted_pixel_stray", "C0 misses nothing and adds c20"));
    CHECK(Names(findings, "planted_unreadable", "cannot be read"));
}
