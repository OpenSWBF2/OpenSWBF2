#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <map>
#include <set>
#include <string>
#include <vector>

#include "hardening/hardening_xml.h"
#include "testutil.h"

namespace
{

struct ExpectT
{
    const char* pcDefinition;
    unsigned int uiVertex;
    unsigned int uiPixel;
};

const ExpectT kaExpect[] = { { "normal", 104, 20 },
                             { "Terrain2", 16, 2 },
                             { "interface", 4, 4 },
                             { "particle", 4, 2 },
                             { "skyfog", 1, 1 },
                             { "lightbeam", 2, 1 },
                             { "flare", 4, 2 },
                             { "sample", 1, 1 },
                             { "rain", 2, 1 },
                             { "normalmapadder", 4, 2 },
                             { "prereflection", 4, 1 },
                             { "water", 8, 11 },
                             { "stencilshadow", 11, 1 },
                             { "shadowquad", 1, 1 },
                             { "ocean", 4, 2 },
                             { "refraction", 96, 5 },
                             { "decal", 3, 3 },
                             { "filtercopy", 1, 4 },
                             { "shield", 1, 1 },
                             { "zprepass", 6, 2 },
                             { "pervertexdiffuselighting", 28, 2 },
                             { "perpixeldiffuselighting", 32, 4 },
                             { "specularlighting", 40, 6 },
                             { "hdr", 2, 4 } };

std::vector<std::string> Split(const std::string& sText)
{
    std::vector<std::string> parts;
    size_t uiStart = 0;
    while (uiStart <= sText.size())
    {
        size_t uiEnd = sText.find(';', uiStart);
        if (uiEnd == std::string::npos)
        {
            uiEnd = sText.size();
        }
        parts.push_back(sText.substr(uiStart, uiEnd - uiStart));
        uiStart = uiEnd + 1;
    }
    return parts;
}

}

TEST_CASE_NAMED(FShaderProgramTableTest1, "Unit::ShaderPrograms::table rows", "[SmokeFilter]")
{
    std::string sText;
    REQUIRE(ReadRepoText("src\\RedEngineFL\\Graphics\\PC\\Shaders\\hlsl\\ShaderPrograms.props", sText));
    Hardening::XmlNode root;
    std::string sError;
    REQUIRE_MESSAGE(Hardening::ParseXml(sText, "ShaderPrograms.props", root, sError), sError);
    std::vector<const Hardening::XmlNode*> nodes;
    Hardening::Elements(root, nodes);

    std::set<std::string> vertex;
    std::set<std::string> pixel;
    std::map<std::string, unsigned int> vertexUses;
    std::map<std::string, unsigned int> pixelUses;
    unsigned int uiPrograms = 0;
    unsigned int uiPairs = 0;
    unsigned int uiLoosePairs = 0;
    std::string sSha;
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const Hardening::XmlNode& rNode = *nodes[i];
        if (Hardening::IsMsb(rNode, "ShaderProgramsCoreLvlSha256"))
        {
            sSha = Hardening::InnerText(rNode);
        }
        if (!Hardening::IsMsb(rNode, "ShaderProgram"))
        {
            continue;
        }
        ++uiPrograms;
        const bool bVertex = Hardening::Attr(rNode, "Kind") == "vs";
        CHECK(Hardening::Attr(rNode, "Include").size() == 64);
        CHECK((bVertex || Hardening::Attr(rNode, "Kind") == "ps"));
        CHECK(!Hardening::Attr(rNode, "State").empty());
        CHECK(!Hardening::Attr(rNode, "Pass").empty());
        CHECK(!Hardening::Attr(rNode, "Consts").empty());
        CHECK(Hardening::Attr(rNode, "Slot").empty() != bVertex);
        CHECK(Hardening::Attr(rNode, "Out").empty() != bVertex);
        CHECK(Hardening::Attr(rNode, "In").empty() == bVertex);
        CHECK(Hardening::Attr(rNode, "Samplers").empty() == bVertex);
        (bVertex ? vertex : pixel).insert(Hardening::Attr(rNode, "Include"));
        const std::vector<std::string> uses = Split(Hardening::Attr(rNode, "Uses"));
        CHECK(uses[0] == Hardening::Attr(rNode, "Definition"));
        for (size_t u = 0; u < uses.size(); ++u)
        {
            ++(bVertex ? vertexUses : pixelUses)[uses[u]];
        }
    }
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const Hardening::XmlNode& rNode = *nodes[i];
        if (!Hardening::IsMsb(rNode, "ShaderPair"))
        {
            continue;
        }
        ++uiPairs;
        if (vertex.count(Hardening::Attr(rNode, "Vs")) == 0 || pixel.count(Hardening::Attr(rNode, "Ps")) == 0 ||
            Hardening::Attr(rNode, "Uses").empty())
        {
            ++uiLoosePairs;
        }
    }

    CHECK(sSha == "aa9d2f36a61173479a9afe926cfeffd825b67db24395da304ab53b1162be8478");
    CHECK(uiPrograms == 452);
    CHECK(vertex.size() == 376);
    CHECK(pixel.size() == 76);
    CHECK(uiPairs == 948);
    CHECK(uiLoosePairs == 0);
    CHECK(vertexUses.size() == sizeof(kaExpect) / sizeof(kaExpect[0]));
    for (size_t i = 0; i < sizeof(kaExpect) / sizeof(kaExpect[0]); ++i)
    {
        const std::string sDefinition = kaExpect[i].pcDefinition;
        CHECK_MESSAGE(vertexUses[sDefinition] == kaExpect[i].uiVertex, sDefinition);
        CHECK_MESSAGE(pixelUses[sDefinition] == kaExpect[i].uiPixel, sDefinition);
    }
}
