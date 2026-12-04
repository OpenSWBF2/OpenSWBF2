#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <stdint.h>
#include <string.h>

#include <set>
#include <string>

#include "RedEngineFL/Graphics/PC/pcShaderPrograms.h"
#include "RedEngineFL/Graphics/PC/pcShaderVariant.h"

namespace
{

unsigned int Token(const unsigned char* pBytes)
{
    unsigned int uiToken = 0;
    memcpy(&uiToken, pBytes, sizeof(uiToken));
    return uiToken;
}

}

TEST_CASE_NAMED(FShaderProgramsTest1, "Unit::ShaderPrograms::bytes", "[SmokeFilter]")
{
    std::set<std::string> kKeys;
    CHECK(pcShaderPrograms::Row(pcShaderPrograms::Count()) == nullptr);
    for (unsigned int i = 0; i < pcShaderPrograms::Count(); ++i)
    {
        const pcShaderPrograms::ProgramT* pProgram = pcShaderPrograms::Row(i);
        REQUIRE(pProgram != nullptr);
        CAPTURE(i);
        REQUIRE(pProgram->pBytes != nullptr);
        REQUIRE(pProgram->uiSize >= 8);
        CHECK(pProgram->uiSize % 4 == 0);
        CHECK((uintptr_t)pProgram->pBytes % 4 == 0);
        const unsigned int uiVersion = pProgram->eKind == pcShaderPrograms::KIND_VERTEX ? 0xFFFE0300u : 0xFFFF0300u;
        CHECK(Token(pProgram->pBytes) == uiVersion);
        CHECK(Token(pProgram->pBytes + pProgram->uiSize - 4) == 0x0000FFFFu);
        std::string sKey;
        if (pProgram->pcName != nullptr)
        {
            sKey = std::string("n") + pProgram->pcName;
            CHECK(pcShaderPrograms::FindNamed(pProgram->pcName) == pProgram);
        }
        else
        {
            sKey = "h" + std::string((const char*)pProgram->aucHash, pcShaderPrograms::HASH_BYTES) +
                   (pProgram->pcTypes ? pProgram->pcTypes : "");
            const pcShaderPrograms::ProgramT* apVariant[pcShaderVariant::MAX_VARIANTS] = { nullptr };
            const unsigned int uiVariants =
                pcShaderPrograms::FindVariants(pProgram->aucHash, apVariant, pcShaderVariant::MAX_VARIANTS);
            REQUIRE(uiVariants >= 1);
            CHECK(pcShaderPrograms::Find(pProgram->aucHash) == apVariant[0]);
            bool bListed = false;
            for (unsigned int v = 0; v < uiVariants; ++v)
            {
                bListed = bListed || apVariant[v] == pProgram;
            }
            CHECK(bListed);
        }
        CHECK(kKeys.insert(sKey).second);
    }
    const unsigned char aucNone[pcShaderPrograms::HASH_BYTES] = { 0 };
    CHECK(pcShaderPrograms::Find(aucNone) == nullptr);
    CHECK(pcShaderPrograms::FindNamed("p58-no-such-program") == nullptr);
}
