#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <stdio.h>
#include <string>
#include <vector>

#include "shader_census.h"
#include "testutil.h"

namespace
{

bool ReadCore(const std::string& sPath, std::vector<unsigned char>& rBytes)
{
    FILE* pFile = fopen(sPath.c_str(), "rb");
    if (!pFile)
    {
        return false;
    }
    fseek(pFile, 0, SEEK_END);
    const long lSize = ftell(pFile);
    fseek(pFile, 0, SEEK_SET);
    rBytes.resize(lSize > 0 ? (size_t)lSize : 0);
    const bool bRead = !rBytes.empty() && fread(&rBytes[0], 1, rBytes.size(), pFile) == rBytes.size();
    fclose(pFile);
    return bRead;
}

}

TEST_CASE_NAMED(FShaderChunkCorpusTest1, "Unit::ShaderChunkCorpus::every retail SHDR chunk parses",
                "[SmokeFilter][OnRequest]")
{
    REQUIRE_GAMEDATA();
    std::vector<unsigned char> file;
    REQUIRE(ReadCore(std::string(FindGameDataRoot()) + "\\data\\_lvl_pc\\core.lvl", file));
    ShaderCensus::CensusT census;
    std::string sWhy;
    REQUIRE_MESSAGE(ShaderCensus::Build(file, census, sWhy), sWhy);
    printf("shader-corpus chunks=%u refusals=%u vs-entries=%u ps-entries=%u distinct=%u rows=%u pairs=%u\n",
           census.uiChunks, census.uiRefusals, census.uiVertexEntries, census.uiPixelEntries,
           (unsigned int)census.blobs.size(), (unsigned int)census.programs.size(), (unsigned int)census.pairs.size());
    fflush(stdout);
    CHECK(census.uiChunks == 30);
    CHECK(census.uiRefusals == 0);
    CHECK(census.uiVertexEntries == 2368);
    CHECK(census.uiPixelEntries == 235);
    CHECK(census.blobs.size() == 1202);

    std::string sTable;
    REQUIRE(ReadRepoBytes("src\\RedEngineFL\\Graphics\\PC\\Shaders\\hlsl\\ShaderPrograms.props", sTable));
    const bool bSame = sTable == ShaderCensus::TableText(census);
    CHECK(bSame);
}
